// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#import "ios/chrome/browser/jatter/rag_ingestion_service.h"

#import <string_view>
#import <tuple>

#import "base/auto_reset.h"
#import "base/base64.h"
#import "base/containers/span.h"
#import "base/files/file_util.h"
#import "base/functional/callback_helpers.h"
#import "base/json/json_reader.h"
#import "base/logging.h"
#import "base/numerics/safe_conversions.h"
#import "base/strings/escape.h"
#import "base/strings/string_util.h"
#import "base/strings/utf_string_conversions.h"
#import "base/task/sequenced_task_runner.h"
#import "base/task/single_thread_task_runner.h"
#import "base/task/thread_pool.h"
#import "components/content_settings/core/browser/host_content_settings_map.h"
#import "components/content_settings/core/common/content_settings_types.h"
#import "components/favicon/core/favicon_service.h"
#import "components/keyed_service/core/service_access_type.h"
#import "components/rag_ingestion/core/site_permission.h"
#import "ios/chrome/browser/content_settings/model/host_content_settings_map_factory.h"
#import "ios/chrome/browser/favicon/model/favicon_service_factory.h"
#import "ios/chrome/browser/jatter/jatter_encryptor.h"
#import "ios/chrome/browser/jatter/jatter_token_storage.h"
#import "ios/chrome/browser/shared/model/browser/browser.h"
#import "ios/chrome/browser/shared/model/browser/browser_list.h"
#import "ios/chrome/browser/shared/model/browser/browser_list_factory.h"
#import "ios/chrome/browser/shared/model/profile/profile_ios.h"
#import "ios/chrome/browser/shared/model/web_state_list/web_state_list.h"
#import "ios/web/public/web_state.h"
#import "net/traffic_annotation/network_traffic_annotation.h"
#import "services/network/public/cpp/resource_request.h"
#import "services/network/public/cpp/shared_url_loader_factory.h"
#import "services/network/public/mojom/url_response_head.mojom.h"
#import "third_party/re2/src/re2/re2.h"
#import "ui/gfx/codec/png_codec.h"
#import "ui/gfx/image/image_skia.h"

constexpr net::NetworkTrafficAnnotationTag kMetadataTrafficAnnotation =
    net::DefineNetworkTrafficAnnotation("rag_ingestion_metadata_ios", R"(
        semantics {
          sender: "RAG Ingestion Service iOS"
          description: "Fetches website root page and favicon to extract visual metadata (title, icon) when the user grants ingestion permission."
          trigger: "User clicks 'Allow' on the RAG Ingestion permission prompt."
          data: "None (Anonymous request)."
          destination: WEBSITE
        }
        policy {
          cookies_allowed: NO
          setting: "This feature is strictly opt-in."
        })");

namespace {

using rag_ingestion::CanonicalSiteUrl;
using rag_ingestion::SitePermission;
using UserPermission = RagIngestionService::UserPermission;
using BackendStatus = RagIngestionService::BackendStatus;

// How long an allowed site's permission waits for the site's name and icon
// before it's sent without them. A choice made after it waits this long too.
constexpr base::TimeDelta kMetadataDeadline = base::Seconds(5);

ContentSetting ToContentSetting(UserPermission permission) {
  switch (permission) {
    case UserPermission::kGranted:
      return CONTENT_SETTING_ALLOW;
    case UserPermission::kDenied:
      return CONTENT_SETTING_BLOCK;
    case UserPermission::kUndecided:
      return CONTENT_SETTING_DEFAULT;
  }
}

UserPermission ToUserPermission(ContentSetting setting) {
  if (setting == CONTENT_SETTING_ALLOW) {
    return UserPermission::kGranted;
  }
  if (setting == CONTENT_SETTING_BLOCK) {
    return UserPermission::kDenied;
  }
  return UserPermission::kUndecided;
}

UserPermission ToUserPermission(BackendStatus status) {
  switch (status) {
    case BackendStatus::kKnownAllowed:
      return UserPermission::kGranted;
    case BackendStatus::kKnownBlocked:
      return UserPermission::kDenied;
    case BackendStatus::kUnknown:
      return UserPermission::kUndecided;
  }
}

BackendStatus ToBackendStatus(UserPermission permission) {
  switch (permission) {
    case UserPermission::kGranted:
      return BackendStatus::kKnownAllowed;
    case UserPermission::kDenied:
      return BackendStatus::kKnownBlocked;
    case UserPermission::kUndecided:
      return BackendStatus::kUnknown;
  }
}

BackendStatus ToBackendStatus(SitePermission permission) {
  switch (permission) {
    case SitePermission::kAllowed:
      return BackendStatus::kKnownAllowed;
    case SitePermission::kDenied:
      return BackendStatus::kKnownBlocked;
    case SitePermission::kUndecided:
      return BackendStatus::kUnknown;
  }
}

SitePermission ToSitePermission(UserPermission permission) {
  switch (permission) {
    case UserPermission::kGranted:
      return SitePermission::kAllowed;
    case UserPermission::kDenied:
      return SitePermission::kDenied;
    case UserPermission::kUndecided:
      return SitePermission::kUndecided;
  }
}

RagPermissionStatus ToRagPermissionStatus(SitePermission permission) {
  switch (permission) {
    case SitePermission::kAllowed:
      return RagPermissionStatus::kAllowed;
    case SitePermission::kDenied:
      return RagPermissionStatus::kDenied;
    case SitePermission::kUndecided:
      return RagPermissionStatus::kUndecided;
  }
}

// What a site's settings under several addresses add up to: blocked if any
// blocks it, so that nothing is learned before the backend is asked.
ContentSetting CombineSettings(ContentSetting a, ContentSetting b) {
  if (a == CONTENT_SETTING_BLOCK || b == CONTENT_SETTING_BLOCK) {
    return CONTENT_SETTING_BLOCK;
  }
  if (a == CONTENT_SETTING_ALLOW || b == CONTENT_SETTING_ALLOW) {
    return CONTENT_SETTING_ALLOW;
  }
  return CONTENT_SETTING_DEFAULT;
}

void LogUploadNotAllowed(const GURL& url) {
#ifndef JATTER_PRODUCTION_MODE
  LOG(INFO) << "[RAG-iOS] Not uploading: the backend doesn't allow learning "
            << url.host();
#endif
}

}  // namespace

RagIngestionService::RagIngestionService(ProfileIOS* profile) : profile_(profile) {
  network_client_ = std::make_unique<RagIngestionNetworkClient>(profile);
  // The queue is this class's, and gone with it.
  write_queue_ = std::make_unique<rag_ingestion::PermissionWriteQueue>(
      profile_->GetPrefs(),
      base::BindRepeating(&RagIngestionService::SendPermission,
                          base::Unretained(this)));
  if (HostContentSettingsMap* map =
          ios::HostContentSettingsMapFactory::GetForProfile(profile_).get()) {
    map->AddObserver(this);
  }
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE,
      base::BindOnce(&RagIngestionService::InitializePermissionSync,
                     weak_factory_.GetWeakPtr()));
}

RagIngestionService::~RagIngestionService() = default;

RagIngestionService::BackendPermissionInfo::BackendPermissionInfo() = default;
RagIngestionService::BackendPermissionInfo::BackendPermissionInfo(
    const BackendPermissionInfo&) = default;
RagIngestionService::BackendPermissionInfo::~BackendPermissionInfo() = default;

RagIngestionService::AnonRequest::AnonRequest(int id,
                                              AnonPageLoader::Params params,
                                              AnonPageCallback callback)
    : id(id), params(std::move(params)), callback(std::move(callback)) {}
RagIngestionService::AnonRequest::AnonRequest(AnonRequest&&) = default;
RagIngestionService::AnonRequest& RagIngestionService::AnonRequest::operator=(
    AnonRequest&&) = default;
RagIngestionService::AnonRequest::~AnonRequest() = default;

RagIngestionService::RunningAnonCopy::RunningAnonCopy() = default;
RagIngestionService::RunningAnonCopy::RunningAnonCopy(RunningAnonCopy&&) =
    default;
RagIngestionService::RunningAnonCopy&
RagIngestionService::RunningAnonCopy::operator=(RunningAnonCopy&&) = default;
RagIngestionService::RunningAnonCopy::~RunningAnonCopy() = default;

RagIngestionService::MetadataWait::MetadataWait() = default;
RagIngestionService::MetadataWait::MetadataWait(MetadataWait&&) = default;
RagIngestionService::MetadataWait& RagIngestionService::MetadataWait::operator=(
    MetadataWait&&) = default;
RagIngestionService::MetadataWait::~MetadataWait() = default;

void RagIngestionService::Shutdown() {
  anon_queue_.clear();
  running_anon_copies_.clear();
  metadata_loaders_.clear();
  // Choices still waiting for the backend are in prefs, for the next start.
  tokens_subscription_ = {};
  metadata_waits_.clear();
  write_queue_.reset();
  if (HostContentSettingsMap* map =
          ios::HostContentSettingsMapFactory::GetForProfile(profile_).get()) {
    map->RemoveObserver(this);
  }
}

RagIngestionService::UserPermission RagIngestionService::GetUserPermission(const GURL& url) {
  HostContentSettingsMap* map =
      ios::HostContentSettingsMapFactory::GetForProfile(profile_).get();
  // One setting per site, as the backend keeps one permission per site.
  const GURL site = CanonicalSiteUrl(url);
  if (!map || !site.is_valid()) {
    return UserPermission::kUndecided;
  }
  return ToUserPermission(
      map->GetContentSetting(site, site, ContentSettingsType::RAG_INGESTION));
}

void RagIngestionService::SetUserPermission(const GURL& url, UserPermission status) {
  HostContentSettingsMap* map =
      ios::HostContentSettingsMapFactory::GetForProfile(profile_).get();
  const GURL site = CanonicalSiteUrl(url);
  if (!map || !site.is_valid()) {
    return;
  }
  // Calls OnContentSettingChanged() at once, which tells the backend.
  map->SetContentSettingDefaultScope(site, site,
                                     ContentSettingsType::RAG_INGESTION,
                                     ToContentSetting(status));
}

void RagIngestionService::OnContentSettingChanged(
    const ContentSettingsPattern& primary_pattern,
    const ContentSettingsPattern& secondary_pattern,
    ContentSettingsTypeSet content_type_set) {
  if (!content_type_set.Contains(ContentSettingsType::RAG_INGESTION) ||
      updating_copy_ || !write_queue_) {
    return;
  }
  HostContentSettingsMap* map =
      ios::HostContentSettingsMapFactory::GetForProfile(profile_).get();
  const GURL changed(primary_pattern.ToString());
  const GURL site = CanonicalSiteUrl(changed);
  if (!map || !changed.is_valid() || !site.is_valid()) {
    // Many sites at once, such as every site's setting cleared. That clears
    // the copy, not the user's choices: the backend's answers fill it again.
    permission_cache_.clear();
    return;
  }

  if (primary_pattern != ContentSettingsPattern::FromURLNoWildcard(site)) {
    // Set under another address of the site: moved to the site's own, which
    // is the one read.
    const ContentSetting setting = map->GetContentSetting(
        changed, changed, ContentSettingsType::RAG_INGESTION);
    base::AutoReset<bool> updating(&updating_copy_, true);
    map->SetContentSettingCustomScope(primary_pattern, secondary_pattern,
                                      ContentSettingsType::RAG_INGESTION,
                                      CONTENT_SETTING_DEFAULT);
    map->SetContentSettingDefaultScope(
        site, site, ContentSettingsType::RAG_INGESTION,
        ToContentSetting(ToUserPermission(setting)));
  }

  // The backend's last answer about the site predates this choice.
  permission_cache_.erase(site);
  write_queue_->Add(site, ToSitePermission(GetUserPermission(site)));
}

std::pair<GURL, std::string> RagIngestionService::FindOpenPage(
    const GURL& site) {
  BrowserList* browser_list = BrowserListFactory::GetForProfile(profile_);
  for (Browser* browser :
       browser_list->BrowsersOfType(BrowserList::BrowserType::kRegular)) {
    WebStateList* web_state_list = browser->GetWebStateList();
    for (int i = 0; i < web_state_list->count(); ++i) {
      web::WebState* web_state = web_state_list->GetWebStateAt(i);
      if (web_state && CanonicalSiteUrl(web_state->GetVisibleURL()) == site) {
        return {web_state->GetVisibleURL(),
                base::UTF16ToUTF8(web_state->GetTitle())};
      }
    }
  }
  return {GURL(), std::string()};
}

// ===========================================================================
// KEEPING THE COPY AND THE BACKEND IN STEP
// ===========================================================================

void RagIngestionService::InitializePermissionSync() {
  if (!write_queue_) {
    return;
  }
  MoveSettingsToSites();
  tokens_subscription_ =
      JatterTokenStorage::GetOrCreate(profile_)->AddTokensChangedCallback(
          base::BindRepeating(
              [](base::WeakPtr<RagIngestionService> service) {
                // Not from inside the token storage's update.
                base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
                    FROM_HERE,
                    base::BindOnce(&RagIngestionService::OnTokensChanged,
                                   service));
              },
              weak_factory_.GetWeakPtr()));
  OnTokensChanged();
}

void RagIngestionService::MoveSettingsToSites() {
  HostContentSettingsMap* map =
      ios::HostContentSettingsMapFactory::GetForProfile(profile_).get();
  if (!map) {
    return;
  }
  // Settings under other addresses of a site, and what they add up to.
  std::vector<std::pair<ContentSettingsPattern, ContentSettingsPattern>> strays;
  std::map<GURL, ContentSetting> combined;
  std::map<GURL, ContentSetting> own;
  for (const ContentSettingPatternSource& rule :
       map->GetSettingsForOneType(ContentSettingsType::RAG_INGESTION)) {
    if (rule.source != content_settings::ProviderType::kPrefProvider) {
      continue;
    }
    const GURL url(rule.primary_pattern.ToString());
    const GURL site = CanonicalSiteUrl(url);
    if (!url.is_valid() || !site.is_valid()) {
      continue;
    }
    if (rule.primary_pattern == ContentSettingsPattern::FromURLNoWildcard(site)) {
      own[site] = rule.GetContentSetting();
      continue;
    }
    strays.emplace_back(rule.primary_pattern, rule.secondary_pattern);
    auto [it, inserted] = combined.try_emplace(site, rule.GetContentSetting());
    if (!inserted) {
      it->second = CombineSettings(it->second, rule.GetContentSetting());
    }
  }
  if (strays.empty()) {
    return;
  }
  // Only the copy changes: the backend has one permission for the site
  // already, which its next answer brings.
  base::AutoReset<bool> updating(&updating_copy_, true);
  for (const auto& [primary, secondary] : strays) {
    map->SetContentSettingCustomScope(primary, secondary,
                                      ContentSettingsType::RAG_INGESTION,
                                      CONTENT_SETTING_DEFAULT);
  }
  for (const auto& [site, setting] : combined) {
    auto it = own.find(site);
    map->SetContentSettingDefaultScope(
        site, site, ContentSettingsType::RAG_INGESTION,
        it == own.end() ? setting : CombineSettings(setting, it->second));
  }
}

void RagIngestionService::OnTokensChanged() {
  if (!write_queue_) {
    return;
  }
  if (!rag_ingestion::ClaimPermissionsForUser(
          profile_->GetPrefs(),
          JatterTokenStorage::GetOrCreate(profile_)->GetUid())) {
    ForgetPermissions();
  }
  // Maybe a sign-in, which the choices waiting for the backend needed.
  write_queue_->SendAll();
}

void RagIngestionService::ForgetPermissions() {
#ifndef JATTER_PRODUCTION_MODE
  LOG(INFO) << "[RAG-iOS] Another Jatter user signed in: forgetting the site "
               "permissions of the last one.";
#endif
  write_queue_->Clear();
  permission_cache_.clear();
  metadata_waits_.clear();
  if (HostContentSettingsMap* map =
          ios::HostContentSettingsMapFactory::GetForProfile(profile_).get()) {
    base::AutoReset<bool> updating(&updating_copy_, true);
    map->ClearSettingsForOneType(ContentSettingsType::RAG_INGESTION);
  }
}

void RagIngestionService::ApplyBackendPermission(const GURL& site,
                                                 BackendStatus status) {
  HostContentSettingsMap* map =
      ios::HostContentSettingsMapFactory::GetForProfile(profile_).get();
  const UserPermission permission = ToUserPermission(status);
  if (!map || GetUserPermission(site) == permission) {
    return;
  }
  base::AutoReset<bool> updating(&updating_copy_, true);
  map->SetContentSettingDefaultScope(site, site,
                                     ContentSettingsType::RAG_INGESTION,
                                     ToContentSetting(permission));
}

void RagIngestionService::SendPermission(
    const GURL& site,
    SitePermission permission,
    rag_ingestion::PermissionWriteQueue::SendCallback done) {
  if (permission != SitePermission::kAllowed) {
    SendPermissionToBackend(site, ToRagPermissionStatus(permission),
                            RagSiteMetadata(), std::move(done));
    return;
  }
  // The web app lists the site by its name and icon. The queue sends one
  // permission per site at a time, so a site has one wait at most.
  const int wait_id = ++last_metadata_wait_id_;
  MetadataWait& wait = metadata_waits_[site];
  wait.id = wait_id;
  wait.done = std::move(done);
  base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
      FROM_HERE,
      base::BindOnce(&RagIngestionService::OnMetadataDeadline,
                     weak_factory_.GetWeakPtr(), site, wait_id),
      kMetadataDeadline);

  auto [page_url, title] = FindOpenPage(site);
  if (!page_url.is_valid()) {
    page_url = site;
  }
  FetchRootPageMetadata(page_url.DeprecatedGetOriginAsURL(), page_url, title);
}

void RagIngestionService::OnMetadataDeadline(const GURL& site, int wait_id) {
  auto it = metadata_waits_.find(site);
  if (it == metadata_waits_.end() || it->second.id != wait_id) {
    return;
  }
  rag_ingestion::PermissionWriteQueue::SendCallback done =
      std::move(it->second.done);
  metadata_waits_.erase(it);
  SendPermissionToBackend(site, RagPermissionStatus::kAllowed,
                          RagSiteMetadata(), std::move(done));
}

void RagIngestionService::SendPermissionToBackend(
    const GURL& site,
    RagPermissionStatus status,
    const RagSiteMetadata& metadata,
    rag_ingestion::PermissionWriteQueue::SendCallback done) {
  if (!network_client_) {
    std::move(done).Run(false);
    return;
  }
  network_client_->SetIngestionPermission(site, status, metadata,
                                          std::move(done));
}

void RagIngestionService::WhenUploadAllowed(
    const GURL& url,
    base::OnceCallback<void(bool)> callback) {
  const GURL site = CanonicalSiteUrl(url);
  if (!write_queue_ || !site.is_valid()) {
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(std::move(callback), false));
    return;
  }
  if (std::optional<SitePermission> pending = write_queue_->GetPending(site)) {
    if (*pending != SitePermission::kAllowed) {
      base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
          FROM_HERE, base::BindOnce(std::move(callback), false));
      return;
    }
    // Just allowed here. The backend refuses uploads for a site until it has
    // the permission, so the upload follows it there.
    write_queue_->WhenSent(
        site, base::BindOnce(
                  [](base::WeakPtr<RagIngestionService> service, GURL url,
                     base::OnceCallback<void(bool)> callback, bool sent) {
                    if (!service || !sent) {
                      std::move(callback).Run(false);
                      return;
                    }
                    service->WhenUploadAllowed(url, std::move(callback));
                  },
                  weak_factory_.GetWeakPtr(), url, std::move(callback)));
    return;
  }
  CheckBackendStatus(
      url, base::BindOnce(
               [](base::OnceCallback<void(bool)> callback,
                  BackendPermissionInfo info) {
                 std::move(callback).Run(
                     info.status == BackendStatus::kKnownAllowed &&
                     !info.is_stale && !info.is_error);
               },
               std::move(callback)));
}

void RagIngestionService::CheckBackendStatus(
    const GURL& url,
    base::OnceCallback<void(BackendPermissionInfo)> callback) {
  const GURL site = CanonicalSiteUrl(url);
  if (!network_client_ || !write_queue_ || !site.is_valid()) {
    BackendPermissionInfo info;
    info.is_error = true;
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(std::move(callback), info));
    return;
  }

  auto cached = permission_cache_.find(site);
  if (cached != permission_cache_.end()) {
    const BackendPermissionInfo& info = cached->second.info;
    base::TimeDelta max_age =
        info.status == BackendStatus::kKnownAllowed
            ? rag_ingestion::kAllowedPermissionCacheDuration
            : rag_ingestion::kBlockedPermissionCacheDuration;
    if (base::TimeTicks::Now() - cached->second.fetched < max_age) {
      // Asynchronous, like the network answer.
      base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
          FROM_HERE, base::BindOnce(std::move(callback), info));
      return;
    }
  }

  network_client_->CheckDomainPermission(
      url, base::BindOnce(&RagIngestionService::OnBackendResponse,
                          weak_factory_.GetWeakPtr(), site,
                          write_queue_->GetVersion(site), std::move(callback)));
}

void RagIngestionService::OnBackendResponse(
    const GURL& site,
    uint64_t version,
    base::OnceCallback<void(BackendPermissionInfo)> client_callback,
    std::optional<base::Value> result) {
  BackendPermissionInfo info;

  // Only a real answer counts: an error's JSON isn't "undecided".
  const std::optional<SitePermission> permission =
      result ? rag_ingestion::ParsePermissionAnswer(*result) : std::nullopt;
  if (!permission || !write_queue_) {
#ifndef JATTER_PRODUCTION_MODE
    LOG(ERROR) << "[RAG-iOS] getIngestionPermission API failed.";
#endif
    auto cached = permission_cache_.find(site);
    if (cached != permission_cache_.end() &&
        base::TimeTicks::Now() - cached->second.fetched <
            rag_ingestion::kMaxStalePermissionAge) {
      info = cached->second.info;
      info.is_stale = true;
    } else {
      info.is_error = true;
    }
    std::move(client_callback).Run(info);
    return;
  }

  const auto& dict = result->GetDict();
  info.status = ToBackendStatus(*permission);

  if (const std::string* host = dict.FindString("canonicalHost")) info.canonical_host = *host;
  
  if (const std::string* name = dict.FindString("siteName")) {
    info.site_name = *name;

    // Site Decryption Logic
    bool is_encrypted = dict.FindBool("siteNameIsEncrypted").value_or(false);
    bool can_decrypt = dict.FindBool("canDecrypt").value_or(false);
    
    if (is_encrypted && can_decrypt) {
      std::optional<std::string> pk = JatterTokenStorage::GetOrCreate(profile_)->GetPrivateKey();
      if (pk) {
        std::optional<std::string> decrypted = JatterEncryptor::Decrypt(*name, *pk);
        if (decrypted) {
          info.site_name = *decrypted;
        } else if (!info.canonical_host.empty()) {
          info.site_name = info.canonical_host; // Decryption failed, fallback to plaintext host
        }
      }
    }
  } 
    
  info.can_prompt = dict.FindBool("canPrompt").value_or(false);
  info.last_success_at_ms = dict.FindDouble("lastSuccessAtMs").value_or(0);
  info.is_learning = dict.FindBool("isLearning").value_or(false);
  info.requires_upgrade = dict.FindBool("requiresUpgrade").value_or(false);

  if (write_queue_->GetPending(site) ||
      write_queue_->GetVersion(site) != version) {
    // The user chose a permission here since the question went out, or the
    // backend hasn't confirmed their choice: theirs is newer than this
    // answer, and stands instead of it.
    info.status = ToBackendStatus(GetUserPermission(site));
    std::move(client_callback).Run(info);
    return;
  }

  // The backend is the source of truth: the copy follows it, "undecided"
  // (a site deleted in the web app) included.
  ApplyBackendPermission(site, info.status);
  if (info.status == BackendStatus::kUnknown) {
    permission_cache_.erase(site);
  } else {
    permission_cache_[site] = {info, base::TimeTicks::Now()};
  }
  std::move(client_callback).Run(info);
}

// ===========================================================================
// DETECTION SUPPORT
// ===========================================================================

int RagIngestionService::LoadAnonymousCopy(AnonPageLoader::Params params,
                                           AnonPageCallback callback) {
  int id = next_anon_request_id_++;
  anon_queue_.emplace_back(id, std::move(params), std::move(callback));
  StartQueuedAnonymousCopies();
  return id;
}

void RagIngestionService::CancelAnonymousCopy(int request_id) {
  if (request_id == 0) {
    return;
  }
  for (auto it = anon_queue_.begin(); it != anon_queue_.end(); ++it) {
    if (it->id == request_id) {
      anon_queue_.erase(it);
      return;
    }
  }
  if (running_anon_copies_.erase(request_id)) {
    StartQueuedAnonymousCopies();
  }
}

void RagIngestionService::StartQueuedAnonymousCopies() {
  while (running_anon_copies_.size() < kMaxAnonymousCopies &&
         !anon_queue_.empty()) {
    AnonRequest request = std::move(anon_queue_.front());
    anon_queue_.pop_front();
    RunningAnonCopy& copy = running_anon_copies_[request.id];
    copy.callback = std::move(request.callback);
    copy.loader = std::make_unique<AnonPageLoader>(
        std::move(request.params),
        base::BindOnce(&RagIngestionService::OnAnonymousCopyLoaded,
                       weak_factory_.GetWeakPtr(), request.id));
    copy.loader->Start();
  }
}

void RagIngestionService::OnAnonymousCopyLoaded(int request_id,
                                                rag_ingestion::AnonPage page) {
  auto it = running_anon_copies_.find(request_id);
  if (it == running_anon_copies_.end()) {
    return;
  }
  AnonPageCallback callback = std::move(it->second.callback);
  running_anon_copies_.erase(it);
  StartQueuedAnonymousCopies();
  if (callback) {
    std::move(callback).Run(std::move(page));
  }
}

std::optional<rag_ingestion::Verdict> RagIngestionService::GetCachedVerdict(
    const GURL& url) {
  return verdict_cache_.Get(url);
}

void RagIngestionService::CacheVerdict(const GURL& url,
                                       rag_ingestion::Verdict verdict) {
  verdict_cache_.Put(url, verdict);
}

void RagIngestionService::ForgetVerdict(const GURL& url) {
  verdict_cache_.Forget(url);
}

bool RagIngestionService::RecordIngestion(const GURL& url,
                                          std::string_view text) {
  return recent_ingestions_.Record(url, text);
}

void RagIngestionService::FetchRootPageMetadata(const GURL& root_url, 
                                                const GURL& original_url,
                                                const std::string& active_tab_title) {
  auto resource_request = std::make_unique<network::ResourceRequest>();
  resource_request->url = root_url;
  resource_request->credentials_mode = network::mojom::CredentialsMode::kOmit;

  auto loader = network::SimpleURLLoader::Create(std::move(resource_request), 
                                                 kMetadataTrafficAnnotation);
  // The permission is sent without metadata after this anyway.
  loader->SetTimeoutDuration(kMetadataDeadline);
  network::SimpleURLLoader* loader_ptr = loader.get();
  metadata_loaders_.insert(std::move(loader));
  
  loader_ptr->DownloadToString(
    profile_->GetSharedURLLoaderFactory().get(),
    base::BindOnce(&RagIngestionService::OnRootPageFetched,
                   weak_factory_.GetWeakPtr(),
                   loader_ptr,
                   original_url,
                   active_tab_title),
    1024 * 1024);
}

void RagIngestionService::OnRootPageFetched(network::SimpleURLLoader* loader_ptr,
                                            const GURL& original_url,
                                            const std::string& active_tab_title, 
                                            std::optional<std::string> response_body) {
  RagSiteMetadata metadata;
  metadata.title = active_tab_title;
  metadata.site_name = active_tab_title;

  std::string icon_url_str;
  std::string manifest_url_str;

  if (response_body) {
    std::string html = *response_body;

    if (metadata.title.empty()) {
      metadata.title = ExtractMetaTag(html, "og:title");
      if (metadata.title.empty()) metadata.title = ExtractMetaTag(html, "title");
      if (metadata.title.empty()) metadata.title = ExtractBestSiteName(html, original_url.DeprecatedGetOriginAsURL());
    }

    metadata.description = ExtractMetaTag(html, "og:description");
    if (metadata.description.empty()) metadata.description = ExtractMetaTag(html, "description");
    metadata.keywords = ExtractMetaTag(html, "keywords");

    icon_url_str = ExtractIconUrl(html, original_url.DeprecatedGetOriginAsURL());
    manifest_url_str = ExtractManifestUrl(html, original_url.DeprecatedGetOriginAsURL());
  } else {
    if (metadata.site_name.empty()) metadata.site_name = original_url.host();
    
    GURL origin = original_url.DeprecatedGetOriginAsURL();
    manifest_url_str = origin.Resolve("manifest.json").spec();
    icon_url_str = origin.Resolve("favicon.ico").spec();
  }

  auto it = metadata_loaders_.find(loader_ptr);
  if (it != metadata_loaders_.end()) metadata_loaders_.erase(it);

  if (!manifest_url_str.empty()) {
    FetchManifest(original_url, manifest_url_str, icon_url_str, std::move(metadata));
    return; 
  } else if (!icon_url_str.empty()) {
    FetchFavicon(original_url, GURL(icon_url_str), std::move(metadata));
    return; 
  }

  FinalizePermissionGrant(original_url, RagPermissionStatus::kAllowed, std::move(metadata));
}

void RagIngestionService::FetchFavicon(const GURL& original_url, 
                                       const GURL& icon_url, 
                                       RagSiteMetadata metadata) {
  favicon::FaviconService* favicon_service =
      ios::FaviconServiceFactory::GetForProfile(profile_, ServiceAccessType::EXPLICIT_ACCESS);

  if (!favicon_service) {
      FinalizePermissionGrant(original_url, RagPermissionStatus::kAllowed, std::move(metadata));
      return;
  }

  favicon_service->GetFaviconImageForPageURL(
      original_url,
      base::BindOnce(&RagIngestionService::OnNativeFaviconFetched,
                     weak_factory_.GetWeakPtr(), 
                     original_url, 
                     std::move(metadata)),
      &favicon_task_tracker_);
}

void RagIngestionService::OnNativeFaviconFetched(const GURL& original_url,
                                                 RagSiteMetadata metadata,
                                                 const favicon_base::FaviconImageResult& result) {
  if (!result.image.IsEmpty()) {
      scoped_refptr<base::RefCountedMemory> png_bytes = result.image.As1xPNGBytes();
      if (png_bytes && png_bytes->size() > 0) {
          metadata.icon_base64 = base::Base64Encode(*png_bytes);
          metadata.icon_mime_type = "image/png";
      }
  }

  FinalizePermissionGrant(original_url, RagPermissionStatus::kAllowed, std::move(metadata));
}

void RagIngestionService::OnFaviconFetched(network::SimpleURLLoader* loader_ptr,
                                           const GURL& original_url, 
                                           const GURL& icon_url,
                                           RagSiteMetadata metadata, 
                                           std::optional<std::string> response_body) {
  
  std::string network_mime_type;
  if (loader_ptr && loader_ptr->ResponseInfo()) {
    network_mime_type = loader_ptr->ResponseInfo()->mime_type;
  }

  std::string final_mime_type = "image/x-icon";
  std::string filename = base::ToLowerASCII(icon_url.path());

  if (!network_mime_type.empty() && network_mime_type != "application/octet-stream") {
      final_mime_type = network_mime_type;
  } else if (base::EndsWith(filename, ".png", base::CompareCase::SENSITIVE)) {
      final_mime_type = "image/png";
  } else if (base::EndsWith(filename, ".jpg", base::CompareCase::SENSITIVE) || 
             base::EndsWith(filename, ".jpeg", base::CompareCase::SENSITIVE)) {
      final_mime_type = "image/jpeg";
  } else if (base::EndsWith(filename, ".svg", base::CompareCase::SENSITIVE)) {
      final_mime_type = "image/svg+xml"; 
  }

  if (final_mime_type == "image/vnd.microsoft.icon" || 
      final_mime_type == "image/ico" ||
      base::EndsWith(filename, ".ico", base::CompareCase::SENSITIVE)) {
      final_mime_type = "image/x-icon";
  }

  bool is_valid_image = (final_mime_type.find("image/") != std::string::npos);

  if (is_valid_image && response_body) {
    std::string base64_icon = base::Base64Encode(*response_body);
    if (base64_icon.length() <= 135000) {
      metadata.icon_base64 = std::move(base64_icon);
      metadata.icon_mime_type = final_mime_type;
    }
  }
  
  FinalizePermissionGrant(original_url, RagPermissionStatus::kAllowed, std::move(metadata));
  
  auto it = metadata_loaders_.find(loader_ptr);
  if (it != metadata_loaders_.end()) metadata_loaders_.erase(it);
}

void RagIngestionService::FetchManifest(const GURL& original_url, 
                                        const std::string& manifest_url, 
                                        const std::string& icon_url, 
                                        RagSiteMetadata metadata) {
  auto request = std::make_unique<network::ResourceRequest>();
  request->url = GURL(manifest_url);
  request->credentials_mode = network::mojom::CredentialsMode::kOmit;

  auto loader = network::SimpleURLLoader::Create(std::move(request), kMetadataTrafficAnnotation);
  loader->SetTimeoutDuration(kMetadataDeadline);
  network::SimpleURLLoader* loader_ptr = loader.get();
  metadata_loaders_.insert(std::move(loader));
  
  loader_ptr->DownloadToString(
    profile_->GetSharedURLLoaderFactory().get(),
    base::BindOnce(&RagIngestionService::OnManifestFetched,
                   weak_factory_.GetWeakPtr(),
                   loader_ptr, original_url, icon_url, std::move(metadata)),
    512 * 1024);
}

void RagIngestionService::OnManifestFetched(network::SimpleURLLoader* loader_ptr,
                                            const GURL& original_url, 
                                            const std::string& icon_url,
                                            RagSiteMetadata metadata, 
                                            std::optional<std::string> response_body) {
  if (response_body) {
    std::optional<base::Value> parsed = base::JSONReader::Read(*response_body, 
        base::JSON_PARSE_CHROMIUM_EXTENSIONS);

    if (parsed && parsed->is_dict()) {
      const auto& dict = parsed->GetDict();
      const std::string* name = dict.FindString("name");
      const std::string* short_name = dict.FindString("short_name");
      
      if (name && !name->empty()) {
        metadata.site_name = *name;
      } else if (short_name && !short_name->empty()) {
        metadata.site_name = *short_name;
      }

      if (icon_url.empty()) {
        const base::ListValue* icons = dict.FindList("icons");
        if (icons && !icons->empty() && icons->front().is_dict()) {
          const std::string* src = icons->front().GetDict().FindString("src");
          if (src) {
            FetchFavicon(original_url, original_url.Resolve(*src), std::move(metadata));
            return;
          }
        }
      }
    }
  }

  auto it = metadata_loaders_.find(loader_ptr);
  if (it != metadata_loaders_.end()) metadata_loaders_.erase(it);

  if (!icon_url.empty()) {
    FetchFavicon(original_url, GURL(icon_url), std::move(metadata));
  } else {
    FinalizePermissionGrant(original_url, RagPermissionStatus::kAllowed, std::move(metadata));
  }
}

void RagIngestionService::FinalizePermissionGrant(const GURL& url, 
                                                  RagPermissionStatus status, 
                                                  const RagSiteMetadata& metadata) {
  const GURL site = CanonicalSiteUrl(url);
  auto it = metadata_waits_.find(site);
  if (it == metadata_waits_.end()) {
    // The deadline sent it without.
    return;
  }
  rag_ingestion::PermissionWriteQueue::SendCallback done =
      std::move(it->second.done);
  metadata_waits_.erase(it);
  SendPermissionToBackend(site, status, metadata, std::move(done));
}

std::string RagIngestionService::ExtractBestSiteName(const std::string& html, const GURL& root_url) {
  std::string site_name;

  site_name = ExtractMetaTag(html, "og:site_name");
  if (!site_name.empty()) return site_name;

  site_name = ExtractMetaTag(html, "apple-mobile-web-app-title");
  if (!site_name.empty()) return site_name;

  site_name = ExtractMetaTag(html, "application-name");
  if (!site_name.empty()) return site_name;

  site_name = ExtractMetaTag(html, "og:title");
  if (!site_name.empty()) return site_name;

  std::string raw_title;
  if (re2::RE2::PartialMatch(html, "(?is)<title[^>]*>(.*?)</title>", &raw_title)) {
      raw_title = base::UTF16ToUTF8(base::UnescapeForHTML(base::UTF8ToUTF16(raw_title)));
      base::TrimWhitespaceASCII(raw_title, base::TRIM_ALL, &raw_title);
      if (!raw_title.empty()) return raw_title;
  }

  site_name = ExtractMetaTag(html, "title"); 
  if (!site_name.empty()) return site_name;

  return std::string(root_url.host());
}

std::string RagIngestionService::ExtractManifestUrl(const std::string& html, const GURL& root_url) {
  size_t rel_pos = html.find("rel=\"manifest\"");
  if (rel_pos != std::string::npos) {
    size_t link_start = html.rfind("<link", rel_pos);
    if (link_start != std::string::npos) {
      size_t href_pos = html.find("href=\"", link_start);
      if (href_pos != std::string::npos && href_pos < html.find(">", link_start)) {
        href_pos += 6;
        size_t href_end = html.find("\"", href_pos);
        if (href_end != std::string::npos) {
          std::string href_val = html.substr(href_pos, href_end - href_pos);
          return root_url.Resolve(href_val).spec();
        }
      }
    }
  }
  return "";
}

std::string RagIngestionService::ExtractMetaTag(const std::string& html, const std::string& key) {
  std::string value;
  
  std::string pattern1 = "(?i)<meta[^>]+(?:name|property)\\s*=\\s*['\"]" + key + "['\"][^>]+content\\s*=\\s*['\"]([^'\"]+)['\"]";
  if (re2::RE2::PartialMatch(html, pattern1, &value)) {
      return base::UTF16ToUTF8(base::UnescapeForHTML(base::UTF8ToUTF16(value)));
  }

  std::string pattern2 = "(?i)<meta[^>]+content\\s*=\\s*['\"]([^'\"]+)['\"][^>]+(?:name|property)\\s*=\\s*['\"]" + key + "['\"]";
  if (re2::RE2::PartialMatch(html, pattern2, &value)) {
      return base::UTF16ToUTF8(base::UnescapeForHTML(base::UTF8ToUTF16(value)));
  }

  return "";
}

std::string RagIngestionService::ExtractIconUrl(const std::string& html, const GURL& root_url) {
  std::string href_val;

  if (re2::RE2::PartialMatch(html, 
          "(?i)<link[^>]*rel\\s*=\\s*['\"](?:shortcut\\s+)?icon['\"][^>]*href\\s*=\\s*['\"]([^'\"]+)['\"]", 
          &href_val)) {
      return root_url.Resolve(href_val).spec();
  }

  if (re2::RE2::PartialMatch(html, 
          "(?i)<link[^>]*href\\s*=\\s*['\"]([^'\"]+)['\"][^>]*rel\\s*=\\s*['\"](?:shortcut\\s+)?icon['\"]", 
          &href_val)) {
      return root_url.Resolve(href_val).spec();
  }

  return root_url.Resolve("/favicon.ico").spec();
}

// ===========================================================================
// FLOW C: PASSIVE LEARNING PIPELINE
// ===========================================================================

std::string RagIngestionService::GetRawPrivateKeyBase64() const {
  if (auto* storage = JatterTokenStorage::GetOrCreate(profile_)) {
    return storage->GetRawPrivateKey().value_or("");
  }
  return "";
}

std::string RagIngestionService::GetPrivateKeyBase64() const {
  if (auto* storage = JatterTokenStorage::GetOrCreate(profile_)) {
    return storage->GetPrivateKey().value_or("");
  }
  return "";
}

std::string RagIngestionService::FilterMhtmlToTextOnly(const std::string& mhtml) {
  if (mhtml.empty()) return mhtml;

  std::string_view mhtml_view(mhtml);

  std::string boundary_marker = "boundary=\"";
  size_t boundary_start = mhtml_view.find(boundary_marker);
  std::string_view boundary;

  if (boundary_start != std::string_view::npos) {
    boundary_start += boundary_marker.length();
    size_t boundary_end = mhtml_view.find("\"", boundary_start);
    if (boundary_end != std::string_view::npos) {
      boundary = mhtml_view.substr(boundary_start, boundary_end - boundary_start);
    }
  } else {
    boundary_marker = "boundary=";
    boundary_start = mhtml_view.find(boundary_marker);
    if (boundary_start != std::string_view::npos) {
      boundary_start += boundary_marker.length();
      size_t boundary_end = mhtml_view.find("\r\n", boundary_start);
      if (boundary_end != std::string_view::npos) {
        boundary = mhtml_view.substr(boundary_start, boundary_end - boundary_start);
      }
    }
  }

  if (boundary.empty()) {
#ifndef JATTER_PRODUCTION_MODE
    LOG(WARNING) << "[RAG-iOS] Failed to parse MHTML boundary. Sending full file.";
#endif
    return mhtml;
  }

  std::string part_separator = "--" + std::string(boundary);
  std::string filtered_mhtml;
  filtered_mhtml.reserve(mhtml.size() / 4); 

  size_t pos = 0;
  size_t next_pos = mhtml_view.find(part_separator, pos);

  if (next_pos == std::string_view::npos) {
    return mhtml;
  }

  filtered_mhtml += mhtml_view.substr(0, next_pos);

  while (next_pos != std::string_view::npos) {
    pos = next_pos + part_separator.length();

    if (pos < mhtml_view.length() && mhtml_view[pos] == '-' && mhtml_view[pos + 1] == '-') {
      break; 
    }

    next_pos = mhtml_view.find(part_separator, pos);
    size_t part_end = (next_pos != std::string_view::npos) ? next_pos : mhtml_view.length();
    
    std::string_view part = mhtml_view.substr(pos, part_end - pos);

    size_t headers_end = part.find("\r\n\r\n");
    if (headers_end == std::string_view::npos) {
        headers_end = part.find("\n\n"); 
    }
    
    if (headers_end != std::string_view::npos) {
      std::string_view headers = part.substr(0, headers_end);
      std::string headers_lower = base::ToLowerASCII(headers);

      if (headers_lower.find("content-type: text/html") != std::string::npos) {
        filtered_mhtml += part_separator;
        filtered_mhtml += part;
      }
    }
  }

  filtered_mhtml += part_separator + "--\r\n";
  filtered_mhtml.shrink_to_fit();

  return filtered_mhtml;
}

void RagIngestionService::StartDocumentIngestion(const GURL& url,
                                                 const std::string& page_title,
                                                 std::string file_bytes,
                                                 const std::string& mime_type,
                                                 const std::string& filename) {
  constexpr size_t kMaxProcessableBytes = 50 * 1024 * 1024; 
  if (file_bytes.size() > kMaxProcessableBytes) {
    return;
  }
  WhenUploadAllowed(
      url, base::BindOnce(&RagIngestionService::IngestDocumentIfAllowed,
                          weak_factory_.GetWeakPtr(), url, page_title,
                          std::move(file_bytes), mime_type, filename));
}

void RagIngestionService::IngestDocumentIfAllowed(const GURL& url,
                                                  const std::string& page_title,
                                                  std::string file_bytes,
                                                  const std::string& mime_type,
                                                  const std::string& filename,
                                                  bool allowed) {
  if (!allowed) {
    LogUploadNotAllowed(url);
    return;
  }

  std::string filtered_bytes = file_bytes;
  if (mime_type == "multipart/related") {
    filtered_bytes = FilterMhtmlToTextOnly(file_bytes); 
  }

  if (filtered_bytes.size() > 10 * 1024 * 1024) {
    return;
  }

  if (!network_client_) return;

  network_client_->UploadRawDocument(
      url, page_title, filtered_bytes, mime_type, filename,
      base::BindOnce(&RagIngestionService::OnDocumentParsed,
                     weak_factory_.GetWeakPtr(), url));
}

void RagIngestionService::OnDocumentParsed(const GURL& url, std::optional<base::Value> result) {
  if (!result || !result->is_dict()) return;

  base::DictValue& document_text = result->GetDict();
  base::ListValue* text_records = document_text.FindList("textRecords");
  if (!text_records) return;

  for (auto& item : *text_records) {
    if (item.is_dict()) {
      base::DictValue& record = item.GetDict();
      const std::string* clear_text = record.FindString("text");
      
      if (clear_text) {
        std::string encrypted_text = EncryptSingleString(*clear_text); 
        record.Set("text", encrypted_text);
      }
    }
  }

  network_client_->IngestEncryptedDocument(url, std::move(document_text), base::DoNothing());
}

void RagIngestionService::StartPassiveLearningPipeline(const GURL& url, 
                                                       const std::string& canonical_host,
                                                       const std::string& page_title,
                                                       const std::string& inner_text) {
  if (!network_client_) return;
  WhenUploadAllowed(
      url, base::BindOnce(&RagIngestionService::ChunkDocumentIfAllowed,
                          weak_factory_.GetWeakPtr(), url, canonical_host,
                          page_title, inner_text));
}

void RagIngestionService::ChunkDocumentIfAllowed(
    const GURL& url,
    const std::string& canonical_host,
    const std::string& page_title,
    std::string inner_text,
    bool allowed) {
  if (!allowed) {
    LogUploadNotAllowed(url);
    return;
  }
  if (!network_client_) return;
  
  if (GetRawPrivateKeyBase64().empty()) {
#ifndef JATTER_PRODUCTION_MODE
    LOG(WARNING) << "[RAG-iOS] Cannot start passive learning: Private key is missing.";
#endif
    return;
  }

  LOG(INFO) << "[RAG-iOS] Starting Passive Learning for: " << url.spec();

  network_client_->ChunkDocument(
      url,
      canonical_host,
      page_title,
      inner_text,
      base::BindOnce(&RagIngestionService::OnDocumentChunked,
                     weak_factory_.GetWeakPtr(), 
                     url));
}

void RagIngestionService::OnDocumentChunked(const GURL& url, std::optional<base::Value> result) {
  if (!result || !result->is_dict()) {
#ifndef JATTER_PRODUCTION_MODE
    LOG(ERROR) << "[RAG-iOS] chunkDocument API failed.";
#endif
    return;
  }

  const base::ListValue* chunks_list = result->GetDict().FindList("chunks");
  if (!chunks_list || chunks_list->empty()) {
#ifndef JATTER_PRODUCTION_MODE
    LOG(WARNING) << "[RAG-iOS] chunkDocument returned no chunks.";
#endif
    return;
  }

  std::vector<std::string> chunks;
  for (const auto& item : *chunks_list) {
    if (item.is_string()) {
      chunks.push_back(item.GetString());
    }
  }

  network_client_->EmbedChunks(
      chunks,
      base::BindOnce(&RagIngestionService::OnChunksEmbedded,
                     weak_factory_.GetWeakPtr(), 
                     url, 
                     chunks));
}

void RagIngestionService::OnChunksEmbedded(const GURL& url, 
                                           std::vector<std::string> chunks, 
                                           std::optional<base::Value> result) {
  if (!result || !result->is_dict()) {
#ifndef JATTER_PRODUCTION_MODE
    LOG(ERROR) << "[RAG-iOS] embedChunks API failed.";
#endif
    return;
  }

  const base::ListValue* vectors_list = result->GetDict().FindList("vectors");
  if (!vectors_list || vectors_list->size() != chunks.size()) {
#ifndef JATTER_PRODUCTION_MODE
    LOG(ERROR) << "[RAG-iOS] embedChunks returned mismatched or empty vectors.";
#endif
    return;
  }

  std::vector<std::vector<double>> vectors;
  for (const auto& item : *vectors_list) {
    std::vector<double> single_vector;
    if (item.is_list()) {
      for (const auto& num : item.GetList()) {
        if (num.is_double() || num.is_int()) {
          single_vector.push_back(num.GetDouble());
        }
      }
    }
    vectors.push_back(std::move(single_vector));
  }

  std::vector<std::string> encrypted_chunks = EncryptChunks(chunks);
  if (encrypted_chunks.empty()) {
#ifndef JATTER_PRODUCTION_MODE
     LOG(ERROR) << "[RAG-iOS] Encryption failed. Aborting ingestion.";
#endif
     return;
  }

  network_client_->IngestDocument(
      url, 
      encrypted_chunks, 
      vectors,
      base::BindOnce([]() {
        LOG(INFO) << "[RAG-iOS] Passive Learning pipeline completed successfully.";
      }));
}

std::vector<std::string> RagIngestionService::EncryptChunks(
    const std::vector<std::string>& chunks) {
  
  std::vector<std::string> encrypted_chunks;

  std::string raw_key;
  if (!base::Base64Decode(GetRawPrivateKeyBase64(), &raw_key)) {
    return encrypted_chunks;
  }

  if (raw_key.size() != 32) { 
    return encrypted_chunks;
  }

  for (const std::string& chunk : chunks) {
    std::string encrypted = JatterEncryptor::Encrypt(chunk, raw_key);
    if (!encrypted.empty()) {
      encrypted_chunks.push_back(encrypted);
    }
  }

  return encrypted_chunks;
}

std::string RagIngestionService::EncryptSingleString(const std::string& clear_text) {
  if (clear_text.empty()) {
    return "";
  }

  std::string raw_key;
  if (!base::Base64Decode(GetRawPrivateKeyBase64(), &raw_key)) {
    return "";
  }

  if (raw_key.size() != 32) { 
    return "";
  }

  return JatterEncryptor::Encrypt(clear_text, raw_key);
}
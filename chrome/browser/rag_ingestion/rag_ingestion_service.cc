// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/rag_ingestion/rag_ingestion_service.h"

#include <string_view>
#include <tuple>

#include "base/auto_reset.h"
#include "base/base64.h"
#include "base/containers/span.h"
#include "base/files/file_util.h"
#include "base/functional/callback_helpers.h"
#include "base/json/json_reader.h"
#include "base/logging.h"
#include "base/numerics/safe_conversions.h"
#include "base/strings/escape.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "base/task/single_thread_task_runner.h"
#include "base/task/thread_pool.h"
#include "base/time/time.h"
#include "build/build_config.h"
#include "chrome/browser/content_settings/host_content_settings_map_factory.h"
#include "chrome/browser/favicon/favicon_service_factory.h"
#include "chrome/browser/jatter/jatter_token_storage.h"
#include "chrome/browser/jatter/encryption/jatter_encryptor.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/rag_ingestion/rag_ingestion_anon_loader.h"
#if !BUILDFLAG(IS_ANDROID)
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface_iterator.h"
#include "chrome/browser/ui/rag_ingestion/rag_ingestion_page_action_controller.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#endif
#include "chrome/services/rag_ingestion_pdf/public/mojom/rag_ingestion_pdf.mojom.h"
#include "components/content_settings/core/browser/host_content_settings_map.h"
#include "components/content_settings/core/common/content_settings_types.h"
#include "components/favicon/core/favicon_service.h"
#include "components/rag_ingestion/core/site_permission.h"
#include "content/public/browser/download_manager.h"
#include "content/public/browser/service_process_host.h"
#include "content/public/browser/storage_partition.h"
#include "content/public/browser/storage_partition_config.h"
#include "crypto/random.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "sandbox/policy/mojom/sandbox.mojom.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"
#include "services/network/public/mojom/url_response_head.mojom.h"
#include "third_party/boringssl/src/include/openssl/cipher.h"
#include "third_party/blink/public/common/storage_key/storage_key.h"
#include "third_party/boringssl/src/include/openssl/evp.h"
#include "third_party/re2/src/re2/re2.h"
#include "ui/gfx/image/image_skia.h"
#include "ui/gfx/codec/png_codec.h"

namespace content {
template <>
inline sandbox::mojom::Sandbox GetServiceSandboxType<rag_ingestion::mojom::PdfTextExtractor>() {
  return sandbox::mojom::Sandbox::kUtility;
}
}  // namespace content

namespace {

using rag_ingestion::CanonicalSiteUrl;
using rag_ingestion::kAllowedPermissionCacheDuration;
using rag_ingestion::kBlockedPermissionCacheDuration;
using rag_ingestion::kMaxStalePermissionAge;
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
void LogUploadNotAllowed(const GURL& url) {
#ifndef JATTER_PRODUCTION_MODE
  LOG(INFO) << "[RAG] Not uploading: the backend doesn't allow learning "
            << url.host();
#endif
}

ContentSetting CombineSettings(ContentSetting a, ContentSetting b) {
  if (a == CONTENT_SETTING_BLOCK || b == CONTENT_SETTING_BLOCK) {
    return CONTENT_SETTING_BLOCK;
  }
  if (a == CONTENT_SETTING_ALLOW || b == CONTENT_SETTING_ALLOW) {
    return CONTENT_SETTING_ALLOW;
  }
  return CONTENT_SETTING_DEFAULT;
}

constexpr size_t kMaxFilteredPageBytes = 10 * 1024 * 1024;

// A partition whose clearing never reports back is reused after this anyway,
// so that one stuck clearing doesn't stop every later check.
constexpr base::TimeDelta kMaxAnonymousSlotClearTime = base::Seconds(5);

content::StoragePartitionConfig AnonymousPartition(Profile* profile,
                                                   size_t slot) {
  return content::StoragePartitionConfig::Create(
      profile, base::StrCat({"jatter_anon_", base::NumberToString(slot)}),
      /*partition_name=*/"", /*in_memory=*/true);
}

std::string GetIngestionMimeType(download::DownloadItem* item) {
  std::string network_mime = base::ToLowerASCII(item->GetMimeType());
  
  // Always prefer the final target path on disk.
  base::FilePath path = item->GetTargetFilePath();
  if (path.empty()) {
    path = base::FilePath::FromUTF8Unsafe(item->GetSuggestedFilename());
  }

  // path.Extension() returns std::wstring on Windows and std::string on Mac.
  // By wrapping it in base::FilePath(), we can safely call AsUTF8Unsafe() everywhere.
  std::string ext = base::ToLowerASCII(base::FilePath(path.Extension()).AsUTF8Unsafe());

  // Extension is the source of truth, network mime is the fallback
  if (ext == ".pdf" || network_mime == "application/pdf") {
    return "application/pdf";
  } else if (ext == ".docx") {
    return "application/vnd.openxmlformats-officedocument.wordprocessingml.document";
  } else if (ext == ".xlsx") {
    return "application/vnd.openxmlformats-officedocument.spreadsheetml.sheet";
  } else if (ext == ".pptx") {
    return "application/vnd.openxmlformats-officedocument.presentationml.presentation";
  } else if (ext == ".rtf" || network_mime == "application/rtf" || network_mime == "text/rtf") {
    return "application/rtf"; 
  }
  
  return ""; 
}

} // namespace

// // Loop 1: How often to trigger the "Re-crawl check" (The "N hours")
// constexpr base::TimeDelta kIngestTriggerInterval = base::Hours(1);

// // Loop 2: How often to poll for new jobs
// constexpr base::TimeDelta kPollingInterval = base::Seconds(30);

// [ADD] Traffic Annotation for the Metadata Fetcher
constexpr net::NetworkTrafficAnnotationTag kMetadataTrafficAnnotation =
    net::DefineNetworkTrafficAnnotation("rag_ingestion_metadata", R"(
        semantics {
          sender: "RAG Ingestion Service"
          description: "Fetches website root page and favicon to extract visual metadata (title, icon) when the user grants ingestion permission."
          trigger: "User clicks 'Allow' on the RAG Ingestion permission prompt."
          data: "None (Anonymous request)."
          destination: WEBSITE
        }
        policy {
          cookies_allowed: NO
          setting: "This feature is strictly opt-in."
        })");

void RagIngestionService::InitializeDownloadObserver() {
  content::DownloadManager* download_manager = profile_->GetDownloadManager();
  if (download_manager && !download_manager_observation_.IsObserving()) {
    download_manager_observation_.Observe(download_manager);
  }
}

void RagIngestionService::ManagerGoingDown(content::DownloadManager* manager) {
  download_manager_observation_.Reset();
}

RagIngestionService::AnonSlot::AnonSlot() = default;
RagIngestionService::AnonSlot::~AnonSlot() = default;

RagIngestionService::AnonRequest::AnonRequest(int id,
                                              const GURL& url,
                                              AnonPageCallback callback)
    : id(id), url(url), callback(std::move(callback)) {}
RagIngestionService::AnonRequest::AnonRequest(AnonRequest&&) = default;
RagIngestionService::AnonRequest& RagIngestionService::AnonRequest::operator=(
    AnonRequest&&) = default;
RagIngestionService::AnonRequest::~AnonRequest() = default;

RagIngestionService::MetadataWait::MetadataWait() = default;
RagIngestionService::MetadataWait::MetadataWait(MetadataWait&&) = default;
RagIngestionService::MetadataWait& RagIngestionService::MetadataWait::operator=(
    MetadataWait&&) = default;
RagIngestionService::MetadataWait::~MetadataWait() = default;

RagIngestionService::RagIngestionService(Profile* profile)
    : profile_(profile) {
  network_client_ = std::make_unique<RagIngestionNetworkClient>(profile);
  // The queue is this class's, and gone with it.
  write_queue_ = std::make_unique<rag_ingestion::PermissionWriteQueue>(
      profile_->GetPrefs(),
      base::BindRepeating(&RagIngestionService::SendPermission,
                          base::Unretained(this)));
  // StartServiceLoops();
  if (HostContentSettingsMap* map = HostContentSettingsMapFactory::GetForProfile(profile_)) {
      map->AddObserver(this);
  }

  base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE,
      base::BindOnce(&RagIngestionService::InitializeDownloadObserver,
                     weak_factory_.GetWeakPtr()));
  base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE,
      base::BindOnce(&RagIngestionService::InitializePermissionSync,
                     weak_factory_.GetWeakPtr()));
}

RagIngestionService::~RagIngestionService() = default;

RagIngestionService::BackendPermissionInfo::BackendPermissionInfo() = default;
RagIngestionService::BackendPermissionInfo::BackendPermissionInfo(
    const BackendPermissionInfo&) = default;
RagIngestionService::BackendPermissionInfo::~BackendPermissionInfo() = default;

void RagIngestionService::Shutdown() {  
  // Cancel and clean up any pending concurrent network requests
  metadata_loaders_.clear();

  // Choices still waiting for the backend are in prefs, for the next start.
  tokens_subscription_ = {};
  metadata_waits_.clear();
  write_queue_.reset();

  // Close the hidden pages before the profile goes.
  anon_queue_.clear();
  for (AnonSlot& slot : anon_slots_) {
    slot.loader.reset();
    slot.callback.Reset();
  }

  download_manager_observation_.Reset();

  if (HostContentSettingsMap* map = HostContentSettingsMapFactory::GetForProfile(profile_)) {
      map->RemoveObserver(this);
  }
}

std::string RagIngestionService::GetRawPrivateKeyBase64() const {
  if (auto* storage = JatterTokenStorage::GetOrCreate(profile_)) {
    return storage->GetRawPrivateKey().value_or("");
  }
  return "";
}

// Returns the active base64-encoded private key only if a complete, valid pair exists
std::string RagIngestionService::GetPrivateKeyBase64() const {
  if (auto* storage = JatterTokenStorage::GetOrCreate(profile_)) {
    return storage->GetPrivateKey().value_or("");
  }
  return "";
}

// ===========================================================================
// FLOW A: USER PERMISSION (DISK)
// ===========================================================================

RagIngestionService::UserPermission RagIngestionService::GetUserPermission(const GURL& url) {
  HostContentSettingsMap* map = HostContentSettingsMapFactory::GetForProfile(profile_);
  // One setting per site, as the backend keeps one permission per site.
  const GURL site = CanonicalSiteUrl(url);
  if (!map || !site.is_valid()) {
    return UserPermission::kUndecided;
  }
  return ToUserPermission(
      map->GetContentSetting(site, site, ContentSettingsType::RAG_INGESTION));
}

void RagIngestionService::SetUserPermission(const GURL& url, UserPermission status) {
  HostContentSettingsMap* map = HostContentSettingsMapFactory::GetForProfile(profile_);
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
  HostContentSettingsMap* map = HostContentSettingsMapFactory::GetForProfile(profile_);
  const GURL changed(primary_pattern.ToString());
  const GURL site = CanonicalSiteUrl(changed);
  if (!map || !changed.is_valid() || !site.is_valid()) {
    // Many sites at once, such as every site's setting cleared. That clears
    // the copy, not the user's choices: the backend's answers fill it again.
    permission_cache_.clear();
    return;
  }

  if (primary_pattern != ContentSettingsPattern::FromURLNoWildcard(site)) {
    // Set under another address of the site, as chrome://settings may: moved
    // to the site's own, which is the one read.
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

  const UserPermission status = GetUserPermission(site);
  // The backend's last answer about the site predates this choice.
  permission_cache_.erase(site);
  write_queue_->Add(site, ToSitePermission(status));
#if !BUILDFLAG(IS_ANDROID)
  UpdateTabsForSite(site, status);
#endif
}

#if !BUILDFLAG(IS_ANDROID)
void RagIngestionService::UpdateTabsForSite(const GURL& site,
                                            UserPermission status) {
  for (BrowserWindowInterface* bwi : GetAllBrowserWindowInterfaces()) {
    if (bwi->GetProfile() != profile_) {
      continue;
    }
    TabStripModel* tabs = bwi->GetTabStripModel();
    for (int i = 0; i < tabs->count(); ++i) {
      content::WebContents* wc = tabs->GetWebContentsAt(i);
      if (!wc || CanonicalSiteUrl(wc->GetLastCommittedURL()) != site) {
        continue;
      }
      if (auto* controller = RagIngestionPageActionController::FromWebContents(wc)) {
        if (status == UserPermission::kGranted) controller->ShowActiveState();
        else if (status == UserPermission::kDenied) controller->ShowDisabledState();
        else controller->ShowOfferState();
      }
    }
  }
}

std::pair<GURL, std::string> RagIngestionService::FindOpenPage(
    const GURL& site) {
  for (BrowserWindowInterface* bwi : GetAllBrowserWindowInterfaces()) {
    if (bwi->GetProfile() != profile_) {
      continue;
    }
    TabStripModel* tabs = bwi->GetTabStripModel();
    for (int i = 0; i < tabs->count(); ++i) {
      content::WebContents* wc = tabs->GetWebContentsAt(i);
      // The renderer's title is right for single-page apps and login walls.
      if (wc && CanonicalSiteUrl(wc->GetLastCommittedURL()) == site) {
        return {wc->GetLastCommittedURL(), base::UTF16ToUTF8(wc->GetTitle())};
      }
    }
  }
  return {GURL(), std::string()};
}
#endif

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
  HostContentSettingsMap* map = HostContentSettingsMapFactory::GetForProfile(profile_);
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
  LOG(INFO) << "[RAG] Another Jatter user signed in: forgetting the site "
               "permissions of the last one.";
#endif
  write_queue_->Clear();
  permission_cache_.clear();
  metadata_waits_.clear();
  if (HostContentSettingsMap* map =
          HostContentSettingsMapFactory::GetForProfile(profile_)) {
    base::AutoReset<bool> updating(&updating_copy_, true);
    map->ClearSettingsForOneType(ContentSettingsType::RAG_INGESTION);
  }
}

void RagIngestionService::ApplyBackendPermission(const GURL& site,
                                                 BackendStatus status) {
  HostContentSettingsMap* map = HostContentSettingsMapFactory::GetForProfile(profile_);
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

  GURL page_url;
  std::string title;
#if !BUILDFLAG(IS_ANDROID)
  std::tie(page_url, title) = FindOpenPage(site);
#endif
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

// ===========================================================================
// FLOW B: BACKEND STATUS (NETWORK)
// ===========================================================================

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
    base::TimeDelta max_age = info.status == BackendStatus::kKnownAllowed
                                  ? kAllowedPermissionCacheDuration
                                  : kBlockedPermissionCacheDuration;
    if (base::TimeTicks::Now() - cached->second.fetched < max_age) {
      // Asynchronous, like the network answer.
      base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
          FROM_HERE, base::BindOnce(std::move(callback), info));
      return;
    }
  }

  // Ask Network Client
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
    // [REQ 8] Network or parsing error occurred
    LOG(ERROR) << "[RAG] getIngestionPermission API failed.";
    auto cached = permission_cache_.find(site);
    if (cached != permission_cache_.end() &&
        base::TimeTicks::Now() - cached->second.fetched <
            kMaxStalePermissionAge) {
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

  // Parse specific UI keys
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
    
  // 'lastSuccessAtMs' might be parsed as a double or int depending on size
  info.last_success_at_ms = dict.FindDouble("lastSuccessAtMs").value_or(0);
  info.is_learning = dict.FindBool("isLearning").value_or(false);

  std::optional<bool> requires_upgrade = dict.FindBool("requiresUpgrade");
  if (requires_upgrade.has_value()) {
      info.requires_upgrade = requires_upgrade.value();
  } else {
      info.requires_upgrade = false; // Safe default
  }
  
#ifndef JATTER_PRODUCTION_MODE
  LOG(INFO) << "[RAG] Backend Status Check: " << (int)info.status;
#endif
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

int RagIngestionService::LoadAnonymousCopy(const GURL& url,
                                           AnonPageCallback callback) {
  int id = next_anon_request_id_++;
  anon_queue_.emplace_back(id, url, std::move(callback));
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
  for (size_t i = 0; i < anon_slots_.size(); ++i) {
    if (anon_slots_[i].loader && anon_slots_[i].request_id == request_id) {
      ReleaseAnonymousSlot(i);
      return;
    }
  }
}

void RagIngestionService::StartQueuedAnonymousCopies() {
  for (size_t i = 0; i < anon_slots_.size() && !anon_queue_.empty(); ++i) {
    AnonSlot& slot = anon_slots_[i];
    if (slot.loader || slot.clearing) {
      continue;
    }
    AnonRequest request = std::move(anon_queue_.front());
    anon_queue_.pop_front();
    slot.request_id = request.id;
    slot.callback = std::move(request.callback);
    slot.loader = std::make_unique<AnonPageLoader>(
        profile_, AnonymousPartition(profile_, i), request.url,
        base::BindOnce(&RagIngestionService::OnAnonymousCopyLoaded,
                       weak_factory_.GetWeakPtr(), i));
    slot.loader->Start();
  }
}

void RagIngestionService::OnAnonymousCopyLoaded(size_t slot,
                                                rag_ingestion::AnonPage page) {
  AnonPageCallback callback = std::move(anon_slots_[slot].callback);
  ReleaseAnonymousSlot(slot);
  if (callback) {
    std::move(callback).Run(std::move(page));
  }
}

void RagIngestionService::ReleaseAnonymousSlot(size_t slot) {
  AnonSlot& s = anon_slots_[slot];
  s.loader.reset();
  s.callback.Reset();
  s.request_id = 0;
  s.clearing = true;
  const int generation = ++s.clear_generation;
  // The next copy starts with no cookies or storage from this one. The HTTP
  // cache stays: it holds only what anonymous loads fetched, and spares the
  // next check on the same site its scripts and styles.
  content::StoragePartition* partition =
      profile_->GetStoragePartition(AnonymousPartition(profile_, slot));
  partition->ClearData(
      content::StoragePartition::REMOVE_DATA_MASK_ALL &
          ~content::StoragePartition::REMOVE_DATA_MASK_SHADER_CACHE,
      blink::StorageKey(), base::Time(), base::Time::Max(),
      base::BindOnce(&RagIngestionService::OnAnonymousSlotCleared,
                     weak_factory_.GetWeakPtr(), slot, generation));
  base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
      FROM_HERE,
      base::BindOnce(&RagIngestionService::OnAnonymousSlotCleared,
                     weak_factory_.GetWeakPtr(), slot, generation),
      kMaxAnonymousSlotClearTime);
}

void RagIngestionService::OnAnonymousSlotCleared(size_t slot, int generation) {
  AnonSlot& s = anon_slots_[slot];
  if (!s.clearing || s.clear_generation != generation) {
    return;
  }
  s.clearing = false;
  StartQueuedAnonymousCopies();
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

// // ===========================================================================
// // FLOW C: INGESTION TRIGGER
// // ===========================================================================

// ===========================================================================
// Metadata Extraction
// ===========================================================================

void RagIngestionService::FetchRootPageMetadata(const GURL& root_url, 
                                                const GURL& original_url,
                                                const std::string& active_tab_title) {
  auto resource_request = std::make_unique<network::ResourceRequest>();
  resource_request->url = root_url;
  resource_request->credentials_mode = network::mojom::CredentialsMode::kOmit;

  auto url_loader_factory = profile_->GetDefaultStoragePartition()
                                ->GetURLLoaderFactoryForBrowserProcess();

  auto loader = network::SimpleURLLoader::Create(std::move(resource_request), 
                                                 kMetadataTrafficAnnotation);
  // The permission is sent without metadata after this anyway.
  loader->SetTimeoutDuration(kMetadataDeadline);

  // Grab the raw pointer before moving ownership into the set
  network::SimpleURLLoader* loader_ptr = loader.get();
  metadata_loaders_.insert(std::move(loader));
  
  loader_ptr->DownloadToString(
    url_loader_factory.get(),
    base::BindOnce(&RagIngestionService::OnRootPageFetched,
                   weak_factory_.GetWeakPtr(),
                   loader_ptr, // Pass the pointer to the callback for cleanup
                   original_url,
                   active_tab_title),
    1024 * 1024);
}

void RagIngestionService::OnRootPageFetched(network::SimpleURLLoader* loader_ptr,
                                            const GURL& original_url,
                                            const std::string& active_tab_title, 
                                            std::optional<std::string> response_body) {
  RagSiteMetadata metadata;
  
  // 1. THE BROWSER IS THE SOURCE OF TRUTH. Use it first!
  metadata.title = active_tab_title;
  metadata.site_name = active_tab_title;

  std::string icon_url_str;
  std::string manifest_url_str;

  if (response_body) {
    std::string html = *response_body;

    // 2. Only scrape if the tab didn't have a good title
    if (metadata.title.empty()) {
      metadata.title = ExtractMetaTag(html, "og:title");
      if (metadata.title.empty()) {
        metadata.title = ExtractMetaTag(html, "title");
      }
      if (metadata.title.empty()) {
        metadata.title = ExtractBestSiteName(html, original_url.DeprecatedGetOriginAsURL());
      }
    }

    metadata.description = ExtractMetaTag(html, "og:description");
    if (metadata.description.empty()) metadata.description = ExtractMetaTag(html, "description");

    metadata.keywords = ExtractMetaTag(html, "keywords");

    icon_url_str = ExtractIconUrl(html, original_url.DeprecatedGetOriginAsURL());
    manifest_url_str = ExtractManifestUrl(html, original_url.DeprecatedGetOriginAsURL());
  } else {
    // 3. FALLBACK: No HTML. Guess the standard paths using the Origin.
    if (metadata.site_name.empty()) {
      metadata.site_name = original_url.host();
    }
    
    GURL origin = original_url.DeprecatedGetOriginAsURL();
    manifest_url_str = origin.Resolve("manifest.json").spec();
    icon_url_str = origin.Resolve("favicon.ico").spec();
  }

  // Clean up this root loader
  auto it = metadata_loaders_.find(loader_ptr);
  if (it != metadata_loaders_.end()) {
    metadata_loaders_.erase(it);
  }

  // 4. ROUTING: Always try to fetch Manifest -> Favicon -> Finalize
  // If a manifest exists (or we guessed one), fetch it to check Priority #1
  if (!manifest_url_str.empty()) {
    FetchManifest(original_url, manifest_url_str, icon_url_str, std::move(metadata));
    return; 
  } 
  // Otherwise, skip straight to the Favicon
  else if (!icon_url_str.empty()) {
    FetchFavicon(original_url, GURL(icon_url_str), std::move(metadata));
    return; 
  }

  // Failsafe if everything was somehow empty
  FinalizePermissionGrant(original_url, RagPermissionStatus::kAllowed, std::move(metadata));
}

void RagIngestionService::FetchFavicon(const GURL& original_url, 
                                       const GURL& icon_url, 
                                       RagSiteMetadata metadata) {
  favicon::FaviconService* favicon_service =
      FaviconServiceFactory::GetForProfile(profile_, ServiceAccessType::EXPLICIT_ACCESS);

  if (!favicon_service) {
      // Fallback if the service is unavailable (e.g., Incognito in some forks)
      FinalizePermissionGrant(original_url, RagPermissionStatus::kAllowed, std::move(metadata));
      return;
  }

  // Ask Chromium for the largest available icon it has cached for this page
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
      // Chromium hands us a decoded gfx::Image. We encode it to PNG for your backend.
      scoped_refptr<base::RefCountedMemory> png_bytes = result.image.As1xPNGBytes();
      
      if (png_bytes && png_bytes->size() > 0) {
          metadata.icon_base64 = base::Base64Encode(*png_bytes);
          metadata.icon_mime_type = "image/png";
      }
  } else {
      LOG(WARNING) << "[RAG] FaviconService had no cached icon for " << original_url.spec();
      // Optional: If you want an absolute fallback, you could trigger your old 
      // network::SimpleURLLoader here pointing to root_url.Resolve("/favicon.ico")
  }

  // Done!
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

  // --- Start MIME Type Derivation ---
  std::string final_mime_type = "image/x-icon"; // Default (Rule 4)
  std::string filename = base::ToLowerASCII(icon_url.path());

  if (!network_mime_type.empty() && network_mime_type != "application/octet-stream") {
      final_mime_type = network_mime_type;
  } else if (base::EndsWith(filename, ".png", base::CompareCase::SENSITIVE)) {
      final_mime_type = "image/png"; // Rule 3
  } else if (base::EndsWith(filename, ".jpg", base::CompareCase::SENSITIVE) || 
             base::EndsWith(filename, ".jpeg", base::CompareCase::SENSITIVE)) {
      final_mime_type = "image/jpeg"; // Rule 3
  } else if (base::EndsWith(filename, ".svg", base::CompareCase::SENSITIVE)) {
      final_mime_type = "image/svg+xml"; 
  }

  // Rule 1: "If it's an ICO then use the type image/x-icon"
  // Catch alternate server-provided ICO types or explicit extensions
  if (final_mime_type == "image/vnd.microsoft.icon" || 
      final_mime_type == "image/ico" ||
      base::EndsWith(filename, ".ico", base::CompareCase::SENSITIVE)) {
      final_mime_type = "image/x-icon";
  }
  // --- End MIME Type Derivation ---

  // Check if it actually resembles an image
  bool is_valid_image = (final_mime_type.find("image/") != std::string::npos);

  if (is_valid_image && response_body) {
    std::string base64_icon = base::Base64Encode(*response_body);
    if (base64_icon.length() <= 135000) {
      metadata.icon_base64 = std::move(base64_icon);
      metadata.icon_mime_type = final_mime_type;
    }
  } else {
    LOG(WARNING) << "[RAG] Favicon fetch returned HTML or invalid format. Skipping icon.";
  }
  
  FinalizePermissionGrant(original_url, RagPermissionStatus::kAllowed, std::move(metadata));
  
  // Clean up the loader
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

  auto url_loader_factory = profile_->GetDefaultStoragePartition()
                                ->GetURLLoaderFactoryForBrowserProcess();

  auto loader = network::SimpleURLLoader::Create(std::move(request), kMetadataTrafficAnnotation);
  loader->SetTimeoutDuration(kMetadataDeadline);
  network::SimpleURLLoader* loader_ptr = loader.get();
  metadata_loaders_.insert(std::move(loader));
  
  loader_ptr->DownloadToString(
    url_loader_factory.get(),
    base::BindOnce(&RagIngestionService::OnManifestFetched,
                   weak_factory_.GetWeakPtr(),
                   loader_ptr, original_url, icon_url, std::move(metadata)),
    512 * 1024); // 512KB max for a manifest JSON
}

void RagIngestionService::OnManifestFetched(network::SimpleURLLoader* loader_ptr,
                                            const GURL& original_url, 
                                            const std::string& icon_url,
                                            RagSiteMetadata metadata, 
                                            std::optional<std::string> response_body) {
  // Priority 1: name or short_name from link[rel="manifest"]
  if (response_body) {
    std::optional<base::Value> parsed = base::JSONReader::Read(*response_body, 
        base::JSON_PARSE_CHROMIUM_EXTENSIONS);

    if (parsed && parsed->is_dict()) {
      const auto& dict = parsed->GetDict();
      const std::string* name = dict.FindString("name");
      const std::string* short_name = dict.FindString("short_name");
      
      // If we find them, they override the HTML fallbacks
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
            // Resolve the manifest icon relative to the manifest's URL
            FetchFavicon(original_url, original_url.Resolve(*src), std::move(metadata));
            return; // Exit early so we don't hit the bottom fallback
          }
        }
      }
    }
  }

  // Clean up the manifest loader
  auto it = metadata_loaders_.find(loader_ptr);
  if (it != metadata_loaders_.end()) metadata_loaders_.erase(it);

  // Resume the chain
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
    // kMetadataDeadline sent it without.
    return;
  }
  rag_ingestion::PermissionWriteQueue::SendCallback done =
      std::move(it->second.done);
  metadata_waits_.erase(it);
  SendPermissionToBackend(site, status, metadata, std::move(done));
}

// --- Parsing Helpers (Simple String Search) ---

std::string RagIngestionService::ExtractBestSiteName(const std::string& html, const GURL& root_url) {
  std::string site_name;

  // Priority 2: <meta property="og:site_name" content="The Rock" />
  site_name = ExtractMetaTag(html, "og:site_name");
  if (!site_name.empty()) return site_name;

  // Priority 3: meta[name="apple-mobile-web-app-title"]
  site_name = ExtractMetaTag(html, "apple-mobile-web-app-title");
  if (!site_name.empty()) return site_name;

  // Priority 4: meta[name="application-name"]
  site_name = ExtractMetaTag(html, "application-name");
  if (!site_name.empty()) return site_name;

  // Priority 5: <meta property="og:title" content="The Rock" />
  site_name = ExtractMetaTag(html, "og:title");
  if (!site_name.empty()) return site_name;

  // Priority 6: <title>The Rock (1996)</title>
  std::string raw_title;
  if (re2::RE2::PartialMatch(html, "(?is)<title[^>]*>(.*?)</title>", &raw_title)) {
      // Clean up HTML entities (like &amp;) and trim whitespace
      raw_title = base::UTF16ToUTF8(base::UnescapeForHTML(base::UTF8ToUTF16(raw_title)));
      base::TrimWhitespaceASCII(raw_title, base::TRIM_ALL, &raw_title);
      
      if (!raw_title.empty()) return raw_title;
  }

  // Priority 7: meta[name="title"]
  site_name = ExtractMetaTag(html, "title"); 
  if (!site_name.empty()) return site_name;

  // Priority 8: Fallback to host
  return std::string(root_url.host());
}

std::string RagIngestionService::ExtractManifestUrl(const std::string& html, const GURL& root_url) {
  size_t rel_pos = html.find("rel=\"manifest\"");
  if (rel_pos != std::string::npos) {
    size_t link_start = html.rfind("<link", rel_pos);
    if (link_start != std::string::npos) {
      size_t href_pos = html.find("href=\"", link_start);
      if (href_pos != std::string::npos && href_pos < html.find(">", link_start)) {
        href_pos += 6; // Skip past href="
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
  
  // Matches <meta name="key" content="value"> AND <meta property="key" content="value">
  std::string pattern1 = "(?i)<meta[^>]+(?:name|property)\\s*=\\s*['\"]" + key + "['\"][^>]+content\\s*=\\s*['\"]([^'\"]+)['\"]";
  if (re2::RE2::PartialMatch(html, pattern1, &value)) {
      return base::UTF16ToUTF8(base::UnescapeForHTML(base::UTF8ToUTF16(value)));
  }

  // Matches <meta content="value" name="key"> (Flipped order)
  std::string pattern2 = "(?i)<meta[^>]+content\\s*=\\s*['\"]([^'\"]+)['\"][^>]+(?:name|property)\\s*=\\s*['\"]" + key + "['\"]";
  if (re2::RE2::PartialMatch(html, pattern2, &value)) {
      return base::UTF16ToUTF8(base::UnescapeForHTML(base::UTF8ToUTF16(value)));
  }

  return "";
}

std::string RagIngestionService::ExtractIconUrl(const std::string& html, const GURL& root_url) {
  std::string href_val;

  // Pattern 1: The 'rel' attribute appears BEFORE the 'href' attribute
  // Matches: <link rel="icon" href="/icon.ico"> or <link rel='shortcut icon' href='foo.png'>
  if (re2::RE2::PartialMatch(html, 
          "(?i)<link[^>]*rel\\s*=\\s*['\"](?:shortcut\\s+)?icon['\"][^>]*href\\s*=\\s*['\"]([^'\"]+)['\"]", 
          &href_val)) {
      return root_url.Resolve(href_val).spec();
  }

  // Pattern 2: The 'href' attribute appears BEFORE the 'rel' attribute
  // Matches: <link href="/icon.ico" type="image/png" rel="icon">
  if (re2::RE2::PartialMatch(html, 
          "(?i)<link[^>]*href\\s*=\\s*['\"]([^'\"]+)['\"][^>]*rel\\s*=\\s*['\"](?:shortcut\\s+)?icon['\"]", 
          &href_val)) {
      return root_url.Resolve(href_val).spec();
  }

  // Fallback: Guessing the standard location at the root of the domain
  return root_url.Resolve("/favicon.ico").spec();
}

// ===========================================================================
// FLOW C: PASSIVE LEARNING PIPELINE
// ===========================================================================

std::string RagIngestionService::FilterMhtmlToTextOnly(const std::string& mhtml) {
  if (mhtml.empty()) return mhtml;

  // Use string_view for zero-copy parsing of the massive input string
  std::string_view mhtml_view(mhtml);

  // 1. Extract the multipart boundary marker from the global headers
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
    // Fallback: Sometimes boundaries aren't wrapped in quotes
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
    LOG(WARNING) << "[RAG] Failed to parse MHTML boundary. Sending full file.";
#endif
    return mhtml;
  }

  std::string part_separator = "--" + std::string(boundary);
  
  // Pre-allocate memory for the filtered string to prevent reallocations.
  // We don't know the exact size, but reserving a fraction of the original is safe.
  std::string filtered_mhtml;
  filtered_mhtml.reserve(mhtml.size() / 4); 

  size_t pos = 0;
  size_t next_pos = mhtml_view.find(part_separator, pos);

  if (next_pos == std::string_view::npos) {
    return mhtml; // Malformed MHTML, bail out
  }

  // 2. Preserve the global MIME headers
  filtered_mhtml += mhtml_view.substr(0, next_pos);

  // 3. Iterate through every MIME part safely using string_view
  while (next_pos != std::string_view::npos) {
    pos = next_pos + part_separator.length();

    if (pos < mhtml_view.length() && mhtml_view[pos] == '-' && mhtml_view[pos + 1] == '-') {
      break; 
    }

    next_pos = mhtml_view.find(part_separator, pos);
    size_t part_end = (next_pos != std::string_view::npos) ? next_pos : mhtml_view.length();
    
    // ZERO COPY: We just create a window looking at the original string
    std::string_view part = mhtml_view.substr(pos, part_end - pos);

    size_t headers_end = part.find("\r\n\r\n");
    if (headers_end == std::string_view::npos) {
        headers_end = part.find("\n\n"); 
    }
    
    if (headers_end != std::string_view::npos) {
      std::string_view headers = part.substr(0, headers_end);
      
      // Convert only the small headers to a lower-case std::string for the search, 
      // rather than the entire multi-megabyte base64 payload.
      std::string headers_lower = base::ToLowerASCII(headers);

      // Spec Requirement: Filter out any part that is NOT text/html
      if (headers_lower.find("content-type: text/html") != std::string::npos) {
        // ONLY NOW do we copy the bytes into our new string
        filtered_mhtml += part_separator;
        filtered_mhtml += part;
      }
    }
  }

  // 4. Properly seal the MIME structure
  filtered_mhtml += part_separator + "--\r\n";
  
  // Re-shrink the capacity of the string to free up unused reserved memory
  filtered_mhtml.shrink_to_fit();
#ifndef JATTER_PRODUCTION_MODE
  LOG(INFO) << "[RAG] MHTML filtered from " << mhtml.size() 
            << " bytes to " << filtered_mhtml.size() << " bytes.";
#endif
            
  return filtered_mhtml;
}

void RagIngestionService::UploadFilteredPage(const GURL& url,
                                             const std::string& page_title,
                                             std::string filtered_mhtml) {
  if (filtered_mhtml.empty()) {
    return;
  }
  if (filtered_mhtml.size() > kMaxFilteredPageBytes) {
#ifndef JATTER_PRODUCTION_MODE
    LOG(WARNING) << "[RAG] Filtered page too large (" << filtered_mhtml.size()
                 << " bytes). Skipping upload.";
#endif
    return;
  }
  WhenUploadAllowed(
      url, base::BindOnce(&RagIngestionService::UploadFilteredPageIfAllowed,
                          weak_factory_.GetWeakPtr(), url, page_title,
                          std::move(filtered_mhtml)));
}

void RagIngestionService::UploadFilteredPageIfAllowed(
    const GURL& url,
    const std::string& page_title,
    std::string filtered_mhtml,
    bool allowed) {
  if (!allowed) {
    LogUploadNotAllowed(url);
    return;
  }
  if (!network_client_) {
    return;
  }
  network_client_->UploadRawDocument(
      url, page_title, filtered_mhtml, "multipart/related", "page.mhtml",
      base::BindOnce(&RagIngestionService::OnDocumentParsed,
                     weak_factory_.GetWeakPtr(), url));
}

void RagIngestionService::StartDocumentIngestion(const GURL& url,
                                                 const std::string& page_title,
                                                 std::string file_bytes,
                                                 const std::string& mime_type,
                                                 const std::string& filename) {
  // 1. HARD CEILING: Prevent OOM crashes on massive MHTML blobs (e.g., > 50MB)
  // Even before filtering, we shouldn't regex/split infinitely large strings.
  constexpr size_t kMaxProcessableBytes = 50 * 1024 * 1024; 
  if (file_bytes.size() > kMaxProcessableBytes) {
    LOG(WARNING) << "[RAG] File catastrophically large (" << file_bytes.size() 
                 << " bytes). Skipping to prevent memory exhaustion.";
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

  // 2. FILTERING
  std::string filtered_bytes = file_bytes;
  if (mime_type == "multipart/related") {
    filtered_bytes = FilterMhtmlToTextOnly(file_bytes); 
  }

  // 3. SPEC REQUIREMENT: 10MB Limit on the final payload
  if (filtered_bytes.size() > 10 * 1024 * 1024) {
#ifndef JATTER_PRODUCTION_MODE
    LOG(WARNING) << "[RAG] Filtered text still too large (" << filtered_bytes.size() 
                 << " bytes). Skipping upload.";
#endif
    return;
  }

  if (!network_client_) return;

  // Step 4: Upload to ingestDocument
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

  // Iterate through records and encrypt the "text" field
  for (auto& item : *text_records) {
    if (item.is_dict()) {
      base::DictValue& record = item.GetDict();
      const std::string* clear_text = record.FindString("text");
      
      if (clear_text) {
        // Use your existing BoringSSL AES-CTR logic here!
        std::string encrypted_text = EncryptSingleString(*clear_text); 
        record.Set("text", encrypted_text); // Replace clear text with encrypted
      }
    }
  }

  // Step 2: Upload the encrypted JSON back to ingestEncryptedDocumentText
  network_client_->IngestEncryptedDocument(url, std::move(document_text), base::DoNothing());
}

void RagIngestionService::StartPassiveLearningPipeline(const GURL& url, 
                                                       const std::string& inner_text) {
  if (!network_client_) return;
  WhenUploadAllowed(
      url, base::BindOnce(&RagIngestionService::ChunkDocumentIfAllowed,
                          weak_factory_.GetWeakPtr(), url, inner_text));
}

void RagIngestionService::ChunkDocumentIfAllowed(const GURL& url,
                                                 std::string inner_text,
                                                 bool allowed) {
  if (!allowed) {
    LogUploadNotAllowed(url);
    return;
  }
  if (!network_client_) return;

  std::string private_key = GetRawPrivateKeyBase64();
  if (private_key.empty()) {
    LOG(WARNING) << "[RAG] Cannot start passive learning: No private key available.";
    return;
  }

  LOG(INFO) << "[RAG] Starting Passive Learning for: " << url.spec();

  // Step 1: Send text to backend to be chunked
  network_client_->ChunkDocument(
      url,
      inner_text,
      base::BindOnce(&RagIngestionService::OnDocumentChunked,
                     weak_factory_.GetWeakPtr(), 
                     url));
}

void RagIngestionService::OnDocumentChunked(const GURL& url, std::optional<base::Value> result) {
  if (!result || !result->is_dict()) {
#ifndef JATTER_PRODUCTION_MODE
    LOG(ERROR) << "[RAG] chunkDocument API failed.";
#endif
    return;
  }

  const base::ListValue* chunks_list = result->GetDict().FindList("chunks");
  if (!chunks_list || chunks_list->empty()) {
#ifndef JATTER_PRODUCTION_MODE
    LOG(WARNING) << "[RAG] chunkDocument returned no chunks.";
#endif
    return;
  }

  // Extract chunks
  std::vector<std::string> chunks;
  for (const auto& item : *chunks_list) {
    if (item.is_string()) {
      chunks.push_back(item.GetString());
    }
  }

  // Step 2: Send chunks back to get embeddings (vectors)
  network_client_->EmbedChunks(
      chunks,
      base::BindOnce(&RagIngestionService::OnChunksEmbedded,
                     weak_factory_.GetWeakPtr(), 
                     url, 
                     chunks)); // Pass the chunks along to the next step!
}

void RagIngestionService::OnChunksEmbedded(const GURL& url, 
                                           std::vector<std::string> chunks, 
                                           std::optional<base::Value> result) {
  if (!result || !result->is_dict()) {
#ifndef JATTER_PRODUCTION_MODE
    LOG(ERROR) << "[RAG] embedChunks API failed.";
#endif
    return;
  }

  const base::ListValue* vectors_list = result->GetDict().FindList("vectors");
  if (!vectors_list || vectors_list->size() != chunks.size()) {
#ifndef JATTER_PRODUCTION_MODE
    LOG(ERROR) << "[RAG] embedChunks returned mismatched or empty vectors.";
#endif
    return;
  }

  // Extract vectors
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

  // Step 3: Encrypt the chunks locally
  std::vector<std::string> encrypted_chunks = EncryptChunks(chunks);
  if (encrypted_chunks.empty()) {
     LOG(ERROR) << "[RAG] Encryption failed. Aborting ingestion.";
     return;
  }

  // Step 4: Final Ingestion
  network_client_->IngestDocument(
      url, 
      encrypted_chunks, 
      vectors,
      base::BindOnce([]() {
        LOG(INFO) << "[RAG] Passive Learning pipeline completed successfully.";
      }));
}

// --- Local Encryption Helper ---
std::vector<std::string> RagIngestionService::EncryptChunks(
    const std::vector<std::string>& chunks) {
  
  std::vector<std::string> encrypted_chunks;

  // 1. Decode the Base64 Private Key
  std::string raw_key;
  if (!base::Base64Decode(GetRawPrivateKeyBase64(), &raw_key)) {
#ifndef JATTER_PRODUCTION_MODE
    LOG(ERROR) << "[RAG] Failed to decode base64 private key.";
#endif
    return encrypted_chunks;
  }

  // Your Dart code uses a 32-byte (256-bit) derived key
  if (raw_key.size() != 32) {
#ifndef JATTER_PRODUCTION_MODE 
    LOG(ERROR) << "[RAG] Invalid key length. Expected 32 bytes, got " << raw_key.size();
#endif
    return encrypted_chunks;
  }

  // 2. Encrypt each chunk using BoringSSL
  for (const std::string& chunk : chunks) {
    
    // Generate a 16-byte random IV to match Dart's IV.fromLength(16)
    std::vector<uint8_t> iv_bytes(16);
    crypto::RandBytes(iv_bytes);
    std::string iv(iv_bytes.begin(), iv_bytes.end());

    // Dart's package:encrypt defaults to AESMode.sic (CTR mode) WITH PKCS7 padding.
    // Because CTR is a stream cipher, BoringSSL doesn't pad it automatically, 
    // so we apply the PKCS7 padding manually before encryption.
    size_t block_size = 16;
    uint8_t pad_val = block_size - (chunk.length() % block_size);
    std::string padded_chunk = chunk;
    padded_chunk.append(pad_val, static_cast<char>(pad_val));

    // Initialize BoringSSL EVP Context for AES-256-CTR
    bssl::ScopedEVP_CIPHER_CTX ctx;

    if (!EVP_EncryptInit_ex(ctx.get(), EVP_aes_256_ctr(), nullptr, 
                            reinterpret_cast<const uint8_t*>(raw_key.data()), 
                            reinterpret_cast<const uint8_t*>(iv.data()))) {
#ifndef JATTER_PRODUCTION_MODE
        LOG(ERROR) << "[RAG] Failed to initialize AES-CTR encryption.";
#endif
        return std::vector<std::string>(); // Memory cleans up automatically!
    }

    if (!ctx.get()) {
#ifndef JATTER_PRODUCTION_MODE
        LOG(ERROR) << "[RAG] Failed to create BoringSSL context.";
#endif
        return std::vector<std::string>(); // Return empty on failure
    }

    // Allocate output buffer (safely sized for the padded input)
    std::vector<uint8_t> ciphertext(padded_chunk.size() + block_size);
    int out_len1 = 0;
    int out_len2 = 0;

    // Encrypt the payload
    EVP_EncryptUpdate(ctx.get(), ciphertext.data(), &out_len1,
                      reinterpret_cast<const uint8_t*>(padded_chunk.data()),
                      padded_chunk.size());
    EVP_EncryptFinal_ex(ctx.get(), 
                        base::span(ciphertext).subspan(base::checked_cast<size_t>(out_len1)).data(), 
                        &out_len2);

    // Slice the exact written length to avoid trailing null bytes
    std::string cipher_str(ciphertext.begin(), ciphertext.begin() + out_len1 + out_len2);

    // Format exactly as Dart expects: "Base64(IV):Base64(Ciphertext)"
    std::string combined = base::Base64Encode(iv) + ":" + base::Base64Encode(cipher_str);
    encrypted_chunks.push_back(combined);
  }

  return encrypted_chunks;
}

std::string RagIngestionService::EncryptSingleString(const std::string& clear_text) {
  if (clear_text.empty()) {
    return "";
  }

  // 1. Decode the Base64 Private Key
  std::string raw_key;
  if (!base::Base64Decode(GetRawPrivateKeyBase64(), &raw_key)) {
#ifndef JATTER_PRODUCTION_MODE
    LOG(ERROR) << "[RAG] Failed to decode base64 private key.";
#endif
    return "";
  }

  // The Dart backend uses a 32-byte (256-bit) derived key
  if (raw_key.size() != 32) {
#ifndef JATTER_PRODUCTION_MODE 
    LOG(ERROR) << "[RAG] Invalid key length. Expected 32 bytes, got " << raw_key.size();
#endif
    return "";
  }

  // 2. Generate a 16-byte random IV to match Dart's IV.fromLength(16)
  std::vector<uint8_t> iv_bytes(16);
  crypto::RandBytes(iv_bytes);
  std::string iv(iv_bytes.begin(), iv_bytes.end());

  // 3. Apply PKCS7 Padding
  // Dart's package:encrypt defaults to AESMode.sic (CTR mode) WITH PKCS7 padding.
  // Because CTR is a stream cipher, BoringSSL doesn't pad it automatically, 
  // so we apply the PKCS7 padding manually before encryption.
  size_t block_size = 16;
  uint8_t pad_val = block_size - (clear_text.length() % block_size);
  std::string padded_text = clear_text;
  padded_text.append(pad_val, static_cast<char>(pad_val));

  // 4. Initialize BoringSSL EVP Context for AES-256-CTR
  bssl::ScopedEVP_CIPHER_CTX ctx;
  if (!EVP_EncryptInit_ex(ctx.get(), EVP_aes_256_ctr(), nullptr, 
                          reinterpret_cast<const uint8_t*>(raw_key.data()), 
                          reinterpret_cast<const uint8_t*>(iv.data()))) {
#ifndef JATTER_PRODUCTION_MODE
    LOG(ERROR) << "[RAG] Failed to initialize AES-CTR encryption.";
#endif
    return ""; 
  }

  if (!ctx.get()) {
#ifndef JATTER_PRODUCTION_MODE    
    LOG(ERROR) << "[RAG] Failed to create BoringSSL context.";
#endif
    return "";
  }

  // 5. Allocate output buffer (safely sized for the padded input)
  std::vector<uint8_t> ciphertext(padded_text.size() + block_size);
  int out_len1 = 0;
  int out_len2 = 0;

  // 6. Encrypt the payload
  EVP_EncryptUpdate(ctx.get(), ciphertext.data(), &out_len1,
                    reinterpret_cast<const uint8_t*>(padded_text.data()),
                    padded_text.size());
                    
  EVP_EncryptFinal_ex(ctx.get(), 
                      base::span(ciphertext).subspan(base::checked_cast<size_t>(out_len1)).data(), 
                      &out_len2);

  // Slice the exact written length to avoid trailing null bytes
  std::string cipher_str(ciphertext.begin(), ciphertext.begin() + out_len1 + out_len2);

  // 7. Format exactly as Dart expects: "Base64(IV):Base64(Ciphertext)"
  return base::Base64Encode(iv) + ":" + base::Base64Encode(cipher_str);
}

// ===========================================================================
// DOCUMENT INTERCEPTION & EXTRACTION
// ===========================================================================

void RagIngestionService::OnDownloadCreated(content::DownloadManager* manager,
                                            download::DownloadItem* item) {
  // Ignore historical downloads loaded from the database at startup
  if (!manager->IsManagerInitialized() && 
      (item->GetState() == download::DownloadItem::COMPLETE || 
       item->GetState() == download::DownloadItem::CANCELLED ||
       item->GetState() == download::DownloadItem::INTERRUPTED)) {
      return; 
  }

  // Google Drive and other complex web apps often use 'application/octet-stream' 
  // and delay filename resolution. We cannot judge the file type accurately here.
  // ALWAYS observe the item, and make the decision when the download completes.
  item->AddObserver(this);
  
  // Race Condition Check: Was it so fast that it's already done?
  if (item->GetState() == download::DownloadItem::COMPLETE) {
      OnDownloadUpdated(item); 
  }
}

void RagIngestionService::OnDownloadDestroyed(download::DownloadItem* item) {
  item->RemoveObserver(this);
}

void RagIngestionService::OnDownloadUpdated(download::DownloadItem* item) {
  if (item->GetState() == download::DownloadItem::IN_PROGRESS) {
      return; 
  }

  if (item->GetState() == download::DownloadItem::COMPLETE) {
      item->RemoveObserver(this); // Unhook immediately

      std::string mime_type = GetIngestionMimeType(item);

      if (!mime_type.empty()) {
          
          // [CROSS-ORIGIN FIX] Traverse the origin chain to find the authorized domain
          GURL granted_origin;
          std::vector<GURL> candidate_urls = {
              item->GetTabUrl(),          // The URL of the tab
              item->GetTabReferrerUrl(),  // The page that opened the tab
              item->GetReferrerUrl(),     // The HTTP Referrer of the download request
              item->GetOriginalUrl()      // The first URL in the redirect chain
          };

          for (const GURL& candidate : candidate_urls) {
              if (candidate.is_valid() && !candidate.is_empty()) {
                  GURL origin = url::Origin::Create(candidate).GetURL();
                  // If ANY hop in the chain is authorized, we accept the download!
                  if (GetUserPermission(origin) == UserPermission::kGranted) {
                      granted_origin = origin;
                      break;
                  }
              }
          }

          if (!granted_origin.is_empty()) {
              LOG(INFO) << "[RAG] Intercepted Download (" << mime_type << ") linked to granted site: " << granted_origin.spec();
              
              std::string filename = item->GetTargetFilePath().BaseName().AsUTF8Unsafe();
              if (filename.empty()) filename = "downloaded_document";

              base::ThreadPool::PostTaskAndReplyWithResult(
                  FROM_HERE, {base::MayBlock(), base::TaskPriority::BEST_EFFORT},
                  base::BindOnce([](const base::FilePath& path) {
                      std::string file_content;
                      base::ReadFileToString(path, &file_content);
                      return file_content;
                  }, item->GetTargetFilePath()),
                  
                  base::BindOnce(
                      [](base::WeakPtr<RagIngestionService> svc, GURL url, std::string mime, std::string fname, std::string bytes) {
                          if (svc && !bytes.empty()) {
                              svc->StartDocumentIngestion(url, fname, std::move(bytes), mime, fname);
                          }
                      }, weak_factory_.GetWeakPtr(), granted_origin, mime_type, filename) // Pass the original granted origin to the backend!
              );
          } else {
              LOG(INFO) << "[RAG] Ignored downloaded document: No authorized domain found in the download chain.";
          }
      } else {
          VLOG(1) << "[RAG] Ignored completed download: Unsupported format.";
      }
  } 
  else if (item->GetState() == download::DownloadItem::CANCELLED || 
           item->GetState() == download::DownloadItem::INTERRUPTED) {
      item->RemoveObserver(this);
  }
}

void RagIngestionService::ExtractAndIngestPdf(const GURL& url, const std::vector<uint8_t>& pdf_bytes) {
  if (pdf_bytes.empty()) return;

  // Updated namespace to rag_ingestion::mojom::PdfTextExtractor
  mojo::Remote<rag_ingestion::mojom::PdfTextExtractor> pdf_extractor =
      content::ServiceProcessHost::Launch<rag_ingestion::mojom::PdfTextExtractor>(
          content::ServiceProcessHost::Options()
              .WithDisplayName("RAG Ingestion PDF Extractor") // Updated display name
              .Pass());

  auto* raw_extractor = pdf_extractor.get();
  raw_extractor->ExtractText(
      pdf_bytes,
      base::BindOnce(
          [](base::WeakPtr<RagIngestionService> service, 
             GURL original_url,
             mojo::Remote<rag_ingestion::mojom::PdfTextExtractor> keep_alive, 
             const std::string& extracted_text) {
              
              if (!service) return;

              if (extracted_text.empty()) {
                  LOG(INFO) << "[RAG] Ignored PDF: Image-only or parsing failed.";
                  return;
              }

              LOG(INFO) << "[RAG] PDF Text extracted successfully. Sending to passive learning pipeline.";
              service->StartPassiveLearningPipeline(original_url, extracted_text);
              
          }, weak_factory_.GetWeakPtr(), url, std::move(pdf_extractor))
  );
}

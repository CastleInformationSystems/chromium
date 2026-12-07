// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#import "ios/chrome/browser/jatter/rag_ingestion_tab_helper.h"

#import <UIKit/UIKit.h>

#import <utility>

#import "base/functional/bind.h"
#import "base/logging.h"
#import "base/strings/string_util.h"
#import "base/strings/sys_string_conversions.h"
#import "base/strings/utf_string_conversions.h"
#import "base/task/thread_pool.h"
#import "components/prefs/pref_service.h"
#import "ios/chrome/browser/jatter/jatter_environment.h"
#import "ios/chrome/browser/jatter/rag_commands.h"
#import "ios/chrome/browser/jatter/rag_ingestion_page_extractor.h"
#import "ios/chrome/browser/jatter/rag_ingestion_service_factory.h"
#import "ios/chrome/browser/shared/model/browser/browser.h"
#import "ios/chrome/browser/shared/model/browser/browser_list.h"
#import "ios/chrome/browser/shared/model/browser/browser_list_factory.h"
#import "ios/chrome/browser/shared/model/prefs/pref_names.h"
#import "ios/chrome/browser/shared/model/profile/profile_ios.h"
#import "ios/chrome/browser/shared/model/web_state_list/web_state_list.h"
#import "ios/chrome/browser/shared/public/commands/command_dispatcher.h"
#import "ios/web/common/user_agent.h"
#import "ios/web/public/navigation/navigation_context.h"
#import "ios/web/public/navigation/navigation_item.h"
#import "ios/web/public/navigation/navigation_manager.h"
#import "ios/web/public/web_client.h"
#import "ios/web/public/web_state.h"
#import "net/http/http_response_headers.h"

#if defined(JATTER_PRODUCTION_MODE)
#define RAG_DEBUG_LOG() EAT_STREAM_PARAMETERS
#else
#define RAG_DEBUG_LOG() LOG(INFO) << "[RAG-DEBUG] "
#endif

using rag_ingestion::Classification;
using rag_ingestion::Verdict;
using BackendStatus = RagIngestionService::BackendStatus;
using UserPermission = RagIngestionService::UserPermission;

namespace {

// A new client-side route is checked once the app has had time to render it.
constexpr base::TimeDelta kRouteChangeDelay = base::Milliseconds(1500);

int64_t MillisecondsSince(base::TimeTicks start) {
  return (base::TimeTicks::Now() - start).InMilliseconds();
}

}  // namespace

RagIngestionTabHelper::Check::Check() = default;
RagIngestionTabHelper::Check::~Check() = default;

RagIngestionTabHelper::GatedPage::GatedPage(int check_id,
                                            const GURL& url,
                                            int page_id,
                                            std::string text)
    : check_id(check_id), url(url), page_id(page_id), text(std::move(text)) {}
RagIngestionTabHelper::GatedPage::GatedPage(const GatedPage&) = default;
RagIngestionTabHelper::GatedPage& RagIngestionTabHelper::GatedPage::operator=(
    const GatedPage&) = default;
RagIngestionTabHelper::GatedPage::~GatedPage() = default;

RagIngestionTabHelper::RagIngestionTabHelper(web::WebState* web_state)
    : web_state_(web_state) {
  web_state_->AddObserver(this);
}

RagIngestionTabHelper::~RagIngestionTabHelper() {
  if (web_state_) {
    web_state_->RemoveObserver(this);
  }
}

void RagIngestionTabHelper::WebStateDestroyed(web::WebState* web_state) {
  CancelCheck();
  route_change_timer_.Stop();
  web_state_->RemoveObserver(this);
  web_state_ = nullptr;
}

RagIngestionService* RagIngestionTabHelper::GetService() {
  if (!web_state_) {
    return nullptr;
  }
  ProfileIOS* profile =
      ProfileIOS::FromBrowserState(web_state_->GetBrowserState());
  // Never for Incognito, whose service would be the regular profile's.
  if (!profile || profile->IsOffTheRecord()) {
    return nullptr;
  }
  return RagIngestionServiceFactory::GetForProfile(profile);
}

bool RagIngestionTabHelper::ShouldIgnoreUrl(const GURL& url) const {
  // Browser pages, files, data: and the like.
  if (!url.SchemeIsHTTPOrHTTPS()) {
    return true;
  }
  // Jatter itself, and local development.
  return url.host() == jatter::kAppHost || url.host() == "www.jatter.ai" ||
         url.host() == "localhost" || url.host() == "127.0.0.1";
}

bool RagIngestionTabHelper::IsReadableDocument() const {
  // PDFs, images and media have no text to read in the page.
  const std::string& mime_type = web_state_->GetContentsMimeType();
  return mime_type != "application/pdf" &&
         !base::StartsWith(mime_type, "image/") &&
         !base::StartsWith(mime_type, "video/") &&
         !base::StartsWith(mime_type, "audio/");
}

// ===========================================================================
// When to check
// ===========================================================================

void RagIngestionTabHelper::DidFinishNavigation(
    web::WebState* web_state,
    web::NavigationContext* navigation_context) {
  if (!navigation_context->HasCommitted()) {
    return;
  }
  const GURL url = web_state->GetLastCommittedURL().GetWithoutRef();

  if (navigation_context->IsSameDocument()) {
    // A fragment change keeps the page; a new route is a new page.
    if (url == page_url_) {
      return;
    }
    page_url_ = url;
    ++page_id_;
    page_was_post_ = false;
    CancelCheck();
    gated_page_.reset();
    route_change_timer_.Start(
        FROM_HERE, kRouteChangeDelay,
        base::BindOnce(&RagIngestionTabHelper::MaybeStartCheck,
                       base::Unretained(this)));
    return;
  }

  CancelCheck();
  gated_page_.reset();
  route_change_timer_.Stop();
  check_when_visible_ = false;
  // The icon was about the page that has gone. Not earlier, when the
  // navigation started: a download or a cancelled navigation leaves the page.
  SetIconState(IconState::kHidden);

  page_url_ = url;
  ++page_id_;
  page_was_post_ = navigation_context->IsPost();
  page_is_error_ = navigation_context->GetError() != nil;
  const net::HttpResponseHeaders* headers =
      navigation_context->GetResponseHeaders();
  page_http_status_ = headers ? headers->response_code() : 0;

  // The page has committed, not loaded: the extractor waits for its text
  // to settle.
  MaybeStartCheck();
}

void RagIngestionTabHelper::WasShown(web::WebState* web_state) {
  // The location bar shows the icon of the tab in front.
  UpdateLocationBarUI();
  if (check_when_visible_) {
    MaybeStartCheck();
  }
}

void RagIngestionTabHelper::MaybeStartCheck() {
  check_when_visible_ = false;
  route_change_timer_.Stop();
  if (!web_state_ || page_is_error_ || !IsReadableDocument()) {
    return;
  }
  const GURL url = web_state_->GetLastCommittedURL();
  if (ShouldIgnoreUrl(url)) {
    return;
  }
  RagIngestionService* service = GetService();
  if (!service) {
    return;
  }

  // Tabs opened in the background are checked when the user looks at them,
  // if ever.
  if (!web_state_->IsVisible()) {
    check_when_visible_ = true;
    return;
  }

  CancelCheck();

  if (service->GetUserPermission(url) == UserPermission::kDenied) {
    CheckDeniedSite(url);
    return;
  }

  std::optional<Verdict> cached = service->GetCachedVerdict(url);
  if (cached == Verdict::kPublic) {
    RAG_DEBUG_LOG() << "Public (cached): " << url;
    SetIconState(IconState::kHidden);
    return;
  }
  StartCheck(url, cached);
}

// ===========================================================================
// The check
// ===========================================================================

void RagIngestionTabHelper::StartCheck(const GURL& url,
                                       std::optional<Verdict> cached_verdict) {
  check_ = std::make_unique<Check>();
  check_->id = next_check_id_++;
  check_->url = url.GetWithoutRef();
  check_->page_id = page_id_;
  check_->started = base::TimeTicks::Now();
  check_->cached_verdict = cached_verdict;
  RAG_DEBUG_LOG() << "Check " << check_->id << " started: " << check_->url
                  << (cached_verdict ? " (cached: authenticated)" : "");

  // The tab and the anonymous copy are read side by side.
  check_->live_extractor = std::make_unique<rag_ingestion::WebStatePageExtractor>(
      web_state_, base::BindOnce(&RagIngestionTabHelper::OnLivePageRead,
                                 weak_factory_.GetWeakPtr(), check_->id));
  check_->live_extractor->Start();
  if (!cached_verdict) {
    RequestAnonymousCopy();
  }
}

AnonPageLoader::Params RagIngestionTabHelper::AnonymousCopyParams() const {
  AnonPageLoader::Params params;
  params.url = check_->url;

  // The same kind of page as the tab got: mobile or desktop.
  web::UserAgentType type = web::UserAgentType::AUTOMATIC;
  if (web::NavigationItem* item =
          web_state_->GetNavigationManager()->GetLastCommittedItem()) {
    type = item->GetUserAgentType();
  }
  if (type == web::UserAgentType::AUTOMATIC ||
      type == web::UserAgentType::NONE) {
    type = web::GetWebClient()->GetDefaultUserAgent(web_state_, check_->url);
  }
  if (type != web::UserAgentType::AUTOMATIC &&
      type != web::UserAgentType::NONE) {
    params.user_agent = web::GetWebClient()->GetUserAgent(type);
  }

  // Laid out at the tab's size.
  CGSize size = web_state_->GetView().bounds.size;
  if (size.width >= 100 && size.height >= 100) {
    params.viewport_width = static_cast<int>(size.width);
    params.viewport_height = static_cast<int>(size.height);
  }
  return params;
}

void RagIngestionTabHelper::RequestAnonymousCopy() {
  RagIngestionService* service = GetService();
  if (!check_ || !service) {
    return;
  }
  // Loading the URL again could submit a form again, or use up a one-time
  // link (sign-in, confirmation, unsubscribe).
  if (page_was_post_ ||
      rag_ingestion::HasOneTimeTokenParams(web_state_->GetLastCommittedURL())) {
    rag_ingestion::AnonPage skipped;
    skipped.outcome = rag_ingestion::AnonLoadOutcome::kSkipped;
    check_->anon = std::move(skipped);
    return;
  }
  check_->anon_request_id = service->LoadAnonymousCopy(
      AnonymousCopyParams(),
      base::BindOnce(&RagIngestionTabHelper::OnAnonymousCopyLoaded,
                     weak_factory_.GetWeakPtr(), check_->id));
}

void RagIngestionTabHelper::CancelCheck() {
  if (!check_) {
    return;
  }
  if (check_->anon_request_id) {
    if (RagIngestionService* service = GetService()) {
      service->CancelAnonymousCopy(check_->anon_request_id);
    }
  }
  check_.reset();
}

void RagIngestionTabHelper::OnLivePageRead(
    int check_id,
    std::optional<rag_ingestion::PageSignals> signals) {
  if (!check_ || check_->id != check_id) {
    return;
  }
  if (!signals) {
    RAG_DEBUG_LOG() << "Check " << check_id << ": live page went away.";
    CancelCheck();
    return;
  }
  RAG_DEBUG_LOG() << "Check " << check_id << ": live page read in "
                  << MillisecondsSince(check_->started) << " ms ("
                  << signals->text.size() << " chars).";

  rag_ingestion::LivePage live;
  live.url = check_->url;
  live.http_status = page_http_status_;
  live.signals = std::move(*signals);

  // A login form or an error page: no need to wait for the copy.
  if (live.signals.password_visible || live.http_status >= 400) {
    check_->live = std::move(live);
    FinishCheck(rag_ingestion::Classify(*check_->live, {}));
    return;
  }

  if (check_->cached_verdict == Verdict::kAuthenticated) {
    // Login-gated a few minutes ago, and still is unless the user has signed
    // out since.
    const bool signed_out = rag_ingestion::HasSignInLink(live.signals) &&
                            !rag_ingestion::HasSignOutLink(live.signals);
    check_->live = std::move(live);
    if (!signed_out) {
      FinishCheck({Verdict::kAuthenticated, "recent verdict"});
      return;
    }
    if (RagIngestionService* service = GetService()) {
      service->ForgetVerdict(check_->url);
    }
    check_->cached_verdict.reset();
    RequestAnonymousCopy();
  } else {
    check_->live = std::move(live);
  }
  MaybeClassify();
}

void RagIngestionTabHelper::OnAnonymousCopyLoaded(
    int check_id,
    rag_ingestion::AnonPage page) {
  if (!check_ || check_->id != check_id) {
    return;
  }
  RAG_DEBUG_LOG() << "Check " << check_id << ": anonymous copy loaded in "
                  << MillisecondsSince(check_->started) << " ms (outcome "
                  << static_cast<int>(page.outcome) << ", HTTP "
                  << page.http_status << ").";
  check_->anon_request_id = 0;
  check_->anon = std::move(page);
  MaybeClassify();
}

void RagIngestionTabHelper::MaybeClassify() {
  if (!check_ || !check_->live || !check_->anon) {
    return;
  }
  // Splitting 200,000 characters into words takes a while; not on the UI
  // thread.
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE, {base::TaskPriority::USER_VISIBLE},
      base::BindOnce(&rag_ingestion::Classify, *check_->live, *check_->anon),
      base::BindOnce(&RagIngestionTabHelper::OnClassified,
                     weak_factory_.GetWeakPtr(), check_->id));
}

void RagIngestionTabHelper::OnClassified(int check_id, Classification result) {
  if (!check_ || check_->id != check_id) {
    return;
  }
  if (RagIngestionService* service = GetService()) {
    service->CacheVerdict(check_->url, result.verdict);
  }
  FinishCheck(result);
}

void RagIngestionTabHelper::FinishCheck(const Classification& result) {
  std::unique_ptr<Check> check = std::move(check_);
  RAG_DEBUG_LOG() << "Check " << check->id << " done in "
                  << MillisecondsSince(check->started) << " ms: "
                  << rag_ingestion::VerdictToString(result.verdict) << " ("
                  << result.reason << ") " << check->url;
  if (check->anon_request_id) {
    if (RagIngestionService* service = GetService()) {
      service->CancelAnonymousCopy(check->anon_request_id);
    }
  }
  if (check_done_callback_for_testing_) {
    check_done_callback_for_testing_.Run(check->url, result);
  }

  switch (result.verdict) {
    case Verdict::kAuthenticated:
      gated_page_.emplace(
          check->id, check->url, check->page_id,
          check->live ? std::move(check->live->signals.text) : std::string());
      ReportAuthWall();
      break;
    case Verdict::kPublic:
      SetIconState(IconState::kHidden);
      break;
    case Verdict::kInconclusive:
    case Verdict::kNotContent:
      break;
  }
}

// ===========================================================================
// Sites the user turned off
// ===========================================================================

void RagIngestionTabHelper::CheckDeniedSite(const GURL& url) {
  // Nothing to load for a site the user turned off. The backend is still
  // asked, so that turning it back on in the web app is noticed.
  RagIngestionService* service = GetService();
  if (!service) {
    return;
  }
  service->CheckBackendStatus(
      url, base::BindOnce(&RagIngestionTabHelper::OnDeniedSiteStatus,
                          weak_factory_.GetWeakPtr(), url.GetWithoutRef(),
                          page_id_));
}

void RagIngestionTabHelper::OnDeniedSiteStatus(
    GURL url,
    int page_id,
    RagIngestionService::BackendPermissionInfo info) {
  if (page_id != page_id_) {
    return;
  }
  RagIngestionService* service = GetService();
  if (!service) {
    return;
  }
  // The service copied a fresh answer: the backend may have the site allowed,
  // or undecided (deleted in the web app), now. A choice to turn it off here
  // that the backend hasn't confirmed yet stands.
  if (!info.is_stale && !info.is_error &&
      service->GetUserPermission(url) != UserPermission::kDenied) {
    MaybeStartCheck();
    return;
  }
  SetIconState(IconState::kDisabled);
}

// ===========================================================================
// Acting on a login-gated page
// ===========================================================================

void RagIngestionTabHelper::ReportAuthWall() {
  RagIngestionService* service = GetService();
  if (!service || !gated_page_) {
    return;
  }
  RAG_DEBUG_LOG() << "Login-gated: asking the backend about "
                  << gated_page_->url;
  service->CheckBackendStatus(
      gated_page_->url,
      base::BindOnce(&RagIngestionTabHelper::OnPermissionCheckComplete,
                     weak_factory_.GetWeakPtr(), gated_page_->check_id));
}

void RagIngestionTabHelper::OnPermissionCheckComplete(
    int check_id,
    RagIngestionService::BackendPermissionInfo info) {
  // Answers for a page that is gone are dropped.
  if (!gated_page_ || gated_page_->check_id != check_id) {
    return;
  }
  RagIngestionService* service = GetService();
  if (!service) {
    return;
  }
  const GURL url = gated_page_->url;
  const std::string host =
      info.canonical_host.empty() ? std::string(url.host())
                                  : info.canonical_host;

  // The backend can't be reached: show what the user last chose for the
  // site.
  if (info.is_error) {
    ShowLocalPermissionState(url);
    return;
  }

  // A stale answer only shows state.
  if (info.is_stale) {
    if (info.status == BackendStatus::kKnownAllowed) {
      SetIconState(IconState::kActive);
    } else if (info.status == BackendStatus::kKnownBlocked) {
      SetIconState(IconState::kDisabled);
    } else {
      ShowLocalPermissionState(url);
    }
    return;
  }

  // The service has copied the answer already.
  if (info.status == BackendStatus::kKnownAllowed) {
    SetIconState(IconState::kActive);
    AutoIngestGatedPage(host);
    return;
  }
  if (info.status == BackendStatus::kKnownBlocked) {
    SetIconState(IconState::kDisabled);
    return;
  }

  // The backend hasn't decided, and so the setting here is undecided too:
  // the first-run choice to allow every site, or the user's.
  ProfileIOS* profile =
      ProfileIOS::FromBrowserState(web_state_->GetBrowserState());
  const bool always_allow =
      profile->GetPrefs()->GetBoolean(prefs::kJatterAlwaysAllowPersonalization);
  const UserPermission local_status = service->GetUserPermission(url);
  if (local_status == UserPermission::kGranted || always_allow) {
    if (always_allow && local_status != UserPermission::kGranted) {
      service->SetUserPermission(url, UserPermission::kGranted);
    }
    SetIconState(IconState::kActive);
    AutoIngestGatedPage(host);
  } else if (local_status == UserPermission::kDenied) {
    SetIconState(IconState::kDisabled);
  } else {
    SetIconState(IconState::kOffer);
    // Not over another tab: the user may have switched while the backend
    // answered. The icon still offers when they come back.
    if (web_state_->IsVisible()) {
      ShowPermissionUI();
    }
  }
}

bool RagIngestionTabHelper::IsGatedPageShowing() const {
  return gated_page_ && web_state_ && gated_page_->page_id == page_id_ &&
         web_state_->GetLastCommittedURL().GetWithoutRef() == gated_page_->url;
}

void RagIngestionTabHelper::AutoIngestGatedPage(
    const std::string& canonical_host) {
  RagIngestionService* service = GetService();
  if (!service || !IsGatedPageShowing()) {
    return;
  }
  if (!service->RecordIngestion(gated_page_->url, gated_page_->text)) {
    RAG_DEBUG_LOG() << "Not uploading: unchanged since its last upload.";
    return;
  }
  IngestGatedPage(canonical_host);
}

void RagIngestionTabHelper::IngestGatedPage(const std::string& canonical_host) {
  RagIngestionService* service = GetService();
  if (!service || !IsGatedPageShowing() || gated_page_->text.empty()) {
    RAG_DEBUG_LOG() << "Not uploading: the page changed since its check.";
    return;
  }
  RAG_DEBUG_LOG() << "Uploading " << gated_page_->url;
  service->StartPassiveLearningPipeline(
      gated_page_->url, canonical_host,
      base::UTF16ToUTF8(web_state_->GetTitle()), gated_page_->text);
}

void RagIngestionTabHelper::OnPermissionDecision(const GURL& url,
                                                 bool allowed) {
  RagIngestionService* service = GetService();
  if (!service) {
    return;
  }
  if (!allowed) {
    service->SetUserPermission(url, UserPermission::kDenied);
    SetIconState(IconState::kDisabled);
    return;
  }
  service->SetUserPermission(url, UserPermission::kGranted);
  SetIconState(IconState::kActive);
  // The user said yes to this page: upload it even if it was lately.
  if (IsGatedPageShowing() && gated_page_->url == url.GetWithoutRef()) {
    service->RecordIngestion(gated_page_->url, gated_page_->text);
    IngestGatedPage(std::string(url.host()));
  }
}

// ===========================================================================
// UI
// ===========================================================================

void RagIngestionTabHelper::SetIconState(IconState state) {
  icon_state_ = state;
  UpdateLocationBarUI();
}

void RagIngestionTabHelper::ShowLocalPermissionState(const GURL& url) {
  RagIngestionService* service = GetService();
  if (!service) {
    return;
  }
  switch (service->GetUserPermission(url)) {
    case UserPermission::kGranted:
      SetIconState(IconState::kActive);
      break;
    case UserPermission::kDenied:
      SetIconState(IconState::kDisabled);
      break;
    case UserPermission::kUndecided:
      // Offering needs the backend's answer.
      SetIconState(IconState::kHidden);
      break;
  }
}

void RagIngestionTabHelper::ShowPermissionUI() {
  if (!web_state_) {
    return;
  }
  ProfileIOS* profile =
      ProfileIOS::FromBrowserState(web_state_->GetBrowserState());
  BrowserList* browser_list = BrowserListFactory::GetForProfile(profile);

  Browser* active_browser = nullptr;
  for (Browser* browser :
       browser_list->BrowsersOfType(BrowserList::BrowserType::kRegular)) {
    if (browser->GetWebStateList()->GetIndexOfWebState(web_state_) !=
        WebStateList::kInvalidIndex) {
      active_browser = browser;
      break;
    }
  }
  if (!active_browser) {
    return;
  }

  id<RagCommands> rag_handler =
      HandlerForProtocol(active_browser->GetCommandDispatcher(), RagCommands);
  const GURL url = web_state_->GetLastCommittedURL();
  NSString* host_payload = base::SysUTF8ToNSString(url.host());
  NSString* site_name = base::SysUTF16ToNSString(web_state_->GetTitle());

  if (icon_state_ == IconState::kOffer) {
    // Ask for permission (drop-down banner).
    auto callback =
        base::BindRepeating(&RagIngestionTabHelper::OnPermissionDecision,
                            weak_factory_.GetWeakPtr(), url);
    RagPermissionDecisionBlock decision_block = ^(BOOL allowed) {
      callback.Run(allowed);
    };
    [rag_handler showRagPermissionUIForHost:host_payload
                            decisionHandler:decision_block];
  } else if (icon_state_ == IconState::kActive ||
             icon_state_ == IconState::kDisabled) {
    // Already decided (management bottom sheet).
    [rag_handler showRagManagementUIForHost:host_payload
                                   siteName:site_name
                                  isEnabled:icon_state_ == IconState::kActive];
  }
}

void RagIngestionTabHelper::UpdateLocationBarUI() {
  if (!web_state_) {
    return;
  }
  ProfileIOS* profile =
      ProfileIOS::FromBrowserState(web_state_->GetBrowserState());
  BrowserList* browser_list = BrowserListFactory::GetForProfile(profile);
  for (Browser* browser :
       browser_list->BrowsersOfType(BrowserList::BrowserType::kRegular)) {
    if (browser->GetWebStateList()->GetIndexOfWebState(web_state_) !=
        WebStateList::kInvalidIndex) {
      id<RagLocationBarCommands> location_bar_handler = HandlerForProtocol(
          browser->GetCommandDispatcher(), RagLocationBarCommands);
      [location_bar_handler updateRagLocationBarIcon];
      break;
    }
  }
}

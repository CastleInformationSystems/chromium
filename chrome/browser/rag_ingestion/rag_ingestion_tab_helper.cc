// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/rag_ingestion/rag_ingestion_tab_helper.h"

#include <utility>

#include "base/command_line.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/logging.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/thread_pool.h"
#include "build/build_config.h"
#include "chrome/browser/jatter/jatter_environment.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/rag_ingestion/rag_ingestion_page_extraction.h"
#include "chrome/browser/rag_ingestion/rag_ingestion_service_factory.h"
#if BUILDFLAG(IS_ANDROID)
#include "chrome/browser/ui/android/rag_ingestion/rag_ingestion_controller_android.h"
#else
#include "chrome/browser/ui/rag_ingestion/rag_ingestion_page_action_controller.h"
#endif
#include "chrome/common/pref_names.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/storage_partition.h"
#include "content/public/browser/web_contents.h"
#include "content/public/common/mhtml_generation_params.h"
#include "net/base/load_flags.h"
#include "net/cookies/site_for_cookies.h"
#include "net/http/http_response_headers.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"

WEB_CONTENTS_USER_DATA_KEY_IMPL(RagIngestionTabHelper);

using rag_ingestion::Classification;
using rag_ingestion::Verdict;
using UserPermission = RagIngestionService::UserPermission;
using BackendStatus = RagIngestionService::BackendStatus;

#ifndef JATTER_PRODUCTION_MODE
#define RAG_DEBUG_LOG() LOG(INFO) << "[RAG-DEBUG] "
#else
#define RAG_DEBUG_LOG() EAT_STREAM_PARAMETERS
#endif

namespace {

// Shows every page as login-gated, for testing the UI.
const char kRagForceAuthWallSwitch[] = "rag-force-auth-wall";

// Single-page apps swap their content in after the URL changes.
constexpr base::TimeDelta kRouteChangeDelay = base::Milliseconds(1500);

// MHTML this small was likely saved before the page filled in.
constexpr int64_t kSmallMhtmlBytes = 25000;
constexpr int kMaxMhtmlRetries = 2;
// Larger pages aren't read into memory at all.
constexpr int64_t kMaxMhtmlBytes = 50 * 1024 * 1024;
constexpr base::TimeDelta kMhtmlRetryDelay = base::Seconds(2);

int64_t MillisecondsSince(base::TimeTicks start) {
  return (base::TimeTicks::Now() - start).InMilliseconds();
}

void DeleteFileInBackground(const base::FilePath& path) {
  base::ThreadPool::PostTask(
      FROM_HERE, {base::MayBlock(), base::TaskPriority::BEST_EFFORT},
      base::BindOnce(base::IgnoreResult(&base::DeleteFile), path));
}

// A file of its own for each page, so that tabs and profiles saving at the
// same time don't overwrite each other.
std::optional<base::FilePath> CreateMhtmlFile() {
  base::FilePath path;
  if (!base::CreateTemporaryFile(&path)) {
    return std::nullopt;
  }
  return path;
}

// Off the UI thread: the MHTML can be tens of megabytes.
std::string ReadFilterAndDeleteMhtml(const base::FilePath& path) {
  std::string mhtml;
  base::ReadFileToString(path, &mhtml);
  base::DeleteFile(path);
  if (mhtml.empty()) {
    return std::string();
  }
  return RagIngestionService::FilterMhtmlToTextOnly(mhtml);
}

}  // namespace

RagIngestionTabHelper::Check::Check() = default;
RagIngestionTabHelper::Check::~Check() = default;

RagIngestionTabHelper::GatedPage::GatedPage(int check_id,
                                            const GURL& url,
                                            content::WeakDocumentPtr document,
                                            std::string text)
    : check_id(check_id),
      url(url),
      document(std::move(document)),
      text(std::move(text)) {}
RagIngestionTabHelper::GatedPage::GatedPage(const GatedPage&) = default;
RagIngestionTabHelper::GatedPage& RagIngestionTabHelper::GatedPage::operator=(
    const GatedPage&) = default;
RagIngestionTabHelper::GatedPage::~GatedPage() = default;

RagIngestionTabHelper::RagIngestionTabHelper(content::WebContents* web_contents)
    : content::WebContentsObserver(web_contents),
      content::WebContentsUserData<RagIngestionTabHelper>(*web_contents) {}

RagIngestionTabHelper::~RagIngestionTabHelper() {
  CancelCheck();
}

RagIngestionService* RagIngestionTabHelper::GetService() {
  Profile* profile =
      Profile::FromBrowserContext(web_contents()->GetBrowserContext());
  // The service belongs to the original profile; Incognito pages must never
  // reach it.
  if (profile->IsOffTheRecord()) {
    return nullptr;
  }
  RagIngestionService* service =
      RagIngestionServiceFactory::GetForProfile(profile);
  if (service) {
    service_ = service->GetWeakPtr();
  }
  return service;
}

bool RagIngestionTabHelper::ShouldIgnoreUrl(const GURL& url) const {
  // Browser pages, files, data: and extension pages.
  if (!url.SchemeIsHTTPOrHTTPS()) {
    return true;
  }
  // Jatter itself, and local development.
  return url.host() == jatter::kAppHost || url.host() == "www.jatter.ai" ||
         url.host() == "localhost" || url.host() == "127.0.0.1";
}

// ===========================================================================
// When to check
// ===========================================================================

void RagIngestionTabHelper::DidFinishNavigation(
    content::NavigationHandle* handle) {
  if (!handle->IsInPrimaryMainFrame() || !handle->HasCommitted()) {
    return;
  }
  const GURL url = handle->GetURL().GetWithoutRef();

  if (handle->IsSameDocument()) {
    // A fragment change keeps the page; a new route is a new page.
    if (url == document_url_) {
      return;
    }
    document_url_ = url;
    document_was_post_ = false;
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
  mhtml_retry_timer_.Stop();
  check_when_visible_ = false;

  document_url_ = url;
  document_was_post_ = handle->IsPost();
  const net::HttpResponseHeaders* headers = handle->GetResponseHeaders();
  document_http_status_ = headers ? headers->response_code() : 0;
  std::string mime_type;
  document_is_pdf_ = headers && headers->GetMimeType(&mime_type) &&
                     mime_type == "application/pdf";

  if (document_is_pdf_) {
    // PDFs on sites the user lets Jatter learn are uploaded as they are.
    RagIngestionService* service = GetService();
    if (service && !ShouldIgnoreUrl(handle->GetURL()) &&
        service->GetUserPermission(handle->GetURL()) ==
            UserPermission::kGranted) {
      LOG(INFO) << "[RAG] Intercepted in-browser PDF for learned site. "
                   "Fetching bytes...";
      FetchPdfBytesForIngestion(handle->GetURL());
    }
    return;
  }

  // Pages restored from the back-forward cache or activated from a prerender
  // have loaded already: no DOMContentLoaded follows.
  if (handle->IsServedFromBackForwardCache() ||
      handle->IsPrerenderedPageActivation()) {
    MaybeStartCheck();
  }
}

void RagIngestionTabHelper::DOMContentLoaded(content::RenderFrameHost* frame) {
  // The page extractor waits for the text to settle, so there's no need to
  // wait for every image and ad to load.
  if (frame == web_contents()->GetPrimaryMainFrame()) {
    MaybeStartCheck();
  }
}

void RagIngestionTabHelper::OnVisibilityChanged(
    content::Visibility visibility) {
  if (visibility != content::Visibility::HIDDEN && check_when_visible_) {
    MaybeStartCheck();
  }
}

// ===========================================================================
// The check
// ===========================================================================

void RagIngestionTabHelper::MaybeStartCheck() {
  check_when_visible_ = false;
  route_change_timer_.Stop();
  if (document_is_pdf_) {
    return;
  }

  content::RenderFrameHost* frame = web_contents()->GetPrimaryMainFrame();
  const GURL& url = web_contents()->GetLastCommittedURL();
  if (!frame || !frame->IsRenderFrameLive() || frame->IsErrorDocument() ||
      ShouldIgnoreUrl(url)) {
    return;
  }
  RagIngestionService* service = GetService();
  if (!service) {
    return;
  }

  // Tabs opened in the background are checked when the user looks at them,
  // if ever.
  if (web_contents()->GetVisibility() == content::Visibility::HIDDEN) {
    check_when_visible_ = true;
    return;
  }

  CancelCheck();

  if (base::CommandLine::ForCurrentProcess()->HasSwitch(
          kRagForceAuthWallSwitch)) {
    gated_page_.emplace(next_check_id_++, url.GetWithoutRef(),
                        frame->GetWeakDocumentPtr(), std::string());
    OnPermissionCheckComplete(gated_page_->check_id,
                              RagIngestionService::BackendPermissionInfo());
    return;
  }

  if (service->GetUserPermission(url) == UserPermission::kDenied) {
    CheckDeniedSite(url);
    return;
  }

  std::optional<Verdict> cached = service->GetCachedVerdict(url);
  if (cached == Verdict::kPublic) {
    RAG_DEBUG_LOG() << "Public (cached): " << url;
    HideUi();
    return;
  }
  StartCheck(frame, url, cached);
}

void RagIngestionTabHelper::StartCheck(content::RenderFrameHost* frame,
                                       const GURL& url,
                                       std::optional<Verdict> cached_verdict) {
  check_ = std::make_unique<Check>();
  check_->id = next_check_id_++;
  check_->url = url.GetWithoutRef();
  check_->document = frame->GetWeakDocumentPtr();
  check_->started = base::TimeTicks::Now();
  check_->cached_verdict = cached_verdict;
  RAG_DEBUG_LOG() << "Check " << check_->id << " started: " << check_->url
                  << (cached_verdict ? " (cached: authenticated)" : "");

  // The live page and the anonymous copy load side by side.
  check_->live_extractor = std::make_unique<rag_ingestion::PageExtractor>(
      frame, base::BindOnce(&RagIngestionTabHelper::OnLivePageRead,
                            weak_factory_.GetWeakPtr(), check_->id));
  check_->live_extractor->Start();
  if (!cached_verdict) {
    RequestAnonymousCopy();
  }
}

void RagIngestionTabHelper::RequestAnonymousCopy() {
  RagIngestionService* service = GetService();
  if (!check_ || !service) {
    return;
  }
  // Loading the URL again could submit a form again, or use up a one-time
  // link (sign-in, confirmation, unsubscribe).
  if (document_was_post_ || rag_ingestion::HasOneTimeTokenParams(
                                web_contents()->GetLastCommittedURL())) {
    rag_ingestion::AnonPage skipped;
    skipped.outcome = rag_ingestion::AnonLoadOutcome::kSkipped;
    check_->anon = std::move(skipped);
    return;
  }
  check_->anon_request_id = service->LoadAnonymousCopy(
      check_->url,
      base::BindOnce(&RagIngestionTabHelper::OnAnonymousCopyLoaded,
                     weak_factory_.GetWeakPtr(), check_->id));
}

void RagIngestionTabHelper::CancelCheck() {
  if (!check_) {
    return;
  }
  if (check_->anon_request_id && service_) {
    service_->CancelAnonymousCopy(check_->anon_request_id);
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
  live.http_status = document_http_status_;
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
  if (check->anon_request_id && service_) {
    service_->CancelAnonymousCopy(check->anon_request_id);
  }
  if (check_done_callback_for_testing_) {
    check_done_callback_for_testing_.Run(check->url, result);
  }

  switch (result.verdict) {
    case Verdict::kAuthenticated:
      gated_page_.emplace(
          check->id, check->url, check->document,
          check->live ? std::move(check->live->signals.text) : std::string());
      ReportAuthWall();
      break;
    case Verdict::kPublic:
      HideUi();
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
      url, base::BindOnce(
               &RagIngestionTabHelper::OnDeniedSiteStatus,
               weak_factory_.GetWeakPtr(), url.GetWithoutRef(),
               web_contents()->GetPrimaryMainFrame()->GetWeakDocumentPtr()));
}

void RagIngestionTabHelper::OnDeniedSiteStatus(
    GURL url,
    content::WeakDocumentPtr document,
    RagIngestionService::BackendPermissionInfo info) {
  content::RenderFrameHost* frame = document.AsRenderFrameHostIfValid();
  if (!frame || frame != web_contents()->GetPrimaryMainFrame() ||
      web_contents()->GetLastCommittedURL().GetWithoutRef() != url) {
    return;
  }
  RagIngestionService* service = GetService();
  if (!service) {
    return;
  }
  if (info.status == BackendStatus::kKnownAllowed && !info.is_stale &&
      !info.is_error) {
    service->SyncLocalSettingFromBackend(url, UserPermission::kGranted);
    if (service->GetUserPermission(url) != UserPermission::kDenied) {
      MaybeStartCheck();
    }
    return;
  }

#if BUILDFLAG(IS_ANDROID)
  RagIngestionControllerAndroid::CreateForWebContents(web_contents());
  if (auto* controller =
          RagIngestionControllerAndroid::FromWebContents(web_contents())) {
    controller->ShowDisabledState();
  }
#else
  RagIngestionPageActionController::CreateForWebContents(web_contents());
  if (auto* controller =
          RagIngestionPageActionController::FromWebContents(web_contents())) {
    if (!info.is_error) {
      controller->SetBackendInfo(info);
    }
    controller->ShowDisabledState();
  }
#endif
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

  // =========================================================================
  // 1. BACKEND UNREACHABLE: show what the user last chose for the site.
  // =========================================================================
  if (info.is_error) {
    ShowLocalPermissionState(url);
    return;
  }

  // =========================================================================
  // 2. CROSS-PLATFORM BUSINESS LOGIC (No UI). A stale answer only shows
  //    state.
  // =========================================================================
  if (!info.is_stale) {
    if (info.status == BackendStatus::kKnownAllowed) {
      service->SyncLocalSettingFromBackend(url, UserPermission::kGranted);
      AutoIngestGatedPage();
    } else if (info.status == BackendStatus::kKnownBlocked) {
      service->SyncLocalSettingFromBackend(url, UserPermission::kDenied);
    }
  }

  // =========================================================================
  // 3. PLATFORM-SPECIFIC UI LOGIC
  // =========================================================================
  Profile* profile =
      Profile::FromBrowserContext(web_contents()->GetBrowserContext());
  const bool always_allow =
      profile->GetPrefs()->GetBoolean(prefs::kJatterAlwaysAllowPersonalization);
  const UserPermission local_status = service->GetUserPermission(url);

#if BUILDFLAG(IS_ANDROID)
  // --- ANDROID UI ---
  RagIngestionControllerAndroid::CreateForWebContents(web_contents());
  auto* controller =
      RagIngestionControllerAndroid::FromWebContents(web_contents());
  if (!controller) {
    return;
  }
#else
  // --- DESKTOP UI ---
  RagIngestionPageActionController::CreateForWebContents(web_contents());
  auto* controller =
      RagIngestionPageActionController::FromWebContents(web_contents());
  if (!controller) {
    return;
  }
  controller->SetBackendInfo(info);
#endif

  if (info.status == BackendStatus::kKnownAllowed) {
    controller->ShowActiveState();
  } else if (info.status == BackendStatus::kKnownBlocked) {
    controller->ShowDisabledState();
  } else if (local_status == UserPermission::kGranted || always_allow) {
    controller->ShowActiveState();
    // Auto-ingest if the backend didn't know about this allowed site. Only
    // pages the check found login-gated get here.
    if (always_allow && local_status != UserPermission::kGranted) {
      service->SetUserPermission(url, UserPermission::kGranted);
      AutoIngestGatedPage();
    }
  } else if (local_status == UserPermission::kDenied) {
    controller->ShowDisabledState();
  } else {
#if BUILDFLAG(IS_ANDROID)
    controller->ShowOfferPrompt(url);
#else
    controller->ShowOfferState();
#endif
  }
}

bool RagIngestionTabHelper::IsGatedPageShowing() const {
  if (!gated_page_) {
    return false;
  }
  content::RenderFrameHost* frame =
      gated_page_->document.AsRenderFrameHostIfValid();
  return frame && frame == web_contents()->GetPrimaryMainFrame() &&
         web_contents()->GetLastCommittedURL().GetWithoutRef() ==
             gated_page_->url;
}

void RagIngestionTabHelper::IngestCurrentPage() {
  if (!IsGatedPageShowing()) {
    RAG_DEBUG_LOG() << "Not uploading: the page changed since its check.";
    return;
  }
  if (RagIngestionService* service = GetService()) {
    service->RecordIngestion(gated_page_->url, gated_page_->text);
  }
  GenerateMhtml(gated_page_->check_id, 0);
}

void RagIngestionTabHelper::AutoIngestGatedPage() {
  RagIngestionService* service = GetService();
  if (!service || !IsGatedPageShowing()) {
    return;
  }
  if (!service->RecordIngestion(gated_page_->url, gated_page_->text)) {
    RAG_DEBUG_LOG() << "Not uploading: unchanged since its last upload.";
    return;
  }
  GenerateMhtml(gated_page_->check_id, 0);
}

void RagIngestionTabHelper::GenerateMhtml(int check_id, int attempt) {
  if (!gated_page_ || gated_page_->check_id != check_id ||
      !IsGatedPageShowing()) {
    return;
  }
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_VISIBLE},
      base::BindOnce(&CreateMhtmlFile),
      base::BindOnce(&RagIngestionTabHelper::OnMhtmlFileCreated,
                     weak_factory_.GetWeakPtr(), check_id, attempt));
}

// static
void RagIngestionTabHelper::OnMhtmlFileCreated(
    base::WeakPtr<RagIngestionTabHelper> helper,
    int check_id,
    int attempt,
    std::optional<base::FilePath> path) {
  if (!path) {
    return;
  }
  if (!helper || !helper->gated_page_ ||
      helper->gated_page_->check_id != check_id ||
      !helper->IsGatedPageShowing()) {
    DeleteFileInBackground(*path);
    return;
  }
  helper->web_contents()->GenerateMHTML(
      content::MHTMLGenerationParams(*path),
      base::BindOnce(&RagIngestionTabHelper::OnMhtmlGenerated, helper,
                     check_id, attempt, *path));
}

// static
void RagIngestionTabHelper::OnMhtmlGenerated(
    base::WeakPtr<RagIngestionTabHelper> helper,
    int check_id,
    int attempt,
    base::FilePath path,
    int64_t size) {
  if (!helper) {
    DeleteFileInBackground(path);
    return;
  }
  helper->UploadMhtml(check_id, attempt, std::move(path), size);
}

void RagIngestionTabHelper::UploadMhtml(int check_id,
                                        int attempt,
                                        base::FilePath path,
                                        int64_t size) {
  // The user may have moved on while the page was saved.
  if (size <= 0 || size > kMaxMhtmlBytes || !gated_page_ ||
      gated_page_->check_id != check_id || !IsGatedPageShowing()) {
    DeleteFileInBackground(path);
    return;
  }
  if (size <= kSmallMhtmlBytes && attempt < kMaxMhtmlRetries) {
    RAG_DEBUG_LOG() << "MHTML size (" << size
                    << " bytes) is small. Retrying in 2 seconds (attempt "
                    << attempt + 1 << "/" << kMaxMhtmlRetries << ").";
    DeleteFileInBackground(path);
    mhtml_retry_timer_.Start(
        FROM_HERE, kMhtmlRetryDelay,
        base::BindOnce(&RagIngestionTabHelper::GenerateMhtml,
                       base::Unretained(this), check_id, attempt + 1));
    return;
  }
  RagIngestionService* service = GetService();
  if (!service) {
    DeleteFileInBackground(path);
    return;
  }
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_VISIBLE},
      base::BindOnce(&ReadFilterAndDeleteMhtml, path),
      base::BindOnce(&RagIngestionService::UploadFilteredPage,
                     service->GetWeakPtr(), gated_page_->url,
                     base::UTF16ToUTF8(web_contents()->GetTitle())));
}

// ===========================================================================
// UI
// ===========================================================================

void RagIngestionTabHelper::HideUi() {
#if BUILDFLAG(IS_ANDROID)
  if (auto* controller =
          RagIngestionControllerAndroid::FromWebContents(web_contents())) {
    controller->Hide();
  }
#else
  if (auto* controller =
          RagIngestionPageActionController::FromWebContents(web_contents())) {
    controller->Hide();
  }
#endif
}

void RagIngestionTabHelper::ShowLocalPermissionState(const GURL& url) {
  RagIngestionService* service = GetService();
  if (!service) {
    return;
  }
  const UserPermission permission = service->GetUserPermission(url);
  if (permission == UserPermission::kUndecided) {
    // Offering needs the backend's answer.
    HideUi();
    return;
  }
#if BUILDFLAG(IS_ANDROID)
  RagIngestionControllerAndroid::CreateForWebContents(web_contents());
  auto* controller =
      RagIngestionControllerAndroid::FromWebContents(web_contents());
#else
  RagIngestionPageActionController::CreateForWebContents(web_contents());
  auto* controller =
      RagIngestionPageActionController::FromWebContents(web_contents());
#endif
  if (!controller) {
    return;
  }
  if (permission == UserPermission::kGranted) {
    controller->ShowActiveState();
  } else {
    controller->ShowDisabledState();
  }
}

// ===========================================================================
// PDFs on learned sites
// ===========================================================================

void RagIngestionTabHelper::FetchPdfBytesForIngestion(const GURL& url) {
  auto request = std::make_unique<network::ResourceRequest>();
  request->url = url;
  request->site_for_cookies = net::SiteForCookies::FromUrl(url);
  request->load_flags = net::LOAD_DISABLE_CACHE;
  request->credentials_mode = network::mojom::CredentialsMode::kInclude;

  Profile* profile =
      Profile::FromBrowserContext(web_contents()->GetBrowserContext());
  auto url_loader_factory = profile->GetDefaultStoragePartition()
                                ->GetURLLoaderFactoryForBrowserProcess();

  net::NetworkTrafficAnnotationTag traffic_annotation =
      net::DefineNetworkTrafficAnnotation("rag_ingestion_pdf_fetcher", R"(
        semantics {
          sender: "RAG Ingestion Service"
          description: "Downloads PDF bytes from learned sites for ingestion."
          trigger: "User opens a PDF from an allowed RAG ingestion domain."
          data: "PDF file content."
          destination: OTHER
        }
        policy {
          cookies_allowed: YES
          cookies_store: "user"
          setting: "Feature is strictly opt-in."
        })");

  pdf_loader_ =
      network::SimpleURLLoader::Create(std::move(request), traffic_annotation);

  // Download up to 50MB into memory
  pdf_loader_->DownloadToString(
      url_loader_factory.get(),
      base::BindOnce(&RagIngestionTabHelper::OnPdfBytesFetched,
                     weak_factory_.GetWeakPtr(), url),
      network::SimpleURLLoader::kMaxBoundedStringDownloadSize);
}

void RagIngestionTabHelper::OnPdfBytesFetched(
    const GURL& url,
    std::optional<std::string> response_body) {
  if (!response_body) {
    LOG(ERROR) << "[RAG] Failed to fetch in-browser PDF bytes.";
    return;
  }

  RagIngestionService* service = GetService();
  if (!service) {
    return;
  }

  // 1. Extract the actual filename from the end of the URL path
  std::string filename = url.ExtractFileName();

  // 2. Smart Fallback: If the URL didn't have a clean filename, use the domain
  if (filename.empty()) {
    filename = std::string(url.host()) + "_document.pdf";
  } else if (!base::EndsWith(filename, ".pdf",
                             base::CompareCase::INSENSITIVE_ASCII)) {
    // Ensure it actually has the .pdf extension if it was something weird
    filename += ".pdf";
  }

  std::string page_title = base::UTF16ToUTF8(web_contents()->GetTitle());

  LOG(INFO) << "[RAG] Sending PDF to ingestion pipeline as: " << filename;

  // 3. Pass the dynamic filename to the unified ingestion pipeline
  service->StartDocumentIngestion(url, page_title, *response_body,
                                  "application/pdf", filename);
}

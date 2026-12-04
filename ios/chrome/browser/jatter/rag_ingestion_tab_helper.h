// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef IOS_CHROME_BROWSER_JATTER_RAG_INGESTION_TAB_HELPER_H_
#define IOS_CHROME_BROWSER_JATTER_RAG_INGESTION_TAB_HELPER_H_

#include <memory>
#include <optional>
#include <string>

#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "components/rag_ingestion/core/auth_wall_classifier.h"
#import "ios/chrome/browser/jatter/rag_ingestion_service.h"
#include "ios/web/public/web_state_observer.h"
#include "ios/web/public/web_state_user_data.h"
#include "url/gurl.h"

namespace rag_ingestion {
class WebStatePageExtractor;
}

namespace web {
class NavigationContext;
class WebState;
}  // namespace web

// Decides, for each page the user views, whether it shows login-gated content
// (see components/rag_ingestion/core/auth_wall_classifier.h), and if so offers
// to learn the site or, where the user allowed it, uploads the page's text.
// The same decision as on desktop and Android, with the same classifier,
// scripts and caches.
//
// A check reads the page in the tab and, at the same time, a cookieless copy
// of the same URL that RagIngestionService loads. Cheap gates come first: the
// URL, the user's setting for the site, recent verdicts, whether the tab is
// on screen. Not attached to off-the-record tabs.
class RagIngestionTabHelper
    : public web::WebStateObserver,
      public web::WebStateUserData<RagIngestionTabHelper> {
 public:
  ~RagIngestionTabHelper() override;
  RagIngestionTabHelper(const RagIngestionTabHelper&) = delete;
  RagIngestionTabHelper& operator=(const RagIngestionTabHelper&) = delete;

  // What the location bar shows for this tab.
  enum class IconState {
    kHidden,    // No icon.
    kActive,    // Learning the site.
    kDisabled,  // The user turned the site off.
    kOffer,     // Login-gated, and the user hasn't decided.
  };
  IconState GetIconState() const { return icon_state_; }

  // Asks about the site (when offering) or shows its settings.
  void ShowPermissionUI();

  // Runs after each check that reaches a verdict.
  using CheckDoneCallback =
      base::RepeatingCallback<void(const GURL& url,
                                   const rag_ingestion::Classification&)>;
  void SetCheckDoneCallbackForTesting(CheckDoneCallback callback) {
    check_done_callback_for_testing_ = std::move(callback);
  }

 private:
  explicit RagIngestionTabHelper(web::WebState* web_state);
  friend class web::WebStateUserData<RagIngestionTabHelper>;

  // One check of one page.
  struct Check {
    Check();
    ~Check();

    int id = 0;
    GURL url;  // Without its fragment.
    int page_id = 0;
    base::TimeTicks started;
    // A recent verdict for this URL; then the anonymous copy isn't loaded.
    std::optional<rag_ingestion::Verdict> cached_verdict;
    std::unique_ptr<rag_ingestion::WebStatePageExtractor> live_extractor;
    int anon_request_id = 0;
    std::optional<rag_ingestion::LivePage> live;
    std::optional<rag_ingestion::AnonPage> anon;
  };

  // The page the last check found login-gated, while it stays in the tab.
  struct GatedPage {
    GatedPage(int check_id, const GURL& url, int page_id, std::string text);
    GatedPage(const GatedPage&);
    GatedPage& operator=(const GatedPage&);
    ~GatedPage();

    int check_id = 0;
    GURL url;  // Without its fragment.
    int page_id = 0;
    std::string text;  // What is uploaded.
  };

  // web::WebStateObserver:
  void DidFinishNavigation(web::WebState* web_state,
                           web::NavigationContext* navigation_context) override;
  void WasShown(web::WebState* web_state) override;
  void WebStateDestroyed(web::WebState* web_state) override;

  RagIngestionService* GetService();
  bool ShouldIgnoreUrl(const GURL& url) const;
  bool IsReadableDocument() const;

  // --- The check ---
  void MaybeStartCheck();
  void StartCheck(const GURL& url,
                  std::optional<rag_ingestion::Verdict> cached_verdict);
  void RequestAnonymousCopy();
  AnonPageLoader::Params AnonymousCopyParams() const;
  void CancelCheck();
  void OnLivePageRead(int check_id,
                      std::optional<rag_ingestion::PageSignals> signals);
  void OnAnonymousCopyLoaded(int check_id, rag_ingestion::AnonPage page);
  void MaybeClassify();
  void OnClassified(int check_id, rag_ingestion::Classification result);
  void FinishCheck(const rag_ingestion::Classification& result);

  // --- Sites the user turned off ---
  void CheckDeniedSite(const GURL& url);
  void OnDeniedSiteStatus(GURL url,
                          int page_id,
                          RagIngestionService::BackendPermissionInfo info);

  // --- Acting on a login-gated page ---
  void ReportAuthWall();
  void OnPermissionCheckComplete(
      int check_id,
      RagIngestionService::BackendPermissionInfo info);
  bool IsGatedPageShowing() const;
  // Uploads the gated page unless it was uploaded unchanged lately.
  void AutoIngestGatedPage(const std::string& canonical_host);
  void IngestGatedPage(const std::string& canonical_host);
  void OnPermissionDecision(const GURL& url, bool allowed);

  // --- UI ---
  void SetIconState(IconState state);
  void ShowLocalPermissionState(const GURL& url);
  void UpdateLocationBarUI();

  raw_ptr<web::WebState> web_state_ = nullptr;

  // What the last navigation said about the page in the tab.
  GURL page_url_;  // Without its fragment; follows client-side routes.
  // Counts pages: cross-document navigations and new client-side routes.
  int page_id_ = 0;
  int page_http_status_ = 0;
  bool page_was_post_ = false;
  bool page_is_error_ = false;

  std::unique_ptr<Check> check_;
  int next_check_id_ = 1;
  std::optional<GatedPage> gated_page_;
  // A check waits for the tab to be shown.
  bool check_when_visible_ = false;

  IconState icon_state_ = IconState::kHidden;

  CheckDoneCallback check_done_callback_for_testing_;
  base::OneShotTimer route_change_timer_;

  base::WeakPtrFactory<RagIngestionTabHelper> weak_factory_{this};
};

#endif  // IOS_CHROME_BROWSER_JATTER_RAG_INGESTION_TAB_HELPER_H_

// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_RAG_INGESTION_RAG_INGESTION_TAB_HELPER_H_
#define CHROME_BROWSER_RAG_INGESTION_RAG_INGESTION_TAB_HELPER_H_

#include <memory>
#include <optional>
#include <string>

#include "base/files/file_path.h"
#include "base/memory/weak_ptr.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "chrome/browser/rag_ingestion/rag_ingestion_service.h"
#include "components/rag_ingestion/core/auth_wall_classifier.h"
#include "content/public/browser/weak_document_ptr.h"
#include "content/public/browser/web_contents_observer.h"
#include "content/public/browser/web_contents_user_data.h"
#include "services/network/public/cpp/simple_url_loader.h"
#include "url/gurl.h"

namespace content {
class NavigationHandle;
class RenderFrameHost;
class WebContents;
}  // namespace content

namespace rag_ingestion {
class PageExtractor;
}

// Decides, for each page the user views, whether it shows login-gated content
// (see components/rag_ingestion/core/auth_wall_classifier.h), and if so offers
// to learn the site or, where the user allowed it, uploads the page.
//
// A check reads the page in the tab and, at the same time, a cookieless copy
// of the same URL that RagIngestionService loads. Cheap gates come first: the
// URL, the user's setting for the site, recent verdicts, whether the tab is
// on screen. Not attached to off-the-record tabs.
class RagIngestionTabHelper
    : public content::WebContentsObserver,
      public content::WebContentsUserData<RagIngestionTabHelper> {
 public:
  ~RagIngestionTabHelper() override;
  RagIngestionTabHelper(const RagIngestionTabHelper&) = delete;
  RagIngestionTabHelper& operator=(const RagIngestionTabHelper&) = delete;

  // Uploads the page in the tab, if it is still the one the last check found
  // login-gated. For the user's "Allow".
  void IngestCurrentPage();

  // Runs after each check that reaches a verdict.
  using CheckDoneCallback =
      base::RepeatingCallback<void(const GURL& url,
                                   const rag_ingestion::Classification&)>;
  void SetCheckDoneCallbackForTesting(CheckDoneCallback callback) {
    check_done_callback_for_testing_ = std::move(callback);
  }

 private:
  explicit RagIngestionTabHelper(content::WebContents* web_contents);
  friend class content::WebContentsUserData<RagIngestionTabHelper>;

  // One check of one page.
  struct Check {
    Check();
    ~Check();

    int id = 0;
    GURL url;  // Without its fragment.
    content::WeakDocumentPtr document;
    base::TimeTicks started;
    // A recent verdict for this URL; then the anonymous copy isn't loaded.
    std::optional<rag_ingestion::Verdict> cached_verdict;
    std::unique_ptr<rag_ingestion::PageExtractor> live_extractor;
    int anon_request_id = 0;
    std::optional<rag_ingestion::LivePage> live;
    std::optional<rag_ingestion::AnonPage> anon;
  };

  // The page the last check found login-gated, while it stays in the tab.
  struct GatedPage {
    GatedPage(int check_id,
              const GURL& url,
              content::WeakDocumentPtr document,
              std::string text);
    GatedPage(const GatedPage&);
    GatedPage& operator=(const GatedPage&);
    ~GatedPage();

    int check_id = 0;
    GURL url;  // Without its fragment.
    content::WeakDocumentPtr document;
    std::string text;  // For not uploading an unchanged page twice.
  };

  // content::WebContentsObserver:
  void DidFinishNavigation(content::NavigationHandle* handle) override;
  void DOMContentLoaded(content::RenderFrameHost* frame) override;
  void OnVisibilityChanged(content::Visibility visibility) override;

  RagIngestionService* GetService();
  bool ShouldIgnoreUrl(const GURL& url) const;

  // --- The check ---
  void MaybeStartCheck();
  void StartCheck(content::RenderFrameHost* frame,
                  const GURL& url,
                  std::optional<rag_ingestion::Verdict> cached_verdict);
  void RequestAnonymousCopy();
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
                          content::WeakDocumentPtr document,
                          RagIngestionService::BackendPermissionInfo info);

  // --- Acting on a login-gated page ---
  void ReportAuthWall();
  void OnPermissionCheckComplete(
      int check_id,
      RagIngestionService::BackendPermissionInfo info);
  bool IsGatedPageShowing() const;
  void AutoIngestGatedPage();
  void GenerateMhtml(int check_id, int attempt);
  static void OnMhtmlFileCreated(base::WeakPtr<RagIngestionTabHelper> helper,
                                 int check_id,
                                 int attempt,
                                 std::optional<base::FilePath> path);
  static void OnMhtmlGenerated(base::WeakPtr<RagIngestionTabHelper> helper,
                               int check_id,
                               int attempt,
                               base::FilePath path,
                               int64_t size);
  void UploadMhtml(int check_id, int attempt, base::FilePath path,
                   int64_t size);

  // --- UI ---
  void HideUi();
  void ShowLocalPermissionState(const GURL& url);

  // --- PDFs on learned sites ---
  void FetchPdfBytesForIngestion(const GURL& url);
  void OnPdfBytesFetched(const GURL& url,
                         std::optional<std::string> response_body);

  // What the last cross-document navigation said about the document.
  int document_http_status_ = 0;
  bool document_was_post_ = false;
  bool document_is_pdf_ = false;
  GURL document_url_;  // Without its fragment; follows same-document routes.

  std::unique_ptr<Check> check_;
  int next_check_id_ = 1;
  std::optional<GatedPage> gated_page_;
  // A check waits for the tab to be shown.
  bool check_when_visible_ = false;

  base::WeakPtr<RagIngestionService> service_;
  CheckDoneCallback check_done_callback_for_testing_;
  std::unique_ptr<network::SimpleURLLoader> pdf_loader_;
  base::OneShotTimer route_change_timer_;
  base::OneShotTimer mhtml_retry_timer_;

  base::WeakPtrFactory<RagIngestionTabHelper> weak_factory_{this};

  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

#endif  // CHROME_BROWSER_RAG_INGESTION_RAG_INGESTION_TAB_HELPER_H_

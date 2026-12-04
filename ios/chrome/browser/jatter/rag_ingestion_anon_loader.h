// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef IOS_CHROME_BROWSER_JATTER_RAG_INGESTION_ANON_LOADER_H_
#define IOS_CHROME_BROWSER_JATTER_RAG_INGESTION_ANON_LOADER_H_

#include <memory>
#include <string>

#include "base/functional/callback.h"
#include "base/memory/weak_ptr.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "base/values.h"
#include "components/rag_ingestion/core/auth_wall_classifier.h"
#include "components/rag_ingestion/core/page_reading.h"
#include "url/gurl.h"

@class NSError;
@class NSHTTPURLResponse;
@class RagIngestionAnonPageDelegate;
@class WKWebView;

// Loads a URL in a hidden web view with no cookies and reads what an
// anonymous visitor would see: the URLs it went through, its status and its
// text.
//
// Each load gets a web view of its own with a new non-persistent website data
// store, so that it shares nothing with the user's tabs, Incognito included,
// or with other loads, and leaves nothing behind. It reports once, after at
// most kTimeout, and its owner then deletes it.
class AnonPageLoader {
 public:
  using Callback = base::OnceCallback<void(rag_ingestion::AnonPage)>;

  static constexpr base::TimeDelta kTimeout = base::Seconds(8);

  struct Params {
    Params();
    Params(const Params&);
    Params& operator=(const Params&);
    ~Params();

    GURL url;
    // The user's tab's, so that the site serves the same kind of page.
    // Empty for WebKit's own.
    std::string user_agent;
    // The user's tab's, so that the page lays out the same.
    int viewport_width = 390;
    int viewport_height = 844;
  };

  // `callback` runs in a task of its own, so its owner may delete the loader
  // from it.
  AnonPageLoader(Params params, Callback callback);
  AnonPageLoader(const AnonPageLoader&) = delete;
  AnonPageLoader& operator=(const AnonPageLoader&) = delete;
  ~AnonPageLoader();

  void Start();

  // For the web view's delegate.
  void OnMainFrameNavigation(const GURL& url);
  void OnUrlChanged(const GURL& url);
  void OnMainFrameResponse(NSHTTPURLResponse* response);
  bool IsNavigationPending() const { return navigation_pending_; }
  void OnHttpAuthChallenge();
  void OnDownload();
  void OnCommitted();
  void OnFailedBeforeCommit(NSError* error);
  void OnContentProcessGone();

 private:
  void AppendToChain(const GURL& url);
  void Probe(int document);
  void OnProbed(int document, const base::Value& result);
  void Extract(int document);
  void OnExtracted(int document, const base::Value& result);
  void Evaluate(const char16_t* script,
                int document,
                void (AnonPageLoader::*method)(int, const base::Value&));
  void OnTimeout();
  void Finish(rag_ingestion::AnonLoadOutcome outcome);
  void TearDown();
  void RunCallback();

  Params params_;
  Callback callback_;
  bool finished_ = false;
  bool committed_ = false;
  bool navigation_pending_ = false;
  // Counts committed documents, so that a script's answer about a document
  // that has since been replaced is dropped.
  int document_ = 0;
  rag_ingestion::AnonPage result_;
  std::unique_ptr<rag_ingestion::TextSettleTracker> tracker_;

  WKWebView* __strong web_view_ = nil;
  RagIngestionAnonPageDelegate* __strong delegate_ = nil;
  bool observing_url_ = false;

  base::OneShotTimer timeout_;
  base::OneShotTimer probe_timer_;
  base::WeakPtrFactory<AnonPageLoader> weak_factory_{this};
};

#endif  // IOS_CHROME_BROWSER_JATTER_RAG_INGESTION_ANON_LOADER_H_

// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef IOS_CHROME_BROWSER_JATTER_RAG_INGESTION_PAGE_EXTRACTOR_H_
#define IOS_CHROME_BROWSER_JATTER_RAG_INGESTION_PAGE_EXTRACTOR_H_

#include <optional>

#include "base/functional/callback.h"
#include "base/memory/weak_ptr.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "base/values.h"
#include "components/rag_ingestion/core/auth_wall_classifier.h"
#include "components/rag_ingestion/core/page_reading.h"

namespace web {
class WebState;
}

namespace rag_ingestion {

// Reads the PageSignals of the page in a tab once its text has stopped
// changing: the iOS counterpart of chrome/browser's PageExtractor, with the
// same scripts and the same idea of settled.
//
// It may start as soon as a navigation commits: while the document is still
// loading, probes report it as not ready.
class WebStatePageExtractor {
 public:
  using Callback = base::OnceCallback<void(std::optional<PageSignals>)>;

  // A page that never answers is given up on after this.
  static constexpr base::TimeDelta kMaxDuration = base::Seconds(15);

  // `callback` runs at most once, in a task of its own, so it may delete the
  // extractor. It gets nullopt if the tab goes away or never answers.
  // Deleting the extractor cancels it, callback included. The owner cancels
  // it when the tab moves to another page.
  WebStatePageExtractor(web::WebState* web_state, Callback callback);
  WebStatePageExtractor(const WebStatePageExtractor&) = delete;
  WebStatePageExtractor& operator=(const WebStatePageExtractor&) = delete;
  ~WebStatePageExtractor();

  void Start();

 private:
  void Probe();
  void OnProbed(const base::Value* result);
  void Extract();
  void OnExtracted(const base::Value* result);
  void Finish(std::optional<PageSignals> signals);
  void RunCallback(std::optional<PageSignals> signals);

  base::WeakPtr<web::WebState> web_state_;
  Callback callback_;
  TextSettleTracker tracker_;
  bool finished_ = false;
  base::OneShotTimer timer_;
  base::OneShotTimer deadline_;
  base::WeakPtrFactory<WebStatePageExtractor> weak_factory_{this};
};

}  // namespace rag_ingestion

#endif  // IOS_CHROME_BROWSER_JATTER_RAG_INGESTION_PAGE_EXTRACTOR_H_

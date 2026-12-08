// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_RAG_INGESTION_RAG_INGESTION_PAGE_EXTRACTION_H_
#define CHROME_BROWSER_RAG_INGESTION_RAG_INGESTION_PAGE_EXTRACTION_H_

#include <optional>

#include "base/functional/callback.h"
#include "base/memory/weak_ptr.h"
#include "base/timer/timer.h"
#include "base/values.h"
#include "components/rag_ingestion/core/auth_wall_classifier.h"
#include "components/rag_ingestion/core/page_reading.h"
#include "content/public/browser/weak_document_ptr.h"

namespace content {
class RenderFrameHost;
}

namespace rag_ingestion {

// Reads a document's PageSignals once its text has stopped changing, with the
// scripts in components/rag_ingestion/core/page_reading.h. The same scripts
// read the user's tab and the anonymous copy, on every platform, so that
// identical pages read the same.
class PageExtractor {
 public:
  using Callback = base::OnceCallback<void(std::optional<PageSignals>)>;

  // `callback` runs at most once, in a task of its own, so it may delete the
  // extractor. It gets nullopt if the document goes away. Deleting the
  // extractor cancels it, callback included.
  PageExtractor(content::RenderFrameHost* frame, Callback callback);
  PageExtractor(const PageExtractor&) = delete;
  PageExtractor& operator=(const PageExtractor&) = delete;
  ~PageExtractor();

  void Start();

 private:
  content::RenderFrameHost* GetFrame() const;
  void Probe();
  void OnProbed(base::Value result);
  void Extract();
  void OnExtracted(base::Value result);
  void Finish(std::optional<PageSignals> signals);
  void RunCallback(std::optional<PageSignals> signals);

  content::WeakDocumentPtr document_;
  Callback callback_;
  TextSettleTracker tracker_;
  base::OneShotTimer timer_;
  base::WeakPtrFactory<PageExtractor> weak_factory_{this};
};

}  // namespace rag_ingestion

#endif  // CHROME_BROWSER_RAG_INGESTION_RAG_INGESTION_PAGE_EXTRACTION_H_

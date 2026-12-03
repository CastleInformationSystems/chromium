// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_RAG_INGESTION_RAG_INGESTION_ANON_LOADER_H_
#define CHROME_BROWSER_RAG_INGESTION_RAG_INGESTION_ANON_LOADER_H_

#include <memory>
#include <optional>

#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/timer/timer.h"
#include "components/rag_ingestion/core/auth_wall_classifier.h"
#include "content/public/browser/storage_partition_config.h"
#include "content/public/browser/web_contents_observer.h"
#include "url/gurl.h"

class Profile;

namespace content {
class WebContents;
}

namespace rag_ingestion {
class PageExtractor;
}

// Loads a URL in a hidden page with no cookies and reads what an anonymous
// visitor would see: the redirects it went through, its status and its text.
//
// The page lives in an in-memory storage partition that RagIngestionService
// owns and reuses, so that checks don't create a partition each. The loader
// reports once, after at most kTimeout, and its owner then deletes it.
class AnonPageLoader : public content::WebContentsObserver {
 public:
  using Callback = base::OnceCallback<void(rag_ingestion::AnonPage)>;

  static constexpr base::TimeDelta kTimeout = base::Seconds(8);

  // `callback` runs in a task of its own, so its owner may delete the loader
  // from it.
  AnonPageLoader(Profile* profile,
                 const content::StoragePartitionConfig& partition,
                 const GURL& url,
                 Callback callback);
  AnonPageLoader(const AnonPageLoader&) = delete;
  AnonPageLoader& operator=(const AnonPageLoader&) = delete;
  ~AnonPageLoader() override;

  void Start();

 private:
  // content::WebContentsObserver:
  void DidFinishNavigation(content::NavigationHandle* handle) override;
  void DOMContentLoaded(content::RenderFrameHost* frame) override;
  void PrimaryMainFrameRenderProcessGone(
      base::TerminationStatus status) override;

  void AppendToChain(const GURL& url);
  void OnExtracted(std::optional<rag_ingestion::PageSignals> signals);
  void OnTimeout();
  void Finish(rag_ingestion::AnonLoadOutcome outcome);
  void RunCallback();

  raw_ptr<Profile> profile_;
  const content::StoragePartitionConfig partition_;
  const GURL url_;
  Callback callback_;
  bool finished_ = false;

  rag_ingestion::AnonPage result_;
  std::unique_ptr<content::WebContents> contents_;
  std::unique_ptr<rag_ingestion::PageExtractor> extractor_;
  base::OneShotTimer timeout_;

  base::WeakPtrFactory<AnonPageLoader> weak_factory_{this};
};

#endif  // CHROME_BROWSER_RAG_INGESTION_RAG_INGESTION_ANON_LOADER_H_

// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/rag_ingestion/rag_ingestion_page_extraction.h"

#include <utility>

#include "base/functional/bind.h"
#include "base/task/sequenced_task_runner.h"
#include "chrome/common/chrome_isolated_world_ids.h"
#include "components/rag_ingestion/core/page_reading.h"
#include "content/public/browser/render_frame_host.h"

namespace rag_ingestion {

PageExtractor::PageExtractor(content::RenderFrameHost* frame,
                             Callback callback)
    : document_(frame->GetWeakDocumentPtr()), callback_(std::move(callback)) {}

PageExtractor::~PageExtractor() = default;

void PageExtractor::Start() {
  Probe();
}

content::RenderFrameHost* PageExtractor::GetFrame() const {
  content::RenderFrameHost* frame = document_.AsRenderFrameHostIfValid();
  if (!frame || !frame->IsRenderFrameLive()) {
    return nullptr;
  }
  return frame;
}

void PageExtractor::Probe() {
  content::RenderFrameHost* frame = GetFrame();
  if (!frame) {
    Finish(std::nullopt);
    return;
  }
  frame->ExecuteJavaScriptInIsolatedWorld(
      kProbeScript,
      base::BindOnce(&PageExtractor::OnProbed, weak_factory_.GetWeakPtr()),
      ISOLATED_WORLD_ID_CHROME_INTERNAL);
}

void PageExtractor::OnProbed(base::Value result) {
  if (tracker_.OnProbe(result)) {
    Extract();
    return;
  }
  timer_.Start(FROM_HERE, TextSettleTracker::kProbeInterval,
               base::BindOnce(&PageExtractor::Probe, base::Unretained(this)));
}

void PageExtractor::Extract() {
  content::RenderFrameHost* frame = GetFrame();
  if (!frame) {
    Finish(std::nullopt);
    return;
  }
  frame->ExecuteJavaScriptInIsolatedWorld(
      kExtractScript,
      base::BindOnce(&PageExtractor::OnExtracted, weak_factory_.GetWeakPtr()),
      ISOLATED_WORLD_ID_CHROME_INTERNAL);
}

void PageExtractor::OnExtracted(base::Value result) {
  if (!result.is_dict()) {
    Finish(std::nullopt);
    return;
  }
  Finish(ParsePageSignals(result));
}

void PageExtractor::Finish(std::optional<PageSignals> signals) {
  timer_.Stop();
  // Posted, so that the owner can delete this extractor from its callback;
  // through a weak pointer, so that deleting it first cancels the callback.
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(&PageExtractor::RunCallback,
                                weak_factory_.GetWeakPtr(), std::move(signals)));
}

void PageExtractor::RunCallback(std::optional<PageSignals> signals) {
  if (callback_) {
    std::move(callback_).Run(std::move(signals));
  }
}

}  // namespace rag_ingestion

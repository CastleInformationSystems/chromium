// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#import "ios/chrome/browser/jatter/rag_ingestion_page_extractor.h"

#import <utility>

#import "base/functional/bind.h"
#import "base/task/sequenced_task_runner.h"
#import "ios/chrome/browser/jatter/rag_ingestion_java_script_feature.h"
#import "ios/web/public/web_state.h"

namespace rag_ingestion {

WebStatePageExtractor::WebStatePageExtractor(web::WebState* web_state,
                                             Callback callback)
    : web_state_(web_state->GetWeakPtr()), callback_(std::move(callback)) {}

WebStatePageExtractor::~WebStatePageExtractor() = default;

void WebStatePageExtractor::Start() {
  deadline_.Start(FROM_HERE, kMaxDuration,
                  base::BindOnce(&WebStatePageExtractor::Finish,
                                 base::Unretained(this),
                                 std::optional<PageSignals>()));
  Probe();
}

void WebStatePageExtractor::Probe() {
  if (!web_state_) {
    Finish(std::nullopt);
    return;
  }
  // No main frame yet means the document isn't there yet.
  if (!RagIngestionJavaScriptFeature::GetInstance()->RunInMainFrame(
          web_state_.get(), kProbeScript,
          base::BindOnce(&WebStatePageExtractor::OnProbed,
                         weak_factory_.GetWeakPtr()))) {
    OnProbed(nullptr);
  }
}

void WebStatePageExtractor::OnProbed(const base::Value* result) {
  if (finished_) {
    return;
  }
  const base::Value none;
  if (tracker_.OnProbe(result ? *result : none)) {
    Extract();
    return;
  }
  timer_.Start(FROM_HERE, TextSettleTracker::kProbeInterval,
               base::BindOnce(&WebStatePageExtractor::Probe,
                              base::Unretained(this)));
}

void WebStatePageExtractor::Extract() {
  if (!web_state_ ||
      !RagIngestionJavaScriptFeature::GetInstance()->RunInMainFrame(
          web_state_.get(), kExtractScript,
          base::BindOnce(&WebStatePageExtractor::OnExtracted,
                         weak_factory_.GetWeakPtr()))) {
    Finish(std::nullopt);
  }
}

void WebStatePageExtractor::OnExtracted(const base::Value* result) {
  if (!result || !result->is_dict()) {
    Finish(std::nullopt);
    return;
  }
  Finish(ParsePageSignals(*result));
}

void WebStatePageExtractor::Finish(std::optional<PageSignals> signals) {
  if (finished_) {
    return;
  }
  finished_ = true;
  timer_.Stop();
  deadline_.Stop();
  // Posted, so that the owner can delete this extractor from its callback;
  // through a weak pointer, so that deleting it first cancels the callback.
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE,
      base::BindOnce(&WebStatePageExtractor::RunCallback,
                     weak_factory_.GetWeakPtr(), std::move(signals)));
}

void WebStatePageExtractor::RunCallback(std::optional<PageSignals> signals) {
  if (callback_) {
    std::move(callback_).Run(std::move(signals));
  }
}

}  // namespace rag_ingestion

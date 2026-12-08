// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#import "ios/chrome/browser/jatter/rag_ingestion_java_script_feature.h"

#import <utility>

#import "base/functional/bind.h"
#import "ios/web/public/js_messaging/web_frame.h"
#import "ios/web/public/js_messaging/web_frames_manager.h"
#import "ios/web/public/web_state.h"

// static
RagIngestionJavaScriptFeature* RagIngestionJavaScriptFeature::GetInstance() {
  static base::NoDestructor<RagIngestionJavaScriptFeature> instance;
  return instance.get();
}

// No script of its own: the scripts it runs come from
// components/rag_ingestion/core, shared with the other platforms.
RagIngestionJavaScriptFeature::RagIngestionJavaScriptFeature()
    : web::JavaScriptFeature(web::ContentWorld::kIsolatedWorld) {}

RagIngestionJavaScriptFeature::~RagIngestionJavaScriptFeature() = default;

bool RagIngestionJavaScriptFeature::RunInMainFrame(
    web::WebState* web_state,
    const std::u16string& script,
    base::OnceCallback<void(const base::Value*)> callback) {
  if (!web_state) {
    return false;
  }
  web::WebFrame* main_frame = GetWebFramesManager(web_state)->GetMainWebFrame();
  if (!main_frame) {
    return false;
  }
  return ExecuteJavaScript(
      main_frame, script,
      base::BindOnce(
          [](base::OnceCallback<void(const base::Value*)> callback,
             const base::Value* result, NSError* error) {
            std::move(callback).Run(error ? nullptr : result);
          },
          std::move(callback)));
}

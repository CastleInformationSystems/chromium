// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef IOS_CHROME_BROWSER_JATTER_RAG_INGESTION_JAVA_SCRIPT_FEATURE_H_
#define IOS_CHROME_BROWSER_JATTER_RAG_INGESTION_JAVA_SCRIPT_FEATURE_H_

#include <string>

#include "base/functional/callback.h"
#include "base/no_destructor.h"
#include "base/values.h"
#include "ios/web/public/js_messaging/java_script_feature.h"

namespace web {
class WebState;
}  // namespace web

// Runs the page-reading scripts of components/rag_ingestion/core in a tab's
// main frame, in Chrome's isolated world, where the page can neither see nor
// tamper with them.
class RagIngestionJavaScriptFeature : public web::JavaScriptFeature {
 public:
  static RagIngestionJavaScriptFeature* GetInstance();

  // Runs `script` in the main frame of `web_state`. Returns false, without
  // running `callback`, when there is no main frame yet. `callback` gets null
  // if the script fails.
  bool RunInMainFrame(web::WebState* web_state,
                      const std::u16string& script,
                      base::OnceCallback<void(const base::Value*)> callback);

 private:
  friend class base::NoDestructor<RagIngestionJavaScriptFeature>;
  RagIngestionJavaScriptFeature();
  ~RagIngestionJavaScriptFeature() override;
};

#endif  // IOS_CHROME_BROWSER_JATTER_RAG_INGESTION_JAVA_SCRIPT_FEATURE_H_

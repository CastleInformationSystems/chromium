// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// JATTER: Jatter builds don't create PageEmbeddingsService, whose observation
// of page content extraction would make every page be extracted after it
// loads (M159, docs/jatter/m159-testing-config-review.md 11.1b).

#include "base/test/scoped_feature_list.h"
#include "chrome/browser/page_content_annotations/page_content_extraction_service_factory.h"
#include "chrome/browser/page_content_annotations/page_embeddings_service_factory.h"
#include "chrome/browser/passage_embeddings/passage_embedder_model_observer_factory.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "components/passage_embeddings/core/passage_embeddings_features.h"
#include "content/public/test/browser_test.h"

namespace page_content_annotations {
namespace {

class JatterPageEmbeddingsBrowserTest : public InProcessBrowserTest {
 public:
  JatterPageEmbeddingsBrowserTest() {
    // The passage embedder, which upstream's factory requires.
    feature_list_.InitAndEnableFeature(passage_embeddings::kPassageEmbedder);
  }

 private:
  base::test::ScopedFeatureList feature_list_;
};

IN_PROC_BROWSER_TEST_F(JatterPageEmbeddingsBrowserTest,
                       NoPageEmbeddingsService) {
  Profile* profile = browser()->GetProfile();
  // Upstream would create the service here: both services it needs exist.
  ASSERT_TRUE(
      passage_embeddings::PassageEmbedderModelObserverFactory::GetForProfile(
          profile));
  ASSERT_TRUE(PageContentExtractionServiceFactory::GetForProfile(profile));
  EXPECT_FALSE(PageEmbeddingsServiceFactory::GetForProfile(profile));
}

}  // namespace
}  // namespace page_content_annotations

// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// The Ask Jatter row in the iOS omnibox popup. Fork-owned.

#import <UIKit/UIKit.h>

#import "base/memory/scoped_refptr.h"
#import "base/test/scoped_feature_list.h"
#import "components/jatter/core/jatter_features.h"
#import "components/omnibox/browser/autocomplete_match.h"
#import "components/omnibox/browser/autocomplete_match_type.h"
#import "components/omnibox/browser/autocomplete_provider.h"
#import "components/omnibox/browser/fake_autocomplete_provider.h"
#import "ios/chrome/browser/omnibox/model/suggestions/autocomplete_match_formatter.h"
#import "ios/chrome/browser/omnibox/model/suggestions/omnibox_icon.h"
#import "ios/chrome/browser/shared/public/features/features.h"
#import "testing/gtest/include/gtest/gtest.h"
#import "testing/gtest_mac.h"
#import "testing/platform_test.h"
#import "ui/base/device_form_factor.h"
#import "url/gurl.h"

namespace {

// A row for another engine, built like the Ask Jatter row.
AutocompleteMatch OtherEngineMatch(AutocompleteProvider* provider) {
  AutocompleteMatch match(provider, 1000, /*deletable=*/false,
                          AutocompleteMatchType::SEARCH_OTHER_ENGINE);
  match.contents = u"why is the sky blue";
  match.contents_class = {{0, ACMatchClassification::NONE}};
  match.description = u"Ask Jatter";
  match.description_class = {{0, ACMatchClassification::DIM}};
  match.keyword = u"@jatter";
  match.fill_into_edit = match.contents;
  match.destination_url =
      GURL("https://jatter.test/prompt?q=why+is+the+sky+blue");
  return match;
}

class JatterOmniboxSuggestionTest : public PlatformTest {
 protected:
  scoped_refptr<FakeAutocompleteProvider> jatter_provider_ =
      base::MakeRefCounted<FakeAutocompleteProvider>(
          AutocompleteProvider::TYPE_JATTER);
  scoped_refptr<FakeAutocompleteProvider> keyword_provider_ =
      base::MakeRefCounted<FakeAutocompleteProvider>(
          AutocompleteProvider::TYPE_KEYWORD);
};

TEST_F(JatterOmniboxSuggestionTest, AskJatterRow) {
  AutocompleteMatchFormatter* formatter = [[AutocompleteMatchFormatter alloc]
      initWithMatch:OtherEngineMatch(jatter_provider_.get())];

  // Title: the typed text. Subtitle: "Ask Jatter", which iOS hides for other
  // search rows. VoiceOver reads them as the row's label and value.
  EXPECT_NSEQ(formatter.text.string, @"why is the sky blue");
  EXPECT_NSEQ(formatter.detailText.string, @"Ask Jatter");
  // No "append to omnibox" arrow: the row already is the typed text.
  EXPECT_FALSE(formatter.isAppendable);

  // The Jatter image in its own colours, not a tinted symbol, both in the row
  // and as the omnibox's leading icon.
  UIImage* row_icon = formatter.icon.iconImage;
  ASSERT_TRUE(row_icon);
  EXPECT_FALSE(row_icon.isSymbolImage);
  EXPECT_EQ(row_icon.renderingMode, UIImageRenderingModeAlwaysOriginal);
  EXPECT_FALSE(formatter.icon.backgroundImageTintColor);

  UIImage* omnibox_icon = formatter.matchTypeIcon;
  ASSERT_TRUE(omnibox_icon);
  EXPECT_FALSE(omnibox_icon.isSymbolImage);
  EXPECT_EQ(omnibox_icon.renderingMode, UIImageRenderingModeAlwaysOriginal);
}

TEST_F(JatterOmniboxSuggestionTest, OtherEnginesKeepTheirRow) {
  AutocompleteMatch match = OtherEngineMatch(keyword_provider_.get());
  match.description = u"Search Example";
  AutocompleteMatchFormatter* formatter =
      [[AutocompleteMatchFormatter alloc] initWithMatch:match];

  EXPECT_NSEQ(formatter.text.string, @"why is the sky blue");
  EXPECT_FALSE(formatter.detailText);
  EXPECT_TRUE(formatter.icon.iconImage.isSymbolImage);
  EXPECT_TRUE(formatter.matchTypeIcon.isSymbolImage);
}

TEST_F(JatterOmniboxSuggestionTest, AskJatterTurnsOffTheComposebox) {
  if (ui::GetDeviceFormFactor() != ui::DEVICE_FORM_FACTOR_PHONE) {
    GTEST_SKIP() << "The composebox has its own iPad flag.";
  }
  {
    base::test::ScopedFeatureList features;
    features.InitWithFeatures({kComposeboxIOS}, {jatter::kJatterOmniboxAskRow});
    EXPECT_TRUE(IsComposeboxIOSEnabled());
  }
  {
    base::test::ScopedFeatureList features;
    features.InitWithFeatures({kComposeboxIOS, jatter::kJatterOmniboxAskRow},
                              {});
    EXPECT_FALSE(IsComposeboxIOSEnabled());
  }
}

}  // namespace

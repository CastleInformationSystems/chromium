// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// The Ask Jatter row in the iOS omnibox popup, and AI Mode turned off for it.
// Fork-owned.

#import <UIKit/UIKit.h>

#import <memory>

#import "base/memory/scoped_refptr.h"
#import "base/test/scoped_feature_list.h"
#import "components/jatter/core/jatter_features.h"
#import "components/omnibox/browser/aim_eligibility_service.h"
#import "components/omnibox/browser/aim_eligibility_service_features.h"
#import "components/omnibox/browser/autocomplete_match.h"
#import "components/omnibox/browser/autocomplete_match_type.h"
#import "components/omnibox/browser/autocomplete_provider.h"
#import "components/omnibox/browser/fake_autocomplete_provider.h"
#import "components/search_engines/template_url_service.h"
#import "ios/chrome/browser/aim/model/ios_chrome_aim_eligibility_service_factory.h"
#import "ios/chrome/browser/omnibox/model/suggestions/autocomplete_match_formatter.h"
#import "ios/chrome/browser/omnibox/model/suggestions/omnibox_icon.h"
#import "ios/chrome/browser/search_engines/model/template_url_service_factory.h"
#import "ios/chrome/browser/shared/model/profile/test/test_profile_ios.h"
#import "ios/web/public/test/web_task_environment.h"
#import "testing/gtest/include/gtest/gtest.h"
#import "testing/gtest_mac.h"
#import "testing/platform_test.h"
#import "url/gurl.h"

namespace {

// A row for another engine, built like the Ask Jatter row.
AutocompleteMatch OtherEngineMatch(AutocompleteProvider* provider) {
  AutocompleteMatch match(provider, 1000, /*deletable=*/false,
                          omnibox::AutocompleteMatchType::kSearchOtherEngine);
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
          AutocompleteProvider::Type::kJatter);
  scoped_refptr<FakeAutocompleteProvider> keyword_provider_ =
      base::MakeRefCounted<FakeAutocompleteProvider>(
          AutocompleteProvider::Type::kKeyword);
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

// 159 has no classic omnibox on iOS: typing always happens in the composebox.
// Ask Jatter hides AI Mode there, and everywhere else, by making the profile's
// AI Mode eligibility service say no, so the composebox stays in regular
// search, where the Ask Jatter row shows.
class JatterAimEligibilityTest : public PlatformTest {
 protected:
  // Whether AI Mode would be offered with only local conditions checked
  // (feature, policy, Google as the search engine).
  bool IsAimLocallyEligible() {
    TestProfileIOS::Builder builder;
    builder.AddTestingFactory(
        ios::TemplateURLServiceFactory::GetInstance(),
        ios::TemplateURLServiceFactory::GetDefaultFactory());
    builder.AddTestingFactory(
        IOSChromeAimEligibilityServiceFactory::GetInstance(),
        IOSChromeAimEligibilityServiceFactory::GetDefaultFactory());
    std::unique_ptr<TestProfileIOS> profile = std::move(builder).Build();
    ios::TemplateURLServiceFactory::GetForProfile(profile.get())->Load();

    AimEligibilityService* service =
        IOSChromeAimEligibilityServiceFactory::GetForProfile(profile.get());
    EXPECT_TRUE(service);
    return service && service->IsAimLocallyEligible();
  }

  web::WebTaskEnvironment task_environment_;
  base::test::ScopedFeatureList features_;
};

TEST_F(JatterAimEligibilityTest, AimEligibleWithoutAskJatter) {
  features_.InitWithFeatures({omnibox::kAimEnabled},
                             {jatter::kJatterOmniboxAskRow});
  EXPECT_TRUE(IsAimLocallyEligible());
}

TEST_F(JatterAimEligibilityTest, AskJatterTurnsOffAiMode) {
  features_.InitWithFeatures(
      {omnibox::kAimEnabled, jatter::kJatterOmniboxAskRow}, {});
  EXPECT_FALSE(IsAimLocallyEligible());
}

}  // namespace

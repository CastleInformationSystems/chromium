// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// JATTER(omnibox-ask): Ask Jatter in iOS's composebox. Fork-owned.
//
// 159 has no classic omnibox on iOS, so typing always happens in the
// composebox. While Ask Jatter is on, the profile's AI Mode eligibility
// service says no: the composebox stays in regular search, where the Ask
// Jatter row shows, and AI Mode's entry points are gone.

#import <XCTest/XCTest.h>

#import "base/strings/sys_string_conversions.h"
#import "base/test/ios/wait_util.h"
#import "components/jatter/core/jatter_features.h"
#import "components/jatter/core/jatter_prompt_url.h"
#import "components/omnibox/browser/aim_eligibility_service_features.h"
#import "ios/chrome/browser/composebox/shared/ui/composebox_ui_constants.h"
#import "ios/chrome/test/earl_grey/chrome_earl_grey.h"
#import "ios/chrome/test/earl_grey/chrome_earl_grey_ui.h"
#import "ios/chrome/test/earl_grey/chrome_matchers.h"
#import "ios/chrome/test/earl_grey/chrome_test_case.h"
#import "ios/testing/earl_grey/app_launch_manager.h"
#import "ios/testing/earl_grey/earl_grey_test.h"
#import "net/test/embedded_test_server/embedded_test_server.h"
#import "url/gurl.h"

namespace {

// A question: the Ask Jatter row shows for it, and in the default "Auto"
// choice for Enter it is the default match.
NSString* const kQuestion = @"why is the sky blue";

// The Ask Jatter row: its subtitle reads "Ask Jatter".
id<GREYMatcher> AskJatterRow() {
  return chrome_test_util::OmniboxPopupRowWithString(@"Ask Jatter");
}

}  // namespace

@interface AskJatterTestCase : ChromeTestCase
@end

@implementation AskJatterTestCase

- (AppLaunchConfiguration)appConfigurationForTestCase {
  AppLaunchConfiguration config = [super appConfigurationForTestCase];
  config.features_enabled.push_back(jatter::kJatterOmniboxAskRow);
  // As in the composebox's own tests: AI Mode is eligible on local conditions
  // alone, so only Ask Jatter can turn it off here.
  config.features_disabled.push_back(omnibox::kAimServerEligibilityEnabled);
  return config;
}

- (void)setUp {
  [super setUp];
  GREYAssertTrue(self.testServer->Start(), @"Test server failed to start.");
  [ChromeEarlGrey loadURL:self.testServer->GetURL("/echo")];
}

// Typing a question in the composebox shows the Ask Jatter row.
- (void)testAskJatterRowShowsInComposebox {
  [ChromeEarlGreyUI focusOmniboxAndReplaceText:kQuestion];
  [ChromeEarlGrey
      waitForUIElementToAppearWithMatcher:grey_accessibilityID(
                                              kComposeboxAccessibilityIdentifier)];
  [ChromeEarlGrey waitForUIElementToAppearWithMatcher:AskJatterRow()];
}

// The composebox offers none of AI Mode's entry points: no "+" menu (AI
// Mode, its tools, tabs and files) and no AI Mode chip.
- (void)testComposeboxHasNoAiMode {
  [ChromeEarlGreyUI focusOmnibox];
  [ChromeEarlGrey
      waitForUIElementToAppearWithMatcher:grey_accessibilityID(
                                              kComposeboxAccessibilityIdentifier)];
  [[EarlGrey
      selectElementWithMatcher:
          grey_accessibilityID(kComposeboxPlusButtonAccessibilityIdentifier)]
      assertWithMatcher:grey_notVisible()];
  [[EarlGrey
      selectElementWithMatcher:grey_accessibilityID(
                                   kComposeboxAIMButtonAccessibilityIdentifier)]
      assertWithMatcher:grey_notVisible()];

  // Still none once there is text.
  [ChromeEarlGreyUI replaceTextInOmnibox:kQuestion];
  [ChromeEarlGrey waitForUIElementToAppearWithMatcher:AskJatterRow()];
  [[EarlGrey
      selectElementWithMatcher:
          grey_accessibilityID(kComposeboxPlusButtonAccessibilityIdentifier)]
      assertWithMatcher:grey_notVisible()];
  [[EarlGrey
      selectElementWithMatcher:grey_accessibilityID(
                                   kComposeboxAIMButtonAccessibilityIdentifier)]
      assertWithMatcher:grey_notVisible()];
}

// Return on a question asks Jatter: the tab goes to Jatter's prompt URL.
- (void)testReturnOnAQuestionAsksJatter {
  [ChromeEarlGreyUI focusOmniboxAndReplaceText:kQuestion];
  [ChromeEarlGrey waitForUIElementToAppearWithMatcher:AskJatterRow()];
  [ChromeEarlGrey simulatePhysicalKeyboardEvent:@"\n" flags:0];

  GURL expected = jatter::BuildPromptUrl(u"why is the sky blue");
  __block GURL visible;
  BOOL asked = base::test::ios::WaitUntilConditionOrTimeout(
      base::test::ios::kWaitForPageLoadTimeout, ^{
        visible = [ChromeEarlGrey webStateVisibleURL];
        return visible == expected;
      });
  GREYAssertTrue(asked, @"Expected %s, got %s", expected.spec().c_str(),
                 visible.spec().c_str());
}

@end

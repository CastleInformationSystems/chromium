// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#import "ios/chrome/browser/first_run/coordinator/first_run_screen_provider.h"

#import "base/notreached.h"
#import "ios/chrome/app/tests_hook.h"
#import "ios/chrome/browser/first_run/public/features.h"
#import "ios/chrome/browser/screen/ui_bundled/screen_provider+protected.h"
#import "ios/chrome/browser/screen/ui_bundled/screen_type.h"
#import "ios/chrome/browser/search_engine_choice/model/search_engine_choice_util.h"
#import "ios/chrome/browser/search_engine_choice/ui/search_engine_choice_ui_util.h"
#import "ios/chrome/browser/search_engines/model/template_url_service_factory.h"
#import "ios/chrome/browser/shared/public/features/features.h"
#import "ios/chrome/browser/signin/model/chrome_account_manager_service.h"
#import "ios/chrome/browser/signin/model/chrome_account_manager_service_factory.h"
#import "ios/public/provider/chrome/browser/signin/choice_api.h"

namespace {

// Helper function to add the Best Features, Default Browser Promo, and Address
// Bar screens when kUpdatedFirstRunSequence is disabled.
// void AddDBPromoAndBestFeaturesScreens(NSMutableArray* screens) {
//   using enum first_run::BestFeaturesScreenVariationType;
//   first_run::BestFeaturesScreenVariationType bestFeaturesType =
//       first_run::GetBestFeaturesScreenVariationType();
//   switch (bestFeaturesType) {
//     case kGeneralScreenAfterDBPromo:
//     case kGeneralScreenWithPasswordItemAfterDBPromo:
//     case kShoppingUsersWithFallbackAfterDBPromo:
//     case kSignedInUsersOnlyAfterDBPromo:
//       [screens addObject:@(kDefaultBrowserPromo)];
//       [screens addObject:@(kBestFeatures)];
//       break;
//     case kGeneralScreenBeforeDBPromo:
//       [screens addObject:@(kBestFeatures)];
//       [screens addObject:@(kDefaultBrowserPromo)];
//       break;
//     case kAddressBarPromoInsteadOfBestFeaturesScreen:
//       // TODO(crbug.com/402429544): Add address bar promo screen.
//       [screens addObject:@(kDefaultBrowserPromo)];
//       break;
//     case kDisabled:
//     case kBestOfApp:
//       [screens addObject:@(kDefaultBrowserPromo)];
//       break;
//   }
// }

NSArray* FirstRunScreenSequenceForProfile(ProfileIOS* profile) {
  NSMutableArray* screens = [NSMutableArray array];

  // 1. Jatter Welcome (Native Promo)
  [screens addObject:@(kJatterWelcomeStep)];
  
  // 2. Jatter Sign Up / Sign In (Web Auth Container)
  [screens addObject:@(kJatterSusiStep)];
  
  // 3. Jatter Personalization Consent (Native Promo)
  [screens addObject:@(kJatterLearnStep)];
  
  // 4. Jatter Plus Upgrade (Native Promo)
  [screens addObject:@(kJatterPlusStep)];

  // Signal the end of the FRE
  [screens addObject:@(kStepsCompleted)];
  
  return screens;
}

}  // namespace

@implementation FirstRunScreenProvider

- (instancetype)initForProfile:(ProfileIOS*)profile {
  return [super initWithScreens:FirstRunScreenSequenceForProfile(profile)];
}

@end

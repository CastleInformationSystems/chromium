#import "ios/chrome/browser/jatter/first_run/jatter_learn_coordinator.h"

#include "components/prefs/pref_service.h"
#import "ios/chrome/browser/first_run/public/first_run_screen_delegate.h"
#import "ios/chrome/browser/jatter/first_run/jatter_learn_view_controller.h"
#import "ios/chrome/browser/shared/model/browser/browser.h"
#import "ios/chrome/browser/shared/model/prefs/pref_names.h"
#import "ios/chrome/browser/shared/model/profile/profile_ios.h"
#import "ios/chrome/common/ui/promo_style/promo_style_view_controller_delegate.h"

@implementation JatterLearnCoordinator {
  JatterLearnViewController* _viewController;
  __weak id<FirstRunScreenDelegate> _delegate;
}
@synthesize baseNavigationController = _baseNavigationController;

- (instancetype)initWithBaseNavigationController:
                    (UINavigationController*)navigationController
                                         browser:(Browser*)browser
                                        delegate:
                                            (id<FirstRunScreenDelegate>)delegate {
  if ((self = [super initWithBaseViewController:navigationController
                                        browser:browser])) {
    _baseNavigationController = navigationController;
    _delegate = delegate;
  }
  return self;
}

- (void)start {
  [super start];

  _viewController = [[JatterLearnViewController alloc] init];
  _viewController.delegate = self;
  // Disable swiping down to dismiss (force explicit choice)
  _viewController.modalInPresentation = YES;

  BOOL animated = _baseNavigationController.topViewController != nil;
  [_baseNavigationController setViewControllers:@[ _viewController ]
                                       animated:animated];
}

- (void)stop {
  _viewController.delegate = nil;
  _viewController = nil;
  _delegate = nil;
  [super stop];
}

#pragma mark - PromoStyleViewControllerDelegate

- (void)didTapPrimaryActionButton {
  // Matches Android: JatterFreJni.setAlwaysAllowPersonalization(profile, true);
  self.browser->GetProfile()->GetPrefs()->SetBoolean(
      prefs::kJatterAlwaysAllowPersonalization, true);

  [self finishPresenting];
}

- (void)didTapSecondaryActionButton {
  // Matches Android: JatterFreJni.setAlwaysAllowPersonalization(profile, false);
  self.browser->GetProfile()->GetPrefs()->SetBoolean(
      prefs::kJatterAlwaysAllowPersonalization, false);

  [self finishPresenting];
}

#pragma mark - Private

- (void)finishPresenting {
  // The delegate stops this coordinator at once (which clears `_delegate`).
  [_delegate firstRunScreenCoordinatorWantsToBeStopped:self];
}

@end

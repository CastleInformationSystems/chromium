#import "ios/chrome/browser/jatter/first_run/jatter_welcome_coordinator.h"

#import <UIKit/UIKit.h>

#import "ios/chrome/browser/default_browser/model/utils.h"
#import "ios/chrome/browser/first_run/public/first_run_screen_delegate.h"
#import "ios/chrome/browser/jatter/first_run/jatter_welcome_view_controller.h"
#import "ios/chrome/common/ui/promo_style/promo_style_view_controller_delegate.h"

@interface JatterWelcomeCoordinator () <PromoStyleViewControllerDelegate>
@end

@implementation JatterWelcomeCoordinator {
  JatterWelcomeViewController* _viewController;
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

  _viewController = [[JatterWelcomeViewController alloc] init];
  _viewController.delegate = self;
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
  OpenIOSDefaultBrowserSettingsPage(
      /*force_default_apps_if_available=*/false,
      /*ui_application_to_use=*/nil,
      /*pip_handler=*/nil);
  
  [self finishPresenting];
}

- (void)didTapSecondaryActionButton {
  [self finishPresenting];
}

#pragma mark - Private

- (void)finishPresenting {
  // The delegate stops this coordinator at once (which clears `_delegate`).
  [_delegate firstRunScreenCoordinatorWantsToBeStopped:self];
}

@end
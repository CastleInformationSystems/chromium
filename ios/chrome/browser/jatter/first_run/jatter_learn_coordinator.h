#ifndef IOS_CHROME_BROWSER_JATTER_FIRST_RUN_JATTER_LEARN_COORDINATOR_H_
#define IOS_CHROME_BROWSER_JATTER_FIRST_RUN_JATTER_LEARN_COORDINATOR_H_

#import "ios/chrome/browser/shared/coordinator/chrome_coordinator/chrome_coordinator.h"
#import "ios/chrome/common/ui/promo_style/promo_style_view_controller_delegate.h"

@protocol FirstRunScreenDelegate;

// Coordinator for the Jatter personalization consent screen.
@interface JatterLearnCoordinator
    : ChromeCoordinator <PromoStyleViewControllerDelegate>

- (instancetype)initWithBaseNavigationController:
                    (UINavigationController*)navigationController
                                         browser:(Browser*)browser
                                        delegate:
                                            (id<FirstRunScreenDelegate>)delegate
    NS_DESIGNATED_INITIALIZER;

- (instancetype)initWithBaseViewController:(UIViewController*)viewController
                                   browser:(Browser*)browser NS_UNAVAILABLE;

@end

#endif  // IOS_CHROME_BROWSER_JATTER_FIRST_RUN_JATTER_LEARN_COORDINATOR_H_
#ifndef IOS_CHROME_BROWSER_JATTER_FIRST_RUN_JATTER_SUSI_VIEW_CONTROLLER_H_
#define IOS_CHROME_BROWSER_JATTER_FIRST_RUN_JATTER_SUSI_VIEW_CONTROLLER_H_

#import "ios/chrome/common/ui/promo_style/promo_style_view_controller.h"

@interface JatterSusiViewController : PromoStyleViewController
// Expose a method to host the Chromium WebState view
- (void)showWebAuthContainer:(UIView*)webView;
@end

#endif  // IOS_CHROME_BROWSER_JATTER_FIRST_RUN_JATTER_SUSI_VIEW_CONTROLLER_H_
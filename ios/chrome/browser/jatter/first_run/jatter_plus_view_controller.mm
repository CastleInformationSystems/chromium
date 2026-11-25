#import "ios/chrome/browser/jatter/first_run/jatter_plus_view_controller.h"

#import "ios/chrome/common/ui/button_stack/button_stack_configuration.h"

@implementation JatterPlusViewController

- (void)viewDidLoad {
  self.titleText = @"Upgrade to Jatter Plus";
  self.subtitleText = @"Unlock advanced AI models, unlimited requests, and prioritized background sync.";
  self.bannerName = @"jatter_mascot_plus";
  self.shouldBannerFillTopSpace = NO;

  self.configuration.primaryActionString = @"Explore Jatter Plus";
  self.configuration.secondaryActionString = @"No thanks";

  [super viewDidLoad];

  self.contentInsetAdjustmentBehavior =
      UIScrollViewContentInsetAdjustmentAlways;
  self.additionalSafeAreaInsets = UIEdgeInsetsMake(40.0, 0.0, 0.0, 0.0);

  UIColor* jatterPurple = [UIColor colorWithRed:0x64 / 255.0
                                          green:0x4C / 255.0
                                           blue:0xAC / 255.0
                                          alpha:1.0];
  // Primary button background tinting
  UIButtonConfigurationUpdateHandler existingPrimaryHandler =
      self.primaryActionButton.configurationUpdateHandler;
  self.primaryActionButton.configurationUpdateHandler = ^(UIButton* button) {
    if (existingPrimaryHandler) {
      existingPrimaryHandler(button);
    }
    UIButtonConfiguration* config = button.configuration;
    UIColor* bgColor =
        button.isHighlighted ? [jatterPurple colorWithAlphaComponent:0.85]
                             : jatterPurple;
    config.baseBackgroundColor = bgColor;
    config.background.backgroundColor = bgColor;
    config.baseForegroundColor = UIColor.whiteColor;
    button.configuration = config;
  };
  [self.primaryActionButton setNeedsUpdateConfiguration];

  // Secondary button text tinting
  UIConfigurationTextAttributesTransformer baseSecondaryTransformer =
      self.secondaryActionButton.configuration.titleTextAttributesTransformer;
  UIButtonConfigurationUpdateHandler existingSecondaryHandler =
      self.secondaryActionButton.configurationUpdateHandler;
  self.secondaryActionButton.configurationUpdateHandler = ^(UIButton* button) {
    if (existingSecondaryHandler) {
      existingSecondaryHandler(button);
    }
    UIButtonConfiguration* config = button.configuration;
    UIColor* fgColor =
        button.isHighlighted ? [jatterPurple colorWithAlphaComponent:0.65]
                             : jatterPurple;
    config.baseForegroundColor = fgColor;
    button.tintColor = fgColor;
    config.titleTextAttributesTransformer =
        ^NSDictionary<NSAttributedStringKey, id>*(
            NSDictionary<NSAttributedStringKey, id>* incoming) {
      NSMutableDictionary<NSAttributedStringKey, id>* attrs =
          baseSecondaryTransformer
              ? [baseSecondaryTransformer(incoming) mutableCopy]
              : [incoming mutableCopy];
      attrs[NSForegroundColorAttributeName] = fgColor;
      return attrs;
    };
    button.configuration = config;
  };
  [self.secondaryActionButton setNeedsUpdateConfiguration];

  /// 1. Prevent the standard white background from obscuring your PNG
  self.view.backgroundColor = [UIColor clearColor];
  // 2. Inject your custom background
  UIImageView* backgroundView = [[UIImageView alloc] initWithImage:[UIImage imageNamed:@"jatter_fre_background"]];
  backgroundView.frame = self.view.bounds;
  backgroundView.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
  backgroundView.contentMode = UIViewContentModeScaleAspectFill;
  [self.view insertSubview:backgroundView atIndex:0];
}

@end
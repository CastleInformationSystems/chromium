#import "ios/chrome/browser/jatter/first_run/jatter_learn_view_controller.h"

#import "ios/chrome/common/ui/button_stack/button_stack_configuration.h"

@implementation JatterLearnViewController

- (void)viewDidLoad {
  // Use the exact copy from your Android jatter_learn_fragment.xml
  self.titleText = @"Personalized Assistance";
  self.subtitleText = @"Jatter can automatically learn from the sites you sign into to provide context-aware AI assistance. You can change this later in Settings.";
  
  // This must match an image set you add to ios/chrome/app/resources/Images.xcassets
  self.bannerName = @"jatter_mascot"; 
  self.shouldBannerFillTopSpace = NO;

  self.configuration.primaryActionString = @"Always allow";
  self.configuration.secondaryActionString = @"Ask for each site";

  // Let the Chromium superclass construct the layout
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
#import "ios/chrome/browser/jatter/settings/jatter_ai_settings_table_view_controller.h"

#import "base/memory/raw_ptr.h"
#import "ios/chrome/browser/shared/model/prefs/pref_names.h"
#import "ios/chrome/browser/shared/model/profile/profile_ios.h"
#import "ios/chrome/browser/shared/ui/table_view/cells/table_view_switch_item.h"
#import "ios/chrome/browser/shared/ui/table_view/table_view_utils.h"
#include "components/prefs/pref_service.h"

typedef NS_ENUM(NSInteger, SectionIdentifier) {
  SectionIdentifierPersonalization = kSectionIdentifierEnumZero,
};

typedef NS_ENUM(NSInteger, ItemType) {
  ItemTypePersonalizationToggle = kItemTypeEnumZero,
};

@implementation JatterAiSettingsTableViewController {
  raw_ptr<ProfileIOS> _profile;
  TableViewSwitchItem* _personalizationItem;
}

- (instancetype)initWithProfile:(ProfileIOS*)profile {
  self = [super initWithStyle:ChromeTableViewStyle()];
  if (self) {
    _profile = profile;
    self.title = @"Jatter AI";
  }
  return self;
}

- (void)viewDidLoad {
  [super viewDidLoad];
  [self loadModel];
}

- (void)loadModel {
  [super loadModel];

  TableViewModel* model = self.tableViewModel;
  [model addSectionWithIdentifier:SectionIdentifierPersonalization];

  _personalizationItem =
      [[TableViewSwitchItem alloc] initWithType:ItemTypePersonalizationToggle];
  _personalizationItem.text = @"Automatically learn sites you sign into";
  _personalizationItem.detailText = @"Jatter can automatically learn from the sites you sign into as you browse to provide personalized assistance. If this option is disabled, Jatter will ask for permission for each site.";
  
  // Initialize toggle state directly from C++ Preferences
  _personalizationItem.on = _profile->GetPrefs()->GetBoolean(
      prefs::kJatterAlwaysAllowPersonalization);
  
  _personalizationItem.target = self;
  _personalizationItem.selector = @selector(personalizationSwitchChanged:);
  
  [model addItem:_personalizationItem
      toSectionWithIdentifier:SectionIdentifierPersonalization];
}

#pragma mark - Actions

- (void)personalizationSwitchChanged:(UISwitch*)switchView {
  // Sync the UI toggle state instantly back to the C++ Preferences
  _profile->GetPrefs()->SetBoolean(prefs::kJatterAlwaysAllowPersonalization, switchView.isOn);
  _personalizationItem.on = switchView.isOn;
}

@end
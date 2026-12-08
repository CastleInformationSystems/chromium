#import "ios/chrome/browser/jatter/settings/jatter_ai_settings_table_view_controller.h"

#import "base/memory/raw_ptr.h"
#import "components/jatter/core/jatter_features.h"
#import "components/jatter/core/jatter_pref_names.h"
#import "components/jatter/core/jatter_prefs.h"
#import "components/strings/grit/components_strings.h"
#import "ios/chrome/browser/shared/model/prefs/pref_names.h"
#import "ios/chrome/browser/shared/model/profile/profile_ios.h"
#import "ios/chrome/browser/shared/ui/table_view/cells/table_view_detail_text_item.h"
#import "ios/chrome/browser/shared/ui/table_view/cells/table_view_switch_item.h"
#import "ios/chrome/browser/shared/ui/table_view/cells/table_view_text_header_footer_item.h"
#import "ios/chrome/browser/shared/ui/table_view/table_view_utils.h"
#import "ui/base/l10n/l10n_util.h"
#include "components/prefs/pref_service.h"

typedef NS_ENUM(NSInteger, SectionIdentifier) {
  SectionIdentifierPersonalization = kSectionIdentifierEnumZero,
  // "Pressing Enter in the address bar", while Ask Jatter is in the omnibox.
  SectionIdentifierOmniboxEnterDefault,
};

typedef NS_ENUM(NSInteger, ItemType) {
  ItemTypePersonalizationToggle = kItemTypeEnumZero,
  ItemTypeOmniboxEnterDefaultHeader,
  ItemTypeOmniboxEnterDefaultAuto,
  ItemTypeOmniboxEnterDefaultSearch,
  ItemTypeOmniboxEnterDefaultJatter,
};

namespace {

ItemType ItemTypeForEnterDefault(jatter::OmniboxEnterDefault value) {
  switch (value) {
    case jatter::OmniboxEnterDefault::kAuto:
      return ItemTypeOmniboxEnterDefaultAuto;
    case jatter::OmniboxEnterDefault::kSearch:
      return ItemTypeOmniboxEnterDefaultSearch;
    case jatter::OmniboxEnterDefault::kJatter:
      return ItemTypeOmniboxEnterDefaultJatter;
  }
}

jatter::OmniboxEnterDefault EnterDefaultForItemType(NSInteger type) {
  switch (type) {
    case ItemTypeOmniboxEnterDefaultSearch:
      return jatter::OmniboxEnterDefault::kSearch;
    case ItemTypeOmniboxEnterDefaultJatter:
      return jatter::OmniboxEnterDefault::kJatter;
    default:
      return jatter::OmniboxEnterDefault::kAuto;
  }
}

}  // namespace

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

  if (jatter::IsOmniboxAskRowEnabled()) {
    [self addOmniboxEnterDefaultSection];
  }
}

#pragma mark - Pressing Enter in the address bar

- (void)addOmniboxEnterDefaultSection {
  TableViewModel* model = self.tableViewModel;
  [model addSectionWithIdentifier:SectionIdentifierOmniboxEnterDefault];

  TableViewTextHeaderFooterItem* header = [[TableViewTextHeaderFooterItem alloc]
      initWithType:ItemTypeOmniboxEnterDefaultHeader];
  header.text = l10n_util::GetNSString(IDS_JATTER_OMNIBOX_ENTER_DEFAULT_TITLE);
  header.subtitle =
      l10n_util::GetNSString(IDS_JATTER_OMNIBOX_ENTER_DEFAULT_DESCRIPTION);
  [model setHeader:header
      forSectionWithIdentifier:SectionIdentifierOmniboxEnterDefault];

  const struct {
    ItemType type;
    int text_id;
    int detail_text_id;
  } kOptions[] = {
      {ItemTypeOmniboxEnterDefaultAuto, IDS_JATTER_OMNIBOX_ENTER_DEFAULT_AUTO,
       IDS_JATTER_OMNIBOX_ENTER_DEFAULT_AUTO_DESCRIPTION},
      {ItemTypeOmniboxEnterDefaultSearch,
       IDS_JATTER_OMNIBOX_ENTER_DEFAULT_SEARCH,
       IDS_JATTER_OMNIBOX_ENTER_DEFAULT_SEARCH_DESCRIPTION},
      {ItemTypeOmniboxEnterDefaultJatter,
       IDS_JATTER_OMNIBOX_ENTER_DEFAULT_JATTER,
       IDS_JATTER_OMNIBOX_ENTER_DEFAULT_JATTER_DESCRIPTION},
  };
  for (const auto& option : kOptions) {
    TableViewDetailTextItem* item =
        [[TableViewDetailTextItem alloc] initWithType:option.type];
    item.text = l10n_util::GetNSString(option.text_id);
    item.detailText = l10n_util::GetNSString(option.detail_text_id);
    item.allowMultilineDetailText = YES;
    [model addItem:item
        toSectionWithIdentifier:SectionIdentifierOmniboxEnterDefault];
  }
  [self updateOmniboxEnterDefaultCheckmarks];
}

// Puts the checkmark on the option the pref holds.
- (void)updateOmniboxEnterDefaultCheckmarks {
  const ItemType chosen = ItemTypeForEnterDefault(
      jatter::GetOmniboxEnterDefault(_profile->GetPrefs()));
  for (TableViewItem* item in [self.tableViewModel
           itemsInSectionWithIdentifier:SectionIdentifierOmniboxEnterDefault]) {
    item.accessoryType = item.type == chosen ? UITableViewCellAccessoryCheckmark
                                             : UITableViewCellAccessoryNone;
  }
}

#pragma mark - UITableViewDelegate

- (void)tableView:(UITableView*)tableView
    didSelectRowAtIndexPath:(NSIndexPath*)indexPath {
  [super tableView:tableView didSelectRowAtIndexPath:indexPath];
  TableViewModel* model = self.tableViewModel;
  if ([model sectionIdentifierForSectionIndex:indexPath.section] !=
      SectionIdentifierOmniboxEnterDefault) {
    return;
  }
  _profile->GetPrefs()->SetInteger(
      jatter::prefs::kJatterOmniboxEnterDefault,
      static_cast<int>(
          EnterDefaultForItemType([model itemTypeForIndexPath:indexPath])));
  [self updateOmniboxEnterDefaultCheckmarks];
  [self reconfigureCellsForItems:
            [model itemsInSectionWithIdentifier:
                       SectionIdentifierOmniboxEnterDefault]];
  [tableView deselectRowAtIndexPath:indexPath animated:YES];
}

#pragma mark - Actions

- (void)personalizationSwitchChanged:(UISwitch*)switchView {
  // Sync the UI toggle state instantly back to the C++ Preferences
  _profile->GetPrefs()->SetBoolean(prefs::kJatterAlwaysAllowPersonalization, switchView.isOn);
  _personalizationItem.on = switchView.isOn;
}

@end
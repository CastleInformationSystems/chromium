#ifndef IOS_CHROME_BROWSER_JATTER_SETTINGS_JATTER_AI_SETTINGS_TABLE_VIEW_CONTROLLER_H_
#define IOS_CHROME_BROWSER_JATTER_SETTINGS_JATTER_AI_SETTINGS_TABLE_VIEW_CONTROLLER_H_

#import "ios/chrome/browser/settings/ui_bundled/settings_root_table_view_controller.h"

class ProfileIOS;

// View controller for the Jatter AI settings page.
@interface JatterAiSettingsTableViewController : SettingsRootTableViewController

- (instancetype)initWithProfile:(ProfileIOS*)profile NS_DESIGNATED_INITIALIZER;
- (instancetype)initWithStyle:(UITableViewStyle)style NS_UNAVAILABLE;

@end

#endif  // IOS_CHROME_BROWSER_JATTER_SETTINGS_JATTER_AI_SETTINGS_TABLE_VIEW_CONTROLLER_H_
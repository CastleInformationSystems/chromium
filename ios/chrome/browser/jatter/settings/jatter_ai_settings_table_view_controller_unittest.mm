// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#import "ios/chrome/browser/jatter/settings/jatter_ai_settings_table_view_controller.h"

#import <memory>

#import "base/run_loop.h"
#import "base/test/scoped_feature_list.h"
#import "components/jatter/core/jatter_features.h"
#import "components/jatter/core/jatter_pref_names.h"
#import "components/pref_registry/pref_registry_syncable.h"
#import "components/prefs/pref_service.h"
#import "components/strings/grit/components_strings.h"
#import "components/sync_preferences/pref_service_mock_factory.h"
#import "components/sync_preferences/pref_service_syncable.h"
#import "ios/chrome/browser/shared/model/prefs/browser_prefs.h"
#import "ios/chrome/browser/shared/model/profile/test/test_profile_ios.h"
#import "ios/chrome/browser/shared/ui/table_view/legacy_chrome_table_view_controller_test.h"
#import "ios/chrome/test/ios_chrome_scoped_testing_local_state.h"
#import "ios/web/public/test/web_task_environment.h"
#import "testing/gtest/include/gtest/gtest.h"
#import "ui/base/l10n/l10n_util.h"

// JATTER(omnibox-ask): the "Pressing Enter in the address bar" section.

namespace {

constexpr int kEnterDefaultSection = 1;

class JatterAiSettingsTableViewControllerTest
    : public LegacyChromeTableViewControllerTest {
 protected:
  void SetUp() override {
    LegacyChromeTableViewControllerTest::SetUp();

    sync_preferences::PrefServiceMockFactory factory;
    scoped_refptr<user_prefs::PrefRegistrySyncable> registry(
        new user_prefs::PrefRegistrySyncable);
    std::unique_ptr<sync_preferences::PrefServiceSyncable> prefs(
        factory.CreateSyncable(registry.get()));
    RegisterProfilePrefs(registry.get());
    // Building the profile registers the service factories' prefs too,
    // among them the personalization toggle's.
    TestProfileIOS::Builder builder;
    builder.SetPrefService(std::move(prefs));
    profile_ = std::move(builder).Build();
  }

  void TearDown() override {
    base::RunLoop().RunUntilIdle();
    LegacyChromeTableViewControllerTest::TearDown();
  }

  LegacyChromeTableViewController* InstantiateController() override {
    return [[JatterAiSettingsTableViewController alloc]
        initWithProfile:profile_.get()];
  }

  int EnterDefault() {
    return profile_->GetPrefs()->GetInteger(
        jatter::prefs::kJatterOmniboxEnterDefault);
  }

  void Select(int item) {
    NSIndexPath* index_path = [NSIndexPath indexPathForItem:item
                                                  inSection:kEnterDefaultSection];
    [controller() tableView:controller().tableView
        didSelectRowAtIndexPath:index_path];
  }

  void ExpectCheckmarkOn(int checked_item) {
    for (int item = 0; item < 3; ++item) {
      SCOPED_TRACE(item);
      CheckAccessoryType(item == checked_item
                             ? UITableViewCellAccessoryCheckmark
                             : UITableViewCellAccessoryNone,
                         kEnterDefaultSection, item);
    }
  }

  web::WebTaskEnvironment task_environment_;
  IOSChromeScopedTestingLocalState scoped_testing_local_state_;
  base::test::ScopedFeatureList feature_list_;
  std::unique_ptr<TestProfileIOS> profile_;
};

TEST_F(JatterAiSettingsTableViewControllerTest, NoSectionWithoutAskJatter) {
  feature_list_.InitAndDisableFeature(jatter::kJatterOmniboxAskRow);
  CreateController();
  CheckController();
  EXPECT_EQ(1, NumberOfSections());
}

TEST_F(JatterAiSettingsTableViewControllerTest, ThreeOptionsAutomaticChecked) {
  feature_list_.InitAndEnableFeature(jatter::kJatterOmniboxAskRow);
  CreateController();
  CheckController();
  ASSERT_EQ(2, NumberOfSections());
  CheckSectionHeaderWithId(IDS_JATTER_OMNIBOX_ENTER_DEFAULT_TITLE,
                           kEnterDefaultSection);
  ASSERT_EQ(3, NumberOfItemsInSection(kEnterDefaultSection));
  CheckTextCellTextAndDetailText(
      l10n_util::GetNSString(IDS_JATTER_OMNIBOX_ENTER_DEFAULT_AUTO),
      l10n_util::GetNSString(IDS_JATTER_OMNIBOX_ENTER_DEFAULT_AUTO_DESCRIPTION),
      kEnterDefaultSection, 0);
  CheckTextCellTextAndDetailText(
      l10n_util::GetNSString(IDS_JATTER_OMNIBOX_ENTER_DEFAULT_SEARCH),
      l10n_util::GetNSString(
          IDS_JATTER_OMNIBOX_ENTER_DEFAULT_SEARCH_DESCRIPTION),
      kEnterDefaultSection, 1);
  CheckTextCellTextAndDetailText(
      l10n_util::GetNSString(IDS_JATTER_OMNIBOX_ENTER_DEFAULT_JATTER),
      l10n_util::GetNSString(
          IDS_JATTER_OMNIBOX_ENTER_DEFAULT_JATTER_DESCRIPTION),
      kEnterDefaultSection, 2);
  ExpectCheckmarkOn(0);
}

TEST_F(JatterAiSettingsTableViewControllerTest, ShowsTheSavedChoice) {
  feature_list_.InitAndEnableFeature(jatter::kJatterOmniboxAskRow);
  profile_->GetPrefs()->SetInteger(jatter::prefs::kJatterOmniboxEnterDefault,
                                   2);
  CreateController();
  ExpectCheckmarkOn(2);
}

TEST_F(JatterAiSettingsTableViewControllerTest, SelectingSavesTheChoice) {
  feature_list_.InitAndEnableFeature(jatter::kJatterOmniboxAskRow);
  CreateController();

  Select(2);
  EXPECT_EQ(2, EnterDefault());
  ExpectCheckmarkOn(2);

  Select(1);
  EXPECT_EQ(1, EnterDefault());
  ExpectCheckmarkOn(1);

  Select(0);
  EXPECT_EQ(0, EnterDefault());
  ExpectCheckmarkOn(0);
}

// The personalization toggle above isn't a choice.
TEST_F(JatterAiSettingsTableViewControllerTest, OtherRowsLeaveTheChoice) {
  feature_list_.InitAndEnableFeature(jatter::kJatterOmniboxAskRow);
  profile_->GetPrefs()->SetInteger(jatter::prefs::kJatterOmniboxEnterDefault,
                                   1);
  CreateController();
  [controller() tableView:controller().tableView
      didSelectRowAtIndexPath:[NSIndexPath indexPathForItem:0 inSection:0]];
  EXPECT_EQ(1, EnterDefault());
}

}  // namespace

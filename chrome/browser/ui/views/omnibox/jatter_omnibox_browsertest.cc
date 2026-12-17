// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// Ask Jatter in the desktop omnibox: the row, Enter, the shortcut, the
// "Pressing Enter in the address bar" setting, and the @jatter keyword.
// Fork-owned.

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "base/check_deref.h"
#include "base/memory/raw_ptr.h"
#include "base/strings/utf_string_conversions.h"
#include "base/test/scoped_feature_list.h"
#include "build/build_config.h"
#include "chrome/browser/autocomplete/aim_eligibility_service_factory.h"
#include "chrome/browser/autocomplete/chrome_autocomplete_scheme_classifier.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/search_engines/template_url_service_factory.h"
#include "chrome/browser/ui/actions/chrome_action_id.h"
#include "chrome/browser/ui/browser_actions.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/global_browser_collection.h"
#include "chrome/browser/ui/omnibox/ai_mode_page_action_controller.h"
#include "chrome/browser/ui/omnibox/omnibox_controller.h"
#include "chrome/browser/ui/omnibox/omnibox_edit_model.h"
#include "chrome/browser/ui/omnibox/omnibox_next_features.h"
#include "chrome/browser/ui/page_action/page_action_icon_type.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/ui_features.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/views/location_bar/location_bar_view.h"
#include "chrome/browser/ui/views/location_bar/selected_keyword_view.h"
#include "chrome/browser/ui/views/omnibox/omnibox_placeholder_util.h"
#include "chrome/browser/ui/views/omnibox/omnibox_popup_view_views.h"
#include "chrome/browser/ui/views/omnibox/omnibox_view_views.h"
#include "chrome/browser/ui/views/page_action/page_action_container_view.h"
#include "chrome/browser/ui/views/page_action/page_action_view.h"
#include "chrome/browser/ui/views/toolbar/toolbar_view.h"
#include "chrome/grit/branded_strings.h"
#include "chrome/grit/generated_resources.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "chrome/test/base/search_test_utils.h"
#include "chrome/test/base/ui_test_utils.h"
#include "components/jatter/core/jatter_features.h"
#include "components/jatter/core/jatter_pref_names.h"
#include "components/jatter/core/jatter_prefs.h"
#include "components/jatter/core/jatter_prompt_url.h"
#include "components/omnibox/browser/autocomplete_controller.h"
#include "components/omnibox/browser/autocomplete_enums.h"
#include "components/omnibox/browser/autocomplete_input.h"
#include "components/omnibox/browser/autocomplete_match.h"
#include "components/omnibox/browser/autocomplete_match_type.h"
#include "components/omnibox/browser/autocomplete_result.h"
#include "components/omnibox/browser/jatter/jatter_provider.h"
#include "components/omnibox/browser/mock_aim_eligibility_service.h"
#include "components/omnibox/browser/omnibox_client.h"
#include "components/omnibox/browser/omnibox_popup_selection.h"
#include "components/omnibox/browser/omnibox_pref_names.h"
#include "components/omnibox/browser/vector_icons.h"
#include "components/prefs/pref_service.h"
#include "components/search_engines/template_url.h"
#include "components/search_engines/template_url_data.h"
#include "components/search_engines/template_url_service.h"
#include "components/strings/grit/components_strings.h"
#include "content/public/browser/web_contents.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/test_navigation_observer.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"
#include "testing/gmock/include/gmock/gmock.h"
#include "third_party/metrics_proto/omnibox_event.pb.h"
#include "ui/accessibility/ax_enums.mojom.h"
#include "ui/accessibility/ax_node_data.h"
#include "ui/actions/actions.h"
#include "ui/base/ime/text_input_client.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/models/image_model.h"
#include "ui/events/event.h"
#include "ui/events/event_constants.h"
#include "ui/events/keycodes/keyboard_codes.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/controls/button/button.h"
#include "ui/views/controls/label.h"
#include "ui/views/focus/focus_manager.h"
#include "ui/views/test/views_test_utils.h"
#include "ui/views/view.h"
#include "ui/views/widget/widget.h"
#include "url/gurl.h"

namespace {

// The Ask Jatter shortcut on this platform.
constexpr int kShortcutFlags =
#if BUILDFLAG(IS_MAC)
    ui::EF_COMMAND_DOWN | ui::EF_SHIFT_DOWN;
#else
    ui::EF_CONTROL_DOWN | ui::EF_SHIFT_DOWN;
#endif

// The accessible names of the popup's rows under `view`.
void CollectRowNames(views::View* view, std::vector<std::u16string>& names) {
  ui::AXNodeData data;
  view->GetViewAccessibility().GetAccessibleNodeData(&data);
  if (data.role == ax::mojom::Role::kListBoxOption) {
    names.push_back(
        data.GetString16Attribute(ax::mojom::StringAttribute::kName));
  }
  for (views::View* child : view->children()) {
    CollectRowNames(child, names);
  }
}

class JatterOmniboxBrowserTest : public InProcessBrowserTest {
 protected:
  explicit JatterOmniboxBrowserTest(bool enabled = true) {
    feature_list_.InitWithFeatureState(jatter::kJatterOmniboxAskRow, enabled);
  }

  void SetUpOnMainThread() override {
    InProcessBrowserTest::SetUpOnMainThread();
    search_test_utils::WaitForTemplateURLServiceToLoad(
        TemplateURLServiceFactory::GetForProfile(browser()->GetProfile()));
  }

  void TearDownOnMainThread() override {
    target_ = nullptr;  // Its browser closes before the fixture goes away.
    InProcessBrowserTest::TearDownOnMainThread();
  }

  // The browser the helpers below act on: browser(), unless a test switches.
  BrowserWindowInterface* target() {
    return target_ ? target_.get() : browser();
  }

  LocationBarView* location_bar() {
    return BrowserView::GetBrowserViewForBrowser(target())
        ->toolbar()
        ->location_bar_view();
  }
  OmniboxViewViews* omnibox_view() { return location_bar()->omnibox_view(); }
  OmniboxController* controller() {
    return location_bar()->GetOmniboxController();
  }
  OmniboxEditModel* edit_model() { return controller()->edit_model(); }
  const AutocompleteResult& result() {
    return controller()->autocomplete_controller()->result();
  }

  // Types `text` and runs the synchronous providers.
  void Type(const std::u16string& text) {
    edit_model()->SetUserText(text);
    AutocompleteInput input(
        text, metrics::OmniboxEventProto::OTHER,
        ChromeAutocompleteSchemeClassifier(target()->GetProfile()));
    input.set_omit_asynchronous_matches(true);
    controller()->StartAutocomplete(input);
  }

  // The rows, with Ask Jatter as "jatter".
  std::vector<std::u16string> Rows() {
    std::vector<std::u16string> rows;
    for (const AutocompleteMatch& match : result()) {
      rows.push_back(JatterProvider::IsAskJatterMatch(match) ? u"jatter"
                                                             : match.contents);
    }
    return rows;
  }

  // The accessible names of the views popup's rows. Only with
  // kWebUIOmniboxPopup off (JatterOmniboxViewsPopupBrowserTest): 159 shows the
  // WebUI popup by default.
  std::vector<std::u16string> PopupRowNames() {
    std::vector<std::u16string> names;
    CHECK(!base::FeatureList::IsEnabled(omnibox::internal::kWebUIOmniboxPopup));
    auto* popup = static_cast<OmniboxPopupViewViews*>(
        location_bar()->GetOmniboxPopupView());
    if (popup && popup->GetWidget()) {
      CollectRowNames(popup->GetWidget()->GetRootView(), names);
    }
    return names;
  }

  // Presses Return with `flags` in the omnibox and returns where the current
  // tab went.
  GURL PressReturnAndWait(int flags) {
    content::TestNavigationObserver observer(
        target()->tab_strip_model()->GetActiveWebContents());
    ui::KeyEvent key(ui::EventType::kKeyPressed, ui::VKEY_RETURN, flags);
    omnibox_view()->OnKeyEvent(&key);
    observer.Wait();
    return observer.last_navigation_url();
  }

  // Types `text` the way the user does, through the view, so that the edit
  // model sees it. Leaves keyword mode.
  void TypeInView(const std::u16string& text) {
    if (!edit_model()->has_focus()) {
      // Real focus is unreliable in browser_tests; the model only runs
      // autocomplete while it thinks it has focus.
      edit_model()->OnSetFocus(/*control_down=*/false);
    }
    omnibox_view()->SetUserText(text);
  }

  // Types `text` after what's there, keeping keyword mode, as an IME commit
  // does.
  void TypeMore(const std::u16string& text) {
    omnibox_view()->InsertText(
        text,
        ui::TextInputClient::InsertTextCursorBehavior::kMoveCursorAfterText);
  }

  void PressSpace() {
    // Space only picks a keyword from the open popup.
    EXPECT_TRUE(controller()->IsPopupOpen());
    ui::KeyEvent key(ui::EventType::kKeyPressed, ui::VKEY_SPACE, ui::EF_NONE);
    omnibox_view()->OnKeyEvent(&key);
  }

  bool InJatterKeywordMode() {
    return edit_model()->is_keyword_selected() &&
           edit_model()->keyword() == u"@jatter";
  }

  // Clicks the location bar's AI Mode button, and returns where the current
  // tab went.
  GURL ClickAiModeButtonAndWait() {
    content::TestNavigationObserver observer(
        target()->tab_strip_model()->GetActiveWebContents());
    omnibox::AiModePageActionController::OpenAiMode(*controller(),
                                                    /*via_keyboard=*/false);
    observer.Wait();
    return observer.last_navigation_url();
  }

  // Whether the AI Mode button shows with `text` typed in a focused omnibox.
  bool AiModeButtonShowsFor(const std::u16string& text) {
    TypeInView(text);
    omnibox_view()->RequestFocus();
    // The button only shows while the location bar has focus.
    const views::FocusManager* focus_manager = location_bar()->GetFocusManager();
    EXPECT_TRUE(focus_manager &&
                location_bar()->Contains(focus_manager->GetFocusedView()));
    return omnibox::AiModePageActionController::ShouldShowPageAction(
        target()->GetProfile(), *location_bar());
  }

  actions::ActionItem* AiModeAction() {
    return actions::ActionManager::Get().FindAction(
        kActionAiMode, BrowserActions::From(browser())->root_action_item());
  }

  void SetEnterDefault(jatter::OmniboxEnterDefault value) {
    browser()->GetProfile()->GetPrefs()->SetInteger(
        jatter::prefs::kJatterOmniboxEnterDefault, static_cast<int>(value));
  }

  // A default match of `type` for `typed` text that inline-completes it with
  // `completion`.
  static AutocompleteMatch Completing(omnibox::AutocompleteMatchType type,
                                      const std::u16string& typed,
                                      const std::u16string& completion,
                                      const GURL& url) {
    AutocompleteMatch match(nullptr, 1400, /*deletable=*/false, type);
    match.contents = typed + completion;
    match.fill_into_edit = typed + completion;
    match.inline_autocompletion = completion;
    match.destination_url = url;
    match.allowed_to_be_default_match = true;
    return match;
  }

  // Shows `match` in the omnibox as the default match, inline autocompletion
  // and all, the way the controller does when it becomes the default.
  // browser_tests' providers never complete a search by themselves.
  void ShowDefault(const AutocompleteMatch& match) {
    edit_model()->OnPopupDataChanged(
        std::u16string(), /*is_temporary_text=*/false,
        match.inline_autocompletion, /*keyword=*/std::u16string(),
        /*keyword_placeholder=*/std::u16string(), KeywordState::kNone,
        /*additional_text=*/std::u16string(), match);
  }

  base::test::ScopedFeatureList feature_list_;
  raw_ptr<BrowserWindowInterface> target_ = nullptr;
};

IN_PROC_BROWSER_TEST_F(JatterOmniboxBrowserTest, QuestionRowIsDefault) {
  const std::u16string text = u"why is the sky blue";
  Type(text);

  ASSERT_FALSE(result().empty());
  EXPECT_EQ(Rows()[0], u"jatter");
  ASSERT_TRUE(result().default_match());
  EXPECT_TRUE(JatterProvider::IsAskJatterMatch(*result().default_match()));
  EXPECT_EQ(result().default_match()->description, u"Ask Jatter");

  EXPECT_EQ(PressReturnAndWait(ui::EF_NONE), jatter::BuildPromptUrl(text));
  EXPECT_EQ(browser()->tab_strip_model()->count(), 1);
}

IN_PROC_BROWSER_TEST_F(JatterOmniboxBrowserTest, SearchRowStaysDefault) {
  Type(u"weather");

  ASSERT_GE(result().size(), 2u);
  EXPECT_FALSE(JatterProvider::IsAskJatterMatch(*result().default_match()));
  EXPECT_EQ(Rows()[1], u"jatter");
}

IN_PROC_BROWSER_TEST_F(JatterOmniboxBrowserTest, NoRowForUrls) {
  Type(u"example.com");

  for (const AutocompleteMatch& match : result()) {
    EXPECT_FALSE(JatterProvider::IsAskJatterMatch(match));
  }
}

IN_PROC_BROWSER_TEST_F(JatterOmniboxBrowserTest, ShortcutAsksJatter) {
  // Search is the default here; the shortcut asks Jatter anyway, in this tab.
  Type(u"weather");

  EXPECT_EQ(PressReturnAndWait(kShortcutFlags),
            jatter::BuildPromptUrl(u"weather"));
  EXPECT_EQ(browser()->tab_strip_model()->count(), 1);
  EXPECT_EQ(GlobalBrowserCollection::GetInstance()->GetSize(), 1u);
}

IN_PROC_BROWSER_TEST_F(JatterOmniboxBrowserTest, ShortcutAsksJatterForUrls) {
  // There's no row for URLs, but the shortcut says what the user wants.
  Type(u"example.com");

  EXPECT_EQ(PressReturnAndWait(kShortcutFlags),
            jatter::BuildPromptUrl(u"example.com"));
}

IN_PROC_BROWSER_TEST_F(JatterOmniboxBrowserTest, ShortcutKeys) {
  // Only the shortcut's own modifiers, not supersets of them.
#if BUILDFLAG(IS_MAC)
  EXPECT_TRUE(OmniboxEditModel::IsAskJatterShortcut(
      /*shift=*/true, /*control=*/false, /*alt=*/false, /*command=*/true));
  EXPECT_FALSE(OmniboxEditModel::IsAskJatterShortcut(
      /*shift=*/true, /*control=*/true, /*alt=*/false, /*command=*/false));
  EXPECT_FALSE(OmniboxEditModel::IsAskJatterShortcut(
      /*shift=*/true, /*control=*/true, /*alt=*/false, /*command=*/true));
#else
  EXPECT_TRUE(OmniboxEditModel::IsAskJatterShortcut(
      /*shift=*/true, /*control=*/true, /*alt=*/false, /*command=*/false));
  EXPECT_FALSE(OmniboxEditModel::IsAskJatterShortcut(
      /*shift=*/true, /*control=*/false, /*alt=*/false, /*command=*/true));
  EXPECT_FALSE(OmniboxEditModel::IsAskJatterShortcut(
      /*shift=*/true, /*control=*/true, /*alt=*/false, /*command=*/true));
#endif
  EXPECT_FALSE(OmniboxEditModel::IsAskJatterShortcut(
      /*shift=*/true, /*control=*/false, /*alt=*/false, /*command=*/false));
  EXPECT_FALSE(OmniboxEditModel::IsAskJatterShortcut(
      /*shift=*/true, /*control=*/true, /*alt=*/true, /*command=*/true));
  EXPECT_FALSE(OmniboxEditModel::IsAskJatterShortcut(
      /*shift=*/false, /*control=*/false, /*alt=*/false, /*command=*/false));
}

IN_PROC_BROWSER_TEST_F(JatterOmniboxBrowserTest, ShortcutNeedsTypedText) {
  // Nothing typed: the shortcut keeps upstream's meaning.
  ASSERT_FALSE(edit_model()->user_input_in_progress());
  EXPECT_FALSE(edit_model()->AskJatter(base::TimeTicks::Now()));
}

// "Pressing Enter in the address bar".

IN_PROC_BROWSER_TEST_F(JatterOmniboxBrowserTest, JatterSettingAsksForSearches) {
  SetEnterDefault(jatter::OmniboxEnterDefault::kJatter);
  Type(u"weather");

  ASSERT_GE(result().size(), 2u);
  EXPECT_EQ(Rows()[0], u"jatter");
  EXPECT_TRUE(JatterProvider::IsAskJatterMatch(*result().default_match()));
  EXPECT_EQ(PressReturnAndWait(ui::EF_NONE),
            jatter::BuildPromptUrl(u"weather"));
}

IN_PROC_BROWSER_TEST_F(JatterOmniboxBrowserTest, SearchSettingKeepsSearch) {
  SetEnterDefault(jatter::OmniboxEnterDefault::kSearch);
  Type(u"why is the sky blue");

  ASSERT_GE(result().size(), 2u);
  EXPECT_FALSE(JatterProvider::IsAskJatterMatch(*result().default_match()));
  EXPECT_EQ(Rows()[1], u"jatter");
}

// Incognito reads the regular profile's setting.
IN_PROC_BROWSER_TEST_F(JatterOmniboxBrowserTest, IncognitoFollowsTheSetting) {
  SetEnterDefault(jatter::OmniboxEnterDefault::kJatter);
  target_ = CreateIncognitoBrowser();
  ASSERT_TRUE(target()->GetProfile()->IsOffTheRecord());
  Type(u"weather");

  ASSERT_FALSE(result().empty());
  EXPECT_TRUE(JatterProvider::IsAskJatterMatch(*result().default_match()));
}

// The @jatter keyword.

IN_PROC_BROWSER_TEST_F(JatterOmniboxBrowserTest, AtJSpaceAsksJatter) {
  TypeInView(u"@j");
  ASSERT_TRUE(controller()->IsPopupOpen());
  PressSpace();

  ASSERT_TRUE(InJatterKeywordMode());
  EXPECT_EQ(
      edit_model()->keyword_placeholder(),
      l10n_util::GetStringUTF16(IDS_OMNIBOX_AI_MODE_SCOPE_PLACEHOLDER_TEXT));
  EXPECT_EQ(omnibox_view()->GetText(), u"");

  // The chip reads "Ask Jatter", with the Jatter icon.
  views::test::RunScheduledLayout(location_bar());
  SelectedKeywordView* chip = location_bar()->selected_keyword_view();
  ASSERT_TRUE(chip->GetVisible());
  EXPECT_EQ(chip->GetKeyword(), u"@jatter");
  EXPECT_NE(chip->label()->GetText().find(u"Jatter"), std::u16string::npos)
      << chip->label()->GetText();
  const std::optional<ui::ImageModel>& icon =
      chip->GetImageModel(views::Button::STATE_NORMAL);
  ASSERT_TRUE(icon && icon->IsVectorIcon());
  EXPECT_EQ(icon->GetVectorIcon().vector_icon()->name,
            omnibox::kJatterIcon.name);

  TypeMore(u"why is the sky blue");
  EXPECT_TRUE(InJatterKeywordMode());
  EXPECT_EQ(PressReturnAndWait(ui::EF_NONE),
            jatter::BuildPromptUrl(u"why is the sky blue"));
}

IN_PROC_BROWSER_TEST_F(JatterOmniboxBrowserTest, LongerPrefixesAndKeyword) {
  for (const std::u16string text : {u"@ja", u"@jatte", u"@jatter"}) {
    SCOPED_TRACE(text);
    TypeInView(text);
    PressSpace();
    EXPECT_TRUE(InJatterKeywordMode());
  }
}

IN_PROC_BROWSER_TEST_F(JatterOmniboxBrowserTest, AtAloneIsNotAPrefix) {
  TypeInView(u"@");
  PressSpace();
  EXPECT_FALSE(edit_model()->is_keyword_selected());
}

// Space never picks Jatter over another engine whose keyword fits too.
IN_PROC_BROWSER_TEST_F(JatterOmniboxBrowserTest, AtJSpaceNeedsAUniquePrefix) {
  TemplateURLData data;
  data.SetShortName(u"Jira");
  data.SetKeyword(u"@jira");
  data.SetURL("https://jira.test/?q={searchTerms}");
  data.is_active = TemplateURLData::ActiveStatus::kTrue;
  TemplateURLServiceFactory::GetForProfile(browser()->GetProfile())
      ->Add(std::make_unique<TemplateURL>(data));

  TypeInView(u"@j");
  PressSpace();
  EXPECT_FALSE(edit_model()->is_keyword_selected());

  // Once the text only fits @jatter, space picks it again.
  TypeInView(u"@ja");
  PressSpace();
  EXPECT_TRUE(InJatterKeywordMode());
}

IN_PROC_BROWSER_TEST_F(JatterOmniboxBrowserTest,
                       AiModeButtonShowsWithoutEligibility) {
  // Nothing here makes Google's AI Mode eligible; the button asks Jatter.
  EXPECT_TRUE(AiModeButtonShowsFor(u"weather"));

  // "Always show Ask Jatter" still turns it off.
  browser()->GetProfile()->GetPrefs()->SetBoolean(
      omnibox::kShowAiModeOmniboxButton, false);
  EXPECT_FALSE(AiModeButtonShowsFor(u"weather"));
  EXPECT_TRUE(omnibox::ShouldShowAimContextMenuOption(browser()->GetProfile()));
}

IN_PROC_BROWSER_TEST_F(JatterOmniboxBrowserTest, AiModeButtonAsksJatter) {
  // Like the shortcut: what's typed, whichever row is the default.
  Type(u"weather");
  EXPECT_EQ(ClickAiModeButtonAndWait(), jatter::BuildPromptUrl(u"weather"));
  EXPECT_EQ(browser()->tab_strip_model()->count(), 1);
}

// The shortcut and the button ask what the row asks: a search the omnibox
// completed, as Enter would search it, but never a URL's completion.

IN_PROC_BROWSER_TEST_F(JatterOmniboxBrowserTest,
                       ShortcutAsksTheCompletedSearch) {
  Type(u"tallest tree");
  ShowDefault(
      Completing(omnibox::AutocompleteMatchType::kSearchSuggest,
                 u"tallest tree", u" in the world",
                 GURL("https://search.test/?q=tallest+tree+in+the+world")));
  ASSERT_EQ(omnibox_view()->GetText(), u"tallest tree in the world");

  EXPECT_EQ(PressReturnAndWait(kShortcutFlags),
            jatter::BuildPromptUrl(u"tallest tree in the world"));
}

IN_PROC_BROWSER_TEST_F(JatterOmniboxBrowserTest,
                       AiModeButtonAsksTheCompletedSearch) {
  Type(u"tallest tree");
  ShowDefault(
      Completing(omnibox::AutocompleteMatchType::kSearchSuggest,
                 u"tallest tree", u" in the world",
                 GURL("https://search.test/?q=tallest+tree+in+the+world")));

  EXPECT_EQ(ClickAiModeButtonAndWait(),
            jatter::BuildPromptUrl(u"tallest tree in the world"));
}

IN_PROC_BROWSER_TEST_F(JatterOmniboxBrowserTest, ShortcutSkipsUrlCompletions) {
  Type(u"exam");
  ShowDefault(Completing(omnibox::AutocompleteMatchType::kHistoryUrl, u"exam",
                         u"ple.com", GURL("https://example.com/")));
  ASSERT_EQ(omnibox_view()->GetText(), u"example.com");

  EXPECT_EQ(PressReturnAndWait(kShortcutFlags),
            jatter::BuildPromptUrl(u"exam"));
}

IN_PROC_BROWSER_TEST_F(JatterOmniboxBrowserTest, AddingContextAsksJatter) {
  // Adding context (the dropdown's "+") asks Jatter too, should anything
  // still open it: without AI Mode's composebox it would open Google's AI
  // Mode in the tab.
  Type(u"weather");
  content::TestNavigationObserver observer(
      browser()->tab_strip_model()->GetActiveWebContents());
  edit_model()->OpenAiMode(OmniboxEditModel::AimActivation::kContextMenu);
  observer.Wait();
  EXPECT_EQ(observer.last_navigation_url(), jatter::BuildPromptUrl(u"weather"));
}

IN_PROC_BROWSER_TEST_F(JatterOmniboxBrowserTest, AiModeButtonOpensJatter) {
  // Nothing typed: Jatter itself, where AI Mode opens its start page.
  EXPECT_EQ(ClickAiModeButtonAndWait(), GURL(jatter::kWebAppUrl));
  EXPECT_EQ(browser()->tab_strip_model()->count(), 1);
}

IN_PROC_BROWSER_TEST_F(JatterOmniboxBrowserTest, AiModeButtonKeyboardFocus) {
  Type(u"why is the sky blue");
  ASSERT_FALSE(result().empty());

  // Tab moves focus onto the button; screen readers hear it asks Jatter.
  edit_model()->SetPopupSelection(
      OmniboxPopupSelection(0,
                            OmniboxPopupSelection::LineState::kFocusedButtonAim));
  EXPECT_EQ(edit_model()->GetPopupAccessibilityLabelForAimButton(),
            l10n_util::GetStringUTF16(IDS_JATTER_ACC_OMNIBOX_BUTTON_FOCUSED));

  // Enter there asks Jatter.
  content::TestNavigationObserver observer(
      browser()->tab_strip_model()->GetActiveWebContents());
  edit_model()->OpenSelection(
      OmniboxPopupSelection(0,
                            OmniboxPopupSelection::LineState::kFocusedButtonAim),
      base::TimeTicks::Now(), ui::mojom::WindowOpenDisposition::kCurrentTab,
      /*via_keyboard=*/true);
  observer.Wait();
  EXPECT_EQ(observer.last_navigation_url(),
            jatter::BuildPromptUrl(u"why is the sky blue"));
}

IN_PROC_BROWSER_TEST_F(JatterOmniboxBrowserTest, AiModeButtonIsAskJatter) {
  actions::ActionItem* action = AiModeAction();
  ASSERT_TRUE(action);
  EXPECT_EQ(action->GetText(), u"Ask Jatter");
  EXPECT_EQ(action->GetTooltipText(),
            l10n_util::GetStringUTF16(IDS_JATTER_OMNIBOX_BUTTON_TOOLTIP));
  EXPECT_EQ(action->GetImage().GetVectorIcon().vector_icon(),
            &omnibox::kJatterIcon);
}

// With the views popup, which 159 replaced by the WebUI popup by default.
class JatterOmniboxViewsPopupBrowserTest : public JatterOmniboxBrowserTest {
 protected:
  JatterOmniboxViewsPopupBrowserTest() {
    views_popup_.InitAndDisableFeature(omnibox::internal::kWebUIOmniboxPopup);
  }

 private:
  base::test::ScopedFeatureList views_popup_;
};

IN_PROC_BROWSER_TEST_F(JatterOmniboxViewsPopupBrowserTest,
                       ScreenReadersHearAskJatter) {
  // The row reads as asking Jatter, not as a second search row.
  Type(u"why is the sky blue");
  ASSERT_TRUE(controller()->IsPopupOpen());
  const std::vector<std::u16string> names = PopupRowNames();
  ASSERT_FALSE(names.empty());
  EXPECT_EQ(names[0].find(u"why is the sky blue, Ask Jatter"), 0u) << names[0];
}

class JatterOmniboxOffBrowserTest : public JatterOmniboxBrowserTest {
 protected:
  JatterOmniboxOffBrowserTest() : JatterOmniboxBrowserTest(/*enabled=*/false) {}
};

IN_PROC_BROWSER_TEST_F(JatterOmniboxOffBrowserTest, NoRow) {
  Type(u"why is the sky blue");

  ASSERT_FALSE(result().empty());
  for (const AutocompleteMatch& match : result()) {
    EXPECT_FALSE(JatterProvider::IsAskJatterMatch(match));
  }
}

IN_PROC_BROWSER_TEST_F(JatterOmniboxOffBrowserTest, NoJatterKeyword) {
  TypeInView(u"@j");
  PressSpace();
  EXPECT_FALSE(edit_model()->is_keyword_selected());

  TypeInView(u"@jatter");
  PressSpace();
  EXPECT_FALSE(edit_model()->is_keyword_selected());
}

IN_PROC_BROWSER_TEST_F(JatterOmniboxOffBrowserTest,
                       ShortcutKeepsUpstreamMeaning) {
  Type(u"weather");
  EXPECT_FALSE(edit_model()->AskJatter(base::TimeTicks::Now()));

#if BUILDFLAG(IS_MAC)
  // Cmd+Shift+Return opens the default match in a new foreground tab.
  ui_test_utils::TabAddedWaiter tab_added(browser());
  ui::KeyEvent key(ui::EventType::kKeyPressed, ui::VKEY_RETURN, kShortcutFlags);
  omnibox_view()->OnKeyEvent(&key);
  tab_added.Wait();
  EXPECT_EQ(browser()->tab_strip_model()->count(), 2);
#else
  // Ctrl+Shift+Enter opens www.<text>.com in a new window.
  ui_test_utils::BrowserCreatedObserver browser_created;
  ui::KeyEvent key(ui::EventType::kKeyPressed, ui::VKEY_RETURN, kShortcutFlags);
  omnibox_view()->OnKeyEvent(&key);
  BrowserWindowInterface* new_browser = browser_created.Wait();
  ASSERT_TRUE(new_browser);
  EXPECT_EQ(GlobalBrowserCollection::GetInstance()->GetSize(), 2u);
#endif
}

IN_PROC_BROWSER_TEST_F(JatterOmniboxOffBrowserTest, AiModeButtonIsAiMode) {
  // Without Google's eligibility there's no AI Mode button.
  EXPECT_FALSE(AiModeButtonShowsFor(u"weather"));

  // The action as upstream builds it. In 159 it has no label until
  // AiModePageActionController shows the button with AI Mode's config.
  actions::ActionItem* action = AiModeAction();
  ASSERT_TRUE(action);
  EXPECT_EQ(action->GetText(), u"");
  EXPECT_EQ(action->GetImage().GetVectorIcon().vector_icon(),
            &omnibox::kSearchSparkIcon);
}

// Google's AI Mode is eligible, as with Google as the search engine and a
// signed-in account the server accepts.
class JatterOmniboxAimEligibleBrowserTest : public JatterOmniboxBrowserTest {
 protected:
  explicit JatterOmniboxAimEligibleBrowserTest(bool enabled = true)
      : JatterOmniboxBrowserTest(enabled) {}

  void SetUpBrowserContextKeyedServices(
      content::BrowserContext* context) override {
    JatterOmniboxBrowserTest::SetUpBrowserContextKeyedServices(context);
    AimEligibilityServiceFactory::GetInstance()->SetTestingFactory(
        context, base::BindOnce([](content::BrowserContext* context)
                                    -> std::unique_ptr<KeyedService> {
          auto service = std::make_unique<
              testing::NiceMock<MockAimEligibilityService>>(
              CHECK_DEREF(Profile::FromBrowserContext(context)->GetPrefs()),
              /*template_url_service=*/nullptr,
              /*url_loader_factory=*/nullptr, /*identity_manager=*/nullptr);
          ON_CALL(*service, IsServerEligibilityEnabled())
              .WillByDefault(testing::Return(true));
          ON_CALL(*service, IsAimEligible())
              .WillByDefault(testing::Return(true));
          ON_CALL(*service, IsAimLocallyEligible())
              .WillByDefault(testing::Return(true));
          ON_CALL(*service, IsFuseboxEligible())
              .WillByDefault(testing::Return(true));
          return service;
        }));
  }

  // The placeholder a focused, empty omnibox installs.
  std::u16string FocusedPlaceholder() {
    edit_model()->OnSetFocus(/*control_down=*/false);
    return std::u16string(omnibox_view()->GetPlaceholderText());
  }
};

IN_PROC_BROWSER_TEST_F(JatterOmniboxAimEligibleBrowserTest,
                       NoAiModePlaceholder) {
  EXPECT_FALSE(
      omnibox::IsAimPlaceholderText(*controller(), FocusedPlaceholder()));
}

IN_PROC_BROWSER_TEST_F(JatterOmniboxAimEligibleBrowserTest,
                       NoAiModeComposebox) {
  // Google says the user is eligible, but AI Mode's composebox isn't
  // offered, so the dropdown shows no "+" (M159, D6 4.1).
  EXPECT_FALSE(omnibox::IsAimPopupEnabled(browser()->GetProfile()));
  EXPECT_FALSE(controller()->client()->IsAimPopupEnabled());
}

class JatterOmniboxOffAimEligibleBrowserTest
    : public JatterOmniboxAimEligibleBrowserTest {
 protected:
  JatterOmniboxOffAimEligibleBrowserTest()
      : JatterOmniboxAimEligibleBrowserTest(/*enabled=*/false) {}
};

IN_PROC_BROWSER_TEST_F(JatterOmniboxOffAimEligibleBrowserTest,
                       AiModeComposebox) {
  // Upstream's composebox, which the test above would see.
  EXPECT_TRUE(omnibox::IsAimPopupEnabled(browser()->GetProfile()));
}

IN_PROC_BROWSER_TEST_F(JatterOmniboxOffAimEligibleBrowserTest,
                       AiModePlaceholder) {
  // Upstream's hint, which the test above would see.
  EXPECT_TRUE(
      omnibox::IsAimPlaceholderText(*controller(), FocusedPlaceholder()));
  EXPECT_TRUE(AiModeButtonShowsFor(u"weather"));
}

// M159: JatterOmniboxLegacyAiModeIconBrowserTest is gone with the legacy AI
// Mode icon (AiModePageActionIconView) and kPageActionsMigration. The page
// action's text, tooltip and image now come from AiModePageActionController,
// which overrides them per tab. This checks what the location bar shows.
IN_PROC_BROWSER_TEST_F(JatterOmniboxBrowserTest, AiModePageActionViewShows) {
  ASSERT_TRUE(AiModeButtonShowsFor(u"weather"));
  views::test::RunScheduledLayout(location_bar());

  page_actions::PageActionView* view =
      location_bar()->page_action_container()->GetPageActionView(
          kActionAiMode);
  ASSERT_TRUE(view);
  EXPECT_TRUE(view->GetVisible());
  EXPECT_EQ(view->GetText(),
            l10n_util::GetStringUTF16(IDS_JATTER_OMNIBOX_BUTTON_LABEL));
  EXPECT_EQ(view->GetTooltipText(),
            l10n_util::GetStringUTF16(IDS_JATTER_OMNIBOX_BUTTON_TOOLTIP));
  EXPECT_EQ(view->GetAccessibleName(),
            l10n_util::GetStringUTF16(IDS_JATTER_OMNIBOX_BUTTON_TOOLTIP));
}

}  // namespace

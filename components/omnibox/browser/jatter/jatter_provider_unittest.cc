// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/omnibox/browser/jatter/jatter_provider.h"

#include <memory>
#include <string>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "base/strings/utf_string_conversions.h"
#include "base/test/scoped_feature_list.h"
#include "base/test/task_environment.h"
#include "build/build_config.h"
#include "components/jatter/core/jatter_features.h"
#include "components/jatter/core/jatter_pref_names.h"
#include "components/jatter/core/jatter_prefs.h"
#include "components/jatter/core/jatter_prompt_url.h"
#include "components/omnibox/browser/autocomplete_input.h"
#include "components/omnibox/browser/autocomplete_match.h"
#include "components/omnibox/browser/autocomplete_match_type.h"
#include "components/omnibox/browser/autocomplete_result.h"
#include "components/omnibox/browser/fake_autocomplete_controller.h"
#include "components/omnibox/browser/fake_autocomplete_provider_client.h"
#include "components/omnibox/browser/featured_search_provider.h"
#include "components/omnibox/browser/search_provider.h"
#include "components/omnibox/browser/test_scheme_classifier.h"
#include "components/prefs/pref_service.h"
#include "components/search_engines/template_url.h"
#include "components/search_engines/template_url_data.h"
#include "components/search_engines/template_url_service.h"
#include "components/search_engines/template_url_starter_pack_data.h"
#include "components/strings/grit/components_strings.h"
#include "testing/gmock/include/gmock/gmock.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "third_party/metrics_proto/omnibox_event.pb.h"
#include "third_party/metrics_proto/omnibox_focus_type.pb.h"
#include "third_party/metrics_proto/omnibox_input_type.pb.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/page_transition_types.h"
#include "ui/base/ui_base_features.h"
#include "url/gurl.h"

#if !BUILDFLAG(IS_IOS)
#include "components/omnibox/browser/vector_icons.h"  // nogncheck
#include "components/vector_icons/vector_icons.h"     // nogncheck
#include "ui/gfx/vector_icon_types.h"                 // nogncheck
#endif

namespace {

using ::testing::Contains;
using ::testing::ElementsAre;
using ::testing::IsEmpty;
using ::testing::Not;
using StarterPackId = template_url_starter_pack_data::StarterPackId;

constexpr char16_t kJatterKeyword[] = u"@jatter";

// Adds the starter pack engines, @jatter among them, unless loading did.
void AddStarterPack(TemplateURLService& service) {
  service.Load();
  if (service.FindStarterPackTemplateURL(StarterPackId::kJatter)) {
    return;
  }
  for (auto& data : template_url_starter_pack_data::GetStarterPackEngines()) {
    service.Add(std::make_unique<TemplateURL>(std::move(*data)));
  }
}

void SetEnterDefault(PrefService* prefs, jatter::OmniboxEnterDefault value) {
  prefs->SetInteger(jatter::prefs::kJatterOmniboxEnterDefault,
                    static_cast<int>(value));
}

AutocompleteInput Input(std::u16string text,
                        metrics::OmniboxEventProto::PageClassification page =
                            metrics::OmniboxEventProto::OTHER) {
  return AutocompleteInput(std::move(text), page, TestSchemeClassifier());
}

class JatterProviderTest : public testing::Test {
 protected:
  JatterProviderTest() {
    feature_list_.InitAndEnableFeature(jatter::kJatterOmniboxAskRow);
  }

  void SetUp() override {
    AddStarterPack(*service());
    provider_ = base::MakeRefCounted<JatterProvider>(&client_);
  }

  TemplateURLService* service() { return client_.GetTemplateURLService(); }

  // The matches for `input`.
  const ACMatches& Run(const AutocompleteInput& input) {
    provider_->Start(input, /*minimal_changes=*/false);
    EXPECT_TRUE(provider_->done());
    return provider_->matches();
  }

  bool ShowsRow(const AutocompleteInput& input) {
    const ACMatches& matches = Run(input);
    EXPECT_LE(matches.size(), 1u);
    return !matches.empty();
  }

  // SearchProvider's best match for `text`, as Android (`prefer_keyword`) or
  // iOS sends it. They have no keyword mode, so "@jatter hello" is just text.
  AutocompleteMatch SearchProviderDefault(std::u16string text,
                                          bool prefer_keyword) {
    // Kept, because the match it returns points at it.
    search_provider_ = base::MakeRefCounted<SearchProvider>(&client_, nullptr);
    AutocompleteInput input = Input(std::move(text));
    // 159 merged prefer_keyword into in_keyword_mode.
    input.set_in_keyword_mode(prefer_keyword);
    input.set_omit_asynchronous_matches(true);
    search_provider_->Start(input, /*minimal_changes=*/false);
    AutocompleteMatch best;
    for (const AutocompleteMatch& match : search_provider_->matches()) {
      if (match.allowed_to_be_default_match &&
          match.relevance > best.relevance) {
        best = match;
      }
    }
    return best;
  }

  // The keywords the desktop "@" list offers for `text`.
  std::vector<std::u16string> AtListKeywords(std::u16string text) {
    auto featured = base::MakeRefCounted<FeaturedSearchProvider>(
        &client_, /*show_iph_matches=*/false);
    featured->Start(Input(std::move(text)), /*minimal_changes=*/false);
    std::vector<std::u16string> keywords;
    for (const AutocompleteMatch& match : featured->matches()) {
      keywords.push_back(match.keyword);
    }
    return keywords;
  }

  base::test::TaskEnvironment task_environment_;
  base::test::ScopedFeatureList feature_list_;
  FakeAutocompleteProviderClient client_;
  scoped_refptr<JatterProvider> provider_;
  scoped_refptr<AutocompleteProvider> search_provider_;
};

TEST_F(JatterProviderTest, AsksJatterWithTheTypedText) {
  const ACMatches& matches = Run(Input(u"weather in paris"));

  ASSERT_EQ(matches.size(), 1u);
  const AutocompleteMatch& match = matches[0];
  EXPECT_TRUE(JatterProvider::IsAskJatterMatch(match));
  EXPECT_EQ(match.type, omnibox::AutocompleteMatchType::kSearchOtherEngine);
  EXPECT_EQ(match.keyword, kJatterKeyword);
  EXPECT_EQ(match.contents, u"weather in paris");
  EXPECT_EQ(match.fill_into_edit, u"weather in paris");
  EXPECT_EQ(match.destination_url, jatter::BuildPromptUrl(u"weather in paris"));
  EXPECT_TRUE(ui::PageTransitionCoreTypeIs(match.transition,
                                           ui::PAGE_TRANSITION_GENERATED));
  // Only placement makes it the default match.
  EXPECT_FALSE(match.allowed_to_be_default_match);
  ASSERT_TRUE(match.search_terms_args);
  EXPECT_EQ(match.search_terms_args->search_terms, u"weather in paris");
}

TEST_F(JatterProviderTest, PrefersJatterForQuestionsAndTasks) {
  struct {
    std::u16string text;
    bool prefers_jatter;
  } cases[] = {
      {u"why is the sky blue", true},
      {u"help me plan a trip to lisbon", true},
      {u"weather?", true},
      {u"weather", false},
      {u"pizza near me", false},
  };
  for (const auto& test_case : cases) {
    SCOPED_TRACE(test_case.text);
    ASSERT_TRUE(ShowsRow(Input(test_case.text)));
    EXPECT_EQ(provider_->prefers_jatter(), test_case.prefers_jatter);
  }
}

TEST_F(JatterProviderTest, FollowsTheEnterSetting) {
  using jatter::OmniboxEnterDefault;
  struct {
    OmniboxEnterDefault setting;
    std::u16string text;
    bool prefers_jatter;
  } cases[] = {
      {OmniboxEnterDefault::kSearch, u"why is the sky blue", false},
      {OmniboxEnterDefault::kSearch, u"weather", false},
      {OmniboxEnterDefault::kJatter, u"why is the sky blue", true},
      {OmniboxEnterDefault::kJatter, u"weather", true},
      {OmniboxEnterDefault::kAuto, u"why is the sky blue", true},
      {OmniboxEnterDefault::kAuto, u"weather", false},
  };
  for (const auto& test_case : cases) {
    SCOPED_TRACE(testing::Message() << static_cast<int>(test_case.setting)
                                    << " " << test_case.text);
    SetEnterDefault(client_.GetPrefs(), test_case.setting);
    ASSERT_TRUE(ShowsRow(Input(test_case.text)));
    EXPECT_EQ(provider_->prefers_jatter(), test_case.prefers_jatter);
  }
}

// The setting decides where the row goes, never whether there is one.
TEST_F(JatterProviderTest, EnterSettingDoesNotShowTheRowForUrls) {
  SetEnterDefault(client_.GetPrefs(), jatter::OmniboxEnterDefault::kJatter);
  EXPECT_FALSE(ShowsRow(Input(u"example.com")));
  EXPECT_FALSE(provider_->prefers_jatter());
}

TEST_F(JatterProviderTest, HiddenForUrls) {
  AutocompleteInput input = Input(u"example.com");
  ASSERT_EQ(input.type(), metrics::OmniboxInputType::URL);
  EXPECT_FALSE(ShowsRow(input));
  EXPECT_FALSE(provider_->prefers_jatter());

  EXPECT_FALSE(ShowsRow(Input(u"https://example.com/why?")));
  EXPECT_FALSE(ShowsRow(Input(u"localhost:3000")));
}

TEST_F(JatterProviderTest, HiddenForZeroSuggestAndBlankInput) {
  AutocompleteInput zero_suggest = Input(u"");
  zero_suggest.set_focus_type(metrics::OmniboxFocusType::INTERACTION_FOCUS);
  EXPECT_FALSE(ShowsRow(zero_suggest));
  EXPECT_FALSE(ShowsRow(Input(u"   ")));
}

TEST_F(JatterProviderTest, HiddenForKeywords) {
  // Picking a starter pack.
  EXPECT_FALSE(ShowsRow(Input(u"@")));
  EXPECT_FALSE(ShowsRow(Input(u"@jat")));

  // A keyword followed by text belongs to that keyword, @jatter included.
  AutocompleteInput history = Input(u"@history tea");
  history.set_allow_exact_keyword_match(true);
  EXPECT_FALSE(ShowsRow(history));
  AutocompleteInput jatter = Input(u"@jatter hi");
  jatter.set_allow_exact_keyword_match(true);
  EXPECT_FALSE(ShowsRow(jatter));

  AutocompleteInput keyword_mode = Input(u"why is the sky blue");
  keyword_mode.set_in_keyword_mode(true);
  EXPECT_FALSE(ShowsRow(keyword_mode));
}

TEST_F(JatterProviderTest, HiddenInComposeboxAndLens) {
  EXPECT_FALSE(ShowsRow(Input(u"why is the sky blue",
                              metrics::OmniboxEventProto::NTP_COMPOSEBOX)));
  EXPECT_FALSE(
      ShowsRow(Input(u"why is the sky blue",
                     metrics::OmniboxEventProto::LENS_SIDE_PANEL_SEARCHBOX)));
}

TEST_F(JatterProviderTest, HiddenWithoutTheJatterEngine) {
  service()->Remove(
      service()->FindStarterPackTemplateURL(StarterPackId::kJatter));
  EXPECT_FALSE(ShowsRow(Input(u"why is the sky blue")));
  EXPECT_FALSE(JatterProvider::CreateAskJatterMatch(nullptr, u"hi", service()));
}

TEST_F(JatterProviderTest, UrlIsTheSharedPromptUrl) {
  const std::u16string long_prompt(jatter::kMaxPromptLength + 50, u'a');
  for (std::u16string_view text :
       {std::u16string_view(u"what is 15% of 200"),
        std::u16string_view(u"a&b=c+d #1"), std::u16string_view(u"¿Qué es?"),
        std::u16string_view(u"\U0001F355 near me"),
        std::u16string_view(u"  padded  "), std::u16string_view(long_prompt)}) {
    SCOPED_TRACE(base::UTF16ToUTF8(text));
    const std::optional<AutocompleteMatch> match =
        JatterProvider::CreateAskJatterMatch(nullptr, text, service());
    ASSERT_TRUE(match);
    EXPECT_EQ(match->destination_url, jatter::BuildPromptUrl(text));
    // What the controller rebuilds the URL from before navigating.
    EXPECT_EQ(
        GURL(match->GetTemplateURL(service())->url_ref().ReplaceSearchTerms(
            *match->search_terms_args, service()->search_terms_data())),
        jatter::BuildPromptUrl(text));
  }
  EXPECT_FALSE(
      JatterProvider::CreateAskJatterMatch(nullptr, u" \n ", service()));
}

TEST_F(JatterProviderTest, ShownInIncognito) {
  EXPECT_CALL(client_, IsOffTheRecord()).WillRepeatedly(testing::Return(true));
  EXPECT_TRUE(ShowsRow(Input(u"why is the sky blue")));
}

#if !BUILDFLAG(IS_IOS)
TEST_F(JatterProviderTest, Icons) {
  const ACMatches& matches = Run(Input(u"weather"));
  ASSERT_EQ(matches.size(), 1u);
  EXPECT_EQ(matches[0].GetVectorIcon(/*is_bookmark=*/false, nullptr).name,
            omnibox::kJatterIcon.name);

  // @jatter in the "@" list.
  AutocompleteMatch starter_pack;
  starter_pack.type = omnibox::AutocompleteMatchType::kStarterPack;
  EXPECT_EQ(starter_pack
                .GetVectorIcon(/*is_bookmark=*/false,
                               service()->FindStarterPackTemplateURL(
                                   StarterPackId::kJatter))
                .name,
            omnibox::kJatterIcon.name);

  // Other engines' rows keep upstream's icons.
  AutocompleteMatch other_engine;
  other_engine.type = omnibox::AutocompleteMatchType::kSearchOtherEngine;
  EXPECT_EQ(other_engine.GetVectorIcon(/*is_bookmark=*/false, nullptr).name,
            features::IsRoundedIconsEnabled()
                ? vector_icons::kSearchIcon.name
                : vector_icons::kSearchChromeRefreshOldIcon.name);
  EXPECT_EQ(starter_pack
                .GetVectorIcon(/*is_bookmark=*/false,
                               service()->FindStarterPackTemplateURL(
                                   StarterPackId::kGemini))
                .name,
            omnibox::kSparkIcon.name);
}
#endif

class JatterProviderFeatureOffTest : public JatterProviderTest {
 protected:
  JatterProviderFeatureOffTest() {
    feature_list_.Reset();
    feature_list_.InitAndDisableFeature(jatter::kJatterOmniboxAskRow);
  }
};

TEST_F(JatterProviderFeatureOffTest, NoRow) {
  EXPECT_FALSE(ShowsRow(Input(u"why is the sky blue")));
  EXPECT_FALSE(provider_->prefers_jatter());
}

// The @jatter starter pack engine.

TEST_F(JatterProviderTest, JatterEngine) {
  const TemplateURL* engine = JatterProvider::GetJatterEngine(service());
  ASSERT_TRUE(engine);
  EXPECT_EQ(engine->keyword(), kJatterKeyword);
  EXPECT_EQ(engine->short_name(), u"Jatter");
  EXPECT_EQ(engine->url(), jatter::kPromptUrlTemplate);
  EXPECT_TRUE(engine->is_ask_type());
  EXPECT_EQ(engine->GetFullName(), u"Ask Jatter");
  EXPECT_EQ(template_url_starter_pack_data::GetDestinationUrlForStarterPackId(
                StarterPackId::kJatter),
            base::UTF8ToUTF16(jatter::kWebAppUrl));
}

const TemplateURL* SubstitutingEngine(TemplateURLService* service,
                                      std::u16string text) {
  AutocompleteInput input = Input(std::move(text));
  input.set_allow_exact_keyword_match(true);
  return AutocompleteInput::GetSubstitutingTemplateURLForInput(service, &input);
}

TEST_F(JatterProviderTest, KeywordWorksWhenEnabled) {
  EXPECT_FALSE(template_url_starter_pack_data::IsDisabledByJatterFeature(
      StarterPackId::kJatter));
  EXPECT_EQ(SubstitutingEngine(service(), u"@jatter hi"),
            JatterProvider::GetJatterEngine(service()));
}

TEST_F(JatterProviderFeatureOffTest, KeywordIsInert) {
  EXPECT_TRUE(template_url_starter_pack_data::IsDisabledByJatterFeature(
      StarterPackId::kJatter));
  EXPECT_FALSE(template_url_starter_pack_data::IsDisabledByJatterFeature(
      StarterPackId::kHistory));
  EXPECT_FALSE(SubstitutingEngine(service(), u"@jatter hi"));
  // Other starter packs are unaffected.
  EXPECT_TRUE(SubstitutingEngine(service(), u"@history hi"));
}

// @jatter in the desktop "@" list, and in keyword mode.

TEST_F(JatterProviderTest, AtListOffersJatter) {
  EXPECT_THAT(AtListKeywords(u"@"), Contains(kJatterKeyword));
  EXPECT_THAT(AtListKeywords(u"@j"), ElementsAre(kJatterKeyword));
  EXPECT_THAT(AtListKeywords(u"@jatte"), ElementsAre(kJatterKeyword));
  EXPECT_THAT(AtListKeywords(u"@jatter"), ElementsAre(kJatterKeyword));
  EXPECT_THAT(AtListKeywords(u"jatter"), IsEmpty());
}

TEST_F(JatterProviderTest, MobileSearchAsksJatterForTheKeyword) {
  for (bool prefer_keyword : {false, true}) {
    SCOPED_TRACE(prefer_keyword);
    const AutocompleteMatch match =
        SearchProviderDefault(u"@jatter why is the sky blue", prefer_keyword);
    EXPECT_EQ(match.keyword, kJatterKeyword);
    EXPECT_EQ(match.destination_url,
              jatter::BuildPromptUrl(u"why is the sky blue"));
    // The Ask Jatter row stays out of it.
    EXPECT_FALSE(ShowsRow(Input(u"@jatter why is the sky blue")));
  }
}

TEST_F(JatterProviderFeatureOffTest, MobileSearchIgnoresTheKeyword) {
  for (bool prefer_keyword : {false, true}) {
    SCOPED_TRACE(prefer_keyword);
    const AutocompleteMatch match =
        SearchProviderDefault(u"@jatter hello", prefer_keyword);
    // A plain search for the whole text instead.
    EXPECT_TRUE(match.destination_url.is_valid());
    EXPECT_NE(match.keyword, kJatterKeyword);
    EXPECT_NE(match.destination_url, jatter::BuildPromptUrl(u"hello"));
  }
}

TEST_F(JatterProviderFeatureOffTest, AtListLeavesJatterOut) {
  EXPECT_THAT(AtListKeywords(u"@"), Not(Contains(kJatterKeyword)));
  EXPECT_THAT(AtListKeywords(u"@j"), IsEmpty());
}

#if !BUILDFLAG(IS_IOS)
// iOS has no keyword mode, and no placeholders.
TEST_F(JatterProviderTest, KeywordModePlaceholder) {
  EXPECT_EQ(
      AutocompleteMatch::GetKeywordPlaceholder(
          JatterProvider::GetJatterEngine(service())),
      l10n_util::GetStringUTF16(IDS_OMNIBOX_AI_MODE_SCOPE_PLACEHOLDER_TEXT));
}
#endif

class JatterProviderKeywordOffTest : public JatterProviderTest {
 protected:
  JatterProviderKeywordOffTest() {
    feature_list_.Reset();
    feature_list_.InitAndEnableFeatureWithParameters(
        jatter::kJatterOmniboxAskRow, {{"keyword_enabled", "false"}});
  }
};

TEST_F(JatterProviderKeywordOffTest, RowWithoutKeyword) {
  EXPECT_TRUE(ShowsRow(Input(u"why is the sky blue")));
  EXPECT_FALSE(SubstitutingEngine(service(), u"@jatter hi"));
  EXPECT_THAT(AtListKeywords(u"@"), Not(Contains(kJatterKeyword)));
  EXPECT_THAT(AtListKeywords(u"@j"), IsEmpty());
}

// The row in a whole autocomplete run, through the controller.

class JatterControllerTest : public testing::Test {
 protected:
  JatterControllerTest() {
    feature_list_.InitAndEnableFeature(jatter::kJatterOmniboxAskRow);
  }

  void SetUp() override {
    AddStarterPack(*controller_.template_url_service_);
    auto provider = base::MakeRefCounted<JatterProvider>(
        controller_.autocomplete_provider_client());
    controller_.jatter_provider_ = provider.get();
    controller_.providers_.push_back(std::move(provider));
  }

  static AutocompleteMatch SearchRow(std::u16string text) {
    AutocompleteMatch match(nullptr, 1300, false,
                            omnibox::AutocompleteMatchType::kSearchWhatYouTyped);
    match.contents = text;
    match.contents_class = {{0, ACMatchClassification::NONE}};
    match.keyword = u"search.test";
    match.destination_url =
        GURL("https://search.test/?q=" + base::UTF16ToUTF8(text));
    match.allowed_to_be_default_match = true;
    return match;
  }

  // A search suggestion that inline-completes `text` with `completion`.
  static AutocompleteMatch CompletedSearchRow(
      const std::u16string& text,
      const std::u16string& completion) {
    AutocompleteMatch match(nullptr, 1400, false,
                            omnibox::AutocompleteMatchType::kSearchSuggest);
    match.contents = text + completion;
    match.contents_class = {{0, ACMatchClassification::NONE}};
    match.fill_into_edit = text + completion;
    match.keyword = u"search.test";
    match.destination_url =
        GURL("https://search.test/?q=" + base::UTF16ToUTF8(text + completion));
    match.inline_autocompletion = completion;
    match.allowed_to_be_default_match = true;
    return match;
  }

  static AutocompleteMatch InlineHistoryRow() {
    AutocompleteMatch match(nullptr, 1400, false,
                            omnibox::AutocompleteMatchType::kHistoryUrl);
    match.contents = u"whyisthesky.test";
    match.contents_class = {{0, ACMatchClassification::URL}};
    match.destination_url = GURL("https://whyisthesky.test/");
    match.inline_autocompletion = u".test";
    match.allowed_to_be_default_match = true;
    return match;
  }

  // The published rows, with Ask Jatter as "jatter".
  std::vector<std::u16string> Rows() {
    std::vector<std::u16string> rows;
    for (const AutocompleteMatch& match : controller_.published_result_) {
      rows.push_back(JatterProvider::IsAskJatterMatch(match) ? u"jatter"
                                                             : match.contents);
    }
    return rows;
  }

  base::test::SingleThreadTaskEnvironment task_environment_{
      base::test::TaskEnvironment::TimeSource::MOCK_TIME};
  base::test::ScopedFeatureList feature_list_;
  FakeAutocompleteController controller_{&task_environment_};
};

TEST_F(JatterControllerTest, QuestionIsDefaultAndLabelledAskJatter) {
  const std::u16string text = u"why is the sky blue";
  controller_.SimulateAutocompletePass(/*sync=*/true, /*done=*/true,
                                       {SearchRow(text)}, Input(text));

  EXPECT_THAT(Rows(), ElementsAre(u"jatter", text));
  const AutocompleteMatch& ask = *controller_.published_result_.begin();
  EXPECT_EQ(controller_.published_result_.default_match(), &ask);
  EXPECT_EQ(ask.description, u"Ask Jatter");
  EXPECT_EQ(ask.destination_url, jatter::BuildPromptUrl(text));
}

TEST_F(JatterControllerTest, AccessibilityLabelSaysAskJatter) {
  const std::u16string text = u"why is the sky blue";
  controller_.SimulateAutocompletePass(/*sync=*/true, /*done=*/true,
                                       {SearchRow(text)}, Input(text));
  ASSERT_THAT(Rows(), ElementsAre(u"jatter", text));
  const AutocompleteResult& result = controller_.published_result_;
  const AutocompleteMatch& ask = result.match_at(0);
  const AutocompleteMatch& search = result.match_at(1);

  int prefix_length = -1;
  EXPECT_EQ(omnibox::AutocompleteMatchToAccessibilityLabel(
                ask, /*header_text=*/u"", ask.contents, /*match_index=*/0,
                /*total_matches=*/2, /*additional_message_format=*/u"",
                &prefix_length),
            u"why is the sky blue, Ask Jatter, 1 of 2");
  EXPECT_EQ(prefix_length, 0);

  // The search row keeps upstream's label.
  EXPECT_EQ(omnibox::AutocompleteMatchToAccessibilityLabel(
                search, /*header_text=*/u"", search.contents),
            u"why is the sky blue search");
}

TEST_F(JatterControllerTest, SearchIsDefaultWithAskJatterBelow) {
  const std::u16string text = u"weather";
  controller_.SimulateAutocompletePass(/*sync=*/true, /*done=*/true,
                                       {SearchRow(text)}, Input(text));

  EXPECT_THAT(Rows(), ElementsAre(text, u"jatter"));
}

TEST_F(JatterControllerTest, DefaultStaysPutAsAsyncMatchesArrive) {
  const std::u16string text = u"why is the sky blue";
  controller_.SimulateAutocompletePass(/*sync=*/true, /*done=*/false,
                                       {SearchRow(text)}, Input(text));
  ASSERT_THAT(Rows(), ElementsAre(u"jatter", text));

  // A higher scoring, inline-autocompleting match arrives later. Upstream
  // keeps the search row as the default rather than swapping it under the
  // user's cursor; Ask Jatter, on top of it, stays too.
  controller_.SimulateAutocompletePass(/*sync=*/false, /*done=*/true,
                                       {SearchRow(text), InlineHistoryRow()});

  EXPECT_THAT(Rows(), ElementsAre(u"jatter", text, u"whyisthesky.test"));
  EXPECT_TRUE(JatterProvider::IsAskJatterMatch(
      *controller_.published_result_.default_match()));
}

TEST_F(JatterControllerTest, InlineAutocompletionKeepsTheDefault) {
  const std::u16string text = u"why is the sky blue";
  controller_.SimulateAutocompletePass(
      /*sync=*/true, /*done=*/true, {SearchRow(text), InlineHistoryRow()},
      Input(text));

  EXPECT_THAT(Rows(), ElementsAre(u"whyisthesky.test", u"jatter", text));
}

// When the default search completes the typed text, Ask Jatter asks the
// completed search, as Enter would search it, and sits right below it.
TEST_F(JatterControllerTest, AsksTheCompletedSearch) {
  const std::u16string text = u"tallest tree";
  const std::u16string completed = u"tallest tree in the world";
  controller_.SimulateAutocompletePass(
      /*sync=*/true, /*done=*/true,
      {SearchRow(text), CompletedSearchRow(text, u" in the world")},
      Input(text));

  EXPECT_THAT(Rows(), ElementsAre(completed, u"jatter", text));
  const AutocompleteMatch& ask = *controller_.published_result_.match_at(1);
  EXPECT_EQ(ask.contents, completed);
  EXPECT_EQ(ask.fill_into_edit, completed);
  EXPECT_EQ(ask.destination_url, jatter::BuildPromptUrl(completed));
  EXPECT_FALSE(ask.allowed_to_be_default_match);
}

// The hard rules hold for completed searches too: with the setting on Ask
// Jatter, the completed search stays the default.
TEST_F(JatterControllerTest, JatterSettingKeepsTheCompletedSearch) {
  SetEnterDefault(controller_.autocomplete_provider_client()->GetPrefs(),
                  jatter::OmniboxEnterDefault::kJatter);
  const std::u16string text = u"tallest tree";
  controller_.SimulateAutocompletePass(
      /*sync=*/true, /*done=*/true,
      {SearchRow(text), CompletedSearchRow(text, u" in the world")},
      Input(text));

  EXPECT_THAT(Rows(),
              ElementsAre(u"tallest tree in the world", u"jatter", text));
}

// A URL's completion isn't a question: Ask Jatter keeps the typed text.
TEST_F(JatterControllerTest, UrlCompletionKeepsTheTypedText) {
  const std::u16string text = u"why is the sky blue";
  controller_.SimulateAutocompletePass(
      /*sync=*/true, /*done=*/true, {SearchRow(text), InlineHistoryRow()},
      Input(text));

  ASSERT_THAT(Rows(), ElementsAre(u"whyisthesky.test", u"jatter", text));
  EXPECT_EQ(controller_.published_result_.match_at(1)->destination_url,
            jatter::BuildPromptUrl(text));
}

TEST(JatterPromptTextTest, FollowsOnlyACompletedSearch) {
  AutocompleteMatch search(nullptr, 1400, false,
                           omnibox::AutocompleteMatchType::kSearchSuggest);
  search.inline_autocompletion = u" in the world";
  EXPECT_EQ(JatterProvider::PromptText(u"tallest tree", &search),
            u"tallest tree in the world");

  EXPECT_EQ(JatterProvider::PromptText(u"tallest tree", nullptr),
            u"tallest tree");

  AutocompleteMatch url(nullptr, 1400, false,
                        omnibox::AutocompleteMatchType::kHistoryUrl);
  url.inline_autocompletion = u"s.test";
  EXPECT_EQ(JatterProvider::PromptText(u"tallest tree", &url), u"tallest tree");
}

// "Pressing Enter in the address bar" set to Ask Jatter.
TEST_F(JatterControllerTest, JatterSettingAsksJatterForSearches) {
  SetEnterDefault(controller_.autocomplete_provider_client()->GetPrefs(),
                  jatter::OmniboxEnterDefault::kJatter);
  const std::u16string text = u"weather";
  controller_.SimulateAutocompletePass(/*sync=*/true, /*done=*/true,
                                       {SearchRow(text)}, Input(text));

  EXPECT_THAT(Rows(), ElementsAre(u"jatter", text));
  EXPECT_TRUE(JatterProvider::IsAskJatterMatch(
      *controller_.published_result_.default_match()));
}

// The hard rules still hold with the setting on Ask Jatter: the inline
// autocompletion stays the default, and Ask Jatter goes just above the search
// row.
TEST_F(JatterControllerTest, JatterSettingKeepsInlineAutocompletion) {
  SetEnterDefault(controller_.autocomplete_provider_client()->GetPrefs(),
                  jatter::OmniboxEnterDefault::kJatter);
  const std::u16string text = u"why is the sky blue";
  controller_.SimulateAutocompletePass(
      /*sync=*/true, /*done=*/true, {SearchRow(text), InlineHistoryRow()},
      Input(text));

  EXPECT_THAT(Rows(), ElementsAre(u"whyisthesky.test", u"jatter", text));
}

// "Pressing Enter in the address bar" set to Search.
TEST_F(JatterControllerTest, SearchSettingSearchesForQuestions) {
  SetEnterDefault(controller_.autocomplete_provider_client()->GetPrefs(),
                  jatter::OmniboxEnterDefault::kSearch);
  const std::u16string text = u"why is the sky blue";
  controller_.SimulateAutocompletePass(/*sync=*/true, /*done=*/true,
                                       {SearchRow(text)}, Input(text));

  EXPECT_THAT(Rows(), ElementsAre(text, u"jatter"));
  EXPECT_FALSE(JatterProvider::IsAskJatterMatch(
      *controller_.published_result_.default_match()));
}

}  // namespace

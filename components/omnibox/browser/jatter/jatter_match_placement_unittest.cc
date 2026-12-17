// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/omnibox/browser/jatter/jatter_match_placement.h"

#include <optional>
#include <string>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "base/strings/utf_string_conversions.h"
#include "components/jatter/core/jatter_prompt_url.h"
#include "components/omnibox/browser/autocomplete_input.h"
#include "components/omnibox/browser/autocomplete_match.h"
#include "components/omnibox/browser/autocomplete_match_type.h"
#include "components/omnibox/browser/autocomplete_provider.h"
#include "components/omnibox/browser/autocomplete_result.h"
#include "components/omnibox/browser/fake_autocomplete_provider.h"
#include "components/omnibox/browser/test_scheme_classifier.h"
#include "components/omnibox/browser/suggestion_group_util.h"
#include "testing/gmock/include/gmock/gmock.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "third_party/metrics_proto/omnibox_event.pb.h"
#include "ui/base/page_transition_types.h"
#include "url/gurl.h"

namespace jatter {
namespace {

using ::testing::ElementsAre;

constexpr char16_t kQuestion[] = u"why is the sky blue";
constexpr char16_t kCompletedQuestion[] = u"why is the sky blue at night";
constexpr int kSearchRelevance = 1300;

class JatterMatchPlacementTest : public testing::Test {
 protected:
  AutocompleteInput Input(std::u16string_view text = kQuestion) {
    return AutocompleteInput(std::u16string(text),
                             metrics::OmniboxEventProto::OTHER,
                             TestSchemeClassifier());
  }

  AutocompleteMatch Match(AutocompleteProvider* provider,
                          omnibox::AutocompleteMatchType type,
                          std::u16string contents,
                          std::string url,
                          int relevance,
                          bool allowed_to_be_default) {
    AutocompleteMatch match(provider, relevance, /*deletable=*/false, type);
    match.contents = std::move(contents);
    match.contents_class = {{0, ACMatchClassification::NONE}};
    match.destination_url = GURL(url);
    match.allowed_to_be_default_match = allowed_to_be_default;
    return match;
  }

  // The search-what-you-typed row; the default match unless said otherwise.
  AutocompleteMatch SearchRow(bool allowed_to_be_default = true) {
    AutocompleteMatch match =
        Match(search_.get(), omnibox::AutocompleteMatchType::kSearchWhatYouTyped,
              u"search", "https://search.test/?q=why", kSearchRelevance,
              allowed_to_be_default);
    match.suggestion_group_id = omnibox::GROUP_SEARCH;
    return match;
  }

  AutocompleteMatch Suggestion(std::u16string name, int relevance) {
    AutocompleteMatch match =
        Match(search_.get(), omnibox::AutocompleteMatchType::kSearchSuggest, name,
              "https://search.test/?q=" + base::UTF16ToUTF8(name), relevance,
              /*allowed_to_be_default=*/false);
    match.suggestion_group_id = omnibox::GROUP_SEARCH;
    return match;
  }

  AutocompleteMatch HistoryRow(std::u16string name,
                               std::string url,
                               int relevance,
                               bool allowed_to_be_default = false) {
    return Match(history_.get(), omnibox::AutocompleteMatchType::kHistoryUrl, name, url,
                 relevance, allowed_to_be_default);
  }

  // A search suggestion that inline-completes kQuestion to "why is the sky
  // blue at night", allowed to be the default.
  AutocompleteMatch CompletedSearch(int relevance = 1400) {
    AutocompleteMatch match =
        Suggestion(std::u16string(kCompletedQuestion), relevance);
    match.allowed_to_be_default_match = true;
    match.inline_autocompletion = u" at night";
    return match;
  }

  AutocompleteMatch AskJatter() {
    return Match(jatter_.get(), omnibox::AutocompleteMatchType::kSearchOtherEngine,
                 u"ask", BuildPromptUrl(kQuestion).spec(), /*relevance=*/1,
                 /*allowed_to_be_default=*/false);
  }

  void SetResult(std::vector<AutocompleteMatch> matches) {
    result_.AppendMatches(matches);
  }

  std::vector<std::u16string> Contents() {
    std::vector<std::u16string> contents;
    for (const AutocompleteMatch& match : result_) {
      contents.push_back(match.contents);
    }
    return contents;
  }

  const AutocompleteMatch& Ask() {
    for (const AutocompleteMatch& match : result_) {
      if (match.provider == jatter_.get()) {
        return match;
      }
    }
    ADD_FAILURE() << "No Ask Jatter row";
    return *result_.begin();
  }

  std::optional<AutocompleteMatch> Place(bool prefers_jatter) {
    return PlaceAskJatterMatch(AskJatter(), prefers_jatter, Input(), result_);
  }

  scoped_refptr<FakeAutocompleteProvider> search_ =
      base::MakeRefCounted<FakeAutocompleteProvider>(
          AutocompleteProvider::Type::kSearch);
  scoped_refptr<FakeAutocompleteProvider> history_ =
      base::MakeRefCounted<FakeAutocompleteProvider>(
          AutocompleteProvider::Type::kHistoryUrl);
  scoped_refptr<FakeAutocompleteProvider> jatter_ =
      base::MakeRefCounted<FakeAutocompleteProvider>(
          AutocompleteProvider::Type::kJatter);
  AutocompleteResult result_;
};

TEST_F(JatterMatchPlacementTest, QuestionBecomesDefaultAboveSearchRow) {
  SetResult({SearchRow(), Suggestion(u"a", 1200), AskJatter(),
             HistoryRow(u"b", "https://b.test/", 900)});

  const std::optional<AutocompleteMatch> displaced = Place(true);

  EXPECT_THAT(Contents(), ElementsAre(u"ask", u"search", u"a", u"b"));
  ASSERT_TRUE(result_.default_match());
  EXPECT_EQ(result_.default_match()->provider, jatter_.get());
  EXPECT_EQ(Ask().relevance, kSearchRelevance + 1);
  ASSERT_TRUE(displaced);
  EXPECT_EQ(displaced->contents, u"search");
}

TEST_F(JatterMatchPlacementTest, SearchStaysDefaultWithAskJatterBelow) {
  SetResult({SearchRow(), Suggestion(u"a", 1200), AskJatter()});

  EXPECT_FALSE(Place(false));

  EXPECT_THAT(Contents(), ElementsAre(u"search", u"ask", u"a"));
  EXPECT_EQ(result_.default_match()->contents, u"search");
  EXPECT_FALSE(Ask().allowed_to_be_default_match);
  EXPECT_EQ(Ask().relevance, kSearchRelevance - 1);
}

TEST_F(JatterMatchPlacementTest, NeverReplacesInlineAutocompletion) {
  AutocompleteMatch inline_match =
      HistoryRow(u"howstuffworks", "https://howstuffworks.test/", 1400,
                 /*allowed_to_be_default=*/true);
  inline_match.inline_autocompletion = u"stuffworks.test";
  SetResult({inline_match, SearchRow(), Suggestion(u"a", 1200), AskJatter()});

  EXPECT_FALSE(Place(true));

  // Directly above the search row, but below the default match.
  EXPECT_THAT(Contents(),
              ElementsAre(u"howstuffworks", u"ask", u"search", u"a"));
  EXPECT_EQ(result_.default_match()->contents, u"howstuffworks");
  EXPECT_FALSE(Ask().allowed_to_be_default_match);
}

TEST_F(JatterMatchPlacementTest, NeverReplacesUrlWhatYouTyped) {
  AutocompleteMatch url_match =
      Match(history_.get(), omnibox::AutocompleteMatchType::kUrlWhatYouTyped,
            u"how.com", "https://how.com/", 1400, true);
  SetResult({url_match, SearchRow(), AskJatter()});

  EXPECT_FALSE(Place(true));

  EXPECT_THAT(Contents(), ElementsAre(u"how.com", u"ask", u"search"));
  EXPECT_EQ(result_.default_match()->contents, u"how.com");
}

TEST_F(JatterMatchPlacementTest, NeverReplacesAnotherEnginesKeyword) {
  AutocompleteMatch keyword_search = SearchRow();
  keyword_search.transition = ui::PAGE_TRANSITION_KEYWORD;
  SetResult({keyword_search, AskJatter()});

  EXPECT_FALSE(Place(true));

  EXPECT_THAT(Contents(), ElementsAre(u"search", u"ask"));
  EXPECT_EQ(result_.default_match()->contents, u"search");
}

TEST_F(JatterMatchPlacementTest, NeverDefaultInKeywordMode) {
  SetResult({SearchRow(), AskJatter()});
  AutocompleteInput input = Input();
  input.set_in_keyword_mode(true);

  EXPECT_FALSE(PlaceAskJatterMatch(AskJatter(), true, input, result_));

  EXPECT_THAT(Contents(), ElementsAre(u"search", u"ask"));
  EXPECT_EQ(result_.default_match()->contents, u"search");
}

TEST_F(JatterMatchPlacementTest, ComesBackAfterCullWithoutGrowingTheList) {
  // Upstream culled Ask Jatter to make room for eight other rows.
  SetResult({SearchRow(), Suggestion(u"a", 1200), Suggestion(u"b", 1100),
             Suggestion(u"c", 1000), Suggestion(u"d", 900),
             Suggestion(u"e", 800), Suggestion(u"f", 700),
             Suggestion(u"g", 600)});

  Place(false);

  EXPECT_THAT(Contents(), ElementsAre(u"search", u"ask", u"a", u"b", u"c",
                                      u"d", u"e", u"f"));
}

TEST_F(JatterMatchPlacementTest, CullNeverDropsTheSearchRow) {
  AutocompleteMatch inline_match =
      HistoryRow(u"h", "https://h.test/", 1400, /*allowed_to_be_default=*/true);
  inline_match.inline_autocompletion = u"h.test";
  SetResult({inline_match, Suggestion(u"a", 1200), SearchRow()});

  Place(false);

  EXPECT_THAT(Contents(), ElementsAre(u"h", u"search", u"ask"));
}

TEST_F(JatterMatchPlacementTest, RemovesEchoesOfJatterPrompts) {
  // A history row for an earlier Ask Jatter visit, and one for another prompt.
  SetResult({SearchRow(), HistoryRow(u"echo", BuildPromptUrl(kQuestion).spec(),
                                     1250),
             Suggestion(u"a", 1200),
             HistoryRow(u"other prompt", BuildPromptUrl(u"tea").spec(), 1100),
             AskJatter()});

  Place(false);

  EXPECT_THAT(Contents(), ElementsAre(u"search", u"ask", u"a"));
}

TEST_F(JatterMatchPlacementTest, KeepsAnEchoThatIsTheDefaultMatch) {
  SetResult({HistoryRow(u"echo", BuildPromptUrl(kQuestion).spec(), 1400,
                        /*allowed_to_be_default=*/true),
             SearchRow(/*allowed_to_be_default=*/false), AskJatter()});

  Place(true);

  EXPECT_THAT(Contents(), ElementsAre(u"echo", u"ask", u"search"));
  EXPECT_EQ(result_.default_match()->contents, u"echo");
}

TEST_F(JatterMatchPlacementTest, WithoutSearchRowGoesBelowDefault) {
  AutocompleteMatch inline_match =
      HistoryRow(u"h", "https://h.test/", 1400, /*allowed_to_be_default=*/true);
  inline_match.inline_autocompletion = u"h.test";
  SetResult({inline_match, HistoryRow(u"i", "https://i.test/", 1300),
             AskJatter()});

  EXPECT_FALSE(Place(true));

  EXPECT_THAT(Contents(), ElementsAre(u"h", u"ask", u"i"));
}

TEST_F(JatterMatchPlacementTest, OnlyRow) {
  SetResult({AskJatter()});

  EXPECT_FALSE(Place(true));

  EXPECT_THAT(Contents(), ElementsAre(u"ask"));
  EXPECT_FALSE(result_.default_match());
}

TEST_F(JatterMatchPlacementTest, JoinsTheSearchRowsGroup) {
  AutocompleteMatch inline_match =
      HistoryRow(u"h", "https://h.test/", 1400, /*allowed_to_be_default=*/true);
  inline_match.inline_autocompletion = u"h.test";
  inline_match.suggestion_group_id = omnibox::GROUP_OTHER_NAVS;
  SetResult({inline_match, SearchRow(), AskJatter()});

  Place(false);

  EXPECT_THAT(Contents(), ElementsAre(u"h", u"search", u"ask"));
  EXPECT_EQ(Ask().suggestion_group_id, omnibox::GROUP_SEARCH);
}

// Inline-completed searches: what Ask Jatter asks, and where it goes.

TEST_F(JatterMatchPlacementTest, CompletedSearchIsTheQueryTheOmniboxShows) {
  EXPECT_EQ(InlineCompletedSearch(kQuestion, CompletedSearch()),
            kCompletedQuestion);
}

TEST_F(JatterMatchPlacementTest, OnlySearchesCompleteThePrompt) {
  AutocompleteMatch no_completion = CompletedSearch();
  no_completion.inline_autocompletion.clear();
  EXPECT_FALSE(InlineCompletedSearch(kQuestion, no_completion));

  AutocompleteMatch url = HistoryRow(u"h", "https://h.test/", 1400,
                                     /*allowed_to_be_default=*/true);
  url.inline_autocompletion = u"h.test";
  EXPECT_FALSE(InlineCompletedSearch(kQuestion, url));

  AutocompleteMatch keyword = CompletedSearch();
  keyword.transition = ui::PAGE_TRANSITION_KEYWORD;
  EXPECT_FALSE(InlineCompletedSearch(kQuestion, keyword));

  AutocompleteMatch other_engine = CompletedSearch();
  other_engine.type = omnibox::AutocompleteMatchType::kSearchOtherEngine;
  EXPECT_FALSE(InlineCompletedSearch(kQuestion, other_engine));

  AutocompleteMatch calculator = CompletedSearch();
  calculator.type = omnibox::AutocompleteMatchType::kCalculator;
  EXPECT_FALSE(InlineCompletedSearch(kQuestion, calculator));

  // An earlier Ask Jatter prompt.
  AutocompleteMatch echo = CompletedSearch();
  echo.destination_url = BuildPromptUrl(kCompletedQuestion);
  EXPECT_FALSE(InlineCompletedSearch(kQuestion, echo));
}

TEST_F(JatterMatchPlacementTest, FollowsACompletedSearch) {
  // Directly below the completed search, not next to the search row further
  // down, and never the default, whichever way the user prefers.
  for (bool prefers_jatter : {false, true}) {
    SCOPED_TRACE(prefers_jatter);
    result_.Reset();
    AutocompleteMatch completed = CompletedSearch();
    completed.suggestion_group_id = omnibox::GROUP_OTHER_NAVS;
    SetResult({completed, Suggestion(u"a", 1350),
               SearchRow(/*allowed_to_be_default=*/false), AskJatter()});

    EXPECT_FALSE(Place(prefers_jatter));

    EXPECT_THAT(Contents(),
                ElementsAre(kCompletedQuestion, u"ask", u"a", u"search"));
    EXPECT_EQ(result_.default_match()->contents, kCompletedQuestion);
    EXPECT_FALSE(Ask().allowed_to_be_default_match);
    EXPECT_EQ(Ask().relevance, 1399);
    EXPECT_EQ(Ask().suggestion_group_id, omnibox::GROUP_OTHER_NAVS);
  }
}

TEST_F(JatterMatchPlacementTest, CompletedSearchNeedsTheDefaultSlot) {
  // A completed search that isn't the default doesn't show in the omnibox, so
  // Ask Jatter stays with the search row.
  AutocompleteMatch completed = CompletedSearch(1200);
  completed.allowed_to_be_default_match = false;
  SetResult({SearchRow(), completed, AskJatter()});

  Place(false);

  EXPECT_THAT(Contents(), ElementsAre(u"search", u"ask", kCompletedQuestion));
}

}  // namespace
}  // namespace jatter

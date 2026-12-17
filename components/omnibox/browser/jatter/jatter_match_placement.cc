// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/omnibox/browser/jatter/jatter_match_placement.h"

#include <algorithm>
#include <optional>

#include "base/check.h"
#include "components/jatter/core/jatter_prompt_url.h"
#include "components/omnibox/browser/autocomplete_input.h"
#include "components/omnibox/browser/autocomplete_match_type.h"
#include "components/omnibox/browser/autocomplete_result.h"
#include "ui/base/page_transition_types.h"

namespace jatter {

namespace {

bool IsSearchWhatYouTyped(const AutocompleteMatch& match) {
  return match.type == omnibox::AutocompleteMatchType::kSearchWhatYouTyped;
}

// Upstream's default match is the plain search for the typed text: not a URL
// or navigation, not inline autocompleted, not another engine's keyword.
bool IsPlainSearchDefault(const AutocompleteMatch& match) {
  return match.allowed_to_be_default_match && IsSearchWhatYouTyped(match) &&
         match.inline_autocompletion.empty() &&
         match.additional_text.empty() &&
         !ui::PageTransitionCoreTypeIs(match.transition,
                                       ui::PAGE_TRANSITION_KEYWORD);
}

// Erases `result`'s match at `index`. AutocompleteResult only erases by
// predicate. std::erase_if tests each element at its original address before
// moving anything into or out of it, so comparing addresses finds exactly
// this one.
void EraseMatchAt(AutocompleteResult& result, size_t index) {
  const AutocompleteMatch* doomed = result.match_at(index);
  result.EraseMatchesWhere(
      [doomed](const AutocompleteMatch& match) { return &match == doomed; });
}

// Inserts `match` into `result` at `index`.
void InsertMatchAt(AutocompleteResult& result,
                   size_t index,
                   const AutocompleteMatch& match) {
  CHECK_LE(index, result.size());
  result.AppendMatches({match});
  std::rotate(result.begin() + index, result.end() - 1, result.end());
}

// A search for the user's query on the default engine: not a calculator,
// clipboard or voice row, and not another engine's (or Ask Jatter's) keyword.
bool IsQuerySearch(const AutocompleteMatch& match) {
  using Type = omnibox::AutocompleteMatchType;
  return AutocompleteMatch::IsSearchType(match.type) &&
         match.type != Type::kSearchOtherEngine &&
         match.type != Type::kCalculator &&
         match.type != Type::kClipboardText &&
         match.type != Type::kClipboardImage &&
         match.type != Type::kVoiceSuggest &&
         !ui::PageTransitionCoreTypeIs(match.transition,
                                       ui::PAGE_TRANSITION_KEYWORD) &&
         !IsPromptUrl(match.destination_url);
}

}  // namespace

std::optional<std::u16string> InlineCompletedSearch(
    std::u16string_view typed_text,
    const AutocompleteMatch& default_match) {
  // The omnibox shows the typed text followed by the inline completion.
  if (default_match.inline_autocompletion.empty() ||
      !IsQuerySearch(default_match)) {
    return std::nullopt;
  }
  return std::u16string(typed_text) + default_match.inline_autocompletion;
}

std::optional<AutocompleteMatch> PlaceAskJatterMatch(
    const AutocompleteMatch& ask_jatter,
    bool prefers_jatter,
    const AutocompleteInput& input,
    AutocompleteResult& result) {
  // How many rows upstream chose to show. Ask Jatter doesn't add to them.
  const size_t max_size = result.size();

  // Rules 1 and 2: take out Ask Jatter, wherever upstream's ranking put it,
  // and the rows that echo it. The default match stays, whatever it is.
  const AutocompleteMatch* default_match = result.default_match();
  // Rule 4's first case. Rules 1 and 2 keep the default match, so this holds
  // after them too.
  const bool follows_completed_search =
      default_match &&
      InlineCompletedSearch(input.text(), *default_match).has_value();
  const AutocompleteProvider* provider = ask_jatter.provider;
  result.EraseMatchesWhere([&](const AutocompleteMatch& match) {
    if (&match == default_match) {
      return false;
    }
    return (provider && match.provider == provider) ||
           IsPromptUrl(match.destination_url);
  });

  // Rule 1: if upstream culled Ask Jatter, keep the list as long as it was by
  // dropping the last row that is neither the default nor the search row.
  if (result.size() >= max_size && max_size > 0) {
    for (size_t i = result.size(); i-- > 1;) {
      if (!IsSearchWhatYouTyped(*result.match_at(i))) {
        EraseMatchAt(result, i);
        break;
      }
    }
  }

  // The search-what-you-typed row, if any.
  const auto search_row =
      std::ranges::find_if(result, &IsSearchWhatYouTyped);
  const std::optional<size_t> search_index =
      search_row == result.end()
          ? std::nullopt
          : std::optional<size_t>(
                static_cast<size_t>(search_row - result.begin()));

  // Rule 3.
  const bool jatter_is_default =
      prefers_jatter && !input.in_keyword_mode() && search_index == 0u &&
      IsPlainSearchDefault(*result.match_at(0));

  // Rule 4. A completed search is never a plain search default, so the first
  // two cases don't overlap.
  size_t index;
  if (jatter_is_default) {
    index = 0;
  } else if (follows_completed_search) {
    index = 1;
  } else if (search_index) {
    index = prefers_jatter ? *search_index : *search_index + 1;
  } else {
    index = 1;
  }
  // Never above the default match.
  if (!jatter_is_default && result.default_match()) {
    index = std::max<size_t>(index, 1);
  }
  index = std::min(index, result.size());

  AutocompleteMatch placed = ask_jatter;
  placed.allowed_to_be_default_match = jatter_is_default;

  // Rule 5.
  const AutocompleteMatch* neighbour = nullptr;
  if (follows_completed_search && result.default_match()) {
    neighbour = result.default_match();
    placed.relevance = std::max(1, neighbour->relevance - 1);
  } else if (search_index) {
    neighbour = result.match_at(*search_index);
    placed.relevance = std::max(1, prefers_jatter ? neighbour->relevance + 1
                                                  : neighbour->relevance - 1);
  } else if (!result.empty()) {
    neighbour = result.match_at(index > 0 ? index - 1 : 0);
  }
  if (neighbour) {
    placed.suggestion_group_id = neighbour->suggestion_group_id;
  }

  std::optional<AutocompleteMatch> displaced;
  if (jatter_is_default) {
    displaced = *result.match_at(0);
  }
  InsertMatchAt(result, index, placed);
  return displaced;
}

}  // namespace jatter

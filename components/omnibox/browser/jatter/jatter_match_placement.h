// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_OMNIBOX_BROWSER_JATTER_JATTER_MATCH_PLACEMENT_H_
#define COMPONENTS_OMNIBOX_BROWSER_JATTER_JATTER_MATCH_PLACEMENT_H_

#include <optional>
#include <string>
#include <string_view>

#include "components/omnibox/browser/autocomplete_match.h"

class AutocompleteInput;
class AutocompleteResult;

namespace jatter {

// The search the omnibox shows when `default_match` is a search that
// inline-completes `typed_text`: the typed text followed by the completion,
// e.g. "tallest tree" and " in the world". Pressing Enter runs that search, so
// Ask Jatter asks it too. Empty for everything else: no completion, a URL or
// navigation completion ("exam" completing to example.com), another engine's
// keyword, or Ask Jatter itself.
std::optional<std::u16string> InlineCompletedSearch(
    std::u16string_view typed_text,
    const AutocompleteMatch& default_match);

// Puts the Ask Jatter row `ask_jatter` in `result`, which the controller has
// already sorted and culled. Fork-owned; the rules, in order:
//
// 1. The row is always there. If upstream's dedup or cull dropped it, it comes
//    back, and the last other row goes instead so the list doesn't grow.
// 2. Other rows that open a Jatter prompt URL (history and shortcut echoes of
//    earlier Ask Jatter visits) go, unless one is the default match, so the
//    prompt doesn't appear twice.
// 3. Ask Jatter is the default match only if `prefers_jatter`, the default
//    match upstream chose is the search-what-you-typed row without any inline
//    autocompletion, and the input isn't in keyword mode. So it never replaces
//    a URL, a navigation, an inline autocompletion or another engine.
// 4. If the default match is a search that inline-completes the typed text
//    (see InlineCompletedSearch()), the row sits directly below it; the
//    provider has already made the row ask that completed search. Otherwise
//    it sits directly above the search-what-you-typed row if
//    `prefers_jatter`, directly below it if not, but never above the default
//    match. With no such row, it goes directly below the default match.
// 5. It takes its neighbour's suggestion group and a relevance one above or
//    below the search-what-you-typed row's (one below the default match's
//    when it follows a completed search), so grouped lists (Android) keep it
//    in the same section and anything that sorts again keeps the order.
//
// Returns the default match that Ask Jatter replaced, if it became the
// default; see JatterProvider::AdjustDefaultMatchToPreserve().
std::optional<AutocompleteMatch> PlaceAskJatterMatch(
    const AutocompleteMatch& ask_jatter,
    bool prefers_jatter,
    const AutocompleteInput& input,
    AutocompleteResult& result);

}  // namespace jatter

#endif  // COMPONENTS_OMNIBOX_BROWSER_JATTER_JATTER_MATCH_PLACEMENT_H_

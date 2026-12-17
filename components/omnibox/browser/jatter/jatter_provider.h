// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_OMNIBOX_BROWSER_JATTER_JATTER_PROVIDER_H_
#define COMPONENTS_OMNIBOX_BROWSER_JATTER_JATTER_PROVIDER_H_

#include <optional>
#include <string_view>

#include "base/memory/raw_ptr.h"
#include "components/omnibox/browser/autocomplete_match.h"
#include "components/omnibox/browser/autocomplete_provider.h"

class AutocompleteInput;
class AutocompleteProviderClient;
class AutocompleteResult;
class TemplateURL;
class TemplateURLService;

// The "Ask Jatter" row: for typed text that isn't a URL, one suggestion that
// opens a new Jatter chat with the text as its prompt. Fork-owned.
//
// The row is an ordinary search suggestion for the @jatter starter pack engine
// (type SEARCH_OTHER_ENGINE, keyword "@jatter"), so the omnibox describes it
// as "Ask Jatter" and opens it like any other search. What marks it as the
// Ask Jatter row is its provider; see IsAskJatterMatch().
//
// Upstream's ranking doesn't decide where the row goes. After the controller
// has sorted and culled its result, PlaceMatch() puts the row next to the
// search-what-you-typed row and makes it the default match where the rules
// allow. Whether it goes above or below follows the "Pressing Enter in the
// address bar" setting (jatter::OmniboxEnterDefault): always above, always
// below, or, by default, above for questions and tasks and below otherwise.
// When the default match is a search that inline-completes the typed text,
// the row asks that completed search instead and sits right below it (see
// PromptText()).
//
// Synchronous and on-device: the text is classified locally, and nothing about
// it is logged or kept beyond the current result.
class JatterProvider : public AutocompleteProvider {
 public:
  explicit JatterProvider(AutocompleteProviderClient* client);
  JatterProvider(const JatterProvider&) = delete;
  JatterProvider& operator=(const JatterProvider&) = delete;

  // Whether `match` is an Ask Jatter row.
  static bool IsAskJatterMatch(const AutocompleteMatch& match);

  // The @jatter engine, or null if the keyword table hasn't loaded or the
  // engine is missing.
  static const TemplateURL* GetJatterEngine(
      TemplateURLService* template_url_service);

  // The Ask Jatter match for `text`, as the row shows it and every other
  // omnibox entry point opens it. `provider` may be null for entry points
  // that aren't rows. Empty if `text` is only whitespace or the @jatter engine
  // is missing.
  static std::optional<AutocompleteMatch> CreateAskJatterMatch(
      AutocompleteProvider* provider,
      std::u16string_view text,
      TemplateURLService* template_url_service);

  // What Ask Jatter asks for `typed_text` while `default_match` is the
  // default: the search the omnibox shows when the default match is a search
  // that inline-completes the typed text, as Enter would run it ("tallest
  // tree" completed to "tallest tree in the world"); otherwise the typed text.
  // The row, the shortcut and the location bar button all ask this.
  static std::u16string PromptText(std::u16string_view typed_text,
                                   const AutocompleteMatch* default_match);

  // AutocompleteProvider:
  void Start(const AutocompleteInput& input, bool minimal_changes) override;

  // For the last input: whether Ask Jatter goes above the search row, and is
  // the default match where the rules allow. False when there is no row. See
  // PrefersJatter().
  bool prefers_jatter() const { return prefers_jatter_; }

  // Called by the controller before it sorts a new result. When the last
  // default match was Ask Jatter, upstream would try to keep it as the
  // default; point it at the match Ask Jatter displaced instead, which is
  // what upstream would have kept had there been no Ask Jatter row. Placement
  // then puts Ask Jatter back on top, so the default doesn't flicker as
  // asynchronous providers report.
  void AdjustDefaultMatchToPreserve(
      std::optional<AutocompleteMatch>& default_match_to_preserve) const;

  // Called by the controller after its final sort and cull. Puts this
  // provider's row in `result`; see jatter_match_placement.h.
  void PlaceMatch(const AutocompleteInput& input, AutocompleteResult& result);

 private:
  ~JatterProvider() override;

  // Whether Ask Jatter should go above the search row for `input`, by the
  // user's setting, which the classifier decides when set to automatic.
  bool PrefersJatter(const AutocompleteInput& input) const;

  const raw_ptr<AutocompleteProviderClient> client_;
  bool prefers_jatter_ = false;
  // The default match that Ask Jatter took the place of in the last result.
  std::optional<AutocompleteMatch> displaced_default_match_;
};

#endif  // COMPONENTS_OMNIBOX_BROWSER_JATTER_JATTER_PROVIDER_H_

// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/omnibox/browser/jatter/jatter_provider.h"

#include <memory>
#include <string>

#include "components/jatter/core/jatter_features.h"
#include "components/jatter/core/jatter_prefs.h"
#include "components/jatter/core/jatter_prompt_url.h"
#include "components/jatter/core/jatter_query_classifier.h"
#include "components/omnibox/browser/autocomplete_input.h"
#include "components/omnibox/browser/autocomplete_match_classification.h"
#include "components/omnibox/browser/autocomplete_match_type.h"
#include "components/omnibox/browser/autocomplete_provider_client.h"
#include "components/omnibox/browser/autocomplete_result.h"
#include "components/omnibox/browser/jatter/jatter_match_placement.h"
#include "components/omnibox/browser/page_classification_functions.h"
#include "components/search_engines/template_url.h"
#include "components/search_engines/template_url_service.h"
#include "components/search_engines/template_url_starter_pack_data.h"
#include "third_party/metrics_proto/omnibox_input_type.pb.h"
#include "ui/base/page_transition_types.h"

namespace {

// Where upstream's ranking sees the row, before placement moves it: low, so
// that it never takes a slot from another row in upstream's cull. Placement
// sets the final relevance.
constexpr int kUnplacedRelevance = 1;

jatter::JatterQueryClassifier::InputKind ToInputKind(
    metrics::OmniboxInputType type) {
  switch (type) {
    case metrics::OmniboxInputType::URL:
      return jatter::JatterQueryClassifier::InputKind::kUrl;
    case metrics::OmniboxInputType::QUERY:
      return jatter::JatterQueryClassifier::InputKind::kQuery;
    default:
      return jatter::JatterQueryClassifier::InputKind::kUnknown;
  }
}

// Whether the omnibox shows the row for `input`.
bool ShouldShowRow(const AutocompleteInput& input,
                   TemplateURLService* template_url_service) {
  if (input.IsZeroSuggest() || input.type() == metrics::OmniboxInputType::URL) {
    return false;
  }
  if (jatter::TrimPrompt(input.text()).empty()) {
    return false;
  }

  // Searchboxes that aren't the omnibox, or that ask Google AI Mode.
  const auto page_classification = input.current_page_classification();
  if (omnibox::IsLensSearchbox(page_classification) ||
      omnibox::IsComposebox(page_classification)) {
    return false;
  }

  // The text belongs to a keyword: keyword mode, "@" while picking a starter
  // pack, or a typed keyword followed by text ("@history tea", "@jatter hi").
  if (input.in_keyword_mode() ||
      input.GetFeaturedKeywordMode() !=
          AutocompleteInput::FeaturedKeywordMode::kFalse) {
    return false;
  }
  AutocompleteInput keyword_input(input);
  return !AutocompleteInput::GetSubstitutingTemplateURLForInput(
      template_url_service, &keyword_input);
}

}  // namespace

JatterProvider::JatterProvider(AutocompleteProviderClient* client)
    : AutocompleteProvider(AutocompleteProvider::Type::kJatter), client_(client) {}

JatterProvider::~JatterProvider() = default;

// static
bool JatterProvider::IsAskJatterMatch(const AutocompleteMatch& match) {
  return match.provider &&
         match.provider->type() == AutocompleteProvider::Type::kJatter;
}

// static
const TemplateURL* JatterProvider::GetJatterEngine(
    TemplateURLService* template_url_service) {
  if (!template_url_service || !template_url_service->loaded()) {
    return nullptr;
  }
  const TemplateURL* engine = template_url_service->FindStarterPackTemplateURL(
      template_url_starter_pack_data::StarterPackId::kJatter);
  if (!engine || !engine->SupportsReplacement(
                     template_url_service->search_terms_data())) {
    return nullptr;
  }
  return engine;
}

// static
std::optional<AutocompleteMatch> JatterProvider::CreateAskJatterMatch(
    AutocompleteProvider* provider,
    std::u16string_view text,
    TemplateURLService* template_url_service) {
  const TemplateURL* engine = GetJatterEngine(template_url_service);
  const std::u16string prompt(jatter::TrimPrompt(text));
  if (!engine || prompt.empty()) {
    return std::nullopt;
  }

  AutocompleteMatch match(provider, kUnplacedRelevance, /*deletable=*/false,
                          omnibox::AutocompleteMatchType::kSearchOtherEngine);
  match.keyword = engine->keyword();
  match.contents = AutocompleteMatch::SanitizeString(prompt);
  match.contents_class = {
      ACMatchClassification(0, ACMatchClassification::NONE)};
  match.fill_into_edit = prompt;
  // The trimmed and cut prompt, so that the URL equals
  // jatter::BuildPromptUrl(text) whenever the controller rebuilds it from
  // these arguments.
  match.search_terms_args =
      std::make_unique<TemplateURLRef::SearchTermsArgs>(prompt);
  match.destination_url = GURL(engine->url_ref().ReplaceSearchTerms(
      *match.search_terms_args, template_url_service->search_terms_data()));
  // Like the search-what-you-typed row: not a keyword search, so selecting the
  // row doesn't turn on keyword mode.
  match.transition = ui::PAGE_TRANSITION_GENERATED;
  match.allowed_to_be_default_match = false;
  return match;
}

// static
std::u16string JatterProvider::PromptText(
    std::u16string_view typed_text,
    const AutocompleteMatch* default_match) {
  std::optional<std::u16string> completed =
      default_match ? jatter::InlineCompletedSearch(typed_text, *default_match)
                    : std::nullopt;
  return completed ? *std::move(completed) : std::u16string(typed_text);
}

void JatterProvider::Start(const AutocompleteInput& input,
                           bool minimal_changes) {
  matches_.clear();
  prefers_jatter_ = false;
  if (!jatter::IsOmniboxAskRowEnabled()) {
    return;
  }

  TemplateURLService* template_url_service = client_->GetTemplateURLService();
  if (!GetJatterEngine(template_url_service) ||
      !ShouldShowRow(input, template_url_service)) {
    return;
  }

  std::optional<AutocompleteMatch> match =
      CreateAskJatterMatch(this, input.text(), template_url_service);
  if (!match) {
    return;
  }
  matches_.push_back(std::move(*match));
  prefers_jatter_ = PrefersJatter(input);
}

bool JatterProvider::PrefersJatter(const AutocompleteInput& input) const {
  switch (jatter::GetOmniboxEnterDefault(client_->GetPrefs())) {
    case jatter::OmniboxEnterDefault::kSearch:
      return false;
    case jatter::OmniboxEnterDefault::kJatter:
      return true;
    case jatter::OmniboxEnterDefault::kAuto:
      break;
  }
  const jatter::JatterQueryClassifier classifier(
      jatter::JatterQueryClassifier::RulesForLocale(
          client_->GetApplicationLocale()));
  return classifier.Classify(input.text(), ToInputKind(input.type())).label ==
         jatter::JatterQueryClassifier::Label::kQuestionOrTask;
}

void JatterProvider::AdjustDefaultMatchToPreserve(
    std::optional<AutocompleteMatch>& default_match_to_preserve) const {
  if (default_match_to_preserve &&
      IsAskJatterMatch(*default_match_to_preserve)) {
    default_match_to_preserve = displaced_default_match_;
  }
}

void JatterProvider::PlaceMatch(const AutocompleteInput& input,
                                AutocompleteResult& result) {
  displaced_default_match_.reset();
  if (matches_.empty()) {
    return;
  }

  // Start() saw only the typed text. Now that the default match is known, ask
  // the search it completes, if it does.
  std::optional<AutocompleteMatch> completed;
  const std::u16string prompt =
      PromptText(input.text(), result.default_match());
  if (prompt != input.text()) {
    completed =
        CreateAskJatterMatch(this, prompt, client_->GetTemplateURLService());
  }
  displaced_default_match_ =
      jatter::PlaceAskJatterMatch(completed ? *completed : matches_.front(),
                                  prefers_jatter_, input, result);
}

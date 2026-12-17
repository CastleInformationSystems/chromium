// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// OmniboxEditModel's Ask Jatter entry points. Fork-owned; kept out of
// omnibox_edit_model.cc so the upstream file only declares them.

#include <algorithm>
#include <optional>
#include <string>
#include <utility>

#include "base/time/time.h"
#include "build/build_config.h"
#include "chrome/browser/ui/omnibox/omnibox_controller.h"
#include "chrome/browser/ui/omnibox/omnibox_edit_model.h"
#include "components/jatter/core/jatter_features.h"
#include "components/jatter/core/jatter_prompt_url.h"
#include "components/omnibox/browser/autocomplete_controller.h"
#include "components/omnibox/browser/autocomplete_match.h"
#include "components/omnibox/browser/autocomplete_provider.h"
#include "components/omnibox/browser/jatter/jatter_provider.h"
#include "components/omnibox/browser/omnibox_client.h"
#include "components/omnibox/browser/omnibox_popup_selection.h"
#include "components/search_engines/template_url.h"
#include "components/search_engines/template_url_service.h"
#include "components/search_engines/template_url_starter_pack_data.h"
#include "third_party/metrics_proto/omnibox_event.pb.h"
#include "ui/base/mojom/window_open_disposition.mojom-shared.h"
#include "url/gurl.h"

// static
bool OmniboxEditModel::IsAskJatterShortcut(bool shift,
                                           bool control,
                                           bool alt,
                                           bool command) {
#if BUILDFLAG(IS_MAC)
  return command && shift && !control && !alt;
#else
  return control && shift && !alt && !command;
#endif
}

bool OmniboxEditModel::AskJatter(base::TimeTicks match_selection_timestamp) {
  // With nothing typed or arrowed to, the omnibox shows the page URL; keep the
  // shortcut's upstream meaning there. In keyword mode the user picked an
  // engine.
  if (!jatter::IsOmniboxAskRowEnabled() ||
      (!user_input_in_progress_ && !has_temporary_text_) ||
      is_keyword_selected()) {
    return false;
  }

  // Opening needs a provider for metrics. Controllers that don't run the
  // Jatter provider don't show Ask Jatter anywhere, so the shortcut is off too.
  AutocompleteProvider* jatter_provider = nullptr;
  for (const auto& provider : autocomplete_controller()->providers()) {
    if (provider->type() == AutocompleteProvider::Type::kJatter) {
      jatter_provider = provider.get();
      break;
    }
  }
  if (!jatter_provider) {
    return false;
  }

  // The row the user arrowed to, like Ctrl+Enter's text (see AcceptInput()).
  // Otherwise what the Ask Jatter row asks: the typed text, or the search the
  // default match completes it to (`current_match_` is the default match
  // while there's no temporary text).
  const std::u16string text =
      has_temporary_text_
          ? GetText()
          : JatterProvider::PromptText(user_text_, &current_match_);
  std::optional<AutocompleteMatch> match = JatterProvider::CreateAskJatterMatch(
      jatter_provider, text, controller_->client()->GetTemplateURLService());
  if (!match) {
    return false;
  }

  OpenMatch(OmniboxPopupSelection(OmniboxPopupSelection::kNoMatch),
            *std::move(match), ui::mojom::WindowOpenDisposition::kCurrentTab,
            /*alternate_nav_url=*/GURL(), /*pasted_text=*/std::u16string(),
            match_selection_timestamp);
  return true;
}

bool OmniboxEditModel::OpenJatterForAiModeButton() {
  if (!jatter::IsOmniboxAskRowEnabled()) {
    return false;
  }
  if (AskJatter(base::TimeTicks::Now())) {
    return true;
  }
  // Nothing to ask, as on a focused omnibox with nothing typed: open Jatter,
  // as AI Mode opens its start page.
  controller_->client()->OpenUrl(GURL(jatter::kWebAppUrl));
  return true;
}

bool OmniboxEditModel::AcceptJatterKeywordForPrefix() {
  using template_url_starter_pack_data::StarterPackId;

  // "@" alone isn't a prefix of anything in particular. The whole keyword is
  // left to upstream, which also handles exact matches of other keywords.
  const std::u16string& text = input_.text();
  if (template_url_starter_pack_data::IsDisabledByJatterFeature(
          StarterPackId::kJatter) ||
      text.size() < 2 || text[0] != u'@' ||
      input_.cursor_position() != text.size()) {
    return false;
  }

  // Every engine whose keyword starts with the text must be @jatter itself,
  // so space never picks Jatter over another engine the user meant.
  TemplateURLService* service = controller_->client()->GetTemplateURLService();
  if (!service) {
    return false;
  }
  TemplateURLService::TemplateURLVector turls;
  service->AddMatchingKeywords(text, /*supports_replacement_only=*/false,
                               &turls);
  if (turls.empty() || turls[0]->keyword() == text ||
      !std::ranges::all_of(turls, [](const TemplateURL* turl) {
        return turl->starter_pack_id() == StarterPackId::kJatter;
      })) {
    return false;
  }

  // Accept @jatter's row the way upstream accepts a typed keyword's row.
  const AutocompleteResult& result = autocomplete_controller()->result();
  for (size_t i = 0; i < result.size(); ++i) {
    const AutocompleteMatch& match = result.match_at(i);
    if (match.keyword == turls[0]->keyword() &&
        AutocompleteMatch::IsStarterPackType(match.type) &&
        match.HasInstantKeyword(service)) {
      SetPopupSelection(OmniboxPopupSelection(i));
      AcceptKeyword(metrics::OmniboxEventProto::SPACE_AT_END);
      return true;
    }
  }
  return false;
}

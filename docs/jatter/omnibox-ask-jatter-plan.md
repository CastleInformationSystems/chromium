# Ask Jatter as a first-class omnibox suggestion: Stage 0 evaluation and plan

Status: Stage 0 (investigation). No code has changed. Waiting for approval before Stage 1.
Written 2026-12-07 against `jatter-m147-main` at `1d841152751a4`.

## Context

The spec asks for an "Ask Jatter" suggestion next to the verbatim search row on desktop, Android and iOS. It includes a local question classifier, a "Default for Enter" pref, a desktop shortcut, an `@jatter` keyword, and one shared code path for every entry point.

Reading the spec against the code showed several premises that don't hold. They change the design, so section 1 corrects them before the plan.

Paths are relative to `src/` unless they start with `beacon_development/` (the Jatter web app repo).

---

## 1. Findings that change the spec

**F1. Nothing in the fork overrides AI Mode to open Jatter.**
- I checked `jatter-m147-main`, every `origin/jatter-m147-*` branch, and `origin/jatter-m143-final`. The fork diff has no hits in AI Mode, composebox, Fusebox or autocomplete code.
- Today the desktop AI Mode button and the mobile "+" still go to **Google** AI Mode (`GetUrlForAim`, `components/search_engines/util.cc:876`).
- They only appear when Google is the default engine and Google's eligibility server says yes (`aim_eligibility_service.cc:460-492`).
- The only existing "Jatter + prompt" destination is `jatter::kAppPromptUrl` = `https://<host>/prompt?q=`. That becomes the destination to reuse.

**F2. That prompt URL is built three times, with bugs.**
- `chrome/browser/ui/views/rag_ingestion/rag_ingestion_bubble_view.cc:404-442` and `chrome/browser/ui/android/rag_ingestion/rag_ingestion_controller_android.cc:122-146` escape first and then cut at 512 bytes, which can split a `%XX` sequence.
- `ios/chrome/browser/browser_view/ui_bundled/browser_coordinator.mm:5719-5735` has the same cut, and also:
  - produces `//prompt`, because `kAppUrl` already ends in `/`;
  - leaves `&`, `=` and `+` unescaped (`URLQueryAllowedCharacterSet`).

**F3. The web app's `/prompt` route** (`beacon_development/lib/app_router.dart:145, 368-455`):

> **Corrected 2026-12-08: this finding read the wrong app.** `lib/` is the Flutter app, which no environment serves any more. Development, staging and production (`chat.jatter.ai`) serve the React app in `webapp/` (cutover to staging and production approved 2026-11-10; checked 2026-12-08). Its `/prompt` (`webapp/src/platform/prompt/`) decodes `q` once (MIGRATION.md D4), so `%` works (its test turns `%2550` into "%50"). It replaces `/prompt` in the history with the new chat (D22), so Back doesn't start a second chat. Signed-out and incognito users get an anonymous session first (`webapp/src/app/session.ts`), so the prompt still becomes a chat. It keeps 512 UTF-16 code units, the same limit `jatter::BuildPromptUrl` applies. No web fix is needed. The bullets below describe Flutter only.

- It is wrapped in `_whenSignedIn`, so it needs a session.
- It calls `Uri.decodeComponent` on `queryParameters['q']`, which is **already decoded**. Any prompt containing `%` ("what is 15% of 200") throws and shows an error. **Web fix needed before ship**; don't work around it in the browser.
- It creates a new chat on every load. Check whether Back returns to `/prompt?q=` and creates a duplicate chat.
- It truncates to 512 characters itself.

**F4. Jatter builds apply `testing/variations/fieldtrial_testing_config.json` by default.**
- The builds are not Chrome-branded and have no variations server (`variations_field_trial_creator.cc:135-147`).
- In practice this means:
  - Android Fusebox "+" is on (`OmniboxMultimodalInput`).
  - `AndroidBottomToolbarV2` is on with `force_bottom_for_focused_omnibox=true`, but not `reverse_order_suggestions_list`.
  - Android `OmniboxSiteSearch` is on.
  - The iOS composebox is on (`ComposeboxIOS` + `ComposeboxForceTop`).
- A `base::Feature` kill switch **cannot be flipped remotely**. Only a rebuild, `--disable-features`, or a chrome://flags entry turns it off.

**F5. Desktop keys: no conflict-free option in the spec.**
- All 16 Ctrl/Alt/Shift/Cmd+Enter combinations already have a meaning (`omnibox_view_views.cc:2061-2117`):
  - Shift+Enter opens a new window.
  - Ctrl+Enter accepts the typed text with www./.com added, ignoring the selected row.
  - Mac Cmd+Shift+↩ opens a new foreground tab.
- Tab is always consumed while the popup is open. It steps through rows and states and wraps, and it enters keyword mode (`omnibox_edit_model.cc:1315-1337`, `omnibox_popup_selection.cc:82-148`). "Tab when nothing else applies" never happens.

**F6. Starter packs (`@history`, `@gemini`, …) only appear on desktop.**
- Android and iOS have no FeaturedSearch provider. Android has Keyword plus a site-search chip only because of F4.
- On mobile, `@jatter foo` will still work once an `@jatter` search engine exists, because SearchProvider substitutes exact keywords (`search_provider.cc:271-286`).
- (Stage 6, checked in code.) No mobile omnibox surface shows starter packs at all:
  - Android drops `STARTER_PACK` rows in its grouping sections.
  - Android's site-search chip skips starter-pack engines (`autocomplete_controller.cc` `UpdateAssociatedKeywords`).
  - KeywordProvider runs on Android only with `OmniboxSiteSearch`.
  - Neither platform has a keyword mode.

  The one mobile list that shows them is Android's Settings › Search engine › Site search page.

**F7. Mobile placement.** Both platforms put the default match (index 0) nearest the input. Exceptions:
- **Android with a bottom toolbar** (the F4 state): the list is not reversed, so index 0 sits at the top of the screen, farthest from the input (`OmniboxSuggestionsDropdown.java:108-112, 503-512`).
- **iOS composebox with the input at the bottom.**

  Two smaller points:
- Typed input on Android goes through grouping sections (`AndroidNonZPSSection`, `autocomplete_grouper_sections.cc:180-228`).
- `STARTER_PACK`-type matches are dropped on Android.

**F8. Layering.**
- `components/` can't include `chrome/browser/jatter/jatter_environment.h` or its iOS copy.
- Any target that includes that header without depending on `//chrome/browser/jatter` silently gets **production** URLs (the `JATTER_*_MODE` defines come from a public config).
- `build/config/jatter_args.gni` already exposes `jatter_app_host` per environment.

**F9. Incognito (surprising).**
- Desktop `browser_navigator.cc:523` and Android (global `UrlConstants.NTP_URL`) rewrite the incognito NTP to the Jatter app. iOS deliberately doesn't (`jatter_url_rewriter.mm:10-13`).
- In incognito the web app has its own empty storage, so it is signed out. `JatterAuthorizationImpl` and the Firebase client do nothing for incognito profiles (`jatter_authorization_impl.cc:47-53`).
- So Ask Jatter from incognito opens a signed-out Jatter. It's unverified whether the prompt survives sign-in.
- The prompt reaches Jatter's servers, the same way a search reaches Google. The browser keeps nothing from incognito.

**F10. Conventions.**
- The fork has no `base::Feature`; everything is gated by build environment.
- Fork patch markers are inconsistent: `// --- JATTER: … ---`, `// --- JATTER FIX START/END ---`, `// [JATTER INJECTION]`, `// Jatter`.
- Strings are often hard-coded English (`ai_page.html`, `jatter_ai_preferences.xml`).

**F11. Popup.**
- The desktop default is the Views popup (`kWebUIOmniboxPopup` is off).
- WebUI searchboxes `NOTREACHED()` on an unmapped icon (`searchbox_handler.cc:497-633`), so a new icon needs a mapping there too.

**Seen in passing (out of scope, worth a ticket):**
- `chrome/browser/search/search.cc:316` returns `GURL(jatter::kAppHost)`, which has no scheme and is therefore an invalid URL.
- The hosts are hard-coded in `components/omnibox/browser/location_bar_model_impl.cc:55-309`.

---

## 2. Decisions

| Topic | Decision |
|---|---|
| Destination | `https://<host>/prompt?q=<prompt>`. The URL is built in one place in `components/` (section 3). |
| Upstream AI Mode (R5) | **Reroute desktop, hide mobile** (decided 2026-12-07). The desktop AI Mode button becomes "Ask Jatter" on the shared path and is shown without Google eligibility. Android Fusebox and the iOS composebox are turned off under the feature. |
| Shortcut (R4) | **Ctrl+Shift+Enter on Windows, Cmd+Shift+↩ on Mac** (decided 2026-12-07). Replaced behaviour: Windows "new window + www./.com"; Mac "new foreground tab" (Option+↩ still does that). Keep the UMA modifier bucket logging. Release notes must say so. |
| Row label | **"\<input\> – Ask Jatter"** (decided 2026-12-07). Native search-row layout; mobile shows the title as the input and the subtitle as "Ask Jatter". This deviates from the spec's literal "Ask Jatter: \<input\>". |
| Match type | **No new `AutocompleteMatchType`.** A new type touches 10–12 files, `third_party/metrics_proto`, two `static_assert`s and a type integer persisted in the Shortcuts DB, and conflicts on every rebase. Instead: type `SEARCH_OTHER_ENGINE` with `keyword` = the `@jatter` engine, identified by a new provider type. This is how "@gemini" rows ("… – Ask Gemini") already work. |
| Settings location (R3) | Desktop: chrome://settings/ai, Jatter section. It is always shown (`settings_ui.cc:643`) and already holds the Jatter toggle. Android: `JatterAiPreferenceFragment` (Address bar settings are hidden on tablets). iOS: `jatter_ai_settings_table_view_controller`. |
| Classifier callers | Leave `TYPE_JATTER` out of `AutocompleteClassifier`, so paste-and-go and drag-and-drop text keep upstream behaviour. Edge case: Android Enter before results arrive falls back to search (open question 3). |
| Keyword mode | No Ask Jatter row while any keyword mode is active. Starter-pack scopes already suppress unknown providers (`autocomplete_controller.cc:~1119-1180`). |

---

## 3. Architecture

**New fork-owned component `components/jatter/core/`**, modelled on `components/rag_ingestion/core` (standalone `jatter_core_unittests` that builds in seconds):
- A generated header (`jatter_buildflags.h`) with `JATTER_APP_HOST`, `JATTER_WEB_APP_URL` and `JATTER_PROMPT_URL_TEMPLATE`, all taken from `jatter_args.gni`. It is a generated header, not a public define, so a missing dependency fails to compile instead of falling back to production (F8).
- `jatter_prompt_url.{h,cc}` (namespace `jatter`):
  - Compile-time constants `kWebAppHost`, `kWebAppUrl` (`https://<host>/`) and `kPromptUrlTemplate` (`https://<host>/prompt?q={searchTerms}`), so the static starter-pack table can use them. `static_assert`s check that the three flags agree.
  - `TrimPrompt(text)`: trim, then cut the **raw** text to 512 UTF-16 code units (the web app counts Dart `String.length`) without splitting a surrogate pair.
  - `GURL BuildPromptUrl(std::u16string_view prompt)`: `TrimPrompt`, then `base::EscapeQueryParamValue(…, /*use_plus=*/true)` into the template.
  - `IsPromptUrl(const GURL&)`, used by placement and the shortcuts filter.
- `jatter_features.{h,cc}`: `kJatterOmniboxAskRow` (disabled by default) and its `keyword_enabled` param (default true). It lives here, not in the omnibox, because `components/search_engines` checks it too and can't depend on the omnibox.
- `jatter_query_classifier.{h,cc}`:
  - `Classify(text, InputKind)` returns `QUESTION_OR_TASK` or `SEARCH_OR_NAVIGATION`.
  - It is pure, with no omnibox dependency; the provider maps `metrics::OmniboxInputType` to `InputKind`, which reuses upstream URL parsing ("how.com" is URL; "what is example.com" is QUERY).
  - All rules live in one `kEnglishRules` table: question words, task phrases, `?`, ≥6 words. A `RulesForLocale()` function marks where other languages go.
  - No logging and no persistence.

**Omnibox (`components/omnibox/browser/jatter/`, fork-owned files added to the omnibox `BUILD.gn`):**
- The feature itself is in `components/jatter/core/jatter_features.h` (see above). chrome://flags entries (`chrome/browser/about_flags.cc`, `ios/chrome/browser/flags/about_flags.mm`) come with the UI in Stages 3–4, since there is no remote kill (F4).
- `jatter_omnibox_prefs.{h,cc}`: int pref `jatter.omnibox.enter_default` {0 Auto, 1 Search, 2 Jatter} plus `RegisterProfilePrefs`. iOS doesn't call `omnibox::RegisterProfilePrefs` in production, so it is registered explicitly on each platform.
- `jatter_provider.{h,cc}` (`TYPE_JATTER = 1 << 30`, kept far from upstream's bit growth):
  - Synchronous, one match.
  - Hidden when the feature is off, for blank input, zero-suggest, `OmniboxInputType::URL`, keyword mode, `@`-prefixed input (picking a starter pack), input that starts with a substituting keyword (`@history tea`, `@jatter hi`), composebox/Lens page classifications, and when the `@jatter` engine isn't loaded.
  - Builds the match by hand: `SEARCH_OTHER_ENGINE`, `keyword` = `@jatter`, `search_terms_args` = `TrimPrompt(text)`, `destination_url` from the TemplateURL (equal to `BuildPromptUrl`), transition `GENERATED` (so selecting it doesn't enter keyword mode), `allowed_to_be_default_match=false`. `BaseSearchProvider::CreateSearchSuggestion` needs a `SuggestResult` and adds nothing we need.
  - Classifies the text and keeps `prefers_jatter()`. Stage 5 adds the pref here, so the controller hook doesn't change.
  - Static `CreateAskJatterMatch(provider, text, template_url_service)` and `IsAskJatterMatch(match)` for the other entry points and the UI.
- `jatter_match_placement.{h,cc}`: `PlaceAskJatterMatch`, run by the provider's `PlaceMatch()` right after the final `internal_result_.SortAndCull(…)` in `AutocompleteController::UpdateResult`. It:
  1. Takes out our row and other rows whose destination is a Jatter prompt URL (history and shortcut echoes), except the default match. That makes deduplication deterministic.
  2. Re-inserts our row even if upstream culled it. Then the list mustn't grow: if our row had been culled, the last row that is neither the default nor the verbatim row goes.
  3. **Hard rules (R2).** Jatter may be the default only if `prefers_jatter`, upstream's default is the verbatim search row (`SEARCH_WHAT_YOU_TYPED`, no `inline_autocompletion`, not a `KEYWORD` transition), and the input isn't in keyword mode. So it never replaces a URL or navigation what-you-typed default.
  4. Positions the row: Jatter at index 0 and verbatim at index 1 when it is the default. Otherwise directly above (`prefers_jatter`) or below the verbatim row, never above the default; with no verbatim row, directly below the default. *(Changed 2026-12-17: when the default is a search that inline-completes the input, the row asks that completed search and goes directly below it. See "Inline-completed searches" at the end.)*
  5. Sets relevance to verbatim ± 1 and copies the verbatim row's `suggestion_group_id` (Android groups typed input).
- **Default stability across passes.** Upstream keeps the last default match on async passes (`default_match_to_preserve`). When that was Ask Jatter, `JatterProvider::AdjustDefaultMatchToPreserve()` points it at the verbatim row Jatter displaced. Upstream then keeps the verbatim row, as it would without Jatter, and placement puts Jatter back on top. Without this, a late inline autocompletion would take the default from under the user.
- Upstream touches, each one marked:
  - `autocomplete_provider.{h,cc}`: enum, `TypeToString`, and the proto mapping to `UNKNOWN_PROVIDER`, so no proto edit.
  - `autocomplete_controller.{h,cc}`: a `jatter_provider_` member, construct the provider, and two hooks in `UpdateResult`.
  - `autocomplete_classifier.cc`, plus a mask in the two classifier factories.
  - `shortcuts_backend.cc`: don't store shortcuts to Jatter prompt URLs while the feature is on, following the AI Mode precedent.

**The `@jatter` engine (data in Stage 2, user-facing parts in Stage 6):**
- `template_url_starter_pack_data.{h,cc}`: `kJatter = 100`, a **high reserved ID**. `kMaxStarterPackId` (now 101) is only an upper bound: the sync filter (`template_url_service.cc`) and one browser test loop, which gives unknown IDs a generic icon. URLs from `jatter::kPromptUrlTemplate` and `kWebAppUrl`; type `SEARCH_ENGINE_OTHER`. Strings in `components/jatter_omnibox_strings.grdp` ("Jatter", keyword "jatter", not translated).
- `kCurrentDataVersion` = upstream version + 1 (14), with a comment requiring it to be recomputed on every rebase. A unit test fails if it drops to upstream's 13.
- Add Jatter to `TemplateURL::is_ask_type()`. Our row then gets the "Ask Jatter" description automatically from `UpdateKeywordDescriptions`, and keyword mode reads "Ask Jatter".
- **Off switch for the keyword.** Starter-pack data merges only when the data version changes, so `@jatter` stays in every profile's keyword table whatever the flags say. `template_url_starter_pack_data::IsDisabledByJatterFeature(id)` is true for `kJatter` while the feature or its `keyword_enabled` param is off. Every place that offers or substitutes a keyword checks it: `KeywordProvider` (both the substitution and the match list), `AutocompleteInput::GetSubstitutingTemplateURLForInput`, `FeaturedSearchProvider`'s `@` list, the desktop settings table, and (from Stage 6) Android's Site search settings page. iOS settings and Android's main engine list leave starter packs out. (Corrected in Stage 6: this used to say Android settings hide them; the Site search page lists them.)

**One shared path (R5):**
- Every omnibox entry point (the row, `@jatter`, the shortcut, the desktop button) produces the same `AutocompleteMatch` and opens it with `OmniboxEditModel::OpenMatch`. That way history, transition type and metrics are identical.
- Non-omnibox callers (the RAG bubble and sheets) call `jatter::BuildPromptUrl`.
- A unit test asserts that `jatter::BuildPromptUrl(x)` equals the `@jatter` TemplateURL substitution for a table of inputs.
- `kAppPromptUrl` is deleted from both `jatter_environment.h` files.

**Patch convention (new; repo-wide grep `git grep -n "JATTER(omnibox-ask)"`):**
- Upstream edits are wrapped in `// --- JATTER(omnibox-ask): <why> ---` … `// --- JATTER END ---`. Single lines get a trailing `// JATTER(omnibox-ask)`.
- New logic goes in fork-owned files only.
- Strings:
  - C++, iOS and WebUI strings go in a new `components/jatter_omnibox_strings.grdp`, included from `components/components_strings.grd`.
  - Desktop settings strings go in `chrome/app/settings_strings.grdp`.
  - Android strings go in `android_chrome_strings.grd`.

---

## 4. Stages

**Each stage ends with a report: files changed, manual steps per platform, test results, deviations.**

**Stage 1: Foundation and classifier**
- Build `components/jatter/core/`: the generated host header, `jatter::BuildPromptUrl`, `JatterQueryClassifier`. **Done 2026-12-07** (see the Stage 1 report below).
- Tests, table-driven:
  - Questions, task phrases, `?`, 6-word boundary.
  - Keywords; URL-kind input; "how.com" (URL), "what is example.com" (QUERY → question).
  - Unicode, whitespace, emoji.
  - The 512-code-point cut, `%`, `&`, `+`, and surrogate pairs.
- Run: `autoninja -C out/staging_debug jatter_core_unittests && out/staging_debug/jatter_core_unittests`.

**Stage 2: Provider, `@jatter` engine data, placement, kill switch**
- Includes the section 3 omnibox work and the starter-pack data. Until Stage 5 the provider behaves as if the Enter-default pref were Auto.
- `components_unittests`:
  - `JatterProviderTest`, modelled on `featured_search_provider_unittest.cc:85-120` with `FakeAutocompleteProviderClient`.
  - `JatterMatchPlacementTest`, modelled on `autocomplete_controller_unittest.cc` (`FakeAutocompleteController` and fake providers emitting verbatim, inline-autocompleted HistoryURL, `URL_WHAT_YOU_TYPED`, and keyword matches). It covers:
    - ordering for each pref and classifier result;
    - the default match under each hard rule;
    - surviving a full 8- or 10-row cull;
    - deduplication against history rows for the same prompt;
    - default stability across sync and async passes;
    - Android grouping.
- Starter-pack merge tests: `chrome/browser/search_engines/template_url_service_unittest.cc` (pattern at `:1473`), via `unit_tests`. **Done 2026-12-07** in `components_unittests` instead (see the Stage 2 report below).

**Stage 3: Desktop UI** (**done 2026-12-07**; see the Stage 3 report below for what changed from this plan)
- Icon: a placeholder `components/omnibox/browser/vector_icons/jatter.icon` (copied from `rag_ingestion.icon`), a branch in `AutocompleteMatch::GetVectorIcon` for `kJatter`, and a WebUI `searchbox_handler.cc` mapping with an SVG.
- Shortcut: in `OmniboxViewViews::HandleKeyEvent`, intercept Ctrl+Shift+Enter (Windows) or Cmd+Shift+↩ (Mac) after the modifier metric is logged. It opens Jatter in the current tab with the text the omnibox shows: the typed text, or the row the user arrowed to (as Ctrl+Enter does), never inline autocompletion. *(Changed 2026-12-17: a search's inline completion now counts, as in the row; a URL's still doesn't. See "Inline-completed searches" at the end.)*
- Check the accessibility label for the row.
- chrome://flags entry for `kJatterOmniboxAskRow`, with a "without @jatter" variation.
- Tests:
  - `browser_tests`: a fork-owned `jatter_omnibox_browsertest.cc`, sending key events to the omnibox view directly (no `SendKeyPressSync`, which times out on Mac).
  - `components_unittests`: the icon and the accessibility label.
- Manual: the Jatter.app run recipe, typing questions, keywords, URLs and inline-completing hosts; arrows, mouse, Enter, the shortcut, and incognito.

**Stage 4: Android and iOS UI** (**iOS done 2026-12-07; Android written but not compiled**; see the Stage 4 report below)
- Android:
  - Pass an `isJatterAsk` flag through JNI (`components/omnibox/browser/autocomplete_match_android.cc` and `AutocompleteMatch.java`).
  - Add a `JatterSuggestionProcessor` registered before `BasicSuggestionProcessor` (`DropdownItemViewInfoListBuilder.java:101-122`).
  - Copy the icon into the omnibox module's resources.
  - Reverse the list when the toolbar is at the bottom while the feature is on (`OmniboxSuggestionsDropdown.java:505`, `DropdownItemViewInfoListBuilder.java:253`).
- iOS:
  - Add `OmniboxSuggestionIconType::kJatter` (`omnibox_suggestion_icon_util.{h,mm}`, `simple_omnibox_icon.mm`, `omnibox_icon_formatter.mm`), using `jatter_brand_icon`.
  - Disable the composebox under the feature in `IsComposeboxIOSEnabled()` (`features.mm`), which `composebox_availability.mm` and every other composebox entry point check. Under the hide-mobile decision this goes back to the classic omnibox, which moves to the top when focused, so row 0 sits under the input.
- Tests:
  - Android Robolectric tests for the processor and the reversal.
  - `ios_chrome_unittests` for the icon formatter and match formatter.
- **Android cannot be compiled on this Mac** (no Android `out/`; Chromium for Android builds on Linux). Stage 4 Android needs a Linux build host.

**Stage 5: "Default for Enter" pref and settings** (**desktop and iOS done 2026-12-07; Android written but not compiled**; see the Stage 5 report below)
- Register the pref:
  - `chrome/browser/prefs/browser_prefs.cc` and `ios/chrome/browser/shared/model/prefs/browser_prefs.mm`.
  - Generate the Java `Pref` constant (`chrome/browser/preferences/BUILD.gn`).
  - Add it to the settings_private allowlist (`prefs_util.cc`).
- UI:
  - Desktop: a radio group in `ai_page.html`, following `on_startup_page.html:5-36`; strings via `settings_localized_strings_provider.cc`.
  - Android: a list preference in `JatterAiPreferenceFragment` using `UserPrefs`.
  - iOS: a section in the Jatter AI settings with three checkmark rows (not a detail row and subpage; see the Stage 5 report).
- The provider reads the pref (it decides `prefers_jatter()`; placement is unchanged).
- Tests: settings WebUI browser test, Android junit, iOS unit, and placement tests for each value.

**Stage 6: `@jatter` user experience** (**done 2026-12-07 on desktop and iOS; the Android settings change is not compiled**; see the Stage 6 report below)
- Desktop: show the entry in the `@` list, gated by the feature param, in `featured_search_provider.cc:300-327` and `template_url_table_model.cc:46-64` (done in Stage 2). Also add the placeholder text and the keyword chip icon.
- "@j"+space. Upstream enters keyword mode only on full keyword + space, Tab, or selecting the row, so this needs a small patch to `OnSpacePressed`.
- Mobile: check that `@jatter foo` resolves through SearchProvider on iOS and Android. (The Android site-search chip skips starter packs, so it isn't involved.)
- Tests: `featured_search_provider_unittest.cc`, Jatter provider tests, and the desktop browser test. `unit_tests` (`omnibox_edit_model_unittest.cc`) isn't built here.

**Stage 7: Unify entry points** (**done 2026-12-07 on desktop and iOS, and the feature is on by default since the follow-up on the same day; Android written but not compiled**; see the Stage 7 report and the "On by default" addendum below)
- Desktop AI Mode button:
  - `ai_mode_page_action_controller.cc:82-134` and the legacy `ai_mode_page_action_icon_view.cc`: show it without `IsAimEligible`.
  - `browser_actions.cc:~1190-1227`: Jatter label and icon.
  - `OmniboxEditModel::OpenAiMode` (`:763-832`): open the shared match.
  - Check whether `FOCUSED_BUTTON_AIM` in `omnibox_popup_selection.cc:203-232` is eligibility-gated.
- Hide Android Fusebox under the feature (`LocationBarCoordinator.java:267-283`).
- Move the three RAG prompt builders to `jatter::BuildPromptUrl` and delete `kAppPromptUrl`.
- Turn `kJatterOmniboxAskRow` on by default.
- Tests:
  - `ai_mode_page_action_controller_interactive_uitest.cc` pattern.
  - `RagIngestionBrowserTest`.
  - Builder equality test.

---

## 5. Risks

- **Web dependencies (F3):** none left; the React app already handles `%`, Back, and signed-out users (see the correction under F3). Still unchecked: whether a chat an anonymous session starts carries over when the person signs in.
- **Default flip on async passes.** HistoryURL inline autocompletion can arrive asynchronously, after Jatter became the default. Placement must respect upstream's `default_match_to_preserve`. Covered by Stage 2 tests.
- **Auto mode changes Enter for existing users.** Questions and 6-word queries go to Jatter. Consider a one-time hint.
- **Starter-pack rebases.** The data version has to be recomputed on each rebase. The engine URL is stored in each profile's keywords DB, so switching build environment on one profile only refreshes after a version bump.
- **Mac Cmd+Shift+↩ is a behaviour change.** It needs release notes. The feature flag reverts it.
- **History.** Prompts land in history as `/prompt?q=` URLs, like Google searches do. The placement filter keeps them from showing up as URL rows.
- **No remote kill switch** (F4). Optionally add Firebase Remote Config later.

## 6. Open questions

1. ~~Will the web team fix `decodeComponent`, use replace-navigation after creating the chat, and keep the prompt through sign-in, including in incognito?~~ **Answered 2026-12-08: nothing to fix.** The live web app is React, which already decodes once, replaces the history entry, and signs signed-out users in anonymously (see the correction under F3).
2. ~~Should incognito keep opening Jatter in the incognito tab (spec), given F9? Desktop and Android incognito NTPs already load Jatter; iOS doesn't.~~ **Answered 2026-12-08: keep it as built.** Ask Jatter works in incognito and opens the web app in the incognito tab. Incognito is never signed in to Jatter, so the web app runs a throwaway anonymous session: the chat isn't in the user's account, and the browser keeps nothing, but the prompt and chat reach Jatter's servers under that anonymous account. The end-to-end anonymous flow hasn't been watched by hand.
3. ~~Should paste-and-go or drag-and-drop of question text go to Jatter? (Current plan: no.)~~ **Answered 2026-12-08: no.** "Paste and search" and dropped text keep going to the search engine, so the menu label stays accurate; only typed text follows the "Pressing Enter in the address bar" setting. Revisit if users ask.
4. ~~`kJatterOmniboxAskRow`: on by default when Stage 7 lands, or later?~~ **Answered 2026-12-07: on by default now** (see "On by default" in section 8).
5. ~~Is a Firebase Remote Config kill switch needed, or are chrome://flags and a rebuild enough?~~ **Answered 2026-12-08: flags and a release are enough.** For one user: chrome://flags › "Ask Jatter in the omnibox" › Disabled, or Settings › "Pressing Enter in the address bar" › Search. For everyone: flip `FEATURE_ENABLED_BY_DEFAULT` in `components/jatter/core/jatter_features.cc` and ship. If remote control is wanted later, build it fork-wide rather than for this feature.
6. ~~Does "don't persist input text" cover what the browser itself keeps, namely history and the action predictor's table, both of which store the prompt URL? See the Stage 3 report.~~ **Answered 2026-12-08: no; treat Ask Jatter like a search.** The rule covers Jatter's own code (classifier and provider), which logs and stores nothing. In a regular profile the browser keeps, as for any search:
   - the `/prompt?q=` visit in history (the web app then replaces it with the chat page, an ordinary visit);
   - the prompt text in history's search-terms table, filed under `@jatter` by `TemplateURLService` (upstream skips only AI Mode there);
   - the typed text with the prompt URL in `AutocompleteActionPredictor`'s table (pruned by its 14-day rule and size cap).

   Clear browsing data › History removes all three; incognito writes none. Already excluded: the shortcuts database, history URL rows in the dropdown, the fork's RAG page learning (skips Jatter's host on every platform) and Jatter analytics (navigation events carry no URL).
7. ~~The desktop Ask Jatter button with nothing typed: open Jatter's home page (Stage 7), or hide the button until something is typed?~~ **Answered 2026-12-07: keep opening Jatter's home page.**
8. ~~An arrowed-to URL suggestion: send it as the prompt (Stage 7, for the button and the shortcut), or open Jatter without it, as upstream AI Mode does for privacy?~~ **Answered 2026-12-07: keep sending it as the prompt.**

## 7. Verification (whole feature)

- Unit tests:
  - `jatter_core_unittests`.
  - `components_unittests --gtest_filter='Jatter*:AutocompleteResult*:AutocompleteController*:FeaturedSearch*'`.
  - `unit_tests --gtest_filter='OmniboxEditModel*:TemplateURLService*'`.
- Desktop browser tests: `browser_tests --gtest_filter='OmniboxPopupViewViews*:Jatter*'` (sandbox off, `--test-launcher-jobs=4`) and the `interactive_ui_tests` omnibox suites.
- iOS: build `ios_chrome_unittests` in `out/ios_sim_staging_debug` and run it with `iossim`.
- Android: junit and instrumentation tests on a Linux build host.
- Manual, on each platform, with the feature on and then off:
  - Inputs: "why is the sky blue", "weather", "example.com", "how.com", "what is example.com", "15% of 200", `@jatter hi`, an inline-autocompleting host, incognito.
  - Check: the row's position (top and bottom toolbar), the default match, Enter, the shortcut, the desktop button, and the resulting `/prompt?q=` URL.

---

## 8. Stage reports

### Stage 1: foundation and classifier (2026-12-07, branch `jatter-m147-omnibox-ask-jatter`, uncommitted)

**Files**
- New: `components/jatter/core/` with `BUILD.gn`, `DEPS`, `jatter_prompt_url.{h,cc}`, `jatter_query_classifier.{h,cc}`, and a unit test for each.
- Upstream: `BUILD.gn` (root). One marked entry adds `//components/jatter/core:jatter_core_unittests` to `gn_all`. Without it GN never loads the new `BUILD.gn`, because nothing depends on it until Stage 2.

**Tests**
- `jatter_core_unittests`: 20/20 on Mac (`out/staging_debug`) and 20/20 in the iOS 27 simulator (`out/ios_sim_staging_debug`).
- `gn check` and checkdeps pass.
- Mutation check: changing the 6-word threshold, or the surrogate-pair guard, makes the matching tests fail.
- Run: `autoninja -C out/staging_debug jatter_core_unittests && out/staging_debug/jatter_core_unittests`.

**Manual verification:** nothing user-visible yet; Stage 1 has no UI and no callers.

**Deviations from the spec and plan**
- Names: `jatter::BuildPromptUrl`, `jatter::GetPromptUrlTemplate`, plus `GetAppHost` and `IsPromptUrl`. The last two were added now for Stage 2's history filter.
- The 512 limit counts UTF-16 code units, because that's what the web app's Dart `String.length` counts. A cut never leaves half a surrogate pair.
- The classifier takes the omnibox's own input type instead of re-parsing URLs, so "how.com" is a URL exactly when the omnibox would navigate to it.
- Classifier rules beyond the spec, all in the lists at the top of `jatter_query_classifier.cc`:
  - Question words ("what", "how") need at least 1 more word, so "who" alone stays a search.
  - Auxiliary verbs ("is", "can", "does") need at least 2 more words, so "can opener" stays a search.
  - "will", "may", "must", "might", "shall" and "am" are left out ("will smith movies").
  - Leading "please"/"pls" is skipped.
  - Question marks: ASCII, fullwidth and Arabic.
  - A single word containing `.`, `/` or `:` is a navigation, even when the omnibox calls it a query ("node.js").
  - Task phrases must start the text and be followed by a word.
- Not done yet: the equality test between the prompt builder and the `@jatter` TemplateURL. It needs the engine, which comes in Stage 2.

**Known heuristic misses (tunable in the word lists):**
- Classified as questions or tasks but probably searches: "do not disturb", "have i been pwned", "plan b".
- Text without spaces (Chinese, Japanese) never reaches the 6-word rule; only a question mark marks it.

### Stage 2: provider, `@jatter` engine, placement, kill switch (2026-12-07, same branch, uncommitted)

**Files**
- New, fork-owned:
  - `components/jatter/core/jatter_features.{h,cc}`: `kJatterOmniboxAskRow` (off by default) and its `keyword_enabled` param (default true).
  - `components/omnibox/browser/jatter/`: `jatter_provider.{h,cc}`, `jatter_match_placement.{h,cc}`, and three unit test files.
  - `components/jatter_omnibox_strings.grdp`: the engine's name and keyword, not translated.
- Changed in `components/jatter/core` (Stage 1 code): the build flags now also carry the web-app URL and the prompt-URL template, exposed as the constants `kWebAppHost`, `kWebAppUrl` and `kPromptUrlTemplate`. `TrimPrompt()` was split out of `BuildPromptUrl()`. `GetAppHost()` and `GetPromptUrlTemplate()` are gone.
- Upstream, each change marked `JATTER(omnibox-ask)` (about 160 added lines over 24 files):
  - `components/omnibox/browser/`:
    - `autocomplete_provider.{h,cc}`: `TYPE_JATTER`.
    - `autocomplete_controller.{h,cc}`: a member, construction, and two hooks in `UpdateResult`.
    - `autocomplete_classifier.cc`.
    - `autocomplete_input.cc` and `keyword_provider.cc`: `@jatter` gates.
    - `featured_search_provider.cc`: gate and relevance.
    - `shortcuts_backend.cc`.
    - `BUILD.gn` and `DEPS`.
  - `components/search_engines/`: `template_url_starter_pack_data.{h,cc}` (`kJatter = 100`, data version 14, `IsDisabledByJatterFeature`), `template_url.h` (`is_ask_type`), `BUILD.gn` and `DEPS`.
  - `components/components_strings.grd`, plus `components_strings.grd.gritdeps`. The latter is a generated list that grit compares line by line, so it carries no marker.
  - `chrome/browser/autocomplete/autocomplete_classifier_factory.cc` and `ios/chrome/browser/autocomplete/model/autocomplete_classifier_factory.cc`: leave out `TYPE_JATTER`.
  - `chrome/browser/ui/search_engines/template_url_table_model.cc`: `@jatter` gate.
  - Tests:
    - `components/omnibox/browser/fake_autocomplete_controller.h`: one `using` line.
    - `featured_search_provider_unittest.cc`: the relevance-order test turns the feature on and expects `@jatter` first.
    - `chrome/browser/search_engines/template_url_service_unittest.cc`: 7 starter-pack engines, not 6.

**Tests**
- `components_unittests --gtest_filter='Jatter*'`: 34/34 on Mac.
  - `JatterMatchPlacementTest` (13): ordering both ways; the default match under each hard rule (inline autocompletion, URL-what-you-typed, keyword transition, keyword mode); coming back after a full 8-row cull without lengthening the list, never at the cost of the search row; history echoes removed except as the default; no search row; the only row; group copying.
  - `JatterProviderTest` and its feature-off / keyword-off variants (14):
    - the match fields;
    - which inputs prefer Jatter;
    - when the row is hidden: URLs (including `localhost:3000`), zero-suggest, blank input, `@`, `@jat`, `@history tea`, `@jatter hi`, keyword mode, composebox, Lens, no engine;
    - shown in incognito;
    - the URL equals `BuildPromptUrl` (and the controller's rebuild from `search_terms_args`) for `%`, `&=+#`, non-ASCII, emoji, padding and a 562-character prompt;
    - the engine's keyword, name, URL, `is_ask_type` and "Ask Jatter";
    - `@jatter` substitutes only while the feature and its param are on.
  - `JatterControllerTest` (4), through `FakeAutocompleteController`:
    - a question is the default, labelled "Ask Jatter", opening the prompt URL;
    - a search keeps the default with Ask Jatter below;
    - an inline autocompletion keeps the default;
    - **the default stays on Ask Jatter when a higher-scoring inline match arrives on a later async pass.**
  - `JatterStarterPackTest` (3): data version above upstream's 13; the ID is unique and below `kMaxStarterPackId`; a profile with upstream's 6 engines gains exactly `@jatter` on merge and loses nothing.
- Upstream suites (`AutocompleteController*`, `AutocompleteResult*`, `AutocompleteInput*`, `AutocompleteMatch*`, `AutocompleteProvider*`, `AutocompleteClassifier*`, `FeaturedSearch*`, `KeywordProvider*`, `SearchProvider*`, `Shortcuts*`, `TemplateURL*`, `Omnibox*`, `HistoryURLProvider*`): 559/559 with the feature off (the default).
- The same suites with `--enable-features=JatterOmniboxAskRow`: 7 `FeaturedSearchProviderTest` cases fail, and only because the `@` list gains the expected `@jatter` entry. Stage 6, which owns the `@` list, should make them feature-aware.
- `jatter_core_unittests`: 19/19 on Mac and in the iOS 27 simulator. The constants change merged two tests, so the count went from 20 to 19.
- iOS (`out/ios_sim_staging_debug`): every new and changed omnibox, search-engine and classifier-factory object compiles, including the three test files.
- `gn check` and checkdeps pass for `components/jatter`, `components/omnibox/browser`, `components/search_engines` and `chrome/browser/autocomplete`.
- **Not run:** `unit_tests` (the `.StarterPack` count of 7) isn't built in `out/staging_debug`. The edited file is compile-checked only. Android isn't buildable on this Mac.

**Manual verification** (the feature is off by default, so add `--enable-features=JatterOmniboxAskRow` to the usual Jatter.app run with a throwaway profile):
- Desktop:
  - "why is the sky blue": the first row reads "why is the sky blue – Ask Jatter" and Enter opens `https://<host>/prompt?q=why+is+the+sky+blue`.
  - "weather": the search row stays first, with Ask Jatter second.
  - "example.com" and "@": no Ask Jatter row. The `@` list now includes "@jatter".
  - "@jatter hi" + Enter opens the prompt URL.
  - An inline-autocompleting host ("goo" → google.com) stays the default, with Ask Jatter below.
  - Incognito behaves the same.
  - Without the flag, none of this appears.
  - The row still uses the search icon until Stage 3.
- iOS: the composebox is on by default (F4), and `JatterProvider` hides the row on composebox pages, so the row won't show until Stage 4 turns the composebox off. Try `--disable-features=ComposeboxIOS` before then. (Corrected in Stage 4: this used to say the composebox doesn't run the provider. It does; the row is hidden by the provider's own page-classification rule.)
- Android: needs a Linux build host.

**Deviations from the spec and plan**
- The feature lives in `components/jatter/core`, not `components/omnibox/browser/jatter`: `components/search_engines` must check it and can't depend on the omnibox.
- No chrome://flags entries yet. They come with the UI in Stages 3 and 4.
- There's no Enter-default parameter. The provider decides `prefers_jatter()` itself (Auto behaviour); Stage 5 adds the pref there, so the controller hook won't change.
- The match is built by hand, not through `BaseSearchProvider::CreateSearchSuggestion`, which needs a `SuggestResult`.
- The provider maps to `UNKNOWN_PROVIDER` in the metrics proto, not `SEARCH`, so search metrics don't count it.
- The row is also hidden for `@`-prefixed input and for input that starts with a substituting keyword (the spec only said "keyword mode").
- A second controller hook, before sorting (`AdjustDefaultMatchToPreserve`), plus a `jatter_provider_` member in `autocomplete_controller.h`. Both exist for default stability.
- The `@jatter` merge is tested in `components_unittests` through `CreateActionsFromCurrentStarterPackData`, instead of a new `TemplateURLService` test in `unit_tests`.
- `@jatter` ranks first in the desktop `@` list (relevance 1461, above AI Mode). Stage 6 can revisit this.
- Shortcuts skip any Jatter prompt URL while the feature is on, not just rows from the provider, so `@jatter` visits don't come back as shortcut rows either.


### Stage 3: desktop UI (2026-12-07, same branch, uncommitted)

**Files**
- New, fork-owned:
  - `components/omnibox/browser/vector_icons/jatter.icon`: the Jatter mascot in colour, copied from `chrome/app/vector_icons/rag_ingestion.icon`. A placeholder.
  - `ui/webui/resources/cr_components/searchbox/icons/jatter.svg`: the same mark in one colour, made from the iOS brand SVG. WebUI searchboxes draw icons as masks, so a colour icon would render as a solid square.
  - `chrome/browser/ui/omnibox/omnibox_edit_model_jatter.cc`: `OmniboxEditModel::IsAskJatterShortcut()` and `OmniboxEditModel::AskJatter()`. Keeping the bodies here leaves only their declarations in the upstream header.
  - `chrome/browser/ui/views/omnibox/jatter_omnibox_browsertest.cc` (9 tests).
  - `components/jatter/OWNERS`: comments only, because `flag-metadata.json` needs an owner path. **Add owners.**
- Upstream, each change marked `JATTER(omnibox-ask)` (about 93 added lines over 16 files, none deleted):
  - `components/omnibox/browser/`:
    - `BUILD.gn`: the icon.
    - `autocomplete_match.cc`: two icon branches, one for the Ask Jatter row and one for `@jatter` in the "@" list.
    - `autocomplete_match_type.cc`: the accessibility label.
  - `chrome/browser/ui/omnibox/omnibox_edit_model.h` (two declarations) and `BUILD.gn`.
  - `chrome/browser/ui/views/omnibox/omnibox_view_views.cc`: a 5-line hook in the Return handler, after the modifier metric is logged.
  - `chrome/browser/ui/webui/cr_components/searchbox/searchbox_handler.cc` and the searchbox icons `BUILD.gn`: the SVG mapping. An unmapped icon hits `NOTREACHED()` there.
  - The flag:
    - `chrome/browser/about_flags.cc`, `flag_descriptions.h`, `flag-metadata.json` and `flag-never-expire-list.json`.
    - `tools/metrics/histograms/enums.xml`: two generated `LoginCustomFlags` entries. They are unmarked because that list is sorted by hash.
  - Build: `chrome/browser/BUILD.gn`, `chrome/browser/DEPS` and `chrome/test/BUILD.gn`.

**What the user gets (with the feature on)**
- **Icon.** The row shows the Jatter mascot in the Views popup, and so does `@jatter` in the "@" list.
- **Screen readers.** The row is read as "why is the sky blue, Ask Jatter, 1 of 5". It used to be "why is the sky blue search", which is exactly how the search row is read. "Ask Jatter" is upstream's already-translated "Ask $1" description, so no new string was needed.
- **Shortcut.** Cmd+Shift+Return on Mac, Ctrl+Shift+Enter on Windows, Linux and ChromeOS.
  - It asks Jatter in the current tab about the text the omnibox shows: the row the user arrowed to, otherwise what they typed. It never uses inline autocompletion, the same rule Ctrl+Enter follows. *(Changed 2026-12-17: a search's inline completion now counts; see "Inline-completed searches" at the end.)*
  - It builds the same match and opens it through the same `OpenMatch` path as the row, so history, metrics and the shortcuts-DB skip are identical.
  - It also works on URL-like text, where no row is shown.
  - It keeps upstream's meaning when the feature is off, when nothing is typed or arrowed to (the omnibox shows the page URL), in keyword mode, or when the `@jatter` engine is missing.
- **chrome://flags.** `#jatter-omnibox-ask-row`, "Ask Jatter in the omnibox", on desktop and Android. It offers Default, Enabled, "Enabled without @jatter" and Disabled. It never expires, because it is the only way to turn the feature off without a rebuild (F4).

**Tests**
- `browser_tests --gtest_filter='JatterOmnibox*'`: 9/9 on Mac. They cover:
  - a question is the default and its accessible name starts "…, Ask Jatter";
  - Enter opens the prompt URL in the same tab;
  - a search stays the default, with Ask Jatter second;
  - no row for URLs;
  - the shortcut asks Jatter in the same tab, for a search and for a URL;
  - the shortcut's exact modifiers;
  - no typed text means no Ask Jatter;
  - with the feature off: no row, and the shortcut keeps upstream's meaning (Mac: a new foreground tab; elsewhere: a new window).
  - The tests send key events straight to the omnibox view, so they run in `browser_tests` on Mac without `SendKeyPressSync`.
- **Mutation check.** With the hook in `omnibox_view_views.cc` disabled, the two "shortcut asks Jatter" tests fail.
- `components_unittests`: `Jatter*` 36/36, including 2 new tests (icons, accessibility label). Together with `AutocompleteMatchType*`, `AutocompleteMatchTest*`, `AutocompleteResult*`, `AutocompleteController*` and `FeaturedSearch*`: 171/171 with the feature off.
- **Upstream browser suites:** `OmniboxPopupViewViewsTest`, `OmniboxPopupSuggestionGroupHeadersTest`, `OmniboxRowGroupedViewBrowserTest`, `OmniboxSuggestionButtonRowBrowserTest`, `LocationBarViewBrowserTest` and `RealboxHandlerTest`.
  - Feature off: 28/28.
  - Feature on: `RealboxHandlerTest` passes 9/9. Its `MatchVectorIcons` walks every starter-pack ID, so it checks that `@jatter`'s icon has a WebUI mapping.
  - Feature on: 4 popup tests fail because they hard-code row indices and Ask Jatter is now row 1. `OmniboxPopupSuggestionGroupHeadersTest.ShowSuggestionGroupHeadersByPageContext` segfaults inside the test, which dereferences a header view that doesn't exist at that index. These are the same kind of failure as the 7 `FeaturedSearchProviderTest` cases from Stage 2. Fix all of them before the feature defaults on.
- **iOS:** the changed shared files (`autocomplete_match.cc`, `autocomplete_match_type.cc`) compile in `out/ios_sim_staging_debug`.
- **`gn check`:** passes for `//chrome/browser/ui/omnibox`, `//components/omnibox/browser` and the WebUI searchbox. On `//chrome/browser:browser`, `//chrome/browser/ui:ui` and `//chrome/test:browser_tests` it reports only errors that were already there, all in the fork's RAG code (`rag_ingestion_service.cc`, `rag_ingestion_page_action_controller.cc`, `rag_ingestion_browsertest.cc`). checkdeps passes.
- **Not run:** `AboutFlagsTest` and `AboutFlagsHistogramTest` live in `unit_tests`, which isn't built here. A script checked the same things instead: alphabetical order in both flag files, the never-expire allowlist, the owner format, and the enum entries.

**Manual verification**
- Desktop: run the usual Jatter.app with a throwaway profile, and either pass `--enable-features=JatterOmniboxAskRow` or use chrome://flags.
  1. Type "why is the sky blue". The first row shows the mascot and reads "why is the sky blue – Ask Jatter"; check the location-bar icon too. Enter opens `/prompt?q=why+is+the+sky+blue`.
  2. Type "weather". Search is first and Ask Jatter second. The shortcut opens `/prompt?q=weather` in the same tab.
  3. Arrow to a suggestion, then press the shortcut. Jatter is asked about that suggestion's text.
  4. Type "example.com", then press the shortcut. Jatter is asked about "example.com".
  5. With the page URL showing and nothing typed, press the shortcut. Upstream's behaviour should happen (Mac: a new foreground tab). Do the same in `@history` keyword mode.
  6. VoiceOver or NVDA: arrowing to the row announces "…, Ask Jatter, n of m".
  7. In chrome://flags, "Enabled without @jatter" keeps the row but removes `@jatter` from the "@" list. "Disabled" removes the row and restores the shortcut's upstream meaning.
  8. Check incognito, and the dark theme (the mascot is drawn in its own colours).
  - I did not run these by hand; nothing here can drive the app's UI. The browser tests cover steps 1, 2, 4 and the flag-off parts of 5 and 7.
- iOS and Android: nothing changes in this stage. The flag also appears in Android's chrome://flags. The iOS flag comes with Stage 4.

**Deviations from the spec and plan**
- The shortcut uses the text the omnibox shows, not `input_.text()`. If the user has arrowed to a row, Jatter is asked about that row, as with Ctrl+Enter.
- The shortcut also works on URL-like input, where there is no row: the keys say what the user wants. It is easy to restrict if you'd rather not.
- The shortcut falls back to upstream's behaviour when there is no text or the omnibox is in keyword mode, so Mac Cmd+Shift+Return on the page URL still opens a new tab.
- The accessibility label is changed only for the Ask Jatter row; upstream's "@gemini" row keeps its "… search" label.
- The icons are placeholders. In the Views popup the mascot keeps its own colours instead of the theme's icon colour, and WebUI uses a one-colour mark. Design should provide a monochrome omnibox icon.
- No `interactive_ui_tests` and no `omnibox_edit_model_unittest.cc` tests: the browser tests drive the real key path on Mac, and `unit_tests` isn't built here.
- The flag covers Android too (`kOsDesktop | kOsAndroid`), since the provider already runs there. The iOS flag waits for Stage 4.

**Found along the way (needs a decision)**
- In regular profiles, `AutocompleteActionPredictor` writes the typed text, with the URL of every row it was shown, to its on-disk table. That includes the Ask Jatter prompt URL, just as it includes search URLs today, and history keeps the prompt URL too. If the spec's "don't persist input text" is meant to cover what the browser itself keeps, prompt URLs need to be excluded from both. If it only covers Jatter's own code, nothing more is needed.


### Stage 4: Android and iOS UI (2026-12-07, same branch, uncommitted)

**Files**
- New, fork-owned:
  - iOS: `ios/chrome/browser/omnibox/model/suggestions/jatter/BUILD.gn` and `jatter_omnibox_suggestion_unittest.mm` (3 tests). The tests are part of `ios_chrome_unittests`. The BUILD file also defines a small `ios_jatter_omnibox_unittests` binary, so they can run without building the whole suite.
  - Android, under `chrome/browser/ui/android/omnibox/java/`:
    - `src/.../omnibox/suggestions/jatter/JatterSuggestionProcessor.java`;
    - `JatterSuggestionProcessorUnitTest.java` (4 tests);
    - `res/drawable/ic_jatter_omnibox_24dp.xml`, a copy of `chrome/android`'s settings mascot. The omnibox module can't use `chrome_java`'s resources.
- Upstream, each change marked `JATTER(omnibox-ask)` (168 added lines and 3 changed, over 26 files):
  - iOS:
    - `shared/public/features/features.mm` and its `BUILD.gn`: `IsComposeboxIOSEnabled()` returns false while the feature is on.
    - `omnibox/public/omnibox_suggestion_icon_util.{h,mm}` and its `BUILD.gn`: `OmniboxSuggestionIconType::kJatter`, drawn in its own colours from the existing `jatter_brand_icon` asset.
    - `omnibox/model/suggestions/omnibox_icon_formatter.mm`, `simple_omnibox_icon.mm` and `autocomplete_match_formatter.mm`: the row's icon and its "Ask Jatter" second line.
    - `omnibox/coordinator/omnibox_mediator.mm` and its `BUILD.gn`: the omnibox's leading icon. Without this, a search-type row shows the default engine's favicon there.
    - The flag: `flags/about_flags.mm`, `ios_chrome_flag_descriptions.{h,cc}` and `flags/BUILD.gn`.
    - `ios/chrome/browser/DEPS` and `ios/chrome/test/BUILD.gn`.
  - Android:
    - `components/omnibox/browser/autocomplete_match_android.cc`: after the Java match is built, a JNI setter marks the Ask Jatter row. Upstream's 30-argument `build()` keeps its signature.
    - `AutocompleteMatch.java`: `isJatterAsk()`; `isRefineable()` is false for the row.
    - `AutocompleteMatchBuilder.java` (the test builder): `setIsJatterAsk()`.
    - `DropdownItemViewInfoListBuilder.java`: registers the processor ahead of the basic one, and reverses the list (below).
    - `OmniboxSuggestionsDropdown.java`: the same reversal. `OmniboxSuggestionsDropdownUnitTest.java`: one test.
    - `chrome/browser/flags/`: exposes `kJatterOmniboxAskRow` to Java as the cached flag `ChromeFeatureList.sJatterOmniboxAskRow` (`chrome_feature_list.cc`, `ChromeFeatureList.java`, `BUILD.gn`).
    - The omnibox `BUILD.gn`: the two Java files and the drawable.
  - Shared: `jatter_provider_unittest.cc` gets `// nogncheck` on its desktop-only icon includes, which `gn check` flagged in the iOS build.

**What the user gets (with the feature on)**
- iOS:
  - **No composebox.** Focusing the omnibox opens the classic omnibox at the top of the screen, also with the address bar at the bottom. Suggestions sit below it, so row 0 is next to the input.
  - **The row.** The title is the typed text, the subtitle "Ask Jatter", with the Jatter icon in colour, not a tinted symbol. There is no "append" arrow. VoiceOver reads "why is the sky blue, Ask Jatter".
  - **The omnibox's leading icon** becomes the mascot when Ask Jatter is the default (a question) or highlighted, just as it shows the Google favicon for a search.
  - **chrome://flags.** `#jatter-omnibox-ask-row` now appears on iOS too, with the same options as desktop. Its description says it turns off the composebox.
- Android (not compiled; see Tests):
  - **The row.** Line 1 is the typed text and line 2 "Ask Jatter", with the mascot in colour and no refine arrow. TalkBack reads both lines.
  - **Bottom toolbar.** When the toolbar is at the bottom, the suggestion list is reversed and anchored to the bottom. That is the default in these builds (F4). Row 0, which is Ask Jatter when it's the default, then sits right above the input.
    - Upstream does this only behind `AndroidBottomToolbarV2:reverse_order_suggestions_list`, which these builds don't set.
    - It reorders every row, not just Ask Jatter, for bottom-toolbar users while the feature is on. Top-toolbar order doesn't change.
  - **List order lags one restart.** The list order uses a cached flag, which is read before native code loads. After chrome://flags changes the feature, the row follows on the next start, but the order changes one start later.

**Tests**
- iOS: `ios_jatter_omnibox_unittests` passes 3/3 on the iPhone simulator. The 4 other tests that the shared test hook pulls in also pass. The tests cover:
  - the row's text, "Ask Jatter" subtitle and lack of an append arrow;
  - its icon: in colour (not a symbol, `AlwaysOriginal`) in both the popup and the omnibox, with no background tint;
  - other engines' `SEARCH_OTHER_ENGINE` rows keep upstream's symbol icon and have no subtitle;
  - the feature turns the composebox off even with `ComposeboxIOS` forced on.
- **Mutation check.** With the subtitle branch, the icon-type branch and the composebox switch disabled, both tests that cover them fail (4 assertions). They pass again once restored.
- Jatter.app (`chrome`) builds in `out/ios_sim_staging_debug`.
- **`gn check`** passes in the iOS build for `//ios/chrome/browser/omnibox/*`, `//ios/chrome/browser/flags/*` and `//ios/chrome/browser/shared/public/features/*`. It passes in both the iOS and Mac builds for `//components/omnibox/browser/*`. checkdeps passes on every touched directory.
- **Android: not compiled and not run**, because Android doesn't build on this Mac. Every changed Java file parses with `javac`; the only errors are unresolved symbols. The tests are written but have not run:
  - `JatterSuggestionProcessorUnitTest` (4): which rows it takes, the two lines, the untinted icon, and no refine arrow;
  - `OmniboxSuggestionsDropdownUnitTest#testToolbarPosition_jatterOmniboxAskRow`.
  - On a Linux host, run `autoninja -C out/<android> chrome_junit_tests`, then `out/<android>/bin/run_chrome_junit_tests -f '*JatterSuggestionProcessor*:*OmniboxSuggestionsDropdownUnitTest*'`.
  - The C++ side (`autocomplete_match_android.cc`, `chrome_feature_list.cc`) is also uncompiled.

**Manual verification**
- iOS: build Jatter.app (`autoninja -C out/ios_sim_staging_debug chrome`) and run it in the simulator. Turn on "Ask Jatter in the omnibox" in chrome://flags and restart, or launch with `--enable-features=JatterOmniboxAskRow`.
  1. Tap the omnibox. The classic omnibox opens at the top, with no composebox. Repeat with the address bar at the bottom.
  2. Type "why is the sky blue". The first row reads "why is the sky blue" over "Ask Jatter", with the mascot, and the omnibox's leading icon is the mascot. Go opens `/prompt?q=why+is+the+sky+blue`.
  3. Type "weather". The search row comes first (Google icon in the omnibox) and Ask Jatter second. Tapping Ask Jatter opens `/prompt?q=weather`.
  4. Type "example.com". There is no Ask Jatter row.
  5. With a hardware keyboard, arrow to Ask Jatter. The leading icon stays the mascot.
  6. VoiceOver on the row reads "why is the sky blue, Ask Jatter".
  7. Check incognito, dark mode and iPad.
  8. With the flag set to Disabled, the composebox returns and the row is gone.
- Android, on a Linux build: turn on the flag and restart twice, because of the cached flag.
  1. Type "why is the sky blue". Row 0 shows the mascot, with "Ask Jatter" on line 2 and no refine arrow. With the toolbar at the bottom, row 0 sits directly above the input.
  2. Type "weather". Search comes first and Ask Jatter second.
  3. Type "example.com". There is no row.
  4. TalkBack reads "why is the sky blue, Ask Jatter".
  5. With the toolbar at the top, the order matches upstream.
  6. Check incognito and the dark theme. The Fusebox "+" is still there until Stage 7.
- I did not run these by hand. Nothing here can drive the simulator's UI, and Android doesn't build here.

**Deviations from the spec and plan**
- The composebox is turned off in `IsComposeboxIOSEnabled()`, the gate that `composebox_availability.mm` and 25 other call sites check, rather than in `composebox_availability.mm` itself.
- **Correction to the Stage 2 report.** The iOS composebox does run the Jatter provider, since it uses the same provider list. The row was hidden there by `JatterProvider`'s composebox/Lens page-classification rule.
- iOS's leading omnibox icon shows the mascot for Ask Jatter. The plan didn't mention it; without it, the omnibox showed the Google favicon while Enter would ask Jatter.
- The Android row has no refine arrow (`isRefineable()` is false). The plan didn't mention it; the arrow would only put the same text back in the omnibox.
- Android list order follows a cached flag, so it lags the row by one restart after chrome://flags changes.
- The iOS tests run as a small standalone binary. They are also registered in `ios_chrome_unittests`, but that whole suite wasn't built.
- Still to come: Android's Fusebox "+" and the desktop AI Mode button wait for Stage 7.

**Carried forward**
- Android needs a Linux build host: compile it, run the junit tests above, and do the manual steps.
- The icons are still placeholders (see Stage 3).

### Stage 5: "Pressing Enter in the address bar" setting (2026-12-07, same branch, uncommitted)

**The setting**
- Pref `jatter.omnibox.enter_default`, an integer: 0 Automatic (the default), 1 Search, 2 Ask Jatter. It is a profile pref and isn't synced.
- What each value does (spec R3):
  - Automatic: unchanged from Stage 2; the classifier decides.
  - Search: the search row stays the default and Ask Jatter sits just below it, also for questions.
  - Ask Jatter: Ask Jatter goes above the search row and becomes the default, but only where the R2 hard rules allow it. Typed or inline-completed web addresses still open as usual; in those cases the row sits just above the search row instead.
- The pref only changes `JatterProvider::prefers_jatter()`. Placement and the controller hook are unchanged.
- An unknown value (for example, from a newer build) or an unregistered pref counts as Automatic, so the provider never crashes in a host that doesn't register it.
- Incognito reads the regular profile's value, through the incognito profile's pref overlay. Incognito has no setting of its own.
- The setting only appears while `kJatterOmniboxAskRow` is on.
- Labels on every platform: the title "Pressing Enter in the address bar", the description "When what you type isn't a web address", and three options:

  | Option | Description |
  |---|---|
  | Automatic | "Ask Jatter questions and tasks, and search for everything else" |
  | Search | "Search with your search engine, with Ask Jatter just below" |
  | Ask Jatter | "Ask Jatter, with search just below. Web addresses still open as usual." |

**Files**
- New, fork-owned:
  - `components/jatter/core/`:
    - `jatter_pref_names.h`;
    - `jatter_prefs.{h,cc}`: the `OmniboxEnterDefault` enum, `RegisterProfilePrefs()` and `GetOmniboxEnterDefault()`;
    - `jatter_prefs_unittest.cc` (4 tests).
  - `chrome/test/data/webui/settings/jatter_ai_page_test.ts` (3 tests).
  - `ios/chrome/browser/jatter/settings/jatter_ai_settings_table_view_controller_unittest.mm` (5 tests).
  - `chrome/android/junit/src/org/chromium/chrome/browser/settings/JatterAiPreferenceFragmentTest.java` (4 tests).
- Changed, fork-owned:
  - `components/jatter/core/BUILD.gn` and `DEPS`;
  - `components/omnibox/browser/jatter/jatter_provider.{h,cc}`: reads the pref; `jatter_provider_unittest.cc`: 5 tests;
  - `components/jatter_omnibox_strings.grdp`: the 8 strings, tagged for Android too;
  - `chrome/browser/ui/views/omnibox/jatter_omnibox_browsertest.cc`: 3 tests;
  - `ios/chrome/browser/jatter/settings/jatter_ai_settings_table_view_controller.mm` and its `BUILD.gn`;
  - `chrome/android/java/res/xml/jatter_ai_preferences.xml` and `JatterAiPreferenceFragment.java`.
- Upstream, each change marked `JATTER(omnibox-ask)`: 98 added lines and none changed, over 16 files.
  - Registration:
    - `chrome/browser/prefs/browser_prefs.cc`;
    - `ios/chrome/browser/shared/model/prefs/browser_prefs.mm` and its `BUILD.gn`;
    - `components/omnibox/browser/fake_autocomplete_provider_client.cc` and the omnibox `BUILD.gn` (test support), so that provider tests see a registered pref.
  - Desktop:
    - `chrome/browser/extensions/api/settings_private/prefs_util.cc`: allowlisted as a number;
    - `chrome/browser/ui/webui/settings/settings_localized_strings_provider.cc`: the strings and `showJatterOmniboxEnterDefault`;
    - `chrome/browser/resources/settings/ai_page/ai_page.{html,ts}`: the radio group, under the Jatter toggle;
    - `chrome/browser/extensions/BUILD.gn` and `chrome/browser/ui/BUILD.gn`: deps;
    - `chrome/test/data/webui/settings/BUILD.gn` and `settings_browsertest.cc`: the WebUI test.
  - iOS: `ios/chrome/test/BUILD.gn`, which adds the settings tests to `ios_chrome_unittests`.
  - Android:
    - `chrome/browser/preferences/BUILD.gn`: generates `Pref.JATTER_OMNIBOX_ENTER_DEFAULT`;
    - `chrome/android/junit/BUILD.gn`: the test.

**Where the setting is**
- Desktop: chrome://settings/ai, in the Jatter section under "Automatically learn sites you sign into". It has the title and description, then three radio buttons, each with its description underneath.
- iOS: Settings › Jatter AI, a new section under the personalization toggle. The section header carries the title and description; the three rows have checkmarks and each shows its description underneath.
- Android: Settings › Jatter AI, a "Pressing Enter in the address bar" row whose summary is the current choice. Tapping it opens a dialog with the three options, each followed by its description in secondary text.

**Tests**
- `jatter_core_unittests`: 23/23. The 4 new tests cover the default, each value, unknown values and an unregistered pref.
- `components_unittests --gtest_filter='Jatter*'`: 41/41. The 5 new provider tests cover:
  - every value with a question and with a search;
  - no row for URLs under any value;
  - Ask Jatter keeping inline autocompletion as the default (hard rules);
  - Search keeping search the default for questions.
- **Mutation check.** With the provider ignoring the pref, 3 of the new provider tests fail; restored, the wider omnibox filter passes 204/204 (`Jatter*:AutocompleteController*:AutocompleteResult*:FeaturedSearch*:AutocompleteMatch*:OmniboxPrefs*:SearchProvider*:KeywordProvider*`).
- `browser_tests`: 14/14 for `SettingsTest.JatterAiPage:SettingsTest.AiPage:JatterOmnibox*`.
  - `SettingsTest.JatterAiPage` runs against the profile's real prefs. It checks that the section is hidden with the feature off, that the three options show with Automatic chosen, and that choosing each option saves it to the profile through `chrome.settingsPrivate`, which also proves the pref is registered and allowlisted.
  - New in `jatter_omnibox_browsertest.cc`:
    - with Ask Jatter set, "weather" makes Ask Jatter the default and Enter opens `/prompt?q=weather`;
    - with Search set, a question keeps search as the default;
    - an incognito window follows the regular profile's Ask Jatter setting.
- iOS: `ios_jatter_omnibox_unittests` passes 12/12 on the iPhone simulator, including Stage 4's tests. The 5 new settings tests check that:
  - the section is hidden with the feature off;
  - it shows the header and three rows (labels and descriptions), with Automatic checked by default;
  - it checks the saved choice;
  - tapping each row saves it and moves the checkmark;
  - tapping the personalization row leaves the choice alone.

  Jatter.app (`chrome`) builds in `out/ios_sim_staging_debug`.
- **iOS mutation check.** With the section shown regardless of the feature and every tap saving Automatic, `NoSectionWithoutAskJatter` and `SelectingSavesTheChoice` fail; restored, 12/12 pass.
- `gn check` passes for:
  - `//components/jatter/core:*` and `//components/omnibox/browser:*` (Mac and iOS);
  - `//chrome/browser/extensions:extensions` and `//chrome/test:browser_tests` (Mac);
  - `//ios/chrome/browser/jatter/settings:*`, `//ios/chrome/browser/shared/model/prefs:*` and `//ios/chrome/browser/omnibox/model/suggestions/jatter:*` (iOS).

  `//chrome/browser/ui:ui` and `browser_tests` report only the known RAG include error. checkdeps passes on every touched directory except one pre-existing error: `jatter_ai_settings_table_view_controller.h`, unchanged here, includes `ios/chrome/browser/settings/...`, and the fork's `ios/chrome/browser/jatter/` has no DEPS file.
- **Android: not compiled and not run.** The Java files parse with `javac`; the only errors are unresolved symbols. The `java_cpp_strings` parser was run on `jatter_pref_names.h` and yields `JATTER_OMNIBOX_ENTER_DEFAULT = "jatter.omnibox.enter_default"`. On a Linux host: `out/<android>/bin/run_chrome_junit_tests -f '*JatterAiPreferenceFragmentTest*'`.
- **Not caused by this stage:** `SettingsTest.AiPageIndex` fails. It expects an `aiInfoCard` view that fork commit `f142089fafae7` removed from `ai_page_index.html`, and its `Search` case then times out.

**Manual verification**
- Desktop: `out/staging_debug/Jatter.app` with `--enable-features=JatterOmniboxAskRow` (or the chrome://flags entry), using a throwaway `--user-data-dir`.
  1. Open chrome://settings/ai. Under the Jatter toggle, "Pressing Enter in the address bar" shows Automatic selected.
  2. Leave it on Automatic. "why is the sky blue" puts Ask Jatter first; "weather" puts search first.
  3. Choose Ask Jatter. "weather" now puts Ask Jatter first, and Enter opens `/prompt?q=weather`. Typing "exam" with example.com in history still inline-completes and opens the site. "example.com" has no Ask Jatter row.
  4. Choose Search. "why is the sky blue" puts search first and Ask Jatter second.
  5. Open an incognito window. It follows the choice.
  6. Restart. The choice is kept.
  7. With the flag off, the section isn't on the page and the omnibox ignores the stored value.
- iOS: Jatter.app in the simulator with the flag on.
  1. Settings › Jatter AI shows the new section with Automatic checked.
  2. Tap Ask Jatter, then repeat desktop steps 2–4 in the omnibox.
  3. Check VoiceOver on the rows, Dynamic Type at large sizes (the descriptions wrap), and incognito.
- Android, on a Linux build with the flag on, after two restarts (the cached flag):
  1. Settings › Jatter AI shows "Pressing Enter in the address bar" with summary "Automatic".
  2. Tap it, choose Ask Jatter, and repeat the omnibox checks.
  3. Check TalkBack in the dialog.
- I didn't run these by hand. The desktop flow is covered end to end by the browser tests above. A headless screenshot of the settings page timed out, because Jatter's headless start never finishes loading.

**Deviations from the spec and plan**
- **Location of the pref.** It lives in `components/jatter/core`, not in a `jatter_omnibox_prefs` file under `components/omnibox/browser/jatter`. iOS settings, Android settings (through the generated `Pref` constant) and the provider all need it, and `jatter/core` is already the fork's shared component.
- **One set of strings for all platforms.** The strings live in the fork's `jatter_omnibox_strings.grdp`, with `formatter_data="android_java"`, instead of `settings_strings.grdp` for desktop plus `android_chrome_strings.grd` for Android. No upstream `.grd` file changes.
- **The pref decides `prefers_jatter()` in the provider**, not in placement. Placement already took that input (Stage 2), so its hook is unchanged.
- **iOS uses an inline section** with three checkmark rows, not a detail row leading to a subpage. With three options it is one tap fewer. The screen reads the pref when it opens rather than observing it; nothing else changes this pref while the screen is open, since it isn't synced.
- **Android uses a list preference** whose dialog options include their descriptions. The row's visibility follows the cached flag, so it lags the omnibox by one restart after chrome://flags changes, as the list order did in Stage 4.
- **Not synced.** It's a per-device choice. If it should follow the account, that's a one-line change to a syncable pref plus a sync allowlist entry.
- **Desktop location.** It sits on chrome://settings/ai, as planned, not on the search engine page. That page has the Jatter toggle and is always shown in these builds.
- **Policy.** There is no enterprise policy for this pref.

**Carried forward**
- Android needs a Linux build host: compile it, run `JatterAiPreferenceFragmentTest` and the Stage 4 tests, and do the manual steps.
- Desktop and Android strings are now translatable, but the rest of the Jatter AI page (the toggle above it) is still hard-coded English.

### Stage 6: the `@jatter` keyword (2026-12-07, same branch, uncommitted)

**What the user gets (with the feature and its `keyword_enabled` param on)**
- **Desktop:**
  - **"@j" + space enters Ask Jatter keyword mode**, as the spec asks. So does space after "@ja", "@jat", up to "@jatter".
    - Upstream only enters keyword mode on space after a whole keyword. Tab and arrowing to the `@jatter` row in the "@" list also work, as before.
    - Space picks Jatter only when no other engine's keyword starts with the typed text. With a custom "@jira" engine, "@j" + space types a space as usual, and "@ja" + space picks Jatter.
    - "@" + space does nothing new.
    - The user setting that turns off space-triggered keyword mode turns this off too.
  - **The keyword chip** reads "Ask Jatter" and now shows the Jatter icon instead of the generic search icon.
  - **The placeholder** in the empty keyword-mode box is "Ask anything", shared with AI Mode's starter pack. `@gemini` shows "Enter a question".
  - **Enter** sends what follows to `/prompt?q=…`, the same URL as the Ask Jatter row.
  - **The "@" list** shows `@jatter` first, as since Stage 2.
- **Android:**
  - Starter packs appear nowhere in the Android omnibox: the grouping drops `STARTER_PACK` rows, and the site-search chip skips starter-pack engines. Android has no keyword mode.
  - `@jatter` does appear in Settings › Search engine › Site search, like the other starter packs. It now disappears there while the feature or its keyword param is off, as on desktop.
  - Typing "@jatter why is the sky blue" makes the default match ask Jatter, through SearchProvider.
- **iOS:** starter packs appear nowhere: no "@" list, no keyword mode, and settings skip them. "@jatter why is the sky blue" still asks Jatter, through SearchProvider.
- **Feature off, or "Enabled without @jatter":** none of the above. "@j" + space types a space, and `@jatter` is plain text.

**Files**
- Fork-owned:
  - `chrome/browser/ui/omnibox/omnibox_edit_model_jatter.cc`: `OmniboxEditModel::AcceptJatterKeywordForPrefix()`;
  - `components/omnibox/browser/jatter/jatter_provider_unittest.cc`: 6 tests;
  - `chrome/browser/ui/views/omnibox/jatter_omnibox_browsertest.cc`: 5 tests.
- Upstream, each change marked `JATTER(omnibox-ask)`: 68 added lines and none changed, over 8 files.
  - `chrome/browser/ui/omnibox/omnibox_edit_model.{h,cc}`: the declaration, and one call at the end of `OnSpacePressed()`'s keyword search, after upstream's own.
  - `chrome/browser/ui/views/location_bar/selected_keyword_view.cc`: the chip icon.
  - `components/omnibox/browser/autocomplete_match.cc`: one `case` in `GetKeywordPlaceholder()`.
  - `components/omnibox/browser/featured_search_provider_unittest.cc`: the fixture turns the feature off, so these tests keep checking upstream's "@" list. The Stage 2 relevance test still turns it on.
  - `components/search_engines/android/template_url_service_android.cc`: the Site search gate.
  - `components/search_engines/android/template_url_service_android_unittest.cc` and `components/search_engines/BUILD.gn`: its test and dep.
- Also reformatted: Stage 2's two over-long `kJatterUrl` lines in `featured_search_provider_unittest.cc`, now with the marker on its own line.

**Tests**
- `components_unittests --gtest_filter='Jatter*:FeaturedSearch*:KeywordProvider*:AutocompleteMatch*:SearchProvider*:AutocompleteController*:AutocompleteResult*:TemplateURL*'`: 412/412, both with the feature at its default and with `--enable-features=JatterOmniboxAskRow`. The 7 `FeaturedSearchProviderTest` cases that failed with the feature on (Stage 2 report) now pass.
- New component tests:
  - `@jatter` in the "@" list for "@", "@j", "@jatte" and "@jatter", and not for "jatter";
  - nothing in the list with the feature off or the keyword param off;
  - the "Ask anything" placeholder;
  - SearchProvider sending "@jatter why is the sky blue" to the prompt URL with iOS's and Android's input settings, and leaving it a plain search with the feature off.
- `browser_tests --gtest_filter='JatterOmnibox*:SettingsTest.JatterAiPage'`: 18/18. The new tests check that:
  - "@j" + space shows the "@jatter" chip, labelled with "Jatter" and drawn with the Jatter icon, plus the placeholder and an empty box; typing a question and pressing Enter opens `/prompt?q=…`;
  - "@ja", "@jatte" and "@jatter" + space all enter Jatter keyword mode;
  - "@" + space doesn't;
  - with a custom "@jira" engine, "@j" + space doesn't, and "@ja" + space does;
  - with the feature off, neither "@j" nor "@jatter" + space does.

  Each test first checks that the popup is open, so the negative cases aren't passing by accident.
- **Mutation checks** (each restored afterwards; all tests pass again):

  | Mutation | Tests that fail |
  |---|---|
  | No unique-prefix rule | `AtJSpaceNeedsAUniquePrefix` |
  | No call from `OnSpacePressed` | the three "@j" browser tests |
  | Generic chip icon | `AtJSpaceAsksJatter` |
  | No "@"-list gate | `AtListLeavesJatterOut`, `RowWithoutKeyword`, and the upstream "@" list cases |
  | No placeholder case | `KeywordModePlaceholder` |
- **Upstream omnibox browser tests:** `Omnibox*:*SelectedKeyword*:*LocationBarView*` (58 tests) ran with the feature at its default.
  - `OmniboxPopupViewViewsTest.EmitTopChromeWebUIMetricsNative` and `PresentationReceiverWindowViewBrowserTest.LocationBarViewShown` fail every time. One waits for compositor presentation feedback, the other for a window to close, and both time out; this machine logs `DisplayLinkMac` failures. Neither goes near keywords, and the Jatter code is off in this run. **Not checked against a build without our changes.**
  - The rest pass.
- iOS: `ios_jatter_omnibox_unittests` 12/12. Jatter.app builds with the shared omnibox changes.
- `gn check`:
  - Mac: `//components/omnibox/browser:*` and `//components/search_engines:*` pass. `//chrome/browser/ui:ui` and `browser_tests` report only the known RAG errors.
  - iOS: `//components/omnibox/browser:*` and `//components/search_engines:*` pass.

  checkdeps passes on every touched directory.
- **Android: not compiled.** `template_url_service_android.cc` and its new test (`JatterSiteSearchFollowsItsFeature`) only build for Android. On a Linux host, run `components_unittests --gtest_filter='TemplateUrlServiceAndroidUnitTest.*'`.
- `unit_tests` isn't built here, so `omnibox_edit_model_unittest.cc` got no test. The browser test drives the same code through the view.

**Manual verification**
- Desktop: Jatter.app with `--enable-features=JatterOmniboxAskRow` and a throwaway profile.
  1. Type "@j", then space. The chip reads "Ask Jatter" with the Jatter icon, and the box shows "Ask anything".
  2. Type "why is the sky blue" and press Enter. `/prompt?q=why+is+the+sky+blue` opens.
  3. Backspace in the empty box leaves keyword mode. Then "@jatter" + space and "@ja" + space enter it again.
  4. Type "@". `@jatter` heads the list. Arrow to it and keyword mode starts; Tab from "@j" does the same.
  5. In chrome://settings/searchEngines, add an engine with keyword "@jira". "@j" + space now types a space; "@ja" + space still asks Jatter.
  6. In chrome://settings/searchEngines › "Keyboard shortcut", choose "Tab" instead of "Space or Tab" (`omnibox.keyword_space_triggering_enabled`). Space no longer enters any keyword mode, `@jatter`'s included.
  7. chrome://flags › "Ask Jatter in the omnibox" › "Enabled without @jatter": the row stays, and none of the above happens. Repeat with Disabled.
  8. Incognito behaves the same.
- Android, on a Linux build with the flag on, after two restarts:
  1. "@jatter why is the sky blue" + Go opens the prompt URL.
  2. Settings › Search engine › Site search lists `@jatter` with the other starter packs. With the flag off, it's gone.
- iOS: with the flag on, "@jatter why is the sky blue" + Go opens the prompt URL. Nothing lists `@jatter`, as nothing lists any starter pack on iOS.

**Deviations from the spec and plan**
- **"@j" + space** is a fork patch, because upstream needs the whole keyword. It applies only when the typed text fits `@jatter` and no other engine's keyword. Other starter packs keep upstream's behaviour ("@hi" + space still types a space).
- **"Visible on mobile wherever starter pack keywords appear".** That is only Android's Site search settings page. The mobile omnibox shows no starter packs, and neither platform has a keyword mode, so `@jatter` gets no omnibox UI on mobile; typing it still works.
  - Adding an "@" list or keyword mode to mobile would be new UI, which I haven't done.
  - Android's site-search chip skips all starter packs upstream, and it doesn't pass its keyword to native yet (upstream TODO), so it's no route for `@jatter`.
- **The placeholder reuses AI Mode's "Ask anything"** (`IDS_OMNIBOX_AI_MODE_SCOPE_PLACEHOLDER_TEXT`) instead of a new string, which saves a translation and a full strings rebuild. If upstream drops that string, the build breaks where the `case` is.
- **`@jatter` stays first in the "@" list**, as since Stage 2.
- **WebUI.** The WebUI omnibox popup (off by default) and the NTP realbox get no keyword-chip changes.
- **Tests.** `FeaturedSearchProviderTest` was made feature-aware by turning the feature off in its fixture, rather than by adding `@jatter` to each expectation. The upstream cases keep testing upstream's list; the Jatter tests cover `@jatter`.

**Carried forward**
- Android: compile, then run `TemplateUrlServiceAndroidUnitTest.*` and the Stage 4–5 tests on a Linux host.
- Before the feature defaults on (Stage 7), the 4 `OmniboxPopupViewViewsTest` and group-header browser tests that depend on row positions (Stage 2 report) still need the same treatment.

### Stage 7: one path for every entry point (2026-12-07, same branch, uncommitted)

**What the user gets (with the feature on)**
- **Desktop: the location bar's AI Mode button asks Jatter.**
  - It reads "Ask Jatter" with the Jatter icon. Its tooltip is "Ask Jatter, your AI assistant".
  - It shows on upstream's terms: while the location bar has focus, on the NTP, or on other pages once something is typed or the popup is open. It no longer waits for Google's AI Mode eligibility, which needed Google as the search engine, a yes from Google's server and the AI Mode policy. So everyone with the feature on now gets it.
  - Clicking it, Tab to it then Enter, or Enter or Space while it has focus all ask Jatter in the current tab. It uses what's typed, or the suggestion the user arrowed to; this is the shortcut's code path (`OmniboxEditModel::AskJatter`).
  - With nothing typed or arrowed to, it opens Jatter's home page (`jatter::kWebAppUrl`), where AI Mode opens its own start page.
  - Screen readers hear "Ask Jatter button, press Enter to ask Jatter" when Tab reaches it.
  - The "⇥ Press tab then enter to ask AI Mode" placeholder no longer appears; the search engine's placeholder shows instead.
  - The omnibox right-click menu and the Mac View menu say "Always Show Ask Jatter" (was "Always Show AI Mode", and only for eligible users). They toggle the same pref, `omnibox.show_ai_mode_omnibox_button`, which hides the button.
  - Tab now stops on the button, as it does upstream for AI Mode users.
- **Android:**
  - The omnibox's Fusebox "+" (AI Mode, attachments, image creation) is gone.
  - The tablet scrim and the phone toolbar's optional button behave as with Fusebox off.
  - The composeplate "AI Mode" button is off too. That button sits on the native NTP's search box and in the location bar on the native NTP. Jatter replaces the native NTP with its web app, so this gate is a safeguard.
- **iOS:** the composebox has been off since Stage 4. Nothing else in the omnibox changes.
- **All platforms: the RAG prompt boxes use the shared prompt URL.** These are the desktop bubble, the Android sheet and the iOS sheet; all three now call `jatter::BuildPromptUrl`.
  - Text is trimmed, cut to 512 characters without splitting one, then escaped. The old code escaped first and cut 512 bytes after, which could split a `%XX` sequence.
  - On iOS, the old code also produced `//prompt` and left `&`, `=` and `+` unescaped.
  - Blank or whitespace-only text opens nothing.
  - `kAppPromptUrl` is deleted from both `jatter_environment.h` files; nothing else used it.

**Where each entry point goes (R5)**

| Entry point | Path |
|---|---|
| Ask Jatter row | `JatterProvider` match → `OmniboxEditModel::OpenMatch` |
| Shortcut | `AskJatter` → `JatterProvider::CreateAskJatterMatch` → `OpenMatch` |
| Desktop AI Mode button, and its keyboard focus | `OpenAiMode` → `OpenJatterForAiModeButton` → `AskJatter` (or Jatter's home page with nothing to ask) |
| `@jatter` | upstream keyword search with the `@jatter` engine → `OpenMatch`. The engine's URL equals `BuildPromptUrl` (test `UrlIsTheSharedPromptUrl`). |
| Mobile "+" / composebox | hidden (user decision) |
| Desktop dropdown "+" and add-context button (M159) | hidden: `omnibox::IsAimPopupEnabled` is false while the feature is on, as for users Google says aren't eligible. A leftover `OpenAiMode(kContextMenu)` asks Jatter (`AddingContextAsksJatter`). Decided 2026-12-09, review list `m159-testing-config-review.md` 4.1. |
| RAG prompt boxes (not the omnibox) | `jatter::BuildPromptUrl` |

**Left as upstream, on purpose**
- **`@aimode`.** It still goes to Google AI Mode. Typed in full it works with any engine; it is listed in the "@" list only when eligible. R5 doesn't name it.
- **The NTP realbox "AI Mode" button and composebox on chrome://new-tab-page.** Jatter replaces the NTP with its web app, so they don't show.
- **iOS's native-NTP AI Mode quick action.** Jatter rewrites the regular NTP to its web app, and the incognito NTP has no quick actions.
- **AI Mode rows that Google's suggest server may send.** They are ordinary suggestions.
- **Lens.** Upstream hides the Lens omnibox icon whenever AI Mode is eligible. That stays, so eligible users with Ask Jatter have no Lens icon in the omnibox.
- **Adding page context to AI Mode** (`OpenAiMode(via_context_menu=true)`, WebUI popups that are off by default) stays AI Mode's. That is page-context work, which is out of scope.

**Files**
- Fork-owned:
  - `chrome/browser/ui/omnibox/omnibox_edit_model_jatter.cc`: `OmniboxEditModel::OpenJatterForAiModeButton()`.
  - `components/jatter_omnibox_strings.grdp`: 4 desktop strings. These are the button label, its tooltip, the screen-reader announcement, and "Always show Ask Jatter" (title case on Mac).
  - `chrome/browser/ui/views/omnibox/jatter_omnibox_browsertest.cc`: 9 tests and 3 fixtures. One fixture fakes Google AI Mode eligibility; one uses the non-migrated page-action icon.
  - The RAG prompt boxes and their targets:
    - `chrome/browser/ui/views/rag_ingestion/rag_ingestion_bubble_view.cc` and `chrome/browser/rag_ingestion/BUILD.gn`;
    - `chrome/browser/ui/android/rag_ingestion/rag_ingestion_controller_android.cc`;
    - `chrome/browser/jatter/jatter_environment.h` and `ios/chrome/browser/jatter/jatter_environment.h`: `kAppPromptUrl` removed.
- Upstream, each change marked `JATTER(omnibox-ask)`. Desktop:
  - `chrome/browser/ui/omnibox/omnibox_edit_model.{h,cc}`: the declaration, inside the existing Jatter block. In `OpenAiMode()`, a 4-line hook at the top, plus the announcement and an include.
  - `chrome/browser/ui/omnibox/ai_mode_page_action_controller.cc`: the eligibility check skips while the feature is on. 1 upstream line changed.
  - `chrome/browser/ui/browser_actions.cc`: a block after the AI Mode action is built sets its text, tooltip and icon. No upstream line changed.
  - `chrome/browser/ui/views/location_bar/ai_mode_page_action_icon_view.cc`: the same for the non-migrated icon. It is only used when the field-trial config is off.
  - `chrome/browser/ui/views/omnibox/omnibox_view_views.cc`: no AI Mode hint, and the right-click item's string. 1 upstream line changed.
  - `chrome/browser/ui/omnibox/omnibox_next_features.cc`: `ShouldShowAimContextMenuOption()` is true while the feature is on.
  - `chrome/browser/ui/cocoa/main_menu_builder.mm`: the Mac View menu swaps in the Ask Jatter item. 1 upstream line changed.
  - `chrome/browser/ui/views/location_bar/BUILD.gn`: the dep.
- Upstream, Android (each change marked `JATTER(omnibox-ask)`):
  - `FuseboxCoordinator.java`: its early return also applies while the feature is on.
  - `LocationBarFocusScrimHandler.java` and `ToolbarPhone.java`: their Fusebox checks. 1 upstream line changed in each.
  - `ComposeplateUtils.java`: `isComposeplateEnabled()` is false while the feature is on.
  - `FuseboxCoordinatorUnitTest.java` and `ComposeplateUtilsUnitTest.java`: one test each.
- Upstream, iOS:
  - `ios/chrome/browser/browser_view/ui_bundled/browser_coordinator.mm`: the RAG sheet's submit handler. That is fork code inside an upstream file, and it no longer imports `jatter_environment.h`.
  - `ios/chrome/browser/browser_view/ui_bundled/BUILD.gn`: the `//components/jatter/core` dep (marked).

**Tests**
- `browser_tests --gtest_filter='JatterOmnibox*:SettingsTest.JatterAiPage'`: 27/27 (26 omnibox tests and the settings page). The new tests check that:
  - the button shows with nothing making AI Mode eligible; unchecking "Always show" hides it, and the menu option is offered;
  - clicking it after typing "weather" opens `/prompt?q=weather` in the same tab;
  - with nothing typed, it opens Jatter's home page;
  - with keyboard focus on it, the announcement is Jatter's, and Enter asks Jatter;
  - the action reads "Ask Jatter" with the Jatter tooltip and icon;
  - with AI Mode eligible (faked), there's no "ask AI Mode" placeholder;
  - the non-migrated icon draws the Jatter icon and has the Jatter accessible name;
  - with the feature off: no button without eligibility, and "AI Mode" with its spark icon. With eligibility faked, upstream's placeholder and button come back. That shows the tests above would notice them.
- **Mutation checks** (each restored afterwards; all tests pass again):

  | Mutation | Tests that fail |
  |---|---|
  | Eligibility check not skipped | `AiModeButtonShowsWithoutEligibility` |
  | No hook in `OpenAiMode` | `AiModeButtonAsksJatter`, `AiModeButtonOpensJatter`, `AiModeButtonKeyboardFocus` |
  | No Jatter home page with nothing typed (falls through to AI Mode) | `AiModeButtonOpensJatter` |
  | No action relabel | `AiModeButtonIsAskJatter` |
  | AI Mode announcement | `AiModeButtonKeyboardFocus` |
  | AI Mode placeholder kept | `NoAiModePlaceholder` |
  | Non-migrated icon not relabelled | `JatterOmniboxLegacyAiModeIconBrowserTest.IsAskJatter` |
  | Menu option not offered | `AiModeButtonShowsWithoutEligibility` |
- **Not covered by tests:**
  - the right-click item's and Mac View menu item's strings;
  - the RAG bubble and sheets. They can't be built in a test without the whole RAG page-action setup, and their URL is now one call to `BuildPromptUrl`, which `jatter_core_unittests` covers (23/23).
- **Upstream browser tests**, with the feature at its default: `*AiMode*:*Aim*:*AIM*:OmniboxView*:OmniboxPopupViewViews*:*LocationBarView*:*SelectedKeyword*:*RagIngestion*` (228 tests). 225 pass. 3 time out every time:
  - `OmniboxPopupViewViewsTest.EmitTopChromeWebUIMetricsNative` (known since Stage 6);
  - `All/ResumptionRailPromoBodyTest.CheckPromoString/OnlyAim`: waits for the saved-tab-group overflow button;
  - `LensComposeboxControllerBrowserTest.AddVisualSelectionContext_DoesNotAddNonAimFollowUpSelections`: waits for the Lens side panel; the log shows a compositor animation stuck for 62 s.

  None of the three involves code this stage changes behaviour in while the feature is off. **Not checked against a build without our changes.**
- `components_unittests --gtest_filter='Jatter*:*PromptUrl*:FeaturedSearch*:TemplateURL*Starter*'`: 64/64.
- iOS:
  - `ios_jatter_omnibox_unittests`: 12/12;
  - `browser_coordinator.mm` compiles;
  - `gn check` on its target passes.
- `gn check`: `//chrome/browser/ui/omnibox:omnibox` and `//chrome/browser/ui/views/location_bar:impl` pass. `//chrome/browser/ui:ui`, `browser_tests` and `//chrome/browser/rag_ingestion:rag_ingestion_ui` report only the earlier RAG include errors, in files this stage doesn't touch.
- checkdeps passes on every touched directory, except an older error in `browser_coordinator.mm`: its fork import of `ios/chrome/browser/jatter/rag_commands.h`. Dropping `jatter_environment.h` removed one more such import.
- **Android: not compiled.** `javac` finds no syntax errors in the 6 changed files, only missing symbols, as expected without a classpath. On a Linux host, run `FuseboxCoordinatorUnitTest` and `ComposeplateUtilsUnitTest`.

**Manual verification**
- **Desktop:** Jatter.app with `--enable-features=JatterOmniboxAskRow` and a throwaway profile.
  1. On any page, click the omnibox and type "weather". "Ask Jatter" with the Jatter icon appears at the omnibox's right; no Google sign-in is needed. Its tooltip says "Ask Jatter, your AI assistant".
  2. Click it. This tab opens `/prompt?q=weather`.
  3. Type "why is the sky blue" and press Tab until the button has a focus ring, then press Enter. You get the same kind of prompt URL. With VoiceOver on, reaching it says "Ask Jatter button, press Enter to ask Jatter".
  4. Arrow to a URL suggestion, then click the button. The prompt is that URL; see the deviations.
  5. Open a new tab and focus the omnibox with nothing typed. The button shows; clicking it opens Jatter's home page.
  6. Check the placeholder in an empty focused omnibox. It is the search engine's, never "Press tab then enter to ask AI Mode".
  7. Right-click the omnibox: "Always Show Ask Jatter" is checked. Uncheck it and the button no longer appears. On Mac, re-check it from the View menu.
  8. Type "@j" + space. No button in keyword mode.
  9. On a site with the Jatter learning icon, open its bubble, type "a&b=c 15%" and press Enter. A new tab opens `/prompt?q=a%26b%3Dc+15%25`. (Corrected 2026-12-08: the live web app handles `%`; see F3.)
  10. Set chrome://flags › "Ask Jatter in the omnibox" to Disabled. The button is upstream's "AI Mode" again, and only for eligible Google users. The menus say "Always Show AI Mode".
- **Android**, on a Linux build with the flag on, after two restarts:
  1. Focus the omnibox. There's no "+" next to it.
  2. On a tablet, the page behind dims as usual instead of staying clear.
  3. In the RAG sheet, "a&b=c 15%" opens `/prompt?q=a%26b%3Dc+15%25` in a new tab.
  4. With the flag off, the "+" is back.
- **iOS** (simulator):
  1. In the RAG sheet, "a&b=c 15%" opens `https://<host>/prompt?q=a%26b%3Dc+15%25` in a new tab, with one slash before `prompt`.
  2. Spaces alone open nothing.

**Deviations from the spec and plan**
- **The feature is still off by default.** The plan put the switch in this stage, and open question 4 is unanswered. Turning it on now would:
  - send every prompt containing `%` to the web app's error page (F3; corrected 2026-12-08: wrong, the live React app handles `%`);
  - break upstream tests that assume no Jatter: the 4 `OmniboxPopupViewViewsTest` and group-header tests (Stage 2), plus every Android Fusebox and composeplate test and iOS composebox test that runs with its own feature on.

  The switch itself is one line in `components/jatter/core/jatter_features.cc`.
- **The button with nothing typed** opens Jatter's home page, as AI Mode opens its start page. Hiding it until something is typed is the alternative.
- **Arrowed-to URL suggestions become the prompt,** for the button as for the shortcut (Stage 3). Upstream AI Mode never prefills a selected URL and opens its own popup instead, for privacy: a history URL would otherwise reach Google. Here the URL is in the box when the user clicks.
- **Beyond the plan's list:**
  - the placeholder hint is removed rather than reworded;
  - the screen-reader announcement is Jatter's;
  - the "Always show" items in the right-click menu and the Mac View menu are relabelled and offered while the feature is on;
  - the non-migrated icon is patched too.
- **Android Fusebox** is turned off at `FuseboxCoordinator`'s early return, not in `LocationBarCoordinator` as the plan said. The state supplier there then stays `DISABLED`, the same as its feature-off branch. The tablet scrim and phone toolbar checks follow suit. The composeplate gate wasn't in the plan; the "hide mobile" decision covers it.
- **Tests are in `browser_tests`**, not `interactive_ui_tests`, which isn't built here. The visibility test focuses the omnibox with `RequestFocus()` and checks the focus first, so it can't pass by accident.

**Carried forward**
- **Before turning the feature on by default:** the web `%` fix (corrected 2026-12-08: not needed, see F3), then the upstream tests listed above.
- **Android:** compile, then run the Stage 4–7 tests on a Linux host.
- **Open questions 1–6** (section 6).

### On by default (2026-12-07, follow-up to Stage 7, same branch, uncommitted)

**Decisions (user, 2026-12-07):** turn `kJatterOmniboxAskRow` on by default (open question 4). Keep the button opening Jatter's home page when nothing is typed (question 7). Keep sending an arrowed-to URL suggestion as the prompt (question 8).

**What changes for users:** everything in the Stage 2–7 reports now happens without a flag on every platform. chrome://flags › "Ask Jatter in the omnibox" › Disabled (or `--disable-features=JatterOmniboxAskRow`) turns it all off again. There is still no remote switch (F4).

**Product changes**
- `components/jatter/core/jatter_features.cc`: `kJatterOmniboxAskRow` is `FEATURE_ENABLED_BY_DEFAULT`.
- `ChromeFeatureList.java`: the cached flag `sJatterOmniboxAskRow` defaults to `true`. A fresh install gets it at once. After an upgrade, Android reads the value cached by the previous run before native loads, so the list order and Fusebox follow on the second launch, while native code (the row itself) follows at once. A chrome://flags change still takes two restarts.
- `chrome/browser/flag_descriptions.h`: the description now mentions the AI Mode button and Android's "+".

**Upstream tests that assumed no Jatter**

Each turns the feature off for upstream's own checks and is marked `JATTER(omnibox-ask)`. The Jatter tests set the feature explicitly, so they are unaffected.

| Test | Why it broke | Fix |
|---|---|---|
| `OmniboxEditModelPopupTest` (unit_tests) | checks upstream's AI Mode button | fixture turns Ask Jatter off |
| `OmniboxNextAimEligibilityTest` (unit_tests) | "Always show" option is always offered with Ask Jatter | fixture turns Ask Jatter off |
| `AiModePageActionControllerInteractiveUiTest` (interactive_ui_tests) | the chip asks Jatter | fixture turns Ask Jatter off |
| `OmniboxViewViewsAIMBrowserTest` and subclasses, incl. `OmniboxViewViewsHintTextLimitingBrowserTest` (interactive_ui_tests) | no AI Mode hint with Ask Jatter | fixture turns Ask Jatter off |
| `OmniboxAimWebUiInteractiveTestBase` subclasses (`OmniboxAimWebUiInteractiveTest`, `OmniboxAimNoAutoSubmitVoiceTest`, `OmniboxAimSearchFulfillmentTest`) | the AI Mode button no longer opens the AI Mode popup | base fixture turns Ask Jatter off |
| `OmniboxApiTestBase` subclasses (extension omnibox API, interactive_ui_tests and Android's android_browsertests) | they count rows; Ask Jatter adds one | base fixture turns Ask Jatter off |
| `OmniboxPopupViewViewsTest` and subclasses (browser_tests and interactive_ui_tests; the shared fixture in `omnibox_popup_view_views_test.{h,cc}`) | they count rows (the 4 failures from the Stage 2 report) | fixture turns Ask Jatter off; it gained an out-of-line constructor and destructor |
| Android: `FuseboxCoordinatorUnitTest`, `ComposeplateUtilsUnitTest`, `LocationBarMediatorTest` (class level); `LocationBarFocusScrimHandlerTest.testTransparentScrim`, `OmniboxSuggestionsDropdownUnitTest.testToolbarPosition`, `UploadImagePreviewCoordinatorUnitTest.testSearchBoxHeight_ComposeplateV2` (method level) | Fusebox and composeplate are off with Ask Jatter; the bottom-toolbar list is reversed | `@DisableFeatures(JATTER_OMNIBOX_ASK_ROW)`. The Stage 7 Jatter tests in those classes enable it per method, which wins. |
| iOS EarlGrey: `composebox_egtest.mm`, `inttest/composebox_inttest_egtest.mm` | the composebox is off with Ask Jatter | `features_disabled` in `appConfigurationForTestCase`, plus the `//components/jatter/core` dep in both `BUILD.gn` |

- Build deps (marked): `//components/jatter/core` added to `chrome/browser/ui/omnibox:unit_tests` and `:interactive_ui_tests`, `//chrome/test:test_support`, `interactive_ui_tests` and `android_browsertests`.
- **Found along the way, not caused by the switch:** `TemplateURLServiceTest.ActiveTemplateURLsOnStartupHistogram` has failed since Stage 2. `@jatter` (starter-pack ID 100) has no `BuiltinEngineType` of its own, so `TemplateURL::GetBuiltinEngineType()` files it under `KEYWORD_MODE_NON_BUILT_IN`, and the startup histogram counts 2 active non-builtin engines. The test now expects 2. The only other user of that type outside metrics is the "@" list icon, which Stage 6 already special-cases. A new enum value would be cleaner but conflicts with upstream's enum on every rebase. Jatter builds don't upload UMA to Google anyway.

**Tests**
- `components_unittests --gtest_filter='*Omnibox*:*Autocomplete*:*Provider*:*TemplateURL*:*TemplateUrl*:*Keyword*:*Shortcut*:*StarterPack*:*Search*:*Jatter*:*Featured*:*Classifier*:*Suggest*'` with the default on: 3671/3671. Nothing under `components/` changed after that run apart from the tests listed above, which live in `chrome/` and `ios/`.
- iOS `ios_jatter_omnibox_unittests`: 12/12.
- `unit_tests`, filter `*Omnibox*:*Autocomplete*:*TemplateURL*:*TemplateUrl*:*SearchEngine*:*Keyword*:*Shortcut*:*StarterPack*:*AiMode*:*Aim*:*AIM*:*BrowserAction*:*MainMenu*:*Composebox*:*Searchbox*:*Realbox*:*LocationBar*:*Jatter*` (911 tests). Two tests failed because of this branch; both are fixed and pass: the histogram above and `OmniboxNextAimEligibilityTest.ShouldShowAimContextMenuOption`.
  - Everything else that fails, fails identically with the feature off.
  - **Pre-existing, not fixed:** many `unit_tests` crash in `TestingProfile` set-up or teardown, so their results can't be seen in a normal run.
    - First cause: the fork's `JatterAnalyticsServiceDesktop` calls `metrics::DesktopSessionDurationTracker::Get()`, which DCHECKs when the tracker isn't initialized (unit tests never initialize it). In this filter, 83 tests crashed or never ran, nearly all because of it.
    - With that patched locally to `IsInitialized()` (reverted afterwards), 47 still crash at teardown: `storage_partition_impl.cc:1150 DCHECK failed: on_browser_context_will_be_destroyed_called_`. The cause was not investigated.
    - Running every test in its own process (`--test-launcher-batch-limit=1`) shows each body's assertions. Apart from the two fixed above, none of them fail.
- `interactive_ui_tests`, filter `*AiMode*:*Aim*:*AIM*:*Omnibox*:*LocationBar*:*HintText*` (184 tests), one job at a time. The 19 failures caused by Ask Jatter (rows above) now pass. 36 fail identically with the feature off: Reading Mode chips, NTP-replacement extensions, focus stealing, split view, `PressingChipWithMouseOpensAiMode`, two placeholder tests and others. Most likely the fork's NTP and this Mac's window handling; not investigated.
- `browser_tests`, filter `JatterOmnibox*:SettingsTest.JatterAiPage:*AiMode*:*Aim*:*AIM*:*Omnibox*:*Autocomplete*:*LocationBar*:*SelectedKeyword*:*Keyword*:*SearchEngine*:*TemplateURL*:*Realbox*:*Searchbox*:*Composebox*:*StarterPack*:*RagIngestion*:*BrowserAction*` (1,329 tests).
  - 341 fail with the default on. Rerun with the feature off, 340 fail the same way (mostly WebUI `CrComponents*`/NTP tests, Lens, search-engine choice and Reading Mode).
  - The one difference, `SearchEngineChoiceDialogBrowserTest.BackgroundTab`, passes 3/3 both ways when run alone. It is load-related flakiness.
  - All 26 `JatterOmnibox*` tests, `SettingsTest.JatterAiPage` and the 25 `RagIngestion*` tests pass. So do the popup tests that count rows, except the known `EmitTopChromeWebUIMetricsNative` timeout.
- `gn check` passes for `//chrome/browser/ui/omnibox:*`, `//chrome/test:test_support`, `:unit_tests` and `:interactive_ui_tests`. checkdeps passes on every touched directory. clang-format is clean. GN format reports only older fork lines in `chrome/test/BUILD.gn` (the RAG entries).
- **Not run:**
  - Android (no Linux host): `javac` finds only missing-symbol errors in the changed Java tests.
  - iOS `ios_chrome_unittests` (about 25,600 build steps) and the EarlGrey suites. A search found no other iOS unit test that turns the composebox on. The two other EarlGrey files that mention it (`ntp_home_egtest.mm`, `toolbar_egtest.mm`) branch on `isComposeboxIOSEnabled` at run time.

**Manual verification:** the Stage 2–7 steps, without the `--enable-features` switch. Also check that chrome://flags › "Ask Jatter in the omnibox" › Disabled brings upstream back: no row, AI Mode button and placeholder for eligible Google users, the Android "+" (after two restarts) and the iOS composebox.

**Still open**
- ~~The web `%` bug (F3).~~ Corrected 2026-12-08: there is none in the live web app; see F3.
- Android: compile and run on a Linux host.
- None of section 6's questions are open; all were answered by 2026-12-08.

### Inline-completed searches (2026-12-17, branch `development`)

**Request (user, 2026-12-17):** when the omnibox inline-completes a search (typing "tallest tree" shows "tallest tree in the world"), the Ask Jatter row, the shortcut and the location bar button should ask the completed search, as Enter searches it. Until now all three asked only the typed text: Stage 2's row was built from the input, and Stage 3's shortcut copied Ctrl+Enter's rule. Upstream's own AI Mode button already used the completed text (`current_match_.contents`).

**What changes**
- `jatter::InlineCompletedSearch(typed, default_match)` (`jatter_match_placement.{h,cc}`): the typed text followed by the default match's `inline_autocompletion`, when the default is a search for the query. That excludes another engine's searches (`SEARCH_OTHER_ENGINE` or a `KEYWORD` transition), calculator, clipboard and voice rows, and Jatter prompt URLs. URL and title completions ("exam" completing to example.com) give nothing, so Ask Jatter keeps the typed text there.
- `JatterProvider::PromptText()` wraps it. `PlaceMatch()` rebuilds the row with that text once the sorted result's default match is known; `Start()` only sees the typed text.
- Placement rule 4 gains a first case: a row that follows a completed search goes directly below the default match, whichever way `prefers_jatter` points. Rule 5 then takes the default's group and its relevance minus 1. Rule 3 (R2) is unchanged: a completed search stays the default, and Enter still searches, even with the Enter setting on Ask Jatter.
- `OmniboxEditModel::AskJatter()`, behind the shortcut and the AI Mode button: with no temporary text it asks `JatterProvider::PromptText(user_text_, &current_match_)`. `current_match_` is the default match the omnibox shows, and the controller clears it together with the displayed completion. An arrowed-to row still sends its own text.
- Deleting the completion (Backspace or Delete) makes upstream rerun autocomplete without one, so the row goes back to the typed text.
- iOS and Android need no change: they draw the row the shared provider builds, and they have no shortcut or button.
- M159 has no `prefix_autocompletion` (split autocompletion is gone), so a completion only ever follows the typed text.

**Tests** (Mac, `out/staging_debug`, 2026-12-17)
- `components_unittests`: new `JatterMatchPlacementTest` cases (the completed query; only searches complete the prompt; the row follows a completed search with either preference; a completed search that isn't the default doesn't count), `JatterControllerTest` cases through the controller (asks the completed search; with the Enter setting on Ask Jatter the completed search stays the default; a URL completion keeps the typed text) and `JatterPromptTextTest.FollowsOnlyACompletedSearch`. The Jatter filter passes 54/54, and the omnibox filter from "On by default" passes in full (5,074 tests at M159).
- `browser_tests`: new `JatterOmniboxBrowserTest.ShortcutAsksTheCompletedSearch`, `AiModeButtonAsksTheCompletedSearch` and `ShortcutSkipsUrlCompletions`. browser_tests' providers never complete a search by themselves, so these hand the edit model a completing default match through `OnPopupDataChanged()`, as the controller does. `JatterOmnibox*` passes 33/33.
- `gn check` passes for `//components/omnibox/browser:*`, `//chrome/browser/ui/omnibox:*` and `//chrome/test:browser_tests`; clang-format is clean.
- **Not run:** iOS `ios_jatter_omnibox_unittests`, Android (no Linux host), broader `browser_tests` filters, and a manual check with live Google suggestions.

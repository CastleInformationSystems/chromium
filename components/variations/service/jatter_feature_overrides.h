// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_VARIATIONS_SERVICE_JATTER_FEATURE_OVERRIDES_H_
#define COMPONENTS_VARIATIONS_SERVICE_JATTER_FEATURE_OVERRIDES_H_

namespace variations {

// Features that Jatter builds force off, in the --disable-features format.
//
// Jatter builds apply testing/variations/fieldtrial_testing_config.json and
// have no variations server, so the config is the only way upstream turns
// in-development features on, and nothing can turn them off remotely.
// VariationsFieldTrialCreator registers this list right after the command
// line's overrides, before the config is applied, so:
// - the config skips every experiment that enables or disables one of these
//   features (as it does for features overridden on the command line), along
//   with that experiment's other features;
// - --enable-features and chrome://flags still turn a feature back on.
//
// Decisions D5, D6 and D8 in docs/jatter/chromium-159-merge-plan.md. Each D6
// entry is explained in docs/jatter/m159-testing-config-review.md, the D8
// entry in docs/jatter/m159-strings-review.md.
inline constexpr char kJatterDisabledFeatures[] =
    // D5: the first run is Jatter's own, as in M147, not Chrome's redesign.
    // The revamp needs FirstRunDesktopRefresh, which 159 enables by default
    // on Windows (M147 had it off everywhere).
    "FirstRunDesktopRefresh,"
    "FirstRunDesktopRevamp,"
    "PreFirstRunDesktopRefresh,"
    // D6, AI settings page (review section 1): Google AI features that 159
    // shows on Jatter's "AI in Jatter" page.
    "ContextualCueingV2,"           // 1.1 Suggestions for Gemini in Chrome.
    "Indigo,"                       // 1.2 Google's image replacement.
    "GoogleSearchAiModeWorkspace,"  // 1.3 Link to AI Mode's Workspace apps.
    "SkillsEnabled,"                // 1.4 Saved prompts for Gemini.
    "Dictation,"                    // 1.5 Speech sent to Google's service.
    // D6, Gemini in Chrome (review section 2): Jatter's assistant is Ask
    // Jatter. Turning off the master switch also makes Gemini in Chrome's
    // other features inert. On Android, the testing config's GlicAndroid
    // study is skipped with it, so Chrome's bottom toolbar stays off.
    "Glic,"
    // D6, contextual tasks and agents (review section 3). Contextual tasks
    // (Google's AI Mode in a side panel) shows if any of its four flags is
    // on; Lens then uses its own side panel.
    "ContextualTasks,"
    "ContextualTasksRearchitecture,"
    "ContextualTasksSidePanel,"
    "ContextualTasksSidePanelRearchitecture,"
    // 3.3 Uploading saved passwords for Google's agents.
    "RemoteActorCredentialSharing,"
    "RemoteActorCredentialSharingSearch,"
    // 3.4 To-do suggestions from tabs, made on Google's servers.
    "ContextHub,"
    // D6, the omnibox (review section 4). 4.1, AI Mode's composebox in the
    // dropdown, is turned off in code while Ask Jatter is on
    // (omnibox::IsAimPopupEnabled()).
    // 4.2 Sends the page to Google Lens without Lens's privacy notice.
    "WebUIOmniboxAskGAboutThisPage,"
    // 4.3 A Chrome omnibox over any app, from a shortcut or a status icon.
    "OmniboxEverywhere,"
    // 4.4 Google Drive and a Google sign-in promo in the "+" menu.
    "ComposeboxDriveContextMenuOption,"
    // D6, Google Lens (review section 5): keep M147's privacy notice, which
    // sends nothing to Google until the user agrees. 159 turns the
    // non-blocking notice on by default.
    "LensOverlayNonBlockingPrivacyNotice,"
    "LensOverlayNonBlockingPrivacyNoticeForImageSearch,"
    // D6, autofill (review section 6). 6.1 The Shopping category, which
    // needs a Google account. Settings also hides identity docs, travel and
    // shopping in code (settings_ui.cc, jatterShowAutofillAiCategories).
    "AutofillAiWalletShopping,"
    // D6, the rest (review section 11).
    // 11.1a Location sent to Google with searches. PlatformAgnosticXGeo is
    // on by default in 159; off, desktop sends none, as in M147, and Android
    // keeps its older Java X-Geo.
    "PlatformAgnosticXGeo,"
    "InlineLocationSignaling,"
    // 11.1b Page text extracted and kept on disk for AI features that are
    // off in Jatter.
    "AnnotatedPageContentExtraction,"
    "PageContentCache,"
    // 11.1c A Windows tip promoting Google's Search extension for Edge.
    "IPH_SearchPromotionFeature,"
    // D8 4.2.12: Android notifications asking users to come back to the
    // browser. One title is upstream's "Google recommends Chrome", which has
    // no Jatter wording. Off by default in 159 and in no study; this keeps a
    // later testing config from turning it on.
    "ReengagementNotification";

}  // namespace variations

#endif  // COMPONENTS_VARIATIONS_SERVICE_JATTER_FEATURE_OVERRIDES_H_

# Jatter M159: features to review (decision D6)

Jatter builds apply upstream's `testing/variations/fieldtrial_testing_config.json`, and 159 newly turns on 813 features through it. About 215 of them touch Jatter's surfaces. This list goes through them by surface, with a suggested on/off for each, for a decision per feature. It also takes in features that 159 turns on by default where they clash with Jatter.

**Status (2026-12-09):**
- Section 1 is decided: all five off, in the override list.
- Section 2 is decided: Gemini in Chrome off (in the override list); its other features need no override.
- Section 3 is decided: contextual tasks, password sharing with Google's agents and the context hub off (in the override list); the actor needs no override.
- Section 4 is decided: AI Mode's composebox in the dropdown is hidden in code while Ask Jatter is on; "ask about this page" without Lens's notice, the system-wide omnibox and Drive in the "+" menu are off (in the override list); search warmup and the rest need no override.
- Section 5 is decided: Lens keeps M147's privacy notice (both non-blocking notices off, in the override list); its other new features need no override.
- Section 6 is decided: the Shopping category is off (in the override list), and settings hides identity docs, travel and shopping in code; the other autofill features need no override.
- Section 7 is decided: Jatter keeps 159's GlowUp look (no override). The toolbar, tab strip and app menu still need a look on Mac and Windows.
- Section 8 is decided: Jatter keeps the WebUI toolbar buttons and the startup changes (no override). Windows still needs watching.
- Section 9 is decided: Android's first-run features need no override (Jatter's first run replaces the pages they change).
- Section 10 is decided: Gemini on iOS needs no override (inert in Jatter iOS). Its "Ask Google" app bar button goes to D4.
- Still to list: the rest of the newly enabled features.

## How to read it

- **On because** says whether upstream turns the feature on by default or a testing-config study turns it on, and on which platforms.
- **Off** means adding the feature to Jatter's override list, `kJatterDisabledFeatures` in `components/variations/service/jatter_feature_overrides.h` (decision D5 started it).
  - The testing config then skips every study that sets the feature, including that study's other features. Those are listed under **Also turns off**.
  - `--enable-features` and chrome://flags still turn a feature back on.
- **Suggested** is the browser team's suggestion. **Decision** is left blank for you.

## 1. AI settings page (chrome://settings/ai)

All five rows are new in 159. They sit on Jatter's "AI in Jatter" page next to Jatter's own controls: "Automatically learn sites you sign into" and what Enter does for Ask Jatter.

| # | Row in settings | Feature | On because | Suggested | Decision |
|---|---|---|---|---|---|
| 1.1 | Suggestions, powered by AI | `ContextualCueingV2` | Testing config | Off | Off (2026-12-09) |
| 1.2 | Indigo | `Indigo` | Testing config | Off | Off (2026-12-09) |
| 1.3 | Search AI Mode and connected apps | `GoogleSearchAiModeWorkspace` | Upstream default | Off | Off (2026-12-09) |
| 1.4 | Skills in Jatter | `SkillsEnabled` | Upstream default and testing config | Off | Off (2026-12-09) |
| 1.5 | Dictation | `Dictation` | Testing config | Off | Off (2026-12-09) |

**Checked in a build:** with all five in the override list, M159 shows none of the rows, with no command-line flags.
- chrome://version's "Command-line variations" lists every feature in the override list (16 after section 3) under `--disable-features`.
- All five rows disappeared.
- Jatter's two controls stayed.
- The debug build logged no DCHECKs.

### 1.1 Suggestions, powered by AI: `ContextualCueingV2`

- **What it does:** it suggests opening Gemini in Chrome on pages where Gemini might help, using page classifiers (education, shopping). The row opens a subpage to manage these suggestions.
- **In Jatter:** Gemini in Chrome's own settings don't appear in this build, so the suggestions point to a feature Jatter doesn't offer.
- **On because:**
  - The testing config's `ContextualCueingV2` study turns it on, on Mac, Windows, Linux and ChromeOS.
  - Off by default.
  - Not in M147's config.
- **Also turns off:**
  - `GlicContextualCueV2ActiveUserBackoff`, `GlicContextualCueingV2AutoSubmit` and `IndigoContextualCueingV2`, all part of the same suggestions.
  - The study also lists `ContextualCueingV2MultiSource` and `ContextualCueingV2AllowOverridingUcbScoring`, but they're on by default, so skipping the study doesn't change them.
- **Suggested:** off.

### 1.2 Indigo: `Indigo`

- **What it does:** it's Google's experimental image-replacement feature. It calls a Google API with the user's Google account and can open Gemini in Chrome.
  - The row reads "Manage your Indigo data".
  - It opens `https://www.google.com/saves`, a URL the study sets.
- **On because:**
  - The testing config's `Indigo` study turns it on, on Mac, Windows, Linux and ChromeOS.
  - Off by default.
  - Not in M147's config.
- **Also turns off:**
  - `ImageReplacement`, Blink's support for replacing images on a page;
  - `IndigoComponent`, `IndigoMetadataKeywordHeuristic` and `IndigoOpenGlic`.
- **Suggested:** off.

### 1.3 Search AI Mode and connected apps: `GoogleSearchAiModeWorkspace`

- **What it does:** the row links to `https://myactivity.google.com/search-services/apps`. That's where Google Search's AI Mode connects to Workspace apps such as Drive.
- **On because:** 159 turns it on by default. It isn't in the testing config, so only the override list turns it off.
- **Also turns off:** nothing else.
- **Suggested:** off. It's a setting for Google's AI Mode, not for anything in Jatter.

### 1.4 Skills in Jatter: `SkillsEnabled`

- **What it does:** Skills are saved prompts for Gemini in Chrome. The row opens a subpage to manage them.
  - It says "Jatter" only because M147's rebranding replaced "Chrome" in the string.
  - Decision D8 says Google services keep their own names.
- **On because:**
  - 159 turns it on by default on Mac, Windows and ChromeOS.
  - The testing config's `Skills` study adds Linux.
  - The study was in M147's config too, but M147 had no settings row for it.
- **Also turns off:** the chrome://skills page and syncing of Skills, which sit behind the same flag.
- **Suggested:** off.

### 1.5 Dictation: `Dictation`

- **What it does:** it types what the user says into text fields.
  - The audio goes to a Google cloud speech service, through a connector extension that Google's component updater delivers.
  - On pages Google marks eligible, it also sends page context.
- **In Jatter:** the row says "Jatter uses your microphone to capture your voice…". Under decision D8, a disclosure must name Google when data goes to Google.
- **On because:**
  - The testing config's `Dictation` study turns it on, on Mac, Windows, Linux and ChromeOS.
  - Off by default.
  - Not in M147's config.
- **Also turns off:** nothing else.
- **Suggested:** off.

## 2. Gemini in Chrome (`Glic*`): desktop and Android

Gemini in Chrome is Google's assistant built into the browser:
- a Gemini button in the toolbar or tab strip and a Gemini panel;
- "Ask Gemini" on selected text;
- sharing the page with Gemini;
- Gemini acting on pages for the user (the "actor").

It needs a Google account signed in to the browser.

**What a Mac build does today** (staging debug build, fresh profile):
- Gemini in Chrome is switched on: 159 turns it on by default, as M147 did on Mac and Windows. It passes the country and locale checks.
- The one check it fails is "Primary account not capable": there's no Google account.
  - None of Jatter's Mac build configurations sets a Google OAuth client, so nobody can sign a Google account in to the browser.
  - So no Gemini entry point appears, and nothing goes to Gemini's servers.
- Some of its parts still start at launch: the warming scheduler, which preloads Gemini once it's usable, and the setup for "Select text to ask Gemini".

| # | Feature | On because | Suggested | Decision |
|---|---|---|---|---|
| 2.1 | `Glic`, the master switch | Upstream default on Mac, Windows, ChromeOS and, new in 159, Android; testing config on desktop and Android | Off | Off (2026-12-09) |
| 2.2 | 32 other Glic features | Testing config or upstream default | No override: inert with 2.1 off | No override (2026-12-09) |

Seven more Glic features belong elsewhere:
- **Already off through section 1:** `GlicContextualCueV2ActiveUserBackoff` and `GlicContextualCueingV2AutoSubmit`, in the `ContextualCueingV2` study.
- **The actor** (Gemini acting on pages), which code outside Gemini in Chrome also uses. They'll be listed with contextual tasks:
  - `GlicActor`, `GlicActorUi`, `GlicActorUiMagicCursor` and `GlicActorObservationDelayExcludeAdFrameLoading`;
  - `GlicCrossOriginNavigationGating`;
  - `GlicBulkDataEntrySupport`.
- **The page-context fetcher**, which runs even with Gemini in Chrome off: `GlicEmbeddedPdfBytesExtraction`. It'll be listed with whatever uses the fetcher.

### 2.1 Gemini in Chrome: `Glic`

- **What turning it off does:**
  - Every Gemini entry point first asks Gemini in Chrome's availability check (`GlicEnabling`), and with the switch off that check fails whatever the account.
  - So there's no Gemini button, panel, settings section or "Ask Gemini" menu item, and nothing is preloaded.
- **Checked in a build:** with `Glic` in the override list and no flags, Gemini in Chrome reports "Feature disabled". Earlier, with `--disable-features=Glic`, which works like the override list:
  - Gemini in Chrome reports "Feature disabled".
  - The warming scheduler and the text-selection setup no longer start.
  - The browser contacts the same servers.
  - Ask Jatter and the settings pages are unchanged, and the debug build logged no DCHECKs.
- **Why off:**
  - Ask Jatter is Jatter's assistant.
  - Turning Gemini off keeps it out even if something later makes a Google account available, or turns on its entry points for signed-out users. The flag for those, `GlicShowForSignedOut`, is on by default on Android.
- **Also turns off:**
  - **Mac, Windows, Linux:** the `GlicDogfood` study sets only `Glic`.
  - **Android** (new in 159): the `GlicAndroid` study also turns on Chrome's bottom toolbar and related changes. Skipping it puts back each feature's default:
    - back to off, as in M147: `AndroidBottomBar`, `BottomControlsJankImprovement`, `BrowserControlsExtraHideGestures`, `BrowserControlsLockoutDuration`, `ContextualCueing`, and the bottom toolbar's in-product help (`IPH_AndroidBottomBarEducation`, `IPH_AndroidBottomBarEducationTooltips`);
    - still on, because that's their default: `AndroidPageInfoAsAppMenuItem`, `CompositorViewShrinkWhenKeyboardHidden`, `TabBottomSheet`, `IPH_SiteControls`, `GlicRollout` and `GlicActor`;
    - unchanged: `IPH_AndroidBottomBarAddressBar`, which the study keeps off, is off by default.
    - **The Android owner should confirm.**
  - **Desktop-class Android devices:** the browser also turns Glic on in code (`chrome_browser_field_trials.cc`). The override list still wins, because only the first override for a feature takes effect, and the list is registered first.
- **Suggested:** off, on every platform.

### 2.2 The other Glic features

With 2.1 off, each of these is checked only by Gemini in Chrome's own code, or by code that first asks whether Gemini in Chrome is available. So none needs an override. Grouped by what they change:

- **Entry points and first run:**
  - `GlicActionFirstFRE`, `GlicMessageFirstFre`, `GlicMarketingAutoOpen`;
  - `GlicHorizontalTabToolbarButton`, `GlicTextSelectionContextMenu`, `GlicSelectionPrompt`;
  - `GlicShowNotTellTutorials`, `GlicSummarizeVideoSuggestion`, `GlicHotkeyLocalScope`;
  - `GlicZeroStateSuggestions`, `GlicZeroStateSuggestionsPreconnectWithoutCredentials`.
- **The Gemini panel and its loading:**
  - `GlicWarming`, `GlicContentsInitiallyHidden`, `GlicNoWebview`;
  - `GlicCSPConfig`, `GlicForceNonSkSLBorder`, `GlicDisableHfcr`;
  - `GlicReuseCookies`, `GlicCookieSyncOnTokenChange`, `GlicCookieSyncEarlyNoStartup`.
- **Gemini's features and settings:**
  - `GlicShareImage`, `GlicVoice`, `GlicPersonalContext`, `GlicGeminiInstructions`;
  - `GlicDaisyChainNewTabs`, `GlicWebActuationSettingsToggle`, `GlicWebContinuity`;
  - `GlicBackgroundActuation`, `GlicBackgroundActuationTabGroupSync`.
- **Eligibility and rollout:** `GlicRollout` and `GlicUserStatusCheck`.
  - `GlicRollout` also adds a module to Chrome's "What's New" page, which only Google Chrome-branded builds have.
- **Needs Google sync:** `GlicExperimentalTriggering` tells the user's other synced devices that this one can start Gemini. Jatter has no Google sync.

## 3. Contextual tasks, the actor, and related agent features

Contextual tasks is Google's AI Mode in a side panel next to the page. It answers questions about the current page, stays open while the user browses, and can share tab content with Google. 159 rebuilt it: a new side panel, tab sharing, a Google-branded toolbar button, and an app menu item. Google Lens results also open in it.

**What a Mac build does today** (staging debug build, fresh profile, Gemini in Chrome off):
- **It's switched on** by the testing config, as in M147.
- **The AI Mode check passes.** At every launch the browser asks Google whether the user can use AI Mode (`https://www.google.com/async/folae`), and Google says yes, including for the multimodal composebox ("fusebox"). It says no to "cobrowsing".
- **No Google account is needed.** Contextual tasks lets signed-out users open its side panel. The default that allows it is `allow-signed-out` on `LensSidePanelUnification`.
- **159's new app menu item should appear.** Every condition for it is met, so Jatter's app menu should show **"Ask about this page"**.
  - It opens Google's AI Mode about the page and sends the page to Google.
  - Upstream's label is "Ask Google about this page". The merge's rebranding dropped "Google", so in Jatter the item reads like Ask Jatter.
  - That label is a D8 strings problem either way.
  - Not seen on screen: this test setup can't read native menus.
- **Nothing at idle:** with contextual tasks on or off, the browser makes the same requests and records the same metrics.
- **Not reachable by URL:** `chrome://contextual-tasks` refuses to load directly.

| # | Feature | On because | Suggested | Decision |
|---|---|---|---|---|
| 3.1 | Contextual tasks: `ContextualTasks`, `ContextualTasksRearchitecture`, `ContextualTasksSidePanelRearchitecture`, `ContextualTasksSidePanel` | Testing config; all four are off by default | Off | Off (2026-12-09) |
| 3.2 | 23 other contextual-tasks features | Testing config | No override: inert with 3.1 off | No override (2026-12-09) |
| 3.3 | Sharing saved passwords with Google's agents: `RemoteActorCredentialSharing`, `RemoteActorCredentialSharingSearch` | Testing config, new in 159 | Off | Off (2026-12-09) |
| 3.4 | Context hub: `ContextHub` | Testing config, new in 159 | Off | Off (2026-12-09) |
| 3.5 | The actor: 12 features | Upstream default and testing config | No override: nothing can start an actor task | No override (2026-12-09) |

### 3.1 Contextual tasks

- **Which flags:** the browser shows contextual tasks if any one of the four flags is on, so the override list needs all of them.
  - The testing config turns on `ContextualTasks` with `ContextualTasksDesktop` (Mac, Windows, Linux, ChromeOS; also in M147).
  - It turns on the two rearchitecture flags with `ContextualTasksRearchitecture` (new in 159).
  - On iOS it turns on `ContextualTasks` with `IOSAimCobrowse` (new in 159).
  - `ContextualTasksSidePanel` is in no study today. It's listed so a later 159 patch can't bring the panel back through it.
- **What turning it off does:**
  - The side panel is unavailable, so the "Ask about this page" menu item and the toolbar button don't appear.
  - Google Lens falls back to its own side panel (`LensSearchController::ShouldEnableContextualTasksRouting`), so Lens keeps working.
  - The AI Mode check at launch belongs to the omnibox and doesn't change.
- **Checked in a build:** with the four flags in `--disable-features`:
  - the same requests and metrics at idle;
  - Ask Jatter unchanged;
  - no DCHECKs.
- **Also turns off:**
  - **Desktop:** `ContextualTasksRearchitecture` also turns on `ApiContextualTasksPrivate` (contextual tasks' own extension API), `BackForwardCacheForComponentExtensionFrames`, `LensComposeboxIdentityDelegation` and `OmitNativeFrameOnShadowlessMenus`. All are off by default and new in 159, so they stay off, as in M147.
  - **iOS:** `IOSAimCobrowse` also turns on `AimCobrowse`, `AimCobrowseWebSelectionSearch` and `ContextManagementInComposebox`. All are off by default, so AI Mode cobrowsing stays out of the iOS composebox.
    - That fits D4, which hides the composebox's AI Mode entry points.
    - **Check with D4's design** whether Ask Jatter's row needs `ContextManagementInComposebox`.
- **Suggested:** off, on every platform. Ask Jatter is Jatter's way to ask about a page.

### 3.2 The other contextual-tasks features

Each is read only by contextual tasks' own code, or by code that first asks whether its side panel is available. So none needs an override with 3.1 off.

- **Toolbar button and pinning:**
  - `EnableContextualTasksPinButtonInToolbar`, `EnableContextualTasksPinButtonOnSrp`, `ContextualTasksPinningV2`;
  - `ContextualTasksEphemeralBrandedEntryPoint`, `ContextualTasksEphemeralButtonAutoDismiss`, `ContextualTasksEphemeralButtonContextMenu`, `ContextualTasksEphemeralPinButtonRefactor`;
  - `ContextualTasksPinnedButtonActiveIndicator`, `ContextualTasksPinningStringVariants`, `ContextualTasksUnifyPinButtonLogos`;
  - `ContextualTasksEnableSpatialModelToolbarLayout`, `ContextualTasksHideMenuOnAiPage`.
- **Side panel behaviour:**
  - `ContextualTasksBackButtonExpandsSidePanel`, `ContextualTasksClobberActiveTab`, `ContextualTasksSidePanelTabState`;
  - `ContextualTasksSidePanelDefaultRight`, which sets only this panel's side;
  - `ContextualTasksCookiePrefetch`, `ContextualTasksUploadChunking`.
- **Tab sharing:** `ContextualTasksContext`, `ContextualTasksContextLogging`, `ContextualTasksContextMqlsLogging`.
- **Entry points:** `ContextualTasksUpdatedEntryPoints`.
  - Its menu items need the side panel, so they're hidden with 3.1 off.
  - It still changes Lens's menu label from "Search this tab with Image Search" to "Search with Image Search".
- **Extension API:** `ApiContextualTasksPrivate`, also listed in 3.1.

### 3.3 Sharing saved passwords with Google's agents

- **What it does:**
  - It lets `gemini.google.com` and `search.google.com` ask the browser to upload saved passwords to Google's servers ("Passbox"), so Google's agents can sign in for the user.
  - It works through those websites, whether Gemini in Chrome is on or off.
  - `RemoteActorCredentialSharing` is for Gemini; `RemoteActorCredentialSharingSearch` is for Google Search.
- **In Jatter:**
  - The service depends on the browser's Google account, which Jatter doesn't have, so the upload probably can't complete. That wasn't checked.
  - The browser still offers the interface to those pages.
- **On because:**
  - The `RemoteActorCredentialSharing` study covers Mac, Windows, Linux, ChromeOS and iOS.
  - The `RemoteActorCredentialSharingSearch` study covers Mac, Windows, Linux and ChromeOS.
  - Both are off by default, and both studies are new in 159.
- **Also turns off:** nothing else.
- **Suggested:** off. Jatter's password manager shouldn't hand passwords to Google's agents.

### 3.4 Context hub: `ContextHub`

- **What it does:** it builds to-do suggestions from the user's open tabs and tab groups, using a model run on Google's servers (optimization guide model execution).
- **On because:** the testing config's `ContextHubExplorations` study (Mac, Windows, Linux, ChromeOS), new in 159. Off by default.
- **Also turns off:** `AutoTodos`, from the same study.
- **Suggested:** off.

### 3.5 The actor

The actor is the part of the browser that lets an AI agent click, type and navigate for the user. Its features:
- `GlicActor`, `GlicActorUi`, `GlicActorUiMagicCursor`, `GlicActorObservationDelayExcludeAdFrameLoading`;
- `GlicCrossOriginNavigationGating`, `GlicBulkDataEntrySupport`, `ActorPageToolTimeout`;
- `EnterpriseExtensionActorAttribution`, `BrowsingHistoryFilterByActor`;
- on Android, `ActorLiveNotification`, `ActorNotificationIntentRouting`, `ActorStepProgressNotification`.

- **Why no override:** with Gemini in Chrome off (2.1) and contextual tasks off (3.1), nothing in a Jatter build can start an actor task. The other starters are all inactive:
  - TTC (`ttc::kTtc`) is off by default;
  - an extension API needs the `--extension-actor-api` switch;
  - remote actuation (`BrowserActuator`) is off by default.
- **Why keep the service:**
  - Other parts of the browser ask the actor service whether an agent is acting, such as the password manager, permissions and WebID.
  - Turning `GlicActor` off would make them handle a missing service, a path Jatter doesn't test, for no gain.
- **History:** `BrowsingHistoryFilterByActor`'s History filter shows only when Gemini's web actuation is available, so it stays hidden.

## 4. The omnibox and composebox

Jatter's own omnibox work is the Ask Jatter row, its shortcut, `@jatter`, and the location bar's AI Mode button, which asks Jatter (`docs/jatter/omnibox-ask-jatter-plan.md`, Stage 7). This section looks for new routes to Google's AI Mode or Lens that go around those.

**What 159 changes by default, outside the testing config:**
- The omnibox dropdown is now a WebUI page (`WebUIOmniboxPopup`).
- It can turn into Google's AI Mode composebox (`WebUIOmniboxAimPopup`). Both are on by default.
- M147 used the views dropdown, which has neither.

| # | Feature | On because | Suggested | Decision |
|---|---|---|---|---|
| 4.1 | The dropdown's "+" button, a route to Google's AI Mode | Upstream default (`WebUIOmniboxAimPopup`) | Hide it while Ask Jatter is on (a code change) | Done in code (2026-12-09) |
| 4.2 | "Ask about this page" without Lens's privacy notice: `WebUIOmniboxAskGAboutThisPage` | Testing config, new in 159 | Off | Off (2026-12-09) |
| 4.3 | System-wide omnibox: `OmniboxEverywhere` | Testing config, new in 159 (Mac, Windows) | Off | Off (2026-12-09) |
| 4.4 | Google Drive and a Google sign-in promo in the "+" menu: `ComposeboxDriveContextMenuOption` | Testing config, new in 159 | Off | Off (2026-12-09) |
| 4.5 | Search warmup: `Prewarm` and its new triggers | Upstream default; testing config, as in M147 | No override | No override (2026-12-09) |
| 4.6 | 21 other desktop omnibox and composebox features | Testing config | No override | No override (2026-12-09) |

Android- and iOS-only features are listed at the end of the section for their owners and D4. Lens and autofill features have their own sections.

### 4.1 The dropdown's "+" button

- **What it does:**
  - When Google says the user can use AI Mode and its composebox ("fusebox"), the dropdown shows a "+" button.
  - Its menu adds tabs, files or images, or picks Deep Search.
  - Each choice opens Google's AI Mode composebox inside the dropdown, because "adding a context always opens the AI Mode popup" (`OmniboxEditModel::ShouldOpenAimPopup`). Submitting sends the query and the context to Google.
- **In Jatter:**
  - Google says a Jatter build is eligible: at launch, `is_eligible` and `is_fusebox_eligible` are both 1.
  - The "+" also needs `omnibox.show_ai_mode_omnibox_button`, which is on by default. In Jatter that's the "Always Show Ask Jatter" pref.
  - Stage 7 rerouted the AI Mode *button* to Ask Jatter.
  - Its code deliberately leaves the "+" to AI Mode: "The '+' menu and adding page context (kContextMenu) stay AI Mode's" (`OmniboxEditModel::OpenAiMode`).
  - Back then M147 didn't show this "+" by default. The omnibox plan's R5 decision rerouted the desktop button and hid the mobile "+" (Android Fusebox, iOS composebox).
- **Checked:**
  - A temporary interactive UI test with Ask Jatter on and AI Mode eligible: the "+" renders in the dropdown.
  - Upstream's own test, with Ask Jatter off, shows that choosing Deep Search from it opens Google's AI Mode composebox (`ClassicContextMenuOpensDeepSearch`).
  - With Ask Jatter on, the test harness couldn't click it, because the dropdown stopped answering the harness once Jatter's row arrived. So the click is still worth trying by hand: type a letter in the omnibox and look for "+" at the dropdown's bottom left.
- **Done (2026-12-09), in Jatter's omnibox code:**
  - `omnibox::IsAimPopupEnabled` returns false while Ask Jatter is on. The "+" and the location bar's add-context button are hidden, and the omnibox placeholder stays the search engine's.
  - `OmniboxEditModel::OpenAiMode` now asks Jatter for adding context (`kContextMenu`) too. Without the popup, a leftover call would otherwise open Google's AI Mode in the tab.
  - Tests:
    - `OmniboxNextAimEligibilityTest.IsAimPopupEnabledIsOffWithAskJatter`;
    - `JatterOmniboxAimEligibleBrowserTest.NoAiModeComposebox`, with `JatterOmniboxOffAimEligibleBrowserTest.AiModeComposebox` as the control;
    - `JatterOmniboxBrowserTest.AddingContextAsksJatter`.
  - Three upstream unit tests of the composebox path now turn Ask Jatter off, as other upstream fixtures already do: `OmniboxContextMenuControllerTest`, `LensOverlayQueryControllerTest.SendContextualTextQuery_AimM3Enabled_AppendsAimModeParam` and `OmniboxPopupHandlerTest.RequestsAimHintOnlyForFullWebUIOmnibox`.
  - In a build with no flags, the omnibox's `ContextualSearch` metrics at launch are gone.
- **Options considered:**
  - **Suggested, a code change in Jatter's omnibox work:**
    - `omnibox::IsAimPopupEnabled` returns false while Ask Jatter is on. That's the state upstream already handles for users Google says aren't eligible.
    - The "+" and the AI Mode composebox go away, and Ask Jatter's button is unaffected, since it asks Jatter before any AI Mode popup logic.
  - **Or the override list:** `WebUIOmniboxAimPopup` off. It has the same effect on the popup, but it also changes how the location bar sets up the dropdown, so it would need a full omnibox test pass.

### 4.2 "Ask about this page" without Lens's privacy notice: `WebUIOmniboxAskGAboutThisPage`

- **What it does:** it changes how the omnibox sends a page to Google, with the study's params:
  - Choosing an "ask about this page" suggestion grants Lens permission for the session and skips Lens's privacy notice (`Omnibox_AskGBypassPrivacyNotice`).
  - The omnibox's Lens chip opens Lens without its search box (`AskGLensChipRoute`).
  - The Lens icon and hint text change (`AskGLensIcon`, `AskGSwapIcon`, `AskGLensSearchHintText`).
  - `AskGCoBrowse` works only with contextual tasks, which is now off.
- **On because:** the testing config's `DesktopWebUIOmniboxAskGAboutThisPage` study (Mac, Windows, Linux, ChromeOS), new in 159.
- **Also turns off:** nothing else.
- **Suggested:** off. A page shouldn't go to Google without the notice that says so.

### 4.3 System-wide omnibox: `OmniboxEverywhere`

- **What it does:** a Chrome omnibox that opens over any app.
  - It opens from a keyboard shortcut, or from a status icon in the menu bar (Mac) or taskbar (Windows).
  - It has its own first-run intro (`OmniboxEverywhereFre`, on by default) and a Lens promo.
  - It keeps the browser alive in the background while it loads a profile.
- **In Jatter:** it applies on Mac and Windows when Google is the default search engine, which it is in Jatter. Its "enabled" pref defaults to on.
  - Not seen on screen: this test setup can't see native UI, and the metrics recorded nothing.
- **On because:** the testing config's `OmniboxEverywhere` study (Mac, Windows), new in 159.
- **Also turns off:** `IPH_OmniboxEverywhereLensPromo`.
- **Suggested:** off. It's a Chrome launcher that searches Google, outside Jatter's window.

### 4.4 Google Drive and a Google sign-in promo: `ComposeboxDriveContextMenuOption`

- **What it does:** it adds "Google Drive" to the "+" menu (`ComposeboxDriveContextMenuOption`) with a disclaimer. For signed-out users it adds a Google sign-in promo (`…SigninPromo`).
- **In Jatter:** nobody can sign in to Google in Jatter's builds.
  - 4.1's change hides the desktop "+".
  - Stage 7 already hides Android's "+".
  - So this is a safeguard.
- **On because:** the testing config's `ComposeboxDriveContextMenuOptionSigninPromo` study (Mac, Windows, Linux, ChromeOS) and `ComposeboxDriveContextMenuOptionAndroid` study, both new in 159.
- **Also turns off:** `ComposeboxDriveContextMenuOptionDisclaimer` and `ComposeboxDriveContextMenuOptionSigninPromo`, from the same studies.
- **Suggested:** off.

### 4.5 Search warmup: `Prewarm`

- **What it does:** it loads `https://www.google.com/search/warmup.html` in a hidden page, with the user's google.com cookies, so the first Google search is faster. The page preloads Google's doodle images.
  - New in 159, the `PrewarmZeroSuggestTrigger` study (`PrewarmDisableOnStartup`, `PrewarmZeroSuggestTrigger`) moves the trigger from startup to opening the omnibox with nothing typed.
  - In the test runs it still loaded at launch, because the new tab focuses the omnibox.
- **On because:** on by default, and the testing config's `DSEPrewarmDesktop` study already turned it on in M147.
- **Suggested:** no override. Google is Jatter's default search engine, and M147 did the same. If Jatter wants no background requests to Google, add `Prewarm` to the override list.

### 4.6 The other desktop omnibox and composebox features

None needs an override:
- **Only inside the AI Mode composebox or the "+" menu, so inert with 4.1:**
  - `ContextManagementInComposebox`, `ContextManagementInOmnibox`;
  - `LensSendUrlsInComposeboxes`;
  - `VoiceSearchCoherenceComposeboxes`, which only works with cobrowsing.
- **The persistent AI Mode button:** `ComposeboxPersistentAimButtonOmnibox`, `ComposeboxPersistentAimButtonWithX`, `ComposeboxPersistentAimButtonRealbox`, `ComposeboxRealboxOutsideClick`.
  - On Jatter's Ask Jatter chip it only changes the font.
  - The rest applies to the AI Mode composebox and to the native new tab page's search box. Jatter's new tab page is the web app.
- **Native new tab page only** (Jatter shows the web app instead): `NtpLazyLoadComposebox`, `ComposeboxRichImageSuggestionsRealbox`, `VoiceSearchCoherenceSearchbox`.
- **Inert in Jatter:**
  - `AiModePageActionOptimization` caches the AI Mode chip's icon, but Jatter's code sets Ask Jatter's icon before the cache is used.
  - `OmniboxDocumentProvider` (Drive suggestions) and `OmniboxCrossDeviceTabZeroSuggest` (tabs from other devices) need a Google account or Google sync.
- **Dropdown plumbing:**
  - `OmniboxWebUIDeferShowUntilVisualStateReady`, `OmniboxWebUIPopupHideOnCreation`, `ComposeboxUnselectMatchOnTabExit`;
  - `DisableComposeboxWarmupRequests`, which removes requests.
  - `OmniboxAimPopupDeferCreation` and `OmniboxWebUIPopupDeferCreation` come with the WebUI reload button study, which gets reviewed with the WebUI toolbar buttons.
- **Security for Google sessions:** `DeviceBoundSessionsDsePrewarmer` (Mac).

### 4.7 For the Android and iOS owners (not reviewed here)

- **Android**, omnibox features new in 159's testing config:
  - Stage 7 hides the Fusebox "+", so the Fusebox ones only matter if that changes: `OmniboxFuseboxAsyncInflation`, `OmniboxFuseboxPopupVariations`.
  - The rest: `OmniboxAimOpenInNewTab`, `OmniboxEarlyInflation`, `OmniboxPostFrameAutocompleteStart`, `OmniboxPrefetchSelectedSuggestionsOmtAndroid`, `OmniboxSearchPrefetchOnEnterKeyDown`, `OmniboxVoicePlateIntent`, `ZeroSuggestPrefetchOnPageLoadAndTabSwitch`.
  - `ServeJavaCachedZeroSuggest` is turned off by its study.
- **iOS**, depending on D4's composebox design:
  - `AimButtonRefactor`, `ComposeboxAdditionalAdvancedTools`, `ComposeboxAimRichAPCExtraction`, `ComposeboxConnectedAppsSetting`, `ComposeboxDeepSearch`, `ComposeboxServerSideState`;
  - `ComposeboxPlusButtonBottomSheet` and `ComposeboxPlusButtonLargeCarousel`, which its study turns off;
  - `OmniboxPastePromoExperiment`, `OmniboxPrerenderOnTouchDown`, `OmniboxRichAutocompletion`.
  - `AimCobrowse` and `AimCobrowseWebSelectionSearch` are already off with contextual tasks (3.1).
  - `ZeroStateSuggestions`, `ZeroStateSuggestionsCentralization` and `GeminiContextualSuggestionsCues` belong to iOS Gemini.

## 5. Google Lens

Lens searches a screenshot, an image or the page with Google. M147 shipped it, and Jatter's menus call it "Image Search". Most of 159's Lens features in the testing config are the same as M147's. Here's what changes.

**Where Lens results go now:**
- 159 routes Lens results into contextual tasks' side panel, which is now off (3.1). So Lens uses its own side panel (`LensSearchController::ShouldEnableContextualTasksRouting`).
- Lens's AI Mode follow-ups (`lens::IsAimM3Enabled`) also need AI Mode's composebox in the omnibox, which is off while Ask Jatter is on (4.1).

| # | Feature | On because | Suggested | Decision |
|---|---|---|---|---|
| 5.1 | Lens's non-blocking privacy notice: `LensOverlayNonBlockingPrivacyNotice`, `LensOverlayNonBlockingPrivacyNoticeForImageSearch` | Upstream default in 159 (off in M147); testing config, new in 159 | Off | Off (2026-12-09) |
| 5.2 | 5 other new Lens features | Testing config | No override | No override (2026-12-09) |

### 5.1 Lens's non-blocking privacy notice

- **M147:** the first time someone opens Lens, a notice asks them to continue before anything is sent to Google.
- **159, non-blocking notice:** Lens opens at once.
  - Its notice reads: "When you open Image Search, the page title, URL, and content, including PDFs, will automatically be sent to the server."
  - If the user goes ahead without accepting, Lens grants itself permission for the session (`LensOverlayController`, `GrantPermissionForSession`).
- **Flags:**
  - `LensOverlayNonBlockingPrivacyNotice` turns this on for the Lens overlay. It's on by default in 159 and was off by default in M147.
  - `LensOverlayNonBlockingPrivacyNoticeForImageSearch` does the same for "search image" on a right-clicked image. The testing config's `ChromnientNonBlockingPrivacyNoticeForImageSearch` study (Mac, Windows, Linux, ChromeOS), new in 159, turns it on.
- **Also turns off:** nothing else.
- **Suggested:** off, both. Jatter keeps M147's notice: nothing goes to Google until the user agrees.
- **Checked in a build:** with both in the override list and no flags, chrome://version lists them, with the other 19 overrides, as disabled.
- **For D8:** Jatter shows Chromium's own Lens strings, "Image Search" and "the server", where Google Chrome's say "Google Lens" and "sent to Google".
  - Under D8 (disclosures name Google, and Google services keep their names), Lens's notice and labels should say Google Lens and Google.
  - That's a strings change, on the D8 list.

### 5.2 The other new Lens features

None needs an override:
- `LensOverlayHomeworkPageActionFocusOptimization` (`PageActionsOptimizations` study) changes focus handling for Lens's homework chip, which M147 already showed (`LensOverlayEduActionChip`).
- `LensSendUrlsInComposeboxes` is listed in 4.6.
- `IPH_OmniboxEverywhereLensPromo` goes with `OmniboxEverywhere` (4.3).
- **For the Android and iOS owners:**
  - `LensComposeboxIdentityDelegation` is off on desktop with contextual tasks (3.1); its own study turns it on for Android and iOS.
  - `LensOmnientShaderV2Enabled` is a visual effect in iOS Lens.

## 6. Autofill

159's testing config turns on 80 autofill features that M147's didn't (72 of them are new).

Jatter users have no Google account in the browser and no Google sync. So everything tied to Google Wallet, Google Payments and Autofill AI ("enhanced autofill") can't run:
- **Autofill AI** won't fill, or let anyone add an entry, without a signed-in account (`autofill_ai_permission_util.cc`, `SatisfiesAccountRequirements`). Only listing, editing and deleting entries that already exist skip that check.
- **Wallet's reminders and branding** apply to Google Payments cards only.

The rest improve how forms are filled from data saved on the device.

**What a Mac build shows** (chrome://settings/autofill, fresh profile):
- 159's autofill page groups saved info by category:
  - Password Manager, Payments, Contact info;
  - new categories: **Identity docs** (driver's licenses, identity cards, passports), **Travel** (travel info, vehicles) and **Shopping** (orders, shipments).
- **Related services:** "Password Manager", plus "Wallet" and "Account" links, which open Google Wallet and the Google Account.

| # | Feature | On because | Suggested | Decision |
|---|---|---|---|---|
| 6.1 | The Shopping category: `AutofillAiWalletShopping` | Testing config, new in 159 | Off | Off (2026-12-09) |
| 6.2 | 46 Autofill AI, Google Wallet and Google Payments features | Testing config | No override: they need a Google account | No override (2026-12-09) |
| 6.3 | 6 Google surveys about autofill | Testing config, new in 159 | No override: Jatter builds can't show them | No override (2026-12-09) |
| 6.4 | 23 local form-filling and safety features | Testing config | No override | No override (2026-12-09) |
| 6.5 | 4 Android- and iOS-only features | Testing config | For the platform owners | |

Outside the override list:
- **Identity docs and Travel** are on by default in 159. Like Shopping, they show in Jatter's settings but stay empty: nothing can be added to them or filled from them without a Google account.
  - **Decided 2026-12-09: hidden in code**, together with Shopping. Settings gets `jatterShowAutofillAiCategories`, which is false (`settings_ui.cc`). With it:
    - `route.ts` creates no `/identityDocs` or `/travel` route, so links and search can't reach them;
    - the autofill page (both versions) and its subpages leave the three categories out;
    - `shoppingIntegrationEnabled` is false too. It's also on through `AutofillAmbientAutofill`, so 6.1's override alone wouldn't hide Shopping.
  - Tests: `JatterHidesAutofillAiCategories` in `autofill_page_test.ts` and `autofill_page_index_test.ts`. Upstream's autofill settings tests set the flag to true, as upstream behaves.
  - In a build with no flags, the autofill page shows Password Manager, Payments and Contact info, and `chrome://settings/identityDocs` falls back to the main settings page.
- **The links' names (D8):**
  - The merge's rebranding turned "Google Wallet" into "Wallet" (and into "Jatter Wallet" in `IDS_SETTINGS_GOOGLE_WALLET`), "Google Account" into "Account", and "across Google products" into "across products".
  - They're Google's services, so under D8 they keep Google's names. That's for the D8 string list.

### 6.1 The Shopping category: `AutofillAiWalletShopping`

- **What it does:** it adds "Shopping" (orders, shipments) to the autofill settings page, as Google Wallet entries that Autofill AI fills.
- **In Jatter:** the category shows, but nothing can be added or filled without a Google account.
- **On because:** the testing config's `AutofillAiM5` study (all platforms), new in 159. Off by default.
- **Also turns off:** nothing else; the study sets only this feature.
- **Suggested:** off.
- Settings also hides the category in code (see above), because ambient autofill turns it on too.

### 6.2 Autofill AI, Google Wallet and Google Payments

None needs an override. Autofill AI and Wallet passes need a signed-in Google account, and the payments features need Google Payments cards, which need one too.

- **Autofill AI and Wallet passes:**
  - `AutofillAiAsyncReauthAvailability`, `AutofillAiAvailableByDefault`, `AutofillAiDedupeEntities`, `AutofillAiEditEntitiesFromSaveUpdatePrompt`, `AutofillAiNewUpdatePrompt`, `AutofillAiPrivateInferenceNoticeBottomSheet`;
  - `AutofillAiReauthRequired`, `AutofillAiServerModel`, `AutofillAiVoteForFormatStringsForFlightNumbers`, `AutofillAiWithDataSchema`, `AutofillSupportDateInput`, `IPH_AutofillAiValuables`, `SuggestionManageButtonSplitForEnhancedAutofill`;
  - `AutofillAiWalletFlightReservation`, `AutofillAiWalletPassBranding2026`, `AutofillAiWalletPrivatePasses`, `AutofillAiWalletPrivatePassesDeepLink`, `AutofillAiWalletServerProvidedDeepLink`, `AutofillAiWalletVehicleRegistration`;
  - `WalletApiPrivatePassesConsent`, `WalletApiPrivatePassesEnabled`, `SyncAutofillValuable`, `SyncAutofillValuableMetadata`, `SyncWalletFlightReservations`, `SyncWalletVehicleRegistrations`.
- **"Ambient" autofill:** `AutofillAmbientAutofill`, `AutofillAmbientAutofillFilterEntitiesWithoutSource`, `AutofillAmbientAutofillSuppression`, `SyncAutofillEntitySuppression`.
  - It goes through Autofill AI's access to the Google account's personal context.
- **Google Wallet for payments:**
  - `AutofillEnableWalletBrandingV2`, which only changes upload saves;
  - `AutofillEnableWalletReminderNotice`, `AutofillEnableWalletReminderNoticePublicPass` and `AutofillEnableWalletDisclosureNoticePublicPass`, which only apply to Google Payments cards;
  - `AutofillEnableWalletDirectOffers` and `AutofillEnableWalletDirectOffersNotificationBubble`.
- **Google Payments:**
  - `AutofillEnableBuyNowPayLater`, `AutofillEnablePayNowPayLaterTabs`, `AutofillEnableAmountExtraction`, `AutofillEnableAiBasedAmountExtraction`;
  - `AutofillEnableResurrectingPaymentsUsers`, `AutofillEnableTravelCategoryAndMerchantBenefitsFromCurinos` (card benefits);
  - `AutofillEnableOmniboxAutofill`, an omnibox chip for checkout forms;
  - `AutofillUpstreamEnforceStrikeDelay`, `AutofillSaveCardBottomSheetStrikeLimitIos`, `AutofillEnableScanCardOptionWhenNoCardsSaved`.
- **Gmail one-time codes:** `AutofillGmailOtpPreLaunchMetrics`.

### 6.3 Google surveys about autofill

`AutofillPersonalizationAndTrustAddressSurvey`, `…AutofillAiSurvey`, `…CreditCardSurvey`, `…FedCmSurvey`, `…OneTimePasswordSurvey` and `…PasswordSurvey` ask Google's survey questions after the user fills a form.

No override is needed:
- Chrome shows surveys only to users who agreed to send usage statistics (`HatsServiceDesktop::CanShowAnySurvey`).
- The toggle for that exists only in Google Chrome builds (`personalization_options.html.ts`, `_google_chrome`).
- Jatter profiles leave it unset.

### 6.4 Local form filling and safety

None needs an override. These change how Chrome recognizes and fills forms from data saved on the device:
- `AutofillAddressSuggestionsOnTypingLimitPerFieldType`, `AutofillBetterLocalHeuristicPlaceholderSupport`, `AutofillComplementCountryUsingPhoneNumber`, `AutofillDelayApcForPredictions`, `AutofillDisallowCountryCodeFilling`;
- `AutofillEnableAutofillSettingsEnterprisePolicy`, `AutofillEnableExpandIbanRegexPattern`, `AutofillExtractShadowDomIframes`, `AutofillHideSuggestionsOnFocusChange`, `AutofillIgnoreLayoutInducedScrollEvents`;
- `AutofillImproveClassificationForTwoWordLastNames`, `AutofillKeydownEditableElement`, `AutofillLabelSensitiveAutocomplete`, `AutofillMergeAddressAndAutocompleteEmailSuggestions`, `AutofillNewSuggestionGeneration`;
- `AutofillOnlyConsiderSingleFieldFormsAsSearchForms`, `AutofillPageLanguageDetection`, `AutofillRecordAutocompleteTableStats`, `AutofillRequireFocusInFrameForSuggestions`, `AutofillStricterPhoneExtensionRegex`;
- `AutofillSupportStandaloneZipCodeGlobally`, `AutofillWipeInvalidNameStructure`;
- Safe Browsing's `ClientSideDetectionCreditCardForm`, which checks credit card forms for phishing.

### 6.5 For the Android and iOS owners

- **Android:** `AutofillAndroidKeyboardAccessoryHoverPreview`, `AutofillAndroidUseGlobalIdForFormComparison`.
- **iOS:** `AutofillIgnoreTabIndexForFocusabilityIos`, `AutofillReshowSavePromptOnTabReturn`.

## 7. The GlowUp visual refresh

Two testing-config studies, both new in 159 (Mac, Windows, Linux, ChromeOS), give Chrome its 2026 look. All five features are off by default.

| Feature | What changes |
|---|---|
| `RoundedIcons` | A rounded icon set everywhere (about 500 places in the code), including the product icon. The merge put Jatter's logo into the new product icons too. |
| `TabStripDeclutter` | Hides the close button on tabs narrower than a set width, active or not. |
| `ToolbarGlowUp` | Restyles the reload, back/forward and bookmark-star buttons. |
| `WebuiRefresh2026` | Restyles upstream's WebUI pages: settings search, history, downloads, bookmarks, extensions, certificate manager, management. The AI settings section is renamed from "Jatter AI" to "AI in Jatter". |
| `AppMenuGlowUp` | Restyles the app menu. |

The first four come from the `GlowUp` study, `AppMenuGlowUp` from its own.

**Checked:**
- **Jatter's icons don't depend on it.** The Ask Jatter chip and row, `@jatter`'s icon and the RAG icon are all chosen outside the rounded/old icon branches, so they look the same either way.
- **Jatter's settings page looks the same.** Jatter's AI settings page has the same layout with and without GlowUp (headless screenshots of a staging debug build). Only the section's name changes.
- **Not checked:** the toolbar with the Ask Jatter chip and the RAG icon, the tab strip and the app menu. They're native UI, which this test setup can't capture. They need a look on Mac and Windows.

| # | Feature | On because | Suggested | Decision |
|---|---|---|---|---|
| 7.1 | `GlowUp`: `RoundedIcons`, `TabStripDeclutter`, `ToolbarGlowUp`, `WebuiRefresh2026` | Testing config, new in 159 | No override (keep the new look) | Keep (2026-12-09) |
| 7.2 | `AppMenuGlowUp` | Testing config, new in 159 | No override | Keep (2026-12-09) |

**Why keep it:**
- It's where upstream is going. Its "old" paths, like the `…OldIcon` variants, will be deleted, so keeping M147's look would mean keeping code upstream removes.
- It sends nothing anywhere.

**If you'd rather keep M147's look:** add `RoundedIcons`, `TabStripDeclutter`, `ToolbarGlowUp`, `WebuiRefresh2026` and `AppMenuGlowUp` to the override list. Turning off any one of the first four skips the whole `GlowUp` study.

## 8. WebUI toolbar buttons and faster startup

One testing-config study, `WebUIReloadButtonStudy` (Mac, Windows, Linux), new in 159, turns on 28 features. Each is off by default, and none was in M147's config.
- **5 toolbar features:** the reload, back/forward, home and split-tabs buttons become a WebUI page instead of native buttons: `WebUIReloadButton`, `WebUIBackForwardButton`, `WebUIHomeButton`, `WebUISplitTabsButton`, `WebUIToolbarFrameEvictionOptOut`.
- **12 WebUI loading features:** creating and loading the browser's own WebUI pages faster:
  - `InitialWebUI`, which creates the toolbar's WebUI pages during startup, before any window exists, plus `InitialWebUISurfaceSync`, `InitialWebUIWithoutExtensions`, `InitialWebUIWithoutSpellCheckForNtp` and `InitialWebUIWithoutTranslateForNtp`;
  - `TopChromeWebUISharedRenderer`, `WebUIBundledCodeCache`, `WebUIBypassMojoConnections`, `WebUIInProcessResourceLoadingV2`, `WebiumMetricsMapping`;
  - `OmniboxAimPopupDeferCreation`, `OmniboxWebUIPopupDeferCreation`.
- **11 startup-order features:**
  - `DeferHistoryBackendInit`, `DeferLayoutDuringBrowserStartup`, `DeferSessionStorageScavengingOnStartup`, `DeferSpellcheckInitialization`;
  - `LazyKeyedServiceInstantiation`, `PerDependencyDeadlines`;
  - `PrioritizeCompositorTaskRunnerOnStartup`, `PrioritizeResizeTaskRunnerOnStartup`, `SendGPUChannelEarly`;
  - `BypassOutdatedSurfaceActivation`, `SkipIPCChannelPausingForNonGuests`.

**What this means for Jatter:**
- **The buttons:** Jatter doesn't change the reload, back/forward, home or split-tabs buttons, so their WebUI versions replace nothing of Jatter's.
- **Jatter's services:** `LazyKeyedServiceInstantiation` applies only to the 29 services that opt in (shopping, certificate provisioning and others). None of Jatter's services is among them, so the RAG service, the Firebase client and analytics still start with the profile.
- **History:** `DeferHistoryBackendInit` starts the history database the first time something needs it. Recording a visit does, so Jatter's visit uploads still see every visit.
- **Checked:** today's Mac testing all ran with this study on, and nothing failed because of it:
  - the upgrade test and the manual check: first run, learning, visit uploads, Ask Jatter, settings;
  - 55 Jatter and RAG browser tests and the omnibox unit and interactive tests;
  - no DCHECKs in any run.

| # | Feature | On because | Suggested | Decision |
|---|---|---|---|---|
| 8.1 | `WebUIReloadButtonStudy`'s 28 features | Testing config, new in 159 | No override | Keep (2026-12-09) |

- **Suggested: keep it.** It's upstream's work on startup speed and on the toolbar, it sends nothing anywhere, and it ran cleanly in every test today.
- **The Windows owner** should watch for toolbar or startup problems on Windows, which hasn't been tried.
- **To go back to native buttons:** add `WebUIReloadButton` to the override list. The testing config then skips the whole study, startup changes included.
- **For the Android owner:** `AndroidNewTabButtonTabstripWebUI` (`AndroidNewTabButtonTabstripWebUI` study, new in 159) draws the tab strip's new-tab button with WebUI on Android.

## 9. Android's first run (and first-run leftovers)

Jatter's Android first run is Jatter's own. `FirstRunActivity` shows four Jatter steps:
- `JatterWelcomeFragment`;
- `JatterSusiFragment`, which signs in through the Jatter web app in a `ThinWebView`;
- `JatterLearnFragment`;
- `JatterPlusFragment`.

They replace upstream's sign-in page, search engine choice, history sync and default-browser promo. Android can't be built on this Mac, so this section comes from reading the code.

| # | Feature | On because | Suggested | Decision |
|---|---|---|---|---|
| 9.1 | `AndroidFreLayoutUpdate` | Testing config, new in 159 (Android) | No override | No override (2026-12-09) |
| 9.2 | `FREStringChanges` | Testing config, new in 159 (Android) | No override | No override (2026-12-09) |
| 9.3 | 3 first-run features that are inert after earlier decisions | Testing config | No override | No override (2026-12-09) |

### 9.1 and 9.2: upstream's first-run layout and text

- **What they do:**
  - `AndroidFreLayoutUpdate` changes the layout of upstream's first-run pages: `SigninFirstRunFragment`, `DefaultSearchEngineFirstRunFragment`, `DefaultBrowserPromoFirstRunFragment`, history sync and the full-screen sign-in screen.
  - `FREStringChanges` (param `personalized`) changes the sign-in page's text.
  - Desktop-class Android devices also get `AndroidFreLayoutUpdate` from the browser's own code (`chrome_browser_field_trials.cc`).
- **In Jatter:** Jatter's first run shows none of those pages, and Jatter's sign-in step doesn't use upstream's sign-in screen. So neither changes what a Jatter user sees in the first run.
- **For the Android owner:** upstream's full-screen sign-in screen may still be reachable outside the first run (Jatter edits its layout, `fullscreen_signin_portrait_view.xml`). If so, these flags change its layout and text there too.
- **Suggested:** no override.

### 9.3 Inert after earlier decisions

- `GlicMessageFirstFre` (Android study `GlicMessageFirstFreAndroid`) and `GlicActionFirstFRE` are parts of Gemini in Chrome's first run, which is off (2.1).
- `FirstRunFeatureShowcaseGeminiStep` (desktop) adds a Gemini step to the revamped desktop first run. It only reaches Gemini in Chrome (`GlicFeature::kFirstRunShowcase`). The revamp is off (D5) and Gemini in Chrome is off (2.1).

**Elsewhere:**
- `ComposeboxDriveContextMenuOptionSigninPromo` is off (4.4).
- `BeforeFirstRunDesktopRefreshSurvey` (Windows, also in M147) is a survey, which Jatter builds can't show (6.3).
- **For the iOS owner:** `DefaultBrowserPromoOverflowMenu`, `IOSSettingsDefaultBrowserPromoV2` and `SearchEngineChoiceScreenSnackbar` (study `TaiyakiNonListItem`) are new in 159. `BestOfAppFRE` is also in M147's config.

## 10. Gemini on iOS

Gemini on iOS ("Helios") lives in the "page action menu". Its switch is `PageActionMenu`, which the testing config's `IOSHelios` study turns on, as it did in M147. Seven more features are new in 159:
- `GeminiAureus` (study `HeliosAureus`);
- `GeminiLive` and `GeminiLiveDormantReasons` (`HeliosLive`);
- `GeminiContextualSuggestionsCues`;
- `GeminiHostExperimentIDs`;
- `IOSGeminiBottomSheetMigration` with `ZeroStateSuggestionsCentralization`.

`ZeroStateSuggestions` changed study (`HeliosZeroStateSuggestionsExpansion`).

**Gemini can't run in Jatter iOS:**
- **The provider is empty.** Chromium's Gemini provider, which Jatter builds link in (`ios/chrome/browser/providers/bwg/chromium_gemini.mm`), is empty stubs: no overlay, no gateway, no eligibility answer.
- **No sign-in.** Gemini's entry points need a Google account. For signed-out users they need sign-in to be possible (`IsGeminiEligibleForBar`). Chromium iOS builds can't sign in to Google: the account service reports itself unsupported, so sign-in counts as disabled (`AuthenticationService::GetServiceStatus`, `SigninDisabledByInternal`).
- **Checked in the iOS 27 simulator** (staging debug build): the app bar's assistant button, which prefers Gemini, shows Google's AI Mode instead (screenshot below). So Gemini's entry point isn't offered.

**The override list couldn't turn it off anyway:**
- `IsPageActionMenuEnabled()` returns true in launched countries and locales whatever `PageActionMenu` says.
- Its off switch, `GeminiKillSwitch`, would have to be turned on. The override list only turns features off.

| # | Feature | On because | Suggested | Decision |
|---|---|---|---|---|
| 10.1 | Gemini on iOS: `PageActionMenu` and its 8 new or changed features | Testing config; launched locales | No override: inert in Jatter iOS | No override (2026-12-09) |

**Found while checking, for D4:** Jatter iOS's new app bar (Next IA) shows an **"Ask Google"** button (`IDS_IOS_APP_BAR_ASK_GOOGLE`, "the button opening an AI Mode prompt").
- It appears because Google says the user is AI Mode eligible (`AppBarMediator`, `isAimEligible`).
- It's an AI Mode entry point M147 didn't have. D4 already decided that iOS hides the composebox's AI Mode entry points, and this button belongs in that work: hide it, or make it ask Jatter as the desktop AI Mode button does.
- Screenshot: Jatter's new tab page with the app bar's "Ask Google", "New Tab" and "All Tabs" buttons.

## Found while listing, for later sections

- **The page-context fetcher runs at launch:** `Glic.PageContextFetcher` records one extraction at startup.
  - That's upstream's page content annotations (`components/page_content_annotations`), not Jatter's code.
  - It still happens with Gemini in Chrome, contextual tasks and AI Mode's composebox (4.1) off.
  - To trace which feature asks for it.
- **"Ask about this page"** (`IDS_ASK_GOOGLE_ABOUT_THIS_PAGE`): the merge's rebranding dropped "Google" from upstream's "Ask Google about this page". It's for the D8 string list.
- **"Ask Google" became "Ask"** in the native new tab page's cycling placeholder. The same rebranding problem makes `SearchboxHandlerAimEligibilityTest.GetCyclingPlaceholderConfig_AimEligibleReturnsEvergreenPlaceholders` fail (since the merge). For the D8 string list.
- **Jatter's AI settings page:** the "Pressing Enter in the address bar" radio buttons sit on the card's left edge, outside its padding, while their labels are indented. M147 looks the same, so it's Jatter's own layout, not the merge or GlowUp. It needs a small CSS fix.

# Jatter M159: features to review (decision D6)

Jatter builds apply upstream's `testing/variations/fieldtrial_testing_config.json`, and 159 newly turns on 813 features through it. About 215 of them touch Jatter's surfaces. This list goes through them by surface, with a suggested on/off for each, for a decision per feature. It also takes in features that 159 turns on by default where they clash with Jatter.

**Status (2026-12-09):**
- Section 1 is decided: all five off, in the override list.
- Section 2 is decided: Gemini in Chrome off (in the override list); its other features need no override.
- Section 3 is decided: contextual tasks, password sharing with Google's agents and the context hub off (in the override list); the actor needs no override.
- Still to list: the omnibox and composebox, the GlowUp refresh, WebUI toolbar buttons, Android's first run, iOS Gemini, and the rest.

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

## Found while listing, for later sections

- **Background Google requests:** at launch the browser preconnects to `https://www.google.com/` and loads `https://www.google.com/search/warmup.html`, which preloads Google's doodle images.
  - That's `Prewarm`, which warms up Google search before the first search. It's on by default in 159 and was on in M147's testing config.
  - Neither Gemini in Chrome nor contextual tasks causes it.
  - To review with the omnibox and search features.
- **The page-context fetcher runs at launch:** `Glic.PageContextFetcher` records one or two page extractions at startup.
  - It happens with Gemini in Chrome and contextual tasks on or off, and so do the omnibox's `ContextualSearch` metrics.
  - To trace with the omnibox and composebox.
- **"Ask about this page"** (`IDS_ASK_GOOGLE_ABOUT_THIS_PAGE`): the merge's rebranding dropped "Google" from upstream's "Ask Google about this page". It's for the D8 string list.
- **iOS Gemini** is separate from Gemini in Chrome. It has its own kill switch (`GeminiKillSwitch`), and its studies are new in 159: `HeliosAureus`, `HeliosLive` and `IOSGemini*`. To list as its own section.

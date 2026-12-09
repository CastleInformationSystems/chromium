# Jatter M159: features to review (decision D6)

Jatter builds apply upstream's `testing/variations/fieldtrial_testing_config.json`, and 159 newly turns on 813 features through it. About 215 of them touch Jatter's surfaces. This list goes through them by surface, with a suggested on/off for each, for a decision per feature. It also takes in features that 159 turns on by default where they clash with Jatter.

**Status (2026-12-09):**
- Section 1 is decided: all five off, in the override list.
- Section 2 is decided: Gemini in Chrome off (in the override list); its other features need no override.
- Still to list: contextual tasks and the actor, the omnibox and composebox, the GlowUp refresh, WebUI toolbar buttons, Android's first run, iOS Gemini, and the rest.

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

## Found while listing, for later sections

- **Background Google requests:** at launch the browser preconnects to `https://www.google.com/` and loads `https://www.google.com/search/warmup.html`, which preloads Google's doodle images.
  - That's `Prewarm`, which warms up Google search before the first search. It's on by default in 159 and was on in M147's testing config.
  - Neither Gemini in Chrome nor contextual tasks causes it.
  - To review with the omnibox and search features.
- **The page-context fetcher runs at launch:** `Glic.PageContextFetcher` records one or two page extractions at startup.
  - It happens with Gemini in Chrome and contextual tasks on or off, and so do the omnibox's `ContextualSearch` metrics.
  - To trace with the omnibox and composebox.
- **iOS Gemini** is separate from Gemini in Chrome. It has its own kill switch (`GeminiKillSwitch`), and its studies are new in 159: `HeliosAureus`, `HeliosLive` and `IOSGemini*`. To list as its own section.

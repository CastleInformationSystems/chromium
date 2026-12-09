# Jatter M159: features to review (decision D6)

Jatter builds apply upstream's `testing/variations/fieldtrial_testing_config.json`, and 159 newly turns on 813 features through it. About 215 of them touch Jatter's surfaces. This list goes through them by surface, with a suggested on/off for each, for a decision per feature. It also takes in features that 159 turns on by default where they clash with Jatter.

**Status (2026-12-09):** section 1 decided: all five off, in the override list. Still to list: Gemini in Chrome (`Glic*`), contextual tasks, the omnibox and composebox, the GlowUp refresh, WebUI toolbar buttons, Android's first run, and the rest.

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

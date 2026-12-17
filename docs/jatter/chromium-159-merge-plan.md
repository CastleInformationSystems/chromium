# Merging Chromium 159.0.8154.58 into Jatter `main`: plan

Status (2026-12-16): Phases 0 to 3 are done on Mac desktop and iOS. Windows builds and passes Jatter's tests (rerun 2026-12-10 after D4 to D9); its `mini_installer` needs the signing host. Android's `chrome_public_apk` builds (2026-12-14, lint off), and its upstream instrumentation tests show no difference with Ask Jatter on and off at `.111` (2026-12-17, see Phase 6); the upgrade test and the check of its hand-resolved conflicts are next (see Phase 3). The follow-ups D1 to D9 are done. D3's browser side was done 2026-12-11 with the update server's public key, and the staging server signs with it (2026-12-12); production still runs the old server code (checked 2026-12-15, see D3). D8 section 5's last items were settled 2026-12-10: the Android terms-of-service screen links Jatter's own terms, and the iOS Dock animations draw Jatter's app icon. Literal "Chrome" in the string files Jatter never rebranded is done (2026-12-10), apart from two files of Google's own products (its accessibility extensions and its Windows sign-in), which keep upstream's text. Phase 4 (upgrade) passed on Mac, iOS and Windows. Phase 5 (tests) is done on Mac, iOS and Windows, including the Mac runs that needed an unlocked screen (2026-12-11, see Phase 5). Phase 6 (land and push) started 2026-12-15: the branch is caught up to `159.0.8154.111`, and Mac and iOS build and pass Jatter's tests there. The Mac `browser_tests` and `interactive_ui_tests` comparisons with Ask Jatter on and off show nothing new since 2026-12-11 (see Phase 6). `main` was fast-forwarded to the merge on 2026-12-16, so new M159 work lands on `main` and M147 hotfixes go on `jatter-m147-release`. Android's `chrome_public_apk` builds at `.111` (checked 2026-12-17). Before M159 ships: production's update server (D3), Windows at `.111`, and Android's upgrade test on an arm64 phone. Section 7 lists what the merge left for Phases 3 to 5. All open questions were answered 2026-12-08 (section 6). To run the dry runs below, the upstream tag `159.0.8154.58` was fetched into the local repo (about 4 GB of objects).
Written 2026-12-08 against `main` at `a50951f0074c1`.

Paths are relative to `src/`.

## Summary

- **Approach:** a real `git merge` of upstream 159 into `main`, with Jatter's exact upstream build (147.0.7727.15) as the merge base. That base comes from one "synthetic" upstream commit (section 2.1). It cuts the conflicts from 2,083 to 540, and it stops changes that exist only on the 147 release branch from leaking into 159.
- **Mechanical work:** 345 of the 540 conflicts are translation files (about 10,100 hunks), and 13 more are string sources (241 hunks). They are almost all branding. `tools/jatter/rebrand_strings.py` (Phase 1) merges them and leaves 17 real conflicts in 4 files.
- **Real work:**
  - 182 code and build files with 252 conflict hunks.
  - 28 files that Jatter patched and upstream deleted or moved. Their hooks must be ported, not dropped.
  - About 77 Jatter files that include headers that no longer exist in 159.
  - A storage-encryption API that upstream removed. Jatter uses it to store the browser's copy of the user's encryption key pair (Phase 4).
- **This Mac can't do it all:** Android and Windows builds need their own hosts.

---

## 1. Where things stand

| | |
|---|---|
| `main` | `a50951f0074c1`. Its upstream base is **147.0.7727.15** (`6b5a1b80ccc1e`, 2026-03-19), an early M147 beta build. It never picked up later 147 patches. |
| Target | **159.0.8154.58**: stable on Mac, Windows and Android since 2026-12-02 (Chromium Dash). The same day, `.59` also went stable on Mac and Windows. iOS stable is `.57`, and Linux is still on 158. The 159 branch already has tags up to `.82`. |
| Jatter's changes | 1,145 files compared with 147.0.7727.15: 855 modified upstream files, 282 new files, and 8 deleted files. 365 of the modified files are string resources. |
| Pending work | None. No local or `origin` branch has Jatter work missing from `main`. The only candidate, `origin/jatter-m147-feature-analytics-rag-encryption-fre`, is already in `main` as a patch (`git cherry`). |
| CI | None for Jatter. `.github/workflows` holds only upstream's `close-pull-request.yml`. |
| Dependencies | Jatter doesn't change `DEPS`, so 159's `DEPS` and gitlinks are taken as they are. |

## 2. Approach

### 2.1 Merge, with 147.0.7727.15 as the base

By default, git takes as the merge base the commit where upstream cut the 147 branch (`ce01102937348`, 2026-03-09). With that base, git replays the 147 release branch's commits against 159:

- The dry run reports **2,083 conflicts**, and 1,538 of them are in files Jatter never touched. They are 147 cherry-picks that 159 already has in a later form.
- Worse, a change that exists only on the 147 branch, such as a revert made just for that release, would merge into 159 without a conflict.

**The fix** is to make git compare against the exact upstream build Jatter sits on. Create one synthetic commit whose content is exactly `159.0.8154.58` and whose parents are 147.0.7727.15 and the 159 tag. In history it reads as "upstream moved from 147.0.7727.15 to 159.0.8154.58". When it is merged into `main`, git picks 147.0.7727.15 as the base on its own.

```sh
U=$(git commit-tree '159.0.8154.58^{tree}' -p 6b5a1b80ccc1e -p 159.0.8154.58 \
      -m 'Upstream 159.0.8154.58, recorded as the successor of 147.0.7727.15')
git branch upstream-159-on-147 "$U"   # keep it reachable until the merge is committed
git merge --no-ff upstream-159-on-147
```

Dry run result: **540 conflicted paths**. 537 of them are in files Jatter changed, and the other 3 are Jatter-patched files that upstream moved. I checked that `git merge-tree --merge-base=6b5a1b80ccc1e main 159.0.8154.58` gives the same list. The two result trees differ only in the conflict-marker labels.

### 2.2 Why not re-port, as for M143 and M147?

The M143 and M147 moves rebuilt Jatter as new squashed commits on a fresh upstream tag. That approach has three costs:
- It throws away history and blame.
- Every move becomes a full re-port.
- The result has to be put back on `main` with a "take everything from the new branch" merge, as on 2026-12-08.

A merge resolves each conflict once and keeps history. The next milestone repeats the same recipe (section 8).

### 2.3 Work in a second checkout

Doing this in the current checkout would cost a lot:
- Checking out 159 there rewrites most files.
- `gclient sync` replaces every dependency.
- Every `out/` directory has to be rebuilt in full. The last full desktop rebuild took about 3.3 hours.

A second checkout keeps the M147 checkout usable for hotfixes and ongoing work:
- Use a new directory, `~/SourceCode/jatter/chromium-m159/`, with a copy of `../.gclient`, including `target_os = ["ios"]`.
- Create `src` as a `git worktree` of the existing repo, so it shares the 54 GB object store. If gclient rejects a worktree, use `git clone --reference` instead.
- Disk (approved, Q5): roughly 150–200 GB with one desktop debug build and an iOS build. `out/staging_debug` alone is 100 GB today, and 493 GB is free.

---

## 3. Phases

### Phase 0: preparation

1. Agree with the team that Jatter work keeps landing on `main` during the merge, and that it gets merged forward in Phase 6. No freeze is needed.
2. Create and push `jatter-m147-release` at the current `main`, for M147 hotfixes until M159 ships on every platform.
3. Set up the second checkout (section 2.3) with branch `jatter-m159-merge` created from `main`. Don't run `gclient sync` yet: the textual merge needs no dependencies.

Exit: the second checkout exists, and the hotfix branch is pushed.

**Done 2026-12-08** (steps 2 and 3; step 1 is for the team):
- `jatter-m147-release` is pushed at `a50951f0074c1`, the last pushed `main`. The plan commit is docs only, so it was left out.
- The second checkout is `~/SourceCode/jatter/chromium-m159/src`, a `git worktree` on branch `jatter-m159-merge`, next to a copy of `.gclient`. It took 1 minute and 5.1 GB.

### Phase 1: branding script, before the merge

Write `tools/jatter/rebrand_strings.py`. It rewrites upstream string files (`.grd`, `.grdp`, `.xtb`) into Jatter's branding.

What the dry run shows about M147's 365 rebranded string files:
- 229 are exactly upstream with `Chromium` replaced by `Jatter`.
- 82 more are exact once `Chrome` is also replaced by `Jatter`. These are mostly Android and iOS translations and `chrome/app` sources.
- The remaining 54 use curated rules:
  - `Google Chrome` becomes `Jatter`.
  - `ChromeOS`, `Chromebook` and `ChromeLabs` are kept.
  - `Google Password Manager` becomes `Password Manager`.
  - A few strings keep `Chrome` on purpose, for example some autofill sensitive-info strings.
  - Jatter adds its own entries, such as `<part file="jatter_omnibox_strings.grdp" />` in `components/components_strings.grd`.

Acceptance test: run the script on the upstream 147.0.7727.15 version of the 365 files. The output must equal `main` exactly, or every difference must be an explicit exception in the script. Commit the script to `main` before the merge, so both lines have it.

The script must run over every string file in the rebranded directories, not only the 365. Upstream 159 adds 18 new `.grd`/`.grdp` files, and `extensions/strings/extensions_chromium_strings.grdp` alone has 6 `Chromium` mentions.

Exit: the script reproduces M147's branding from upstream 147.

**Done 2026-12-08: `tools/jatter/rebrand_strings.py`.** What building it showed:
- **Translations are pure rules.** The rules are per file family:
  - `Chromium`→`Jatter` for desktop and components.
  - Also `Chrome`→`Jatter` as a substring for Android translations. That rule turns `ChromeOS` into `JatterOS`, as M147 already does.
  - `Google Password Manager`→`Password Manager` and `Google services`→`Services` for iOS.

  `check` passes: all 486 `.xtb` files in those families at 147.0.7727.15 reproduce `main` exactly, including the 139 that `main` never changed.
- **Sources are not.** 15 of the 18 `.grd`/`.grdp` files carry hand curation that no rule reproduces: `check` counts about 2,450 added or removed lines. Examples: "sent to Google" becomes "sent to Jatter" in some messages and loses the name in others, and "Google Account" becomes "Account". Some of that M147 curation is broken. For example, `IDS_CONTENT_CONTEXT_ACCESSIBILITY_LABELS_MENU_OPTION` reads "Get image descriptions from" with nothing after it.
- **So the script merges.** It applies the rules to both upstream sides. It then learns the curation per message (rebranded 147 message → Jatter's message) and applies that to both sides. Matching ignores whitespace, because 159 re-indented `settings_strings.grdp`. Last, `git merge-file` merges Jatter's file onto the two sides. Curated messages that upstream left alone or moved need no merging, and deleted ones just go away. A conflict remains only where upstream changed a message Jatter had curated, and it shows all three versions.
- **The scope is an explicit list, not directories.** M147 left 559 string files that mention Chromium unbranded (not counting Google Chrome's own files and grit test data), for example the translations of `generated_resources.grd` and `components_strings.grd`. Widening that is a branding decision, not part of this merge. The script reports Jatter-branded messages that moved into an unmanaged file. That is how it found the new `extensions/strings/extensions_chromium_strings.grdp`, which now holds five extension-install messages from `chromium_strings.grd`. That file is in the list now.
- **Translations don't reach rebranded messages (pre-existing).** Grit keys a translation by a fingerprint of the English source text. Once Jatter edits that text, the `.xtb` entry never matches, and grit falls back to English (`fallback_to_english="true"`). In `chromium_strings.grd`, none of the 389 simple messages that mention Jatter has a German translation. So non-English users of M147 see English for every rebranded string. The fix would be for the script to also re-key `.xtb` entries under the new fingerprints. That is a follow-up, not part of this merge.

Dry run of 147.0.7727.15 → 159.0.8154.58 (`merge --base 6b5a1b80ccc1e --ours a50951f0074c1 --theirs 159.0.8154.58 --dry-run DIR`):
- 499 files merge cleanly, including every translation, and all of them parse as XML.
- 4 files keep 17 conflicts, one per curated message that upstream changed: `generated_resources.grd` (3), `settings_strings.grdp` (6), `android_chrome_strings.grd` (5) and `autofill_strings.grdp` (3).
- `components/privacy_sandbox_chrome_strings.grdp` was deleted upstream. None of its 685 messages exists anywhere in 159, so nothing needs porting.
- `report` lists 117 new or changed upstream messages that still say Google or Chrome in files where M147 removed them. Most are in `generated_resources.grd` (63), `android_chrome_strings.grd` (27) and `settings_strings.grdp` (24). They need curating by hand.

### Phase 2: the merge itself (textual)

Run the commands in section 2.1 on `jatter-m159-merge`, then resolve conflicts in this order:

1. **Strings: translations and sources** (345 + 13 conflicted files, about 10,340 hunks). Run `python3 tools/jatter/rebrand_strings.py merge --stage`. It reads `HEAD`, `MERGE_HEAD` and their merge base, so run it while the merge is in progress. It rewrites every managed string file, including ones git merged cleanly, so new upstream text gets branded too.
   - Resolve the 17 conflicts it leaves: write the new upstream text in Jatter's style.
   - `git rm components/privacy_sandbox_chrome_strings.grdp`.
   - Curate the 117 messages that `python3 tools/jatter/rebrand_strings.py report` lists. It lists only messages that differ from `HEAD`.
   - While curating, consider fixing the broken M147 curation (Phase 1 notes).
3. **Branding assets** (4 binary files and 2 icon manifests in conflict): keep Jatter's versions. 159 also adds two Windows icons that don't conflict: `chrome/app/theme/chromium/win/isolated.ico` and `omnibox_everywhere.ico`. *(Checked 2026-12-10: neither shows Chromium artwork. They are generic black glyphs, a building and a magnifier, like the upstream `incognito.ico` and `app_list.ico` that Jatter has always shipped. No change needed.)*
4. **`chrome/VERSION`**: `159.111.8154.58`, meaning `MAJOR=159`, `MINOR=111`, `BUILD=8154`, `PATCH=58` (decided, Q2). The catch-up merge in Phase 6 sets `PATCH` to that upstream patch. `build/util/android_chrome_version.py` also conflicts: keep Jatter's customization.
5. **Code and build conflicts** (182 files, 252 hunks). The split by platform, for all 195 non-translation conflicts including string sources:

   | Area | Files | Hunks |
   |---|---|---|
   | Desktop and shared C++, GN, WebUI | 88 | 135 |
   | Android (Java, XML, GN, `android_chrome_strings.grd`) | 55 | 109 |
   | iOS | 34 | 85 |
   | Windows installer and updater | 9 | 9 |
   | Shared string sources | 9 | 155 |

   Most files have 1 to 4 hunks. The largest code conflicts:
   - `chrome/common/url_constants.h` (14 hunks).
   - `chrome/test/BUILD.gn` (6).
   - `chrome/android/java/res/xml/main_preferences.xml` (5).
   - `browser_coordinator.mm` on iOS (4).
   - Omnibox (`omnibox_view_views.cc`, `omnibox_edit_model.cc`, `location_bar_view.cc`, `autocomplete_*.cc`).
   - `chrome_browser_main_extra_parts_profiles.cc` and `browser_prefs.cc`.
6. **28 files Jatter patched that upstream deleted or moved.** Port each Jatter change to its new home. Never accept a deletion without finding where the code went. See section 4.
7. **About 326 modified upstream files that merged cleanly.** A clean merge isn't necessarily correct. After the merge, run `git diff 159.0.8154.58 HEAD -- <file>` and read each file's Jatter changes in their new context.

Commit the merge once no conflict markers remain (check with `git diff --check` and a grep for `<<<<<<<`), even if the tree doesn't build yet. Build fixes go in follow-up commits on the same branch, which keeps the merge commit reviewable.

Exit: the merge commit has no markers, and every modify/delete in section 4 has a recorded new home.

**Done 2026-12-08.** Numbers:
- **Conflicts:** `git merge` reported the predicted 540 (512 content, 28 modify/delete). `rebrand_strings.py merge --stage` resolved 352 string files. The rest were resolved by hand: 74 desktop and shared, 33 iOS, 55 Android, 8 Windows and Mac installer files, 2 assets and 5 strings. Android and Windows were resolved by reading code only; Max and Maksim must verify them.
- **Strings:** the 17 string conflicts were re-curated. So were the messages `report` listed: 98 of 102 in the scrubbed files, plus 67 in `autofill_strings.grdp`, whose flag was widened (M147 removed "Google Wallet" there).
- **Deletions:** all 28 modify/delete files are deleted, with Jatter's change ported where the code went:
  - tab helpers → `chrome/browser/ui/tabs/tab_features.cc` (`Init` and `WillDiscardContents`) and `chrome/browser/android/tab_features.cc`;
  - the new-tab redirect → `chrome/browser/ui/navigator/browser_navigator.cc`;
  - the AI Mode button hook → `chrome/browser/ui/omnibox/ai_mode_page_action_controller.cc` and `browser_actions.cc`;
  - the RAG page action → the new page-action framework (`kActionRagIngestion`); the old icon view is deleted;
  - the settings templates → their Lit `*.html.ts` files;
  - `kChromeExe` → `util_constants.h`;
  - the iOS flag description → `ios_chrome_flag_descriptions.h`, and the iOS NTP avatar hiding → `new_tab_page_header_view.mm`.
- **Clean merges (step 7, checked mechanically):** all 311 Jatter-modified files that merged cleanly still carry Jatter's change. 189 text files have the same changed lines as on 147, and 112 binary assets kept Jatter's version. The other 10 were renamed or deleted upstream and are accounted for.
- **Branding leak found and fixed:** 159 renamed `product.icon`, `product_chrome_refresh.icon` and `browser_logo.icon` to `*_old.icon`, and git moved Jatter's logos along. 159 shows the new `chrome_product.icon` files when `RoundedIcons` is on, and the testing config turns it on (GlowUp study). Both new `chrome_product.icon` files now carry the Jatter logo.
- The merge left 17 `TODO(jatter-m159)` comments in 15 files.

### Phase 3: make it build

1. Run `gclient sync` in the second checkout. `DEPS` is upstream 159's.
2. Create `out/staging_debug` (and `out/debug`) from the current args, **minus the Xcode 27 workarounds**:
   - `use_clang_modules=false` and the MacOSX 26.5 SDK path.
   - On iOS: the `-fno-cxx-modules` `cc_wrapper` and `fatal_linker_warnings=false`.

   159's official macOS SDK is 27.0, and its module-map bucket `[2600, 3000)` covers Xcode 27. Add a workaround back only if a build proves it is still needed.
3. Fix compile breaks. 77 Jatter files include 262 headers that don't exist in 159 (generated and `third_party` headers excluded). The main groups:
   - **Desktop browser plumbing:** `browser_list.h` and `browser_finder.h`, used by the RAG ingestion service, the RAG page action controller, `location_bar_view.cc` and `site_settings_handler.cc`. Also `browser_navigator_params.h`, which moved under `chrome/browser/ui/navigator/`.
   - **The old page-action framework:** `page_action_icon_controller.h`, `page_action_icon_view.h` and `ai_mode_page_action_icon_view.h`. These carry the Ask Jatter AI Mode button hook and the RAG page action.
   - **`components/os_crypt/sync`:** removed upstream. Jatter's token storage on desktop and iOS uses it, and so does `browser_prefs.cc`. See Phase 4.
   - **iOS:** `intelligence/bwg/*`, reader mode and `dom_distiller`, lens overlay availability, `profile_keyed_service_factory_ios.h`, and the legacy table view styler.
   - **Others:** `components/omnibox/browser/suggestion_answer.h`, `history_embeddings`, `plus_addresses` features, `optimization_guide` prefs, `subscription_eligibility`, and `profile_password_store_factory.h`.
4. Build in this order: desktop Mac (`chrome`, `unit_tests`, `components_unittests`, `browser_tests`), then the iOS simulator (`ios/chrome/app:chrome` plus the Jatter test targets). Once those build, Max (Android) and Maksim (Windows) resolve, build and test their platforms on their own hosts, on the same branch (decided, Q4). In Phase 2, leave their conflicts for them unless the fix is mechanical, as with strings and branding.

Exit: every platform builds.

**Progress (2026-12-08):**
- `out/staging_debug` needed no Xcode 27 workaround. `chrome` and `jatter_unittests` build, and all 22 `jatter_unittests` pass (`6453aefc0db99`).
- Full `gn check` passes. Three includes carry `nogncheck` because a real dep would make a cycle: the RAG bubble's `location_bar_bubble_delegate_view.h`, the bubble's include of `rag_ingestion_page_action_controller.h`, and `importer_bridge.h`'s `profile_import.mojom.h` (as in M147). The fix for the first two (move the RAG page action controller and bubble out of `chrome/browser:core`) is a TODO in `chrome/browser/rag_ingestion/BUILD.gn`.
- `unit_tests`, `components_unittests` and `browser_tests` build too. Jatter's tests pass on Mac: `jatter_unittests` (23), `jatter_core_unittests` (23), `rag_ingestion_core_unittests` (77), the Jatter omnibox and featured-search tests in `components_unittests` (67), the upstream `unit_tests` suites Jatter patches (192), and every `*Jatter*`/`*RagIngestion*` browser test (52, run twice).
- Running them found, and the next commit fixes:
  - `JatterTokenStorage` (new in the port) kept a pointer to the profile's prefs, which the profile frees before its user data. It now lets go when the profile is about to be destroyed.
  - `JatterFirebaseClient` (desktop and iOS) stopped observing history only in its destructor; 159 DCHECKs that it stops before the HistoryService shuts down.
  - 159's Safety Hub backfills the last-visit time of every permission, `RAG_INGESTION` included. Each update notified `RagIngestionService`, which sent its local copy back to the backend, possibly over a newer choice made in the web app. `RAG_INGESTION` no longer tracks last visits, so Safety Hub also no longer auto-revokes it as unused (M147 did allow that).
  - Pre-existing in M147: `RagIngestionService::Shutdown()` could create the DownloadManager (and a storage partition) while the profile was going away; and the analytics service CHECKed for a session tracker that unit-test profiles don't have (now null while testing).
- 159 shows the WebUI omnibox popup by default. Jatter's browser tests check the Ask Jatter row's screen-reader name in the views popup only (`JatterOmniboxViewsPopupBrowserTest`).
- iOS: `ios/chrome/app:chrome` and `ios_rag_ingestion_unittests` build in `out/ios_sim_staging_debug`, also without workarounds, and the 11 tests pass in the iOS 27 simulator. The app launches into Jatter's first run, and the web app's key reaches the ported key storage. Fixes on the way: the factories moved to `TypedProfileKeyedServiceFactoryIOS`; `HostContentSettingsMapFactory` returns a `scoped_refptr`; JavaScript messages use `legacy_body()`; the first-run screens use 159's `firstRunScreenCoordinatorWantsToBeStopped:`; and with Next IA (on in the testing config) the main toolbar has up to four location bars, so `MainToolbarCoordinator` handles the RAG icon's commands for them (each location bar registering them crashed at launch).
- iOS `ios_chrome_unittests` builds; Jatter's omnibox tests run in `ios_jatter_omnibox_unittests` (9 pass, after D4).

**Windows (2026-12-09 and 10)**, in a component debug build (`out/m159_debug`, the args of M147's `out/Debug`). First run at `1484ef4f56e`; rerun on 2026-12-10 at `0e09515aca7` (after D4, D8, D9 and the D6 overrides), with the same results except as noted. The commits since then change strings and upstream test fixtures, not Windows code.
- **`gn gen` failed** in Jatter's `sign_binaries` action (`chrome/installer/mini_installer/BUILD.gn`). 159 links ANGLE statically by default (`use_static_angle`), so `libEGL.dll` and `libGLESv2.dll` are stubs that the installer archive skips, and `//third_party/angle` no longer builds them. The action now signs them only when ANGLE isn't static (`12639fbd4fc`, rebased as `02d986253a2`).
- **Builds:** `chrome` (version `159.111.8154.58`), `unit_tests`, `components_unittests` and `browser_tests`. No compile fixes were needed.
- **Tests pass:** `jatter_unittests` (22; the 23rd, `DecryptsM147MacFormat`, is Mac-only), `jatter_core_unittests` (23), `rag_ingestion_core_unittests` (77), the Jatter and featured-search tests in `components_unittests` (67, `--gtest_filter='*Jatter*:*FeaturedSearch*'`), and every `*Jatter*`/`*RagIngestion*` browser test (52 at `1484ef4f56e`, 56 at `0e09515aca7`, which adds tests such as `jatter_page_embeddings_browsertest.cc`; this filter includes `SettingsTest.JatterAiPage`). The upstream on/off comparison of Phase 5 hasn't been run on Windows. `JatterTokenStorageTest.DecryptsM147WindowsFormat` decrypts M147's DPAPI-era format with a test key; the real check is the upgrade test (Phase 4).
- **`mini_installer` doesn't build without the signing setup.** `sign_binaries` and `sign_mini_installer_action` always run `azuresigntool` against Azure Key Vault, and `codesign/sign.py` has `CLIENT_SECRET = "dummy"`. On a host without the tool the build stops there (pre-existing in M147). The installer build and an install test need the signing host, or signing made optional for local builds; Maksim decides.
- **Local setup, not code:**
  - `browser_tests` timed out on this host because the sandboxed network service exited with `STATUS_ACCESS_DENIED` (`ChildProcess.Crashed.UtilityProcessExitCode` −1073741790). `libc++.dll` and `atomic.dll` in the build folder had explicit ACLs without `ALL RESTRICTED APPLICATION PACKAGES`, unlike every other DLL, which inherits it. `icacls <file> /reset` fixed it. If browser tests start failing with "Network service crashed" after a rebuild, check those two files first.
  - A `microsoft_multimedia_redirection` checkout left over from an interrupted sync held only an empty `.git`, so `gclient sync` skipped it and the build missed `Mmr_i.c`. Syncing again after removing it fixed it.
  - On a 31 GB host, the debug links of `chrome.dll`, `browser_tests.exe` and `components_unittests.exe` (one took 17.5 GB) can't run together: the rebuild thrashed for hours, and `-j 8` didn't stop it, because it limits steps, not links. Building one target per `autoninja` call (chrome first, then each test target) relinked all six in 19 minutes.

**Android (2026-12-14)**, in an arm64 debug build (`out/Debug`: `target_os = "android"`, `target_cpu = "arm64"`, `is_debug = true`, `jatter_build_environment = "staging"`, `disable_android_lint = true`). `chrome_public_apk` builds, with the fixes in `8a905d27235`. Nothing has been installed or run yet.
- **Build setup, not code:**
  - `gn gen` needs the `JATTER_VERSION_OFFSET` environment variable. It is `0`: the last Play version code, 772701714 (M147, 7727 patch 17, arm64), decodes to offset 0. Without it, `android_chrome_version.py` crashed with a `NameError` (it didn't import `sys`), not its own error message; fixed.
  - 159 refuses `is_component_build = true` on Android, so M147's Android `args.gn` files need that line removed.
  - Lint is off locally. It has 32 warnings in Jatter's resources, still to fix or add to the baseline; a build with lint on (CI) is still to do.
  - Cap the job count on hosts with about 30 GB of memory: a default-parallel build froze the host.
- **Error Prone** in 159 fails on Java that Jatter left unused when it commented features out. Removed: `RagIngestionBridge`'s `mBottomSheetContent` and `mObserver`/`setObserver()` (the toolbar button gets updates through the static `setToolbarObserver()`), `EnhancedProtectionSettingsFragment.onLearnMoreClicked()` and `SAFE_BROWSING_IN_CHROME_URL`, `TabbedAppMenuPropertiesDelegate.buildHelpItem()`, and `ToolbarTabControllerImpl.mHomepageUrlSupplier` (its constructor parameter stays, so callers match upstream).
- **C++:** `rag_ingestion_service.cc` includes `base/functional/callback_helpers.h` for `base::DoNothing()`; `rag_ingestion_controller_android.cc` uses `WindowOpenDisposition::kNewForegroundTab`.
- **Tab helpers:** `chrome/browser/android/tab_features.cc` attaches `RagIngestionTabHelper` (not in Incognito), `JatterAnalyticsTabHelper` and `JatterTabHelper`, so the hook lost with `tab_helpers.cc` (section 4) is in place on Android too.
- **Still to do on Android:**
  - Max verifies the 55 hand-resolved conflicted files (109 hunks) and decides about the 9 files upstream deleted (section 4).
  - The upgrade test (Phase 4), on an arm64 phone: the emulator can't run arm64 Chrome (see Phase 4). Its OSCrypt part is checked; it needs a Jatter M147 APK with the same package and signing key as the M159 build (`site.beacon.staging`, Chromium's debug key, for `out/Debug`). `out/android_debug_staging`'s APK is not one: it is `org.chromium.chrome` 135.0.7049.0.
  - *(Done 2026-12-17 at `.111`, see Phase 6: no instrumentation test passes or fails in only one mode.)* The upstream tests with Ask Jatter on and off (Phase 5). Jatter's own Android tests, `JatterSuggestionProcessorUnitTest` and `JatterAiPreferenceFragmentTest`, pass, as do all 8 upstream Robolectric tests Jatter patched (see Phase 5).
  - The Ask Jatter gates under "Behaviour to confirm" (section 7), and a manual check on a device.

### Phase 4: upgrade compatibility

1. **Encryption key pair** (decided, Q3). `JatterTokenStorage` (`chrome/browser/jatter/jatter_token_storage.cc` and `ios/chrome/browser/jatter/jatter_token_storage.mm`) stores the browser's copy of the client-side encryption private key and signature, encrypted with `OSCrypt` (sync), in the `enc_private_key` and `enc_signature` pref fields. 159 removed that API.
   - This is not the only copy. The web app sends the key and signature through `SendPrivateKey` and `SendPrivateKeySignature` (`chrome/browser/jatter/jatter.mojom`) and keeps its own copy in its vault. Signed-in accounts also have server-side copies protected by password, recovery code or PIN (`beacon_development/webapp/src/platform/keys/keyManager.ts`).
   - What a lost browser copy costs: pages and visits still upload, but without their encrypted fields (`rag_ingestion_network_client.cc`, `jatter_firebase_client.cc`). That lasts until the web app sends the key again, which today happens only at sign-in, unlock or start-over. The web app's maintenance encrypts what was stored without a key once it has the key.
   - **Port** to `components/os_crypt/async`, using the providers that read the same secret as OSCrypt sync: `keychain_key_provider` on Mac and iOS, and `dpapi_key_provider` on Windows. Check what Android's OSCrypt did in 147 before choosing its path.
   - **Prove** that data written by an M147 build still decrypts (step 2).
   - **Safety net (web app change):** in `beacon_development/webapp`, send the valid key whenever the app loads inside the Jatter browser, not only at sign-in, unlock or start-over. For example, call `sendValidKeyToHost` once the key state is valid on load. A browser copy lost for any reason then heals the next time the user opens Jatter. Ship it before or with the M159 browser.
   - Never sign users out to recover the key: anonymous users can't sign back into an anonymous account.
2. **Upgrade test on each platform:** create a profile with the current M147 build, then open it with the M159 build. Check that:
   - the user is still signed in, with the same uid;
   - the key pair is present, and encrypted RAG data is still readable;
   - site-learning permissions, the analytics queue and Jatter prefs (such as `jatter.omnibox.enter_default`) are intact;
   - the first-run experience isn't shown again.
3. **Version numbers:** Android version codes must be higher than the shipped M147 codes (Jatter customizes `build/util/android_chrome_version.py`). The same goes for the Mac and iOS bundle versions. *(Checked 2026-12-09; nothing to change. Every platform derives its version from `chrome/VERSION` with the same templates as M147:*
   - *Android: `(BUILD × 1000 + PATCH) × 100 + JATTER_VERSION_OFFSET`, plus the package and ABI digits: 815,405,800 for M159 against 772,701,800 for M147 (147.111.7727.18), with the same offset.*
   - *Mac (built app): `CFBundleShortVersionString` 159.111.8154.58, `CFBundleVersion` 8154.58 (M147: 7727.18).*
   - *iOS (built app): `CFBundleShortVersionString` 159.8154.58, `CFBundleVersion` 159.111.8154.58 (M147: 147.7727.18 and 147.111.7727.18).*
   - *A rebuild that bumps only MINOR (Q2) changes the full version, which the updater compares, and iOS's `CFBundleVersion`. It doesn't change Android's version code (raise `JATTER_VERSION_OFFSET` instead), Mac's `CFBundleVersion` or iOS's `CFBundleShortVersionString`.)*

Exit: the upgrade tests pass, and the web app's re-send safety net has shipped.

**Progress (2026-12-09):**
- **Mac upgrade test: passed.** A profile made by the M147 build, in the default profile folder, opened in M159 with the web app unreachable, so the web app couldn't send the key again. The first-run state, the site-learning exceptions, Jatter's prefs and the uid were all kept. M159 decrypted M147's `v10` key pair: the visit upload carried its encrypted fields (862 bytes, the encrypted size; HTTP 200), and the stored data was unchanged.
- **iOS upgrade test: passed** (iOS 27 simulator, a new device). The M147 app (147.111.7727.18) ran with first run skipped (`FirstRunForceDisabled`). The web app signed in anonymously and sent its key, which M147 stored. The M159 app (159.111.8154.58) was then installed over it. A temporary log line, since removed, showed that at startup M159 decrypted both stored fields, before the web app could send anything. The signature matched the key, and the key was the one the web app sent again 3 s later. The uid, `key_owner_uid` and the stored ciphertext were unchanged; the web app only refreshed the tokens. Not covered on iOS: the first-run state (the run skipped first run) and site-learning choices (none were made).
- **The web app's safety net is live on staging.** The web app's sign-in sequence sends the valid key on every launch (`encryption.init` ends with `sendValidKeyToHost`, since `44394794` in `beacon_development`). The iOS run saw it: the key arrived 3 s after M159 started, with no sign-in. Production not checked.
- **Windows upgrade test: passed (2026-12-10).** A profile made by the debug M147 build (147.111.7727.18, staging) in a throwaway `--user-data-dir` (D7 is Mac-only), signed in through the web app, with site-learning choices for `www.bankofamerica.com` (allow) and `secure.bankofamerica.com` (don't learn). It was opened in M159 (159.111.8154.58) with the web app unreachable (`--host-resolver-rules="MAP beacon-staging-df5f2.firebaseapp.com ~NOTFOUND"`). No first run was shown, and the first-run sentinel, the uid, `key_owner_uid`, the tokens, `os_crypt.encrypted_key`, the stored `v10` (DPAPI) ciphertext of both key fields, the analytics client id and the profile GUID were all unchanged. M159 decrypted the key pair: its visit upload for `www.bankofamerica.com` was 869 bytes, against about 940 estimated with the encrypted fields and key signature and about 390 without. No HTTP status: the browser closed before the reply (the request shows as cancelled in the net log). The site choices were kept, the allow moved from `www.bankofamerica.com` to `bankofamerica.com` by `MoveSettingsToSites()` (`CanonicalSiteUrl()` strips only `www.`). Not covered: the installer's upgrade path (`mini_installer` needs the signing host).
- Android upgrade test: for Max (Q4).
- **Android OSCrypt: checked (2026-12-15).** M147 stored the key pair with OSCrypt sync's `os_crypt_posix.cc`: obfuscation, not secret, with AES-128-CBC, a fixed key (PBKDF2 of "peanuts" and "saltysalt"), an IV of 16 spaces and the `v10` prefix. In 159, `BrowserProcessImpl::PreMainMessageLoopRun()` gives Android (POSIX, not Mac) the `PosixKeyProvider`, with the same tag, the same 16 key bytes (copied from the sync backend) and the same IV, and `JatterTokenStorage` gets it through `g_browser_process->os_crypt_async()`. So M147's stored pair decrypts on Android, with no exception like Mac's. `JatterTokenStorageTest.DecryptsM147AndroidFormat`, which runs the real `PosixKeyProvider` on M147-format values and had never run (it builds only on non-Apple POSIX), passes: `jatter_unittests` on the Android 15 x86_64 emulator, 23 of 23 (`out/Debug_x64`). The rest of the upgrade test (sign-in, site choices, first run) still needs an M147 app.
- **Android upgrade test on the emulator: not possible (2026-12-15).** The M147 Play bundle (`772701714.aab`: `site.beacon.staging`, 147.110.7727.16, arm64 only) converts to APKs signed with Chromium's debug key (`bundletool build-apks --ks=build/android/chromium-debug.keystore --ks-key-alias=chromiumdebugkey`), the key `out/Debug`'s M159 APK is signed with (SHA-256 `32a2fc74…`), so M159 installs over it as a real upgrade. M147 installs on the Android 15 x86_64 emulator and its first run works, but the emulator runs arm64 code through ARM translation (`libndk_translation`), and every renderer crashes in it (`berberis_HandleNoExec` on `memfd:exec` code), even with `--js-flags=--jitless`. The web app never loads, so there is no sign-in or key pair, and the app exits after repeated renderer crashes. The arm64 M159 build would do the same. Next: the same steps on an arm64 phone over USB (state checked through the app, as a phone has no root), or an x86_64 M147 build from a second checkout.

### Phase 5: tests

1. **Jatter's own tests:**
   - Desktop: `jatter_unittests`, `jatter_core_unittests`, `rag_ingestion_core_unittests`, the omnibox Jatter tests in `components_unittests` (`--gtest_filter='Jatter*'`), and `browser_tests` with `RagIngestionBrowserTest.*` and `JatterOmnibox*`.
   - iOS: `ios_rag_ingestion_unittests`, `ios_jatter_omnibox_unittests`, and the Jatter settings unit tests.
   - Android, on an Android host: `JatterAiPreferenceFragmentTest` and `JatterSuggestionProcessorUnitTest`. *(2026-12-14: both pass. `JatterAiPreferenceFragmentTest` passes unchanged in `chrome_junit_tests` (`out/Debug`), 4 tests on API levels 29 and 37 (8 runs). `JatterSuggestionProcessorUnitTest` passes in `chrome_junit_tests` (`out/Debug`), 4 tests on API levels 29 and 37 (8 runs). So does the upstream `FuseboxCoordinatorUnitTest` (27 tests, 54 runs), including Jatter's `testToolbarVisibility_offWithAskJatter`: with Ask Jatter on, 159's lazily started Fusebox toolbar is never created. Its setup for 159's `AutocompleteUIContext` holds. To build, it dropped `@SmallTest`: 159's omnibox `junit` target doesn't depend on `androidx_test_runner_java`, and upstream's Robolectric tests carry no size annotations. Build `chrome_junit_tests` outside VS Code with `-j 4` on a 30 GB host: `-j 8` ran out of memory.)*
   - *(2026-12-14: every Robolectric test file Jatter patched that is in `chrome_junit_tests` passes: 453 tests on API levels 29 and 37 (907 runs). Besides the three above: `LocationBarMediatorUnitTest` (324), `SendTabToSelfAndroidBridgeTest` (39), `UploadImagePreviewCoordinatorUnitTest` (27), `ComposeplateUtilsUnitTest` (14), `LocationBarFocusScrimHandlerUnitTest` (8) and `TabListEditorShareActionUnitTest` (6). Robolectric runs take no `--disable-features`, so the on/off comparison of step 2 can't be run the desktop way; the Jatter test classes set Ask Jatter on or off themselves. `PwaUniversalInstallBottomSheetCoordinatorTest`, in `components_junit_tests`, passes too: 4 tests, 8 runs. The 7 instrumentation tests Jatter patched ran on 2026-12-15, see below.)*
   - *(2026-12-15: the 7 instrumentation tests Jatter patched, on an Android 15 x86_64 emulator (`tools/android/avd/proto/android_35_google_apis_x64.textpb`) with an x64 debug build (`out/Debug_x64`: `out/Debug`'s args with `target_cpu = "x64"` and `symbol_level = 1`). On a 30 GB host, the AVD install, the emulator and the build must each run in a terminal outside VS Code: started from VS Code, each one got VS Code killed by `systemd-oomd`.*
     - *`ExternalNavigationHandlerTest` (`chrome_public_unit_test_apk`): 162 pass. 2 are skipped by design: they run only on Android 12 and earlier, and their Android 13+ versions pass.*
     - *`chrome_public_test_apk`, 145 tests: 60 pass, 4 are skipped (tablet-only, or restricted) and 81 fail. `PwaUniversalInstallBottomSheetIntegrationTest` and `WebappActionsNotificationTest` have no failures. The failures, matched by stack trace (no M147 run to compare, and none reproduced with Jatter's changes off), come from Jatter's own behavior or from running locally:*
       - *waiting for the native New Tab Page (`NativePage of type NewTabPage`), which Jatter replaces with its web app (the tab loads `beacon-staging-df5f2.firebaseapp.com`): 29 of `TabGridDialogTest`'s 34, 28 of `SelectableTabListEditorTest`'s 33, 1 of `SendTabToSelfCoordinatorTest`'s 10 and 1 of `FacilitatedPaymentsPaymentMethodsViewTest`'s 4;*
       - *"Sign-in isn't allowed!": Jatter turns Google sign-in off (since M147), as the iOS upstream tests above found: 9 of `SendTabToSelfCoordinatorTest`, 5 of `TabGridDialogTest` and 2 of `SelectableTabListEditorTest`;*
       - *3 of `SelectableTabListEditorTest` failed by the runner because an earlier test in their batch failed;*
       - *`FacilitatedPaymentsPaymentMethodsViewTest`: two Pix tests expected "go to Chrome settings", where the app says "Jatter settings" (strings decision D8). Their expectations now say Jatter, in all three Pix variants, and all three pass (rerun 2026-12-15; variant B's earlier New Tab Page failure didn't recur). `testEwalletAccountLinkingPromptRender` is a Skia Gold render comparison against Google's baselines, which a local build can't match (the upload is a dry run locally).*
   - *(2026-12-15: the `TODO(jatter-m159)` checks, on the same emulator, with the Chrome inside `chrome_public_test_apk` and no network.*
     - *Fusebox's new NTP "+" (`FuseboxFeatureUtils.shouldShowNtpPlusButton`): it can't show. After Jatter's first run (welcome, sign-in, site learning, Jatter Plus, all branded), `chrome-native://newtab/` and the toolbar's new-tab button both open Jatter's web app, never the native NTP that hosts the button. The focused omnibox has no Fusebox "+" or attachment controls, and a question shows the Ask Jatter row first. TODO removed.*
     - *`RagIngestionBottomSheetContent` was dead: commented out of `chrome/browser/ui/android/rag_ingestion/BUILD.gn` and created nowhere (the site-learning offer is a message banner). Deleted.*
     - *`RagIngestionManagementBottomSheetContent`: checked in code, not live (it needs a site in the learning-on or -off state, so network and a real sign-in). 159's `BottomSheetTypes` is on by default, so the sheet type decides, not `getPriority()`: this user-initiated, modal sheet supersedes any showing sheet except a user-critical one (password or payment sheets). M147's HIGH priority superseded every lower-priority sheet. User-critical sheets are modal and cover the toolbar button that opens this sheet, and a sheet that can't supersede is queued. TODO replaced by that note.)*
   - *(2026-12-15, with network on the emulator: the management sheet works. With AI Page Reading set to "Not allowed" (Site settings default), reloading example.com shows Jatter's owl button in the toolbar in its off state; tapping it opens the sheet, "Disabled for example.com" with its settings button, over a modal scrim. It opens only from that button, so it can't be opened over another sheet by hand: the sheets it can't supersede (user-critical) are modal and their scrim covers the button, as this sheet's own scrim did. With network, the NTP loads Jatter's web app.*
     - *Found (pre-existing since M147, `401b19cb23`): the owl button's screen-reader label is "RAG Ingestion", hard-coded in English in `RagIngestionButtonController.java`. Screen-reader users hear an internal name, untranslated. *Fixed 2026-12-15:* the button says "AI Page Reading", Site settings' name (`R.string.rag_ingestion_title`), checked on the emulator. The management sheet also announced Android's generic "OK" on opening and closing; it now says "AI Page Reading sheet opened" and "…closed" (not heard: the emulator image has no TalkBack). Its "RAG Ingestion Management Prompt" description is removed: `getSheetContentDescription()` is deprecated in 159 and nothing calls it.)*
2. **Upstream tests:** compare only Jatter on against Jatter off. Broad upstream filters already fail heavily on M147 for unrelated reasons. Re-check the fixtures listed in the "On by default" addendum of `docs/jatter/omnibox-ask-jatter-plan.md`.
3. **`testing/variations/fieldtrial_testing_config.json`:** Jatter builds apply this file because they have no variations server. Diff it from 147 to 159 for features that touch Jatter's surfaces: omnibox, composebox, AI Mode, NTP, first run and settings. New Google AI entry points may come on by default.
4. **Manual end-to-end check** on Mac with a throwaway profile:
   - first run, and sign-in token handoff from the web app;
   - RAG ingestion and login-wall detection;
   - visit upload;
   - Ask Jatter: the row, the shortcut, `@jatter`, and the AI Mode button;
   - the settings pages, which upstream rewrote in Lit;
   - shared links opening the app;
   - a branding sweep: About page, menus, dialogs, installer or DMG name, and bundle IDs.

Exit: Jatter tests pass on every platform, and on/off diffs show no new failures.

**Progress (2026-12-09 and 10, at `c8ac6a56bfaff` plus the test fixes below, Mac and iOS):**
- **Jatter's own tests pass.**
  - Desktop: `jatter_unittests` (23), `jatter_core_unittests` (23), `rag_ingestion_core_unittests` (77), `components_unittests --gtest_filter='Jatter*:*Jatter*:*Featured*'` (81), and `browser_tests --gtest_filter='*Jatter*:*RagIngestion*:SettingsTest.JatterAiPage'` (56).
  - iOS (iOS 27 simulator): `ios_rag_ingestion_unittests` (11), `ios_jatter_omnibox_unittests` (27, including the Jatter AI settings tests) and the EarlGrey module `ios_jatter_eg2tests_module` (3).
- **Upstream tests, Ask Jatter on against off** (`--disable-features=JatterOmniboxAskRow`), filtered to the areas Jatter patches (filters below):
  - `unit_tests`, 3,211 tests: 6 fail with Ask Jatter on, 4 with it off. The two that fail only with it on are web-app shortcut tests (`ShortcutMenuHandlingSubManagerExecuteTest.UpdateShortcutMenuItems`, `ShortcutSubManagerExecuteTest.ForceUnregisterAppInRegistry`) that timed out under load; run alone they pass 3/3 with it on and 1/1 with it off. The four that fail both ways test what Jatter changed on purpose:
    - `SiteSettingsHandlerTest.ZoomLevels` and `SearchboxHandlerAimEligibilityTest.GetCyclingPlaceholderConfig_AimEligibleReturnsEvergreenPlaceholders` expect upstream's English ("(Chrome error pages)", "Ask Google"; the second is D8 section 4.2.8);
    - `FirefoxImporterTest.ImportHistorySchema` expects `SetHistoryItems`, which Jatter's history import replaced with `SetHistoryVisits` (M147);
    - `DevToolsUIBindingsExtensionsTest.UpdatesForbiddenOriginsOnSearchEngineChange`: see "Found" below.
  - `components_unittests`, 7,506 tests: all pass both ways.
  - `ios_chrome_unittests`, 1,438 tests, the same both ways: 1,331 pass and 102 fail or crash. Jatter turns Google sign-in off by default (`kSigninAllowed` in `components/signin/internal/identity_manager/primary_account_manager.cc`, `kSigninAllowedOnDevice` in iOS `browser_prefs.mm`, both since M147). Upstream tests that sign in therefore hit `CHECK(SigninEnabled())` in `authentication_service.mm`, which ends the whole iOS test process. With both defaults turned back on in a throwaway build, 97 of the 102 pass. The other 5 test Jatter's own changes: its first-run screens (`FirstRunScreenProviderTest`, 2) and the overflow menu without What's New, Help and Share (`OverflowMenuMediatorTest`, 3). This also explains D4's notes: the `AppBarMediatorTest` failures and `ComposeboxPickerPresenterTest`'s CHECK come from the sign-in default, not from Ask Jatter. The sign-in suites themselves (`*Signin*`, `*Authentication*`, `*Account*`, …) were left out of the filter.
  - `browser_tests`, 2,115 tests: 1,577 pass with Ask Jatter on and 1,564 with it off. Both runs used `--disable-features=InitialWebUI` (the WebUI toolbar off), because the Mac's screen was locked. While it's locked nothing paints, so every browser test waits 65 s for the WebUI toolbar's first paint and fails.
    - 68 failed only with Ask Jatter on.
      - 57 are upstream tests of AI Mode's popup and its "+" menu, the location bar's add-context button and the Ask Google chip. While Ask Jatter is on, `omnibox::IsAimPopupEnabled()` returns false (D6 4.1), so none of these exist. Their fixtures now turn Ask Jatter off, as Stage 7 did for the other AI Mode tests (`JATTER(omnibox-ask)`): `omnibox_aim_popup_browsertest.cc`, `omnibox_aim_popup_share_across_windows_browsertest.cc`, `omnibox_context_menu_controller_browsertest.cc`, `omnibox_popup_resource_budget_browsertest.cc`, `omnibox_popup_ui_move_browsertest.cc`, `location_bar_view_browsertest.cc` (add-context button), `chrome_autocomplete_provider_client_browsertest.cc` (Ask Google chip) and `search_journey_tab_feature_browsertest.cc`.
      - The search-journey test types "How do tides work" and expects a Google results page. With Enter on Auto (the default), Jatter's classifier reads it as a question, so Enter asks Jatter. That is the intended behavior; the test assumes Enter always searches.
      - With these fixture changes, all 57 pass with Ask Jatter on. The other 11 timed out under load and pass when rerun with Ask Jatter on.
      - Other browser tests that type into the omnibox (default search policy, popup blocker, NTP-override dialog, all `*SearchJourney*`) show no difference between on and off.
    - 81 failed only with Ask Jatter off: timeouts and failures under load, for example `WebAppInstallDialogClosedTest` (24) and `WebUILocationBarBlockedClipboardUrlBrowserTest` (16). They were not rerun; Ask Jatter off isn't the shipped setting.
    - 470 fail both ways, so Ask Jatter is not the cause.
      - 276 are `WebAppIntegration` tests.
      - About 150 wait for a paint or for the WebUI toolbar (the locked screen).
      - Some are AI Mode tests that Jatter's D6 off-list disables on purpose: `ContextualTasks*` and `WebUIOmniboxAskGAboutThisPage` (Lens's Ask Google routing, the Ask Google composebox).
      - The rest include `HttpsUpgradesBrowserTest` (12), `SearchAiModePromoTabHelperBrowserTest` (5), `SearchEngineChoiceDialogBrowserTest` (5), `FirstRunServicePolicyBrowserTest` (3) and `ChromeLocationBarModelDelegateTest.IsNewTabPage` (Jatter's NTP).
      - Rerun with the screen unlocked on 2026-12-11 (below): 378 of the 470 now pass. Not done: comparing against an upstream 159 build.
**Mac, screen unlocked (2026-12-11, at `ba49164559bff` plus the fixture changes below):** each suite with Ask Jatter on and off (`--disable-features=JatterOmniboxAskRow`), with the WebUI toolbar left at its default.
- **`browser_tests`**, the same filter with `--test-launcher-jobs=4`, 2,117 tests: 2,025 pass with Ask Jatter on and 2,026 with it off.
  - 2 failed only with Ask Jatter on. Two `WebAppIntegration.WAI_InstallOmniboxIcon*` tests crashed 20 s apart on a dangling-pointer check in `web_app::internals::ScheduleUpdatePlatformShortcuts`. Rerun with Ask Jatter on, both pass 5 of 5 times.
  - 1 failed only with Ask Jatter off: `DevToolsExtensionTest.CantInspectRemoteNewTabPageAfterSearchEngineChange`. Rerun, it fails 5 of 5 times with Ask Jatter on and 4 of 5 with it off. It is the browser test of the `unit_tests` failure `DevToolsUIBindingsExtensionsTest` (see "Found" below), and Ask Jatter doesn't affect it. The test makes a search engine's new tab page a `localhost` page and expects DevTools extensions to be barred from it. Jatter's invalid `search::GetNewTabPageURL()` keeps the new tab page off that list.
  - 90 fail both ways, all of them already failing on 2026-12-09. By cause:
    - Jatter's new tab page (28). It is the web app, which tests can't reach, and its URL isn't `chrome://newtab`. The failures:
      - `WebUIOmniboxDropBrowserTest` (13);
      - `SearchEngineChoiceDialogBrowserTest` (4, `CHECK(search::IsNewTabOrigin(...))` in its guest-session helper);
      - the location bar model's NTP tests (`LocationBarModel*`, 3, and `ChromeLocationBarModelDelegateTest.IsNewTabPage`);
      - `ContentSettingBubbleModelMediaStreamTest.BubbleContentForNonBlockedMic`;
      - `FirstRunInitialPrefsImportNothing.ImportNothingAndShowNewTabPage`;
      - `ContextualSearchboxHandlerDriveSigninPromoBrowserTest.OnDriveUploadClicked_OnNtp_*`;
      - `ActionAndBrowserActionAPITest.TestSetBadgeTextGlobalAndTab` and `SSLUIWorkerFetchTest.MixedContentSettingsWithBlockingCSP_*` (2 each), which open `chrome://newtab` and wait for it to load.
    - AI Mode, Lens's Ask Google and contextual tasks, which Jatter's D6 off-list turns off (10): `ChromeAutocompleteProviderClientAskG*` (4), `LensSearchController*` (5; two crash on `CHECK(contextual_tasks_service_)`) and `ContextualTasksLensInteractionBrowserTest` (1).
    - Jatter's wording: "Ask" for "Ask Google" (D8 section 4.2.8) (2): `OmniboxEverywhereWebUITest.Omnibox` and `CrComponentsComposeboxTest.CurrentTabChip`.
    - Profiles and first run (22): 19 `ProfilePicker*` tests time out in sign-in and profile-opening flows (not traced). `FirstRunServicePolicyBrowserTest.OpenFirstRunIfNeeded` (3) expects upstream's first run.
    - Not traced (28):
      - `HttpsUpgradesBrowserTest` (12): `Security.NavigationRequestSecurityLevel` records one allowlisted HTTP navigation request more than expected;
      - `SearchPreloadBrowserTest.OnAutocompleteResultChanged_*` (6);
      - `SearchAiModePromoTabHelperBrowserTest` (5): crash on `DCHECK(!web_contents_)` in a test helper;
      - `LensOverlayControllerBrowserPDFContextualizationTest` (2), `SettingsSafetyHubTest.UnusedSitePermissionsModule` and `TrustSafetySentimentServiceBrowserTest` (2).
- **`interactive_ui_tests`** (first Mac run): 660 tests, one at a time. 468 pass with Ask Jatter on and 584 with it off.
  - 116 failed only with Ask Jatter on.
    - 69 test surfaces Jatter doesn't ship or hides: the full WebUI popup (`kWebUIOmniboxFullPopup` is off), the WebUI location bar, AI Mode's popup, and contextual tasks' omnibox context. They arrow to the popup's second row, where the Ask Jatter row sits, or they wait for AI Mode's popup, hint or eligibility, which Ask Jatter hides (D6 4.1). Their fixtures now turn Ask Jatter off (`JATTER(omnibox-ask)`):
      - `full_webui_omnibox_interactive_uitest.cc`;
      - `webui_location_bar_interactive_uitest.cc`;
      - `omnibox_aim_popup_interactive_uitest.cc`;
      - `omnibox_popup_location_bar_host_interactive_uitest.cc`;
      - `contextual_tasks_omnibox_context_management_interactive_uitest.cc`. It adds the feature to its own disabled list, because its base fixture sets up its list in `SetUp()`, so a separate list would be destroyed out of order.
    - 45 passed, then failed at exit (`FAILURE_ON_EXIT`) because Cmd or Option was held down. They fall in two windows when the keyboard was in use. Interactive tests need the keyboard and mouse left alone.
    - 2 vertical tab strip tests were flaky.
    - With the fixture changes, all 116 pass with Ask Jatter on.
  - None failed only with Ask Jatter off.
  - 76 fail both ways:
    - the full WebUI popup and toolbar, which Jatter doesn't ship: `FullWebUIOmnibox*` (48) and `OmniboxPopupViewWebUIFullV2Test` (1);
    - contextual tasks and Lens's Ask Google, on the D6 off-list: `ContextualTasks*` (13);
    - Jatter's new tab page, going by the test names: `OmniboxFocusInteractiveTest.NtpReplacementExtension_*` (5), `OmniboxViewViewsPlaceholderTest` (2, which also failed on M147) and `WebUIToolbarWebViewInteractiveTest.NewWindowAcceleratorFocusesOmnibox`;
    - `OmniboxAimWebUiEagerPopupInteractiveTest.QueryWithTabContext`, also Jatter's new tab page. The test opens `chrome://newtab`, and Jatter's navigator turns it into the web app's `https://` URL.
      - AI Mode's "add tabs" menu skips only `chrome://`, `chrome-untrusted://` and blank tabs (`IsValidTab()` in `omnibox_context_menu_controller.cc`). So it lists that tab, and first, as the active tab (`GetRecentTabs()`).
      - The test attaches it, but tests can't reach the web app, so the upload never finishes. It fails the same way with the D6 off-list's page-content features turned back on.
      - Test not changed. For a user who turns Ask Jatter off, AI Mode's menu would offer the Jatter tab itself.
    - not traced: `OmniboxContextualSuggestionInteractiveUiTest` (3) and `OmniboxFocusInteractiveTest.TabFocusStealing*` (2).
**Windows (2026-12-10, at `5630f6cfd9a` plus the fixes below, component debug build `out/m159_debug`):** the same filters, each suite with Ask Jatter on and off (`--disable-features=JatterOmniboxAskRow`), `--test-launcher-jobs=4`, the screen unlocked and the WebUI toolbar left at its default.
- **`unit_tests`**, 3,308 tests: 3,304 pass both ways. The 4 that fail both ways are the 4 Mac found (`ZoomLevels`, the Ask Google placeholder, `FirefoxImporterTest.ImportHistorySchema`, `DevToolsUIBindingsExtensionsTest`).
- **`components_unittests`**, 7,520 tests: all pass both ways.
- **`browser_tests`**, about 4,270 tests (more than on Mac: Windows-only and web-app integration tests match the filters): 4,136 pass with Ask Jatter on, 4,173 with it off. Of the passes, 423 (on) and 436 (off) were reported as `EXCESSIVE_OUTPUT`, which the launcher gives a test that passed but printed more than 512 KB. The output was `VERBOSE1` logging and Blink paint-tree dumps, which only appear with `--v=1`. No switch set it, and this morning's run had none, so something outside the build turned on Chrome's Windows event-tracing log provider (`base/logging_win.cc`) for part of the day.
  - 8 failed only with Ask Jatter on; the 2 that failed only with it off pass on rerun.
    - 5 crashed on `DCHECK(permit_fallback_vector_rasterization_for_testing_)` in the WebUI toolbar's `icon_table.cc`: "Don't know how to map: kJatterIcon". Ask Jatter's AI Mode page action shows `omnibox::kJatterIcon`, and the WebUI toolbar has no WebUI version of it. Release builds fall back to a raster image. **Fixed:** a `jatter` entry in the toolbar's iconset (`chrome/browser/resources/webui_toolbar/icons.ts`, the Jatter mark of the searchbox's `jatter.svg`) and its `KnownIcons()` mapping.
    - `SearchPrefetchServiceNavigationPrefetchBrowserTest.NavigationPrefetchIsServedForOmniboxOpenSelection` timed out 3 of 3. The fixture's tests select the popup's second row as the prefetched suggestion, and the Ask Jatter row sits there, directly below search-what-you-typed. **Fixed:** the fixture turns Ask Jatter off (`JATTER(omnibox-ask)`).
    - The other 2 (`NewTabPageTest.RealboxSearchbox`, `SettingsSafetyHubTest.SafetyHubModule`) timed out under load and pass on rerun.
  - 121 failed both ways. Mostly timeouts under load and the cases Mac found (Jatter's new tab page, first run, Lens's Ask Google routing, `HttpsUpgradesBrowserTest`). Also:
    - `WebUILocationBarBrowserTest.AllPageActionsPresent` crashed on the same DCHECK for `kRagIngestionIcon`, then on `NOTREACHED()` in `ActionIdToMojomPageActionId`. **Fixed:** `kActionRagIngestion` added to the mojom `PageActionId` (Jatter had added it to `kPageActionProperties` and `action_ids.h`, which that enum's `LINT.IfChange` ties it to) and to both switches in `toolbar_button_utils.cc`; the action's default image is now a raster image, like the one `RagIngestionPageActionController` shows, since the icon draws its own colours.
    - `ProfilePickerWithGlicParamBrowserTest.GlicLearnMoreClicked` crashed on an empty URL: see "Found" below. **Fixed.**
    - 13 `WebUIOmniboxDropBrowserTest` tests open `chrome://newtab` and wait for an empty omnibox. Jatter's new tab page is its web app, whose URL stays in the omnibox, so they time out. The variants that start with text pass.
  - With the fixes, every `WebUILocationBarBrowserTest`, `OmniboxPopupShareAcrossWindowsWebUILocationBarBrowserTest`, `SearchPrefetchServiceNavigationPrefetchBrowserTest`, `ProfilePickerWithGlicParamBrowserTest`, `*Jatter*` and `*RagIngestion*` browser test passes.
  - `WebUIToolbarWebViewBrowserTest.LoadExtension` (outside the filters) times out with Ask Jatter on and off, at its `ui_test_utils::NavigateToURL(chrome://newtab)`: Jatter's navigator (`browser_navigator.cc`) turns `chrome://newtab` into the web app's URL before the navigation starts, and `NavigateToURL` waits for a navigation that starts at the URL it was given (`set_expected_initial_url`), so it waits until the test times out. Any upstream test that navigates to `chrome://newtab` this way hangs instead of failing at once. Jatter's new tab page, as known; tests not changed.
- **Found (pre-existing since M147, not changed here):** `search::GetNewTabPageURL()` returns `GURL(jatter::kAppHost)`, a host with no scheme, so the URL is invalid. DevTools therefore leaves the new tab page (Jatter's web app) off the list of origins that DevTools extensions may not touch; upstream lists the NTP there. The other readers are `search.cc` itself, Android's `new_tab_page_url_handler.cc` and the Microsoft-auth NTP throttle.
- **Filters used** (each run with `--test-launcher-jobs=4`; on iOS, `iossim` runs one process, so a crash was recorded and the run resumed after it):
  - `unit_tests`: `*Omnibox*:*Autocomplete*:*TemplateURL*:*TemplateUrl*:*SearchEngine*:*Keyword*:*Shortcut*:*StarterPack*:*AiMode*:*Aim*:*AIM*:*BrowserAction*:*MainMenu*:*Composebox*:*Searchbox*:*Realbox*:*LocationBar*:*Jatter*:*ProfilePicker*:*FirstRun*:*StartupTab*:*ContentSetting*:*SiteSettings*:*SafetyHub*:*Importer*:*ProfileWriter*:*PrefsUtil*:*SettingsPrivate*:*LensOverlayQueryController*:*PageAction*:*TabUiHelper*:*DefaultBrowser*:*PageEmbeddings*:*Variations*:*FieldTrial*:SearchTest.*:*VersionUI*:*BrowserPrefs*:*PrefsMigration*`
  - `components_unittests`: `*Omnibox*:*Autocomplete*:*Provider*:*TemplateURL*:*TemplateUrl*:*Keyword*:*Shortcut*:*StarterPack*:*Search*:*Jatter*:*Featured*:*Classifier*:*Suggest*:*ContentSetting*:*History*:*Variations*:*FieldTrial*:*SafetyHub*:*Permission*:*OSCrypt*:*Keychain*`
  - `browser_tests`: `JatterOmnibox*:SettingsTest.JatterAiPage:*AiMode*:*Aim*:*AIM*:*Omnibox*:*Autocomplete*:*LocationBar*:*SelectedKeyword*:*Keyword*:*SearchEngine*:*TemplateURL*:*Realbox*:*Searchbox*:*Composebox*:*StarterPack*:*RagIngestion*:*BrowserAction*:CrSettings*:*FirstRun*:*ProfilePicker*:*Intro*:*SiteSettings*:*ContentSetting*:*PageInfo*:*VersionUI*:*StartupTab*:*SafetyHub*:*Importer*:*SettingsPrivate*:*PageEmbeddings*:*Jatter*`
  - `interactive_ui_tests` (Mac, 2026-12-11; one test at a time): `*AiMode*:*Aim*:*AIM*:*Omnibox*:*LocationBar*:*HintText*`
  - `ios_chrome_unittests`: `*Omnibox*:*Autocomplete*:*Composebox*:*Aim*:*AIM*:*AiMode*:*AppBar*:*LocationBar*:*Jatter*:*FirstRun*:*ContentSetting*:*PageInfo*:*Toolbar*:*NTP*:*NewTabPage*:*Assistant*:*Cobrowse*:*SafariDataImport*:*DefaultBrowser*:*WhatsNew*-*Signin*:*SignIn*:*Authentication*:*Account*:*Consistency*:ComposeboxPickerPresenterTest.*:*Collaboration*`
- **Found and fixed (pre-existing since M147):** four help URLs in `chrome/common/url_constants.h` had their `https://support.google.com/` half replaced by `""`, leaving relative, invalid URLs: `kSigninOnDesktopLearnMoreURL` (the profile picker's "Learn more" with no profiles; debug builds crash on it), `kRelatedWebsiteSetsLearnMoreURL` (cookie settings), `kPasswordCheckLearnMoreURL` and `kUpgradeHelpCenterBaseURL` (Windows update errors, which append the error code). They now point to `https://jatter.ai/help`, as their siblings do, the update one as `https://jatter.ai/help?error=`. No other string in `chrome/`, `components/` or `ios/` has that pattern.
- **Item 3** (testing config) is D6, done. **Item 4** (manual check on Mac) was done on 2026-12-09 with a fresh M159 profile: first run, the web app's key and token handoff, login-wall detection, ingestion, encrypted visit upload, Ask Jatter, Jatter's settings and branding. Not yet checked: shared links opening the app (`ca3353b823a18`, in `main` and so in the merge). The Mac build can't check them: the links open the iOS and Android apps, and the web app files they need aren't deployed. Installer and DMG name: checked in code only (no DMG built). Every M147 Jatter change in `chrome/installer/mac` and `BRANDING` is in the merge: product, company and installer names, bundle ID `site.beacon.jatter`, team ID, Gatekeeper assessment off, no pkg install scripts, and the `sign_chrome.py` and notarization additions.

### Phase 6: land and push

1. Merge the latest `main` into `jatter-m159-merge`, to pick up M147 work that landed in the meantime.
2. Catch up to the newest 159 patch (decided, Q1). Later 159 tags build on `.58`, so `git merge 159.0.8154.<n>` is a small merge and needs no synthetic commit.
3. **Push in steps.** The new upstream objects are about 4 GB (the fetch grew `.git` from 50 to 54 GB), and GitHub rejects pushes over 2 GB.
   - First push upstream history to a temporary branch in several pushes: a few commits along `159.0.8154.58`'s first-parent history, each under 2 GB.
   - Then push `jatter-m159-merge`.
   - Delete the temporary branch afterwards.

   No force push is needed. I couldn't check whether the GitHub repo is a fork of a Chromium mirror (`gh` isn't installed here). That doesn't change the procedure.
4. Fast-forward `main` to `jatter-m159-merge`. Keep `jatter-m147-release` until M159 ships on every platform.

**Progress (2026-12-15):**
- **Step 1: nothing to merge.** `origin/main` is still `b1f652e75f1de` (the plan and `rebrand_strings.py`), already in this branch. No other branch has M147 work newer than 2026-12-08.
- **Step 2: merged `159.0.8154.111`** (`fea3c7b05ee3f`), the newest 159 tag that day. It descends from `.58`, so the merge base is `.58`: 854 upstream commits, 1,256 files.
  - The only conflicts were 23 `.xtb` files. `rebrand_strings.py merge --stage` resolved them and re-branded the other managed string files (549 clean, none in conflict). `report` found nothing to curate: upstream's only change to a string source adds two Indigo messages without a brand name. `rekey` restored the translations of rebranded messages, and `check` passes (486 files). The merge's translation changes are exactly upstream's own (91 files), rebranded.
  - `chrome/VERSION` merged by itself to `159.111.8154.111` (Q2).
  - No code conflicts. Jatter's delta from upstream is unchanged: the same 2,481 files, and outside translations the same lines.
  - `fieldtrial_testing_config.json` doesn't change from `.58` to `.111`, so D6 and the override list hold as they are.
  - One upstream change touches what Jatter relies on: content-settings observers now get one notification (`d232e1cf11f8b`, a use-after-free fix), and the set-based `OnContentSettingChanged()` forwards to the deprecated one by default. Both `RagIngestionService`s (desktop and iOS) implement the set-based one, so they are unaffected.
  - `gclient sync` updated skia, v8, ANGLE, Dawn, PDFium and libvpx.
- **Mac builds and tests at `.111`.** `chrome` (`Jatter 159.111.8154.111`), `unit_tests`, `components_unittests` and `browser_tests` build in `out/staging_debug` (2 h 14 min after the sync). Full `gn check` passes after a fix: `17b1dff5bd535` (2026-12-10) included `jatter_features.h` in the search-prefetch browser tests without the dependency (`36c283cbb51fb`). Tests pass: `jatter_unittests` (23), `jatter_core_unittests` (23), `rag_ingestion_core_unittests` (77), `components_unittests` with Jatter's, featured-search, field-trial (including Jatter's off-list) and update-signing (`*RequestSenderTest.*`, 18 including `JatterCupKeySelection`) filters (118 and 72), the 25 upstream `unit_tests` suites in files Jatter patched (367), and every `*Jatter*`/`*RagIngestion*` browser test plus `SettingsTest.JatterAiPage` (57). The browser tests need `--disable-features=InitialWebUI` while the screen is locked: otherwise every test waits for the WebUI toolbar's first paint (`webui_test_utils.cc`), which a locked Mac never does.
- **iOS builds and tests at `.111`.** `ios/chrome/app:chrome` (`site.beacon.staging`, 159.8154.111) builds in `out/ios_sim_staging_debug`. In the iOS 27 simulator: `ios_rag_ingestion_unittests` (11), `ios_jatter_omnibox_unittests` (27) and the EarlGrey module `ios_jatter_eg2tests_module` (3) pass.
- **Ask Jatter on and off at `.111` (Mac, screen unlocked, 2026-12-15).** `browser_tests` with Phase 5's filter, `--test-launcher-jobs=4` and the WebUI toolbar at its default, once with Ask Jatter on and once with `--disable-features=JatterOmniboxAskRow`: 2,119 tests (2 more than on 2026-12-11), 2,027 pass with Ask Jatter on and 2,028 with it off.
  - 1 failed only with Ask Jatter on: `LensComposeboxControllerBrowserTest.LogsComposeboxMetrics`. Its second query's `kQueryIssued` sample, which waits on a mocked handshake, hadn't arrived when the test checked. Rerun one at a time, it passes 5 of 5 times both ways. Ask Jatter doesn't touch Lens's side-panel composebox.
  - None failed only with Ask Jatter off. `DevToolsExtensionTest.CantInspectRemoteNewTabPageAfterSearchEngineChange`, off-only on 2026-12-11 (it then failed 4 of 5 times with Ask Jatter off), now fails both ways.
  - 91 fail both ways: the 90 of 2026-12-11, in the same causes and numbers (new tab page 28, D6 off-list 10, "Ask" wording 2, profiles and first run 22, not traced 28), plus that DevTools test.
  - No test passed only on a retry. Each run took about 58 minutes.
- **`interactive_ui_tests` with Ask Jatter on and off at `.111` (Mac, 2026-12-16).** Phase 5's filter, one test at a time, once with Ask Jatter on and once with it off: 660 tests. After the rerun below, 584 pass both ways, as on 2026-12-11, and none fails in only one mode.
  - The first runs (1 h 48 min on, 2 h 1 min off without a 21-minute pause) had 4 failures only with Ask Jatter on and 18 only with it off. 21 of the 22 are upstream's full WebUI popup and WebUI location bar tests, whose fixtures turn Ask Jatter off (`JATTER(omnibox-ask)`), so both modes run them the same way. The 22nd, a vertical tab strip test with the full WebUI popup, failed with Ask Jatter off. A log of keyboard and mouse input, taken every 30 s, showed input in the minute of each failure, with one exception: the test that was running when the run was paused timed out when it resumed. No test reported a stuck modifier key this time.
  - The rerun of those 22, plus `WebUILocationBarInteractiveUiTest.Placeholder/Cutout` (failed both ways, each time during input, at different steps), with no keyboard or mouse input after an unlock in its first 20 seconds: all 23 pass with Ask Jatter on and with it off.
  - 76 fail both ways, the causes and numbers of 2026-12-11: full WebUI popup and toolbar 49, contextual tasks 13, Jatter's new tab page 9 (`NtpReplacementExtension_*` 5, `OmniboxViewViewsPlaceholderTest` 2, `WebUIToolbarWebViewInteractiveTest` 1, `OmniboxAimWebUiEagerPopupInteractiveTest.QueryWithTabContext`), not traced 5.
  - Lesson: interactive tests can't share the Mac with its user. A runner that waits for two idle minutes before it starts doesn't help once someone comes back.
- **Android builds at `.111` (checked 2026-12-17).** `chrome_public_apk` in `out/Debug` (arm64 debug, staging, lint off, `JATTER_VERSION_OFFSET=0`) is up to date with the `.111` sources and synced dependencies: `autoninja -j 4 -C out/Debug chrome_public_apk` had nothing to rebuild, since the APK was already built after the sync (2026-12-16). `aapt2 dump badging`: `site.beacon.staging`, version name `159.111.8154.111`, version code 815411104, above M147's 772701714. This APK hasn't been installed or run at `.111`; the x64 test APK has (next item).
- **Android: Ask Jatter on and off at `.111` (2026-12-17).** `chrome_public_test_apk` from `out/Debug_x64` (`159.111.8154.111`, also up to date after the sync), on the Android 15 x86_64 emulator with network, once with Ask Jatter at its default (on) and once with `--disable-features=JatterOmniboxAskRow`, no retries. The runner passes that flag to the app's command line, and the test harness turns it into a `FeatureOverrides` test value, which Java's cached flag `sJatterOmniboxAskRow` reads (`CommandLineFlags.java`, `CachedFlag.java`); the flag was on every test of the off run. Filter: the 57 test classes whose names contain Omnibox, Autocomplete, LocationBar, SearchEngine, TemplateUrl, Fusebox, Composeplate, Composebox, AiMode, Aim, Jatter, RagIngestion, FirstRun, Fre, SiteSettings, ContentSetting, PageInfo, NewTabPage, Ntp, Toolbar, Homepage (823 tests in the test list). About 42 minutes per run.
  - 701 tests ran, the same both ways: 316 pass, 341 fail and 44 are skipped. **None passes or fails in only one mode.** The 122 that didn't run, the same in both runs, are mostly `FirstRunIntegrationTest` (58) and `PageInfoDiscoverabilityTest` (25); the runner leaves out disabled and device- or SDK-restricted tests (not checked one by one).
  - The 341 failures, grouped by error message: 139 render tests compared with Google's Skia Gold images, which a local build can't match (mostly first-run sign-in and homepage settings); 87 waiting for the native New Tab Page, which Jatter replaces with its web app (as on 2026-12-15); about 44 failed by the runner after an earlier test in their batch failed (mostly first-run sign-in); 36 time out after 3 s waiting for a condition, mostly in first-run and NTP tests (not traced one by one); the rest are small groups: sign-in views missing (Jatter turns Google sign-in off), 5 native crashes and a few assertions. None was compared with M147 (no M147 run).
  - The tests closest to Ask Jatter, `OmniboxTest`, `LocationBarTest` and the toolbar tests, match both ways. Robolectric tests take no feature flags (Phase 5); Jatter's own Robolectric tests set Ask Jatter on and off themselves and pass. Android's C++ suites weren't run: Android's Ask Jatter code is Java, and the Mac runs cover the C++ side.
- **Not done at `.111`:** the Windows build (Maksim) and a manual check. Upstream's `.111` changes near Jatter's surfaces are security and crash fixes: a use-after-free in the composebox handlers' query open, cross-device tab suggestions limited to HTTP(S), an NTP parameter fix, plus Indigo's Web & App Activity toast (Indigo is off, D6). No first-run, settings or Ask Jatter code changed.
- **Step 3: not needed in steps.** The push of `jatter-m159-merge` at `.111` is 27 MiB of new objects.
- **Step 4: `main` fast-forwarded (2026-12-16).** `origin/main` moved from `b1f652e75f1de` to `4293b3140ce29`, the tip of `jatter-m159-merge` at `159.0.8154.111`. No merge commit was needed: the old `main` was already in the branch, and no M147 branch on origin has commits outside it. Every commit was already on origin, so the push moved only the branch. `jatter-m159-merge` was then deleted, locally and on origin, the same day; new work goes on `main`, and other checkouts should switch to `main` and run `git fetch --prune`. `jatter-m147-release` (`a50951f0074c1`) stays for M147 hotfixes until M159 ships on every platform.

---

## 4. Files Jatter patched that upstream deleted or moved

Each one needs its Jatter change ported. The ones that matter most:

| File in 147 | Jatter change | In 159 |
|---|---|---|
| `chrome/browser/ui/tab_helpers.cc` | +12: attaches `RagIngestionTabHelper` (not in Incognito), `JatterAnalyticsTabHelper` and `JatterTabHelper` | Gone. Tab helpers are now attached from `chrome/browser/ui/tabs/tab_features.cc`. **If this is dropped, RAG ingestion and analytics stop and nothing fails to compile.** Check Android's attach path too. |
| `chrome/browser/ui/browser_navigator.cc` | +18 | Moved to `chrome/browser/ui/navigator/browser_navigator.cc` |
| `chrome/browser/ui/views/location_bar/ai_mode_page_action_icon_view.cc` | +15: Ask Jatter AI Mode button hook | Gone (new page-action framework) |
| `chrome/browser/ui/views/page_action/page_action_icon_controller.cc` | +12 | Gone (new page-action framework) |
| `chrome/browser/resources/settings/ai_page/ai_page.html` and 5 more settings `.html` files | +44 in `ai_page.html`; small edits in about, icons, personalization and menu | Settings moved to Lit templates (`*.html.ts`). Rewrite, don't merge. |
| `components/privacy_sandbox_chrome_strings.grdp` | branding (+30/−30) | Gone; check where the strings went |
| `ios/chrome/browser/flags/ios_chrome_flag_descriptions.cc` | +7: Ask Jatter iOS flag | Find the new home of the flag descriptions |
| `ios/chrome/browser/ntp/ui_bundled/new_tab_page_header_view_controller.mm` | +1 | Gone |
| `components/os_crypt/sync/BUILD.gn` | +1 visibility | Removed with the component (Phase 4) |
| `chrome/installer/util/util_constants.cc` | +1/−1 | Gone (only the `.h` remains) |
| 9 Android files: `privacy_sandbox` fragments, `SyncPromoController`, `LocationBarFocusScrimHandler` and their tests | branding and small UI edits | Gone; owners decide |
| 4 assets: `webstore_icon_24.png` (100% and 200%) and the Safari import PDFs on iOS | Jatter artwork | Upstream dropped them; probably nothing to do |

## 5. Risks

1. **Hooks silently lost** when a file was deleted or moved, as with `tab_helpers.cc`. This causes no compile error. Mitigation: the section 4 checklist, `RagIngestionBrowserTest.*`, and the manual check.
2. **The browser loses its copy of the key pair on update** if the `OSCrypt` port can't read M147 data. Uploads then lack encrypted fields until the web app sends the key again. Mitigation: a port that reads the same secret, the upgrade test, and the web app re-sending the key on load (Phase 4, Q3).
3. **Behaviour changes without conflicts** in the upstream areas Jatter patches most: omnibox, AI Mode and composebox, NTP, first run, and settings (now Lit). The testing config may also turn on new upstream features.
4. **Android and Windows can't be built on this Mac.** Max (Android) and Maksim (Windows) handle them on their own hosts (Q4). Their work starts once the shared parts build, which puts them on the critical path. *(Windows builds and passes Jatter's tests as of 2026-12-09; its installer still needs the signing host.)*
5. **Branding leaks** from new upstream strings, files and icons (Phase 1 and Phase 2 step 3).
6. **`main` moves during the work.** Handled by the forward merge in Phase 6.
7. **GitHub's push size limit.** Handled by pushing in steps (Phase 6).

## 6. Decisions (answered 2026-12-08)

- **Q1. Exact target.** **Decided 2026-12-08:** do all the merge work against `159.0.8154.58`. Just before release, merge the newest 159 patch on top (Phase 6 step 2, no longer optional). For context: `.59` went stable on desktop the same day, iOS stable is `.57`, and the 159 branch has tags up to `.82`.
- **Q2. Version numbers after the move.** **Decided 2026-12-08:** `MINOR` stays Jatter's release number (111 at the merge; it still bumps for each Jatter release), and `PATCH` equals upstream's patch. The merge produces `159.111.8154.58`, and the catch-up merge produces `159.111.8154.<n>`. A rebuild on the same upstream patch bumps `MINOR`, not `PATCH`. Android version codes (`(BUILD × 1000 + PATCH) × 100 + JATTER_VERSION_OFFSET`) stay above M147's because `BUILD` rises from 7727 to 8154.
- **Q3. Key-pair fallback.** **Decided 2026-12-08:** port to 159's same-secret providers (Keychain, DPAPI) and test that M147 data decrypts. As a safety net, change the web app to send the valid key whenever it loads inside the Jatter browser. Never sign users out to recover it. Details in Phase 4 step 1.
- **Q4. Who builds and tests Android and Windows.** **Decided 2026-12-08:** the platform owners do, on their own hosts and on the same `jatter-m159-merge` branch. Max takes Android: 55 conflicted files (109 hunks) and 9 files upstream deleted. Maksim takes Windows: 9 installer files (9 hunks) and 1 deleted file. Desktop Mac, shared code and iOS are resolved, built and tested on the Mac first, so the shared parts are settled before they start.
- **Q5. Resources.** **Decided 2026-12-08:** both are approved. Use a second checkout (a `git worktree` sharing the existing object store). Expect roughly 150–200 GB with one desktop debug build and an iOS build; `out/staging_debug` alone is 100 GB today, and 493 GB is free. Push the full upstream history (about 4 GB) to GitHub in steps under 2 GB each (Phase 6 step 3).

### 6.1 Decisions on the merge's follow-ups (answered 2026-12-08)

- **D1. Safety Hub and "learn from this site".** Keep `RAG_INGESTION` out of Safety Hub (done in `a094369caa9d0`): no last-visit tracking, so no write-back to the backend and no auto-revocation as unused. A learning choice changes only when the user changes it.
- **D2. Incognito.** Stop inheriting "allow" into Incognito: register `RAG_INGESTION` as `INHERIT_IF_LESS_PERMISSIVE`, upstream's rule for data-access permissions. `ContentSettingsRegistryTest.Inheritance` then passes unchanged. *(Done.)*
- **D3. Update signing.** Generate a Jatter ML-DSA-44 CUP key pair (the private key never goes in the repo), put its public key and a new key version in `components/update_client/request_sender.cc`, and have the update server's owner add ML-DSA-44 signing before M159 ships. Write the server-side requirements down for them. *(Brief: `docs/jatter/m159-update-signing-brief.md`. Writing it found two more things: the browser's component updater talks to Google's server through the same CUP code, so the Jatter key must apply to Jatter's update server only (M147 applied it everywhere, which likely broke component updates); and the RSA key that signs the Windows update CRX, which the CRX verifier trusts as Jatter's publisher key, is committed unencrypted at `chrome/installer/mini_installer/codesign/jatter_update_key.pkcs8.der`. The brief recommends replacing it.)* *(Browser side done 2026-12-11: Jatter's ML-DSA-44 public key, key ID `ML-DSA-44-1`, is in `request_sender.cc`. Its SubjectPublicKeyInfo's SHA-256 is `ab89f44f9637bc223ca926fac7ea31c956a7645c5fbd0132bf728429ad13bdc9`. Staging and production share it. It applies only to the hosts of `update_check_url` in `chrome/updater/branding.gni` (`kJatterUpdateHosts`), so every other server keeps Google's key `ML-DSA-44-16`. Test: `RequestSenderTest.JatterCupKeySelection`.)* *(Server side on staging done 2026-12-12: the update function signs ML-DSA-44 replies with the matching private key, deployed by CI on a push to the backend's `staging` branch. A live staging reply verifies with Jatter's public key, over the data `Cup::ValidateResponse` checks, both with `@noble/post-quantum` and with the browser's own BoringSSL; a tampered signature is rejected. Still to do: production. On 2026-12-15 production still ran the old code: a request with an unknown ML-DSA key ID gets "Invalid Omaha Request" there and "Unknown CUP key" on staging. Until production signs, M159 can't get updates from it. The package-signing key is still undecided.)*
- **D4. Ask Jatter on iOS.** Show the Ask Jatter row in the composebox's suggestions and hide the composebox's AI Mode entry points (closest to M147 on iOS). *(Done 2026-12-09. The composebox stays on, as upstream. While Ask Jatter is on, `IOSChromeAimEligibilityService::IsAimAllowedByFeatureAndPolicy()` returns false, so every AI Mode entry point is hidden as for users Google says aren't eligible: the composebox's AI Mode chip, tools and "+" menu, the app bar button, the NTP button and tile, AI Mode suggestions. In regular search the composebox classifies its input like the location bar, so `JatterProvider`'s row shows. EarlGrey's mock eligibility service follows Ask Jatter too, and upstream's AI Mode EarlGrey tests turn Ask Jatter off. Tests: `ios_jatter_omnibox_unittests` (eligibility with Ask Jatter on and off) and a new EarlGrey module `ios_jatter_eg2tests_module`, which checks the row in the composebox, no "+" or AI Mode chip, and Return on a question opening Jatter's prompt URL. All pass in the iOS 27 simulator. Upstream's AI Mode unit suites pass: 428 tests. The 26 `AppBarMediatorTest` failures happen with Ask Jatter off too, and `ComposeboxPickerPresenterTest` hits a sign-in CHECK; both are for Phase 5. Not changed: the eligibility service still asks Google's server at startup whether the user may use AI Mode, as in M147.)*
- **D5. Desktop first run.** Force `FirstRunDesktopRevamp` and `PreFirstRunDesktopRefresh` off in Jatter builds, so the first run behaves as in M147. *(Done: `components/variations/service/jatter_feature_overrides.h` lists features Jatter forces off. It also lists `FirstRunDesktopRefresh`, which the revamp needs and which 159 enables by default on Windows; M147 had it off everywhere. The list is registered right after the command line's overrides, so the testing config skips their studies, and `--enable-features` or chrome://flags still turn them back on.)*
- **D6. Testing config.** Keep applying `fieldtrial_testing_config.json`, plus a Jatter override list (`jatter_feature_overrides.h`, from D5) that turns off features that clash with Jatter. Prepare the ~215 newly enabled features that touch Jatter's surfaces for review, grouped by surface, with a suggested on/off for each. *(List started 2026-12-09 in `docs/jatter/m159-testing-config-review.md`. Decided the same day and in the override list: section 1, the five Google AI rows on the AI settings page; section 2, Gemini in Chrome (`Glic`); section 3, contextual tasks, password sharing with Google's agents and the context hub; section 4, the omnibox (AI Mode's composebox hidden in code while Ask Jatter is on, three features off); section 5, Lens's privacy notice; section 6, autofill (Shopping off, and settings hides Autofill AI's categories in code); section 7, keep the GlowUp look; section 8, keep the WebUI toolbar buttons and startup changes; section 9, no override for Android's first run; section 10, no override for Gemini on iOS (its app bar "Ask Google" button goes to D4); section 11, the rest triaged, with location headers, the page-content cache and extraction study, and a Windows promo off.)*
- **D7. Mac Keychain with `--user-data-dir`.** Keep upstream's `KeychainKeyProviderUserDataDirProtection`. Upgrade tests on Mac use the default profile folder.
- **D8. Strings.**
  - Drop "may personalize Search and other services based on your history." wherever M147's rebranding left it without its subject (about 34 messages).
  - Privacy disclosures name Google where data goes to Google's servers ("…is sent to Google"), in M147's messages and 159's. List each message with where its data goes, for review.
  - Google services keep their real names ("Google Wallet", "Google Translate", "Google Maps"); the browser's own features use Jatter's name ("Jatter Password Manager").
  - *(Applied 2026-12-09; record and open questions in `docs/jatter/m159-strings-review.md`. 31 subjectless sentences dropped; 414 messages name Google's services or say that data goes to Google again; "Chrome" in `autofill_strings.grdp` and `password_manager_strings.grdp` is now Jatter, and `rebrand_strings.py`'s rules for those files say so. Its section 4 (about 85 messages, "Google Password Manager" and "Ask Google…" among them) was decided 2026-12-10: keep M147's text, except that the Sogou dialog's button is "Keep Google" again and the Android re-engagement notification, whose title has no Jatter wording, is on Jatter's feature-off list. Its section 5 was decided 2026-12-10: the 10 string files Jatter builds but never rebranded that said "Chromium" (43 messages, such as "Relaunch Chromium" and "not trusted by Chromium") are now managed by `rebrand_strings.py` with the "Chromium" rule and re-keyed (3,403 of 3,483 translations). Still open: the Android terms-of-service title (waits for Jatter's legal page URLs) and literal "Chrome" in 310 messages of 41 other unmanaged files, found 2026-12-10. That work started the same day with the warning pages (`security_interstitials_strings.grdp`, `reset_password_strings.grdp`: "Jatter strongly recommends going back to safety"); `rekey` now prefers the translation of the message copy Jatter builds. For files Jatter started managing in M159, `rekey` keeps upstream's translation where it can't rebrand one (decided 2026-12-10), so those messages stay in the user's language.)*
- **D9. Translations.** Extend `tools/jatter/rebrand_strings.py` to re-key rebranded `.xtb` entries to the fingerprints of the rebranded English messages, so translations are used again. Check a few languages in a built browser. *(Done 2026-12-09: `rebrand_strings.py rekey` wrote 109,406 translations to 809 `.xtb` files, in a generated block at each file's end, and `merge` and `check` ignore that block. A translation stays English when it lacks a word the English replaced (the brand in the language's own script, or an inflected "Google Chromen"), or when it names Google where Jatter's English doesn't. "Google Chrome" also matches across a no-break space, as French writes it. French, German and Japanese checked in the Mac build: "À propos de Jatter", "Über Jatter", "Jatter について", and the Safe Browsing disclosure names Google in each.)*

## 7. Follow-ups from the merge (2026-12-08)

Nothing has been compiled. Each item names the area and, where needed, who decides.

**Must fix before M159 ships**
- **Update signing (Windows, Mac).** 159's `update_client` accepts only ML-DSA-44 CUP signatures (upstream `b5589ebe1d1bd`). Jatter's ECDSA CUP key can't be carried over. Jatter's update server needs an ML-DSA-44 key pair and server-side signing, or updates break. *(Browser side done in `7bc82e8ad37`: `request_sender.cc` uses Jatter's ML-DSA-44 public key for Jatter's update hosts only and Google's for every other server. Its tests, `RequestSenderTest.*` with `JatterCupKeySelection`, pass on Windows (83 of 83, 2026-12-11). The staging server signs since 2026-12-12; production is still to do (see D3).)*
- **iOS composebox.** 159 removed the classic omnibox on iOS. Jatter's M147 way of turning the composebox off would break the omnibox, so `IsComposeboxIOSEnabled()` is true again (TODO in `features.mm`). Under Ask Jatter, the composebox and its AI Mode entry points return, and the Ask Jatter row is hidden there. Needs a design: hide AI Mode in the composebox and let `JatterProvider` show its row there. `jatter_omnibox_suggestion_unittest.mm` no longer holds.
- **First run (desktop).** The testing config turns on `FirstRunDesktopRevamp` and `PreFirstRunDesktopRefresh`. Chrome's first-run sounds and toolbar then wrap Jatter's steps, and "Start browsing" `CHECK`s that the step is the feature showcase. Decide, probably to disable them for Jatter. The "don't skip first run by policy" change moved to `ProfilePicker::ComputeFirstRunSkipReason`, so `ProfilePickerTest.ComputeFirstRunSkipReasonPromotionsDisabled` will fail.
- **Testing config (all platforms).** Jatter applies `fieldtrial_testing_config.json` unchanged, and 159 newly enables 813 features. About 215 touch Jatter's surfaces: Gemini in Chrome (`Glic*`), contextual tasks, `OmniboxEverywhere`, `ComposeboxPersistentAimButtonOmnibox`, `WebUIOmniboxAskGAboutThisPage`, the GlowUp refresh, WebUI toolbar buttons, Android `AndroidFreLayoutUpdate`, and more. Decide whether Jatter overrides part of the file.

**Compile work for Phase 3 (known so far)**
- iOS factories `jatter_analytics_service_factory.h`, `jatter_firebase_client_factory.h` and `rag_ingestion_service_factory.h` include the removed `profile_keyed_service_factory_ios.h`. Port them to `TypedProfileKeyedServiceFactoryIOS`. *(Ported, not yet compiled.)*
- Jatter omnibox code that still uses `AutocompleteMatchType::FOO` must move to `omnibox::AutocompleteMatchType::kFoo`, and `TYPE_*` to `AutocompleteProvider::Type::k*`.
- *(Done in `6453aefc0db99`.)* `rag_ingestion_service.cc` called the removed `GetBrowserForMigrationOnly()`; the first-run step controllers needed 159's step-controller API; desktop `jatter_token_storage.cc` used the removed OSCrypt sync (Phase 4); `gn check`; formatting of the changed lines.
- iOS `jatter_token_storage.mm` is ported to OSCrypt Async, not yet compiled.
- Android (built on Linux 2026-12-14, see Phase 3):
  - *(Done 2026-12-14: `chrome_public_apk` builds; see Phase 3, Android.)* `ToolbarTabControllerImpl.mHomepageUrlSupplier` is unused (Error Prone), as was other Java Jatter commented out;
  - `RagIngestionButtonController` sits in `:core_java` but shares its package with `:optional_button_java` (the build passes; whether to move it is open);
  - the TODOs in the Fusebox, RAG bottom sheet and search-engine tests;
  - `autocomplete_match_android.cc` is unchecked.

**Behaviour to confirm**
- **WebUI omnibox popup.** It is on by default in 159. The Ask Jatter row's screen-reader name is tested in the views popup only, and the WebUI popup's compose button still shows AI Mode text and icon (`omnibox_popup_ui.cc` `PopulateAiModeButtonUiConfig`). *(Fixed 2026-12-11: under Ask Jatter the button reads "Ask Jatter" with Jatter's icon and tooltip, in the popup's load-time data and in `WebuiOmniboxHandler::OnAiModeButtonConfigChanged()`, as the location bar's button does; unit tests `OmniboxPopupUITest.ComposeButton*`. Only the full WebUI popup (`kWebUIOmniboxFullPopup`, off by default and not in the testing config) shows this button, and clicking it already asked Jatter through `OmniboxEditModel::OpenSelection()`.)*
- **RAG page action (new framework).** It now sits left of the bookmark star, and the separator line is gone. It may show in popup windows. With `kWebUIToolbar` on (off by default and in the testing config) it now has a mojom `PageActionId` and a raster default image (fixed 2026-12-10, see Phase 5 Windows). `JatterOmniboxLegacyAiModeIconBrowserTest` was removed; its replacement, `JatterOmniboxBrowserTest.AiModePageActionViewShows`, checks the location bar's AI Mode page action view (text, tooltip and screen-reader name are Ask Jatter's) (2026-12-11).
- **Android extensions of Ask Jatter's gates, to confirm:** the NTP "+" button is hidden, as is the 3P AI Mode NTP button; Home in a new tab or window opens the NTP. Incognito Home now uses `getNtpUrl(isIncognito)`. The bottom-toolbar suggestion reversal is obsolete: 159 always puts the focused omnibox on top. Update `omnibox-ask-jatter-plan.md` to match.
- **iOS:** the NTP redesign's own avatar button (`IsNTPRedesignEnabled`) isn't hidden.
- **iOS first run:** 159 rewrote `PromoStyleViewController`'s banner (aspect-fill into a box sized from the screen), so the welcome screen crops the near-square Jatter mascot (top of the head and chin cut). Needs a banner-shaped asset or a Jatter-side layout change.
- **Enum values:** `RAG_INGESTION` moved from 145 to 149 in the content-settings histogram, and from 69 to 84 for the Android message. The new page action takes `PageActionIconType` 100.
- **Branding left to brand:**
  - *(Done 2026-12-11.)* new support.google.com URLs in `chrome/common/url_constants.h`: `kUniversalOptOutLearnMoreURL`, `kInstallDialogFlowLearnMoreURL`, `kGmailOtpFillingLearnMoreURL`, `kUnsafeSiteWarningHelpCenterURL` and `kProcessIsolationLearnMoreUrl` are now `https://jatter.ai/help`, like M147's. `kWalletPrivatePassHelpCenterURL` stays: it is Google Wallet's own help, as the Google account URLs stay on Google; so does `kOnDeviceAiLearnMoreUrl`, which M147 kept. Android and iOS keep their own copies of the opt-out URL (`UniversalOptOutSettings.java`, `universal_optout/model/constants.h`), as M147 left every help link there on Google;
  - the Safari-import PNGs on iOS, which are Jatter art at M147's size (131×114 pt; 159's are 123×114 pt).

**Product review of strings**
- **Pre-existing in M147, copied into 20 new messages:** "…in settings. may personalize Search…" (a broken deletion). Decide once, e.g. drop the sentence everywhere.
- **"sent to Jatter" where the data goes to Google:** AI page sublabels and Skills, following M147's tab organizer precedent. Elsewhere the name was dropped instead.
- **One name for Google's wallet:** autofill says "Wallet" (M147's autofill style), and settings says "Jatter Wallet" (M147's settings style). Settings also names "Jatter Translate", "Jatter Password Manager" and "Jatter Maps".
- **Left as upstream:** the Google Search on Edge promotions (`IDS_SEARCH_PROMOTION_IPH_*`), and `IDS_AUTOFILL_GMAIL_OTP_REQUIRED_STEP_2`, which names a real Google setting.
- **Pre-existing (M147):** rebranded messages never match their `.xtb` translations, so non-English users see English for them (Phase 1 notes).

## 8. Next milestone: the same recipe

Merge the next upstream tag the same way. Create a synthetic commit whose content is the new tag and whose parents are the upstream tag `main` currently sits on and the new tag. Then merge it. The base is then exactly the build Jatter is on, and the branding script handles the strings again.

## Appendix: reproducing the numbers

```sh
git fetch --no-tags https://chromium.googlesource.com/chromium/src \
    +refs/tags/159.0.8154.58:refs/tags/159.0.8154.58
# Default base (147 branch point): 2,083 conflicted paths
git merge-tree --write-tree --name-only --messages main 159.0.8154.58
# Base = 147.0.7727.15: 540 conflicted paths
git merge-tree --write-tree --name-only --messages --merge-base=6b5a1b80ccc1e main 159.0.8154.58
# Jatter's changes on top of upstream
git diff --stat 6b5a1b80ccc1e main
```

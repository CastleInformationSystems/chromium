#!/usr/bin/env python3
"""Rebrands upstream Chromium string resources (.grd, .grdp, .xtb) for Jatter.

Jatter's string changes come in two kinds:

* Rules. Each managed file belongs to a family with a fixed list of
  replacements (Chromium -> Jatter, ...). For translations (.xtb) the rules
  alone reproduce Jatter's files exactly.
* Curation. Sources (.grd, .grdp) also carry hand edits per message, e.g.
  "Google Password Manager" -> "Password Manager" or a rewritten sentence, plus
  Jatter-only messages and lines. No rule reproduces those.

`merge` combines Jatter's files with a new upstream:

1. Apply the rules to the merge base and to the new upstream.
2. Learn the curation: pair each message of the rebranded base with Jatter's
   message of the same name; every pair that differs is a curated message.
3. Apply the curation to both upstream sides, matching whole message blocks.
   A curated message that upstream left alone (or moved to another managed
   file) then needs no merging; one that upstream deleted just goes away.
4. Three-way merge Jatter's file onto the two sides with `git merge-file`.

What is left in conflict is real: upstream changed a message Jatter curated
(the conflict shows old upstream, Jatter, and new upstream), or upstream
changed lines next to a Jatter-only edit.

Commands (run from anywhere in the checkout; paths are relative to src/):

  merge [PATH...]   Merge managed files (default: all of them) and write the
                    results into the checkout. Revisions default to a merge in
                    progress: --ours HEAD, --theirs MERGE_HEAD, --base their
                    merge base. --stage runs `git add` on clean results;
                    --dry-run DIR writes results under DIR instead.
  report [PATH...]  List messages that still mention Chromium (or, in files
                    Jatter scrubbed, Chrome or Google) and differ from
                    --known REV (default HEAD): new upstream text to curate.
  check             Acceptance test: rules(--base) must equal --ours for every
                    managed translation file. Prints how many curated lines
                    each source file carries.
  rebrand PATH...   Apply the rules to files in place.
  list              Print the managed files at --rev.
  rekey [GRD...]    Give rebranded messages the translations of the upstream
                    messages they came from. Grit keys translations by the
                    English text, so "Jatter is up to date" doesn't find the
                    translations of "Chromium is up to date". Where Jatter's
                    English is the rules applied to upstream's, this applies
                    the same rules to each upstream translation and writes it
                    under the new key, in a generated block at the end of the
                    .xtb file. Messages curated by hand stay English, and so
                    does a translation that lacks a word the English replaced
                    (the brand in the language's own script) or names Google
                    where Jatter's English doesn't; in files Jatter started
                    managing in M159 such a translation is kept as upstream
                    wrote it instead. In files that keep "Chrome" in a
                    translated name (TRANSLATED_NAMES), a translation must
                    also replace as many words as the English did. A
                    disclosure curated to say "Google" where upstream says
                    "Chrome" gets its translations the same way
                    (CHROME_TO_GOOGLE). Where the rules replace "Chrome",
                    a translation must name Google's store ("Chrome Web
                    Store") as often as the English. Run it after `merge`
                    and after editing messages; it rewrites the block each
                    time.

See docs/jatter/chromium-159-merge-plan.md (Phase 1 and Phase 2).
"""

import argparse
import collections
import difflib
import fnmatch
import functools
import os
import re
import subprocess
import sys
import tempfile

# The upstream build Jatter M147 sits on: 147.0.7727.15.
M147_UPSTREAM = '6b5a1b80ccc1e8a4967901d8e58fc2e162cdf050'
# The upstream tag Jatter sits on now. Update it with each upstream merge.
UPSTREAM = '159.0.8154.58'

# Replacement steps: (literal string or compiled regex, replacement).
CHROMIUM = [('Chromium', 'Jatter')]
# Substring match, as in M147's Android translations: it also turns "ChromeOS"
# into "JatterOS", and it works inside words of scripts written without spaces.
CHROME_ANY = [('Chrome', 'Jatter')]
# "Chrome" stays in the name of Google's store, which Jatter installs
# extensions from: "Chrome Web Store", also written "Chrome Webstore" or
# "Chrome web store", and in translations "Chrome Web\u00a0Store" (D8, decided
# 2026-12-10). Every rule that replaces the word "Chrome" keeps it.
KEPT_STORE = r'(?!\s+[Ww]eb\s?[Ss]tore\b)'
STORE_RE = re.compile(r'\bChrome\s+[Ww]eb\s?[Ss]tore\b')
# Whole words only: keeps ChromeOS, Chromebook, ChromeLabs and ChromeVox.
# "Google Chrome" may be split across lines, or joined by a no-break space as
# in French translations; matching it as two words would leave "Google Jatter".
CHROME_WORD = [(re.compile(r'Google\s+Chrome\b' + KEPT_STORE), 'Jatter'),
               (re.compile(r'\bChrome\b' + KEPT_STORE), 'Jatter')]
# As CHROME_WORD, but "Chrome" also stays in Google's product names that Jatter
# users meet: Chrome Enterprise (Connectors, Core), Chrome Remote Desktop and
# Chrome Browser Cloud Management (Chrome Enterprise Core's old name).
KEPT_CHROME_NAMES = (KEPT_STORE + r'(?! (?:Enterprise|Remote Desktop|'
                     r'Browser Cloud Management)\b)')
CHROME_WORD_KEEP_NAMES = [
    (re.compile(r'Google\s+Chrome\b' + KEPT_STORE), 'Jatter'),
    (re.compile(r'\bChrome\b' + KEPT_CHROME_NAMES), 'Jatter')
]
# As CHROME_WORD, for Gemini in Chrome's strings: "Chrome" stays in Google's
# names for it ("Gemini in Chrome", "Gemini Enterprise in Chrome", "Gemini on
# Chrome", "Chrome auto browse"), and "Chromium" stays (it names the open
# source project). Translators translate those names ("Gemini dans Chrome"), so
# the exceptions hold in English only: see TRANSLATED_NAMES.
CHROME_KEEP_GEMINI_RE = (r'(?<!Gemini in )(?<!Gemini on )'
                         r'(?<!Gemini Enterprise in )\bChrome\b'
                         r'(?! auto browse\b)' + KEPT_STORE)
CHROME_WORD_KEEP_GEMINI = [(re.compile(r'Google\s+Chrome\b' + KEPT_STORE),
                            'Jatter'),
                           (re.compile(CHROME_KEEP_GEMINI_RE), 'Jatter')]
# Not a source rule: `rekey` uses it for a disclosure curated to name Google
# where upstream says "Chrome" for processing on Google's servers ("Google
# processes page titles and URLs in the cloud", D8 section 2).
CHROME_TO_GOOGLE = [(re.compile(r'\bChrome\b'), 'Google')]
IOS_GOOGLE = [('Google Password Manager', 'Password Manager'),
              ('Google services', 'Services')]

XTB = 'translation'
SOURCE = 'source'

# Words `report` flags in new upstream text. Each source file gets the words
# its M147 version no longer contains (Jatter kept "Google Account" on iOS,
# for example, but removed every "Google" from generated_resources.grd). Since
# the M159 merge (decision D8), "Google" stays where it names a Google service
# ("Google Wallet") or says that data goes to Google, so a flagged "Google"
# needs that decision, not a blanket removal.
FLAG_CHROMIUM = re.compile(r'\bChromium\b')
FLAG_CHROME = re.compile(r'\bChromium\b|\bChrome\b' + KEPT_STORE)
FLAG_GOOGLE = re.compile(r'\b(?:Chromium|Google)\b')
FLAG_ALL = re.compile(r'\b(?:Chromium|Google)\b|\bChrome\b' + KEPT_STORE)
FLAG_CHROME_KEEP_NAMES = re.compile(r'\bChromium\b|\bChrome\b' +
                                    KEPT_CHROME_NAMES)
FLAG_CHROME_KEEP_GEMINI = re.compile(CHROME_KEEP_GEMINI_RE +
                                     r'|\bChromium\b(?! open source project\b)')
# M147 kept "Google Pay" and "Google Maps" in autofill but removed these;
# D8 restored some of them.
FLAG_AUTOFILL = re.compile(
    r'\bChromium\b|\bGoogle (?:Wallet|Account|account|products)\b')

# Rule sets for sources.
SCRUB_CHROME = CHROMIUM + CHROME_WORD
SCRUB_CHROME_KEEP_NAMES = CHROMIUM + CHROME_WORD_KEEP_NAMES
IOS_SOURCE = IOS_GOOGLE + CHROMIUM + CHROME_WORD

# (glob, kind, steps, flag). The first matching glob wins. The list mirrors
# what Jatter rebranded on M147; other string files (e.g. the translations of
# generated_resources.grd) are taken from upstream unchanged.
FAMILIES = [
    # Translations: the rules reproduce Jatter's files exactly.
    ('chrome/app/resources/chromium_strings_*.xtb', XTB, CHROMIUM, None),
    ('components/strings/components_chromium_strings_*.xtb', XTB, CHROMIUM,
     None),
    ('components/browser_ui/strings/android/translations/'
     'browser_ui_strings_*.xtb', XTB, CHROMIUM, None),
    ('chrome/browser/ui/android/strings/translations/'
     'android_chrome_strings_*.xtb', XTB, CHROMIUM + CHROME_ANY, None),
    ('ios/chrome/app/strings/resources/ios_chromium_strings_*.xtb', XTB,
     IOS_GOOGLE + CHROMIUM, None),
    ('ios/chrome/app/strings/resources/ios_strings_*.xtb', XTB,
     IOS_GOOGLE + CHROMIUM, None),
    # Sources with no Chrome left; Google only per D8.
    ('chrome/app/generated_resources.grd', SOURCE, SCRUB_CHROME, FLAG_ALL),
    ('chrome/app/settings_strings.grdp', SOURCE, SCRUB_CHROME, FLAG_ALL),
    ('chrome/browser/ui/android/strings/android_chrome_strings.grd', SOURCE,
     SCRUB_CHROME, FLAG_ALL),
    ('components/privacy_sandbox_chrome_strings.grdp', SOURCE, SCRUB_CHROME,
     FLAG_ALL),
    ('components/privacy_sandbox_strings.grd', SOURCE, SCRUB_CHROME, FLAG_ALL),
    # Sources with no Chrome left.
    ('components/browser_ui/strings/android/site_settings.grdp', SOURCE,
     SCRUB_CHROME, FLAG_CHROME),
    ('components/new_or_sad_tab_strings.grdp', SOURCE, SCRUB_CHROME,
     FLAG_CHROME),
    ('ios/chrome/app/strings/ios_chromium_strings.grd', SOURCE, IOS_SOURCE,
     FLAG_CHROME),
    ('ios/chrome/app/strings/ios_strings.grd', SOURCE, IOS_SOURCE,
     FLAG_CHROME),
    # Chrome kept on purpose (Chrome for Testing); Google only per D8.
    ('chrome/app/settings_chromium_strings.grdp', SOURCE, CHROMIUM,
     FLAG_GOOGLE),
    # M147 left "Chrome" here; the M159 merge replaced it ("Save to Jatter").
    ('components/password_manager_strings.grdp', SOURCE, SCRUB_CHROME,
     FLAG_GOOGLE),
    # Sources where Jatter replaced Chromium and curated the rest by hand.
    ('chrome/app/chromium_strings.grd', SOURCE, CHROMIUM, FLAG_CHROMIUM),
    # M147 also wrote "Web Store" here for "Chrome Web Store"; the store's
    # full name is back since 2026-12-10 (KEPT_STORE).
    ('chrome/app/extensions_strings.grdp', SOURCE, CHROMIUM, FLAG_CHROMIUM),
    ('chrome/app/shared_settings_strings.grdp', SOURCE, CHROMIUM,
     FLAG_CHROMIUM),
    # M147 left "Chrome" here; the M159 merge replaced it.
    ('components/autofill_strings.grdp', SOURCE, SCRUB_CHROME, FLAG_AUTOFILL),
    ('components/components_chromium_strings.grd', SOURCE, CHROMIUM,
     FLAG_CHROMIUM),
    ('components/components_strings.grd', SOURCE, CHROMIUM, FLAG_CHROMIUM),
    ('components/site_settings_strings.grdp', SOURCE, CHROMIUM, FLAG_CHROMIUM),
    # New in M159: the extension-install messages moved here from
    # chrome/app/chromium_strings.grd.
    ('extensions/strings/extensions_chromium_strings.grdp', SOURCE, CHROMIUM,
     FLAG_CHROMIUM),
]

# Files Jatter started managing in the M159 merge (D8 section 5). M147 showed
# them as upstream wrote them, translations included, so `rekey` keeps
# upstream's translation where it can't rebrand one (see rekey_xtb): the
# message stays in the user's language, with the old brand there.
MANAGED_SINCE_M159 = [
    # "Chromium" only: they said "Relaunch Chromium", "not trusted by
    # Chromium", "Open in Chromium". Every "Chromium" in their messages names
    # the browser. Two descriptions in ssl_errors_strings.grdp keep "Chromium
    # Certificate Transparency Policy", a real policy name, as curation. Their
    # literal "Chrome" is still upstream's: see D8 section 5 of
    # docs/jatter/m159-strings-review.md.
    ('chrome/app/password_manager_ui_strings.grdp', SOURCE, CHROMIUM,
     FLAG_CHROMIUM),
    ('components/search_engine_choice_strings.grdp', SOURCE, CHROMIUM,
     FLAG_CHROMIUM),
    ('components/ssl_errors_strings.grdp', SOURCE, CHROMIUM, FLAG_CHROMIUM),
    ('ios/chrome/open_extension/strings/'
     'ios_open_extension_chromium_strings.grd', SOURCE, CHROMIUM,
     FLAG_CHROMIUM),
    ('ios/chrome/share_extension/strings/'
     'ios_share_extension_chromium_strings.grd', SOURCE, CHROMIUM,
     FLAG_CHROMIUM),
    # Literal "Chrome" too (D8 section 5, 2026-12-10), file by file. Upstream
    # writes "Chrome" for the browser in these even in Chromium builds
    # ("Chrome strongly recommends going back to safety"); they get the rules
    # of generated_resources.grd. Real names stay as curation.
    # The warning pages. Kept: "Chrome help center" in
    # IDS_CONNECTION_HELP_MITM_SOFTWARE_DETAILS, a link to Google's Chrome Help.
    ('components/reset_password_strings.grdp', SOURCE, SCRUB_CHROME,
     FLAG_CHROME),
    ('components/security_interstitials_strings.grdp', SOURCE, SCRUB_CHROME,
     FLAG_CHROME),
    # Page info: reader mode, permissions, password warnings.
    ('components/page_info_strings.grdp', SOURCE, SCRUB_CHROME, FLAG_CHROME),
    # chrome://management. Google's product names stay: Chrome Enterprise
    # Connectors, Chrome Enterprise Core, Chrome Remote Desktop.
    ('components/management_strings.grdp', SOURCE, SCRUB_CHROME_KEEP_NAMES,
     FLAG_CHROME_KEEP_NAMES),
    # iOS home screen widgets ("Jatter Dino Game", "Search in Jatter…").
    ('ios/chrome/widget_kit_extension/strings/'
     'ios_widget_kit_extension_strings.grd', SOURCE, SCRUB_CHROME, FLAG_CHROME),
    # iOS password AutoFill extension: the iOS app's rules, so "Google
    # Password Manager" is "Password Manager" as in the app (D8 4.1).
    ('ios/chrome/credential_provider_extension/strings/'
     'ios_credential_provider_extension_strings.grd', SOURCE, IOS_SOURCE,
     FLAG_CHROME),
    # The omnibox: action buttons ("Update Jatter", "Set Jatter as default
    # browser") and screen reader text ("…in Jatter settings"). Kept as
    # curation: the "See Chrome tips" action's four messages, because it opens
    # https://www.google.com/chrome/tips/.
    ('components/omnibox_pedal_ui_strings.grdp', SOURCE, SCRUB_CHROME,
     FLAG_CHROME),
    ('components/omnibox_strings.grdp', SOURCE, SCRUB_CHROME, FLAG_CHROME),
    # Android's shared browser strings: cookie blocking, default browser setup
    # ("Tap Browser app > Jatter"), recent tabs shared with Android, new tab
    # page tips and colors. Its part site_settings.grdp is managed above, and
    # its translations (browser_ui_strings_*.xtb) are an XTB family.
    ('components/browser_ui/strings/android/browser_ui_strings.grd', SOURCE,
     SCRUB_CHROME, FLAG_CHROME),
    # Payments: saving cards and IBANs ("It's saved to Jatter on this device
    # instead"), Touch ID and device unlock prompts ("Jatter is trying to
    # verify it's you"), Pix and eWallets ("Pay with Pix directly in Jatter"),
    # the Payment Request sheet ("Cards and addresses are from Jatter").
    # Google Pay, Google Wallet and Google Account stay, per D8 section 3.
    ('components/autofill_payments_strings.grdp', SOURCE, SCRUB_CHROME,
     FLAG_CHROME),
    ('components/facilitated_payments_strings.grdp', SOURCE, SCRUB_CHROME,
     FLAG_CHROME),
    ('components/payments_strings.grdp', SOURCE, SCRUB_CHROME, FLAG_CHROME),
    # Gemini in Chrome, which Jatter turns off (decision D6): its panel,
    # settings and promos. The browser is Jatter ("Relaunch Jatter", "Use this
    # shortcut outside of Jatter", "open it anytime from the Jatter menu");
    # Google's names for Gemini stay (CHROME_WORD_KEEP_GEMINI). The sample
    # text in a settings preview reads "Jatter is made possible by the
    # Chromium open source project…": Chromium names the project there.
    ('chrome/app/glic_strings.grdp', SOURCE, CHROME_WORD_KEEP_GEMINI,
     FLAG_CHROME_KEEP_GEMINI),
    # Gemini acting on pages for the user, off with Gemini in Chrome: its
    # notifications ("Go to Jatter", "Gemini completed your task, you can view
    # it in Jatter"). "Gemini in Chrome" stays.
    ('chrome/app/actor_strings.grdp', SOURCE, CHROME_WORD_KEEP_GEMINI,
     FLAG_CHROME_KEEP_GEMINI),
    # Skills, saved prompts for Gemini in Chrome, also off (D6): "Sign in to
    # Jatter", "Update your Jatter Settings", "The Jatter skills gallery…".
    # "Gemini in Chrome" stays.
    ('chrome/app/skills_strings.grdp', SOURCE, CHROME_WORD_KEEP_GEMINI,
     FLAG_CHROME_KEEP_GEMINI),
    # Shared tab groups: "Sign in to Jatter to share and join tab groups",
    # "Jatter is out of date", "Update Jatter", and "Allow Jatter sign-in" as
    # Jatter's settings name it.
    ('components/collaboration_strings.grdp', SOURCE, SCRUB_CHROME,
     FLAG_CHROME),
    # chrome://policy: "This instance of Jatter is running with command line
    # flags…", "…set at the Jatter profile level". Google's names stay:
    # Chrome Browser Cloud Management, the Chrome Webstore, and the "Try
    # Chrome Enterprise Core" banner (see D8 section 5).
    ('components/policy_strings.grdp', SOURCE, SCRUB_CHROME_KEEP_NAMES,
     FLAG_CHROME_KEEP_NAMES),
    # Send tab to self: "Sent to Jatter on your iPhone". CHROME_WORD alone:
    # its one "Chromium" is a placeholder example ("Chromium - The Chromium
    # Projects" on www.chromium.org).
    ('components/send_tab_to_self_strings.grdp', SOURCE, CHROME_WORD,
     FLAG_CHROME),
    # Android's permission messages: "Jatter needs location access to scan for
    # devices", "Jatter is unable to turn on Bluetooth adapter".
    ('components/permissions/android/permissions_android_strings.grd', SOURCE,
     SCRUB_CHROME, FLAG_CHROME),
    # Sharing tabs with Google Search AI Mode (contextual tasks, off in Jatter):
    # "Jatter will share relevant tabs in this window…", "…to Google" stays.
    ('components/smart_tab_sharing.grdp', SOURCE, SCRUB_CHROME, FLAG_CHROME),
    # Suggestions for Gemini in Chrome (off in Jatter, D6): "…Jatter will adapt
    # to make sure you only see what's relevant to you". Curated: the two
    # disclosures say "Google processes page titles and URLs in the cloud",
    # since Google's servers do (D8 section 2).
    ('components/contextual_cueing_strings.grdp', SOURCE, SCRUB_CHROME,
     FLAG_CHROME),
    # Android's tab switcher: "1 link from Jatter", "Get Jatter suggestions in
    # other apps", "Jatter automatically closes inactive tabs…".
    ('chrome/android/features/tab_ui/java/strings/'
     'android_chrome_tab_ui_strings.grd', SOURCE, SCRUB_CHROME, FLAG_CHROME),
    # iOS What's New tips, with the iOS app's rules: "Move Jatter to the Dock",
    # "Press and hold the Jatter icon…". Google Lens stays.
    ('ios/chrome/browser/whats_new/ui/strings/tips_strings.grdp', SOURCE,
     IOS_SOURCE, FLAG_CHROME),
    # Desktop, one or two messages each: casting ("To cast, give Jatter access
    # in: System Settings > Local Network > Jatter"), profiles ("Items you save
    # to Jatter won't be available on other devices"), chrome://support-tool
    # ("Jatter System Information"; curated: "ChromeOS Chrome User Logs", a
    # ChromeOS-only collector, stays), "Open in Jatter browser".
    ('chrome/app/access_code_cast_strings.grdp', SOURCE, SCRUB_CHROME,
     FLAG_CHROME),
    ('chrome/app/app_management_strings.grdp', SOURCE, SCRUB_CHROME,
     FLAG_CHROME),
    ('chrome/app/media_router_strings.grdp', SOURCE, SCRUB_CHROME, FLAG_CHROME),
    ('chrome/app/profiles_strings.grdp', SOURCE, SCRUB_CHROME, FLAG_CHROME),
    ('chrome/app/support_tool_strings.grdp', SOURCE, SCRUB_CHROME, FLAG_CHROME),
    # Components, one to four messages each: "Track prices with Jatter",
    # "Jatter thinks you don't want notifications from this site", "Jatter
    # logs how you use the feature" (the next bullet already says the data is
    # sent to Google), "Google Search in Jatter" (a pin-menu label beside
    # "Google Search side panel", not a product name). "ChromeOS" and the
    # "Chromebook" example stay.
    ('components/commerce_strings.grdp', SOURCE, SCRUB_CHROME, FLAG_CHROME),
    ('components/contextual_tasks_strings.grdp', SOURCE, SCRUB_CHROME,
     FLAG_CHROME),
    ('components/enterprise_strings.grdp', SOURCE, SCRUB_CHROME, FLAG_CHROME),
    ('components/error_page_strings.grdp', SOURCE, SCRUB_CHROME, FLAG_CHROME),
    ('components/heavy_ad_intervention_strings.grdp', SOURCE, SCRUB_CHROME,
     FLAG_CHROME),
    ('components/history_strings.grdp', SOURCE, SCRUB_CHROME, FLAG_CHROME),
    ('components/permissions_strings.grdp', SOURCE, SCRUB_CHROME, FLAG_CHROME),
    ('components/personal_context_strings.grdp', SOURCE, SCRUB_CHROME,
     FLAG_CHROME),
    # Extensions, Android and iOS, one message each but extensions':
    # "Try restarting Jatter…" (the store's title "Chrome Web Store" stays),
    # "Shortcuts open in Jatter", "Customize and
    # control Jatter", "On your iPhone or iPad, open Jatter.". Not managed:
    # ui/accessibility/extensions (Google's own extensions, published on its
    # store, not part of the browser) and chrome/credential_provider (Google's
    # sign-in for Windows, which needs Chrome installed).
    ('extensions/strings/extensions_strings.grd', SOURCE, SCRUB_CHROME,
     FLAG_CHROME),
    ('components/webapps/browser/android/android_webapps_strings.grd', SOURCE,
     SCRUB_CHROME, FLAG_CHROME),
    ('ui/android/java/strings/android_ui_strings.grd', SOURCE, SCRUB_CHROME,
     FLAG_CHROME),
    ('ios/chrome/browser/whats_new/ui/strings/m143_strings.grdp', SOURCE,
     IOS_SOURCE, FLAG_CHROME),
]
FAMILIES += MANAGED_SINCE_M159
KEEP_UPSTREAM_TRANSLATION = frozenset(
    glob for glob, _, _, _ in MANAGED_SINCE_M159)
# Files whose rules keep "Chrome" in names that translators translate ("Gemini
# in Chrome" is "Gemini dans Chrome" in French), so a rule's exceptions don't
# hold in the translations. `rekey` rebrands a translation of theirs only if
# that replaces as many words as the English did and leaves as many "Chrom" as
# the English has; otherwise it keeps upstream's translation unchanged.
TRANSLATED_NAMES = frozenset({
    'chrome/app/actor_strings.grdp', 'chrome/app/glic_strings.grdp',
    'chrome/app/skills_strings.grdp'
})

Family = collections.namedtuple('Family', 'kind steps flag')


def family_for(path):
  for glob, kind, steps, flag in FAMILIES:
    if fnmatch.fnmatchcase(path, glob):
      return Family(kind, steps, flag)
  return None


# Translation families whose rules replace "Chrome" inside words (CHROME_ANY),
# with the .grd they translate. Translators translate the store's name ("Chrome
# 웹 스토어", "Интернет-магазин Chrome"), so no rule can find it there; instead
# the translations of messages whose English names the store (STORE_RE) are
# left as upstream wrote them.
STORE_TRANSLATIONS = {
    'chrome/browser/ui/android/strings/translations/'
    'android_chrome_strings_*.xtb':
    'chrome/browser/ui/android/strings/android_chrome_strings.grd',
}


@functools.lru_cache(maxsize=None)
def store_message_ids(grd):
  """Grit's ids of the messages in grd's group whose English names the
  store."""
  blocks = [
      b.block for path in grd_group(grd)
      for found in message_blocks(read_file(path)).values() for b in found
      if STORE_RE.search(re.sub(r'^<message\b[^>]*>', '', b.block))
  ]
  return frozenset(i[0] for i in message_ids(blocks) if i)


def rebrand_text(path, text):
  family = family_for(path)
  if not family:
    raise SystemExit(f'error: {path} is not a managed string file')
  keep = next((store_message_ids(grd)
               for glob, grd in STORE_TRANSLATIONS.items()
               if fnmatch.fnmatchcase(path, glob)), None)
  if not keep:
    return apply_steps(family.steps, text)
  kept = re.compile(r'<translation id="(?:%s)">.*?</translation>' %
                    '|'.join(sorted(keep)), re.S)
  out, last = [], 0
  for m in kept.finditer(text):
    out += [apply_steps(family.steps, text[last:m.start()]), m.group(0)]
    last = m.end()
  return ''.join(out + [apply_steps(family.steps, text[last:])])


# --- git and files -----------------------------------------------------------


def find_top():
  here = os.path.dirname(os.path.abspath(__file__))
  return subprocess.run(['git', 'rev-parse', '--show-toplevel'],
                        capture_output=True,
                        text=True,
                        cwd=here,
                        check=True).stdout.strip()


TOP = find_top()


def git(*args):
  result = subprocess.run(['git', *args], cwd=TOP, capture_output=True)
  if result.returncode != 0:
    raise SystemExit(f'git {" ".join(args)} failed:\n'
                     f'{result.stderr.decode(errors="replace")}')
  return result.stdout.decode('utf-8')


def rev_parse(rev):
  return git('rev-parse', '--verify', f'{rev}^{{commit}}').strip()


def blob(rev, path):
  """Returns the text of path at rev, or None if it doesn't exist there."""
  result = subprocess.run(['git', 'show', f'{rev}:{path}'],
                          cwd=TOP,
                          capture_output=True)
  if result.returncode != 0:
    return None
  return result.stdout.decode('utf-8')


def read_file(path):
  with open(os.path.join(TOP, path), encoding='utf-8', newline='') as f:
    return f.read()


def write_file(root, path, text):
  full = os.path.join(root, path)
  os.makedirs(os.path.dirname(full), exist_ok=True)
  with open(full, 'w', encoding='utf-8', newline='') as f:
    f.write(text)


def managed_files(rev):
  return [f for f in git('ls-tree', '-r', '--name-only', rev).splitlines()
          if family_for(f)]


def merge_file(ours, base, theirs):
  """Returns (merged text, number of conflicts) using git merge-file."""
  with tempfile.TemporaryDirectory() as tmp:
    names = []
    for name, text in (('ours', ours), ('base', base), ('theirs', theirs)):
      p = os.path.join(tmp, name)
      with open(p, 'w', encoding='utf-8', newline='') as f:
        f.write(text)
      names.append(p)
    result = subprocess.run([
        'git', 'merge-file', '-p', '--zdiff3', '-L', 'Jatter', '-L',
        'upstream base, rebranded', '-L', 'upstream new, rebranded', *names
    ],
                            capture_output=True)
    if result.returncode < 0:
      raise SystemExit(f'git merge-file failed: {result.stderr.decode()}')
    return result.stdout.decode('utf-8'), result.returncode


# --- messages ----------------------------------------------------------------

# XML allows spaces around "=", and upstream writes `<message name ="…"` in
# some files.
MESSAGE_RE = re.compile(
    r'<message\s[^>]*?\bname\s*=\s*"([^"]+)"[^>]*>.*?</message>', re.S)


Block = collections.namedtuple('Block', 'name block column')


def normalize(block):
  """Blocks are compared ignoring whitespace: upstream re-indents files."""
  return ' '.join(block.split())


def column(m):
  return m.start() - (m.string.rfind('\n', 0, m.start()) + 1)


def reindent(block, delta):
  """Shifts every line after the first by delta columns."""
  if delta == 0:
    return block
  lines = block.split('\n')
  for i in range(1, len(lines)):
    line = lines[i]
    if delta > 0:
      lines[i] = ' ' * delta + line if line.strip() else line
    else:
      lines[i] = line[min(-delta, len(line) - len(line.lstrip(' '))):]
  return '\n'.join(lines)


def message_blocks(text):
  """Returns {name: [Block, ...]} in file order."""
  blocks = collections.defaultdict(list)
  for m in MESSAGE_RE.finditer(text):
    blocks[m.group(1)].append(Block(m.group(1), m.group(0), column(m)))
  return blocks


def learn_curation(base, ours):
  """Maps rebranded upstream blocks to Jatter's: {normalize(block): Block}.

  Messages are paired by name and position; names whose count differs between
  the two files are left to the line merge.
  """
  curation = {}
  ours_blocks = message_blocks(ours)
  for name, base_list in message_blocks(base).items():
    ours_list = ours_blocks.get(name)
    if not ours_list or len(ours_list) != len(base_list):
      continue
    for b, o in zip(base_list, ours_list):
      if normalize(b.block) != normalize(o.block):
        curation[normalize(b.block)] = o
  return curation


def apply_curation(text, lookup):
  """Replaces each message block for which lookup(normalized) is a Block.

  The curated block is re-indented to the column it replaces.
  """

  def replace(m):
    hit = lookup(normalize(m.group(0)))
    if hit is None:
      return m.group(0)
    return reindent(hit.block, column(m) - hit.column)

  return MESSAGE_RE.sub(replace, text)


# --- merge -------------------------------------------------------------------


class Merger:

  def __init__(self, base, ours, theirs):
    self.base, self.ours, self.theirs = base, ours, theirs
    self.text = {}  # (side, path) -> rebranded text or None
    self.file_curation = {}  # path -> curation
    self.global_curation = {}
    self.theirs_blocks = collections.defaultdict(set)  # name -> blocks
    self.jatter_names = set()  # messages the rules or the curation change
    self._learn()

  def side(self, which, path):
    key = (which, path)
    if key not in self.text:
      rev = getattr(self, which)
      text = blob(rev, path)
      if text is not None and which != 'ours':
        text = rebrand_text(path, text)
      elif text is not None and family_for(path).kind == XTB:
        text = strip_rekey_block(text)  # `rekey` writes it again.
      self.text[key] = text
    return self.text[key]

  def _learn(self):
    sources_old = [f for f in managed_files(self.ours)
                   if family_for(f).kind == SOURCE]
    sources_new = [f for f in managed_files(self.theirs)
                   if family_for(f).kind == SOURCE]
    clashes = set()
    for path in sources_old:
      base, ours = self.side('base', path), self.side('ours', path)
      if base is None or ours is None:
        continue
      curation = learn_curation(base, ours)
      self.file_curation[path] = curation
      self.jatter_names.update(c.name for c in curation.values())
      raw = message_blocks(blob(self.base, path))
      for name, blocks in message_blocks(base).items():
        if [normalize(b.block) for b in blocks] != [
            normalize(b.block) for b in raw.get(name, [])]:
          self.jatter_names.add(name)
      for key, value in curation.items():
        seen = self.global_curation.get(key)
        if seen and normalize(seen.block) != normalize(value.block):
          clashes.add(key)
        self.global_curation[key] = value
    for key in clashes:
      del self.global_curation[key]
    for path in sources_new:
      for name, blocks in message_blocks(self.side('theirs', path)).items():
        self.theirs_blocks[name].update(normalize(b.block) for b in blocks)

  def jatter_messages_missing_upstream(self):
    """Jatter-changed messages whose name is in no managed upstream file.

    Returns {name: [unmanaged files that now define it]}; an empty list means
    upstream deleted the message. Google Chrome's own string files are
    ignored: Jatter builds don't use them.
    """
    names = sorted(n for n in self.jatter_names if n not in self.theirs_blocks)
    found = collections.defaultdict(set)
    for i in range(0, len(names), 200):
      args = []
      for name in names[i:i + 200]:
        args += ['-e', f'name[[:space:]]*=[[:space:]]*"{name}"']
      result = subprocess.run(
          ['git', 'grep', '-o', '-E', *args, self.theirs, '--', '*.grd',
           '*.grdp', ':!*google_chrome*'],
          cwd=TOP,
          capture_output=True,
          text=True)
      for line in result.stdout.splitlines():
        _, path, match = line.split(':', 2)
        found[match.split('"')[1]].add(path)
    return {name: sorted(found.get(name, [])) for name in names}

  def merge(self, path):
    """Returns (status, merged text or None, conflicts, curated names to redo)."""
    base, ours = self.side('base', path), self.side('ours', path)
    theirs = self.side('theirs', path)
    if theirs is None:
      return ('deleted upstream' if ours is not None else 'absent', None, 0,
              [])
    if ours is None and base is not None:
      return 'deleted by Jatter', None, 0, []
    curation = self.file_curation.get(path, {})

    def for_theirs(key):
      return curation.get(key) or self.global_curation.get(key)

    redo = []

    def for_base(key):
      hit = curation.get(key)
      if not hit:
        return None
      upstream = self.theirs_blocks.get(hit.name)
      if upstream is None or key in upstream:
        return hit  # Deleted upstream, or unchanged (possibly moved).
      redo.append(hit.name)
      return None  # Changed upstream: leave it to conflict.

    theirs = apply_curation(theirs, for_theirs)
    if ours is None:
      return 'new upstream', theirs, 0, []
    base = apply_curation(base if base is not None else '', for_base)
    merged, conflicts = merge_file(ours, base, theirs)
    return 'conflict' if conflicts else 'clean', merged, conflicts, redo


def cmd_merge(args):
  ours = rev_parse(args.ours)
  theirs = rev_parse(args.theirs)
  base = rev_parse(args.base) if args.base else git('merge-base', ours,
                                                    theirs).strip()
  print(f'base {base}\nours {ours}\ntheirs {theirs}')
  merger = Merger(base, ours, theirs)
  paths = args.paths or sorted(set(managed_files(ours)) |
                               set(managed_files(theirs)))
  counts = collections.Counter()
  total_conflicts = 0
  for path in paths:
    if not family_for(path):
      print(f'SKIP      {path}: not a managed string file')
      continue
    status, merged, conflicts, redo = merger.merge(path)
    counts[status] += 1
    if merged is not None:
      if args.dry_run:
        write_file(args.dry_run, path, merged)
      else:
        write_file(TOP, path, merged)
        if args.stage and not conflicts:
          git('add', '--', path)
    total_conflicts += conflicts
    if status == 'clean' and not args.verbose:
      continue
    line = f'{status.upper():9} {path}'
    if conflicts:
      line += f': {conflicts} conflict(s)'
    if redo:
      line += f'; upstream changed {len(redo)} curated message(s)'
    print(line)
    for name in redo:
      print(f'            re-curate {name}')
  missing = merger.jatter_messages_missing_upstream()
  by_file = collections.defaultdict(list)
  for name, where in missing.items():
    for path in where:
      by_file[path].append(name)
  for path, names in sorted(by_file.items()):
    print(f'MOVED     {len(names)} Jatter-branded message(s) now live in '
          f'{path}, which is not managed: add it to FAMILIES or port them by '
          f'hand: {", ".join(sorted(names))}')
  deleted = sum(1 for where in missing.values() if not where)
  print(f'{dict(counts)}; {total_conflicts} conflict(s); {deleted} '
        'Jatter-branded message(s) deleted upstream.')
  print('Once the sources are resolved, run `rekey` for their translations.')
  return 1 if total_conflicts else 0


# --- other commands ----------------------------------------------------------


def cmd_rebrand(args):
  for path in args.paths:
    text = read_file(path)
    new = rebrand_text(path, text)
    if new != text:
      write_file(TOP, path, new)
      print(f'rebranded {path}')


def cmd_check(args):
  failures = 0
  curated = []
  files = managed_files(args.base)
  for path in files:
    base = blob(args.base, path)
    ours = blob(args.ours, path)
    if ours is None:
      print(f'MISSING  {path}: in {args.base} but not in {args.ours}')
      failures += 1
      continue
    rebranded = rebrand_text(path, base)
    if family_for(path).kind == XTB:
      ours = strip_rekey_block(ours)
    if rebranded == ours:
      continue
    changed = sum(1 for line in difflib.unified_diff(
        rebranded.splitlines(), ours.splitlines(), lineterm='', n=0)
                  if line[:1] in '+-' and not line.startswith(('+++', '---')))
    if family_for(path).kind == XTB:
      print(f'FAIL     {path}: rules leave {changed} line(s) different')
      failures += 1
    else:
      curated.append((path, changed))
  xtbs = sum(1 for f in files if family_for(f).kind == XTB)
  print(f'{xtbs} translation files checked, {failures} failure(s).')
  print(f'{len(files) - xtbs} source files; lines of curation that `merge` '
        'carries over:')
  for path, changed in curated:
    print(f'  {changed:5d}  {path}')
  return 1 if failures else 0


def cmd_report(args):
  # Source families are literal paths, so they double as the default list.
  paths = args.paths or [glob for glob, kind, _, _ in FAMILIES
                         if kind == SOURCE]
  found = 0
  for path in paths:
    family = family_for(path)
    if not family:
      print(f'SKIP {path}: not a managed string file')
      continue
    if family.flag is None:
      continue
    if args.rev:
      text = blob(args.rev, path)
    else:
      full = os.path.join(args.root or TOP, path)
      text = None
      if os.path.exists(full):
        with open(full, encoding='utf-8', newline='') as f:
          text = f.read()
    if text is None:
      continue
    known = {normalize(b.block)
             for blocks in message_blocks(blob(args.known, path) or '').values()
             for b in blocks}
    for name, blocks in message_blocks(text).items():
      for block in (b.block for b in blocks):
        if normalize(block) in known:
          continue
        body = block[block.index('>') + 1:]
        words = sorted(set(family.flag.findall(body)))
        if words:
          found += 1
          snippet = ' '.join(re.sub(r'<[^>]+>', ' ', body).split())
          print(f'{path}: {name} [{", ".join(words)}]\n    {snippet[:200]}')
  print(f'{found} message(s) to curate.')
  return 0


def cmd_list(args):
  for path in managed_files(args.rev):
    print(path)


# --- rekey: translations for rebranded messages -------------------------------

# Grit keys a translation by a fingerprint of the message's English text, so a
# rebranded message ("Jatter is up to date") never matches upstream's
# translation of the original ("Chromium is up to date"), and non-English
# users see English. `rekey` copies upstream's translation, rebranded with the
# same rules as the English, under the fingerprint of Jatter's English.

REKEY_BEGIN = ('<!-- JATTER: translations of rebranded messages, generated by '
               'tools/jatter/rebrand_strings.py rekey. Do not edit. -->')
REKEY_END = '<!-- JATTER END -->'
REKEY_BLOCK_RE = re.compile(
    re.escape(REKEY_BEGIN) + r'.*?' + re.escape(REKEY_END) + r'\n', re.S)

# The rule sets a rebranded message may follow, tried in order. A message whose
# English matches none of them was curated by hand and keeps no translation.
REKEY_RULES = [
    CHROMIUM,
    CHROMIUM + CHROME_WORD,
    CHROMIUM + CHROME_ANY,
    IOS_GOOGLE + CHROMIUM,
    IOS_GOOGLE + CHROMIUM + CHROME_WORD,
    CHROMIUM + CHROME_WORD_KEEP_NAMES,
    CHROME_WORD_KEEP_GEMINI,
    CHROME_TO_GOOGLE,
]

# No \b after Jatter: inflected forms such as Estonian "Google Jatteris".
GOOGLE_JATTER_RE = re.compile(r'Google\s+Jatter')
PART_RE = re.compile(r'<part\s+file="([^"]+)"')
XTB_FILE_RE = re.compile(r'<file\s+path="([^"]+\.xtb)"\s+lang="([^"]+)"')
TRANSLATION_RE = re.compile(r'<translation id="(\d+)">(.*?)</translation>',
                            re.S)
TRANSLATION_ID_RE = re.compile(r'<translation id="(\d+)">')
IF_OR_MESSAGE_RE = re.compile(r'<if\s+expr="([^"]*)"\s*>|</if>|<message\s')
GOOGLE_CHROME_EXPR_RE = re.compile(r'(?<!not )\b_google_chrome\b')
ID_GRD = '''<?xml version="1.0" encoding="UTF-8"?>
<grit latest_public_release="0" current_release="1">
  <outputs></outputs>
  <release seq="1">
    <messages fallback_to_english="true">
%s
    </messages>
  </release>
</grit>
'''


def strip_rekey_block(text):
  return REKEY_BLOCK_RE.sub('', text, count=1)


def apply_steps(steps, text):
  for pattern, replacement in steps:
    if isinstance(pattern, str):
      text = text.replace(pattern, replacement)
    else:
      text = pattern.sub(replacement, text)
  return text


def steps_used(steps, text):
  """The steps of `steps` that change `text`."""
  return [(p, r) for p, r in steps
          if (p in text if isinstance(p, str) else p.search(text))]


def message_ids(blocks):
  """Grit's (id, presentable text) for each message block; None for messages
  that are never translated."""
  sys.path.insert(0, os.path.join(TOP, 'tools', 'grit'))
  import io
  from grit import grd_reader
  from grit.node import message as message_node

  renamed = [
      re.sub(r'\bname\s*=\s*"[^"]+"', f'name="M{i}"', block, count=1)
      for i, block in enumerate(blocks)
  ]
  res = grd_reader.Parse(io.StringIO(ID_GRD % '\n'.join(renamed)),
                         dir=TOP,
                         debug=False)
  out = [None] * len(blocks)
  for node in res.GetChildrenOfType(message_node.MessageNode):
    if (not node.IsTranslateable() or
        node.attrs.get('use_name_for_id') == 'true'):
      continue
    clique = node.GetCliques()[0]
    out[int(node.attrs['name'][1:])] = (
        clique.GetId(), clique.GetMessage().GetPresentableContent())
  return out


def grd_group(grd):
  """The .grd and the .grdp files it includes, recursively, in the checkout."""
  seen, todo = [], [grd]
  while todo:
    path = todo.pop(0)
    if path in seen or not os.path.exists(os.path.join(TOP, path)):
      continue
    seen.append(path)
    for part in PART_RE.findall(read_file(path)):
      todo.append(os.path.normpath(os.path.join(os.path.dirname(path), part)))
  return seen


def google_chrome_only(text):
  """Start offsets of the <message> tags of text that only Google Chrome
  builds: those inside an <if> whose condition needs _google_chrome."""
  starts, stack = set(), []
  for m in IF_OR_MESSAGE_RE.finditer(text):
    tag = m.group(0)
    if tag == '</if>':
      if stack:
        stack.pop()
    elif tag.startswith('<if'):
      stack.append(bool(GOOGLE_CHROME_EXPR_RE.search(m.group(1))))
    elif any(stack):
      starts.add(m.start())
  return starts


def rekey_pairs(upstream, group):
  """Returns ([(upstream id, Jatter id, steps, Jatter's English, keep
  upstream's translation, check counts)], number of curated messages) for the
  messages of group that Jatter changed.

  A message that exists once for Google Chrome ("Chrome cannot process…") and
  once for other builds ("Chromium cannot process…") becomes one Jatter
  message, and both upstream copies have translations for it. The pairs from
  copies that Jatter builds come first, so their translations win."""
  up_blocks, our_blocks, branded, keep, strict = [], [], [], [], []
  for path in group:
    ours, theirs = read_file(path), blob(upstream, path)
    if theirs is None or theirs == ours:
      continue
    theirs_by_name = message_blocks(theirs)
    only_google = google_chrome_only(theirs)
    starts = collections.defaultdict(list)
    for m in MESSAGE_RE.finditer(theirs):
      starts[m.group(1)].append(m.start())
    for name, ours_list in message_blocks(ours).items():
      theirs_list = theirs_by_name.get(name)
      if not theirs_list or len(theirs_list) != len(ours_list):
        continue
      for i, (u, o) in enumerate(zip(theirs_list, ours_list)):
        if normalize(u.block) != normalize(o.block):
          up_blocks.append(u.block)
          our_blocks.append(o.block)
          branded.append(starts[name][i] in only_google)
          keep.append(path in KEEP_UPSTREAM_TRANSLATION)
          strict.append(path in TRANSLATED_NAMES)
  if not up_blocks:
    return [], 0
  pairs, curated = [], 0
  for u, o, late, keep_upstream, counts in zip(message_ids(up_blocks),
                                               message_ids(our_blocks), branded,
                                               keep, strict):
    if not u or not o or u[0] == o[0]:
      continue
    for steps in REKEY_RULES:
      if apply_steps(steps, u[1]) == o[1]:
        pairs.append((late, (u[0], o[0], steps_used(steps, u[1]), o[1],
                             keep_upstream, counts)))
        break
    else:
      curated += 1
  pairs.sort(key=lambda p: p[0])  # Stable: keeps file order otherwise.
  return [p for _, p in pairs], curated


def rebrand_where_clean(steps, translation):
  """A translation the rules can't fully rebrand (a product name translated,
  such as "Google Password Manager") with only its brand replaced, where every
  "Chrome" and "Chromium" in it is a whole word; otherwise it is unchanged, so
  a sentence never mixes the old brand with the new."""
  brand = [(p, r) for p, r in steps if r == 'Jatter']
  if not brand or re.search(r'\bGoogl(?!e\b)\w*\s+Chrom', translation):
    return translation
  rebranded = GOOGLE_JATTER_RE.sub('Jatter', apply_steps(brand, translation))
  return translation if 'Chrom' in rebranded else rebranded


def same_store_names(steps, translation, english):
  """Whether a rebranded translation names the store as often as Jatter's
  English. Translators often translate its name ("Chrome 웹 스토어"), where rules
  that replace the word "Chrome" would replace it; KEPT_STORE only finds the
  English name. Rules that replace only "Chromium" leave it alone."""
  if apply_steps(steps, 'Chrome') == 'Chrome':
    return True
  return len(STORE_RE.findall(translation)) == len(STORE_RE.findall(english))


def rekey_xtb(text, upstream_text, pairs):
  """Returns (new text, entries written) for one translation file."""
  text = strip_rekey_block(text)
  have = set(TRANSLATION_ID_RE.findall(text))
  upstream = dict(TRANSLATION_RE.findall(upstream_text or ''))
  entries, fallback = {}, {}
  for up_id, our_id, steps, english, keep_upstream, counts in pairs:
    if our_id in have or our_id in entries or up_id not in upstream:
      continue
    if keep_upstream and our_id not in fallback:
      fallback[our_id] = (upstream[up_id] if counts else
                          rebrand_where_clean(steps, upstream[up_id]))
      if not same_store_names(steps, fallback[our_id], english):
        fallback[our_id] = upstream[up_id]
    translation = upstream[up_id]
    # Each word the English replaced must be in the translation, in Latin
    # script: some languages write the brand in their own script, or leave it
    # out, and then the translation would keep it. A translation that drops
    # "Google" from "Google Chrome" is skipped too: in inflected languages
    # ("Googlu Chrome") replacing "Chrome" alone would leave "Googlu Jatter".
    if len(steps_used(steps, translation)) != len(steps):
      continue
    # Translators often write "Google Chrome" where the English says
    # "Chrome"; Jatter's English rules make that "Jatter" too.
    translation = GOOGLE_JATTER_RE.sub('Jatter',
                                       apply_steps(steps, translation))
    # A translation that names Google where Jatter's English doesn't would
    # often say something Jatter's English doesn't: "Google disabled these
    # extensions to make Jatter safer" (Korean), "Google Password Manager",
    # "your Google software". It stays English.
    if 'Google' in translation and 'Google' not in english:
      continue
    if not same_store_names(steps, translation, english):
      continue
    # TRANSLATED_NAMES: the exceptions that keep "Chrome" are English.
    if counts and (translation.count('Jatter') - upstream[up_id].count('Jatter')
                   != english.count('Jatter') or
                   translation.count('Chrom') != english.count('Chrom')):
      continue
    entries[our_id] = translation
  # In files Jatter started managing in M159 (KEEP_UPSTREAM_TRANSLATION), a
  # translation that can't be rebranded is kept as upstream wrote it, or with
  # just its brand replaced (rebrand_where_clean): before, the language showed
  # upstream's text, so the message stays in the user's language.
  for our_id, translation in fallback.items():
    entries.setdefault(our_id, translation)
  if not entries:
    return text, 0
  block = '\n'.join([REKEY_BEGIN] + [
      f'<translation id="{i}">{t}</translation>'
      for i, t in sorted(entries.items())
  ] + [REKEY_END]) + '\n'
  end = text.rindex('</translationbundle>')
  return text[:end] + block + text[end:], len(entries)


def cmd_rekey(args):
  upstream = rev_parse(args.upstream)
  grds = args.grds or [
      f for f in git('ls-files', '--', '*.grd').splitlines()
      if os.path.exists(os.path.join(TOP, f)) and
      '<translations>' in read_file(f)
  ]
  total_files = total_entries = 0
  for grd in grds:
    group = grd_group(grd)
    if all(blob(upstream, p) == read_file(p) for p in group):
      continue
    pairs, curated = rekey_pairs(upstream, group)
    added = files = 0
    for rel, _ in XTB_FILE_RE.findall(read_file(grd)):
      xtb = os.path.normpath(os.path.join(os.path.dirname(grd), rel))
      if not os.path.exists(os.path.join(TOP, xtb)):
        continue
      text = read_file(xtb)
      new, n = rekey_xtb(text, blob(upstream, xtb), pairs)
      if new != text:
        write_file(args.dry_run or TOP, xtb, new)
        files += 1
      added += n
    total_files += files
    total_entries += added
    print(f'{grd}: {len(pairs)} rebranded message(s), {curated} curated by '
          f'hand (untranslated); {added} translation(s) in {files} file(s)')
  print(f'{total_entries} translation(s) written to {total_files} file(s).')
  return 0


def main():
  parser = argparse.ArgumentParser(
      description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
  sub = parser.add_subparsers(dest='command', required=True)

  p = sub.add_parser('merge', help='merge managed files onto a new upstream')
  p.add_argument('paths', nargs='*')
  p.add_argument('--base', help='merge base (default: git merge-base)')
  p.add_argument('--ours', default='HEAD', help='Jatter (default: HEAD)')
  p.add_argument('--theirs',
                 default='MERGE_HEAD',
                 help='new upstream (default: MERGE_HEAD)')
  p.add_argument('--stage', action='store_true', help='git add clean results')
  p.add_argument('--dry-run',
                 metavar='DIR',
                 help='write results under DIR instead of the checkout')
  p.add_argument('-v', '--verbose', action='store_true',
                 help='also list files that merged cleanly')
  p.set_defaults(func=cmd_merge)

  p = sub.add_parser('report', help='list new text that still needs branding')
  p.add_argument('paths', nargs='*')
  p.add_argument('--known',
                 default='HEAD',
                 help='rev whose messages count as reviewed (default: HEAD)')
  p.add_argument('--rev', help='read files from this rev, not the checkout')
  p.add_argument('--root', help='read files from this directory (merge '
                 '--dry-run output), not the checkout')
  p.set_defaults(func=cmd_report)

  p = sub.add_parser('check', help='acceptance test against a past merge')
  p.add_argument('--base',
                 default=UPSTREAM,
                 help=f'upstream rev Jatter is based on (default: {UPSTREAM})')
  p.add_argument('--ours', default='HEAD', help='Jatter rev (default: HEAD)')
  p.set_defaults(func=cmd_check)

  p = sub.add_parser('rebrand', help='apply the rules to files in place')
  p.add_argument('paths', nargs='+')
  p.set_defaults(func=cmd_rebrand)

  p = sub.add_parser('list', help='print the managed files')
  p.add_argument('--rev', default='HEAD')
  p.set_defaults(func=cmd_list)

  p = sub.add_parser('rekey',
                     help='translate rebranded messages from upstream\'s '
                     'translations')
  p.add_argument('grds', nargs='*',
                 help='.grd files (default: every .grd with translations)')
  p.add_argument('--upstream',
                 default=UPSTREAM,
                 help=f'upstream rev Jatter is on (default: {UPSTREAM})')
  p.add_argument('--dry-run',
                 metavar='DIR',
                 help='write results under DIR instead of the checkout')
  p.set_defaults(func=cmd_rekey)

  args = parser.parse_args()
  return args.func(args) or 0


if __name__ == '__main__':
  sys.exit(main())

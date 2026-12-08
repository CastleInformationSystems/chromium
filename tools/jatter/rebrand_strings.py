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

See docs/jatter/chromium-159-merge-plan.md (Phase 1 and Phase 2).
"""

import argparse
import collections
import difflib
import fnmatch
import os
import re
import subprocess
import sys
import tempfile

# The upstream build Jatter M147 sits on: 147.0.7727.15.
M147_UPSTREAM = '6b5a1b80ccc1e8a4967901d8e58fc2e162cdf050'

# Replacement steps: (literal string or compiled regex, replacement).
CHROMIUM = [('Chromium', 'Jatter')]
# Substring match, as in M147's Android translations: it also turns "ChromeOS"
# into "JatterOS", and it works inside words of scripts written without spaces.
CHROME_ANY = [('Chrome', 'Jatter')]
# Whole words only: keeps ChromeOS, Chromebook, ChromeLabs and ChromeVox.
CHROME_WORD = [('Google Chrome', 'Jatter'),
               (re.compile(r'\bChrome\b'), 'Jatter')]
IOS_GOOGLE = [('Google Password Manager', 'Password Manager'),
              ('Google services', 'Services')]
WEB_STORE = [('Chrome Web Store', 'Web Store')]

XTB = 'translation'
SOURCE = 'source'

# Words `report` flags in new upstream text. Each source file gets the words
# its M147 version no longer contains (Jatter kept "Google Account" on iOS,
# for example, but removed every "Google" from generated_resources.grd).
FLAG_CHROMIUM = re.compile(r'\bChromium\b')
FLAG_CHROME = re.compile(r'\b(?:Chromium|Chrome)\b')
FLAG_GOOGLE = re.compile(r'\b(?:Chromium|Google)\b')
FLAG_ALL = re.compile(r'\b(?:Chromium|Chrome|Google)\b')
# M147 kept "Google Pay" and "Google Maps" in autofill but removed these.
FLAG_AUTOFILL = re.compile(
    r'\bChromium\b|\bGoogle (?:Wallet|Account|account|products)\b')

# Rule sets for sources.
SCRUB_CHROME = CHROMIUM + CHROME_WORD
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
    # Sources with no Chrome and no Google left.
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
    # Sources with no Google left (Chrome kept on purpose).
    ('chrome/app/settings_chromium_strings.grdp', SOURCE, CHROMIUM,
     FLAG_GOOGLE),
    ('components/password_manager_strings.grdp', SOURCE, CHROMIUM,
     FLAG_GOOGLE),
    # Sources where Jatter replaced Chromium and curated the rest by hand.
    ('chrome/app/chromium_strings.grd', SOURCE, CHROMIUM, FLAG_CHROMIUM),
    ('chrome/app/extensions_strings.grdp', SOURCE, WEB_STORE + CHROMIUM,
     FLAG_CHROMIUM),
    ('chrome/app/shared_settings_strings.grdp', SOURCE, CHROMIUM,
     FLAG_CHROMIUM),
    ('components/autofill_strings.grdp', SOURCE, CHROMIUM, FLAG_AUTOFILL),
    ('components/components_chromium_strings.grd', SOURCE, CHROMIUM,
     FLAG_CHROMIUM),
    ('components/components_strings.grd', SOURCE, CHROMIUM, FLAG_CHROMIUM),
    ('components/site_settings_strings.grdp', SOURCE, CHROMIUM, FLAG_CHROMIUM),
    # New in M159: the extension-install messages moved here from
    # chrome/app/chromium_strings.grd.
    ('extensions/strings/extensions_chromium_strings.grdp', SOURCE, CHROMIUM,
     FLAG_CHROMIUM),
]

Family = collections.namedtuple('Family', 'kind steps flag')


def family_for(path):
  for glob, kind, steps, flag in FAMILIES:
    if fnmatch.fnmatchcase(path, glob):
      return Family(kind, steps, flag)
  return None


def rebrand_text(path, text):
  family = family_for(path)
  if not family:
    raise SystemExit(f'error: {path} is not a managed string file')
  for pattern, replacement in family.steps:
    if isinstance(pattern, str):
      text = text.replace(pattern, replacement)
    else:
      text = pattern.sub(replacement, text)
  return text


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

MESSAGE_RE = re.compile(
    r'<message\s[^>]*?\bname="([^"]+)"[^>]*>.*?</message>', re.S)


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
        args += ['-e', f'name="{name}"']
      result = subprocess.run(
          ['git', 'grep', '-o', '-F', *args, self.theirs, '--', '*.grd',
           '*.grdp', ':!*google_chrome*'],
          cwd=TOP,
          capture_output=True,
          text=True)
      for line in result.stdout.splitlines():
        _, path, match = line.split(':', 2)
        found[match[len('name="'):-1]].add(path)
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
                 default=M147_UPSTREAM,
                 help='upstream rev Jatter is based on (default: 147.0.7727.15)')
  p.add_argument('--ours', default='HEAD', help='Jatter rev (default: HEAD)')
  p.set_defaults(func=cmd_check)

  p = sub.add_parser('rebrand', help='apply the rules to files in place')
  p.add_argument('paths', nargs='+')
  p.set_defaults(func=cmd_rebrand)

  p = sub.add_parser('list', help='print the managed files')
  p.add_argument('--rev', default='HEAD')
  p.set_defaults(func=cmd_list)

  args = parser.parse_args()
  return args.func(args) or 0


if __name__ == '__main__':
  sys.exit(main())

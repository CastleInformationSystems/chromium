#!/usr/bin/env python3
# Copyright 2026 The Chromium Authors
# Use of this source code is governed by a BSD-style license that can be
# found in the LICENSE file.
"""Draws Jatter's app icon in iOS's Dock animations, in place of Chrome's.

The Dock promotion (ios/chrome/browser/docking_promo) and What's New's Dock
tip play Lottie animations of a home screen where the browser's icon is
dragged into the Dock. The icon is one precomposition of a 48x48 tile: a
rounded square and Chrome's logo in four coloured shapes. This script keeps
the tile's shape and motion, paints it in the colour of Jatter's iOS app
icon, and replaces the logo with that icon's owl (AppIcon.icon/Assets/owl.svg)
at the icon's own scale. Dark versions get the same icon, as Jatter's dark
app icon is the same picture.

Rerun it when upstream changes the animations; it is idempotent.

Usage: rebrand_dock_animations.py [--check]
  --check  exit 1 if a file is not what the script would write.
"""

import argparse
import json
import os
import re
import sys

TOP = os.path.normpath(os.path.join(os.path.dirname(__file__), '..', '..'))
ICON = 'ios/chrome/app/resources/ChromiumIcons.xcassets/AppIcon.icon'
ANIMATIONS = [
    'ios/chrome/browser/docking_promo/resources/docking_promo.json',
    'ios/chrome/browser/docking_promo/resources/docking_promo_darkmode.json',
    'ios/chrome/browser/whats_new/ui/data_source/resources/tips/'
    'DockingBling.json',
    'ios/chrome/browser/whats_new/ui/data_source/resources/tips/'
    'DockingBling_darkmode.json',
]
# Names of the precomposition and of the layers that show it, upstream's and
# this script's.
LOGO_NAMES = {'Chrome logo': 'Jatter logo',
              'Chrome logo dark': 'Jatter logo dark'}
TILE_SIZE = 48.0
SVG_SIZE = 256.0


def read(path):
  with open(os.path.join(TOP, path), encoding='utf-8') as f:
    return f.read()


def icon_style():
  """Returns the tile colour and the owl's scale from icon.json."""
  icon = json.loads(read(f'{ICON}/icon.json'))
  rgba = icon['fill']['solid'].removeprefix('srgb:').split(',')
  colour = [round(float(c), 4) for c in rgba]
  group = icon['groups'][0]
  layer = group['layers'][0]
  assert layer['image-name'] == 'owl.svg', layer
  for item in (group, layer):
    assert item['position']['translation-in-points'] == [0, 0], item
  return colour, group['position']['scale'] * layer['position']['scale']


def svg_paths():
  """Yields (fill colour, even-odd, [subpath]) for each path of owl.svg.

  A subpath is a list of segments ('M', p), ('L', p) and ('C', c1, c2, p).
  """
  svg = read(f'{ICON}/Assets/owl.svg')
  assert 'viewBox="0 0 256 256"' in svg
  for attrs in re.findall(r'<path\b([^>]*)>', svg):
    d = re.search(r'\bd="([^"]*)"', attrs).group(1)
    fill = re.search(r'\bfill="#([0-9a-fA-F]{6})"', attrs).group(1)
    colour = [round(int(fill[i:i + 2], 16) / 255, 4) for i in (0, 2, 4)] + [1]
    even_odd = 'fill-rule="evenodd"' in attrs
    tokens = re.findall(r'[A-Za-z]|-?\d*\.?\d+(?:[eE][-+]?\d+)?', d)
    subpaths, i, cmd = [], 0, None
    while i < len(tokens):
      if tokens[i].isalpha():
        cmd = tokens[i]
        i += 1
      elif cmd == 'M':
        # Coordinates after a moveto without a new command are linetos.
        cmd = 'L'
      count = {'M': 2, 'L': 2, 'C': 6, 'Z': 0}.get(cmd)
      if count is None:
        sys.exit(f'owl.svg: unsupported path command {cmd!r}')
      if cmd == 'Z':
        continue
      nums = [float(t) for t in tokens[i:i + count]]
      i += count
      points = [tuple(nums[k:k + 2]) for k in range(0, count, 2)]
      if cmd == 'M':
        subpaths.append([('M', *points)])
      else:
        subpaths[-1].append((cmd, *points))
    yield colour, even_odd, subpaths


def to_tile(point, scale):
  """Maps owl.svg coordinates onto the 48x48 tile, scaled about its centre."""
  factor = TILE_SIZE / SVG_SIZE * scale
  return [round(TILE_SIZE / 2 + (c - SVG_SIZE / 2) * factor, 3) for c in point]


def lottie_path(subpath, scale):
  """Returns a closed Lottie bezier path for one SVG subpath."""
  vertices, ins, outs = [], [], []
  for segment in subpath:
    cmd, *points = segment
    end = to_tile(points[-1], scale)
    if cmd == 'C':
      c1, c2 = to_tile(points[0], scale), to_tile(points[1], scale)
      last = vertices[-1]
      outs[-1] = [round(c1[0] - last[0], 3), round(c1[1] - last[1], 3)]
      ins.append([round(c2[0] - end[0], 3), round(c2[1] - end[1], 3)])
    else:
      ins.append([0, 0])
    vertices.append(end)
    outs.append([0, 0])
  # SVG closes a filled subpath implicitly; drop a final vertex that repeats
  # the first one, keeping its incoming tangent.
  if len(vertices) > 1 and all(
      abs(a - b) < 1e-3 for a, b in zip(vertices[0], vertices[-1])):
    ins[0] = ins.pop()
    vertices.pop()
    outs.pop()
  return {'i': ins, 'o': outs, 'v': vertices, 'c': True}


def static(value, ix):
  return {'a': 0, 'k': value, 'ix': ix}


def owl_layer(template, scale):
  """Returns a shape layer that draws owl.svg, painted in SVG order."""
  groups = []
  for n, (colour, even_odd, subpaths) in enumerate(svg_paths(), start=1):
    items = [{
        'ind': k, 'ty': 'sh', 'ix': k + 1,
        'ks': static(lottie_path(subpath, scale), 2),
        'nm': f'Path {k + 1}', 'mn': 'ADBE Vector Shape - Group', 'hd': False,
    } for k, subpath in enumerate(subpaths)]
    items.append({
        'ty': 'fl', 'c': static(colour, 4), 'o': static(100, 5),
        'r': 2 if even_odd else 1, 'bm': 0, 'nm': 'Fill 1',
        'mn': 'ADBE Vector Graphic - Fill', 'hd': False,
    })
    items.append({
        'ty': 'tr', 'p': static([0, 0], 2), 'a': static([0, 0], 1),
        's': static([100, 100], 3), 'r': static(0, 6), 'o': static(100, 7),
        'sk': static(0, 4), 'sa': static(0, 5), 'nm': 'Transform',
    })
    groups.append({
        'ty': 'gr', 'it': items, 'nm': f'owl-path{n}', 'np': len(items) - 1,
        'cix': 2, 'bm': 0, 'ix': n, 'mn': 'ADBE Vector Group', 'hd': False,
    })
  # Lottie draws a layer's first shape on top; SVG draws its last path on top.
  groups.reverse()
  for ix, group in enumerate(groups, start=1):
    group['ix'] = ix
  layer = {k: template[k] for k in ('ddd', 'ty', 'sr', 'ao', 'ip', 'op', 'st',
                                    'bm') if k in template}
  layer.update({
      'ind': 1, 'nm': 'jatter-owl',
      'ks': {'o': static(100, 11), 'r': static(0, 10),
             'p': {**static([0, 0, 0], 2), 'l': 2},
             'a': {**static([0, 0, 0], 1), 'l': 2},
             's': {**static([100, 100, 100], 6), 'l': 2}},
      'shapes': groups,
  })
  return layer


def rebrand(text, colour, scale):
  data = json.loads(text)
  comps = [a for a in data['assets'] if a.get('nm') in
           set(LOGO_NAMES) | set(LOGO_NAMES.values())]
  assert len(comps) == 1, [a.get('nm') for a in data['assets']]
  comp = comps[0]
  # The tile is the bottom layer: a rounded square over the whole 48x48 comp.
  tile = comp['layers'][-1]
  path = tile['shapes'][0]['it'][0]['ks']['k']
  xs = [v[0] for v in path['v']]
  ys = [v[1] for v in path['v']]
  assert (min(xs), max(xs), min(ys), max(ys)) == (0, 48, 0, 48), tile['nm']
  tile_fill = [it for it in tile['shapes'][0]['it'] if it['ty'] == 'fl'][0]
  tile_fill['c']['k'] = colour
  tile['nm'] = 'jatter-app'
  tile['ind'] = 2
  comp['layers'] = [owl_layer(tile, scale), tile]
  comp['nm'] = LOGO_NAMES.get(comp['nm'], comp['nm'])
  for layer in data['layers']:
    if layer.get('refId') == comp['id']:
      layer['nm'] = LOGO_NAMES.get(layer['nm'], layer['nm'])
  return json.dumps(data, separators=(',', ':'), ensure_ascii=False)


def main():
  parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
  parser.add_argument('--check', action='store_true')
  args = parser.parse_args()
  colour, scale = icon_style()
  stale = []
  for path in ANIMATIONS:
    old = read(path)
    new = rebrand(old, colour, scale)
    if new == old:
      continue
    if args.check:
      stale.append(path)
      continue
    with open(os.path.join(TOP, path), 'w', encoding='utf-8') as f:
      f.write(new)
    print(f'rewrote {path}')
  if stale:
    print('not rebranded:\n  ' + '\n  '.join(stale))
    return 1
  return 0


if __name__ == '__main__':
  sys.exit(main())

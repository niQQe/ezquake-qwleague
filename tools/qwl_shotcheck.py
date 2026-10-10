#!/usr/bin/env python3
"""The screens against their approved look (tools/qwl_dev.sh approve /
shotcheck): the visual half of the checks, as qwl_check.py is the code's.

  qwl_shotcheck.py approve <run a> <run b> <approved>   # a becomes the look
  qwl_shotcheck.py check <shots> <approved>              # 1 when one moved

Approving takes two passes of the screenshot run: what differs between them
is what moves on its own (embers, effects, live models, streamed covers), so
it's masked out of every later comparison (<name>.mask.png beside the shot).
A check then fails a screen on which more than FAIL of the pixels outside its
mask changed by more than NOISE, and writes <shots>/diff/<name>.png: the new
shot dimmed, what changed in magenta, for a look before approving again.

The approved shots live outside the repo (the game folder, QWL_APPROVED): tens
of megabytes of pictures that would bloat its history at every approval.
"""

import os
import shutil
import sys
from PIL import Image, ImageChops, ImageFilter

NOISE = 24          # a channel changed by more than this is a change (compression, dithering below it)
SPREAD = 9          # a moving part's mask grown by this (pixels, odd): it moves further than two frames show
FAIL = 0.0025       # a screen fails past this share of its unmasked pixels changed (live clock text is ~0.001)
SKIP = ('qwl_zz_end.png',)   # the run's last frame, not a screen


def shots(folder):
    return sorted(f for f in os.listdir(folder) if f.startswith('qwl_') and f.endswith('.png') and f not in SKIP and not f.endswith('.mask.png'))


def changed(a, b):
    """255 where any channel of a and b differs by more than NOISE, else 0."""
    r, g, bl = ImageChops.difference(a.convert('RGB'), b.convert('RGB')).split()
    return ImageChops.lighter(ImageChops.lighter(r, g), bl).point(lambda v: 255 if v > NOISE else 0)


def approve(run_a, run_b, approved):
    os.makedirs(approved, exist_ok=True)
    for name in shots(run_a):
        a = Image.open(os.path.join(run_a, name))
        other = os.path.join(run_b, name)
        if os.path.exists(other):
            mask = changed(a, Image.open(other)).filter(ImageFilter.MaxFilter(SPREAD))
        else:
            mask = Image.new('L', a.size, 0)
        shutil.copy2(os.path.join(run_a, name), os.path.join(approved, name))
        mask.save(os.path.join(approved, name[:-4] + '.mask.png'))
        print('approved %s (%.2f%% moves on its own)' % (name, 100.0 * mask.histogram()[255] / (a.size[0] * a.size[1])))
    return 0


def check(folder, approved):
    if not os.path.isdir(approved):
        print('shotcheck: nothing approved yet (%s): run tools/qwl_dev.sh approve' % approved)
        return 1
    out = os.path.join(folder, 'diff')
    os.makedirs(out, exist_ok=True)
    for old in os.listdir(out):   # a diff is this run's or none
        os.remove(os.path.join(out, old))
    fails = 0
    for name in shots(folder):
        ref = os.path.join(approved, name)
        if not os.path.exists(ref):
            print('new      %s (not approved yet)' % name)
            continue
        new, old = Image.open(os.path.join(folder, name)).convert('RGB'), Image.open(ref).convert('RGB')
        if new.size != old.size:
            print('FAIL     %s: %dx%d, approved at %dx%d' % ((name,) + new.size + old.size))
            fails += 1
            continue
        diff = changed(new, old)
        mask_path = ref[:-4] + '.mask.png'
        if os.path.exists(mask_path):
            diff = ImageChops.subtract(diff, Image.open(mask_path).convert('L'))
        share = diff.histogram()[255] / float(new.size[0] * new.size[1])
        if share > FAIL:
            fails += 1
            shown = Image.blend(new, Image.new('RGB', new.size), 0.6)
            shown.paste((255, 0, 255), mask=diff)
            shown.save(os.path.join(out, name))
            print('FAIL     %s: %.2f%% changed at %s -> %s' % (name, 100 * share, diff.getbbox(), os.path.join(out, name)))
        else:
            print('ok       %s' % name)
    print('shotcheck: %d screen%s changed' % (fails, '' if fails == 1 else 's'))
    return 1 if fails else 0


def main(argv):
    if len(argv) == 4 and argv[0] == 'approve':
        return approve(*argv[1:])
    if len(argv) == 3 and argv[0] == 'check':
        return check(*argv[1:])
    print(__doc__)
    return 2


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))

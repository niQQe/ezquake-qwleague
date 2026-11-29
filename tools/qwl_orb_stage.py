#!/usr/bin/env python3
"""The Orb intro's stage (pages/qwl_page_play_orb_stage.c): the arena it acts
out the orb on, drawn still from one eye, written to
assets/qwleague/gfx/qwl/orb-stage.png, and that eye and the arena's geometry
to src/qwleague/generated/qwl_orb_stage.h, so the client draws what moves on
it (the players, the orb, its light) through the same projection.

  python3 tools/qwl_orb_stage.py [--preview out.png]

The arena, in Quake-ish units (x right, y up, z away from the eye): a floor
with a tall wall across its back; on the right an upper level UP_H high
reaching to the wall, on the left a lower ledge LL_H high, the gap between
them open floor. A grid on every floor and on the wall's face, fading with
distance; the levels' front edges lit in the accent. The engine's 2D API has
no polygons to speak of (8 a frame), so the still part is baked here; the
picture's corners are cut round (DIALOG_RADIUS's share) to sit in a card.
"""

import argparse
import math
import os
import sys

from PIL import Image, ImageDraw

W, H = 760, 700        # the stage, in its own units (the client scales it to its rect)
SCALE = 2              # px a unit in the picture
SS = 2                 # supersampling on top
F = 820.0              # the lens: px a unit at depth 1
CAM = (150.0, 400.0, -250.0)
AIM = (215.0, 70.0, 200.0)
CORNER = 22            # units: the corners cut round

FLOOR = (20, 400, 20, 320)                       # x0, x1, z0, z1 at y 0
WALL = dict(x0=20, x1=400, z0=320, z1=334, h=230)
UP = dict(x0=215, x1=400, z0=165, z1=320, h=90)   # the upper level
LL = dict(x0=20, x1=125, z0=205, z1=320, h=60)    # the lower ledge
GRID = 20

BG = (8, 9, 11)
FLOOR_NEAR, FLOOR_FAR = (18, 21, 27), (9, 10, 13)
GRID_RGB = (120, 160, 210)
EDGE = (255, 140, 110, 140)   # a level's front edge, lit (the accent, softened)
LOOKS = {   # top, front, side
    'wall': ((43, 47, 55), (28, 31, 37), (21, 23, 27)),
    'll': ((39, 43, 51), (32, 35, 42), (24, 26, 31)),
    'up': ((43, 47, 56), (34, 37, 44), (25, 27, 32)),
}


def norm(v):
    l = math.sqrt(sum(c * c for c in v))
    return tuple(c / l for c in v)


FWD = norm(tuple(AIM[i] - CAM[i] for i in range(3)))
RIGHT = norm((FWD[2], 0.0, -FWD[0]))
UPV = (FWD[1] * RIGHT[2] - FWD[2] * RIGHT[1], FWD[2] * RIGHT[0] - FWD[0] * RIGHT[2], FWD[0] * RIGHT[1] - FWD[1] * RIGHT[0])
K = SCALE * SS


def proj(x, y, z):
    d = (x - CAM[0], y - CAM[1], z - CAM[2])
    zc = sum(d[i] * FWD[i] for i in range(3))
    sx = W / 2 + F * sum(d[i] * RIGHT[i] for i in range(3)) / zc
    sy = H / 2 - F * sum(d[i] * UPV[i] for i in range(3)) / zc
    return (sx * K, sy * K)


def line(d, a, b, rgba, width):
    d.line([proj(*a), proj(*b)], fill=rgba, width=max(1, int(round(width * K))))


def grid_top(d, x0, x1, z0, z1, y, alpha):
    for gx in range(math.ceil(x0 / GRID) * GRID, x1 + 1, GRID):
        line(d, (gx, y, z0), (gx, y, z1), GRID_RGB + (int(255 * alpha),), 1)
    for gz in range(math.ceil(z0 / GRID) * GRID, z1 + 1, GRID):
        a = alpha * (1.25 - gz / 400)
        line(d, (x0, y, gz), (x1, y, gz), GRID_RGB + (int(255 * max(0, a)),), 1)


def box(d, b, look, top_grid):
    top, front, side = look
    x0, x1, z0, z1, h = b['x0'], b['x1'], b['z0'], b['z1'], b['h']
    d.polygon([proj(x0, 0, z0), proj(x1, 0, z0), proj(x1, h, z0), proj(x0, h, z0)], fill=front)
    if CAM[0] < x0:
        d.polygon([proj(x0, 0, z0), proj(x0, 0, z1), proj(x0, h, z1), proj(x0, h, z0)], fill=side)
    if CAM[0] > x1:
        d.polygon([proj(x1, 0, z0), proj(x1, 0, z1), proj(x1, h, z1), proj(x1, h, z0)], fill=side)
    d.polygon([proj(x0, h, z0), proj(x1, h, z0), proj(x1, h, z1), proj(x0, h, z1)], fill=top)
    if top_grid:
        grid_top(d, x0, x1, z0, z1, h, 0.22)


def stage():
    im = Image.new('RGB', (W * K, H * K), BG)   # (RGB: ImageDraw's 'RGBA' blends only onto that)
    # the floor: a gradient, nearer lighter, cut to its outline
    grad = Image.new('RGB', im.size)
    gd = ImageDraw.Draw(grad)
    for y in range(im.size[1]):
        t = min(1.0, max(0.0, (y / im.size[1] - 0.2) / 0.8))
        gd.line([(0, y), (im.size[0], y)], fill=tuple(int(FLOOR_FAR[i] + (FLOOR_NEAR[i] - FLOOR_FAR[i]) * t) for i in range(3)))
    mask = Image.new('L', im.size, 0)
    x0, x1, z0, z1 = FLOOR
    ImageDraw.Draw(mask).polygon([proj(x0, 0, z0), proj(x1, 0, z0), proj(x1, 0, z1), proj(x0, 0, z1)], fill=255)
    im.paste(grad, (0, 0), mask)
    d = ImageDraw.Draw(im, 'RGBA')
    grid_top(d, x0, x1, z0, z1, 0, 0.2)
    # back to front: the wall (its face gridded), the ledge, the upper level
    box(d, WALL, LOOKS['wall'], False)
    for gx in range(math.ceil(WALL['x0'] / GRID) * GRID, WALL['x1'] + 1, GRID):
        line(d, (gx, 0, WALL['z0']), (gx, WALL['h'], WALL['z0']), GRID_RGB + (36,), 1)
    for gy in range(GRID, WALL['h'] + 1, GRID):
        line(d, (WALL['x0'], gy, WALL['z0']), (WALL['x1'], gy, WALL['z0']), GRID_RGB + (36,), 1)
    for name, b in (('ll', LL), ('up', UP)):
        box(d, b, LOOKS[name], True)
        line(d, (b['x0'], b['h'], b['z0']), (b['x1'], b['h'], b['z0']), EDGE, 2)
    im = im.resize((W * SCALE, H * SCALE), Image.LANCZOS)
    # the corners cut round
    m = Image.new('L', (W * SCALE * 4, H * SCALE * 4), 0)
    ImageDraw.Draw(m).rounded_rectangle((0, 0, m.size[0] - 1, m.size[1] - 1), CORNER * SCALE * 4, fill=255)
    im = im.convert('RGBA')
    im.putalpha(m.resize(im.size, Image.LANCZOS))
    return im


def header():
    def box_defs(tag, b):
        return ''.join('#define OS_%s_%s %d\n' % (tag, k.upper(), v) for k, v in b.items())
    return ('// Generated by tools/qwl_orb_stage.py. Do not edit.\n'
            '// The Orb intro\'s stage (gfx/qwl/orb-stage.png): the eye it was drawn from\n'
            '// and the arena in it (units: x right, y up, z away), so what moves on it is\n'
            '// drawn through the same projection (qwl_page_play_orb_stage.c).\n'
            '#ifndef QWL_ORB_STAGE_H\n#define QWL_ORB_STAGE_H\n\n'
            '#define OS_W %d.0f   // the picture, in the stage\'s own units\n'
            '#define OS_H %d.0f\n'
            '#define OS_F %.1ff   // the lens\n'
            '#define OS_CAM_X %.1ff\n#define OS_CAM_Y %.1ff\n#define OS_CAM_Z %.1ff\n'
            '#define OS_AIM_X %.1ff\n#define OS_AIM_Y %.1ff\n#define OS_AIM_Z %.1ff\n'
            % ((W, H, F) + CAM + AIM)
            + box_defs('WALL', WALL) + box_defs('UP', UP) + box_defs('LL', LL)
            + '\n#endif\n')


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--preview', help='also write the picture here')
    args = ap.parse_args()
    root = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
    im = stage()
    out = os.path.join(root, 'assets', 'qwleague', 'gfx', 'qwl', 'orb-stage.png')
    im.save(out, optimize=True)
    with open(os.path.join(root, 'src', 'qwleague', 'generated', 'qwl_orb_stage.h'), 'w', newline='\n') as f:
        f.write(header())
    if args.preview:
        im.save(args.preview)
    print('wrote', out, 'and generated/qwl_orb_stage.h')
    return 0


if __name__ == '__main__':
    sys.exit(main())

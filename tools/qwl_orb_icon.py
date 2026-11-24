#!/usr/bin/env python3
"""The HUD's orb (engine/qwl_orb_hud.c): its badge, written to
assets/qwleague/gfx/qwl/orb-hud.png, and the ring round it, orb-ring.png.

  python3 tools/qwl_orb_icon.py [--preview out.png]

orb-hud.png: two frames side by side, FRAME px square. Frame READY: a round
badge, a deep red disc (QWLeague's accent, darkening to its edge) under a
bright rim, on it the orb in white: a core with three short bolts of lightning
zig-zagging out of it, a spark at each tip. Frame DARK: the same, greyed and
dark (recharging). Nothing moves: one picture each.

orb-ring.png: RING_COLS x RING_ROWS frames, FRAME px square, the same middle:
frame i the ring (i + 1) / RING_STEPS full, clockwise from the top, round the
badge; a bright band over a faint whole track, soft-edged. The HUD shows a
stuck orb's time left with it, and its full frame as the pulse as it comes
ready.
"""

import math
import os
import sys

import numpy as np
from PIL import Image, ImageDraw

FRAME = 128          # px, a frame's side (the HUD draws it at 24 units by default: room for 4K)
SS = 4               # supersampling

DISC = 0.33          # the badge's disc, its radius a share of the frame...
RIM = 0.39           # ...its rim's outer edge
ACCENT = np.array([0xff, 0x3b, 0x1f]) / 255     # QWL_HEX_ACCENT
DEEP = np.array([0x5a, 0x10, 0x08]) / 255       # the disc's edge
RIM_IN = np.array([0xff, 0x8a, 0x4a]) / 255     # the rim, inner to outer
RIM_OUT = np.array([0xc8, 0x3a, 0x14]) / 255
WHITE = (255, 255, 255, 255)

CORE = 0.075         # the orb's core, a share of the frame
BOLTS = 3
BOLT_REACH = 0.25    # how far out a bolt goes...
BOLT_JOINTS = 4      # ...in this many zig-zags...
BOLT_ZAG = 0.035     # ...this far either way
BOLT_W = 0.022
SPARK = 0.022        # the spark at a bolt's tip

RING_COLS, RING_ROWS = 8, 4
RING_STEPS = RING_COLS * RING_ROWS
RING_R = 0.445       # the ring round the badge: its radius and thickness, shares of the frame
RING_W = 0.045
RING_TRACK = 0.3     # the whole ring's alpha...
RING_BAND = 0.9      # ...and the band's


def grid(n):
    c = (np.arange(n) + 0.5) / n - 0.5
    return np.meshgrid(c, c)


def badge():
    """The disc and its rim, RGBA floats, n x n (supersampled)."""
    n = FRAME * SS
    x, y = grid(n)
    d = np.sqrt(x * x + y * y)
    k = np.clip(d / DISC, 0, 1)
    rgb = ACCENT + (DEEP - ACCENT) * (k ** 1.6)[..., None]
    rim = (d > DISC) & (d <= RIM)
    t = np.clip((d - DISC) / (RIM - DISC), 0, 1)
    rgb = np.where(rim[..., None], RIM_IN + (RIM_OUT - RIM_IN) * t[..., None], rgb)
    out = np.zeros((n, n, 4))
    out[..., :3] = rgb
    out[..., 3] = d <= RIM
    return out


def emblem():
    """The orb in white: its core, three bolts zig-zagging out, a spark at each tip. An RGBA layer."""
    n = FRAME * SS
    img = Image.new('RGBA', (n, n), (0, 0, 0, 0))
    draw = ImageDraw.Draw(img)
    c = n / 2
    r = CORE * n
    draw.ellipse([c - r, c - r, c + r, c + r], fill=WHITE)
    for b in range(BOLTS):
        a = -math.pi / 2 + 2 * math.pi * b / BOLTS
        ux, uy = math.cos(a), math.sin(a)                      # out
        px, py = -uy, ux                                       # across
        pts = [(c + ux * r * 0.8, c + uy * r * 0.8)]
        for j in range(1, BOLT_JOINTS + 1):
            out = CORE + (BOLT_REACH - CORE) * j / BOLT_JOINTS
            zag = BOLT_ZAG * (1 if j % 2 else -1) * (j < BOLT_JOINTS)
            pts.append((c + (ux * out + px * zag) * n, c + (uy * out + py * zag) * n))
        draw.line(pts, fill=WHITE, width=int(BOLT_W * n), joint='curve')
        tx, ty = pts[-1]
        s = SPARK * n
        draw.ellipse([tx - s, ty - s, tx + s, ty + s], fill=WHITE)
    return np.asarray(img, dtype=np.float64) / 255


def over(a, b):
    """b over a (straight alpha)."""
    ab = b[..., 3:4]
    aa = a[..., 3:4]
    oa = ab + aa * (1 - ab)
    rgb = (b[..., :3] * ab + a[..., :3] * aa * (1 - ab)) / np.maximum(oa, 1e-6)
    return np.concatenate([rgb, oa], axis=2)


def greyed(layer):
    """layer greyed and dark: recharging."""
    out = layer.copy()
    grey = out[..., :3].mean(axis=2, keepdims=True)
    out[..., :3] = (out[..., :3] * 0.15 + grey * 0.85) * 0.42
    return out


def ring(full):
    """The ring `full` (0..1) of the way round from the top, clockwise: the band over the track, RGBA floats."""
    n = FRAME * SS
    x, y = grid(n)
    d = np.sqrt(x * x + y * y)
    edge = np.clip((RING_W / 2 - np.abs(d - RING_R)) * n / SS + 0.5, 0, 1)   # soft-edged: a pixel's fade
    turn = (np.arctan2(x, -y) / (2 * math.pi)) % 1.0                          # 0 at the top, clockwise
    out = np.ones((n, n, 4))
    out[..., 3] = edge * np.where(turn <= full, RING_BAND, RING_TRACK)
    return out


def to_image(layer):
    px = (np.clip(layer, 0, 1) * 255).astype(np.uint8)
    return Image.fromarray(px, 'RGBA').resize((FRAME, FRAME), Image.LANCZOS)


def main():
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    gfx = os.path.join(root, 'assets', 'qwleague', 'gfx', 'qwl')

    ready = over(badge(), emblem())
    sheet = Image.new('RGBA', (2 * FRAME, FRAME), (0, 0, 0, 0))
    sheet.paste(to_image(ready), (0, 0))
    sheet.paste(to_image(greyed(ready)), (FRAME, 0))
    sheet.save(os.path.join(gfx, 'orb-hud.png'))

    rings = Image.new('RGBA', (RING_COLS * FRAME, RING_ROWS * FRAME), (0, 0, 0, 0))
    for i in range(RING_STEPS):
        rings.paste(to_image(ring((i + 1) / RING_STEPS)), ((i % RING_COLS) * FRAME, (i // RING_COLS) * FRAME))
    rings.save(os.path.join(gfx, 'orb-ring.png'))
    print('wrote orb-hud.png and orb-ring.png in', gfx)

    if '--preview' in sys.argv:
        bg = Image.new('RGBA', (4 * FRAME, FRAME), (40, 44, 52, 255))
        bg.alpha_composite(sheet, (0, 0))
        for k, full in enumerate((0.75, 0.3)):
            cell = Image.new('RGBA', (FRAME, FRAME), (0, 0, 0, 0))
            cell.alpha_composite(sheet.crop((FRAME, 0, 2 * FRAME, FRAME)))
            cell.alpha_composite(to_image(ring(full)))
            bg.alpha_composite(cell, ((2 + k) * FRAME, 0))
        bg.resize((bg.width * 2, bg.height * 2), Image.LANCZOS).save(sys.argv[sys.argv.index('--preview') + 1])
    return 0


if __name__ == '__main__':
    sys.exit(main())

#!/usr/bin/env python3
"""Bake every picture the QWLeague UI draws into <art>/gfx/qwl/*.png
(<art>: our own art folder, a game folder's qwleague/ — see qwl_pack.c).

    python3 tools/qwl_assets.py <qwleague/frontend/static> <art> [--scale 2] [--only NAME,...]
    python3 tools/qwl_assets.py <qwleague/frontend/static> <art> --check [--scale 3]

The engine's 2D API is quads, fills and circles: anything rounded, faded,
glowing or textured is baked here. Sizes in this file are canvas units (the
UI's virtual screen, see src/qwleague/ui/qwl_ui.h); --scale is pixels per unit (2 = sharp
to 1440p, 3 = sharp at 4K). The MANIFEST at the bottom is the single list of
assets — add a line there, rerun, then `qwl_reload` in the client.

A full bake records what it was made from (gfx/qwl/baked.from: the scale and
a hash of every input file); --check exits 1, saying what changed, when <art>
was baked from other than what's here now (tools/package-win.sh and
package-linux.sh refuse to pack a stale bake).

Kinds of asset (how src/qwleague/ui/qwl_ui.c draws them):
  pic        drawn stretched to a rect (UI_Pic)
  nine-slice 96px rounded square, corners = outer third (UI_NineSlice);
             resolution independent, so not scaled
  plate      a shape that carries its own shadow: the PNG has a margin of
             1/12 of its height on every side (UI_Plate) and is drawn so the
             plate itself fills the rect

Icons (icon-*.png) and the nav logo (logo-mark.png) come from SVG and are
rendered by tools/qwl_icons.mjs through a headless browser; run that first if
they change. Everything here is deterministic: same inputs, same pixels.
"""
import argparse, hashlib, json, math, os, random, shutil, sys, time
from PIL import Image, ImageChops, ImageDraw, ImageFilter

SCALE = 2
ACCENT = (255, 59, 31)
ACCENT_HOT = (255, 90, 60)   # qwl_theme.h's QWL_HEX_ACCENT_HOT
BG = (8, 8, 10)
TIERS = {'grandmaster': 0xee1133, 'master': 0xa855f7, 'diamond': 0x5c8cff, 'platinum': 0x58e5d4,
         'gold': 0xf5b400, 'silver': 0xc8cbd0, 'bronze': 0xc1763d}

def px(v): return int(round(v * SCALE))
def hexrgb(h): return ((h >> 16) & 255, (h >> 8) & 255, h & 255)
def lerp(a, b, t): return tuple(int(round(a[i] + (b[i] - a[i]) * t)) for i in range(len(a)))

# ---------------------------------------------------------------- primitives

SS = 4   # supersampling for every shape edge: draw at SSx, downsample (anti-aliasing)

def _ss_mask(size, draw):
    """Anti-aliased mask: `draw(ImageDraw, k)` paints at SS x the size (k = SS),
    then a LANCZOS downsample turns hard edges into smooth coverage."""
    big = Image.new('L', (size[0] * SS, size[1] * SS), 0)
    draw(ImageDraw.Draw(big), SS)
    return big.resize(size, Image.LANCZOS)

def rounded_mask(size, r):
    return _ss_mask(size, lambda d, k: d.rounded_rectangle((0, 0, size[0] * k - 1, size[1] * k - 1), r * k, fill=255))

def ellipse_mask(size):
    return _ss_mask(size, lambda d, k: d.ellipse((0, 0, size[0] * k - 1, size[1] * k - 1), fill=255))

def poly_mask(size, pts):
    return _ss_mask(size, lambda d, k: d.polygon([(x * k, y * k) for x, y in pts], fill=255))

def ss(builder):
    """Run a recipe that draws lines/outlines at SS x SCALE, downsample the
    result: anti-aliased strokes without touching the recipe's drawing code."""
    def run():
        global SCALE
        old = SCALE; SCALE = old * SS
        try:
            res = builder()
        finally:
            SCALE = old
        meta = None
        if isinstance(res, tuple): res, meta = res
        res = res.resize((max(1, res.width // SS), max(1, res.height // SS)), Image.LANCZOS)
        return (res, meta) if meta else res
    return run

def cover(im, size):
    """object-fit: cover, centre crop."""
    w, h = im.size; tw, th = size
    s = max(tw / w, th / h)
    im = im.resize((max(tw, round(w * s)), max(th, round(h * s))), Image.LANCZOS)
    x = (im.width - tw) // 2; y = (im.height - th) // 2
    return im.crop((x, y, x + tw, y + th))

def vgrad(w, h, stops):
    """Vertical gradient: one column computed, stretched across (fast)."""
    col = Image.new('RGBA', (1, h)); p = col.load()
    for y in range(h):
        t = y / max(1, h - 1)
        for i in range(len(stops) - 1):
            if stops[i][0] <= t <= stops[i + 1][0]:
                c = lerp(stops[i][1], stops[i + 1][1], (t - stops[i][0]) / max(1e-6, stops[i + 1][0] - stops[i][0]))
                break
        p[0, y] = c + (255,)
    return col.resize((w, h), Image.NEAREST)

def vramp(w, h, fn, rgb):
    """Vertical alpha ramp: alpha = fn(t), t = 0 top .. 1 bottom (fast)."""
    col = Image.new('RGBA', (1, h)); p = col.load()
    for y in range(h):
        p[0, y] = rgb + (max(0, min(255, int(fn(y / max(1, h - 1))))),)
    return col.resize((w, h), Image.NEAREST)

def noise(w, h, alpha, seed):
    rnd = random.Random(seed)
    g = Image.frombytes('L', (w, h), bytes(rnd.getrandbits(8) for _ in range(w * h)))
    im = Image.merge('RGBA', (g, g, g, Image.new('L', (w, h), alpha)))
    return im

def radial(size, color, peak, power):
    w, h = size; im = Image.new('RGBA', size); p = im.load()
    for y in range(h):
        for x in range(w):
            d = math.hypot((x - w / 2) / (w / 2), (y - h / 2) / (h / 2))
            p[x, y] = color + (int(peak * max(0.0, 1 - d) ** power),)
    return im


# ---------------------------------------------------------------- recipes

def nine_fill(color, top=None, hi=0, rim=None):
    """96px rounded square for UI_NineSlice; optional vertical gradient, a
    top highlight that fades out by mid-height, and a 1px edge (`rim`)."""
    im = _nine_fill(color, top, hi, 96 * SS, 32 * SS)
    if rim:
        line = Image.new('RGBA', im.size); ImageDraw.Draw(line).rounded_rectangle((0, 0, 96 * SS - 1, 96 * SS - 1), 32 * SS, outline=rim + (255,), width=SS)
        im = Image.alpha_composite(im, line)
    return im.resize((96, 96), Image.LANCZOS)

def _nine_fill(color, top, hi, s, r):
    im = vgrad(s, s, [(0, top or color), (1, color)])
    if hi:
        hl = Image.new('RGBA', (s, s))
        ImageDraw.Draw(hl).rounded_rectangle((0, 0, s - 1, s - 1), r, outline=(255, 255, 255, hi), width=2 * SS)
        hp = hl.load()
        for y in range(s):
            f = max(0.0, 1 - y / (s * 0.55))
            for x in range(s):
                c = hp[x, y]; hp[x, y] = (c[0], c[1], c[2], int(c[3] * f))
        im = Image.alpha_composite(im, hl)
    m = Image.new('L', (s, s)); ImageDraw.Draw(m).rounded_rectangle((0, 0, s - 1, s - 1), r, fill=255)
    im.putalpha(m)
    return im

def twitch_glyph(size=96):
    """Twitch's glyph (the Simple Icons outline, 24-unit grid): the speech
    bubble with its corner cut, the two bars inside. White, for tinting."""
    k = size / 24.0
    def pts(p): return [(x * k, y * k) for x, y in p]
    outer = pts([(6, 0), (1.714, 4.286), (1.714, 19.714), (6.857, 19.714), (6.857, 24), (11.143, 19.714),
                 (14.571, 19.714), (22.286, 12), (22.286, 0)])
    hole = pts([(20.571, 11.143), (17.143, 14.571), (13.714, 14.571), (10.714, 17.571), (10.714, 14.571),
                (6.857, 14.571), (6.857, 1.714), (20.571, 1.714)])
    bars = [pts([(11.571, 4.714), (13.286, 4.714), (13.286, 9.857), (11.571, 9.857)]),
            pts([(16.286, 4.714), (18, 4.714), (18, 9.857), (16.286, 9.857)])]
    def draw(d, s_):
        d.polygon([(x * s_, y * s_) for x, y in outer], fill=255)
        d.polygon([(x * s_, y * s_) for x, y in hole], fill=0)
        for b in bars: d.polygon([(x * s_, y * s_) for x, y in b], fill=255)
    return _white(_ss_mask((size, size), draw))

def shop_glyph(kind, size=96):
    """The Shop's sub-bar icons (after Overwatch's: solid, bold, a little
    negative space), on a 24-unit grid. White, for tinting to the label."""
    k = size / 24.0
    def draw(d, s_):
        u = k * s_
        def P(pts): return [(x * u, y * u) for x, y in pts]
        def E(cx, cy, r, fill=255): d.ellipse([(cx - r) * u, (cy - r) * u, (cx + r) * u, (cy + r) * u], fill=fill)
        if kind == 'featured':     # a sparkle, a small one off its shoulder
            d.polygon(P([(10, 2), (12.3, 10.2), (20, 12.5), (12.3, 14.8), (10, 23), (7.7, 14.8), (0, 12.5), (7.7, 10.2)]), fill=255)
            d.polygon(P([(19.5, 0.5), (20.6, 3.9), (24, 5), (20.6, 6.1), (19.5, 9.5), (18.4, 6.1), (15, 5), (18.4, 3.9)]), fill=255)
        elif kind == 'covers':     # a picture card: its frame, a peak and a sun inside
            d.rounded_rectangle([3 * u, 1.5 * u, 21 * u, 22.5 * u], radius=2.6 * u, fill=255)
            d.rounded_rectangle([5.4 * u, 3.9 * u, 18.6 * u, 20.1 * u], radius=1.0 * u, fill=0)
            d.polygon(P([(5.4, 20.1), (10.5, 12.2), (13.6, 16.4), (15.4, 14.2), (18.6, 18.6), (18.6, 20.1)]), fill=255)
            E(14.6, 8.4, 1.9)
        elif kind == 'frames':     # an avatar's frame: a ring, crowned
            E(12, 14.6, 8.9); E(12, 14.6, 5.9, 0)
            d.polygon(P([(6.6, 4.6), (7.4, 0.6), (10, 2.8), (12, 0), (14, 2.8), (16.6, 0.6), (17.4, 4.6)]), fill=255)
        elif kind == 'avatars':    # a bust: head, shoulders
            E(12, 7.6, 5.0)
            d.pieslice([2.5 * u, 14.2 * u, 21.5 * u, 33.0 * u], 180, 360, fill=255)
            d.rectangle([0, 23.6 * u, 24 * u, 24 * u], fill=0)
        elif kind == 'legacy':     # an hourglass: its caps, the glass, the sand
            d.rounded_rectangle([3.5 * u, 1 * u, 20.5 * u, 3.6 * u], radius=1 * u, fill=255)
            d.rounded_rectangle([3.5 * u, 20.4 * u, 20.5 * u, 23 * u], radius=1 * u, fill=255)
            d.polygon(P([(5.5, 3.6), (18.5, 3.6), (13.2, 12), (18.5, 20.4), (5.5, 20.4), (10.8, 12)]), fill=255)
            d.polygon(P([(8.6, 5.6), (15.4, 5.6), (12, 10.6)]), fill=0)
            d.polygon(P([(8.2, 18.6), (12, 13.6), (15.8, 18.6)]), fill=0)
            d.polygon(P([(9.6, 18.6), (12, 15.6), (14.4, 18.6)]), fill=255)
    return _white(_ss_mask((size, size), draw))

def award_glyph(kind, size=128):
    """The match awards' icons (statistics): solid, bold, on a 24-unit grid.
    White, for tinting to the award's colour."""
    k = size / 24.0
    def draw(d, s_):
        u = k * s_
        def P(pts): return [(x * u, y * u) for x, y in pts]
        def E(cx, cy, rx, ry=None, fill=255): d.ellipse([(cx - rx) * u, (cy - (ry or rx)) * u, (cx + rx) * u, (cy + (ry or rx)) * u], fill=fill)
        def star(cx, cy, ro, ri, fill=255):
            pts = []
            for i in range(10):
                a_ = math.radians(-90 + 36 * i); r_ = ro if i % 2 == 0 else ri
                pts.append((cx + r_ * math.cos(a_), cy + r_ * math.sin(a_)))
            d.polygon(P(pts), fill=fill)
        if kind == 'trophy':      # the cup, its handles, the stem and base, a star on it
            d.pieslice([5 * u, -6 * u, 19 * u, 14 * u], 0, 180, fill=255)
            d.rectangle([5 * u, 2 * u, 19 * u, 4 * u], fill=255)
            for sx in (1, -1):    # the handles: rings
                cx = 12 - sx * 8.6
                E(cx, 6.2, 3.2); E(cx, 6.2, 1.7, fill=0)
            d.rectangle([5 * u, 2 * u, 19 * u, 4 * u], fill=255)
            d.polygon(P([(10.6, 13.5), (13.4, 13.5), (14, 18), (10, 18)]), fill=255)
            d.rounded_rectangle([6.5 * u, 18 * u, 17.5 * u, 21.5 * u], radius=1 * u, fill=255)
            star(12, 7.5, 3.2, 1.35, fill=0)
        elif kind == 'medal':     # two ribbons, the medal, a star cut in it
            d.polygon(P([(6.5, 1), (10.5, 1), (13, 9), (9, 9)]), fill=255)
            d.polygon(P([(17.5, 1), (13.5, 1), (11, 9), (15, 9)]), fill=255)
            E(12, 15, 7.5); E(12, 15, 6, fill=0); E(12, 15, 5)
            star(12, 15.3, 3.6, 1.5, fill=0)
        elif kind == 'laurel':    # a wreath: two branches of leaves round a star, mirrored
            R, cx0, cy0 = 8.6, 12.0, 12.5
            for side in (1, -1):
                d.arc([(cx0 - R) * u, (cy0 - R) * u, (cx0 + R) * u, (cy0 + R) * u],
                      *((100, 240) if side == 1 else (300, 80)), fill=255, width=max(1, int(1.1 * u)))
                for i in range(6):
                    a_ = math.radians(110 + 24 * i)                # up the left side, screen angles
                    px, py = cx0 + R * math.cos(a_), cy0 + R * math.sin(a_)
                    t_ = a_ + math.radians(90) + math.radians(-35)   # along the branch, tipped outward
                    lx, ly = 2.7, 1.15
                    pts = [(px + math.cos(t_) * lx * c_ - math.sin(t_) * ly * s__ - math.cos(a_) * 1.2,
                            py + math.sin(t_) * lx * c_ + math.cos(t_) * ly * s__ - math.sin(a_) * 1.2)
                           for c_, s__ in ((1, 0), (0, 1), (-1, 0), (0, -1))]
                    if side == -1: pts = [(24 - x, y) for x, y in pts]
                    d.polygon(P(pts), fill=255)
            star(12, 11.8, 4.4, 1.8)
    return _white(_ss_mask((size, size), draw))

def greyscale(im):
    """im in grey (its own light kept), its alpha as it was."""
    g = im.convert('RGBA').convert('LA').convert('RGBA')
    g.putalpha(im.getchannel('A'))
    return g

def keyed_icon(path, size=256, key=(255, 0, 255)):
    """An icon painted on a flat key colour (magenta): the key keyed out (its
    alpha from how much of the key a pixel holds, the key's spill taken back
    out of the soft edge's colour), cropped to what's left, squared, sized."""
    import numpy as np
    a_ = np.asarray(Image.open(path).convert('RGB')).astype(np.float64)
    r, g, b = a_[..., 0], a_[..., 1], a_[..., 2]
    m = np.minimum(r, b) - g                     # the key's share: high where magenta, low on the icon
    alpha = np.clip(1 - (m - 40) / 170.0, 0, 1)
    k = np.array(key, dtype=np.float64)
    with np.errstate(divide='ignore', invalid='ignore'):
        rgb = (a_ - (1 - alpha[..., None]) * k) / alpha[..., None]
    rgb = np.clip(np.nan_to_num(rgb), 0, 255)
    alpha[alpha < 0.12] = 0                      # the key's faint grain: gone, not a haze the crop would keep
    out = Image.fromarray(np.dstack([rgb, alpha * 255]).astype(np.uint8), 'RGBA')
    bb = out.getchannel('A').point(lambda v: 255 if v > 128 else 0).getbbox()   # the icon's body: centred on that
    pad = int(max(bb[2] - bb[0], bb[3] - bb[1]) * 0.03)
    out = out.crop((max(0, bb[0] - pad), max(0, bb[1] - pad), min(out.width, bb[2] + pad), min(out.height, bb[3] + pad)))
    side = max(out.size)
    sq = Image.new('RGBA', (side, side))
    sq.paste(out, ((side - out.width) // 2, (side - out.height) // 2))
    return sq.resize((size, size), Image.LANCZOS)

def keyed_cutout(path, key=(252, 2, 252), near_d=110, soft_from=40, soft_over=140, holes=0, seam=15):
    """A figure painted on a flat key colour (magenta, or black), cut out:
    only the key that's connected to the picture's edges goes (so key-ish
    paint inside the figure stays), its edge softened by how much key a pixel
    holds and the key's spill taken back out of it. near_d: how close to the
    key a pixel counts as background; soft_from / soft_over: the edge's ramp
    (tighter for black, where dark paint sits close to it). holes: an
    enclosed patch of key at least this many pixels is background too (the
    gap between two figures), smaller ones, or thinner than `seam`, are paint."""
    import numpy as np
    src = Image.open(path).convert('RGB')
    a_ = np.asarray(src).astype(np.float64)
    k = np.array(key, dtype=np.float64)
    dist = np.sqrt(((a_ - k) ** 2).sum(axis=2))
    near = Image.fromarray(((dist < near_d) * 255).astype(np.uint8), 'L').copy()   # its own buffer: floodfill writes it
    W, H = near.size
    for x in range(0, W, 16):                                  # flood from the edges: the background
        for y in (0, H - 1):
            if near.getpixel((x, y)) == 255: ImageDraw.floodfill(near, (x, y), 128)
    for y in range(0, H, 16):
        for x in (0, W - 1):
            if near.getpixel((x, y)) == 255: ImageDraw.floodfill(near, (x, y), 128)
    bg = np.array(near) == 128
    if holes:   # open the enclosed key first (thin seams in the paint don't survive it), then keep the big patches
        left = Image.fromarray(((np.array(near) == 255) * 255).astype(np.uint8))
        opened = left.filter(ImageFilter.MinFilter(seam)).filter(ImageFilter.MaxFilter(seam))
        for y in range(0, H, 8):
            for x in range(0, W, 8):
                if opened.getpixel((x, y)) == 255:
                    ImageDraw.floodfill(opened, (x, y), 64)
                    patch = np.array(opened) == 64
                    if patch.sum() >= holes: bg |= patch
                    ImageDraw.floodfill(opened, (x, y), 128)
    # the edge: a few pixels round the background take a soft alpha from
    # their distance to the key
    ring = np.asarray(Image.fromarray((bg * 255).astype(np.uint8)).filter(ImageFilter.MaxFilter(7))) > 0
    alpha = np.where(bg, 0.0, 1.0)
    soft = np.clip((dist - soft_from) / soft_over, 0, 1)
    alpha = np.where(ring & ~bg, np.minimum(alpha, soft), alpha)
    with np.errstate(divide='ignore', invalid='ignore'):
        rgb = (a_ - (1 - alpha[..., None]) * k) / alpha[..., None]
    rgb = np.clip(np.nan_to_num(rgb), 0, 255)
    return np.dstack([rgb, alpha * 255]).astype(np.uint8)

def play_mode_art(name, size=(512, 768), holes=0, seam=15):
    """A mode's art on PLAY's mode tiles (qwl_page_play.c), cut out of its
    black ground (tools/art/<name>.png) and brought down to `size`: a figure
    is never drawn taller than ~420 px, even at 4K."""
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'art', name + '.png')
    return Image.fromarray(keyed_cutout(path, key=(0, 0, 0), near_d=24, soft_from=8, soft_over=40, holes=holes, seam=seam), 'RGBA').resize(size, Image.LANCZOS)

def play_mode_mask(name, size=(512, 768), holes=0, seam=15):
    """The same art's silhouette, white to tint: its cutout's shape filled
    (a flash over it, qwl_page_play.c)."""
    return _white(play_mode_art(name, size, holes, seam).getchannel('A'))

def play_mode_mono(name, size=(512, 768), holes=0, seam=15):
    """The same art in grey, its shading kept (light where it's light), to
    tint: a tile's figure recoloured in its plate's colour while it's not
    picked (qwl_page_play.c)."""
    import numpy as np
    im = np.asarray(play_mode_art(name, size, holes, seam)).astype(np.float64)
    lum = (0.299 * im[..., 0] + 0.587 * im[..., 1] + 0.114 * im[..., 2]) / 255
    lum = np.clip(lum / max(np.percentile(lum[im[..., 3] > 128], 98), 1e-3), 0, 1) * 255   # its brightest to white
    return Image.fromarray(np.dstack([lum, lum, lum, im[..., 3]]).astype(np.uint8), 'RGBA')

PAINT_FRAMES = 14   # a stroke laid down over this many frames (qwl_page_play.c's PL_PAINT_FRAMES)

def paint_stroke(frame, a, b, width, seed, dry=1.0, taper=0.35, W=512, H=208):
    """A brush stroke of paint behind a mode tile's art (qwl_page_play.c),
    white to tint, `frame` of PAINT_FRAMES of it being laid down: from a to
    b (fractions of the canvas, which is the art box's shape), straight,
    `width` of the canvas's height thick. Its bristles streak
    along it, bristle-sized however broad it is, and run dry toward its end
    and at its sides (by `dry`: 0 is a solid fill, only its sides ragged); it
    thins by `taper` toward its end. The wet head is ragged, bristle by
    bristle. Grey in places, so the tint shades."""
    import numpy as np
    k = 2; Wk, Hk = W * k, H * k
    X, Y = np.meshgrid((np.arange(Wk) + 0.5) / k, (np.arange(Hk) + 0.5) / k)
    ax, ay, bx, by = a[0] * W, a[1] * H, b[0] * W, b[1] * H
    L = math.hypot(bx - ax, by - ay); ux, uy = (bx - ax) / L, (by - ay) / L
    s = ((X - ax) * ux + (Y - ay) * uy) / L                       # along: 0 at a, 1 at b
    d = (-(X - ax) * uy + (Y - ay) * ux) / (width * H / 2)        # across: -1..1 inside
    def smooth(v):
        v = np.clip(v, 0, 1); return v * v * (3 - 2 * v)
    across = np.mod((d + 4) / 8, 1)
    bristle = np.mod(d * width * H / 2 / 1024 + 0.5, 1)           # across in canvas pixels: a bristle the same size on any stroke
    n = lambda nx, ny, sd: _pnoise(np.mod(s, 1), across, 0, nx, ny, 1, seed + sd)
    rag = min(1.0, 0.6 / width)   # ragged, soft sides: as on a narrow stroke on a broad one too
    edge = 1 - rag * (0.14 * (n(7, 1, 1) - 0.5) * 2 + 0.05 * n(23, 1, 2))
    girth = smooth(s / 0.06) * (1 - taper * smooth((s - 0.55) / 0.45))   # loads on, thins as it runs out
    body = smooth((edge * girth - np.abs(d)) / (0.08 * rag))
    streak = _pnoise(np.mod(s * 0.5, 1), bristle, 0, 3, 170, 1, seed + 3)   # bristles: long along, fine across
    gaps = dry * (0.18 + 0.45 * smooth((s - 0.6) / 0.4) + 0.3 * smooth((np.abs(d) - 0.55) / 0.45)) - (1 - dry) * 0.2
    body *= smooth((streak - gaps) / 0.12 + 0.5)
    p = (frame + 1) / PAINT_FRAMES
    lag = _pnoise(np.zeros_like(s), bristle, 0, 1, 110, 1, seed + 4) * 0.07   # the head: some bristles behind the rest
    head = smooth((p * 1.08 - s - lag) / 0.03) * (s > -0.02)
    alpha = np.clip(body * head * (s < 1.02), 0, 1)
    rgb = np.clip(255 * (0.82 + 0.18 * n(5, 30, 5)), 0, 255)
    im = np.dstack([rgb, rgb, rgb, alpha * 255]).astype(np.uint8)
    return Image.fromarray(im, 'RGBA').resize((W, H), Image.LANCZOS)

def paint_rise(W=512, H=208, over=92):
    """The orange behind a mode tile's art (qwl_page_play.c), white to tint:
    finished, it slides up into the box from below its foot (cut to it). A
    solid body leaning up to the right with a tall /\\ wedge cut out of it,
    and at its left slivers at their own angles,
    every corner sharp. The canvas is the box (W x H) with `over` more above
    it, where the tips lie: the box is full once it's risen, and they sweep
    through it as it rises. Shapes are (x, height above the foot) points."""
    k = SS; Ht = H + over
    lean = 1 / math.tan(math.radians(60))                # the body's lean: x per unit of height
    def at(x, up): return (x * k, (Ht - up) * k)
    body = [(196, 0), (196 + Ht * lean, Ht), (W + 20, Ht), (W + 20, 0)]
    wedge = [(312, -4), (376, -4), (432, 180)]           # the /\\ cut out of it, from its foot
    tips = [(196 + 236 * lean, 236), (330, Ht + 4), (380, 262), (420, Ht + 4), (470, 238), (W + 20, 286),
            (W + 20, Ht + 4), (0, Ht + 4)]                              # the body's top, cut in facets (above the box)
    shards = [
        [(144, 0), (174, 0), (174 + 228 * lean, 228), (144 + 196 * lean, 210)],   # a broad sliver, its tip cut steep
        [(118, 0), (132, 0), (132 + 150 * lean, 150), (120 + 132 * lean, 140)],   # a thin one, shorter
        [(186, 0), (190, 0), (190 + 270 * lean, 270), (188 + 262 * lean, 266)],   # a splinter between it and the body
    ]
    shade = [255, 226, 255]                                 # the slivers a shade apart, the body full
    big = Image.new('RGBA', (W * k, Ht * k))
    d = ImageDraw.Draw(big)
    d.polygon([at(*q) for q in body], fill=(255, 255, 255, 255))
    d.polygon([at(*q) for q in tips], fill=(0, 0, 0, 0))
    d.polygon([at(*q) for q in wedge], fill=(0, 0, 0, 0))
    for sh, v in zip(shards, shade):
        d.polygon([at(*q) for q in sh], fill=(v, v, v, 255))
    return big.resize((W, Ht), Image.LANCZOS)

def hex_badge(rim=False, size=128):
    """A pointy-top hexagon, filled or as a rim: an emblem's ground. White, for tinting."""
    def draw(d, k):
        r = size * 0.48 * k; c = size / 2 * k
        pts = [(c + r * math.cos(math.radians(60 * i - 90)), c + r * math.sin(math.radians(60 * i - 90))) for i in range(6)]
        if rim: d.line(pts + [pts[0]], fill=255, width=int(size * 0.045 * k), joint='curve')
        else: d.polygon(pts, fill=255)
    return _white(_ss_mask((size, size), draw))

def drop_soft():
    """A soft drop shadow for UI_NineSlice: black, opaque through the middle
    cell, falling off across the corner cells (draw it on the box grown by
    about the radius it's given)."""
    k = SS; m = Image.new('L', (96 * k, 96 * k))
    ImageDraw.Draw(m).rounded_rectangle((22 * k, 22 * k, 74 * k, 74 * k), 12 * k, fill=255)
    m = m.resize((96, 96), Image.LANCZOS).filter(ImageFilter.GaussianBlur(9))
    return Image.merge('RGBA', (*[Image.new('L', (96, 96), 0)] * 3, m))

def nine_rim(color, width=4):
    k = SS; im = Image.new('RGBA', (96 * k, 96 * k))
    ImageDraw.Draw(im).rounded_rectangle((0, 0, 96 * k - 1, 96 * k - 1), 32 * k, outline=color + (255,), width=width * k)
    return im.resize((96, 96), Image.LANCZOS)

def line_fade(color=(0x3a, 0x3a, 0x45)):
    im = Image.new('RGBA', (1024, 4)); p = im.load()
    for x in range(1024):
        a = int(255 * min(1.0, math.sin(x / 1023 * math.pi) * 1.6))
        for y in range(4): p[x, y] = color + (a,)
    return im

def glow_line():
    im = Image.new('RGBA', (128, 24)); p = im.load()
    for y in range(24):
        for x in range(128):
            a = max(0, 1 - math.hypot((x - 64) / 64, (y - 12) / 12 * 1.5)) ** 1.8
            p[x, y] = ACCENT + (int(a * 200),)
    return im

def glow(size=(768, 384), alpha=0.55):
    w, h = size; a = Image.new('L', size); d = ImageDraw.Draw(a)
    for i in range(24, 0, -1):
        d.ellipse((w / 2 - w / 2 * i / 24, h / 2 - h / 2 * i / 24, w / 2 + w / 2 * i / 24, h / 2 + h / 2 * i / 24),
                  fill=int(255 * alpha * (1 - i / 24) ** 1.6))
    im = Image.new('RGBA', size, ACCENT + (0,)); im.putalpha(a.filter(ImageFilter.GaussianBlur(40)))
    return im


# Ladder rows show a small flag per player: Nordic crosses and the common
# tricolours/bicolours; anything else falls back to a country-code chip.
FLAGS = {
    'se': ('cross', (0, 106, 167), (254, 204, 0)),
    'fi': ('cross', (255, 255, 255), (0, 47, 108)),
    'dk': ('cross', (200, 16, 46), (255, 255, 255)),
    'no': ('cross', (186, 12, 47), (255, 255, 255), (0, 32, 91)),
    'is': ('cross', (2, 82, 156), (255, 255, 255), (220, 30, 53)),
    'nl': ('h', (174, 28, 40), (255, 255, 255), (33, 70, 139)),
    'de': ('h', (0, 0, 0), (221, 0, 0), (255, 206, 0)),
    'ru': ('h', (255, 255, 255), (0, 57, 166), (213, 43, 30)),
    'ee': ('h', (0, 114, 206), (0, 0, 0), (255, 255, 255)),
    'lt': ('h', (253, 185, 19), (0, 106, 68), (193, 39, 45)),
    'hu': ('h', (206, 41, 57), (255, 255, 255), (71, 112, 80)),
    'at': ('h', (200, 16, 46), (255, 255, 255), (200, 16, 46)),
    'pl': ('h', (255, 255, 255), (220, 20, 60)),
    'ua': ('h', (0, 87, 183), (255, 215, 0)),
    'fr': ('v', (0, 35, 149), (255, 255, 255), (237, 41, 57)),
    'it': ('v', (0, 146, 70), (255, 255, 255), (206, 43, 55)),
    'be': ('v', (0, 0, 0), (253, 218, 36), (239, 51, 64)),
    'ie': ('v', (22, 155, 98), (255, 255, 255), (255, 136, 62)),
    # the game servers' countries beyond Europe's (qwl_match_servers.c), drawn
    # as each reads at a flag's size
    'gb': ('gb',), 'us': ('us',), 'au': ('au',), 'br': ('br',), 'pt': ('pt',),
}

def _union(d, x0, y0, w, h, k=1):
    """The Union Jack in (x0, y0, w, h): saltires, then the cross over them."""
    blue, red, white = (1, 33, 105), (200, 16, 46), (255, 255, 255)
    d.rectangle((x0, y0, x0 + w - 1, y0 + h - 1), fill=blue + (255,))
    for a, b in (((x0, y0), (x0 + w, y0 + h)), ((x0, y0 + h), (x0 + w, y0))):
        d.line((a, b), fill=white + (255,), width=round(4 * k)); d.line((a, b), fill=red + (255,), width=max(1, round(1.5 * k)))
    d.rectangle((x0 + w / 2 - 3 * k, y0, x0 + w / 2 + 3 * k, y0 + h), fill=white + (255,)); d.rectangle((x0, y0 + h / 2 - 3 * k, x0 + w, y0 + h / 2 + 3 * k), fill=white + (255,))
    d.rectangle((x0 + w / 2 - 1.6 * k, y0, x0 + w / 2 + 1.6 * k, y0 + h), fill=red + (255,)); d.rectangle((x0, y0 + h / 2 - 1.6 * k, x0 + w, y0 + h / 2 + 1.6 * k), fill=red + (255,))

def _flag_drawn(kind, w, h):
    """The flags that aren't stripes or a cross, at w x h."""
    im = Image.new('RGBA', (w, h)); d = ImageDraw.Draw(im)
    if kind == 'gb':
        _union(d, 0, 0, w, h, w / 32)
    elif kind == 'us':
        for i in range(13):
            d.rectangle((0, round(i * h / 13), w - 1, round((i + 1) * h / 13) - 1), fill=((178, 34, 52) if i % 2 == 0 else (255, 255, 255)) + (255,))
        d.rectangle((0, 0, round(w * 0.4) - 1, round(h * 7 / 13) - 1), fill=(60, 59, 110, 255))
        for r in range(3):
            for c in range(4):
                cx, cy = (c + 0.6) * w * 0.4 / 4.2, (r + 0.6) * h * 7 / 13 / 3.2
                d.ellipse((cx - w * 0.012, cy - w * 0.012, cx + w * 0.012, cy + w * 0.012), fill=(255, 255, 255, 255))
    elif kind == 'au':
        d.rectangle((0, 0, w - 1, h - 1), fill=(1, 33, 105, 255))
        _union(d, 0, 0, w // 2, h // 2, w / 64)
        for cx, cy, r in ((0.25, 0.75, 0.07), (0.75, 0.25, 0.035), (0.68, 0.55, 0.035), (0.83, 0.47, 0.035), (0.75, 0.82, 0.04)):
            d.ellipse(((cx - r) * w, cy * h - r * w, (cx + r) * w, cy * h + r * w), fill=(255, 255, 255, 255))
    elif kind == 'br':
        d.rectangle((0, 0, w - 1, h - 1), fill=(0, 155, 58, 255))
        d.polygon([(w * 0.08, h / 2), (w / 2, h * 0.1), (w * 0.92, h / 2), (w / 2, h * 0.9)], fill=(254, 223, 0, 255))
        d.ellipse((w / 2 - h * 0.22, h * 0.28, w / 2 + h * 0.22, h * 0.72), fill=(0, 39, 118, 255))
    elif kind == 'pt':
        d.rectangle((0, 0, round(w * 0.4) - 1, h - 1), fill=(4, 106, 56, 255)); d.rectangle((round(w * 0.4), 0, w - 1, h - 1), fill=(218, 41, 28, 255))
        d.ellipse((w * 0.4 - h * 0.2, h * 0.3, w * 0.4 + h * 0.2, h * 0.7), fill=(255, 204, 0, 255))
    return im

def flag(spec):
    w, h = 32, 20
    kind, cols = spec[0], spec[1:]
    if len(spec) == 1:   # one of _flag_drawn's (no colours: drawn at 4x, as the rest are rounded)
        im = _flag_drawn(kind, w * 4, h * 4)
        im.putalpha(ImageChops.multiply(im.getchannel('A'), rounded_mask((w * 4, h * 4), 10)))
        return im.resize((w * 2, h * 2), Image.LANCZOS)
    im = Image.new('RGBA', (w, h), cols[0] + (255,)); d = ImageDraw.Draw(im)
    if kind == 'cross':
        d.rectangle((9, 0, 15, h - 1), fill=cols[1] + (255,)); d.rectangle((0, 7, w - 1, 12), fill=cols[1] + (255,))
        if len(cols) > 2:
            d.rectangle((11, 0, 13, h - 1), fill=cols[2] + (255,)); d.rectangle((0, 9, w - 1, 10), fill=cols[2] + (255,))
    elif kind == 'h':
        for i, c in enumerate(cols):
            d.rectangle((0, round(i * h / len(cols)), w - 1, round((i + 1) * h / len(cols)) - 1), fill=c + (255,))
    else:
        for i, c in enumerate(cols):
            d.rectangle((round(i * w / len(cols)), 0, round((i + 1) * w / len(cols)) - 1, h - 1), fill=c + (255,))
    im = im.resize((w * 4, h * 4), Image.NEAREST)
    im.putalpha(rounded_mask((w * 4, h * 4), 10))
    return im.resize((w * 2, h * 2), Image.LANCZOS)

def shade_top():
    """Black whose alpha falls from 1 to 0 down the image on a smoothstep,
    dithered so the long, faint ramp doesn't step into visible bands."""
    import random
    rnd = random.Random(7)
    w, h = 64, 1024
    im = Image.new('RGBA', (w, h)); pp = im.load()
    for y in range(h):
        u = y / (h - 1); k = 1 - u * u * (3 - 2 * u)
        for x in range(w):
            pp[x, y] = (0, 0, 0, max(0, min(255, int(k * 255 + rnd.random()))))
    return im

def shade_bottom():
    return shade_top().transpose(Image.FLIP_TOP_BOTTOM)

# Profile card covers: the web's cover art (square), centre-cropped to the
# card's 3:4, with the card's rounded corners (16 units on a 300 wide card).
# Animated covers use their poster frame. gfx/qwl/covers/<cover id>.png
def profile_cover(src, w=600):
    im = Image.open(src).convert('RGB')
    iw, ih = im.size; h = w * 4 // 3
    if iw * 4 > ih * 3:
        cw = ih * 3 // 4; im = im.crop(((iw - cw) // 2, 0, (iw - cw) // 2 + cw, ih))
    else:
        ch = iw * 4 // 3; im = im.crop((0, (ih - ch) // 2, iw, (ih - ch) // 2 + ch))
    im = im.resize((w, h), Image.LANCZOS).convert('RGBA')
    m = Image.new('L', (w * 4, h * 4))
    ImageDraw.Draw(m).rounded_rectangle((0, 0, w * 4 - 1, h * 4 - 1), int(w * 4 * 16 / 300), fill=255)
    im.putalpha(m.resize((w, h), Image.LANCZOS))
    return im

def avatar_ring(color, stroke=0.045):
    """A round outline drawn in the same box as a portrait (the ready modal's
    avatar-ring-thick, tinted: qwl_match_ready.c): a pic, not UI_Circle, so it
    can't drift off the avatar sprite. stroke is a fraction of the box."""
    n = 512 * SS // 4 if SS > 1 else 512
    k = 4; big = Image.new('L', (n * k, n * k)); d = ImageDraw.Draw(big)
    w = int(n * k * stroke)
    d.ellipse((0, 0, n * k - 1, n * k - 1), fill=255)
    d.ellipse((w, w, n * k - 1 - w, n * k - 1 - w), fill=0)
    im = Image.new('RGBA', (n, n), color + (255,)); im.putalpha(big.resize((n, n), Image.LANCZOS))
    return im

def avatar_anon(n=256):
    """Someone not known yet, as a portrait (the ready modal's opponents):
    round, a grey disc and a lighter head and shoulders on it, cut to the
    circle as a portrait is."""
    k = 4; N = n * k
    disc = Image.new('L', (N, N)); ImageDraw.Draw(disc).ellipse((0, 0, N - 1, N - 1), fill=255)
    fig = Image.new('L', (N, N)); d = ImageDraw.Draw(fig)
    d.ellipse((N * 0.34, N * 0.20, N * 0.66, N * 0.52), fill=255)                  # the head
    d.ellipse((N * 0.16, N * 0.58, N * 0.84, N * 1.20), fill=255)                  # the shoulders
    fig = ImageChops.multiply(fig, disc)
    im = Image.new('RGBA', (N, N), (48, 50, 60, 255))                             # the disc
    im.paste((92, 96, 110, 255), (0, 0), fig)                                      # the figure, lighter
    im.putalpha(disc)
    return im.resize((n, n), Image.LANCZOS)

# The lobby's map card frame (qwl_match_lobby.c), after Overwatch's, from the outside
# in (canvas units): bare room (LBF_LINE + LBF_GAP), the band in the card's
# colour, a dark line hugging the shot, the shot (its corners LBF_R round).
# Two layers: `band` white to tint, `dark` baked.
LBF_LINE, LBF_GAP, LBF_BAND, LBF_DARK, LBF_R = 1.25, 2, 3.75, 2.5, 6.5
LBF_IN = LBF_LINE + LBF_GAP + LBF_BAND + LBF_DARK      # the shot this far in (9.5)
LBF_CELL = LBF_IN + LBF_R                              # a corner's cell (16: qwl_match_lobby.c's LB_FRAME_CELL)
LBF_DARK_RGB = (14, 15, 21)

def lobby_frame(layer):
    """The frame as a nine-slice (UI_NineSlice: a corner cell each third of
    it): its rings, each a rounded rectangle less the next one in, all their
    corners about the same centre so they run parallel."""
    k = SS; C = px(LBF_CELL) * k; N = 3 * C
    o = [0, LBF_LINE, LBF_LINE + LBF_GAP, LBF_LINE + LBF_GAP + LBF_BAND, LBF_IN]   # the rings' edges, from outside
    rings = {'band': [(2, 3)], 'dark': [(3, 4)]}[layer]
    m = Image.new('L', (N, N))
    for a_, b_ in rings:
        ra, rb = px(o[a_]) * k, px(o[b_]) * k
        ring = Image.new('L', (N, N)); d = ImageDraw.Draw(ring)
        d.rounded_rectangle((ra, ra, N - 1 - ra, N - 1 - ra), C - ra, fill=255)
        d.rounded_rectangle((rb, rb, N - 1 - rb, N - 1 - rb), C - rb, fill=0)
        m = ImageChops.lighter(m, ring)
    m = m.resize((N // k, N // k), Image.LANCZOS)
    im = Image.new('RGBA', m.size, LBF_DARK_RGB + (255,) if layer == 'dark' else (255, 255, 255, 255)); im.putalpha(m)
    return im

def light_band():
    """A band of PLAY's arrival light (qwl_page_play.c, after Overwatch's),
    white to tint and add: a soft tapered streak — fading in from its top and
    out toward its foot, narrowing toward both ends, soft at its sides — so
    no band ends square."""
    import numpy as np
    W, H = 64, 256
    X, Y = np.meshgrid((np.arange(W) + 0.5) / W - 0.5, (np.arange(H) + 0.5) / H)
    def smooth(v):
        v = np.clip(v, 0, 1); return v * v * (3 - 2 * v)
    down = smooth(Y / 0.3) * smooth((1 - Y) / 0.45)        # in from the top, out toward the foot
    width = 0.12 + 0.2 * np.sqrt(np.sin(np.pi * Y))        # narrowing toward both ends
    across = np.exp(-(X / width) ** 2)
    return _white(Image.fromarray((np.clip(across * down, 0, 1) * 255).astype(np.uint8), 'L'))

def spin_blades(n=256, blades=3, arc=70, stroke=0.13):
    """PLAY's queue spinner, its outer part (qwl_menu_shell.c), white to tint:
    `blades` thick arcs of `arc` degrees spaced evenly round a circle, their
    ends round; turned as it spins."""
    k = 4; N = n * k; w = N * stroke
    big = Image.new('L', (N, N)); d = ImageDraw.Draw(big)
    c, r = N / 2, N / 2 - w / 2 - k
    for i in range(blades):
        a0 = -90 + i * 360 / blades
        d.arc((c - r - w / 2, c - r - w / 2, c + r + w / 2, c + r + w / 2), a0, a0 + arc, fill=255, width=int(w))
        for t in (a0, a0 + arc):   # the round ends
            x, y = c + r * math.cos(math.radians(t)), c + r * math.sin(math.radians(t))
            d.ellipse((x - w / 2, y - w / 2, x + w / 2, y + w / 2), fill=255)
    return _white(big.resize((n, n), Image.LANCZOS))

def spin_tri(n=256, stroke=0.09):
    """...its inner part: an upright triangle's outline (the room's facet),
    centred on the box, its corners softened; turned the other way."""
    k = 4; N = n * k; w = N * stroke
    big = Image.new('L', (N, N)); d = ImageDraw.Draw(big)
    c, r = N / 2, N * 0.36
    pts = [(c + r * math.cos(math.radians(-90 + 120 * i)), c + r * math.sin(math.radians(-90 + 120 * i))) for i in range(3)]
    d.line(pts + [pts[0]], fill=255, width=int(w), joint='curve')
    for x, y in pts:
        d.ellipse((x - w / 2, y - w / 2, x + w / 2, y + w / 2), fill=255)
    return _white(big.resize((n, n), Image.LANCZOS))

def ring_soft(n=256, radius=0.42, width=0.035):
    """A soft ring (a circle's edge of light, blurred both ways), white to
    add: the spinner's light going out across PLAY (qwl_menu_shell.c)."""
    import numpy as np
    X, Y = np.meshgrid((np.arange(n) + 0.5) / n - 0.5, (np.arange(n) + 0.5) / n - 0.5)
    rr = np.sqrt(X * X + Y * Y)
    a = np.exp(-((rr - radius) / width) ** 2)
    return _white(Image.fromarray((np.clip(a, 0, 1) * 255).astype(np.uint8), 'L'))

def caret_down():
    """A dropdown's solid chevron (Overwatch's): a thick V, flat at its ends,
    twice as wide as tall. White, for tinting."""
    W, H = 96, 48
    return _white(_ss_mask((W, H), lambda d, k: d.polygon([(x * k, y * k) for x, y in
                  [(0, 0), (W / 2, H * 0.6), (W, 0), (W, H * 0.4), (W / 2, H), (0, H * 0.4)]], fill=255)))

def chevron_down():
    S = 64 * SS; im = Image.new('L', (S, S)); d = ImageDraw.Draw(im)
    d.line([(S * 0.22, S * 0.38), (S * 0.5, S * 0.66), (S * 0.78, S * 0.38)], fill=255, width=int(S * 0.11), joint='curve')
    out = Image.new('RGBA', (64, 64), (255, 255, 255, 255)); out.putalpha(im.resize((64, 64), Image.LANCZOS))
    return out

def frame_still(src, size=256):
    """A frame's poster (its ring with a transparent middle) for shop tiles."""
    im = Image.open(src).convert('RGBA')
    return im if im.size == (size, size) else im.resize((size, size), Image.LANCZOS)

def stream(src, aspect, radius_frac=0.0):
    """An animation for qwl_stream.c: the website's own AVIF, as it is (the
    client decodes it, AV1 over dav1d), with the shape it's shown in — cut
    to `aspect` (w / h) from the middle, its corners rounded by radius_frac
    of its width — for streams.txt (main() writes both)."""
    return ('stream', src, {'aspect': aspect, 'radius': radius_frac})

def ui_cursor():
    """The QWLeague screen's own pointer (drawn by the UI in real pixels; the
    engine's line cursor is hidden while it's up): a white arrow with a dark
    rim and a soft drop shadow, tip at the image's top-left."""
    S = 64; k = 8; W = S * k
    pts = [(0.06, 0.04), (0.06, 0.80), (0.25, 0.62), (0.38, 0.92), (0.50, 0.86), (0.38, 0.57), (0.64, 0.57)]
    poly = [(x * W, y * W) for x, y in pts]
    shadow = Image.new('L', (W, W)); ImageDraw.Draw(shadow).polygon([(x + 0.03 * W, y + 0.04 * W) for x, y in poly], fill=150)
    shadow = shadow.filter(ImageFilter.GaussianBlur(0.03 * W))
    rim = Image.new('L', (W, W)); ImageDraw.Draw(rim).polygon(poly, fill=255)
    rim = rim.filter(ImageFilter.MaxFilter(int(0.06 * W) | 1))
    body = Image.new('L', (W, W)); ImageDraw.Draw(body).polygon(poly, fill=255)
    im = Image.new('RGBA', (W, W), (0, 0, 0, 0))
    im.paste((0, 0, 0, 255), (0, 0), shadow)
    im.paste((14, 14, 18, 255), (0, 0), rim)
    im.paste((255, 255, 255, 255), (0, 0), body)
    return im.resize((S * 2, S * 2), Image.LANCZOS)

# ---------------------------------------------------------------- clan art
# White, alpha-only layers the UI tints with a clan's kit colours
# (UI_PicTint), all baked with the rounded corners of the shape they fill so
# nothing pokes out past the frame. Clan hero: 1500 x 290 canvas units, 16 radius.
HERO = (1500, 290)


def _white(alpha):
    im = Image.new('RGBA', alpha.size, (255, 255, 255, 0)); im.putalpha(alpha); return im

def edge_glare():
    """A screen edge's glare (the lobby's sides, in their team's colour), white
    to tint and add, as at the left edge: a thin bright line along the edge,
    light pooling off it and falling away inward, strongest about the
    middle, dying toward the top and foot."""
    import numpy as np
    W, H = 128, 256
    X, Y = np.meshgrid((np.arange(W) + 0.5) / W, (np.arange(H) + 0.5) / H)
    down = np.exp(-((Y - 0.5) / 0.32) ** 2)                      # strongest about the middle
    pool = 0.55 * np.exp(-X / 0.22) + 0.35 * np.exp(-X / 0.05)   # falling away inward, a hot band at the edge
    line = np.exp(-(X / 0.012) ** 2)                              # the line itself
    v = np.clip((pool + line) * (0.25 + 0.75 * down), 0, 1)
    return _white(Image.fromarray((v * 255).astype(np.uint8), 'L'))

def edge_beam():
    """One of the beams reaching in off a screen edge (the lobby's sides,
    after the hex frames' pillars), white to tint and add, as off the left
    edge: hot where it leaves the edge, thinning and fading as it reaches in,
    soft above and below."""
    import numpy as np
    W, H = 256, 48
    X, Y = np.meshgrid((np.arange(W) + 0.5) / W, (np.arange(H) + 0.5) / H - 0.5)
    width = 0.6 * (1 - 0.3 * X)                                   # thinning a little as it reaches in (its end rounded, not a point)
    v = np.exp(-(Y / (width * 0.6)) ** 2) * (1 - X) ** 1.6 * (0.7 + 0.3 * np.exp(-X / 0.08))
    return _white(Image.fromarray((np.clip(v, 0, 1) * 255).astype(np.uint8), 'L'))

def vs_mark():
    """VS, in the screen's own style (the lobby's title: SAIRA, its numbers in
    the accent): the display face, upright, flat in the accent — no shading,
    no outline. The light round it is added on the screen. Coloured as it is."""
    from PIL import ImageFont
    font = ImageFont.truetype(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'fonts', 'SairaCondensed-ExtraBold.ttf'), 380)
    W, H, k = 640, 420, SS
    m = Image.new('L', (W * k, H * k))
    f = ImageFont.truetype(font.path, 380 * k)
    ImageDraw.Draw(m).text((W * k / 2, H * k / 2), 'VS', font=f, fill=255, anchor='mm')
    m = m.resize((W, H), Image.LANCZOS)
    im = Image.new('RGBA', (W, H), ACCENT + (255,)); im.putalpha(m)
    return im

def fuse_flare():
    """A fuse's burning end, white to tint and add: a hot core, a soft halo,
    rays — two long ones along the bar, a few short ones across."""
    import numpy as np
    N = 192
    X, Y = np.meshgrid(np.arange(N) + 0.5 - N / 2, np.arange(N) + 0.5 - N / 2)
    r = np.hypot(X, Y) / (N / 2); a = np.arctan2(Y, X)
    core = np.exp(-(r / 0.07) ** 2)
    halo = 0.45 * np.exp(-(r / 0.28) ** 2)
    rays = np.zeros_like(r)
    for ang, length, width in ((0, 1.0, 0.025), (np.pi, 1.0, 0.025), (np.pi / 2, 0.55, 0.02), (-np.pi / 2, 0.55, 0.02),
                               (0.7, 0.4, 0.015), (2.4, 0.4, 0.015), (-0.8, 0.35, 0.015), (-2.3, 0.45, 0.015)):
        along = r * np.cos(a - ang); across = np.abs(r * np.sin(a - ang))
        rays += np.where(along > 0, np.exp(-(across / width) ** 2) * np.clip(1 - along / length, 0, 1) ** 1.5, 0)
    v = np.clip(core + halo + 0.8 * rays, 0, 1)
    return _white(Image.fromarray((v * 255).astype(np.uint8), 'L'))


def play_icon():
    im = Image.new('RGBA', (64, 64))
    ImageDraw.Draw(im).polygon([(16, 8), (56, 32), (16, 56)], fill=(255, 255, 255, 255))
    return im

def copy(path):
    return Image.open(path).convert('RGBA')


def ach_badge(path, dark=28, sliver=0.012):
    """An achievement's badge as the web has it, the black some have outside
    a rounded frame cleared, so the panel behind shows there: from each corner
    in, while it stays this dark (a channel at most `dark`), when that's no
    more than a frame's corner leaves (`sliver` of the badge). A badge that
    fills its square stops at once; one on a black ground of its own (more
    than a sliver) is left as it is."""
    im = copy(path)
    px = im.load()
    w, h = im.size
    for corner in ((0, 0), (w - 1, 0), (0, h - 1), (w - 1, h - 1)):
        seen, todo, patch = set(), [corner], []
        while todo and len(patch) <= sliver * w * h:
            x, y = todo.pop()
            if (x, y) in seen or not (0 <= x < w and 0 <= y < h):
                continue
            seen.add((x, y))
            if max(px[x, y][:3]) > dark:
                continue
            patch.append((x, y))
            todo += [(x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)]
        if len(patch) <= sliver * w * h:
            for x, y in patch:
                px[x, y] = px[x, y][:3] + (0,)
    return im


# ---------------------------------------------------------------- clips, profile tabs

def clip_thumb(src, size=(640, 360), r=26, all_corners=False):
    """A clip card's top: the map's art lifted out of the dark under the web's
    accent glow (ProfileClips.svelte), top corners rounded to the card's
    (all_corners: every one; r=0: none)."""
    w, h = size
    base = Image.new('RGBA', size, (15, 16, 21, 255))
    if src:
        art = cover(Image.open(src).convert('RGB'), size).convert('RGBA')
        art.putalpha(int(255 * 0.55))
        base.alpha_composite(art)
    glow = radial((240, 180), ACCENT, 120, 2.2).resize((int(w * 1.2), int(h * 0.9)), Image.LANCZOS)
    base.alpha_composite(glow, (int(w * 0.85 - glow.width / 2), int(-glow.height / 2)))
    base.alpha_composite(vramp(w, h, lambda t: 255 * (0.2 + 0.72 * t * t), BG))
    mask = rounded_mask((w, h), r) if all_corners else rounded_mask((w, h + r * 2), r).crop((0, 0, w, h))
    base.putalpha(ImageChops.multiply(base.getchannel('A'), mask))
    return base


def map_shot(src, size=(1280, 720)):
    """A map as a "screenshot": its art at 16:9, square cornered (the code
    cover-crops it to any tile), full bright at the top, a light shade toward
    its foot. A scoreboard drawn over it darkens it for itself (Draw_MapShot):
    darkened here too, every other use of it went near black."""
    w, h = size
    base = Image.new('RGBA', size, (11, 12, 15, 255))
    if src:
        base.alpha_composite(cover(Image.open(src).convert('RGB'), size).convert('RGBA'))
    base.alpha_composite(vramp(w, h, lambda t: 255 * 0.3 * t * t, (0, 0, 0)))
    return base


def map_card(src, size=(640, 360), r=9):
    """A map at the top of a card (a clip's): its art at 16:9 full bright, a
    little shade toward its foot for the badges, its top corners rounded
    (anti-aliased) to the card's soft corner at the card's usual width: the
    engine can only clip square, which at this size can't round a corner."""
    w, h = size
    base = map_shot(src, size)
    mask = rounded_mask((w, h + r * 2), r).crop((0, 0, w, h))
    base.putalpha(ImageChops.multiply(base.getchannel('A'), mask))
    return base

# ---------------------------------------------------------------- trophy room
# The profile's RELICS (src/qwleague/pages/qwl_page_profile_relics.c): each
# relic hung in a column of its own light over the ground.

def relic_shaft():
    """The column a relic hangs in (white, tinted, added): a bright core in a
    soft glow, strongest at the middle, fading out toward top and foot."""
    import numpy as np
    W, H = 128, 512
    X, Y = np.meshgrid((np.arange(W) + 0.5) / W - 0.5, (np.arange(H) + 0.5) / H - 0.5)
    along = np.clip(1 - np.abs(Y) / 0.5, 0, 1) ** 1.2
    a = along * (np.exp(-(X / 0.08) ** 2) * 0.5 + np.exp(-(X / 0.22) ** 2) * 0.5)
    return Image.fromarray(np.dstack([np.full((H, W, 3), 255.0), np.clip(a, 0, 1) * 255]).astype(np.uint8), 'RGBA')

# ---------------------------------------------------------------- play
# The ground's cells (src/qwleague/screen/qwl_ground.c): after Overwatch's
# menu room, flat triangles, each one tinted a tone of its own at run time.
def facet(w=1024):
    """One of the ground's cells (qwl_ground.c) and PLAY's searching facets
    (qwl_menu_shell.c), white to tint: an equilateral triangle filling its
    rect, apex up (flipped for the ones pointing down). Large: a ground cell is
    half a screen's height across, and stretched its edges would blur."""
    h = round(w * 0.866)
    m = poly_mask((w, h), [(w / 2, 0), (w, h), (0, h)])
    return Image.merge('RGBA', (*[Image.new('L', (w, h), 255)] * 3, m))

# PLAY's lit stage (qwl_ground.c Draw_Stage): its small cells' edges soft, as
# though seen through haze. The triangle a FACET_SOFT_PAD of its width in
# from each side of the picture (the blur needs room), drawn that much larger.
FACET_SOFT_PAD = 0.12

def facet_soft(w=512):
    """One of the stage's cells, white to tint: an equilateral triangle, apex
    up (flipped for the ones pointing down), its edges blurred."""
    h = round(w * 0.866); p = round(w * FACET_SOFT_PAD)
    W, H = w + 2 * p, h + 2 * p
    m = poly_mask((W, H), [(p + w / 2, p), (p + w, p + h), (p, p + h)]).filter(ImageFilter.GaussianBlur(w * 0.045))
    return Image.merge('RGBA', (*[Image.new('L', (W, H), 255)] * 3, m))

def diamond(outline=False, size=64):
    """A tier pip (MasteryCard): a rotated square, filled or as a 2px outline,
    white for UI_PicTint, with room for its glow."""
    c = size / 2; r = size * 0.28
    pts = [(c, c - r), (c + r, c), (c, c + r), (c - r, c)]
    m = poly_mask((size, size), pts)
    if outline:
        r2 = r - size * 0.09
        inner = poly_mask((size, size), [(c, c - r2), (c + r2, c), (c, c + r2), (c - r2, c)])
        m = ImageChops.subtract(m, inner)
    glow = m.filter(ImageFilter.GaussianBlur(size * 0.08)).point(lambda v: int(v * 0.55))
    a = ImageChops.lighter(m, glow)
    return Image.merge('RGBA', (*[Image.new('L', (size, size), 255)] * 3, a))

def relic_beam(size=(256, 512)):
    """A soft column of light rising from a plinth (white)."""
    w, h = size
    im = Image.new('RGBA', size)
    px_ = im.load()
    for y in range(h):
        fy = (y / (h - 1)) ** 1.6
        for x in range(w):
            fx = max(0.0, 1 - abs(x - w / 2) / (w / 2)) ** 2.2
            px_[x, y] = (255, 255, 255, int(255 * 0.55 * fx * fy))
    return im


def ring_arc(cell=192, frames=101, cols=11):
    """The win-rate gauge as a sprite: frame i = i% of a ring, drawn clockwise
    from 12 o'clock with round caps, accent fading to accent-hot along the
    sweep, a soft bloom under it and the dim track beneath (one frame per
    percent: the UI picks the frame, so the arc is always a clean shape)."""
    rows = (frames + cols - 1) // cols
    sheet = Image.new('RGBA', (cols * cell, rows * cell))
    k = 4; big = cell * k; c = big / 2; r = big * 0.40; wdt = big * 0.075
    hot = (255, 120, 80)
    for i in range(frames):
        im = Image.new('RGBA', (big, big)); d = ImageDraw.Draw(im)
        bb = (c - r, c - r, c + r, c + r)
        d.ellipse(bb, outline=(255, 255, 255, 22), width=int(wdt))
        arc = Image.new('RGBA', (big, big)); a = ImageDraw.Draw(arc)
        sweep = 360 * i / 100
        steps = max(1, int(sweep * 2))
        for j in range(steps):
            t0 = -90 + sweep * j / steps; t1 = -90 + sweep * (j + 1) / steps + 0.6
            col = lerp(ACCENT, hot, j / max(1, steps - 1))
            a.arc(bb, t0, min(t1, -90 + sweep), fill=col + (255,), width=int(wdt))
        if i:
            for ang, col in (((-90, ACCENT), (-90 + sweep, hot)) if i < frames - 1 else ()):
                x = c + (r - wdt / 2) * math.cos(math.radians(ang)); y = c + (r - wdt / 2) * math.sin(math.radians(ang))
                a.ellipse((x - wdt / 2, y - wdt / 2, x + wdt / 2, y + wdt / 2), fill=col + (255,))
            glow = arc.filter(ImageFilter.GaussianBlur(wdt * 0.9))
            glow.putalpha(glow.getchannel('A').point(lambda v: int(v * 0.55)))
            im.alpha_composite(glow)
            im.alpha_composite(arc)
        sheet.alpha_composite(im.resize((cell, cell), Image.LANCZOS), ((i % cols) * cell, (i // cols) * cell))
    return sheet


def mono_stage(src, size, fade_top=0.18, fade_bottom=0.42, r=0):
    """Key art as greyscale light (white where it glows), for UI_PicTint: each
    event lights it in its own colour. Faded to nothing at top and bottom so
    the band melts into the page."""
    w, h = size
    im = Image.open(src).convert('RGB')
    s_ = max(w / im.width, h / im.height)
    im = im.resize((round(im.width * s_), round(im.height * s_)), Image.LANCZOS)
    x = (im.width - w) // 2; y = (im.height - h) // 2
    im = im.crop((x, y, x + w, y + h))
    lum = im.convert('L').point(lambda v: int(min(255, (v / 255.0) ** 0.8 * 255 * 1.35)))
    out = Image.merge('RGBA', (lum, lum, lum, Image.new('L', size, 255)))
    ramp = vramp(w, h, lambda t: 255 * min(1.0, t / fade_top if fade_top else 1.0, (1 - t) / fade_bottom if fade_bottom else 1.0), (0, 0, 0)).getchannel('A')
    a = ramp
    if r: a = ImageChops.multiply(a, rounded_mask(size, r))
    out.putalpha(a)
    return out

# A clan's banner: a gonfalon hung from a gilt crossbar by loops, its tail
# cut swallowtail. Layers, all but the bar white for tinting: the cloth (the
# shirt), four heraldic charges clipped to it (the pants), its folds (dark)
# and sheen (light), the gilt trim, the shadow it casts. 2:3.
BANNER_SIZE = (256, 384)

def banner_cloth_pts(w, h, k=1, inset=0.0):
    """The cloth's outline: straight sides down from under the bar, the tail
    cut into two points. `inset` (of w) pulls it in, for the trim's inner edge
    (the sharp tips and the notch move further)."""
    d = w * inset
    top, tip, notch = h * 0.085, h * 0.975, h * 0.80
    pts = [(w * 0.12 + d, top + d), (w * 0.88 - d, top + d), (w * 0.88 - d, tip - d * 2.4),
           (w * 0.5, notch - d * 1.3), (w * 0.12 + d, tip - d * 2.4)]
    return [(x * k, y * k) for x, y in pts]

def banner_layer(kind, size=BANNER_SIZE):
    w, h = size
    def white(a): return Image.merge('RGBA', (*[Image.new('L', size, 255)] * 3, a))
    def loops(d, k):
        # the cloth's loops round the bar
        for fx in (0.2, 0.4, 0.6, 0.8):
            d.rounded_rectangle(((fx - 0.045) * w * k, h * 0.025 * k, (fx + 0.045) * w * k, h * 0.10 * k), w * 0.03 * k, fill=255)
    cloth = _ss_mask(size, lambda d, k: (d.polygon(banner_cloth_pts(w, h, k), fill=255), loops(d, k)))
    if kind == 'cloth': return white(cloth)
    if kind == 'shadow':
        sh = cloth.filter(ImageFilter.GaussianBlur(w * 0.05)).point(lambda v: int(v * 0.8))
        return Image.merge('RGBA', (*[Image.new('L', size, 0)] * 3, sh))
    if kind == 'trim':
        inner = _ss_mask(size, lambda d, k: d.polygon(banner_cloth_pts(w, h, k, 0.045), fill=255))
        return white(ImageChops.subtract(cloth, inner))
    if kind in ('folds', 'sheen'):
        # hanging cloth: soft vertical folds, deeper toward the tail; the loops
        # and the top edge in the bar's shadow
        a = Image.new('L', size); p = a.load()
        for y in range(h):
            v = y / h
            for x in range(w):
                u = (x / w - 0.12) / 0.76
                f = math.sin(u * math.pi * 3.0 + 0.4 + v * 0.8)
                if kind == 'folds':
                    edge = max(0.0, abs(u - 0.5) * 2 - 0.7) / 0.3
                    val = 0.42 * max(0.0, -f) ** 1.5 * (0.5 + 0.7 * v) + 0.45 * edge ** 2 + (0.5 if v < 0.115 else 0.0)
                else:
                    val = 0.5 * max(0.0, f) ** 3 * (1.1 - v)
                p[x, y] = int(255 * min(1.0, val))
        a = ImageChops.multiply(a, cloth)
        if kind == 'folds': return Image.merge('RGBA', (*[Image.new('L', size, 0)] * 3, a))
        return white(a)
    if kind == 'bar':
        # the gilt crossbar and its finials, in colour (drawn as is)
        im = Image.new('RGBA', size, (0, 0, 0, 0))
        bar = _ss_mask(size, lambda d, k: (d.rounded_rectangle((w * 0.05 * k, h * 0.045 * k, w * 0.95 * k, h * 0.075 * k), h * 0.015 * k, fill=255),
                                          d.ellipse((0, h * 0.033 * k, w * 0.085 * k, h * 0.087 * k), fill=255),
                                          d.ellipse(((w - w * 0.085) * k, h * 0.033 * k, w * k, h * 0.087 * k), fill=255)))
        gold = vgrad(w, h, [(0.0, (255, 236, 170)), (0.05, (242, 200, 122)), (0.075, (150, 104, 44)), (0.09, (110, 74, 30)), (1.0, (110, 74, 30))])
        gold.putalpha(bar)
        sh = bar.filter(ImageFilter.GaussianBlur(w * 0.02)).point(lambda v: int(v * 0.7))
        im = Image.merge('RGBA', (*[Image.new('L', size, 0)] * 3, sh))
        return Image.alpha_composite(im, gold)
    pats = {
        'pat0': lambda d, k: d.polygon([(0, h * 0.62 * k), (w / 2 * k, h * 0.38 * k), (w * k, h * 0.62 * k), (w * k, h * 0.76 * k), (w / 2 * k, h * 0.52 * k), (0, h * 0.76 * k)], fill=255),   # chevron
        'pat1': lambda d, k: d.rectangle((w * 0.39 * k, 0, w * 0.61 * k, h * k), fill=255),                                                   # pale
        'pat2': lambda d, k: d.polygon([(0, h * 0.2 * k), (w * 0.18 * k, h * 0.085 * k), (w * k, h * 0.68 * k), (w * k, h * 0.92 * k)], fill=255),   # bend
        'pat3': lambda d, k: (d.rectangle((0, h * 0.085 * k, w / 2 * k, h * 0.42 * k), fill=255), d.rectangle((w / 2 * k, h * 0.42 * k, w * k, h * k), fill=255)),   # quarterly
    }
    return white(ImageChops.multiply(_ss_mask(size, pats[kind]), cloth))


def color_stage(src, size, dim=0.42, center_dim=0.55, fade_top=0.16, fade_bottom=0.45, r=0, focus_x=0.5):
    """Full-colour key art for a band: dimmed, a little desaturated, darker
    still in a soft oval round the middle (where the title sits), vignetted,
    faded to nothing at top and bottom so it melts into the page."""
    from PIL import ImageEnhance
    w, h = size
    im = Image.open(src).convert('RGB')
    s_ = max(w / im.width, h / im.height)
    im = im.resize((round(im.width * s_), round(im.height * s_)), Image.LANCZOS)
    x = int((im.width - w) * focus_x); y = (im.height - h) // 2
    im = im.crop((x, y, x + w, y + h))
    im = ImageEnhance.Color(im).enhance(0.82)
    im = ImageEnhance.Brightness(im).enhance(dim).convert('RGBA')
    # the title's quiet: an oval of extra dark round the centre, and the edges pulled in
    sw, sh = max(1, w // 8), max(1, h // 8)
    m = Image.new('L', (sw, sh)); mp = m.load()
    for yy in range(sh):
        for xx in range(sw):
            dc = math.hypot((xx - sw / 2) / (sw * 0.36), (yy - sh * 0.42) / (sh * 0.42))
            de = math.hypot((xx - sw / 2) / (sw / 2), (yy - sh / 2) / (sh / 2))
            a = center_dim * max(0.0, 1 - dc) ** 1.2 + 0.55 * min(1.0, max(0.0, de - 0.75) / 0.5)
            mp[xx, yy] = int(255 * min(1.0, a))
    dark = Image.new('RGBA', (w, h), BG + (255,)); dark.putalpha(m.resize((w, h), Image.LANCZOS))
    im.alpha_composite(dark)
    a = vramp(w, h, lambda t: 255 * min(1.0, t / fade_top if fade_top else 1.0, (1 - t) / fade_bottom if fade_bottom else 1.0), (0, 0, 0)).getchannel('A')
    if r: a = ImageChops.multiply(a, rounded_mask(size, r))
    im.putalpha(a)
    return im


def honeycomb(size, r, seed, field, line=1.6):
    """A honeycomb (flat-top hexes, radius r) as an alpha mask: outlines, the
    odd cell filled. field(x, y) says how each cell shows: None for not at
    all, else (fade, drop) — fade its strength 0..1 (None: rolled for but
    never drawn), drop None to keep it always, else the chance (0..1+) it
    falls away (so a fading edge breaks up rather than ending in a line)."""
    w, h = size
    k = 2
    rnd = random.Random(seed)
    big = Image.new('L', (w * k, h * k))
    d = ImageDraw.Draw(big)
    dx, dy = 1.5 * r, math.sqrt(3) * r
    col = 0
    x = 0.0
    while x < w + r:
        y = (dy / 2 if col % 2 else 0.0)
        while y < h + r:
            f = field(x, y)
            if f is not None and (f[1] is None or rnd.random() > f[1]) and f[0] is not None:
                fade = f[0]
                pts = [((x + r * 0.9 * math.cos(math.radians(60 * i))) * k, (y + r * 0.9 * math.sin(math.radians(60 * i))) * k) for i in range(6)]
                if rnd.random() < 0.10:
                    d.polygon(pts, fill=int(255 * 0.30 * fade))
                d.line(pts + [pts[0]], fill=int(255 * (0.45 + 0.25 * rnd.random()) * fade), width=int(line * k))
            y += dy
        x += dx
        col += 1
    return big.resize(size, Image.LANCZOS)

def _stage_poly_mesh(seed=7):
    """The season tiles' facets: (W, H, triangles, each one's shade, its
    fade at its height). A jittered grid, each cell cut corner to corner
    either way; full over the top half, then a long smooth tail to nothing
    at the foot."""
    rnd = random.Random(seed)
    W, H = px(300), px(215)
    cols, rows = 9, 7
    cw, ch = W / cols, H / rows
    pts = {(c, r): ((c + (rnd.uniform(-0.38, 0.38) if 0 < c < cols else 0)) * cw,
                    (r + (rnd.uniform(-0.38, 0.38) if 0 < r < rows else 0)) * ch)
           for c in range(cols + 1) for r in range(rows + 1)}
    def fade(y):
        u = min(1.0, max(0.0, (y / H - 0.5) / 0.5))
        return 1 - u * u * (3 - 2 * u)
    tris = []
    for c in range(cols):
        for r in range(rows):
            a, b, cc, dd = pts[c, r], pts[c + 1, r], pts[c + 1, r + 1], pts[c, r + 1]
            tris += [(a, b, cc), (a, cc, dd)] if rnd.random() < 0.5 else [(a, b, dd), (b, cc, dd)]
    shade = [rnd.uniform(0.2, 1.0) for _ in tris]
    fades = [fade(sum(p[1] for p in t) / 3) for t in tris]
    return W, H, tris, shade, fades

def _white_on(a):
    return Image.merge('RGBA', (*[Image.new('L', a.size, 255)] * 3, a))

def stage_poly():
    """The season tiles' stage pattern: the facets, each a shade of its
    own, the seams a touch brighter, fading out down it (drawn past the
    stage, into the tile). White, for tinting (a tile's colour, faintly)."""
    W, H, tris, shade, fades = _stage_poly_mesh(); k = SS
    big = Image.new('L', (W * k, H * k)); d = ImageDraw.Draw(big)
    for t, sh, f in zip(tris, shade, fades):
        d.polygon([(x * k, y * k) for x, y in t], fill=int(255 * sh * f))
    for t, f in zip(tris, fades):   # the seams
        d.line([(x * k, y * k) for x, y in t + (t[0],)], fill=int(255 * f), width=max(1, int(0.7 * SCALE * k)))
    return _white_on(big.resize((W, H), Image.LANCZOS))

FACET_COLS = 16   # stage_poly_facets' atlas: cells across

def stage_poly_facets():
    """The season tiles' facets one by one, for the ranking tile to light
    each on its own in code (qwl_page_profile_overview.c, waves crossing
    them): an atlas, a cell a facet, each cell its facet's bounding box from
    its top left (all cells the size of the largest), the facet filled
    white, its seams brighter, cut to the tile's rounded top corners as the
    pattern is. Writes src/qwleague/generated/qwl_facets.h: each cell's place
    over the pattern (fractions of it), its facet's place along the diagonal
    the waves cross (0 at the top left), and the pattern's fade at it."""
    W, H, tris, shade, fades = _stage_poly_mesh(); k = SS
    boxes = [(math.floor(min(p[0] for p in t)), math.floor(min(p[1] for p in t))) for t in tris]
    cw = max(math.ceil(max(p[0] for p in t)) - bx for t, (bx, by) in zip(tris, boxes)) + 2
    ch = max(math.ceil(max(p[1] for p in t)) - by for t, (bx, by) in zip(tris, boxes)) + 2
    corner = int(W * 0.025)
    mask = rounded_mask((W, H + corner * 2), corner).crop((0, 0, W, H))
    rows = (len(tris) + FACET_COLS - 1) // FACET_COLS
    atlas = Image.new('L', (FACET_COLS * cw, rows * ch))
    for n, (t, (bx, by)) in enumerate(zip(tris, boxes)):
        big = Image.new('L', (cw * k, ch * k)); d = ImageDraw.Draw(big)
        pts = [((x - bx) * k, (y - by) * k) for x, y in t]
        d.polygon(pts, fill=int(255 * 0.75))
        d.line(pts + [pts[0]], fill=255, width=max(1, int(0.7 * SCALE * k)))
        cell = ImageChops.multiply(big.resize((cw, ch), Image.LANCZOS), mask.crop((bx, by, bx + cw, by + ch)))
        atlas.paste(cell, ((n % FACET_COLS) * cw, (n // FACET_COLS) * ch))
    cen = [(sum(p[0] for p in t) / 3 / W, sum(p[1] for p in t) / 3 / H) for t in tris]
    diag = [(x * W / H + y) / (W / H + 1) for x, y in cen]
    write_facets(len(tris), cw / W, ch / H, W / H, [(bx / W, by / H, dg, fd) for (bx, by), dg, fd in zip(boxes, diag, fades)])
    return _white_on(atlas)

def write_facets(n, fw, fh, aspect, rows):
    """src/qwleague/generated/qwl_facets.h (the sizes, the table declared) and
    qwl_facets.c (each cell's x, y, diag, fade: data defined once, c-standard §1)."""
    gen = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'src', 'qwleague', 'generated')
    stamp = '// Generated by tools/qwl_assets.py (stage_poly_facets). Do not edit.\n'
    with open(os.path.join(gen, 'qwl_facets.h'), 'w') as f:
        f.write(stamp +
                '// The season tiles\' facets, one a cell of gfx/qwl/stage-poly-facets: where each\n'
                '// cell sits over the pattern (fractions of it), its facet along the diagonal\n'
                '// (0 the top left, 1 the bottom right), the pattern\'s fade at it.\n'
                '#ifndef QWL_FACETS_H\n#define QWL_FACETS_H\n\n'
                '#define QWL_FACETS     %d\n#define QWL_FACET_COLS %d\n#define QWL_FACET_W    %.5ff\n#define QWL_FACET_H    %.5ff\n'
                '#define QWL_FACETS_ASPECT %.5ff   // the pattern (stage-poly), width over height\n\n'
                'typedef struct { float x, y, diag, fade; } qwl_facet_t;\n\n'
                'extern const qwl_facet_t qwl_facets[QWL_FACETS];\n\n#endif\n' % (n, FACET_COLS, fw, fh, aspect))
    with open(os.path.join(gen, 'qwl_facets.c'), 'w') as f:
        f.write(stamp + '// The facets\' places: see qwl_facets.h.\n#include "qwl_facets.h"\n\n'
                'const qwl_facet_t qwl_facets[QWL_FACETS] = {\n')
        for x, y, dg, fd in rows:
            f.write('\t{ %.5ff, %.5ff, %.4ff, %.4ff },\n' % (x, y, dg, fd))
        f.write('};\n')


# The slanted ends of a tab (the schedule rows' tab rising from their foot):
# the end of a plate cut on a slant, white for tinting. slant_cap is the
# shape ('/': the top runs on past the bottom); the tab's ends are it turned
# half round and flipped top to bottom.
SLANT_SIZE = (96, 256)

def slant_cap(size=SLANT_SIZE):
    w, h = size
    im = Image.new('RGBA', size, (255, 255, 255, 0))
    im.putalpha(poly_mask(size, [(0, 0), (w, 0), (0, h)]))
    return im


# ---------------------------------------------------------------- top bar
# Overwatch-style: a flat dark band, its two wings ending straight either side
# of the PLAY tab, which stands over the band and under it by TB_TAB_OVER.
# Geometry (canvas units) is shared with Draw_TopBar (qwl_menu_shell.c) through
# qwl_menu.h's TB_* (the band TB_H tall, the tab TB_TAB_W wide, TB_TAB_H tall).
TB_H, TB_HOME_W = 56, 68   # qwl_menu.h's TB_H, the shell's TB_HOME_W
RADIUS_SOFT = 4   # qwl_ui_tokens.h's QWL_RADIUS_SOFT: a card's corner, everywhere
TB_TAB_W, TB_TAB_OVER = 260, 13   # the PLAY tab (qwl_menu.h's TB_TAB_*): over the band and under it by this
TB_TAB_H = TB_H + 2 * TB_TAB_OVER
# The box: every box's ground (QWL_HEX_BOX in qwl_ui_tokens.h, and its steps: COL_ROW_TOP,
# COL_ROW_HOT, and its edge QWL_HEX_BOX_RIM): a step over the near-black ground, edged.
BOX, BOX_TOP, BOX_HOT, BOX_RIM = (32, 33, 39), (39, 40, 46), (46, 47, 54), (54, 55, 62)

TB_BAND = [(0, (9, 9, 10)), (1, (9, 9, 10))]   # flat, no gradient: near black (QWL_HEX_NAVBAR in qwl_ui_tokens.h)

def topbar_band():
    return vgrad(16, px(TB_H), TB_BAND)

def topbar_home(hot=False):
    """Accent block at the far left, its right edge straight: flat, the
    accent (under the pointer, or home: the accent's hot shade)."""
    W, H = px(TB_HOME_W), px(TB_H)
    return Image.new('RGBA', (W, H), (ACCENT_HOT if hot else ACCENT) + (255,))

def topbar_play(hot=False, found=False):
    """The PLAY tab (found: lit, in the win's green, while a match found is
    on its way — the ready check, the lobby):
      - shape: square, its corners a card's (RADIUS_SOFT)
      - fill: lit from below (near-black accent at the top, hot accent at the
        bottom), and over it a honeycomb rising from the foot, fading and
        breaking up as it climbs, and a glow just inside the bottom rim
      - rim: even all round (a heavier foot and broken sides read as a
        bevel, the face sunk in)
      - a subtle glow radiating out from the edges"""
    W, H = px(TB_TAB_W), px(TB_TAB_H)
    outer = rounded_mask((W, H), px(RADIUS_SOFT))
    pad = px(6)
    def erode(mask, k):
        big = Image.new('L', (W + 2 * pad, H + 2 * pad)); big.paste(mask, (pad, pad))
        return big.filter(ImageFilter.MinFilter(k * 2 + 1)).crop((pad, pad, pad + W, pad + H))
    in_mid = erode(outer, max(2, int(px(1.6))))
    rim_a = ImageChops.subtract(outer, in_mid)           # one even rim all round: no break, no heavier foot (they read as a bevel, the face sunk in)

    stops = ([(0, (6, 44, 22)), (0.5, (22, 168, 84)), (0.88, (70, 236, 136)), (1, (118, 248, 172))] if found else
             [(0, (52, 8, 6)), (0.5, (196, 44, 18)), (0.88, (255, 104, 46)), (1, (255, 140, 70))] if not hot else
             [(0, (70, 12, 8)), (0.5, (220, 58, 24)), (0.88, (255, 126, 64)), (1, (255, 166, 96))])
    body = vgrad(W, H, stops)
    # the honeycomb rising from the foot: strongest along the bottom, fading
    # upward and breaking up as it goes, gone by a third of the way down
    def rising(x, y):
        v = (y / H - 0.32) / 0.68                            # 0 a third of the way down .. 1 at the foot
        if v <= 0:
            return None
        return (min(1.0, v) ** 1.4, None if v > 0.55 else (0.55 - v) / 0.55 * 1.1)
    rays = ImageChops.multiply(honeycomb((W, H), px(5.5), 11, rising, line=px(0.55)), Image.new('L', (W, H), 200))
    glow_b = vramp(W, H, lambda t: 255 * max(0.0, (t - 0.82) / 0.18) ** 2 * 0.55, (0, 0, 0)).getchannel('A')   # lit just inside the bottom rim
    light = Image.new('RGBA', (W, H), (196, 255, 220, 255) if found else (255, 214, 190, 255)); light.putalpha(ImageChops.lighter(rays, glow_b))   # the streaks, the glow under them
    body = Image.alpha_composite(body, light); body.putalpha(outer)   # under the whole shape, the rim over it: no seam where they meet

    rim_c = (176, 255, 206) if found else (255, 200, 130) if not hot else (255, 226, 176)
    rim = Image.new('RGBA', (W, H), rim_c + (255,)); rim.putalpha(rim_a)
    m = int(round(H * 0.1))                              # UI_Plate margin: 1/12 of the total height
    out = Image.new('RGBA', (W + 2 * m, H + 2 * m))
    # subtle radiance: the rim's light and the fill's colour bleeding outward
    halo = Image.new('RGBA', out.size); halo.alpha_composite(rim, (m, m))
    halo = halo.filter(ImageFilter.GaussianBlur(px(3.5)))
    aura = Image.new('RGBA', out.size); fillc = Image.new('RGBA', (W, H), (40, 220, 110, 110) if found else (255, 80, 30, 110)); fillc.putalpha(ImageChops.multiply(outer, Image.new('L', (W, H), 110)))
    aura.alpha_composite(fillc, (m, m)); aura = aura.filter(ImageFilter.GaussianBlur(px(6)))
    out = Image.alpha_composite(out, aura)
    out = Image.alpha_composite(out, halo)
    out.alpha_composite(body, (m, m)); out.alpha_composite(rim, (m, m))
    return out

def topbar_play_aura():
    """Light emitted by the PLAY tab: its own outline, blurred wide, on a big
    margin so Draw_TopBar can scale copies outward from the tab's centre. Each
    copy is softer than the spacing between copies, so together they read as
    one continuous outflow of light, not pulses."""
    margin = 46
    W, H, M = px(TB_TAB_W), px(TB_TAB_H), px(margin)
    big = Image.new('L', (W + 2 * M, H + 2 * M))
    ImageDraw.Draw(big).rounded_rectangle((M, M, M + W - 1, M + H - 1), px(RADIUS_SOFT), outline=255, width=px(5))
    big = big.filter(ImageFilter.GaussianBlur(px(11)))
    big = big.point(lambda v: min(255, v * 2))
    im = Image.new('RGBA', big.size, (255, 92, 40, 255)); im.putalpha(big)
    return im

def summary_ground():
    """The series' summary's ground, after Overwatch's rank screen (measured
    off a screenshot): near black at the top, lighter down to the middle and
    on; the sides glowing in, brightest about the middle height, the middle
    left dark. Its colours ours: black and greys, not their blue. Smooth:
    drawn stretched to the screen."""
    import numpy as np
    W, H = 512, 288
    X, Y = np.meshgrid((np.arange(W) + 0.5) / W, (np.arange(H) + 0.5) / H)
    top, mid, side = np.array([4, 4, 5]), np.array([11, 11, 12]), np.array([30, 30, 33])
    down = np.clip(Y / 0.55, 0, 1); down = down * down * (3 - 2 * down)        # dark at the top, lighter to the middle
    base = top + (mid - top) * down[..., None]
    out = np.abs(X - 0.5) * 2                                                  # 0 the middle, 1 a side
    g = out ** 2.2 * (0.55 + 0.45 * np.exp(-((Y - 0.55) / 0.42) ** 2))          # the sides' glow, brightest about the middle height
    im = base + (side - base) * g[..., None]
    return Image.fromarray(np.clip(im, 0, 255).astype(np.uint8), 'RGB').convert('RGBA')

LOGO_BIG_H = 2048   # the logo's mark as a background, this tall: drawn far past the screen's height, still crisp
LOGO_PATHS = ('path4', 'path5', 'path6', 'path7', 'path8', 'path9')   # the mark: its arrows, cap, pillars, spike (not its glows)

def _svg_path_polys(d):
    """The polygons of an SVG path made only of straight lines (M L H V Z,
    absolute and relative): each subpath its points."""
    import re
    toks = re.findall(r'[MLHVZmlhvz]|-?(?:\d+\.?\d*|\.\d+)(?:e-?\d+)?', d)
    polys, cur, x, y, cmd, i = [], [], 0.0, 0.0, 'M', 0
    def num():
        nonlocal i
        i += 1
        return float(toks[i - 1])
    while i < len(toks):
        if toks[i].isalpha():
            cmd = toks[i]; i += 1
            if cmd in 'Zz':
                if cur: polys.append(cur)
                cur = []
                continue
        rel = cmd.islower()
        c = cmd.upper()
        if c in 'ML':
            nx, ny = num(), num()
            x, y = (x + nx, y + ny) if rel else (nx, ny)
            if c == 'M' and cur: polys.append(cur); cur = []
            cur.append((x, y))
            if c == 'M': cmd = 'l' if rel else 'L'   # (more pairs after M are lines)
        elif c == 'H':
            v = num(); x = x + v if rel else v; cur.append((x, y))
        elif c == 'V':
            v = num(); y = y + v if rel else v; cur.append((x, y))
        else:
            raise ValueError('logo path: %s is not a straight line' % cmd)
    if cur: polys.append(cur)
    return polys

def logo_big(st):
    """The QWL mark (the site's static/qwl-logo-still.svg: its arrows, cap,
    pillars and spike), white on clear, LOGO_BIG_H tall: drawn huge behind
    the series' end, tinted, cut by the screen's edges."""
    import re
    svg = open(os.path.join(st, 'qwl-logo-still.svg')).read()
    k = LOGO_BIG_H / 58.0                               # (its viewBox: 52 x 58)
    W = int(round(52 * k))
    shapes = []
    for pid in LOGO_PATHS:
        m = re.search(r'id="qwl-logo-s-%s" d="([^"]+)"' % pid, svg)
        if not m: raise ValueError('logo: no %s in qwl-logo-still.svg' % pid)
        shapes += _svg_path_polys(m.group(1))
    def draw(d, s):
        for poly in shapes:
            d.polygon([(px_ * k * s, py_ * k * s) for px_, py_ in poly], fill=255)
    big = Image.new('L', (W * 2, LOGO_BIG_H * 2), 0)   # (2x, not SS: it's huge already)
    draw(ImageDraw.Draw(big), 2)
    return _white(big.resize((W, LOGO_BIG_H), Image.LANCZOS))

def whiten(path):
    """White silhouette of a logo. The source render carries a soft glow, so
    alpha is re-ramped: the halo drops out, the solid shapes stay crisp."""
    im = Image.open(path).convert('RGBA')
    a = im.getchannel('A').point(lambda v: max(0, min(255, (v - 150) * 255 // 90)))
    # the mark's black shadow wedges must not turn white: keep bright pixels only
    lum = im.convert('L').point(lambda v: max(0, min(255, (v - 40) * 255 // 60)))
    a = ImageChops.multiply(a, lum)
    im = Image.new('RGBA', im.size, (255, 255, 255, 255)); im.putalpha(a)
    return im


# ---------------------------------------------------------------- animation
# The web's living covers and frames are AVIF image sequences; the engine has
# no AVIF/WebP decoder and no video path, so they become sprite sheets here
# (PIL decodes both) and play back through UI_Anim. A builder that returns
# (image, meta) is an animation; meta lands in src/qwleague/generated/qwl_anims.h.

ATLAS_MAX = 4096        # UI pics aren't mipmapped, so the engine only clamps them to the GPU's
                        # own limit (>= 8192 on anything current); 4096 leaves headroom

def avif_timing(path):
    """(frames, fps) from an AVIF sequence's mdhd + stts boxes."""
    import struct
    b = open(path, 'rb').read(); found = {}
    def walk(off, end):
        while off + 8 <= end:
            size, typ = struct.unpack('>I4s', b[off:off + 8]); hdr = 8
            if size == 1: size = struct.unpack('>Q', b[off + 8:off + 16])[0]; hdr = 16
            if size == 0: size = end - off
            t = typ.decode('latin1')
            if t in ('moov', 'trak', 'mdia', 'minf', 'stbl'): walk(off + hdr, off + size)
            elif t in ('mdhd', 'stts'): found.setdefault(t, b[off + hdr:off + size])
            off += size
    walk(0, len(b))
    if 'stts' not in found:
        return 1, 1.0
    m = found['mdhd']
    ts = struct.unpack('>I', m[12:16])[0] if m[0] == 0 else struct.unpack('>I', m[20:24])[0]
    # every (count, delta) run, not just the first: some loops open with a
    # single frame of another length (storm: 1 + 74), which read as a still
    st = found['stts']
    runs = struct.unpack('>I', st[4:8])[0]
    total = dur = 0
    for i in range(runs):
        c, d = struct.unpack('>II', st[8 + 8 * i:16 + 8 * i])
        total += c; dur += c * d
    return total, (ts * total / dur) if dur else 1.0

VFX_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'art', 'vfx')

def vfx_names():
    """The effects tools/qwl_vfx.py has rendered (tools/art/vfx/<name>.png + .json)."""
    return sorted(f[:-5] for f in os.listdir(VFX_DIR) if f.endswith('.json')) if os.path.isdir(VFX_DIR) else []

def vfx_sheet(name):
    """A rendered effect's sheet as it is: light on black, played added (UI_BlendAdd)."""
    with open(os.path.join(VFX_DIR, name + '.json')) as f:
        meta = json.load(f)
    return Image.open(os.path.join(VFX_DIR, name + '.png')).convert('RGBA'), {'frames': meta['frames'], 'cols': meta['cols'], 'fps': meta['fps']}

def anim_pages(src, cell, fps_cap=12.0, pages=2, radius=0):
    """An animation as sprite sheets (a profile card's living cover): every
    frame decoded, cover-fit into `cell` (canvas units), spread over up to
    `pages` sheets of ATLAS_MAX, saved as
    <name>, <name>-p1, ... UI_Anim/UI_AnimBlend pick the page. Covers keep
    their native frame rate: halving it reads as choppy even blended."""
    frames, fps = avif_timing(src)
    step = 1
    while fps / step > fps_cap: step += 1
    keep = list(range(0, frames, step))
    W, H = px(cell[0]), px(cell[1])
    while (ATLAS_MAX // W) * (ATLAS_MAX // H) * pages < len(keep):
        W, H = int(W * 0.95), int(H * 0.95)
    cols, rows_pp = ATLAS_MAX // W, ATLAS_MAX // H
    cols = min(cols, len(keep)); per_page = cols * rows_pp
    im = Image.open(src)
    mask = rounded_mask((W, H), int(radius * W / cell[0])) if radius else None
    sheets = []
    for i, f in enumerate(keep):
        if i % per_page == 0:
            left = len(keep) - i
            sheets.append(Image.new('RGBA', (cols * W, ((min(left, per_page) + cols - 1) // cols) * H)))
        im.seek(f)
        fr = cover(im.convert('RGBA'), (W, H))
        if mask: fr.putalpha(ImageChops.multiply(fr.getchannel('A'), mask))
        j = i % per_page
        sheets[-1].paste(fr, ((j % cols) * W, (j // cols) * H))
    return sheets, {'frames': len(keep), 'cols': cols, 'fps': round(fps / step, 3), 'per_page': per_page if len(sheets) > 1 else 0}

# ---------------------------------------------------------------- tier aura
# The web's RankAura (frontend/src/lib/fx/rankAura.ts) for Diamond and up:
# breathing hollow halo, slow ray fan, a sheen sweeping inside the medallion's
# silhouette, rim glints, rising motes. Rotation and alpha masking aren't in
# the engine, so the fan and the sweep are baked as frame sequences.
AURA = {'diamond': 0x5c8cff, 'master': 0xa855f7, 'grandmaster': 0xee1133, 'challenger': 0x7ef0ff}
AURA_PX = 192   # sprite size for halo / rays / sheen (drawn ~2.4x the badge)

def aura_halo(hexv):
    """Hollow: dark at the centre so it lights the air around the medallion."""
    S = AURA_PX; im = Image.new('RGBA', (S, S)); p = im.load(); c = hexrgb(hexv)
    for y in range(S):
        for x in range(S):
            d = math.hypot(x - S / 2, y - S / 2) / (S / 2)
            a = max(0.0, 1 - abs(d - 0.52) / 0.48) ** 2.2 if d < 1 else 0
            p[x, y] = c + (int(255 * a),)
    return im

def aura_rays(hexv, n_rays=12, frames=72):
    """A fan of soft rays; frames rotate one ray period (360/n) so it loops."""
    S = 256; c = hexrgb(hexv); cols = 8           # sharper than the halo: rays have edges
    sheet = Image.new('RGBA', (cols * S, (frames + cols - 1) // cols * S))
    for f in range(frames):
        im = Image.new('RGBA', (S, S)); p = im.load()
        rot = (2 * math.pi / n_rays) * f / frames
        for y in range(S):
            for x in range(S):
                dx, dy = x - S / 2, y - S / 2; d = math.hypot(dx, dy) / (S / 2)
                if d > 1 or d < 0.28: continue
                ang = math.atan2(dy, dx) - rot
                beam = (0.5 + 0.5 * math.cos(ang * n_rays)) ** 6
                fade = (1 - d) ** 1.4 * min(1.0, (d - 0.28) / 0.15)
                p[x, y] = c + (int(255 * beam * fade),)
        sheet.paste(im, ((f % cols) * S, (f // cols) * S))
    return sheet, {'frames': frames, 'cols': cols, 'fps': 9.0}   # one ray period (30 deg) / 8 s: a slow, visible turn

def aura_sheen(badge_path, frames=16):
    """A specular band sweeping corner to corner, masked by the badge's own
    alpha so the light stays inside the medallion (the foil-card look)."""
    S = 128; cols = 8
    badge = Image.open(badge_path).convert('RGBA').resize((S, S), Image.LANCZOS)
    mask = badge.getchannel('A')
    sheet = Image.new('RGBA', (cols * S, (frames + cols - 1) // cols * S))
    for f in range(frames):
        t = -0.4 + 1.8 * f / (frames - 1)
        band = Image.new('L', (S, S)); bp = band.load()
        for y in range(S):
            for x in range(S):
                u = (x + y) / (2 * S)
                bp[x, y] = int(255 * max(0.0, 1 - abs(u - t) / 0.11) ** 1.5)
        a = ImageChops.multiply(band, mask)
        im = Image.new('RGBA', (S, S), (255, 255, 255, 255)); im.putalpha(a)
        sheet.paste(im, ((f % cols) * S, (f // cols) * S))
    return sheet, {'frames': frames, 'cols': cols, 'fps': 24.0}

def glint():
    """4-point star flare."""
    S = 64; im = Image.new('RGBA', (S, S)); p = im.load()
    for y in range(S):
        for x in range(S):
            dx, dy = abs(x - S / 2) / (S / 2), abs(y - S / 2) / (S / 2)
            a = max(max(0.0, 1 - dx) * max(0.0, 1 - dy * 9), max(0.0, 1 - dy) * max(0.0, 1 - dx * 9)) ** 1.5
            a = max(a, max(0.0, 1 - math.hypot(dx, dy) * 3) ** 2)
            p[x, y] = (255, 255, 255, int(255 * min(1.0, a)))
    return im

def mote(hexv):
    c = hexrgb(hexv); hot = tuple(min(255, v + 110) for v in c)
    S = 32; im = Image.new('RGBA', (S, S)); p = im.load()
    for y in range(S):
        for x in range(S):
            d = math.hypot(x - S / 2, y - S / 2) / (S / 2)
            a = max(0.0, 1 - d) ** 1.8
            p[x, y] = lerp(c, hot, max(0.0, 1 - d * 2.5)) + (int(255 * a),)
    return im

# ---------------------------------------------------------------- particle art
# White sprites for src/qwleague/ui/qwl_fx.c, tinted and (mostly) drawn as light: the
# engine adds them (UI_BlendAdd) and turns them (UI_PicSpin), so each is one
# soft, centred shape with a hot core — the colour comes from the emitter.

def fx_tri():
    """A shard: a solid triangle with softly rounded corners, uneven (the
    flakes Overwatch's frames shed)."""
    S = 64; k = SS
    pts = [(0.52, 0.10), (0.14, 0.84), (0.88, 0.70)]
    m = Image.new('L', (S * k, S * k)); d = ImageDraw.Draw(m)
    P = [(x * S * k, y * S * k) for x, y in pts]
    rr = 0.07 * S * k
    d.polygon(P, fill=255)
    d.line(P + [P[0]], fill=255, width=int(rr * 2), joint='curve')
    for x, y in P: d.ellipse((x - rr, y - rr, x + rr, y + rr), fill=255)
    m = m.filter(ImageFilter.GaussianBlur(k * 0.6)).resize((S, S), Image.LANCZOS)
    return Image.merge('RGBA', (*[Image.new('L', (S, S), 255)] * 3, m))

# ---------------------------------------------------------------- hex frames
# Animated portrait frames after Overwatch's hero-level frames, traced off a
# 4K capture of its 80 (the neon by colour mask over 40 frames). A pointy-top
# hexagon, its corners well rounded: a thin peach rim; a band that is a dark
# window with red glass drifting in it; one neon line round the portrait.
# The neon isn't an inset of the outline: its inner edge is its own hexagon
# (sides at 0.729 apothems, points at 0.899) and only its outer edge steps,
# thick (0.077) and thin (0.032) by turns. src/qwleague/screen/qwl_frames.c composes the
# layers: the opaque body (still) and the living loops (hexlive-*).
# Units: the frame box is 1 wide; the hexagon's circumradius is HF_R of it;
# shapes below are in apothems (a) about the centre, y down.
HF_PX = 512
HF_R = 0.46
HF_A = HF_R * 0.866025
HF_NEON_IN = [(0, -0.899), (0.729, -0.445), (0.729, 0.445), (0, 0.899), (-0.729, 0.445), (-0.729, -0.445)]
HF_THICK, HF_THIN = 0.077, 0.032
# along each edge (vertex i to i+1, from the top clockwise): where it runs
# thick, as (from, to) along it; thin elsewhere
HF_NEON_THICK = [(0.35, 1.0), (0.0, 0.72), (0.3, 1.0), (0.0, 0.7), (0.28, 1.0), (0.0, 0.65)]
HEXFRAME = {
    'overload': dict(rim=(0xe2c4a4, 0xc8a080, 0x5a2018), band=(0x140000, 0x2c0002), neon=0xd00a14,
                     glass=0xc0101c, streak=0xff5060, haze=0xa0101e, seed=80,
                     pillar=0xa8060e, pillar_dim=0x60030a, pillar_bar=0xd0101a),
    'molten':   dict(rim=(0xfff2a8, 0xfee160, 0xb07020), band=(0x1c0a02, 0x3a1a04), neon=0xfdc63c,
                     glass=0xe07a1c, streak=0xffd890, haze=0xff9040, seed=60,
                     pillar=0xff9a2c, pillar_dim=0xb05a10, pillar_bar=0xfff0c0),
}

def _hex_sdf(X, Y, a):
    """Signed distance to a pointy-top hexagon of apothem a (negative inside)."""
    import numpy as np
    kx, ky, kz = -0.866025404, 0.5, 0.577350269
    px, py = np.abs(Y), np.abs(X)                 # flat sides left and right
    d = np.minimum(kx * px + ky * py, 0)
    px = px - 2 * d * kx; py = py - 2 * d * ky
    px = px - np.clip(px, -kz * a, kz * a); py = py - a
    return np.hypot(px, py) * np.sign(py)

def _hf_grid(S, span=1.0):
    import numpy as np
    v = ((np.arange(S) + 0.5) / S - 0.5) * span
    return np.meshgrid(v, v)

def _hf_shape(X, Y):
    """The frame's regions at grid points (box units): a dict of the outer
    distance (apothems, + outside), the depth in from the outline, the
    neon's coverage, inside-the-neon, and the band window's coverage —
    coverages anti-aliased over a pixel `px` (apothems)."""
    import numpy as np
    A, B = X / HF_A, Y / HF_A
    px = (X[0, 1] - X[0, 0]) / HF_A
    rr = 0.14
    d = _hex_sdf(A, B, 1 - rr) - rr                            # the outline, corners well rounded
    # the neon's inner hexagon: distance outside it (0 inside), the nearest
    # edge and how far along it
    P = HF_NEON_IN; n = len(P)
    best = np.full(A.shape, 9.0); along = np.zeros(A.shape); edge = np.zeros(A.shape, int)
    inside = np.ones(A.shape, bool)
    for i in range(n):
        (x0, y0), (x1, y1) = P[i], P[(i + 1) % n]
        ex, ey = x1 - x0, y1 - y0; L2 = ex * ex + ey * ey
        s = np.clip(((A - x0) * ex + (B - y0) * ey) / L2, 0, 1)
        dist = np.hypot(A - (x0 + s * ex), B - (y0 + s * ey))
        inside &= (ex * (B - y0) - ey * (A - x0)) >= 0          # clockwise in y-down: inside is to the right
        pick = dist < best
        best = np.where(pick, dist, best); along = np.where(pick, s, along); edge = np.where(pick, i, edge)
    out = np.where(inside, 0.0, best)
    thick = np.full(A.shape, HF_THIN)
    for i, (s0, s1) in enumerate(HF_NEON_THICK):
        on = np.clip(np.minimum(along - s0, s1 - along) / 0.03 + 0.5, 0, 1)   # a short chamfer between
        thick = np.where(edge == i, HF_THIN + (HF_THICK - HF_THIN) * on, thick)
    cov = lambda v: np.clip(0.5 + v / px, 0, 1)
    body = cov(-d)                                             # inside the outline
    hole = np.clip(0.5 + np.where(inside, best, -best) / px, 0, 1)    # inside the neon's inner edge
    neon = np.clip(0.5 + (thick - out) / px, 0, 1) * (1 - hole)
    rim = cov(0.03 + d)                                        # the outline's first 0.03 in
    band = body * (1 - rim) * (1 - neon) * (1 - hole) * cov(-(0.036 + d))
    return dict(d=d, depth=-d, neon=neon, hole=hole, rim=rim * body, band=band, body=body, A=A, B=B, nd=out - thick)

def _cells(X, Y, seed, n, w):
    """Voronoi cells of n scattered points: (edge lines, each cell's random
    0..1, its neighbour's, distance to the nearest point)."""
    import numpy as np
    rng = np.random.default_rng(seed)
    pts = rng.uniform(-0.5, 0.5, (n, 2)) * (np.abs(X).max() * 2)
    val = rng.uniform(0, 1, n)
    dist = np.stack([np.hypot(X - px_, Y - py_) for px_, py_ in pts])
    order = np.argsort(dist, axis=0)
    d0 = np.take_along_axis(dist, order[:1], 0)[0]; d1 = np.take_along_axis(dist, order[1:2], 0)[0]
    return np.exp(-((d1 - d0) / w) ** 2), val[order[0]], val[order[1]], d0

def _rgba_from(rgb, alpha):
    import numpy as np
    return Image.fromarray(np.dstack([np.clip(rgb, 0, 255), np.clip(alpha, 0, 1) * 255]).astype(np.uint8), 'RGBA')

def hexframe_body(style):
    """The frame, opaque round the portrait: rim, the band's dark ground,
    the neon line (one, flat, crisp)."""
    import numpy as np
    st = HEXFRAME[style]; S = HF_PX
    X, Y = _hf_grid(S)
    g = _hf_shape(X, Y)
    c = lambda h: np.array(hexrgb(h), dtype=float)
    dep = g['depth']
    rim = np.dstack([np.interp(dep, [0, 0.02, 0.03, 0.036], [hexrgb(h)[ch] for h in (st['rim'][0], st['rim'][1], st['rim'][2], st['band'][1])]) for ch in range(3)])
    # the band: darkest by the neon, a little lighter toward the rim, lit from above
    k = np.clip((dep - 0.036) / 0.15, 0, 1)
    ground = c(st['band'][1]) + (c(st['band'][0]) - c(st['band'][1])) * k[..., None]
    ground = ground * (1 + 0.25 * np.clip(-g['B'], -1, 1))[..., None]
    # the neon lights the glass next to it
    near = np.exp(-np.maximum(g['nd'], 0) / 0.04) * (1 - g['neon'])
    ground = ground + (c(st['neon']) - ground) * (near * 0.45)[..., None]
    rgb = rim * g['rim'][..., None] + ground * (1 - g['rim'])[..., None]
    # the neon: flat, its edges a touch deeper
    nk = np.clip(g['neon'] * 1.0, 0, 1)
    rgb = rgb * (1 - nk[..., None]) + c(st['neon']) * nk[..., None]
    alpha = g['body'] * (1 - g['hole'])
    return _rgba_from(rgb, alpha)

HF_GLOW_SPAN = 1.8   # the aura layer covers this many frame boxes

# ---- living layers: seamless flipbooks, crossfaded at run time
# (UI_AnimBlend). What moves does so on whole periods of the loop, so the
# last frame runs into the first.
HF_LIVE_FRAMES = 48
HF_LIVE_FPS = 12.0            # a 4 s loop

def _pnoise(X, Y, t, nx, ny, nt, seed):
    """Smooth value noise in [0, 1], periodic: nx x ny cells over the unit
    square, nt cells over the unit of time t."""
    import numpy as np
    rng = np.random.default_rng(seed)
    L = rng.uniform(0, 1, (nt, ny, nx))
    fx, fy, ft = X * nx, Y * ny, t * nt
    ix, iy, it = np.floor(fx).astype(int), np.floor(fy).astype(int), int(np.floor(ft))
    sx, sy, st_ = fx - ix, fy - iy, ft - it
    q = lambda v: v * v * v * (v * (v * 6 - 15) + 10)
    sx, sy, st_ = q(sx), q(sy), q(st_)
    out = 0
    for dt_, wt in ((0, 1 - st_), (1, st_)):
        T = (it + dt_) % nt
        c00 = L[T, iy % ny, ix % nx]; c10 = L[T, iy % ny, (ix + 1) % nx]
        c01 = L[T, (iy + 1) % ny, ix % nx]; c11 = L[T, (iy + 1) % ny, (ix + 1) % nx]
        out = out + wt * ((c00 * (1 - sx) + c10 * sx) * (1 - sy) + (c01 * (1 - sx) + c11 * sx) * sy)
    return out

def _fbm(X, Y, t, nx, ny, nt, seed, octaves=4):
    tot = 0; amp = 1; norm = 0
    for o in range(octaves):
        tot = tot + amp * _pnoise(X, Y, t, nx << o, ny << o, nt, seed + o * 101)
        norm += amp; amp *= 0.5
    return tot / norm

def _sheet(frames, cols=8, fps=HF_LIVE_FPS):
    w, h = frames[0].size
    sheet = Image.new('RGBA', (cols * w, (len(frames) + cols - 1) // cols * h))
    for i, fr in enumerate(frames):
        sheet.paste(fr, ((i % cols) * w, (i // cols) * h))
    return sheet, {'frames': len(frames), 'cols': cols, 'fps': fps}

def _loop(t, k, ph):
    """A smooth 0..1 wave making k whole cycles over the loop."""
    return 0.5 + 0.5 * math.cos(2 * math.pi * (t * k + ph))

HF_COL_W, HF_COL_H = 128, 320

def _column_grid(soft=0.12):
    import numpy as np
    W, H = HF_COL_W, HF_COL_H
    U, V = np.meshgrid((np.arange(W) + 0.5) / W, 1 - (np.arange(H) + 0.5) / H)   # V: 0 at the foot
    ax = np.abs(U - 0.5) * 2
    e = np.clip((1 - ax) / soft, 0, 1)
    return U, V, ax, e * e * (3 - 2 * e)

def hexframe_column(style):
    """The column behind the frame, still: a red gradient rising from the
    frame and fading out, darker chevrons standing faintly in it, its sides
    crisp. Covering and still: its light is hexlive-<style>-pillar's, a loop
    added over it."""
    import numpy as np
    st = HEXFRAME[style]
    U, V, ax, side = _column_grid(0.03)                        # crisp sides
    c = lambda h: np.array(hexrgb(h), dtype=float)
    rise = np.clip(1 - V / 0.95, 0, 1) ** 1.3
    chev = V + ax * 0.12
    dim = np.clip(1 - np.abs(chev - 0.5) / 0.06, 0, 1) * 0.5
    rgb = c(st['pillar']) + (c(st['pillar_dim']) - c(st['pillar'])) * dim[..., None]
    return _rgba_from(rgb, side * rise * 0.95 * np.clip(V / 0.02, 0, 1))

def _beam(U, V, x0, hw, reach, soft=0.4):
    """A beam of light standing on the frame: soft-sided, bright at its foot,
    fading out by `reach` up."""
    import numpy as np
    e = np.clip((hw - np.abs(U - x0)) / (hw * soft) + 0.5, 0, 1)
    return e * e * (3 - 2 * e) * np.clip(1 - V / reach, 0, 1) ** 1.3

def _blip(p, dur, rise=0.3):
    """0..1..0 over [0, dur) of a cycle's phase p: up over `rise` of it, down
    over the rest, eased; 0 after."""
    if p >= dur: return 0.0
    q = p / dur
    k = (q / rise) if q < rise else 1 - (q - rise) / (1 - rise)
    return k * k * (3 - 2 * k)

def _centre(rnd):
    return min(0.78, max(0.22, rnd.gauss(0.5, 0.13)))

def _column_light(st, U, V, light, hot, side):
    """The light's colour: the column's red at the frame paling to a subtle
    white as it rises; `hot` paler still."""
    import numpy as np
    c = lambda h: np.array(hexrgb(h), dtype=float)
    up = np.clip(V / 0.75, 0, 1) ** 1.6                          # red most of the way, paling only high up
    tone = c(st['pillar']) + (c(st['pillar_bar']) - c(st['pillar'])) * up[..., None]
    pale = tone + (255 - tone) * (0.1 + 0.3 * up)[..., None]
    k = side * (light + hot) + 1e-6
    rgb = (tone * (side * light)[..., None] + pale * (side * hot)[..., None]) / k[..., None]
    return _rgba_from(rgb, np.clip(k, 0, 1) * np.clip(V / 0.02, 0, 1))

HF_PILLAR_FRAMES, HF_PILLAR_FPS = 48, 12.0     # 4 s
HF_SHINE_FRAMES, HF_SHINE_FPS = 70, 10.0       # 7 s: the two loops line up only every 28 s

def hexlive_pillar(style):
    """The column's beams, added over it (Overwatch's 80, measured off
    position-by-time strips of a 4K capture): beams fixed in place,
    gathered toward the middle and overlapping, each bright at the frame
    and fading out as it rises, the column's red paling to a subtle white —
    wide ones always softly lit, now and then one swelling; broad ones
    lighting and dimming on uneven beats, reaching higher as they brighten;
    a few narrow, short, near-white ones by the frame; and short ones in
    the middle that now and then swell bright. A 4 s loop; the
    shine (hexlive-<style>-shine) runs over it on a 7 s one."""
    import numpy as np
    st = HEXFRAME[style]; rnd = random.Random(st['seed'])
    U, V, ax, side = _column_grid()
    wide = []                                                        # wide, stacked; each now and then swelling near-white
    xs_ = []
    x = 0.2
    while x < 0.8:
        w = rnd.uniform(0.14, 0.22)
        xs_.append((x + w / 2, w / 2))
        x += w * rnd.uniform(0.4, 0.55)
    swells = [j / len(xs_) for j in range(len(xs_))]; rnd.shuffle(swells)
    for (x0, hw), ph in zip(xs_, swells):
        wide.append((x0, hw, rnd.uniform(0.75, 0.95), ph, True))
    broad = [(_centre(rnd), rnd.uniform(0.07, 0.13), rnd.choice((1, 2, 3)), rnd.uniform(0, 1),
              rnd.uniform(0.45, 0.9), rnd.uniform(0.5, 0.95), rnd.uniform(1.2, 3.0)) for _ in range(18)]
    short = [(_centre(rnd), rnd.uniform(0.03, 0.06), rnd.choice((1, 2, 3)), rnd.uniform(0, 1),
              rnd.uniform(0.45, 0.7), rnd.uniform(0.2, 0.45), rnd.uniform(2.0, 3.5)) for _ in range(8)]
    # short beams in the middle, mostly dim, each now and then swelling
    # bright for a moment — their moments dealt out shuffled
    moments = [j / 10 + rnd.uniform(-0.03, 0.03) for j in range(10)]; rnd.shuffle(moments)
    burst = [(rnd.uniform(0.38, 0.62), rnd.uniform(0.025, 0.06), rnd.uniform(0.25, 0.5), moments[j]) for j in range(10)]
    frames = []
    for f in range(HF_PILLAR_FRAMES):
        t = f / HF_PILLAR_FRAMES
        light = np.zeros_like(U); hot = np.zeros_like(U)
        for x0, hw, reach, ph, swells in wide:
            sw = _blip((t - ph) % 1.0, 0.28, 0.3) if swells else 0.0
            beam = _beam(U, V, x0, hw, reach * (1 + 0.12 * sw), 0.5)
            light = light + beam * 0.4
            hot = hot + beam * sw * 1.4                               # swelling almost white
        for x0, hw, k_, ph, b, reach0, sharp in broad:
            on = _loop(t, k_, ph) ** sharp
            light = light + _beam(U, V, x0, hw, reach0 * (0.45 + 0.55 * on)) * b * (0.2 + 0.8 * on)
        for x0, hw, k_, ph, b, reach0, sharp in short:
            on = _loop(t, k_, ph) ** sharp
            hot = hot + _beam(U, V, x0, hw, reach0 * (0.45 + 0.55 * on)) * b * on
        for x0, hw, reach, t0 in burst:
            sw = _blip((t - t0) % 1.0, 0.3, 0.25)
            beam = _beam(U, V, x0, hw, reach * (0.8 + 0.3 * sw))
            light = light + beam * 0.25
            hot = hot + beam * sw * 1.6
        frames.append(_column_light(st, U, V, np.clip(light, 0, 1.2) * 0.55, np.clip(hot, 0, 1.6) * 0.5, side))
    return _sheet(frames, fps=HF_PILLAR_FPS)

def hexlive_shine(style):
    """The column's white light, added over its beams on a 7 s loop (so
    with the beams' 4 s the whole repeats only every 28 s): white beams of
    every width, a core in a soft glow — some thin and bright, most wider
    and softer, a few wide and bright — overlapping, each coming and going
    on its own — lit for a while, then gone — so some are always up and which
    ones keeps changing; and soft, wide washes of pale white welling up
    just above the frame and dying away over most of a second at uneven
    moments and places (measured: about five in eight seconds)."""
    import numpy as np
    st = HEXFRAME[style]; rnd = random.Random(st['seed'] + 1)
    U, V, ax, side = _column_grid()
    # white beams of every width, overlapping: some thin and bright, most
    # wider and softer, a few wide and bright; each coming and going on its own
    thin = []
    for i in range(30):
        r = rnd.random()
        if r < 0.3: hw, b = rnd.uniform(0.012, 0.025), rnd.uniform(0.6, 1.0)      # thin, bright
        elif r < 0.8: hw, b = rnd.uniform(0.04, 0.08), rnd.uniform(0.12, 0.3)     # wide, soft
        else: hw, b = rnd.uniform(0.04, 0.07), rnd.uniform(0.6, 0.85)            # wide, bright
        thin.append((_centre(rnd), hw, rnd.choice((1, 1, 2)), rnd.uniform(0, 1),
                     rnd.uniform(0.25, 0.55), b, rnd.uniform(0.45, 0.9)))
    # a dense stack of thin shining beams in the middle: lit most of the
    # loop, each on its own shuffled beat, so many shine at once
    # the core: many thin white columns packed tight across the middle,
    # overlapping. How many are lit rises and falls over the loop: at its
    # low a few flicker on their own; at its height nearly all are lit at
    # once and their light, adding up, runs almost solid white — the white
    # is the columns, nothing laid over them
    core_beams = [(rnd.uniform(0.3, 0.7), rnd.uniform(0.006, 0.016), rnd.choice((2, 3, 4)),
                   rnd.uniform(0, 1), rnd.uniform(0, 1) ** 1.5, rnd.choice((rnd.uniform(0.15, 0.35), rnd.uniform(0.3, 0.55), rnd.uniform(0.5, 0.75)))) for _ in range(300)]
    peak_at = rnd.uniform(0, 1)
    washes = []
    t0 = rnd.uniform(0, 1)
    for _ in range(6):                                                # a wash every second or so
        washes.append((rnd.uniform(0.3, 0.7), t0 % 1.0, rnd.uniform(0.1, 0.16), rnd.uniform(0.16, 0.24)))
        t0 += rnd.uniform(0.12, 0.22)
    frames = []
    for f in range(HF_SHINE_FRAMES):
        t = f / HF_SHINE_FRAMES
        shine = np.zeros_like(U); wash = np.zeros_like(U)
        for x0, hw, k_, ph, dur, b, reach in thin:
            on = _blip((t * k_ + ph) % 1.0, dur, 0.2)
            if on <= 0: continue
            core = _beam(U, V, x0, hw, reach * (0.7 + 0.3 * on), 0.4)
            glow = np.exp(-((U - x0) / (hw * 3)) ** 2) * np.clip(1 - V / reach, 0, 1) ** 1.3 * 0.2
            shine = shine + (core + glow) * b * on
        # how lit the whole is: a slow swell to a peak once a loop
        p_ = (t - peak_at) % 1.0
        level = 0.3 + 0.75 * math.exp(-((p_ - 0.5) / 0.16) ** 2)
        core = np.zeros_like(U)
        for x0, hw, k_, ph, need, reach in core_beams:
            # a column is lit when the level reaches it (need), and flickers on its own beat
            lit = np.clip((level - need * 0.9) / 0.15, 0, 1) * (0.6 + 0.4 * _loop(t, k_, ph))
            if lit <= 0.01: continue
            core = core + _beam(U, V, x0, hw, reach * (0.6 + 0.4 * lit), 0.4) * lit * (0.3 + 0.7 * level)   # each its own height, rising as it lights
        core = np.clip(core, 0, 1)
        edge_ = np.clip(np.minimum(U - 0.24, 0.76 - U) / 0.05, 0, 1)
        shine = np.maximum(shine, core * edge_)
        for x0, ph, dur, wd in washes:
            p = (t - ph) % 1.0
            k = _blip(p, dur)
            if k <= 0: continue
            wash = wash + 0.5 * k * np.exp(-((U - x0) / wd) ** 2 - (V / (0.22 + 0.12 * p / dur)) ** 2)
        a = side * np.clip(shine * 1.3 + wash, 0, 1)
        c = np.array(hexrgb(st['pillar_bar']), dtype=float)
        rgb = np.full(U.shape + (3,), 255.0)                                        # white
        rgb = rgb + (c - rgb) * np.clip(wash / (shine + wash + 1e-6), 0, 1)[..., None] * 0.6   # the washes redder still
        frames.append(_rgba_from(rgb, a * np.clip(V / 0.02, 0, 1)))
    return _sheet(frames, cols=10, fps=HF_SHINE_FPS)

HF_BAND_FRAMES, HF_BAND_FPS = 60, 10.0         # 6 s: off the column's 4 s and 7 s

def hexlive_band(style):
    """What's in the band's window, alive (drawn added over its dark
    ground), in motion all the time: panes of glass of every size, stacked
    over the whole window, faint, edges glowing, fading in and out with
    neighbours taking their turns close together, so fades ripple through
    the glass in local waves;
    and short sequences of bright ones — chains of shards lighting one
    after the next, each fading as the next flares, light darting a short
    way and dying out — their starts spread so several always run. Each
    chain its own way; nothing goes round the frame. Under it all a faint
    crack texture, picked out by a soft sweep of light going diagonally
    from the top right down to the bottom left once a loop. A 6 s loop,
    off the column's. Kept to the window."""
    import numpy as np
    st = HEXFRAME[style]; S = 320; k_ = 2
    X, Y = _hf_grid(S)
    g = _hf_shape(X, Y)
    rnd = random.Random(st['seed'] + 5)
    c = lambda h: np.array(hexrgb(h), dtype=float)

    def shard(cx, cy, size, glow=False):
        spin = rnd.uniform(0, 2 * math.pi)
        pts = []
        for q in sorted(rnd.uniform(0, 2 * math.pi) for _ in range(rnd.choice((3, 3, 4)))):
            rr = size * rnd.uniform(0.55, 1.0)
            pts.append(((cx + 0.5 + math.cos(q + spin) * rr) * S * k_, (cy + 0.5 + math.sin(q + spin) * rr) * S * k_))
        fill = Image.new('L', (S * k_, S * k_)); edge = Image.new('L', (S * k_, S * k_))
        ImageDraw.Draw(fill).polygon(pts, fill=255)
        ImageDraw.Draw(edge).line(pts + [pts[0]], fill=255, width=k_)
        fl = fill.resize((S, S), Image.LANCZOS); ed = edge.resize((S, S), Image.LANCZOS)
        ed = np.asarray(ed, dtype=float) / 255
        if glow:                                                     # the edge with a soft glow round it
            halo = np.asarray(Image.fromarray((ed * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(S / 180)), dtype=float) / 255
            ed = np.clip(ed + halo * 2.2, 0, 1)
        return np.asarray(fl, dtype=float) / 255, ed

    def on_ring(th, r):
        return math.cos(th) * r * HF_A, math.sin(th) * r * HF_A

    # the faint ones scattered over the whole window, evenly (a point kept
    # only if it's clear of the others), not along a ring: large panes, and
    # mid-sized ones laid over them, overlapping
    win = g['band']
    ys, xs = np.nonzero(win > 0.5)

    def scatter(count, gap):
        order = list(range(len(xs))); rnd.shuffle(order)
        picked = []
        for o in order:
            px_, py_ = (xs[o] + 0.5) / S - 0.5, (ys[o] + 0.5) / S - 0.5
            if all((px_ - qx) ** 2 + (py_ - qy) ** 2 > gap ** 2 for qx, qy in picked):
                picked.append((px_, py_))
            if len(picked) >= count: break
        return picked

    spots = [(p_, 0.09, 0.15) for p_ in scatter(16, 0.1)] + [(p_, 0.03, 0.05) for p_ in scatter(20, 0.08)]
    # neighbours take their turns close together: each pane's beat read off
    # a smooth field over the band, so fades ripple through the glass in
    # local waves (never round the frame)
    beat = lambda x, y: _fbm(np.array([[x + 0.5]]), np.array([[y + 0.5]]), 0.0, 3, 3, 1, st['seed'] + 40, 2)[0, 0] * 2.5
    subtle = []
    for (px_, py_), lo, hi in spots:
        subtle.append(shard(px_, py_, rnd.uniform(lo, hi), True)
                      + ((beat(px_, py_) + rnd.uniform(-0.03, 0.03)) % 1.0, rnd.choice((2, 3)), rnd.uniform(0.45, 0.8)))
    chains = []
    n = 12
    # their starts: evenly spread over the loop but dealt out at random —
    # not by place, or the turns would sweep round the frame
    starts = [j / n for j in range(n)]; rnd.shuffle(starts)
    for i in range(n):
        th = (i + rnd.uniform(-0.4, 0.4)) / n * 2 * math.pi
        x, y = on_ring(th, rnd.uniform(0.84, 0.94))
        ang = rnd.uniform(0, 2 * math.pi); step = rnd.uniform(0.06, 0.085)
        start = starts[i]; gap = rnd.uniform(0.05, 0.08)
        links = []
        for j in range(rnd.randint(2, 4)):
            ang += rnd.uniform(-0.5, 0.5)
            r = rnd.random()                                          # a mix, leaning large
            size = rnd.uniform(0.025, 0.035) if r < 0.2 else rnd.uniform(0.045, 0.06) if r < 0.5 else rnd.uniform(0.07, 0.11)
            links.append(shard(x, y, size) + ((start + j * gap) % 1.0, rnd.uniform(0.65, 1.0)))
            x += math.cos(ang) * step; y += math.sin(ang) * step
        chains.append((links, 1))
    # under it all, a crack texture: fracture lines at two scales, some
    # broken off, faint — picked out by a soft sweep of light going
    # diagonally from the top right down to the bottom left once a loop
    e1, l1, _, _ = _cells(X, Y, st['seed'] + 50, 60, 0.0028)
    e2, l2, _, _ = _cells(X, Y, st['seed'] + 51, 160, 0.002)
    cracks = np.clip(e1 * np.clip(l1 * 2 - 0.4, 0, 1) + e2 * np.clip(l2 * 2 - 0.8, 0, 1) * 0.7, 0, 1) * win
    diag = (Y - X) / math.sqrt(2)                                    # from the top right (-) to the bottom left (+)
    sweep_at = rnd.uniform(0, 1)
    frames = []
    for f in range(HF_BAND_FRAMES):
        t = f / HF_BAND_FRAMES
        p_ = (t - sweep_at) % 1.0
        pos = -0.55 + p_ / 0.55 * 1.1                                     # crossing over 55% of the loop
        sweep = np.exp(-((diag - pos) / 0.09) ** 2) if p_ < 0.55 else np.zeros_like(X)
        crack_light = cracks * (0.06 + 0.85 * sweep)
        soft_f = np.zeros_like(X); soft_e = np.zeros_like(X)
        for fl, ed, ph, kk, b in subtle:
            k = b * (0.15 + 0.85 * _loop(t, kk, ph) ** 1.6)          # fading in and out, never quite gone
            if k < 0.02: continue
            soft_f = np.maximum(soft_f, fl * k); soft_e = np.maximum(soft_e, ed * k)
        hot_f = np.zeros_like(X); hot_e = np.zeros_like(X)
        for links, kk in chains:
            for fl, ed, t0, b in links:
                k = _blip((t * kk - t0) % 1.0, 0.36, 0.3) * b           # flares as its turn comes, fades slowly after
                if k < 0.02: continue
                hot_f = np.maximum(hot_f, fl * k); hot_e = np.maximum(hot_e, ed * k)
        glass = (soft_f * 0.22 + soft_e * 0.5) * win
        shine = (hot_f * 0.95 + hot_e * 1.0) * win
        k = glass + shine + crack_light + 1e-6
        tone = c(st['glass'])
        pale = tone + (255 - tone) * 0.35                                 # the lit pieces: glass catching light
        rgb = (tone * glass[..., None] + c(st['streak']) * crack_light[..., None] + pale * shine[..., None]) / k[..., None]
        rgb = rgb + (255 - rgb) * np.clip(hot_e * win * 0.5 + soft_e * win * 0.15, 0, 1)[..., None]
        frames.append(_rgba_from(rgb, np.clip(k, 0, 1)))
    return _sheet(frames, cols=10, fps=HF_BAND_FPS)

def hexlive_aura(style):
    """The air round the frame: a haze drifting, swelling unevenly; for
    Molten a fan of light shimmering from its foot too."""
    import numpy as np
    st = HEXFRAME[style]; S = 320
    X, Y = _hf_grid(S, HF_GLOW_SPAN)
    d = _hex_sdf(X, Y, HF_A - 0.05) - 0.05
    r = np.hypot(X, Y)
    hc = np.array(hexrgb(st['haze']), dtype=float)
    frames = []
    for f in range(HF_LIVE_FRAMES):
        t = f / HF_LIVE_FRAMES
        drift = _fbm(X / HF_GLOW_SPAN + 0.5, Y / HF_GLOW_SPAN + 0.5 + t, t, 3, 3, 4, st['seed'] + 20, 3)
        haze = np.where(d > 0, np.exp(-d / (0.07 + 0.07 * drift)), 0) * (0.3 + 0.45 * drift)
        if style == 'overload':
            k = haze + 1e-6
            rgb = np.ones(X.shape + (3,)) * hc
        else:
            ang = np.arctan2(X, Y)
            shimmer = _fbm(ang / (2 * np.pi) + 0.5, r * 2 - 2 * t, t, 14, 2, 4, st['seed'] + 22, 2)
            below = np.clip(1 - np.abs(ang) / 0.9, 0, 1) * np.clip((Y - HF_R * 0.6) / 0.1, 0, 1)
            fan = below * np.clip(1 - (r - HF_R) / 0.35, 0, 1) * (0.25 + shimmer ** 2 * 1.2) * np.where(d > 0, 1, 0)
            fc = np.array(hexrgb(0xff9a70), dtype=float)
            k = haze + fan + 1e-6
            rgb = (hc * haze[..., None] + fc * fan[..., None]) / k[..., None]
        frames.append(_rgba_from(rgb, np.clip(k, 0, 1)))
    return _sheet(frames)

# ---- heroes in the hex frames: a figure cut from its key colour, laid in
# the frame's box so its body fills the interior on black and its head
# rises over the frame's top. Two layers, same box (the frame's, reaching
# HF_HERO_UP above it): -inner, under the frame (black, then the figure,
# kept to the interior); -over, drawn over the frame (the figure where it
# leaves the interior above HF_HERO_CUT).
HF_HERO_UP = 0.25          # the layers reach this far above the frame's box (frame widths)
HF_HERO_CUT = -0.17       # the over layer takes the figure above this (box-centred, frame widths): within the interior's sides, where both layers show the same, so the join is unseen
HEROES = {'hooded': dict(art='hero-hooded.png', size=0.84, dx=0.05)}

def _hexhero(name, part):
    import numpy as np
    h = HEROES[name]
    W = HF_PX; Hh = int(round(HF_PX * (1 + HF_HERO_UP)))
    xs = ((np.arange(W) + 0.5) / W - 0.5)
    ys = ((np.arange(Hh) + 0.5) / W - 0.5 - HF_HERO_UP)
    X, Y = np.meshgrid(xs, ys)
    g = _hf_shape(X, Y)
    # the figure: bottom on the interior's lowest point, `size` frame widths
    fig = Image.fromarray(keyed_cutout(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'art', h['art'])), 'RGBA')
    fs = int(round(h['size'] * W))
    fig = fig.resize((fs, fs), Image.LANCZOS)
    layer = Image.new('RGBA', (W, Hh))
    bottom = (0.5 + HF_HERO_UP + 0.899 * HF_A) * W
    layer.alpha_composite(fig, (int(round((0.5 + h['dx']) * W - fs / 2)), int(round(bottom - fs))))
    fa = np.asarray(layer, dtype=float) / 255
    # the interior, grown a little under the band (so a breath can't open a gap)
    hole = np.asarray(Image.fromarray((g['hole'] * 255).astype(np.uint8)).filter(ImageFilter.MaxFilter(9)), dtype=float) / 255
    if part == 'inner':
        rgb = fa[..., :3] * fa[..., 3:] * 255                       # the figure over black
        return _rgba_from(rgb, hole)
    above = np.clip((HF_HERO_CUT - Y) / 0.02 + 0.5, 0, 1)
    inside = np.clip(g['hole'], 0, 1)
    return _rgba_from(fa[..., :3] * 255, fa[..., 3] * (1 - inside) * above)


EDGELIVE = {'us': dict(c=0x4aa8ff, seed=11), 'them': dict(c=0xff5a4a, seed=23),   # (qwl_match.h's MATCH_HEX_US / _THEM)
            'white': dict(c=0xffffff, seed=37)}   # ...white, tinted where it's drawn (a tournament's title: off the left edge only)
EL_ALONG, EL_REACH = 288, 200

def edgelive(side, kind):
    """A side's light standing on its edge of the screen (the series' score),
    the hex frames' column laid along it: beams standing on the edge, reaching
    in, the side's colour at the edge paling to white as they reach — kind
    'beams' (a 4 s loop): wide soft ones always lit, now and then one
    swelling; broad ones lighting and dimming on uneven beats, reaching
    further as they brighten; short hot ones; kind 'shine' (7 s, so the two
    repeat together only every 28 s): thin white beams coming and going on
    their own, soft washes welling up off the edge at uneven moments. As off
    the left edge (the reach left to right); -r flipped."""
    import numpy as np
    rnd = random.Random(EDGELIVE[side]['seed'] + (0 if kind == 'beams' else 1))
    U, V = np.meshgrid((np.arange(EL_ALONG) + 0.5) / EL_ALONG, (np.arange(EL_REACH) + 0.5) / EL_REACH, indexing='ij')   # U along the edge (rows), V off it (columns)
    c = np.array(hexrgb(EDGELIVE[side]['c']), dtype=float)
    def colour(light, hot):
        up = np.clip(V / 0.7, 0, 1) ** 1.4
        pale = c + (255 - c) * (0.35 + 0.5 * up)[..., None]
        k = light + hot + 1e-6
        rgb = (c * light[..., None] + pale * hot[..., None]) / k[..., None]
        return _rgba_from(rgb, np.clip(k, 0, 1))
    frames = []
    if kind == 'beams':
        n = 48
        wide = [(rnd.uniform(0, 1), rnd.uniform(0.05, 0.09), rnd.uniform(0.6, 0.9), rnd.uniform(0, 1)) for _ in range(12)]
        broad = [(rnd.uniform(0, 1), rnd.uniform(0.025, 0.05), rnd.choice((1, 2, 3)), rnd.uniform(0, 1),
                  rnd.uniform(0.45, 0.9), rnd.uniform(0.45, 0.95), rnd.uniform(1.2, 3.0)) for _ in range(34)]
        short = [(rnd.uniform(0, 1), rnd.uniform(0.012, 0.025), rnd.choice((1, 2, 3)), rnd.uniform(0, 1),
                  rnd.uniform(0.45, 0.7), rnd.uniform(0.2, 0.4), rnd.uniform(2.0, 3.5)) for _ in range(16)]
        for f in range(n):
            t = f / n
            light = np.zeros_like(U); hot = np.zeros_like(U)
            for x0, hw, reach, ph in wide:
                sw = _blip((t - ph) % 1.0, 0.28, 0.3)
                beam = _beam(U, V, x0, hw, reach * (1 + 0.12 * sw), 0.5)
                light = light + beam * 0.35; hot = hot + beam * sw * 1.1
            for x0, hw, k_, ph, b, reach0, sharp in broad:
                on = _loop(t, k_, ph) ** sharp
                light = light + _beam(U, V, x0, hw, reach0 * (0.45 + 0.55 * on)) * b * (0.2 + 0.8 * on)
            for x0, hw, k_, ph, b, reach0, sharp in short:
                on = _loop(t, k_, ph) ** sharp
                hot = hot + _beam(U, V, x0, hw, reach0 * (0.45 + 0.55 * on)) * b * on
            frames.append(colour(np.clip(light, 0, 1.2) * 0.5, np.clip(hot, 0, 1.6) * 0.45))
        fps = 12.0
    else:
        n = 70
        thin = []
        for _ in range(44):
            r = rnd.random()
            hw, b = (rnd.uniform(0.004, 0.009), rnd.uniform(0.6, 1.0)) if r < 0.35 else (rnd.uniform(0.014, 0.03), rnd.uniform(0.15, 0.35))
            thin.append((rnd.uniform(0, 1), hw, rnd.choice((1, 1, 2)), rnd.uniform(0, 1), rnd.uniform(0.25, 0.55), b, rnd.uniform(0.35, 0.85)))
        washes = []; t0 = rnd.uniform(0, 1)
        for _ in range(8):
            washes.append((rnd.uniform(0.05, 0.95), t0 % 1.0, rnd.uniform(0.1, 0.16), rnd.uniform(0.08, 0.14)))
            t0 += rnd.uniform(0.09, 0.17)
        for f in range(n):
            t = f / n
            shine = np.zeros_like(U); wash = np.zeros_like(U)
            for x0, hw, k_, ph, dur, b, reach in thin:
                on = _blip((t * k_ + ph) % 1.0, dur, 0.2)
                if on <= 0: continue
                core = _beam(U, V, x0, hw, reach * (0.7 + 0.3 * on), 0.4)
                glow = np.exp(-((U - x0) / (hw * 3)) ** 2) * np.clip(1 - V / reach, 0, 1) ** 1.3 * 0.2
                shine = shine + (core + glow) * b * on
            for x0, ph, dur, wd in washes:
                p_ = (t - ph) % 1.0
                k = _blip(p_, dur)
                if k <= 0: continue
                wash = wash + 0.45 * k * np.exp(-((U - x0) / wd) ** 2 - (V / (0.25 + 0.15 * p_ / dur)) ** 2)
            frames.append(colour(np.clip(wash, 0, 1), np.clip(shine, 0, 1) * 0.8))
        fps = 10.0
    return _sheet(frames, cols=8 if n == 48 else 10, fps=fps)

def edgelive_r(side, kind):
    sheet, meta = edgelive(side, kind)
    w = EL_REACH; cols = meta['cols']
    out = Image.new('RGBA', sheet.size)
    for i in range(meta['frames']):   # each frame flipped in its own cell
        box = ((i % cols) * w, (i // cols) * EL_ALONG, (i % cols + 1) * w, (i // cols + 1) * EL_ALONG)
        out.paste(sheet.crop(box).transpose(Image.FLIP_LEFT_RIGHT), box[:2])
    return out, meta

def write_anim_header(metas, path):
    """`path` (src/qwleague/generated/qwl_anims.c: the table, data defined
    once, c-standard §1) and qwl_anims.h beside it (its type, it declared)."""
    stamp = '// Generated by tools/qwl_assets.py. Do not edit.\n'
    with open(os.path.join(os.path.dirname(path), 'qwl_anims.h'), 'w') as f:
        f.write(stamp +
                '// Sprite-sheet animations under gfx/qwl: frames laid out in `cols`\n'
                '// columns, played at `fps` (see UI_Anim).\n'
                '#ifndef QWL_ANIMS_H\n#define QWL_ANIMS_H\n\n'
                '// per_page: frames on each sheet when spread over <name>, <name>-p1, ...\n'
                'typedef struct { const char *name; int frames, cols; float fps; int per_page; } qwl_anim_def_t;\n\n'
                'extern const qwl_anim_def_t qwl_anim_defs[];   // ...each one, the last a NULL name\n\n#endif\n')
    with open(path, 'w') as f:
        f.write(stamp + '// The animations: see qwl_anims.h.\n#include "qwl_anims.h"\n\n#include <stddef.h>\n\n'
                'const qwl_anim_def_t qwl_anim_defs[] = {\n')
        for name in sorted(metas):
            m = metas[name]
            f.write('\t{ "%s", %d, %d, %.3ff, %d },\n' % (name, m['frames'], m['cols'], m['fps'], m.get('per_page', 0)))
        f.write('\t{ NULL, 0, 0, 0, 0 }\n};\n')


# ---------------------------------------------------------------- landing page
# The start screen's promo carousel: per slide a darkened full-screen backdrop
# and a feature (an animated cover / frame, or a still), plus a bottom row of
# promo cards. Backdrops are baked at a lower scale: they're darkened, blurred
# and full-screen, so 1.5x is plenty and saves ~25 MB of texture each.
LAND_BG = (1280, 720)


HERO_ASPECT = 2.1   # the featured panel's width / height on a 16:9 screen (Draw_Home)

def land_hero(src, focus_x=0.5, focus_y=0.45):
    """The featured panel's art: rounded, a scrim on the left for the copy, a
    vignette at the bottom for the carousel dots. Fixed 2x: it's a panel, not
    the whole screen, and gets darkened anyway."""
    H = 952; W = int(H * HERO_ASPECT); r = 32
    im = Image.open(src).convert('RGBA')
    s = max(W / im.width, H / im.height)
    im = im.resize((max(W, round(im.width * s)), max(H, round(im.height * s))), Image.LANCZOS)
    x = int((im.width - W) * focus_x); y = int((im.height - H) * focus_y)
    im = im.crop((x, y, x + W, y + H))
    im = Image.blend(im, Image.new('RGBA', (W, H), BG + (255,)), 0.25)
    col = Image.new('L', (W, 1))
    for i in range(W):
        t = i / (W - 1); col.putpixel((i, 0), int(255 * 0.9 * max(0.0, 1 - t / 0.6) ** 1.25))
    dark = Image.new('RGBA', (W, H), BG + (255,)); dark.putalpha(col.resize((W, H)))
    im = Image.alpha_composite(im, dark)
    im = Image.alpha_composite(im, vramp(W, H, lambda t: 200 * max(0.0, (t - 0.6) / 0.4) ** 1.5, BG))
    im.putalpha(rounded_mask((W, H), r))
    return im


# ---------------------------------------------------------------- abstract hero backgrounds
# One per carousel slide, made to fit its purpose instead of borrowing a page
# backdrop. Pure PIL: shapes on layers, blurred for light, composited with
# `screen` so overlapping light adds up like light does. 2000 x 952 (2x the
# featured panel); land_hero_from() then adds the scrim and rounds it.


def land_hero_from(img):
    """Scrim + bottom vignette + rounding, as land_hero() does for photos."""
    H = 952; W = int(H * HERO_ASPECT); r = 32
    im = img.convert('RGBA').resize((W, H), Image.LANCZOS)
    im = Image.alpha_composite(im, noise(W, H, 6, 21))
    col = Image.new('L', (W, 1))
    for i in range(W):
        t = i / (W - 1); col.putpixel((i, 0), int(255 * 0.85 * max(0.0, 1 - t / 0.55) ** 1.3))
    dark = Image.new('RGBA', (W, H), BG + (255,)); dark.putalpha(col.resize((W, H)))
    im = Image.alpha_composite(im, dark)
    im = Image.alpha_composite(im, vramp(W, H, lambda t: 190 * max(0.0, (t - 0.65) / 0.35) ** 1.5, BG))
    im.putalpha(rounded_mask((W, H), r))
    return im


# ---------------------------------------------------------------- shop tile tints
# Category colours for the home page's shop row (from the web's palette): the
# tint rises from the bottom of the tile, strongest under the item's name.
SHOP_TINTS = {'gold': (245, 178, 26), 'violet': (176, 107, 255), 'blue': (59, 157, 255), 'teal': (88, 229, 212)}

def nine_ramp(rgb, fn, pool=0):
    """A box's foot, darkened or lit right to its edge: a 96px rounded square
    for UI_NineSlice whose alpha rises with fn(u) (u 0..1) down its middle
    band, the one stretched to any height, and holds fn(1) in its bottom
    band, its corners the box's own at any size. The top band is clear, so
    only the bottom corners show. `pool`: a soft glow of the colour in the
    middle column (it stretches across with the box), rising over the lower
    half of the middle band (so it scales with the box's height) to its peak
    at the band's foot, held through the bottom band (the corners' height)."""
    S = 96; c = S // 3
    im = vramp(S, S, lambda t: 0 if t * (S - 1) < c else fn(min(1.0, (t * (S - 1) - c) / (c - 1))), rgb)
    if pool:
        g = Image.new('RGBA', (c, S - c)); gp = g.load()
        foot, ry = c - 1, c * 0.5                            # the middle band's last row (of g); the glow's reach up
        for y in range(S - c):
            dy = max(0, foot - y) / ry
            for x in range(c):
                d = math.hypot((x + 0.5 - c / 2) / (c / 2), dy)
                gp[x, y] = rgb + (int(pool * max(0.0, 1 - d) ** 1.6),)
        im.alpha_composite(g, (c, c))
    im.putalpha(ImageChops.multiply(im.getchannel('A'), rounded_mask((S, S), c)))
    return im

def shop_tint(rgb):
    """A shop tile's (or its detail panel's) rarity light from below: clear at
    the top, ~35% at the foot, with a soft glow pooled in the lower part
    (UI_NineSlice: the tile's own rounded corners whatever its size)."""
    return nine_ramp(rgb, lambda u: 92 * max(0.0, (u - 0.3) / 0.7) ** 1.4, pool=50)


# ---------------------------------------------------------------- avatar atlas
# Every web avatar, round-masked, in one sprite sheet (UI_Sprite) so player
# rows can show real portraits from one texture. The id -> cell order lands in
# src/qwleague/generated/qwl_avatars.h.
AVATAR_CELL = 128

def avatar_ids(st):
    import re
    ids = [f[:-5] for f in os.listdir(f'{st}/avatars') if f.endswith('.webp')]
    key = lambda n: (0, int(re.sub(r'\D', '', n))) if re.fullmatch(r'avatar-\d+', n) else (1, n)
    return sorted(ids, key=key)

AVATAR_SQ_R = 0.07   # avatar-atlas-sq's corners, of its side (qwl_ui_draw.c's UI_AvatarSquare)

def avatar_atlas(st, square=False):
    """Every avatar in a sheet, cut round (square: to a square, its corners soft)."""
    ids = avatar_ids(st); cols = 16; rows = (len(ids) + cols - 1) // cols
    sheet = Image.new('RGBA', (cols * AVATAR_CELL, rows * AVATAR_CELL))
    m = ellipse_mask((AVATAR_CELL - 4, AVATAR_CELL - 4))
    if square:
        k = SS; c = (AVATAR_CELL - 4) * k
        m = Image.new('L', (c, c)); ImageDraw.Draw(m).rounded_rectangle((0, 0, c - 1, c - 1), c * AVATAR_SQ_R, fill=255)
        m = m.resize((AVATAR_CELL - 4, AVATAR_CELL - 4), Image.LANCZOS)
    for i, n in enumerate(ids):
        a = cover(Image.open(f'{st}/avatars/{n}.webp').convert('RGBA'), (AVATAR_CELL - 4, AVATAR_CELL - 4))
        a.putalpha(ImageChops.multiply(a.getchannel('A'), m))
        sheet.alpha_composite(a, ((i % cols) * AVATAR_CELL + 2, (i // cols) * AVATAR_CELL + 2))
    write_avatars(cols, ids)
    return sheet

def write_avatars(cols, ids):
    """src/qwleague/generated/qwl_avatars.h (the atlas's shape, the ids
    declared) and qwl_avatars.c (the ids in cell order: data defined once,
    c-standard §1)."""
    gen = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'src', 'qwleague', 'generated')
    stamp = '// Generated by tools/qwl_assets.py (avatar_atlas). Do not edit.\n'
    with open(os.path.join(gen, 'qwl_avatars.h'), 'w') as f:
        f.write(stamp + '// Cell order of gfx/qwl/avatar-atlas.png: web avatar ids (frontend/static/avatars).\n'
                '#ifndef QWL_AVATARS_H\n#define QWL_AVATARS_H\n\n#define QWL_AVATAR_COLS %d\n#define QWL_AVATAR_COUNT %d\n\n'
                'extern const char *const qwl_avatar_ids[QWL_AVATAR_COUNT];\n\n#endif\n' % (cols, len(ids)))
    with open(os.path.join(gen, 'qwl_avatars.c'), 'w') as f:
        f.write(stamp + '// The avatars in the atlas\'s cell order: see qwl_avatars.h.\n#include "qwl_avatars.h"\n\n'
                'const char *const qwl_avatar_ids[QWL_AVATAR_COUNT] = {\n')
        for i in range(0, len(ids), 6):
            f.write('\t' + ' '.join('"%s",' % n for n in ids[i:i + 6]) + '\n')
        f.write('};\n')

# ---------------------------------------------------------------- manifest

def manifest(st):
    """name -> zero-arg builder. st = the web app's static/ dir."""
    m = {
        # ground + light
        'glow-accent': glow, 'glow-line': glow_line, 'line-fade': line_fade,
        'logo-big': lambda: logo_big(st),   # the series' end: the mark huge behind it...
        'summary-ground': summary_ground,   # ...its summary's ground
        # plates (UI_Plate): sizes in canvas units
        # nine-slices (resolution independent)
        'rr-surface': lambda: nine_fill((20, 20, 26)), 'rr-surface-hi': lambda: nine_fill((27, 27, 34)),
        'rr-surface-2': lambda: nine_fill((29, 29, 36)), 'rr-surface-3': lambda: nine_fill((48, 50, 63)),
        'rr-surface-grad': lambda: nine_fill(BOX, BOX_TOP, rim=BOX_RIM),
        'drop-soft': drop_soft, 'icon-twitch': twitch_glyph,
        'icon-shop-featured': lambda: shop_glyph('featured'), 'icon-shop-covers': lambda: shop_glyph('covers'),
        'icon-shop-frames': lambda: shop_glyph('frames'), 'icon-shop-avatars': lambda: shop_glyph('avatars'),
        'icon-shop-legacy': lambda: shop_glyph('legacy'),
        'icon-award-trophy': lambda: award_glyph('trophy'), 'icon-award-medal': lambda: award_glyph('medal'),
        'icon-award-laurel': lambda: award_glyph('laurel'),
        'icon-qwlr': lambda: keyed_icon(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'art', 'qwlr-icon.png')),   # QWLR's emblem, full colour
        'icon-qwlr-mono': lambda: greyscale(keyed_icon(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'art', 'qwlr-icon.png'))),   # ...in grey (unranked)
        'hex-badge': hex_badge, 'hex-badge-rim': lambda: hex_badge(True), 'rr-ink': lambda: nine_fill(BG), 'rr-bg': lambda: nine_fill(BG),
        'rr-accent': lambda: nine_fill(ACCENT), 'rr-accent-hot': lambda: nine_fill((255, 90, 60)),
        'rr-accent-dim': lambda: nine_fill((44, 18, 16)),
        'rr-white': lambda: nine_fill((255, 255, 255)), 'rr-discord': lambda: nine_fill((88, 101, 242)),
        'rim-accent': lambda: nine_rim(ACCENT), 'rim-strong': lambda: nine_rim((58, 58, 69)),
        'rim-border': lambda: nine_rim((42, 42, 51)),
        'rim-dim': lambda: nine_rim((60, 60, 72)),
        'rr-button-dark': lambda: nine_fill((44, 46, 58)), 'rr-button-dark-hot': lambda: nine_fill((56, 58, 72)),
        # art from the web app
        'rune': lambda: copy(f'{st}/rune.png'),
        'icon-play': play_icon,
        # top bar (Overwatch-style)
        'topbar-band': topbar_band,
        'topbar-home': ss(topbar_home), 'topbar-home-hot': ss(lambda: topbar_home(True)),
        'topbar-play': ss(topbar_play), 'topbar-play-hot': ss(lambda: topbar_play(True)),
        'topbar-play-found': ss(lambda: topbar_play(True, True)),
        'topbar-play-aura': topbar_play_aura, 'spin-blades': spin_blades, 'spin-tri': spin_tri, 'ring-soft': ring_soft,
        # aura (Diamond and up) + demo animations from the web's AVIFs
        'glint': glint,
        # particle art (src/qwleague/ui/qwl_fx.c)
        'fx-tri': fx_tri,
        # rendered effects (tools/qwl_vfx.py, the VFX Lab)
        **{f'vfx-{n}': (lambda n=n: vfx_sheet(n)) for n in vfx_names()},
        # hex frames (src/qwleague/screen/qwl_frames.c)
        **{f'hexframe-{st_}{part}': (lambda st_=st_, f=f: f(st_)) for st_ in HEXFRAME
           for part, f in (('', hexframe_body), ('-column', hexframe_column))},
        **{f'hexhero-{n_}-{part}': (lambda n_=n_, part=part: _hexhero(n_, part)) for n_ in HEROES for part in ('inner', 'over')},
        **{f'hexlive-{st_}-{part}': (lambda st_=st_, f=f: f(st_)) for st_ in HEXFRAME
           for part, f in (('pillar', hexlive_pillar), ('shine', hexlive_shine), ('band', hexlive_band), ('aura', hexlive_aura))},
        # HOME: its ground (tools/art)
        'home-bg': lambda: copy(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'art', 'home-bg.png')),
        # full source rate and the card's real size: the web plays these as-is
        # profile card frames (UI_ProfileCard): sized for a 270 wide card, portrait / 0.6
        # living profile-card covers (UI_ProfileCard), 270 wide, corners as the stills
    }
    for t, h in TIERS.items():
        m[f'tier-{t}'] = (lambda t=t: copy(f'{st}/rank-tiers/{t}.webp'))
    for t, h in AURA.items():
        m[f'aura-halo-{t}'] = (lambda h=h: aura_halo(h))
        m[f'aura-rays-{t}'] = (lambda h=h: aura_rays(h))
        m[f'aura-sheen-{t}'] = (lambda t=t: aura_sheen(f'{st}/rank-tiers/{t}.webp'))
        m[f'mote-{t}'] = (lambda h=h: mote(h))
    for name, rgb in SHOP_TINTS.items():
        m[f'shop-tint-{name}'] = (lambda rgb=rgb: shop_tint(rgb))
        m[f'rim-{name}'] = (lambda rgb=rgb: nine_rim(rgb))
        m[f'rr-{name}'] = (lambda rgb=rgb: nine_fill(rgb))
    for cc, spec in FLAGS.items():
        m[f'flag-{cc}'] = (lambda spec=spec: flag(spec))
    # ladder: last-5 pips, win/loss tinted
    m['rr-win-dim'] = lambda: nine_fill((19, 52, 36)); m['rim-win-soft'] = lambda: nine_rim((40, 160, 92))
    m['rr-loss-dim'] = lambda: nine_fill((60, 18, 26)); m['rim-loss-soft'] = lambda: nine_rim((190, 40, 62))
    m['rr-surface-row'] = lambda: nine_fill(BOX, rim=BOX_RIM)                # rows: flat, no gradient
    m['rr-surface-row-hot'] = lambda: nine_fill(BOX_HOT, rim=BOX_RIM)

    m['shade-top'] = shade_top
    m['shade-bottom'] = shade_bottom
    m['rr-shade-bottom'] = lambda: nine_ramp((0, 0, 0), lambda u: 255 * u * u * (3 - 2 * u))   # shade-bottom with a box's rounded foot (UI_NineSlice)
    m['ui-cursor'] = ui_cursor
    # white art for UI_*Tint (clan colours): a rim, and a wash rising from the bottom
    m['rim-white'] = lambda: nine_rim((255, 255, 255))
    m['rim-white-thick'] = lambda: nine_rim((255, 255, 255), 12)   # a hovered mode tile's edge, tinted its colour
    # every living / premium cover streamed at full size and native rate
    for f in sorted(os.listdir(f'{st}/covers')):
        if f.endswith('.avif') and not f.endswith('-grid.avif'):
            m[f'stream/cover-{f[:-5]}'] = (lambda f=f: stream(f'{st}/covers/{f}', 600 / 800, 16 / 300))
    m['icon-chevron-down'] = chevron_down
    m['icon-caret-down'] = caret_down
    m['icon-caret-up'] = lambda: caret_down().transpose(Image.FLIP_TOP_BOTTOM)
    m['avatar-ring-thick'] = lambda: avatar_ring((255, 255, 255), 0.06)   # the ready modal's players: ready or not, tinted
    m['avatar-anon'] = avatar_anon
    m['lb-frame-band'] = lambda: lobby_frame('band')   # the lobby's map card frame
    m['lb-frame-dark'] = lambda: lobby_frame('dark')
    for name, rgb in (('gold', (245, 180, 0)), ('silver', (212, 216, 222)), ('bronze', (208, 138, 82))):
        m[f'avatar-ring-{name}'] = (lambda rgb=rgb: avatar_ring(rgb, 0.05))
    covers = {}
    for f in sorted(os.listdir(f'{st}/covers')):
        stem, ext = os.path.splitext(f)
        if ext == '.webp' and stem.endswith('-poster'): covers.setdefault(stem[:-7], f)
        elif ext == '.webp': covers[stem] = f
    for cid, f in covers.items():
        m[f'covers/{cid}'] = (lambda f=f: profile_cover(f'{st}/covers/{f}'))
    # every animated frame streamed at its native rate (shop, cards: qwl_stream.c)
    for f in sorted(os.listdir(f'{st}/frames')):
        n = f[:-5]
        if f.endswith('.avif') and avif_timing(f'{st}/frames/{f}')[0] > 1:
            m[f'stream/frame-{n}'] = (lambda f=f: stream(f'{st}/frames/{f}', 1.0))
    for f in sorted(os.listdir(f'{st}/frames')):
        if f.endswith('-poster.webp'):
            m[f'frames/frame-{f[:-12]}'] = (lambda f=f: frame_still(f'{st}/frames/{f}'))
    # rarity colours (web: common grey, rare blue, epic violet, legendary gold, mythic red)
    for name, rgb in (('common', (139, 146, 156)), ('rare', (59, 157, 255)), ('epic', (176, 107, 255)),
                      ('legendary', (245, 178, 26)), ('mythic', (255, 65, 51))):
        m[f'rim-r-{name}'] = (lambda rgb=rgb: nine_rim(rgb))
        m[f'rr-r-{name}'] = (lambda rgb=rgb: nine_fill(rgb))
        m[f'shop-tint-r-{name}'] = (lambda rgb=rgb: shop_tint(rgb))
    m['avatar-atlas'] = lambda: avatar_atlas(st)
    m['avatar-atlas-sq'] = lambda: avatar_atlas(st, True)
    m['rim-white-6'] = lambda: nine_rim((255, 255, 255), 6)   # a square avatar's thin frame (the lobby's), tinted
    m['tier-challenger'] = lambda: copy(f'{st}/rank-tiers/challenger.webp')
    m['tier-unranked'] = lambda: copy(f'{st}/rank-tiers/unranked.webp')
    # clips: map thumbnails for the cards, the page's art
    maps_dir = os.path.join(os.path.dirname(st), 'src', 'lib', 'assets')
    for f in sorted(os.listdir(maps_dir)):
        if f.endswith('.webp'):
            m[f'clipthumb/{f[:-5]}'] = (lambda f=f: clip_thumb(f'{maps_dir}/{f}'))
            m[f'clipround/{f[:-5]}'] = (lambda f=f: clip_thumb(f'{maps_dir}/{f}', all_corners=True))
            m[f'clipflat/{f[:-5]}'] = (lambda f=f: clip_thumb(f'{maps_dir}/{f}', r=0, all_corners=True))   # square: rounded where drawn (UI_PicRounded)
    m['clipthumb/_none'] = lambda: clip_thumb(None)
    m['clipround/_none'] = lambda: clip_thumb(None, all_corners=True)
    m['clipflat/_none'] = lambda: clip_thumb(None, r=0, all_corners=True)
    for f in sorted(os.listdir(maps_dir)):
        if f.endswith('.webp'):
            m[f'mapshot/{f[:-5]}'] = (lambda f=f: map_shot(f'{maps_dir}/{f}'))
    m['mapshot/_none'] = lambda: map_shot(None)
    for f in sorted(os.listdir(maps_dir)):
        if f.endswith('.webp'):
            m[f'mapcard/{f[:-5]}'] = (lambda f=f: map_card(f'{maps_dir}/{f}'))
    m['mapcard/_none'] = lambda: map_card(None)
    m['ring-arc'] = ring_arc
    m['ring-arc-mono'] = lambda: greyscale(ring_arc())   # ...in grey (unranked)
    m['stage-poly'] = stage_poly
    m['stage-poly-facets'] = stage_poly_facets   # the ranking tile's: its facets one by one (and generated/qwl_facets.h)
    m['slant-cap-r'] = lambda: slant_cap().transpose(Image.ROTATE_180)        # a tab's left end
    m['slant-cap-v'] = lambda: slant_cap().transpose(Image.FLIP_TOP_BOTTOM)   # ...and its right
    m['solid-white'] = lambda: Image.new('RGBA', (8, 8), (255, 255, 255, 255))
    m['facet-up'] = facet
    m['facet-soft-up'] = facet_soft
    m['facet-soft-down'] = lambda: facet_soft().transpose(Image.FLIP_TOP_BOTTOM)
    m['light-band'] = light_band
    # PLAY's mode tiles (qwl_page_play.c's pl_art_t): each mode's two poses, cut
    # out of tools/art/<name>.png; the second also as a silhouette (its flash)
    # and in grey (still, not picked). holes / seam: keyed_cutout's, where
    # figures stand close (the gaps between them go); flip: the first pose
    # mirrored (to face the second's way)
    for first, then, size, holes, seam, flip in (
            ('warrior-leap', 'warrior-punch', (512, 768), 0, 15, False),        # 1ON1 (and the default)
            ('warrior-stand', 'warrior-aim', (512, 768), 0, 15, True),          # AIM
            ('buddies-back', 'buddies-front', (512, 768), 3000, 15, False),     # 2ON2: the two of them
            ('squad-line', 'squad-salute', (768, 576), 600, 9, False)):         # 4ON4, 4ON4 X: four, landscape
        cut = dict(size=size, holes=holes, seam=seam)
        m[f'play/{first}'] = (lambda n=first, c=cut: play_mode_art(n, **c).transpose(Image.FLIP_LEFT_RIGHT)) if flip \
            else (lambda n=first, c=cut: play_mode_art(n, **c))
        m[f'play/{then}'] = lambda n=then, c=cut: play_mode_art(n, **c)
        m[f'play/{then}-mask'] = lambda n=then, c=cut: play_mode_mask(n, **c)
        m[f'play/{then}-mono'] = lambda n=then, c=cut: play_mode_mono(n, **c)
    m['play/paint-rise'] = paint_rise   # behind the art as it plays: bands rising into the box (tinted the mode's colour)...
    for f in range(PAINT_FRAMES):
        m[f'play/paint-white-{f:02d}'] = lambda f=f: paint_stroke(f, (1.0, -0.35), (0.6, 1.35), 0.75, 23, dry=0.9, taper=0.15)   # ...then a broad white strip painted down its right
    m['facet-down'] = lambda: facet().transpose(Image.FLIP_TOP_BOTTOM)
    m['tourn/stage-mono'] = lambda: mono_stage(f'{st}/tournament-bg.webp', (1920, 760))
    art = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'art')
    m['tourn/stage-color'] = lambda: color_stage(f'{art}/tournament-stage.png', (1920, 860))
    for rx in ('fire', 'gg', 'wow', 'laugh', 'clap', 'sad', 'poo'):   # a clip's reactions (Twemoji, CC-BY 4.0: tools/art/react/LICENSE.md)
        m[f'react/{rx}'] = (lambda rx=rx: Image.open(f'{art}/react/{rx}.png').convert('RGBA'))
    for i, fx in enumerate((0.08, 0.5, 0.92)):
        m[f'tourn/poster-color{i}'] = (lambda fx=fx: color_stage(f'{art}/tournament-stage.png', (600, 760), dim=0.6, center_dim=0.0, fade_top=0, fade_bottom=0.55, r=26, focus_x=fx))
    m['tourn/poster-mono'] = lambda: mono_stage(f'{st}/tournament-bg.webp', (600, 760), fade_top=0, fade_bottom=0.5, r=26)
    for kind in ('cloth', 'trim', 'folds', 'sheen', 'shadow', 'bar', 'pat0', 'pat1', 'pat2', 'pat3'):
        m[f'banner/{kind}'] = (lambda kind=kind: banner_layer(kind))
    # profile tabs: feat emblems, mastery tracks, item / weapon renders, relics
    for f in sorted(os.listdir(f'{st}/achievements')):
        if f.endswith('.webp'):
            m[f'ach/{f[12:-5]}'] = (lambda f=f: ach_badge(f'{st}/achievements/{f}'))   # (the black round a rounded frame cleared)
    for f in sorted(os.listdir(f'{st}/mastery')):
        if f.endswith('.webp'):
            m[f'mastery/{f[8:-5]}'] = (lambda f=f: copy(f'{st}/mastery/{f}'))
    for f in sorted(os.listdir(f'{st}/items')):
        if f.endswith('.webp'):
            m[f'items/{f[:-5]}'] = (lambda f=f: copy(f'{st}/items/{f}'))
    for f in sorted(os.listdir(f'{st}/relics')):
        if f.endswith('.webp'):
            m[f'relics/{f[:-5]}'] = (lambda f=f: copy(f'{st}/relics/{f}'))
    m['diamond'] = lambda: diamond(False)
    m['diamond-ring'] = lambda: diamond(True)
    # every UI_Circle: a smooth white disc, tinted (the engine's fill is aliased)
    m['disc'] = lambda: Image.merge('RGBA', (*[Image.new('L', (256, 256), 255)] * 3, ellipse_mask((256, 256))))
    m['glow-white'] = lambda: radial((256, 160), (255, 255, 255), 150, 2.0)
    m['edge-glare'] = edge_glare   # the lobby's sides: their colour's glare at the screen's edges
    m['edge-glare-r'] = lambda: edge_glare().transpose(Image.FLIP_LEFT_RIGHT)
    m['edge-beam'] = edge_beam   # ...and the beams reaching in off them
    m['edge-beam-r'] = lambda: edge_beam().transpose(Image.FLIP_LEFT_RIGHT)
    m['beam-up'] = lambda: edge_beam().transpose(Image.ROTATE_90)     # ...stood up: a map drawn landing, its column's beams shooting up off it...
    m['beam-down'] = lambda: edge_beam().transpose(Image.ROTATE_270)  # ...and down
    for sd_ in EDGELIVE:   # the series' score: each side's light standing on its edge of the screen (the right's flipped)
        for kd_ in ('beams', 'shine'):
            m[f'edgelive-{sd_}-{kd_}'] = (lambda sd_=sd_, kd_=kd_: edgelive(sd_, kd_))
            if sd_ != 'white':
                m[f'edgelive-{sd_}-{kd_}-r'] = (lambda sd_=sd_, kd_=kd_: edgelive_r(sd_, kd_))
    m['vs-mark'] = vs_mark   # the way into a game: VS
    m['vs-mark-white'] = lambda: _white(vs_mark().getchannel('A'))   # ...white-hot, as the blast gives birth to it
    m['fuse-flare'] = fuse_flare   # the lobby's countdown: its bars' burning ends
    # a smooth vertical ramp, transparent at the top to solid at the foot (white, tinted)
    m['ramp'] = lambda: vramp(8, 512, lambda t: 255 * t * t * (3 - 2 * t), (255, 255, 255))
    m['ramp-x'] = lambda: vramp(8, 512, lambda t: 255 * t ** 2.2, (255, 255, 255)).transpose(Image.ROTATE_90)   # nothing at its left, white at its right, rising late...
    m['ramp-x-r'] = lambda: m['ramp-x']().transpose(Image.FLIP_LEFT_RIGHT)                                      # ...and the other way
    m['dot-tile'] = dot_tile                                                                                  # a fine dot grid, tiled (PLAY's custom lobby: the teams' ground)
    # left to right: full at the left edge easing out (a result's colour across a row)
    m['hwash'] = lambda: vramp(8, 512, lambda t: 255 * (1 - t) ** 2, (255, 255, 255)).transpose(Image.ROTATE_90)
    m['vwash'] = lambda: vramp(8, 512, lambda t: 255 * t ** 2, (255, 255, 255))   # white, strongest at its foot (a light from below, tinted)
    m['ramp-down'] = lambda: vramp(8, 512, lambda t: 255 * (1 - t) ** 2, (255, 255, 255))   # white, strongest at its top, easing out down it (a colour washing down a tile, tinted)
    m['relic-beam'] = relic_beam
    m['relic-shaft'] = relic_shaft
    return m

def dot_tile(n=8, side=256, r=2.6):
    """n x n white dots on a transparent square, one in the middle of each cell (drawn
    4x and scaled down, so they're round): tiled edge to edge, a grid with no seams."""
    ss = 4
    im = Image.new('RGBA', (side * ss, side * ss), (255, 255, 255, 0))
    d = ImageDraw.Draw(im)
    step = side * ss / n
    for i in range(n):
        for j in range(n):
            cx, cy = (i + 0.5) * step, (j + 0.5) * step
            d.ellipse((cx - r * ss, cy - r * ss, cx + r * ss, cy + r * ss), fill=(255, 255, 255, 255))
    return im.resize((side, side), Image.LANCZOS)


def bake_inputs(static, scale):
    """What a full bake is made from, as baked.from's lines: the scale, then
    '<sha1>  <input>/<path>' for every file of this script, tools/art, tools/fonts,
    the committed art copied in before it (assets/qwleague) and the web's static files."""
    here = os.path.dirname(os.path.abspath(__file__))
    roots = [('tools/qwl_assets.py', os.path.abspath(__file__)), ('tools/art', os.path.join(here, 'art')),
             ('tools/fonts', os.path.join(here, 'fonts')), ('assets/qwleague', os.path.join(here, '..', 'assets', 'qwleague')),
             ('frontend/static', static)]
    lines = ['scale %g' % scale]
    for name, root in roots:
        files = [(name, root)] if os.path.isfile(root) else sorted(
            (name + '/' + os.path.relpath(os.path.join(d, f), root).replace(os.sep, '/'), os.path.join(d, f))
            for d, _, fs in os.walk(root) for f in fs)
        for rel, path in files:
            with open(path, 'rb') as f: lines.append('%s  %s' % (hashlib.sha1(f.read()).hexdigest(), rel))
    return lines

def check_bake(static, out, scale):
    """--check: 0 when out's last full bake was made from what's here now, else 1 and what changed."""
    rec = os.path.join(out, 'baked.from')
    if not os.path.isdir(static):
        print(f'!! no web static files at {static} (QWL_WEB: the web app checkout)', file=sys.stderr); return 1
    if not os.path.exists(rec):
        print(f'!! {out} has no record of what it was baked from: bake it (tools/qwl_dev.sh assets)', file=sys.stderr); return 1
    with open(rec) as f: was = set(f.read().splitlines())
    moved = sorted({line.split('  ', 1)[-1] for line in was ^ set(bake_inputs(static, scale))})
    if not moved: return 0
    print('!! %s is stale, %d of what it was baked from changed since: %s%s\n   bake it again (tools/qwl_dev.sh assets)'
          % (out, len(moved), ', '.join(moved[:8]), ' ...' if len(moved) > 8 else ''), file=sys.stderr)
    return 1

def main():
    global SCALE
    ap = argparse.ArgumentParser()
    ap.add_argument('static'); ap.add_argument('gamedir')
    ap.add_argument('--scale', type=float, default=3.0)   # native at 4K
    ap.add_argument('--only', default='')
    ap.add_argument('--check', action='store_true')
    a = ap.parse_args()
    SCALE = a.scale
    out = os.path.join(a.gamedir, 'gfx', 'qwl')
    if a.check: sys.exit(check_bake(a.static.rstrip('/'), out, SCALE))
    os.makedirs(out, exist_ok=True)
    only = set(filter(None, a.only.split(',')))
    made_from = None if only else bake_inputs(a.static.rstrip('/'), SCALE)   # before the bake: an input changed during it is a change
    jobs = manifest(a.static.rstrip('/'))
    done = 0
    metas = {}
    index = os.path.join(out, 'stream', 'streams.txt')   # every stream's shape (qwl_stream.c): kept across partial bakes
    streams = {}
    if only and os.path.exists(index):
        for line in open(index):
            n, a, r = line.split()
            streams[n] = {'aspect': float(a), 'radius': float(r)}
    hdr = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'src', 'qwleague', 'generated', 'qwl_anims.c')   # (its .h beside it)
    for name, build in sorted(jobs.items()):
        res = None
        if not only or name in only:
            res = build()
            done += 1
        elif name.startswith(('anim-', 'aura-rays-', 'aura-sheen-')):
            continue                          # not rebuilt: keep its old header row below
        if isinstance(res, tuple) and res and res[0] == 'stream':
            _, src, meta = res
            os.makedirs(os.path.join(out, 'stream'), exist_ok=True)
            shutil.copyfile(src, os.path.join(out, name + '.avif'))
            if os.path.isdir(os.path.join(out, name)): shutil.rmtree(os.path.join(out, name))   # the old bake's frames, a file each
            streams[name[len('stream/'):]] = meta
            continue
        if isinstance(res, tuple):
            res, metas[name] = res
        if isinstance(res, list):                 # anim_pages: one file per sheet
            for i, page in enumerate(res):
                page.save(os.path.join(out, name + ('-p%d' % i if i else '') + '.png'))
            res = None
        if res is not None:
            os.makedirs(os.path.dirname(os.path.join(out, name)), exist_ok=True)
            res.save(os.path.join(out, name + '.png'), optimize=name.startswith('covers/'))
    if streams:
        with open(index, 'w') as f:
            for n in sorted(streams): f.write('%s %.5f %.5f\n' % (n, streams[n]['aspect'], streams[n]['radius']))
    if not only:
        write_anim_header(metas, hdr)
    elif metas:
        # a partial bake: keep every other animation's row, update these
        import re
        rows = {}
        if os.path.exists(hdr):
            for n, fr, co, fp, pp in re.findall(r'\{ "([^"]+)", (\d+), (\d+), ([\d.]+)f(?:, (\d+))? \}', open(hdr).read()):
                rows[n] = {'frames': int(fr), 'cols': int(co), 'fps': float(fp), 'per_page': int(pp or 0)}
        rows.update(metas)
        write_anim_header(rows, hdr)
    # logo-mark: trim the raw render qwl_icons.mjs leaves behind (none: the
    # icons step hasn't run into this folder — the bar's logo and the splash
    # would be missing, so say so rather than bake without them)
    for raw in ('_logo-mark-raw.png', '_logo-splash-raw.png'):
        if not os.path.exists(os.path.join(out, raw)) and (not only or raw[1:-8] in only):
            print(f'!! no {raw} in {out}: run the icons step first (tools/qwl_dev.sh icons: node + a headless Chrome)', file=sys.stderr)
    raw = os.path.join(out, '_logo-mark-raw.png')
    if os.path.exists(raw) and (not only or 'logo-mark' in only):
        im = Image.open(raw).convert('RGBA')
        im = im.crop(im.getbbox()); im.save(os.path.join(out, 'logo-mark.png'))
        im.save(os.path.join(out, '_tmp.png')); whiten(os.path.join(out, '_tmp.png')).save(os.path.join(out, 'logo-mark-white.png'))
        os.remove(os.path.join(out, '_tmp.png'))
        done += 2
    raw = os.path.join(out, '_logo-splash-raw.png')   # ...and the splash's, large, trimmed and centred
    if os.path.exists(raw) and (not only or 'logo-splash' in only):   # in a square (qwl_splash.c draws it so: no size to keep in step)
        im = Image.open(raw).convert('RGBA')
        im = im.crop(im.getbbox())
        sq = Image.new('RGBA', (max(im.size),) * 2, (0, 0, 0, 0))
        sq.paste(im, ((sq.width - im.width) // 2, (sq.height - im.height) // 2))
        sq.save(os.path.join(out, 'logo-splash.png'))
        done += 1
    # the dev client (qwl_hot.c) re-reads gfx/qwl when this changes
    with open(os.path.join(out, 'baked.stamp'), 'w') as f: f.write('%f\n' % time.time())
    if made_from:   # a full bake's alone (a partial one leaves the rest as it was)
        with open(os.path.join(out, 'baked.from.tmp'), 'w') as f: f.write('\n'.join(made_from) + '\n')
        os.replace(os.path.join(out, 'baked.from.tmp'), os.path.join(out, 'baked.from'))
    print('baked %d assets into %s at %gx' % (done, out, SCALE))

if __name__ == '__main__':
    main()

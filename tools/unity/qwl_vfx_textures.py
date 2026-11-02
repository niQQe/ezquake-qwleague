#!/usr/bin/env python3
"""The textures the Unity effects (tools/unity/Assets/QWL) sample, made from code.

  tools/unity/qwl_vfx_textures.py <out dir>

Every map tiles where tiling matters (the noises scroll and distort, so they
are filtered in frequency space: periodic by construction). Shapes are white
on transparent: the VFX Essential shader colours them (Tint, vertex colour).

  T_Glow      soft round light, a hot core
  T_Ring      a thin soft ring (shockwaves)
  T_Hex       the rank badge's pointy-top hexagon, outline and glow
  T_Flare     a four-point star
  T_Beam      a vertical pillar of light, full height: hot core, wide glow, energy streaks
  T_Swirl     an energy ring seen from above: twisted ribbons wound round a soft band
  T_Flow      a disc of light streaming out from the centre, seen from above
  T_Spikes    a fan of sharp light petals bursting up and out from a point at the bottom
  T_Web       glowing ground cracks from above: jagged rings crossed by radial lines
  T_Scorch    a burnt splat from above: dark, ragged, streaking out (tinted dark, blended)
  T_Manga     a manga strike, 2x2 sheet of four shapes: hard angular zigzags, top to
              bottom. Two sheets with the same shapes: _Core (white, thin) and _Rim
              (thick, to tint): flat graphic, no soft glow.
  T_Noise     smooth tileable fBm (dissolve, distortion)
  T_Cells     tileable cellular noise: cracks and licks (dissolve)
"""
import os
import sys

import numpy as np
from PIL import Image

N = 512


def grid(n=N):
    y, x = np.mgrid[0:n, 0:n].astype(np.float32)
    return (x + 0.5) / n * 2 - 1, (y + 0.5) / n * 2 - 1


def save_alpha(path, a):
    a = np.clip(a, 0, 1)
    rgba = np.zeros(a.shape + (4,), np.uint8)
    rgba[..., :3] = 255
    rgba[..., 3] = (a * 255 + 0.5).astype(np.uint8)
    Image.fromarray(rgba).save(path)


def save_gray(path, v):
    v = (np.clip(v, 0, 1) * 255 + 0.5).astype(np.uint8)
    Image.fromarray(np.stack([v, v, v, np.full_like(v, 255)], -1)).save(path)


def glow():
    x, y = grid()
    r = np.hypot(x, y)
    return np.clip(1 - r, 0, 1) ** 2.2 * 0.75 + np.exp(-(r / 0.12) ** 2) * 0.6


def ring():
    x, y = grid()
    r = np.hypot(x, y)
    return np.exp(-((r - 0.82) / 0.05) ** 2) + 0.35 * np.exp(-((r - 0.8) / 0.14) ** 2)


def hexagon():
    x, y = grid()
    # distance to a pointy-top hexagon's edge, corners at radius 0.78
    q = np.abs(np.stack([x, y], -1))
    k = np.array([0.5, 0.8660254])   # the slanted edges' normal, pointy-top
    d = np.maximum(q[..., 0], q[..., 0] * k[0] + q[..., 1] * k[1])
    edge = np.abs(d - 0.68)
    return np.exp(-(edge / 0.018) ** 2) + 0.45 * np.exp(-(edge / 0.08) ** 2)


def flare():
    x, y = grid()
    r = np.hypot(x, y) + 1e-6
    ray = np.exp(-np.abs(x) / 0.02) * np.exp(-np.abs(y) / 0.55) + np.exp(-np.abs(y) / 0.02) * np.exp(-np.abs(x) / 0.55)
    return np.clip(ray + np.exp(-(r / 0.1) ** 2), 0, 1)


def beam():
    """Runs off the top and bottom (tiles vertically, so it can scroll); fades at the sides."""
    x, _ = grid()
    rnd = np.random.default_rng(11)
    core = np.exp(-(x / 0.035) ** 2)
    body = np.exp(-(x / 0.16) ** 2) * 0.55
    halo = np.exp(-(x / 0.42) ** 2) * 0.22
    # streaks: thin vertical lines across the body, each brightening and dimming along its length
    streaks = np.zeros_like(x)
    yy = np.linspace(0, 2 * np.pi, N, endpoint=False)[:, None]
    for _ in range(26):
        cx, w = rnd.normal(0, 0.12), rnd.uniform(0.004, 0.012)
        k, ph = rnd.integers(1, 4), rnd.uniform(0, 2 * np.pi)
        along = 0.5 + 0.5 * np.sin(k * yy + ph)    # whole periods: still tiles vertically
        streaks += np.exp(-((x - cx) / w) ** 2) * along * rnd.uniform(0.15, 0.4)
    return core + body + halo + streaks * np.exp(-(x / 0.25) ** 2)


def manga_bolt(seed, cell):
    """One strike as polylines in a cell: a trunk zigzagging down in big sharp
    angles, thick at the top and tapering, with a few short spikes off it."""
    rnd = np.random.default_rng(seed)
    pts, y, x, side = [], 0.0, cell * 0.5, rnd.choice([-1, 1])
    while y < cell:
        pts.append((x, y))
        y += rnd.uniform(0.12, 0.22) * cell
        side = -side if rnd.random() < 0.8 else side    # mostly alternating: a zigzag, not a wobble
        x = np.clip(x + side * rnd.uniform(0.1, 0.2) * cell, cell * 0.22, cell * 0.78)
    pts.append((cell * 0.5 + rnd.uniform(-0.04, 0.04) * cell, cell))
    spikes = []
    for i in rnd.choice(range(1, len(pts) - 1), size=min(3, len(pts) - 2), replace=False):
        (x0, y0), d = pts[i], rnd.choice([-1, 1])
        spikes.append([(x0, y0), (x0 + d * rnd.uniform(0.08, 0.18) * cell, y0 + rnd.uniform(0.04, 0.12) * cell)])
    return pts, spikes


def manga(rim):
    """2x2 sheet; rim: the same shapes drawn thick (tinted), else the thin white core."""
    from PIL import ImageDraw
    cell, ss = N // 2, 4
    big = Image.new("L", (N * ss, N * ss), 0)
    d = ImageDraw.Draw(big)
    for k in range(4):
        ox, oy = (k % 2) * cell * ss, (k // 2) * cell * ss
        trunk, spikes = manga_bolt(20 + k, cell)
        for line, w0 in [(trunk, 1.0)] + [(sp, 0.55) for sp in spikes]:
            for i in range(len(line) - 1):
                t = i / max(1, len(line) - 1)
                w = (0.15 if rim else 0.065) * cell * w0 * (1.0 - 0.5 * t) * ss
                a = (ox + line[i][0] * ss, oy + line[i][1] * ss)
                b = (ox + line[i + 1][0] * ss, oy + line[i + 1][1] * ss)
                d.line([a, b], fill=255, width=max(1, int(w)))
                d.ellipse([b[0] - w / 2, b[1] - w / 2, b[0] + w / 2, b[1] + w / 2], fill=255)   # sharp joints, no gaps
    return np.asarray(big.resize((N, N), Image.LANCZOS), np.float32) / 255.0


def polar():
    x, y = grid()
    return np.hypot(x, y), np.arctan2(y, x)


def swirl():
    r, th = polar()
    rnd = np.random.default_rng(7)
    band = np.exp(-((r - 0.74) / 0.12) ** 2) * 0.45
    strands = np.zeros_like(r)
    for _ in range(4):   # broad ribbons weaving in and out of the band
        n, ph = rnd.integers(2, 4), rnd.uniform(0, 2 * np.pi)
        amp, thin = rnd.uniform(0.03, 0.07), rnd.uniform(0.028, 0.045)
        centre = 0.74 + amp * np.sin(n * th + ph)
        strands += np.exp(-((r - centre) / thin) ** 2) * rnd.uniform(0.5, 1.0) * (0.6 + 0.4 * np.sin(rnd.integers(1, 4) * th + ph))
    return band + strands * 0.8


def flow():
    """Radial streaks: a smooth noise read along the angle, brightest at the centre."""
    r, th = polar()
    n = fbm(13, 2.6)
    i = ((th / (2 * np.pi) + 0.5) * N).astype(int) % N              # the angle, wrapping
    j = np.clip((np.sqrt(np.clip(r, 0, 1)) * N * 0.1).astype(int), 0, N - 1)    # streaks stretch outward
    streak = n[j, i]
    disc = np.clip(1 - r, 0, 1) ** 0.8
    return disc * (0.25 + 0.9 * streak ** 2)


def spikes():
    from PIL import ImageDraw, ImageFilter
    rnd = np.random.default_rng(17)
    ss = 4
    im = Image.new("L", (N * ss, N * ss), 0)
    d = ImageDraw.Draw(im)
    ox, oy = N * ss / 2, N * ss * 0.92
    for _ in range(26):
        side = rnd.choice([-1, 1])
        ang = np.radians(rnd.uniform(8, 82)) * side    # from vertical: a wide fan, most of them leaning out
        length = rnd.uniform(0.25, 0.48) * N * ss * (1.15 if abs(ang) > 1.0 else 1.0)
        w = rnd.uniform(0.018, 0.04) * N * ss
        tip = (ox + np.sin(ang) * length, oy - np.cos(ang) * length)
        nx, ny = np.cos(ang) * w, np.sin(ang) * w
        d.polygon([(ox - nx, oy - ny), (ox + nx, oy + ny), tip], fill=int(rnd.uniform(150, 255)))
    a = np.asarray(im.resize((N, N), Image.LANCZOS).filter(ImageFilter.GaussianBlur(2)), np.float32) / 255.0
    x, y = grid()
    core = np.exp(-((x / 0.22) ** 2 + ((y - 0.84) / 0.12) ** 2))
    return a + core


def web():
    from PIL import ImageDraw, ImageFilter
    rnd = np.random.default_rng(23)
    ss, c = 4, N * 2
    im = Image.new("L", (N * ss, N * ss), 0)
    d = ImageDraw.Draw(im)
    def at(rad, ang):
        return (c + np.cos(ang) * rad * c * 0.94, c + np.sin(ang) * rad * c * 0.94)
    spokes = 11
    base = np.sort(rnd.uniform(0, 2 * np.pi, spokes))
    for k in range(spokes):                     # radial cracks, kinked
        pts = [at(0.02, base[k])]
        for rad in np.linspace(0.15, 0.95 + rnd.uniform(-0.1, 0.05), 6):
            pts.append(at(rad, base[k] + rnd.uniform(-0.08, 0.08)))
        d.line(pts, fill=255, width=int(N * ss * 0.008))
    for rad in (0.22, 0.42, 0.62, 0.82):        # rings, jagged between the spokes
        pts = [at(rad + rnd.uniform(-0.03, 0.03), base[k % spokes] + rnd.uniform(-0.05, 0.05)) for k in range(spokes + 1)]
        d.line(pts, fill=255, width=int(N * ss * 0.006 * (1.2 - rad * 0.5)))
    sharp = np.asarray(im.resize((N, N), Image.LANCZOS), np.float32) / 255.0
    glow = np.asarray(Image.fromarray((sharp * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(5)), np.float32) / 255.0
    r, _ = polar()
    return (sharp + glow * 0.9) * np.clip(1.15 - r, 0, 1)


def scorch():
    r, th = polar()
    rnd = np.random.default_rng(29)
    n = fbm(31, 2.0)
    i = ((th / (2 * np.pi) + 0.5) * N).astype(int) % N
    reach = 0.38 + 0.5 * n[N // 2, i] ** 2                      # ragged rays of different length
    body = np.clip((reach - r) / 0.12, 0, 1)
    speck = (rnd.random(r.shape) > 0.997).astype(np.float32)
    from PIL import ImageFilter
    speck = np.asarray(Image.fromarray((speck * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(1.5)), np.float32) / 255.0 * 3
    return np.clip(body * (0.55 + 0.45 * n) + speck * (r < 0.9), 0, 1)


def fbm(seed, beta=2.2):
    """White noise shaped to 1/f^beta: smooth, and periodic since it lives in frequency space."""
    rnd = np.random.default_rng(seed)
    f = np.fft.fftfreq(N)
    fx, fy = np.meshgrid(f, f)
    amp = np.hypot(fx, fy)
    amp[0, 0] = 1
    spec = np.fft.fft2(rnd.standard_normal((N, N))) / amp ** (beta / 2)
    spec[0, 0] = 0
    v = np.real(np.fft.ifft2(spec))
    v = (v - v.mean()) / (v.std() * 4) + 0.5
    return np.clip(v, 0, 1)


def cells(seed, n=28):
    """Distance to the nearest of n points, wrapping at the edges (F2 - F1: bright cell walls)."""
    rnd = np.random.default_rng(seed)
    pts = rnd.random((n, 2))
    y, x = np.mgrid[0:N, 0:N].astype(np.float32) / N
    d = []
    for px, py in pts:
        dx = np.abs(x - px); dx = np.minimum(dx, 1 - dx)
        dy = np.abs(y - py); dy = np.minimum(dy, 1 - dy)
        d.append(np.hypot(dx, dy))
    d = np.sort(np.stack(d), axis=0)
    v = (d[1] - d[0]) * n ** 0.5 * 1.6
    return np.clip(v, 0, 1)


def main():
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    save_alpha(os.path.join(out, "T_Glow.png"), glow())
    save_alpha(os.path.join(out, "T_Ring.png"), ring())
    save_alpha(os.path.join(out, "T_Hex.png"), hexagon())
    save_alpha(os.path.join(out, "T_Flare.png"), flare())
    save_alpha(os.path.join(out, "T_Beam.png"), beam())
    save_alpha(os.path.join(out, "T_Swirl.png"), swirl())
    save_alpha(os.path.join(out, "T_Flow.png"), flow())
    save_alpha(os.path.join(out, "T_Spikes.png"), spikes())
    save_alpha(os.path.join(out, "T_Web.png"), web())
    save_alpha(os.path.join(out, "T_Scorch.png"), scorch())
    save_alpha(os.path.join(out, "T_Manga_Core.png"), manga(False))
    save_alpha(os.path.join(out, "T_Manga_Rim.png"), manga(True))
    save_gray(os.path.join(out, "T_Noise.png"), fbm(3))
    save_gray(os.path.join(out, "T_Cells.png"), cells(5))


if __name__ == "__main__":
    main()

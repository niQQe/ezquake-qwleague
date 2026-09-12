#!/usr/bin/env python3
"""Bake the start screen's art from the web app's static assets into PNGs the
engine can draw directly. Rounded corners, gradients and glows are baked in
because the 2D API has no clipping or gradients.

    python3 tools/qwl_assets.py <qwleague/frontend/static> <gamedir>

Writes <gamedir>/gfx/qwl/*.png. Everything is authored at 2x the canvas size it
is drawn at (the canvas is 720 units tall) so it stays sharp at 1440p.
"""
import os, sys
from PIL import Image, ImageDraw, ImageFilter, ImageChops

ACCENT = (255, 59, 31)
BG = (8, 8, 10)

def rounded_mask(size, r):
    m = Image.new('L', size, 0)
    ImageDraw.Draw(m).rounded_rectangle((0, 0, size[0] - 1, size[1] - 1), r, fill=255)
    return m

def cover(im, size):
    """object-fit: cover, centre crop."""
    w, h = im.size; tw, th = size
    s = max(tw / w, th / h)
    im = im.resize((round(w * s), round(h * s)), Image.LANCZOS)
    x = (im.width - tw) // 2; y = (im.height - th) // 2
    return im.crop((x, y, x + tw, y + th))

def bottom_fade(im, start=0.45, color=BG, strength=0.92):
    """Darken towards the bottom so a label reads on top of the art."""
    w, h = im.size
    grad = Image.new('L', (1, h), 0)
    for y in range(h):
        t = max(0.0, (y / h - start) / (1 - start))
        grad.putpixel((0, y), int(255 * strength * (t ** 1.4)))
    grad = grad.resize((w, h))
    return Image.composite(Image.new('RGB', (w, h), color), im, grad)

def mode_card(src, out, size=(352, 472), r=28):
    im = cover(Image.open(src).convert('RGB'), size)
    im = bottom_fade(im, start=0.40)
    im.putalpha(rounded_mask(size, r))
    im.save(out)

def identity_card(src, out, size=(352, 360), r=28):
    im = cover(Image.open(src).convert('RGB'), size)
    dark = Image.new('RGB', size, BG)
    im = Image.blend(im, dark, 0.55)
    im = bottom_fade(im, start=0.2, strength=0.8)
    im.putalpha(rounded_mask(size, r))
    im.save(out)

def invite_slot(out, size=(352, 360), r=28, dash=16):
    im = Image.new('RGBA', size, (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle((1, 1, size[0] - 2, size[1] - 2), r, outline=(58, 58, 69, 255), width=3)
    # dashes: punch gaps out of the outline with a rotated stripe mask
    stripes = Image.new('L', size, 255)
    sd = ImageDraw.Draw(stripes)
    for i in range(-size[1], size[0] + size[1], dash * 2):
        sd.polygon([(i, 0), (i + dash, 0), (i + dash - size[1], size[1]), (i - size[1], size[1])], fill=0)
    a = ImageChops.multiply(im.getchannel('A'), stripes)
    im.putalpha(a)
    im.save(out)

def avatar(src, out, size=(192, 192), r=44):
    im = cover(Image.open(src).convert('RGB'), size)
    im.putalpha(rounded_mask(size, r))
    im.save(out)

def backdrop(src, out, size=(1920, 1080)):
    im = cover(Image.open(src).convert('RGB'), size)
    im = Image.blend(im, Image.new('RGB', size, BG), 0.72)
    # web recipe: accent radial glow at the top centre, fade to bg at the foot
    w, h = size
    glow = Image.new('L', size, 0)
    gd = ImageDraw.Draw(glow)
    for i in range(40, 0, -1):
        rx, ry = int(w * 0.36 * i / 40), int(h * 0.30 * i / 40)
        gd.ellipse((w // 2 - rx, -ry * 0.6 - ry, w // 2 + rx, -ry * 0.6 + ry), fill=int(255 * 0.09 * (1 - i / 40) ** 0.5))
    glow = glow.filter(ImageFilter.GaussianBlur(60))
    im = Image.composite(Image.new('RGB', size, ACCENT), im, glow)
    im = bottom_fade(im, start=0.55, strength=0.85)
    # dot pattern at 5%
    dots = Image.new('L', size, 0)
    dd = ImageDraw.Draw(dots)
    for y in range(0, h, 14):
        for x in range(0, w, 14):
            dd.point((x, y), fill=255)
    im = Image.composite(Image.new('RGB', size, (232, 232, 234)), im, dots.point(lambda v: v * 0.06))
    im.save(out)

def glow(out, size=(768, 384), color=ACCENT, alpha=0.55):
    im = Image.new('RGBA', size, color + (0,))
    a = Image.new('L', size, 0)
    d = ImageDraw.Draw(a)
    w, h = size
    for i in range(24, 0, -1):
        d.ellipse((w / 2 - w / 2 * i / 24, h / 2 - h / 2 * i / 24, w / 2 + w / 2 * i / 24, h / 2 + h / 2 * i / 24), fill=int(255 * alpha * (1 - i / 24) ** 1.6))
    a = a.filter(ImageFilter.GaussianBlur(40))
    im.putalpha(a)
    im.save(out)

def nine_slice_fill(out, color, size=96, r=32):
    """Solid rounded rect drawn with NineSlice(): corners are the outer third."""
    im = Image.new('RGBA', (size, size), (0, 0, 0, 0))
    ImageDraw.Draw(im).rounded_rectangle((0, 0, size - 1, size - 1), r, fill=color + (255,))
    im.save(out)

def nine_slice_rim(out, color, size=96, r=32, stroke=4):
    im = Image.new('RGBA', (size, size), (0, 0, 0, 0))
    ImageDraw.Draw(im).rounded_rectangle((0, 0, size - 1, size - 1), r, outline=color + (255,), width=stroke)
    im.save(out)

def play_icon(out, size=(64, 64)):
    im = Image.new('RGBA', size, (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.polygon([(16, 8), (56, 32), (16, 56)], fill=(255, 255, 255, 255))
    im.save(out)

def main(static, gamedir):
    out = os.path.join(gamedir, 'gfx', 'qwl'); os.makedirs(out, exist_ok=True)
    for mode, art in [('1on1', 'mode-1on1'), ('2on2', 'mode-2on2'), ('4on4', 'mode-4on4'),
                      ('2on2at', 'mode-clan2on2'), ('4on4at', 'mode-clan4on4')]:
        mode_card(f'{static}/modes/{art}.webp', f'{out}/mode-{mode}.png')
    identity_card(f'{static}/covers/cover-1.webp', f'{out}/card-cover.png')
    invite_slot(f'{out}/card-invite.png')
    avatar(f'{static}/avatars/avatar-default-1.webp', f'{out}/avatar.png')
    Image.open(f'{static}/frames/gilt-poster.webp').convert('RGBA').save(f'{out}/frame-gilt.png')
    Image.open(f'{static}/logo-symbol.webp').convert('RGBA').save(f'{out}/logo-symbol.png')
    backdrop(f'{static}/mm-bg.webp', f'{out}/backdrop.png')
    glow(f'{out}/glow-accent.png')
    play_icon(f'{out}/icon-play.png')
    for name, col in [('accent', ACCENT), ('accent-hot', (255, 90, 60)), ('surface', (20, 20, 26)),
                      ('surface-hi', (27, 27, 34)), ('bg', BG)]:
        nine_slice_fill(f'{out}/rr-{name}.png', col)
    for name, col in [('accent', ACCENT), ('strong', (58, 58, 69)), ('win', (52, 217, 119))]:
        nine_slice_rim(f'{out}/rim-{name}.png', col)
    print('baked', sorted(os.listdir(out)))

if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2])

#!/usr/bin/env python3
"""A UI effect rendered into a sprite sheet for the client's VFX Lab.

  tools/qwl_vfx.py <effect> [--engine blender|unity] [--size 480] [--frames 60] [--fps 30] [--seed 7]

The effect is built from code and rendered frame by frame into <work>/<effect>/:

  blender  headless Blender (tools/blender/qwl_vfx_build.py): emitters keyed per frame
  unity    headless Unity (tools/unity/Assets/QWL): Shuriken particle systems on the
           VFX Essential shader (dissolve, distortion, HDR glow into bloom). The
           sources are synced into the Unity project (--unity-project), the
           textures made there (tools/unity/qwl_vfx_textures.py, and the generated
           ones of tools/art/vfx-tex: tools/unity/qwl_vfx_texgen.py), then the
           editor builds the effect and captures it in play mode on a fixed clock.

The frames become

  tools/art/vfx/<effect>.png    the sprite sheet (light on black: the UI adds it)
  tools/art/vfx/<effect>.json   its frames / cols / fps

which tools/qwl_assets.py bakes as gfx/qwl/vfx-<effect> (`tools/qwl_assets.py
<static> <game>/qw --only vfx-<effect>`, or this script's --bake). It also
writes <work>/<effect>-review.png: every few frames tiled, each labelled with
its frame and time, to look at and judge before the next round.

Defaults: --work /mnt/d/qwl-ezquake/vfx-render, --blender $QWL_BLENDER or
Blender 5.2's default install, --unity $QWL_UNITY or Unity 6000.6.7f1's,
--unity-project /mnt/d/qwl-vfx-unity.
"""
import argparse
import glob
import json
import os
import shutil
import subprocess
import sys

import numpy as np
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
BLENDER = "/mnt/c/Program Files/Blender Foundation/Blender 5.2/blender.exe"
UNITY = "/mnt/c/Program Files/Unity/Hub/Editor/6000.6.7f1/Editor/Unity.exe"
ATLAS_MAX = 4096          # as qwl_assets.py's
EDGE = 0.06               # each frame fades to black over this much of its side: nothing is cut at a cell's edge
REVIEW_COLS = 6
REVIEW_CELL = 320
REVIEW_GROUND = (22, 22, 28)  # what the client draws it over: the page's dark


def winpath(path):
    return subprocess.check_output(["wslpath", "-w", path], text=True).strip()


def fresh(frames_dir):
    os.makedirs(frames_dir, exist_ok=True)
    for old in glob.glob(os.path.join(frames_dir, "*.png")):
        os.remove(old)


def render_blender(a, frames_dir):
    fresh(frames_dir)
    cmd = [a.blender, "-b", "--factory-startup", "--python", winpath(os.path.join(HERE, "blender", "qwl_vfx_build.py")), "--",
           "--effect", a.effect, "--out", winpath(frames_dir), "--size", str(a.size), "--frames", str(a.frames),
           "--fps", str(a.fps), "--seed", str(a.seed)]
    run = subprocess.run(cmd, capture_output=True, text=True)
    frames = sorted(glob.glob(os.path.join(frames_dir, "*.png")))
    if run.returncode or len(frames) != a.frames:
        sys.exit("qwl_vfx: Blender failed (%d of %d frames)\n%s%s" % (len(frames), a.frames, run.stdout[-3000:], run.stderr[-3000:]))
    return frames


def edge_mask(size):
    t = np.minimum(np.arange(size), np.arange(size)[::-1]) / (EDGE * size)
    k = np.clip(t, 0, 1)
    k = k * k * (3 - 2 * k)
    return np.minimum.outer(k, k)[..., None]


def render_unity(a, frames_dir):
    fresh(frames_dir)
    qwl = os.path.join(a.unity_project, "Assets", "QWL")
    # generated in the project (materials, prefabs, settings, textures) or Unity's own (.meta): kept
    subprocess.run(["rsync", "-a", "--delete", "--exclude", "*.meta", "--exclude", "/Settings/", "--exclude", "/Materials/",
                    "--exclude", "/Effects/", "--exclude", "/Textures/", "--exclude", "/Capture.unity",
                    os.path.join(HERE, "unity", "Assets", "QWL") + "/", qwl + "/"], check=True)
    subprocess.run([sys.executable, os.path.join(HERE, "unity", "qwl_vfx_textures.py"), os.path.join(qwl, "Textures")], check=True)
    for t in glob.glob(os.path.join(HERE, "art", "vfx-tex", "*.png")):
        shutil.copy2(t, os.path.join(qwl, "Textures"))
    log = os.path.join(a.work, a.effect + "-unity.log")
    cmd = [a.unity, "-batchmode", "-projectPath", winpath(a.unity_project), "-executeMethod", "QwlVfxCapture.Run",
           "-logFile", winpath(log), "-qwlEffect", a.effect, "-qwlOut", winpath(frames_dir), "-qwlSize", str(a.size),
           "-qwlFrames", str(a.frames), "-qwlFps", str(a.fps), "-qwlSeed", str(a.seed)]
    cmd += (["-qwlOnly", a.only] if a.only else []) + (["-qwlNoPost"] if a.no_post else [])
    run = subprocess.run(cmd, capture_output=True, text=True)
    frames = sorted(glob.glob(os.path.join(frames_dir, "*.png")))
    if run.returncode or len(frames) != a.frames:
        errs = [l for l in open(log, errors="replace") if "error" in l.lower() or "qwl:" in l] if os.path.exists(log) else []
        sys.exit("qwl_vfx: Unity failed (%d of %d frames, exit %d), log %s\n%s" % (len(frames), a.frames, run.returncode, log, "".join(errs[-40:])))
    return frames


def straight(path, mask):
    """A frame as rendered (colour premultiplied: light added over a clear, smoke
    blended) -> straight alpha for the client's normal blend. Light has no alpha
    of its own, so a pixel is at least as opaque as it is bright: drawn over the
    page it comes out as rendered over black, and lights what's under it."""
    fr = np.asarray(Image.open(path).convert("RGBA"), dtype=np.float32) / 255.0
    rgb = fr[..., :3] * mask
    a = np.maximum(fr[..., 3:] * mask, rgb.max(axis=2, keepdims=True))
    out = np.concatenate([np.clip(rgb / np.maximum(a, 1e-4), 0, 1), a], axis=2)
    return Image.fromarray((out * 255 + 0.5).astype(np.uint8), "RGBA")


def sheet(frames, size):
    mask = edge_mask(size)
    cols = min(len(frames), ATLAS_MAX // size)
    rows = (len(frames) + cols - 1) // cols
    if rows * size > ATLAS_MAX:
        sys.exit("qwl_vfx: %d frames of %dpx don't fit a %d sheet" % (len(frames), size, ATLAS_MAX))
    im = Image.new("RGBA", (cols * size, rows * size), (0, 0, 0, 0))
    for i, f in enumerate(frames):
        im.paste(straight(f, mask), ((i % cols) * size, (i // cols) * size))
    return im, cols


def review(frames, fps, path):
    """Every few frames, tiled with frame / time labels: what to judge a round by."""
    step = max(1, len(frames) // (REVIEW_COLS * 4))
    pick = list(range(0, len(frames), step))
    rows = (len(pick) + REVIEW_COLS - 1) // REVIEW_COLS
    im = Image.new("RGB", (REVIEW_COLS * REVIEW_CELL, rows * REVIEW_CELL), (60, 60, 60))
    d = ImageDraw.Draw(im)
    mask = None
    for j, i in enumerate(pick):
        x, y = (j % REVIEW_COLS) * REVIEW_CELL, (j // REVIEW_COLS) * REVIEW_CELL
        fr = Image.open(frames[i])
        mask = mask if mask is not None else edge_mask(fr.width)
        shown = Image.alpha_composite(Image.new("RGBA", fr.size, REVIEW_GROUND + (255,)), straight(frames[i], mask))
        im.paste(shown.convert("RGB").resize((REVIEW_CELL - 2, REVIEW_CELL - 2), Image.LANCZOS), (x + 1, y + 1))
        d.text((x + 6, y + 4), "f%02d  %.2fs" % (i, i / fps), fill=(150, 150, 150))
    im.save(path)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("effect")
    ap.add_argument("--engine", choices=("blender", "unity"), default="blender")
    ap.add_argument("--size", type=int, default=480)
    ap.add_argument("--frames", type=int, default=60)
    ap.add_argument("--fps", type=float, default=30.0)
    ap.add_argument("--seed", type=int, default=7)
    ap.add_argument("--work", default="/mnt/d/qwl-ezquake/vfx-render")
    ap.add_argument("--blender", default=os.environ.get("QWL_BLENDER", BLENDER))
    ap.add_argument("--unity", default=os.environ.get("QWL_UNITY", UNITY))
    ap.add_argument("--unity-project", default="/mnt/d/qwl-vfx-unity")
    ap.add_argument("--only", help="unity: render one layer of the effect (review only: the sheet isn't written)")
    ap.add_argument("--no-post", action="store_true", help="unity: no bloom / tonemapping (review only)")
    ap.add_argument("--bake", action="store_true", help="then bake it into the game folder and dist/ (qwl_assets.py --only)")
    a = ap.parse_args()

    os.makedirs(a.work, exist_ok=True)
    frames = (render_unity if a.engine == "unity" else render_blender)(a, os.path.join(a.work, a.effect))
    if a.only or a.no_post:   # a look at a piece: the review sheet, nothing baked
        rv = os.path.join(a.work, a.effect + "-review.png")
        review(frames, a.fps, rv)
        print("qwl_vfx: %s (partial), review %s" % (a.effect, rv))
        return
    im, cols = sheet(frames, a.size)
    art = os.path.join(HERE, "art", "vfx")
    os.makedirs(art, exist_ok=True)
    im.save(os.path.join(art, a.effect + ".png"), optimize=True)
    with open(os.path.join(art, a.effect + ".json"), "w") as f:
        json.dump({"frames": len(frames), "cols": cols, "fps": a.fps}, f)
    rv = os.path.join(a.work, a.effect + "-review.png")
    review(frames, a.fps, rv)
    print("qwl_vfx: %s, %d frames -> tools/art/vfx/%s.png; review %s" % (a.effect, len(frames), a.effect, rv))
    if a.bake:
        static = os.path.join(os.environ.get("QWL_WEB", os.path.expanduser("~/qwleague")), "frontend", "static")
        for d in (os.path.join(os.environ.get("QWL_GAME", "/mnt/d/qwl-ezquake"), "qwleague"), os.path.join(REPO, "dist", "qwleague", "qwleague")):
            subprocess.run([sys.executable, os.path.join(HERE, "qwl_assets.py"), static, d, "--only", "vfx-" + a.effect], check=True)


if __name__ == "__main__":
    main()

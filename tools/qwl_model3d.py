#!/usr/bin/env python3
"""A Meshy model into the QWLeague UI as a live 3D model (src/qwleague/engine/qwl_model3d.h).

  tools/qwl_model3d.py <meshy.zip> <name> [--dir relics] [--tris 150000] [--size 2048]

<meshy.zip> is Meshy's textured FBX download (the zip with the .fbx and its
texture / metallic / roughness / normal PNGs). Its files are unpacked into
<work>/source/<dir>/<name>/; Blender (headless, tools/blender/qwl_model3d_build.py)
cuts the mesh to --tris triangles, bakes the full mesh's detail into a normal
map and writes <name>.md3 + <name>.png, _norm.png, _spec.png into
<work>/export/progs/<dir>/; those are copied into assets/qwleague/progs/<dir>/ (tracked:
`tools/qwl_dev.sh assets` installs them on any checkout), <game>/qwleague/progs/<dir>/
and dist/qwleague/qwleague/progs/<dir>/ (what the client package packs). Commit the
assets/ copy. The UI draws it
with UI_Model(..., "progs/<dir>/<name>.md3", ...).

  tools/qwl_model3d.py --install <name> [--dir relics]
      Only copy an already built model into the game folder and dist/.

Defaults: --work /mnt/d/qwl-models (D:\\qwl-models), --game $QWL_GAME or
/mnt/d/qwl-ezquake, --blender $QWL_BLENDER or Blender 5.2's default install.
"""
import argparse
import glob
import os
import shutil
import subprocess
import sys
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
BLENDER = "/mnt/c/Program Files/Blender Foundation/Blender 5.2/blender.exe"
SUFFIXES = (".md3", ".png", "_norm.png", "_spec.png", ".rig")


def winpath(path):
    return subprocess.check_output(["wslpath", "-w", path], text=True).strip()


def unpack(zip_path, dest):
    """Meshy's zip into dest (flattened); returns the .fbx."""
    if os.path.isdir(dest):
        shutil.rmtree(dest)
    os.makedirs(dest)
    with zipfile.ZipFile(zip_path) as z:
        for info in z.infolist():
            name = os.path.basename(info.filename)
            if info.is_dir() or not name or name.startswith("."):
                continue
            with z.open(info) as src, open(os.path.join(dest, name), "wb") as out:
                shutil.copyfileobj(src, out)
    fbx = glob.glob(os.path.join(dest, "*.fbx"))
    if len(fbx) != 1:
        sys.exit("qwl_model3d: expected one .fbx in %s, found %d" % (zip_path, len(fbx)))
    return fbx[0]


def build(fbx, out, name, shader, tris, size, blender):
    os.makedirs(out, exist_ok=True)
    cmd = [blender, "-b", "--factory-startup", "--python", winpath(os.path.join(HERE, "blender", "qwl_model3d_build.py")),
           "--", "--fbx", winpath(fbx), "--out", winpath(out), "--name", name, "--shader", shader,
           "--tris", str(tris), "--size", str(size)]
    run = subprocess.run(cmd, capture_output=True, text=True)
    for line in run.stdout.splitlines():
        if line.startswith("qwl_model3d") or "Error" in line:
            print(line)
    if run.returncode or not os.path.exists(os.path.join(out, name + ".md3")):
        sys.exit("qwl_model3d: Blender failed\n" + run.stdout[-2000:] + run.stderr[-2000:])


def install(out, name, rel, game):
    for dest in (os.path.join(REPO, "assets", "qwleague", rel), os.path.join(game, "qwleague", rel),
                 os.path.join(REPO, "dist", "qwleague", "qwleague", rel)):
        os.makedirs(dest, exist_ok=True)
        # the model and its maps, and each further surface's (<name>_<part>.png ...,
        # and a part on its own, <name>_<part>.md3)
        for src in sorted(glob.glob(os.path.join(out, name + "*"))):
            part = os.path.basename(src)[len(name):]
            if part in SUFFIXES or (part.startswith("_") and any(part.endswith(sfx) for sfx in SUFFIXES[:4])):
                shutil.copy2(src, dest)
        print("installed -> %s" % dest)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("zip", nargs="?", help="Meshy's textured FBX zip")
    ap.add_argument("name", help="the model's name: progs/<dir>/<name>.md3")
    ap.add_argument("--dir", default="relics")
    ap.add_argument("--tris", type=int, default=150000, help="triangles in the game mesh")
    ap.add_argument("--size", type=int, default=2048, help="texture size")
    ap.add_argument("--install", action="store_true", help="only copy an already built model")
    ap.add_argument("--work", default="/mnt/d/qwl-models")
    ap.add_argument("--game", default=os.environ.get("QWL_GAME", "/mnt/d/qwl-ezquake"))
    ap.add_argument("--blender", default=os.environ.get("QWL_BLENDER", BLENDER))
    a = ap.parse_args()

    rel = os.path.join("progs", a.dir)
    out = os.path.join(a.work, "export", rel)
    if not a.install:
        if not a.zip:
            ap.error("a Meshy zip, or --install")
        fbx = unpack(a.zip, os.path.join(a.work, "source", a.dir, a.name))
        build(fbx, out, a.name, "%s/%s/%s" % ("progs", a.dir, a.name), a.tris, a.size, a.blender)
    install(out, a.name, rel, a.game)


if __name__ == "__main__":
    main()

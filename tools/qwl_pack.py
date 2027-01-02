#!/usr/bin/env python3
"""Packs QWLeague's own art (a game folder's qwleague/) into pk3s.

    tools/qwl_pack.py <art folder> <out folder>
    tools/qwl_pack.py --one <folder> <archive.pk3>

Every file is stored as it is (PNG, AVIF and MD3 are compressed already, and
a stored file is read straight from its offset by any thread: qwl_pack.c),
except the big photographic stills (AVIF_PREFIXES): those go in as AVIF, the
PNG's name with .avif, 8-12 times smaller (the client's picture loader takes
a .png's .avif first: R_DecodeImageFile). Never a model's normal or spec map:
they're data, and lossy compression breaks the lighting read from them.
Names are sorted and every timestamp is the same, so the same art makes the
same bytes and an update downloads only an archive that changed. The art is
split by how often it changes (GROUPS). The client refuses an archive that
isn't like this (qwl_pack_parse.c), and so does this script: a name the
client won't take, or two names that differ only in case, stop the pack.

--one packs a folder into the one archive named, written the same way: ezQuake's
effect images (misc/effects) and charsets (misc/charsets), which the engine
reads from id1/, not qwleague/.
"""
import io
import os
import re
import sys
import zipfile

# (archive, path prefixes): a file goes to the first whose prefix it has
GROUPS = [
    ("qwl-covers", ("gfx/qwl/covers/", "gfx/qwl/anim-cover-")),
    ("qwl-maps", ("gfx/qwl/mapshot/", "gfx/qwl/mapcard/")),
    ("qwl-stream", ("gfx/qwl/stream/",)),
    ("qwl-models", ("progs/",)),
    ("qwl-sound", ("sound/",)),
    ("qwl-ui", ("",)),
]
SKIP = {"gfx/qwl/baked.stamp", "gfx/qwl/baked.from", "sound/qwl/built.from"}   # the builds' own records, not art
MADE = ("gfx/qwl/clipthumb/", "gfx/qwl/clipround/", "gfx/qwl/clipflat/")   # ...nor what the client makes (an old bake's, left)
AVIF_PREFIXES = ("gfx/qwl/covers/", "gfx/qwl/mapshot/", "gfx/qwl/mapcard/", "progs/characters/", "progs/relics/")
AVIF_DATA = ("_norm.png", "_spec.png")   # ...never these (a model's normal and spec maps)
AVIF_QUALITY = 80   # 8-12x under the PNG at 37-44 dB PSNR (measured 2026-11-26)
AVIF_CODEC = "aom"  # deterministic at these settings; another encoder (or version: a Pillow upgrade) makes other bytes,
                    # and every AVIF archive downloaded again
NAME_OK = re.compile(r"^[A-Za-z0-9._-]+(/[A-Za-z0-9._-]+)*$")   # QWLP_Name's rule
EPOCH = (1980, 1, 1, 0, 0, 0)            # zip's earliest: every entry the same
MAX_QPATH = 64                           # the engine's longest game path, its NUL included


def as_avif(name):
    """Whether the art file `name` goes in as AVIF."""
    return name.endswith(".png") and name.startswith(AVIF_PREFIXES) and not name.endswith(AVIF_DATA)


def encode_avif(full):
    """The PNG at full as AVIF bytes: its alpha kept only when it has any (a
    palette's or tRNS transparency too)."""
    from PIL import Image   # (here: the tests import this module without Pillow)
    rgba = Image.open(full).convert("RGBA")
    see_through = rgba.getchannel("A").getextrema()[0] < 255
    out = io.BytesIO()
    (rgba if see_through else rgba.convert("RGB")).save(out, "AVIF", quality=AVIF_QUALITY, speed=6, max_threads=1, codec=AVIF_CODEC)
    return out.getvalue()


def art_files(src):
    """Every file under src as (game path, os path), sorted by game path: a
    still that goes in as AVIF by its AVIF name (as_avif)."""
    out = []
    for root, dirs, files in os.walk(src):
        dirs.sort()
        for f in files:
            full = os.path.join(root, f)
            name = os.path.relpath(full, src).replace(os.sep, "/")
            if name in SKIP or name.startswith(MADE) or any(p.startswith(".") for p in name.split("/")):
                continue
            if as_avif(name):
                name = name[:-4] + ".avif"
            if not NAME_OK.match(name) or ".." in name.split("/") or len(name) >= MAX_QPATH:
                sys.exit(f"qwl_pack: the client won't take the name {name!r}")
            out.append((name, full))
    out.sort()
    seen = {}
    for name, _ in out:
        if name.lower() in seen:
            sys.exit(f"qwl_pack: {name!r} and {seen[name.lower()]!r} differ only in case")
        seen[name.lower()] = name
    return out


def write_archive(path, files):
    """files [(game path, os path)] stored into path, through a .tmp."""
    tmp = path + ".tmp"
    with zipfile.ZipFile(tmp, "w", zipfile.ZIP_STORED, allowZip64=False) as z:
        for name, full in files:
            info = zipfile.ZipInfo(name, EPOCH)
            info.compress_type = zipfile.ZIP_STORED
            info.create_system = 3               # the same bytes from any OS
            info.external_attr = 0o644 << 16
            if name.endswith(".avif") and full.endswith(".png"):
                z.writestr(info, encode_avif(full))
            else:
                with open(full, "rb") as f:
                    z.writestr(info, f.read())
    os.replace(tmp, path)


def pack(src, out, groups=GROUPS):
    """src's art into out/<group>.pk3; returns [(archive, files, bytes)]."""
    os.makedirs(out, exist_ok=True)
    split = {g: [] for g, _ in groups}
    for name, full in art_files(src):
        group = next(g for g, prefixes in groups if any(name.startswith(p) for p in prefixes))
        split[group].append((name, full))
    made = []
    for group, files in split.items():
        path = os.path.join(out, group + ".pk3")
        if not files:
            if os.path.exists(path):
                os.remove(path)
            continue
        write_archive(path, files)
        made.append((group + ".pk3", len(files), os.path.getsize(path)))
    known = {g + ".pk3" for g, _ in groups}
    for f in os.listdir(out):                    # an archive a group no longer makes
        if f.endswith(".pk3") and f not in known:
            os.remove(os.path.join(out, f))
    return made


def pack_one(src, path):
    """Everything in src into the archive at path."""
    files = art_files(src)
    if not files:
        sys.exit(f"qwl_pack: nothing in {src}")
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    write_archive(path, files)


def main():
    one = "--one" in sys.argv[1:2]
    if len(sys.argv) != (4 if one else 3):   # (--one short of a name is never <art> <out>, which clears out's other pk3s)
        sys.exit(__doc__)
    if one:
        pack_one(sys.argv[2], sys.argv[3])
        return
    from PIL import features
    if not features.check("avif"):
        sys.exit("qwl_pack: this Pillow can't write AVIF (Pillow 11.2 or newer)")
    for name, n, size in pack(sys.argv[1], sys.argv[2]):
        print(f"{name:18} {n:5} files {size / 1e6:8.1f} MB")


if __name__ == "__main__":
    main()

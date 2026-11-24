#!/usr/bin/env python3
"""The archives test_pack.c reads, into <out>:

    ours.pk3       what tools/qwl_pack.py writes: four files, one empty, a name in mixed case
    folders.pk3    another zip writer's: folder entries and an archive comment, all stored
    deflated.pk3   one file compressed (refused)

    tools/tests/gen_pack.py <out>
"""
import os
import shutil
import sys
import tempfile
import zipfile

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from qwl_pack import pack  # noqa: E402

# what's in ours.pk3: test_pack.c checks the same
OURS = {
    "fonts/Body.ttf": b"BODY",
    "gfx/qwl/a.png": b"alpha",
    "progs/m.md3": bytes(range(256)),
    "sound/qwl/empty.wav": b"",
}


def main():
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    tree = tempfile.mkdtemp()
    try:
        for name, data in OURS.items():
            os.makedirs(os.path.dirname(os.path.join(tree, name)), exist_ok=True)
            with open(os.path.join(tree, name), "wb") as f:
                f.write(data)
        pack(tree, tree + "-out", groups=[("ours", ("",))])
        shutil.copy(os.path.join(tree + "-out", "ours.pk3"), os.path.join(out, "ours.pk3"))
    finally:
        shutil.rmtree(tree, ignore_errors=True)
        shutil.rmtree(tree + "-out", ignore_errors=True)

    with zipfile.ZipFile(os.path.join(out, "folders.pk3"), "w", zipfile.ZIP_STORED) as z:
        z.writestr("gfx/", b"")
        z.writestr("gfx/qwl/", b"")
        z.writestr("gfx/qwl/b.png", b"bravo")
        z.comment = b"PK\x05\x06 a signature in the comment"
    with zipfile.ZipFile(os.path.join(out, "deflated.pk3"), "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr("gfx/qwl/c.png", b"charlie" * 100)


if __name__ == "__main__":
    main()

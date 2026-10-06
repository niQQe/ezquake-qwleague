#!/bin/sh -e
# Package the Windows cross-build into a drop-in folder + zip:
#   ezquake-qwleague.exe, qw/ (fonts + baked art), README.txt
# Run after: cmake --build --preset mingw64-x64-cross-release
cd "$(dirname "$0")/.."
exe=$(ls build-mingw64-x64-cross/Release/*.exe 2>/dev/null | head -1)
[ -n "$exe" ] || { echo "no exe in build-mingw64-x64-cross/Release"; exit 1; }
out=dist/qwleague-client-win64
rm -rf "$out" && mkdir -p "$out"
cp "$exe" "$out/ezquake-qwleague.exe"
# fonts (textures/charsets) and baked art (gfx/qwl): build output in dist/qwleague, not committed —
# bake it first (tools/qwl_dev.sh assets / icons / sounds; tools/qwl_charset.py)
[ -d dist/qwleague/qw/gfx/qwl ] || { echo "!! dist/qwleague/qw is empty: bake the art first" >&2; exit 1; }
cp -r dist/qwleague/qw "$out/qw"
cat > "$out/README.txt" <<'TXT'
QWLeague client (preview build)

1. Copy ezquake-qwleague.exe and the qw folder into your existing Quake
   directory (the one with id1/pak0.pak). The qw folder only adds files
   under textures/charsets, gfx/qwl and sound/qwl, nothing is overwritten.
2. Run ezquake-qwleague.exe. It opens on the QWLeague start screen; sign in
   with Google, Discord or your email and password. You stay signed in.

Queue, ladder and shop are still mock data. ESC drops to the console;
qwl_startui 0 restores the stock ezQuake menu.
TXT
(cd dist && python3 -c "import shutil; shutil.make_archive('qwleague-client-win64','zip','qwleague-client-win64')")
ls -la dist/qwleague-client-win64.zip

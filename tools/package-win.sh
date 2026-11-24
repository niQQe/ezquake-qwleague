#!/bin/sh -e
# Package the Windows cross-build into a drop-in folder + zip:
#   ezquake-qwleague.exe, qwleague/*.pk3 (our own art, packed), README.txt
# Run after: cmake --build --preset mingw64-x64-cross-release
cd "$(dirname "$0")/.."
# the player's exe by name: the dev exe (ezquake-hot.exe, QWL_HOT: never updates,
# needs qwl_ui.dll) sits beside it once built, and sorts first
exe=build-mingw64-x64-cross/Release/ezquake.exe
[ -f "$exe" ] || { echo "no $exe (cmake --build --preset mingw64-x64-cross-release --target ezquake)"; exit 1; }
out=dist/qwleague-client-win64
rm -rf "$out" && mkdir -p "$out"
cp "$exe" "$out/ezquake-qwleague.exe"
# fonts (fonts/, textures/charsets), baked art (gfx/qwl), models and sounds: build output in
# dist/qwleague/qwleague, not committed — bake it first (tools/qwl_dev.sh assets / icons / sounds;
# tools/qwl_charset.py) — then packed into the pk3s the client reads from any thread (qwl_pack.c)
[ -d dist/qwleague/qwleague/gfx/qwl ] || { echo "!! dist/qwleague/qwleague is empty: bake the art first" >&2; exit 1; }
python3 tools/qwl_pack.py dist/qwleague/qwleague "$out/qwleague"
cat > "$out/README.txt" <<'TXT'
QWLeague client (preview build)

1. Copy ezquake-qwleague.exe and the qwleague folder into your existing
   Quake directory (the one with id1/pak0.pak). The qwleague folder holds
   only the client's own art; your qw folder is left as it is.
2. Run ezquake-qwleague.exe. It opens on the QWLeague start screen; sign in
   with Google, Discord or your email and password. You stay signed in.

Queue, ladder and shop are still mock data. ESC drops to the console;
qwl_startui 0 restores the stock ezQuake menu.
TXT
(cd dist && python3 -c "import shutil; shutil.make_archive('qwleague-client-win64','zip','qwleague-client-win64')")
ls -la dist/qwleague-client-win64.zip

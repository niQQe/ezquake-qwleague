#!/bin/sh -e
# Package the Windows cross-build into a drop-in folder + zip:
#   ezquake-qwleague.exe, qw/textures/charsets/qwleague.png, README.txt
# Run after: cmake --build --preset mingw64-x64-cross-release
cd "$(dirname "$0")/.."
exe=$(ls build-mingw64-x64-cross/Release/*.exe 2>/dev/null | head -1)
[ -n "$exe" ] || { echo "no exe in build-mingw64-x64-cross/Release"; exit 1; }
out=dist/qwleague-client-win64
rm -rf "$out" && mkdir -p "$out/qw/textures/charsets"
cp "$exe" "$out/ezquake-qwleague.exe"
cp dist/qwleague/qw/textures/charsets/qwleague.png "$out/qw/textures/charsets/"
cat > "$out/README.txt" <<'TXT'
QWLeague client (mock build)

1. Copy ezquake-qwleague.exe and the qw folder into your existing Quake
   directory (the one with id1/pak0.pak). The qw folder only adds
   textures/charsets/qwleague.png, nothing is overwritten.
2. Run ezquake-qwleague.exe. It opens on the QWLeague start screen.

Everything on screen is mock data. ESC drops to the console; qwl_startui 0
restores the stock ezQuake menu.
TXT
(cd dist && python3 -c "import shutil; shutil.make_archive('qwleague-client-win64','zip','qwleague-client-win64')")
ls -la dist/qwleague-client-win64.zip

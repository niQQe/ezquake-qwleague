#!/usr/bin/env bash
# The Linux client as an AppImage: dist/QWLeague-<arch>.AppImage.
#
#   tools/package-linux.sh
#
# Run after the Linux build (cmake --preset dynamic && cmake --build --preset
# dynamic-release). Build it on the oldest distro it should run on: the
# glibc it's built against is the oldest it runs with as it is (an older one
# gets the build's own, from usr/lib-override, as upstream ezQuake's
# misc/appimage does).
#
# Env:
#   QWL_EXE           the Linux build (default build-dynamic/Release/ezquake-linux-<arch>)
#   QWL_ART           our art: a folder of pk3s, or a loose art folder packed here
#                     (tools/qwl_pack.py); default dist/qwleague/qwleague. None there:
#                     an AppImage without it (CI's: the packaging checked, nothing to play)
#   QWL_WEB           the web app checkout a loose art folder was baked from (default
#                     ~/qwleague): a stale bake is refused (tools/qwl_assets.py --check)
#   QWL_APPIMAGETOOL  an appimagetool to use (default: fetched once into dist/tools)
#
# Inside (the AppImage is read-only; the player's game is in
# ~/.local/share/qwleague, qwl_install.c):
#   usr/bin/ezquake-qwleague, and our art beside it in usr/bin/qwleague (the
#     install's, as qwl_install.c and qwl_pack.c look for it)
#   usr/lib: the libraries it links, not GL's (the system's driver has to be its own)
#   usr/lib-cxx: the C++ runtime, for a system whose own is older than the build's
#   usr/lib-override: glibc's, for a system older than the build's (and a link to
#     the art: started through its loader, the client looks beside that)
#   usr/share/doc/qwleague/LICENSE (the GPL: the client is ezQuake's)
#   AppRun, qwleague.desktop, qwleague.png (tools/linux: the menu entry and its
#     icon, the QWLeague mark from assets/qwleague/gfx/qwl/_logo-mark-raw.png at 256px)
#
# Beside it, dist/qwleague-libs-<arch>.txt: the libraries it bundles, where
# each came from (their sources: tools/linux/lib-sources.sh); and
# dist/qwleague-client-linux-<arch>: the Linux release's files for
# tools/qwl_release.py (--platform linux-x86_64), as the player's game folder
# holds them once an update fetched them (qwl_update.c): the art, LICENSE.txt,
# ezquake/fragfile.dat (ezQuake's frag messages: package-win.sh says why), and
# QWLeague.AppImage — the same AppImage without the art (an update swaps it
# over the one the player runs; the art it reads is then the game folder's).
set -euo pipefail
cd "$(dirname "$0")/.."

ARCH=$(uname -m)
EXE="${QWL_EXE:-build-dynamic/Release/ezquake-linux-$ARCH}"
ART="${QWL_ART:-dist/qwleague/qwleague}"
APPDIR=dist/AppDir
OUT="dist/QWLeague-$ARCH.AppImage"
TOOL="${QWL_APPIMAGETOOL:-dist/tools/appimagetool-$ARCH.AppImage}"
TOOL_URL="https://github.com/AppImage/appimagetool/releases/download/continuous/appimagetool-$ARCH.AppImage"

[ -x "$EXE" ] || { echo "no Linux build at $EXE (cmake --preset dynamic && cmake --build --preset dynamic-release)" >&2; exit 1; }
if [ ! -x "$TOOL" ]; then
	mkdir -p "$(dirname "$TOOL")"
	curl -fsSL "$TOOL_URL" -o "$TOOL.part" && mv "$TOOL.part" "$TOOL" && chmod +x "$TOOL"
fi

rm -rf "$APPDIR"
mkdir -p "$APPDIR/usr/bin/qwleague" "$APPDIR/usr/lib" "$APPDIR/usr/lib-cxx" "$APPDIR/usr/lib-override"
cp -f "$EXE" "$APPDIR/usr/bin/ezquake-qwleague"
# the Quake we ship (the shareware pak0.pak, id's licence), as qwl_install.c looks for it: <install>/id1
if [ -f dist/quake/id1/pak0.pak ]; then mkdir -p "$APPDIR/usr/bin/id1" && cp -f dist/quake/id1/* "$APPDIR/usr/bin/id1/"; fi
# ezQuake's effect images and charsets in it, under the player's own (misc/effects, misc/charsets)
python3 tools/qwl_pack.py --one misc/effects/id1 "$APPDIR/usr/bin/id1/ezquake-effects.pk3"
python3 tools/qwl_pack.py --one misc/charsets/id1 "$APPDIR/usr/bin/id1/ezquake-charsets.pk3"

# our art, beside the client
if compgen -G "$ART/*.pk3" > /dev/null; then
	cp -f "$ART"/*.pk3 "$APPDIR/usr/bin/qwleague/"
elif [ -d "$ART/gfx/qwl" ]; then
	python3 tools/qwl_assets.py "${QWL_WEB:-$HOME/qwleague}/frontend/static" "$ART" --check
	python3 tools/qwl_pack.py "$ART" "$APPDIR/usr/bin/qwleague"
else
	echo "!! no art at $ART: the AppImage has none (it starts on ezQuake's own screens)" >&2
fi

# the libraries it links (GL's the system's own); glibc's and the C++ runtime apart, for an older system.
# Which they are, by where they came from, into $LIBS: their sources are offered
# beside ours (tools/linux/lib-sources.sh, client.yml)
LIBS="dist/qwleague-libs-$ARCH.txt"
ldd "$APPDIR/usr/bin/ezquake-qwleague" | grep -v -E 'libGL|libEGL|libdrm\.so|libgbm\.so|linux-vdso' \
	| awk '$3 ~ /^\// { print $3 }' > "$LIBS"
xargs -r -I% cp -Lf % "$APPDIR/usr/lib/" < "$LIBS"
strip -s "$APPDIR/usr/bin/ezquake-qwleague" "$APPDIR"/usr/lib/*
for lib in libc.so.6 libm.so.6 libpthread.so.0; do
	if [ -e "$APPDIR/usr/lib/$lib" ]; then mv -f "$APPDIR/usr/lib/$lib" "$APPDIR/usr/lib-override/"; fi
done
for lib in libstdc++.so.6 libgcc_s.so.1; do
	if [ -e "$APPDIR/usr/lib/$lib" ]; then mv -f "$APPDIR/usr/lib/$lib" "$APPDIR/usr/lib-cxx/"; fi
done
cp -Lf /lib64/ld-linux-*.so.2 "$APPDIR/usr/lib-override/"
ls /lib64/ld-linux-*.so.2 >> "$LIBS"
# started through that loader, the client's "folder beside the exe" is the loader's: our art there too
ln -s ../bin/qwleague "$APPDIR/usr/lib-override/qwleague"
ln -s ../bin/id1 "$APPDIR/usr/lib-override/id1"

# AppRun's test: whether this system's glibc runs the libraries as they are
printf '#include <curl/curl.h>\nint main(void) { return curl_easy_init() == 0; }\n' > "$APPDIR/glibc-test.c"
gcc "$APPDIR/glibc-test.c" -o "$APPDIR/usr/bin/glibc-test" -lcurl
rm -f "$APPDIR/glibc-test.c"

REL="dist/qwleague-client-linux-$ARCH"
rm -rf "${REL:?}"
mkdir -p "$REL/qwleague"
cp -f LICENSE "$REL/LICENSE.txt"
mkdir -p "$REL/ezquake" && cp -f misc/fragfile/fragfile.dat "$REL/ezquake/"
if compgen -G "$APPDIR/usr/bin/qwleague/*.pk3" > /dev/null; then cp -f "$APPDIR"/usr/bin/qwleague/*.pk3 "$REL/qwleague/"; fi

cp -f tools/linux/AppRun tools/linux/qwleague.desktop tools/linux/qwleague.png "$APPDIR/"
mkdir -p "$APPDIR/usr/share/doc/qwleague" && cp -f LICENSE "$APPDIR/usr/share/doc/qwleague/LICENSE"
chmod +x "$APPDIR/AppRun"

# (APPIMAGE_EXTRACT_AND_RUN: appimagetool is an AppImage itself, and a container or WSL may have no FUSE)
ARCH="$ARCH" APPIMAGE_EXTRACT_AND_RUN=1 "$TOOL" --no-appstream "$APPDIR" "$OUT.part" > /dev/null
mv -f "$OUT.part" "$OUT"

# the release's AppImage: the same, its art left out
rm -f "$APPDIR"/usr/bin/qwleague/*.pk3
ARCH="$ARCH" APPIMAGE_EXTRACT_AND_RUN=1 "$TOOL" --no-appstream "$APPDIR" "$REL/QWLeague.AppImage.part" > /dev/null
mv -f "$REL/QWLeague.AppImage.part" "$REL/QWLeague.AppImage"
ls -la "$OUT" "$REL/QWLeague.AppImage"

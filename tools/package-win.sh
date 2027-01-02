#!/bin/sh -e
# Package the Windows cross-build into a folder + zip:
#   ezquake-qwleague.exe (stripped: the build's own exe is its symbols, kept
#   beside each release by client.yml), qwleague/*.pk3 (our own art, packed), README.txt,
#   LICENSE.txt (the GPL: the client is ezQuake's), ezquake/fragfile.dat (ezQuake's frag
#   messages: misc/fragfile),
#   id1/ (the Quake we ship: the shareware pak0.pak and id's licence for it,
#   from dist/quake/id1: not in the repo, as the art isn't; and ezQuake's effect
#   images, ezquake-effects.pk3: misc/effects; and its charsets, ezquake-charsets.pk3:
#   misc/charsets)
# Run after: cmake --build --preset mingw64-x64-cross-release
#
# QWL_CODE_ONLY=1 (CI's): the exe, README and LICENSE alone, no zip; a release takes
# the art and id1/ from release/pinned.json (tools/qwl_release.py --pinned).
cd "$(dirname "$0")/.."
# the player's exe by name: the dev exe (ezquake-hot.exe, QWL_HOT: never updates,
# needs qwl_ui.dll) sits beside it once built, and sorts first
exe=build-mingw64-x64-cross/Release/ezquake.exe
[ -f "$exe" ] || { echo "no $exe (cmake --build --preset mingw64-x64-cross-release --target ezquake)"; exit 1; }
# the art and id1/ checked before the last package is cleared: a refusal leaves it as it was
if [ "${QWL_CODE_ONLY:-}" != 1 ]; then
	[ -d dist/qwleague/qwleague/gfx/qwl ] || { echo "!! dist/qwleague/qwleague is empty: bake the art first" >&2; exit 1; }
	# a stale bake would ship stale art in every release pinned from it: refuse one made from
	# other than what's here now (QWL_WEB: the web app checkout, default ~/qwleague)
	python3 tools/qwl_assets.py "${QWL_WEB:-$HOME/qwleague}/frontend/static" dist/qwleague/qwleague --check || exit 1
	# ...nor sounds built from other than what's here now, or only into the game folder (tools/qwl_dev.sh sounds builds both)
	python3 tools/qwl_sounds.py --check dist/qwleague/qwleague || exit 1
	[ -f dist/quake/id1/pak0.pak ] && [ -f dist/quake/id1/SLICNSE.TXT ] || { echo "!! dist/quake/id1 needs pak0.pak and SLICNSE.TXT (the shareware's)" >&2; exit 1; }
fi
out=dist/qwleague-client-win64
rm -rf "$out" && mkdir -p "$out"
# (QWL_STRIP: the mingw binutils' strip, another name or path)
"${QWL_STRIP:-x86_64-w64-mingw32-strip}" -o "$out/ezquake-qwleague.exe" "$exe"
# fonts (fonts/, textures/charsets), baked art (gfx/qwl), models and sounds: build output in
# dist/qwleague/qwleague, not committed — bake it first (tools/qwl_dev.sh assets / icons / sounds;
# tools/qwl_charset.py) — then packed into the pk3s the client reads from any thread (qwl_pack.c)
cat > "$out/README.txt" <<'TXT'
QWLeague client

1. Unzip this into a folder of its own (not your old Quake or ezQuake
   folder): it's the client's game folder, and it keeps itself up to date.
2. Run ezquake-qwleague.exe and sign in with Google, Discord or your email
   and password. You stay signed in.
3. IMPORT (offered the first time, and in SET UP YOUR QUAKE) brings in your
   old ezQuake's configs, skins and textures; your old one isn't changed.

It comes with Quake's shareware data (id1/pak0.pak, id Software's: see
id1/SLICNSE.TXT). The full game's maps (dm2, dm3, dm4, dm6) are in the
registered Quake's id1/pak1.pak: IMPORT brings it from your old Quake.
TXT
# the GPL's: the licence beside the exe, and where this build's source is
# (client.yml's release job puts it there, by the commit)
cp LICENSE "$out/LICENSE.txt"
# ezQuake's frag messages, where it looks first (fragstats.c): without them no frag is
# read, so the own-frags announcer (hud_ownfrags), the tracker's frags and the weapon
# counts never show. The repo's, not art: in the code's release too
mkdir -p "$out/ezquake" && cp misc/fragfile/fragfile.dat "$out/ezquake/"
cat >> "$out/README.txt" <<TXT

The client is QWLeague's build of ezQuake: free software under the GNU
General Public License v2 (LICENSE.txt), with no warranty. Its source:
https://dl.qwleague.com/source/$(git rev-parse HEAD | cut -c1-9).tar.gz
TXT
if [ "${QWL_CODE_ONLY:-}" = 1 ]; then ls -la "$out"; exit 0; fi
mkdir -p "$out/id1" && cp dist/quake/id1/* "$out/id1/"
python3 tools/qwl_pack.py --one misc/effects/id1 "$out/id1/ezquake-effects.pk3"
python3 tools/qwl_pack.py --one misc/charsets/id1 "$out/id1/ezquake-charsets.pk3"
python3 tools/qwl_pack.py dist/qwleague/qwleague "$out/qwleague"
(cd dist && python3 -c "import shutil; shutil.make_archive('qwleague-client-win64','zip','qwleague-client-win64')")
ls -la dist/qwleague-client-win64.zip

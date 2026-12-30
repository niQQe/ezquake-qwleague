#!/usr/bin/env bash
# One-stop dev loop for the QWLeague client (run from WSL).
#
#   tools/qwl_dev.sh [steps...]
#
# Steps (default: build install):
#   theme    regenerate src/qwleague/generated/qwl_theme.h from the web app's app.css
#   icons    render SVG icons + logo through headless Chrome (tools/qwl_icons.mjs) into
#            assets/qwleague (tracked, so nobody else needs Chrome for them), then the game folder and dist/
#   assets   copy assets/qwleague (rendered icons, 3D models) and bake gfx/qwl (tools/qwl_assets.py)
#            into the game folder's qwleague/ (our own art, apart from the player's qw/) and dist/
#   sounds   synthesize the UI sounds (sound/qwl) into the game folder's qwleague/ and dist/ (tools/qwl_sounds.py)
#   build    cross-compile the Windows exe
#   install  copy the exe into the game folder (skipped while the client runs)
#   package  rebuild dist/qwleague-client-win64(.zip): the exe, and the art packed into qwleague/*.pk3
#   check    the review checks before a commit (tools/qwl_check.py: strict warnings,
#            unbounded strings, unused exports, new colour literals, cppcheck; --all via QWL_CHECK_ALL=1)
#   test     the tests (tools/tests/run.sh): our engine units built natively with the
#            sanitizers — known answers, the API's cache under the thread sanitizer, fuzzing
#   shot     run the client with qwl_autoshot (windowed; QWL_SHOT_ONLY=<name part> for some screens) and copy its screenshots to $QWL_SHOTS
#   shotcheck  shot, then every screen against its approved look (tools/qwl_shotcheck.py): fails on one
#            that moved, a highlighted diff of it in $QWL_SHOTS/diff
#   approve  two shot passes; the first becomes the approved look ($QWL_APPROVED), what differs
#            between them (what moves on its own) is masked out of later checks
#   hot      build the live-reload dev client (ezquake-hot.exe + qwl_ui.dll),
#            install both into the game folder and start it
#   watch    rebuild qwl_ui.dll whenever the UI sources change; the running
#            dev client swaps it in within a second (Ctrl-C to stop)
#   ui       rebuild qwl_ui.dll once (as watch does on a save): the running dev client swaps it in
#
# Env: QWL_WEB (web app checkout, default ~/qwleague), QWL_GAME (game folder,
# default /mnt/d/qwl-ezquake), QWL_SHOTS (default /tmp/qwl-shots), QWL_API /
# QWL_SESSION / QWL_CSRF (passed to the client for `shot`), QWL_SCALE (asset
# bake scale, default 3), QWL_APPROVED (the approved screens, default
# <game folder>/qwl-shots-approved: outside the repo, they're big).
set -euo pipefail
cd "$(dirname "$0")/.."

WEB="${QWL_WEB:-$HOME/qwleague}"
GAME="${QWL_GAME:-/mnt/d/qwl-ezquake}"
SHOTS="${QWL_SHOTS:-/tmp/qwl-shots}"
APPROVED="${QWL_APPROVED:-$GAME/qwl-shots-approved}"
PY="${QWL_PY:-$(command -v python3)}"
EXE=build-mingw64-x64-cross/Release/ezquake.exe
# our own art: a game folder's qwleague/ (qwl_pack.c), loose here; the package packs it into pk3s
ART=qwleague
DIST_ART=dist/qwleague/$ART
# cmake found before the PATH below drops ~/.local/bin (where a newer one may
# live): CMakePresets.json's version 6 needs cmake 3.25 or newer.
CMAKE="${QWL_CMAKE:-$(command -v cmake)}"
# ~/.local/bin/zip is a stub on this box; keep vcpkg away from it.
export PATH="$(echo "$PATH" | tr ':' '\n' | grep -v "$HOME/.local/bin$" | paste -sd:)"
export VCPKG_BINARY_SOURCES=clear VCPKG_FEATURE_FLAGS=-binarycaching VCPKG_DISABLE_METRICS=1

client_running() {
	powershell.exe -NoProfile -Command "if (Get-Process ezquake-qwleague -ErrorAction SilentlyContinue) { exit 0 } else { exit 1 }" >/dev/null 2>&1
}
winpath() { wslpath -w "$1"; }

step_theme()   { python3 tools/qwl_theme.py "$WEB/frontend/src/app.css"; }
# assets/qwleague is the tracked half of our art: what can't be baked from
# the web app alone (Chrome-rendered icons, Blender-built models). Copied in
# before the bake, which trims _logo-*-raw.png into the logos.
step_icons()   {
	node tools/qwl_icons.mjs "$WEB/frontend" assets/qwleague
	for d in "$GAME/$ART" "$DIST_ART"; do mkdir -p "$d/gfx/qwl" && cp assets/qwleague/gfx/qwl/*.png "$d/gfx/qwl/"; done
}
step_assets()  {
	for d in "$GAME/$ART" "$DIST_ART"; do
		mkdir -p "$d" && cp -r assets/qwleague/. "$d/"
		"$PY" tools/qwl_assets.py "$WEB/frontend/static" "$d" --scale "${QWL_SCALE:-3}"
	done
}
step_build()   { "$CMAKE" --build --preset mingw64-x64-cross-release 2>&1 | grep -E "error|warning: .*qwl|FAILED|Linking" || true; [ -f "$EXE" ]; }
# The art committed in assets/qwleague (icons, models ...) into the game folder,
# only what's newer there: a pull that brought new art shows it without a
# full bake (art already on screen that changed reloads with qwl_reload).
sync_art() { mkdir -p "$GAME/$ART" && cp -ru assets/qwleague/. "$GAME/$ART/"; }

step_install() {
	sync_art
	if client_running; then echo "!! client is running — close it to install ($EXE)"; return 0; fi
	cp "$EXE" "$GAME/ezquake-qwleague.exe" && echo "installed $(date +%H:%M)"
}
HOT_DIR=build-mingw64-x64-cross
# What the UI DLL is built from (CMakeLists.txt QWL_UI_SOURCES) and the headers it
# includes: a save under any of these is a live reload.
QWL_SRC=src/qwleague
ui_files() { find $QWL_SRC -name '*.[ch]'; }
MIRROR="${QWL_HOT_MIRROR:-$HOME/.cache/qwl-hot}"
# The DLL's compiles and link run on a Linux-side mirror of the sources:
# through ninja, or reading headers over the /mnt/d mount, a rebuild takes
# 4-6 s; from the mirror it's about one. hot_prepare (re)builds the mirror
# and the rewritten commands; hot_ui then only copies over the files it watches.
hot_prepare() {
	local root="$PWD" inc="$HOT_DIR/vcpkg_installed/x64-mingw-static/include"
	mkdir -p "$MIRROR/obj"
	rsync -a --delete --include='*/' --include='*.h' --include='*.c' --exclude='*' src/ "$MIRROR/src/"
	rsync -a "$inc/" "$MIRROR/inc/"
	cp "$HOT_DIR/Release/libezquake-hot.dll.a" "$MIRROR/"
	ninja -C "$HOT_DIR" -f build-Release.ninja -t commands qwl_ui | grep -E "qwl_ui.dir/|qwl_ui.dll" | sed \
		-e "s#$root/src#$MIRROR/src#g" -e "s#$root/$inc#$MIRROR/inc#g" \
		-e "s#CMakeFiles/qwl_ui.dir/Release/$QWL_SRC/[a-z]*/\([a-z_]*\).c.obj#$MIRROR/obj/\1.o#g" \
		-e "s#Release/libezquake-hot.dll.a#$MIRROR/libezquake-hot.dll.a#" \
		-e "s#-o Release/qwl_ui.dll#-o $MIRROR/qwl_ui.dll#" -e "s# -MD -MT [^ ]* -MF [^ ]*##" > "$MIRROR/cmds"
}
hot_ui() {
	local ok=0
	# again when the exe was rebuilt, or the build's source list changed (a new file)
	[ -s "$MIRROR/cmds" ] && [ "$MIRROR/cmds" -nt "$HOT_DIR/Release/libezquake-hot.dll.a" ] && [ "$MIRROR/cmds" -nt CMakeLists.txt ] || hot_prepare
	rsync -a --delete --include='*/' --include='*.[ch]' --exclude='*' "$QWL_SRC/" "$MIRROR/$QWL_SRC/"   # --delete: a file moved or removed here can't shadow the new one there
	(
		cd "$MIRROR"
		while IFS= read -r c; do
			case "$c" in *" -shared "*) continue ;; esac   # the link: after them all
			bash -c "$c" &
		done < cmds
		for p in $(jobs -p); do wait "$p" || ok=1; done
		[ $ok = 0 ] && bash -c "$(grep -e ' -shared ' cmds)"
	) > "$MIRROR/build.log" 2>&1 || ok=1
	grep -E "error|warning: " "$MIRROR/build.log" | grep -v "Warray-bounds" | sed "s#$MIRROR/src/#src/#"
	[ $ok = 0 ] || { echo "!! build failed — the client keeps the last good UI"; return 1; }
	# rename into place: the client never sees a half-written DLL
	cp "$MIRROR/qwl_ui.dll" "$GAME/qwl_ui.dll.tmp" && mv -f "$GAME/qwl_ui.dll.tmp" "$GAME/qwl_ui.dll"
}
step_ui() { sync_art; hot_ui && echo "qwl_ui.dll rebuilt: the running dev client swaps it in"; }
step_hot() {
	sync_art
	"$CMAKE" --build --preset mingw64-x64-cross-release --target ezquake-hot qwl_ui 2>&1 | grep -E "error|undefined|FAILED" || true
	if powershell.exe -NoProfile -Command "if (Get-Process ezquake-hot -ErrorAction SilentlyContinue) { exit 0 } else { exit 1 }" >/dev/null 2>&1; then
		echo "dev client already running"
	else
		cp "$HOT_DIR/Release/ezquake-hot.exe" "$GAME/ezquake-hot.exe"
		cp "$HOT_DIR/Release/qwl_ui.dll" "$GAME/qwl_ui.dll"
		powershell.exe -NoProfile -Command "\$env:QWL_API='${QWL_API:-}'; \$env:QWL_SESSION='${QWL_SESSION:-}'; \$env:QWL_CSRF='${QWL_CSRF:-}'; Start-Process -FilePath '$(winpath "$GAME/ezquake-hot.exe")' -ArgumentList '-basedir $(winpath "$GAME") -allowmultiple -condebug +set vid_minimize_on_focus_loss 0' -WorkingDirectory '$(winpath "$GAME")'" >/dev/null
		echo "dev client started ($GAME/ezquake-hot.exe)"
	fi
}
step_watch() {
	local last="" now
	sync_art
	hot_prepare
	echo "watching the UI sources — save to reload (Ctrl-C to stop)"
	while true; do
		now=$(ui_files | xargs stat -c %Y 2>/dev/null | sort -n | tail -1)
		if [ "$now" != "$last" ]; then
			[ -n "$last" ] && { echo "$(date +%T) rebuilding"; hot_ui && echo "$(date +%T) reloaded"; }
			last=$now
		fi
		sleep 0.4
	done
}
step_sounds() {
	python3 tools/qwl_sounds.py "$GAME/$ART" "$DIST_ART"
	# the engine keeps a sound it has played: a running client plays the old one till it's told
	echo "a running client: snd_restart in its console to hear the new ones"
}
step_check() { python3 tools/qwl_check.py ${QWL_CHECK_ALL:+--all}; }
step_test()  { tools/tests/run.sh; }
step_package() { sh tools/package-win.sh | tail -1; }
step_shot() {
	mkdir -p "$SHOTS"; rm -f "$GAME"/qw/qwl_*.png "$SHOTS"/qwl_*.png
	# windowed at 1280x720 by default, so a pass never takes over the screen (or the keyboard) of
	# whoever is at the desk; QWL_SHOT_ARGS replaces that (e.g. "-width 3840 -height 2160").
	# QWL_SHOT_ONLY=match: only the screens whose name contains it.
	local win="-window -width 1280 -height 720 +set vid_fullscreen 0 +set vid_usedesktopres 0 +set vid_width 1280 +set vid_height 720"
	local args="-allowmultiple -condebug +set qwl_autoshot ${QWL_AUTOSHOT:-2} +set qwl_autoshot_only \"${QWL_SHOT_ONLY:-}\" ${QWL_SHOT_ARGS:-$win}"   # 2 = vid_restart first
	powershell.exe -NoProfile -Command "\$env:QWL_API='${QWL_API:-}'; \$env:QWL_SESSION='${QWL_SESSION:-}'; \$env:QWL_CSRF='${QWL_CSRF:-}'; Start-Process -FilePath '$(winpath "$PWD/$EXE")' -ArgumentList '-basedir $(winpath "$GAME") $args' -WorkingDirectory '$(winpath "$GAME")'" >/dev/null
	# the autoshot run (qwl_screen.c Autoshot_Step) ends with qwl_zz_end.png and quits
	rm -f "$GAME"/qw/matchinfo/screenshots/qwl_*.png
	for _ in $(seq 1 300); do [ -f "$GAME/qw/qwl_zz_end.png" ] || [ -f "$GAME/qw/matchinfo/screenshots/qwl_zz_end.png" ] && break; sleep 1; done
	sleep 1
	# a player config may point sshot_dir elsewhere (matchinfo/screenshots)
	mv "$GAME"/qw/qwl_*.png "$GAME"/qw/matchinfo/screenshots/qwl_*.png "$SHOTS"/ 2>/dev/null || true; ls "$SHOTS"/qwl_zz_end.png >/dev/null 2>&1 && echo "screenshots -> $SHOTS ($(ls "$SHOTS"/qwl_*.png | wc -l))" || echo "!! no screenshots"
}

step_shotcheck() { step_shot; "$PY" tools/qwl_shotcheck.py check "$SHOTS" "$APPROVED"; }
step_approve() {
	local run="$SHOTS"
	SHOTS="$run/approve-a"; step_shot
	SHOTS="$run/approve-b"; step_shot
	SHOTS="$run"
	"$PY" tools/qwl_shotcheck.py approve "$run/approve-a" "$run/approve-b" "$APPROVED"
}

steps=("$@"); [ ${#steps[@]} -eq 0 ] && steps=(build install)
for s in "${steps[@]}"; do echo "==> $s"; "step_$s"; done

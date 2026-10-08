#!/usr/bin/env bash
# One-stop dev loop for the QWLeague client (run from WSL).
#
#   tools/qwl_dev.sh [steps...]
#
# Steps (default: build install):
#   theme    regenerate src/qwl_theme.h from the web app's app.css
#   icons    render SVG icons + logo through headless Chrome (tools/qwl_icons.mjs)
#   assets   bake gfx/qwl into the game folder and dist/ (tools/qwl_assets.py)
#   sounds   synthesize the UI sounds (sound/qwl) into the game folder and dist/ (tools/qwl_sounds.py)
#   build    cross-compile the Windows exe
#   install  copy the exe into the game folder (skipped while the client runs)
#   package  rebuild dist/qwleague-client-win64(.zip)
#   check    the review checks before a commit (tools/qwl_check.py: strict warnings,
#            unbounded strings, unused exports, new colour literals; --all via QWL_CHECK_ALL=1)
#   shot     run the client with qwl_autoshot (windowed; QWL_SHOT_ONLY=<name part> for some screens) and copy its screenshots to $QWL_SHOTS
#   hot      build the live-reload dev client (ezquake-hot.exe + qwl_ui.dll),
#            install both into the game folder and start it
#   watch    rebuild qwl_ui.dll whenever the UI sources change; the running
#            dev client swaps it in within a second (Ctrl-C to stop)
#
# Env: QWL_WEB (web app checkout, default ~/qwleague), QWL_GAME (game folder,
# default /mnt/d/qwl-ezquake), QWL_SHOTS (default /tmp/qwl-shots), QWL_API /
# QWL_SESSION / QWL_CSRF (passed to the client for `shot`), QWL_SCALE (asset
# bake scale, default 3).
set -euo pipefail
cd "$(dirname "$0")/.."

WEB="${QWL_WEB:-$HOME/qwleague}"
GAME="${QWL_GAME:-/mnt/d/qwl-ezquake}"
SHOTS="${QWL_SHOTS:-/tmp/qwl-shots}"
PY="${QWL_PY:-$(command -v python3)}"
EXE=build-mingw64-x64-cross/Release/ezquake.exe
# ~/.local/bin/zip is a stub on this box; keep vcpkg away from it.
export PATH="$(echo "$PATH" | tr ':' '\n' | grep -v "$HOME/.local/bin$" | paste -sd:)"
export VCPKG_BINARY_SOURCES=clear VCPKG_FEATURE_FLAGS=-binarycaching VCPKG_DISABLE_METRICS=1

client_running() {
	powershell.exe -NoProfile -Command "if (Get-Process ezquake-qwleague -ErrorAction SilentlyContinue) { exit 0 } else { exit 1 }" >/dev/null 2>&1
}
winpath() { wslpath -w "$1"; }

step_theme()   { python3 tools/qwl_theme.py "$WEB/frontend/src/app.css"; }
step_icons()   { node tools/qwl_icons.mjs "$WEB/frontend" "$GAME/qw"; cp "$GAME"/qw/gfx/qwl/icon-*.png "$GAME/qw/gfx/qwl/_logo-mark-raw.png" dist/qwleague/qw/gfx/qwl/; }
step_assets()  {
	for d in "$GAME/qw" dist/qwleague/qw; do
		"$PY" tools/qwl_assets.py "$WEB/frontend/static" "$d" --scale "${QWL_SCALE:-3}"
	done
}
step_build()   { cmake --build --preset mingw64-x64-cross-release 2>&1 | grep -E "error|warning: .*qwl|FAILED|Linking" || true; [ -f "$EXE" ]; }
step_install() {
	if client_running; then echo "!! client is running — close it to install ($EXE)"; return 0; fi
	cp "$EXE" "$GAME/ezquake-qwleague.exe" && echo "installed $(date +%H:%M)"
}
HOT_DIR=build-mingw64-x64-cross
UI_SRC="src/menu_qwleague.c src/qwl_menu.h src/qwl_menu_common.c src/qwl_menu_shell.c src/qwl_page_signin.c src/qwl_page_home.c src/qwl_page_play.c src/qwl_page_ladder.c src/qwl_page_shop.c src/qwl_page_profile.c src/qwl_page_profile_custom.c src/qwl_page_profile_relics.c src/qwl_page_clips.c src/qwl_page_match.c src/qwl_page_clans.c src/qwl_page_replay.c src/qwl_page_tourn.c src/qwl_page_recent.c src/qwl_page_active.c src/qwl_page_schedule.c src/qwl_notify.c src/qwl_page_settings.c src/qwl_ui.c src/qwl_widgets.c src/qwl_fx.c src/qwl_fx.h src/qwl_frames.c src/qwl_ui.h src/qwl_host.h src/qwl_api.h src/menu_qwleague.h src/qwl_anims.h src/qwl_avatars.h src/qwl_theme.h src/menu_qwleague_font.h"
MIRROR="${QWL_HOT_MIRROR:-$HOME/.cache/qwl-hot}"
# The DLL's compiles and link run on a Linux-side mirror of the sources:
# through ninja, or reading headers over the /mnt/d mount, a rebuild takes
# 4-6 s; from the mirror it's about one. hot_prepare (re)builds the mirror
# and the rewritten commands; hot_ui then only copies over the files it watches.
hot_prepare() {
	local root="$PWD" inc="$HOT_DIR/vcpkg_installed/x64-mingw-static/include"
	mkdir -p "$MIRROR/obj"
	rsync -a --include='*/' --include='*.h' --include='*.c' --exclude='*' src/ "$MIRROR/src/"
	rsync -a "$inc/" "$MIRROR/inc/"
	cp "$HOT_DIR/Release/libezquake-hot.dll.a" "$MIRROR/"
	ninja -C "$HOT_DIR" -f build-Release.ninja -t commands qwl_ui | grep -E "qwl_ui.dir/|qwl_ui.dll" | sed \
		-e "s#$root/src#$MIRROR/src#g" -e "s#$root/$inc#$MIRROR/inc#g" \
		-e "s#CMakeFiles/qwl_ui.dir/Release/src/\([a-z_]*\).c.obj#$MIRROR/obj/\1.o#g" \
		-e "s#Release/libezquake-hot.dll.a#$MIRROR/libezquake-hot.dll.a#" \
		-e "s#-o Release/qwl_ui.dll#-o $MIRROR/qwl_ui.dll#" -e "s# -MD -MT [^ ]* -MF [^ ]*##" > "$MIRROR/cmds"
}
hot_ui() {
	local f ok=0
	# again when the exe was rebuilt, or the build's source list changed (a new file)
	[ -s "$MIRROR/cmds" ] && [ "$MIRROR/cmds" -nt "$HOT_DIR/Release/libezquake-hot.dll.a" ] && [ "$MIRROR/cmds" -nt CMakeLists.txt ] || hot_prepare
	for f in $UI_SRC; do cp -u "$f" "$MIRROR/src/"; done
	(
		cd "$MIRROR"
		while IFS= read -r c; do
			case "$c" in *"-shared -o"*) continue ;; esac
			bash -c "$c" &
		done < cmds
		for p in $(jobs -p); do wait "$p" || ok=1; done
		[ $ok = 0 ] && bash -c "$(grep -e '-shared -o' cmds)"
	) > "$MIRROR/build.log" 2>&1 || ok=1
	grep -E "error|warning: " "$MIRROR/build.log" | grep -v "Warray-bounds" | sed "s#$MIRROR/src/#src/#"
	[ $ok = 0 ] || { echo "!! build failed — the client keeps the last good UI"; return 1; }
	# rename into place: the client never sees a half-written DLL
	cp "$MIRROR/qwl_ui.dll" "$GAME/qwl_ui.dll.tmp" && mv -f "$GAME/qwl_ui.dll.tmp" "$GAME/qwl_ui.dll"
}
step_hot() {
	cmake --build --preset mingw64-x64-cross-release --target ezquake-hot qwl_ui 2>&1 | grep -E "error|undefined|FAILED" || true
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
	hot_prepare
	echo "watching the UI sources — save to reload (Ctrl-C to stop)"
	while true; do
		now=$(stat -c %Y $UI_SRC 2>/dev/null | sort -n | tail -1)
		if [ "$now" != "$last" ]; then
			[ -n "$last" ] && { echo "$(date +%T) rebuilding"; hot_ui && echo "$(date +%T) reloaded"; }
			last=$now
		fi
		sleep 0.4
	done
}
step_sounds() { python3 tools/qwl_sounds.py "$GAME/qw" dist/qwleague/qw; }
step_check() { python3 tools/qwl_check.py ${QWL_CHECK_ALL:+--all}; }
step_package() { sh tools/package-win.sh | tail -1; }
step_shot() {
	mkdir -p "$SHOTS"; rm -f "$GAME"/qw/qwl_*.png "$SHOTS"/qwl_*.png
	# windowed at 1280x720 by default, so a pass never takes over the screen (or the keyboard) of
	# whoever is at the desk; QWL_SHOT_ARGS replaces that (e.g. "-width 3840 -height 2160").
	# QWL_SHOT_ONLY=match: only the screens whose name contains it.
	local win="-window -width 1280 -height 720 +set vid_fullscreen 0 +set vid_usedesktopres 0 +set vid_width 1280 +set vid_height 720"
	local args="-allowmultiple -condebug +set qwl_autoshot ${QWL_AUTOSHOT:-2} +set qwl_autoshot_only \"${QWL_SHOT_ONLY:-}\" ${QWL_SHOT_ARGS:-$win}"   # 2 = vid_restart first
	powershell.exe -NoProfile -Command "\$env:QWL_API='${QWL_API:-}'; \$env:QWL_SESSION='${QWL_SESSION:-}'; \$env:QWL_CSRF='${QWL_CSRF:-}'; Start-Process -FilePath '$(winpath "$PWD/$EXE")' -ArgumentList '-basedir $(winpath "$GAME") $args' -WorkingDirectory '$(winpath "$GAME")'" >/dev/null
	# the autoshot run (menu_qwleague.c Autoshot_Step) ends with qwl_zz_end.png and quits
	rm -f "$GAME"/qw/matchinfo/screenshots/qwl_*.png
	for _ in $(seq 1 300); do [ -f "$GAME/qw/qwl_zz_end.png" ] || [ -f "$GAME/qw/matchinfo/screenshots/qwl_zz_end.png" ] && break; sleep 1; done
	sleep 1
	# a player config may point sshot_dir elsewhere (matchinfo/screenshots)
	mv "$GAME"/qw/qwl_*.png "$GAME"/qw/matchinfo/screenshots/qwl_*.png "$SHOTS"/ 2>/dev/null || true; ls "$SHOTS"/qwl_zz_end.png >/dev/null 2>&1 && echo "screenshots -> $SHOTS ($(ls "$SHOTS"/qwl_*.png | wc -l))" || echo "!! no screenshots"
}

steps=("$@"); [ ${#steps[@]} -eq 0 ] && steps=(build install)
for s in "${steps[@]}"; do echo "==> $s"; "step_$s"; done

#!/bin/sh -e
# Build QWLeague Setup (tools/setup/): dist/QWLeague-Setup.exe, the Windows
# installer that downloads the client's newest release from the API.
#   tools/setup/build.sh [--api https://dev.qwleague.com] [--out path]
# The API defaults to prod's. Cross-built with mingw like the client; it
# links the client's jansson from the cross-build's vcpkg (build that first:
# cmake --preset mingw64-x64-cross-release). Its icon is the client's
# (dist/windows/ezquake.ico, the QWL mark from assets/qwleague/gfx/qwl/_logo-mark-raw.png).
cd "$(dirname "$0")/../.."
api=https://qwleague.com
out=dist/QWLeague-Setup.exe
while [ $# -gt 0 ]; do
	case "$1" in
	--api) api=$2; shift 2 ;;
	--out) out=$2; shift 2 ;;
	*) echo "build.sh: unknown $1" >&2; exit 1 ;;
	esac
done
case "$api" in https://*) ;; *) echo "build.sh: --api must be https" >&2; exit 1 ;; esac
vcpkg=build-mingw64-x64-cross/vcpkg_installed/x64-mingw-static
[ -f "$vcpkg/lib/libjansson.a" ] || { echo "build.sh: no $vcpkg/lib/libjansson.a: configure the mingw cross-build first" >&2; exit 1; }
cc=${CC:-x86_64-w64-mingw32-gcc}
obj=build-mingw64-x64-cross/setup
mkdir -p "$obj" "$(dirname "$out")"
x86_64-w64-mingw32-windres -I tools/setup tools/setup/qwl_setup.rc -O coff -o "$obj/qwl_setup_res.o"
# windowscodecs is linked for its GUIDs only: no DLL beyond the KnownDLLs is imported (winhttp is
# loaded from System32 at run time, qwl_setup_net.c), so none is ever picked up from Setup's folder
# shellcheck disable=SC2086
$cc -std=gnu89 -O2 -municode -mwindows -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare -Wno-missing-field-initializers \
	-Wshadow -Wdeclaration-after-statement -Wmissing-prototypes -Wpointer-arith -Werror \
	-D_WIN32_WINNT=0x0A00 -DWINVER=0x0A00 -DUNICODE -D_UNICODE -DSETUP_API="\"$api\"" \
	-fstack-protector-strong -D_FORTIFY_SOURCE=2 \
	-Itools/setup -Isrc/qwleague/engine -I"$vcpkg/include" \
	tools/setup/qwl_setup.c tools/setup/qwl_setup_draw.c tools/setup/qwl_setup_show.c tools/setup/qwl_setup_gfx.c \
	tools/setup/qwl_setup_install.c tools/setup/qwl_setup_net.c tools/setup/qwl_setup_util.c \
	src/qwleague/engine/qwl_update_parse.c src/qwleague/engine/qwl_sha256.c "$obj/qwl_setup_res.o" \
	"$vcpkg/lib/libjansson.a" -lole32 -lshell32 -luuid -lwindowscodecs -lgdi32 \
	-ladvapi32 -lssp -static -s \
	-Wl,--dynamicbase,--nxcompat,--high-entropy-va,--no-insert-timestamp \
	-o "$out"
echo "built $out ($api)"

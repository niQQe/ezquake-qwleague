#!/usr/bin/env bash
# The sources of the libraries the AppImage bundles: the LGPL's offer, as
# ours is the GPL's (client.yml's release job puts them beside the release's
# source, QWLEAGUE.md's Updates).
#
#   tools/linux/lib-sources.sh <libs list> <out folder> [--fetch]
#
# <libs list>: the bundled libraries' paths, one a line (package-linux.sh's
# dist/qwleague-libs-<arch>.txt). Each is traced to the Debian source package
# it's built from (dpkg -S, dpkg-query); their names and versions go to
# <out>/SOURCES, sorted, and its key to <out>/KEY (the first 16 hex digits of
# its sha256: the same libraries, the same key, so an archive of them is made
# once). --fetch also downloads those sources (apt-get source: deb-src on)
# into <out>/src.
set -euo pipefail
list=$1
out=$2
fetch=${3:-}

# The Debian package that installed lib ("" none): dpkg names a file by the
# path its package shipped, which /usr's merge may have moved under or out of /usr
package_of() {
	local p q pkg
	for p in "$1" "$(readlink -f "$1")"; do
		for q in "$p" "${p#/usr}" "/usr$p"; do
			if pkg=$(dpkg -S "$q" 2> /dev/null | head -1 | sed 's/[:,].*//') && [ -n "$pkg" ]; then
				echo "$pkg"
				return
			fi
		done
	done
}

mkdir -p "$out"
sources=()
while read -r lib; do
	[ -n "$lib" ] || continue
	pkg=$(package_of "$lib")
	[ -n "$pkg" ] || { echo "!! no Debian package has $lib: its source can't be named" >&2; exit 1; }
	sources+=("$(dpkg-query -W -f='${source:Package} ${source:Version}' "$pkg")")
done < "$list"
printf '%s\n' "${sources[@]}" | sort -u > "$out/SOURCES"
sha256sum "$out/SOURCES" | cut -c1-16 > "$out/KEY"

if [ "$fetch" = --fetch ]; then
	mkdir -p "$out/src"
	while read -r name version; do
		(cd "$out/src" && apt-get source --download-only -qq "$name=$version" < /dev/null)
	done < "$out/SOURCES"
fi

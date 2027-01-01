#!/usr/bin/env bash
# The client's tests: our engine-side units built natively (gcc, gnu89) with
# the check's strict warnings as errors, _GNU_SOURCE (as on Linux) and the
# sanitizers, then run. `tools/qwl_dev.sh
# test` runs this; CI runs it on every push.
#
#   test_sha256      SHA-256 / base64url against their standards' vectors
#   test_url         the sign-in listener's URL text
#   test_host        the host's numbers from outside text, its files written whole
#   test_sse         the event stream's wire: every split, every line end, the hostile cases
#   test_model       the model parsers: known files, every truncation, lies
#   test_pack        the art archives' parser: real writers' zips, every truncation, lies, names
#   test_install     the game folder from the environment, its home, the install and its Quake
#   test_import      the import's parsers: qw:// handlers, Steam's libraries, .desktop and mimeapps files
#   test_import_copy the import end to end on the jobs pool: pick, copy, keep, find, browse (and threads)
#   test_update      the self-update's releases: the API's real manifest, every rule broken, what's changed
#   test_voice_net   voice's replay window and body readers
#   test_voice_wire  the game server's voice wire: its 8-bit sequence made 20 ms frame numbers
#   test_voice_game  voice on the game server: whose is played, what's sent, and neither once you left it
#   test_stun        the STUN ping: its packets, the median, a sweep over loopback
#   test_api         the API client's cache and parsers against real answers, direct messages
#   test_api threads ...its cache with four workers, under the thread sanitizer
#   test_servers     your ping and choice per server, their save, the ping measured again
#   voice            voice's jitter buffer and mic (tools/voice/qwl_voice_test.c)
#   fuzz_*           each parser fed mutations of its corpus: QWL_FUZZ_RUNS
#                    each (gcc's driver, fuzz_main.c); with QWL_FUZZ_SECONDS
#                    and clang, libFuzzer instead, coverage-guided, that long
#
# Builds go to $QWL_TEST_BUILD (default ~/.cache/qwl-tests). Needs gcc,
# pkg-config, and the dev packages of jansson, SDL2 and opus.
set -uo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
OUT="${QWL_TEST_BUILD:-$HOME/.cache/qwl-tests}"
mkdir -p "$OUT"
cd "$HERE"

ENG="$ROOT/src/qwleague/engine"
API="$ENG/api"
# _GNU_SOURCE as the Linux build has it: glibc then declares more (fadd ...), and a name of ours that clashes shows
W="-D_GNU_SOURCE -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare -Wno-missing-field-initializers -Wshadow -Wdeclaration-after-statement -Wmissing-prototypes -Wpointer-arith -Werror"
SAN="-U_FORTIFY_SOURCE -fsanitize=address,undefined,float-cast-overflow,float-divide-by-zero -fno-sanitize-recover=all"
INC="-I$HERE -I$HERE/stub -I$ENG -I$API $(pkg-config --cflags sdl2 jansson opus)"
LIBS="$(pkg-config --libs sdl2 jansson opus) -lm"
APISRC="$API/qwl_api_cache.c $API/qwl_api_json.c $API/qwl_api_url.c $API/qwl_api_games.c $API/qwl_api_players.c
        $API/qwl_api_clans.c $API/qwl_api_tourn.c $API/qwl_api_notify.c $API/qwl_api_friends.c $API/qwl_api_shop.c $API/qwl_api_stats.c
        $API/qwl_api_matchmaking.c $API/qwl_api_me.c $API/qwl_api_chat.c $API/qwl_api_comments.c $API/qwl_api_custom.c $API/qwl_api_voice.c
        $API/qwl_api_act.c $API/qwl_api_arranged.c $API/qwl_api_challenge.c $API/qwl_api_servers.c $API/qwl_api_cap_offer.c
        $ENG/qwl_stun.c $ENG/qwl_pool.c $ENG/qwl_sha256.c
        fake_api.c"
COMMON="qwl_test.c stub/stub.c"
# (qwl_api_pings.c isn't in APISRC: test_api.c, test_servers.c and fuzz_api.c include it, to reach what's static in it)
failed=0

build() {   # name, flags, sources...
	local name=$1 flags=$2; shift 2
	if ! gcc -std=gnu89 -g -O1 $W $flags $INC "$@" $LIBS -o "$OUT/$name" 2> "$OUT/$name.log"; then
		echo "BUILD FAILED: $name"; sed 's|^|  |' "$OUT/$name.log" | head -30; failed=1; return 1
	fi
}
run() {     # name, command...
	local name=$1; shift
	if "$@" > "$OUT/$name.out" 2>&1; then echo "ok    $name: $(tail -1 "$OUT/$name.out")"
	else echo "FAIL  $name"; sed 's|^|  |' "$OUT/$name.out" | tail -40; failed=1; return 1; fi
}

# vendored rnnoise: its own warnings fenced (c-standard.md §1), built once
if [ ! -f "$OUT/rnnoise.a" ] || [ -n "$(find "$ROOT/src/rnnoise" -newer "$OUT/rnnoise.a" -name '*.c' | head -1)" ]; then
	rm -f "$OUT"/rnnoise_*.o
	for f in celt_lpc denoise kiss_fft pitch rnn rnn_data; do
		gcc -std=gnu99 -g -O1 -w $SAN -c "$ROOT/src/rnnoise/$f.c" -o "$OUT/rnnoise_$f.o" || failed=1
	done
	ar rcs "$OUT/rnnoise.a" "$OUT"/rnnoise_*.o
fi

build test_sha256 "$SAN" test_sha256.c qwl_test.c "$ENG/qwl_sha256.c" && run test_sha256 "$OUT/test_sha256"
build test_url "$SAN" test_url.c $COMMON "$API/qwl_api_url.c" && run test_url "$OUT/test_url"
build test_host "$SAN" test_host.c $COMMON "$ENG/qwl_host_io.c" && run test_host "$OUT/test_host"
build test_sse "$SAN" test_sse.c $COMMON "$API/qwl_api_sse.c" && run test_sse "$OUT/test_sse"
build test_model "$SAN" test_model.c $COMMON "$ENG/qwl_model3d_parse.c" && run test_model "$OUT/test_model"
python3 "$HERE/gen_pack.py" "$OUT/pack" && build test_pack "$SAN" test_pack.c $COMMON "$ENG/qwl_pack_parse.c" &&
	run test_pack "$OUT/test_pack" "$OUT/pack" || failed=1
build test_install "$SAN" test_install.c $COMMON "$ENG/qwl_install.c" && run test_install "$OUT/test_install"
build test_import "$SAN" test_import.c $COMMON "$ENG/qwl_import_parse.c" && run test_import "$OUT/test_import"
IMPORT="$ENG/qwl_import.c $ENG/qwl_import_os.c $ENG/qwl_import_parse.c $ENG/qwl_install.c $ENG/qwl_pool.c $ENG/qwl_host_io.c"
build test_import_copy "$SAN" test_import_copy.c $COMMON $IMPORT && run test_import_copy "$OUT/test_import_copy"
build test_import_tsan "-fsanitize=thread" test_import_copy.c $COMMON $IMPORT && run test_import_threads setarch "$(uname -m)" -R "$OUT/test_import_tsan"
build test_update "$SAN" test_update.c $COMMON "$ENG/qwl_update_parse.c" && run test_update "$OUT/test_update" "$HERE/fixtures/update"
build test_voice_net "$SAN" test_voice_net.c qwl_test.c && run test_voice_net "$OUT/test_voice_net"
build test_voice_wire "$SAN" test_voice_wire.c qwl_test.c "$ENG/qwl_voice_wire.c" && run test_voice_wire "$OUT/test_voice_wire"
build test_voice_game "$SAN" test_voice_game.c $COMMON "$ENG/qwl_voice_game.c" && run test_voice_game "$OUT/test_voice_game"
build test_stun "$SAN" test_stun.c qwl_test.c && run test_stun "$OUT/test_stun"
build test_api "$SAN" test_api.c $COMMON $APISRC && run test_api "$OUT/test_api"
build test_servers "$SAN" test_servers.c $COMMON $APISRC && run test_servers "$OUT/test_servers"
# the thread sanitizer wants address randomisation off on newer kernels
build test_api_tsan "-fsanitize=thread" test_api.c $COMMON $APISRC && run test_api_threads setarch "$(uname -m)" -R "$OUT/test_api_tsan" threads
build voice "$SAN" "$ROOT/tools/voice/qwl_voice_test.c" "$ENG/qwl_voice_jitter.c" "$ENG/qwl_voice_mic.c" "$OUT/rnnoise.a" && run voice "$OUT/voice"

# fuzzing: gcc's driver for a fixed number of mutations, or libFuzzer for a time
fuzz() {    # name, runs, corpus, sources...
	local name=$1 runs=$2 corpus=$3; shift 3
	if [ -n "${QWL_FUZZ_SECONDS:-}" ] && command -v clang > /dev/null; then
		local work="$OUT/corpus_$name"; mkdir -p "$work"; cp "$corpus"/* "$work"/ 2> /dev/null
		if clang -g -O1 -fsanitize=fuzzer,address,undefined -fno-sanitize-recover=all $INC "$@" $LIBS -o "$OUT/$name.lf" 2> "$OUT/$name.log"; then
			(cd "$OUT" && run "$name" "./$name.lf" -max_total_time="$QWL_FUZZ_SECONDS" -max_len=65536 "$work") || failed=1   # (run's in a subshell: its failed=1 isn't ours)
		else echo "BUILD FAILED: $name (libFuzzer)"; sed 's|^|  |' "$OUT/$name.log" | head -20; failed=1; fi
	else
		build "$name" "$SAN" "$@" fuzz_main.c && { (cd "$OUT" && QWL_FUZZ_RUNS="${QWL_FUZZ_RUNS:-$runs}" run "$name" "./$name" "$corpus") || failed=1; }
	fi
}
fuzz fuzz_url 100000 "$HERE/corpus/url" fuzz_url.c $COMMON "$API/qwl_api_url.c"
fuzz fuzz_sse 100000 "$HERE/corpus/sse" fuzz_sse.c $COMMON "$API/qwl_api_sse.c"
fuzz fuzz_voice 100000 "$HERE/corpus/voice" fuzz_voice.c qwl_test.c
fuzz fuzz_voice_wire 100000 "$HERE/corpus/voice_wire" fuzz_voice_wire.c qwl_test.c
fuzz fuzz_stun 100000 "$HERE/corpus/stun" fuzz_stun.c qwl_test.c
fuzz fuzz_model 100000 "$HERE/corpus/model" fuzz_model.c $COMMON "$ENG/qwl_model3d_parse.c"
fuzz fuzz_pack 100000 "$HERE/corpus/pack" fuzz_pack.c $COMMON "$ENG/qwl_pack_parse.c"
fuzz fuzz_import 100000 "$HERE/corpus/import" fuzz_import.c $COMMON "$ENG/qwl_import_parse.c"
fuzz fuzz_update 100000 "$HERE/corpus/update" fuzz_update.c $COMMON "$ENG/qwl_update_parse.c"
fuzz fuzz_host 100000 "$HERE/corpus/host" fuzz_host.c $COMMON "$ENG/qwl_host_io.c"
fuzz fuzz_api 1500 "$HERE/fixtures/api" fuzz_api.c $COMMON $APISRC
# every answer with its leaves pushed to extremes (gen_hostile.py), each once, under the sanitizers
python3 "$HERE/gen_hostile.py" "$HERE/fixtures/api" "$OUT/hostile_api" > /dev/null &&
	QWL_FUZZ_RUNS=0 fuzz fuzz_api_hostile 0 "$OUT/hostile_api" fuzz_api.c $COMMON $APISRC

[ $failed = 0 ] && echo "tests: all passed" || echo "tests: FAILED"
exit $failed

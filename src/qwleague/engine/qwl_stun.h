/*
QWLeague: your ping to the game servers, measured as the website measures it
(ping-based server selection; the website's $lib/stunPing.ts): a STUN Binding
request to qwfwd on each server (its UDP port, the API's STUN_PORT), which
answers it, timed over the same path the game's packets take. qwfwd runs on
every box all the time, so this works though a match's server only exists
while it's played. The browser has to go through WebRTC's ICE for this; we
send the request ourselves.

Depends on nothing of the engine's (no quakedef.h, no SDL), so it builds and
runs on its own under test (tools/tests/test_stun.c).
*/
#ifndef QWL_STUN_H
#define QWL_STUN_H

#include <stddef.h>

#define QWL_STUN_PROBES      8      // probes per server; the first is a warm-up and isn't counted (the website's PROBES)
#define QWL_STUN_MIN_REPLIES 4      // fewer counted replies than this: unreachable (its MIN_REPLIES)
#define QWL_STUN_HOST        64
#define QWL_STUN_MAX         32     // targets a sweep takes at most (the API lists a continent's servers: a dozen)
#define QWL_STUN_LEN         20     // a request, and the least a reply can be (the header)

typedef struct { char host[QWL_STUN_HOST]; int port; } qwl_stun_target_t;
// One server's measurement: median_ms the median of its counted replies'
// round trips (< 0: unreachable), of `probes` counted.
typedef struct { float median_ms; int replies, probes; } qwl_stun_result_t;

// A sweep: every target, QWL_STUN_PROBES rounds of one probe each, all the
// targets' in a round sent together (a native socket, unlike the browser's,
// doesn't skew one probe with another). progress (optional), after each
// round, with the rounds done and their total; ctx is passed back.
typedef struct {
	const qwl_stun_target_t *targets;
	int n;
	void (*progress)(void *ctx, int done, int total);
	void *ctx;
} qwl_stun_sweep_t;

// Measure every target (at most QWL_STUN_MAX) into out[0..n-1]. Blocking:
// for a worker thread, never the main one. About a second when every target
// answers; each round waits a second for one that doesn't, so a silent one
// makes it eight. Hosts are resolved first, one after another, for at most
// a few seconds all told (what's left after that, and a host that doesn't
// resolve, is unreachable). Returns how many targets answered at least one
// probe, or -1 with err set when it can't run (no socket, no memory, more
// targets than it takes).
int QWL_Stun_Measure(const qwl_stun_sweep_t *s, qwl_stun_result_t *out, char *err, size_t errn);

#endif

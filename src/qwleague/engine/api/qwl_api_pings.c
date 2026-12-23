/*
QWLeague API client: your ping to the game servers (qwl_api.h's qwl_pings_t),
as the website's Play does it (its stores/pingSweep.svelte.ts): the servers
of a continent to ping (GET /api/pings/targets) and its external qwfwd
proxies (a route to a server can go through one: the lobby's choice), each
STUN-pinged (qwl_stun.h), the result stored on the server (POST /api/pings). The
matchmaker reads those: a lobby goes to the server with the lowest average
ping that's within every player's cap, so a search without them is never
paired. A join sweeps first when they aren't fresh (QWLA_PingsEnsure, from
the join's write: qwl_api_matchmaking.c); PLAY sweeps as it shows them; the
player asks for one, fresh or not (QWL_API_PingRemeasure). What the site
then has per server: qwl_api_servers.c.

One sweep at a time, whoever asks (pings_run, held the whole sweep; taken
before qwla_mutex, never inside it). Pings are taken as fresh only when
both the client's last sweep is under the hour and the API agrees
(/api/pings/fresh: it also counts a server come up since). They're the
account's: another account's are dropped, and swept again for it. The
shape: qwl_api_internal.h.
*/

#include "quakedef.h"
#include "qwl_api.h"
#include "qwl_api_internal.h"
#include "qwl_host.h"

#include <limits.h>

#define PINGS_FRESH 3600.0   // a sweep this old is done again before a join (the API's PING_FRESH_SEC)
#define PINGS_RETRY 30.0     // PLAY's sweep, failed, asked again after this (a join's always tries)
typedef char pings_fit[QWL_PINGS <= QWL_STUN_MAX ? 1 : -1];   // (a sweep takes every target the table holds)

static SDL_mutex  *pings_run;      // the one sweep at a time (QWLA_PingsInit)
static qwl_pings_t pings;          // qwla_mutex, as are the rest
static double      pings_at;       // the last good sweep (Sys_DoubleTime)...
static int         pings_sess;     // ...the account the snapshot is (qwla_session_gen): another's is dropped
static double      pings_failed_at;
static qbool       pings_bg_busy;  // PLAY's sweep job is queued or on
static char        pings_want[8];  // ...the continent it's for
static qbool       again_busy;     // the player's own sweep's job is queued or on...
static int         again_sess;     // ...the account that asked

void QWLA_PingsInit(void)
{
	if (!(pings_run = SDL_CreateMutex())) Com_Printf("QWLeague: no ping lock (%s): no ping sweeps, so no queueing\n", SDL_GetError());
}

// t[key] into dst (n) whole: false when it isn't a string, or doesn't fit
// (cut, it would be another host, another region).
static qbool Pings_Str(json_t *t, const char *key, char *dst, size_t n)
{
	const char *v = json_string_value(json_object_get(t, key));
	return v && strlcpy(dst, v, n) < n;
}

// One of GET /api/pings/targets's entries into *out: a server's (its
// region) or, `proxy`, an external proxy's (its id). A host and a region
// reach a socket and a request: what they can be, whole, nothing else; an id
// 1..INT_MAX. False: dropped.
static qbool Parse_Target(json_t *t, qbool proxy, qwla_ping_target_t *out)
{
	json_int_t port = json_integer_value(json_object_get(t, "port")), id = json_integer_value(json_object_get(t, "proxy_id"));
	memset(out, 0, sizeof(*out));
	if (proxy && (id < 1 || id > INT_MAX)) return false;
	if (!proxy && (!Pings_Str(t, "region", out->region, sizeof(out->region)) || !QWLA_Chars(out->region, "_-"))) return false;
	if (!Pings_Str(t, "host", out->to.host, sizeof(out->to.host)) || !QWLA_Chars(out->to.host, ".-")) return false;
	if (port < 1 || port > 65535) return false;
	out->proxy_id = proxy ? (int)id : 0;
	out->to.port = (int)port;
	return true;
}

// GET /api/pings/targets's answer into out (at most max): its servers, then
// its proxies, the entries that are what they can be (the rest dropped).
// The tests reach it by including this file.
static int Parse_Targets(json_t *root, qwla_ping_target_t *out, int max)
{
	static const char *const lists[] = { "targets", "proxies" };
	json_t *t;
	size_t i;
	int n = 0, l;
	for (l = 0; l < 2; l++) {
		json_array_foreach(json_object_get(root, lists[l]), i, t) {
			if (n == max) { QWL_TableFull("ping targets (QWL_PINGS)", max); return n; }
			if (Parse_Target(t, l == 1, &out[n])) n++;
		}
	}
	return n;
}

// Another account's snapshot dropped (none: nothing). Under qwla_mutex.
static void Pings_OwnLocked(void)
{
	if (pings_sess == qwla_session_gen) return;
	memset(&pings, 0, sizeof(pings));
	pings_sess = qwla_session_gen;
	pings_at = pings_failed_at = 0;
	pings.gen = ++qwla_snap_gen;
}

// The client's last sweep of `continent` is this account's and under the
// hour. Under qwla_mutex.
static qbool Pings_Fresh(const char *continent)
{
	return pings.state == QWL_LADDER_READY && !strcmp(pings.continent, continent) && pings_sess == qwla_session_gen
	       && Sys_DoubleTime() - pings_at < PINGS_FRESH;
}

static void Pings_Progress(void *ctx, int done, int total)
{
	SDL_LockMutex(qwla_mutex);
	if (*(const int *)ctx == qwla_session_gen) {
		pings.done = done;
		pings.total = total;
		pings.gen = ++qwla_snap_gen;
	}
	SDL_UnlockMutex(qwla_mutex);
}

// The sweep done and stored, unless the account moved on meanwhile (then
// dropped, never left LOADING). True.
static qbool Pings_Done(int sess)
{
	SDL_LockMutex(qwla_mutex);
	Pings_OwnLocked();
	if (sess == qwla_session_gen) {
		pings.state = QWL_LADDER_READY;
		pings.error[0] = '\0';
		pings_at = Sys_DoubleTime();
		pings.gen = ++qwla_snap_gen;
		QWLA_MyPingsStaleLocked();
	}
	SDL_UnlockMutex(qwla_mutex);
	return true;
}

// The sweep failed: why (`why` into err first, unless NULL: err has it
// already) is the snapshot's, unless the account moved on meanwhile (then
// dropped, never left LOADING). False.
static qbool Pings_Fail(int sess, const char *why, char *err, size_t errn)
{
	if (why) strlcpy(err, why, errn);
	SDL_LockMutex(qwla_mutex);
	Pings_OwnLocked();
	if (sess == qwla_session_gen) {
		pings.state = QWL_LADDER_FAILED;
		strlcpy(pings.error, err, sizeof(pings.error));
		pings_failed_at = Sys_DoubleTime();
		pings.gen = ++qwla_snap_gen;
	}
	SDL_UnlockMutex(qwla_mutex);
	return false;
}

// What POST /api/pings takes: {"results": [{region, median_ms (null: no
// answer), replies, probes}], "proxies": [{proxy_id, ...the same}]},
// malloc'd (NULL: out of memory).
static char *Pings_Body(const qwla_ping_target_t *t, const qwl_stun_result_t *res, int n)
{
	json_t *o = json_object(), *a = json_array(), *p = json_array();
	char *body = NULL;
	int i, bad = !o || !a || !p;
	for (i = 0; i < n && !bad; i++) {   // (each set's own failure counted: out of memory, the body not sent)
		json_t *r = json_object();
		bad |= !r || (t[i].proxy_id ? json_object_set_new(r, "proxy_id", json_integer(t[i].proxy_id))
		                            : json_object_set_new(r, "region", json_string(t[i].region)))
		       || json_object_set_new(r, "median_ms", res[i].median_ms >= 0 ? json_real(res[i].median_ms) : json_null())
		       || json_object_set_new(r, "replies", json_integer(res[i].replies))
		       || json_object_set_new(r, "probes", json_integer(res[i].probes));
		bad |= json_array_append_new(t[i].proxy_id ? p : a, r) != 0;   // (takes r, NULL too: refused)
	}
	if (!bad) {
		bad |= json_object_set_new(o, "results", a) != 0;
		bad |= json_object_set_new(o, "proxies", p) != 0;
		a = p = NULL;   // (o's now, or freed by a refusal)
	}
	if (!bad) body = json_dumps(o, JSON_COMPACT | JSON_REAL_PRECISION(5));
	if (a) json_decref(a);
	if (p) json_decref(p);
	if (o) json_decref(o);
	return body;
}

// The servers of `continent` to ping, into t (at most QWL_PINGS): how many,
// or -1 with err set.
static int Pings_Targets(const char *continent, qwla_ping_target_t *t, char *err, size_t errn)
{
	static char buf[QWLA_RESP_MAX];   // pings_run's: one sweep at a time
	qwla_buf_t out = { buf, 0, sizeof(buf) };
	char path[64];
	json_error_t jerr;
	json_t *root;
	long status;
	int n;
	snprintf(path, sizeof(path), "/api/pings/targets?continent=%s", continent);   // (QWLA_Continent: nothing to escape)
	status = QWLA_Request("GET", path, NULL, true, &out, NULL, err, errn);
	if (status != 200) {
		if (status > 0) QWLA_Error(status, buf, err, errn);
		return -1;
	}
	if (!(root = json_loads(buf, 0, &jerr))) { strlcpy(err, "The server's list of servers to ping didn't read", errn); return -1; }
	n = Parse_Targets(root, t, QWL_PINGS);
	json_decref(root);
	return n;
}

// Whether the API, too, has this account's pings to every server of
// `continent` fresh (GET /api/pings/fresh). Not answered: as though it had
// (the client's own clock is the rest of the rule). pings_run held.
static qbool Pings_ServerFresh(const char *continent)
{
	static char buf[256];   // pings_run's
	qwla_buf_t out = { buf, 0, sizeof(buf) };
	char path[64], err[96];
	json_t *root;
	qbool fresh = true;
	snprintf(path, sizeof(path), "/api/pings/fresh?continent=%s", continent);   // (QWLA_Continent: nothing to escape)
	if (QWLA_Request("GET", path, NULL, true, &out, NULL, err, sizeof(err)) == 200 && (root = json_loads(buf, 0, NULL))) {
		fresh = !json_is_false(json_object_get(root, "fresh"));
		json_decref(root);
	}
	return fresh;
}

// A sweep for `continent`, start to end (pings_run held). The answer the
// API gives back isn't needed: what was stored is what was sent.
static qbool Pings_Sweep(const char *continent, char *err, size_t errn)
{
	static char buf[1024];   // pings_run's
	qwla_ping_target_t t[QWL_PINGS];
	qwl_stun_target_t to[QWL_PINGS];
	qwl_stun_result_t res[QWL_PINGS];
	qwl_stun_sweep_t sw;
	qwla_buf_t out = { buf, 0, sizeof(buf) };
	char *body;
	long status;
	int sess, n, i, answered, servers = 0;
	SDL_LockMutex(qwla_mutex);
	Pings_OwnLocked();
	sess = qwla_session_gen;
	strlcpy(pings.continent, continent, sizeof(pings.continent));
	pings.state = QWL_LADDER_LOADING;
	pings.done = 0;
	pings.total = QWL_STUN_PROBES;
	pings.gen = ++qwla_snap_gen;
	SDL_UnlockMutex(qwla_mutex);

	if ((n = Pings_Targets(continent, t, err, errn)) < 0) return Pings_Fail(sess, NULL, err, errn);
	for (i = 0; i < n; i++) {
		to[i] = t[i].to;
		servers += !t[i].proxy_id;
	}
	if (!servers) return Pings_Fail(sess, "No servers are up on your continent right now", err, errn);
	sw.targets = to;
	sw.n = n;
	sw.progress = Pings_Progress;
	sw.ctx = &sess;
	if ((answered = QWL_Stun_Measure(&sw, res, err, errn)) < 0) return Pings_Fail(sess, NULL, err, errn);
	for (answered = 0, i = 0; i < n; i++) answered += !t[i].proxy_id && res[i].replies > 0;   // (the servers': a proxy alone isn't a sweep)
	if (!answered) return Pings_Fail(sess, "No server answered your ping - is UDP blocked?", err, errn);
	if (!(body = Pings_Body(t, res, n))) return Pings_Fail(sess, "Out of memory", err, errn);
	status = QWLA_Request("POST", "/api/pings", body, true, &out, NULL, err, errn);
	free(body);
	if (status != 200) {
		if (status > 0) QWLA_Error(status, buf, err, errn);
		return Pings_Fail(sess, NULL, err, errn);
	}
	return Pings_Done(sess);
}

qbool QWLA_PingsEnsure(const char *continent, char *err, size_t errn)
{
	qbool ok;
	if (!pings_run) { strlcpy(err, "The client can't check your ping (no lock)", errn); return false; }
	if (!QWLA_Continent(continent)) { strlcpy(err, "Pick your continent before you queue.", errn); return false; }
	SDL_LockMutex(pings_run);
	SDL_LockMutex(qwla_mutex);
	Pings_OwnLocked();
	ok = Pings_Fresh(continent);
	SDL_UnlockMutex(qwla_mutex);
	if (!ok || !Pings_ServerFresh(continent)) ok = Pings_Sweep(continent, err, errn);
	SDL_UnlockMutex(pings_run);
	return ok;
}

// PLAY's sweep, on a worker.
static int Pings_Job(void *p)
{
	char continent[8], err[QWL_ERROR_LEN];
	(void)p;
	SDL_LockMutex(qwla_mutex);
	strlcpy(continent, pings_want, sizeof(continent));
	SDL_UnlockMutex(qwla_mutex);
	QWLA_PingsEnsure(continent, err, sizeof(err));   // (its failure is the snapshot's to show)
	SDL_LockMutex(qwla_mutex);
	pings_bg_busy = false;
	SDL_UnlockMutex(qwla_mutex);
	return 0;
}

void QWL_API_PingSweep(const char *continent)
{
	double now = Sys_DoubleTime();
	if (!QWLA_Continent(continent)) return;
	SDL_LockMutex(qwla_mutex);
	if (pings.state != QWL_LADDER_LOADING) Pings_OwnLocked();   // (one on: its end drops it)
	if (qwla_session[0] && !pings_bg_busy && !again_busy && pings.state != QWL_LADDER_LOADING && !Pings_Fresh(continent)
	    && !(pings.state == QWL_LADDER_FAILED && !strcmp(pings.continent, continent) && now - pings_failed_at < PINGS_RETRY)) {
		strlcpy(pings_want, continent, sizeof(pings_want));
		if (QWLA_Submit(Pings_Job, NULL)) pings_bg_busy = true;   // (no worker free: asked again next frame)
	}
	SDL_UnlockMutex(qwla_mutex);
}

// The player's own sweep over: how it went is the snapshot's to say. Failed,
// what was held before it (was, in at was_at) stands again if it was good: the
// site still has it. Under qwla_mutex, for the account it's for.
static void Remeasure_DoneLocked(qbool ok, const char *err, const qwl_pings_t *was, double was_at)
{
	if (!ok && was->state == QWL_LADDER_READY) {
		pings.state = was->state;
		strlcpy(pings.continent, was->continent, sizeof(pings.continent));
		pings.error[0] = '\0';
		pings_at = was_at;
	}
	pings.again = ok ? QWL_REMEASURE_DONE : QWL_REMEASURE_FAILED;
	strlcpy(pings.again_error, ok ? "" : err, sizeof(pings.again_error));
	pings.gen = ++qwla_snap_gen;
}

// The player's own sweep, on a worker: after the one that may be on.
static int Remeasure_Job(void *p)
{
	static qwl_pings_t was;   // pings_run's: one sweep at a time
	char continent[8], err[QWL_ERROR_LEN] = "";
	double was_at;
	qbool ours, ok;
	(void)p;
	SDL_LockMutex(pings_run);
	SDL_LockMutex(qwla_mutex);
	Pings_OwnLocked();
	ours = again_sess == qwla_session_gen;
	was = pings;
	was_at = pings_at;
	strlcpy(continent, pings.again_continent, sizeof(continent));
	SDL_UnlockMutex(qwla_mutex);
	ok = ours && Pings_Sweep(continent, err, sizeof(err));
	SDL_LockMutex(qwla_mutex);
	if (again_sess == qwla_session_gen) Remeasure_DoneLocked(ok, err, &was, was_at);
	again_busy = false;
	SDL_UnlockMutex(qwla_mutex);
	SDL_UnlockMutex(pings_run);
	return 0;
}

void QWL_API_PingRemeasure(const char *continent)
{
	if (!QWLA_Continent(continent)) return;
	SDL_LockMutex(qwla_mutex);
	if (pings.state != QWL_LADDER_LOADING) Pings_OwnLocked();   // (one on: its end drops it)
	if (qwla_session[0] && pings.again != QWL_REMEASURE_ON) {
		strlcpy(pings.again_continent, continent, sizeof(pings.again_continent));
		pings.again_error[0] = '\0';
		if (pings_run && !again_busy && QWLA_Submit(Remeasure_Job, NULL)) {
			pings.again = QWL_REMEASURE_ON;
			again_busy = true;
			again_sess = qwla_session_gen;
		}
		else {   // (no lock: no sweeps at all; else no worker free, or the last account's still on)
			pings.again = QWL_REMEASURE_FAILED;
			strlcpy(pings.again_error, pings_run ? "Busy - try again" : "The client can't check your ping (no lock)",
			        sizeof(pings.again_error));
		}
		pings.gen = ++qwla_snap_gen;
	}
	SDL_UnlockMutex(qwla_mutex);
}

void QWL_API_Pings(qwl_pings_t *out)
{
	SDL_LockMutex(qwla_mutex);
	if (pings.state != QWL_LADDER_LOADING) Pings_OwnLocked();
	if (out->gen != pings.gen) *out = pings;
	SDL_UnlockMutex(qwla_mutex);
}

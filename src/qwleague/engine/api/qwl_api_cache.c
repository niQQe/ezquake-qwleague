/*
QWLeague API client: the keyed snapshot cache most reads go through. A kind
of snapshot (QWLA_CACHE) keeps a few keys' copies; asking for one returns
what's in and, when it's due, fetches it again on a worker; the caller's own
copy is refreshed only when the snapshot changed (gen). Optimistic edits
(QWLA_CacheEdited) and the writes behind them (QWLA_Fire), and the loading
mock (qwl_mock_loading). The core: qwl_api.c; the rest: qwl_api_internal.h.
*/

#include "quakedef.h"
#include "qwl_api.h"
#include "qwl_api_internal.h"

#include <jansson.h>
#include <SDL_mutex.h>

#define KCACHE_RESP (QWLA_RESP_MAX * 8)   // a snapshot's answer at most (the clan directory's, a profile's 50 matches)

// What's due, the one staleness rule: a snapshot that's in is fetched again
// once it's older than its kind's freshness (a minute by default); one that
// failed, after QWLA_RETRY, or at once after QWL_API_RetryNow. Made stale (an
// event, an edit's answer), never sooner than QWLA_FLOOR after the last
// fetch began: a burst of events is one or two fetches, not one each.
static double retry_at = -1000;   // QWL_API_RetryNow's moment: what failed before it is due (QWLA_Due), guarded by mutex

#define QWLA_RETRY 10.0   // seconds before a failed snapshot is asked for again
#define QWLA_FLOOR 0.5    // ...and between two fetches of one, at the least

qbool QWLA_Due(double at, qbool ready, float fresh)
{
	double age = Sys_DoubleTime() - at;
	if (ready) return age > (fresh > 0 ? fresh : 60);
	return age > QWLA_RETRY || at < retry_at;
}

void QWL_API_RetryNow(void)
{
	SDL_LockMutex(qwla_mutex);
	retry_at = Sys_DoubleTime();
	SDL_UnlockMutex(qwla_mutex);
}

static qwl_mock_fetch_t mock_fetch;   // qwl_mock_loading (the main thread's: every getter runs on it)

void QWL_API_MockFetch(qwl_mock_fetch_t mode)
{
	mock_fetch = mode >= QWL_MOCK_OFF && mode <= QWL_MOCK_OFFLINE ? mode : QWL_MOCK_OFF;
}

qwl_mock_fetch_t QWL_API_MockFetching(void)
{
	return mock_fetch;
}

// qwl_mock_loading on: out (size bytes, its state first, its error at
// err_off) emptied and made what the mock says; true. Off: false, untouched.
static qbool Mock_Out(void *out, size_t size, size_t err_off)
{
	if (mock_fetch == QWL_MOCK_OFF) return false;
	memset(out, 0, size);   // (its key too: the real one differs, and is copied back once it's off)
	*(qwl_ladder_state_t *)out = mock_fetch == QWL_MOCK_LOADING ? QWL_LADDER_LOADING : QWL_LADDER_FAILED;
	if (mock_fetch != QWL_MOCK_LOADING) QWL_API_FailText(mock_fetch == QWL_MOCK_FAILED ? 500 : -1, "", (char *)out + err_off, QWL_ERROR_LEN);
	return true;
}

static int KCache_Job(void *p)
{
	qwla_slot_t *s = (qwla_slot_t *)p;
	qwla_cache_t *kc = s->kc;
	char path[256], key[96], err[160];
	char *buf = (char *)malloc(KCACHE_RESP);   // (a worker: malloc, c-standard §9)
	qwla_buf_t out = { buf, 0, KCACHE_RESP };
	void *got = calloc(1, kc->size);
	qwla_khead_t *gh = (qwla_khead_t *)got;
	json_error_t jerr;
	json_t *root;
	long status;
	int edits, sess;

	if (!buf || !got) {   // out of memory: nothing fetched; asked again as after a failure
		free(buf);
		free(got);
		SDL_LockMutex(qwla_mutex);
		s->busy = false;
		s->at = Sys_DoubleTime();
		SDL_UnlockMutex(qwla_mutex);
		return 0;
	}
	SDL_LockMutex(qwla_mutex);
	strlcpy(path, s->path, sizeof(path));
	strlcpy(key, ((qwla_khead_t *)s->data)->key, sizeof(key));
	edits = s->edits;
	sess = qwla_session_gen;
	SDL_UnlockMutex(qwla_mutex);

	strlcpy(gh->key, key, sizeof(gh->key));
	status = QWLA_Request("GET", path, NULL, true, &out, NULL, err, sizeof(err));

	root = status == 200 ? json_loads(buf, 0, &jerr) : NULL;
	if (root) {
		kc->parse(root, got);
		json_decref(root);
		strlcpy(gh->key, key, sizeof(gh->key));
	}
	if (!root || gh->state == QWL_LADDER_FAILED) {   // (the parse's: not what it should be)
		gh->state = QWL_LADDER_FAILED;
		QWL_API_FailText(status, err, (char *)got + kc->err_off, QWL_ERROR_LEN);
	}
	else {
		gh->state = QWL_LADDER_READY;
		if (kc->more) kc->more(got, &out);
	}
	SDL_LockMutex(qwla_mutex);
	// the slot may have been handed to another key meanwhile, or changed here
	// since this began (the server may not have had the change yet), or the
	// account it was fetched for be gone: stale
	// cppcheck-suppress knownConditionTrueFalse ; another thread bumps edits while the lock was let go
	if (s->edits != edits || (kc->mine && sess != qwla_session_gen)) s->at = -1000;   // ask again
	else if (!strcmp(((qwla_khead_t *)s->data)->key, key)) {
		// a failed refresh keeps what was in
		if (gh->state == QWL_LADDER_READY || ((qwla_khead_t *)s->data)->state != QWL_LADDER_READY) {
			memcpy(s->data, got, kc->size);
			((qwla_khead_t *)s->data)->gen = ++qwla_snap_gen;
		}
		s->at = Sys_DoubleTime();
	}
	s->busy = false;
	SDL_UnlockMutex(qwla_mutex);
	free(got);
	free(buf);
	return 0;
}

qwla_slot_t *QWLA_CacheFind(qwla_cache_t *kc, const char *key)
{
	int i;
	for (i = 0; i < QWLA_CACHE_SLOTS; i++)
		if (kc->slot[i].data && !strcmp(((qwla_khead_t *)kc->slot[i].data)->key, key)) return &kc->slot[i];
	return NULL;
}

// A slot (re)made for key: empty, on its way, fetched at once. Under mutex.
static void KCache_Reset(qwla_slot_t *s, const char *key)
{
	qwla_khead_t *h = (qwla_khead_t *)s->data;
	memset(s->data, 0, s->kc->size);
	strlcpy(h->key, key, sizeof(h->key));
	h->state = QWL_LADDER_LOADING;
	h->gen = ++qwla_snap_gen;
	s->at = s->sent = -1000;
	s->edits++;      // what's being fetched is for what was here
	s->pending = 0;
	s->sess = qwla_session_gen;
}

// The slot holding `key`, else the one to reuse for it: unused first, then
// the least recently asked-for that isn't being fetched. Under mutex.
static qwla_slot_t *KCache_Slot(qwla_cache_t *kc, const char *key)
{
	qwla_slot_t *pick = QWLA_CacheFind(kc, key);
	int i;
	if (pick) return pick;
	for (i = 0; i < QWLA_CACHE_SLOTS; i++) {
		qwla_slot_t *s = &kc->slot[i];
		if (!s->data) { pick = s; break; }
		if (!pick || (pick->busy && !s->busy) || (pick->busy == s->busy && s->used < pick->used)) pick = s;
	}
	if (!pick->data) pick->data = Q_malloc(kc->size);
	pick->kc = kc;
	KCache_Reset(pick, key);
	return pick;
}

qwla_slot_t *QWLA_CacheWant(qwla_cache_t *kc, const char *key, const char *path)
{
	qwla_slot_t *s = KCache_Slot(kc, key);
	double now = Sys_DoubleTime();
	if (kc->mine && s->sess != qwla_session_gen) KCache_Reset(s, key);   // another account's: not this one's to show
	s->used = now;
	strlcpy(s->path, path, sizeof(s->path));   // with its key, always: a job still queued for a slot handed to this key fetches this
	if (!s->busy && !s->pending && key[0] && now - s->sent >= QWLA_FLOOR
	    && QWLA_Due(s->at, ((qwla_khead_t *)s->data)->state == QWL_LADDER_READY, kc->fresh) && QWLA_Submit(KCache_Job, s)) {
		s->busy = true;
		s->sent = now;
	}
	return s;
}

void QWLA_CacheGet(qwla_cache_t *kc, const char *key, const char *path, void *out)
{
	qwla_khead_t *h, *o = (qwla_khead_t *)out;
	SDL_LockMutex(qwla_mutex);
	h = (qwla_khead_t *)QWLA_CacheWant(kc, key, path)->data;
	// the caller keeps its copy between frames: refreshed only when it changed
	if (o->gen != h->gen || strcmp(o->key, h->key)) memcpy(out, h, kc->size);
	SDL_UnlockMutex(qwla_mutex);
	Mock_Out(out, kc->size, kc->err_off);
}

void QWLA_CacheEdited(qwla_slot_t *s, qbool refetch)
{
	s->edits++;
	((qwla_khead_t *)s->data)->gen = ++qwla_snap_gen;
	if (refetch) s->at = -1000;
}

// A change sent to the server whose answer nothing waits for; once it's in,
// the snapshot it changed (kc / key, when given) is fetched again.
typedef struct { char method[8], path[128], key[96]; qwla_cache_t *kc; int sess; qbool held; } fire_t;   // held: it counts in its slot's pending

// Its snapshot's count of changes on their way, one less. Under mutex.
static void Fire_Landed(const fire_t *f, qbool refetch)
{
	qwla_slot_t *s;
	if (!f->kc || f->sess != qwla_session_gen || !(s = QWLA_CacheFind(f->kc, f->key))) return;   // (another account's: its slots started over)
	if (f->held && s->pending > 0) s->pending--;   // (one that took no count gives none back: it isn't another change's)
	if (refetch) QWLA_CacheEdited(s, true);
}

static int Fire_Job(void *p)
{
	fire_t *f = (fire_t *)p;
	char buf[512], err[160];
	qwla_buf_t out = { buf, 0, sizeof(buf) };
	qbool ours;
	SDL_LockMutex(qwla_mutex);
	ours = f->sess == qwla_session_gen;
	SDL_UnlockMutex(qwla_mutex);
	if (ours) QWLA_Request(f->method, f->path, strcmp(f->method, "POST") ? NULL : "{}", true, &out, NULL, err, sizeof(err));   // (the account it was made by is gone: never sent as the next one)
	SDL_LockMutex(qwla_mutex);
	Fire_Landed(f, true);
	SDL_UnlockMutex(qwla_mutex);
	free(f);
	return 0;
}

void QWLA_Fire(const char *method, const char *path, qwla_cache_t *kc, const char *key)
{
	fire_t *f;
	qwla_slot_t *s;
	if (strlen(path) >= sizeof(f->path)) {
		Com_Printf("QWLeague: %s %s not sent: its path is too long\n", method, path);
		return;
	}
	if (!(f = (fire_t *)calloc(1, sizeof(*f)))) return;
	strlcpy(f->method, method, sizeof(f->method));
	strlcpy(f->path, path, sizeof(f->path));
	if (kc) strlcpy(f->key, key, sizeof(f->key));
	f->kc = kc;
	SDL_LockMutex(qwla_mutex);
	f->sess = qwla_session_gen;
	if (kc && (s = QWLA_CacheFind(kc, key)) != NULL) { s->pending++; f->held = true; }
	SDL_UnlockMutex(qwla_mutex);
	if (QWLA_Submit(Fire_Job, f)) return;
	SDL_LockMutex(qwla_mutex);
	Fire_Landed(f, false);
	SDL_UnlockMutex(qwla_mutex);
	free(f);
}

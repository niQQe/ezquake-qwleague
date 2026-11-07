/*
QWLeague API client (qwl_api.h): its core. The rest is by area, beside it
(qwl_api_internal.h lists them).

Sessions are the website's: the qwl_session cookie plus its qwl_csrf twin
(echoed as X-CSRF-Token on writes, main.py's csrf_guard). We hold the two
values ourselves — there is no browser jar here — and they come from one of:

  - the launcher, via the environment:
      QWL_API      base URL, e.g. https://qwleague.com
      QWL_SESSION  qwl_session value
      QWL_CSRF     qwl_csrf value
  - the saved file  <basedir>/qwleague_session.json  from an earlier run
  - a sign-in made here (qwl_api_auth.c)

Here: the session file, HTTP (one shared libcurl connection cache), the
worker threads every request runs on, the keyed snapshot cache most reads go
through, the snapshots everyone polls, and QWL_API_Init. Nothing in the API
client writes game state.
*/

#include "quakedef.h"
#include "version.h"
#include "net.h"
#include "qwl_api.h"
#include "qwl_api_internal.h"
#include "qwl_pool.h"

#include <jansson.h>
#include <SDL_mutex.h>
#include <SDL_thread.h>
#include <curl/curl.h>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#endif

#define QWL_API_DEFAULT  "https://qwleague.com"
#define QWL_SESSION_FILE "qwleague_session.json"

char qwla_base[256] = QWL_API_DEFAULT;
char qwla_host[256];
char qwla_session[256];
char qwla_csrf[256];

qwl_me_t   qwla_me;
qwl_auth_t qwla_auth;
qbool      qwla_fetching;
SDL_mutex *qwla_mutex;
int        qwla_snap_gen;
int        qwla_session_gen;

void QWLA_SessionChanged(void)
{
	qwla_session_gen++;
}

// ---------------------------------------------------------------------------
// session file

// text into path, whole or not at all: written beside it, then renamed over
// it (a crash mid-write leaves the old file, never half of the new).
static void WriteWhole(const char *path, const char *text)
{
	char tmp[MAX_OSPATH];
	size_t n = strlen(text);
	qbool ok;
	FILE *f;
	if (snprintf(tmp, sizeof(tmp), "%s.tmp", path) >= (int)sizeof(tmp) || !(f = fopen(tmp, "wb"))) return;
	ok = fwrite(text, 1, n, f) == n;
	ok = fclose(f) == 0 && ok;
#ifdef _WIN32
	ok = ok && MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING) != 0;
#else
	ok = ok && rename(tmp, path) == 0;
#endif
	if (!ok) remove(tmp);
}

static void SessionPath(char *out, size_t n)
{
	snprintf(out, n, "%s/%s", com_basedir, QWL_SESSION_FILE);
}

void QWLA_SaveSession(void)
{
	char path[MAX_OSPATH];
	json_t *o;
	char *text;

	SessionPath(path, sizeof(path));
	SDL_LockMutex(qwla_mutex);
	o = json_pack("{ss ss ss}", "base", qwla_base, "session", qwla_session, "csrf", qwla_csrf);
	SDL_UnlockMutex(qwla_mutex);
	text = json_dumps(o, JSON_INDENT(2));
	json_decref(o);
	if (text) {
		WriteWhole(path, text);
		memset(text, 0, strlen(text));   // (the session: not left in freed memory)
	}
	free(text);
}

void QWLA_DeleteSession(void)
{
	char path[MAX_OSPATH];
	SessionPath(path, sizeof(path));
	remove(path);
}

// Fills base/session/csrf from the file. False when there is none.
static qbool LoadSession(char *base, size_t bn, char *sess, size_t sn, char *cs, size_t cn)
{
	char path[MAX_OSPATH];
	json_t *o, *v;
	json_error_t err;

	SessionPath(path, sizeof(path));
	o = json_load_file(path, 0, &err);
	if (!o) {
		return false;
	}
	base[0] = sess[0] = cs[0] = '\0';
	if (json_is_string(v = json_object_get(o, "base")))    strlcpy(base, json_string_value(v), bn);
	if (json_is_string(v = json_object_get(o, "session"))) strlcpy(sess, json_string_value(v), sn);
	if (json_is_string(v = json_object_get(o, "csrf")))    strlcpy(cs, json_string_value(v), cn);
	json_decref(o);
	return sess[0] != '\0';
}

// ---------------------------------------------------------------------------
// preferences file: <basedir>/qwleague_prefs.json, the client's own choices
// kept across runs (string values by key; the main thread's only). Read once
// at start (QWL_API_Init), not from a frame.

#define QWL_PREFS_FILE "qwleague_prefs.json"
static json_t *prefs;

static void PrefsPath(char *out, size_t n)
{
	snprintf(out, n, "%s/%s", com_basedir, QWL_PREFS_FILE);
}

static void PrefsLoad(void)
{
	char path[MAX_OSPATH];
	json_error_t err;
	PrefsPath(path, sizeof(path));
	if (!(prefs = json_load_file(path, 0, &err)) || !json_is_object(prefs)) {
		json_decref(prefs);
		prefs = json_object();
	}
}

const char *QWL_API_PrefGet(const char *key)
{
	json_t *v = prefs ? json_object_get(prefs, key) : NULL;
	return json_is_string(v) ? json_string_value(v) : "";
}

void QWL_API_PrefSet(const char *key, const char *value)
{
	char path[MAX_OSPATH], *text;
	if (!prefs || !strcmp(QWL_API_PrefGet(key), value)) return;
	json_object_set_new(prefs, key, json_string(value));
	PrefsPath(path, sizeof(path));
	text = json_dumps(prefs, JSON_INDENT(2));
	if (text) WriteWhole(path, text);
	free(text);
}

// ---------------------------------------------------------------------------
// http

static size_t WriteCb(void *chunk, size_t size, size_t nmemb, void *user_data)
{
	qwla_buf_t *b = (qwla_buf_t *)user_data;
	size_t n = size * nmemb;
	if (n > b->cap - b->len - 1) {
		return 0;
	}
	memcpy(b->buf + b->len, chunk, n);
	b->len += n;
	b->buf[b->len] = '\0';
	return n;
}

// Picks qwl_session / qwl_csrf out of Set-Cookie headers.
static size_t HeaderCb(char *line, size_t size, size_t nitems, void *user_data)
{
	qwla_cookies_t *c = (qwla_cookies_t *)user_data;
	size_t n = size * nitems;
	char tmp[1024], *p, *eq, *end;

	if (n < 12 || strncasecmp(line, "Set-Cookie:", 11)) {
		return n;
	}
	memcpy(tmp, line, min(n, sizeof(tmp) - 1));
	tmp[min(n, sizeof(tmp) - 1)] = '\0';
	p = tmp + 11;
	while (*p == ' ') p++;
	if ((end = strpbrk(p, ";\r\n"))) *end = '\0';
	if (!(eq = strchr(p, '='))) {
		return n;
	}
	*eq = '\0';
	if (!strcmp(p, "qwl_session"))   strlcpy(c->session, eq + 1, sizeof(c->session));
	else if (!strcmp(p, "qwl_csrf")) strlcpy(c->csrf, eq + 1, sizeof(c->csrf));
	return n;
}

static void SnapshotCookies(char *sess, size_t sn, char *cs, size_t cn)
{
	SDL_LockMutex(qwla_mutex);
	strlcpy(sess, qwla_session, sn);
	strlcpy(cs, qwla_csrf, cn);
	SDL_UnlockMutex(qwla_mutex);
}

static long Perform(const char *method, const char *path, const char *json_body,
                    qbool with_session, qwla_buf_t *out, qwla_cookies_t *set,
                    char *err, size_t errn);

static int in_flight;   // requests running now (QWL_API_Idle), guarded by mutex
static qbool unreached;  // a request got no answer and none begun since has had one (QWL_API_Offline), guarded by mutex
static double answered_at = -1000;   // when a request last got an answer, guarded by mutex
static double retry_at = -1000;   // QWL_API_RetryNow's moment: what failed before it is due (QWLA_Due), guarded by mutex

// Every request shares one connection cache, DNS cache and TLS session cache
// (libcurl's share interface, locked per data kind): a request reuses an open
// keep-alive connection instead of a fresh TCP + TLS handshake — the stall a
// first page visit used to show, worst over WSL's localhost relay.
static CURLSH    *share;
static SDL_mutex *share_locks[CURL_LOCK_DATA_LAST];

static void ShareLock(CURL *h, curl_lock_data data, curl_lock_access access, void *u)
{
	(void)h; (void)access; (void)u;
	SDL_LockMutex(share_locks[data]);
}

static void ShareUnlock(CURL *h, curl_lock_data data, void *u)
{
	(void)h; (void)u;
	SDL_UnlockMutex(share_locks[data]);
}

static void ShareInit(void)
{
	int i;
	if (share) return;
	for (i = 0; i < CURL_LOCK_DATA_LAST; i++) share_locks[i] = SDL_CreateMutex();
	share = curl_share_init();
	curl_share_setopt(share, CURLSHOPT_LOCKFUNC, ShareLock);
	curl_share_setopt(share, CURLSHOPT_UNLOCKFUNC, ShareUnlock);
	curl_share_setopt(share, CURLSHOPT_SHARE, CURL_LOCK_DATA_CONNECT);
	curl_share_setopt(share, CURLSHOPT_SHARE, CURL_LOCK_DATA_DNS);
	curl_share_setopt(share, CURLSHOPT_SHARE, CURL_LOCK_DATA_SSL_SESSION);
}

long QWLA_Request(const char *method, const char *path, const char *json_body,
                    qbool with_session, qwla_buf_t *out, qwla_cookies_t *set,
                    char *err, size_t errn)
{
	long status;
	double started = Sys_DoubleTime();
	SDL_LockMutex(qwla_mutex);
	in_flight++;
	SDL_UnlockMutex(qwla_mutex);
	status = Perform(method, path, json_body, with_session, out, set, err, errn);
	SDL_LockMutex(qwla_mutex);
	in_flight--;
	if (status > 0) {
		unreached = false;
		answered_at = Sys_DoubleTime();
	}
	else if (answered_at < started) unreached = true;   // (one begun before the server came back, timing out late, says nothing of now)
	SDL_UnlockMutex(qwla_mutex);
	return status;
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

qbool QWL_API_Offline(void)
{
	qbool off;
	SDL_LockMutex(qwla_mutex);
	off = unreached;
	SDL_UnlockMutex(qwla_mutex);
	return off || mock_fetch == QWL_MOCK_OFFLINE;
}

void QWL_API_RetryNow(void)
{
	SDL_LockMutex(qwla_mutex);
	retry_at = Sys_DoubleTime();
	SDL_UnlockMutex(qwla_mutex);
}

#define QWLA_RETRY 10.0   // seconds before a failed snapshot is asked for again

qbool QWLA_Due(double at, qbool ready, float fresh)
{
	double age = Sys_DoubleTime() - at;
	if (ready) return age > (fresh > 0 ? fresh : 60);
	return age > QWLA_RETRY || at < retry_at;
}

void QWL_API_FailText(long status, const char *err, char *out, size_t n)
{
	if (status <= 0)                       strlcpy(out, err[0] ? err : "Couldn't reach the QWLeague server.", n);
	else if (status == 200)                strlcpy(out, "The server's answer couldn't be read. Try again in a moment.", n);
	else if (status == 401)                strlcpy(out, "Your session has expired. Sign in again.", n);
	else if (status == 403)                strlcpy(out, "You don't have access to this.", n);
	else if (status == 404)                strlcpy(out, "It isn't there. It may have been removed.", n);
	else if (status == 408 || status == 504) strlcpy(out, "The server took too long to answer.", n);
	else if (status == 429)                strlcpy(out, "Too many requests. Wait a moment and try again.", n);
	else if (status == 502 || status == 503) snprintf(out, n, "The QWLeague server is down right now (error %ld).", status);
	else if (status >= 500)                snprintf(out, n, "The server ran into a problem (error %ld).", status);
	else                                   snprintf(out, n, "The server turned the request down (error %ld).", status);
}

// ---------------------------------------------------------------------------
// workers: a few threads that run the requests queued for them (qwl_pool.c),
// instead of a thread per request.

#define NET_WORKERS 4

static qwl_pool_t net;

static void Net_Init(void)
{
	QWL_Pool_Start(&net, "QWLeague net", NET_WORKERS);
}

// Queue fn(arg) for a worker. False when the queue is full: the caller still
// owns arg and should treat the request as not started (it retries later).
qbool QWLA_Submit(SDL_ThreadFunction fn, void *arg)
{
	return QWL_Pool_Submit(&net, fn, arg);
}

qbool QWL_API_Idle(void)
{
	qbool idle = QWL_Pool_Idle(&net);
	SDL_LockMutex(qwla_mutex);
	idle = idle && in_flight == 0;
	SDL_UnlockMutex(qwla_mutex);
	return idle;
}

// One blocking request (QWLA_Request's, which keeps the count): the HTTP
// status, or -1 with err filled.
static long Perform(const char *method, const char *path, const char *json_body,
                    qbool with_session, qwla_buf_t *out, qwla_cookies_t *set,
                    char *err, size_t errn)
{
	char url[512], ua[128], cookie[640], token[320], sess[256], cs[256];
	struct curl_slist *headers = NULL;
	CURL *curl;
	CURLcode res;
	long status = 0;

	err[0] = '\0';
	out->len = 0;
	out->buf[0] = '\0';
	if (set) {
		memset(set, 0, sizeof(*set));
	}
	curl = curl_easy_init();
	if (!curl) {
		strlcpy(err, "could not init curl", errn);
		return -1;
	}
	snprintf(url, sizeof(url), "%s%s", qwla_base, path);
	snprintf(ua, sizeof(ua), "User-Agent: QWLeague-Client/%s", VERSION_NUMBER);
	headers = curl_slist_append(headers, ua);
	headers = curl_slist_append(headers, "Accept: application/json");
	if (with_session) {
		SnapshotCookies(sess, sizeof(sess), cs, sizeof(cs));
		snprintf(cookie, sizeof(cookie), "Cookie: qwl_session=%s; qwl_csrf=%s", sess, cs);
		snprintf(token, sizeof(token), "X-CSRF-Token: %s", cs);
		headers = curl_slist_append(headers, cookie);
		headers = curl_slist_append(headers, token);
	}
	if (json_body) {
		headers = curl_slist_append(headers, "Content-Type: application/json");
		curl_easy_setopt(curl, CURLOPT_POSTFIELDS, json_body);
	}
	curl_easy_setopt(curl, CURLOPT_URL, url);
	curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, method);
	curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
	curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteCb);
	curl_easy_setopt(curl, CURLOPT_WRITEDATA, out);
	if (set) {
		curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, HeaderCb);
		curl_easy_setopt(curl, CURLOPT_HEADERDATA, set);
	}
	curl_easy_setopt(curl, CURLOPT_TIMEOUT, 20L);
	curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 6L);
	curl_easy_setopt(curl, CURLOPT_SHARE, share);
	curl_easy_setopt(curl, CURLOPT_TCP_KEEPALIVE, 1L);
	curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 0L); // never carry the cookie elsewhere

	res = curl_easy_perform(curl);
	if (res == CURLE_OK) {
		curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
	}
	else if (res == CURLE_WRITE_ERROR) {   // an answer bigger than `out` holds: answered, cut short (it won't parse)
		curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
		strlcpy(err, "The server's answer was too big to read.", errn);
		if (status <= 0) status = -1;
	}
	else if (res == CURLE_OPERATION_TIMEDOUT) {
		strlcpy(err, "The server took too long to answer.", errn);
		status = -1;
	}
	else if (res == CURLE_COULDNT_CONNECT || res == CURLE_COULDNT_RESOLVE_HOST) {
		strlcpy(err, "Couldn't reach the QWLeague server. Check your connection.", errn);
		status = -1;
	}
	else if (res == CURLE_GOT_NOTHING || res == CURLE_RECV_ERROR || res == CURLE_SEND_ERROR || res == CURLE_PARTIAL_FILE) {
		strlcpy(err, "The connection to the server dropped.", errn);
		status = -1;
	}
	else if (res == CURLE_SSL_CONNECT_ERROR || res == CURLE_PEER_FAILED_VERIFICATION) {
		strlcpy(err, "Couldn't make a secure connection to the server.", errn);
		status = -1;
	}
	else {
		strlcpy(err, "Couldn't talk to the server.", errn);
		status = -1;
	}
	curl_slist_free_all(headers);
	curl_easy_cleanup(curl);
	return status;
}

// va() for worker threads: the engine's va() hands out shared rotating
// buffers the main thread is using at the same moment.
const char *QWLA_Va(char *buf, size_t n, const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(buf, n, fmt, ap);
	va_end(ap);
	return buf;
}

// A player's name as a URL path segment (spaces, '#', '?', '/' and the rest
// percent-encoded).
const char *QWLA_UrlName(char *buf, size_t n, const char *name)
{
	static const char *hex = "0123456789ABCDEF";
	size_t o = 0;
	for (; *name && o + 4 < n; name++) {
		unsigned char c = (unsigned char)*name;
		if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') buf[o++] = c;
		else { buf[o++] = '%'; buf[o++] = hex[c >> 4]; buf[o++] = hex[c & 15]; }
	}
	buf[o] = '\0';
	return buf;
}

// FastAPI's {"detail": "..."} when there is one (a 5xx's is the server's
// insides, not for the player), else QWL_API_FailText's.
void QWLA_Error(long status, const char *body, char *err, size_t errn)
{
	json_error_t jerr;
	json_t *root = status < 500 ? json_loads(body, 0, &jerr) : NULL, *d;
	if (root && json_is_string(d = json_object_get(root, "detail"))) {
		strlcpy(err, json_string_value(d), errn);
	}
	else {
		QWL_API_FailText(status, "", err, errn);
	}
	if (root) json_decref(root);
}

// ---------------------------------------------------------------------------
// snapshots / console

qbool QWL_API_HasSession(void)
{
	qbool has;
	SDL_LockMutex(qwla_mutex);
	has = qwla_session[0] != '\0';
	SDL_UnlockMutex(qwla_mutex);
	return has;
}

qbool QWL_API_SignedIn(void)
{
	return QWL_API_Me().state == QWL_ME_READY;
}

const char *QWL_API_Base(void) { return qwla_base; }
const char *QWL_API_Host(void) { return qwla_host; }

qwl_auth_t QWL_API_Auth(void)
{
	qwl_auth_t snap;
	SDL_LockMutex(qwla_mutex);
	snap = qwla_auth;
	SDL_UnlockMutex(qwla_mutex);
	return snap;
}

// JSON helpers every area's parser uses: a string into a fixed buffer ("" when
// it's missing or not a string), an integer (0), a number (`none`).
void QWLA_CopyStr(json_t *obj, const char *key, char *dst, size_t n)
{
	json_t *v = json_object_get(obj, key);
	if (json_is_string(v)) strlcpy(dst, json_string_value(v), n);
	else dst[0] = '\0';
}

int QWLA_JInt(json_t *o, const char *k)
{
	return (int)json_integer_value(json_object_get(o, k));
}

// A side (a team, a winner): 1 or 2; anything else — none, a draw, a value
// out of range — is 0. What indexes the sides' arrays reads it through here.
int QWLA_JSide(json_t *o, const char *k)
{
	int t = QWLA_JInt(o, k);
	return t == 1 || t == 2 ? t : 0;
}

float QWLA_JNum(json_t *o, const char *k, float none)
{
	json_t *v = json_object_get(o, k);
	return json_is_number(v) ? (float)json_number_value(v) : none;
}

#define KCACHE_RESP (QWLA_RESP_MAX * 8)   // a snapshot's answer at most (the clan directory's, a profile's 50 matches)

static int KCache_Job(void *p)
{
	qwla_slot_t *s = (qwla_slot_t *)p;
	qwla_cache_t *kc = s->kc;
	char path[256], key[96], err[160];
	char *buf = (char *)Q_malloc(KCACHE_RESP);
	qwla_buf_t out = { buf, 0, KCACHE_RESP };
	void *got = Q_calloc(1, kc->size);
	qwla_khead_t *gh = (qwla_khead_t *)got;
	json_error_t jerr;
	json_t *root;
	long status;
	int edits, sess;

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
	Q_free(got);
	Q_free(buf);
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
	s->at = -1000;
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
	if (kc->mine && s->sess != qwla_session_gen) KCache_Reset(s, key);   // another account's: not this one's to show
	s->used = Sys_DoubleTime();
	strlcpy(s->path, path, sizeof(s->path));   // with its key, always: a job still queued for a slot handed to this key fetches this
	if (!s->busy && !s->pending && key[0] && QWLA_Due(s->at, ((qwla_khead_t *)s->data)->state == QWL_LADDER_READY, kc->fresh)) {
		if (QWLA_Submit(KCache_Job, s)) s->busy = true;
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

// For qwl_clip.c: one GET (with the session) into buf, and a file download.
long QWL_API_Get(const char *path, char *buf, size_t cap, char *err, size_t errn)
{
	qwla_buf_t out = { buf, 0, cap };
	return QWLA_Request("GET", path, NULL, true, &out, NULL, err, errn);
}

long QWL_API_Post(const char *path, char *buf, size_t cap, char *err, size_t errn)
{
	qwla_buf_t out = { buf, 0, cap };
	return QWLA_Request("POST", path, "{}", true, &out, NULL, err, errn);
}

void QWL_API_Init(void)
{
	const char *env, *p;
	char fbase[256], fsess[256], fcsrf[256];

	if (!(qwla_mutex = SDL_CreateMutex())) Com_Printf("QWLeague: no API lock (%s): its snapshots can tear\n", SDL_GetError());
	ShareInit();
	Net_Init();
	PrefsLoad();

	if ((env = getenv("QWL_API")) && env[0]) {
		strlcpy(qwla_base, env, sizeof(qwla_base));
	}
	if ((env = getenv("QWL_SESSION")) && env[0]) {
		// the launcher signed us in
		strlcpy(qwla_session, env, sizeof(qwla_session));
		if ((env = getenv("QWL_CSRF")) && env[0]) strlcpy(qwla_csrf, env, sizeof(qwla_csrf));
	}
	else if (LoadSession(fbase, sizeof(fbase), fsess, sizeof(fsess), fcsrf, sizeof(fcsrf))) {
		// an earlier run; only if it is for the host we're pointed at
		if (!getenv("QWL_API") || !strcmp(fbase, qwla_base)) {
			if (fbase[0]) strlcpy(qwla_base, fbase, sizeof(qwla_base));
			strlcpy(qwla_session, fsess, sizeof(qwla_session));
			strlcpy(qwla_csrf, fcsrf, sizeof(qwla_csrf));
		}
	}
	while (strlen(qwla_base) > 1 && qwla_base[strlen(qwla_base) - 1] == '/') {
		qwla_base[strlen(qwla_base) - 1] = '\0';
	}
	p = strstr(qwla_base, "://");
	strlcpy(qwla_host, p ? p + 3 : qwla_base, sizeof(qwla_host));

	QWLA_AuthCommands();

	if (qwla_session[0]) {
		if (getenv("QWL_SESSION")) QWLA_SaveSession();
		QWL_API_Refresh();
	}
}

/*
QWLeague brain client — sign-in and who am I.

Sessions are the website's: the qwl_session cookie plus its qwl_csrf twin
(echoed as X-CSRF-Token on writes, main.py's csrf_guard). We hold the two
values ourselves — there is no browser jar here — and they come from one of:

  - the launcher, via the environment:
      QWL_API      base URL, e.g. https://qwleague.com
      QWL_SESSION  qwl_session value
      QWL_CSRF     qwl_csrf value
  - the saved file  <basedir>/qwleague_session.json  from an earlier run
  - a sign-in made here: POST /api/login with email + password, or the
    Google / Discord loopback hand-off (backend services/launcher_auth.py):
    listen on 127.0.0.1:<port>, open the browser at
    /api/auth/<provider>/login?launcher=<port>, receive /callback?code=…,
    POST /api/auth/launcher/exchange.

Every request runs on a worker thread (SDL), same shape as version.c's update
check; the start screen polls the snapshots. Nothing here writes game state.
*/

#include "quakedef.h"
#include "version.h"
#include "net.h"
#include "qwl_api.h"

#include <jansson.h>
#include <SDL_mutex.h>
#include <SDL_thread.h>
#include <curl/curl.h>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#endif

#define QWL_API_DEFAULT  "https://qwleague.com"
#define QWL_RESP_MAX     65536
#define QWL_SESSION_FILE "qwleague_session.json"
#define QWL_OAUTH_WAIT   300.0  // seconds the browser gets

static char api_base[256] = QWL_API_DEFAULT;
static char api_host[256];
static char session[256];
static char csrf[256];

static qwl_me_t   me;            // guarded by mutex
static qwl_auth_t auth;          // guarded by mutex
static qbool      fetching;      // /api/me in flight, guarded by mutex
static SDL_mutex *mutex;
static volatile int oauth_cancel;

typedef struct { char *buf; size_t len, cap; } qwl_buf_t;
static void OpenURL(const char *url);
typedef struct { char session[256]; char csrf[256]; } qwl_cookies_t;

// ---------------------------------------------------------------------------
// session file

static void SessionPath(char *out, size_t n)
{
	snprintf(out, n, "%s/%s", com_basedir, QWL_SESSION_FILE);
}

static void SaveSession(void)
{
	char path[MAX_OSPATH];
	json_t *o;
	char *text;
	FILE *f;

	SessionPath(path, sizeof(path));
	SDL_LockMutex(mutex);
	o = json_pack("{ss ss ss}", "base", api_base, "session", session, "csrf", csrf);
	SDL_UnlockMutex(mutex);
	text = json_dumps(o, JSON_INDENT(2));
	json_decref(o);
	if (text && (f = fopen(path, "wb"))) {
		fwrite(text, 1, strlen(text), f);
		fclose(f);
	}
	free(text);
}

static void DeleteSessionFile(void)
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
// http

static size_t WriteCb(void *chunk, size_t size, size_t nmemb, void *user_data)
{
	qwl_buf_t *b = (qwl_buf_t *)user_data;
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
	qwl_cookies_t *c = (qwl_cookies_t *)user_data;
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
	SDL_LockMutex(mutex);
	strlcpy(sess, session, sn);
	strlcpy(cs, csrf, cn);
	SDL_UnlockMutex(mutex);
}

static long Request_(const char *method, const char *path, const char *json_body,
                     qbool with_session, qwl_buf_t *out, qwl_cookies_t *set,
                     char *err, size_t errn);

/*
One blocking request from a worker thread. Returns the HTTP status, or -1 with
`err` filled. `out` gets the body; `set` (optional) the cookies the server set.
*/
static int in_flight;   // requests running now (QWL_API_Idle), guarded by mutex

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

static long Request(const char *method, const char *path, const char *json_body,
                    qbool with_session, qwl_buf_t *out, qwl_cookies_t *set,
                    char *err, size_t errn)
{
	long status;
	SDL_LockMutex(mutex);
	in_flight++;
	SDL_UnlockMutex(mutex);
	status = Request_(method, path, json_body, with_session, out, set, err, errn);
	SDL_LockMutex(mutex);
	in_flight--;
	SDL_UnlockMutex(mutex);
	return status;
}

// ---------------------------------------------------------------------------
// workers: a few threads that run the requests queued for them, instead of a
// thread per request. Only sign-in (which waits on the browser) has its own.

#define NET_WORKERS 4
#define NET_QUEUE   64

typedef struct { SDL_ThreadFunction fn; void *arg; } net_job_t;

static net_job_t  net_q[NET_QUEUE];
static int        net_head, net_n;
static int        net_pending;      // queued + running, for QWL_API_Idle
static SDL_mutex *net_lock;
static SDL_cond  *net_wake;

static int Net_Worker(void *unused)
{
	net_job_t job;
	(void)unused;
	for (;;) {
		SDL_LockMutex(net_lock);
		while (!net_n) SDL_CondWait(net_wake, net_lock);
		job = net_q[net_head];
		net_head = (net_head + 1) % NET_QUEUE;
		net_n--;
		SDL_UnlockMutex(net_lock);
		job.fn(job.arg);
		SDL_LockMutex(net_lock);
		net_pending--;
		SDL_UnlockMutex(net_lock);
	}
	return 0;
}

static void Net_Init(void)
{
	int i;
	net_lock = SDL_CreateMutex();
	net_wake = SDL_CreateCond();
	for (i = 0; i < NET_WORKERS; i++) {
		SDL_Thread *t = SDL_CreateThread(Net_Worker, "QWLeague net", NULL);
		if (t) SDL_DetachThread(t);
	}
}

// Queue fn(arg) for a worker. False when the queue is full: the caller still
// owns arg and should treat the request as not started (it retries later).
static qbool Net_Submit(SDL_ThreadFunction fn, void *arg)
{
	SDL_LockMutex(net_lock);
	if (net_n == NET_QUEUE) {
		SDL_UnlockMutex(net_lock);
		return false;
	}
	net_q[(net_head + net_n) % NET_QUEUE].fn = fn;
	net_q[(net_head + net_n) % NET_QUEUE].arg = arg;
	net_n++;
	net_pending++;
	SDL_CondSignal(net_wake);
	SDL_UnlockMutex(net_lock);
	return true;
}

qbool QWL_API_Idle(void)
{
	qbool idle;
	SDL_LockMutex(net_lock);
	idle = net_pending == 0;
	SDL_UnlockMutex(net_lock);
	SDL_LockMutex(mutex);
	idle = idle && in_flight == 0;
	SDL_UnlockMutex(mutex);
	return idle;
}

static long Request_(const char *method, const char *path, const char *json_body,
                     qbool with_session, qwl_buf_t *out, qwl_cookies_t *set,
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
	snprintf(url, sizeof(url), "%s%s", api_base, path);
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
	else if (res == CURLE_OPERATION_TIMEDOUT) {
		strlcpy(err, "the server took too long to answer", errn);
		status = -1;
	}
	else if (res == CURLE_COULDNT_CONNECT || res == CURLE_COULDNT_RESOLVE_HOST) {
		strlcpy(err, "could not reach the server - are you online?", errn);
		status = -1;
	}
	else {
		strlcpy(err, curl_easy_strerror(res), errn);
		status = -1;
	}
	curl_slist_free_all(headers);
	curl_easy_cleanup(curl);
	return status;
}

// va() for worker threads: the engine's va() hands out shared rotating
// buffers the main thread is using at the same moment.
static const char *TVa(char *buf, size_t n, const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(buf, n, fmt, ap);
	va_end(ap);
	return buf;
}

// A player's name as a URL path segment (spaces, '#', '?', '/' and the rest
// percent-encoded).
static const char *UrlName(char *buf, size_t n, const char *name)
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

// FastAPI's {"detail": "..."} when there is one, else the status line.
static void ApiError(long status, const char *body, char *err, size_t errn)
{
	json_error_t jerr;
	json_t *root = json_loads(body, 0, &jerr), *d;
	if (root && json_is_string(d = json_object_get(root, "detail"))) {
		strlcpy(err, json_string_value(d), errn);
	}
	else {
		snprintf(err, errn, "request failed (HTTP %ld)", status);
	}
	if (root) json_decref(root);
}

// ---------------------------------------------------------------------------
// who am I

static void CopyStr(json_t *obj, const char *key, char *dst, size_t n)
{
	json_t *v = json_object_get(obj, key);
	if (json_is_string(v)) strlcpy(dst, json_string_value(v), n);
	else dst[0] = '\0';
}

// The UserSession payload (/api/me, /api/login, the exchange) -> qwl_me_t.
static qbool ParseMe(const char *body, qwl_me_t *out)
{
	json_error_t jerr;
	json_t *root = json_loads(body, 0, &jerr);
	if (!root || !json_is_string(json_object_get(root, "username"))) {
		if (root) json_decref(root);
		return false;
	}
	memset(out, 0, sizeof(*out));
	CopyStr(root, "username", out->username, sizeof(out->username));
	CopyStr(root, "country", out->country, sizeof(out->country));
	CopyStr(root, "avatar_id", out->avatar_id, sizeof(out->avatar_id));
	CopyStr(root, "cover_id", out->cover_id, sizeof(out->cover_id));
	CopyStr(root, "frame_id", out->frame_id, sizeof(out->frame_id));
	CopyStr(root, "title_id", out->title_id, sizeof(out->title_id));
	out->elo = (int)json_integer_value(json_object_get(root, "elo"));
	out->career_wins = (int)json_integer_value(json_object_get(root, "career_wins"));
	out->is_admin = json_is_true(json_object_get(root, "is_admin"));
	out->state = QWL_ME_READY;
	json_decref(root);
	return true;
}

static void SetAuth(qwl_auth_state_t state, const char *provider, const char *error)
{
	SDL_LockMutex(mutex);
	auth.state = state;
	strlcpy(auth.provider, provider ? provider : "", sizeof(auth.provider));
	strlcpy(auth.error, error ? error : "", sizeof(auth.error));
	SDL_UnlockMutex(mutex);
}

static void ClearSession(void)
{
	SDL_LockMutex(mutex);
	session[0] = csrf[0] = '\0';
	memset(&me, 0, sizeof(me));
	SDL_UnlockMutex(mutex);
	DeleteSessionFile();
}

// A sign-in response: adopt its cookies and payload, persist.
static qbool AdoptSignIn(long status, const char *body, const qwl_cookies_t *set, char *err, size_t errn)
{
	qwl_me_t parsed;
	if (status != 200) {
		ApiError(status, body, err, errn);
		return false;
	}
	if (!set->session[0] || !set->csrf[0]) {
		strlcpy(err, "the server did not return a session", errn);
		return false;
	}
	if (!ParseMe(body, &parsed)) {
		strlcpy(err, "bad response from the server", errn);
		return false;
	}
	SDL_LockMutex(mutex);
	strlcpy(session, set->session, sizeof(session));
	strlcpy(csrf, set->csrf, sizeof(csrf));
	me = parsed;
	SDL_UnlockMutex(mutex);
	SaveSession();
	Com_Printf("QWLeague: signed in as %s\n", parsed.username);
	return true;
}

static int Me_Job(void *args)
{
	static char buf[QWL_RESP_MAX]; // one fetch at a time (see fetching)
	qwl_buf_t out = { buf, 0, sizeof(buf) };
	char err[160];
	qwl_me_t result;
	long status;

	memset(&result, 0, sizeof(result));
	status = Request("GET", "/api/me", NULL, true, &out, NULL, err, sizeof(err));
	if (status == 200 && ParseMe(buf, &result)) {
		// ok
	}
	else if (status == 401) {
		result.state = QWL_ME_NONE;
		strlcpy(result.error, "session expired - please sign in again", sizeof(result.error));
	}
	else {
		result.state = QWL_ME_FAILED;
		if (status > 0) ApiError(status, buf, result.error, sizeof(result.error));
		else strlcpy(result.error, err, sizeof(result.error));
	}

	SDL_LockMutex(mutex);
	me = result;
	fetching = false;
	if (result.state == QWL_ME_NONE) {
		session[0] = csrf[0] = '\0';
	}
	SDL_UnlockMutex(mutex);
	if (result.state == QWL_ME_NONE) {
		DeleteSessionFile();
	}
	return 0;
}

void QWL_API_Refresh(void)
{
	if (!QWL_API_HasSession()) {
		return;
	}
	SDL_LockMutex(mutex);
	if (!fetching) {
		if (Net_Submit(Me_Job, NULL)) {
			fetching = true;
			me.state = QWL_ME_LOADING;
		}
		else {
			me.state = QWL_ME_FAILED;
			strlcpy(me.error, SDL_GetError(), sizeof(me.error));
		}
	}
	SDL_UnlockMutex(mutex);
}

// ---------------------------------------------------------------------------
// ladder (public)

// one cached snapshot per mode, so flipping between modes is instant once seen
#define LADDER_SLOTS 8
static qwl_ladder_t ladders[LADDER_SLOTS];   // guarded by mutex
static double       ladder_at[LADDER_SLOTS]; // when each was fetched
static qbool        ladder_busy[LADDER_SLOTS];

typedef struct { char mode[16], region[8]; } qwl_ladder_key_t;

static int Ladder_Job(void *p)
{
	qwl_ladder_key_t want = *(qwl_ladder_key_t *)p;
	char path[256];
	static char buf[QWL_RESP_MAX * 4];   // one fetch at a time (see QWL_API_Ladder)
	qwl_buf_t out = { buf, 0, sizeof(buf) };
	char err[160];
	json_error_t jerr;
	json_t *root = NULL, *items;
	static qwl_ladder_t got;
	long status;
	size_t i;
	int slot;

	free(p);
	memset(&got, 0, sizeof(got));
	strlcpy(got.mode, want.mode, sizeof(got.mode));
	strlcpy(got.region, want.region, sizeof(got.region));
	status = Request("GET", TVa(path, sizeof(path), "/api/leaderboard?mode=%s&region=%s&limit=%d", want.mode, want.region, QWL_LADDER_MAX), NULL, false, &out, NULL, err, sizeof(err));
	if (status == 200) root = json_loads(buf, 0, &jerr);
	items = root ? json_object_get(root, "items") : NULL;
	if (!json_is_array(items)) {
		got.state = QWL_LADDER_FAILED;
		strlcpy(got.error, status > 0 ? TVa(path, sizeof(path), "HTTP %ld", status) : err, sizeof(got.error));
	}
	else {
		got.state = QWL_LADDER_READY;
		got.total = (int)json_integer_value(json_object_get(root, "total"));
		for (i = 0; i < json_array_size(items) && got.count < QWL_LADDER_MAX; i++) {
			json_t *e = json_array_get(items, i), *form = json_object_get(e, "form"), *d = json_object_get(e, "form_delta");
			qwl_lrow_t *r = &got.rows[got.count++];
			size_t k;
			CopyStr(e, "username", r->name, sizeof(r->name));
			CopyStr(e, "country", r->country, sizeof(r->country));
			CopyStr(e, "avatar_id", r->avatar, sizeof(r->avatar));
			CopyStr(e, "cover_id", r->cover, sizeof(r->cover));
			CopyStr(e, "frame_id", r->frame, sizeof(r->frame));
			r->elo = (int)json_integer_value(json_object_get(e, "elo"));
			r->wins = (int)json_integer_value(json_object_get(e, "wins"));
			r->losses = (int)json_integer_value(json_object_get(e, "losses"));
			r->matches = (int)json_integer_value(json_object_get(e, "matches"));
			for (k = 0; json_is_array(form) && k < json_array_size(form) && k < 5; k++) {
				const char *f = json_string_value(json_array_get(form, k));
				r->form[k] = f ? f[0] : '-';
			}
			r->has_delta = json_is_integer(d);
			r->delta = r->has_delta ? (int)json_integer_value(d) : 0;
		}
	}
	if (root) json_decref(root);
	SDL_LockMutex(mutex);
	for (slot = 0; slot < LADDER_SLOTS; slot++) {
		if (!strcmp(ladders[slot].mode, want.mode) && !strcmp(ladders[slot].region, want.region)) {
			// a failed refresh keeps the rows we already had
			if (got.state == QWL_LADDER_READY || ladders[slot].state != QWL_LADDER_READY) ladders[slot] = got;
			ladder_at[slot] = Sys_DoubleTime();
			ladder_busy[slot] = false;
			break;
		}
	}
	SDL_UnlockMutex(mutex);
	return 0;
}

// A mode's ladder on a continent (eu, na, oce, sa; anything else: eu).
void QWL_API_Ladder(const char *mode, const char *region, qwl_ladder_t *out)
{
	static const char *const continents[] = { "eu", "na", "oce", "sa" };
	int slot, any_busy = 0, i;
	for (i = 0; i < 4 && strcmp(region, continents[i]); i++) {}
	region = continents[i < 4 ? i : 0];
	SDL_LockMutex(mutex);
	for (slot = 0; slot < LADDER_SLOTS; slot++) any_busy |= ladder_busy[slot];
	for (slot = 0; slot < LADDER_SLOTS && (strcmp(ladders[slot].mode, mode) || strcmp(ladders[slot].region, region)); slot++) {}
	if (slot == LADDER_SLOTS) {
		for (slot = 0; slot < LADDER_SLOTS && ladders[slot].mode[0]; slot++) {}
		if (slot == LADDER_SLOTS) slot = 0;   // more modes than slots: recycle
		memset(&ladders[slot], 0, sizeof(ladders[slot]));
		strlcpy(ladders[slot].mode, mode, sizeof(ladders[slot].mode));
		strlcpy(ladders[slot].region, region, sizeof(ladders[slot].region));
		ladders[slot].state = QWL_LADDER_LOADING;
		ladder_at[slot] = -1000;
		ladder_busy[slot] = false;
	}
	if (!any_busy && Sys_DoubleTime() - ladder_at[slot] > (ladders[slot].state == QWL_LADDER_READY ? 60 : 10)) {
		qwl_ladder_key_t *arg = (qwl_ladder_key_t *)malloc(sizeof(*arg));
		if (arg) {
			strlcpy(arg->mode, mode, sizeof(arg->mode));
			strlcpy(arg->region, region, sizeof(arg->region));
			if (Net_Submit(Ladder_Job, arg)) ladder_busy[slot] = true;
			else free(arg);
		}
	}
	*out = ladders[slot];
	SDL_UnlockMutex(mutex);
}

// ---------------------------------------------------------------------------
// profile (public)

const char *qwl_profile_mode_ids[QWL_PROFILE_MODES] = { "1on1", "aim", "2on2", "4on4", "4on4x", "2on2at", "4on4at" };

// A few players' profiles at once: the one up, the ones about to be (a
// hovered name is fetched ahead, so opening it is instant).
#define PROFILE_SLOTS 6
static int           snap_gen;                  // snapshot versions, guarded by mutex
static qwl_profile_t profiles[PROFILE_SLOTS];   // guarded by mutex
static double        profile_at[PROFILE_SLOTS], profile_used[PROFILE_SLOTS];
static qbool         profile_busy[PROFILE_SLOTS];

static int JInt(json_t *o, const char *k) { return (int)json_integer_value(json_object_get(o, k)); }

static void ParseMatch(json_t *m, const char *who, qwl_pmatch_t *out)
{
	json_t *players = json_object_get(m, "players"), *series = json_object_get(m, "series"), *p;
	int my_team = 0, us = 0, them = 0;
	size_t i;

	memset(out, 0, sizeof(*out));
	out->id = JInt(m, "id");
	out->when = (double)json_integer_value(json_object_get(m, "received_at"));
	CopyStr(m, "mode", out->mode, sizeof(out->mode));
	CopyStr(m, "map", out->map, sizeof(out->map));
	out->qwlr = json_is_number(json_object_get(m, "qwlr")) ? (float)json_number_value(json_object_get(m, "qwlr")) : -1;
	json_array_foreach(players, i, p) {
		const char *u = json_string_value(json_object_get(p, "username"));
		json_t *e = json_object_get(p, "elo_before");
		if (!json_is_integer(e)) e = json_object_get(p, "elo_after");
		if (json_is_integer(e)) { out->skill_sum += (int)json_integer_value(e); out->skill_n++; }
		if (u && !strcasecmp(u, who)) {
			out->ranked = !json_is_false(json_object_get(p, "ranked"));
			my_team = JInt(p, "team");
			out->frags = JInt(p, "frags");
			out->deaths = JInt(p, "deaths");
			out->elo_before = JInt(p, "elo_before");
			out->elo_after = JInt(p, "elo_after");
		}
	}
	json_array_foreach(players, i, p) {
		const char *n = json_string_value(json_object_get(p, "username"));
		if (!n) n = json_string_value(json_object_get(p, "name"));
		if (JInt(p, "team") == my_team) us += JInt(p, "frags");
		else {
			them += JInt(p, "frags");
			if (n) {
				if (out->opponents[0]) strlcat(out->opponents, ", ", sizeof(out->opponents));
				strlcat(out->opponents, n, sizeof(out->opponents));
			}
		}
	}
	if (json_is_object(series)) {
		json_t *score = json_object_get(series, "score"), *maps = json_object_get(series, "maps"), *mp;
		int a = (int)json_integer_value(json_array_get(score, 0)), b = (int)json_integer_value(json_array_get(score, 1));
		out->score_us = my_team == 2 ? b : a;
		out->score_them = my_team == 2 ? a : b;
		out->won = JInt(series, "winner_team") == my_team;
		json_array_foreach(maps, i, mp) {
			if (out->map_count < 3) CopyStr(mp, "map", out->maps[out->map_count++], sizeof(out->maps[0]));
		}
	}
	else {
		out->score_us = us;
		out->score_them = them;
		out->won = us > them;
		strlcpy(out->maps[0], out->map, sizeof(out->maps[0]));
		out->map_count = 1;
	}
}

static int Profile_Job(void *p)
{
	char who[40], err[160], path[256], en[128];
	char *buf = (char *)Q_malloc(QWL_RESP_MAX * 8);     // one per fetch: hovering prefetches run side by side
	qwl_buf_t out = { buf, 0, QWL_RESP_MAX * 8 };
	qwl_profile_t *gp = (qwl_profile_t *)Q_calloc(1, sizeof(qwl_profile_t));
#define got (*gp)
	json_error_t jerr;
	json_t *root;
	long status;
	int i;

	strlcpy(who, (const char *)p, sizeof(who));
	free(p);
	memset(&got, 0, sizeof(got));
	strlcpy(got.username, who, sizeof(got.username));

	UrlName(en, sizeof(en), who);
	status = Request("GET", TVa(path, sizeof(path), "/api/user/%s/stats?region=eu", en), NULL, false, &out, NULL, err, sizeof(err));
	root = status == 200 ? json_loads(buf, 0, &jerr) : NULL;
	if (!root) {
		got.state = QWL_LADDER_FAILED;
		strlcpy(got.error, status > 0 ? TVa(path, sizeof(path), "HTTP %ld", status) : err, sizeof(got.error));
	}
	else {
		json_t *modes = json_object_get(root, "modes"), *clans = json_object_get(root, "clans");
		got.state = QWL_LADDER_READY;
		CopyStr(root, "username", got.username, sizeof(got.username));
		CopyStr(root, "country", got.country, sizeof(got.country));
		CopyStr(root, "avatar_id", got.avatar, sizeof(got.avatar));
		CopyStr(root, "cover_id", got.cover, sizeof(got.cover));
		CopyStr(root, "frame_id", got.frame, sizeof(got.frame));
		got.created_at = (double)json_integer_value(json_object_get(root, "created_at"));
		got.online = json_is_true(json_object_get(root, "online"));
		if (json_array_size(clans)) CopyStr(json_array_get(clans, 0), "name", got.clan, sizeof(got.clan));
		{
			json_t *clan;
			size_t c;
			json_array_foreach(clans, c, clan) {
				const char *md = json_string_value(json_object_get(clan, "mode"));
				int k = md && !strcmp(md, "4on4") ? 0 : md && !strcmp(md, "2on2") ? 1 : -1;
				if (k < 0) continue;
				CopyStr(clan, "name", got.clans[k].name, sizeof(got.clans[k].name));
				CopyStr(clan, "team", got.clans[k].team, sizeof(got.clans[k].team));
				CopyStr(clan, "slug", got.clans[k].slug, sizeof(got.clans[k].slug));
			}
		}
		CopyStr(root, "twitch", got.twitch, sizeof(got.twitch));
		CopyStr(root, "qw_wiki", got.qw_wiki, sizeof(got.qw_wiki));
		got.is_admin = json_is_true(json_object_get(root, "is_admin"));
		for (i = 0; i < QWL_PROFILE_MODES; i++) {
			json_t *m = json_object_get(modes, qwl_profile_mode_ids[i]), *q = json_object_get(m, "qwlr");
			qwl_pmode_t *pm = &got.modes[i];
			pm->elo = JInt(m, "elo");
			pm->wins = JInt(m, "wins");
			pm->losses = JInt(m, "losses");
			pm->peak = JInt(m, "peak_elo");
			pm->rank = JInt(m, "rank");
			pm->country_rank = JInt(m, "country_rank");
			pm->played = json_is_true(json_object_get(m, "played"));
			pm->qwlr = json_is_number(q) ? (float)json_number_value(q) : -1;
		}
		json_decref(root);

		out.len = 0;
		status = Request("GET", TVa(path, sizeof(path), "/api/user/%s/matches?limit=%d", en, QWL_PROFILE_MATCHES), NULL, false, &out, NULL, err, sizeof(err));
		root = status == 200 ? json_loads(buf, 0, &jerr) : NULL;
		if (root) {
			json_t *items = json_object_get(root, "items"), *m;
			size_t k;
			got.match_total = JInt(root, "total");
			json_array_foreach(items, k, m) {
				if (got.match_count < QWL_PROFILE_MATCHES) ParseMatch(m, who, &got.matches[got.match_count++]);
			}
			json_decref(root);
		}

		out.len = 0;
		status = Request("GET", TVa(path, sizeof(path), "/api/user/%s/achievements", en), NULL, false, &out, NULL, err, sizeof(err));
		root = status == 200 ? json_loads(buf, 0, &jerr) : NULL;
		if (root) {
			json_t *items = json_object_get(root, "items"), *a;
			size_t k;
			got.ach_total = (int)json_array_size(items);
			json_array_foreach(items, k, a) {
				if (!json_is_true(json_object_get(a, "earned"))) continue;
				if (got.ach_earned < 4) {
					CopyStr(a, "name", got.ach_names[got.ach_earned], sizeof(got.ach_names[0]));
					CopyStr(a, "rarity", got.ach_rarity[got.ach_earned], sizeof(got.ach_rarity[0]));
				}
				got.ach_earned++;
			}
			json_decref(root);
		}
	}

	SDL_LockMutex(mutex);
	for (i = 0; i < PROFILE_SLOTS; i++) {
		if (strcasecmp(profiles[i].username, who)) continue;
		if (got.state == QWL_LADDER_READY || profiles[i].state != QWL_LADDER_READY) {
			profiles[i] = got;
			strlcpy(profiles[i].username, who, sizeof(profiles[i].username));   // the slot stays keyed by the asked name
			profiles[i].gen = ++snap_gen;
		}
		profile_at[i] = Sys_DoubleTime();
		profile_busy[i] = false;
	}
	SDL_UnlockMutex(mutex);
#undef got
	Q_free(gp);
	Q_free(buf);
	return 0;
}

// The slot holding `username`, taking the least recently used one for a new
// name; starts a fetch when it's missing or stale. Under the mutex.
static int Profile_Slot(const char *username)
{
	int i, slot = -1, lru = 0;
	for (i = 0; i < PROFILE_SLOTS; i++) {
		if (!strcasecmp(profiles[i].username, username)) { slot = i; break; }
		if (profile_used[i] < profile_used[lru]) lru = i;
	}
	if (slot < 0) {
		slot = lru;
		if (profile_busy[slot]) return slot;   // its fetch lands and is dropped; ask again next frame
		memset(&profiles[slot], 0, sizeof(profiles[slot]));
		strlcpy(profiles[slot].username, username, sizeof(profiles[slot].username));
		profiles[slot].state = QWL_LADDER_LOADING;
		profiles[slot].gen = ++snap_gen;
		profile_at[slot] = -1000;
	}
	profile_used[slot] = Sys_DoubleTime();
	if (!profile_busy[slot] && !strcasecmp(profiles[slot].username, username)
	    && Sys_DoubleTime() - profile_at[slot] > (profiles[slot].state == QWL_LADDER_READY ? 60 : 10)) {
		char *arg = strdup(username);
		if (Net_Submit(Profile_Job, arg)) profile_busy[slot] = true;
		else free(arg);
	}
	return slot;
}

void QWL_API_Profile(const char *username, qwl_profile_t *out)
{
	int slot;
	SDL_LockMutex(mutex);
	slot = Profile_Slot(username);
	if (!strcasecmp(profiles[slot].username, username)) {
		if (out->gen != profiles[slot].gen || strcasecmp(out->username, username)) *out = profiles[slot];
	}
	else {
		memset(out, 0, sizeof(*out));
		strlcpy(out->username, username, sizeof(out->username));
		out->state = QWL_LADDER_LOADING;
	}
	SDL_UnlockMutex(mutex);
}

qbool QWL_API_ProfilePrefetch(const char *username, char *cover, char *frame, size_t n)
{
	int slot;
	qbool ready = false;
	if (!username || !username[0]) return false;
	SDL_LockMutex(mutex);
	slot = Profile_Slot(username);
	if (!strcasecmp(profiles[slot].username, username) && profiles[slot].state == QWL_LADDER_READY) {
		if (cover) strlcpy(cover, profiles[slot].cover, n);
		if (frame) strlcpy(frame, profiles[slot].frame, n);
		ready = true;
	}
	SDL_UnlockMutex(mutex);
	return ready;
}

// ---------------------------------------------------------------------------
// clans (public)

static qwl_clans_t       clans_cache[2];     // 4on4, 2on2 — guarded by mutex
static double            clans_at[2] = { -1000, -1000 };
static qbool             clans_busy;
static qwl_clan_detail_t clan_detail;
static double            clan_detail_at = -1000;
static qbool             clan_detail_busy;

static void ParseClan(json_t *c, qwl_clan_t *o)
{
	json_t *brief = json_object_get(c, "members_brief"), *b;
	size_t i;
	memset(o, 0, sizeof(*o));
	o->id = JInt(c, "id");
	CopyStr(c, "name", o->name, sizeof(o->name));
	CopyStr(c, "team", o->team, sizeof(o->team));
	CopyStr(c, "slug", o->slug, sizeof(o->slug));
	CopyStr(c, "mode", o->mode, sizeof(o->mode));
	CopyStr(c, "country", o->country, sizeof(o->country));
	CopyStr(c, "tagline", o->tagline, sizeof(o->tagline));
	o->topcolor = JInt(c, "topcolor");
	o->bottomcolor = JInt(c, "bottomcolor");
	o->created_at = (double)json_integer_value(json_object_get(c, "created_at"));
	o->member_count = JInt(c, "member_count");
	o->online_count = JInt(c, "online_count");
	json_array_foreach(brief, i, b) {
		if (o->brief_count >= QWL_CLAN_BRIEF) break;
		CopyStr(b, "username", o->brief[o->brief_count].username, sizeof(o->brief[0].username));
		CopyStr(b, "avatar_id", o->brief[o->brief_count].avatar, sizeof(o->brief[0].avatar));
		o->brief[o->brief_count].online = json_is_true(json_object_get(b, "online"));
		o->brief_count++;
	}
}

static int Clans_Job(void *p)
{
	char mode[8], err[160];
	char path[256];
	static char buf[QWL_RESP_MAX * 8];
	qwl_buf_t out = { buf, 0, sizeof(buf) };
	static qwl_clans_t got;
	json_error_t jerr;
	json_t *root;
	long status;
	int slot;

	strlcpy(mode, (const char *)p, sizeof(mode));
	free(p);
	slot = !strcmp(mode, "2on2");
	memset(&got, 0, sizeof(got));
	strlcpy(got.mode, mode, sizeof(got.mode));
	status = Request("GET", TVa(path, sizeof(path), "/api/clans?mode=%s", mode), NULL, true, &out, NULL, err, sizeof(err));
	root = status == 200 ? json_loads(buf, 0, &jerr) : NULL;
	if (!root) {
		got.state = QWL_LADDER_FAILED;
		strlcpy(got.error, status > 0 ? TVa(path, sizeof(path), "HTTP %ld", status) : err, sizeof(got.error));
	}
	else {
		json_t *items = json_object_get(root, "items"), *tot = json_object_get(root, "totals"), *cs = json_object_get(root, "countries"), *e;
		size_t i;
		got.state = QWL_LADDER_READY;
		json_array_foreach(items, i, e) {
			if (got.count < QWL_CLANS_MAX) ParseClan(e, &got.clans[got.count++]);
		}
		got.total_clans = JInt(tot, "clans");
		got.total_members = JInt(tot, "members");
		got.total_online = JInt(tot, "online");
		json_array_foreach(cs, i, e) {
			if (got.country_count >= QWL_CLAN_COUNTRIES) break;
			CopyStr(e, "code", got.country[got.country_count], sizeof(got.country[0]));
			got.country_n[got.country_count++] = JInt(e, "count");
		}
		json_decref(root);
	}
	SDL_LockMutex(mutex);
	if (got.state == QWL_LADDER_READY || clans_cache[slot].state != QWL_LADDER_READY) clans_cache[slot] = got;
	clans_at[slot] = Sys_DoubleTime();
	clans_busy = false;
	SDL_UnlockMutex(mutex);
	return 0;
}

void QWL_API_Clans(const char *mode, qwl_clans_t *out)
{
	int slot = !strcmp(mode, "2on2");
	SDL_LockMutex(mutex);
	if (clans_cache[slot].state == QWL_LADDER_EMPTY) clans_cache[slot].state = QWL_LADDER_LOADING;
	if (!clans_busy && Sys_DoubleTime() - clans_at[slot] > (clans_cache[slot].state == QWL_LADDER_READY ? 60 : 10)) {
		char *arg = strdup(mode);
		if (Net_Submit(Clans_Job, arg)) clans_busy = true;
		else free(arg);
	}
	*out = clans_cache[slot];
	SDL_UnlockMutex(mutex);
}

static int ClanDetail_Job(void *p)
{
	char key[64], mode[8], slug[48], err[160], *sl;
	char path[256];
	static char buf[QWL_RESP_MAX * 4];
	qwl_buf_t out = { buf, 0, sizeof(buf) };
	static qwl_clan_detail_t got;
	json_error_t jerr;
	json_t *root;
	long status;

	strlcpy(key, (const char *)p, sizeof(key));
	free(p);
	sl = strchr(key, '/');
	if (!sl) return 0;
	*sl = '\0';
	strlcpy(mode, key, sizeof(mode));
	strlcpy(slug, sl + 1, sizeof(slug));
	memset(&got, 0, sizeof(got));
	strlcpy(got.mode, mode, sizeof(got.mode));
	strlcpy(got.slug, slug, sizeof(got.slug));
	status = Request("GET", TVa(path, sizeof(path), "/api/clans/%s/%s", mode, slug), NULL, true, &out, NULL, err, sizeof(err));
	root = status == 200 ? json_loads(buf, 0, &jerr) : NULL;
	if (!root) {
		got.state = QWL_LADDER_FAILED;
		strlcpy(got.error, status > 0 ? TVa(path, sizeof(path), "HTTP %ld", status) : err, sizeof(got.error));
	}
	else {
		json_t *members = json_object_get(root, "members"), *m;
		size_t i;
		got.state = QWL_LADDER_READY;
		ParseClan(root, &got.clan);
		CopyStr(root, "info", got.info, sizeof(got.info));
		got.captain_id = JInt(root, "captain_id");
		got.in_tournament = json_is_true(json_object_get(root, "in_active_tournament"));
		json_array_foreach(members, i, m) {
			qwl_member_t *o;
			if (got.member_count >= QWL_CLAN_MEMBERS) break;
			o = &got.members[got.member_count++];
			o->user_id = JInt(m, "user_id");
			CopyStr(m, "username", o->username, sizeof(o->username));
			CopyStr(m, "avatar_id", o->avatar, sizeof(o->avatar));
			CopyStr(m, "cover_id", o->cover, sizeof(o->cover));
			CopyStr(m, "frame_id", o->frame, sizeof(o->frame));
			CopyStr(m, "country", o->country, sizeof(o->country));
			CopyStr(m, "role", o->role, sizeof(o->role));
			o->joined_at = (double)json_integer_value(json_object_get(m, "joined_at"));
			o->online = json_is_true(json_object_get(m, "online"));
		}
		got.clan.member_count = got.member_count;
		json_decref(root);
	}
	SDL_LockMutex(mutex);
	if (!strcmp(clan_detail.slug, slug) && !strcmp(clan_detail.mode, mode)) {
		if (got.state == QWL_LADDER_READY || clan_detail.state != QWL_LADDER_READY) clan_detail = got;
		clan_detail_at = Sys_DoubleTime();
	}
	clan_detail_busy = false;
	SDL_UnlockMutex(mutex);
	return 0;
}

void QWL_API_ClanDetail(const char *mode, const char *slug, qwl_clan_detail_t *out)
{
	SDL_LockMutex(mutex);
	if (strcmp(clan_detail.slug, slug) || strcmp(clan_detail.mode, mode)) {
		memset(&clan_detail, 0, sizeof(clan_detail));
		strlcpy(clan_detail.mode, mode, sizeof(clan_detail.mode));
		strlcpy(clan_detail.slug, slug, sizeof(clan_detail.slug));
		clan_detail.state = QWL_LADDER_LOADING;
		clan_detail_at = -1000;
	}
	if (!clan_detail_busy && slug[0] && Sys_DoubleTime() - clan_detail_at > (clan_detail.state == QWL_LADDER_READY ? 60 : 10)) {
		char *arg = strdup(va("%s/%s", mode, slug));
		if (Net_Submit(ClanDetail_Job, arg)) clan_detail_busy = true;
		else free(arg);
	}
	*out = clan_detail;
	SDL_UnlockMutex(mutex);
}

// ---------------------------------------------------------------------------
// shop: balance, buy, equip

#define SHOP_OWNED_MAX 512
static int    shop_runes = -1;                 // guarded by mutex
static char   shop_owned[SHOP_OWNED_MAX][40];
static int    shop_owned_n;
static double shop_at = -1000;
static qbool  shop_busy;
static qwl_act_state_t act_state;
static char   act_msg[128];

static int Balance_Job(void *p)
{
	static char buf[QWL_RESP_MAX];
	qwl_buf_t out = { buf, 0, sizeof(buf) };
	char err[160];
	json_error_t jerr;
	json_t *root = NULL;
	long status = Request("GET", "/api/shop/balance", NULL, true, &out, NULL, err, sizeof(err));
	(void)p;
	if (status == 200) root = json_loads(buf, 0, &jerr);
	SDL_LockMutex(mutex);
	if (root) {
		json_t *owned = json_object_get(root, "owned"), *v;
		size_t i;
		shop_runes = (int)json_integer_value(json_object_get(root, "runes"));
		shop_owned_n = 0;
		json_array_foreach(owned, i, v) {
			if (shop_owned_n < SHOP_OWNED_MAX && json_is_string(v)) strlcpy(shop_owned[shop_owned_n++], json_string_value(v), sizeof(shop_owned[0]));
		}
	}
	shop_at = Sys_DoubleTime();
	shop_busy = false;
	SDL_UnlockMutex(mutex);
	if (root) json_decref(root);
	return 0;
}

static void Balance_Fetch(qbool force)
{
	SDL_LockMutex(mutex);
	if (!shop_busy && session[0] && (force || Sys_DoubleTime() - shop_at > 30)) {
		if (Net_Submit(Balance_Job, NULL)) shop_busy = true;
	}
	SDL_UnlockMutex(mutex);
}

int QWL_API_Runes(void)
{
	int r;
	Balance_Fetch(false);
	SDL_LockMutex(mutex);
	r = shop_runes;
	SDL_UnlockMutex(mutex);
	return r;
}

qbool QWL_API_Owns(const char *id)
{
	int i;
	qbool yes = false;
	if (!id || !id[0]) return false;
	if (!strncmp(id, "default-", 8)) return true;               // the free starters
	Balance_Fetch(false);                                         // what's owned, fresh (the Shop isn't the only one asking)
	SDL_LockMutex(mutex);
	for (i = 0; i < shop_owned_n && !yes; i++) yes = !strcmp(shop_owned[i], id);
	SDL_UnlockMutex(mutex);
	return yes;
}

static void Act_Done(qwl_act_state_t st, const char *msg)
{
	SDL_LockMutex(mutex);
	act_state = st;
	strlcpy(act_msg, msg, sizeof(act_msg));
	SDL_UnlockMutex(mutex);
}

static int Buy_Job(void *p)
{
	static char buf[QWL_RESP_MAX];
	qwl_buf_t out = { buf, 0, sizeof(buf) };
	char err[160], body[96];
	long status;
	snprintf(body, sizeof(body), "{\"cosmetic_id\":\"%s\"}", (const char *)p);
	free(p);
	status = Request("POST", "/api/shop/spend", body, true, &out, NULL, err, sizeof(err));
	if (status == 200) Act_Done(QWL_ACT_OK, "Purchased");
	else if (status == 402) Act_Done(QWL_ACT_FAILED, "Not enough Runes");
	else if (status == 409) Act_Done(QWL_ACT_FAILED, "You already own this");
	else {
		char e[128];
		if (status > 0) ApiError(status, buf, e, sizeof(e)); else strlcpy(e, err, sizeof(e));
		Act_Done(QWL_ACT_FAILED, e);
	}
	Balance_Fetch(true);
	return 0;
}

static int Equip_Job(void *p)
{
	static char buf[QWL_RESP_MAX];
	qwl_buf_t out = { buf, 0, sizeof(buf) };
	char err[160];
	long status = Request("POST", "/api/me/cosmetics", (const char *)p, true, &out, NULL, err, sizeof(err));
	qwl_me_t result;
	free(p);
	memset(&result, 0, sizeof(result));
	if (status == 200 && ParseMe(buf, &result)) {
		SDL_LockMutex(mutex);
		result.career_wins = me.career_wins;
		me = result;
		SDL_UnlockMutex(mutex);
		Act_Done(QWL_ACT_OK, "Equipped");
	}
	else {
		char e[128];
		if (status > 0) ApiError(status, buf, e, sizeof(e)); else strlcpy(e, err, sizeof(e));
		Act_Done(QWL_ACT_FAILED, e);
	}
	return 0;
}

static qbool Act_Start(SDL_ThreadFunction fn, char *arg)
{
	SDL_LockMutex(mutex);
	if (act_state == QWL_ACT_BUSY) { SDL_UnlockMutex(mutex); free(arg); return false; }
	act_state = QWL_ACT_BUSY;
	act_msg[0] = '\0';
	SDL_UnlockMutex(mutex);
	if (Net_Submit(fn, arg)) return true;
	free(arg);
	Act_Done(QWL_ACT_FAILED, "couldn't start a request");
	return false;
}

void QWL_API_Buy(const char *id)
{
	Act_Start(Buy_Job, strdup(id));
}

void QWL_API_Equip(const char *avatar_id, const char *cover_id, const char *frame_id)
{
	qwl_me_t m;
	json_t *o;
	char *body;
	SDL_LockMutex(mutex);
	m = me;
	SDL_UnlockMutex(mutex);
	o = json_pack("{ss ss ss ss}",
	              "avatar_id", avatar_id ? avatar_id : m.avatar_id,
	              "cover_id", cover_id ? cover_id : m.cover_id,
	              "frame_id", frame_id ? frame_id : m.frame_id,
	              "title_id", m.title_id);
	body = o ? json_dumps(o, JSON_COMPACT) : NULL;
	if (o) json_decref(o);
	if (body) {
		char *copy = strdup(body);
		free(body);
		Act_Start(Equip_Job, copy);
	}
}

qwl_act_state_t QWL_API_Action(char *msg, size_t n)
{
	qwl_act_state_t s;
	SDL_LockMutex(mutex);
	s = act_state;
	if (msg) strlcpy(msg, act_msg, n);
	SDL_UnlockMutex(mutex);
	return s;
}

void QWL_API_ActionClear(void)
{
	SDL_LockMutex(mutex);
	if (act_state != QWL_ACT_BUSY) act_state = QWL_ACT_IDLE;
	SDL_UnlockMutex(mutex);
}

// ---------------------------------------------------------------------------
// password login

typedef struct { char identifier[256]; char password[256]; } login_args_t;

static int Login_Thread(void *p)
{
	login_args_t *a = (login_args_t *)p;
	static char buf[QWL_RESP_MAX];
	qwl_buf_t out = { buf, 0, sizeof(buf) };
	qwl_cookies_t set;
	char err[160];
	json_t *o;
	char *body;
	long status;

	o = json_pack("{ss ss}", "identifier", a->identifier, "password", a->password);
	body = json_dumps(o, JSON_COMPACT);
	json_decref(o);
	memset(a, 0, sizeof(*a));
	free(a);

	status = Request("POST", "/api/login", body, false, &out, &set, err, sizeof(err));
	free(body);
	if (status < 0 || !AdoptSignIn(status, buf, &set, err, sizeof(err))) {
		SetAuth(QWL_AUTH_IDLE, NULL, err);
		return 0;
	}
	SetAuth(QWL_AUTH_IDLE, NULL, NULL);
	return 0;
}

void QWL_API_Login(const char *identifier, const char *password)
{
	login_args_t *a;
	SDL_Thread *thread;

	if (QWL_API_Auth().state != QWL_AUTH_IDLE) {
		return;
	}
	a = (login_args_t *)calloc(1, sizeof(*a));
	strlcpy(a->identifier, identifier, sizeof(a->identifier));
	strlcpy(a->password, password, sizeof(a->password));
	SetAuth(QWL_AUTH_BUSY, NULL, NULL);
	thread = SDL_CreateThread(Login_Thread, "QWLeague login", a);
	if (!thread) {
		free(a);
		SetAuth(QWL_AUTH_IDLE, NULL, SDL_GetError());
		return;
	}
	SDL_DetachThread(thread);
}

// ---------------------------------------------------------------------------
// browser hand-off (Google / Discord)

static void OpenURL(const char *url)
{
#ifdef _WIN32
	ShellExecuteA(NULL, "open", url, NULL, NULL, SW_SHOWNORMAL);
#else
	char cmd[1024];
#ifdef __APPLE__
	snprintf(cmd, sizeof(cmd), "open '%s'", url);
#else
	snprintf(cmd, sizeof(cmd), "xdg-open '%s' >/dev/null 2>&1 &", url);
#endif
	if (system(cmd)) { /* nothing to do; the UI shows the timeout */ }
#endif
}

static void PercentDecode(char *s)
{
	char *r = s, *w = s;
	while (*r) {
		if (*r == '+') { *w++ = ' '; r++; }
		else if (*r == '%' && isxdigit((unsigned char)r[1]) && isxdigit((unsigned char)r[2])) {
			char hex[3] = { r[1], r[2], 0 };
			*w++ = (char)strtol(hex, NULL, 16);
			r += 3;
		}
		else *w++ = *r++;
	}
	*w = '\0';
}

// value of `key` in a query string, decoded; false if absent.
static qbool QueryGet(const char *query, const char *key, char *out, size_t n)
{
	size_t kl = strlen(key);
	const char *p = query;
	while (p && *p) {
		const char *amp = strchr(p, '&');
		size_t seg = amp ? (size_t)(amp - p) : strlen(p);
		if (seg > kl && !strncmp(p, key, kl) && p[kl] == '=') {
			size_t vl = min(seg - kl - 1, n - 1);
			memcpy(out, p + kl + 1, vl);
			out[vl] = '\0';
			PercentDecode(out);
			return true;
		}
		p = amp ? amp + 1 : NULL;
	}
	return false;
}

// The SPA's /auth/callback error table, in client words.
static void DescribeOAuthError(const char *code, const char *provider, char *err, size_t n)
{
	const char *p = !strcmp(provider, "discord") ? "Discord" : "Google";
	if (!strcmp(code, "access_denied"))       strlcpy(err, "Sign-in was cancelled.", n);
	else if (!strcmp(code, "bad_state"))      strlcpy(err, "Your sign-in session expired or could not be verified. Please try again.", n);
	else if (!strcmp(code, "token_exchange")) snprintf(err, n, "%s sign-in failed during the token exchange. Please try again.", p);
	else if (!strcmp(code, "userinfo"))       snprintf(err, n, "Couldn't read your %s profile. Please try again.", p);
	else if (!strcmp(code, "network"))        snprintf(err, n, "Network error while talking to %s. Please try again.", p);
	else if (!strcmp(code, "banned"))         strlcpy(err, "This account has been suspended.", n);
	else                                      snprintf(err, n, "%s sign-in failed. Please try again.", p);
}

static const char *PAGE_FMT =
	"<!doctype html><html lang=\"en\"><head><meta charset=\"utf-8\"><title>QWLeague</title>"
	"<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\"><style>"
	"html,body{height:100%%;margin:0;background:#08080a;color:#ededee;font:15px/1.5 \"IBM Plex Sans\",system-ui,sans-serif}"
	"body{display:grid;place-items:center;background-image:radial-gradient(40rem 24rem at 50%% 45%%,rgba(255,59,31,.14),transparent 65%%)}"
	"main{width:min(22rem,calc(100%% - 3rem));text-align:center;padding:2.5rem 2rem;border:1px solid rgba(42,42,51,.7);border-radius:1rem;"
	"background:linear-gradient(180deg,#121218 0%%,#08080a 100%%);box-shadow:0 30px 60px rgba(0,0,0,.6)}"
	".k{font:700 .65rem/1 \"Saira Condensed\",Oswald,system-ui,sans-serif;letter-spacing:.45em;text-transform:uppercase;color:#ff3b1f;margin:0 0 .9rem}"
	"h1{font:800 2.2rem/.95 \"Saira Condensed\",Oswald,system-ui,sans-serif;text-transform:uppercase;letter-spacing:.02em;margin:0 0 .9rem}"
	"p{color:#858590;margin:0}</style></head><body><main>"
	"<p class=\"k\">QWLeague client</p><h1>%s</h1><p>%s</p></main></body></html>";

static void SendPage(socket_t c, const char *status, const char *title, const char *text)
{
	char body[2048], head[256];
	int blen = snprintf(body, sizeof(body), PAGE_FMT, title, text);
	int hlen = snprintf(head, sizeof(head),
	                    "HTTP/1.1 %s\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: %d\r\n"
	                    "Cache-Control: no-store\r\nConnection: close\r\n\r\n", status, blen);
	send(c, head, hlen, 0);
	send(c, body, blen, 0);
}

// Wait for a socket to become readable; false on timeout or cancel.
static qbool WaitReadable(socket_t s, double deadline)
{
	while (Sys_DoubleTime() < deadline && !oauth_cancel) {
		fd_set fds;
		struct timeval tv = { 0, 250000 };
		FD_ZERO(&fds);
		FD_SET(s, &fds);
		if (select((int)s + 1, &fds, NULL, NULL, &tv) > 0) {
			return true;
		}
	}
	return false;
}

/*
Serve the loopback listener until the browser lands on /callback. Returns
true with `code` set, or false with `err` set (empty err = cancelled).
*/
static qbool ServeCallback(socket_t listener, const char *provider, char *code, size_t cn, char *err, size_t en)
{
	double deadline = Sys_DoubleTime() + QWL_OAUTH_WAIT;
	char req[8192], ecode[64];
	char *path, *query, *sp;

	err[0] = code[0] = '\0';
	for (;;) {
		socket_t c;
		int n, total = 0;

		if (!WaitReadable(listener, deadline)) {
			if (!oauth_cancel) strlcpy(err, "sign-in timed out - please try again", en);
			return false;
		}
		c = accept(listener, NULL, NULL);
		if (c == INVALID_SOCKET) {
			continue;
		}
		// read the request head
		while (total < (int)sizeof(req) - 1 && WaitReadable(c, Sys_DoubleTime() + 5)) {
			n = recv(c, req + total, (int)sizeof(req) - 1 - total, 0);
			if (n <= 0) break;
			total += n;
			req[total] = '\0';
			if (strstr(req, "\r\n\r\n")) break;
		}
		req[total] = '\0';
		// "GET /callback?code=... HTTP/1.1"
		path = strchr(req, ' ');
		path = path ? path + 1 : req;
		if ((sp = strchr(path, ' '))) *sp = '\0';
		query = strchr(path, '?');
		if (query) *query++ = '\0';
		if (strcmp(path, "/callback")) {
			SendPage(c, "404 Not Found", "Not found.", "");
			closesocket(c);
			continue;
		}
		if (query && QueryGet(query, "code", code, cn) && code[0]) {
			SendPage(c, "200 OK", "You're signed in.", "You can close this tab and head back to the game.");
			closesocket(c);
			return true;
		}
		if (!query || !QueryGet(query, "error", ecode, sizeof(ecode))) strlcpy(ecode, "unknown", sizeof(ecode));
		DescribeOAuthError(ecode, provider, err, en);
		SendPage(c, "200 OK", "Sign-in didn't complete.", err);
		closesocket(c);
		return false;
	}
}

static int OAuth_Thread(void *p)
{
	char provider[16];
	static char buf[QWL_RESP_MAX];
	qwl_buf_t out = { buf, 0, sizeof(buf) };
	qwl_cookies_t set;
	char err[160], code[128], url[512];
	struct sockaddr_in addr;
	socklen_t alen = sizeof(addr);
	socket_t listener;
	json_t *o;
	char *body;
	long status;

	strlcpy(provider, (const char *)p, sizeof(provider));
	free(p);
	oauth_cancel = 0;

	listener = socket(AF_INET, SOCK_STREAM, 0);
	memset(&addr, 0, sizeof(addr));
	addr.sin_family = AF_INET;
	addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	addr.sin_port = 0;
	if (listener == INVALID_SOCKET
	    || bind(listener, (struct sockaddr *)&addr, sizeof(addr)) != 0
	    || listen(listener, 4) != 0
	    || getsockname(listener, (struct sockaddr *)&addr, &alen) != 0) {
		if (listener != INVALID_SOCKET) closesocket(listener);
		SetAuth(QWL_AUTH_IDLE, NULL, "could not open a local port for the sign-in");
		return 0;
	}

	snprintf(url, sizeof(url), "%s/api/auth/%s/login?launcher=%d", api_base, provider, (int)ntohs(addr.sin_port));
	SetAuth(QWL_AUTH_BROWSER, provider, NULL);
	OpenURL(url);

	if (!ServeCallback(listener, provider, code, sizeof(code), err, sizeof(err))) {
		closesocket(listener);
		SetAuth(QWL_AUTH_IDLE, NULL, err[0] ? err : NULL);
		return 0;
	}
	closesocket(listener);

	SetAuth(QWL_AUTH_BUSY, NULL, NULL);
	o = json_pack("{ss}", "code", code);
	body = json_dumps(o, JSON_COMPACT);
	json_decref(o);
	status = Request("POST", "/api/auth/launcher/exchange", body, false, &out, &set, err, sizeof(err));
	free(body);
	if (status < 0 || !AdoptSignIn(status, buf, &set, err, sizeof(err))) {
		SetAuth(QWL_AUTH_IDLE, NULL, err);
		return 0;
	}
	SetAuth(QWL_AUTH_IDLE, NULL, NULL);
	return 0;
}

void QWL_API_OAuth(const char *provider)
{
	SDL_Thread *thread;
	char *arg;

	if (QWL_API_Auth().state != QWL_AUTH_IDLE) {
		return;
	}
	if (strcmp(provider, "google") && strcmp(provider, "discord")) {
		return;
	}
	arg = strdup(provider);
	SetAuth(QWL_AUTH_BUSY, provider, NULL);
	thread = SDL_CreateThread(OAuth_Thread, "QWLeague oauth", arg);
	if (!thread) {
		free(arg);
		SetAuth(QWL_AUTH_IDLE, NULL, SDL_GetError());
		return;
	}
	SDL_DetachThread(thread);
}

void QWL_API_OpenSite(const char *path)
{
	OpenURL(va("%s%s", api_base, path));
}

void QWL_API_OpenURL(const char *url)
{
	if (!strncmp(url, "https://", 8) || !strncmp(url, "http://", 7)) OpenURL(url);
}

void QWL_API_CancelOAuth(void)
{
	oauth_cancel = 1;
}

// ---------------------------------------------------------------------------
// logout

static int Logout_Job(void *p)
{
	static char buf[QWL_RESP_MAX];
	qwl_buf_t out = { buf, 0, sizeof(buf) };
	char err[160];

	Request("POST", "/api/logout", "{}", true, &out, NULL, err, sizeof(err));
	ClearSession();
	SetAuth(QWL_AUTH_IDLE, NULL, NULL);
	Com_Printf("QWLeague: signed out\n");
	return 0;
}

void QWL_API_Logout(void)
{
	if (!QWL_API_HasSession() || QWL_API_Auth().state != QWL_AUTH_IDLE) {
		return;
	}
	SetAuth(QWL_AUTH_BUSY, NULL, NULL);
	if (!Net_Submit(Logout_Job, NULL)) {
		ClearSession();
		SetAuth(QWL_AUTH_IDLE, NULL, NULL);
	}
}

// ---------------------------------------------------------------------------
// snapshots / console

qbool QWL_API_HasSession(void)
{
	qbool has;
	SDL_LockMutex(mutex);
	has = session[0] != '\0';
	SDL_UnlockMutex(mutex);
	return has;
}

qbool QWL_API_SignedIn(void)
{
	return QWL_API_Me().state == QWL_ME_READY;
}

const char *QWL_API_Base(void) { return api_base; }
const char *QWL_API_Host(void) { return api_host; }

qwl_me_t QWL_API_Me(void)
{
	qwl_me_t snap;
	SDL_LockMutex(mutex);
	snap = me;
	SDL_UnlockMutex(mutex);
	return snap;
}

qwl_auth_t QWL_API_Auth(void)
{
	qwl_auth_t snap;
	SDL_LockMutex(mutex);
	snap = auth;
	SDL_UnlockMutex(mutex);
	return snap;
}

static void WhoAmI_f(void)
{
	qwl_me_t m = QWL_API_Me();
	if (!QWL_API_HasSession()) {
		Com_Printf("QWLeague: not signed in (%s)\n", api_host);
		return;
	}
	switch (m.state) {
		case QWL_ME_LOADING: Com_Printf("QWLeague: signing in to %s...\n", api_host); break;
		case QWL_ME_READY:   Com_Printf("QWLeague: %s (%d pts%s) @ %s\n", m.username, m.elo,
		                                m.is_admin ? ", admin" : "", api_host); break;
		case QWL_ME_FAILED:  Com_Printf("QWLeague: sign-in failed: %s\n", m.error); break;
		default:             Com_Printf("QWLeague: not signed in (%s)\n", m.error[0] ? m.error : "no session"); break;
	}
}

// qwl_login <email> <password>  — console twin of the start screen's form
static void Login_f(void)
{
	if (Cmd_Argc() < 3) {
		Com_Printf("qwl_login <email> <password>\n");
		return;
	}
	QWL_API_Login(Cmd_Argv(1), Cmd_Argv(2));
}

static void OAuth_f(void)
{
	QWL_API_OAuth(Cmd_Argc() > 1 ? Cmd_Argv(1) : "google");
}

static void Logout_f(void)
{
	QWL_API_Logout();
}

// ---------------------------------------------------------------------------
// profile tabs and clips: one keyed snapshot per kind

const char *qwl_weapon_ids[QWL_WEAPONS] = { "lg", "rl", "gl", "sng", "ng", "ssg", "sg", "axe" };
const char *qwl_item_ids[QWL_CAREER_ITEMS] = { "ra", "ya", "ga", "mh", "quad", "pent", "ring" };

int QWL_RarityIndex(const char *r)
{
	static const char *names[5] = { "common", "rare", "epic", "legendary", "mythic" };
	int i;
	for (i = 0; r && i < 5; i++) if (!strcmp(r, names[i])) return i;
	return 0;
}

static float JNum(json_t *o, const char *k, float none)
{
	json_t *v = json_object_get(o, k);
	return json_is_number(v) ? (float)json_number_value(v) : none;
}

typedef void (*kparse_fn)(json_t *root, void *out);

// Keyed snapshots of GETs (a player's career, a tournament's fixtures ...):
// a few keys per kind, so what a hover preloads sits beside what's on screen
// instead of replacing it; the least recently asked-for is reused first.
// Each snapshot is a struct whose first members are the qwl_ladder_state_t
// state and char key[96] every such type starts with.
#define KCACHE_SLOTS 6

typedef struct kcache_s kcache_t;

typedef struct {
	kcache_t *kc;
	void     *data;      // the snapshot (khead_t first); allocated on first use
	double    at;        // fetched (-1000: never)
	double    used;      // last asked for
	qbool     busy;      // a job is fetching it
	int       edits;     // changes made here (KCache_Edited): a fetch begun before one is stale
	char      path[256];
} kslot_t;

struct kcache_s {
	size_t    size;
	kparse_fn parse;
	size_t    err_off;   // offsetof its char error[96]
	float     fresh;     // seconds a snapshot stays fresh (0: a minute)
	kslot_t   slot[KCACHE_SLOTS];
};

#define KCACHE(type, parse) { sizeof(type), parse, offsetof(type, error), 0 }
#define KCACHE_LIVE(type, parse, sec) { sizeof(type), parse, offsetof(type, error), sec }

typedef struct { qwl_ladder_state_t state; char key[96]; int gen; } khead_t;

static int KCache_Job(void *p)
{
	kslot_t *s = (kslot_t *)p;
	kcache_t *kc = s->kc;
	char path[256], key[96], err[160];
	char *buf = (char *)Q_malloc(QWL_RESP_MAX * 4);
	qwl_buf_t out = { buf, 0, QWL_RESP_MAX * 4 };
	void *got = Q_calloc(1, kc->size);
	khead_t *gh = (khead_t *)got;
	json_error_t jerr;
	json_t *root;
	long status;

	int edits;

	SDL_LockMutex(mutex);
	strlcpy(path, s->path, sizeof(path));
	strlcpy(key, ((khead_t *)s->data)->key, sizeof(key));
	edits = s->edits;
	SDL_UnlockMutex(mutex);

	strlcpy(gh->key, key, sizeof(gh->key));
	status = Request("GET", path, NULL, true, &out, NULL, err, sizeof(err));

	root = status == 200 ? json_loads(buf, 0, &jerr) : NULL;
	if (!root) {
		gh->state = QWL_LADDER_FAILED;
		if (status > 0) snprintf((char *)got + kc->err_off, 96, "HTTP %ld", status);
		else strlcpy((char *)got + kc->err_off, err, 96);
	}
	else {
		kc->parse(root, got);
		gh->state = QWL_LADDER_READY;
		strlcpy(gh->key, key, sizeof(gh->key));
		json_decref(root);
	}
	SDL_LockMutex(mutex);
	// the slot may have been handed to another key meanwhile, or changed here
	// since this began (the server may not have had the change yet): stale
	if (s->edits != edits) s->at = -1000;   // ask again
	else if (!strcmp(((khead_t *)s->data)->key, key)) {
		if (gh->state == QWL_LADDER_READY || ((khead_t *)s->data)->state != QWL_LADDER_READY) {
			memcpy(s->data, got, kc->size);
			((khead_t *)s->data)->gen = ++snap_gen;
		}
		s->at = Sys_DoubleTime();
	}
	s->busy = false;
	SDL_UnlockMutex(mutex);
	Q_free(got);
	Q_free(buf);
	return 0;
}

// The slot holding `key`, NULL when none does. Under mutex.
static kslot_t *KCache_Find(kcache_t *kc, const char *key)
{
	int i;
	for (i = 0; i < KCACHE_SLOTS; i++)
		if (kc->slot[i].data && !strcmp(((khead_t *)kc->slot[i].data)->key, key)) return &kc->slot[i];
	return NULL;
}

// The slot holding `key`, else the one to reuse for it: unused first, then
// the least recently asked-for that isn't being fetched. Under mutex.
static kslot_t *KCache_Slot(kcache_t *kc, const char *key)
{
	kslot_t *pick = KCache_Find(kc, key);
	int i;
	if (pick) return pick;
	for (i = 0; i < KCACHE_SLOTS; i++) {
		kslot_t *s = &kc->slot[i];
		if (!s->data) { pick = s; break; }
		if (!pick || (pick->busy && !s->busy) || (pick->busy == s->busy && s->used < pick->used)) pick = s;
	}
	if (!pick->data) pick->data = Q_malloc(kc->size);
	pick->kc = kc;
	memset(pick->data, 0, kc->size);
	strlcpy(((khead_t *)pick->data)->key, key, sizeof(((khead_t *)pick->data)->key));
	((khead_t *)pick->data)->state = QWL_LADDER_LOADING;
	((khead_t *)pick->data)->gen = ++snap_gen;
	pick->at = -1000;
	return pick;
}

static void KCache_Get(kcache_t *kc, const char *key, const char *path, void *out)
{
	kslot_t *s;
	khead_t *h;
	double now = Sys_DoubleTime();
	SDL_LockMutex(mutex);
	s = KCache_Slot(kc, key);
	h = (khead_t *)s->data;
	s->used = now;
	if (!s->busy && key[0] && now - s->at > (h->state == QWL_LADDER_READY ? (kc->fresh > 0 ? kc->fresh : 60) : 10)) {
		strlcpy(s->path, path, sizeof(s->path));
		if (Net_Submit(KCache_Job, s)) s->busy = true;
	}
	// the caller keeps its copy between frames: refreshed only when it changed
	if (((khead_t *)out)->gen != h->gen || strcmp(((khead_t *)out)->key, h->key)) memcpy(out, s->data, kc->size);
	SDL_UnlockMutex(mutex);
}

// The snapshot was changed here (it now says what the server will): a fetch
// already under way would bring back the old, so it's dropped; with `refetch`
// (the server has the change now) it's asked for again. Under mutex.
static void KCache_Edited(kslot_t *s, qbool refetch)
{
	s->edits++;
	((khead_t *)s->data)->gen = ++snap_gen;
	if (refetch) s->at = -1000;
}

static void Parse_Career(json_t *r, void *o)
{
	qwl_career_t *c = (qwl_career_t *)o;
	json_t *w = json_object_get(r, "weapons"), *it = json_object_get(r, "items"), *ia = json_object_get(r, "items_avg");
	json_t *ctl = json_object_get(r, "control"), *ca = json_object_get(r, "control_avg"), *maps = json_object_get(r, "maps"), *m;
	static const char *ck[4] = { "taken", "dropped", "enemy_kills", "xfer" }, *cw[2] = { "rl", "lg" };
	size_t i;
	int k, j;
	c->matches = JInt(r, "matches"); c->maps_played = JInt(r, "maps_played");
	c->kills = JInt(r, "kills"); c->deaths = JInt(r, "deaths"); c->suicides = JInt(r, "suicides");
	c->teamkills = JInt(r, "teamkills"); c->spawn_frags = JInt(r, "spawn_frags");
	c->dmg_given = JInt(r, "dmg_given"); c->dmg_taken = JInt(r, "dmg_taken");
	c->dmg_self = JInt(r, "dmg_self"); c->dmg_team = JInt(r, "dmg_team");
	c->efficiency = JInt(r, "efficiency"); c->best_spree = JInt(r, "best_spree"); c->best_quad_run = JInt(r, "best_quad_run");
	c->mvp_eligible = JInt(r, "mvp_eligible"); c->match_mvps = JInt(r, "match_mvps"); c->map_mvps = JInt(r, "map_mvps");
	c->kd = JNum(r, "kd", 0); c->avg_frags = JNum(r, "avg_frags", 0); c->avg_taken_to_die = JNum(r, "avg_taken_to_die", -1);
	for (k = 0; k < QWL_WEAPONS; k++) {
		json_t *e = json_object_get(w, qwl_weapon_ids[k]);
		c->weapons[k].attacks = JInt(e, "attacks");
		c->weapons[k].hits = JInt(e, "hits");
		c->weapons[k].kills = JInt(e, "kills");
		c->weapons[k].accuracy = json_is_number(json_object_get(e, "accuracy")) ? (int)JNum(e, "accuracy", 0) : -1;
	}
	for (k = 0; k < QWL_CAREER_ITEMS; k++) {
		c->items[k] = JInt(it, qwl_item_ids[k]);
		c->items_avg[k] = !ia ? -2 : JNum(ia, qwl_item_ids[k], -1);
	}
	for (k = 0; k < 2; k++) for (j = 0; j < 4; j++) {
		c->control[k][j] = JInt(json_object_get(ctl, cw[k]), ck[j]);
		c->control_avg[k][j] = !ca ? -2 : JNum(json_object_get(ca, cw[k]), ck[j], -1);
	}
	json_array_foreach(maps, i, m) {
		if (c->map_count >= QWL_CAREER_MAPS) break;
		CopyStr(m, "map", c->maps[c->map_count].map, sizeof(c->maps[0].map));
		c->maps[c->map_count].wins = JInt(m, "wins");
		c->maps[c->map_count].losses = JInt(m, "losses");
		c->maps[c->map_count].winrate = JInt(m, "winrate");
		c->maps[c->map_count].streak = JInt(m, "streak");
		c->map_count++;
	}
}

static void Parse_Achs(json_t *r, void *o)
{
	qwl_achs_t *a = (qwl_achs_t *)o;
	json_t *items = json_object_get(r, "items"), *fams = json_object_get(r, "families"), *e, *t;
	size_t i, k;
	json_array_foreach(items, i, e) {
		if (a->count >= QWL_ACH_MAX) break;
		CopyStr(e, "achievement_id", a->items[a->count].id, sizeof(a->items[0].id));
		CopyStr(e, "name", a->items[a->count].name, sizeof(a->items[0].name));
		CopyStr(e, "desc", a->items[a->count].desc, sizeof(a->items[0].desc));
		a->items[a->count].rarity = QWL_RarityIndex(json_string_value(json_object_get(e, "rarity")));
		a->items[a->count].earned = json_is_true(json_object_get(e, "earned"));
		a->earned += a->items[a->count].earned;
		a->count++;
	}
	json_array_foreach(fams, i, e) {
		if (a->fam_count >= QWL_FAM_MAX) break;
		CopyStr(e, "id", a->fams[a->fam_count].id, sizeof(a->fams[0].id));
		CopyStr(e, "name", a->fams[a->fam_count].name, sizeof(a->fams[0].name));
		CopyStr(e, "unit", a->fams[a->fam_count].unit, sizeof(a->fams[0].unit));
		a->fams[a->fam_count].current = JInt(e, "current");
		json_array_foreach(json_object_get(e, "tiers"), k, t) {
			int n = a->fams[a->fam_count].tier_count;
			if (n >= QWL_FAM_TIERS) break;
			a->fams[a->fam_count].tiers[n].threshold = JInt(t, "threshold");
			a->fams[a->fam_count].tiers[n].rarity = QWL_RarityIndex(json_string_value(json_object_get(t, "rarity")));
			a->fams[a->fam_count].tier_count++;
		}
		a->fam_count++;
	}
}

static void Parse_Relics(json_t *r, void *o)
{
	qwl_relics_t *a = (qwl_relics_t *)o;
	json_t *e;
	size_t i;
	json_array_foreach(json_object_get(r, "items"), i, e) {
		if (a->count >= QWL_RELICS_MAX) break;
		CopyStr(e, "relic_id", a->items[a->count].id, sizeof(a->items[0].id));
		CopyStr(e, "context", a->items[a->count].context, sizeof(a->items[0].context));
		a->items[a->count].earned_at = (double)json_integer_value(json_object_get(e, "earned_at"));
		a->count++;
	}
}

static void Parse_Clips(json_t *r, void *o)
{
	qwl_clips_t *a = (qwl_clips_t *)o;
	json_t *e;
	size_t i;
	a->total = JInt(r, "total");
	json_array_foreach(json_object_get(r, "items"), i, e) {
		qwl_clip_t *c;
		json_t *m = json_object_get(e, "match"), *opp, *re;
		const char *rk;
		json_t *rv;
		size_t k;
		if (a->count >= QWL_CLIPS_MAX) break;
		c = &a->items[a->count++];
		c->id = JInt(e, "id");
		c->start_s = JInt(e, "start_seconds");
		c->end_s = JInt(e, "end_seconds");
		c->views = JInt(e, "views");
		c->created_at = (double)json_integer_value(json_object_get(e, "created_at"));
		c->is_public = json_is_true(json_object_get(e, "is_public"));
		CopyStr(e, "title", c->title, sizeof(c->title));
		CopyStr(e, "perspective", c->perspective, sizeof(c->perspective));
		CopyStr(e, "perspective_user", c->perspective_user, sizeof(c->perspective_user));
		CopyStr(e, "owner", c->owner, sizeof(c->owner));
		c->match_id = JInt(m, "id");
		CopyStr(m, "map", c->map, sizeof(c->map));
		CopyStr(m, "mode", c->mode, sizeof(c->mode));
		c->received_at = (double)json_integer_value(json_object_get(m, "received_at"));
		c->has_demo = json_is_true(json_object_get(m, "has_demo"));
		json_array_foreach(json_object_get(m, "opponents"), k, opp) {
			if (!json_is_string(opp)) continue;
			if (c->opponents[0]) strlcat(c->opponents, ", ", sizeof(c->opponents));
			strlcat(c->opponents, json_string_value(opp), sizeof(c->opponents));
		}
		re = json_object_get(e, "reactions");
		c->mine = -1;
		{
			int best = 0, x;
			json_object_foreach(re, rk, rv) {
				int n = max(0, (int)json_integer_value(rv));
				for (x = 0; x < QWL_REACTIONS && strcmp(rk, qwl_reaction_ids[x]); x++) {}
				if (x == QWL_REACTIONS) continue;   // one the client doesn't know: not counted
				c->rx[x] = n;
				c->reactions += n;
				if (n > best) { best = n; strlcpy(c->top_reaction, rk, sizeof(c->top_reaction)); }
			}
			if (json_is_string(json_object_get(e, "my_reaction"))) {
				const char *my = json_string_value(json_object_get(e, "my_reaction"));
				for (x = 0; x < QWL_REACTIONS && strcmp(my, qwl_reaction_ids[x]); x++) {}
				c->mine = x < QWL_REACTIONS ? x : -1;
			}
		}
	}
}

static kcache_t kc_career = KCACHE(qwl_career_t, Parse_Career);
static kcache_t kc_achs   = KCACHE(qwl_achs_t, Parse_Achs);
static kcache_t kc_relics = KCACHE(qwl_relics_t, Parse_Relics);
static kcache_t kc_clips[2] = { KCACHE(qwl_clips_t, Parse_Clips), KCACHE(qwl_clips_t, Parse_Clips) };

const char *const qwl_reaction_ids[QWL_REACTIONS] = { "fire", "gg", "wow", "laugh", "clap", "sad", "poo" };

// Every snapshot holding the clip, changed: its reaction set to r (-1 none).
// refetch: once the server has it, fetch them again. Under mutex.
static void Clips_React(int clip_id, int r, qbool refetch)
{
	int k, i, j;
	for (k = 0; k < 2; k++) for (i = 0; i < KCACHE_SLOTS; i++) {
		kslot_t *s = &kc_clips[k].slot[i];
		qwl_clips_t *L = (qwl_clips_t *)s->data;
		qbool held = false;
		if (!L) continue;
		for (j = 0; j < L->count; j++) {
			qwl_clip_t *c = &L->items[j];
			if (c->id != clip_id) continue;
			held = true;
			if (refetch) continue;
			if (c->mine >= 0) { c->rx[c->mine]--; c->reactions--; }
			c->mine = r;
			if (r >= 0) { c->rx[r]++; c->reactions++; }
		}
		if (held) KCache_Edited(s, refetch);
	}
}

typedef struct { int clip_id, r; } qwl_react_t;

static int React_Job(void *p)
{
	qwl_react_t q = *(qwl_react_t *)p;
	char buf[512], err[160], path[64], body[48];
	qwl_buf_t out = { buf, 0, sizeof(buf) };
	free(p);
	snprintf(path, sizeof(path), "/api/clips/%d/reaction", q.clip_id);
	if (q.r >= 0) snprintf(body, sizeof(body), "{\"emoji\":\"%s\"}", qwl_reaction_ids[q.r]);
	Request(q.r >= 0 ? "PUT" : "DELETE", path, q.r >= 0 ? body : NULL, true, &out, NULL, err, sizeof(err));
	SDL_LockMutex(mutex);
	Clips_React(q.clip_id, q.r, true);   // the server's word on it: fetched again, whatever it answered
	SDL_UnlockMutex(mutex);
	return 0;
}

void QWL_API_ClipReact(int clip_id, int r)
{
	qwl_react_t *q;
	if (clip_id <= 0 || r < -1 || r >= QWL_REACTIONS || !(q = (qwl_react_t *)malloc(sizeof(*q)))) return;
	q->clip_id = clip_id;
	q->r = r;
	SDL_LockMutex(mutex);
	Clips_React(clip_id, r, false);   // shown at once
	SDL_UnlockMutex(mutex);
	if (!Net_Submit(React_Job, q)) free(q);
}

void QWL_API_Career(const char *username, const char *mode, qwl_career_t *out)
{
	char key[96], path[256], en[128];
	snprintf(key, sizeof(key), "%s|%s", username, mode);
	snprintf(path, sizeof(path), "/api/user/%s/career?mode=%s", UrlName(en, sizeof(en), username), mode);
	KCache_Get(&kc_career, key, path, out);
}

void QWL_API_Achievements(const char *username, qwl_achs_t *out)
{
	char path[256], en[128];
	snprintf(path, sizeof(path), "/api/user/%s/achievements", UrlName(en, sizeof(en), username));
	KCache_Get(&kc_achs, username, path, out);
}

void QWL_API_Relics(const char *username, qwl_relics_t *out)
{
	char path[256], en[128];
	snprintf(path, sizeof(path), "/api/user/%s/relics", UrlName(en, sizeof(en), username));
	KCache_Get(&kc_relics, username, path, out);
}

void QWL_API_Clips(const char *username, const char *sort, const char *mode, qwl_clips_t *out)
{
	char key[96], path[256], en[128];
	if (username) {
		snprintf(key, sizeof(key), "user|%s", username);
		snprintf(path, sizeof(path), "/api/user/%s/clips?limit=%d&offset=0", UrlName(en, sizeof(en), username), QWL_CLIPS_MAX);
	}
	else {
		snprintf(key, sizeof(key), "feed|%s|%s", sort, mode);
		snprintf(path, sizeof(path), "/api/clips?limit=%d&offset=0&sort=%s%s%s", QWL_CLIPS_MAX, sort, mode[0] ? "&mode=" : "", mode);
	}
	KCache_Get(&kc_clips[username ? 0 : 1], key, path, out);
}

// ---- recent games

static void Parse_FeedClan(json_t *c, qwl_feed_clan_t *o)
{
	json_t *v;
	CopyStr(c, "name", o->name, sizeof(o->name));
	CopyStr(c, "team", o->tag, sizeof(o->tag));
	v = json_object_get(c, "topcolor");    o->topcolor = json_is_integer(v) ? (int)json_integer_value(v) : -1;
	v = json_object_get(c, "bottomcolor"); o->bottomcolor = json_is_integer(v) ? (int)json_integer_value(v) : -1;
}

static void Parse_Feed(json_t *r, void *out)
{
	qwl_feed_t *f = (qwl_feed_t *)out;
	json_t *e, *p, *s, *mp, *link;
	size_t i, j;
	f->total = JInt(r, "total");
	json_array_foreach(json_object_get(r, "items"), i, e) {
		qwl_feed_item_t *o;
		if (f->count >= QWL_FEED_MAX) break;
		o = &f->items[f->count++];
		o->id = JInt(e, "id");
		o->when = json_number_value(json_object_get(e, "received_at"));
		CopyStr(e, "mode", o->mode, sizeof(o->mode));
		CopyStr(e, "map", o->map, sizeof(o->map));
		o->duration = JInt(e, "duration");
		json_array_foreach(json_object_get(e, "players"), j, p) {
			qwl_feed_player_t *q;
			if (o->player_count >= QWL_FEED_PLAYERS) break;
			q = &o->players[o->player_count++];
			CopyStr(p, "name", q->name, sizeof(q->name));
			CopyStr(p, "username", q->username, sizeof(q->username));
			CopyStr(p, "avatar_id", q->avatar, sizeof(q->avatar));
			q->team = JInt(p, "team");
			q->frags = JInt(p, "frags");
			q->deaths = JInt(p, "deaths");
			q->elo_before = JInt(p, "elo_before");
			q->elo_after = JInt(p, "elo_after");
		}
		if ((s = json_object_get(e, "series")) && json_is_object(s)) {
			json_t *sc = json_object_get(s, "score");
			o->bestof = JInt(s, "bestof");
			o->score[0] = (int)json_integer_value(json_array_get(sc, 0));
			o->score[1] = (int)json_integer_value(json_array_get(sc, 1));
			o->winner_team = JInt(s, "winner_team");
			o->forfeit = json_is_true(json_object_get(s, "forfeit"));
			{
				char fmt[16] = "";
				CopyStr(s, "series_format", fmt, sizeof(fmt));
				o->fixed = !strcmp(fmt, "fixed");
			}
			json_array_foreach(json_object_get(s, "maps"), j, mp) {
				qwl_feed_map_t *m;
				json_t *pl = json_object_get(mp, "players"), *pp;
				size_t k;
				if (!json_array_size(pl)) continue;   // not played
				if (o->map_count >= QWL_FEED_MAPS) break;
				m = &o->maps[o->map_count++];
				CopyStr(mp, "map", m->map, sizeof(m->map));
				m->t1 = JInt(mp, "result_t1_frags");
				m->t2 = JInt(mp, "result_t2_frags");
				m->winner_team = JInt(mp, "winner_team");
				json_array_foreach(pl, k, pp) {
					qwl_feed_line_t *q;
					if (m->player_count >= QWL_FEED_PLAYERS) break;
					q = &m->players[m->player_count++];
					CopyStr(pp, "name", q->name, sizeof(q->name));
					CopyStr(pp, "username", q->username, sizeof(q->username));
					q->team = JInt(pp, "team");
					q->frags = JInt(pp, "frags");
				}
			}
		}
		if (!o->map_count) {
			// a single map (an old match, no series): one column of its own
			// players; the score is the frags per side
			qwl_feed_map_t *m = &o->maps[o->map_count++];
			int k;
			o->bestof = 0;
			o->score[0] = o->score[1] = 0;
			strlcpy(m->map, o->map, sizeof(m->map));
			for (k = 0; k < o->player_count; k++) {
				qwl_feed_line_t *q = &m->players[m->player_count++];
				strlcpy(q->name, o->players[k].name, sizeof(q->name));
				strlcpy(q->username, o->players[k].username, sizeof(q->username));
				q->team = o->players[k].team;
				q->frags = o->players[k].frags;
				if (q->team == 1) o->score[0] += q->frags;
				else if (q->team == 2) o->score[1] += q->frags;
			}
			o->winner_team = o->score[0] > o->score[1] ? 1 : o->score[1] > o->score[0] ? 2 : 0;
			m->t1 = o->score[0];
			m->t2 = o->score[1];
			m->winner_team = o->winner_team;
		}
		// the player of the match, when the series named one (team games)
		{
			json_t *pm = json_object_get(e, "player_of_match"), *rt;
			if (json_is_object(pm)) {
				o->potm = true;
				CopyStr(pm, "name", o->potm_name, sizeof(o->potm_name));
				CopyStr(pm, "username", o->potm_username, sizeof(o->potm_username));
				CopyStr(pm, "avatar_id", o->potm_avatar, sizeof(o->potm_avatar));
				CopyStr(pm, "cover_id", o->potm_cover, sizeof(o->potm_cover));
				CopyStr(pm, "frame_id", o->potm_frame, sizeof(o->potm_frame));
				o->potm_team = JInt(pm, "team");
				o->potm_frags = JInt(pm, "frags");
				o->potm_deaths = JInt(pm, "deaths");
				o->potm_damage = JInt(pm, "damage");
				o->potm_maps = JInt(pm, "maps");
				rt = json_object_get(pm, "rating");
				o->potm_rating = json_is_number(rt) ? (float)json_number_value(rt) : -1;
			}
		}
		link = json_object_get(e, "tournament");
		o->tournament = json_is_object(link);
		if (!o->tournament) link = json_object_get(e, "prac");
		o->prac = !o->tournament && json_is_object(link);
		if (json_is_object(link)) {
			json_t *c1 = json_object_get(link, "clan1"), *c2 = json_object_get(link, "clan2");
			if (o->tournament) {
				// the stage, as the web reads it: Final / Semifinal / Quarterfinal
				// counted back from the bracket's rounds, else the group round
				char st[16] = "", note[24] = "", div[32] = "";
				int round = JInt(link, "round"), rounds = JInt(link, "playoff_rounds");
				CopyStr(link, "name", o->event, sizeof(o->event));
				CopyStr(link, "stage", st, sizeof(st));
				CopyStr(link, "bracket_note", note, sizeof(note));
				CopyStr(link, "division", div, sizeof(div));
				if (!strcmp(note, "third_place")) strlcpy(o->stage, "THIRD PLACE", sizeof(o->stage));
				else if (!strcmp(st, "playoff")) {
					int back = rounds - round;
					o->final = back == 0;
					if (back == 0) strlcpy(o->stage, "FINAL", sizeof(o->stage));
					else if (back == 1) strlcpy(o->stage, "SEMIFINAL", sizeof(o->stage));
					else if (back == 2) strlcpy(o->stage, "QUARTERFINAL", sizeof(o->stage));
					else snprintf(o->stage, sizeof(o->stage), "PLAYOFFS - ROUND %d", round);
				}
				else if (round > 0) snprintf(o->stage, sizeof(o->stage), "GROUP - ROUND %d", round);
				else if (st[0]) strlcpy(o->stage, "GROUP STAGE", sizeof(o->stage));
				if (div[0] && o->stage[0]) {
					char tmp[48];
					snprintf(tmp, sizeof(tmp), "%s - %s", div, o->stage);
					strlcpy(o->stage, tmp, sizeof(o->stage));
				}
			}
			if (json_is_object(c1) && json_is_object(c2)) {
				Parse_FeedClan(c1, &o->clan[0]);
				Parse_FeedClan(c2, &o->clan[1]);
				o->clans = true;
			}
		}
	}
}

static kcache_t kc_feed = KCACHE(qwl_feed_t, Parse_Feed);

void QWL_API_Feed(const char *mode, const char *region, int offset, qwl_feed_t *out)
{
	char key[96], path[256];
	snprintf(key, sizeof(key), "%s|%s|%d", mode, region, offset);
	snprintf(path, sizeof(path), "/api/matches?limit=%d&offset=%d%s%s%s%s", QWL_FEED_MAX, offset,
	         mode[0] ? "&mode=" : "", mode, region[0] ? "&region=" : "", region);
	KCache_Get(&kc_feed, key, path, out);
}

// ---- active games

static void Parse_Lives(json_t *r, void *out)
{
	qwl_lives_t *L = (qwl_lives_t *)out;
	json_t *e, *p, *mp, *link;
	size_t i, j;
	json_array_foreach(json_object_get(r, "items"), i, e) {
		qwl_live_t *o;
		json_t *sc = json_object_get(e, "series_score"), *v;
		char fmt[16] = "";
		int t;
		if (L->count >= QWL_LIVE_MAX) break;
		o = &L->items[L->count++];
		o->id = JInt(e, "id");
		CopyStr(e, "mode", o->mode, sizeof(o->mode));
		CopyStr(e, "region", o->region, sizeof(o->region));
		CopyStr(e, "current_map", o->map, sizeof(o->map));
		CopyStr(e, "live_status", o->status, sizeof(o->status));
		o->started = json_number_value(json_object_get(e, "started_at"));
		o->live_at = json_number_value(json_object_get(e, "live_at"));
		o->bestof = JInt(e, "bestof");
		CopyStr(e, "series_format", fmt, sizeof(fmt));
		o->fixed = !strcmp(fmt, "fixed");
		o->score[0] = (int)json_integer_value(json_array_get(sc, 0));
		o->score[1] = (int)json_integer_value(json_array_get(sc, 1));
		o->map_index = JInt(e, "current_map_index");
		json_array_foreach(json_object_get(e, "maps"), j, mp) {
			if (o->map_count >= QWL_FEED_MAPS) break;
			CopyStr(mp, "map", o->maps[o->map_count], sizeof(o->maps[0]));
			t = JInt(mp, "winner_team");
			o->map_winner[o->map_count++] = t == 1 || t == 2 ? t : 0;   // indexes the sides: anything else is "not yet"
		}
		for (t = 1; t <= 2; t++) {
			json_array_foreach(json_object_get(e, t == 1 ? "team1" : "team2"), j, p) {
				qwl_live_player_t *q;
				if (o->player_count >= QWL_FEED_PLAYERS) break;
				q = &o->players[o->player_count++];
				CopyStr(p, "username", q->username, sizeof(q->username));
				CopyStr(p, "avatar_id", q->avatar, sizeof(q->avatar));
				q->team = t;
				q->elo = JInt(p, "elo");
				v = json_object_get(p, "frags");
				q->frags = json_is_integer(v) ? (int)json_integer_value(v) : -1;
			}
		}
		// the broadcast: the proxy's stream for this game, as qtvplay takes it
		if (json_is_integer(json_object_get(e, "qtv_stream_id")) && json_is_string(json_object_get(e, "qtv_host")))
			snprintf(o->qtv, sizeof(o->qtv), "%d@%s:%d", JInt(e, "qtv_stream_id"),
			         json_string_value(json_object_get(e, "qtv_host")), JInt(e, "qtv_port"));
		link = json_object_get(e, "tournament");
		o->tournament = json_is_object(link);
		if (!o->tournament) link = json_object_get(e, "prac");
		o->prac = !o->tournament && json_is_object(link);
		if (json_is_object(link)) {
			json_t *c1 = json_object_get(link, "clan1"), *c2 = json_object_get(link, "clan2");
			if (o->tournament) CopyStr(link, "name", o->event, sizeof(o->event));
			if (json_is_object(c1) && json_is_object(c2)) {
				Parse_FeedClan(c1, &o->clan[0]);
				Parse_FeedClan(c2, &o->clan[1]);
				o->clans = true;
			}
		}
	}
}

static kcache_t kc_lives = KCACHE_LIVE(qwl_lives_t, Parse_Lives, 5);

// ---- the season

static void Parse_Season(json_t *r, void *out)
{
	qwl_season_t *S = (qwl_season_t *)out;
	json_t *s = json_object_get(r, "season");
	if (!json_is_object(s)) return;   // none on
	S->number = max(0, JInt(s, "number"));
	CopyStr(s, "name", S->name, sizeof(S->name));
	S->starts_at = JNum(s, "starts_at", 0);
	S->ends_at = JNum(s, "ends_at", 0);
	if (S->ends_at <= S->starts_at) S->ends_at = 0;   // unset, or makes no sense: no end to count down to
}

static kcache_t kc_season = KCACHE_LIVE(qwl_season_t, Parse_Season, 600);

void QWL_API_Season(qwl_season_t *out)
{
	KCache_Get(&kc_season, "now", "/api/season", out);
}

void QWL_API_ActiveGames(qwl_lives_t *out)
{
	KCache_Get(&kc_lives, "live", "/api/active-games", out);
}

// ---- scheduled games

static void Parse_UpSide(json_t *s, qwl_up_side_t *o)
{
	json_t *c = json_object_get(s, "clan"), *p = json_object_get(s, "player"), *v;
	o->topcolor = o->bottomcolor = -1;
	if (json_is_object(c)) {
		CopyStr(c, "name", o->name, sizeof(o->name));
		CopyStr(c, "team", o->tag, sizeof(o->tag));
		v = json_object_get(c, "topcolor");
		o->topcolor = json_is_integer(v) ? (int)json_integer_value(v) : -1;
		v = json_object_get(c, "bottomcolor");
		o->bottomcolor = json_is_integer(v) ? (int)json_integer_value(v) : -1;
	}
	else if (json_is_object(p)) CopyStr(p, "username", o->name, sizeof(o->name));
	v = json_object_get(s, "seed");
	o->seed = json_is_integer(v) ? (int)json_integer_value(v) : 0;
}

static void Parse_Upcoming(json_t *r, void *out)
{
	qwl_upcoming_t *U = (qwl_upcoming_t *)out;
	json_t *e, *c;
	size_t i, j;
	json_array_foreach(json_object_get(r, "items"), i, e) {
		qwl_up_t *o;
		char kind[16] = "", st[16] = "", fmt[16] = "";
		if (U->count >= QWL_UP_MAX) break;
		o = &U->items[U->count++];
		CopyStr(e, "type", kind, sizeof(kind));
		CopyStr(e, "status", st, sizeof(st));
		CopyStr(e, "series_format", fmt, sizeof(fmt));
		o->kind = !strcmp(kind, "official") ? QWL_UP_OFFICIAL : !strcmp(kind, "draft") ? QWL_UP_DRAFT : QWL_UP_PRAC;
		o->status = !strcmp(st, "live") ? QWL_UP_LIVE : !strcmp(st, "finished") ? QWL_UP_PLAYED : QWL_UP_AHEAD;
		o->when = json_number_value(json_object_get(e, "scheduled_at"));
		CopyStr(e, "mode", o->mode, sizeof(o->mode));
		CopyStr(e, "region", o->region, sizeof(o->region));
		o->bestof = JInt(e, "bestof");
		o->fixed = !strcmp(fmt, "fixed");
		if (o->kind == QWL_UP_DRAFT) {
			// a draft ceremony: its captains stand in for the sides
			json_array_foreach(json_object_get(e, "captains"), j, c) {
				if (j >= 2) break;
				CopyStr(c, "username", o->side[j].name, sizeof(o->side[j].name));
				o->side[j].topcolor = -1;
			}
		}
		else {
			Parse_UpSide(json_object_get(e, "side1"), &o->side[0]);
			Parse_UpSide(json_object_get(e, "side2"), &o->side[1]);
		}
		if (o->kind != QWL_UP_PRAC) {
			json_t *tn = json_object_get(e, "tournament");
			char stage[16] = "";
			int round = JInt(e, "round");
			CopyStr(tn, "name", o->event, sizeof(o->event));
			CopyStr(e, "stage", stage, sizeof(stage));
			CopyStr(e, "division", o->division, sizeof(o->division));
			if (o->kind == QWL_UP_DRAFT) strlcpy(o->stage, "DRAFT CEREMONY", sizeof(o->stage));
			else if (!strcmp(stage, "playoff")) snprintf(o->stage, sizeof(o->stage), round > 0 ? "PLAYOFFS - ROUND %d" : "PLAYOFFS", round);
			else if (stage[0]) snprintf(o->stage, sizeof(o->stage), round > 0 ? "GROUP - ROUND %d" : "GROUP STAGE", round);
			json_array_foreach(json_object_get(e, "casters"), j, c) {
				const char *nm = json_string_value(json_object_get(c, "username"));
				if (!nm) continue;
				if (o->casters[0]) strlcat(o->casters, ", ", sizeof(o->casters));
				strlcat(o->casters, nm, sizeof(o->casters));
				if (!o->twitch[0]) {
					CopyStr(c, "twitch", o->twitch, sizeof(o->twitch));
					if (o->twitch[0]) strlcpy(o->twitch_by, nm, sizeof(o->twitch_by));
				}
			}
		}
	}
}

static kcache_t kc_upcoming = KCACHE_LIVE(qwl_upcoming_t, Parse_Upcoming, 30);

void QWL_API_Upcoming(qwl_upcoming_t *out)
{
	KCache_Get(&kc_upcoming, "all", "/api/upcoming", out);
}

// ---- notifications

static void Parse_Notifs(json_t *r, void *out)
{
	qwl_notifs_t *N = (qwl_notifs_t *)out;
	json_t *e;
	size_t i;
	json_array_foreach(json_object_get(r, "items"), i, e) {
		qwl_notif_t *o;
		json_t *d = json_object_get(e, "data"), *v;
		if (N->count >= QWL_NOTIF_MAX) break;
		o = &N->items[N->count++];
		o->id = JInt(e, "id");
		CopyStr(e, "kind", o->kind, sizeof(o->kind));
		CopyStr(e, "title", o->title, sizeof(o->title));
		CopyStr(e, "body", o->body, sizeof(o->body));
		o->read = json_is_true(json_object_get(e, "read"));
		v = json_object_get(e, "created_at");
		o->created_at = json_is_number(v) ? json_number_value(v) : 0;
		if (!json_is_object(d)) continue;
		o->match_id = JInt(d, "match_id");
		o->session_id = JInt(d, "session_id");
		CopyStr(d, "tournament_name", o->tournament, sizeof(o->tournament));
		CopyStr(d, "tournament_slug", o->tslug, sizeof(o->tslug));
		v = json_object_get(d, "scheduled_at");
		o->scheduled_at = json_is_number(v) ? json_number_value(v) : 0;
	}
}

static kcache_t kc_notifs = KCACHE_LIVE(qwl_notifs_t, Parse_Notifs, 30);

void QWL_API_Notifs(qwl_notifs_t *out)
{
	KCache_Get(&kc_notifs, "me", "/api/notifications", out);
}

// A change sent to the server whose answer nothing waits for; once it's in,
// the snapshot it changed (kc / key, when given) is fetched again.
typedef struct { char method[8], path[128], key[32]; kcache_t *kc; } fire_t;

static int Fire_Job(void *p)
{
	fire_t *f = (fire_t *)p;
	char buf[512], err[160];
	qwl_buf_t out = { buf, 0, sizeof(buf) };
	kslot_t *s;
	Request(f->method, f->path, strcmp(f->method, "POST") ? NULL : "{}", true, &out, NULL, err, sizeof(err));
	if (f->kc) {
		SDL_LockMutex(mutex);
		if ((s = KCache_Find(f->kc, f->key)) != NULL) KCache_Edited(s, true);
		SDL_UnlockMutex(mutex);
	}
	free(f);
	return 0;
}

static void Fire(const char *method, const char *path, kcache_t *kc, const char *key)
{
	fire_t *f = (fire_t *)calloc(1, sizeof(*f));
	if (!f) return;
	strlcpy(f->method, method, sizeof(f->method));
	strlcpy(f->path, path, sizeof(f->path));
	if (kc) strlcpy(f->key, key, sizeof(f->key));
	f->kc = kc;
	if (!Net_Submit(Fire_Job, f)) free(f);
}

// The bell's snapshot, changed in place: `edit` applied to it (when it's in),
// then the change sent. Under mutex: the edit.
static void Notifs_Change(void (*edit)(qwl_notifs_t *N, int id), int id, const char *method, const char *path)
{
	kslot_t *s;
	SDL_LockMutex(mutex);
	if ((s = KCache_Find(&kc_notifs, "me")) != NULL) {
		edit((qwl_notifs_t *)s->data, id);
		KCache_Edited(s, false);
	}
	SDL_UnlockMutex(mutex);
	Fire(method, path, &kc_notifs, "me");
}

static void Notifs_ReadAll(qwl_notifs_t *N, int id)
{
	int i;
	for (i = 0; i < N->count; i++) N->items[i].read = true;
}

static void Notifs_ReadOne(qwl_notifs_t *N, int id)
{
	int i;
	for (i = 0; i < N->count; i++) if (N->items[i].id == id) N->items[i].read = true;
}

static void Notifs_Drop(qwl_notifs_t *N, int id)
{
	int i;
	for (i = 0; i < N->count && N->items[i].id != id; i++) {}
	if (i == N->count) return;
	memmove(&N->items[i], &N->items[i + 1], (N->count - i - 1) * sizeof(N->items[0]));
	N->count--;
}

void QWL_API_NotifsRead(void)
{
	Notifs_Change(Notifs_ReadAll, 0, "POST", "/api/notifications/read");
}

void QWL_API_NotifRead(int id)
{
	Notifs_Change(Notifs_ReadOne, id, "POST", va("/api/notifications/%d/read", id));
}

void QWL_API_NotifDismiss(int id)
{
	Notifs_Change(Notifs_Drop, id, "DELETE", va("/api/notifications/%d", id));
}

// ---- match report

static int ItemTook(json_t *items, const char *a, const char *b)
{
	json_t *v = json_object_get(items, a);
	if (!v && b) v = json_object_get(items, b);
	if (json_is_integer(v)) return (int)json_integer_value(v);
	return JInt(v, "took");
}

static int WeaponKills(json_t *w)
{
	json_t *k = json_object_get(w, "kills");
	if (json_is_integer(k)) return (int)json_integer_value(k);
	if (json_object_get(k, "total")) return JInt(k, "total");
	return JInt(k, "enemy");
}

// One scoreboard line: the brain's row (names, rating, points) and the KTX
// report's (raw) figures.
static void ParseMrPlayer(json_t *p, json_t *raw, qwl_mr_player_t *o)
{
	json_t *st, *dmg, *items, *w, *v;
	memset(o, 0, sizeof(*o));
	CopyStr(p, "name", o->name, sizeof(o->name));
	CopyStr(p, "username", o->username, sizeof(o->username));
	CopyStr(p, "avatar_id", o->avatar, sizeof(o->avatar));
	CopyStr(p, "frame_id", o->frame, sizeof(o->frame));
	CopyStr(p, "cover_id", o->cover, sizeof(o->cover));
	o->team = JInt(p, "team");
	o->frags = JInt(p, "frags");
	o->deaths = JInt(p, "deaths");
	o->rating = JNum(p, "rating", -1);
	o->elo_before = JInt(p, "elo_before");
	o->elo_after = JInt(p, "elo_after");
	if (!raw) raw = json_object_get(p, "raw");
	if (!raw) return;
	st = json_object_get(raw, "stats"); dmg = json_object_get(raw, "dmg");
	items = json_object_get(raw, "items"); w = json_object_get(raw, "weapons");
	if ((v = json_object_get(st, "frags"))) o->frags = (int)json_integer_value(v);
	if ((v = json_object_get(st, "deaths"))) o->deaths = (int)json_integer_value(v);
	o->suicides = JInt(st, "suicides");
	o->tk = JInt(st, "tk");
	o->given = JInt(dmg, "given");
	o->taken = JInt(dmg, "taken");
	o->ew = JInt(dmg, "enemy-weapons");
	o->ya = ItemTook(items, "ya", NULL);
	o->ra = ItemTook(items, "ra", NULL);
	o->mh = ItemTook(items, "mh", "health_100");
	o->quad = ItemTook(items, "q", "quad");
	o->pent = ItemTook(items, "p", "pent");
	o->ring = ItemTook(items, "r", "ring");
	o->sg_h = JInt(json_object_get(json_object_get(w, "sg"), "acc"), "hits");
	o->sg_a = JInt(json_object_get(json_object_get(w, "sg"), "acc"), "attacks");
	o->lg_h = JInt(json_object_get(json_object_get(w, "lg"), "acc"), "hits");
	o->lg_a = JInt(json_object_get(json_object_get(w, "lg"), "acc"), "attacks");
	o->rl_t = JInt(json_object_get(json_object_get(w, "rl"), "pickups"), "taken");
	o->rl_k = WeaponKills(json_object_get(w, "rl"));
	o->rl_d = JInt(json_object_get(w, "rl"), "deaths");
}

static void Parse_MatchRep(json_t *r, void *out)
{
	qwl_matchrep_t *m = (qwl_matchrep_t *)out;
	json_t *series = json_object_get(r, "series"), *players = json_object_get(r, "players"), *raw = json_object_get(r, "raw"), *e;
	size_t i;
	int k;
	m->id = JInt(r, "id");
	m->session_id = JInt(r, "session_id");
	m->official = JInt(r, "official") != 0;
	m->test_match = JInt(r, "test_match") != 0;
	m->received_at = (double)json_integer_value(json_object_get(r, "received_at"));
	CopyStr(r, "mode", m->mode, sizeof(m->mode));
	json_array_foreach(players, i, e) {
		if (m->player_count >= QWL_MR_PLAYERS) break;
		ParseMrPlayer(e, json_array_get(json_object_get(raw, "players"), i), &m->players[m->player_count++]);
	}
	// team names: the KTX colours' names ("red", "blue") when it has them
	json_array_foreach(json_object_get(raw, "players"), i, e) {
		const char *tn = json_string_value(json_object_get(e, "team"));
		int t = i < (size_t)m->player_count ? m->players[i].team : 0;
		if (tn && t >= 1 && t <= 2 && !m->team_name[t - 1][0]) strlcpy(m->team_name[t - 1], tn, sizeof(m->team_name[0]));
	}
	{
		int t1 = 0, t2 = 0;
		for (k = 0; k < m->player_count; k++) { t1 += m->players[k].team == 1; t2 += m->players[k].team == 2; }
		m->team_mode = t1 > 1 || t2 > 1;
	}
	if (series) {
		json_t *mp;
		m->bestof = JInt(series, "bestof");
		m->score[0] = (int)json_integer_value(json_array_get(json_object_get(series, "score"), 0));
		m->score[1] = (int)json_integer_value(json_array_get(json_object_get(series, "score"), 1));
		m->winner_team = JInt(series, "winner_team");
		m->forfeit = json_is_true(json_object_get(series, "forfeit"));
		json_array_foreach(json_object_get(series, "maps"), i, mp) {
			qwl_mr_map_t *o;
			json_t *pp, *mv;
			size_t j;
			if (m->map_count >= QWL_MR_MAPS) break;
			o = &m->maps[m->map_count++];
			CopyStr(mp, "map", o->map, sizeof(o->map));
			CopyStr(mp, "hub_demo_url", o->hub_url, sizeof(o->hub_url));
			o->has_demo = json_is_string(json_object_get(mp, "hub_demo_download_url"));
			o->match_id = JInt(mp, "match_id");
			o->winner_team = JInt(mp, "winner_team");
			o->t1 = JInt(mp, "result_t1_frags");
			o->t2 = JInt(mp, "result_t2_frags");
			o->duration = JInt(mp, "duration");
			json_array_foreach(json_object_get(mp, "players"), j, pp) {
				if (o->player_count >= QWL_MR_PLAYERS) break;
				ParseMrPlayer(pp, NULL, &o->players[o->player_count++]);
			}
			mv = json_array_get(json_object_get(mp, "mvp"), 0);
			if (mv) {
				CopyStr(mv, "username", o->mvp, sizeof(o->mvp));
				if (!o->mvp[0]) CopyStr(mv, "name", o->mvp, sizeof(o->mvp));
			}
		}
		json_array_foreach(json_object_get(series, "player_of_match"), i, e) {
			int q;
			if (m->potm_count >= 4) break;
			q = m->potm_count++;
			CopyStr(e, "name", m->potm[q].name, sizeof(m->potm[q].name));
			CopyStr(e, "username", m->potm[q].username, sizeof(m->potm[q].username));
			CopyStr(e, "avatar_id", m->potm[q].avatar, sizeof(m->potm[q].avatar));
			CopyStr(e, "cover_id", m->potm[q].cover, sizeof(m->potm[q].cover));
			CopyStr(e, "frame_id", m->potm[q].frame, sizeof(m->potm[q].frame));
			m->potm[q].ra = JInt(e, "ra");
			m->potm[q].team = JInt(e, "team");
			m->potm[q].frags = JInt(e, "frags");
			m->potm[q].deaths = JInt(e, "deaths");
			m->potm[q].maps = JInt(e, "maps");
			m->potm[q].damage = JInt(e, "damage_given");
			m->potm[q].rl_kills = JInt(e, "rl_kills");
			m->potm[q].rating = JNum(e, "rating", -1);
			m->potm[q].eff = JNum(e, "efficiency", -1);
			m->potm[q].lg = JNum(e, "lg_accuracy", -1);
			{
				static const char *keys[7] = { "frags", "kd", "efficiency", "damage_given", "lg_accuracy", "rl_kills", "ra" };
				json_t *l;
				size_t li;
				int bt;
				json_array_foreach(json_object_get(e, "leads"), li, l) {
					for (bt = 0; bt < 7; bt++) if (json_is_string(l) && !strcmp(json_string_value(l), keys[bt])) m->potm[q].leads |= 1 << bt;
				}
			}
		}
	}
	else {
		// a single map: the report is the map
		qwl_mr_map_t *o = &m->maps[0];
		int a = 0, b = 0;
		m->map_count = 1;
		m->bestof = 1;
		CopyStr(r, "map", o->map, sizeof(o->map));
		CopyStr(r, "hub_demo_url", o->hub_url, sizeof(o->hub_url));
		o->has_demo = json_is_string(json_object_get(r, "hub_demo_download_url"));
		o->match_id = m->id;
		o->duration = JInt(r, "duration");
		o->player_count = m->player_count;
		memcpy(o->players, m->players, sizeof(o->players));
		for (k = 0; k < m->player_count; k++) { if (m->players[k].team == 1) a += m->players[k].frags; else b += m->players[k].frags; }
		o->t1 = a; o->t2 = b;
		o->winner_team = a > b ? 1 : b > a ? 2 : 0;
		m->score[0] = a; m->score[1] = b;
		m->winner_team = o->winner_team;
	}
}

static kcache_t kc_match = KCACHE(qwl_matchrep_t, Parse_MatchRep);

void QWL_API_MatchReport(int id, qwl_matchrep_t *out)
{
	char key[96], path[64];
	snprintf(key, sizeof(key), "match|%d", id);
	snprintf(path, sizeof(path), "/api/matches/%d", id);
	KCache_Get(&kc_match, id > 0 ? key : "", path, out);
}

// ---- tournaments

static void ParseTourn(json_t *e, qwl_tourn_t *o)
{
	memset(o, 0, sizeof(*o));
	o->id = JInt(e, "id");
	o->division_count = JInt(e, "division_count");
	o->bestof_group = JInt(e, "bestof_group");
	o->bestof_playoff = JInt(e, "bestof_playoff");
	o->team_count = JInt(e, "team_count");
	CopyStr(e, "name", o->name, sizeof(o->name));
	CopyStr(e, "slug", o->slug, sizeof(o->slug));
	CopyStr(e, "mode", o->mode, sizeof(o->mode));
	CopyStr(e, "status", o->status, sizeof(o->status));
	CopyStr(e, "region", o->region, sizeof(o->region));
	o->starts_at = (double)json_integer_value(json_object_get(e, "starts_at"));
	o->ends_at = (double)json_integer_value(json_object_get(e, "ends_at"));
	o->signup_closes_at = (double)json_integer_value(json_object_get(e, "signup_closes_at"));
}

static void ParseSide(json_t *e, qwl_tside_t *o)
{
	json_t *clan = json_object_get(e, "clan"), *pl = json_object_get(e, "player");
	memset(o, 0, sizeof(*o));
	if (!e || json_is_null(e)) return;
	o->id = JInt(e, "id");
	o->seed = JInt(e, "seed");
	o->division_id = JInt(e, "division_id");
	if (clan && !json_is_null(clan)) {
		CopyStr(clan, "name", o->name, sizeof(o->name));
		CopyStr(clan, "team", o->team, sizeof(o->team));
		CopyStr(clan, "slug", o->slug, sizeof(o->slug));
		o->topcolor = JInt(clan, "topcolor");
		o->bottomcolor = JInt(clan, "bottomcolor");
	}
	if (pl && !json_is_null(pl)) {
		CopyStr(pl, "username", o->username, sizeof(o->username));
		CopyStr(pl, "avatar_id", o->avatar, sizeof(o->avatar));
		if (!o->name[0]) strlcpy(o->name, o->username, sizeof(o->name));
	}
}

static void ParseFix(json_t *e, qwl_tfix_t *o)
{
	memset(o, 0, sizeof(*o));
	o->id = JInt(e, "id");
	o->division_id = JInt(e, "division_id");
	o->round = JInt(e, "round");
	o->bracket_slot = JInt(e, "bracket_slot");
	o->tree_id = JInt(e, "tree_id");
	o->winner = JInt(e, "winner_team_id");
	o->t1_maps = JInt(e, "t1_map_wins");
	o->t2_maps = JInt(e, "t2_map_wins");
	o->match_id = JInt(e, "match_id");
	o->session_id = JInt(e, "session_id");
	o->deadline = (double)json_integer_value(json_object_get(e, "deadline"));
	CopyStr(e, "stage", o->stage, sizeof(o->stage));
	CopyStr(e, "status", o->status, sizeof(o->status));
	ParseSide(json_object_get(e, "team1"), &o->t1);
	ParseSide(json_object_get(e, "team2"), &o->t2);
}

static void Parse_Tourns(json_t *r, void *out)
{
	qwl_tourns_t *o = (qwl_tourns_t *)out;
	json_t *e;
	size_t i;
	json_array_foreach(json_object_get(r, "items"), i, e) {
		if (o->count >= QWL_TOURN_MAX) break;
		ParseTourn(e, &o->items[o->count++]);
	}
}

static void Parse_TDetail(json_t *r, void *out)
{
	qwl_tdetail_t *o = (qwl_tdetail_t *)out;
	json_t *e, *tr;
	size_t i, k;
	ParseTourn(r, &o->t);
	json_array_foreach(json_object_get(r, "map_pool"), i, e) {
		if (o->map_count >= 8 || !json_is_string(e)) continue;
		strlcpy(o->map_pool[o->map_count++], json_string_value(e), sizeof(o->map_pool[0]));
	}
	json_array_foreach(json_object_get(r, "divisions"), i, e) {
		if (o->div_count >= QWL_TDIV_MAX) break;
		o->divs[o->div_count].id = JInt(e, "id");
		o->divs[o->div_count].ordinal = JInt(e, "ordinal");
		o->divs[o->div_count].team_count = JInt(e, "team_count");
		CopyStr(e, "name", o->divs[o->div_count].name, sizeof(o->divs[0].name));
		json_array_foreach(json_object_get(e, "playoff_trees"), k, tr) {
			o->divs[o->div_count].playoff_seeds = max(o->divs[o->div_count].playoff_seeds, JInt(tr, "seed_end"));
		}
		o->div_count++;
	}
	CopyStr(r, "rules_md", o->rules, sizeof(o->rules));
}

static void Parse_TStand(json_t *r, void *out)
{
	qwl_tstand_t *o = (qwl_tstand_t *)out;
	json_t *e;
	size_t i;
	json_array_foreach(json_object_get(r, "standings"), i, e) {
		if (o->count >= QWL_TTEAM_MAX) break;
		o->rows[o->count].rank = JInt(e, "rank");
		o->rows[o->count].wins = JInt(e, "wins");
		o->rows[o->count].losses = JInt(e, "losses");
		o->rows[o->count].map_wins = JInt(e, "map_wins");
		o->rows[o->count].map_losses = JInt(e, "map_losses");
		o->rows[o->count].played = JInt(e, "played");
		o->rows[o->count].frags_for = JInt(e, "frags_for");
		o->rows[o->count].frags_against = JInt(e, "frags_against");
		ParseSide(json_object_get(e, "team"), &o->rows[o->count].side);
		o->count++;
	}
}

static void Parse_TFixes(json_t *r, void *out)
{
	qwl_tfixes_t *o = (qwl_tfixes_t *)out;
	json_t *e;
	size_t i;
	json_array_foreach(json_object_get(r, "items"), i, e) {
		if (o->count >= QWL_TFIX_MAX) break;
		ParseFix(e, &o->items[o->count++]);
	}
}

static void Parse_TBracket(json_t *r, void *out)
{
	qwl_tbracket_t *o = (qwl_tbracket_t *)out;
	json_t *tree = json_array_get(json_object_get(r, "trees"), 0), *round, *e;
	size_t i, k;
	if (!tree) return;
	CopyStr(tree, "name", o->tree_name, sizeof(o->tree_name));
	json_array_foreach(json_object_get(tree, "rounds"), i, round) {
		if (o->rounds >= 6) break;
		json_array_foreach(round, k, e) {
			if (o->per_round[o->rounds] >= 16) break;
			ParseFix(e, &o->m[o->rounds][o->per_round[o->rounds]++]);
		}
		o->rounds++;
	}
}

static void Parse_TTeams(json_t *r, void *out)
{
	qwl_tteams_t *o = (qwl_tteams_t *)out;
	json_t *e, *p;
	size_t i, k;
	json_array_foreach(json_object_get(r, "items"), i, e) {
		if (o->count >= QWL_TTEAM_MAX) break;
		ParseSide(e, &o->teams[o->count].side);
		json_array_foreach(json_object_get(e, "roster"), k, p) {
			int n = o->teams[o->count].roster_n;
			if (n >= 8) break;
			CopyStr(p, "username", o->teams[o->count].roster[n], sizeof(o->teams[0].roster[0]));
			CopyStr(p, "avatar_id", o->teams[o->count].avatars[n], sizeof(o->teams[0].avatars[0]));
			o->teams[o->count].roster_n++;
		}
		o->count++;
	}
}

static kcache_t kc_tourns = KCACHE(qwl_tourns_t, Parse_Tourns);
static kcache_t kc_tdetail = KCACHE(qwl_tdetail_t, Parse_TDetail);
static kcache_t kc_tstand[QWL_TDIV_MAX] = { KCACHE(qwl_tstand_t, Parse_TStand), KCACHE(qwl_tstand_t, Parse_TStand),
                                            KCACHE(qwl_tstand_t, Parse_TStand), KCACHE(qwl_tstand_t, Parse_TStand) };
static kcache_t kc_tfixes = KCACHE(qwl_tfixes_t, Parse_TFixes);
static kcache_t kc_tbracket[QWL_TDIV_MAX] = { KCACHE(qwl_tbracket_t, Parse_TBracket), KCACHE(qwl_tbracket_t, Parse_TBracket),
                                              KCACHE(qwl_tbracket_t, Parse_TBracket), KCACHE(qwl_tbracket_t, Parse_TBracket) };
static kcache_t kc_tteams = KCACHE(qwl_tteams_t, Parse_TTeams);

void QWL_API_Tournaments(qwl_tourns_t *out)
{
	char path[96];
	snprintf(path, sizeof(path), "/api/tournaments?limit=%d&offset=0", QWL_TOURN_MAX);
	KCache_Get(&kc_tourns, "all", path, out);
}

void QWL_API_Tournament(const char *slug, qwl_tdetail_t *out)
{
	char path[160], en[128];
	snprintf(path, sizeof(path), "/api/tournaments/%s", UrlName(en, sizeof(en), slug));
	KCache_Get(&kc_tdetail, slug, path, out);
}

void QWL_API_TStandings(const char *slug, int division_id, qwl_tstand_t *out)
{
	char key[96], path[200], en[128];
	static int slot_div[QWL_TDIV_MAX];
	int s, free_s = 0;
	snprintf(key, sizeof(key), "%s|%d", slug, division_id);
	// a slot per division, so a page of divisions needs no refetching
	for (s = 0; s < QWL_TDIV_MAX && slot_div[s] != division_id; s++) if (!slot_div[s]) free_s = s;
	if (s == QWL_TDIV_MAX) { s = free_s; slot_div[s] = division_id; }
	snprintf(path, sizeof(path), "/api/tournaments/%s/divisions/%d/standings", UrlName(en, sizeof(en), slug), division_id);
	KCache_Get(&kc_tstand[s], key, path, out);
}

void QWL_API_TFixtures(const char *slug, qwl_tfixes_t *out)
{
	char path[200], en[128];
	snprintf(path, sizeof(path), "/api/tournaments/%s/fixtures?stage=all", UrlName(en, sizeof(en), slug));
	KCache_Get(&kc_tfixes, slug, path, out);
}

void QWL_API_TBracket(const char *slug, int division_id, qwl_tbracket_t *out)
{
	char key[96], path[200], en[128];
	static int slot_div[QWL_TDIV_MAX];
	int s, free_s = 0;
	snprintf(key, sizeof(key), "%s|%d", slug, division_id);
	for (s = 0; s < QWL_TDIV_MAX && slot_div[s] != division_id; s++) if (!slot_div[s]) free_s = s;
	if (s == QWL_TDIV_MAX) { s = free_s; slot_div[s] = division_id; }
	snprintf(path, sizeof(path), "/api/tournaments/%s/divisions/%d/bracket", UrlName(en, sizeof(en), slug), division_id);
	KCache_Get(&kc_tbracket[s], key, path, out);
}

void QWL_API_TTeams(const char *slug, qwl_tteams_t *out)
{
	char path[200], en[128];
	snprintf(path, sizeof(path), "/api/tournaments/%s/teams", UrlName(en, sizeof(en), slug));
	KCache_Get(&kc_tteams, slug, path, out);
}

// For qwl_clip.c: one GET (with the session) into buf, and a file download.
long QWL_API_Get(const char *path, char *buf, size_t cap, char *err, size_t errn)
{
	qwl_buf_t out = { buf, 0, cap };
	return Request("GET", path, NULL, true, &out, NULL, err, errn);
}

long QWL_API_Post(const char *path, char *buf, size_t cap, char *err, size_t errn)
{
	qwl_buf_t out = { buf, 0, cap };
	return Request("POST", path, "{}", true, &out, NULL, err, errn);
}

void QWL_API_Init(void)
{
	const char *env, *p;
	char fbase[256], fsess[256], fcsrf[256];

	mutex = SDL_CreateMutex();
	ShareInit();
	Net_Init();

	if ((env = getenv("QWL_API")) && env[0]) {
		strlcpy(api_base, env, sizeof(api_base));
	}
	if ((env = getenv("QWL_SESSION")) && env[0]) {
		// the launcher signed us in
		strlcpy(session, env, sizeof(session));
		if ((env = getenv("QWL_CSRF")) && env[0]) strlcpy(csrf, env, sizeof(csrf));
	}
	else if (LoadSession(fbase, sizeof(fbase), fsess, sizeof(fsess), fcsrf, sizeof(fcsrf))) {
		// an earlier run; only if it is for the host we're pointed at
		if (!getenv("QWL_API") || !strcmp(fbase, api_base)) {
			if (fbase[0]) strlcpy(api_base, fbase, sizeof(api_base));
			strlcpy(session, fsess, sizeof(session));
			strlcpy(csrf, fcsrf, sizeof(csrf));
		}
	}
	while (strlen(api_base) > 1 && api_base[strlen(api_base) - 1] == '/') {
		api_base[strlen(api_base) - 1] = '\0';
	}
	p = strstr(api_base, "://");
	strlcpy(api_host, p ? p + 3 : api_base, sizeof(api_host));

	Cmd_AddCommand("qwl_whoami", WhoAmI_f);
	Cmd_AddCommand("qwl_refresh", QWL_API_Refresh);
	Cmd_AddCommand("qwl_login", Login_f);
	Cmd_AddCommand("qwl_oauth", OAuth_f);
	Cmd_AddCommand("qwl_logout", Logout_f);

	if (session[0]) {
		if (getenv("QWL_SESSION")) SaveSession();
		QWL_API_Refresh();
	}
}

/*
QWLeague API client: HTTP. Every request goes through QWLA_Request: libcurl
over its thread's connection cache (a keep-alive connection instead of a
fresh TCP + TLS handshake each time), the session's cookie and CSRF token on it,
its answer into the caller's buffer; or, for the event stream, a response
read as it arrives (QWLA_Stream). The workers every request runs on (a pool
of NET_WORKERS, qwl_pool.c), whether the server can be reached, and the
words for a failure. The core: qwl_api.c; the rest: qwl_api_internal.h.
*/

#include "quakedef.h"
#include "version.h"
#include "qwl_update.h"
#include "qwl_api.h"
#include "qwl_api_internal.h"
#include "qwl_host.h"
#include "qwl_pool.h"

#include <jansson.h>
#include <SDL_atomic.h>
#include <SDL_mutex.h>
#include <SDL_thread.h>
#include <curl/curl.h>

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

// Picks qwl_session / qwl_csrf out of Set-Cookie headers: kept only when
// header-safe and whole (QWLA_TokenOk); anything else isn't a session.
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
	if ((eq = strchr(p, '=')) != NULL) {
		*eq = '\0';
		if (!strcmp(p, "qwl_session") && QWLA_TokenOk(eq + 1, sizeof(c->session)))   strlcpy(c->session, eq + 1, sizeof(c->session));
		else if (!strcmp(p, "qwl_csrf") && QWLA_TokenOk(eq + 1, sizeof(c->csrf))) strlcpy(c->csrf, eq + 1, sizeof(c->csrf));
	}
	QWLA_Wipe(tmp, sizeof(tmp));   // (a cookie's copy: not left on curl's thread's stack)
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
static qbool refused;     // a request with the session refused (401) since QWLA_TakeRefused last asked, guarded by mutex

// Each thread a request runs on has a connection cache, DNS cache and TLS
// session cache of its own (a libcurl share it alone uses, made on its first
// request): a request reuses its thread's open keep-alive connection instead
// of a fresh TCP + TLS handshake — the stall a first page visit used to show,
// worst over WSL's localhost relay. One share across the threads would need
// libcurl to share a connection cache between threads, which it doesn't
// support (CURLSHOPT_SHARE), so a share is never another thread's and needs
// no locks. The threads (the pools', the event stream's) live till the exit,
// their shares freed at QWLA_HttpShutdown. A share is made on its thread's
// first request, not at init (c-standard §9), as only that thread can claim
// it; the lock and the thread-local slot are made at init.
#define SHARE_THREADS 16   // threads with a share at most (the pools' 7, the event stream, the main thread ...): more get none

static SDL_TLSID    share_tls;               // a thread's share (0: none can be kept)
static SDL_mutex   *share_lock;              // guards shares, share_n
static CURLSH      *shares[SHARE_THREADS];   // every thread's, to be freed
static int          share_n;
static SDL_atomic_t share_closed;            // QWLA_HttpShutdown's: none handed out any more

// This thread's share, made on its first request; NULL: none (the request
// keeps its own caches, a fresh connection). Any thread.
static CURLSH *Share(void)
{
	CURLSH *sh;
	if (!share_tls || !share_lock || SDL_AtomicGet(&share_closed)) return NULL;
	if ((sh = (CURLSH *)SDL_TLSGet(share_tls)) != NULL) return sh;
	SDL_LockMutex(share_lock);
	if (share_n >= SHARE_THREADS) QWL_TableFull("curl shares (SHARE_THREADS)", SHARE_THREADS);
	else if ((sh = curl_share_init()) != NULL) {
		// (a kind curl won't share is only not cached past the request: no failure)
		curl_share_setopt(sh, CURLSHOPT_SHARE, CURL_LOCK_DATA_CONNECT);
		curl_share_setopt(sh, CURLSHOPT_SHARE, CURL_LOCK_DATA_DNS);
		curl_share_setopt(sh, CURLSHOPT_SHARE, CURL_LOCK_DATA_SSL_SESSION);
		if (SDL_TLSSet(share_tls, sh, NULL) == 0) shares[share_n++] = sh;
		else {
			curl_share_cleanup(sh);
			sh = NULL;
		}
	}
	SDL_UnlockMutex(share_lock);
	return sh;
}

long QWLA_Request(const char *method, const char *path, const char *json_body,
                    qbool with_session, qwla_buf_t *out, qwla_cookies_t *set,
                    char *err, size_t errn)
{
	long status;
	double started = Sys_DoubleTime();
	if (!qwla_mutex) {   // (QWL_API_Init couldn't make its lock: the API is off)
		strlcpy(err, "The client couldn't start its connection to the server.", errn);
		return -1;
	}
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
	if (with_session && status == 401) refused = true;
	SDL_UnlockMutex(qwla_mutex);
	return status;
}

qbool QWLA_TakeRefused(void)
{
	qbool was;
	SDL_LockMutex(qwla_mutex);
	was = refused;
	refused = false;
	SDL_UnlockMutex(qwla_mutex);
	return was;
}

qbool QWL_API_Offline(void)
{
	qbool off;
	SDL_LockMutex(qwla_mutex);
	off = unreached;
	SDL_UnlockMutex(qwla_mutex);
	return off || QWL_API_MockFetching() == QWL_MOCK_OFFLINE;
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

// The headers every request carries: who we are (the install's release too:
// the API refuses an old one a change, 426), what it takes (accept: a
// whole "Accept: ..." line) and, with_session, the session's cookie and CSRF
// token (only ever to qwla_base: no redirect is followed). NULL when curl
// couldn't make the list. Any thread; free with curl_slist_free_all.
static struct curl_slist *Headers(const char *accept, qbool with_session)
{
	char ua[128], client[96], cookie[640], token[320], sess[256], cs[256];
	struct curl_slist *headers = NULL, *h;

	snprintf(ua, sizeof(ua), "User-Agent: QWLeague-Client/%s", VERSION_NUMBER);
	headers = curl_slist_append(headers, ua);
	if (headers && QWL_Update_Version()[0]) {   // the install's release (a dev folder: none, never held to one)
		// (a version is [0-9A-Za-z.+~_-], the parser's rule: nothing a header can't hold)
		snprintf(client, sizeof(client), "X-QWL-Client: " QWL_UPDATE_PLATFORM "/%s", QWL_Update_Version());
		if (!curl_slist_append(headers, client)) {
			curl_slist_free_all(headers);
			return NULL;
		}
	}
	if (headers && (h = curl_slist_append(headers, accept)) != NULL) headers = h;
	else {
		curl_slist_free_all(headers);
		return NULL;
	}
	if (with_session) {
		SnapshotCookies(sess, sizeof(sess), cs, sizeof(cs));
		snprintf(cookie, sizeof(cookie), "Cookie: qwl_session=%s; qwl_csrf=%s", sess, cs);
		snprintf(token, sizeof(token), "X-CSRF-Token: %s", cs);
		if ((h = curl_slist_append(headers, cookie)) != NULL) headers = h;
		if (h && (h = curl_slist_append(headers, token)) != NULL) headers = h;
		QWLA_Wipe(sess, sizeof(sess));   // (the session: not left on the stack; curl keeps its own copy)
		QWLA_Wipe(cs, sizeof(cs));
		QWLA_Wipe(cookie, sizeof(cookie));
		QWLA_Wipe(token, sizeof(token));
		if (!h) {
			curl_slist_free_all(headers);
			return NULL;
		}
	}
	return headers;
}

// Any transfer's progress (curl's, on its worker): quitting, it's aborted.
static int QuitProgress(void *user_data, curl_off_t dltotal, curl_off_t dlnow, curl_off_t ultotal, curl_off_t ulnow)
{
	(void)user_data; (void)dltotal; (void)dlnow; (void)ultotal; (void)ulnow;
	return QWL_Pool_Quitting() ? 1 : 0;   // (1 aborts the transfer)
}

// What every request's handle has: where to, the headers, no redirect (the
// cookie never goes elsewhere), its thread's connection cache, keep-alive, no
// signals (its alarm-based DNS timeout isn't thread-safe: c-standard §14),
// and an end when quitting (QuitProgress).
static void Common(CURL *curl, const char *url, struct curl_slist *headers)
{
	curl_easy_setopt(curl, CURLOPT_URL, url);
	curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
	curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 6L);
	curl_easy_setopt(curl, CURLOPT_SHARE, Share());
	curl_easy_setopt(curl, CURLOPT_TCP_KEEPALIVE, 1L);
	curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 0L);
	curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
	curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
	curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, QuitProgress);   // (a stream sets its own, which asks too)
}

// The API's address for path into url: false, err filled, when path isn't
// one ('/' first: nothing that runs on from the host) or it wouldn't fit
// (refused, never cut: c-standard §9).
static qbool Url(const char *path, char *url, size_t n, char *err, size_t errn)
{
	int w;
	if (path[0] != '/') {
		strlcpy(err, "That request's address isn't one.", errn);
		return false;
	}
	w = snprintf(url, n, "%s%s", qwla_base, path);
	if (w >= 0 && (size_t)w < n) return true;
	strlcpy(err, "That request's address is too long.", errn);
	return false;
}

// A transfer that failed (res isn't CURLE_OK), in the player's words, into err.
static void FailWords(CURLcode res, char *err, size_t errn)
{
	if (res == CURLE_OPERATION_TIMEDOUT)
		strlcpy(err, "The server took too long to answer.", errn);
	else if (res == CURLE_COULDNT_CONNECT || res == CURLE_COULDNT_RESOLVE_HOST)
		strlcpy(err, "Couldn't reach the QWLeague server. Check your connection.", errn);
	else if (res == CURLE_GOT_NOTHING || res == CURLE_RECV_ERROR || res == CURLE_SEND_ERROR || res == CURLE_PARTIAL_FILE)
		strlcpy(err, "The connection to the server dropped.", errn);
	else if (res == CURLE_SSL_CONNECT_ERROR || res == CURLE_PEER_FAILED_VERIFICATION)
		strlcpy(err, "Couldn't make a secure connection to the server.", errn);
	else
		strlcpy(err, "Couldn't talk to the server.", errn);
}

// One blocking request (QWLA_Request's, which keeps the count): the HTTP
// status, or -1 with err filled.
static long Perform(const char *method, const char *path, const char *json_body,
                    qbool with_session, qwla_buf_t *out, qwla_cookies_t *set,
                    char *err, size_t errn)
{
	char url[512];
	struct curl_slist *headers, *h;
	CURL *curl;
	CURLcode res;
	long status = 0;

	err[0] = '\0';
	out->len = 0;
	out->buf[0] = '\0';
	if (set) {
		memset(set, 0, sizeof(*set));
	}
	if (!Url(path, url, sizeof(url), err, errn)) return -1;
	curl = curl_easy_init();
	headers = curl ? Headers("Accept: application/json", with_session) : NULL;
	if (headers && json_body) {
		if ((h = curl_slist_append(headers, "Content-Type: application/json")) != NULL) headers = h;
		else {
			curl_slist_free_all(headers);
			headers = NULL;
		}
	}
	if (!headers) {
		if (curl) curl_easy_cleanup(curl);
		strlcpy(err, "could not init curl", errn);
		return -1;
	}
	Common(curl, url, headers);
	if (json_body) curl_easy_setopt(curl, CURLOPT_POSTFIELDS, json_body);
	curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, method);
	curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteCb);
	curl_easy_setopt(curl, CURLOPT_WRITEDATA, out);
	if (set) {
		curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, HeaderCb);
		curl_easy_setopt(curl, CURLOPT_HEADERDATA, set);
	}
	curl_easy_setopt(curl, CURLOPT_TIMEOUT, 20L);

	res = curl_easy_perform(curl);
	if (res == CURLE_OK) {
		curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
		if (status == 426) QWL_Update_Required();   // an old client: a new one is out (qwl_update.c)
	}
	else if (res == CURLE_WRITE_ERROR) {   // an answer bigger than `out` holds: answered, cut short (it won't parse)
		curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
		strlcpy(err, "The server's answer was too big to read.", errn);
		if (status <= 0) status = -1;
	}
	else {
		FailWords(res, err, errn);
		status = -1;
	}
	curl_slist_free_all(headers);
	curl_easy_cleanup(curl);
	return status;
}

// ---------------------------------------------------------------------------
// a streamed response (the event stream's): read as it arrives, for as long
// as it lasts

typedef struct {
	CURL                *curl;
	const qwla_stream_t *s;
	long                 status;   // the answer's, read at its first chunk (0: none yet)
} stream_run_t;

// curl's write callback: a 200's chunks to the caller; anything else isn't
// a stream (hung up: its status says why).
static size_t StreamWrite(void *chunk, size_t size, size_t nmemb, void *user_data)
{
	stream_run_t *r = (stream_run_t *)user_data;
	size_t n = size * nmemb;
	if (!r->status) curl_easy_getinfo(r->curl, CURLINFO_RESPONSE_CODE, &r->status);
	if (r->status != 200) return 0;
	r->s->bytes((const char *)chunk, n, r->s->ctx);
	return r->s->go_on(r->s->ctx) ? n : 0;
}

// curl's progress callback, about once a second even while nothing comes: a
// nonzero return hangs up.
static int StreamProgress(void *user_data, curl_off_t dltotal, curl_off_t dlnow, curl_off_t ultotal, curl_off_t ulnow)
{
	stream_run_t *r = (stream_run_t *)user_data;
	(void)dltotal; (void)dlnow; (void)ultotal; (void)ulnow;
	return (!QWL_Pool_Quitting() && r->s->go_on(r->s->ctx)) ? 0 : 1;
}

long QWLA_Stream(const char *path, const qwla_stream_t *s, char *err, size_t errn)
{
	char url[512];
	struct curl_slist *headers;
	stream_run_t r = { NULL, s, 0 };
	CURLcode res;
	long status = 0;

	err[0] = '\0';
	if (!Url(path, url, sizeof(url), err, errn)) return -1;
	r.curl = curl_easy_init();
	headers = r.curl ? Headers("Accept: text/event-stream", true) : NULL;
	if (!headers) {
		if (r.curl) curl_easy_cleanup(r.curl);
		strlcpy(err, "could not init curl", errn);
		return -1;
	}
	Common(r.curl, url, headers);
	curl_easy_setopt(r.curl, CURLOPT_HTTPGET, 1L);
	curl_easy_setopt(r.curl, CURLOPT_WRITEFUNCTION, StreamWrite);
	curl_easy_setopt(r.curl, CURLOPT_WRITEDATA, &r);
	curl_easy_setopt(r.curl, CURLOPT_NOPROGRESS, 0L);
	curl_easy_setopt(r.curl, CURLOPT_XFERINFOFUNCTION, StreamProgress);
	curl_easy_setopt(r.curl, CURLOPT_XFERINFODATA, &r);
	curl_easy_setopt(r.curl, CURLOPT_LOW_SPEED_LIMIT, 1L);   // (no CURLOPT_TIMEOUT: a stream lasts; going quiet is what ends a dead one)
	curl_easy_setopt(r.curl, CURLOPT_LOW_SPEED_TIME, s->stall_sec);

	res = curl_easy_perform(r.curl);
	curl_easy_getinfo(r.curl, CURLINFO_RESPONSE_CODE, &status);
	if (status <= 0) {   // (never answered)
		if (res == CURLE_OK) strlcpy(err, "The server answered nothing.", errn);
		else FailWords(res, err, errn);
		status = -1;
	}
	else if (res == CURLE_OPERATION_TIMEDOUT) strlcpy(err, "The connection went quiet.", errn);
	else if (res != CURLE_OK && res != CURLE_WRITE_ERROR && res != CURLE_ABORTED_BY_CALLBACK) FailWords(res, err, errn);
	curl_slist_free_all(headers);
	curl_easy_cleanup(r.curl);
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

// FastAPI's {"detail": "..."} when there is one (a 5xx's is the server's
// insides, not for the player, but for a 503's: those are the API's own word
// to them, as "Matchmaking is temporarily paused."; one from in front of it
// isn't JSON), else QWL_API_FailText's.
void QWLA_Error(long status, const char *body, char *err, size_t errn)
{
	json_error_t jerr;
	json_t *root = status < 500 || status == 503 ? json_loads(body, 0, &jerr) : NULL, *d;
	if (root && json_is_string(d = json_object_get(root, "detail"))) {
		QWLA_CopyText(json_string_value(d), err, errn);   // (cut, if it must be, between characters)
	}
	else {
		QWL_API_FailText(status, "", err, errn);
	}
	if (root) json_decref(root);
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

void QWLA_HttpInit(void)
{
	// (no lock or no thread-local slot: no shares, each request with caches of its own)
	if (!share_lock && (share_lock = SDL_CreateMutex()) != NULL) share_tls = SDL_TLSCreate();
	Net_Init();
}

qbool QWLA_HttpDrain(Uint32 until)
{
	return QWL_Pool_Drain(&net, until);
}

void QWLA_HttpShutdown(void)
{
	int i;
	SDL_AtomicSet(&share_closed, 1);
	if (!share_lock) return;
	SDL_LockMutex(share_lock);
	for (i = 0; i < share_n; i++) curl_share_cleanup(shares[i]);
	share_n = 0;
	SDL_UnlockMutex(share_lock);
}

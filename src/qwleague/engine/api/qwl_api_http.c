/*
QWLeague API client: HTTP. Every request goes through QWLA_Request: libcurl
over one shared connection cache (a keep-alive connection instead of a fresh
TCP + TLS handshake each time), the session's cookie and CSRF token on it,
its answer into the caller's buffer. The workers every request runs on (a
pool of NET_WORKERS, qwl_pool.c), whether the server can be reached, and the
words for a failure. The core: qwl_api.c; the rest: qwl_api_internal.h.
*/

#include "quakedef.h"
#include "version.h"
#include "qwl_api.h"
#include "qwl_api_internal.h"
#include "qwl_pool.h"

#include <jansson.h>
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
	if (!(eq = strchr(p, '='))) {
		return n;
	}
	*eq = '\0';
	if (!strcmp(p, "qwl_session") && QWLA_TokenOk(eq + 1, sizeof(c->session)))   strlcpy(c->session, eq + 1, sizeof(c->session));
	else if (!strcmp(p, "qwl_csrf") && QWLA_TokenOk(eq + 1, sizeof(c->csrf))) strlcpy(c->csrf, eq + 1, sizeof(c->csrf));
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

// The share, each kind of data in it only once its lock is made (one whose
// lock couldn't be isn't shared: each request keeps its own); none at all
// when curl can't make one. Main thread, at init.
static void ShareInit(void)
{
	static const curl_lock_data kinds[] = { CURL_LOCK_DATA_CONNECT, CURL_LOCK_DATA_DNS, CURL_LOCK_DATA_SSL_SESSION };
	size_t i;
	if (share || !(share = curl_share_init())) return;
	curl_share_setopt(share, CURLSHOPT_LOCKFUNC, ShareLock);
	curl_share_setopt(share, CURLSHOPT_UNLOCKFUNC, ShareUnlock);
	for (i = 0; i < sizeof(kinds) / sizeof(kinds[0]); i++) {
		if ((share_locks[kinds[i]] = SDL_CreateMutex()) != NULL) curl_share_setopt(share, CURLSHOPT_SHARE, kinds[i]);
	}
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
	SDL_UnlockMutex(qwla_mutex);
	return status;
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
	curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);       // (its alarm-based DNS timeout isn't thread-safe: c-standard §14)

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
	ShareInit();
	Net_Init();
}

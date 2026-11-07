/*
QWLeague API client: who am I, the password sign-in, the Google / Discord
browser hand-off, logout, and the sign-in console commands. The client's shape and
the shared machinery: qwl_api_internal.h.
*/

#include "quakedef.h"
#include "net.h"
#include "qwl_api.h"
#include "qwl_api_internal.h"
#include "qwl_pool.h"
#include "qwl_sha256.h"

#include <SDL_atomic.h>

#include <stdint.h>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#include <bcrypt.h>
#else
#include <fcntl.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#define QWL_OAUTH_WAIT 300.0   // seconds the browser gets

static SDL_atomic_t oauth_cancel;   // QWL_API_CancelOAuth's; cleared as a sign-in is asked for

// A string of raw Quake charset bytes (ingame_nick: each a code point 0-255,
// so UTF-8 on the wire) back to the bytes; anything past 255 dropped.
static void CopyBytes(json_t *root, const char *key, char *dst, size_t n)
{
	const unsigned char *s = (const unsigned char *)json_string_value(json_object_get(root, key));
	size_t i = 0;
	while (s && *s && i + 1 < n) {
		unsigned int c = *s++;
		if (c >= 0xc0 && c < 0xe0 && (*s & 0xc0) == 0x80) c = ((c & 0x1f) << 6) | (*s++ & 0x3f);
		else if (c >= 0x80) {   // longer, or stray: not one of the 256
			while ((*s & 0xc0) == 0x80) s++;
			continue;
		}
		if (c > 0 && c < 256) dst[i++] = (char)c;
	}
	dst[i] = '\0';
}

// ...and the bytes as that string, UTF-8, for json_string.
static void BytesUTF8(const char *bytes, char *dst, size_t n)
{
	size_t i = 0;
	for (; *bytes && i + 2 < n; bytes++) {
		unsigned char c = (unsigned char)*bytes;
		if (c < 0x80) dst[i++] = (char)c;
		else {
			dst[i++] = (char)(0xc0 | (c >> 6));
			dst[i++] = (char)(0x80 | (c & 0x3f));
		}
	}
	dst[i] = '\0';
}

// The UserSession payload (/api/me, /api/login, the exchange) -> qwl_me_t.
qbool QWLA_ParseMe(const char *body, qwl_me_t *out)
{
	json_error_t jerr;
	json_t *root = json_loads(body, 0, &jerr);
	if (!root || !json_is_string(json_object_get(root, "username"))) {
		if (root) json_decref(root);
		return false;
	}
	memset(out, 0, sizeof(*out));
	QWLA_CopyStr(root, "username", out->username, sizeof(out->username));
	QWLA_CopyStr(root, "country", out->country, sizeof(out->country));
	QWLA_CopyStr(root, "avatar_id", out->avatar_id, sizeof(out->avatar_id));
	QWLA_CopyStr(root, "cover_id", out->cover_id, sizeof(out->cover_id));
	QWLA_CopyStr(root, "frame_id", out->frame_id, sizeof(out->frame_id));
	QWLA_CopyStr(root, "title_id", out->title_id, sizeof(out->title_id));
	CopyBytes(root, "ingame_nick", out->nick, sizeof(out->nick));
	out->elo = (int)json_integer_value(json_object_get(root, "elo"));
	out->career_wins = (int)json_integer_value(json_object_get(root, "career_wins"));
	out->is_admin = json_is_true(json_object_get(root, "is_admin"));
	out->state = QWL_ME_READY;
	json_decref(root);
	return true;
}

// ---------------------------------------------------------------------------
// the in-game name: set like the website's settings page does

static qwl_nick_t nick_result;   // qwla_mutex...
static int        nick_sess;     // ...and the account it's for (qwla_session_gen)

typedef struct { int sess; char nick[sizeof(((qwl_me_t *)0)->nick)]; } nick_args_t;

static int SetNick_Job(void *p)
{
	static const char *const keep[] = { "country", "bio", "twitch", "qw_wiki" };   // the profile's other fields
	nick_args_t *a = (nick_args_t *)p;
	char *buf = (char *)Q_malloc(QWLA_RESP_MAX), *text = NULL, err[160], utf[96];
	qwla_buf_t got = { buf, 0, QWLA_RESP_MAX }, saved = { buf, 0, QWLA_RESP_MAX };
	long status = QWLA_Request("GET", "/api/me", NULL, true, &got, NULL, err, sizeof(err));
	json_t *me = status == 200 ? json_loads(buf, 0, NULL) : NULL, *body;
	qwl_me_t parsed;
	qbool ok = false;
	int i;

	if (me) {   // the rest as the server has it now, exactly: a copy kept here could be stale, or cut short
		body = json_object();
		for (i = 0; i < (int)(sizeof(keep) / sizeof(*keep)); i++) {
			json_t *v = json_object_get(me, keep[i]);
			json_object_set_new(body, keep[i], v ? json_incref(v) : json_null());
		}
		BytesUTF8(a->nick, utf, sizeof(utf));
		json_object_set_new(body, "ingame_nick", utf[0] ? json_string(utf) : json_null());
		text = json_dumps(body, JSON_COMPACT);
		json_decref(body);
		json_decref(me);
	}
	if (text) {
		status = QWLA_Request("POST", "/api/me/profile", text, true, &saved, NULL, err, sizeof(err));
		ok = status == 200 && QWLA_ParseMe(buf, &parsed);
	}
	SDL_LockMutex(qwla_mutex);
	if (a->sess == qwla_session_gen) {   // (signed out, or in as someone else, meanwhile: not theirs)
		if (ok) {
			nick_result.state = QWL_NICK_SAVED;
			nick_result.error[0] = '\0';
			strlcpy(qwla_me.nick, parsed.nick, sizeof(qwla_me.nick));   // the rest of what's held stands (the answer has less of it)
		}
		else {
			nick_result.state = QWL_NICK_FAILED;
			if (status > 0 && status != 200) QWLA_Error(status, buf, nick_result.error, sizeof(nick_result.error));
			else strlcpy(nick_result.error, status > 0 ? "bad response from the server" : err, sizeof(nick_result.error));
		}
	}
	SDL_UnlockMutex(qwla_mutex);
	free(text);
	Q_free(buf);
	free(a);
	return 0;
}

void QWL_API_SetNick(const char *nick)
{
	nick_args_t *a = (nick_args_t *)malloc(sizeof(*a));
	SDL_LockMutex(qwla_mutex);
	if (!a || (nick_result.state == QWL_NICK_BUSY && nick_sess == qwla_session_gen)) {   // (this account's save on its way)
		SDL_UnlockMutex(qwla_mutex);
		free(a);
		return;
	}
	a->sess = nick_sess = qwla_session_gen;
	nick_result.state = QWL_NICK_BUSY;
	nick_result.error[0] = '\0';
	SDL_UnlockMutex(qwla_mutex);
	strlcpy(a->nick, nick, sizeof(a->nick));
	if (!QWLA_Submit(SetNick_Job, a)) {
		free(a);
		SDL_LockMutex(qwla_mutex);
		nick_result.state = QWL_NICK_FAILED;
		strlcpy(nick_result.error, "Busy - try again.", sizeof(nick_result.error));
		SDL_UnlockMutex(qwla_mutex);
	}
}

qwl_nick_t QWL_API_NickResult(void)
{
	qwl_nick_t r;
	SDL_LockMutex(qwla_mutex);
	r = nick_result;
	if (nick_sess != qwla_session_gen) memset(&r, 0, sizeof(r));   // the last account's: none
	SDL_UnlockMutex(qwla_mutex);
	return r;
}

// What a sign-in or sign-out job has to say on the console: kept (under
// qwla_mutex) for the main thread's QWLA_AuthFrame to print, since a worker
// never prints.
static char auth_say[96];

static void AuthSay(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void AuthSay(const char *fmt, ...)
{
	va_list ap;
	SDL_LockMutex(qwla_mutex);
	va_start(ap, fmt);
	vsnprintf(auth_say, sizeof(auth_say), fmt, ap);
	va_end(ap);
	SDL_UnlockMutex(qwla_mutex);
}

void QWLA_AuthFrame(void)
{
	char say[sizeof(auth_say)];
	SDL_LockMutex(qwla_mutex);
	strlcpy(say, auth_say, sizeof(say));
	auth_say[0] = '\0';
	SDL_UnlockMutex(qwla_mutex);
	if (say[0]) Com_Printf("%s\n", say);
}

static void SetAuth(qwl_auth_state_t state, const char *provider, const char *error)
{
	SDL_LockMutex(qwla_mutex);
	qwla_auth.state = state;
	strlcpy(qwla_auth.provider, provider ? provider : "", sizeof(qwla_auth.provider));
	strlcpy(qwla_auth.error, error ? error : "", sizeof(qwla_auth.error));
	SDL_UnlockMutex(qwla_mutex);
}

static void ClearSession(void)
{
	SDL_LockMutex(qwla_mutex);
	QWLA_SessionChanged();
	qwla_session[0] = qwla_csrf[0] = '\0';
	memset(&qwla_me, 0, sizeof(qwla_me));
	SDL_UnlockMutex(qwla_mutex);
	QWLA_DeleteSession();
}

// A sign-in response: adopt its cookies and payload, persist.
static qbool AdoptSignIn(long status, const char *body, const qwla_cookies_t *set, char *err, size_t errn)
{
	qwl_me_t parsed;
	if (status != 200) {
		QWLA_Error(status, body, err, errn);
		return false;
	}
	if (!set->session[0] || !set->csrf[0]) {
		strlcpy(err, "the server did not return a session", errn);
		return false;
	}
	if (!QWLA_ParseMe(body, &parsed)) {
		strlcpy(err, "bad response from the server", errn);
		return false;
	}
	SDL_LockMutex(qwla_mutex);
	QWLA_SessionChanged();
	strlcpy(qwla_session, set->session, sizeof(qwla_session));
	strlcpy(qwla_csrf, set->csrf, sizeof(qwla_csrf));
	qwla_me = parsed;
	SDL_UnlockMutex(qwla_mutex);
	QWLA_SaveSession();
	AuthSay("QWLeague: signed in as %s", parsed.username);
	return true;
}

static double me_at = -1000;   // /api/me last answered or failed (qwla_mutex)

// args: the qwla_session_gen it was asked for under.
static int Me_Job(void *args)
{
	static char buf[QWLA_RESP_MAX]; // one fetch at a time (see fetching)
	qwla_buf_t out = { buf, 0, sizeof(buf) };
	char err[160];
	qwl_me_t result;
	long status;
	int gen = (int)(intptr_t)args;
	qbool stale;

	memset(&result, 0, sizeof(result));
	status = QWLA_Request("GET", "/api/me", NULL, true, &out, NULL, err, sizeof(err));
	if (status == 200 && QWLA_ParseMe(buf, &result)) {
		// ok
	}
	else if (status == 401) {
		result.state = QWL_ME_NONE;
		QWL_API_FailText(status, "", result.error, sizeof(result.error));
	}
	else {
		result.state = QWL_ME_FAILED;
		result.retrying = status <= 0 || status >= 500 || status == 408 || status == 429;   // passing; a 403 isn't
		if (status > 0) QWLA_Error(status, buf, result.error, sizeof(result.error));
		else strlcpy(result.error, err, sizeof(result.error));
	}

	SDL_LockMutex(qwla_mutex);
	qwla_fetching = false;
	me_at = Sys_DoubleTime();
	stale = gen != qwla_session_gen;   // signed in or out meanwhile: this answer is the old session's
	if (!stale) {
		qwla_me = result;
		if (result.state == QWL_ME_NONE) {   // expired: no one's signed in now
			qwla_session[0] = qwla_csrf[0] = '\0';
			QWLA_SessionChanged();
		}
	}
	SDL_UnlockMutex(qwla_mutex);
	if (!stale && result.state == QWL_ME_NONE) {
		QWLA_DeleteSession();
	}
	return 0;
}

// Who's signed in. A saved session the server couldn't check for a passing
// reason (down, unreachable: `retrying`) is checked again at the retry pace,
// quietly: it stays FAILED, saying why, until an answer comes.
qwl_me_t QWL_API_Me(void)
{
	qwl_me_t snap;
	SDL_LockMutex(qwla_mutex);
	if (qwla_me.state == QWL_ME_FAILED && qwla_me.retrying && qwla_session[0] && !qwla_fetching && QWLA_Due(me_at, false, 0)
	    && QWLA_Submit(Me_Job, (void *)(intptr_t)qwla_session_gen))
		qwla_fetching = true;
	snap = qwla_me;
	SDL_UnlockMutex(qwla_mutex);
	return snap;
}

void QWL_API_Refresh(void)
{
	if (!QWL_API_HasSession()) {
		return;
	}
	SDL_LockMutex(qwla_mutex);
	if (!qwla_fetching) {
		if (QWLA_Submit(Me_Job, (void *)(intptr_t)qwla_session_gen)) {
			qwla_fetching = true;
			qwla_me.state = QWL_ME_LOADING;
		}
		else {   // no worker free: said so, and asked again at the retry pace
			qwla_me.state = QWL_ME_FAILED;
			qwla_me.retrying = true;
			strlcpy(qwla_me.error, "The client is busy. Trying again in a moment.", sizeof(qwla_me.error));
			me_at = Sys_DoubleTime();
		}
	}
	SDL_UnlockMutex(qwla_mutex);
}

// ---------------------------------------------------------------------------
// password login

typedef struct { char identifier[256]; char password[256]; } login_args_t;

static int Login_Job(void *p)
{
	login_args_t *a = (login_args_t *)p;
	static char buf[QWLA_RESP_MAX];
	qwla_buf_t out = { buf, 0, sizeof(buf) };
	qwla_cookies_t set;
	char err[160];
	json_t *o;
	char *body;
	long status;

	o = json_pack("{ss ss}", "identifier", a->identifier, "password", a->password);
	body = o ? json_dumps(o, JSON_COMPACT) : NULL;
	if (o) {   // the password's copy in it wiped too (jansson's own buffer: it has no call for that)
		json_t *pw = json_object_get(o, "password");
		if (json_is_string(pw)) memset((char *)json_string_value(pw), 0, json_string_length(pw));
		json_decref(o);
	}
	memset(a, 0, sizeof(*a));
	free(a);
	if (!body) {
		SetAuth(QWL_AUTH_IDLE, NULL, "the client is out of memory, try again");
		return 0;
	}

	status = QWLA_Request("POST", "/api/login", body, false, &out, &set, err, sizeof(err));
	memset(body, 0, strlen(body));   // never leave a password lying in freed memory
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
	if (QWL_API_Auth().state != QWL_AUTH_IDLE) {
		return;
	}
	if (!(a = (login_args_t *)calloc(1, sizeof(*a)))) {
		SetAuth(QWL_AUTH_IDLE, NULL, "the client is out of memory, try again");
		return;
	}
	strlcpy(a->identifier, identifier, sizeof(a->identifier));
	strlcpy(a->password, password, sizeof(a->password));
	SetAuth(QWL_AUTH_BUSY, NULL, NULL);
	if (!QWL_Jobs_Run(Login_Job, a)) {
		memset(a, 0, sizeof(*a));   // never leave a password lying in freed memory
		free(a);
		SetAuth(QWL_AUTH_IDLE, NULL, "the client is busy, try again");
	}
}

// ---------------------------------------------------------------------------
// browser hand-off (Google / Discord)

// The URL comes from the server (a caster's channel...): it's handed over as
// one argument, never through a shell that would read it as a command.
static void OpenURL(const char *url)
{
#ifdef _WIN32
	ShellExecuteA(NULL, "open", url, NULL, NULL, SW_SHOWNORMAL);
#else
#ifdef __APPLE__
	const char *opener = "open";
#else
	const char *opener = "xdg-open";
#endif
	// run by a grandchild: the child leaves at once and is reaped here, the
	// opener is init's to reap (no zombie, no wait on the browser)
	pid_t pid = fork();
	if (pid == 0) {
		if (fork() == 0) {
			int fd = open("/dev/null", O_RDWR);
			if (fd >= 0) {
				dup2(fd, STDOUT_FILENO);
				dup2(fd, STDERR_FILENO);
			}
			execlp(opener, opener, url, (char *)NULL);
			_exit(127);
		}
		_exit(0);
	}
	if (pid > 0) waitpid(pid, NULL, 0);   // (it failing: nothing to do; the UI shows the timeout)
#endif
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

// ---------------------------------------------------------------------------
// the sign-in's two secrets (RFC 8252's loopback, with RFC 7636's PKCE): a
// state the callback must carry back (a code pushed at our port by anyone
// else, for their own account, isn't taken), and a verifier whose hash the
// login names and the exchange must show (a code read off the browser's
// address bar is worthless without it). The API's side: the qwleague repo's
// backend/api/app/services/client_auth.py.

#define QWL_OAUTH_SECRET 32   // bytes of randomness in each: 43 base64url characters

static qbool RandomBytes(unsigned char *out, size_t n)
{
#ifdef _WIN32
	return BCRYPT_SUCCESS(BCryptGenRandom(NULL, out, (ULONG)n, BCRYPT_USE_SYSTEM_PREFERRED_RNG));
#else
	FILE *f = fopen("/dev/urandom", "rb");
	qbool ok = f && fread(out, 1, n, f) == n;
	if (f) fclose(f);
	return ok;
#endif
}

// A fresh secret, as base64url (out: at least QWL_OAUTH_SECRET * 4 / 3 + 2).
static qbool NewSecret(char *out)
{
	unsigned char raw[QWL_OAUTH_SECRET];
	qbool ok = RandomBytes(raw, sizeof(raw));
	if (ok) QWL_B64Url(raw, sizeof(raw), out);
	memset(raw, 0, sizeof(raw));
	return ok;
}

// Equal, in a time that doesn't say how much of it matched.
static qbool SameSecret(const char *a, const char *b)
{
	size_t i, n = strlen(a);
	unsigned char d = n != strlen(b);
	for (i = 0; i < n && b[i]; i++) d |= (unsigned char)(a[i] ^ b[i]);
	return !d;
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
	while (Sys_DoubleTime() < deadline && !SDL_AtomicGet(&oauth_cancel)) {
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
Serve the loopback listener until the browser lands on /callback with our
state. Returns true with `code` set, or false with `err` set (empty err =
cancelled). A callback without our state isn't this sign-in's (a page
somewhere pushing its own code at the port): it's turned away and the wait
goes on.
*/
static qbool ServeCallback(socket_t listener, const char *provider, const char *state, char *code, size_t cn, char *err, size_t en)
{
	double deadline = Sys_DoubleTime() + QWL_OAUTH_WAIT;
	char req[8192], ecode[64], got[64];
	char *path, *query;

	err[0] = code[0] = '\0';
	for (;;) {
		socket_t c;
		int n, total = 0;

		if (!WaitReadable(listener, deadline)) {
			if (!SDL_AtomicGet(&oauth_cancel)) strlcpy(err, "sign-in timed out - please try again", en);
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
		QWLA_RequestTarget(req, &path, &query);
		if (strcmp(path, "/callback")) {
			SendPage(c, "404 Not Found", "Not found.", "");
			closesocket(c);
			continue;
		}
		if (!query || !QWLA_QueryGet(query, "state", got, sizeof(got)) || !SameSecret(got, state)) {
			SendPage(c, "400 Bad Request", "Not this sign-in.", "This page wasn't opened by your QWLeague client's sign-in.");
			closesocket(c);
			continue;
		}
		if (QWLA_QueryGet(query, "code", code, cn) && code[0]) {
			SendPage(c, "200 OK", "You're signed in.", "You can close this tab and head back to the game.");
			closesocket(c);
			return true;
		}
		if (!QWLA_QueryGet(query, "error", ecode, sizeof(ecode))) strlcpy(ecode, "unknown", sizeof(ecode));
		DescribeOAuthError(ecode, provider, err, en);
		SendPage(c, "200 OK", "Sign-in didn't complete.", err);
		closesocket(c);
		return false;
	}
}

static int OAuth_Job(void *p)
{
	char provider[16];
	static char buf[QWLA_RESP_MAX];
	qwla_buf_t out = { buf, 0, sizeof(buf) };
	qwla_cookies_t set;
	char err[160], code[128], url[512];
	char state[QWL_OAUTH_SECRET * 2], verifier[QWL_OAUTH_SECRET * 2], challenge[QWL_OAUTH_SECRET * 2];
	unsigned char digest[32];
	struct sockaddr_in addr;
	socklen_t alen = sizeof(addr);
	socket_t listener;
	json_t *o;
	char *body;
	long status;

	strlcpy(provider, (const char *)p, sizeof(provider));
	free(p);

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

	if (!NewSecret(state) || !NewSecret(verifier)) {
		closesocket(listener);
		SetAuth(QWL_AUTH_IDLE, NULL, "the client couldn't make the sign-in's secrets");
		return 0;
	}
	QWL_Sha256((const unsigned char *)verifier, strlen(verifier), digest);
	QWL_B64Url(digest, sizeof(digest), challenge);
	snprintf(url, sizeof(url), "%s/api/auth/%s/login?client=%d&state=%s&challenge=%s",
	         qwla_base, provider, (int)ntohs(addr.sin_port), state, challenge);
	SetAuth(QWL_AUTH_BROWSER, provider, NULL);
	OpenURL(url);

	if (!ServeCallback(listener, provider, state, code, sizeof(code), err, sizeof(err))) {
		closesocket(listener);
		memset(verifier, 0, sizeof(verifier));
		SetAuth(QWL_AUTH_IDLE, NULL, err[0] ? err : NULL);
		return 0;
	}
	closesocket(listener);

	SetAuth(QWL_AUTH_BUSY, NULL, NULL);
	o = json_pack("{ssss}", "code", code, "verifier", verifier);
	body = o ? json_dumps(o, JSON_COMPACT) : NULL;
	json_decref(o);
	memset(verifier, 0, sizeof(verifier));
	if (!body) {
		SetAuth(QWL_AUTH_IDLE, NULL, "the client is out of memory, try again");
		return 0;
	}
	status = QWLA_Request("POST", "/api/auth/client/exchange", body, false, &out, &set, err, sizeof(err));
	memset(body, 0, strlen(body));   // (it carries the verifier)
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
	char *arg;

	if (QWL_API_Auth().state != QWL_AUTH_IDLE) {
		return;
	}
	if (strcmp(provider, "google") && strcmp(provider, "discord")) {
		return;
	}
	if (!(arg = strdup(provider))) {
		SetAuth(QWL_AUTH_IDLE, NULL, "the client is out of memory, try again");
		return;
	}
	SetAuth(QWL_AUTH_BUSY, provider, NULL);
	SDL_AtomicSet(&oauth_cancel, 0);   // (a cancel from before this one isn't its)
	if (!QWL_Jobs_Run(OAuth_Job, arg)) {
		free(arg);
		SetAuth(QWL_AUTH_IDLE, NULL, "the client is busy, try again");
	}
}

void QWL_API_OpenSite(const char *path)
{
	OpenURL(va("%s%s", qwla_base, path));
}

void QWL_API_OpenURL(const char *url)
{
	if (!strncmp(url, "https://", 8) || !strncmp(url, "http://", 7)) OpenURL(url);
}

void QWL_API_CancelOAuth(void)
{
	SDL_AtomicSet(&oauth_cancel, 1);
}

// ---------------------------------------------------------------------------
// logout

static int Logout_Job(void *p)
{
	static char buf[QWLA_RESP_MAX];
	qwla_buf_t out = { buf, 0, sizeof(buf) };
	char err[160];

	QWLA_Request("POST", "/api/logout", "{}", true, &out, NULL, err, sizeof(err));
	ClearSession();
	SetAuth(QWL_AUTH_IDLE, NULL, NULL);
	AuthSay("QWLeague: signed out");
	return 0;
}

void QWL_API_Logout(void)
{
	if (!QWL_API_HasSession() || QWL_API_Auth().state != QWL_AUTH_IDLE) {
		return;
	}
	SetAuth(QWL_AUTH_BUSY, NULL, NULL);
	if (!QWLA_Submit(Logout_Job, NULL)) {
		ClearSession();
		SetAuth(QWL_AUTH_IDLE, NULL, NULL);
	}
}

// ---------------------------------------------------------------------------
static void WhoAmI_f(void)
{
	qwl_me_t m = QWL_API_Me();
	if (!QWL_API_HasSession()) {
		Com_Printf("QWLeague: not signed in (%s)\n", qwla_host);
		return;
	}
	switch (m.state) {
		case QWL_ME_LOADING: Com_Printf("QWLeague: signing in to %s...\n", qwla_host); break;
		case QWL_ME_READY:   Com_Printf("QWLeague: %s (%d pts%s) @ %s\n", m.username, m.elo,
		                                m.is_admin ? ", admin" : "", qwla_host); break;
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

void QWLA_AuthCommands(void)
{
	Cmd_AddCommand("qwl_whoami", WhoAmI_f);
	Cmd_AddCommand("qwl_refresh", QWL_API_Refresh);
	Cmd_AddCommand("qwl_login", Login_f);
	Cmd_AddCommand("qwl_oauth", OAuth_f);
	Cmd_AddCommand("qwl_logout", Logout_f);
}

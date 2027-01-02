/*
QWLeague API client: who am I, your league name, the password sign-in, the
Google / Discord browser hand-off, logout, and the sign-in console commands. The client's shape and
the shared machinery: qwl_api_internal.h.
*/

#include "quakedef.h"
#include "net.h"
#include "qwl_api.h"
#include "qwl_api_internal.h"
#include "qwl_host.h"
#include "qwl_pool.h"
#include "qwl_sha256.h"

#include <SDL_atomic.h>

#include <stdint.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <bcrypt.h>
#else
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <spawn.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
extern char **environ;   // (posix_spawnp's: the opener gets ours; no header declares it)
#endif

#define QWL_OAUTH_WAIT 300.0   // seconds the browser gets
#define OAUTH_HEAD_WAIT 5.0    // seconds a callback connection gets to send its whole request head

static SDL_atomic_t oauth_cancel;   // QWL_API_CancelOAuth's; cleared as a sign-in is asked for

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
	QWLA_Wipe(qwla_session, sizeof(qwla_session));   // (all of it: not only its first byte)
	QWLA_Wipe(qwla_csrf, sizeof(qwla_csrf));
	memset(&qwla_me, 0, sizeof(qwla_me));
	SDL_UnlockMutex(qwla_mutex);
	if (!QWLA_DeleteSession())
		AuthSay("&cf00qwl&r: signed out, but the saved session couldn't be deleted: delete qwleague_session.* by hand");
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
	if (QWLA_SaveSession()) AuthSay("QWLeague: signed in as %s", parsed.username);
	else AuthSay("&cf00qwl&r: signed in as %s, but the session couldn't be saved: you'll sign in again next start", parsed.username);
	return true;
}

static double me_at = -1000;   // /api/me last answered or failed (qwla_mutex)

// args: the qwla_session_gen it was asked for under.
static int Me_Job(void *args)
{
	static char buf[QWLA_RESP_MAX];   // (one at a time: qwla_fetching)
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
			QWLA_Wipe(qwla_session, sizeof(qwla_session));
			QWLA_Wipe(qwla_csrf, sizeof(qwla_csrf));
			QWLA_SessionChanged();
		}
	}
	SDL_UnlockMutex(qwla_mutex);
	if (!stale && result.state == QWL_ME_NONE && !QWLA_DeleteSession()) {
		AuthSay("&cf00qwl&r: the session's over, but its saved copy couldn't be deleted: delete qwleague_session.* by hand");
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

typedef struct { char identifier[512]; char password[512]; } login_args_t;   // (twice a field's 255: Login_Utf8's widest)

// Bytes as the code points 0-255 in UTF-8, each past ASCII its two-byte
// form: Latin-1 text, or raw Quake bytes as the API carries them. dst: n
// holds 2 * strlen(src) + 1 (shorter: cut at a whole character).
static void Bytes_Utf8(const char *src, char *dst, size_t n)
{
	size_t o = 0;
	for (; *src && o + 2 < n; src++) {
		unsigned char c = (unsigned char)*src;
		if (c < 0x80) dst[o++] = (char)c;
		else {
			dst[o++] = (char)(0xC0 | c >> 6);
			dst[o++] = (char)(0x80 | (c & 0x3F));
		}
	}
	dst[o] = '\0';
}

// A field as the server takes it, UTF-8: as given when it is, else read as
// Latin-1 (a Western code page's bytes, what Windows pastes: CF_TEXT).
// dst: n holds 2 * strlen(src) + 1.
static void Login_Utf8(const char *src, char *dst, size_t n)
{
	json_t *t = json_string(src);   // (NULL: not UTF-8)
	if (t) {
		QWLA_Wipe((char *)json_string_value(t), json_string_length(t));   // (a password's copy: wiped as every one is)
		json_decref(t);
		strlcpy(dst, src, n);
		return;
	}
	Bytes_Utf8(src, dst, n);
}

static int Login_Job(void *p)
{
	login_args_t *a = (login_args_t *)p;
	static char buf[QWLA_RESP_MAX];   // (one sign-in job at a time: qwla_auth.state, not IDLE while one runs)
	qwla_buf_t out = { buf, 0, sizeof(buf) };
	qwla_cookies_t set;
	char err[160];
	json_t *o;
	char *body;
	long status;
	qbool ok;

	o = json_pack("{ss ss}", "identifier", a->identifier, "password", a->password);
	body = o ? json_dumps(o, JSON_COMPACT) : NULL;
	if (o) {   // the password's copy in it wiped too (jansson's own buffer: it has no call for that)
		json_t *pw = json_object_get(o, "password");
		if (json_is_string(pw)) QWLA_Wipe((char *)json_string_value(pw), json_string_length(pw));
		json_decref(o);
	}
	QWLA_Wipe(a, sizeof(*a));
	free(a);
	if (!body) {
		SetAuth(QWL_AUTH_IDLE, NULL, "the client is out of memory, try again");
		return 0;
	}

	status = QWLA_Request("POST", "/api/login", body, false, &out, &set, err, sizeof(err));
	QWLA_Wipe(body, strlen(body));   // never leave a password lying in freed memory
	free(body);
	ok = status >= 0 && AdoptSignIn(status, buf, &set, err, sizeof(err));
	QWLA_Wipe(&set, sizeof(set));   // (the session's cookies: adopted, or not, not left on the stack)
	SetAuth(QWL_AUTH_IDLE, NULL, ok ? NULL : err);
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
	Login_Utf8(identifier, a->identifier, sizeof(a->identifier));   // (pasted accents: a code page's bytes, which the server can't take)
	Login_Utf8(password, a->password, sizeof(a->password));
	SetAuth(QWL_AUTH_BUSY, NULL, NULL);
	if (!QWL_Jobs_Run(Login_Job, a)) {
		QWLA_Wipe(a, sizeof(*a));   // never leave a password lying in freed memory
		free(a);
		SetAuth(QWL_AUTH_IDLE, NULL, "the client is busy, try again");
	}
}

// ---------------------------------------------------------------------------
// your league name (ingame_nick, saved with POST /api/me/profile)

static void Nick_Done(void);
static long Nick_Ready(qwla_act_t *a, qwla_buf_t *buf, char *err, size_t errn);
static qwla_actq_t nick_q = { .done = Nick_Done, .ready = Nick_Ready };
static char nick_prev[sizeof(qwla_me.nick)];   // the name before the save on its way (qwla_mutex)
static int  nick_err_gen, nick_sess;           // nick_q's error_gen then, and the account it's for (qwla_mutex)

// After each answer: one refused puts the name back. Under qwla_mutex.
static void Nick_Done(void)
{
	if (nick_q.out.error_gen == nick_err_gen) return;
	nick_err_gen = nick_q.out.error_gen;
	if (nick_sess == qwla_session_gen) strlcpy(qwla_me.nick, nick_prev, sizeof(qwla_me.nick));
}

// The name's body with the rest of your profile, read just before it's sent:
// an API that takes a save as the whole profile clears what it leaves out.
// Not read: not sent. A worker's.
static long Nick_Ready(qwla_act_t *a, qwla_buf_t *buf, char *err, size_t errn)
{
	long status = QWLA_Request("GET", "/api/me", NULL, true, buf, NULL, err, errn);
	char *whole;
	if (status != 200) return status;
	if (!(whole = QWLA_ProfileBody(buf->buf, a->body))) {
		strlcpy(err, "The name couldn't be saved. Try again.", errn);
		return -1;
	}
	free(a->body);
	a->body = whole;
	return 200;
}

void QWL_API_SetNick(const char *nick)
{
	char utf8[2 * QWL_NICK_MAX + 1], *body;
	size_t len = strlen(nick);
	int gen;
	if (len > QWL_NICK_MAX) {
		QWLA_ActRefuse(&nick_q, va("A league name is %d characters at most.", QWL_NICK_MAX));
		return;
	}
	if (QWLA_ActOutcome(&nick_q).busy) {   // one at a time: a second's put-back would be the first's name
		QWLA_ActRefuse(&nick_q, "Your last name change is still on its way. Try again.");
		return;
	}
	Bytes_Utf8(nick, utf8, sizeof(utf8));
	body = QWLA_Body(len ? json_pack("{s:s}", "ingame_nick", utf8) : json_pack("{s:n}", "ingame_nick"));   // (none: cleared)
	if (!body) {
		QWLA_ActRefuse(&nick_q, "The name couldn't be sent. Try again.");
		return;
	}
	gen = QWLA_ActOutcome(&nick_q).error_gen;   // (this account's: a last account's is reset first)
	SDL_LockMutex(qwla_mutex);
	strlcpy(nick_prev, qwla_me.nick, sizeof(nick_prev));
	strlcpy(qwla_me.nick, nick, sizeof(qwla_me.nick));   // at once: put back if it's refused (Nick_Done)
	nick_err_gen = gen;
	nick_sess = qwla_session_gen;
	SDL_UnlockMutex(qwla_mutex);
	if (QWLA_Act(&nick_q, "POST", "/api/me/profile", body)) return;
	SDL_LockMutex(qwla_mutex);   // not sent (signed out, no worker): as it was
	strlcpy(qwla_me.nick, nick_prev, sizeof(qwla_me.nick));
	nick_err_gen = nick_q.out.error_gen;
	SDL_UnlockMutex(qwla_mutex);
}

qwl_outcome_t QWL_API_NickOutcome(void)
{
	return QWLA_ActOutcome(&nick_q);
}

// ---------------------------------------------------------------------------
// browser hand-off (Google / Discord)

#ifndef _WIN32
// The browser openers started and not yet reaped: their pids, 0 a free slot,
// claimed and freed by compare-and-swap (any thread: the sign-in's worker, a
// page's link on the main thread). Never waited on: an xdg-open may stay till
// the browser it started closes.
#define OPENERS 8
static SDL_atomic_t openers[OPENERS];

// The openers that have finished, reaped (each slot taken, as -pid, by the
// thread that reaps it, so no two wait on one).
static void ReapOpeners(void)
{
	int i, pid;
	for (i = 0; i < OPENERS; i++) {
		pid = SDL_AtomicGet(&openers[i]);
		if (pid <= 0 || !SDL_AtomicCAS(&openers[i], pid, -pid)) continue;
		SDL_AtomicSet(&openers[i], waitpid(pid, NULL, WNOHANG) == 0 ? pid : 0);   // (still running: kept)
	}
}

// pid kept for ReapOpeners; the table full, left unreaped till the client quits.
static void KeepOpener(pid_t pid)
{
	int i;
	for (i = 0; i < OPENERS; i++) {
		if (SDL_AtomicCAS(&openers[i], 0, (int)pid)) return;
	}
	QWL_TableFull("browser openers (OPENERS)", OPENERS);
}
#endif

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
	// spawned, not forked (we may be on a worker: c-standard §14), its output
	// to /dev/null, and left to run: reaped later (ReapOpeners), never waited
	// for. Our own descriptors are close-on-exec (the listener's set so).
	char *argv[3];
	posix_spawn_file_actions_t fa;
	pid_t pid;
	ReapOpeners();
	argv[0] = (char *)opener;
	argv[1] = (char *)url;   // (posix_spawnp's argv isn't const; it isn't written)
	argv[2] = NULL;
	if (posix_spawn_file_actions_init(&fa) != 0) return;
	posix_spawn_file_actions_addopen(&fa, STDOUT_FILENO, "/dev/null", O_WRONLY, 0);
	posix_spawn_file_actions_addopen(&fa, STDERR_FILENO, "/dev/null", O_WRONLY, 0);
	if (posix_spawnp(&pid, opener, &fa, NULL, argv, environ) == 0) KeepOpener(pid);   // (failing: nothing to do; the UI shows the timeout)
	posix_spawn_file_actions_destroy(&fa);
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

qbool QWLA_RandomBytes(unsigned char *out, size_t n)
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
	qbool ok = QWLA_RandomBytes(raw, sizeof(raw));
	if (ok) QWL_B64Url(raw, sizeof(raw), out);
	QWLA_Wipe(raw, sizeof(raw));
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

static const char PAGE_FMT[] =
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

// All n bytes of p down socket c, however many sends it takes (c-standard
// §14); false when the browser went (what it was told doesn't matter then).
static qbool SendAll(socket_t c, const char *p, int n)
{
#ifdef _WIN32
	const int flags = 0;
#else
	const int flags = MSG_NOSIGNAL;   // (a browser gone: no SIGPIPE)
#endif
	while (n > 0) {
		int sent = send(c, p, n, flags);
		if (sent <= 0) {
#ifdef _WIN32
			if (sent < 0 && WSAGetLastError() == WSAEINTR) continue;
#else
			if (sent < 0 && errno == EINTR) continue;
#endif
			return false;
		}
		p += sent;
		n -= sent;
	}
	return true;
}

// A page the browser's left on: its head, then the page (the server's
// words, cut to fit). Either failing: the browser went; nothing to do.
static void SendPage(socket_t c, const char *status, const char *title, const char *text)
{
	char body[2048], head[256];
	int blen = snprintf(body, sizeof(body), PAGE_FMT, title, text), hlen;
	blen = blen < 0 ? 0 : min(blen, (int)sizeof(body) - 1);
	hlen = snprintf(head, sizeof(head),
	                "HTTP/1.1 %s\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: %d\r\n"
	                "Cache-Control: no-store\r\nConnection: close\r\n\r\n", status, blen);
	if (hlen <= 0 || hlen >= (int)sizeof(head)) return;
	if (SendAll(c, head, hlen)) SendAll(c, body, blen);
}

#define WAIT_SLICE_MS 250   // the wait looks at the deadline and a cancel this often

// Wait for a socket to become readable; false on timeout, cancel or quit. (poll
// on POSIX: select can't take a descriptor past FD_SETSIZE.)
static qbool WaitReadable(socket_t s, double deadline)
{
	while (Sys_DoubleTime() < deadline && !SDL_AtomicGet(&oauth_cancel) && !QWL_Pool_Quitting()) {
#ifdef _WIN32
		fd_set fds;
		struct timeval tv = { 0, WAIT_SLICE_MS * 1000 };
		FD_ZERO(&fds);
		FD_SET(s, &fds);
		if (select((int)s + 1, &fds, NULL, NULL, &tv) > 0) return true;
#else
		struct pollfd pfd;
		pfd.fd = s;
		pfd.events = POLLIN;
		pfd.revents = 0;
		if (poll(&pfd, 1, WAIT_SLICE_MS) > 0) return true;
#endif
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
		double head_by;

		if (!WaitReadable(listener, deadline)) {
			if (!SDL_AtomicGet(&oauth_cancel)) strlcpy(err, "sign-in timed out - please try again", en);
			return false;
		}
		c = accept(listener, NULL, NULL);
		if (c == INVALID_SOCKET) {
			continue;
		}
		// read the request head: OAUTH_HEAD_WAIT for all of it (a trickle can't hold the wait past its deadline)
		head_by = min(deadline, Sys_DoubleTime() + OAUTH_HEAD_WAIT);
		while (total < (int)sizeof(req) - 1 && WaitReadable(c, head_by)) {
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
			QWLA_Wipe(req, sizeof(req));   // (the code's in it)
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
	static char buf[QWLA_RESP_MAX];   // (one sign-in job at a time: qwla_auth.state, not IDLE while one runs)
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
	qbool ok;

	strlcpy(provider, (const char *)p, sizeof(provider));
	free(p);

	listener = socket(AF_INET, SOCK_STREAM, 0);
#ifndef _WIN32
	if (listener != INVALID_SOCKET) fcntl(listener, F_SETFD, FD_CLOEXEC);   // (never the browser opener's: OpenURL)
#endif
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
		QWLA_Wipe(verifier, sizeof(verifier));
		SetAuth(QWL_AUTH_IDLE, NULL, err[0] ? err : NULL);
		return 0;
	}
	closesocket(listener);

	SetAuth(QWL_AUTH_BUSY, NULL, NULL);
	o = json_pack("{ssss}", "code", code, "verifier", verifier);
	body = o ? json_dumps(o, JSON_COMPACT) : NULL;
	if (o) {   // their copies in it wiped too (jansson's own buffers, as the password's are)
		json_t *c = json_object_get(o, "code"), *v = json_object_get(o, "verifier");
		if (json_is_string(c)) QWLA_Wipe((char *)json_string_value(c), json_string_length(c));
		if (json_is_string(v)) QWLA_Wipe((char *)json_string_value(v), json_string_length(v));
	}
	json_decref(o);
	QWLA_Wipe(verifier, sizeof(verifier));
	QWLA_Wipe(code, sizeof(code));   // (the browser's one-time code: as good as the session till exchanged)
	if (!body) {
		SetAuth(QWL_AUTH_IDLE, NULL, "the client is out of memory, try again");
		return 0;
	}
	status = QWLA_Request("POST", "/api/auth/client/exchange", body, false, &out, &set, err, sizeof(err));
	QWLA_Wipe(body, strlen(body));   // (it carries the verifier)
	free(body);
	ok = status >= 0 && AdoptSignIn(status, buf, &set, err, sizeof(err));
	QWLA_Wipe(&set, sizeof(set));   // (the session's cookies: adopted, or not, not left on the stack)
	SetAuth(QWL_AUTH_IDLE, NULL, ok ? NULL : err);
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
	if (path[0] != '/') return;   // (a path on the site: nothing that runs on from its host)
	OpenURL(va("%s%s", qwla_base, path));
}

void QWL_API_OpenURL(const char *url)
{
	if (!strncmp(url, "https://", 8)) OpenURL(url);   // (https only: c-standard §12)
}

void QWL_API_OpenDiscord(const char *channel)
{
	const char *link = va(QWLA_DISCORD_LINK "%s", channel);
	char ids[QWL_DISCORD_LEN];
	if (QWLA_DiscordChannel(link, ids, sizeof(ids))) OpenURL(link);
}

void QWL_API_CancelOAuth(void)
{
	SDL_AtomicSet(&oauth_cancel, 1);
}

// ---------------------------------------------------------------------------
// logout

static int Logout_Job(void *p)
{
	static char buf[QWLA_RESP_MAX];   // (one sign-in job at a time: qwla_auth.state, not IDLE while one runs)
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

// qwl_login <email> <password>  — console twin of the start screen's form;
// the dev build's alone (the console's history file keeps what's typed, the
// password with it)
#ifdef QWL_HOT
static void Login_f(void)
{
	if (Cmd_Argc() < 3) {
		Com_Printf("qwl_login <email> <password>\n");
		return;
	}
	QWL_API_Login(Cmd_Argv(1), Cmd_Argv(2));
}
#endif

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
#ifdef QWL_HOT
	Cmd_AddCommand("qwl_login", Login_f);
#endif
	Cmd_AddCommand("qwl_oauth", OAuth_f);
	Cmd_AddCommand("qwl_logout", Logout_f);
}

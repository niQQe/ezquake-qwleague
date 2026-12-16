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
  - the saved file  <basedir>/qwleague_session.bin  from an earlier run:
    on Windows sealed with DPAPI (CryptProtectData), so only the Windows
    user who saved it, on that PC, can open it (a copy of the game folder
    carries nothing usable); elsewhere qwleague_session.json, owner-only
  - a sign-in made here (qwl_api_auth.c)

Here: the session file, the preferences file, who's signed in, and
QWL_API_Init. Beside it: HTTP and the worker threads every request runs on
(qwl_api_http.c), the keyed snapshot cache most reads go through
(qwl_api_cache.c), the JSON helpers every parser uses (qwl_api_json.c), URL
text (qwl_api_url.c). Nothing in the API client writes game state.
*/

#include "quakedef.h"
#include "version.h"
#include "net.h"
#include "qwl_api.h"
#include "qwl_api_internal.h"
#include "qwl_host.h"
#include "qwl_pool.h"

#include <jansson.h>
#include <SDL_mutex.h>
#include <SDL_thread.h>
#include <curl/curl.h>
#include <errno.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <wincrypt.h>
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#define QWL_API_DEFAULT  "https://dev.qwleague.com"   // dev till the launch (2027-01-01): prod's then (CI refuses a prod release without)
#ifdef _WIN32
#define QWL_SESSION_FILE "qwleague_session.bin"    // DPAPI-sealed: this Windows user's, on this PC, only
#define QWL_SESSION_OLD  "qwleague_session.json"   // an earlier build's, in the clear: read once, sealed, deleted
#else
#define QWL_SESSION_FILE "qwleague_session.json"   // owner-only (0600)
#endif
#define QWL_SESSION_MAX  16384                     // bytes a session file has at most (it's a few hundred)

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

void QWLA_Wipe(void *p, size_t n)
{
#ifdef _WIN32
	SecureZeroMemory(p, n);
#else
	explicit_bzero(p, n);
#endif
}

// ---------------------------------------------------------------------------
// session file

// The session file's paths: set once by QWL_API_Init, before the workers
// start (com_basedir is the engine's: no worker reads it), read-only after
// (any thread); "" when they wouldn't fit (none saved, none read).
static char session_path[MAX_OSPATH];
#ifdef _WIN32
static char session_old[MAX_OSPATH];   // QWL_SESSION_OLD's
#endif

// What a session file holds (a local's: wiped before it goes).
typedef struct { char base[256], sess[256], csrf[256]; } saved_session_t;

// path made for writing, owner-only on POSIX (it may hold the session), and
// never through a link planted at it; NULL when it can't be.
static FILE *OpenPrivate(const char *path)
{
#ifdef _WIN32
	return fopen(path, "wb");
#else
	int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC | O_NOFOLLOW, 0600);
	FILE *f = NULL;
	if (fd < 0) return NULL;
	// (one there already keeps its own mode through O_CREAT's: owner-only now too)
	if (fchmod(fd, 0600) != 0 || !(f = fdopen(fd, "wb"))) close(fd);
	return f;
#endif
}

// n bytes into path, whole or not at all (c-standard §14): written to a .tmp
// beside it, flushed to the disk, then moved over it, so a crash leaves the
// old file, never half of the new. False when it couldn't be (the old file
// stays). Any thread.
static qbool WriteWhole(const char *path, const void *data, size_t n)
{
	char tmp[MAX_OSPATH];
	qbool ok;
	FILE *f;
	if (snprintf(tmp, sizeof(tmp), "%s.tmp", path) >= (int)sizeof(tmp) || !(f = OpenPrivate(tmp))) return false;
	ok = fwrite(data, 1, n, f) == n && QWL_Host_FlushFile(f);
	ok = fclose(f) == 0 && ok;
	ok = ok && QWL_Host_ReplaceFile(tmp, path);
	if (!ok) remove(tmp);
	return ok;
}

// <basedir>/name (false: the path wouldn't fit, refused rather than cut,
// out ""). Main thread (com_basedir).
static qbool BasePath(char *out, size_t n, const char *name)
{
	if (snprintf(out, n, "%s/%s", com_basedir, name) < (int)n) return true;
	out[0] = '\0';
	return false;
}

// The file at path not there now: deleted, or never was ("": none). Any thread.
static qbool Gone(const char *path)
{
	return !path[0] || remove(path) == 0 || errno == ENOENT;
}

// The session's JSON text into path: on Windows sealed for this user first
// (DPAPI; the sealed bytes freed with LocalFree). False: it couldn't be.
static qbool WriteSession(const char *path, const char *text)
{
#ifdef _WIN32
	DATA_BLOB in, out;
	qbool ok;
	in.pbData = (BYTE *)text;
	in.cbData = (DWORD)strlen(text);   // (a few hundred bytes: QWL_SESSION_MAX)
	if (!CryptProtectData(&in, L"QWLeague session", NULL, NULL, NULL, CRYPTPROTECT_UI_FORBIDDEN, &out)) return false;
	ok = WriteWhole(path, out.pbData, out.cbData);
	LocalFree(out.pbData);
	return ok;
#else
	return WriteWhole(path, text, strlen(text));
#endif
}

qbool QWLA_SaveSession(void)
{
	json_t *o;
	char *text;
	qbool ok;

	if (!session_path[0]) return false;
	SDL_LockMutex(qwla_mutex);
	o = json_pack("{ss ss ss}", "base", qwla_base, "session", qwla_session, "csrf", qwla_csrf);
	SDL_UnlockMutex(qwla_mutex);
	text = o ? json_dumps(o, JSON_COMPACT) : NULL;
	json_decref(o);
	if (!text) return false;
	ok = strlen(text) < QWL_SESSION_MAX && WriteSession(session_path, text);
	QWLA_Wipe(text, strlen(text));   // (the session: not left in freed memory)
	free(text);
#ifdef _WIN32
	if (ok) Gone(session_old);   // an earlier build's in the clear (not gone: QWL_API_Init says, next start)
#endif
	return ok;
}

qbool QWLA_DeleteSession(void)
{
	qbool gone = Gone(session_path);
#ifdef _WIN32
	gone = Gone(session_old) && gone;   // (an earlier build's, if still there)
#endif
	return gone;
}

// The file an earlier build kept in the clear still there once its session's
// sealed (QWLA_SaveSession deletes it): said, to delete by hand. Main thread.
static void Session_OldLeft(void)
{
#ifdef _WIN32
	FILE *f;
	if (!session_old[0] || !(f = fopen(session_old, "rb"))) return;
	fclose(f);
	Com_Printf("&cf00qwl&r: couldn't delete the old %s: delete it by hand (it holds your session in the clear)\n", QWL_SESSION_OLD);
#endif
}

// The string at key into dst whole: false when it's missing, not a string or
// too long for dst (never cut short).
static qbool WholeStr(json_t *o, const char *key, char *dst, size_t n)
{
	json_t *v = json_object_get(o, key);
	dst[0] = '\0';
	if (!json_is_string(v) || json_string_length(v) >= n) return false;
	strlcpy(dst, json_string_value(v), n);
	return true;
}

// The file at path whole, binary, into buf (at most n bytes): its length;
// -1 when there's none; -2 when it can't be read or is bigger than n.
static long ReadWhole(const char *path, char *buf, size_t n)
{
	FILE *f = fopen(path, "rb");
	size_t got;
	qbool all;
	if (!f) return -1;
	got = fread(buf, 1, n, f);
	all = got < n && feof(f) && !ferror(f);
	fclose(f);   // (read only: nothing to lose)
	return all ? (long)got : -2;
}

static char session_raw[QWL_SESSION_MAX];   // a session file's bytes as read (QWL_API_Init's, once, main thread)

// A session file in the clear as JSON (POSIX's; on Windows an earlier
// build's). NULL with *present false: there's none; with *present true: it
// can't be read.
static json_t *ReadClear(const char *path, qbool *present)
{
	long n = ReadWhole(path, session_raw, sizeof(session_raw));
	json_t *o;
	json_error_t err;
	*present = n != -1;
	if (n < 0) return NULL;
	o = json_loadb(session_raw, (size_t)n, 0, &err);
	QWLA_Wipe(session_raw, (size_t)n);
	return o;
}

#ifdef _WIN32
// ...a sealed one unsealed (DPAPI): NULL with *present true as well when it
// isn't this Windows user's, on this PC.
static json_t *ReadSealed(const char *path, qbool *present)
{
	long n = ReadWhole(path, session_raw, sizeof(session_raw));
	DATA_BLOB in, out;
	json_t *o;
	json_error_t err;
	*present = n != -1;
	if (n < 0) return NULL;
	in.pbData = (BYTE *)session_raw;
	in.cbData = (DWORD)n;   // (at most QWL_SESSION_MAX)
	if (!CryptUnprotectData(&in, NULL, NULL, NULL, NULL, CRYPTPROTECT_UI_FORBIDDEN, &out)) return NULL;
	o = json_loadb((const char *)out.pbData, out.cbData, 0, &err);
	QWLA_Wipe(out.pbData, out.cbData);
	LocalFree(out.pbData);
	return o;
}
#else
// ...(no DPAPI: the file's in the clear, owner-only instead)
static json_t *ReadSealed(const char *path, qbool *present)
{
	return ReadClear(path, present);
}
#endif

// A session file's JSON (o, taken over; NULL: none read) into *out, validated
// as network input is (a file anyone can edit): an API base the session may
// go to (QWLA_BaseOk) and two header-safe tokens. False when it isn't; said
// once when the file was there (name).
static qbool SessionFrom(json_t *o, qbool present, const char *name, saved_session_t *out)
{
	qbool ok = o && WholeStr(o, "base", out->base, sizeof(out->base)) && WholeStr(o, "session", out->sess, sizeof(out->sess))
	           && WholeStr(o, "csrf", out->csrf, sizeof(out->csrf)) && QWLA_BaseOk(out->base)
	           && QWLA_TokenOk(out->sess, sizeof(out->sess)) && QWLA_TokenOk(out->csrf, sizeof(out->csrf));
	json_decref(o);
	if (ok) return true;
	QWLA_Wipe(out, sizeof(*out));
	if (present) Com_Printf("&cf00qwl&r: %s isn't a session this client can use: ignored, sign in again\n", name);
	return false;
}

// The session saved by an earlier run: the file, else (Windows) the one an
// earlier build kept in the clear (*old set: it's to be sealed and deleted once
// taken). False: none to use.
static qbool LoadSession(saved_session_t *out, qbool *old)
{
	qbool present;
	json_t *o;
	*old = false;
	if (session_path[0]) {
		o = ReadSealed(session_path, &present);   // (apart from SessionFrom: it sets present, which that reads)
		if (SessionFrom(o, present, QWL_SESSION_FILE, out)) return true;
	}
#ifdef _WIN32
	if (session_old[0]) {
		o = ReadClear(session_old, &present);
		*old = SessionFrom(o, present, QWL_SESSION_OLD, out);
		return *old;
	}
#endif
	return false;
}

// ---------------------------------------------------------------------------
// preferences file: <basedir>/qwleague_prefs.json, the client's own choices
// kept across runs (string values by key; the main thread's only). Read once
// at start (QWL_API_Init), not from a frame.

#define QWL_PREFS_FILE "qwleague_prefs.json"
static json_t *prefs;

static void PrefsLoad(void)
{
	char path[MAX_OSPATH];
	json_error_t err;
	if (!BasePath(path, sizeof(path), QWL_PREFS_FILE) || !(prefs = json_load_file(path, 0, &err)) || !json_is_object(prefs)) {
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
	text = json_dumps(prefs, JSON_INDENT(2));
	if (!text || !BasePath(path, sizeof(path), QWL_PREFS_FILE) || !WriteWhole(path, text, strlen(text)))
		Com_Printf("&cf00qwl&r: couldn't save %s: this choice lasts till the client closes\n", QWL_PREFS_FILE);
	free(text);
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

// The environment's variable `name` out of it (a process we start doesn't
// inherit the session). Only at init, before the workers start.
static void Env_Forget(const char *name)
{
#ifdef _WIN32
	_putenv_s(name, "");   // (an empty value removes it)
#else
	unsetenv(name);
#endif
}

// A base URL without its trailing '/'s (one left alone: "/").
static void Base_Trim(char *base)
{
	size_t n = strlen(base);
	while (n > 1 && base[n - 1] == '/') base[--n] = '\0';
}

// The API base from QWL_API when it's one the session may go to (QWLA_BaseOk),
// else the default, said.
static void Base_FromEnv(void)
{
	const char *env = getenv("QWL_API");
	if (!env || !env[0]) return;
	if (strlen(env) < sizeof(qwla_base) && QWLA_BaseOk(env)) {
		strlcpy(qwla_base, env, sizeof(qwla_base));
		return;
	}
	Com_Printf("&cf00qwl&r: QWL_API isn't an https address (or a local dev one): using %s\n", QWL_API_DEFAULT);
}

// The session the launcher signed us in with (QWL_SESSION, QWL_CSRF), when
// both are header-safe tokens; else none, said. Both leave the environment.
static qbool Session_FromEnv(void)
{
	const char *sess = getenv("QWL_SESSION"), *cs = getenv("QWL_CSRF");
	qbool ok = false;
	if (sess && sess[0]) {
		ok = QWLA_TokenOk(sess, sizeof(qwla_session)) && cs && QWLA_TokenOk(cs, sizeof(qwla_csrf));
		if (ok) {
			strlcpy(qwla_session, sess, sizeof(qwla_session));
			strlcpy(qwla_csrf, cs, sizeof(qwla_csrf));
		}
		else Com_Printf("&cf00qwl&r: QWL_SESSION / QWL_CSRF aren't a session this client can use: ignored\n");
	}
	Env_Forget("QWL_SESSION");
	Env_Forget("QWL_CSRF");
	return ok;
}

void QWL_API_Init(void)
{
	const char *p;
	saved_session_t saved;
	qbool from_env, old = false, seal_old = false;

	// the environment read (and the session's taken out of it), and the session
	// file's paths made, before any worker starts
	BasePath(session_path, sizeof(session_path), QWL_SESSION_FILE);
#ifdef _WIN32
	BasePath(session_old, sizeof(session_old), QWL_SESSION_OLD);
#endif
	Base_FromEnv();
	Base_Trim(qwla_base);
	from_env = Session_FromEnv();
	if (!from_env && LoadSession(&saved, &old)) {
		// an earlier run's; only if it is for the host we're pointed at (the
		// built-in one, else QWL_API's): the file never picks the host, so a
		// session from dev isn't taken to prod, nor one from anywhere else
		Base_Trim(saved.base);
		if (!strcmp(saved.base, qwla_base)) {
			strlcpy(qwla_session, saved.sess, sizeof(qwla_session));
			strlcpy(qwla_csrf, saved.csrf, sizeof(qwla_csrf));
			seal_old = old;   // (another host's in the clear stays till a session's next saved here)
		}
		QWLA_Wipe(&saved, sizeof(saved));
	}
	p = strstr(qwla_base, "://");
	strlcpy(qwla_host, p ? p + 3 : qwla_base, sizeof(qwla_host));
	PrefsLoad();

	if (!(qwla_mutex = SDL_CreateMutex())) {   // (no lock: no API, rather than one whose snapshots tear)
		Com_Printf("&cf00qwl&r: no API lock (%s): the client stays offline\n", SDL_GetError());
		return;
	}
	QWLA_HttpInit();
	QWLA_EventsInit();
	QWLA_PingsInit();
	QWLA_AuthCommands();

	if (qwla_session[0]) {
		if ((from_env || seal_old) && !QWLA_SaveSession())
			Com_Printf("&cf00qwl&r: couldn't save %s: you'll sign in again next start\n", QWL_SESSION_FILE);
		else if (seal_old) Session_OldLeft();
		QWL_API_Refresh();
	}
}

// What quitting waits, at most, for every worker to finish: a transfer
// aborts at its next progress call (curl makes one about a second at the
// least), the event stream hangs up as it's asked.
#define QUIT_WAIT_MS 1500

qbool QWL_API_Shutdown(void)
{
	Uint32 until = SDL_GetTicks() + QUIT_WAIT_MS;
	qbool events, net, jobs;
	QWL_Pool_Quit();
	events = QWLA_EventsDrain(until);
	net = QWLA_HttpDrain(until);
	jobs = QWL_Jobs_Drain(until);
	if (!(events && net && jobs)) {
		Com_Printf("&cf00qwl&r: quitting with a request still running: curl left as it is\n");
		return false;
	}
	QWLA_HttpShutdown();   // (nothing left on the connection cache)
	return true;
}

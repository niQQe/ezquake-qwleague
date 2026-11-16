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
#include "qwl_pool.h"

#include <jansson.h>
#include <SDL_mutex.h>
#include <SDL_thread.h>
#include <curl/curl.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <io.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

#define QWL_API_DEFAULT  "https://qwleague.com"
#define QWL_SESSION_FILE "qwleague_session.json"
#define WRITE_TRIES      5    // a file being replaced while something reads it (a virus scanner): tried this often...
#define WRITE_RETRY_MS   20   // ...this far apart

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

#ifndef _WIN32
// The folder holding path, its entries flushed to the disk (a rename into it
// made to last).
static qbool SyncDir(const char *path)
{
	char dir[MAX_OSPATH], *slash;
	int fd;
	qbool ok;
	strlcpy(dir, path, sizeof(dir));
	if (!(slash = strrchr(dir, '/'))) return true;
	*slash = '\0';
	if ((fd = open(dir[0] ? dir : "/", O_RDONLY)) < 0) return false;
	ok = fsync(fd) == 0;
	return close(fd) == 0 && ok;
}
#endif

// path made for writing, owner-only on POSIX (it may hold the session); NULL
// when it can't be.
static FILE *OpenPrivate(const char *path)
{
#ifdef _WIN32
	return fopen(path, "wb");
#else
	int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
	FILE *f;
	if (fd < 0) return NULL;
	if (!(f = fdopen(fd, "wb"))) close(fd);
	return f;
#endif
}

// text into path, whole or not at all (c-standard §14): written to a .tmp
// beside it, flushed to the disk, then moved over it, so a crash leaves the
// old file, never half of the new. False when it couldn't be (the old file
// stays). Any thread.
static qbool WriteWhole(const char *path, const char *text)
{
	char tmp[MAX_OSPATH];
	size_t n = strlen(text);
	qbool ok;
	FILE *f;
#ifdef _WIN32
	int tries;
#endif
	if (snprintf(tmp, sizeof(tmp), "%s.tmp", path) >= (int)sizeof(tmp) || !(f = OpenPrivate(tmp))) return false;
	ok = fwrite(text, 1, n, f) == n && fflush(f) == 0;
#ifdef _WIN32
	ok = ok && _commit(_fileno(f)) == 0;
	ok = fclose(f) == 0 && ok;
	for (tries = 1; ok && !MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH); tries++) {
		if (GetLastError() != ERROR_SHARING_VIOLATION || tries >= WRITE_TRIES) ok = false;
		else Sleep(WRITE_RETRY_MS);
	}
#else
	ok = ok && fsync(fileno(f)) == 0;
	ok = fclose(f) == 0 && ok;
	ok = ok && rename(tmp, path) == 0 && SyncDir(path);
#endif
	if (!ok) remove(tmp);
	return ok;
}

static void SessionPath(char *out, size_t n)
{
	snprintf(out, n, "%s/%s", com_basedir, QWL_SESSION_FILE);
}

qbool QWLA_SaveSession(void)
{
	char path[MAX_OSPATH];
	json_t *o;
	char *text;
	qbool ok;

	SessionPath(path, sizeof(path));
	SDL_LockMutex(qwla_mutex);
	o = json_pack("{ss ss ss}", "base", qwla_base, "session", qwla_session, "csrf", qwla_csrf);
	SDL_UnlockMutex(qwla_mutex);
	text = o ? json_dumps(o, JSON_INDENT(2)) : NULL;
	json_decref(o);
	if (!text) return false;
	ok = WriteWhole(path, text);
	QWLA_Wipe(text, strlen(text));   // (the session: not left in freed memory)
	free(text);
	return ok;
}

void QWLA_DeleteSession(void)
{
	char path[MAX_OSPATH];
	SessionPath(path, sizeof(path));
	remove(path);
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

// Fills base/session/csrf from the file, validated as network input is (a
// file anyone can edit): false when there is none, or it doesn't hold an API
// base the session may go to (QWLA_BaseOk) and two header-safe tokens (said once).
static qbool LoadSession(char *base, size_t bn, char *sess, size_t sn, char *cs, size_t cn)
{
	char path[MAX_OSPATH];
	json_t *o;
	json_error_t err;
	qbool ok;

	SessionPath(path, sizeof(path));
	if (!(o = json_load_file(path, 0, &err))) return false;
	ok = WholeStr(o, "base", base, bn) && WholeStr(o, "session", sess, sn) && WholeStr(o, "csrf", cs, cn)
	     && QWLA_BaseOk(base) && QWLA_TokenOk(sess, sn) && QWLA_TokenOk(cs, cn);
	json_decref(o);
	if (!ok) {
		QWLA_Wipe(sess, sn);
		QWLA_Wipe(cs, cn);
		Com_Printf("&cf00qwl&r: %s isn't a session this client can use: ignored, sign in again\n", QWL_SESSION_FILE);
	}
	return ok;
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
	if (!text || !WriteWhole(path, text)) Com_Printf("&cf00qwl&r: couldn't save %s: this choice lasts till the client closes\n", QWL_PREFS_FILE);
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

// The API base from QWL_API when it's one the session may go to (QWLA_BaseOk),
// else the default, said; true when it came from there.
static qbool Base_FromEnv(void)
{
	const char *env = getenv("QWL_API");
	if (!env || !env[0]) return false;
	if (strlen(env) < sizeof(qwla_base) && QWLA_BaseOk(env)) {
		strlcpy(qwla_base, env, sizeof(qwla_base));
		return true;
	}
	Com_Printf("&cf00qwl&r: QWL_API isn't an https address (or a local dev one): using %s\n", QWL_API_DEFAULT);
	return false;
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
	char fbase[256], fsess[256], fcsrf[256];
	qbool base_env, from_env;

	// the environment read (and the session's taken out of it) before any worker starts
	base_env = Base_FromEnv();
	from_env = Session_FromEnv();
	if (!from_env && LoadSession(fbase, sizeof(fbase), fsess, sizeof(fsess), fcsrf, sizeof(fcsrf))) {
		// an earlier run; only if it is for the host we're pointed at
		if (!base_env || !strcmp(fbase, qwla_base)) {
			strlcpy(qwla_base, fbase, sizeof(qwla_base));
			strlcpy(qwla_session, fsess, sizeof(qwla_session));
			strlcpy(qwla_csrf, fcsrf, sizeof(qwla_csrf));
		}
		QWLA_Wipe(fsess, sizeof(fsess));
		QWLA_Wipe(fcsrf, sizeof(fcsrf));
	}
	while (strlen(qwla_base) > 1 && qwla_base[strlen(qwla_base) - 1] == '/') {
		qwla_base[strlen(qwla_base) - 1] = '\0';
	}
	p = strstr(qwla_base, "://");
	strlcpy(qwla_host, p ? p + 3 : qwla_base, sizeof(qwla_host));
	PrefsLoad();

	if (!(qwla_mutex = SDL_CreateMutex())) {   // (no lock: no API, rather than one whose snapshots tear)
		Com_Printf("&cf00qwl&r: no API lock (%s): the client stays offline\n", SDL_GetError());
		return;
	}
	QWLA_HttpInit();
	QWLA_PingsInit();
	QWLA_AuthCommands();

	if (qwla_session[0]) {
		if (from_env && !QWLA_SaveSession()) Com_Printf("&cf00qwl&r: couldn't save %s: you'll sign in again next start\n", QWL_SESSION_FILE);
		QWL_API_Refresh();
	}
}

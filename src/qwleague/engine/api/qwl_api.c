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

void QWL_API_Init(void)
{
	const char *env, *p;
	char fbase[256], fsess[256], fcsrf[256];

	if (!(qwla_mutex = SDL_CreateMutex())) Com_Printf("QWLeague: no API lock (%s): its snapshots can tear\n", SDL_GetError());
	QWLA_HttpInit();
	QWLA_PingsInit();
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

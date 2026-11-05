/*
The QWLeague API client's insides, shared by its files (qwl_api*.c) and no
one else: the session, the transport, the workers and the snapshot cache.
The public interface is qwl_api.h.

  qwl_api.c          session file, HTTP, worker threads, the snapshot cache,
                     the snapshots everyone reads, QWL_API_Init
  qwl_api_auth.c     who am I, password sign-in, the browser hand-off, logout,
                     the qwl_* sign-in console commands
  qwl_api_players.c  the ladder, profiles, a profile's tabs (career,
                     achievements, relics) and clips
  qwl_api_clans.c    the clan directory and a clan
  qwl_api_shop.c     runes, ownership, buying and equipping
  qwl_api_games.c    recent, active and scheduled games, the season, a match report
  qwl_api_matchmaking.c  the queue, the match it finds, who's searching
  qwl_api_notify.c   notifications, the site's broadcast, the changelog
  qwl_api_friends.c  friends: the list, requests, finding a player, adding one
  qwl_api_tourn.c    tournaments

Threading: every request runs on a worker (QWLA_Submit) and the screen polls
snapshots. State marked "qwla_mutex" is only touched holding it.
*/
#ifndef QWL_API_INTERNAL_H
#define QWL_API_INTERNAL_H

#include <jansson.h>
#include <SDL_mutex.h>
#include <SDL_thread.h>

#define QWLA_RESP_MAX 65536   // a response body's usual cap (the cache's GETs take 4x)

// ---- the session (qwl_api.c)

typedef struct { char *buf; size_t len, cap; } qwla_buf_t;                     // a response body
typedef struct { char session[256]; char csrf[256]; } qwla_cookies_t;         // what the server set

extern char       qwla_base[256];     // the API's base URL, e.g. https://qwleague.com
extern char       qwla_host[256];     // ... without its scheme
extern char       qwla_session[256];  // the qwl_session cookie (qwla_mutex)
extern char       qwla_csrf[256];     // its qwl_csrf twin (qwla_mutex)
extern qwl_me_t   qwla_me;            // who's signed in (qwla_mutex)
extern qwl_auth_t qwla_auth;          // how signing in is going (qwla_mutex)
extern qbool      qwla_fetching;      // /api/me in flight (qwla_mutex)
extern SDL_mutex *qwla_mutex;
extern int        qwla_snap_gen;      // snapshot versions: bumped on every change (qwla_mutex)

void QWLA_SaveSession(void);          // the session to <basedir>/qwleague_session.json
void QWLA_DeleteSession(void);

// ---- requests (qwl_api.c)

// One blocking request, from a worker thread: the HTTP status, or -1 with
// err filled. out gets the body; set (optional) the cookies the server set.
long  QWLA_Request(const char *method, const char *path, const char *json_body, qbool with_session,
                   qwla_buf_t *out, qwla_cookies_t *set, char *err, size_t errn);
// Queue fn(arg) for a worker. False when the queue is full: the caller still
// owns arg and treats the request as not started (it retries later).
qbool QWLA_Submit(SDL_ThreadFunction fn, void *arg);
// FastAPI's {"detail": "..."} when there is one, else QWL_API_FailText's.
void  QWLA_Error(long status, const char *body, char *err, size_t errn);
// A snapshot fetched at `at` is due again: once `fresh` seconds old (0: a
// minute) while it holds data, else QWLA_RETRY after a failure, or at once
// after QWL_API_RetryNow. Under qwla_mutex.
#define QWLA_RETRY 10.0
qbool QWLA_Due(double at, qbool ready, float fresh);
// qwl_mock_loading on: out (size bytes, its state first, its error at
// err_off) emptied and made what the mock says; true. Off: false, untouched.
qbool QWLA_Mock(void *out, size_t size, size_t err_off);

// ---- helpers (qwl_api.c, qwl_api_auth.c)

const char *QWLA_Va(char *buf, size_t n, const char *fmt, ...);      // va() for worker threads
const char *QWLA_UrlName(char *buf, size_t n, const char *name);    // a name as a URL path segment
void  QWLA_CopyStr(json_t *obj, const char *key, char *dst, size_t n);
float QWLA_JNum(json_t *o, const char *k, float none);
int   QWLA_JInt(json_t *o, const char *k);
void  QWLA_ParseClan(json_t *c, qwl_feed_clan_t *o);                 // a clan brief: name, tag, kit (-1: unset)
int   QWLA_JSide(json_t *o, const char *k);                           // 1 or 2, else 0: safe to index the sides with
void  QWLA_OpenURL(const char *url);                                  // in the browser (qwl_api_auth.c)
qbool QWLA_ParseMe(const char *body, qwl_me_t *out);                  // /api/me's answer (qwl_api_auth.c)
void  QWLA_AuthCommands(void);                                       // qwl_whoami, qwl_login ... (qwl_api_auth.c)

// ---- the snapshot cache (qwl_api.c)
//
// Keyed snapshots of GETs (a player's career, a tournament's fixtures ...):
// a few keys per kind, so what a hover preloads sits beside what's on screen
// instead of replacing it; the least recently asked-for is reused first.
// Each snapshot is a struct whose first members are the qwl_ladder_state_t
// state and char key[96] every such type starts with.

#define QWLA_CACHE_SLOTS 6

typedef void (*qwla_parse_fn)(json_t *root, void *out);
typedef struct qwla_cache_s qwla_cache_t;

typedef struct {
	qwla_cache_t *kc;
	void     *data;      // the snapshot (its head first); allocated on first use
	double    at;        // fetched (-1000: never)
	double    used;      // last asked for
	qbool     busy;      // a job is fetching it
	int       edits;     // changes made here (QWLA_CacheEdited): a fetch begun before one is stale
	char      path[256];
} qwla_slot_t;

struct qwla_cache_s {
	size_t        size;
	qwla_parse_fn parse;
	size_t        err_off;   // offsetof its char error[QWL_ERROR_LEN]
	float         fresh;     // seconds a snapshot stays fresh (0: a minute)
	qwla_slot_t   slot[QWLA_CACHE_SLOTS];
};

#define QWLA_CACHE(type, parse) { sizeof(type), parse, offsetof(type, error), 0 }
#define QWLA_CACHE_LIVE(type, parse, sec) { sizeof(type), parse, offsetof(type, error), sec }

// The snapshot for key into out (fetched from path when stale); out keeps its
// copy between frames and is only refreshed when the snapshot changed.
void         QWLA_CacheGet(qwla_cache_t *kc, const char *key, const char *path, void *out);
// The slot holding key, NULL when none does. Under qwla_mutex.
qwla_slot_t *QWLA_CacheFind(qwla_cache_t *kc, const char *key);
// The snapshot was changed here (it now says what the server will): a fetch
// already under way would bring back the old, so it's dropped; with refetch
// (the server has the change now) it's asked for again. Under qwla_mutex.
void         QWLA_CacheEdited(qwla_slot_t *s, qbool refetch);

// A change sent to the server whose answer nothing waits for (a POST's body:
// `body`, NULL for {}); once it's in, the snapshot kc / key (when given) is
// fetched again.
void         QWLA_Fire(const char *method, const char *path, const char *body, qwla_cache_t *kc, const char *key);

#endif

/*
The QWLeague API client's insides, shared by its files (qwl_api*.c) and no
one else: the session, the transport, the workers and the snapshot cache.
The public interface is qwl_api.h.

  qwl_api.c          session file, HTTP, worker threads, the snapshot cache,
                     the snapshots everyone reads, QWL_API_Init
  qwl_api_auth.c     who am I, password sign-in, the browser hand-off, logout,
                     the qwl_* sign-in console commands
  qwl_api_me.c       the UserSession payload's parser
  qwl_api_players.c  the ladder, profiles, a profile's tabs (career,
                     achievements, relics) and clips
  qwl_api_clans.c    the clan directory and a clan
  qwl_api_shop.c     runes, ownership, buying and equipping
  qwl_api_games.c    recent, active and scheduled games, the season, a match report
  qwl_api_comments.c a match report's comments: the thread, posting, reactions, votes
  qwl_api_matchmaking.c  the queue, the match it finds, who's searching
  qwl_api_notify.c   notifications, the site's broadcast, the changelog
  qwl_api_friends.c  friends: the list, requests, finding a player, adding one
  qwl_api_custom.c   custom games: your lobby, its changes, invites
  qwl_api_chat.c     direct messages: this session's conversations, sending; a
                     match lobby's room
  qwl_api_events.c   the event stream (GET /api/stream) kept up, its events handed out
  qwl_api_sse.c      ...its wire: server-sent events read from any chunks
  qwl_api_tourn.c    tournaments: the list, one, its fixtures, your team in it
  qwl_api_stats.c    statistics: a ladder's, a tournament's players by their averages
  qwl_api_challenge.c  a fixture's challenge, the ones to your teams
  qwl_api_arranged.c   an arranged match (a fixture's, a prac's): its lobby, veto, antilag vote, server swaps
  qwl_api_act.c      an area's changes sent in order, what came of them
  qwl_api_voice.c    a ticket for the voice relay
  qwl_api_pings.c    your ping to the game servers: the sweep, its snapshot
  qwl_api_servers.c  ...what the site has of it per server, your choice for each
  qwl_api_cap_offer.c  a raise of your max ping offered while you search, your answer

Threading: every request runs on a worker (QWLA_Submit), the event stream on
one of its own (qwl_api_events.c), and the screen polls snapshots. State
marked "qwla_mutex" is only touched holding it.
*/
#ifndef QWL_API_INTERNAL_H
#define QWL_API_INTERNAL_H

#include <jansson.h>
#include <SDL_mutex.h>
#include <SDL_thread.h>
#include "qwl_stun.h"

#define QWLA_RESP_MAX 65536   // a response body's usual cap (the cache's GETs take 8x)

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
extern SDL_mutex *qwla_mutex;         // (taken inside qwl_api_pings.c's sweep lock, never round it)
extern int        qwla_snap_gen;      // snapshot versions: bumped on every change (qwla_mutex)
extern int        qwla_session_gen;   // the account's: bumped by QWLA_SessionChanged (qwla_mutex)

// The session to <basedir>/qwleague_session.bin, sealed on Windows (false: it couldn't be; any thread).
qbool QWLA_SaveSession(void);
qbool QWLA_DeleteSession(void);       // ...the saved session's files deleted (false: one's still there; any thread)
// p's n bytes zeroed where the compiler can't drop it as a dead store (a
// secret wiped before its memory is freed or left). Any thread.
void  QWLA_Wipe(void *p, size_t n);

// Signed in, out, or as someone else (or the session expired). Whatever is the
// account's is stamped with qwla_session_gen and is the last one's once it
// moves: an answer for it is dropped, never laid over the new account; a
// per-account snapshot (QWLA_CACHE_ME) starts over on its next read; a result
// kept for it (the nick's, a friend asked, a shop action) reads as none, and a
// voice ticket it asked for fails. Under qwla_mutex.
void QWLA_SessionChanged(void);

// ---- requests (qwl_api_http.c)

// One blocking request, from a worker thread: the HTTP status, or -1 with
// err filled. out gets the body; set (optional) the cookies the server set.
long  QWLA_Request(const char *method, const char *path, const char *json_body, qbool with_session,
                   qwla_buf_t *out, qwla_cookies_t *set, char *err, size_t errn);
qbool QWLA_TakeRefused(void);   // a request with the session refused (401) since last asked: cleared by asking. Any thread
void  QWLA_HttpInit(void);   // QWL_API_Init's: the connection cache and the workers
// QWL_API_Shutdown's, after QWL_Pool_Quit: the request workers waited on till
// idle or SDL_GetTicks() passes `until`; true when they are. Then, only once
// nothing runs a request (these workers, the long jobs, the event stream all
// share it), the connection cache freed: QWLA_HttpShutdown. Main thread.
qbool QWLA_HttpDrain(Uint32 until);
void  QWLA_HttpShutdown(void);
// A response read as it arrives (the event stream's): bytes gets each chunk
// of a 200's body in order; go_on is asked on every chunk and about once a
// second (false: hang up). Both are curl's callbacks, on the streaming
// worker: they touch only ctx's state, under its own lock.
typedef struct {
	void  (*bytes)(const char *b, size_t n, void *ctx);
	qbool (*go_on)(void *ctx);
	void  *ctx;
	long   stall_sec;   // no byte for this long: the connection's taken as dead
} qwla_stream_t;
// One streamed GET of path with the session, blocking till it ends (the
// server closed it, go_on said stop, it went quiet, it failed): the HTTP
// status it was answered with (a non-200's body isn't read), or -1 with err
// filled. A worker's; not counted by QWL_API_Idle (it's never idle).
long  QWLA_Stream(const char *path, const qwla_stream_t *s, char *err, size_t errn);
// Queue fn(arg) for a worker. False when the queue is full: the caller still
// owns arg and treats the request as not started (it retries later).
qbool QWLA_Submit(SDL_ThreadFunction fn, void *arg);
// FastAPI's {"detail": "..."} when there is one, else QWL_API_FailText's.
void  QWLA_Error(long status, const char *body, char *err, size_t errn);
// A snapshot fetched at `at` is due again: once `fresh` seconds old (0: a
// minute) while it holds data, else a few seconds after a failure, or at
// once after QWL_API_RetryNow. Under qwla_mutex.
qbool QWLA_Due(double at, qbool ready, float fresh);

// ---- helpers

// qwl_api_http.c
const char *QWLA_Va(char *buf, size_t n, const char *fmt, ...) __attribute__((format(printf, 3, 4)));   // va() for worker threads

// qwl_api_url.c: a name as a URL path segment (n: 3x its length + 1 holds
// any); a query's value of key, percent-decoded, into out (false: absent, or
// too long for n — never cut); an HTTP request line's target split in place
// into its path and query (NULL: none).
const char *QWLA_UrlName(char *buf, size_t n, const char *name);
qbool QWLA_QueryGet(const char *query, const char *key, char *out, size_t n);
void  QWLA_RequestTarget(char *req, char **path, char **query);
// ...s is letters and digits and the bytes of `allowed` only, and not empty
// (a map name: "_-", a host: ".-"; c-standard §12's allowlists)...
qbool QWLA_Chars(const char *s, const char *allowed);
// ...link is a Discord voice channel's in its app, and nothing more: the ids
// after QWLA_DISCORD_LINK ("<server>/<channel>", digits only) into dst; false,
// dst untouched: it isn't one, or they don't fit whole...
#define QWLA_DISCORD_LINK "discord://discord.com/channels/"
qbool QWLA_DiscordChannel(const char *link, char *dst, size_t n);
// ...s fits a Cookie / X-CSRF-Token header: 1..n-1 bytes of [A-Za-z0-9._~-].
// What reads a session value (the environment, the session file, Set-Cookie)
// checks it here once; nothing past it does...
qbool QWLA_TokenOk(const char *s, size_t n);
// ...and b is an API base the session may be sent to: https:// and a host of
// [A-Za-z0-9.-], or http:// to exactly localhost or 127.0.0.1; at most a
// port and a closing '/' after it. All of them any thread.
qbool QWLA_BaseOk(const char *b);

// qwl_api_json.c: UTF-8 text into dst, cut (when it must be) at a
// character's start, never inside one (c-standard §13). Any thread.
void  QWLA_CopyText(const char *src, char *dst, size_t n);
// ...text typed into an edit box as a body's UTF-8 string, into dst: trimmed
// of the spaces round it, and a byte that isn't UTF-8 (the box holds the
// clipboard's ANSI bytes) made a '?', as the field draws it, so the body
// always encodes. False when that leaves nothing, more than max_chars
// characters (counted as the server counts: code points), or more than dst
// holds. Any thread.
qbool QWLA_BodyText(const char *text, int max_chars, char *dst, size_t n);
// qwl_api_json.c: one key of an object, anything missing or of the wrong
// type its "none" ("", 0, `none`; a side: 0)
void  QWLA_CopyStr(json_t *obj, const char *key, char *dst, size_t n);
// ...a string of raw Quake charset bytes (an in-game nick, a team tag: each a
// code point 0-255, so UTF-8 on the wire) back to the bytes; past 255 dropped
void  QWLA_CopyBytes(json_t *obj, const char *key, char *dst, size_t n);
float QWLA_JNum(json_t *o, const char *k, float none);
int   QWLA_JInt(json_t *o, const char *k);
int   QWLA_AddSat(int a, int b);                                     // a + b held at INT_MAX / INT_MIN: a sum of outside numbers
int   QWLA_JIntOr(json_t *v, int none);                              // ...a value itself, none when it isn't an int
int   QWLA_JIntAt(json_t *a, size_t i);                              // ...an array's element, the same way (0 past its end)
int   QWLA_JSide(json_t *o, const char *k);                           // 1 or 2, else 0: safe to index the sides with
qbool QWLA_JFlag(json_t *o, const char *k);                           // true or nonzero, else false

// qwl_api_games.c
void  QWLA_ParseKit(json_t *c, int *top, int *bottom);              // a clan's topcolor / bottomcolor, -1 each unset
void  QWLA_ParseClan(json_t *c, qwl_feed_clan_t *o);                 // a clan brief: name, tag, kit (-1: unset)
// A match's, a live game's, a history row's type: its own `type`, else told from it.
qwl_gtype_t QWLA_GameType(json_t *e);

// qwl_api_me.c: the UserSession payload (/api/me's, sign-in's, the
// continent's write's) into out (zeroed first; false, out untouched, when it
// isn't one)
qbool QWLA_ParseMe(const char *body, qwl_me_t *out);
// ...and a change to your profile (change: its JSON) as the whole of it: your
// country, bio, Twitch and wiki link as me (/api/me's answer) has them, over
// it. Malloc'd; NULL when either isn't what it should be, me lacks one of
// them, or out of memory. Any thread.
char *QWLA_ProfileBody(const char *me, const char *change);

// qwl_api_auth.c
void  QWLA_AuthCommands(void);                                       // qwl_whoami, qwl_login ...
qbool QWLA_RandomBytes(unsigned char *out, size_t n);                // n bytes from the OS's generator (false: none came); any thread
void  QWLA_AuthFrame(void);   // the main thread's, each frame: prints what a sign-in / sign-out job had to say

// qwl_api_players.c: c as one of the API's continents ("eu", "na", "oce",
// "sa"; their own static strings), NULL when it isn't one
const char *QWLA_Continent(const char *c);

// qwl_api_pings.c
// a server to ping (its region), or an external proxy (its id, > 0)
typedef struct { char region[16]; int proxy_id; qwl_stun_target_t to; } qwla_ping_target_t;
void  QWLA_PingsInit(void);   // QWL_API_Init's: the sweep's lock
// Your pings to `continent` fresh, a sweep first when they aren't (and
// waiting out one already on). Blocking, a worker's (the join's write);
// false with err set when they can't be.
qbool QWLA_PingsEnsure(const char *continent, char *err, size_t errn);

// qwl_api_servers.c: a list of region ids (NULL, or not a list: none) into
// out, zeroed first: what isn't an id dropped, QWL_REGION_SET at most, said
// when full; and a set as one (owned; NULL out of memory). Any thread.
void    QWLA_ParseRegionSet(json_t *a, qwl_region_set_t *out);
json_t *QWLA_RegionSetJson(const qwl_region_set_t *set);
// ...your pings to each server and the lowest asked for again (a sweep's
// stored); the lowest alone (your settings saved). Under qwla_mutex.
void    QWLA_MyPingsStaleLocked(void);
void    QWLA_BestPingStaleLocked(void);

// ---- the event stream's wire (qwl_api_sse.c)

#define QWLA_SSE_TYPE 32     // an event's name: the longest kept, its NUL included
#define QWLA_SSE_DATA 4096   // an event's data: the longest kept, its NUL included (a longer one is dropped whole)

typedef struct {
	char   line[QWLA_SSE_DATA + 16];   // the line being read ("data: " and the most data one line can bring)
	size_t line_len;
	qbool  line_bad;                   // it held a NUL or outgrew `line`: skipped to its end
	qbool  after_cr;                   // the last byte was a CR (a LF next ends the same line)
	char   type[QWLA_SSE_TYPE];        // the event's name so far ("": "message")
	qbool  type_bad;                   // ...one we don't keep: the event is dropped
	char   data[QWLA_SSE_DATA];
	size_t data_len;
	qbool  data_long;                  // its data outgrew `data`, or a line of it was bad: dropped
} qwla_sse_t;

// Called with each event read whole: its name ([A-Za-z0-9_-], checked) and
// its data (NUL-terminated, any text), both borrowed for the call. On the
// feeding thread.
typedef void (*qwla_sse_fn)(const char *type, const char *data, void *ctx);
void QWLA_SseReset(qwla_sse_t *p);   // nothing read: a new connection's
// n bytes of the stream (split anywhere, NULs and all) through p; emit called
// for each event they finish. Never cuts an event: one too long, with a line
// that isn't text, or a name we don't keep is dropped whole. Any thread (p is
// the caller's alone).
void QWLA_SseFeed(qwla_sse_t *p, const char *bytes, size_t n, qwla_sse_fn emit, void *ctx);

// ---- the event stream (qwl_api_events.c) and what it feeds

void  QWLA_EventsInit(void);    // QWL_API_Init's: its lock and its worker (none: the stream stays off, said)
void  QWLA_EventsFrame(void);   // QWL_API_Frame's: whether the stream is wanted, and what it brought handed out
// QWL_API_Shutdown's: the stream hung up and its worker waited on till
// SDL_GetTicks() passes `until`; true when it's done. Safe to call twice.
qbool QWLA_EventsDrain(Uint32 until);
// qwl_api_chat.c: a `dm` event's data (the stream's JSON) into the
// conversations; one that isn't a message to or from you is ignored. Main thread.
void  QWLA_ChatEvent(const char *data);
// ...a `lobby_chat` event's into the room (an older session's than the room's,
// and one that isn't a message, ignored). Main thread.
void  QWLA_RoomEvent(const char *data);
// qwl_api_comments.c: a `match_comments_updated` event's (the open report's
// thread due again; another's, and data that isn't JSON, ignored). Main thread.
void  QWLA_CommentsEvent(const char *data);
// qwl_api_friends.c, main thread: the friends, or the requests to you,
// changed (an event said so) and are asked for again; and whether the
// stream is up (live: the lists wait for its word, a slow refresh behind it;
// else they're polled as before).
void  QWLA_FriendsStale(void);
void  QWLA_FriendRequestsStale(void);
void  QWLA_FriendsLive(qbool live);
// ...and a friend's name off the list held ("" when they aren't in it). Under qwla_mutex.
void  QWLA_FriendName(int user_id, char *dst, size_t n);
// qwl_api_custom.c, main thread: an event handed on (a custom lobby's acted
// on: its snapshots asked for again, a removal kept for the screen to say;
// any other, and data that isn't JSON, ignored); each frame, the lobby kept
// known and your presence in it beat; and whether the stream is up (live: the
// lobby waits for its word).
void  QWLA_CustomEvent(const char *type, const char *data);
void  QWLA_CustomFrame(void);
void  QWLA_CustomLive(qbool live);
// qwl_api_tourn.c: a fixture's side (a team brief: its clan, or in 1on1 its
// player) into o, zeroed first (any thread); every tournament snapshot held
// fetched again (a tournament changed; under qwla_mutex).
void  QWLA_ParseTSide(json_t *e, qwl_tside_t *o);
void  QWLA_TournStaleLocked(void);
// qwl_api_challenge.c, main thread: an event handed on (a tournament changed,
// a challenge to you made or settled: what's held of them asked for again;
// any other ignored).
void  QWLA_TournamentEvent(const char *type);
void  QWLA_ClanEvent(const char *type);        // clan_updated, prac_*: what a clan's page shows asked for again (qwl_api_clans.c)
// qwl_api_matchmaking.c, main thread: the queue's heartbeat and the match due
// now (a custom round began: its match is found at once, not on the idle beat).
void  QWLA_MatchmakingDue(void);
// qwl_api_cap_offer.c, main thread: a `cap_offer` event's data (JSON; one that
// isn't an offer has it asked for instead) into what's held; and what's held
// asked for again (the stream was down).
void  QWLA_CapOfferEvent(const char *data);
void  QWLA_CapOfferStale(void);
// ...a match's answer (GET /api/session/<id>, and what /ready, /vote and
// /decline answer) into the matchmaking snapshot, got: when it came
// (Sys_DoubleTime). Every count clamped to its table (QWL_TableFull said from
// the frame); anything missing or of the wrong type its "none". Under
// qwla_mutex. (Its jobs' way in; the tests' and the fuzz target's too.)
void  QWLA_MMSession(json_t *r, double got);
// ...the heartbeat's answer (POST /api/queue/heartbeat, got: when it came):
// the modes you're searching (QWL_MM_MODES at most, said when full), and
// where you stand: matched (a new match held, nothing of the last one's
// kept, fetched now), still searching (since when, on the PC's clock), or not
// at all. Under qwla_mutex. (Its job's way in; the tests' and the fuzz
// target's too.)
void  QWLA_MMBeat(json_t *r, double got);
// ...a server time (Unix seconds, key k of o; 0: not sent), a double as a
// float can't hold one to the second; and one as Sys_DoubleTime's clock: how
// far it is from the server's own clock as it answered (o's "now"; an answer
// without one, the PC's) at the answer (`got`), so a PC clock that's off
// doesn't move a deadline (0 stays 0). Any thread.
double QWLA_MMTime(json_t *o, const char *k);
double QWLA_MMLocal(json_t *o, const char *k, double got);
// ...a write on the match held: /api/session/<id>/<what>, body malloc'd JSON
// or NULL (taken over), in order with the queue's others, its answer the
// match's. Main thread.
void  QWLA_MMSessionAct(const char *what, char *body);
// qwl_api_arranged.c: an arranged match's own (a fixture's, a prac's) from
// its answer r into mm (got: when it came): its lobby, tournament, veto,
// antilag vote and swaps; a queued match's, all none. Your place in its
// lobby only the GET says (a write's answer keeps the last): true when r
// said it. A table that filled is said in full (untouched when none did).
// Under qwla_mutex.
typedef struct { const char *what; int n; } qwla_full_t;
qbool QWLA_MMArranged(json_t *r, double got, qwl_mm_t *mm, qwla_full_t *full);

// ---- an area's changes, sent in order (qwl_api_act.c)
//
// Writes that carry a body, or whose refusal the screen shows: queued, sent
// one at a time in the order made by one job at a time (so `buf` is only
// ever its), what came of them kept (QWLA_ActOutcome). After each answer for
// the account it was made for, `done` asks again for what it changed (under
// qwla_mutex). A queue is a static, made with QWLA_ACTQ; all of it is
// qwla_mutex's but `buf`.

#define QWLA_ACTS 8   // changes waiting at most

typedef struct {
	char  method[8];
	char  path[256];
	char *body;   // malloc'd JSON, or NULL ({}, or no body for a DELETE)
	int   sess;   // the account it's for (qwla_session_gen)
	struct qwla_cache_s *kc;   // the snapshot it holds back (kc / key: counted in its slot's pending); NULL none
	char  key[96];
} qwla_act_t;

// A change made ready to send, on its worker, just before it is (what it
// needs read first): a->body its own to replace, buf to read into. 200 when
// it's to be sent; else a refusal's status (its answer in buf), or -1 with
// err filled: not sent, and said as any refusal.
typedef long (*qwla_ready_fn)(qwla_act_t *a, qwla_buf_t *buf, char *err, size_t errn);

typedef struct {
	void        (*done)(void);
	qwla_ready_fn ready;   // NULL: sent as made
	qwla_act_t    acts[QWLA_ACTS];
	int           head, n;
	qbool         running;
	qwl_outcome_t out;
	int           out_sess;   // the account `out` is (another's: reset when read)
	char          buf[QWLA_RESP_MAX];
} qwla_actq_t;
#define QWLA_ACTQ(done_fn) { .done = done_fn }

// A change queued: body malloc'd JSON or NULL, taken over; true when it's on
// its way. Refused at once (false, said in the outcome, body freed) signed
// out, with the queue full, a path too long to keep whole, or no worker free;
// a caller with nothing to undo may ignore which. Main thread.
qbool         QWLA_Act(qwla_actq_t *q, const char *method, const char *path, char *body);
// ...and while it's on its way, the snapshot hold names (kc / key; hold may
// be NULL, and a key no slot holds holds nothing) isn't fetched: counted in
// its slot's pending once queued, as QWLA_Fire's are, and given back when its
// answer lands for the same account. An optimistic edit waits for its true.
// Main thread.
typedef struct { struct qwla_cache_s *kc; const char *key; } qwla_hold_t;
qbool         QWLA_ActHeld(qwla_actq_t *q, const char *method, const char *path, char *body, const qwla_hold_t *hold);
// A change refused before it's queued (bad input): why, in the outcome. Main thread.
void          QWLA_ActRefuse(qwla_actq_t *q, const char *why);
qwl_outcome_t QWLA_ActOutcome(qwla_actq_t *q);   // a copy; main thread
char         *QWLA_Body(json_t *o);              // o's JSON, malloc'd (o taken over); NULL when o is, or out of memory

// ---- the snapshot cache (qwl_api_cache.c)
//
// Keyed snapshots of GETs (a player's career, a tournament's fixtures ...):
// a few keys per kind, so what a hover preloads sits beside what's on screen
// instead of replacing it; the least recently asked-for is reused first.
// Each snapshot is a struct that starts as qwla_khead_t does (QWLA_CACHE
// checks it) and has a char error[QWL_ERROR_LEN].

#define QWLA_CACHE_SLOTS 6

typedef struct { qwl_ladder_state_t state; char key[96]; int gen; } qwla_khead_t;   // every snapshot's head

// The answer into out (zeroed, its key set); one that isn't what it should
// be sets out's state FAILED.
typedef void (*qwla_parse_fn)(json_t *root, void *out);
// The rest of a snapshot that takes more than its one GET (a profile's
// matches...): more requests, into out (READY, its key set), on the fetching
// worker; buf is the job's to reuse. Each part says itself whether it failed.
typedef void (*qwla_more_fn)(void *out, qwla_buf_t *buf);
typedef struct qwla_cache_s qwla_cache_t;

typedef struct {
	qwla_cache_t *kc;
	void     *data;      // the snapshot (its head first); allocated on first use
	double    at;        // fetched (-1000: never)
	double    used;      // last asked for
	double    sent;      // a fetch last begun (-1000: none): the next no sooner than QWLA_FLOOR after, however stale
	qbool     busy;      // a job is fetching it
	int       edits;     // changes made here (QWLA_CacheEdited): a fetch begun before one is stale
	int       pending;   // changes sent (QWLA_Fire, QWLA_ActHeld) and not yet answered: no fetch till they are
	int       sess;      // the qwla_session_gen it's for (a per-account kind's)
	char      path[256];
} qwla_slot_t;

struct qwla_cache_s {
	size_t        size;
	qwla_parse_fn parse;
	qwla_more_fn  more;      // NULL: the one GET is all of it
	size_t        err_off;   // offsetof its char error[QWL_ERROR_LEN]
	float         fresh;     // seconds a snapshot stays fresh (0: a minute)
	qbool         mine;      // the account's (QWLA_SessionChanged starts it over)
	qwla_slot_t   slot[QWLA_CACHE_SLOTS];
};

// A snapshot type's head is qwla_khead_t's: a negative array size (a compile
// error) where it isn't.
#define QWLA_HEAD_OK(type) (offsetof(type, state) == 0 && sizeof(((type *)0)->state) == sizeof(qwl_ladder_state_t) \
                            && offsetof(type, key) == offsetof(qwla_khead_t, key) && sizeof(((type *)0)->key) == sizeof(((qwla_khead_t *)0)->key) \
                            && offsetof(type, gen) == offsetof(qwla_khead_t, gen))
#define QWLA_CACHE_KIND(type, parse, more, sec, mine) \
	{ sizeof(type) + 0 * sizeof(char[QWLA_HEAD_OK(type) ? 1 : -1]), parse, more, offsetof(type, error), sec, mine }
#define QWLA_CACHE(type, parse)           QWLA_CACHE_KIND(type, parse, NULL, 0, false)
#define QWLA_CACHE_LIVE(type, parse, sec) QWLA_CACHE_KIND(type, parse, NULL, sec, false)    // fresh for sec seconds
#define QWLA_CACHE_ME(type, parse, sec)   QWLA_CACHE_KIND(type, parse, NULL, sec, true)     // ...and the account's

// The snapshot for key into out (fetched from path when stale); out keeps its
// copy between frames and is only refreshed when the snapshot changed (its
// gen moved, or it's another key's): out must start zeroed, or hold an
// earlier answer. An empty key fetches nothing.
void         QWLA_CacheGet(qwla_cache_t *kc, const char *key, const char *path, void *out);
// The slot holding key (made for it when none does), its fetch begun when
// it's due: to read in place, no copy. Under qwla_mutex.
qwla_slot_t *QWLA_CacheWant(qwla_cache_t *kc, const char *key, const char *path);
// The slot holding key, NULL when none does. Under qwla_mutex.
qwla_slot_t *QWLA_CacheFind(qwla_cache_t *kc, const char *key);
// The snapshot was changed here (it now says what the server will): a fetch
// already under way would bring back the old, so it's dropped; with refetch
// (the server has the change now) it's asked for again. Under qwla_mutex.
void         QWLA_CacheEdited(qwla_slot_t *s, qbool refetch);

// A change sent to the server whose answer nothing waits for (a POST's body
// is {}); the snapshot kc / key (when given) isn't fetched while it's on its
// way, and is fetched again once it's in. A path too long is refused, said on
// the console.
void         QWLA_Fire(const char *method, const char *path, qwla_cache_t *kc, const char *key);

#endif

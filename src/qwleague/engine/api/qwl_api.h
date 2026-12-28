/*
QWLeague brain client: its public interface (the client's own files: qwl_api.c
and the rest qwl_api_internal.h lists). Here: what every part uses (the
errors' size, who you are and how you sign in, a snapshot's state, a map
name's size, a game's type), the client itself (init, idle, offline, the
event stream, the frame, requests, preferences, signing in and out). Each area
is a part of its own, included below in the order they need each other:
clans, players, games, shop, notify, friends, custom, chat, tourn,
matchmaking, voice (qwl_api_<area>.h). Include this, never a part.
*/
#ifndef QWL_API_H
#define QWL_API_H

// Every snapshot's error: why its fetch failed, as QWL_API_FailText says it.
#define QWL_ERROR_LEN 96

typedef enum {
	QWL_ME_NONE,     // not signed in (no session, or it has expired)
	QWL_ME_LOADING,  // /api/me in flight
	QWL_ME_READY,    // fields below are valid
	QWL_ME_FAILED    // network / server trouble, see error
} qwl_me_state_t;

// Game servers by their region ids (your choices per server).
#define QWL_REGION_ID  16
#define QWL_REGION_SET 32
typedef struct { int n; char id[QWL_REGION_SET][QWL_REGION_ID]; } qwl_region_set_t;

typedef struct {
	qwl_me_state_t state;
	int  id;   // the account's user id (0: not sent)
	char username[64];
	int elo;   // the EU 1on1 ladder's, whatever you play: a match's own mode's is its roster's (qwl_mm_player_t)
	char country[8];
	char avatar_id[64];
	char cover_id[32];   // equipped cosmetics, "" = none (web defaults)
	char frame_id[32];
	char title_id[48];
	int career_wins;
	qbool is_admin;
	// The in-game name (ingame_nick): raw Quake charset bytes, 1-255, one char
	// each (the website's glyph picker's); "" when unset (the username stands).
	char nick[40];   // (QWL_NICK_MAX and its NUL, with room)
	// Where you're matched (ping-based server selection): your home continent
	// ("eu", "na", "oce", "sa"; "" not picked yet, and no queueing till it is),
	// the one the server suggests till then (your last match's), and the most
	// ping you'll play on (ms); and, over it, the servers you always take and
	// those you never do (every continent's; on both: never).
	char continent[8], suggested_continent[8];
	int  ping_cap_ms;
	qwl_region_set_t always, never;
	qbool retrying;   // FAILED for a passing reason (no answer, the server's fault): checked again by itself
	char error[128];
} qwl_me_t;

typedef enum {
	QWL_AUTH_IDLE,     // nothing in flight
	QWL_AUTH_BUSY,     // password login / code exchange / logout in flight
	QWL_AUTH_BROWSER   // waiting for the browser to finish Google / Discord
} qwl_auth_state_t;

typedef struct {
	qwl_auth_state_t state;
	char provider[16]; // while QWL_AUTH_BROWSER: "google" | "discord"
	char error[160];   // last sign-in failure, for the login card
} qwl_auth_t;

typedef enum { QWL_LADDER_EMPTY, QWL_LADDER_LOADING, QWL_LADDER_READY, QWL_LADDER_FAILED } qwl_ladder_state_t;

// What came of an area's changes (sent one at a time, in the order asked):
// the last one refused (error; error_gen bumped each time), and how many are
// still on their way. This account's only.
typedef struct {
	int  error_gen;
	char error[QWL_ERROR_LEN];
	int  busy;
} qwl_outcome_t;

#define QWL_MAP_NAME   33       // a map's name, every one the API sends (the library allows 32 characters)

// A game's type, as the site tells them apart (its gameType()): the solo
// ladder's, the premade-team ladder's (2on2at, 4on4at), Quick Play's (one
// map, no rating), a tournament fixture, a round of a Custom lobby; a clan
// practice is none of those. QWL_GAME_TYPES: the four a feed filters by,
// their ids in qwl_gtype_ids.
typedef enum { QWL_GT_SOLO, QWL_GT_TEAM, QWL_GT_QP, QWL_GT_TOURNEY, QWL_GT_PRAC, QWL_GT_CUSTOM } qwl_gtype_t;
#define QWL_GAME_TYPES 4
extern const char *const qwl_gtype_ids[QWL_GAME_TYPES];   // (solo, team, qp, tourney)

// True while no request is running (the screenshot pass waits for it).
qbool QWL_API_Idle(void);
// The server can't be reached: the last request to it got no answer at all
// (down, offline, timed out), and none has been answered since.
qbool QWL_API_Offline(void);
// What failed is asked for again now instead of at the usual retry pace
// (the TRY AGAIN under a failed fetch).
void  QWL_API_RetryNow(void);
// Why a request failed, in words a player can act on, into out: `status` is
// the HTTP status (200: its answer couldn't be read), or <= 0 when none came
// back and `err` says why.
void  QWL_API_FailText(long status, const char *err, char *out, size_t n);
// qwl_mock_loading (dev): every snapshot handed out empty and as said —
// QWL_MOCK_LOADING on its way, QWL_MOCK_FAILED a 500, QWL_MOCK_OFFLINE the
// server unreachable (QWL_API_Offline too) — whatever the page; QWL_MOCK_OFF
// as it is. The real ones are copied back in once it's off.
typedef enum { QWL_MOCK_OFF, QWL_MOCK_LOADING, QWL_MOCK_FAILED, QWL_MOCK_OFFLINE } qwl_mock_fetch_t;
void  QWL_API_MockFetch(qwl_mock_fetch_t mode);
qwl_mock_fetch_t QWL_API_MockFetching(void);

void QWL_API_Init(void);
// At quit, before curl is cleaned up (host.c): every request, download and
// wait of ours asked to end (QWL_Pool_Quit), the event stream hung up, and
// their workers waited on briefly. True when none is still running: only
// then may curl be cleaned up (one still in curl would crash on it). Main
// thread; safe to call twice.
qbool QWL_API_Shutdown(void);
// The event stream (GET /api/stream, qwl_api_events.c): held while a session
// is, kept up by itself; what brings direct messages, and word that your
// friends changed. REFUSED: the server turned this session down (signed out
// there); it waits for the next sign-in. Main thread.
typedef enum { QWL_EVENTS_OFF, QWL_EVENTS_CONNECTING, QWL_EVENTS_LIVE, QWL_EVENTS_RETRYING, QWL_EVENTS_REFUSED } qwl_events_state_t;
qwl_events_state_t QWL_API_EventsState(void);

void QWL_API_Frame(void);                   // every frame (the exe's): what's due fetched

// A request on the API (the session's), its answer into buf; the HTTP status,
// else -1 with err set. Blocking: for worker threads (the clip player's).
long QWL_API_Get(const char *path, char *buf, size_t cap, char *err, size_t errn);
long QWL_API_Post(const char *path, char *buf, size_t cap, char *err, size_t errn);
// The client's own choices kept across runs (<basedir>/qwleague_prefs.json):
// a string by key ("" when unset); setting one writes the file.
const char *QWL_API_PrefGet(const char *key);
void QWL_API_PrefSet(const char *key, const char *value);
// Open a page of the website (path like "/changelog") in the system browser;
// one not starting with '/' opens nothing.
void QWL_API_OpenSite(const char *path);
// Open an absolute https URL in the system browser (anything else: nothing).
void QWL_API_OpenURL(const char *url);
// Open a Discord voice channel in the Discord app (nothing, when it isn't
// installed): "<server>/<channel>", their ids, as a match has it
// (qwl_mm_t.discord); anything else opens nothing.
#define QWL_DISCORD_LEN 48   // two ids of 20 digits at most, the '/' between
void QWL_API_OpenDiscord(const char *channel);
// Base URL we talk to (QWL_API env, else the saved session's, else qwleague.com).
// Set by QWL_API_Init before any job is queued and never after: any thread may read it.
const char *QWL_API_Base(void);
const char *QWL_API_Host(void);
// True when we hold a session (from the launcher, the saved file, or a login).
qbool QWL_API_HasSession(void);
// True once /api/me has confirmed who we are.
qbool QWL_API_SignedIn(void);
// Snapshots; cheap, safe to call every frame.
qwl_me_t   QWL_API_Me(void);
qwl_auth_t QWL_API_Auth(void);

// Re-fetch /api/me.
void QWL_API_Refresh(void);
// Your league name (`nick`: raw Quake bytes, QWL_NICK_MAX at most; "" clears
// it, your username standing) saved to your account: shown in QWL_API_Me at
// once, put back if the server refuses it (why, in QWL_API_NickOutcome: a
// name taken, a character it won't lock). Longer, or asked while the last is
// still on its way: refused there, nothing sent. The characters are the
// caller's to check (the glyph picker's rules, the server's). Main thread.
#define QWL_NICK_MAX 31   // the server's (quake_names.MAX_BYTES: KTX's name buffer)
void QWL_API_SetNick(const char *nick);
qwl_outcome_t QWL_API_NickOutcome(void);   // the save's: refused (error_gen moves) or on its way (busy). Main thread.
// Sign in with email (or legacy nickname) + password — POST /api/login.
void QWL_API_Login(const char *identifier, const char *password);
// Sign in with "google" | "discord": opens the system browser, waits on a
// loopback port for the one-time code, exchanges it for a session.
void QWL_API_OAuth(const char *provider);
void QWL_API_CancelOAuth(void);
// Revoke server-side and forget locally.
void QWL_API_Logout(void);

// ---- the areas (each needs what's above it)
#include "qwl_api_clans.h"
#include "qwl_api_players.h"
#include "qwl_api_games.h"
#include "qwl_api_shop.h"
#include "qwl_api_notify.h"
#include "qwl_api_friends.h"
#include "qwl_api_custom.h"
#include "qwl_api_chat.h"
#include "qwl_api_tourn.h"
#include "qwl_api_stats.h"
#include "qwl_api_matchmaking.h"
#include "qwl_api_voice.h"

#include "qwl_clip.h"   // playing a clip in the engine: declared there, reached from here by upstream

#endif

/*
QWLeague API client: the public interface's part for custom games: your
lobby, its maps, invites, changes (qwl_api_custom.c). Part of qwl_api.h,
which includes it (after what it needs): include that, not this.
*/
#ifndef QWL_API_CUSTOM_H
#define QWL_API_CUSTOM_H

#ifndef QWL_API_H
#error "qwl_api_custom.h is a part of qwl_api.h: include that"
#endif

// ---- custom games (qwl_api_custom.c; the web's /custom, docs/adr/0011 in the
// qwleague repo): a private lobby that outlives its rounds. Its captain sets
// the mode, the maps in their order, best of or play all, the server, antilag
// and an aim map's weapon bans, seats the players and invites anyone; each
// round is an ordinary match (the matchmaking snapshot finds it), counting for
// nothing, and the lobby opens again when it ends.

#define QWL_CL_MEMBERS  16
#define QWL_CL_INVITES  16
#define QWL_CL_SERVERS  24
#define QWL_CL_MAPS     9      // a series at most (the server's max_maps)
#define QWL_CL_BAN_GL   16     // an aim map's bans: the grenade launcher...
#define QWL_CL_BAN_LG   64     // ...the lightning gun (k_disallow_weapons' bits)
typedef enum { QWL_CL_NONE, QWL_CL_OPEN, QWL_CL_IN_ROUND } qwl_cl_status_t;   // NONE: in no lobby
typedef enum { QWL_SEAT_BENCH, QWL_SEAT_TEAM1, QWL_SEAT_TEAM2 } qwl_seat_t;
typedef struct {
	int        user_id;
	qwl_seat_t seat;
	char       username[40], avatar[32];
} qwl_cl_member_t;
typedef struct { int id, user_id; char username[40], avatar[32]; } qwl_cl_invite_t;      // one to the lobby, pending
typedef struct { char region[16]; int ping; qbool antilag, available; } qwl_cl_server_t;  // ping: yours, ms (-1: not measured)

// Your lobby: GET /api/custom/mine, fetched again when the event stream says it
// changed and after every change made here (every 20 s while the stream is
// down). Kept known whatever page is up (its presence beat needs it): status
// NONE when you're in none. The snapshots' getters below are the main
// thread's; a map or a server whose name isn't [A-Za-z0-9_-] is left out.
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;
	int   id;
	qwl_cl_status_t status;
	int   captain_id;
	qbool is_captain;                     // you
	char  mode[16];                       // "1on1", "2on2", "4on4", "aim"
	int   team_size;
	int   map_n;
	char  maps[QWL_CL_MAPS][32];          // in play order, repeats allowed
	int   bans[QWL_CL_MAPS];              // each map's QWL_CL_BAN_* (aim; a repeated map shares its)
	qbool playall;                        // every map played (else best of: an odd count)
	char  region[16];                     // its server
	int   server_n;
	qwl_cl_server_t servers[QWL_CL_SERVERS];
	qbool antilag, antilag_available;     // ...the site's antilag on at all
	int   session_id;                     // the round being played (0: none)
	int   member_n;
	qwl_cl_member_t members[QWL_CL_MEMBERS];
	int   invite_n;
	qwl_cl_invite_t invites[QWL_CL_INVITES];
	char  start_blocker[128];             // why it can't start ("": it can)
	char  error[QWL_ERROR_LEN];
} qwl_custom_t;
void QWL_API_Custom(qwl_custom_t *out);

// The maps a mode can be played on: GET /api/custom/map-options?mode= (a
// mode of 16 characters or more, or none: nothing asked, out as it was).
#define QWL_CL_POOL 64
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;
	int   count;
	char  maps[QWL_CL_POOL][32];
	char  error[QWL_ERROR_LEN];
} qwl_cl_pool_t;
void QWL_API_CustomPool(const char *mode, qwl_cl_pool_t *out);

// Who the captain could invite: GET /api/custom/<id>/invite-candidates?q= (no
// query: their friends), a snapshot a query (its first QWL_CL_QUERY letters,
// any case). lobby <= 0: nothing asked, out as it was.
#define QWL_CL_FOUND 12
#define QWL_CL_QUERY 40
typedef struct {
	int   user_id;
	char  username[40], avatar[32];
	qbool friend_, online, available;
	char  reason[12];                     // not available: "member", "in_lobby", "in_match", "invited"
} qwl_cl_cand_t;
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;
	int   count;
	qwl_cl_cand_t items[QWL_CL_FOUND];
	char  error[QWL_ERROR_LEN];
} qwl_cl_cands_t;
void QWL_API_CustomCandidates(int lobby, const char *q, qwl_cl_cands_t *out);

// Invites to you: GET /api/custom/invites/pending, newest first; fetched again
// when the event stream says one came or went (every 30 s while it's down).
#define QWL_CL_PENDING 8
typedef struct { int id; char mode[16], from[40], avatar[32]; } qwl_cl_pend_t;   // from: who invited you
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;
	int   count;
	qwl_cl_pend_t items[QWL_CL_PENDING];
	char  error[QWL_ERROR_LEN];
} qwl_cl_pends_t;
void QWL_API_CustomInvites(qwl_cl_pends_t *out);

// A change to the settings (PATCH /api/custom/<id>): only what `set` names is
// sent. Bans: every listed map's (the server takes the whole set each time).
#define QWL_CLP_MODE     1
#define QWL_CLP_MAPS     2
#define QWL_CLP_FORMAT   4
#define QWL_CLP_REGION   8
#define QWL_CLP_ANTILAG  16
#define QWL_CLP_BANS     32
typedef struct {
	unsigned set;
	char  mode[16];
	int   map_n;
	char  maps[QWL_CL_MAPS][32];
	int   bans[QWL_CL_MAPS];              // (QWL_CLP_BANS: each of maps[]'s, by its name)
	qbool playall;
	char  region[16];
	qbool antilag;
} qwl_cl_patch_t;

// The changes, each a request in the order asked (at most 8 waiting); the
// lobby fetched again after each. Their outcome: QWL_API_CustomOutcome. Main thread.
void QWL_API_CustomCreate(void);
void QWL_API_CustomLeave(int lobby);
void QWL_API_CustomClose(int lobby);
void QWL_API_CustomStart(int lobby);
void QWL_API_CustomAbort(int lobby);
void QWL_API_CustomPatch(int lobby, const qwl_cl_patch_t *p);
void QWL_API_CustomSeat(int lobby, int user_id, qwl_seat_t seat);
void QWL_API_CustomKick(int lobby, int user_id);
void QWL_API_CustomCaptain(int lobby, int user_id);
void QWL_API_CustomInvite(int lobby, int user_id);
void QWL_API_CustomRevoke(int lobby, int invite_id);
void QWL_API_CustomAccept(int invite_id);
void QWL_API_CustomDecline(int invite_id);

// What came of them, and what the server said to you unasked: a change
// refused (error; error_gen bumped each time); taken out of your lobby
// (removed: "kicked" or "closed"; removed_gen bumped). This account's only.
typedef struct {
	int  error_gen;
	char error[QWL_ERROR_LEN];
	int  removed_gen;
	char removed[12];
	int  busy;                            // changes not yet answered
} qwl_cl_outcome_t;
qwl_cl_outcome_t QWL_API_CustomOutcome(void);

#endif

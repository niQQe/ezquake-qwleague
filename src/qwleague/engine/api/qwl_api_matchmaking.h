/*
QWLeague API client: the public interface's part for matchmaking: the queue
and the match it finds, who's searching, the servers, your pings
(qwl_api_matchmaking.c, qwl_api_pings.c). Part of qwl_api.h, which includes
it (after what it needs): include that, not this.
*/
#ifndef QWL_API_MATCHMAKING_H
#define QWL_API_MATCHMAKING_H

#ifndef QWL_API_H
#error "qwl_api_matchmaking.h is a part of qwl_api.h: include that"
#endif

// Matchmaking, as the website does it: the queue (POST /api/queue/join |
// leave | heartbeat) and the match it finds (GET /api/session/<id>, POST
// .../ready | decline | vote), polled — the heartbeat every few seconds (it
// also finds a search started on the website), the match every second while
// it's forming. QWL_API_Frame keeps the polling going (from the exe's frame,
// whatever the screen does); QWL_API_Matchmaking is the snapshot, cheap to
// read every frame, and only reads.
typedef enum { QWL_MM_OFF, QWL_MM_QUEUED, QWL_MM_MATCH } qwl_mm_phase_t;
typedef enum { QWL_SS_NONE, QWL_SS_READY_CHECK, QWL_SS_BANNING, QWL_SS_SPAWNING, QWL_SS_ACTIVE, QWL_SS_FINISHED, QWL_SS_ABORTED } qwl_ss_t;
#define QWL_MM_MODES   8
#define QWL_MM_PLAYERS 16
#define QWL_MM_SERIES  5
typedef struct {
	int   user_id;          // < 0 while hidden (the ready check masks everyone but you)
	char  name[40], avatar[64], cover[48], country[4];   // cover: the equipped cover ("" none)
	int   elo, team;        // elo 0: hidden
	qbool ready, connected, masked, me;
} qwl_mm_player_t;
// weight: the draw's (the server's); mine: +1 your pick, -1 your ban
typedef struct { char map[QWL_MAP_NAME]; int picks, bans; float weight; signed char mine; } qwl_mm_map_t;
// a series' map, in play order; winner: its team (1, 2), 0 not played yet; forfeit: won that way, not played out
typedef struct { char map[QWL_MAP_NAME]; int winner; qbool forfeit; } qwl_mm_smap_t;
typedef struct {
	qwl_mm_phase_t phase;
	int    gen;                              // bumped on every change
	char   modes[QWL_MM_MODES][16];          // the search the server holds...
	int    n_modes;
	qbool  search_quick_play;                // ...in Quick Play's pool (else the ladder's)
	double searching_since;                  // Sys_DoubleTime clock (as are the deadlines below, read off the server's own clock; 0: none)
	int    session_id;
	int    report_id;                        // a finished series' match report (recorded_match_id; 0: none yet)
	qwl_ss_t status;
	char   mode[16];
	qbool  quick_play;                       // a Quick Play game: one map, no rating at stake (docs/adr/0010)
	int    custom_lobby;                     // a custom game's round: its lobby (0: none; no ready check, no vote, nothing at stake)
	int    bestof;                           // the series' maps (a best of 3: 3; 0 not said)
	double ready_deadline, vote_deadline;
	double connect_deadline;                 // its server joined by then, or it's called off as a no-show (0: none yet)
	float  ready_window, vote_window;        // the windows those deadlines close (seconds)
	int    n_players, my_team;
	qbool  clans;                            // a prac's or fixture's two clans (team 1 = clan[0]): their kits
	qwl_feed_clan_t clan[2];
	char   team_name[2][40];                 // a prac's or fixture's sides by name (a clan's; a solo entry's player), "" none
	qwl_mm_player_t players[QWL_MM_PLAYERS];
	int    n_pool, picks_per_player, bans_per_player;
	qwl_mm_map_t pool[QWL_POOL_MAPS];
	int    n_series;
	qwl_mm_smap_t series[QWL_MM_SERIES];    // the drawn maps (from spawning on), each one's winner as it's played
	char   server[64];                      // host:port, once active...
	char   token[48];                       // ...and your join token for it
	char   error[128];                      // the last action's failure ("" none)...
	int    error_for;                       // ...the match it was about (0: the queue)
	// how it ended, when that wasn't its series played out (the server's words: a
	// match called off, a forfeit), for you; "" none
	char   end_reason[16];                  // ("declined", "no_show", "forfeit" ...: the API's END_REASONS)
	char   end_title[48], end_body[128];    // what you're told: "Match called off", why
	int    end_fault;                       // whose doing it was: 0 no one's (or not said), 1 yours, 2 a teammate's, 3 an opponent's
	double cooldown_until, queue_ban_until; // your queue penalty, if you're under one (Sys_DoubleTime clock; 0 none)
	int    elo_delta;                       // a finished ladder series: your rating's move...
	qbool  elo_known;                       // ...if it's said
	qbool  gone;                            // the match asked for isn't there (any more), or isn't yours: 404
} qwl_mm_t;

void QWL_API_Matchmaking(qwl_mm_t *out);
// Who's searching, each queue (GET /api/queue/stats, a few seconds fresh):
// players waiting per mode id ("1on1", "2on2at") on each continent (each
// counted once: matchmaking never pairs across continents) and on each server
// (region) they'd accept — a match forms on one server, so its count is how
// close a game there is. Only places with anyone on them are listed. The
// ladder's and Quick Play's pools each their own (quick_play).
#define QWL_QSTATS_MODES    12
#define QWL_QSTATS_CONTINENTS 8
#define QWL_QSTATS_PLACES   24
typedef struct { char id[16]; int waiting; } qwl_qcount_t;
typedef struct {
	qwl_ladder_state_t state;
	char key[96];
	int  gen;
	int  count;
	struct {
		char  mode[16];
		qbool quick_play;
		int   n_continents, n_regions;
		qwl_qcount_t continents[QWL_QSTATS_CONTINENTS], regions[QWL_QSTATS_PLACES];
	} modes[QWL_QSTATS_MODES];
	char error[QWL_ERROR_LEN];
} qwl_qstats_t;
void QWL_API_QueueStats(qwl_qstats_t *out);
// The game servers (GET /api/regions, half a minute fresh): each region's id,
// its ladder continent ("eu", "na", "oce", "sa"), the city and flag country the
// server reports (raw: the UI has the curated names), and whether it can host
// a game now (available) or its box is down (offline: shown, not joinable).
#define QWL_REGIONS 24
typedef struct {
	qwl_ladder_state_t state;
	char key[96];
	int  gen;
	int  count;
	struct { char id[16], continent[8], city[32], country[4]; qbool available, offline; } items[QWL_REGIONS];
	char error[QWL_ERROR_LEN];
} qwl_regions_t;
void QWL_API_Regions(qwl_regions_t *out);
// Start, or change, the search: its modes, its pool (Quick Play's, else the
// ladder's; switching pools restarts its clock, the server's), and the
// continent it's on: your home one (QWL_API_SetMatchmaking first, if it
// isn't). The server picks the lobby's server by everyone's measured ping, so
// the join sweeps first when yours to that continent aren't fresh (a second
// or two: QWL_API_Pings shows it); a sweep that fails is the search's error,
// and no search. Main thread; the arrays borrowed for the call.
typedef struct {
	const char *const *modes;
	int   n;
	const char *continent;   // one of the API's ("": none, and the join refused, saying so)
	qbool quick_play;
} qwl_queue_join_t;
void QWL_API_QueueJoin(const qwl_queue_join_t *j);
// Your home continent and ping cap (POST /api/me/matchmaking): QWL_API_Me's
// at once, the server's in order with the queue's writes (a join after it is
// on the new continent). A continent the API doesn't have, or a cap out of
// QWL_PING_CAP_MIN..MAX, is ignored. Main thread.
#define QWL_PING_CAP_MIN     10    // (the API's PING_CAP_MIN_MS...)
#define QWL_PING_CAP_MAX     250
#define QWL_PING_CAP_DEFAULT 38
void QWL_API_SetMatchmaking(const char *continent, int ping_cap_ms);
// Measuring your ping to each game server of a continent, as the matchmaker
// reads it: the API's servers to ping there, each STUN-pinged on qwfwd
// (qwl_stun.h), the result stored on the server (it's the server's to use:
// none of it is shown). state EMPTY none yet, LOADING a sweep on (done of
// total rounds), READY (stored), FAILED (error).
#define QWL_PINGS 32   // the servers a sweep pings at most
typedef struct {
	qwl_ladder_state_t state;
	int   gen;
	char  continent[8];   // the sweep's (on, or the last)
	int   done, total;
	char  error[QWL_ERROR_LEN];
} qwl_pings_t;
void QWL_API_Pings(qwl_pings_t *out);         // into out when it changed (gen); main thread
// Sweep `continent` now (PLAY, showing them), unless it's fresh, a sweep's
// on, or one failed moments ago. Main thread.
void QWL_API_PingSweep(const char *continent);
void QWL_API_QueueLeave(void);
void QWL_API_MatchReady(void);
void QWL_API_MatchDecline(void);
void QWL_API_MatchAbort(void);                         // (dev, admins) the match you're in called off for everyone, and out of the queue
void QWL_API_MatchVote(const char *map, qbool pick);     // the same again takes it back

#endif

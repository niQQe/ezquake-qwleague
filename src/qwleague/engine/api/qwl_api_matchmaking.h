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
#define QWL_MM_SERIES  9   // a series' maps at most (the server's: best of 9)
typedef struct {
	int   user_id;          // < 0 while hidden (the ready check masks everyone but you)
	char  name[40], avatar[64], cover[48], country[4];   // cover: the equipped cover ("" none)
	int   elo, team;        // elo 0: hidden
	qbool ranked;           // past placement in the mode (else its elo is provisional: never shown)
	qbool ready, connected, masked, me;
	qbool captain;          // an arranged match's: their side's match captain (who holds its veto)
	signed char antilag;    // ...their answer to its antilag vote: 1 yes, -1 no, 0 none yet
} qwl_mm_player_t;
// An arranged match (a tournament fixture's, a clan prac's): nobody's queued
// for it, its lobby is joined (QWL_API_LobbyJoin) by anyone on either roster,
// and left and come back to till it's over. Your place in it:
typedef enum { QWL_LOBBY_NONE, QWL_LOBBY_CAN_JOIN, QWL_LOBBY_JOINED } qwl_lobby_t;
// ...its turn-based veto's pool, a map each: picked into the series by a
// side (1, 2; -1 one its picker's left the lobby, so not known), banned by
// one (1, 2), the decider (the one left), or still free (all none)
typedef struct { char map[QWL_MAP_NAME]; int picked, banned; qbool decider; } qwl_mm_veto_t;
// ...a server swap proposed (the other side accepts or declines; "pending",
// "accepted", "declined", "cancelled", "expired", "failed")
#define QWL_MM_SWAPS 6
typedef struct { int id, team; char status[12], from[16], to[16], by[40]; } qwl_mm_swap_t;
// weight: the draw's (the server's); mine: +1 your pick, -1 your ban
typedef struct { char map[QWL_MAP_NAME]; int picks, bans; float weight; signed char mine; } qwl_mm_map_t;
// a series' map, in play order; winner: its team (1, 2), 0 not played yet; forfeit: won that way, not played out;
// match_id: its own recorded match (its report: the map's stats, long before the series' is), 0 not in yet
typedef struct { char map[QWL_MAP_NAME]; int winner; qbool forfeit; int match_id; } qwl_mm_smap_t;
// A way to connect to the match's server (the website's lobby: Direct, or
// through a qwfwd proxy; the API's my_routes): its key ("" direct, else the
// proxy's, as POST .../route takes it), its name, the proxy's host:port (""
// direct) and your ping through it (-1 not known).
#define QWL_MM_ROUTES    16
#define QWL_MM_ROUTE_KEY 24
typedef struct { char key[QWL_MM_ROUTE_KEY], label[32], addr[64]; int ms; } qwl_mm_route_t;
typedef struct {
	qwl_mm_phase_t phase;
	int    gen;                              // bumped on every change
	qbool  heard;                            // the heartbeat's answered since you signed in (else nothing here is its word)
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
	int    bestof;                           // the series' maps (a best of 3: 3; 0 not said)...
	qbool  fixed;                            // ...all of them played (series_format "fixed"), not to a clinch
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
	char   discord[QWL_DISCORD_LEN];        // your team's Discord voice channel, as QWL_API_OpenDiscord takes it ("" none:
	                                        // a duel, no Discord on your account, the server has none)
	char   error[128];                      // the last action's failure ("" none)...
	int    error_for;                       // ...the match it was about (0: the queue)...
	qbool  error_join;                      // ...a refused join of an arranged match's lobby (QWL_API_LobbyJoin)
	// how it ended, when that wasn't its series played out (the server's words: a
	// match called off, a forfeit), for you; "" none
	char   end_reason[16];                  // ("declined", "no_show", "forfeit" ...: the API's END_REASONS)
	char   end_title[48], end_body[128];    // what you're told: "Match called off", why
	int    end_fault;                       // whose doing it was: 0 no one's (or not said), 1 yours, 2 a teammate's, 3 an opponent's
	double cooldown_until, queue_ban_until; // your queue penalty, if you're under one (Sys_DoubleTime clock; 0 none)
	int    elo_delta;                       // a finished ladder series: your rating's move...
	qbool  elo_known;                       // ...if it's said
	qbool  gone;                            // the match asked for isn't there (any more), or isn't yours: 404
	int    n_routes;
	qwl_mm_route_t routes[QWL_MM_ROUTES];   // how you can connect to its server: direct, then the proxies, best first (none: no choice)...
	char   route[QWL_MM_ROUTE_KEY];         // ...the one you connect by ("" direct): the matchmaker's pick till you change it
	// an arranged match's (fixture_id or prac_id set; else all none): the
	// struct's tail, from fixture_id on, cleared as one (QWLA_MMArranged): keep it last
	int    fixture_id, prac_id;
	char   tournament[64], tslug[64];       // the fixture's tournament ("" a prac's)
	qwl_lobby_t lobby;
	char   region[16];                      // the server it's on, or will be
	int    series_score[2];
	int    n_veto;
	qwl_mm_veto_t veto[QWL_POOL_MAPS];      // the veto's pool (the tournament's, not the season's)
	qbool  veto_ban;                        // the turn's a ban (else a pick)
	int    banner_id;                       // whose turn it is (user id; 0 none)
	double veto_deadline;                   // the turn's (Sys_DoubleTime clock; 0 none)
	float  veto_window;
	qbool  antilag;                         // what it runs (or will) on: the antilag build
	qbool  al_offered, al_open;             // its antilag vote: offered at all, and still open
	int    al_yes, al_no, al_total;
	char   al_by[40];                       // who raised it (the first yes; "" none)
	qbool  map_running;                     // a map's being played (no swap can be accepted)
	int    n_swaps;
	qwl_mm_swap_t swaps[QWL_MM_SWAPS];      // newest first
} qwl_mm_t;

void QWL_API_Matchmaking(qwl_mm_t *out);
// Who's searching, each queue (GET /api/queue/stats, a few seconds fresh):
// players waiting per mode id ("1on1", "2on2at") on each continent (each
// counted once: matchmaking never pairs across continents) and on each server
// (region) they'd accept — a match forms on one server, so its count is how
// close a game there is. Only places with anyone on them are listed. The
// ladder's and Quick Play's pools each their own (quick_play). paused: an
// admin has paused matchmaking (no one but an admin may search till it's
// resumed; an answer that doesn't say: not paused).
#define QWL_QSTATS_MODES    12
#define QWL_QSTATS_CONTINENTS 8
#define QWL_QSTATS_PLACES   24
typedef struct { char id[16]; int waiting; } qwl_qcount_t;
typedef struct {
	qwl_ladder_state_t state;
	char key[96];
	int  gen;
	qbool paused;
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
// Your choices per server are left as they are.
void QWL_API_SetMatchmaking(const char *continent, int ping_cap_ms);
// ...all of it, your choices per server too (SETTINGS' save). The servers
// you always take, whatever's been measured, and those you never do (on both:
// never), every continent's: the lists replace the ones stored. Yours at once
// as above; false when it's not on its way (bad input, or too much queued).
// What came of the last one: QWL_API_SaveOutcome (a refusal's reason is
// there, not in qwl_mm_t's error). Main thread.
typedef struct {
	char continent[8];
	int  ping_cap_ms;
	qwl_region_set_t always, never;
} qwl_mm_prefs_t;
qbool         QWL_API_SaveMatchmaking(const qwl_mm_prefs_t *p);
qwl_outcome_t QWL_API_SaveOutcome(void);
// Measuring your ping to each game server of a continent, as the matchmaker
// reads it: the API's servers to ping there, each STUN-pinged on qwfwd
// (qwl_stun.h), the result stored on the server (what it has then:
// QWL_API_MyPings). state EMPTY none yet, LOADING a sweep on (done of total
// rounds), READY (stored), FAILED (error).
#define QWL_PINGS 32   // the servers a sweep pings at most
typedef enum { QWL_REMEASURE_NONE, QWL_REMEASURE_ON, QWL_REMEASURE_DONE, QWL_REMEASURE_FAILED } qwl_remeasure_t;
typedef struct {
	qwl_ladder_state_t state;
	int   gen;
	char  continent[8];   // the sweep's (on, or the last)
	int   done, total;
	char  error[QWL_ERROR_LEN];
	qwl_remeasure_t again;            // the last one asked for by hand (QWL_API_PingRemeasure)...
	char  again_continent[8];         // ...its continent...
	char  again_error[QWL_ERROR_LEN]; // ...and why it failed
} qwl_pings_t;
void QWL_API_Pings(qwl_pings_t *out);         // into out when it changed (gen); main thread
// Sweep `continent` now (PLAY, showing them), unless it's fresh, a sweep's
// on, or one failed moments ago. Main thread.
void QWL_API_PingSweep(const char *continent);
// Sweep `continent` whether it's fresh or not (the player asked), once the
// one that may be on is through: how it goes is qwl_pings_t's `again`. Failed,
// what was measured before still stands. One at a time: pressed again while
// it's on, nothing. Main thread.
void QWL_API_PingRemeasure(const char *continent);
// What the site has measured from you to each server of a continent that can
// take a game (GET /api/pings/mine): the ping the matchmaker goes by, the
// lowest first, no reading last. A continent the API doesn't have: out as it
// was. Main thread.
#define QWL_PING_NONE (-1.0f)     // no answer, or never measured
#define QWL_PING_MAX  9999.0f     // a ping past this isn't one
typedef struct {
	char  region[QWL_REGION_ID];
	float ms;        // exact: what's compared with your max (QWL_PING_NONE none)
	char  via[40];   // the proxy it goes through ("" direct)
} qwl_srv_ping_t;
typedef struct {
	qwl_ladder_state_t state;
	char key[96];
	int  gen;
	int  count;
	qwl_srv_ping_t items[QWL_PINGS];
	char error[QWL_ERROR_LEN];
} qwl_my_pings_t;
void QWL_API_MyPings(const char *continent, qwl_my_pings_t *out);
// ...the lowest of them you can be matched on (the API's best_ms: your nevers
// left out): a max ping under it is never matched. 0: not known, or a server
// there you always take, so no max shuts you out. Main thread.
typedef struct {
	qwl_ladder_state_t state;
	char key[96];
	int  gen;
	int  ms;
	char error[QWL_ERROR_LEN];
} qwl_best_ping_t;
void QWL_API_BestPing(const char *continent, qwl_best_ping_t *out);
// A raise of your max ping offered while you search, for one match on one
// server (qwl_api_cap_offer.c): text what's asked, in the server's words
// (UTF-8, as city), others of the lobby's places taken (0 of 0: not said).
// cap_ms 0: nothing's offered. Asked each frame while you search; the stream
// keeps it. Main thread, all of it.
typedef struct {
	qwl_ladder_state_t state;
	char key[96];
	int  gen;
	int  cap_ms;                  // the max ping it takes
	char region[QWL_REGION_ID];   // the server ("": not said)
	char city[48], mode[16];      // ...its city, the mode's label ("4on4")
	int  others, lobby;
	char text[256];
	char error[QWL_ERROR_LEN];
} qwl_cap_offer_t;
void          QWL_API_CapOffer(qwl_cap_offer_t *out);   // out as QWL_API_MyPings'
void          QWL_API_CapOfferRenew(void);              // a search began: what's held dropped, asked for again
// Your answer: the offer's gone at once, and what's offered then asked for
// again. Yes to cap_ms (the offer's, as shown), for this search only; no.
// Refused (it was withdrawn): the outcome's error.
void          QWL_API_CapOfferAccept(int cap_ms);
void          QWL_API_CapOfferDecline(void);
qwl_outcome_t QWL_API_CapOfferOutcome(void);
// Your choice for a server: your max ping decides; always, whatever's
// measured; never, and never offered it. Read, and made (false: no room for
// it, and it's left to your max ping). Any thread.
typedef enum { QWL_SRV_AUTO, QWL_SRV_ALWAYS, QWL_SRV_NEVER } qwl_srv_choice_t;
#define QWL_SRV_CHOICES 3
qwl_srv_choice_t QWL_API_ServerChoice(const qwl_mm_prefs_t *p, const char *region);
qbool QWL_API_ServerChoose(qwl_mm_prefs_t *p, const char *region, qwl_srv_choice_t choice);
// Whether you can be matched on a server at ms (its exact ping) with a max
// of cap; and ms (not QWL_PING_NONE) as it's shown, rounded up: 38.2 reads
// 39, over a max of 38. Any thread.
qbool QWL_API_ServerOpen(float ms, int cap, qwl_srv_choice_t choice);
int   QWL_API_PingShown(float ms);
void QWL_API_QueueLeave(void);
void QWL_API_MatchReady(void);
void QWL_API_MatchDecline(void);
void QWL_API_MatchAbort(void);                         // (dev, admins) the match you're in called off for everyone, and out of the queue
void QWL_API_MatchVote(const char *map, qbool pick);     // the same again takes it back
// An arranged match's lobby (qwl_mm_t's lobby): joined, the match held at
// once and the answer its (refused: why in error, error_for the match, and
// it's let go); or left, out of it at once (the heartbeat lagging on it isn't
// heard till it's joined again). Declining its ready check is leaving it.
// Main thread.
void QWL_API_LobbyJoin(int session_id);
void QWL_API_LobbyLeave(void);
// ...its veto's map picked or banned (the turn's: whose, the server says);
// your answer to its antilag vote (the first yes raises it; again changes
// it); a server swap proposed (to a region on the match's continent), or one
// answered (the other side's accepted or declined; your side's declined:
// withdrawn). Each answered with the match, a refusal said as the others
// are (error, error_for). Main thread.
void QWL_API_MatchVeto(const char *map);
// How you connect to the match's server: route `key` (one of qwl_mm_t's
// routes, "" direct; any other: nothing), yours at once and the server told
// (it changes only your own connect, never the server). Main thread.
void QWL_API_MatchRoute(const char *key);
void QWL_API_AntilagVote(qbool accept);
void QWL_API_SwapPropose(const char *region);
void QWL_API_SwapAnswer(int swap_id, qbool accept);

#endif

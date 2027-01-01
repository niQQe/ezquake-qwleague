/*
QWLeague API client: the public interface's part for games: the season and
its maps, recent / active / scheduled games, a match's report and its play
of the game (qwl_api_games.c), the report's comments (qwl_api_comments.c).
Part of qwl_api.h, which includes it (after what it needs): include that,
not this.
*/
#ifndef QWL_API_GAMES_H
#define QWL_API_GAMES_H

#ifndef QWL_API_H
#error "qwl_api_games.h is a part of qwl_api.h: include that"
#endif

// The ranked season on now (GET /api/season).
typedef struct {
	qwl_ladder_state_t state;
	char   key[96];
	int    gen;
	int    number;              // 0: none on
	char   name[48];
	double starts_at, ends_at;  // unix seconds; ends_at 0: no end set yet
	int    placement_games;     // a mode's first this many games of a season are placement (0: not said)
	char   error[QWL_ERROR_LEN];
} qwl_season_t;

// Every season, newest first (GET /api/seasons): the ladder's season picker.
#define QWL_SEASONS_MAX 24
// (number counts the beta's seasons too: what's shown is the name, Season_Name)
typedef struct { int id, number; char name[48]; qbool active; } qwl_season_item_t;
typedef struct {
	qwl_ladder_state_t state;
	char key[96];
	int  gen;
	int  count;
	qwl_season_item_t items[QWL_SEASONS_MAX];
	char error[QWL_ERROR_LEN];
} qwl_seasons_t;

// The maps each solo mode plays this season (GET /api/season/maps: the pool
// the lobby's vote draws from; a premade team mode plays its solo mode's).
#define QWL_POOL_MAPS  12

#define QWL_POOL_MODES 8
typedef struct { char mode[16]; int count; char maps[QWL_POOL_MAPS][QWL_MAP_NAME]; } qwl_mode_pool_t;
typedef struct {
	qwl_ladder_state_t state;
	char key[96];
	int  gen;
	int  count;
	qwl_mode_pool_t modes[QWL_POOL_MODES];
	char error[QWL_ERROR_LEN];
} qwl_season_maps_t;

// Recent games: GET /api/matches — every reported match, newest first, a
// page at a time, filtered by mode / region. A series is one item (its maps
// inside); a clan practice or tournament fixture carries the two clans.
#define QWL_FEED_MAX      20
#define QWL_FEED_PLAYERS  8
#define QWL_FEED_MAPS     9    // a series' maps (the longest: a 9-map custom series, a best of 9); pages show SHOT_REEL_SHOWN at once
#define QWL_STAGE_LEN     48   // a tournament game's division and stage ("DIVISION 1 - GRAND FINAL RESET")
typedef struct {
	char  name[40], username[40], avatar[32];
	int   team, frags, deaths, elo_before, elo_after;   // elo 0 = unrated
	float rating;                                        // their QWL rating for the match (a series: all of it), < 0 = none
} qwl_feed_player_t;
typedef struct {
	char  name[40], username[40];
	int   team, frags;
} qwl_feed_line_t;
typedef struct {
	char  map[QWL_MAP_NAME];
	int   t1, t2, winner_team;                          // frags per side
	int   player_count;
	qwl_feed_line_t players[QWL_FEED_PLAYERS];
} qwl_feed_map_t;
typedef struct {
	char  name[40], tag[16];                            // tag: raw QW text (the coloured charset's bytes)
	int   topcolor, bottomcolor;                        // QW colours, -1 = unset
} qwl_feed_clan_t;
typedef struct {
	int   id;
	double when;
	char  mode[16], map[QWL_MAP_NAME];
	int   duration;
	int   player_count;
	qwl_feed_player_t players[QWL_FEED_PLAYERS];
	int   bestof, score[2], winner_team, map_count;      // bestof 0 = a single map
	qbool fixed, forfeit;                              // fixed: "GAME OF N", not best of
	qwl_feed_map_t maps[QWL_FEED_MAPS];
	int   unplayed_count;                              // the maps the vote drew that the series never needed, in play order
	char  unplayed[QWL_FEED_MAPS][QWL_MAP_NAME];
	qbool prac, tournament, clans;                     // clans: clan[] filled (team 1, team 2)
	qwl_gtype_t type;
	qwl_feed_clan_t clan[2];
	char  event[64];                                   // the tournament's name
	char  stage[QWL_STAGE_LEN];                        // DIVISION 1 - FINAL, SEMIFINAL, GROUP - ROUND 2 ... ("" = none)
	qbool final;
	qbool potm;                                        // a player of the match (team games only)
	char  potm_name[40], potm_username[40], potm_avatar[32], potm_cover[32], potm_frame[32];
	int   potm_team;
	float potm_rating;                                 // QWLR, < 0 = none
	int   potm_frags, potm_deaths, potm_damage, potm_maps;   // their totals over the series
	int   comments;                                    // its report's comments
} qwl_feed_item_t;
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;
	int   total, count;
	qwl_feed_item_t items[QWL_FEED_MAX];
	char  error[QWL_ERROR_LEN];
} qwl_feed_t;
void QWL_API_Feed(const char *mode, const char *region, int type, int offset, qwl_feed_t *out);   // type: a qwl_gtype_t of the four, -1 any

// Active games: GET /api/active-games — the series being played right now,
// refreshed every few seconds (the live scoreboard moves).
#define QWL_LIVE_MAX 12
typedef struct {
	char  username[40], avatar[32];
	int   user_id, team, elo, frags;     // frags: on the current map, -1 = not reported yet...
	int   map_frags[QWL_FEED_MAPS];      // ...on each map of the series played, -1 = none (not played, or not theirs)
} qwl_live_player_t;
typedef struct {
	int   id;
	char  mode[16], region[8], map[QWL_MAP_NAME], status[32];   // map: the one being played; status: KTX's ("7 min left")
	double started;                                   // 0 = unknown
	int   bestof, score[2], map_index;                // series score in maps; the current map's index
	qbool fixed;
	int   map_count;
	char  maps[QWL_FEED_MAPS][QWL_MAP_NAME];
	int   map_winner[QWL_FEED_MAPS];                  // 0 = not finished
	int   map_score[QWL_FEED_MAPS][2];                // a finished map's frags, each side
	int   map_match[QWL_FEED_MAPS];                   // ...its own recorded match (its report: its stats), 0 = not in yet
	int   player_count;
	qwl_live_player_t players[QWL_FEED_PLAYERS];
	// what qtvplay takes ("id@host:port", the host checked: safe to put in a command), "" = none
	char  qtv[96];
	qbool tournament, prac, clans;
	qwl_gtype_t type;
	qwl_feed_clan_t clan[2];
	char  event[64];
	char  stage[QWL_STAGE_LEN];   // a fixture's division and stage, as the feed's ("" = none)...
	qbool final;                  // ...the one that decides the winner
} qwl_live_t;
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;
	int   count;
	qwl_live_t items[QWL_LIVE_MAX];
	char  error[QWL_ERROR_LEN];
} qwl_lives_t;
void QWL_API_ActiveGames(qwl_lives_t *out);

// Scheduled games: GET /api/upcoming — every clan practice and tournament
// game ahead (and those just past kickoff), soonest first.
#define QWL_UP_MAX 24
enum { QWL_UP_PRAC, QWL_UP_OFFICIAL, QWL_UP_DRAFT };
enum { QWL_UP_AHEAD, QWL_UP_LIVE, QWL_UP_PLAYED };
typedef struct {
	char  name[40], tag[16];        // a clan's name and tag (raw QW text), or a player's name ("" tag)
	int   clan_id, user_id;         // ...which: the clan's id, else the player's (0 = not sent)
	int   topcolor, bottomcolor;     // the kit, -1 = none
	int   seed;                     // a tournament seed, 0 = none
} qwl_up_side_t;
typedef struct {
	int   kind, status;             // QWL_UP_*
	int   id;                       // an official's fixture id (0 = none: a prac, a draft)
	double when;                    // kickoff, unix
	char  mode[16], region[8];
	int   bestof;
	qbool fixed;
	qwl_up_side_t side[2];
	char  event[64], stage[QWL_STAGE_LEN];   // a tournament's name, its stage ("GROUP - ROUND 3")
	char  division[32];             // ...its division ("DIVISION 1"), "" = none
	char  casters[64];              // "Milton, bps" ("" = none announced)
	char  twitch[48], twitch_by[40];  // the first caster with a Twitch channel: it, and who; "" = none
} qwl_up_t;
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;
	int   count;
	qwl_up_t items[QWL_UP_MAX];
	char  error[QWL_ERROR_LEN];
} qwl_upcoming_t;
void QWL_API_Upcoming(qwl_upcoming_t *out);

// A match report: GET /api/matches/<id> — the series (or the single map of a
// legacy match), every map's scoreboard from the KTX report, the awards.
#define QWL_MR_MAPS    5
#define QWL_MR_PLAYERS 16   // a series' everyone: a fixture's subs swap in between maps (a 4on4's 8, five a side and more)
typedef struct {
	char  name[40], username[40], avatar[32], frame[32], cover[32];
	int   team, frags, deaths, suicides, tk, given, taken, ew;
	int   ya, ra, mh, sg_h, sg_a, lg_h, lg_a, rl_t, rl_d, quad, pent, ring;
	int   kills[QWL_WEAPONS];  // each weapon's kills (qwl_weapon_ids' order)
	float rating;                  // < 0 = none
	int   elo_before, elo_after;   // 0 = unrated
	qbool ranked;                  // the series counted past their placement (else its points are hidden)...
	qbool placement_done;          // ...or was their last placement game: where their rank is decided
} qwl_mr_player_t;
typedef struct {
	char  map[QWL_MAP_NAME], mvp[40];
	int   match_id, winner_team, t1, t2, duration, player_count;
	qbool has_demo;
	qwl_mr_player_t players[QWL_MR_PLAYERS];
} qwl_mr_map_t;
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;            // bumped whenever the snapshot changes: copy only then
	int   id, session_id, bestof, score[2], winner_team, map_count, player_count;
	qbool fixed, forfeit, test_match, team_mode;    // fixed: its series "GAME OF N", not best of
	qbool quick_play;                               // a Quick Play game: one map, no rating at stake
	qbool prac;                                     // a practice match: counts toward no mastery
	char  mode[12], team_name[2][16];
	qbool clans;                                // a prac's or fixture's two clans (team 1 = clan[0]): their kits
	qwl_feed_clan_t clan[2];
	double received_at;
	qwl_mr_player_t players[QWL_MR_PLAYERS];   // the series: points moved, avatars
	qwl_mr_map_t maps[QWL_MR_MAPS];
	int   potm_count;   // [0] the player of the match, then the honourable mentions
	struct {
		char name[40], username[40], avatar[32], cover[32], frame[32];
		int team, frags, deaths, maps, damage, rl_kills, ra, leads;
		float rating, eff, lg;
	} potm[4];
	// potm[].leads: bits of what they led the lobby in (QWL_LEAD_*)
	char  error[QWL_ERROR_LEN];
	// the maps the vote drew that the series never needed (a sweep's decider), in play order
	int   unplayed_count;
	char  unplayed[QWL_MR_MAPS][QWL_MAP_NAME];
} qwl_matchrep_t;
enum { QWL_LEAD_FRAGS = 1, QWL_LEAD_KD = 2, QWL_LEAD_EFF = 4, QWL_LEAD_DMG = 8, QWL_LEAD_LG = 16, QWL_LEAD_RL = 32, QWL_LEAD_RA = 64 };
void QWL_API_MatchReport(int id, qwl_matchrep_t *out);

// A match report's comments (qwl_api_comments.c): its thread, the website's
// (GET /api/matches/<id>/comments), oldest first, the latest
// QWL_COMMENTS_MAX of it held (a longer thread said once on the console); a
// reply names the comment it answers (parent_id: in the list, or not held,
// when the page shows it as a comment of its own), QWL_COMMENT_DEPTH deep at
// most. Fetched again each minute while read, when the server says it changed
// (the stream's match_comments_updated, for the report open: every 2 s at
// most) and after a change of yours lands. Your changes go in order with
// their outcome (QWL_API_CommentsOutcome: refused, the server's why). Main
// thread.
#define QWL_COMMENTS_MAX 60
// The comments' emoji (the website's composer's, also its reactions:
// routers/comments.py COMMENT_REACTIONS), in its order: the Unicode ones
// (glyph: their UTF-8, as the server stores a reaction and the website puts
// one in a comment), then the community's faces (glyph "": in a comment as
// :code:, a reaction by code). Each one's picture is "emoji/<code>".
#define QWL_EMOJI       56
#define QWL_EMOJI_FACES 48                         // the faces from here
typedef struct { const char *code, *glyph; } qwl_emoji_t;
extern const qwl_emoji_t qwl_emoji[QWL_EMOJI];
#define QWL_COMMENT_LEN  500                       // characters a comment may have (the server's cap)
#define QWL_COMMENT_TEXT (QWL_COMMENT_LEN * 4 + 1)  // ...its bytes as UTF-8, at most, and its NUL
#define QWL_COMMENT_DEPTH 5                        // a reply's depth at most (a comment's own: 0; the server's MAX_DEPTH)
typedef struct {
	int    id;
	int    parent_id;               // the comment it answers (0: none, a comment of its own)
	qbool  deleted;                 // taken down, kept only for the replies under it (no body, no author)
	int    score;                   // its votes, up less down
	signed char my_vote;            // yours: 1, -1, 0 none
	int    user_id;                 // 0: its author's account is gone
	char   who[40], avatar[64];
	double at;                      // when (unix seconds)
	qbool  can_delete;              // yours (or you're an admin)
	short  rx[QWL_EMOJI];           // its reactions, a count each (qwl_emoji's order; one the client doesn't know: none)
	signed char my_rx;              // ...yours (-1 none)
	char   body[QWL_COMMENT_TEXT];  // UTF-8
} qwl_comment_t;
typedef struct {
	qwl_ladder_state_t state;
	char   key[96];
	int    gen;
	qbool  closed;                  // no comments taken (a test or invalidated match)
	int    total;                   // in the thread (count: the latest of them held)
	int    count;
	qwl_comment_t items[QWL_COMMENTS_MAX];
	char   error[QWL_ERROR_LEN];
} qwl_comments_t;
void  QWL_API_MatchComments(int match_id, qwl_comments_t *out);
// text posted on match_id's thread, a reply to parent_id (<= 0: a comment of
// its own), trimmed: false, nothing sent, when it's empty, longer than
// QWL_COMMENT_LEN characters, you're not signed in, or the queue refused it
// (the outcome says why) / one of the thread's taken down (comment_id <= 0
// ignored). Every thread held is asked for again once it lands.
qbool QWL_API_CommentPost(int match_id, int parent_id, const char *text);
void  QWL_API_CommentDelete(int comment_id);
// Your reaction on one of match_id's comments: emoji (qwl_emoji's index),
// -1 none (taken back). Shown at once (the thread held changed in place, not
// fetched till it lands), then the server's (the thread asked for again).
// A comment_id <= 0 or an emoji out of range is ignored.
void  QWL_API_CommentReact(int match_id, int comment_id, int emoji);
// ...your vote on it: 1 up, -1 down, 0 taken back; shown at once the same
// way. A comment_id <= 0 or a vote out of range is ignored.
void  QWL_API_CommentVote(int match_id, int comment_id, int vote);
qwl_outcome_t QWL_API_CommentsOutcome(void);

// A session's Play of the Game: GET /api/sessions/<id>/highlights — the
// moment picked across all its maps, and whether that pick is final (every
// map analysed, the series over: it won't change). Refetched every
// QWL_HL_POLL seconds while asked for (the caller stops asking once final);
// session_id <= 0: nothing asked (EMPTY).
#define QWL_HL_POLL    2
#define QWL_HL_SPAN    30.0f   // a moment longer than this isn't one (the parser refuses it: no Play of the Game)
#define QWL_HL_LEAD    2.0f    // it's played from this many seconds before the moment...
#define QWL_HL_TAIL    1.5f    // ...to this many after it
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;
	qbool final;
	qbool potg;                // there is one (else: nothing worth showing, or not analysed yet)
	int   match_id;            // its map's match (its demo)
	char  demo_url[256];       // its demo: the API's own path ("/api/matches/<id>/demo"), "" none to fetch
	float demo_offset;         // seconds into the demo the match's clock starts
	float start, end;          // the moment, seconds into the match (end > start, within QWL_HL_SPAN)
	char  player[40];          // whose (plain text: the demo's name, normalized)...
	int   user_id;             // ...their account (0 not known)
	int   report_id;           // the series' report: its last map recorded (MatchReport_Open; 0: none yet)
	char  error[QWL_ERROR_LEN];
} qwl_highlights_t;
void QWL_API_SessionHighlights(int session_id, qwl_highlights_t *out);

void QWL_API_Season(qwl_season_t *out);
void QWL_API_Seasons(qwl_seasons_t *out);
void QWL_API_SeasonMaps(qwl_season_maps_t *out);

#endif

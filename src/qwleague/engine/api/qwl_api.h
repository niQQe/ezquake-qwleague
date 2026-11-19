/*
QWLeague brain client — see qwl_api.c.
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

typedef struct {
	qwl_me_state_t state;
	int  id;   // the account's user id (0: not sent)
	char username[64];
	int elo;
	char country[8];
	char avatar_id[64];
	char cover_id[32];   // equipped cosmetics, "" = none (web defaults)
	char frame_id[32];
	char title_id[48];
	int career_wins;
	qbool is_admin;
	// The in-game name (ingame_nick): raw Quake charset bytes, 1-255, one char
	// each (the website's glyph picker's); "" when unset (the username stands).
	char nick[40];
	// Where you're matched (ping-based server selection): your home continent
	// ("eu", "na", "oce", "sa"; "" not picked yet, and no queueing till it is),
	// the one the server suggests till then (your last match's), and the most
	// ping you'll play on (ms).
	char continent[8], suggested_continent[8];
	int  ping_cap_ms;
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


typedef struct {
	char name[40];
	char country[4];
	char avatar[32];    // web avatar id ("avatar-14", "default-2", "" = default)
	char cover[32], frame[32];   // equipped cosmetics, "" = none
	int  elo, wins, losses, matches;
	char form[6];       // last results, oldest first: "WWWLW"
} qwl_lrow_t;

typedef enum { QWL_LADDER_EMPTY, QWL_LADDER_LOADING, QWL_LADDER_READY, QWL_LADDER_FAILED } qwl_ladder_state_t;

#define QWL_LADDER_MAX 50
typedef struct {
	qwl_ladder_state_t state;
	char key[96];
	int  gen;                   // bumped whenever the snapshot changes: copy only then
	char mode[16], region[8];   // which ladder: a mode on a continent (eu, na, oce, sa)...
	int  season;                // ...in a season (its id; 0: the one on now, live)
	int  total, count;
	qwl_lrow_t rows[QWL_LADDER_MAX];
	char error[QWL_ERROR_LEN];
} qwl_ladder_t;

// The ranked season on now (GET /api/season).
typedef struct {
	qwl_ladder_state_t state;
	char   key[96];
	int    gen;
	int    number;              // 0: none on
	char   name[48];
	double starts_at, ends_at;  // unix seconds; ends_at 0: no end set yet
	char   error[QWL_ERROR_LEN];
} qwl_season_t;

// Every season, newest first (GET /api/seasons): the ladder's season picker.
#define QWL_SEASONS_MAX 24
typedef struct { int id, number; qbool active; } qwl_season_item_t;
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
#define QWL_MAP_NAME   32       // a map's name, every one the API sends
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

// A game's type, as the site tells them apart (its gameType()): the solo
// ladder's, the premade-team ladder's (2on2at, 4on4at), Quick Play's (one
// map, no rating), a tournament fixture; a clan practice is none of those.
// QWL_GAME_TYPES: the four a feed filters by, their ids in qwl_gtype_ids.
typedef enum { QWL_GT_SOLO, QWL_GT_TEAM, QWL_GT_QP, QWL_GT_TOURNEY, QWL_GT_PRAC } qwl_gtype_t;
#define QWL_GAME_TYPES 4
extern const char *const qwl_gtype_ids[QWL_GAME_TYPES];   // (solo, team, qp, tourney)

// A player's profile: GET /api/user/<name>/stats?region=eu (per-mode
// ladder standing) + /api/user/<name>/matches (recent series) +
// .../achievements (how many earned, the first few).
#define QWL_PROFILE_MODES   7     // in qwl_profile_mode_ids order
#define QWL_PROFILE_MATCHES 50   // the web profile loads 50; summaries use the last 30 per mode
extern const char *qwl_profile_mode_ids[QWL_PROFILE_MODES];

typedef struct {
	int   elo, wins, losses, peak;
	int   rank, country_rank;      // 0 = unranked
	qbool played;
	float qwlr;                    // < 0 = none
} qwl_pmode_t;

typedef struct {
	int    id;
	double when;                   // unix time
	char   mode[16], map[QWL_MAP_NAME];
	char   maps[3][QWL_MAP_NAME];            // series maps, in play order
	int    map_count;
	char   opponents[64];          // the other side, comma separated
	int    frags, deaths;          // ours, in the map listed
	int    score_us, score_them;   // series score (or frags for single maps)
	int    elo_before, elo_after;  // ours, 0 = unrated
	qbool  won, ranked;            // ranked: counts toward our points trend
	float  qwlr;                   // < 0 = none
	qwl_gtype_t type;
} qwl_pmatch_t;

typedef struct {
	qwl_ladder_state_t state;      // EMPTY / LOADING / READY / FAILED (the stats: the rest says for itself)
	char  key[96];
	int   gen;                     // bumped whenever the snapshot changes: copy only then
	char  username[40], country[4], avatar[32], cover[32], frame[32], clan[24];
	char  twitch[48];
	struct { char name[24], team[24], slug[48]; } clans[2];   // [0] their 4on4 clan, [1] their 2on2; name "" none (team: raw QW text, UTF-8: 10 bytes, each up to 2)
	qbool is_admin;
	qbool achs_failed;             // READY, but the achievements didn't come: ach_* say nothing
	int   ach_total, ach_earned;
	char  ach_names[4][40];        // first earned ones
	double created_at;
	qbool online;
	qwl_pmode_t modes[QWL_PROFILE_MODES];
	qbool matches_failed;          // READY, but the matches didn't come: match_* say nothing
	int   match_total, match_count;
	qwl_pmatch_t matches[QWL_PROFILE_MATCHES];
	char  error[QWL_ERROR_LEN];
} qwl_profile_t;

// Shop: GET /api/shop/balance (runes + what this account owns), refetched
// when stale or after a purchase. Runes < 0 while unknown.
int   QWL_API_Runes(void);
qbool QWL_API_Owns(const char *cosmetic_id);
int   QWL_API_OwnedGen(void);   // bumped whenever what's owned comes back: redo what's made from QWL_API_Owns only then
// Buy (POST /api/shop/spend) / equip (POST /api/me/cosmetics, which takes all
// four ids: pass NULL to keep what's on). One action at a time; its outcome:
typedef enum { QWL_ACT_IDLE, QWL_ACT_BUSY, QWL_ACT_OK, QWL_ACT_FAILED } qwl_act_state_t;
void  QWL_API_Buy(const char *cosmetic_id);
void  QWL_API_Equip(const char *avatar_id, const char *cover_id, const char *frame_id);
qwl_act_state_t QWL_API_Action(char *msg, size_t n);   // message for OK / FAILED
void  QWL_API_ActionClear(void);
// What this account earned for a finished match: GET /api/shop/reward/<id>
// (id: the series' recorded match, its report's) — the ledger's own row, so
// the amount credited. runes 0: nothing (not paid — capped for the day, a
// forfeit, a test match, a fixture — or not landed yet: asked again every
// QWL_REWARD_POLL seconds while asked for). id <= 0, or no one signed in:
// nothing asked (*out zeroed: EMPTY). The account's (another account's
// answer dropped). Main thread.
#define QWL_REWARD_POLL 3
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;
	int   runes, balance;     // balance: the account's after it (-1: not said)
	char  event[40];          // the event that boosted it ("": none)...
	float multiplier;         // ...this many times (0: none)
	char  error[QWL_ERROR_LEN];
} qwl_reward_t;
void  QWL_API_MatchReward(int match_id, qwl_reward_t *out);

// Clans: GET /api/clans?mode= (the directory) and /api/clans/<mode>/<slug>.
#define QWL_CLANS_MAX     40
#define QWL_CLAN_BRIEF    6
#define QWL_CLAN_MEMBERS  12
#define QWL_CLAN_COUNTRIES 16
typedef struct { char username[40], avatar[32]; qbool online; } qwl_clan_brief_t;
typedef struct {
	int    id;
	char   name[48], team[32], slug[48], mode[8], country[4];   // team: raw QW text (colour chars)
	int    topcolor, bottomcolor;
	double created_at;
	int    member_count, online_count;
	char   tagline[200];
	int    brief_count;
	qwl_clan_brief_t brief[QWL_CLAN_BRIEF];
} qwl_clan_t;
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;            // bumped whenever the snapshot changes: copy only then
	char  mode[8];
	int   count, total_clans, total_members, total_online;
	qwl_clan_t clans[QWL_CLANS_MAX];
	int   country_count;
	char  country[QWL_CLAN_COUNTRIES][4];
	char  error[QWL_ERROR_LEN];
} qwl_clans_t;
typedef struct {
	int    user_id;
	char   username[40], avatar[32], cover[32], frame[32], country[4];
	double joined_at;
	qbool  online;
} qwl_member_t;
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;            // bumped whenever the snapshot changes: copy only then
	char  mode[8], slug[48];
	qwl_clan_t clan;
	char  info[300];
	int   captain_id, member_count;
	qwl_member_t members[QWL_CLAN_MEMBERS];
	char  error[QWL_ERROR_LEN];
} qwl_clan_detail_t;
// Snapshots, fetched on first ask and refreshed after a minute; out keeps its
// copy between frames (zeroed to begin with) and is refreshed only when the
// snapshot changes.
void QWL_API_Clans(const char *mode, qwl_clans_t *out);
void QWL_API_ClanDetail(const char *mode, const char *slug, qwl_clan_detail_t *out);

// Profile tabs, each a snapshot of one GET kept per key (player, mode, page),
// fetched on first ask and refreshed after a minute; state LOADING meanwhile.

// GET /api/user/<name>/career?mode=&type= — the Statistics tab: one game
// type's (a qwl_gtype_t of the four), or every type's together (-1).
#define QWL_WEAPONS     8      // lg rl gl sng ng ssg sg axe (strongest first)
#define QWL_WEAPON_RL   1      // rl's place in them
#define QWL_CAREER_ITEMS 7     // ra ya ga mh quad pent ring
#define QWL_CAREER_MAPS 16
extern const char *qwl_weapon_ids[QWL_WEAPONS];
extern const char *qwl_item_ids[QWL_CAREER_ITEMS];
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;            // bumped whenever the snapshot changes: copy only then
	int   matches, maps_played, kills, deaths, suicides, teamkills, spawn_frags;
	int   dmg_given, dmg_taken, dmg_self, dmg_team, efficiency, best_spree, best_quad_run;
	int   mvp_eligible, match_mvps, map_mvps;
	float kd, avg_frags, avg_taken_to_die;          // avg_taken_to_die < 0 = none
	struct { int attacks, hits, kills, accuracy; } weapons[QWL_WEAPONS];   // accuracy < 0 = none
	int   items[QWL_CAREER_ITEMS];
	float items_avg[QWL_CAREER_ITEMS];             // -1 = never in play, -2 = not sent
	int   control[2][4];                           // rl, lg x taken dropped enemy_kills xfer
	float control_avg[2][4];
	int   map_count;
	struct { char map[QWL_MAP_NAME]; int wins, losses, winrate, streak; } maps[QWL_CAREER_MAPS];
	char  error[QWL_ERROR_LEN];
} qwl_career_t;
void QWL_API_Career(const char *username, const char *mode, int season, int type, qwl_career_t *out);   // season: its id, 0 the live one

// GET /api/user/<name>/achievements — Mastery (families) and Achievements.
#define QWL_ACH_MAX   64
#define QWL_FAM_MAX   16
#define QWL_FAM_TIERS 6
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;            // bumped whenever the snapshot changes: copy only then
	int   count, earned;
	struct { char id[32], name[40], desc[112]; int rarity; qbool earned; } items[QWL_ACH_MAX];
	int   fam_count;
	struct {
		char id[24], name[32], unit[32];
		int  current, tier_count;
		struct { int threshold, rarity; } tiers[QWL_FAM_TIERS];
	} fams[QWL_FAM_MAX];
	char  error[QWL_ERROR_LEN];
} qwl_achs_t;
void QWL_API_Achievements(const char *username, qwl_achs_t *out);
// ...yours as they stand with match `match_id` counted: a snapshot of its own,
// first fetched once that match is recorded (match_id > 0; else none).
void QWL_API_AchievementsAfter(const char *username, int match_id, qwl_achs_t *out);

// GET /api/session/<id>/achievements — the achievements you unlocked in a
// session's games (a mastery tier isn't one: its family shows it), and
// whether any of its demos are still being read (more may come). Yours: a
// session you weren't in is a 404. Fresh for a few seconds.
#define QWL_SACH_MAX 16
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;            // bumped whenever the snapshot changes: copy only then
	int   count;
	qbool pending;
	struct { char id[32], name[40], desc[112]; int rarity; } items[QWL_SACH_MAX];
	char  error[QWL_ERROR_LEN];
} qwl_sachs_t;
void QWL_API_SessionAchievements(int session_id, qwl_sachs_t *out);   // session_id <= 0: none

// GET /api/user/<name>/relics — the trophy room, in the player's order.
#define QWL_RELICS_MAX 16
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;            // bumped whenever the snapshot changes: copy only then
	int   count;
	struct { char id[32], context[96]; double earned_at; } items[QWL_RELICS_MAX];
	char  error[QWL_ERROR_LEN];
} qwl_relics_t;
void QWL_API_Relics(const char *username, qwl_relics_t *out);

// Clips: GET /api/user/<name>/clips (a profile's) or /api/clips?sort=&mode=
// (the public feed). username NULL = the feed.
#define QWL_CLIPS_MAX 24
#define QWL_REACTIONS 7       // a clip's reactions, in qwl_reaction_ids order (the API's CLIP_REACTIONS)
extern const char *const qwl_reaction_ids[QWL_REACTIONS];
typedef struct {
	int    id, match_id, start_s, end_s, views, reactions;   // reactions: all of them
	int    rx[QWL_REACTIONS];  // each reaction's count
	int    mine;               // the one the signed-in player picked: an index, -1 none
	char   title[96], perspective[40], perspective_user[40], owner[40];
	char   map[QWL_MAP_NAME], mode[12], opponents[64];
	double created_at, received_at;
	qbool  is_public, has_demo;
} qwl_clip_t;
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;            // bumped whenever the snapshot changes: copy only then
	int   total, count;
	qwl_clip_t items[QWL_CLIPS_MAX];
	char  error[QWL_ERROR_LEN];
} qwl_clips_t;
void QWL_API_Clips(const char *username, const char *sort, const char *mode, qwl_clips_t *out);
// React to a clip (PUT /api/clips/<id>/reaction), r an index, -1 to take yours
// back (DELETE): every snapshot holding the clip shows it at once, then each
// is fetched again once the server has it.
void QWL_API_ClipReact(int clip_id, int r);
// Save a clip (POST /api/clips): a match's [start_s, end_s) on its clock,
// watched through perspective (a player's name, plain ASCII: the demo's
// spelling through Q_normalizetext, as the server folds it), titled title (an
// edit box's text). One at a time, its outcome kept for the account that
// saved it; once saved, the clips' snapshots are fetched again. False: not
// sent, the outcome as it was (signed out, one already on its way, a title
// blank or past QWL_CLIP_TITLE characters, no perspective, a range shorter
// than a second); true: BUSY, its outcome to follow (FAILED at once when no
// worker would take it). Main thread; nothing in c is kept.
#define QWL_CLIP_TITLE 80   // characters a title may have (the server's cap)
typedef struct {
	int   match_id, start_s, end_s;
	const char *perspective, *title;
	qbool is_public, overlay;   // overlay: the scoreboard over the picture when it plays
} qwl_clip_new_t;
typedef enum { QWL_CLIPSAVE_IDLE, QWL_CLIPSAVE_BUSY, QWL_CLIPSAVE_SAVED, QWL_CLIPSAVE_FAILED } qwl_clipsave_state_t;
typedef struct {
	qwl_clipsave_state_t state;
	int  clip_id;                 // SAVED: the new clip's
	char msg[QWL_ERROR_LEN];      // FAILED: why, for the player
} qwl_clipsave_t;
qbool          QWL_API_ClipSave(const qwl_clip_new_t *c);
qwl_clipsave_t QWL_API_ClipSaved(void);
void           QWL_API_ClipSaveClear(void);   // back to IDLE (one on its way: left to land)

// Recent games: GET /api/matches — every reported match, newest first, a
// page at a time, filtered by mode / region. A series is one item (its maps
// inside); a clan practice or tournament fixture carries the two clans.
#define QWL_FEED_MAX      20
#define QWL_FEED_PLAYERS  8
#define QWL_FEED_MAPS     5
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
	char  name[40], tag[16];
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
	char  stage[48];                                   // FINAL, SEMIFINAL, GROUP - ROUND 2 ...
	qbool final;
	qbool potm;                                        // a player of the match (team games only)
	char  potm_name[40], potm_username[40], potm_avatar[32], potm_cover[32], potm_frame[32];
	int   potm_team;
	float potm_rating;                                 // QWLR, < 0 = none
	int   potm_frags, potm_deaths, potm_damage, potm_maps;   // their totals over the series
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
	int   player_count;
	qwl_live_player_t players[QWL_FEED_PLAYERS];
	char  qtv[96];                                    // what qtvplay takes ("id@host:port", the host checked: safe to put in a command), "" = none
	qbool tournament, prac, clans;
	qwl_gtype_t type;
	qwl_feed_clan_t clan[2];
	char  event[64];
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
	char  name[40], tag[16];        // a clan's name and tag, or a player's name ("" tag)
	int   topcolor, bottomcolor;     // the kit, -1 = none
	int   seed;                     // a tournament seed, 0 = none
} qwl_up_side_t;
typedef struct {
	int   kind, status;             // QWL_UP_*
	double when;                    // kickoff, unix
	char  mode[16], region[8];
	int   bestof;
	qbool fixed;
	qwl_up_side_t side[2];
	char  event[64], stage[48];     // a tournament's name, its stage ("GROUP - ROUND 3")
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

// Notifications: GET /api/notifications (the bell), newest first, refreshed
// every 30 s. Marking them read and dismissing one change the snapshot at
// once; the request goes in the background.
#define QWL_NOTIF_MAX 40
typedef struct {
	int    id;
	char   kind[40], title[120], body[240];
	qbool  read;
	double created_at;
	int    match_id;                   // match_invalidated: its report, 0 = none
	char   tournament[64], tslug[48];  // the tournament it's about, "" = none
	double scheduled_at;               // *_match_scheduled: kickoff, 0 = none
	int    session_id;                 // *_match_ready: the lobby, 0 = none
	int    peer_id;                    // dm (the client's own toast): whose conversation, 0 = none
	int    invite_id;                  // custom_invite (the client's own toast): the invite, 0 = none
} qwl_notif_t;
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;
	int   count;
	qwl_notif_t items[QWL_NOTIF_MAX];
	char  error[QWL_ERROR_LEN];
} qwl_notifs_t;
void QWL_API_Notifs(qwl_notifs_t *out);
void QWL_API_NotifsRead(void);          // POST /api/notifications/read
void QWL_API_NotifRead(int id);         // POST /api/notifications/<id>/read
void QWL_API_NotifDismiss(int id);      // DELETE /api/notifications/<id>

// The site's broadcast (an admin's banner: maintenance, an outage, news):
// GET /api/system-message, public, refreshed every 30 s. `id` changes when
// it's edited (a dismissed one shows again); none: id 0.
typedef enum { QWL_SYSMSG_INFO, QWL_SYSMSG_WARNING, QWL_SYSMSG_CRITICAL } qwl_sysmsg_level_t;
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;
	int   id;
	qwl_sysmsg_level_t level;
	char  text[512];
	char  error[QWL_ERROR_LEN];
} qwl_sysmsg_t;
void QWL_API_SystemMessage(qwl_sysmsg_t *out);

// The changelog. GET /api/changelog/all, public: every entry published,
// newest first (the newest QWL_CHANGES_MAX here; the rest on the website).
// GET /api/changelog, signed in: `seen`, the newest version this player has
// acknowledged (POST /api/changelog/seen: all of them).
#define QWL_CHANGES_MAX 16
#define QWL_CHANGE_BODY 6144
typedef struct {
	int    version;
	double published_at;                // unix, 0 = unknown
	char   title[128];
	char   body[QWL_CHANGE_BODY];       // as written: the web's marks ("## ", "- ", **bold**...), cut if longer
} qwl_change_t;
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;
	int   count;
	qwl_change_t items[QWL_CHANGES_MAX];
	char  error[QWL_ERROR_LEN];
} qwl_changes_t;
void QWL_API_Changes(qwl_changes_t *out);
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;
	int   version, seen;                // the newest published; the newest this player has read
	char  error[QWL_ERROR_LEN];
} qwl_changes_seen_t;
void QWL_API_ChangesSeen(qwl_changes_seen_t *out);
void QWL_API_ChangesRead(void);         // every entry read: so here at once, then told

// Friends: GET /api/friends, the server's order (in a game, queueing, online,
// then by name): fetched again when the event stream says they changed, and
// every 30 s behind it (every 10 s while it's down).
#define QWL_FRIENDS_MAX 100
typedef struct {
	int   user_id;
	char  username[40], avatar[32];
	int   elo;
	qbool online, away, in_game, queueing;
	char  game_mode[16], game_kind[16];   // in a game: its mode ("4on4", "2on2at") and kind ("queue", "prac", "tournament")
	char  queue_modes[64];                // queueing: the modes, comma separated ("1on1,2on2")
} qwl_friend_t;
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;
	int   count;
	qwl_friend_t items[QWL_FRIENDS_MAX];
	char  error[QWL_ERROR_LEN];
} qwl_friends_t;
void QWL_API_Friends(qwl_friends_t *out);
void QWL_API_FriendRemove(int user_id);   // DELETE /api/friends/<user_id>: gone from the snapshot at once

// Friend requests to you: GET /api/friends/requests, newest first: when the
// event stream says one came, and every 60 s behind it (every 15 s while it's down).
#define QWL_FREQ_MAX 20
typedef struct { int id; double created_at; char username[40], avatar[32]; } qwl_freq_t;
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;
	int   count;
	qwl_freq_t items[QWL_FREQ_MAX];
	char  error[QWL_ERROR_LEN];
} qwl_freqs_t;
void QWL_API_FriendRequests(qwl_freqs_t *out);
void QWL_API_FriendAccept(int id);    // POST .../<id>/accept: gone from the requests at once, the friends fetched again
void QWL_API_FriendDecline(int id);   // POST .../<id>/decline

// Players by name: GET /api/players/search?q= (exact, then prefix, then the
// rest), a snapshot a query.
#define QWL_FIND_MAX 8
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;
	int   count;
	char  names[QWL_FIND_MAX][40];
	char  error[QWL_ERROR_LEN];
} qwl_find_t;
void QWL_API_FindPlayers(const char *q, qwl_find_t *out);

// Asking someone to be your friend: POST /api/friends/request. How the last
// one went (gen: bumped when it's answered): befriended when they had asked
// you already; failed with the server's reason.
typedef enum { QWL_FADD_IDLE, QWL_FADD_BUSY, QWL_FADD_SENT, QWL_FADD_FAILED } qwl_fadd_state_t;
typedef struct {
	qwl_fadd_state_t state;
	int   gen;
	qbool befriended;
	char  username[40];
	char  error[QWL_ERROR_LEN];
} qwl_fadd_t;
void       QWL_API_FriendAdd(const char *username);
qwl_fadd_t QWL_API_FriendAddResult(void);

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

// Direct messages (qwl_api_chat.c): this session's conversations with your
// friends, in memory only (gone when the client closes or the account
// changes; never written anywhere). Sent with POST /api/chat/dm; theirs come
// over the event stream. A message reaches a friend only while they're
// connected: one to a friend who isn't is marked OFFLINE, not kept for them.
#define QWL_CHAT_PEERS 12                        // conversations held (the quietest gives way to a new one)
#define QWL_CHAT_MSGS  100                       // messages a conversation holds (the oldest go first)
#define QWL_CHAT_LEN   300                       // characters a message may have (the server's cap)
#define QWL_CHAT_TEXT  (QWL_CHAT_LEN * 4 + 1)    // ...its bytes as UTF-8, at most, and its NUL
#define QWL_CHAT_ID    40                        // a message's client id (32 hex digits), its NUL
#define QWL_CHAT_PEEK  160                       // a conversation's last message, as the list (and its toast) shows it
#define QWL_CHAT_NAME  40                        // a friend's name, as the friends list has it, its NUL
typedef enum {
	QWL_CHAT_IN,        // theirs
	QWL_CHAT_SENDING,   // yours, on its way
	QWL_CHAT_SENT,      // yours, delivered
	QWL_CHAT_OFFLINE,   // yours, not delivered: they weren't connected
	QWL_CHAT_SLOW,      // yours, refused: sent too fast (429)
	QWL_CHAT_GHOST,     // yours, refused: you're appearing offline (409; go online to chat)
	QWL_CHAT_FAILED     // yours, not known to have gone: no answer, or the server's error
} qwl_chat_status_t;
typedef struct {
	qwl_chat_status_t status;
	double at;                      // when it was sent or came (the PC's time(): shown, never timed)
	char   client_id[QWL_CHAT_ID];  // yours: what a retry sends again
	char   text[QWL_CHAT_TEXT];     // UTF-8
} qwl_chat_msg_t;
// One conversation, oldest message first.
typedef struct {
	int   gen;                      // bumped on every change
	int   peer_id;                  // whose (0: none held for the id asked)
	char  peer[QWL_CHAT_NAME];
	int   count;
	qwl_chat_msg_t msgs[QWL_CHAT_MSGS];
} qwl_chat_thread_t;
typedef struct {
	int   peer_id;
	char  peer[QWL_CHAT_NAME];
	int   unread;                   // theirs since you last read it
	int   received;                 // theirs, ever this session (a new one: it went up)
	qbool last_mine;
	char  last[QWL_CHAT_PEEK];      // its last message, cut on a character
} qwl_chat_peer_t;
// Every conversation, the latest first.
typedef struct {
	int   gen;                      // bumped on every change
	int   count;
	int   unread;                   // over all of them
	qwl_chat_peer_t items[QWL_CHAT_PEERS];
} qwl_chat_list_t;
// Into out only when it changed (gen; out must start zeroed or hold an
// earlier answer: a thread is ~125 KB, so a caller keeps one, static). Main thread.
void  QWL_API_ChatList(qwl_chat_list_t *out);
void  QWL_API_ChatThread(int peer_id, qwl_chat_thread_t *out);
// text to a friend, trimmed, as UTF-8 (a byte that isn't, as the edit box's
// pasted ANSI, goes as '?', the way the field draws it): false, nothing sent,
// when it's empty, longer than QWL_CHAT_LEN characters, or you're not signed
// in. Shown at once as SENDING. Main thread.
qbool QWL_API_ChatSend(int peer_id, const char *peer, const char *text);
// One of yours that didn't go (OFFLINE, SLOW, GHOST, FAILED) sent again: a FAILED
// one under its own id (the server delivers it once, however often it's
// asked), the others as new. Anything else is ignored. Main thread.
void  QWL_API_ChatRetry(int peer_id, const char *client_id);
void  QWL_API_ChatRead(int peer_id);      // theirs in it read: its unread to 0. Main thread.

// A match report: GET /api/matches/<id> — the series (or the single map of a
// legacy match), every map's scoreboard from the KTX report, the awards.
#define QWL_MR_MAPS    5
#define QWL_MR_PLAYERS 8
typedef struct {
	char  name[40], username[40], avatar[32], frame[32], cover[32];
	int   team, frags, deaths, suicides, tk, given, taken, ew;
	int   ya, ra, mh, sg_h, sg_a, lg_h, lg_a, rl_t, rl_d, quad, pent, ring;
	int   kills[QWL_WEAPONS];  // each weapon's kills (qwl_weapon_ids' order)
	float rating;                  // < 0 = none
	int   elo_before, elo_after;   // 0 = unrated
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
	struct { char name[40], username[40], avatar[32], cover[32], frame[32]; int team, frags, deaths, maps, damage, rl_kills, ra, leads; float rating, eff, lg; } potm[4];
	// potm[].leads: bits of what they led the lobby in (QWL_LEAD_*)
	char  error[QWL_ERROR_LEN];
	int   unplayed_count;                           // the maps the vote drew that the series never needed (a sweep's decider), in play order
	char  unplayed[QWL_MR_MAPS][QWL_MAP_NAME];
} qwl_matchrep_t;
enum { QWL_LEAD_FRAGS = 1, QWL_LEAD_KD = 2, QWL_LEAD_EFF = 4, QWL_LEAD_DMG = 8, QWL_LEAD_LG = 16, QWL_LEAD_RL = 32, QWL_LEAD_RA = 64 };
void QWL_API_MatchReport(int id, qwl_matchrep_t *out);

// A session's Play of the Game: GET /api/sessions/<id>/highlights — the
// moment picked across all its maps, and whether that pick is final (every
// map analysed, the series over: it won't change). Refetched every
// QWL_HL_POLL seconds while asked for (the caller stops asking once final);
// session_id <= 0: nothing asked (EMPTY).
#define QWL_HL_POLL    2
#define QWL_HL_SPAN    30.0f   // a moment longer than this isn't one (the parser refuses it: no Play of the Game)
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
	char  player[40];          // whose (plain text: the demo's name, normalized)
	char  error[QWL_ERROR_LEN];
} qwl_highlights_t;
void QWL_API_SessionHighlights(int session_id, qwl_highlights_t *out);

// Tournaments (public): the list, one tournament, its divisions' standings,
// fixtures (every stage), playoff brackets and teams. Keyed snapshots as above.
#define QWL_TOURN_MAX   24
#define QWL_TDIV_MAX    4
#define QWL_TFIX_MAX    128
#define QWL_TTEAM_MAX   32
typedef struct {
	int    id, division_count, bestof_group, bestof_playoff, team_count;
	char   name[64], slug[64], mode[12], status[16], region[8];
	double starts_at, ends_at, signup_closes_at;
} qwl_tourn_t;
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;
	int   count;
	qwl_tourn_t items[QWL_TOURN_MAX];
	char  error[QWL_ERROR_LEN];
} qwl_tourns_t;
// A side of a fixture / a standings row: a clan (or, in 1on1, a player).
typedef struct {
	int  id, seed, division_id, topcolor, bottomcolor;
	char name[48], team[32], slug[48], username[40], avatar[32];
} qwl_tside_t;
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;
	qwl_tourn_t t;
	char  map_pool[8][QWL_MAP_NAME];
	int   map_count, div_count;
	struct { int id, ordinal, team_count, playoff_seeds; char name[32]; } divs[QWL_TDIV_MAX];
	char  rules[600];
	char  error[QWL_ERROR_LEN];
} qwl_tdetail_t;
typedef struct {
	int   id, division_id, round, winner, t1_maps, t2_maps, match_id, session_id;
	char  stage[12], status[16];
	double deadline;
	qwl_tside_t t1, t2;
} qwl_tfix_t;
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;
	int   count;
	qwl_tfix_t items[QWL_TFIX_MAX];
	char  error[QWL_ERROR_LEN];
} qwl_tfixes_t;
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;
	int   count;
	struct { int rank, wins, losses, map_wins, map_losses, played, frags_for, frags_against; qwl_tside_t side; } rows[QWL_TTEAM_MAX];
	char  error[QWL_ERROR_LEN];
} qwl_tstand_t;
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;
	int   rounds;                       // the first tree only (the division's main playoff)
	char  tree_name[32];
	int   per_round[6];
	qwl_tfix_t m[6][16];
	char  error[QWL_ERROR_LEN];
} qwl_tbracket_t;
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;
	int   count;
	struct { qwl_tside_t side; int roster_n; char roster[8][40]; char avatars[8][32]; } teams[QWL_TTEAM_MAX];
	char  error[QWL_ERROR_LEN];
} qwl_tteams_t;
void QWL_API_Tournaments(qwl_tourns_t *out);
void QWL_API_Tournament(const char *slug, qwl_tdetail_t *out);
void QWL_API_TStandings(const char *slug, int division_id, qwl_tstand_t *out);
void QWL_API_TFixtures(const char *slug, qwl_tfixes_t *out);
void QWL_API_TBracket(const char *slug, int division_id, qwl_tbracket_t *out);
void QWL_API_TTeams(const char *slug, qwl_tteams_t *out);

#include "qwl_clip.h"   // playing a clip in the engine: declared there, reached from here by upstream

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
// At quit, before curl is cleaned up (host.c): the event stream hung up, its
// worker waited on briefly. Main thread; safe to call twice.
void QWL_API_Shutdown(void);
// The event stream (GET /api/stream, qwl_api_events.c): held while a session
// is, kept up by itself; what brings direct messages, and word that your
// friends changed. REFUSED: the server turned this session down (signed out
// there); it waits for the next sign-in. Main thread.
typedef enum { QWL_EVENTS_OFF, QWL_EVENTS_CONNECTING, QWL_EVENTS_LIVE, QWL_EVENTS_RETRYING, QWL_EVENTS_REFUSED } qwl_events_state_t;
qwl_events_state_t QWL_API_EventsState(void);
// The cached profile of `username` into *out (state LOADING while it is
// fetched), only when it changed: out keeps its copy between frames (zeroed
// to begin with); refetched when a minute old. Its matches and achievements
// come with it, each saying when it didn't (matches_failed, achs_failed).
void QWL_API_Profile(const char *username, qwl_profile_t *out);
// Fetch `username`'s profile ahead (a name under the pointer); once it's in,
// true with their cover / frame ids so their art can be warmed too.
qbool QWL_API_ProfilePrefetch(const char *username, char *cover, char *frame, size_t n);
// A past season of theirs (`season`: its id): their standing in it, per mode
// (GET /api/user/<name>/stats?season_id=), and its last matches (.../matches?season_id=).
#define QWL_SEASON_MATCHES 40   // a season's points over it: its last this many (40 4on4s fit a response)
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;
	qwl_pmode_t modes[QWL_PROFILE_MODES];
	char  error[QWL_ERROR_LEN];
} qwl_pseason_t;
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;
	int   count;
	qwl_pmatch_t items[QWL_SEASON_MATCHES];
	char  error[QWL_ERROR_LEN];
} qwl_pmatches_t;
void QWL_API_ProfileSeason(const char *username, int season, qwl_pseason_t *out);
void QWL_API_ProfileSeasonMatches(const char *username, int season, qwl_pmatches_t *out);
// Public ladder (GET /api/leaderboard?mode=&region=eu). The cached snapshot
// for mode, region and season into out (state LOADING while it is fetched),
// only when it changed: out keeps its copy between frames (zeroed to begin
// with); refetched when a minute old.
void QWL_API_Ladder(const char *mode, const char *region, int season, qwl_ladder_t *out);   // season: its id, 0 the live one
void QWL_API_Season(qwl_season_t *out);
void QWL_API_Seasons(qwl_seasons_t *out);
void QWL_API_SeasonMaps(qwl_season_maps_t *out);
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
typedef struct { char map[QWL_MAP_NAME]; int picks, bans; float weight; signed char mine; } qwl_mm_map_t;   // weight: the draw's (the server's); mine: +1 your pick, -1 your ban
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
void QWL_API_Frame(void);                   // every frame (the exe's): what's due fetched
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

// A request on the API (the session's), its answer into buf; the HTTP status,
// else -1 with err set. Blocking: for worker threads (the clip player's).
long QWL_API_Get(const char *path, char *buf, size_t cap, char *err, size_t errn);
long QWL_API_Post(const char *path, char *buf, size_t cap, char *err, size_t errn);
// The client's own choices kept across runs (<basedir>/qwleague_prefs.json):
// a string by key ("" when unset); setting one writes the file.
const char *QWL_API_PrefGet(const char *key);
void QWL_API_PrefSet(const char *key, const char *value);
// Open a page of the website (path like "/changelog") in the system browser.
void QWL_API_OpenSite(const char *path);
// Open an absolute http(s) URL in the system browser.
void QWL_API_OpenURL(const char *url);
// Base URL we talk to (QWL_API env, else the saved session's, else qwleague.com).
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
// Sign in with email (or legacy nickname) + password — POST /api/login.
void QWL_API_Login(const char *identifier, const char *password);
// Sign in with "google" | "discord": opens the system browser, waits on a
// loopback port for the one-time code, exchanges it for a session.
void QWL_API_OAuth(const char *provider);
void QWL_API_CancelOAuth(void);
// Revoke server-side and forget locally.
void QWL_API_Logout(void);

// ---- voice (qwl_api_voice.c; voice itself: qwl_voice.h)

typedef enum { QWL_VTICKET_NONE, QWL_VTICKET_BUSY, QWL_VTICKET_READY, QWL_VTICKET_FAILED } qwl_vticket_state_t;
typedef struct {
	qwl_vticket_state_t state;
	int gen;                    // bumped on every change
	int session_id;             // what was asked for: 0 the lab
	char host[128];             // host, ticket, key: qwlv_join_t's sizes (qwl_voice_internal.h; asserted in qwl_voice.c)
	int port;
	char ticket[1024 + 1];      // QWLV_TICKET_MAX + 1
	unsigned char key[16];
	char error[128];
} qwl_voice_ticket_t;
// A ticket for the lab (0) or a match; its answer as QWL_API_VoiceTicketResult.
void QWL_API_VoiceTicket(int session_id);
qwl_voice_ticket_t QWL_API_VoiceTicketResult(void);

#endif

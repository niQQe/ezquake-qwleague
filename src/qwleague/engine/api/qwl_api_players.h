/*
QWLeague API client: the public interface's part for players: the ladder, a
profile and its tabs, clips (qwl_api_players.c). Part of qwl_api.h, which
includes it (after what it needs): include that, not this.
*/
#ifndef QWL_API_PLAYERS_H
#define QWL_API_PLAYERS_H

#ifndef QWL_API_H
#error "qwl_api_players.h is a part of qwl_api.h: include that"
#endif

typedef struct {
	char name[40];
	char country[4];
	char avatar[32];    // web avatar id ("avatar-14", "default-2", "" = default)
	char cover[32], frame[32];   // equipped cosmetics, "" = none
	int  elo, wins, losses, matches;   // elo 0: still in placement (the server sends none)
	qbool ranked;       // past placement: holds a place (else listed after, its place "?")
	char form[6];       // last results, oldest first: "WWWLW"
} qwl_lrow_t;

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

// A player's profile: GET /api/user/<name>/stats?region=eu (per-mode
// ladder standing) + /api/user/<name>/matches (recent series) +
// .../achievements (how many earned, the first few).
#define QWL_PROFILE_MODES   5     // in qwl_profile_mode_ids order (the ladders on now: the team ladders are retired, ADR 0011)
#define QWL_PROFILE_MATCHES 50   // the web profile loads 50; summaries use the last 30 per mode
extern const char *qwl_profile_mode_ids[QWL_PROFILE_MODES];

typedef struct {
	int   elo, wins, losses, peak;
	int   rank, country_rank;      // 0 = unranked
	qbool played;
	qbool placed;                  // played and past placement: its elo and tier are real (else elo 0, unsent)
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
	// [0] their 4on4 clan, [1] their 2on2; name "" none (team: raw QW text, its bytes)
	struct { char name[24], team[24], slug[48]; } clans[2];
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
// season: its id, 0 the live one, QWL_SEASON_ALL every one (the API's season_id=0, "All time").
#define QWL_SEASON_ALL (-1)
void QWL_API_Career(const char *username, const char *mode, int season, int type, qwl_career_t *out);

// GET /api/user/<name>/achievements — Mastery (families) and Achievements.
#define QWL_ACH_MAX   64
#define QWL_FAM_MAX   16
#define QWL_FAM_TIERS 6
// An achievement: earned, when (0: not said, as on a hidden one) and in which
// match (0: none, as a season's end grants one); else how far along a counted
// one is (target 0: not counted), current within 0..target.
typedef struct {
	char   id[32], name[40], desc[112];
	int    rarity;
	qbool  earned;
	double earned_at;
	int    match_id;
	int    current, target;
} qwl_ach_t;
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;            // bumped whenever the snapshot changes: copy only then
	int   count, earned;
	qwl_ach_t items[QWL_ACH_MAX];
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

// A trophy from the site's library, as a relic's row gives it: what
// qwl_trophy.c fetches it by. Checked by the parser: a key of 16 hex digits, a
// kind's own files, all of them, each no bigger than one may be.
#define QWL_TROPHY_FILES 4
typedef enum { QWL_TROPHY_NONE, QWL_TROPHY_MODEL, QWL_TROPHY_PICTURE } qwl_trophy_kind_t;
typedef struct { char name[16], sha256[65]; int bytes; } qwl_trophy_file_t;
typedef struct {
	qwl_trophy_kind_t kind;
	int   id;              // its files are at /api/trophies/<id>/<name>
	char  key[17];         // its own for good: a trophy's files never change
	int   count;
	qwl_trophy_file_t files[QWL_TROPHY_FILES];
} qwl_trophy_t;

// GET /api/user/<name>/relics — the trophy room, in the player's order. A
// tournament's relic brings its own name ("": the catalog's) and, when an
// admin picked a trophy for it, that one's rarity, light and files.
#define QWL_RELICS_MAX 16
typedef enum { QWL_RELIC_UNSET, QWL_RELIC_RARE, QWL_RELIC_EPIC, QWL_RELIC_LEGENDARY } qwl_relic_rarity_t;
typedef struct {
	char  id[32], context[96], name[64];
	double earned_at;
	qwl_relic_rarity_t rarity;   // UNSET: the catalog's
	int   light;                 // 0xrrggbb, -1: its rarity's
	qwl_trophy_t trophy;         // kind NONE: the catalog's art
} qwl_relic_t;
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;            // bumped whenever the snapshot changes: copy only then
	int   count;
	qwl_relic_t items[QWL_RELICS_MAX];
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
// Rename your clip (PATCH /api/clips/<id>): title as typed (an edit box's
// text, trimmed), shown at once in every snapshot holding the clip, each
// fetched again once the server's answered (refused: its old title back, why
// in QWL_API_ClipOutcome). A bad id, or a title blank or past QWL_CLIP_TITLE
// characters, is refused there at once, nothing sent. Main thread.
void          QWL_API_ClipRename(int clip_id, const char *title);
qwl_outcome_t QWL_API_ClipOutcome(void);   // the renames': refused (error_gen moves) or on their way (busy)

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

#endif

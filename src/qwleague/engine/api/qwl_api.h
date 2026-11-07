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
	int  delta;         // points change over the recent form window
	qbool has_delta;
} qwl_lrow_t;

typedef enum { QWL_LADDER_EMPTY, QWL_LADDER_LOADING, QWL_LADDER_READY, QWL_LADDER_FAILED } qwl_ladder_state_t;

#define QWL_LADDER_MAX 50
typedef struct {
	qwl_ladder_state_t state;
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

// A player's profile: GET /api/user/<name>/stats?region=eu (per-mode
// ladder standing) + /api/user/<name>/matches (recent series).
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
	int    skill_sum, skill_n;     // every player's points going in (avg skill level)
} qwl_pmatch_t;

typedef struct {
	qwl_ladder_state_t state;      // EMPTY / LOADING / READY / FAILED
	int   gen;                     // bumped whenever the snapshot changes
	char  username[40], country[4], avatar[32], cover[32], frame[32], clan[24];
	char  twitch[48], qw_wiki[48];
	struct { char name[24], team[24], slug[48]; } clans[2];   // [0] their 4on4 clan, [1] their 2on2; name "" none (team: raw QW text, UTF-8: 10 bytes, each up to 2)
	qbool is_admin;
	int   ach_total, ach_earned;
	char  ach_names[4][40], ach_rarity[4][12];   // first earned ones
	double created_at;
	qbool online;
	qwl_pmode_t modes[QWL_PROFILE_MODES];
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
	char  mode[8];
	int   count, total_clans, total_members, total_online;
	qwl_clan_t clans[QWL_CLANS_MAX];
	int   country_count;
	char  country[QWL_CLAN_COUNTRIES][4];
	int   country_n[QWL_CLAN_COUNTRIES];
	char  error[QWL_ERROR_LEN];
} qwl_clans_t;
typedef struct {
	int    user_id;
	char   username[40], avatar[32], cover[32], frame[32], country[4], role[16];
	double joined_at;
	qbool  online;
} qwl_member_t;
typedef struct {
	qwl_ladder_state_t state;
	char  mode[8], slug[48];
	qwl_clan_t clan;
	char  info[300];
	int   captain_id, member_count;
	qbool in_tournament;
	qwl_member_t members[QWL_CLAN_MEMBERS];
	char  error[QWL_ERROR_LEN];
} qwl_clan_detail_t;
// Snapshots, fetched on first ask and refreshed after a minute.
void QWL_API_Clans(const char *mode, qwl_clans_t *out);
void QWL_API_ClanDetail(const char *mode, const char *slug, qwl_clan_detail_t *out);

// Profile tabs, each a snapshot of one GET kept per key (player, mode, page),
// fetched on first ask and refreshed after a minute; state LOADING meanwhile.

// GET /api/user/<name>/career?mode= — the Statistics tab.
#define QWL_WEAPONS     8      // lg rl gl sng ng ssg sg axe (strongest first)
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
void QWL_API_Career(const char *username, const char *mode, int season, qwl_career_t *out);   // season: its id, 0 the live one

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
int  QWL_RarityIndex(const char *rarity);   // common 0 .. mythic 4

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
	char   map[QWL_MAP_NAME], mode[12], opponents[64], top_reaction[12];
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
void QWL_API_Feed(const char *mode, const char *region, int offset, qwl_feed_t *out);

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
	double started, live_at;                          // 0 = unknown
	int   bestof, score[2], map_index;                // series score in maps; the current map's index
	qbool fixed;
	int   map_count;
	char  maps[QWL_FEED_MAPS][QWL_MAP_NAME];
	int   map_winner[QWL_FEED_MAPS];                  // 0 = not finished
	int   map_score[QWL_FEED_MAPS][2];                // a finished map's frags, each side
	int   player_count;
	qwl_live_player_t players[QWL_FEED_PLAYERS];
	char  qtv[96];                                    // what qtvplay takes ("id@host:port"), "" = none
	qbool tournament, prac, clans;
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
// then by name), refreshed every 10 s (the client holds no event stream).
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

// Friend requests to you: GET /api/friends/requests, newest first, every 15 s.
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

// A match report: GET /api/matches/<id> — the series (or the single map of a
// legacy match), every map's scoreboard from the KTX report, the awards.
#define QWL_MR_MAPS    5
#define QWL_MR_PLAYERS 8
typedef struct {
	char  name[40], username[40], avatar[32], frame[32], cover[32];
	int   team, frags, deaths, suicides, tk, given, taken, ew;
	int   ya, ra, mh, sg_h, sg_a, lg_h, lg_a, rl_t, rl_k, rl_d, quad, pent, ring;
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
	qbool forfeit, test_match, official, team_mode;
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
	int   id, division_id, round, bracket_slot, tree_id, winner, t1_maps, t2_maps, match_id, session_id;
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

// Playing a clip in the engine (qwl_clip.c): resolve the match's demo, fetch it
// into <gamedir>/demos/qwl/, play it from the clip's start through the POV
// player's eyes, and come back to the QWLeague screen at its end.
typedef enum { QWL_CLIP_IDLE, QWL_CLIP_RESOLVING, QWL_CLIP_DOWNLOADING, QWL_CLIP_STARTING, QWL_CLIP_PLAYING, QWL_CLIP_FAILED } qwl_clip_state_t;
typedef struct {
	qwl_clip_state_t state;
	qwl_clip_t clip;
	float progress;          // download 0..1, playback 0..1 through the clip
	float clip_time;         // seconds into the clip while playing
	qbool assets;            // DOWNLOADING the models / map the replay needs, not the demo
	float length;            // the clip's seconds
	float speed;             // 0 = paused
	qbool ended;             // reached its end: paused there
	qbool live;              // PLAYING and the demo is on screen (not loading / seeking)
	char  error[128];
} qwl_clip_play_t;
void QWL_Clip_Play(const qwl_clip_t *clip);
void QWL_Clip_Cancel(void);       // stop resolving / downloading / playing
void QWL_Clip_Dismiss(void);      // forget a failure
// Replay controls (while QWL_Clip_Active()).
void QWL_Clip_Seek(float t);          // to t seconds into the clip
void QWL_Clip_SetSpeed(float speed);  // 0 pauses
void QWL_Clip_Follow(int slot);       // watch through cl.players[slot]'s eyes
int  QWL_Clip_Following(void);        // that slot, -1 while unknown
qwl_clip_play_t QWL_Clip_Status(void);
// Engine side: every frame (cl_main.c), and whether a replay is up (the
// QWLeague screen draws its controls over it then).
void  QWL_Clip_Frame(void);
qbool QWL_Clip_Active(void);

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
// Copies the cached profile of `username` into *out (state LOADING while it
// is fetched); refetches when the name changes or the copy is a minute old.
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
// Public ladder (GET /api/leaderboard?mode=&region=eu). Copies the cached
// snapshot for `mode` into out (state LOADING while it is fetched); refetches
// when the mode changes or the copy is older than a minute.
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
typedef struct { char map[QWL_MAP_NAME]; int winner; } qwl_mm_smap_t;   // a series' map, in play order; winner: its team (1, 2), 0 not played yet
typedef struct {
	qwl_mm_phase_t phase;
	int    gen;                              // bumped on every change
	char   modes[QWL_MM_MODES][16];          // the search the server holds
	int    n_modes, queue_size;
	double searching_since;                  // Sys_DoubleTime clock (as are the deadlines below, read off the server's own clock; 0: none)
	int    session_id;
	qwl_ss_t status;
	char   mode[16];
	int    bestof;                           // the series' maps (a best of 3: 3; 0 not said)
	double ready_deadline, vote_deadline, connect_deadline;
	float  ready_window, vote_window;        // the windows those deadlines close (seconds)
	int    n_players, my_team;
	qbool  clans;                            // a prac's or fixture's two clans (team 1 = clan[0]): their kits
	qwl_feed_clan_t clan[2];
	char   team_name[2][40];                 // a prac's or fixture's sides by name (a clan's; a solo entry's player), "" none
	qwl_mm_player_t players[QWL_MM_PLAYERS];
	int    n_pool, picks_per_player, bans_per_player, votes_cast, votes_expected;
	qwl_mm_map_t pool[QWL_POOL_MAPS];
	int    n_series;
	qwl_mm_smap_t series[QWL_MM_SERIES];    // the drawn maps (from spawning on), each one's winner as it's played
	char   server[64];                      // host:port, once active...
	char   token[48];                       // ...and your join token for it
	char   error[128];                      // the last action's failure ("" none)
} qwl_mm_t;
void QWL_API_Frame(void);                   // every frame (the exe's): what's due fetched
void QWL_API_Matchmaking(qwl_mm_t *out);
// Who's searching, each queue (GET /api/queue/stats, a few seconds fresh):
// players waiting per mode id ("1on1", "2on2at") on each continent (each
// counted once: matchmaking never pairs across continents) and on each server
// (region) they'd accept — a match forms on one server, so its count is how
// close a game there is. Only places with anyone on them are listed.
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
		char mode[16];
		int  n_continents, n_regions;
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
// Start, or change, the search: its modes, and the servers (region ids) you'd
// play on (none: the server's default).
void QWL_API_QueueJoin(const char *const *modes, int n, const char *const *regions, int n_regions);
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

// The account's in-game name set (raw charset bytes as qwl_me_t.nick, "" to
// clear: the username stands). The profile save takes every field, one left
// out cleared: the rest is read fresh from the server and sent back as it is.
// Its answer as QWL_API_NickResult: saved (and QWL_API_Me's nick with it), or
// failed with the server's reason (taken, a byte it won't have...).
typedef enum { QWL_NICK_IDLE, QWL_NICK_BUSY, QWL_NICK_SAVED, QWL_NICK_FAILED } qwl_nick_state_t;
typedef struct {
	qwl_nick_state_t state;
	char  error[96];
} qwl_nick_t;
void       QWL_API_SetNick(const char *nick);
qwl_nick_t QWL_API_NickResult(void);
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

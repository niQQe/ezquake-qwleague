/*
QWLeague API client: the public interface's part for clans: the directory,
a clan's page and what's on its tabs (its games, what it has coming, its
invites out, a prac challenge between two), your clans, and the changes a
clan's page makes (qwl_api_clans.c). Part of qwl_api.h, which includes it
(after what it needs): include that, not this.
*/
#ifndef QWL_API_CLANS_H
#define QWL_API_CLANS_H

#ifndef QWL_API_H
#error "qwl_api_clans.h is a part of qwl_api.h: include that"
#endif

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

// A clan's other side in a game, as its games and its schedule send it.
typedef struct {
	int  id, topcolor, bottomcolor;      // kit -1: unset
	char name[48], team[32], slug[48];   // team: raw QW text
} qwl_cfoe_t;

// A clan's past games: GET /api/clans/<id>/games?type=official|prac, newest
// first, told from its side; its newest `limit` of them asked for (a page
// more at a time).
#define QWL_CLAN_GAMES 60
typedef enum { QWL_CGAMES_OFFICIAL, QWL_CGAMES_PRAC } qwl_cgames_kind_t;
typedef struct {
	int    fixture_id, prac_id, match_id;   // match_id: its report (0: none, a forfeit's)
	int    map_wins, map_losses, bestof;
	int    result;                          // 1 won, -1 lost, 0 no winner
	double when;                            // played (a fixture's) or scheduled (a prac's); 0: not said
	char   status[12], tournament[48], tslug[48], division[32];
	qwl_cfoe_t foe;
} qwl_cgame_t;
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;
	int   count, total;                     // listed; the clan has in all
	qwl_cgame_t items[QWL_CLAN_GAMES];
	char  error[QWL_ERROR_LEN];
} qwl_cgames_t;

// What a clan has coming: GET /api/clans/<id>/upcoming, soonest first (its
// accepted pracs and tournament challenges); can_cancel is yours.
#define QWL_CLAN_UPCOMING 24
typedef struct {
	qbool  prac;                            // a prac's, else a tournament fixture's
	int    prac_id, fixture_id, challenge_id, bestof;
	qbool  fixed, can_cancel;               // fixed: a prac played in full (else to a clinch)
	double kickoff;
	char   tournament[48], tslug[48], division[32], stage[16];
	qwl_cfoe_t foe;
} qwl_cnext_t;
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;
	int   count;
	qwl_cnext_t items[QWL_CLAN_UPCOMING];
	char  error[QWL_ERROR_LEN];
} qwl_cupcoming_t;

// A clan's invites out (its captain's): GET /api/clans/<id>/invites.
#define QWL_CLAN_INVITES 16
typedef enum {
	QWL_CINV_PENDING,    // waiting on them
	QWL_CINV_APPROVAL,   // waiting on an admin (the clan's in a tournament)
	QWL_CINV_REFUSED     // an admin said no (cancel it to clear it)
} qwl_cinv_t;
typedef struct { int id, user_id; char username[40], avatar[32]; qwl_cinv_t status; } qwl_cinvite_t;
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;
	int   count;
	qwl_cinvite_t items[QWL_CLAN_INVITES];
	char  error[QWL_ERROR_LEN];
} qwl_cinvites_t;

// Your clans: GET /api/clans/mine: in each mode ([0] 4on4, [1] 2on2) its id
// (0: none) and whether you captain it.
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;
	struct { int id; qbool captain; } mode[2];
	char  error[QWL_ERROR_LEN];
} qwl_myclans_t;

// The open prac between your clan in a mode and another clan: GET
// /api/clans/<id>/prac-state (none: status QWL_PRAC_NONE).
#define QWL_PRAC_POOL 24
typedef enum { QWL_PRAC_NONE, QWL_PRAC_PENDING, QWL_PRAC_ACCEPTED, QWL_PRAC_LIVE } qwl_prac_t;
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;
	qbool can_challenge;                    // a new one may be sent now
	qwl_prac_t status;
	int   id, bestof, session_id, from;     // from: the clan that sent it
	qbool fixed;
	double kickoff;
	char  region[8];
	int   n_pool;
	char  pool[QWL_PRAC_POOL][QWL_MAP_NAME];
	char  error[QWL_ERROR_LEN];
} qwl_pracstate_t;

// What a prac challenge to a clan may pool: GET /api/clans/<id>/prac-map-options:
// every map offered, the season pools as presets, the default pick.
#define QWL_PRAC_MAPS    48
#define QWL_PRAC_PRESETS 6
typedef struct { char label[32]; int n; char maps[QWL_PRAC_POOL][QWL_MAP_NAME]; } qwl_prac_preset_t;
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;
	int   n_maps, n_presets, n_default;
	char  maps[QWL_PRAC_MAPS][QWL_MAP_NAME];
	qwl_prac_preset_t presets[QWL_PRAC_PRESETS];
	char  def[QWL_PRAC_POOL][QWL_MAP_NAME];
	char  error[QWL_ERROR_LEN];
} qwl_pracmaps_t;

// Snapshots as above (games and schedule: anyone's; the rest the account's,
// dropped when it changes); clan_id <= 0: nothing asked, out left as it is.
void QWL_API_ClanGames(int clan_id, qwl_cgames_kind_t kind, int limit, qwl_cgames_t *out);   // limit clamped to 1..QWL_CLAN_GAMES
void QWL_API_ClanUpcoming(int clan_id, qwl_cupcoming_t *out);
void QWL_API_ClanInvites(int clan_id, qwl_cinvites_t *out);
void QWL_API_MyClans(qwl_myclans_t *out);
void QWL_API_PracState(int clan_id, qwl_pracstate_t *out);
void QWL_API_PracMaps(int clan_id, qwl_pracmaps_t *out);

// A prac challenge as sent: best of 3 or 5, played in full or to a clinch,
// the continent (eu, na ...), its kickoff (unix), its maps.
typedef struct {
	int    bestof;
	qbool  fixed;
	char   region[8];
	double kickoff;
	int    n_pool;
	char   pool[QWL_PRAC_POOL][QWL_MAP_NAME];
} qwl_prac_ask_t;

// A clan page's changes, sent one at a time in order, what came of them in
// QWL_API_ClanOutcome; after each, what they changed asked for again. Bad
// input refused before anything's sent (said in the outcome). Main thread.
void QWL_API_ClanInvite(int clan_id, const char *username);
void QWL_API_ClanInviteCancel(int clan_id, int invite_id);
void QWL_API_ClanKick(int clan_id, int user_id);
void QWL_API_ClanTransfer(int clan_id, int user_id);   // makes them captain
void QWL_API_ClanLeave(int clan_id);
void QWL_API_ClanDisband(int clan_id);
void QWL_API_PracChallenge(int clan_id, const qwl_prac_ask_t *ask);
void QWL_API_PracAnswer(int prac_id, qbool accept);   // one sent to you; declining your own withdraws it
void QWL_API_PracCancel(int prac_id, const char *reason);   // a scheduled one, why said (QWL_TCANCEL_CHARS)
qwl_outcome_t QWL_API_ClanOutcome(void);

#endif

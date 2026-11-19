/*
QWLeague API client: the public interface's part for tournaments
(qwl_api_tourn.c). Part of qwl_api.h, which includes it (after what it
needs): include that, not this.
*/
#ifndef QWL_API_TOURN_H
#define QWL_API_TOURN_H

#ifndef QWL_API_H
#error "qwl_api_tourn.h is a part of qwl_api.h: include that"
#endif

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

#endif

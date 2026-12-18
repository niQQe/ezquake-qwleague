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
// fixtures (every stage), playoff brackets and teams. Keyed snapshots as
// above, fetched again when the event stream says a tournament changed.
#define QWL_TOURN_MAX   24
#define QWL_TDIV_MAX    4
#define QWL_TFIX_MAX    128
#define QWL_TTEAM_MAX   32
#define QWL_TPOOL_MAX   8        // a tournament's map pool
#define QWL_TROUNDS_MAX 6        // a bracket's rounds (64 teams)...
#define QWL_TROUND_MAX  16       // ...and one round's matches
#define QWL_TROSTER_MAX 8        // a team's roster as listed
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
	char name[48], team[32], slug[48], username[40], avatar[32];   // team: its tag, raw QW text
} qwl_tside_t;
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;
	qwl_tourn_t t;
	char  map_pool[QWL_TPOOL_MAX][QWL_MAP_NAME];
	int   map_count, div_count;
	struct { int id, ordinal, team_count, playoff_seeds; char name[32]; } divs[QWL_TDIV_MAX];
	char  rules[600];
	char  error[QWL_ERROR_LEN];
} qwl_tdetail_t;
// A fixture's open challenge (id 0: none): the team that raised it (a side's
// id), whether it's accepted (a match scheduled for its kickoff) or still
// waiting on the other team, and the kickoff it offers (Unix seconds).
typedef struct { int id, team; qbool accepted; double kickoff; } qwl_tchal_t;
typedef struct {
	int   id, division_id, round, winner, t1_maps, t2_maps, match_id, session_id;
	char  stage[12], status[16];
	char  session_status[16];     // its match's, once kickoff made one ("ready_check" ... "finished", "aborted")
	double deadline;
	qwl_tside_t t1, t2;
	qwl_tchal_t challenge;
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
	int   per_round[QWL_TROUNDS_MAX];
	qwl_tfix_t m[QWL_TROUNDS_MAX][QWL_TROUND_MAX];
	char  error[QWL_ERROR_LEN];
} qwl_tbracket_t;
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;
	int   count;
	struct {
		qwl_tside_t side;
		int  roster_n, captain;              // its captain's place in the roster, -1 none (1on1's: no captain)
		char roster[QWL_TROSTER_MAX][40], avatars[QWL_TROSTER_MAX][32], countries[QWL_TROSTER_MAX][4];
	} teams[QWL_TTEAM_MAX];
	char  error[QWL_ERROR_LEN];
} qwl_tteams_t;
void QWL_API_Tournaments(qwl_tourns_t *out);
void QWL_API_Tournament(const char *slug, qwl_tdetail_t *out);
void QWL_API_TStandings(const char *slug, int division_id, qwl_tstand_t *out);
void QWL_API_TFixtures(const char *slug, qwl_tfixes_t *out);
void QWL_API_TBracket(const char *slug, int division_id, qwl_tbracket_t *out);
void QWL_API_TTeams(const char *slug, qwl_tteams_t *out);

// Playing in one (qwl_api_challenge.c). A fixture is played once one of its
// two teams has challenged the other for a kickoff and that's accepted: its
// lobby opens a while before, any player on either roster joins it
// (QWL_API_LobbyJoin), and it plays as an arranged match (qwl_mm_t).
//
// Your entry in a tournament (GET /api/tournaments/<slug>/mine; the
// account's, keyed by slug): your team (a side's id, 0 none; a clan's, or
// your own in 1on1) and your role on it ("captain", "member"; "" none).
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;
	int   team_id;
	char  team[48], role[12];
	char  error[QWL_ERROR_LEN];
} qwl_tmine_t;
void QWL_API_TMine(const char *slug, qwl_tmine_t *out);
// The challenges waiting on your teams' answer, every tournament's (GET
// /api/tournaments/challenges/mine; the account's): who challenged (their
// side's name, the player who sent it), for which fixture and kickoff.
#define QWL_TINBOX_MAX 8
typedef struct {
	int    id, fixture_id, round;
	double kickoff;
	char   tslug[64], tournament[64], from[48], by[40];
} qwl_tinvite_t;
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;
	int   count;
	qwl_tinvite_t items[QWL_TINBOX_MAX];
	char  error[QWL_ERROR_LEN];
} qwl_tinbox_t;
void QWL_API_TChallenges(qwl_tinbox_t *out);
// The changes, each a request in the order asked: a challenge made on a
// fixture for a kickoff (Unix seconds, to come); one answered (accepted, or
// declined: your own team's declined is withdrawn); a scheduled match called
// off, saying why (1..QWL_TCANCEL_CHARS characters, typed: UTF-8 checked
// here). The tournaments held, and the challenges to you, fetched again
// after each; what came of them: QWL_API_TOutcome. Main thread.
#define QWL_TCANCEL_CHARS 300
void QWL_API_TChallenge(const char *slug, int fixture_id, double kickoff);
void QWL_API_TChallengeAnswer(const char *slug, int fixture_id, int challenge_id, qbool accept);
void QWL_API_TChallengeCancel(const char *slug, int fixture_id, int challenge_id, const char *reason);
qwl_outcome_t QWL_API_TOutcome(void);

#endif

/*
QWLeague API client: the public interface's part for statistics: a ladder's
and a tournament's players by their averages (qwl_api_stats.c). Part of
qwl_api.h, which includes it (after what it needs): include that, not this.
*/
#ifndef QWL_API_STATS_H
#define QWL_API_STATS_H

#ifndef QWL_API_H
#error "qwl_api_stats.h is a part of qwl_api.h: include that"
#endif

// What a player is measured by, and the board sorted by (the server sorts:
// a board is longer than a page of it). What's picked up and weapon control
// are averages per map it was in play on.
typedef enum {
	QWL_ST_RANK,                                            // their place on the ladder (a ladder's board only)
	QWL_ST_RATING, QWL_ST_EFF, QWL_ST_FRAGS, QWL_ST_KD,     // QWLR, efficiency in %, frags a map, K/D
	QWL_ST_SPREE, QWL_ST_QUAD_SPREE, QWL_ST_MATCHES,        // the longest streak, the longest on one quad; matches played
	QWL_ST_RL_TAKEN, QWL_ST_RL_KILLS, QWL_ST_RL_DROPPED, QWL_ST_RL_XFER,
	QWL_ST_LG_TAKEN, QWL_ST_LG_KILLS, QWL_ST_LG_DROPPED, QWL_ST_LG_XFER,
	QWL_ST_RA, QWL_ST_YA, QWL_ST_GA, QWL_ST_MH, QWL_ST_QUAD, QWL_ST_PENT, QWL_ST_RING,
	QWL_ST_COUNT
} qwl_stat_t;
#define QWL_STAT_NONE (-1e9f)   // a figure there's none of (unranked; never in play): below any there can be

typedef struct {
	char  name[40], avatar[32], country[4];
	char  team[48];              // their team in the tournament, "" none (a ladder's: always)
	float v[QWL_ST_COUNT];       // each figure, QWL_STAT_NONE none
} qwl_pstat_t;

// Whose statistics: a mode's ladder on a continent in a season (its id; 0:
// the one on now), or (slug not NULL) a tournament's, one division of it or
// (0) all of them.
typedef struct {
	const char *mode, *region;
	int         season;
	const char *slug;
	int         division;
} qwl_stats_of_t;

#define QWL_PSTATS_PAGE 50
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;
	int   total, count;          // everyone who qualifies; this page's
	int   min_maps;              // how many maps it takes to
	qwl_pstat_t rows[QWL_PSTATS_PAGE];
	char  error[QWL_ERROR_LEN];
} qwl_pstats_t;
// Who leads the board in one figure (count 0: no one's on it).
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;
	int   count;
	qwl_pstat_t who;
	char  error[QWL_ERROR_LEN];
} qwl_pleader_t;

// How a board is ordered: by which figure, and whether the least come first.
typedef struct { qwl_stat_t by; qbool least_first; } qwl_stat_sort_t;

// A board's page (0 the first) sorted so; its leader in `by`. A tournament's
// has no QWL_ST_RANK to sort by: read by efficiency. One whose request
// wouldn't fit whole (a slug escaped too long): failed, nothing asked. Main thread.
void QWL_API_PlayerStats(const qwl_stats_of_t *of, qwl_stat_sort_t sort, int page, qwl_pstats_t *out);
void QWL_API_StatLeader(const qwl_stats_of_t *of, qwl_stat_t by, qwl_pleader_t *out);

#endif

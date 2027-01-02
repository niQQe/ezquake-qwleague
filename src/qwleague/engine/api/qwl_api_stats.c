/*
QWLeague API client: statistics: a ladder's and a tournament's players by
their averages, a page of the board at a time, and who leads it. The client's
shape and the shared machinery: qwl_api_internal.h.
*/

#include "quakedef.h"
#include "qwl_api.h"
#include "qwl_api_internal.h"
#include "qwl_host.h"

// Where each figure is in a row (the object it's in: "" the row itself, an
// inner one's name, or two deep), its key there, and what the server sorts by.
static const struct { const char *in, *sub, *key, *sort; } figures[] = {
	{ "", "", "rank", "rank" },
	{ "", "", "rating", "rating" },
	{ "", "", "efficiency", "efficiency" },
	{ "", "", "avg_frags", "avg_frags" },
	{ "", "", "kd", "kd" },
	{ "", "", "best_spree", "best_spree" },
	{ "", "", "best_quad_run", "best_quad_run" },
	{ "", "", "matches", "matches" },
	{ "control", "rl", "taken", "rl_taken" },
	{ "control", "rl", "enemy_kills", "rl_enemy_kills" },
	{ "control", "rl", "dropped", "rl_dropped" },
	{ "control", "rl", "xfer", "rl_xfer" },
	{ "control", "lg", "taken", "lg_taken" },
	{ "control", "lg", "enemy_kills", "lg_enemy_kills" },
	{ "control", "lg", "dropped", "lg_dropped" },
	{ "control", "lg", "xfer", "lg_xfer" },
	{ "items", "", "ra", "item_ra" },
	{ "items", "", "ya", "item_ya" },
	{ "items", "", "ga", "item_ga" },
	{ "items", "", "mh", "item_mh" },
	{ "items", "", "quad", "item_quad" },
	{ "items", "", "pent", "item_pent" },
	{ "items", "", "ring", "item_ring" },
};
typedef char figures_are_all[sizeof(figures) / sizeof(figures[0]) == QWL_ST_COUNT ? 1 : -1];

static void ParseRow(json_t *e, qwl_pstat_t *o)
{
	int i;
	memset(o, 0, sizeof(*o));
	QWLA_CopyStr(e, "username", o->name, sizeof(o->name));
	QWLA_CopyStr(e, "avatar_id", o->avatar, sizeof(o->avatar));
	QWLA_CopyStr(e, "country", o->country, sizeof(o->country));
	QWLA_CopyStr(e, "team_name", o->team, sizeof(o->team));
	for (i = 0; i < QWL_ST_COUNT; i++) {
		json_t *at = figures[i].in[0] ? json_object_get(e, figures[i].in) : e;
		if (figures[i].sub[0]) at = json_object_get(at, figures[i].sub);
		o->v[i] = max(QWL_STAT_NONE, QWLA_JNum(at, figures[i].key, QWL_STAT_NONE));
	}
}

static void Parse_PStats(json_t *root, void *out)
{
	qwl_pstats_t *o = (qwl_pstats_t *)out;
	json_t *items = json_object_get(root, "items"), *e;
	size_t i;
	if (!json_is_array(items)) {   // not a board
		o->state = QWL_LADDER_FAILED;
		return;
	}
	o->min_maps = max(0, QWLA_JInt(root, "min_maps"));
	json_array_foreach(items, i, e) {
		if (o->count >= QWL_PSTATS_PAGE) { QWL_TableFull("statistics rows (QWL_PSTATS_PAGE)", QWL_PSTATS_PAGE); break; }
		ParseRow(e, &o->rows[o->count++]);
	}
	o->total = max(o->count, QWLA_JInt(root, "total"));
}

static void Parse_PLeader(json_t *root, void *out)
{
	qwl_pleader_t *o = (qwl_pleader_t *)out;
	json_t *items = json_object_get(root, "items");
	if (!json_is_array(items)) {
		o->state = QWL_LADDER_FAILED;
		return;
	}
	if (!json_array_size(items)) return;
	ParseRow(json_array_get(items, 0), &o->who);
	o->count = 1;
}

static qwla_cache_t kc_pstats = QWLA_CACHE(qwl_pstats_t, Parse_PStats);
static qwla_cache_t kc_pleader = QWLA_CACHE(qwl_pleader_t, Parse_PLeader);

// `limit` rows of a board from `offset`, sorted so: its key and its path.
typedef struct { qwl_stat_sort_t sort; int limit, offset; } cut_t;
#define STATS_PATH_LEN 256   // a board's path at most: what the cache holds (qwla_slot_t's)

// False: the path doesn't fit (a slug escaped past it), not to be asked for cut short.
static qbool BoardPath(const qwl_stats_of_t *of, cut_t c, char key[96], char path[STATS_PATH_LEN])
{
	char en[3 * 64], whose[16] = "";
	int by = bound(0, (int)c.sort.by, QWL_ST_COUNT - 1), n;
	if (of->slug && by == QWL_ST_RANK) by = QWL_ST_EFF;
	if (of->slug) {
		snprintf(key, 96, "%.63s|%d|%d|%d|%d", of->slug, of->division, by, c.sort.least_first, c.offset);
		n = snprintf(path, STATS_PATH_LEN, "/api/tournaments/%s/leaderboard?division_id=%d&sort=%s&order=%s&limit=%d&offset=%d",
		             QWLA_UrlName(en, sizeof(en), of->slug), max(0, of->division), figures[by].sort,
		             c.sort.least_first ? "asc" : "desc", c.limit, c.offset);
	}
	else {
		const char *region = QWLA_Continent(of->region) ? QWLA_Continent(of->region) : "eu";
		if (of->season > 0) snprintf(whose, sizeof(whose), "%d", of->season);
		// (the '/': never a slug's)
		snprintf(key, 96, "/%.15s|%s|%s|%d|%d|%d", of->mode, region, whose, by, c.sort.least_first, c.offset);
		n = snprintf(path, STATS_PATH_LEN, "/api/stats/players?mode=%s&region=%s%s%s&sort=%s&order=%s&limit=%d&offset=%d",
		             QWLA_UrlName(en, sizeof(en), of->mode), region, whose[0] ? "&season_id=" : "", whose, figures[by].sort,
		             c.sort.least_first ? "asc" : "desc", c.limit, c.offset);
	}
	return n >= 0 && n < STATS_PATH_LEN;
}

// out refused: failed, said so (a board BoardPath can't ask for). A macro:
// either snapshot's type.
#define STATS_REFUSE(out) do { \
		memset((out), 0, sizeof(*(out))); \
		(out)->state = QWL_LADDER_FAILED; \
		strlcpy((out)->error, "This board can't be asked for.", sizeof((out)->error)); \
	} while (0)

void QWL_API_PlayerStats(const qwl_stats_of_t *of, qwl_stat_sort_t sort, int page, qwl_pstats_t *out)
{
	char key[96], path[STATS_PATH_LEN];
	cut_t c = { { QWL_ST_EFF, false }, QWL_PSTATS_PAGE, 0 };
	c.sort = sort;
	c.offset = bound(0, page, 9999) * QWL_PSTATS_PAGE;
	if (BoardPath(of, c, key, path)) QWLA_CacheGet(&kc_pstats, key, path, out);
	else STATS_REFUSE(out);
}

void QWL_API_StatLeader(const qwl_stats_of_t *of, qwl_stat_t by, qwl_pleader_t *out)
{
	char key[96], path[STATS_PATH_LEN];
	cut_t c = { { QWL_ST_EFF, false }, 1, 0 };
	c.sort.by = by;
	if (BoardPath(of, c, key, path)) QWLA_CacheGet(&kc_pleader, key, path, out);
	else STATS_REFUSE(out);
}

/*
QWLeague API client: tournaments: the list, one, its standings, fixtures,
bracket and teams (playing in one: qwl_api_challenge.c). The client's shape
and the shared machinery: qwl_api_internal.h.
*/

#include "quakedef.h"
#include "qwl_api.h"
#include "qwl_api_internal.h"
#include "qwl_host.h"

static void ParseTourn(json_t *e, qwl_tourn_t *o)
{
	memset(o, 0, sizeof(*o));
	o->id = QWLA_JInt(e, "id");
	o->division_count = QWLA_JInt(e, "division_count");
	o->bestof_group = QWLA_JInt(e, "bestof_group");
	o->bestof_playoff = QWLA_JInt(e, "bestof_playoff");
	o->team_count = QWLA_JInt(e, "team_count");
	QWLA_CopyStr(e, "name", o->name, sizeof(o->name));
	QWLA_CopyStr(e, "slug", o->slug, sizeof(o->slug));
	QWLA_CopyStr(e, "mode", o->mode, sizeof(o->mode));
	QWLA_CopyStr(e, "status", o->status, sizeof(o->status));
	QWLA_CopyStr(e, "region", o->region, sizeof(o->region));
	o->starts_at = (double)json_integer_value(json_object_get(e, "starts_at"));
	o->ends_at = (double)json_integer_value(json_object_get(e, "ends_at"));
	o->signup_closes_at = (double)json_integer_value(json_object_get(e, "signup_closes_at"));
}

void QWLA_ParseTSide(json_t *e, qwl_tside_t *o)
{
	json_t *clan = json_object_get(e, "clan"), *pl = json_object_get(e, "player");
	memset(o, 0, sizeof(*o));
	QWLA_ParseKit(clan, &o->topcolor, &o->bottomcolor);   // (a player, or no side yet: none)
	if (!e || json_is_null(e)) return;
	o->id = QWLA_JInt(e, "id");
	o->seed = QWLA_JInt(e, "seed");
	o->division_id = QWLA_JInt(e, "division_id");
	if (clan && !json_is_null(clan)) {
		QWLA_CopyStr(clan, "name", o->name, sizeof(o->name));
		QWLA_CopyBytes(clan, "team", o->team, sizeof(o->team));
		QWLA_CopyStr(clan, "slug", o->slug, sizeof(o->slug));
	}
	if (pl && !json_is_null(pl)) {
		QWLA_CopyStr(pl, "username", o->username, sizeof(o->username));
		QWLA_CopyStr(pl, "avatar_id", o->avatar, sizeof(o->avatar));
		if (!o->name[0]) strlcpy(o->name, o->username, sizeof(o->name));
	}
}

// A fixture's open challenge (none, or one neither pending nor accepted: id 0).
static void ParseChallenge(json_t *c, qwl_tchal_t *o)
{
	char st[12];
	memset(o, 0, sizeof(*o));
	QWLA_CopyStr(c, "status", st, sizeof(st));
	if (strcmp(st, "pending") && strcmp(st, "accepted")) return;
	o->id = max(0, QWLA_JInt(c, "id"));
	o->team = QWLA_JInt(c, "initiator_team_id");
	o->accepted = !strcmp(st, "accepted");
	o->kickoff = QWLA_MMTime(c, "scheduled_at");
}

#define TFIX_ROUND_MAX 64   // a fixture's round at most (the event page walks its group rounds 1..the highest, a frame)

#define TFIX_MAPS_MAX  99   // ...the maps a side can have taken in it (what adds them up can't overflow)
#define TSTAND_MAX     1000000   // a standings figure at most (the same: they're taken from each other)

static void ParseFix(json_t *e, qwl_tfix_t *o)
{
	memset(o, 0, sizeof(*o));
	o->id = QWLA_JInt(e, "id");
	o->division_id = QWLA_JInt(e, "division_id");
	o->round = bound(0, QWLA_JInt(e, "round"), TFIX_ROUND_MAX);
	o->winner = QWLA_JInt(e, "winner_team_id");
	o->t1_maps = bound(0, QWLA_JInt(e, "t1_map_wins"), TFIX_MAPS_MAX);
	o->t2_maps = bound(0, QWLA_JInt(e, "t2_map_wins"), TFIX_MAPS_MAX);
	o->match_id = QWLA_JInt(e, "match_id");
	o->session_id = QWLA_JInt(e, "session_id");
	o->deadline = (double)json_integer_value(json_object_get(e, "deadline"));
	QWLA_CopyStr(e, "stage", o->stage, sizeof(o->stage));
	QWLA_CopyStr(e, "status", o->status, sizeof(o->status));
	QWLA_CopyStr(e, "session_status", o->session_status, sizeof(o->session_status));
	QWLA_ParseTSide(json_object_get(e, "team1"), &o->t1);
	QWLA_ParseTSide(json_object_get(e, "team2"), &o->t2);
	ParseChallenge(json_object_get(e, "challenge"), &o->challenge);
}

static void Parse_Tourns(json_t *r, void *out)
{
	qwl_tourns_t *o = (qwl_tourns_t *)out;
	json_t *e;
	size_t i;
	json_array_foreach(json_object_get(r, "items"), i, e) {
		if (o->count >= QWL_TOURN_MAX) { QWL_TableFull("tournaments (QWL_TOURN_MAX)", QWL_TOURN_MAX); break; }
		ParseTourn(e, &o->items[o->count++]);
	}
}

static void Parse_TDetail(json_t *r, void *out)
{
	qwl_tdetail_t *o = (qwl_tdetail_t *)out;
	json_t *e, *tr;
	size_t i, k;
	ParseTourn(r, &o->t);
	json_array_foreach(json_object_get(r, "map_pool"), i, e) {
		if (!json_is_string(e)) continue;
		if (o->map_count >= QWL_TPOOL_MAX) { QWL_TableFull("a tournament's map pool (QWL_TPOOL_MAX)", QWL_TPOOL_MAX); break; }
		strlcpy(o->map_pool[o->map_count++], json_string_value(e), sizeof(o->map_pool[0]));
	}
	json_array_foreach(json_object_get(r, "divisions"), i, e) {
		if (o->div_count >= QWL_TDIV_MAX) { QWL_TableFull("a tournament's divisions (QWL_TDIV_MAX)", QWL_TDIV_MAX); break; }
		o->divs[o->div_count].id = QWLA_JInt(e, "id");
		o->divs[o->div_count].ordinal = QWLA_JInt(e, "ordinal");
		o->divs[o->div_count].team_count = QWLA_JInt(e, "team_count");
		QWLA_CopyStr(e, "name", o->divs[o->div_count].name, sizeof(o->divs[0].name));
		json_array_foreach(json_object_get(e, "playoff_trees"), k, tr) {
			o->divs[o->div_count].playoff_seeds = max(o->divs[o->div_count].playoff_seeds, QWLA_JInt(tr, "seed_end"));
		}
		o->div_count++;
	}
	QWLA_CopyStr(r, "rules_md", o->rules, sizeof(o->rules));
}

static void Parse_TStand(json_t *r, void *out)
{
	qwl_tstand_t *o = (qwl_tstand_t *)out;
	json_t *e;
	size_t i;
	json_array_foreach(json_object_get(r, "standings"), i, e) {
		if (o->count >= QWL_TTEAM_MAX) { QWL_TableFull("a tournament's teams (QWL_TTEAM_MAX)", QWL_TTEAM_MAX); break; }
		o->rows[o->count].rank = QWLA_JInt(e, "rank");
		o->rows[o->count].wins = bound(-TSTAND_MAX, QWLA_JInt(e, "wins"), TSTAND_MAX);
		o->rows[o->count].losses = bound(-TSTAND_MAX, QWLA_JInt(e, "losses"), TSTAND_MAX);
		o->rows[o->count].map_wins = bound(-TSTAND_MAX, QWLA_JInt(e, "map_wins"), TSTAND_MAX);
		o->rows[o->count].map_losses = bound(-TSTAND_MAX, QWLA_JInt(e, "map_losses"), TSTAND_MAX);
		o->rows[o->count].played = bound(-TSTAND_MAX, QWLA_JInt(e, "played"), TSTAND_MAX);
		o->rows[o->count].frags_for = bound(-TSTAND_MAX, QWLA_JInt(e, "frags_for"), TSTAND_MAX);
		o->rows[o->count].frags_against = bound(-TSTAND_MAX, QWLA_JInt(e, "frags_against"), TSTAND_MAX);
		QWLA_ParseTSide(json_object_get(e, "team"), &o->rows[o->count].side);
		o->count++;
	}
}

static void Parse_TFixes(json_t *r, void *out)
{
	qwl_tfixes_t *o = (qwl_tfixes_t *)out;
	json_t *e;
	size_t i;
	json_array_foreach(json_object_get(r, "items"), i, e) {
		if (o->count >= QWL_TFIX_MAX) { QWL_TableFull("a tournament's fixtures (QWL_TFIX_MAX)", QWL_TFIX_MAX); break; }
		ParseFix(e, &o->items[o->count++]);
	}
}

static void Parse_TBracket(json_t *r, void *out)
{
	qwl_tbracket_t *o = (qwl_tbracket_t *)out;
	json_t *tree = json_array_get(json_object_get(r, "trees"), 0), *round, *e;
	size_t i, k;
	if (!tree) return;
	QWLA_CopyStr(tree, "name", o->tree_name, sizeof(o->tree_name));
	json_array_foreach(json_object_get(tree, "rounds"), i, round) {
		if (o->rounds >= QWL_TROUNDS_MAX) { QWL_TableFull("a bracket's rounds (QWL_TROUNDS_MAX)", QWL_TROUNDS_MAX); break; }
		json_array_foreach(round, k, e) {
			if (o->per_round[o->rounds] >= QWL_TROUND_MAX) {
				QWL_TableFull("a bracket round's matches (QWL_TROUND_MAX)", QWL_TROUND_MAX);
				break;
			}
			ParseFix(e, &o->m[o->rounds][o->per_round[o->rounds]++]);
		}
		o->rounds++;
	}
}

// A team's roster: its players, and which of them is its captain.
static void ParseRoster(json_t *e, qwl_tteams_t *o, int t)
{
	int captain = QWLA_JInt(json_object_get(e, "clan"), "captain_id");
	json_t *p;
	size_t k;
	o->teams[t].captain = -1;
	json_array_foreach(json_object_get(e, "roster"), k, p) {
		int n = o->teams[t].roster_n;
		if (n >= QWL_TROSTER_MAX) { QWL_TableFull("a tournament team's roster (QWL_TROSTER_MAX)", QWL_TROSTER_MAX); break; }
		QWLA_CopyStr(p, "username", o->teams[t].roster[n], sizeof(o->teams[0].roster[0]));
		QWLA_CopyStr(p, "avatar_id", o->teams[t].avatars[n], sizeof(o->teams[0].avatars[0]));
		QWLA_CopyStr(p, "country", o->teams[t].countries[n], sizeof(o->teams[0].countries[0]));
		if (captain > 0 && QWLA_JInt(p, "user_id") == captain) o->teams[t].captain = n;
		o->teams[t].roster_n++;
	}
}

static void Parse_TTeams(json_t *r, void *out)
{
	qwl_tteams_t *o = (qwl_tteams_t *)out;
	json_t *e;
	size_t i;
	json_array_foreach(json_object_get(r, "items"), i, e) {
		if (o->count >= QWL_TTEAM_MAX) { QWL_TableFull("a tournament's teams (QWL_TTEAM_MAX)", QWL_TTEAM_MAX); break; }
		QWLA_ParseTSide(e, &o->teams[o->count].side);
		ParseRoster(e, o, o->count);
		o->count++;
	}
}

static qwla_cache_t kc_tourns = QWLA_CACHE(qwl_tourns_t, Parse_Tourns);
static qwla_cache_t kc_tdetail = QWLA_CACHE(qwl_tdetail_t, Parse_TDetail);
static qwla_cache_t kc_tstand = QWLA_CACHE(qwl_tstand_t, Parse_TStand);       // keyed by tournament and division
static qwla_cache_t kc_tfixes = QWLA_CACHE(qwl_tfixes_t, Parse_TFixes);
static qwla_cache_t kc_tbracket = QWLA_CACHE(qwl_tbracket_t, Parse_TBracket);   // ...as the standings are
static qwla_cache_t kc_tteams = QWLA_CACHE(qwl_tteams_t, Parse_TTeams);

void QWL_API_Tournaments(qwl_tourns_t *out)
{
	char path[96];
	snprintf(path, sizeof(path), "/api/tournaments?limit=%d&offset=0", QWL_TOURN_MAX);
	QWLA_CacheGet(&kc_tourns, "all", path, out);
}

void QWL_API_Tournament(const char *slug, qwl_tdetail_t *out)
{
	char path[160], en[128];
	snprintf(path, sizeof(path), "/api/tournaments/%s", QWLA_UrlName(en, sizeof(en), slug));
	QWLA_CacheGet(&kc_tdetail, slug, path, out);
}

void QWL_API_TStandings(const char *slug, int division_id, qwl_tstand_t *out)
{
	char key[96], path[256], en[3 * 64];
	snprintf(key, sizeof(key), "%s|%d", slug, division_id);
	snprintf(path, sizeof(path), "/api/tournaments/%s/divisions/%d/standings", QWLA_UrlName(en, sizeof(en), slug), division_id);
	QWLA_CacheGet(&kc_tstand, key, path, out);
}

void QWL_API_TFixtures(const char *slug, qwl_tfixes_t *out)
{
	char path[200], en[128];
	snprintf(path, sizeof(path), "/api/tournaments/%s/fixtures?stage=all", QWLA_UrlName(en, sizeof(en), slug));
	QWLA_CacheGet(&kc_tfixes, slug, path, out);
}

void QWL_API_TBracket(const char *slug, int division_id, qwl_tbracket_t *out)
{
	char key[96], path[256], en[3 * 64];
	snprintf(key, sizeof(key), "%s|%d", slug, division_id);
	snprintf(path, sizeof(path), "/api/tournaments/%s/divisions/%d/bracket", QWLA_UrlName(en, sizeof(en), slug), division_id);
	QWLA_CacheGet(&kc_tbracket, key, path, out);
}

void QWL_API_TTeams(const char *slug, qwl_tteams_t *out)
{
	char path[200], en[128];
	snprintf(path, sizeof(path), "/api/tournaments/%s/teams", QWLA_UrlName(en, sizeof(en), slug));
	QWLA_CacheGet(&kc_tteams, slug, path, out);
}

void QWLA_TournStaleLocked(void)
{
	qwla_cache_t *const kinds[] = { &kc_tourns, &kc_tdetail, &kc_tstand, &kc_tfixes, &kc_tbracket, &kc_tteams };
	int k, i;
	for (k = 0; k < (int)(sizeof(kinds) / sizeof(kinds[0])); k++)
		for (i = 0; i < QWLA_CACHE_SLOTS; i++) if (kinds[k]->slot[i].data) QWLA_CacheEdited(&kinds[k]->slot[i], true);
}

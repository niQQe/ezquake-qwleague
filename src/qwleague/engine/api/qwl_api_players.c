/*
QWLeague API client: the ladder, players' profiles, a profile's tabs (career,
achievements, relics) and clips. The client's shape and
the shared machinery: qwl_api_internal.h.
*/

#include "quakedef.h"
#include "qwl_api.h"
#include "qwl_api_internal.h"
#include "qwl_host.h"

// ---------------------------------------------------------------------------
// the ladder: a snapshot per ladder (mode, continent, season), so flipping
// between them is instant once seen

static void Parse_Ladder(json_t *root, void *o)
{
	qwl_ladder_t *L = (qwl_ladder_t *)o;
	json_t *items = json_object_get(root, "items"), *e;
	size_t i;
	if (!json_is_array(items)) {   // not a ladder
		L->state = QWL_LADDER_FAILED;
		return;
	}
	L->total = QWLA_JInt(root, "total");
	json_array_foreach(items, i, e) {
		json_t *form = json_object_get(e, "form");
		qwl_lrow_t *r;
		size_t k;
		if (L->count >= QWL_LADDER_MAX) { QWL_TableFull("ladder rows (QWL_LADDER_MAX)", QWL_LADDER_MAX); break; }
		r = &L->rows[L->count++];
		QWLA_CopyStr(e, "username", r->name, sizeof(r->name));
		QWLA_CopyStr(e, "country", r->country, sizeof(r->country));
		QWLA_CopyStr(e, "avatar_id", r->avatar, sizeof(r->avatar));
		QWLA_CopyStr(e, "cover_id", r->cover, sizeof(r->cover));
		QWLA_CopyStr(e, "frame_id", r->frame, sizeof(r->frame));
		r->elo = QWLA_JInt(e, "elo");
		r->ranked = !json_is_false(json_object_get(e, "ranked"));   // (a past season's archive: all ranked, unsaid)
		r->wins = QWLA_JInt(e, "wins");
		r->losses = QWLA_JInt(e, "losses");
		r->matches = QWLA_JInt(e, "matches");
		for (k = 0; json_is_array(form) && k < json_array_size(form) && k < 5; k++) {
			const char *f = json_string_value(json_array_get(form, k));
			r->form[k] = f ? f[0] : '-';
		}
	}
}

static qwla_cache_t kc_ladder = QWLA_CACHE(qwl_ladder_t, Parse_Ladder);

const char *QWLA_Continent(const char *c)
{
	static const char *const continents[] = { "eu", "na", "oce", "sa" };   // (the API's CONTINENTS)
	int i;
	for (i = 0; i < (int)(sizeof(continents) / sizeof(continents[0])); i++) if (!strcmp(c, continents[i])) return continents[i];
	return NULL;
}

// A mode's ladder on a continent (eu, na, oce, sa; anything else: eu), in a
// season (its id; 0, or below: the one on now).
void QWL_API_Ladder(const char *mode, const char *region, int season, qwl_ladder_t *out)
{
	char key[96], path[256];
	region = QWLA_Continent(region) ? QWLA_Continent(region) : "eu";
	season = max(0, season);
	snprintf(key, sizeof(key), "%s|%s|%d", mode, region, season);
	if (season > 0) snprintf(path, sizeof(path), "/api/leaderboard?mode=%s&region=%s&season_id=%d&limit=%d", mode, region, season, QWL_LADDER_MAX);
	else snprintf(path, sizeof(path), "/api/leaderboard?mode=%s&region=%s&limit=%d", mode, region, QWL_LADDER_MAX);
	QWLA_CacheGet(&kc_ladder, key, path, out);
	strlcpy(out->mode, mode, sizeof(out->mode));   // which ladder it is, on its way too
	strlcpy(out->region, region, sizeof(out->region));
	out->season = season;
}

// ---------------------------------------------------------------------------
// profile (public): its stats, its last matches and its achievements, one
// snapshot a player (the one up, the ones about to be: a hovered name is
// fetched ahead, so opening it is instant)

const char *qwl_profile_mode_ids[QWL_PROFILE_MODES] = { "1on1", "aim", "2on2", "4on4", "4on4x" };

static void ParseMatch(json_t *m, const char *who, qwl_pmatch_t *out)
{
	json_t *players = json_object_get(m, "players"), *series = json_object_get(m, "series"), *p;
	int my_team = 0, us = 0, them = 0;
	size_t i;

	memset(out, 0, sizeof(*out));
	out->id = QWLA_JInt(m, "id");
	out->when = (double)json_integer_value(json_object_get(m, "received_at"));
	QWLA_CopyStr(m, "mode", out->mode, sizeof(out->mode));
	QWLA_CopyStr(m, "map", out->map, sizeof(out->map));
	out->type = QWLA_GameType(m);
	out->qwlr = QWLA_JNum(m, "qwlr", -1);
	json_array_foreach(players, i, p) {
		const char *u = json_string_value(json_object_get(p, "username"));
		if (u && !strcasecmp(u, who)) {
			out->ranked = !json_is_false(json_object_get(p, "ranked"));
			my_team = QWLA_JInt(p, "team");
			out->frags = QWLA_JInt(p, "frags");
			out->deaths = QWLA_JInt(p, "deaths");
			out->elo_before = QWLA_JInt(p, "elo_before");
			out->elo_after = QWLA_JInt(p, "elo_after");
		}
	}
	json_array_foreach(players, i, p) {
		const char *n = json_string_value(json_object_get(p, "username"));
		if (!n) n = json_string_value(json_object_get(p, "name"));
		if (QWLA_JInt(p, "team") == my_team) us = QWLA_AddSat(us, QWLA_JInt(p, "frags"));
		else {
			them = QWLA_AddSat(them, QWLA_JInt(p, "frags"));
			if (n) {
				if (out->opponents[0]) strlcat(out->opponents, ", ", sizeof(out->opponents));
				strlcat(out->opponents, n, sizeof(out->opponents));
			}
		}
	}
	if (json_is_object(series)) {
		json_t *score = json_object_get(series, "score"), *maps = json_object_get(series, "maps"), *mp;
		int a = QWLA_JIntAt(score, 0), b = QWLA_JIntAt(score, 1);
		out->score_us = my_team == 2 ? b : a;
		out->score_them = my_team == 2 ? a : b;
		out->won = QWLA_JInt(series, "winner_team") == my_team;
		json_array_foreach(maps, i, mp) {
			if (out->map_count < (int)(sizeof(out->maps) / sizeof(out->maps[0])))
				QWLA_CopyStr(mp, "map", out->maps[out->map_count++], sizeof(out->maps[0]));
		}
	}
	else {
		out->score_us = us;
		out->score_them = them;
		out->won = us > them;
		strlcpy(out->maps[0], out->map, sizeof(out->maps[0]));
		out->map_count = 1;
	}
}

// The stats' "modes": each one's standing, in qwl_profile_mode_ids order.
static void ParseModes(json_t *modes, qwl_pmode_t *out)
{
	int i;
	for (i = 0; i < QWL_PROFILE_MODES; i++) {
		json_t *m = json_object_get(modes, qwl_profile_mode_ids[i]);
		qwl_pmode_t *pm = &out[i];
		pm->elo = QWLA_JInt(m, "elo");
		pm->wins = QWLA_JInt(m, "wins");
		pm->losses = QWLA_JInt(m, "losses");
		pm->peak = QWLA_JInt(m, "peak_elo");
		pm->rank = QWLA_JInt(m, "rank");
		pm->country_rank = QWLA_JInt(m, "country_rank");
		pm->played = json_is_true(json_object_get(m, "played"));
		pm->placed = pm->played && json_is_integer(json_object_get(m, "elo"));
		pm->qwlr = QWLA_JNum(m, "qwlr", -1);
	}
}

// GET /api/user/<name>/stats: who they are, their standing per mode.
static void Parse_Profile(json_t *root, void *o)
{
	qwl_profile_t *P = (qwl_profile_t *)o;
	json_t *clans = json_object_get(root, "clans"), *clan;
	size_t c;
	strlcpy(P->username, P->key, sizeof(P->username));   // the name as asked for (the server's casing may differ)
	QWLA_CopyStr(root, "country", P->country, sizeof(P->country));
	QWLA_CopyStr(root, "avatar_id", P->avatar, sizeof(P->avatar));
	QWLA_CopyStr(root, "cover_id", P->cover, sizeof(P->cover));
	QWLA_CopyStr(root, "frame_id", P->frame, sizeof(P->frame));
	P->created_at = (double)json_integer_value(json_object_get(root, "created_at"));
	P->online = json_is_true(json_object_get(root, "online"));
	if (json_array_size(clans)) QWLA_CopyStr(json_array_get(clans, 0), "name", P->clan, sizeof(P->clan));
	json_array_foreach(clans, c, clan) {
		const char *md = json_string_value(json_object_get(clan, "mode"));
		int k = md && !strcmp(md, "4on4") ? 0 : md && !strcmp(md, "2on2") ? 1 : -1;
		if (k < 0) continue;
		QWLA_CopyStr(clan, "name", P->clans[k].name, sizeof(P->clans[k].name));
		QWLA_CopyBytes(clan, "team", P->clans[k].team, sizeof(P->clans[k].team));
		QWLA_CopyStr(clan, "slug", P->clans[k].slug, sizeof(P->clans[k].slug));
	}
	QWLA_CopyStr(root, "twitch", P->twitch, sizeof(P->twitch));
	P->is_admin = json_is_true(json_object_get(root, "is_admin"));
	ParseModes(json_object_get(root, "modes"), P->modes);
}

// One more of the profile's GETs, parsed; NULL when it failed.
static json_t *Profile_Get(const char *path, qwla_buf_t *buf)
{
	char err[160];
	json_error_t jerr;
	return QWLA_Request("GET", path, NULL, true, buf, NULL, err, sizeof(err)) == 200 ? json_loads(buf->buf, 0, &jerr) : NULL;
}

// .../matches: their last series, read as theirs. False when it failed.
static qbool Profile_Matches(qwl_profile_t *P, const char *path, qwla_buf_t *buf)
{
	json_t *root = Profile_Get(path, buf), *m;
	size_t k;
	if (!root) return false;
	P->match_total = QWLA_JInt(root, "total");
	json_array_foreach(json_object_get(root, "items"), k, m) {
		if (P->match_count >= QWL_PROFILE_MATCHES) {
			QWL_TableFull("a profile's matches (QWL_PROFILE_MATCHES)", QWL_PROFILE_MATCHES);
			break;
		}
		ParseMatch(m, P->key, &P->matches[P->match_count++]);
	}
	json_decref(root);
	return true;
}

// .../achievements: how many there are, how many earned, the first earned
// ones' names. False when it failed.
static qbool Profile_Achs(qwl_profile_t *P, const char *path, qwla_buf_t *buf)
{
	json_t *root = Profile_Get(path, buf), *items, *a;
	size_t k;
	if (!root) return false;
	items = json_object_get(root, "items");
	P->ach_total = (int)json_array_size(items);
	json_array_foreach(items, k, a) {
		if (!json_is_true(json_object_get(a, "earned"))) continue;
		if (P->ach_earned < (int)(sizeof(P->ach_names) / sizeof(P->ach_names[0])))
			QWLA_CopyStr(a, "name", P->ach_names[P->ach_earned], sizeof(P->ach_names[0]));
		P->ach_earned++;
	}
	json_decref(root);
	return true;
}

// The stats in: the rest of the profile, each part saying when it didn't come.
static void Profile_More(void *o, qwla_buf_t *buf)
{
	qwl_profile_t *P = (qwl_profile_t *)o;
	char en[3 * 96], path[400];
	QWLA_UrlName(en, sizeof(en), P->key);
	P->matches_failed = !Profile_Matches(P, QWLA_Va(path, sizeof(path), "/api/user/%s/matches?limit=%d", en, QWL_PROFILE_MATCHES), buf);
	P->achs_failed = !Profile_Achs(P, QWLA_Va(path, sizeof(path), "/api/user/%s/achievements", en), buf);
}

static qwla_cache_t kc_profile = QWLA_CACHE_KIND(qwl_profile_t, Parse_Profile, Profile_More, 0, false);

// The profile's key (the name as asked for) and the path its fetch begins at.
static void Profile_Key(const char *username, char *key, size_t kn, char *path, size_t pn)
{
	char en[3 * 96];
	strlcpy(key, username, kn);
	snprintf(path, pn, "/api/user/%s/stats?region=eu", QWLA_UrlName(en, sizeof(en), key));
}

void QWL_API_Profile(const char *username, qwl_profile_t *out)
{
	char key[96], path[400];
	Profile_Key(username, key, sizeof(key), path, sizeof(path));
	QWLA_CacheGet(&kc_profile, key, path, out);
	if (!out->username[0]) strlcpy(out->username, username, sizeof(out->username));   // whose it is, on its way too
}

qbool QWL_API_ProfilePrefetch(const char *username, char *cover, char *frame, size_t n)
{
	char key[96], path[400];
	const qwl_profile_t *P;
	qbool ready;
	if (!username || !username[0]) return false;
	Profile_Key(username, key, sizeof(key), path, sizeof(path));
	SDL_LockMutex(qwla_mutex);
	P = (const qwl_profile_t *)QWLA_CacheWant(&kc_profile, key, path)->data;
	if ((ready = (P->state == QWL_LADDER_READY))) {
		if (cover) strlcpy(cover, P->cover, n);
		if (frame) strlcpy(frame, P->frame, n);
	}
	SDL_UnlockMutex(qwla_mutex);
	return ready;
}

// ---------------------------------------------------------------------------
// profile tabs and clips: one keyed snapshot per kind

const char *qwl_weapon_ids[QWL_WEAPONS] = { "lg", "rl", "gl", "sng", "ng", "ssg", "sg", "axe" };
const char *qwl_item_ids[QWL_CAREER_ITEMS] = { "ra", "ya", "ga", "mh", "quad", "pent", "ring" };

// A rarity's name as its index: common 0 .. mythic 4 (unknown: common).
static int RarityIndex(const char *r)
{
	static const char *names[5] = { "common", "rare", "epic", "legendary", "mythic" };
	int i;
	for (i = 0; r && i < 5; i++) if (!strcmp(r, names[i])) return i;
	return 0;
}

// A past season's standing, per mode (the profile's own parse).
static void Parse_PSeason(json_t *r, void *o)
{
	ParseModes(json_object_get(r, "modes"), ((qwl_pseason_t *)o)->modes);
}

// ...its last matches, read as theirs: whose, from the key ("name|season").
static void Parse_PMatches(json_t *r, void *o)
{
	qwl_pmatches_t *M = (qwl_pmatches_t *)o;
	json_t *items = json_object_get(r, "items"), *m;
	char who[40];
	size_t k;
	strlcpy(who, M->key, sizeof(who));
	if (strchr(who, '|')) *strchr(who, '|') = 0;
	json_array_foreach(items, k, m) {
		if (M->count < QWL_SEASON_MATCHES) ParseMatch(m, who, &M->items[M->count++]);
	}
}

#define CAREER_AVG_MAX 1e9f   // a career's damage per death at most (an int's, cast for the stats tab)

static void Parse_Career(json_t *r, void *o)
{
	qwl_career_t *c = (qwl_career_t *)o;
	json_t *w = json_object_get(r, "weapons"), *it = json_object_get(r, "items"), *ia = json_object_get(r, "items_avg");
	json_t *ctl = json_object_get(r, "control"), *ca = json_object_get(r, "control_avg"), *maps = json_object_get(r, "maps"), *m;
	static const char *ck[4] = { "taken", "dropped", "enemy_kills", "xfer" }, *cw[2] = { "rl", "lg" };
	size_t i;
	int k, j;
	float acc;
	c->matches = QWLA_JInt(r, "matches"); c->maps_played = QWLA_JInt(r, "maps_played");
	c->kills = QWLA_JInt(r, "kills"); c->deaths = QWLA_JInt(r, "deaths"); c->suicides = QWLA_JInt(r, "suicides");
	c->teamkills = QWLA_JInt(r, "teamkills"); c->spawn_frags = QWLA_JInt(r, "spawn_frags");
	c->dmg_given = QWLA_JInt(r, "dmg_given"); c->dmg_taken = QWLA_JInt(r, "dmg_taken");
	c->dmg_self = QWLA_JInt(r, "dmg_self"); c->dmg_team = QWLA_JInt(r, "dmg_team");
	c->efficiency = QWLA_JInt(r, "efficiency"); c->best_spree = QWLA_JInt(r, "best_spree"); c->best_quad_run = QWLA_JInt(r, "best_quad_run");
	c->mvp_eligible = QWLA_JInt(r, "mvp_eligible"); c->match_mvps = QWLA_JInt(r, "match_mvps"); c->map_mvps = QWLA_JInt(r, "map_mvps");
	c->kd = QWLA_JNum(r, "kd", 0); c->avg_frags = QWLA_JNum(r, "avg_frags", 0); c->avg_taken_to_die = QWLA_JNum(r, "avg_taken_to_die", -1);
	c->deaths = max(0, c->deaths);   // (a count: the stats tab divides by it)
	c->dmg_taken = max(0, c->dmg_taken);
	if (!(c->avg_taken_to_die <= CAREER_AVG_MAX)) c->avg_taken_to_die = -1;   // (NaN or past an int: none said)
	for (k = 0; k < QWL_WEAPONS; k++) {
		json_t *e = json_object_get(w, qwl_weapon_ids[k]);
		c->weapons[k].attacks = QWLA_JInt(e, "attacks");
		c->weapons[k].hits = QWLA_JInt(e, "hits");
		c->weapons[k].kills = QWLA_JInt(e, "kills");
		acc = QWLA_JNum(e, "accuracy", -1);   // (a percentage: kept to 0..100 before it's an int)
		c->weapons[k].accuracy = acc < 0 ? -1 : (int)min(acc, 100.0f);
	}
	for (k = 0; k < QWL_CAREER_ITEMS; k++) {
		c->items[k] = QWLA_JInt(it, qwl_item_ids[k]);
		c->items_avg[k] = !ia ? -2 : QWLA_JNum(ia, qwl_item_ids[k], -1);
	}
	for (k = 0; k < 2; k++) for (j = 0; j < 4; j++) {
		c->control[k][j] = QWLA_JInt(json_object_get(ctl, cw[k]), ck[j]);
		c->control_avg[k][j] = !ca ? -2 : QWLA_JNum(json_object_get(ca, cw[k]), ck[j], -1);
	}
	json_array_foreach(maps, i, m) {
		if (c->map_count >= QWL_CAREER_MAPS) { QWL_TableFull("a career's maps (QWL_CAREER_MAPS)", QWL_CAREER_MAPS); break; }
		QWLA_CopyStr(m, "map", c->maps[c->map_count].map, sizeof(c->maps[0].map));
		c->maps[c->map_count].wins = QWLA_JInt(m, "wins");
		c->maps[c->map_count].losses = QWLA_JInt(m, "losses");
		c->maps[c->map_count].winrate = QWLA_JInt(m, "winrate");
		c->maps[c->map_count].streak = QWLA_JInt(m, "streak");
		c->map_count++;
	}
}

// Achievements and their families; a family with no tiers is dropped (a
// page reads its last tier: there has to be one).
// An achievement's card: earned (when, the match), else how far along.
static void Parse_Ach(json_t *e, qwl_ach_t *a)
{
	json_t *p = json_object_get(e, "progress");
	json_int_t at = json_integer_value(json_object_get(e, "earned_at"));
	QWLA_CopyStr(e, "achievement_id", a->id, sizeof(a->id));
	QWLA_CopyStr(e, "name", a->name, sizeof(a->name));
	QWLA_CopyStr(e, "desc", a->desc, sizeof(a->desc));
	a->rarity = RarityIndex(json_string_value(json_object_get(e, "rarity")));
	a->earned = json_is_true(json_object_get(e, "earned"));
	a->earned_at = at > 0 ? (double)at : 0;
	a->match_id = max(0, QWLA_JInt(e, "evidence_match_id"));
	a->target = max(0, QWLA_JInt(p, "target"));
	a->current = bound(0, QWLA_JInt(p, "current"), a->target);
}

static void Parse_Achs(json_t *r, void *o)
{
	qwl_achs_t *a = (qwl_achs_t *)o;
	json_t *items = json_object_get(r, "items"), *fams = json_object_get(r, "families"), *e, *t;
	size_t i, k;
	json_array_foreach(items, i, e) {
		if (a->count >= QWL_ACH_MAX) { QWL_TableFull("achievements (QWL_ACH_MAX)", QWL_ACH_MAX); break; }
		Parse_Ach(e, &a->items[a->count]);
		a->earned += a->items[a->count].earned;
		a->count++;
	}
	json_array_foreach(fams, i, e) {
		if (a->fam_count >= QWL_FAM_MAX) { QWL_TableFull("achievement families (QWL_FAM_MAX)", QWL_FAM_MAX); break; }
		QWLA_CopyStr(e, "id", a->fams[a->fam_count].id, sizeof(a->fams[0].id));
		QWLA_CopyStr(e, "name", a->fams[a->fam_count].name, sizeof(a->fams[0].name));
		QWLA_CopyStr(e, "unit", a->fams[a->fam_count].unit, sizeof(a->fams[0].unit));
		a->fams[a->fam_count].current = QWLA_JInt(e, "current");
		json_array_foreach(json_object_get(e, "tiers"), k, t) {
			int n = a->fams[a->fam_count].tier_count;
			if (n >= QWL_FAM_TIERS) { QWL_TableFull("a family's tiers (QWL_FAM_TIERS)", QWL_FAM_TIERS); break; }
			a->fams[a->fam_count].tiers[n].threshold = QWLA_JInt(t, "threshold");
			a->fams[a->fam_count].tiers[n].rarity = RarityIndex(json_string_value(json_object_get(t, "rarity")));
			a->fams[a->fam_count].tier_count++;
		}
		if (!a->fams[a->fam_count].tier_count) {
			memset(&a->fams[a->fam_count], 0, sizeof(a->fams[0]));
			continue;
		}
		a->fam_count++;
	}
}

static void Parse_SessAchs(json_t *r, void *o)
{
	qwl_sachs_t *a = (qwl_sachs_t *)o;
	json_t *e;
	size_t i;
	a->pending = json_is_true(json_object_get(r, "pending"));
	json_array_foreach(json_object_get(r, "items"), i, e) {
		if (a->count >= QWL_SACH_MAX) { QWL_TableFull("a session's achievements (QWL_SACH_MAX)", QWL_SACH_MAX); break; }
		QWLA_CopyStr(e, "achievement_id", a->items[a->count].id, sizeof(a->items[0].id));
		QWLA_CopyStr(e, "name", a->items[a->count].name, sizeof(a->items[0].name));
		QWLA_CopyStr(e, "desc", a->items[a->count].desc, sizeof(a->items[0].desc));
		a->items[a->count].rarity = RarityIndex(json_string_value(json_object_get(e, "rarity")));
		a->count++;
	}
}

// Whether s is exactly n lower-case hex digits.
static qbool IsHex(const char *s, size_t n)
{
	return s && strlen(s) == n && strspn(s, "0123456789abcdef") == n;
}

// What each kind of trophy is made of (backend services/trophy_library.py
// holds the same names and limits).
#define MB(n) ((n) * 1024 * 1024)
typedef struct { const char *name; int max_bytes; } trophy_part_t;
static const trophy_part_t trophy_model[QWL_TROPHY_FILES] = {
	{ "trophy.md3", MB(8) }, { "trophy.jpg", MB(8) }, { "trophy_norm.png", MB(24) }, { "trophy_spec.jpg", MB(8) }
};
static const trophy_part_t trophy_picture[1] = { { "still.png", MB(3) } };

// A trophy's files (o: a row's "model" or "picture", which says kind) into t:
// false, t of no kind, unless it's whole and every part is what it may be.
static qbool Parse_Trophy(json_t *o, qwl_trophy_kind_t kind, qwl_trophy_t *t)
{
	const trophy_part_t *parts = kind == QWL_TROPHY_MODEL ? trophy_model : trophy_picture;
	const char *key = json_string_value(json_object_get(o, "key"));
	json_t *files = json_object_get(o, "files");
	int i;
	memset(t, 0, sizeof(*t));
	t->id = QWLA_JInt(o, "id");
	t->count = kind == QWL_TROPHY_MODEL ? QWL_TROPHY_FILES : 1;
	if (t->id <= 0 || !IsHex(key, sizeof(t->key) - 1)) return false;
	strlcpy(t->key, key, sizeof(t->key));
	for (i = 0; i < t->count; i++) {
		json_t *f = json_object_get(files, parts[i].name);
		const char *sha = json_string_value(json_object_get(f, "sha256"));
		t->files[i].bytes = QWLA_JInt(f, "bytes");
		if (!IsHex(sha, sizeof(t->files[i].sha256) - 1) || t->files[i].bytes <= 0 || t->files[i].bytes > parts[i].max_bytes) return false;
		strlcpy(t->files[i].sha256, sha, sizeof(t->files[i].sha256));
		strlcpy(t->files[i].name, parts[i].name, sizeof(t->files[i].name));
	}
	t->kind = kind;
	return true;
}

// A relic's row: its own name, rarity and light, and its trophy's files.
static void Parse_Relic(json_t *e, qwl_relic_t *out)
{
	static const char *const rarities[] = { "", "rare", "epic", "legendary" };   // qwl_relic_rarity_t's order
	const char *rarity = json_string_value(json_object_get(e, "rarity")), *light = json_string_value(json_object_get(e, "light"));
	int i;
	QWLA_CopyStr(e, "relic_id", out->id, sizeof(out->id));
	QWLA_CopyStr(e, "context", out->context, sizeof(out->context));
	QWLA_CopyStr(e, "name", out->name, sizeof(out->name));
	out->earned_at = (double)json_integer_value(json_object_get(e, "earned_at"));
	out->rarity = QWL_RELIC_UNSET;
	for (i = QWL_RELIC_RARE; rarity && i <= QWL_RELIC_LEGENDARY; i++) {
		if (!strcmp(rarity, rarities[i])) out->rarity = (qwl_relic_rarity_t)i;
	}
	out->light = light && light[0] == '#' && IsHex(light + 1, 6) ? (int)strtol(light + 1, NULL, 16) : -1;
	if (!Parse_Trophy(json_object_get(e, "model"), QWL_TROPHY_MODEL, &out->trophy))
		Parse_Trophy(json_object_get(e, "picture"), QWL_TROPHY_PICTURE, &out->trophy);
}

static void Parse_Relics(json_t *r, void *o)
{
	qwl_relics_t *a = (qwl_relics_t *)o;
	json_t *e;
	size_t i;
	json_array_foreach(json_object_get(r, "items"), i, e) {
		if (a->count >= QWL_RELICS_MAX) { QWL_TableFull("relics (QWL_RELICS_MAX)", QWL_RELICS_MAX); break; }
		Parse_Relic(e, &a->items[a->count++]);
	}
}

#define CLIP_RX_CAP 100000000   // a reaction's count at most (QWL_REACTIONS of them still sum within an int)

// A reaction's index in qwl_reaction_ids, -1 for one the client doesn't know.
static int ReactionIndex(const char *id)
{
	int x;
	for (x = 0; x < QWL_REACTIONS; x++) if (!strcmp(id, qwl_reaction_ids[x])) return x;
	return -1;
}

// A clip's reactions: each one the client knows counted (0..CLIP_RX_CAP),
// their sum, and the one you picked (-1 none).
static void Clip_Reactions(json_t *e, qwl_clip_t *c)
{
	json_t *rv, *my = json_object_get(e, "my_reaction");
	const char *rk;
	json_object_foreach(json_object_get(e, "reactions"), rk, rv) {
		json_int_t n = json_integer_value(rv);
		int x = ReactionIndex(rk);
		if (x < 0) continue;   // one the client doesn't know: not counted
		c->rx[x] = n < 0 ? 0 : n > CLIP_RX_CAP ? CLIP_RX_CAP : (int)n;
		c->reactions += c->rx[x];
	}
	c->mine = json_is_string(my) ? ReactionIndex(json_string_value(my)) : -1;
}

// The match a clip's cut from (m): its id, map and mode, when it was played,
// whether its demo can be had, who it was against.
static void Clip_Match(json_t *m, qwl_clip_t *c)
{
	json_t *opp;
	size_t k;
	c->match_id = QWLA_JInt(m, "id");
	QWLA_CopyStr(m, "map", c->map, sizeof(c->map));
	QWLA_CopyStr(m, "mode", c->mode, sizeof(c->mode));
	c->received_at = (double)json_integer_value(json_object_get(m, "received_at"));
	c->has_demo = json_is_true(json_object_get(m, "has_demo"));
	json_array_foreach(json_object_get(m, "opponents"), k, opp) {
		if (!json_is_string(opp)) continue;
		if (c->opponents[0]) strlcat(c->opponents, ", ", sizeof(c->opponents));
		strlcat(c->opponents, json_string_value(opp), sizeof(c->opponents));
	}
}

static void Parse_Clips(json_t *r, void *o)
{
	qwl_clips_t *a = (qwl_clips_t *)o;
	json_t *e;
	size_t i;
	a->total = QWLA_JInt(r, "total");
	json_array_foreach(json_object_get(r, "items"), i, e) {
		qwl_clip_t *c;
		if (a->count >= QWL_CLIPS_MAX) { QWL_TableFull("clips in a list (QWL_CLIPS_MAX)", QWL_CLIPS_MAX); break; }
		c = &a->items[a->count++];
		c->id = QWLA_JInt(e, "id");
		c->start_s = QWLA_JInt(e, "start_seconds");
		c->end_s = QWLA_JInt(e, "end_seconds");
		c->views = QWLA_JInt(e, "views");
		c->created_at = (double)json_integer_value(json_object_get(e, "created_at"));
		c->is_public = json_is_true(json_object_get(e, "is_public"));
		QWLA_CopyStr(e, "title", c->title, sizeof(c->title));
		QWLA_CopyStr(e, "perspective", c->perspective, sizeof(c->perspective));
		QWLA_CopyStr(e, "perspective_user", c->perspective_user, sizeof(c->perspective_user));
		QWLA_CopyStr(e, "owner", c->owner, sizeof(c->owner));
		Clip_Match(json_object_get(e, "match"), c);
		Clip_Reactions(e, c);
	}
}

static qwla_cache_t kc_career = QWLA_CACHE(qwl_career_t, Parse_Career);
static qwla_cache_t kc_pseason = QWLA_CACHE(qwl_pseason_t, Parse_PSeason);
static qwla_cache_t kc_pmatches = QWLA_CACHE(qwl_pmatches_t, Parse_PMatches);
static qwla_cache_t kc_achs   = QWLA_CACHE(qwl_achs_t, Parse_Achs);
static qwla_cache_t kc_sachs  = QWLA_CACHE_ME(qwl_sachs_t, Parse_SessAchs, 5);   // (its demos read meanwhile: asked again soon)
static qwla_cache_t kc_relics = QWLA_CACHE(qwl_relics_t, Parse_Relics);
static qwla_cache_t kc_clips[2] = {   // the account's: each clip carries your own reaction (mine)
	QWLA_CACHE_KIND(qwl_clips_t, Parse_Clips, NULL, 0, true), QWLA_CACHE_KIND(qwl_clips_t, Parse_Clips, NULL, 0, true)
};

const char *const qwl_reaction_ids[QWL_REACTIONS] = { "fire", "gg", "wow", "laugh", "clap", "sad", "poo" };

// Every snapshot holding the clip, changed: its reaction set to r (-1 none).
// refetch: once the server has it, fetch them again. Under mutex.
static void Clips_React(int clip_id, int r, qbool refetch)
{
	int k, i, j;
	if (r < -1 || r >= QWL_REACTIONS) return;   // (-1: none)
	for (k = 0; k < 2; k++) for (i = 0; i < QWLA_CACHE_SLOTS; i++) {
		qwla_slot_t *s = &kc_clips[k].slot[i];
		qwl_clips_t *L = (qwl_clips_t *)s->data;
		qbool held = false;
		if (!L) continue;
		for (j = 0; j < L->count; j++) {
			qwl_clip_t *c = &L->items[j];
			if (c->id != clip_id) continue;
			held = true;
			if (refetch) continue;
			if (c->mine >= 0) { c->rx[c->mine]--; c->reactions--; }
			c->mine = r;
			// cppcheck-suppress arrayIndexOutOfBoundsCond ; r < QWL_REACTIONS, checked on entry
			if (r >= 0) { c->rx[r]++; c->reactions++; }
		}
		if (held) QWLA_CacheEdited(s, refetch);
	}
}

typedef struct { int clip_id, r; } qwl_react_t;

static int React_Job(void *p)
{
	qwl_react_t q = *(qwl_react_t *)p;
	char buf[512], err[160], path[64];
	qwla_buf_t out = { buf, 0, sizeof(buf) };
	json_t *o = q.r >= 0 ? json_pack("{ss}", "emoji", qwl_reaction_ids[q.r]) : NULL;
	char *body = o ? json_dumps(o, JSON_COMPACT) : NULL;
	free(p);
	if (o) json_decref(o);
	snprintf(path, sizeof(path), "/api/clips/%d/reaction", q.clip_id);
	if (q.r < 0 || body) QWLA_Request(q.r >= 0 ? "PUT" : "DELETE", path, body, true, &out, NULL, err, sizeof(err));   // (no body made: not sent)
	free(body);
	SDL_LockMutex(qwla_mutex);
	Clips_React(q.clip_id, q.r, true);   // the server's word on it: fetched again, whatever it answered
	SDL_UnlockMutex(qwla_mutex);
	return 0;
}

void QWL_API_ClipReact(int clip_id, int r)
{
	qwl_react_t *q;
	if (clip_id <= 0 || r < -1 || r >= QWL_REACTIONS || !(q = (qwl_react_t *)malloc(sizeof(*q)))) return;
	q->clip_id = clip_id;
	q->r = r;
	SDL_LockMutex(qwla_mutex);
	Clips_React(clip_id, r, false);   // shown at once
	SDL_UnlockMutex(qwla_mutex);
	if (!QWLA_Submit(React_Job, q)) free(q);
}

// ---------------------------------------------------------------------------
// saving a clip: one at a time, its outcome kept for the account it was made by

typedef struct { int sess; char *body; } clipsave_job_t;   // the account's qwla_session_gen, its JSON (malloc'd)

static qwl_clipsave_t clipsave;        // qwla_mutex, as is the one below
static int            clipsave_sess;   // the account the outcome is for

// Every clips snapshot held, fetched again (a clip saved is on its owner's,
// and on the feed's). Under qwla_mutex.
static void Clips_Refetch(void)
{
	int k, i;
	for (k = 0; k < 2; k++) for (i = 0; i < QWLA_CACHE_SLOTS; i++) {
		if (kc_clips[k].slot[i].data) QWLA_CacheEdited(&kc_clips[k].slot[i], true);
	}
}

// The outcome, unless the account it was for has gone since; saved, the
// clips fetched again.
static void ClipSave_Done(int sess, qwl_clipsave_state_t st, int clip_id, const char *msg)
{
	SDL_LockMutex(qwla_mutex);
	if (sess == qwla_session_gen) {
		clipsave.state = st;
		clipsave.clip_id = clip_id;
		strlcpy(clipsave.msg, msg, sizeof(clipsave.msg));
	}
	if (st == QWL_CLIPSAVE_SAVED) Clips_Refetch();
	SDL_UnlockMutex(qwla_mutex);
}

static int ClipSave_Job(void *p)
{
	clipsave_job_t *a = (clipsave_job_t *)p;
	char buf[1024], err[160], msg[QWL_ERROR_LEN];
	qwla_buf_t out = { buf, 0, sizeof(buf) };
	long status = QWLA_Request("POST", "/api/clips", a->body, true, &out, NULL, err, sizeof(err));
	json_t *root = status == 201 ? json_loads(buf, 0, NULL) : NULL;
	int id = root ? QWLA_JInt(root, "id") : 0;
	if (root) json_decref(root);
	if (status == 201 && id > 0) ClipSave_Done(a->sess, QWL_CLIPSAVE_SAVED, id, "");
	else {
		if (status == 404) strlcpy(msg, "Only ranked and series games can be clipped.", sizeof(msg));   // (the server's "match not found")
		else if (status > 0) QWLA_Error(status, buf, msg, sizeof(msg));   // a duplicate, the day's limit, a range: the server's words
		else strlcpy(msg, err, sizeof(msg));
		ClipSave_Done(a->sess, QWL_CLIPSAVE_FAILED, 0, msg);
	}
	free(a->body);
	free(a);
	return 0;
}

// The request's JSON (malloc'd), NULL when c can't be sent (QWL_API_ClipSave's
// false).
static char *ClipSave_Body(const qwl_clip_new_t *c)
{
	char title[QWL_CLIP_TITLE * 4 + 1];
	json_t *o;
	char *body;
	if (c->match_id <= 0 || c->start_s < 0 || c->end_s - c->start_s < 1 || !c->perspective || !c->perspective[0]
	    || !c->title || !QWLA_BodyText(c->title, QWL_CLIP_TITLE, title, sizeof(title))) return NULL;
	o = json_pack("{si ss ss si si sb sb}", "match_id", c->match_id, "perspective", c->perspective, "title", title,
	              "start_seconds", c->start_s, "end_seconds", c->end_s, "is_public", c->is_public, "show_overlay", c->overlay);
	body = o ? json_dumps(o, JSON_COMPACT) : NULL;
	if (o) json_decref(o);
	return body;
}

qbool QWL_API_ClipSave(const qwl_clip_new_t *c)
{
	clipsave_job_t *a;
	char *body = ClipSave_Body(c);
	if (!body) return false;
	SDL_LockMutex(qwla_mutex);
	if (!qwla_session[0] || (clipsave.state == QWL_CLIPSAVE_BUSY && clipsave_sess == qwla_session_gen)
	    || !(a = (clipsave_job_t *)malloc(sizeof(*a)))) {
		SDL_UnlockMutex(qwla_mutex);
		free(body);
		return false;
	}
	clipsave_sess = a->sess = qwla_session_gen;
	a->body = body;
	memset(&clipsave, 0, sizeof(clipsave));
	clipsave.state = QWL_CLIPSAVE_BUSY;
	SDL_UnlockMutex(qwla_mutex);
	if (!QWLA_Submit(ClipSave_Job, a)) {
		ClipSave_Done(a->sess, QWL_CLIPSAVE_FAILED, 0, "The save couldn't start. Try again in a moment.");
		free(body);
		free(a);
	}
	return true;
}

qwl_clipsave_t QWL_API_ClipSaved(void)
{
	qwl_clipsave_t s;
	SDL_LockMutex(qwla_mutex);
	if (clipsave_sess == qwla_session_gen) s = clipsave;
	else memset(&s, 0, sizeof(s));   // (the last account's: none)
	SDL_UnlockMutex(qwla_mutex);
	return s;
}

void QWL_API_ClipSaveClear(void)
{
	SDL_LockMutex(qwla_mutex);
	if (clipsave.state != QWL_CLIPSAVE_BUSY) memset(&clipsave, 0, sizeof(clipsave));
	SDL_UnlockMutex(qwla_mutex);
}

// ---------------------------------------------------------------------------
// renaming a clip

// Every snapshot holding the clip, its title now title. Under qwla_mutex.
static void Clips_Retitle(int clip_id, const char *title)
{
	int k, i, j;
	for (k = 0; k < 2; k++) for (i = 0; i < QWLA_CACHE_SLOTS; i++) {
		qwla_slot_t *s = &kc_clips[k].slot[i];
		qwl_clips_t *L = (qwl_clips_t *)s->data;
		qbool held = false;
		if (!L) continue;
		for (j = 0; j < L->count; j++) {
			if (L->items[j].id != clip_id) continue;
			strlcpy(L->items[j].title, title, sizeof(L->items[j].title));
			held = true;
		}
		if (held) QWLA_CacheEdited(s, false);
	}
}

static qwla_actq_t clipedit_q = QWLA_ACTQ(Clips_Refetch);   // (answered: the server's titles, whatever it said)

void QWL_API_ClipRename(int clip_id, const char *title)
{
	char t[QWL_CLIP_TITLE * 4 + 1], path[48], why[48];
	if (clip_id <= 0 || !title || !QWLA_BodyText(title, QWL_CLIP_TITLE, t, sizeof(t))) {
		QWLA_ActRefuse(&clipedit_q, QWLA_Va(why, sizeof(why), "A title is 1 to %d characters.", QWL_CLIP_TITLE));
		return;
	}
	snprintf(path, sizeof(path), "/api/clips/%d", clip_id);
	SDL_LockMutex(qwla_mutex);
	Clips_Retitle(clip_id, t);   // shown at once
	SDL_UnlockMutex(qwla_mutex);
	if (QWLA_Act(&clipedit_q, "PATCH", path, QWLA_Body(json_pack("{ss}", "title", t)))) return;
	SDL_LockMutex(qwla_mutex);
	Clips_Refetch();   // refused before it went (why in the outcome): the server's titles back
	SDL_UnlockMutex(qwla_mutex);
}

qwl_outcome_t QWL_API_ClipOutcome(void)
{
	return QWLA_ActOutcome(&clipedit_q);
}

void QWL_API_Career(const char *username, const char *mode, int season, int type, qwl_career_t *out)
{
	char key[96], path[256], en[128], sid[24] = "";
	const char *kind = type >= 0 && type < QWL_GAME_TYPES ? qwl_gtype_ids[type] : "all";
	if (season) snprintf(sid, sizeof(sid), "&season_id=%d", season == QWL_SEASON_ALL ? 0 : season);   // (0: the API's all time)
	snprintf(key, sizeof(key), "%s|%s|%d|%s", username, mode, season, kind);
	snprintf(path, sizeof(path), "/api/user/%s/career?mode=%s&type=%s%s", QWLA_UrlName(en, sizeof(en), username), mode, kind, sid);
	QWLA_CacheGet(&kc_career, key, path, out);
}

void QWL_API_ProfileSeason(const char *username, int season, qwl_pseason_t *out)
{
	char key[96], path[256], en[128];
	snprintf(key, sizeof(key), "%s|%d", username, season);
	snprintf(path, sizeof(path), "/api/user/%s/stats?region=eu&season_id=%d", QWLA_UrlName(en, sizeof(en), username), season);
	QWLA_CacheGet(&kc_pseason, key, path, out);
}

void QWL_API_ProfileSeasonMatches(const char *username, int season, qwl_pmatches_t *out)
{
	char key[96], path[256], en[128];
	snprintf(key, sizeof(key), "%s|%d", username, season);
	snprintf(path, sizeof(path), "/api/user/%s/matches?limit=%d&season_id=%d", QWLA_UrlName(en, sizeof(en), username), QWL_SEASON_MATCHES, season);
	QWLA_CacheGet(&kc_pmatches, key, path, out);
}

void QWL_API_Achievements(const char *username, qwl_achs_t *out)
{
	char path[256], en[128];
	snprintf(path, sizeof(path), "/api/user/%s/achievements", QWLA_UrlName(en, sizeof(en), username));
	QWLA_CacheGet(&kc_achs, username, path, out);
}

void QWL_API_AchievementsAfter(const char *username, int match_id, qwl_achs_t *out)
{
	char key[96], path[256], en[128];
	snprintf(key, sizeof(key), "%s|match|%d", username, match_id);
	snprintf(path, sizeof(path), "/api/user/%s/achievements", QWLA_UrlName(en, sizeof(en), username));
	QWLA_CacheGet(&kc_achs, match_id > 0 ? key : "", path, out);
}

void QWL_API_SessionAchievements(int session_id, qwl_sachs_t *out)
{
	char key[32], path[64];
	snprintf(key, sizeof(key), "session|%d", session_id);
	snprintf(path, sizeof(path), "/api/session/%d/achievements", session_id);
	QWLA_CacheGet(&kc_sachs, session_id > 0 ? key : "", path, out);
}

void QWL_API_Relics(const char *username, qwl_relics_t *out)
{
	char path[256], en[128];
	snprintf(path, sizeof(path), "/api/user/%s/relics", QWLA_UrlName(en, sizeof(en), username));
	QWLA_CacheGet(&kc_relics, username, path, out);
}

void QWL_API_Clips(const char *username, const char *sort, const char *mode, qwl_clips_t *out)
{
	char key[96], path[256], en[128];
	if (username) {
		snprintf(key, sizeof(key), "user|%s", username);
		snprintf(path, sizeof(path), "/api/user/%s/clips?limit=%d&offset=0", QWLA_UrlName(en, sizeof(en), username), QWL_CLIPS_MAX);
	}
	else {
		snprintf(key, sizeof(key), "feed|%s|%s", sort, mode);
		snprintf(path, sizeof(path), "/api/clips?limit=%d&offset=0&sort=%s%s%s", QWL_CLIPS_MAX, sort, mode[0] ? "&mode=" : "", mode);
	}
	QWLA_CacheGet(&kc_clips[username ? 0 : 1], key, path, out);
}

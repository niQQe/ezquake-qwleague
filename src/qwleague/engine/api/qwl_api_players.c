/*
QWLeague API client: the ladder, players' profiles, a profile's tabs (career,
achievements, relics) and clips. The client's shape and
the shared machinery: qwl_api_internal.h.
*/

#include "quakedef.h"
#include "qwl_api.h"
#include "qwl_api_internal.h"

// one cached snapshot per ladder (mode, continent, season), so flipping between them is instant once seen
#define LADDER_SLOTS 8
static qwl_ladder_t ladders[LADDER_SLOTS];   // guarded by mutex
static double       ladder_at[LADDER_SLOTS]; // when each was fetched
static qbool        ladder_busy[LADDER_SLOTS];

typedef struct { char mode[16], region[8]; int season; } qwl_ladder_key_t;

static int Ladder_Job(void *p)
{
	qwl_ladder_key_t want = *(qwl_ladder_key_t *)p;
	char path[256];
	static char buf[QWLA_RESP_MAX * 4];   // one fetch at a time: QWL_API_Ladder starts none while one runs, nor reuses its slot
	qwla_buf_t out = { buf, 0, sizeof(buf) };
	char err[160];
	json_error_t jerr;
	json_t *root = NULL, *items;
	static qwl_ladder_t got;
	long status;
	size_t i;
	int slot;

	free(p);
	memset(&got, 0, sizeof(got));
	strlcpy(got.mode, want.mode, sizeof(got.mode));
	strlcpy(got.region, want.region, sizeof(got.region));
	got.season = want.season;
	status = QWLA_Request("GET", want.season > 0
	                      ? QWLA_Va(path, sizeof(path), "/api/leaderboard?mode=%s&region=%s&season_id=%d&limit=%d", want.mode, want.region, want.season, QWL_LADDER_MAX)
	                      : QWLA_Va(path, sizeof(path), "/api/leaderboard?mode=%s&region=%s&limit=%d", want.mode, want.region, QWL_LADDER_MAX),
	                      NULL, false, &out, NULL, err, sizeof(err));
	if (status == 200) root = json_loads(buf, 0, &jerr);
	items = root ? json_object_get(root, "items") : NULL;
	if (!json_is_array(items)) {
		got.state = QWL_LADDER_FAILED;
		QWL_API_FailText(status, err, got.error, sizeof(got.error));
	}
	else {
		got.state = QWL_LADDER_READY;
		got.total = (int)json_integer_value(json_object_get(root, "total"));
		for (i = 0; i < json_array_size(items) && got.count < QWL_LADDER_MAX; i++) {
			json_t *e = json_array_get(items, i), *form = json_object_get(e, "form"), *d = json_object_get(e, "form_delta");
			qwl_lrow_t *r = &got.rows[got.count++];
			size_t k;
			QWLA_CopyStr(e, "username", r->name, sizeof(r->name));
			QWLA_CopyStr(e, "country", r->country, sizeof(r->country));
			QWLA_CopyStr(e, "avatar_id", r->avatar, sizeof(r->avatar));
			QWLA_CopyStr(e, "cover_id", r->cover, sizeof(r->cover));
			QWLA_CopyStr(e, "frame_id", r->frame, sizeof(r->frame));
			r->elo = (int)json_integer_value(json_object_get(e, "elo"));
			r->wins = (int)json_integer_value(json_object_get(e, "wins"));
			r->losses = (int)json_integer_value(json_object_get(e, "losses"));
			r->matches = (int)json_integer_value(json_object_get(e, "matches"));
			for (k = 0; json_is_array(form) && k < json_array_size(form) && k < 5; k++) {
				const char *f = json_string_value(json_array_get(form, k));
				r->form[k] = f ? f[0] : '-';
			}
			r->has_delta = json_is_integer(d);
			r->delta = r->has_delta ? (int)json_integer_value(d) : 0;
		}
	}
	if (root) json_decref(root);
	SDL_LockMutex(qwla_mutex);
	for (slot = 0; slot < LADDER_SLOTS; slot++) {
		if (!strcmp(ladders[slot].mode, want.mode) && !strcmp(ladders[slot].region, want.region) && ladders[slot].season == want.season) {
			// a failed refresh keeps the rows we already had
			if (got.state == QWL_LADDER_READY || ladders[slot].state != QWL_LADDER_READY) ladders[slot] = got;
			ladder_at[slot] = Sys_DoubleTime();
			ladder_busy[slot] = false;
			break;
		}
	}
	SDL_UnlockMutex(qwla_mutex);
	return 0;
}

// A mode's ladder on a continent (eu, na, oce, sa; anything else: eu), in a
// season (its id; 0, or below: the one on now).
void QWL_API_Ladder(const char *mode, const char *region, int season, qwl_ladder_t *out)
{
	static const char *const continents[] = { "eu", "na", "oce", "sa" };
	int slot, any_busy = 0, i;
	for (i = 0; i < 4 && strcmp(region, continents[i]); i++) {}
	region = continents[i < 4 ? i : 0];
	season = max(0, season);
	SDL_LockMutex(qwla_mutex);
	for (slot = 0; slot < LADDER_SLOTS; slot++) any_busy |= ladder_busy[slot];
	for (slot = 0; slot < LADDER_SLOTS && (strcmp(ladders[slot].mode, mode) || strcmp(ladders[slot].region, region) || ladders[slot].season != season); slot++) {}
	if (slot == LADDER_SLOTS) {
		// a free slot, else the longest unfetched one that isn't being fetched: a
		// slot whose fetch is in flight is never reused, so only one Ladder_Job
		// ever runs (its buffers are static)
		int oldest = -1;
		for (slot = 0; slot < LADDER_SLOTS && ladders[slot].mode[0]; slot++) {
			if (!ladder_busy[slot] && (oldest < 0 || ladder_at[slot] < ladder_at[oldest])) oldest = slot;
		}
		if (slot == LADDER_SLOTS) slot = oldest >= 0 ? oldest : 0;   // all busy can't be: at most one fetch runs
		memset(&ladders[slot], 0, sizeof(ladders[slot]));
		strlcpy(ladders[slot].mode, mode, sizeof(ladders[slot].mode));
		strlcpy(ladders[slot].region, region, sizeof(ladders[slot].region));
		ladders[slot].season = season;
		ladders[slot].state = QWL_LADDER_LOADING;
		ladder_at[slot] = -1000;
		ladder_busy[slot] = false;
	}
	if (!any_busy && QWLA_Due(ladder_at[slot], ladders[slot].state == QWL_LADDER_READY, 0)) {
		qwl_ladder_key_t *arg = (qwl_ladder_key_t *)malloc(sizeof(*arg));
		if (arg) {
			strlcpy(arg->mode, mode, sizeof(arg->mode));
			strlcpy(arg->region, region, sizeof(arg->region));
			arg->season = season;
			if (QWLA_Submit(Ladder_Job, arg)) ladder_busy[slot] = true;
			else free(arg);
		}
	}
	*out = ladders[slot];
	SDL_UnlockMutex(qwla_mutex);
	QWLA_Mock(out, sizeof(*out), offsetof(qwl_ladder_t, error));
}

// ---------------------------------------------------------------------------
// profile (public)

const char *qwl_profile_mode_ids[QWL_PROFILE_MODES] = { "1on1", "aim", "2on2", "4on4", "4on4x", "2on2at", "4on4at" };

// A few players' profiles at once: the one up, the ones about to be (a
// hovered name is fetched ahead, so opening it is instant).
#define PROFILE_SLOTS 6
static qwl_profile_t profiles[PROFILE_SLOTS];   // guarded by mutex
static double        profile_at[PROFILE_SLOTS], profile_used[PROFILE_SLOTS];
static qbool         profile_busy[PROFILE_SLOTS];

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
	out->qwlr = json_is_number(json_object_get(m, "qwlr")) ? (float)json_number_value(json_object_get(m, "qwlr")) : -1;
	json_array_foreach(players, i, p) {
		const char *u = json_string_value(json_object_get(p, "username"));
		json_t *e = json_object_get(p, "elo_before");
		if (!json_is_integer(e)) e = json_object_get(p, "elo_after");
		if (json_is_integer(e)) { out->skill_sum += (int)json_integer_value(e); out->skill_n++; }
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
		if (QWLA_JInt(p, "team") == my_team) us += QWLA_JInt(p, "frags");
		else {
			them += QWLA_JInt(p, "frags");
			if (n) {
				if (out->opponents[0]) strlcat(out->opponents, ", ", sizeof(out->opponents));
				strlcat(out->opponents, n, sizeof(out->opponents));
			}
		}
	}
	if (json_is_object(series)) {
		json_t *score = json_object_get(series, "score"), *maps = json_object_get(series, "maps"), *mp;
		int a = (int)json_integer_value(json_array_get(score, 0)), b = (int)json_integer_value(json_array_get(score, 1));
		out->score_us = my_team == 2 ? b : a;
		out->score_them = my_team == 2 ? a : b;
		out->won = QWLA_JInt(series, "winner_team") == my_team;
		json_array_foreach(maps, i, mp) {
			if (out->map_count < 3) QWLA_CopyStr(mp, "map", out->maps[out->map_count++], sizeof(out->maps[0]));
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
		json_t *m = json_object_get(modes, qwl_profile_mode_ids[i]), *q = json_object_get(m, "qwlr");
		qwl_pmode_t *pm = &out[i];
		pm->elo = QWLA_JInt(m, "elo");
		pm->wins = QWLA_JInt(m, "wins");
		pm->losses = QWLA_JInt(m, "losses");
		pm->peak = QWLA_JInt(m, "peak_elo");
		pm->rank = QWLA_JInt(m, "rank");
		pm->country_rank = QWLA_JInt(m, "country_rank");
		pm->played = json_is_true(json_object_get(m, "played"));
		pm->qwlr = json_is_number(q) ? (float)json_number_value(q) : -1;
	}
}

static int Profile_Job(void *p)
{
	char who[40], err[160], path[256], en[128];
	char *buf = (char *)Q_malloc(QWLA_RESP_MAX * 8);     // one per fetch: hovering prefetches run side by side
	qwla_buf_t out = { buf, 0, QWLA_RESP_MAX * 8 };
	qwl_profile_t *gp = (qwl_profile_t *)Q_calloc(1, sizeof(qwl_profile_t));
#define got (*gp)
	json_error_t jerr;
	json_t *root;
	long status;
	int i;

	strlcpy(who, (const char *)p, sizeof(who));
	free(p);
	memset(&got, 0, sizeof(got));
	strlcpy(got.username, who, sizeof(got.username));

	QWLA_UrlName(en, sizeof(en), who);
	status = QWLA_Request("GET", QWLA_Va(path, sizeof(path), "/api/user/%s/stats?region=eu", en), NULL, false, &out, NULL, err, sizeof(err));
	root = status == 200 ? json_loads(buf, 0, &jerr) : NULL;
	if (!root) {
		got.state = QWL_LADDER_FAILED;
		QWL_API_FailText(status, err, got.error, sizeof(got.error));
	}
	else {
		json_t *modes = json_object_get(root, "modes"), *clans = json_object_get(root, "clans");
		got.state = QWL_LADDER_READY;
		QWLA_CopyStr(root, "username", got.username, sizeof(got.username));
		QWLA_CopyStr(root, "country", got.country, sizeof(got.country));
		QWLA_CopyStr(root, "avatar_id", got.avatar, sizeof(got.avatar));
		QWLA_CopyStr(root, "cover_id", got.cover, sizeof(got.cover));
		QWLA_CopyStr(root, "frame_id", got.frame, sizeof(got.frame));
		got.created_at = (double)json_integer_value(json_object_get(root, "created_at"));
		got.online = json_is_true(json_object_get(root, "online"));
		if (json_array_size(clans)) QWLA_CopyStr(json_array_get(clans, 0), "name", got.clan, sizeof(got.clan));
		{
			json_t *clan;
			size_t c;
			json_array_foreach(clans, c, clan) {
				const char *md = json_string_value(json_object_get(clan, "mode"));
				int k = md && !strcmp(md, "4on4") ? 0 : md && !strcmp(md, "2on2") ? 1 : -1;
				if (k < 0) continue;
				QWLA_CopyStr(clan, "name", got.clans[k].name, sizeof(got.clans[k].name));
				QWLA_CopyStr(clan, "team", got.clans[k].team, sizeof(got.clans[k].team));
				QWLA_CopyStr(clan, "slug", got.clans[k].slug, sizeof(got.clans[k].slug));
			}
		}
		QWLA_CopyStr(root, "twitch", got.twitch, sizeof(got.twitch));
		QWLA_CopyStr(root, "qw_wiki", got.qw_wiki, sizeof(got.qw_wiki));
		got.is_admin = json_is_true(json_object_get(root, "is_admin"));
		ParseModes(modes, got.modes);
		json_decref(root);

		out.len = 0;
		status = QWLA_Request("GET", QWLA_Va(path, sizeof(path), "/api/user/%s/matches?limit=%d", en, QWL_PROFILE_MATCHES), NULL, false, &out, NULL, err, sizeof(err));
		root = status == 200 ? json_loads(buf, 0, &jerr) : NULL;
		if (root) {
			json_t *items = json_object_get(root, "items"), *m;
			size_t k;
			got.match_total = QWLA_JInt(root, "total");
			json_array_foreach(items, k, m) {
				if (got.match_count < QWL_PROFILE_MATCHES) ParseMatch(m, who, &got.matches[got.match_count++]);
			}
			json_decref(root);
		}

		out.len = 0;
		status = QWLA_Request("GET", QWLA_Va(path, sizeof(path), "/api/user/%s/achievements", en), NULL, false, &out, NULL, err, sizeof(err));
		root = status == 200 ? json_loads(buf, 0, &jerr) : NULL;
		if (root) {
			json_t *items = json_object_get(root, "items"), *a;
			size_t k;
			got.ach_total = (int)json_array_size(items);
			json_array_foreach(items, k, a) {
				if (!json_is_true(json_object_get(a, "earned"))) continue;
				if (got.ach_earned < 4) {
					QWLA_CopyStr(a, "name", got.ach_names[got.ach_earned], sizeof(got.ach_names[0]));
					QWLA_CopyStr(a, "rarity", got.ach_rarity[got.ach_earned], sizeof(got.ach_rarity[0]));
				}
				got.ach_earned++;
			}
			json_decref(root);
		}
	}

	SDL_LockMutex(qwla_mutex);
	for (i = 0; i < PROFILE_SLOTS; i++) {
		if (strcasecmp(profiles[i].username, who)) continue;
		if (got.state == QWL_LADDER_READY || profiles[i].state != QWL_LADDER_READY) {
			profiles[i] = got;
			strlcpy(profiles[i].username, who, sizeof(profiles[i].username));   // the slot stays keyed by the asked name
			profiles[i].gen = ++qwla_snap_gen;
		}
		profile_at[i] = Sys_DoubleTime();
		profile_busy[i] = false;
	}
	SDL_UnlockMutex(qwla_mutex);
#undef got
	Q_free(gp);
	Q_free(buf);
	return 0;
}

// The slot holding `username`, taking the least recently used one for a new
// name; starts a fetch when it's missing or stale. Under the mutex.
static int Profile_Slot(const char *username)
{
	int i, slot = -1, lru = 0;
	for (i = 0; i < PROFILE_SLOTS; i++) {
		if (!strcasecmp(profiles[i].username, username)) { slot = i; break; }
		if (profile_used[i] < profile_used[lru]) lru = i;
	}
	if (slot < 0) {
		slot = lru;
		if (profile_busy[slot]) return slot;   // its fetch lands and is dropped; ask again next frame
		memset(&profiles[slot], 0, sizeof(profiles[slot]));
		strlcpy(profiles[slot].username, username, sizeof(profiles[slot].username));
		profiles[slot].state = QWL_LADDER_LOADING;
		profiles[slot].gen = ++qwla_snap_gen;
		profile_at[slot] = -1000;
	}
	profile_used[slot] = Sys_DoubleTime();
	if (!profile_busy[slot] && !strcasecmp(profiles[slot].username, username)
	    && QWLA_Due(profile_at[slot], profiles[slot].state == QWL_LADDER_READY, 0)) {
		char *arg = strdup(username);
		if (QWLA_Submit(Profile_Job, arg)) profile_busy[slot] = true;
		else free(arg);
	}
	return slot;
}

void QWL_API_Profile(const char *username, qwl_profile_t *out)
{
	int slot;
	SDL_LockMutex(qwla_mutex);
	slot = Profile_Slot(username);
	if (!strcasecmp(profiles[slot].username, username)) {
		if (out->gen != profiles[slot].gen || strcasecmp(out->username, username)) *out = profiles[slot];
	}
	else {
		memset(out, 0, sizeof(*out));
		strlcpy(out->username, username, sizeof(out->username));
		out->state = QWL_LADDER_LOADING;
	}
	SDL_UnlockMutex(qwla_mutex);
	QWLA_Mock(out, sizeof(*out), offsetof(qwl_profile_t, error));
}

qbool QWL_API_ProfilePrefetch(const char *username, char *cover, char *frame, size_t n)
{
	int slot;
	qbool ready = false;
	if (!username || !username[0]) return false;
	SDL_LockMutex(qwla_mutex);
	slot = Profile_Slot(username);
	if (!strcasecmp(profiles[slot].username, username) && profiles[slot].state == QWL_LADDER_READY) {
		if (cover) strlcpy(cover, profiles[slot].cover, n);
		if (frame) strlcpy(frame, profiles[slot].frame, n);
		ready = true;
	}
	SDL_UnlockMutex(qwla_mutex);
	return ready;
}

// ---------------------------------------------------------------------------
// ---------------------------------------------------------------------------
// profile tabs and clips: one keyed snapshot per kind

const char *qwl_weapon_ids[QWL_WEAPONS] = { "lg", "rl", "gl", "sng", "ng", "ssg", "sg", "axe" };
const char *qwl_item_ids[QWL_CAREER_ITEMS] = { "ra", "ya", "ga", "mh", "quad", "pent", "ring" };

int QWL_RarityIndex(const char *r)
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

static void Parse_Career(json_t *r, void *o)
{
	qwl_career_t *c = (qwl_career_t *)o;
	json_t *w = json_object_get(r, "weapons"), *it = json_object_get(r, "items"), *ia = json_object_get(r, "items_avg");
	json_t *ctl = json_object_get(r, "control"), *ca = json_object_get(r, "control_avg"), *maps = json_object_get(r, "maps"), *m;
	static const char *ck[4] = { "taken", "dropped", "enemy_kills", "xfer" }, *cw[2] = { "rl", "lg" };
	size_t i;
	int k, j;
	c->matches = QWLA_JInt(r, "matches"); c->maps_played = QWLA_JInt(r, "maps_played");
	c->kills = QWLA_JInt(r, "kills"); c->deaths = QWLA_JInt(r, "deaths"); c->suicides = QWLA_JInt(r, "suicides");
	c->teamkills = QWLA_JInt(r, "teamkills"); c->spawn_frags = QWLA_JInt(r, "spawn_frags");
	c->dmg_given = QWLA_JInt(r, "dmg_given"); c->dmg_taken = QWLA_JInt(r, "dmg_taken");
	c->dmg_self = QWLA_JInt(r, "dmg_self"); c->dmg_team = QWLA_JInt(r, "dmg_team");
	c->efficiency = QWLA_JInt(r, "efficiency"); c->best_spree = QWLA_JInt(r, "best_spree"); c->best_quad_run = QWLA_JInt(r, "best_quad_run");
	c->mvp_eligible = QWLA_JInt(r, "mvp_eligible"); c->match_mvps = QWLA_JInt(r, "match_mvps"); c->map_mvps = QWLA_JInt(r, "map_mvps");
	c->kd = QWLA_JNum(r, "kd", 0); c->avg_frags = QWLA_JNum(r, "avg_frags", 0); c->avg_taken_to_die = QWLA_JNum(r, "avg_taken_to_die", -1);
	for (k = 0; k < QWL_WEAPONS; k++) {
		json_t *e = json_object_get(w, qwl_weapon_ids[k]);
		c->weapons[k].attacks = QWLA_JInt(e, "attacks");
		c->weapons[k].hits = QWLA_JInt(e, "hits");
		c->weapons[k].kills = QWLA_JInt(e, "kills");
		c->weapons[k].accuracy = json_is_number(json_object_get(e, "accuracy")) ? (int)QWLA_JNum(e, "accuracy", 0) : -1;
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
		if (c->map_count >= QWL_CAREER_MAPS) break;
		QWLA_CopyStr(m, "map", c->maps[c->map_count].map, sizeof(c->maps[0].map));
		c->maps[c->map_count].wins = QWLA_JInt(m, "wins");
		c->maps[c->map_count].losses = QWLA_JInt(m, "losses");
		c->maps[c->map_count].winrate = QWLA_JInt(m, "winrate");
		c->maps[c->map_count].streak = QWLA_JInt(m, "streak");
		c->map_count++;
	}
}

static void Parse_Achs(json_t *r, void *o)
{
	qwl_achs_t *a = (qwl_achs_t *)o;
	json_t *items = json_object_get(r, "items"), *fams = json_object_get(r, "families"), *e, *t;
	size_t i, k;
	json_array_foreach(items, i, e) {
		if (a->count >= QWL_ACH_MAX) break;
		QWLA_CopyStr(e, "achievement_id", a->items[a->count].id, sizeof(a->items[0].id));
		QWLA_CopyStr(e, "name", a->items[a->count].name, sizeof(a->items[0].name));
		QWLA_CopyStr(e, "desc", a->items[a->count].desc, sizeof(a->items[0].desc));
		a->items[a->count].rarity = QWL_RarityIndex(json_string_value(json_object_get(e, "rarity")));
		a->items[a->count].earned = json_is_true(json_object_get(e, "earned"));
		a->earned += a->items[a->count].earned;
		a->count++;
	}
	json_array_foreach(fams, i, e) {
		if (a->fam_count >= QWL_FAM_MAX) break;
		QWLA_CopyStr(e, "id", a->fams[a->fam_count].id, sizeof(a->fams[0].id));
		QWLA_CopyStr(e, "name", a->fams[a->fam_count].name, sizeof(a->fams[0].name));
		QWLA_CopyStr(e, "unit", a->fams[a->fam_count].unit, sizeof(a->fams[0].unit));
		a->fams[a->fam_count].current = QWLA_JInt(e, "current");
		json_array_foreach(json_object_get(e, "tiers"), k, t) {
			int n = a->fams[a->fam_count].tier_count;
			if (n >= QWL_FAM_TIERS) break;
			a->fams[a->fam_count].tiers[n].threshold = QWLA_JInt(t, "threshold");
			a->fams[a->fam_count].tiers[n].rarity = QWL_RarityIndex(json_string_value(json_object_get(t, "rarity")));
			a->fams[a->fam_count].tier_count++;
		}
		a->fam_count++;
	}
}

static void Parse_Relics(json_t *r, void *o)
{
	qwl_relics_t *a = (qwl_relics_t *)o;
	json_t *e;
	size_t i;
	json_array_foreach(json_object_get(r, "items"), i, e) {
		if (a->count >= QWL_RELICS_MAX) break;
		QWLA_CopyStr(e, "relic_id", a->items[a->count].id, sizeof(a->items[0].id));
		QWLA_CopyStr(e, "context", a->items[a->count].context, sizeof(a->items[0].context));
		a->items[a->count].earned_at = (double)json_integer_value(json_object_get(e, "earned_at"));
		a->count++;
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
		json_t *m = json_object_get(e, "match"), *opp, *re;
		const char *rk;
		json_t *rv;
		size_t k;
		if (a->count >= QWL_CLIPS_MAX) break;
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
		re = json_object_get(e, "reactions");
		c->mine = -1;
		{
			int best = 0, x;
			json_object_foreach(re, rk, rv) {
				int n = max(0, (int)json_integer_value(rv));
				for (x = 0; x < QWL_REACTIONS && strcmp(rk, qwl_reaction_ids[x]); x++) {}
				if (x == QWL_REACTIONS) continue;   // one the client doesn't know: not counted
				c->rx[x] = n;
				c->reactions += n;
				if (n > best) { best = n; strlcpy(c->top_reaction, rk, sizeof(c->top_reaction)); }
			}
			if (json_is_string(json_object_get(e, "my_reaction"))) {
				const char *my = json_string_value(json_object_get(e, "my_reaction"));
				for (x = 0; x < QWL_REACTIONS && strcmp(my, qwl_reaction_ids[x]); x++) {}
				c->mine = x < QWL_REACTIONS ? x : -1;
			}
		}
	}
}

static qwla_cache_t kc_career = QWLA_CACHE(qwl_career_t, Parse_Career);
static qwla_cache_t kc_pseason = QWLA_CACHE(qwl_pseason_t, Parse_PSeason);
static qwla_cache_t kc_pmatches = QWLA_CACHE(qwl_pmatches_t, Parse_PMatches);
static qwla_cache_t kc_achs   = QWLA_CACHE(qwl_achs_t, Parse_Achs);
static qwla_cache_t kc_relics = QWLA_CACHE(qwl_relics_t, Parse_Relics);
static qwla_cache_t kc_clips[2] = { QWLA_CACHE(qwl_clips_t, Parse_Clips), QWLA_CACHE(qwl_clips_t, Parse_Clips) };

const char *const qwl_reaction_ids[QWL_REACTIONS] = { "fire", "gg", "wow", "laugh", "clap", "sad", "poo" };

// Every snapshot holding the clip, changed: its reaction set to r (-1 none).
// refetch: once the server has it, fetch them again. Under mutex.
static void Clips_React(int clip_id, int r, qbool refetch)
{
	int k, i, j;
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
			if (r >= 0) { c->rx[r]++; c->reactions++; }
		}
		if (held) QWLA_CacheEdited(s, refetch);
	}
}

typedef struct { int clip_id, r; } qwl_react_t;

static int React_Job(void *p)
{
	qwl_react_t q = *(qwl_react_t *)p;
	char buf[512], err[160], path[64], body[48];
	qwla_buf_t out = { buf, 0, sizeof(buf) };
	free(p);
	snprintf(path, sizeof(path), "/api/clips/%d/reaction", q.clip_id);
	if (q.r >= 0) snprintf(body, sizeof(body), "{\"emoji\":\"%s\"}", qwl_reaction_ids[q.r]);
	QWLA_Request(q.r >= 0 ? "PUT" : "DELETE", path, q.r >= 0 ? body : NULL, true, &out, NULL, err, sizeof(err));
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

void QWL_API_Career(const char *username, const char *mode, int season, qwl_career_t *out)
{
	char key[96], path[256], en[128], sid[24] = "";
	if (season) snprintf(sid, sizeof(sid), "&season_id=%d", season);
	snprintf(key, sizeof(key), "%s|%s|%d", username, mode, season);
	snprintf(path, sizeof(path), "/api/user/%s/career?mode=%s%s", QWLA_UrlName(en, sizeof(en), username), mode, sid);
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

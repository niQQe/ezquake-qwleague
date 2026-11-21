/*
QWLeague API client: the clan directory and a clan, what its page's tabs
show (its games, what it has coming, its invites out, the prac between your
clan and it), your clans, and the changes its page makes, one after another
in the order asked; the event stream's word on clans and pracs. The
client's shape and the shared machinery: qwl_api_internal.h.
*/

#include "quakedef.h"
#include "qwl_api.h"
#include "qwl_api_internal.h"
#include "qwl_host.h"

#include <limits.h>

#define CL_NAME_CHARS 40   // a player's name, as the site keeps it: this many characters at most
#define CL_SELF_SEC 30   // what's the account's (your clans, a clan's invites, a prac between two, what's coming): asked again this often

// A clan as the directory and its own page list it.
static void ParseClanRow(json_t *c, qwl_clan_t *o)
{
	json_t *brief = json_object_get(c, "members_brief"), *b;
	size_t i;
	memset(o, 0, sizeof(*o));
	o->id = QWLA_JInt(c, "id");
	QWLA_CopyStr(c, "name", o->name, sizeof(o->name));
	QWLA_CopyBytes(c, "team", o->team, sizeof(o->team));   // (raw QW text)
	QWLA_CopyStr(c, "slug", o->slug, sizeof(o->slug));
	QWLA_CopyStr(c, "mode", o->mode, sizeof(o->mode));
	QWLA_CopyStr(c, "country", o->country, sizeof(o->country));
	QWLA_CopyStr(c, "tagline", o->tagline, sizeof(o->tagline));
	QWLA_ParseKit(c, &o->topcolor, &o->bottomcolor);
	o->created_at = (double)json_integer_value(json_object_get(c, "created_at"));
	o->member_count = QWLA_JInt(c, "member_count");
	o->online_count = QWLA_JInt(c, "online_count");
	json_array_foreach(brief, i, b) {
		if (o->brief_count >= QWL_CLAN_BRIEF) { QWL_TableFull("a clan card's members shown (QWL_CLAN_BRIEF)", QWL_CLAN_BRIEF); break; }
		QWLA_CopyStr(b, "username", o->brief[o->brief_count].username, sizeof(o->brief[0].username));
		QWLA_CopyStr(b, "avatar_id", o->brief[o->brief_count].avatar, sizeof(o->brief[0].avatar));
		o->brief[o->brief_count].online = json_is_true(json_object_get(b, "online"));
		o->brief_count++;
	}
}

static void Parse_Clans(json_t *root, void *out)
{
	qwl_clans_t *L = (qwl_clans_t *)out;
	json_t *tot = json_object_get(root, "totals"), *e;
	size_t i;
	json_array_foreach(json_object_get(root, "items"), i, e) {
		if (L->count >= QWL_CLANS_MAX) { QWL_TableFull("clans in a list (QWL_CLANS_MAX)", QWL_CLANS_MAX); break; }
		ParseClanRow(e, &L->clans[L->count++]);
	}
	L->total_clans = QWLA_JInt(tot, "clans");
	L->total_members = QWLA_JInt(tot, "members");
	L->total_online = QWLA_JInt(tot, "online");
	json_array_foreach(json_object_get(root, "countries"), i, e) {
		if (L->country_count >= QWL_CLAN_COUNTRIES) { QWL_TableFull("a clan's countries (QWL_CLAN_COUNTRIES)", QWL_CLAN_COUNTRIES); break; }
		QWLA_CopyStr(e, "code", L->country[L->country_count++], sizeof(L->country[0]));
	}
}

static void Parse_ClanDetail(json_t *root, void *out)
{
	qwl_clan_detail_t *D = (qwl_clan_detail_t *)out;
	json_t *m;
	size_t i;
	ParseClanRow(root, &D->clan);
	QWLA_CopyStr(root, "info", D->info, sizeof(D->info));
	D->captain_id = QWLA_JInt(root, "captain_id");
	json_array_foreach(json_object_get(root, "members"), i, m) {
		qwl_member_t *o;
		if (D->member_count >= QWL_CLAN_MEMBERS) { QWL_TableFull("a clan's members (QWL_CLAN_MEMBERS)", QWL_CLAN_MEMBERS); break; }
		o = &D->members[D->member_count++];
		o->user_id = QWLA_JInt(m, "user_id");
		QWLA_CopyStr(m, "username", o->username, sizeof(o->username));
		QWLA_CopyStr(m, "avatar_id", o->avatar, sizeof(o->avatar));
		QWLA_CopyStr(m, "cover_id", o->cover, sizeof(o->cover));
		QWLA_CopyStr(m, "frame_id", o->frame, sizeof(o->frame));
		QWLA_CopyStr(m, "country", o->country, sizeof(o->country));
		o->joined_at = (double)json_integer_value(json_object_get(m, "joined_at"));
		o->online = json_is_true(json_object_get(m, "online"));
	}
	D->clan.member_count = D->member_count;
}

static qwla_cache_t kc_clans = QWLA_CACHE(qwl_clans_t, Parse_Clans);
static qwla_cache_t kc_clan = QWLA_CACHE(qwl_clan_detail_t, Parse_ClanDetail);

void QWL_API_Clans(const char *mode, qwl_clans_t *out)
{
	char path[64], en[3 * 8];
	snprintf(path, sizeof(path), "/api/clans?mode=%s", QWLA_UrlName(en, sizeof(en), mode));
	QWLA_CacheGet(&kc_clans, mode, path, out);
	strlcpy(out->mode, mode, sizeof(out->mode));   // whose it is, on its way too
}

void QWL_API_ClanDetail(const char *mode, const char *slug, qwl_clan_detail_t *out)
{
	char key[96], path[256], em[3 * 8], es[3 * 48];
	snprintf(key, sizeof(key), "%s/%s", mode, slug);
	snprintf(path, sizeof(path), "/api/clans/%s/%s", QWLA_UrlName(em, sizeof(em), mode), QWLA_UrlName(es, sizeof(es), slug));
	QWLA_CacheGet(&kc_clan, slug[0] ? key : "", path, out);
	strlcpy(out->mode, mode, sizeof(out->mode));   // which it is, on its way too
	strlcpy(out->slug, slug, sizeof(out->slug));
}

// ---------------------------------------------------------------------------
// a clan page's tabs

// A clan's other side, flat as its games and schedule send it.
static void ParseFoe(json_t *f, qwl_cfoe_t *o)
{
	memset(o, 0, sizeof(*o));
	QWLA_ParseKit(f, &o->topcolor, &o->bottomcolor);
	o->id = max(0, QWLA_JInt(f, "id"));
	QWLA_CopyStr(f, "name", o->name, sizeof(o->name));
	QWLA_CopyBytes(f, "team", o->team, sizeof(o->team));   // (raw QW text)
	QWLA_CopyStr(f, "slug", o->slug, sizeof(o->slug));
}

// Whether a prac is played in full (series_format "fixed"), not to a clinch.
static qbool ParseFixed(json_t *o)
{
	const char *f = json_string_value(json_object_get(o, "series_format"));
	return f && !strcmp(f, "fixed");
}

// An invite out's status: waiting on an admin, refused by one, else on them.
static qwl_cinv_t ParseInvite(const char *st)
{
	if (st && !strcmp(st, "awaiting_approval")) return QWL_CINV_APPROVAL;
	return st && !strcmp(st, "declined") ? QWL_CINV_REFUSED : QWL_CINV_PENDING;
}

// A series' result from its side: "win" 1, "loss" -1, else (none, a draw) 0.
static int ParseResult(json_t *g)
{
	const char *r = json_string_value(json_object_get(g, "result"));
	return !r ? 0 : !strcmp(r, "win") ? 1 : !strcmp(r, "loss") ? -1 : 0;
}

static void Parse_ClanGames(json_t *root, void *out)
{
	qwl_cgames_t *L = (qwl_cgames_t *)out;
	json_t *g, *t;
	size_t i;
	json_array_foreach(json_object_get(root, "items"), i, g) {
		qwl_cgame_t *o;
		if (L->count >= QWL_CLAN_GAMES) { QWL_TableFull("a clan's games (QWL_CLAN_GAMES)", QWL_CLAN_GAMES); break; }
		o = &L->items[L->count++];
		memset(o, 0, sizeof(*o));
		t = json_object_get(g, "tournament");
		o->fixture_id = max(0, QWLA_JInt(g, "fixture_id"));
		o->prac_id = max(0, QWLA_JInt(g, "prac_id"));
		o->match_id = max(0, QWLA_JInt(g, "match_id"));
		o->map_wins = max(0, QWLA_JInt(g, "map_wins"));
		o->map_losses = max(0, QWLA_JInt(g, "map_losses"));
		o->bestof = max(0, QWLA_JInt(g, "bestof"));
		o->result = ParseResult(g);
		o->when = QWLA_MMTime(g, o->prac_id ? "scheduled_at" : "played_at");
		QWLA_CopyStr(g, "status", o->status, sizeof(o->status));
		QWLA_CopyStr(t, "name", o->tournament, sizeof(o->tournament));
		QWLA_CopyStr(t, "slug", o->tslug, sizeof(o->tslug));
		QWLA_CopyStr(g, "division", o->division, sizeof(o->division));
		ParseFoe(json_object_get(g, "opponent"), &o->foe);
	}
	L->total = max(L->count, QWLA_JInt(root, "total"));
}

static void Parse_ClanUpcoming(json_t *root, void *out)
{
	qwl_cupcoming_t *L = (qwl_cupcoming_t *)out;
	json_t *g, *t;
	size_t i;
	json_array_foreach(json_object_get(root, "items"), i, g) {
		qwl_cnext_t *o;
		const char *type = json_string_value(json_object_get(g, "type"));
		if (!type || (strcmp(type, "prac") && strcmp(type, "official"))) continue;   // (a kind not known: not listed)
		if (L->count >= QWL_CLAN_UPCOMING) { QWL_TableFull("what a clan has coming (QWL_CLAN_UPCOMING)", QWL_CLAN_UPCOMING); break; }
		o = &L->items[L->count++];
		memset(o, 0, sizeof(*o));
		t = json_object_get(g, "tournament");
		o->prac = !strcmp(type, "prac");
		o->prac_id = max(0, QWLA_JInt(g, "prac_id"));
		o->fixture_id = max(0, QWLA_JInt(g, "fixture_id"));
		o->challenge_id = max(0, QWLA_JInt(g, "challenge_id"));
		o->bestof = max(0, QWLA_JInt(g, "bestof"));
		o->fixed = ParseFixed(g);
		o->can_cancel = json_is_true(json_object_get(g, "can_cancel"));
		o->kickoff = QWLA_MMTime(g, "scheduled_at");
		QWLA_CopyStr(t, "name", o->tournament, sizeof(o->tournament));
		QWLA_CopyStr(t, "slug", o->tslug, sizeof(o->tslug));
		QWLA_CopyStr(g, "division", o->division, sizeof(o->division));
		QWLA_CopyStr(g, "stage", o->stage, sizeof(o->stage));
		ParseFoe(json_object_get(g, "opponent"), &o->foe);
	}
}

static void Parse_ClanInvites(json_t *root, void *out)
{
	qwl_cinvites_t *L = (qwl_cinvites_t *)out;
	json_t *v;
	size_t i;
	json_array_foreach(json_object_get(root, "items"), i, v) {
		qwl_cinvite_t *o;
		const char *st = json_string_value(json_object_get(v, "status"));
		if (L->count >= QWL_CLAN_INVITES) { QWL_TableFull("a clan's invites out (QWL_CLAN_INVITES)", QWL_CLAN_INVITES); break; }
		o = &L->items[L->count];
		memset(o, 0, sizeof(*o));
		o->id = max(0, QWLA_JInt(v, "id"));
		o->user_id = max(0, QWLA_JInt(v, "user_id"));
		QWLA_CopyStr(v, "username", o->username, sizeof(o->username));
		QWLA_CopyStr(v, "avatar_id", o->avatar, sizeof(o->avatar));
		o->status = ParseInvite(st);
		if (o->id) L->count++;   // (one that can't be cancelled isn't listed)
	}
}

static void Parse_MyClans(json_t *root, void *out)
{
	qwl_myclans_t *M = (qwl_myclans_t *)out;
	json_t *m, *c;
	size_t i;
	json_array_foreach(json_object_get(root, "memberships"), i, m) {
		const char *mode, *role = json_string_value(json_object_get(m, "role"));
		int k;
		c = json_object_get(m, "clan");
		mode = json_string_value(json_object_get(c, "mode"));
		k = !mode ? -1 : !strcmp(mode, "4on4") ? 0 : !strcmp(mode, "2on2") ? 1 : -1;
		if (k < 0) continue;   // (a mode the client doesn't have: not one of yours here)
		M->mode[k].id = max(0, QWLA_JInt(c, "id"));
		M->mode[k].captain = role && !strcmp(role, "captain");
	}
}

// A list of map names into dst (cap of them; one not a map's name skipped):
// how many. what: the table's name, for QWL_TableFull.
static int ParseMaps(json_t *a, char (*dst)[QWL_MAP_NAME], int cap, const char *what)
{
	json_t *v;
	size_t i;
	int n = 0;
	json_array_foreach(a, i, v) {
		if (!json_is_string(v) || !QWLA_Chars(json_string_value(v), "_-") || json_string_length(v) >= QWL_MAP_NAME) continue;
		if (n >= cap) { QWL_TableFull(what, cap); break; }
		strlcpy(dst[n++], json_string_value(v), QWL_MAP_NAME);
	}
	return n;
}

static void Parse_PracState(json_t *root, void *out)
{
	qwl_pracstate_t *P = (qwl_pracstate_t *)out;
	json_t *p = json_object_get(root, "prac");
	const char *st = json_string_value(json_object_get(p, "status"));
	P->can_challenge = json_is_true(json_object_get(root, "can_challenge"));
	P->status = !st ? QWL_PRAC_NONE : !strcmp(st, "pending") ? QWL_PRAC_PENDING : !strcmp(st, "accepted") ? QWL_PRAC_ACCEPTED
	          : !strcmp(st, "live") ? QWL_PRAC_LIVE : QWL_PRAC_NONE;
	if (P->status == QWL_PRAC_NONE) return;
	P->id = max(0, QWLA_JInt(p, "id"));
	P->bestof = max(0, QWLA_JInt(p, "bestof"));
	P->session_id = max(0, QWLA_JInt(p, "session_id"));
	P->from = max(0, QWLA_JInt(json_object_get(p, "clan1"), "id"));
	P->fixed = ParseFixed(p);
	P->kickoff = QWLA_MMTime(p, "scheduled_at");
	QWLA_CopyStr(p, "region", P->region, sizeof(P->region));
	if (!QWLA_Chars(P->region, "")) P->region[0] = '\0';   // (a continent's id: letters only)
	P->n_pool = ParseMaps(json_object_get(p, "map_pool"), P->pool, QWL_PRAC_POOL, "a prac's maps (QWL_PRAC_POOL)");
	if (!P->id) P->status = QWL_PRAC_NONE;   // (none to answer)
}

static void Parse_PracMaps(json_t *root, void *out)
{
	qwl_pracmaps_t *M = (qwl_pracmaps_t *)out;
	json_t *p;
	size_t i;
	M->n_maps = ParseMaps(json_object_get(root, "maps"), M->maps, QWL_PRAC_MAPS, "a prac's maps on offer (QWL_PRAC_MAPS)");
	M->n_default = ParseMaps(json_object_get(root, "default"), M->def, QWL_PRAC_POOL, "a prac's default maps (QWL_PRAC_POOL)");
	json_array_foreach(json_object_get(root, "presets"), i, p) {
		qwl_prac_preset_t *o;
		if (M->n_presets >= QWL_PRAC_PRESETS) { QWL_TableFull("a prac's map presets (QWL_PRAC_PRESETS)", QWL_PRAC_PRESETS); break; }
		o = &M->presets[M->n_presets];
		QWLA_CopyStr(p, "label", o->label, sizeof(o->label));
		o->n = ParseMaps(json_object_get(p, "maps"), o->maps, QWL_PRAC_POOL, "a prac preset's maps (QWL_PRAC_POOL)");
		if (o->label[0] && o->n) M->n_presets++;
	}
}

static qwla_cache_t kc_games = QWLA_CACHE(qwl_cgames_t, Parse_ClanGames);
static qwla_cache_t kc_upcoming = QWLA_CACHE_ME(qwl_cupcoming_t, Parse_ClanUpcoming, CL_SELF_SEC);   // (can_cancel: yours)
static qwla_cache_t kc_invites = QWLA_CACHE_ME(qwl_cinvites_t, Parse_ClanInvites, CL_SELF_SEC);
static qwla_cache_t kc_mine = QWLA_CACHE_ME(qwl_myclans_t, Parse_MyClans, CL_SELF_SEC);
static qwla_cache_t kc_prac = QWLA_CACHE_ME(qwl_pracstate_t, Parse_PracState, CL_SELF_SEC);
static qwla_cache_t kc_pracmaps = QWLA_CACHE(qwl_pracmaps_t, Parse_PracMaps);

void QWL_API_ClanGames(int clan_id, qwl_cgames_kind_t kind, int limit, qwl_cgames_t *out)
{
	const char *type = kind == QWL_CGAMES_PRAC ? "prac" : "official";
	char key[48], path[96];
	if (clan_id <= 0) return;
	limit = bound(1, limit, QWL_CLAN_GAMES);
	snprintf(key, sizeof(key), "%d/%s/%d", clan_id, type, limit);
	snprintf(path, sizeof(path), "/api/clans/%d/games?type=%s&limit=%d&offset=0", clan_id, type, limit);
	QWLA_CacheGet(&kc_games, key, path, out);
}

// A clan's own read: /api/clans/<id>/<what>, keyed by the clan.
static void ClanGet(qwla_cache_t *kc, int clan_id, const char *what, void *out)
{
	char key[16], path[96];
	if (clan_id <= 0) return;
	snprintf(key, sizeof(key), "%d", clan_id);
	snprintf(path, sizeof(path), "/api/clans/%d/%s", clan_id, what);
	QWLA_CacheGet(kc, key, path, out);
}

void QWL_API_ClanUpcoming(int clan_id, qwl_cupcoming_t *out) { ClanGet(&kc_upcoming, clan_id, "upcoming", out); }
void QWL_API_ClanInvites(int clan_id, qwl_cinvites_t *out) { ClanGet(&kc_invites, clan_id, "invites", out); }
void QWL_API_PracState(int clan_id, qwl_pracstate_t *out) { ClanGet(&kc_prac, clan_id, "prac-state", out); }
void QWL_API_PracMaps(int clan_id, qwl_pracmaps_t *out) { ClanGet(&kc_pracmaps, clan_id, "prac-map-options", out); }

void QWL_API_MyClans(qwl_myclans_t *out)
{
	QWLA_CacheGet(&kc_mine, "me", "/api/clans/mine", out);
}

// ---------------------------------------------------------------------------
// a clan page's changes: one at a time, in order (qwla_actq_t)

// kc's held snapshots, every key's, asked for again. Under qwla_mutex.
static void StaleAllLocked(qwla_cache_t *kc)
{
	int i;
	for (i = 0; i < QWLA_CACHE_SLOTS; i++) if (kc->slot[i].data) QWLA_CacheEdited(&kc->slot[i], true);
}

// After each answer: everything a clan's page shows. Under qwla_mutex.
static void Clan_Done(void)
{
	StaleAllLocked(&kc_clans);
	StaleAllLocked(&kc_clan);
	StaleAllLocked(&kc_upcoming);
	StaleAllLocked(&kc_invites);
	StaleAllLocked(&kc_mine);
	StaleAllLocked(&kc_prac);
}

static qwla_actq_t clan_q = QWLA_ACTQ(Clan_Done);

// POST /api/clans/<id>/<what>, body (malloc'd JSON or NULL) taken over.
static void ClanAct(int clan_id, const char *what, char *body)
{
	char path[96];
	if (clan_id <= 0) {
		free(body);
		return;
	}
	snprintf(path, sizeof(path), "/api/clans/%d/%s", clan_id, what);
	QWLA_Act(&clan_q, "POST", path, body);
}

void QWL_API_ClanInvite(int clan_id, const char *username)
{
	char name[CL_NAME_CHARS * 4 + 1];   // (UTF-8: four bytes a character at most)
	if (!QWLA_BodyText(username, CL_NAME_CHARS, name, sizeof(name))) {
		QWLA_ActRefuse(&clan_q, "Type who to invite.");
		return;
	}
	ClanAct(clan_id, "invite", QWLA_Body(json_pack("{s:s}", "username", name)));
}

void QWL_API_ClanInviteCancel(int clan_id, int invite_id)
{
	char what[48];
	if (invite_id <= 0) return;
	snprintf(what, sizeof(what), "invites/%d/cancel", invite_id);
	ClanAct(clan_id, what, NULL);
}

void QWL_API_ClanKick(int clan_id, int user_id)
{
	if (user_id > 0) ClanAct(clan_id, "kick", QWLA_Body(json_pack("{s:i}", "user_id", user_id)));
}

void QWL_API_ClanTransfer(int clan_id, int user_id)
{
	if (user_id > 0) ClanAct(clan_id, "transfer", QWLA_Body(json_pack("{s:i}", "user_id", user_id)));
}

void QWL_API_ClanLeave(int clan_id) { ClanAct(clan_id, "leave", NULL); }
void QWL_API_ClanDisband(int clan_id) { ClanAct(clan_id, "disband", NULL); }

// ask's maps as a JSON array (NULL: one isn't a map's name, or out of memory).
static json_t *PracPool(const qwl_prac_ask_t *ask)
{
	json_t *a = json_array();
	int i;
	for (i = 0; a && i < ask->n_pool && i < QWL_PRAC_POOL; i++) {
		if (!QWLA_Chars(ask->pool[i], "_-") || json_array_append_new(a, json_string(ask->pool[i]))) {
			json_decref(a);
			return NULL;
		}
	}
	return a;
}

void QWL_API_PracChallenge(int clan_id, const qwl_prac_ask_t *ask)
{
	json_t *pool;
	if (ask->bestof != 3 && ask->bestof != 5) { QWLA_ActRefuse(&clan_q, "Pick best of 3 or 5."); return; }
	if (!QWLA_Chars(ask->region, "")) { QWLA_ActRefuse(&clan_q, "Pick a server region."); return; }
	if (!isfinite(ask->kickoff) || ask->kickoff <= 0 || ask->kickoff > (double)INT_MAX) {
		QWLA_ActRefuse(&clan_q, "Pick a kickoff time.");
		return;
	}
	if (ask->n_pool < ask->bestof || ask->n_pool > QWL_PRAC_POOL) {
		QWLA_ActRefuse(&clan_q, "Pick at least as many maps as the series plays.");
		return;
	}
	if (!(pool = PracPool(ask))) { QWLA_ActRefuse(&clan_q, "Couldn't send those maps."); return; }
	ClanAct(clan_id, "prac-challenges", QWLA_Body(json_pack("{s:i, s:s, s:s, s:I, s:o}", "bestof", ask->bestof,
	        "series_format", ask->fixed ? "fixed" : "bestof", "region", ask->region,
	        "scheduled_at", (json_int_t)ask->kickoff, "map_pool", pool)));
}

void QWL_API_PracAnswer(int prac_id, qbool accept)
{
	char path[64];
	if (prac_id <= 0) return;
	snprintf(path, sizeof(path), "/api/pracs/%d/%s", prac_id, accept ? "accept" : "decline");
	QWLA_Act(&clan_q, "POST", path, NULL);
}

void QWL_API_PracCancel(int prac_id, const char *reason)
{
	char path[64], why[QWL_TCANCEL_CHARS * 4 + 1];
	if (prac_id <= 0 || !QWLA_BodyText(reason, QWL_TCANCEL_CHARS, why, sizeof(why))) {
		QWLA_ActRefuse(&clan_q, "Say why the match is called off.");
		return;
	}
	snprintf(path, sizeof(path), "/api/pracs/%d/cancel", prac_id);
	QWLA_Act(&clan_q, "POST", path, QWLA_Body(json_pack("{s:s}", "reason", why)));
}

qwl_outcome_t QWL_API_ClanOutcome(void)
{
	return QWLA_ActOutcome(&clan_q);
}

// ---------------------------------------------------------------------------
// the event stream's word (main thread)

void QWLA_ClanEvent(const char *type)
{
	if (strcmp(type, "clan_updated") && strncmp(type, "prac_", 5)) return;
	SDL_LockMutex(qwla_mutex);
	Clan_Done();   // (a clan or a prac between two moved: everything its page shows)
	SDL_UnlockMutex(qwla_mutex);
}

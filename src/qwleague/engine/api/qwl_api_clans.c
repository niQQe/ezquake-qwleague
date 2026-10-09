/*
QWLeague API client: the clan directory and a clan. The client's shape and
the shared machinery: qwl_api_internal.h.
*/

#include "quakedef.h"
#include "qwl_api.h"
#include "qwl_api_internal.h"

static qwl_clans_t       clans_cache[2];     // 4on4, 2on2 — guarded by mutex
static double            clans_at[2] = { -1000, -1000 };
static qbool             clans_busy;
static qwl_clan_detail_t clan_detail;
static double            clan_detail_at = -1000;
static qbool             clan_detail_busy;

static void ParseClan(json_t *c, qwl_clan_t *o)
{
	json_t *brief = json_object_get(c, "members_brief"), *b;
	size_t i;
	memset(o, 0, sizeof(*o));
	o->id = QWLA_JInt(c, "id");
	QWLA_CopyStr(c, "name", o->name, sizeof(o->name));
	QWLA_CopyStr(c, "team", o->team, sizeof(o->team));
	QWLA_CopyStr(c, "slug", o->slug, sizeof(o->slug));
	QWLA_CopyStr(c, "mode", o->mode, sizeof(o->mode));
	QWLA_CopyStr(c, "country", o->country, sizeof(o->country));
	QWLA_CopyStr(c, "tagline", o->tagline, sizeof(o->tagline));
	o->topcolor = QWLA_JInt(c, "topcolor");
	o->bottomcolor = QWLA_JInt(c, "bottomcolor");
	o->created_at = (double)json_integer_value(json_object_get(c, "created_at"));
	o->member_count = QWLA_JInt(c, "member_count");
	o->online_count = QWLA_JInt(c, "online_count");
	json_array_foreach(brief, i, b) {
		if (o->brief_count >= QWL_CLAN_BRIEF) break;
		QWLA_CopyStr(b, "username", o->brief[o->brief_count].username, sizeof(o->brief[0].username));
		QWLA_CopyStr(b, "avatar_id", o->brief[o->brief_count].avatar, sizeof(o->brief[0].avatar));
		o->brief[o->brief_count].online = json_is_true(json_object_get(b, "online"));
		o->brief_count++;
	}
}

static int Clans_Job(void *p)
{
	char mode[8], err[160];
	char path[256];
	static char buf[QWLA_RESP_MAX * 8];
	qwla_buf_t out = { buf, 0, sizeof(buf) };
	static qwl_clans_t got;
	json_error_t jerr;
	json_t *root;
	long status;
	int slot;

	strlcpy(mode, (const char *)p, sizeof(mode));
	free(p);
	slot = !strcmp(mode, "2on2");
	memset(&got, 0, sizeof(got));
	strlcpy(got.mode, mode, sizeof(got.mode));
	status = QWLA_Request("GET", QWLA_Va(path, sizeof(path), "/api/clans?mode=%s", mode), NULL, true, &out, NULL, err, sizeof(err));
	root = status == 200 ? json_loads(buf, 0, &jerr) : NULL;
	if (!root) {
		got.state = QWL_LADDER_FAILED;
		strlcpy(got.error, status > 0 ? QWLA_Va(path, sizeof(path), "HTTP %ld", status) : err, sizeof(got.error));
	}
	else {
		json_t *items = json_object_get(root, "items"), *tot = json_object_get(root, "totals"), *cs = json_object_get(root, "countries"), *e;
		size_t i;
		got.state = QWL_LADDER_READY;
		json_array_foreach(items, i, e) {
			if (got.count < QWL_CLANS_MAX) ParseClan(e, &got.clans[got.count++]);
		}
		got.total_clans = QWLA_JInt(tot, "clans");
		got.total_members = QWLA_JInt(tot, "members");
		got.total_online = QWLA_JInt(tot, "online");
		json_array_foreach(cs, i, e) {
			if (got.country_count >= QWL_CLAN_COUNTRIES) break;
			QWLA_CopyStr(e, "code", got.country[got.country_count], sizeof(got.country[0]));
			got.country_n[got.country_count++] = QWLA_JInt(e, "count");
		}
		json_decref(root);
	}
	SDL_LockMutex(qwla_mutex);
	if (got.state == QWL_LADDER_READY || clans_cache[slot].state != QWL_LADDER_READY) clans_cache[slot] = got;
	clans_at[slot] = Sys_DoubleTime();
	clans_busy = false;
	SDL_UnlockMutex(qwla_mutex);
	return 0;
}

void QWL_API_Clans(const char *mode, qwl_clans_t *out)
{
	int slot = !strcmp(mode, "2on2");
	SDL_LockMutex(qwla_mutex);
	if (clans_cache[slot].state == QWL_LADDER_EMPTY) clans_cache[slot].state = QWL_LADDER_LOADING;
	if (!clans_busy && Sys_DoubleTime() - clans_at[slot] > (clans_cache[slot].state == QWL_LADDER_READY ? 60 : 10)) {
		char *arg = strdup(mode);
		if (QWLA_Submit(Clans_Job, arg)) clans_busy = true;
		else free(arg);
	}
	*out = clans_cache[slot];
	SDL_UnlockMutex(qwla_mutex);
}

static int ClanDetail_Job(void *p)
{
	char key[64], mode[8], slug[48], err[160], *sl;
	char path[256];
	static char buf[QWLA_RESP_MAX * 4];
	qwla_buf_t out = { buf, 0, sizeof(buf) };
	static qwl_clan_detail_t got;
	json_error_t jerr;
	json_t *root;
	long status;

	strlcpy(key, (const char *)p, sizeof(key));
	free(p);
	sl = strchr(key, '/');
	if (!sl) return 0;
	*sl = '\0';
	strlcpy(mode, key, sizeof(mode));
	strlcpy(slug, sl + 1, sizeof(slug));
	memset(&got, 0, sizeof(got));
	strlcpy(got.mode, mode, sizeof(got.mode));
	strlcpy(got.slug, slug, sizeof(got.slug));
	status = QWLA_Request("GET", QWLA_Va(path, sizeof(path), "/api/clans/%s/%s", mode, slug), NULL, true, &out, NULL, err, sizeof(err));
	root = status == 200 ? json_loads(buf, 0, &jerr) : NULL;
	if (!root) {
		got.state = QWL_LADDER_FAILED;
		strlcpy(got.error, status > 0 ? QWLA_Va(path, sizeof(path), "HTTP %ld", status) : err, sizeof(got.error));
	}
	else {
		json_t *members = json_object_get(root, "members"), *m;
		size_t i;
		got.state = QWL_LADDER_READY;
		ParseClan(root, &got.clan);
		QWLA_CopyStr(root, "info", got.info, sizeof(got.info));
		got.captain_id = QWLA_JInt(root, "captain_id");
		got.in_tournament = json_is_true(json_object_get(root, "in_active_tournament"));
		json_array_foreach(members, i, m) {
			qwl_member_t *o;
			if (got.member_count >= QWL_CLAN_MEMBERS) break;
			o = &got.members[got.member_count++];
			o->user_id = QWLA_JInt(m, "user_id");
			QWLA_CopyStr(m, "username", o->username, sizeof(o->username));
			QWLA_CopyStr(m, "avatar_id", o->avatar, sizeof(o->avatar));
			QWLA_CopyStr(m, "cover_id", o->cover, sizeof(o->cover));
			QWLA_CopyStr(m, "frame_id", o->frame, sizeof(o->frame));
			QWLA_CopyStr(m, "country", o->country, sizeof(o->country));
			QWLA_CopyStr(m, "role", o->role, sizeof(o->role));
			o->joined_at = (double)json_integer_value(json_object_get(m, "joined_at"));
			o->online = json_is_true(json_object_get(m, "online"));
		}
		got.clan.member_count = got.member_count;
		json_decref(root);
	}
	SDL_LockMutex(qwla_mutex);
	if (!strcmp(clan_detail.slug, slug) && !strcmp(clan_detail.mode, mode)) {
		if (got.state == QWL_LADDER_READY || clan_detail.state != QWL_LADDER_READY) clan_detail = got;
		clan_detail_at = Sys_DoubleTime();
	}
	clan_detail_busy = false;
	SDL_UnlockMutex(qwla_mutex);
	return 0;
}

void QWL_API_ClanDetail(const char *mode, const char *slug, qwl_clan_detail_t *out)
{
	SDL_LockMutex(qwla_mutex);
	if (strcmp(clan_detail.slug, slug) || strcmp(clan_detail.mode, mode)) {
		memset(&clan_detail, 0, sizeof(clan_detail));
		strlcpy(clan_detail.mode, mode, sizeof(clan_detail.mode));
		strlcpy(clan_detail.slug, slug, sizeof(clan_detail.slug));
		clan_detail.state = QWL_LADDER_LOADING;
		clan_detail_at = -1000;
	}
	if (!clan_detail_busy && slug[0] && Sys_DoubleTime() - clan_detail_at > (clan_detail.state == QWL_LADDER_READY ? 60 : 10)) {
		char *arg = strdup(va("%s/%s", mode, slug));
		if (QWLA_Submit(ClanDetail_Job, arg)) clan_detail_busy = true;
		else free(arg);
	}
	*out = clan_detail;
	SDL_UnlockMutex(qwla_mutex);
}

// ---------------------------------------------------------------------------

/*
QWLeague API client: the clan directory and a clan. The client's shape and
the shared machinery: qwl_api_internal.h.
*/

#include "quakedef.h"
#include "qwl_api.h"
#include "qwl_api_internal.h"
#include "qwl_host.h"

// A clan as the directory and its own page list it.
static void ParseClanRow(json_t *c, qwl_clan_t *o)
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

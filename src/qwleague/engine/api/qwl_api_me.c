/*
QWLeague API client: who you are — the UserSession payload (/api/me, what
signing in answers, what changing your continent answers) into qwl_me_t.
Nothing of the network's, so it's tested and fuzzed on its own. Who asks
for it: qwl_api_auth.c; the shared machinery: qwl_api_internal.h.
*/

#include "quakedef.h"
#include "qwl_api.h"
#include "qwl_api_internal.h"

#include <limits.h>

// A count off a UserSession: one that doesn't fit an int (a lie) is 0.
static int MeInt(json_t *root, const char *key)
{
	json_int_t v = json_integer_value(json_object_get(root, key));
	return v >= INT_MIN && v <= INT_MAX ? (int)v : 0;
}

// Where you're matched, off a UserSession: a continent the client doesn't
// know is none (the dock offers the ones it does), a cap out of range the
// default; your choices per server the ids that are ones.
static void MePrefs(json_t *root, qwl_me_t *out)
{
	const char *pref = json_string_value(json_object_get(root, "pref_continent")), *sugg = json_string_value(json_object_get(root, "suggested_continent"));
	const char *c = pref ? QWLA_Continent(pref) : NULL, *sug = sugg ? QWLA_Continent(sugg) : NULL;
	json_int_t cap = json_integer_value(json_object_get(root, "ping_cap_ms"));
	strlcpy(out->continent, c ? c : "", sizeof(out->continent));
	strlcpy(out->suggested_continent, sug ? sug : "", sizeof(out->suggested_continent));
	out->ping_cap_ms = cap >= QWL_PING_CAP_MIN && cap <= QWL_PING_CAP_MAX ? (int)cap : QWL_PING_CAP_DEFAULT;
	QWLA_ParseRegionSet(json_object_get(root, "allowed_regions"), &out->always);
	QWLA_ParseRegionSet(json_object_get(root, "blocked_regions"), &out->never);
}

// The UserSession payload (/api/me, /api/login, the exchange) -> qwl_me_t.
qbool QWLA_ParseMe(const char *body, qwl_me_t *out)
{
	json_error_t jerr;
	json_t *root = json_loads(body, 0, &jerr);
	if (!root || !json_is_string(json_object_get(root, "username"))) {
		if (root) json_decref(root);
		return false;
	}
	memset(out, 0, sizeof(*out));
	QWLA_CopyStr(root, "username", out->username, sizeof(out->username));
	QWLA_CopyStr(root, "country", out->country, sizeof(out->country));
	QWLA_CopyStr(root, "avatar_id", out->avatar_id, sizeof(out->avatar_id));
	QWLA_CopyStr(root, "cover_id", out->cover_id, sizeof(out->cover_id));
	QWLA_CopyStr(root, "frame_id", out->frame_id, sizeof(out->frame_id));
	QWLA_CopyStr(root, "title_id", out->title_id, sizeof(out->title_id));
	QWLA_CopyBytes(root, "ingame_nick", out->nick, sizeof(out->nick));
	out->id = MeInt(root, "id");
	out->elo = MeInt(root, "elo");
	out->career_wins = MeInt(root, "career_wins");
	out->is_admin = json_is_true(json_object_get(root, "is_admin"));
	MePrefs(root, out);
	out->state = QWL_ME_READY;
	json_decref(root);
	return true;
}

char *QWLA_ProfileBody(const char *me, const char *change)
{
	static const char *const fields[] = { "country", "bio", "twitch", "qw_wiki" };
	json_error_t jerr;
	json_t *have = json_loads(me, 0, &jerr), *o = json_loads(change, 0, &jerr);
	qbool ok = json_is_object(have) && json_is_object(o);
	int i;
	for (i = 0; ok && i < (int)(sizeof(fields) / sizeof(fields[0])); i++) {
		json_t *v = json_object_get(have, fields[i]);
		ok = v && !json_object_set(o, fields[i], v);   // (one it doesn't say: not known to be empty, so not cleared)
	}
	if (have) json_decref(have);
	if (!ok && o) json_decref(o);
	return ok ? QWLA_Body(o) : NULL;
}

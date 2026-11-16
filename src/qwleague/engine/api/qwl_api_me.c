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

// A string of raw Quake charset bytes (ingame_nick: each a code point 0-255,
// so UTF-8 on the wire) back to the bytes; anything past 255 dropped.
static void CopyBytes(json_t *root, const char *key, char *dst, size_t n)
{
	const unsigned char *s = (const unsigned char *)json_string_value(json_object_get(root, key));
	size_t i = 0;
	while (s && *s && i + 1 < n) {
		unsigned int c = *s++;
		if (c >= 0xc0 && c < 0xe0 && (*s & 0xc0) == 0x80) c = ((c & 0x1f) << 6) | (*s++ & 0x3f);
		else if (c >= 0x80) {   // longer, or stray: not one of the 256
			while ((*s & 0xc0) == 0x80) s++;
			continue;
		}
		if (c > 0 && c < 256) dst[i++] = (char)c;
	}
	dst[i] = '\0';
}

// A count off a UserSession: one that doesn't fit an int (a lie) is 0.
static int MeInt(json_t *root, const char *key)
{
	json_int_t v = json_integer_value(json_object_get(root, key));
	return v >= INT_MIN && v <= INT_MAX ? (int)v : 0;
}

// Where you're matched, off a UserSession: a continent the client doesn't
// know is none (the dock offers the ones it does), a cap out of range the
// default.
static void MePrefs(json_t *root, qwl_me_t *out)
{
	const char *pref = json_string_value(json_object_get(root, "pref_continent")), *sugg = json_string_value(json_object_get(root, "suggested_continent"));
	const char *c = pref ? QWLA_Continent(pref) : NULL, *sug = sugg ? QWLA_Continent(sugg) : NULL;
	json_int_t cap = json_integer_value(json_object_get(root, "ping_cap_ms"));
	strlcpy(out->continent, c ? c : "", sizeof(out->continent));
	strlcpy(out->suggested_continent, sug ? sug : "", sizeof(out->suggested_continent));
	out->ping_cap_ms = cap >= QWL_PING_CAP_MIN && cap <= QWL_PING_CAP_MAX ? (int)cap : QWL_PING_CAP_DEFAULT;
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
	CopyBytes(root, "ingame_nick", out->nick, sizeof(out->nick));
	out->id = MeInt(root, "id");
	out->elo = MeInt(root, "elo");
	out->career_wins = MeInt(root, "career_wins");
	out->is_admin = json_is_true(json_object_get(root, "is_admin"));
	MePrefs(root, out);
	out->state = QWL_ME_READY;
	json_decref(root);
	return true;
}

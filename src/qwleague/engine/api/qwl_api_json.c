/*
QWLeague API client: the JSON helpers every area's parser uses. Each reads
one key of an object, and turns anything missing or of the wrong type into
its "none". The core: qwl_api.c; the rest: qwl_api_internal.h.
*/

#include "quakedef.h"
#include "qwl_api.h"
#include "qwl_api_internal.h"

#include <jansson.h>

// JSON helpers every area's parser uses: a string into a fixed buffer ("" when
// it's missing or not a string), an integer (0), a number (`none`).
void QWLA_CopyStr(json_t *obj, const char *key, char *dst, size_t n)
{
	json_t *v = json_object_get(obj, key);
	if (json_is_string(v)) strlcpy(dst, json_string_value(v), n);
	else dst[0] = '\0';
}

int QWLA_JInt(json_t *o, const char *k)
{
	return (int)json_integer_value(json_object_get(o, k));
}

// A side (a team, a winner): 1 or 2; anything else — none, a draw, a value
// out of range — is 0. What indexes the sides' arrays reads it through here.
int QWLA_JSide(json_t *o, const char *k)
{
	int t = QWLA_JInt(o, k);
	return t == 1 || t == 2 ? t : 0;
}

// A flag the API sends as true or as 1 (the brain's columns are 0 / 1): set
// for either; anything else (false, 0, null, missing, a string) unset.
qbool QWLA_JFlag(json_t *o, const char *k)
{
	json_t *v = json_object_get(o, k);
	return json_is_true(v) || (json_is_integer(v) && json_integer_value(v) != 0);
}

float QWLA_JNum(json_t *o, const char *k, float none)
{
	json_t *v = json_object_get(o, k);
	return json_is_number(v) ? (float)json_number_value(v) : none;
}

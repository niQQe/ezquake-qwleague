/*
QWLeague API client: the JSON helpers every area's parser uses. Each reads
one key of an object, and turns anything missing or of the wrong type into
its "none". The core: qwl_api.c; the rest: qwl_api_internal.h.
*/

#include "quakedef.h"
#include "qwl_api.h"
#include "qwl_api_internal.h"

#include <jansson.h>
#include <float.h>
#include <limits.h>
#include <math.h>

void QWLA_CopyText(const char *src, char *dst, size_t n)
{
	size_t len, start, need;
	unsigned char lead;
	if (n == 0 || strlcpy(dst, src, n) < n) return;
	len = strlen(dst);
	start = len;
	while (start > 0 && ((unsigned char)dst[start - 1] & 0xC0) == 0x80) start--;   // back over the last character's continuation bytes...
	if (start == 0) return;
	lead = (unsigned char)dst[--start];                                              // ...to its lead byte: whole, or dropped
	need = lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : lead >= 0xC0 ? 2 : 1;
	if (len - start < need) dst[start] = '\0';
}

// The length of the well-formed UTF-8 character at s (RFC 3629: no overlong
// form, surrogate or code point past U+10FFFF), 0 when it isn't one. s is
// NUL-terminated: nothing past a byte that fails is read.
static size_t Utf8Char(const unsigned char *s)
{
	unsigned char lo = 0x80, hi = 0xBF;
	size_t n, i;
	if (s[0] < 0x80) return 1;
	if (s[0] >= 0xC2 && s[0] <= 0xDF) n = 2;
	else if (s[0] >= 0xE0 && s[0] <= 0xEF) n = 3;
	else if (s[0] >= 0xF0 && s[0] <= 0xF4) n = 4;
	else return 0;
	if (s[0] == 0xE0) lo = 0xA0;        // (below: overlong)
	else if (s[0] == 0xED) hi = 0x9F;   // (above: a surrogate)
	else if (s[0] == 0xF0) lo = 0x90;   // (below: overlong)
	else if (s[0] == 0xF4) hi = 0x8F;   // (above: past U+10FFFF)
	if (s[1] < lo || s[1] > hi) return 0;
	for (i = 2; i < n; i++) {
		if ((s[i] & 0xC0) != 0x80) return 0;
	}
	return n;
}

qbool QWLA_BodyText(const char *text, int max_chars, char *dst, size_t n)
{
	const unsigned char *s = (const unsigned char *)text;
	size_t len, i = 0, out = 0, chars = 0, k;
	while (*s && isspace(*s)) s++;
	len = strlen((const char *)s);
	while (len > 0 && isspace(s[len - 1])) len--;
	if (len == 0 || max_chars <= 0) return false;
	while (i < len) {
		k = Utf8Char(s + i);   // (a sequence never runs into the trimmed spaces: they aren't continuation bytes)
		if (out + (k ? k : 1) >= n || ++chars > (size_t)max_chars) return false;
		if (k) memcpy(dst + out, s + i, k);
		else dst[out] = '?';
		out += k ? k : 1;
		i += k ? k : 1;
	}
	dst[out] = '\0';
	return true;
}

// JSON helpers every area's parser uses: a string into a fixed buffer ("" when
// it's missing or not a string), an integer (0), a number (`none`).
// (a string too long for dst is cut at a character's start: QWLA_CopyText)
void QWLA_CopyStr(json_t *obj, const char *key, char *dst, size_t n)
{
	json_t *v = json_object_get(obj, key);
	if (!json_is_string(v)) {
		dst[0] = '\0';
		return;
	}
	QWLA_CopyText(json_string_value(v), dst, n);
}

void QWLA_CopyBytes(json_t *obj, const char *key, char *dst, size_t n)
{
	const unsigned char *s = (const unsigned char *)json_string_value(json_object_get(obj, key));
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

// (outside int's range: none, as a missing one is)
int QWLA_JInt(json_t *o, const char *k)
{
	json_int_t v = json_integer_value(json_object_get(o, k));
	return v >= INT_MIN && v <= INT_MAX ? (int)v : 0;
}

// a + b, held at INT_MAX / INT_MIN rather than overflowing (what's summed
// came from outside: a frag count can be anything).
int QWLA_AddSat(int a, int b)
{
	long long s = (long long)a + b;
	return s > INT_MAX ? INT_MAX : s < INT_MIN ? INT_MIN : (int)s;
}

// ...v itself when it's an integer that fits an int, else none.
int QWLA_JIntOr(json_t *v, int none)
{
	json_int_t n = json_integer_value(v);
	return json_is_integer(v) && n >= INT_MIN && n <= INT_MAX ? (int)n : none;
}

// ...the integer at index i of array a, the same way.
int QWLA_JIntAt(json_t *a, size_t i)
{
	json_int_t v = json_integer_value(json_array_get(a, i));
	return v >= INT_MIN && v <= INT_MAX ? (int)v : 0;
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

// (not finite, or past a float's range: none)
float QWLA_JNum(json_t *o, const char *k, float none)
{
	json_t *v = json_object_get(o, k);
	double d;
	if (!json_is_number(v)) return none;
	d = json_number_value(v);
	return isfinite(d) && fabs(d) <= FLT_MAX ? (float)d : none;
}

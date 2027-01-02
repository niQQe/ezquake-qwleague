/*
The client's self-update: a release read from its JSON — see
qwl_update_internal.h. Pure (nothing of the engine's): the tests build it
against the stub engine.

The API's manifest and the install's own index are the same JSON (the index
is the manifest an install came from, kept), so one parser reads both. It
holds a release to the API's own rules (routers/client_release.py) whatever
the API sent: a path that could leave the game folder, a hash that isn't
one, a files_base that isn't https never get past here.
*/

#include "quakedef.h"
#include "qwl_update.h"
#include "qwl_update_internal.h"

#include <jansson.h>

#define PATH_PARTS     8
#define PART_LEN       64
#define SIZE_MAX_BYTES ((int64_t)1 << 31)   // one file's size at most (the API's; qwl_update.c's download cap)

// Why it isn't a release, into (err, errn): false, for the caller to return.
static qbool Refuse(char *err, size_t errn, const char *why)
{
	strlcpy(err, why, errn);
	return false;
}

static qbool PathChar(char c)
{
	return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-';
}

// Whether a path part (len characters at p) is a name Windows keeps for a
// device (con, prn, aux, nul, com1-9, lpt1-9, whatever its extension).
static qbool WindowsDevice(const char *p, int len)
{
	static const char *const devices[] = { "con", "prn", "aux", "nul" };
	int stem, i;
	for (stem = 0; stem < len && p[stem] != '.'; stem++) {
	}
	for (i = 0; i < (int)(sizeof(devices) / sizeof(devices[0])); i++) {
		if (stem == 3 && !strncasecmp(p, devices[i], 3)) return true;
	}
	return stem == 4 && (!strncasecmp(p, "com", 3) || !strncasecmp(p, "lpt", 3)) && p[3] >= '1' && p[3] <= '9';
}

// Whether path ends with one of the names the client keeps for itself: its
// index, and what it stages with (.new, .old, .part, .tmp).
static qbool ClientOwn(const char *path, size_t len)
{
	static const char *const suffixes[] = { ".new", ".old", ".part", ".tmp" };
	size_t i, n;
	if (!strcasecmp(path, QWL_UPDATE_INDEX)) return true;
	for (i = 0; i < sizeof(suffixes) / sizeof(suffixes[0]); i++) {
		n = strlen(suffixes[i]);
		if (len >= n && !strcasecmp(path + len - n, suffixes[i])) return true;
	}
	return false;
}

qbool QWLU_PathOk(const char *path)
{
	int parts = 0, part_len = 0;
	size_t i;
	for (i = 0; path[i]; i++) {
		if (path[i] == '/') {
			if (!part_len || path[i - 1] == '.' || WindowsDevice(path + i - part_len, part_len)) return false;   // (empty, "x.", "con")
			part_len = 0;
			continue;
		}
		if (!PathChar(path[i]) || (!part_len && path[i] == '.')) return false;   // (no part starts with a dot: no "..")
		if (!part_len++) parts++;
		if (part_len > PART_LEN) return false;
	}
	if (!part_len || path[i - 1] == '.' || WindowsDevice(path + i - part_len, part_len)) return false;
	return parts <= PATH_PARTS && i < QWLU_PATH && !ClientOwn(path, i);
}

// Whether s is a version as the API takes it: [0-9A-Za-z][0-9A-Za-z.+~_-]*.
static qbool VersionOk(const char *s)
{
	size_t i;
	if (!s[0] || !((s[0] >= '0' && s[0] <= '9') || (s[0] >= 'a' && s[0] <= 'z') || (s[0] >= 'A' && s[0] <= 'Z'))) return false;
	for (i = 1; s[i]; i++) {
		if (!PathChar(s[i]) && s[i] != '+' && s[i] != '~') return false;
	}
	return i < QWLU_VERSION;
}

static qbool HashOk(const char *s)
{
	size_t i;
	for (i = 0; s[i]; i++) {
		if (!((s[i] >= '0' && s[i] <= '9') || (s[i] >= 'a' && s[i] <= 'f'))) return false;
	}
	return i == 64;
}

// Whether s is a files_base the client may fetch from: https, or http to this
// machine (a local stand-in), then only URL characters, no space or quote.
static qbool BaseOk(const char *s)
{
	static const char *const ok[] = { "https://", "http://localhost:", "http://localhost/", "http://127.0.0.1:", "http://127.0.0.1/" };
	size_t i, at = 0;
	for (i = 0; i < sizeof(ok) / sizeof(ok[0]) && !at; i++) {
		if (!strncmp(s, ok[i], strlen(ok[i]))) at = strlen(ok[i]);
	}
	if (!at || strlen(s) >= QWLU_BASE) return false;
	for (i = at; s[i]; i++) {
		if (!PathChar(s[i]) && !strchr("/:%~", s[i])) return false;
	}
	return i > at;
}

// A string field of o into (dst, n) when it's there and fits; false else.
static qbool Str(json_t *o, const char *key, char *dst, size_t n)
{
	const char *v = json_string_value(json_object_get(o, key));
	return v && strlcpy(dst, v, n) < n;
}

// File i of the files array into f: false, why in err, when it isn't one.
static qbool File(json_t *j, qwlu_file_t *f, char *err, size_t errn)
{
	json_t *size = json_object_get(j, "size");
	json_int_t v;
	if (!json_is_object(j) || !Str(j, "path", f->path, sizeof(f->path)) || !QWLU_PathOk(f->path)) {
		return Refuse(err, errn, "a file's path isn't one");
	}
	if (!Str(j, "sha256", f->sha256, sizeof(f->sha256)) || !HashOk(f->sha256)) return Refuse(err, errn, "a file's hash isn't one");
	if (!json_is_integer(size) || (v = json_integer_value(size)) < 0 || v > SIZE_MAX_BYTES) {
		return Refuse(err, errn, "a file's size isn't one");
	}
	f->size = (int64_t)v;
	return true;
}

// Whether some file before i has i's path (in any case: Windows' paths).
static qbool Twice(const qwlu_release_t *r, int i)
{
	int k;
	for (k = 0; k < i; k++) {
		if (!strcasecmp(r->files[k].path, r->files[i].path)) return true;
	}
	return false;
}

qbool QWLU_Parse(const char *text, size_t len, qwlu_release_t *r, char *err, size_t errn)
{
	json_error_t jerr;
	json_t *o, *files;
	size_t i, n;
	qbool ok = false;

	memset(r, 0, sizeof(*r));
	err[0] = '\0';
	if (!(o = json_loadb(text, len, JSON_REJECT_DUPLICATES, &jerr))) return Refuse(err, errn, "not JSON");
	files = json_object_get(o, "files");
	n = json_array_size(files);
	if (!json_is_object(o) || !Str(o, "platform", r->platform, sizeof(r->platform))) Refuse(err, errn, "no platform");
	else if (!Str(o, "version", r->version, sizeof(r->version)) || !VersionOk(r->version)) Refuse(err, errn, "no version, or a bad one");
	else if (json_object_get(o, "files_base") && (!Str(o, "files_base", r->files_base, sizeof(r->files_base)) || !BaseOk(r->files_base))) {
		Refuse(err, errn, "files_base isn't https");
	}
	else if (!json_is_array(files) || !n || n > QWLU_FILES) Refuse(err, errn, "no files, or too many");
	else {
		for (i = 0; i < n && File(json_array_get(files, i), &r->files[i], err, errn); i++) {
			if (Twice(r, (int)i)) {
				Refuse(err, errn, "a path twice");
				break;
			}
		}
		ok = i == n;
		r->n = ok ? (int)n : 0;   // (n <= QWLU_FILES: an int)
	}
	json_decref(o);
	return ok;
}

qbool QWLU_ReleaseFor(const char *json, const char *platform)
{
	json_error_t jerr;
	json_t *o = json_loads(json, JSON_REJECT_DUPLICATES, &jerr);
	const char *p = json_string_value(json_object_get(o, "platform"));
	qbool ours = p && !strcmp(p, platform);
	json_decref(o);
	return ours;
}

int QWLU_Changed(const qwlu_release_t *have, const qwlu_release_t *want, int *out, int max)
{
	int i, k, found = 0;
	for (i = 0; i < want->n; i++) {
		for (k = 0; k < have->n; k++) {
			if (!strcasecmp(have->files[k].path, want->files[i].path) && !strcmp(have->files[k].sha256, want->files[i].sha256)) break;
		}
		if (k < have->n) continue;
		if (found < max) out[found] = i;
		found++;
	}
	return found;
}

#define COMMIT_MIN 7   // a commit's hex digits at least, to be told from another

qbool QWLU_OtherCommit(const char *release, const char *build)
{
	const char *a = strrchr(release, '-'), *b = strchr(build, '~');
	size_t na, nb;
	if (!a || !b) return false;
	na = strspn(++a, "0123456789abcdef");
	nb = strspn(++b, "0123456789abcdef");
	if (na < COMMIT_MIN || nb < COMMIT_MIN || strspn(b, "0") == nb) return false;   // (no git where it was built: all zeros)
	return strncmp(a, b, na < nb ? na : nb) != 0;
}

/*
The import's parsers of what other programs wrote, where a player's old
ezQuake is found from — see qwl_import_internal.h. Pure (nothing of the
engine's): the tests build it against the stub engine.

Everything here is outside data (the registry, Steam's files, the desktop's):
a path comes out only absolute, with no control byte, and fitting, or not at
all. A line is read up to its '\n', its '\r' dropped.
*/

#include "quakedef.h"
#include "qwl_import_internal.h"

#define LINE_MAX_LEN  4096   // a line longer is passed over (none we read is near it)

// The next line from text[*at] (moved past it): its start and length, '\r' off.
// NULL at the end.
static const char *NextLine(const char *text, size_t len, size_t *at, size_t *line_len)
{
	const char *line, *nl;
	if (*at >= len) return NULL;
	line = text + *at;
	nl = (const char *)memchr(line, '\n', len - *at);
	*line_len = nl ? (size_t)(nl - line) : len - *at;
	*at += *line_len + (nl ? 1 : 0);
	if (*line_len && line[*line_len - 1] == '\r') (*line_len)--;
	return line;
}

qbool QWLI_AbsolutePath(const char *p, size_t len, char *dst, size_t n)
{
	size_t i;
	qbool posix = len >= 1 && p[0] == '/' && !(len >= 2 && (p[1] == '/' || p[1] == '\\'));   // (not "//host/...": a network share)
	qbool letter = len >= 3 && ((p[0] >= 'A' && p[0] <= 'Z') || (p[0] >= 'a' && p[0] <= 'z'));
	qbool drive = letter && p[1] == ':' && (p[2] == '\\' || p[2] == '/');
	dst[0] = '\0';
	if (!(posix || drive) || len >= n) return false;
	for (i = 0; i < len; i++) {
		if ((unsigned char)p[i] < 0x20 || p[i] == 0x7f) return false;
	}
	memcpy(dst, p, len);
	dst[len] = '\0';
	return true;
}

qbool QWLI_CommandProgram(const char *cmd, size_t len, char *dst, size_t n)
{
	size_t i = 0, start, end;
	dst[0] = '\0';
	while (i < len && (cmd[i] == ' ' || cmd[i] == '\t')) i++;
	if (i < len && cmd[i] == '"') {
		start = ++i;
		while (i < len && cmd[i] != '"') i++;
		if (i == len) return false;   // (never closed)
		end = i;
	}
	else {
		start = i;
		while (i < len && cmd[i] != ' ' && cmd[i] != '\t') i++;
		end = i;
	}
	return QWLI_AbsolutePath(cmd + start, end - start, dst, n);
}

// A quoted VDF token at line[*at] (spaces before it skipped; moved past it),
// its escapes taken off (\\ \" and the like: the byte after the backslash),
// into (dst, n). False when there's none, it's never closed, or won't fit.
static qbool Quoted(const char *line, size_t len, size_t *at, char *dst, size_t n)
{
	size_t i = *at, o = 0;
	while (i < len && (line[i] == ' ' || line[i] == '\t')) i++;
	if (i >= len || line[i] != '"') return false;
	for (i++; i < len && line[i] != '"'; i++) {
		if (line[i] == '\\' && i + 1 < len) i++;
		if (o + 1 >= n) return false;
		dst[o++] = line[i];
	}
	if (i >= len) return false;
	dst[o] = '\0';
	*at = i + 1;
	return true;
}

// A key that's all digits: the old format's library ("1" "D:\\SteamLibrary").
static qbool Digits(const char *s)
{
	if (!*s) return false;
	for (; *s; s++) {
		if (*s < '0' || *s > '9') return false;
	}
	return true;
}

int QWLI_SteamLibraries(const char *text, size_t len, char (*out)[MAX_OSPATH], int max)
{
	char key[32], value[MAX_OSPATH], path[MAX_OSPATH];
	size_t at = 0, line_len, i;
	const char *line;
	int found = 0;

	while ((line = NextLine(text, len, &at, &line_len)) != NULL) {
		i = 0;
		if (line_len > LINE_MAX_LEN || !Quoted(line, line_len, &i, key, sizeof(key))) continue;
		if (!Quoted(line, line_len, &i, value, sizeof(value))) continue;
		if (strcmp(key, "path") && !Digits(key)) continue;
		if (!QWLI_AbsolutePath(value, strlen(value), path, sizeof(path))) continue;
		if (found < max) strlcpy(out[found], path, MAX_OSPATH);
		found++;
	}
	return found;
}

// Whether line (len bytes) is exactly the section header `name` ("[...]").
static qbool Section(const char *line, size_t len, const char *name)
{
	return len == strlen(name) && !memcmp(line, name, len);
}

qbool QWLI_DesktopProgram(const char *text, size_t len, char *dst, size_t n)
{
	static const char entry[] = "Exec=";
	size_t at = 0, line_len;
	const char *line;
	qbool in = false;

	dst[0] = '\0';
	while ((line = NextLine(text, len, &at, &line_len)) != NULL) {
		if (line_len && line[0] == '[') in = Section(line, line_len, "[Desktop Entry]");
		else if (in && line_len >= sizeof(entry) - 1 && !memcmp(line, entry, sizeof(entry) - 1)) {
			return QWLI_CommandProgram(line + sizeof(entry) - 1, line_len - (sizeof(entry) - 1), dst, n);
		}
	}
	return false;
}

// A .desktop file's name, as a handler's list names it: [A-Za-z0-9._-],
// ending .desktop.
static qbool DesktopName(const char *s, size_t len)
{
	static const char ext[] = ".desktop";
	size_t i;
	if (len <= sizeof(ext) - 1 || memcmp(s + len - (sizeof(ext) - 1), ext, sizeof(ext) - 1)) return false;
	for (i = 0; i < len; i++) {
		char c = s[i];
		if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-')) return false;
	}
	return true;
}

qbool QWLI_QwHandler(const char *text, size_t len, char *dst, size_t n)
{
	static const char key[] = "x-scheme-handler/qw=";
	size_t at = 0, line_len, first;
	const char *line, *value;
	qbool in = false;

	dst[0] = '\0';
	while ((line = NextLine(text, len, &at, &line_len)) != NULL) {
		if (line_len && line[0] == '[') {
			in = Section(line, line_len, "[Default Applications]");
			continue;
		}
		if (!in || line_len < sizeof(key) - 1 || memcmp(line, key, sizeof(key) - 1)) continue;
		value = line + sizeof(key) - 1;
		first = 0;
		while (first < line_len - (sizeof(key) - 1) && value[first] != ';') first++;
		if (!DesktopName(value, first) || first >= n) return false;
		memcpy(dst, value, first);
		dst[first] = '\0';
		return true;
	}
	return false;
}

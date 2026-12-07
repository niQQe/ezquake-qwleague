/*
QWLeague host: its helpers with nothing of the engine's in them, so the
tests build them on their own (tools/tests/test_host.c): files written
whole (c-standard §14), numbers from outside text (§13). Declared in
qwl_host.h, as the rest of the host is (qwl_host.c).
*/

#include "quakedef.h"
#include "qwl_host.h"

#include <ctype.h>
#include <errno.h>
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <io.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

#define HOST_REPLACE_TRIES    5    // a file being replaced while something reads it (a virus scanner): tried this often...
#define HOST_REPLACE_RETRY_MS 20   // ...this far apart
#define HOST_QUAKE_PLAIN      0x7f // a Quake byte without its coloured charset's bit...
#define HOST_QUAKE_RED        0x80 // ...and the bit itself
#define HOST_GOLD0            18   // KTX's gold digits (dig3): 0 is this byte, that bit aside
#define HOST_COUNT_DIGITS     3    // a countdown's seconds: this many digits at most (more is no countdown's)

// ---------------------------------------------------------------------------
// files

qbool QWL_Host_FlushFile(FILE *f)
{
	if (fflush(f) != 0) return false;
#ifdef _WIN32
	return _commit(_fileno(f)) == 0;
#else
	return fsync(fileno(f)) == 0;
#endif
}

qbool QWL_Host_ReplaceFile(const char *from, const char *to)
{
#ifdef _WIN32
	int tries;
	for (tries = 1; !MoveFileExA(from, to, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH); tries++) {
		if (GetLastError() != ERROR_SHARING_VIOLATION || tries >= HOST_REPLACE_TRIES) return false;
		Sleep(HOST_REPLACE_RETRY_MS);
	}
	return true;
#else
	char dir[MAX_OSPATH], *slash;
	int fd;
	qbool ok;
	if (rename(from, to) != 0) return false;
	strlcpy(dir, to, sizeof(dir));
	if (!(slash = strrchr(dir, '/'))) return true;
	*slash = '\0';
	if ((fd = open(dir[0] ? dir : "/", O_RDONLY)) < 0) return false;   // the folder's entry for it made to last too
	ok = fsync(fd) == 0;
	return close(fd) == 0 && ok;
#endif
}

// ---------------------------------------------------------------------------
// numbers from outside text

qbool QWL_ParseInt(const char *s, int lo, int hi, int *out)
{
	char *end;
	long v;
	errno = 0;
	v = strtol(s, &end, 10);
	if (end == s || errno == ERANGE || v < lo || v > hi) return false;
	*out = (int)v;
	return true;
}

int QWL_ParseFloats(const char *s, float *out, int n)
{
	int i;
	for (i = 0; i < n; i++) {
		char *end;
		double v;
		errno = 0;
		v = strtod(s, &end);
		if (end == s || errno == ERANGE || !isfinite(v) || fabs(v) > FLT_MAX) break;
		out[i] = (float)v;
		s = end;
	}
	return i;
}

// KTX's word on a player's readiness, as redtext (the coloured charset; its
// spaces left plain), after the player's name and a plain space.
static qbool Host_RedAt(const char *s, const char *plain)
{
	for (; *plain; s++, plain++) {
		unsigned char want = (unsigned char)*plain;
		if (want > ' ') want |= HOST_QUAKE_RED;   // (as KTX's redtext: the charset's bit on all but spaces)
		if ((unsigned char)*s != want) return false;    // (a short one ends at its NUL)
	}
	return true;
}

int QWL_ParseReady(const char *str, char *name, size_t n)
{
	static const char *const words[2] = { "is not ready", "is ready" };
	size_t at, last = 0;
	int w, said = -1;
	for (at = 0; str[at]; at++) {   // the last place the words are: a name with them in it (in red) is all name
		if (!at || str[at - 1] != ' ') continue;   // (the words come after a space)
		for (w = 0; w < 2; w++) {
			char after;
			if (!Host_RedAt(str + at, words[w])) continue;
			after = str[at + strlen(words[w])];
			if (after && after != '\n' && after != ' ') continue;   // (KTX's own lines end there, or go on with a team or tag)
			last = at;
			said = w;
		}
	}
	if (said < 0 || last - 1 == 0 || last - 1 >= n) return -1;   // (not one; no name, or one longer than a name can be)
	memcpy(name, str, last - 1);
	name[last - 1] = '\0';
	return said;
}

int QWL_ParseCountdown(const char *str)
{
	static const char word[] = "countdown:";
	int i, n = 0, digits;
	for (i = 0; word[i]; i++) if (tolower((unsigned char)str[i] & HOST_QUAKE_PLAIN) != word[i]) return 0;   // (a short one ends at its NUL)
	while (((unsigned char)str[i] & HOST_QUAKE_PLAIN) == ' ') i++;
	for (digits = 0; ; i++, digits++) {
		int c = (unsigned char)str[i] & HOST_QUAKE_PLAIN;
		if (c >= '0' && c <= '9') c -= '0';
		else if (c >= HOST_GOLD0 && c <= HOST_GOLD0 + 9) c -= HOST_GOLD0;
		else break;
		if (digits == HOST_COUNT_DIGITS) return 0;   // (a digit too many: no countdown's)
		n = n * 10 + c;
	}
	return n;
}

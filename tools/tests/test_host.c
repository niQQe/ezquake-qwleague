/*
qwl_host_io.c: the host's helpers with nothing of the engine's — numbers
from outside text (a server's info keys, a map's entities, our files), and
files written whole. The numbers' edges (past the range, past what the type
holds, not numbers at all, NaN and infinity) and the replace's (over a file
there, from one that isn't).
*/

#include "quakedef.h"
#include "qwl_host.h"
#include "qwl_test.h"

#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void Ints(void)
{
	int v = 7;
	CHECK(QWL_ParseInt("15 min left", 0, 100, &v) && v == 15);   // what follows the number ignored
	CHECK(QWL_ParseInt("  -3", -5, 5, &v) && v == -3);
	v = 7;
	CHECK(!QWL_ParseInt("", 0, 100, &v) && v == 7);              // none: untouched
	CHECK(!QWL_ParseInt("abc", 0, 100, &v) && v == 7);
	CHECK(!QWL_ParseInt("101", 0, 100, &v) && v == 7);           // out of lo..hi
	CHECK(!QWL_ParseInt("-1", 0, 100, &v) && v == 7);
	CHECK(!QWL_ParseInt("99999999999999999999", 0, 2147483647, &v) && v == 7);   // past a long
	CHECK(QWL_ParseInt("2147483647", 0, 2147483647, &v) && v == 2147483647);
}

static void Floats(void)
{
	float f[3] = { 9, 9, 9 };
	CHECK(QWL_ParseFloats("1 -2.5 3", f, 3) == 3 && f[0] == 1 && f[1] == -2.5f && f[2] == 3);
	CHECK(QWL_ParseFloats("4 5", f, 3) == 2 && f[0] == 4 && f[1] == 5 && f[2] == 3);   // (the rest untouched)
	CHECK(QWL_ParseFloats("6 x 7", f, 3) == 1 && f[0] == 6);                           // the first that isn't one ends it
	CHECK(QWL_ParseFloats("1e39", f, 3) == 0);                                         // past what a float holds
	CHECK(QWL_ParseFloats("nan", f, 3) == 0 && QWL_ParseFloats("inf", f, 3) == 0);
	CHECK(QWL_ParseFloats("", f, 3) == 0);
	CHECK(QWL_ParseFloats("1 2 3 4", f, 2) == 2);                                      // at most n
}

// path's contents into buf ("" none).
static void Read(const char *path, char *buf, size_t n)
{
	FILE *f = fopen(path, "rb");
	size_t got = f ? fread(buf, 1, n - 1, f) : 0;
	buf[got] = '\0';
	if (f) fclose(f);
}

static qbool Write(const char *path, const char *text)
{
	FILE *f = fopen(path, "wb");
	qbool ok;
	if (!f) return false;
	ok = fwrite(text, 1, strlen(text), f) == strlen(text) && QWL_Host_FlushFile(f);
	return fclose(f) == 0 && ok;
}

static void Replace(void)
{
	char dir[] = "/tmp/qwl_host_XXXXXX", tmp[64], to[64], buf[32];
	if (!mkdtemp(dir)) { CHECK(!"a folder to work in"); return; }
	snprintf(tmp, sizeof(tmp), "%s/f.tmp", dir);
	snprintf(to, sizeof(to), "%s/f", dir);
	CHECK(Write(tmp, "one") && QWL_Host_ReplaceFile(tmp, to));
	Read(to, buf, sizeof(buf));
	CHECK_STR(buf, "one");
	CHECK(access(tmp, F_OK) != 0);                                 // moved, not copied
	CHECK(Write(tmp, "two") && QWL_Host_ReplaceFile(tmp, to));     // over the one there
	Read(to, buf, sizeof(buf));
	CHECK_STR(buf, "two");
	CHECK(!QWL_Host_ReplaceFile(tmp, to));                         // from one that isn't: false, `to` as it was
	Read(to, buf, sizeof(buf));
	CHECK_STR(buf, "two");
	remove(to);
	rmdir(dir);
}

int main(void)
{
	Ints();
	Floats();
	Replace();
	return QWL_TEST_END();
}

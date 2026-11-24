/*
qwl_pack_parse.c against archives real zip writers made (gen_pack.py, run
by run.sh into the folder given): ours (tools/qwl_pack.py's) listed and read
right; another writer's folders and comment passed over; a compressed one
refused. Then ours cut at every length, and lied about field by field: each
must be refused, never read out of bounds. And the names QWLP_Name takes.

	test_pack <folder gen_pack.py wrote>
*/

#include "quakedef.h"
#include "qwl_pack_internal.h"
#include "qwl_test.h"

#define MAX_ARCHIVE 4096   // the fixtures' largest, with room

typedef struct {
	byte    data[MAX_ARCHIVE];
	int64_t len;
} archive_t;

static qbool ReadMem(void *ctx, int64_t offset, void *dst, size_t n)
{
	const archive_t *a = (const archive_t *)ctx;
	if (offset < 0 || offset > a->len || (int64_t)n > a->len - offset) return false;
	memcpy(dst, a->data + offset, n);
	return true;
}

static qbool Load(const char *dir, const char *name, archive_t *a)
{
	char path[512];
	FILE *f;
	snprintf(path, sizeof(path), "%s/%s", dir, name);
	if (!(f = fopen(path, "rb"))) return false;
	a->len = (int64_t)fread(a->data, 1, sizeof(a->data), f);
	fclose(f);
	return a->len > 0 && a->len < MAX_ARCHIVE;
}

// The archive listed: the count, or -1 (why in err).
static int List(archive_t *a, qwlp_entry_t *out, int max, char *err, size_t errn)
{
	qwlp_reader_t r;
	r.read = ReadMem;
	r.ctx = a;
	r.len = a->len;
	return QWLP_List(&r, out, max, err, errn);
}

static qbool Holds(const archive_t *a, const qwlp_entry_t *e, const void *want, size_t n)
{
	return e->len == (int64_t)n && e->offset + e->len <= a->len && (!n || !memcmp(a->data + e->offset, want, n));
}

static uint32_t Get32(const byte *p)
{
	return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static void Put16(byte *p, uint32_t v)
{
	p[0] = (byte)v;
	p[1] = (byte)(v >> 8);
}

static void Put32(byte *p, uint32_t v)
{
	Put16(p, v);
	Put16(p + 2, v >> 16);
}

// Where ours's end record and first directory entry are.
static byte *EndOf(archive_t *a)
{
	return a->data + a->len - 22;   // (ours has no comment)
}

static byte *FirstEntry(archive_t *a)
{
	return a->data + Get32(EndOf(a) + 16);
}

static void Ours(const char *dir)
{
	static archive_t a;
	qwlp_entry_t e[8];
	byte md3[256];
	char err[64];
	int i;

	CHECK(Load(dir, "ours.pk3", &a));
	CHECK(List(&a, e, 8, err, sizeof(err)) == 4);
	for (i = 0; i < 256; i++) md3[i] = (byte)i;
	CHECK_STR(e[0].name, "fonts/body.ttf");          // lower case: the key
	CHECK(Holds(&a, &e[0], "BODY", 4));
	CHECK_STR(e[1].name, "gfx/qwl/a.png");
	CHECK(Holds(&a, &e[1], "alpha", 5));
	CHECK_STR(e[2].name, "progs/m.md3");
	CHECK(Holds(&a, &e[2], md3, 256));
	CHECK_STR(e[3].name, "sound/qwl/empty.wav");
	CHECK(Holds(&a, &e[3], "", 0));
	// a table with room for two: the count still says four, two written
	memset(e, 0, sizeof(e));
	CHECK(List(&a, e, 2, err, sizeof(err)) == 4);
	CHECK_STR(e[1].name, "gfx/qwl/a.png");
	CHECK(e[2].name[0] == '\0');
}

static void OtherWriters(const char *dir)
{
	static archive_t a;
	qwlp_entry_t e[8];
	char err[64];

	CHECK(Load(dir, "folders.pk3", &a));
	CHECK(List(&a, e, 8, err, sizeof(err)) == 1);    // the folders passed over
	CHECK_STR(e[0].name, "gfx/qwl/b.png");
	CHECK(Holds(&a, &e[0], "bravo", 5));
	CHECK(Load(dir, "deflated.pk3", &a));
	CHECK(List(&a, e, 8, err, sizeof(err)) == -1);
	CHECK_STR(err, "a file not stored as is");
}

// Ours cut at every length: refused each time, nothing read past the cut.
static void Truncated(const char *dir)
{
	static archive_t a;
	qwlp_entry_t e[8];
	char err[64];
	int64_t full, n;

	CHECK(Load(dir, "ours.pk3", &a));
	full = a.len;
	for (n = 0; n < full; n++) {
		a.len = n;
		CHECK(List(&a, e, 8, err, sizeof(err)) == -1);
	}
}

// Ours with one field lied about: refused, saying why.
typedef struct {
	const char *why;
	int         at;      // 0: the end record; 1: the first directory entry; 2: its local header
	int         field;   // the byte offset in it
	int         field2;  // ...and another given the same value (-1: none)
	int         size;    // 2 or 4
	uint32_t    value;
} lie_t;

static const lie_t lies[] = {
	{ "spans disks",                    0, 4,  -1, 2, 1 },
	{ "zip64",                          0, 8,  10, 2, 0xFFFF },
	{ "zip64",                          0, 16, -1, 4, 0xFFFFFFFF },
	{ "its directory lies",             0, 16, -1, 4, 1 },             // the directory starting inside the files
	{ "its directory lies",             0, 12, -1, 4, 4000 },          // ...running past the end record
	{ "its directory lies",             0, 8,  10, 2, 400 },           // more entries than its length holds
	{ "a file not stored as is",        1, 10, -1, 2, 8 },             // deflated
	{ "a file not stored as is",        1, 8,  -1, 2, 1 },             // encrypted
	{ "a file not stored as is",        1, 8,  -1, 2, 8 },             // a data descriptor
	{ "a file not stored as is",        1, 20, -1, 4, 3 },             // compressed size isn't its size
	{ "a directory entry out of place", 1, 0,  -1, 4, 0 },             // its signature gone
	{ "a directory entry runs out",     1, 28, -1, 2, 0xFFF0 },        // a name past the directory
	{ "a local header out of place",    1, 42, -1, 4, 3000 },          // a header past the directory
	{ "a local header out of place",    2, 0,  -1, 4, 0 },             // its signature gone
	{ "a file's bytes out of place",    2, 26, -1, 2, 0xFFF0 },        // its name runs into the directory
	{ "a file's bytes out of place",    2, 28, -1, 2, 0xFFF0 },        // ...its extra field
	{ "a file's bytes out of place",    1, 20, 24, 4, 100000 },        // ...its bytes
};

static void Lies(const char *dir)
{
	static archive_t clean, a;
	qwlp_entry_t e[8];
	char err[64];
	size_t i;

	CHECK(Load(dir, "ours.pk3", &clean));
	for (i = 0; i < sizeof(lies) / sizeof(lies[0]); i++) {
		const lie_t *l = &lies[i];
		byte *p;
		a = clean;
		p = l->at == 0 ? EndOf(&a) : FirstEntry(&a);
		if (l->at == 2) p = a.data + Get32(p + 42);
		if (l->size == 2) Put16(p + l->field, l->value);
		else Put32(p + l->field, l->value);
		if (l->field2 >= 0 && l->size == 2) Put16(p + l->field2, l->value);
		else if (l->field2 >= 0) Put32(p + l->field2, l->value);
		CHECK(List(&a, e, 8, err, sizeof(err)) == -1);
		CHECK_STR(err, l->why);
	}
}

static qbool Takes(const char *name, const char *want)
{
	char key[MAX_QPATH];
	qbool ok = QWLP_Name(name, strlen(name), key, sizeof(key));
	return want ? ok && !strcmp(key, want) : !ok && !key[0];
}

static void Names(void)
{
	char long_name[MAX_QPATH + 1];
	CHECK(Takes("gfx/qwl/A-b_C.9.png", "gfx/qwl/a-b_c.9.png"));
	CHECK(Takes("a/./b", "a/./b"));
	CHECK(Takes("", NULL));
	CHECK(Takes("/etc/passwd", NULL));
	CHECK(Takes("a//b", NULL));
	CHECK(Takes("../a", NULL));
	CHECK(Takes("a/../b", NULL));
	CHECK(Takes("a/..", NULL));
	CHECK(Takes("a/", NULL));
	CHECK(Takes("a\\b", NULL));
	CHECK(Takes("a b", NULL));
	CHECK(Takes("c:x", NULL));
	CHECK(Takes("a\x80", NULL));
	memset(long_name, 'a', MAX_QPATH - 1);
	long_name[MAX_QPATH - 1] = '\0';
	CHECK(Takes(long_name, long_name));                 // 63: fits with its NUL
	long_name[MAX_QPATH - 1] = 'a';
	long_name[MAX_QPATH] = '\0';
	CHECK(Takes(long_name, NULL));                      // 64: doesn't
}

int main(int argc, char **argv)
{
	if (argc != 2) {
		fprintf(stderr, "usage: test_pack <folder gen_pack.py wrote>\n");
		return 2;
	}
	Ours(argv[1]);
	OtherWriters(argv[1]);
	Truncated(argv[1]);
	Lies(argv[1]);
	Names();
	return QWL_TEST_END();
}

/*
QWLeague's pk3s: their reader's insides, shared by qwl_pack.c and its parser
qwl_pack_parse.c (pure: the tests build it on its own, tools/tests/test_pack.c
and fuzz_pack.c).
*/

#ifndef QWL_PACK_INTERNAL_H
#define QWL_PACK_INTERNAL_H

#include <stdint.h>

// Where an archive's bytes come from: a FILE (qwl_pack.c), memory (the tests).
typedef struct {
	qbool  (*read)(void *ctx, int64_t offset, void *dst, size_t n);   // exactly n bytes at offset, else false
	void   *ctx;
	int64_t len;                                                      // the archive's length
} qwlp_reader_t;

typedef struct {
	char    name[MAX_QPATH];   // a game path, lower case (QWLP_Name)
	int64_t offset, len;       // its bytes: where in the archive, how many
} qwlp_entry_t;

// The files in an archive, read through r (its read on the caller's thread):
// up to max of them into out, folders left out. Returns how many it has, even
// past max (then only max were written: the caller's table is full), or -1
// with why in err when the archive isn't one of ours (only what
// tools/qwl_pack.py writes is taken: stored, unencrypted, no zip64, no data
// descriptors, a name QWLP_Name takes) or lies (an offset or length outside
// the file).
int QWLP_List(const qwlp_reader_t *r, qwlp_entry_t *out, int max, char *err, size_t errn);

// The game path `name` (len bytes, no NUL needed) as a lookup key: lower case
// into (dst, n). False, dst "", when it's empty, doesn't fit, starts with
// '/', has an empty or ".." part, or has a byte outside [A-Za-z0-9._-/].
qbool QWLP_Name(const char *name, size_t len, char *dst, size_t n);

#endif // QWL_PACK_INTERNAL_H

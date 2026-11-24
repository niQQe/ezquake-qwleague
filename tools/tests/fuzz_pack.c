/*
Fuzz target: a pk3. The bytes as a whole archive, listed by QWLP_List; every
file it takes must lie inside them (else the parser let a lie through: the
run aborts), and a name each, as QWLP_Name would take it.
*/

#include "quakedef.h"
#include "qwl_pack_internal.h"
#include "qwl_test.h"

#define FUZZ_FILES 64

typedef struct {
	const uint8_t *data;
	int64_t        len;
} mem_t;

static qbool ReadMem(void *ctx, int64_t offset, void *dst, size_t n)
{
	const mem_t *m = (const mem_t *)ctx;
	if (offset < 0 || offset > m->len || (int64_t)n > m->len - offset) return false;
	if (n) memcpy(dst, m->data + offset, n);
	return true;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	static qwlp_entry_t out[FUZZ_FILES];
	char err[64], key[MAX_QPATH];
	qwlp_reader_t r;
	mem_t m;
	int n, i;

	m.data = data;
	m.len = (int64_t)size;
	r.read = ReadMem;
	r.ctx = &m;
	r.len = m.len;
	n = QWLP_List(&r, out, FUZZ_FILES, err, sizeof(err));
	for (i = 0; i < n && i < FUZZ_FILES; i++) {
		const qwlp_entry_t *e = &out[i];
		if (e->offset < 0 || e->len < 0 || e->offset + e->len > m.len) abort();   // a file outside the archive
		if (!QWLP_Name(e->name, strlen(e->name), key, sizeof(key)) || strcmp(key, e->name)) abort();
	}
	return 0;
}

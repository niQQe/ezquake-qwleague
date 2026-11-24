/*
QWLeague's pk3s, listed: a zip's end record, its central directory, and each
file's local header for where its bytes start — see qwl_pack_internal.h.
Pure (nothing of the engine's): the tests build it against the stub engine.

An archive is ours only as tools/qwl_pack.py writes it: every file stored
(read straight from its offset by any thread, no inflating), unencrypted,
one disk, no zip64, no data descriptors. Anything else refuses the whole
archive rather than part of it: one of ours is never like that, so it's
broken or not ours. Every offset and length is checked against the file in
64-bit before it's read.
*/

#include "quakedef.h"
#include "qwl_pack_internal.h"

#define SIG_END         0x06054b50u
#define SIG_DIR         0x02014b50u
#define SIG_LOCAL       0x04034b50u
#define END_LEN         22                    // the end record, without its comment
#define COMMENT_MAX     0xFFFF                // a zip comment's longest: the end record is within this of the end
#define DIR_LEN         46                    // a directory entry, without its name, extra field and comment
#define LOCAL_LEN       30                    // a local header, without its name and extra field
#define DIR_MAX         ((int64_t)16 << 20)   // the largest central directory taken (ours: ~100 KB)
#define FLAG_ENCRYPTED  0x0001u
#define FLAG_DESCRIPTOR 0x0008u               // sizes after the data, not in the local header
#define METHOD_STORED   0
#define ZIP64_COUNT     0xFFFFu               // a 16-bit count at its top: the real one's in a zip64 record
#define ZIP64_SIZE      0xFFFFFFFFu           // ...a 32-bit size or offset

typedef struct {
	int64_t dir_offset, dir_len;   // the central directory: inside the file, before the end record
	int     count;                 // its entries (folders among them)
} end_t;

static uint32_t U16(const byte *p)
{
	return (uint32_t)p[0] | (uint32_t)p[1] << 8;
}

static uint32_t U32(const byte *p)
{
	return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

// Why the archive was refused, into (err, errn): -1, for the caller to return.
static int Refuse(char *err, size_t errn, const char *why)
{
	strlcpy(err, why, errn);
	return -1;
}

qbool QWLP_Name(const char *name, size_t len, char *dst, size_t n)
{
	size_t i;
	dst[0] = '\0';
	if (!len || len >= n || name[0] == '/') return false;
	for (i = 0; i < len; i++) {
		unsigned char c = (unsigned char)name[i];
		qbool part_start = i == 0 || name[i - 1] == '/';
		if (c >= 'A' && c <= 'Z') c = (unsigned char)(c - 'A' + 'a');
		if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-' || c == '/')) break;
		if (part_start && (c == '/' || (c == '.' && i + 1 < len && name[i + 1] == '.'))) break;   // "//", a ".." part
		dst[i] = (char)c;
	}
	if (i < len || name[len - 1] == '/') {
		dst[0] = '\0';
		return false;
	}
	dst[len] = '\0';
	return true;
}

// The end record in the file's last tail_len bytes, found from the back (its
// comment's length must reach the file's end exactly, so a signature inside a
// comment can't pass for it), into end: NULL, else why not.
static const char *EndRecord(const byte *tail, int64_t tail_len, int64_t file_len, end_t *end)
{
	int64_t i, end_at;
	uint32_t count, dir_len, dir_offset;
	const byte *p;

	for (i = tail_len - END_LEN; i >= 0; i--) {
		if (U32(tail + i) == SIG_END && i + END_LEN + U16(tail + i + 20) == tail_len) break;
	}
	if (i < 0) return "no end record";
	p = tail + i;
	end_at = file_len - tail_len + i;
	count = U16(p + 10);
	dir_len = U32(p + 12);
	dir_offset = U32(p + 16);
	if (count == ZIP64_COUNT || dir_len == ZIP64_SIZE || dir_offset == ZIP64_SIZE) return "zip64";
	if (U16(p + 4) || U16(p + 6) || U16(p + 8) != count) return "spans disks";
	// the directory ends where the end record starts (nothing between: no zip64 locator)
	if ((int64_t)dir_offset + dir_len != end_at || dir_len > DIR_MAX || (int64_t)count * DIR_LEN > dir_len) return "its directory lies";
	end->dir_offset = dir_offset;
	end->dir_len = dir_len;
	end->count = (int)count;
	return NULL;
}

// The end record, read: false, why in err, when there's none or it lies.
static qbool FindEnd(const qwlp_reader_t *r, end_t *end, char *err, size_t errn)
{
	int64_t tail_len = r->len < END_LEN + COMMENT_MAX ? r->len : END_LEN + COMMENT_MAX;
	const char *why;
	byte *tail = NULL;

	if (r->len < END_LEN) why = "too short for a zip";
	else if (!(tail = (byte *)malloc((size_t)tail_len))) why = "no memory";
	else if (!r->read(r->ctx, r->len - tail_len, tail, (size_t)tail_len)) why = "unreadable";
	else why = EndRecord(tail, tail_len, r->len, end);
	free(tail);
	if (why) strlcpy(err, why, errn);
	return why == NULL;
}

// Walking the central directory: what each entry is checked against, and
// where the walk is.
typedef struct {
	const qwlp_reader_t *r;
	end_t                end;
	const byte          *dir;     // the directory's bytes (end.dir_len)
	int64_t              at;      // the next entry's offset in it
	char                *err;     // why the archive was refused
	size_t               errn;
} walk_t;

// The directory entry at w->at (the walk moved past it): 1 a file (into e),
// 0 a folder, -1 refused (why in w->err).
static int Entry(walk_t *w, qwlp_entry_t *e)
{
	const byte *p = w->dir + w->at;
	byte local[LOCAL_LEN];
	uint32_t flags, size, name_len, header;
	int64_t data;

	if (w->at + DIR_LEN > w->end.dir_len || U32(p) != SIG_DIR) return Refuse(w->err, w->errn, "a directory entry out of place");
	flags = U16(p + 8);
	size = U32(p + 24);
	name_len = U16(p + 28);
	header = U32(p + 42);
	if (w->at + DIR_LEN + name_len + U16(p + 30) + U16(p + 32) > w->end.dir_len) {
		return Refuse(w->err, w->errn, "a directory entry runs out");
	}
	w->at += DIR_LEN + name_len + U16(p + 30) + U16(p + 32);
	if (name_len && p[DIR_LEN + name_len - 1] == '/') return 0;
	if (flags & (FLAG_ENCRYPTED | FLAG_DESCRIPTOR) || U16(p + 10) != METHOD_STORED || U32(p + 20) != size || U16(p + 34)) {
		return Refuse(w->err, w->errn, "a file not stored as is");
	}
	if (size == ZIP64_SIZE || header == ZIP64_SIZE) return Refuse(w->err, w->errn, "zip64");
	if (!QWLP_Name((const char *)p + DIR_LEN, name_len, e->name, sizeof(e->name))) return Refuse(w->err, w->errn, "a name not allowed");
	if ((int64_t)header + LOCAL_LEN > w->end.dir_offset || !w->r->read(w->r->ctx, header, local, LOCAL_LEN) || U32(local) != SIG_LOCAL) {
		return Refuse(w->err, w->errn, "a local header out of place");
	}
	data = (int64_t)header + LOCAL_LEN + U16(local + 26) + U16(local + 28);
	if (data + size > w->end.dir_offset) return Refuse(w->err, w->errn, "a file's bytes out of place");
	e->offset = data;
	e->len = size;
	return 1;
}

int QWLP_List(const qwlp_reader_t *r, qwlp_entry_t *out, int max, char *err, size_t errn)
{
	qwlp_entry_t e;
	int i, got = 0, n = 0;
	walk_t w;
	byte *dir;

	err[0] = '\0';
	memset(&w, 0, sizeof(w));
	w.r = r;
	w.err = err;
	w.errn = errn;
	if (!FindEnd(r, &w.end, err, errn)) return -1;
	if (!(dir = (byte *)malloc(w.end.dir_len ? (size_t)w.end.dir_len : 1))) return Refuse(err, errn, "no memory");
	if (w.end.dir_len && !r->read(r->ctx, w.end.dir_offset, dir, (size_t)w.end.dir_len)) {
		free(dir);
		return Refuse(err, errn, "unreadable");
	}
	w.dir = dir;
	for (i = 0; i < w.end.count; i++) {
		if ((got = Entry(&w, &e)) < 0) break;
		if (got && n < max) out[n] = e;
		n += got;
	}
	free(dir);
	if (got < 0) return -1;
	if (w.at != w.end.dir_len) return Refuse(err, errn, "its directory's length lies");
	return n;
}

/*
QWLeague's own art, readable from any thread — see qwl_pack.h. Its parser
is qwl_pack_parse.c.

Everything the client ships of its own (pictures, fonts, models, streams,
sounds) lives in a qwleague/ folder apart from the player's qw/: the
install's (beside the exe: qwl_install.c), else the game folder's (a build
run from its own folder with -basedir naming a dev folder). A few pk3s in a
release (tools/qwl_pack.py), loose files in a dev folder. The engine
searches that folder above the player's own (fs.c), which covers what it
loads itself (sounds, charsets). Our loaders read on workers, where the
engine's zip reader can't go (vfs_zip.c: one open entry an archive, the main
thread's allocator, seeks by inflating to a temp file), so the archives'
directories are read here, once, at start, into a fixed index that never
changes after: any thread then finds a file in it and reads it with a FILE of
its own, straight from its offset (stored, never compressed). Where a
folder holds both, its archives win over its loose files, as they do in the
engine's search; a dev folder holds only loose files, so its art stays live.
A trophy fetched from the site (qwl_trophy.c) isn't the client's own art: it's
kept in FETCHED_DIR in the game folder, which can always be written to (an
AppImage's art folder can't), and only those names are looked for there.
What the mount found waits for the console (QWL_Pack_Report): it runs before
there is one.
*/

#include "quakedef.h"
#include "qwl_pack.h"
#include "qwl_host.h"
#include "qwl_pack_internal.h"
#include "qwl_install.h"
#include "qwl_update.h"

#include <sys/stat.h>

#define PACK_DIR      "qwleague"
#define FETCHED_DIR   "qwl-cache"   // what's fetched from the site, safe to delete
#define PACK_MATCH    "\\.pk3$"
#define PACK_ARCHIVES 16
#define PACK_FILES    4096   // files in all the archives together (a release has about 1000)
#define PACK_NOTES    (PACK_ARCHIVES + 1)   // what the mount has to say: an archive each at most, and the folder
#define PACK_NOTE_LEN 160

typedef struct {
	qwlp_entry_t e;
	int          archive;   // its index in pk.archives
} pack_file_t;

// Written by QWL_Pack_Mount alone, on the main thread before any worker
// starts; read-only after, so any thread reads it without a lock.
static struct {
	char        root[MAX_OSPATH];                       // <install or game folder>/qwleague (ArtRoot)
	char        fetched[MAX_OSPATH];                    // <game folder>/FETCHED_DIR ("": its path won't fit)
	char        archives[PACK_ARCHIVES][MAX_OSPATH];    // their paths, in name order: a later one wins
	int         num_archives;
	pack_file_t files[PACK_FILES];                      // sorted by name, each name once
	int         num_files;
	char        notes[PACK_NOTES][PACK_NOTE_LEN];       // problems found, for QWL_Pack_Report
	int         num_notes;
} pk;
static qwlp_entry_t listed[PACK_FILES];   // one archive's files as QWLP_List gives them (QWL_Pack_Mount's)

// ---------------------------------------------------------------------------
// files

// 64-bit seek and length: Win64's fseek / ftell take a 32-bit long.
static qbool SeekTo(FILE *f, int64_t at)
{
#ifdef _WIN32
	return _fseeki64(f, at, SEEK_SET) == 0;
#else
	return fseeko(f, (off_t)at, SEEK_SET) == 0;
#endif
}

static int64_t FileLength(FILE *f)
{
#ifdef _WIN32
	return _fseeki64(f, 0, SEEK_END) == 0 ? _ftelli64(f) : -1;
#else
	return fseeko(f, 0, SEEK_END) == 0 ? (int64_t)ftello(f) : -1;
#endif
}

// QWLP_List's reader over a FILE (ctx).
static qbool ReadAt(void *ctx, int64_t offset, void *dst, size_t n)
{
	FILE *f = (FILE *)ctx;
	return SeekTo(f, offset) && fread(dst, 1, n, f) == n;
}

// ---------------------------------------------------------------------------
// the index

// A problem the mount found, kept for QWL_Pack_Report (the console isn't up yet).
static void Note(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void Note(const char *fmt, ...)
{
	va_list args;
	if (pk.num_notes == PACK_NOTES) {
		QWL_TableFull("art pack notes (PACK_NOTES)", PACK_NOTES);
		return;
	}
	va_start(args, fmt);
	vsnprintf(pk.notes[pk.num_notes++], PACK_NOTE_LEN, fmt, args);   // (cut short: a note, nothing reads it back)
	va_end(args);
}

// An archive's files into the index (sorted after): left out, with a note,
// when it's refused or there's no room.
static void MountArchive(const char *file)
{
	char path[MAX_OSPATH], err[64];
	qwlp_reader_t r;
	FILE *f;
	int n, i;

	if (pk.num_archives == PACK_ARCHIVES) {
		QWL_TableFull("art archives (PACK_ARCHIVES)", PACK_ARCHIVES);
		return;
	}
	if (snprintf(path, sizeof(path), "%s/%s", pk.root, file) >= (int)sizeof(path) || !(f = fopen(path, "rb"))) {
		Note("%s won't open", file);
		return;
	}
	r.read = ReadAt;
	r.ctx = f;
	r.len = FileLength(f);
	n = r.len < 0 ? -1 : QWLP_List(&r, listed, PACK_FILES, err, sizeof(err));
	fclose(f);   // (only read: nothing to lose)
	if (n < 0) {
		Note("%s refused: %s", file, r.len < 0 ? "unreadable" : err);
		return;
	}
	if (n > PACK_FILES - pk.num_files) {
		QWL_TableFull("art files (PACK_FILES)", PACK_FILES);
		return;
	}
	strlcpy(pk.archives[pk.num_archives], path, sizeof(pk.archives[0]));
	for (i = 0; i < n; i++) {
		pk.files[pk.num_files].e = listed[i];
		pk.files[pk.num_files++].archive = pk.num_archives;
	}
	pk.num_archives++;
}

static int ByName(const void *a, const void *b)
{
	const pack_file_t *x = (const pack_file_t *)a, *y = (const pack_file_t *)b;
	int c = strcmp(x->e.name, y->e.name);
	if (c) return c;
	if (x->archive != y->archive) return x->archive < y->archive ? -1 : 1;
	return x->e.offset < y->e.offset ? -1 : x->e.offset > y->e.offset;
}

// Sorted by name, each name once: the last of them (a later archive's) wins.
static void SortIndex(void)
{
	int i, n = 0;
	if (!pk.num_files) return;
	qsort(pk.files, (size_t)pk.num_files, sizeof(pk.files[0]), ByName);
	for (i = 0; i < pk.num_files; i++) {
		if (n && !strcmp(pk.files[n - 1].e.name, pk.files[i].e.name)) n--;
		pk.files[n++] = pk.files[i];
	}
	pk.num_files = n;
}

static qbool IsDir(const char *path)
{
	struct stat st;
	return stat(path, &st) == 0 && (st.st_mode & S_IFMT) == S_IFDIR;
}

// The art folder into pk.root: the game folder's when it's an install that
// updates itself (its index: the art an update fetched, newer than what an
// AppImage carries), else the install's when it has one, else the game
// folder's. False, with a note, when no path fits.
static qbool ArtRoot(void)
{
	char install[MAX_OSPATH], index[MAX_OSPATH];
	struct stat st;
	if (snprintf(index, sizeof(index), "%s/" QWL_UPDATE_INDEX, com_basedir) < (int)sizeof(index) && stat(index, &st) == 0
	    && snprintf(pk.root, sizeof(pk.root), "%s/" PACK_DIR, com_basedir) < (int)sizeof(pk.root) && IsDir(pk.root)) {
		return true;
	}
	if (QWL_Install_Dir(install, sizeof(install)) && snprintf(pk.root, sizeof(pk.root), "%s/" PACK_DIR, install) < (int)sizeof(pk.root)
	    && IsDir(pk.root)) {
		return true;
	}
	if (snprintf(pk.root, sizeof(pk.root), "%s/" PACK_DIR, com_basedir) < (int)sizeof(pk.root)) return true;
	pk.root[0] = '\0';
	Note("the game folder's path is too long for %s", PACK_DIR);
	return false;
}

const char *QWL_Pack_Mount(void)
{
	dir_t d;
	int i;

	memset(&pk, 0, sizeof(pk));   // (the filesystem's second try mounts again)
	if (snprintf(pk.fetched, sizeof(pk.fetched), "%s/" FETCHED_DIR, com_basedir) >= (int)sizeof(pk.fetched)) pk.fetched[0] = '\0';
	if (!ArtRoot()) return NULL;
	d = Sys_listdir(pk.root, PACK_MATCH, SORT_BY_NAME);
	for (i = 0; i < d.numfiles; i++) {
		if (!d.files[i].isdir) MountArchive(d.files[i].name);
	}
	SortIndex();
	return pk.root;
}

void QWL_Pack_Report(void)
{
	int i;
	for (i = 0; i < pk.num_notes; i++) Com_Printf("&cf00qwl&r: pack: %s\n", pk.notes[i]);
	if (pk.num_archives) Com_Printf("qwl pack: %d files in %d archives\n", pk.num_files, pk.num_archives);
}

// ---------------------------------------------------------------------------
// lookups (any thread: the index is read-only by now)

// name's index key (QWLP_Name) into key: false when it's refused.
static qbool Key(const char *name, char key[MAX_QPATH])
{
	return QWLP_Name(name, strlen(name), key, MAX_QPATH);
}

static qbool Fetched(const char *name)
{
	return !strncmp(name, QWL_PACK_TROPHY_MODELS, sizeof(QWL_PACK_TROPHY_MODELS) - 1)
	    || !strncmp(name, QWL_PACK_TROPHY_PICS, sizeof(QWL_PACK_TROPHY_PICS) - 1);
}

qbool QWL_Pack_FetchedPath(const char *name, char *dst, size_t n)
{
	char key[MAX_QPATH];
	return pk.fetched[0] && Fetched(name) && Key(name, key) && snprintf(dst, n, "%s/%s", pk.fetched, name) < (int)n;
}

// The loose file's path for name (a key already taken) into (dst, n): false
// when it won't fit, or there's no folder.
static qbool LoosePath(const char *name, char *dst, size_t n)
{
	if (Fetched(name)) return QWL_Pack_FetchedPath(name, dst, n);
	return pk.root[0] && snprintf(dst, n, "%s/%s", pk.root, name) < (int)n;
}

// The index's entry for key, else NULL.
static const pack_file_t *Find(const char *key)
{
	int lo = 0, hi = pk.num_files - 1;
	while (lo <= hi) {
		int mid = lo + (hi - lo) / 2, c = strcmp(key, pk.files[mid].e.name);
		if (!c) return &pk.files[mid];
		if (c < 0) hi = mid - 1;
		else lo = mid + 1;
	}
	return NULL;
}

qbool QWL_Pack_Has(const char *name)
{
	char key[MAX_QPATH], path[MAX_OSPATH];
	struct stat st;
	if (!Key(name, key)) return false;
	if (Find(key)) return true;
	return LoosePath(name, path, sizeof(path)) && stat(path, &st) == 0 && (st.st_mode & S_IFMT) == S_IFREG;
}

// `name` opened at its first byte, base: where that is in the FILE, *len its
// length. Returns owned: fclose it. NULL when it isn't ours, the name's
// refused, or it won't open.
static FILE *Open(const char *name, int64_t *base, int64_t *len)
{
	char key[MAX_QPATH], path[MAX_OSPATH];
	const pack_file_t *p;
	FILE *f;

	if (!Key(name, key)) return NULL;
	if ((p = Find(key)) != NULL) {
		if (!(f = fopen(pk.archives[p->archive], "rb"))) return NULL;
		*base = p->e.offset;
		*len = p->e.len;
	}
	else {
		if (!LoosePath(name, path, sizeof(path)) || !(f = fopen(path, "rb"))) return NULL;
		*base = 0;
		*len = FileLength(f);
	}
	if (*len >= 0 && SeekTo(f, *base)) return f;
	fclose(f);
	return NULL;
}

byte *QWL_Pack_Read(const char *name, size_t *len)
{
	int64_t base, n;
	byte *data = NULL;
	FILE *f = Open(name, &base, &n);

	if (!f) return NULL;
	if (n <= QWL_PACK_READ_MAX && (data = (byte *)malloc(n ? (size_t)n : 1)) != NULL && fread(data, 1, (size_t)n, f) != (size_t)n) {
		free(data);
		data = NULL;
	}
	fclose(f);
	if (data) *len = (size_t)n;
	return data;
}

time_t QWL_Pack_Time(const char *name)
{
	char key[MAX_QPATH], path[MAX_OSPATH];
	struct stat st;
	if (!Key(name, key) || Find(key) || !LoosePath(name, path, sizeof(path)) || stat(path, &st) != 0) return 0;
	return st.st_mtime;
}

// ---------------------------------------------------------------------------
// as an engine file (vfsfile_t), for its decoders

typedef struct {
	vfsfile_t funcs;       // first: the engine's VFS_* calls take it as a vfsfile_t
	FILE     *f;
	int64_t   base, len;   // the file's bytes in f
	int64_t   pos;         // ...read up to here
} pack_vfs_t;

static int Vfs_Read(vfsfile_t *file, void *buffer, int bytestoread, vfserrno_t *err)
{
	pack_vfs_t *v = (pack_vfs_t *)file;
	int64_t left = v->len - v->pos;
	size_t want = bytestoread <= 0 ? 0 : (size_t)(bytestoread < left ? bytestoread : left), got;
	got = want ? fread(buffer, 1, want, v->f) : 0;
	v->pos += (int64_t)got;
	if (err) *err = got || bytestoread <= 0 ? VFSERR_NONE : VFSERR_EOF;
	return (int)got;
}

// As fseek: 0, else -1 (nothing moved). The engine's offset is unsigned
// long; SEEK_CUR / SEEK_END read it as signed, as its OS files do.
static int Vfs_Seek(vfsfile_t *file, unsigned long pos, int whence)
{
	pack_vfs_t *v = (pack_vfs_t *)file;
	int64_t at;
	switch (whence) {
	case SEEK_SET: at = (int64_t)pos; break;
	case SEEK_CUR: at = v->pos + (long)pos; break;
	case SEEK_END: at = v->len + (long)pos; break;
	default: return -1;
	}
	if (at < 0 || at > v->len || !SeekTo(v->f, v->base + at)) return -1;
	v->pos = at;
	return 0;
}

static unsigned long Vfs_Tell(vfsfile_t *file)
{
	return (unsigned long)((pack_vfs_t *)file)->pos;
}

static unsigned long Vfs_Length(vfsfile_t *file)
{
	return (unsigned long)((pack_vfs_t *)file)->len;   // (under 4 GB: no zip64)
}

static void Vfs_Close(vfsfile_t *file)
{
	pack_vfs_t *v = (pack_vfs_t *)file;
	fclose(v->f);   // (only read: nothing to lose)
	free(v);
}

vfsfile_t *QWL_Pack_OpenVFS(const char *name)
{
	int64_t base, len;
	pack_vfs_t *v;
	FILE *f = Open(name, &base, &len);

	if (!f) return NULL;
	if (!(v = (pack_vfs_t *)calloc(1, sizeof(*v)))) {   // (any thread: never Q_calloc)
		fclose(f);
		return NULL;
	}
	v->funcs.ReadBytes = Vfs_Read;
	v->funcs.Seek = Vfs_Seek;
	v->funcs.Tell = Vfs_Tell;
	v->funcs.GetLen = Vfs_Length;
	v->funcs.Close = Vfs_Close;
	v->f = f;
	v->base = base;
	v->len = len;
	return &v->funcs;
}

/*
QWLeague's own art (pictures, fonts, models, streams, sounds), readable from
any thread: a qwleague/ folder (the install's, else the game folder's), its
pk3s and loose files; and the trophies fetched from the site, in a folder of
their own — see qwl_pack.c.
*/

#ifndef QWL_PACK_H
#define QWL_PACK_H

#include <stdint.h>
#include <time.h>

struct vfsfile_s;

// Reads the folder's archives into the index, from scratch, and returns the
// folder (borrowed: static, for the session; NULL when its path won't fit)
// for fs.c to search above the player's own, so what the engine loads itself
// (sounds, charsets) finds it too. Main thread, from fs.c, at start, before
// any worker reads: the index never changes after. An archive that isn't
// ours, or lies, is left out with a note for QWL_Pack_Report.
const char *QWL_Pack_Mount(void);

// What the mount found, into the console: the archives it left out and why,
// and how many files it has. Main thread, once the console is up (QWL_Host_Init).
void QWL_Pack_Report(void);

// Whether `name` (a game path, gfx/qwl/x.png) is ours: in an archive, else a
// loose file in the folder (the engine's order). False for a name QWLP_Name
// refuses. Any thread.
qbool QWL_Pack_Has(const char *name);

// Where the trophies fetched from the site are looked for: a name under either
// folder is never in the art folder, only in the game folder's cache.
#define QWL_PACK_TROPHY_MODELS "progs/trophies/"
#define QWL_PACK_TROPHY_PICS   "gfx/qwl/trophies/"
// `name` (under one of those) as its file's path into (dst, n), for the one
// who puts it there (qwl_trophy.c): false when it's another name, one
// QWLP_Name refuses, or it won't fit. Any thread.
qbool QWL_Pack_FetchedPath(const char *name, char *dst, size_t n);

// `name` whole, *len its length. Returns owned: free() it. NULL when it isn't
// ours, the name's refused, it's past QWL_PACK_READ_MAX, unread, or no memory.
// Any thread.
#define QWL_PACK_READ_MAX ((int64_t)256 << 20)
byte *QWL_Pack_Read(const char *name, size_t *len);

// `name` as a read-only engine file (for its decoders: Image_LoadPNG). Returns
// owned: VFS_CLOSE it. NULL when it isn't ours, the name's refused, it won't
// open, or no memory. Any thread: no engine allocator.
struct vfsfile_s *QWL_Pack_OpenVFS(const char *name);

// When `name`'s loose file last changed (a dev folder's art rebaked while the
// client runs), else 0: in an archive (fixed for the session) or none. Any thread.
time_t QWL_Pack_Time(const char *name);

#endif // QWL_PACK_H

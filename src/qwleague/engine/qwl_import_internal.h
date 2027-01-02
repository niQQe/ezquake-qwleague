/*
The import of a player's old ezQuake: what its files share. qwl_import.c is
the import (its state and jobs, what's brought and how); qwl_import_os.c the
operating system's part (folders walked, files shared, where installs are
found); qwl_import_parse.c the parsers of what other programs wrote, pure, so
the tests build it on its own (tools/tests/test_import.c and fuzz_import.c).
*/

#ifndef QWL_IMPORT_INTERNAL_H
#define QWL_IMPORT_INTERNAL_H

#include "qwl_import.h"

// p (len bytes) into (dst, n) when it's an absolute path ("/...", "X:\...",
// "X:/...") with no control byte, and fits; else false, dst "". A network
// share's ("//host/...") is refused: looking in it can hang for a timeout.
qbool QWLI_AbsolutePath(const char *p, size_t len, char *dst, size_t n);

// The program a command line runs, its first word with its quotes taken off:
// a qw:// handler's ("C:\nQuake\ezquake.exe" +qwurl "%1"), a .desktop's
// Exec=. Into (dst, n): false, dst "", when there's none, it isn't an
// absolute path ("/...", "X:\..." or "X:/..."), has a control byte, or
// won't fit.
qbool QWLI_CommandProgram(const char *cmd, size_t len, char *dst, size_t n);

// Steam's libraryfolders.vdf (len bytes): each library's "path" (its double
// backslashes single), absolute as QWLI_CommandProgram takes them, into out (max of
// them). Returns how many it found (past max: only max written).
int QWLI_SteamLibraries(const char *text, size_t len, char (*out)[MAX_OSPATH], int max);

// A .desktop file (len bytes): its [Desktop Entry]'s Exec=, its program as
// QWLI_CommandProgram reads it, into (dst, n). False, dst "", when there's none.
qbool QWLI_DesktopProgram(const char *text, size_t len, char *dst, size_t n);

// A mimeapps.list (len bytes): the .desktop file its [Default Applications]
// name first for qw:// (x-scheme-handler/qw), a file name only
// ([A-Za-z0-9._-], ending .desktop), into (dst, n). False, dst "", when none.
qbool QWLI_QwHandler(const char *text, size_t len, char *dst, size_t n);

// The configs a script (an autoexec.cfg, len bytes) runs by its own plain
// `exec <file>` commands (one in an alias, a bind or an if isn't), in their
// order, into out (max of them): each a .cfg (added when it has no ending)
// under the game's folders, [A-Za-z0-9 ._/-] only, never one that would come
// round again or start over (config, autoexec, default). Returns how many it
// found (past max: only max written).
int QWLI_ScriptExecs(const char *text, size_t len, char (*out)[MAX_QPATH], int max);

// Whether a script (len bytes) has a config loaded by a plain command of its
// own: a cfg_load, or an exec of config, autoexec or default. Run at the end of
// config.cfg, it'd go round for ever.
qbool QWLI_ScriptStartsOver(const char *text, size_t len);

// As QWLI_ScriptExecs, of what a config (len bytes) has the game run once
// started: its last cl_onload's commands. This client opens its own menu there instead.
int QWLI_OnloadExecs(const char *text, size_t len, char (*out)[MAX_QPATH], int max);

// ---------------------------------------------------------------------------
// the operating system's part (qwl_import_os.c): any thread unless it says

#define QWLI_CANDIDATES 48   // places an install may be, looked at

typedef struct {
	char path[MAX_OSPATH];        // a folder, '/' separated
	char how[QWL_IMPORT_HOW];     // where it came from, as its card says it
} qwli_candidate_t;

// A file a walk met: its path, its path under the walked folder ('/'), its
// size. False stops the walk.
typedef qbool (*qwli_file_fn)(void *ctx, const char *path, const char *rel, int64_t size);

// The files under dir (its folders' too when deep, QWLI_DEPTH deep at most),
// fn called for each; links and dot names passed over. False when fn stopped
// it; a folder that can't be read is passed over.
#define QWLI_DEPTH 16
qbool QWLI_Walk(const char *dir, qbool deep, qwli_file_fn fn, void *ctx);

// rel (a '/' path under root) as it's spelled there, in any case (Steam's
// ID1/PAK0.PAK), into (dst, n): root/rel. False when it isn't there.
qbool QWLI_Resolve(const char *root, const char *rel, char *dst, size_t n);

// Whether path is a folder.
qbool QWLI_IsDir(const char *path);

// Whether anything is at path (a file, a folder; readable or not).
qbool QWLI_Exists(const char *path);

// tmp moved to dst, which must not be there yet (never over it, as an
// import keeping what's there needs). False, tmp left, when it can't be.
qbool QWLI_MoveNew(const char *tmp, const char *dst);

// The folders a file at path goes in, made. False when one can't be.
qbool QWLI_MakeParents(const char *path);

// dst made to share src's bytes: a clone where the filesystem can (APFS,
// btrfs, XFS: changing one never changes the other), else a hard link. False
// when it can't (another volume, a filesystem without either): copy then.
qbool QWLI_Share(const char *src, const char *dst);

// The bytes free where path is, -1 when unknown.
int64_t QWLI_Room(const char *path);

// Where a player's ezQuake may be (the qw:// handler, one running, Steam's
// libraries, the usual places), into out (max): how many. Unchecked: each
// is looked at after (qwl_import.c).
int QWLI_Candidates(qwli_candidate_t *out, int max);

// The folders in dir, by name, each with its whole path, up to max (dir "":
// the drives on Windows, "/" elsewhere); how many. Main thread.
int QWLI_ListDirs(const char *dir, qwl_import_dir_t *out, int max);

#endif // QWL_IMPORT_INTERNAL_H

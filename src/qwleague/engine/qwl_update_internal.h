/*
The client's self-update: what its files share — the release, as the API's
manifest and the install's own index have it, and its parser
(qwl_update_parse.c: pure, so the tests build it on its own,
tools/tests/test_update.c and fuzz_update.c). The update itself:
qwl_update.c.
*/

#ifndef QWL_UPDATE_INTERNAL_H
#define QWL_UPDATE_INTERNAL_H

#include <stdint.h>

#define QWLU_FILES    4096   // a release's files at most (the API's own limit)
#define QWLU_PATH     161    // a file's path, its NUL included (the API's: 160)
#define QWLU_VERSION  41     // a version, its NUL included (the API's: 40)
#define QWLU_PLATFORM 16
#define QWLU_BASE     256    // the files' base URL

typedef struct {
	char    path[QWLU_PATH];   // in the game folder, '/' separated (QWLU_PathOk)
	char    sha256[65];        // lower-case hex
	int64_t size;
} qwlu_file_t;

// A release: the API's manifest (files_base set) or the install's index (the
// manifest it was installed from, kept). Big (~1 MB): the caller's to malloc.
typedef struct {
	char        platform[QWLU_PLATFORM];
	char        version[QWLU_VERSION];
	char        files_base[QWLU_BASE];   // where file f is: files_base/f.sha256 ("" none given)
	int         n;
	qwlu_file_t files[QWLU_FILES];
} qwlu_release_t;

// text (len bytes, JSON) as a release into r: false, why in err, when it
// isn't one as the API makes them — a field missing or of another type, a
// platform, version, path, hash or size outside the API's own rules, a path
// twice (in any case), more than QWLU_FILES files, or a files_base that isn't
// https (or http to this machine: localhost, 127.0.0.1). Any thread.
qbool QWLU_Parse(const char *text, size_t len, qwlu_release_t *r, char *err, size_t errn);

// Whether path is one a release may name (the API's rule): '/'-separated
// parts of [A-Za-z0-9._-], none starting or ending with a dot nor a Windows
// device name (con, nul, com1...), 1-8 of them of at most 64 characters, 160
// in all; and none the client keeps for itself (qwleague_install.json, a
// name ending .new, .old, .part or .tmp).
qbool QWLU_PathOk(const char *path);

// Whether a `client_release` event's data (JSON: {platform, version}) is a
// release for `platform`; false for another's, or data that isn't one. Any thread.
qbool QWLU_ReleaseFor(const char *json, const char *platform);

// Whether a release's version ("<day>-<commit>") and a build's (VERSION,
// "<revision>~<commit>") name two different commits, as far as both give it.
// False when either names none (nothing to say then). Any thread.
qbool QWLU_OtherCommit(const char *release, const char *build);

// The files of `want` that `have` doesn't hold as they are (that path, that
// hash; paths in any case): their indexes into want, into out (max of them).
// Returns how many there are (past max: only max written). Any thread.
int QWLU_Changed(const qwlu_release_t *have, const qwlu_release_t *want, int *out, int max);

#endif // QWL_UPDATE_INTERNAL_H

/*
The client keeping itself up to date — see qwl_update.h. The release's
parser: qwl_update_parse.c; the screen it shows: qwl_splash.c (Update_*);
the API's side and how a release is published: the qwleague repo's
docs/client-release.md.

An install knows the release it is: qwleague_install.json in its game
folder, the manifest it came from (the package's, written by
tools/qwl_release.py); its version goes with every request to the API
(X-QWL-Client). Every release is required. A job asks the API for the
newest release of this platform at start, when a request is refused as old
(426) and when a release is published (its event, put off a moment at
random). Newer at start, it's fetched there and then; found later on, it's
only AVAILABLE: the player is told (the screen locks till they update), and
it's fetched when they say (QWL_Update_Go). Fetched, the files it changed
come from the files' bucket
(files_base/<sha256>, qwl_download.c), each hashed as it comes and refused
unless it's the hash the API's list names (a stolen bucket key can't reach
a player), and staged beside its file as <file>.new. The new index is
staged last (qwleague_install.json.new): an update cut short stages none,
and removes what it staged, so it's never half applied. The running
program is swapped once all the files are in, the old one aside as .old
(on Windows it can't be overwritten while it runs, but can be renamed; gone
the next start there): the exe, or on Linux the AppImage (QWLeague.AppImage
in a release).

Then the screen has the client quit and start itself again
(QWL_Update_Restart), and that start puts the staged files in place before
any archive is mounted (QWL_Update_Apply, from fs.c).

Only an install updates, never a dev folder (no index, so it sends no
version and the API never holds it to a release) or a dev build (QWL_HOT):
they look which one is the newest instead (Look_Job), and the screen warns
when it isn't what they were built from: a lobby may be on another version.
A shot pass and qwl_update 0 never ask. On Linux the AppImage is
read-only: its first start (AppRun's QWL_UPDATE_BOOTSTRAP) fetches the
release's art into the game folder (~/.local/share/qwleague), which
qwl_pack.c reads from then on (the folder has an index); a file already
there as the release has it (the AppImage that's running among them) isn't
fetched. An AppImage in a folder the player can't write to is never swapped:
a new one goes into the game folder, the restart starts that one, and
every start of the old one hands over to it (HandOver).
*/

#include "quakedef.h"
#include "version.h"
#include "qwl_update.h"
#include "qwl_host.h"
#include "qwl_api.h"
#include "qwl_pool.h"
#include "qwl_download.h"
#include "qwl_sha256.h"
#include "qwl_update_internal.h"

#include <SDL_atomic.h>
#include <SDL_mutex.h>
#include <SDL_timer.h>
#include <sys/stat.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <spawn.h>
#include <unistd.h>
extern char **environ;
#endif

#define UPDATE_STAGED      ".new"                    // a file (and the index) fetched, not in place yet
#define UPDATE_OLD_EXE     ".old"                    // the exe swapped out (Windows: removed the next start; elsewhere the next swap's)
#define UPDATE_MANIFEST    ((size_t)1 << 20)         // the API's manifest at most (4096 files, ~500 KB)
#define UPDATE_PATH        "/api/client/manifest?platform=" QWL_UPDATE_PLATFORM   // ...where it is
#define UPDATE_FILE_MAX    ((int64_t)1 << 31)        // a file fetched at most (the biggest is a few hundred MB)
#define UPDATE_NOTES       8                         // what Apply has to say
#define UPDATE_NOTE_LEN    160
#define UPDATE_APPIMAGE    "QWLeague.AppImage"       // Linux: the AppImage, in a release (package-linux.sh's)
#define UPDATE_TRIES       8                         // a file that won't go in at start: tried this many times more...
#define UPDATE_TRY_MS      250                       // ...this far apart (the old client letting go of it)
#define UPDATE_JITTER_MS   10000                     // a release's event: the check put off up to this (not every client at once)
#define UPDATE_RETRY_S     30.0                      // a check the server asked for that failed: tried again after this
#define UPDATE_ARGS        64                        // the command line a restart passes on, at most: arguments...
#define UPDATE_ARGS_LEN    4096                      // ...and their characters
#define UPDATE_HASH_PIECE  ((size_t)1 << 16)         // a file already here hashed this much at a time
#define UPDATE_HANDED_OVER "QWL_HANDED_OVER"         // set for an AppImage started by HandOver: it doesn't again
#ifdef QWL_HOT
#define UPDATE_DEV_BUILD   1                         // a dev build (qwl_hot.c's exe): never updates
#else
#define UPDATE_DEV_BUILD   0
#endif

static cvar_t qwl_update = { "qwl_update", "1" };    // 0: never ask (an install kept as it is)

static SDL_mutex          *up_lock;     // guards up (QWL_Update_Init)
static qwl_update_status_t up;          // ...what the UI reads

static char        up_version[QWLU_VERSION];   // this install's release (Apply, at start; read-only after: any thread)
static char        up_stuck[QWLU_VERSION];     // a release staged that wouldn't go in at start ("" none; as up_version's): not
                                               // fetched again this run (it would only restart into the same failure)
static SDL_atomic_t up_required;               // QWL_Update_Required's (any thread), taken up by QWL_Update_Frame
static double      up_failed_at;              // main thread: when the last check failed (Sys_DoubleTime), for the retry
static double      up_due_at;                 // main thread: a release's event, the check it asks for due then (0: none)
static qwl_update_state_t up_last;            // ...the state the last frame saw
// What a check is for: told AVAILABLE only (later on, the server's word), or
// fetched as well, at start or because the player said so.
typedef enum { CHECK_ONLY, CHECK_AT_START, CHECK_GO } check_kind_t;

// A restart's (main thread, then the exit's handler: Relaunch).
static char  up_relaunch[MAX_OSPATH];
static char *up_argv[UPDATE_ARGS + 1];        // ...the arguments, into up_args (nothing allocated: kept till the exit)
static char  up_args[UPDATE_ARGS_LEN];

// Apply's, before the console (QWL_Update_Report says them): main thread only.
static char up_notes[UPDATE_NOTES][UPDATE_NOTE_LEN];
static int  up_num_notes;

// The check's own, handed to its job.
typedef struct {
	char game[MAX_OSPATH];    // the game folder (com_basedir, read on the main thread)
	char running[MAX_OSPATH]; // the running program: the exe in the game folder, the AppImage ("" none of ours)
	char exe[MAX_OSPATH];     // where a new one goes, swapped in: the running one, or the game folder's AppImage ("" none)
	char exe_rel[64];         // ...its path in a release
	char path[96];            // the API's manifest for this platform
	qbool bootstrap;          // no index vouches for what's here: none yet (an AppImage's first start), or one
	                          // that can't be read (cut short, edited): every file hashed, what isn't right fetched
	qbool fetch;              // a newer one fetched (at start, the player's go); else only AVAILABLE
} check_job_t;

// One file on its way: where it's from, the bytes before it, its hash as it comes.
typedef struct {
	const char  *files_base;
	int64_t      before;
	qwl_sha256_t sha;
} fetch_t;

// ---------------------------------------------------------------------------
// state

void QWL_Update_Init(void)
{
	Cvar_Register(&qwl_update);
	if (!(up_lock = SDL_CreateMutex())) Com_Printf("&cf00qwl&r: update: no lock (%s): no updates this session\n", SDL_GetError());
}

void QWL_Update_Status(qwl_update_status_t *out)
{
	memset(out, 0, sizeof(*out));
	if (!up_lock) return;
	SDL_LockMutex(up_lock);
	*out = up;
	SDL_UnlockMutex(up_lock);
}

// The status moved on (version, why: NULL leave them).
static void Set(qwl_update_state_t state, const char *version, const char *why)
{
	SDL_LockMutex(up_lock);
	up.state = state;
	if (version) strlcpy(up.version, version, sizeof(up.version));
	if (why) strlcpy(up.why, why, sizeof(up.why));
	SDL_UnlockMutex(up_lock);
}

// ---------------------------------------------------------------------------
// files

// <game>/<rel><suffix> into (dst, n): false when it won't fit.
static qbool GamePath(const char *game, const char *rel, const char *suffix, char *dst, size_t n)
{
	return snprintf(dst, n, "%s/%s%s", game, rel, suffix) < (int)n;
}

static qbool Exists(const char *path)
{
	struct stat st;
	return stat(path, &st) == 0;
}

// A file read whole, NUL after it (owned: free it), *len its length; NULL
// when there's none, it's past max, or there's no memory. Any thread.
static char *ReadWhole(const char *path, size_t max, size_t *len)
{
	FILE *f = fopen(path, "rb");
	char *text;
	if (!f) return NULL;
	if (!(text = (char *)malloc(max + 1))) {
		fclose(f);   // (only read)
		return NULL;
	}
	*len = fread(text, 1, max + 1, f);
	if (ferror(f) || *len > max) {
		free(text);
		text = NULL;
	}
	else text[*len] = '\0';
	fclose(f);   // (only read)
	return text;
}

// A release read from its file into r (malloc'd by the caller): false when
// there's none or it isn't one.
static qbool ReadRelease(const char *path, qwlu_release_t *r)
{
	char err[64];
	size_t len;
	char *text = ReadWhole(path, UPDATE_MANIFEST, &len);
	qbool ok = text && QWLU_Parse(text, len, r, err, sizeof(err));
	free(text);
	return ok;
}

// text written to path whole (path.tmp, then moved in). Any thread.
static qbool WriteWhole(const char *path, const char *text, size_t len)
{
	char tmp[MAX_OSPATH];
	qbool ok;
	FILE *f;
	if (snprintf(tmp, sizeof(tmp), "%s.tmp", path) >= (int)sizeof(tmp) || !(f = fopen(tmp, "wb"))) return false;
	ok = fwrite(text, 1, len, f) == len && QWL_Host_FlushFile(f);
	ok = fclose(f) == 0 && ok;
	if (ok && QWL_Host_ReplaceFile(tmp, path)) return true;
	remove(tmp);
	return false;
}

// ---------------------------------------------------------------------------
// applying what was staged (the next start)

// A problem or the news Apply has, kept for QWL_Update_Report.
static void Note(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void Note(const char *fmt, ...)
{
	va_list args;
	if (up_num_notes == UPDATE_NOTES) {
		QWL_TableFull("update notes (UPDATE_NOTES)", UPDATE_NOTES);
		return;
	}
	va_start(args, fmt);
	vsnprintf(up_notes[up_num_notes++], UPDATE_NOTE_LEN, fmt, args);   // (cut short: a note, nothing reads it back)
	va_end(args);
}

// The files old had that new hasn't: removed (they were ours: an old index
// names only a release's own files).
static void RemoveGone(const char *game, const qwlu_release_t *old, const qwlu_release_t *new_release)
{
	char path[MAX_OSPATH];
	int i, k;
	for (i = 0; i < old->n; i++) {
		for (k = 0; k < new_release->n && strcasecmp(old->files[i].path, new_release->files[k].path); k++) {
		}
		if (k == new_release->n && GamePath(game, old->files[i].path, "", path, sizeof(path))) remove(path);   // (gone already: fine)
	}
}

// Each staged file of next that old hasn't as it is, put in place: how many
// couldn't be (they stay staged). Only those: a .new an earlier update left
// (cut short) of a file this one keeps is never put in place.
static int PutInPlace(const char *game, const qwlu_release_t *old, const qwlu_release_t *next)
{
	char staged[MAX_OSPATH], path[MAX_OSPATH];
	int *changed = (int *)malloc(QWLU_FILES * sizeof(int)), n, i, failed = 0;
	if (!changed) {
		Note("out of memory putting %s in place", next->version);
		return 1;
	}
	n = QWLU_Changed(old, next, changed, QWLU_FILES);
	for (i = 0; i < n; i++) {
		const qwlu_file_t *f = &next->files[changed[i]];
		if (!GamePath(game, f->path, UPDATE_STAGED, staged, sizeof(staged)) || !GamePath(game, f->path, "", path, sizeof(path))
		    || !Exists(staged)) {
			continue;   // (the running exe: swapped in already)
		}
		if (!QWL_Host_ReplaceFile(staged, path)) {
			Note("%s couldn't be put in place", f->path);
			failed++;
		}
	}
	free(changed);
	return failed;
}

// What an update staged (its index at `staged`) put in place over the
// install's (index), the files it dropped removed. A file that won't go in
// (the old client still letting go of it, a restart's) is tried again a
// moment, then left staged for the next start.
static void ApplyStaged(const char *game, const char *index, const char *staged)
{
	qwlu_release_t *old = (qwlu_release_t *)malloc(sizeof(*old)), *next = (qwlu_release_t *)malloc(sizeof(*next));
	int tries;
	if (!old || !next || !ReadRelease(staged, next)) {
		Note("the staged update couldn't be read: it's fetched again");
		remove(staged);
	}
	else {
		if (!ReadRelease(index, old)) old->n = 0;   // (none: an AppImage's first fetch, all of it new)
		for (tries = 0; PutInPlace(game, old, next) && tries < UPDATE_TRIES; tries++) {
			up_num_notes = 0;   // (only the last try's say)
			SDL_Delay(UPDATE_TRY_MS);
		}
		if (tries == UPDATE_TRIES) {
			Note("%s isn't all in place: the next start tries again", next->version);   // (its index stays staged)
			strlcpy(up_stuck, next->version, sizeof(up_stuck));
		}
		else {
			RemoveGone(game, old, next);
			if (QWL_Host_ReplaceFile(staged, index)) Note("updated to %s", next->version);
			else Note("%s is in place, but its index couldn't be written", next->version);
		}
	}
	free(old);
	free(next);
}

// The install's version (its index's) into up_version; "" none.
static void ReadVersion(const char *index)
{
	qwlu_release_t *r = (qwlu_release_t *)malloc(sizeof(*r));
	up_version[0] = '\0';
	if (r && ReadRelease(index, r)) strlcpy(up_version, r->version, sizeof(up_version));
	free(r);
}

#ifndef _WIN32
static void HandOver(const char *game);
#endif

void QWL_Update_Apply(void)
{
	char index[MAX_OSPATH], staged[MAX_OSPATH];
	const char *game = com_basedir;

	up_num_notes = 0;
	up_version[0] = '\0';
#ifndef _WIN32
	HandOver(game);   // (gone on to the game folder's AppImage, when that's the install: it applies what's staged)
#endif
	if (!GamePath(game, QWL_UPDATE_INDEX, "", index, sizeof(index))
	    || !GamePath(game, QWL_UPDATE_INDEX, UPDATE_STAGED, staged, sizeof(staged))) {
		return;
	}
	if (Exists(staged)) ApplyStaged(game, index, staged);
	ReadVersion(index);
}

#ifdef _WIN32
// A swapped exe's old self (<exe>.old), not running any more: gone.
static void RemoveOldExe(void)
{
	char exe[MAX_OSPATH], old_exe[MAX_OSPATH];
	DWORD len = GetModuleFileNameA(NULL, exe, sizeof(exe));
	if (len && len < sizeof(exe) && snprintf(old_exe, sizeof(old_exe), "%s" UPDATE_OLD_EXE, exe) < (int)sizeof(old_exe)) {
		remove(old_exe);   // (none there: fine)
	}
}
#endif

void QWL_Update_Report(void)
{
	int i;
	for (i = 0; i < up_num_notes; i++) Com_Printf("qwl update: %s\n", up_notes[i]);
#ifdef _WIN32
	RemoveOldExe();
#endif
}

// ---------------------------------------------------------------------------
// fetching (a job)

static void Piece(void *ctx, const void *data, size_t n)
{
	QWL_Sha256_Update(&((fetch_t *)ctx)->sha, data, n);
}

static qbool GoOn(void *ctx, int64_t now, int64_t total)
{
	const fetch_t *f = (const fetch_t *)ctx;
	SDL_LockMutex(up_lock);
	up.done = f->before + now;
	SDL_UnlockMutex(up_lock);
	return true;   // (the game quitting: QWL_Download's own)
}

// A download's result as the update says it.
static const char *Words(qwl_dl_result_t res)
{
	switch (res) {
	case QWL_DL_OK:          return "it came";
	case QWL_DL_NO_START:    return "it couldn't start";
	case QWL_DL_CANCELLED:   return "stopped";
	case QWL_DL_DISK:        return "it couldn't be saved: is the drive full?";
	case QWL_DL_TOO_BIG:     return "it's bigger than a file of ours is";
	case QWL_DL_NO_ANSWER:   return "the file host didn't answer";
	case QWL_DL_STALLED:     return "the download stalled";
	case QWL_DL_UNREACHABLE: return "the file host couldn't be reached";
	case QWL_DL_FAILED:      return "the download failed";
	case QWL_DL_NOT_FOUND:   return "the file host hasn't got it";
	case QWL_DL_EMPTY:       return "the file host sent nothing";
	case QWL_DL_REFUSED:     return "the file host turned it down";
	case QWL_DL_PLACE:       return "it couldn't be saved";
	}
	return "the download failed";
}

// Whether release file wf is the running program (job->exe, "" none).
static qbool IsRunningExe(const check_job_t *job, const qwlu_file_t *wf)
{
	return job->exe[0] && !strcasecmp(wf->path, job->exe_rel);
}

// Where release file wf is staged into (dst, n): beside its place in the game
// folder (<path>.new), the running program beside itself. False when it won't fit.
static qbool StagedPath(const check_job_t *job, const qwlu_file_t *wf, char *dst, size_t n)
{
	if (IsRunningExe(job, wf)) return snprintf(dst, n, "%s" UPDATE_STAGED, job->exe) < (int)n;
	return GamePath(job->game, wf->path, UPDATE_STAGED, dst, n);
}

// File wf fetched (from f's files_base, its progress after f's before) and
// staged beside its place (<path>.new), its hash the release's: false, why in
// (why, whyn), nothing staged.
static qbool Fetch(const check_job_t *job, fetch_t *f, const qwlu_file_t *wf, char *why, size_t whyn)
{
	char url[QWLU_BASE + 80], staged[MAX_OSPATH], detail[96], got[65];
	unsigned char digest[32];
	qwl_dl_result_t res;
	long status;
	qwl_dl_t dl;

	if (snprintf(url, sizeof(url), "%s/%s", f->files_base, wf->sha256) >= (int)sizeof(url)
	    || !StagedPath(job, wf, staged, sizeof(staged))) {
		snprintf(why, whyn, "%s: its path is too long here", wf->path);
		return false;
	}
	FS_CreatePath(staged);   // its folders (fs.c's: plain mkdirs, nothing of the engine's state)
	QWL_Sha256_Init(&f->sha);
	memset(&dl, 0, sizeof(dl));
	dl.url = url;
	dl.path = staged;
	dl.max_bytes = UPDATE_FILE_MAX;
	dl.go_on = GoOn;
	dl.piece = Piece;
	dl.ctx = f;
	if ((res = QWL_Download(&dl, &status, detail, sizeof(detail))) != QWL_DL_OK) {
		snprintf(why, whyn, "%s didn't come: %s.", wf->path, Words(res));
		return false;
	}
	QWL_Sha256_Final(&f->sha, digest);
	QWL_Hex(digest, sizeof(digest), got);
	if (strcmp(got, wf->sha256)) {   // not the release's: never used
		remove(staged);
		snprintf(why, whyn, "%s came wrong (not the release's file).", wf->path);
		return false;
	}
	return true;
}

// The exe's staged name and its .old one (each MAX_OSPATH); false when they
// don't fit.
static qbool ExePaths(const char *exe, char *staged, char *old_exe)
{
	return snprintf(staged, MAX_OSPATH, "%s" UPDATE_STAGED, exe) < MAX_OSPATH
	    && snprintf(old_exe, MAX_OSPATH, "%s" UPDATE_OLD_EXE, exe) < MAX_OSPATH;
}

// The staged program swapped for the one at exe: that one aside as
// <exe>.old (Windows lets a running exe be renamed but not overwritten;
// removed the next start there, replaced by the next swap elsewhere), the
// new one into its name, able to run; the old one back when it can't be.
// None there yet (the game folder's AppImage, the first time): only put in.
// Each move retried a moment while something (a virus scanner) has the file
// open (QWL_Host_ReplaceFile).
static qbool SwapExe(const char *exe)
{
	char staged[MAX_OSPATH], old_exe[MAX_OSPATH];
	if (!ExePaths(exe, staged, old_exe)) return false;
#ifndef _WIN32
	if (chmod(staged, 0755) != 0) return false;
#endif
	if (!Exists(exe)) {
		remove(old_exe);   // (an earlier swap's: never put back by UnswapExe in place of none)
		return QWL_Host_ReplaceFile(staged, exe);
	}
	if (!QWL_Host_ReplaceFile(exe, old_exe)) return false;   // (over an earlier swap's, if it's still there)
	if (QWL_Host_ReplaceFile(staged, exe)) return true;
	QWL_Host_ReplaceFile(old_exe, exe);   // (back as it was; failing that, the next start's check fetches it again)
	return false;
}

// SwapExe undone, when what goes with the new exe couldn't be staged: the new
// one back to its staged name, the running one (.old) back into its own.
static void UnswapExe(const char *exe)
{
	char staged[MAX_OSPATH], old_exe[MAX_OSPATH];
	if (ExePaths(exe, staged, old_exe) && QWL_Host_ReplaceFile(exe, staged))
		QWL_Host_ReplaceFile(old_exe, exe);   // (failing, no exe: the next start can't; as SwapExe's own way back)
}

// The first n of want's changed files' staged copies removed (an update
// that failed: nothing of it left to put in place).
static void Unstage(const check_job_t *job, const qwlu_release_t *want, const int *changed, int n)
{
	char staged[MAX_OSPATH];
	int i;
	for (i = 0; i < n; i++) {
		if (StagedPath(job, &want->files[changed[i]], staged, sizeof(staged))) remove(staged);
	}
}

// Whether the file at path is wf as the release has it (its size, its hash):
// one already here needn't be fetched. False too when it can't be read.
static qbool Holds(const char *path, const qwlu_file_t *wf)
{
	unsigned char *buf, digest[32];
	char got[65];
	qwl_sha256_t sha;
	struct stat st;
	size_t got_n;
	qbool ok;
	FILE *f;
	if (stat(path, &st) != 0 || (int64_t)st.st_size != wf->size || !(f = fopen(path, "rb"))) return false;
	if (!(buf = (unsigned char *)malloc(UPDATE_HASH_PIECE))) {
		fclose(f);
		return false;
	}
	QWL_Sha256_Init(&sha);
	while ((got_n = fread(buf, 1, UPDATE_HASH_PIECE, f)) > 0) QWL_Sha256_Update(&sha, buf, got_n);
	QWL_Sha256_Final(&sha, digest);
	QWL_Hex(digest, sizeof(digest), got);
	free(buf);
	ok = !ferror(f);
	ok = fclose(f) == 0 && ok;
	return ok && !strcmp(got, wf->sha256);
}

// Of the n changed files of want (indices in changed), those not already
// here as want has them kept first in changed: how many. Hashed are only
// what no index vouches for: every file on a first fetch (bootstrap: no
// index, or one that can't be read), and the program, which the player may
// have started as this very release (an AppImage just downloaded). A new
// program's place (job->exe) holds it, or, when there's none there yet, the
// one that's running does.
static int Unheld(const check_job_t *job, const qwlu_release_t *want, int *changed, int n)
{
	char path[MAX_OSPATH];
	int i, kept = 0;
	for (i = 0; i < n; i++) {
		const qwlu_file_t *wf = &want->files[changed[i]];
		qbool program = job->exe[0] && !strcasecmp(wf->path, job->exe_rel), held = false;
		if (program) {
			held = Exists(job->exe) ? Holds(job->exe, wf) : job->running[0] && Holds(job->running, wf);
		}
		else if (job->bootstrap && GamePath(job->game, wf->path, "", path, sizeof(path))) held = Holds(path, wf);
		if (!held) changed[kept++] = changed[i];
		else if (StagedPath(job, wf, path, sizeof(path))) remove(path);   // (a cut-short update's copy: never put over it)
	}
	return kept;
}

// The files of want that have hasn't, fetched and staged; the running exe
// among them swapped in once they're all in (a fetch cut short leaves the
// running one); then want's index staged (its text), last, the exe swapped
// back when it can't be. Failed, nothing of it is left staged. False, why in
// (why, whyn).
static qbool FetchAll(const check_job_t *job, const qwlu_release_t *have, const qwlu_release_t *want, const char *text,
                      char *why, size_t whyn)
{
	int *changed = (int *)malloc(QWLU_FILES * sizeof(int)), n, i, exe = -1;
	char staged_index[MAX_OSPATH];
	int64_t total = 0;
	qbool ok = true;
	fetch_t f;

	if (!changed) {
		strlcpy(why, "Out of memory fetching the update.", whyn);
		return false;
	}
	// an earlier update's staged index gone first (one fetched but never put in place, a later
	// fetch cut short after it): only this one's, written once its files are all in, is ever applied
	if (GamePath(job->game, QWL_UPDATE_INDEX, UPDATE_STAGED, staged_index, sizeof(staged_index)))
		remove(staged_index);   // (none there: fine)
	n = Unheld(job, want, changed, QWLU_Changed(have, want, changed, QWLU_FILES));
	for (i = 0; i < n; i++) total += want->files[changed[i]].size;
	SDL_LockMutex(up_lock);
	up.state = QWL_UPDATE_FETCHING;
	strlcpy(up.version, want->version, sizeof(up.version));
	up.done = 0;
	up.total = total;
	SDL_UnlockMutex(up_lock);
	f.files_base = want->files_base;
	f.before = 0;
	for (i = 0; i < n && ok; i++) {
		const qwlu_file_t *wf = &want->files[changed[i]];
		ok = Fetch(job, &f, wf, why, whyn);
		f.before += wf->size;
		if (IsRunningExe(job, wf)) exe = changed[i];
	}
	if (ok && exe >= 0 && !SwapExe(job->exe)) {
		snprintf(why, whyn, "The new %s couldn't be swapped in.", want->files[exe].path);
		ok = false;
	}
	else if (ok && (!GamePath(job->game, QWL_UPDATE_INDEX, UPDATE_STAGED, staged_index, sizeof(staged_index))
	                || !WriteWhole(staged_index, text, strlen(text)))) {
		if (exe >= 0) UnswapExe(job->exe);   // (the new exe with nothing of its release staged: not that)
		strlcpy(why, "The update's index couldn't be saved.", whyn);   // (the next start's check fetches what's missing)
		ok = false;
	}
	if (!ok) Unstage(job, want, changed, i);   // (what was fetched, or all of it: none of it applied)
	free(changed);
	return ok;
}

// The newest release is this one (version; NULL: there's none yet): nothing
// to do, and nothing the server asked for left (a refusal raced the check).
static void Current(const char *version)
{
	SDL_LockMutex(up_lock);
	up.state = QWL_UPDATE_CURRENT;
	if (version) strlcpy(up.version, version, sizeof(up.version));
	up.required = false;
	SDL_UnlockMutex(up_lock);
}

static int Check_Job(void *p)
{
	check_job_t *job = (check_job_t *)p;
	qwlu_release_t *have = (qwlu_release_t *)calloc(1, sizeof(*have)), *want = (qwlu_release_t *)malloc(sizeof(*want));
	char *text = (char *)malloc(UPDATE_MANIFEST + 1), why[128], index[MAX_OSPATH];
	long status = -1;

	why[0] = '\0';
	if (text) text[0] = '\0';   // (an empty answer writes nothing)
	if (have && want && text) status = QWL_API_Get(job->path, text, UPDATE_MANIFEST + 1, why, sizeof(why));
	if (have && !job->bootstrap && (!GamePath(job->game, QWL_UPDATE_INDEX, "", index, sizeof(index)) || !ReadRelease(index, have))) {
		memset(have, 0, sizeof(*have));   // (an index that can't be read vouches for nothing: put right as a first fetch is)
		job->bootstrap = true;
	}
	if (!have || !want || !text) Set(QWL_UPDATE_FAILED, NULL, "Out of memory checking for an update.");
	else if (status == 404) Current(NULL);   // (no release yet)
	else if (status != 200) Set(QWL_UPDATE_FAILED, NULL, why[0] ? why : "The update check failed.");
	else if (!QWLU_Parse(text, strlen(text), want, why, sizeof(why)) || strcmp(want->platform, QWL_UPDATE_PLATFORM)
	         || !want->files_base[0]) {
		Set(QWL_UPDATE_FAILED, NULL, "The server's release list isn't one.");
	}
	else if (!job->bootstrap && !strcmp(have->version, want->version)) Current(want->version);
	else if (up_stuck[0] && !strcmp(up_stuck, want->version)) {
		Set(QWL_UPDATE_FAILED, NULL, "The update couldn't go in (a file in use?): close any other QWLeague, then start it again.");
	}
	else if (!job->fetch) Set(QWL_UPDATE_AVAILABLE, want->version, "");   // (the player's to say: QWL_Update_Go)
	else if (FetchAll(job, have, want, text, why, sizeof(why))) Set(QWL_UPDATE_READY, want->version, NULL);
	else Set(QWL_UPDATE_FAILED, NULL, why);
	free(have);
	free(want);
	free(text);
	free(job);
	return 0;
}

#ifndef _WIN32
// The AppImage this is in ($APPIMAGE, a full path) into (dst, n); false: none
// (macOS: never).
static qbool AppImage(char *dst, size_t n)
{
	const char *appimage = getenv("APPIMAGE");
	return appimage && appimage[0] == '/' && strlcpy(dst, appimage, n) < n;
}

// Where a new AppImage goes into (dst, n): over the running one (appimage)
// when its folder lets the player write, else the game folder's (a restart
// starts that one, and every start of this one hands over to it: HandOver).
// False when it won't fit.
static qbool AppImageHome(const char *game, const char *appimage, char *dst, size_t n)
{
	char dir[MAX_OSPATH], *slash;
	if (strlcpy(dir, appimage, sizeof(dir)) >= sizeof(dir) || !(slash = strrchr(dir, '/'))) return false;
	*slash = '\0';
	if (access(dir[0] ? dir : "/", W_OK) == 0) return strlcpy(dst, appimage, n) < n;
	return GamePath(game, UPDATE_APPIMAGE, "", dst, n);
}
#endif

// The running program into job->running and where a new one goes into
// job->exe when it's ours to swap, its release path into job->exe_rel: on
// Windows the exe when it's in the game folder (an install's; a build run
// against a dev folder isn't), on Linux the AppImage (UPDATE_APPIMAGE in a
// release: AppImageHome); "" else (macOS: its bundle).
static void RunningExe(check_job_t *job)
{
#ifdef _WIN32
	char exe[MAX_OSPATH], *c, *slash = NULL;
	DWORD len = GetModuleFileNameA(NULL, exe, sizeof(exe));
	job->running[0] = job->exe[0] = '\0';
	if (!len || len >= sizeof(exe)) return;
	for (c = exe; *c; c++) {
		if (*c == '\\') *c = '/';
		if (*c == '/') slash = c;
	}
	if (slash && (size_t)(slash - exe) == strlen(job->game) && !strncasecmp(exe, job->game, strlen(job->game))
	    && strlcpy(job->exe_rel, slash + 1, sizeof(job->exe_rel)) < sizeof(job->exe_rel)) {
		strlcpy(job->exe, exe, sizeof(job->exe));
		strlcpy(job->running, exe, sizeof(job->running));
	}
#elif defined(__APPLE__)
	job->running[0] = job->exe[0] = '\0';
#else
	job->running[0] = job->exe[0] = '\0';
	if (AppImage(job->running, sizeof(job->running)) && !AppImageHome(job->game, job->running, job->exe, sizeof(job->exe))) {
		job->exe[0] = '\0';
	}
	strlcpy(job->exe_rel, UPDATE_APPIMAGE, sizeof(job->exe_rel));
#endif
}

// A build that doesn't update itself: the newest release, kept when it's of
// another commit than this build (the status' other). No answer, or no
// release yet: what was known stays.
static int Look_Job(void *p)
{
	qwlu_release_t *want = (qwlu_release_t *)malloc(sizeof(*want));
	char *text = (char *)malloc(UPDATE_MANIFEST + 1), why[128];
	(void)p;
	if (text) text[0] = '\0';   // (an empty answer writes nothing)
	if (want && text && QWL_API_Get(UPDATE_PATH, text, UPDATE_MANIFEST + 1, why, sizeof(why)) == 200
	    && QWLU_Parse(text, strlen(text), want, why, sizeof(why))) {
		SDL_LockMutex(up_lock);
		strlcpy(up.other, QWLU_OtherCommit(want->version, VERSION) ? want->version : "", sizeof(up.other));
		SDL_UnlockMutex(up_lock);
	}
	free(want);
	free(text);
	return 0;
}

// A check of `kind` started (a job), when this is an install that updates:
// false else (a dev build or folder only looks which release is the newest).
static qbool Start(check_kind_t kind)
{
	const char *boot = getenv("QWL_UPDATE_BOOTSTRAP");
	char index[MAX_OSPATH];
	check_job_t *job;
	qbool installed;

	if (!up_lock || !qwl_update.integer || qwl_autoshot.integer) return false;
	if (!GamePath(com_basedir, QWL_UPDATE_INDEX, "", index, sizeof(index))) return false;
	installed = Exists(index);
	if (UPDATE_DEV_BUILD || (!installed && !(boot && !strcmp(boot, "1")))) {   // not an install: a dev build or folder
		QWL_Jobs_Run(Look_Job, NULL);   // (couldn't start: nothing said)
		return false;
	}
	if (!(job = (check_job_t *)calloc(1, sizeof(*job)))) return false;
	strlcpy(job->game, com_basedir, sizeof(job->game));
	strlcpy(job->path, UPDATE_PATH, sizeof(job->path));
	job->bootstrap = !installed;
	job->fetch = kind != CHECK_ONLY;
	RunningExe(job);
	SDL_LockMutex(up_lock);
	up.at_start = kind == CHECK_AT_START;   // (before the job runs: it may finish at once)
	up.go = kind == CHECK_GO;
	up.done = up.total = 0;   // (an earlier try's sizes never shown for this one)
	SDL_UnlockMutex(up_lock);
	Set(QWL_UPDATE_CHECKING, kind == CHECK_GO ? NULL : "", "");   // (the player's go: the version they were told stays on screen)
	if (!QWL_Jobs_Run(Check_Job, job)) {
		free(job);
		Set(QWL_UPDATE_FAILED, NULL, "The update check couldn't start.");
	}
	return true;
}

void QWL_Update_Check(void)
{
	Start(CHECK_AT_START);
}

void QWL_Update_Go(void)
{
	qwl_update_status_t st;
	QWL_Update_Status(&st);
	if (st.state == QWL_UPDATE_AVAILABLE || st.state == QWL_UPDATE_FAILED) Start(CHECK_GO);
}

// Where CI puts the source each release is built from, the GPL's offer:
// source/<the commit's first 9 hex digits>.tar.gz (client.yml's release job),
// the commit as VERSION ends ("<revision>~<commit>": cmake/GitUtils.cmake).
#define SOURCE_URL  "https://dl.qwleague.com/source/"
#define SOURCE_HEX  9

void QWL_Update_About(void)
{
	const char *release = QWL_Update_Version(), *commit = strchr(VERSION, '~');
	Com_Printf("QWLeague %s (ezQuake %s)\n", release[0] ? release : "dev build", VersionString());
	Com_Printf("Free software under the GNU GPL v2, with no warranty%s\n", release[0] ? ": LICENSE.txt in the game folder" : "");
	// (a release's only: CI put its source there; a dev build's commit may be anyone's, or none: all zeros)
	if (release[0] && commit && strlen(commit + 1) == SOURCE_HEX && strspn(commit + 1, "0") < SOURCE_HEX) {
		Com_Printf("Its source: " SOURCE_URL "%s.tar.gz\n", commit + 1);
	}
}

const char *QWL_Update_Version(void)
{
	return up_version;
}

void QWL_Update_Required(void)
{
	SDL_AtomicSet(&up_required, 1);
}

void QWL_Update_Released(const char *data)
{
	if (up_due_at || !QWLU_ReleaseFor(data, QWL_UPDATE_PLATFORM)) return;   // (another platform's: nothing of ours changed)
	// the jitter off the performance counter's low digits: this machine's own
	// (rand() is seeded from the second, the same on every client started then)
	up_due_at = Sys_DoubleTime() + (double)(SDL_GetPerformanceCounter() % UPDATE_JITTER_MS) / 1000.0;
}

// ---------------------------------------------------------------------------
// restarting on the new release

// At the process's very end (atexit: the old client's files and Windows'
// one-client lock let go): the client started again, as it was started.
static void Relaunch(void)
{
#ifdef _WIN32
	STARTUPINFOA si;
	PROCESS_INFORMATION pi;
	char *cmd = _strdup(GetCommandLineA());   // (CreateProcess may write to it)
	memset(&si, 0, sizeof(si));
	si.cb = sizeof(si);
	if (cmd && CreateProcessA(up_relaunch, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) {
		CloseHandle(pi.hThread);
		CloseHandle(pi.hProcess);
	}
	free(cmd);
#else
	pid_t pid;
	posix_spawn(&pid, up_relaunch, NULL, NULL, up_argv, environ);   // (failed: the player starts it)
#endif
}

// up_argv made up_relaunch with this run's arguments (into up_args): false
// when they don't fit (a command line past UPDATE_ARGS_LEN: the player starts it).
static qbool RelaunchArgs(void)
{
	int i, n = min(COM_Argc(), UPDATE_ARGS);
	size_t used = 0;
	up_argv[0] = up_relaunch;
	for (i = 1; i < n; i++) {
		size_t room = sizeof(up_args) - used, len_i = strlcpy(up_args + used, COM_Argv(i), room);
		if (len_i >= room) return false;
		up_argv[i] = up_args + used;
		used += len_i + 1;
	}
	up_argv[i] = NULL;   // (i: past the last, 1 at least)
	return true;
}

// What a restart starts (up_relaunch, up_argv): this exe, or the AppImage
// it's in (where a new one went: AppImageHome), with this run's arguments.
// False when it can't be named.
static qbool RelaunchTarget(void)
{
#ifdef _WIN32
	DWORD len = GetModuleFileNameA(NULL, up_relaunch, sizeof(up_relaunch));
	if (!len || len >= sizeof(up_relaunch)) return false;
#else
	char appimage[MAX_OSPATH];
	ssize_t len;
	if (AppImage(appimage, sizeof(appimage))) {   // (inside one: an AppImage again, through its AppRun)
		if (!AppImageHome(com_basedir, appimage, up_relaunch, sizeof(up_relaunch))) return false;
		if (!Exists(up_relaunch)) strlcpy(up_relaunch, appimage, sizeof(up_relaunch));   // (no new one went there: this one)
	}
	else if ((len = readlink("/proc/self/exe", up_relaunch, sizeof(up_relaunch) - 1)) > 0) up_relaunch[len] = '\0';
	else if (strlcpy(up_relaunch, COM_Argv(0), sizeof(up_relaunch)) >= sizeof(up_relaunch)) return false;
#endif
	return RelaunchArgs();
}

#ifndef _WIN32
// An AppImage the player can't write to hands over, at start, to the game
// folder's (AppImageHome: where its updates went) when there's one and it's
// another file: that one is the release the install's index says, so an
// older one never asks the server (and is told it's current). Once: the one
// started is told (UPDATE_HANDED_OVER) and doesn't again. Main thread, at
// start (QWL_Update_Apply); failing, this one runs on.
static void HandOver(const char *game)
{
	char appimage[MAX_OSPATH], *from = NULL, *to = NULL;
	if (getenv(UPDATE_HANDED_OVER)) {
		unsetenv(UPDATE_HANDED_OVER);   // (a restart of its own later on hands over as any start does)
		return;
	}
	if (AppImage(appimage, sizeof(appimage)) && AppImageHome(game, appimage, up_relaunch, sizeof(up_relaunch))
	    && (from = realpath(appimage, NULL)) && (to = realpath(up_relaunch, NULL)) && strcmp(from, to)
	    && access(to, X_OK) == 0 && RelaunchArgs() && setenv(UPDATE_HANDED_OVER, "1", 1) == 0) {
		execv(up_relaunch, up_argv);
		unsetenv(UPDATE_HANDED_OVER);
		Note("the game folder's AppImage couldn't be started: this one runs");
	}
	free(from);
	free(to);
}
#endif

void QWL_Update_Restart(void)
{
	qwl_update_status_t st;
	QWL_Update_Status(&st);
	if (st.state != QWL_UPDATE_READY) return;
	if (!RelaunchTarget() || atexit(Relaunch) != 0) {
		Set(QWL_UPDATE_FAILED, NULL, "The client couldn't restart itself: start it again to play the new one.");
		return;
	}
	Com_Printf("qwl update: %s is in: restarting\n", st.version);
	Host_Quit();
}

void QWL_Update_Frame(void)
{
	qwl_update_status_t st;
	if (!up_lock) return;
	if (up_due_at && Sys_DoubleTime() >= up_due_at) {
		up_due_at = 0;
		SDL_AtomicSet(&up_required, 1);
	}
	if (SDL_AtomicGet(&up_required)) {
		SDL_AtomicSet(&up_required, 0);
		SDL_LockMutex(up_lock);
		up.required = true;
		SDL_UnlockMutex(up_lock);
	}
	QWL_Update_Status(&st);
	if (st.state != up_last) {
		up_last = st.state;
		if (st.state == QWL_UPDATE_FAILED) {
			up_failed_at = Sys_DoubleTime();
			Com_Printf("qwl update: %s\n", st.why);
		}
	}
	// asked for and not under way: a check (none to start: no install to
	// update, a dev folder or build, and nothing asked for any more)
	if (st.required && (st.state == QWL_UPDATE_OFF || st.state == QWL_UPDATE_CURRENT
	                    || (st.state == QWL_UPDATE_FAILED && Sys_DoubleTime() - up_failed_at >= UPDATE_RETRY_S)) && !Start(CHECK_ONLY)) {
		SDL_LockMutex(up_lock);
		up.required = false;
		SDL_UnlockMutex(up_lock);
	}
}

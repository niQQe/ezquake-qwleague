/*
The import of a player's old ezQuake — see qwl_import.h. Its siblings:
qwl_import_os.c (the operating system's part), qwl_import_parse.c (the
parsers), qwl_import_internal.h (what they share).

Three jobs on the long-jobs pool, one at a time: FIND looks where an
ezQuake may be (qwl_import_os.c) and keeps the folders that are Quake;
PICK counts what one holds, kind by kind (RULES); COPY brings the kinds
picked into the game folder. The player's old install is only ever read.
In the game folder one of ours is never overwritten (what qwl_pack.c ships),
and each file lands whole or not at all (a .tmp, then moved in, never over
one that came to be there meanwhile). A file there already is kept, unless
theirs are to win (replace): then what's in their way is moved to a folder of
the copy's own (IMPORT_ASIDE), nothing deleted. In the way is more than a
file of the same name: the game takes a .tga before a .png, an .md3 before an
.mdl, any pack before a loose model or sound and a loose picture in qw/ before
any pack (fs.c FS_OpenImage), so another Quake's pictures, models and packs
left here would hide theirs. So in each look brought, what they
haven't got goes too. A pack is open while the game runs (Windows moves no
open file): those wait for the reload (im_swaps, SwapPacks). What the game only
ever reads (paks, pictures, models, sounds, maps) is shared where the
folder is on the same volume (a clone, else a hard link: no second copy on
disk); what it may write in place (configs, demos, locs) is always copied,
since through a link it would change the old install's file with it.

A copy done, the paks and packs are loaded again on the main thread, the
game dir kept (FS_ReloadPackFiles), once the player isn't in a
game (a reload reconnects one). Their config.cfg becomes the client's own
when it has none, and goes on with the reload (cfg_load: every setting reset
first); beside one here it comes as imported.cfg, and waits for them (the
page's LOAD YOUR CONFIG). Their autoexec.cfg is left: it'd run at start,
every time, over what's set here since. But it's where players run their
teamsays from (exec tp_binds.cfg), or their cl_onload is, which this client
opens its own menu instead of: so the configs those two run are run by the
config brought, at its end (StartExecs). A SAVE then keeps what they set
with the rest.
*/

#include "quakedef.h"
#include "qwl_import.h"
#include "qwl_config.h"
#include "config_manager.h"
#include "qwl_host.h"
#include "qwl_install.h"
#include "qwl_pack.h"
#include "qwl_pool.h"
#include "qwl_import_internal.h"

#include <SDL_atomic.h>

#define IMPORT_CHUNK      (1 << 20)   // bytes copied at a time, between checks for a cancel
#define IMPORT_CONFIG     "config.cfg"   // their main config: the client's own when it has none...
#define IMPORT_CONFIG_AS  "imported.cfg" // ...else brought as this, beside it (LOAD YOUR CONFIG)
#define IMPORT_CONFIG_DIR "ezquake/configs"   // where it is
#define IMPORT_AUTOEXEC   "autoexec.cfg" // never brought: it'd run at start (RunsItself has the rest)
#define IMPORT_EXECS      16             // configs an old Quake's start runs at most (each way)
#define IMPORT_NESTED     3              // ...and how deep one runs another, looked into (StartsOver)
// What goes before them: a SAVE writes what they set, whatever the config says of it (it drops these lines)
#define IMPORT_EXECS_HEAD "\n// Run at the start by the Quake this came from (its autoexec.cfg, its cl_onload)\n" \
                          "cfg_save_aliases 1\ncfg_save_binds 1\n"
#define IMPORT_ASIDE      "before_import/%Y-%m-%d_%H%M%S"   // in the game folder: what was in a copy's way (strftime)...
#define IMPORT_ASIDE_ANY  "before_import/undated"   // ...with no clock to name it by
#define IMPORT_STAGED     ".theirs"      // a pack brought beside the one here, till it's swapped in
#define IMPORT_SWAPS      64             // packs waiting to be moved at most

typedef struct {
	qwl_import_kind_t kind;
	const char       *dir;     // under the install, in any case
	const char       *ext;     // only files ending so (NULL: any)
	qbool             deep;    // its folders too
	qbool             share;   // shared where it can be (the game never writes it in place), else copied
} rule_t;

static const rule_t rules[] = {
	{ .kind = QWL_IMPORT_GAME,     .dir = "id1",              .ext = ".pak", .share = true },
	{ .kind = QWL_IMPORT_CONFIGS,  .dir = "qw",               .ext = ".cfg", .deep = true },   // (what an exec finds: teamsays ...)
	{ .kind = QWL_IMPORT_CONFIGS,  .dir = "ezquake",          .ext = ".cfg" },
	{ .kind = QWL_IMPORT_CONFIGS,  .dir = "id1",              .ext = ".cfg" },
	{ .kind = QWL_IMPORT_CONFIGS,  .dir = IMPORT_CONFIG_DIR,  .ext = ".cfg", .deep = true },   // (after those: it runs some of them)
	{ .kind = QWL_IMPORT_SKINS,    .dir = "qw/skins",         .deep = true, .share = true },
	{ .kind = QWL_IMPORT_SKINS,    .dir = "ezquake/skins",    .deep = true, .share = true },
	{ .kind = QWL_IMPORT_TEXTURES, .dir = "qw/textures",      .deep = true, .share = true },
	{ .kind = QWL_IMPORT_TEXTURES, .dir = "ezquake/textures", .deep = true, .share = true },
	{ .kind = QWL_IMPORT_TEXTURES, .dir = "id1/textures",     .deep = true, .share = true },
	{ .kind = QWL_IMPORT_TEXTURES, .dir = "qw/crosshairs",    .deep = true, .share = true },   // (crosshairimage's)
	{ .kind = QWL_IMPORT_TEXTURES, .dir = "ezquake/crosshairs", .deep = true, .share = true },
	{ .kind = QWL_IMPORT_MODELS,   .dir = "qw/progs",         .deep = true, .share = true },
	{ .kind = QWL_IMPORT_SOUNDS,   .dir = "qw/sound",         .deep = true, .share = true },
	{ .kind = QWL_IMPORT_SOUNDS,   .dir = "ezquake/sound",    .deep = true, .share = true },
	{ .kind = QWL_IMPORT_HUD,      .dir = "qw/gfx",           .deep = true, .share = true },
	{ .kind = QWL_IMPORT_HUD,      .dir = "ezquake/gfx",      .deep = true, .share = true },
	{ .kind = QWL_IMPORT_HUD,      .dir = "id1/gfx",          .deep = true, .share = true },
	{ .kind = QWL_IMPORT_HUD,      .dir = "qw",               .ext = "gfx.wad", .share = true },   // (the "original" charset)
	{ .kind = QWL_IMPORT_HUD,      .dir = "ezquake",          .ext = "gfx.wad", .share = true },
	{ .kind = QWL_IMPORT_HUD,      .dir = "id1",              .ext = "gfx.wad", .share = true },
	{ .kind = QWL_IMPORT_HUD,      .dir = "qw/particles",     .deep = true, .share = true },
	{ .kind = QWL_IMPORT_HUD,      .dir = "ezquake/particles", .deep = true, .share = true },
	{ .kind = QWL_IMPORT_HUD,      .dir = "qw/locs",          .deep = true },   // (locations_savefile writes one)
	{ .kind = QWL_IMPORT_HUD,      .dir = "id1/locs",         .deep = true },
	{ .kind = QWL_IMPORT_MAPS,     .dir = "qw/maps",          .deep = true, .share = true },
	{ .kind = QWL_IMPORT_MAPS,     .dir = "id1/maps",         .deep = true, .share = true },
	{ .kind = QWL_IMPORT_PACKS,    .dir = "qw",               .ext = ".pk3", .share = true },
	{ .kind = QWL_IMPORT_PACKS,    .dir = "ezquake",          .ext = ".pk3", .share = true },
	{ .kind = QWL_IMPORT_PACKS,    .dir = "id1",              .ext = ".pk3", .share = true },
	{ .kind = QWL_IMPORT_PACKS,    .dir = "qw",               .ext = ".pak", .share = true },   // (id1's: QWL_IMPORT_GAME)
	{ .kind = QWL_IMPORT_PACKS,    .dir = "ezquake",          .ext = ".pak", .share = true },
	{ .kind = QWL_IMPORT_DEMOS,    .dir = "qw/demos",         .deep = true },   // (a record under its name writes it)
	{ .kind = QWL_IMPORT_DEMOS,    .dir = "ezquake/demos",    .deep = true },
	{ .kind = QWL_IMPORT_DEMOS,    .dir = "ezquake/screenshots", .deep = true },
};
#define NUM_RULES ((int)(sizeof(rules) / sizeof(rules[0])))

// A pack here to be moved out of the way at the reload, and theirs in its place.
typedef struct {
	char here[MAX_OSPATH];
	char aside[MAX_OSPATH];    // where it goes
	char staged[MAX_OSPATH];   // theirs, brought beside it ("": none, it only goes)
} swap_t;

static SDL_mutex          *im_lock;     // guards what follows but im_cancel (QWL_Import_Init)
static qwl_import_status_t im;          // ...what the page reads
static qbool               im_busy;     // ...a job running (one at a time)
static qbool               im_reload;   // ...a copy done: a reload owed (QWL_Import_Frame)
static qbool               im_config;   // ...with it, their config's load (set with im_reload only: never alone)
static swap_t              im_swaps[IMPORT_SWAPS];   // ...the packs to move with it...
static int                 im_nswaps;                // ...how many
static SDL_atomic_t        im_cancel;   // the running job asked to stop

// A copy's own, handed to its job: what to bring, where from and to.
typedef struct {
	int   gen;
	char  from[MAX_OSPATH];
	char  to[MAX_OSPATH];                  // the game folder (com_basedir, read on the main thread)
	qbool want[QWL_IMPORT_KINDS];
	qbool has[QWL_IMPORT_KINDS];           // ...they have some of it (as PICK counted)
	qbool replace;                         // theirs win: what's in their way goes to...
	char  aside[MAX_QPATH];                // ...this, under the game folder
	char  config[MAX_OSPATH];              // the client's config.cfg (Cfg_GetConfigPath, read on the main thread)...
	qbool config_here;                     // ...there already: theirs comes beside it
	char  execs[IMPORT_EXECS * 2 * (MAX_QPATH + 8) + sizeof(IMPORT_EXECS_HEAD)];   // the end of theirs (StartExecs; "": none)
} copy_job_t;

// ---------------------------------------------------------------------------
// state

void QWL_Import_Init(void)
{
	if (!(im_lock = SDL_CreateMutex())) Com_Printf("&cf00qwl&r: import: no lock (%s): no import this session\n", SDL_GetError());
}

void QWL_Import_Status(qwl_import_status_t *out)
{
	if (!im_lock) {
		memset(out, 0, sizeof(*out));
		out->state = QWL_IMPORT_FAILED;
		strlcpy(out->why, "The import couldn't start.", sizeof(out->why));
		return;
	}
	SDL_LockMutex(im_lock);
	*out = im;
	SDL_UnlockMutex(im_lock);
}

void QWL_Import_Cancel(void)
{
	SDL_AtomicSet(&im_cancel, 1);
}

// Starts a job for the next state (under nothing): false when one's running
// or none can start. The status's gen moved, what the state's before it kept.
static qbool Begin(qwl_import_state_t state, int *gen)
{
	qbool ok = false;
	if (!im_lock) return false;
	SDL_LockMutex(im_lock);
	if (!im_busy) {
		im_busy = ok = true;
		im.state = state;
		im.why[0] = '\0';
		*gen = ++im.gen;
		SDL_AtomicSet(&im_cancel, 0);   // (only for a job that starts: a cancel asked of the running one stands)
	}
	SDL_UnlockMutex(im_lock);
	return ok;
}

// The job's end: its state (and why, for FAILED), the next job free to start.
// A job whose gen moved (it can't: one at a time) still frees the slot.
static void End(int gen, qwl_import_state_t state, const char *why)
{
	SDL_LockMutex(im_lock);
	if (gen == im.gen) {
		im.state = state;
		if (why) strlcpy(im.why, why, sizeof(im.why));
	}
	im_busy = false;
	SDL_UnlockMutex(im_lock);
}

// A job couldn't be queued: the state back to what it says, the slot freed.
static void NotQueued(int gen)
{
	End(gen, QWL_IMPORT_FAILED, "The import couldn't start. Try again in a moment.");
}

// ---------------------------------------------------------------------------
// what's a Quake folder

// Two paths the same folder (slashes either way; any case on Windows).
static qbool SamePath(const char *a, const char *b)
{
	for (; *a && *b; a++, b++) {
		char x = *a == '\\' ? '/' : *a, y = *b == '\\' ? '/' : *b;
#ifdef _WIN32
		x = (char)tolower((unsigned char)x);
		y = (char)tolower((unsigned char)y);
#endif
		if (x != y) return false;
	}
	while (*a == '/' || *a == '\\') a++;
	while (*b == '/' || *b == '\\') b++;
	return !*a && !*b;
}

// Whether dir is one of the client's own (the game folder, the install).
static qbool Ours(const char *dir, const char *game, const char *install)
{
	return SamePath(dir, game) || (install[0] && SamePath(dir, install));
}

// Whether dir holds a Quake: id1's pak0, or an ezQuake's qw/ and ezquake/.
static qbool IsQuake(const char *dir)
{
	char p[MAX_OSPATH], q[MAX_OSPATH];
	if (QWLI_Resolve(dir, "id1/pak0.pak", p, sizeof(p))) return true;
	return QWLI_Resolve(dir, "qw", p, sizeof(p)) && QWLI_IsDir(p) && QWLI_Resolve(dir, "ezquake", q, sizeof(q)) && QWLI_IsDir(q);
}

// ---------------------------------------------------------------------------
// FIND

typedef struct { int gen; char game[MAX_OSPATH]; char install[MAX_OSPATH]; } find_job_t;

// A candidate kept when it's a Quake, not ours, and not found already.
static void Keep(int gen, const qwli_candidate_t *c, const find_job_t *job)
{
	char pak1[MAX_OSPATH];
	qwl_import_found_t f;
	int i;
	if (Ours(c->path, job->game, job->install) || !IsQuake(c->path)) return;
	memset(&f, 0, sizeof(f));
	strlcpy(f.path, c->path, sizeof(f.path));
	strlcpy(f.how, c->how, sizeof(f.how));
	f.registered = QWLI_Resolve(c->path, "id1/pak1.pak", pak1, sizeof(pak1));
	SDL_LockMutex(im_lock);
	for (i = 0; i < im.found_n && !SamePath(im.found[i].path, f.path); i++) {
	}
	if (gen == im.gen && i == im.found_n && im.found_n < QWL_IMPORT_INSTALLS) im.found[im.found_n++] = f;
	else if (gen == im.gen && i == im.found_n) QWL_TableFull("installs found (QWL_IMPORT_INSTALLS)", QWL_IMPORT_INSTALLS);
	SDL_UnlockMutex(im_lock);
}

static int Find_Job(void *p)
{
	find_job_t *job = (find_job_t *)p;
	qwli_candidate_t *c = (qwli_candidate_t *)calloc(QWLI_CANDIDATES, sizeof(*c));   // (a worker: malloc)
	int n, i;
	if (!c) {
		End(job->gen, QWL_IMPORT_FAILED, "Out of memory looking for your Quake.");
		free(job);
		return 0;
	}
	n = QWLI_Candidates(c, QWLI_CANDIDATES);
	if (n > QWLI_CANDIDATES) {
		QWL_TableFull("import candidates (QWLI_CANDIDATES)", QWLI_CANDIDATES);
		n = QWLI_CANDIDATES;
	}
	for (i = 0; i < n && !SDL_AtomicGet(&im_cancel) && !QWL_Pool_Quitting(); i++) Keep(job->gen, &c[i], job);
	End(job->gen, QWL_IMPORT_FOUND, NULL);
	free(c);
	free(job);
	return 0;
}

void QWL_Import_Find(void)
{
	find_job_t *job;
	int gen;
	if (!Begin(QWL_IMPORT_FINDING, &gen)) return;
	SDL_LockMutex(im_lock);
	im.found_n = 0;
	SDL_UnlockMutex(im_lock);
	if (!(job = (find_job_t *)calloc(1, sizeof(*job)))) {
		NotQueued(gen);
		return;
	}
	job->gen = gen;
	strlcpy(job->game, com_basedir, sizeof(job->game));
	QWL_Install_Dir(job->install, sizeof(job->install));   // ("" when unknown: only the game folder is ours then)
	if (!QWL_Jobs_Run(Find_Job, job)) {
		free(job);
		NotQueued(gen);
	}
}

// ---------------------------------------------------------------------------
// what a rule brings

// Their main config (rel under the rule's folder).
static qbool MainConfig(const rule_t *r, const char *rel)
{
	return !strcmp(r->dir, IMPORT_CONFIG_DIR) && !strcasecmp(rel, IMPORT_CONFIG);
}

// Where rel (under the rule's folder) goes in the game folder, into (dst, n):
// the rule's folder in lower case, rel as it is; their main config the
// client's own (job->config, its name as cfg_load reads it), or
// IMPORT_CONFIG_AS beside one there. False when it won't fit.
static qbool Destination(const copy_job_t *job, const rule_t *r, const char *rel, char *dst, size_t n)
{
	char dir[MAX_QPATH];
	const char *name = MainConfig(r, rel) ? IMPORT_CONFIG_AS : rel;
	size_t i;
	if (MainConfig(r, rel) && !job->config_here) return strlcpy(dst, job->config, n) < n;
	strlcpy(dir, r->dir, sizeof(dir));
	for (i = 0; dir[i]; i++) dir[i] = (char)tolower((unsigned char)dir[i]);
	return snprintf(dst, n, "%s/%s/%s", job->to, dir, name) < (int)n;
}

// A config the game would run by itself (rel under the rule's folder): never
// brought. An autoexec.cfg; where the game looks for them, default.cfg (with
// every config load), server.cfg (with every local game), config.cfg and
// frontend.cfg (coming to a server: cfg_legacy_exec).
static qbool RunsItself(const rule_t *r, const char *rel)
{
	static const char *const runs[] = { "default.cfg", "server.cfg", "config.cfg", "frontend.cfg" };
	size_t i;
	if (r->kind != QWL_IMPORT_CONFIGS) return false;
	if (!strcasecmp(rel, IMPORT_AUTOEXEC)) return true;
	if (!strcmp(r->dir, IMPORT_CONFIG_DIR)) return false;
	for (i = 0; i < sizeof(runs) / sizeof(runs[0]) && strcasecmp(rel, runs[i]); i++) {
	}
	return i < sizeof(runs) / sizeof(runs[0]);
}

typedef enum { WANT_NOT, WANT_YES, WANT_OURS } want_t;

// What a file the rule's walk met is to it: not its (another ending), one to
// bring, or one of ours (a game path qwl_pack.c ships), never brought.
static want_t Want(const rule_t *r, const char *rel)
{
	size_t len = strlen(rel), ext = r->ext ? strlen(r->ext) : 0;
	char game[MAX_QPATH];
	const char *slash = strchr(r->dir, '/');
	if (ext && (len < ext || strcasecmp(rel + len - ext, r->ext))) return WANT_NOT;
	if (RunsItself(r, rel)) return WANT_NOT;
	// the game path: what's under the rule's folder, past its first part (qw/, id1/, ezquake/)
	if (snprintf(game, sizeof(game), "%s%s%s", slash ? slash + 1 : "", slash ? "/" : "", rel) >= (int)sizeof(game)) return WANT_YES;
	return QWL_Pack_Has(game) ? WANT_OURS : WANT_YES;
}

// ---------------------------------------------------------------------------
// PICK: counting

typedef struct { int gen; char from[MAX_OSPATH]; char game[MAX_OSPATH]; } scan_job_t;
typedef struct { const rule_t *rule; int files; int64_t bytes; } count_t;

static qbool Count_File(void *ctx, const char *path, const char *rel, int64_t size)
{
	count_t *c = (count_t *)ctx;
	if (Want(c->rule, rel) != WANT_YES) return true;
	c->files++;
	c->bytes += size;
	return !SDL_AtomicGet(&im_cancel) && !QWL_Pool_Quitting();
}

static int Scan_Job(void *p)
{
	scan_job_t *job = (scan_job_t *)p;
	int files[QWL_IMPORT_KINDS] = { 0 }, i;
	int64_t bytes[QWL_IMPORT_KINDS] = { 0 }, room;
	char dir[MAX_OSPATH];
	for (i = 0; i < NUM_RULES && !SDL_AtomicGet(&im_cancel); i++) {
		count_t c = { 0 };
		c.rule = &rules[i];
		if (!QWLI_Resolve(job->from, rules[i].dir, dir, sizeof(dir)) || !QWLI_IsDir(dir)) continue;
		QWLI_Walk(dir, rules[i].deep, Count_File, &c);
		files[rules[i].kind] += c.files;
		bytes[rules[i].kind] += c.bytes;
	}
	room = QWLI_Room(job->game);   // (off the lock: it asks the disk)
	SDL_LockMutex(im_lock);
	if (job->gen == im.gen) {
		memcpy(im.files, files, sizeof(files));
		memcpy(im.bytes, bytes, sizeof(bytes));
		im.room = room;
	}
	SDL_UnlockMutex(im_lock);
	End(job->gen, SDL_AtomicGet(&im_cancel) ? QWL_IMPORT_FOUND : QWL_IMPORT_SCANNED, NULL);
	free(job);
	return 0;
}

qbool QWL_Import_Pick(const char *path)
{
	char install[MAX_OSPATH];
	scan_job_t *job;
	int gen;
	QWL_Install_Dir(install, sizeof(install));
	if (!path[0] || Ours(path, com_basedir, install) || !IsQuake(path)) return false;
	if (!Begin(QWL_IMPORT_SCANNING, &gen)) return false;
	SDL_LockMutex(im_lock);
	strlcpy(im.picked, path, sizeof(im.picked));
	memset(im.files, 0, sizeof(im.files));
	memset(im.bytes, 0, sizeof(im.bytes));
	im.room = -1;
	SDL_UnlockMutex(im_lock);
	if (!(job = (scan_job_t *)calloc(1, sizeof(*job)))) {
		NotQueued(gen);
		return false;
	}
	job->gen = gen;
	strlcpy(job->from, path, sizeof(job->from));
	strlcpy(job->game, com_basedir, sizeof(job->game));
	if (!QWL_Jobs_Run(Scan_Job, job)) {
		free(job);
		NotQueued(gen);
		return false;
	}
	return true;
}

// ---------------------------------------------------------------------------
// COPY

typedef struct {
	const copy_job_t *job;
	const rule_t     *rule;
	const char       *tail;   // written after the file at hand ("" but for their main config)
	byte             *buf;
} bring_t;

// Bytes done, to the page.
static void Progress(int gen, int64_t add)
{
	SDL_LockMutex(im_lock);
	if (gen == im.gen) im.done += add;
	SDL_UnlockMutex(im_lock);
}

// One of the counts moved.
static void Tally(int gen, int *field_in_im)
{
	SDL_LockMutex(im_lock);
	if (gen == im.gen) (*field_in_im)++;
	SDL_UnlockMutex(im_lock);
}

// Their config came in as the client's own: on with the reload (owed when the copy ends).
static void ConfigIn(int gen)
{
	SDL_LockMutex(im_lock);
	if (gen == im.gen) im.config_on = true;
	SDL_UnlockMutex(im_lock);
}

// src copied into dst whole (dst.tmp, then moved in), tail written after it
// ("": nothing), buf for its chunks: false when it couldn't be (or was
// cancelled, or dst came to be there meanwhile), nothing left of it.
static qbool CopyWhole(int gen, const char *src, const char *dst, const char *tail, byte *buf)
{
	char tmp[MAX_OSPATH];
	FILE *in, *out;
	size_t got;
	qbool ok = true;
	if (snprintf(tmp, sizeof(tmp), "%s.tmp", dst) >= (int)sizeof(tmp) || !(in = fopen(src, "rb"))) return false;
	if (!(out = fopen(tmp, "wb"))) {
		fclose(in);   // (only read)
		return false;
	}
	while (ok && (got = fread(buf, 1, IMPORT_CHUNK, in)) > 0) {
		ok = fwrite(buf, 1, got, out) == got && !SDL_AtomicGet(&im_cancel) && !QWL_Pool_Quitting();
		Progress(gen, (int64_t)got);
	}
	ok = ok && !ferror(in) && fwrite(tail, 1, strlen(tail), out) == strlen(tail) && QWL_Host_FlushFile(out);
	fclose(in);   // (only read)
	ok = fclose(out) == 0 && ok;
	if (ok && QWLI_MoveNew(tmp, dst)) return true;
	remove(tmp);   // (whatever's left of it: no half file stays)
	return false;
}

// src as dst, which isn't there: shared where the rule lets it and the disk
// can, else copied (b->tail after it). False when it couldn't be, nothing
// left of it.
static qbool Bring(const bring_t *b, const char *src, const char *dst, int64_t size)
{
	int gen = b->job->gen;
	if (b->rule->share && QWLI_Share(src, dst)) {
		Tally(gen, &im.linked);
		Progress(gen, size);
		return true;
	}
	if (!CopyWhole(gen, src, dst, b->tail, b->buf)) return false;
	Tally(gen, &im.copied);
	return true;
}

// Whether the file here is theirs already: its bytes, then b->tail, no more
// (b->buf: half each). A cancel ends it early, the answer then no matter.
static qbool SameBytes(const bring_t *b, const char *theirs, const char *here)
{
	const size_t half = IMPORT_CHUNK / 2, tail = strlen(b->tail);
	FILE *ft = fopen(theirs, "rb"), *fh = fopen(here, "rb");
	qbool same = ft && fh;
	size_t got = half;
	while (same && got == half && !SDL_AtomicGet(&im_cancel)) {
		got = fread(b->buf, 1, half, ft);
		same = !ferror(ft) && fread(b->buf + half, 1, got, fh) == got && !memcmp(b->buf, b->buf + half, got);
	}
	// (one byte more than the tail asked for: there mustn't be one)
	if (same && !SDL_AtomicGet(&im_cancel)) same = fread(b->buf, 1, tail + 1, fh) == tail && !ferror(fh) && !memcmp(b->buf, b->tail, tail);
	if (ft) fclose(ft);   // (only read, both)
	if (fh) fclose(fh);
	return same;
}

// Where path, a file in the game folder, goes out of the way: its own place
// under the copy's folder, that place's folders made. Into (to, n); false
// when it can't be.
static qbool AsidePath(const copy_job_t *job, const char *path, char *to, size_t n)
{
	return snprintf(to, n, "%s/%s%s", job->to, job->aside, path + strlen(job->to)) < (int)n && QWLI_MakeParents(to);
}

// The pack at here to go out of the way at the reload, the one staged beside
// it ("": none) in its place. One waiting already: this copy's word stands.
// False when it can't be kept track of.
static qbool SwapLater(const copy_job_t *job, const char *here, const char *staged)
{
	char aside[MAX_OSPATH], dropped[MAX_OSPATH] = "";   // (an earlier copy's, staged and not wanted any more)
	swap_t *s;
	int i;
	if (!AsidePath(job, here, aside, sizeof(aside))) return false;
	SDL_LockMutex(im_lock);
	for (i = 0; i < im_nswaps && !SamePath(im_swaps[i].here, here); i++) {
	}
	if (i < IMPORT_SWAPS) {
		s = &im_swaps[i];
		if (i == im_nswaps) im_nswaps++;
		else if (!staged[0]) strlcpy(dropped, s->staged, sizeof(dropped));
		strlcpy(s->here, here, sizeof(s->here));
		strlcpy(s->aside, aside, sizeof(s->aside));
		strlcpy(s->staged, staged, sizeof(s->staged));
	}
	SDL_UnlockMutex(im_lock);
	if (dropped[0]) remove(dropped);
	if (i == IMPORT_SWAPS) QWL_TableFull("packs an import moves (IMPORT_SWAPS)", IMPORT_SWAPS);
	return i < IMPORT_SWAPS;
}

// Theirs (path) where another file is (dst), that one out of the way first,
// and back should theirs not come in. A pack: staged beside it.
static qbool BringOver(const bring_t *b, const char *path, const char *dst, int64_t size)
{
	char other[MAX_OSPATH];
	if (b->rule->kind == QWL_IMPORT_PACKS) {
		if (snprintf(other, sizeof(other), "%s" IMPORT_STAGED, dst) >= (int)sizeof(other)) return false;
		remove(other);   // (an earlier copy's: this one's instead)
		if (!Bring(b, path, other, size)) return false;
		if (SwapLater(b->job, dst, other)) return true;
		remove(other);
		return false;
	}
	if (!AsidePath(b->job, dst, other, sizeof(other)) || !QWLI_MoveNew(dst, other)) return false;
	if (Bring(b, path, dst, size)) {
		Tally(b->job->gen, &im.aside);
		return true;
	}
	QWLI_MoveNew(other, dst);   // (can't be: it's whole where it went, under before_import)
	return false;
}

static qbool Bring_File(void *ctx, const char *path, const char *rel, int64_t size)
{
	bring_t *b = (bring_t *)ctx;
	char dst[MAX_OSPATH];
	int gen = b->job->gen;
	qbool there;

	want_t w = Want(b->rule, rel);
	if (SDL_AtomicGet(&im_cancel) || QWL_Pool_Quitting()) return false;
	if (w == WANT_OURS) Tally(gen, &im.skipped);
	if (w != WANT_YES) return true;
	if (!Destination(b->job, b->rule, rel, dst, sizeof(dst)) || !QWLI_MakeParents(dst)) {
		Tally(gen, &im.failed);
		return true;
	}
	b->tail = MainConfig(b->rule, rel) ? b->job->execs : "";
	there = QWLI_Exists(dst);   // (anything there, readable or not)
	if (there && (!b->job->replace || b->rule->kind == QWL_IMPORT_GAME || SameBytes(b, path, dst))) {   // (a pak0 is a pak0)
		Tally(gen, &im.kept);
		Progress(gen, size);
		return true;
	}
	if (there ? !BringOver(b, path, dst, size) : !Bring(b, path, dst, size)) {
		Tally(gen, &im.failed);
		return true;
	}
	if (MainConfig(b->rule, rel) && !b->job->config_here) ConfigIn(gen);
	return true;
}

// How the game looks and sounds: the kinds another Quake's files left here would hide theirs in.
static qbool IsLook(qwl_import_kind_t k)
{
	return k == QWL_IMPORT_SKINS || k == QWL_IMPORT_TEXTURES || k == QWL_IMPORT_MODELS || k == QWL_IMPORT_SOUNDS || k == QWL_IMPORT_HUD;
}

// A file here that their install hasn't got: out of the way (one of ours stays).
static qbool Clear_File(void *ctx, const char *path, const char *rel, int64_t size)
{
	const bring_t *b = (const bring_t *)ctx;
	char theirs[MAX_OSPATH], to[MAX_OSPATH];
	int gen = b->job->gen;
	(void)size;
	if (SDL_AtomicGet(&im_cancel) || QWL_Pool_Quitting()) return false;
	if (Want(b->rule, rel) != WANT_YES) return true;
	if (snprintf(to, sizeof(to), "%s/%s", b->rule->dir, rel) >= (int)sizeof(to)) return true;
	if (QWLI_Resolve(b->job->from, to, theirs, sizeof(theirs))) return true;   // theirs too
	if (b->rule->kind == QWL_IMPORT_PACKS) {
		if (!SwapLater(b->job, path, "")) Tally(gen, &im.failed);
	}
	else if (AsidePath(b->job, path, to, sizeof(to)) && QWLI_MoveNew(path, to)) Tally(gen, &im.aside);
	else Tally(gen, &im.failed);
	return true;
}

// Theirs in: what's still here of another Quake's that would hide them moved
// out of the way, in each look they brought some of (what the game only
// reads: never locs). The packs go when packs were picked and any look came;
// id1's stay, they hold maps.
static void ClearTheWay(bring_t *b)
{
	const copy_job_t *job = b->job;
	char dir[MAX_OSPATH];
	qbool looks = false;
	int i;
	for (i = 0; i < QWL_IMPORT_KINDS; i++) looks |= IsLook((qwl_import_kind_t)i) && job->want[i] && job->has[i];
	for (i = 0; i < NUM_RULES && !SDL_AtomicGet(&im_cancel) && !QWL_Pool_Quitting(); i++) {
		const rule_t *r = &rules[i];
		qbool packs = r->kind == QWL_IMPORT_PACKS && looks && strcmp(r->dir, "id1") != 0;
		if (!job->want[r->kind] || !(packs || (IsLook(r->kind) && r->share && job->has[r->kind]))) continue;
		if (!QWLI_Resolve(job->to, r->dir, dir, sizeof(dir)) || !QWLI_IsDir(dir)) continue;
		b->rule = r;
		QWLI_Walk(dir, r->deep, Clear_File, b);
	}
}

// The script their game finds as rel (looked for in its folders, in its
// order; dir: in that one only, NULL: all) read into buf (IMPORT_CHUNK of
// room, a longer one's rest passed over): its length, 0 when it can't be.
static size_t ReadScript(const copy_job_t *job, const char *dir, const char *rel, byte *buf)
{
	static const char *const dirs[] = { "qw", "ezquake", "id1" };
	char game[MAX_QPATH * 2], path[MAX_OSPATH];
	size_t len = 0, i;
	FILE *f = NULL;
	for (i = 0; i < sizeof(dirs) / sizeof(dirs[0]) && !f; i++) {
		if (dir && i) break;
		if (snprintf(game, sizeof(game), "%s/%s", dir ? dir : dirs[i], rel) >= (int)sizeof(game)) continue;
		if (QWLI_Resolve(job->from, game, path, sizeof(path))) f = fopen(path, "rb");
	}
	if (!f) return 0;
	len = fread(buf, 1, IMPORT_CHUNK, f);
	fclose(f);   // (only read)
	return len;
}

// Whether their config file has a config loaded, itself or by one it runs
// (nested: how deep it is, past IMPORT_NESTED taken for one). One not found
// (in a pack) doesn't.
static qbool StartsOver(const copy_job_t *job, const char *file, byte *buf, int nested)
{
	char files[IMPORT_EXECS][MAX_QPATH];
	size_t len;
	int i, n;
	if (nested > IMPORT_NESTED) return true;
	len = ReadScript(job, NULL, file, buf);
	if (QWLI_ScriptStartsOver((const char *)buf, len)) return true;
	n = QWLI_ScriptExecs((const char *)buf, len, files, IMPORT_EXECS);
	if (n > IMPORT_EXECS) return true;   // (more than are looked into)
	for (i = 0; i < n && !StartsOver(job, files[i], buf, nested + 1); i++) {
	}
	return i < n;
}

// n configs (as QWLI_ScriptExecs counts them) run at the end of job->execs,
// but one that'd have the config brought loaded again, and again. buf: for
// looking into them.
static void AddExecs(copy_job_t *job, char (*files)[MAX_QPATH], int n, byte *buf)
{
	int i;
	if (n > IMPORT_EXECS) QWL_TableFull("configs an old start runs (IMPORT_EXECS)", IMPORT_EXECS);
	for (i = 0; i < n && i < IMPORT_EXECS; i++) {
		if (StartsOver(job, files[i], buf, 0)) continue;
		if (!job->execs[0]) strlcpy(job->execs, IMPORT_EXECS_HEAD, sizeof(job->execs));
		strlcat(job->execs, "exec \"", sizeof(job->execs));
		strlcat(job->execs, files[i], sizeof(job->execs));
		strlcat(job->execs, "\"\n", sizeof(job->execs));
	}
}

// What their Quake ran once its config was on, in its order: the configs of
// its autoexec.cfg, then of the config's cl_onload.
static void StartExecs(copy_job_t *job, byte *buf)
{
	char files[IMPORT_EXECS][MAX_QPATH];
	size_t len = ReadScript(job, NULL, IMPORT_AUTOEXEC, buf);
	int n = QWLI_ScriptExecs((const char *)buf, len, files, IMPORT_EXECS);
	AddExecs(job, files, n, buf);
	len = ReadScript(job, IMPORT_CONFIG_DIR, IMPORT_CONFIG, buf);
	n = QWLI_OnloadExecs((const char *)buf, len, files, IMPORT_EXECS);
	AddExecs(job, files, n, buf);
}

static int Copy_Job(void *p)
{
	copy_job_t *job = (copy_job_t *)p;
	char dir[MAX_OSPATH];
	bring_t b;
	int i;

	b.job = job;
	b.tail = "";
	if (!(b.buf = (byte *)malloc(IMPORT_CHUNK))) {
		End(job->gen, QWL_IMPORT_FAILED, "Out of memory copying your Quake.");
		free(job);
		return 0;
	}
	StartExecs(job, b.buf);
	for (i = 0; i < NUM_RULES && !SDL_AtomicGet(&im_cancel) && !QWL_Pool_Quitting(); i++) {
		if (!job->want[rules[i].kind] || !QWLI_Resolve(job->from, rules[i].dir, dir, sizeof(dir)) || !QWLI_IsDir(dir)) continue;
		b.rule = &rules[i];
		QWLI_Walk(dir, rules[i].deep, Bring_File, &b);
	}
	if (job->replace) ClearTheWay(&b);
	free(b.buf);
	SDL_LockMutex(im_lock);
	if (job->gen == im.gen) {   // (cancelled too: what was copied is in)
		im_reload = true;
		im_config = im_config || im.config_on;   // (an earlier copy's, its reload not run yet, kept)
	}
	SDL_UnlockMutex(im_lock);
	End(job->gen, SDL_AtomicGet(&im_cancel) ? QWL_IMPORT_SCANNED : QWL_IMPORT_DONE, NULL);
	free(job);
	return 0;
}

qbool QWL_Import_Copy(const qbool want[QWL_IMPORT_KINDS], qbool replace)
{
	copy_job_t *job;
	int gen, i;
	int64_t total = 0;
	time_t now = time(NULL);
	struct tm *tm;
	if (!(job = (copy_job_t *)calloc(1, sizeof(*job)))) return false;
	// qwl-check: allow localtime ; the engine's side (LocalTm is the screen's): main thread, NULL checked
	if (!(tm = localtime(&now)) || !strftime(job->aside, sizeof(job->aside), IMPORT_ASIDE, tm)) {
		strlcpy(job->aside, IMPORT_ASIDE_ANY, sizeof(job->aside));
	}
	if (!Begin(QWL_IMPORT_COPYING, &gen)) {
		free(job);
		return false;
	}
	SDL_LockMutex(im_lock);
	strlcpy(job->from, im.picked, sizeof(job->from));
	for (i = 0; i < QWL_IMPORT_KINDS; i++) {
		job->want[i] = i == QWL_IMPORT_GAME || want[i];   // (the paks always)
		job->has[i] = im.files[i] > 0;
		if (job->want[i]) total += im.bytes[i];
	}
	im.total = total;
	im.done = 0;
	im.copied = im.linked = im.kept = im.skipped = im.failed = im.aside = 0;
	strlcpy(im.aside_dir, job->aside, sizeof(im.aside_dir));
	im.config_on = false;
	SDL_UnlockMutex(im_lock);
	job->gen = gen;
	job->replace = replace;
	strlcpy(job->to, com_basedir, sizeof(job->to));
	Cfg_GetConfigPath(job->config, sizeof(job->config), IMPORT_CONFIG);
	job->config_here = QWLI_Exists(job->config);
	if (!job->from[0] || !QWL_Jobs_Run(Copy_Job, job)) {
		free(job);
		NotQueued(gen);
		return false;
	}
	return true;
}

// The packs waiting to move, moved: the one here out of the way, theirs in its
// place (the one here back should that fail). The game holds its packs open,
// so they're let go of first; the caller loads them again. Main thread.
static void SwapPacks(void)
{
	static swap_t now[IMPORT_SWAPS];   // (large: not on the stack)
	int n, i, moved = 0, failed = 0;
	SDL_LockMutex(im_lock);
	n = im_nswaps;
	im_nswaps = 0;
	memcpy(now, im_swaps, (size_t)n * sizeof(now[0]));
	SDL_UnlockMutex(im_lock);
	if (!n) return;
	FS_UnloadPackFiles();
	for (i = 0; i < n; i++) {
		const swap_t *s = &now[i];
		qbool gone = QWLI_MoveNew(s->here, s->aside);
		if (gone && (!s->staged[0] || QWLI_MoveNew(s->staged, s->here))) {
			moved++;
			continue;
		}
		if (gone) QWLI_MoveNew(s->aside, s->here);   // (can't be: it's whole where it went)
		if (s->staged[0]) remove(s->staged);
		Com_Printf("&cf00qwl&r: import: couldn't move %s: what it holds still hides yours\n", s->here);
		failed++;
	}
	SDL_LockMutex(im_lock);
	im.aside += moved;
	im.failed += failed;
	SDL_UnlockMutex(im_lock);
}

void QWL_Import_Frame(void)
{
	qbool reload, config;
	if (!im_lock || cls.state != ca_disconnected) return;   // (in a game: a reload reconnects it; after it, then)
	SDL_LockMutex(im_lock);
	reload = im_reload && !im_busy;   // (a copy under way stages packs beside these: after it, then)
	config = im_config;
	if (reload) im_reload = im_config = false;
	SDL_UnlockMutex(im_lock);
	if (!reload) return;
	SwapPacks();
	FS_ReloadPackFiles();   // their paks and packs in, then what's drawn from them loaded again
	if (config && QWL_Config_LoadNow(IMPORT_CONFIG)) return;   // (their config on, the client's own now: its restart)
	Cbuf_AddText("vid_restart\n");   // (textures, skins, the charset)
}

// (Each folder looked into for its Quake, on the main thread: a browse's one
// click, a local disk's few opens a folder. Not at the top: a drive or a
// mount there may be one that's gone, and would hold the frame.)
int QWL_Import_List(const char *dir, qwl_import_dir_t *out, int max)
{
	int n = QWLI_ListDirs(dir, out, max), i;
	qbool top = !dir[0] || !strcmp(dir, "/");
	for (i = 0; i < n; i++) out[i].quake = !top && IsQuake(out[i].path);
	return n;
}

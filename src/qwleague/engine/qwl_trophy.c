/*
QWLeague: the trophies tournaments give — see qwl_trophy.h.

An admin adds a trophy on the site, where the browser makes the very files the
client draws (an .md3 and its maps, or a flat one's PNG), so a new trophy needs
no new client. A relic's row in the API names its trophy's files with their
sizes and SHA-256s (qwl_api_players.c checks the row); a job on the long jobs'
pool fetches those that aren't here from /api/trophies/<id>/, and each is put
in place only once its hash is the row's. A file already here is hashed again
the first time a session asks for it. They're kept in the game folder, one
folder a trophy, named by its key, where qwl_pack.c finds them by the names
QWL_Trophy_Art gives. A trophy's files never change: a new model is a new
trophy, with a key of its own.

Several maps of 2048 a trophy are a lot of the GPU's memory, so only the
TROPHY_HELD asked for last keep their textures (QWL_Model3D_Drop).
*/

#include "quakedef.h"
#include "r_texture.h"
#include "qwl_trophy.h"
#include "qwl_download.h"
#include "qwl_host.h"
#include "qwl_model3d.h"
#include "qwl_pack.h"
#include "qwl_pool.h"
#include "qwl_sha256.h"

#include <SDL_mutex.h>

#define TROPHY_MAX     48     // different ones a session (QWLM_MODELS has room for them)
#define TROPHY_HELD    8      // models with their textures loaded: a room draws five at once
#define TROPHY_RETRY   60.0   // seconds after a failure before it's tried again

typedef struct {
	qwl_trophy_t       t;
	qwl_trophy_state_t state;       // guarded by mutex
	char               error[160];  // guarded by mutex: why it failed, till it's said
	double             failed_at;   // when that was said (Sys_DoubleTime)
	unsigned           asked;       // the last ask of it (asks)
	qbool              held;        // its textures are loaded, or on their way
} trophy_t;

static SDL_mutex *mutex;                  // made by QWL_Trophy_Init; NULL: it couldn't be, and nothing's fetched
static trophy_t   trophies[TROPHY_MAX];   // an entry never moves: a job keeps its index
static int        num_trophies;
static unsigned   asks;                   // asks so far: which was the latest

void QWL_Trophy_Init(void)
{
	if (!(mutex = SDL_CreateMutex())) Com_Printf("qwl trophies: no lock (%s)\n", SDL_GetError());
}

void QWL_Trophy_Art(const qwl_trophy_t *t, char *dst, size_t n)
{
	if (t->kind == QWL_TROPHY_MODEL) snprintf(dst, n, QWL_PACK_TROPHY_MODELS "%s/trophy.md3", t->key);
	else snprintf(dst, n, "trophies/%s/still", t->key);   // (gfx/qwl/<this>.png: QWL_PACK_TROPHY_PICS)
}

// Entry e's state and why it failed ("": not), under the lock (a job runs only
// with one). Either thread.
static void SetState(trophy_t *e, qwl_trophy_state_t state, const char *why)
{
	if (mutex) SDL_LockMutex(mutex);
	e->state = state;
	strlcpy(e->error, why, sizeof(e->error));
	if (mutex) SDL_UnlockMutex(mutex);
}

// ---------------------------------------------------------------------------
// fetching, on a worker

typedef struct {
	int          index;   // in trophies
	qwl_trophy_t t;       // its own copy: the job never reads the entry's
	char         base[256];
} trophy_job_t;

// Whether the file at path has the size and hash f gives.
static qbool Holds(const char *path, const qwl_trophy_file_t *f)
{
	char got[65];
	return QWL_Sha256_File(path, f->bytes, got) == f->bytes && !strcmp(got, f->sha256);
}

// File f of job's trophy in place, fetched if it isn't: false, why in
// (why, whyn), when it couldn't be.
static qbool FetchFile(const trophy_job_t *job, const qwl_trophy_file_t *f, char *why, size_t whyn)
{
	const char *folder = job->t.kind == QWL_TROPHY_MODEL ? QWL_PACK_TROPHY_MODELS : QWL_PACK_TROPHY_PICS;
	char name[MAX_QPATH], path[MAX_OSPATH], fresh[MAX_OSPATH], url[384], detail[96];
	qwl_dl_result_t res;
	long status;
	qwl_dl_t dl;

	if (snprintf(name, sizeof(name), "%s%s/%s", folder, job->t.key, f->name) >= (int)sizeof(name)
	    || !QWL_Pack_FetchedPath(name, path, sizeof(path))
	    || snprintf(fresh, sizeof(fresh), "%s.new", path) >= (int)sizeof(fresh)
	    || snprintf(url, sizeof(url), "%s/api/trophies/%d/%s", job->base, job->t.id, f->name) >= (int)sizeof(url)) {
		snprintf(why, whyn, "%s: its path is too long here", f->name);
		return false;
	}
	if (Holds(path, f)) return true;
	FS_CreatePath(fresh);   // its folders (fs.c's: plain mkdirs, nothing of the engine's state)
	memset(&dl, 0, sizeof(dl));
	dl.url = url;
	dl.path = fresh;
	dl.max_bytes = f->bytes;
	dl.min_bytes = 1;
	if ((res = QWL_Download(&dl, &status, detail, sizeof(detail))) != QWL_DL_OK) {
		snprintf(why, whyn, "%s didn't download (%d, status %ld%s%s)", f->name, (int)res, status, detail[0] ? ", " : "", detail);
		return false;
	}
	if (Holds(fresh, f) && QWL_Host_ReplaceFile(fresh, path)) return true;
	remove(fresh);
	snprintf(why, whyn, "%s came wrong, or couldn't be put in place", f->name);
	return false;
}

static int Fetch_Job(void *p)
{
	trophy_job_t *job = (trophy_job_t *)p;
	trophy_t *e = &trophies[job->index];
	char why[160] = "";
	qbool ok = true;
	int i;
	for (i = 0; ok && i < job->t.count; i++) ok = FetchFile(job, &job->t.files[i], why, sizeof(why));
	SetState(e, ok ? QWL_TROPHY_READY : QWL_TROPHY_FAILED, why);
	free(job);
	return 0;
}

// ---------------------------------------------------------------------------
// asking, on the main thread

// Entry i's files on their way; FAILED when no job could be started.
static void Start(int i)
{
	trophy_t *e = &trophies[i];
	trophy_job_t *job = mutex ? (trophy_job_t *)malloc(sizeof(*job)) : NULL;   // (a worker's: malloc, c-standard §9)
	e->failed_at = 0;
	SetState(e, QWL_TROPHY_FETCHING, "");
	if (!job) {
		SetState(e, QWL_TROPHY_FAILED, mutex ? "no memory for its job" : "no lock: nothing's fetched");
		return;
	}
	job->index = i;
	job->t = e->t;
	if (strlcpy(job->base, QWL_API_Base(), sizeof(job->base)) >= sizeof(job->base)) {   // (cut, it'd be another address)
		free(job);
		SetState(e, QWL_TROPHY_FAILED, "the API's address is too long");
		return;
	}
	if (QWL_Jobs_Run(Fetch_Job, job)) return;
	free(job);
	SetState(e, QWL_TROPHY_FAILED, "no job could be started");
}

// Trophy t's entry, made (and its fetch started) the first time; -1 when
// there's no room.
static int Entry(const qwl_trophy_t *t)
{
	int i;
	for (i = 0; i < num_trophies; i++) if (!strcmp(trophies[i].t.key, t->key)) return i;
	if (num_trophies == TROPHY_MAX) {
		QWL_TableFull("trophies (TROPHY_MAX)", TROPHY_MAX);
		return -1;
	}
	i = num_trophies++;
	trophies[i].t = *t;
	Start(i);
	return i;
}

// e's textures may load: with TROPHY_HELD held already, the one asked for
// longest ago lets its go.
static void Hold(trophy_t *e)
{
	char art[MAX_QPATH];
	trophy_t *oldest = NULL;
	int i, held = 0;
	if (e->held || e->t.kind != QWL_TROPHY_MODEL) return;
	e->held = true;
	for (i = 0; i < num_trophies; i++) {
		trophy_t *o = &trophies[i];
		if (!o->held) continue;
		held++;
		if (o != e && (!oldest || o->asked < oldest->asked)) oldest = o;
	}
	if (held <= TROPHY_HELD || !oldest) return;
	QWL_Trophy_Art(&oldest->t, art, sizeof(art));
	QWL_Model3D_Drop(art);
	oldest->held = false;
}

qwl_trophy_state_t QWL_Trophy_Ask(const qwl_trophy_t *t)
{
	char error[160] = "";
	qwl_trophy_state_t state;
	int i;
	trophy_t *e;

	if (t->kind == QWL_TROPHY_NONE || (i = Entry(t)) < 0) return QWL_TROPHY_FAILED;
	e = &trophies[i];
	e->asked = ++asks;
	if (mutex) SDL_LockMutex(mutex);
	state = e->state;
	if (state == QWL_TROPHY_FAILED && e->error[0]) {
		strlcpy(error, e->error, sizeof(error));
		e->error[0] = '\0';
	}
	if (mutex) SDL_UnlockMutex(mutex);
	if (error[0]) {
		Com_Printf("&cf00qwl trophy&r %d: %s\n", t->id, error);
		e->failed_at = Sys_DoubleTime();
	}
	switch (state) {
	case QWL_TROPHY_FETCHING: break;
	case QWL_TROPHY_READY:    Hold(e); break;
	case QWL_TROPHY_FAILED:
		if (Sys_DoubleTime() - e->failed_at > TROPHY_RETRY) Start(i);
		break;
	}
	return state;
}

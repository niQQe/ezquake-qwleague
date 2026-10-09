/*
QWLeague UI pictures decoded off the main thread — see qwl_picload.h.

The screens' big art (hero layers, posters, banners, covers, map thumbnails)
used to be read and decoded the first time it was drawn, on the main thread:
a page opening for the first time stalled for the frames that took. Now
qwl_ui.c asks for it here; one worker decodes the PNGs (R_DecodeUIPic: an OS
file, no search paths) and the UI uploads a few finished ones per frame, so
nothing waits on a disk or a decoder.
*/

#include "quakedef.h"
#include "r_texture.h"
#include "qwl_picload.h"

#include <SDL_mutex.h>
#include <SDL_thread.h>

#define PL_QUEUE 512

typedef struct { char name[64]; byte *data; int w, h; qbool alpha; } pl_done_t;

static SDL_mutex *mx;
static SDL_cond  *cv;
static char       queue[PL_QUEUE][64];      // waiting, oldest first
static int        q_head, q_count;
static char       busy_name[64];            // being decoded now
static pl_done_t  done[PL_QUEUE];
static int        d_head, d_count;
static qbool      started;

static qbool Known(const char *name)
{
	int i;
	if (!strcmp(busy_name, name)) return true;
	for (i = 0; i < q_count; i++) if (!strcmp(queue[(q_head + i) % PL_QUEUE], name)) return true;
	for (i = 0; i < d_count; i++) if (!strcmp(done[(d_head + i) % PL_QUEUE].name, name)) return true;
	return false;
}

static int Worker(void *unused)
{
	(void)unused;
	SDL_LockMutex(mx);
	for (;;) {
		char name[64];
		byte *data;
		int w = 0, h = 0;
		qbool alpha = false;
		while (!q_count) SDL_CondWait(cv, mx);
		strlcpy(name, queue[q_head], sizeof(name));
		q_head = (q_head + 1) % PL_QUEUE;
		q_count--;
		strlcpy(busy_name, name, sizeof(busy_name));
		SDL_UnlockMutex(mx);

		data = R_DecodeUIPic(name, &w, &h, &alpha);

		SDL_LockMutex(mx);
		busy_name[0] = '\0';
		if (d_count < PL_QUEUE) {
			pl_done_t *d = &done[(d_head + d_count) % PL_QUEUE];
			strlcpy(d->name, name, sizeof(d->name));
			d->data = data; d->w = w; d->h = h; d->alpha = alpha;
			d_count++;
		}
		else if (data) Q_free(data);
	}
	return 0;
}

void QWL_PicLoad_Request(const char *name)
{
	if (!started) {
		SDL_Thread *t;
		mx = SDL_CreateMutex();
		cv = SDL_CreateCond();
		started = true;
		if ((t = SDL_CreateThread(Worker, "QWLeague pictures", NULL)) != NULL) SDL_DetachThread(t);
	}
	SDL_LockMutex(mx);
	if (q_count < PL_QUEUE && !Known(name)) {
		strlcpy(queue[(q_head + q_count) % PL_QUEUE], name, sizeof(queue[0]));
		q_count++;
		SDL_CondSignal(cv);
	}
	SDL_UnlockMutex(mx);
}

qbool QWL_PicLoad_Take(char *name, size_t n, byte **data, int *w, int *h, qbool *alpha)
{
	qbool got = false;
	if (!started) return false;
	SDL_LockMutex(mx);
	if (d_count) {
		pl_done_t *d = &done[d_head];
		strlcpy(name, d->name, n);
		*data = d->data; *w = d->w; *h = d->h; *alpha = d->alpha;
		d_head = (d_head + 1) % PL_QUEUE;
		d_count--;
		got = true;
	}
	SDL_UnlockMutex(mx);
	return got;
}

qbool QWL_PicLoad_Idle(void)
{
	qbool idle;
	if (!started) return true;
	SDL_LockMutex(mx);
	idle = !q_count && !busy_name[0] && !d_count;
	SDL_UnlockMutex(mx);
	return idle;
}

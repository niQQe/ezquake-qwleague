/*
QWLeague pictures and model textures loaded off the main thread — see
qwl_picload.h.

The screens' art and the 3D models' textures used to be read, decoded and
uploaded the first time they were drawn, on the main thread: a page opening
for the first time stalled for as long as that took (the play page's
character, some 700 ms; a 4K animated cover, 120 ms of upload alone). Now
two workers decode the PNGs (R_DecodeUIPic / R_DecodeImageFile: our own art,
read through qwl_pack.c, never the engine's search paths), what's wanted on
screen ahead of what's only prefetched, and the main thread streams each into
its texture a band of rows at a time within
a per-frame budget (R_StreamTextureBegin / End), so no frame waits on a disk,
a decoder or a whole upload. With no worker (none could start), the main
thread decodes one a frame itself: slower, but the queue still drains.
*/

#include "quakedef.h"
#include "qwl_host.h"
#include "r_texture.h"
#include "r_renderer.h"
#include "qwl_picload.h"
#include "qwl_model3d.h"

#include <SDL_mutex.h>
#include <SDL_thread.h>

#define PL_QUEUE    512
#define PL_WORKERS  2
#define PL_BACKLOG  ((size_t)384 << 20)   // decoded bytes waiting for the GPU at most: past it the workers wait
#define PL_BAND     (1 << 20)             // pixels handed to the driver at a time (4 MB, about a millisecond)

typedef struct { qwl_pic_kind_t kind; int mode; char name[MAX_QPATH]; } pl_item_t;
typedef struct { pl_item_t item; byte *data; int w, h; qbool alpha; } pl_decoded_t;
typedef struct { char name[MAX_QPATH]; mpic_t pic; int restart; } pl_done_t;

// shared with the workers, under mx
static SDL_mutex   *mx;
static SDL_cond    *cv;                        // work queued, or room in the backlog
static pl_item_t    soon[PL_QUEUE], later[PL_QUEUE];   // waiting: wanted now, prefetched
static int          n_soon, n_later;
static pl_item_t    busy[PL_WORKERS];          // being decoded (name "" when idle)
static pl_decoded_t decoded[PL_QUEUE];         // waiting for the GPU, oldest first
static int          d_head, d_count;
static size_t       d_bytes;
static qbool        started;
static int          workers;                   // running (0: Pump decodes on the main thread)

// the main thread's
static struct { pl_decoded_t pic; texture_ref tex; int y, restart; qbool on; } up;   // being uploaded
static pl_done_t    done[PL_QUEUE];            // UI pictures in, for QWL_PicLoad_Take
static int          f_head, f_count;

static qbool Same(const pl_item_t *a, qwl_pic_kind_t kind, const char *name)
{
	return a->kind == kind && !strcmp(a->name, name);
}

static int Find(const pl_item_t *list, int n, qwl_pic_kind_t kind, const char *name)
{
	int i;
	for (i = 0; i < n; i++) if (Same(&list[i], kind, name)) return i;
	return -1;
}

// On its way (under mx): queued, decoding, decoded, uploading or in and not
// yet taken (unless a vid_restart dropped it since).
static qbool Known(qwl_pic_kind_t kind, const char *name)
{
	int i;
	if (Find(soon, n_soon, kind, name) >= 0 || Find(later, n_later, kind, name) >= 0) return true;
	if (Find(busy, PL_WORKERS, kind, name) >= 0) return true;
	for (i = 0; i < d_count; i++) if (Same(&decoded[(d_head + i) % PL_QUEUE].item, kind, name)) return true;
	if (up.on && Same(&up.pic.item, kind, name)) return true;
	for (i = 0; i < f_count; i++) {
		const pl_done_t *d = &done[(f_head + i) % PL_QUEUE];
		if (kind == QWL_PIC_UI && d->restart == vid_restart_count && !strcmp(d->name, name)) return true;
	}
	return false;
}

// The next waiting item into *it (under mx; one is waiting): wanted now first.
static void Take_Next(pl_item_t *it)
{
	if (n_soon) { *it = soon[0]; memmove(soon, soon + 1, --n_soon * sizeof(soon[0])); }
	else        { *it = later[0]; memmove(later, later + 1, --n_later * sizeof(later[0])); }
}

static byte *Decode(const pl_item_t *it, int *w, int *h, qbool *alpha)
{
	return it->kind == QWL_PIC_UI ? R_DecodeUIPic(it->name, w, h, alpha) : R_DecodeImageFile(it->name, w, h, alpha);
}

// Decoded, into the GPU's queue (under mx; there's room).
static void Push_Decoded(const pl_item_t *it, byte *data, int w, int h, qbool alpha)
{
	pl_decoded_t *d = &decoded[(d_head + d_count++) % PL_QUEUE];
	d->item = *it;
	d->data = data; d->w = w; d->h = h; d->alpha = alpha;
	if (data) d_bytes += (size_t)w * h * 4;
}

static int Worker(void *arg)
{
	pl_item_t *mine = arg;
	SDL_LockMutex(mx);
	for (;;) {
		byte *data;
		int w = 0, h = 0;
		qbool alpha = false;
		while ((!n_soon && !n_later) || d_bytes > PL_BACKLOG || d_count >= PL_QUEUE) SDL_CondWait(cv, mx);
		Take_Next(mine);
		SDL_UnlockMutex(mx);

		data = Decode(mine, &w, &h, &alpha);

		SDL_LockMutex(mx);
		while (d_count >= PL_QUEUE) SDL_CondWait(cv, mx);   // the other worker filled it meanwhile
		Push_Decoded(mine, data, w, h, alpha);
		mine->name[0] = '\0';
	}
	return 0;
}

// No worker: one picture decoded here (main thread, nothing else touches the
// queues then).
static void Decode_Here(void)
{
	pl_item_t it;
	byte *data;
	int w = 0, h = 0;
	qbool alpha = false;
	// qwl-check: allow table ; back-pressure: the decoded wait for room, nothing's dropped
	if ((!n_soon && !n_later) || d_count >= PL_QUEUE) return;
	Take_Next(&it);
	data = Decode(&it, &w, &h, &alpha);
	Push_Decoded(&it, data, w, h, alpha);
}

void QWL_PicLoad_Start(void)
{
	int i;
	if (started) return;
	started = true;
	if (!(mx = SDL_CreateMutex()) || !(cv = SDL_CreateCond())) {
		Com_Printf("qwl pictures: no worker threads (%s): decoded on the main thread\n", SDL_GetError());
		return;
	}
	for (i = 0; i < PL_WORKERS; i++) {
		SDL_Thread *t = SDL_CreateThread(Worker, "QWLeague pictures", &busy[i]);
		if (t) {
			SDL_DetachThread(t);
			workers++;
		}
		else Com_Printf("qwl pictures: no worker thread (%s)\n", SDL_GetError());
	}
	if (!workers) Com_Printf("qwl pictures: decoded on the main thread\n");
}

static qbool Enqueue(qwl_pic_kind_t kind, const char *name, int mode, qbool now)
{
	pl_item_t *list = now ? soon : later;
	int *n = now ? &n_soon : &n_later, i;
	qbool queued = true;
	QWL_PicLoad_Start();
	SDL_LockMutex(mx);
	if (now && (i = Find(later, n_later, kind, name)) >= 0) {
		// prefetched, still waiting: wanted now, so to the front
		memmove(later + i, later + i + 1, (--n_later - i) * sizeof(later[0]));
	}
	else if (Known(kind, name)) {
		SDL_UnlockMutex(mx);
		return true;
	}
	if (*n < PL_QUEUE) {
		list[*n].kind = kind;
		list[*n].mode = mode;
		strlcpy(list[*n].name, name, sizeof(list[*n].name));
		(*n)++;
		SDL_CondSignal(cv);
	}
	else queued = false;
	SDL_UnlockMutex(mx);
	if (!queued) QWL_TableFull(now ? "picture requests (PL_QUEUE)" : "picture prefetches (PL_QUEUE)", PL_QUEUE);
	return queued;
}

qbool QWL_PicLoad_Request(qwl_pic_kind_t kind, const char *name, int mode)  { return Enqueue(kind, name, mode, true); }
qbool QWL_PicLoad_Prefetch(qwl_pic_kind_t kind, const char *name, int mode) { return Enqueue(kind, name, mode, false); }

// A picture in (pic->texnum invalid: it couldn't be read): a model texture
// goes home, a UI picture waits to be taken (Upload_Next keeps room for it).
static void Deliver(const pl_item_t *item, const mpic_t *pic)
{
	if (item->kind == QWL_PIC_FILE) {
		QWL_Model3D_TextureIn(item->name, pic->texnum);
	}
	else {
		pl_done_t *d = &done[(f_head + f_count++) % PL_QUEUE];
		strlcpy(d->name, item->name, sizeof(d->name));
		d->pic = *pic;
		d->restart = vid_restart_count;
	}
}

// Done with what was uploading: its pixels freed, nothing on the way.
static void Upload_Clear(void)
{
	Q_free(up.pic.data);
	memset(&up, 0, sizeof(up));
}

// up.tex: storage for what's uploading, to stream into; false when it can't
// be streamed (R_StreamTextureBegin).
static qbool Upload_Storage(void)
{
	const pl_decoded_t *p = &up.pic;
	up.restart = vid_restart_count;
	up.y = 0;
	up.tex = p->item.kind == QWL_PIC_UI ? R_StreamUIPicBegin(p->item.name, p->w, p->h, p->alpha)
	                                    : R_StreamTextureBegin(p->item.name, p->w, p->h, p->item.mode);
	return R_TextureReferenceIsValid(up.tex);
}

// The next decoded picture: storage to stream it into, a band a frame; if it
// can't be streamed, uploaded whole now; if it couldn't be read, delivered as
// such. False when there's nothing to start (or no room for its result).
static qbool Upload_Next(void)
{
	const pl_decoded_t *p = &up.pic;
	mpic_t pic;

	// qwl-check: allow table ; back-pressure: the next upload waits for room, nothing's dropped
	if (f_count >= PL_QUEUE) return false;   // the UI hasn't taken what's in: room first
	SDL_LockMutex(mx);
	if (!d_count) {
		SDL_UnlockMutex(mx);
		return false;
	}
	up.pic = decoded[d_head];
	d_head = (d_head + 1) % PL_QUEUE;
	d_count--;
	if (up.pic.data) d_bytes -= (size_t)up.pic.w * up.pic.h * 4;
	SDL_CondBroadcast(cv);   // room for the workers
	SDL_UnlockMutex(mx);

	if (p->data && Upload_Storage()) {
		up.on = true;
		return true;
	}
	memset(&pic, 0, sizeof(pic));
	if (p->data && p->item.kind == QWL_PIC_UI) {
		const mpic_t *whole = R_UploadUIPicPixels(p->item.name, p->data, p->w, p->h, p->alpha);
		if (whole) pic = *whole;
	}
	else if (p->data) {
		pic.texnum = R_LoadTexturePixels(p->data, p->item.name, p->w, p->h, p->item.mode);
	}
	Deliver(&p->item, &pic);
	Upload_Clear();
	return true;
}

// A band of rows; the last finishes the texture and delivers it.
static void Upload_Band(void)
{
	const pl_decoded_t *p = &up.pic;
	int n;
	mpic_t pic;

	if (up.restart != vid_restart_count && !Upload_Storage()) {   // a vid_restart dropped it: over again
		memset(&pic, 0, sizeof(pic));
		Deliver(&p->item, &pic);
		Upload_Clear();
		return;
	}
	n = min(max(1, PL_BAND / p->w), p->h - up.y);
	renderer.TextureReplaceSubImageRGBA(up.tex, 0, up.y, p->w, n, p->data + (size_t)up.y * p->w * 4);
	if ((up.y += n) < p->h) return;

	if (p->item.kind == QWL_PIC_UI) R_StreamUIPicEnd(up.tex);
	else R_StreamTextureEnd(up.tex, p->item.mode);
	memset(&pic, 0, sizeof(pic));
	pic.texnum = up.tex;
	pic.width = p->w;
	pic.height = p->h;
	pic.sh = pic.th = 1;
	Deliver(&p->item, &pic);
	Upload_Clear();
}

void QWL_PicLoad_Pump(double budget)
{
	double until = Sys_DoubleTime() + budget;
	if (!started) return;
	if (!workers) Decode_Here();
	do {
		if (up.on) Upload_Band();
		else if (!Upload_Next()) return;
	} while (Sys_DoubleTime() < until);
}

qbool QWL_PicLoad_Take(char *name, size_t n, mpic_t *pic)
{
	while (f_count) {
		pl_done_t *d = &done[f_head];
		f_head = (f_head + 1) % PL_QUEUE;
		f_count--;
		if (d->restart != vid_restart_count) continue;   // a vid_restart dropped its texture: asked for again
		strlcpy(name, d->name, n);
		*pic = d->pic;
		return true;
	}
	return false;
}

qbool QWL_PicLoad_Idle(void)
{
	qbool idle;
	int i;
	if (!started) return true;
	SDL_LockMutex(mx);
	idle = !n_soon && !n_later && !d_count;
	for (i = 0; i < PL_WORKERS; i++) if (busy[i].name[0]) idle = false;
	SDL_UnlockMutex(mx);
	return idle && !up.on && !f_count;
}

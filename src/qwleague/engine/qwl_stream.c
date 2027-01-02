/*
QWLeague UI animation streaming — see qwl_stream.h.

Animated covers and frames are played like video, from the website's own
AVIF files (gfx/qwl/stream/<name>.avif; streams.txt says each one's shape:
its aspect, cropped to it from the middle, and its corners' rounding).
Each stream has its own AV1 decoder (libavif over dav1d), worked by one
worker thread at a time: frames come out in order, a few ahead of what's
shown, round and round (the wrap back to the first a seek to its keyframe).
Each frame the main thread copies the newest one that's due into a single
texture per stream (and has the GPU rebuild its mipmaps), so a stream costs
one frame's worth of video memory, decoding never stalls a frame, and art
plays at full resolution. A stream's clock never runs more than a frame past
what's decoded: behind (a busy screen), it plays slower, never stops on one
frame chasing a playhead it can't catch.

Only names in the index take a stream; the rest (stills: most covers and
frames) cost a lookup and nothing else. Streams nobody has drawn for a
couple of seconds are closed; with the table full, a new one waits (its
still drawn) rather than putting out one that's on screen, so a busy screen
can't have them all restarting each other. Rounded corners
(covers) are applied as an alpha mask after decoding; everything is
premultiplied, like the engine's own 2D textures. Built without libavif
(QWL_HAVE_AVIF unset), or with no worker to decode, nothing streams: callers
draw the stills.

The same decoder reads our AVIF stills (QWL_Avif_Still): the release packs
its big pictures as AVIF, the picture loader's worker asks for them
(R_DecodeImageFile).
*/

#include "quakedef.h"
#include "qwl_host.h"
#include "image.h"
#include "vfs.h"
#include "r_texture.h"
#include "r_renderer.h"
#include "qwl_stream.h"
#include "qwl_pack.h"

#include <SDL_mutex.h>
#include <SDL_thread.h>
#ifdef QWL_HAVE_AVIF
#include <avif/avif.h>
#define QS_AVIF 1
#else
#define QS_AVIF 0                                // built without libavif: nothing streams
#endif

#define QS_MAX      24      // open streams: each its frames ahead and a texture (a cover ~8 MB, a frame ~1 MB)
#define QS_AHEAD    3       // decoded frames buffered per stream (a frame decodes in a few ms)
#define QS_WORKERS  3
#define QS_IDLE     2.0     // seconds undrawn before a stream closes
#define QS_HELD     0.25    // drawn this recently: on screen, never put out for a new one
#define QS_MASKS    8       // rounded-corner masks at once: one per (size, radius) in use
#define QS_OK       0       // qs_stream_t.broke: nothing to say...
#define QS_BROKE_OPEN -1    // ...its file wouldn't open (else: 1 + the frame that wouldn't decode)
#define QS_INDEX    "gfx/qwl/stream/streams.txt"   // name, aspect (w / h), corner radius (of the width): a line each
#define QS_INDEX_MAX 512    // names in it

typedef enum { SLOT_EMPTY, SLOT_DECODING, SLOT_READY, SLOT_UPLOADING } qs_slot_state_t;   // UPLOADING: the main thread has it, off the lock

typedef struct {
	int   frame;
	byte *rgba;
	qs_slot_state_t state;
} qs_slot_t;

typedef struct {
	qbool used, failed;
	int   broke;                     // where its file failed, for the console: QS_OK, QS_BROKE_OPEN or 1 + the frame
	int   gen;                       // bumped when the slot is reused
	char  name[64];
	float aspect, radius;            // from the index: cropped to this shape, its corners this round
	qbool parsed, busy;              // its file read (size, frames, timing); a worker has its decoder
	void *dec;                       // its decoder (avifDecoder), the busy worker's while it works
	int   frames, w, h, src_w, src_h, x0, y0;   // w x h: what's shown, cut from the decoded src_w x src_h at x0, y0
	float fps;
	const byte *mask;                // rounded-corner alpha (w*h, shared: one of masks[], a ref held), NULL = none
	double last_used;
	int   want;                      // the frame shown next (the decoding goes on from it)
	double clock;                    // frames played, counted on past the last (taken back a loop at a time)...
	double tick;                     // ...as of this time (curtime; -1: from when the main thread first sees it parsed)
	int   shown_n;                   // the frame in the texture, counted like clock (-1 = none yet)
	qs_slot_t slot[QS_AHEAD];
	texture_ref tex;
	mpic_t pic;
	int   shown;                     // frame in the texture, -1 = none yet
	int   restart_seen;
} qs_stream_t;

static qs_stream_t streams[QS_MAX];
static qs_stream_t none;               // what Open gives for a name that doesn't stream (now): unused, its still drawn
typedef struct { char name[64]; float aspect, radius; } qs_entry_t;
static qs_entry_t qs_index[QS_INDEX_MAX];
static int         qs_index_n = -1;    // -1: not read yet
static SDL_mutex  *mx;
static SDL_cond   *cv;
static qbool       started;
static qbool       working;            // the lock and a worker are there (else nothing streams)

// Rounded-corner masks, one per (size, radius), under mx: shared by the
// streams that use one, each holding a ref, as does a worker mid-frame with
// it; one nobody holds is freed when its room is wanted.
static struct { int w, h; float r; byte *m; int refs; unsigned used; } masks[QS_MASKS];
static unsigned    masks_tick;         // ...used: a count, the least lately used goes first

// ---------------------------------------------------------------------------
// worker side

// Mask, then premultiply: the stream's texture is drawn like any 2D pic.
static void Finish(byte *rgba, int n, const byte *mask)
{
	int i;
	for (i = 0; i < n; i++, rgba += 4) {
		unsigned a = mask ? (rgba[3] * mask[i] + 127) / 255 : rgba[3];
		rgba[0] = (byte)((rgba[0] * a + 127) / 255);
		rgba[1] = (byte)((rgba[1] * a + 127) / 255);
		rgba[2] = (byte)((rgba[2] * a + 127) / 255);
		rgba[3] = (byte)a;
	}
}

static const byte *RoundMask(int w, int h, float radius_frac);
static void Mask_Hold(const byte *m, int d);

#ifdef QWL_HAVE_AVIF
// A stream's file, read whole, as the decoder's source: it owns the bytes,
// and the decoder it's handed to owns it (avifDecoderDestroy frees both).
typedef struct {
	avifIO io;     // first: libavif hands it back as an avifIO
	byte  *data;
	size_t len;
} qs_io_t;

// As libavif asks: a range past the end refused, one running over it cut short.
static avifResult Io_Read(struct avifIO *io, uint32_t flags, uint64_t offset, size_t size, avifROData *out)
{
	const qs_io_t *q = (const qs_io_t *)io;
	if (flags || offset > q->len) return AVIF_RESULT_IO_ERROR;   // (no flags are defined)
	if (size > q->len - offset) size = (size_t)(q->len - offset);
	out->data = q->data + offset;
	out->size = size;
	return AVIF_RESULT_OK;
}

static void Io_Destroy(struct avifIO *io)
{
	qs_io_t *q = (qs_io_t *)io;
	free(q->data);
	free(q);
}

// Our own <path> (qwl_pack.c) as an avifIO, else NULL (none, unread, no
// memory). Any thread.
static avifIO *OpenIO(const char *path)
{
	qs_io_t *q;
	size_t len;
	byte *data = QWL_Pack_Read(path, &len);
	if (!data) return NULL;
	if (!(q = (qs_io_t *)calloc(1, sizeof(*q)))) {
		free(data);
		return NULL;
	}
	q->io.destroy = Io_Destroy;
	q->io.read = Io_Read;
	q->io.sizeHint = len;
	q->io.persistent = AVIF_TRUE;                        // read once, kept: libavif needn't copy
	q->data = data;
	q->len = len;
	return &q->io;
}

// Its file opened and read (a worker, off the lock): the decoder, or NULL.
static avifDecoder *OpenDecoder(const char *name)
{
	char path[MAX_QPATH];                                // its own: va()'s buffers are the main thread's
	avifDecoder *d;
	avifIO *io;
	if (snprintf(path, sizeof(path), "gfx/qwl/stream/%s.avif", name) >= (int)sizeof(path)) return NULL;
	if (!(io = OpenIO(path))) return NULL;
	if (!(d = avifDecoderCreate())) {
		io->destroy(io);
		return NULL;
	}
	d->maxThreads = 1;                                   // a stream's frames are small; the workers are the parallelism
	d->ignoreExif = d->ignoreXMP = AVIF_TRUE;
	avifDecoderSetIO(d, io);                             // (the decoder's now)
	if (avifDecoderParse(d) != AVIF_RESULT_OK || d->imageCount < 1) {
		avifDecoderDestroy(d);
		return NULL;
	}
	return d;
}

// Frame `frame` as w x h RGBA, cut from the decoded image at x0, y0, masked
// and premultiplied (owned: free it); NULL on a broken file, or no memory. The one after the decoder's last
// comes straight on; any other (the wrap back to the first) is a seek. A
// worker, off the lock.
static byte *DecodeFrame(avifDecoder *d, int frame, const qs_stream_t *s)
{
	avifRGBImage rgb;
	byte *full, *out;
	int y;
	if ((frame == d->imageIndex + 1 ? avifDecoderNextImage(d) : avifDecoderNthImage(d, (uint32_t)frame)) != AVIF_RESULT_OK) return NULL;
	if ((int)d->image->width != s->src_w || (int)d->image->height != s->src_h) return NULL;
	avifRGBImageSetDefaults(&rgb, d->image);
	rgb.format = AVIF_RGB_FORMAT_RGBA;
	rgb.depth = 8;
	rgb.rowBytes = (uint32_t)s->src_w * 4;
	full = (byte *)malloc((size_t)s->src_w * s->src_h * 4);   // (a worker, a size from the file: malloc)
	if (!full) return NULL;
	rgb.pixels = full;
	if (avifImageYUVToRGB(d->image, &rgb) != AVIF_RESULT_OK) { free(full); return NULL; }
	if (s->w == s->src_w && s->h == s->src_h) out = full;
	else {   // cropped to its shape from the middle
		if (!(out = (byte *)malloc((size_t)s->w * s->h * 4))) { free(full); return NULL; }
		for (y = 0; y < s->h; y++) memcpy(out + (size_t)y * s->w * 4, full + ((size_t)(y + s->y0) * s->src_w + s->x0) * 4, (size_t)s->w * 4);
		free(full);
	}
	Finish(out, s->w * s->h, s->mask);
	return out;
}

// A parsed still's first image as RGBA (owned: free it; NULL: broken, too
// big, no memory). A worker's, or any thread's.
static byte *DecodeStill(avifDecoder *d, int *w, int *h)
{
	avifRGBImage rgb;
	byte *px;
	if (d->image->width < 1 || d->image->width > QWL_STILL_MAX || d->image->height < 1 || d->image->height > QWL_STILL_MAX) {
		return NULL;   // (parsed: its size known before any of it's decoded)
	}
	if (avifDecoderNextImage(d) != AVIF_RESULT_OK) return NULL;
	avifRGBImageSetDefaults(&rgb, d->image);
	rgb.format = AVIF_RGB_FORMAT_RGBA;
	rgb.depth = 8;
	rgb.rowBytes = d->image->width * 4;
	if (!(px = (byte *)malloc((size_t)d->image->width * d->image->height * 4))) return NULL;   // (a size from the file, bounded: malloc)
	rgb.pixels = px;
	if (avifImageYUVToRGB(d->image, &rgb) != AVIF_RESULT_OK) {
		free(px);
		return NULL;
	}
	*w = (int)d->image->width;
	*h = (int)d->image->height;
	return px;
}
#endif

#ifndef QWL_HAVE_AVIF
#error "the release's big pictures are AVIF (tools/qwl_pack.py): the client needs libavif"
#endif

byte *QWL_Avif_Still(const char *path, int *w, int *h)
{
#ifdef QWL_HAVE_AVIF
	avifDecoder *d;
	avifIO *io;
	byte *px = NULL;
	if (!(io = OpenIO(path))) return NULL;
	if (!(d = avifDecoderCreate())) {
		io->destroy(io);
		return NULL;
	}
	d->maxThreads = 1;                                   // (the picture loader's workers are the parallelism)
	d->ignoreExif = d->ignoreXMP = AVIF_TRUE;
	avifDecoderSetIO(d, io);                             // (the decoder's now)
	if (avifDecoderParse(d) == AVIF_RESULT_OK) px = DecodeStill(d, w, h);
	avifDecoderDestroy(d);
	return px;
#else
	return NULL;
#endif
}

// Under mx: how many frames from the playhead on are decoded, in a row.
static int Ahead(const qs_stream_t *s)
{
	int k, j;
	for (k = 0; k < QS_AHEAD && k < s->frames; k++) {
		int f = (s->want + k) % s->frames;
		qbool have = false;
		for (j = 0; j < QS_AHEAD; j++) {
			if (s->slot[j].state != SLOT_EMPTY && s->slot[j].frame == f) have = true;
		}
		if (!have) break;
	}
	return k;
}

// Under mx: a slot for a new frame — an empty one, else the one furthest
// from the playhead that's outside the window or past `f` in it.
static int FreeSlot(const qs_stream_t *s, int f)
{
	int j, best = -1, most = -1, df = (f - s->want + s->frames) % s->frames;   // (not `far`: windef.h's)
	for (j = 0; j < QS_AHEAD; j++) {
		const qs_slot_t *sl = &s->slot[j];
		int d;
		if (sl->state == SLOT_EMPTY) return j;
		if (sl->state != SLOT_READY) continue;
		d = (sl->frame - s->want + s->frames) % s->frames;
		if ((d >= QS_AHEAD || d > df) && d > most) { most = d; best = j; }
	}
	return best;
}

// One piece of a worker's work: which stream (si) and slot, the frame to
// decode (or the stream to open), the stream as it was then (copy: its size,
// crop and mask, stable while gen holds), and what came of it.
typedef struct {
	int si, slot, frame, gen;
	qs_stream_t copy;
	void *dec;
	byte *rgba;
	qbool ok;
} qs_job_t;

// The neediest stream: one to open first, then the fewest frames ready ahead
// (its free slot into *slot, how far ahead into *best); -1: nothing to do.
// Under mx.
static int Neediest(int *slot, int *best)
{
	int i, si = -1;
	*best = QS_AHEAD;
	*slot = -1;
	for (i = 0; i < QS_MAX; i++) {
		qs_stream_t *s = &streams[i];
		int a, sl;
		if (!s->used || s->failed || s->busy) continue;
		a = s->parsed ? Ahead(s) : -1;
		if (a >= *best || (s->parsed && a >= s->frames)) continue;
		sl = s->parsed ? FreeSlot(s, (s->want + a) % s->frames) : -1;
		if (s->parsed && sl < 0) continue;
		*best = a;
		si = i;
		*slot = sl;
	}
	return si;
}

// j's stream marked busy, its slot taken for the frame best ahead, the
// stream copied (its mask held: it may close meanwhile). Returns the slot's
// old pixels, the caller's to free outside the lock. Under mx.
static byte *Job_Take(qs_job_t *j, int best)
{
	qs_stream_t *s = &streams[j->si];
	byte *old = NULL;
	j->dec = s->dec;
	s->busy = true;
	j->gen = s->gen;
	if (s->parsed) {
		j->frame = (s->want + best) % s->frames;
		old = s->slot[j->slot].rgba;
		s->slot[j->slot].state = SLOT_DECODING;
		s->slot[j->slot].frame = j->frame;
		s->slot[j->slot].rgba = NULL;
	}
	j->copy = *s;
	Mask_Hold(j->copy.mask, 1);
	return old;
}

// The work itself, outside the lock: the stream opened, or its frame decoded.
static void Job_Decode(qs_job_t *j)
{
	j->ok = false;
#ifdef QWL_HAVE_AVIF
	if (!j->copy.parsed) j->ok = (j->dec = OpenDecoder(j->copy.name)) != NULL;
	else j->ok = (j->rgba = DecodeFrame((avifDecoder *)j->dec, j->frame, &j->copy)) != NULL;
#endif
}

// A stream just opened (dec): its size and timing, its shape cut from the
// middle to its aspect, its rounded mask. Under mx.
static void Opened(qs_stream_t *s, void *dec)
{
#ifdef QWL_HAVE_AVIF
	avifDecoder *d = (avifDecoder *)dec;
	float a = (float)d->image->width / d->image->height;
	s->dec = d;
	s->parsed = true;
	s->frames = d->imageCount;
	s->fps = d->duration > 0 ? (float)(d->imageCount / d->duration) : 24;
	s->src_w = d->image->width;
	s->src_h = d->image->height;
	s->w = s->aspect > 0 && a > s->aspect ? (int)(s->src_h * s->aspect + 0.5f) : s->src_w;
	s->h = s->aspect > 0 && a < s->aspect ? (int)(s->src_w / s->aspect + 0.5f) : s->src_h;
	s->x0 = (s->src_w - s->w) / 2;
	s->y0 = (s->src_h - s->h) / 2;
	s->mask = RoundMask(s->w, s->h, s->radius);
	s->tick = -1;                 // (curtime is the main thread's)
	s->clock = 0;
#endif
}

// What came of j, back on its stream if it's still the one asked for (failed:
// it stops, showing its still); else the stream closed meanwhile, and what
// was its is ours to free. Under mx.
static void Job_Land(qs_job_t *j)
{
	qs_stream_t *s = &streams[j->si];
	if (!s->used || s->gen != j->gen) {
		free(j->rgba);
#ifdef QWL_HAVE_AVIF
		if (j->dec) avifDecoderDestroy((avifDecoder *)j->dec);
#endif
		return;
	}
	s->busy = false;
	if (!j->ok) {
		if (j->copy.parsed) s->slot[j->slot].state = SLOT_EMPTY;
		s->failed = true;             // a missing / broken file: stop, show the still
		s->broke = j->copy.parsed ? j->frame + 1 : QS_BROKE_OPEN;
	}
	else if (!j->copy.parsed) Opened(s, j->dec);
	else {
		s->slot[j->slot].rgba = j->rgba;
		s->slot[j->slot].state = SLOT_READY;
	}
}

static int Worker(void *unused)
{
	(void)unused;
	SDL_LockMutex(mx);
	for (;;) {
		qs_job_t j;
		byte *old;
		int best;
		memset(&j, 0, sizeof(j));
		if ((j.si = Neediest(&j.slot, &best)) < 0) {
			// nothing to decode: sleep until a playhead moves or a stream opens
			// (both broadcast), not a 15 ms poll that ran all through the game
			SDL_CondWaitTimeout(cv, mx, 250);
			continue;
		}
		old = Job_Take(&j, best);
		SDL_UnlockMutex(mx);
		free(old);
		Job_Decode(&j);
		SDL_LockMutex(mx);
		Mask_Hold(j.copy.mask, -1);
		Job_Land(&j);
	}
	return 0;
}

// ---------------------------------------------------------------------------
// main thread

void QWL_Stream_Start(void)
{
	int i;
	if (started) return;
	started = true;
	if (!(mx = SDL_CreateMutex()) || !(cv = SDL_CreateCond())) {
		Com_Printf("qwl stream: no lock (%s): nothing streams\n", SDL_GetError());
		return;
	}
	for (i = 0; i < QS_WORKERS; i++) {
		SDL_Thread *t = SDL_CreateThread(Worker, "QWLeague stream", NULL);
		if (t) {
			SDL_DetachThread(t);
			working = true;
		}
		else Com_Printf("qwl stream: no worker thread (%s)\n", SDL_GetError());
	}
	if (!working) Com_Printf("qwl stream: no workers: nothing streams\n");
}

// Under mx, the main thread: a failed stream shows its still; why, once, to the console.
static void Report(qs_stream_t *s)
{
	if (s->broke == QS_OK) return;
	if (s->broke == QS_BROKE_OPEN) Com_Printf("qwl stream: %s wouldn't open\n", s->name);
	else Com_Printf("qwl stream: %s broke at frame %d of %d\n", s->name, s->broke - 1, s->frames);
	s->broke = QS_OK;
}

// Under mx: free everything a stream holds (its texture too, when deletable).
static void Close(qs_stream_t *s, qbool delete_texture)
{
	int j;
	Report(s);                                    // (before its name goes to another)
	for (j = 0; j < QS_AHEAD; j++) {
		if (s->slot[j].state == SLOT_READY) free(s->slot[j].rgba);
		s->slot[j].rgba = NULL;
		s->slot[j].state = SLOT_EMPTY;            // a DECODING slot is dropped by the gen check
	}
	Mask_Hold(s->mask, -1);                       // (a worker mid-frame with it holds its own)
	s->mask = NULL;
#ifdef QWL_HAVE_AVIF
	if (s->dec && !s->busy) avifDecoderDestroy((avifDecoder *)s->dec);   // busy: the worker has it, and frees it on seeing the gen move
#endif
	s->dec = NULL;
	s->busy = s->parsed = false;
	if (delete_texture && R_TextureReferenceIsValid(s->tex)) R_DeleteTexture(&s->tex);
	memset(&s->tex, 0, sizeof(s->tex));
	s->used = false;
	s->gen++;
}

// Under mx: a ref on mask m taken (d 1) or given back (-1); NULL is none.
static void Mask_Hold(const byte *m, int d)
{
	int i;
	if (!m) return;
	for (i = 0; i < QS_MASKS; i++) {
		if (masks[i].m == m) {
			masks[i].refs += d;
			return;
		}
	}
}

// Under mx: the mask for (size, radius), a ref on it taken; made in a room
// that's empty, else the least lately used one nobody holds. NULL: no
// rounding (none asked, every room held, or no memory). On the worker (Job_Land) or the main thread.
static const byte *RoundMask(int w, int h, float radius_frac)
{
	byte *m;
	int x, y, i, k = -1;
	float r = radius_frac * w;
	if (r <= 0) return NULL;
	for (i = 0; i < QS_MASKS; i++) {
		if (masks[i].m && masks[i].w == w && masks[i].h == h && masks[i].r == r) {
			masks[i].refs++;
			masks[i].used = ++masks_tick;
			return masks[i].m;
		}
		if (!masks[i].m) {
			if (k < 0 || masks[k].m) k = i;
		}
		else if (!masks[i].refs && (k < 0 || (masks[k].m && masks[i].used < masks[k].used))) k = i;
	}
	if (k < 0) {
		QWL_TableFull("stream corner masks (QS_MASKS)", QS_MASKS);   // every one on a stream: this one's square
		return NULL;
	}
	free(masks[k].m);   // (malloc's: this runs on the worker, Job_Land)
	masks[k].m = NULL;
	m = (byte *)malloc((size_t)w * h);
	if (!m) return NULL;   // (no memory: this one's square)
	for (y = 0; y < h; y++) {
		for (x = 0; x < w; x++) {
			float cx = x + 0.5f < r ? r : x + 0.5f > w - r ? w - r : x + 0.5f;
			float cy = y + 0.5f < r ? r : y + 0.5f > h - r ? h - r : y + 0.5f;
			float d = sqrtf((x + 0.5f - cx) * (x + 0.5f - cx) + (y + 0.5f - cy) * (y + 0.5f - cy)) - r;
			m[y * w + x] = (byte)(d >= 0.5f ? 0 : d <= -0.5f ? 255 : (0.5f - d) * 255);
		}
	}
	masks[k].w = w;
	masks[k].h = h;
	masks[k].r = r;
	masks[k].m = m;
	masks[k].refs = 1;
	masks[k].used = ++masks_tick;
	return m;
}

// One line of the index, "<name> <aspect> <radius>", into qs_index: false
// when the table's full (a line that isn't one is passed over).
static qbool IndexLine(const char *line)
{
	size_t len = strcspn(line, " \t\r\n");
	qs_entry_t *e;
	float v[2];
	if (qs_index_n == QS_INDEX_MAX) {
		QWL_TableFull("streamed art (QS_INDEX_MAX)", QS_INDEX_MAX);
		return false;
	}
	e = &qs_index[qs_index_n];
	if (!len || len >= sizeof(e->name) || QWL_ParseFloats(line + len, v, 2) != 2) return true;
	memcpy(e->name, line, len);
	e->name[len] = '\0';
	e->aspect = v[0];
	e->radius = v[1];
	qs_index_n++;
	return true;
}

// The index, read again when its loose file changes (a bake while the client
// runs; in an archive it's read once), that checked at most once a second.
static void IndexLoad(void)
{
	static time_t mtime;
	static double checked;
	size_t len = 0, at, n;
	char line[160];
	byte *file;
	time_t t;
	if (qs_index_n >= 0 && curtime - checked < 1.0) return;
	checked = curtime;
	t = QWL_Pack_Time(QS_INDEX);
	if (qs_index_n >= 0 && t == mtime) return;
	mtime = t;
	qs_index_n = 0;
	if (!(file = QWL_Pack_Read(QS_INDEX, &len))) return;
	for (at = 0; at < len; at += n + 1) {   // a line each (\r\n or \n); one too long for line passed over
		const byte *nl = (const byte *)memchr(file + at, '\n', len - at);
		n = nl ? (size_t)(nl - (file + at)) : len - at;
		if (n >= sizeof(line)) continue;
		memcpy(line, file + at, n);
		line[n] = '\0';
		if (!IndexLine(line)) break;
	}
	free(file);
}

// The index's line for `name`: its aspect and corners. False when it isn't
// there (not streamed).
static qbool IndexLookup(const char *name, float *aspect, float *radius)
{
	int i;
	IndexLoad();
	for (i = 0; i < qs_index_n; i++) {
		if (!strcmp(qs_index[i].name, name)) {
			*aspect = qs_index[i].aspect;
			*radius = qs_index[i].radius;
			return true;
		}
	}
	return false;
}

// Under mx: the stream for `name`, opening it if needed (the index read here;
// its file by a worker, so this never waits on the disk for long).
static qs_stream_t *Open(const char *name)
{
	qs_stream_t *s = NULL, *oldest = NULL;
	float aspect = 0, radius = 0;
	int i;

	for (i = 0; i < QS_MAX; i++) {
		if ((streams[i].used || streams[i].failed) && !strcmp(streams[i].name, name)) {
			streams[i].last_used = curtime;              // a broken one stays (failed) while asked for
			return &streams[i];
		}
	}
	if (!QS_AVIF || !IndexLookup(name, &aspect, &radius)) return &none;   // not streamed: no stream taken
	for (i = 0; i < QS_MAX && !s; i++) {
		if (!streams[i].used && !streams[i].failed) s = &streams[i];
		else if (!oldest || streams[i].last_used < oldest->last_used) oldest = &streams[i];
	}
	if (!s && oldest->last_used > curtime - QS_HELD) {
		QWL_TableFull("open streams (QS_MAX)", QS_MAX);   // all on screen: this one waits
		return &none;
	}
	if (!s) {
		s = oldest;
		Close(s, true);
		s->failed = false;
	}
	strlcpy(s->name, name, sizeof(s->name));
	s->last_used = curtime;
	s->used = true;
	s->failed = false;
	s->broke = QS_OK;
	s->aspect = aspect;
	s->radius = radius;
	s->parsed = s->busy = false;
	s->dec = NULL;
	s->frames = 1;
	s->tick = curtime;
	s->want = 0;
	s->shown = s->shown_n = -1;
	s->clock = 0;
	s->restart_seen = vid_restart_count;
	memset(&s->tex, 0, sizeof(s->tex));
	SDL_CondBroadcast(cv);                       // a worker to read it
	return s;
}

mpic_t *QWL_Stream_Frame(const char *name)
{
	qs_stream_t *s;
	mpic_t *out = NULL;
	int cur, j;

	QWL_Stream_Start();
	if (!working) return NULL;
	SDL_LockMutex(mx);
	s = Open(name);
	if (!s->used || s->failed) {                       // not streamed, waiting for room, or broken: the still
		SDL_UnlockMutex(mx);
		return NULL;
	}
	if (!s->parsed) {                                  // its file still being read
		SDL_UnlockMutex(mx);
		return NULL;
	}
	if (s->restart_seen != vid_restart_count) {        // vid_restart freed every texture: from the first frame again
		memset(&s->tex, 0, sizeof(s->tex));
		s->shown = s->shown_n = -1;
		s->clock = 0;
		s->want = 0;
		s->restart_seen = vid_restart_count;
		SDL_CondBroadcast(cv);
	}
	// the clock: on by the time passed, but never more than a frame past the
	// newest decoded (behind, it waits for the decoding instead of leaving it
	// behind); screenshots: the first frame, the same each run
	if (s->tick < 0) s->tick = curtime;
	s->clock = qwl_autoshot.integer ? 0 : min(s->clock + (curtime - s->tick) * s->fps, (double)(s->shown_n + Ahead(s) + 1));
	s->tick = curtime;
	if (s->shown < 0) SDL_CondBroadcast(cv);           // a stream waiting on its first frame
	// the newest decoded frame that's due (any passed over: dropped)
	for (cur = (int)s->clock; cur > s->shown_n; cur--) {
		qs_slot_t *sl = NULL;
		for (j = 0; j < QS_AHEAD; j++) {
			if (s->slot[j].state == SLOT_READY && s->slot[j].frame == cur % s->frames) sl = &s->slot[j];
		}
		if (!sl) continue;
		if (R_TextureReferenceIsValid(s->tex) && cur % s->frames == s->shown) {
			// already in the texture (a stream of one frame): nothing to upload
		}
		else {
			// uploaded off the lock, the decoders going on meanwhile: the slot
			// marked so none of them takes it (only this thread closes a stream)
			sl->state = SLOT_UPLOADING;
			SDL_UnlockMutex(mx);
			if (!R_TextureReferenceIsValid(s->tex)) {
				s->tex = R_LoadTexture(va("qwlstream:%s", s->name), s->w, s->h, sl->rgba,
				                       TEX_ALPHA | TEX_NOCOMPRESS | TEX_NOSCALE | TEX_NO_TEXTUREMODE | TEX_MIPMAP, 4);
				if (R_TextureReferenceIsValid(s->tex)) renderer.TextureWrapModeClamp(s->tex);   // no edge bleed when stretched
				if (R_TextureReferenceIsValid(s->tex)) R_TextureSetTrilinear(s->tex);
			}
			else {
				renderer.TextureReplaceSubImageRGBA(s->tex, 0, 0, s->w, s->h, sl->rgba);
				renderer.TextureMipmapGenerate(s->tex);
			}
			SDL_LockMutex(mx);
			sl->state = SLOT_READY;
		}
		s->shown_n = cur;
		s->shown = cur % s->frames;
		s->want = (s->shown + 1) % s->frames;          // the decoding goes on from the one after
		if (s->shown_n >= s->frames) {                 // a loop played: both taken back by one (the clock stays exact)
			s->shown_n -= s->frames;
			s->clock -= s->frames;
		}
		SDL_CondBroadcast(cv);
		break;
	}
	if (s->shown >= 0 && R_TextureReferenceIsValid(s->tex)) {
		memset(&s->pic, 0, sizeof(s->pic));
		s->pic.texnum = s->tex;
		s->pic.width = s->w;
		s->pic.height = s->h;
		s->pic.sl = 0; s->pic.sh = 1; s->pic.tl = 0; s->pic.th = 1;
		out = &s->pic;
	}
	SDL_UnlockMutex(mx);
	return out;
}

qbool QWL_Stream_Idle(void)
{
	qbool idle = true;
	int i;
	if (!working) return true;
	SDL_LockMutex(mx);
	for (i = 0; i < QS_MAX; i++) {
		if (streams[i].used && !streams[i].failed && streams[i].shown < 0) idle = false;
	}
	SDL_UnlockMutex(mx);
	return idle;
}

void QWL_Stream_Tick(void)
{
	int i;
	if (!working) return;
	SDL_LockMutex(mx);
	for (i = 0; i < QS_MAX; i++) {
		qs_stream_t *s = &streams[i];
		Report(s);
		if ((s->used || s->failed) && curtime - s->last_used > QS_IDLE) {
			Close(s, s->restart_seen == vid_restart_count);
			s->failed = false;
			s->name[0] = '\0';
		}
	}
	SDL_UnlockMutex(mx);
}

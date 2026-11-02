/*
QWLeague UI animation streaming — see qwl_stream.h.

Animated covers and frames are played like video, from the website's own
AVIF files (gfx/qwl/stream/<name>.avif; streams.txt says each one's shape:
its aspect, cropped to it from the middle, and its corners' rounding).
Each stream has its own AV1 decoder (libavif over dav1d), worked by one
worker thread at a time: frames come out in order, a few ahead of the
playhead (a jump back or ahead seeks from the nearest keyframe). Each frame
the main thread copies the one due into a single texture per stream (and
has the GPU rebuild its mipmaps), so a stream costs one frame's worth of
video memory, decoding never stalls a frame, and art plays at full
resolution.

Streams nobody has drawn for a couple of seconds are closed. Rounded corners
(covers) are applied as an alpha mask after decoding; everything is
premultiplied, like the engine's own 2D textures. Built without libavif
(QWL_HAVE_AVIF unset), nothing streams: callers draw the stills.
*/

#include "quakedef.h"
#include "qwl_host.h"
#include "image.h"
#include "vfs.h"
#include "r_texture.h"
#include "r_renderer.h"
#include "qwl_stream.h"

#include <SDL_mutex.h>
#include <SDL_thread.h>
#ifdef QWL_HAVE_AVIF
#include <avif/avif.h>
#define QS_AVIF 1
#else
#define QS_AVIF 0                                // built without libavif: nothing streams
#endif

#define QS_MAX      16      // open streams
#define QS_AHEAD    5       // decoded frames buffered per stream
#define QS_WORKERS  3
#define QS_IDLE     2.0     // seconds undrawn before a stream closes
#define QS_MASKS    8       // rounded-corner masks kept: one per (size, radius)
#define QS_INDEX    "gfx/qwl/stream/streams.txt"   // name, aspect (w / h), corner radius (of the width): a line each

typedef enum { SLOT_EMPTY, SLOT_DECODING, SLOT_READY } qs_slot_state_t;

typedef struct {
	int   frame;
	byte *rgba;
	qs_slot_state_t state;
} qs_slot_t;

typedef struct {
	qbool used, failed;
	int   gen;                       // bumped when the slot is reused
	char  name[64];
	float aspect, radius;            // from the index: cropped to this shape, its corners this round
	qbool parsed, busy;              // its file read (size, frames, timing); a worker has its decoder
	void *dec;                       // its decoder (avifDecoder), the busy worker's while it works
	int   next;                      // the frame the decoder gives next
	int   frames, w, h, src_w, src_h, x0, y0;   // w x h: what's shown, cut from the decoded src_w x src_h at x0, y0
	float fps;
	const byte *mask;                // rounded-corner alpha (w*h, shared, never freed), NULL = none
	double t0, last_used;
	int   want;                      // frame the main thread is showing / about to
	qs_slot_t slot[QS_AHEAD];
	texture_ref tex;
	mpic_t pic;
	int   shown;                     // frame in the texture, -1 = none yet
	int   restart_seen;
} qs_stream_t;

static qs_stream_t streams[QS_MAX];
static SDL_mutex  *mx;
static SDL_cond   *cv;
static qbool       started;

extern int vid_restart_count;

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

#ifdef QWL_HAVE_AVIF
// Its file opened and read (a worker, off the lock): the decoder, or NULL.
static avifDecoder *OpenDecoder(const char *name)
{
	avifDecoder *d = avifDecoderCreate();
	if (!d) return NULL;
	d->maxThreads = 1;                                   // a stream's frames are small; the workers are the parallelism
	d->ignoreExif = d->ignoreXMP = AVIF_TRUE;
	if (avifDecoderSetIOFile(d, va("%s/gfx/qwl/stream/%s.avif", com_gamedir, name)) != AVIF_RESULT_OK
	    || avifDecoderParse(d) != AVIF_RESULT_OK || d->imageCount < 1) {
		avifDecoderDestroy(d);
		return NULL;
	}
	return d;
}

// Frame `frame` (`next`: the one the decoder gives next) as w x h RGBA, cut
// from the decoded image at x0, y0, masked and premultiplied; NULL on a
// broken file. A worker, off the lock.
static byte *DecodeFrame(avifDecoder *d, int frame, int next, const qs_stream_t *s)
{
	avifRGBImage rgb;
	byte *full, *out;
	int y;
	if ((frame == next ? avifDecoderNextImage(d) : avifDecoderNthImage(d, (uint32_t)frame)) != AVIF_RESULT_OK) return NULL;
	if ((int)d->image->width != s->src_w || (int)d->image->height != s->src_h) return NULL;
	avifRGBImageSetDefaults(&rgb, d->image);
	rgb.format = AVIF_RGB_FORMAT_RGBA;
	rgb.depth = 8;
	rgb.rowBytes = (uint32_t)s->src_w * 4;
	rgb.pixels = full = (byte *)Q_malloc((size_t)s->src_w * s->src_h * 4);
	if (avifImageYUVToRGB(d->image, &rgb) != AVIF_RESULT_OK) { Q_free(full); return NULL; }
	if (s->w == s->src_w && s->h == s->src_h) out = full;
	else {   // cropped to its shape from the middle
		out = (byte *)Q_malloc((size_t)s->w * s->h * 4);
		for (y = 0; y < s->h; y++) memcpy(out + (size_t)y * s->w * 4, full + ((size_t)(y + s->y0) * s->src_w + s->x0) * 4, (size_t)s->w * 4);
		Q_free(full);
	}
	Finish(out, s->w * s->h, s->mask);
	return out;
}
#endif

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

static int Worker(void *unused)
{
	(void)unused;
	SDL_LockMutex(mx);
	for (;;) {
		int i, si = -1, slot = -1, frame = 0, gen = 0, best = QS_AHEAD;
		// the neediest stream: one to open first, then the fewest frames ready ahead
		for (i = 0; i < QS_MAX; i++) {
			qs_stream_t *s = &streams[i];
			int a;
			if (!s->used || s->failed || s->busy) continue;
			a = s->parsed ? Ahead(s) : -1;
			if (a < best && (!s->parsed || a < s->frames)) {
				int sl = s->parsed ? FreeSlot(s, (s->want + a) % s->frames) : -1;
				if (s->parsed && sl < 0) continue;
				best = a; si = i; slot = sl;
			}
		}
		if (si < 0) {
			// nothing to decode: sleep until a playhead moves or a stream opens
			// (both broadcast), not a 15 ms poll that ran all through the game
			SDL_CondWaitTimeout(cv, mx, 250);
			continue;
		}
		{
			qs_stream_t *s = &streams[si];
			qs_stream_t copy;
			void *dec = s->dec;
			byte *rgba = NULL, *old = NULL;
			qbool ok = false;
			s->busy = true;
			gen = s->gen;
			if (s->parsed) {
				frame = (s->want + best) % s->frames;
				old = s->slot[slot].rgba;
				s->slot[slot].state = SLOT_DECODING;
				s->slot[slot].frame = frame;
				s->slot[slot].rgba = NULL;
			}
			copy = *s;                        // size / crop / mask, stable while gen holds
			SDL_UnlockMutex(mx);
			if (old) Q_free(old);
#ifdef QWL_HAVE_AVIF
			if (!copy.parsed) ok = (dec = OpenDecoder(copy.name)) != NULL;
			else ok = (rgba = DecodeFrame((avifDecoder *)dec, frame, copy.next, &copy)) != NULL;
#endif
			SDL_LockMutex(mx);
			if (s->used && s->gen == gen) {
				s->busy = false;
				if (!ok) {
					if (copy.parsed) s->slot[slot].state = SLOT_EMPTY;
					s->failed = true;             // a missing / broken file: stop, show the still
				}
				else if (!copy.parsed) {          // read: its size and timing, its shape cut from the middle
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
					s->next = 0;
					s->t0 = curtime;
#endif
				}
				else {
					s->slot[slot].rgba = rgba;
					s->slot[slot].state = SLOT_READY;
					s->next = (frame + 1) % s->frames;
				}
			}
			else {                                // the stream closed meanwhile: what was its is ours to free
				if (rgba) Q_free(rgba);
#ifdef QWL_HAVE_AVIF
				if (dec) avifDecoderDestroy((avifDecoder *)dec);
#endif
			}
		}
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
	mx = SDL_CreateMutex();
	cv = SDL_CreateCond();
	for (i = 0; i < QS_WORKERS; i++) {
		SDL_Thread *t = SDL_CreateThread(Worker, "QWLeague stream", NULL);
		if (t) SDL_DetachThread(t);
	}
}

// Under mx: free everything a stream holds (its texture too, when deletable).
static void Close(qs_stream_t *s, qbool delete_texture)
{
	int j;
	for (j = 0; j < QS_AHEAD; j++) {
		if (s->slot[j].state == SLOT_READY && s->slot[j].rgba) Q_free(s->slot[j].rgba);
		s->slot[j].rgba = NULL;
		s->slot[j].state = SLOT_EMPTY;            // a DECODING slot is dropped by the gen check
	}
	s->mask = NULL;                               // shared (RoundMask): workers may still read it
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

// One mask per (size, radius), kept for good: a worker can be mid-frame with
// it when its stream closes, and there are only a handful of sizes.
static const byte *RoundMask(int w, int h, float radius_frac)
{
	static struct { int w, h; float r; byte *m; } cache[QS_MASKS];
	static int n;
	byte *m;
	int x, y, i;
	float r = radius_frac * w;
	if (r <= 0) return NULL;
	for (i = 0; i < n; i++) {
		if (cache[i].w == w && cache[i].h == h && cache[i].r == r) return cache[i].m;
	}
	m = (byte *)Q_malloc(w * h);
	for (y = 0; y < h; y++) {
		for (x = 0; x < w; x++) {
			float cx = x + 0.5f < r ? r : x + 0.5f > w - r ? w - r : x + 0.5f;
			float cy = y + 0.5f < r ? r : y + 0.5f > h - r ? h - r : y + 0.5f;
			float d = sqrtf((x + 0.5f - cx) * (x + 0.5f - cx) + (y + 0.5f - cy) * (y + 0.5f - cy)) - r;
			m[y * w + x] = (byte)(d >= 0.5f ? 0 : d <= -0.5f ? 255 : (0.5f - d) * 255);
		}
	}
	if (n < QS_MASKS) { cache[n].w = w; cache[n].h = h; cache[n].r = r; cache[n].m = m; n++; }
	else QWL_TableFull("stream corner masks (QS_MASKS)", QS_MASKS);   // past it each open makes (and keeps) its own
	return m;
}

// The index's line for `name`: its aspect and corners. False when it isn't
// there (not streamed).
static qbool IndexLookup(const char *name, float *aspect, float *radius)
{
	char line[160], n[64];
	FILE *f = fopen(va("%s/" QS_INDEX, com_gamedir), "r");
	qbool found = false;
	if (!f) return false;
	while (!found && fgets(line, sizeof(line), f)) {
		found = sscanf(line, "%63s %f %f", n, aspect, radius) == 3 && !strcmp(n, name);
	}
	fclose(f);
	return found;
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
			streams[i].last_used = curtime;              // a missing one stays cached while asked for
			return &streams[i];
		}
	}
	for (i = 0; i < QS_MAX && !s; i++) {
		if (!streams[i].used && !streams[i].failed) s = &streams[i];
		else if (!oldest || streams[i].last_used < oldest->last_used) oldest = &streams[i];
	}
	if (!s) {
		s = oldest;
		Close(s, true);
		s->failed = false;
	}
	strlcpy(s->name, name, sizeof(s->name));
	s->last_used = curtime;
	if (!QS_AVIF || !IndexLookup(name, &aspect, &radius)) {
		s->failed = true;                          // not streamed: callers fall back to the still
		s->used = false;
		return s;
	}
	s->used = true;
	s->failed = false;
	s->aspect = aspect;
	s->radius = radius;
	s->parsed = s->busy = false;
	s->dec = NULL;
	s->frames = 1;
	s->t0 = curtime;
	s->want = 0;
	s->shown = -1;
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
	SDL_LockMutex(mx);
	s = Open(name);
	if (!s->used) {
		SDL_UnlockMutex(mx);
		return NULL;
	}
	s->last_used = curtime;
	if (!s->parsed) {                                  // its file still being read
		SDL_UnlockMutex(mx);
		return NULL;
	}
	if (s->restart_seen != vid_restart_count) {        // vid_restart freed every texture
		memset(&s->tex, 0, sizeof(s->tex));
		s->shown = -1;
		s->restart_seen = vid_restart_count;
	}
	cur = qwl_autoshot.integer ? 0 : (int)((curtime - s->t0) * s->fps) % s->frames;   // screenshots: the same frame each run
	if (s->shown < 0) SDL_CondBroadcast(cv);   // a stream waiting on its first frame
	if (cur != s->want) {
		s->want = cur;
		SDL_CondBroadcast(cv);
	}
	if (cur != s->shown) {
		for (j = 0; j < QS_AHEAD; j++) {
			qs_slot_t *sl = &s->slot[j];
			if (sl->state != SLOT_READY || sl->frame != cur) continue;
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
			s->shown = cur;
			break;
		}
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

qbool QWL_Stream_Available(const char *name)
{
	qs_stream_t *s;
	qbool ok;
	QWL_Stream_Start();
	SDL_LockMutex(mx);
	s = Open(name);
	ok = s->used;
	SDL_UnlockMutex(mx);
	return ok;
}

qbool QWL_Stream_Idle(void)
{
	qbool idle = true;
	int i;
	if (!started) return true;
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
	if (!started) return;
	SDL_LockMutex(mx);
	for (i = 0; i < QS_MAX; i++) {
		qs_stream_t *s = &streams[i];
		if ((s->used || s->failed) && curtime - s->last_used > QS_IDLE) {
			Close(s, s->restart_seen == vid_restart_count);
			s->failed = false;
			s->name[0] = '\0';
		}
	}
	SDL_UnlockMutex(mx);
}

/*
QWLeague UI animation streaming — see qwl_stream.h.

Animated covers and frames are played like video instead of from sprite
sheets: each lives as a folder of single frames (gfx/qwl/stream/<name>/,
NNN.jpg for opaque covers, NNN.png where the art has alpha) plus info.txt.
Worker threads decode a few frames ahead of the playhead; each frame the
main thread copies the one due into a single texture per stream (and has
the GPU rebuild its mipmaps), so a stream costs one frame's worth of video
memory, decoding never stalls a frame, and art plays at full resolution.

Streams nobody has drawn for a couple of seconds are closed. Rounded corners
(covers) are applied as an alpha mask after decoding; everything is
premultiplied, like the engine's own 2D textures.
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

#define QS_MAX      16      // open streams
#define QS_AHEAD    5       // decoded frames buffered per stream
#define QS_WORKERS  3
#define QS_IDLE     2.0     // seconds undrawn before a stream closes
#define QS_MASKS    8       // rounded-corner masks kept: one per (size, radius)

typedef enum { SLOT_EMPTY, SLOT_DECODING, SLOT_READY } qs_slot_state_t;

typedef struct {
	int   frame;
	byte *rgba;
	qs_slot_state_t state;
} qs_slot_t;

typedef struct {
	qbool used, failed;
	int   gen;                       // bumped when the slot is reused
	char  name[64], ext[4];
	int   frames, w, h;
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

static byte *DecodeFrame(const qs_stream_t *s, int frame, int *w, int *h)
{
	char path[MAX_OSPATH];
	vfsfile_t *f;
	byte *data;
	snprintf(path, sizeof(path), "%s/gfx/qwl/stream/%s/%03d.%s", com_gamedir, s->name, frame, s->ext);
	if (!(f = VFSOS_Open(path, "rb"))) return NULL;
	// the decoders close the file themselves (like for R_LoadImagePixels)
	data = !strcmp(s->ext, "png") ? Image_LoadPNG(f, path, 0, 0, w, h) : Image_LoadJPEG(f, path, 0, 0, w, h);
	return data;
}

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

static qbool InWindow(const qs_stream_t *s, int frame)
{
	int d = (frame - s->want + s->frames) % s->frames;
	return d < QS_AHEAD;
}

static int Worker(void *unused)
{
	(void)unused;
	SDL_LockMutex(mx);
	for (;;) {
		int i, k, j, si = -1, slot = -1, frame = 0, gen = 0;
		// the most urgent missing frame of any stream: nearest the playhead first
		for (k = 0; k < QS_AHEAD && si < 0; k++) {
			for (i = 0; i < QS_MAX && si < 0; i++) {
				qs_stream_t *s = &streams[i];
				qbool have = false;
				int f;
				if (!s->used || s->failed) continue;
				f = (s->want + k) % s->frames;
				for (j = 0; j < QS_AHEAD; j++) {
					if (s->slot[j].state != SLOT_EMPTY && s->slot[j].frame == f) have = true;
				}
				if (have) continue;
				for (j = 0; j < QS_AHEAD; j++) {
					qs_slot_t *sl = &s->slot[j];
					if (sl->state == SLOT_EMPTY || (sl->state == SLOT_READY && !InWindow(s, sl->frame))) {
						si = i; slot = j; frame = f; gen = s->gen;
						break;
					}
				}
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
			byte *rgba, *old = s->slot[slot].rgba;
			int w = 0, h = 0;
			s->slot[slot].state = SLOT_DECODING;
			s->slot[slot].frame = frame;
			s->slot[slot].rgba = NULL;
			copy = *s;                        // name / ext / size / mask, stable while gen holds
			SDL_UnlockMutex(mx);
			if (old) Q_free(old);
			rgba = DecodeFrame(&copy, frame, &w, &h);
			if (rgba && (w != copy.w || h != copy.h)) { Q_free(rgba); rgba = NULL; }
			if (rgba) Finish(rgba, w * h, copy.mask);
			SDL_LockMutex(mx);
			if (s->used && s->gen == gen) {
				if (rgba) {
					s->slot[slot].rgba = rgba;
					s->slot[slot].state = SLOT_READY;
				}
				else {
					s->slot[slot].state = SLOT_EMPTY;
					s->failed = true;             // a missing / broken frame: stop, show the still
				}
			}
			else if (rgba) {
				Q_free(rgba);                     // the stream closed meanwhile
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

// Under mx: the stream for `name`, opening it (info.txt) if needed.
static qs_stream_t *Open(const char *name)
{
	qs_stream_t *s = NULL, *oldest = NULL;
	char path[MAX_OSPATH];
	FILE *f;
	int i, frames = 0, w = 0, h = 0;
	float fps = 0, radius = 0;
	char ext[8] = "";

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
	snprintf(path, sizeof(path), "%s/gfx/qwl/stream/%s/info.txt", com_gamedir, name);
	if (!(f = fopen(path, "r")) || fscanf(f, "%d %f %d %d %f %7s", &frames, &fps, &w, &h, &radius, ext) != 6 || frames < 1 || w < 1 || h < 1) {
		if (f) fclose(f);
		s->failed = true;                          // not streamed: callers fall back to the still
		s->used = false;
		return s;
	}
	fclose(f);
	s->used = true;
	s->failed = false;
	s->frames = frames;
	s->fps = fps > 0 ? fps : 24;
	s->w = w;
	s->h = h;
	strlcpy(s->ext, ext, sizeof(s->ext));
	s->mask = RoundMask(w, h, radius);
	s->t0 = curtime;
	s->want = 0;
	s->shown = -1;
	s->restart_seen = vid_restart_count;
	memset(&s->tex, 0, sizeof(s->tex));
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

/*
QWLeague UI framework: drawing — pictures (loaded on demand, kept warm, dropped
when idle), nine-slices, plates, fills, glows, sprites, streams, live 3D
models, clipping, colour compensation. See qwl_ui.c.
*/

#include "quakedef.h"
#include "r_texture.h"
#include "common_draw.h"
#include "qwl_ui.h"
#include "qwl_ui_internal.h"
#include "qwl_host.h"
#include "qwl_anims.h"
#include "qwl_avatars.h"
#include "qwl_stream.h"
#include "qwl_model3d.h"
#include "r_matrix.h"
#include "r_draw.h"
#include "qwl_picload.h"

// Software clipping (UI_ClipBegin / UI_ClipEnd), in screen pixels: every image,
// fill and glyph is trimmed before it's queued. (The engine's scissor can't be
// used: 2D is batched and drawn at the end of the frame, and drawing the batch
// early corrupts what's already queued.)
qbool qwlui_clip_on;
float qwlui_clip_x0, qwlui_clip_y0, qwlui_clip_x1, qwlui_clip_y1;

// Clips nest: a clip inside another lets through only what both do, and its
// end puts the outer one back (a list's window, then a picture in a row of it
// cutting itself to shape).
#define CLIP_DEPTH 8
static struct { qbool on; float x0, y0, x1, y1; } clip_stack[CLIP_DEPTH];
static int clip_n;

void UI_ClipBegin(qwl_rect_t r)
{
	// on whole pixels, as a scissor is: an edge partway through a pixel left
	// that row half drawn over what was there (a seam where a band repaints)
	float x0 = floorf(SX(r.x) + 0.5f), y0 = floorf(SY(r.y) + 0.5f);
	float x1 = floorf(SX(r.x + r.w) + 0.5f), y1 = floorf(SY(r.y + r.h) + 0.5f);
	if (clip_n == CLIP_DEPTH) QWL_TableFull("nested clips (CLIP_DEPTH): the innermost stays until they unwind", CLIP_DEPTH);
	if (clip_n < CLIP_DEPTH) {
		clip_stack[clip_n].on = qwlui_clip_on;
		clip_stack[clip_n].x0 = qwlui_clip_x0; clip_stack[clip_n].y0 = qwlui_clip_y0;
		clip_stack[clip_n].x1 = qwlui_clip_x1; clip_stack[clip_n].y1 = qwlui_clip_y1;
	}
	clip_n++;
	if (qwlui_clip_on) {   // inside another
		x0 = max(x0, qwlui_clip_x0); y0 = max(y0, qwlui_clip_y0);
		x1 = min(x1, qwlui_clip_x1); y1 = min(y1, qwlui_clip_y1);
	}
	qwlui_clip_x0 = x0; qwlui_clip_y0 = y0;
	qwlui_clip_x1 = max(x0, x1); qwlui_clip_y1 = max(y0, y1);   // nothing in common: an empty clip
	qwlui_clip_on = true;
	UI_HitBounds(r);   // what's clipped away can't be pressed either
}

void UI_ClipEnd(void)
{
	if (clip_n <= 0) return;
	if (--clip_n < CLIP_DEPTH) {
		qwlui_clip_on = clip_stack[clip_n].on;
		qwlui_clip_x0 = clip_stack[clip_n].x0; qwlui_clip_y0 = clip_stack[clip_n].y0;
		qwlui_clip_x1 = clip_stack[clip_n].x1; qwlui_clip_y1 = clip_stack[clip_n].y1;
	}
	UI_HitBoundsEnd();
}

void QWLUI_ClipReset(void)
{
	clip_n = 0;
	qwlui_clip_on = false;
}

void UI_BlendAdd(void)
{
	Draw_SetAdditive(true);
}

void UI_BlendNormal(void)
{
	Draw_SetAdditive(false);
}

// Gamma compensation (UI_SetGammaComp): when what's drawn will go through the
// player's gamma / contrast after (a replay keeps their look), colours are
// pre-darkened by the inverse curve so they come out as meant.
static float comp_g = 0, comp_k = 1;

void UI_SetGammaComp(float gamma, float contrast)
{
	comp_g = gamma > 0 && (fabs(gamma - 1) > 0.01f || contrast > 1.01f) ? gamma : 0;
	comp_k = max(1.0f, contrast);
}

color_t QWLUI_Comp(color_t c)
{
	byte v[4];
	int i;
	if (!comp_g) return c;
	COLOR_TO_RGBA(c, v);
	for (i = 0; i < 3; i++) v[i] = (byte)bound(0, (int)(255 * pow(v[i] / 255.0, 1.0 / comp_g) / comp_k + 0.5), 255);
	return RGBA_TO_COLOR(v[0], v[1], v[2], v[3]);
}

// Draw_SAlphaSubPic2, trimmed to the clip: the source rect shrinks by the
// same fractions as the destination.
static void SubPicTint(float x, float y, mpic_t *p, int sx, int sy, int sw, int sh, float kx, float ky, float alpha);
static qbool pic_tinted;
static color_t pic_tint;
static float pic_fade = 1;   // the picture last found: how far it has faded in (SubPic applies it)

// Whether a pixel rect lies wholly off the screen or outside the clip: drawn
// for nothing, so skipped before any work (scrolled pages, sliding pages).
static qbool Culled(float x, float y, float w, float h)
{
	if (x + w <= 0 || y + h <= 0 || x >= qwl_ui.px_w || y >= qwl_ui.px_h) return true;
	return qwlui_clip_on && (x + w <= qwlui_clip_x0 || y + h <= qwlui_clip_y0 || x >= qwlui_clip_x1 || y >= qwlui_clip_y1);
}

// The same for a rect in canvas units.
static qbool RCulled(qwl_rect_t r)
{
	return Culled(SX(r.x), SY(r.y), SW(r.w), r.h * qwl_ui.s);
}

static void SubPic(float x, float y, mpic_t *p, int sx, int sy, int sw, int sh, float kx, float ky, float alpha)
{
	if (Culled(x, y, sw * kx, sh * ky)) return;
	alpha *= pic_fade;
	if (comp_g && !pic_tinted) {
		// compensated: through the tinted path, as white (scaled by the curve)
		pic_tint = COL_WHITE;
		pic_tinted = true;
		SubPicTint(x, y, p, sx, sy, sw, sh, kx, ky, alpha);
		pic_tinted = false;
		return;
	}
	if (pic_tinted) {
		SubPicTint(x, y, p, sx, sy, sw, sh, kx, ky, alpha);
		return;
	}
	if (qwlui_clip_on) {
		float w = sw * kx, h = sh * ky;
		float l = max(x, qwlui_clip_x0), t = max(y, qwlui_clip_y0), rr = min(x + w, qwlui_clip_x1), bb = min(y + h, qwlui_clip_y1);
		if (rr <= l || bb <= t) return;
		if (l > x || t > y || rr < x + w || bb < y + h) {
			int isx = sx + (int)floor((l - x) / kx + 0.5f), isy = sy + (int)floor((t - y) / ky + 0.5f);
			int isw = max(1, (int)floor((rr - l) / kx + 0.5f)), ish = max(1, (int)floor((bb - t) / ky + 0.5f));
			Draw_SAlphaSubPic2(l, t, p, isx, isy, isw, ish, (rr - l) / isw, (bb - t) / ish, alpha);
			return;
		}
	}
	Draw_SAlphaSubPic2(x, y, p, sx, sy, sw, sh, kx, ky, alpha);
}

// The same, tinted: the picture's colour multiplied by `tint` (white art
// takes the tint exactly). Goes through R_DrawImage, which carries a colour.
static void SubPicTint(float x, float y, mpic_t *p, int sx, int sy, int sw, int sh, float kx, float ky, float alpha)
{
	byte c[4];
	float w = sw * kx, h = sh * ky, ds = p->sh - p->sl, dt = p->th - p->tl;
	if (qwlui_clip_on) {
		float l = max(x, qwlui_clip_x0), t = max(y, qwlui_clip_y0), rr = min(x + w, qwlui_clip_x1), bb = min(y + h, qwlui_clip_y1);
		if (rr <= l || bb <= t) return;
		sx += (int)floor((l - x) / kx + 0.5f); sy += (int)floor((t - y) / ky + 0.5f);
		sw = max(1, (int)floor((rr - l) / kx + 0.5f)); sh = max(1, (int)floor((bb - t) / ky + 0.5f));
		x = l; y = t; w = rr - l; h = bb - t;
	}
	COLOR_TO_RGBA(QWLUI_Comp(pic_tint), c);
	c[3] = (byte)bound(0, alpha * c[3], 255);
	R_DrawImage(x, y, w, h, p->sl + ds * sx / p->width, p->tl + dt * sy / p->height, ds * sw / p->width, dt * sh / p->height,
	            c, false, p->texnum, false, false);
}

static void FillPx(float x, float y, float w, float h, color_t c)
{
	if (Culled(x, y, w, h)) return;
	c = QWLUI_Comp(c);
	if (qwlui_clip_on) {
		float l = max(x, qwlui_clip_x0), t = max(y, qwlui_clip_y0), rr = min(x + w, qwlui_clip_x1), bb = min(y + h, qwlui_clip_y1);
		if (rr <= l || bb <= t) return;
		x = l; y = t; w = rr - l; h = bb - t;
	}
	Draw_AlphaFillRGB(x, y, w, h, c);
}

static qbool ClipHides(float x, float y)
{
	return qwlui_clip_on && (x < qwlui_clip_x0 || x > qwlui_clip_x1 || y < qwlui_clip_y0 || y > qwlui_clip_y1);
}

// Where canvas x / y falls nearest a screen pixel's edge (in the transform
// now: a grow or a scale counts), as a canvas x / y again. What's laid out
// on these meets exactly: a fill (rasterised hard) and a nine-slice (drawn
// smooth at whatever fraction it's given) agree to the pixel, and a straight
// edge of a nine-slice is sharp.
float UI_SnapX(float x)
{
	return (float)floor(SX(x) + 0.5) / (qwl_ui.s * qwl_ui.xs) - qwl_ui.ox;
}

float UI_SnapY(float y)
{
	return (float)floor(SY(y) + 0.5) / qwl_ui.s - qwl_ui.oy;
}

qwl_rect_t UI_SnapRect(qwl_rect_t r)
{
	float x0 = UI_SnapX(r.x), y0 = UI_SnapY(r.y);
	return Rect(x0, y0, UI_SnapX(r.x + r.w) - x0, UI_SnapY(r.y + r.h) - y0);
}

void UI_Fill(qwl_rect_t r, color_t c)
{
	FillPx(SX(r.x), SY(r.y), SW(r.w), r.h * qwl_ui.s, c);
}

void UI_HLine(float x, float y, float w, color_t c)
{
	FillPx(SX(x), SY(y), SW(w), max(1.0f, qwl_ui.s), c);
}

static mpic_t *PicFor(const char *name);

void UI_Circle(float cx, float cy, float r, color_t c)
{
	mpic_t *p;
	if (Culled(SX(cx - r), SY(cy - r), 2 * r * qwl_ui.s, 2 * r * qwl_ui.s)) return;
	// a baked smooth disc, tinted (anti-aliased at any size); the engine's
	// polygon fill only when it's missing
	if ((p = PicFor("disc")) != NULL) {
		pic_tint = c; pic_tinted = true;
		SubPic(SX(cx - r), SY(cy - r), p, 0, 0, p->width, p->height, 2 * r * qwl_ui.s / p->width, 2 * r * qwl_ui.s / p->height, 1.0f);
		pic_tinted = false;
		return;
	}
	if (ClipHides(SX(cx), SY(cy))) return;
	Draw_AlphaCircleFillRGB(SX(cx), SY(cy), r * qwl_ui.s, c);
}

// Our own copies, mipmapped (qwl_picload.c; one in a pak: R_LoadUIPicImage),
// not the engine's pic cache, whose 2D atlas has no mipmaps. loaded: tried
// (pic.texnum may be invalid when the file is missing).
//
// An open-addressed hash table by name: a frame asks for hundreds of pictures,
// each found in a probe or two. An evicted entry leaves a tombstone, so the
// probe for a name stored after it still reaches it (a gap that ended the
// search used to load such a picture a second time, leaking the first).
#define PIC_SLOTS 2048   // power of two; ~600 pictures baked today
typedef struct { char *name; unsigned hash; qbool tomb; mpic_t pic; qbool ok, loading, soon; double used, ready; } qwl_pic_t;
static qwl_pic_t pics[PIC_SLOTS];

static unsigned PicHash(const char *s)
{
	unsigned h = 2166136261u;
	while (*s) { h ^= (unsigned char)*s++; h *= 16777619u; }
	return h;
}

static qwl_pic_t *PicEntry(const char *name, qbool create)
{
	unsigned h = PicHash(name), i, n;
	qwl_pic_t *tomb = NULL, *e;
	for (n = 0, i = h & (PIC_SLOTS - 1); n < PIC_SLOTS; n++, i = (i + 1) & (PIC_SLOTS - 1)) {
		e = &pics[i];
		if (e->name) {
			if (e->hash == h && !strcmp(e->name, name)) return e;
		}
		else if (e->tomb) { if (!tomb) tomb = e; }
		else break;   // never used: the name isn't stored
	}
	if (!create) return NULL;
	e = tomb ? tomb : (n < PIC_SLOTS ? &pics[i] : NULL);
	if (!e) {
		QWL_TableFull("pictures (PIC_SLOTS)", PIC_SLOTS);
		return NULL;
	}
	memset(e, 0, sizeof(*e));
	if (!(e->name = strdup(name))) return NULL;   // (callers pass va() buffers; no memory: no picture, the slot left unused)
	e->hash = h;
	return e;
}

// Whether a picture's name can make its path (gfx/qwl/<name>.png): ours are
// letters, digits, '_' '-' '.' in folders; one a server named (an avatar, a
// cover, a map ...) that isn't, ".." above all, is no picture (never asked
// for, so never a slot of the table either).
static qbool PicNameOk(const char *name)
{
	const char *c;
	if (!name[0] || name[0] == '/' || strstr(name, "..")) return false;
	for (c = name; *c; c++) {
		if (!isalnum((unsigned char)*c) && !strchr("_-./", *c)) return false;
	}
	return true;
}

// Every picture loads in the background (qwl_picload.c) and fades in when
// it lands: a page's first visit never waits on a disk, a decoder or an
// upload. now: wanted on this frame, ahead of what's only prefetched.
static mpic_t *PicAsk(const char *name, qbool now)
{
	qwl_pic_t *e = PicEntry(name, false);
	if (e) {
		e->used = curtime;
		if (e->loading && now && !e->soon) {   // prefetched (or the queue was full): wanted now
			e->soon = QWL_PicLoad_Request(QWL_PIC_UI, name, 0);
		}
		if (!e->ok) return NULL;   // loading, or missing
		pic_fade = e->ready > 0 ? (float)min(1.0, (UI_Now() - e->ready) / 0.18) : 1.0f;
		return &e->pic;
	}
	if (!PicNameOk(name) || !(e = PicEntry(name, true))) return NULL;
	e->used = curtime;
	e->loading = true;
	if (now) e->soon = QWL_PicLoad_Request(QWL_PIC_UI, name, 0);   // false (the queue's full): its next draw asks again
	else QWL_PicLoad_Prefetch(QWL_PIC_UI, name, 0);                // ...as a draw does if it's still waiting then
	return NULL;
}

static mpic_t *PicFor(const char *name)
{
	return PicAsk(name, true);
}

// Drops entry i; free_tex gives its texture back (not after a vid_restart,
// which already did).
static void PicDrop(int i, qbool free_tex)
{
	if (!pics[i].name) return;
	if (free_tex && pics[i].ok) R_DeleteTexture(&pics[i].pic.texnum);
	free(pics[i].name);
	pics[i].name = NULL;
	pics[i].ok = pics[i].loading = false;
	pics[i].tomb = true;
}

// Once a frame: hand what's decoded to the GPU, within a budget (a band of
// rows at a time, so even a 4K sheet never lands in one frame), and take
// what's in.
#define PIC_UPLOAD_BUDGET 0.002   // seconds a frame
void QWLUI_PumpPics(void)
{
	char name[MAX_QPATH];
	mpic_t pic;
	QWL_Model3D_Pump();   // models read in the background: in, their textures asked for
	QWL_PicLoad_Pump(PIC_UPLOAD_BUDGET);
	while (QWL_PicLoad_Take(name, sizeof(name), &pic)) {
		qwl_pic_t *e = PicEntry(name, false);
		if (!e || !e->loading) {   // dropped meanwhile (UI_ReloadPics)
			if (R_TextureReferenceIsValid(pic.texnum)) R_DeleteTexture(&pic.texnum);
			continue;
		}
		if (!R_TextureReferenceIsValid(pic.texnum)) {
			// no loose file: one in a pak, by the filesystem's search, else missing from now on
			mpic_t *p = R_LoadUIPicImage(va("gfx/qwl/%s.png", name));
			if (p) pic = *p;
		}
		e->loading = false;
		e->ok = R_TextureReferenceIsValid(pic.texnum);
		e->pic = pic;
		e->ready = UI_Now();   // its fade-in, on the UI clock
	}
}

void UI_Preload(const char *name)
{
	PicAsk(name, false);
}


// Pictures nothing has drawn for a while are released, read again on their
// next use (fading in, as the first time): a big one (an animation sheet, ~8
// MB of video memory and up) once idle EVICT_IDLE; the rest only while what's
// held runs past PIC_VRAM_BUDGET, the longest idle first, never one drawn in
// the last EVICT_IDLE_MIN (on the page that's up, or one just left). Run at
// the start of a frame, when the previous frame's batch is drawn. Main thread.
#define EVICT_PIXELS    (2048 * 1024)
#define EVICT_IDLE      30.0
#define EVICT_IDLE_MIN  10.0
#define EVICT_EVERY     2.0                       // seconds between passes
#define PIC_VRAM_BUDGET (256.0 * 1024 * 1024)     // bytes of pictures held, past which idle ones go
#define PIC_BYTES_PX    (4.0 * 4 / 3)             // a pixel's bytes: RGBA, its mipmaps a third more

static int Pic_LessUsed(const void *a, const void *b)
{
	double ua = pics[*(const int *)a].used, ub = pics[*(const int *)b].used;
	return ua < ub ? -1 : ua > ub;
}

void QWLUI_EvictIdlePics(void)
{
	static double next;
	static int idle[PIC_SLOTS];   // (a pass's scratch: the slots idle long enough to go)
	double held = 0;
	int i, n = 0;
	if (curtime < next) return;
	next = curtime + EVICT_EVERY;
	for (i = 0; i < PIC_SLOTS; i++) {
		const qwl_pic_t *e = &pics[i];
		double age = curtime - e->used, px = (double)e->pic.width * e->pic.height;
		if (!e->name || !e->ok) continue;
		if (px >= EVICT_PIXELS && age > EVICT_IDLE) {
			PicDrop(i, true);
			continue;
		}
		held += px * PIC_BYTES_PX;
		if (age > EVICT_IDLE_MIN) idle[n++] = i;
	}
	if (held <= PIC_VRAM_BUDGET || !n) return;
	qsort(idle, (size_t)n, sizeof(idle[0]), Pic_LessUsed);
	for (i = 0; i < n && held > PIC_VRAM_BUDGET; i++) {
		held -= (double)pics[idle[i]].pic.width * pics[idle[i]].pic.height * PIC_BYTES_PX;
		PicDrop(idle[i], true);
	}
}

// After a vid_restart, which freed every texture: every picture forgotten
// without giving its texture back, those on their way too (the loader drops
// what it had from before the restart; a draw asks again).
void QWLUI_ForgetPics(void)
{
	int i;
	for (i = 0; i < PIC_SLOTS; i++) {
		if (pics[i].name) free(pics[i].name);
		memset(&pics[i], 0, sizeof(pics[i]));   // a clean table: no tombstones
	}
}

// Every picture dropped, its texture given back; how many. One on its way
// lands in an empty table, and is given back then (QWLUI_PumpPics).
static int PicsFree(void)
{
	int i, n = 0;
	for (i = 0; i < PIC_SLOTS; i++) {
		if (pics[i].name) {
			if (pics[i].ok) R_DeleteTexture(&pics[i].pic.texnum);
			free(pics[i].name);
			n++;
		}
		memset(&pics[i], 0, sizeof(pics[i]));   // a clean table: no tombstones
	}
	return n;
}

void UI_ReloadPics(void)
{
	Com_Printf("qwl_reload: %d pictures will be re-read\n", PicsFree());
}

void UI_FreePics(void)
{
	PicsFree();
}

qbool UI_Stream(qwl_rect_t r, const char *name, float alpha)
{
	mpic_t *p;
	pic_fade = 1;
	if (RCulled(r)) return true;   // off screen: not decoded (its stream closes when idle)
	p = QWL_Stream_Frame(name);
	if (!p) return false;
	SubPic(SX(r.x), SY(r.y), p, 0, 0, p->width, p->height, SW(r.w) / p->width, r.h * qwl_ui.s / p->height, alpha);
	return true;
}

void UI_PicTint(qwl_rect_t r, const char *name, color_t tint, float alpha)
{
	pic_tint = tint; pic_tinted = true;
	UI_Pic(r, name, alpha);
	pic_tinted = false;
}

// A model read and its textures loading ahead of its first UI_Model
// (a page's prefetch), so that draw doesn't wait for them.
void UI_PreloadModel(const char *path)
{
	QWL_Model3D_Prefetch(path);
}

static float model_reflect;   // UI_ModelReflect: the next UI_Model's mirror in the floor
#define MODEL_SAMPLE 2.0f     // a model drawn at this many times the screen's pixels (smooth edges)...
static float model_sample = MODEL_SAMPLE;   // ...the next one's (UI_ModelSample)
static float model_lit = 1;   // UI_ModelLit: the next UI_Model's light, times its own

void UI_ModelReflect(float a)
{
	model_reflect = a;
}

// The next UI_Model at k times the screen's pixels, not MODEL_SAMPLE's: a
// screen of several (they share one offscreen atlas a frame) at 1, each sharp
// and all of them fitting.
void UI_ModelSample(float k)
{
	model_sample = k;
}

void UI_ModelLit(float k)
{
	model_lit = k;
}

// A model drawn live (qwl_model3d.h): standing with its foot at (fx, fy),
// in a square h canvas units a side (times zoom: brought closer, the picture
// stops at the screen's height and the camera narrows instead; zoom under 1:
// the same size, with room round it — the camera wider, the picture as much
// bigger — for a model turned up or down, past what fits h), turned yaw /
// pitch degrees; lit 0..1 is its light in colour `light` (0: a silhouette in
// `light`); pose how an animated model stands (NULL: at rest; a character's
// idle: UI_CharacterIdle). Drawn at MODEL_SAMPLE times the screen's pixels
// (UI_ModelSample: the next call's otherwise), for smooth edges. False when it
// can't be drawn, or isn't loaded yet (UI_PreloadModel).
qbool UI_Model(float fx, float fy, float h, const char *path, float yaw, float pitch, float zoom, color_t light, float lit, const qwl_model_pose_t *pose, float alpha)
{
	float reflect = model_reflect, sample = model_sample, lit_k = model_lit;
	float full = h * max(1, zoom), px, foot = 1, top, k;
	qwl_model_view_t view;
	qwl_rect_t r;
	mpic_t pic;
	byte rgba[4];

	model_sample = MODEL_SAMPLE;   // one call's, all of them (even one culled)
	model_reflect = 0;
	model_lit = 1;
	lit *= lit_k;
	pic_fade = 1;                  // (a picture's fade-in, not the last one found's)
	h = min(full, qwl_ui.ch);
	if (zoom < 1) h = min(h / max(zoom, 0.2f), qwl_ui.ch);   // room round it: the picture bigger (the camera wider, below)
	px = h * qwl_ui.s * sample;
	if (px < 4) return true;
	r = Rect(fx - h / 2, fy - h, h, h);
	if (RCulled(Rect(r.x - h, r.y - h, h * 3, h * 3))) return true;
	COLOR_TO_RGBA(light, rgba);
	view.yaw = yaw;
	view.pitch = pitch;
	view.zoom = full / h;   // (under 1: wider)
	view.light[0] = rgba[0] / 255.0f; view.light[1] = rgba[1] / 255.0f; view.light[2] = rgba[2] / 255.0f;
	view.lit = lit;
	view.pose = pose;
	view.mirror = false;
	if (reflect > 0 && lit > 0) {
		// its mirror in a polished floor (the model mirrored through the floor,
		// the same camera: QWL_Model3D_Draw's mirror), from the foot down, fading
		// out in bands, softened — laid a few times over itself a little apart,
		// more apart the further down (a cheap blur)
		static const float jx[5] = { 0, -1, 1, 0, 0 }, jy[5] = { 0, 0, 0, -1, 1 };
		const int bands = 10;
		qwl_model_view_t under = view;
		mpic_t mir;
		under.mirror = true;
		if (QWL_Model3D_Draw(path, (int)(px / 2), (int)(px / 2), &under, &mir, NULL)) {   // half as sharp: it's blurred, and the frame's atlas is shared
			int i, j, band = max(1, mir.height / 2 / bands);   // its upper half: the rest has faded
			float mk = SW(h) / mir.width;
			for (i = 0; i < bands; i++) {
				float u = (i + 0.5f) / bands, spread = h * (0.004f + 0.012f * u);
				for (j = 0; j < 5; j++)
					SubPic(SX(r.x + jx[j] * spread), SY(fy + i * band * h / mir.height + jy[j] * spread), &mir, 0, i * band, mir.width, band,
					       mk, h * qwl_ui.s / mir.height, reflect * alpha * (1 - u) * (1 - u) * 0.3f);
			}
		}
	}
	if (!QWL_Model3D_Draw(path, (int)px, (int)px, &view, &pic, &foot)) return false;
	top = fy - foot * h;
	k = SW(h) / pic.width;
	if (lit <= 0) {
		pic_tint = light; pic_tinted = true;
		SubPic(SX(r.x), SY(top), &pic, 0, 0, pic.width, pic.height, k, h * qwl_ui.s / pic.height, alpha);
		pic_tinted = false;
		return true;
	}
	SubPic(SX(r.x), SY(top), &pic, 0, 0, pic.width, pic.height, k, h * qwl_ui.s / pic.height, alpha);
	return true;
}

void UI_PicSpin(qwl_rect_t r, const char *name, float radians, color_t tint, float alpha)
{
	qbool clipped = qwlui_clip_on;

	if (RCulled(r)) return;
	if (ClipHides(SX(r.x + r.w / 2), SY(r.y + r.h / 2))) return;
	qwlui_clip_on = false;   // a turned quad can't be trimmed to the clip: drawn whole while its centre is inside
	Draw_SetImageSpin(radians);
	UI_PicTint(r, name, tint, alpha);
	Draw_SetImageSpin(0);
	qwlui_clip_on = clipped;
}

void UI_NineSliceTint(qwl_rect_t r, float radius, const char *name, color_t tint, float alpha)
{
	pic_tint = tint; pic_tinted = true;
	UI_NineSlice(r, radius, name, alpha);
	pic_tinted = false;
}

qbool UI_PicExists(const char *name)
{
	qwl_pic_t *e;
	if (PicFor(name)) return true;
	e = PicEntry(name, false);
	return e && e->loading;
}

float UI_PicAspect(const char *name)
{
	const mpic_t *p = PicFor(name);
	return p && p->width > 0 && p->height > 0 ? (float)p->width / p->height : 1.0f;
}


// The engine's line takes neither the overall alpha nor our colour
// compensation: both go into its colour here, as every other primitive has them.
void UI_Line(float x1, float y1, float x2, float y2, float thick, color_t c)
{
	byte v[4];
	float a;
	if (ClipHides(SX(x1), SY(y1)) || ClipHides(SX(x2), SY(y2))) return;
	COLOR_TO_RGBA(QWLUI_Comp(c), v);
	a = v[3] * Draw_MultiplyOverallAlpha(1.0f);   // (times 1: asks it, leaves it)
	v[3] = (byte)bound(0, (int)(a + 0.5f), 255);
	if (!v[3]) return;
	Draw_AlphaLineRGB(SX(x1), SY(y1), SX(x2), SY(y2), max(1.0f, thick * qwl_ui.s), RGBA_TO_COLOR(v[0], v[1], v[2], v[3]));
}

// A picture through a run of clips, one after another (QWLUI_StripsBegin, a
// QWLUI_Strip each, QWLUI_StripsEnd): the shape a clip can't cut square —
// rounded corners, slanted edges — drawn as strips a screen pixel tall, each
// cut to it at its height. Found once, placed once; each strip trimmed exactly
// as UI_ClipBegin would trim it (on whole pixels, inside any clip already on).
static struct { mpic_t *p; float x, y, kx, ky, fade; qbool tinted; color_t tint; } strips;

qbool QWLUI_StripsBegin(qwl_rect_t art, const char *name, const color_t *tint)
{
	strips.p = RCulled(art) ? NULL : PicFor(name);
	if (!strips.p) return false;
	strips.x = SX(art.x);
	strips.y = SY(art.y);
	strips.kx = SW(art.w) / strips.p->width;
	strips.ky = art.h * qwl_ui.s / strips.p->height;
	strips.fade = pic_fade;
	strips.tinted = tint != NULL;
	strips.tint = tint ? *tint : 0;
	return true;
}

void QWLUI_Strip(qwl_rect_t r, float alpha)
{
	qbool on = qwlui_clip_on;
	float o0 = qwlui_clip_x0, o1 = qwlui_clip_y0, o2 = qwlui_clip_x1, o3 = qwlui_clip_y1;
	float x0 = floorf(SX(r.x) + 0.5f), y0 = floorf(SY(r.y) + 0.5f);
	float x1 = floorf(SX(r.x + r.w) + 0.5f), y1 = floorf(SY(r.y + r.h) + 0.5f);
	if (!strips.p) return;
	if (on) {
		x0 = max(x0, o0); y0 = max(y0, o1);
		x1 = min(x1, o2); y1 = min(y1, o3);
	}
	qwlui_clip_on = true;
	qwlui_clip_x0 = x0; qwlui_clip_y0 = y0;
	qwlui_clip_x1 = max(x0, x1); qwlui_clip_y1 = max(y0, y1);
	pic_fade = strips.fade;
	pic_tint = strips.tint;
	pic_tinted = strips.tinted;
	SubPic(strips.x, strips.y, strips.p, 0, 0, strips.p->width, strips.p->height, strips.kx, strips.ky, alpha);
	pic_tinted = false;
	qwlui_clip_on = on;
	qwlui_clip_x0 = o0; qwlui_clip_y0 = o1; qwlui_clip_x1 = o2; qwlui_clip_y1 = o3;
}

void QWLUI_StripsEnd(void)
{
	strips.p = NULL;
}

void UI_Pic(qwl_rect_t r, const char *name, float alpha)
{
	mpic_t *p;
	if (RCulled(r)) return;
	p = PicFor(name);
	if (p) {
		SubPic(SX(r.x), SY(r.y), p, 0, 0, p->width, p->height,
		                   SW(r.w) / p->width, r.h * qwl_ui.s / p->height, alpha);
	}
}

// A plate's picture is the shape plus a baked margin for its shadow
// (qwl_assets.py plate()): the rect the whole picture takes for the shape at r.
static qbool PlateRect(qwl_rect_t r, const char *name, qwl_rect_t *out)
{
	mpic_t *p = PicFor(name);
	float m, sx, sy;
	if (!p) {
		return false;
	}
	m = p->height / 12.0f;
	sx = r.w / (p->width - 2 * m);
	sy = r.h / (p->height - 2 * m);
	*out = Rect(r.x - m * sx, r.y - m * sy, p->width * sx, p->height * sy);
	return true;
}

void UI_Plate(qwl_rect_t r, const char *name, float alpha)
{
	qwl_rect_t at;
	if (PlateRect(r, name, &at)) UI_Pic(at, name, alpha);
}

void UI_PlateTint(qwl_rect_t r, const char *name, color_t tint, float alpha)
{
	qwl_rect_t at;
	if (PlateRect(r, name, &at)) UI_PicTint(at, name, tint, alpha);
}

void UI_Sprite(qwl_rect_t r, const char *name, int frame, int cols, int frames, float alpha)
{
	mpic_t *p;
	int rows, cw, ch;
	if (RCulled(r)) return;
	p = PicFor(name);
	if (!p || cols < 1 || frames < 1) {
		return;
	}
	rows = (frames + cols - 1) / cols;
	cw = p->width / cols;
	ch = p->height / rows;
	frame = ((frame % frames) + frames) % frames;
	SubPic(SX(r.x), SY(r.y), p, (frame % cols) * cw, (frame / cols) * ch, cw, ch,
	                   SW(r.w) / cw, r.h * qwl_ui.s / ch, alpha);
}

// The same, tinted (white art in any colour).
void UI_SpriteTint(qwl_rect_t r, const char *name, int frame, int cols, int frames, color_t tint, float alpha)
{
	pic_tint = tint; pic_tinted = true;
	UI_Sprite(r, name, frame, cols, frames, alpha);
	pic_tinted = false;
}

// Frame f of an animation, on whichever of its sheets holds it (anim_pages
// spreads big ones over <name>, <name>-p1, ...).
static void AnimFrame(qwl_rect_t r, const char *name, const qwl_anim_def_t *d, int f, float alpha)
{
	int page, n;
	f = ((f % d->frames) + d->frames) % d->frames;
	if (!d->per_page) {
		UI_Sprite(r, name, f, d->cols, d->frames, alpha);
		return;
	}
	page = f / d->per_page;
	n = min(d->per_page, d->frames - page * d->per_page);
	UI_Sprite(r, page ? va("%s-p%d", name, page) : name, f % d->per_page, d->cols, n, alpha);
}

static const qwl_anim_def_t *AnimDef(const char *name)
{
	const qwl_anim_def_t *d;
	for (d = qwl_anim_defs; d->name; d++) {
		if (!strcmp(d->name, name)) return d;
	}
	return NULL;
}

qbool UI_AnimFrame(qwl_rect_t r, const char *name, int frame, float alpha)
{
	const qwl_anim_def_t *d = AnimDef(name);
	if (!d) return false;
	AnimFrame(r, name, d, frame, alpha);
	return true;
}

qbool UI_Anim(qwl_rect_t r, const char *name, double t0, qbool loop, float alpha)
{
	const qwl_anim_def_t *d = AnimDef(name);
	int f;
	if (!d) {
		return false;
	}
	f = (int)((curtime - t0) * d->fps);
	if (!loop) {
		if (f < 0 || f >= d->frames) return true; // outside its run: draw nothing
	}
	AnimFrame(r, name, d, f, alpha);
	return true;
}

// An avatar's cell in the atlases (avatar-atlas, avatar-atlas-sq): the default's if it's none of them.
static int AvatarCell(const char *avatar_id)
{
	char want[48];
	int i;
	if (!avatar_id || !avatar_id[0]) avatar_id = "default-1";
	if (!strncmp(avatar_id, "default-", 8)) snprintf(want, sizeof(want), "avatar-%s", avatar_id);
	else strlcpy(want, avatar_id, sizeof(want));
	for (i = 0; i < QWL_AVATAR_COUNT; i++) {
		if (!strcmp(qwl_avatar_ids[i], want)) break;
	}
	if (i == QWL_AVATAR_COUNT) {
		for (i = 0; i < QWL_AVATAR_COUNT && strcmp(qwl_avatar_ids[i], "avatar-default-1"); i++) {}
		if (i == QWL_AVATAR_COUNT) i = 0;
	}
	return i;
}

void UI_Avatar(qwl_rect_t r, const char *avatar_id, float alpha)
{
	if (RCulled(r)) return;
	UI_Sprite(r, "avatar-atlas", AvatarCell(avatar_id), QWL_AVATAR_COLS, QWL_AVATAR_COUNT, alpha);
}

// ...square, its corners soft (QWL_AVATAR_SQ_R of its side round).
void UI_AvatarSquare(qwl_rect_t r, const char *avatar_id, float alpha)
{
	if (RCulled(r)) return;
	UI_Sprite(r, "avatar-atlas-sq", AvatarCell(avatar_id), QWL_AVATAR_COLS, QWL_AVATAR_COUNT, alpha);
}

qbool UI_AnimBlend(qwl_rect_t r, const char *name, float alpha)
{
	const qwl_anim_def_t *d = AnimDef(name);
	double pos;
	int f;
	float k;
	if (!d) {
		return false;
	}
	pos = UI_AnimTime() * d->fps;
	f = (int)floor(pos);
	k = (float)(pos - f);
	AnimFrame(r, name, d, f, alpha * (1.0f - k));
	AnimFrame(r, name, d, f + 1, alpha * k);
	return true;
}

qbool UI_AnimBlendTint(qwl_rect_t r, const char *name, color_t tint, float alpha)
{
	qbool known;
	pic_tint = tint; pic_tinted = true;
	known = UI_AnimBlend(r, name, alpha);
	pic_tinted = false;
	return known;
}

// Rounded panel from a 3x3 slice of a baked 96px rounded square (rr-*.png
// solid, rim-*.png outline). radius is the displayed corner size.
void UI_NineSlice(qwl_rect_t r, float radius, const char *name, float alpha)
{
	mpic_t *p;
	int cs, mid;
	// on the screen: its corners keep their shape (the scale down, s), its run across takes any stretch (sx)
	float s = qwl_ui.s, sx = qwl_ui.s * qwl_ui.xs, x, y, w = r.w, h = r.h, cx, mw, mh, cr;
	if (RCulled(r)) return;
	p = PicFor(name);
	if (!p) {
		return;
	}
	x = SX(r.x);
	y = SY(r.y);
	cs = p->width / 3;
	mid = p->width - 2 * cs;
	radius = min(radius, min(w, h) / 2);
	cr = radius * s;                       // a corner, on the screen
	mw = w * sx - 2 * cr;
	mh = h * s - 2 * cr;
	cx = cr / cs;
	SubPic(x, y, p, 0, 0, cs, cs, cx, cx, alpha);
	SubPic(x + w * sx - cr, y, p, cs + mid, 0, cs, cs, cx, cx, alpha);
	SubPic(x, y + mh + cr, p, 0, cs + mid, cs, cs, cx, cx, alpha);
	SubPic(x + w * sx - cr, y + mh + cr, p, cs + mid, cs + mid, cs, cs, cx, cx, alpha);
	if (mw > 0) {
		SubPic(x + cr, y, p, cs, 0, mid, cs, mw / mid, cx, alpha);
		SubPic(x + cr, y + mh + cr, p, cs, cs + mid, mid, cs, mw / mid, cx, alpha);
	}
	if (mh > 0) {
		SubPic(x, y + cr, p, 0, cs, cs, mid, cx, mh / mid, alpha);
		SubPic(x + w * sx - cr, y + cr, p, cs + mid, cs, cs, mid, cx, mh / mid, alpha);
	}
	if (mw > 0 && mh > 0) {
		SubPic(x + cr, y + cr, p, cs, cs, mid, mid, mw / mid, mh / mid, alpha);
	}
}

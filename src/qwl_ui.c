/*
QWLeague UI framework: canvas, layout, primitives, text and widgets for the
start screen (menu_qwleague.c) and anything else drawn in the QWLeague style.

The engine's 2D API is textured quads, fills and circles; everything rounded,
faded or glowing is a PNG under gfx/qwl baked by tools/qwl_assets.py, drawn
here as a picture, a nine-slice or a "plate" (a picture that carries its own
shadow margin). Text uses two baked charsets with advance tables and
measured cap / baseline metrics (menu_qwleague_font.h, tools/qwl_charset.py),
which is what lets UI_TextBox centre a label exactly.

Commands: qwl_reload (re-read gfx/qwl after a re-bake, no restart).
Cvars:    qwl_ui_scale (UI size; smaller = more room).
*/

#include "quakedef.h"
#include "r_texture.h"
#include "common_draw.h"
#include "qwl_ui.h"
#include "qwl_host.h"
#include "menu_qwleague_font.h"
#include "qwl_anims.h"
#include "qwl_avatars.h"
#include "qwl_stream.h"
#include "qwl_model3d.h"
#include "r_matrix.h"
#include "r_draw.h"
#include "qwl_text.h"
#include "qwl_picload.h"
#include <ctype.h>

// the scale stack (UI_ScaleBegin)
#define SCALE_DEPTH 4
#define WP_GROW 12.0f  // the most a press-able grows across, canvas units: a long row's few pixels
static struct { float s, ox, oy, k, xs; } scale_stack[SCALE_DEPTH];
static int scale_n;

extern int menuwidth, menuheight;

qwl_ui_t qwl_ui = { 1, 1280, 720, 0, 0, 0, -1, -1 };

// UI size. 1 = a 720-unit canvas filling the window; smaller values shrink
// every element and open the layout up (~0.75 matches the web at 4K).

// ---------------------------------------------------------------------------
// frame + hit regions

typedef struct { int id; qwl_rect_t r; qbool backdrop; } qwl_region_t;
static qwl_region_t regions[256];
static int          region_count;

static void EvictIdlePics(void);
static void ForgetPics(void);
static void PumpPics(void);

void UI_BeginFrame(void)
{
	// a vid_restart (fullscreen <-> windowed, resolution, renderer) frees every
	// picture: the cached pointers would draw whatever reuses that memory
	extern int vid_restart_count;
	static int seen_restart = -1;
	if (seen_restart != vid_restart_count) {
		if (seen_restart >= 0) ForgetPics();
		seen_restart = vid_restart_count;
	}
	EvictIdlePics();
	PumpPics();
	QWL_Stream_Tick();

	// Draw in real pixels whatever the player's vid_conwidth / scr_scaleMenu:
	// the engine snaps 2D to whole units of its own space, which on a 560x350
	// console is a 7-pixel grid at 4K. UI_FinishFrame puts the engine's back.
	qwl_ui.px_w = VID_RenderWidth2D();
	qwl_ui.px_h = VID_RenderHeight2D();
	R_OrthographicProjection(0, qwl_ui.px_w, qwl_ui.px_h, 0, -99999, 99999);
	qwl_ui.ch = 720.0f / bound(0.5f, qwl_ui_scale.value, 1.25f);
	qwl_ui.s = qwl_ui.px_h / qwl_ui.ch;
	qwl_ui.k = qwl_ui.xs = 1;
	qwl_ui.cw = qwl_ui.px_w / qwl_ui.s;
	qwl_ui.ox = qwl_ui.oy = 0;
	scale_n = 0;   // a scale left open last frame (it shouldn't be) ends with it
	Draw_SetAdditive(false);
	region_count = 0;
}

void UI_FinishFrame(void)
{
	Draw_SetAdditive(false);   // the game's HUD draws after
	R_OrthographicProjection(0, menuwidth, menuheight, 0, -99999, 99999);
}

void UI_EndFrame(void)
{
	int i;
	qwl_ui.hover = 0;
	qwl_ui.hover_backdrop = false;
	if (qwl_ui.mx < 0) {
		return;
	}
	// last registered wins: later widgets draw on top
	for (i = region_count - 1; i >= 0; i--) {
		const qwl_rect_t *r = &regions[i].r;
		if (qwl_ui.mx >= r->x && qwl_ui.my >= r->y && qwl_ui.mx <= r->x + r->w && qwl_ui.my <= r->y + r->h) {
			qwl_ui.hover = regions[i].id;
			qwl_ui.hover_backdrop = regions[i].backdrop;
			return;
		}
	}
}

void UI_SetMouse(float vid_x, float vid_y)
{
	qwl_ui.mx = vid_x / (float)vid.width * qwl_ui.cw;
	qwl_ui.my = vid_y / (float)vid.height * qwl_ui.ch;
	UI_EndFrame(); // re-resolve against this frame's regions
}

int UI_Hover(void)
{
	return qwl_ui.hover;
}

// Hit bounds (UI_HitBounds, and every UI_ClipBegin): regions are trimmed to
// them, so what is half scrolled out answers for the half still showing and
// the hidden half can't take a click meant for a bar above or below.
static qbool      hit_on;
static qwl_rect_t hit_r;   // translated, as regions are

// r as the frame's own canvas has it: the offset, then the scale (a region
// is matched to the pointer there).
qwl_rect_t UI_ToBase(qwl_rect_t r)
{
	float kx = qwl_ui.k * qwl_ui.xs;
	return Rect((r.x + qwl_ui.ox) * kx, (r.y + qwl_ui.oy) * qwl_ui.k, r.w * kx, r.h * qwl_ui.k);
}

void UI_HitBounds(qwl_rect_t r)
{
	hit_r = UI_ToBase(r);
	hit_on = true;
}

void UI_HitBoundsEnd(void)
{
	hit_on = false;
}

static void Region(int id, qwl_rect_t r, qbool backdrop)
{
	if (qwl_ui.inert || region_count >= (int)(sizeof(regions) / sizeof(regions[0]))) return;
	r = UI_ToBase(r);
	if (hit_on) {
		float x0 = max(r.x, hit_r.x), y0 = max(r.y, hit_r.y);
		float x1 = min(r.x + r.w, hit_r.x + hit_r.w), y1 = min(r.y + r.h, hit_r.y + hit_r.h);
		if (x1 <= x0 || y1 <= y0) return;   // wholly outside: nothing to press
		r = Rect(x0, y0, x1 - x0, y1 - y0);
	}
	regions[region_count].id = id;
	regions[region_count].r = r;
	regions[region_count].backdrop = backdrop;
	region_count++;
}

void UI_Region(int id, qwl_rect_t r)
{
	Region(id, r, false);
}

// A region that takes the clicks over r without being something to press (a
// modal's dimmed ground, a panel's own body): no hover feedback.
void UI_Backdrop(int id, qwl_rect_t r)
{
	Region(id, r, true);
}

float UI_Ease(float cur, float target, float dt, float speed)
{
	float t = 1.0f - (float)exp(-speed * dt);
	return cur + (target - cur) * t;
}

// ---------------------------------------------------------------------------
// rects

qwl_rect_t Rect(float x, float y, float w, float h)
{
	qwl_rect_t r;
	r.x = x; r.y = y; r.w = w; r.h = h;
	return r;
}

qwl_rect_t RInset(qwl_rect_t r, float d) { return Rect(r.x + d, r.y + d, r.w - 2 * d, r.h - 2 * d); }
qwl_rect_t RInsetXY(qwl_rect_t r, float dx, float dy) { return Rect(r.x + dx, r.y + dy, r.w - 2 * dx, r.h - 2 * dy); }
qwl_rect_t ROffset(qwl_rect_t r, float dx, float dy) { return Rect(r.x + dx, r.y + dy, r.w, r.h); }
qwl_rect_t RCentered(qwl_rect_t in, float w, float h) { return Rect(in.x + (in.w - w) / 2, in.y + (in.h - h) / 2, w, h); }

qwl_rect_t RCutLeft(qwl_rect_t *r, float w, float gap)
{
	qwl_rect_t out = Rect(r->x, r->y, w, r->h);
	r->x += w + gap; r->w -= w + gap;
	return out;
}

qwl_rect_t RCutRight(qwl_rect_t *r, float w, float gap)
{
	qwl_rect_t out = Rect(r->x + r->w - w, r->y, w, r->h);
	r->w -= w + gap;
	return out;
}

qwl_rect_t RCutTop(qwl_rect_t *r, float h, float gap)
{
	qwl_rect_t out = Rect(r->x, r->y, r->w, h);
	r->y += h + gap; r->h -= h + gap;
	return out;
}

qwl_rect_t RCutBottom(qwl_rect_t *r, float h, float gap)
{
	qwl_rect_t out = Rect(r->x, r->y + r->h - h, r->w, h);
	r->h -= h + gap;
	return out;
}

qwl_rect_t RCol(qwl_rect_t r, int n, float gap, int i)
{
	float w = (r.w - gap * (n - 1)) / n;
	return Rect(r.x + i * (w + gap), r.y, w, r.h);
}

qwl_rect_t RCell(qwl_rect_t r, int cols, int rows, float gap, int i)
{
	float w = (r.w - gap * (cols - 1)) / cols, h = (r.h - gap * (rows - 1)) / rows;
	return Rect(r.x + (i % cols) * (w + gap), r.y + (i / cols) * (h + gap), w, h);
}

// ---------------------------------------------------------------------------
// primitives

#define SX(v) (((v) + qwl_ui.ox) * qwl_ui.s * qwl_ui.xs)
#define SW(v) ((v) * qwl_ui.s * qwl_ui.xs)   // a width, on the screen
#define SY(v) (((v) + qwl_ui.oy) * qwl_ui.s)

// Software clipping (UI_ClipBegin / UI_ClipEnd), in menu units: every image,
// fill and glyph is trimmed before it's queued. (The engine's scissor can't be
// used: 2D is batched and drawn at the end of the frame, and drawing the batch
// early corrupts what's already queued.)
static qbool clip_on;
static float clip_x0, clip_y0, clip_x1, clip_y1;

void UI_ClipBegin(qwl_rect_t r)
{
	// on whole pixels, as a scissor is: an edge partway through a pixel left
	// that row half drawn over what was there (a seam where a band repaints)
	clip_x0 = floorf(SX(r.x) + 0.5f); clip_y0 = floorf(SY(r.y) + 0.5f);
	clip_x1 = floorf(SX(r.x + r.w) + 0.5f); clip_y1 = floorf(SY(r.y + r.h) + 0.5f);
	clip_on = true;
	UI_HitBounds(r);   // what's clipped away can't be pressed either
}

void UI_ClipEnd(void)
{
	clip_on = false;
	UI_HitBoundsEnd();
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

static color_t Comp(color_t c)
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
	return clip_on && (x + w <= clip_x0 || y + h <= clip_y0 || x >= clip_x1 || y >= clip_y1);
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
	if (clip_on) {
		float w = sw * kx, h = sh * ky;
		float l = max(x, clip_x0), t = max(y, clip_y0), rr = min(x + w, clip_x1), bb = min(y + h, clip_y1);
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
	if (clip_on) {
		float l = max(x, clip_x0), t = max(y, clip_y0), rr = min(x + w, clip_x1), bb = min(y + h, clip_y1);
		if (rr <= l || bb <= t) return;
		sx += (int)floor((l - x) / kx + 0.5f); sy += (int)floor((t - y) / ky + 0.5f);
		sw = max(1, (int)floor((rr - l) / kx + 0.5f)); sh = max(1, (int)floor((bb - t) / ky + 0.5f));
		x = l; y = t; w = rr - l; h = bb - t;
	}
	COLOR_TO_RGBA(Comp(pic_tint), c);
	c[3] = (byte)bound(0, alpha * c[3], 255);
	R_DrawImage(x, y, w, h, p->sl + ds * sx / p->width, p->tl + dt * sy / p->height, ds * sw / p->width, dt * sh / p->height,
	            c, false, p->texnum, false, false);
}

static void FillPx(float x, float y, float w, float h, color_t c)
{
	if (Culled(x, y, w, h)) return;
	c = Comp(c);
	if (clip_on) {
		float l = max(x, clip_x0), t = max(y, clip_y0), rr = min(x + w, clip_x1), bb = min(y + h, clip_y1);
		if (rr <= l || bb <= t) return;
		x = l; y = t; w = rr - l; h = bb - t;
	}
	Draw_AlphaFillRGB(x, y, w, h, c);
}

static qbool ClipHides(float x, float y)
{
	return clip_on && (x < clip_x0 || x > clip_x1 || y < clip_y0 || y > clip_y1);
}

void UI_Fill(qwl_rect_t r, color_t c)
{
	FillPx(SX(r.x), SY(r.y), SW(r.w), r.h * qwl_ui.s, c);
}

void UI_HLine(float x, float y, float w, color_t c)
{
	FillPx(SX(x), SY(y), SW(w), max(1.0f, qwl_ui.s), c);
}

void UI_VLine(float x, float y, float h, color_t c)
{
	FillPx(SX(x), SY(y), max(1.0f, qwl_ui.s), h * qwl_ui.s, c);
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

void UI_Ring(float cx, float cy, float r, float thick, color_t c)
{
	if (ClipHides(SX(cx), SY(cy)) || Culled(SX(cx - r - thick), SY(cy - r - thick), 2 * (r + thick) * qwl_ui.s, 2 * (r + thick) * qwl_ui.s)) return;
	Draw_AlphaCircleOutlineRGB(SX(cx), SY(cy), r * qwl_ui.s, max(1.0f, thick * qwl_ui.s), c);
}

// Our own copies, loaded mipmapped (R_LoadUIPicImage): not the engine's pic
// cache, whose 2D atlas has no mipmaps. loaded: tried (pic.texnum may be
// invalid when the file is missing).
//
// An open-addressed hash table by name: a frame asks for hundreds of pictures,
// each found in a probe or two. An evicted entry leaves a tombstone, so the
// probe for a name stored after it still reaches it (a gap that ended the
// search used to load such a picture a second time, leaking the first).
#define PIC_SLOTS 2048   // power of two; ~600 pictures baked today
typedef struct { char *name; unsigned hash; qbool tomb; mpic_t pic; qbool ok, loading; double used, ready; } qwl_pic_t;
static qwl_pic_t pics[PIC_SLOTS];

static unsigned PicHash(const char *s)
{
	unsigned h = 2166136261u;
	while (*s) { h ^= (unsigned char)*s++; h *= 16777619u; }
	return h;
}

// The big art loads in the background (qwl_picload.c) and fades in when it
// lands; small chrome (icons, nine-slices, glows) is read right away.
static qbool PicAsync(const char *name)
{
	static const char *heavy[] = { "tourn/", "clipthumb/", "clipround/", "covers/", "frames/", "ach/", "mastery/",
	                               "relics/", "items/", "banner/", "hero-", "land-", "bg-", "season-banner", "anim-", "aura-",
	                               "ring-arc", "flank-", "clips-bg", "relic-", "mapshot/" };
	int i;
	for (i = 0; i < (int)(sizeof(heavy) / sizeof(heavy[0])); i++) if (!strncmp(name, heavy[i], strlen(heavy[i]))) return true;
	return false;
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
	if (!e) return NULL;   // table full (raise PIC_SLOTS)
	memset(e, 0, sizeof(*e));
	e->name = strdup(name); // callers pass va() buffers
	e->hash = h;
	return e;
}

static mpic_t *PicFor(const char *name)
{
	qwl_pic_t *e = PicEntry(name, false);
	mpic_t *p;
	if (e) {
		e->used = curtime;
		if (!e->ok) return NULL;   // loading, or missing
		pic_fade = e->ready > 0 ? (float)min(1.0, (curtime - e->ready) / 0.18) : 1.0f;
		return &e->pic;
	}
	if (!(e = PicEntry(name, true))) return NULL;
	e->used = curtime;
	if (PicAsync(name)) {
		// there? then decode it behind the frame; it shows when it's in
		char path[MAX_OSPATH];
		FILE *f;
		snprintf(path, sizeof(path), "%s/gfx/qwl/%s.png", com_gamedir, name);
		if ((f = fopen(path, "rb")) != NULL) {
			fclose(f);
			e->loading = true;
			QWL_PicLoad_Request(name);
		}
		return NULL;
	}
	p = R_LoadUIPicImage(va("gfx/qwl/%s.png", name));
	e->ok = p != NULL;
	if (p) e->pic = *p;
	pic_fade = 1;
	return e->ok ? &e->pic : NULL;
}

// Once a frame: upload what the decoder finished, a few at a time (a budget of
// pixels, so a burst of big art never lands in one frame).
static void PumpPics(void)
{
	char name[64];
	byte *data;
	int w, h, n = 0;
	qbool alpha;
	double pixels = 0;
	while (n < 4 && pixels < 4.5e6 && QWL_PicLoad_Take(name, sizeof(name), &data, &w, &h, &alpha)) {
		qwl_pic_t *e = PicEntry(name, false);
		if (e && e->loading && data) {
			mpic_t *p = R_UploadUIPicPixels(name, data, w, h, alpha);
			e->loading = false;
			e->ok = p != NULL;
			if (p) e->pic = *p;
			e->ready = curtime;
			pixels += (double)w * h;
			n++;
		}
		else if (e && e->loading) e->loading = false;   // failed: missing from now on
		if (data) Q_free(data);
	}
}

void UI_Preload(const char *name)
{
	PicFor(name);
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

// Big pictures (animation sheets, ~8 MB of video memory and up) that nothing
// has drawn for a while are released; they're read again on their next use.
// Run at the start of a frame, when the previous frame's batch is drawn.
#define EVICT_PIXELS (2048 * 1024)
#define EVICT_IDLE   30.0
static void EvictIdlePics(void)
{
	static double next;
	int i;
	if (curtime < next) return;
	next = curtime + 2.0;
	for (i = 0; i < (int)(sizeof(pics) / sizeof(pics[0])); i++) {
		if (pics[i].name && pics[i].ok && pics[i].pic.width * pics[i].pic.height >= EVICT_PIXELS && curtime - pics[i].used > EVICT_IDLE) {
			PicDrop(i, true);
		}
	}
}

static void ForgetPics(void)
{
	int i;
	for (i = 0; i < PIC_SLOTS; i++) {
		if (pics[i].name) free(pics[i].name);
		memset(&pics[i], 0, sizeof(pics[i]));   // a clean table: no tombstones
	}
}

void UI_ReloadPics(void)
{
	int i, n = 0;
	for (i = 0; i < PIC_SLOTS; i++) {
		if (pics[i].name) {
			if (pics[i].ok) R_DeleteTexture(&pics[i].pic.texnum);
			free(pics[i].name);
			n++;
		}
		memset(&pics[i], 0, sizeof(pics[i]));
	}
	Com_Printf("qwl_reload: %d pictures will be re-read\n", n);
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

// A model drawn live (qwl_model3d.h): standing with its foot at (fx, fy),
// in a square h canvas units a side (times zoom: brought closer, the picture
// stops at the screen's height and the camera narrows instead), turned yaw /
// pitch degrees; lit 0..1 is its light in colour `light` (0: a silhouette in
// `light`), and a faint reflection hangs under its foot. Drawn at twice the
// screen's pixels, for smooth edges. False when it can't be drawn.
qbool UI_Model(float fx, float fy, float h, const char *path, float yaw, float pitch, float zoom, color_t light, float lit, float alpha)
{
	float full = h * max(1, zoom), px, foot = 1, top, k;
	qwl_model_view_t view;
	qwl_rect_t r;
	mpic_t pic, flip;
	byte rgba[4];
	int i;

	h = min(full, qwl_ui.ch);
	px = h * qwl_ui.s * 2;
	if (px < 4) return true;
	r = Rect(fx - h / 2, fy - h, h, h);
	if (RCulled(Rect(r.x - h, r.y - h, h * 3, h * 3))) return true;
	COLOR_TO_RGBA(light, rgba);
	view.yaw = yaw;
	view.pitch = pitch;
	view.zoom = full / h;
	view.light[0] = rgba[0] / 255.0f; view.light[1] = rgba[1] / 255.0f; view.light[2] = rgba[2] / 255.0f;
	view.lit = lit;
	if (!QWL_Model3D_Draw(path, (int)px, (int)px, &view, &pic, &foot)) return false;
	top = fy - foot * h;
	k = SW(h) / pic.width;
	if (lit <= 0) {
		pic_tint = light; pic_tinted = true;
		SubPic(SX(r.x), SY(top), &pic, 0, 0, pic.width, pic.height, k, h * qwl_ui.s / pic.height, alpha);
		pic_tinted = false;
		return true;
	}
	// the reflection: the picture upside down from the foot, fading in three steps
	flip = pic;
	flip.tl = pic.th; flip.th = pic.tl;
	for (i = 0; i < 3; i++) {
		int band = (int)(pic.height * 0.12f), sy = (int)((1 - foot) * pic.height) + i * band;
		if (sy + band > pic.height) break;
		SubPic(SX(r.x), SY(fy + i * band * h / pic.height), &flip, 0, sy, pic.width, band, k, h * qwl_ui.s / pic.height,
		       (0.22f - 0.07f * i) * lit * alpha);
	}
	SubPic(SX(r.x), SY(top), &pic, 0, 0, pic.width, pic.height, k, h * qwl_ui.s / pic.height, alpha);
	return true;
}

void UI_PicSpin(qwl_rect_t r, const char *name, float radians, color_t tint, float alpha)
{
	qbool clipped = clip_on;

	if (RCulled(r)) return;
	if (ClipHides(SX(r.x + r.w / 2), SY(r.y + r.h / 2))) return;
	clip_on = false;   // a turned quad can't be trimmed to the clip: drawn whole while its centre is inside
	Draw_SetImageSpin(radians);
	UI_PicTint(r, name, tint, alpha);
	Draw_SetImageSpin(0);
	clip_on = clipped;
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


void UI_Line(float x1, float y1, float x2, float y2, float thick, color_t c)
{
	if (ClipHides(SX(x1), SY(y1)) || ClipHides(SX(x2), SY(y2))) return;
	Draw_AlphaLineRGB(SX(x1), SY(y1), SX(x2), SY(y2), max(1.0f, thick * qwl_ui.s), c);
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

void UI_Plate(qwl_rect_t r, const char *name, float alpha)
{
	mpic_t *p = PicFor(name);
	float m, sx, sy;
	if (!p) {
		return;
	}
	m = p->height / 12.0f;                 // baked margin, see qwl_assets.py plate()
	sx = r.w / (p->width - 2 * m);
	sy = r.h / (p->height - 2 * m);
	UI_Pic(Rect(r.x - m * sx, r.y - m * sy, p->width * sx, p->height * sy), name, alpha);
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

void UI_Avatar(qwl_rect_t r, const char *avatar_id, float alpha)
{
	char want[48];
	int i;
	if (RCulled(r)) return;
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
	UI_Sprite(r, "avatar-atlas", i, QWL_AVATAR_COLS, QWL_AVATAR_COUNT, alpha);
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
	pos = curtime * d->fps;
	f = (int)floor(pos);
	k = (float)(pos - f);
	AnimFrame(r, name, d, f, alpha * (1.0f - k));
	AnimFrame(r, name, d, f + 1, alpha * k);
	return true;
}


// Rounded panel from a 3x3 slice of a baked 96px rounded square (rr-*.png
// solid, rim-*.png outline). radius is the displayed corner size.
void UI_NineSlice(qwl_rect_t rc, float r, const char *name, float alpha)
{
	mpic_t *p;
	int cs, mid;
	// on the screen: its corners keep their shape (the scale down, s), its run across takes any stretch (sx)
	float s = qwl_ui.s, sx = qwl_ui.s * qwl_ui.xs, x, y, w = rc.w, h = rc.h, cx, mw, mh, cr;
	if (RCulled(rc)) return;
	p = PicFor(name);
	if (!p) {
		return;
	}
	x = SX(rc.x);
	y = SY(rc.y);
	cs = p->width / 3;
	mid = p->width - 2 * cs;
	r = min(r, min(w, h) / 2);
	cr = r * s;                       // a corner, on the screen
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

// ---------------------------------------------------------------------------
// text

// The UI's two fonts, each baked at five sizes (tools/qwl_charset.py) and
// loaded into charset slots of their own — a player's gl_consolefont (their
// config) can't touch the UI's text, and the UI never changes theirs. Text
// is drawn from the smallest size at least as big as it is on screen: small
// text from small, FreeType-hinted letters instead of the 64px set shrunk.
#define QWL_FONT_SIZES 5
static const int font_cells[QWL_FONT_SIZES] = { 64, 48, 32, 24, 16 };
static const int font_slots[2][QWL_FONT_SIZES] = {
	{ 0xE2, 0xE3, 0xE4, 0xE5, 0xE6 },                   // F_BODY
	{ QWL_DISPLAY_CHARSET, 0xE7, 0xE8, 0xE9, 0xEA },    // F_DISPLAY
};

static qbool FontLoaded(int f, int i)
{
	return R_TextureReferenceIsValid(char_textures[font_slots[f][i]].master);
}

// Loads (lazily; a vid_restart drops them) and returns the slot to draw
// with, or -1 when no size of this font is available.
static int FontSlot(qwl_font_t font, float cell_px)
{
	static double last_try[2][QWL_FONT_SIZES];
	int f = font == F_DISPLAY ? 1 : 0, want = 0, i;
	for (i = 0; i < QWL_FONT_SIZES; i++) {
		if (font_cells[i] >= cell_px * 0.97f) want = i;      // cells shrink along the list
	}
	if (!FontLoaded(f, want) && (last_try[f][want] == 0 || curtime - last_try[f][want] > 2.0)) {
		const char *base = f ? "qwleague-display" : (qwl_font.string[0] ? qwl_font.string : "qwleague");
		last_try[f][want] = curtime;
		R_LoadCharsetImage(font_cells[want] == 64 ? va("textures/charsets/%s", base) : va("textures/charsets/%s-%d", base, font_cells[want]),
		                   va("pic:charset-qwl-%d-%d", f, font_cells[want]),
		                   TEX_ALPHA | TEX_NOCOMPRESS | TEX_NOSCALE | TEX_NO_TEXTUREMODE | TEX_MIPMAP, &char_textures[font_slots[f][want]]);
	}
	if (FontLoaded(f, want)) return font_slots[f][want];
	for (i = 0; i < QWL_FONT_SIZES; i++) {                  // meanwhile, any size that is in
		if (FontLoaded(f, i)) return font_slots[f][i];
	}
	return -1;
}

qwl_text_t TS(qwl_font_t f, float px, float track, color_t c)
{
	qwl_text_t t;
	t.font = f; t.px = px; t.track = track; t.color = c; t.upper = false;
	return t;
}
qwl_text_t TBody(float px, color_t c)  { return TS(F_BODY, px, 0, c); }
qwl_text_t TLabel(float px, color_t c) { qwl_text_t t = TS(F_DISPLAY, px, 0.3f, c); t.upper = true; return t; }
qwl_text_t THead(float px, color_t c)  { qwl_text_t t = TS(F_DISPLAY, px, 0.03f, c); t.upper = true; return t; }

// Text is never set smaller than this many real pixels per em: sizes are in
// canvas units, tuned at 4K, and an 8-unit label at 1080p would be a 9px font
// with 6px capitals. Measuring and drawing both go through Px(), so layout
// widths follow and nothing overlaps.
#define QWL_MIN_TEXT_PX 11.0f
static float Px(qwl_text_t t) { return max(t.px, QWL_MIN_TEXT_PX / qwl_ui.s); }

static float CapTop(qwl_text_t t)   { return (t.font == F_DISPLAY ? QWL_DISPLAY_CAP_TOP : QWL_FONT_CAP_TOP) * Px(t); }
static float Baseline(qwl_text_t t) { return (t.font == F_DISPLAY ? QWL_DISPLAY_BASELINE : QWL_FONT_BASELINE) * Px(t); }
float UI_CapHeight(qwl_text_t t)    { return Baseline(t) - CapTop(t); }

// The web's text is UTF-8; our fonts are ASCII. Typographic characters get
// their ASCII stand-ins (ellipsis, quotes, dashes) and Latin-1 letters lose
// their accents, so a tagline reads "tourn..." rather than "tourn???".
static const char *Plain(const char *str)
{
	static char buf[4][512];
	static int slot;
	const unsigned char *s = (const unsigned char *)str;
	char *o;
	int n = 0;
	for (; *s; s++) if (*s >= 128) break;
	if (!*s) return str;                                    // ASCII already: the common case
	o = buf[slot = (slot + 1) & 3];
	s = (const unsigned char *)str;
	while (*s && n < 508) {
		unsigned c = *s;
		if (c < 128) { o[n++] = (char)c; s++; continue; }
		if ((c & 0xE0) == 0xC0 && (s[1] & 0xC0) == 0x80) { c = ((c & 0x1F) << 6) | (s[1] & 0x3F); s += 2; }
		else if ((c & 0xF0) == 0xE0 && (s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80) { c = ((c & 0x0F) << 12) | ((s[1] & 0x3F) << 6) | (s[2] & 0x3F); s += 3; }
		else { s++; while ((*s & 0xC0) == 0x80) s++; o[n++] = '?'; continue; }
		if (c == 0x2026) { o[n++] = '.'; o[n++] = '.'; o[n++] = '.'; }
		else if (c == 0x2018 || c == 0x2019 || c == 0x00B4) o[n++] = '\'';
		else if (c == 0x201C || c == 0x201D) o[n++] = '"';
		else if (c == 0x2013 || c == 0x2014 || c == 0x2212) o[n++] = '-';
		else if (c == 0x00A0) o[n++] = ' ';
		else if (c >= 0xC0 && c <= 0xFF) o[n++] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty"[c - 0xC0];
		else o[n++] = '?';
	}
	o[n] = '\0';
	return o;
}

const char *UI_Upper(const char *str)
{
	static char buf[16][256];   // rotating: a result stays good for the next 15 calls
	static int slot;
	char *out = buf[slot = (slot + 1) & 15];
	int i;
	for (i = 0; str[i] && i < 255; i++) out[i] = (char)toupper((unsigned char)str[i]);
	out[i] = '\0';
	return out;
}

static float Advance(qwl_text_t t, unsigned char ch)
{
	if (ch < 32 || ch > 126) ch = '?';
	return (t.font == F_DISPLAY ? qwl_display_adv : qwl_font_adv)[ch - 32] * Px(t) + t.track * Px(t);
}

float UI_TextWidth(qwl_text_t t, const char *str)
{
	float w = 0;
	str = Plain(str);
	if (t.upper) str = UI_Upper(str);
	for (; *str; str++) w += Advance(t, (unsigned char)*str);
	return w > 0 ? w - t.track * Px(t) : 0;
}

static float Baseline(qwl_text_t t);

// Raw draw with the charset cell's top at y. Text is rasterised at its exact
// pixel size (qwl_text.c, FreeType) and every glyph placed 1:1 on whole pixels
// from the font's own baseline and bearings — the way a browser draws text.
// The baked charsets are the fallback when FreeType / the font files aren't
// there.
static void DrawCells(float x, float y, qwl_text_t t, const char *str)
{
	clrinfo_t clr;
	float cell = Px(t) * QWL_FONT_CELL / QWL_FONT_EM;
	float scale = cell * qwl_ui.s / 8.0f;      // the engine draws a cell as 8 * scale
	float pad = QWL_FONT_PAD / QWL_FONT_CELL * cell;
	char one[2] = { 0, 0 };
	wchar wone[2] = { 0, 0 };
	int slot = -2, font = t.font == F_DISPLAY ? 1 : 0, em_px = (int)floor(Px(t) * qwl_ui.s + 0.5f);
	byte rgba[4], white[4];
	float old_alpha, py, base_px, gs;
	int atlas_px;
	const qwl_glyph_t *glyphs;

	// a line wholly off the screen (or the clip) costs nothing
	if (SY(y + cell) <= 0 || SY(y) >= qwl_ui.px_h || (clip_on && (SY(y + cell) <= clip_y0 || SY(y) >= clip_y1))) {
		return;
	}

	// The engine's text drawers replace a colour's alpha with their own (1.0),
	// but every 2D quad is multiplied by the global "overall alpha" — so text
	// opacity goes through that, restored after this string.
	COLOR_TO_RGBA(Comp(t.color), rgba);
	if (rgba[3] < 3) {
		return;
	}
	old_alpha = Draw_MultiplyOverallAlpha(rgba[3] / 255.0f);
	str = Plain(str);
	white[0] = rgba[0]; white[1] = rgba[1]; white[2] = rgba[2]; white[3] = 255;
	clr.c = t.color;
	clr.i = 0;
	py = (float)floor(SY(y) + 0.5f);              // whole pixels: no texel straddling, no blur
	base_px = (float)floor(SY(y + Baseline(t)) + 0.5f);
	// Large text borrows the atlas of the next size up a 10% ladder and draws
	// its glyphs scaled down to fit: a size that animates (a score shrinking
	// into a bar) would otherwise rasterise a new atlas nearly every frame,
	// and every headline shares the few rungs. Down, never up: it stays sharp.
	// Text up to 40px keeps its own exact size.
	atlas_px = em_px;
	if (em_px > 40) {
		float rung = 40;
		while (rung < em_px) rung *= 1.1f;
		atlas_px = (int)ceil(rung);
	}
	gs = (float)em_px / atlas_px;
	glyphs = QWL_Text_Glyphs(font, atlas_px);      // the size's atlas, once per string
	for (; *str; str++) {
		unsigned char ch = (unsigned char)*str;
		qwl_glyph_t g;
		if (ch < 32 || ch > 126) ch = '?';
		if (ch != ' ' && glyphs) {
			float gw, gh, gx, gy;
			g = glyphs[ch - 32];
			// the borrowed rung's bitmap, to this size
			gw = g.w * gs; gh = g.h * gs; gx = (float)floor(SX(x) + 0.5f) + g.left * gs; gy = base_px - g.top * gs;
			if (g.w > 0) {
				// clipped: trim the glyph to the clip rather than drop it
				float l = gx, tp = gy, r = gx + gw, b = gy + gh, s0 = g.s, t0 = g.t, sw = g.sw, th = g.th;
				if (clip_on) {
					l = max(l, clip_x0); tp = max(tp, clip_y0); r = min(r, clip_x1); b = min(b, clip_y1);
					if (r <= l || b <= tp) goto next_glyph;
					s0 = g.s + g.sw * (l - gx) / gw; sw = g.sw * (r - l) / gw;
					t0 = g.t + g.th * (tp - gy) / gh; th = g.th * (b - tp) / gh;
				}
				R_DrawImage(l, tp, r - l, b - tp, s0, t0, sw, th, white, false, g.tex, false, false);
			}
		}
		else if (ch != ' ' && !(clip_on && (SY(y) < clip_y0 || SY(y + cell) > clip_y1 || SX(x) < clip_x0 || SX(x) > clip_x1))) {
			float px = (float)floor(SX(x - pad) + 0.5f);
			if (slot == -2) slot = FontSlot(t.font, cell * qwl_ui.s);
			if (slot >= 0) {
				wone[0] = (wchar)((slot << 8) | ch);
				Draw_ConsoleString(px, py, wone, &clr, 1, 0, scale, false);
			}
			else {
				one[0] = (char)ch;
				Draw_SColoredAlphaString(px, py, one, &clr, 1, 0, scale, 1.0f, false);
			}
		}
next_glyph:
		x += Advance(t, ch);
	}
	Draw_SetOverallAlpha(old_alpha);
}

float UI_TextAt(float x, float y, qwl_text_t t, const char *str)
{
	if (t.upper) str = UI_Upper(str);
	DrawCells(x, y - CapTop(t), t, str);
	return UI_TextWidth(t, str);
}

void UI_TextBox(qwl_rect_t r, qwl_text_t t, qwl_halign_t ha, qwl_valign_t va, const char *str)
{
	float w, x, cap_y;
	if (t.upper) { str = UI_Upper(str); t.upper = false; }
	w = UI_TextWidth(t, str);
	x = ha == HA_CENTER ? r.x + (r.w - w) / 2 : ha == HA_RIGHT ? r.x + r.w - w : r.x;
	cap_y = va == VA_MIDDLE ? r.y + (r.h - UI_CapHeight(t)) / 2
	      : va == VA_BOTTOM ? r.y + r.h - UI_CapHeight(t)
	      : r.y;
	DrawCells(x, cap_y - CapTop(t), t, str);
}

void UI_TextFit(float x, float y, qwl_text_t t, float max_w, const char *str)
{
	char buf[256];
	int n;
	if (t.upper) { str = UI_Upper(str); t.upper = false; }
	if (UI_TextWidth(t, str) <= max_w) {
		UI_TextAt(x, y, t, str);
		return;
	}
	strlcpy(buf, str, sizeof(buf));
	n = (int)strlen(buf);
	while (n > 1) {
		buf[--n] = '\0';
		strlcpy(buf + n, "...", sizeof(buf) - n);
		if (UI_TextWidth(t, buf) <= max_w) break;
		buf[n] = '\0';
	}
	UI_TextAt(x, y, t, buf);
}

// Word-wrapped text at (x, y), drawn when `draw` (else only measured).
static float Paragraph(float x, float y, qwl_text_t t, float max_w, float line_h, const char *str, qbool draw)
{
	char line[512], word[128];
	float y0 = y;
	const char *p = str;
	line[0] = '\0';
	while (*p) {
		int n = 0;
		while (*p == ' ') p++;
		while (*p && *p != ' ' && n < (int)sizeof(word) - 1) word[n++] = *p++;
		word[n] = '\0';
		if (!n) break;
		if (line[0]) {
			char test[512];
			snprintf(test, sizeof(test), "%s %s", line, word);
			if (UI_TextWidth(t, test) > max_w) {
				if (draw) UI_TextAt(x, y, t, line);
				y += line_h;
				strlcpy(line, word, sizeof(line));
			}
			else {
				strlcpy(line, test, sizeof(line));
			}
		}
		else {
			strlcpy(line, word, sizeof(line));
		}
	}
	if (line[0]) {
		if (draw) UI_TextAt(x, y, t, line);
		y += line_h;
	}
	return y - y0;
}

float UI_Paragraph(float x, float y, qwl_text_t t, float max_w, float line_h, const char *str)
{
	return Paragraph(x, y, t, max_w, line_h, str, true);
}

float UI_ParagraphHeight(qwl_text_t t, float max_w, float line_h, const char *str)
{
	return Paragraph(0, 0, t, max_w, line_h, str, false);
}

// ---------------------------------------------------------------------------
// widgets

// Panels are borderless: surfaces are separated by tone, not outlines (the
// modern launcher look). Raised = a slightly lighter, slightly translucent
// surface; sunken = a darker well inside one; ghost = a faint placeholder.
void UI_Panel(qwl_rect_t r, qwl_panel_t kind)
{
	switch (kind) {
		case PANEL_RAISED:
			UI_NineSlice(r, 14, "rr-surface-grad", 0.96f);
			break;
		case PANEL_SUNKEN:
			UI_NineSlice(r, 8, "rr-ink", 0.55f);
			break;
		case PANEL_GHOST:
			UI_NineSlice(r, 12, "rr-surface", 0.45f);
			break;
		case PANEL_INK:
			UI_NineSlice(r, min(r.h / 2, 6), "rr-ink", 0.75f);
			break;
	}
}

/*
Buttons are flat and borderless: a solid fill, drawn as a nine-slice so it
stays sharp at any size. No gradients, no gloss, no outline. Primary: accent
fill; hover brightens it and adds a soft halo. Muted: a dark fill that lifts
a tone on hover, label turning white.
`glow` > 0 adds a halo regardless of hover (searching / ready pulses).
*/
qbool UI_Button(int id, qwl_rect_t r, qwl_button_t kind, const char *label, float glow)
{
	qbool hot = (qwl_ui.hover == id);
	float rad = min(10.0f, r.h * 0.22f);
	qwl_text_t t = TLabel(r.h * 0.32f, kind == BTN_PRIMARY ? COL_WHITE : COL_FG);
	t.track = 0.2f;
	UI_GrowBegin(id, r);   // under the pointer all of it grows a little
	if (kind == BTN_PRIMARY) {
		float g = (hot ? 0.22f : 0.0f) + (glow > 0.35f ? (glow - 0.35f) : 0.0f);
		if (g > 0) {
			UI_Pic(Rect(r.x + r.w / 2 - r.w * 0.8f, r.y + r.h / 2 - r.w * 0.36f, r.w * 1.6f, r.w * 0.72f), "glow-accent", g);
		}
		UI_NineSlice(r, rad, hot ? "rr-accent-hot" : "rr-accent", 1.0f);
	}
	else {
		UI_NineSlice(r, rad, hot ? "rr-button-dark-hot" : "rr-button-dark", 1.0f);
		if (hot) t.color = COL_WHITE;
	}
	UI_TextBox(r, t, HA_CENTER, VA_MIDDLE, label);
	UI_Region(id, r);
	UI_GrowEnd();
	return hot;
}

float UI_Pill(float x, float y, const char *icon, const char *label, color_t fg, const char *bg)
{
	qwl_text_t t = TLabel(TS_MICRO, fg);
	float pad = 5, iw = icon ? 8 + 3 : 0, w, h = 14;
	t.track = 0.2f;
	w = pad + iw + UI_TextWidth(t, label) + pad;
	UI_NineSlice(Rect(x, y, w, h), 5, bg ? bg : "rr-ink", 0.75f);
	if (icon) UI_Pic(Rect(x + pad, y + 3, 8, 8), va("icon-%s", icon), 0.8f);
	UI_TextBox(Rect(x + pad + iw, y, w, h), t, HA_LEFT, VA_MIDDLE, label);
	return w;
}

void UI_Kicker(float cx, float y, const char *str)
{
	qwl_text_t t = TLabel(TS_LABEL, COL_FG_DIM);
	float w;
	t.track = 0.4f;
	w = UI_TextWidth(t, str);
	UI_TextAt(cx - w / 2, y, t, str);
	UI_HLine(cx - w / 2 - 44, y + UI_CapHeight(t) / 2, 28, COL_FG_FAINT);
	UI_HLine(cx + w / 2 + 16, y + UI_CapHeight(t) / 2, 28, COL_FG_FAINT);
}

void UI_Stat(qwl_rect_t r, const char *label, const char *value, color_t value_col)
{
	qwl_text_t l = TLabel(TS_LABEL, COL_FG_DIM), v = THead(TS_TITLE, value_col);
	float gap = 7, total = UI_CapHeight(l) + gap + UI_CapHeight(v);
	float top = r.y + (r.h - total) / 2;
	UI_TextBox(Rect(r.x, top, r.w, UI_CapHeight(l)), l, HA_CENTER, VA_TOP, label);
	UI_TextBox(Rect(r.x, top + UI_CapHeight(l) + gap, r.w, UI_CapHeight(v)), v, HA_CENTER, VA_TOP, value);
}

void UI_SectionLabel(float x, float y, const char *str)
{
	qwl_text_t t = THead(TS_SMALL, COL_FG);
	float w;
	t.track = 0.08f;
	w = UI_TextAt(x, y, t, str);
	UI_Fill(Rect(x, y + UI_CapHeight(t) + 6, w, 2), COL_ACCENT);
}

// ---------------------------------------------------------------------------

// ---------------------------------------------------------------------------
// components

void UI_ProfileCard(qwl_rect_t r, const qwl_card_t *c)
{
	float k = r.w / 270.0f;                                         // designed at 270 wide
	qbool named = c->name && c->name[0];
	// the portrait over the name; with no name (a card shown small, its name
	// said beside it) larger and centred
	float cx = r.x + r.w / 2, av = r.w * (named ? 0.42f : 0.6f), ay = named ? r.y + r.h * 0.43f - av / 2 : r.y + (r.h - av) / 2;
	qwl_rect_t pr = Rect(cx - av / 2, ay, av, av);
	qbool framed = false;

	float rad = r.w * 16 / 300;                                     // the covers' baked corner
	UI_NineSlice(r, rad, "rr-surface-grad", 1.0f);                  // under the art while it loads
	{
		// a living cover when it's baked (anim-cover-<id>), else the still
		const char *cv = c->cover && c->cover[0] ? c->cover : "cover-2";
		// the still, and the living cover streamed over it once its first frame is in
		UI_Pic(r, va("covers/%s", cv), 1.0f);
		UI_Stream(r, va("cover-%s", cv), 1.0f);
	}
	UI_NineSlice(r, rad, "rim-dim", 0.35f);                         // the card's faint edge

	// the ring is a pic in the portrait's own box (+3 each side), drawn over
	// its edge, so the two can't drift apart
	UI_Avatar(pr, c->avatar, 1.0f);
	// a frame is drawn around the portrait at the web's FRAME_INNER (the
	// portrait is 60% of the frame); frames we haven't baked fall back to the ring
	if (c->frame && !strncmp(c->frame, "frame-", 6)) {
		qwl_rect_t fr = RCentered(pr, av / 0.6f, av / 0.6f);
		framed = UI_Stream(fr, c->frame, 1.0f);
		if (!framed && UI_PicExists(va("frames/%s", c->frame))) {       // not streamed (or still decoding): its still
			UI_Pic(fr, va("frames/%s", c->frame), 1.0f);
			framed = true;
		}
	}
	if (!framed) UI_Pic(RInset(pr, -3 * k), "avatar-ring", 1.0f);
	if (c->online) UI_Circle(cx + av * 0.36f, ay + av * 0.86f, 6 * k, COL_WIN);

	if (named) UI_TextBox(Rect(r.x, ay + av + (framed ? 40 : 22) * k, r.w, 0), TS(F_DISPLAY, 34 * k, 0.01f, COL_WHITE), HA_CENTER, VA_TOP, c->name);
}


// ---------------------------------------------------------------------------
// components shared by every page: chevrons, badges, points, portraits,
// the play disc, the QWLR chip. Sizes are canvas units (pages pass theirs).

// A picture of the given aspect (w / h) covering r, cropped to r with its
// corners rounded by `radius`. A clip can only cut square, so the rows
// where the corners curve are drawn as strips a screen pixel tall, each cut
// to the curve at its height; the rest is one piece. Nothing behind it has
// to be matched (as a corner mask would have to be).
void UI_PicRounded(qwl_rect_t r, const char *name, float aspect, float radius, float alpha)
{
	qwl_rect_t art;
	float px = 1.0f / qwl_ui.s, y;   // a screen pixel, in canvas units
	if (r.w <= 0 || r.h <= 0) return;
	art = r.w / r.h > aspect ? Rect(r.x, r.y + (r.h - r.w / aspect) / 2, r.w, r.w / aspect)
	                         : Rect(r.x + (r.w - r.h * aspect) / 2, r.y, r.h * aspect, r.h);
	radius = min(radius, min(r.w, r.h) / 2);
	for (y = 0; y < radius; y += px) {
		float dy = radius - (y + px / 2), dx = radius - (float)sqrt(max(0.0f, radius * radius - dy * dy));
		UI_ClipBegin(Rect(r.x + dx, r.y + y, r.w - 2 * dx, px + 0.01f));
		UI_Pic(art, name, alpha);
		UI_ClipBegin(Rect(r.x + dx, r.y + r.h - y - px, r.w - 2 * dx, px + 0.01f));
		UI_Pic(art, name, alpha);
	}
	UI_ClipBegin(Rect(r.x, r.y + radius, r.w, r.h - 2 * radius));
	UI_Pic(art, name, alpha);
	UI_ClipEnd();
}

// Eased 0..1 toward `on` for `key`, at `speed` (a small table of the keys
// lately asked; one going unasked for a while starts again from 0).
static float EaseKAt(int key, qbool on, float speed)
{
	static struct { int key; float k; double t; } slots[64];
	int i, free_i = -1, old_i = 0;
	for (i = 0; i < 64; i++) {
		if (slots[i].key == key) break;
		if (!slots[i].key && free_i < 0) free_i = i;
		if (slots[i].t < slots[old_i].t) old_i = i;
	}
	if (i == 64) {
		i = free_i >= 0 ? free_i : old_i;
		slots[i].key = key; slots[i].k = 0; slots[i].t = curtime;
	}
	slots[i].k = UI_Ease(slots[i].k, on ? 1.0f : 0.0f, (float)min(0.1, max(0.0, curtime - slots[i].t)), speed);
	slots[i].t = curtime;
	return slots[i].k;
}

// A picture of the given aspect covering r, cut to a slanted shape: its left
// and right edges each `sl` / `sr` further right at the top than at the foot
// (0: straight), its left corners rounded by `rl` (a straight left edge's). A
// clip can only cut square, so it's drawn as strips a screen pixel tall, each
// cut to the edges at its height.
void UI_PicSlanted(qwl_rect_t r, const char *name, float aspect, float sl, float sr, float rl, float alpha)
{
	qwl_rect_t art;
	float px = 1.0f / qwl_ui.s, y, span = r.w + max(sl, sr);
	if (r.w <= 0 || r.h <= 0) return;
	art = span / r.h > aspect ? Rect(r.x, r.y + (r.h - span / aspect) / 2, span, span / aspect)
	                          : Rect(r.x + (span - r.h * aspect) / 2, r.y, r.h * aspect, r.h);
	for (y = 0; y < r.h; y += px) {
		float u = 1 - (y + px / 2) / r.h, x0 = r.x + sl * u, x1 = r.x + r.w + sr * u, cy = y + px / 2;
		float dy = cy < rl ? rl - cy : cy > r.h - rl ? cy - (r.h - rl) : 0;   // into a left corner's curve
		if (dy > 0) x0 += rl - (float)sqrt(max(0.0f, rl * rl - dy * dy));
		UI_ClipBegin(Rect(x0, r.y + y, x1 - x0, px + 0.01f));
		UI_Pic(art, name, alpha);
	}
	UI_ClipEnd();
}

// An eased 0..1 weight for `key`, toward 1 while `on`.
float UI_EaseK(int key, qbool on)
{
	return EaseKAt(key, on, 16.0f);
}

// Eased 0..1 hover weight of region `id`.
float UI_HoverK(int id)
{
	return UI_EaseK(id, qwl_ui.hover == id);
}

// ...quick: there in about 0.05 s (a control that grows under the pointer).
float UI_HoverKQuick(int id)
{
	return EaseKAt(id, qwl_ui.hover == id, 60.0f);
}

// ...for a key hot by more than its own region.
float UI_EaseKQuick(int key, qbool on)
{
	return EaseKAt(key, on, 60.0f);
}

// A scale for what's drawn next, about a point: the projection's unit and
// offset changed so a canvas point maps f times as far from (cx, cy) on the
// screen; text, art, clips and regions all follow. Nests a few deep.

void UI_ScaleBegin(float cx, float cy, float fx, float fy)
{
	if (scale_n < SCALE_DEPTH) {
		scale_stack[scale_n].s = qwl_ui.s; scale_stack[scale_n].ox = qwl_ui.ox;
		scale_stack[scale_n].oy = qwl_ui.oy; scale_stack[scale_n].k = qwl_ui.k; scale_stack[scale_n].xs = qwl_ui.xs;
	}
	scale_n++;
	if (fx <= 0) fx = 1;
	if (fy <= 0) fy = 1;
	qwl_ui.ox += (cx + qwl_ui.ox) * (1 - fx) / fx;
	qwl_ui.oy += (cy + qwl_ui.oy) * (1 - fy) / fy;
	qwl_ui.s *= fy;            // text and art by the scale down
	qwl_ui.k *= fy;
	qwl_ui.xs *= fx / fy;      // ...across, the rest of it
}

void UI_ScaleEnd(void)
{
	if (scale_n <= 0) return;
	if (--scale_n < SCALE_DEPTH) {
		qwl_ui.s = scale_stack[scale_n].s; qwl_ui.ox = scale_stack[scale_n].ox;
		qwl_ui.oy = scale_stack[scale_n].oy; qwl_ui.k = scale_stack[scale_n].k; qwl_ui.xs = scale_stack[scale_n].xs;
	}
}

// Something pressable under the pointer grows a little about its centre,
// quickly (the dropdown's way), all of it (k: its hover weight, 0..1); more
// across than down, as Overwatch's do. Across, a card about 4%, a long row
// no more than WP_GROW (so it doesn't reach across the page); down, about 2%.
void UI_GrowBeginK(qwl_rect_t r, float k)
{
	float fx = 1 + min(0.04f, WP_GROW / max(1.0f, r.w)) * k, fy = 1 + min(0.02f, WP_GROW * 0.5f / max(1.0f, r.h)) * k;
	UI_ScaleBegin(r.x + r.w / 2, r.y + r.h / 2, fx, fy);
}

void UI_GrowBegin(int id, qwl_rect_t r)
{
	UI_GrowBeginK(r, UI_HoverKQuick(id));
}

void UI_GrowEnd(void)
{
	UI_ScaleEnd();
}

// A round chevron button (dir -1 left, +1 right).
void UI_ChevronButton(int id, qwl_rect_t r, int dir)
{
	float k = UI_HoverK(id), cx = r.x + r.w / 2, cy = r.y + r.h / 2, rad = min(r.w, r.h) / 2;
	UI_Circle(cx, cy, rad, QWL_RGB(0xffffff, (int)(10 + 24 * k)));
	UI_PicTint(Rect(cx - rad * 0.62f + dir * rad * 0.1f * k, cy - rad * 0.62f, rad * 1.24f, rad * 1.24f),
	           dir < 0 ? "icon-chevron-left" : "icon-chevron", k > 0.5f ? COL_ACCENT_HOT : COL_FG_2, 1.0f);
	UI_Region(id, r);
}

// A small caps badge on dark glass with a rim.
float UI_Badge(float x, float y, float h, const char *str, color_t fg, const char *rim)
{
	qwl_text_t t = TLabel(h * 0.45f, fg);
	float w;
	t.track = 0.2f;
	w = UI_TextWidth(t, str) + h * 0.8f;
	UI_NineSlice(Rect(x, y, w, h), h * 0.22f, "rr-ink", 0.7f);
	UI_NineSlice(Rect(x, y, w, h), h * 0.22f, rim, 0.8f);
	UI_TextBox(Rect(x, y, w, h), t, HA_CENTER, VA_MIDDLE, str);
	return w;
}

// Points moved: +22 on green, -22 on red, an arrow before it.
void UI_DeltaPill(float cx, float y, int d, float px)
{
	qwl_text_t t = TS(F_DISPLAY, px, 0.02f, d >= 0 ? COL_WIN : COL_LOSS);
	const char *s = d > 0 ? va("+%d", d) : va("%d", d);
	float h = px * 1.7f, w = UI_TextWidth(t, s) + px * 1.6f;
	qwl_rect_t b = Rect(cx - w / 2, y, w, h);
	UI_NineSlice(b, h * 0.3f, d >= 0 ? "rr-win-dim" : "rr-loss-dim", 1.0f);
	UI_NineSlice(b, h * 0.3f, d >= 0 ? "rim-win-soft" : "rim-loss-soft", 0.5f);
	UI_TextBox(b, t, HA_CENTER, VA_MIDDLE, s);
}

// A portrait: the avatar, its frame (streamed, else its still) or a ring in
// `ring`, a glow of that colour behind.
void UI_Portrait(qwl_rect_t r, const char *avatar, const char *frame, color_t ring, float glow)
{
	qbool framed = false;
	if (glow > 0) UI_PicTint(RInset(r, -r.w * 0.6f), "glow-white", ring, glow);
	UI_Avatar(r, avatar, 1.0f);
	if (frame && !strncmp(frame, "frame-", 6)) {
		qwl_rect_t fr = RCentered(r, r.w / 0.6f, r.h / 0.6f);
		framed = UI_Stream(fr, frame, 1.0f);
		if (!framed && UI_PicExists(va("frames/%s", frame))) { UI_Pic(fr, va("frames/%s", frame), 1.0f); framed = true; }
	}
	if (!framed) UI_PicTint(r, "avatar-ring-white", ring, 1.0f);   // baked: a geometric ring is crude this small
}

// The round accent play button, swelling with hover weight k.
void UI_PlayDisc(float cx, float cy, float r, float k, qbool busy)
{
	float s = r * (1 + 0.12f * k), a = busy ? 0.55f + 0.45f * (float)sin(curtime * 6) : 1.0f;
	UI_Pic(Rect(cx - s * 2.6f, cy - s * 1.6f, s * 5.2f, s * 3.2f), "glow-accent", 0.25f + 0.35f * k);
	UI_Circle(cx, cy, s, QWL_RGB(QWL_HEX_ACCENT, (int)(235 * a)));
	UI_Pic(Rect(cx - s * 0.36f, cy - s * 0.42f, s * 0.84f, s * 0.84f), "icon-play", 1.0f);
}

// The web's QWLR tiers (utils/qwlRating.ts).
color_t UI_QwlrColor(float r)
{
	return r >= 2 ? COL_GOLD_WEB : r >= 1.7f ? COL_WIN_BRIGHT
	     : r >= 1.3f ? COL_WIN_SOFT : r >= 0.9f ? COL_FG_2 : COL_LOSS;
}

const char *UI_QwlrTier(float r)
{
	return r >= 2 ? "EXCEPTIONAL" : r >= 1.7f ? "GREAT" : r >= 1.3f ? "GOOD" : r >= 0.9f ? "AVERAGE" : "POOR";
}

// A rating on a tinted chip with a bar along its foot.
void UI_QwlrChip(qwl_rect_t chip, float rating, float px)
{
	color_t c = UI_QwlrColor(rating);
	UI_NineSlice(chip, chip.h * 0.25f, rating >= 1.3f ? "rr-win-dim" : rating >= 0.9f ? "rr-surface-3" : "rr-loss-dim", 1.0f);
	UI_TextBox(Rect(chip.x, chip.y - chip.h * 0.08f, chip.w, chip.h), TS(F_DISPLAY, px, 0.02f, c), HA_CENTER, VA_MIDDLE, va("%.2f", rating));
	UI_Fill(Rect(chip.x + chip.h * 0.22f, chip.y + chip.h - chip.h * 0.18f, (chip.w - chip.h * 0.44f) * min(1.0f, rating / 2.5f), max(1.0f, chip.h * 0.09f)), c);
}

// A rating as a badge: QWLR's emblem (icon-qwlr, full colour) and the figure in
// its tier's colour, QWLR under the figure; left at x, centred on cy, the
// emblem h tall. No rating (< 0): the emblem dim, a dash.
// Returns its width.
float UI_QwlrBadge(float x, float cy, float h, float rating)
{
	color_t c = rating >= 0 ? UI_QwlrColor(rating) : COL_FG_FAINT;
	qwl_text_t v = THead(h * 0.62f, c), l = TLabel(h * 0.26f, COL_FG_DIM);
	const char *s = rating >= 0 ? va("%.2f", rating) : "-";
	float tx = x + h + h * 0.22f, top;
	l.track = 0.3f;
	UI_Pic(Rect(x, cy - h / 2, h, h), "icon-qwlr", rating >= 0 ? 1.0f : 0.3f);
	top = cy - (UI_CapHeight(v) + h * 0.2f + UI_CapHeight(l)) / 2;
	UI_TextAt(tx, top, v, s);
	UI_TextAt(tx, top + UI_CapHeight(v) + h * 0.2f, l, "QWLR");
	return tx - x + max(UI_TextWidth(v, s), UI_TextWidth(l, "QWLR"));
}

// Start loading a picture and a stream now, so they're in when drawn (a
// profile about to be opened, a cover about to be shown).
void UI_Warm(const char *pic, const char *stream)
{
	if (pic && pic[0]) UI_PicExists(pic);
	if (stream && stream[0]) QWL_Stream_Frame(stream);
}

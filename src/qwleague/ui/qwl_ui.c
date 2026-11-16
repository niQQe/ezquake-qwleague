/*
QWLeague UI framework (qwl_ui.h): canvas, layout, primitives, text and widgets
for the screen (qwl_screen.c) and anything else drawn in the QWLeague style.
Here: the canvas (the frame, its scale and units), hit regions, rects, easing
and hover weights, scaling what's drawn; the rest beside it
(qwl_ui_internal.h lists them).

The engine's 2D API is textured quads, fills and circles; everything rounded,
faded or glowing is a PNG under gfx/qwl baked by tools/qwl_assets.py, drawn
as a picture, a nine-slice or a "plate" (a picture that carries its own
shadow margin). Text uses two baked charsets with advance tables and
measured cap / baseline metrics (qwl_font.h, tools/qwl_charset.py),
which is what lets UI_TextBox centre a label exactly.

Commands: qwl_reload (re-read gfx/qwl after a re-bake, no restart).
Cvars:    qwl_ui_scale (UI size; smaller = more room).
*/

#include "quakedef.h"
#include "r_texture.h"
#include "common_draw.h"
#include "qwl_ui.h"
#include "qwl_ui_internal.h"
#include "qwl_host.h"
#include "qwl_font.h"
#include "qwl_anims.h"
#include "qwl_stream.h"
#include "qwl_model3d.h"
#include "r_matrix.h"
#include "r_draw.h"
#include "qwl_text.h"
#include "qwl_picload.h"
#include <ctype.h>

// the scale stack (UI_ScaleBegin)
#define SCALE_DEPTH 4
static struct { float s, ox, oy, k, xs; } scale_stack[SCALE_DEPTH];
static int scale_n;

extern int menuwidth, menuheight;

qwl_ui_t qwl_ui = { 1, 1280, 720, 0, 0, 0, -1, -1 };

static void HitReset(void);

// ---------------------------------------------------------------------------
// frame + hit regions

typedef struct { int id; qwl_rect_t r; qbool backdrop; } qwl_region_t;
static qwl_region_t regions[256];
static int          region_count;


double UI_Now(void)
{
	return qwl_ui.now + 1;   // (from 1: a stamp of it is never 0, the "none" every clock here takes 0 for)
}

#define UI_SHOT_MOMENT 12.5   // the moment screenshots show what loops

double UI_AnimTime(void)
{
	return qwl_autoshot.integer ? UI_SHOT_MOMENT : curtime;
}

void UI_BeginFrame(void)
{
	// a vid_restart (fullscreen <-> windowed, resolution, renderer) frees every
	// picture: the cached pointers would draw whatever reuses that memory
	static int seen_restart = -1;
	if (seen_restart != vid_restart_count) {
		if (seen_restart >= 0) QWLUI_ForgetPics();
		seen_restart = vid_restart_count;
	}
	// the UI's clock: on with real time, a stalled frame counting as UI_STALL
	if (qwl_ui.real > 0) qwl_ui.now += bound(0, curtime - qwl_ui.real, UI_STALL);
	qwl_ui.real = curtime;
	QWLUI_EvictIdlePics();
	QWLUI_PumpPics();
	QWL_Stream_Tick();

	// Draw in real pixels whatever the player's vid_conwidth / scr_scaleMenu:
	// the engine snaps 2D to whole units of its own space, which on a 560x350
	// console is a 7-pixel grid at 4K. UI_FinishFrame puts the engine's back.
	qwl_ui.px_w = VID_RenderWidth2D();
	qwl_ui.px_h = VID_RenderHeight2D();
	R_OrthographicProjection(0, qwl_ui.px_w, qwl_ui.px_h, 0, -99999, 99999);
	// qwl_ui_scale: 1, a 720-unit canvas filling the window; smaller shrinks
	// every element and opens the layout up (~0.75 matches the web at 4K)
	qwl_ui.ch = 720.0f / bound(0.5f, qwl_ui_scale.value, 1.25f);
	qwl_ui.s = qwl_ui.px_h / qwl_ui.ch;
	qwl_ui.k = qwl_ui.xs = 1;
	qwl_ui.cw = qwl_ui.px_w / qwl_ui.s;
	qwl_ui.ox = qwl_ui.oy = 0;
	scale_n = 0;   // a scale left open last frame (it shouldn't be) ends with it; a clip, hit bounds too
	QWLUI_ClipReset();
	HitReset();
	Draw_SetAdditive(false);
	region_count = 0;
}

void UI_FinishFrame(void)
{
	Draw_SetAdditive(false);   // the game's HUD draws after
	R_OrthographicProjection(0, menuwidth, menuheight, 0, -99999, 99999);
}

// (the menu's size here would leave the console, drawn next, in a canvas a
// fraction of the window's: its text zoomed several times over)
void UI_FinishOverlay(void)
{
	Draw_SetAdditive(false);
	R_OrthographicProjection(0, vid.width, vid.height, 0, -99999, 99999);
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
// the hidden half can't take a click meant for a bar above or below. They
// nest as clips do: inside another, only where both are.
#define HIT_DEPTH 8
static qbool      hit_on;
static qwl_rect_t hit_r;   // translated, as regions are
static struct { qbool on; qwl_rect_t r; } hit_stack[HIT_DEPTH];
static int        hit_n;

// r as the frame's own canvas has it: the offset, then the scale (a region
// is matched to the pointer there).
qwl_rect_t UI_ToBase(qwl_rect_t r)
{
	float kx = qwl_ui.k * qwl_ui.xs;
	return Rect((r.x + qwl_ui.ox) * kx, (r.y + qwl_ui.oy) * qwl_ui.k, r.w * kx, r.h * qwl_ui.k);
}

void UI_HitBounds(qwl_rect_t r)
{
	qwl_rect_t b = UI_ToBase(r);
	if (hit_n == HIT_DEPTH) QWL_TableFull("nested hit bounds (HIT_DEPTH): the innermost stays until they unwind", HIT_DEPTH);
	if (hit_n < HIT_DEPTH) { hit_stack[hit_n].on = hit_on; hit_stack[hit_n].r = hit_r; }
	hit_n++;
	if (hit_on) {   // inside another
		float x0 = max(b.x, hit_r.x), y0 = max(b.y, hit_r.y);
		float x1 = min(b.x + b.w, hit_r.x + hit_r.w), y1 = min(b.y + b.h, hit_r.y + hit_r.h);
		b = Rect(x0, y0, max(0.0f, x1 - x0), max(0.0f, y1 - y0));
	}
	hit_r = b;
	hit_on = true;
}

void UI_HitBoundsEnd(void)
{
	if (hit_n <= 0) return;
	if (--hit_n < HIT_DEPTH) { hit_on = hit_stack[hit_n].on; hit_r = hit_stack[hit_n].r; }
}

static void HitReset(void)
{
	hit_n = 0;
	hit_on = false;
}

static void Region(int id, qwl_rect_t r, qbool backdrop)
{
	if (qwl_ui.inert) return;
	if (region_count >= (int)(sizeof(regions) / sizeof(regions[0]))) {   // the rest of the frame can't be pressed: say so
		QWL_TableFull("pressable regions a frame (qwl_ui.c regions)", (int)(sizeof(regions) / sizeof(regions[0])));
		return;
	}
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

// Eased 0..1 toward `on` for `key`, at `speed` (a small table of the keys
// lately asked; one going unasked for a while starts again from 0). A key
// asked this frame is never the one given up for a new key: with every slot
// asked this frame, the new one isn't eased (said once: raise EASE_SLOTS).
#define EASE_SLOTS 64
static struct { int key; float k; double t; } ease_slots[EASE_SLOTS];

static float EaseKAt(int key, qbool on, float speed)
{
	int i, free_i = -1, old_i = -1;
	for (i = 0; i < EASE_SLOTS; i++) {
		if (ease_slots[i].key == key) break;
		if (!ease_slots[i].key) { if (free_i < 0) free_i = i; }
		else if (ease_slots[i].t < curtime && (old_i < 0 || ease_slots[i].t < ease_slots[old_i].t)) old_i = i;
	}
	if (i == EASE_SLOTS) {
		i = free_i >= 0 ? free_i : old_i;
		if (i < 0) {
			QWL_TableFull("eased weights a frame (EASE_SLOTS)", EASE_SLOTS);
			return on ? 1.0f : 0.0f;
		}
		ease_slots[i].key = key; ease_slots[i].k = 0; ease_slots[i].t = curtime;
	}
	ease_slots[i].k = UI_Ease(ease_slots[i].k, on ? 1.0f : 0.0f, (float)min(0.1, max(0.0, curtime - ease_slots[i].t)), speed);
	ease_slots[i].t = curtime;
	return ease_slots[i].k;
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

// ...instant: 0 or 1, no ease (what grows under the pointer — buttons, cards,
// rows, dropdowns — snaps to its size at once).
float UI_HoverKQuick(int id)
{
	return qwl_ui.hover == id ? 1.0f : 0.0f;
}

// A scale for what's drawn next, about a point: the projection's unit and
// offset changed so a canvas point maps f times as far from (cx, cy) on the
// screen; text, art, clips and regions all follow. Nests a few deep.

void UI_ScaleBegin(float cx, float cy, float fx, float fy)
{
	if (scale_n == SCALE_DEPTH) QWL_TableFull("nested scales (SCALE_DEPTH): the innermost doesn't unwind right", SCALE_DEPTH);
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

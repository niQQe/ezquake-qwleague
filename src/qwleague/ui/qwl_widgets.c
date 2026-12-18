/*
QWLeague UI widgets: the interactive pieces several pages share — tab bars and
chip rows with a gliding selection, progress and live status, scroll state, a
turntable's drag — so each looks and moves the same everywhere. Built on the qwl_ui primitives; a
widget draws, registers its hit regions (first id + index) and leaves the
click to the page.
*/

#include "quakedef.h"
#include "qwl_ui.h"
#include "Ctrl_EditBox.h"
#include "keys.h"
#include "qwl_host.h"

// ---------------------------------------------------------------------------
// glide: an indicator easing to where the selection is (snaps the first time)

void UI_Glide(qwl_glide_t *g, float x, float w, float dt, float speed)
{
	if (!g->live) {
		g->x = x;
		g->w = w;
		g->live = true;
		return;
	}
	g->x = UI_Ease(g->x, x, dt, speed);
	g->w = UI_Ease(g->w, w, dt, speed);
}

// ---------------------------------------------------------------------------
// nav cells: the top bar's items and a page's own tabs (after Overwatch's)

static int    flash_id;          // the region last pressed, and when (UI_Flash)
static double flash_t = -10;

// A press: the nav cell it lands on flashes white (Overwatch's).
void UI_Flash(int id)
{
	flash_id = id;
	flash_t = curtime;
}

// hex a to hex b by t (0..1), channel by channel
static unsigned MixHex(unsigned a, unsigned b, float t)
{
	unsigned out = 0;
	int sh;
	for (sh = 0; sh <= 16; sh += 8) {
		float ca = (float)((a >> sh) & 0xff), cb = (float)((b >> sh) & 0xff);
		out |= (unsigned)(ca + (cb - ca) * t + 0.5f) << sh;
	}
	return out;
}

// The part of a shape r — its left corners rounded by rl, its right by rr
// (0: square) — between rows y0 and y0 + h and columns s0 to s1, filled with
// c at a. The rounded parts are plates (a clip only cuts square), so a strip
// of it follows the curve into a corner.
static void Fill_EndsPart(qwl_rect_t r, float rl, float rr, color_t c, float a, float y0, float h, float s0, float s1)
{
	float mx0 = max(s0, r.x + rl), mx1 = min(s1, r.x + r.w - rr), lx1 = min(s1, r.x + rl), rx0 = max(s0, r.x + r.w - rr);
	if (rl > 0 && lx1 > s0) {
		UI_ClipBegin(Rect(s0, y0, lx1 - s0, h));
		UI_NineSliceTint(Rect(r.x, r.y, 2 * rl, r.h), rl, "rr-white", c, a);
		UI_ClipEnd();
	}
	if (rr > 0 && s1 > rx0) {
		UI_ClipBegin(Rect(rx0, y0, s1 - rx0, h));
		UI_NineSliceTint(Rect(r.x + r.w - 2 * rr, r.y, 2 * rr, r.h), rr, "rr-white", c, a);
		UI_ClipEnd();
	}
	if (mx1 > mx0) UI_PicTint(Rect(mx0, y0, mx1 - mx0, h), "solid-white", c, a);
}

static void Fill_Ends(qwl_rect_t r, float rl, float rr, color_t c, float a)
{
	Fill_EndsPart(r, rl, rr, c, a, r.y, r.h, r.x, r.x + r.w);
}

// Seconds since `id` was last pressed (long ago: 10)...
float UI_FlashSince(int id)
{
	return id == flash_id ? (float)(curtime - flash_t) : 10;
}

// ...and its flash's colour `e` (0..1, eased) into it: white, cooling to the hot accent.
color_t UI_FlashColor(float e)
{
	return QWL_RGB(MixHex(0xffffff, QWL_HEX_ACCENT_HOT, min(1.0f, e * 1.6f)), 255);
}

// A nav item's cell (region `id`), `k` its hover weight, its ends rounded by
// rl / rr: a soft wash of the accent under the pointer; the open one filled
// stronger, an accent border along its foot. Just pressed, it turns: solid
// white, through the hot accent, into its fill (0.45 s, eased out), and its
// border grows out from the middle to the full width (0.24 s), into a
// rounded end along its curve.
// `arrived`: seconds since the cell came onto the screen (its border grows
// in then too, as after a press).
static void NavCell(qwl_rect_t cell, int id, qbool on, float k, float rl, float rr, float arrived)
{
	float since = UI_FlashSince(id);
	float u = bound(0.0f, since / UI_FLASH_S, 1.0f);
	if (on) {
		float g = bound(0.0f, min(since, arrived) / 0.24f, 1.0f), mid = cell.x + cell.w / 2, bw;
		g = 1 - (1 - g) * (1 - g) * (1 - g);
		bw = cell.w * g;
		Fill_Ends(cell, rl, rr, COL_ACCENT, 0.30f);
		// the border: the foot of the cell's own shape, so it runs into a rounded end along its curve
		Fill_EndsPart(cell, rl, rr, COL_ACCENT, 1.0f, cell.y + cell.h - 3, 3, mid - bw / 2, mid + bw / 2);
	}
	else if (k > 0.01f) Fill_Ends(cell, rl, rr, COL_ACCENT, 0.16f * k);
	if (u < 1) {
		float e = 1 - (1 - u) * (1 - u);   // eased out, gently
		Fill_Ends(cell, rl, rr, UI_FlashColor(e), 1 - e);
	}
}

void UI_NavCell(qwl_rect_t cell, int id, qbool on, float k)
{
	NavCell(cell, id, on, k, 0, 0, 10);
}

static qwl_text_t SubNavText(float px)
{
	qwl_text_t t = THead(px, COL_FG);
	t.track = 0.06f;
	return t;
}

// A nav tab's glyph (Overwatch's sub-bar): solid, a little taller than the
// label's caps, a little apart from it.
#define TAB_ICON_H   1.6f    // x the label's cap height (the art keeps a margin round its glyph)
#define TAB_ICON_GAP 0.4f

// What a tab holds, `pad` either side: its glyph (if any) and its label.
#define TAB_BADGE_H   1.9f   // a tab's count (UI_NavTabsBadges): a bubble this many cap heights tall...
#define TAB_BADGE_GAP 0.8f   // ...this far after its label...
#define TAB_BADGE_PAD 0.55f  // ...its figures this far in from its ends

static const int *nav_badges;   // the next UI_NavTabs's counts by its tabs (UI_NavTabsBadges)

void UI_NavTabsBadges(const int *counts)
{
	nav_badges = counts;
}

// A count's bubble: its figures (99+ past 99); its width for text t.
static const char *NavBadgeText(int n)
{
	return n > 99 ? "99+" : va("%d", n);
}

static float NavBadgeW(qwl_text_t t, int n)
{
	qwl_text_t bt = TLabel(UI_CapHeight(t) * 1.05f, COL_WHITE);
	float cap = UI_CapHeight(t), w;
	if (n <= 0) return 0;
	w = UI_TextWidth(bt, NavBadgeText(n)) + 2 * cap * TAB_BADGE_PAD;
	return max(cap * TAB_BADGE_H, w);
}

static float NavTabWidth(qwl_text_t t, float pad, const char *label, const char *icon, int badge)
{
	float cap = UI_CapHeight(t), bw = NavBadgeW(t, badge);
	return UI_TextWidth(t, label) + (icon ? cap * (TAB_ICON_H + TAB_ICON_GAP) : 0) + (bw > 0 ? bw + cap * TAB_BADGE_GAP : 0) + 2 * pad;
}

// The bubble at c's right, its middle on c's.
static void NavBadge(qwl_rect_t c, qwl_text_t t, int n, qbool sel)
{
	qwl_text_t bt = TLabel(UI_CapHeight(t) * 1.05f, COL_WHITE);
	float w = NavBadgeW(t, n), h = UI_CapHeight(t) * TAB_BADGE_H;
	qwl_rect_t b = Rect(c.x + c.w - w, c.y + (c.h - h) / 2, w, h);
	UI_NineSliceTint(b, h / 2, "rr-white", sel ? COL_ACCENT : COL_SURFACE_3, 1.0f);
	UI_TextBox(b, bt, HA_CENTER, VA_MIDDLE, NavBadgeText(n));
}

// How wide a sub-bar's tabs are. icons: NULL, or a glyph (or NULL) a tab.
float UI_SubNavWidth(float px, float pad, const char *const *labels, const char *const *icons, int n)
{
	qwl_text_t t = SubNavText(px);
	float total = 0;
	int i;
	for (i = 0; i < n; i++) total += NavTabWidth(t, pad, labels[i], icons ? icons[i] : NULL, 0);
	return total;
}

// A row of nav tabs from bar's left, each a nav cell bar's height, `pad`
// either side of its glyph (icons: NULL, or one or NULL a tab) and label;
// the outer ends rounded by `rad`. `in` is the
// seconds since these tabs arrived: they fade and slide in one after
// another, the selected one's border growing as it lands.
static void NavTabs(qwl_rect_t bar, float px, float pad, const char *const *labels, const char *const *icons, int n, int sel,
                    int id0, float in, float rad, const int *badges)
{
	qwl_text_t t = SubNavText(px);
	float x = bar.x, a0 = Draw_MultiplyOverallAlpha(1.0f), cap = UI_CapHeight(t);
	int i;
	for (i = 0; i < n; i++) {
		const char *icon = icons ? icons[i] : NULL;
		int badge = badges ? badges[i] : 0;
		float w = NavTabWidth(t, pad, labels[i], icon, badge), k = UI_HoverK(id0 + i);
		float at = in - 0.06f - i * 0.035f, e = bound(0.0f, at / 0.26f, 1.0f);   // this tab's own arrival
		qwl_rect_t cell = Rect(x, bar.y, w, bar.h);
		e = 1 - (1 - e) * (1 - e) * (1 - e);
		Draw_SetOverallAlpha(a0 * e);
		NavCell(cell, id0 + i, i == sel, k, i == 0 ? rad : 0, i == n - 1 ? rad : 0, at);
		t.color = i == sel || k > 0.5f ? COL_WHITE : COL_FG;
		{
			qwl_rect_t c = ROffset(RInsetXY(cell, pad, 0), -14 * (1 - e), 0);
			if (icon) {
				float ih = cap * TAB_ICON_H;
				UI_PicTint(Rect(c.x, c.y + (c.h - ih) / 2, ih, ih), icon, t.color, 1.0f);
				c.x += ih + cap * TAB_ICON_GAP;
				c.w -= ih + cap * TAB_ICON_GAP;
			}
			if (badge > 0) {   // the count after the label, the two centred together
				float bw = NavBadgeW(t, badge) + cap * TAB_BADGE_GAP;
				NavBadge(c, t, badge, i == sel);
				c.w -= bw;
			}
			UI_TextBox(c, t, HA_CENTER, VA_MIDDLE, labels[i]);
		}
		UI_Region(id0 + i, cell);
		x += w;
	}
	Draw_SetOverallAlpha(a0);
}

// A page's own tabs in a top bar (the ones it holds in place of the nav).
void UI_NavTabs(qwl_rect_t bar, float px, float pad, const char *const *labels, const char *const *icons, int n, int sel, int id0, float in)
{
	const int *badges = nav_badges;
	nav_badges = NULL;   // (one call's)
	NavTabs(bar, px, pad, labels, icons, n, sel, id0, in, 0, badges);
}

// A page's own tabs on a band under the top bar (Overwatch's sub-bar, in
// place of a page title and a tab row): its tabs on a pill, its corners
// rounded. bar gives its left, top and height, and its width: the tabs' own
// (UI_SubNavWidth), or on its way there; what's past it is cut.
void UI_SubNav(qwl_rect_t bar, float px, float pad, const char *const *labels, const char *const *icons, int n, int sel, int id0, float in)
{
	float rad = bar.h * 0.14f;
	nav_badges = NULL;   // (UI_NavTabs's alone: a count set for it is never kept past a nav drawn)
	if (bar.w < 1) return;
	Fill_Ends(bar, rad, rad, COL_NAVBAR, 1.0f);   // the top bar's own colour
	UI_ClipBegin(bar);
	NavTabs(bar, px, pad, labels, icons, n, sel, id0, in, rad, NULL);
	UI_ClipEnd();
}

// ---------------------------------------------------------------------------
// chips: caps labels, the selected one in an accent wash that glides. Padding,
// gap and corner follow the height (the web's 34px chip: 32 / 6 / 6).

#define CHIP_PAD (32.0f / 34.0f)   // a chip's label this much of its height in from its ends (both told)...
#define CHIP_GAP (6.0f / 34.0f)    // ...the chips this much of it apart

static qwl_text_t ChipText(float px)
{
	qwl_text_t t = TLabel(px, COL_FG_2);
	t.track = 0.2f;
	return t;
}

void UI_OnOff(qwl_rect_t sw, qbool on)
{
	qwl_text_t t = TLabel(9, COL_FG_DIM);
	t.track = 0.25f;
	UI_NineSlice(sw, 8, "rr-surface-3", 0.8f);
	UI_NineSlice(Rect(on ? sw.x + sw.w / 2 + 2 : sw.x + 3, sw.y + 3, sw.w / 2 - 5, sw.h - 6), 6, on ? "rr-accent" : "rr-button-dark-hot", 1.0f);
	t.color = on ? COL_FG_DIM : COL_WHITE;
	UI_TextBox(Rect(sw.x, sw.y, sw.w / 2, sw.h), t, HA_CENTER, VA_MIDDLE, "OFF");
	t.color = on ? COL_WHITE : COL_FG_DIM;
	UI_TextBox(Rect(sw.x + sw.w / 2, sw.y, sw.w / 2, sw.h), t, HA_CENTER, VA_MIDDLE, "ON");
}

#define CHECK_TICK  0.62f   // a checkbox's tick, this much of its side
#define CHECK_RIM_A 0.25f   // ...its edge when it's empty

void UI_Check(qwl_rect_t box, qbool on)
{
	float k = box.w * CHECK_TICK;
	if (on) {
		UI_NineSlice(box, QWL_RADIUS_SOFT, "rr-accent", 1.0f);
		UI_PicTint(RCentered(box, k, k), "icon-check", COL_WHITE, 1.0f);
		return;
	}
	UI_NineSlice(box, QWL_RADIUS_SOFT, "rr-surface-3", 1.0f);
	UI_NineSliceTint(box, QWL_RADIUS_SOFT, "rim-white", COL_WHITE, CHECK_RIM_A);
}

void UI_KeyChip(qwl_rect_t r, int id, int key, qbool waiting)
{
	qwl_text_t t = TLabel(9, waiting || key >= 0 ? COL_WHITE : COL_FG_DIM);
	t.track = 0.15f;
	UI_NineSlice(r, 8, waiting ? "rr-accent" : UI_Hover() == id ? "rr-surface-3" : "rr-surface-2", 1.0f);
	UI_TextBox(r, t, HA_CENTER, VA_MIDDLE, waiting ? "PRESS A KEY" : key >= 0 ? UI_Upper(Key_KeynumToString(key)) : "UNBOUND");
	UI_Region(id, r);
	if (waiting && UI_Hover() == id) UI_Tooltip("Press a key, or click here with the mouse button you want. ESC, or a click anywhere else: never mind.");
}

void UI_UnbindButton(qwl_rect_t r, int id)
{
	qbool hot = UI_Hover() == id;
	UI_Pic(Rect(r.x + (r.w - 16) / 2, r.y + (r.h - 16) / 2, 16, 16), "icon-trash", hot ? 1.0f : 0.5f);   // the icon alone: no box
	UI_Region(id, r);
	if (hot) UI_Tooltip("Unbind");
}

void UI_IconButton(int id, qwl_rect_t r, const char *icon, color_t fill, color_t ink)
{
	qbool hot = UI_Hover() == id;
	float s = min(r.w, r.h) * 0.5f;
	UI_GrowBegin(id, r);   // under the pointer it grows a little
	UI_Card(r, fill);
	if (hot) UI_Card(r, QWL_RGB(HEX_WHITE, 30));   // lighter under the pointer
	UI_PicTint(RCentered(r, s, s), icon, ink, 1.0f);
	UI_Region(id, r);
	UI_GrowEnd();
}

void UI_SliderTrack(qwl_rect_t track, float u, qbool hot, qbool dim)
{
	u = bound(0, u, 1);
	UI_NineSlice(track, 3, "rr-surface-3", 1.0f);
	UI_NineSlice(Rect(track.x, track.y, max(6.0f, track.w * u), track.h), 3, dim ? "rr-surface-row-hot" : "rr-accent", 1.0f);
	UI_Circle(track.x + track.w * u, track.y + track.h / 2, hot ? 8 : 7, COL_WHITE);
}

float UI_ChipsWidth(float h, float px, const char *const *labels, int n)
{
	qwl_text_t t = ChipText(px);
	float pad = h * CHIP_PAD, gap = h * CHIP_GAP, w = 0;
	int i;
	for (i = 0; i < n; i++) w += UI_TextWidth(t, labels[i]) + pad + (i ? gap : 0);
	return w;
}

float UI_Chips(float x0, float y, float h, float px, const char *const *labels, int n, int sel, int id0,
               unsigned inert, qwl_glide_t *g, float dt)
{
	qwl_text_t t = ChipText(px);
	float pad = h * CHIP_PAD, gap = h * CHIP_GAP;
	float x = x0, sx = 0, sw = 0;
	int i;
	for (i = 0; i < n; i++) {
		float w = UI_TextWidth(t, labels[i]) + pad;
		if (i == sel) { sx = x; sw = w; }
		x += w + gap;
	}
	UI_Glide(g, sx, sw, dt, 16.0f);
	UI_NineSlice(Rect(g->x, y, g->w, h), gap, "rr-accent-dim", 1.0f);
	x = x0;
	for (i = 0; i < n; i++) {
		float w = UI_TextWidth(t, labels[i]) + pad;
		qbool off = (inert >> i) & 1;
		t.color = i == sel ? COL_ACCENT_HOT : off ? COL_FG_FAINT : UI_Hover() == id0 + i ? COL_WHITE : COL_FG_2;
		UI_TextBox(Rect(x, y, w, h), t, HA_CENTER, VA_MIDDLE, labels[i]);
		if (!off) UI_Region(id0 + i, Rect(x, y, w, h));
		x += w + gap;
	}
	return x - gap - x0;
}

// The same choice as boxes standing in the page (a division, a category): the
// one picked filled in the accent (soft: only shaded in it, its edge lit).

#define PICK_PX  0.4f    // a box's label, of its height...
#define PICK_PAD 0.52f   // ...the room each side of it
#define PICK_GAP 0.2f    // the boxes apart

static qwl_text_t PickText(float h)
{
	qwl_text_t t = THead(h * PICK_PX, COL_FG_2);
	t.track = 0.1f;
	return t;
}

float UI_PickRowWidth(float h, const qwl_pickrow_t *p)
{
	float w = 0;
	int i;
	for (i = 0; i < p->n; i++) w += UI_TextWidth(PickText(h), p->labels[i]) + 2 * h * PICK_PAD + (i ? h * PICK_GAP : 0);
	return w;
}

float UI_PickRow(float x0, float y, float h, const qwl_pickrow_t *p)
{
	qwl_text_t t = PickText(h);
	float x = x0;
	int i;
	for (i = 0; i < p->n; i++) {
		qwl_rect_t b = Rect(x, y, UI_TextWidth(t, p->labels[i]) + 2 * h * PICK_PAD, h);
		qbool on = i == p->sel;
		UI_GrowBegin(p->id0 + i, b);
		if (on && !p->soft) UI_Card(b, COL_ACCENT);
		else UI_Box(b, on ? COL_ACCENT_SHADE : UI_Hover() == p->id0 + i ? COL_ROW_HOT : COL_ROW);
		if (on && p->soft) UI_NineSlice(b, QWL_RADIUS_SOFT, "rim-accent", 1.0f);
		t.color = on || UI_Hover() == p->id0 + i ? COL_WHITE : COL_FG_2;
		UI_TextBox(b, t, HA_CENTER, VA_MIDDLE, p->labels[i]);
		UI_Region(p->id0 + i, b);
		UI_GrowEnd();
		x += b.w + h * PICK_GAP;
	}
	return x - h * PICK_GAP - x0;
}

// ---------------------------------------------------------------------------
// a row's cell: the part of its box at its right end, all of it one button
// (a game's WATCH)

void UI_CellShade(qwl_rect_t b, qwl_rect_t cell, color_t c, float a)
{
	UI_ClipBegin(Rect(b.x, max(b.y, cell.y + 1), b.w - 1, min(b.y + b.h, cell.y + cell.h - 1) - max(b.y, cell.y + 1)));
	UI_NineSliceTint(Rect(cell.x - 2 * QWL_RADIUS_SOFT, cell.y + 1, cell.w + 2 * QWL_RADIUS_SOFT - 1, cell.h - 2),
	                 QWL_RADIUS_SOFT - 1, "rr-white", c, a);
	UI_ClipEnd();
}

#define CELL_ICON   0.8f    // a cell's button, of its label's size: its icon...
#define CELL_GAP    0.57f   // ...the icon and the label apart...
#define CELL_PAD    1.0f    // ...the room kept either side...
#define CELL_KICKER 0.5f    // ...the line over it, its size...
#define CELL_RISE   1.2f    // ...and how far over it

void UI_CellButton(int id, qwl_rect_t b, qwl_rect_t cell, const qwl_cellbtn_t *L)
{
	float k = UI_HoverK(id), ic = L->icon ? L->px * CELL_ICON : 0, gap = L->icon ? L->px * CELL_GAP : 0, lw, x, ty;
	qwl_text_t t = THead(L->px, k > 0.5f ? COL_WHITE : L->ink), kt = TLabel(L->px * CELL_KICKER, k > 0.5f ? COL_WHITE : COL_FG_DIM);
	t.track = 0.1f; kt.track = 0.32f;
	lw = UI_TextWidth(t, L->label);
	lw = min(lw, b.w - 2 * L->px * CELL_PAD - ic - gap);
	x = b.x + (b.w - (ic + gap + lw)) / 2;
	ty = b.y + (b.h - UI_CapHeight(t)) / 2 + (L->kicker ? L->px * CELL_KICKER : 0);
	UI_CellShade(b, cell, L->fill, L->rest + (1 - L->rest) * k);
	UI_PicTint(Rect(b.x, b.y, 2, b.h), "solid-white", L->fill, 1.0f);
	if (L->kicker) UI_TextBox(Rect(b.x, ty - L->px * CELL_RISE, b.w, 0), kt, HA_CENTER, VA_TOP, L->kicker);
	if (L->icon) UI_PicTint(Rect(x, ty + (UI_CapHeight(t) - ic) / 2, ic, ic), L->icon, t.color, 1.0f);
	UI_TextFit(x + ic + gap, ty, t, lw + 1, L->label);
	UI_Region(id, b);
}

// ---------------------------------------------------------------------------
// card and box: a flat fill, its corners soft (QWL_RADIUS_SOFT) — every card,
// row and panel the same. A card is a colour of its own (a badge, a bar, a
// picked tile); a box (COL_ROW and its kin) is edged in COL_BOX_RIM, crisp on
// the dark ground.

void UI_Card(qwl_rect_t r, color_t c)
{
	UI_NineSliceTint(r, QWL_RADIUS_SOFT, "rr-white", c, 1.0f);
}

void UI_Box(qwl_rect_t r, color_t c)
{
	UI_Card(r, c);
	UI_NineSliceTint(r, QWL_RADIUS_SOFT, "rim-white", COL_BOX_RIM, 1.0f);
}

// ---------------------------------------------------------------------------
// tooltip: what's under the pointer named, by a page, each frame it's there
// (UI_Tooltip); held on it a moment, it shows by the pointer over everything
// (UI_DrawTooltip, the screen's, last): a dark label, its edge in the box's
// line, kept on the screen. One too long for a label (an explanation) is a
// short paragraph instead, wrapped at TIP_WRAP.

#define TIP_DELAY 0.35f   // on it this long first...
#define TIP_FADE  0.10f   // ...then in over this
#define TIP_H     26
#define TIP_PAD     11      // its text this far in from either end
#define TIP_BY      14      // ...it this far right of the pointer...
#define TIP_UNDER   22      // ...and this far under it (over it, TIP_OVER, when there's no room under)
#define TIP_OVER    10
#define TIP_MARGIN  8       // ...kept this far in from the screen's edges
#define TIP_WRAP    300     // a label wider than this is wrapped, its text this wide at most
#define TIP_LINE    18      // ...its lines this far apart

static char tip_ask[320], tip_on[320];   // asked for this frame; and the one being held on
static double tip_since;
static qbool tip_anchored;      // asked for over a thing (UI_TooltipAt), not by the pointer...
static qwl_rect_t tip_anchor;   // ...that thing

void UI_Tooltip(const char *text)
{
	strlcpy(tip_ask, text, sizeof(tip_ask));
	tip_anchored = false;
}

void UI_TooltipAt(const char *text, qwl_rect_t over)
{
	strlcpy(tip_ask, text, sizeof(tip_ask));
	tip_anchored = true;
	tip_anchor = over;
}

void UI_DrawTooltip(void)
{
	qwl_text_t t = TLabel(10, COL_WHITE), p = TBody(12, COL_WHITE);
	float a, w, h = TIP_H, x, y, old;
	qbool wrap;
	if (strcmp(tip_ask, tip_on)) {   // another thing (or nothing): held on it from now
		strlcpy(tip_on, tip_ask, sizeof(tip_on));
		tip_since = UI_Now();
	}
	tip_ask[0] = '\0';   // (asked for again next frame, or gone)
	a = bound(0.0f, (float)(UI_Now() - tip_since - TIP_DELAY) / TIP_FADE, 1.0f);
	if (!tip_on[0] || a <= 0 || qwl_ui.mx < 0) return;
	t.track = 0.15f;
	w = UI_TextWidth(t, tip_on);
	wrap = w > TIP_WRAP;
	if (wrap) {
		w = UI_TextWidth(p, tip_on);
		w = min(w, (float)TIP_WRAP);
		h = UI_ParagraphHeight(p, w, TIP_LINE, tip_on) + 2 * TIP_PAD - (TIP_LINE - UI_CapHeight(p));   // the last line's leading isn't room
	}
	w += 2 * TIP_PAD;
	if (tip_anchored) {   // centred just over the thing it names, else just under it (no room over)
		x = bound((float)TIP_MARGIN, tip_anchor.x + (tip_anchor.w - w) / 2, CW - w - TIP_MARGIN);
		y = tip_anchor.y - h - 6 >= TIP_MARGIN ? tip_anchor.y - h - 6 : tip_anchor.y + tip_anchor.h + 6;
	}
	else {
		x = min(qwl_ui.mx + TIP_BY, CW - w - TIP_MARGIN);
		y = qwl_ui.my + TIP_UNDER + h > CH - TIP_MARGIN ? qwl_ui.my - h - TIP_OVER : qwl_ui.my + TIP_UNDER;   // under the pointer, else over it
	}
	old = Draw_MultiplyOverallAlpha(a);
	UI_Box(Rect(x, y, w, h), QWL_RGB(QWL_HEX_SHADE, 255));
	if (wrap) UI_Paragraph(x + TIP_PAD, y + TIP_PAD, p, w - 2 * TIP_PAD, TIP_LINE, tip_on);
	else UI_TextBox(Rect(x, y, w, TIP_H), t, HA_CENTER, VA_MIDDLE, tip_on);
	Draw_SetOverallAlpha(old);
}

// ---------------------------------------------------------------------------
// dropdown: one choice of a few, after Overwatch's (Skarmbild 2026-10-07
// 163949) in our dark tones: a box, the choice in bold caps and a solid
// chevron, growing a little under the pointer; open, a panel under it with
// the options, the one picked (or under the pointer) a light pill

#define DROP_GROW 0.04f   // under the pointer, this much bigger (at once: UI_HoverKQuick)

// The box at `box` (id), and while `open` its options under it (id + 1 + i)
// and the rest of the screen a backdrop (id + 1 + n), so a click outside
// reaches the page to close it. Draw it after what it may open over: the
// last region takes the pointer. The page keeps whether it's open, toggles it
// on the box, takes an option and closes it, and closes it on the backdrop
// or ESC.
static const qwl_drop_look_t ui_drop_dark = { HEX_DROP, HEX_DROP_HOT, HEX_WHITE };
const qwl_drop_look_t ui_drop_light = { HEX_DROP_PILL, HEX_WHITE, HEX_DROP_INK };

void UI_Dropdown(qwl_rect_t box, int id, const char *const *labels, int n, int sel, qbool open)
{
	UI_DropdownLook(box, id, labels, n, sel, open, &ui_drop_dark);
}

void UI_DropdownLook(qwl_rect_t box, int id, const char *const *labels, int n, int sel, qbool open, const qwl_drop_look_t *look)
{
	float k = UI_HoverKQuick(id), s = 1 + DROP_GROW * k, h = box.h * s, w = box.w * s, rad = QWL_RADIUS_SOFT;
	qwl_rect_t b = Rect(box.x + (box.w - w) / 2, box.y + (box.h - h) / 2, w, h);
	qwl_text_t t = THead(h * 0.46f, QWL_RGB(look->ink, 255));   // its caps a third of the box, as Overwatch's
	int i, lit = -1;
	t.track = 0.02f;
	if (open) UI_Backdrop(id + 1 + n, Rect(0, 0, CW, CH));
	UI_NineSliceTint(b, rad, "rr-white", QWL_RGB(k > 0.5f || open ? look->box_hot : look->box, 255), 1.0f);
	UI_TextBox(Rect(b.x + h * 0.42f, b.y, b.w, b.h), t, HA_LEFT, VA_MIDDLE, sel >= 0 && sel < n ? labels[sel] : "");
	UI_PicTint(Rect(b.x + b.w - h * 0.42f - h * 0.44f, b.y + h * 0.39f, h * 0.44f, h * 0.22f),
	           open ? "icon-caret-up" : "icon-caret-down", QWL_RGB(look->ink, 255), 1.0f);
	UI_Region(id, box);
	if (!open) return;
	{
		float pad = box.h * 0.14f;
		qwl_rect_t p = Rect(box.x, box.y + box.h + box.h * 0.14f, box.w, 2 * pad + n * box.h);
		for (i = 0; i < n; i++) if (UI_Hover() == id + 1 + i) lit = i;
		if (lit < 0) lit = sel;   // nothing under the pointer: the one picked
		UI_Drop(p, 18, 0.9f);
		UI_NineSliceTint(p, rad, "rr-white", COL_DROP_MENU, 1.0f);
		t = THead(box.h * 0.46f, COL_WHITE);
		t.track = 0.02f;
		for (i = 0; i < n; i++) {
			qwl_rect_t o = Rect(p.x + pad, p.y + pad + i * box.h, p.w - 2 * pad, box.h);
			if (i == lit) UI_NineSliceTint(o, rad, "rr-white", COL_DROP_PILL, 1.0f);
			t.color = i == lit ? COL_DROP_INK : COL_WHITE;
			UI_TextBox(Rect(o.x + box.h * 0.28f, o.y, o.w, o.h), t, HA_LEFT, VA_MIDDLE, labels[i]);
			UI_Region(id + 1 + i, o);
		}
	}
}

// ---------------------------------------------------------------------------
// wash: a colour fading in from a rounded box's left edge

// `c` at `a` from r's left edge, easing out over `len`, keeping r's rounded
// corners (`radius`): one picture, its corners cut row by row
// (UI_PicRoundedTintAt), so no seam runs down the box where a cap would meet
// the fade (a hover's scale, a stronger wash, showed one).
void UI_WashLeft(qwl_rect_t r, float radius, color_t c, float a, float len)
{
	UI_PicRoundedTintAt(r, Rect(r.x, r.y, len, r.h), "hwash", c, radius, a);
}

qwl_rect_t UI_PanelLeft(qwl_rect_t box, float w, color_t c)
{
	qwl_rect_t p = Rect(box.x + 1, box.y + 1, w - 1, box.h - 2);
	UI_ClipBegin(p);   // one shape: its card runs on past its right edge, cut there (a fill over a card would draw its strip twice in a fade)
	UI_NineSliceTint(Rect(p.x, p.y, p.w + 2 * QWL_RADIUS_SOFT, p.h), QWL_RADIUS_SOFT - 1, "rr-white", c, 1.0f);
	UI_ClipEnd();
	return p;
}

// ...the same from r's right edge, rising in toward it over `len` (ramp-x).
void UI_WashRight(qwl_rect_t r, float radius, color_t c, float a, float len)
{
	UI_PicRoundedTintAt(r, Rect(r.x + r.w - len, r.y, len, r.h), "ramp-x", c, radius, a);
}

// The part of a rounded bar from f0 to f1 (0..1 along it): the whole bar's
// shape, cut to the part — round where the bar ends, flat where it meets the
// next part.
void UI_BarPart(qwl_rect_t bar, float radius, float f0, float f1, color_t c, float a)
{
	if (f1 <= f0) return;
	UI_ClipBegin(Rect(bar.x + bar.w * f0, bar.y, bar.w * (f1 - f0), bar.h));
	UI_NineSliceTint(bar, radius, "rr-white", c, a);
	UI_ClipEnd();
}

// ---------------------------------------------------------------------------
// depth: a soft shadow under a box

// Cast a little down, `spread` its reach (drop-soft, a nine-slice).
void UI_Drop(qwl_rect_t r, float spread, float a)
{
	UI_NineSlice(Rect(r.x - spread * 0.7f, r.y - spread * 0.4f, r.w + spread * 1.4f, r.h + spread * 1.6f), spread, "drop-soft", a);
}

// ---------------------------------------------------------------------------
// status: progress that can't be measured yet, live

// A light travelling the track, for work that can't say how far along it is.
void UI_ProgressSweep(qwl_rect_t bar, float radius)
{
	float u = (float)fmod(UI_AnimTime() * 0.8, 1.0);
	UI_ClipBegin(bar);
	UI_NineSlice(Rect(bar.x - bar.w * 0.3f + u * bar.w * 1.3f, bar.y, bar.w * 0.3f, bar.h), radius, "rr-accent", 1.0f);
	UI_ClipEnd();
}

// The accent's pulse: 0..1 and back, on the UI's loop clock (still for the
// screenshot pass).
float UI_PulseK(void)
{
	return 0.5f + 0.5f * (float)sin(UI_AnimTime() * 4);
}

color_t UI_Pulse(unsigned hex, int lo)
{
	return QWL_RGB(hex, (int)(lo + (255 - lo) * UI_PulseK()));
}

// The green of something happening now, breathing.
color_t UI_LivePulse(void)
{
	return QWL_RGB(QWL_HEX_WIN, (int)(150 + 105 * sin(UI_AnimTime() * 4)));
}

// ---------------------------------------------------------------------------
// scroll: a target the input moves, a position easing after it

void UI_ScrollStep(qwl_scroll_t *s, float dt)
{
	s->to = bound(0, s->to, s->max);
	s->pos = UI_Ease(s->pos, s->to, dt, 14.0f);
}

void UI_ScrollBy(qwl_scroll_t *s, float units)
{
	s->to = bound(0, s->to + units, s->max);
}

void UI_ScrollReset(qwl_scroll_t *s)
{
	s->pos = s->to = 0;
}

void UI_ScrollThumb(qwl_rect_t track, const qwl_scroll_t *s)
{
	float th, ty;
	if (s->max <= 0) return;
	th = track.h * track.h / (track.h + s->max);
	ty = track.y + (track.h - th) * s->pos / s->max;
	UI_NineSlice(Rect(track.x, ty, track.w, th), track.w / 2, "rr-white", 0.18f);
}

// ---------------------------------------------------------------------------
// turntable: a thing on show (a relic, the warrior) turned by dragging it

#define TURN_DOUBLE 0.35    // two presses on it this close: a double-click
#define TURN_RATE   0.45f   // degrees it turns a unit the pointer's dragged
#define TURN_IDLE   4.0     // seconds after a drag before it's left alone (UI_TurnIdle)

void UI_TurnReset(qwl_turn_t *t)
{
	t->yaw = 0;
	t->touched = -100;
	t->drag = false;
}

void UI_TurnMouse(qwl_turn_t *t, const mouse_state_t *ms)
{
	qbool over = qwl_ui.mx >= t->over.x && qwl_ui.mx <= t->over.x + t->over.w && qwl_ui.my >= t->over.y && qwl_ui.my <= t->over.y + t->over.h;
	if (ms->button_down == 1 && over) {
		if (curtime - t->click_t < TURN_DOUBLE) UI_TurnReset(t);
		else t->drag = true;
		t->click_t = curtime;
	}
	if (ms->button_up == 1 || !ms->buttons[1]) t->drag = false;
	if (t->drag) {
		t->yaw += (float)(ms->x - ms->x_old) * TURN_RATE;
		t->touched = curtime;
	}
}

qbool UI_TurnIdle(const qwl_turn_t *t)
{
	return !t->drag && curtime - t->touched > TURN_IDLE;
}

// ---------------------------------------------------------------------------
// text field

static const char *field_fill = "rr-surface-2";   // the next UI_TextField's plate (UI_TextFieldFill)...
#define FIELD_PX 14.0f
static float field_px = FIELD_PX;                  // ...and its text's size (UI_TextFieldPx), the next field's (either kind)

void UI_TextFieldPx(float px)
{
	field_px = px;
}

void UI_TextFieldFill(const char *nine)
{
	field_fill = nine;
}

// Where a text wider than its field is shown from: the first byte that
// keeps the caret (at pos) in view, found by halving (a few measures, not one
// per byte). Main thread (a static buffer).
static int Field_From(qwl_text_t t, const char *shown, int pos, float w)
{
	static char part[MAX_EDITTEXT + 1];
	int lo = 0, hi = pos;
	while (lo < hi) {   // the least `from` with [from, pos) inside w
		int mid = (lo + hi) / 2;
		strlcpy(part, shown + mid, sizeof(part));
		part[pos - mid] = '\0';
		if (UI_TextWidth(t, part) <= w) hi = mid;
		else lo = mid + 1;
	}
	return lo;
}

// A field's text in `in` (its height the field's): what's typed (as `kind`
// shows it), else the placeholder (NULL: none); focused, the caret after
// what's before it, typing coming in the player's keyboard layout. A text
// wider than the field shows the part round the caret, clipped to it.
static void Field_Text(qwl_rect_t in, const struct CEditBox_s *e, const char *placeholder, qbool focused, qwl_field_t kind)
{
	char shown[MAX_EDITTEXT + 1];
	float px = field_px;
	qwl_text_t t = TBody(px, COL_FG);
	int i, len = (int)strlen(e->text), pos = min((int)e->pos, len), from;
	field_px = FIELD_PX;   // (one field's: read here, whichever drew it)
	if (focused) QWL_Host_TextFocus();
	if (kind == FIELD_SECRET) {
		for (i = 0; i < len; i++) shown[i] = '*';
		shown[len] = '\0';
	}
	else strlcpy(shown, e->text, sizeof(shown));
	if (!len && placeholder) {
		UI_TextBox(in, TBody(px, COL_FG_DIM), HA_LEFT, VA_MIDDLE, placeholder);
		from = 0;
	}
	else {
		qbool wide = UI_TextWidth(t, shown) > in.w - 4;
		from = wide ? Field_From(t, shown, pos, in.w - 4) : 0;
		if (wide) UI_ClipBegin(in);
		UI_TextBox(in, t, HA_LEFT, VA_MIDDLE, shown + from);
		if (wide) UI_ClipEnd();
	}
	if (focused && (((int)(UI_AnimTime() * 2)) & 1)) {   // the caret, after what's before it
		char head[MAX_EDITTEXT + 1];
		strlcpy(head, shown + from, sizeof(head));
		head[pos - from] = '\0';
		UI_Fill(Rect(in.x + UI_TextWidth(t, head) + 1, in.y + 9, 1.5f, in.h - 18), COL_ACCENT);
	}
}

void UI_TextField(int id, qwl_rect_t r, const struct CEditBox_s *e, const char *placeholder, qbool focused, qwl_field_t kind)
{
	UI_NineSlice(r, QWL_RADIUS_SOFT, field_fill, 1.0f);   // a card's corner, as the dropdowns beside it
	field_fill = "rr-surface-2";   // one call's (its size too: Field_Text)
	if (focused) UI_NineSlice(Rect(r.x - 1, r.y - 1, r.w + 2, r.h + 2), QWL_RADIUS_SOFT + 1, "rim-accent", 1.0f);
	Field_Text(Rect(r.x + 14, r.y, r.w - 28, r.h), e, placeholder, focused, kind);
	UI_Region(id, r);
}

#define LINE_THIN 1.0f   // an underlined field's line; focused, this thick in the accent
#define LINE_HOT  2.0f

void UI_TextLine(int id, qwl_rect_t r, const struct CEditBox_s *e, qbool focused, qwl_field_t kind)
{
	qbool hot = UI_Hover() == id;
	Field_Text(r, e, NULL, focused, kind);
	if (focused) UI_Fill(Rect(r.x, r.y + r.h - LINE_HOT, r.w, LINE_HOT), COL_ACCENT);
	else UI_Fill(Rect(r.x, r.y + r.h - LINE_THIN, r.w, LINE_THIN), hot ? COL_FG_DIM : COL_BORDER_STRONG);
	UI_Region(id, r);
}

/*
QWLeague screen — SET UP MY QUAKE's HOW IT LOOKS step, in tabs, each a column
of settings (scrolled when it's taller than the room) beside a live preview:

- VIEW: the weapon model shown or not, field of view (a slider, a field), the
  crosshair (its style: the built-in ones and the pictures in crosshairs/,
  its grid, size and colour).
- WORLD: textures (sharp to blurry: gl_picmip 0-6; the largest one may be:
  gl_max_size; smooth or pixelated: gl_texturemode), flat colours (walls, floors
  or both, shaded / tinted / bright, a colour each), a plain sky in a colour,
  flat liquids in a colour (water, lava), brightness (gamma, contrast).
- EFFECTS: to come.

The preview is the game itself in a frame (the player's own view: their gun,
every setting as it plays; a private local game started for it when there's
no game, on dm2, dm3, e1m2 or schloss, walked in its frame if the player
wants (ESC back), ended with the wizard: qwl_host.c), the crosshair in the
middle (QWL_Draw_CrosshairPreview: the engine draws none over a menu).

Every change is the setting itself, then and there; the wizard puts them back
when it's left without saving (its wiz_cvars). The page and the rest:
qwl_page_setup.c, qwl_page_setup.h.
*/

#include "qwl_page_setup.h"
#include "qwl_match.h"
#include "qwl_host.h"
#include "Ctrl_EditBox.h"

#define LK_IMAGES    64       // crosshair pictures shown at most (one row, scrolled)
#define LK_SCALES    4        // crosshairscale 0-3 offered (4, 5: bigger than anyone plays; under 0 the engine has none)
#define LK_MAPS      4        // the preview's maps
#define LK_STYLES    7        // the chips: none, then the built-in looks (lk_style)
#define LK_PICMIPS   7        // gl_picmip 0-6
#define LK_MAXSIZES  6        // gl_max_size offered
#define LK_TMODES    2        // gl_texturemode: smooth, pixelated
#define LK_FLATS     4        // r_drawflat: off, walls, floors, both
#define LK_FMODES    3        // r_drawflat_mode: shaded, tinted, bright

enum { LK_VIEW, LK_WORLD, LK_EFFECTS, LK_TABS };

// The colour pickers: each a setting ("R G B"), picked in HSV.
enum { PK_CROSS, PK_WALL, PK_FLOOR, PK_SKY, PK_WATER, PK_LAVA, LK_PICKERS };
static const char *const lk_pick_cvar[LK_PICKERS] = { "crosshaircolor", "r_wallcolor", "r_floorcolor", "r_skycolor", "r_watercolor", "r_lavacolor" };

// The sliders, each with a field for any value the setting takes: its
// setting, the slider's ends (where people play), the field's, how it's written.
typedef struct { const char *cvar; float lo, hi, flo, fhi; const char *fmt; } lk_slider_t;
enum { SL_FOV, SL_SIZE, SL_GAMMA, SL_CONTRAST, LK_SLIDERS };
static const lk_slider_t lk_slider[LK_SLIDERS] = {
	{ "fov",           70,    140,  10,    140, "%.0f" },
	{ "crosshairsize", 0.05f, 3,    0.05f, 20,  "%.2f" },
	{ "gl_gamma",      0.3f,  1.5f, 0.3f,  3,   "%.2f" },
	{ "gl_contrast",   1,     2,    1,     3,   "%.2f" },
};

enum {
	HIT_LTAB0 = QWL_HITS_LOOKS, HIT_LTAB_LAST = HIT_LTAB0 + LK_TABS - 1,
	HIT_LSL0, HIT_LSL_LAST = HIT_LSL0 + LK_SLIDERS - 1,             // a slider
	HIT_LSF0, HIT_LSF_LAST = HIT_LSF0 + LK_SLIDERS - 1,             // ...its field
	HIT_LSV0, HIT_LSV_LAST = HIT_LSV0 + LK_PICKERS - 1,             // a picker's square
	HIT_LHUE0, HIT_LHUE_LAST = HIT_LHUE0 + LK_PICKERS - 1,          // ...its hue bar
	HIT_LGUN,
	HIT_LSTYLE0, HIT_LSTYLE_LAST = HIT_LSTYLE0 + LK_STYLES - 1,   // a style chip (lk_style)
	HIT_LIMG0, HIT_LIMG_LAST = HIT_LIMG0 + LK_IMAGES - 1,          // a crosshairs/ picture
	HIT_LSCALE0, HIT_LSCALE_LAST = HIT_LSCALE0 + LK_SCALES - 1,    // crosshairscale
	HIT_LPREV, HIT_LNEXT,                                          // the styles' row: back / on (no wheel needed)
	HIT_LMAP0, HIT_LMAP_LAST = HIT_LMAP0 + LK_MAPS - 1,            // the preview's map
	HIT_LWALK,                                                     // walk it
	HIT_LPICMIP0, HIT_LPICMIP_LAST = HIT_LPICMIP0 + LK_PICMIPS - 1,
	HIT_LMAXSZ0, HIT_LMAXSZ_LAST = HIT_LMAXSZ0 + LK_MAXSIZES - 1,
	HIT_LTMODE0, HIT_LTMODE_LAST = HIT_LTMODE0 + LK_TMODES - 1,
	HIT_LFLAT0, HIT_LFLAT_LAST = HIT_LFLAT0 + LK_FLATS - 1,
	HIT_LFMODE0, HIT_LFMODE_LAST = HIT_LFMODE0 + LK_FMODES - 1,
	HIT_LSKY, HIT_LTURB,
	HIT_LLAST = HIT_LTURB
};

static int lk_tab_now;
static float lk_pick_hsv[LK_PICKERS][3];  // each picker's colour, as picked
static qwl_scroll_t lk_img_scroll;        // the styles' row, scrolled sideways (the wheel over it)
static qwl_scroll_t lk_col_scroll[LK_TABS];   // each tab's column, scrolled (the wheel over it)
TRANSIENT static float lk_col_h[LK_TABS];     // ...how tall it was last drawn
TRANSIENT static qwl_rect_t lk_img_rect, lk_col_rect;   // where they were drawn
TRANSIENT static char lk_images[LK_IMAGES][QWL_SKIN_NAME];
TRANSIENT static int  lk_nimages = -1;    // -1: not looked for yet
TRANSIENT static int  lk_drag;            // 0 none; a slider (HIT_LSL*) or a picker's square / hue (HIT_LSV*, HIT_LHUE*) dragged
TRANSIENT static qwl_rect_t lk_track[LK_SLIDERS], lk_sv[LK_PICKERS], lk_hue[LK_PICKERS];   // where they were drawn (0 wide: not)
TRANSIENT static int  lk_focus;           // the field typed into: HIT_LSF* (0 none)
TRANSIENT static CEditBox lk_field;

// The style chips' `crosshair`: none, then each look the engine has (6 is
// drawn as 7, the square: one chip for both).
static const int lk_style[LK_STYLES] = { 0, 1, 2, 3, 4, 5, 7 };

// The maps the preview's own game can be on: the ones everyone knows, in
// different light.
static const char *const lk_map[LK_MAPS] = { "dm2", "dm3", "e1m2", "schloss" };

// TEXTURES' other two: the most any texture may be (gl_max_size: under it,
// all of them blurred more, beyond what gl_picmip does) and how they're
// filtered (gl_texturemode: smooth, or pixelated up close).
static const int lk_maxsize[LK_MAXSIZES] = { 2048, 512, 256, 128, 64, 32 };
static const char *const lk_tmode[LK_TMODES] = { "GL_LINEAR_MIPMAP_LINEAR", "GL_NEAREST_MIPMAP_NEAREST" };

static const char *const lk_tab[LK_TABS] = { "VIEW", "WORLD", "EFFECTS" };

static const char *L_Get(const char *name)
{
	cvar_t *v = Cvar_Find(name);
	return v ? v->string : "";
}

static void L_Set(const char *name, const char *value)
{
	cvar_t *v = Cvar_Find(name);
	char buf[64];
	if (!v || !strcmp(v->string, value)) return;
	strlcpy(buf, value, sizeof(buf));
	Cvar_Set(v, buf);
}

// A picker's colour as set ("R G B"), into lk_pick_hsv.
static void L_PickLoad(int k)
{
	int c[3] = { 255, 255, 255 }, i;
	byte rgb[3];
	sscanf(L_Get(lk_pick_cvar[k]), "%d %d %d", &c[0], &c[1], &c[2]);
	for (i = 0; i < 3; i++) rgb[i] = (byte)bound(0, c[i], 255);
	Setup_RGBToHSV(rgb, lk_pick_hsv[k]);
}

static void L_PickApply(int k)
{
	byte rgb[3];
	Setup_HSVToRGB(lk_pick_hsv[k], rgb);
	L_Set(lk_pick_cvar[k], va("%d %d %d", rgb[0], rgb[1], rgb[2]));
}

void Looks_Enter(void)
{
	int k;
	lk_nimages = QWL_Host_Crosshairs(lk_images, LK_IMAGES);
	for (k = 0; k < LK_PICKERS; k++) L_PickLoad(k);
	lk_focus = 0;
	lk_drag = 0;
}

// What was typed stands: a number, in the setting's range; else as it was.
void Looks_Blur(void)
{
	if (lk_focus >= HIT_LSF0 && lk_focus <= HIT_LSF_LAST && lk_field.text[0]) {
		const lk_slider_t *s = &lk_slider[lk_focus - HIT_LSF0];
		float v = (float)atof(lk_field.text);
		if (v > 0) L_Set(s->cvar, va("%g", bound(s->flo, v, s->fhi)));
	}
	lk_focus = 0;
	lk_drag = 0;
}

// ---------------------------------------------------------------------------
// drawing

// Under the pointer, on control id: the setting itself, as it's written in a
// config (and what it means, when that's said).
static void L_Tip(int id, const char *text)
{
	if (UI_Hover() == id) UI_Tooltip(text);
}

// "name value" of a setting as it is now.
static const char *L_Is(const char *cvar)
{
	return va("%s %s", cvar, L_Get(cvar));
}

static void L_Label(float x, float y, const char *str)
{
	qwl_text_t t = TLabel(9, COL_FG_2);
	t.track = 0.2f;
	UI_TextAt(x, y, t, str);
}

static void L_Switch(qwl_rect_t r, int id, const char *label, const char *cvar, qbool on)
{
	qwl_text_t t = TLabel(9, COL_FG_2);
	L_Tip(id, L_Is(cvar));
	t.track = 0.2f;
	UI_NineSlice(r, 8, UI_Hover() == id ? "rr-surface-3" : "rr-surface", 1.0f);
	UI_TextBox(Rect(r.x + 14, r.y, 0, r.h), t, HA_LEFT, VA_MIDDLE, label);
	UI_NineSlice(Rect(r.x + r.w - 60, r.y + (r.h - 20) / 2, 48, 20), 10, on ? "rr-accent" : "rr-button-dark-hot", 1.0f);
	UI_Circle(on ? r.x + r.w - 22 : r.x + r.w - 50, r.y + r.h / 2, 7, COL_WHITE);
	UI_Region(id, r);
}

// A row of chips as wide as w between them, one of them on (-1: none).
static void L_Chips(float x, float y, float w, float h, int base, const char *const *label, int n, int on)
{
	float cw = (w - (n - 1) * 6) / n;
	int i;
	for (i = 0; i < n; i++) {
		qwl_rect_t c = Rect(x + i * (cw + 6), y, cw, h);
		qwl_text_t t = TLabel(9, i == on ? COL_WHITE : COL_FG_2);
		t.track = 0.2f;
		UI_NineSlice(c, 8, i == on ? "rr-accent" : UI_Hover() == base + i ? "rr-surface-3" : "rr-surface", 1.0f);
		UI_TextBox(c, t, HA_CENTER, VA_MIDDLE, label[i]);
		UI_Region(base + i, c);
	}
}

// Slider k's row: its track (where people play) and its field (any value the
// setting takes, typed when focused); pressed and dragged: Looks_Mouse.
static void L_SliderRow(float x, float y, float w, int k)
{
	const lk_slider_t *s = &lk_slider[k];
	float v = (float)atof(L_Get(s->cvar)), u = Clamp01((v - s->lo) / (s->hi - s->lo));
	qwl_rect_t t = Rect(x, y + 14, w - 110, 6);
	UI_NineSlice(t, 3, "rr-surface-3", 1.0f);
	UI_NineSlice(Rect(t.x, t.y, max(6.0f, t.w * u), t.h), 3, "rr-accent", 1.0f);
	UI_Circle(t.x + t.w * u, t.y + 3, 9, COL_WHITE);
	UI_Region(HIT_LSL0 + k, Rect(t.x - 10, y, t.w + 20, 34));
	lk_track[k] = t;
	L_Tip(HIT_LSL0 + k, va("%s %g", s->cvar, v));
	L_Tip(HIT_LSF0 + k, va("%s %g  -  anything from %g to %g", s->cvar, v, s->flo, s->fhi));
	if (lk_focus == HIT_LSF0 + k) UI_TextField(HIT_LSF0 + k, Rect(x + w - 90, y, 90, 34), &lk_field, NULL, true, false);
	else {
		CEditBox e;
		CEditBox_Init(&e, 40, 12);
		strlcpy(e.text, va("%g", v), sizeof(e.text));
		UI_TextField(HIT_LSF0 + k, Rect(x + w - 90, y, 90, 34), &e, NULL, false, false);
	}
}

// Picker k: its square (h tall) and its hue bar under it; off: dimmed, not
// pressable (what it colours isn't on).
static void L_Picker(int k, float x, float y, float w, float h, qbool on)
{
	qwl_rect_t sq = Rect(x, y, w, h), hue = Rect(x, y + h + 10, w, 12);
	float old = PushAlpha(on ? 1.0f : 0.3f);
	Setup_DrawPicker(sq, hue, lk_pick_hsv[k]);
	PopAlpha(old);
	if (!on) return;
	UI_Region(HIT_LSV0 + k, sq);
	UI_Region(HIT_LHUE0 + k, hue);
	if (UI_Hover() == HIT_LSV0 + k || UI_Hover() == HIT_LHUE0 + k) UI_Tooltip(va("%s \"%s\"", lk_pick_cvar[k], L_Get(lk_pick_cvar[k])));
	lk_sv[k] = sq;
	lk_hue[k] = hue;
}
#define L_PICKER_H(h) ((h) + 10 + 12)   // a picker h tall, its hue bar with it

// The canvas into the 2D coordinates the engine draws in (the crosshair's).
static float L_ScreenX(float x) { return (x + qwl_ui.ox) * qwl_ui.s * qwl_ui.xs; }
static float L_ScreenY(float y) { return (y + qwl_ui.oy) * qwl_ui.s; }

// The preview: the game itself in the frame, the crosshair in the middle.
static void L_Preview(qwl_rect_t r)
{
	if (cls.state != ca_active) {   // no game to show yet: one's asked for (not while a match is on its way)
		qbool busy = Match_QueueState() != Q_IDLE;
		UI_Box(r, COL_ROW);
		if (!busy) QWL_Host_PreviewMap();
		UI_TextBox(r, TLabel(9, COL_FG_DIM), HA_CENTER, VA_MIDDLE,
		           busy ? "THE PREVIEW WAITS FOR YOUR MATCH" : cls.state == ca_disconnected ? "STARTING THE PREVIEW" : "LOADING THE MAP");
		return;
	}
	// the game itself in the frame: the player's own view, every setting as it plays
	// (the preview's own game kept up: asked for as long as it's shown)
	if (Match_QueueState() == Q_IDLE) QWL_Host_PreviewMap();
	QWL_Host_Preview(L_ScreenX(r.x), L_ScreenY(r.y), r.w * qwl_ui.s * qwl_ui.xs, r.h * qwl_ui.s);
	Backdrop_Hole(r);
	// its own game: the frame and WALK AROUND are one control, pressed or
	// pointed at either the same (lit together)
	UI_NineSlice(Rect(r.x - 1, r.y - 1, r.w + 2, r.h + 2), 4,
	             QWL_Host_PreviewWalking() || (QWL_Host_PreviewMapName() && UI_Hover() == HIT_LWALK) ? "rim-accent" : "rim-border", 1.0f);
	if (QWL_Host_PreviewMapName() && !QWL_Host_PreviewWalking()) UI_Region(HIT_LWALK, r);
	QWL_Draw_CrosshairPreview(atoi(L_Get("crosshair")), L_Get("crosshairimage"), L_ScreenX(r.x + r.w / 2), L_ScreenY(r.y + r.h / 2),
	                          0, r.w * qwl_ui.s * qwl_ui.xs, (float)atof(L_Get("crosshairsize")), NULL);
}

// The preview in r, the screen's shape (its field of view as on it), as wide
// as there's room for over its row: walk it, the map it's on.
static void L_PreviewColumn(qwl_rect_t right)
{
	float asp = qwl_ui.cw / qwl_ui.ch, w = min(right.w, (right.h - 52) * asp), ry;
	const char *on = QWL_Host_PreviewMapName();
	int i;
	L_Preview(Rect(right.x, right.y, w, w / asp));
	ry = right.y + w / asp + 14;
	if (!on || cls.state != ca_active) return;   // only its own game is walked, its map picked
	{
		float x = right.x + w;   // the maps on the right, in order, the last at the frame's edge
		for (i = LK_MAPS - 1; i >= 0; i--) {
			qwl_text_t t = TLabel(9, !strcasecmp(on, lk_map[i]) ? COL_WHITE : COL_FG_2);
			qwl_rect_t c;
			float mw;
			t.track = 0.2f;
			mw = UI_TextWidth(t, UI_Upper(lk_map[i])) + 32;
			x -= mw;
			c = Rect(x, ry, mw, 34);
			UI_NineSlice(c, 8, UI_Hover() == HIT_LMAP0 + i ? "rr-surface-3" : "rr-surface", 1.0f);
			if (!strcasecmp(on, lk_map[i])) UI_NineSlice(c, 8, "rim-accent", 1.0f);
			UI_TextBox(c, t, HA_CENTER, VA_MIDDLE, UI_Upper(lk_map[i]));
			UI_Region(HIT_LMAP0 + i, c);
			x -= 6;
		}
	}
	{
		qwl_text_t t = TLabel(9, COL_WHITE);
		qbool walking = QWL_Host_PreviewWalking();
		qwl_rect_t c = Rect(right.x, ry, 200, 34);   // on the left, the maps on the right
		t.track = 0.2f;
		UI_NineSlice(c, 8, walking || UI_Hover() == HIT_LWALK ? "rr-accent" : "rr-surface-3", 1.0f);
		UI_TextBox(c, t, HA_CENTER, VA_MIDDLE, walking ? "ESC: STOP WALKING" : "WALK AROUND");
		if (!walking) UI_Region(HIT_LWALK, c);
	}
}

// A style chip: the crosshair itself in it, in the player's colour. The engine
// draws that past the UI's clip: it's cut to `within` (the row) itself.
static void L_StyleChip(qwl_rect_t c, qwl_rect_t within, int id, int style, const char *image, qbool on)
{
	float clip[4] = { L_ScreenX(within.x), L_ScreenY(within.y), within.w * qwl_ui.s * qwl_ui.xs, within.h * qwl_ui.s };
	// the one in use: an accent rim round it
	UI_NineSlice(c, 8, UI_Hover() == id ? "rr-surface-2" : "rr-surface", 1.0f);
	if (on) UI_NineSlice(c, 8, "rim-accent", 1.0f);
	if (!style && !image) UI_TextBox(c, TLabel(8, COL_FG_DIM), HA_CENTER, VA_MIDDLE, "NONE");
	else QWL_Draw_CrosshairPreview(style, image ? image : "", L_ScreenX(c.x + c.w / 2), L_ScreenY(c.y + c.h / 2), c.h * 0.55f * qwl_ui.s, 0, 0, clip);
	UI_Region(id, c);
}

#define LK_PAD 16   // the room inside a card
#define LK_GAP 16   // ...and between two

// VIEW's column from y (x, w: the column): the weapon, the field of view, the
// crosshair. Where it ends.
static float Col_View(float x, float y, float w, float dt)
{
	const float cw = 36, gap = 4;   // cw: a style chip
	float ix = x + LK_PAD, iw = w - 2 * LK_PAD, y0;
	const char *image = L_Get("crosshairimage");
	int style = atoi(L_Get("crosshair")), pics = max(0, lk_nimages), i, n;

	// the weapon: a switch of its own, as wide as the cards
	L_Switch(Rect(x, y, w, 40), HIT_LGUN, "SHOW YOUR WEAPON", "r_drawviewmodel", atoi(L_Get("r_drawviewmodel")) != 0);
	y += 40 + LK_GAP;

	// THE FIELD OF VIEW
	y0 = y;
	UI_Box(Rect(x, y0, w, LK_PAD + 22 + 34 + 8 + 16 + LK_PAD), COL_ROW);   // under what's in it
	y += LK_PAD;
	L_Label(ix, y, "FIELD OF VIEW");
	y += 22;
	L_SliderRow(ix, y, iw, SL_FOV);
	y += 34 + 8;
	UI_TextFit(ix, y, TBody(11, COL_FG_DIM), iw, "Measured on a 4:3 screen: a wide one shows more at the sides.");
	y += 16 + LK_PAD + LK_GAP;

	// THE CROSSHAIR: its style (none, the built-in ones, the pictures), grid, size, colour
	y0 = y;
	UI_Box(Rect(x, y0, w, LK_PAD + 22 + cw + 18 + 30 + 14 + 22 + 34 + 14 + 20 + L_PICKER_H(72) + LK_PAD), COL_ROW);   // under what's in it
	y += LK_PAD;
	L_Label(ix, y, "CROSSHAIR");
	y += 22;
	{   // one row: none, the built-in looks, then the player's pictures; scrolled sideways
		qbool img_on = image[0] != 0;
		qwl_scroll_t *sc = &lk_img_scroll;
		qwl_rect_t row = Rect(ix, y, iw, cw);
		n = LK_STYLES + pics;
		if (n * (cw + gap) - gap > iw) {   // more than fit: arrows either end, the row between
			UI_ChevronButton(HIT_LPREV, Rect(ix, y, 26, cw), -1);
			UI_ChevronButton(HIT_LNEXT, Rect(ix + iw - 26, y, 26, cw), 1);
			row = Rect(ix + 32, y, iw - 64, cw);
		}
		sc->max = max(0.0f, n * (cw + gap) - gap - row.w);
		sc->to = bound(0, sc->to, sc->max);
		UI_ScrollStep(sc, dt);
		lk_img_rect = row;
		UI_ClipBegin(row);
		UI_HitBounds(row);   // a chip scrolled half out is pressable only where it shows
		for (i = 0; i < n; i++) {
			qwl_rect_t c = Rect(row.x + i * (cw + gap) - sc->pos, y, cw, cw);
			int k = i - LK_STYLES;
			if (c.x + c.w < row.x || c.x > row.x + row.w) continue;
			if (k < 0) {
				L_StyleChip(c, row, HIT_LSTYLE0 + i, lk_style[i], NULL, !img_on && (style == lk_style[i] || (style == 6 && lk_style[i] == 7)));
				L_Tip(HIT_LSTYLE0 + i, lk_style[i] ? va("crosshair %d", lk_style[i]) : "crosshair 0  -  none");
			}
			else {
				L_StyleChip(c, row, HIT_LIMG0 + k, 0, lk_images[k], img_on && !strcasecmp(image, lk_images[k]));
				L_Tip(HIT_LIMG0 + k, va("crosshairimage %s  -  crosshairs/%s", lk_images[k], lk_images[k]));
			}
		}
		UI_HitBoundsEnd();
		UI_ClipEnd();
		if (sc->max > 0) {   // how far along: a thin bar under the row
			float tw = row.w * row.w / (row.w + sc->max), tx = row.x + (row.w - tw) * sc->pos / sc->max;
			UI_NineSlice(Rect(tx, y + cw + 4, tw, 4), 2, "rr-white", 0.18f);
		}
		y += cw + 18;
	}
	{   // the built-in ones' grid (crosshairscale: 8, 16, 32... pixels): bigger and sharper; a picture is its own size, the '+' a letter
		static const char *const name[LK_SCALES] = { "8X8", "16X16", "32X32", "64X64" };
		qbool built_in = !image[0] && style >= 2;
		int now = atoi(L_Get("crosshairscale"));
		float sw = (iw - 110 - (LK_SCALES - 1) * 6) / LK_SCALES;
		qwl_text_t t = TLabel(9, built_in ? COL_FG_2 : COL_FG_DIM);
		t.track = 0.2f;
		UI_TextBox(Rect(ix, y, 110, 30), t, HA_LEFT, VA_MIDDLE, "SCALE");
		for (i = 0; i < LK_SCALES; i++) {
			qwl_rect_t c = Rect(ix + 110 + i * (sw + 6), y, sw, 30);
			qwl_text_t ct = TLabel(9, !built_in ? COL_FG_DIM : now == i ? COL_WHITE : COL_FG_2);
			UI_NineSlice(c, 8, built_in && now == i ? "rr-accent" : built_in && UI_Hover() == HIT_LSCALE0 + i ? "rr-surface-3" : "rr-surface", built_in ? 1.0f : 0.5f);
			UI_TextBox(c, ct, HA_CENTER, VA_MIDDLE, name[i]);
			if (built_in) UI_Region(HIT_LSCALE0 + i, c);
			else if (i == 0) UI_Region(HIT_LSCALE0, Rect(ix + 110, y, iw - 110, 30));   // only to say why it's off
		}
		if (!built_in) L_Tip(HIT_LSCALE0, "crosshairscale: only for the built-in crosshairs (2 and up): a picture is drawn at its own size, the + is a letter. Use SIZE.");
		else for (i = 0; i < LK_SCALES; i++) L_Tip(HIT_LSCALE0 + i, va("crosshairscale %d  -  a %dx%d grid: each step twice as big, and sharper", i, 8 << i, 8 << i));
		y += 30 + 14;
	}
	L_Label(ix, y, "SIZE");
	y += 22;
	L_SliderRow(ix, y, iw, SL_SIZE);
	y += 34 + 14;
	L_Label(ix, y, "COLOUR");
	y += 20;
	L_Picker(PK_CROSS, ix, y, iw, 72, true);
	y += L_PICKER_H(72) + LK_PAD;
	return y;
}

// WORLD's column from y: textures, flat colours, sky and liquids, brightness.
// Where it ends.
static float Col_World(float x, float y, float w)
{
	static const char *const picmip[LK_PICMIPS] = { "SHARP", "1", "2", "3", "4", "5", "BLURRY" };
	static const char *const flat[LK_FLATS] = { "OFF", "WALLS", "FLOORS", "BOTH" };
	static const int flat_value[LK_FLATS] = { 0, 3, 2, 1 };   // r_drawflat: 1 both, 2 floors, 3 walls
	static const char *const fmode[LK_FMODES] = { "SHADED", "TINTED", "BRIGHT" };
	static const char *const fmode_tip[LK_FMODES] = {
		"The colour, lit as the map is.",
		"The textures, tinted with the colour.",
		"The colour at full light: the same everywhere.",
	};
	float ix = x + LK_PAD, iw = w - 2 * LK_PAD, y0;
	int df = atoi(L_Get("r_drawflat")), on = -1, i;
	qbool walls = df == 1 || df == 3, floors = df == 1 || df == 2, sky = atoi(L_Get("r_fastsky")) != 0, turb = atoi(L_Get("r_fastturb")) != 0;

	// TEXTURES: how much detail (gl_picmip: each step half as sharp)
	y0 = y;
	UI_Box(Rect(x, y0, w, LK_PAD + 22 + 32 + 8 + 16 + 14 + 22 + 30 + 14 + 22 + 30 + LK_PAD), COL_ROW);   // under what's in it
	y += LK_PAD;
	L_Label(ix, y, "TEXTURES");
	y += 22;
	L_Chips(ix, y, iw, 32, HIT_LPICMIP0, picmip, LK_PICMIPS, bound(0, atoi(L_Get("gl_picmip")), LK_PICMIPS - 1));
	for (i = 0; i < LK_PICMIPS; i++) L_Tip(HIT_LPICMIP0 + i, i ? va("gl_picmip %d  -  textures at 1/%d of their detail", i, 1 << i) : "gl_picmip 0  -  textures at full detail");
	y += 32 + 8;
	UI_TextFit(ix, y, TBody(11, COL_FG_DIM), iw, "Blurrier walls make the players stand out from them.");
	y += 16 + 14;
	{   // the largest a texture may be
		static const char *const name[LK_MAXSIZES] = { "ANY", "512", "256", "128", "64", "32" };
		int now = atoi(L_Get("gl_max_size")), on_size = -1;
		for (i = 0; i < LK_MAXSIZES; i++) if (now == lk_maxsize[i] || (i == 0 && now > lk_maxsize[1])) on_size = i;
		L_Label(ix, y, "LARGEST TEXTURE");
		y += 22;
		L_Chips(ix, y, iw, 30, HIT_LMAXSZ0, name, LK_MAXSIZES, on_size);
		for (i = 0; i < LK_MAXSIZES; i++)
			L_Tip(HIT_LMAXSZ0 + i, i ? va("gl_max_size %d  -  no texture bigger than %dx%d: smaller, blurrier", lk_maxsize[i], lk_maxsize[i], lk_maxsize[i])
			                         : va("gl_max_size %d  -  textures as big as they come", lk_maxsize[0]));
		y += 30 + 14;
	}
	{   // their filtering
		static const char *const name[LK_TMODES] = { "SMOOTH", "PIXELATED" };
		static const char *const say[LK_TMODES] = { "smooth up close and far off", "every texel a square up close" };
		int on_mode = -1;
		for (i = 0; i < LK_TMODES; i++) if (!strcasecmp(L_Get("gl_texturemode"), lk_tmode[i])) on_mode = i;
		L_Label(ix, y, "FILTERING");
		y += 22;
		L_Chips(ix, y, iw, 30, HIT_LTMODE0, name, LK_TMODES, on_mode);
		for (i = 0; i < LK_TMODES; i++) L_Tip(HIT_LTMODE0 + i, va("gl_texturemode %s  -  %s", lk_tmode[i], say[i]));
		y += 30;
	}
	y += LK_PAD + LK_GAP;

	// FLAT COLOURS: walls, floors or both in a colour of their own
	for (i = 0; i < LK_FLATS; i++) if (df == flat_value[i]) on = i;
	y0 = y;
	UI_Box(Rect(x, y0, w, LK_PAD + 22 + 32 + (df ? 12 + 30 + 14 + 18 + L_PICKER_H(56) : 0) + LK_PAD), COL_ROW);   // under what's in it
	y += LK_PAD;
	L_Label(ix, y, "FLAT COLOURS");
	y += 22;
	L_Chips(ix, y, iw, 32, HIT_LFLAT0, flat, LK_FLATS, on);
	for (i = 0; i < LK_FLATS; i++) L_Tip(HIT_LFLAT0 + i, va("r_drawflat %d  -  %s", flat_value[i], i ? va("%s in a colour", flat[i]) : "off"));
	y += 32;
	if (df) {
		int mode = bound(0, atoi(L_Get("r_drawflat_mode")), LK_FMODES - 1);
		float pw = (iw - 16) / 2;
		y += 12;
		L_Chips(ix, y, iw, 30, HIT_LFMODE0, fmode, LK_FMODES, mode);
		for (i = 0; i < LK_FMODES; i++) L_Tip(HIT_LFMODE0 + i, va("r_drawflat_mode %d  -  %s", i, fmode_tip[i]));
		y += 30 + 14;
		{
			qwl_text_t t = TLabel(9, COL_FG_2);
			t.track = 0.2f;
			UI_TextAt(ix, y, t, "WALLS");
			UI_TextAt(ix + pw + 16, y, t, "FLOORS");
		}
		y += 18;
		L_Picker(PK_WALL, ix, y, pw, 56, walls);
		L_Picker(PK_FLOOR, ix + pw + 16, y, pw, 56, floors);
		y += L_PICKER_H(56);
	}
	y += LK_PAD + LK_GAP;

	// SKY AND LIQUIDS: a plain sky in a colour, water / lava / slime flat
	y0 = y;
	UI_Box(Rect(x, y0, w, LK_PAD + 22 + 36 + (sky ? 12 + L_PICKER_H(48) : 0) + 10 + 36 + (turb ? 14 + 18 + L_PICKER_H(48) : 0) + LK_PAD), COL_ROW);   // under what's in it
	y += LK_PAD;
	L_Label(ix, y, "SKY AND LIQUIDS");
	y += 22;
	L_Switch(Rect(ix, y, iw, 36), HIT_LSKY, "PLAIN SKY", "r_fastsky", sky);
	y += 36;
	if (sky) {
		y += 12;
		L_Picker(PK_SKY, ix, y, iw, 48, true);
		y += L_PICKER_H(48);
	}
	y += 10;
	L_Switch(Rect(ix, y, iw, 36), HIT_LTURB, "FLAT WATER, LAVA AND SLIME", "r_fastturb", turb);
	y += 36;
	if (turb) {   // their colours (flat: one each)
		float pw = (iw - 16) / 2;
		qwl_text_t t = TLabel(9, COL_FG_2);
		t.track = 0.2f;
		y += 14;
		UI_TextAt(ix, y, t, "WATER");
		UI_TextAt(ix + pw + 16, y, t, "LAVA");
		y += 18;
		L_Picker(PK_WATER, ix, y, pw, 48, true);
		L_Picker(PK_LAVA, ix + pw + 16, y, pw, 48, true);
		y += L_PICKER_H(48);
	}
	y += LK_PAD + LK_GAP;

	// BRIGHTNESS: gamma (lower: brighter), contrast
	y0 = y;
	UI_Box(Rect(x, y0, w, LK_PAD + 22 + 34 + 14 + 22 + 34 + LK_PAD), COL_ROW);   // under what's in it
	y += LK_PAD;
	L_Label(ix, y, "GAMMA   (LOWER: BRIGHTER)");
	y += 22;
	L_SliderRow(ix, y, iw, SL_GAMMA);
	y += 34 + 14;
	L_Label(ix, y, "CONTRAST");
	y += 22;
	L_SliderRow(ix, y, iw, SL_CONTRAST);
	y += 34 + LK_PAD;
	return y;
}

// Tab t: its column on the left (scrolled by the wheel when it's taller than
// the room, a thin bar saying where), the preview on the right.
static void Draw_Tab(int t, qwl_rect_t r, float dt)
{
	qwl_rect_t left = RCutLeft(&r, min(420.0f, r.w * 0.38f), 40), right = r, col = Rect(left.x, left.y, left.w + 14, left.h);
	qwl_scroll_t *sc = &lk_col_scroll[t];
	float end;
	sc->max = max(0.0f, lk_col_h[t] - left.h);
	sc->to = bound(0, sc->to, sc->max);
	UI_ScrollStep(sc, dt);
	lk_col_rect = col;
	UI_ClipBegin(col);
	UI_HitBounds(col);   // what's scrolled out isn't pressable
	end = t == LK_VIEW ? Col_View(left.x, left.y - sc->pos, left.w, dt) : Col_World(left.x, left.y - sc->pos, left.w);
	UI_HitBoundsEnd();
	UI_ClipEnd();
	lk_col_h[t] = end + sc->pos - left.y;
	if (sc->max > 0) {
		float th = left.h * left.h / (left.h + sc->max), ty = left.y + (left.h - th) * sc->pos / sc->max;
		UI_NineSlice(Rect(left.x + left.w + 6, ty, 4, th), 2, "rr-white", 0.18f);
	}
	L_PreviewColumn(right);
}

void Looks_Draw(qwl_rect_t r, float dt)
{
	float x = r.x, old = PushAlpha(HeaderIn(3, 0.05f, 0.5f));
	int t;
	memset(lk_track, 0, sizeof(lk_track));
	memset(lk_sv, 0, sizeof(lk_sv));
	memset(lk_hue, 0, sizeof(lk_hue));
	lk_img_rect.w = lk_col_rect.w = 0;
	if (lk_nimages < 0) Looks_Enter();   // after a live reload
	for (t = 0; t < LK_TABS; t++) {   // the step's own tabs
		qwl_text_t lt = TLabel(9, t == lk_tab_now ? COL_ACCENT : COL_FG_2);
		float w;
		lt.track = 0.2f;
		w = UI_TextWidth(lt, lk_tab[t]) + 36;
		UI_NineSlice(Rect(x, r.y, w, 32), 8, t == lk_tab_now ? "rr-surface-3" : UI_Hover() == HIT_LTAB0 + t ? "rr-surface-2" : "rr-surface", 1.0f);
		UI_TextBox(Rect(x, r.y, w, 32), lt, HA_CENTER, VA_MIDDLE, lk_tab[t]);
		UI_Region(HIT_LTAB0 + t, Rect(x, r.y, w, 32));
		x += w + 6;
	}
	r = Rect(r.x, r.y + 52, r.w, r.h - 52);
	if (lk_tab_now == LK_VIEW || lk_tab_now == LK_WORLD) Draw_Tab(lk_tab_now, r, dt);
	else {
		qwl_rect_t box = Rect(r.x, r.y, min(r.w, 640.0f), 100);
		UI_Box(box, COL_ROW);
		UI_TextAt(box.x + 22, box.y + 24, TLabel(10, COL_FG_DIM), "COMING NEXT");
		UI_Paragraph(box.x + 22, box.y + 50, TBody(13, COL_FG_2), box.w - 44, 20, "Explosions, trails, screen flashes and lights.");
	}
	PopAlpha(old);
}

// ---------------------------------------------------------------------------
// input

static qbool L_Over(qwl_rect_t r)
{
	return r.w > 0 && qwl_ui.mx >= r.x && qwl_ui.mx < r.x + r.w && qwl_ui.my >= r.y && qwl_ui.my < r.y + r.h;
}

static void L_DragTo(void)
{
	if (lk_drag >= HIT_LSL0 && lk_drag <= HIT_LSL_LAST) {
		int k = lk_drag - HIT_LSL0;
		const lk_slider_t *s = &lk_slider[k];
		if (lk_track[k].w > 0) L_Set(s->cvar, va(s->fmt, s->lo + (s->hi - s->lo) * Clamp01((qwl_ui.mx - lk_track[k].x) / lk_track[k].w)));
	}
	else if (lk_drag >= HIT_LHUE0 && lk_drag <= HIT_LHUE_LAST) {
		int k = lk_drag - HIT_LHUE0;
		if (lk_hue[k].w > 0) {
			lk_pick_hsv[k][0] = Clamp01((qwl_ui.mx - lk_hue[k].x) / lk_hue[k].w) * 0.999f;
			L_PickApply(k);
		}
	}
	else if (lk_drag >= HIT_LSV0 && lk_drag <= HIT_LSV_LAST) {
		int k = lk_drag - HIT_LSV0;
		if (lk_sv[k].w > 0) {
			lk_pick_hsv[k][1] = Clamp01((qwl_ui.mx - lk_sv[k].x) / lk_sv[k].w);
			lk_pick_hsv[k][2] = 1 - Clamp01((qwl_ui.my - lk_sv[k].y) / lk_sv[k].h);
			L_PickApply(k);
		}
	}
}

qbool Looks_Click(int id)
{
	if (id < QWL_HITS_LOOKS || id > HIT_LLAST) {
		Looks_Blur();
		return false;
	}
	if (id != lk_focus) Looks_Blur();   // another field, or anything else: the one typed in stands
	if (id >= HIT_LTAB0 && id <= HIT_LTAB_LAST) lk_tab_now = id - HIT_LTAB0;
	else if (id >= HIT_LSF0 && id <= HIT_LSF_LAST) {
		if (lk_focus != id) {
			lk_focus = id;
			CEditBox_Init(&lk_field, 40, 12);
			strlcpy(lk_field.text, va("%g", atof(L_Get(lk_slider[id - HIT_LSF0].cvar))), sizeof(lk_field.text));
			lk_field.pos = (unsigned)strlen(lk_field.text);
		}
		return true;
	}
	else if (id == HIT_LGUN) L_Set("r_drawviewmodel", atoi(L_Get("r_drawviewmodel")) ? "0" : "1");
	else if (id >= HIT_LSTYLE0 && id <= HIT_LSTYLE_LAST) {   // a style of its own: no picture over it
		L_Set("crosshairimage", "");
		L_Set("crosshair", va("%d", lk_style[id - HIT_LSTYLE0]));
	}
	else if (id >= HIT_LIMG0 && id <= HIT_LIMG_LAST) {
		if (id - HIT_LIMG0 < lk_nimages) {
			L_Set("crosshairimage", lk_images[id - HIT_LIMG0]);
			if (!atoi(L_Get("crosshair"))) L_Set("crosshair", "2");   // under the picture, so off isn't what's kept if it's taken away
		}
	}
	else if (id >= HIT_LMAP0 && id <= HIT_LMAP_LAST) QWL_Host_PreviewSetMap(lk_map[id - HIT_LMAP0]);
	else if (id == HIT_LWALK) QWL_Host_PreviewWalk();
	else if (id == HIT_LPREV || id == HIT_LNEXT) UI_ScrollBy(&lk_img_scroll, (id == HIT_LPREV ? -3 : 3) * 40.0f);   // three chips (36 and the gap)
	else if (id >= HIT_LSCALE0 && id <= HIT_LSCALE_LAST) {
		if (!L_Get("crosshairimage")[0] && atoi(L_Get("crosshair")) >= 2) L_Set("crosshairscale", va("%d", id - HIT_LSCALE0));
		else return true;   // off: the tooltip says why
	}
	else if (id >= HIT_LPICMIP0 && id <= HIT_LPICMIP_LAST) L_Set("gl_picmip", va("%d", id - HIT_LPICMIP0));
	else if (id >= HIT_LMAXSZ0 && id <= HIT_LMAXSZ_LAST) L_Set("gl_max_size", va("%d", lk_maxsize[id - HIT_LMAXSZ0]));
	else if (id >= HIT_LTMODE0 && id <= HIT_LTMODE_LAST) L_Set("gl_texturemode", lk_tmode[id - HIT_LTMODE0]);
	else if (id >= HIT_LFLAT0 && id <= HIT_LFLAT_LAST) {
		static const int flat_value[LK_FLATS] = { 0, 3, 2, 1 };
		L_Set("r_drawflat", va("%d", flat_value[id - HIT_LFLAT0]));
	}
	else if (id >= HIT_LFMODE0 && id <= HIT_LFMODE_LAST) L_Set("r_drawflat_mode", va("%d", id - HIT_LFMODE0));
	else if (id == HIT_LSKY) L_Set("r_fastsky", atoi(L_Get("r_fastsky")) ? "0" : "1");
	else if (id == HIT_LTURB) L_Set("r_fastturb", atoi(L_Get("r_fastturb")) ? "0" : "1");
	else return true;   // sliders, the pickers: dragged (Looks_Mouse)
	UI_Sound(QWL_SND_TICK);
	return true;
}

qbool Looks_Key(int key, wchar unichar)
{
	if (key == K_MWHEELUP || key == K_MWHEELDOWN) {
		int d = key == K_MWHEELUP ? -1 : 1;
		if (L_Over(lk_img_rect)) {   // over the styles' row: it scrolls sideways
			UI_ScrollBy(&lk_img_scroll, d * 100.0f);
			return true;
		}
		if (L_Over(lk_col_rect) && lk_tab_now < LK_TABS) {   // over the column: it scrolls
			UI_ScrollBy(&lk_col_scroll[lk_tab_now], d * 80.0f);
			return true;
		}
	}
	if (!lk_focus) return false;
	if (key == K_ENTER || key == KP_ENTER) Looks_Blur();
	else if (key == K_ESCAPE) lk_focus = 0;
	else CEditBox_Key(&lk_field, key, unichar);
	return true;
}

qbool Looks_Mouse(const mouse_state_t *ms)
{
	if (ms->button_up == 1 || !ms->buttons[1]) lk_drag = 0;
	if (ms->button_down == 1) {
		int h = UI_Hover();
		if ((h >= HIT_LSL0 && h <= HIT_LSL_LAST) || (h >= HIT_LSV0 && h <= HIT_LHUE_LAST)) lk_drag = h;
	}
	if (!lk_drag) return false;
	L_DragTo();
	return true;
}

void Looks_Persist(qwl_persist_t *p)
{
	PERSIST(p, lk_tab_now);
	PERSIST(p, lk_pick_hsv);
	PERSIST(p, lk_img_scroll);
	PERSIST(p, lk_col_scroll);
}

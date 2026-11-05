/*
QWLeague screen — SET UP MY QUAKE's HOW IT LOOKS step, in tabs:

- VIEW: field of view (a slider, a field), the weapon model shown or not, the
  crosshair (its style: the built-in ones and the pictures in crosshairs/,
  its grid, size and colour), all over a preview:
  the game itself in a frame (the player's own view: their gun, every setting
  as it plays; a private local game started for it when there's no game, on
  dm2, dm3, e1m2 or schloss, walked in its frame if the player wants (ESC
  back), ended with the
  wizard: qwl_host.c), the crosshair in the middle
  (QWL_Draw_CrosshairPreview: the engine draws none over a menu).
- WORLD, EFFECTS: to come.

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

enum { LK_VIEW, LK_WORLD, LK_EFFECTS, LK_TABS };

enum {
	HIT_LTAB0 = QWL_HITS_LOOKS, HIT_LTAB_LAST = HIT_LTAB0 + LK_TABS - 1,
	HIT_LFOV, HIT_LFOVF, HIT_LGUN, HIT_LSIZE, HIT_LSIZEF, HIT_LSV, HIT_LHUE,
	HIT_LSTYLE0, HIT_LSTYLE_LAST = HIT_LSTYLE0 + LK_STYLES - 1,   // a style chip (lk_style)
	HIT_LIMG0, HIT_LIMG_LAST = HIT_LIMG0 + LK_IMAGES - 1,          // a crosshairs/ picture
	HIT_LSCALE0, HIT_LSCALE_LAST = HIT_LSCALE0 + LK_SCALES - 1,    // crosshairscale
	HIT_LPREV, HIT_LNEXT,                                          // the styles' row: back / on (no wheel needed)
	HIT_LMAP0, HIT_LMAP_LAST = HIT_LMAP0 + LK_MAPS - 1,            // the preview's map
	HIT_LWALK                                                      // walk it
};

static int lk_tab_now;
static float lk_hsv[3];                   // the crosshair's colour, as picked
static qwl_scroll_t lk_img_scroll;        // the styles' row, scrolled sideways (the wheel over it)
TRANSIENT static qwl_rect_t lk_img_rect;  // ...where it was drawn
TRANSIENT static char lk_images[LK_IMAGES][QWL_SKIN_NAME];
TRANSIENT static int  lk_nimages = -1;    // -1: not looked for yet
TRANSIENT static int  lk_drag;            // 0 none; the slider being dragged: HIT_LFOV / HIT_LSIZE; the picker: HIT_LSV / HIT_LHUE
TRANSIENT static qwl_rect_t lk_fov_track, lk_size_track, lk_sv, lk_hue;
TRANSIENT static int  lk_focus;           // the field typed into: HIT_LFOVF, HIT_LSIZEF (0 none)
TRANSIENT static CEditBox lk_field;

// The style chips' `crosshair`: none, then each look the engine has (6 is
// drawn as 7, the square: one chip for both).
static const int lk_style[LK_STYLES] = { 0, 1, 2, 3, 4, 5, 7 };

// The maps the preview's own game can be on: the ones everyone knows, in
// different light.
static const char *const lk_map[LK_MAPS] = { "dm2", "dm3", "e1m2", "schloss" };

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

// The crosshair's colour as set ("R G B"), into lk_hsv.
static void L_ColourLoad(void)
{
	int c[3] = { 255, 255, 255 }, k;
	byte rgb[3];
	sscanf(L_Get("crosshaircolor"), "%d %d %d", &c[0], &c[1], &c[2]);
	for (k = 0; k < 3; k++) rgb[k] = (byte)bound(0, c[k], 255);
	Setup_RGBToHSV(rgb, lk_hsv);
}

static void L_ColourApply(void)
{
	byte rgb[3];
	Setup_HSVToRGB(lk_hsv, rgb);
	L_Set("crosshaircolor", va("%d %d %d", rgb[0], rgb[1], rgb[2]));
}

void Looks_Enter(void)
{
	lk_nimages = QWL_Host_Crosshairs(lk_images, LK_IMAGES);
	L_ColourLoad();
	lk_focus = 0;
	lk_drag = 0;
}

// What was typed stands: a number, in the setting's range; else as it was.
void Looks_Blur(void)
{
	float v = (float)atof(lk_field.text);
	if (lk_focus == HIT_LFOVF && v > 0) L_Set("fov", va("%g", bound(10, v, 140)));
	else if (lk_focus == HIT_LSIZEF && v > 0) L_Set("crosshairsize", va("%g", bound(0.05f, v, 20)));
	lk_focus = 0;
	lk_drag = 0;
}

// ---------------------------------------------------------------------------
// drawing

static void L_Label(float x, float y, const char *str)
{
	qwl_text_t t = TLabel(9, COL_FG_2);
	t.track = 0.2f;
	UI_TextAt(x, y, t, str);
}

static void L_Switch(qwl_rect_t r, int id, const char *label, qbool on)
{
	qwl_text_t t = TLabel(9, COL_FG_2);
	t.track = 0.2f;
	UI_NineSlice(r, 8, UI_Hover() == id ? "rr-surface-3" : "rr-surface", 1.0f);
	UI_TextBox(Rect(r.x + 14, r.y, 0, r.h), t, HA_LEFT, VA_MIDDLE, label);
	UI_NineSlice(Rect(r.x + r.w - 60, r.y + (r.h - 20) / 2, 48, 20), 10, on ? "rr-accent" : "rr-button-dark-hot", 1.0f);
	UI_Circle(on ? r.x + r.w - 22 : r.x + r.w - 50, r.y + r.h / 2, 7, COL_WHITE);
	UI_Region(id, r);
}

// A slider's track at r (u: 0-1 along it), pressed and dragged (Looks_Mouse).
static void L_Slider(qwl_rect_t r, int id, float u, qwl_rect_t *track)
{
	qwl_rect_t t = Rect(r.x, r.y + (r.h - 6) / 2, r.w, 6);
	u = Clamp01(u);
	UI_NineSlice(t, 3, "rr-surface-3", 1.0f);
	UI_NineSlice(Rect(t.x, t.y, max(6.0f, t.w * u), t.h), 3, "rr-accent", 1.0f);
	UI_Circle(t.x + t.w * u, t.y + 3, 9, COL_WHITE);
	UI_Region(id, Rect(t.x - 10, r.y, t.w + 20, r.h));
	*track = t;
}

// A setting's row: its slider (u: 0-1 along it) and its field (typed in when
// focused: any value the setting takes), the same for every one.
static void L_SliderField(float x, float y, float w, int slider_id, int field_id, float u, qwl_rect_t *track, const char *shown)
{
	L_Slider(Rect(x, y, w - 110, 34), slider_id, u, track);
	if (lk_focus == field_id) UI_TextField(field_id, Rect(x + w - 90, y, 90, 34), &lk_field, NULL, true, false);
	else {
		CEditBox e;
		CEditBox_Init(&e, 40, 12);
		strlcpy(e.text, shown, sizeof(e.text));
		UI_TextField(field_id, Rect(x + w - 90, y, 90, 34), &e, NULL, false, false);
	}
}

// The canvas into the 2D coordinates the engine draws in (the crosshair's).
static float L_ScreenX(float x) { return (x + qwl_ui.ox) * qwl_ui.s * qwl_ui.xs; }
static float L_ScreenY(float y) { return (y + qwl_ui.oy) * qwl_ui.s; }

// The preview: the FOV-140 shot cropped to the FOV picked (its middle,
// tan(fov/2) / tan(70) of it), the gun over it, the crosshair in the middle.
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

static void Draw_View(qwl_rect_t r, float dt)
{
	qwl_rect_t left = RCutLeft(&r, min(420.0f, r.w * 0.38f), 40), right = r;
	float y = left.y, fov = (float)atof(L_Get("fov")), size = (float)atof(L_Get("crosshairsize"));
	const char *image = L_Get("crosshairimage");
	int style = atoi(L_Get("crosshair")), i, n;

	// the weapon's switch on top, then two cards: the field of view and the
	// crosshair (style, scale, size, colour); inside each, the same 16 of room
	const float pad = 16, cw = 36, gap = 4;   // cw: a style chip
	float ix = left.x + pad, iw = left.w - 2 * pad, card_h;
	int pics = max(0, lk_nimages);

	// the weapon: a switch of its own, as wide as the cards
	L_Switch(Rect(left.x, y, left.w, 40), HIT_LGUN, "SHOW YOUR WEAPON", atoi(L_Get("r_drawviewmodel")) != 0);
	y += 40 + 16;

	// THE FIELD OF VIEW: a slider (70-140, where people play), the field for any (10-140)
	card_h = pad + 22 + 34 + 8 + 16 + pad;
	UI_Box(Rect(left.x, y, left.w, card_h), COL_ROW);
	y += pad;
	L_Label(ix, y, "FIELD OF VIEW");
	y += 22;
	L_SliderField(ix, y, iw, HIT_LFOV, HIT_LFOVF, (fov - 70) / 70, &lk_fov_track, L_Get("fov"));
	y += 34 + 8;
	UI_TextFit(ix, y, TBody(11, COL_FG_DIM), iw, "Measured on a 4:3 screen: a wide one shows more at the sides.");
	y += 16 + pad + 16;

	// THE CROSSHAIR: its style (none, the built-in ones, the pictures), scale, size, colour
	card_h = pad + 22 + cw + 10 + 8 + 30 + 14 + 22 + 34 + 14 + 20 + 72 + 10 + 12 + pad;
	UI_Box(Rect(left.x, y, left.w, card_h), COL_ROW);
	y += pad;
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
			}
			else {
				L_StyleChip(c, row, HIT_LIMG0 + k, 0, lk_images[k], img_on && !strcasecmp(image, lk_images[k]));
				if (UI_Hover() == HIT_LIMG0 + k) UI_Tooltip(va("crosshairs/%s", lk_images[k]));
			}
		}
		UI_HitBoundsEnd();
		UI_ClipEnd();
		if (sc->max > 0) {   // how far along: a thin bar under the row
			float tw = row.w * row.w / (row.w + sc->max), tx = row.x + (row.w - tw) * sc->pos / sc->max;
			UI_NineSlice(Rect(tx, y + cw + 4, tw, 4), 2, "rr-white", 0.18f);
		}
		y += cw + 10 + 8;
	}
	{   // the built-in ones' grid (crosshairscale: 8, 16, 32... pixels): bigger and sharper; a picture is its own size, the '+' a letter
		static const char *const name[LK_SCALES] = { "8X8", "16X16", "32X32", "64X64" };
		qbool built_in = !image[0] && style >= 2;
		int now = atoi(L_Get("crosshairscale"));
		float w = (iw - 110 - (LK_SCALES - 1) * 6) / LK_SCALES;
		qwl_text_t t = TLabel(9, built_in ? COL_FG_2 : COL_FG_DIM);
		t.track = 0.2f;
		UI_TextBox(Rect(ix, y, 110, 30), t, HA_LEFT, VA_MIDDLE, "SCALE");
		for (i = 0; i < LK_SCALES; i++) {
			qwl_rect_t c = Rect(ix + 110 + i * (w + 6), y, w, 30);
			qwl_text_t ct = TLabel(9, !built_in ? COL_FG_DIM : now == i ? COL_WHITE : COL_FG_2);
			UI_NineSlice(c, 8, built_in && now == i ? "rr-accent" : built_in && UI_Hover() == HIT_LSCALE0 + i ? "rr-surface-3" : "rr-surface", built_in ? 1.0f : 0.5f);
			UI_TextBox(c, ct, HA_CENTER, VA_MIDDLE, name[i]);
			if (built_in) UI_Region(HIT_LSCALE0 + i, c);
			else if (i == 0) UI_Region(HIT_LSCALE0, Rect(ix + 110, y, iw - 110, 30));   // only to say why it's off
		}
		if (UI_Hover() == HIT_LSCALE0)
			UI_Tooltip(built_in ? "The grid a built-in crosshair is drawn on, in pixels: each step twice as big, and sharper."
			                    : "Only for the built-in crosshairs (2 and up): a picture is drawn at its own size, the + is a letter. Use SIZE.");
		y += 30 + 14;
	}
	L_Label(ix, y, "SIZE");
	y += 22;
	L_SliderField(ix, y, iw, HIT_LSIZE, HIT_LSIZEF, (size - 0.05f) / 2.95f, &lk_size_track, va("%g", size));
	y += 34 + 14;
	L_Label(ix, y, "COLOUR");
	y += 20;
	lk_sv = Rect(ix, y, iw, 72);
	lk_hue = Rect(ix, y + 72 + 10, iw, 12);
	Setup_DrawPicker(lk_sv, lk_hue, lk_hsv);
	UI_Region(HIT_LSV, lk_sv);
	UI_Region(HIT_LHUE, lk_hue);

	// the preview, the screen's shape (its field of view as on it), as wide as
	// there's room for over its row: the map it's on, a way to walk it
	{
		float asp = qwl_ui.cw / qwl_ui.ch, w = min(right.w, (right.h - 52) * asp), ry;
		const char *on = QWL_Host_PreviewMapName();
		L_Preview(Rect(right.x, right.y, w, w / asp));
		ry = right.y + w / asp + 14;
		if (on && cls.state == ca_active) {   // its own game: the map, walking it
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
			{
				qwl_text_t t = TLabel(9, COL_WHITE);
				qwl_rect_t c;
				qbool walking = QWL_Host_PreviewWalking();
				t.track = 0.2f;
				c = Rect(right.x, ry, 200, 34);   // on the left, the maps on the right
				UI_NineSlice(c, 8, walking || UI_Hover() == HIT_LWALK ? "rr-accent" : "rr-surface-3", 1.0f);
				UI_TextBox(c, t, HA_CENTER, VA_MIDDLE, walking ? "ESC: STOP WALKING" : "WALK AROUND");
				if (!walking) UI_Region(HIT_LWALK, c);
			}
		}
	}
}

void Looks_Draw(qwl_rect_t r, float dt)
{
	float x = r.x, old = PushAlpha(HeaderIn(3, 0.05f, 0.5f));
	int t;
	lk_fov_track.w = lk_size_track.w = lk_sv.w = lk_hue.w = 0;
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
	if (lk_tab_now == LK_VIEW) Draw_View(r, dt);
	else {
		qwl_rect_t box = Rect(r.x, r.y, min(r.w, 640.0f), 100);
		UI_Box(box, COL_ROW);
		UI_TextAt(box.x + 22, box.y + 24, TLabel(10, COL_FG_DIM), "COMING NEXT");
		UI_Paragraph(box.x + 22, box.y + 50, TBody(13, COL_FG_2), box.w - 44, 20,
		             lk_tab_now == LK_WORLD ? "Textures, flat walls, the sky and brightness." : "Explosions, trails, screen flashes and lights.");
	}
	PopAlpha(old);
}

// ---------------------------------------------------------------------------
// input

static void L_DragTo(void)
{
	if (lk_drag == HIT_LFOV && lk_fov_track.w > 0) L_Set("fov", va("%d", (int)(70 + 70 * Clamp01((qwl_ui.mx - lk_fov_track.x) / lk_fov_track.w) + 0.5f)));
	else if (lk_drag == HIT_LSIZE && lk_size_track.w > 0) L_Set("crosshairsize", va("%.2f", 0.05f + 2.95f * Clamp01((qwl_ui.mx - lk_size_track.x) / lk_size_track.w)));
	else if (lk_drag == HIT_LHUE && lk_hue.w > 0) {
		lk_hsv[0] = Clamp01((qwl_ui.mx - lk_hue.x) / lk_hue.w) * 0.999f;
		L_ColourApply();
	}
	else if (lk_drag == HIT_LSV && lk_sv.w > 0) {
		lk_hsv[1] = Clamp01((qwl_ui.mx - lk_sv.x) / lk_sv.w);
		lk_hsv[2] = 1 - Clamp01((qwl_ui.my - lk_sv.y) / lk_sv.h);
		L_ColourApply();
	}
}

qbool Looks_Click(int id)
{
	if (id < QWL_HITS_LOOKS || id > HIT_LWALK) {
		Looks_Blur();
		return false;
	}
	if (id != lk_focus) Looks_Blur();   // another field, or anything else: the one typed in stands
	if (id >= HIT_LTAB0 && id <= HIT_LTAB_LAST) lk_tab_now = id - HIT_LTAB0;
	else if (id == HIT_LFOVF || id == HIT_LSIZEF) {
		if (lk_focus != id) {
			lk_focus = id;
			CEditBox_Init(&lk_field, 40, 12);
			strlcpy(lk_field.text, id == HIT_LFOVF ? L_Get("fov") : va("%g", atof(L_Get("crosshairsize"))), sizeof(lk_field.text));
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
	else return true;   // sliders, the picker: dragged (Looks_Mouse)
	UI_Sound(QWL_SND_TICK);
	return true;
}

qbool Looks_Key(int key, wchar unichar)
{
	if ((key == K_MWHEELUP || key == K_MWHEELDOWN) && lk_img_rect.w > 0 && qwl_ui.mx >= lk_img_rect.x && qwl_ui.mx < lk_img_rect.x + lk_img_rect.w
	    && qwl_ui.my >= lk_img_rect.y && qwl_ui.my < lk_img_rect.y + lk_img_rect.h) {   // over the pictures: they scroll
		UI_ScrollBy(&lk_img_scroll, key == K_MWHEELUP ? -100 : 100);
		return true;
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
		if (h == HIT_LFOV || h == HIT_LSIZE || h == HIT_LSV || h == HIT_LHUE) lk_drag = h;
	}
	if (!lk_drag) return false;
	L_DragTo();
	return true;
}

void Looks_Persist(qwl_persist_t *p)
{
	PERSIST(p, lk_tab_now);
	PERSIST(p, lk_hsv);
	PERSIST(p, lk_img_scroll);
}

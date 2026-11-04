/*
QWLeague screen — SET UP MY QUAKE's HOW IT LOOKS step, in tabs:

- VIEW: field of view (a slider, a field), the weapon model shown or not, the
  crosshair (its style: the built-in ones and the pictures in crosshairs/,
  its size, its colour), all over a preview: a screenshot of dm2 taken at FOV
  140, cropped to the FOV picked (exact: a lower FOV is the middle of a wider
  one), with the gun the same spot's shot taken with it (the gun's in the
  world: it crops the same), the real crosshair in the middle
  (QWL_Draw_CrosshairPreview).
- WORLD, EFFECTS: to come.

Every change is the setting itself, then and there; the wizard puts them back
when it's left without saving (its wiz_cvars). The page and the rest:
qwl_page_setup.c, qwl_page_setup.h.
*/

#include "qwl_page_setup.h"
#include "qwl_host.h"
#include "Ctrl_EditBox.h"

#define LK_SHOT_FOV  140.0f   // the preview's screenshots: taken at this FOV...
#define LK_SHOT_ASP  (2560.0f / 1369.0f)   // ...this shape (the frame takes it)
#define LK_IMAGES    24       // crosshair pictures shown at most
#define LK_SCALES    4        // crosshairscale 0-3 offered (4, 5: bigger than anyone plays; under 0 the engine has none)
#define LK_STYLES    7        // the chips: none, then the built-in looks (lk_style)

enum { LK_VIEW, LK_WORLD, LK_EFFECTS, LK_TABS };

enum {
	HIT_LTAB0 = QWL_HITS_LOOKS, HIT_LTAB_LAST = HIT_LTAB0 + LK_TABS - 1,
	HIT_LFOV, HIT_LFOVF, HIT_LGUN, HIT_LSIZE, HIT_LSV, HIT_LHUE,
	HIT_LSTYLE0, HIT_LSTYLE_LAST = HIT_LSTYLE0 + LK_STYLES - 1,   // a style chip (lk_style)
	HIT_LIMG0, HIT_LIMG_LAST = HIT_LIMG0 + LK_IMAGES - 1,          // a crosshairs/ picture
	HIT_LSCALE0, HIT_LSCALE_LAST = HIT_LSCALE0 + LK_SCALES - 1     // crosshairscale
};

static int lk_tab_now;
static float lk_hsv[3];                   // the crosshair's colour, as picked
TRANSIENT static char lk_images[LK_IMAGES][QWL_SKIN_NAME];
TRANSIENT static int  lk_nimages = -1;    // -1: not looked for yet
TRANSIENT static int  lk_drag;            // 0 none; the slider being dragged: HIT_LFOV / HIT_LSIZE; the picker: HIT_LSV / HIT_LHUE
TRANSIENT static qwl_rect_t lk_fov_track, lk_size_track, lk_sv, lk_hue;
TRANSIENT static qbool lk_focus;          // the FOV field typed into
TRANSIENT static CEditBox lk_field;

// The style chips' `crosshair`: none, then each look the engine has (6 is
// drawn as 7, the square: one chip for both).
static const int lk_style[LK_STYLES] = { 0, 1, 2, 3, 4, 5, 7 };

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
	lk_focus = false;
	lk_drag = 0;
}

void Looks_Blur(void)
{
	if (lk_focus) {
		float v = (float)atof(lk_field.text);
		if (v > 0) L_Set("fov", va("%g", bound(10, v, 140)));
	}
	lk_focus = false;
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

// The canvas into the 2D coordinates the engine draws in (the crosshair's).
static float L_ScreenX(float x) { return (x + qwl_ui.ox) * qwl_ui.s * qwl_ui.xs; }
static float L_ScreenY(float y) { return (y + qwl_ui.oy) * qwl_ui.s; }

// The preview: the FOV-140 shot cropped to the FOV picked (its middle,
// tan(fov/2) / tan(70) of it), the gun over it, the crosshair in the middle.
static void L_Preview(qwl_rect_t r)
{
	float fov = bound(10, (float)atof(L_Get("fov")), 140);
	float k = (float)(tan(fov * M_PI / 360) / tan(LK_SHOT_FOV * M_PI / 360));   // how much of the shot shows
	qwl_rect_t art = Rect(r.x + r.w / 2 - r.w / k / 2, r.y + r.h / 2 - r.h / k / 2, r.w / k, r.h / k);
	UI_Fill(r, COL_ROW);
	UI_PicRoundedAt(r, art, atoi(L_Get("r_drawviewmodel")) ? "preview/view-gun" : "preview/view", 10, 1);
	QWL_Draw_CrosshairPreview(atoi(L_Get("crosshair")), L_Get("crosshairimage"), L_ScreenX(r.x + r.w / 2), L_ScreenY(r.y + r.h / 2),
	                          0, r.w * qwl_ui.s * qwl_ui.xs, (float)atof(L_Get("crosshairsize")));
}

// A style chip: the crosshair itself in it, in the player's colour.
static void L_StyleChip(qwl_rect_t c, int id, int style, const char *image, qbool on)
{
	// the one in use: an accent rim round it
	UI_NineSlice(c, 8, UI_Hover() == id ? "rr-surface-2" : "rr-surface", 1.0f);
	if (on) UI_NineSlice(c, 8, "rim-accent", 1.0f);
	if (!style && !image) UI_TextBox(c, TLabel(8, COL_FG_DIM), HA_CENTER, VA_MIDDLE, "NONE");
	else QWL_Draw_CrosshairPreview(style, image ? image : "", L_ScreenX(c.x + c.w / 2), L_ScreenY(c.y + c.h / 2), c.h * 0.55f * qwl_ui.s, 0, 0);
	UI_Region(id, c);
}

static void Draw_View(qwl_rect_t r)
{
	qwl_rect_t left = RCutLeft(&r, min(420.0f, r.w * 0.38f), 40), right = r;
	float y = left.y, fov = (float)atof(L_Get("fov")), size = (float)atof(L_Get("crosshairsize"));
	const char *image = L_Get("crosshairimage");
	int style = atoi(L_Get("crosshair")), i, n;

	// field of view: a slider (70-140, where people play), the field for any (10-140)
	L_Label(left.x, y, "FIELD OF VIEW");
	y += 22;
	L_Slider(Rect(left.x, y, left.w - 110, 34), HIT_LFOV, (fov - 70) / 70, &lk_fov_track);
	if (lk_focus) UI_TextField(HIT_LFOVF, Rect(left.x + left.w - 90, y, 90, 34), &lk_field, NULL, true, false);
	else {
		CEditBox e;
		CEditBox_Init(&e, 40, 12);
		strlcpy(e.text, L_Get("fov"), sizeof(e.text));
		UI_TextField(HIT_LFOVF, Rect(left.x + left.w - 90, y, 90, 34), &e, NULL, false, false);
	}
	y += 40;
	UI_Paragraph(left.x, y, TBody(11, COL_FG_DIM), left.w, 16, "Measured on a 4:3 screen: a wide one shows more at the sides.");
	y += 40;

	L_Switch(Rect(left.x, y, left.w, 36), HIT_LGUN, "SHOW YOUR WEAPON", atoi(L_Get("r_drawviewmodel")) != 0);
	y += 58;

	// the crosshair: its style (none, the built-in ones, the pictures), size, colour
	L_Label(left.x, y, "CROSSHAIR");
	y += 20;
	{
		const float cw = 44, gap = 6;
		int per = max(1, (int)((left.w + gap) / (cw + gap))), at = 0;
		qbool img_on = image[0] != 0;
		for (i = 0; i < LK_STYLES; i++, at++) {
			L_StyleChip(Rect(left.x + (at % per) * (cw + gap), y + (at / per) * (cw + gap), cw, cw), HIT_LSTYLE0 + i, lk_style[i], NULL,
			            !img_on && (style == lk_style[i] || (style == 6 && lk_style[i] == 7)));
		}
		n = max(0, lk_nimages);
		for (i = 0; i < n; i++, at++) {
			L_StyleChip(Rect(left.x + (at % per) * (cw + gap), y + (at / per) * (cw + gap), cw, cw), HIT_LIMG0 + i, 0, lk_images[i],
			            img_on && !strcasecmp(image, lk_images[i]));
			if (UI_Hover() == HIT_LIMG0 + i) UI_Tooltip(va("crosshairs/%s", lk_images[i]));
		}
		y += ((at + per - 1) / per) * (cw + gap) + 10;
	}
	{   // the built-in ones' grid (crosshairscale: 8, 16, 32... pixels): bigger and sharper; a picture is its own size, the '+' a letter
		static const char *const name[LK_SCALES] = { "1X", "2X", "4X", "8X" };
		qbool built_in = !image[0] && style >= 2;
		int now = atoi(L_Get("crosshairscale"));
		float w = (left.w - 110 - (LK_SCALES - 1) * 6) / LK_SCALES;
		qwl_text_t t = TLabel(9, built_in ? COL_FG_2 : COL_FG_DIM);
		t.track = 0.2f;
		UI_TextBox(Rect(left.x, y, 110, 30), t, HA_LEFT, VA_MIDDLE, "SCALE");
		for (i = 0; i < LK_SCALES; i++) {
			qwl_rect_t c = Rect(left.x + 110 + i * (w + 6), y, w, 30);
			qwl_text_t ct = TLabel(9, !built_in ? COL_FG_DIM : now == i ? COL_WHITE : COL_FG_2);
			UI_NineSlice(c, 8, built_in && now == i ? "rr-accent" : built_in && UI_Hover() == HIT_LSCALE0 + i ? "rr-surface-3" : "rr-surface", built_in ? 1.0f : 0.5f);
			UI_TextBox(c, ct, HA_CENTER, VA_MIDDLE, name[i]);
			if (built_in) UI_Region(HIT_LSCALE0 + i, c);
			else if (i == 0) UI_Region(HIT_LSCALE0, Rect(left.x + 110, y, left.w - 110, 30));   // only to say why it's off
		}
		if (UI_Hover() == HIT_LSCALE0)
			UI_Tooltip(built_in ? "The grid a built-in crosshair is drawn on: each step twice as big, and sharper."
			                    : "Only for the built-in crosshairs (2 and up): a picture is drawn at its own size, the + is a letter. Use SIZE.");
		y += 42;
	}
	L_Label(left.x, y, va("SIZE   %.2g", size));
	y += 16;
	L_Slider(Rect(left.x, y, left.w, 30), HIT_LSIZE, (size - 0.25f) / 2.75f, &lk_size_track);
	y += 40;
	L_Label(left.x, y, "COLOUR");
	y += 18;
	lk_sv = Rect(left.x, y, left.w, 90);
	lk_hue = Rect(left.x, y + 100, left.w, 12);
	Setup_DrawPicker(lk_sv, lk_hue, lk_hsv);
	UI_Region(HIT_LSV, lk_sv);
	UI_Region(HIT_LHUE, lk_hue);

	// the preview, the shots' shape, as wide as there's room for
	{
		float w = min(right.w, right.h * LK_SHOT_ASP);
		L_Preview(Rect(right.x, right.y, w, w / LK_SHOT_ASP));
	}
}

void Looks_Draw(qwl_rect_t r, float dt)
{
	float x = r.x, old = PushAlpha(HeaderIn(3, 0.05f, 0.5f));
	int t;
	(void)dt;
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
	if (lk_tab_now == LK_VIEW) Draw_View(r);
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
	else if (lk_drag == HIT_LSIZE && lk_size_track.w > 0) L_Set("crosshairsize", va("%.2f", 0.25f + 2.75f * Clamp01((qwl_ui.mx - lk_size_track.x) / lk_size_track.w)));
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
	if (id < QWL_HITS_LOOKS || id > HIT_LSCALE_LAST) {
		Looks_Blur();
		return false;
	}
	if (id != HIT_LFOVF) Looks_Blur();
	if (id >= HIT_LTAB0 && id <= HIT_LTAB_LAST) lk_tab_now = id - HIT_LTAB0;
	else if (id == HIT_LFOVF) {
		if (!lk_focus) {
			lk_focus = true;
			CEditBox_Init(&lk_field, 40, 12);
			strlcpy(lk_field.text, L_Get("fov"), sizeof(lk_field.text));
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
	if (!lk_focus) return false;
	if (key == K_ENTER || key == KP_ENTER) Looks_Blur();
	else if (key == K_ESCAPE) lk_focus = false;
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
}

/*
QWLeague start screen.

Drawn on a virtual canvas 720 units tall (width follows the aspect ratio) and
scaled to the menu projection, so the layout is identical at every resolution.
Colours, type and layout mirror the web app (frontend/src/app.css, the left
nav's PLAY entry and the /play page): a top bar with PLAY as its centrepiece,
mode art cards, the party line-up and the find-match button.

Rendering primitives are what the engine's 2D API offers: textured quads,
fills, circles. Rounded corners, gradients and glows are baked into the PNGs
under gfx/qwl by tools/qwl_assets.py; the two UI fonts are baked charsets from
tools/qwl_charset.py (body = IBM Plex Sans in charset slot 0 via
gl_consolefont, display = Saira Condensed in slot QWL_DISPLAY_CHARSET).

MOCK: player, ladder, friends, shop and queue outcomes are static tables and
timers in this file. The brain hookup replaces the qwl_mock_* tables, nothing
else.
*/

#include "quakedef.h"
#include "menu.h"
#include "menu_qwleague.h"
#include "qsound.h"
#include "r_texture.h"
#include "menu_qwleague_font.h"

extern int menuwidth, menuheight;

// ---------------------------------------------------------------------------
// cvars

cvar_t qwl_startui = { "qwl_startui", "1" };
// Charset image (textures/charsets/<name>.png) switched to the first time the
// screen opens. It replaces the console font too, by design.
static cvar_t qwl_font = { "qwl_font", "qwleague" };
// Dev: walk every screen, write a screenshot of each, quit. Frame-driven so it
// runs inside the render loop regardless of how the config buffer is flushed.
static cvar_t qwl_autoshot = { "qwl_autoshot", "0" };
static int autoshot_frame = 0;

// ---------------------------------------------------------------------------
// palette — frontend/src/app.css

#define C(hex, a) RGBA_TO_COLOR(((hex) >> 16) & 0xff, ((hex) >> 8) & 0xff, (hex) & 0xff, (a))

#define COL_BG            C(0x08080a, 255)
#define COL_SURFACE       C(0x14141a, 255)
#define COL_SURFACE_HI    C(0x1b1b22, 255)
#define COL_BORDER        C(0x2a2a33, 255)
#define COL_BORDER_STRONG C(0x3a3a45, 255)
#define COL_FG            C(0xededee, 255)
#define COL_FG_DIM        C(0x858590, 255)
#define COL_FG_FAINT      C(0x5a5a66, 255)
#define COL_ACCENT        C(0xff3b1f, 255)
#define COL_ACCENT_HOT    C(0xff5a3c, 255)
#define COL_ACCENT_DEEP   C(0xc92a14, 255)
#define COL_WIN           C(0x34d977, 255)
#define COL_LOSS          C(0xff3050, 255)
#define COL_GOLD          C(0xf5b400, 255)
#define COL_WHITE         C(0xffffff, 255)

#define COL_TIER_SILVER   C(0xc8cbd0, 255)
#define COL_TIER_PLAT     C(0x58e5d4, 255)
#define COL_TIER_DIAMOND  C(0x5c8cff, 255)
#define COL_TIER_MASTER   C(0xa855f7, 255)

// ---------------------------------------------------------------------------
// mock data

// Mirrors GAME_MODES in frontend/src/lib/tokens/modes.ts
typedef struct {
	const char *id, *label, *desc, *art;
	int team_size;
	qbool arranged;
	int pts, rank, queued;
} qwl_mode_t;
static const qwl_mode_t qwl_mock_modes[] = {
	{ "1on1",   "1on1",      "The classic duel",   "mode-1on1",   1, false, 1834, 12,  9 },
	{ "2on2",   "2on2 Solo", "Auto-filled duos",   "mode-2on2",   2, false, 1710, 40,  4 },
	{ "4on4",   "4on4 Solo", "Auto-filled teams",  "mode-4on4",   4, false, 1655, 77, 12 },
	{ "2on2at", "2on2 Team", "Arranged team duos", "mode-2on2at", 2, true,  1690, 31,  2 },
	{ "4on4at", "4on4 Team", "Arranged warfare",   "mode-4on4at", 4, true,  1702, 18,  6 },
};
#define QWL_MODES 5

typedef struct { int rank; const char *name; int pts; int delta; } qwl_ladder_t;
static const qwl_ladder_t qwl_mock_ladder[] = {
	{  1, "vortex",   2104, +12 }, {  2, "raket",    2071,  -4 }, {  3, "nyx",      2038,  +8 },
	{  4, "zeal",     1990,   0 }, {  5, "tempest",  1962, +15 }, {  6, "bogo",     1941,  -9 },
	{  7, "milton",   1917,  +3 }, {  8, "grim",     1902,  -6 }, {  9, "sassa",    1880, +11 },
	{ 10, "dev",      1871,  +2 }, { 11, "kaos",     1851,  -1 }, { 12, "niQQe",    1834, +17 },
	{ 13, "pyre",     1829,  -3 }, { 14, "lurker",   1811,  +6 }, { 15, "hazard",   1798,  -8 },
	{ 16, "gizmo",    1790,  +4 }, { 17, "quark",    1777,   0 }, { 18, "slide",    1765,  +9 },
	{ 19, "ember",    1750,  -2 }, { 20, "rook",     1742,  +1 }, { 21, "wisp",     1730,  -5 },
	{ 22, "tango",    1721,  +7 }, { 23, "orbit",    1708,  -3 }, { 24, "flux",     1699,  +2 },
	{ 25, "tarn",     1688,  -6 },
};
#define QWL_LADDER 25
#define QWL_ME_RANK 12

typedef struct { const char *name; const char *kind; int rarity; int price; qbool owned; } qwl_shop_t;
static const qwl_shop_t qwl_mock_shop[] = {
	{ "Ember",     "frame",          3, 14250, false },
	{ "Gilt",      "frame",          4, 35000, true  },
	{ "Thunder",   "entrance sound", 2,  6000, false },
	{ "Chthon",    "smackdown sound",3, 14250, false },
	{ "Low grav",  "warmup",         1,  2500, true  },
	{ "Instagib",  "warmup",         1,  2500, false },
	{ "Nebula",    "cover",          3, 14250, false },
	{ "Void",      "frame",          4, 35000, false },
};
#define QWL_SHOP 8
static const char *qwl_rarity_name[] = { "common", "rare", "epic", "legendary", "mythic" };

typedef struct { const char *name; const char *desc; int rarity; } qwl_ach_t;
static const qwl_ach_t qwl_mock_ach[] = {
	{ "Sharpshooter",  "40% rocket direct hits in a map",      2 },
	{ "Flawless",      "won a duel map without dying",        3 },
	{ "Called shot",   "10 smackdowns",                       1 },
	{ "Quad runner",   "held quad for a full map",            2 },
	{ "Iron streak",   "8 wins in a row",                     3 },
	{ "Axe murderer",  "3 axe kills in a ranked map",         4 },
};
#define QWL_ACH 6

// ---------------------------------------------------------------------------
// state

typedef enum { TAB_PLAY, TAB_LADDER, TAB_SHOP, TAB_PROFILE, TAB_COUNT } qwl_tab_t;
static const char *qwl_tab_name[TAB_COUNT] = { "PLAY", "LADDER", "SHOP", "PROFILE" };

typedef enum { Q_IDLE, Q_SEARCHING, Q_FOUND, Q_READY, Q_CONNECTING } qwl_qstate_t;

static qwl_tab_t    tab = TAB_PLAY;
static int          mode_sel = 0;
static float        mode_anim[QWL_MODES];   // 0..1, eased selection weight per card
static float        hover_anim[QWL_MODES];  // 0..1, eased hover weight per card
static qwl_qstate_t qstate = Q_IDLE;
static double       qstamp = 0;             // when the current queue state began
static double       last_frame = 0;
static qbool        font_tried = false;

// Mock queue pacing (seconds)
#define MOCK_SEARCH_SECS   8.0
#define MOCK_READY_SECS   30.0
#define MOCK_OPP_WAIT      2.5
#define MOCK_CONNECT_SECS  3.0

// ---------------------------------------------------------------------------
// canvas helpers — all coordinates below are in canvas units (720 tall)

static float S = 1;      // canvas unit -> menu projection unit
static float CW = 1280;  // canvas width for the current aspect

typedef enum {
	HIT_NONE = 0,
	HIT_TAB0, HIT_TAB1, HIT_TAB2, HIT_TAB3,
	HIT_MODE0, HIT_MODE1, HIT_MODE2, HIT_MODE3, HIT_MODE4,
	HIT_PRIMARY,       // find match / cancel / ready
	HIT_SHOP0,         // + 8
	HIT_MAX = HIT_SHOP0 + QWL_SHOP
} qwl_hit_t;

typedef struct { int id; float x, y, w, h; } qwl_region_t;
static qwl_region_t regions[32];
static int          region_count = 0;
static int          hover = HIT_NONE;
static float        mouse_cx = -1, mouse_cy = -1;

static void Region(int id, float x, float y, float w, float h)
{
	if (region_count < (int)(sizeof(regions) / sizeof(regions[0]))) {
		regions[region_count].id = id;
		regions[region_count].x = x;
		regions[region_count].y = y;
		regions[region_count].w = w;
		regions[region_count].h = h;
		region_count++;
	}
}

static int RegionAt(float cx, float cy)
{
	int i;
	for (i = 0; i < region_count; i++) {
		const qwl_region_t *r = &regions[i];
		if (cx >= r->x && cy >= r->y && cx <= r->x + r->w && cy <= r->y + r->h) {
			return r->id;
		}
	}
	return HIT_NONE;
}

static float Ease(float cur, float target, float dt, float speed)
{
	float t = 1.0f - (float)exp(-speed * dt);
	return cur + (target - cur) * t;
}

static void Fill(float x, float y, float w, float h, color_t c)
{
	Draw_AlphaFillRGB(x * S, y * S, w * S, h * S, c);
}

// hairline rule — the web app's substitute for boxes
static void HLine(float x, float y, float w, color_t c)
{
	Draw_AlphaFillRGB(x * S, y * S, w * S, max(1.0f, S), c);
}

static void CircleFill(float x, float y, float r, color_t c)
{
	Draw_AlphaCircleFillRGB(x * S, y * S, r * S, c);
}

static void CircleLine(float x, float y, float r, float thick, color_t c)
{
	Draw_AlphaCircleOutlineRGB(x * S, y * S, r * S, max(1.0f, thick * S), c);
}

// --- pictures (gfx/qwl/*.png, baked by tools/qwl_assets.py) ---

typedef struct { const char *name; mpic_t *pic; } qwl_pic_t;
static qwl_pic_t pics[24];

static mpic_t *Pic(const char *name)
{
	int i;
	for (i = 0; i < (int)(sizeof(pics) / sizeof(pics[0])); i++) {
		if (pics[i].name && !strcmp(pics[i].name, name)) {
			return pics[i].pic;
		}
		if (!pics[i].name) {
			pics[i].name = name;
			pics[i].pic = Draw_CachePicSafe(va("gfx/qwl/%s", name), false, true);
			return pics[i].pic;
		}
	}
	return NULL;
}

// Draw a picture stretched into a canvas rect (the PNGs are authored at the
// right aspect, so this is a plain scale).
static void DrawPic(float x, float y, float w, float h, const char *name, float alpha)
{
	mpic_t *p = Pic(name);
	if (!p) {
		return;
	}
	Draw_SAlphaSubPic2(x * S, y * S, p, 0, 0, p->width, p->height, w * S / p->width, h * S / p->height, alpha);
}

// Rounded panel from a 3x3 slice of a baked 96px rounded square (rr-*.png solid,
// rim-*.png outline). r is the displayed corner size; the source corner is the
// outer third of the image, so a rim's stroke scales with r (4px of 32 = r / 8).
static void NineSlice(float x, float y, float w, float h, float r, const char *name, float alpha)
{
	mpic_t *p = Pic(name);
	int cs, mid;
	float sx, sy, mw, mh;
	if (!p) {
		return;
	}
	cs = p->width / 3;
	mid = p->width - 2 * cs;
	r = min(r, min(w, h) / 2);
	mw = w - 2 * r;
	mh = h - 2 * r;
	sx = r * S / cs;                 // corner scale
	sy = sx;
	// corners
	Draw_SAlphaSubPic2(x * S, y * S, p, 0, 0, cs, cs, sx, sy, alpha);
	Draw_SAlphaSubPic2((x + w - r) * S, y * S, p, cs + mid, 0, cs, cs, sx, sy, alpha);
	Draw_SAlphaSubPic2(x * S, (y + h - r) * S, p, 0, cs + mid, cs, cs, sx, sy, alpha);
	Draw_SAlphaSubPic2((x + w - r) * S, (y + h - r) * S, p, cs + mid, cs + mid, cs, cs, sx, sy, alpha);
	// edges
	if (mw > 0) {
		Draw_SAlphaSubPic2((x + r) * S, y * S, p, cs, 0, mid, cs, mw * S / mid, sy, alpha);
		Draw_SAlphaSubPic2((x + r) * S, (y + h - r) * S, p, cs, cs + mid, mid, cs, mw * S / mid, sy, alpha);
	}
	if (mh > 0) {
		Draw_SAlphaSubPic2(x * S, (y + r) * S, p, 0, cs, cs, mid, sx, mh * S / mid, alpha);
		Draw_SAlphaSubPic2((x + w - r) * S, (y + r) * S, p, cs + mid, cs, cs, mid, sx, mh * S / mid, alpha);
	}
	// centre
	if (mw > 0 && mh > 0) {
		Draw_SAlphaSubPic2((x + r) * S, (y + r) * S, p, cs, cs, mid, mid, mw * S / mid, mh * S / mid, alpha);
	}
}

// --- text ---

// Two baked charsets with advance tables (see menu_qwleague_font.h). Body sits
// in slot 0 (gl_consolefont), display in QWL_DISPLAY_CHARSET, loaded here on
// demand because a vid_restart drops it. px = em size in canvas units.
typedef enum { F_BODY, F_DISPLAY } qwl_font_t;

static qbool DisplayFontLoaded(void)
{
	return R_TextureReferenceIsValid(char_textures[QWL_DISPLAY_CHARSET].master);
}

static void EnsureDisplayFont(void)
{
	static char path[] = "textures/charsets/qwleague-display";
	static char id[] = "pic:charset-qwl-display";
	static double last_try = -10;

	if (DisplayFontLoaded() || curtime - last_try < 2.0) {
		return;
	}
	last_try = curtime;
	R_LoadCharsetImage(path, id, TEX_ALPHA | TEX_NOCOMPRESS | TEX_NOSCALE | TEX_NO_TEXTUREMODE,
	                   &char_textures[QWL_DISPLAY_CHARSET]);
}

static float GlyphAdvance(qwl_font_t f, unsigned char ch, float px, float track)
{
	if (ch < 32 || ch > 126) {
		ch = '?';
	}
	return (f == F_DISPLAY ? qwl_display_adv : qwl_font_adv)[ch - 32] * px + track * px;
}

static float TextWidthF(qwl_font_t f, float px, float track, const char *str)
{
	float w = 0;
	for (; *str; str++) {
		w += GlyphAdvance(f, (unsigned char)*str, px, track);
	}
	return w > 0 ? w - track * px : 0;
}

static void TextF(qwl_font_t f, float x, float y, float px, float track, const char *str, color_t c,
                  text_alignment_t align, float right_x)
{
	clrinfo_t clr;
	float cell = px * QWL_FONT_CELL / QWL_FONT_EM; // canvas units per charset cell
	float scale = cell * S / 8.0f;                 // engine draws a cell as 8 * scale units
	float pad = QWL_FONT_PAD / QWL_FONT_CELL * cell;
	char one[2] = { 0, 0 };
	wchar wone[2] = { 0, 0 };
	qbool display = (f == F_DISPLAY && DisplayFontLoaded());

	clr.c = c;
	clr.i = 0;
	if (align == text_align_center) {
		x = x + ((right_x - x) - TextWidthF(f, px, track, str)) / 2;
	}
	else if (align == text_align_right) {
		x = right_x - TextWidthF(f, px, track, str);
	}
	for (; *str; str++) {
		unsigned char ch = (unsigned char)*str;
		if (ch < 32 || ch > 126) {
			ch = '?';
		}
		if (ch != ' ') {
			if (display) {
				wone[0] = (wchar)((QWL_DISPLAY_CHARSET << 8) | ch);
				Draw_ConsoleString((x - pad) * S, y * S, wone, &clr, 1, 0, scale, false);
			}
			else {
				one[0] = (char)ch;
				Draw_SColoredAlphaString((x - pad) * S, y * S, one, &clr, 1, 0, scale, 1.0f, false);
			}
		}
		x += GlyphAdvance(f, ch, px, track);
	}
}

// Body text, no tracking — the common case.
static void Text(float x, float y, float px, const char *str, color_t c, text_alignment_t align, float right_x)
{
	TextF(F_BODY, x, y, px, 0, str, c, align, right_x);
}
static float TextWidth(float px, const char *str) { return TextWidthF(F_BODY, px, 0, str); }

// Display text: Saira Condensed, uppercase, tracked like the web's labels.
static void Display(float x, float y, float px, float track, const char *str, color_t c, text_alignment_t align, float right_x)
{
	TextF(F_DISPLAY, x, y, px, track, str, c, align, right_x);
}
static float DisplayWidth(float px, float track, const char *str) { return TextWidthF(F_DISPLAY, px, track, str); }

static color_t RarityColor(int r)
{
	switch (r) {
		case 0: return COL_FG_DIM;
		case 1: return COL_TIER_DIAMOND;
		case 2: return COL_TIER_MASTER;
		case 3: return COL_GOLD;
		default: return COL_ACCENT;
	}
}

static const char *FmtPts(int n)
{
	// 12450 -> "12 450"
	if (n >= 1000) {
		return va("%d %03d", n / 1000, n % 1000);
	}
	return va("%d", n);
}

static const char *FmtDelta(int d)
{
	return d > 0 ? va("+%d", d) : d < 0 ? va("%d", d) : "0";
}

static const char *FmtClock(double secs)
{
	int t = (int)secs;
	if (t < 0) t = 0;
	return va("%d:%02d", t / 60, t % 60);
}

// ---------------------------------------------------------------------------
// queue flow (mock)

static void Queue_Set(qwl_qstate_t s)
{
	qstate = s;
	qstamp = curtime;
}

static void Queue_Think(void)
{
	double el = curtime - qstamp;
	switch (qstate) {
		case Q_SEARCHING:
			if (el > MOCK_SEARCH_SECS) {
				Queue_Set(Q_FOUND);
				S_LocalSound("misc/secret.wav");
			}
			break;
		case Q_FOUND:
			if (el > MOCK_READY_SECS) {
				Queue_Set(Q_IDLE); // missed the ready window
			}
			break;
		case Q_READY:
			if (el > MOCK_OPP_WAIT) {
				Queue_Set(Q_CONNECTING);
			}
			break;
		case Q_CONNECTING:
			if (el > MOCK_CONNECT_SECS) {
				Queue_Set(Q_IDLE);
			}
			break;
		default:
			break;
	}
}

static void Queue_Primary(void)
{
	switch (qstate) {
		case Q_IDLE:      Queue_Set(Q_SEARCHING); S_LocalSound("misc/menu2.wav"); break;
		case Q_SEARCHING: Queue_Set(Q_IDLE);      S_LocalSound("misc/menu3.wav"); break;
		case Q_FOUND:     Queue_Set(Q_READY);     S_LocalSound("misc/menu2.wav"); break;
		default: break;
	}
}

// ---------------------------------------------------------------------------
// drawing — top bar / footer

#define BAR_H 76

static void Draw_TopBar(void)
{
	float pw = 168, ph = 46, px = CW / 2 - pw / 2, py = (BAR_H - ph) / 2;
	float pulse = 0.5f + 0.5f * (float)sin(curtime * 2.2);
	qbool play_hot = (hover == HIT_TAB0) || (tab == TAB_PLAY);
	float x;
	int i;
	// nav labels either side of PLAY: index into qwl_tab_name
	static const int left_tabs[]  = { TAB_LADDER, TAB_SHOP };
	static const int right_tabs[] = { TAB_PROFILE };

	// bar ground: translucent over the backdrop, hairline underneath
	Fill(0, 0, CW, BAR_H, RGBA_TO_COLOR(8, 8, 10, 150));
	HLine(0, BAR_H, CW, RGBA_TO_COLOR(0x2a, 0x2a, 0x33, 160));

	// wordmark
	DrawPic(40, 21, 38, 34, "logo-symbol", 1.0f);
	Display(90, 22, 30, 0.02f, "QW", COL_ACCENT, text_align_left, 0);
	Display(90 + DisplayWidth(30, 0.02f, "QW") + 2, 22, 30, 0.02f, "LEAGUE", COL_FG, text_align_left, 0);

	// PLAY — the centrepiece, styled like the left nav's accent entry
	DrawPic(px + pw / 2 - 210, py + ph / 2 - 105, 420, 210, "glow-accent", 0.45f + 0.25f * pulse);
	NineSlice(px, py, pw, ph, 12, play_hot ? "rr-accent-hot" : "rr-accent", 1.0f);
	{
		float tw = DisplayWidth(22, 0.08f, "PLAY");
		float ix = px + (pw - (tw + 26)) / 2;
		DrawPic(ix, py + ph / 2 - 8, 16, 16, "icon-play", 1.0f);
		Display(ix + 26, py + 10, 22, 0.08f, "PLAY", COL_WHITE, text_align_left, 0);
	}
	Region(HIT_TAB0, px, py, pw, ph);

	// labels left of PLAY, right-aligned towards it
	x = px - 40;
	for (i = (int)(sizeof(left_tabs) / sizeof(left_tabs[0])) - 1; i >= 0; i--) {
		int t = left_tabs[i];
		float w = DisplayWidth(16, 0.1f, qwl_tab_name[t]);
		qbool active = ((int)tab == t), hot = (hover == HIT_TAB0 + t);
		x -= w;
		Display(x, 29, 16, 0.1f, qwl_tab_name[t], (active || hot) ? COL_FG : COL_FG_DIM, text_align_left, 0);
		if (active) Fill(x, BAR_H - 2, w, 2, COL_ACCENT);
		Region(HIT_TAB0 + t, x - 14, 14, w + 28, 48);
		x -= 40;
	}
	// labels right of PLAY
	x = px + pw + 40;
	for (i = 0; i < (int)(sizeof(right_tabs) / sizeof(right_tabs[0])); i++) {
		int t = right_tabs[i];
		float w = DisplayWidth(16, 0.1f, qwl_tab_name[t]);
		qbool active = ((int)tab == t), hot = (hover == HIT_TAB0 + t);
		Display(x, 29, 16, 0.1f, qwl_tab_name[t], (active || hot) ? COL_FG : COL_FG_DIM, text_align_left, 0);
		if (active) Fill(x, BAR_H - 2, w, 2, COL_ACCENT);
		Region(HIT_TAB0 + t, x - 14, 14, w + 28, 48);
		x += w + 40;
	}
	Display(x, 29, 16, 0.1f, "CLANS", COL_FG_FAINT, text_align_left, 0);

	// account: runes, avatar, name
	{
		float rx = CW - 40;
		float nw = TextWidth(15, "niQQe");
		Text(rx - nw, 30, 15, "niQQe", COL_FG, text_align_left, 0);
		rx -= nw + 12;
		DrawPic(rx - 32, BAR_H / 2 - 16, 32, 32, "avatar", 1.0f);
		rx -= 32 + 22;
		Text(rx - TextWidth(16, "+"), 29, 16, "+", COL_ACCENT, text_align_left, 0);
		rx -= TextWidth(16, "+") + 10;
		Text(rx - TextWidth(16, FmtPts(12450)), 29, 16, FmtPts(12450), COL_GOLD, text_align_left, 0);
		rx -= TextWidth(16, FmtPts(12450)) + 8;
		Display(rx - DisplayWidth(11, 0.15f, "RUNES"), 34, 11, 0.15f, "RUNES", COL_FG_DIM, text_align_left, 0);
	}
}

static void Draw_Footer(void)
{
	HLine(0, 684, CW, RGBA_TO_COLOR(0x2a, 0x2a, 0x33, 120));
	if (tab == TAB_PLAY) {
		Text(40, 696, 12, "ENTER  find match      1 - 5  mode      TAB  page      ESC  console", COL_FG_DIM, text_align_left, 0);
	}
	else {
		Text(40, 696, 12, "TAB  page      ESC  console", COL_FG_DIM, text_align_left, 0);
	}
	Text(0, 696, 12, "QWLeague client  -  mock data  -  not connected", COL_FG_FAINT, text_align_right, CW - 40);
}

// ---------------------------------------------------------------------------
// drawing — PLAY

#define CONTENT_W 944
#define CARD_W 176
#define CARD_GAP 16

static void Draw_ModeCards(float x0, float y, float dt)
{
	int i;
	float h = 224;

	for (i = 0; i < QWL_MODES; i++) {
		const qwl_mode_t *m = &qwl_mock_modes[i];
		qbool sel = (i == mode_sel), hot = (hover == HIT_MODE0 + i);
		float x = x0 + i * (CARD_W + CARD_GAP);
		float lift, cy;

		mode_anim[i] = Ease(mode_anim[i], sel ? 1.0f : 0.0f, dt, 12.0f);
		hover_anim[i] = Ease(hover_anim[i], (hot && !sel) ? 1.0f : 0.0f, dt, 14.0f);
		lift = 8.0f * mode_anim[i] + 4.0f * hover_anim[i];
		cy = y - lift;

		// rim behind the art: accent when selected, subtle when hovered
		if (mode_anim[i] > 0.01f) {
			NineSlice(x - 2, cy - 2, CARD_W + 4, h + 4, 16, "rim-accent", mode_anim[i]);
		}
		else if (hover_anim[i] > 0.01f) {
			NineSlice(x - 2, cy - 2, CARD_W + 4, h + 4, 16, "rim-strong", hover_anim[i]);
		}
		// unselected art sits back a little so the chosen one reads first
		DrawPic(x, cy, CARD_W, h, m->art, sel ? 1.0f : 0.72f + 0.2f * hover_anim[i]);

		Display(x + 14, cy + h - 66, 22, 0.03f, m->label, COL_FG, text_align_left, 0);
		Text(x + 14, cy + h - 40, 11, m->desc, COL_FG_DIM, text_align_left, 0);
		Text(x + 14, cy + h - 22, 13, va("%d", m->pts), COL_FG, text_align_left, 0);
		Text(x + 14 + TextWidth(13, va("%d ", m->pts)), cy + h - 22, 13, va("#%d", m->rank), sel ? COL_ACCENT : COL_FG_DIM, text_align_left, 0);
		Text(x, cy + h - 21, 11, va("%d queued", m->queued), COL_FG_DIM, text_align_right, x + CARD_W - 14);
		if (m->arranged) {
			Display(x, cy + 12, 10, 0.15f, "TEAM", COL_GOLD, text_align_right, x + CARD_W - 12);
		}
		Region(HIT_MODE0 + i, x, cy, CARD_W, h);
	}
}

static void Draw_LineUp(float y)
{
	const qwl_mode_t *m = &qwl_mock_modes[mode_sel];
	int n = m->team_size, i;
	float w = 176, h = 180;
	float total = n * w + (n - 1) * CARD_GAP;
	float x0 = (CW - total) / 2;

	for (i = 0; i < n; i++) {
		float x = x0 + i * (w + CARD_GAP);
		if (i == 0) {
			// your identity card: cover art, avatar in its frame, name, rating
			DrawPic(x, y, w, h, "card-cover", 1.0f);
			DrawPic(x + w / 2 - 34, y + 18, 68, 68, "avatar", 1.0f);
			DrawPic(x + w / 2 - 46, y + 6, 92, 92, "frame-gilt", 1.0f);
			Display(x, y + 100, 17, 0.04f, "NIQQE", COL_FG, text_align_center, x + w);
			Text(x, y + 124, 13, va("%d", m->pts), COL_FG, text_align_center, x + w - 32);
			Display(x + w / 2 + 6, y + 128, 9, 0.2f, "ELO", COL_FG_FAINT, text_align_left, 0);
			Text(x, y + 146, 11, "Diamond II", COL_TIER_DIAMOND, text_align_center, x + w);
			if (m->arranged) {
				Display(x + 10, y + 8, 9, 0.2f, "LEADER", COL_GOLD, text_align_left, 0);
			}
		}
		else {
			DrawPic(x, y, w, h, "card-invite", 1.0f);
			Display(x, y + 58, 34, 0, "+", COL_FG_FAINT, text_align_center, x + w);
			Display(x, y + 104, 13, 0.12f, m->arranged ? "INVITE" : "AUTO-FILL", COL_FG_DIM, text_align_center, x + w);
			Text(x, y + 126, 11, m->arranged ? "a friend or clanmate" : "matched by rating", COL_FG_FAINT, text_align_center, x + w);
		}
	}
}

static void Draw_QueuePanel(float y)
{
	double el = curtime - qstamp;
	const qwl_mode_t *m = &qwl_mock_modes[mode_sel];
	float bw = 380, bh = 54, bx = CW / 2 - bw / 2;
	float pulse = 0.5f + 0.5f * (float)sin(curtime * 3.0);
	qbool hot = (hover == HIT_PRIMARY);

	switch (qstate) {
		case Q_IDLE:
			DrawPic(bx + bw / 2 - 300, y + bh / 2 - 150, 600, 300, "glow-accent", 0.35f + 0.15f * pulse);
			NineSlice(bx, y, bw, bh, 12, hot ? "rr-accent-hot" : "rr-accent", 1.0f);
			Display(bx, y + 14, 22, 0.1f, "FIND MATCH", COL_WHITE, text_align_center, bx + bw);
			Text(0, y + bh + 14, 12, va("%d in queue   -   est. wait ~1:30   -   opponents around %d - %d",
			     m->queued, m->pts - 60, m->pts + 60), COL_FG_DIM, text_align_center, CW);
			Region(HIT_PRIMARY, bx, y, bw, bh);
			break;

		case Q_SEARCHING:
			NineSlice(bx, y, bw, bh, 12, "rr-surface", 1.0f);
			NineSlice(bx - 2, y - 2, bw + 4, bh + 4, 14, "rim-accent", 0.35f + 0.65f * pulse);
			Display(bx, y + 14, 22, 0.1f, va("SEARCHING   %s", FmtClock(el)), COL_FG, text_align_center, bx + bw);
			Text(0, y + bh + 14, 12, va("%s   -   %d players in queue   -   click to cancel", m->label, m->queued + 1),
			     COL_FG_DIM, text_align_center, CW);
			Region(HIT_PRIMARY, bx, y, bw, bh);
			break;

		case Q_FOUND: {
			float pw = 560, ph = 92, px = CW / 2 - pw / 2, py = y - 12;
			float left = (float)(MOCK_READY_SECS - el);
			float nx = px + 30;
			NineSlice(px, py, pw, ph, 14, "rr-surface", 1.0f);
			Fill(px + 14, py + 14, 3, ph - 28, COL_WIN);
			Display(nx, py + 10, 11, 0.2f, "MATCH FOUND", COL_WIN, text_align_left, 0);
			Display(nx, py + 24, 24, 0.02f, "NIQQE", COL_FG, text_align_left, 0);
			nx += DisplayWidth(24, 0.02f, "NIQQE") + 12;
			Text(nx, py + 31, 13, "vs", COL_FG_DIM, text_align_left, 0);
			nx += TextWidth(13, "vs") + 12;
			Display(nx, py + 24, 24, 0.02f, "GRIM", COL_FG, text_align_left, 0);
			Text(px + 30, py + 56, 12, "1902 pts  -  #8  -  you have met 4 times, 2 - 2", COL_FG_DIM, text_align_left, 0);
			Text(px + 30, py + 72, 12, va("ready in %d", (int)left), left < 10 ? COL_LOSS : COL_FG_DIM, text_align_left, 0);
			Fill(px + 30, py + ph - 6, pw - 240, 2, COL_BORDER);
			Fill(px + 30, py + ph - 6, (pw - 240) * (left / (float)MOCK_READY_SECS), 2, COL_WIN);
			NineSlice(px + pw - 190, py + ph / 2 - 20, 160, 40, 10, hot ? "rr-accent-hot" : "rr-accent", 1.0f);
			Display(px + pw - 190, py + ph / 2 - 9, 18, 0.1f, "READY", COL_WHITE, text_align_center, px + pw - 30);
			Region(HIT_PRIMARY, px + pw - 190, py + ph / 2 - 20, 160, 40);
			break;
		}

		case Q_READY:
			NineSlice(bx, y, bw, bh, 12, "rr-surface", 1.0f);
			Display(bx, y + 15, 18, 0.06f, "WAITING FOR GRIM", COL_FG_DIM, text_align_center, bx + bw);
			break;

		case Q_CONNECTING:
			NineSlice(bx, y, bw, bh, 12, "rr-surface", 1.0f);
			NineSlice(bx - 2, y - 2, bw + 4, bh + 4, 14, "rim-win", 1.0f);
			Display(bx, y + 15, 18, 0.06f, "CONNECTING  -  BERLIN #2  -  DM6", COL_WIN, text_align_center, bx + bw);
			Text(0, y + bh + 14, 12, "map vote happens on the server  -  2 picks, 2 bans each", COL_FG_DIM, text_align_center, CW);
			break;
	}
}

static void Draw_Play(float dt)
{
	float x0 = (CW - CONTENT_W) / 2;
	const qwl_mode_t *m = &qwl_mock_modes[mode_sel];

	Display(x0, 104, 12, 0.2f, "CHOOSE YOUR MODE", COL_FG_DIM, text_align_left, 0);
	Text(0, 104, 12, "Europe   -   Berlin 14 ms   -   Stockholm 22 ms", COL_FG_DIM, text_align_right, x0 + CONTENT_W);

	Draw_ModeCards(x0, 128, dt);

	Display(0, 366, 12, 0.2f, m->arranged ? "YOUR PARTY" : "LINE-UP", COL_FG_DIM, text_align_center, CW);
	Draw_LineUp(388);

	Draw_QueuePanel(596);
}

// ---------------------------------------------------------------------------
// drawing — LADDER / SHOP / PROFILE

static void Draw_Ladder(void)
{
	int i, col;
	float col_w = (CW - 80 - 60) / 2;

	Display(40, 96, 30, 0.02f, "LADDER", COL_FG, text_align_left, 0);
	Text(40, 134, 13, "Europe   -   Duel   -   season 1   -   1 340 ranked players", COL_FG_DIM, text_align_left, 0);
	Text(0, 108, 13, "updated 2 min ago", COL_FG_FAINT, text_align_right, CW - 40);

	for (col = 0; col < 2; col++) {
		float x = 40 + col * (col_w + 60);
		float y = 176;
		Text(x, y, 11, "#", COL_FG_DIM, text_align_right, x + 30);
		Text(x + 48, y, 11, "PLAYER", COL_FG_DIM, text_align_left, 0);
		Text(x, y, 11, "PTS", COL_FG_DIM, text_align_right, x + col_w - 200);
		Text(x, y, 11, "W / L", COL_FG_DIM, text_align_right, x + col_w - 70);
		Text(x, y, 11, "24H", COL_FG_DIM, text_align_right, x + col_w);
		HLine(x, y + 20, col_w, COL_BORDER);
		y += 34;
		for (i = col * 13; i < (col + 1) * 13 && i < QWL_LADDER; i++) {
			const qwl_ladder_t *l = &qwl_mock_ladder[i];
			qbool me = (l->rank == QWL_ME_RANK);
			color_t tier = l->rank <= 3 ? COL_GOLD : l->rank <= 10 ? COL_TIER_DIAMOND : l->rank <= 20 ? COL_TIER_PLAT : COL_TIER_SILVER;
			if (me) {
				NineSlice(x - 10, y - 7, col_w + 20, 32, 8, "rr-surface-hi", 1.0f);
				Fill(x - 10, y - 3, 2, 24, COL_ACCENT);
			}
			Text(x, y, 15, va("%d", l->rank), l->rank <= 3 ? COL_GOLD : COL_FG_DIM, text_align_right, x + 30);
			CircleFill(x + 40, y + 8, 3, tier);
			Text(x + 52, y, 16, l->name, COL_FG, text_align_left, 0);
			Text(x, y, 16, va("%d", l->pts), COL_FG, text_align_right, x + col_w - 200);
			Text(x, y + 1, 13, va("%d / %d", 180 + (l->pts - 1600) / 4, 120 + (25 - l->rank) * 2), COL_FG_DIM, text_align_right, x + col_w - 70);
			Text(x, y + 1, 13, FmtDelta(l->delta), l->delta > 0 ? COL_WIN : l->delta < 0 ? COL_LOSS : COL_FG_FAINT, text_align_right, x + col_w);
			y += 36;
		}
	}
}

static void Draw_Shop(void)
{
	int i;
	float gap = 20, cols = 4;
	float tw = (CW - 80 - gap * (cols - 1)) / cols, th = 176;

	Display(40, 96, 30, 0.02f, "SHOP", COL_FG, text_align_left, 0);
	Text(40, 134, 13, "frames, covers, entrance and smackdown sounds, warmup modifiers   -   paid in runes", COL_FG_DIM, text_align_left, 0);
	Text(0, 104, 16, FmtPts(12450), COL_GOLD, text_align_right, CW - 40 - DisplayWidth(11, 0.15f, "RUNES") - 8);
	Display(0, 109, 11, 0.15f, "RUNES", COL_FG_DIM, text_align_right, CW - 40);

	for (i = 0; i < QWL_SHOP; i++) {
		const qwl_shop_t *s = &qwl_mock_shop[i];
		float x = 40 + (i % (int)cols) * (tw + gap);
		float y = 176 + (i / (int)cols) * (th + gap);
		qbool hot = (hover == HIT_SHOP0 + i);
		color_t rc = RarityColor(s->rarity);

		NineSlice(x, y, tw, th, 12, hot ? "rr-surface-hi" : "rr-surface", 1.0f);
		Fill(x + 12, y, tw - 24, 3, rc);
		if (!strcmp(s->kind, "frame")) {
			CircleFill(x + tw / 2, y + 70, 34, COL_BG);
			CircleLine(x + tw / 2, y + 70, 36, 3, rc);
		}
		else if (!strcmp(s->kind, "cover")) {
			NineSlice(x + 30, y + 40, tw - 60, 60, 8, "rr-bg", 1.0f);
			Fill(x + 38, y + 40, tw - 76, 3, rc);
		}
		else {
			int k;
			for (k = 0; k < 9; k++) {
				float hh = 10 + 26 * (float)fabs(sin(k * 0.9 + curtime * 2.0));
				Fill(x + tw / 2 - 40 + k * 10, y + 70 - hh / 2, 5, hh, rc);
			}
		}
		Display(x + 16, y + 114, 18, 0.03f, s->name, COL_FG, text_align_left, 0);
		Text(x + 16, y + 140, 12, va("%s  -  %s", qwl_rarity_name[s->rarity], s->kind), COL_FG_DIM, text_align_left, 0);
		if (s->owned) {
			Display(x, y + 118, 11, 0.15f, "OWNED", COL_WIN, text_align_right, x + tw - 16);
		}
		else {
			Text(x, y + 116, 16, FmtPts(s->price), COL_GOLD, text_align_right, x + tw - 16);
		}
		Region(HIT_SHOP0 + i, x, y, tw, th);
	}
}

static void Draw_Profile(void)
{
	int i;
	float x = 40, y;

	DrawPic(x + 8, 100, 96, 96, "avatar", 1.0f);
	DrawPic(x - 8, 84, 128, 128, "frame-gilt", 1.0f);
	Display(x + 150, 100, 36, 0.02f, "NIQQE", COL_FG, text_align_left, 0);
	Text(x + 150, 148, 15, "Wyrm", COL_GOLD, text_align_left, 0);
	Text(x + 150 + TextWidth(15, "Wyrm   "), 148, 15, "Diamond II", COL_TIER_DIAMOND, text_align_left, 0);
	Text(x + 150 + TextWidth(15, "Wyrm   Diamond II   "), 148, 15, "Clan .zero", COL_FG_DIM, text_align_left, 0);
	Text(x + 150, 176, 13, "playing since 1998   -   member since season 0   -   Stockholm", COL_FG_DIM, text_align_left, 0);

	HLine(40, 220, CW - 80, COL_BORDER);

	for (i = 0; i < 3; i++) {
		const qwl_mode_t *m = &qwl_mock_modes[i];
		float mx = 40 + i * 300;
		Display(mx, 238, 11, 0.15f, m->label, COL_FG_DIM, text_align_left, 0);
		Text(mx, 256, 30, va("%d", m->pts), COL_FG, text_align_left, 0);
		Text(mx + TextWidth(30, va("%d", m->pts)) + 8, 268, 14, va("#%d", m->rank), COL_ACCENT, text_align_left, 0);
		Text(mx, 296, 13, va("%d W   %d L   -   %d%%", 212 - i * 60, 143 - i * 40, 60 - i * 3), COL_FG_DIM, text_align_left, 0);
	}
	{
		float cx = CW - 40 - 300;
		Display(cx, 238, 11, 0.15f, "CAREER", COL_FG_DIM, text_align_left, 0);
		Text(cx, 258, 14, "frags", COL_FG_DIM, text_align_left, 0);          Text(cx, 258, 14, "41 208", COL_FG, text_align_right, cx + 300);
		Text(cx, 280, 14, "rl direct hits", COL_FG_DIM, text_align_left, 0); Text(cx, 280, 14, "38.4%", COL_FG, text_align_right, cx + 300);
		Text(cx, 302, 14, "smackdowns", COL_FG_DIM, text_align_left, 0);     Text(cx, 302, 14, "37  -  71%", COL_FG, text_align_right, cx + 300);
	}

	HLine(40, 330, CW - 80, COL_BORDER);

	Display(40, 346, 11, 0.15f, "ACHIEVEMENTS", COL_FG_DIM, text_align_left, 0);
	Text(0, 346, 12, "23 of 61", COL_FG_FAINT, text_align_right, CW - 40);
	y = 372;
	for (i = 0; i < QWL_ACH; i++) {
		const qwl_ach_t *a = &qwl_mock_ach[i];
		float ax = 40 + (i % 2) * ((CW - 80) / 2 + 20);
		float ay = y + (i / 2) * 46;
		CircleFill(ax + 6, ay + 9, 4, RarityColor(a->rarity));
		Text(ax + 22, ay, 16, a->name, COL_FG, text_align_left, 0);
		Text(ax + 22, ay + 20, 12, a->desc, COL_FG_DIM, text_align_left, 0);
	}

	HLine(40, 530, CW - 80, COL_BORDER);
	Display(40, 546, 11, 0.15f, "EQUIPPED", COL_FG_DIM, text_align_left, 0);
	Text(40, 566, 14, "frame", COL_FG_DIM, text_align_left, 0);      Text(170, 566, 14, "Gilt", COL_GOLD, text_align_left, 0);
	Text(40, 588, 14, "entrance", COL_FG_DIM, text_align_left, 0);   Text(170, 588, 14, "Thunder", COL_FG, text_align_left, 0);
	Text(40, 610, 14, "smackdown", COL_FG_DIM, text_align_left, 0);  Text(170, 610, 14, "Chthon roar", COL_FG, text_align_left, 0);
	Text(40, 632, 14, "warmup", COL_FG_DIM, text_align_left, 0);     Text(170, 632, 14, "Low grav", COL_FG, text_align_left, 0);
}

// ---------------------------------------------------------------------------
// entry points

static void TryLoadFont(void)
{
	if (font_tried) {
		return;
	}
	font_tried = true;
	if (qwl_font.string[0]) {
		Cbuf_AddText(va("gl_consolefont %s\n", qwl_font.string));
	}
}

void Menu_QWLeague_Enter(void)
{
	TryLoadFont();
}

void Menu_QWLeague_Draw(void)
{
	float dt;

	S = menuheight / 720.0f;
	CW = menuwidth / S;
	region_count = 0;
	dt = (float)(last_frame ? min(0.1, curtime - last_frame) : 0.016);
	last_frame = curtime;

	EnsureDisplayFont();
	Queue_Think();

	// backdrop: the matchmaking scene from the web app, pre-dimmed
	Draw_AlphaFillRGB(0, 0, menuwidth, menuheight, COL_BG);
	DrawPic(0, 0, CW, 720, "backdrop", 1.0f);
	if (tab != TAB_PLAY) {
		// list pages want a quieter ground
		Fill(0, BAR_H, CW, 720 - BAR_H, RGBA_TO_COLOR(8, 8, 10, 200));
	}

	switch (tab) {
		case TAB_PLAY:    Draw_Play(dt); break;
		case TAB_LADDER:  Draw_Ladder(); break;
		case TAB_SHOP:    Draw_Shop(); break;
		case TAB_PROFILE: Draw_Profile(); break;
		default: break;
	}
	Draw_TopBar();
	Draw_Footer();

	// hover is resolved against the regions this frame registered
	hover = (mouse_cx >= 0) ? RegionAt(mouse_cx, mouse_cy) : HIT_NONE;

	if (qwl_autoshot.integer) {
		autoshot_frame++;
		switch (autoshot_frame) {
			case  60: Cbuf_AddText("qwl_debug\nscreenshot qwl_play.png\n"); break;
			case  90: tab = TAB_LADDER; break;
			case 120: Cbuf_AddText("screenshot qwl_ladder.png\n"); break;
			case 150: tab = TAB_SHOP; break;
			case 180: Cbuf_AddText("screenshot qwl_shop.png\n"); break;
			case 210: tab = TAB_PROFILE; break;
			case 240: Cbuf_AddText("screenshot qwl_profile.png\n"); break;
			case 270: tab = TAB_PLAY; mode_sel = 3; Queue_Set(Q_FOUND); break;
			case 300: Cbuf_AddText("screenshot qwl_found.png\n"); break;
			case 330: mode_sel = 0; Queue_Set(Q_SEARCHING); qstamp -= 5; break;
			case 360: Cbuf_AddText("screenshot qwl_search.png\n"); break;
			case 420: Cbuf_AddText("quit\n"); break;
			default: break;
		}
	}
}

static void Activate(int id)
{
	if (id >= HIT_TAB0 && id <= HIT_TAB3) {
		tab = (qwl_tab_t)(id - HIT_TAB0);
		S_LocalSound("misc/menu1.wav");
	}
	else if (id >= HIT_MODE0 && id <= HIT_MODE4) {
		if (qstate == Q_IDLE) {
			mode_sel = id - HIT_MODE0;
			S_LocalSound("misc/menu1.wav");
		}
	}
	else if (id == HIT_PRIMARY) {
		Queue_Primary();
	}
	else if (id >= HIT_SHOP0 && id < HIT_SHOP0 + QWL_SHOP) {
		S_LocalSound("misc/menu1.wav"); // mock: no purchase flow yet
	}
}

void Menu_QWLeague_Key(int key, wchar unichar)
{
	switch (key) {
		case K_TAB:
			tab = (qwl_tab_t)((tab + 1) % TAB_COUNT);
			S_LocalSound("misc/menu1.wav");
			break;
		case K_LEFTARROW:
			if (tab == TAB_PLAY && qstate == Q_IDLE) mode_sel = (mode_sel + QWL_MODES - 1) % QWL_MODES;
			else tab = (qwl_tab_t)((tab + TAB_COUNT - 1) % TAB_COUNT);
			break;
		case K_RIGHTARROW:
			if (tab == TAB_PLAY && qstate == Q_IDLE) mode_sel = (mode_sel + 1) % QWL_MODES;
			else tab = (qwl_tab_t)((tab + 1) % TAB_COUNT);
			break;
		case '1': case '2': case '3': case '4': case '5':
			if (tab == TAB_PLAY && qstate == Q_IDLE) mode_sel = key - '1';
			break;
		case K_ENTER:
		case K_SPACE:
			if (tab == TAB_PLAY) Queue_Primary();
			break;
		case K_BACKSPACE:
			if (qstate == Q_SEARCHING || qstate == Q_FOUND) Queue_Set(Q_IDLE);
			break;
		default:
			break;
	}
}

qbool Menu_QWLeague_Mouse_Event(const mouse_state_t *ms)
{
	// vid pixels -> canvas units
	mouse_cx = (float)(ms->x / (double)vid.width) * CW;
	mouse_cy = (float)(ms->y / (double)vid.height) * 720.0f;
	hover = RegionAt(mouse_cx, mouse_cy);

	if (ms->button_up == 1 && hover != HIT_NONE) {
		Activate(hover);
	}
	return true;
}

static void Menu_QWLeague_f(void)
{
	M_EnterMenu(m_qwleague);
}

// qwl_tab play|ladder|shop|profile — scripting / screenshots
static void Menu_QWLeague_Tab_f(void)
{
	int i;
	if (Cmd_Argc() < 2) {
		Com_Printf("qwl_tab <play|ladder|shop|profile>\n");
		return;
	}
	for (i = 0; i < TAB_COUNT; i++) {
		if (!strcasecmp(Cmd_Argv(1), qwl_tab_name[i])) {
			tab = (qwl_tab_t)i;
			return;
		}
	}
	Com_Printf("unknown tab %s\n", Cmd_Argv(1));
}

// qwl_mock idle|search|found|ready|connecting — force a queue state
static void Menu_QWLeague_Mock_f(void)
{
	const char *a = Cmd_Argc() > 1 ? Cmd_Argv(1) : "";
	if (!strcmp(a, "idle")) Queue_Set(Q_IDLE);
	else if (!strcmp(a, "search")) Queue_Set(Q_SEARCHING);
	else if (!strcmp(a, "found")) Queue_Set(Q_FOUND);
	else if (!strcmp(a, "ready")) Queue_Set(Q_READY);
	else if (!strcmp(a, "connecting")) Queue_Set(Q_CONNECTING);
	else Com_Printf("qwl_mock <idle|search|found|ready|connecting>\n");
}

// qwl_debug — dump the dimensions the layout is derived from
static void Menu_QWLeague_Debug_f(void)
{
	extern cvar_t scr_scaleMenu;
	Com_Printf("qwl: t=%.1f vid %dx%d menu %dx%d scaleMenu %s S %.3f CW %.1f font \"%s\" display %s m_state %d key_dest %d\n",
	           cls.realtime, vid.width, vid.height, menuwidth, menuheight,
	           scr_scaleMenu.string, S, CW, qwl_font.string,
	           DisplayFontLoaded() ? "loaded" : "missing",
	           (int)m_state, (int)key_dest);
}

void Menu_QWLeague_Init(void)
{
	Cvar_SetCurrentGroup(CVAR_GROUP_MENU);
	Cvar_Register(&qwl_startui);
	Cvar_Register(&qwl_font);
	Cvar_Register(&qwl_autoshot);
	Cvar_ResetCurrentGroup();
	Cmd_AddCommand("menu_qwleague", Menu_QWLeague_f);
	Cmd_AddCommand("qwl_tab", Menu_QWLeague_Tab_f);
	Cmd_AddCommand("qwl_mock", Menu_QWLeague_Mock_f);
	Cmd_AddCommand("qwl_debug", Menu_QWLeague_Debug_f);
}

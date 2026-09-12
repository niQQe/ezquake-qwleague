/*
QWLeague start screen.

Drawn on a virtual canvas 720 units tall (width follows the aspect ratio) and
scaled to the menu projection, so the layout is identical at every resolution.
Colours mirror the web app's tokens (frontend/src/app.css) so the client and
the site read as one product.

MOCK: player, ladder, friends, shop and queue outcomes are static tables and
timers in this file. The brain hookup replaces the qwl_mock_* tables, nothing
else.
*/

#include "quakedef.h"
#include "menu.h"
#include "menu_qwleague.h"
#include "qsound.h"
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

#define COL_TIER_BRONZE   C(0xc1763d, 255)
#define COL_TIER_SILVER   C(0xc8cbd0, 255)
#define COL_TIER_GOLD     C(0xf5b400, 255)
#define COL_TIER_PLAT     C(0x58e5d4, 255)
#define COL_TIER_DIAMOND  C(0x5c8cff, 255)
#define COL_TIER_MASTER   C(0xa855f7, 255)
#define COL_TIER_GM       C(0xee1133, 255)

// ---------------------------------------------------------------------------
// mock data

typedef struct { const char *name; int pts; int rank; int queued; } qwl_mode_t;
static const qwl_mode_t qwl_mock_modes[] = {
	{ "Duel", 1834, 12, 9 },
	{ "2on2", 1710, 40, 4 },
	{ "4on4", 1655, 77, 12 },
};
#define QWL_MODES 3

typedef struct { const char *opp; const char *map; const char *score; int delta; } qwl_recent_t;
static const qwl_recent_t qwl_mock_recent[] = {
	{ "grim",     "dm6",      "2-1", +17 },
	{ "sassa",    "aerowalk", "2-0", +12 },
	{ "tempest",  "dm4",      "1-2", -14 },
	{ "milton",   "ztndm3",   "2-0",  +9 },
	{ "vortex",   "dm2",      "2-1", +21 },
};
#define QWL_RECENT 5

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

typedef struct { const char *name; const char *status; int kind; } qwl_friend_t; // kind 0 online 1 queue 2 match 3 spec
static const qwl_friend_t qwl_mock_friends[] = {
	{ "grim",    "in queue  -  duel",  1 },
	{ "sassa",   "in match  -  dm4",   2 },
	{ "milton",  "spectating",         3 },
	{ "zeal",    "online",             0 },
	{ "pyre",    "online",             0 },
};
#define QWL_FRIENDS 5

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

static const char *qwl_mock_maps[] = { "dm2", "dm4", "dm6", "aerowalk", "ztndm3", "bravado" };
#define QWL_MAPS 6

// ---------------------------------------------------------------------------
// state

typedef enum { TAB_PLAY, TAB_LADDER, TAB_SHOP, TAB_PROFILE, TAB_COUNT } qwl_tab_t;
static const char *qwl_tab_name[TAB_COUNT] = { "PLAY", "LADDER", "SHOP", "PROFILE" };

typedef enum { Q_IDLE, Q_SEARCHING, Q_FOUND, Q_READY, Q_CONNECTING } qwl_qstate_t;

static qwl_tab_t    tab = TAB_PLAY;
static int          mode_sel = 0;
static qwl_qstate_t qstate = Q_IDLE;
static double       qstamp = 0;         // when the current queue state began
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

// clickable regions, rebuilt every frame
typedef enum {
	HIT_NONE = 0,
	HIT_TAB0, HIT_TAB1, HIT_TAB2, HIT_TAB3,
	HIT_MODE0, HIT_MODE1, HIT_MODE2,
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

static void Fill(float x, float y, float w, float h, color_t c)
{
	Draw_AlphaFillRGB(x * S, y * S, w * S, h * S, c);
}

static void Rect(float x, float y, float w, float h, float thick, color_t c)
{
	Draw_AlphaRectangleRGB(x * S, y * S, w * S, h * S, max(1.0f, thick * S), false, c);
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

// Text is drawn from our own charset image (textures/charsets/qwleague.png, a
// 16x16 grid of IBM Plex Sans glyphs) with a baked advance table, one cell per
// character. That keeps it proportional and crisp on every renderer without
// depending on the engine's FreeType path. px = em size in canvas units.
static float GlyphAdvance(unsigned char ch, float px)
{
	if (ch < 32 || ch > 126) {
		ch = '?';
	}
	return qwl_font_adv[ch - 32] * px;
}

static float TextWidth(float px, const char *str)
{
	float w = 0;
	for (; *str; str++) {
		w += GlyphAdvance((unsigned char)*str, px);
	}
	return w;
}

static void Text(float x, float y, float px, const char *str, color_t c, text_alignment_t align, float right_x)
{
	clrinfo_t clr;
	float cell = px * QWL_FONT_CELL / QWL_FONT_EM; // canvas units per charset cell
	float scale = cell * S / 8.0f;                 // engine draws a cell as 8 * scale units
	float pad = QWL_FONT_PAD / QWL_FONT_CELL * cell;
	char one[2] = { 0, 0 };

	clr.c = c;
	clr.i = 0;
	if (align == text_align_center) {
		x = x + ((right_x - x) - TextWidth(px, str)) / 2;
	}
	else if (align == text_align_right) {
		x = right_x - TextWidth(px, str);
	}
	for (; *str; str++) {
		unsigned char ch = (unsigned char)*str;
		one[0] = (ch < 32 || ch > 126) ? '?' : (char)ch;
		if (one[0] != ' ') {
			Draw_SColoredAlphaString((x - pad) * S, y * S, one, &clr, 1, 0, scale, 1.0f, false);
		}
		x += GlyphAdvance(ch, px);
	}
}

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
// drawing — header / footer

static void Draw_Header(void)
{
	int i;
	float x;

	// wordmark
	Text(40, 16, 30, "QW", COL_ACCENT, text_align_left, 0);
	Text(40 + TextWidth(30, "QW") + 2, 16, 30, "LEAGUE", COL_FG, text_align_left, 0);

	// tabs
	x = 260;
	for (i = 0; i < TAB_COUNT; i++) {
		float w = TextWidth(15, qwl_tab_name[i]);
		qbool active = (i == (int)tab);
		Text(x, 26, 15, qwl_tab_name[i], active ? COL_FG : (hover == HIT_TAB0 + i ? COL_FG : COL_FG_DIM),
		     text_align_left, 0);
		if (active) {
			Fill(x, 62, w, 2, COL_ACCENT);
		}
		Region(HIT_TAB0 + i, x - 12, 10, w + 24, 54);
		x += w + 40;
	}

	// account: runes balance, +, avatar, name
	{
		float rx = CW - 40;
		Text(rx - 10 - TextWidth(15, "niQQe"), 26, 15, "niQQe", COL_FG, text_align_left, 0);
		CircleFill(rx - 24 - TextWidth(15, "niQQe") - 10 - 12, 32, 12, COL_SURFACE_HI);
		CircleLine(rx - 24 - TextWidth(15, "niQQe") - 10 - 12, 32, 12, 1.5, COL_GOLD);
		rx = rx - 24 - TextWidth(15, "niQQe") - 10 - 12 - 12 - 28;
		Text(rx - TextWidth(16, "+"), 25, 16, "+", COL_ACCENT, text_align_left, 0);
		rx -= TextWidth(16, "+") + 10;
		Text(rx - TextWidth(16, FmtPts(12450)), 25, 16, FmtPts(12450), COL_GOLD, text_align_left, 0);
		rx -= TextWidth(16, FmtPts(12450)) + 6;
		Text(rx - TextWidth(11, "RUNES"), 29, 11, "RUNES", COL_FG_DIM, text_align_left, 0);
	}

	HLine(40, 64, CW - 80, COL_BORDER);
}

static void Draw_Footer(void)
{
	HLine(40, 684, CW - 80, COL_BORDER);
	if (tab == TAB_PLAY) {
		Text(40, 696, 12, "ENTER  find match      1 2 3  mode      TAB  page      ESC  console", COL_FG_DIM, text_align_left, 0);
	}
	else {
		Text(40, 696, 12, "TAB  page      ESC  console", COL_FG_DIM, text_align_left, 0);
	}
	Text(0, 696, 12, "QWLeague client  -  mock data  -  not connected", COL_FG_FAINT, text_align_right, CW - 40);
}

// ---------------------------------------------------------------------------
// drawing — PLAY

static void Draw_PlayerCard(float x, float w)
{
	int i;
	float y;

	// avatar with the owned frame ring
	CircleFill(x + 44, 136, 40, COL_SURFACE_HI);
	CircleLine(x + 44, 136, 42, 3, COL_GOLD);
	Text(x + 44 - TextWidth(22, "nQ") / 2, 124, 22, "nQ", COL_FG, text_align_left, 0);

	Text(x + 104, 106, 30, "niQQe", COL_FG, text_align_left, 0);
	Text(x + 104, 146, 14, "Wyrm", COL_GOLD, text_align_left, 0);
	Text(x + 104 + TextWidth(14, "Wyrm"), 146, 14, "  -  ", COL_FG_FAINT, text_align_left, 0);
	Text(x + 104 + TextWidth(14, "Wyrm  -  "), 146, 14, "Diamond II", COL_TIER_DIAMOND, text_align_left, 0);

	// headline numbers for the selected mode
	{
		const qwl_mode_t *m = &qwl_mock_modes[mode_sel];
		Text(x, 196, 34, va("%d", m->pts), COL_FG, text_align_left, 0);
		Text(x + TextWidth(34, va("%d", m->pts)) + 6, 214, 13, "pts", COL_FG_DIM, text_align_left, 0);
		Text(x + 150, 196, 34, va("#%d", m->rank), COL_ACCENT, text_align_left, 0);
		Text(x + 150 + TextWidth(34, va("#%d", m->rank)) + 6, 214, 13, "Europe", COL_FG_DIM, text_align_left, 0);
	}

	y = 248;
	Text(x, y, 14, "212", COL_FG, text_align_left, 0);
	Text(x + TextWidth(14, "212 "), y, 14, "W", COL_FG_DIM, text_align_left, 0);
	Text(x + 50, y, 14, "143", COL_FG, text_align_left, 0);
	Text(x + 50 + TextWidth(14, "143 "), y, 14, "L", COL_FG_DIM, text_align_left, 0);
	Text(x + 100, y, 14, "59.7%", COL_FG, text_align_left, 0);
	Text(x + 160, y, 14, "4 win streak", COL_WIN, text_align_left, 0);

	HLine(x, 286, w, COL_BORDER);

	Text(x, 302, 12, "RECENT", COL_FG_DIM, text_align_left, 0);
	y = 326;
	for (i = 0; i < QWL_RECENT; i++) {
		const qwl_recent_t *r = &qwl_mock_recent[i];
		qbool won = r->delta > 0;
		Text(x, y, 15, r->opp, COL_FG, text_align_left, 0);
		Text(x + 150, y + 1, 13, r->map, COL_FG_DIM, text_align_left, 0);
		Text(x, y, 15, r->score, won ? COL_WIN : COL_LOSS, text_align_right, x + w - 60);
		Text(x, y, 15, FmtDelta(r->delta), won ? COL_WIN : COL_LOSS, text_align_right, x + w);
		y += 34;
	}
	HLine(x, y - 8, w, COL_BORDER);
	Text(x, y + 4, 12, "all matches", COL_FG_DIM, text_align_left, 0);
}

static void Draw_ModeTiles(float x, float y, float total_w)
{
	int i;
	float gap = 16, tw = (total_w - gap * (QWL_MODES - 1)) / QWL_MODES, th = 130;

	for (i = 0; i < QWL_MODES; i++) {
		const qwl_mode_t *m = &qwl_mock_modes[i];
		float tx = x + i * (tw + gap);
		qbool sel = (i == mode_sel);
		qbool hov = (hover == HIT_MODE0 + i);

		Fill(tx, y, tw, th, sel ? COL_SURFACE_HI : COL_SURFACE);
		if (sel) {
			Rect(tx, y, tw, th, 2, COL_ACCENT);
		}
		else if (hov) {
			Rect(tx, y, tw, th, 1, COL_BORDER_STRONG);
		}
		Text(tx + 16, y + 16, 20, m->name, sel ? COL_FG : COL_FG_DIM, text_align_left, 0);
		Text(tx + 16, y + 52, 15, va("%d", m->pts), COL_FG, text_align_left, 0);
		Text(tx + 16 + TextWidth(15, va("%d ", m->pts)), y + 53, 12, "pts", COL_FG_DIM, text_align_left, 0);
		Text(tx + 16, y + 74, 15, va("#%d", m->rank), sel ? COL_ACCENT : COL_FG_DIM, text_align_left, 0);
		Text(tx + 16, y + 104, 12, va("%d in queue", m->queued), COL_FG_DIM, text_align_left, 0);
		Region(HIT_MODE0 + i, tx, y, tw, th);
	}
}

static void Draw_QueuePanel(float x, float y, float w)
{
	double el = curtime - qstamp;
	float bh = 56;
	qbool hov = (hover == HIT_PRIMARY);
	const qwl_mode_t *m = &qwl_mock_modes[mode_sel];

	switch (qstate) {
		case Q_IDLE:
			Fill(x, y, w, bh, hov ? COL_ACCENT_HOT : COL_ACCENT);
			Text(x, y + 18, 20, "FIND MATCH", COL_WHITE, text_align_center, x + w);
			Text(x, y + bh + 14, 12, va("estimated wait ~1:30   -   opponents around %d - %d pts", m->pts - 60, m->pts + 60),
			     COL_FG_DIM, text_align_left, 0);
			Region(HIT_PRIMARY, x, y, w, bh);
			break;

		case Q_SEARCHING: {
			float pulse = 0.55f + 0.45f * (float)sin(curtime * 3.0);
			Fill(x, y, w, bh, COL_SURFACE);
			Rect(x, y, w, bh, 2, RGBA_TO_COLOR(0xff, 0x3b, 0x1f, (byte)(120 + 135 * pulse)));
			Text(x, y + 18, 20, va("SEARCHING   %s", FmtClock(el)), COL_FG, text_align_center, x + w);
			Text(x, y + bh + 14, 12, va("%s  -  %d players in queue  -  click to cancel", m->name, m->queued + 1),
			     COL_FG_DIM, text_align_left, 0);
			Region(HIT_PRIMARY, x, y, w, bh);
			break;
		}

		case Q_FOUND: {
			float left = (float)(MOCK_READY_SECS - el);
			Fill(x, y, w, bh + 70, COL_SURFACE);
			Fill(x, y, 3, bh + 70, COL_WIN);
			Text(x + 20, y + 12, 12, "MATCH FOUND", COL_WIN, text_align_left, 0);
			Text(x + 20, y + 30, 22, "niQQe", COL_FG, text_align_left, 0);
			Text(x + 20 + TextWidth(22, "niQQe") + 12, y + 35, 14, "vs", COL_FG_DIM, text_align_left, 0);
			Text(x + 20 + TextWidth(22, "niQQe") + 12 + TextWidth(14, "vs") + 12, y + 30, 22, "grim", COL_FG, text_align_left, 0);
			Text(x + 20, y + 62, 13, "1902 pts  -  #8  -  you have met 4 times, 2 - 2", COL_FG_DIM, text_align_left, 0);
			// ready button + countdown
			Fill(x + w - 180, y + 84, 160, 34, hov ? COL_ACCENT_HOT : COL_ACCENT);
			Text(x + w - 180, y + 93, 15, "READY", COL_WHITE, text_align_center, x + w - 20);
			Text(x + 20, y + 94, 14, va("ready in %d", (int)left), left < 10 ? COL_LOSS : COL_FG_DIM, text_align_left, 0);
			Fill(x + 20, y + 116, w - 220, 2, COL_BORDER);
			Fill(x + 20, y + 116, (w - 220) * (left / (float)MOCK_READY_SECS), 2, COL_WIN);
			Region(HIT_PRIMARY, x + w - 180, y + 84, 160, 34);
			break;
		}

		case Q_READY:
			Fill(x, y, w, bh, COL_SURFACE);
			Rect(x, y, w, bh, 1, COL_BORDER_STRONG);
			Text(x, y + 18, 18, "waiting for grim ...", COL_FG_DIM, text_align_center, x + w);
			break;

		case Q_CONNECTING:
			Fill(x, y, w, bh, COL_SURFACE);
			Rect(x, y, w, bh, 1, COL_WIN);
			Text(x, y + 18, 18, "connecting  -  Berlin #2  -  dm6", COL_WIN, text_align_center, x + w);
			Text(x, y + bh + 14, 12, "map vote happens on the server  -  2 picks, 2 bans each", COL_FG_DIM, text_align_left, 0);
			break;
	}
}

static void Draw_PlayCentre(float x, float w)
{
	int i;
	float y, mx;

	Text(x, 96, 24, "Find a match", COL_FG, text_align_left, 0);
	Text(x, 130, 13, "Europe   -   matched on ping   -   Berlin 14 ms   -   Stockholm 22 ms", COL_FG_DIM, text_align_left, 0);

	Draw_ModeTiles(x, 160, w);
	Draw_QueuePanel(x, 316, w);

	// map pool
	y = 470;
	Text(x, y, 12, "MAP POOL", COL_FG_DIM, text_align_left, 0);
	mx = x;
	for (i = 0; i < QWL_MAPS; i++) {
		Text(mx, y + 20, 14, qwl_mock_maps[i], COL_FG, text_align_left, 0);
		mx += TextWidth(14, qwl_mock_maps[i]) + 22;
	}

	HLine(x, 522, w, COL_BORDER);

	// season + next reward
	Text(x, 538, 12, "SEASON 1", COL_FG_DIM, text_align_left, 0);
	Text(x, 538, 12, "ends in 23 days", COL_FG_DIM, text_align_right, x + w);
	Text(x, 560, 14, "Next reward", COL_FG, text_align_left, 0);
	Text(x + TextWidth(14, "Next reward") + 10, 560, 14, "Ember frame", COL_GOLD, text_align_left, 0);
	Text(x, 560, 14, "1834 / 1850", COL_FG_DIM, text_align_right, x + w);
	Fill(x, 584, w, 3, COL_BORDER);
	Fill(x, 584, w * (1834.0f / 1850.0f), 3, COL_ACCENT);

	// smackdown teaser — the in-game platform hook
	Text(x, 612, 12, "IN GAME", COL_FG_DIM, text_align_left, 0);
	Text(x, 632, 14, "bind mouse4 \"cmd mark\"", COL_FG, text_align_left, 0);
	Text(x, 652, 13, "mark your opponent, kill them while marked and both of you hear your Chthon sound", COL_FG_DIM, text_align_left, 0);
}

static void Draw_LadderSide(float x, float w)
{
	int i;
	float y = 118;

	Text(x, 96, 12, "LADDER   -   EUROPE   -   DUEL", COL_FG_DIM, text_align_left, 0);
	for (i = 0; i < QWL_LADDER && y < 400; i++) {
		const qwl_ladder_t *l = &qwl_mock_ladder[i];
		qbool me = (l->rank == QWL_ME_RANK);
		if (i == 8) {
			// gap between the top and where you sit
			Text(x + 8, y + 2, 13, "---", COL_FG_FAINT, text_align_left, 0);
			y += 22;
			i = QWL_ME_RANK - 2;
			continue;
		}
		if (me) {
			Fill(x - 8, y - 5, w + 16, 26, COL_SURFACE_HI);
			Fill(x - 8, y - 5, 2, 26, COL_ACCENT);
		}
		Text(x, y, 13, va("%d", l->rank), COL_FG_DIM, text_align_right, x + 24);
		Text(x + 40, y - 1, 15, l->name, me ? COL_FG : COL_FG, text_align_left, 0);
		Text(x, y, 14, va("%d", l->pts), COL_FG, text_align_right, x + w - 44);
		Text(x, y + 1, 12, FmtDelta(l->delta), l->delta > 0 ? COL_WIN : l->delta < 0 ? COL_LOSS : COL_FG_FAINT,
		     text_align_right, x + w);
		y += 28;
	}

	HLine(x, y + 6, w, COL_BORDER);

	y += 22;
	Text(x, y, 12, "ONLINE", COL_FG_DIM, text_align_left, 0);
	Text(x, y, 12, "5 of 23", COL_FG_FAINT, text_align_right, x + w);
	y += 24;
	for (i = 0; i < QWL_FRIENDS; i++) {
		const qwl_friend_t *f = &qwl_mock_friends[i];
		color_t dot = f->kind == 1 ? COL_ACCENT : f->kind == 2 ? COL_GOLD : f->kind == 3 ? COL_TIER_DIAMOND : COL_WIN;
		CircleFill(x + 5, y + 8, 3.5, dot);
		Text(x + 18, y, 14, f->name, COL_FG, text_align_left, 0);
		Text(x, y + 1, 12, f->status, COL_FG_DIM, text_align_right, x + w);
		y += 28;
	}
}

static void Draw_Play(void)
{
	float left_w = 340, right_w = 320, gap = 48;
	float centre_x = 40 + left_w + gap;
	float centre_w = CW - 40 - right_w - gap - centre_x;

	Draw_PlayerCard(40, left_w);
	Draw_PlayCentre(centre_x, centre_w);
	Draw_LadderSide(CW - 40 - right_w, right_w);
}

// ---------------------------------------------------------------------------
// drawing — LADDER / SHOP / PROFILE

static void Draw_Ladder(void)
{
	int i, col;
	float col_w = (CW - 80 - 60) / 2;

	Text(40, 92, 24, "Ladder", COL_FG, text_align_left, 0);
	Text(40, 126, 13, "Europe   -   Duel   -   season 1   -   1 340 ranked players", COL_FG_DIM, text_align_left, 0);
	Text(0, 100, 13, "updated 2 min ago", COL_FG_FAINT, text_align_right, CW - 40);

	for (col = 0; col < 2; col++) {
		float x = 40 + col * (col_w + 60);
		float y = 170;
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
				Fill(x - 10, y - 7, col_w + 20, 32, COL_SURFACE_HI);
				Fill(x - 10, y - 7, 2, 32, COL_ACCENT);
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

	Text(40, 92, 24, "Shop", COL_FG, text_align_left, 0);
	Text(40, 126, 13, "frames, covers, entrance and smackdown sounds, warmup modifiers   -   paid in runes", COL_FG_DIM, text_align_left, 0);
	Text(0, 96, 16, FmtPts(12450), COL_GOLD, text_align_right, CW - 40 - TextWidth(11, "RUNES") - 8);
	Text(0, 100, 11, "RUNES", COL_FG_DIM, text_align_right, CW - 40);

	for (i = 0; i < QWL_SHOP; i++) {
		const qwl_shop_t *s = &qwl_mock_shop[i];
		float x = 40 + (i % (int)cols) * (tw + gap);
		float y = 170 + (i / (int)cols) * (th + gap);
		qbool hov = (hover == HIT_SHOP0 + i);
		color_t rc = RarityColor(s->rarity);

		Fill(x, y, tw, th, hov ? COL_SURFACE_HI : COL_SURFACE);
		Fill(x, y, tw, 3, rc);
		// art stand-in: a ring for frames, a bar for covers, a wave for sounds
		if (!strcmp(s->kind, "frame")) {
			CircleFill(x + tw / 2, y + 70, 34, COL_BG);
			CircleLine(x + tw / 2, y + 70, 36, 3, rc);
		}
		else if (!strcmp(s->kind, "cover")) {
			Fill(x + 30, y + 40, tw - 60, 60, COL_BG);
			Fill(x + 30, y + 40, tw - 60, 3, rc);
		}
		else {
			int k;
			for (k = 0; k < 9; k++) {
				float h = 10 + 26 * (float)fabs(sin(k * 0.9 + curtime * 2.0));
				Fill(x + tw / 2 - 40 + k * 10, y + 70 - h / 2, 5, h, rc);
			}
		}
		Text(x + 16, y + 116, 16, s->name, COL_FG, text_align_left, 0);
		Text(x + 16, y + 138, 12, va("%s  -  %s", qwl_rarity_name[s->rarity], s->kind), COL_FG_DIM, text_align_left, 0);
		if (s->owned) {
			Text(x, y + 118, 12, "owned", COL_WIN, text_align_right, x + tw - 16);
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

	CircleFill(x + 56, 150, 52, COL_SURFACE_HI);
	CircleLine(x + 56, 150, 55, 4, COL_GOLD);
	Text(x + 56 - TextWidth(28, "nQ") / 2, 134, 28, "nQ", COL_FG, text_align_left, 0);
	Text(x + 136, 104, 34, "niQQe", COL_FG, text_align_left, 0);
	Text(x + 136, 148, 15, "Wyrm", COL_GOLD, text_align_left, 0);
	Text(x + 136 + TextWidth(15, "Wyrm  -  "), 148, 15, "Diamond II", COL_TIER_DIAMOND, text_align_left, 0);
	Text(x + 136 + TextWidth(15, "Wyrm  -  Diamond II  -  "), 148, 15, "Clan .zero", COL_FG_DIM, text_align_left, 0);
	Text(x + 136, 176, 13, "playing since 1998   -   member since season 0   -   Stockholm", COL_FG_DIM, text_align_left, 0);

	HLine(40, 220, CW - 80, COL_BORDER);

	// per-mode strip
	for (i = 0; i < QWL_MODES; i++) {
		const qwl_mode_t *m = &qwl_mock_modes[i];
		float mx = 40 + i * 300;
		Text(mx, 238, 12, m->name, COL_FG_DIM, text_align_left, 0);
		Text(mx, 256, 30, va("%d", m->pts), COL_FG, text_align_left, 0);
		Text(mx + TextWidth(30, va("%d", m->pts)) + 8, 268, 14, va("#%d", m->rank), COL_ACCENT, text_align_left, 0);
		Text(mx, 296, 13, va("%d W   %d L   -   %d%%", 212 - i * 60, 143 - i * 40, 60 - i * 3), COL_FG_DIM, text_align_left, 0);
	}

	// career numbers
	{
		float cx = CW - 40 - 300;
		Text(cx, 238, 12, "CAREER", COL_FG_DIM, text_align_left, 0);
		Text(cx, 258, 14, "frags", COL_FG_DIM, text_align_left, 0);        Text(cx, 258, 14, "41 208", COL_FG, text_align_right, cx + 300);
		Text(cx, 280, 14, "rl direct hits", COL_FG_DIM, text_align_left, 0); Text(cx, 280, 14, "38.4%", COL_FG, text_align_right, cx + 300);
		Text(cx, 302, 14, "smackdowns", COL_FG_DIM, text_align_left, 0);   Text(cx, 302, 14, "37  -  71%", COL_FG, text_align_right, cx + 300);
	}

	HLine(40, 330, CW - 80, COL_BORDER);

	Text(40, 346, 12, "ACHIEVEMENTS", COL_FG_DIM, text_align_left, 0);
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
	Text(40, 546, 12, "EQUIPPED", COL_FG_DIM, text_align_left, 0);
	Text(40, 566, 14, "frame", COL_FG_DIM, text_align_left, 0);           Text(170, 566, 14, "Gilt", COL_GOLD, text_align_left, 0);
	Text(40, 588, 14, "entrance", COL_FG_DIM, text_align_left, 0);        Text(170, 588, 14, "Thunder", COL_FG, text_align_left, 0);
	Text(40, 610, 14, "smackdown", COL_FG_DIM, text_align_left, 0);       Text(170, 610, 14, "Chthon roar", COL_FG, text_align_left, 0);
	Text(40, 632, 14, "warmup", COL_FG_DIM, text_align_left, 0);          Text(170, 632, 14, "Low grav", COL_FG, text_align_left, 0);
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
	S = menuheight / 720.0f;
	CW = menuwidth / S;
	region_count = 0;

	Queue_Think();

	// solid ground — paints over the console background M_Draw put down
	Draw_AlphaFillRGB(0, 0, menuwidth, menuheight, COL_BG);

	Draw_Header();
	switch (tab) {
		case TAB_PLAY:    Draw_Play(); break;
		case TAB_LADDER:  Draw_Ladder(); break;
		case TAB_SHOP:    Draw_Shop(); break;
		case TAB_PROFILE: Draw_Profile(); break;
		default: break;
	}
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
			case 270: tab = TAB_PLAY; Queue_Set(Q_FOUND); break;
			case 300: Cbuf_AddText("screenshot qwl_found.png\n"); break;
			case 330: Queue_Set(Q_SEARCHING); qstamp -= 5; break;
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
	else if (id >= HIT_MODE0 && id <= HIT_MODE2) {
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
		case '1': case '2': case '3':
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
	extern qbool Minimized, ActiveApp, scr_skipupdate, block_drawing, scr_disabled_for_loading, scr_initialized;
	Com_Printf("qwl: t=%.1f vid %dx%d menu %dx%d scaleMenu %s S %.3f CW %.1f font \"%s\" m_state %d key_dest %d\n",
	           cls.realtime, vid.width, vid.height, menuwidth, menuheight,
	           scr_scaleMenu.string, S, CW, qwl_font.string, (int)m_state, (int)key_dest);
	Com_Printf("qwl: minimized %d active %d skipupdate %d block %d disabled_loading %d scr_init %d\n",
	           (int)Minimized, (int)ActiveApp, (int)scr_skipupdate, (int)block_drawing,
	           (int)scr_disabled_for_loading, (int)scr_initialized);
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

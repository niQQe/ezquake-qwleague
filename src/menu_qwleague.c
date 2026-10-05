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

MOCK: ladder, friends, shop and queue outcomes are static tables and timers in
this file. The brain hookup replaces the qwl_mock_* tables, nothing else. The
player's identity is already live: qwl_api.c reads the session the launcher
hands over and the top bar / profile / footer show who is signed in.
*/

#include "quakedef.h"
#include "menu.h"
#include "menu_qwleague.h"
#include "qsound.h"
#include "r_texture.h"
#include "menu_qwleague_font.h"
#include "qwl_api.h"
#include "qwl_ui.h"
#include "qwl_host.h"
#include "Ctrl_EditBox.h"
#include "settings.h"
#include "settings_page.h"
#include "help.h"
#include "qwl_catalog.h"
#include <ctype.h>

extern int menuwidth, menuheight;

// ---------------------------------------------------------------------------
// cvars live in the exe (qwl_host.c) so this file can be reloaded live.
// qwl_font: a charset image (textures/charsets/<name>.png) switched to the
// first time the screen opens; it replaces the console font too, by design.
// qwl_autoshot is frame-driven so it runs inside the render loop regardless
// of how the config buffer is flushed.

static int autoshot_frame = 0;

// ---------------------------------------------------------------------------
// palette — frontend/src/app.css

// Colours come from qwl_ui.h (generated from the web app's tokens); these are
// the few the older pages still name directly.
#define C(hex, a) QWL_RGB(hex, a)
#define COL_SURFACE_HI    QWL_RGB(0x1b1b22, 255)
#define COL_TIER_SILVER   QWL_RGB(QWL_HEX_TIER_SILVER, 255)
#define COL_TIER_PLAT     QWL_RGB(QWL_HEX_TIER_PLATINUM, 255)
#define COL_TIER_DIAMOND  QWL_RGB(QWL_HEX_TIER_DIAMOND, 255)
#define COL_TIER_MASTER   QWL_RGB(QWL_HEX_TIER_MASTER, 255)

// ---------------------------------------------------------------------------
// mock data

// Mirrors GAME_MODES in frontend/src/lib/tokens/modes.ts; art = gfx/qwl/tile-*.png
typedef struct {
	const char *id, *label, *desc, *art;
	int team_size;
	qbool arranged;
	int pts, rank, queued;
} qwl_mode_t;
static const qwl_mode_t qwl_mock_modes[] = {
	{ "1on1",   "1on1",      "The classic duel - Bo3",                 "tile-1on1",   1, false, 1834, 12, 0 },
	{ "aim",    "Aim",       "dmm4 duel - 3-minute maps - Bo3",        "tile-aim",    1, false, 1790, 21, 0 },
	{ "2on2",   "2on2",      "Auto-filled duos - Bo3",                 "tile-2on2",   2, false, 1710, 40, 0 },
	{ "4on4",   "4on4",      "Auto-filled teams - Bo3",                "tile-4on4",   4, false, 1655, 77, 0 },
	{ "4on4x",  "4on4 X",    "Auto-filled teams - custom maps - Bo3",  "tile-4on4x",  4, false, 1640, 80, 0 },
	{ "2on2at", "2on2 Team", "Arranged team duos - Bo3",               "tile-2on2at", 2, true,  1690, 31, 0 },
	{ "4on4at", "4on4 Team", "Arranged team warfare - Bo3",            "tile-4on4at", 4, true,  1702, 18, 0 },
};
#define QWL_MODES 7

typedef struct { int rank; const char *name; int pts; int delta; } qwl_mock_lrow_t;
static const qwl_mock_lrow_t qwl_mock_ladder[] = {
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



// ---------------------------------------------------------------------------
// state

// TAB_SETTINGS is the cog's page, outside the TAB cycle.
typedef enum { TAB_PLAY, TAB_LADDER, TAB_SHOP, TAB_PROFILE, TAB_HOME, TAB_CLANS, TAB_CLIPS, TAB_SETTINGS, TAB_MATCH, TAB_TOURN, TAB_COUNT } qwl_tab_t;
static const char *qwl_tab_name[TAB_COUNT] = { "PLAY", "LADDER", "SHOP", "PROFILE", "HOME", "CLANS", "CLIPS", "SETTINGS", "MATCH", "TOURNAMENTS" };

typedef enum { Q_IDLE, Q_SEARCHING, Q_FOUND, Q_READY, Q_CONNECTING } qwl_qstate_t;

static qwl_tab_t    tab = TAB_HOME;     // the client opens on the landing page
static int          clan_view;              // clans page: 0 directory, 1 a clan (drawing — CLANS)
static int          mode_sel = 0;
static qbool        premade = false;        // solo grid vs arranged-team grid
static float        mode_anim[QWL_MODES];   // 0..1, eased selection weight per card
static float        hover_anim[QWL_MODES];  // 0..1, eased hover weight per card
static qwl_qstate_t qstate = Q_IDLE;
static double       qstamp = 0;             // when the current queue state began
static double       last_frame = 0;
static qbool        font_tried = false;

// Players' looks as the screen has met them (ladder rows, rosters, reports):
// a profile opens dressed in these while its own data is on the way, never
// in the defaults first.
#define SEEDS 128
static struct { char name[40], avatar[32], cover[32], frame[32]; } seeds[SEEDS];
static int seed_next;

static int Seed_Find(const char *name)
{
	int i;
	for (i = 0; i < SEEDS; i++) if (seeds[i].name[0] && !strcasecmp(seeds[i].name, name)) return i;
	return -1;
}

// NULL keeps what's known (a report knows avatar and frame, not the cover).
static void Seed_Player(const char *name, const char *avatar, const char *cover, const char *frame)
{
	int i;
	if (!name || !name[0]) return;
	if ((i = Seed_Find(name)) < 0) {
		i = seed_next;
		seed_next = (seed_next + 1) % SEEDS;
		memset(&seeds[i], 0, sizeof(seeds[i]));
		strlcpy(seeds[i].name, name, sizeof(seeds[i].name));
	}
	if (avatar) strlcpy(seeds[i].avatar, avatar, sizeof(seeds[i].avatar));
	if (cover) strlcpy(seeds[i].cover, cover, sizeof(seeds[i].cover));
	if (frame) strlcpy(seeds[i].frame, frame, sizeof(seeds[i].frame));
}

// Mock queue pacing (seconds)
#define MOCK_SEARCH_SECS   8.0
#define MOCK_READY_SECS   30.0
#define MOCK_OPP_WAIT      2.5
#define MOCK_CONNECT_SECS  3.0

// ---------------------------------------------------------------------------
// hit ids (qwl_ui regions)

typedef enum {
	HIT_NONE = 0,
	HIT_TAB0, HIT_TAB1, HIT_TAB2, HIT_TAB3, HIT_TAB4, HIT_TAB5, HIT_TAB6, HIT_TAB7, HIT_TAB8, HIT_TAB9,
	HIT_PROMO0, HIT_PROMO1, HIT_PROMO2, HIT_PROMO3, HIT_PROMO4, HIT_PROMO5,
	HIT_CTA_SHOP, HIT_CTA_PLAY, HIT_SHOP_ALL,
	HIT_SHOPTILE0, HIT_SHOPTILE1, HIT_SHOPTILE2, HIT_SHOPTILE3,
	HIT_UPC_ALL, HIT_UPC_T0, HIT_UPC_T1, HIT_UPC_M0, HIT_UPC_M1, HIT_UPC_M2, HIT_UPC_M3, HIT_UPC_M4, HIT_UPC_M5, HIT_UPC_M6,
	HIT_MODE0, HIT_MODE1, HIT_MODE2, HIT_MODE3, HIT_MODE4, HIT_MODE5, // grid slots
	HIT_PRIMARY,       // find match / cancel / ready
	HIT_SOLO, HIT_PREMADE, HIT_MAPS, HIT_SERVER,
	HIT_BELL, HIT_FRIENDS, HIT_SETTINGS, HIT_HOME,
	HIT_LOGIN_GOOGLE, HIT_LOGIN_DISCORD, HIT_LOGIN_EMAIL, HIT_LOGIN_PASS,
	HIT_LOGIN_SUBMIT, HIT_LOGIN_CANCEL,
	HIT_LOGOUT,        // profile page
	HIT_LMODE0, HIT_LMODE6 = HIT_LMODE0 + 6,   // ladder mode tabs
	HIT_LROW0, HIT_LROW_LAST = HIT_LROW0 + 23, // ladder rows on screen
	HIT_LPOD0, HIT_LPOD1, HIT_LPOD2, HIT_LSTATS, HIT_LPLAY,
	HIT_PMODE0, HIT_PMODE6 = HIT_PMODE0 + 6,     // profile mode chips
	HIT_PTAB0, HIT_PTAB6 = HIT_PTAB0 + 6,       // profile section tabs
	HIT_PMATCH0, HIT_PMATCH_LAST = HIT_PMATCH0 + 49, // match rows
	HIT_POPP0, HIT_POPP_LAST = HIT_POPP0 + 49,       // their opponent's name
	HIT_PCUSTOM, HIT_PALL, HIT_PSEEALL, HIT_PSTATS, HIT_PBACK,
	HIT_SMODE0, HIT_SMODE7 = HIT_SMODE0 + 7,          // statistics: overall + modes
	HIT_STAB0, HIT_STAB6 = HIT_STAB0 + 6,          // settings categories
	HIT_SROW0, HIT_SROW_LAST = HIT_SROW0 + 47,     // settings rows on screen
	HIT_SDEC0, HIT_SDEC_LAST = HIT_SDEC0 + 47,     // their "previous" arrows
	HIT_SINC0, HIT_SINC_LAST = HIT_SINC0 + 47,     // "next" arrows, switches, RUN
	HIT_SSLIDE0, HIT_SSLIDE_LAST = HIT_SSLIDE0 + 47, // slider tracks
	HIT_SADV, HIT_SBACK, HIT_SRESET,
	HIT_SHTAB0, HIT_SHTAB4 = HIT_SHTAB0 + 4,          // shop categories
	HIT_SHITEM0, HIT_SHITEM_LAST = HIT_SHITEM0 + 119, // shop tiles on screen
	HIT_SHBUY, HIT_SHEQUIP, HIT_SHRUNES, HIT_SHHIDE,
	HIT_RESUME, HIT_DISCONNECT,   // footer, while in a game
	HIT_CLAN0, HIT_CLAN_LAST = HIT_CLAN0 + 39,          // clan cards on screen
	HIT_CMODE0, HIT_CMODE1, HIT_CMINE, HIT_CBACK,
	HIT_CREGION0, HIT_CREGION_LAST = HIT_CREGION0 + 16,
	HIT_CTAB0, HIT_CTAB4 = HIT_CTAB0 + 4,
	HIT_CMEMBER0, HIT_CMEMBER_LAST = HIT_CMEMBER0 + 11,
	HIT_CLIP0, HIT_CLIP_LAST = HIT_CLIP0 + 23,          // clip cards (play)
	HIT_CLIPOWN0, HIT_CLIPOWN_LAST = HIT_CLIPOWN0 + 23, // ... who cut it
	HIT_CLIPPOV0, HIT_CLIPPOV_LAST = HIT_CLIPPOV0 + 23, // ... whose eyes
	HIT_CLPLAY, HIT_CLSORT0, HIT_CLSORT2 = HIT_CLSORT0 + 2,
	HIT_CLMODE0, HIT_CLMODE7 = HIT_CLMODE0 + 7, HIT_CLFIND,
	HIT_CLIPCANCEL, HIT_MODAL,
	HIT_MRNAME0, HIT_MRNAME_LAST = HIT_MRNAME0 + 63,   // match report: pressable names
	HIT_MRROW0, HIT_MRROW_LAST = HIT_MRROW0 + 63,
	HIT_MRWATCH0, HIT_MRWATCH4 = HIT_MRWATCH0 + 4, HIT_MRHUB0, HIT_MRHUB4 = HIT_MRHUB0 + 4,
	HIT_MRBACK, HIT_MRWEB,
	HIT_RP_TRACK, HIT_RP_BACK, HIT_RP_PLAY, HIT_RP_FWD, HIT_RP_POV, HIT_RP_PREV, HIT_RP_NEXT,   // replay controls
	HIT_RP_PLAYER0, HIT_RP_PLAYER_LAST = HIT_RP_PLAYER0 + 31,
	HIT_RP_SPEED0, HIT_RP_SPEED4 = HIT_RP_SPEED0 + 4, HIT_RP_AGAIN, HIT_RP_LEAVE, HIT_RP_HIDE, HIT_RP_SHOW,
	HIT_TO_FEAT, HIT_TO_STAGE, HIT_TO_FEATSTAND, HIT_TO_CARD0, HIT_TO_CARD_LAST = HIT_TO_CARD0 + 23,   // tournaments
	HIT_TO_LTAB0, HIT_TO_LTAB1, HIT_TO_REGION0, HIT_TO_REGION4 = HIT_TO_REGION0 + 4,
	HIT_TO_TAB0, HIT_TO_TAB4 = HIT_TO_TAB0 + 4, HIT_TO_DIV0, HIT_TO_DIV3 = HIT_TO_DIV0 + 3,
	HIT_TO_DIVCARD0, HIT_TO_DIVCARD3 = HIT_TO_DIVCARD0 + 3,
	HIT_TO_FIX0, HIT_TO_FIX_LAST = HIT_TO_FIX0 + 127, HIT_TO_NAME0, HIT_TO_NAME_LAST = HIT_TO_NAME0 + 63, HIT_TO_CRUMB,
	HIT_MAX
} qwl_hit_t;

// ---------------------------------------------------------------------------
// legacy draw API — the old call shapes (y = charset cell top, x/y/w/h args)
// on top of qwl_ui, for the screens not yet rebuilt on the framework:
// sign-in, ladder, shop, profile. New code uses UI_* directly.

#define hover (qwl_ui.hover)

static void Region(int id, float x, float y, float w, float h) { UI_Region(id, Rect(x, y, w, h)); }
static void Fill(float x, float y, float w, float h, color_t c) { UI_Fill(Rect(x, y, w, h), c); }
static void HLine(float x, float y, float w, color_t c) { UI_HLine(x, y, w, c); }
static void DrawPic(float x, float y, float w, float h, const char *name, float alpha) { UI_Pic(Rect(x, y, w, h), name, alpha); }
static void NineSlice(float x, float y, float w, float h, float r, const char *name, float alpha) { UI_NineSlice(Rect(x, y, w, h), r, name, alpha); }

static void TextF(qwl_font_t f, float x, float y, float px, float track, const char *str, color_t c,
                  text_alignment_t align, float right_x)
{
	qwl_text_t t = TS(f, px, track, c);
	float w = UI_TextWidth(t, str);
	if (align == text_align_center) x += ((right_x - x) - w) / 2;
	else if (align == text_align_right) x = right_x - w;
	UI_TextAt(x, y + (f == F_DISPLAY ? QWL_DISPLAY_CAP_TOP : QWL_FONT_CAP_TOP) * px, t, str);
}
static void Text(float x, float y, float px, const char *str, color_t c, text_alignment_t align, float right_x)
{
	TextF(F_BODY, x, y, px, 0, str, c, align, right_x);
}
static float TextWidth(float px, const char *str) { return UI_TextWidth(TBody(px, 0), str); }
static void Display(float x, float y, float px, float track, const char *str, color_t c, text_alignment_t align, float right_x)
{
	TextF(F_DISPLAY, x, y, px, track, str, c, align, right_x);
}
static float DisplayWidth(float px, float track, const char *str) { return UI_TextWidth(TS(F_DISPLAY, px, track, 0), str); }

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

// The signed-in player's name for the display font (all caps, as on the web).
static const char *MyName(void)
{
	static char name[64];
	qwl_me_t me = QWL_API_Me();
	int k;
	strlcpy(name, (me.state == QWL_ME_READY) ? me.username : "YOU", sizeof(name));
	for (k = 0; name[k]; k++) {
		name[k] = (char)toupper((unsigned char)name[k]);
	}
	return name;
}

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
// sign-in card — shown on PLAY while signed out (qwl_api.c does the work)

static CEditBox login_email, login_pass;
static int      login_focus = 0;      // 0 email, 1 password
static char     login_hint[128];      // local validation message

static void Login_Submit(void)
{
	if (QWL_API_Auth().state != QWL_AUTH_IDLE) {
		return;
	}
	if (!login_email.text[0] || !login_pass.text[0]) {
		strlcpy(login_hint, "enter your email and password", sizeof(login_hint));
		login_focus = login_email.text[0] ? 1 : 0;
		return;
	}
	login_hint[0] = '\0';
	QWL_API_Login(login_email.text, login_pass.text);
}

// Keys while the card is up. True = consumed.
static qbool Login_Key(int key, wchar unichar)
{
	qwl_auth_t a = QWL_API_Auth();

	if (key == K_ESCAPE) {
		return false;
	}
	if (a.state == QWL_AUTH_BROWSER) {
		if (key == K_BACKSPACE || key == K_ENTER) QWL_API_CancelOAuth();
		return true;
	}
	if (a.state != QWL_AUTH_IDLE) {
		return true;
	}
	switch (key) {
		case K_TAB:
		case K_UPARROW:
		case K_DOWNARROW:
			login_focus ^= 1;
			return true;
		case K_ENTER:
		case KP_ENTER:
			Login_Submit();
			return true;
		default:
			CEditBox_Key(login_focus ? &login_pass : &login_email, key, unichar);
			login_hint[0] = '\0';
			return true;
	}
}

static void Draw_Field(int id, float x, float y, float w, const char *label, CEditBox *e, qbool focused, qbool secret)
{
	char shown[MAX_EDITTEXT + 1];
	float h = 36, tx = x + 14;
	int i, len = (int)strlen(e->text);

	Display(x, y - 15, 10, 0.3f, label, COL_FG_DIM, text_align_left, 0);
	NineSlice(x, y, w, h, 10, "rr-surface-2", 1.0f);
	if (focused) NineSlice(x - 1, y - 1, w + 2, h + 2, 11, "rim-accent", 1.0f);
	if (secret) {
		for (i = 0; i < len; i++) shown[i] = '*';
		shown[len] = '\0';
	}
	else {
		strlcpy(shown, e->text, sizeof(shown));
	}
	Text(tx, y + 10, 14, shown, COL_FG, text_align_left, 0);
	if (focused && (((int)(curtime * 2)) & 1)) {
		char head[MAX_EDITTEXT + 1];
		strlcpy(head, shown, sizeof(head));
		head[min((int)e->pos, len)] = '\0';
		Fill(tx + TextWidth(14, head) + 1, y + 9, 1.5f, h - 18, COL_ACCENT);
	}
	Region(id, x, y, w, h);
}

#define LOGIN_W 420
#define LOGIN_H 322

static void Draw_LoginCard(float x, float y)
{
	float w = LOGIN_W, h = LOGIN_H;
	float ix = x + 28, iw = w - 56;
	qwl_auth_t a = QWL_API_Auth();
	qwl_me_t me = QWL_API_Me();
	const char *err = login_hint[0] ? login_hint : a.error;

	// a saved session that could not be checked: say so, let them sign in again
	if (!err[0] && me.state == QWL_ME_FAILED) {
		err = me.error;
	}

	NineSlice(x, y, w, h, 16, "rr-surface", 1.0f);

	if (a.state == QWL_AUTH_BROWSER) {
		const char *p = !strcmp(a.provider, "discord") ? "DISCORD" : "GOOGLE";
		Display(x, y + 76, 11, 0.3f, "OVER TO YOUR BROWSER", COL_ACCENT, text_align_center, x + w);
		Display(x, y + 94, 32, 0.02f, va("FINISH WITH %s.", p), COL_FG, text_align_center, x + w);
		Text(x, y + 146, 13, "Sign in in the browser tab that just opened.", COL_FG_DIM, text_align_center, x + w);
		Text(x, y + 166, 13, "You'll land back here automatically.", COL_FG_DIM, text_align_center, x + w);
		Display(ix, y + h - 59, 14, 0.1f, "CANCEL", hover == HIT_LOGIN_CANCEL ? COL_ACCENT : COL_FG, text_align_center, ix + iw);
		Region(HIT_LOGIN_CANCEL, ix, y + h - 70, iw, 40);
		return;
	}
	if (a.state == QWL_AUTH_BUSY || me.state == QWL_ME_LOADING) {
		Display(x, y + h / 2 - 12, 20, 0.1f, "SIGNING IN...", COL_FG_DIM, text_align_center, x + w);
		return;
	}

	Display(ix, y + 18, 10, 0.4f, "WELCOME BACK", COL_ACCENT, text_align_left, 0);
	Display(ix, y + 30, 34, 0.02f, "LOG", COL_FG, text_align_left, 0);
	Display(ix + DisplayWidth(34, 0.02f, "LOG") + 8, y + 30, 34, 0.02f, "IN.", COL_ACCENT, text_align_left, 0);

	// Google / Discord — brand buttons, as on the web
	{
		float bw = (iw - 12) / 2, by = y + 70, bh = 38, dx = ix + bw + 12;
		NineSlice(ix, by, bw, bh, 10, "rr-white", hover == HIT_LOGIN_GOOGLE ? 0.88f : 1.0f);
		Display(ix, by + 11, 13, 0.12f, "GOOGLE", COL_INK, text_align_center, ix + bw);
		Region(HIT_LOGIN_GOOGLE, ix, by, bw, bh);
		NineSlice(dx, by, bw, bh, 10, "rr-discord", hover == HIT_LOGIN_DISCORD ? 0.88f : 1.0f);
		Display(dx, by + 11, 13, 0.12f, "DISCORD", COL_WHITE, text_align_center, dx + bw);
		Region(HIT_LOGIN_DISCORD, dx, by, bw, bh);
	}
	// divider
	{
		float seg = (iw - 40) / 2;
		HLine(ix, y + 124, seg, COL_BORDER_STRONG);
		Display(x, y + 118, 9, 0.3f, "OR", COL_FG_FAINT, text_align_center, x + w);
		HLine(ix + iw - seg, y + 124, seg, COL_BORDER_STRONG);
	}

	Draw_Field(HIT_LOGIN_EMAIL, ix, y + 146, iw, "EMAIL", &login_email, login_focus == 0, false);
	Draw_Field(HIT_LOGIN_PASS,  ix, y + 204, iw, "PASSWORD", &login_pass, login_focus == 1, true);

	if (err && err[0]) {
		Text(ix, y + 246, 12, err, COL_LOSS, text_align_left, 0);
	}
	{
		float by = y + h - 54, bh = 40;
		NineSlice(ix, by, iw, bh, 10, hover == HIT_LOGIN_SUBMIT ? "rr-accent-hot" : "rr-accent", 1.0f);
		Display(ix, by + 11, 15, 0.12f, "LOG IN", COL_WHITE, text_align_center, ix + iw);
		Region(HIT_LOGIN_SUBMIT, ix, by, iw, bh);
	}
}

/*
Signed out (or still checking a saved session): the whole screen is the
sign-in — dimmed backdrop, the brand, the card, a footer. Nothing of the app
shows until /api/me has said who we are.
*/
static void Draw_SignInScreen(void)
{
	float cx = CW / 2;
	float top = (CH - (LOGIN_H + 158)) / 2 - 20; // brand block + card, centred
	float cy = top + 158;
	float pulse = 0.5f + 0.5f * (float)sin(curtime * 1.4);

	Fill(0, 0, CW, CH, RGBA_TO_COLOR(8, 8, 10, 200));
	// accent halo behind the card, as behind the web's login modal
	DrawPic(cx - 520, cy + LOGIN_H / 2 - 260, 1040, 520, "glow-accent", 0.28f + 0.1f * pulse);

	// brand
	DrawPic(cx - 30, top, 60, 54, "logo-symbol", 1.0f);
	{
		float qw = DisplayWidth(36, 0.03f, "QW"), lw = DisplayWidth(36, 0.03f, "LEAGUE");
		float bx = cx - (qw + 3 + lw) / 2;
		Display(bx, top + 64, 36, 0.03f, "QW", COL_ACCENT, text_align_left, 0);
		Display(bx + qw + 3, top + 64, 36, 0.03f, "LEAGUE", COL_FG, text_align_left, 0);
	}
	Display(0, top + 108, 10, 0.5f, "CLIENT", COL_FG_DIM, text_align_center, CW);

	Draw_LoginCard(cx - LOGIN_W / 2, cy);

	// footer
	HLine(0, CH - 36, CW, RGBA_TO_COLOR(0x2a, 0x2a, 0x33, 120));
	Text(40, CH - 24, 12, "ESC  console", COL_FG_DIM, text_align_left, 0);
	Text(0, CH - 24, 12, va("QWLeague client  -  %s", QWL_API_Host()), COL_FG_FAINT, text_align_right, CW - 40);
}

// ---------------------------------------------------------------------------
// drawing — PLAY (frontend /play)

typedef enum { TIER_BRONZE, TIER_SILVER, TIER_GOLD, TIER_PLATINUM, TIER_DIAMOND, TIER_MASTER, TIER_GRANDMASTER } qwl_tier_t;
// colours as hex: RGBA_TO_COLOR is not a constant expression under gnu89.
// Challenger ("Eternal") is backend-assigned, never reached by elo here.
static const struct { qwl_tier_t t; int min; const char *name, *label; unsigned hex; } tiers[] = {
	{ TIER_GRANDMASTER, 0x7fffffff, "challenger", "ETERNAL",  0x7ef0ff },
	{ TIER_GRANDMASTER, 1850, "grandmaster", "GRANDMASTER", 0xee1133 },
	{ TIER_MASTER,      1750, "master",      "MASTER",      0xa855f7 },
	{ TIER_DIAMOND,     1650, "diamond",     "DIAMOND",     0x5c8cff },
	{ TIER_PLATINUM,    1550, "platinum",    "PLATINUM",    0x58e5d4 },
	{ TIER_GOLD,        1400, "gold",        "GOLD",        0xf5b400 },
	{ TIER_SILVER,      1250, "silver",      "SILVER",      0xc8cbd0 },
	{ TIER_BRONZE,         0, "bronze",      "BRONZE",      0xc1763d },
};
// qwl_tier_preview (dev / showcase): a tier other than the account's
// ("diamond", "master", "grandmaster", "challenger", ...). Empty = the real one.

static int TierFor(int elo)
{
	int i;
	if (qwl_tier_preview.string[0]) {
		for (i = 0; i < (int)(sizeof(tiers) / sizeof(tiers[0])); i++) {
			if (!strcasecmp(qwl_tier_preview.string, tiers[i].name)) return i;
		}
	}
	for (i = 0; i < (int)(sizeof(tiers) / sizeof(tiers[0])); i++) {
		if (elo >= tiers[i].min) return i;
	}
	return (int)(sizeof(tiers) / sizeof(tiers[0])) - 1;
}


// ---------------------------------------------------------------------------
// tier badge + aura — the web's RankBadgeAura (frontend/src/lib/fx/rankAura.ts)
// for Diamond and up: a breathing hollow halo, a slow ray fan, a sheen sweeping
// inside the medallion, rim glints and rising motes. Every aura tier has every
// part; they differ only in how loud each one is (LOOKS, same numbers as web).

typedef struct { const char *tier; int motes; float sheen_gap, sheen_alpha, rays, bloom, glint_gap; } qwl_look_t;
static const qwl_look_t looks[] = {
	{ "diamond",     14, 4.4f, 0.62f, 0.055f, 0.18f, 3.0f },
	{ "master",      17, 4.0f, 0.70f, 0.070f, 0.21f, 2.6f },
	{ "grandmaster", 20, 3.5f, 0.78f, 0.085f, 0.24f, 2.2f },
	{ "challenger",  24, 3.0f, 0.88f, 0.100f, 0.28f, 1.8f },
};

static const qwl_look_t *LookFor(const char *tier)
{
	int i;
	for (i = 0; i < (int)(sizeof(looks) / sizeof(looks[0])); i++) {
		if (!strcmp(looks[i].tier, tier)) return &looks[i];
	}
	return NULL; // Platinum and below: plain medallion
}

// cheap stable hash -> [0, 1)
static float Hash01(int n)
{
	unsigned int x = (unsigned int)n * 2654435761u;
	x ^= x >> 15; x *= 2246822519u; x ^= x >> 13;
	return (x & 0xffffff) / (float)0x1000000;
}

static void Draw_TierBadge(qwl_rect_t r, int ti, qbool aura)
{
	const char *name = tiers[ti].name;
	const qwl_look_t *L = aura ? LookFor(name) : NULL;
	float cx = r.x + r.w / 2, cy = r.y + r.h / 2, sz = r.w;
	double t = curtime;
	int i;

	if (L) {
		float breathe = 0.75f + 0.25f * (float)sin(t * 1.6);
		// toned down: a soft breathing halo and a slow ray fan, both quiet
		UI_Pic(RCentered(r, sz * 1.7f, sz * 1.7f), va("aura-halo-%s", name), min(1.0f, L->bloom * 1.6f * breathe));
		UI_AnimBlend(RCentered(r, sz * 1.65f, sz * 1.65f), va("aura-rays-%s", name), min(1.0f, L->rays * 3.2f));
	}
	UI_Pic(r, va("tier-%s", name), 1.0f);
	if (!L) {
		return;
	}
	// sheen: one sweep every sheen_gap seconds, masked to the medallion
	{
		double cycle = floor(t / L->sheen_gap);
		UI_Anim(r, va("aura-sheen-%s", name), cycle * L->sheen_gap + 0.4, false, L->sheen_alpha * 0.45f);
	}
	// glints: a 4-point flare pops somewhere on the rim every glint_gap seconds
	{
		int n = (int)floor(t / L->glint_gap);
		float ph = (float)((t - n * L->glint_gap) / 0.45);
		if (ph < 1.0f) {
			float ang = Hash01(n) * 6.2832f, rad = sz * 0.40f;
			float g = sz * 0.55f * (float)sin(ph * M_PI);
			UI_Pic(Rect(cx + cos(ang) * rad - g / 2, cy + sin(ang) * rad - g / 2, g, g), "glint", 0.95f);
		}
	}
	// motes: sparks drifting up and out of the medallion
	for (i = 0; i < L->motes / 2; i++) {
		float life = 2.2f + 1.2f * Hash01(i * 7 + 1);
		float u = (float)fmod(t / life + Hash01(i * 13 + 5), 1.0);
		float ang = Hash01(i * 31 + 3) * 6.2832f;
		float rad = sz * (0.28f + 0.55f * u);
		float x = cx + (float)cos(ang) * rad, y = cy + (float)sin(ang) * rad * 0.6f - u * sz * 0.7f;
		float m = sz * (0.11f - 0.05f * u);
		UI_Pic(Rect(x - m / 2, y - m / 2, m, m), va("mote-%s", name), 0.6f * (float)sin(u * M_PI));
	}
}

static const char *FmtThousands(int n)
{
	static char buf[16];
	if (n >= 1000) snprintf(buf, sizeof(buf), "%d,%03d", n / 1000, n % 1000);
	else snprintf(buf, sizeof(buf), "%d", n);
	return buf;
}

// ---------------------------------------------------------------------------
// shell — backdrop, top bar with PLAY at its centre, footer hints
// (built on qwl_ui: rects for layout, widgets for anything interactive)

// Top bar geometry (canvas units) — shared with the baked art, see
// tools/qwl_assets.py "top bar".
#define TB_Y      4                       // black strip above the band
#define TB_H      52                      // band height
#define BAR_H     (TB_Y + TB_H)           // where page content may start
#define TB_CAP    34                      // slanted wing end (slant 19, parallel to the tab sides)
#define TB_TAB_W  250                     // PLAY tab, top width
#define TB_TAB_H  72
#define TB_GAP_X  25                      // tab edge -> wing slant, at the top

typedef struct { const char *label; int tab; } qwl_nav_t;
// tab >= 0 is a page the client has; -1 is web-only for now (drawn muted).
// Web-only entries go last: they are the first dropped when space is short.
static const qwl_nav_t nav_items[] = {
	{ "PROFILE", TAB_PROFILE }, { "LADDER", TAB_LADDER }, { "SHOP", TAB_SHOP },
	{ "CLANS", TAB_CLANS }, { "TOURNAMENTS", TAB_TOURN }, { "CLIPS", TAB_CLIPS },
};

// Drifting embers: a little life in the scene, like the web's /play particles.
#define EMBERS 28
static void Draw_Embers(void)
{
	int i;
	for (i = 0; i < EMBERS; i++) {
		float seed = (float)i / EMBERS;
		float speed = 9.0f + 20.0f * (float)fmod(seed * 7.13, 1.0);
		float x = (float)fmod(seed * 13.7, 1.0) * CW + 16.0f * (float)sin(curtime * 0.45 + i);
		float y = CH + 50.0f - (float)fmod(curtime * speed + seed * 1600.0, CH + 110.0);
		float sz = 2.0f + 4.0f * (float)fmod(seed * 3.3, 1.0);
		float a = 0.22f + 0.33f * (0.5f + 0.5f * (float)sin(curtime * 1.7 + i * 1.3));
		if (y < BAR_H + 20) a *= max(0.0f, (y - 10) / (float)(BAR_H + 10)); // fade out under the bar
		UI_Pic(Rect(x, y, sz, sz), "ember", a);
	}
}

#define BG_DIM         0.24f   // darkening over the whole ground
#define BG_GLOW_DIM    0.50f   // extra darkening at the top, fading out...
#define BG_GLOW_REACH  0.55f   // ...by this fraction of the screen height

static void Draw_Backdrop(void)
{
	qwl_rect_t all = Rect(0, 0, CW, CH);
	UI_Fill(Rect(0, 0, CW, CH), COL_BG);
	// abstract lit background (tools/qwl_assets.py bg_page): brighter than the
	// panels on purpose, so content boxes stand out by tone
	UI_Pic(all, "bg-page", 1.0f);
	// Settle the ground under the panels: a little darker everywhere, and much
	// less of the warm glow under the top bar, which outshone the panels there
	// (panels ~1.1% luminance; the glow was ~2%, the rest ~0.3%).
	UI_Fill(all, QWL_RGB(0x000000, (int)(255 * BG_DIM)));
	UI_Fill(Rect(0, 0, CW, BAR_H), QWL_RGB(0x000000, (int)(255 * BG_GLOW_DIM)));
	UI_Pic(Rect(0, BAR_H, CW, CH * BG_GLOW_REACH - BAR_H), "shade-top", BG_GLOW_DIM);   // smoothstep falloff
	Draw_Embers();
	UI_Pic(all, "vignette", 0.45f);
}

// The active page's underline glides between nav labels (and fades out for
// pages that aren't in the nav: home, play).
static float nav_ul_x = -1, nav_ul_w, nav_ul_a, nav_ul_tx, nav_ul_tw;

// One nav label in the left wing, left edge at x; returns its width.
static float Draw_NavLabel(const qwl_nav_t *it, float x, qbool dot)
{
	qwl_text_t t = THead(15, COL_FG);
	qbool active = (it->tab >= 0 && (int)tab == it->tab);
	qbool hot = (it->tab >= 0 && UI_Hover() == HIT_TAB0 + it->tab);
	float w;

	t.track = 0.06f;
	t.color = it->tab < 0 ? COL_FG_FAINT : (active || hot) ? COL_WHITE : COL_FG;
	w = UI_TextWidth(t, it->label);
	UI_TextBox(Rect(x, TB_Y, w, TB_H), t, HA_LEFT, VA_MIDDLE, it->label);
	if (active) {
		nav_ul_tx = x;
		nav_ul_tw = w;
	}
	else if (hot) {
		UI_Fill(Rect(x, BAR_H - 2, w, 2), QWL_RGB(QWL_HEX_FG_2, 140));
	}
	if (dot) {
		UI_Circle(x + w + 4, TB_Y + 13, 3, COL_ACCENT);
	}
	if (it->tab >= 0) {
		UI_Region(HIT_TAB0 + it->tab, Rect(x - 12, TB_Y, w + 24, TB_H));
	}
	return w;
}

/*
Top bar, after Overwatch's: a flat dark band whose two wings end in slants
running parallel to the PLAY tab, which hangs below the band. Home block at
the far left, nav in the left wing, account cluster in the right wing with
the avatar and settings in darker square cells flush to the edge. The slants
and the tab are baked (tools/qwl_assets.py "top bar"); their geometry —
band 52, slant 11, tab 250/220 x 72 — is mirrored by the TB_* constants.
*/
static void Draw_TopBar(void)
{
	float cx = CW / 2;
	float pulse = 0.5f + 0.5f * (float)sin(curtime * 1.8);
	qwl_rect_t tabr = Rect(cx - TB_TAB_W / 2, 2, TB_TAB_W, TB_TAB_H);
	float wing_l = cx - TB_TAB_W / 2 - TB_GAP_X;            // left wing body ends here, cap follows
	float wing_r = cx + TB_TAB_W / 2 + TB_GAP_X;            // right wing body starts here, cap before
	qbool home_hot = (UI_Hover() == HIT_HOME) || tab == TAB_HOME;
	qbool play_hot = (UI_Hover() == HIT_TAB0 + TAB_PLAY);
	qwl_me_t me = QWL_API_Me();
	int ti = TierFor(me.elo), i, n;

	// band: black top strip, two wings, soft shadow below
	UI_Fill(Rect(0, 0, CW, TB_Y), QWL_RGB(0x000000, 230));
	UI_Pic(Rect(0, TB_Y, wing_l, TB_H), "topbar-band", 1.0f);
	UI_Pic(Rect(wing_l, TB_Y, TB_CAP, TB_H), "topbar-cap-l", 1.0f);
	UI_Pic(Rect(wing_r - TB_CAP, TB_Y, TB_CAP, TB_H), "topbar-cap-r", 1.0f);
	UI_Pic(Rect(wing_r, TB_Y, CW - wing_r, TB_H), "topbar-band", 1.0f);
	UI_Pic(Rect(0, BAR_H, CW, 16), "topbar-shadow", 1.0f);

	// home block
	UI_Pic(Rect(0, TB_Y, 56, TB_H), home_hot ? "topbar-home-hot" : "topbar-home", 1.0f);
	UI_Pic(Rect(16, TB_Y + TB_H / 2 - 9, 18, 18), "icon-home", 1.0f);
	UI_Region(HIT_HOME, Rect(0, TB_Y, 56, TB_H));

	// nav in the left wing; tighten, then drop web-only entries, if it won't fit
	{
		qwl_text_t t = THead(15, COL_FG);
		float room = wing_l - 80 - 16, gap = 34, total = 0;
		t.track = 0.06f;
		n = (int)(sizeof(nav_items) / sizeof(nav_items[0]));
		for (i = 0; i < n; i++) total += UI_TextWidth(t, nav_items[i].label);
		while (n > 3 && total + gap * (n - 1) > room) {
			if (gap > 20) { gap -= 2; continue; }
			n--;                                               // last entries are the web-only ones
			total -= UI_TextWidth(t, nav_items[n].label);
		}
		{
			float x = 80, dt = (float)min(0.1, cls.trueframetime);
			qbool in_nav = false;
			for (i = 0; i < n; i++) {
				in_nav |= (nav_items[i].tab == (int)tab);
				x += Draw_NavLabel(&nav_items[i], x, nav_items[i].tab == TAB_SHOP) + gap;
			}
			if (nav_ul_x < 0) { nav_ul_x = nav_ul_tx; nav_ul_w = nav_ul_tw; }
			if (in_nav && nav_ul_a < 0.05f) { nav_ul_x = nav_ul_tx; nav_ul_w = nav_ul_tw; }   // appear in place
			nav_ul_x = UI_Ease(nav_ul_x, nav_ul_tx, dt, 15.0f);
			nav_ul_w = UI_Ease(nav_ul_w, nav_ul_tw, dt, 15.0f);
			nav_ul_a = UI_Ease(nav_ul_a, in_nav ? 1.0f : 0.0f, dt, 12.0f);
			if (nav_ul_a > 0.01f) {
				UI_Pic(Rect(nav_ul_x + nav_ul_w / 2 - 50, BAR_H - 16, 100, 20), "glow-line", nav_ul_a);
				UI_Fill(Rect(nav_ul_x, BAR_H - 3, nav_ul_w, 3), QWL_RGB(QWL_HEX_ACCENT, (int)(255 * nav_ul_a)));
			}
		}
	}

	// PLAY tab: its light radiates sideways along the band (like Overwatch's),
	// then the plate, then the white mark + word centred as a group
	// radiance: the tab emits light from its whole outline. Copies of its
	// blurred outline grow outward from the centre and fade; each is softer
	// than the spacing between them, so it reads as one continuous outflow.
	{
		const int copies = 6;
		const double period = 2.6;          // seconds for light to travel out
		const float aw = TB_TAB_W + 2 * 46, ah = TB_TAB_H + 2 * 46;   // sprite incl. margin
		float tcx = tabr.x + tabr.w / 2, tcy = tabr.y + tabr.h / 2;
		int k;
		for (k = 0; k < copies; k++) {
			float u = (float)fmod(curtime / period + (double)k / copies, 1.0);
			float sc = 1.0f + 0.6f * u;
			float a = 0.75f * (float)pow(1.0 - u, 1.5) * (float)min(1.0, u * 4.0);
			if (play_hot) a *= 1.35f;
			UI_Pic(Rect(tcx - aw * sc / 2, tcy - ah * sc / 2, aw * sc, ah * sc), "topbar-play-aura", a);
		}
		// a steady core so the edge never goes dark between copies
		UI_Pic(Rect(tcx - aw / 2, tcy - ah / 2, aw, ah), "topbar-play-aura", play_hot ? 0.7f : 0.5f);
	}
	UI_Pic(Rect(cx - 260, tabr.y + tabr.h / 2 - 120, 520, 240), "glow-accent",
	       (tab == TAB_PLAY ? 0.35f : 0.2f) + 0.15f * pulse + (play_hot ? 0.15f : 0.0f));
	UI_Plate(tabr, play_hot ? "topbar-play-hot" : "topbar-play", 1.0f);
	{
		qwl_text_t t = THead(32, COL_WHITE);
		float mh = 30, mw = mh * 396.0f / 416.0f, gap = 10;
		float w = mw + gap + UI_TextWidth(t, "PLAY"), x = cx - w / 2, mid = tabr.y + tabr.h / 2 - 1;
		t.track = 0.04f;
		w = mw + gap + UI_TextWidth(t, "PLAY"); x = cx - w / 2;
		UI_Pic(Rect(x, mid - mh / 2, mw, mh), "logo-mark-white", 1.0f);
		UI_TextBox(Rect(x + mw + gap, mid - 20, 0, 40), t, HA_LEFT, VA_MIDDLE, "PLAY");
	}
	UI_Region(HIT_TAB0 + TAB_PLAY, tabr);

	// right wing, laid right to left: settings cell, avatar cell, then the cluster
	{
		qwl_rect_t row = Rect(wing_r, TB_Y, CW - wing_r, TB_H);
		qwl_rect_t gear = RCutRight(&row, 52, 0), av = RCutRight(&row, 60, 0);
		qwl_text_t num = THead(14, COL_FG);
		qwl_rect_t r;
		char runes_txt[16];

		UI_Fill(gear, QWL_RGB(0x000000, 70));
		UI_VLine(gear.x, gear.y, gear.h, QWL_RGB(0x000000, 160));
		UI_Pic(RCentered(gear, 18, 18), "icon-gear", UI_Hover() == HIT_SETTINGS ? 1.0f : 0.75f);
		UI_Region(HIT_SETTINGS, gear);

		UI_Fill(av, QWL_RGB(0x08080a, 150));
		UI_VLine(av.x, av.y, av.h, QWL_RGB(0x000000, 160));
		UI_Pic(RCentered(av, 40, 40), "avatar", 1.0f);
		UI_Pic(Rect(av.x + av.w - 25, av.y + av.h - 25, 22, 22), va("tier-%s", tiers[ti].name), 1.0f);
		if (UI_Hover() == HIT_TAB0 + TAB_PROFILE) UI_Fill(Rect(av.x, av.y + av.h - 2, av.w, 2), COL_ACCENT);
		UI_Region(HIT_TAB0 + TAB_PROFILE, av);

		// name over tier
		{
			qwl_text_t nm = TS(F_DISPLAY, 15, 0.02f, COL_WHITE), tl = TLabel(8, QWL_RGB(tiers[ti].hex, 255));
			float w = max(UI_TextWidth(nm, me.username), UI_TextWidth(tl, tiers[ti].label));
			r = RCutRight(&row, w + 16, 22);
			UI_TextBox(Rect(r.x, r.y + 13, r.w - 16, 0), nm, HA_RIGHT, VA_TOP, me.username);
			UI_TextBox(Rect(r.x, r.y + 32, r.w - 16, 0), tl, HA_RIGHT, VA_TOP, tiers[ti].label);
			UI_Region(HIT_TAB0 + TAB_PROFILE, r);
		}

		// friends (mock count)
		r = RCutRight(&row, 18 + 6 + UI_TextWidth(num, "4"), 26);
		UI_Pic(Rect(r.x, r.y + r.h / 2 - 9, 18, 18), "icon-friends", UI_Hover() == HIT_FRIENDS ? 1.0f : 0.85f);
		UI_TextBox(Rect(r.x + 24, r.y, 0, r.h), num, HA_LEFT, VA_MIDDLE, "4");
		UI_Region(HIT_FRIENDS, r);

		// notifications (mock unread)
		r = RCutRight(&row, 18, 26);
		UI_Pic(Rect(r.x, r.y + r.h / 2 - 9, 18, 18), "icon-bell", UI_Hover() == HIT_BELL ? 1.0f : 0.85f);
		UI_Circle(r.x + 15, r.y + r.h / 2 - 7, 3.5f, COL_ACCENT); // unread dot on the bell's shoulder
		UI_Region(HIT_BELL, r);

		// runes (mock balance)
		num.color = COL_GOLD;
		{
			int rn = QWL_API_Runes();
			strlcpy(runes_txt, rn >= 0 ? FmtThousands(rn) : "-", sizeof(runes_txt));
		}
		r = RCutRight(&row, 18 + 6 + UI_TextWidth(num, runes_txt), 0);
		UI_Pic(Rect(r.x, r.y + r.h / 2 - 9, 18, 18), "coin", 1.0f);
		UI_TextBox(Rect(r.x + 24, r.y, 0, r.h), num, HA_LEFT, VA_MIDDLE, runes_txt);
		UI_Region(HIT_SHRUNES, r);
	}
}

static void Draw_FooterHints(void)
{
	qwl_me_t me = QWL_API_Me();
	qwl_rect_t foot = Rect(40, CH - 37, CW - 80, 37);
	qwl_text_t t = TBody(11, COL_FG_DIM);
	// a ground of its own: scrolling pages pass under it
	UI_Fill(Rect(0, CH - 37, CW, 37), QWL_RGB(0x0b0b0e, 235));
	UI_Pic(Rect(0, CH - 37, CW, 2), "line-fade", 0.6f);
	UI_TextBox(foot, t, HA_LEFT, VA_MIDDLE, tab == TAB_PLAY
	           ? "ENTER  find match      1 - 6  mode      TAB  page      ESC  console"
	           : tab == TAB_HOME
	           ? "ENTER  view in shop      LEFT / RIGHT  promos      TAB  page      ESC  console"
	           : tab == TAB_CLANS
	           ? (clan_view ? "ESC  all clans      WHEEL  scroll      TAB  page" : "LEFT / RIGHT  4on4 / 2on2      WHEEL  scroll      TAB  page      ESC  console")
	           : tab == TAB_SETTINGS
	           ? "UP / DOWN  select      LEFT / RIGHT  change      ENTER  edit / bind      TAB  category      ESC  back"
	           : tab == TAB_PROFILE
	           ? "LEFT / RIGHT  mode      TAB  page      ESC  console"
	           : tab == TAB_LADDER
	           ? "LEFT / RIGHT  mode      UP / DOWN  scroll      TAB  page      ESC  console"
	           : "TAB  page      ESC  console");
	if (cls.state >= ca_connected) {
		// in a game: this screen is the in-game menu too — say where, offer the way back
		qwl_rect_t r = foot;
		qwl_text_t l = TLabel(8, COL_WIN), sv = TBody(11, COL_FG_2);
		qwl_rect_t dc = RCutRight(&r, 120, 8), rs = RCutRight(&r, 120, 18);
		l.track = 0.3f;
		dc = RInsetXY(dc, 0, 5); rs = RInsetXY(rs, 0, 5);
		UI_Button(HIT_DISCONNECT, dc, BTN_MUTED, "DISCONNECT", 0);
		UI_Button(HIT_RESUME, rs, BTN_PRIMARY, "RESUME", 0.15f);
		UI_TextBox(r, sv, HA_RIGHT, VA_MIDDLE, cls.servername);
		UI_TextBox(Rect(r.x, r.y, r.w - UI_TextWidth(sv, cls.servername) - 12, r.h), l, HA_RIGHT, VA_MIDDLE, "IN GAME");
		UI_Circle(r.x + r.w - UI_TextWidth(sv, cls.servername) - 12 - UI_TextWidth(l, "IN GAME") - 9, r.y + r.h / 2, 3, COL_WIN);
	}
	else {
		t.color = COL_FG_FAINT;
		UI_TextBox(foot, t, HA_RIGHT, VA_MIDDLE, va("%s  -  %s", me.username, QWL_API_Host()));
	}
}

// ---------------------------------------------------------------------------
// drawing — HOME: the start page. A promo carousel for the shop: per slide a
// full-screen backdrop, the QWLeague wordmark, a tag, headline, blurb, price
// and two calls to action on the left, the featured art on the right; one row
// of promo cards along the bottom picks the slide (and slides advance on
// their own). Art is baked by tools/qwl_assets.py "landing page".

typedef enum { FEAT_ANIM, FEAT_PIC, FEAT_LADDER, FEAT_TOURNEY } qwl_feat_kind_t;
typedef enum { CTA_SHOP, CTA_LADDER, CTA_SITE } qwl_cta_t;
typedef struct {
	const char *tag, *headline, *blurb;   // the hero copy
	const char *price;                    // "24,000" or NULL
	const char *feature;                  // gfx/qwl art for the right side (FEAT_ANIM / FEAT_PIC)
	qwl_feat_kind_t kind;
	float fw, fh;                         // feature size (canvas units)
	const char *cta;                      // primary button label
	qwl_cta_t cta_kind;
	const char *cta_path;                 // CTA_SITE: website path
} qwl_promo_t;

// Backgrounds are land-hero-<index> (tools/qwl_assets.py: one abstract
// background per slide's purpose).
static const qwl_promo_t promos[] = {
	{ "SEASON 1  -  PREMIUM", "BLOOD MOON RISING",
	  "Six premium living covers, rebuilt frame by frame. On sale only while Season 1 lasts - ownership is forever.",
	  "24,000", "anim-cover-s1-59", FEAT_ANIM, 230, 311, "VIEW IN SHOP", CTA_SHOP, NULL },
	{ "NEW IN THE SHOP", "COME ALIVE",
	  "Animated covers that play behind your name on the ladder, in match rooms and on your profile.",
	  "9,000", "anim-cover-s1-39-hero", FEAT_ANIM, 230, 311, "VIEW IN SHOP", CTA_SHOP, NULL },
	{ "SIGNATURE FRAMES", "BLACK HOLE",
	  "Signature frames move a lot or stage an event every loop. Wear one around your avatar and every lobby knows it.",
	  "12,000", "anim-frame-blackhole", FEAT_ANIM, 300, 300, "VIEW IN SHOP", CTA_SHOP, NULL },
	{ "COLLECTION", "PICK YOUR FACE",
	  "One hundred and fourteen hand-made portraits. Every one of them is yours to buy, keep and wear.",
	  "2,000", "land-feature-avatars", FEAT_PIC, 316, 237, "VIEW IN SHOP", CTA_SHOP, NULL },
	{ "RANKED  -  SEASON 1", "THE CLIMB IS ON",
	  "Best of three, every mode, every region. Points, tiers and a rank that follows you everywhere - Bronze to Eternal.",
	  NULL, NULL, FEAT_LADDER, 360, 330, "VIEW LADDER", CTA_LADDER, NULL },
	{ "TOURNAMENT", "QWL CUP #3",
	  "Sixteen teams, double elimination, one trophy. Sign-ups close the day before - bring your four.",
	  NULL, NULL, FEAT_TOURNEY, 360, 330, "VIEW TOURNAMENT", CTA_SITE, "/tournaments" },
};
#define QWL_PROMOS ((int)(sizeof(promos) / sizeof(promos[0])))
#define PROMO_SECS 8.0

static int    promo_sel = 0;
static double promo_t0 = 0;        // when the current slide came up
static float  pip_w[8];            // eased carousel-pip widths
static int    promo_prev = 0;

static void Promo_Select(int i)
{
	i = ((i % QWL_PROMOS) + QWL_PROMOS) % QWL_PROMOS;
	if (i == promo_sel) return;
	promo_prev = promo_sel;
	promo_sel = i;
	promo_t0 = curtime;
}

// Tier by points, ignoring qwl_tier_preview (other players' rows).
static int TierByElo(int elo)
{
	int i;
	for (i = 1; i < (int)(sizeof(tiers) / sizeof(tiers[0])); i++) {
		if (elo >= tiers[i].min) return i;
	}
	return (int)(sizeof(tiers) / sizeof(tiers[0])) - 1;
}

// Ladder slide: a live-looking top five with tier badges, your row pinned.
static void Draw_FeatureLadder(qwl_rect_t f, float alpha)
{
	qwl_me_t me = QWL_API_Me();
	qwl_rect_t in;
	int i, a = (int)(255 * alpha);
	UI_NineSlice(f, 14, "rr-surface-grad", 0.97f * alpha);
	in = RInset(f, 20);
	{
		qwl_text_t h = TLabel(9, QWL_RGB(QWL_HEX_FG_DIM, a));
		h.track = 0.3f;
		UI_TextBox(RCutTop(&in, 14, 14), h, HA_LEFT, VA_MIDDLE, "EUROPE  -  1ON1  -  TOP 5");
	}
	for (i = 0; i < 5; i++) {
		const qwl_mock_lrow_t *l = &qwl_mock_ladder[i];
		qwl_rect_t row = RCutTop(&in, 36, 4);
		int ti = TierByElo(l->pts);
		qwl_text_t rk = THead(16, QWL_RGB(i < 3 ? QWL_HEX_WARN : QWL_HEX_FG_DIM, a));
		qwl_text_t nm = TBody(13, QWL_RGB(QWL_HEX_FG, a)), pts = THead(14, QWL_RGB(QWL_HEX_FG, a));
		if (i == 0) UI_NineSlice(row, 8, "rr-accent-dim", 0.8f * alpha);
		UI_TextBox(Rect(row.x + 8, row.y, 26, row.h), rk, HA_CENTER, VA_MIDDLE, va("%d", l->rank));
		UI_Pic(Rect(row.x + 42, row.y + 6, 24, 24), va("tier-%s", tiers[ti].name), alpha);
		UI_TextBox(Rect(row.x + 76, row.y, 0, row.h), nm, HA_LEFT, VA_MIDDLE, l->name);
		UI_TextBox(Rect(row.x, row.y, row.w - 10, row.h), pts, HA_RIGHT, VA_MIDDLE, FmtThousands(l->pts));
	}
	// you, pinned under a hairline
	in.y += 4;
	UI_Fill(Rect(in.x, in.y, in.w, 1), QWL_RGB(QWL_HEX_BORDER, (int)(200 * alpha)));
	in.y += 10;
	{
		qwl_rect_t row = Rect(in.x, in.y, in.w, 40);
		int ti = TierFor(me.elo);
		qwl_text_t rk = THead(16, QWL_RGB(QWL_HEX_ACCENT, a)), nm = THead(14, QWL_RGB(0xffffff, a));
		UI_NineSlice(row, 8, "rr-surface-3", 0.9f * alpha);
		UI_NineSlice(row, 8, "rim-accent", 0.9f * alpha);
		UI_TextBox(Rect(row.x + 8, row.y, 26, row.h), rk, HA_CENTER, VA_MIDDLE, "12");
		UI_Pic(Rect(row.x + 42, row.y + 7, 26, 26), va("tier-%s", tiers[ti].name), alpha);
		UI_TextBox(Rect(row.x + 76, row.y, 0, row.h), nm, HA_LEFT, VA_MIDDLE, me.username);
		UI_TextBox(Rect(row.x, row.y, row.w - 10, row.h), THead(14, QWL_RGB(QWL_HEX_FG, a)), HA_RIGHT, VA_MIDDLE, FmtThousands(me.elo));
	}
}

// Tournament slide: the event card — banner, name, when, format, slots.
static void Draw_FeatureTourney(qwl_rect_t f, float alpha)
{
	int a = (int)(255 * alpha);
	qwl_rect_t in, banner;
	// mock event: Sunday 11 Oct 2026 19:00 CET
	const double starts = 1791738000.0;
	double left = starts - (double)time(NULL);
	UI_NineSlice(f, 14, "rr-surface-grad", 0.97f * alpha);
	banner = RInset(RCutTop(&f, 150 + 6, 0), 6);
	banner.h = 150 - 6;
	UI_Pic(banner, "land-feature-tournament", alpha);
	in = RInsetXY(f, 20, 12);
	{
		qwl_text_t t = THead(20, QWL_RGB(0xffffff, a)), k = TLabel(8, QWL_RGB(QWL_HEX_ACCENT, a));
		k.track = 0.3f;
		UI_TextAt(in.x, in.y + 4, k, "SIGN-UPS OPEN");
		UI_TextAt(in.x, in.y + 22, t, "QWL CUP #3");
	}
	{
		const char *rows[3][2] = { { "WHEN", "SUN 11 OCT  -  19:00 CET" }, { "FORMAT", "4ON4  -  DOUBLE ELIMINATION" }, { "PRIZE", "TROPHY  +  50,000 RUNES" } };
		int i;
		for (i = 0; i < 3; i++) {
			float y = in.y + 56 + i * 22;
			UI_TextAt(in.x, y, TLabel(8, QWL_RGB(QWL_HEX_FG_DIM, a)), rows[i][0]);
			UI_TextAt(in.x + 74, y - 1, TS(F_DISPLAY, 12, 0.05f, QWL_RGB(QWL_HEX_FG, a)), rows[i][1]);
		}
	}
	{
		// slots bar + countdown
		float y = in.y + 132, w = in.w;
		qwl_text_t l = TLabel(8, QWL_RGB(QWL_HEX_FG_DIM, a)), v = THead(12, QWL_RGB(QWL_HEX_FG, a));
		UI_TextAt(in.x, y, l, "TEAMS");
		UI_TextBox(Rect(in.x, y - 2, w, 0), v, HA_RIGHT, VA_TOP, "12 / 16");
		UI_NineSlice(Rect(in.x, y + 16, w, 6), 3, "rr-surface-3", alpha);
		UI_NineSlice(Rect(in.x, y + 16, w * 12 / 16.0f, 6), 3, "rr-accent", alpha);
		if (left > 0) {
			int d = (int)(left / 86400), h = (int)(fmod(left, 86400) / 3600), m = (int)(fmod(left, 3600) / 60);
			UI_TextAt(in.x, y + 38, TLabel(8, QWL_RGB(QWL_HEX_FG_DIM, a)), "STARTS IN");
			UI_TextBox(Rect(in.x, y + 35, w, 0), THead(14, QWL_RGB(QWL_HEX_WARN, a)), HA_RIGHT, VA_TOP, va("%dD  %02dH  %02dM", d, h, m));
		}
	}
}

// Feature art for the current slide, centred on (cx, cy), at most max_h tall.
static void Draw_PromoFeature(const qwl_promo_t *p, float cx, float cy, float max_h, float alpha)
{
	float k = min(1.0f, max_h / p->fh), fw = p->fw * k, fh = p->fh * k;
	qwl_rect_t f = Rect(cx - fw / 2, cy - fh / 2, fw, fh);
	if (p->kind == FEAT_LADDER) { Draw_FeatureLadder(Rect(cx - p->fw / 2, cy - p->fh / 2, p->fw, p->fh), alpha); return; }
	if (p->kind == FEAT_TOURNEY) {
		qwl_rect_t t = Rect(cx - p->fw / 2, cy - (p->fh + 40) / 2, p->fw, p->fh + 40);
		Draw_FeatureTourney(t, alpha);
		return;
	}
	UI_Pic(RCentered(f, fw * 2.4f, fw * 2.4f), "bloom-accent", 0.45f * alpha);
	if (p->kind == FEAT_ANIM && p->fw == p->fh) {
		// a frame is worn: show it around an avatar (the frame's inner 50%)
		qwl_rect_t av = RCentered(f, fw * 0.5f, fw * 0.5f);
		UI_Circle(av.x + av.w / 2, av.y + av.h / 2, av.w * 0.52f, QWL_RGB(0x0a0a0c, (int)(230 * alpha)));
		UI_Pic(av, "avatar-round", alpha);
		UI_Anim(f, p->feature, 0, true, alpha);
		return;
	}
	if (p->kind == FEAT_ANIM) UI_Anim(f, p->feature, 0, true, alpha);
	else UI_Pic(f, p->feature, alpha);
}

// Carousel motion, Apple-style: a time-based timeline with real easing curves
// (no exponential chase). The outgoing slide eases out to the left together;
// the incoming one arrives element by element, ~70 ms apart, decelerating in
// from the right. t = seconds since the slide changed.
#define TR_OUT      0.24f   // outgoing content (clears before the new copy arrives)
#define TR_BG       0.90f   // background cross-dissolve
#define TR_IN_START 0.24f   // first incoming element
#define TR_IN_STEP  0.07f   // stagger
#define TR_IN_DUR   0.62f

static float Clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static float EaseInCubic(float t) { return t * t * t; }
static float EaseOutQuint(float t) { float u = 1 - t; return 1 - u * u * u * u * u; }
static float EaseInOutCubic(float t) { return t < 0.5f ? 4 * t * t * t : 1 - (float)pow(-2 * t + 2, 3) / 2; }

typedef struct { float t; qbool out; } qwl_motion_t;

// Element i's opacity and horizontal offset at this point of the timeline.
static void Motion(qwl_motion_t m, int i, float dist, float *a, float *dx)
{
	if (m.out) {
		float p = Clamp01(m.t / TR_OUT);
		*a = 1 - EaseOutQuint(p);          // opacity drops fast...
		*dx = -dist * 0.6f * EaseInCubic(p);   // ...while it starts to drift left
	}
	else {
		float e = EaseOutQuint(Clamp01((m.t - TR_IN_START - i * TR_IN_STEP) / TR_IN_DUR));
		*a = e;
		*dx = dist * (1 - e);
	}
}

// Hero copy; returns the y below it (layout ignores motion, so the buttons
// under it never move).
static float Draw_PromoCopy(const qwl_promo_t *p, float x, float y, float w, qwl_motion_t m)
{
	float a, dx, tw;
	qwl_text_t tag, head, body;

	Motion(m, 0, 26, &a, &dx);
	tag = TLabel(9, QWL_RGB(0xffffff, (int)(255 * a)));
	tag.track = 0.3f;
	tw = UI_TextWidth(tag, p->tag);
	UI_NineSlice(Rect(x + dx, y, tw + 18, 20), 6, "rr-accent", a);
	UI_TextBox(Rect(x + dx + 9, y, tw, 20), tag, HA_LEFT, VA_MIDDLE, p->tag);
	y += 36;

	Motion(m, 1, 26, &a, &dx);
	head = THead(44, QWL_RGB(QWL_HEX_FG, (int)(255 * a)));
	head.track = 0.01f;
	UI_TextAt(x + dx, y, head, p->headline);
	y += UI_CapHeight(head) + 18;

	Motion(m, 2, 26, &a, &dx);
	body = TBody(13, QWL_RGB(QWL_HEX_FG_2, (int)(220 * a)));
	y += UI_Paragraph(x + dx, y, body, w, 20, p->blurb) + 6;

	if (p->price) {
		qwl_text_t pr;
		Motion(m, 3, 26, &a, &dx);
		pr = THead(18, QWL_RGB(QWL_HEX_WARN, (int)(255 * a)));
		UI_Pic(Rect(x + dx, y - 2, 20, 20), "coin", a);
		UI_TextAt(x + dx + 27, y + 1, pr, p->price);
		UI_TextAt(x + dx + 27 + UI_TextWidth(pr, p->price) + 9, y + 6, TLabel(8, QWL_RGB(QWL_HEX_FG_2, (int)(220 * a))), "RUNES");
		y += 20;
	}
	return y;
}

// A section header: label left, optional action link right, hairline under.
static void Draw_SectionHead(qwl_rect_t r, const char *label, const char *action, int action_id)
{
	qwl_text_t t = THead(16, COL_WHITE);
	t.track = 0.06f;
	UI_TextBox(r, t, HA_LEFT, VA_MIDDLE, label);
	if (action) {
		qwl_text_t a = TLabel(9, UI_Hover() == action_id ? COL_ACCENT_HOT : COL_FG_2);
		float w = UI_TextWidth(a, action);
		a.track = 0.25f;
		w = UI_TextWidth(a, action);
		UI_TextBox(Rect(r.x + r.w - w - 16, r.y, w, r.h), a, HA_LEFT, VA_MIDDLE, action);
		UI_Pic(Rect(r.x + r.w - 11, r.y + r.h / 2 - 5.5f, 11, 11), "icon-chevron", UI_Hover() == action_id ? 1.0f : 0.7f);
		UI_Region(action_id, Rect(r.x + r.w - w - 24, r.y, w + 24, r.h));
	}
	UI_Pic(Rect(r.x, r.y + r.h + 8, r.w, 2), "line-fade", 0.55f);
}

// The featured panel: the shop carousel, art and copy inside one rounded box.
static void Draw_Featured(qwl_rect_t r, float dt)
{
	const qwl_promo_t *p = &promos[promo_sel];
	qwl_rect_t in = RInset(r, 40);
	float copy_w = min(400.0f, r.w * 0.42f), y;
	int i;

	if (promo_t0 == 0) promo_t0 = curtime;
	if (curtime - promo_t0 > PROMO_SECS && UI_Hover() < HIT_PROMO0) Promo_Select(promo_sel + 1);
	{
		float t = qwl_promo_time.value >= 0 ? qwl_promo_time.value : (float)(curtime - promo_t0), fcx = r.x + r.w * 0.74f, fcy = r.y + r.h * 0.5f;
		qwl_motion_t in_m, out_m;
		float k = EaseInOutCubic(Clamp01(t / TR_BG));
		in_m.t = out_m.t = t; in_m.out = false; out_m.out = true;

		// background: cross-dissolve on an ease-in-out curve
		if (k < 1.0f) UI_Pic(r, va("land-hero-%d", promo_prev), 1.0f);
		UI_Pic(r, va("land-hero-%d", promo_sel), k);

		// feature: the old one eases out left; the new one follows the copy in,
		// from further right, settling up from 96% scale
		if (t < TR_OUT && promo_prev != promo_sel) {
			float a, dx;
			Motion(out_m, 0, 50, &a, &dx);
			Draw_PromoFeature(&promos[promo_prev], fcx + dx, fcy, r.h * 0.82f, a);
		}
		{
			float e = EaseOutQuint(Clamp01((t - TR_IN_START - 0.06f) / (TR_IN_DUR + 0.25f)));
			Draw_PromoFeature(p, fcx + 56 * (1 - e), fcy, r.h * 0.82f * (0.96f + 0.04f * e), e);
		}

		UI_Pic(Rect(in.x, in.y, 220, 220 * 96.0f / 817.0f), "land-logo", 1.0f);
		if (t < TR_OUT && promo_prev != promo_sel) Draw_PromoCopy(&promos[promo_prev], in.x, in.y + 52, copy_w, out_m);
		y = Draw_PromoCopy(p, in.x, in.y + 52, copy_w, in_m) + 24;
	}
	{
		qwl_text_t lab = TLabel(15.84f, 0);   // UI_Button's label size for 44 tall
		float bw = max(172.0f, UI_TextWidth(lab, p->cta) * 1.25f + 40);
		UI_Button(HIT_CTA_SHOP, Rect(in.x, y, bw, 44), BTN_PRIMARY, p->cta, 0.2f);
		UI_Button(HIT_CTA_PLAY, Rect(in.x + bw + 12, y, 132, 44), BTN_MUTED, "PLAY NOW", 0);
	}

	// carousel pips, bottom right: the live one is a long accent bar that fills
	{
		float x = r.x + r.w - 40, cy = r.y + r.h - 28;
		for (i = QWL_PROMOS - 1; i >= 0; i--) {
			qbool sel = (i == promo_sel), hot = (UI_Hover() == HIT_PROMO0 + i);
			float w;
			pip_w[i] = UI_Ease(pip_w[i] ? pip_w[i] : 10, sel ? 34.0f : 10.0f, dt, 9.0f);
			w = pip_w[i];
			x -= w;
			UI_NineSlice(Rect(x, cy - 3, w, 6), 3, "rr-white", sel ? 0.25f : hot ? 0.7f : 0.35f);
			if (sel && w > 12) {
				float k = (float)min(1.0, (curtime - promo_t0) / PROMO_SECS);
				UI_NineSlice(Rect(x, cy - 3, max(6.0f, w * k), 6), 3, "rr-accent", 1.0f);
			}
			UI_Region(HIT_PROMO0 + i, Rect(x - 4, cy - 10, w + 8, 20));
			x -= 8;
		}
	}
}

// Each category has its own colour across the shop row (tint, strip, label,
// hover rim): gfx/qwl/shop-tint-<tint>, rim-<tint>, rr-<tint>.
typedef struct { const char *name, *kind, *art, *price, *tint; unsigned hex; } qwl_shop_tile_t;
static const qwl_shop_tile_t shop_tiles[] = {
	{ "BLOOD MOON RISING", "PREMIUM COVER",   "land-card-0", "24,000", "gold",   0xf5b21a },
	{ "RICTUS",            "LIVING COVER",    "land-card-1", "9,000",  "violet", 0xb06bff },
	{ "BLACK HOLE",        "SIGNATURE FRAME", "land-card-2", "12,000", "blue",   0x3b9dff },
	{ "RECRUIT PORTRAITS", "AVATARS",         "land-card-3", "2,000",  "teal",   0x58e5d4 },
};

static void Draw_ShopRow(qwl_rect_t r)
{
	qwl_rect_t head = RCutTop(&r, 22, 20);
	int i, n = (int)(sizeof(shop_tiles) / sizeof(shop_tiles[0]));
	Draw_SectionHead(head, "SHOP", "VIEW ALL", HIT_SHOP_ALL);
	for (i = 0; i < n; i++) {
		qwl_rect_t c = RCol(r, n, 16, i), art;
		qbool hot = (UI_Hover() == HIT_SHOPTILE0 + i);
		const qwl_shop_tile_t *st = &shop_tiles[i];
		qwl_text_t name = THead(13, COL_WHITE), kind = TLabel(8, QWL_RGB(st->hex, 255)), price = THead(13, COL_GOLD);
		qwl_rect_t tile;
		UI_Region(HIT_SHOPTILE0 + i, c);
		c = ROffset(c, 0, hot ? -3.0f : 0.0f);
		tile = c;
		UI_Panel(c, PANEL_RAISED);
		UI_Pic(c, va("shop-tint-%s", st->tint), hot ? 1.0f : 0.75f);       // category tint, rising from the bottom
		art = RCutTop(&c, c.w * 0.5625f, 0);
		UI_Pic(RInset(art, 4), st->art, hot ? 1.0f : 0.9f);
		UI_NineSlice(Rect(art.x + 14, art.y + art.h + 2, 28, 3), 1.5f, va("rr-%s", st->tint), 1.0f);   // category strip
		if (hot) UI_NineSlice(tile, 14, va("rim-%s", st->tint), 0.9f);
		c = RInsetXY(c, 14, 0);
		name.track = 0.04f;
		kind.track = 0.25f;
		UI_TextFit(c.x, c.y + 12, name, c.w, st->name);
		UI_TextAt(c.x, c.y + 31, kind, st->kind);
		UI_Pic(Rect(c.x + c.w - UI_TextWidth(price, shop_tiles[i].price) - 20, c.y + 25, 14, 14), "coin", 1.0f);
		UI_TextBox(Rect(c.x, c.y + 27, c.w, 0), price, HA_RIGHT, VA_TOP, shop_tiles[i].price);
	}
}

// ---------------------------------------------------------------------------
// UPCOMING (right column of HOME): tournaments, then scheduled matches.
// MOCK: these tables stand in for /api/tournaments and the schedule feed.
// Times are offsets from "now" so the column always looks current.

#define UP_CUP3 99999   // sentinel start: the fixed QWL Cup #3 date

typedef struct {
	const char *name, *format, *art;
	int start_min;            // minutes from now (negative = running)
	int teams, slots;
} qwl_up_tourney_t;

static const qwl_up_tourney_t up_tourneys[] = {
	{ "QWL CUP #3",          "4ON4  -  DOUBLE ELIM", "land-feature-tournament", UP_CUP3,              12, 16 },
	{ "DUEL MASTERS WEEKLY", "1ON1  -  SINGLE ELIM", "tile-1on1",               -35,                  32, 32 },
};

typedef struct {
	const char *a_tag, *a_name, *b_tag, *b_name;
	unsigned a_hex, b_hex;
	const char *mode;
	int start_min;            // minutes from now (negative = live)
	int a_score, b_score;     // shown when live
} qwl_up_match_t;

static const qwl_up_match_t up_matches[] = {
	{ "EW", "Ember Wolves", "NS", "Night Shift",  0xff5a3c, 0x5c8cff, "4ON4  -  CUP #2 FINAL", -14, 112, 98 },
	{ "IS", "Iron Saints",  "VR", "Void Runners", 0xc8cbd0, 0xa855f7, "2ON2",                 95,   0, 0 },
	{ "RS", "Red Static",   "QS", "Quad Squad",   0xee1133, 0x34d977, "4ON4  -  CLAN WAR",     260,  0, 0 },
	{ "GH", "Grave Hounds", "AX", "Axe Club",     0x58e5d4, 0xc1763d, "4ON4  -  CUP #3",       26 * 60 + 40, 0, 0 },
	{ "LB", "Lava Bros",    "FH", "Frag Harbour", 0xf5b400, 0x5c8cff, "2ON2",                 50 * 60 + 15, 0, 0 },
	{ "DM", "Deathmatch Co","RJ", "Rocket Jumpers",0xa855f7, 0xff3b1f, "4ON4  -  CUP #3",       74 * 60 + 30, 0, 0 },
};

// "LIVE", "IN 1H 35M", "TODAY 20:00", "TOMORROW 20:00", "SAT 11  -  19:00"
static const char *UpWhen(int start_min)
{
	static char buf[32];
	time_t now = time(NULL), t = now + (time_t)start_min * 60;
	struct tm lt, ln;
	if (start_min >= 6 * 60) t = (t + 900) / 1800 * 1800;   // mock schedules start on :00 / :30
	if (start_min == UP_CUP3) t = 1791738000;               // QWL Cup #3: Sun 11 Oct 19:00 CET, as on its slide
	lt = *localtime(&t); ln = *localtime(&now);
	static const char *wd[] = { "SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT" };
	if (start_min <= 0) return "LIVE";
	if (start_min < 6 * 60) {
		if (start_min >= 60) snprintf(buf, sizeof(buf), "IN %dH %02dM", start_min / 60, start_min % 60);
		else snprintf(buf, sizeof(buf), "IN %dM", start_min);
	}
	else if (lt.tm_yday == ln.tm_yday) snprintf(buf, sizeof(buf), "TODAY %02d:%02d", lt.tm_hour, lt.tm_min);
	else if (t - now < 48 * 3600 && (lt.tm_yday == ln.tm_yday + 1 || lt.tm_yday == 0)) snprintf(buf, sizeof(buf), "TOMORROW %02d:%02d", lt.tm_hour, lt.tm_min);
	else snprintf(buf, sizeof(buf), "%s %d  -  %02d:%02d", wd[lt.tm_wday], lt.tm_mday, lt.tm_hour, lt.tm_min);
	return buf;
}

// A clan badge: tinted disc, ring, tag letters.
static void Draw_TeamBadge(float cx, float cy, float r, const char *tag, unsigned hex)
{
	UI_Circle(cx, cy, r, QWL_RGB(0x16161c, 255));
	UI_Ring(cx, cy, r, 1.8f, QWL_RGB(hex, 230));
	UI_TextBox(Rect(cx - r, cy - r, 2 * r, 2 * r), THead(r * 0.82f, QWL_RGB(hex, 255)), HA_CENTER, VA_MIDDLE, tag);
}

static void Draw_LivePill(float x, float y)
{
	float pulse = 0.5f + 0.5f * (float)sin(curtime * 4.0);
	qwl_text_t t = TLabel(8, COL_WHITE);
	t.track = 0.25f;
	UI_NineSlice(Rect(x, y, 46, 16), 5, "rr-accent", 1.0f);
	UI_Circle(x + 9, y + 8, 2.6f, QWL_RGB(0xffffff, (int)(150 + 105 * pulse)));
	UI_TextBox(Rect(x + 16, y, 30, 16), t, HA_LEFT, VA_MIDDLE, "LIVE");
}

static void Draw_UpTourney(qwl_rect_t box, const qwl_up_tourney_t *t, int id)
{
	qbool hot = (UI_Hover() == id), live = t->start_min <= 0;
	qwl_rect_t c = RInset(box, 10), art = RCutLeft(&c, 92, 14);
	qwl_text_t name = THead(15, COL_WHITE), meta = TLabel(8, COL_FG_DIM);
	float k = t->slots ? (float)t->teams / t->slots : 0;

	UI_NineSlice(box, 12, hot ? "rr-surface-3" : "rr-surface-2-grad", hot ? 0.9f : 0.7f);
	if (hot) UI_NineSlice(box, 12, "rim-accent", 0.8f);
	UI_Pic(art, t->art, 1.0f);
	name.track = 0.03f;
	meta.track = 0.2f;
	UI_TextFit(c.x, c.y + 4, name, c.w - 62, t->name);
	UI_TextAt(c.x, c.y + 23, meta, t->format);
	if (live) {
		Draw_LivePill(c.x + c.w - 46, c.y);
		UI_TextAt(c.x, c.y + 40, TS(F_DISPLAY, 11, 0.05f, COL_ACCENT_HOT), va("ROUND OF 16  -  %d PLAYERS", t->teams));
	}
	else {
		qwl_text_t su = TLabel(8, hot ? COL_WHITE : COL_ACCENT);
		su.track = 0.25f;
		UI_NineSlice(Rect(c.x + c.w - 58, c.y, 58, 16), 5, hot ? "rr-accent" : "rr-accent-dim", 1.0f);
		UI_TextBox(Rect(c.x + c.w - 58, c.y, 58, 16), su, HA_CENTER, VA_MIDDLE, "SIGN UP");
		UI_TextAt(c.x, c.y + 38, TS(F_DISPLAY, 11, 0.05f, COL_GOLD), UpWhen(t->start_min));
		UI_TextBox(Rect(c.x, c.y + 38, c.w, 0), TLabel(8, COL_FG_2), HA_RIGHT, VA_TOP, va("%d / %d", t->teams, t->slots));
		UI_NineSlice(Rect(c.x, c.y + c.h - 4, c.w, 4), 2, "rr-surface-3", 1.0f);
		UI_NineSlice(Rect(c.x, c.y + c.h - 4, max(4.0f, c.w * k), 4), 2, "rr-accent", 1.0f);
	}
	UI_Region(id, box);
}

static void Draw_UpMatch(qwl_rect_t row, const qwl_up_match_t *m, int id)
{
	qbool hot = (UI_Hover() == id), live = m->start_min <= 0;
	qwl_text_t nm = TBody(12, COL_FG), when = TLabel(8, COL_FG_2), mode = TLabel(8, COL_FG_DIM);
	float cy, half = row.w / 2;

	if (live) {
		UI_NineSlice(RInsetXY(row, -10, 0), 10, "rr-accent-dim", 0.9f);
		UI_NineSlice(RInsetXY(row, -10, 0), 10, "rim-accent", 0.5f);
	}
	else if (hot) {
		UI_NineSlice(RInsetXY(row, -10, 0), 10, "rr-surface-3", 0.7f);
	}

	// top line: when / mode
	when.track = mode.track = 0.2f;
	if (live) Draw_LivePill(row.x, row.y + 7);
	else UI_TextBox(Rect(row.x, row.y + 7, 0, 16), when, HA_LEFT, VA_MIDDLE, UpWhen(m->start_min));
	UI_TextBox(Rect(row.x, row.y + 7, row.w, 16), mode, HA_RIGHT, VA_MIDDLE, m->mode);

	// teams: badge name  [score | VS]  name badge
	cy = row.y + row.h - 19;
	Draw_TeamBadge(row.x + 12, cy, 12, m->a_tag, m->a_hex);
	UI_TextFit(row.x + 30, cy - UI_CapHeight(nm) / 2, nm, half - 60, m->a_name);
	if (live) UI_TextBox(Rect(row.x + half - 32, cy - 8, 64, 16), THead(16, COL_WHITE), HA_CENTER, VA_MIDDLE, va("%d : %d", m->a_score, m->b_score));
	else UI_TextBox(Rect(row.x + half - 20, cy - 8, 40, 16), TLabel(9, COL_FG_DIM), HA_CENTER, VA_MIDDLE, "VS");
	UI_TextBox(Rect(row.x + half + 30, cy - 8, half - 60, 16), nm, HA_RIGHT, VA_MIDDLE, m->b_name);
	Draw_TeamBadge(row.x + row.w - 12, cy, 12, m->b_tag, m->b_hex);
	UI_Region(id, RInsetXY(row, -10, 0));
}

static void Draw_Upcoming(qwl_rect_t r)
{
	qwl_rect_t head = RCutTop(&r, 22, 20), in;
	qwl_text_t sub = TLabel(9, COL_FG_DIM);
	int i, nt = (int)(sizeof(up_tourneys) / sizeof(up_tourneys[0])), nm = (int)(sizeof(up_matches) / sizeof(up_matches[0]));

	Draw_SectionHead(head, "UPCOMING", "SCHEDULE", HIT_UPC_ALL);
	UI_Panel(r, PANEL_RAISED);
	in = RInset(r, 20);
	sub.track = 0.3f;

	UI_TextBox(RCutTop(&in, 12, 14), sub, HA_LEFT, VA_MIDDLE, "TOURNAMENTS");
	for (i = 0; i < nt; i++) {
		Draw_UpTourney(RCutTop(&in, 82, 10), &up_tourneys[i], HIT_UPC_T0 + i);
	}
	in.y += 12; in.h -= 12;
	UI_TextBox(RCutTop(&in, 12, 10), sub, HA_LEFT, VA_MIDDLE, "MATCHES");
	for (i = 0; i < nm && in.h >= 62; i++) {
		qwl_rect_t row = RInsetXY(RCutTop(&in, 62, 6), 10, 0);
		Draw_UpMatch(row, &up_matches[i], HIT_UPC_M0 + i);
		if (i > 0 || up_matches[0].start_min > 0) UI_Fill(Rect(row.x, row.y - 3, row.w, 1), QWL_RGB(QWL_HEX_BORDER, i ? 130 : 0));
	}
}

/*
The start page, laid out like Blizzard's launchers (Battle.net / Diablo IV):
a featured panel (the shop carousel) and a shop row in a wide left column,
patch notes in a column on the right. Everything sits in rounded panels on
the page ground; nothing is stacked full-width.
*/
static void Draw_Home(float dt)
{
	float m = max(48.0f, CW * 0.05f);
	qwl_rect_t page = Rect(m, BAR_H + 36, CW - 2 * m, CH - BAR_H - 36 - 37 - 28);
	qwl_rect_t right = RCutRight(&page, min(440.0f, max(340.0f, page.w * 0.29f)), 28);
	float tile_w = (page.w - 3 * 16) / 4;
	qwl_rect_t shop = RCutBottom(&page, 22 + 20 + tile_w * 0.5625f + 52, 32);

	Draw_Featured(page, dt);
	Draw_ShopRow(shop);
	Draw_Upcoming(right);
}

// ---------------------------------------------------------------------------
// drawing — PLAY (frontend /play)

// ladder plaque: points / record / games / tier / win rate / streak / place.
// Points + tier are live (me.elo); the rest is mock until the stats hook-up.
static void Draw_Stats(qwl_rect_t r)
{
	qwl_me_t me = QWL_API_Me();
	const qwl_mode_t *m = &qwl_mock_modes[mode_sel];
	int ti = TierFor(me.elo);
	float cx = r.x + r.w / 2;

	UI_Plate(r, "plate-plaque", 1.0f);
	if (!LookFor(tiers[ti].name)) {
		UI_Pic(Rect(cx - 70, r.y - 70, 140, 140), va("bloom-%s", tiers[ti].name), 0.85f);
	}
	Draw_TierBadge(Rect(cx - 27, r.y - 29, 54, 54), ti, true);   // medal centred on the top edge

	UI_Stat(RCol(r, 8, 0, 0), "POINTS", FmtThousands(me.elo), COL_FG);
	{
		// record: wins green, losses red, as three runs centred together
		qwl_rect_t c = RCol(r, 8, 0, 1);
		qwl_text_t l = TLabel(TS_LABEL, COL_FG_DIM), v = THead(TS_TITLE, COL_WIN);
		float gap = 7, top = c.y + (c.h - (UI_CapHeight(l) + gap + UI_CapHeight(v))) / 2;
		float w = UI_TextWidth(v, "24-14"), x = c.x + (c.w - w) / 2;
		UI_TextBox(Rect(c.x, top, c.w, 0), l, HA_CENTER, VA_TOP, "RECORD");
		top += UI_CapHeight(l) + gap;
		x += UI_TextAt(x, top, v, "24");
		v.color = COL_FG_DIM; x += UI_TextAt(x, top, v, "-");
		v.color = COL_LOSS;   UI_TextAt(x, top, v, "14");
	}
	UI_Stat(RCol(r, 8, 0, 2), "GAMES", "38", COL_FG);
	{
		// tier name over the ladder it belongs to, across the two centre cells
		qwl_rect_t c = Rect(RCol(r, 8, 0, 3).x, r.y + 24, r.w / 4, r.h - 24); // below the medal
		qwl_text_t name = THead(TS_TITLE, QWL_RGB(tiers[ti].hex, 255)), sub = TLabel(TS_MICRO, COL_FG_DIM);
		float gap = 7, top = c.y + (c.h - (UI_CapHeight(name) + gap + UI_CapHeight(sub))) / 2;
		sub.track = 0.25f;
		UI_TextBox(Rect(c.x, top, c.w, 0), name, HA_CENTER, VA_TOP, tiers[ti].label);
		UI_TextBox(Rect(c.x, top + UI_CapHeight(name) + gap, c.w, 0), sub, HA_CENTER, VA_TOP,
		           va("%s  -  EUROPE LADDER", m->label));
	}
	UI_Stat(RCol(r, 8, 0, 5), "WIN RATE", "63%", COL_FG);
	UI_Stat(RCol(r, 8, 0, 6), "STREAK",   "-",   COL_FG_DIM);
	UI_Stat(RCol(r, 8, 0, 7), "PLACE",    "#3",  COL_FG);
}

// Identity card: cover art, avatar ringed in the tier colour, nick.
static void Draw_Identity(qwl_rect_t r)
{
	// the same card as the profile page, with what the account has equipped
	qwl_me_t me = QWL_API_Me();
	qwl_card_t c;
	c.name = me.username; c.avatar = me.avatar_id; c.cover = me.cover_id; c.frame = me.frame_id; c.online = true;
	UI_Pic(Rect(r.x + r.w / 2 - 170, r.y - 80, 340, 340), "bloom-accent", 0.3f);
	UI_ProfileCard(r, &c);
}

static void Draw_RegionPanel(qwl_rect_t r)
{
	qwl_rect_t in = RInset(r, SP_4), row;
	UI_Panel(r, PANEL_RAISED);
	UI_SectionLabel(in.x, in.y + 4, "EUROPE");
	// one server for now; the real list comes with the region hook-up
	row = Rect(in.x, in.y + 26, in.w, 24);
	UI_NineSlice(row, 6, "rr-accent-dim", 1.0f);
	UI_Pic(Rect(row.x + 8, row.y + 7, 14, 9), "flag-se", 1.0f);
	UI_TextBox(Rect(row.x + 30, row.y, 0, row.h), THead(11, COL_FG), HA_LEFT, VA_MIDDLE, "STOCKHOLM");
	UI_NineSlice(Rect(row.x + row.w - 22, row.y + 5, 14, 14), 4, "rr-accent", 1.0f);
	UI_Pic(Rect(row.x + row.w - 20, row.y + 7, 10, 10), "icon-check", 1.0f);
	UI_Region(HIT_SERVER, row);
}

// Which modes the grid shows: solo (5 + TBA) or premade (2 + TBA).
static int GridModes(int *out)
{
	int n = 0, i;
	for (i = 0; i < QWL_MODES; i++) {
		if (qwl_mock_modes[i].arranged == premade) out[n++] = i;
	}
	return n;
}

static void Draw_ModeTile(int slot, int mi, qwl_rect_t r, float dt)
{
	const qwl_mode_t *m = &qwl_mock_modes[mi];
	qbool sel = (mi == mode_sel), hot = (UI_Hover() == HIT_MODE0 + slot);
	qwl_text_t label = THead(TS_TITLE, sel ? COL_ACCENT : COL_FG);
	float lift;

	mode_anim[mi] = UI_Ease(mode_anim[mi], sel ? 1.0f : 0.0f, dt, 12.0f);
	hover_anim[mi] = UI_Ease(hover_anim[mi], (hot && !sel) ? 1.0f : 0.0f, dt, 14.0f);
	lift = 3.0f * mode_anim[mi] + 2.0f * hover_anim[mi];
	UI_Region(HIT_MODE0 + slot, r);   // hit area doesn't move with the lift
	r = ROffset(r, 0, -lift);

	if (mode_anim[mi] > 0.01f) {
		UI_Pic(Rect(r.x - r.w * 0.1f, r.y + r.h - 8, r.w * 1.2f, 22), "glow-line", 0.8f * mode_anim[mi]);
	}
	UI_Pic(r, m->art, sel ? 1.0f : 0.78f + 0.15f * hover_anim[mi]);
	if (mode_anim[mi] > 0.01f) {
		UI_NineSlice(RInset(r, -1), 13, "rim-accent", mode_anim[mi]);
	}
	else {
	}

	UI_Pill(r.x + 8, r.y + 8, "users", va("%d", m->queued), COL_FG_2, NULL);
	{
		float cx = r.x + r.w - 18, cy = r.y + 17;
		if (sel) {
			UI_Circle(cx, cy, 10, COL_ACCENT);
			UI_Pic(Rect(cx - 6, cy - 6, 12, 12), "icon-check", 1.0f);
		}
		else {
			UI_Circle(cx, cy, 10, QWL_RGB(0x08080a, 190));
			UI_Ring(cx, cy, 10, 1.0f, COL_BORDER_STRONG);
			UI_Pic(Rect(cx - 6, cy - 6, 12, 12), "icon-plus", 0.9f);
		}
	}
	UI_TextAt(r.x + 10, r.y + r.h - 31, label, m->label);
	UI_TextFit(r.x + 10, r.y + r.h - 12, TBody(9, COL_FG_DIM), r.w - 20, m->desc);
}

static void Draw_TbaTile(qwl_rect_t r)
{
	UI_Panel(r, PANEL_GHOST);
	UI_Pill(r.x + 8, r.y + 8, "flame", "COOKING", COL_FG_2, NULL);
	UI_TextBox(Rect(r.x, r.y + 4, r.w - 14, r.h - 8), TS(F_DISPLAY, 48, 0, QWL_RGB(0x3a3a45, 150)), HA_RIGHT, VA_TOP, "?");
	UI_TextAt(r.x + 10, r.y + r.h - 31, THead(TS_TITLE, COL_FG_DIM), "TBA");
	UI_TextFit(r.x + 10, r.y + r.h - 12, TBody(9, COL_FG_FAINT), r.w - 20, "Who knows what's cooking...");
}

// Segmented solo / premade switch; returns its width.
static float Draw_Segmented(float x, float y)
{
	qwl_text_t t = TLabel(10, COL_FG_2);
	float sw, pw, h = 26;
	t.track = 0.15f;
	sw = UI_TextWidth(t, "SOLO") + 24;
	pw = UI_TextWidth(t, "PREMADE TEAM") + 24;
	UI_Panel(Rect(x, y, sw + pw + 8, h), PANEL_RAISED);
	UI_NineSlice(Rect(premade ? x + 4 + sw : x + 4, y + 4, premade ? pw : sw, h - 8), 7, "rr-accent", 1.0f);
	t.color = premade ? COL_FG_2 : COL_WHITE;
	UI_TextBox(Rect(x + 4, y, sw, h), t, HA_CENTER, VA_MIDDLE, "SOLO");
	t.color = premade ? COL_WHITE : COL_FG_2;
	UI_TextBox(Rect(x + 4 + sw, y, pw, h), t, HA_CENTER, VA_MIDDLE, "PREMADE TEAM");
	UI_Region(HIT_SOLO, Rect(x, y, sw + 4, h));
	UI_Region(HIT_PREMADE, Rect(x + 4 + sw, y, pw + 4, h));
	return sw + pw + 8;
}

static void Draw_Modes(qwl_rect_t r, float dt)
{
	int grid[QWL_MODES], n = GridModes(grid), i;
	qwl_rect_t head = RCutTop(&r, 26, 10);

	Draw_Segmented(head.x, head.y);
	{
		// season maps (web-only for now)
		qwl_rect_t b = RCutRight(&head, 120, 0);
		qwl_text_t t = TLabel(10, COL_FG_2);
		t.track = 0.15f;
		UI_Panel(b, PANEL_RAISED);
		UI_Pic(Rect(b.x + 12, b.y + 7, 12, 12), "icon-map", 1.0f);
		UI_TextBox(Rect(b.x + 30, b.y, 0, b.h), t, HA_LEFT, VA_MIDDLE, "SEASON MAPS");
		UI_Pic(Rect(b.x + b.w - 20, b.y + 7, 12, 12), "icon-chevron", 0.8f);
		UI_Region(HIT_MAPS, b);
	}
	for (i = 0; i < 6; i++) {
		qwl_rect_t c = RCell(r, 3, 2, 10, i);
		if (i < n) Draw_ModeTile(i, grid[i], c, dt);
		else if (i == n) Draw_TbaTile(c);
	}
}

static void Draw_Queue(qwl_rect_t r)
{
	const qwl_mode_t *m = &qwl_mock_modes[mode_sel];
	double el = curtime - qstamp;
	float pulse = 0.5f + 0.5f * (float)sin(curtime * 3.0);
	qwl_rect_t in = RInset(r, SP_4);
	qwl_rect_t head = RCutTop(&in, 10, 14), count = RCutTop(&in, 22, 12), box = RCutTop(&in, 56, 0);
	qwl_rect_t btn = RCutBottom(&in, 50, 0);
	const char *state_txt = (qstate == Q_IDLE) ? "EMPTY" : (qstate == Q_SEARCHING) ? "SEARCHING" : "MATCHED";
	color_t state_col = (qstate == Q_IDLE) ? COL_FG_DIM : COL_WIN;
	qwl_text_t lab = TLabel(TS_LABEL, COL_FG_DIM);
	int players = m->queued + (qstate != Q_IDLE);

	UI_Panel(r, PANEL_RAISED);
	UI_TextBox(head, lab, HA_LEFT, VA_MIDDLE, "QUEUE  -  EUROPE");
	lab.color = state_col;
	{
		float sw = UI_TextWidth(lab, state_txt);
		UI_TextBox(head, lab, HA_RIGHT, VA_MIDDLE, state_txt);
		UI_Circle(head.x + head.w - sw - 9, head.y + head.h / 2, 2.5f, state_col);
	}
	{
		qwl_text_t big = TS(F_DISPLAY, 22, 0, COL_FG);
		float w = UI_TextWidth(big, va("%d", players));
		UI_TextBox(count, big, HA_LEFT, VA_MIDDLE, va("%d", players));
		UI_TextBox(Rect(count.x + w + 8, count.y, 0, count.h), TBody(11, COL_FG_2), HA_LEFT, VA_MIDDLE,
		           va("players searching %s", m->label));
	}

	UI_Panel(box, PANEL_SUNKEN);
	box = RInsetXY(box, 12, 10);
	if (qstate == Q_FOUND || qstate == Q_READY || qstate == Q_CONNECTING) {
		qwl_text_t k = TLabel(TS_MICRO, COL_WIN), n = THead(14, COL_FG);
		float x = box.x;
		k.track = 0.25f;
		UI_TextAt(box.x, box.y + 2, k, "MATCH FOUND");
		x += UI_TextAt(x, box.y + 15, n, MyName()) + 8;
		x += UI_TextAt(x, box.y + 18, TBody(10, COL_FG_DIM), "vs") + 8;
		UI_TextAt(x, box.y + 15, n, "GRIM");
		UI_TextAt(box.x, box.y + 32, TBody(9, COL_FG_DIM), "1902 pts  -  #8  -  met 4 times, 2 - 2");
	}
	else {
		qwl_text_t k = TLabel(TS_MICRO, COL_FG_DIM), v = THead(10, COL_FG);
		k.track = 0.25f; v.track = 0.1f;
		UI_TextAt(box.x, box.y + 2, k, qstate == Q_IDLE ? "NOBODY ON YOUR SERVERS YET" : "LOOKING FOR OPPONENTS");
		UI_TextAt(box.x, box.y + 16, v, "1 OF 1 SERVERS ACCEPTED");
		UI_TextBox(Rect(box.x, box.y + 16, box.w, 0), v, HA_RIGHT, VA_TOP, "0 / 2");
		UI_Fill(Rect(box.x, box.y + 32, box.w, 2), COL_BORDER);
	}

	switch (qstate) {
		case Q_IDLE:
			UI_Button(HIT_PRIMARY, btn, BTN_PRIMARY, "FIND MATCH", 0.3f + 0.15f * pulse);
			break;
		case Q_SEARCHING:
			UI_Button(HIT_PRIMARY, btn, BTN_PRIMARY, va("SEARCHING   %s", FmtClock(el)), 0.35f + 0.35f * pulse);
			break;
		case Q_FOUND: {
			float left = (float)(MOCK_READY_SECS - el);
			UI_Button(HIT_PRIMARY, btn, BTN_PRIMARY, "READY", 0.4f + 0.3f * pulse);
			UI_Fill(Rect(btn.x + 14, btn.y + btn.h - 5, (btn.w - 28) * (left / (float)MOCK_READY_SECS), 2), QWL_RGB(0xffffff, 200));
			break;
		}
		case Q_READY:
			UI_Button(HIT_PRIMARY, btn, BTN_MUTED, "WAITING FOR OPPONENT", 0);
			break;
		case Q_CONNECTING:
			UI_Button(HIT_PRIMARY, btn, BTN_MUTED, "CONNECTING", 0);
			break;
	}
}

static void Draw_Play(float dt)
{
	// columns of the bottom row, centred as a block
	const float col_region = 234, col_modes = 456, col_queue = 217, gap = 10, row_h = 196;
	float total = col_region + col_modes + col_queue + 2 * gap;
	qwl_rect_t page = Rect((CW - total) / 2, BAR_H, total, CH - BAR_H - 37);
	qwl_rect_t row, plaque, card;

	if (login_pass.text[0]) {
		// never keep a password around once we're in
		memset(login_pass.text, 0, sizeof(login_pass.text));
		login_pass.pos = 0;
	}
	RCutBottom(&page, SP_6, 0);                        // air above the footer
	row = RCutBottom(&page, row_h, SP_8);             // and between the row and the card
	UI_Kicker(CW / 2, page.y + 42, "SEASON 1   -   EUROPE   -   BEST OF 3");
	plaque = Rect(CW / 2 - 316, page.y + 98, 632, 62);
	card = RCentered(Rect(page.x, plaque.y + plaque.h, page.w, page.y + page.h - (plaque.y + plaque.h)), 130, 174);

	Draw_Stats(plaque);
	Draw_Identity(card);
	Draw_RegionPanel(RCutLeft(&row, col_region, gap));
	Draw_Queue(RCutRight(&row, col_queue, gap));
	Draw_Modes(row, dt);
}

// ---------------------------------------------------------------------------
// drawing — LADDER / SHOP / PROFILE

// ---------------------------------------------------------------------------
// page transitions: the outgoing page eases out sideways and fades fast; the
// incoming one follows a beat later from the side of the bar it was picked
// on, decelerating into place. Pages can stagger their own parts off
// PageClock() (seconds since the incoming page started to arrive).

#define PG_OUT   0.20f
#define PG_IN_AT 0.10f
#define PG_IN    0.60f

static qwl_tab_t page_prev = TAB_HOME;
static double    page_t0 = -10;

static void Ladder_Enter(void);

// Left-to-right position in the top bar: pages slide in from where they sit.
static int PageOrder(qwl_tab_t t)
{
	switch (t) {
		case TAB_HOME:    return 0;
		case TAB_PROFILE: return 1;
		case TAB_LADDER:  return 2;
		case TAB_SHOP:    return 3;
		case TAB_CLANS:   return 4;
		case TAB_CLIPS:   return 6;
		case TAB_MATCH:   return 8;
		case TAB_TOURN:   return 5;
		case TAB_SETTINGS: return 7;   // the cog, far right
		default:          return 4;   // PLAY, centre of the bar
	}
}

static void Page_Reset(qwl_tab_t t);

static void Page_Go(qwl_tab_t t)
{
	if (t == tab) {
		return;
	}
	page_prev = tab;
	tab = t;
	page_t0 = curtime;
	if (t == TAB_LADDER) Ladder_Enter();
	Page_Reset(t);
}

static float PageTime(void)
{
	if (qwl_page_time.value >= 0) return qwl_page_time.value;
	if (qwl_autoshot.integer) return 10;   // screenshots: settled pages, whatever the frame rate
	return (float)(curtime - page_t0);
}

static float PageClock(void) { return PageTime() - PG_IN_AT; }

// ---------------------------------------------------------------------------
// drawing — LADDER (frontend /ladder): header, mode tabs, a podium for the
// top three with your standing under it, and the table from #4 down.

static int    ladder_mode = 0;          // index into qwl_mock_modes
static double ladder_t0 = 0;            // rows' entrance clock: page enter or mode change
static float  ladder_scroll = 0, ladder_scroll_to = 0;   // rows scrolled off the top
static int    ladder_scroll_max = 0;
static float  lmode_x = -1, lmode_w = 0;  // mode tab underline, eased
static char   lrow_names[24][40];       // who the row regions point at
static char   lpod_names[3][40];

static void Ladder_Restart(void)
{
	ladder_t0 = curtime;
	ladder_scroll = ladder_scroll_to = 0;
}

static void Ladder_Enter(void)
{
	Ladder_Restart();
	ladder_t0 = curtime + PG_IN_AT;     // in step with the page's own arrival
}

static void Ladder_Mode(int m)
{
	m = (m + QWL_MODES) % QWL_MODES;
	if (m != ladder_mode) {
		ladder_mode = m;
		Ladder_Restart();
		S_LocalSound("misc/menu1.wav");
	}
}

static float LadderClock(void)
{
	return (qwl_page_time.value >= 0 || qwl_autoshot.integer) ? PageClock() : (float)(curtime - ladder_t0);
}

// Element i's entrance: 0..1, staggered `step` seconds apart.
static float LadderIn(int i, float step, float dur)
{
	return EaseOutQuint(Clamp01((LadderClock() - i * step) / dur));
}

// The same for the page's frame (header, mode tabs): it runs off the page's
// arrival only, so switching modes leaves it standing still.
static float HeaderIn(int i, float step, float dur)
{
	return EaseOutQuint(Clamp01((PageClock() - i * step) / dur));
}

static float PushAlpha(float a) { return Draw_MultiplyOverallAlpha(a); }
static void  PopAlpha(float old) { Draw_SetOverallAlpha(old); }

static const char *known_flags[] = { "se", "fi", "dk", "no", "is", "nl", "de", "ru", "ee", "lt", "hu", "at", "pl", "ua", "fr", "it", "be", "ie" };

// A small flag (or the country code when we have no art); returns its width.
static float Draw_Flag(float x, float cy, const char *cc)
{
	char lc[4] = { 0 };
	int i;
	if (!cc || !cc[0]) return 0;
	for (i = 0; i < 2 && cc[i]; i++) lc[i] = (char)tolower((unsigned char)cc[i]);
	for (i = 0; i < (int)(sizeof(known_flags) / sizeof(known_flags[0])); i++) {
		if (!strcmp(lc, known_flags[i])) {
			UI_Pic(Rect(x, cy - 5.5f, 17.6f, 11), va("flag-%s", lc), 1.0f);
			return 17.6f;
		}
	}
	{
		qwl_text_t t = TLabel(7, COL_FG_DIM);
		float w = UI_TextWidth(t, UI_Upper(cc)) + 8;
		UI_NineSlice(Rect(x, cy - 6, w, 12), 3, "rr-surface-3", 1.0f);
		UI_TextBox(Rect(x, cy - 6, w, 12), t, HA_CENTER, VA_MIDDLE, UI_Upper(cc));
		return w;
	}
}

// Last results, oldest first, as tinted W / L chips.
static void Draw_FormPips(float x, float cy, float sz, const char *form)
{
	int i;
	for (i = 0; i < 5; i++) {
		qwl_rect_t p = Rect(x + i * (sz + 4), cy - sz / 2, sz, sz);
		char f = form[i];
		qwl_text_t t = TLabel(sz * 0.42f, f == 'W' ? COL_WIN : COL_LOSS);
		t.track = 0;
		if (f != 'W' && f != 'L') {
			UI_NineSlice(p, 4, "rr-surface-3", 0.5f);
			continue;
		}
		UI_NineSlice(p, 4, f == 'W' ? "rr-win-dim" : "rr-loss-dim", 1.0f);
		UI_NineSlice(p, 4, f == 'W' ? "rim-win-soft" : "rim-loss-soft", 0.8f);
		UI_TextBox(p, t, HA_CENTER, VA_MIDDLE, f == 'W' ? "W" : "L");
	}
}

static int WinRate(const qwl_lrow_t *r)
{
	int g = r->wins + r->losses;
	return g ? (int)(100.0f * r->wins / g + 0.5f) : 0;
}

static color_t RankColor(int rank)
{
	return rank == 1 ? COL_GOLD : rank == 2 ? QWL_RGB(0xd4d8de, 255) : rank == 3 ? QWL_RGB(0xd08a52, 255) : COL_FG;
}

// "YOU" tag after a name.
static void Draw_YouTag(float x, float cy)
{
	qwl_text_t t = TLabel(7, COL_WHITE);
	t.track = 0.12f;
	UI_NineSlice(Rect(x, cy - 6.5f, UI_TextWidth(t, "YOU") + 10, 13), 3, "rr-accent", 1.0f);
	UI_TextBox(Rect(x, cy - 6.5f, UI_TextWidth(t, "YOU") + 10, 13), t, HA_CENTER, VA_MIDDLE, "YOU");
}

// Name, flag and YOU tag on one line, cap line at y; returns the width.
static float Draw_NameLine(float x, float y, qwl_text_t t, const char *name, const char *cc, qbool me)
{
	float w = UI_TextAt(x, y, t, name), cy = y + UI_CapHeight(t) / 2;
	w += 7;
	w += Draw_Flag(x + w, cy, cc);
	if (me) {
		w += 6;
		Draw_YouTag(x + w, cy);
	}
	return w;
}

// One of the top three: the player's own profile card (cover, frame,
// portrait, name) standing on a plate with rank, points, tier and record.
static void Draw_PodiumSlot(int id, qwl_rect_t card, const qwl_lrow_t *p, int rank, qbool me, float e)
{
	static const char *glow[] = { "bloom-gold", "bloom-silver", "bloom-bronze" };
	qwl_rect_t plate = Rect(card.x, card.y + card.h + 10, card.w, 74);
	Seed_Player(p->name, p->avatar, p->cover, p->frame);
	int ti = TierByElo(p->elo), games = p->wins + p->losses;
	qbool hot = UI_Hover() == id;
	qwl_card_t c;

	// the place's own light pooled under the card
	UI_Pic(RCentered(Rect(card.x, card.y + card.h * 0.55f, card.w, card.h), card.w * 2.2f, card.h * 1.5f), glow[rank - 1], (rank == 1 ? 0.32f : 0.2f) * e);
	c.name = p->name; c.avatar = p->avatar; c.cover = p->cover; c.frame = p->frame; c.online = false;
	UI_ProfileCard(card, &c);
	if (hot) UI_NineSlice(card, card.w * 16 / 300, "rim-accent-light", 0.5f);

	UI_NineSlice(plate, 10, me ? "rr-me-row" : hot ? "rr-surface-row-hot" : "rr-surface-grad", 1.0f);
	if (me) UI_NineSlice(plate, 10, "rim-accent", 0.75f);
	{
		qwl_text_t rk = THead(28, RankColor(rank)), pv = TS(F_DISPLAY, 22, 0.02f, COL_WHITE), pl = TLabel(7, COL_FG_DIM);
		qwl_text_t tl = TLabel(8, QWL_RGB(tiers[ti].hex, 255)), rec = TS(F_DISPLAY, 12, 0.02f, COL_FG_2);
		float x = plate.x + 14, y = plate.y + 14;
		pl.track = 0.3f; tl.track = 0.3f;
		UI_TextAt(x, y + 2, rk, va("#%d", rank));
		UI_TextBox(Rect(plate.x, y, plate.w - 14, 0), pv, HA_RIGHT, VA_TOP, FmtThousands((int)(p->elo * (0.6f + 0.4f * e))));
		UI_TextBox(Rect(plate.x, y + UI_CapHeight(pv) + 6, plate.w - 14, 0), pl, HA_RIGHT, VA_TOP,
		           p->has_delta && p->delta ? FmtDelta(p->delta) : "POINTS");
		y = plate.y + plate.h - 22;
		UI_Pic(Rect(x, y - 2, 15, 15), va("tier-%s", tiers[ti].name), 1.0f);
		UI_TextAt(x + 20, y + 2, tl, tiers[ti].label);
		UI_TextBox(Rect(plate.x, y + 1, plate.w - 14, 0), rec, HA_RIGHT, VA_TOP,
		           games ? va("%d-%d   %d%%", p->wins, p->losses, (int)(100.0f * p->wins / games + 0.5f)) : "-");
	}
	UI_Region(id, Rect(card.x, card.y, card.w, plate.y + plate.h - card.y));
}


// Column layout of the table, right to left.
typedef struct { float rank, avatar, name, form, wl, rate, pts, right; } qwl_lcols_t;

static qwl_lcols_t LadderCols(qwl_rect_t r)
{
	qwl_lcols_t c;
	c.right = r.x + r.w - 20;
	c.pts = c.right;                    // right-aligned
	c.rate = c.pts - 118;                 // right edges
	c.wl = c.rate - 92;
	c.form = c.wl - 70 - (5 * 16 + 4 * 4);   // left edge
	c.rank = r.x + 18;
	c.avatar = r.x + 66;
	c.name = c.avatar + 52;
	return c;
}

static void Draw_LadderRow(int id, qwl_rect_t row, const qwl_lrow_t *p, int rank, qbool me)
{
	qwl_lcols_t c = LadderCols(row);
	qbool hot = UI_Hover() == id;
	Seed_Player(p->name, p->avatar, p->cover, p->frame);
	int ti = TierByElo(p->elo);
	float cy = row.y + row.h / 2, av = row.h - 16;

	UI_NineSlice(row, 10, me ? "rr-me-row" : hot ? "rr-surface-row-hot" : "rr-surface-row", 1.0f);
	if (me) UI_NineSlice(row, 10, "rim-accent", 0.75f);
	else if (hot) UI_Fill(Rect(row.x, row.y + 10, 3, row.h - 20), COL_ACCENT);

	{
		qwl_text_t h = THead(12, COL_FG_DIM), n = THead(19, rank <= 3 ? RankColor(rank) : COL_WHITE);
		float w = UI_TextWidth(h, "#") + 1;
		UI_TextBox(Rect(c.rank, row.y, 0, row.h), h, HA_LEFT, VA_MIDDLE, "#");
		UI_TextBox(Rect(c.rank + w, row.y, 0, row.h), n, HA_LEFT, VA_MIDDLE, va("%d", rank));
	}
	UI_Avatar(Rect(c.avatar, cy - av / 2, av, av), p->avatar, 1.0f);
	{
		qwl_text_t nm = TS(F_DISPLAY, 15, 0.02f, COL_WHITE), tl = TLabel(8, QWL_RGB(tiers[ti].hex, 255));
		tl.track = 0.3f;
		Draw_NameLine(c.name, cy - 13, nm, p->name, p->country, me);
		UI_Pic(Rect(c.name, cy + 3, 13, 13), va("tier-%s", tiers[ti].name), 1.0f);
		UI_TextAt(c.name + 18, cy + 6, tl, tiers[ti].label);
	}
	Draw_FormPips(c.form, cy, 16, p->form);
	{
		qwl_text_t w = TS(F_DISPLAY, 14, 0.02f, COL_WIN), d = TS(F_DISPLAY, 14, 0, COL_FG_DIM), l = TS(F_DISPLAY, 14, 0.02f, COL_LOSS);
		const char *ws = va("%d", p->wins);
		char ls[12];
		float lw, dw = UI_TextWidth(d, "-") + 4, ww = UI_TextWidth(w, ws);
		snprintf(ls, sizeof(ls), "%d", p->losses);
		lw = UI_TextWidth(l, ls);
		UI_TextBox(Rect(c.wl - lw - dw - ww, row.y, ww, row.h), w, HA_LEFT, VA_MIDDLE, va("%d", p->wins));
		UI_TextBox(Rect(c.wl - lw - dw + 2, row.y, dw, row.h), d, HA_LEFT, VA_MIDDLE, "-");
		UI_TextBox(Rect(c.wl - lw, row.y, lw, row.h), l, HA_LEFT, VA_MIDDLE, ls);
	}
	UI_TextBox(Rect(c.rate - 80, row.y, 80, row.h), TS(F_DISPLAY, 14, 0.02f, COL_FG), HA_RIGHT, VA_MIDDLE, va("%d%%", WinRate(p)));
	{
		qwl_text_t pv = THead(18, COL_WHITE), pl = TLabel(7, COL_FG_DIM);
		pl.track = 0.3f;
		UI_TextBox(Rect(c.pts - 120, cy - 13, 120, 0), pv, HA_RIGHT, VA_TOP, FmtThousands(p->elo));
		if (p->has_delta && p->delta) {
			pl = TS(F_DISPLAY, 11, 0.04f, p->delta > 0 ? COL_WIN : COL_LOSS);
			UI_TextBox(Rect(c.pts - 120, cy + 7, 120, 0), pl, HA_RIGHT, VA_TOP, FmtDelta(p->delta));
		}
		else {
			UI_TextBox(Rect(c.pts - 120, cy + 7, 120, 0), pl, HA_RIGHT, VA_TOP, "POINTS");
		}
	}
	UI_Region(id, row);
}

// Placeholder row while the ladder loads: a sheen passes along it.
static void Draw_LadderSkeleton(qwl_rect_t row, int i)
{
	float ph = (float)fmod(curtime * 0.8 - i * 0.08, 1.4);
	UI_NineSlice(row, 10, "rr-surface-row", 1.0f);
	UI_Circle(row.x + 66 + (row.h - 16) / 2, row.y + row.h / 2, (row.h - 16) / 2, QWL_RGB(0x2e3040, 255));
	UI_NineSlice(Rect(row.x + 118, row.y + row.h / 2 - 11, 130, 9), 4, "rr-surface-3", 0.6f);
	UI_NineSlice(Rect(row.x + 118, row.y + row.h / 2 + 4, 80, 7), 3, "rr-surface-3", 0.4f);
	if (ph < 1.0f) {
		UI_Pic(Rect(row.x - 200 + (row.w + 400) * ph, row.y, 200, row.h), "glow-line", 0.12f);
	}
}

// The ranked table from #4 down, laid out on the page (the page scrolls);
// returns its height.
static float Draw_LadderTable(qwl_rect_t r, const qwl_ladder_t *L, const char *me_name)
{
	qwl_lcols_t c = LadderCols(r);
	const float row_h = 56, gap = 6, head_h = 24;
	int first = 3, n = L->state == QWL_LADDER_READY ? max(0, L->count - first) : 0, i, slot = 0;

	{
		qwl_text_t h = TLabel(8, COL_FG_DIM);
		h.track = 0.3f;
		UI_TextBox(Rect(c.rank, r.y, 0, 14), h, HA_LEFT, VA_MIDDLE, "#");
		UI_TextBox(Rect(c.avatar, r.y, 0, 14), h, HA_LEFT, VA_MIDDLE, "PLAYER");
		UI_TextBox(Rect(c.form, r.y, 0, 14), h, HA_LEFT, VA_MIDDLE, "LAST 5");
		UI_TextBox(Rect(c.wl - 80, r.y, 80, 14), h, HA_RIGHT, VA_MIDDLE, "W-L");
		UI_TextBox(Rect(c.rate - 80, r.y, 80, 14), h, HA_RIGHT, VA_MIDDLE, "WINRATE");
		UI_TextBox(Rect(c.pts - 80, r.y, 80, 14), h, HA_RIGHT, VA_MIDDLE, "POINTS");
	}
	r.y += head_h;

	if (L->state == QWL_LADDER_LOADING || L->state == QWL_LADDER_EMPTY) {
		for (i = 0; i < 6; i++) {
			float e = LadderIn(i, 0.045f, 0.5f), old = PushAlpha(e * (1 - i / 8.0f));
			Draw_LadderSkeleton(Rect(r.x + 40 * (1 - e), r.y + i * (row_h + gap), r.w, row_h), i);
			PopAlpha(old);
		}
		return head_h + 6 * (row_h + gap);
	}
	if (L->state == QWL_LADDER_FAILED) {
		UI_NineSlice(Rect(r.x, r.y, r.w, 90), 12, "rr-surface-row", 1.0f);
		UI_TextBox(Rect(r.x, r.y + 26, r.w, 0), THead(15, COL_FG), HA_CENTER, VA_TOP, "COULDN'T LOAD THE LADDER");
		UI_TextBox(Rect(r.x, r.y + 52, r.w, 0), TBody(11, COL_FG_DIM), HA_CENTER, VA_TOP, va("%s  -  retrying shortly", L->error));
		return head_h + 90;
	}
	if (n == 0) {
		float e = LadderIn(0, 0, 0.6f), old = PushAlpha(e);
		qwl_rect_t box = Rect(r.x, r.y + 20 * (1 - e), r.w, 120);
		UI_NineSlice(box, 12, "rr-surface-row", 1.0f);
		UI_TextBox(Rect(box.x, box.y + 36, box.w, 0), THead(16, COL_FG), HA_CENTER, VA_TOP,
		           L->count ? "THAT'S EVERYONE SO FAR" : "NO ONE ON THIS LADDER YET");
		UI_TextBox(Rect(box.x, box.y + 64, box.w, 0), TBody(11, COL_FG_DIM), HA_CENTER, VA_TOP,
		           va("Play %s to claim a spot.", qwl_mock_modes[ladder_mode].label));
		PopAlpha(old);
		return head_h + 120;
	}
	for (i = 0; i < n; i++) {
		float y = r.y + i * (row_h + gap), e, old;
		if (y + row_h < BAR_H || y > CH - 37) continue;                  // off screen
		e = LadderIn(min(i, 12), 0.04f, 0.55f);
		old = PushAlpha(e);
		if (slot < 23) {   // 23 is your pinned row
			strlcpy(lrow_names[slot], L->rows[first + i].name, sizeof(lrow_names[slot]));
			qwl_ui.inert = (y < BAR_H + 4 || y + row_h > CH - 37);       // half under the bars: not clickable
			Draw_LadderRow(HIT_LROW0 + slot, Rect(r.x + 48 * (1 - e), y, r.w, row_h), &L->rows[first + i], first + i + 1,
			               !strcasecmp(L->rows[first + i].name, me_name));
			qwl_ui.inert = false;
			slot++;
		}
		PopAlpha(old);
	}
	return head_h + n * (row_h + gap);
}

/*
Header after the web's /ladder (kicker, title, blurb, RANKINGS / STATISTICS,
mode tabs). Below it the top three stand on a podium as their profile cards,
#2 #1 #3 with #1 raised; your own standing under it; then the table from #4
down. The page scrolls like the profile. Everything arrives staggered:
header, then podium, then rows top to bottom.
*/
static void Draw_Ladder(float dt)
{
	float m = max(48.0f, CW * 0.05f), top;
	qwl_rect_t page;
	qwl_ladder_t L;
	qwl_me_t me = QWL_API_Me();
	const qwl_mode_t *mode = &qwl_mock_modes[ladder_mode];
	int i, me_i = -1;
	float e, old;

	QWL_API_Ladder(mode->id, &L);
	for (i = 0; i < L.count; i++) {
		if (!strcasecmp(L.rows[i].name, me.username)) me_i = i;
	}
	ladder_scroll_to = bound(0, ladder_scroll_to, (float)ladder_scroll_max);
	ladder_scroll = UI_Ease(ladder_scroll, ladder_scroll_to, dt, 14.0f);
	page = Rect(m, BAR_H + 34 - ladder_scroll, CW - 2 * m, 4000);
	top = page.y;

	// header
	{
		qwl_rect_t h = RCutTop(&page, 92, 18);
		qwl_text_t k = TLabel(9, COL_ACCENT), t = THead(42, COL_WHITE), b = TBody(13, COL_FG_2);
		k.track = 0.45f;
		t.track = 0.01f;
		e = HeaderIn(0, 0, 0.6f); old = PushAlpha(e);
		UI_TextAt(h.x + 30 * (1 - e), h.y, k, "SEASON 1  -  EUROPE");
		PopAlpha(old);
		e = HeaderIn(1, 0.06f, 0.6f); old = PushAlpha(e);
		UI_TextAt(h.x + 30 * (1 - e), h.y + 20, t, "THE LADDER");
		PopAlpha(old);
		e = HeaderIn(2, 0.06f, 0.6f); old = PushAlpha(e);
		UI_TextAt(h.x + 30 * (1 - e), h.y + 20 + UI_CapHeight(t) + 16, b,
		          va("Live ranks by points, updated as matches are played.  %d ranked in %s.", L.total, mode->label));
		PopAlpha(old);

		// RANKINGS / STATISTICS (statistics lives on the web for now)
		{
			qwl_text_t s = TLabel(10, COL_WHITE);
			float rw, sw, x, y = h.y + 26;
			s.track = 0.25f;
			rw = UI_TextWidth(s, "RANKINGS") + 32;
			sw = UI_TextWidth(s, "STATISTICS") + 32;
			x = h.x + h.w - rw - sw - 4;
			e = HeaderIn(2, 0.06f, 0.6f); old = PushAlpha(e);
			UI_NineSlice(Rect(x, y, rw, 32), 8, "rr-accent-dim", 1.0f);
			s.color = COL_ACCENT_HOT;
			UI_TextBox(Rect(x, y, rw, 32), s, HA_CENTER, VA_MIDDLE, "RANKINGS");
			s.color = UI_Hover() == HIT_LSTATS ? COL_WHITE : COL_FG_2;
			UI_TextBox(Rect(x + rw + 4, y, sw, 32), s, HA_CENTER, VA_MIDDLE, "STATISTICS");
			UI_Region(HIT_LSTATS, Rect(x + rw + 4, y, sw, 32));
			PopAlpha(old);
		}
	}

	// mode tabs with a sliding underline
	{
		qwl_rect_t bar = RCutTop(&page, 34, 22);
		qwl_text_t t = THead(14, COL_FG_2);
		float x = bar.x, tx = 0, tw = 0;
		t.track = 0.08f;
		e = HeaderIn(3, 0.06f, 0.6f); old = PushAlpha(e);
		for (i = 0; i < QWL_MODES; i++) {
			const char *lab = UI_Upper(qwl_mock_modes[i].label);
			float w = UI_TextWidth(t, lab);
			qbool sel = (i == ladder_mode), hot = (UI_Hover() == HIT_LMODE0 + i);
			t.color = sel ? COL_WHITE : hot ? COL_FG : COL_FG_DIM;
			UI_TextBox(Rect(x, bar.y, w, bar.h - 4), t, HA_LEFT, VA_MIDDLE, lab);
			UI_Region(HIT_LMODE0 + i, Rect(x - 12, bar.y, w + 24, bar.h));
			if (sel) { tx = x; tw = w; }
			x += w + 34;
		}
		if (lmode_x < 0) { lmode_x = tx; lmode_w = tw; }
		lmode_x = UI_Ease(lmode_x, tx, dt, 16.0f);
		lmode_w = UI_Ease(lmode_w, tw, dt, 16.0f);
		UI_Pic(Rect(bar.x, bar.y + bar.h - 1, bar.w, 1), "line-fade", 0.5f);
		UI_Pic(Rect(lmode_x + lmode_w / 2 - 50, bar.y + bar.h - 14, 100, 20), "glow-line", 0.9f);
		UI_Fill(Rect(lmode_x, bar.y + bar.h - 3, lmode_w, 3), COL_ACCENT);
		{
			qwl_text_t r = TLabel(8, COL_FG_DIM);
			r.track = 0.3f;
			UI_TextBox(Rect(bar.x, bar.y, bar.w, bar.h - 4), r, HA_RIGHT, VA_MIDDLE,
			           L.state == QWL_LADDER_LOADING ? "LOADING..." : "LEFT / RIGHT  MODE      WHEEL  SCROLL");
		}
		PopAlpha(old);
	}

	// podium: #2 #1 #3, cards bottom-aligned so #1 stands taller
	{
		const float w1 = 232, w2 = 200, gap = 36;
		float px = page.x + (page.w - (w1 + 2 * w2 + 2 * gap)) / 2, base = page.y + w1 * 4 / 3;
		qwl_rect_t slots[3];
		slots[1] = Rect(px, base - w2 * 4 / 3, w2, w2 * 4 / 3);
		slots[0] = Rect(px + w2 + gap, page.y, w1, w1 * 4 / 3);
		slots[2] = Rect(px + w2 + gap + w1 + gap, base - w2 * 4 / 3, w2, w2 * 4 / 3);
		for (i = 0; i < 3; i++) {
			float pe = LadderIn(i == 0 ? 0 : i == 1 ? 1 : 2, 0.09f, 0.7f);
			qwl_rect_t sr = ROffset(slots[i], 0, 40 * (1 - pe));
			old = PushAlpha(pe);
			if (L.state == QWL_LADDER_READY && i < L.count) {
				strlcpy(lpod_names[i], L.rows[i].name, sizeof(lpod_names[i]));
				Draw_PodiumSlot(HIT_LPOD0 + i, sr, &L.rows[i], i + 1, i == me_i, pe);
			}
			else {
				UI_NineSlice(sr, sr.w * 16 / 300, "rr-surface-grad", 0.6f);
				UI_TextBox(sr, THead(i ? 26 : 34, QWL_RGB(0x3a3c4c, 255)), HA_CENTER, VA_MIDDLE, va("#%d", i + 1));
			}
			PopAlpha(old);
		}
		RCutTop(&page, w1 * 4 / 3 + 10 + 74, 30);
	}

	// your standing: your own row, pinned above the table
	{
		qwl_rect_t you = RCutTop(&page, 56 + 22, 26);
		qwl_text_t k = TLabel(8, COL_ACCENT);
		k.track = 0.3f;
		e = LadderIn(3, 0.09f, 0.7f); old = PushAlpha(e);
		UI_TextAt(you.x, you.y, k, va("YOUR STANDING  -  %s", UI_Upper(mode->label)));
		if (L.state == QWL_LADDER_READY && me_i >= 0) {
			Draw_LadderRow(HIT_LROW0 + 23, Rect(you.x, you.y + 22, you.w, 56), &L.rows[me_i], me_i + 1, true);
			strlcpy(lrow_names[23], L.rows[me_i].name, sizeof(lrow_names[23]));
		}
		else {
			qwl_rect_t row = Rect(you.x, you.y + 22, you.w, 56);
			UI_NineSlice(row, 10, "rr-surface-row", 1.0f);
			UI_TextBox(Rect(row.x + 20, row.y, 0, row.h), TS(F_DISPLAY, 14, 0.02f, COL_WHITE), HA_LEFT, VA_MIDDLE,
			           L.state == QWL_LADDER_READY ? "UNRANKED IN THIS MODE" : "...");
			UI_TextBox(Rect(row.x, row.y, row.w - 150, row.h), TBody(11, COL_FG_DIM), HA_RIGHT, VA_MIDDLE, "Play ranked matches in this mode to claim a spot.");
			UI_Button(HIT_LPLAY, Rect(row.x + row.w - 132, row.y + 10, 118, 36), BTN_PRIMARY, "PLAY", 0.2f);
		}
		PopAlpha(old);
	}

	// the table, then how far the page can scroll
	{
		float h = Draw_LadderTable(page, &L, me.username);
		ladder_scroll_max = (int)max(0.0f, page.y + h + 30 - (CH - 37) - (top - (BAR_H + 34)));
	}
	// rows fade out into the footer rather than being cut by it
	if (ladder_scroll_max > 0) UI_Pic(Rect(0, CH - 37 - 48, CW, 48), "shade-bottom", 0.85f);
}

// ---------------------------------------------------------------------------
// drawing — SHOP: every cover, frame and portrait the web shop sells
// (qwl_catalog.h, generated from its tokens), bought with Runes through the
// site's own endpoints. Category tabs; a grid of tiles grouped by tier, each
// in its rarity's colour; on the right a try-on panel — your own profile card
// wearing the item — with the price and BUY / EQUIP. The grid scrolls; the
// panel stays put.

#define SHOP_TABS      5
#define SHOP_HITS_MAX  120
static const char *shop_tab_names[SHOP_TABS] = { "FEATURED", "COVERS", "FRAMES", "AVATARS", "LEGACY" };
static const char *rarity_names[5] = { "common", "rare", "epic", "legendary", "mythic" };
static const unsigned rarity_hex[5] = { 0x8b929c, 0x3b9dff, 0xb06bff, 0xf5b21a, 0xff4133 };

static int    shop_tab = 0;
static int    shop_sel = -1;            // catalog index in the try-on panel
static qbool  shop_hide_owned = false;
static qbool  shop_confirm = false;     // BUY pressed once: the next press spends
static float  shop_scroll = 0, shop_scroll_to = 0, shop_scroll_max = 0;
static float  stab2_x = -1, stab2_w = 0;
static int    shop_hit_item[SHOP_HITS_MAX];   // region slot -> catalog index
static float  shop_hover_k[QWL_CATALOG_COUNT];
static float  shop_clip = 0;           // the grid's top edge: tiles fade out above it

static color_t RarityCol(int r, int a) { return QWL_RGB(rarity_hex[bound(0, r, 4)], a); }

static const char *ItemKindLabel(const qwl_item_t *it)
{
	if (it->kind == QWL_KIND_AVATAR) return "PORTRAIT";
	if (it->kind == QWL_KIND_FRAME) return va("%s FRAME", UI_Upper(it->tier));
	return va("%s COVER", UI_Upper(it->tier));
}

static qbool ItemEquipped(const qwl_item_t *it)
{
	qwl_me_t me = QWL_API_Me();
	const char *cur = it->kind == QWL_KIND_COVER ? me.cover_id : it->kind == QWL_KIND_FRAME ? me.frame_id : me.avatar_id;
	return cur[0] && !strcmp(cur, it->id);
}

static void Shop_Tab(int t)
{
	t = (t + SHOP_TABS) % SHOP_TABS;
	if (t != shop_tab) {
		shop_tab = t;
		shop_scroll = shop_scroll_to = 0;
		S_LocalSound("misc/menu1.wav");
	}
}

static void Shop_Select(int i)
{
	if (i != shop_sel) {
		shop_sel = i;
		shop_confirm = false;
		QWL_API_ActionClear();
	}
	S_LocalSound("misc/menu1.wav");
}

// The art of one item in r: a cover full-bleed, a frame round your own
// portrait, a portrait on its own.
// Tiles show the crisp still and play the item only while `live` (hovered):
// a screenful of streams would decode a dozen videos at once.
static void Draw_ItemArt(qwl_rect_t r, const qwl_item_t *it, float alpha, qbool live)
{
	if (it->kind == QWL_KIND_COVER) {
		UI_Pic(r, va("covers/%s", it->id), alpha);
		if (live && it->animated) UI_Stream(r, va("cover-%s", it->id), alpha);
	}
	else if (it->kind == QWL_KIND_FRAME) {
		qwl_me_t me = QWL_API_Me();
		qwl_rect_t f = RCentered(r, min(r.w, r.h) * 0.92f, min(r.w, r.h) * 0.92f);
		qwl_rect_t pr = RCentered(f, f.w * 0.6f, f.w * 0.6f);
		UI_Avatar(pr, me.avatar_id, alpha);
		if (!(live && it->animated && UI_Stream(f, it->id, alpha))) UI_Pic(f, va("frames/%s", it->id), alpha);
	}
	else {
		float d = min(r.w, r.h) * 0.78f;
		UI_Avatar(RCentered(r, d, d), it->id, alpha);
	}
}

// One tile: art on its rarity's light, name, kind, and the price (or OWNED /
// EQUIPPED). Hover lifts it and lights its rim; the selected one keeps the rim.
static void Draw_ShopTile(qwl_rect_t r, int ci, int slot, float dt)
{
	const qwl_item_t *it = &qwl_catalog[ci];
	qbool hot = slot >= 0 && UI_Hover() == HIT_SHITEM0 + slot, sel = (ci == shop_sel);
	qbool owned = QWL_API_Owns(it->id), worn = owned && ItemEquipped(it);
	float k, info = it->kind == QWL_KIND_AVATAR ? 38 : 50;
	qwl_rect_t art, strip;
	const char *rn = rarity_names[bound(0, it->rarity, 4)];

	shop_hover_k[ci] = UI_Ease(shop_hover_k[ci], hot || sel ? 1.0f : 0.0f, dt, 14.0f);
	k = shop_hover_k[ci];
	r.y -= 4 * k;                                                        // lift
	art = Rect(r.x, r.y, r.w, r.h - info);
	strip = Rect(r.x, r.y + r.h - info, r.w, info);

	UI_NineSlice(r, 10, "rr-surface-grad", 1.0f);
	if (it->kind != QWL_KIND_COVER) {
		// a stage for frames and portraits: the rarity's light from below
		UI_Pic(Rect(r.x, r.y, r.w, r.h), va("shop-tint-r-%s", rn), 0.35f + 0.25f * k);
	}
	Draw_ItemArt(it->kind == QWL_KIND_COVER ? Rect(art.x, art.y, art.w, art.w * 4 / 3) : RInset(art, 8), it, owned ? 0.85f : 1.0f, hot);
	if (it->kind == QWL_KIND_COVER) {
		// covers fill the tile; the strip sits on a shade over the art's foot
		UI_Pic(Rect(r.x, strip.y - 40, r.w, 40 + info), "shade-bottom", 0.9f);
	}
	UI_Fill(Rect(r.x + 8, strip.y, r.w - 16, 1), RarityCol(it->rarity, 120));

	{
		qwl_text_t nm = TLabel(9.5f, COL_WHITE), kd = TLabel(7, RarityCol(it->rarity, 255));
		qwl_text_t pr = TS(F_DISPLAY, 12, 0.02f, COL_GOLD);
		float y = strip.y + (it->kind == QWL_KIND_AVATAR ? 9 : 10);
		nm.track = 0.08f; kd.track = 0.25f;
		UI_TextFit(r.x + 10, y, nm, r.w - 20, it->name);
		if (it->kind == QWL_KIND_AVATAR) {
			y += 15;
		}
		else {
			UI_TextAt(r.x + 10, y + 15, kd, ItemKindLabel(it));
			y += 15;
		}
		if (worn) {
			qwl_text_t e = TLabel(7.5f, COL_ACCENT_HOT);
			e.track = 0.25f;
			UI_TextBox(Rect(r.x, y, r.w - 10, 0), e, HA_RIGHT, VA_TOP, "EQUIPPED");
		}
		else if (owned) {
			qwl_text_t o = TLabel(7.5f, COL_WIN);
			o.track = 0.25f;
			UI_TextBox(Rect(r.x, y, r.w - 10, 0), o, HA_RIGHT, VA_TOP, "OWNED");
		}
		else {
			const char *p = FmtThousands(it->price);
			float w = UI_TextWidth(pr, p);
			UI_TextAt(r.x + r.w - 10 - w, y - 1, pr, p);
			UI_Pic(Rect(r.x + r.w - 10 - w - 15, y - 2, 12, 12), "coin", 1.0f);
		}
	}
	if (k > 0.01f) UI_NineSlice(r, 10, va("rim-r-%s", rn), (sel ? 0.95f : 0.6f) * k);
	if (slot >= 0) UI_Region(HIT_SHITEM0 + slot, r);
}

// A section of the grid: a title, then tiles for every catalog item that
// passes `want`, wrapped into rows. Returns the height used.
typedef qbool (*shop_filter_t)(const qwl_item_t *it);
static float Draw_ShopSection(float x, float y, float w, const char *title, shop_filter_t want, qwl_kind_t kind, int *slot, int max_items, float dt)
{
	float tw = kind == QWL_KIND_AVATAR ? 112 : 168, gap = 14;
	float th = kind == QWL_KIND_COVER ? tw * 4 / 3 + 50 : kind == QWL_KIND_FRAME ? tw + 50 : tw + 38;
	int cols = max(1, (int)((w + gap) / (tw + gap))), n = 0, i;
	float y0 = y;
	tw = (w - gap * (cols - 1)) / cols;                             // fill the row exactly
	th = kind == QWL_KIND_COVER ? tw * 4 / 3 + 50 : kind == QWL_KIND_FRAME ? tw + 50 : tw + 38;

	for (i = 0; i < QWL_CATALOG_COUNT; i++) {
		const qwl_item_t *it = &qwl_catalog[i];
		if (!want(it) || (shop_hide_owned && QWL_API_Owns(it->id))) continue;
		if (n == 0 && title) {
			qwl_text_t t = TLabel(11, COL_WHITE);
			float a = Clamp01((y - shop_clip + 10) / 20), old = PushAlpha(a);
			t.track = 0.3f;
			UI_Fill(Rect(x, y - 1, 3, UI_CapHeight(t) + 2), COL_ACCENT);
			UI_TextAt(x + 12, y, t, title);
			PopAlpha(old);
			y += 30;
		}
		if (max_items && n >= max_items) break;
		{
			float tx = x + (n % cols) * (tw + gap), ty = y + (n / cols) * (th + gap);
			if (ty + th > shop_clip + 8 && ty < CH - 37) {
				// rising under the header: fade out rather than overlap it
				float vis = Clamp01((ty + th - shop_clip) / (th * 0.55f));
				float e = HeaderIn(3 + min(n, 18), 0.025f, 0.5f), old = PushAlpha(e * vis * vis);
				int s = *slot < SHOP_HITS_MAX ? (*slot)++ : -1;
				if (s >= 0) shop_hit_item[s] = i;
				qwl_ui.inert = (ty < shop_clip - 4 || ty + th > CH - 37);
				Draw_ShopTile(Rect(tx, ty + 16 * (1 - e), tw, th), i, s, dt);
				qwl_ui.inert = false;
				PopAlpha(old);
			}
		}
		n++;
	}
	if (!n) return 0;
	return (y - y0) + ((n + cols - 1) / cols) * (th + gap) + 26;
}

static qbool F_Premium(const qwl_item_t *it)   { return it->kind == QWL_KIND_COVER && !strcmp(it->tier, "premium"); }
static qbool F_Living(const qwl_item_t *it)    { return it->kind == QWL_KIND_COVER && !it->legacy && !strcmp(it->tier, "living"); }
static qbool F_Static(const qwl_item_t *it)    { return it->kind == QWL_KIND_COVER && !it->legacy && !strcmp(it->tier, "static"); }
static qbool F_Legacy(const qwl_item_t *it)    { return it->kind == QWL_KIND_COVER && it->legacy; }
static qbool F_Signature(const qwl_item_t *it) { return it->kind == QWL_KIND_FRAME && !strcmp(it->tier, "signature"); }
static qbool F_StdFrame(const qwl_item_t *it)  { return it->kind == QWL_KIND_FRAME && !strcmp(it->tier, "standard"); }
static qbool F_Basic(const qwl_item_t *it)     { return it->kind == QWL_KIND_FRAME && !strcmp(it->tier, "basic"); }
static qbool F_Avatar(const qwl_item_t *it)    { return it->kind == QWL_KIND_AVATAR; }

// The try-on panel: your card wearing the item, what it is, and the action.
static void Draw_ShopPanel(qwl_rect_t r)
{
	const qwl_item_t *it = (shop_sel >= 0 && shop_sel < QWL_CATALOG_COUNT) ? &qwl_catalog[shop_sel] : NULL;
	qwl_me_t me = QWL_API_Me();
	qwl_rect_t in = RInset(r, 22);
	int runes = QWL_API_Runes();

	UI_NineSlice(r, 14, "rr-surface-grad", 1.0f);
	if (!it) {
		qwl_text_t t = TLabel(10, COL_FG_DIM);
		t.track = 0.3f;
		UI_TextBox(r, t, HA_CENTER, VA_MIDDLE, "PICK AN ITEM TO TRY IT ON");
		return;
	}
	UI_Pic(r, va("shop-tint-r-%s", rarity_names[bound(0, it->rarity, 4)]), 0.35f);
	{
		qwl_text_t k = TLabel(8.5f, RarityCol(it->rarity, 255)), nm = THead(26, COL_WHITE);
		k.track = 0.3f; nm.track = 0.02f;
		UI_TextAt(in.x, in.y, k, va("%s  -  %s", UI_Upper(rarity_names[bound(0, it->rarity, 4)]), ItemKindLabel(it)));
		UI_TextFit(in.x, in.y + 18, nm, in.w, it->name);
		in.y += 18 + UI_CapHeight(nm) + 22;
	}
	// try-on: your card, this item swapped in
	{
		float cw = min(in.w, 240.0f), ch = cw * 4 / 3;
		qwl_card_t c;
		c.name = me.username; c.avatar = me.avatar_id; c.cover = me.cover_id; c.frame = me.frame_id; c.online = true;
		if (it->kind == QWL_KIND_COVER) c.cover = it->id;
		else if (it->kind == QWL_KIND_FRAME) c.frame = it->id;
		else c.avatar = it->id;
		UI_ProfileCard(Rect(in.x + (in.w - cw) / 2, in.y, cw, ch), &c);
		{
			qwl_text_t t = TLabel(7, COL_FG_DIM);
			t.track = 0.3f;
			UI_TextBox(Rect(in.x, in.y + ch + 10, in.w, 0), t, HA_CENTER, VA_TOP, "PREVIEW ON YOUR CARD");
		}
		in.y += ch + 34;
	}
	// price / state, then the action
	{
		qbool owned = QWL_API_Owns(it->id), worn = owned && ItemEquipped(it);
		qwl_rect_t btn = Rect(in.x, r.y + r.h - 22 - 46, in.w, 46);
		char msg[128];
		qwl_act_state_t st = QWL_API_Action(msg, sizeof(msg));
		if (!owned) {
			qwl_text_t pv = THead(30, COL_GOLD), pl = TLabel(8, COL_FG_DIM);
			const char *p = FmtThousands(it->price);
			float w = UI_TextWidth(pv, p) + 34;
			pl.track = 0.3f;
			UI_Pic(Rect(in.x + (in.w - w) / 2, in.y - 2, 26, 26), "coin", 1.0f);
			UI_TextAt(in.x + (in.w - w) / 2 + 34, in.y, pv, p);
			UI_TextBox(Rect(in.x, in.y + UI_CapHeight(pv) + 10, in.w, 0), pl, HA_CENTER, VA_TOP,
			           runes >= 0 ? va("YOU HAVE %s RUNES", FmtThousands(runes)) : "RUNES");
		}
		else {
			qwl_text_t t = TLabel(10, worn ? COL_ACCENT_HOT : COL_WIN);
			t.track = 0.3f;
			UI_TextBox(Rect(in.x, in.y + 6, in.w, 0), t, HA_CENTER, VA_TOP, worn ? "EQUIPPED" : "IN YOUR COLLECTION");
		}
		if (!strcmp(it->tier, "premium")) {
			qwl_text_t t = TLabel(7.5f, COL_GOLD);
			t.track = 0.3f;
			UI_TextBox(Rect(in.x, btn.y - 44, in.w, 0), t, HA_CENTER, VA_TOP, "PREMIUM  -  LEAVES THE SHOP WITH SEASON 1");
		}
		if (st == QWL_ACT_OK || st == QWL_ACT_FAILED) {
			qwl_text_t t = TBody(11, st == QWL_ACT_OK ? COL_WIN : COL_LOSS);
			UI_TextBox(Rect(in.x, btn.y - 24, in.w, 0), t, HA_CENTER, VA_TOP, msg);
		}
		if (st == QWL_ACT_BUSY) {
			UI_Button(HIT_SHBUY, btn, BTN_MUTED, "ONE MOMENT...", 0);
		}
		else if (!owned) {
			if (runes >= 0 && runes < it->price) {
				UI_Button(HIT_SHRUNES, btn, BTN_MUTED, "GET MORE RUNES", 0);
			}
			else {
				UI_Button(HIT_SHBUY, btn, BTN_PRIMARY, shop_confirm ? va("CONFIRM  -  %s RUNES", FmtThousands(it->price)) : "BUY", shop_confirm ? 0.45f : 0.2f);
			}
		}
		else if (!worn) {
			UI_Button(HIT_SHEQUIP, btn, BTN_PRIMARY, "EQUIP", 0.2f);
		}
		else {
			UI_Button(HIT_SHEQUIP, btn, BTN_MUTED, "EQUIPPED", 0);
		}
	}
}

static void Draw_Shop(float dt)
{
	float w = min(CW - 2 * max(48.0f, CW * 0.05f), 1560.0f), x0 = (CW - w) / 2;
	float panel_w = 340, gw = w - panel_w - 28, y, e, old;
	int slot = 0, runes = QWL_API_Runes(), i;
	float top = BAR_H + 30;

	if (shop_sel < 0) {
		for (i = 0; i < QWL_CATALOG_COUNT; i++) if (qwl_catalog[i].featured == 0) shop_sel = i;
	}

	// header (fixed) -----------------------------------------------------
	e = HeaderIn(0, 0, 0.6f); old = PushAlpha(e);
	{
		qwl_text_t k = TLabel(9, COL_ACCENT), t = THead(42, COL_WHITE), b = TBody(13, COL_FG_2);
		k.track = 0.45f; t.track = 0.01f;
		UI_TextAt(x0 + 30 * (1 - e), top, k, "SEASON 1  -  COSMETICS");
		UI_TextAt(x0 + 30 * (1 - e), top + 20, t, "SHOP");
		UI_TextAt(x0 + 30 * (1 - e), top + 20 + UI_CapHeight(t) + 16, b, "Covers, frames and portraits. Paid in Runes, earned in every ranked match.");
	}
	{
		// balance + get runes
		qwl_rect_t gb = Rect(x0 + w - 150, top + 14, 150, 40);
		qwl_text_t v = THead(22, COL_GOLD), l = TLabel(8, COL_FG_DIM);
		const char *amt = runes >= 0 ? FmtThousands(runes) : "-";
		float bw = UI_TextWidth(v, amt) + 30 + 58, bx = gb.x - 14 - bw;
		l.track = 0.3f;
		UI_NineSlice(Rect(bx, gb.y, bw, gb.h), 8, "rr-surface-2", 1.0f);
		UI_NineSlice(Rect(bx, gb.y, bw, gb.h), 8, "rim-r-legendary", 0.35f);
		UI_Pic(Rect(bx + 12, gb.y + gb.h / 2 - 10, 20, 20), "coin", 1.0f);
		UI_TextBox(Rect(bx + 40, gb.y, 0, gb.h), v, HA_LEFT, VA_MIDDLE, amt);
		UI_TextBox(Rect(bx, gb.y, bw - 12, gb.h), l, HA_RIGHT, VA_MIDDLE, "RUNES");
		UI_Button(HIT_SHRUNES, gb, BTN_MUTED, "GET RUNES", 0);
	}
	PopAlpha(old);

	// tabs + hide owned (fixed) ------------------------------------------
	e = HeaderIn(1, 0.06f, 0.6f); old = PushAlpha(e);
	{
		qwl_rect_t bar = Rect(x0, top + 96, w, 34);
		qwl_text_t t = THead(15, COL_FG_DIM);
		float x = bar.x, tx = 0, tw = 0;
		t.track = 0.08f;
		for (i = 0; i < SHOP_TABS; i++) {
			float tw2 = UI_TextWidth(t, shop_tab_names[i]);
			t.color = i == shop_tab ? COL_WHITE : UI_Hover() == HIT_SHTAB0 + i ? COL_FG : COL_FG_DIM;
			UI_TextBox(Rect(x, bar.y, tw2, bar.h - 4), t, HA_LEFT, VA_MIDDLE, shop_tab_names[i]);
			UI_Region(HIT_SHTAB0 + i, Rect(x - 12, bar.y, tw2 + 24, bar.h));
			if (i == shop_tab) { tx = x; tw = tw2; }
			x += tw2 + 34;
		}
		if (stab2_x < 0) { stab2_x = tx; stab2_w = tw; }
		stab2_x = UI_Ease(stab2_x, tx, dt, 16.0f);
		stab2_w = UI_Ease(stab2_w, tw, dt, 16.0f);
		UI_Pic(Rect(bar.x, bar.y + bar.h - 1, bar.w, 1), "line-fade", 0.5f);
		UI_Pic(Rect(stab2_x + stab2_w / 2 - 50, bar.y + bar.h - 14, 100, 20), "glow-line", 0.9f);
		UI_Fill(Rect(stab2_x, bar.y + bar.h - 3, stab2_w, 3), COL_ACCENT);
		{
			qwl_text_t h = TLabel(9, shop_hide_owned ? COL_WHITE : COL_FG_2);
			float hw = UI_TextWidth(h, "HIDE OWNED");
			qwl_rect_t sw = Rect(bar.x + gw - 40, bar.y + 7, 40, 20);
			h.track = 0.2f;
			hw = UI_TextWidth(h, "HIDE OWNED");
			UI_TextBox(Rect(sw.x - 12 - hw, bar.y, hw, bar.h - 4), h, HA_LEFT, VA_MIDDLE, "HIDE OWNED");
			UI_NineSlice(sw, 10, shop_hide_owned ? "rr-accent" : "rr-button-dark-hot", 1.0f);
			UI_Circle(shop_hide_owned ? sw.x + sw.w - 10 : sw.x + 10, sw.y + 10, 7, COL_WHITE);
			UI_Region(HIT_SHHIDE, Rect(sw.x - 18 - hw, bar.y, hw + 18 + sw.w, bar.h));
		}
	}
	PopAlpha(old);

	// the grid (scrolls) ---------------------------------------------------
	shop_scroll_to = bound(0, shop_scroll_to, shop_scroll_max);
	shop_scroll = UI_Ease(shop_scroll, shop_scroll_to, dt, 14.0f);
	{
		float gy0 = top + 154, h = 0;
		shop_clip = gy0;
		y = gy0 - shop_scroll;
		// a hard edge under the tabs (and above the footer): the grid scrolls
		// beneath them rather than over them
		UI_ClipBegin(Rect(x0 - 12, gy0 - 8, gw + 24, CH - 37 - (gy0 - 8)));
		switch (shop_tab) {
			case 0:
				h += Draw_ShopSection(x0, y + h, gw, "PREMIUM COLLECTION  -  SEASON 1 ONLY", F_Premium, QWL_KIND_COVER, &slot, 0, dt);
				h += Draw_ShopSection(x0, y + h, gw, "SIGNATURE FRAMES", F_Signature, QWL_KIND_FRAME, &slot, 0, dt);
				h += Draw_ShopSection(x0, y + h, gw, "LIVING COVERS", F_Living, QWL_KIND_COVER, &slot, 12, dt);
				break;
			case 1:
				h += Draw_ShopSection(x0, y + h, gw, "PREMIUM", F_Premium, QWL_KIND_COVER, &slot, 0, dt);
				h += Draw_ShopSection(x0, y + h, gw, "LIVING", F_Living, QWL_KIND_COVER, &slot, 0, dt);
				h += Draw_ShopSection(x0, y + h, gw, "STATIC", F_Static, QWL_KIND_COVER, &slot, 0, dt);
				break;
			case 2:
				h += Draw_ShopSection(x0, y + h, gw, "SIGNATURE", F_Signature, QWL_KIND_FRAME, &slot, 0, dt);
				h += Draw_ShopSection(x0, y + h, gw, "STANDARD", F_StdFrame, QWL_KIND_FRAME, &slot, 0, dt);
				h += Draw_ShopSection(x0, y + h, gw, "BASIC", F_Basic, QWL_KIND_FRAME, &slot, 0, dt);
				break;
			case 3:
				h += Draw_ShopSection(x0, y + h, gw, "PORTRAITS", F_Avatar, QWL_KIND_AVATAR, &slot, 0, dt);
				break;
			default:
				h += Draw_ShopSection(x0, y + h, gw, "LEGACY COVERS", F_Legacy, QWL_KIND_COVER, &slot, 0, dt);
				break;
		}
		if (h == 0) {
			qwl_text_t t = TLabel(10, COL_FG_DIM);
			t.track = 0.3f;
			UI_TextBox(Rect(x0, gy0 + 60, gw, 0), t, HA_CENTER, VA_TOP, "YOU OWN EVERYTHING HERE");
		}
		UI_ClipEnd();
		shop_scroll_max = max(0.0f, h - (CH - 37 - gy0) + 20);
		// the grid passes under the header: fade it out there and into the footer
		if (shop_scroll_max > 0) UI_Pic(Rect(0, CH - 37 - 48, x0 + gw + 14, 48), "shade-bottom", 0.85f);
	}

	// try-on panel (fixed) ---------------------------------------------------
	e = HeaderIn(2, 0.06f, 0.6f); old = PushAlpha(e);
	Draw_ShopPanel(Rect(x0 + w - panel_w + 20 * (1 - e), top + 154, panel_w, CH - 37 - 22 - (top + 154)));
	PopAlpha(old);
}

// ---------------------------------------------------------------------------
// drawing — PROFILE: a port of the web's /p/<username> (ProfileSidebar,
// ProfileSummary, MatchList). Laid out in the web's own pixels, measured off
// a 1920x1080 capture, and scaled by WP() so it reads at the size the site
// does in a 1080p browser. Like the site, the page scrolls.
//
//   left  (310 wide): ProfileCard, CUSTOMIZE PROFILE, facts, Recent activity
//                     (13-week heatmap), Achievements
//   right (986 wide): section tabs + region / season pickers, mode chips, the
//                     season box (tier, record, QWLR gauge), Recent performance
//                     (avg skill, points-trend chart, six tiles), Last matches

#define WP(v)        ((v) * 0.855f)   // web px -> canvas units (1080p browser = default canvas)
#define PROF_W       1328             // content width, web px
#define PROF_RX      342              // right column x
#define PROF_RW      986              // right column width
#define PROF_RECENT  30               // ProfileSummary RECENT_N

static int    prof_mode = 0;            // index into qwl_mock_modes / qwl_profile_mode_ids
static double prof_t0 = 0;              // mode-dependent parts re-enter from here
static float  pmode_x = -1, pmode_w = 0;
static float  prof_scroll = 0, prof_scroll_to = 0, prof_scroll_max = 0;
static int    prof_match_ids[QWL_PROFILE_MATCHES];

static void Profile_Mode(int m)
{
	m = (m + QWL_MODES) % QWL_MODES;
	if (m != prof_mode) {
		prof_mode = m;
		prof_t0 = curtime;
		S_LocalSound("misc/menu1.wav");
	}
}

// Mode-dependent entrance (season box, performance), i-th element.
static float ProfileIn(int i, float step, float dur)
{
	float t = (qwl_page_time.value >= 0 || qwl_autoshot.integer) ? PageClock() : (float)min(curtime - prof_t0, (double)PageClock());
	return EaseOutQuint(Clamp01((t - i * step) / dur));
}

static const char *FmtDate(double when, const char *fmt)
{
	static char buf[4][32];
	static int slot;
	time_t t = (time_t)when;
	struct tm *tm = localtime(&t);
	char *out = buf[slot = (slot + 1) & 3];
	if (!tm || !strftime(out, sizeof(buf[0]), fmt, tm)) out[0] = '\0';
	return UI_Upper(out);
}

// A heading with the accent tick before it (the web's Panel / SectionTitle).
static void Draw_PanelTitle(float x, float y, const char *str)
{
	qwl_text_t t = TLabel(WP(14), COL_WHITE);
	t.track = 0.25f;
	UI_Fill(Rect(x, y - 1, WP(3), UI_CapHeight(t) + 2), COL_ACCENT);
	UI_TextAt(x + WP(13), y, t, str);
}

// "SEE MORE STATS ->" style link, right-aligned at (right, cap y).
static void Draw_PanelLink(float right, float y, const char *str, int id)
{
	qwl_text_t t = TLabel(WP(10), UI_Hover() == id ? COL_ACCENT_HOT : COL_ACCENT);
	float w;
	t.track = 0.25f;
	w = UI_TextWidth(t, str);
	UI_TextAt(right - w - WP(16), y, t, str);
	UI_Pic(Rect(right - WP(10), y + UI_CapHeight(t) / 2 - WP(5), WP(10), WP(10)), "icon-chevron", 0.9f);
	UI_Region(id, Rect(right - w - WP(24), y - WP(8), w + WP(24), UI_CapHeight(t) + WP(16)));
}

// The web's ratingTier colours for a QWLR figure.
static color_t QwlrColor(float r) { return UI_QwlrColor(r); }

static color_t WinrateColor(int wr)
{
	return wr >= 60 ? COL_WIN : wr >= 50 ? QWL_RGB(0x86efac, 255) : wr >= 40 ? COL_FG_2 : COL_LOSS;
}

// ---- left column ----------------------------------------------------------

static void Draw_ProfileFacts(qwl_rect_t r, const qwl_profile_t *P)
{
	struct { const char *label, *value; qbool accent, flag; } rows[6];
	char since[16], tw[64];
	int n = 0, i;
	// own copies: FmtDate / va hand out rotating buffers the drawing below reuses
	strlcpy(since, P->created_at ? FmtDate(P->created_at, "%b %Y") : "-", sizeof(since));
	snprintf(tw, sizeof(tw), "twitch.tv/%s", P->twitch);
	rows[n].label = "QW WIKI"; rows[n].value = P->qw_wiki[0] ? P->qw_wiki : "N/A"; rows[n].accent = P->qw_wiki[0] != 0; rows[n++].flag = false;
	if (P->twitch[0]) { rows[n].label = "TWITCH"; rows[n].value = tw; rows[n].accent = true; rows[n++].flag = false; }
	rows[n].label = "MEMBER SINCE"; rows[n].value = since; rows[n].accent = false; rows[n++].flag = false;
	rows[n].label = "COUNTRY"; rows[n].value = P->country[0] ? P->country : "-"; rows[n].accent = false; rows[n++].flag = true;
	if (P->clan4[0]) { rows[n].label = "4ON4 CLAN"; rows[n].value = P->clan4; rows[n].accent = true; rows[n++].flag = false; }
	if (P->clan2[0]) { rows[n].label = "2ON2 CLAN"; rows[n].value = P->clan2; rows[n].accent = true; rows[n++].flag = false; }
	for (i = 0; i < n; i++) {
		qwl_rect_t row = Rect(r.x + WP(4), r.y + WP(27) * i, r.w - WP(8), WP(27));
		qwl_text_t l = TLabel(WP(10.5f), COL_FG_DIM), v = TS(F_BODY, WP(11.5f), 0.02f, rows[i].accent ? COL_ACCENT : COL_FG_2);
		l.track = 0.25f;
		UI_TextBox(row, l, HA_LEFT, VA_MIDDLE, rows[i].label);
		UI_TextBox(row, v, HA_RIGHT, VA_MIDDLE, rows[i].accent ? rows[i].value : UI_Upper(rows[i].value));
		if (rows[i].flag && P->country[0]) {
			float w = UI_TextWidth(v, rows[i].value);
			Draw_Flag(row.x + row.w - w - WP(8) - 17.6f, row.y + row.h / 2, P->country);
		}
	}
}

// GitHub-style calendar: 13 weeks, a cell per day, shaded by matches played.
static void Draw_ActivityPanel(qwl_rect_t r, const qwl_profile_t *P)
{
	static const char *dow[] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
	const int weeks = 13;
	time_t now = time(NULL);
	struct tm today = *localtime(&now), d;
	double day0, start;
	float gx = r.x + WP(65), gy = r.y + WP(89), step_x = WP(17.4f), step_y = WP(17.6f), cell = WP(13);
	int w, k, prev_month = -1;
	qwl_text_t dl = TS(F_BODY, WP(11.5f), 0, COL_FG_DIM);

	UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
	Draw_PanelTitle(r.x + WP(20), r.y + WP(17), "RECENT ACTIVITY");
	UI_Fill(Rect(r.x + WP(20), r.y + WP(46), r.w - WP(40), 1), QWL_RGB(0xffffff, 16));

	today.tm_hour = today.tm_min = today.tm_sec = 0;
	day0 = (double)mktime(&today);
	start = day0 - today.tm_wday * 86400.0 - (weeks - 1) * 7 * 86400.0;
	for (k = 0; k < 7; k++) {
		UI_TextBox(Rect(r.x, gy + k * step_y, WP(56), cell), dl, HA_RIGHT, VA_MIDDLE, dow[k]);
	}
	for (w = 0; w < weeks; w++) {
		time_t wt = (time_t)(start + w * 7 * 86400.0 + 43200);
		d = *localtime(&wt);
		if (d.tm_mon != prev_month) {
			char mb[8];
			if (strftime(mb, sizeof(mb), "%b", &d)) UI_TextAt(gx + w * step_x, r.y + WP(68), dl, mb);
			prev_month = d.tm_mon;
		}
		for (k = 0; k < 7; k++) {
			double key = start + (w * 7 + k) * 86400.0;
			int count = 0, i;
			const char *shade;
			float a = 1.0f;
			if (key > day0) continue;                                     // the future
			for (i = 0; i < P->match_count; i++) {
				if (P->matches[i].when >= key && P->matches[i].when < key + 86400) count++;
			}
			if (!count) { shade = "rr-surface-3"; a = 0.7f; }
			else if (count == 1) { shade = "rr-accent"; a = 0.32f; }
			else if (count <= 4) { shade = "rr-accent"; a = 0.62f; }
			else shade = "rr-accent";
			UI_NineSlice(Rect(gx + w * step_x, gy + k * step_y, cell, cell), WP(2), shade, a);
		}
	}
	// legend
	{
		qwl_text_t t = TLabel(WP(9), COL_FG_DIM);
		float x = r.x + r.w - WP(20), y = r.y + r.h - WP(28);
		float sw = WP(11);
		t.track = 0.2f;
		x -= UI_TextWidth(t, "+5 MATCHES");
		UI_TextAt(x, y, t, "+5 MATCHES");
		x -= WP(8) + sw;  UI_NineSlice(Rect(x, y - WP(1), sw, sw), WP(2), "rr-accent", 1.0f);
		x -= WP(6) + sw;  UI_NineSlice(Rect(x, y - WP(1), sw, sw), WP(2), "rr-accent", 0.62f);
		x -= WP(6) + sw;  UI_NineSlice(Rect(x, y - WP(1), sw, sw), WP(2), "rr-accent", 0.32f);
		x -= WP(8) + UI_TextWidth(t, "1 MATCH");
		UI_TextAt(x, y, t, "1 MATCH");
	}
}

static void Draw_AchievementsPanel(qwl_rect_t r, const qwl_profile_t *P)
{
	qwl_text_t k = TLabel(WP(9.5f), COL_FG_DIM);
	float y = r.y + WP(68);
	int i;
	k.track = 0.25f;
	UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
	Draw_PanelTitle(r.x + WP(20), r.y + WP(17), "ACHIEVEMENTS");
	UI_Fill(Rect(r.x + WP(20), r.y + WP(46), r.w - WP(40), 1), QWL_RGB(0xffffff, 16));
	if (!P->ach_earned) {
		qwl_text_t t = TLabel(WP(9.5f), COL_FG_DIM);
		t.track = 0.25f;
		UI_TextBox(Rect(r.x, r.y + WP(84), r.w, 0), t, HA_CENTER, VA_TOP, P->state == QWL_LADDER_READY ? "NO ACHIEVEMENTS" : "LOADING...");
		t.color = COL_FG_FAINT;
		t.px = WP(8);
		UI_TextBox(Rect(r.x, r.y + WP(104), r.w, 0), t, HA_CENTER, VA_TOP, "KEEP PLAYING TO EARN");
		return;
	}
	UI_TextAt(r.x + WP(20), y, k, "EARNED");
	{
		qwl_text_t v = TS(F_DISPLAY, WP(14), 0.02f, COL_WHITE), dim = TS(F_DISPLAY, WP(14), 0.02f, COL_FG_DIM);
		const char *tot = va(" / %d", P->ach_total);
		float tw = UI_TextWidth(dim, tot);
		UI_TextAt(r.x + r.w - WP(20) - tw, y - WP(2), dim, tot);
		UI_TextBox(Rect(r.x, y - WP(2), r.w - WP(20) - tw, 0), v, HA_RIGHT, VA_TOP, va("%d", P->ach_earned));
	}
	y += WP(22);
	UI_NineSlice(Rect(r.x + WP(20), y, r.w - WP(40), WP(6)), WP(3), "rr-surface-3", 1.0f);
	UI_NineSlice(Rect(r.x + WP(20), y, max(WP(6), (r.w - WP(40)) * P->ach_earned / (float)max(1, P->ach_total)), WP(6)), WP(3), "rr-accent", 1.0f);
	y += WP(22);
	for (i = 0; i < min(4, P->ach_earned); i++) {
		const char *rr = P->ach_rarity[i];
		color_t c = !strcmp(rr, "legendary") ? COL_GOLD : !strcmp(rr, "epic") ? COL_TIER_MASTER : !strcmp(rr, "rare") ? COL_TIER_DIAMOND : COL_FG_DIM;
		UI_Circle(r.x + WP(23), y + WP(6), WP(3), c);
		UI_TextAt(r.x + WP(34), y + WP(2), TLabel(WP(11), COL_FG_2), P->ach_names[i]);
		y += WP(24);
	}
}

// ---- right column ---------------------------------------------------------

// Tier figure groups in the season box and the bottom strip.
static void Draw_SeasonBox(qwl_rect_t r, const qwl_profile_t *P, const qwl_pmode_t *pm, const qwl_mode_t *mode)
{
	int ti = TierByElo(pm->elo), games = pm->wins + pm->losses;
	float e = ProfileIn(0, 0, 0.6f), old, x0 = r.x, y0 = r.y;
	qwl_text_t lab = TLabel(WP(10), COL_FG_DIM);
	lab.track = 0.3f;

	// banner art (cropped from the right, like object-right), a shade, and
	// the tier's light from the top centre
	UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
	UI_Pic(r, "season-banner", 0.9f);
	UI_NineSlice(r, WP(12), "rr-ink", 0.45f);
	if (pm->played) UI_Pic(Rect(x0 + WP(303) - WP(420), y0 - WP(200), WP(840), WP(400)), va("bloom-%s", tiers[ti].name), 0.35f * e);
	UI_NineSlice(r, WP(12), "rim-dim", 0.3f);

	{
		qwl_text_t k = TLabel(WP(15), COL_WHITE), m = TLabel(WP(15), COL_ACCENT);
		float x = x0 + WP(20), y = y0 + WP(20);
		k.track = m.track = 0.3f;
		UI_Fill(Rect(x, y - 1, WP(3), UI_CapHeight(k) + 2), COL_ACCENT);
		x += WP(13) + UI_TextAt(x + WP(13), y, k, "SEASON 1");
		x += WP(10) + UI_TextAt(x + WP(10), y, TLabel(WP(15), COL_FG_DIM), "/");
		UI_TextAt(x + WP(10), y, m, UI_Upper(mode->label));
	}

	old = PushAlpha(e);
	{
		// tier medallion, points, peak
		qwl_text_t pv = TS(F_DISPLAY, WP(27), 0.03f, COL_WHITE);
		Draw_TierBadge(Rect(x0 + WP(303 - 27), y0 + WP(76), WP(54), WP(54)), ti, pm->played);
		UI_TextBox(Rect(x0, y0 + WP(158) - UI_CapHeight(pv) / 2, WP(606), 0), pv, HA_CENTER, VA_TOP,
		           pm->played ? FmtThousands((int)(pm->elo * (0.7f + 0.3f * e))) : "-");
		UI_TextBox(Rect(x0, y0 + WP(183), WP(606), 0), lab, HA_CENTER, VA_TOP,
		           !pm->played ? "UNRANKED" : pm->peak > pm->elo ? va("PEAK  %s", FmtThousands(pm->peak)) : "AT PEAK");
		UI_Circle(x0 + WP(381), y0 + WP(160), WP(2), QWL_RGB(QWL_HEX_ACCENT, 160));

		// record + winrate
		UI_TextAt(x0 + WP(404), y0 + WP(86), lab, "RECORD");
		{
			qwl_text_t w = TS(F_DISPLAY, WP(24), 0.02f, COL_WIN), d = TS(F_DISPLAY, WP(24), 0, COL_FG_DIM), l = TS(F_DISPLAY, WP(24), 0.02f, COL_LOSS);
			float x = x0 + WP(404), y = y0 + WP(103);
			x += UI_TextAt(x, y, w, va("%d", pm->wins)) + WP(2);
			x += UI_TextAt(x, y, d, "-") + WP(2);
			UI_TextAt(x, y, l, va("%d", pm->losses));
		}
		UI_TextAt(x0 + WP(404), y0 + WP(141), lab, "WINRATE");
		UI_TextAt(x0 + WP(404), y0 + WP(158), TS(F_DISPLAY, WP(24), 0.02f, COL_WHITE),
		          games ? va("%d%%", (int)(100.0f * pm->wins / games + 0.5f)) : "-");
		UI_Fill(Rect(x0 + WP(494), y0 + WP(84), 1, WP(96)), QWL_RGB(0xffffff, 26));

		// QWLR, season average, on its gauge
		{
			float q = pm->qwlr, gx = x0 + WP(527), gw = WP(192), gy = y0 + WP(156), u = gw / 2.5f;
			static const float bounds[5] = { 0, 0.9f, 1.3f, 1.7f, 2.5f };
			qwl_text_t qt = TLabel(WP(10), COL_FG_2), small = TS(F_BODY, WP(9.5f), 0, COL_FG_DIM);
			int s;
			qt.track = 0.25f;
			UI_Pic(Rect(gx, y0 + WP(87), WP(10), WP(10)), "logo-mark", 1.0f);
			UI_TextAt(gx + WP(16), y0 + WP(88), qt, "QWLR");
			UI_TextAt(gx + WP(18) + UI_TextWidth(qt, "QWLR") + WP(6), y0 + WP(88), small, "(season average)");
			UI_TextAt(gx, y0 + WP(110), TS(F_DISPLAY, WP(38), 0.02f, q >= 0 ? QwlrColor(q) : COL_FG_DIM), q >= 0 ? va("%.2f", q) : "-");
			for (s = 0; s < 4; s++) {
				float sx = gx + bounds[s] * u + (s ? WP(2) : 0), ex = gx + bounds[s + 1] * u - (s < 3 ? WP(2) : 0);
				UI_NineSlice(Rect(sx, gy, ex - sx, WP(4)), WP(2), "rr-surface-3", 1.0f);
				if (q >= bounds[s] && q < bounds[s + 1]) {
					UI_Fill(Rect(sx, gy, min(ex, gx + q * u) - sx, WP(4)), QwlrColor(q));
				}
			}
			if (q >= 0) UI_Fill(Rect(gx + min(q, 2.5f) * u - WP(1), gy - WP(5), WP(2.5f), WP(14)), COL_WHITE);
			UI_TextAt(gx, gy + WP(13), small, "0");
			UI_TextAt(gx + u * 1.0f - WP(6), gy + WP(13), small, "1.0");
			UI_TextAt(gx + u * 2.0f - WP(6), gy + WP(13), small, "2.0");
		}
	}
	PopAlpha(old);

	// bottom strip
	{
		float sy = y0 + WP(225), cy = y0 + WP(253), x = x0 + WP(20);
		qwl_text_t n = TS(F_DISPLAY, WP(15), 0.02f, COL_WHITE), t = TS(F_BODY, WP(14), 0, COL_FG_DIM), rk = TLabel(WP(14), COL_FG_2);
		const char *s1 = va("%d", games), *s2 = games ? va("%d%%", (int)(100.0f * pm->wins / games + 0.5f)) : "-";
		rk.track = 0.3f;
		UI_Fill(Rect(x0, sy, r.w, 1), QWL_RGB(0xffffff, 18));
		UI_TextAt(x, cy - UI_CapHeight(n) / 2, n, s1);          x += UI_TextWidth(n, s1) + WP(5);
		UI_TextAt(x, cy - UI_CapHeight(t) / 2, t, "matches");   x += UI_TextWidth(t, "matches") + WP(12);
		UI_TextAt(x, cy - UI_CapHeight(n) / 2, n, s2);          x += UI_TextWidth(n, s2) + WP(5);
		UI_TextAt(x, cy - UI_CapHeight(t) / 2, t, "wins");      x += UI_TextWidth(t, "wins") + WP(16);
		UI_Fill(Rect(x, cy - WP(15), 1, WP(30)), QWL_RGB(0xffffff, 26)); x += WP(20);
		UI_Pic(Rect(x, cy - WP(12), WP(24), WP(24)), va("tier-%s", tiers[ti].name), 1.0f); x += WP(32);
		UI_TextAt(x, cy - UI_CapHeight(rk) / 2, rk, "RANK");    x += UI_TextWidth(rk, "RANK") + WP(9);
		UI_TextAt(x, cy - UI_CapHeight(n) / 2, n, pm->rank ? va("%d", pm->rank) : "-");
		{
			const char *eu = pm->rank ? va("#%d", pm->rank) : "-", *co = pm->country_rank ? va("#%d", pm->country_rank) : "-";
			float rx = x0 + r.w - WP(20) - UI_TextWidth(n, eu);
			UI_TextAt(rx, cy - UI_CapHeight(n) / 2, n, eu);
			UI_TextBox(Rect(rx - WP(30), cy - WP(8), WP(22), WP(16)), TLabel(WP(9), COL_FG_DIM), HA_CENTER, VA_MIDDLE, "EU");
			rx -= WP(48) + UI_TextWidth(n, co);
			UI_TextAt(rx, cy - UI_CapHeight(n) / 2, n, co);
			Draw_Flag(rx - WP(8) - 17.6f, cy, P->country);
		}
	}
}

static void Draw_PerformancePanel(qwl_rect_t r, const qwl_profile_t *P, const qwl_pmode_t *pm, const char *mode_id)
{
	int idx[PROF_RECENT], n = 0, i, wins = 0, frags = 0, deaths = 0, skill = 0, skill_n = 0, qn = 0, fn = 0;
	float qsum = 0;
	float x0 = r.x, y0 = r.y;
	qwl_text_t sub = TLabel(WP(10), COL_FG_DIM);
	sub.track = 0.3f;

	for (i = 0; i < P->match_count && n < PROF_RECENT; i++) {             // newest first
		if (!strcmp(P->matches[i].mode, mode_id)) idx[n++] = i;
	}
	for (i = 0; i < n; i++) {
		const qwl_pmatch_t *m = &P->matches[idx[i]];
		wins += m->won;
		frags += m->frags; deaths += m->deaths; fn++;
		skill += m->skill_sum; skill_n += m->skill_n;
		if (m->qwlr >= 0) { qsum += m->qwlr; qn++; }
	}

	UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
	Draw_PanelTitle(x0 + WP(20), y0 + WP(19), "RECENT PERFORMANCE");
	Draw_PanelLink(x0 + r.w - WP(20), y0 + WP(20), "SEE MORE STATS", HIT_PSTATS);

	// LAST n MATCHES  -  [badge] 2,132 AVG SKILL LEVEL OF MATCH
	{
		float x = x0 + WP(20), cy = y0 + WP(79);
		qwl_text_t b = TS(F_DISPLAY, WP(11), 0.02f, COL_WHITE);
		x += UI_TextAt(x, cy - UI_CapHeight(sub) / 2, sub, "LAST ") ;
		x += UI_TextAt(x, cy - UI_CapHeight(b) / 2, b, va("%d", n)) + WP(4);
		x += UI_TextAt(x, cy - UI_CapHeight(sub) / 2, sub, "MATCHES") + WP(10);
		if (skill_n && n) {
			int avg = (int)(skill / (float)skill_n + 0.5f);
			x += UI_TextAt(x, cy - UI_CapHeight(sub) / 2, sub, "-") + WP(10);
			UI_Pic(Rect(x, cy - WP(11), WP(22), WP(22)), va("tier-%s", tiers[TierByElo(avg)].name), 1.0f);
			x += WP(28);
			x += UI_TextAt(x, cy - UI_CapHeight(b) / 2, b, FmtThousands(avg)) + WP(8);
			UI_TextAt(x, cy - UI_CapHeight(sub) / 2, sub, "AVG SKILL LEVEL OF MATCH");
		}
	}

	// points trend: our points after each ranked match, oldest to newest
	{
		qwl_rect_t box = Rect(x0 + WP(20), y0 + WP(107), r.w - WP(40), WP(199));
		qwl_text_t l = TLabel(WP(8.5f), COL_FG_FAINT), ax = TS(F_BODY, WP(11), 0, COL_FG_DIM);
		float pts[PROF_RECENT], lo = 1e9f, hi = -1e9f;
		int np = 0;
		l.track = 0.35f;
		UI_NineSlice(box, WP(10), "rr-surface", 1.0f);
		UI_TextAt(box.x + WP(20), box.y + WP(24), l, "POINTS TREND");
		for (i = n - 1; i >= 0; i--) {
			const qwl_pmatch_t *m = &P->matches[idx[i]];
			if (m->ranked && m->elo_after) pts[np++] = (float)m->elo_after;
		}
		for (i = 0; i < np; i++) { lo = min(lo, pts[i]); hi = max(hi, pts[i]); }
		if (np < 2) {
			UI_TextBox(box, TBody(WP(12), COL_FG_DIM), HA_CENTER, VA_MIDDLE, P->state == QWL_LADDER_READY ? "Not enough ranked matches in this mode yet." : "Loading...");
		}
		else {
			qbool up = pts[np - 1] >= pts[0];
			color_t c = up ? COL_WIN : COL_LOSS;
			float px = box.x + WP(20), pw = box.w - WP(40), ptop = box.y + WP(54), pbot = box.y + WP(157);
			float span = max(1.0f, hi - lo), grow = ProfileIn(1, 0, 0.8f);
			int col, cols = (int)(pw / 4);   // a strip every 4 units: the 2D batch is finite
			int d = (int)(pts[np - 1] - pts[0]);
			UI_TextBox(Rect(box.x, box.y + WP(22), box.w - WP(20), 0), TS(F_BODY, WP(11), 0, c), HA_RIGHT, VA_TOP, d >= 0 ? va("+%d", d) : va("%d", d));
			// area: a strip every 2 units, the gradient clipped to the line
			for (col = 0; col < cols; col++) {
				float u = (col + 0.5f) / cols * (np - 1), f = u - floor(u);
				int a = (int)floor(u), b = min(np - 1, a + 1);
				float v = pts[a] + (pts[b] - pts[a]) * f;
				float y = pbot - (v - lo) / span * (pbot - ptop) * grow;
				UI_PicRows(Rect(px + col * pw / cols, y, pw / cols + 0.3f, pbot - y), up ? "trend-fill-win" : "trend-fill-loss",
				           (y - ptop) / (pbot - ptop), 1.0f, 1.0f);
			}
			for (i = 1; i < np; i++) {
				float xa = px + pw * (i - 1) / (np - 1), xb = px + pw * i / (np - 1);
				float ya = pbot - (pts[i - 1] - lo) / span * (pbot - ptop) * grow, yb = pbot - (pts[i] - lo) / span * (pbot - ptop) * grow;
				UI_Line(xa, ya, xb, yb, WP(1.6f), c);
			}
			UI_TextAt(px, box.y + WP(167), ax, va("%d", (int)pts[0]));
			UI_TextBox(Rect(px, box.y + WP(167), pw, 0), ax, HA_RIGHT, VA_TOP, va("%d", (int)pts[np - 1]));
		}
	}

	// six tiles
	{
		const char *labels[6] = { "AVG FRAGS", "WINRATE", "RECORD", "EFFICIENCY", "K / D", "QWLR" };
		const char *vals[6];
		color_t cols[6];
		char rec[24];
		int wr = n ? (int)(100.0f * wins / n + 0.5f) : 0;
		float q = qn ? qsum / qn : -1;
		snprintf(rec, sizeof(rec), "%d-%d", wins, n - wins);
		vals[0] = fn ? va("%.1f", frags / (float)fn) : "-";
		vals[1] = n ? va("%d%%", wr) : "-";
		vals[2] = n ? rec : "-";
		vals[3] = frags + deaths ? va("%d%%", (int)(100.0f * frags / (frags + deaths) + 0.5f)) : "-";
		vals[4] = deaths ? va("%.2f", frags / (float)deaths) : fn ? va("%d", frags) : "-";
		vals[5] = q >= 0 ? va("%.2f", q) : "-";
		for (i = 0; i < 6; i++) cols[i] = COL_WHITE;
		if (n) { cols[1] = WinrateColor(wr); cols[2] = wins * 2 >= n ? COL_WIN : COL_LOSS; }
		if (q >= 0) cols[5] = QwlrColor(q);
		for (i = 0; i < 6; i++) {
			float tw = (r.w - WP(40) - 5 * WP(13)) / 6;
			qwl_rect_t t = Rect(x0 + WP(20) + i * (tw + WP(13)), y0 + WP(323), tw, WP(70));
			float e = ProfileIn(2 + i, 0.05f, 0.55f), old = PushAlpha(e);
			qwl_text_t vt = TS(F_DISPLAY, WP(21), 0.03f, cols[i]), lt = TLabel(WP(8.5f), COL_FG_DIM);
			lt.track = 0.3f;
			t = ROffset(t, 0, WP(8) * (1 - e));
			UI_NineSlice(t, WP(10), "rr-surface", 1.0f);
			UI_TextAt(t.x + WP(16), t.y + WP(26) - UI_CapHeight(vt) / 2, vt, vals[i]);
			if (i == 5) {
				UI_Pic(Rect(t.x + WP(16), t.y + WP(46), WP(8), WP(8)), "logo-mark", 1.0f);
				UI_TextAt(t.x + WP(28), t.y + WP(50) - UI_CapHeight(lt) / 2, lt, labels[i]);
			}
			else UI_TextAt(t.x + WP(16), t.y + WP(50) - UI_CapHeight(lt) / 2, lt, labels[i]);
			PopAlpha(old);
		}
	}
}

// ---- whose profile, which tab --------------------------------------------
//
// The profile shows the signed-in player unless a name elsewhere was pressed
// (ladder, roster, an opponent, a clip's maker or POV): then that player's,
// with BACK to wherever it was opened from.

#define PROF_TABS    7
#define PROF_HIST    8
static const char *prof_tab_names[PROF_TABS] = { "SUMMARY", "MATCHES", "STATISTICS", "MASTERY", "ACHIEVEMENTS", "RELICS", "CLIPS" };
static char   prof_user[40];            // "" = the signed-in player
static int    prof_tab = 0;
static double prof_tab_t0 = -10;        // the tab's content enters from here
static float  ptab_x = -1, ptab_w = 0;
static int    stat_mode = 0;            // Statistics: 0 overall, else 1 + qwl_profile_mode_ids index
static double stat_t0 = -10;
static float  smode_x = -1, smode_w = 0;
static struct { qwl_tab_t tab; char user[40]; int ptab; } prof_hist[PROF_HIST];
static int    prof_hist_n = 0;
static char   prof_opp[QWL_PROFILE_MATCHES][40];   // single-opponent rows: who the name points at

static void Profile_Tab(int t)
{
	t = bound(0, t, PROF_TABS - 1);
	if (t == prof_tab) return;
	prof_tab = t;
	prof_tab_t0 = curtime;
	prof_scroll = prof_scroll_to = 0;
	S_LocalSound("misc/menu1.wav");
}

// Entrance of the i-th element of the current tab's content.
static float TabIn(int i, float step, float dur)
{
	float t = (qwl_page_time.value >= 0 || qwl_autoshot.integer) ? PageClock() : (float)min(curtime - prof_tab_t0, (double)PageClock());
	return EaseOutQuint(Clamp01((t - i * step) / dur));
}

static void Profile_Show(const char *who, int ptab)
{
	strlcpy(prof_user, who, sizeof(prof_user));
	prof_tab = ptab;
	prof_tab_t0 = prof_t0 = curtime;
	prof_scroll = prof_scroll_to = 0;
	if (tab == TAB_PROFILE) {
		page_prev = TAB_PROFILE;     // re-enter in place: the page fades up on its new player
		page_t0 = curtime;
	}
	else Page_Go(TAB_PROFILE);
}

// Open `name`'s profile (the signed-in player's own for NULL / their name).
static void Profile_Open(const char *name)
{
	qwl_me_t me = QWL_API_Me();
	const char *who = (name && name[0] && strcasecmp(name, me.username)) ? name : "";
	if (tab == TAB_PROFILE && !strcasecmp(prof_user, who)) return;
	if (prof_hist_n == PROF_HIST) {
		memmove(prof_hist, prof_hist + 1, sizeof(prof_hist[0]) * (PROF_HIST - 1));
		prof_hist_n--;
	}
	prof_hist[prof_hist_n].tab = tab;
	prof_hist[prof_hist_n].ptab = prof_tab;
	strlcpy(prof_hist[prof_hist_n].user, prof_user, sizeof(prof_hist[0].user));
	prof_hist_n++;
	Profile_Show(who, 0);
	S_LocalSound("misc/menu1.wav");
}

static void Profile_Back(void)
{
	if (!prof_hist_n) { Profile_Show("", 0); return; }
	prof_hist_n--;
	if (prof_hist[prof_hist_n].tab == TAB_PROFILE) Profile_Show(prof_hist[prof_hist_n].user, prof_hist[prof_hist_n].ptab);
	else {
		strlcpy(prof_user, prof_hist[prof_hist_n].user, sizeof(prof_user));
		prof_tab = prof_hist[prof_hist_n].ptab;
		Page_Go(prof_hist[prof_hist_n].tab);
	}
	S_LocalSound("misc/menu1.wav");
}

// A heading set inside a panel: accent tick, title, a hint on the right, a rule.
static void Draw_PanelHead(qwl_rect_t r, const char *title, const char *hint)
{
	Draw_PanelTitle(r.x + WP(20), r.y + WP(20), title);
	if (hint && hint[0]) {
		qwl_text_t h = TLabel(WP(8.5f), COL_FG_FAINT);
		h.track = 0.3f;
		UI_TextBox(Rect(r.x, r.y + WP(22), r.w - WP(20), 0), h, HA_RIGHT, VA_TOP, hint);
	}
	UI_Fill(Rect(r.x + WP(20), r.y + WP(48), r.w - WP(40), 1), QWL_RGB(0xffffff, 16));
}

// A group heading between card grids: diamond, label, a rule fading out.
static void Draw_GroupHead(float x, float y, float w, const char *label, color_t c, const char *count)
{
	qwl_text_t t = TLabel(WP(11), c);
	float tx;
	t.track = 0.25f;
	UI_PicTint(Rect(x - WP(5), y + UI_CapHeight(t) / 2 - WP(8), WP(16), WP(16)), "diamond", c, 1.0f);
	tx = x + WP(16) + UI_TextAt(x + WP(16), y, t, label);
	if (count) tx += WP(10) + UI_TextAt(tx + WP(10), y, TS(F_BODY, WP(11), 0, COL_FG_DIM), count);
	UI_Fill(Rect(tx + WP(14), y + UI_CapHeight(t) / 2, (x + w - tx - WP(14)) * 0.5f, 1), QWL_RGB(0xffffff, 18));
	UI_Fill(Rect(tx + WP(14) + (x + w - tx - WP(14)) * 0.5f, y + UI_CapHeight(t) / 2, (x + w - tx - WP(14)) * 0.5f, 1), QWL_RGB(0xffffff, 7));
}

// A recess with a big figure over a small label (the web's qw-well kpi).
static void Draw_Well(qwl_rect_t r, const char *value, const char *label, color_t c, float vpx)
{
	qwl_text_t v = TS(F_DISPLAY, vpx, 0.03f, c), l = TLabel(WP(8.5f), COL_FG_2);
	float ch = UI_CapHeight(v), lh = UI_CapHeight(l), y = r.y + (r.h - ch - WP(12) - lh) / 2;
	l.track = 0.2f;
	UI_NineSlice(r, WP(10), "rr-surface", 1.0f);
	UI_NineSlice(r, WP(10), "rim-border", 0.5f);
	UI_TextBox(Rect(r.x, y, r.w, 0), v, HA_CENTER, VA_TOP, value);
	UI_TextBox(Rect(r.x, y + ch + WP(12), r.w, 0), l, HA_CENTER, VA_TOP, label);
}

static const char *FmtK(int n)
{
	return n >= 1000000 ? va("%.1fM", n / 1e6) : n >= 10000 ? va("%.1fk", n / 1e3) : FmtThousands(n);
}

// ---- MATCHES ----------------------------------------------------------------

// The web's MatchList: date, mode, opponent, result, points, QWLR, maps.
static float Draw_MatchTable(float x0, float y0, float w, const qwl_profile_t *P, int max_rows, qbool full)
{
	static const float cx[7] = { 14, 98, 177, 433, 561, 669, 766 };
	static const char *heads[7] = { "DATE", "MODE", "OPPONENT", "RESULT", "POINTS", "QWLR", "MAPS" };
	int rows = min(P->match_count, max_rows), i, k;
	float h = WP(40) + rows * WP(50) + (rows ? 0 : WP(60));
	qwl_text_t ht = TLabel(WP(9.5f), COL_FG_DIM);
	ht.track = 0.3f;

	if (full) {
		Draw_PanelTitle(x0, y0 - WP(31), "MATCH HISTORY");
		if (P->match_total) {
			qwl_text_t c = TS(F_BODY, WP(11), 0, COL_FG_DIM);
			UI_TextAt(x0 + WP(13) + UI_TextWidth(TLabel(WP(14), 0), "MATCH HISTORY") + WP(30), y0 - WP(30), c,
			          va("%d of %d", rows, P->match_total));
		}
		Draw_PanelLink(x0 + w, y0 - WP(30), "FULL HISTORY ON THE WEB", HIT_PALL);
	}
	else {
		Draw_PanelTitle(x0, y0 - WP(31), "LAST MATCHES");
		Draw_PanelLink(x0 + w, y0 - WP(30), "SEE FULL MATCH HISTORY", HIT_PSEEALL);
	}
	UI_NineSlice(Rect(x0, y0, w, h), WP(12), "rr-surface-grad", 1.0f);
	for (k = 0; k < 7; k++) UI_TextAt(x0 + WP(cx[k]), y0 + WP(20) - UI_CapHeight(ht) / 2, ht, heads[k]);
	UI_Fill(Rect(x0, y0 + WP(40), w, 1), QWL_RGB(0xffffff, 14));
	if (!rows) {
		UI_TextBox(Rect(x0, y0 + WP(40), w, WP(60)), TBody(WP(12), COL_FG_DIM), HA_CENTER, VA_MIDDLE, P->state == QWL_LADDER_READY ? "No matches yet." : "Loading...");
	}
	for (i = 0; i < rows; i++) {
		const qwl_pmatch_t *m = &P->matches[i];
		qwl_rect_t row = Rect(x0, y0 + WP(40) + i * WP(50), w, WP(50));
		float cy = row.y + row.h / 2, e = full ? TabIn(1 + min(i, 14), 0.025f, 0.5f) : HeaderIn(6 + i, 0.03f, 0.5f), old = PushAlpha(e);
		qbool hot = UI_Hover() == HIT_PMATCH0 + i;
		int d = m->elo_after - m->elo_before;
		if (row.y > CH || row.y + row.h < BAR_H) { PopAlpha(old); continue; }   // off screen
		prof_match_ids[i] = m->id;
		if (hot) UI_Fill(Rect(row.x, row.y, row.w, row.h), QWL_RGB(0xffffff, 8));
		if (i) UI_Fill(Rect(row.x, row.y, row.w, 1), QWL_RGB(0xffffff, 10));
		UI_Fill(Rect(row.x, row.y + 1, WP(3), row.h - 2), m->won ? COL_WIN : COL_LOSS);
		UI_TextAt(row.x + WP(cx[0]), cy - WP(9), TLabel(WP(9.5f), COL_WHITE), FmtDate(m->when, "%b %d"));
		UI_TextAt(row.x + WP(cx[0]), cy + WP(4), TS(F_BODY, WP(9.5f), 0, COL_FG_DIM), FmtDate(m->when, "%H:%M"));
		UI_TextBox(Rect(row.x + WP(cx[1]), row.y, 0, row.h), TLabel(WP(10), COL_ACCENT), HA_LEFT, VA_MIDDLE, UI_Upper(m->mode));
		UI_Region(HIT_PMATCH0 + i, row);
		{
			// a single opponent is a name you can press: their profile
			qbool single = m->opponents[0] && !strchr(m->opponents, ',');
			qbool ohot = single && UI_Hover() == HIT_POPP0 + i;
			qwl_text_t ot = TBody(WP(13), ohot ? COL_ACCENT_HOT : COL_FG);
			float ow = min(UI_TextWidth(ot, m->opponents), WP(cx[3] - cx[2] - 16));
			UI_TextFit(row.x + WP(cx[2]), cy - UI_CapHeight(ot) / 2, ot, WP(cx[3] - cx[2] - 16), m->opponents[0] ? m->opponents : "-");
			if (single) {
				strlcpy(prof_opp[i], m->opponents, sizeof(prof_opp[0]));
				if (ohot) UI_Fill(Rect(row.x + WP(cx[2]), cy + UI_CapHeight(ot) / 2 + WP(3), ow, 1), COL_ACCENT_HOT);
				UI_Region(HIT_POPP0 + i, Rect(row.x + WP(cx[2]) - WP(4), cy - WP(12), ow + WP(8), WP(24)));
			}
		}
		{
			qwl_rect_t pill = Rect(row.x + WP(cx[3]), cy - WP(10), WP(20), WP(20));
			qwl_text_t s = TS(F_DISPLAY, WP(15), 0.02f, m->won ? COL_WIN : COL_LOSS), s2 = TS(F_DISPLAY, WP(15), 0.02f, COL_FG_2);
			float x = pill.x + WP(28);
			UI_NineSlice(pill, WP(4), m->won ? "rr-win-dim" : "rr-loss-dim", 1.0f);
			UI_TextBox(pill, TLabel(WP(10), m->won ? COL_WIN : COL_LOSS), HA_CENTER, VA_MIDDLE, m->won ? "W" : "L");
			x += UI_TextAt(x, cy - UI_CapHeight(s) / 2, s, va("%d", m->score_us)) + WP(8);
			x += UI_TextAt(x, cy - UI_CapHeight(s2) / 2, s2, ":") + WP(8);
			UI_TextAt(x, cy - UI_CapHeight(s2) / 2, s2, va("%d", m->score_them));
		}
		if (m->elo_before) {
			qwl_text_t p = TS(F_DISPLAY, WP(15), 0.02f, COL_WHITE), dt = TS(F_DISPLAY, WP(10), 0.02f, d >= 0 ? COL_WIN : COL_LOSS);
			float x = row.x + WP(cx[4]);
			x += UI_TextAt(x, cy - UI_CapHeight(p) / 2, p, va("%d", m->elo_after)) + WP(5);
			UI_TextAt(x, cy - UI_CapHeight(dt) / 2 + WP(1), dt, d >= 0 ? va("+%d", d) : va("%d", d));
		}
		else UI_TextAt(row.x + WP(cx[4]), cy - UI_CapHeight(TBody(WP(13), 0)) / 2, TBody(WP(13), COL_FG_DIM), "-");
		if (m->qwlr >= 0) {
			// QWLR chip: tinted by its tier, a bar along the bottom
			color_t c = QwlrColor(m->qwlr);
			qwl_rect_t chip = Rect(row.x + WP(cx[5]), cy - WP(13), WP(50), WP(26));
			UI_NineSlice(chip, WP(6), m->qwlr >= 1.3f ? "rr-win-dim" : m->qwlr >= 0.9f ? "rr-surface-3" : "rr-loss-dim", 1.0f);
			UI_TextBox(Rect(chip.x, chip.y - WP(2), chip.w, chip.h), TS(F_DISPLAY, WP(13), 0.02f, c), HA_CENTER, VA_MIDDLE, va("%.2f", m->qwlr));
			UI_Fill(Rect(chip.x + WP(5), chip.y + chip.h - WP(5), (chip.w - WP(10)) * min(1.0f, m->qwlr / 2.5f), WP(2)), c);
		}
		else UI_TextAt(row.x + WP(cx[5] + 18), cy - UI_CapHeight(TBody(WP(13), 0)) / 2, TBody(WP(13), COL_FG_DIM), "-");
		{
			float x = row.x + WP(cx[6]);
			for (k = 0; k < m->map_count; k++) {
				qwl_text_t mt = TLabel(WP(10), COL_FG);
				float mw = UI_TextWidth(mt, UI_Upper(m->maps[k])) + WP(14);
				mt.track = 0.05f;
				if (x + mw > row.x + row.w - WP(8)) break;
				UI_NineSlice(Rect(x, cy - WP(10), mw, WP(20)), WP(4), "rr-surface-3", 1.0f);
				UI_TextBox(Rect(x, cy - WP(10), mw, WP(20)), mt, HA_CENTER, VA_MIDDLE, UI_Upper(m->maps[k]));
				x += mw + WP(6);
			}
		}
		PopAlpha(old);
	}
	return h;
}

// ---- STATISTICS -------------------------------------------------------------

static const char *StatModeId(int i) { return i == 0 ? "overall" : qwl_profile_mode_ids[i - 1]; }
static const char *StatModeLabel(int i) { return i == 0 ? "OVERALL" : UI_Upper(qwl_mock_modes[i - 1].label); }

static void Stat_Mode(int m, const qwl_profile_t *P)
{
	if (m < 0 || m > QWL_PROFILE_MODES || m == stat_mode) return;
	if (m > 0 && !P->modes[m - 1].played) return;
	stat_mode = m;
	stat_t0 = curtime;
	S_LocalSound("misc/menu1.wav");
}

static float StatIn(int i, float step, float dur)
{
	float t = (qwl_page_time.value >= 0 || qwl_autoshot.integer) ? PageClock()
	        : (float)min(min(curtime - stat_t0, curtime - prof_tab_t0), (double)PageClock());
	return EaseOutQuint(Clamp01((t - i * step) / dur));
}

static float Draw_StatsTab(float x0, float y0, float w, const qwl_profile_t *P, const char *who, float dt)
{
	static qwl_career_t C;   // kept between frames: refreshed only when it changes
	float y = y0, e, old;
	int i, wins = 0, losses = 0, games, wr;

	// mode pills: overall + every mode, unplayed ones dimmed (the web's selector)
	{
		qwl_text_t ct = TLabel(WP(12.5f), COL_FG_2);
		float x = x0, tx = 0, tw = 0;
		ct.track = 0.2f;
		for (i = 0; i <= QWL_PROFILE_MODES; i++) {
			float bw = UI_TextWidth(ct, StatModeLabel(i)) + WP(32);
			if (i == stat_mode) { tx = x; tw = bw; }
			x += bw + WP(6);
		}
		if (smode_x < 0) { smode_x = tx; smode_w = tw; }
		smode_x = UI_Ease(smode_x, tx, dt, 16.0f);
		smode_w = UI_Ease(smode_w, tw, dt, 16.0f);
		e = TabIn(0, 0, 0.5f); old = PushAlpha(e);
		UI_NineSlice(Rect(smode_x, y, smode_w, WP(34)), WP(6), "rr-accent-dim", 1.0f);
		x = x0;
		for (i = 0; i <= QWL_PROFILE_MODES; i++) {
			const char *lab = StatModeLabel(i);
			float bw = UI_TextWidth(ct, lab) + WP(32);
			qbool played = i == 0 || P->modes[i - 1].played;
			ct.color = i == stat_mode ? COL_ACCENT_HOT : !played ? COL_FG_FAINT : UI_Hover() == HIT_SMODE0 + i ? COL_WHITE : COL_FG_2;
			UI_TextBox(Rect(x, y, bw, WP(34)), ct, HA_CENTER, VA_MIDDLE, lab);
			if (played) UI_Region(HIT_SMODE0 + i, Rect(x, y, bw, WP(34)));
			x += bw + WP(6);
		}
		PopAlpha(old);
		y += WP(54);
	}

	if (stat_mode == 0) {
		for (i = 0; i < QWL_PROFILE_MODES; i++) { wins += P->modes[i].wins; losses += P->modes[i].losses; }
	}
	else { wins = P->modes[stat_mode - 1].wins; losses = P->modes[stat_mode - 1].losses; }
	games = wins + losses;
	wr = games ? (int)(100.0f * wins / games + 0.5f) : -1;

	QWL_API_Career(who, StatModeId(stat_mode), &C);
	if (C.state != QWL_LADDER_READY) {
		qwl_text_t t = TLabel(WP(11), C.state == QWL_LADDER_FAILED ? COL_LOSS : COL_FG_DIM);
		t.track = 0.3f;
		UI_TextAt(x0 + WP(4), y + WP(30), t, C.state == QWL_LADDER_FAILED ? va("STATS UNAVAILABLE  -  %s", C.error) : "LOADING STATS...");
		return y + WP(80);
	}
	if (!C.matches) {
		qwl_rect_t r = Rect(x0, y, w, WP(150));
		e = StatIn(1, 0, 0.6f); old = PushAlpha(e);
		UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
		UI_TextBox(Rect(r.x, r.y + WP(52), r.w, 0), TLabel(WP(13), COL_FG_2), HA_CENTER, VA_TOP, va("NO %s MATCHES YET", StatModeLabel(stat_mode)));
		UI_TextBox(Rect(r.x, r.y + WP(80), r.w, 0), TBody(WP(12), COL_FG_DIM), HA_CENTER, VA_TOP,
		           va("Stats appear here once %s plays ranked games.", P->username));
		PopAlpha(old);
		return y + r.h;
	}

	// ---- hero: the win-rate gauge beside six career figures
	{
		qwl_rect_t g = Rect(x0, y, WP(280), WP(296)), k = Rect(x0 + WP(296), y, w - WP(296), WP(296));
		float cx = g.x + g.w / 2, cy = g.y + WP(150), rad = WP(62), sweep;
		qwl_text_t big = TS(F_DISPLAY, WP(40), 0.02f, COL_WHITE), pc = TS(F_DISPLAY, WP(20), 0, COL_ACCENT), lab = TLabel(WP(8), COL_FG_DIM);
		lab.track = 0.35f;
		e = StatIn(1, 0, 0.7f); old = PushAlpha(e);
		g = ROffset(g, 0, WP(12) * (1 - e));
		UI_NineSlice(g, WP(12), "rr-surface-grad", 1.0f);
		UI_Pic(Rect(g.x - g.w * 0.3f, g.y - g.h * 0.5f, g.w * 1.2f, g.h * 1.1f), "glow-accent", 0.22f);
		UI_NineSlice(g, WP(12), "rim-accent", 0.55f);
		Draw_PanelHead(g, stat_mode ? va("%s WIN RATE", StatModeLabel(stat_mode)) : "OVERALL WIN RATE", NULL);
		cy = g.y + WP(150);
		// a baked sprite, a frame per percent (tools/qwl_assets.py ring_arc): the
		// ring's radius is 0.40 of its cell
		sweep = (wr >= 0 ? wr / 100.0f : 0) * EaseOutQuint(StatIn(2, 0, 1.1f));
		UI_Sprite(RCentered(Rect(cx, cy, 0, 0), rad / 0.40f, rad / 0.40f), "ring-arc", (int)(sweep * 100 + 0.5f), 11, 101, 1.0f);
		{
			const char *v = wr >= 0 ? va("%d", (int)(wr * EaseOutQuint(StatIn(2, 0, 1.1f)) + 0.5f)) : "-";
			float vw = UI_TextWidth(big, v), pw = wr >= 0 ? UI_TextWidth(pc, "%") : 0;
			UI_TextAt(cx - (vw + pw) / 2, cy - UI_CapHeight(big) / 2 - WP(6), big, v);
			if (wr >= 0) UI_TextAt(cx - (vw + pw) / 2 + vw + WP(2), cy - UI_CapHeight(big) / 2 - WP(6) + UI_CapHeight(big) - UI_CapHeight(pc), pc, "%");
			UI_TextBox(Rect(g.x, cy + UI_CapHeight(big) / 2 + WP(4), g.w, 0), lab, HA_CENTER, VA_TOP, "WIN RATE");
		}
		{
			struct { const char *v, *l; color_t c; } gs[3];
			char a[12], b[12], c[12];
			snprintf(a, sizeof(a), "%d", wins); snprintf(b, sizeof(b), "%d", losses); snprintf(c, sizeof(c), "%d", games);
			gs[0].v = a; gs[0].l = "WINS"; gs[0].c = COL_WIN;
			gs[1].v = b; gs[1].l = "LOSSES"; gs[1].c = COL_LOSS;
			gs[2].v = c; gs[2].l = "GAMES"; gs[2].c = COL_FG_2;
			for (i = 0; i < 3; i++) {
				float sx = g.x + g.w / 2 + (i - 1) * WP(76);
				qwl_text_t v = TS(F_DISPLAY, WP(19), 0.02f, gs[i].c);
				UI_TextBox(Rect(sx - WP(38), g.y + WP(242), WP(76), 0), v, HA_CENTER, VA_TOP, gs[i].v);
				UI_TextBox(Rect(sx - WP(38), g.y + WP(242) + UI_CapHeight(v) + WP(7), WP(76), 0), lab, HA_CENTER, VA_TOP, gs[i].l);
				if (i) UI_Fill(Rect(sx - WP(38), g.y + WP(242), 1, WP(28)), QWL_RGB(0xffffff, 22));
			}
		}
		PopAlpha(old);

		e = StatIn(2, 0, 0.7f); old = PushAlpha(e);
		k = ROffset(k, 0, WP(12) * (1 - e));
		UI_NineSlice(k, WP(12), "rr-surface-grad", 1.0f);
		Draw_PanelHead(k, "CAREER", va("%d MATCHES  -  %d MAPS", C.matches, C.maps_played));
		{
			const char *labels[6] = { "EFFICIENCY", "K / D", "AVG FRAGS", "MATCHES", "FRAGSTREAK", "QUAD SPREE" };
			const char *vals[6];
			char b[6][16];
			snprintf(b[0], 16, "%d%%", C.efficiency); snprintf(b[1], 16, "%.2f", C.kd); snprintf(b[2], 16, "%.1f", C.avg_frags);
			snprintf(b[3], 16, "%d", C.matches);
			snprintf(b[4], 16, "%s", C.best_spree > 0 ? va("%d", C.best_spree) : "-");
			snprintf(b[5], 16, "%s", C.best_quad_run > 0 ? va("%d", C.best_quad_run) : "-");
			for (i = 0; i < 6; i++) vals[i] = b[i];
			for (i = 0; i < 6; i++) {
				qwl_rect_t in = Rect(k.x + WP(20), k.y + WP(66), k.w - WP(40), k.h - WP(86));
				float ei = StatIn(3 + i, 0.04f, 0.5f), o2 = PushAlpha(ei);
				Draw_Well(ROffset(RCell(in, 3, 2, WP(12), i), 0, WP(8) * (1 - ei)), vals[i], labels[i], i == 0 ? COL_WIN : COL_WHITE, WP(30));
				PopAlpha(o2);
			}
		}
		PopAlpha(old);
		y += WP(296) + WP(20);
	}

	// ---- match awards (team modes)
	if (C.mvp_eligible > 0) {
		qwl_rect_t r = Rect(x0, y, w, WP(170));
		char a[12], b[12], c[12];
		e = StatIn(4, 0, 0.6f); old = PushAlpha(e);
		UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
		Draw_PanelHead(r, "MATCH AWARDS", va("%d TEAM SERIES", C.mvp_eligible));
		snprintf(a, sizeof(a), "%d", C.match_mvps); snprintf(b, sizeof(b), "%d", C.map_mvps);
		snprintf(c, sizeof(c), "%d%%", (int)(100.0f * C.match_mvps / C.mvp_eligible + 0.5f));
		{
			qwl_rect_t in = Rect(r.x + WP(20), r.y + WP(66), r.w - WP(40), WP(84));
			Draw_Well(RCol(in, 3, WP(12), 0), a, "PLAYER OF THE MATCH", COL_GOLD, WP(30));
			Draw_Well(RCol(in, 3, WP(12), 1), b, "MAP MVPS", COL_WHITE, WP(30));
			Draw_Well(RCol(in, 3, WP(12), 2), c, "MVP RATE", COL_WHITE, WP(30));
		}
		PopAlpha(old);
		y += r.h + WP(20);
	}

	// ---- item control: the item, its per-map average, the total
	{
		static const char *art[QWL_CAREER_ITEMS] = { "red-armor", "yellow-armor", "green-armor", "mega-health", "quad", "pent", "ring" };
		static const float aspect[QWL_CAREER_ITEMS] = { 256 / 191.0f, 256 / 191.0f, 256 / 192.0f, 256 / 251.0f, 184 / 256.0f, 244 / 256.0f, 246 / 256.0f };
		static const unsigned glow[QWL_CAREER_ITEMS] = { 0xff2e43, 0xf5c542, 0x34d977, 0xffffff, 0x4aa3ff, 0xff2e43, 0xe6b44d };
		qwl_rect_t r = Rect(x0, y, w, WP(200));
		qbool any = false;
		for (i = 0; i < QWL_CAREER_ITEMS; i++) any |= C.items[i] > 0;
		if (any) {
			e = StatIn(5, 0, 0.6f); old = PushAlpha(e);
			UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
			Draw_PanelHead(r, "ITEM CONTROL", "AVG PER MAP  -  TOTAL");
			for (i = 0; i < QWL_CAREER_ITEMS; i++) {
				qwl_rect_t c = RCol(Rect(r.x + WP(20), r.y + WP(64), r.w - WP(40), WP(120)), QWL_CAREER_ITEMS, WP(8), i);
				float a = C.items[i] ? 1.0f : 0.4f, o2 = PushAlpha(a), ih = WP(50), iw = ih * aspect[i];
				float ei = StatIn(6 + i, 0.04f, 0.5f);
				float avg = C.items_avg[i] >= -1.5f ? C.items_avg[i] : C.maps_played ? C.items[i] / (float)C.maps_played : 0;
				qwl_text_t v = TS(F_DISPLAY, WP(21), 0.02f, COL_WHITE), t = TS(F_BODY, WP(10), 0, COL_FG_DIM);
				UI_PicTint(Rect(c.x + c.w / 2 - WP(40), c.y - WP(4), WP(80), WP(60)), "glow-white", QWL_RGB(glow[i], 255), 0.32f * ei);
				UI_Pic(Rect(c.x + c.w / 2 - iw / 2, c.y + WP(4) + WP(6) * (1 - ei), iw, ih), va("items/%s", art[i]), ei);
				UI_TextBox(Rect(c.x, c.y + WP(68), c.w, 0), v, HA_CENTER, VA_TOP, C.items_avg[i] == -1 ? "-" : va("%.1f", avg));
				UI_TextBox(Rect(c.x, c.y + WP(68) + UI_CapHeight(v) + WP(8), c.w, 0), t, HA_CENTER, VA_TOP, FmtThousands(C.items[i]));
				PopAlpha(o2);
			}
			PopAlpha(old);
			y += r.h + WP(20);
		}
	}

	// ---- weapon control: RL and LG, taken / dropped / enemy kills / transfers
	{
		static const char *wk[2] = { "rl", "lg" }, *lab[4] = { "TAKEN", "DROPPED", "ENEMY KILLS", "TRANSFERS" };
		static const float aspect[2] = { 256 / 129.0f, 256 / 142.0f };
		qwl_rect_t r = Rect(x0, y, w, WP(68) + 2 * WP(76) + WP(14));
		e = StatIn(7, 0, 0.6f); old = PushAlpha(e);
		UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
		Draw_PanelHead(r, "WEAPON CONTROL", "AVG PER MAP  -  TOTAL");
		for (i = 0; i < 2; i++) {
			float ry = r.y + WP(64) + i * WP(80), cy = ry + WP(36);
			int j;
			if (i) UI_Fill(Rect(r.x + WP(20), ry - WP(2), r.w - WP(40), 1), QWL_RGB(0xffffff, 12));
			UI_PicTint(Rect(r.x + WP(16), cy - WP(28), WP(96), WP(44)), "glow-white", COL_WHITE, 0.10f);
			UI_Pic(Rect(r.x + WP(64) - WP(36) * aspect[i] / 2, cy - WP(26), WP(36) * aspect[i], WP(36)), va("items/%s", wk[i]), 1.0f);
			UI_TextBox(Rect(r.x + WP(20), cy + WP(16), WP(88), 0), TLabel(WP(9), COL_FG_2), HA_CENTER, VA_TOP, UI_Upper(wk[i]));
			for (j = 0; j < 4; j++) {
				qwl_rect_t c = RCol(Rect(r.x + WP(130), ry + WP(4), r.w - WP(150), WP(64)), 4, WP(10), j);
				int n = C.control[i][j];
				float avg = C.control_avg[i][j] >= -1.5f ? C.control_avg[i][j] : C.maps_played ? n / (float)C.maps_played : 0;
				float o2 = PushAlpha(n ? 1.0f : 0.4f);
				qwl_text_t v = TS(F_DISPLAY, WP(21), 0.02f, COL_WHITE), t = TS(F_BODY, WP(10), 0, COL_FG_DIM), l = TLabel(WP(8), COL_FG_DIM);
				l.track = 0.3f;
				UI_TextBox(Rect(c.x, c.y + WP(6), c.w, 0), v, HA_CENTER, VA_TOP, C.control_avg[i][j] == -1 ? "-" : va("%.1f", avg));
				UI_TextBox(Rect(c.x, c.y + WP(6) + UI_CapHeight(v) + WP(8), c.w, 0), t, HA_CENTER, VA_TOP, FmtThousands(n));
				UI_TextBox(Rect(c.x, c.y + WP(6) + UI_CapHeight(v) + WP(26), c.w, 0), l, HA_CENTER, VA_TOP, lab[j]);
				PopAlpha(o2);
			}
		}
		PopAlpha(old);
		y += r.h + WP(20);
	}

	// ---- combat totals | weapon accuracy, side by side
	{
		struct { const char *l; char v[24]; } rows[9];
		int n = 0;
		float cw = (w - WP(20)) / 2, rh = WP(36), h;
		qwl_rect_t a, b;
#define ROW(lab, ...) do { rows[n].l = lab; snprintf(rows[n].v, sizeof(rows[n].v), __VA_ARGS__); n++; } while (0)
		ROW("KILLS", "%s", FmtThousands(C.kills));
		ROW("SPAWN FRAGS", "%s", FmtThousands(C.spawn_frags));
		ROW("SUICIDES", "%s", FmtThousands(C.suicides));
		if (C.teamkills > 0) ROW("TEAMKILLS", "%s", FmtThousands(C.teamkills));
		ROW("DMG GIVEN", "%s", FmtThousands(C.dmg_given));
		ROW("DMG TAKEN", "%s", FmtThousands(C.dmg_taken));
		ROW("DMG / DEATH", "%s", FmtThousands(C.avg_taken_to_die >= 0 ? (int)C.avg_taken_to_die : C.deaths ? C.dmg_taken / C.deaths : 0));
		if (C.dmg_team > 0) ROW("TEAM DMG", "%s", FmtThousands(C.dmg_team));
		if (C.dmg_self > 0) ROW("SELF DMG", "%s", FmtThousands(C.dmg_self));
#undef ROW
		h = WP(66) + max(n, QWL_WEAPONS) * rh + WP(10);
		a = Rect(x0, y, cw, h);
		b = Rect(x0 + cw + WP(20), y, cw, h);
		e = StatIn(8, 0, 0.6f); old = PushAlpha(e);
		UI_NineSlice(a, WP(12), "rr-surface-grad", 1.0f);
		UI_NineSlice(b, WP(12), "rr-surface-grad", 1.0f);
		Draw_PanelHead(a, "COMBAT", "TOTALS");
		Draw_PanelHead(b, "WEAPON ACCURACY", "ACC  -  KILLS");
		for (i = 0; i < n; i++) {
			qwl_rect_t row = Rect(a.x + WP(20), a.y + WP(60) + i * (h - WP(70)) / n, a.w - WP(40), (h - WP(70)) / n);
			qwl_text_t l = TLabel(WP(10), COL_FG_2), v = TS(F_DISPLAY, WP(17), 0.02f, COL_WHITE);
			l.track = 0.2f;
			if (i) UI_Fill(Rect(row.x, row.y, row.w, 1), QWL_RGB(0xffffff, 9));
			UI_TextBox(row, l, HA_LEFT, VA_MIDDLE, rows[i].l);
			UI_TextBox(row, v, HA_RIGHT, VA_MIDDLE, rows[i].v);
		}
		for (i = 0; i < QWL_WEAPONS; i++) {
			qwl_rect_t row = Rect(b.x + WP(20), b.y + WP(60) + i * (h - WP(70)) / QWL_WEAPONS, b.w - WP(40), (h - WP(70)) / QWL_WEAPONS);
			int acc = C.weapons[i].accuracy;
			qbool unused = acc < 0 && !C.weapons[i].kills;
			float o2 = PushAlpha(unused ? 0.4f : 1.0f), bw = WP(120), fill = acc > 0 ? acc / 100.0f * EaseOutQuint(StatIn(9 + i, 0.04f, 0.9f)) : 0;
			qwl_text_t l = TLabel(WP(10), COL_FG_2), v = TS(F_DISPLAY, WP(17), 0.02f, acc >= 0 ? COL_WHITE : COL_FG_FAINT), k = TS(F_BODY, WP(11), 0, COL_FG_DIM);
			l.track = 0.2f;
			if (i) UI_Fill(Rect(row.x, row.y, row.w, 1), QWL_RGB(0xffffff, 9));
			UI_TextBox(row, l, HA_LEFT, VA_MIDDLE, UI_Upper(qwl_weapon_ids[i]));
			// accuracy as a bar, the web's figure beside it
			UI_NineSlice(Rect(row.x + WP(56), row.y + row.h / 2 - WP(3), bw, WP(6)), WP(3), "rr-surface-3", 1.0f);
			if (fill > 0) UI_NineSlice(Rect(row.x + WP(56), row.y + row.h / 2 - WP(3), max(WP(6), bw * fill), WP(6)), WP(3), "rr-accent", 1.0f);
			UI_TextBox(Rect(row.x, row.y, row.w - WP(64), row.h), v, HA_RIGHT, VA_MIDDLE, acc >= 0 ? va("%d%%", acc) : "-");
			UI_TextBox(row, k, HA_RIGHT, VA_MIDDLE, FmtThousands(C.weapons[i].kills));
			PopAlpha(o2);
		}
		PopAlpha(old);
		y += h + WP(20);
	}

	// ---- win rate per map: glowing bars, hot streaks flagged
	if (C.map_count) {
		qwl_rect_t r = Rect(x0, y, w, WP(66) + C.map_count * WP(34) + WP(8));
		e = StatIn(10, 0, 0.6f); old = PushAlpha(e);
		UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
		Draw_PanelHead(r, "WIN RATE PER MAP", "WIN%  -  W-L");
		for (i = 0; i < C.map_count; i++) {
			float ry = r.y + WP(62) + i * WP(34), cy = ry + WP(15), bx = r.x + WP(130), bw = r.w - WP(130) - WP(170);
			int mwr = C.maps[i].winrate;
			color_t c = mwr >= 50 ? COL_WIN : COL_LOSS;
			float grow = EaseOutQuint(StatIn(11 + i, 0.03f, 0.9f));
			qwl_text_t l = TLabel(WP(10.5f), COL_FG_2), v = TS(F_DISPLAY, WP(15), 0.02f, c), k = TS(F_BODY, WP(11), 0, COL_FG_DIM);
			l.track = 0.08f;
			UI_TextFit(r.x + WP(20), cy - UI_CapHeight(l) / 2, l, WP(100), UI_Upper(C.maps[i].map));
			UI_NineSlice(Rect(bx, cy - WP(5), bw, WP(10)), WP(5), "rr-bg", 0.8f);
			UI_PicTint(Rect(bx - WP(6), cy - WP(14), (bw * max(2, mwr) / 100.0f) * grow + WP(12), WP(28)), "glow-line", c, 0.5f);
			UI_NineSliceTint(Rect(bx, cy - WP(5), max(WP(10), bw * max(2, mwr) / 100.0f * grow), WP(10)), WP(5), "rr-white", c, 1.0f);
			UI_TextBox(Rect(bx + bw, ry, WP(62), WP(30)), v, HA_RIGHT, VA_MIDDLE, va("%d%%", mwr));
			UI_TextBox(Rect(bx + bw, ry, WP(118), WP(30)), k, HA_RIGHT, VA_MIDDLE, va("%d-%d", C.maps[i].wins, C.maps[i].losses));
			if (C.maps[i].streak >= 3) {
				UI_PicTint(Rect(r.x + r.w - WP(46), cy - WP(8), WP(16), WP(16)), "icon-flame", COL_ACCENT_HOT, 1.0f);
				UI_TextAt(r.x + r.w - WP(28), cy - UI_CapHeight(TS(F_DISPLAY, WP(12), 0, 0)) / 2, TS(F_DISPLAY, WP(12), 0, COL_WIN), va("%d", C.maps[i].streak));
			}
		}
		PopAlpha(old);
		y += r.h;
	}
	return y;
}

// ---- MASTERY ----------------------------------------------------------------

static const unsigned rarity_light[5] = { 0x8b929c, 0x3b9dff, 0xb06bff, 0xf5b21a, 0xff4133 };
static color_t RarityC(int r, int a) { return QWL_RGB(rarity_light[bound(0, r, 4)], a); }

// One mastery track (the web's MasteryCard): art, name, the tier reached,
// the climb to the next one, and the ladder of all of them.
static void Draw_MasteryCard(qwl_rect_t r, const qwl_achs_t *A, int f, int idx)
{
	const char *names[5] = { "COMMON", "RARE", "EPIC", "LEGENDARY", "MYTHIC" };
	int cur = A->fams[f].current, n = A->fams[f].tier_count, tier = 0, i, goal;
	qbool maxed;
	float pct, e = TabIn(1 + idx, 0.045f, 0.6f), old = PushAlpha(e);
	int prev, next;
	color_t id, gc;
	char key[24];
	for (i = 0; i < n; i++) if (cur >= A->fams[f].tiers[i].threshold) tier = i + 1;
	maxed = tier >= n;
	goal = maxed ? n - 1 : tier;
	prev = tier > 0 ? A->fams[f].tiers[tier - 1].threshold : 0;
	next = maxed ? A->fams[f].tiers[n - 1].threshold : A->fams[f].tiers[tier].threshold;
	pct = maxed ? 1.0f : bound(0.0f, (cur - prev) / (float)max(1, next - prev), 1.0f);
	id = tier > 0 ? RarityC(A->fams[f].tiers[tier - 1].rarity, 255) : QWL_RGB(0x5a616b, 255);
	gc = RarityC(A->fams[f].tiers[goal].rarity, 255);

	r = ROffset(r, 0, WP(10) * (1 - e));
	UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
	if (tier > 0) UI_PicTint(Rect(r.x - r.w * 0.25f, r.y - r.h * 0.7f, r.w * 0.9f, r.h * 1.4f), "glow-white", id, 0.16f);
	UI_NineSliceTint(r, WP(12), "rim-white", id, tier > 0 ? 0.28f : 0.10f);
	UI_PicTint(Rect(r.x + WP(8), r.y - WP(1), r.w * 0.6f, WP(3)), "glow-line", id, tier > 0 ? 0.9f : 0.35f);

	// header: art, name + tier, the count
	{
		qwl_rect_t art = Rect(r.x + WP(14), r.y + WP(14), WP(52), WP(52));
		qwl_text_t nt = THead(WP(15), COL_WHITE), st = TLabel(WP(8.5f), COL_FG_DIM), ct = TS(F_DISPLAY, WP(22), 0.02f, tier > 0 ? COL_WHITE : COL_FG_FAINT);
		const char *wkey = A->fams[f].id;
		float x = art.x + art.w + WP(12);
		st.track = 0.15f;
		strlcpy(key, wkey, sizeof(key));
		if (strstr(key, "-kills")) *strstr(key, "-kills") = '\0';
		UI_NineSlice(art, WP(8), "rr-ink", 1.0f);
		UI_PicTint(RInset(art, -WP(6)), "glow-white", id, 0.25f);
		UI_NineSliceTint(art, WP(8), "rim-white", id, 0.3f);
		if (UI_PicExists(va("mastery/%s", key))) UI_Pic(art, va("mastery/%s", key), 1.0f);
		else UI_TextBox(art, THead(WP(16), id), HA_CENTER, VA_MIDDLE, va("%c", toupper(A->fams[f].name[0])));
		UI_TextFit(x, art.y + WP(10), nt, r.w - (x - r.x) - WP(100), A->fams[f].name);
		{
			float sx = x;
			if (tier > 0) {
				qwl_text_t tt = st;
				tt.color = id;
				sx += UI_TextAt(sx, art.y + WP(34), tt, names[A->fams[f].tiers[tier - 1].rarity]);
				sx += UI_TextAt(sx, art.y + WP(34), st, "  -  ");
			}
			UI_TextFit(sx, art.y + WP(34), st, r.x + r.w - WP(100) - sx, UI_Upper(A->fams[f].unit));
		}
		UI_TextBox(Rect(r.x, art.y + WP(14), r.w - WP(16), 0), ct, HA_RIGHT, VA_TOP, FmtThousands(cur));
	}

	// the climb
	{
		float bx = r.x + WP(14), bw = r.w - WP(28), by = r.y + WP(96), grow = EaseOutQuint(TabIn(2 + idx, 0.05f, 1.1f));
		qwl_text_t tl = TLabel(WP(8), id), pt = TS(F_DISPLAY, WP(11), 0, id);
		tl.track = 0.15f;
		UI_TextAt(bx, by - WP(14), tl, maxed ? "MASTERED" : va("TO %s", names[A->fams[f].tiers[goal].rarity]));
		UI_TextBox(Rect(bx, by - WP(15), bw, 0), pt, HA_RIGHT, VA_TOP, va("%d%%", (int)(pct * 100 + 0.5f)));
		UI_NineSlice(Rect(bx, by, bw, WP(7)), WP(3.5f), "rr-bg", 1.0f);
		if (pct * grow > 0.005f) {
			qwl_rect_t fill = Rect(bx, by, max(WP(7), bw * pct * grow), WP(7));
			float sh = (float)fmod(curtime * 0.38 + idx * 0.12, 1.6);
			UI_PicTint(Rect(fill.x - WP(6), fill.y - WP(8), fill.w + WP(12), WP(23)), "glow-line", id, 0.6f);
			UI_NineSliceTint(fill, WP(3.5f), "rr-white", id, 1.0f);
			// a sheen sweeping along the fill
			if (sh < 1.0f) {
				UI_ClipBegin(fill);
				UI_Fill(Rect(fill.x - fill.w * 0.35f + sh * fill.w * 1.7f, fill.y, fill.w * 0.25f, fill.h), QWL_RGB(0xffffff, 70));
				UI_ClipEnd();
			}
		}
		UI_TextBox(Rect(bx, by + WP(12), bw, 0), TLabel(WP(7.5f), id), HA_RIGHT, VA_TOP, maxed ? "MAXED" : va("%s TO GO", FmtThousands(next - cur)));
	}

	// tier ladder: rarity names, diamonds lit as reached, thresholds
	{
		float ly = r.y + r.h - WP(52), cw = (r.w - WP(28)) / max(1, n);
		UI_Fill(Rect(r.x + WP(14), ly - WP(8), r.w - WP(28), 1), QWL_RGB(0xffffff, 12));
		for (i = 0; i < n; i++) {
			float cx = r.x + WP(14) + cw * (i + 0.5f);
			int rr = A->fams[f].tiers[i].rarity;
			qbool done = cur >= A->fams[f].tiers[i].threshold, act = !done && i == tier;
			color_t c = done || act ? RarityC(rr, 255) : QWL_RGB(0x4a4f57, 255);
			qwl_text_t nl = TLabel(WP(7.5f), c);
			nl.track = 0.06f;
			UI_TextBox(Rect(cx - cw / 2, ly, cw, 0), nl, HA_CENTER, VA_TOP, names[rr]);
			if (done) UI_PicTint(Rect(cx - WP(9), ly + WP(10), WP(18), WP(18)), "diamond", c, 1.0f);
			else if (act) UI_PicTint(Rect(cx - WP(9), ly + WP(10), WP(18), WP(18)), "diamond-ring", c, 0.6f + 0.4f * (float)sin(curtime * 3.9));
			else UI_PicTint(Rect(cx - WP(7), ly + WP(12), WP(14), WP(14)), "diamond-ring", QWL_RGB(0x2a2e35, 255), 1.0f);
			UI_TextBox(Rect(cx - cw / 2, ly + WP(31), cw, 0), TS(F_BODY, WP(9), 0, done ? c : act ? COL_FG_2 : QWL_RGB(0x4a4f57, 255)), HA_CENTER, VA_TOP, FmtK(A->fams[f].tiers[i].threshold));
		}
	}
	PopAlpha(old);
	(void)gc;
}

static float Draw_MasteryTab(float x0, float y0, float w, const char *who)
{
	static qwl_achs_t snap;   // kept between frames: refreshed only when it changes
	qwl_achs_t *A = &snap;
	float y = y0, cw = (w - WP(14)) / 2, ch = WP(178);
	int g, i, k, earned = 0, total = 0;
	QWL_API_Achievements(who, A);
	if (A->state != QWL_LADDER_READY) {
		qwl_text_t t = TLabel(WP(11), A->state == QWL_LADDER_FAILED ? COL_LOSS : COL_FG_DIM);
		t.track = 0.3f;
		UI_TextAt(x0 + WP(4), y + WP(10), t, A->state == QWL_LADDER_FAILED ? "MASTERY UNAVAILABLE" : "LOADING MASTERY...");
		return y + WP(60);
	}
	for (i = 0; i < A->fam_count; i++) for (k = 0; k < A->fams[i].tier_count; k++) {
		total++;
		earned += A->fams[i].current >= A->fams[i].tiers[k].threshold;
	}
	for (g = 0; g < 2; g++) {
		int n = 0;
		Draw_GroupHead(x0, y, w, g ? "ARSENAL" : "CAREER", COL_ACCENT, g ? NULL : va("%d / %d TIERS", earned, total));
		y += WP(26);
		for (i = 0; i < A->fam_count; i++) {
			qbool weapon = strstr(A->fams[i].id, "-kills") != NULL;
			if (weapon != (g == 1)) continue;
			Draw_MasteryCard(Rect(x0 + (n % 2) * (cw + WP(14)), y + (n / 2) * (ch + WP(14)), cw, ch), A, i, n + g * 4);
			n++;
		}
		y += ((n + 1) / 2) * (ch + WP(14)) + WP(18);
	}
	return y;
}

// ---- ACHIEVEMENTS -----------------------------------------------------------

static void Draw_FeatCard(qwl_rect_t r, const char *id, const char *name, const char *desc, int rarity, qbool earned, int idx)
{
	color_t c = RarityC(rarity, 255);
	float e = TabIn(2 + min(idx, 20), 0.03f, 0.55f), old = PushAlpha(e);
	qwl_rect_t em = Rect(r.x + WP(14), r.y + (r.h - WP(64)) / 2, WP(64), WP(64));
	r = ROffset(r, 0, WP(8) * (1 - e));
	em = ROffset(em, 0, WP(8) * (1 - e));
	UI_NineSlice(r, WP(11), "rr-surface-grad", 1.0f);
	if (earned) {
		UI_PicTint(Rect(r.x - r.w * 0.2f, r.y - r.h, r.w * 0.8f, r.h * 2), "glow-white", c, 0.2f);
		UI_NineSliceTint(r, WP(11), "rim-white", c, 0.5f);
	}
	else UI_NineSlice(r, WP(11), "rim-border", 0.8f);
	UI_PicTint(Rect(r.x + WP(8), r.y - WP(1), r.w * 0.55f, WP(3)), "glow-line", c, earned ? 0.95f : 0.5f);

	UI_NineSlice(em, WP(8), "rr-ink", 1.0f);
	UI_NineSliceTint(em, WP(8), "rim-white", c, earned ? 0.4f : 0.18f);
	if (UI_PicExists(va("ach/%s", id))) {
		UI_Pic(em, va("ach/%s", id), earned ? 1.0f : 0.28f);
	}
	else UI_PicTint(RCentered(em, WP(26), WP(26)), earned ? "icon-check" : "icon-lock", earned ? c : QWL_RGB(rarity_light[bound(0, rarity, 4)], 150), 1.0f);
	{
		float x = em.x + em.w + WP(14), tw = r.x + r.w - x - WP(34);
		qwl_text_t nt = THead(WP(13.5f), earned ? c : QWL_RGB(0xd6dae0, 255));
		UI_TextFit(x, r.y + WP(22), nt, tw, name);
		if (desc && desc[0]) {
			qwl_rect_t clip = Rect(x, r.y + WP(40), tw + WP(24), WP(36));
			UI_ClipBegin(clip);
			UI_Paragraph(x, r.y + WP(44), TBody(WP(11.5f), earned ? COL_FG_2 : COL_FG_DIM), tw + WP(20), WP(16), desc);
			UI_ClipEnd();
		}
	}
	if (earned) {
		float bx = r.x + r.w - WP(22), by = r.y + WP(20);
		UI_Circle(bx, by, WP(9), COL_WIN);
		UI_PicTint(Rect(bx - WP(6), by - WP(6), WP(12), WP(12)), "icon-check", QWL_RGB(0x08130c, 255), 1.0f);
	}
	PopAlpha(old);
}

static float Draw_AchievementsTab(float x0, float y0, float w, const char *who)
{
	static const char *rnames[5] = { "COMMON", "RARE", "EPIC", "LEGENDARY", "MYTHIC" };
	static qwl_achs_t snap;   // kept between frames: refreshed only when it changes
	qwl_achs_t *A = &snap;
	float y = y0, e, old;
	int rr, i, idx = 0;
	QWL_API_Achievements(who, A);
	if (A->state != QWL_LADDER_READY) {
		qwl_text_t t = TLabel(WP(11), A->state == QWL_LADDER_FAILED ? COL_LOSS : COL_FG_DIM);
		t.track = 0.3f;
		UI_TextAt(x0 + WP(4), y + WP(10), t, A->state == QWL_LADDER_FAILED ? "ACHIEVEMENTS UNAVAILABLE" : "LOADING ACHIEVEMENTS...");
		return y + WP(60);
	}

	// summary: how far through the feats, on a lit bar
	{
		qwl_rect_t r = Rect(x0, y, w, WP(118));
		float pct = A->count ? A->earned / (float)A->count : 0, grow = EaseOutQuint(TabIn(1, 0, 1.1f));
		qwl_text_t h = TLabel(WP(14), COL_FG_2), big = TS(F_DISPLAY, WP(22), 0.02f, COL_WHITE), dim = TS(F_DISPLAY, WP(22), 0.02f, COL_FG_DIM);
		qwl_text_t sub = TLabel(WP(8.5f), COL_FG_FAINT), pc = TLabel(WP(9), COL_ACCENT), of = TS(F_BODY, WP(10.5f), 0, COL_FG_FAINT);
		const char *tot = va(" / %d", A->count);
		h.track = 0.3f; sub.track = 0.18f; pc.track = 0.15f;
		e = TabIn(0, 0, 0.6f); old = PushAlpha(e);
		UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
		UI_Pic(Rect(r.x - r.w * 0.15f, r.y - r.h * 1.2f, r.w * 0.6f, r.h * 2.4f), "glow-accent", 0.12f);
		UI_NineSlice(r, WP(12), "rim-accent", 0.3f);
		UI_PicTint(Rect(r.x + WP(8), r.y - WP(1), r.w * 0.6f, WP(3)), "glow-line", COL_ACCENT, 0.9f);
		UI_PicTint(Rect(r.x + WP(14), r.y + WP(16), WP(20), WP(20)), "diamond", COL_ACCENT, 1.0f);
		UI_TextAt(r.x + WP(42), r.y + WP(21), h, "ACHIEVEMENTS");
		UI_TextAt(r.x + r.w - WP(20) - UI_TextWidth(dim, tot), r.y + WP(18), dim, tot);
		UI_TextBox(Rect(r.x, r.y + WP(18), r.w - WP(20) - UI_TextWidth(dim, tot), 0), big, HA_RIGHT, VA_TOP, va("%d", A->earned));
		UI_TextAt(r.x + WP(20), r.y + WP(50), sub, "UNLOCK FEATS OF SKILL ACROSS FIVE RARITIES");
		UI_NineSlice(Rect(r.x + WP(20), r.y + WP(70), r.w - WP(40), WP(7)), WP(3.5f), "rr-bg", 1.0f);
		if (pct > 0) {
			qwl_rect_t f = Rect(r.x + WP(20), r.y + WP(70), max(WP(7), (r.w - WP(40)) * pct * grow), WP(7));
			UI_PicTint(Rect(f.x - WP(6), f.y - WP(8), f.w + WP(12), WP(23)), "glow-line", COL_ACCENT, 0.6f);
			UI_NineSlice(f, WP(3.5f), "rr-accent", 1.0f);
		}
		UI_TextAt(r.x + WP(20), r.y + WP(90), pc, va("%d%% UNLOCKED", (int)(pct * 100 + 0.5f)));
		UI_TextBox(Rect(r.x, r.y + WP(89), r.w - WP(20), 0), of, HA_RIGHT, VA_TOP, va("%d of %d earned", A->earned, A->count));
		PopAlpha(old);
		y += r.h + WP(30);
	}

	// by rarity, three across
	for (rr = 0; rr < 5; rr++) {
		int n = 0, got = 0, k = 0;
		float cw = (w - 2 * WP(12)) / 3, ch = WP(96);
		for (i = 0; i < A->count; i++) if (A->items[i].rarity == rr) { n++; got += A->items[i].earned; }
		if (!n) continue;
		Draw_GroupHead(x0, y, w, rnames[rr], RarityC(rr, 255), va("%d/%d", got, n));
		y += WP(28);
		// earned first, as the web lists them
		for (i = 0; i < A->count; i++) {
			if (A->items[i].rarity != rr || !A->items[i].earned) continue;
			Draw_FeatCard(Rect(x0 + (k % 3) * (cw + WP(12)), y + (k / 3) * (ch + WP(12)), cw, ch), A->items[i].id, A->items[i].name, A->items[i].desc, rr, true, idx++);
			k++;
		}
		for (i = 0; i < A->count; i++) {
			if (A->items[i].rarity != rr || A->items[i].earned) continue;
			Draw_FeatCard(Rect(x0 + (k % 3) * (cw + WP(12)), y + (k / 3) * (ch + WP(12)), cw, ch), A->items[i].id, A->items[i].name, A->items[i].desc, rr, false, idx++);
			k++;
		}
		y += ((k + 2) / 3) * (ch + WP(12)) + WP(22);
	}
	return y;
}

// ---- RELICS -----------------------------------------------------------------

// The relic catalog (frontend tokens/relics.ts): art, name, kind, rarity.
typedef struct { const char *id, *name, *kind, *rarity, *blurb; unsigned light; float aspect; } qwl_relic_def_t;
static const qwl_relic_def_t relic_defs[] = {
	{ "beta-tester", "Beta Tester", "EVENT", "RARE", "Played 10+ games during the QWLeague beta.", 0x60a5fa, 471 / 720.0f },
};

static const qwl_relic_def_t *RelicDef(const char *id)
{
	int i;
	for (i = 0; i < (int)(sizeof(relic_defs) / sizeof(relic_defs[0])); i++) if (!strcmp(relic_defs[i].id, id)) return &relic_defs[i];
	return NULL;
}

// A relic on its plinth: a column of its light, the art floating over a lit
// ring, motes rising.
static void Draw_RelicStand(qwl_rect_t r, const qwl_relic_def_t *d, float e, float scale, int seed)
{
	color_t c = QWL_RGB(d->light, 255);
	float cx = r.x + r.w / 2, base = r.y + r.h, ah = r.h * 0.74f * scale, aw = ah * d->aspect;
	float bob = (float)sin(curtime * 1.3 + seed) * WP(6) * scale;
	int i;
	UI_PicTint(Rect(cx - r.w * 0.42f, r.y + r.h * 0.05f, r.w * 0.84f, r.h * 0.95f), "relic-beam", c, 0.55f * e);
	UI_PicTint(Rect(cx - r.w * 0.6f, r.y - r.h * 0.05f, r.w * 1.2f, r.h * 0.9f), "glow-white", c, 0.18f * e);
	UI_PicTint(Rect(cx - WP(150) * scale, base - WP(44) * scale, WP(300) * scale, WP(88) * scale), "relic-plinth", c, 0.9f * e);
	for (i = 0; i < 9; i++) {
		float u = (float)fmod(curtime * (0.12 + 0.03 * (i % 3)) + Hash01(seed * 31 + i), 1.0);
		float mx = cx + (Hash01(seed * 17 + i * 7) - 0.5f) * WP(220) * scale, my = base - WP(20) - u * r.h * 0.8f;
		UI_Circle(mx, my, WP(1.6f) * scale, QWL_RGB(d->light, (int)(200 * sin(u * M_PI) * e)));
	}
	UI_Pic(Rect(cx - aw / 2, base - WP(36) * scale - ah + bob - WP(24) * (1 - e), aw, ah), va("relics/%s", d->id), e);
}

static float Draw_RelicsTab(float x0, float y0, float w, const char *who, const char *display)
{
	static qwl_relics_t R;
	qwl_rect_t room;
	float e = TabIn(0, 0, 0.7f), old = PushAlpha(e), y;
	int i;
	QWL_API_Relics(who, &R);
	room = Rect(x0, y0, w, R.state == QWL_LADDER_READY && R.count ? WP(990) : WP(420));
	UI_NineSlice(room, WP(14), "rr-panel", 1.0f);
	// the room: a faint grid of columns, dark at the edges
	for (i = 1; i < 12; i++) UI_Fill(Rect(room.x + room.w * i / 12, room.y + WP(2), 1, room.h - WP(4)), QWL_RGB(0xffffff, 5));
	UI_NineSlice(room, WP(14), "rim-border", 0.9f);
	{
		qwl_text_t k = TLabel(WP(9), COL_FG_DIM), t = THead(WP(30), COL_WHITE), p = TS(F_BODY, WP(10.5f), 0, COL_FG_DIM);
		const char *cnt = va("%d relic%s", R.count, R.count == 1 ? "" : "s");
		float pw = UI_TextWidth(p, cnt) + WP(24);
		k.track = 0.45f;
		UI_TextAt(room.x + WP(32), room.y + WP(32), k, "TROPHY ROOM");
		UI_TextAt(room.x + WP(32), room.y + WP(52), t, va("%s'S RELICS", UI_Upper(display)));
		UI_NineSlice(Rect(room.x + room.w - WP(32) - pw, room.y + WP(60), pw, WP(22)), WP(11), "rr-surface-2", 1.0f);
		UI_TextBox(Rect(room.x + room.w - WP(32) - pw, room.y + WP(60), pw, WP(22)), p, HA_CENTER, VA_MIDDLE, cnt);
	}
	y = room.y + WP(110);
	if (R.state != QWL_LADDER_READY) {
		UI_TextBox(Rect(room.x, y + WP(160), room.w, 0), TLabel(WP(11), COL_FG_DIM), HA_CENTER, VA_TOP, R.state == QWL_LADDER_FAILED ? "RELICS UNAVAILABLE" : "LOADING...");
	}
	else if (!R.count) {
		UI_TextBox(Rect(room.x, y + WP(140), room.w, 0), THead(WP(20), COL_FG_2), HA_CENTER, VA_TOP, "AN EMPTY ROOM");
		UI_TextBox(Rect(room.x, y + WP(172), room.w, 0), TBody(WP(12), COL_FG_DIM), HA_CENTER, VA_TOP, "Relics are won: tournaments, season finishes, special awards and events.");
	}
	else {
		// the centre plinth holds the first; the rest stand in the niches below
		const qwl_relic_def_t *d = RelicDef(R.items[0].id);
		float hero_e = TabIn(1, 0, 0.9f);
		if (d) {
			qwl_rect_t stand = Rect(room.x + room.w / 2 - WP(200), y, WP(400), WP(420));
			color_t c = QWL_RGB(d->light, 255);
			qwl_rect_t pl = Rect(room.x + room.w / 2 - WP(144), y + WP(436), WP(288), WP(122));
			qwl_text_t kt = TLabel(WP(8.5f), c), nt = THead(WP(20), COL_WHITE), bt = TBody(WP(11.5f), COL_FG_2), et = TLabel(WP(8), COL_FG_DIM);
			kt.track = 0.3f; et.track = 0.3f;
			Draw_RelicStand(stand, d, hero_e, 1.0f, 3);
			UI_NineSlice(pl, WP(8), "rr-surface", 0.95f);
			UI_NineSliceTint(pl, WP(8), "rim-white", c, 0.25f);
			UI_TextBox(Rect(pl.x, pl.y + WP(18), pl.w, 0), kt, HA_CENTER, VA_TOP, va("%s  -  %s", d->rarity, d->kind));
			UI_TextBox(Rect(pl.x, pl.y + WP(36), pl.w, 0), nt, HA_CENTER, VA_TOP, UI_Upper(d->name));
			UI_TextBox(Rect(pl.x + WP(10), pl.y + WP(66), pl.w - WP(20), 0), bt, HA_CENTER, VA_TOP, R.items[0].context[0] ? R.items[0].context : d->blurb);
			UI_TextBox(Rect(pl.x, pl.y + WP(94), pl.w, 0), et, HA_CENTER, VA_TOP, va("EARNED  %s", FmtDate(R.items[0].earned_at, "%b %Y")));
		}
		y += WP(590);
		// four niches
		for (i = 0; i < 4; i++) {
			float nw = (room.w - WP(64) - 3 * WP(14)) / 4, ne = TabIn(3 + i, 0.07f, 0.6f), o2 = PushAlpha(ne);
			qwl_rect_t n = Rect(room.x + WP(32) + i * (nw + WP(14)), y + WP(10) * (1 - ne), nw, WP(250));
			const qwl_relic_def_t *nd = i + 1 < R.count ? RelicDef(R.items[i + 1].id) : NULL;
			qwl_text_t lt = TLabel(WP(8.5f), COL_FG_DIM);
			lt.track = 0.35f;
			UI_NineSlice(n, WP(10), "rr-surface", 0.7f);
			UI_NineSlice(n, WP(10), "rim-border", 0.7f);
			if (nd) Draw_RelicStand(Rect(n.x, n.y + WP(10), n.w, n.h - WP(56)), nd, ne, 0.5f, 7 + i);
			else {
				// the silhouette of what could stand here
				const qwl_relic_def_t *ghost = &relic_defs[0];
				float gh = WP(130), gw = gh * ghost->aspect;
				UI_PicTint(Rect(n.x + n.w / 2 - gw / 2, n.y + WP(36), gw, gh), va("relics/%s", ghost->id), QWL_RGB(0x000000, 255), 0.55f);
				UI_PicTint(Rect(n.x + n.w / 2 - WP(60), n.y + WP(160), WP(120), WP(30)), "relic-plinth", QWL_RGB(0x3a3d46, 255), 0.6f);
			}
			UI_Fill(Rect(n.x, n.y + n.h - WP(40), n.w, 1), QWL_RGB(0xffffff, 12));
			UI_TextBox(Rect(n.x, n.y + n.h - WP(40), n.w, WP(40)), lt, HA_CENTER, VA_MIDDLE, nd ? UI_Upper(nd->name) : "EMPTY");
			PopAlpha(o2);
		}
	}
	PopAlpha(old);
	return room.y + room.h;
}

// ---------------------------------------------------------------------------
// clips: the card (profile CLIPS tab, the Clips page), the replay hand-off
//
// A clip is a cut of a match demo. Pressing one plays it here, in the engine
// (qwl_clip.c): the demo is fetched, the replay jumps to the cut and watches
// through the POV player's eyes, and the screen comes back at its end.

#define CLIP_HITS 24
static qwl_clip_t clip_hit[CLIP_HITS];      // region slot -> the clip drawn there
static float      clip_hover_k[CLIP_HITS];

// The map's art for a clip; round = every corner rounded (else the top two).
static const char *ClipThumb(const char *map, qbool round)
{
	const char *n = va("%s/%s", round ? "clipround" : "clipthumb", map[0] ? map : "_none");
	return map[0] && UI_PicExists(n) ? n : round ? "clipround/_none" : "clipthumb/_none";
}

static const char *ClipModeLabel(const char *id)
{
	int i;
	for (i = 0; i < QWL_PROFILE_MODES; i++) if (!strcmp(qwl_profile_mode_ids[i], id)) return UI_Upper(qwl_mock_modes[i].label);
	return UI_Upper(id);
}

static float Draw_ClipBadge(float x, float y, const char *str, color_t fg, const char *rim) { return UI_Badge(x, y, WP(18), str, fg, rim); }
static void Draw_PlayDisc(float cx, float cy, float r, float k, qbool busy) { UI_PlayDisc(cx, cy, r, k, busy); }

// "by OWNER · POV PLAYER · 1ON1 · map · date": the names are pressable.
static void Draw_ClipByline(float x, float y, float max_w, const qwl_clip_t *c, int slot, qbool show_owner, float px)
{
	qwl_text_t t = TBody(px, COL_FG_DIM), a = TBody(px, COL_ACCENT);
	float x1 = x + max_w, h = UI_CapHeight(t);
	char tail[96];
	qbool same = !strcasecmp(c->owner, c->perspective);
	UI_ClipBegin(Rect(x, y - WP(6), max_w, h + WP(12)));
	if (show_owner) {
		x += UI_TextAt(x, y, t, "by ");
		a.color = UI_Hover() == HIT_CLIPOWN0 + slot ? COL_ACCENT_HOT : COL_ACCENT;
		UI_Region(HIT_CLIPOWN0 + slot, Rect(x - WP(2), y - WP(5), UI_TextWidth(a, c->owner) + WP(4), h + WP(10)));
		x += UI_TextAt(x, y, a, c->owner);
	}
	if (!show_owner || !same) {
		x += UI_TextAt(x, y, t, show_owner ? "  -  POV " : "POV ");
		a.color = c->perspective_user[0] && UI_Hover() == HIT_CLIPPOV0 + slot ? COL_ACCENT_HOT : COL_ACCENT;
		if (c->perspective_user[0]) UI_Region(HIT_CLIPPOV0 + slot, Rect(x - WP(2), y - WP(5), UI_TextWidth(a, c->perspective) + WP(4), h + WP(10)));
		x += UI_TextAt(x, y, a, c->perspective);
	}
	snprintf(tail, sizeof(tail), "  -  %s  -  %s  -  %s", c->mode[0] ? ClipModeLabel(c->mode) : "?", c->map[0] ? c->map : "?", FmtDate(c->received_at, "%b %d, %Y"));
	UI_TextAt(x, y, t, tail);
	UI_ClipEnd();
	(void)x1;
}

static void Draw_ReactPill(float x, float y, const qwl_clip_t *c)
{
	qwl_text_t t = TS(F_BODY, WP(11), 0, c->reactions ? COL_ACCENT_HOT : COL_FG_DIM);
	const char *n = c->reactions ? va("%d", c->reactions) : "";
	float w = WP(30) + (c->reactions ? UI_TextWidth(t, n) + WP(6) : 0);
	UI_NineSlice(Rect(x, y, w, WP(26)), WP(13), c->reactions ? "rr-accent-dim" : "rr-surface-2", 1.0f);
	UI_NineSlice(Rect(x, y, w, WP(26)), WP(13), c->reactions ? "rim-accent" : "rim-border", c->reactions ? 0.5f : 0.8f);
	UI_PicTint(Rect(x + WP(8), y + WP(5), WP(16), WP(16)), "icon-smile", c->reactions ? COL_ACCENT_HOT : COL_FG_DIM, 1.0f);
	if (c->reactions) UI_TextAt(x + WP(28), y + WP(13) - UI_CapHeight(t) / 2, t, n);
}

// One clip (the web's ProfileClips card): the map art with what and how long,
// the play disc, then its title, who cut it / whose eyes, and reactions.
static void Draw_ClipCard(qwl_rect_t r, const qwl_clip_t *c, int slot, qbool show_owner, float e, float dt)
{
	qbool hot = UI_Hover() == HIT_CLIP0 + slot;
	qwl_clip_play_t ps = QWL_Clip_Status();
	qbool busy = (ps.state == QWL_CLIP_RESOLVING || ps.state == QWL_CLIP_DOWNLOADING) && ps.clip.id == c->id;
	float k, th = r.w * 9 / 16, old = PushAlpha(e);
	qwl_rect_t art;
	if (slot >= CLIP_HITS) { PopAlpha(old); return; }
	clip_hit[slot] = *c;
	k = clip_hover_k[slot] = UI_Ease(clip_hover_k[slot], hot ? 1.0f : 0.0f, dt, 14.0f);
	r = ROffset(r, 0, WP(12) * (1 - e) - WP(3) * k);
	art = Rect(r.x, r.y, r.w, th);

	UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
	UI_Pic(art, ClipThumb(c->map, false), 1.0f);
	UI_NineSlice(r, WP(12), "rim-border", 1.0f - k);
	UI_NineSlice(r, WP(12), "rim-accent", 0.7f * k);
	UI_Region(HIT_CLIP0 + slot, r);

	// what and how long
	{
		float x = art.x + WP(10);
		x += Draw_ClipBadge(x, art.y + WP(10), UI_Upper(c->map[0] ? c->map : "unknown"), COL_FG_2, "rim-dim") + WP(5);
		if (c->mode[0]) Draw_ClipBadge(x, art.y + WP(10), ClipModeLabel(c->mode), COL_ACCENT, "rim-accent");
		{
			const char *d = FmtClock(c->end_s - c->start_s);
			qwl_text_t t = TS(F_BODY, WP(10.5f), 0, COL_FG_2);
			float w = UI_TextWidth(t, d) + WP(12);
			UI_NineSlice(Rect(art.x + art.w - WP(10) - w, art.y + WP(10), w, WP(18)), WP(4), "rr-ink", 0.62f);
			UI_TextBox(Rect(art.x + art.w - WP(10) - w, art.y + WP(10), w, WP(18)), t, HA_CENTER, VA_MIDDLE, d);
		}
	}
	if (c->has_demo) Draw_PlayDisc(art.x + art.w / 2, art.y + th / 2 + WP(4), WP(21), k, busy);
	else UI_TextBox(art, TLabel(WP(9), COL_FG_DIM), HA_CENTER, VA_MIDDLE, "DEMO UNAVAILABLE");
	// views
	{
		const char *v = va("%d", c->views);
		qwl_text_t t = TS(F_BODY, WP(10.5f), 0, COL_FG_2);
		float w = UI_TextWidth(t, v) + WP(30);
		qwl_rect_t b = Rect(art.x + art.w - WP(10) - w, art.y + th - WP(28), w, WP(18));
		UI_NineSlice(b, WP(4), "rr-ink", 0.55f);
		UI_PicTint(Rect(b.x + WP(6), b.y + WP(3), WP(12), WP(12)), "icon-eye", COL_FG_2, 1.0f);
		UI_TextAt(b.x + WP(22), b.y + b.h / 2 - UI_CapHeight(t) / 2, t, v);
	}

	// title, byline, reactions
	{
		float x = r.x + WP(14), y = art.y + th + WP(14), tw = r.w - WP(28);
		UI_TextFit(x, y, THead(WP(14), hot ? COL_WHITE : COL_FG), tw, UI_Upper(c->title));
		Draw_ClipByline(x, y + WP(24), tw, c, slot, show_owner, WP(10.5f));
		Draw_ReactPill(x, r.y + r.h - WP(40), c);
		if (!c->is_public) {
			qwl_text_t pt = TLabel(WP(8), COL_FG_DIM);
			pt.track = 0.2f;
			UI_PicTint(Rect(r.x + r.w - WP(74), r.y + r.h - WP(33), WP(12), WP(12)), "icon-lock", COL_FG_DIM, 1.0f);
			UI_TextAt(r.x + r.w - WP(58), r.y + r.h - WP(27) - UI_CapHeight(pt) / 2 + WP(1), pt, "PRIVATE");
		}
	}
	PopAlpha(old);
}

#define CLIP_CARD_BODY 118   // web px under the art

static float Draw_ClipGrid(float x0, float y0, float w, int cols, const qwl_clips_t *L, int first, int slot0, qbool show_owner, float (*in)(int), float dt)
{
	float gap = WP(14), cw = (w - (cols - 1) * gap) / cols, ch = cw * 9 / 16 + WP(CLIP_CARD_BODY);
	int i, n = 0;
	for (i = first; i < L->count; i++, n++) {
		qwl_rect_t r = Rect(x0 + (n % cols) * (cw + gap), y0 + (n / cols) * (ch + gap), cw, ch);
		if (r.y > CH || r.y + r.h < BAR_H - 40) continue;
		Draw_ClipCard(r, &L->items[i], slot0 + n, show_owner, in(n), dt);
	}
	return y0 + ((n + cols - 1) / cols) * (ch + gap) - (n ? gap : 0);
}

static float ClipTabIn(int i) { return TabIn(1 + min(i, 12), 0.05f, 0.6f); }

static float Draw_ClipsTab(float x0, float y0, float w, const char *who, float dt)
{
	static qwl_clips_t snap;
	qwl_clips_t *L = &snap;
	float y = y0;
	QWL_API_Clips(who, "new", "", L);
	if (L->state != QWL_LADDER_READY && !L->count) {
		qwl_text_t t = TLabel(WP(11), L->state == QWL_LADDER_FAILED ? COL_LOSS : COL_FG_DIM);
		t.track = 0.3f;
		UI_TextAt(x0 + WP(4), y + WP(10), t, L->state == QWL_LADDER_FAILED ? va("CLIPS UNAVAILABLE  -  %s", L->error) : "LOADING CLIPS...");
		y += WP(60);
	}
	else if (!L->count) {
		qwl_rect_t r = Rect(x0, y, w, WP(170));
		float e = TabIn(1, 0, 0.6f), old = PushAlpha(e);
		UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
		UI_PicTint(Rect(r.x + r.w / 2 - WP(16), r.y + WP(34), WP(32), WP(32)), "icon-film", COL_FG_FAINT, 1.0f);
		UI_TextBox(Rect(r.x, r.y + WP(84), r.w, 0), THead(WP(16), COL_FG_2), HA_CENTER, VA_TOP, "NO SAVED CLIPS YET");
		UI_TextBox(Rect(r.x, r.y + WP(112), r.w, 0), TBody(WP(12), COL_FG_DIM), HA_CENTER, VA_TOP, "Clips are cut from match demos on the website: open a match and hit Make a clip.");
		PopAlpha(old);
		y += r.h;
	}
	else y = Draw_ClipGrid(x0, y, w, 3, L, 0, 0, false, ClipTabIn, dt);
	return y;
}

// ---- the Clips page (frontend /clips) ---------------------------------------

static int    clips_sort = 0;           // newest, most watched, most reactions
static int    clips_mode = 0;           // 0 all, else 1 + qwl_profile_mode_ids index
static double clips_t0 = -10;           // the list re-enters from here
static float  clips_scroll = 0, clips_scroll_to = 0, clips_scroll_max = 0;
static float  csort_x = -1, csort_w = 0;
static const char *clips_sort_ids[3] = { "new", "top", "reactions" };
static const char *clips_sort_labels[3] = { "NEWEST", "MOST WATCHED", "MOST REACTIONS" };

static void Clips_Filter(int sort, int mode)
{
	if (sort == clips_sort && mode == clips_mode) return;
	clips_sort = sort;
	clips_mode = mode;
	clips_t0 = curtime;
	clips_scroll = clips_scroll_to = 0;
	S_LocalSound("misc/menu1.wav");
}

static float ClipsIn(int i)
{
	float t = (qwl_page_time.value >= 0 || qwl_autoshot.integer) ? PageClock() : (float)min(curtime - clips_t0, (double)PageClock());
	return EaseOutQuint(Clamp01((t - 0.12f - min(i, 12) * 0.05f) / 0.6f));
}

// The first clip, large: art on the left, what it is on the right.
static void Draw_ClipHero(qwl_rect_t r, const qwl_clip_t *c, float e, float dt)
{
	qbool hot = UI_Hover() == HIT_CLIP0 || UI_Hover() == HIT_CLPLAY;
	qwl_clip_play_t ps = QWL_Clip_Status();
	qbool busy = (ps.state == QWL_CLIP_RESOLVING || ps.state == QWL_CLIP_DOWNLOADING) && ps.clip.id == c->id;
	float k, old = PushAlpha(e), aw;
	qwl_rect_t art;
	clip_hit[0] = *c;
	k = clip_hover_k[0] = UI_Ease(clip_hover_k[0], hot ? 1.0f : 0.0f, dt, 14.0f);
	r = ROffset(r, 0, WP(14) * (1 - e));
	aw = (r.h - WP(28)) * 16 / 9;
	art = Rect(r.x + WP(14), r.y + WP(14), aw, r.h - WP(28));
	UI_NineSlice(r, WP(14), "rr-surface-grad", 1.0f);
	UI_Pic(Rect(r.x + aw * 0.6f, r.y - r.h * 0.6f, r.w - aw * 0.4f, r.h * 2.0f), "glow-accent", 0.16f + 0.12f * k);
	UI_Pic(art, ClipThumb(c->map, true), 1.0f);
	UI_NineSlice(art, WP(10), "rim-strong", 0.8f);
	UI_NineSlice(r, WP(14), "rim-border", 1.0f - k);
	UI_NineSlice(r, WP(14), "rim-accent", 0.7f * k);
	UI_Region(HIT_CLIP0, art);
	if (c->has_demo) Draw_PlayDisc(art.x + art.w / 2, art.y + art.h / 2, WP(34), k, busy);
	{
		float x = art.x + WP(14);
		x += Draw_ClipBadge(x, art.y + WP(14), UI_Upper(c->map[0] ? c->map : "unknown"), COL_FG_2, "rim-dim") + WP(5);
		if (c->mode[0]) Draw_ClipBadge(x, art.y + WP(14), ClipModeLabel(c->mode), COL_ACCENT, "rim-accent");
	}
	{
		float x = art.x + art.w + WP(32), w = r.x + r.w - x - WP(28), y = r.y + WP(40);
		qwl_text_t kk = TLabel(WP(9), COL_ACCENT), t = THead(WP(30), COL_WHITE), lab = TLabel(WP(8), COL_FG_DIM);
		kk.track = 0.45f; lab.track = 0.3f;
		UI_TextAt(x, y, kk, clips_sort == 1 ? "MOST WATCHED" : clips_sort == 2 ? "MOST REACTED" : "LATEST CLIP");
		y += WP(22);
		UI_ClipBegin(Rect(x, y - WP(4), w, WP(84)));
		UI_Paragraph(x, y, t, w, WP(36), UI_Upper(c->title));
		UI_ClipEnd();
		y = r.y + r.h - WP(156);
		Draw_ClipByline(x, y, w, c, 0, true, WP(12));
		y += WP(36);
		{
			struct { const char *v, *l; } f[3];
			char a[16], b[16], d[16];
			int i;
			snprintf(a, sizeof(a), "%s", FmtClock(c->end_s - c->start_s));
			snprintf(b, sizeof(b), "%d", c->views);
			snprintf(d, sizeof(d), "%d", c->reactions);
			f[0].v = a; f[0].l = "LENGTH"; f[1].v = b; f[1].l = "VIEWS"; f[2].v = d; f[2].l = "REACTIONS";
			for (i = 0; i < 3; i++) {
				qwl_text_t v = TS(F_DISPLAY, WP(20), 0.02f, COL_WHITE);
				float fx = x + i * WP(110);
				if (i) UI_Fill(Rect(fx - WP(16), y, 1, WP(36)), QWL_RGB(0xffffff, 20));
				UI_TextAt(fx, y, v, f[i].v);
				UI_TextAt(fx, y + UI_CapHeight(v) + WP(9), lab, f[i].l);
			}
		}
		if (c->has_demo) {
			qwl_rect_t b = Rect(x, r.y + r.h - WP(72), WP(190), WP(42));
			UI_Button(HIT_CLPLAY, b, BTN_PRIMARY, busy ? "LOADING..." : "WATCH REPLAY", 0);
		}
	}
	PopAlpha(old);
}

static void Draw_Clips(float dt)
{
	static qwl_clips_t snap;
	qwl_clips_t *L = &snap;
	float w = WP(PROF_W), x0 = (CW - w) / 2, y0, y, e, old;
	int i;

	clips_scroll_to = bound(0, clips_scroll_to, clips_scroll_max);
	clips_scroll = UI_Ease(clips_scroll, clips_scroll_to, dt, 14.0f);
	y0 = BAR_H + WP(30) - clips_scroll;


	// header
	e = HeaderIn(0, 0, 0.6f); old = PushAlpha(e);
	{
		qwl_text_t k = TLabel(WP(9), COL_ACCENT), t = THead(WP(40), COL_WHITE);
		k.track = 0.45f;
		UI_TextAt(x0, y0 + WP(8), k, "HIGHLIGHTS");
		UI_TextAt(x0, y0 + WP(26) + WP(10) * (1 - e), t, "CLIPS");
		UI_TextAt(x0, y0 + WP(78), TBody(WP(13), COL_FG_DIM), "Moments cut from match demos, replayed right here in the client. Press one to watch it.");
	}
	// sort: a segmented control with a gliding wash
	{
		qwl_text_t st = TLabel(WP(11), COL_FG_DIM);
		float bw[3], total = WP(8), x, tx = 0, tw = 0;
		qwl_rect_t box;
		st.track = 0.15f;
		for (i = 0; i < 3; i++) { bw[i] = UI_TextWidth(st, clips_sort_labels[i]) + WP(28); total += bw[i]; }
		box = Rect(x0 + w - total, y0 + WP(28), total, WP(44));
		UI_NineSlice(box, WP(8), "rr-surface", 0.9f);
		UI_NineSlice(box, WP(8), "rim-strong", 1.0f);
		x = box.x + WP(4);
		for (i = 0; i < 3; i++) { if (i == clips_sort) { tx = x; tw = bw[i]; } x += bw[i]; }
		if (csort_x < 0) { csort_x = tx; csort_w = tw; }
		csort_x = UI_Ease(csort_x, tx, dt, 16.0f);
		csort_w = UI_Ease(csort_w, tw, dt, 16.0f);
		UI_NineSlice(Rect(csort_x, box.y + WP(4), csort_w, box.h - WP(8)), WP(6), "rr-accent-dim", 1.0f);
		x = box.x + WP(4);
		for (i = 0; i < 3; i++) {
			st.color = i == clips_sort ? COL_ACCENT_HOT : UI_Hover() == HIT_CLSORT0 + i ? COL_WHITE : COL_FG_DIM;
			UI_TextBox(Rect(x, box.y, bw[i], box.h), st, HA_CENTER, VA_MIDDLE, clips_sort_labels[i]);
			UI_Region(HIT_CLSORT0 + i, Rect(x, box.y, bw[i], box.h));
			x += bw[i];
		}
	}
	PopAlpha(old);

	// modes: round chips, every mode offered whether or not it has clips
	e = HeaderIn(1, 0.06f, 0.6f); old = PushAlpha(e);
	{
		qwl_text_t ct = TLabel(WP(9.5f), COL_FG_DIM);
		float x = x0, cy = y0 + WP(120);
		ct.track = 0.15f;
		for (i = 0; i <= QWL_PROFILE_MODES; i++) {
			const char *lab = i ? UI_Upper(qwl_mock_modes[i - 1].label) : "ALL MODES";
			float bw = UI_TextWidth(ct, lab) + WP(26);
			qbool sel = i == clips_mode, hot = UI_Hover() == HIT_CLMODE0 + i;
			qwl_rect_t b = Rect(x, cy, bw, WP(32));
			ct.color = sel ? COL_ACCENT_HOT : hot ? COL_WHITE : COL_FG_DIM;
			UI_NineSlice(b, WP(16), sel ? "rr-accent-dim" : "rr-surface", sel ? 1.0f : 0.7f);
			UI_NineSlice(b, WP(16), sel ? "rim-accent" : hot ? "rim-dim" : "rim-strong", sel ? 0.9f : 1.0f);
			UI_TextBox(b, ct, HA_CENTER, VA_MIDDLE, lab);
			UI_Region(HIT_CLMODE0 + i, b);
			x += bw + WP(8);
		}
	}
	PopAlpha(old);

	y = y0 + WP(176);
	QWL_API_Clips(NULL, clips_sort_ids[clips_sort], clips_mode ? qwl_profile_mode_ids[clips_mode - 1] : "", L);
	if (!L->count) {
		// nothing yet: three empty frames and how a clip gets made
		qwl_text_t t = THead(WP(24), COL_FG);
		e = ClipsIn(0); old = PushAlpha(e);
		if (L->state == QWL_LADDER_LOADING || L->state == QWL_LADDER_EMPTY) {
			qwl_text_t lt = TLabel(WP(11), COL_FG_DIM);
			lt.track = 0.3f;
			UI_TextBox(Rect(x0, y + WP(60), w, 0), lt, HA_CENTER, VA_TOP, "LOADING CLIPS...");
		}
		else {
			for (i = 0; i < 3; i++) {
				float fw = i == 1 ? WP(128) : WP(96), fh = i == 1 ? WP(72) : WP(56);
				qwl_rect_t f = Rect(x0 + w / 2 + (i - 1) * WP(124) - fw / 2, y + WP(40) + (WP(72) - fh), fw, fh);
				float o2 = PushAlpha(i == 1 ? 1.0f : 0.6f);
				UI_NineSlice(f, WP(8), "rr-surface", 1.0f);
				UI_NineSlice(f, WP(8), "rim-strong", 1.0f);
				UI_PicTint(RCentered(f, WP(18), WP(18)), "icon-play", COL_FG_FAINT, 1.0f);
				PopAlpha(o2);
			}
			UI_TextBox(Rect(x0, y + WP(150), w, 0), t, HA_CENTER, VA_TOP,
			           L->state == QWL_LADDER_FAILED ? "CLIPS UNAVAILABLE" : clips_mode ? va("NO %s CLIPS YET", UI_Upper(qwl_mock_modes[clips_mode - 1].label)) : "NO CLIPS YET");
			UI_TextBox(Rect(x0, y + WP(186), w, 0), TBody(WP(12.5f), COL_FG_DIM), HA_CENTER, VA_TOP,
			           L->state == QWL_LADDER_FAILED ? L->error : "Clips are cut from match demos. Open any finished match on the website and hit Make a clip.");
			if (L->state != QWL_LADDER_FAILED) UI_Button(HIT_CLFIND, Rect(x0 + w / 2 - WP(110), y + WP(226), WP(220), WP(42)), BTN_PRIMARY, "FIND A MATCH TO CLIP", 0);
		}
		PopAlpha(old);
		y += WP(300);
	}
	else {
		Draw_ClipHero(Rect(x0, y, w, WP(330)), &L->items[0], ClipsIn(0), dt);
		y += WP(330) + WP(34);
		if (L->count > 1) {
			e = ClipsIn(1); old = PushAlpha(e);
			Draw_GroupHead(x0, y, w, "MORE CLIPS", COL_ACCENT, va("%d", L->total - 1));
			PopAlpha(old);
			y = Draw_ClipGrid(x0, y + WP(30), w, 4, L, 1, 1, true, ClipsIn, dt);
		}
	}
	clips_scroll_max = max(0.0f, y + clips_scroll + WP(40) - (CH - 37));
	if (clips_scroll_max > 0) UI_Pic(Rect(0, CH - 37 - 48, CW, 48), "shade-bottom", 0.85f);
}

// ---- the hand-off: fetching the demo, or why it can't play ------------------

static void Draw_ClipModal(void)
{
	qwl_clip_play_t ps = QWL_Clip_Status();
	static float k = 0;
	qwl_rect_t card, art;
	float a;
	qbool failed = ps.state == QWL_CLIP_FAILED;
	qbool show = ps.state == QWL_CLIP_RESOLVING || ps.state == QWL_CLIP_DOWNLOADING || (ps.state == QWL_CLIP_STARTING) || failed;
	k = UI_Ease(k, show ? 1.0f : 0.0f, 0.016f, 12.0f);
	if (k < 0.01f) return;
	a = PushAlpha(k);
	UI_Fill(Rect(0, 0, CW, CH), RGBA_TO_COLOR(4, 4, 6, 200));
	UI_Region(HIT_MODAL, Rect(0, 0, CW, CH));
	card = RCentered(Rect(0, 0, CW, CH), WP(520), WP(470));
	card = ROffset(card, 0, WP(16) * (1 - k));
	art = Rect(card.x, card.y, card.w, card.w * 9 / 16);
	UI_Pic(Rect(card.x - card.w * 0.3f, card.y - card.h * 0.4f, card.w * 1.6f, card.h * 1.2f), "glow-accent", 0.25f);
	UI_NineSlice(card, WP(14), "rr-surface-grad", 1.0f);
	UI_Pic(art, ClipThumb(ps.clip.map, false), 1.0f);
	UI_NineSlice(card, WP(14), failed ? "rim-loss-soft" : "rim-accent", 0.6f);
	{
		float x = card.x + WP(24), y = art.y + art.h + WP(22), bw = card.w - WP(48);
		qwl_text_t kk = TLabel(WP(9), failed ? COL_LOSS : COL_ACCENT), t = THead(WP(18), COL_WHITE);
		const char *what = failed ? "COULDN'T PLAY THIS CLIP"
		                 : ps.state == QWL_CLIP_RESOLVING ? "FINDING THE DEMO"
		                 : ps.state == QWL_CLIP_DOWNLOADING ? va(ps.assets ? "FETCHING GAME ASSETS  %d%%" : "DOWNLOADING DEMO  %d%%", (int)(ps.progress * 100))
		                 : "STARTING REPLAY";
		kk.track = 0.35f;
		UI_TextAt(x, y, kk, what);
		UI_TextFit(x, y + WP(20), t, bw, UI_Upper(ps.clip.title));
		if (failed) {
			UI_ClipBegin(Rect(x, y + WP(48), bw, WP(40)));
			UI_Paragraph(x, y + WP(52), TBody(WP(12), COL_FG_2), bw, WP(17), ps.error);
			UI_ClipEnd();
		}
		else {
			qwl_rect_t bar = Rect(x, y + WP(56), bw, WP(6));
			UI_NineSlice(bar, WP(3), "rr-bg", 1.0f);
			if (ps.state == QWL_CLIP_DOWNLOADING && ps.progress > 0) {
				UI_NineSlice(Rect(bar.x, bar.y, max(WP(6), bar.w * ps.progress), bar.h), WP(3), "rr-accent", 1.0f);
			}
			else {
				// not measurable yet: a light travelling the track
				float u = (float)fmod(curtime * 0.8, 1.0);
				UI_ClipBegin(bar);
				UI_NineSlice(Rect(bar.x - bar.w * 0.3f + u * bar.w * 1.3f, bar.y, bar.w * 0.3f, bar.h), WP(3), "rr-accent", 1.0f);
				UI_ClipEnd();
			}
			UI_TextAt(x, y + WP(76), TBody(WP(11), COL_FG_DIM),
			          va("POV %s  -  %s  -  %s", ps.clip.perspective, ps.clip.map, FmtClock(ps.clip.end_s - ps.clip.start_s)));
		}
		UI_Button(HIT_CLIPCANCEL, Rect(card.x + card.w - WP(24) - WP(120), card.y + card.h - WP(58), WP(120), WP(38)), BTN_MUTED, failed ? "CLOSE" : "CANCEL", 0);
	}
	PopAlpha(a);
}

// The replay's controls are the screen itself now (Draw_Replay); kept for the
// engine's hook (cl_screen.c), which only calls it with the screen down.
void Menu_QWLeague_DrawOverlay(void)
{
}

// ---------------------------------------------------------------------------
// drawing — MATCH REPORT (frontend /matchreport/<id>)
//
// A banner over the map with the series score between the two sides (their
// portraits, points moved, the winner marked), a strip of series figures and
// the player of the match, then every map: its card (art, score, MVP, watch
// the demo here) and its full scoreboard, leaders starred.

#define MR_NAMES 64
static int        mr_id = 0;
static qwl_tab_t  mr_return = TAB_PROFILE;
static float      mr_scroll = 0, mr_scroll_to = 0, mr_scroll_max = 0;
static char       mr_names[MR_NAMES][40];     // pressable names -> who
static qwl_clip_t mr_watch[QWL_MR_MAPS];      // a map's demo, as a clip
static char       mr_hub[QWL_MR_MAPS][200];

static const unsigned team_glow[3] = { 0x8a8f9a, 0xe0342a, 0x4b5cff };   // light per team (1 red, 2 blue)
static const unsigned team_chip[3] = { 0x45454f, 0x600000, 0x363692 };   // the scoreboard's swatches

static void MatchReport_Open(int id)
{
	if (id <= 0) return;
	mr_id = id;
	mr_scroll = mr_scroll_to = 0;
	if (tab != TAB_MATCH) mr_return = tab;
	if (tab == TAB_MATCH) { page_prev = TAB_MATCH; page_t0 = curtime; }
	else Page_Go(TAB_MATCH);
	S_LocalSound("misc/menu1.wav");
}

static void MatchReport_Back(void)
{
	Page_Go(mr_return == TAB_MATCH ? TAB_PROFILE : mr_return);
	S_LocalSound("misc/menu1.wav");
}

static float MrIn(int i, float step, float dur)
{
	return EaseOutQuint(Clamp01((PageClock() - i * step) / dur));
}

static int mr_name_n;   // reset each frame: the same name gets the same slot
static int mr_row_n;    // scoreboard rows, numbered across every table

static int MrName(const char *who)
{
	int n = mr_name_n;
	mr_name_n = (mr_name_n + 1) % MR_NAMES;
	strlcpy(mr_names[n], who, sizeof(mr_names[0]));
	return n;
}

// A name that opens its player's profile (when it belongs to an account).
static float Draw_MrName(float x, float y, qwl_text_t t, const char *label, const char *username, float max_w, qbool center)
{
	float w = min(UI_TextWidth(t, label), max_w);
	if (center) x -= w / 2;
	if (username && username[0]) {
		int slot = MrName(username);
		qbool hot = UI_Hover() == HIT_MRNAME0 + slot;
		if (hot) t.color = COL_ACCENT_HOT;
		UI_Region(HIT_MRNAME0 + slot, Rect(x - 4, y - 4, w + 8, UI_CapHeight(t) + 8));
		if (hot) UI_Fill(Rect(x, y + UI_CapHeight(t) + 3, w, 1), COL_ACCENT_HOT);
	}
	UI_TextFit(x, y, t, max_w, label);
	return w;
}

static void Draw_DeltaPill(float cx, float y, int d, float px) { UI_DeltaPill(cx, y, d, px); }

static qbool MrIsMe(const qwl_mr_player_t *p)
{
	qwl_me_t me = QWL_API_Me();
	return p->username[0] && !strcasecmp(p->username, me.username);
}

static const char *MrTeamLabel(const qwl_matchrep_t *M, int t)
{
	static char buf[2][24];
	char *o = buf[t == 2];
	if (M->team_name[t - 1][0]) strlcpy(o, UI_Upper(M->team_name[t - 1]), sizeof(buf[0]));
	else snprintf(o, sizeof(buf[0]), "TEAM %d", t);
	return o;
}

// One side's lineup, Overwatch's end-of-match way: the players as tall cards
// (cover, frame, portrait, name) in a row facing the middle, their team's
// name and light over them, each card's points moved under it; the winners'
// cards edged in gold, the losers' a little dimmed. It slides in from its edge.
static void Draw_MrLineup(qwl_rect_t r, const qwl_matchrep_t *M, int team, int dir, float e)
{
	const qwl_mr_player_t *pl[QWL_MR_PLAYERS];
	int n = 0, i;
	qbool won = M->winner_team == team;
	color_t light = QWL_RGB(team_glow[team], 255);
	float cw, ch, gap, total, x, cy, slide = WP(70) * (1 - e) * dir;
	for (i = 0; i < M->player_count; i++) if (M->players[i].team == team) pl[n++] = &M->players[i];
	if (!n) return;
	cw = n == 1 ? WP(206) : n == 2 ? WP(164) : WP(118);
	ch = cw * 415.0f / 310.0f;
	gap = n > 2 ? WP(10) : WP(18);
	total = n * cw + (n - 1) * gap;
	x = r.x + r.w / 2 - total / 2 + slide;
	// the block (team name, cards, points) centred on the hero's middle
	cy = r.y + (r.h - ((M->team_mode ? WP(38) : 0) + ch + WP(12) + WP(20))) / 2 + (M->team_mode ? WP(38) : 0);
	{
		// the team's name (a duel: nothing, the card says it) and WINNER
		qwl_text_t tl = THead(WP(20), light);
		float o = PushAlpha(e);
		tl.track = 0.3f;
		if (M->team_mode) UI_TextBox(Rect(r.x + slide, cy - WP(38), r.w, 0), tl, HA_CENTER, VA_TOP, MrTeamLabel(M, team));
		if (won) {
			float bw = UI_TextWidth(TLabel(WP(9), 0), "WINNER") + WP(20) * 0.8f;
			UI_Badge(r.x + r.w / 2 - bw / 2 + slide, cy - (M->team_mode ? WP(66) : WP(34)), WP(20), "WINNER", COL_WIN, "rim-win-soft");
		}
		PopAlpha(o);
	}
	for (i = 0; i < n; i++) {
		const qwl_mr_player_t *p = pl[i];
		float ce = EaseOutQuint(Clamp01((MrIn(1, 0, 1.0f) - 0.08f * i) / 0.92f)), o = PushAlpha(ce);
		qwl_rect_t card = Rect(x + i * (cw + gap), cy + WP(16) * (1 - ce), cw, ch);
		qwl_card_t c = { p->username[0] ? p->username : p->name, p->avatar, p->cover, p->frame, false };
		if (p->username[0]) Seed_Player(p->username, p->avatar, p->cover, p->frame);
		UI_PicTint(RInset(card, -cw * 0.25f), "glow-white", light, won ? 0.22f : 0.10f);
		UI_ProfileCard(card, &c);
		if (won) UI_NineSliceTint(card, WP(12), "rim-white", COL_GOLD, 0.65f);
		else UI_NineSliceTint(card, WP(12), "rr-white", RGBA_TO_COLOR(0, 0, 0, 255), 0.28f);
		UI_Fill(Rect(card.x + WP(14), card.y + card.h - WP(3), card.w - WP(28), WP(3)), light);   // the team's colour along its foot
		if (MrIsMe(p)) {
			float bw = UI_TextWidth(TLabel(WP(8), 0), "YOU") + WP(18) * 0.8f;
			UI_Badge(card.x + card.w / 2 - bw / 2, card.y - WP(10), WP(18), "YOU", COL_ACCENT_HOT, "rim-accent");
		}
		if (p->elo_before && p->elo_after) Draw_DeltaPill(card.x + card.w / 2, card.y + card.h + WP(12), p->elo_after - p->elo_before, WP(12));
		if (p->username[0]) {
			int slot = MrName(p->username);
			if (UI_Hover() == HIT_MRNAME0 + slot) UI_NineSlice(card, WP(12), "rim-accent", 0.9f);
			UI_Region(HIT_MRNAME0 + slot, card);
		}
		PopAlpha(o);
	}
}

// The versus screen: the key art full bleed, each half washed in its team's
// colour, a blade of light between them; the two lineups facing off; the
// verdict and the score stamped in the middle.
static void Draw_MrHero(qwl_rect_t r, const qwl_matchrep_t *M)
{
	int my_team = 0, i;
	float e = MrIn(0, 0, 0.8f), old = PushAlpha(e), cx = r.x + r.w / 2, top = r.y - WP(20), h = r.h + WP(20);
	float px = (qwl_ui.mx >= 0 ? qwl_ui.mx / CW - 0.5f : 0) * -WP(22);
	for (i = 0; i < M->player_count; i++) if (MrIsMe(&M->players[i])) my_team = M->players[i].team;

	// the ground: art pushed in as it arrives, drifting against the pointer
	{
		// abstract layers (the clan hero's), the left half's in team one's light,
		// the right half's in team two's; drawn larger than the band and clipped
		// to it, pushed in as it arrives, drifting against the pointer
		float push = 1 + 0.06f * (1 - e);
		qwl_rect_t band = Rect(-qwl_ui.ox, top, CW, h), lay = Rect(-qwl_ui.ox - CW * 0.08f * push + px, top - h * 0.12f * push, CW * (1 + 0.16f * push), h * (1 + 0.24f * push));
		UI_Fill(band, RGBA_TO_COLOR(9, 9, 12, 255));
		UI_ClipBegin(Rect(-qwl_ui.ox, top, CW / 2, h));
		UI_PicTint(lay, "hero-glow", QWL_RGB(team_glow[1], 255), 0.55f);
		UI_PicTint(lay, "hero-shards", QWL_RGB(team_glow[1], 255), 0.45f);
		UI_PicTint(ROffset(lay, WP(20) * (float)sin(curtime * 0.21), 0), "hero-streaks", QWL_RGB(team_glow[1], 255), 0.55f);
		UI_ClipEnd();
		UI_ClipBegin(Rect(-qwl_ui.ox + CW / 2, top, CW / 2, h));
		UI_PicTint(lay, "hero-glow", QWL_RGB(team_glow[2], 255), 0.55f);
		UI_PicTint(lay, "hero-shards", QWL_RGB(team_glow[2], 255), 0.45f);
		UI_PicTint(ROffset(lay, -WP(20) * (float)sin(curtime * 0.21), 0), "hero-streaks", QWL_RGB(team_glow[2], 255), 0.55f);
		UI_ClipEnd();
		UI_ClipBegin(band);
		UI_PicTint(lay, "hero-grid", COL_WHITE, 0.08f);
		UI_ClipEnd();
		UI_Fill(Rect(-qwl_ui.ox, top, CW, 1), QWL_RGB(0xffffff, 14));
		// each half in its team's colour, the middle darker for the score
		UI_PicTint(Rect(-qwl_ui.ox - CW * 0.25f, top - h * 0.3f, CW * 0.75f, h * 1.6f), "glow-white", QWL_RGB(team_glow[1], 255), M->winner_team == 1 ? 0.42f : 0.26f);
		UI_PicTint(Rect(CW * 0.5f - qwl_ui.ox, top - h * 0.3f, CW * 0.75f, h * 1.6f), "glow-white", QWL_RGB(team_glow[2], 255), M->winner_team == 2 ? 0.42f : 0.26f);
		UI_PicTint(Rect(cx - WP(330), top, WP(660), h), "glow-white", RGBA_TO_COLOR(0, 0, 0, 255), 0.8f);
		// the blade between them, a light travelling down it
		UI_PicTint(Rect(cx - h * 0.26f, top, h * 0.52f, h), "mr-seam", COL_WHITE, 0.55f);
		{
			float u = (float)fmod(curtime / 3.2, 1.0);
			UI_Circle(cx + h * 0.115f - h * 0.23f * u, top + h * u, WP(3), RGBA_TO_COLOR(255, 255, 255, (int)(220 * sin(u * M_PI))));
		}
		// the foot melts into the page
		UI_PicTint(Rect(-qwl_ui.ox, top + h - WP(120), CW, WP(120)), "ramp", RGBA_TO_COLOR(8, 8, 10, 255), 1.0f);
	}

	// the lineups, each from its own edge
	Draw_MrLineup(Rect(r.x, r.y, r.w / 2 - WP(170), r.h), M, 1, -1, MrIn(1, 0, 0.9f));
	Draw_MrLineup(Rect(cx + WP(170), r.y, r.w / 2 - WP(170), r.h), M, 2, 1, MrIn(1, 0, 0.9f));

	// the middle: verdict, badges, the score in the two colours
	{
		qwl_text_t vt = THead(WP(30), COL_WHITE), sub = TLabel(WP(9), COL_FG_DIM);
		float block = WP(54) + WP(42) + UI_CapHeight(TS(F_DISPLAY, WP(112), 0, 0)) + WP(26) + UI_CapHeight(sub);
		float y = r.y + (r.h - block) / 2, stamp = EaseOutQuint(Clamp01((MrIn(2, 0, 1.0f)) / 1.0f));
		vt.track = 0.5f;
		sub.track = 0.3f;
		if (my_team) {
			qbool won = M->winner_team == my_team;
			color_t vc = won ? COL_WIN : M->winner_team ? COL_LOSS : COL_FG_2;
			float o = PushAlpha(stamp);
			vt.color = vc;
			UI_PicTint(Rect(cx - WP(220), y - WP(40), WP(440), WP(110)), "glow-white", vc, 0.22f + 0.3f * (1 - stamp));
			UI_TextBox(Rect(cx - WP(200), y - WP(12) * (1 - stamp), WP(400), 0), vt, HA_CENTER, VA_TOP, won ? "VICTORY" : M->winner_team ? "DEFEAT" : "DRAW");
			PopAlpha(o);
		}
		else UI_TextBox(Rect(cx - WP(200), y, WP(400), 0), TLabel(WP(10), COL_FG_2), HA_CENTER, VA_TOP, "FINAL");
		y += WP(54);
		{
			const char *b[3];
			int nb = 0;
			float tw = 0, x;
			qwl_text_t bt = TLabel(WP(9), 0);
			b[nb++] = UI_Upper(M->mode);
			if (M->bestof > 1) b[nb++] = va("BEST OF %d", M->bestof);
			if (M->test_match) b[nb++] = "TEST MATCH";
			else if (M->forfeit) b[nb++] = "FORFEIT";
			bt.track = 0.2f;
			for (i = 0; i < nb; i++) tw += UI_TextWidth(bt, b[i]) + WP(20) * 0.8f + (i ? WP(6) : 0);
			x = cx - tw / 2;
			for (i = 0; i < nb; i++) x += UI_Badge(x, y, WP(20), b[i], i == 1 ? COL_ACCENT : COL_FG_2, i == 1 ? "rim-accent" : "rim-dim") + WP(6);
			y += WP(42);
		}
		{
			qwl_text_t st = TS(F_DISPLAY, WP(112), 0.0f, COL_WHITE);
			char a[12], bb[12];
			float cap = UI_CapHeight(st), gapc = WP(30), se = MrIn(3, 0, 0.7f), o = PushAlpha(se);
			snprintf(a, sizeof(a), "%d", M->score[0]);
			snprintf(bb, sizeof(bb), "%d", M->score[1]);
			// each figure in its team's light; the loser's dimmer
			st.color = M->winner_team == 2 ? QWL_RGB(0xa04040, 255) : QWL_RGB(0xff6a5c, 255);
			UI_PicTint(Rect(cx - gapc - UI_TextWidth(st, a) - WP(40), y - WP(30), UI_TextWidth(st, a) + WP(80), cap + WP(60)), "glow-white", QWL_RGB(team_glow[1], 255), 0.25f);
			UI_TextAt(cx - gapc - UI_TextWidth(st, a), y, st, a);
			st.color = M->winner_team == 1 ? QWL_RGB(0x4a56a0, 255) : QWL_RGB(0x7d8cff, 255);
			UI_PicTint(Rect(cx + gapc - WP(40), y - WP(30), UI_TextWidth(st, bb) + WP(80), cap + WP(60)), "glow-white", QWL_RGB(team_glow[2], 255), 0.25f);
			UI_TextAt(cx + gapc, y, st, bb);
			UI_PicTint(Rect(cx - WP(9), y + cap * 0.30f - WP(9), WP(18), WP(18)), "diamond", COL_WHITE, 1.0f);
			UI_PicTint(Rect(cx - WP(9), y + cap * 0.70f - WP(9), WP(18), WP(18)), "diamond", COL_WHITE, 1.0f);
			PopAlpha(o);
			y += cap + WP(26);
		}
		{
			int tot = 0;
			for (i = 0; i < M->map_count; i++) tot += M->maps[i].duration;
			UI_TextBox(Rect(cx - WP(200), y, WP(400), 0), sub, HA_CENTER, VA_TOP, va("%d %s  -  %s PLAYED", M->map_count, M->map_count == 1 ? "MAP" : "MAPS", FmtClock(tot)));
		}
	}
	PopAlpha(old);
}

// Series figures, and the player of the match on a gold card.
static float Draw_MrStrip(float x0, float y, float w, const qwl_matchrep_t *M)
{
	qwl_rect_t r = Rect(x0, y, w, WP(104));
	float e = MrIn(2, 0.0f, 0.7f), old = PushAlpha(e), x = r.x + WP(28);
	int i, frags = 0, dur = 0;
	struct { const char *l; char v[16]; } f[4];
	for (i = 0; i < M->map_count; i++) { frags += M->maps[i].t1 + M->maps[i].t2; dur += M->maps[i].duration; }
	f[0].l = "SERIES"; snprintf(f[0].v, 16, M->bestof > 1 ? "BO%d" : "SINGLE", M->bestof);
	f[1].l = "TOTAL FRAGS"; snprintf(f[1].v, 16, "%d", frags);
	f[2].l = "MAPS"; snprintf(f[2].v, 16, "%d", M->map_count);
	f[3].l = "PLAYED"; snprintf(f[3].v, 16, "%s", FmtClock(dur));
	r = ROffset(r, 0, WP(12) * (1 - e));
	UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
	UI_NineSlice(r, WP(12), "rim-border", 0.8f);
	for (i = 0; i < 4; i++) {
		qwl_text_t l = TLabel(WP(8.5f), COL_FG_DIM), v = THead(WP(30), COL_WHITE);
		l.track = 0.35f;
		if (i) { UI_Fill(Rect(x - WP(24), r.y + WP(28), 1, WP(48)), QWL_RGB(0xffffff, 18)); }
		UI_TextAt(x, r.y + WP(28), l, f[i].l);
		UI_TextAt(x, r.y + WP(48), v, f[i].v);
		x += max(WP(90), UI_TextWidth(v, f[i].v)) + WP(48);
	}
	PopAlpha(old);
	return r.y + r.h;
}


// The player of the match (the web's AwardPanel): their profile card, the
// award as a gold headline over their name, their rating and its tier, and the
// case for them in eight figures — the ones they led the lobby in, in gold.
// The runners-up stand beside it (AwardMentions).
static float Draw_MrAward(float x0, float y, float w, const qwl_matchrep_t *M)
{
	const float mw = M->potm_count > 1 ? WP(288) : 0, gap = mw ? WP(14) : 0;
	qwl_rect_t r = Rect(x0, y, w - mw - gap, WP(296)), card;
	float e = MrIn(3, 0, 0.7f), old = PushAlpha(e), x, rx;
	color_t gold = COL_GOLD;
	int i;
	struct { const char *l; char v[16]; int lead; } f[8];
	const char *who = M->potm[0].username[0] ? M->potm[0].username : M->potm[0].name;
	r = ROffset(r, 0, WP(12) * (1 - e));

	// the plate: warm dark, a gold edge, MVP written large and faint
	UI_NineSlice(r, WP(14), "rr-surface-grad", 1.0f);
	UI_ClipBegin(RInset(r, 1));
	UI_PicTint(Rect(r.x - r.w * 0.15f, r.y - r.h * 0.9f, r.w * 0.7f, r.h * 2.6f), "glow-white", gold, 0.10f);
	UI_PicTint(Rect(r.x + r.w * 0.5f, r.y + r.h * 0.2f, r.w * 0.7f, r.h * 1.4f), "glow-white", gold, 0.07f);
	UI_TextBox(Rect(r.x, r.y + r.h - WP(118), r.w - WP(6), 0), THead(WP(150), RGBA_TO_COLOR(0xf2, 0xc1, 0x4e, 16)), HA_RIGHT, VA_TOP, "MVP");
	UI_ClipEnd();
	UI_NineSliceTint(r, WP(14), "rim-white", gold, 0.55f);

	// their card
	card = Rect(r.x + WP(32), r.y + (r.h - WP(214)) / 2, WP(160), WP(214));
	{
		qwl_card_t c = { who, M->potm[0].avatar, M->potm[0].cover, M->potm[0].frame, false };
		UI_ProfileCard(card, &c);
		if (M->potm[0].username[0]) {
			int slot = MrName(M->potm[0].username);
			if (UI_Hover() == HIT_MRNAME0 + slot) UI_NineSlice(card, WP(12), "rim-accent", 0.9f);
			UI_Region(HIT_MRNAME0 + slot, card);
		}
	}
	x = card.x + card.w + WP(28);
	rx = r.x + r.w - WP(32);

	// the award, the name; the rating on the right
	{
		qwl_text_t h = THead(WP(14), gold), n = THead(WP(54), COL_WHITE);
		float hw;
		h.track = 0.42f;
		hw = UI_TextAt(x, r.y + WP(30), h, "PLAYER OF THE MATCH");
		UI_Ring(x + hw + WP(14), r.y + WP(30) + UI_CapHeight(h) / 2, WP(6.5f), 1, COL_FG_FAINT);
		UI_TextBox(Rect(x + hw + WP(8), r.y + WP(30) + UI_CapHeight(h) / 2 - WP(6), WP(12), WP(12)), TS(F_DISPLAY, WP(8), 0, COL_FG_FAINT), HA_CENTER, VA_MIDDLE, "i");
		Draw_MrName(x, r.y + WP(66), n, UI_Upper(who), M->potm[0].username, rx - x - WP(150), false);
	}
	if (M->potm[0].rating >= 0) {
		color_t qc = UI_QwlrColor(M->potm[0].rating);
		qwl_text_t k = TLabel(WP(7), COL_FG_FAINT), v = TS(F_DISPLAY, WP(38), 0.02f, qc), t = TLabel(WP(8.5f), qc);
		k.track = 0.25f; t.track = 0.22f;
		UI_TextBox(Rect(x, r.y + WP(46), rx - x, 0), k, HA_RIGHT, VA_TOP, "QWL RATING");
		UI_TextBox(Rect(x, r.y + WP(62), rx - x, 0), v, HA_RIGHT, VA_TOP, va("%.2f", M->potm[0].rating));
		UI_TextBox(Rect(x, r.y + WP(62) + UI_CapHeight(v) + WP(9), rx - x, 0), t, HA_RIGHT, VA_TOP, UI_QwlrTier(M->potm[0].rating));
	}

	// the case for them: two rows of four
	f[0].l = "FRAGS";        snprintf(f[0].v, 16, "%d", M->potm[0].frags); f[0].lead = M->potm[0].leads & QWL_LEAD_FRAGS;
	f[1].l = "DEATHS";       snprintf(f[1].v, 16, "%d", M->potm[0].deaths); f[1].lead = 0;
	f[2].l = "K/D";          snprintf(f[2].v, 16, "%.2f", M->potm[0].deaths ? M->potm[0].frags / (float)M->potm[0].deaths : (float)M->potm[0].frags); f[2].lead = M->potm[0].leads & QWL_LEAD_KD;
	f[3].l = "EFFICIENCY";   snprintf(f[3].v, 16, "%d%%", (int)(M->potm[0].eff * 100 + 0.5f)); f[3].lead = M->potm[0].leads & QWL_LEAD_EFF;
	f[4].l = "DAMAGE";       snprintf(f[4].v, 16, "%s", M->potm[0].damage >= 1000 ? va("%.1fk", M->potm[0].damage / 1000.0f) : va("%d", M->potm[0].damage)); f[4].lead = M->potm[0].leads & QWL_LEAD_DMG;
	f[5].l = "LG ACCURACY";  snprintf(f[5].v, 16, "%d%%", (int)(max(0, M->potm[0].lg) * 100 + 0.5f)); f[5].lead = M->potm[0].leads & QWL_LEAD_LG;
	f[6].l = "ROCKET KILLS"; snprintf(f[6].v, 16, "%d", M->potm[0].rl_kills); f[6].lead = M->potm[0].leads & QWL_LEAD_RL;
	f[7].l = "RED ARMORS";   snprintf(f[7].v, 16, "%d", M->potm[0].ra); f[7].lead = M->potm[0].leads & QWL_LEAD_RA;
	for (i = 0; i < 8; i++) {
		qwl_rect_t t = RCell(Rect(x, r.y + WP(146), rx - x, 2 * WP(56) + WP(8)), 4, 2, WP(8), i);
		float te = MrIn(4 + i, 0.04f, 0.5f), o2 = PushAlpha(te);
		qwl_text_t l = TLabel(WP(7), f[i].lead ? gold : COL_FG_FAINT), v = THead(WP(21), COL_WHITE);
		l.track = 0.2f;
		t = ROffset(t, 0, WP(6) * (1 - te));
		UI_NineSlice(t, WP(6), "rr-surface-2", 0.95f);
		if (f[i].lead) UI_NineSliceTint(t, WP(6), "rim-white", gold, 0.55f);
		else UI_NineSlice(t, WP(6), "rim-border", 0.7f);
		UI_TextAt(t.x + WP(10), t.y + WP(11), l, f[i].l);
		if (f[i].lead) UI_PicTint(Rect(t.x + t.w - WP(19), t.y + WP(8), WP(10), WP(10)), "icon-star", gold, 1.0f);
		UI_TextAt(t.x + WP(10), t.y + WP(27), v, f[i].v);
		PopAlpha(o2);
	}
	if (M->potm[0].leads) {
		qwl_text_t l = TLabel(WP(6.5f), COL_FG_FAINT);
		l.track = 0.22f;
		UI_PicTint(Rect(x, r.y + WP(270), WP(9), WP(9)), "icon-star", gold, 1.0f);
		UI_TextAt(x + WP(13), r.y + WP(272), l, "BEST IN THE LOBBY");
	}

	// honourable mentions
	if (mw) {
		float mx = r.x + r.w + gap, my = r.y, ch = (r.h - WP(22) - (M->potm_count - 2) * WP(8)) / max(1, M->potm_count - 1);
		qwl_text_t k = TLabel(WP(7.5f), COL_FG_DIM);
		k.track = 0.3f;
		ch = min(ch, WP(86));
		UI_TextAt(mx, my, k, "HONOURABLE MENTIONS");
		my += WP(22);
		for (i = 1; i < M->potm_count; i++) {
			qwl_rect_t c = Rect(mx, my + (i - 1) * (ch + WP(8)), mw, ch);
			const char *nm = M->potm[i].username[0] ? M->potm[i].username : M->potm[i].name;
			float ce = MrIn(5 + i, 0.06f, 0.6f), o2 = PushAlpha(ce), cy = c.y + c.h / 2;
			qwl_text_t rk = THead(WP(14), COL_ACCENT), nt = THead(WP(14), COL_WHITE), sub = TS(F_BODY, WP(10), 0, COL_FG_DIM);
			float nx;
			c = ROffset(c, WP(10) * (1 - ce), 0);
			UI_NineSlice(c, WP(10), "rr-surface-grad", 1.0f);
			UI_NineSlice(c, WP(10), "rim-border", 0.9f);
			UI_Portrait(Rect(c.x + WP(14), cy - WP(20), WP(40), WP(40)), M->potm[i].avatar, M->potm[i].frame, QWL_RGB(0x3a3c46, 255), 0);
			nx = c.x + WP(66);
			nx += UI_TextAt(nx, cy - WP(14), rk, va("#%d", i + 1)) + WP(7);
			Draw_MrName(nx, cy - WP(14), nt, nm, M->potm[i].username, c.x + c.w - nx - WP(64), false);
			UI_TextAt(c.x + WP(66), cy + WP(6), sub, va("%d frags  -  %d%%  -  %s dmg", M->potm[i].frags, (int)(M->potm[i].eff * 100 + 0.5f),
			                                         M->potm[i].damage >= 1000 ? va("%.1fk", M->potm[i].damage / 1000.0f) : va("%d", M->potm[i].damage)));
			if (M->potm[i].rating >= 0) {
				qwl_text_t v = TS(F_DISPLAY, WP(18), 0.02f, UI_QwlrColor(M->potm[i].rating));
				UI_TextBox(Rect(c.x, cy - UI_CapHeight(v) / 2, c.w - WP(16), 0), v, HA_RIGHT, VA_TOP, va("%.2f", M->potm[i].rating));
			}
			PopAlpha(o2);
		}
	}
	PopAlpha(old);
	return r.y + r.h;
}

// ---- the scoreboard ---------------------------------------------------------

enum { MC_QWLR, MC_EFF, MC_F, MC_D, MC_S, MC_TK, MC_GVN, MC_TKN, MC_EW, MC_YA, MC_RA, MC_MH,
       MC_SG, MC_LG, MC_RLT, MC_RLK, MC_RLD, MC_Q, MC_P, MC_R, MC_COLS };
static const struct { const char *label; unsigned color; int group; qbool star; } mr_cols[MC_COLS] = {
	{ "QWLR", 0xff5a3c, 0, false },
	{ "EFF", 0, 1, true }, { "F", 0, 1, true }, { "D", 0, 1, false }, { "S", 0, 1, false }, { "TK", 0, 1, false },
	{ "GVN", 0, 2, true }, { "TKN", 0, 2, false }, { "EW", 0, 2, true },
	{ "YA", 0xf5c542, 3, true }, { "RA", 0xff4d4d, 3, true }, { "MH", 0x6aa8ff, 3, true },
	{ "SG", 0, 4, true }, { "LG", 0, 4, true }, { "RL-T", 0x37d6e6, 4, true }, { "RL-K", 0xe879f9, 4, true }, { "RL-D", 0xa78bfa, 4, false },
	{ "Q", 0x4aa3ff, 5, true }, { "P", 0xff2e43, 5, true }, { "R", 0xe6b44d, 5, true },
};
static const char *mr_groups[6] = { "RATING", "COMBAT", "DAMAGE", "ARMOR & HEALTH", "WEAPONS", "POWERUPS" };

static float MrStat(const qwl_mr_player_t *p, int c)
{
	switch (c) {
		case MC_QWLR: return p->rating;
		case MC_EFF:  return p->frags + p->deaths > 0 ? 100.0f * p->frags / (p->frags + p->deaths) : 0;
		case MC_F:    return (float)p->frags;
		case MC_D:    return (float)p->deaths;
		case MC_S:    return (float)p->suicides;
		case MC_TK:   return (float)p->tk;
		case MC_GVN:  return (float)p->given;
		case MC_TKN:  return (float)p->taken;
		case MC_EW:   return (float)p->ew;
		case MC_YA:   return (float)p->ya;
		case MC_RA:   return (float)p->ra;
		case MC_MH:   return (float)p->mh;
		case MC_SG:   return p->sg_a ? 100.0f * p->sg_h / p->sg_a : 0;
		case MC_LG:   return p->lg_a ? 100.0f * p->lg_h / p->lg_a : 0;
		case MC_RLT:  return (float)p->rl_t;
		case MC_RLK:  return (float)p->rl_k;
		case MC_RLD:  return (float)p->rl_d;
		case MC_Q:    return (float)p->quad;
		case MC_P:    return (float)p->pent;
		default:      return (float)p->ring;
	}
}

static const char *MrFmt(const qwl_mr_player_t *p, int c)
{
	float v = MrStat(p, c);
	switch (c) {
		case MC_EFF: return va("%.1f%%", v);
		case MC_GVN: case MC_TKN: case MC_EW: return v >= 1000 ? va("%.1fk", v / 1000) : va("%d", (int)v);
		case MC_SG: return p->sg_a ? va("%d%%", (int)(v + 0.5f)) : "-";
		case MC_LG: return p->lg_a ? va("%d%%", (int)(v + 0.5f)) : "-";
		default: return va("%d", (int)v);
	}
}

// Sums a team's line (rating: their mean).
static void MrTeamLine(const qwl_mr_map_t *m, int team, qwl_mr_player_t *o)
{
	int i, n = 0, rn = 0;
	float rs = 0;
	memset(o, 0, sizeof(*o));
	o->team = team;
	for (i = 0; i < m->player_count; i++) {
		const qwl_mr_player_t *p = &m->players[i];
		if (p->team != team) continue;
		n++;
		o->frags += p->frags; o->deaths += p->deaths; o->suicides += p->suicides; o->tk += p->tk;
		o->given += p->given; o->taken += p->taken; o->ew += p->ew;
		o->ya += p->ya; o->ra += p->ra; o->mh += p->mh;
		o->sg_h += p->sg_h; o->sg_a += p->sg_a; o->lg_h += p->lg_h; o->lg_a += p->lg_a;
		o->rl_t += p->rl_t; o->rl_k += p->rl_k; o->rl_d += p->rl_d;
		o->quad += p->quad; o->pent += p->pent; o->ring += p->ring;
		if (p->rating >= 0) { rs += p->rating; rn++; }
	}
	o->rating = rn ? rs / rn : -1;
}

static float Draw_MrTable(float x0, float y0, float w, const qwl_mr_map_t *m, qbool team_mode, const qwl_matchrep_t *M, float e)
{
	int order[QWL_MR_PLAYERS], n = m->player_count, i, j, c, rows = n + (team_mode ? 2 : 0), row = 0;
	float name_w = WP(200), cw = (w - name_w - WP(16)) / MC_COLS, rh = WP(36), head = WP(52), y, best[MC_COLS];
	qbool any_rating = false, tie_all[MC_COLS];
	qwl_rect_t r = Rect(x0, y0, w, head + rows * rh + WP(6));
	float old = PushAlpha(e);

	for (i = 0; i < n; i++) { order[i] = i; any_rating |= m->players[i].rating >= 0; }
	for (i = 1; i < n; i++) for (j = i; j > 0; j--) {           // frags, then fewer deaths
		const qwl_mr_player_t *a = &m->players[order[j - 1]], *b = &m->players[order[j]];
		if (b->frags > a->frags || (b->frags == a->frags && b->deaths < a->deaths)) { int t = order[j]; order[j] = order[j - 1]; order[j - 1] = t; }
	}
	// leaders: the best figure of each column that counts in a player's favour
	for (c = 0; c < MC_COLS; c++) {
		float lo = 1e9f;
		best[c] = -1e9f;
		for (i = 0; i < n; i++) { float v = MrStat(&m->players[i], c); best[c] = max(best[c], v); lo = min(lo, v); }
		tie_all[c] = lo == best[c] || best[c] <= 0;
	}

	r = ROffset(r, 0, WP(10) * (1 - e));
	UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
	UI_NineSlice(r, WP(12), "rim-border", 0.7f);

	// group headers over their columns, with dividers
	{
		qwl_text_t g = TLabel(WP(7.5f), COL_FG_DIM), h = TLabel(WP(8), COL_FG_DIM);
		int g0 = 0;
		g.track = 0.3f; h.track = 0.12f;
		UI_TextAt(r.x + WP(18), r.y + WP(30), h, team_mode ? "TEAM / PLAYER" : "PLAYER");
		for (c = 0; c <= MC_COLS; c++) {
			if (c == MC_COLS || mr_cols[c].group != mr_cols[g0].group) {
				float gx = r.x + name_w + g0 * cw, gw = (c - g0) * cw;
				UI_TextBox(Rect(gx, r.y + WP(10), gw, 0), g, HA_CENTER, VA_TOP, mr_groups[mr_cols[g0].group]);
				UI_Fill(Rect(gx, r.y + WP(8), 1, r.h - WP(16)), QWL_RGB(0xffffff, 10));
				g0 = c;
			}
		}
		for (c = 0; c < MC_COLS; c++) {
			h.color = mr_cols[c].color ? QWL_RGB(mr_cols[c].color, 255) : COL_FG_DIM;
			if (c == MC_QWLR && !any_rating) h.color = COL_FG_FAINT;
			UI_TextBox(Rect(r.x + name_w + c * cw, r.y + WP(30), cw, 0), h, HA_CENTER, VA_TOP, mr_cols[c].label);
		}
		UI_Fill(Rect(r.x, r.y + head - 1, r.w, 1), QWL_RGB(0xffffff, 14));
	}

	y = r.y + head;
	for (j = 0; j < (team_mode ? 2 : 1); j++) {
		if (team_mode) {
			qwl_mr_player_t tl;
			int t = j + 1;
			MrTeamLine(m, t, &tl);
			{
				qwl_rect_t rr = Rect(r.x + 1, y, r.w - 2, rh);
				float re = MrIn(8 + row, 0.03f, 0.5f), o2 = PushAlpha(re);
				UI_Fill(rr, QWL_RGB(team_chip[t], 70));
				UI_Fill(Rect(rr.x, rr.y, WP(3), rr.h), QWL_RGB(team_glow[t], 255));
				UI_Fill(Rect(r.x + WP(18), y + rh / 2 - WP(5), WP(10), WP(10)), QWL_RGB(team_glow[t], 255));
				UI_TextAt(r.x + WP(36), y + rh / 2 - UI_CapHeight(THead(WP(13), 0)) / 2, THead(WP(13), COL_WHITE), MrTeamLabel(M, t));
				for (c = 0; c < MC_COLS; c++) {
					qwl_rect_t cell = Rect(r.x + name_w + c * cw, y, cw, rh);
					qwl_text_t vt = TS(F_DISPLAY, WP(12), 0.02f, COL_FG);
					if (c == MC_QWLR) { if (tl.rating >= 0) UI_TextBox(cell, TS(F_DISPLAY, WP(12), 0.02f, QwlrColor(tl.rating)), HA_CENTER, VA_MIDDLE, va("%.2f", tl.rating)); continue; }
					UI_TextBox(cell, vt, HA_CENTER, VA_MIDDLE, MrFmt(&tl, c));
				}
				PopAlpha(o2);
			}
			y += rh;
			row++;
		}
		for (i = 0; i < n; i++) {
			const qwl_mr_player_t *p = &m->players[order[i]];
			qwl_rect_t rr;
			float re, o2;
			if (team_mode && p->team != j + 1) continue;
			rr = Rect(r.x + 1, y, r.w - 2, rh);
			re = MrIn(8 + row, 0.03f, 0.5f); o2 = PushAlpha(re);
			{
				int rid = HIT_MRROW0 + (mr_row_n++ % 64);
				if (UI_Hover() == rid) UI_Fill(rr, QWL_RGB(0xffffff, 7));
				UI_Region(rid, rr);
			}
			UI_Fill(Rect(r.x + WP(14), y, r.w - WP(28), 1), QWL_RGB(0xffffff, 7));
			if (MrIsMe(p)) UI_Fill(Rect(rr.x, rr.y, WP(3), rr.h), COL_ACCENT);
			Draw_MrName(r.x + (team_mode ? WP(36) : WP(18)), y + rh / 2 - UI_CapHeight(TBody(WP(13), 0)) / 2,
			            TBody(WP(13), MrIsMe(p) ? COL_ACCENT : COL_WHITE), p->username[0] ? p->username : p->name, p->username, name_w - WP(44), false);
			for (c = 0; c < MC_COLS; c++) {
				qwl_rect_t cell = Rect(r.x + name_w + c * cw, y, cw, rh);
				float v = MrStat(p, c);
				qbool lead = mr_cols[c].star && !tie_all[c] && v == best[c] && n > 1;
				float cxm = cell.x + cell.w / 2;
				if (c == MC_QWLR) {
					if (p->rating >= 0) {
						qwl_rect_t chip = Rect(cxm - WP(24), y + rh / 2 - WP(11), WP(48), WP(22));
						UI_QwlrChip(chip, p->rating, WP(11.5f));
						if (any_rating && p->rating == best[MC_QWLR] && n > 1) UI_PicTint(Rect(chip.x + chip.w + WP(3), y + rh / 2 - WP(5), WP(10), WP(10)), "icon-star", COL_GOLD, 1.0f);
					}
					else UI_TextBox(cell, TS(F_BODY, WP(12), 0, COL_FG_FAINT), HA_CENTER, VA_MIDDLE, "-");
					continue;
				}
				if (c == MC_F) {
					qwl_rect_t chip = Rect(cxm - WP(15), y + rh / 2 - WP(11), WP(30), WP(22));
					UI_NineSliceTint(chip, WP(3), "rr-white", QWL_RGB(team_chip[bound(0, p->team, 2)], 255), 1.0f);
					UI_TextBox(chip, TS(F_DISPLAY, WP(12.5f), 0.02f, COL_WHITE), HA_CENTER, VA_MIDDLE, va("%d", p->frags));
					if (lead) UI_PicTint(Rect(chip.x + chip.w + WP(3), y + rh / 2 - WP(5), WP(10), WP(10)), "icon-star", COL_GOLD, 1.0f);
					continue;
				}
				{
					color_t col = lead ? (mr_cols[c].color ? QWL_RGB(mr_cols[c].color, 255) : COL_ACCENT_HOT)
					            : mr_cols[c].color && v > 0 ? QWL_RGB(mr_cols[c].color, 200) : v > 0 ? COL_FG_2 : COL_FG_FAINT;
					qwl_text_t vt = TS(F_BODY, WP(12), 0, col);
					const char *s = MrFmt(p, c);
					float tw = UI_TextWidth(vt, s);
					UI_TextAt(cxm - tw / 2, y + rh / 2 - UI_CapHeight(vt) / 2, vt, s);
					if (lead) UI_PicTint(Rect(cxm + tw / 2 + WP(3), y + rh / 2 - WP(5), WP(10), WP(10)), "icon-star", COL_GOLD, 1.0f);
				}
			}
			PopAlpha(o2);
			y += rh;
			row++;
		}
	}
	PopAlpha(old);
	return r.y + r.h;
}

// A map's card: its art with the frags on it, the name large, the score, MVP,
// and the demo — watched here, or on the hub.
static float Draw_MrMap(float x0, float y0, float w, const qwl_matchrep_t *M, int mi, float e)
{
	const qwl_mr_map_t *m = &M->maps[mi];
	qwl_rect_t r = Rect(x0, y0, w, WP(156)), art;
	float old = PushAlpha(e), ah;
	int i;
	const char *pic = va("clipround/%s", m->map);

	// the divider: GAME 1 OF 2 - AEROWALK
	{
		qwl_text_t dt = TLabel(WP(8.5f), COL_FG_2);
		const char *s = va("GAME %d OF %d  -  %s", mi + 1, M->map_count, UI_Upper(m->map));
		float tw = UI_TextWidth(dt, s) + WP(28), cx = x0 + w / 2;
		dt.track = 0.3f;
		tw = UI_TextWidth(dt, s) + WP(28);
		UI_Fill(Rect(x0 + WP(40), y0 + WP(11), w / 2 - tw / 2 - WP(52), 1), QWL_RGB(0xffffff, 14));
		UI_Fill(Rect(cx + tw / 2 + WP(12), y0 + WP(11), w / 2 - tw / 2 - WP(52), 1), QWL_RGB(0xffffff, 14));
		UI_NineSlice(Rect(cx - tw / 2, y0, tw, WP(22)), WP(11), "rr-surface", 1.0f);
		UI_NineSlice(Rect(cx - tw / 2, y0, tw, WP(22)), WP(11), "rim-accent", 0.45f);
		UI_TextBox(Rect(cx - tw / 2, y0, tw, WP(22)), dt, HA_CENTER, VA_MIDDLE, s);
	}
	r.y += WP(40);
	r = ROffset(r, 0, WP(14) * (1 - e));
	ah = r.h - WP(16);
	art = Rect(r.x + WP(8), r.y + WP(8), ah * 16 / 9, ah);

	UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
	// the map's name, huge and faint, behind everything on the right
	UI_ClipBegin(RInset(r, 1));
	UI_PicTint(Rect(r.x + r.w * 0.55f, r.y - r.h * 0.6f, r.w * 0.6f, r.h * 2.2f), "glow-white", QWL_RGB(team_glow[m->winner_team > 0 ? m->winner_team : 0], 255), 0.10f);
	UI_TextBox(Rect(r.x, r.y + r.h - WP(96), r.w - WP(10), 0), THead(WP(110), QWL_RGB(0xffffff, 10)), HA_RIGHT, VA_TOP, UI_Upper(m->map));
	UI_ClipEnd();
	UI_NineSlice(r, WP(12), "rim-border", 0.8f);
	UI_Pic(art, UI_PicExists(pic) ? pic : "clipround/_none", 1.0f);
	UI_NineSlice(art, WP(8), "rim-strong", 0.8f);

	// frags on the art, per side
	{
		float y = art.y + art.h - WP(14) - 2 * WP(22);
		for (i = 1; i <= 2; i++) {
			int f = i == 1 ? m->t1 : m->t2, k;
			const char *who = MrTeamLabel(M, i);
			if (!M->team_mode) for (k = 0; k < m->player_count; k++) if (m->players[k].team == i) who = m->players[k].username[0] ? m->players[k].username : m->players[k].name;
			UI_NineSliceTint(Rect(art.x + WP(12), y, WP(28), WP(18)), WP(3), "rr-white", QWL_RGB(team_chip[i], 255), 1.0f);
			UI_TextBox(Rect(art.x + WP(12), y, WP(28), WP(18)), TS(F_DISPLAY, WP(11), 0.02f, COL_WHITE), HA_CENTER, VA_MIDDLE, va("%d", f));
			UI_TextFit(art.x + WP(46), y + WP(9) - UI_CapHeight(TBody(WP(11.5f), 0)) / 2, TBody(WP(11.5f), COL_WHITE), art.w - WP(56), who);
			y += WP(22);
		}
	}

	{
		float x = art.x + art.w + WP(30), rx = r.x + r.w - WP(24);
		qwl_text_t sub = TLabel(WP(8.5f), COL_FG_DIM);
		sub.track = 0.3f;
		UI_TextAt(x, r.y + WP(28), THead(WP(34), COL_WHITE), UI_Upper(m->map));
		UI_Fill(Rect(x, r.y + WP(76), r.x + r.w - x - WP(24), 1), QWL_RGB(0xffffff, 14));
		{
			float sx = x + UI_TextAt(x, r.y + WP(96), sub, va("GAME %d  -  %s", mi + 1, FmtClock(m->duration)));
			if (m->mvp[0]) {
				qwl_text_t mt = TLabel(WP(8.5f), COL_GOLD);
				mt.track = 0.3f;
				sx += WP(22);
				UI_PicTint(Rect(sx, r.y + WP(94), WP(11), WP(11)), "icon-star", COL_GOLD, 1.0f);
				sx += WP(16) + UI_TextAt(sx + WP(16), r.y + WP(96), mt, "MVP") + WP(8);
				Draw_MrName(sx, r.y + WP(95), TBody(WP(11.5f), COL_WHITE), m->mvp, m->mvp, WP(160), false);
			}
		}
		// the score between the two sides' names
		{
			qwl_text_t st = TS(F_DISPLAY, WP(24), 0.02f, COL_WHITE), nt = TBody(WP(12.5f), COL_FG_2);
			const char *n1 = MrTeamLabel(M, 1), *n2 = MrTeamLabel(M, 2);
			char s1[8], s2[8];
			float cw2, cy = r.y + WP(46), bx;
			int k;
			if (!M->team_mode) for (k = 0; k < m->player_count; k++) {
				if (m->players[k].team == 1) n1 = m->players[k].username[0] ? m->players[k].username : m->players[k].name;
				if (m->players[k].team == 2) n2 = m->players[k].username[0] ? m->players[k].username : m->players[k].name;
			}
			snprintf(s1, sizeof(s1), "%d", m->t1); snprintf(s2, sizeof(s2), "%d", m->t2);
			cw2 = UI_TextWidth(st, s1) + UI_TextWidth(st, s2) + WP(46);
			bx = rx - UI_TextWidth(nt, n2) - WP(14) - cw2;
			UI_TextAt(rx - UI_TextWidth(nt, n2), cy - UI_CapHeight(nt) / 2, nt, n2);
			UI_NineSlice(Rect(bx, cy - WP(20), cw2, WP(40)), WP(8), "rr-ink", 0.8f);
			UI_NineSlice(Rect(bx, cy - WP(20), cw2, WP(40)), WP(8), "rim-strong", 1.0f);
			st.color = m->winner_team == 1 ? COL_WIN : COL_FG_2;
			UI_TextAt(bx + WP(14), cy - UI_CapHeight(st) / 2, st, s1);
			UI_TextBox(Rect(bx, cy - WP(20), cw2, WP(40)), TS(F_DISPLAY, WP(16), 0, COL_FG_DIM), HA_CENTER, VA_MIDDLE, ":");
			st.color = m->winner_team == 2 ? COL_WIN : COL_FG_2;
			UI_TextAt(bx + cw2 - WP(14) - UI_TextWidth(st, s2), cy - UI_CapHeight(st) / 2, st, s2);
			UI_TextAt(bx - WP(14) - UI_TextWidth(nt, n1), cy - UI_CapHeight(nt) / 2, nt, n1);
		}
		// the demo
		{
			float bw = WP(150), bh = WP(32), by = r.y + r.h - WP(20) - bh, bx = rx - bw;
			if (m->hub_url[0]) {
				float hw = WP(70);
				qbool hot = UI_Hover() == HIT_MRHUB0 + mi;
				qwl_rect_t b = Rect(rx - hw, by, hw, bh);
				UI_NineSlice(b, WP(6), hot ? "rr-surface-hi" : "rr-ink", 0.85f);
				UI_NineSlice(b, WP(6), hot ? "rim-dim" : "rim-strong", 1.0f);
				UI_TextBox(b, TLabel(WP(9), hot ? COL_WHITE : COL_FG_2), HA_CENTER, VA_MIDDLE, "HUB");
				UI_Region(HIT_MRHUB0 + mi, b);
				strlcpy(mr_hub[mi], m->hub_url, sizeof(mr_hub[0]));
				bx -= hw + WP(8);
			}
			if (m->has_demo && mi < QWL_MR_MAPS) {
				qwl_clip_t *c = &mr_watch[mi];
				qwl_me_t me = QWL_API_Me();
				int k, pov = -1;
				memset(c, 0, sizeof(*c));
				c->id = 0;
				c->match_id = m->match_id;
				c->start_s = 0;
				c->end_s = m->duration > 0 ? m->duration : 600;
				c->has_demo = true;
				strlcpy(c->map, m->map, sizeof(c->map));
				strlcpy(c->mode, M->mode, sizeof(c->mode));
				snprintf(c->title, sizeof(c->title), "%s  -  game %d", m->map, mi + 1);
				// watch through your own eyes when you played, else the map's MVP's
				for (k = 0; k < m->player_count; k++) if (MrIsMe(&m->players[k])) pov = k;
				for (k = 0; pov < 0 && k < m->player_count; k++) if (m->mvp[0] && !strcasecmp(m->players[k].username, m->mvp)) pov = k;
				if (pov < 0) pov = 0;
				strlcpy(c->perspective, m->players[pov].name, sizeof(c->perspective));
				(void)me;
				UI_Button(HIT_MRWATCH0 + mi, Rect(bx, by, bw, bh), BTN_PRIMARY, "WATCH REPLAY", 0);
			}
		}
	}
	PopAlpha(old);
	return r.y + r.h;
}

static void Draw_MatchReport(float dt)
{
	static qwl_matchrep_t snap;
	qwl_matchrep_t *M = &snap;
	float w = WP(PROF_W), x0 = (CW - w) / 2, y0, y;
	int i;

	mr_name_n = mr_row_n = 0;
	QWL_API_MatchReport(mr_id, M);
	mr_scroll_to = bound(0, mr_scroll_to, mr_scroll_max);
	mr_scroll = UI_Ease(mr_scroll, mr_scroll_to, dt, 14.0f);
	y0 = BAR_H + WP(22) - mr_scroll;

	// back, and what this is
	{
		qwl_text_t bt = TLabel(WP(9.5f), UI_Hover() == HIT_MRBACK ? COL_WHITE : COL_FG_DIM), mt = TLabel(WP(9), COL_FG_DIM);
		const char *lab = va("BACK TO %s", mr_return == TAB_PROFILE && prof_user[0] ? UI_Upper(prof_user) : qwl_tab_name[mr_return]);
		float bw = UI_TextWidth(bt, lab) + WP(20);
		bt.track = mt.track = 0.3f;
		bw = UI_TextWidth(bt, lab) + WP(20);
		UI_PicTint(Rect(x0, y0 + WP(1), WP(11), WP(11)), "icon-back", bt.color, 1.0f);
		UI_TextAt(x0 + WP(18), y0 + WP(2), bt, lab);
		UI_Region(HIT_MRBACK, Rect(x0 - WP(6), y0 - WP(6), bw + WP(12), WP(24)));
		if (M->state == QWL_LADDER_READY) {
			const char *meta = va("MATCH #%d   -   %s", M->id, FmtDate(M->received_at, "%b %d, %Y  %H:%M"));
			float lw;
			Draw_PanelLink(x0 + w, y0 + WP(2), "OPEN ON THE WEB", HIT_MRWEB);
			lw = UI_TextWidth(TLabel(WP(10), 0), "OPEN ON THE WEB") + WP(44);
			UI_TextBox(Rect(x0, y0 + WP(2), w - lw - WP(16), 0), mt, HA_RIGHT, VA_TOP, meta);
		}
	}
	y = y0 + WP(30);

	if (M->state != QWL_LADDER_READY) {
		qwl_text_t t = TLabel(WP(12), M->state == QWL_LADDER_FAILED ? COL_LOSS : COL_FG_DIM);
		t.track = 0.3f;
		UI_NineSlice(Rect(x0, y, w, WP(300)), WP(14), "rr-surface-grad", 1.0f);
		UI_TextBox(Rect(x0, y, w, WP(300)), t, HA_CENTER, VA_MIDDLE, M->state == QWL_LADDER_FAILED ? va("MATCH REPORT UNAVAILABLE  -  %s", M->error) : "LOADING MATCH REPORT...");
		mr_scroll_max = 0;
		return;
	}

	Draw_MrHero(Rect(x0, y, w, WP(450)), M);
	y += WP(450) + WP(24);
	y = Draw_MrStrip(x0, y, w, M) + WP(20);
	if (M->potm_count) y = Draw_MrAward(x0, y, w, M) + WP(36);
	else y += WP(16);
	for (i = 0; i < M->map_count; i++) {
		float e = MrIn(3 + i * 2, 0.08f, 0.7f);
		if (y > CH + WP(40)) { y += WP(196) + WP(14) + WP(52) + (M->maps[i].player_count + (M->team_mode ? 2 : 0)) * WP(36) + WP(6) + WP(40); continue; }
		y = Draw_MrMap(x0, y, w, M, i, e) + WP(14);
		y = Draw_MrTable(x0, y, w, &M->maps[i], M->team_mode, M, MrIn(4 + i * 2, 0.08f, 0.7f)) + WP(40);
	}
	mr_scroll_max = max(0.0f, y + mr_scroll + WP(10) - (CH - 37));
	if (mr_scroll_max > 0) UI_Pic(Rect(0, CH - 37 - 48, CW, 48), "shade-bottom", 0.85f);
}

// Whose profile is up: the pressed player's, else the signed-in one's.
static const char *ProfileWho(void)
{
	static char who[64];
	qwl_me_t me = QWL_API_Me();
	strlcpy(who, prof_user[0] ? prof_user : me.username, sizeof(who));
	return who;
}

static void Draw_Profile(float dt)
{
	qwl_me_t me = QWL_API_Me();
	static qwl_profile_t snap;   // kept between frames: refreshed only when it changes
	qwl_profile_t *P = &snap;
	const qwl_pmode_t *pm;
	const char *who = ProfileWho();
	qbool own = !prof_user[0];
	float x0 = (CW - WP(PROF_W)) / 2, y0, e, old, bottom;
	int i;

	QWL_API_Profile(who, P);
	if (!P->username[0]) strlcpy(P->username, who, sizeof(P->username));
	if (own && P->state != QWL_LADDER_READY) {
		strlcpy(P->avatar, me.avatar_id, sizeof(P->avatar));
		strlcpy(P->cover, me.cover_id, sizeof(P->cover));
		strlcpy(P->frame, me.frame_id, sizeof(P->frame));
	}
	else if (P->state != QWL_LADDER_READY) {
		int sd = Seed_Find(who);
		if (sd >= 0) {
			strlcpy(P->avatar, seeds[sd].avatar, sizeof(P->avatar));
			strlcpy(P->cover, seeds[sd].cover, sizeof(P->cover));
			strlcpy(P->frame, seeds[sd].frame, sizeof(P->frame));
		}
	}
	else Seed_Player(who, P->avatar, P->cover, P->frame);
	pm = &P->modes[prof_mode];

	// the page scrolls under the top bar, like the site's
	prof_scroll_to = bound(0, prof_scroll_to, prof_scroll_max);
	prof_scroll = UI_Ease(prof_scroll, prof_scroll_to, dt, 14.0f);
	y0 = BAR_H + WP(30) - prof_scroll;

	// ---- left
	e = HeaderIn(0, 0, 0.7f); old = PushAlpha(e);
	{
		qwl_card_t c = { P->username, P->avatar, P->cover, P->frame, P->online };
		qwl_rect_t cr = Rect(x0, y0 + WP(24) * (1 - e), WP(310), WP(415));
		// unknown looks: a plate breathing until they're in, never the defaults
		if (P->state == QWL_LADDER_READY || own || Seed_Find(who) >= 0) UI_ProfileCard(cr, &c);
		else {
			UI_NineSlice(cr, WP(12), "rr-surface-grad", 1.0f);
			UI_NineSlice(cr, WP(12), "rim-dim", 0.25f + 0.15f * (float)sin(curtime * 4));
		}
	}
	PopAlpha(old);
	e = HeaderIn(1, 0.07f, 0.6f); old = PushAlpha(e);
	{
		// your own: CUSTOMIZE PROFILE; someone else's: back to where you came from
		qwl_rect_t b = Rect(x0, y0 + WP(440), WP(310), WP(40));
		int id = own ? HIT_PCUSTOM : HIT_PBACK;
		qwl_text_t t = TLabel(WP(13), COL_WHITE);
		t.track = 0.06f;
		if (own) {
			UI_NineSlice(b, WP(6), UI_Hover() == id ? "rr-surface-hi" : "rr-ink", 0.9f);
			UI_NineSlice(b, WP(6), UI_Hover() == id ? "rim-accent" : "rim-strong", 1.0f);
			UI_TextBox(b, t, HA_CENTER, VA_MIDDLE, "CUSTOMIZE PROFILE");
		}
		if (own) UI_Region(id, b);
		Draw_ProfileFacts(Rect(x0, y0 + (own ? WP(499) : WP(440)), WP(310), WP(27) * 6), P);
	}
	PopAlpha(old);
	{
		int facts = 4 + (P->twitch[0] != 0) + (P->clan4[0] != 0) + (P->clan2[0] != 0);
		float ay = y0 + (own ? WP(499) : WP(440)) + WP(27) * facts + WP(26);
		e = HeaderIn(2, 0.07f, 0.6f); old = PushAlpha(e);
		Draw_ActivityPanel(Rect(x0, ay, WP(310), WP(253)), P);
		Draw_AchievementsPanel(Rect(x0, ay + WP(276), WP(310), P->ach_earned ? WP(110) + WP(24) * min(4, P->ach_earned) : WP(150)), P);
		PopAlpha(old);
		bottom = ay + WP(276) + WP(210);
	}

	// ---- right
	{
		float rx = x0 + WP(PROF_RX), rw = WP(PROF_RW), cy = y0 + WP(65);
		qwl_text_t t = TS(F_DISPLAY, WP(15), 0.04f, COL_FG_DIM);
		float x = rx, tx = 0, tw = 0;
		static qwl_clips_t clsnap;
		qwl_clips_t *CL = &clsnap;
		t.upper = true;
		QWL_API_Clips(who, "new", "", CL);   // the CLIPS tab's count
		e = HeaderIn(0, 0, 0.6f); old = PushAlpha(e);
		for (i = 0; i < PROF_TABS; i++) {
			float w = UI_TextWidth(t, prof_tab_names[i]);
			if (i == prof_tab) { tx = x; tw = w; }
			x += w + WP(20) + (i == PROF_TABS - 1 && CL->total ? WP(26) : 0);
		}
		if (ptab_x < 0) { ptab_x = tx; ptab_w = tw; }
		ptab_x = UI_Ease(ptab_x, tx, dt, 18.0f);
		ptab_w = UI_Ease(ptab_w, tw, dt, 18.0f);
		x = rx;
		for (i = 0; i < PROF_TABS; i++) {
			float w = UI_TextWidth(t, prof_tab_names[i]);
			t.color = i == prof_tab ? COL_WHITE : UI_Hover() == HIT_PTAB0 + i ? COL_FG : COL_FG_DIM;
			UI_TextBox(Rect(x, y0 + WP(8), w, WP(28)), t, HA_LEFT, VA_MIDDLE, prof_tab_names[i]);
			if (i == PROF_TABS - 1 && CL->total) {
				qwl_rect_t bd = Rect(x + w + WP(7), y0 + WP(13), WP(18), WP(18));
				UI_NineSlice(bd, WP(9), "rr-surface-3", 1.0f);
				UI_TextBox(bd, TS(F_BODY, WP(10), 0, COL_FG_2), HA_CENTER, VA_MIDDLE, va("%d", CL->total));
				w += WP(26);
			}
			UI_Region(HIT_PTAB0 + i, Rect(x - WP(8), y0 + WP(4), w + WP(16), WP(40)));
			x += w + WP(20);
		}
		UI_Fill(Rect(ptab_x, y0 + WP(42), ptab_w, WP(3)), COL_ACCENT);
		UI_Fill(Rect(rx, y0 + WP(45), rw, 1), QWL_RGB(0xffffff, 18));
		// region + season pickers
		{
			const char *labs[2] = { "EUROPE", "SEASON 1 (CURRENT)" };
			float ws[2] = { WP(137), WP(161) }, px = rx + rw;
			qwl_text_t lt = TLabel(WP(10.5f), COL_WHITE);
			lt.track = 0.05f;
			for (i = 1; i >= 0; i--) {
				qwl_rect_t b;
				px -= ws[i];
				b = Rect(px, y0 + WP(5), ws[i], WP(32));
				UI_NineSlice(b, WP(6), "rr-surface-2", 1.0f);
				UI_NineSlice(b, WP(6), "rim-dim", 0.6f);
				UI_TextBox(Rect(b.x + WP(11), b.y, 0, b.h), lt, HA_LEFT, VA_MIDDLE, labs[i]);
				UI_Pic(Rect(b.x + b.w - WP(20), b.y + b.h / 2 - WP(5), WP(10), WP(10)), "icon-chevron-down", 0.7f);
				px -= WP(21);
			}
		}
		PopAlpha(old);

		switch (prof_tab) {
		case 0:
			// mode chips, the selected one in an accent wash that glides
			{
				qwl_text_t ct = TLabel(WP(12.5f), COL_FG_2);
				float mtx = 0, mtw = 0;
				ct.track = 0.2f;
				x = rx;
				e = HeaderIn(1, 0.06f, 0.6f); old = PushAlpha(e);
				for (i = 0; i < QWL_MODES; i++) {
					float w = UI_TextWidth(ct, UI_Upper(qwl_mock_modes[i].label)) + WP(32);
					if (i == prof_mode) { mtx = x; mtw = w; }
					x += w + WP(6);
				}
				if (pmode_x < 0) { pmode_x = mtx; pmode_w = mtw; }
				pmode_x = UI_Ease(pmode_x, mtx, dt, 16.0f);
				pmode_w = UI_Ease(pmode_w, mtw, dt, 16.0f);
				UI_NineSlice(Rect(pmode_x, y0 + WP(65), pmode_w, WP(34)), WP(6), "rr-accent-dim", 1.0f);
				x = rx;
				for (i = 0; i < QWL_MODES; i++) {
					const char *lab = UI_Upper(qwl_mock_modes[i].label);
					float w = UI_TextWidth(ct, lab) + WP(32);
					ct.color = i == prof_mode ? COL_ACCENT_HOT : UI_Hover() == HIT_PMODE0 + i ? COL_WHITE : COL_FG_2;
					UI_TextBox(Rect(x, y0 + WP(65), w, WP(34)), ct, HA_CENTER, VA_MIDDLE, lab);
					UI_Region(HIT_PMODE0 + i, Rect(x, y0 + WP(65), w, WP(34)));
					x += w + WP(6);
				}
				PopAlpha(old);
			}
			e = max(HeaderIn(2, 0.06f, 0.6f), 0) * TabIn(0, 0, 0.5f); old = PushAlpha(e);
			Draw_SeasonBox(Rect(rx, y0 + WP(119) + WP(16) * (1 - e), rw, WP(280)), P, pm, &qwl_mock_modes[prof_mode]);
			PopAlpha(old);
			e = HeaderIn(3, 0.06f, 0.6f) * TabIn(1, 0.06f, 0.5f); old = PushAlpha(e);
			Draw_PerformancePanel(Rect(rx, y0 + WP(419) + WP(16) * (1 - e), rw, WP(416)), P, pm, qwl_profile_mode_ids[prof_mode]);
			PopAlpha(old);
			e = HeaderIn(4, 0.06f, 0.6f) * TabIn(2, 0.06f, 0.5f); old = PushAlpha(e);
			bottom = max(bottom, y0 + WP(886) + Draw_MatchTable(rx, y0 + WP(886) + WP(16) * (1 - e), rw, P, 10, false));
			PopAlpha(old);
			break;
		case 1:
			bottom = max(bottom, cy + WP(36) + Draw_MatchTable(rx, cy + WP(36), rw, P, QWL_PROFILE_MATCHES, true));
			break;
		case 2:
			bottom = max(bottom, Draw_StatsTab(rx, cy, rw, P, who, dt));
			break;
		case 3:
			bottom = max(bottom, Draw_MasteryTab(rx, cy, rw, who));
			break;
		case 4:
			bottom = max(bottom, Draw_AchievementsTab(rx, cy, rw, who));
			break;
		case 5:
			bottom = max(bottom, Draw_RelicsTab(rx, cy, rw, who, P->username));
			break;
		default:
			bottom = max(bottom, Draw_ClipsTab(rx, cy, rw, who, dt));
			break;
		}
	}

	// how far the page can scroll: its bottom, plus air, past the footer line
	prof_scroll_max = max(0.0f, bottom + prof_scroll + WP(30) - (CH - 37));
	// content fades out into the footer rather than being cut by it
	if (prof_scroll_max > 0) UI_Pic(Rect(0, CH - 37 - 48, CW, 48), "shade-bottom", 0.85f);
	if (P->state == QWL_LADDER_FAILED) {
		qwl_text_t t = TLabel(8, COL_LOSS);
		t.track = 0.3f;
		UI_TextBox(Rect(0, BAR_H + 10, x0 + WP(PROF_W), 0), t, HA_RIGHT, VA_TOP, va("PROFILE UNAVAILABLE  -  %s", P->error));
	}
}

// ---------------------------------------------------------------------------
// drawing — CLANS (frontend /clans, /clans/<mode>/<slug>)
//
// The directory: header with live counts, 4ON4 / 2ON2, a sidebar (your clan,
// regions) and a grid of clan cards in each clan's own colours. Opening one
// flies its tag tile into the emblem of a hero banner washed in the clan's
// kit colours; the name, stats and info follow, and the roster is dealt in as
// the members' own profile cards (cover, frame, portrait) on plates.

// ezQuake's shirt / pants palette (frontend tokens/qwColors.ts): `swatch` is
// the scoreboard box, `bright` the same hue lifted for accents (16 = black).
static const unsigned qw_swatch[17] = { 0x7b7b7b, 0x533b1b, 0x4f4f73, 0x373707, 0x470000, 0x5f4707, 0x8f4333, 0x7f533f,
                                        0x573743, 0x5f333f, 0x6b5747, 0x2f4337, 0x7b6307, 0x2f2f7f, 0xb7330f, 0x8b0000, 0x000000 };
static const unsigned qw_bright[17] = { 0xb8b8b8, 0xb8833c, 0x7e7eb8, 0xb8b817, 0xb80000, 0xb88a0e, 0xb85642, 0xb8785b,
                                        0xb8748e, 0xb8637a, 0xb8967a, 0x81b897, 0xb8940a, 0x4444b8, 0xb8330f, 0xb80000, 0x6a6a74 };

static color_t QwBright(int c, int a) { return QWL_RGB(qw_bright[bound(0, c, 16)], a); }
static color_t QwSwatch(int c, int a) { return QWL_RGB(qw_swatch[bound(0, c, 16)], a); }

// A team tag in QW text (colour brackets, numbers, the red half of the
// charset, UTF-8 escapes of it) as plain ASCII for our fonts.
static const char *QwPlain(const char *raw)
{
	static char out[4][48];
	static int slot;
	char *o = out[slot = (slot + 1) & 3];
	const unsigned char *s = (const unsigned char *)raw;
	int n = 0;
	while (*s && n < 46) {
		unsigned c = *s++;
		if ((c == 0xC2 || c == 0xC3) && (*s & 0xC0) == 0x80) c = ((c & 0x1F) << 6) | (*s++ & 0x3F);
		if (c >= 128 && c < 256) c -= 128;
		if (c == 16) c = '[';
		else if (c == 17) c = ']';
		else if (c >= 18 && c <= 27) c = '0' + (c - 18);
		if (c >= 32 && c < 127) o[n++] = (char)c;
	}
	o[n] = '\0';
	return o;
}

static const char *CountryName(const char *cc)
{
	static const char *map[][2] = { { "SE", "Sweden" }, { "FI", "Finland" }, { "NO", "Norway" }, { "DK", "Denmark" }, { "PL", "Poland" },
	                                { "RU", "Russia" }, { "NL", "Netherlands" }, { "DE", "Germany" }, { "EU", "Europe" }, { "FR", "France" },
	                                { "GB", "United Kingdom" }, { "UA", "Ukraine" }, { "BE", "Belgium" }, { "IS", "Iceland" }, { "EE", "Estonia" } };
	int i;
	for (i = 0; i < (int)(sizeof(map) / sizeof(map[0])); i++) if (!strcasecmp(map[i][0], cc)) return map[i][1];
	return cc;
}

#define CLAN_HITS 40
static int    clan_mode = 0;             // 0 4on4, 1 2on2
static char   clan_region[4] = "";       // country filter, "" = all
static int    clan_view = 0;             // 0 directory, 1 a clan
static qwl_clan_t clan_open;             // the clan shown (from the directory, until its detail lands)
static double clan_open_t0 = -10, clan_list_t0 = -10;
static qwl_rect_t clan_from;             // the opened card's tag tile, for the flight
static float  clan_scroll = 0, clan_scroll_to = 0, clan_scroll_max = 0;
static float  ctab_x = -1, ctab_w = 0;
static int    clan_hit[CLAN_HITS];       // region slot -> index into the directory
static char   clan_member_hit[QWL_CLAN_MEMBERS][40];
static float  clan_hover_k[QWL_CLANS_MAX];
static qwl_rect_t clan_hit_tag[CLAN_HITS]; // where each card's tag tile was drawn (the flight starts there)
static qwl_rect_t clan_mine_tag;
static qwl_clans_t clan_list_cache;      // last directory snapshot (for clicks)

static const char *ClanModeId(void) { return clan_mode ? "2on2" : "4on4"; }

static float ClanClock(double t0)
{
	if (qwl_page_time.value >= 0) return qwl_page_time.value;   // dev: freeze a reveal for a screenshot
	return qwl_autoshot.integer ? 10.0f : (float)(curtime - t0);
}

static void Clans_Mode(int m)
{
	m = m ? 1 : 0;
	if (m == clan_mode) return;
	clan_mode = m;
	clan_region[0] = '\0';
	clan_scroll = clan_scroll_to = 0;
	clan_list_t0 = curtime;
	S_LocalSound("misc/menu1.wav");
}

static void Clans_Open(int idx, qwl_rect_t from)
{
	if (idx < 0 || idx >= clan_list_cache.count) return;
	clan_open = clan_list_cache.clans[idx];
	clan_from = from;
	clan_view = 1;
	clan_open_t0 = curtime;
	clan_scroll = clan_scroll_to = 0;
	S_LocalSound("misc/menu2.wav");
}

static void Clans_Back(void)
{
	clan_view = 0;
	clan_list_t0 = curtime;
	clan_scroll = clan_scroll_to = 0;
	S_LocalSound("misc/menu3.wav");
}

static qbool ClanHasMe(const qwl_clan_t *c, const char *me)
{
	int i;
	for (i = 0; i < c->brief_count; i++) if (!strcasecmp(c->brief[i].username, me)) return true;
	return false;
}

// The clan's mark: its tag on a tile in its colours, a glow behind when lit.
static void Draw_ClanTag(qwl_rect_t r, const qwl_clan_t *c, float glow)
{
	const char *tag = QwPlain(c->team[0] ? c->team : c->name);
	qwl_text_t t = THead(r.h * 0.38f, QwBright(c->topcolor, 255));
	float rad = r.w * 0.18f;
	t.track = 0.01f;
	if (glow > 0) UI_PicTint(RCentered(r, r.w * 2.6f, r.h * 2.6f), "bloom-white", QwBright(c->topcolor, 255), 0.35f * glow);
	UI_NineSlice(r, rad, "rr-ink", 1.0f);
	UI_NineSliceTint(r, rad, "rr-white", QwSwatch(c->topcolor, 255), 0.22f);
	UI_PicTint(r, "tile-wash", QwSwatch(c->bottomcolor, 255), 0.55f);     // rounded like the tile
	UI_NineSliceTint(r, rad, "rim-white", QwBright(c->topcolor, 255), 0.45f);
	if (UI_TextWidth(t, tag) > r.w * 0.82f) t.px *= r.w * 0.82f / UI_TextWidth(t, tag);
	UI_TextBox(r, t, HA_CENTER, VA_MIDDLE, tag);
}

// Kit: shirt over pants, as a small two-tone pill.
static void Draw_Kit(float x, float cy, const qwl_clan_t *c)
{
	UI_NineSliceTint(Rect(x, cy - 5, 22, 10), 5, "rr-white", QwSwatch(c->topcolor, 255), 1.0f);
	UI_NineSliceTint(Rect(x + 11, cy - 5, 11, 10), 5, "rr-white", QwSwatch(c->bottomcolor, 255), 1.0f);
	UI_Fill(Rect(x + 11, cy - 5, 5, 10), QwSwatch(c->bottomcolor, 255));
}

static void Draw_ClanCard(qwl_rect_t r, int idx, const qwl_clan_t *c, qbool mine, int slot, float dt)
{
	qbool hot = slot >= 0 && UI_Hover() == HIT_CLAN0 + slot;
	float k, x;
	qwl_rect_t tagr;
	int i;
	clan_hover_k[idx] = UI_Ease(clan_hover_k[idx], hot ? 1.0f : 0.0f, dt, 14.0f);
	k = clan_hover_k[idx];
	r.y -= 4 * k;

	UI_NineSlice(r, 12, "rr-surface-grad", 1.0f);
	UI_PicTint(r, "card-wash", QwSwatch(c->topcolor, 255), 0.18f + 0.22f * k);   // card-shaped: no corners poke out
	if (mine) UI_NineSlice(r, 12, "rim-accent", 0.55f);
	if (k > 0.01f) UI_NineSliceTint(r, 12, "rim-white", QwBright(c->topcolor, 255), 0.7f * k);

	tagr = Rect(r.x + 18, r.y + 18, 54, 54);
	Draw_ClanTag(tagr, c, 0.4f + 0.6f * k);
	x = tagr.x + tagr.w + 14;
	{
		qwl_text_t nm = TS(F_DISPLAY, 21, 0.01f, COL_WHITE);
		float w = UI_TextWidth(nm, c->name);
		UI_TextFit(x, r.y + 26, nm, r.x + r.w - 18 - x - 60, c->name);
		w = min(w, r.x + r.w - 18 - x - 60) + 8;
		w += Draw_Flag(x + w, r.y + 26 + UI_CapHeight(nm) / 2, c->country) + 6;
		if (mine) {
			qwl_text_t y = TLabel(7, COL_WHITE);
			float yw = UI_TextWidth(y, "YOURS") + 10;
			UI_NineSlice(Rect(x + w, r.y + 26 + UI_CapHeight(nm) / 2 - 7, yw, 14), 3, "rr-accent", 1.0f);
			UI_TextBox(Rect(x + w, r.y + 26 + UI_CapHeight(nm) / 2 - 7, yw, 14), y, HA_CENTER, VA_MIDDLE, "YOURS");
		}
		Draw_Kit(x, r.y + 56, c);
		UI_TextAt(x + 30, r.y + 52, TS(F_BODY, 11, 0.04f, COL_FG_DIM), QwPlain(c->team));
	}
	UI_Paragraph(r.x + 18, r.y + 92, TBody(11.5f, COL_FG_2), r.w - 36, 17, c->tagline[0] ? c->tagline : "No description yet.");
	// roster faces, captain first
	for (i = 0; i < min(4, c->brief_count); i++) {
		float cx = r.x + 18 + (i % 2) * (r.w - 36) / 2, cy = r.y + 150 + (i / 2) * 36;
		qwl_text_t n = TS(F_DISPLAY, 13.5f, 0.01f, COL_FG);
		UI_Avatar(Rect(cx, cy, 28, 28), c->brief[i].avatar, 1.0f);
		if (c->brief[i].online) UI_Circle(cx + 24, cy + 24, 4, COL_WIN);
		UI_TextFit(cx + 36, i == 0 ? cy + 4 : cy + 10, n, (r.w - 36) / 2 - 44, c->brief[i].username);
		if (i == 0) {
			qwl_text_t cp = TLabel(7, COL_ACCENT);
			cp.track = 0.25f;
			UI_TextAt(cx + 36, cy + 19, cp, "CAPTAIN");
		}
	}
	UI_Fill(Rect(r.x + 12, r.y + r.h - 34, r.w - 24, 1), QWL_RGB(0xffffff, 14));
	{
		qwl_text_t f = TS(F_BODY, 11, 0.02f, COL_FG_DIM), o = TS(F_BODY, 11, 0.02f, COL_WIN);
		UI_TextBox(Rect(r.x + 18, r.y + r.h - 34, 0, 34), f, HA_LEFT, VA_MIDDLE, va("%d players", c->member_count));
		if (c->online_count) {
			const char *ot = va("%d online", c->online_count);
			UI_TextBox(Rect(r.x, r.y + r.h - 34, r.w - 18, 34), o, HA_RIGHT, VA_MIDDLE, ot);
			UI_Circle(r.x + r.w - 18 - UI_TextWidth(o, ot) - 8, r.y + r.h - 17, 3, COL_WIN);
		}
	}
	if (slot >= 0) {
		clan_hit[slot] = idx;
		clan_hit_tag[slot] = ROffset(tagr, qwl_ui.ox, qwl_ui.oy);
		UI_Region(HIT_CLAN0 + slot, r);
	}
}

static void Draw_ClanDirectory(float dt)
{
	float w = min(CW - 2 * max(48.0f, CW * 0.05f), 1500.0f), x0 = (CW - w) / 2, top = BAR_H + 30, e, old;
	qwl_me_t me = QWL_API_Me();
	qwl_clans_t *L = &clan_list_cache;
	int i, mine = -1, slot = 0;
	float lt = ClanClock(clan_list_t0);

	QWL_API_Clans(ClanModeId(), L);
	for (i = 0; i < L->count; i++) if (mine < 0 && ClanHasMe(&L->clans[i], me.username)) mine = i;

	// header
	e = HeaderIn(0, 0, 0.6f); old = PushAlpha(e);
	{
		qwl_text_t k = TLabel(9, COL_ACCENT), t = THead(42, COL_WHITE), b = TBody(13, COL_FG_2);
		k.track = 0.45f; t.track = 0.01f;
		UI_TextAt(x0 + 30 * (1 - e), top, k, "COMMUNITY");
		UI_TextAt(x0 + 30 * (1 - e), top + 20, t, "CLANS");
		UI_TextAt(x0 + 30 * (1 - e), top + 20 + UI_CapHeight(t) + 16, b, "Assemble a roster, claim a team tag, and sign up for tournaments as a clan.");
	}
	{
		static const char *labels[3] = { "CLANS", "PLAYERS", "ONLINE" };
		int vals[3];
		float sx = x0 + w;
		vals[0] = L->total_clans; vals[1] = L->total_members; vals[2] = L->total_online;
		for (i = 2; i >= 0; i--) {
			qwl_text_t v = THead(30, i == 2 && vals[2] ? COL_WIN : COL_WHITE), l = TLabel(8, COL_FG_DIM);
			const char *vs = va("%d", (int)(vals[i] * e));
			float cw = max(UI_TextWidth(v, va("%d", vals[i])), UI_TextWidth(l, labels[i])) + 36;
			l.track = 0.3f;
			sx -= cw;
			UI_TextBox(Rect(sx, top + 10, cw, 0), v, HA_CENTER, VA_TOP, vs);
			UI_TextBox(Rect(sx, top + 10 + UI_CapHeight(v) + 10, cw, 0), l, HA_CENTER, VA_TOP, labels[i]);
			if (i) UI_Fill(Rect(sx, top + 6, 1, 52), QWL_RGB(0xffffff, 22));
		}
	}
	PopAlpha(old);

	// 4ON4 / 2ON2
	e = HeaderIn(1, 0.06f, 0.6f); old = PushAlpha(e);
	{
		static const char *modes[2] = { "4ON4", "2ON2" };
		qwl_rect_t bar = Rect(x0, top + 96, w, 34);
		qwl_text_t t = THead(15, COL_FG_DIM);
		float x = bar.x, tx = 0, tw = 0;
		t.track = 0.08f;
		for (i = 0; i < 2; i++) {
			float mw = UI_TextWidth(t, modes[i]);
			t.color = i == clan_mode ? COL_WHITE : UI_Hover() == HIT_CMODE0 + i ? COL_FG : COL_FG_DIM;
			UI_TextBox(Rect(x, bar.y, mw, bar.h - 4), t, HA_LEFT, VA_MIDDLE, modes[i]);
			UI_Region(HIT_CMODE0 + i, Rect(x - 12, bar.y, mw + 24, bar.h));
			if (i == clan_mode) { tx = x; tw = mw; }
			x += mw + 34;
		}
		if (ctab_x < 0) { ctab_x = tx; ctab_w = tw; }
		ctab_x = UI_Ease(ctab_x, tx, dt, 16.0f);
		ctab_w = UI_Ease(ctab_w, tw, dt, 16.0f);
		UI_Pic(Rect(bar.x, bar.y + bar.h - 1, bar.w, 1), "line-fade", 0.5f);
		UI_Pic(Rect(ctab_x + ctab_w / 2 - 50, bar.y + bar.h - 14, 100, 20), "glow-line", 0.9f);
		UI_Fill(Rect(ctab_x, bar.y + bar.h - 3, ctab_w, 3), COL_ACCENT);
	}
	PopAlpha(old);

	// sidebar: your clan, regions
	{
		qwl_rect_t side = Rect(x0, top + 154, 300, 0);
		float y = side.y;
		e = HeaderIn(2, 0.06f, 0.6f); old = PushAlpha(e);
		if (mine >= 0) {
			const qwl_clan_t *c = &L->clans[mine];
			qwl_rect_t box = Rect(side.x, y, side.w, 120 + 26 * min(4, c->brief_count) + 56);
			qwl_text_t k = TLabel(8, COL_FG_DIM), nm = TS(F_DISPLAY, 20, 0.01f, COL_WHITE);
			k.track = 0.3f;
			UI_NineSlice(box, 14, "rr-surface-grad", 1.0f);
			UI_TextAt(box.x + 18, box.y + 18, k, va("YOUR %s CLAN", UI_Upper(ClanModeId())));
			Draw_ClanTag(Rect(box.x + 18, box.y + 38, 48, 48), c, 0.6f);
			clan_mine_tag = Rect(box.x + 18 + qwl_ui.ox, box.y + 38 + qwl_ui.oy, 48, 48);
			UI_TextFit(box.x + 78, box.y + 46, nm, box.w - 96, c->name);
			Draw_Kit(box.x + 78, box.y + 74, c);
			UI_TextAt(box.x + 108, box.y + 70, TS(F_BODY, 11, 0.04f, COL_FG_DIM), QwPlain(c->team));
			UI_TextAt(box.x + 18, box.y + 106, k, va("ROSTER  -  %d", c->member_count));
			for (i = 0; i < min(4, c->brief_count); i++) {
				float ry = box.y + 124 + i * 26;
				UI_Avatar(Rect(box.x + 18, ry, 20, 20), c->brief[i].avatar, 1.0f);
				if (c->brief[i].online) UI_Circle(box.x + 35, ry + 17, 3, COL_WIN);
				UI_TextAt(box.x + 46, ry + 6, TS(F_BODY, 12, 0.01f, COL_FG), c->brief[i].username);
			}
			UI_Button(HIT_CMINE, Rect(box.x + 18, box.y + box.h - 52, box.w - 36, 36), BTN_PRIMARY, "OPEN CLAN", 0.15f);
			y += box.h + 18;
		}
		{
			qwl_rect_t box = Rect(side.x, y, side.w, 56 + 34 * (L->country_count + 1));
			qwl_text_t k = TLabel(9, COL_FG_DIM);
			k.track = 0.3f;
			UI_NineSlice(box, 14, "rr-surface-grad", 1.0f);
			UI_TextAt(box.x + 18, box.y + 20, k, "REGION");
			for (i = -1; i < L->country_count; i++) {
				qwl_rect_t row = Rect(box.x + 12, box.y + 44 + (i + 1) * 34, box.w - 24, 30);
				const char *cc = i < 0 ? "" : L->country[i];
				qbool sel = !strcasecmp(clan_region, cc), hot = UI_Hover() == HIT_CREGION0 + i + 1;
				qwl_text_t n = TBody(12.5f, sel ? COL_WHITE : COL_FG_2), cnt = TBody(11.5f, sel ? COL_ACCENT_HOT : COL_FG_DIM);
				if (sel || hot) UI_NineSlice(row, 8, sel ? "rr-surface-3" : "rr-surface-2", sel ? 0.9f : 0.7f);
				if (i >= 0) Draw_Flag(row.x + 10, row.y + row.h / 2, cc);
				UI_TextBox(Rect(row.x + (i >= 0 ? 36 : 10), row.y, 0, row.h), n, HA_LEFT, VA_MIDDLE, i < 0 ? "All regions" : CountryName(cc));
				UI_TextBox(Rect(row.x, row.y, row.w - 10, row.h), cnt, HA_RIGHT, VA_MIDDLE, va("%d", i < 0 ? L->count : L->country_n[i]));
				if (i + 1 < 17) UI_Region(HIT_CREGION0 + i + 1, row);
			}
		}
		PopAlpha(old);
	}

	// the grid (scrolls under the tabs)
	{
		float gx = x0 + 324, gw = w - 324, gy0 = top + 154, cw, ch = 252, gap = 16, h;
		int cols = 3, n = 0;
		cw = (gw - gap * (cols - 1)) / cols;
		clan_scroll_to = bound(0, clan_scroll_to, clan_scroll_max);
		clan_scroll = UI_Ease(clan_scroll, clan_scroll_to, dt, 14.0f);
		UI_ClipBegin(Rect(gx - 12, gy0 - 8, gw + 24, CH - 37 - (gy0 - 8)));
		if (L->state != QWL_LADDER_READY) {
			for (i = 0; i < 6; i++) {
				qwl_rect_t r = Rect(gx + (i % cols) * (cw + gap), gy0 + (i / cols) * (ch + gap), cw, ch);
				UI_NineSlice(r, 12, "rr-surface-grad", 0.5f * (1 - i / 8.0f));
			}
		}
		for (i = 0; i < L->count; i++) {
			const qwl_clan_t *c = &L->clans[i];
			qwl_rect_t r;
			float ce, o2;
			if (clan_region[0] && strcasecmp(c->country, clan_region)) continue;
			r = Rect(gx + (n % cols) * (cw + gap), gy0 - clan_scroll + (n / cols) * (ch + gap), cw, ch);
			n++;
			if (r.y + r.h < gy0 - 8 || r.y > CH - 37) continue;
			ce = EaseOutQuint(Clamp01((min(lt, PageClock()) - 0.05f - 0.04f * min(n, 12)) / 0.55f));
			o2 = PushAlpha(ce);
			qwl_ui.inert = r.y < gy0 - 8 || r.y + r.h > CH - 37;
			Draw_ClanCard(ROffset(r, 0, 26 * (1 - ce)), i, c, i == mine, slot < CLAN_HITS ? slot++ : -1, dt);
			qwl_ui.inert = false;
			PopAlpha(o2);
		}
		UI_ClipEnd();
		h = ((n + cols - 1) / cols) * (ch + gap);
		clan_scroll_max = max(0.0f, h - (CH - 37 - gy0) + 20);
		if (clan_scroll_max > 0) UI_Pic(Rect(gx - 12, CH - 37 - 48, gw + 24, 48), "shade-bottom", 0.85f);
		if (L->state == QWL_LADDER_READY && !n) {
			qwl_text_t t = TLabel(10, COL_FG_DIM);
			t.track = 0.3f;
			UI_TextBox(Rect(gx, gy0 + 60, gw, 0), t, HA_CENTER, VA_TOP, "NO CLANS HERE YET");
		}
	}
}

static void Draw_ClanPage(float dt)
{
	float w = min(CW - 2 * max(48.0f, CW * 0.05f), 1500.0f), x0 = (CW - w) / 2, top = BAR_H + 30 - clan_scroll;
	float t = ClanClock(clan_open_t0), fly = EaseInOutCubic(Clamp01(t / 0.55f)), e, old;
	qwl_clan_detail_t D;
	const qwl_clan_t *c;
	qwl_rect_t hero = Rect(x0, top + 46, w, 236), emb;   // emblem 150 + 2 x 43: snug, no dead floor
	int i, n;

	QWL_API_ClanDetail(clan_open.mode, clan_open.slug, &D);
	c = D.state == QWL_LADDER_READY ? &D.clan : &clan_open;
	n = D.state == QWL_LADDER_READY ? D.member_count : 0;

	clan_scroll_to = bound(0, clan_scroll_to, clan_scroll_max);
	clan_scroll = UI_Ease(clan_scroll, clan_scroll_to, dt, 14.0f);

	// back
	e = EaseOutQuint(Clamp01((t - 0.2f) / 0.5f)); old = PushAlpha(e);
	{
	}
	PopAlpha(old);

	// hero: wipes open from the emblem outward
	{
		float wipe = EaseOutQuint(Clamp01((t - 0.25f) / 0.7f));
		qwl_rect_t hr = Rect(hero.x, hero.y, hero.w * (0.18f + 0.82f * wipe), hero.h);
		old = PushAlpha(min(1.0f, wipe * 1.6f));
		UI_NineSlice(hr, 16, "rr-surface-grad", 1.0f);
		// the clan's own banner: abstract layers baked white with the hero's
		// rounded corners, tinted in its shirt / pants colours (tools/qwl_assets.py
		// "clan art"); the light breathes and the streaks drift
		UI_ClipBegin(hr);
		UI_PicTint(hero, "hero-glow", QwBright(c->topcolor, 255), 0.65f + 0.12f * (float)sin(curtime * 1.1));
		UI_PicTint(hero, "hero-grid", QwBright(c->bottomcolor, 255), 0.30f);
		UI_PicTint(hero, "hero-shards", QwBright(c->topcolor, 255), 0.55f);
		UI_PicTint(ROffset(hero, 22 * (float)sin(curtime * 0.23), 0), "hero-streaks", QwBright(c->bottomcolor, 255), 0.75f);
		{
			// the tag, huge and faint, behind the stats
			qwl_text_t wm = THead(hero.h * 1.15f, QwBright(c->topcolor, 255));
			float old_wm = PushAlpha(0.07f);
			wm.track = -0.02f;
			UI_TextBox(Rect(hero.x + hero.w * 0.44f, hero.y, hero.w * 0.5f, hero.h), wm, HA_CENTER, VA_MIDDLE, QwPlain(c->team[0] ? c->team : c->name));
			PopAlpha(old_wm);
		}
		UI_ClipEnd();
		UI_NineSliceTint(hr, 16, "rim-white", QwBright(c->topcolor, 255), 0.25f);
		PopAlpha(old);
	}

	// the emblem flies from the card that was clicked
	{
		qwl_rect_t to = Rect(hero.x + 40, hero.y + 40, 150, 150);
		emb = Rect(clan_from.x + (to.x - clan_from.x) * fly, clan_from.y + (to.y - clan_from.y) * fly,
		           clan_from.w + (to.w - clan_from.w) * fly, clan_from.h + (to.h - clan_from.h) * fly);
		if (clan_from.w <= 0) emb = to;
		Draw_ClanTag(emb, c, 0.5f + 0.5f * fly);
	}

	// name, meta, info
	e = EaseOutQuint(Clamp01((t - 0.45f) / 0.6f)); old = PushAlpha(e);
	{
		float x = hero.x + 220 + 30 * (1 - e), y = hero.y + 52;
		qwl_text_t nm = THead(58, COL_WHITE), k = TLabel(9, QwBright(c->topcolor, 255));
		k.track = 0.4f; nm.track = 0.0f;
		UI_TextAt(x, y - 22, k, va("%s CLAN", UI_Upper(c->mode)));
		UI_TextFit(x, y, nm, hero.w - 220 - 330, c->name);
		y += UI_CapHeight(nm) + 22;
		{
			qwl_text_t tg = TS(F_BODY, 12, 0.04f, COL_FG_2), cn = TLabel(9, COL_FG_2);
			const char *tag = QwPlain(c->team);
			float tw = UI_TextWidth(tg, tag) + 18, xx = x;
			cn.track = 0.25f;
			UI_NineSlice(Rect(xx, y - 4, tw, 22), 5, "rr-surface-3", 0.9f);
			UI_TextBox(Rect(xx, y - 4, tw, 22), tg, HA_CENTER, VA_MIDDLE, tag);
			xx += tw + 14;
			xx += Draw_Flag(xx, y + 7, c->country) + 8;
			xx += UI_TextAt(xx, y + 3, cn, UI_Upper(CountryName(c->country))) + 18;
			Draw_Kit(xx, y + 7, c);
			UI_TextAt(xx + 30, y + 3, TLabel(8, COL_FG_DIM), "KIT");
		}
		y += 38;
		// at most three lines: the banner keeps its height, the rest is on the web
		UI_ClipBegin(Rect(x - 4, y - 6, hero.w - 220 - 330, 3 * 20 + 2));
		UI_Paragraph(x, y, TBody(13, COL_FG_2), hero.w - 220 - 360, 20,
		             D.state == QWL_LADDER_READY ? (D.info[0] ? D.info : "No description yet.") : c->tagline);
		UI_ClipEnd();
	}
	PopAlpha(old);

	// stats, right
	{
		int roster = D.state == QWL_LADDER_READY ? D.member_count : c->member_count, need = strcmp(c->mode, "2on2") ? 4 : 2;
		struct { const char *label, *value; color_t col; } st[4];
		char v0[16], v1[16], v2[24], v3[24], l3[24];   // own copies: va / FmtDate buffers rotate
		snprintf(v0, sizeof(v0), "%d", roster);
		snprintf(v1, sizeof(v1), "%d", c->online_count);
		strlcpy(v2, c->created_at ? FmtDate(c->created_at, "%b %Y") : "-", sizeof(v2));
		snprintf(v3, sizeof(v3), roster >= need ? "READY" : "%d / %d", roster, need);
		snprintf(l3, sizeof(l3), "%s LINEUP", UI_Upper(c->mode));
		st[0].label = "ROSTER";  st[0].value = v0; st[0].col = COL_WHITE;
		st[1].label = "ONLINE";  st[1].value = v1; st[1].col = c->online_count ? COL_WIN : COL_FG_DIM;
		st[2].label = "FOUNDED"; st[2].value = v2; st[2].col = COL_WHITE;
		st[3].label = l3;
		st[3].value = v3;
		st[3].col = roster >= need ? COL_ACCENT_HOT : COL_FG_DIM;
		// a 2 x 2 block of glass tiles, vertically centred in the banner
		{
			const float bw = 150, bh = 82, gap = 10;
			float bx = hero.x + hero.w - 26 - (2 * bw + gap), by = hero.y + (hero.h - (2 * bh + gap)) / 2;
			for (i = 0; i < 4; i++) {
				float se = EaseOutQuint(Clamp01((t - 0.55f - 0.07f * i) / 0.55f)), o2 = PushAlpha(se);
				qwl_rect_t cell = Rect(bx + (i % 2) * (bw + gap), by + (i / 2) * (bh + gap) + 12 * (1 - se), bw, bh);
				qwl_text_t v = THead(26, st[i].col), l = TLabel(8, COL_FG_DIM);
				l.track = 0.3f;
				UI_NineSlice(cell, 10, "rr-ink", 0.62f);
				UI_NineSliceTint(cell, 10, "rim-white", QwBright(c->topcolor, 255), 0.16f);
				UI_Fill(Rect(cell.x + 14, cell.y + 14, 3, 14), i == 3 ? st[3].col : QwBright(c->topcolor, 255));
				UI_TextAt(cell.x + 24, cell.y + 14, v, st[i].value);
				UI_TextAt(cell.x + 16, cell.y + bh - 22, l, st[i].label);
				PopAlpha(o2);
			}
		}
	}

	// tabs
	{
		static const char *tabs[] = { "ROSTER", "SKINS", "SCHEDULED GAMES", "PAST GAMES", "ACHIEVEMENTS" };
		float tx = x0, ty = hero.y + hero.h + 26;
		qwl_text_t tt = TS(F_DISPLAY, 15, 0.04f, COL_FG_DIM);
		e = EaseOutQuint(Clamp01((t - 0.7f) / 0.5f)); old = PushAlpha(e);
		tt.upper = true;
		for (i = 0; i < 5; i++) {
			float tw = UI_TextWidth(tt, tabs[i]);
			tt.color = i == 0 ? COL_WHITE : UI_Hover() == HIT_CTAB0 + i ? COL_FG : COL_FG_DIM;
			UI_TextBox(Rect(tx, ty, tw, 30), tt, HA_LEFT, VA_MIDDLE, tabs[i]);
			if (i == 0) UI_Fill(Rect(tx, ty + 32, tw, 3), COL_ACCENT);
			else UI_Region(HIT_CTAB0 + i, Rect(tx - 8, ty - 4, tw + 16, 40));
			tx += tw + 26;
		}
		UI_Fill(Rect(x0, ty + 35, w, 1), QWL_RGB(0xffffff, 18));
		PopAlpha(old);
	}

	// roster: dealt in as the members' own cards
	{
		float cw = 200, ch = cw * 4 / 3, gap = 22, ry = hero.y + hero.h + 90;
		int cols = max(1, (int)((w + gap) / (cw + gap)));
		cw = min(cw, (w - gap * (cols - 1)) / cols);
		if (D.state != QWL_LADDER_READY) {
			for (i = 0; i < min(4, clan_open.member_count ? clan_open.member_count : 4); i++) {
				qwl_rect_t r = Rect(x0 + i * (cw + gap), ry, cw, ch);
				UI_NineSlice(r, cw * 16 / 300, "rr-surface-grad", 0.5f);
			}
		}
		for (i = 0; i < n; i++) {
			const qwl_member_t *m = &D.members[i];
			float de = EaseOutQuint(Clamp01((t - 0.8f - 0.1f * i) / 0.65f)), o2;
			qwl_rect_t card = Rect(x0 + (i % cols) * (cw + gap), ry + (i / cols) * (ch + 100) + 70 * (1 - de), cw, ch);
			qwl_rect_t plate = Rect(card.x, card.y + card.h + 10, cw, 62);
			qbool cap = m->user_id == D.captain_id, hot = UI_Hover() == HIT_CMEMBER0 + i;
			qwl_card_t pc;
			if (de <= 0.001f) continue;
			o2 = PushAlpha(de);
			pc.name = m->username; pc.avatar = m->avatar; pc.cover = m->cover; pc.frame = m->frame; pc.online = m->online;
			UI_PicTint(RCentered(Rect(card.x, card.y + card.h * 0.6f, card.w, card.h), card.w * 2, card.h * 1.3f), "bloom-white",
			           QwBright(c->topcolor, 255), 0.12f + (hot ? 0.12f : 0));
			UI_ProfileCard(card, &pc);
			if (hot) UI_NineSliceTint(card, cw * 16 / 300, "rim-white", QwBright(c->topcolor, 255), 0.7f);
			UI_NineSlice(plate, 10, hot ? "rr-surface-row-hot" : "rr-surface-grad", 1.0f);
			{
				qwl_text_t role = TLabel(7.5f, cap ? COL_GOLD : COL_FG_2), st = TS(F_BODY, 11, 0.02f, m->online ? COL_WIN : COL_FG_DIM);
				qwl_text_t jd = TLabel(7, COL_FG_DIM);
				float rw;
				role.track = jd.track = 0.25f;
				rw = UI_TextWidth(role, cap ? "CAPTAIN" : "MEMBER") + 14;
				UI_NineSlice(Rect(plate.x + 12, plate.y + 12, rw, 18), 4, cap ? "rr-r-legendary" : "rr-surface-3", cap ? 0.25f : 0.9f);
				UI_TextBox(Rect(plate.x + 12, plate.y + 12, rw, 18), role, HA_CENTER, VA_MIDDLE, cap ? "CAPTAIN" : "MEMBER");
				if (m->online) UI_Circle(plate.x + 12 + rw + 12, plate.y + 21, 3, COL_WIN);
				UI_TextAt(plate.x + 12 + rw + (m->online ? 20 : 10), plate.y + 16, st, m->online ? "Online" : "Offline");
				Draw_Flag(plate.x + plate.w - 30, plate.y + 21, m->country);
				UI_TextAt(plate.x + 12, plate.y + 42, jd, m->joined_at ? va("JOINED %s", FmtDate(m->joined_at, "%b %Y")) : "");
			}
			strlcpy(clan_member_hit[i], m->username, sizeof(clan_member_hit[i]));
			Seed_Player(m->username, m->avatar, m->cover, m->frame);
			UI_Region(HIT_CMEMBER0 + i, Rect(card.x, card.y, card.w, plate.y + plate.h - card.y));
			PopAlpha(o2);
		}
		{
			int rows = max(1, (n + cols - 1) / cols);
			float bottom = ry + rows * (ch + 100) + clan_scroll;
			clan_scroll_max = max(0.0f, bottom + 20 - (CH - 37));
			if (clan_scroll_max > 0) UI_Pic(Rect(0, CH - 37 - 48, CW, 48), "shade-bottom", 0.85f);
		}
	}
}

static void Draw_Clans(float dt)
{
	if (clan_view) Draw_ClanPage(dt);
	else Draw_ClanDirectory(dt);
}

// ---------------------------------------------------------------------------
// drawing — REPLAY: the controls over a clip / map replay (qwl_clip.c)
//
// The demo plays under the screen; the screen is its controls: a title up
// top, and along the foot a scrubbable timeline, play / pause, skips, the
// speed, and whose eyes we watch through. They fade out while it plays and
// the pointer rests, and come back on any move. The end holds the last frame
// and offers it again.

static double rp_input_t = 0;     // last pointer move / key: the controls show
static float  rp_vis = 1;         // their eased opacity
static float  rp_last_mx = -1, rp_last_my = -1;
static qbool  rp_hidden = false;  // H: the viewer hid them
static qbool  rp_pick = false;    // the player list is open
static float  rp_scrub = -1;      // seconds under the pointer on the timeline (-1 = not over it)
static qwl_rect_t rp_track;       // where the timeline was drawn (clicks map onto it)
static const float rp_speeds[] = { 0.25f, 0.5f, 1, 2, 4 };

static double rp_hidden_t = -10;  // when they were hidden (the show tab is bright a while after)

static void Replay_Wake(void) { rp_input_t = curtime; }

static void Replay_Hide(qbool hide)
{
	rp_hidden = hide;
	rp_pick = false;
	rp_hidden_t = curtime;
	Replay_Wake();
	S_LocalSound("misc/menu1.wav");
}

// A keycap: a little raised key with its label, the caption after it.
static float Draw_Keycap(float x, float cy, const char *key, const char *caption, float a)
{
	qwl_text_t kt = TLabel(8, COL_WHITE), ct = TLabel(7.5f, COL_FG_DIM);
	float kw = max(20.0f, UI_TextWidth(kt, key) + 12), cw;
	qwl_rect_t k = Rect(x, cy - 10, kw, 20);
	float o = PushAlpha(a);
	kt.track = 0.1f; ct.track = 0.25f;
	UI_NineSliceTint(ROffset(k, 0, 2), 5, "rr-white", RGBA_TO_COLOR(4, 4, 6, 255), 0.9f);      // the key's side
	UI_NineSliceTint(k, 5, "rr-white", RGBA_TO_COLOR(40, 40, 50, 255), 1.0f);
	UI_NineSliceTint(k, 5, "rim-white", COL_WHITE, 0.16f);
	UI_TextBox(k, kt, HA_CENTER, VA_MIDDLE, key);
	cw = caption ? UI_TextAt(x + kw + 7, cy - UI_CapHeight(ct) / 2, ct, caption) : 0;
	PopAlpha(o);
	return kw + (caption ? 7 + cw : 0);
}

static int Replay_Players(int *slots)
{
	int i, n = 0;
	for (i = 0; i < MAX_CLIENTS; i++) if (cl.players[i].name[0] && !cl.players[i].spectator) slots[n++] = i;
	return n;
}

static void Replay_Cycle(int dir)
{
	int slots[MAX_CLIENTS], n = Replay_Players(slots), cur = QWL_Clip_Following(), i, k = 0;
	if (!n) return;
	for (i = 0; i < n; i++) if (slots[i] == cur) k = i;
	QWL_Clip_Follow(slots[(k + dir + n) % n]);
	S_LocalSound("misc/menu1.wav");
}

static void Replay_SpeedStep(int dir)
{
	qwl_clip_play_t ps = QWL_Clip_Status();
	int i, k = 2;
	float cur = ps.speed > 0 ? ps.speed : 1;
	for (i = 0; i < 5; i++) if (fabs(rp_speeds[i] - cur) < 0.01f) k = i;
	QWL_Clip_SetSpeed(rp_speeds[bound(0, k + dir, 4)]);
}

static void Replay_Leave(void)
{
	extern qbool sb_showscores;
	sb_showscores = false;
	rp_pick = false;
	QWL_Clip_Cancel();
	S_LocalSound("misc/menu3.wav");
}

static void Replay_Toggle(void)
{
	qwl_clip_play_t ps = QWL_Clip_Status();
	static float resume = 1;
	if (ps.speed > 0 && !ps.ended) { resume = ps.speed; QWL_Clip_SetSpeed(0); }
	else QWL_Clip_SetSpeed(ps.ended ? 1 : resume);
}

// Keys over a replay. True when used.
static qbool Replay_Key(int key)
{
	qwl_clip_play_t ps = QWL_Clip_Status();
	Replay_Wake();
	switch (key) {
		case K_ESCAPE:
			if (rp_pick) rp_pick = false;
			else Replay_Leave();
			return true;
		case K_SPACE: Replay_Cycle(keydown[K_SHIFT] ? -1 : 1); return true;   // the next player's eyes (pause is the play button)
		case K_LEFTARROW: case 'j':  QWL_Clip_Seek(ps.clip_time - (key == 'j' ? 10 : 5)); return true;
		case K_RIGHTARROW: case 'l': QWL_Clip_Seek(ps.clip_time + (key == 'l' ? 10 : 5)); return true;
		case K_UPARROW: Replay_SpeedStep(1); return true;
		case K_DOWNARROW: Replay_SpeedStep(-1); return true;
		case K_TAB: return true;   // held: the scoreboard (Draw_Replay)
		case 'r': QWL_Clip_Seek(0); if (ps.speed == 0) QWL_Clip_SetSpeed(1); return true;
		case 'h': Replay_Hide(!rp_hidden); return true;
		case K_HOME: QWL_Clip_Seek(0); return true;
		default:
			if (key >= '1' && key <= '8') {
				int slots[MAX_CLIENTS], n = Replay_Players(slots);
				if (key - '1' < n) QWL_Clip_Follow(slots[key - '1']);
				return true;
			}
			return false;
	}
}

// A round control: disc on hover, the icon in the middle.
static void Draw_RpButton(int id, float cx, float cy, float r, const char *icon, qbool big)
{
	float k = UI_HoverK(id);
	if (big) {
		UI_Pic(Rect(cx - r * 2.4f, cy - r * 1.6f, r * 4.8f, r * 3.2f), "glow-accent", 0.25f + 0.3f * k);
		UI_Circle(cx, cy, r * (1 + 0.06f * k), COL_ACCENT);
	}
	else UI_Circle(cx, cy, r, RGBA_TO_COLOR(255, 255, 255, (int)(18 + 30 * k)));
	UI_PicTint(Rect(cx - r * 0.5f, cy - r * 0.5f, r, r), icon, big || k > 0.5f ? COL_WHITE : COL_FG, 1.0f);
	UI_Region(id, Rect(cx - r - 4, cy - r - 4, 2 * r + 8, 2 * r + 8));
}

// A replay button: tinted white glass (dark, or the accent), so the gamma
// compensation can shade it like everything else over a replay.
static void Draw_RpPill(int id, qwl_rect_t r, const char *label, qbool primary)
{
	float k = UI_HoverK(id);
	qwl_text_t t = TLabel(r.h * 0.3f, COL_WHITE);
	t.track = 0.2f;
	UI_NineSliceTint(r, r.h * 0.25f, "rr-white", primary ? (k > 0.5f ? COL_ACCENT_HOT : COL_ACCENT) : RGBA_TO_COLOR(34 + (int)(18 * k), 34 + (int)(18 * k), 42 + (int)(20 * k), 255), 0.95f);
	if (!primary) UI_NineSliceTint(r, r.h * 0.25f, "rim-white", COL_WHITE, 0.10f + 0.12f * k);
	UI_TextBox(r, t, HA_CENTER, VA_MIDDLE, label);
	UI_Region(id, r);
}

static void Draw_Replay(float dt)
{
	qwl_clip_play_t ps = QWL_Clip_Status();
	float len = ps.length > 0 ? ps.length : (float)max(1, ps.clip.end_s - ps.clip.start_s);
	float t = bound(0.0f, ps.clip_time, len);
	qbool loading = ps.state == QWL_CLIP_STARTING || !ps.live || !cls.demoplayback || cls.state < ca_active;
	qbool idle = ps.speed > 0 && !ps.ended && !rp_pick && curtime - rp_input_t > 2.6 && rp_scrub < 0;
	float v, x0 = 40, x1 = CW - 40, by = CH - 64;
	int i;

	rp_vis = UI_Ease(rp_vis, (rp_hidden || (idle && !loading)) ? 0.0f : 1.0f, dt, idle ? 4.0f : 14.0f);
	v = rp_vis;
	// TAB held shows the scoreboard, as in a game
	{
		extern qbool sb_showscores;
		sb_showscores = keydown[K_TAB] && !loading;
	}
	// the game keeps the player's own look under the controls; the controls'
	// colours are pre-darkened for it instead (loading: nothing to see, neutral)
	QWL_Host_SetReplayNeutral(loading ? 1 : 0);
	{
		extern cvar_t v_gamma, v_contrast;
		UI_SetGammaComp(loading ? 0 : bound(0.3f, v_gamma.value, 3), loading ? 1 : bound(1, v_contrast.value, 3));
	}

	// loading: a quiet card over whatever the engine shows while the demo opens
	if (loading) {
		qwl_rect_t c = RCentered(Rect(0, 0, CW, CH), 380, 120);
		UI_Fill(Rect(0, 0, CW, CH), RGBA_TO_COLOR(4, 4, 6, 235));
		UI_NineSlice(c, 14, "rr-surface-grad", 1.0f);
		UI_NineSlice(c, 14, "rim-accent", 0.5f);
		{
			qwl_text_t k = TLabel(9, COL_ACCENT);
			float u = (float)fmod(curtime * 0.8, 1.0);
			qwl_rect_t bar = Rect(c.x + 28, c.y + 84, c.w - 56, 4);
			k.track = 0.35f;
			UI_TextAt(c.x + 28, c.y + 24, k, cls.demoseeking ? "SEEKING" : "LOADING REPLAY");
			UI_TextFit(c.x + 28, c.y + 44, THead(18, COL_WHITE), c.w - 56, UI_Upper(ps.clip.title));
			UI_NineSlice(bar, 2, "rr-bg", 1.0f);
			UI_ClipBegin(bar);
			UI_NineSlice(Rect(bar.x - bar.w * 0.3f + u * bar.w * 1.3f, bar.y, bar.w * 0.3f, bar.h), 2, "rr-accent", 1.0f);
			UI_ClipEnd();
		}
		return;
	}

	// even hidden, a hairline of progress along the very foot
	UI_Fill(Rect(0, CH - 2, CW, 2), RGBA_TO_COLOR(255, 255, 255, (int)(26 * (1 - v))));
	UI_Fill(Rect(0, CH - 2, CW * t / len, 2), RGBA_TO_COLOR(255, 59, 31, (int)(200 * (1 - v))));
	// hidden by the viewer: a tab at the foot says how to bring them back —
	// bright for a moment after hiding or a move, then a quiet ghost
	if (rp_hidden) {
		qwl_text_t tt = TLabel(8.5f, COL_WHITE);
		float k = UI_HoverK(HIT_RP_SHOW), fresh = (float)max(0.0, 1 - (curtime - max(rp_hidden_t, rp_input_t) - 2.5) / 0.8);
		float a = (1 - v) * max(0.3f + 0.7f * Clamp01(fresh), k), w, x;
		qwl_rect_t tab;
		tt.track = 0.3f;
		w = 18 + 14 + UI_TextWidth(tt, "CONTROLS") + 12 + 22 + 12;
		tab = Rect(CW / 2 - w / 2, CH - 46 + 4 * (1 - a), w, 32);
		{
			float o = PushAlpha(a);
			UI_PicTint(Rect(tab.x - 30, tab.y - 18, tab.w + 60, tab.h + 36), "glow-white", COL_ACCENT, 0.18f * k);
			UI_NineSliceTint(tab, 16, "rr-white", RGBA_TO_COLOR(10, 10, 13, 255), 0.88f);
			UI_NineSliceTint(tab, 16, "rim-white", k > 0.5f ? COL_ACCENT : RGBA_TO_COLOR(70, 70, 84, 255), 0.9f);
			x = tab.x + 14;
			UI_PicTint(Rect(x, tab.y + 9 - 2 * k, 14, 14), "icon-chevron-up", COL_WHITE, 1.0f);
			PopAlpha(o);
		}
		x += 20;
		{
			float o = PushAlpha(a);
			UI_TextAt(x, tab.y + 16 - UI_CapHeight(tt) / 2, tt, "CONTROLS");
			PopAlpha(o);
		}
		x += UI_TextWidth(tt, "CONTROLS") + 12;
		Draw_Keycap(x, tab.y + 15, "H", NULL, a);
		UI_Region(HIT_RP_SHOW, tab);
		return;
	}
	if (v < 0.01f) return;
	{
		float old = PushAlpha(v);

		// ---- top: what this is
		UI_Pic(Rect(0, 0, CW, 110), "shade-top", 0.9f);
		{
			float x = x0, y = 26;
			{
				qwl_text_t bt = TLabel(9, COL_WHITE);
				float bw;
				bt.track = 0.2f;
				bw = UI_TextWidth(bt, "REPLAY") + 30;
				UI_NineSliceTint(Rect(x, y, bw, 20), 5, "rr-white", COL_ACCENT, 1.0f);
				UI_TextBox(Rect(x + 12, y, bw - 12, 20), bt, HA_CENTER, VA_MIDDLE, "REPLAY");
				x += bw + 12;
			}
			UI_Circle(x0 + 9, y + 10, 3, RGBA_TO_COLOR(255, 59, 31, (int)(140 + 115 * sin(curtime * 5))));
			UI_TextFit(x, y + 2, THead(17, COL_WHITE), CW * 0.5f, UI_Upper(ps.clip.title));
			UI_TextAt(x0, y + 32, TBody(11, COL_FG_DIM), va("%s  -  %s", ClipModeLabel(ps.clip.mode), UI_Upper(ps.clip.map)));
		}
		UI_Pic(Rect(x1 - 22, 28, 22, 22), "logo-mark", 0.9f);

		// ---- foot: shade, timeline, and the controls on a dark glass dock
		UI_Pic(Rect(0, CH - 190, CW, 190), "shade-bottom", 1.0f);
		UI_NineSliceTint(Rect(x0 - 18, by - 30, x1 - x0 + 36, 60), 14, "rr-white", RGBA_TO_COLOR(8, 8, 10, 255), 0.78f);
		UI_NineSliceTint(Rect(x0 - 18, by - 30, x1 - x0 + 36, 60), 14, "rim-white", RGBA_TO_COLOR(58, 58, 69, 255), 1.0f);
		{
			// the timeline: hover thickens it and shows the time under the pointer
			qbool hot = UI_Hover() == HIT_RP_TRACK, held = hot && keydown[K_MOUSE1];
			float th = hot ? 6 : 4, ty = by - 40, fill = t / len;
			qwl_rect_t tr = Rect(x0, ty - th / 2, x1 - x0, th);
			rp_track = Rect(x0, ty - 12, x1 - x0, 24);
			UI_Region(HIT_RP_TRACK, rp_track);
			rp_scrub = hot ? bound(0.0f, (qwl_ui.mx - x0) / (x1 - x0), 1.0f) * len : -1;
			UI_Fill(tr, RGBA_TO_COLOR(255, 255, 255, 40));
			if (rp_scrub >= 0) UI_Fill(Rect(x0, tr.y, (x1 - x0) * rp_scrub / len, th), RGBA_TO_COLOR(255, 255, 255, 50));
			UI_Fill(Rect(x0, tr.y, (x1 - x0) * fill, th), COL_ACCENT);
			UI_PicTint(Rect(x0 + (x1 - x0) * fill - 60, ty - 14, 120, 28), "glow-white", COL_ACCENT, 0.5f);
			UI_Circle(x0 + (x1 - x0) * fill, ty, hot || held ? 8 : 6, COL_WHITE);
			UI_Circle(x0 + (x1 - x0) * fill, ty, hot || held ? 4 : 3, COL_ACCENT);
			if (rp_scrub >= 0) {
				const char *s = FmtClock(rp_scrub);
				qwl_text_t tt = TS(F_DISPLAY, 11, 0.02f, COL_WHITE);
				float w = UI_TextWidth(tt, s) + 16, sx = bound(x0, x0 + (x1 - x0) * rp_scrub / len - w / 2, x1 - w);
				UI_NineSliceTint(Rect(sx, ty - 36, w, 20), 5, "rr-white", RGBA_TO_COLOR(8, 8, 10, 255), 0.9f);
				UI_NineSliceTint(Rect(sx, ty - 36, w, 20), 5, "rim-white", RGBA_TO_COLOR(58, 58, 69, 255), 1.0f);
				UI_TextBox(Rect(sx, ty - 36, w, 20), tt, HA_CENTER, VA_MIDDLE, s);
			}
		}

		// left: skip back, play / pause, skip forward, the clock
		{
			float cy = by, x;
			Draw_RpButton(HIT_RP_BACK, x0 + 16, cy, 16, "icon-skip-back", false);
			Draw_RpButton(HIT_RP_PLAY, x0 + 62, cy, 22, ps.ended ? "icon-restart" : ps.speed > 0 ? "icon-pause" : "icon-play", true);
			Draw_RpButton(HIT_RP_FWD, x0 + 108, cy, 16, "icon-skip-fwd", false);
			x = x0 + 142;
			{
				qwl_text_t a = TS(F_DISPLAY, 15, 0.02f, COL_WHITE), b = TS(F_DISPLAY, 15, 0.02f, COL_FG_DIM);
				x += UI_TextAt(x, cy - UI_CapHeight(a) / 2, a, FmtClock(t));
				UI_TextAt(x + 6, cy - UI_CapHeight(b) / 2, b, va("/ %s", FmtClock(len)));
			}
		}

		// centre: whose eyes — the name between chevrons; it opens the list
		{
			int slots[MAX_CLIENTS], n = Replay_Players(slots), cur = QWL_Clip_Following();
			const char *who = cur >= 0 && cl.players[cur].name[0] ? cl.players[cur].name : ps.clip.perspective;
			qwl_text_t k = TLabel(7.5f, COL_FG_DIM), nt = THead(16, UI_Hover() == HIT_RP_POV ? COL_ACCENT_HOT : COL_WHITE);
			float cx = CW / 2, w = max(170.0f, UI_TextWidth(nt, UI_Upper(who)) + 70);
			qwl_rect_t box = Rect(cx - w / 2, by - 20, w, 40);
			k.track = 0.35f;
			UI_NineSliceTint(box, 20, "rr-white", RGBA_TO_COLOR(8, 8, 10, 255), 0.7f);
			UI_NineSliceTint(box, 20, "rim-white", rp_pick || UI_Hover() == HIT_RP_POV ? COL_ACCENT : RGBA_TO_COLOR(58, 58, 69, 255), 1.0f);
			UI_Region(HIT_RP_POV, box);
			UI_ChevronButton(HIT_RP_PREV, Rect(box.x + 6, box.y + 8, 24, 24), -1);
			UI_ChevronButton(HIT_RP_NEXT, Rect(box.x + box.w - 30, box.y + 8, 24, 24), 1);
			UI_TextBox(Rect(box.x, box.y + 7, box.w, 0), k, HA_CENTER, VA_TOP, "WATCHING");
			UI_TextBox(Rect(box.x + 30, box.y + 18, box.w - 60, 0), nt, HA_CENTER, VA_TOP, UI_Upper(QwPlain(who)));
			// the list: every player, their team's colour, the one watched marked
			if (rp_pick && n) {
				float lw = 240, lh = n * 30 + 16;
				qwl_rect_t lst = Rect(cx - lw / 2, box.y - 10 - lh, lw, lh);
				UI_NineSliceTint(lst, 10, "rr-white", RGBA_TO_COLOR(8, 8, 10, 255), 0.95f);
				UI_NineSliceTint(lst, 10, "rim-white", RGBA_TO_COLOR(58, 58, 69, 255), 1.0f);
				UI_Region(HIT_MODAL, lst);
				for (i = 0; i < n; i++) {
					player_info_t *pl = &cl.players[slots[i]];
					qwl_rect_t row = Rect(lst.x + 8, lst.y + 8 + i * 30, lst.w - 16, 30);
					qbool on = slots[i] == cur, hot = UI_Hover() == HIT_RP_PLAYER0 + i;
					if (hot || on) UI_NineSliceTint(row, 6, "rr-white", on ? RGBA_TO_COLOR(44, 18, 16, 255) : RGBA_TO_COLOR(29, 29, 36, 255), 1.0f);
					UI_Fill(Rect(row.x + 10, row.y + 9, 4, 12), QwBright(pl->topcolor, 255));
					UI_TextAt(row.x + 24, row.y + 15 - UI_CapHeight(TBody(12, 0)) / 2, TBody(12, on ? COL_ACCENT_HOT : COL_WHITE), QwPlain(pl->name));
					UI_TextBox(Rect(row.x, row.y, row.w - 10, row.h), TS(F_DISPLAY, 12, 0.02f, COL_FG_DIM), HA_RIGHT, VA_MIDDLE, va("%d", pl->frags));
					UI_Region(HIT_RP_PLAYER0 + i, row);
				}
			}
		}

		// right: speed, leave
		{
			qwl_text_t st = TLabel(9, COL_FG_DIM);
			float x = x1 - 132 - 14, bw = 40, sx;
			int k;
			Draw_RpPill(HIT_RP_LEAVE, Rect(x1 - 132, by - 17, 132, 34), "LEAVE REPLAY", false);
			// hide: a round chevron-down, its key shown on hover
			Draw_RpButton(HIT_RP_HIDE, x - 16, by, 16, "icon-chevron-down", false);
			if (UI_Hover() == HIT_RP_HIDE) {
				qwl_text_t ht = TLabel(7.5f, COL_WHITE);
				ht.track = 0.25f;
				UI_NineSliceTint(Rect(x - 76, by - 54, 120, 24), 6, "rr-white", RGBA_TO_COLOR(10, 10, 13, 255), 0.92f);
				UI_TextAt(x - 68, by - 42 - UI_CapHeight(ht) / 2, ht, "HIDE CONTROLS");
				Draw_Keycap(x + 14, by - 42, "H", NULL, 1);
			}
			x -= 32 + 14;
			sx = x - 5 * bw - 8;
			UI_NineSliceTint(Rect(sx, by - 17, 5 * bw + 8, 34), 8, "rr-white", RGBA_TO_COLOR(8, 8, 10, 255), 0.7f);
			UI_NineSliceTint(Rect(sx, by - 17, 5 * bw + 8, 34), 8, "rim-white", RGBA_TO_COLOR(58, 58, 69, 255), 1.0f);
			st.track = 0.05f;
			for (k = 0; k < 5; k++) {
				qwl_rect_t b = Rect(sx + 4 + k * bw, by - 13, bw, 26);
				qbool on = ps.speed > 0 && fabs(ps.speed - rp_speeds[k]) < 0.01f;
				const char *lab = k == 0 ? ".25X" : k == 1 ? ".5X" : k == 2 ? "1X" : k == 3 ? "2X" : "4X";
				if (on) UI_NineSliceTint(b, 6, "rr-white", RGBA_TO_COLOR(44, 18, 16, 255), 1.0f);
				st.color = on ? COL_ACCENT_HOT : UI_Hover() == HIT_RP_SPEED0 + k ? COL_WHITE : COL_FG_DIM;
				UI_TextBox(b, st, HA_CENTER, VA_MIDDLE, lab);
				UI_Region(HIT_RP_SPEED0 + k, b);
			}
		}

		// the keys, as keycaps under it all
		{
			static const char *keys[6][2] = { { "SPACE", "NEXT PLAYER" }, { "TAB", "SCORES" }, { "< >", "SEEK" }, { "^ v", "SPEED" }, { "H", "HIDE" }, { "ESC", "LEAVE" } };
			float total = 0, kx;
			int i2;
			qwl_text_t kt = TLabel(8, 0), ct = TLabel(7.5f, 0);
			kt.track = 0.1f; ct.track = 0.25f;
			for (i2 = 0; i2 < 6; i2++) total += max(20.0f, UI_TextWidth(kt, keys[i2][0]) + 12) + 7 + UI_TextWidth(ct, keys[i2][1]) + (i2 < 5 ? 22 : 0);
			kx = CW / 2 - total / 2;
			for (i2 = 0; i2 < 6; i2++) kx += Draw_Keycap(kx, CH - 16, keys[i2][0], keys[i2][1], 0.75f) + 22;
		}

		// the end: hold the frame, offer it again
		if (ps.ended) {
			qwl_rect_t c = RCentered(Rect(0, 0, CW, CH - 120), 360, 150);
			qwl_text_t k = TLabel(9, COL_ACCENT);
			k.track = 0.4f;
			UI_Pic(Rect(c.x - 120, c.y - 80, c.w + 240, c.h + 160), "glow-accent", 0.18f);
			UI_NineSliceTint(c, 14, "rr-white", RGBA_TO_COLOR(8, 8, 10, 255), 0.9f);
			UI_NineSliceTint(c, 14, "rim-white", COL_ACCENT, 0.55f);
			UI_TextBox(Rect(c.x, c.y + 26, c.w, 0), k, HA_CENTER, VA_TOP, "END OF REPLAY");
			UI_TextBox(Rect(c.x + 20, c.y + 46, c.w - 40, 0), THead(18, COL_WHITE), HA_CENTER, VA_TOP, UI_Upper(ps.clip.title));
			Draw_RpPill(HIT_RP_AGAIN, Rect(c.x + 24, c.y + c.h - 54, 150, 36), "WATCH AGAIN", true);
			Draw_RpPill(HIT_RP_LEAVE, Rect(c.x + c.w - 24 - 150, c.y + c.h - 54, 150, 36), "LEAVE", false);
		}
		PopAlpha(old);
	}
}

static void Replay_Activate(int id)
{
	qwl_clip_play_t ps = QWL_Clip_Status();
	Replay_Wake();
	if (id == HIT_RP_PLAY) { if (ps.ended) { QWL_Clip_Seek(0); QWL_Clip_SetSpeed(1); } else Replay_Toggle(); }
	else if (id == HIT_RP_BACK) QWL_Clip_Seek(ps.clip_time - 10);
	else if (id == HIT_RP_FWD) QWL_Clip_Seek(ps.clip_time + 10);
	else if (id == HIT_RP_TRACK) { if (rp_scrub >= 0) QWL_Clip_Seek(rp_scrub); }
	else if (id == HIT_RP_POV) rp_pick = !rp_pick;
	else if (id == HIT_RP_PREV) Replay_Cycle(-1);
	else if (id == HIT_RP_NEXT) Replay_Cycle(1);
	else if (id >= HIT_RP_PLAYER0 && id <= HIT_RP_PLAYER_LAST) {
		int slots[MAX_CLIENTS], n = Replay_Players(slots);
		if (id - HIT_RP_PLAYER0 < n) QWL_Clip_Follow(slots[id - HIT_RP_PLAYER0]);
		rp_pick = false;
	}
	else if (id >= HIT_RP_SPEED0 && id <= HIT_RP_SPEED4) QWL_Clip_SetSpeed(rp_speeds[id - HIT_RP_SPEED0]);
	else if (id == HIT_RP_AGAIN) { QWL_Clip_Seek(0); QWL_Clip_SetSpeed(1); }
	else if (id == HIT_RP_LEAVE) Replay_Leave();
	else if (id == HIT_RP_HIDE) Replay_Hide(true);
	else if (id == HIT_RP_SHOW) Replay_Hide(false);
	if (id != HIT_RP_POV && id != HIT_MODAL && !(id >= HIT_RP_PLAYER0 && id <= HIT_RP_PLAYER_LAST)) rp_pick = false;
}

// ---------------------------------------------------------------------------
// drawing — TOURNAMENTS (frontend /tournaments, /tournaments/<slug>/...)
//
// The list: the live (else the next) tournament on the banner the marine
// breaks out of, then every tournament as an art card, upcoming & live or
// completed, by region. A tournament: the banner with its countdown, and
// Information (phase, overview, map pool, divisions, rules; what's scheduled,
// what was just played), Standings, Fixtures by round, the Playoffs bracket
// to its champion, and the Teams.

static int    tour_view = 0;              // 0 the list, 1 a tournament
static char   tour_slug[64];
static int    tour_tab = 0;               // INFORMATION STANDINGS FIXTURES PLAYOFFS TEAMS
static int    tour_list_tab = 0;          // 0 upcoming & live, 1 completed
static int    tour_region = 0;            // 0 all, then eu na oce sa
static int    tour_div = 0;               // division index on standings / fixtures / playoffs
static double tour_t0 = -10, tour_tab_t0 = -10;
static float  tour_scroll = 0, tour_scroll_to = 0, tour_scroll_max = 0;
static float  ttab_x = -1, ttab_w = 0, tlt_x = -1, tlt_w = 0;
static char   tour_card_slug[QWL_TOURN_MAX][64];
static int    tour_fix_match[QWL_TFIX_MAX];
static char   tour_names[64][40];
static int    tour_name_n;
static const char *tour_regions[5] = { "", "eu", "na", "oce", "sa" };
static const char *tour_region_labels[5] = { "ALL REGIONS", "EUROPE", "NORTH AMERICA", "OCEANIA", "SOUTH AMERICA" };
static const char *tour_tab_names[5] = { "INFORMATION", "STANDINGS", "FIXTURES", "PLAYOFFS", "TEAMS" };
static int    tour_view_prev = 0;         // the view being wiped away
static double tour_switch_t0 = -10;       // when list <-> tournament last changed

// Each event's own light: a hue picked from its slug, so no two read alike
// (ember, frost, venom, royal, gold, crimson) — the key art is lit in it.
static const unsigned tour_hues[6] = { 0xff4a26, 0x3ba9ff, 0x37d67a, 0xa855f7, 0xf5b21a, 0xe0245e };
static color_t TourHue(const char *slug, int a)
{
	unsigned h = 5381;
	while (*slug) h = h * 33 + (unsigned char)*slug++;
	return QWL_RGB(tour_hues[h % 6], a);
}

// A clan's crest: a heater shield in its shirt colour, its pants colour laid
// over it in one of four heraldic patterns (picked by its name), a gloss, a
// gilt rim, the tag across it.
static void Draw_Crest(qwl_rect_t r, const char *name, const char *tag, int top, int bottom, float glow)
{
	unsigned h = 7;
	const char *n;
	qwl_text_t t;
	char tg[8];
	int i, k = 0;
	for (n = name; *n; n++) h = h * 31 + (unsigned char)*n;
	if (glow > 0) UI_PicTint(RInset(r, -r.w * 0.5f), "glow-white", QwBright(top, 255), glow);
	UI_Pic(RInset(r, -r.w * 0.06f), "crest/shadow", 1.0f);
	UI_PicTint(r, "crest/shield", QwSwatch(top, 255), 1.0f);
	UI_PicTint(r, va("crest/pat%u", h % 4), QwBright(bottom, 255), 0.75f);
	UI_PicTint(r, "crest/gloss", COL_WHITE, 0.22f);
	UI_PicTint(r, "crest/rim", RGBA_TO_COLOR(0xf2, 0xc8, 0x7a, 255), 0.95f);
	// the tag: the clan's own (colour codes stripped), else its initials
	tag = QwPlain(tag && tag[0] ? tag : name);
	for (i = 0; tag[i] && k < 4; i++) if (isalnum((unsigned char)tag[i])) tg[k++] = toupper((unsigned char)tag[i]);
	tg[k] = '\0';
	t = TS(F_DISPLAY, r.h * (k > 3 ? 0.2f : 0.26f), 0.02f, COL_WHITE);
	UI_TextBox(Rect(r.x, r.y + r.h * 0.13f + 1, r.w, r.h * 0.6f), TS(F_DISPLAY, t.px, 0.02f, RGBA_TO_COLOR(0, 0, 0, 160)), HA_CENTER, VA_MIDDLE, tg);
	UI_TextBox(Rect(r.x, r.y + r.h * 0.13f, r.w, r.h * 0.6f), t, HA_CENTER, VA_MIDDLE, tg);
}

// A name split for a lockup: everything but the last two words small above,
// the last two large ("QWLEAGUE" / "SEASON 2"); `num` gets a trailing number.
static void TourLockup(const char *name, char *l1, char *l2, char *num, size_t n)
{
	const char *w[12];
	int nw = 0, i, cut;
	char buf[96], *tok;
	strlcpy(buf, UI_Upper(name), sizeof(buf));
	for (tok = strtok(buf, " "); tok && nw < 12; tok = strtok(NULL, " ")) w[nw++] = tok;
	l1[0] = l2[0] = num[0] = '\0';
	cut = nw >= 3 ? nw - 2 : nw == 2 ? 1 : 0;
	for (i = 0; i < nw; i++) {
		char *dst = i < cut ? l1 : l2;
		if (dst[0]) strlcat(dst, " ", n);
		strlcat(dst, w[i], n);
	}
	if (nw && isdigit((unsigned char)w[nw - 1][0])) snprintf(num, n, "%02d", atoi(w[nw - 1]));
}

static float TourIn(int i, float step, float dur)
{
	float t = (qwl_page_time.value >= 0 || qwl_autoshot.integer) ? PageClock()
	        : (float)min(min(curtime - tour_t0, curtime - tour_tab_t0), (double)PageClock());
	return EaseOutQuint(Clamp01((t - i * step) / dur));
}

// The page's frame (stage, header, spotlight, tab bars): enters with the page
// or the tournament, never again on a tab change — only content does that.
static float HeadIn(int i, float step, float dur)
{
	float t = (qwl_page_time.value >= 0 || qwl_autoshot.integer) ? PageClock() : (float)min(curtime - tour_t0, (double)PageClock());
	return EaseOutQuint(Clamp01((t - i * step) / dur));
}

static void Tour_Open(const char *slug)
{
	tour_view_prev = tour_view;
	tour_switch_t0 = curtime;
	strlcpy(tour_slug, slug, sizeof(tour_slug));
	tour_view = 1;
	tour_tab = 0;
	tour_div = 0;
	tour_t0 = tour_tab_t0 = curtime;
	tour_scroll = tour_scroll_to = 0;
	S_LocalSound("misc/menu1.wav");
}

static void Tour_Back(void)
{
	tour_view_prev = tour_view;
	tour_switch_t0 = curtime;
	tour_view = 0;
	tour_t0 = tour_tab_t0 = curtime;
	tour_scroll = tour_scroll_to = 0;
	S_LocalSound("misc/menu1.wav");
}

static void Tour_Tab(int t)
{
	if (t == tour_tab) return;
	tour_tab = t;
	tour_tab_t0 = curtime;
	tour_scroll = tour_scroll_to = 0;
	S_LocalSound("misc/menu1.wav");
}

static const char *RegionName(const char *r)
{
	int i;
	for (i = 1; i < 5; i++) if (!strcmp(r, tour_regions[i])) return tour_region_labels[i];
	return UI_Upper(r);
}

// The status as a pill: SIGNUP OPEN green, IN PROGRESS accent (live dot), COMPLETED grey.
static float Draw_TourStatus(float x, float y, float h, const char *status)
{
	qbool live = !strcmp(status, "active"), signup = !strcmp(status, "signup"), done = !strcmp(status, "completed");
	const char *lab = live ? "IN PROGRESS" : signup ? "SIGNUP OPEN" : done ? "COMPLETED" : UI_Upper(status);
	color_t c = live ? COL_WIN : signup ? COL_GOLD : COL_FG_DIM;
	qwl_text_t t = TLabel(h * 0.42f, c);
	float w;
	t.track = 0.25f;
	w = UI_TextWidth(t, lab) + h * 1.6f;
	UI_NineSlice(Rect(x, y, w, h), h / 2, "rr-ink", 0.75f);
	UI_NineSliceTint(Rect(x, y, w, h), h / 2, "rim-white", c, 0.45f);
	UI_Circle(x + h * 0.55f, y + h / 2, h * 0.14f, live ? RGBA_TO_COLOR(52, 217, 119, (int)(150 + 105 * sin(curtime * 4))) : c);
	UI_TextBox(Rect(x + h * 0.9f, y, w - h * 0.9f, h), t, HA_LEFT, VA_MIDDLE, lab);
	return w;
}

// A clan's tag tile in its colours (the clans page's), or a player's portrait.
static void Draw_TSideTile(qwl_rect_t r, const qwl_tside_t *s)
{
	if (s->username[0] && !s->team[0]) { UI_Portrait(r, s->avatar, NULL, QWL_RGB(0x3a3c46, 255), 0); return; }
	Draw_Crest(Rect(r.x + r.w * 0.06f, r.y, r.w * 0.88f, r.h), s->name, s->team, s->topcolor, s->bottomcolor, 0);
}

static int TourName(const char *who)
{
	int n = tour_name_n;
	tour_name_n = (tour_name_n + 1) % 64;
	strlcpy(tour_names[n], who, sizeof(tour_names[0]));
	return n;
}

// ---- the banner ---------------------------------------------------------------

// The banner: art (the marine breaks out above the frame), and over its
// darkened left the tournament: kind and status, its name, four figures.
// Big countdown tiles: DD HH MM SS, each on dark glass, a label under it.
static void Draw_CountTiles(float cx, float y, double when, float tw, float th)
{
	static int last[2][4] = { { -1, -1, -1, -1 }, { -1, -1, -1, -1 } }, prev[2][4];
	static double changed[2][4];
	double left = when - (double)time(NULL);
	int v[4], i, set = tw > WP(70) ? 0 : 1;   // the stage's and the head's tiles roll apart
	static const char *labs[4] = { "DAYS", "HOURS", "MINUTES", "SECONDS" };
	float gap = tw * 0.16f, x = cx - (4 * tw + 3 * gap) / 2;
	if (left < 0) left = 0;
	v[0] = (int)(left / 86400); left -= v[0] * 86400.0;
	v[1] = (int)(left / 3600); left -= v[1] * 3600.0;
	v[2] = (int)(left / 60); v[3] = (int)left - v[2] * 60;
	for (i = 0; i < 4; i++) {
		qwl_rect_t t = Rect(x + i * (tw + gap), y, tw, th), face = Rect(t.x, t.y + th * 0.06f, t.w, t.h * 0.7f);
		qwl_text_t d = TS(F_DISPLAY, th * 0.5f, 0.02f, i == 3 ? COL_ACCENT_HOT : COL_WHITE), l = TLabel(th * 0.12f, COL_FG_DIM);
		float u;
		if (v[i] != last[set][i]) { prev[set][i] = last[set][i] < 0 ? v[i] : last[set][i]; last[set][i] = v[i]; changed[set][i] = curtime; }
		u = EaseOutQuint(Clamp01((float)(curtime - changed[set][i]) / 0.35f));
		l.track = 0.3f;
		UI_NineSlice(t, th * 0.14f, "rr-ink", 0.78f);
		UI_NineSlice(t, th * 0.14f, i == 3 ? "rim-accent" : "rim-strong", i == 3 ? 0.6f : 1.0f);
		// the new figure rolls down into place, the old one rolls out below
		UI_ClipBegin(face);
		if (u < 1) UI_TextBox(ROffset(face, 0, face.h * u), d, HA_CENTER, VA_MIDDLE, va("%02d", prev[set][i]));
		UI_TextBox(ROffset(face, 0, -face.h * (1 - u)), d, HA_CENTER, VA_MIDDLE, va("%02d", v[i]));
		UI_ClipEnd();
		UI_Fill(Rect(t.x + th * 0.14f, t.y + t.h * 0.42f, t.w - th * 0.28f, 1), RGBA_TO_COLOR(0, 0, 0, 110));   // the flap's seam
		UI_TextBox(Rect(t.x, t.y + t.h - th * 0.27f, t.w, 0), l, HA_CENTER, VA_TOP, labs[i]);
		if (i < 3) UI_TextBox(Rect(t.x + t.w, t.y + th * 0.06f, gap, t.h * 0.7f), TS(F_DISPLAY, th * 0.34f, 0, COL_FG_FAINT), HA_CENTER, VA_MIDDLE, ":");
	}
}

// Embers drifting up through a rect (the stage's life).
static void Draw_StageEmbers(qwl_rect_t r, int n, float a)
{
	int i;
	for (i = 0; i < n; i++) {
		float u = (float)fmod(curtime * (0.05 + 0.04 * Hash01(i * 7)) + Hash01(i * 13), 1.0);
		float x = r.x + r.w * (0.25f + 0.5f * Hash01(i * 31)) + (float)sin(curtime * 0.7 + i) * 14, y = r.y + r.h * (1 - u);
		UI_Circle(x, y, 1.2f + 1.4f * Hash01(i * 5), RGBA_TO_COLOR(255, 110, 60, (int)(220 * a * sin(u * M_PI))));
	}
}

// The stage: the key art, the event's lockup in the middle (status, name, what
// it is), a countdown, the calls to act. Pressing anywhere opens it.
// The key art in a full-bleed band, lit in the event's hue: pushed in as it
// arrives, drifting against the pointer (parallax), melting into the page.
static void Draw_TourBand(float top, float h, const char *slug, float e, const char *pic)
{
	float px = (qwl_ui.mx >= 0 ? qwl_ui.mx / CW - 0.5f : 0) * -WP(26), py = (qwl_ui.my >= 0 ? qwl_ui.my / CH - 0.5f : 0) * -WP(10);
	// the colour key art when it's baked (tools/art), else the greyscale one lit
	// in the event's hue; covering the band at its own aspect, never stretched
	qbool color = UI_PicExists("tourn/stage-color");
	float aw = 1920, ah = color ? 860 : 760;
	float push = 1 + 0.07f * (1 - e), sc = max(CW / aw, h / ah) * 1.06f * push, bw = aw * sc, bh = ah * sc;
	qwl_rect_t art = Rect(CW / 2 - bw / 2 + px - qwl_ui.ox, top + h / 2 - bh / 2 + py, bw, bh);
	color_t hue = TourHue(slug, 255);
	if (color) UI_Pic(art, "tourn/stage-color", e);
	else {
		UI_PicTint(art, pic, hue, 0.9f * e);
		UI_PicTint(art, pic, COL_WHITE, 0.10f * e);                               // a little of the art's own light
	}
	UI_PicTint(Rect(CW * 0.15f - qwl_ui.ox, top - h * 0.3f, CW * 0.7f, h * 1.2f), "glow-white", hue, 0.10f * e);
}

// The event's name as a lockup: the first words tracked small, the last two
// huge — stamped in (from a little larger, a flash as it lands), a giant
// faint numeral behind.
static float Draw_TourLockup(float x, float y, float w, const char *name, qbool center, float t, float big, const char *slug)
{
	char l1[64], l2[64], num[8];
	float stamp = EaseOutQuint(Clamp01((t - 0.25f) / 0.45f)), kick = Clamp01((t - 0.15f) / 0.4f);
	qwl_text_t a = TLabel(big * 0.3f, COL_FG_2), b = THead(big, COL_WHITE);   // fixed size: a new size rasterises a whole atlas
	qwl_halign_t ha = center ? HA_CENTER : HA_LEFT;
	color_t hue = TourHue(slug, 255);
	float cap;
	TourLockup(name, l1, l2, num, sizeof(l1));
	a.track = 0.55f;
	if (num[0]) {
		qwl_text_t nt = THead(big * 3.2f, TourHue(slug, (int)(18 * stamp)));
		UI_TextBox(Rect(center ? x : x - big * 0.2f, y - big * 0.9f, w, 0), nt, center ? HA_CENTER : HA_LEFT, VA_TOP, num);
	}
	if (l1[0]) {
		float o = PushAlpha(kick);
		UI_TextBox(Rect(x, y, w, 0), a, ha, VA_TOP, l1);
		PopAlpha(o);
		y += UI_CapHeight(a) + big * 0.32f;
	}
	{
		float o = PushAlpha(stamp), flash = stamp > 0 && stamp < 1 ? (1 - stamp) : 0;
		cap = UI_CapHeight(THead(big, 0));
		UI_PicTint(Rect(center ? x + w / 2 - big * 6 : x - big, y - big * 0.8f, big * (center ? 12 : 9), cap + big * 1.6f), "glow-white", hue, 0.10f + 0.35f * flash);
		UI_TextBox(Rect(x, y - WP(14) * (1 - stamp), w, 0), b, ha, VA_TOP, l2);   // it settles down into place
		PopAlpha(o);
	}
	return y + cap;
}

static float Draw_TourHero(float x0, float y, float w, const qwl_tourn_t *T, int id, float e, qbool big)
{
	float h = WP(560), top = y - WP(26), cx = x0 + w / 2, ly, t = (float)min(curtime - tour_t0, (double)PageClock() + 1);
	qbool live = !strcmp(T->status, "active"), signup = !strcmp(T->status, "signup");
	color_t hue = TourHue(T->slug, 255);
	float old = PushAlpha(e);
	Draw_TourBand(top, h, T->slug, e, "tourn/stage-mono");
	UI_PicTint(Rect(cx - WP(110), top + h * 0.42f, WP(220), h * 0.5f), "relic-beam", hue, 0.35f + 0.15f * (float)sin(curtime * 1.6));
	Draw_StageEmbers(Rect(0, top, CW, h), 34, e);
	if (id) UI_Region(id, Rect(x0, top + WP(30), w, h - WP(60)));

	ly = top + WP(70);
	{
		qwl_text_t k = TLabel(WP(10), hue), sub = TLabel(WP(10), COL_FG_2);
		float sw;
		k.track = 0.6f; sub.track = 0.35f;
		UI_TextBox(Rect(x0, ly, w, 0), k, HA_CENTER, VA_TOP, live ? "LIVE NOW  -  QWLEAGUE PRESENTS" : signup ? "SIGNUP OPEN  -  QWLEAGUE PRESENTS" : "QWLEAGUE PRESENTS");
		ly += WP(40);
		ly = Draw_TourLockup(x0, ly, w, T->name, true, (float)min(curtime - tour_t0, (double)PageClock() + 1), WP(84), T->slug) + WP(28);
		UI_TextBox(Rect(x0, ly, w, 0), sub, HA_CENTER, VA_TOP,
		           va("%s   -   %s   -   %d TEAMS   -   BO%d / BO%d", UI_Upper(T->mode), RegionName(T->region), T->team_count, max(1, T->bestof_group), max(1, T->bestof_playoff)));
		ly += WP(30);
		sw = UI_TextWidth(TLabel(WP(9), 0), live ? "IN PROGRESS" : signup ? "SIGNUP OPEN" : "COMPLETED") + WP(22) * 1.6f;
		Draw_TourStatus(cx - sw / 2, ly, WP(22), T->status);
		ly += WP(44);
	}
	if (live || signup) {
		double when = live ? T->ends_at : (T->signup_closes_at > 0 ? T->signup_closes_at : T->starts_at);
		qwl_text_t k = TLabel(WP(8), COL_FG_DIM);
		float ce = EaseOutQuint(Clamp01((t - 0.5f) / 0.6f)), o = PushAlpha(ce);
		k.track = 0.45f;
		UI_TextBox(Rect(x0, ly, w, 0), k, HA_CENTER, VA_TOP, live ? "TOURNAMENT ENDS IN" : T->signup_closes_at > 0 ? "SIGNUP CLOSES IN" : "STARTS IN");
		Draw_CountTiles(cx, ly + WP(18) + WP(12) * (1 - ce), when, WP(82), WP(86));
		PopAlpha(o);
		ly += WP(18) + WP(86) + WP(28);
	}
	if (big && id) {
		float be = EaseOutQuint(Clamp01((t - 0.65f) / 0.6f)), o = PushAlpha(be);
		UI_Button(HIT_TO_FEAT, Rect(cx - WP(210), ly + WP(10) * (1 - be), WP(204), WP(46)), BTN_PRIMARY, "VIEW TOURNAMENT", 0);
		UI_Button(HIT_TO_FEATSTAND, Rect(cx + WP(6), ly + WP(10) * (1 - be), WP(204), WP(46)), BTN_MUTED, "STANDINGS", 0);
		PopAlpha(o);
	}
	PopAlpha(old);
	(void)big;
	return top + h;
}

// ---- the list -----------------------------------------------------------------

// An event as a poster: its key art lit in its hue, its numeral huge and faint,
// the lockup at the foot; it lifts and brightens under the pointer.
static void Draw_TourCard(qwl_rect_t r, const qwl_tourn_t *T, int slot, float e)
{
	int id = HIT_TO_CARD0 + slot;
	float k = UI_HoverK(id), old = PushAlpha(e);
	color_t hue = TourHue(T->slug, 255);
	char l1[64], l2[64], num[8];
	r = ROffset(r, 0, WP(16) * (1 - e) - WP(6) * k);
	strlcpy(tour_card_slug[slot], T->slug, sizeof(tour_card_slug[0]));
	TourLockup(T->name, l1, l2, num, sizeof(l1));
	UI_PicTint(Rect(r.x - r.w * 0.3f, r.y - r.h * 0.2f, r.w * 1.6f, r.h * 1.4f), "glow-white", hue, 0.05f + 0.14f * k);
	UI_NineSlice(r, WP(14), "rr-bg", 1.0f);
	UI_PicTint(r, "tourn/poster-mono", hue, 0.75f + 0.25f * k);
	UI_PicTint(r, "tourn/poster-mono", COL_WHITE, 0.06f);
	if (num[0]) UI_TextBox(Rect(r.x, r.y + WP(20), r.w, 0), THead(r.w * 0.62f, TourHue(T->slug, 26)), HA_CENTER, VA_TOP, num);
	UI_NineSlice(r, WP(14), "rim-strong", 1.0f - k);
	UI_NineSliceTint(r, WP(14), "rim-white", hue, 0.8f * k);
	UI_Region(id, r);
	Draw_TourStatus(r.x + WP(16), r.y + WP(16), WP(20), T->status);
	{
		float x = r.x + WP(20), y = r.y + r.h - WP(150);
		qwl_text_t a = TLabel(WP(8.5f), COL_FG_2), b = THead(WP(26), COL_WHITE), m = TLabel(WP(8), hue), d = TBody(WP(11), COL_FG_DIM);
		a.track = 0.4f; m.track = 0.3f;
		if (l1[0]) UI_TextFit(x, y, a, r.w - WP(40), l1);
		UI_TextFit(x, y + WP(18), b, r.w - WP(40), l2);
		UI_TextAt(x, y + WP(58), m, va("%s  -  %s", UI_Upper(T->mode), RegionName(T->region)));
		UI_TextAt(x, y + WP(78), d, va("%s - %s", FmtDate(T->starts_at, "%b %d"), FmtDate(T->ends_at, "%b %d, %Y")));
		UI_Fill(Rect(x, y + WP(102), r.w - WP(40), 1), QWL_RGB(0xffffff, 14));
		UI_TextAt(x, y + WP(116), TLabel(WP(8), COL_FG_2), va("%d TEAMS   -   %d DIV   -   BO%d", T->team_count, T->division_count, max(1, T->bestof_group)));
		UI_PicTint(Rect(r.x + r.w - WP(34) + WP(6) * k, y + WP(112), WP(14), WP(14)), "icon-chevron", k > 0.5f ? hue : COL_FG_DIM, 1.0f);
	}
	PopAlpha(old);
}

// The match to watch: the featured event's live fixture, else its next one —
// two crests facing off over the score (or VS).
static float Draw_TourSpotlight(float x0, float y, float w, const qwl_tourn_t *T, float e)
{
	static qwl_tfixes_t F;
	const qwl_tfix_t *f = NULL;
	int i;
	QWL_API_TFixtures(T->slug, &F);
	for (i = 0; i < F.count && !f; i++) if (!strcmp(F.items[i].status, "live")) f = &F.items[i];
	for (i = 0; i < F.count && !f; i++) if (!strcmp(F.items[i].status, "pending") && F.items[i].t1.name[0] && F.items[i].t2.name[0]) f = &F.items[i];
	if (!f) return y;
	{
		float h = WP(220), old = PushAlpha(e), cx = x0 + w / 2, cy = y + WP(112), slide = WP(60) * (1 - e);
		qbool live = !strcmp(f->status, "live");
		qwl_text_t k = TLabel(WP(9), live ? COL_WIN : TourHue(T->slug, 255)), nm = THead(WP(28), COL_WHITE), sub = TLabel(WP(8), COL_FG_DIM);
		k.track = 0.5f; sub.track = 0.3f;
		// the band: dark across the whole screen, each side lit in its clan's colour
		UI_Fill(Rect(-qwl_ui.ox, y, CW, h), RGBA_TO_COLOR(6, 6, 8, 200));
		UI_PicTint(Rect(-qwl_ui.ox - CW * 0.1f, y - h * 0.5f, CW * 0.55f, h * 2), "glow-white", QwBright(f->t1.topcolor, 255), 0.14f);
		UI_PicTint(Rect(CW * 0.55f - qwl_ui.ox, y - h * 0.5f, CW * 0.55f, h * 2), "glow-white", QwBright(f->t2.topcolor, 255), 0.14f);
		UI_Fill(Rect(-qwl_ui.ox, y, CW, 1), QWL_RGB(0xffffff, 16));
		UI_Fill(Rect(-qwl_ui.ox, y + h - 1, CW, 1), QWL_RGB(0xffffff, 16));
		if (live) UI_Circle(cx - UI_TextWidth(k, "LIVE NOW") / 2 - WP(12), y + WP(30), WP(4), RGBA_TO_COLOR(52, 217, 119, (int)(150 + 105 * sin(curtime * 4))));
		UI_TextBox(Rect(x0, y + WP(24), w, 0), k, HA_CENTER, VA_TOP, live ? "LIVE NOW" : "MATCH SPOTLIGHT");
		// the sides slide in from their edges
		Draw_Crest(Rect(cx - WP(250) - slide, cy - WP(54), WP(96), WP(108)), f->t1.name, f->t1.team, f->t1.topcolor, f->t1.bottomcolor, 0.22f);
		UI_TextBox(Rect(x0, cy - UI_CapHeight(nm) / 2, cx - WP(272) - x0 - slide, 0), nm, HA_RIGHT, VA_TOP, UI_Upper(f->t1.name));
		Draw_Crest(Rect(cx + WP(154) + slide, cy - WP(54), WP(96), WP(108)), f->t2.name, f->t2.team, f->t2.topcolor, f->t2.bottomcolor, 0.22f);
		UI_TextAt(cx + WP(272) + slide, cy - UI_CapHeight(nm) / 2, nm, UI_Upper(f->t2.name));
		if (live) {
			qwl_text_t sc = TS(F_DISPLAY, WP(52), 0.02f, COL_WHITE);
			UI_TextBox(Rect(cx - WP(110), cy - WP(34), WP(86), WP(68)), sc, HA_RIGHT, VA_MIDDLE, va("%d", f->t1_maps));
			UI_TextBox(Rect(cx - WP(24), cy - WP(34), WP(48), WP(68)), TS(F_DISPLAY, WP(30), 0, COL_FG_DIM), HA_CENTER, VA_MIDDLE, ":");
			UI_TextBox(Rect(cx + WP(24), cy - WP(34), WP(86), WP(68)), sc, HA_LEFT, VA_MIDDLE, va("%d", f->t2_maps));
		}
		else {
			float vs = EaseOutQuint(Clamp01((float)(curtime - tour_t0 - 0.6) / 0.5f));
			UI_PicTint(Rect(cx - WP(90), cy - WP(50), WP(180), WP(100)), "glow-white", TourHue(T->slug, 255), 0.2f * vs);
			UI_TextBox(Rect(cx - WP(80), cy - WP(34) - WP(12) * (1 - vs), WP(160), WP(68)), THead(WP(40), RGBA_TO_COLOR(255, 255, 255, (int)(255 * vs))), HA_CENTER, VA_MIDDLE, "VS");
		}
		UI_TextBox(Rect(x0, y + h - WP(34), w, 0), sub, HA_CENTER, VA_TOP,
		           va("ROUND %d%s", f->round, f->deadline > 0 && !live ? va("   -   PLAY BY %s", FmtDate(f->deadline, "%b %d")) : ""));
		PopAlpha(old);
		return y + h;
	}
}

static float Draw_TourList(float x0, float y, float w, float dt)
{
	static qwl_tourns_t L;
	const qwl_tourn_t *feat = NULL;
	int i, n = 0;
	QWL_API_Tournaments(&L);
	for (i = 0; i < L.count && !feat; i++) if (!strcmp(L.items[i].status, "active")) feat = &L.items[i];
	for (i = 0; i < L.count && !feat; i++) if (!strcmp(L.items[i].status, "signup")) feat = &L.items[i];
	if (L.state != QWL_LADDER_READY && !L.count) {
		qwl_text_t t = TLabel(WP(11), L.state == QWL_LADDER_FAILED ? COL_LOSS : COL_FG_DIM);
		t.track = 0.3f;
		UI_TextBox(Rect(x0, y + WP(120), w, 0), t, HA_CENTER, VA_TOP, L.state == QWL_LADDER_FAILED ? va("TOURNAMENTS UNAVAILABLE  -  %s", L.error) : "LOADING TOURNAMENTS...");
		return y + WP(200);
	}
	if (feat) {
		strlcpy(tour_card_slug[QWL_TOURN_MAX - 1], feat->slug, sizeof(tour_card_slug[0]));
		y = Draw_TourHero(x0, y, w, feat, HIT_TO_STAGE, HeadIn(0, 0, 0.8f), true);
		y = Draw_TourSpotlight(x0, y, w, feat, HeadIn(3, 0, 0.8f)) + WP(48);
	}

	// all events: tabs on the left, regions on the right
	{
		qwl_text_t tt = THead(WP(17), COL_FG_DIM);
		const char *labs[2] = { "UPCOMING & LIVE", "COMPLETED" };
		qwl_text_t kk = TLabel(WP(9), COL_ACCENT);
		kk.track = 0.5f;
		UI_TextAt(x0, y - WP(22), kk, "THE CIRCUIT");
		float x = x0, tx = 0, tw = 0, old = PushAlpha(HeadIn(3, 0, 0.6f));
		for (i = 0; i < 2; i++) {
			float lw = UI_TextWidth(tt, labs[i]);
			if (i == tour_list_tab) { tx = x; tw = lw; }
			tt.color = i == tour_list_tab ? COL_WHITE : UI_Hover() == HIT_TO_LTAB0 + i ? COL_FG : COL_FG_DIM;
			UI_TextAt(x, y + WP(6), tt, labs[i]);
			UI_Region(HIT_TO_LTAB0 + i, Rect(x - WP(8), y - WP(4), lw + WP(16), WP(36)));
			x += lw + WP(32);
		}
		if (tlt_x < 0) { tlt_x = tx; tlt_w = tw; }
		tlt_x = UI_Ease(tlt_x, tx, dt, 18.0f);
		tlt_w = UI_Ease(tlt_w, tw, dt, 18.0f);
		UI_Fill(Rect(x0, y + WP(37), w, 1), QWL_RGB(0xffffff, 14));
		UI_Fill(Rect(tlt_x, y + WP(35), tlt_w, WP(3)), COL_ACCENT);
		UI_PicTint(Rect(tlt_x - WP(20), y + WP(26), tlt_w + WP(40), WP(20)), "glow-line", COL_ACCENT, 0.6f);
		{
			qwl_text_t ct = TLabel(WP(8.5f), COL_FG_DIM);
			float rx = x0 + w;
			ct.track = 0.15f;
			for (i = 4; i >= 0; i--) {
				const char *lab = i ? UI_Upper(tour_regions[i]) : "ALL";
				float bw = UI_TextWidth(ct, lab) + WP(24);
				qbool sel = i == tour_region, hot = UI_Hover() == HIT_TO_REGION0 + i;
				qwl_rect_t b;
				rx -= bw;
				b = Rect(rx, y, bw, WP(28));
				ct.color = sel ? COL_ACCENT_HOT : hot ? COL_WHITE : COL_FG_DIM;
				UI_NineSlice(b, WP(14), sel ? "rr-accent-dim" : "rr-surface", sel ? 1.0f : 0.7f);
				UI_NineSlice(b, WP(14), sel ? "rim-accent" : "rim-strong", 0.9f);
				UI_TextBox(b, ct, HA_CENTER, VA_MIDDLE, lab);
				UI_Region(HIT_TO_REGION0 + i, b);
				rx -= WP(6);
			}
		}
		PopAlpha(old);
		y += WP(60);
	}
	{
		float gap = WP(18), cw = (w - 3 * gap) / 4, ch = cw * 760.0f / 600.0f;
		for (i = 0; i < L.count && n < QWL_TOURN_MAX - 1; i++) {
			const qwl_tourn_t *T = &L.items[i];
			qbool done = !strcmp(T->status, "completed");
			if (done != (tour_list_tab == 1)) continue;
			if (tour_region && strcmp(T->region, tour_regions[tour_region])) continue;
			Draw_TourCard(Rect(x0 + (n % 4) * (cw + gap), y + (n / 4) * (ch + gap), cw, ch), T, n, TourIn(4 + min(n, 8), 0.07f, 0.7f));
			n++;
		}
		if (!n) {
			UI_TextBox(Rect(x0, y + WP(40), w, 0), THead(WP(18), COL_FG_2), HA_CENTER, VA_TOP, tour_list_tab ? "NO COMPLETED TOURNAMENTS" : "NOTHING UPCOMING");
			UI_TextBox(Rect(x0, y + WP(70), w, 0), TBody(WP(12), COL_FG_DIM), HA_CENTER, VA_TOP, tour_region ? "Nothing in this region yet." : "New tournaments open for signup here.");
			y += WP(120);
		}
		else y += ((n + 3) / 4) * (ch + gap);
	}
	return y;
}

// ---- one tournament -------------------------------------------------------------

// A side of a fixture: tile and name, mirrored for the right-hand team.
static void Draw_TSide(float x, float cy, float maxw, const qwl_tside_t *s, qbool right, qbool won, float px)
{
	qwl_text_t t = TBody(px, won ? COL_WHITE : COL_FG_2);
	float tile = px * 1.9f, nw;
	const char *nm = s->name[0] ? s->name : "TBD";
	if (!s->name[0]) t.color = COL_FG_FAINT;
	nw = min(UI_TextWidth(t, nm), maxw - tile - px);
	if (right) {
		if (s->name[0]) Draw_TSideTile(Rect(x + maxw - tile, cy - tile / 2, tile, tile), s);
		UI_TextFit(x + maxw - tile - px * 0.8f - nw, cy - UI_CapHeight(t) / 2, t, nw + 1, nm);
	}
	else {
		if (s->name[0]) Draw_TSideTile(Rect(x, cy - tile / 2, tile, tile), s);
		UI_TextFit(x + tile + px * 0.8f, cy - UI_CapHeight(t) / 2, t, maxw - tile - px, nm);
	}
}

// Division chips (when there is more than one).
static float Draw_TDivChips(float x, float y, const qwl_tdetail_t *D)
{
	int i;
	qwl_text_t ct = TLabel(WP(9), COL_FG_DIM);
	if (D->div_count < 2) return y;
	ct.track = 0.2f;
	for (i = 0; i < D->div_count; i++) {
		const char *lab = UI_Upper(D->divs[i].name);
		float bw = UI_TextWidth(ct, lab) + WP(26);
		qbool sel = i == tour_div, hot = UI_Hover() == HIT_TO_DIV0 + i;
		qwl_rect_t b = Rect(x, y, bw, WP(30));
		ct.color = sel ? COL_ACCENT_HOT : hot ? COL_WHITE : COL_FG_DIM;
		UI_NineSlice(b, WP(8), sel ? "rr-accent-dim" : "rr-surface", sel ? 1.0f : 0.8f);
		UI_NineSlice(b, WP(8), sel ? "rim-accent" : "rim-strong", 0.9f);
		UI_TextBox(b, ct, HA_CENTER, VA_MIDDLE, lab);
		UI_Region(HIT_TO_DIV0 + i, b);
		x += bw + WP(8);
	}
	return y + WP(46);
}

static float Draw_TInfo(float x0, float y, float w, const qwl_tdetail_t *D, const qwl_tfixes_t *F)
{
	float lw = w - WP(340), rx = x0 + lw + WP(20), rw = WP(320), ly = y, ry = y;
	int i, played = 0, total = 0, rounds = 0;
	qbool live = !strcmp(D->t.status, "active"), done = !strcmp(D->t.status, "completed"), signup = !strcmp(D->t.status, "signup");
	for (i = 0; i < F->count; i++) {
		if (strcmp(F->items[i].stage, "group")) continue;
		total++;
		played += !strcmp(F->items[i].status, "finished");
		rounds = max(rounds, F->items[i].round);
	}

	// at a glance: the big numbers
	{
		struct { char v[24]; const char *l; } f[4];
		qwl_rect_t r = Rect(x0, ly, lw, WP(104));
		float e = TourIn(1, 0, 0.6f), old = PushAlpha(e);
		snprintf(f[0].v, 24, "%d", D->t.team_count); f[0].l = "TEAMS";
		snprintf(f[1].v, 24, "%d", D->div_count); f[1].l = D->div_count == 1 ? "DIVISION" : "DIVISIONS";
		snprintf(f[2].v, 24, "%d", D->map_count); f[2].l = "MAPS IN POOL";
		snprintf(f[3].v, 24, "%d/%d", played, total); f[3].l = "MATCHES PLAYED";
		UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
		UI_NineSlice(r, WP(12), "rim-border", 0.8f);
		for (i = 0; i < 4; i++) {
			qwl_rect_t c = RCol(RInsetXY(r, WP(24), WP(20)), 4, WP(16), i);
			qwl_text_t v = THead(WP(36), i == 3 && live ? COL_ACCENT_HOT : COL_WHITE), l = TLabel(WP(7.5f), COL_FG_DIM);
			l.track = 0.3f;
			if (i) UI_Fill(Rect(c.x - WP(8), c.y + WP(6), 1, c.h - WP(12)), QWL_RGB(0xffffff, 16));
			UI_TextAt(c.x + WP(8), c.y + WP(4), v, f[i].v);
			UI_TextAt(c.x + WP(8), c.y + WP(4) + UI_CapHeight(v) + WP(10), l, f[i].l);
		}
		PopAlpha(old);
		ly += r.h + WP(18);
		(void)done; (void)signup;
	}
	// overview
	{
		qwl_rect_t r = Rect(x0, ly, lw, WP(222));
		const char *ks[6] = { "REGION", "MODE", "STARTS", "ENDS", "TEAMS", "FORMAT" };
		char v[6][48];
		float e = TourIn(2, 0, 0.6f), old = PushAlpha(e);
		snprintf(v[0], 48, "%s", RegionName(D->t.region));
		snprintf(v[1], 48, "%s", UI_Upper(D->t.mode));
		snprintf(v[2], 48, "%s", FmtDate(D->t.starts_at, "%b %d, %Y"));
		snprintf(v[3], 48, "%s", FmtDate(D->t.ends_at, "%b %d, %Y"));
		snprintf(v[4], 48, "%d", D->t.team_count);
		snprintf(v[5], 48, "%d DIVISION%s  -  BO%d", D->div_count, D->div_count == 1 ? "" : "S", max(1, D->t.bestof_group));
		UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
		Draw_PanelHead(r, "OVERVIEW", NULL);
		for (i = 0; i < 6; i++) {
			qwl_rect_t c = RCell(Rect(r.x + WP(20), r.y + WP(66), r.w - WP(40), r.h - WP(86)), 3, 2, WP(12), i);
			qwl_text_t k = TLabel(WP(7.5f), COL_ACCENT), vt = TS(F_DISPLAY, WP(15), 0.02f, COL_WHITE);
			k.track = 0.3f;
			UI_NineSlice(c, WP(8), "rr-surface", 1.0f);
			UI_TextAt(c.x + WP(14), c.y + WP(14), k, ks[i]);
			UI_TextFit(c.x + WP(14), c.y + WP(32), vt, c.w - WP(28), v[i]);
		}
		PopAlpha(old);
		ly += r.h + WP(18);
	}
	// map pool
	if (D->map_count) {
		qwl_rect_t r = Rect(x0, ly, lw, WP(68) + WP(120));
		float e = TourIn(3, 0, 0.6f), old = PushAlpha(e), mw = (r.w - WP(40) - (D->map_count - 1) * WP(10)) / D->map_count;
		UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
		Draw_PanelHead(r, "MAP POOL", va("%d MAPS", D->map_count));
		for (i = 0; i < D->map_count; i++) {
			qwl_rect_t m = Rect(r.x + WP(20) + i * (mw + WP(10)), r.y + WP(66), mw, WP(104));
			const char *pic = va("clipround/%s", D->map_pool[i]);
			float me = TourIn(4 + i, 0.05f, 0.5f), o2 = PushAlpha(me);
			UI_Pic(m, UI_PicExists(pic) ? pic : "clipround/_none", 1.0f);
			UI_NineSlice(m, WP(8), "rim-strong", 0.9f);
			UI_TextAt(m.x + WP(10), m.y + m.h - WP(22), THead(WP(13), COL_WHITE), UI_Upper(D->map_pool[i]));
			PopAlpha(o2);
		}
		PopAlpha(old);
		ly += r.h + WP(18);
	}
	// divisions
	if (D->div_count) {
		qwl_rect_t r = Rect(x0, ly, lw, WP(68) + ((D->div_count + 1) / 2) * WP(82));
		float e = TourIn(5, 0, 0.6f), old = PushAlpha(e);
		UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
		Draw_PanelHead(r, "DIVISIONS", NULL);
		for (i = 0; i < D->div_count; i++) {
			qwl_rect_t c = Rect(r.x + WP(20) + (i % 2) * ((r.w - WP(52)) / 2 + WP(12)), r.y + WP(66) + (i / 2) * WP(82), (r.w - WP(52)) / 2, WP(70));
			int id = HIT_TO_DIVCARD0 + i;
			float k = UI_HoverK(id);
			UI_NineSlice(c, WP(10), k > 0.5f ? "rr-surface-hi" : "rr-surface", 1.0f);
			UI_NineSlice(c, WP(10), k > 0.5f ? "rim-accent" : "rim-border", 0.8f);
			UI_NineSlice(Rect(c.x + WP(14), c.y + WP(14), WP(42), WP(42)), WP(8), "rr-accent-dim", 1.0f);
			UI_TextBox(Rect(c.x + WP(14), c.y + WP(14), WP(42), WP(42)), THead(WP(18), COL_ACCENT_HOT), HA_CENTER, VA_MIDDLE, va("%02d", D->divs[i].ordinal));
			UI_TextAt(c.x + WP(70), c.y + WP(20), THead(WP(15), COL_WHITE), UI_Upper(D->divs[i].name));
			UI_TextAt(c.x + WP(70), c.y + WP(42), TBody(WP(11), COL_FG_DIM), va("%d teams%s", D->divs[i].team_count, D->divs[i].playoff_seeds ? va("  -  top %d to playoffs", D->divs[i].playoff_seeds) : ""));
			UI_TextBox(Rect(c.x, c.y, c.w - WP(16), c.h), TLabel(WP(8), k > 0.5f ? COL_ACCENT_HOT : COL_FG_DIM), HA_RIGHT, VA_MIDDLE, "STANDINGS");
			UI_Region(id, c);
		}
		PopAlpha(old);
		ly += r.h + WP(18);
	}
	// rules
	{
		qwl_rect_t r = Rect(x0, ly, lw, D->rules[0] ? WP(200) : WP(110));
		float e = TourIn(6, 0, 0.6f), old = PushAlpha(e);
		UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
		Draw_PanelHead(r, "RULES", NULL);
		UI_ClipBegin(Rect(r.x + WP(20), r.y + WP(60), r.w - WP(40), r.h - WP(72)));
		UI_Paragraph(r.x + WP(20), r.y + WP(68), TBody(WP(12), D->rules[0] ? COL_FG_2 : COL_FG_DIM), r.w - WP(40), WP(18), D->rules[0] ? D->rules : "No rules posted yet.");
		UI_ClipEnd();
		PopAlpha(old);
		ly += r.h;
	}

	// right: scheduled, recent results
	{
		int pass;
		for (pass = 0; pass < 2; pass++) {
			const qwl_tfix_t *pick[5];
			int n = 0, k;
			qwl_rect_t r;
			float e = TourIn(2 + pass, 0.08f, 0.6f), old = PushAlpha(e);
			// scheduled: soonest deadline first; results: newest (last in the list) first
			if (!pass) {
				for (i = 0; i < F->count && n < 5; i++) if (!strcmp(F->items[i].status, "pending") || !strcmp(F->items[i].status, "live")) pick[n++] = &F->items[i];
			}
			else {
				for (i = F->count - 1; i >= 0 && n < 5; i--) if (!strcmp(F->items[i].status, "finished")) pick[n++] = &F->items[i];
			}
			r = Rect(rx, ry, rw, WP(66) + (n ? n * WP(52) : WP(80)));
			UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
			Draw_PanelHead(r, pass ? "RECENT RESULTS" : "SCHEDULED", NULL);
			if (!n) {
				qwl_text_t t = TLabel(WP(8), COL_FG_DIM);
				t.track = 0.3f;
				UI_TextBox(Rect(r.x, r.y + WP(76), r.w, 0), t, HA_CENTER, VA_TOP, pass ? "NO RESULTS YET" : "NOTHING SCHEDULED");
				UI_TextBox(Rect(r.x, r.y + WP(96), r.w, 0), TBody(WP(10.5f), COL_FG_FAINT), HA_CENTER, VA_TOP, pass ? "Finished matches land here." : "Kickoffs appear once two clans agree one.");
			}
			for (k = 0; k < n; k++) {
				const qwl_tfix_t *f = pick[k];
				qwl_rect_t row = Rect(r.x + WP(12), r.y + WP(60) + k * WP(52), r.w - WP(24), WP(48));
				qbool fin = !strcmp(f->status, "finished");
				float cy = row.y + row.h / 2;
				if (k) UI_Fill(Rect(row.x, row.y, row.w, 1), QWL_RGB(0xffffff, 8));
				Draw_TSide(row.x, cy - WP(10), row.w - WP(40), &f->t1, false, fin && f->winner == f->t1.id, WP(11));
				Draw_TSide(row.x, cy + WP(10), row.w - WP(40), &f->t2, false, fin && f->winner == f->t2.id, WP(11));
				if (fin) {
					UI_TextBox(Rect(row.x, cy - WP(18), row.w - WP(4), WP(16)), TS(F_DISPLAY, WP(13), 0, f->winner == f->t1.id ? COL_WIN : COL_FG_DIM), HA_RIGHT, VA_MIDDLE, va("%d", f->t1_maps));
					UI_TextBox(Rect(row.x, cy + WP(2), row.w - WP(4), WP(16)), TS(F_DISPLAY, WP(13), 0, f->winner == f->t2.id ? COL_WIN : COL_FG_DIM), HA_RIGHT, VA_MIDDLE, va("%d", f->t2_maps));
				}
				else UI_TextBox(Rect(row.x, row.y, row.w - WP(4), row.h), TLabel(WP(7.5f), !strcmp(f->status, "live") ? COL_WIN : COL_FG_DIM), HA_RIGHT, VA_MIDDLE,
				                !strcmp(f->status, "live") ? "LIVE" : f->deadline > 0 ? FmtDate(f->deadline, "%b %d") : "TBD");
			}
			PopAlpha(old);
			ry += r.h + WP(18);
		}
	}
	(void)rounds;
	return max(ly, ry);
}

static float Draw_TStandings(float x0, float y, float w, const qwl_tdetail_t *D)
{
	static qwl_tstand_t S;
	int i, cut;
	float rh = WP(54), head = WP(98);
	qwl_rect_t r;
	if (!D->div_count) return y;
	tour_div = bound(0, tour_div, D->div_count - 1);
	y = Draw_TDivChips(x0, y, D);
	QWL_API_TStandings(tour_slug, D->divs[tour_div].id, &S);
	cut = D->divs[tour_div].playoff_seeds;
	r = Rect(x0, y, w, head + max(1, S.count) * rh + WP(10));
	{
		float e = TourIn(1, 0, 0.6f), old = PushAlpha(e);
		static const char *cols[6] = { "P", "W", "L", "MAPS", "DIFF", "FRAGS" };
		static const float cx[6] = { 0.56f, 0.63f, 0.70f, 0.78f, 0.86f, 0.94f };
		qwl_text_t h = TLabel(WP(8), COL_FG_DIM);
		h.track = 0.25f;
		UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
		Draw_PanelHead(r, va("STANDINGS  -  %s", UI_Upper(D->divs[tour_div].name)), "WINS  -  MAP DIFF  -  HEAD-TO-HEAD  -  FRAG DIFF");
		UI_TextAt(r.x + WP(24), r.y + WP(72), h, "#");
		UI_TextAt(r.x + WP(64), r.y + WP(72), h, "CLAN");
		for (i = 0; i < 6; i++) UI_TextBox(Rect(r.x + r.w * cx[i] - WP(40), r.y + WP(72), WP(80), 0), h, HA_CENTER, VA_TOP, cols[i]);
		if (S.state != QWL_LADDER_READY && !S.count) UI_TextBox(Rect(r.x, r.y + head, r.w, rh), TLabel(WP(10), COL_FG_DIM), HA_CENTER, VA_MIDDLE, "LOADING...");
		for (i = 0; i < S.count; i++) {
			qwl_rect_t row = Rect(r.x + 1, r.y + head + i * rh, r.w - 2, rh);
			float re = TourIn(2 + min(i, 12), 0.04f, 0.5f), o2 = PushAlpha(re), cy = row.y + rh / 2;
			int rank = S.rows[i].rank ? S.rows[i].rank : i + 1, diff = S.rows[i].map_wins - S.rows[i].map_losses, fd = S.rows[i].frags_for - S.rows[i].frags_against;
			color_t rc = rank == 1 ? QWL_RGB(0xf5b400, 255) : rank == 2 ? QWL_RGB(0xd4d8de, 255) : rank == 3 ? QWL_RGB(0xd08a52, 255) : COL_FG_2;
			const char *v[6];
			char b[6][16];
			int k;
			if (i < cut) UI_Fill(Rect(row.x, row.y, WP(3), row.h), COL_ACCENT);
			if (i) UI_Fill(Rect(row.x + WP(14), row.y, row.w - WP(28), 1), QWL_RGB(0xffffff, 8));
			UI_TextBox(Rect(row.x + WP(14), row.y, WP(30), rh), TS(F_DISPLAY, WP(16), 0, rc), HA_CENTER, VA_MIDDLE, va("%d", rank));
			Draw_TSideTile(Rect(row.x + WP(62), cy - WP(17), WP(34), WP(34)), &S.rows[i].side);
			UI_TextFit(row.x + WP(108), cy - UI_CapHeight(THead(WP(15), 0)) / 2, THead(WP(15), COL_WHITE), row.w * 0.4f, UI_Upper(S.rows[i].side.name));
			snprintf(b[0], 16, "%d", S.rows[i].played); snprintf(b[1], 16, "%d", S.rows[i].wins); snprintf(b[2], 16, "%d", S.rows[i].losses);
			snprintf(b[3], 16, "%d-%d", S.rows[i].map_wins, S.rows[i].map_losses); snprintf(b[4], 16, "%+d", diff);
			snprintf(b[5], 16, "%s", S.rows[i].frags_for || S.rows[i].frags_against ? va("%+d", fd) : "-");
			for (k = 0; k < 6; k++) v[k] = b[k];
			for (k = 0; k < 6; k++) {
				color_t c = k == 1 ? COL_WIN : k == 2 ? COL_LOSS : k == 4 ? (diff > 0 ? COL_WIN : diff < 0 ? COL_LOSS : COL_FG_2) : COL_FG;
				UI_TextBox(Rect(row.x + row.w * cx[k] - WP(40), row.y, WP(80), rh), TS(F_DISPLAY, WP(14), 0.02f, c), HA_CENTER, VA_MIDDLE, v[k]);
			}
			// the playoff line under the last seed through
			if (cut && i == cut - 1 && i < S.count - 1) {
				qwl_text_t pl = TLabel(WP(7), COL_ACCENT);
				float lx;
				pl.track = 0.3f;
				for (lx = row.x + WP(14); lx < row.x + row.w - WP(120); lx += WP(10)) UI_Fill(Rect(lx, row.y + rh - 1, WP(5), 1), COL_ACCENT);
				UI_TextBox(Rect(row.x, row.y + rh - WP(8), row.w - WP(14), WP(14)), pl, HA_RIGHT, VA_MIDDLE, "PLAYOFF LINE");
			}
			PopAlpha(o2);
		}
		PopAlpha(old);
	}
	return r.y + r.h;
}

// A fixture as a card: the round and state along the top, two crests facing
// off, the score (or VS) between; played ones open their report.
static void Draw_TMatchCard(qwl_rect_t r, const qwl_tfix_t *f, int idx, float e)
{
	qbool fin = !strcmp(f->status, "finished"), live = !strcmp(f->status, "live");
	int hid = HIT_TO_FIX0 + (idx % QWL_TFIX_MAX);
	float k = f->match_id ? UI_HoverK(hid) : 0, old = PushAlpha(e), cx = r.x + r.w / 2, cy;
	qwl_text_t nm = THead(WP(14), COL_WHITE), st = TLabel(WP(7.5f), live ? COL_WIN : fin ? COL_FG_DIM : COL_FG_2);
	const char *n1 = f->t1.name[0] ? UI_Upper(f->t1.name) : "TBD";
	char n2[48];
	r = ROffset(r, 0, WP(10) * (1 - e) - WP(3) * k);
	cy = r.y + WP(64);
	tour_fix_match[idx % QWL_TFIX_MAX] = f->match_id;
	st.track = 0.3f;
	snprintf(n2, sizeof(n2), "%s", f->t2.name[0] ? UI_Upper(f->t2.name) : "TBD");
	UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
	UI_ClipBegin(RInset(r, 1));
	UI_PicTint(Rect(r.x - r.w * 0.2f, r.y - r.h * 0.6f, r.w * 0.55f, r.h * 2.2f), "glow-white", QwBright(f->t1.topcolor, 255), fin && f->winner == f->t1.id ? 0.18f : 0.08f);
	UI_PicTint(Rect(r.x + r.w * 0.65f, r.y - r.h * 0.6f, r.w * 0.55f, r.h * 2.2f), "glow-white", QwBright(f->t2.topcolor, 255), fin && f->winner == f->t2.id ? 0.18f : 0.08f);
	UI_ClipEnd();
	UI_NineSlice(r, WP(12), live ? "rim-win-soft" : "rim-border", 1.0f - k);
	UI_NineSlice(r, WP(12), "rim-accent", 0.8f * k);
	if (f->match_id) UI_Region(hid, r);
	if (live) UI_Circle(r.x + WP(20), r.y + WP(20), WP(3.5f), RGBA_TO_COLOR(52, 217, 119, (int)(150 + 105 * sin(curtime * 4))));
	UI_TextAt(r.x + (live ? WP(30) : WP(18)), r.y + WP(16), st, live ? "LIVE" : fin ? "FINAL" : f->deadline > 0 ? va("PLAY BY %s", FmtDate(f->deadline, "%b %d")) : "TO BE SCHEDULED");
	if (f->match_id) UI_TextBox(Rect(r.x, r.y + WP(14), r.w - WP(18), 0), TLabel(WP(7.5f), k > 0.5f ? COL_ACCENT_HOT : COL_FG_FAINT), HA_RIGHT, VA_TOP, "MATCH REPORT");
	// crests, names under them
	if (f->t1.name[0]) Draw_TSideTile(Rect(r.x + WP(30), cy - WP(24), WP(48), WP(48)), &f->t1);
	if (f->t2.name[0]) Draw_TSideTile(Rect(r.x + r.w - WP(78), cy - WP(24), WP(48), WP(48)), &f->t2);
	nm.color = fin && f->winner != f->t1.id ? COL_FG_DIM : COL_WHITE;
	UI_TextFit(r.x + WP(90), cy - UI_CapHeight(nm) / 2, nm, cx - WP(64) - (r.x + WP(90)), n1);
	nm.color = fin && f->winner != f->t2.id ? COL_FG_DIM : COL_WHITE;
	UI_TextBox(Rect(cx + WP(64), cy - UI_CapHeight(nm) / 2, r.x + r.w - WP(90) - (cx + WP(64)), 0), nm, HA_RIGHT, VA_TOP, n2);
	if (fin || live) {
		qwl_text_t a = TS(F_DISPLAY, WP(26), 0.02f, fin && f->winner == f->t1.id ? COL_WIN : COL_FG_2), b = a;
		b.color = fin && f->winner == f->t2.id ? COL_WIN : COL_FG_2;
		UI_TextBox(Rect(cx - WP(58), cy - WP(20), WP(46), WP(40)), a, HA_RIGHT, VA_MIDDLE, va("%d", f->t1_maps));
		UI_TextBox(Rect(cx - WP(12), cy - WP(20), WP(24), WP(40)), TS(F_DISPLAY, WP(16), 0, COL_FG_FAINT), HA_CENTER, VA_MIDDLE, ":");
		UI_TextBox(Rect(cx + WP(12), cy - WP(20), WP(46), WP(40)), b, HA_LEFT, VA_MIDDLE, va("%d", f->t2_maps));
	}
	else UI_TextBox(Rect(cx - WP(40), cy - WP(20), WP(80), WP(40)), THead(WP(18), COL_ACCENT), HA_CENTER, VA_MIDDLE, "VS");
	PopAlpha(old);
}

static float Draw_TFixtures(float x0, float y, float w, const qwl_tdetail_t *D, const qwl_tfixes_t *F)
{
	int i, round, idx = 0, maxr = 0, div_id;
	float gap = WP(14), cw = (w - gap) / 2, ch = WP(104);
	if (D->div_count) { tour_div = bound(0, tour_div, D->div_count - 1); y = Draw_TDivChips(x0, y, D); }
	div_id = D->div_count ? D->divs[tour_div].id : 0;
	for (i = 0; i < F->count; i++) if (!strcmp(F->items[i].stage, "group")) maxr = max(maxr, F->items[i].round);
	if (F->state != QWL_LADDER_READY && !F->count) {
		UI_TextBox(Rect(x0, y + WP(30), w, 0), TLabel(WP(10), COL_FG_DIM), HA_CENTER, VA_TOP, "LOADING FIXTURES...");
		return y + WP(80);
	}
	for (round = 1; round <= maxr; round++) {
		int n = 0, k = 0;
		for (i = 0; i < F->count; i++) if (!strcmp(F->items[i].stage, "group") && F->items[i].round == round && (!div_id || F->items[i].division_id == div_id)) n++;
		if (!n) continue;
		Draw_GroupHead(x0, y, w, va("ROUND %d", round), COL_ACCENT, va("%d MATCHES", n));
		y += WP(30);
		for (i = 0; i < F->count; i++) {
			const qwl_tfix_t *f = &F->items[i];
			qwl_rect_t r;
			if (strcmp(f->stage, "group") || f->round != round || (div_id && f->division_id != div_id)) continue;
			r = Rect(x0 + (k % 2) * (cw + gap), y + (k / 2) * (ch + gap), cw, ch);
			if (r.y < CH && r.y + r.h > BAR_H) Draw_TMatchCard(r, f, idx, TourIn(1 + min(idx, 10), 0.04f, 0.55f));
			idx++;
			k++;
		}
		y += ((k + 1) / 2) * (ch + gap) + WP(18);
	}
	if (!maxr) {
		UI_TextBox(Rect(x0, y + WP(30), w, 0), THead(WP(16), COL_FG_2), HA_CENTER, VA_TOP, "NO FIXTURES YET");
		y += WP(80);
	}
	return y;
}

// The bracket: a column per round, matches joined to the next by lines,
// the champion at the end.
static float Draw_TPlayoffs(float x0, float y, float w, const qwl_tdetail_t *D)
{
	static qwl_tbracket_t B;
	int rd, i;
	float colw, boxw = WP(230), boxh = WP(66), top, h;
	if (!D->div_count) return y;
	tour_div = bound(0, tour_div, D->div_count - 1);
	y = Draw_TDivChips(x0, y, D);
	QWL_API_TBracket(tour_slug, D->divs[tour_div].id, &B);
	if (!B.rounds) {
		qwl_rect_t r = Rect(x0, y, w, WP(160));
		UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
		UI_TextBox(Rect(r.x, r.y + WP(56), r.w, 0), THead(WP(18), COL_FG_2), HA_CENTER, VA_TOP, B.state == QWL_LADDER_READY ? "NO PLAYOFFS YET" : "LOADING...");
		UI_TextBox(Rect(r.x, r.y + WP(88), r.w, 0), TBody(WP(12), COL_FG_DIM), HA_CENTER, VA_TOP, "The bracket appears once the group stage is done.");
		return r.y + r.h;
	}
	colw = (w - WP(260)) / B.rounds;
	boxw = min(boxw, colw - WP(40));
	h = max(1, B.per_round[0]) * (boxh + WP(28));
	top = y + WP(40);
	{
		qwl_text_t rt = TLabel(WP(8.5f), COL_FG_DIM);
		rt.track = 0.3f;
		UI_TextAt(x0, y, TLabel(WP(9), COL_ACCENT), UI_Upper(B.tree_name[0] ? B.tree_name : "PLAYOFFS"));
		for (rd = 0; rd < B.rounds; rd++) {
			int left = B.rounds - rd;
			const char *nm = left == 1 ? "FINAL" : left == 2 ? "SEMIFINALS" : left == 3 ? "QUARTERFINALS" : va("ROUND %d", rd + 1);
			UI_TextAt(x0 + rd * colw, y + WP(20), rt, nm);
		}
	}
	for (rd = 0; rd < B.rounds; rd++) {
		int n = B.per_round[rd];
		float slot = h / max(1, n);
		for (i = 0; i < n; i++) {
			const qwl_tfix_t *f = &B.m[rd][i];
			float bx = x0 + rd * colw, by = top + slot * i + (slot - boxh) / 2, e = TourIn(1 + rd * 2 + i, 0.05f, 0.6f), old = PushAlpha(e);
			qwl_rect_t b = Rect(bx + WP(14) * (1 - e), by, boxw, boxh);
			qbool fin = !strcmp(f->status, "finished");
			int s;
			// the line to the next round's match
			if (rd + 1 < B.rounds) {
				float nslot = h / max(1, B.per_round[rd + 1]), ny = top + nslot * (i / 2) + nslot / 2, my = by + boxh / 2, mx = bx + boxw + (colw - boxw) / 2;
				color_t lc = fin ? TourHue(tour_slug, 220) : QWL_RGB(0xffffff, 40);
				float lt = fin ? 2.5f : 1.5f;
				UI_Fill(Rect(bx + boxw, my, mx - bx - boxw, lt), lc);
				UI_Fill(Rect(mx, min(my, ny), lt, fabs(ny - my)), lc);
				UI_Fill(Rect(mx, ny, x0 + (rd + 1) * colw - mx, lt), lc);
			}
			UI_NineSlice(b, WP(8), "rr-surface-grad", 1.0f);
			UI_NineSlice(b, WP(8), "rim-border", 0.9f);
			for (s = 0; s < 2; s++) {
				const qwl_tside_t *sd = s ? &f->t2 : &f->t1;
				qbool won = fin && f->winner == sd->id && sd->id;
				float ry = b.y + s * boxh / 2, cy = ry + boxh / 4;
				if (s) UI_Fill(Rect(b.x, ry, b.w, 1), QWL_RGB(0xffffff, 10));
				if (won) UI_Fill(Rect(b.x, ry + WP(3), WP(3), boxh / 2 - WP(6)), COL_ACCENT);
				Draw_TSide(b.x + WP(10), cy, b.w - WP(50), sd, false, won, WP(12));
				UI_TextBox(Rect(b.x, ry, b.w - WP(12), boxh / 2), TS(F_DISPLAY, WP(14), 0, won ? COL_WIN : COL_FG_DIM), HA_RIGHT, VA_MIDDLE,
				           fin || !strcmp(f->status, "live") ? va("%d", s ? f->t2_maps : f->t1_maps) : "-");
			}
			PopAlpha(old);
		}
	}
	// the champion
	{
		const qwl_tfix_t *fin = B.per_round[B.rounds - 1] ? &B.m[B.rounds - 1][0] : NULL;
		const qwl_tside_t *ch = fin && !strcmp(fin->status, "finished") ? (fin->winner == fin->t1.id ? &fin->t1 : &fin->t2) : NULL;
		float cx = x0 + B.rounds * colw + WP(20), cy = top + h / 2, e = TourIn(2 + B.rounds * 2, 0.05f, 0.8f), old = PushAlpha(e);
		qwl_rect_t c = Rect(cx, cy - WP(110), WP(220), WP(220));
		color_t gold = COL_GOLD;
		qwl_text_t k = TLabel(WP(9), gold);
		k.track = 0.4f;
		UI_PicTint(Rect(c.x - WP(80), c.y - WP(80), c.w + WP(160), c.h + WP(160)), "glow-white", gold, ch ? 0.2f : 0.06f);
		if (ch) UI_PicTint(Rect(c.x + c.w / 2 - WP(70), c.y - WP(160), WP(140), WP(260)), "relic-beam", gold, 0.45f + 0.15f * (float)sin(curtime * 1.5));
		UI_NineSlice(c, WP(14), "rr-ink", 0.85f);
		UI_NineSliceTint(c, WP(14), "rim-white", gold, ch ? 0.6f : 0.2f);
		UI_TextBox(Rect(c.x, c.y + WP(22), c.w, 0), k, HA_CENTER, VA_TOP, "CHAMPION");
		if (ch) {
			Draw_Crest(Rect(c.x + c.w / 2 - WP(40), c.y + WP(46), WP(80), WP(90)), ch->name, ch->team, ch->topcolor, ch->bottomcolor, 0.3f);
			UI_TextBox(Rect(c.x + WP(10), c.y + WP(150), c.w - WP(20), 0), THead(WP(20), COL_WHITE), HA_CENTER, VA_TOP, UI_Upper(ch->name));
			UI_PicTint(Rect(c.x + c.w / 2 - WP(8), c.y + WP(186), WP(16), WP(16)), "icon-star", gold, 1.0f);
		}
		else {
			UI_TextBox(Rect(c.x, c.y + WP(96), c.w, 0), THead(WP(26), COL_FG_FAINT), HA_CENTER, VA_TOP, "?");
			UI_TextBox(Rect(c.x, c.y + WP(150), c.w, 0), TBody(WP(11), COL_FG_DIM), HA_CENTER, VA_TOP, "To be decided");
		}
		PopAlpha(old);
	}
	return top + h + WP(20);
}

static float Draw_TTeams(float x0, float y, float w, const qwl_tdetail_t *D)
{
	static qwl_tteams_t T;
	int i, n = 0;
	float gap = WP(16), cw = (w - 2 * gap) / 3, ch = WP(196);
	QWL_API_TTeams(tour_slug, &T);
	if (T.state != QWL_LADDER_READY && !T.count) {
		UI_TextBox(Rect(x0, y + WP(30), w, 0), TLabel(WP(10), COL_FG_DIM), HA_CENTER, VA_TOP, "LOADING TEAMS...");
		return y + WP(80);
	}
	for (i = 0; i < T.count; i++) {
		qwl_rect_t r = Rect(x0 + (n % 3) * (cw + gap), y + (n / 3) * (ch + gap), cw, ch);
		const char *div = "";
		int d, k;
		float e = TourIn(1 + min(n, 12), 0.04f, 0.6f), old;
		n++;
		if (r.y > CH || r.y + r.h < BAR_H) continue;
		old = PushAlpha(e);
		r = ROffset(r, 0, WP(10) * (1 - e));
		for (d = 0; d < D->div_count; d++) if (D->divs[d].id == T.teams[i].side.division_id) div = D->divs[d].name;
		UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
		UI_NineSliceTint(r, WP(12), "rim-white", QwBright(T.teams[i].side.topcolor, 255), 0.18f);
		Draw_Crest(Rect(r.x + WP(16), r.y + WP(12), WP(56), WP(63)), T.teams[i].side.name, T.teams[i].side.team, T.teams[i].side.topcolor, T.teams[i].side.bottomcolor, 0.12f);
		UI_TextFit(r.x + WP(84), r.y + WP(26), THead(WP(17), COL_WHITE), r.w - WP(100), UI_Upper(T.teams[i].side.name));
		UI_TextAt(r.x + WP(84), r.y + WP(50), TLabel(WP(8), COL_FG_DIM),
		          T.teams[i].side.seed ? va("SEED %d%s%s", T.teams[i].side.seed, div[0] ? "  -  " : "", UI_Upper(div)) : UI_Upper(div));
		UI_Fill(Rect(r.x + WP(18), r.y + WP(86), r.w - WP(36), 1), QWL_RGB(0xffffff, 10));
		for (k = 0; k < T.teams[i].roster_n && k < 4; k++) {
			float px = r.x + WP(18) + (k % 2) * ((r.w - WP(36)) / 2), py = r.y + WP(100) + (k / 2) * WP(44);
			int slot = TourName(T.teams[i].roster[k]);
			qbool hot = UI_Hover() == HIT_TO_NAME0 + slot;
			UI_Avatar(Rect(px, py, WP(32), WP(32)), T.teams[i].avatars[k], 1.0f);
			UI_TextFit(px + WP(40), py + WP(16) - UI_CapHeight(TBody(WP(12), 0)) / 2, TBody(WP(12), hot ? COL_ACCENT_HOT : COL_FG), (r.w - WP(36)) / 2 - WP(46), T.teams[i].roster[k]);
			UI_Region(HIT_TO_NAME0 + slot, Rect(px, py, (r.w - WP(36)) / 2 - WP(6), WP(32)));
		}
		if (T.teams[i].roster_n > 4) UI_TextBox(Rect(r.x, r.y + r.h - WP(22), r.w - WP(18), 0), TLabel(WP(7.5f), COL_FG_FAINT), HA_RIGHT, VA_TOP, va("+%d MORE", T.teams[i].roster_n - 4));
		PopAlpha(old);
	}
	return y + ((n + 2) / 3) * (ch + gap);
}

// The phases as a lit track: REGISTRATION — GROUP STAGE — PLAYOFFS — CHAMPION,
// filled to where the event is, the current node pulsing.
static void Draw_TPhaseTrack(qwl_rect_t r, const qwl_tdetail_t *D, const qwl_tfixes_t *F)
{
	static const char *names[4] = { "REGISTRATION", "GROUP STAGE", "PLAYOFFS", "CHAMPION" };
	int i, cur, played = 0, total = 0, po = 0;
	qbool done = !strcmp(D->t.status, "completed"), signup = !strcmp(D->t.status, "signup");
	float fill, x;
	for (i = 0; i < F->count; i++) {
		if (!strcmp(F->items[i].stage, "group")) { total++; played += !strcmp(F->items[i].status, "finished"); }
		else po++;
	}
	cur = done ? 3 : signup ? 0 : po ? 2 : 1;
	fill = done ? 1.0f : (cur + (cur == 1 && total ? played / (float)total : 0.0f) * 1.0f) / 3.0f;
	UI_Fill(Rect(r.x, r.y + r.h / 2 - 1, r.w, 2), QWL_RGB(0xffffff, 26));
	UI_Fill(Rect(r.x, r.y + r.h / 2 - 1, r.w * fill, 2), COL_ACCENT);
	UI_PicTint(Rect(r.x + r.w * fill - WP(60), r.y + r.h / 2 - WP(12), WP(120), WP(24)), "glow-white", COL_ACCENT, 0.4f);
	for (i = 0; i < 4; i++) {
		qbool past = i < cur, now = i == cur;
		qwl_text_t l = TLabel(WP(8), now ? COL_WHITE : past ? COL_FG_2 : COL_FG_FAINT);
		x = r.x + r.w * i / 3.0f;
		l.track = 0.3f;
		float cy = r.y + r.h / 2;
		if (now) {
			UI_Circle(x, cy, WP(15) + WP(3) * (float)sin(curtime * 3), RGBA_TO_COLOR(255, 59, 31, 70));
			UI_Circle(x, cy, WP(10), COL_ACCENT);
			UI_Circle(x, cy, WP(4), COL_WHITE);
		}
		else if (past) {
			UI_Circle(x, cy, WP(12), COL_ACCENT);
			UI_PicTint(Rect(x - WP(8), cy - WP(8), WP(16), WP(16)), "icon-check", COL_WHITE, 1.0f);
		}
		else {
			UI_Circle(x, cy, WP(9), COL_SURFACE_3);
			UI_Circle(x, cy, WP(5), COL_BG);
		}
		UI_TextBox(Rect(i == 0 ? x - WP(12) : x - WP(80), r.y + r.h / 2 + WP(22), i == 3 ? WP(92) : WP(160), 0), l, i == 0 ? HA_LEFT : i == 3 ? HA_RIGHT : HA_CENTER, VA_TOP, names[i]);
		if (now && i == 1 && total) UI_TextBox(Rect(x - WP(80), r.y + r.h / 2 + WP(38), WP(160), 0), TBody(WP(10.5f), COL_FG_DIM), HA_CENTER, VA_TOP, va("%d of %d played", played, total));
	}
}

static float Draw_TourDetail(float x0, float y, float w, float dt)
{
	static qwl_tdetail_t D;
	static qwl_tfixes_t F;
	int i;
	QWL_API_Tournament(tour_slug, &D);
	QWL_API_TFixtures(tour_slug, &F);
	if (D.state != QWL_LADDER_READY) {
		Draw_TourBand(y - WP(26), WP(430), tour_slug, 0.4f, "tourn/stage-mono");
		UI_TextBox(Rect(x0, y + WP(120), w, 0), TLabel(WP(11), D.state == QWL_LADDER_FAILED ? COL_LOSS : COL_FG_DIM), HA_CENTER, VA_TOP,
		           D.state == QWL_LADDER_FAILED ? va("TOURNAMENT UNAVAILABLE  -  %s", D.error) : "LOADING TOURNAMENT...");
		return y + WP(200);
	}
	// the head: the event's key art full bleed, its lockup on the left, the
	// countdown on the right, the phase track along the foot
	{
		float h = WP(430), top = y - WP(26), e = HeadIn(0, 0, 0.8f), old = PushAlpha(e), lx = x0, ly = top + WP(56);
		qbool live = !strcmp(D.t.status, "active"), signup = !strcmp(D.t.status, "signup");
		qwl_text_t crumb = TLabel(WP(8.5f), UI_Hover() == HIT_TO_CRUMB ? COL_WHITE : COL_FG_DIM), sub = TLabel(WP(9.5f), COL_FG_2);
		float cw;
		crumb.track = 0.35f; sub.track = 0.3f;
		// the art runs on down behind the tabs' content (deep under a wash there),
		// not stopping with the header
		Draw_TourBand(top, WP(1250), D.t.slug, e, "tourn/stage-mono");
		// a scrim so what sits on the art reads: the whole band dimmed, deep
		// pools behind the lockup (left) and the countdown (right), the foot
		// darker under the phase track, the rest of the page darker still
		{
			// one wash, top to the very bottom of the page: light over the header,
			// deepening through a baked ramp (smooth: no strips, no seam) into the
			// dark behind the content, which runs on as far as the page does
			float y0w = top + h * 0.5f, y1w = top + h + WP(90), page = 20000;
			color_t ink = RGBA_TO_COLOR(6, 6, 8, 255);
			UI_Fill(Rect(-qwl_ui.ox, top, CW, page), RGBA_TO_COLOR(6, 6, 8, (int)(110 * e)));
			UI_PicTint(Rect(-qwl_ui.ox, y0w, CW, y1w - y0w), "ramp", ink, 0.72f * e);
			UI_Fill(Rect(-qwl_ui.ox, y1w, CW, page), RGBA_TO_COLOR(6, 6, 8, (int)(184 * e)));
		}
		UI_PicTint(Rect(x0 - WP(260), top - WP(40), w * 0.75f + WP(260), h + WP(60)), "glow-white", RGBA_TO_COLOR(0, 0, 0, 255), 0.85f * e);
		UI_PicTint(Rect(x0 + w - WP(380), top + WP(60), WP(520), WP(260)), "glow-white", RGBA_TO_COLOR(0, 0, 0, 255), 0.7f * e);
		Draw_StageEmbers(Rect(0, top, CW, h), 20, e);
		cw = UI_TextAt(lx + WP(16), ly, crumb, "ALL TOURNAMENTS");
		UI_PicTint(Rect(lx, ly - WP(1), WP(11), WP(11)), "icon-chevron-left", crumb.color, 1.0f);
		UI_Region(HIT_TO_CRUMB, Rect(lx - WP(6), ly - WP(8), cw + WP(28), WP(26)));
		ly += WP(36);
		Draw_TourStatus(lx, ly, WP(22), D.t.status);
		ly += WP(46);
		ly = Draw_TourLockup(lx, ly, w * 0.62f, D.t.name, false, (float)min(curtime - tour_t0, (double)PageClock() + 1), WP(62), D.t.slug) + WP(24);
		UI_TextAt(lx, ly, sub, va("%s   -   %s   -   %d TEAMS   -   BO%d / BO%d", UI_Upper(D.t.mode), RegionName(D.t.region), D.t.team_count, max(1, D.t.bestof_group), max(1, D.t.bestof_playoff)));
		UI_TextAt(lx, ly + WP(22), TBody(WP(12), COL_FG_DIM), va("%s - %s", FmtDate(D.t.starts_at, "%B %d"), FmtDate(D.t.ends_at, "%B %d, %Y")));
		if (live || signup) {
			double when = live ? D.t.ends_at : (D.t.signup_closes_at > 0 ? D.t.signup_closes_at : D.t.starts_at);
			float tw = WP(64), cxx = x0 + w - (4 * tw + 3 * tw * 0.16f) / 2;
			qwl_text_t k = TLabel(WP(7.5f), COL_FG_DIM);
			k.track = 0.45f;
			UI_TextBox(Rect(cxx - WP(150), top + WP(150), WP(300), 0), k, HA_CENTER, VA_TOP, live ? "TOURNAMENT ENDS IN" : "STARTS IN");
			Draw_CountTiles(cxx, top + WP(168), when, tw, WP(68));
		}
		Draw_TPhaseTrack(Rect(x0 + WP(70), top + h - WP(96), w - WP(140), WP(20)), &D, &F);
		PopAlpha(old);
		y = top + h + WP(10);
	}

	// pill tabs (PLAYOFFS once a division has a bracket, or it's done)
	{
		qwl_text_t tt = TLabel(WP(10), COL_FG_DIM);
		float x, tx = 0, tw = 0, total = 0, bw[5], old = PushAlpha(HeadIn(1, 0, 0.6f));
		qbool has_po = !strcmp(D.t.status, "completed");
		qwl_rect_t bar;
		for (i = 0; i < D.div_count; i++) has_po |= D.divs[i].playoff_seeds > 0;
		if (tour_tab == 3 && !has_po) tour_tab = 0;
		tt.track = 0.22f;
		for (i = 0; i < 5; i++) { bw[i] = (i == 3 && !has_po) ? 0 : UI_TextWidth(tt, tour_tab_names[i]) + WP(40); total += bw[i]; }
		bar = Rect(x0 + w / 2 - total / 2 - WP(5), y, total + WP(10), WP(46));
		UI_NineSlice(bar, WP(23), "rr-ink", 0.8f);
		UI_NineSlice(bar, WP(23), "rim-strong", 1.0f);
		x = bar.x + WP(5);
		for (i = 0; i < 5; i++) { if (!bw[i]) continue; if (i == tour_tab) { tx = x; tw = bw[i]; } x += bw[i]; }
		if (ttab_x < 0) { ttab_x = tx; ttab_w = tw; }
		ttab_x = UI_Ease(ttab_x, tx, dt, 18.0f);
		ttab_w = UI_Ease(ttab_w, tw, dt, 18.0f);
		UI_PicTint(Rect(ttab_x - WP(20), y - WP(10), ttab_w + WP(40), WP(66)), "glow-white", TourHue(D.t.slug, 255), 0.35f);
		UI_NineSliceTint(Rect(ttab_x, y + WP(5), ttab_w, WP(36)), WP(18), "rr-white", TourHue(D.t.slug, 255), 1.0f);
		x = bar.x + WP(5);
		for (i = 0; i < 5; i++) {
			if (!bw[i]) continue;
			tt.color = i == tour_tab ? COL_WHITE : UI_Hover() == HIT_TO_TAB0 + i ? COL_WHITE : COL_FG_DIM;
			UI_TextBox(Rect(x, y + WP(5), bw[i], WP(36)), tt, HA_CENTER, VA_MIDDLE, tour_tab_names[i]);
			UI_Region(HIT_TO_TAB0 + i, Rect(x, y + WP(5), bw[i], WP(36)));
			x += bw[i];
		}
		PopAlpha(old);
		y += WP(72);
	}
	switch (tour_tab) {
		case 0:  return Draw_TInfo(x0, y, w, &D, &F);
		case 1:  return Draw_TStandings(x0, y, w, &D);
		case 2:  return Draw_TFixtures(x0, y, w, &D, &F);
		case 3:  return Draw_TPlayoffs(x0, y, w, &D);
		default: return Draw_TTeams(x0, y, w, &D);
	}
}

static void Draw_Tournaments(float dt)
{
	float w = WP(PROF_W), x0 = (CW - w) / 2, y0, bottom;
	float u = EaseInOutCubic(Clamp01((float)(curtime - tour_switch_t0) / 0.6f));
	int dir = tour_view > tour_view_prev ? 1 : -1;
	tour_name_n = 0;
	tour_scroll_to = bound(0, tour_scroll_to, tour_scroll_max);
	tour_scroll = UI_Ease(tour_scroll, tour_scroll_to, dt, 14.0f);
	y0 = BAR_H + WP(26) - tour_scroll;
	// the view being left slides off under a sweep of light; the new one arrives
	if (u < 1 && tour_view_prev != tour_view) {
		// the view being left is shown as it was (its own entrance clocks held
		// at done, else it would re-enter from nothing and blink out) while it
		// fades and slides away
		double t0 = tour_t0, tt0 = tour_tab_t0;
		float old = PushAlpha(1 - u), ox = qwl_ui.ox;
		tour_t0 = tour_tab_t0 = curtime - 10;
		qwl_ui.inert = true;
		qwl_ui.ox = ox - dir * WP(80) * u;
		if (tour_view_prev) Draw_TourDetail(x0, BAR_H + WP(26), w, dt); else Draw_TourList(x0, BAR_H + WP(26), w, dt);
		qwl_ui.ox = ox;
		qwl_ui.inert = false;
		tour_t0 = t0; tour_tab_t0 = tt0;
		PopAlpha(old);
	}
	{
		// the new one plays its own entrance; it only slides in here
		float old = PushAlpha(1), ox = qwl_ui.ox;
		if (u < 1 && tour_view_prev != tour_view) qwl_ui.ox = ox + dir * WP(120) * (1 - u);
		bottom = tour_view ? Draw_TourDetail(x0, y0, w, dt) : Draw_TourList(x0, y0, w, dt);
		qwl_ui.ox = ox;
		PopAlpha(old);
	}
	if (u < 1 && tour_view_prev != tour_view) {
		float sx = dir > 0 ? -CW * 0.3f + CW * 1.6f * u : CW * 1.3f - CW * 1.6f * u;
		UI_PicTint(Rect(sx - qwl_ui.ox, BAR_H - WP(6), CW * 0.3f, WP(16)), "glow-line", TourHue(tour_slug, 255), 0.8f * (float)sin(u * M_PI));
	}
	tour_scroll_max = max(0.0f, bottom + tour_scroll + WP(40) - (CH - 37));
	if (tour_scroll_max > 0) UI_Pic(Rect(0, CH - 37 - 48, CW, 48), "shade-bottom", 0.85f);
}

// Arriving at a page from another starts it over: its first sub-page (the
// list, the directory), scrolled to the top. (The page being left keeps its
// state while it slides away.)
static void Page_Reset(qwl_tab_t t)
{
	if (t == TAB_TOURN) {
		tour_view = tour_view_prev = 0;
		tour_tab = 0;
		tour_scroll = tour_scroll_to = 0;
		tour_t0 = tour_tab_t0 = curtime;
	}
	else if (t == TAB_CLANS) {
		clan_view = 0;
		clan_scroll = clan_scroll_to = 0;
	}
	else if (t == TAB_CLIPS) {
		clips_scroll = clips_scroll_to = 0;
	}
}

// Ahead of time: each page's data at sign-in (so a first visit finds it in),
// the heavy art in the background, and whatever is under the pointer.
static void Preload_Startup(void)
{
	static qbool done;
	static qwl_tourns_t tl;
	static qwl_clans_t cl;
	static qwl_ladder_t ld;
	static qwl_clips_t cf;
	static const char *art[] = { "tourn/stage-color", "tourn/stage-mono", "tourn/poster-mono", "tourn/hero", "tourn/head",
	                             "crest/shield", "crest/rim", "crest/gloss", "crest/shadow", "crest/pat0", "crest/pat1", "crest/pat2", "crest/pat3",
	                             "hero-glow", "hero-grid", "hero-shards", "hero-streaks", "mr-seam", "ring-arc", "relic-beam", "relic-plinth" };
	int i;
	if (done || !QWL_API_SignedIn()) return;
	done = true;
	QWL_API_Tournaments(&tl);
	QWL_API_Clans("4on4", &cl);
	QWL_API_Ladder(qwl_mock_modes[0].id, &ld);
	QWL_API_Clips(NULL, "new", "", &cf);
	for (i = 0; i < (int)(sizeof(art) / sizeof(art[0])); i++) UI_Preload(art[i]);
}

// A tournament about to be opened: its detail and fixtures; once open, every
// tab's data (standings, brackets per division, teams) so switching is instant.
static void Preload_Tournament(const char *slug, qbool all)
{
	static qwl_tdetail_t d;
	static qwl_tfixes_t f;
	static qwl_tstand_t st[QWL_TDIV_MAX];
	static qwl_tbracket_t br[QWL_TDIV_MAX];
	static qwl_tteams_t tm;
	int i;
	if (!slug || !slug[0]) return;
	QWL_API_Tournament(slug, &d);
	QWL_API_TFixtures(slug, &f);
	if (!all || d.state != QWL_LADDER_READY || strcmp(d.t.slug, slug)) return;
	for (i = 0; i < d.div_count && i < QWL_TDIV_MAX; i++) {
		QWL_API_TStandings(slug, d.divs[i].id, &st[i]);
		QWL_API_TBracket(slug, d.divs[i].id, &br[i]);
	}
	QWL_API_TTeams(slug, &tm);
}

// ---------------------------------------------------------------------------
// drawing — SETTINGS (the cog): ezQuake's own option pages (menu_options.c —
// Player, Graphics, View, Controls, Misc, System, Config), read live and
// drawn our way: category tabs, a scrolling list of rows with real controls
// (switches, pickers, sliders, key chips, fields), and a help panel for the
// row under the cursor with its variable, default and a reset.

extern cvar_t menu_advanced;   // menu_options.c: show the advanced rows

#define SET_TABS     7
#define SET_ROWS_MAX 48            // rows on screen with regions
static int      set_tab = 0;
static int      set_sel = -1;      // index into the page's settings: keyboard / hover focus
static int      set_binding = -1;  // waiting for a key for this bind row
static int      set_editing = -1;  // string row being typed into
static CEditBox set_edit;
static float    set_scroll = 0, set_scroll_to = 0, set_scroll_max = 0;
static qbool    set_follow = false;  // keep the focused row in view (keyboard moves only)
static float    stab_x = -1, stab_w = 0;
static qwl_tab_t set_return = TAB_HOME;   // page the cog was pressed on
static int      set_row_idx[SET_ROWS_MAX];  // region slot -> setting index
static qwl_rect_t set_track[SET_ROWS_MAX];  // slider tracks, for clicks

static settings_page *SetPage(int t, const char **name)
{
	settings_page *p = Menu_Options_Page(t, name);
	return p ? p : Menu_Options_Page(0, name);
}

static qbool SetVisible(setting *s)
{
	if (s->advanced && !menu_advanced.integer) return false;
	return s->type != stt_advmark && s->type != stt_basemark;
}

static qbool SetSelectable(setting *s)
{
	return SetVisible(s) && s->type != stt_separator && s->type != stt_blank;
}

static float SetRowHeight(setting *s)
{
	return s->type == stt_separator ? 52 : s->type == stt_blank ? 10 : 40;
}

static void Settings_Tab(int t)
{
	settings_page *p;
	int i;
	t = (t + SET_TABS) % SET_TABS;
	if (t == set_tab) return;
	set_tab = t;
	set_scroll = set_scroll_to = 0;
	set_binding = set_editing = -1;
	p = SetPage(t, NULL);
	for (set_sel = -1, i = 0; i < p->count && set_sel < 0; i++) {
		if (SetSelectable(&p->settings[i])) set_sel = i;
	}
	S_LocalSound("misc/menu1.wav");
}

static void Settings_Open(void)
{
	if (tab != TAB_SETTINGS) set_return = tab;
	Page_Go(TAB_SETTINGS);
}

static void Settings_Close(void)
{
	set_binding = set_editing = -1;
	Page_Go(set_return == TAB_SETTINGS ? TAB_HOME : set_return);
	S_LocalSound("misc/menu3.wav");
}

static void Settings_EditCommit(void)
{
	settings_page *p = SetPage(set_tab, NULL);
	if (set_editing >= 0 && set_editing < p->count && p->settings[set_editing].cvar) {
		Cvar_Set(p->settings[set_editing].cvar, set_edit.text);
	}
	set_editing = -1;
}

// Enter / click on a row: the row's main action.
static void Settings_Activate(int idx)
{
	settings_page *p = SetPage(set_tab, NULL);
	setting *s;
	if (idx < 0 || idx >= p->count) return;
	s = &p->settings[idx];
	set_sel = idx;
	switch (s->type) {
		case stt_bind:
			set_binding = idx;
			break;
		case stt_string:
			set_editing = idx;
			CEditBox_Init(&set_edit, 40, 200);
			strlcpy(set_edit.text, s->cvar ? s->cvar->string : "", sizeof(set_edit.text));
			set_edit.pos = (int)strlen(set_edit.text);
			break;
		case stt_bool: case stt_action: case stt_named: case stt_enum: case stt_custom: case stt_playercolor:
			Settings_Step(s, 1);
			break;
		default:
			break;
	}
	S_LocalSound("misc/menu1.wav");
}

static void Settings_MoveSel(int dir)
{
	settings_page *p = SetPage(set_tab, NULL);
	int i = set_sel;
	do {
		i += dir;
	} while (i >= 0 && i < p->count && !SetSelectable(&p->settings[i]));
	if (i >= 0 && i < p->count) set_sel = i;
	set_follow = true;
}

// Keys while the settings page is up; true when used.
static qbool QSet_Key(int key, wchar unichar)
{
	settings_page *p = SetPage(set_tab, NULL);
	setting *s = (set_sel >= 0 && set_sel < p->count) ? &p->settings[set_sel] : NULL;

	if (set_binding >= 0) {
		if (key != K_ESCAPE && set_binding < p->count) Settings_BindTo(&p->settings[set_binding], key);
		set_binding = -1;
		S_LocalSound("misc/menu1.wav");
		return true;
	}
	if (set_editing >= 0) {
		if (key == K_ENTER) Settings_EditCommit();
		else if (key == K_ESCAPE) set_editing = -1;
		else CEditBox_Key(&set_edit, key, unichar);
		return true;
	}
	switch (key) {
		case K_ESCAPE:
			Settings_Close();
			return true;
		case K_TAB:
			Settings_Tab(set_tab + (keydown[K_SHIFT] ? -1 : 1));
			return true;
		case K_UPARROW: Settings_MoveSel(-1); return true;
		case K_DOWNARROW: Settings_MoveSel(1); return true;
		case K_MWHEELUP: set_scroll_to = max(0.0f, set_scroll_to - 120); return true;
		case K_MWHEELDOWN: set_scroll_to = min(set_scroll_max, set_scroll_to + 120); return true;
		case K_PGUP: set_scroll_to = max(0.0f, set_scroll_to - 400); return true;
		case K_PGDN: set_scroll_to = min(set_scroll_max, set_scroll_to + 400); return true;
		case K_LEFTARROW:
		case K_RIGHTARROW:
			if (s) { Settings_Step(s, key == K_RIGHTARROW ? 1 : -1); S_LocalSound("misc/menu1.wav"); }
			return true;
		case K_ENTER:
		case K_SPACE:
			Settings_Activate(set_sel);
			return true;
		case K_BACKSPACE:
		case K_DEL:
			if (s && s->type == stt_bind) Settings_Unbind(s);
			else if (s) Settings_ResetValue(s);
			S_LocalSound("misc/menu1.wav");
			return true;
		default:
			return false;
	}
}

// A slider row's track was clicked at canvas x.
static void Settings_SliderAt(int slot)
{
	settings_page *p = SetPage(set_tab, NULL);
	setting *s = &p->settings[set_row_idx[slot]];
	qwl_rect_t t = set_track[slot];
	float u = Clamp01((qwl_ui.mx - t.x) / t.w), v = s->min + (s->max - s->min) * u;
	if (s->step > 0) v = s->min + s->step * floor((v - s->min) / s->step + 0.5f);
	if (s->type == stt_intnum) *((int *)s->cvar) = (int)v;
	else if (s->cvar) Cvar_SetValue(s->cvar, v);
}

// Pickers: ‹ value ›, with the arrows as their own hit regions.
static void Draw_SetPicker(qwl_rect_t r, int slot, const char *value, qbool focus)
{
	qbool hl = UI_Hover() == HIT_SDEC0 + slot, hr = UI_Hover() == HIT_SINC0 + slot;
	qwl_text_t t = TLabel(10, COL_WHITE);
	t.track = 0.15f;
	UI_NineSlice(r, 8, "rr-surface-3", focus ? 0.95f : 0.7f);
	UI_TextBox(Rect(r.x + 28, r.y, r.w - 56, r.h), t, HA_CENTER, VA_MIDDLE, UI_Upper(value));
	UI_Region(HIT_SDEC0 + slot, Rect(r.x, r.y, r.w * 0.4f, r.h));
	UI_Region(HIT_SINC0 + slot, Rect(r.x + r.w * 0.6f, r.y, r.w * 0.4f, r.h));
	UI_ChevronButton(HIT_SDEC0 + slot, Rect(r.x + 4, r.y + r.h / 2 - 11, 22, 22), -1);
	UI_ChevronButton(HIT_SINC0 + slot, Rect(r.x + r.w - 26, r.y + r.h / 2 - 11, 22, 22), 1);
	(void)hl; (void)hr;
}

static void Draw_SetRow(qwl_rect_t row, int slot, int idx, setting *s)
{
	qbool focus = (idx == set_sel), hot = UI_Hover() == HIT_SROW0 + slot;
	qwl_rect_t ctl = Rect(row.x + row.w - 300 - 14, row.y + 6, 300, row.h - 12);
	qwl_text_t lab = TBody(13, focus ? COL_WHITE : COL_FG);

	UI_NineSlice(row, 8, focus ? "rr-surface-row-hot" : hot ? "rr-surface-row" : "rr-surface", focus || hot ? 1.0f : 0.55f);
	if (focus) UI_Fill(Rect(row.x, row.y + 8, 3, row.h - 16), COL_ACCENT);
	UI_TextFit(row.x + 18, row.y + row.h / 2 - UI_CapHeight(lab) / 2, lab, ctl.x - row.x - 30, s->label);
	UI_Region(HIT_SROW0 + slot, row);

	switch (s->type) {
		case stt_bool: {
			// a two-way switch: OFF | ON, the live side lit
			qbool on = s->cvar && Settings_NumValue(s) != 0;
			qwl_rect_t sw = Rect(ctl.x + ctl.w - 132, ctl.y, 132, ctl.h);
			qwl_text_t t = TLabel(9, COL_FG_DIM);
			t.track = 0.25f;
			UI_NineSlice(sw, 8, "rr-surface-3", 0.8f);
			UI_NineSlice(Rect(on ? sw.x + sw.w / 2 + 2 : sw.x + 3, sw.y + 3, sw.w / 2 - 5, sw.h - 6), 6, on ? "rr-accent" : "rr-button-dark-hot", 1.0f);
			t.color = on ? COL_FG_DIM : COL_WHITE;
			UI_TextBox(Rect(sw.x, sw.y, sw.w / 2, sw.h), t, HA_CENTER, VA_MIDDLE, "OFF");
			t.color = on ? COL_WHITE : COL_FG_DIM;
			UI_TextBox(Rect(sw.x + sw.w / 2, sw.y, sw.w / 2, sw.h), t, HA_CENTER, VA_MIDDLE, "ON");
			UI_Region(HIT_SINC0 + slot, sw);
			break;
		}
		case stt_num:
		case stt_intnum: {
			float v = Settings_NumValue(s), u = s->max > s->min ? Clamp01((v - s->min) / (s->max - s->min)) : 0;
			qwl_rect_t tr = Rect(ctl.x, ctl.y + ctl.h / 2 - 3, ctl.w - 70, 6);
			const char *txt = (s->step >= 1 || s->type == stt_intnum) ? va("%d", (int)floor(v + 0.5f)) : va("%.2f", v);
			UI_NineSlice(tr, 3, "rr-surface-3", 1.0f);
			UI_NineSlice(Rect(tr.x, tr.y, max(6.0f, tr.w * u), tr.h), 3, "rr-accent", 1.0f);
			UI_Circle(tr.x + tr.w * u, tr.y + tr.h / 2, focus ? 8 : 7, COL_WHITE);
			UI_TextBox(Rect(ctl.x, ctl.y, ctl.w, ctl.h), TS(F_DISPLAY, 13, 0.02f, COL_WHITE), HA_RIGHT, VA_MIDDLE, txt);
			set_track[slot] = tr;
			UI_Region(HIT_SSLIDE0 + slot, Rect(tr.x - 8, row.y, tr.w + 16, row.h));
			break;
		}
		case stt_named: case stt_enum: case stt_custom: case stt_playercolor:
			Draw_SetPicker(ctl, slot, Settings_ValueText(s), focus);
			break;
		case stt_action: {
			qwl_rect_t b = Rect(ctl.x + ctl.w - 132, ctl.y, 132, ctl.h);
			qwl_text_t t = TLabel(9, COL_WHITE);
			t.track = 0.25f;
			UI_NineSlice(b, 8, UI_Hover() == HIT_SINC0 + slot ? "rr-accent-hot" : "rr-accent", 1.0f);
			UI_TextBox(b, t, HA_CENTER, VA_MIDDLE, "RUN");
			UI_Region(HIT_SINC0 + slot, b);
			break;
		}
		case stt_bind: {
			int keys[2], k;
			float x = ctl.x + ctl.w;
			M_FindKeysForCommand(s->varname, keys);
			if (set_binding == idx) {
				qwl_text_t t = TLabel(9, COL_ACCENT_HOT);
				float a = 0.55f + 0.45f * (float)sin(curtime * 6);
				t.track = 0.25f;
				UI_NineSlice(Rect(ctl.x + ctl.w - 180, ctl.y, 180, ctl.h), 8, "rr-accent-dim", 1.0f);
				UI_NineSlice(Rect(ctl.x + ctl.w - 180, ctl.y, 180, ctl.h), 8, "rim-accent", a);
				UI_TextBox(Rect(ctl.x + ctl.w - 180, ctl.y, 180, ctl.h), t, HA_CENTER, VA_MIDDLE, "PRESS A KEY");
				break;
			}
			for (k = 1; k >= 0; k--) {
				const char *name;
				qwl_text_t t = TLabel(9, COL_WHITE);
				float w;
				if (keys[k] == -1) continue;
				name = UI_Upper(Key_KeynumToString(keys[k]));
				t.track = 0.12f;
				w = max(44.0f, UI_TextWidth(t, name) + 22);
				x -= w;
				UI_NineSlice(Rect(x, ctl.y, w, ctl.h), 6, "rr-surface-3", 1.0f);
				UI_Fill(Rect(x + 4, ctl.y + ctl.h - 3, w - 8, 2), QWL_RGB(0x000000, 90));   // keycap lip
				UI_TextBox(Rect(x, ctl.y, w, ctl.h - 2), t, HA_CENTER, VA_MIDDLE, name);
				x -= 6;
			}
			if (keys[0] == -1) {
				qwl_text_t t = TLabel(9, COL_FG_DIM);
				t.track = 0.25f;
				UI_TextBox(Rect(ctl.x, ctl.y, ctl.w, ctl.h), t, HA_RIGHT, VA_MIDDLE, "UNBOUND");
			}
			break;
		}
		case stt_string:
		case stt_skin: {
			qwl_rect_t f = ctl;
			qwl_text_t t = TS(F_BODY, 12, 0, COL_WHITE);
			qbool edit = (set_editing == idx);
			UI_NineSlice(f, 8, "rr-surface", 1.0f);
			if (edit) UI_NineSlice(f, 8, "rim-accent", 0.9f);
			UI_TextFit(f.x + 12, f.y + f.h / 2 - UI_CapHeight(t) / 2, t, f.w - 24, edit ? set_edit.text : Settings_ValueText(s));
			if (edit && fmod(curtime, 1.0) < 0.55) {
				float cx = f.x + 12 + min(f.w - 26, UI_TextWidth(t, set_edit.text)) + 1;
				UI_Fill(Rect(cx, f.y + 7, 1.5f, f.h - 14), COL_WHITE);
			}
			break;
		}
		default:
			break;
	}
}

static void Draw_SetHelp(qwl_rect_t r, setting *s)
{
	qwl_rect_t in = RInset(r, 24);
	const char *desc = NULL, *def = NULL, *var = NULL;
	qwl_text_t k = TLabel(8, COL_FG_DIM);
	k.track = 0.3f;

	UI_NineSlice(r, 16, "rr-surface-grad", 1.0f);
	if (!s) return;
	if (s->cvar && s->type != stt_intnum) var = s->cvar->name;
	if (s->type == stt_bind) var = s->varname;
	if (var) Help_VarInfo(var, &desc, &def);
	if (s->description) desc = s->description;

	Draw_PanelTitle(in.x, in.y, "ABOUT THIS SETTING");
	in.y += 34;
	UI_TextAt(in.x, in.y, THead(22, COL_WHITE), s->label);
	in.y += 40;
	if (s->type == stt_bind) {
		UI_TextAt(in.x, in.y, k, "COMMAND");
		UI_TextAt(in.x, in.y + 16, TS(F_BODY, 13, 0, COL_ACCENT_HOT), s->varname);
		in.y += 44;
	}
	else if (var) {
		UI_TextAt(in.x, in.y, k, "VARIABLE");
		UI_TextAt(in.x, in.y + 16, TS(F_BODY, 13, 0, COL_ACCENT_HOT), var);
		UI_TextAt(in.x + in.w * 0.55f, in.y, k, "DEFAULT");
		UI_TextAt(in.x + in.w * 0.55f, in.y + 16, TS(F_BODY, 13, 0, COL_FG), s->cvar ? s->cvar->defaultvalue : (def ? def : "-"));
		in.y += 44;
	}
	UI_Fill(Rect(in.x, in.y, in.w, 1), QWL_RGB(0xffffff, 18));
	in.y += 18;
	UI_Paragraph(in.x, in.y, TBody(12, COL_FG_2), in.w, 19,
	             desc && desc[0] ? desc : "No description for this one yet.");

	// how to drive it
	{
		const char *hint = s->type == stt_bind ? "ENTER  rebind      BACKSPACE  unbind"
		                 : s->type == stt_string ? "ENTER  edit, ENTER again to save"
		                 : s->type == stt_action ? "ENTER  run"
		                 : "LEFT / RIGHT  change      BACKSPACE  default";
		qwl_text_t t = TLabel(8, COL_FG_DIM);
		t.track = 0.2f;
		UI_TextAt(in.x, r.y + r.h - 70, t, hint);
	}
	if (s->type != stt_action && s->type != stt_bind) {
		UI_Button(HIT_SRESET, Rect(in.x, r.y + r.h - 24 - 34, in.w, 34), BTN_MUTED, "RESET TO DEFAULT", 0);
	}
}

static void Draw_Settings(float dt)
{
	float m = max(48.0f, CW * 0.05f), e, old;
	qwl_rect_t page = Rect(m, BAR_H + 30, CW - 2 * m, CH - BAR_H - 30 - 37 - 22);
	qwl_rect_t head = RCutTop(&page, 52, 14), tabs = RCutTop(&page, 34, 18);
	qwl_rect_t help = RCutRight(&page, min(420.0f, page.w * 0.3f), 24), list = page;
	settings_page *p = SetPage(set_tab, NULL);
	setting *focus = NULL;
	int i, slot = 0;

	if (set_sel < 0 || set_sel >= p->count || !SetSelectable(&p->settings[set_sel])) {
		for (set_sel = -1, i = 0; i < p->count && set_sel < 0; i++) {
			if (SetSelectable(&p->settings[i])) set_sel = i;
		}
	}

	// header: title, show-advanced switch, back
	e = HeaderIn(0, 0, 0.6f); old = PushAlpha(e);
	{
		qwl_text_t k = TLabel(9, COL_ACCENT);
		k.track = 0.45f;
		UI_TextAt(head.x + 30 * (1 - e), head.y, k, "QWLEAGUE CLIENT");
		UI_TextAt(head.x + 30 * (1 - e), head.y + 18, THead(36, COL_WHITE), "SETTINGS");
	}
	{
		qbool adv = menu_advanced.integer != 0;
		qwl_rect_t b = Rect(head.x + head.w - 120, head.y + 14, 120, 34);
		qwl_rect_t sw = Rect(b.x + b.w - 188, b.y, 188, 34);   // the cog or ESC closes the page
		qwl_text_t t = TLabel(9, COL_FG_2);
		t.track = 0.2f;
		UI_NineSlice(sw, 8, "rr-surface-3", 0.8f);
		UI_TextBox(Rect(sw.x + 14, sw.y, 0, sw.h), t, HA_LEFT, VA_MIDDLE, "ADVANCED");
		UI_NineSlice(Rect(sw.x + sw.w - 60, sw.y + 7, 48, 20), 10, adv ? "rr-accent" : "rr-button-dark-hot", 1.0f);
		UI_Circle(adv ? sw.x + sw.w - 22 : sw.x + sw.w - 50, sw.y + 17, 7, COL_WHITE);
		UI_Region(HIT_SADV, sw);
	}
	PopAlpha(old);

	// category tabs with the gliding underline
	e = HeaderIn(1, 0.06f, 0.6f); old = PushAlpha(e);
	{
		qwl_text_t t = THead(15, COL_FG_DIM);
		float x = tabs.x, tx = 0, tw = 0;
		t.track = 0.08f;
		for (i = 0; i < SET_TABS; i++) {
			const char *name;
			float w;
			SetPage(i, &name);
			name = UI_Upper(name);
			w = UI_TextWidth(t, name);
			t.color = i == set_tab ? COL_WHITE : UI_Hover() == HIT_STAB0 + i ? COL_FG : COL_FG_DIM;
			UI_TextBox(Rect(x, tabs.y, w, tabs.h - 4), t, HA_LEFT, VA_MIDDLE, name);
			UI_Region(HIT_STAB0 + i, Rect(x - 12, tabs.y, w + 24, tabs.h));
			if (i == set_tab) { tx = x; tw = w; }
			x += w + 34;
		}
		if (stab_x < 0) { stab_x = tx; stab_w = tw; }
		stab_x = UI_Ease(stab_x, tx, dt, 16.0f);
		stab_w = UI_Ease(stab_w, tw, dt, 16.0f);
		UI_Pic(Rect(tabs.x, tabs.y + tabs.h - 1, tabs.w, 1), "line-fade", 0.5f);
		UI_Pic(Rect(stab_x + stab_w / 2 - 50, tabs.y + tabs.h - 14, 100, 20), "glow-line", 0.9f);
		UI_Fill(Rect(stab_x, tabs.y + tabs.h - 3, stab_w, 3), COL_ACCENT);
	}
	PopAlpha(old);

	// rows: laid out top to bottom, scrolled, faded at the edges
	{
		float y = 0, total = 0;
		for (i = 0; i < p->count; i++) if (SetVisible(&p->settings[i])) total += SetRowHeight(&p->settings[i]) + 4;
		set_scroll_max = max(0.0f, total - list.h);
		// after a keyboard move, bring the focused row into view (the wheel
		// and the scrollbar are free to leave it behind)
		for (i = 0; set_follow && i < p->count; i++) {
			setting *s = &p->settings[i];
			if (!SetVisible(s)) continue;
			if (i == set_sel) {
				if (y < set_scroll_to) set_scroll_to = y - (i > 0 ? 56 : 0);
				else if (y + SetRowHeight(s) > set_scroll_to + list.h) set_scroll_to = y + SetRowHeight(s) - list.h + 8;
			}
			y += SetRowHeight(s) + 4;
		}
		set_follow = false;
		set_scroll_to = bound(0, set_scroll_to, set_scroll_max);
		set_scroll = UI_Ease(set_scroll, set_scroll_to, dt, 14.0f);

		y = list.y - set_scroll;
		for (i = 0; i < p->count; i++) {
			setting *s = &p->settings[i];
			float h, vis, a;
			if (!SetVisible(s)) continue;
			h = SetRowHeight(s);
			vis = min(Clamp01((y - list.y + h * 0.7f) / (h * 0.7f)), Clamp01((list.y + list.h - y) / h));
			if (vis > 0.01f) {
				a = HeaderIn(2 + min(slot, 14), 0.03f, 0.5f);
				old = PushAlpha(vis * a);
				if (s->type == stt_separator) {
					qwl_text_t t = TLabel(11, COL_WHITE);
					t.track = 0.3f;
					UI_Fill(Rect(list.x, y + h - 22, 3, UI_CapHeight(t) + 2), COL_ACCENT);
					UI_TextAt(list.x + 12, y + h - 21, t, UI_Upper(s->label));
				}
				else if (s->type != stt_blank && slot < SET_ROWS_MAX) {
					set_row_idx[slot] = i;
					qwl_ui.inert = vis < 0.9f;
					Draw_SetRow(Rect(list.x + 30 * (1 - a), y, list.w, h), slot, i, s);
					qwl_ui.inert = false;
					slot++;
				}
				PopAlpha(old);
			}
			y += h + 4;
		}
		if (set_scroll_max > 0) {
			float th = list.h * list.h / (list.h + set_scroll_max), ty = list.y + (list.h - th) * set_scroll / set_scroll_max;
			UI_NineSlice(Rect(list.x + list.w + 8, ty, 4, th), 2, "rr-white", 0.18f);
		}
	}

	// help for the row under the mouse, else the focused one
	{
		int h = UI_Hover();
		if (h >= HIT_SROW0 && h < HIT_SROW0 + SET_ROWS_MAX) focus = &p->settings[set_row_idx[h - HIT_SROW0]];
		else if (set_sel >= 0) focus = &p->settings[set_sel];
		e = HeaderIn(3, 0.06f, 0.6f); old = PushAlpha(e);
		Draw_SetHelp(ROffset(help, 20 * (1 - e), 0), focus);
		PopAlpha(old);
	}
}

// ---------------------------------------------------------------------------
// entry points

static void TryLoadFont(void)
{
	if (font_tried) {
		return;
	}
	font_tried = true;
	// the UI's fonts load into their own charset slots (qwl_ui.c); the
	// player's console font is theirs to choose
}

void Menu_QWLeague_Enter(void)
{
	TryLoadFont();
}

static float quiet = 0;   // dimming over the page ground, eased

static void Draw_Page(qwl_tab_t t, float dt)
{
	switch (t) {
		case TAB_HOME:    Draw_Home(dt); break;
		case TAB_PLAY:    Draw_Play(dt); break;
		case TAB_LADDER:  Draw_Ladder(dt); break;
		case TAB_SHOP:    Draw_Shop(dt); break;
		case TAB_PROFILE: Draw_Profile(dt); break;
		case TAB_SETTINGS: Draw_Settings(dt); break;
		case TAB_CLANS:   Draw_Clans(dt); break;
		case TAB_CLIPS:   Draw_Clips(dt); break;
		case TAB_MATCH:   Draw_MatchReport(dt); break;
		case TAB_TOURN:   Draw_Tournaments(dt); break;
		default: break;
	}
}

// A name under the pointer is a profile about to be opened: fetch it now, and
// once it's in, start its cover and frame (stills and streams) so the page
// opens with them already playing.
static void Prefetch_Hovered(void)
{
	int h = UI_Hover();
	const char *who = NULL;
	char cover[32], frame[32];
	if (h >= HIT_LROW0 && h <= HIT_LROW_LAST) who = lrow_names[h - HIT_LROW0];
	else if (h >= HIT_LPOD0 && h <= HIT_LPOD2) who = lpod_names[h - HIT_LPOD0];
	else if (h >= HIT_CMEMBER0 && h <= HIT_CMEMBER_LAST) who = clan_member_hit[h - HIT_CMEMBER0];
	else if (h >= HIT_POPP0 && h <= HIT_POPP_LAST) who = prof_opp[h - HIT_POPP0];
	else if (h >= HIT_CLIPOWN0 && h <= HIT_CLIPOWN_LAST) who = clip_hit[h - HIT_CLIPOWN0].owner;
	else if (h >= HIT_CLIPPOV0 && h <= HIT_CLIPPOV_LAST) who = clip_hit[h - HIT_CLIPPOV0].perspective_user;
	else if (h >= HIT_MRNAME0 && h <= HIT_MRNAME_LAST) who = mr_names[h - HIT_MRNAME0];
	// a page's nav item under the pointer: its data now
	if (h == HIT_TAB0 + TAB_TOURN) { static qwl_tourns_t t; QWL_API_Tournaments(&t); }
	else if (h == HIT_TAB0 + TAB_CLANS) { static qwl_clans_t c; QWL_API_Clans("4on4", &c); }
	else if (h == HIT_TAB0 + TAB_CLIPS) { static qwl_clips_t c; QWL_API_Clips(NULL, "new", "", &c); }
	else if (h == HIT_TAB0 + TAB_LADDER) { static qwl_ladder_t l; QWL_API_Ladder(qwl_mock_modes[ladder_mode].id, &l); }
	else if (h >= HIT_TO_CARD0 && h <= HIT_TO_CARD_LAST) Preload_Tournament(tour_card_slug[h - HIT_TO_CARD0], false);
	else if (h == HIT_TO_FEAT || h == HIT_TO_STAGE || h == HIT_TO_FEATSTAND) Preload_Tournament(tour_card_slug[QWL_TOURN_MAX - 1], false);
	if (!who || !who[0]) return;
	{
		int sd = Seed_Find(who);
		if (sd >= 0) {
			UI_Warm(va("covers/%s", seeds[sd].cover[0] ? seeds[sd].cover : "cover-2"), va("cover-%s", seeds[sd].cover[0] ? seeds[sd].cover : "cover-2"));
			if (!strncmp(seeds[sd].frame, "frame-", 6)) UI_Warm(va("frames/%s", seeds[sd].frame), seeds[sd].frame);
		}
	}
	if (QWL_API_ProfilePrefetch(who, cover, frame, sizeof(cover))) {
		const char *cv = cover[0] ? cover : "cover-2";
		UI_Warm(va("covers/%s", cv), va("cover-%s", cv));
		if (!strncmp(frame, "frame-", 6)) UI_Warm(va("frames/%s", frame), frame);
	}
}

void Menu_QWLeague_Draw(void)
{
	float dt;

	UI_BeginFrame();
	dt = (float)(last_frame ? min(0.1, curtime - last_frame) : 0.016);
	last_frame = curtime;

	// over a replay the screen is only its controls (and the pointer while they show)
	if (QWL_Clip_Active()) {
		qbool IN_QuakeMouseCursorRequired(void);
		Draw_Replay(dt);
		UI_SetGammaComp(0, 1);
		if (rp_vis > 0.05f && IN_QuakeMouseCursorRequired()) {
			float cx = scr_pointer_state.x / (float)vid.width * CW, cy = scr_pointer_state.y / (float)vid.height * CH;
			UI_Pic(Rect(cx - 22 * 0.06f, cy - 22 * 0.04f, 22, 22), "ui-cursor", rp_vis);
		}
		UI_EndFrame();
		UI_FinishFrame();
		return;
	}

	Queue_Think();

	Draw_Backdrop();

	if (!QWL_API_SignedIn()) {
		Draw_SignInScreen();
	}
	else {
		float pt = PageTime();
		int dir = PageOrder(tab) >= PageOrder(page_prev) ? 1 : -1;
		// the older list pages want a quieter ground; it cross-fades with them
		quiet = UI_Ease(quiet, 0.0f, dt, 10.0f);
		if (quiet > 0.01f) Fill(0, BAR_H, CW, CH - BAR_H, RGBA_TO_COLOR(8, 8, 10, (int)(170 * quiet)));
		if (pt < PG_OUT && page_prev != tab) {
			float p = Clamp01(pt / PG_OUT), old = PushAlpha(1 - EaseOutQuint(p));
			qwl_ui.inert = true;
			qwl_ui.ox = -dir * 56 * EaseInCubic(p);
			Draw_Page(page_prev, dt);
			qwl_ui.ox = 0;
			qwl_ui.inert = false;
			PopAlpha(old);
		}
		{
			float e = EaseOutQuint(Clamp01((pt - PG_IN_AT) / PG_IN));
			if (e > 0.003f) {
				float old = PushAlpha(e);
				qwl_ui.ox = dir * 72 * (1 - e);
				Draw_Page(tab, dt);
				qwl_ui.ox = 0;
				PopAlpha(old);
			}
			// a sweep of light along the bar's lower edge, in the direction of travel
			if (pt < 0.7f && page_prev != tab) {
				float u = EaseInOutCubic(Clamp01(pt / 0.7f)), w = CW * 0.45f;
				float x = dir > 0 ? -w + (CW + w) * u : CW - (CW + w) * u;
				UI_Pic(Rect(x, BAR_H - 10, w, 22), "glow-line", 0.55f * (float)sin(u * M_PI));
			}
		}
		Draw_TopBar();
		Draw_FooterHints();
		Draw_ClipModal();
	}

	// our own pointer, last and in real pixels (the engine's is hidden while
	// this screen is up: cl_screen.c SCR_DrawCursor)
	{
		qbool IN_QuakeMouseCursorRequired(void);
		if (IN_QuakeMouseCursorRequired()) {
			float cx = scr_pointer_state.x / (float)vid.width * CW, cy = scr_pointer_state.y / (float)vid.height * CH;
			float sz = 22;
			UI_Pic(Rect(cx - sz * 0.06f, cy - sz * 0.04f, sz, sz), "ui-cursor", 1.0f);
		}
	}

	UI_EndFrame(); // hover resolves against the regions this frame registered
	if (QWL_API_SignedIn()) {
		Preload_Startup();
		Prefetch_Hovered();
		if (tab == TAB_TOURN && tour_view) Preload_Tournament(tour_slug, true);
	}
	UI_FinishFrame();

	if (qwl_autoshot.integer) {
		static double held_since;
		autoshot_frame++;
		// hold the profile shot until its data is in (at most 8 s)
		if (autoshot_frame == 261) {
			static qwl_profile_t P;
			qwl_me_t me = QWL_API_Me();
			QWL_API_Profile(me.username, &P);
			if (!held_since) held_since = curtime;
			if (P.state == QWL_LADDER_LOADING && curtime - held_since < 8) autoshot_frame--;
		}
		switch (autoshot_frame) {
			case  20: if (qwl_autoshot.integer == 2) Cbuf_AddText("vid_restart\n"); break;   // 2: also prove the UI survives a video restart
			case  30: Page_Go(TAB_HOME); break;
			case  50: Cbuf_AddText("screenshot qwl_home.png\n"); break;
			case  55: Page_Go(TAB_PLAY); break;
			case  60: Cbuf_AddText("qwl_debug\nscreenshot qwl_play.png\n"); break;
			case  90: Page_Go(TAB_LADDER); break;
			case 120: Cbuf_AddText("screenshot qwl_ladder_load.png\n"); break;
			case 124: Ladder_Mode(3); break;
			case 140: Cbuf_AddText("screenshot qwl_ladder_4on4.png\n"); break;
			case 142: Ladder_Mode(0); Page_Go(TAB_HOME); break;
			case 146: Page_Go(TAB_LADDER); Cvar_SetValue(&qwl_page_time, 0.08f); break;   // home -> ladder frames
			case 150: Cbuf_AddText("screenshot qwl_page_t1.png\n"); break;
			case 152: Cvar_SetValue(&qwl_page_time, 0.30f); break;
			case 156: Cbuf_AddText("screenshot qwl_page_t2.png\n"); break;
			case 158: Cvar_SetValue(&qwl_page_time, 0.55f); break;
			case 162: Cbuf_AddText("screenshot qwl_page_t3.png\n"); break;
			case 164: Cvar_SetValue(&qwl_page_time, -1); break;
			case 170: Cbuf_AddText("screenshot qwl_ladder.png\n"); break;
			case 174: Page_Go(TAB_SHOP); break;
			case 180: Cbuf_AddText("screenshot qwl_shop.png\n"); break;
			case 184: Shop_Tab(2); break;
			case 190: Cbuf_AddText("screenshot qwl_shop_frames.png\n"); break;
			case 191: Shop_Tab(1); break;
			case 196: shop_scroll = shop_scroll_to = 230; break;
			case 200: Cbuf_AddText("screenshot qwl_shop_scrolled.png\n"); break;
			case 204: Shop_Tab(0); break;
			case 210: Page_Go(TAB_PROFILE); break;
			case 236: Profile_Mode(2); break;
			case 262: Cbuf_AddText("screenshot qwl_profile.png\n"); break;
			case 264: Settings_Open(); break;
			case 266: Cbuf_AddText("screenshot qwl_settings.png\n"); break;
			case 267: Settings_Tab(3); break;
			case 268: Cbuf_AddText("screenshot qwl_settings_binds.png\n"); break;
			case 270: Page_Go(TAB_PLAY); mode_sel = 3; Queue_Set(Q_FOUND); break;
			case 300: Cbuf_AddText("screenshot qwl_found.png\n"); break;
			case 330: mode_sel = 0; Queue_Set(Q_SEARCHING); qstamp -= 5; break;
			case 360: Cbuf_AddText("screenshot qwl_search.png\n"); break;
			case 370: Queue_Set(Q_IDLE); Page_Go(TAB_HOME); Promo_Select(4); promo_t0 = curtime - 3; break;
			case 385: Cbuf_AddText("screenshot qwl_home_ladder.png\n"); break;
			case 390: Promo_Select(5); promo_t0 = curtime - 3; break;
			case 405: Cbuf_AddText("screenshot qwl_home2.png\n"); break;
			case 410: Promo_Select(1); Cvar_SetValue(&qwl_promo_time, 0.12f); break;   // transition frames
			case 416: Cbuf_AddText("screenshot qwl_home_t1.png\n"); break;
			case 418: Cvar_SetValue(&qwl_promo_time, 0.36f); break;
			case 424: Cbuf_AddText("screenshot qwl_home_t2.png\n"); break;
			case 426: Cvar_SetValue(&qwl_promo_time, 0.70f); break;
			case 432: Cbuf_AddText("screenshot qwl_home_mid.png\n"); break;
			case 436: Cvar_SetValue(&qwl_promo_time, -1); break;
			case 440: Page_Go(TAB_CLANS); break;
			case 449: if (clan_list_cache.state != QWL_LADDER_READY && curtime - page_t0 < 6) autoshot_frame--; break;   // hold for the directory
			case 452: Cbuf_AddText("screenshot qwl_clans.png\n"); break;
			case 454: Clans_Open(0, Rect(0, 0, 0, 0)); break;
			case 456: Cvar_SetValue(&qwl_page_time, 0.9f); break;   // mid-reveal (ClanClock follows it)
			case 460: Cbuf_AddText("screenshot qwl_clan_reveal.png\n"); break;
			case 462: Cvar_SetValue(&qwl_page_time, -1); break;
			case 470: Cbuf_AddText("screenshot qwl_clan.png\n"); break;
			case 480: Cbuf_AddText("quit\n"); break;
			default: break;
		}
	}
}

static void Activate(int id)
{
	if (id == HIT_TAB0 + TAB_PROFILE) {
		// the nav's PROFILE (and the avatar) is always your own
		prof_hist_n = 0;
		if (tab == TAB_PROFILE) { if (prof_user[0]) Profile_Show("", 0); }
		else { prof_user[0] = '\0'; prof_tab = 0; Page_Go(TAB_PROFILE); }
		S_LocalSound("misc/menu1.wav");
	}
	else if (id == HIT_TAB0 + TAB_CLANS && tab == TAB_CLANS && clan_view) { Clans_Back(); }
	else if (id == HIT_TAB0 + TAB_TOURN && tab == TAB_TOURN && tour_view) { Tour_Back(); }
	else if (id >= HIT_TAB0 && id <= HIT_TAB9) {
		Page_Go((qwl_tab_t)(id - HIT_TAB0));
		S_LocalSound("misc/menu1.wav");
	}
	else if (id >= HIT_MODE0 && id <= HIT_MODE5) {
		int grid[QWL_MODES], n = GridModes(grid);
		if (qstate == Q_IDLE && id - HIT_MODE0 < n) {
			mode_sel = grid[id - HIT_MODE0];
			S_LocalSound("misc/menu1.wav");
		}
	}
	else if (id == HIT_SOLO || id == HIT_PREMADE) {
		int grid[QWL_MODES];
		if (qstate == Q_IDLE && premade != (id == HIT_PREMADE)) {
			premade = (id == HIT_PREMADE);
			GridModes(grid);
			mode_sel = grid[0];
			S_LocalSound("misc/menu1.wav");
		}
	}
	else if (id == HIT_PRIMARY) {
		Queue_Primary();
	}
	else if (id == HIT_HOME)          { Page_Go(TAB_HOME); S_LocalSound("misc/menu1.wav"); }
	else if (id >= HIT_PROMO0 && id <= HIT_PROMO5) { Promo_Select(id - HIT_PROMO0); S_LocalSound("misc/menu1.wav"); }
	else if (id == HIT_CTA_SHOP) {
		// the slide's own call to action
		const qwl_promo_t *p = &promos[promo_sel];
		if (p->cta_kind == CTA_SITE) QWL_API_OpenSite(p->cta_path);
		else Page_Go((p->cta_kind == CTA_LADDER) ? TAB_LADDER : TAB_SHOP);
		S_LocalSound("misc/menu2.wav");
	}
	else if (id == HIT_CTA_PLAY)      { Page_Go(TAB_PLAY); S_LocalSound("misc/menu2.wav"); }
	else if (id == HIT_SHOP_ALL || (id >= HIT_SHOPTILE0 && id <= HIT_SHOPTILE3)) { Page_Go(TAB_SHOP); S_LocalSound("misc/menu1.wav"); }
	else if (id == HIT_UPC_T0 || id == HIT_UPC_T1)                     { QWL_API_OpenSite("/tournaments"); S_LocalSound("misc/menu1.wav"); }
	else if (id == HIT_UPC_ALL || (id >= HIT_UPC_M0 && id <= HIT_UPC_M6)) { QWL_API_OpenSite("/schedule"); S_LocalSound("misc/menu1.wav"); }
	else if (id >= HIT_LMODE0 && id <= HIT_LMODE6) { Ladder_Mode(id - HIT_LMODE0); }
	else if (id >= HIT_LROW0 && id <= HIT_LROW_LAST) { Profile_Open(lrow_names[id - HIT_LROW0]); }
	else if (id >= HIT_LPOD0 && id <= HIT_LPOD2)     { Profile_Open(lpod_names[id - HIT_LPOD0]); }
	else if (id == HIT_LSTATS)        { QWL_API_OpenSite(va("/ladder/statistics?mode=%s", qwl_mock_modes[ladder_mode].id)); S_LocalSound("misc/menu1.wav"); }
	else if (id >= HIT_PMODE0 && id <= HIT_PMODE6)   { Profile_Mode(id - HIT_PMODE0); }
	else if (id >= HIT_PTAB0 && id <= HIT_PTAB6)     { Profile_Tab(id - HIT_PTAB0); }
	else if (id == HIT_PSEEALL)       { Profile_Tab(1); }
	else if (id == HIT_PSTATS)        { stat_mode = prof_mode + 1; stat_t0 = curtime; Profile_Tab(2); }
	else if (id == HIT_PALL)          { QWL_API_OpenSite(va("/p/%s", ProfileWho())); S_LocalSound("misc/menu1.wav"); }
	else if (id == HIT_PBACK)         { Profile_Back(); }
	else if (id >= HIT_POPP0 && id <= HIT_POPP_LAST) { Profile_Open(prof_opp[id - HIT_POPP0]); }
	else if (id >= HIT_SMODE0 && id <= HIT_SMODE7) {
		qwl_profile_t *P = (qwl_profile_t *)Q_calloc(1, sizeof(qwl_profile_t));
		QWL_API_Profile(ProfileWho(), P);
		Stat_Mode(id - HIT_SMODE0, P);
		Q_free(P);
	}
	else if (id >= HIT_PMATCH0 && id <= HIT_PMATCH_LAST) { MatchReport_Open(prof_match_ids[id - HIT_PMATCH0]); }
	else if (id >= HIT_MRNAME0 && id <= HIT_MRNAME_LAST) { Profile_Open(mr_names[id - HIT_MRNAME0]); }
	else if (id >= HIT_MRWATCH0 && id <= HIT_MRWATCH4) { QWL_Clip_Play(&mr_watch[id - HIT_MRWATCH0]); S_LocalSound("misc/menu2.wav"); }
	else if (id >= HIT_MRHUB0 && id <= HIT_MRHUB4)     { if (mr_hub[id - HIT_MRHUB0][0]) QWL_API_OpenURL(mr_hub[id - HIT_MRHUB0]); S_LocalSound("misc/menu1.wav"); }
	else if (id == HIT_MRBACK)        { MatchReport_Back(); }
	else if (id == HIT_TO_FEAT || id == HIT_TO_STAGE) { Tour_Open(tour_card_slug[QWL_TOURN_MAX - 1]); }
	else if (id == HIT_TO_FEATSTAND)  { Tour_Open(tour_card_slug[QWL_TOURN_MAX - 1]); tour_tab = 1; }
	else if (id >= HIT_TO_CARD0 && id <= HIT_TO_CARD_LAST) { Tour_Open(tour_card_slug[id - HIT_TO_CARD0]); }
	else if (id == HIT_TO_LTAB0 || id == HIT_TO_LTAB1) { if (tour_list_tab != id - HIT_TO_LTAB0) { tour_list_tab = id - HIT_TO_LTAB0; tour_tab_t0 = curtime; S_LocalSound("misc/menu1.wav"); } }
	else if (id >= HIT_TO_REGION0 && id <= HIT_TO_REGION4) { if (tour_region != id - HIT_TO_REGION0) { tour_region = id - HIT_TO_REGION0; tour_tab_t0 = curtime; S_LocalSound("misc/menu1.wav"); } }
	else if (id >= HIT_TO_TAB0 && id <= HIT_TO_TAB4) { Tour_Tab(id - HIT_TO_TAB0); }
	else if (id >= HIT_TO_DIV0 && id <= HIT_TO_DIV3) { if (tour_div != id - HIT_TO_DIV0) { tour_div = id - HIT_TO_DIV0; tour_tab_t0 = curtime; S_LocalSound("misc/menu1.wav"); } }
	else if (id >= HIT_TO_DIVCARD0 && id <= HIT_TO_DIVCARD3) { tour_div = id - HIT_TO_DIVCARD0; Tour_Tab(1); }
	else if (id >= HIT_TO_FIX0 && id <= HIT_TO_FIX_LAST) { if (tour_fix_match[id - HIT_TO_FIX0] > 0) MatchReport_Open(tour_fix_match[id - HIT_TO_FIX0]); }
	else if (id >= HIT_TO_NAME0 && id <= HIT_TO_NAME_LAST) { Profile_Open(tour_names[id - HIT_TO_NAME0]); }
	else if (id == HIT_TO_CRUMB)      { Tour_Back(); }
	else if (id == HIT_MRWEB)         { QWL_API_OpenSite(va("/matchreport/%d", mr_id)); S_LocalSound("misc/menu1.wav"); }
	else if (id >= HIT_CLIP0 && id <= HIT_CLIP_LAST) {
		if (clip_hit[id - HIT_CLIP0].has_demo) { QWL_Clip_Play(&clip_hit[id - HIT_CLIP0]); S_LocalSound("misc/menu2.wav"); }
	}
	else if (id == HIT_CLPLAY)        { QWL_Clip_Play(&clip_hit[0]); S_LocalSound("misc/menu2.wav"); }
	else if (id >= HIT_CLIPOWN0 && id <= HIT_CLIPOWN_LAST) { Profile_Open(clip_hit[id - HIT_CLIPOWN0].owner); }
	else if (id >= HIT_CLIPPOV0 && id <= HIT_CLIPPOV_LAST) { Profile_Open(clip_hit[id - HIT_CLIPPOV0].perspective_user); }
	else if (id >= HIT_CLSORT0 && id <= HIT_CLSORT2) { Clips_Filter(id - HIT_CLSORT0, clips_mode); }
	else if (id >= HIT_CLMODE0 && id <= HIT_CLMODE7) { Clips_Filter(clips_sort, id - HIT_CLMODE0); }
	else if (id == HIT_CLFIND)        { QWL_API_OpenSite("/recent"); S_LocalSound("misc/menu1.wav"); }
	else if (id == HIT_CLIPCANCEL) {
		if (QWL_Clip_Status().state == QWL_CLIP_FAILED) QWL_Clip_Dismiss();
		else QWL_Clip_Cancel();
		S_LocalSound("misc/menu3.wav");
	}
	else if (id == HIT_PCUSTOM)       { QWL_API_OpenSite("/settings"); S_LocalSound("misc/menu1.wav"); }
	else if (id >= HIT_STAB0 && id <= HIT_STAB6)     { Settings_Tab(id - HIT_STAB0); }
	else if (id >= HIT_SROW0 && id <= HIT_SROW_LAST) {
		settings_page *p = SetPage(set_tab, NULL);
		int idx = set_row_idx[id - HIT_SROW0];
		if (set_editing >= 0 && set_editing != idx) Settings_EditCommit();
		if (p->settings[idx].type == stt_bind || p->settings[idx].type == stt_string) Settings_Activate(idx);
		else set_sel = idx;
	}
	else if ((id >= HIT_SDEC0 && id <= HIT_SDEC_LAST) || (id >= HIT_SINC0 && id <= HIT_SINC_LAST)) {
		qbool inc = id >= HIT_SINC0;
		int slot = id - (inc ? HIT_SINC0 : HIT_SDEC0);
		settings_page *p = SetPage(set_tab, NULL);
		set_sel = set_row_idx[slot];
		Settings_Step(&p->settings[set_sel], inc ? 1 : -1);
		S_LocalSound("misc/menu1.wav");
	}
	else if (id >= HIT_SSLIDE0 && id <= HIT_SSLIDE_LAST) { set_sel = set_row_idx[id - HIT_SSLIDE0]; Settings_SliderAt(id - HIT_SSLIDE0); }
	else if (id == HIT_SADV)          { Cvar_SetValue(&menu_advanced, menu_advanced.integer ? 0 : 1); S_LocalSound("misc/menu1.wav"); }
	else if (id == HIT_SBACK)         { Settings_Close(); }
	else if (id == HIT_SRESET)        { settings_page *p = SetPage(set_tab, NULL); if (set_sel >= 0) Settings_ResetValue(&p->settings[set_sel]); S_LocalSound("misc/menu1.wav"); }
	else if (id == HIT_SETTINGS)      { if (tab == TAB_SETTINGS) Settings_Close(); else { Settings_Open(); S_LocalSound("misc/menu1.wav"); } }
	else if (id >= HIT_SHTAB0 && id <= HIT_SHTAB4)   { Shop_Tab(id - HIT_SHTAB0); }
	else if (id >= HIT_SHITEM0 && id <= HIT_SHITEM_LAST) { Shop_Select(shop_hit_item[id - HIT_SHITEM0]); }
	else if (id == HIT_SHHIDE)        { shop_hide_owned = !shop_hide_owned; shop_scroll = shop_scroll_to = 0; S_LocalSound("misc/menu1.wav"); }
	else if (id == HIT_SHRUNES)       { QWL_API_OpenSite("/shop"); S_LocalSound("misc/menu1.wav"); }
	else if (id == HIT_SHBUY && shop_sel >= 0 && QWL_API_Action(NULL, 0) != QWL_ACT_BUSY) {
		if (!shop_confirm) { shop_confirm = true; QWL_API_ActionClear(); S_LocalSound("misc/menu1.wav"); }
		else { shop_confirm = false; QWL_API_Buy(qwl_catalog[shop_sel].id); S_LocalSound("misc/menu2.wav"); }
	}
	else if (id == HIT_SHEQUIP && shop_sel >= 0 && QWL_API_Owns(qwl_catalog[shop_sel].id) && !ItemEquipped(&qwl_catalog[shop_sel])) {
		const qwl_item_t *it = &qwl_catalog[shop_sel];
		QWL_API_Equip(it->kind == QWL_KIND_AVATAR ? it->id : NULL, it->kind == QWL_KIND_COVER ? it->id : NULL, it->kind == QWL_KIND_FRAME ? it->id : NULL);
		S_LocalSound("misc/menu2.wav");
	}
	else if (id == HIT_RESUME)        { key_dest = key_game; m_state = m_none; }
	else if (id == HIT_DISCONNECT)    { Cbuf_AddText("disconnect\n"); S_LocalSound("misc/menu3.wav"); }
	else if (id >= HIT_CLAN0 && id <= HIT_CLAN_LAST) { Clans_Open(clan_hit[id - HIT_CLAN0], clan_hit_tag[id - HIT_CLAN0]); }
	else if (id == HIT_CMODE0 || id == HIT_CMODE1) { Clans_Mode(id - HIT_CMODE0); }
	else if (id == HIT_CMINE) {
		qwl_me_t me = QWL_API_Me();
		int i;
		for (i = 0; i < clan_list_cache.count; i++) {
			if (ClanHasMe(&clan_list_cache.clans[i], me.username)) { Clans_Open(i, clan_mine_tag); break; }
		}
	}
	else if (id == HIT_CBACK)         { Clans_Back(); }
	else if (id >= HIT_CREGION0 && id <= HIT_CREGION_LAST) {
		int k = id - HIT_CREGION0 - 1;
		strlcpy(clan_region, k < 0 ? "" : clan_list_cache.country[k], sizeof(clan_region));
		clan_scroll = clan_scroll_to = 0;
		clan_list_t0 = curtime;
		S_LocalSound("misc/menu1.wav");
	}
	else if (id >= HIT_CTAB0 && id <= HIT_CTAB4) { QWL_API_OpenSite(va("/clans/%s/%s", clan_open.mode, clan_open.slug)); S_LocalSound("misc/menu1.wav"); }
	else if (id >= HIT_CMEMBER0 && id <= HIT_CMEMBER_LAST) { Profile_Open(clan_member_hit[id - HIT_CMEMBER0]); }
	else if (id == HIT_LPLAY)         { Page_Go(TAB_PLAY); S_LocalSound("misc/menu2.wav"); }
	else if (id == HIT_LOGIN_GOOGLE)  { QWL_API_OAuth("google");  S_LocalSound("misc/menu2.wav"); }
	else if (id == HIT_LOGIN_DISCORD) { QWL_API_OAuth("discord"); S_LocalSound("misc/menu2.wav"); }
	else if (id == HIT_LOGIN_EMAIL)   { login_focus = 0; }
	else if (id == HIT_LOGIN_PASS)    { login_focus = 1; }
	else if (id == HIT_LOGIN_SUBMIT)  { Login_Submit(); }
	else if (id == HIT_LOGIN_CANCEL)  { QWL_API_CancelOAuth(); }
	else if (id == HIT_LOGOUT)        { QWL_API_Logout(); S_LocalSound("misc/menu3.wav"); }
}

void Menu_QWLeague_Key(int key, wchar unichar)
{
	// ESC / ` / ~ leave the screen for the console (game, if connected) —
	// the same as the stock main menu (menu.c M_Main_Key). The console's own
	// ESC / togglemenu brings this screen back.
	if (QWL_Clip_Active() && key != '`' && key != '~') {
		if (key != K_MOUSE1 && key != K_MOUSE2) Replay_Key(key);
		return;
	}
	{
		// the replay hand-off owns the keyboard while it's up: ESC backs out
		qwl_clip_state_t cs = QWL_Clip_Status().state;
		if (cs == QWL_CLIP_RESOLVING || cs == QWL_CLIP_DOWNLOADING || cs == QWL_CLIP_STARTING || cs == QWL_CLIP_FAILED) {
			if (key == K_ESCAPE || key == K_BACKSPACE || (cs == QWL_CLIP_FAILED && key == K_ENTER)) Activate(HIT_CLIPCANCEL);
			return;
		}
	}
	if (tab == TAB_SETTINGS && QWL_API_SignedIn() && key != '`' && key != '~' && QSet_Key(key, unichar)) {
		return;
	}
	if (tab == TAB_TOURN && tour_view && (key == K_ESCAPE || key == K_BACKSPACE) && QWL_API_SignedIn()) {
		Tour_Back();
		return;
	}
	if (tab == TAB_MATCH && (key == K_ESCAPE || key == K_BACKSPACE) && QWL_API_SignedIn()) {
		MatchReport_Back();
		return;
	}
	if (tab == TAB_PROFILE && prof_user[0] && (key == K_ESCAPE || key == K_BACKSPACE) && QWL_API_SignedIn()) {
		Profile_Back();   // someone else's profile backs out to where it was opened from
		return;
	}
	if (tab == TAB_CLANS && clan_view && (key == K_ESCAPE || key == K_BACKSPACE) && QWL_API_SignedIn()) {
		Clans_Back();   // a clan page backs out to the directory first
		return;
	}
	if (key == K_ESCAPE || key == '`' || key == '~') {
		key_dest = (cls.state < ca_active || key != K_ESCAPE) ? key_console : key_game;
		m_state = m_none;
		return;
	}
	// signed out: the card owns the keyboard (typing, TAB between fields,
	// ENTER submits); ESC still falls through to the console
	if (!QWL_API_SignedIn() && Login_Key(key, unichar)) {
		return;
	}
	switch (key) {
		case K_TAB:
			Page_Go((qwl_tab_t)((tab + 1) % TAB_SETTINGS));
			S_LocalSound("misc/menu1.wav");
			break;
		case K_LEFTARROW:
		case K_RIGHTARROW:
			if (tab == TAB_HOME) {
				Promo_Select(promo_sel + (key == K_RIGHTARROW ? 1 : -1));
			}
			else if (tab == TAB_LADDER) {
				Ladder_Mode(ladder_mode + (key == K_RIGHTARROW ? 1 : -1));
			}
			else if (tab == TAB_PROFILE) {
				if (prof_tab == 0) Profile_Mode(prof_mode + (key == K_RIGHTARROW ? 1 : -1));
				else Profile_Tab(prof_tab + (key == K_RIGHTARROW ? 1 : -1));
			}
			else if (tab == TAB_CLIPS) {
				Clips_Filter(clips_sort, (clips_mode + (key == K_RIGHTARROW ? 1 : QWL_PROFILE_MODES)) % (QWL_PROFILE_MODES + 1));
			}
			else if (tab == TAB_SHOP) {
				Shop_Tab(shop_tab + (key == K_RIGHTARROW ? 1 : -1));
			}
			else if (tab == TAB_CLANS && !clan_view) {
				Clans_Mode(key == K_RIGHTARROW ? 1 : 0);
			}
			else if (tab == TAB_PLAY && qstate == Q_IDLE) {
				int grid[QWL_MODES], n = GridModes(grid), i, cur = 0;
				for (i = 0; i < n; i++) if (grid[i] == mode_sel) cur = i;
				cur = (cur + (key == K_RIGHTARROW ? 1 : n - 1)) % n;
				mode_sel = grid[cur];
			}
			else {
				Page_Go((qwl_tab_t)((tab + (key == K_RIGHTARROW ? 1 : TAB_SETTINGS - 1)) % TAB_SETTINGS));
			}
			break;
		case K_UPARROW:
		case K_DOWNARROW:
		case K_MWHEELUP:
		case K_MWHEELDOWN:
		case K_PGUP:
		case K_PGDN:
			if (tab == TAB_CLANS) {
				float step = (key == K_PGUP || key == K_PGDN) ? 400.0f : (key == K_MWHEELUP || key == K_MWHEELDOWN) ? 120.0f : 60.0f;
				qbool up = (key == K_UPARROW || key == K_MWHEELUP || key == K_PGUP);
				clan_scroll_to = bound(0, clan_scroll_to + (up ? -step : step), clan_scroll_max);
			}
			if (tab == TAB_SHOP) {
				float step = (key == K_PGUP || key == K_PGDN) ? 400.0f : (key == K_MWHEELUP || key == K_MWHEELDOWN) ? 120.0f : 60.0f;
				qbool up = (key == K_UPARROW || key == K_MWHEELUP || key == K_PGUP);
				shop_scroll_to = bound(0, shop_scroll_to + (up ? -step : step), shop_scroll_max);
			}
			if (tab == TAB_TOURN) {
				float step = (key == K_PGUP || key == K_PGDN) ? 400.0f : (key == K_MWHEELUP || key == K_MWHEELDOWN) ? 120.0f : 60.0f;
				qbool up = (key == K_UPARROW || key == K_MWHEELUP || key == K_PGUP);
				tour_scroll_to = bound(0, tour_scroll_to + (up ? -step : step), tour_scroll_max);
			}
			if (tab == TAB_MATCH) {
				float step = (key == K_PGUP || key == K_PGDN) ? 400.0f : (key == K_MWHEELUP || key == K_MWHEELDOWN) ? 120.0f : 60.0f;
				qbool up = (key == K_UPARROW || key == K_MWHEELUP || key == K_PGUP);
				mr_scroll_to = bound(0, mr_scroll_to + (up ? -step : step), mr_scroll_max);
			}
			if (tab == TAB_CLIPS) {
				float step = (key == K_PGUP || key == K_PGDN) ? 400.0f : (key == K_MWHEELUP || key == K_MWHEELDOWN) ? 120.0f : 60.0f;
				qbool up = (key == K_UPARROW || key == K_MWHEELUP || key == K_PGUP);
				clips_scroll_to = bound(0, clips_scroll_to + (up ? -step : step), clips_scroll_max);
			}
			if (tab == TAB_PROFILE) {
				float step = (key == K_PGUP || key == K_PGDN) ? 400.0f : (key == K_MWHEELUP || key == K_MWHEELDOWN) ? 110.0f : 60.0f;
				qbool up = (key == K_UPARROW || key == K_MWHEELUP || key == K_PGUP);
				prof_scroll_to = bound(0, prof_scroll_to + (up ? -step : step), prof_scroll_max);
			}
			if (tab == TAB_LADDER) {
				float step = (key == K_PGUP || key == K_PGDN) ? 400.0f : (key == K_MWHEELUP || key == K_MWHEELDOWN) ? 120.0f : 62.0f;
				qbool up = (key == K_UPARROW || key == K_MWHEELUP || key == K_PGUP);
				ladder_scroll_to = bound(0, ladder_scroll_to + (up ? -step : step), (float)ladder_scroll_max);
			}
			break;
		case '7':
			if (tab == TAB_LADDER) Ladder_Mode(6);
			break;
		case '1': case '2': case '3': case '4': case '5': case '6':
			if (tab == TAB_LADDER) { Ladder_Mode(key - '1'); break; }
			if (tab == TAB_PLAY && qstate == Q_IDLE) {
				int grid[QWL_MODES], n = GridModes(grid);
				if (key - '1' < n) mode_sel = grid[key - '1'];
			}
			break;
		case K_ENTER:
		case K_SPACE:
			if (tab == TAB_PLAY) Queue_Primary();
			else if (tab == TAB_HOME) Activate(HIT_CTA_SHOP);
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
	UI_SetMouse((float)ms->x, (float)ms->y);
	if (QWL_Clip_Active()) {
		if (fabs(ms->x - rp_last_mx) > 1 || fabs(ms->y - rp_last_my) > 1) { Replay_Wake(); rp_last_mx = (float)ms->x; rp_last_my = (float)ms->y; }
		if (ms->button_up == 1 && hover != HIT_NONE) Replay_Activate(hover);
		else if (ms->button_up == 1 && rp_pick) rp_pick = false;
		return true;
	}
	// sliders follow the mouse while the button is held
	if (tab == TAB_SETTINGS && ms->buttons[1] && hover >= HIT_SSLIDE0 && hover <= HIT_SSLIDE_LAST) {
		set_sel = set_row_idx[hover - HIT_SSLIDE0];
		Settings_SliderAt(hover - HIT_SSLIDE0);
	}

	if (ms->button_up == 1 && hover != HIT_NONE) {
		Activate(hover);
	}
	return true;
}

// qwl_tab play|ladder|shop|profile — scripting / screenshots
static void Tab_f(void)
{
	int i;
	if (Cmd_Argc() < 2) {
		Com_Printf("qwl_tab <play|ladder|shop|profile>\n");
		return;
	}
	for (i = 0; i < TAB_COUNT; i++) {
		if (!strcasecmp(Cmd_Argv(1), qwl_tab_name[i])) {
			Page_Go((qwl_tab_t)i);
			return;
		}
	}
	Com_Printf("unknown tab %s\n", Cmd_Argv(1));
}

// qwl_mock idle|search|found|ready|connecting — force a queue state
static void Mock_f(void)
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
static void Debug_f(void)
{
	extern cvar_t scr_scaleMenu;
	Com_Printf("qwl: t=%.1f vid %dx%d menu %dx%d scaleMenu %s S %.3f canvas %.1fx%.1f font \"%s\" m_state %d key_dest %d\n",
	           cls.realtime, vid.width, vid.height, menuwidth, menuheight,
	           scr_scaleMenu.string, qwl_ui.s, CW, CH, qwl_font.string,
	           (int)m_state, (int)key_dest);
}

// Console commands, registered by the exe (qwl_host.c) and routed here.
void Menu_QWLeague_Command(const char *name)
{
	if (!strcmp(name, "menu_qwleague")) M_EnterMenu(m_qwleague);
	else if (!strcmp(name, "qwl_tab")) Tab_f();
	else if (!strcmp(name, "qwl_mock")) Mock_f();
	else if (!strcmp(name, "qwl_debug")) Debug_f();
	else if (!strcmp(name, "qwl_reload")) UI_ReloadPics();
	else if (!strcmp(name, "qwl_match")) { if (Cmd_Argc() > 1) MatchReport_Open(atoi(Cmd_Argv(1))); }
	else if (!strcmp(name, "qwl_profile")) { if (Cmd_Argc() > 1) Profile_Open(Cmd_Argv(1)); else Profile_Show("", 0); if (Cmd_Argc() > 2) Profile_Tab(atoi(Cmd_Argv(2))); }
}

/*
State that survives a live reload of this file (QWL_HOT, qwl_hot.c): the
old copy saves it into a buffer the exe keeps, the new copy reads it back —
only when the list is unchanged (the names and sizes form a signature).
*/
#define QWL_PERSIST(X) \
	X(tab) X(page_prev) X(page_t0) X(mode_sel) X(premade) X(qstate) X(qstamp) \
	X(promo_sel) X(promo_prev) X(promo_t0) X(ladder_mode) X(ladder_t0) \
	X(font_tried) X(autoshot_frame) X(login_focus) X(prof_mode) X(set_tab) X(set_return) X(shop_tab) X(shop_sel) X(shop_hide_owned) X(clan_mode) \
	X(prof_user) X(prof_tab) X(stat_mode) X(clips_sort) X(clips_mode) X(prof_hist) X(prof_hist_n) X(mr_id) X(mr_return) \
	X(tour_view) X(tour_slug) X(tour_tab) X(tour_list_tab) X(tour_region) X(tour_div)

size_t Menu_QWLeague_Persist(void *buf, size_t cap, qbool save)
{
	unsigned char *p = (unsigned char *)buf;
	unsigned int sig = 5381;
	size_t n = sizeof(sig);
	const char *names = "";
#define QWL_SIG(v) names = #v; while (*names) sig = sig * 33 + (unsigned char)*names++; sig = sig * 33 + (unsigned int)sizeof(v);
	QWL_PERSIST(QWL_SIG)
#undef QWL_SIG
	if (save) {
		memcpy(p, &sig, sizeof(sig));
	}
	else if (cap < sizeof(sig) || memcmp(p, &sig, sizeof(sig))) {
		return 0;   // saved by a different layout: start fresh
	}
#define QWL_IO(v) if (n + sizeof(v) <= cap) { if (save) memcpy(p + n, &v, sizeof(v)); else memcpy(&v, p + n, sizeof(v)); } n += sizeof(v);
	QWL_PERSIST(QWL_IO)
#undef QWL_IO
	return n;
}

void Menu_QWLeague_Init(void)
{
	QWL_Host_Init();  // cvars, commands, session (once, in the exe)
	CEditBox_Init(&login_email, 40, 200);
	CEditBox_Init(&login_pass, 40, 200);
}

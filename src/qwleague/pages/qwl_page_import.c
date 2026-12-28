/*
QWLeague screen — IMPORT: a player's old ezQuake brought in (their skins,
textures, models, configs ...), so the game looks the way they're used to.
A place stepped into, its three steps in the top bar: FIND YOUR QUAKE (the
installs found on this computer, each a card as PLAY's queues are, or
BROWSE to one), WHAT COMES ALONG (each kind a tile with what it holds, on or
off), BRING IT IN (the copy, then what came). Each step leads with PLAY's
headline: its name large, what it's about in the accent under it.

Offered once, the first time someone's signed in (Import_FirstRun, from
HOME, where the client lands); again from SET UP YOUR QUAKE's CONFIGS. The
work is the exe's (engine/qwl_import.c): this reads its status a frame at a
time. qwl_import_mock shows each step made up, for the shots.
*/

#include "qwl_menu.h"
#include "qwl_import.h"
#include "qwl_config.h"
#include "qwl_api.h"

#define IMP_PREF       "import"     // qwleague_prefs.json: the import offered already
#define IMP_COL_W      WP(660)      // the left column: the headline, the cards
#define IMP_HEAD       WP(150)      // ...its headline's height, the label under it
#define IMP_CARD_H     WP(112)      // an install's card
#define IMP_GAP        WP(12)
#define IMP_TILE_H     WP(84)       // WHAT COMES ALONG: a kind's tile
#define IMP_FOOT_H     WP(92)       // ...the bar along its foot
#define IMP_MARK_W     WP(64)       // a kind's right end: its checkbox, or ALWAYS
#define IMP_CHECK      WP(26)       // a checkbox's side
#define IMP_BUTTON_W   WP(220)
#define IMP_BUTTON_H   WP(48)
#define IMP_BIG_W      WP(300)      // the step's own button (BRING IT IN, LOAD YOUR CONFIG)
#define IMP_BIG_H      WP(58)
#define IMP_BAR_H      WP(10)       // BRING IT IN: the copy's bar
#define IMP_STAT_H     WP(116)      // ...a count's tile
#define IMP_SHOW_MIN   WP(520)      // FIND's showcase: only with this much room right of the column
#define IMP_SHOW_STEP  WP(76)       // ...a word's line
#define IMP_BROWSE_W   WP(820)
#define IMP_BROWSE_H   WP(600)
#define IMP_DIR_H      WP(48)       // the browse: a folder's row
#define IMP_FADE       0.3f         // seconds a step fades in over
#define IMP_SUNK       0.55f        // a kind unticked: sunk this far under the ground's colour
#define IMP_MOCK_STEPS 5            // qwl_import_mock: 1 finding, 2 found, 3 counted, 4 copying, 5 done

enum { STEP_FIND, STEP_CHOOSE, STEP_BRING, STEP_COUNT };

enum {
	HIT_IMFOUND0 = QWL_HITS_IMPORT, HIT_IMFOUND_LAST = HIT_IMFOUND0 + QWL_IMPORT_INSTALLS - 1,   // FIND: an install's card
	HIT_IMBROWSE, HIT_IMSKIP, HIT_IMAGAIN,
	HIT_IMKIND0, HIT_IMKIND_LAST = HIT_IMKIND0 + QWL_IMPORT_KINDS - 1,   // CHOOSE: a kind's tile (on / off)
	HIT_IMREPLACE, HIT_IMBRING,
	HIT_IMCANCEL, HIT_IMCONFIG, HIT_IMDONE,                              // BRING IT IN
	HIT_IMBACKDROP, HIT_IMUP, HIT_IMCLOSE,                                // the browse
	HIT_IMDIR0, HIT_IMDIR_LAST = HIT_IMDIR0 + QWL_IMPORT_DIRS - 1
};
typedef char import_hits_fit[(int)HIT_IMDIR_LAST < (int)QWL_HITS_IMPORT + 1000 ? 1 : -1];

typedef struct { const char *name, *line; } kind_text_t;
static const kind_text_t kind_text[QWL_IMPORT_KINDS] = {
	[QWL_IMPORT_GAME]     = { "QUAKE ITSELF",    "pak0 and pak1. Always: the maps you play are in them." },
	[QWL_IMPORT_CONFIGS]  = { "CONFIGS",         "Yours goes on as it comes in; beside one here, as \"imported\"." },
	[QWL_IMPORT_SKINS]    = { "SKINS",           "Player skins." },
	[QWL_IMPORT_TEXTURES] = { "TEXTURES",        "World textures, charsets, crosshairs, HUD pictures." },
	[QWL_IMPORT_MODELS]   = { "MODELS",          "Weapons, items, players." },
	[QWL_IMPORT_SOUNDS]   = { "SOUNDS",          "Every sound you've changed." },
	[QWL_IMPORT_HUD]      = { "HUD AND EFFECTS", "gfx, particles, locs, the original charset." },
	[QWL_IMPORT_MAPS]     = { "MAPS",            "Downloaded maps, with their lits and locs." },
	[QWL_IMPORT_PACKS]    = { "PACKS",           "Your pk3 and pak files: textures, models, charsets." },
	[QWL_IMPORT_DEMOS]    = { "DEMOS",           "Demos and screenshots. Often big: off unless you want them." },
};

static int   im_step = STEP_FIND;
static int   im_from = TAB_HOME;                 // where back goes (the page it was opened from)
static qbool im_want[QWL_IMPORT_KINDS];          // CHOOSE's checkboxes
static qbool im_replace;                         // ...theirs win over what's here (moved out of the way)
static qbool im_browsing;                        // the browse is up...
static char  im_dir[MAX_OSPATH];                 // ...in this folder ("" the top: the drives, on Windows)
static int   im_mock;                            // qwl_import_mock's step (0: the import's own)
TRANSIENT static qwl_import_status_t im;          // the import's, read each frame (or made up)
TRANSIENT static qwl_import_dir_t im_dirs[QWL_IMPORT_DIRS];   // the browse's folders...
TRANSIENT static int  im_ndirs = -1;              // ...how many (-1: not listed yet)
TRANSIENT static qwl_scroll_t im_scroll;          // ...scrolled
TRANSIENT static double im_t0;                    // the step's entrance
TRANSIENT static const char *im_note;             // BRING IT IN: what LOAD YOUR CONFIG did, or why it couldn't (NULL: nothing)

// ---------------------------------------------------------------------------
// in and out

void Import_Open(int from)
{
	im_from = from;
	Page_Go(TAB_IMPORT);
}

void Import_FirstRun(void)
{
	if (qwl_autoshot.integer || !QWL_API_SignedIn() || QWL_API_PrefGet(IMP_PREF)[0]) return;   // (a shot pass: its pages, none offered)
	QWL_API_PrefSet(IMP_PREF, "offered");
	Import_Open(TAB_HOME);
}

static void Import_Defaults(void)
{
	int i;
	for (i = 0; i < QWL_IMPORT_KINDS; i++) im_want[i] = i != QWL_IMPORT_DEMOS;
	im_replace = true;   // (so it looks as theirs did, whatever was imported before)
}

static void Import_Step(int s)
{
	if (s == STEP_CHOOSE && im.state < QWL_IMPORT_SCANNING) return;   // nothing picked yet
	if (s == STEP_BRING && im.state < QWL_IMPORT_COPYING) return;     // nothing brought yet
	if (s == im_step) return;
	im_step = s;
	im_t0 = UI_Now();
	Sound_Play(QWL_SND_TICK);
}

// A step started (a pick, a copy): the import's status read now, so the
// step goes on even when the job's done before the next frame.
static void Import_Started(int s)
{
	QWL_Import_Status(&im);
	Import_Step(s);
	Sound_Play(QWL_SND_CONFIRM);
}

static void Import_Enter(void)
{
	QWL_Import_Status(&im);
	im_browsing = false;
	im_t0 = UI_Now();
	if (im_mock) return;   // (qwl_import_mock's step, as it was put)
	if (im.state == QWL_IMPORT_COPYING) im_step = STEP_BRING;   // a copy still going: its progress
	else {
		im_step = STEP_FIND;
		Import_Defaults();
		QWL_Import_Find();
	}
}

static void Import_Back(void)
{
	Sound_Play(QWL_SND_BACK);
	if (im_browsing) im_browsing = false;
	else Page_Go(im_from);
}

static void Import_Leave(void)
{
	im_browsing = false;
	im_mock = 0;
	if (im.state == QWL_IMPORT_FINDING || im.state == QWL_IMPORT_SCANNING) QWL_Import_Cancel();   // (a copy goes on: its files land whole)
}

// ---------------------------------------------------------------------------
// qwl_import_mock: each step made up (dev, the shots)

static const qwl_import_found_t mock_found[] = {
	{ "C:/nQuake", "QW:// LINKS", true },
	{ "D:/SteamLibrary/steamapps/common/Quake", "STEAM", true },
	{ "D:/ezquake3.2", "USUAL PLACE", false },
};

static void Mock_Status(qwl_import_status_t *s)
{
	static const int files[QWL_IMPORT_KINDS] = { 2, 14, 212, 1840, 96, 310, 57, 141, 6, 88 };
	static const int64_t kb[QWL_IMPORT_KINDS] = { 46400, 380, 9200, 912000, 74000, 21000, 3100, 268000, 690000, 3400000 };
	int i;
	memset(s, 0, sizeof(*s));
	s->state = im_mock == 1 ? QWL_IMPORT_FINDING : im_mock == 2 ? QWL_IMPORT_FOUND : im_mock == 3 ? QWL_IMPORT_SCANNED
	         : im_mock == 4 ? QWL_IMPORT_COPYING : QWL_IMPORT_DONE;
	s->found_n = im_mock == 1 ? 1 : (int)(sizeof(mock_found) / sizeof(mock_found[0]));
	memcpy(s->found, mock_found, sizeof(mock_found));
	strlcpy(s->picked, mock_found[0].path, sizeof(s->picked));
	for (i = 0; i < QWL_IMPORT_KINDS; i++) {
		s->files[i] = files[i];
		s->bytes[i] = kb[i] << 10;
	}
	s->room = (int64_t)412 << 30;
	s->total = (int64_t)1940 << 20;
	s->done = im_mock == 4 ? s->total * 62 / 100 : s->total;
	s->copied = im_mock == 4 ? 410 : 742;
	s->linked = im_mock == 4 ? 1210 : 1918;
	s->kept = 12;
	s->aside = im_mock == 4 ? 0 : 38;
	strlcpy(s->aside_dir, "before_import/2027-01-01_120000", sizeof(s->aside_dir));
	s->skipped = 3;
}

// ---------------------------------------------------------------------------
// drawing: what every step has

// The step's headline at (x, y): its name large, what it's about in the
// accent under it. Where what follows starts.
static float Draw_Head(float x, float y, const char *title, const char *label)
{
	qwl_text_t k = TLabel(WP(15), COL_ACCENT);
	float old = PushAlpha(HeaderIn(0, 0, 0.5f));
	k.track = 0.3f;
	UI_TextAt(x, y, THead(WP(84), COL_WHITE), title);
	UI_TextFit(x, y + WP(98), k, IMP_COL_W, label);
	PopAlpha(old);
	return y + IMP_HEAD;
}

// A folder's last part, upper case: a card's title.
static const char *LastPart(const char *path)
{
	const char *slash = strrchr(path, '/');
	return UI_Upper(slash && slash[1] ? slash + 1 : path);
}

// What a press does, bottom right of a lit plate (PLAY's): the word and its
// chevron, nudging on with the hover k.
static void Draw_Does(qwl_rect_t r, const char *does, float k)
{
	qwl_text_t pt = TLabel(WP(13), COL_INK);
	float o = PushAlpha(k), cw = WP(12), right = r.x + r.w - WP(20), ty, cap;
	pt.track = 0.3f;
	cap = UI_CapHeight(pt);
	ty = r.y + r.h - WP(16) - cap;
	UI_TextAt(right - cw - WP(8) - UI_TextWidth(pt, does), ty, pt, does);
	UI_PicTint(Rect(right - cw + WP(4) * k, ty + cap / 2 - cw / 2, cw, cw), "icon-chevron", COL_INK, 1.0f);
	PopAlpha(o);
}

// ---------------------------------------------------------------------------
// FIND YOUR QUAKE

// An install, as PLAY's queue is: a block at its left (the accent for a
// registered Quake, quieter for shareware) with Q on it; its folder, where
// it was found and what it is on the plate, which turns white under the
// pointer and says USE THIS.
static void Draw_FoundCard(qwl_rect_t r, int i)
{
	const qwl_import_found_t *f = &im.found[i];
	int id = HIT_IMFOUND0 + i;
	float k = UI_HoverK(id), bw = r.h * 1.1f, x = r.x + bw + WP(26), tw = r.w - bw - WP(52), hw;
	qbool ink = k > 0.5f;
	qwl_text_t nt = THead(WP(26), ink ? COL_INK : COL_WHITE), ht = TLabel(WP(12), ink ? COL_INK : COL_FG_2);
	qwl_text_t pt = TBody(WP(12), ink ? COL_INK : COL_FG_DIM), rt = TLabel(WP(12), f->registered ? COL_WIN : COL_GOLD);

	ht.track = rt.track = 0.2f;
	UI_Region(id, r);
	UI_GrowBegin(id, r);
	UI_ClipBegin(Rect(r.x + bw, r.y, r.w - bw, r.h));   // the plate (white as it lights) right of the cut...
	UI_Box(r, COL_ROW);
	if (k > 0.01f) {
		float o = PushAlpha(k);
		UI_Card(r, COL_WHITE);
		PopAlpha(o);
	}
	UI_ClipEnd();
	UI_ClipBegin(Rect(r.x, r.y, bw, r.h));                // ...the block left of it
	UI_Box(r, COL_ROW);
	if (f->registered) UI_Card(r, COL_ACCENT);
	else UI_Box(r, COL_ROW_HOT);
	UI_ClipEnd();
	UI_TextBox(Rect(r.x, r.y, bw, r.h), THead(WP(48), f->registered ? COL_WHITE : COL_GOLD), HA_CENTER, VA_MIDDLE, "Q");
	UI_TextFit(x, r.y + WP(20), nt, tw, LastPart(f->path));
	hw = UI_TextWidth(ht, f->how);
	UI_TextAt(x, r.y + WP(58), ht, f->how);
	UI_TextAt(x + hw + WP(14), r.y + WP(58), rt, f->registered ? "REGISTERED" : "SHAREWARE  -  NO PAK1");
	UI_TextFit(x, r.y + WP(80), pt, tw - WP(120), f->path);
	if (k > 0.01f) Draw_Does(r, "USE THIS", k);
	UI_GrowEnd();
}

// Still looking: a card's place, swept.
static void Draw_Looking(qwl_rect_t r)
{
	qwl_text_t t = TLabel(WP(13), COL_FG_2);
	t.track = 0.3f;
	UI_Box(r, COL_ROW);
	UI_TextBox(r, t, HA_CENTER, VA_MIDDLE, "LOOKING FOR YOUR QUAKE");
	UI_ProgressSweep(Rect(r.x, r.y + r.h - WP(4), r.w, WP(4)), WP(2));
}

// The right of the page: what comes along, in words, large; the last in
// the accent.
static void Draw_Showcase(float x, float y, float w)
{
	static const char *const words[] = { "SKINS.", "TEXTURES.", "MODELS.", "HUD.", "CONFIG.", "YOURS." };
	const int n = (int)(sizeof(words) / sizeof(words[0]));
	float old = PushAlpha(HeaderIn(2, 0.06f, 0.6f));
	int i;
	for (i = 0; i < n; i++) {
		qwl_text_t t = THead(WP(64), i == n - 1 ? COL_ACCENT : COL_ROW_HOT);
		UI_TextBox(Rect(x, y + i * IMP_SHOW_STEP, w, IMP_SHOW_STEP), t, HA_RIGHT, VA_TOP, words[i]);
	}
	PopAlpha(old);
}

static void Draw_Find(float m, float y)
{
	qbool finding = im.state == QWL_IMPORT_FINDING;
	float x = m, room = PAGE_BOTTOM - IMP_BUTTON_H - WP(40);
	qwl_rect_t tools;
	int i;

	y = Draw_Head(x, y, "FIND YOUR QUAKE", "STEP 1 OF 3  -  WHERE YOUR EZQUAKE IS");
	UI_TextFit(x, y - WP(14), TBody(WP(15), COL_FG_2), IMP_COL_W,
	           "Your skins, textures, models and config, from the ezQuake you play with.");
	y += WP(28);
	for (i = 0; i < im.found_n && y + IMP_CARD_H <= room; i++, y += IMP_CARD_H + IMP_GAP) {
		Draw_FoundCard(Rect(x, y, IMP_COL_W, IMP_CARD_H), i);
	}
	if (finding) {
		Draw_Looking(Rect(x, y, IMP_COL_W, IMP_CARD_H * 0.6f));
		y += IMP_CARD_H * 0.6f + IMP_GAP;
	}
	else if (!im.found_n) {
		Draw_EmptyPanel(Rect(x, y, IMP_COL_W, WP(180)), "NO EZQUAKE FOUND",
		                "None in the usual places on this computer. BROWSE to the folder you play from.", HIT_IMBROWSE, "BROWSE...");
		y += WP(180) + IMP_GAP;
	}
	tools = Rect(x, y + WP(16), IMP_COL_W, IMP_BUTTON_H);
	UI_Button(HIT_IMBROWSE, RCutLeft(&tools, IMP_BUTTON_W, WP(12)), BTN_MUTED, "BROWSE...", 0);
	if (!finding) UI_Button(HIT_IMAGAIN, RCutLeft(&tools, IMP_BUTTON_W * 0.8f, WP(12)), BTN_MUTED, "LOOK AGAIN", 0);
	UI_Button(HIT_IMSKIP, RCutRight(&tools, IMP_BUTTON_W * 0.8f, 0), BTN_MUTED, "SKIP", 0);
	if (CW - 2 * m - IMP_COL_W > IMP_SHOW_MIN) Draw_Showcase(m + IMP_COL_W, BAR_H + WP(40), CW - 2 * m - IMP_COL_W);
}

// ---------------------------------------------------------------------------
// WHAT COMES ALONG

// A kind's tile: its name and what it is on the left; how many files and how
// big, then its checkbox (QUAKE ITSELF: ALWAYS) on the right. Unticked, it sinks.
static void Draw_KindTile(qwl_rect_t r, int k)
{
	int id = HIT_IMKIND0 + k;
	qbool always = k == QWL_IMPORT_GAME, counted = im.state != QWL_IMPORT_SCANNING, empty = counted && !im.files[k];
	qbool live = !always && !empty, on = always || (im_want[k] && !empty);
	qwl_rect_t in = RInset(r, WP(18)), sw, count;
	qwl_text_t lt = TLabel(WP(10), COL_FG_2);

	lt.track = 0.25f;
	if (live) UI_Region(id, r);
	UI_GrowBegin(id, r);
	UI_Box(r, always ? COL_ROW_TOP : live && UI_Hover() == id ? COL_ROW_HOT : COL_ROW);
	sw = RCutRight(&in, IMP_MARK_W, WP(22));
	if (always) UI_TextBox(sw, lt, HA_RIGHT, VA_MIDDLE, "ALWAYS");
	else if (!empty) UI_Check(Rect(sw.x + sw.w - IMP_CHECK, in.y + (in.h - IMP_CHECK) / 2, IMP_CHECK, IMP_CHECK), im_want[k]);
	count = RCutRight(&in, WP(150), WP(18));
	if (!counted) UI_TextBox(count, lt, HA_RIGHT, VA_MIDDLE, "COUNTING");
	else if (empty) UI_TextBox(count, lt, HA_RIGHT, VA_MIDDLE, "NONE THERE");
	else {
		qwl_rect_t n = Rect(count.x, count.y, count.w, count.h * 0.6f);
		qwl_rect_t b = Rect(count.x, count.y + count.h * 0.66f, count.w, count.h * 0.34f);
		UI_TextBox(n, THead(WP(24), COL_WHITE), HA_RIGHT, VA_BOTTOM, FmtThousands(im.files[k]));
		UI_TextBox(b, lt, HA_RIGHT, VA_TOP, FmtBytes(im.bytes[k]));
	}
	UI_TextAt(in.x, in.y + WP(6), THead(WP(20), COL_WHITE), kind_text[k].name);
	UI_TextFit(in.x, in.y + WP(32), TBody(WP(12), COL_FG_DIM), in.w, kind_text[k].line);
	if (!on) UI_Card(r, QWL_RGB(QWL_HEX_BG, (int)(255 * IMP_SUNK)));   // off: sunk under the ground's colour
	UI_GrowEnd();
}

// What's picked, all told.
static int64_t Import_Total(void)
{
	int64_t total = 0;
	int k;
	for (k = 0; k < QWL_IMPORT_KINDS; k++) {
		if (k == QWL_IMPORT_GAME || im_want[k]) total += im.bytes[k];
	}
	return total;
}

// Along the foot: what it all comes to, the room here, replace or not, and BRING IT IN.
static void Draw_ChooseFoot(qwl_rect_t foot)
{
	int64_t total = Import_Total();
	qbool counted = im.state == QWL_IMPORT_SCANNED, fits = im.room < 0 || total <= im.room;
	qwl_text_t lt = TLabel(WP(11), fits ? COL_FG_2 : COL_LOSS);
	qwl_rect_t in = RInset(foot, WP(18)), sum, rep;

	lt.track = 0.25f;
	UI_Box(foot, COL_ROW_TOP);
	if (counted && fits) UI_Button(HIT_IMBRING, RCutRight(&in, IMP_BIG_W, WP(24)), BTN_PRIMARY, "BRING IT IN", 1.0f);
	sum = RCutLeft(&in, WP(320), WP(24));
	UI_TextBox(Rect(sum.x, sum.y, sum.w, sum.h * 0.62f), THead(WP(34), COL_WHITE), HA_LEFT, VA_BOTTOM, counted ? FmtBytes(total) : "...");
	UI_TextBox(Rect(sum.x, sum.y + sum.h * 0.68f, sum.w, sum.h * 0.32f), lt, HA_LEFT, VA_TOP,
	           !counted ? "COUNTING" : !fits ? va("WON'T FIT  -  %s FREE HERE", FmtBytes(im.room))
	           : im.room >= 0 ? va("TO BRING  -  %s FREE HERE", FmtBytes(im.room)) : "TO BRING");
	rep = RCutLeft(&in, IMP_CHECK, WP(14));
	UI_Check(Rect(rep.x, in.y + (in.h - IMP_CHECK) / 2, IMP_CHECK, IMP_CHECK), im_replace);
	UI_TextBox(in, TBody(WP(13), COL_FG_2), HA_LEFT, VA_MIDDLE, "Use these instead of what's here (moved aside, not deleted)");
	UI_Region(HIT_IMREPLACE, Rect(rep.x, in.y, IMP_CHECK + WP(14) + min(in.w, WP(480)), in.h));
}

// The kinds two to a row across the page, what they come to straight under them.
static void Draw_Choose(float m, float y)
{
	const int rows = (QWL_IMPORT_KINDS + 1) / 2;
	float w = CW - 2 * m, cw = (w - IMP_GAP) / 2, foot_y;
	int k;
	y = Draw_Head(m, y, "WHAT COMES ALONG", va("STEP 2 OF 3  -  FROM %s", UI_Upper(im.picked)));
	foot_y = min(y + rows * (IMP_TILE_H + IMP_GAP) + WP(12), PAGE_BOTTOM - WP(24) - IMP_FOOT_H);
	for (k = 0; k < QWL_IMPORT_KINDS; k++) {
		qwl_rect_t r = Rect(m + (k % 2) * (cw + IMP_GAP), y + (k / 2) * (IMP_TILE_H + IMP_GAP), cw, IMP_TILE_H);
		if (r.y + r.h <= foot_y - IMP_GAP) Draw_KindTile(r, k);
	}
	Draw_ChooseFoot(Rect(m, foot_y, w, IMP_FOOT_H));
}

// ---------------------------------------------------------------------------
// BRING IT IN

// A count's tile: its number large, what it counts under it.
static void Draw_Stat(qwl_rect_t r, int n, const char *what, color_t c)
{
	qwl_text_t lt = TLabel(WP(11), COL_FG_2);
	lt.track = 0.25f;
	UI_Box(r, COL_ROW);
	UI_TextBox(Rect(r.x + WP(22), r.y, r.w - WP(44), r.h * 0.62f), THead(WP(44), c), HA_LEFT, VA_BOTTOM, FmtThousands(n));
	UI_TextBox(Rect(r.x + WP(22), r.y + r.h * 0.68f, r.w - WP(44), r.h * 0.3f), lt, HA_LEFT, VA_TOP, what);
}

// What came, as four counts.
static void Draw_Stats(qwl_rect_t stats)
{
	float sw = (stats.w - 3 * IMP_GAP) / 4;
	Draw_Stat(RCutLeft(&stats, sw, IMP_GAP), im.copied, "COPIED", COL_WHITE);
	Draw_Stat(RCutLeft(&stats, sw, IMP_GAP), im.linked, "SHARED WITH YOUR OLD ONE", COL_WHITE);
	Draw_Stat(RCutLeft(&stats, sw, IMP_GAP), im.kept, "ALREADY HERE", COL_FG_2);
	if (im.failed) Draw_Stat(stats, im.failed, "COULDN'T BE COPIED", COL_LOSS);
	else Draw_Stat(stats, im.skipped, "OURS, LEFT ALONE", COL_FG_2);
}

static void Draw_Bring(float m, float y)
{
	float w = CW - 2 * m, k = im.total > 0 ? (float)((double)im.done / (double)im.total) : 1.0f;
	qbool going = im.state == QWL_IMPORT_COPYING, done = im.state == QWL_IMPORT_DONE, failed = im.state == QWL_IMPORT_FAILED;
	const char *note = im_note ? im_note : !going && !failed && im.config_on ? "Your config is on: it's this client's own now." : NULL;
	qwl_rect_t bar, buttons;
	k = bound(0.0f, k, 1.0f);
	y = Draw_Head(m, y, going ? "BRINGING IT IN" : done ? "YOUR QUAKE IS IN" : failed ? "IT DIDN'T COME IN" : "STOPPED",
	              failed ? UI_Upper(im.why) : va("STEP 3 OF 3  -  %s OF %s", FmtBytes(im.done), FmtBytes(im.total)));
	bar = Rect(m, y, w, IMP_BAR_H);
	UI_Card(bar, COL_SURFACE_3);
	UI_Card(Rect(bar.x, bar.y, bar.w * k, bar.h), done ? COL_WIN : COL_ACCENT);
	if (going) UI_ProgressSweep(Rect(bar.x, bar.y, bar.w * k, bar.h), IMP_BAR_H / 2);
	UI_TextBox(Rect(m, y + IMP_BAR_H + WP(10), w, WP(40)), THead(WP(30), done ? COL_WIN : COL_WHITE), HA_RIGHT, VA_TOP,
	           va("%d%%", (int)(k * 100)));
	Draw_Stats(Rect(m, y + IMP_BAR_H + WP(64), w, IMP_STAT_H));
	buttons = Rect(m, y + IMP_BAR_H + WP(64) + IMP_STAT_H + WP(32), w, IMP_BIG_H);
	if (going) {
		UI_Button(HIT_IMCANCEL, RCutLeft(&buttons, IMP_BUTTON_W, WP(12)), BTN_MUTED, "STOP", 0);
		return;
	}
	if (done && im_want[QWL_IMPORT_CONFIGS] && im.files[QWL_IMPORT_CONFIGS] && !im.config_on) {
		UI_Button(HIT_IMCONFIG, RCutLeft(&buttons, IMP_BIG_W, WP(12)), BTN_PRIMARY, "LOAD YOUR CONFIG", 1.0f);
		if (UI_Hover() == HIT_IMCONFIG) UI_Tooltip("Puts your old config on now. SET UP YOUR QUAKE's SAVE makes it yours here.");
	}
	UI_Button(HIT_IMDONE, RCutLeft(&buttons, IMP_BUTTON_W, WP(12)), BTN_MUTED, done ? "DONE" : "BACK", 0);
	y = buttons.y + IMP_BIG_H + WP(20);
	if (note) {
		UI_TextFit(m, y, TBody(WP(14), COL_FG_2), w, note);
		y += WP(26);
	}
	if (im.aside) {
		UI_TextFit(m, y, TBody(WP(14), COL_FG_2), w,
		           va("Moved out of your files' way: %s, to %s. Nothing was deleted.",
		              FmtThousands(im.aside), im.aside_dir));
	}
}

static void Draw_Import(float dt)
{
	float m = PageMargin(), y = BAR_H + WP(40), old;
	if (im_mock) Mock_Status(&im);
	else QWL_Import_Status(&im);
	if (im_step == STEP_CHOOSE && im.state == QWL_IMPORT_COPYING) im_step = STEP_BRING;
	if (im_step == STEP_FIND && im.state == QWL_IMPORT_SCANNING) im_step = STEP_CHOOSE;
	old = PushAlpha(min(1.0f, ViewClock(im_t0) / IMP_FADE));
	if (im_step == STEP_FIND) Draw_Find(m, y);
	else if (im_step == STEP_CHOOSE) Draw_Choose(m, y);
	else Draw_Bring(m, y);
	PopAlpha(old);
	(void)dt;   // (the hook's: nothing here eases on it)
}

// ---------------------------------------------------------------------------
// the browse: the folders, a level at a time; a Quake one is picked

static void Browse_Open(const char *dir)
{
	strlcpy(im_dir, dir, sizeof(im_dir));
	im_ndirs = QWL_Import_List(im_dir, im_dirs, QWL_IMPORT_DIRS);
	im_scroll.pos = im_scroll.to = 0;
	im_browsing = true;
}

// One level up: its last part cut off ("C:" up is the top, the drives; "/" stays).
static void Browse_Up(void)
{
	char dir[MAX_OSPATH], *slash;
	strlcpy(dir, im_dir, sizeof(dir));
	slash = strrchr(dir, '/');
	if (slash && slash != dir) *slash = '\0';
	else if (slash) dir[1] = '\0';
	else dir[0] = '\0';
	Browse_Open(dir);
	Sound_Play(QWL_SND_BACK);
}

// Folder i of the list opened, or, a Quake one, picked.
static void Browse_Into(int i)
{
	if (i < 0 || i >= im_ndirs) return;
	if (im_dirs[i].quake && QWL_Import_Pick(im_dirs[i].path)) {
		im_browsing = false;
		Import_Started(STEP_CHOOSE);
		return;
	}
	Browse_Open(im_dirs[i].path);
	Sound_Play(QWL_SND_TICK);
}

static void Draw_DirRow(qwl_rect_t row, int i)
{
	int id = HIT_IMDIR0 + i;
	qbool quake = im_dirs[i].quake;
	qwl_text_t qt = TLabel(WP(11), COL_WIN);
	qt.track = 0.25f;
	UI_Region(id, row);
	UI_Box(row, UI_Hover() == id ? COL_ROW_HOT : quake ? COL_ROW_TOP : COL_ROW);
	UI_TextBox(RInset(row, WP(18)), TBody(WP(14), COL_WHITE), HA_LEFT, VA_MIDDLE, im_dirs[i].name);
	if (quake) UI_TextBox(RInset(row, WP(18)), qt, HA_RIGHT, VA_MIDDLE, "QUAKE  -  USE THIS");
}

static void Draw_Browse(float dt)
{
	qwl_rect_t p = Rect((CW - IMP_BROWSE_W) / 2, (CH - IMP_BROWSE_H) / 2, IMP_BROWSE_W, IMP_BROWSE_H), in, head, path, list;
	qwl_text_t lt = TLabel(WP(11), COL_FG_2);
	float y;
	int i;
	lt.track = 0.25f;
	UI_Fill(Rect(0, 0, CW, CH), QWL_RGB(QWL_HEX_SHADE, 200));
	UI_Region(HIT_IMBACKDROP, Rect(0, 0, CW, CH));
	UI_Box(p, COL_ROW);
	in = RInset(p, WP(28));
	head = RCutTop(&in, IMP_BUTTON_H, WP(12));
	UI_Button(HIT_IMCLOSE, RCutRight(&head, WP(120), WP(8)), BTN_MUTED, "CLOSE", 0);
	UI_Button(HIT_IMUP, RCutRight(&head, WP(90), WP(16)), BTN_MUTED, "UP", 0);
	UI_TextBox(head, THead(WP(30), COL_WHITE), HA_LEFT, VA_MIDDLE, "BROWSE");
	path = RCutTop(&in, WP(24), WP(16));
	UI_TextFit(path.x, path.y, lt, path.w, im_dir[0] ? UI_Upper(im_dir) : "THIS COMPUTER");
	list = in;
	im_scroll.max = max(0.0f, im_ndirs * (IMP_DIR_H + WP(6)) - list.h);
	UI_ScrollStep(&im_scroll, dt);
	UI_ClipBegin(list);
	UI_HitBounds(list);
	for (i = 0, y = list.y - im_scroll.pos; i < im_ndirs; i++, y += IMP_DIR_H + WP(6)) {
		if (y + IMP_DIR_H >= list.y && y <= list.y + list.h) Draw_DirRow(Rect(list.x, y, list.w - WP(16), IMP_DIR_H), i);
	}
	UI_HitBoundsEnd();
	UI_ClipEnd();
	if (!im_ndirs) UI_TextAt(list.x, list.y, TBody(WP(13), COL_FG_DIM), "No folders here.");
	UI_ScrollThumb(Rect(list.x + list.w - WP(6), list.y, WP(4), list.h), &im_scroll);
}

static void Import_Overlay(float dt)
{
	if (im_browsing) Draw_Browse(dt);
}

// ---------------------------------------------------------------------------
// input

static void Import_LoadConfig(void)
{
	qwl_cfg_entry_t list[QWL_CFG_LIST];
	int n = QWL_Config_List(list, QWL_CFG_LIST), i;
	for (i = 0; i < n; i++) {
		if (list[i].kind == QWL_CFG_NAMED && !strcasecmp(list[i].file, "imported.cfg")) break;
	}
	if (i < n && QWL_Config_Load(&list[i])) {
		im_note = "Your old config is on. SET UP YOUR QUAKE's SAVE makes it your config here.";
		Sound_Play(QWL_SND_CONFIRM);
		return;
	}
	im_note = i < n ? "Your old config couldn't be loaded: the console says why."
	                : "No imported config here: one was here already, so it was kept. LOAD it from SET UP YOUR QUAKE's CONFIGS.";
	Sound_Play(QWL_SND_BACK);
}

static qbool Browse_Click(int id)
{
	if (id == HIT_IMCLOSE || id == HIT_IMBACKDROP) Import_Back();
	else if (id == HIT_IMUP) Browse_Up();
	else if (id >= HIT_IMDIR0 && id <= HIT_IMDIR_LAST) Browse_Into(id - HIT_IMDIR0);
	return true;   // (up, it takes every press)
}

static qbool Import_Click(int id)
{
	int i = id - HIT_IMFOUND0;
	if (im_browsing) return Browse_Click(id);
	if (id >= HIT_IMFOUND0 && id <= HIT_IMFOUND_LAST && i < im.found_n) {
		if (QWL_Import_Pick(im.found[i].path)) Import_Started(STEP_CHOOSE);
	}
	else if (id >= HIT_IMKIND0 && id <= HIT_IMKIND_LAST) {
		im_want[id - HIT_IMKIND0] = !im_want[id - HIT_IMKIND0];
		Sound_Play(QWL_SND_TICK);
	}
	else if (id == HIT_IMREPLACE) im_replace = !im_replace;
	else if (id == HIT_IMBROWSE) Browse_Open(im_dir);   // (where it was last; "" the top)
	else if (id == HIT_IMSKIP || id == HIT_IMDONE) Import_Back();
	else if (id == HIT_IMAGAIN) QWL_Import_Find();
	else if (id == HIT_IMBRING && QWL_Import_Copy(im_want, im_replace)) {
		im_note = NULL;
		Import_Started(STEP_BRING);
	}
	else if (id == HIT_IMCANCEL) QWL_Import_Cancel();
	else if (id == HIT_IMCONFIG) Import_LoadConfig();
	else return false;
	return true;
}

// qwl_import_mock <0-5>: each step made up (1 finding, 2 found, 3 counted,
// 4 copying, 5 done; 0 the import's own again).
static qbool Import_Command(const char *name)
{
	int n;
	if (strcmp(name, "qwl_import_mock")) return false;
	n = Cmd_Argc() > 1 ? atoi(Cmd_Argv(1)) : 0;   // (the console's: clamped)
	im_mock = bound(0, n, IMP_MOCK_STEPS);
	if (im_mock) {
		Import_Defaults();
		im_step = im_mock <= 2 ? STEP_FIND : im_mock == 3 ? STEP_CHOOSE : STEP_BRING;
		im_t0 = UI_Now();
		Page_Go(TAB_IMPORT);
	}
	return true;
}

static void Import_Persist(qwl_persist_t *p)
{
	PERSIST(p, im_step);
	PERSIST(p, im_from);
	PERSIST(p, im_want);
	PERSIST(p, im_replace);
	PERSIST(p, im_browsing);
	PERSIST(p, im_dir);
	PERSIST(p, im_mock);
}

// The steps, in the top bar.
static const char *Import_TabLabel(int i)
{
	static const char *const tabs[STEP_COUNT] = { "FIND YOUR QUAKE", "WHAT COMES ALONG", "BRING IT IN" };
	return i >= 0 && i < STEP_COUNT ? tabs[i] : NULL;
}

static int Import_TabNow(void)
{
	return im_step;
}

static const qwl_navtabs_t import_topnav = { .label = Import_TabLabel, .count = STEP_COUNT, .selected = Import_TabNow,
                                             .pick = Import_Step };

// (its scroll: BROWSE's folders, the wheel's and the page keys')
const qwl_page_t page_import = { .draw = Draw_Import, .enter = Import_Enter, .click = Import_Click, .command = Import_Command,
                                 .scroll = &im_scroll, .persist = Import_Persist, .overlay = Import_Overlay, .topnav = &import_topnav,
                                 .back = Import_Back, .leave = Import_Leave };

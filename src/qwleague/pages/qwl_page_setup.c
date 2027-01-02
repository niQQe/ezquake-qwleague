/*
QWLeague screen — SET UP YOUR QUAKE, QWLeague style: a player's own setup,
the settings that matter, under tabs in the top bar (PLAYER, CONTROLS, VIEW,
WORLD, EFFECTS, VOICE, MATCHMAKING and CONFIGS; a place stepped into, like a
profile). Opened from SETTINGS' first card, or on MATCHMAKING from PLAY's foot. VOICE is SETTINGS' own voice page
(qwl_page_settings_voicelab.c), here too: its settings apply and are kept
as they are there, not by SAVE. MATCHMAKING is your account's, with a SAVE of
its own (qwl_page_setup_servers.c): the page's isn't shown on it.

What it changes applies as it's picked, in memory only, as ezQuake's own
settings do: nothing is written until SAVE (cfg_save), which asks nothing:
the config.cfg there before is kept in the history first (qwl_config.h).
SAVE AS NEW keeps what's on as a new config in the configs folder, under a
name it asks for, config.cfg untouched.
Leaving with changes not saved asks: SAVE, or TRY IT OUT IN GAME (ESC): they
stay, unsaved, as any setting changed in the console does. There's no undo:
what isn't saved goes with the game.

CONFIGS: config.cfg, the configs in the configs folder (the ones named here
among them) and the setups saved over (the newest 10), newest first. LOAD
puts one on at once, in memory (ezQuake's cfg_load: config.cfg untouched,
SAVE makes it config.cfg; never asked, as ezQuake's isn't); RENAME renames
a config there. Two columns: the configs, the backups. config.cfg: LOAD only.

PLAYER: you, your teammates and your enemies, each the game's own player on
a stage (qwl_page_setup_player.c). The other tabs' files: qwl_page_setup.h.
*/

#include "qwl_page_setup.h"
#include "qwl_config.h"
#include "qwl_host.h"



enum {
	HIT_WSAVE = QWL_HITS_SETUP, HIT_WSAVEAS,
	HIT_WPBACKDROP, HIT_WPSAVE, HIT_WPOTHER,   // the prompt: over the page, SAVE / SAVE AS NEW, TRY IT OUT IN GAME / CANCEL
	HIT_WHLOAD0, HIT_WHLOAD_LAST = HIT_WHLOAD0 + QWL_CFG_LIST - 1,   // CONFIGS: an entry's LOAD...
	HIT_WHNAME0, HIT_WHNAME_LAST = HIT_WHNAME0 + QWL_CFG_CONFIGS - 1,   // ...RENAME (a config: listed first, so within these)
	HIT_WHFIELD, HIT_WHOK,                                           // ...the name typed, and OK
	HIT_WHIMPORT                                                     // ...IMPORT FROM EZQUAKE
};
typedef char wiz_hits_fit[(int)HIT_WHIMPORT < (int)QWL_HITS_PLAYER ? 1 : -1];   // its ids stay under PLAYER's (qwl_page_setup.h)

// VIEW..EFFECTS: qwl_page_setup_looks.c's, in that order; VOICE: SETTINGS' own
enum { WIZ_WHO, WIZ_CONTROLS, WIZ_VIEW, WIZ_WORLD, WIZ_EFFECTS, WIZ_VOICE, WIZ_MATCH, WIZ_CONFIGS, WIZ_STEPS };
#define WIZ_LOOKS(s) ((s) >= WIZ_VIEW && (s) <= WIZ_EFFECTS)
enum { PROMPT_NONE, PROMPT_LEAVING, PROMPT_SAVEAS };   // the prompt: leaving with changes; SAVE AS NEW's name

static const char *const wiz_tab[WIZ_STEPS] = { "PLAYER", "CONTROLS", "VIEW", "WORLD", "EFFECTS", "VOICE", "MATCHMAKING", "CONFIGS" };
static const char *const wiz_sub[WIZ_STEPS] = {
	"Your name and team, your colours, and how you see teammates and enemies.",
	NULL,   // CONTROLS: none (its sub-bar heads it)
	"Your weapon, your field of view and your crosshair.",
	"Textures, flat colours, the sky and liquids, and how bright it all is.",
	"Explosions, trails, glows and the screen's flashes.",
	NULL,   // VOICE: none (its own head says it)
	"Where you're matched and on which servers. Saved to your account, the same on the website, not in your config.",
	"Your config, the others in your configs folder, and every setup you saved over. LOAD puts one on. Your old ezQuake's: IMPORT.",
};

// Every setting it may change: as they're in the config (found on the way
// in, again after a save), to count what's changed and not saved yet. A
// tab's settings are added here with the tab.
static const char *const wiz_cvars[] = {
	"name", "team", "topcolor", "bottomcolor",
	"r_teamskincolor", "r_enemyskincolor", "r_skincolormode", "teamskin", "enemyskin",
	"teamtopcolor", "teambottomcolor", "enemytopcolor", "enemybottomcolor", "r_fullbrightSkins",
	"sensitivity", "m_pitch", "cl_weaponhide", "cl_weaponhide_axe", "in_raw", "qwl_mouse_dpi",   // CONTROLS (its binds: Controls_Snapshot)
	"fov", "r_drawviewmodel", "crosshair", "crosshairimage", "crosshairsize", "crosshairscale", "crosshaircolor",   // HOW IT LOOKS: VIEW...
	"gl_picmip", "gl_miptexLevel", "gl_texturemode", "r_drawflat", "r_drawflat_mode", "r_wallcolor", "r_floorcolor", "r_fastsky", "r_skycolor", "r_fastturb", "r_watercolor", "r_lavacolor", "gl_gamma", "gl_contrast",   // ...WORLD...
	"r_explosionType", "r_explosionLight", "r_explosionLightColor", "r_rocketTrail", "r_rocketLight", "r_rocketLightColor", "r_grenadeTrail", "gl_flashblend",
	"r_powerupGlow", "cl_muzzleflash", "r_lightflicker", "gl_polyblend", "v_damagecshift", "v_quadcshift", "v_pentcshift",
	"v_ringcshift", "v_suitcshift", "v_contentblend", "cl_bonusflash", "cl_fakeshaft", "r_telesplash",   // ...EFFECTS
};
#define WIZ_CVARS ((int)(sizeof(wiz_cvars) / sizeof(*wiz_cvars)))


static int   wiz_step = WIZ_WHO;
static qwl_tab_t wiz_from = TAB_SETTINGS;   // the page it was opened from: back goes there
static char  wiz_found[WIZ_CVARS][128];   // each of wiz_cvars as the config has it...
static qbool wiz_live = false;            // ...once found (until a save, or a backup put back: Setup_Forget)
TRANSIENT static qbool    wiz_unsaved = false;   // SAVE couldn't back config.cfg up, so didn't write it
TRANSIENT static double   wiz_saved_t = -100;    // when it last saved (the footer says so a while)
TRANSIENT static int      wiz_prompt = PROMPT_NONE;   // the prompt up
TRANSIENT static char     wiz_savedas[QWL_CFG_LABEL + 1];   // SAVE AS NEW's last name...
TRANSIENT static double   wiz_savedas_t = -100;  // ...when (the footer says so a while)
TRANSIENT static qwl_cfg_entry_t wiz_hist[QWL_CFG_LIST];   // CONFIGS: config.cfg, the configs, the backups...
TRANSIENT static int      wiz_nhist = -1;        // ...how many (-1: to read)
TRANSIENT static int      wiz_naming = -1;       // ...the one being named (-1 none)...
TRANSIENT static CEditBox wiz_name;              // ...its name, typed
TRANSIENT static char     wiz_hnote[120];        // ...what the last LOAD / RENAME did
TRANSIENT static qwl_scroll_t wiz_hscroll[2];    // ...each column scrolled (the wheel over it): the configs, the backups...
TRANSIENT static qwl_rect_t wiz_hlist[2];        // ...where each was drawn
TRANSIENT static int      wiz_loading = -1;      // ...the entry LOAD was pressed on, LOADING up till it's on (-1 none)...
TRANSIENT static int      wiz_load_frames;       // ...frames LOADING's been drawn (the load's queued once it's been seen)...
TRANSIENT static char     wiz_load_title[QWL_CFG_LABEL + 1];   // ...what it's loading (the list's read again under it)...
TRANSIENT static double   wiz_load_t0, wiz_load_last;   // ...real time it came up, and of its last frame...
TRANSIENT static int      wiz_load_smooth;       // ...quick frames in a row since the load (the game settled again)...
TRANSIENT static double   wiz_load_done;         // ...real time it settled: fading out from then, the page free (0 none)
TRANSIENT static char     wiz_loaded[QWL_CFG_LABEL + 1];   // a config loaded since the last save (not config.cfg): its name, a change till saved

// ---------------------------------------------------------------------------
// settings

const char *Setup_Get(const char *name)
{
	cvar_t *v = Cvar_Find(name);
	return v ? v->string : "";
}

void Setup_Set(const char *name, const char *value)
{
	cvar_t *v = Cvar_Find(name);
	char buf[128];
	if (!v || !strcmp(v->string, value)) return;
	strlcpy(buf, value, sizeof(buf));
	Cvar_Set(v, buf);
}



int Setup_ParseRGB(const char *s, byte *rgb)
{
	float f[3];
	int n = QWL_ParseFloats(s, f, 3), k;
	for (k = 0; k < n; k++) rgb[k] = (byte)bound(0.0f, f[k], 255.0f);   // (finite: QWL_ParseFloats's)
	return n;
}


void Setup_HSVToRGB(const float *hsv, byte *rgb)
{
	float h = (float)fmod(hsv[0], 1.0) * 6, s = hsv[1], v = hsv[2], f = h - (int)h;
	float c[6][3] = { { 1, f, 0 }, { 1 - f, 1, 0 }, { 0, 1, f }, { 0, 1 - f, 1 }, { f, 0, 1 }, { 1, 0, 1 - f } };
	int k;
	for (k = 0; k < 3; k++) rgb[k] = (byte)(255 * v * (1 - s + s * c[(int)h % 6][k]) + 0.5f);
}

void Setup_RGBToHSV(const byte *rgb, float *hsv)
{
	float r = rgb[0] / 255.0f, g = rgb[1] / 255.0f, b = rgb[2] / 255.0f;
	float mx = max(r, max(g, b)), mn = min(r, min(g, b)), d = mx - mn, h = 0;
	if (d > 0) {
		if (mx == r) h = (float)fmod((g - b) / d + 6, 6);
		else if (mx == g) h = (b - r) / d + 2;
		else h = (r - g) / d + 4;
	}
	hsv[0] = h / 6;
	hsv[1] = mx > 0 ? d / mx : 0;
	hsv[2] = mx;
}






// ---------------------------------------------------------------------------
// in and out

void Setup_Open(void)
{
	wiz_from = TAB_SETTINGS;
	Page_Go(TAB_SETUP);
}


// What's set now taken for what the config has (on the way in the first
// time, after a save).
static void Setup_Found(void)
{
	int i;
	for (i = 0; i < WIZ_CVARS; i++) strlcpy(wiz_found[i], Setup_Get(wiz_cvars[i]), sizeof(wiz_found[i]));
	Controls_Snapshot();
	wiz_loaded[0] = '\0';
	wiz_live = true;
}

// How many of its settings and binds differ from the config's: changed, not saved.
static int Setup_Changes(void)
{
	int i, n = 0;
	if (!wiz_live) return 0;
	for (i = 0; i < WIZ_CVARS; i++) n += strcmp(Setup_Get(wiz_cvars[i]), wiz_found[i]) != 0;
	return n + Controls_Changes() + (wiz_loaded[0] != 0);   // a config loaded: all of it (the HUD too) a change
}

static void Setup_Enter(void)
{
	// what the config has, found the first time in; tried out and back again,
	// the changes not saved are still changes
	if (!wiz_live) Setup_Found();
	Looks_Enter();
	Player_Enter();
	VoiceLab_Enter();
	MatchSet_Enter();
	wiz_unsaved = false;
	wiz_prompt = PROMPT_NONE;
	wiz_nhist = -1;   // CONFIGS read fresh: back from IMPORT, its imported.cfg among them
}

// Left, whichever way (back, another page, the game): what's changed stays,
// in memory, as ezQuake's settings do. The preview's own game ends.
static void Setup_Leave(void)
{
	Controls_Blur();
	Looks_Blur();
	QWL_Host_PreviewEnd();   // the live preview's own game, if it started one
	Glyphs_Leave();
	wiz_prompt = PROMPT_NONE;
	wiz_naming = -1;
	wiz_loading = -1;   // a LOAD not queued yet: dropped
	wiz_load_done = 0;
}

// The leave prompt up: changes not saved.
static void Setup_Prompt(void)
{
	Controls_Blur();          // a sensitivity half typed counts
	Looks_Blur();             // ...a field of view too
	wiz_prompt = PROMPT_LEAVING;
	Sound_Play(QWL_SND_TICK);
}

// Out to where it was opened from (SETTINGS' cards); to_game (TRY IT OUT IN GAME): in a game (not the
// preview's own), on into it.
static void Setup_Out(qbool to_game)
{
	qbool ingame = cls.state >= ca_connected && !QWL_Host_PreviewMapName();
	wiz_prompt = PROMPT_NONE;
	Sound_Play(QWL_SND_BACK);
	Page_Go(wiz_from);
	if (to_game && ingame) M_LeaveMenus();
}

// Back, ESC, the cog: changes not saved asked about first.
static void Setup_Back(void)
{
	if (Setup_Changes() > 0) Setup_Prompt();
	else Setup_Out(false);
}

// SAVE: the config.cfg there kept in the history, then written. Left after,
// when it was asked on the way out.
static void Setup_Save(void)
{
	qbool leaving = wiz_prompt == PROMPT_LEAVING;
	Controls_Blur();          // a sensitivity half typed counts
	Looks_Blur();             // ...a field of view too
	Setup_Set("in_raw", "1");   // always, never asked: nobody plays without it now
	wiz_prompt = PROMPT_NONE;
	if (!QWL_Config_Backup()) {   // no backup, no write: what's there may be all a player has
		wiz_unsaved = true;
		Sound_Play(QWL_SND_BACK);
		return;
	}
	Cbuf_AddText("cfg_save\n");
	Setup_Found();   // what's set is the config's now
	wiz_nhist = -1;   // one more in the history
	wiz_unsaved = false;
	wiz_saved_t = UI_Now();
	Sound_Play(QWL_SND_CONFIRM);
	if (leaving) Page_Go(wiz_from);
}

// SAVE AS NEW pressed: its prompt, the name to type (empty).
static void Setup_SaveAsAsk(void)
{
	Controls_Blur();          // a sensitivity half typed counts
	Looks_Blur();             // ...a field of view too
	wiz_naming = -1;
	CEditBox_Init(&wiz_name, 40, QWL_CFG_LABEL);
	wiz_prompt = PROMPT_SAVEAS;
	Sound_Play(QWL_SND_TICK);
}

// SAVE AS NEW's name given: what's on kept as a config under it (config.cfg
// untouched: what's on still counts as not saved there).
static void Setup_SaveAs(void)
{
	Setup_Set("in_raw", "1");   // as SAVE does
	if (!QWL_Config_SaveAs(wiz_name.text)) {
		Sound_Play(QWL_SND_BACK);   // nothing to make a file name of: the prompt stays, its hint says what goes
		return;
	}
	strlcpy(wiz_savedas, wiz_name.text, sizeof(wiz_savedas));
	wiz_savedas_t = UI_Now();
	wiz_prompt = PROMPT_NONE;
	wiz_nhist = -1;
	Sound_Play(QWL_SND_CONFIRM);
}

static void Setup_Step(int s)
{
	s = bound(0, s, WIZ_STEPS - 1);
	if (s == wiz_step) return;
	Controls_Blur();
	Looks_Blur();
	wiz_step = s;
	if (s == WIZ_VOICE) VoiceLab_Enter();   // (its device lists closed, no key being bound)
	else if (s == WIZ_MATCH) MatchSet_Enter();
	wiz_nhist = -1;   // CONFIGS read fresh each time it's opened
	wiz_naming = -1;
	wiz_hnote[0] = '\0';
	Sound_Play(QWL_SND_TICK);
}

// From elsewhere (Page_Open), on the tab named (SETUP_AT_MATCHMAKING; else the one it was on).
static void Setup_OpenAt(const char *arg)
{
	if (tab != TAB_SETUP) {
		wiz_from = tab;
		Page_Go(TAB_SETUP);
	}
	if (!strcmp(arg, SETUP_AT_MATCHMAKING)) Setup_Step(WIZ_MATCH);
}

// ---------------------------------------------------------------------------
// drawing

// The leave prompt, over the page: what's not saved, SAVE or TRY IT OUT IN GAME.
static void Draw_Prompt(void)
{
	int n = Setup_Changes();
	const char *say = va("You've changed %d setting%s. SAVE keeps %s. TRY IT OUT IN GAME keeps %s on until you close the game, without saving.",
	                     n, n == 1 ? "" : "s", n == 1 ? "it" : "them", n == 1 ? "it" : "them");
	float w = 640, h, y;
	qwl_rect_t p, in;
	h = 28 + 40 + UI_ParagraphHeight(TBody(13, COL_FG_2), w - 56, 20, say) + 30 + 46 + 28;
	p = Rect((CW - w) / 2, (CH - h) / 2, w, h);
	in = RInset(p, 28);
	UI_Fill(Rect(0, 0, CW, CH), QWL_RGB(QWL_HEX_SHADE, 200));
	UI_Region(HIT_WPBACKDROP, Rect(0, 0, CW, CH));   // the page under it takes nothing
	UI_Box(p, COL_ROW);
	UI_TextAt(in.x, in.y, THead(22, COL_WHITE), "SAVE YOUR SETUP?");
	y = in.y + 40;
	UI_Paragraph(in.x, y, TBody(13, COL_FG_2), in.w, 20, say);
	y = p.y + p.h - 28 - 46;
	UI_Button(HIT_WPOTHER, Rect(in.x, y, 260, 46), BTN_MUTED, "TRY IT OUT IN GAME", 0);
	UI_Button(HIT_WPSAVE, Rect(in.x + in.w - 220, y, 220, 46), BTN_PRIMARY, "SAVE", 0);
}

// When a setup was made, as people say it: Today 13:45, Yesterday 23:31,
// Nov 4 23:31 (another year: Nov 4 2025).
static void Wiz_When(time_t t, char *out, size_t size)
{
	static const char *const mon[12] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
	time_t now = time(NULL);
	struct tm a, b;
	if (!LocalTm(t, &a) || !LocalTm(now, &b)) {
		out[0] = '\0';
		return;
	}
	if (a.tm_year != b.tm_year) snprintf(out, size, "%s %d %d", mon[a.tm_mon], a.tm_mday, 1900 + a.tm_year);
	else if (a.tm_yday == b.tm_yday) snprintf(out, size, "Today %02d:%02d", a.tm_hour, a.tm_min);
	else if (a.tm_yday == b.tm_yday - 1) snprintf(out, size, "Yesterday %02d:%02d", a.tm_hour, a.tm_min);
	else snprintf(out, size, "%s %d %02d:%02d", mon[a.tm_mon], a.tm_mday, a.tm_hour, a.tm_min);
}

// An entry's title, as CONFIGS lists it: config, a config's name, a backup's
// "Backup - " and when (Backup - Today 14:11).
static void Wiz_Title(const qwl_cfg_entry_t *e, char *out, size_t size)
{
	char when[48];
	if (e->kind == QWL_CFG_MAIN) strlcpy(out, "config", size);
	else if (e->kind == QWL_CFG_NAMED) strlcpy(out, e->name, size);
	else {
		Wiz_When(e->t, when, sizeof(when));
		snprintf(out, size, "Backup - %s", when);
	}
}

// A CONFIGS button, small, on a row.
static void Wiz_RowButton(qwl_rect_t r, int id, const char *label, qbool hot)
{
	qwl_text_t t = TLabel(9, COL_WHITE);
	t.track = 0.2f;
	UI_NineSlice(r, 8, hot ? "rr-accent" : UI_Hover() == id ? "rr-surface-3" : "rr-button-dark-hot", 1.0f);
	UI_TextBox(r, t, HA_CENTER, VA_MIDDLE, label);
	UI_Region(id, r);
}

// A CONFIGS row (entry k): its name and when, or the field its name's typed
// into, and its buttons: LOAD, and RENAME on a config (config.cfg, a
// backup: LOAD only).
static void Wiz_HistRow(qwl_rect_t row, int k)
{
	const qwl_cfg_entry_t *e = &wiz_hist[k];
	char when[48], title[64];
	qbool now = e->kind == QWL_CFG_MAIN, changed = now && Setup_Changes() > 0;
	float bx = row.x + row.w - 10 - 110;
	UI_NineSlice(row, 8, now ? "rr-surface-2" : "rr-surface", 1.0f);
	if (wiz_naming == k) {   // its name being typed: the field, OK
		UI_TextField(HIT_WHFIELD, Rect(row.x + 10, row.y + 7, row.w - 20 - 110 - 10, row.h - 14), &wiz_name, "LAN, TOURNAMENT...", true, FIELD_PLAIN);
		Wiz_RowButton(Rect(bx, row.y + 9, 110, row.h - 18), HIT_WHOK, "OK", true);
		return;
	}
	Wiz_When(e->t, when, sizeof(when));
	Wiz_Title(e, title, sizeof(title));
	UI_TextBox(Rect(row.x + 16, row.y, row.w * 0.5f, row.h * 0.62f), TBody(14, COL_WHITE), HA_LEFT, VA_MIDDLE, title);
	UI_TextBox(Rect(row.x + 16, row.y + row.h * 0.42f, row.w * 0.5f, row.h * 0.5f), TBody(11, COL_FG_DIM), HA_LEFT, VA_MIDDLE,
	           now ? (changed ? "What the game starts with. What's on now isn't in it: LOAD gets it back."
	                          : va("%s  -  config.cfg  -  what the game starts with", when))
	           : e->kind == QWL_CFG_NAMED ? va("%s  -  %s", when, e->file)
	           : "");
	Wiz_RowButton(Rect(bx, row.y + 9, 110, row.h - 18), HIT_WHLOAD0 + k, "LOAD", false);
	bx -= 110 + 8;
	if (e->kind == QWL_CFG_NAMED) Wiz_RowButton(Rect(bx, row.y + 9, 110, row.h - 18), HIT_WHNAME0 + k, "RENAME", false);
}

// A CONFIGS column (c: 0 the configs, 1 the backups): its heading, then
// entries from..to-1 (scrolled when they're more than fit).
static void Wiz_Column(int c, qwl_rect_t col, int from, int to, const char *head, float dt)
{
	const float rh = 52, gap = 8;
	float y;
	qwl_rect_t list = Rect(col.x, col.y + 40, col.w, col.h - 40);
	qwl_scroll_t *sc = &wiz_hscroll[c];
	int i;
	UI_TextAt(col.x, col.y, THead(18, COL_WHITE), head);
	wiz_hlist[c] = list;
	sc->max = max(0.0f, (to - from) * (rh + gap) - gap - list.h);
	sc->to = bound(0, sc->to, sc->max);
	UI_ScrollStep(sc, dt);
	UI_ClipBegin(list);
	UI_HitBounds(list);   // a row scrolled half out is pressable only where it shows
	y = list.y - sc->pos;
	for (i = from; i < to; i++, y += rh + gap) {
		if (y + rh > list.y && y < list.y + list.h) Wiz_HistRow(Rect(list.x, y, list.w, rh), i);
	}
	UI_HitBoundsEnd();
	UI_ClipEnd();
	if (to == from) UI_TextAt(list.x, list.y + 4, TBody(13, COL_FG_DIM), "None yet.");
	if (sc->max > 0) {
		float th = list.h * list.h / (list.h + sc->max), ty = list.y + (list.h - th) * sc->pos / sc->max;
		UI_NineSlice(Rect(list.x + list.w + 8, ty, 4, th), 2, "rr-white", 0.18f);
	}
}

// CONFIGS: two columns. The configs (config.cfg, then the ones kept for good)
// on the left, the backups SAVE made on the right.
static void Draw_Configs(qwl_rect_t r, float dt)
{
	const float gap = 48;
	float old = PushAlpha(HeaderIn(3, 0.05f, 0.5f)), cw;
	int split;
	if (wiz_nhist < 0) wiz_nhist = QWL_Config_List(wiz_hist, QWL_CFG_LIST);
	UI_Preload("spin-blades");   // LOADING's spinner ready before a LOAD: pictures load in the background,
	UI_Preload("spin-tri");      // ...and LOADING's up two frames before the load holds everything
	if (wiz_hnote[0]) {   // what the last LOAD / RENAME did, over both
		UI_TextFit(r.x, r.y, TBody(12, COL_ACCENT), r.w, wiz_hnote);
		r.y += 26;
		r.h -= 26;
	}
	{   // an old ezQuake's configs (and the rest of it) brought in: IMPORT
		qwl_rect_t top = RCutTop(&r, WP(44), WP(16));
		UI_Button(HIT_WHIMPORT, RCutLeft(&top, WP(300), 0), BTN_MUTED, "IMPORT FROM EZQUAKE...", 0);
	}
	for (split = 0; split < wiz_nhist && wiz_hist[split].kind != QWL_CFG_OLD; split++) {}   // (listed configs first, then backups)
	cw = (min(r.w, 1500.0f) - gap) / 2;
	Wiz_Column(0, Rect(r.x, r.y, cw, r.h), 0, split, "CONFIGS", dt);
	Wiz_Column(1, Rect(r.x + cw + gap, r.y, cw, r.h), split, wiz_nhist, "BACKUPS", dt);
	PopAlpha(old);
}

// SAVE AS NEW's prompt: the name, CANCEL, SAVE AS NEW.
static void Draw_SaveAs(void)
{
	const char *say = "What's on now, kept for good as a config in your configs folder. Your config.cfg stays as it is.";
	float w = 640, h, y;
	qwl_rect_t p, in;
	qwl_text_t lt = TLabel(9, COL_FG_2);
	lt.track = 0.2f;
	h = 28 + 40 + UI_ParagraphHeight(TBody(13, COL_FG_2), w - 56, 20, say) + 22 + 18 + 44 + 10 + 16 + 28 + 46 + 28;
	p = Rect((CW - w) / 2, (CH - h) / 2, w, h);
	in = RInset(p, 28);
	UI_Fill(Rect(0, 0, CW, CH), QWL_RGB(QWL_HEX_SHADE, 200));
	UI_Region(HIT_WPBACKDROP, Rect(0, 0, CW, CH));   // the page under it takes nothing
	UI_Box(p, COL_ROW);
	UI_TextAt(in.x, in.y, THead(22, COL_WHITE), "SAVE AS A NEW CONFIG");
	y = in.y + 40;
	y += UI_Paragraph(in.x, y, TBody(13, COL_FG_2), in.w, 20, say) + 22;
	UI_TextAt(in.x, y, lt, "NAME");
	y += 18;
	UI_TextField(HIT_WHFIELD, Rect(in.x, y, in.w, 44), &wiz_name, "LAN, TOURNAMENT...", true, FIELD_PLAIN);
	y += 44 + 10;
	UI_TextAt(in.x, y, TBody(11, COL_FG_DIM), "Allowed characters: letters, numbers, spaces, - and _");
	y = p.y + p.h - 28 - 46;
	UI_Button(HIT_WPOTHER, Rect(in.x, y, 160, 46), BTN_MUTED, "CANCEL", 0);
	UI_Button(HIT_WPSAVE, Rect(in.x + in.w - 240, y, 240, 46), BTN_PRIMARY, "SAVE AS NEW", 0);
}

static void Wiz_LoadNow(int k);

// LOADING, over the page, while a LOAD's on its way: drawn twice (so it's on
// screen, whatever's buffered), then the load queued: no time added for show.
// cfg_load's own frame isn't all of it: what it restarts (textures, the HUD,
// sounds...) holds the game frames after. So it stays till frames come quick
// again, LOAD_SETTLED in a row, then fades out over LOAD_FADE: the page under
// it free at once, nothing held for the fade.
#define LOAD_MAX      15.0   // seconds at most, whatever the frames do
#define LOAD_QUICK    0.1    // a frame this quick: the game's not held
#define LOAD_SETTLED  3      // ...this many in a row: settled
#define LOAD_FADE     0.45   // seconds it fades out after
static void Draw_LoadingBox(void)
{
	float w = 420, h = 150;
	qwl_rect_t p = Rect((CW - w) / 2, (CH - h) / 2, w, h);
	UI_Fill(Rect(0, 0, CW, CH), QWL_RGB(QWL_HEX_SHADE, 200));
	UI_Box(p, COL_ROW);
	Draw_SpinnerTint(p.x + w / 2, p.y + 46, 16, COL_ACCENT);
	UI_TextBox(Rect(p.x, p.y + 76, w, 28), THead(18, COL_WHITE), HA_CENTER, VA_MIDDLE, "LOADING");
	UI_TextBox(Rect(p.x + 20, p.y + 106, w - 40, 20), TBody(12, COL_FG_2), HA_CENTER, VA_MIDDLE, wiz_load_title);
}

static void Draw_Loading(void)
{
	double now = qwl_ui.real;   // real time: UI_Now() counts a held frame as a short one
	if (wiz_loading < 0) {   // done: fading out, over a page that takes presses again
		if (wiz_load_done > 0 && now - wiz_load_done < LOAD_FADE) {
			float old = PushAlpha(1.0f - (float)((now - wiz_load_done) / LOAD_FADE));
			Draw_LoadingBox();
			PopAlpha(old);
		}
		return;
	}
	if (wiz_load_frames >= 3) {   // queued: how the frames come since
		wiz_load_smooth = now - wiz_load_last < LOAD_QUICK ? wiz_load_smooth + 1 : 0;
		if (wiz_load_smooth >= LOAD_SETTLED || now - wiz_load_t0 > LOAD_MAX) {
			wiz_loading = -1;
			wiz_load_done = now;
			Draw_LoadingBox();   // (this frame's the fade's first)
			return;
		}
	}
	if (wiz_load_frames == 0) wiz_load_t0 = now;
	wiz_load_last = now;
	Draw_LoadingBox();
	UI_Region(HIT_WPBACKDROP, Rect(0, 0, CW, CH));   // the page under it takes nothing
	if (wiz_load_frames < 2) wiz_load_frames++;
	if (wiz_load_frames == 2) {
		wiz_load_frames = 3;
		Wiz_LoadNow(wiz_loading);
		wiz_load_smooth = 0;
	}
}

// SAVE, SAVE AS NEW and what isn't saved yet, top right: beside the sub-bar
// or the heading, over the top bar's shade (so drawn with the overlay).
static void Draw_SaveRow(void)
{
	float m = PageMargin(), old = PushAlpha(HeaderIn(1, 0.05f, 0.5f));
	qwl_rect_t note = Rect(m, SUBNAV_Y, CW - 2 * m, SUBNAV_H);
	UI_Button(HIT_WSAVE, RCutRight(&note, 180, 12), BTN_PRIMARY, "SAVE", 0);
	if (UI_Hover() == HIT_WSAVE) UI_Tooltip("Into your config.cfg. What it had before is kept in CONFIGS.");
	UI_Button(HIT_WSAVEAS, RCutRight(&note, 200, 20), BTN_MUTED, "SAVE AS NEW...", 0);
	{   // what isn't saved yet, in what's left
		int n = Setup_Changes();
		qbool fresh = UI_Now() - wiz_saved_t < 4 && !n;
		UI_TextBox(note, TBody(12, wiz_unsaved || n ? COL_ACCENT : COL_FG_DIM), HA_RIGHT, VA_MIDDLE,
		           wiz_unsaved ? "Couldn't back up your config, so it wasn't saved. The console says why."
		           : fresh ? "Saved. What you had before is in CONFIGS."
		           : UI_Now() - wiz_savedas_t < 4 ? va("Saved as %s, in CONFIGS. config.cfg is as it was.", wiz_savedas)
		           : wiz_loaded[0] ? va("%s is on, not saved as your config yet.", wiz_loaded)
		           : n ? va("%d change%s on, not in your config yet.", n, n == 1 ? "" : "s")
		           : "Everything here is in your config.");
	}
	PopAlpha(old);
}

static void Setup_Overlay(float dt)
{
	if (wiz_step != WIZ_MATCH) Draw_SaveRow();   // (nothing there is the config's: it has a SAVE of its own)
	Glyphs_Draw(dt);
	Draw_Loading();
	if (wiz_prompt == PROMPT_LEAVING) Draw_Prompt();
	else if (wiz_prompt == PROMPT_SAVEAS) Draw_SaveAs();
}

static void Draw_Setup(float dt)
{
	float m = PageMargin(), e, old, y = wiz_step == WIZ_CONTROLS ? SUBNAV_BOTTOM + 22 : BAR_H + 34;   // under the sub-bar, when the tab has one
	qwl_rect_t body;

	Player_Unpoint();   // (drawn again below if PLAYER's up: else a press where its parts were would still drag them)

	// the tab: what it's for (its name's on the tab bar already; one with a
	// sub-bar has the page all its own)
	if (wiz_sub[wiz_step]) {
		e = HeaderIn(0, 0, 0.5f); old = PushAlpha(e);
		UI_TextAt(m, y, TBody(14, COL_FG_2), wiz_sub[wiz_step]);
		PopAlpha(old);
		y += 40;
	}

	body = Rect(m, y, CW - 2 * m, PAGE_BOTTOM - 22 - y);
	if (wiz_step == WIZ_VOICE)   // (as SETTINGS has it: from where a sub-bar would be)
		VoiceSettings_Draw(Rect(m, SUBNAV_Y, body.w, body.y + body.h - SUBNAV_Y));
	else if (wiz_step == WIZ_WHO) Player_Draw(body, dt);
	else if (wiz_step == WIZ_CONTROLS) Controls_Draw(body, dt);
	else if (wiz_step == WIZ_MATCH) MatchSet_Draw(body, dt);
	else if (wiz_step == WIZ_CONFIGS) Draw_Configs(body, dt);
	else Looks_Draw(body, wiz_step - WIZ_VIEW, dt);

}

// ---------------------------------------------------------------------------
// the page

qbool Setup_In(qwl_rect_t r)
{
	return r.w > 0 && qwl_ui.mx >= r.x && qwl_ui.mx <= r.x + r.w && qwl_ui.my >= r.y && qwl_ui.my <= r.y + r.h;
}


// The pointer, to the tab up (PLAYER's: a player turned, a tint picked).
static void Setup_Mouse(const mouse_state_t *ms)
{
	if (Glyphs_IsOpen() || wiz_prompt != PROMPT_NONE || wiz_loading >= 0) {   // over the page: nothing under it moves
		Player_Release();
		return;
	}
	if (wiz_step == WIZ_VOICE) { VoiceLab_Mouse(ms); return; }
	if (wiz_step == WIZ_MATCH) { MatchSet_Mouse(ms); return; }
	if (wiz_step == WIZ_CONTROLS && Controls_Mouse(ms)) return;
	if (WIZ_LOOKS(wiz_step) && Looks_Mouse(ms)) return;
	Player_Mouse(ms);
}

// CONFIGS' LOAD on entry k, done: on at once, in memory, never asked (as
// ezQuake's cfg_load isn't). config.cfg stays as it is; another config loaded
// counts as a change till it's saved.
static void Wiz_LoadNow(int k)
{
	const qwl_cfg_entry_t *e;
	qbool ok;
	if (k >= wiz_nhist) return;
	e = &wiz_hist[k];
	ok = QWL_Config_Load(e);
	if (ok && e->kind == QWL_CFG_MAIN) wiz_loaded[0] = '\0';   // back to config.cfg: nothing loaded over it
	else if (ok) Wiz_Title(e, wiz_loaded, sizeof(wiz_loaded));
	strlcpy(wiz_hnote, !ok ? "Couldn't load it. The console says why."
	                   : e->kind == QWL_CFG_MAIN ? "config.cfg is on again."
	                   : va("%s is on. SAVE makes it your config.cfg; LOAD config gets yours back.", wiz_loaded), sizeof(wiz_hnote));
	wiz_nhist = -1;
	Sound_Play(ok ? QWL_SND_CONFIRM : QWL_SND_BACK);
}

// CONFIGS' LOAD pressed on entry k: LOADING up first. cfg_load holds the game
// till it's done (a second or more, with what it restarts), and a press is
// read before the frame's commands run: queued from here it would freeze the
// page with nothing said. So LOADING is drawn, and the load queued from it.
static void Wiz_Load(int k)
{
	if (k < 0 || k >= wiz_nhist || k >= QWL_CFG_LIST) return;
	wiz_loading = k;
	wiz_load_frames = 0;
	wiz_load_done = 0;
	Wiz_Title(&wiz_hist[k], wiz_load_title, sizeof(wiz_load_title));
	Sound_Play(QWL_SND_TICK);
}

// The name typed in CONFIGS: the config renamed.
static void Wiz_NameDone(void)
{
	qbool ok = wiz_naming >= 0 && wiz_naming < wiz_nhist && QWL_Config_Rename(&wiz_hist[wiz_naming], wiz_name.text);
	strlcpy(wiz_hnote, !ok ? "Couldn't do it: give it a name with a letter or a number in it."
	                   : va("Renamed %s.", wiz_name.text), sizeof(wiz_hnote));
	if (ok) wiz_naming = -1;
	wiz_nhist = -1;
	Sound_Play(ok ? QWL_SND_CONFIRM : QWL_SND_BACK);
}

static qbool Setup_Click(int id)
{
	if (wiz_loading >= 0) return true;   // LOADING up: nothing till it's on
	if (wiz_prompt == PROMPT_LEAVING) {   // the leave prompt, while it's up: all of it
		if (id == HIT_WPSAVE) Setup_Save();
		else if (id == HIT_WPOTHER) Setup_Out(true);
		return true;
	}
	if (wiz_prompt == PROMPT_SAVEAS) {   // SAVE AS NEW's, the same
		if (id == HIT_WPSAVE) Setup_SaveAs();
		else if (id == HIT_WPOTHER) { wiz_prompt = PROMPT_NONE; Sound_Play(QWL_SND_BACK); }
		return true;
	}
	if (Glyphs_Click(id)) return true;   // the glyph picker, while it's up: all of it
	if (wiz_step == WIZ_VOICE && VoiceLab_Click(id)) return true;
	if (wiz_step == WIZ_MATCH && MatchSet_Click(id)) return true;
	if (wiz_step == WIZ_CONTROLS && Controls_Click(id)) return true;
	if (WIZ_LOOKS(wiz_step) && Looks_Click(id)) return true;
	if (wiz_naming >= 0 && id != HIT_WHFIELD && id != HIT_WHOK) wiz_naming = -1;   // a name half typed: let go
	if (Player_Click(id)) return true;
	if (id == HIT_WHIMPORT) {   // IMPORT, back to CONFIGS after (what's changed here stays, as leaving any way)
		Sound_Play(QWL_SND_CONFIRM);
		Import_Open(TAB_SETUP);
	}
	else if (id == HIT_WSAVE) Setup_Save();
	else if (id == HIT_WSAVEAS) Setup_SaveAsAsk();
	else if (id >= HIT_WHLOAD0 && id <= HIT_WHLOAD_LAST) Wiz_Load(id - HIT_WHLOAD0);
	else if (id >= HIT_WHNAME0 && id <= HIT_WHNAME_LAST) {   // a name to type, in the row
		wiz_naming = id - HIT_WHNAME0;
		CEditBox_Init(&wiz_name, 40, QWL_CFG_LABEL);
		if (wiz_naming < wiz_nhist) {   // to start from: the config's own name
			strlcpy(wiz_name.text, wiz_hist[wiz_naming].name, sizeof(wiz_name.text));
			wiz_name.pos = (unsigned)strlen(wiz_name.text);
		}
		strlcpy(wiz_hnote, "Allowed characters: letters, numbers, spaces, - and _", sizeof(wiz_hnote));
		Sound_Play(QWL_SND_TICK);
	}
	else if (id == HIT_WHOK) Wiz_NameDone();
	else if (id == HIT_WHFIELD) { /* typed into: Setup_Key */ }
	else return false;
	return true;
}

// A key in a name being typed: what a name may hold (letters, digits, space,
// - and _) and the keys that move and delete; any other character refused, heard.
static void Wiz_NameKey(int key, wchar unichar)
{
	if (key != K_BACKSPACE && key != K_DEL && unichar >= 32 && unichar != 127   // (backspace comes as 127: a key, not a character)
	    && !(unichar < 127 && (isalnum((int)unichar) || unichar == ' ' || unichar == '-' || unichar == '_')))
		Sound_Play(QWL_SND_BACK);   // (å, ?, / ...)
	else CEditBox_Key(&wiz_name, key, unichar);
}

static qbool Setup_Key(int key, wchar unichar)
{
	if (wiz_loading >= 0) return true;   // LOADING up: nothing till it's on
	if (wiz_prompt == PROMPT_LEAVING) {   // the leave prompt: ENTER saves, ESC tries it out
		if (key == K_ENTER || key == KP_ENTER) Setup_Save();
		else if (key == K_ESCAPE) Setup_Out(true);
		return true;
	}
	if (wiz_prompt == PROMPT_SAVEAS) {   // SAVE AS NEW's name: ENTER saves, ESC cancels
		if (key == K_ENTER || key == KP_ENTER) Setup_SaveAs();
		else if (key == K_ESCAPE) { wiz_prompt = PROMPT_NONE; Sound_Play(QWL_SND_BACK); }
		else Wiz_NameKey(key, unichar);
		return true;
	}
	if (wiz_naming >= 0) {   // a name typed in CONFIGS: ENTER keeps it, ESC lets go
		if (key == K_ENTER || key == KP_ENTER) Wiz_NameDone();
		else if (key == K_ESCAPE) wiz_naming = -1;
		else Wiz_NameKey(key, unichar);
		return true;
	}
	if (Glyphs_Key(key, unichar)) return true;
	if (wiz_step == WIZ_VOICE && VoiceLab_Key(key)) return true;
	if (wiz_step == WIZ_MATCH && MatchSet_Key(key)) return true;
	if (wiz_step == WIZ_CONTROLS && Controls_Key(key, unichar)) return true;
	if (WIZ_LOOKS(wiz_step) && Looks_Key(key, unichar)) return true;
	if ((key == K_MWHEELUP || key == K_MWHEELDOWN) && wiz_step == WIZ_CONFIGS
	    && (Setup_In(wiz_hlist[0]) || Setup_In(wiz_hlist[1]))) {   // CONFIGS's columns scroll
		UI_ScrollBy(&wiz_hscroll[Setup_In(wiz_hlist[1])], key == K_MWHEELUP ? -64 : 64);
		return true;
	}
	return Player_Key(key, unichar);
}

static void Setup_Persist(qwl_persist_t *p)
{
	PERSIST(p, wiz_step);
	PERSIST(p, wiz_from);
	PERSIST(p, wiz_found);
	PERSIST(p, wiz_live);
	Player_Persist(p);
	Glyphs_Persist(p);
	Controls_Persist(p);
	Looks_Persist(p);
	MatchSet_Persist(p);
}

// The tabs, in the top bar.
static const char *Setup_TabLabel(int i)
{
	return i >= 0 && i < WIZ_STEPS ? wiz_tab[i] : NULL;
}

static int Setup_TabNow(void)
{
	return wiz_step;
}

static const qwl_navtabs_t setup_topnav = { .label = Setup_TabLabel, .count = WIZ_STEPS, .selected = Setup_TabNow, .pick = Setup_Step };

// A tab's own tabs, on the sub-bar (as SETTINGS' groups are): CONTROLS' today.
static const char *Setup_SubLabel(int i)
{
	return wiz_step == WIZ_CONTROLS ? Controls_TabLabel(i) : NULL;
}

static int Setup_SubNow(void)
{
	return wiz_step == WIZ_CONTROLS ? Controls_TabNow() : 0;
}

static void Setup_Sub(int i)
{
	if (wiz_loading >= 0 || wiz_prompt != PROMPT_NONE || Glyphs_IsOpen()) return;   // something over the page: it has the say
	if (wiz_step == WIZ_CONTROLS) Controls_Tab(i);
}

static const qwl_navtabs_t setup_subnav = { .label = Setup_SubLabel, .count = 8, .selected = Setup_SubNow, .pick = Setup_Sub };

static void Setup_Prefetch(void)
{
	Player_Prefetch();
}

const qwl_page_t page_setup = { .draw = Draw_Setup, .enter = Setup_Enter, .click = Setup_Click, .key = Setup_Key, .mouse = Setup_Mouse,
                                .prefetch = Setup_Prefetch, .persist = Setup_Persist, .overlay = Setup_Overlay,
                                .topnav = &setup_topnav, .subnav = &setup_subnav, .back = Setup_Back, .leave = Setup_Leave,
                                .open = Setup_OpenAt };

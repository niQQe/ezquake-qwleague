/*
QWLeague screen — SET UP YOUR QUAKE, QWLeague style: a player's own setup,
the settings that matter, under tabs in the top bar (PLAYER, CONTROLS, VIEW,
WORLD, EFFECTS, and CONFIGS; a place stepped into, like a profile). Opened
from SETTINGS' first card.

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

PLAYER: three cards side by side, alike: YOU, TEAMMATES, ENEMIES, each the
game's own player (qwl_model3d.c's .mdl, dressed as the game dresses one) on
a stage, dragged to turn, its controls under it. YOU: as others see you, in
your colours, with your name and team tag (the `name` and `team` settings:
servers outside QWLeague; QWLeague's matches set both for you), built in the
glyph picker from your own charset (qwl_page_setup_glyphs.c). TEAMMATES and
ENEMIES: how you see the others, under three tabs, each switched on or off
on its own: a skin, a tint, forced colours.
*/

#include "qwl_page_setup.h"
#include "qwl_config.h"
#include "qwl_host.h"

#define WIZ_COLOURS 17   // the player colours, as `color` takes them: 0-16 (14 and 15 the bright rows, 16 black)
#define WIZ_PLAYER  "progs/player.mdl"   // the game's own player, from the player's paks: how a match shows them
#define WIZ_SKINS   48   // the skins listed on a card's SKIN tab at most

enum { SIDE_SKIN, SIDE_TINT, SIDE_COLOURS, SIDE_TABS };   // a card's tabs, in the order they matter
#define WIZ_ME 2   // YOU's card, after the teammates' (0) and enemies' (1), where all three are indexed

// PLAYER's cards, all three alike: a title and a line under it, a stage with
// the player on it, the controls under the stage, as tall on each so the
// players stand in a line.
#define WHO_TOP   40    // the labels over the cards
#define WHO_GAP   20    // between the cards
#define WHO_PAD   20    // a card's edge to what's in it
#define WHO_HEAD  46    // its title and line
#define WHO_CTL   212   // its controls, under the stage
#define WHO_TABS  32    // TEAMMATES' and ENEMIES' tabs...
#define WHO_ROW   34    // ...and the open one's switch
#define WHO_FULLBRIGHT 230   // FULLBRIGHT SKINS, over the enemies' card's end

enum {
	HIT_WSAVE = QWL_HITS_SETUP, HIT_WSAVEAS,
	HIT_WPBACKDROP, HIT_WPSAVE, HIT_WPOTHER,   // the prompt: over the page, SAVE / SAVE AS NEW, TRY IT OUT IN GAME / CANCEL
	HIT_WHLOAD0, HIT_WHLOAD_LAST = HIT_WHLOAD0 + QWL_CFG_LIST - 1,   // CONFIGS: an entry's LOAD...
	HIT_WHNAME0, HIT_WHNAME_LAST = HIT_WHNAME0 + QWL_CFG_CONFIGS - 1,   // ...RENAME (a config: listed first, so within these)
	HIT_WHFIELD, HIT_WHOK,                                           // ...the name typed, and OK
	HIT_WNAME, HIT_WTEAM,
	HIT_WTOP0, HIT_WTOP_LAST = HIT_WTOP0 + WIZ_COLOURS - 1,   // your colours
	HIT_WBOT0, HIT_WBOT_LAST = HIT_WBOT0 + WIZ_COLOURS - 1,
	// the cards (wiz_sides), teammates' then enemies' in each range:
	HIT_WSTAB0, HIT_WSTAB_LAST = HIT_WSTAB0 + 2 * SIDE_TABS - 1,     // their tabs
	HIT_WSON0, HIT_WSON_LAST = HIT_WSON0 + 1,                        // the open tab's on / off
	HIT_WFIG0, HIT_WFIG_LAST = HIT_WFIG0 + WIZ_ME,                   // the player, dragged to turn (and YOU's)
	HIT_WSV0, HIT_WSV_LAST = HIT_WSV0 + 1,                           // the tint's colour square...
	HIT_WHUE0, HIT_WHUE_LAST = HIT_WHUE0 + 1,                        // ...and hue bar
	HIT_WMODE0, HIT_WMODE_LAST = HIT_WMODE0 + 2,                     // the tint's way (both cards': one setting)
	HIT_WSKIN0, HIT_WSKIN_LAST = HIT_WSKIN0 + 2 * WIZ_SKINS - 1,     // the skins...
	HIT_WARROW0, HIT_WARROW_LAST = HIT_WARROW0 + 3,                  // ...the one before, the one after (by the player)
	HIT_WSTOP0, HIT_WSTOP_LAST = HIT_WSTOP0 + 2 * WIZ_COLOURS - 1,   // forced shirts...
	HIT_WSBOT0, HIT_WSBOT_LAST = HIT_WSBOT0 + 2 * WIZ_COLOURS - 1,   // ...and pants
	HIT_WFULLBRIGHT                                                  // fullbright skins, both cards'
};
typedef char wiz_hits_fit[(int)HIT_WFULLBRIGHT < (int)QWL_HITS_CONTROLS ? 1 : -1];   // its ids stay under CONTROLS' (qwl_page_setup.h)

enum { WIZ_WHO, WIZ_CONTROLS, WIZ_VIEW, WIZ_WORLD, WIZ_EFFECTS, WIZ_CONFIGS, WIZ_STEPS };   // VIEW..EFFECTS: qwl_page_setup_looks.c's, in that order
#define WIZ_LOOKS(s) ((s) >= WIZ_VIEW && (s) <= WIZ_EFFECTS)
enum { PROMPT_NONE, PROMPT_LEAVING, PROMPT_SAVEAS };   // the prompt: leaving with changes; SAVE AS NEW's name

static const char *const wiz_tab[WIZ_STEPS] = { "PLAYER", "CONTROLS", "VIEW", "WORLD", "EFFECTS", "CONFIGS" };
static const char *const wiz_sub[WIZ_STEPS] = {
	"Your name and team, your colours, and how you see teammates and enemies.",
	NULL,   // CONTROLS: none (its sub-bar heads it)
	"Your weapon, your field of view and your crosshair.",
	"Textures, flat colours, the sky and liquids, and how bright it all is.",
	"Explosions, trails, glows and the screen's flashes.",
	"Your config, the others in your configs folder, and every setup you saved over. LOAD puts one on.",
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

// The cards: a tint (r_*skincolor, "R G B", "" none), a skin (*skin, "" their
// own) and forced colours (*topcolor / *bottomcolor, -1 their own). With
// none forced, the player shows an example: teammates in your colours (a team
// wears one), enemies in `example`'s; switched on, a card starts from its
// example and `hue` (placeholders: the league's to decide).
typedef struct {
	const char *title, *tint, *skin, *top, *bottom;
	int example;
	float hue;
} wiz_side_t;
static const wiz_side_t wiz_sides[2] = {
	{ "TEAMMATES", "r_teamskincolor", "teamskin", "teamtopcolor", "teambottomcolor", -1, 0.33f },
	{ "ENEMIES", "r_enemyskincolor", "enemyskin", "enemytopcolor", "enemybottomcolor", 4, 0.0f },
};
static const char *const side_tab[SIDE_TABS] = { "SKIN", "TINT", "COLOURS" };
static const char *const side_switch[SIDE_TABS] = { "ONE SKIN FOR ALL", "TINT THEM", "FORCE THEIR COLOURS" };
static const char *const side_off[2][SIDE_TABS] = {
	{ "Off: each teammate in the skin they picked.", "Off: teammates in their skins' own colours.", "Off: each teammate in the colours they picked: your team's, mostly." },
	{ "Off: each enemy in the skin they picked.", "Off: enemies in their skins' own colours.", "Off: each enemy in the colours they picked." },
};
// r_skincolormode: how a tint takes (Skin_ApplyRGBColor)
static const int wiz_mode[3] = { 0, 2, 4 };
static const char *const wiz_mode_name[3] = { "SOLID", "BLEND", "ADD" };
static const char *const wiz_mode_tip[3] = {
	"The whole player in the colour: no skin detail, only the map's light shading them. The easiest to spot.",
	"The colour times the skin turned negative: its dark parts take the colour, its light parts go dark.",
	"The colour added to the skin: its detail stays, the player brighter in the colour, the brightest parts near white.",
};

static int   wiz_step = WIZ_WHO;
static char  wiz_found[WIZ_CVARS][128];   // each of wiz_cvars as the config has it...
static qbool wiz_live = false;            // ...once found (until a save, or a backup put back: Setup_Forget)
static int   wiz_side_tab[2];             // each card's open tab
static float wiz_yaw[WIZ_ME + 1];        // each card's player (WIZ_ME: YOU's), turned by dragging
static float wiz_hsv[2][3];               // each card's tint as picked: hue, saturation, value (0-1)
static qwl_scroll_t wiz_skin_scroll[2];   // each card's skins, scrolled (the wheel over them)
TRANSIENT static qbool wiz_skin_follow[2];   // bring the skin worn into view (picked with the arrows)
TRANSIENT static qwl_rect_t wiz_skin_list[2];   // where the skins were drawn (empty: not)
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
TRANSIENT static char     wiz_skins[WIZ_SKINS][QWL_SKIN_NAME];   // the skins there are (QWL_Host_Skins)...
TRANSIENT static int      wiz_num_skins = -1;                    // ...-1: not read yet
TRANSIENT static int      wiz_drag = -1;  // the card whose player is turning under the pointer (WIZ_ME: YOU's)...
TRANSIENT static int      wiz_pick = -1;  // ...or whose tint is being picked: 2 * card + (0 the square, 1 the hue)
TRANSIENT static qwl_rect_t wiz_sv[2], wiz_hue[2];   // where they were drawn (empty: not)
TRANSIENT static char     wiz_is32_skin[2][QWL_SKIN_NAME];   // the skin each card's COLOURS last asked about...
TRANSIENT static qbool    wiz_is32[2];                        // ...a 32-bit picture (QWL_Host_SkinIs32)

// ---------------------------------------------------------------------------
// settings

static const char *Wiz_Get(const char *name)
{
	cvar_t *v = Cvar_Find(name);
	return v ? v->string : "";
}

static void Wiz_Set(const char *name, const char *value)
{
	cvar_t *v = Cvar_Find(name);
	char buf[128];
	if (!v || !strcmp(v->string, value)) return;
	strlcpy(buf, value, sizeof(buf));
	Cvar_Set(v, buf);
}

// A card's colour forced (-1: their own); unforced, the colour its example
// player wears.
static int Wiz_SideColour(int s, qbool bottom, qbool *forced)
{
	const wiz_side_t *d = &wiz_sides[s];
	int c = atoi(Wiz_Get(bottom ? d->bottom : d->top));
	if (forced) *forced = c >= 0;
	if (c >= 0) return c;
	return d->example >= 0 ? d->example : atoi(Wiz_Get(bottom ? "bottomcolor" : "topcolor"));
}

// A card's tint as "R G B" read into rgb; false: none.
static qbool Wiz_SideTint(int s, byte *rgb)
{
	rgb[0] = rgb[1] = rgb[2] = 0;
	return Setup_ParseRGB(Wiz_Get(wiz_sides[s].tint), rgb) > 0;
}

int Setup_ParseRGB(const char *s, byte *rgb)
{
	float f[3];
	int n = QWL_ParseFloats(s, f, 3), k;
	for (k = 0; k < n; k++) rgb[k] = (byte)bound(0.0f, f[k], 255.0f);   // (finite: QWL_ParseFloats's)
	return n;
}

static qbool Wiz_SideOn(int s, int t)
{
	byte rgb[3];
	qbool forced;
	if (t == SIDE_TINT) return Wiz_SideTint(s, rgb);
	if (t == SIDE_SKIN) return Wiz_Get(wiz_sides[s].skin)[0] != 0;
	Wiz_SideColour(s, false, &forced);
	return forced;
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

static color_t Wiz_HSVColour(float h, float s, float v)
{
	float hsv[3] = { h, s, v };
	byte rgb[3];
	Setup_HSVToRGB(hsv, rgb);
	return RGBA_TO_COLOR(rgb[0], rgb[1], rgb[2], 255);
}

// A card's tint, as picked (wiz_hsv), into its setting.
static void Wiz_TintApply(int s)
{
	byte rgb[3];
	Setup_HSVToRGB(wiz_hsv[s], rgb);
	Wiz_Set(wiz_sides[s].tint, va("%d %d %d", rgb[0], rgb[1], rgb[2]));
}

// A card's tab t switched on (from its example: a tint in its hue, the first
// skin, colours as its example wears) or off (their own).
static void Wiz_SideSwitch(int s, int t, qbool on)
{
	const wiz_side_t *d = &wiz_sides[s];
	if (t == SIDE_TINT) {
		if (on) Wiz_TintApply(s);
		else Wiz_Set(d->tint, "");
	}
	else if (t == SIDE_SKIN) {
		if (!on) Wiz_Set(d->skin, "");
		else if (wiz_num_skins > 0) Wiz_Set(d->skin, wiz_skins[0]);
	}
	else if (!on) {
		Wiz_Set(d->top, "-1");
		Wiz_Set(d->bottom, "-1");
	}
	else {
		int top = Wiz_SideColour(s, false, NULL), bottom = Wiz_SideColour(s, true, NULL);
		Wiz_Set(d->top, va("%d", top));
		Wiz_Set(d->bottom, va("%d", bottom));
	}
}

// The cards' tints as set (else each its own hue, full), and the skins there are.
static void Wiz_SidesLoad(void)
{
	int s;
	for (s = 0; s < 2; s++) {
		byte rgb[3];
		if (Wiz_SideTint(s, rgb)) Setup_RGBToHSV(rgb, wiz_hsv[s]);
		else {
			wiz_hsv[s][0] = wiz_sides[s].hue;
			wiz_hsv[s][1] = wiz_hsv[s][2] = 1;
		}
	}
	wiz_num_skins = QWL_Host_Skins(wiz_skins, WIZ_SKINS);
}

// A player colour as the scoreboard shows it (Sbar_ColorForMap: 16 is the
// palette's first, black).
static color_t Wiz_ColourRGB(int c)
{
	const byte *p = host_basepal + 3 * (c == 16 ? 0 : 16 * bound(0, c, 15) + 8);
	return RGBA_TO_COLOR(p[0], p[1], p[2], 255);
}

// ---------------------------------------------------------------------------
// in and out

void Setup_Open(void)
{
	Page_Go(TAB_SETUP);
}


// What's set now taken for what the config has (on the way in the first
// time, after a save).
static void Setup_Found(void)
{
	int i;
	for (i = 0; i < WIZ_CVARS; i++) strlcpy(wiz_found[i], Wiz_Get(wiz_cvars[i]), sizeof(wiz_found[i]));
	Controls_Snapshot();
	wiz_loaded[0] = '\0';
	wiz_live = true;
}

// How many of its settings and binds differ from the config's: changed, not saved.
static int Setup_Changes(void)
{
	int i, n = 0;
	if (!wiz_live) return 0;
	for (i = 0; i < WIZ_CVARS; i++) n += strcmp(Wiz_Get(wiz_cvars[i]), wiz_found[i]) != 0;
	return n + Controls_Changes() + (wiz_loaded[0] != 0);   // a config loaded: all of it (the HUD too) a change
}

static void Setup_Enter(void)
{
	int i;
	// what the config has, found the first time in; tried out and back again,
	// the changes not saved are still changes
	if (!wiz_live) Setup_Found();
	Looks_Enter();
	UI_PreloadModel(WIZ_PLAYER);
	wiz_unsaved = false;
	wiz_prompt = PROMPT_NONE;
	memset(wiz_yaw, 0, sizeof(wiz_yaw));
	Wiz_SidesLoad();
	for (i = 0; i < 2; i++) {   // each card open on what's set: its first tab switched on, else SKIN
		int t;
		for (t = 0; t < SIDE_TABS && !Wiz_SideOn(i, t); t++) {}
		wiz_side_tab[i] = t < SIDE_TABS ? t : SIDE_SKIN;
		UI_ScrollReset(&wiz_skin_scroll[i]);
		wiz_skin_follow[i] = true;   // the skin worn in view
	}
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

// Out to SETTINGS' cards; to_game (TRY IT OUT IN GAME): in a game (not the
// preview's own), on into it.
static void Setup_Out(qbool to_game)
{
	qbool ingame = cls.state >= ca_connected && !QWL_Host_PreviewMapName();
	wiz_prompt = PROMPT_NONE;
	Sound_Play(QWL_SND_BACK);
	Page_Go(TAB_SETTINGS);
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
	Wiz_Set("in_raw", "1");   // always, never asked: nobody plays without it now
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
	if (leaving) Page_Go(TAB_SETTINGS);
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
	Wiz_Set("in_raw", "1");   // as SAVE does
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
	wiz_nhist = -1;   // CONFIGS read fresh each time it's opened
	wiz_naming = -1;
	wiz_hnote[0] = '\0';
	Sound_Play(QWL_SND_TICK);
}

// ---------------------------------------------------------------------------
// drawing

static void Draw_Label(float x, float y, const char *str)
{
	qwl_text_t t = TLabel(9, COL_FG_2);
	t.track = 0.2f;
	UI_TextAt(x, y, t, str);
}

// A row of the player colours, the one picked ringed.
static void Draw_Colours(float x, float y, float w, int id0, int sel)
{
	float gap = 5, s = min(34.0f, (w - gap * (WIZ_COLOURS - 1)) / WIZ_COLOURS);
	int i;
	for (i = 0; i < WIZ_COLOURS; i++) {
		qwl_rect_t r = Rect(x + i * (s + gap), y, s, s);
		if (i == sel) UI_NineSlice(RInset(r, -3), 8, "rim-accent", 1.0f);
		else if (UI_Hover() == id0 + i) UI_NineSlice(RInset(r, -2), 8, "rr-white", 0.25f);
		UI_Card(r, Wiz_ColourRGB(i));
		UI_Region(id0 + i, r);
	}
}

// A player's row on the scoreboard, in the game's columns: a box of their
// shirt colour over their pants colour, then the team (4 shown, as there),
// then the name, both in the player's own charset; SCOREBOARD at its end.
static void Draw_ScoreRow(qwl_rect_t row, int top, int bottom, const char *team, const char *name)
{
	const float g = 12;   // a glyph's cell
	qwl_rect_t box = Rect(row.x + 8, row.y + (row.h - 24) / 2, 40, 24);
	float team_x = box.x + box.w + 12, name_x = team_x + 4 * g + 12;
	UI_Box(row, COL_ROW_HOT);
	UI_Fill(Rect(box.x, box.y, box.w, box.h / 2), Wiz_ColourRGB(top));
	UI_Fill(Rect(box.x, box.y + box.h / 2, box.w, box.h / 2), Wiz_ColourRGB(bottom));
	UI_QuakeText(team_x, row.y + (row.h - g) / 2, g, 4 * g, team);
	UI_QuakeText(name_x, row.y + (row.h - g) / 2, g, row.x + row.w - 96 - name_x, name);
	UI_TextBox(Rect(row.x, row.y, row.w - 12, row.h), TLabel(8, COL_FG_DIM), HA_RIGHT, VA_MIDDLE, "SCOREBOARD");
}

// A name or tag's box: its glyphs in the player's charset (else `none`, dim),
// EDIT at its end; the whole of it opens the glyph picker.
static void Draw_GlyphBox(qwl_rect_t r, int id, const char *bytes, const char *none)
{
	qwl_text_t t = TLabel(8, COL_FG_DIM);
	t.track = 0.2f;
	UI_NineSlice(r, 10, UI_Hover() == id ? "rr-surface-3" : "rr-surface-2", 1.0f);
	if (bytes[0]) UI_QuakeText(r.x + 14, r.y + (r.h - 16) / 2, 16, r.w - 70, bytes);
	else UI_TextBox(Rect(r.x + 14, r.y, r.w - 70, r.h), TBody(13, COL_FG_DIM), HA_LEFT, VA_MIDDLE, none);
	UI_TextBox(Rect(r.x, r.y, r.w - 14, r.h), t, HA_RIGHT, VA_MIDDLE, "EDIT");
	UI_Region(id, r);
}

// A labelled on / off switch, the whole of r its button.
static void Draw_Switch(qwl_rect_t r, int id, const char *label, qbool on)
{
	qwl_text_t t = TLabel(9, COL_FG_2);
	t.track = 0.2f;
	UI_NineSlice(r, 8, UI_Hover() == id ? "rr-surface-3" : "rr-surface", 1.0f);
	UI_TextBox(Rect(r.x + 14, r.y, 0, r.h), t, HA_LEFT, VA_MIDDLE, label);
	UI_NineSlice(Rect(r.x + r.w - 60, r.y + (r.h - 20) / 2, 48, 20), 10, on ? "rr-accent" : "rr-button-dark-hot", 1.0f);
	UI_Circle(on ? r.x + r.w - 22 : r.x + r.w - 50, r.y + r.h / 2, 7, COL_WHITE);
	UI_Region(id, r);
}

// A player standing (stand1-stand5), in colours top / bottom, its own skin
// (NULL: the game's).
static void Wiz_Stand(qwl_model_pose_t *pose, const char *skin, int top, int bottom)
{
	memset(pose, 0, sizeof(*pose));
	pose->frame = 12 + (float)fmod(UI_AnimTime() * 2.5, 4.0);
	pose->player_skin = skin && skin[0] ? skin : NULL;
	pose->colours = true;
	pose->top = top;
	pose->bottom = bottom;
}

// Card s's player as you'll see them: in the skin, colours and tint it sets.
static void Wiz_SidePose(int s, qwl_model_pose_t *pose)
{
	Wiz_Stand(pose, Wiz_SideOn(s, SIDE_SKIN) ? Wiz_Get(wiz_sides[s].skin) : NULL,
	          Wiz_SideColour(s, false, NULL), Wiz_SideColour(s, true, NULL));
	pose->tint = Wiz_SideTint(s, pose->tint_rgb);
	pose->tint_mode = atoi(Wiz_Get("r_skincolormode"));
}

// Card `card`'s stage in st (0 teammates, 1 enemies, WIZ_ME): a well, lit
// from under in the card's colour (gold you, blue teammates, red enemies),
// its player on it as posed, mirrored in the floor, turned as dragged
// (swaying a little while it isn't). The whole of it is dragged.
static void Draw_Stage(int card, qwl_rect_t st, const qwl_model_pose_t *pose, float alpha)
{
	// the model's picture is fitted to every frame it has, the death throes
	// lying flat too: the one standing is about half as tall as h
	float cx = st.x + st.w / 2, foot = st.y + st.h * 0.87f, h = st.h * 1.75f, stand = h * 0.5f;
	float yaw = wiz_yaw[card];
	color_t light = card == WIZ_ME ? COL_GOLD : card ? COL_TEAM1 : COL_TEAM2;
	if (wiz_drag != card) yaw += 12 * (float)sin(UI_AnimTime() * 0.5);
	UI_Card(st, COL_WELL);
	UI_ClipBegin(st);
	UI_PicTint(Rect(st.x, st.y + st.h * 0.35f, st.w, st.h * 0.65f), "ramp", light, 0.3f);   // the floor lit, fading up the wall
	UI_BlendAdd();
	// the light behind them...
	UI_PicTint(RCentered(Rect(cx, foot - stand * 0.5f, 0, 0), stand * 1.6f, stand * 1.5f), "glow-white", light, 0.32f);
	// ...and the pool they stand in
	UI_PicTint(RCentered(Rect(cx, foot, 0, 0), stand * 1.1f, stand * 0.22f), "glow-white", light, 0.9f);
	UI_BlendNormal();
	UI_ModelReflect(0.6f);
	UI_ModelSample(1);   // three on the page: at the screen's own pixels, so all of them fit the frame's atlas
	// -90 faces you; lit a little in the side's colour
	UI_Model(cx, foot, h, WIZ_PLAYER, -60 + yaw, 6, 1, ColorMix(COL_WHITE, light, 0.3f), 1, pose, alpha);
	UI_ClipEnd();
	UI_Region(HIT_WFIG0 + card, st);
}

// A colour picker: a square of saturation (across) and value (down) in the
// hue picked, the hue bar under it (its regions the caller's).
void Setup_DrawPicker(qwl_rect_t sq, qwl_rect_t hue, const float *hsv)
{
	const int cols = 24, rows = 12, hues = 36;
	float cw = sq.w / cols, ch = sq.h / rows, hw = hue.w / hues;   // each cell a unit into the next (none past the edge): no seam where they round apart
	int i, j;
	for (j = 0; j < rows; j++) {
		for (i = 0; i < cols; i++) {
			UI_Fill(Rect(sq.x + i * cw, sq.y + j * ch, i < cols - 1 ? cw + 1 : cw, j < rows - 1 ? ch + 1 : ch), Wiz_HSVColour(hsv[0], i / (cols - 1.0f), 1 - j / (rows - 1.0f)));
		}
	}
	UI_Circle(sq.x + hsv[1] * sq.w, sq.y + (1 - hsv[2]) * sq.h, 6, COL_WHITE);
	UI_Circle(sq.x + hsv[1] * sq.w, sq.y + (1 - hsv[2]) * sq.h, 4, Wiz_HSVColour(hsv[0], hsv[1], hsv[2]));
	for (i = 0; i < hues; i++) UI_Fill(Rect(hue.x + i * hw, hue.y, i < hues - 1 ? hw + 1 : hw, hue.h), Wiz_HSVColour(i / (float)hues, 1, 1));
	UI_Fill(Rect(hue.x + hsv[0] * hue.w - 1.5f, hue.y - 3, 3, hue.h + 6), COL_WHITE);
}

// The tint's colour picker; dragged (Setup_Mouse).
static void Draw_TintPicker(int s, qwl_rect_t sq, qwl_rect_t hue)
{
	Setup_DrawPicker(sq, hue, wiz_hsv[s]);
	UI_Region(HIT_WSV0 + s, sq);
	UI_Region(HIT_WHUE0 + s, hue);
	wiz_sv[s] = sq;
	wiz_hue[s] = hue;
}

// Card s's skins as chips, row after row in r's width; draw: at its scroll
// (else just laid out). The rows' height, and where the skin worn sits (-1:
// none of these).
static float Wiz_SkinChips(int s, qwl_rect_t r, qbool draw, float *worn_y)
{
	const char *on = Wiz_Get(wiz_sides[s].skin);
	float x = 0, y = 0, h = 26, w;
	int i;
	qwl_text_t tt = TLabel(9, COL_WHITE);
	tt.track = 0.12f;
	if (worn_y) *worn_y = -1;
	for (i = 0; i < wiz_num_skins; i++) {
		qbool picked = !strcasecmp(on, wiz_skins[i]);
		w = UI_TextWidth(tt, UI_Upper(wiz_skins[i])) + 24;
		if (x > 0 && x + w > r.w) {
			x = 0;
			y += h + 6;
		}
		if (picked && worn_y) *worn_y = y;
		if (draw) {
			qwl_rect_t c = Rect(r.x + x, r.y + y - wiz_skin_scroll[s].pos, w, h);
			if (c.y + h > r.y && c.y < r.y + r.h) {   // in sight
				UI_NineSlice(c, 8, picked ? "rr-accent" : UI_Hover() == HIT_WSKIN0 + s * WIZ_SKINS + i ? "rr-surface-3" : "rr-surface", 1.0f);
				UI_TextBox(c, tt, HA_CENTER, VA_MIDDLE, UI_Upper(wiz_skins[i]));
				UI_Region(HIT_WSKIN0 + s * WIZ_SKINS + i, c);
			}
		}
		x += w + 6;
	}
	return wiz_num_skins > 0 ? y + h : 0;
}

// The open tab's controls, under its switch, in r.
static void Draw_SideTab(int s, int t, qwl_rect_t r, float dt)
{
	if (t == SIDE_TINT) {
		qwl_rect_t pick = RCutLeft(&r, r.w * 0.56f, 16), sq = Rect(pick.x, pick.y + 16, pick.w, pick.h - 22 - 16), side = r;
		byte rgb[3];
		int mode = atoi(Wiz_Get("r_skincolormode")), i;
		Draw_Label(pick.x, pick.y, "TINT");
		Draw_TintPicker(s, sq, Rect(pick.x, sq.y + sq.h + 8, pick.w, 12));
		Wiz_SideTint(s, rgb);
		UI_Card(Rect(side.x, side.y, 40, 40), RGBA_TO_COLOR(rgb[0], rgb[1], rgb[2], 255));
		UI_TextAt(side.x + 52, side.y + 14, TBody(12, COL_FG_2), va("%d %d %d", rgb[0], rgb[1], rgb[2]));
		Draw_Label(side.x, side.y + 56, "HOW (BOTH CARDS)");
		for (i = 0; i < 3; i++) {   // side by side: the room under the switch is a card's, no more
			qwl_rect_t c = Rect(side.x + i * (side.w + 6) / 3, side.y + 72, (side.w - 12) / 3, 30);
			qwl_text_t tt = TLabel(9, COL_WHITE);
			tt.track = 0.2f;
			UI_NineSlice(c, 8, mode == wiz_mode[i] ? "rr-accent" : UI_Hover() == HIT_WMODE0 + i ? "rr-surface-3" : "rr-surface", 1.0f);
			UI_TextBox(c, tt, HA_CENTER, VA_MIDDLE, wiz_mode_name[i]);
			UI_Region(HIT_WMODE0 + i, c);
			if (UI_Hover() == HIT_WMODE0 + i) UI_Tooltip(wiz_mode_tip[i]);
		}
	}
	else if (t == SIDE_SKIN) {
		// every skin, row after row, scrolled by the wheel when there are more than fit
		qwl_scroll_t *sc = &wiz_skin_scroll[s];
		qwl_rect_t list = Rect(r.x, r.y + 16, r.w - 12, r.h - 16);   // under its label, room for the scrollbar
		float total, worn;
		if (wiz_num_skins <= 0) {
			UI_Paragraph(r.x, r.y, TBody(12, COL_FG_DIM), r.w, 18, "You have no skins: put some in your qw/skins folder, or use a tint.");
			return;
		}
		Draw_Label(r.x, r.y, "SKIN");
		total = Wiz_SkinChips(s, list, false, &worn);
		sc->max = max(0.0f, total - list.h);
		if (wiz_skin_follow[s] && worn >= 0) {
			if (worn < sc->to) sc->to = worn;
			else if (worn + 26 > sc->to + list.h) sc->to = worn + 26 - list.h;
		}
		wiz_skin_follow[s] = false;
		sc->to = bound(0, sc->to, sc->max);
		UI_ScrollStep(sc, dt);
		wiz_skin_list[s] = list;
		UI_ClipBegin(list);
		UI_HitBounds(list);   // a chip scrolled half out is pressable only where it shows
		Wiz_SkinChips(s, list, true, NULL);
		UI_HitBoundsEnd();
		UI_ClipEnd();
		if (sc->max > 0) {
			float th = list.h * list.h / (list.h + sc->max), ty = list.y + (list.h - th) * sc->pos / sc->max;
			UI_NineSlice(Rect(r.x + r.w - 4, ty, 4, th), 2, "rr-white", 0.18f);
		}
	}
	else {
		Draw_Label(r.x, r.y, "SHIRT");
		Draw_Colours(r.x, r.y + 16, r.w, HIT_WSTOP0 + s * WIZ_COLOURS, Wiz_SideColour(s, false, NULL));
		Draw_Label(r.x, r.y + 46, "PANTS");
		Draw_Colours(r.x, r.y + 62, r.w, HIT_WSBOT0 + s * WIZ_COLOURS, Wiz_SideColour(s, true, NULL));
		Draw_ScoreRow(Rect(r.x, r.y + r.h - 30, r.w, 30), Wiz_SideColour(s, false, NULL), Wiz_SideColour(s, true, NULL),
		              s ? "them" : (Wiz_Get("team")[0] ? Wiz_Get("team") : "team"), s ? "enemy" : "teammate");
	}
}

// A card's frame in r: its box, its title and the line under it. Where its
// stage and controls go, into stage and ctl.
static void Draw_WhoCard(qwl_rect_t r, const char *title, const char *line, qwl_rect_t *stage, qwl_rect_t *ctl)
{
	qwl_rect_t in = RInset(r, WHO_PAD);
	UI_Box(r, COL_ROW);
	UI_TextAt(in.x, in.y, THead(18, COL_WHITE), title);
	UI_TextFit(in.x, in.y + 26, TBody(11, COL_FG_DIM), in.w, line);
	*ctl = Rect(in.x, in.y + in.h - WHO_CTL, in.w, WHO_CTL);
	*stage = Rect(in.x, in.y + WHO_HEAD, in.w, ctl->y - 16 - (in.y + WHO_HEAD));
}

// Card s's tabs, a bar across it: the open one lit, a dot by each switched on.
static void Draw_SideTabs(int s, qwl_rect_t bar)
{
	int i;
	UI_NineSlice(bar, 8, "rr-surface", 1.0f);
	for (i = 0; i < SIDE_TABS; i++) {
		int id = HIT_WSTAB0 + s * SIDE_TABS + i;
		qbool open = i == wiz_side_tab[s];
		qwl_rect_t cell = RCol(bar, SIDE_TABS, 0, i), c = RInset(cell, 3);
		qwl_text_t tt = TLabel(9, open ? COL_WHITE : COL_FG_2);
		tt.track = 0.2f;
		if (open || UI_Hover() == id) UI_NineSlice(c, 6, open ? "rr-surface-3" : "rr-surface-2", 1.0f);
		UI_TextBox(c, tt, HA_CENTER, VA_MIDDLE, side_tab[i]);
		if (Wiz_SideOn(s, i)) UI_Circle(c.x + (c.w + UI_TextWidth(tt, side_tab[i])) / 2 + 9, c.y + c.h / 2, 3, COL_ACCENT);
		UI_Region(id, cell);
	}
}

// What card s changes, said under its title: what's switched on, or that
// they're as they picked.
static void Wiz_SideLine(int s, char *dst, size_t n)
{
	static const char *const said[SIDE_TABS] = { "One skin for all", "Tinted", "Colours forced" };
	int t;
	dst[0] = '\0';
	for (t = 0; t < SIDE_TABS; t++) {
		if (!Wiz_SideOn(s, t)) continue;
		if (dst[0]) strlcat(dst, "  -  ", n);
		strlcat(dst, said[t], n);
	}
	if (!dst[0]) strlcpy(dst, "As each of them picked: their own skin and colours.", n);
}

// Card s (teammates, enemies) in r: its player as you'll see them (with a
// skin forced: its name over them, arrows either side to the skin before /
// after; a .png skin's note under them), then its tabs, the open one's
// switch, and its controls while it's on.
static void Draw_Side(qwl_rect_t r, int s, float alpha, float dt)
{
	const wiz_side_t *d = &wiz_sides[s];
	int t = wiz_side_tab[s];
	qbool on = Wiz_SideOn(s, t);
	qwl_rect_t fig, ctl;
	qwl_model_pose_t pose;
	const char *skin;
	char line[96];

	Wiz_SideLine(s, line, sizeof(line));
	Draw_WhoCard(r, d->title, line, &fig, &ctl);
	Wiz_SidePose(s, &pose);
	Draw_Stage(s, fig, &pose, alpha);
	if (Wiz_SideOn(s, SIDE_SKIN) && wiz_num_skins > 0) {
		qwl_text_t tt = TLabel(10, COL_FG_2);
		tt.track = 0.25f;
		UI_TextBox(Rect(fig.x, fig.y + 10, fig.w, 20), tt, HA_CENTER, VA_MIDDLE, UI_Upper(Wiz_Get(d->skin)));
		if (wiz_num_skins > 1) {
			UI_ChevronButton(HIT_WARROW0 + 2 * s, Rect(fig.x + 8, fig.y + fig.h / 2 - 22, 44, 44), -1);
			UI_ChevronButton(HIT_WARROW0 + 2 * s + 1, Rect(fig.x + fig.w - 52, fig.y + fig.h / 2 - 22, 44, 44), 1);
		}
	}
	skin = Wiz_SideOn(s, SIDE_SKIN) ? Wiz_Get(d->skin) : "base";   // what they wear: the one forced, else the game's own
	if (strcmp(wiz_is32_skin[s], skin)) {   // asked of the disk once per skin, not each frame
		strlcpy(wiz_is32_skin[s], skin, sizeof(wiz_is32_skin[s]));
		wiz_is32[s] = QWL_Host_SkinIs32(skin);
	}
	if (wiz_is32[s] && Wiz_SideOn(s, SIDE_COLOURS)) {   // the colours can't show on the player: say so, or the figure looks broken
		UI_TextBox(Rect(fig.x + 12, fig.y + fig.h - 26, fig.w - 24, 20), TBody(11, COL_FG_DIM), HA_CENTER, VA_MIDDLE,
		           "A .png skin: forced colours show on the scoreboard only.");
	}

	Draw_SideTabs(s, RCutTop(&ctl, WHO_TABS, 10));
	Draw_Switch(RCutTop(&ctl, WHO_ROW, 14), HIT_WSON0 + s, side_switch[t], on);
	if (on) Draw_SideTab(s, t, ctl, dt);
	else UI_Paragraph(ctl.x, ctl.y, TBody(12, COL_FG_DIM), ctl.w, 18, side_off[s][t]);
}

// YOU in r: you as others see you, in your colours and your own skin; your
// name and team tag, your colours, and your row on the scoreboard.
static void Draw_Me(qwl_rect_t r, float alpha)
{
	const float label = 16, name_h = 40, gap = 12, row = 34;   // row: a row of colours at most, the scoreboard's row
	int top = atoi(Wiz_Get("topcolor")), bot = atoi(Wiz_Get("bottomcolor"));
	qwl_rect_t fig, ctl, name, team;
	qwl_model_pose_t pose;
	float y;

	Draw_WhoCard(r, "YOU", "On servers outside QWLeague. League matches set your name and team for you.", &fig, &ctl);
	Wiz_Stand(&pose, Wiz_Get("skin"), top, bot);
	Draw_Stage(WIZ_ME, fig, &pose, alpha);

	name = Rect(ctl.x, ctl.y + label, (ctl.w - gap) * 0.64f, name_h);
	team = Rect(name.x + name.w + gap, name.y, ctl.x + ctl.w - (name.x + name.w + gap), name_h);
	Draw_Label(name.x, ctl.y, "NAME");
	Draw_GlyphBox(name, HIT_WNAME, Wiz_Get("name"), "your name");
	Draw_Label(team.x, ctl.y, "TEAM");
	Draw_GlyphBox(team, HIT_WTEAM, Wiz_Get("team"), "no tag");
	y = name.y + name_h + 16;
	Draw_Label(ctl.x, y, "TOP COLOUR");
	Draw_Colours(ctl.x, y + label, ctl.w, HIT_WTOP0, top);
	y += label + row;
	Draw_Label(ctl.x, y, "BOTTOM COLOUR");
	Draw_Colours(ctl.x, y + label, ctl.w, HIT_WBOT0, bot);
	Draw_ScoreRow(Rect(ctl.x, ctl.y + ctl.h - row, ctl.w, row), top, bot, Wiz_Get("team"), Wiz_Get("name")[0] ? Wiz_Get("name") : "player");
}

// PLAYER: YOU, TEAMMATES, ENEMIES side by side, labelled over them: how
// others see you, how you see the others (fullbright skins there, at its
// end: both cards').
static void Draw_Who(qwl_rect_t r, float dt)
{
	qwl_rect_t cards = Rect(r.x, r.y + WHO_TOP, r.w, r.h - WHO_TOP);
	qwl_rect_t me = RCol(cards, 3, WHO_GAP, 0), team = RCol(cards, 3, WHO_GAP, 1), enemy = RCol(cards, 3, WHO_GAP, 2);
	float e, old;

	if (wiz_num_skins < 0) Wiz_SidesLoad();   // after a live reload

	e = HeaderIn(3, 0.05f, 0.5f); old = PushAlpha(e);
	Draw_Label(me.x, r.y + 10, "HOW OTHERS SEE YOU");
	Draw_Me(me, e);
	PopAlpha(old);

	e = HeaderIn(4, 0.05f, 0.5f); old = PushAlpha(e);
	Draw_Label(team.x, r.y + 10, "HOW YOU SEE THE OTHERS");
	Draw_Switch(Rect(enemy.x + enemy.w - WHO_FULLBRIGHT, r.y, WHO_FULLBRIGHT, WHO_TOP - 10), HIT_WFULLBRIGHT, "FULLBRIGHT SKINS",
	            atof(Wiz_Get("r_fullbrightSkins")) > 0);
	Draw_Side(team, 0, e, dt);
	Draw_Side(enemy, 1, e, dt);
	PopAlpha(old);
}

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
	Draw_SaveRow();
	Glyphs_Draw(dt);
	Draw_Loading();
	if (wiz_prompt == PROMPT_LEAVING) Draw_Prompt();
	else if (wiz_prompt == PROMPT_SAVEAS) Draw_SaveAs();
}

static void Draw_Setup(float dt)
{
	float m = PageMargin(), e, old, y = wiz_step == WIZ_CONTROLS ? SUBNAV_BOTTOM + 22 : BAR_H + 34;   // under the sub-bar, when the tab has one
	qwl_rect_t body;

	// where PLAYER's pointer-driven parts are: drawn again below if that step's up
	// (else, on another step, a press where they were would still drag them)
	memset(wiz_sv, 0, sizeof(wiz_sv));
	memset(wiz_hue, 0, sizeof(wiz_hue));
	memset(wiz_skin_list, 0, sizeof(wiz_skin_list));

	// the tab: what it's for (its name's on the tab bar already; one with a
	// sub-bar has the page all its own)
	if (wiz_sub[wiz_step]) {
		e = HeaderIn(0, 0, 0.5f); old = PushAlpha(e);
		UI_TextAt(m, y, TBody(14, COL_FG_2), wiz_sub[wiz_step]);
		PopAlpha(old);
		y += 40;
	}

	body = Rect(m, y, CW - 2 * m, PAGE_BOTTOM - 22 - y);
	if (wiz_step == WIZ_WHO) Draw_Who(body, dt);
	else if (wiz_step == WIZ_CONTROLS) Controls_Draw(body, dt);
	else if (wiz_step == WIZ_CONFIGS) Draw_Configs(body, dt);
	else Looks_Draw(body, wiz_step - WIZ_VIEW, dt);

}

// ---------------------------------------------------------------------------
// the page

static qbool Wiz_In(qwl_rect_t r)
{
	return r.w > 0 && qwl_ui.mx >= r.x && qwl_ui.mx <= r.x + r.w && qwl_ui.my >= r.y && qwl_ui.my <= r.y + r.h;
}

// A tint picked where the pointer is on card s's square or hue bar.
static void Wiz_PickAt(int pick)
{
	int s = pick / 2;
	if (pick & 1) wiz_hsv[s][0] = Clamp01((qwl_ui.mx - wiz_hue[s].x) / wiz_hue[s].w) * 0.999f;
	else {
		wiz_hsv[s][1] = Clamp01((qwl_ui.mx - wiz_sv[s].x) / wiz_sv[s].w);
		wiz_hsv[s][2] = 1 - Clamp01((qwl_ui.my - wiz_sv[s].y) / wiz_sv[s].h);
	}
	Wiz_TintApply(s);
}

// Pressed on a card's player: it turns with the pointer; on its tint's square
// or hue bar: the tint follows the pointer.
static void Setup_Mouse(const mouse_state_t *ms)
{
	int s;
	if (Glyphs_IsOpen() || wiz_prompt != PROMPT_NONE || wiz_loading >= 0) {   // over the page: nothing under it moves
		wiz_drag = wiz_pick = -1;
		return;
	}
	if (wiz_step == WIZ_CONTROLS && Controls_Mouse(ms)) return;
	if (WIZ_LOOKS(wiz_step) && Looks_Mouse(ms)) return;
	if (ms->button_down == 1) {
		for (s = 0; s < 2; s++) {
			if (Wiz_In(wiz_sv[s])) wiz_pick = 2 * s;
			else if (Wiz_In(wiz_hue[s])) wiz_pick = 2 * s + 1;
		}
		// the player itself, not an arrow over it
		if (UI_Hover() >= HIT_WFIG0 && UI_Hover() <= HIT_WFIG_LAST) wiz_drag = UI_Hover() - HIT_WFIG0;
	}
	if (ms->button_up == 1 || !ms->buttons[1]) wiz_drag = wiz_pick = -1;
	if (wiz_drag >= 0) wiz_yaw[wiz_drag] += (float)(ms->x - ms->x_old) * 0.45f;
	if (wiz_pick >= 0 && wiz_sv[wiz_pick / 2].w > 0) Wiz_PickAt(wiz_pick);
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
	if (wiz_step == WIZ_CONTROLS && Controls_Click(id)) return true;
	if (WIZ_LOOKS(wiz_step) && Looks_Click(id)) return true;
	if (wiz_naming >= 0 && id != HIT_WHFIELD && id != HIT_WHOK) wiz_naming = -1;   // a name half typed: let go
	if (id == HIT_WNAME) Glyphs_Open(GLYPHS_NAME, Wiz_Get("name"));
	else if (id == HIT_WTEAM) Glyphs_Open(GLYPHS_TEAM, Wiz_Get("team"));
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
	else if (id >= HIT_WTOP0 && id <= HIT_WTOP_LAST) { Wiz_Set("topcolor", va("%d", id - HIT_WTOP0)); Sound_Play(QWL_SND_TICK); }
	else if (id >= HIT_WBOT0 && id <= HIT_WBOT_LAST) { Wiz_Set("bottomcolor", va("%d", id - HIT_WBOT0)); Sound_Play(QWL_SND_TICK); }
	else if (id >= HIT_WSTAB0 && id <= HIT_WSTAB_LAST) {
		wiz_side_tab[(id - HIT_WSTAB0) / SIDE_TABS] = (id - HIT_WSTAB0) % SIDE_TABS;
		Sound_Play(QWL_SND_TICK);
	}
	else if (id >= HIT_WSON0 && id <= HIT_WSON_LAST) {
		int s = id - HIT_WSON0;
		Wiz_SideSwitch(s, wiz_side_tab[s], !Wiz_SideOn(s, wiz_side_tab[s]));
		Sound_Play(QWL_SND_TICK);
	}
	else if ((id >= HIT_WFIG0 && id <= HIT_WFIG_LAST) || (id >= HIT_WSV0 && id <= HIT_WHUE_LAST)) { /* dragged: Setup_Mouse */ }
	else if (id >= HIT_WMODE0 && id <= HIT_WMODE_LAST) {
		Wiz_Set("r_skincolormode", va("%d", wiz_mode[id - HIT_WMODE0]));
		Sound_Play(QWL_SND_TICK);
	}
	else if (id >= HIT_WSKIN0 && id <= HIT_WSKIN_LAST) {
		int s = (id - HIT_WSKIN0) / WIZ_SKINS, i = (id - HIT_WSKIN0) % WIZ_SKINS;
		if (i < wiz_num_skins) Wiz_Set(wiz_sides[s].skin, wiz_skins[i]);
		Sound_Play(QWL_SND_TICK);
	}
	else if (id >= HIT_WARROW0 && id <= HIT_WARROW_LAST) {   // the skin before / after the one worn
		int s = (id - HIT_WARROW0) / 2, dir = (id - HIT_WARROW0) % 2 ? 1 : -1, cur = 0, i;
		const char *on = Wiz_Get(wiz_sides[s].skin);
		for (i = 0; i < wiz_num_skins; i++) if (!strcasecmp(on, wiz_skins[i])) cur = i;
		if (wiz_num_skins > 0) Wiz_Set(wiz_sides[s].skin, wiz_skins[(cur + dir + wiz_num_skins) % wiz_num_skins]);
		wiz_skin_follow[s] = true;
		Sound_Play(QWL_SND_TICK);
	}
	else if (id >= HIT_WSTOP0 && id <= HIT_WSTOP_LAST) {
		Wiz_Set(wiz_sides[(id - HIT_WSTOP0) / WIZ_COLOURS].top, va("%d", (id - HIT_WSTOP0) % WIZ_COLOURS));
		Sound_Play(QWL_SND_TICK);
	}
	else if (id >= HIT_WSBOT0 && id <= HIT_WSBOT_LAST) {
		Wiz_Set(wiz_sides[(id - HIT_WSBOT0) / WIZ_COLOURS].bottom, va("%d", (id - HIT_WSBOT0) % WIZ_COLOURS));
		Sound_Play(QWL_SND_TICK);
	}
	else if (id == HIT_WFULLBRIGHT) {
		Wiz_Set("r_fullbrightSkins", atof(Wiz_Get("r_fullbrightSkins")) > 0 ? "0" : "1");
		Sound_Play(QWL_SND_TICK);
	}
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
	if (wiz_step == WIZ_CONTROLS && Controls_Key(key, unichar)) return true;
	if (WIZ_LOOKS(wiz_step) && Looks_Key(key, unichar)) return true;
	if ((key == K_MWHEELUP || key == K_MWHEELDOWN) && wiz_step == WIZ_CONFIGS && (Wiz_In(wiz_hlist[0]) || Wiz_In(wiz_hlist[1]))) {   // CONFIGS's columns scroll
		UI_ScrollBy(&wiz_hscroll[Wiz_In(wiz_hlist[1])], key == K_MWHEELUP ? -64 : 64);
		return true;
	}
	if (key == K_MWHEELUP || key == K_MWHEELDOWN) {   // over a card's skins: they scroll
		int s;
		for (s = 0; s < 2; s++) {
			if (Wiz_In(wiz_skin_list[s])) {
				UI_ScrollBy(&wiz_skin_scroll[s], key == K_MWHEELUP ? -64 : 64);
				return true;
			}
		}
	}
	return false;
}

static void Setup_Persist(qwl_persist_t *p)
{
	PERSIST(p, wiz_step);
	PERSIST(p, wiz_found);
	PERSIST(p, wiz_live);
	PERSIST(p, wiz_side_tab);
	PERSIST(p, wiz_yaw);
	PERSIST(p, wiz_hsv);
	PERSIST(p, wiz_skin_scroll);
	Glyphs_Persist(p);
	Controls_Persist(p);
	Looks_Persist(p);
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
	UI_PreloadModel(WIZ_PLAYER);
}

const qwl_page_t page_setup = { .draw = Draw_Setup, .enter = Setup_Enter, .click = Setup_Click, .key = Setup_Key, .mouse = Setup_Mouse,
                                .prefetch = Setup_Prefetch, .persist = Setup_Persist, .overlay = Setup_Overlay,
                                .topnav = &setup_topnav, .subnav = &setup_subnav, .back = Setup_Back, .leave = Setup_Leave };

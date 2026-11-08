/*
QWLeague screen — SET UP MY QUAKE: a wizard through a player's own setup, in
four steps (player, controls, how the game looks, HUD and crosshair),
each a preset to pick and a few things to tune. Opened from SETTINGS.

What it changes applies as it's picked. Leaving it (back, ESC, the cog) puts
every setting it touches back as it found them; SAVE on the last step keeps
them (cfg_save), the config.cfg there before backed up first (qwl_config.h;
SETTINGS puts a backup back). The steps are its tabs in the top bar: a place
stepped into, like a profile.

PLAYER: your name (the account's in-game name) and team tag, built in
the glyph picker from your own charset (qwl_page_setup_glyphs.c), your
colours, and how you see the others: a card for teammates and one for
enemies, the website's clan skins side by side, each the game's own player
(qwl_model3d.c's .mdl, dressed as the game dresses one) under three tabs, each
switched on or off on its own: a skin, a tint, forced colours.
*/

#include "qwl_page_setup.h"
#include "qwl_config.h"
#include "qwl_host.h"

#define WIZ_COLOURS 17   // the player colours, as `color` takes them: 0-16 (14 and 15 the bright rows, 16 black)
#define WIZ_PLAYER  "progs/player.mdl"   // the game's own player, from the player's paks: how a match shows them
#define WIZ_SKINS   48   // the skins listed on a card's SKIN tab at most

enum { SIDE_SKIN, SIDE_TINT, SIDE_COLOURS, SIDE_TABS };   // a card's tabs, in the order they matter

enum {
	HIT_WNEXT = QWL_HITS_SETUP, HIT_WPREV,
	HIT_WNAME, HIT_WTEAM,
	HIT_WTOP0, HIT_WTOP_LAST = HIT_WTOP0 + WIZ_COLOURS - 1,   // your colours
	HIT_WBOT0, HIT_WBOT_LAST = HIT_WBOT0 + WIZ_COLOURS - 1,
	// the cards (wiz_sides), teammates' then enemies' in each range:
	HIT_WSTAB0, HIT_WSTAB_LAST = HIT_WSTAB0 + 2 * SIDE_TABS - 1,     // their tabs
	HIT_WSON0, HIT_WSON_LAST = HIT_WSON0 + 1,                        // the open tab's on / off
	HIT_WFIG0, HIT_WFIG_LAST = HIT_WFIG0 + 1,                        // the player, dragged to turn
	HIT_WSV0, HIT_WSV_LAST = HIT_WSV0 + 1,                           // the tint's colour square...
	HIT_WHUE0, HIT_WHUE_LAST = HIT_WHUE0 + 1,                        // ...and hue bar
	HIT_WMODE0, HIT_WMODE_LAST = HIT_WMODE0 + 2,                     // the tint's way (both cards': one setting)
	HIT_WSKIN0, HIT_WSKIN_LAST = HIT_WSKIN0 + 2 * WIZ_SKINS - 1,     // the skins...
	HIT_WARROW0, HIT_WARROW_LAST = HIT_WARROW0 + 3,                  // ...the one before, the one after (by the player)
	HIT_WSTOP0, HIT_WSTOP_LAST = HIT_WSTOP0 + 2 * WIZ_COLOURS - 1,   // forced shirts...
	HIT_WSBOT0, HIT_WSBOT_LAST = HIT_WSBOT0 + 2 * WIZ_COLOURS - 1,   // ...and pants
	HIT_WFULLBRIGHT                                                  // fullbright skins, both cards'
};

enum { WIZ_WHO, WIZ_CONTROLS, WIZ_LOOK, WIZ_HUD, WIZ_STEPS };

static const char *const wiz_tab[WIZ_STEPS] = { "1  PLAYER", "2  CONTROLS", "3  HOW IT LOOKS", "4  HUD & CROSSHAIR" };
static const char *const wiz_title[WIZ_STEPS] = { "PLAYER", "CONTROLS", "HOW IT LOOKS", "HUD & CROSSHAIR" };
static const char *const wiz_sub[WIZ_STEPS] = {
	"Your name and team, your colours, and how you see teammates and enemies.",
	"Movement, weapons and the binds you'll want, and how fast your mouse turns you.",
	"How the game looks: a preset to start from, then field of view, brightness and effects.",
	"What's on your screen while you play: the HUD, its size and font, and your crosshair.",
};

// Every setting the wizard may change: what it found them at goes back when
// it's left without saving. A step's settings are added here with the step.
static const char *const wiz_cvars[] = {
	"name", "team", "topcolor", "bottomcolor",
	"r_teamskincolor", "r_enemyskincolor", "r_skincolormode", "teamskin", "enemyskin",
	"teamtopcolor", "teambottomcolor", "enemytopcolor", "enemybottomcolor", "r_fullbrightSkins",
	"sensitivity", "m_pitch", "cl_weaponhide", "cl_weaponhide_axe", "in_raw",   // CONTROLS (its binds: Controls_Snapshot)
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
static char  wiz_found[WIZ_CVARS][128];   // each of wiz_cvars as the wizard found it...
static qbool wiz_live = false;            // ...while it's open (entered, not left)
static int   wiz_side_tab[2];             // each card's open tab
static float wiz_side_yaw[2];             // each card's player, turned by dragging
static float wiz_hsv[2][3];               // each card's tint as picked: hue, saturation, value (0-1)
static qwl_scroll_t wiz_skin_scroll[2];   // each card's skins, scrolled (the wheel over them)
TRANSIENT static qbool wiz_skin_follow[2];   // bring the skin worn into view (picked with the arrows)
TRANSIENT static qwl_rect_t wiz_skin_list[2];   // where the skins were drawn (empty: not)
TRANSIENT static qbool    wiz_unsaved = false;   // SAVE couldn't back config.cfg up, so didn't write it
TRANSIENT static char     wiz_skins[WIZ_SKINS][QWL_SKIN_NAME];   // the skins there are (QWL_Host_Skins)...
TRANSIENT static int      wiz_num_skins = -1;                    // ...-1: not read yet
TRANSIENT static int      wiz_drag = -1;  // the card whose player is turning under the pointer...
TRANSIENT static int      wiz_pick = -1;  // ...or whose tint is being picked: 2 * card + (0 the square, 1 the hue)
TRANSIENT static qwl_rect_t wiz_fig[2], wiz_sv[2], wiz_hue[2];   // where they were drawn (empty: not)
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
	int c[3] = { 0, 0, 0 }, k;
	const char *v = Wiz_Get(wiz_sides[s].tint);
	if (!v[0] || sscanf(v, "%d %d %d", &c[0], &c[1], &c[2]) < 1) return false;
	for (k = 0; k < 3; k++) rgb[k] = (byte)bound(0, c[k], 255);
	return true;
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

// Your name as servers show it: the account's in-game name, else its username.
static const char *Wiz_MyName(void)
{
	static qwl_me_t me;
	me = QWL_API_Me();
	return me.nick[0] ? me.nick : me.username[0] ? me.username : "player";
}

// ---------------------------------------------------------------------------
// in and out

void Setup_Open(void)
{
	Page_Go(TAB_SETUP);
}

void Setup_Keep(const char *cvar)
{
	int i;
	for (i = 0; i < WIZ_CVARS; i++) {
		if (!strcmp(wiz_cvars[i], cvar)) strlcpy(wiz_found[i], Wiz_Get(cvar), sizeof(wiz_found[i]));
	}
}

static void Setup_Enter(void)
{
	int i;
	// left last time another way than back or SAVE (the logo, a tab, a match
	// coming up): that's leaving without saving too, so what it changed goes
	// back first, then it starts over from what's set
	if (wiz_live) {
		for (i = 0; i < WIZ_CVARS; i++) Wiz_Set(wiz_cvars[i], wiz_found[i]);
		Controls_Restore();
	}
	for (i = 0; i < WIZ_CVARS; i++) strlcpy(wiz_found[i], Wiz_Get(wiz_cvars[i]), sizeof(wiz_found[i]));
	Controls_Snapshot();
	Looks_Enter();
	UI_PreloadModel(WIZ_PLAYER);
	wiz_live = true;
	wiz_step = WIZ_WHO;
	wiz_unsaved = false;
	wiz_side_yaw[0] = wiz_side_yaw[1] = 0;
	Wiz_SidesLoad();
	for (i = 0; i < 2; i++) {   // each card open on what's set: its first tab switched on, else SKIN
		int t;
		for (t = 0; t < SIDE_TABS && !Wiz_SideOn(i, t); t++) {}
		wiz_side_tab[i] = t < SIDE_TABS ? t : SIDE_SKIN;
		UI_ScrollReset(&wiz_skin_scroll[i]);
		wiz_skin_follow[i] = true;   // the skin worn in view
	}
}

// Left without saving, whichever way (back, another page, the game): every
// setting and bind as it was found. Only SAVE keeps what was picked.
static void Setup_Leave(void)
{
	int i;
	Controls_Blur();
	Looks_Blur();
	QWL_Host_PreviewEnd();   // the live preview's own game, if it started one
	Glyphs_Leave();
	if (wiz_live) {
		for (i = 0; i < WIZ_CVARS; i++) Wiz_Set(wiz_cvars[i], wiz_found[i]);
		Controls_Restore();
	}
	wiz_live = false;
}

// Back, ESC, the cog: left (Setup_Leave), and SETTINGS again.
static void Setup_Back(void)
{
	Setup_Leave();
	UI_Sound(QWL_SND_BACK);
	Page_Go(TAB_SETTINGS);
}

static void Setup_Save(void)
{
	Controls_Blur();          // a sensitivity half typed counts
	Looks_Blur();             // ...a field of view too
	Wiz_Set("in_raw", "1");   // always, never asked: nobody plays without it now
	if (!QWL_Config_Backup()) {   // no backup, no write: what's there may be all a player has
		wiz_unsaved = true;
		UI_Sound(QWL_SND_BACK);
		return;
	}
	Cbuf_AddText("cfg_save\n");
	Controls_Forget();   // the binds as they are now are the player's
	wiz_unsaved = false;
	wiz_live = false;
	UI_Sound(QWL_SND_CONFIRM);
	Page_Go(TAB_SETTINGS);
}

static void Setup_Step(int s)
{
	s = bound(0, s, WIZ_STEPS - 1);
	if (s == wiz_step) return;
	Controls_Blur();
	Looks_Blur();
	wiz_step = s;
	UI_Sound(QWL_SND_TICK);
}

static void Setup_Next(void)
{
	if (wiz_step == WIZ_STEPS - 1) Setup_Save();
	else Setup_Step(wiz_step + 1);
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

// Card s's player as you'll see them, its foot at (cx, foot), standing,
// turned as dragged: in the skin, colours and tint the card sets. h is its
// picture's: fitted to every frame the model has, the death throes lying flat
// too, so the one standing is drawn a good deal smaller than h.
static void Draw_SidePlayer(int s, float cx, float foot, float h, float alpha)
{
	const wiz_side_t *d = &wiz_sides[s];
	qwl_model_pose_t pose;
	double t = UI_AnimTime();
	memset(&pose, 0, sizeof(pose));
	pose.frame = 12 + (float)fmod(t * 2.5, 4.0);   // stand1-stand5
	pose.player_skin = Wiz_SideOn(s, SIDE_SKIN) ? Wiz_Get(d->skin) : NULL;
	pose.colours = true;
	pose.top = Wiz_SideColour(s, false, NULL);
	pose.bottom = Wiz_SideColour(s, true, NULL);
	pose.tint = Wiz_SideTint(s, pose.tint_rgb);
	pose.tint_mode = atoi(Wiz_Get("r_skincolormode"));
	UI_Model(cx, foot, h, WIZ_PLAYER, -60 + wiz_side_yaw[s] + (wiz_drag == s ? 0 : 12 * (float)sin(t * 0.5)), 6, 1, COL_ACCENT, 1, &pose, alpha);   // -90 faces you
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
	const wiz_side_t *d = &wiz_sides[s];
	if (t == SIDE_TINT) {
		qwl_rect_t pick = RCutLeft(&r, r.w * 0.56f, 16), sq = Rect(pick.x, pick.y, pick.w, pick.h - 22), side = r;
		byte rgb[3];
		int mode = atoi(Wiz_Get("r_skincolormode")), i;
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
		qwl_rect_t list = Rect(r.x, r.y, r.w - 12, r.h);   // room for the scrollbar
		float total, worn;
		if (wiz_num_skins <= 0) {
			UI_Paragraph(r.x, r.y, TBody(12, COL_FG_DIM), r.w, 18, "You have no skins: put some in your qw/skins folder, or use a tint.");
			return;
		}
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
		const char *skin = Wiz_SideOn(s, SIDE_SKIN) ? Wiz_Get(d->skin) : "base";   // what they wear: the one forced, else the game's own
		Draw_Label(r.x, r.y, "SHIRT");
		Draw_Colours(r.x, r.y + 16, r.w, HIT_WSTOP0 + s * WIZ_COLOURS, Wiz_SideColour(s, false, NULL));
		Draw_Label(r.x, r.y + 52, "PANTS");
		Draw_Colours(r.x, r.y + 68, r.w, HIT_WSBOT0 + s * WIZ_COLOURS, Wiz_SideColour(s, true, NULL));
		if (strcmp(wiz_is32_skin[s], skin)) {   // asked of the disk once per skin, not each frame
			strlcpy(wiz_is32_skin[s], skin, sizeof(wiz_is32_skin[s]));
			wiz_is32[s] = QWL_Host_SkinIs32(skin);
		}
		Draw_ScoreRow(Rect(r.x, r.y + 100, r.w, 30), Wiz_SideColour(s, false, NULL), Wiz_SideColour(s, true, NULL),
		              s ? "them" : (Wiz_Get("team")[0] ? Wiz_Get("team") : "team"), s ? "enemy" : "teammate");
		if (wiz_is32[s]) {   // the colours can't show on the player: say so, or the figure looks broken
			UI_TextFit(r.x, r.y + 140, TBody(11, COL_FG_DIM), r.w, va("%s is a .png skin: these colours show on the scoreboard only.", skin));
		}
	}
}

// Card s (teammates, enemies) in r: its player as you'll see them (with a
// skin forced, arrows either side to the skin before / after, its name over
// it), then its tabs (SKIN, TINT, COLOURS; a dot on each switched on), the
// open one's switch, and its controls while it's on.
static void Draw_Side(qwl_rect_t r, int s, float alpha, float dt)
{
	const wiz_side_t *d = &wiz_sides[s];
	int t = wiz_side_tab[s], i;
	qbool on = Wiz_SideOn(s, t);
	qwl_rect_t in = RInset(r, 18), ctl = Rect(in.x, in.y + in.h - 204, in.w, 204), fig = Rect(in.x, in.y + 26, in.w, ctl.y - 8 - (in.y + 26));
	float x = in.x + in.w;

	UI_Box(r, COL_ROW);
	UI_TextAt(in.x, in.y + 4, THead(15, COL_WHITE), d->title);
	for (i = SIDE_TABS - 1; i >= 0; i--) {   // the tabs, right to left
		qwl_text_t tt = TLabel(9, i == t ? COL_ACCENT : COL_FG_2);
		float w;
		qwl_rect_t c;
		tt.track = 0.2f;
		w = UI_TextWidth(tt, side_tab[i]) + 30;
		x -= w;
		c = Rect(x, in.y - 4, w, 26);
		UI_NineSlice(c, 8, i == t ? "rr-surface-3" : UI_Hover() == HIT_WSTAB0 + s * SIDE_TABS + i ? "rr-surface-2" : "rr-surface", 1.0f);
		UI_TextBox(Rect(c.x + 10, c.y, c.w - 10, c.h), tt, HA_LEFT, VA_MIDDLE, side_tab[i]);
		if (Wiz_SideOn(s, i)) UI_Circle(c.x + c.w - 10, c.y + c.h / 2, 3, COL_ACCENT);
		UI_Region(HIT_WSTAB0 + s * SIDE_TABS + i, c);
		x -= 4;
	}

	wiz_fig[s] = fig;
	UI_Region(HIT_WFIG0 + s, fig);
	Draw_SidePlayer(s, fig.x + fig.w / 2, fig.y + fig.h, fig.h * 1.9f, alpha);
	if (Wiz_SideOn(s, SIDE_SKIN) && wiz_num_skins > 0) {
		qwl_text_t tt = TLabel(10, COL_FG_2);
		tt.track = 0.25f;
		UI_TextBox(Rect(fig.x, fig.y, fig.w, 20), tt, HA_CENTER, VA_MIDDLE, UI_Upper(Wiz_Get(d->skin)));
		if (wiz_num_skins > 1) {
			UI_ChevronButton(HIT_WARROW0 + 2 * s, Rect(fig.x, fig.y + fig.h / 2 - 22, 44, 44), -1);
			UI_ChevronButton(HIT_WARROW0 + 2 * s + 1, Rect(fig.x + fig.w - 44, fig.y + fig.h / 2 - 22, 44, 44), 1);
		}
	}

	Draw_Switch(Rect(ctl.x, ctl.y, ctl.w, 36), HIT_WSON0 + s, side_switch[t], on);
	ctl.y += 48;
	ctl.h -= 48;
	if (on) Draw_SideTab(s, t, ctl, dt);
	else UI_Paragraph(ctl.x, ctl.y, TBody(12, COL_FG_DIM), ctl.w, 18, side_off[s][t]);
}

static void Draw_Who(qwl_rect_t r, float dt)
{
	qwl_rect_t left = RCutLeft(&r, r.w * 0.36f, 40), right = r;
	float y = left.y, e, old;
	int top = atoi(Wiz_Get("topcolor")), bot = atoi(Wiz_Get("bottomcolor"));

	if (wiz_num_skins < 0) Wiz_SidesLoad();   // after a live reload

	// your name and team, your colours, and you on the scoreboard
	e = HeaderIn(3, 0.05f, 0.5f); old = PushAlpha(e);
	Draw_Label(left.x, y, "NAME");
	Draw_GlyphBox(Rect(left.x, y + 18, left.w, 40), HIT_WNAME, Wiz_MyName(), "your name");
	y += 72;
	Draw_Label(left.x, y, "TEAM");   // under the name, as wide
	Draw_GlyphBox(Rect(left.x, y + 18, left.w, 40), HIT_WTEAM, Wiz_Get("team"), "no tag");
	y += 82;
	Draw_Label(left.x, y, "TOP COLOUR");
	Draw_Colours(left.x, y + 18, left.w, HIT_WTOP0, top);
	y += 82;
	Draw_Label(left.x, y, "BOTTOM COLOUR");
	Draw_Colours(left.x, y + 18, left.w, HIT_WBOT0, bot);
	y += 90;
	// you, as others see you on the scoreboard
	Draw_ScoreRow(Rect(left.x, y, left.w, 40), top, bot, Wiz_Get("team"), Wiz_MyName());
	PopAlpha(old);

	// how you see the others: a teammate and an enemy, in the game; how bright, both
	e = HeaderIn(4, 0.05f, 0.5f); old = PushAlpha(e);
	Draw_Label(right.x, right.y, "TEAMMATES AND ENEMIES");
	{
		qwl_rect_t sides = Rect(right.x, right.y + 18, right.w, right.h - 18 - 48), team = RCutLeft(&sides, (sides.w - 16) / 2, 16);
		Draw_Side(team, 0, e, dt);
		Draw_Side(sides, 1, e, dt);
		Draw_Switch(Rect(team.x, right.y + right.h - 36, team.w, 36), HIT_WFULLBRIGHT, "FULLBRIGHT SKINS",   // under the teammates' card, its edges
		            atof(Wiz_Get("r_fullbrightSkins")) > 0);
	}
	PopAlpha(old);
}

// A step still to come: what it'll hold.
static void Draw_Later(qwl_rect_t r)
{
	qwl_rect_t box = Rect(r.x, r.y, min(r.w, 640.0f), 120);
	float old = PushAlpha(HeaderIn(3, 0.05f, 0.5f));
	UI_Box(box, COL_ROW);
	UI_TextAt(box.x + 22, box.y + 26, TLabel(10, COL_FG_DIM), "COMING NEXT");
	UI_Paragraph(box.x + 22, box.y + 52, TBody(13, COL_FG_2), box.w - 44, 20,
	             "This step's presets are on their way. NEXT moves on; what you set so far stays.");
	PopAlpha(old);
}

static void Draw_Setup(float dt)
{
	float m = PageMargin(), e, old, y = BAR_H + 34;
	qwl_rect_t foot = Rect(m, PAGE_BOTTOM - 22 - 46, CW - 2 * m, 46), body;
	char kicker[32];

	// where PLAYER's pointer-driven parts are: drawn again below if that step's up
	// (else, on another step, a press where they were would still drag them)
	memset(wiz_fig, 0, sizeof(wiz_fig));
	memset(wiz_sv, 0, sizeof(wiz_sv));
	memset(wiz_hue, 0, sizeof(wiz_hue));
	memset(wiz_skin_list, 0, sizeof(wiz_skin_list));

	// the step: which, what, what it's for
	e = HeaderIn(0, 0, 0.5f); old = PushAlpha(e);
	snprintf(kicker, sizeof(kicker), "SET UP MY QUAKE  -  STEP %d OF %d", wiz_step + 1, WIZ_STEPS);
	{
		qwl_text_t t = TLabel(9, COL_ACCENT);
		t.track = 0.25f;
		UI_TextAt(m, y, t, kicker);
	}
	UI_TextAt(m, y + 22, THead(30, COL_WHITE), wiz_title[wiz_step]);
	UI_TextAt(m, y + 66, TBody(14, COL_FG_2), wiz_sub[wiz_step]);
	PopAlpha(old);

	body = Rect(m, y + 112, CW - 2 * m, foot.y - 24 - (y + 112));
	if (wiz_step == WIZ_WHO) Draw_Who(body, dt);
	else if (wiz_step == WIZ_CONTROLS) Controls_Draw(body, dt);
	else if (wiz_step == WIZ_LOOK) Looks_Draw(body, dt);
	else Draw_Later(body);

	// back and on
	e = HeaderIn(5, 0.05f, 0.5f); old = PushAlpha(e);
	UI_Fill(Rect(foot.x, foot.y - 12, foot.w, 1), COL_RULE);
	UI_Button(HIT_WPREV, Rect(foot.x, foot.y, 180, foot.h), BTN_MUTED, wiz_step == WIZ_WHO ? "CANCEL" : "BACK", 0);
	UI_Button(HIT_WNEXT, Rect(foot.x + foot.w - 220, foot.y, 220, foot.h), BTN_PRIMARY, wiz_step == WIZ_STEPS - 1 ? "SAVE" : "NEXT", 0);
	if (wiz_step == WIZ_STEPS - 1) {
		qwl_rect_t note = Rect(foot.x + 200, foot.y, foot.w - 200 - 240, foot.h);
		UI_TextBox(note, TBody(12, wiz_unsaved ? COL_ACCENT : COL_FG_DIM), HA_RIGHT, VA_MIDDLE, wiz_unsaved
		           ? "Couldn't back up your config, so it wasn't saved. The console says why."
		           : "Your config is backed up first. SETTINGS can put it back.");
	}
	PopAlpha(old);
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
	if (Glyphs_IsOpen()) {   // over the page: nothing under it moves
		wiz_drag = wiz_pick = -1;
		return;
	}
	if (wiz_step == WIZ_CONTROLS && Controls_Mouse(ms)) return;
	if (wiz_step == WIZ_LOOK && Looks_Mouse(ms)) return;
	if (ms->button_down == 1) {
		for (s = 0; s < 2; s++) {
			if (Wiz_In(wiz_sv[s])) wiz_pick = 2 * s;
			else if (Wiz_In(wiz_hue[s])) wiz_pick = 2 * s + 1;
			else if (UI_Hover() == HIT_WFIG0 + s) wiz_drag = s;   // the player itself, not an arrow over it
		}
	}
	if (ms->button_up == 1 || !ms->buttons[1]) wiz_drag = wiz_pick = -1;
	if (wiz_drag >= 0) wiz_side_yaw[wiz_drag] += (float)(ms->x - ms->x_old) * 0.45f;
	if (wiz_pick >= 0 && wiz_sv[wiz_pick / 2].w > 0) Wiz_PickAt(wiz_pick);
}

static qbool Setup_Click(int id)
{
	qwl_me_t me;
	if (Glyphs_Click(id)) return true;   // the glyph picker, while it's up: all of it
	if (wiz_step == WIZ_CONTROLS && Controls_Click(id)) return true;
	if (wiz_step == WIZ_LOOK && Looks_Click(id)) return true;
	me = QWL_API_Me();
	if (id == HIT_WNAME) Glyphs_Open(GLYPHS_NAME, me.nick[0] ? me.nick : me.username);   // what you're shown: to edit from
	else if (id == HIT_WTEAM) Glyphs_Open(GLYPHS_TEAM, Wiz_Get("team"));
	else if (id == HIT_WNEXT) Setup_Next();
	else if (id == HIT_WPREV) { if (wiz_step == WIZ_WHO) Setup_Back(); else Setup_Step(wiz_step - 1); }
	else if (id >= HIT_WTOP0 && id <= HIT_WTOP_LAST) { Wiz_Set("topcolor", va("%d", id - HIT_WTOP0)); UI_Sound(QWL_SND_TICK); }
	else if (id >= HIT_WBOT0 && id <= HIT_WBOT_LAST) { Wiz_Set("bottomcolor", va("%d", id - HIT_WBOT0)); UI_Sound(QWL_SND_TICK); }
	else if (id >= HIT_WSTAB0 && id <= HIT_WSTAB_LAST) { wiz_side_tab[(id - HIT_WSTAB0) / SIDE_TABS] = (id - HIT_WSTAB0) % SIDE_TABS; UI_Sound(QWL_SND_TICK); }
	else if (id >= HIT_WSON0 && id <= HIT_WSON_LAST) {
		int s = id - HIT_WSON0;
		Wiz_SideSwitch(s, wiz_side_tab[s], !Wiz_SideOn(s, wiz_side_tab[s]));
		UI_Sound(QWL_SND_TICK);
	}
	else if ((id >= HIT_WFIG0 && id <= HIT_WFIG_LAST) || (id >= HIT_WSV0 && id <= HIT_WHUE_LAST)) { /* dragged: Setup_Mouse */ }
	else if (id >= HIT_WMODE0 && id <= HIT_WMODE_LAST) { Wiz_Set("r_skincolormode", va("%d", wiz_mode[id - HIT_WMODE0])); UI_Sound(QWL_SND_TICK); }
	else if (id >= HIT_WSKIN0 && id <= HIT_WSKIN_LAST) {
		int s = (id - HIT_WSKIN0) / WIZ_SKINS, i = (id - HIT_WSKIN0) % WIZ_SKINS;
		if (i < wiz_num_skins) Wiz_Set(wiz_sides[s].skin, wiz_skins[i]);
		UI_Sound(QWL_SND_TICK);
	}
	else if (id >= HIT_WARROW0 && id <= HIT_WARROW_LAST) {   // the skin before / after the one worn
		int s = (id - HIT_WARROW0) / 2, dir = (id - HIT_WARROW0) % 2 ? 1 : -1, cur = 0, i;
		const char *on = Wiz_Get(wiz_sides[s].skin);
		for (i = 0; i < wiz_num_skins; i++) if (!strcasecmp(on, wiz_skins[i])) cur = i;
		if (wiz_num_skins > 0) Wiz_Set(wiz_sides[s].skin, wiz_skins[(cur + dir + wiz_num_skins) % wiz_num_skins]);
		wiz_skin_follow[s] = true;
		UI_Sound(QWL_SND_TICK);
	}
	else if (id >= HIT_WSTOP0 && id <= HIT_WSTOP_LAST) {
		Wiz_Set(wiz_sides[(id - HIT_WSTOP0) / WIZ_COLOURS].top, va("%d", (id - HIT_WSTOP0) % WIZ_COLOURS));
		UI_Sound(QWL_SND_TICK);
	}
	else if (id >= HIT_WSBOT0 && id <= HIT_WSBOT_LAST) {
		Wiz_Set(wiz_sides[(id - HIT_WSBOT0) / WIZ_COLOURS].bottom, va("%d", (id - HIT_WSBOT0) % WIZ_COLOURS));
		UI_Sound(QWL_SND_TICK);
	}
	else if (id == HIT_WFULLBRIGHT) { Wiz_Set("r_fullbrightSkins", atof(Wiz_Get("r_fullbrightSkins")) > 0 ? "0" : "1"); UI_Sound(QWL_SND_TICK); }
	else return false;
	return true;
}

static qbool Setup_Key(int key, wchar unichar)
{
	if (Glyphs_Key(key, unichar)) return true;
	if (wiz_step == WIZ_CONTROLS && Controls_Key(key, unichar)) return true;
	if (wiz_step == WIZ_LOOK && Looks_Key(key, unichar)) return true;
	if (key == K_MWHEELUP || key == K_MWHEELDOWN) {   // over a card's skins: they scroll
		int s;
		for (s = 0; s < 2; s++) {
			if (Wiz_In(wiz_skin_list[s])) {
				UI_ScrollBy(&wiz_skin_scroll[s], key == K_MWHEELUP ? -64 : 64);
				return true;
			}
		}
	}
	if (key == K_ENTER || key == KP_ENTER) {
		Setup_Next();
		return true;
	}
	return false;
}

static void Setup_Persist(qwl_persist_t *p)
{
	PERSIST(p, wiz_step);
	PERSIST(p, wiz_found);
	PERSIST(p, wiz_live);
	PERSIST(p, wiz_side_tab);
	PERSIST(p, wiz_side_yaw);
	PERSIST(p, wiz_hsv);
	PERSIST(p, wiz_skin_scroll);
	Glyphs_Persist(p);
	Controls_Persist(p);
	Looks_Persist(p);
}

// The steps, in the top bar.
static const char *Setup_TabLabel(int i)
{
	return i >= 0 && i < WIZ_STEPS ? wiz_tab[i] : NULL;
}

static int Setup_TabNow(void)
{
	return wiz_step;
}

static const qwl_navtabs_t setup_topnav = { Setup_TabLabel, WIZ_STEPS, Setup_TabNow, Setup_Step };

static void Setup_Prefetch(void)
{
	UI_PreloadModel(WIZ_PLAYER);
}

const qwl_page_t page_setup = { .draw = Draw_Setup, .enter = Setup_Enter, .click = Setup_Click, .key = Setup_Key, .mouse = Setup_Mouse,
                                .prefetch = Setup_Prefetch, .persist = Setup_Persist, .overlay = Glyphs_Draw,
                                .topnav = &setup_topnav, .back = Setup_Back, .leave = Setup_Leave };

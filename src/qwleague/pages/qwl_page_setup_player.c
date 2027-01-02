/*
QWLeague screen — SET UP YOUR QUAKE's PLAYER tab: three cards side by side,
alike: YOU, TEAMMATES, ENEMIES, each the game's own player (qwl_model3d.c's
.mdl, dressed as the game dresses one) on a stage, dragged to turn, its
controls under it. YOU: as others see you, in your colours, with your name
and team tag (the `name` and `team` settings: servers outside QWLeague;
QWLeague's matches set both for you), built in the glyph picker from your own
charset (qwl_page_setup_glyphs.c). TEAMMATES and ENEMIES: how you see the
others, under three tabs, each switched on or off on its own: a skin, a tint,
forced colours. The page round it and its other tabs: qwl_page_setup.h.
*/

#include "qwl_page_setup.h"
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
#define WHO_LEAGUE 56   // LEAGUE NAME's strip, over the labels (signed in)...
#define WHO_LEAGUE_GAP 18   // ...under it, and between what's on it
#define WHO_NICK_PX 20      // ...the name on it, this big...
#define WHO_NICK_MIN 240    // ...this wide at least (QWL_NICK_MAX's room, near enough)

enum {
	HIT_WNAME = QWL_HITS_PLAYER, HIT_WTEAM,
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
	HIT_WFULLBRIGHT,                                                 // fullbright skins, both cards'
	HIT_WLEAGUE                                                      // your league name's EDIT
};
typedef char who_hits_fit[(int)HIT_WLEAGUE < (int)QWL_HITS_CONTROLS ? 1 : -1];   // its ids stay under CONTROLS' (qwl_page_setup.h)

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
	{ "Off: each teammate in the skin they picked.", "Off: teammates in their skins' own colours.",
	  "Off: each teammate in the colours they picked: your team's, mostly." },
	{ "Off: each enemy in the skin they picked.", "Off: enemies in their skins' own colours.",
	  "Off: each enemy in the colours they picked." },
};
// r_skincolormode: how a tint takes (Skin_ApplyRGBColor)
static const int wiz_mode[3] = { 0, 2, 4 };
static const char *const wiz_mode_name[3] = { "SOLID", "BLEND", "ADD" };
static const char *const wiz_mode_tip[3] = {
	"The whole player in the colour: no skin detail, only the map's light shading them. The easiest to spot.",
	"The colour times the skin turned negative: its dark parts take the colour, its light parts go dark.",
	"The colour added to the skin: its detail stays, the player brighter in the colour, the brightest parts near white.",
};

static int   wiz_side_tab[2];             // each card's open tab
static float wiz_yaw[WIZ_ME + 1];        // each card's player (WIZ_ME: YOU's), turned by dragging
static float wiz_hsv[2][3];               // each card's tint as picked: hue, saturation, value (0-1)
static qwl_scroll_t wiz_skin_scroll[2];   // each card's skins, scrolled (the wheel over them)
TRANSIENT static qbool wiz_skin_follow[2];   // bring the skin worn into view (picked with the arrows)
TRANSIENT static qwl_rect_t wiz_skin_list[2];   // where the skins were drawn (empty: not)
TRANSIENT static char     wiz_skins[WIZ_SKINS][QWL_SKIN_NAME];   // the skins there are (QWL_Host_Skins)...
TRANSIENT static int      wiz_num_skins = -1;                    // ...-1: not read yet
TRANSIENT static int      wiz_drag = -1;  // the card whose player is turning under the pointer (WIZ_ME: YOU's)...
TRANSIENT static int      wiz_pick = -1;  // ...or whose tint is being picked: 2 * card + (0 the square, 1 the hue)
TRANSIENT static qwl_rect_t wiz_sv[2], wiz_hue[2];   // where they were drawn (empty: not)
TRANSIENT static char     wiz_is32_skin[2][QWL_SKIN_NAME];   // the skin each card's COLOURS last asked about...
TRANSIENT static qbool    wiz_is32[2];                        // ...a 32-bit picture (QWL_Host_SkinIs32)

// A card's colour forced (-1: their own); unforced, the colour its example
// player wears.
static int Wiz_SideColour(int s, qbool bottom, qbool *forced)
{
	const wiz_side_t *d = &wiz_sides[s];
	int c = atoi(Setup_Get(bottom ? d->bottom : d->top));
	if (forced) *forced = c >= 0;
	if (c >= 0) return c;
	return d->example >= 0 ? d->example : atoi(Setup_Get(bottom ? "bottomcolor" : "topcolor"));
}

// A card's tint as "R G B" read into rgb; false: none.
static qbool Wiz_SideTint(int s, byte *rgb)
{
	rgb[0] = rgb[1] = rgb[2] = 0;
	return Setup_ParseRGB(Setup_Get(wiz_sides[s].tint), rgb) > 0;
}

static qbool Wiz_SideOn(int s, int t)
{
	byte rgb[3];
	qbool forced;
	if (t == SIDE_TINT) return Wiz_SideTint(s, rgb);
	if (t == SIDE_SKIN) return Setup_Get(wiz_sides[s].skin)[0] != 0;
	Wiz_SideColour(s, false, &forced);
	return forced;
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
	Setup_Set(wiz_sides[s].tint, va("%d %d %d", rgb[0], rgb[1], rgb[2]));
}

// A card's tab t switched on (from its example: a tint in its hue, the first
// skin, colours as its example wears) or off (their own).
static void Wiz_SideSwitch(int s, int t, qbool on)
{
	const wiz_side_t *d = &wiz_sides[s];
	if (t == SIDE_TINT) {
		if (on) Wiz_TintApply(s);
		else Setup_Set(d->tint, "");
	}
	else if (t == SIDE_SKIN) {
		if (!on) Setup_Set(d->skin, "");
		else if (wiz_num_skins > 0) Setup_Set(d->skin, wiz_skins[0]);
	}
	else if (!on) {
		Setup_Set(d->top, "-1");
		Setup_Set(d->bottom, "-1");
	}
	else {
		int top = Wiz_SideColour(s, false, NULL), bottom = Wiz_SideColour(s, true, NULL);
		Setup_Set(d->top, va("%d", top));
		Setup_Set(d->bottom, va("%d", bottom));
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
	Wiz_Stand(pose, Wiz_SideOn(s, SIDE_SKIN) ? Setup_Get(wiz_sides[s].skin) : NULL,
	          Wiz_SideColour(s, false, NULL), Wiz_SideColour(s, true, NULL));
	pose->tint = Wiz_SideTint(s, pose->tint_rgb);
	pose->tint_mode = atoi(Setup_Get("r_skincolormode"));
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
	// each cell a unit into the next (none past the edge): no seam where they round apart
	float cw = sq.w / cols, ch = sq.h / rows, hw = hue.w / hues;
	int i, j;
	for (j = 0; j < rows; j++) {
		for (i = 0; i < cols; i++) {
			UI_Fill(Rect(sq.x + i * cw, sq.y + j * ch, i < cols - 1 ? cw + 1 : cw, j < rows - 1 ? ch + 1 : ch),
			        Wiz_HSVColour(hsv[0], i / (cols - 1.0f), 1 - j / (rows - 1.0f)));
		}
	}
	UI_Circle(sq.x + hsv[1] * sq.w, sq.y + (1 - hsv[2]) * sq.h, 6, COL_WHITE);
	UI_Circle(sq.x + hsv[1] * sq.w, sq.y + (1 - hsv[2]) * sq.h, 4, Wiz_HSVColour(hsv[0], hsv[1], hsv[2]));
	for (i = 0; i < hues; i++)
		UI_Fill(Rect(hue.x + i * hw, hue.y, i < hues - 1 ? hw + 1 : hw, hue.h), Wiz_HSVColour(i / (float)hues, 1, 1));
	UI_Fill(Rect(hue.x + hsv[0] * hue.w - 1.5f, hue.y - 3, 3, hue.h + 6), COL_WHITE);
}

// The tint's colour picker; dragged (Player_Mouse).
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
	const char *on = Setup_Get(wiz_sides[s].skin);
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
				UI_NineSlice(c, 8, picked ? "rr-accent" : UI_Hover() == HIT_WSKIN0 + s * WIZ_SKINS + i ? "rr-surface-3" : "rr-surface",
				             1.0f);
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
		int mode = atoi(Setup_Get("r_skincolormode")), i;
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
		              s ? "them" : (Setup_Get("team")[0] ? Setup_Get("team") : "team"), s ? "enemy" : "teammate");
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
		UI_TextBox(Rect(fig.x, fig.y + 10, fig.w, 20), tt, HA_CENTER, VA_MIDDLE, UI_Upper(Setup_Get(d->skin)));
		if (wiz_num_skins > 1) {
			UI_ChevronButton(HIT_WARROW0 + 2 * s, Rect(fig.x + 8, fig.y + fig.h / 2 - 22, 44, 44), -1);
			UI_ChevronButton(HIT_WARROW0 + 2 * s + 1, Rect(fig.x + fig.w - 52, fig.y + fig.h / 2 - 22, 44, 44), 1);
		}
	}
	skin = Wiz_SideOn(s, SIDE_SKIN) ? Setup_Get(d->skin) : "base";   // what they wear: the one forced, else the game's own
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
	int top = atoi(Setup_Get("topcolor")), bot = atoi(Setup_Get("bottomcolor"));
	qwl_rect_t fig, ctl, name, team;
	qwl_model_pose_t pose;
	float y;

	Draw_WhoCard(r, "YOU", "On servers outside QWLeague. League matches set your name and team for you.", &fig, &ctl);
	Wiz_Stand(&pose, Setup_Get("skin"), top, bot);
	Draw_Stage(WIZ_ME, fig, &pose, alpha);

	name = Rect(ctl.x, ctl.y + label, (ctl.w - gap) * 0.64f, name_h);
	team = Rect(name.x + name.w + gap, name.y, ctl.x + ctl.w - (name.x + name.w + gap), name_h);
	Draw_Label(name.x, ctl.y, "NAME");
	Draw_GlyphBox(name, HIT_WNAME, Setup_Get("name"), "your name");
	Draw_Label(team.x, ctl.y, "TEAM");
	Draw_GlyphBox(team, HIT_WTEAM, Setup_Get("team"), "no tag");
	y = name.y + name_h + 16;
	Draw_Label(ctl.x, y, "TOP COLOUR");
	Draw_Colours(ctl.x, y + label, ctl.w, HIT_WTOP0, top);
	y += label + row;
	Draw_Label(ctl.x, y, "BOTTOM COLOUR");
	Draw_Colours(ctl.x, y + label, ctl.w, HIT_WBOT0, bot);
	Draw_ScoreRow(Rect(ctl.x, ctl.y + ctl.h - row, ctl.w, row), top, bot, Setup_Get("team"),
	              Setup_Get("name")[0] ? Setup_Get("name") : "player");
}

// LEAGUE NAME, across r: your name on QWLeague's servers (the account's: your
// username while you've none), EDIT opening the picker on it.
static void Draw_League(qwl_rect_t r, const qwl_me_t *me)
{
	qwl_text_t k = TLabel(9, COL_ACCENT), e = TLabel(8, COL_FG_DIM), st = TBody(12, COL_FG_2);
	const char *say = "Your name on every QWLeague server. Saved to your account.";
	float x = r.x + WHO_PAD, edit_x, say_x, name_w;
	k.track = e.track = 0.2f;
	UI_NineSlice(r, 10, UI_Hover() == HIT_WLEAGUE ? "rr-surface-3" : "rr-surface-2", 1.0f);
	edit_x = r.x + r.w - WHO_PAD - UI_TextWidth(e, "EDIT");
	say_x = edit_x - WHO_LEAGUE_GAP - UI_TextWidth(st, say);
	x += UI_TextAt(x, r.y + (r.h - UI_CapHeight(k)) / 2, k, "LEAGUE NAME") + WHO_LEAGUE_GAP;
	if (say_x - WHO_LEAGUE_GAP - x < WHO_NICK_MIN) say_x = edit_x;   // narrow: the name before the line
	name_w = say_x - WHO_LEAGUE_GAP - x;
	if (me->nick[0]) UI_QuakeText(x, r.y + (r.h - WHO_NICK_PX) / 2, WHO_NICK_PX, name_w, me->nick);
	else UI_TextBox(Rect(x, r.y, name_w, r.h), TName(WHO_NICK_PX, COL_FG_2), HA_LEFT, VA_MIDDLE, me->username);   // (none: the username)
	if (say_x < edit_x) UI_TextAt(say_x, r.y + (r.h - UI_CapHeight(st)) / 2, st, say);
	UI_TextAt(edit_x, r.y + (r.h - UI_CapHeight(e)) / 2, e, "EDIT");
	UI_Region(HIT_WLEAGUE, r);
}

// PLAYER: your league name over it all (signed in); YOU, TEAMMATES, ENEMIES
// side by side, labelled over them: how others see you, how you see the
// others (fullbright skins there, at its end: both cards').
void Player_Draw(qwl_rect_t r, float dt)
{
	const qwl_me_t *who = Me_Now();
	qwl_rect_t cards, me, team, enemy;
	float e, old;

	if (wiz_num_skins < 0) Wiz_SidesLoad();   // after a live reload
	if (who->state == QWL_ME_READY) {
		e = HeaderIn(2, 0.05f, 0.5f); old = PushAlpha(e);
		Draw_League(Rect(r.x, r.y, r.w, WHO_LEAGUE), who);
		PopAlpha(old);
		r.y += WHO_LEAGUE + WHO_LEAGUE_GAP;
		r.h -= WHO_LEAGUE + WHO_LEAGUE_GAP;
	}
	cards = Rect(r.x, r.y + WHO_TOP, r.w, r.h - WHO_TOP);
	me = RCol(cards, 3, WHO_GAP, 0); team = RCol(cards, 3, WHO_GAP, 1); enemy = RCol(cards, 3, WHO_GAP, 2);

	e = HeaderIn(3, 0.05f, 0.5f); old = PushAlpha(e);
	Draw_Label(me.x, r.y + 10, "HOW OTHERS SEE YOU");
	Draw_Me(me, e);
	PopAlpha(old);

	e = HeaderIn(4, 0.05f, 0.5f); old = PushAlpha(e);
	Draw_Label(team.x, r.y + 10, "HOW YOU SEE THE OTHERS");
	Draw_Switch(Rect(enemy.x + enemy.w - WHO_FULLBRIGHT, r.y, WHO_FULLBRIGHT, WHO_TOP - 10), HIT_WFULLBRIGHT, "FULLBRIGHT SKINS",
	            atof(Setup_Get("r_fullbrightSkins")) > 0);
	Draw_Side(team, 0, e, dt);
	Draw_Side(enemy, 1, e, dt);
	PopAlpha(old);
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

// ---------------------------------------------------------------------------
// the pointer, clicks, keys, the way in

// Pressed on a card's player: it turns with the pointer; on its tint's square
// or hue bar: the tint follows the pointer.
void Player_Mouse(const mouse_state_t *ms)
{
	int s;
	if (ms->button_down == 1) {
		for (s = 0; s < 2; s++) {
			if (Setup_In(wiz_sv[s])) wiz_pick = 2 * s;
			else if (Setup_In(wiz_hue[s])) wiz_pick = 2 * s + 1;
		}
		// the player itself, not an arrow over it
		if (UI_Hover() >= HIT_WFIG0 && UI_Hover() <= HIT_WFIG_LAST) wiz_drag = UI_Hover() - HIT_WFIG0;
	}
	if (ms->button_up == 1 || !ms->buttons[1]) wiz_drag = wiz_pick = -1;
	if (wiz_drag >= 0) wiz_yaw[wiz_drag] += (float)(ms->x - ms->x_old) * 0.45f;
	if (wiz_pick >= 0 && wiz_sv[wiz_pick / 2].w > 0) Wiz_PickAt(wiz_pick);
}

void Player_Release(void)
{
	wiz_drag = wiz_pick = -1;
}

void Player_Unpoint(void)
{
	memset(wiz_sv, 0, sizeof(wiz_sv));
	memset(wiz_hue, 0, sizeof(wiz_hue));
	memset(wiz_skin_list, 0, sizeof(wiz_skin_list));
}

qbool Player_Click(int id)
{
	if (id == HIT_WNAME) Glyphs_Open(GLYPHS_NAME, Setup_Get("name"));
	else if (id == HIT_WTEAM) Glyphs_Open(GLYPHS_TEAM, Setup_Get("team"));
	else if (id == HIT_WLEAGUE) Glyphs_Open(GLYPHS_LEAGUE, Me_Now()->nick);
	else if (id >= HIT_WTOP0 && id <= HIT_WTOP_LAST) { Setup_Set("topcolor", va("%d", id - HIT_WTOP0)); Sound_Play(QWL_SND_TICK); }
	else if (id >= HIT_WBOT0 && id <= HIT_WBOT_LAST) { Setup_Set("bottomcolor", va("%d", id - HIT_WBOT0)); Sound_Play(QWL_SND_TICK); }
	else if (id >= HIT_WSTAB0 && id <= HIT_WSTAB_LAST) {
		wiz_side_tab[(id - HIT_WSTAB0) / SIDE_TABS] = (id - HIT_WSTAB0) % SIDE_TABS;
		Sound_Play(QWL_SND_TICK);
	}
	else if (id >= HIT_WSON0 && id <= HIT_WSON_LAST) {
		int s = id - HIT_WSON0;
		Wiz_SideSwitch(s, wiz_side_tab[s], !Wiz_SideOn(s, wiz_side_tab[s]));
		Sound_Play(QWL_SND_TICK);
	}
	else if ((id >= HIT_WFIG0 && id <= HIT_WFIG_LAST) || (id >= HIT_WSV0 && id <= HIT_WHUE_LAST)) { /* dragged: Player_Mouse */ }
	else if (id >= HIT_WMODE0 && id <= HIT_WMODE_LAST) {
		Setup_Set("r_skincolormode", va("%d", wiz_mode[id - HIT_WMODE0]));
		Sound_Play(QWL_SND_TICK);
	}
	else if (id >= HIT_WSKIN0 && id <= HIT_WSKIN_LAST) {
		int s = (id - HIT_WSKIN0) / WIZ_SKINS, i = (id - HIT_WSKIN0) % WIZ_SKINS;
		if (i < wiz_num_skins) Setup_Set(wiz_sides[s].skin, wiz_skins[i]);
		Sound_Play(QWL_SND_TICK);
	}
	else if (id >= HIT_WARROW0 && id <= HIT_WARROW_LAST) {   // the skin before / after the one worn
		int s = (id - HIT_WARROW0) / 2, dir = (id - HIT_WARROW0) % 2 ? 1 : -1, cur = 0, i;
		const char *on = Setup_Get(wiz_sides[s].skin);
		for (i = 0; i < wiz_num_skins; i++) if (!strcasecmp(on, wiz_skins[i])) cur = i;
		if (wiz_num_skins > 0) Setup_Set(wiz_sides[s].skin, wiz_skins[(cur + dir + wiz_num_skins) % wiz_num_skins]);
		wiz_skin_follow[s] = true;
		Sound_Play(QWL_SND_TICK);
	}
	else if (id >= HIT_WSTOP0 && id <= HIT_WSTOP_LAST) {
		Setup_Set(wiz_sides[(id - HIT_WSTOP0) / WIZ_COLOURS].top, va("%d", (id - HIT_WSTOP0) % WIZ_COLOURS));
		Sound_Play(QWL_SND_TICK);
	}
	else if (id >= HIT_WSBOT0 && id <= HIT_WSBOT_LAST) {
		Setup_Set(wiz_sides[(id - HIT_WSBOT0) / WIZ_COLOURS].bottom, va("%d", (id - HIT_WSBOT0) % WIZ_COLOURS));
		Sound_Play(QWL_SND_TICK);
	}
	else if (id == HIT_WFULLBRIGHT) {
		Setup_Set("r_fullbrightSkins", atof(Setup_Get("r_fullbrightSkins")) > 0 ? "0" : "1");
		Sound_Play(QWL_SND_TICK);
	}
	else return false;
	return true;
}

qbool Player_Key(int key, wchar unichar)
{
	int s;
	if (key != K_MWHEELUP && key != K_MWHEELDOWN) return false;
	for (s = 0; s < 2; s++) {   // over a card's skins: they scroll
		if (Setup_In(wiz_skin_list[s])) {
			UI_ScrollBy(&wiz_skin_scroll[s], key == K_MWHEELUP ? -64 : 64);
			return true;
		}
	}
	return false;
}

void Player_Prefetch(void)
{
	UI_PreloadModel(WIZ_PLAYER);
}

void Player_Enter(void)
{
	int i;
	UI_PreloadModel(WIZ_PLAYER);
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

void Player_Persist(qwl_persist_t *p)
{
	PERSIST(p, wiz_side_tab);
	PERSIST(p, wiz_yaw);
	PERSIST(p, wiz_hsv);
	PERSIST(p, wiz_skin_scroll);
}

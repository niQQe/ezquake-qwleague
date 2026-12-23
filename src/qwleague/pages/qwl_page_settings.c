/*
QWLeague screen — SETTINGS: the cog page. It opens on two cards, every time:
SET UP YOUR QUAKE (QWLeague's own: qwl_page_setup.c) or the full experience,
ezQuake's option pages as they are (with their ADVANCED switch), then our
own: VOICE and MATCHMAKING.
*/

#include "qwl_menu.h"

#define SET_ROWS_MAX 48            // rows on screen with regions

enum {
	HIT_SROW0 = QWL_HITS_SETTINGS, HIT_SROW_LAST = HIT_SROW0 + SET_ROWS_MAX - 1,   // rows on screen
	HIT_SDEC0, HIT_SDEC_LAST = HIT_SDEC0 + SET_ROWS_MAX - 1,                       // their "previous" arrows
	HIT_SINC0, HIT_SINC_LAST = HIT_SINC0 + SET_ROWS_MAX - 1,                       // "next" arrows, switches, RUN
	HIT_SSLIDE0, HIT_SSLIDE_LAST = HIT_SSLIDE0 + SET_ROWS_MAX - 1,                 // slider tracks
	HIT_SADV, HIT_SRESET,
	HIT_SCHOOSE0, HIT_SCHOOSE_LAST = HIT_SCHOOSE0 + 1,   // the two cards: QWLeague's setup, the full experience
	HIT_SMATCH, HIT_SWEB                                 // ...under them: MATCHMAKING; your account's settings, on the website
};
typedef char set_hits_fit[(int)HIT_SWEB < (int)QWL_HITS_RECENT ? 1 : -1];   // its ids stay under the next page's

#define SET_TABS     7                  // ezQuake's option pages...
#define SET_VOICE    SET_TABS           // ...then VOICE (qwl_page_settings_voicelab.c)...
#define SET_MATCH    (SET_TABS + 1)     // ...then MATCHMAKING (qwl_page_settings_servers.c)...
#define SET_DEV      (SET_TABS + 2)     // ...then DEV, the labs (its groups): the dev build's only
#define SET_DEV_VFX   0
#define SET_DEV_VOICE 1
#ifdef QWL_HOT
#define SET_TAB_COUNT (SET_DEV + 1)     // all of them, the top bar's
#else
#define SET_TAB_COUNT SET_DEV           // all of them, the top bar's (a release's: no DEV)
#endif
#define SET_GROUPS_MAX (HIT_SUBNAV_LAST - HIT_SUBNAV0 + 1)   // a category's groups at most: the sub-bar's tabs (its label NULL ends them early)
static qbool    set_choose = true; // the two cards up (each time it's opened), not the options
static int      set_tab = 0;
static int      set_group = 0;     // the category's group shown (its sub-bar): its n-th separator's rows
static int      set_sel = -1;      // index into the page's settings: keyboard / hover focus
TRANSIENT static int      set_binding = -1;  // waiting for a key for this bind row (a mouse button too: Settings_Mouse)
TRANSIENT static int      set_bound_btn;     // ...the mouse button just bound (its number), its release no click...
TRANSIENT static qbool    set_eat_click;     // ...the click it'd make taken (Settings_Click), only on that release
TRANSIENT static int      set_editing = -1;  // string row being typed into
#define SET_EDIT_MAX MAX_EDITTEXT              // ...its text at most (all a cvar shown in it has)
TRANSIENT static CEditBox set_edit;
static qwl_scroll_t set_scroll;
TRANSIENT static qbool    set_follow = false;  // keep the focused row in view (keyboard moves only)
static qwl_tab_t set_return = TAB_HOME;   // page the cog was pressed on
TRANSIENT static int      set_row_idx[SET_ROWS_MAX];  // region slot -> setting index...
TRANSIENT static int      set_rows_n;                 // ...the slots the last frame drew...
TRANSIENT static const settings_page *set_rows_page;  // ...and whose (compared, never read)
TRANSIENT static qwl_rect_t set_track[SET_ROWS_MAX];  // slider tracks, for clicks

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

// Which of the category's groups row i is in: the visible separators above
// it (rows before the first belong to the first group).
static int SetGroupOf(settings_page *p, int i)
{
	int j, g = -1;
	for (j = 0; j <= i && j < p->count; j++) {
		if (p->settings[j].type == stt_separator && SetVisible(&p->settings[j])) g++;
	}
	return max(g, 0);
}

// Row i in the list: shown, of the group picked (its separator is the sub-bar's).
static qbool SetShown(settings_page *p, int i)
{
	setting *s = &p->settings[i];
	return SetVisible(s) && s->type != stt_separator && SetGroupOf(p, i) == set_group;
}

// Walking the rows in order: row i shown? `g` carries the group across the
// walk (start it at -1) — one pass, not a count per row.
static qbool SetWalk(settings_page *p, int i, int *g)
{
	setting *s = &p->settings[i];
	if (!SetVisible(s)) return false;
	if (s->type == stt_separator) { ++*g; return false; }
	return max(*g, 0) == set_group;
}

static qbool SetSelectable(settings_page *p, int i)
{
	return SetShown(p, i) && p->settings[i].type != stt_blank;
}

// The group's first row that can take the focus.
static void SetFocusFirst(settings_page *p)
{
	int i;
	for (set_sel = -1, i = 0; i < p->count && set_sel < 0; i++) {
		if (SetSelectable(p, i)) set_sel = i;
	}
}

static float SetRowHeight(setting *s)
{
	return s->type == stt_blank ? 10 : 40;
}

// Whether tab t is a page of its own, not ezQuake's rows.
static qbool Settings_OwnPage(int t)
{
	return t >= SET_VOICE;
}

static void Settings_Tab(int t)
{
	settings_page *p;
	t = (t + SET_TAB_COUNT) % SET_TAB_COUNT;
	if (t == set_tab) return;
	set_tab = t;
	set_group = 0;
	UI_ScrollReset(&set_scroll);
	set_binding = set_editing = -1;
	Sound_Play(QWL_SND_TICK);
	if (Settings_OwnPage(t)) {
		if (t == SET_VOICE) VoiceLab_Enter();
		else if (t == SET_MATCH) MatchSet_Enter();
		else VfxLab_Enter();
		return;
	}
	p = SetPage(t, NULL);
	SetFocusFirst(p);
}

static void Settings_Group(int g)
{
	if (g == set_group) return;
	set_group = g;
	UI_ScrollReset(&set_scroll);
	set_binding = set_editing = -1;
	if (set_tab == SET_DEV) {
		if (g == SET_DEV_VOICE) VoiceLab_Enter();
		else VfxLab_Enter();
		Sound_Play(QWL_SND_TICK);
		return;
	}
	SetFocusFirst(SetPage(set_tab, NULL));
	Sound_Play(QWL_SND_TICK);
}

static void Settings_Open(void)
{
	if (tab != TAB_SETTINGS) set_return = tab;
	Page_Go(TAB_SETTINGS);
}

// Arriving (the cog, back from SET UP YOUR QUAKE): the two cards first, and
// no key wanted nor field typed in (left another way while one was: the nav,
// a match found; the next key would be bound).
static void Settings_Enter(void)
{
	set_choose = true;
	set_binding = set_editing = -1;
	VoiceLab_Enter();
	MatchSet_Enter();
}

// From elsewhere (Page_Open): its cards, or straight to MATCHMAKING.
static void Settings_OpenAt(const char *arg)
{
	Settings_Open();
	if (strcmp(arg, SETTINGS_AT_MATCHMAKING)) return;
	set_choose = false;
	Settings_Tab(SET_MATCH);
}

static void Settings_Close(void)
{
	set_binding = set_editing = -1;
	Page_Go(set_return == TAB_SETTINGS ? TAB_HOME : set_return);
}

// The cog: SETTINGS open, or closed again from it (back where you were).
static qbool Settings_Nav(void)
{
	if (tab == TAB_SETTINGS) Settings_Close();
	else Settings_Open();
	return true;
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
			CEditBox_Init(&set_edit, 40, SET_EDIT_MAX);
			strlcpy(set_edit.text, s->cvar ? s->cvar->string : "", sizeof(set_edit.text));   // (its max the whole box: a paste fits)
			set_edit.pos = (int)strlen(set_edit.text);
			break;
		case stt_bool: case stt_action: case stt_named: case stt_enum: case stt_custom: case stt_playercolor:
			Settings_Step(s, 1);
			break;
		default:
			break;
	}
	Sound_Play(QWL_SND_TICK);
}

static void Settings_MoveSel(int dir)
{
	settings_page *p = SetPage(set_tab, NULL);
	int i = set_sel;
	do {
		i += dir;
	} while (i >= 0 && i < p->count && !SetSelectable(p, i));
	if (i >= 0 && i < p->count) set_sel = i;
	set_follow = true;
}

// Keys while the settings page is up; true when used.
static qbool QSet_Key(int key, wchar unichar)
{
	settings_page *p = SetPage(set_tab, NULL);
	setting *s = (set_sel >= 0 && set_sel < p->count) ? &p->settings[set_sel] : NULL;

	if (set_choose) return false;   // the cards: no row's under the keys (ESC: back, the screen's)
	if (set_tab == SET_VOICE) return VoiceLab_Key(key);
	if (set_tab == SET_MATCH) return MatchSet_Key(key);
	if (set_tab == SET_DEV) return set_group == SET_DEV_VOICE ? VoiceLab_Key(key) : VfxLab_Key(key);

	if (set_binding >= 0) {
		if (key != K_ESCAPE && set_binding < p->count) Settings_BindTo(&p->settings[set_binding], key);
		set_binding = -1;
		Sound_Play(QWL_SND_TICK);
		return true;
	}
	if (set_editing >= 0) {
		if (key == K_ENTER || key == KP_ENTER) Settings_EditCommit();
		else if (key == K_ESCAPE) set_editing = -1;
		else CEditBox_Key(&set_edit, key, unichar);
		return true;
	}
	switch (key) {
		case K_UPARROW: Settings_MoveSel(-1); return true;
		case K_DOWNARROW: Settings_MoveSel(1); return true;
		case K_MWHEELUP: UI_ScrollBy(&set_scroll, -120); return true;
		case K_MWHEELDOWN: UI_ScrollBy(&set_scroll, 120); return true;
		case K_PGUP: UI_ScrollBy(&set_scroll, -400); return true;
		case K_PGDN: UI_ScrollBy(&set_scroll, 400); return true;
		case K_LEFTARROW:
		case K_RIGHTARROW:
			if (s) { Settings_Step(s, key == K_RIGHTARROW ? 1 : -1); Sound_Play(QWL_SND_TICK); }
			return true;
		case K_ENTER:
		case KP_ENTER:
		case K_SPACE:
			Settings_Activate(set_sel);
			return true;
		case K_BACKSPACE:
		case K_DEL:
			if (s && s->type == stt_bind) Settings_Unbind(s);
			else if (s) Settings_ResetValue(s);
			Sound_Play(QWL_SND_TICK);
			return true;
		default:
			return false;
	}
}

// The setting a row's slot showed on the last frame drawn; -1 when it showed
// none of p's (fewer rows then, or another page's).
static int Set_RowIdx(const settings_page *p, int slot)
{
	if (p != set_rows_page || slot < 0 || slot >= set_rows_n || set_row_idx[slot] >= p->count) return -1;
	return set_row_idx[slot];
}

// A slider row's track was clicked at canvas x: the setting under it set, and
// focused (a slot showing none: nothing).
static void Settings_SliderAt(int slot)
{
	settings_page *p = SetPage(set_tab, NULL);
	int idx = Set_RowIdx(p, slot);
	setting *s;
	qwl_rect_t t;
	float u, v;
	if (idx < 0) return;
	set_sel = idx;
	s = &p->settings[idx];
	t = set_track[slot];
	u = Clamp01((qwl_ui.mx - t.x) / t.w);
	v = s->min + (s->max - s->min) * u;
	if (s->step > 0) v = s->min + s->step * floorf((v - s->min) / s->step + 0.5f);
	if (s->type == stt_intnum) *((int *)s->cvar) = (int)v;
	else if (s->cvar) Cvar_SetValue(s->cvar, v);
}

// Pickers: ‹ value ›, with the arrows as their own hit regions.
static void Draw_SetPicker(qwl_rect_t r, int slot, const char *value, qbool focus)
{
	qwl_text_t t = TLabel(10, COL_WHITE);
	t.track = 0.15f;
	UI_NineSlice(r, 8, "rr-surface-3", focus ? 0.95f : 0.7f);
	UI_TextBox(Rect(r.x + 28, r.y, r.w - 56, r.h), t, HA_CENTER, VA_MIDDLE, UI_Upper(value));
	UI_Region(HIT_SDEC0 + slot, Rect(r.x, r.y, r.w * 0.4f, r.h));
	UI_Region(HIT_SINC0 + slot, Rect(r.x + r.w * 0.6f, r.y, r.w * 0.4f, r.h));
	UI_ChevronButton(HIT_SDEC0 + slot, Rect(r.x + 4, r.y + r.h / 2 - 11, 22, 22), -1);
	UI_ChevronButton(HIT_SINC0 + slot, Rect(r.x + r.w - 26, r.y + r.h / 2 - 11, 22, 22), 1);
}

static void Draw_SetRow(qwl_rect_t row, int slot, int idx, setting *s)
{
	qbool focus = (idx == set_sel), hot = UI_Hover() == HIT_SROW0 + slot;
	qwl_rect_t ctl = Rect(row.x + row.w - 300 - 14, row.y + 6, 300, row.h - 12);
	qwl_text_t lab = TBody(13, focus ? COL_WHITE : COL_FG);

	UI_NineSlice(row, 8, focus ? "rr-surface-row-hot" : hot ? "rr-surface-row" : "rr-surface", focus || hot ? 1.0f : 0.55f);
	UI_TextFit(row.x + 18, row.y + row.h / 2 - UI_CapHeight(lab) / 2, lab, ctl.x - row.x - 30, s->label);
	UI_Region(HIT_SROW0 + slot, row);

	switch (s->type) {
		case stt_bool: {
			// a two-way switch: OFF | ON, the live side lit
			qwl_rect_t sw = Rect(ctl.x + ctl.w - 132, ctl.y, 132, ctl.h);
			UI_OnOff(sw, s->cvar && Settings_NumValue(s) != 0);
			UI_Region(HIT_SINC0 + slot, sw);
			break;
		}
		case stt_num:
		case stt_intnum: {
			float v = Settings_NumValue(s), u = s->max > s->min ? Clamp01((v - s->min) / (s->max - s->min)) : 0;
			qwl_rect_t tr = Rect(ctl.x, ctl.y + ctl.h / 2 - 3, ctl.w - 70, 6);
			const char *txt = (s->step >= 1 || s->type == stt_intnum) ? va("%d", (int)floor(v + 0.5f)) : va("%.2f", v);
			UI_SliderTrack(tr, u, focus, false);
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
				float a = 0.55f + 0.45f * (float)sin(UI_AnimTime() * 6);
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
				w = UI_TextWidth(t, name) + 22;
				w = max(44.0f, w);
				x -= w;
				UI_NineSlice(Rect(x, ctl.y, w, ctl.h), 6, "rr-surface-3", 1.0f);
				UI_Fill(Rect(x + 4, ctl.y + ctl.h - 3, w - 8, 2), QWL_RGB(HEX_BLACK, 90));   // keycap lip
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
			if (edit) {
				UI_NineSlice(f, 8, "rim-accent", 0.9f);
				QWL_Host_TextFocus();   // typing comes in the player's keyboard layout
			}
			UI_TextFit(f.x + 12, f.y + f.h / 2 - UI_CapHeight(t) / 2, t, f.w - 24, edit ? set_edit.text : Settings_ValueText(s));
			if (edit && fmod(UI_AnimTime(), 1.0) < 0.55) {
				float tw = UI_TextWidth(t, set_edit.text), cx = f.x + 12 + min(f.w - 26, tw) + 1;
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
	UI_Fill(Rect(in.x, in.y, in.w, 1), COL_RULE_STRONG);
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

// The cards' art, faint: colour k of the way from the card to c.
#define CHOOSE_FAINT(c, k) ColorMix(COL_SURFACE_2, (c), (k))

// A bar from x, w long, round-ended, its middle on y.
static void Choose_Bar(float x, float y, float w, float thick, color_t c)
{
	float r = thick / 2;
	if (w < thick) w = thick;
	UI_Fill(Rect(x + r, y - r, w - thick, thick), c);
	UI_Circle(x + r, y, r, c);
	UI_Circle(x + w - r, y, r, c);
}

// QWLeague's card's art: the few controls that matter, big and clean, faint
// and grey on its right and cut by its edge, the logo mark fainter behind them.
static void Choose_Easy(qwl_rect_t c)
{
	const float k = 0.13f, x = c.x + c.w * 0.64f, w = c.w * 0.44f;
	// a slider's track and knob; a switch's, and what's beside it
	const float bar = 12, knob_r = 16, sw = 76, sh = 36, sw_r = 13, gap = 20;
	float mh = c.h * 1.1f, mw = mh * 396.0f / 416.0f, y;   // (logo-mark-white's aspect)
	color_t track = CHOOSE_FAINT(COL_SURFACE_3, 0.6f), lit = CHOOSE_FAINT(COL_FG_DIM, k), knob = CHOOSE_FAINT(COL_WHITE, k);
	UI_ClipBegin(RInset(c, 2));
	UI_PicTint(Rect(c.x + c.w - mw * 0.55f, c.y + (c.h - mh) / 2, mw, mh), "logo-mark-white", CHOOSE_FAINT(COL_ACCENT, 0.05f), 1.0f);
	y = c.y + c.h * 0.24f;   // a slider
	Choose_Bar(x, y, w, bar, track);
	Choose_Bar(x, y, w * 0.62f, bar, lit);
	UI_Circle(x + w * 0.62f, y, knob_r, knob);
	y += c.h * 0.17f;        // a switch, on
	Choose_Bar(x, y, sw, sh, lit);
	UI_Circle(x + sw - sh / 2, y, sw_r, knob);
	Choose_Bar(x + sw + gap, y, w - sw - gap, bar, track);
	y += c.h * 0.17f;        // a switch, off
	Choose_Bar(x, y, sw, sh, track);
	UI_Circle(x + sh / 2, y, sw_r, knob);
	Choose_Bar(x + sw + gap, y, w * 0.7f - sw - gap, bar, track);
	y += c.h * 0.17f;        // another slider
	Choose_Bar(x, y, w, bar, track);
	Choose_Bar(x, y, w * 0.3f, bar, lit);
	UI_Circle(x + w * 0.3f, y, knob_r, knob);
	UI_ClipEnd();
}

// The full experience's art: ezQuake's own options as its pages list them,
// row on row (headings, names, values), faint on its right and cut by its edges.
static void Choose_Raw(qwl_rect_t c)
{
	settings_page *p = SetPage(0, NULL);
	const float lh = 34, x = c.x + c.w * 0.56f, w = c.w * 0.62f, k = 0.2f;
	qwl_text_t head = TLabel(11, CHOOSE_FAINT(COL_FG_2, k)), name = TBody(18, CHOOSE_FAINT(COL_FG_2, k));
	qwl_text_t value = TBody(18, CHOOSE_FAINT(COL_WHITE, k));
	float y = c.y + 18;
	int i, row = 0;
	head.track = 0.2f;
	UI_ClipBegin(RInset(c, 2));
	for (i = 0; p && i < p->count && y < c.y + c.h; i++) {
		setting *s = &p->settings[i];
		const char *v = "";
		if (!SetVisible(s)) continue;
		if (s->type == stt_separator) {
			y += row ? 10 : 0;
			UI_TextBox(Rect(x, y, w, lh), head, HA_LEFT, VA_MIDDLE, UI_Upper(s->label));
			y += lh;
			continue;
		}
		if (s->cvar) v = s->type == stt_bool ? (s->cvar->value ? "on" : "off") : s->cvar->string;
		if (row++ % 2 == 0) UI_Fill(Rect(x - 10, y, w + 10, lh), CHOOSE_FAINT(COL_SURFACE_3, 0.25f));
		UI_TextBox(Rect(x, y, w, lh), name, HA_LEFT, VA_MIDDLE, s->label);
		UI_TextBox(Rect(x, y, w - 12, lh), value, HA_RIGHT, VA_MIDDLE, v);
		y += lh;
	}
	UI_ClipEnd();
}

#define CHOOSE_LINK_PAD 12  // a link's hit area past its text, each side (a line of text is a thin target)...
#define CHOOSE_LINK_H   36  // ...from one to the next

// A link under the cards, centred, its caps' top at y (tip: what it is, under the pointer).
static void Choose_Link(int id, float y, const char *label, const char *tip)
{
	qwl_text_t t = TLabel(10, UI_Hover() == id ? COL_WHITE : COL_FG_2);
	float w;
	t.track = 0.2f;
	w = UI_TextWidth(t, label);
	UI_TextAt((CW - w) / 2, y, t, label);
	UI_Region(id, RInset(Rect((CW - w) / 2, y, w, UI_CapHeight(t)), -CHOOSE_LINK_PAD));
	if (UI_Hover() == id) UI_Tooltip(tip);
}

// The two cards, centred: QWLeague's own setup (a few clean controls on it),
// or every option ezQuake has (its option rows on it); under them MATCHMAKING,
// and your account's own settings (email, password, sign-ins, bio...: the
// website's to keep, a link there).
static void Draw_Choose(void)
{
	static const char *const kicker[2] = { "RECOMMENDED", "EVERYTHING EZQUAKE HAS" };
	static const char *const line1[2] = { "SET UP YOUR QUAKE", "NO, TAKE ME TO" };
	static const char *const line2[2] = { "QWLEAGUE STYLE!", "THE FULL EXPERIENCE" };
	static const char *const say[2] = {
		"Your player, your controls and how the game looks, the settings that matter, with a live preview of the game as you change them. Nothing is written to your config until you save.",
		"Every setting ezQuake has, as ezQuake has them, the advanced ones too.",
	};
	const float gap = 32, h = 360;
	float w = min(600.0f, (CW - 2 * PageMargin() - gap) / 2), x = (CW - 2 * w - gap) / 2, y = BAR_H + (PAGE_BOTTOM - BAR_H - h) / 2;
	int i;
	for (i = 0; i < 2; i++) {
		qwl_rect_t c = Rect(x + i * (w + gap), y, w, h), in = RInset(c, 36);
		qwl_text_t k = TLabel(9, i ? COL_FG_2 : COL_ACCENT);
		float old = PushAlpha(HeaderIn(1 + i, 0.06f, 0.5f));
		k.track = 0.25f;
		UI_GrowBegin(HIT_SCHOOSE0 + i, c);   // pressable: it grows under the pointer
		UI_NineSlice(c, 10, "rr-surface-2", 1.0f);
		if (!i) Choose_Easy(c);
		else Choose_Raw(c);
		UI_TextAt(in.x, in.y, k, kicker[i]);
		UI_TextAt(in.x, in.y + 30, THead(34, COL_WHITE), line1[i]);
		UI_TextAt(in.x, in.y + 76, THead(34, i ? COL_WHITE : COL_ACCENT), line2[i]);
		UI_Paragraph(in.x, in.y + 140, TBody(14, COL_FG_2), in.w * 0.6f, 22, say[i]);
		UI_GrowEnd();
		UI_Region(HIT_SCHOOSE0 + i, c);
		PopAlpha(old);
	}
	{
		float old = PushAlpha(HeaderIn(3, 0.06f, 0.5f));
		Choose_Link(HIT_SMATCH, y + h + gap, "MATCHMAKING  -  YOUR PING TO EACH SERVER",
		            "Your region, your max ping, and which servers you play on.");
		Choose_Link(HIT_SWEB, y + h + gap + CHOOSE_LINK_H, va("ACCOUNT SETTINGS ON %s", QWL_API_Host()),
		            "Your email, password, sign-ins and profile, on the website. Opens in your browser.");
		PopAlpha(old);
	}
}

// The group picked may be gone (ADVANCED off hides some): back to the
// first. The focused row too, when it can't be focused.
static void Set_Keep(settings_page *p)
{
	int i, groups = 0;
	for (i = 0; i < p->count; i++) groups += p->settings[i].type == stt_separator && SetVisible(&p->settings[i]);
	if (set_group >= max(groups, 1)) set_group = 0;
	if (set_sel < 0 || set_sel >= p->count || !SetSelectable(p, set_sel)) SetFocusFirst(p);
}

// Over the help: the show-advanced switch, the rows' OFF | ON.
static void Set_Advanced(qwl_rect_t head)
{
	qwl_text_t t = TLabel(9, COL_FG_2);
	float old = PushAlpha(HeaderIn(0, 0, 0.6f));
	t.track = 0.2f;
	UI_NineSlice(head, 8, "rr-surface-3", 0.8f);
	UI_TextBox(Rect(head.x + 14, head.y, 0, head.h), t, HA_LEFT, VA_MIDDLE, "ADVANCED");
	UI_OnOff(Rect(head.x + head.w - 4 - 112, head.y + 4, 112, head.h - 8), menu_advanced.integer != 0);
	UI_Region(HIT_SADV, head);
	PopAlpha(old);
}

// The rows' scroll: how far it goes for list's height, and after a keyboard
// move the focused row brought into view (the wheel and the scrollbar are free
// to leave it behind).
static void Set_Scroll(settings_page *p, qwl_rect_t list, float dt)
{
	float y = 0, total = 0;
	int g = -1, i;
	for (i = 0; i < p->count; i++) if (SetWalk(p, i, &g)) total += SetRowHeight(&p->settings[i]) + 4;
	set_scroll.max = max(0.0f, total - list.h);
	for (g = -1, i = 0; set_follow && i < p->count; i++) {
		setting *s = &p->settings[i];
		if (!SetWalk(p, i, &g)) continue;
		if (i == set_sel && y < set_scroll.to) set_scroll.to = y - (i > 0 ? 56 : 0);
		else if (i == set_sel && y + SetRowHeight(s) > set_scroll.to + list.h) set_scroll.to = y + SetRowHeight(s) - list.h + 8;
		y += SetRowHeight(s) + 4;
	}
	set_follow = false;
	UI_ScrollStep(&set_scroll, dt);
}

// One row at y in list (its slot: its regions' place), faded at the list's
// edges and arriving with the page; one only partly in view can't be pressed.
// The next slot.
static int Set_Row(settings_page *p, qwl_rect_t list, float y, int slot, int i)
{
	setting *s = &p->settings[i];
	float h = SetRowHeight(s), vis = min(Clamp01((y - list.y + h * 0.7f) / (h * 0.7f)), Clamp01((list.y + list.h - y) / h)), a, old;
	if (vis <= 0.01f || s->type == stt_blank) return slot;
	if (slot >= SET_ROWS_MAX) {
		QWL_TableFull("settings rows on screen (SET_ROWS_MAX)", SET_ROWS_MAX);
		return slot;
	}
	a = HeaderIn(2 + min(slot, 14), 0.03f, 0.5f);
	old = PushAlpha(vis * a);
	set_row_idx[slot] = i;
	qwl_ui.inert = vis < 0.9f;
	Draw_SetRow(Rect(list.x + 30 * (1 - a), y, list.w, h), slot, i, s);
	qwl_ui.inert = false;
	PopAlpha(old);
	return slot + 1;
}

// The rows: laid out top to bottom, scrolled, faded at the edges.
static void Set_Rows(settings_page *p, qwl_rect_t list)
{
	float y = list.y - set_scroll.pos;
	int g = -1, i, slot = 0;
	for (i = 0; i < p->count; i++) {
		if (!SetWalk(p, i, &g)) continue;
		slot = Set_Row(p, list, y, slot, i);
		y += SetRowHeight(&p->settings[i]) + 4;
	}
	set_rows_n = slot;
	set_rows_page = p;
	UI_ScrollThumb(Rect(list.x + list.w + 8, list.y, 4, list.h), &set_scroll);
}

// Help for the row under the mouse, else the focused one.
static void Set_Help(settings_page *p, qwl_rect_t help)
{
	int h = UI_Hover(), at = h >= HIT_SROW0 && h < HIT_SROW0 + SET_ROWS_MAX ? Set_RowIdx(p, h - HIT_SROW0) : -1;
	setting *focus = NULL;
	float e = HeaderIn(3, 0.06f, 0.6f), old;
	if (at >= 0) focus = &p->settings[at];
	else if (set_sel >= 0) focus = &p->settings[set_sel];
	old = PushAlpha(e);
	Draw_SetHelp(ROffset(help, 20 * (1 - e), 0), focus);
	PopAlpha(old);
}

static void Draw_Settings(float dt)
{
	float m = PageMargin();
	qwl_rect_t page = Rect(m, SUBNAV_BOTTOM + 22, CW - 2 * m, PAGE_BOTTOM - 22 - (SUBNAV_BOTTOM + 22)), help, head;
	settings_page *p;

	if (set_choose) {   // the way in first
		Draw_Choose();
		return;
	}
	if (set_tab == SET_VOICE) {   // voice: all of the page its own, from where a sub-bar would be (it has none)
		VoiceSettings_Draw(Rect(page.x, SUBNAV_Y, page.w, page.y + page.h - SUBNAV_Y));
		return;
	}
	if (set_tab == SET_MATCH) {   // (the same)
		MatchSet_Draw(Rect(page.x, SUBNAV_Y, page.w, page.y + page.h - SUBNAV_Y), dt);
		return;
	}
	if (set_tab == SET_DEV) {   // the labs: all of the page their own
		if (set_group == SET_DEV_VOICE) VoiceLab_Draw(page, dt);
		else VfxLab_Draw(page, dt);
		return;
	}
	help = RCutRight(&page, min(420.0f, page.w * 0.3f), 24);   // (page: the list, what's left)
	head = RCutTop(&help, 34, 14);   // over the help: the show-advanced switch
	p = SetPage(set_tab, NULL);
	Set_Keep(p);
	Set_Advanced(head);   // (the categories are the top bar's, their groups the sub-bar's)
	Set_Scroll(p, page, dt);
	Set_Rows(p, page);
	Set_Help(p, help);
}

// ---------------------------------------------------------------------------
// the page

static qbool Settings_Click(int id)
{
	settings_page *p = SetPage(set_tab, NULL);
	if (set_eat_click) { set_eat_click = false; return true; }   // (the release of a button just bound: not a click on its row)
	if (set_choose) {
		if (id == HIT_SCHOOSE0) Setup_Open();
		else if (id == HIT_SCHOOSE0 + 1) { set_choose = false; Sound_Play(QWL_SND_TICK); Sound_Play(QWL_SND_WHOOSH); }
		else if (id == HIT_SMATCH) Settings_OpenAt(SETTINGS_AT_MATCHMAKING);
		else if (id == HIT_SWEB) { QWL_API_OpenSite("/settings"); Sound_Play(QWL_SND_TICK); }
		else return false;
		return true;
	}
	if (set_tab == SET_VOICE) return VoiceLab_Click(id);
	if (set_tab == SET_MATCH) return MatchSet_Click(id);
	if (set_tab == SET_DEV) return set_group == SET_DEV_VOICE ? VoiceLab_Click(id) : VfxLab_Click(id);
	if (id >= HIT_SROW0 && id <= HIT_SROW_LAST) {
		int idx = Set_RowIdx(p, id - HIT_SROW0);
		if (idx < 0) return true;   // (a row from a frame before: not this page's now)
		if (set_editing >= 0 && set_editing != idx) Settings_EditCommit();
		if (p->settings[idx].type == stt_bind || p->settings[idx].type == stt_string) Settings_Activate(idx);
		else set_sel = idx;
	}
	else if ((id >= HIT_SDEC0 && id <= HIT_SDEC_LAST) || (id >= HIT_SINC0 && id <= HIT_SINC_LAST)) {
		qbool inc = id >= HIT_SINC0;
		int idx = Set_RowIdx(p, inc ? id - HIT_SINC0 : id - HIT_SDEC0);
		if (idx < 0) return true;
		set_sel = idx;
		Settings_Step(&p->settings[set_sel], inc ? 1 : -1);
		Sound_Play(QWL_SND_TICK);
	}
	else if (id >= HIT_SSLIDE0 && id <= HIT_SSLIDE_LAST) Settings_SliderAt(id - HIT_SSLIDE0);
	else if (id == HIT_SADV) { Cvar_SetValue(&menu_advanced, menu_advanced.integer ? 0 : 1); Sound_Play(QWL_SND_TICK); }
	else if (id == HIT_SRESET) { if (set_sel >= 0) Settings_ResetValue(&p->settings[set_sel]); Sound_Play(QWL_SND_TICK); }
	else return false;
	return true;
}

// A mouse button (or the wheel) pressed while a bind row waits: bound to it.
// The menu's buttons never come as keys (they're its clicks), so here. Its
// release then isn't a click: that'd start the row waiting again.
static void Settings_BindMouse(const mouse_state_t *ms)
{
	settings_page *p = SetPage(set_tab, NULL);
	int btn = ms->button_down;
	set_eat_click = set_bound_btn && ms->button_up == set_bound_btn;
	if (ms->button_up == set_bound_btn) set_bound_btn = 0;
	if (set_binding < 0 || !btn) return;
	if (set_binding < p->count)   // (1..8, or a wheel's key)
		Settings_BindTo(&p->settings[set_binding], btn <= 8 ? K_MOUSE1 + btn - 1 : btn);
	set_binding = -1;
	set_bound_btn = btn <= 8 ? btn : 0;   // (a wheel has no release)
	Sound_Play(QWL_SND_TICK);
}

// sliders follow the pointer while the button is held
static void Settings_Mouse(const mouse_state_t *ms)
{
	if (Settings_OwnPage(set_tab)) {
		if (set_tab == SET_MATCH) MatchSet_Mouse(ms);
		else if (set_tab == SET_VOICE || set_group == SET_DEV_VOICE) VoiceLab_Mouse(ms);
		return;
	}
	Settings_BindMouse(ms);
	if (ms->buttons[1] && UI_Hover() >= HIT_SSLIDE0 && UI_Hover() <= HIT_SSLIDE_LAST) Settings_SliderAt(UI_Hover() - HIT_SSLIDE0);
}

// qwl_settings_tab <category> [group]: settings open on them
static qbool Settings_Command(const char *name)
{
	if (strcmp(name, "qwl_settings_tab")) return false;
	if (tab != TAB_SETTINGS) Settings_Open();
	set_choose = false;   // straight to the options asked for
	Settings_Tab(bound(0, atoi(Cmd_Argv(1)), SET_TAB_COUNT - 1));
	if (Cmd_Argc() > 2) Settings_Group(max(0, atoi(Cmd_Argv(2))));   // (past the tab's groups: its first, as drawn)
	return true;
}

static void Settings_Persist(qwl_persist_t *p)
{
	PERSIST(p, set_choose);
	PERSIST(p, set_tab);
	PERSIST(p, set_group);
	PERSIST(p, set_return);
	PERSIST(p, set_sel);
	PERSIST(p, set_scroll);
	VfxLab_Persist(p);
	MatchSet_Persist(p);
}

// Its categories, in the top bar: settings is a place stepped into, like a
// profile; back (and ESC) returns to the page the cog was pressed on.
static const char *Settings_TabLabel(int i)
{
	const char *name;
	if (set_choose) return NULL;   // the cards: the nav as it is
	if (i == SET_VOICE) return "VOICE";
	if (i == SET_MATCH) return "MATCHMAKING";
	if (i == SET_DEV) return "DEV";
	SetPage(i, &name);
	return name;
}

static int Settings_TabNow(void)
{
	return set_tab;
}

static const qwl_navtabs_t settings_topnav = { .label = Settings_TabLabel, .count = SET_TAB_COUNT,
                                               .selected = Settings_TabNow, .pick = Settings_Tab };

// The category's groups, on the sub-bar: its separators (those shown).
static const char *Settings_GroupLabel(int i)
{
	settings_page *p = SetPage(set_tab, NULL);
	int j, g = -1;
	if (set_choose || set_tab == SET_VOICE || set_tab == SET_MATCH) return NULL;
	if (set_tab == SET_DEV) return i == SET_DEV_VFX ? "VFX LAB" : i == SET_DEV_VOICE ? "VOICE LAB" : NULL;
	for (j = 0; j < p->count; j++) {
		if (p->settings[j].type == stt_separator && SetVisible(&p->settings[j]) && ++g == i) return p->settings[j].label;
	}
	return NULL;
}

static int Settings_GroupNow(void)
{
	return set_group;
}

static const qwl_navtabs_t settings_subnav = { .label = Settings_GroupLabel, .count = SET_GROUPS_MAX,
                                               .selected = Settings_GroupNow, .pick = Settings_Group };

const qwl_page_t page_settings = { .draw = Draw_Settings, .enter = Settings_Enter, .nav = Settings_Nav, .click = Settings_Click,
                                   .key = QSet_Key, .mouse = Settings_Mouse, .persist = Settings_Persist,
                                   .command = Settings_Command, .topnav = &settings_topnav,
                                   .subnav = &settings_subnav, .back = Settings_Close, .open = Settings_OpenAt };

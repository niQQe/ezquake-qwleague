/*
QWLeague screen — SET UP YOUR QUAKE's CONTROLS tab, in three tabs of its own:

- MOVEMENT & MOUSE: forward / back / left / right / jump / rocket jump on
  their keys, sensitivity (a slider, a field), a cm/360 helper from the
  mouse's DPI, invert.
- SHOOTING: the keys that fire (+fire and a weapon priority list: the first
  one you have that can fire), the keys that switch what another key fires
  (bind <key> +fire ...: LMB rockets, RMB rebound by Q / X ...), the keys that
  only select a weapon (weapon n), and back to the shotgun after firing.
- TEAM MESSAGES: report, took, lost, safe, help, coming on keys.

Everything is read off the binds as they are (a friend's config, nQuake's,
the player's own): a bind it doesn't know stays as it is. A change is a bind
made then and there, kept in memory until SAVE writes it; every bind
as the config has it is held (Controls_Snapshot) to count what's changed
(Controls_Changes). in_raw is set on when saved, never asked about. The page and the rest: qwl_page_setup.c,
qwl_page_setup.h.
*/

#include "qwl_page_setup.h"
#include "qwl_host.h"
#include "Ctrl_EditBox.h"

#define CTL_KEYS    ((int)(sizeof(keybindings) / sizeof(keybindings[0])))
#define CTL_ROWS    12    // a list's rows at most
#define CTL_WEAPONS 8
#define CTL_ART     40    // a weapon's emblem, square...
#define CTL_GAP     6     // ...and the room between two

enum { CTL_MOVE, CTL_SHOOT, CTL_TEAM, CTL_TABS };

enum {
	HIT_CTAB0 = QWL_HITS_CONTROLS, HIT_CTAB_LAST = HIT_CTAB0 + CTL_TABS - 1,
	HIT_CACT0, HIT_CACT_LAST = HIT_CACT0 + 31,           // an action's key (movement 0-15, team messages 16-31)
	HIT_CACTX0, HIT_CACTX_LAST = HIT_CACTX0 + 31,        // ...unbound
	HIT_CSENS, HIT_CSENSF, HIT_CDPI, HIT_CCM, HIT_CINVERT,
	HIT_CHELP,                                           // the ? by the hint: what the numbers are
	HIT_CHIDE0, HIT_CHIDE_LAST = HIT_CHIDE0 + 2,          // back to the shotgun: never, always, in 4on4 (cl_weaponhide 0 1 2)
	HIT_CADD0, HIT_CADD_LAST = HIT_CADD0 + 2,            // add a fire / switch / select key
	HIT_CKEY0, HIT_CKEY_LAST = HIT_CKEY0 + 3 * CTL_ROWS - 1,       // a row's key (pressed: another)
	HIT_CTGT0, HIT_CTGT_LAST = HIT_CTGT0 + CTL_ROWS - 1,           // a switch row's target key
	HIT_CSTRIP0, HIT_CSTRIP_LAST = HIT_CSTRIP0 + 3 * CTL_ROWS - 1, // a row's weapons
	HIT_CDEL0, HIT_CDEL_LAST = HIT_CDEL0 + 3 * CTL_ROWS - 1        // a row's key unbound
};

typedef enum { LIST_FIRE, LIST_SWITCH, LIST_SELECT, LISTS } ctl_list_t;

// A row of SHOOTING, read off a bind: its key, the key a switch rebinds, the
// weapons; alias: the alias the key's bound to that holds the bind ("lg":
// alias lg "bind mouse2 +fire 8 3 2 1"), "" the key's own bind.
typedef struct { int key, target, n, w[CTL_WEAPONS]; char alias[32]; } ctl_row_t;

// Aliases a switch row changed, and what they held before: put back with the binds.
#define CTL_ALIASES 16
typedef struct { char name[32], *value; } ctl_alias_t;

// An action on a key: the command it's bound to, exactly.
typedef struct { const char *label, *cmd; } ctl_action_t;
static const ctl_action_t ctl_move[] = {
	{ "FORWARD", "+forward" }, { "BACK", "+back" }, { "LEFT", "+moveleft" },
	{ "RIGHT", "+moveright" }, { "JUMP", "+jump" },
	{ "ROCKET JUMP", "weapon 7;+jump;+attack;wait;-jump;wait;-attack" },   // the usual script (SHOOTING leaves it be: it's a ;-list)
};
static const ctl_action_t ctl_team[] = {
	{ "REPORT", "tp_msgreport" }, { "SAFE", "tp_msgsafe" }, { "HELP", "tp_msghelp" },
	{ "LOST", "tp_msglost" }, { "COMING", "tp_msgcoming" }, { "TOOK", "tp_msgtook" },
};
#define CTL_MOVES ((int)(sizeof(ctl_move) / sizeof(*ctl_move)))

static const char *const ctl_weapon[CTL_WEAPONS] = { "AXE", "SG", "SSG", "NG", "SNG", "GL", "RL", "LG" };
static const char *const ctl_weapon_name[CTL_WEAPONS] = {
	"Axe", "Shotgun", "Super shotgun", "Nailgun", "Super nailgun", "Grenade launcher", "Rocket launcher", "Lightning gun",
};
// The weapons' art: the website's, as the profile's MASTERY shows it (gfx/qwl/mastery/<key>):
// one look for all eight, whatever HUD textures a player's installation has.
static const char *const ctl_weapon_art[CTL_WEAPONS] = { "axe", "sg", "ssg", "ng", "sng", "gl", "rl", "lg" };
static const char *const ctl_tab[CTL_TABS] = { "MOVEMENT & MOUSE", "SHOOTING", "TEAM MESSAGES" };

// What a pressed key goes to: an action's, a new row's, a row's own or its target.
typedef enum { WAIT_NONE, WAIT_ACTION, WAIT_ADD, WAIT_REKEY, WAIT_TARGET } ctl_wait_t;

static char *ctl_saved[CTL_KEYS];   // every bind as the config has it (Q_strdup'd; NULL unbound)...
static qbool ctl_snapped;           // ...while it's held
static qbool ctl_touched[CTL_KEYS]; // ...the keys this tab changed since: only they count (others the player bound elsewhere don't)
static ctl_alias_t ctl_aliases[CTL_ALIASES];   // ...and the aliases changed since (value Q_strdup'd)
static int   ctl_naliases;
static int   ctl_tab_now;
#define ctl_dpi ((float)qwl_mouse_dpi.value)   // the DPI the player gave, kept with their config (qwl_host.c)
TRANSIENT static ctl_wait_t ctl_wait;
TRANSIENT static int  ctl_wait_arg;          // the action (its index | 16 for a team message), the list, the key
TRANSIENT static int  ctl_wait_id;           // ...and the chip waiting: a mouse button pressed on it is the key, anywhere else lets go
TRANSIENT static qbool ctl_eat_click;        // a mouse button just bound: its release isn't a click
TRANSIENT static char ctl_note[96];          // what the last key replaced
TRANSIENT static int  ctl_focus;             // the field typed into: 0 none, 1 sensitivity, 2 DPI, 3 cm/360
TRANSIENT static CEditBox ctl_field;
TRANSIENT static qbool ctl_sliding;
TRANSIENT static qwl_rect_t ctl_slider, ctl_strip[3 * CTL_ROWS];
TRANSIENT static ctl_row_t ctl_rows[LISTS][CTL_ROWS];
TRANSIENT static int  ctl_nrows[LISTS];
TRANSIENT static qwl_rect_t ctl_list_rect[LISTS];   // each list's rows, where the wheel scrolls them
static qwl_scroll_t ctl_col_scroll[LISTS];         // ...scrolled

// ---------------------------------------------------------------------------
// settings and binds

static const char *C_Get(const char *name)
{
	cvar_t *v = Cvar_Find(name);
	return v ? v->string : "";
}

static void C_Set(const char *name, const char *value)
{
	cvar_t *v = Cvar_Find(name);
	char buf[64];
	if (!v || !strcmp(v->string, value)) return;
	strlcpy(buf, value, sizeof(buf));
	Cvar_Set(v, buf);
}

static const char *C_Bind(int k)
{
	return k >= 0 && k < CTL_KEYS && keybindings[k] ? keybindings[k] : "";
}

static const char *C_KeyName(int k)
{
	return k >= 0 ? UI_Upper(Key_KeynumToString(k)) : "";
}

// Every bind this tab makes or takes away goes through these: the key's
// marked, counted as a change until it's saved.
static void C_SetKey(int k, const char *cmd)
{
	if (k < 0 || k >= CTL_KEYS) return;
	// cppcheck-suppress arrayIndexOutOfBoundsCond ; k is in range: CTL_KEYS is keybindings' size, which cppcheck can't see
	ctl_touched[k] = true;
	Key_SetBinding(k, cmd);
}

static void C_UnbindKey(int k)
{
	if (k < 0 || k >= CTL_KEYS) return;
	// cppcheck-suppress arrayIndexOutOfBoundsCond ; k is in range: CTL_KEYS is keybindings' size, which cppcheck can't see
	ctl_touched[k] = true;
	Key_Unbind(k);
}

// Key k bound to cmd, what was there said in the note.
static void C_BindKey(int k, const char *cmd)
{
	const char *was = C_Bind(k);
	ctl_note[0] = '\0';
	if (was[0] && strcmp(was, cmd)) snprintf(ctl_note, sizeof(ctl_note), "%s was \"%s\": now this.", C_KeyName(k), was);
	C_SetKey(k, cmd);
}

// Key k can be named inside a bind (a switch key's target): no space, ; or "
// in its name, a name it has (an unnamed key is "<UNKNOWN KEYNUM>").
static qbool C_Nameable(int k)
{
	const char *n = Key_KeynumToString(k);
	return n && n[0] && n[0] != '<' && !strpbrk(n, " ;\"");
}

static void Controls_Forget(void);

void Controls_Snapshot(void)
{
	int k;
	Controls_Forget();
	for (k = 0; k < CTL_KEYS; k++) ctl_saved[k] = keybindings[k] ? Q_strdup(keybindings[k]) : NULL;
	memset(ctl_touched, 0, sizeof(ctl_touched));
	ctl_snapped = true;
	ctl_tab_now = CTL_MOVE;
	ctl_wait = WAIT_NONE;
	ctl_focus = 0;
	ctl_note[0] = '\0';
}

static const char *C_Alias(const char *name);

int Controls_Changes(void)
{
	int k, n = 0;
	if (!ctl_snapped) return 0;
	for (k = 0; k < CTL_KEYS; k++) n += strcmp(C_Bind(k), ctl_saved[k] ? ctl_saved[k] : "") != 0;   // every key: a config loaded rebinds them all
	for (k = 0; k < ctl_naliases; k++) n += strcmp(C_Alias(ctl_aliases[k].name), ctl_aliases[k].value) != 0;
	return n;
}

static void Controls_Forget(void)
{
	int k;
	for (k = 0; k < CTL_KEYS; k++) Q_free(ctl_saved[k]);   // (NULL after: Q_free's)
	for (k = 0; k < ctl_naliases; k++) Q_free(ctl_aliases[k].value);
	ctl_naliases = 0;
	ctl_snapped = false;
}

// What alias `name` holds, "" none.
static const char *C_Alias(const char *name)
{
	cmd_alias_t *a = name[0] ? Cmd_FindAlias(name) : NULL;
	return a && a->value ? a->value : "";
}

// Alias `name` set to value, what it held first kept to put back.
static void C_SetAlias(const char *name, const char *value)
{
	int i;
	for (i = 0; i < ctl_naliases && strcasecmp(ctl_aliases[i].name, name); i++) {}
	if (i == ctl_naliases) {
		if (ctl_naliases >= CTL_ALIASES) {   // no room to keep what it held: left as it is, not changed beyond putting back
			QWL_TableFull("aliases SET UP YOUR QUAKE can count (CTL_ALIASES)", CTL_ALIASES);
			return;
		}
		strlcpy(ctl_aliases[i].name, name, sizeof(ctl_aliases[i].name));
		ctl_aliases[i].value = Q_strdup(C_Alias(name));
		ctl_naliases++;
	}
	Cbuf_AddText(va("alias %s \"%s\"\n", name, value));
	Cbuf_Execute();   // read back at once (the rows are read off it each frame)
}

// The first key bound to cmd (exactly), -1 none; *more: how many others are.
static int C_KeyFor(const char *cmd, int *more)
{
	int k, first = -1;
	if (more) *more = 0;
	for (k = 0; k < CTL_KEYS; k++) {
		if (strcasecmp(C_Bind(k), cmd)) continue;
		if (first < 0) first = k;
		else if (more) (*more)++;
	}
	return first;
}

// The weapon numbers (1-8) in s, in order, at most CTL_WEAPONS; how many.
static int C_Weapons(const char *s, int *w)
{
	int n = 0;
	while (*s && n < CTL_WEAPONS) {
		char *end;
		long v = strtol(s, &end, 10);
		if (end == s) { s++; continue; }
		if (v >= 1 && v <= CTL_WEAPONS) w[n++] = (int)v;
		s = end;
	}
	return n;
}

static const char *C_FireCmd(const ctl_row_t *r)
{
	static char buf[64];
	int i;
	strlcpy(buf, "+fire", sizeof(buf));
	for (i = 0; i < r->n; i++) strlcat(buf, va(" %d", r->w[i]), sizeof(buf));
	return buf;
}

// A row's bind written back from it: +fire, bind <target> +fire (into its
// alias, if it's one's), weapon.
static void C_Write(ctl_list_t l, const ctl_row_t *r)
{
	if (l == LIST_FIRE) C_SetKey(r->key, C_FireCmd(r));
	else if (l == LIST_SWITCH) {
		const char *cmd = va("bind %s %s", Key_KeynumToString(r->target), C_FireCmd(r));
		if (r->alias[0]) C_SetAlias(r->alias, cmd);
		else C_SetKey(r->key, cmd);
	}
	else C_SetKey(r->key, va("weapon %d", r->n ? r->w[0] : 7));
}

// SHOOTING's rows, read off the binds as they are now. A bind that's a list
// (a ;) is someone's own script: left as it is. A key bound to an alias is
// read through it (alias lg "bind mouse2 +fire 8 3 2 1": a switch key).
static void C_ReadRows(void)
{
	int k;
	memset(ctl_nrows, 0, sizeof(ctl_nrows));
	for (k = 0; k < CTL_KEYS; k++) {
		const char *b = C_Bind(k);
		ctl_row_t r;
		ctl_list_t l;
		memset(&r, 0, sizeof(r));
		r.key = k;
		r.target = -1;
		if (b[0] && !strchr(b, ' ') && !strchr(b, ';') && C_Alias(b)[0]) {
			if (strchr(C_Alias(b), '"')) continue;   // quotes inside: couldn't be written back as it was
			strlcpy(r.alias, b, sizeof(r.alias));
			b = C_Alias(b);
		}
		if (strchr(b, ';')) continue;
		if (!strncasecmp(b, "+fire ", 6) || !strncasecmp(b, "+fire_ar ", 9)) l = LIST_FIRE;
		else if (!strncasecmp(b, "bind ", 5) && strstr(b, "+fire")) {
			char target[32];
			const char *t = b + 5;
			int i = 0;
			while (*t == ' ') t++;
			while (*t && *t != ' ' && i < (int)sizeof(target) - 1) target[i++] = *t++;
			target[i] = '\0';
			r.target = Key_StringToKeynum(target);
			if (r.target < 0) continue;   // not a key: someone's own script, left as it is
			b = strstr(b, "+fire");
			l = LIST_SWITCH;
		}
		else if (!strncasecmp(b, "weapon ", 7) || !strncasecmp(b, "impulse ", 8)) l = LIST_SELECT;
		else continue;
		if (r.alias[0] && l != LIST_SWITCH) continue;   // an alias firing or selecting itself: the player's own, left as it is
		if (!strchr(b, ' ')) continue;                   // "+fire" and nothing after: no list to show
		r.n = C_Weapons(strchr(b, ' '), r.w);
		if (!r.n || ctl_nrows[l] >= CTL_ROWS) continue;
		ctl_rows[l][ctl_nrows[l]++] = r;
	}
}

// The sensitivity's turn, in cm of mouse movement for 360 degrees.
static float C_Cm360(void)
{
	float sens = (float)atof(C_Get("sensitivity")), yaw = (float)atof(C_Get("m_yaw"));
	return sens > 0 && yaw > 0 && ctl_dpi > 0 ? 2.54f * 360 / (ctl_dpi * sens * yaw) : 0;
}

static void C_FieldOpen(int which)
{
	ctl_focus = which;
	CEditBox_Init(&ctl_field, 40, 12);
	strlcpy(ctl_field.text, which == 1 ? C_Get("sensitivity") : which == 2 ? va("%g", ctl_dpi) : va("%.1f", C_Cm360()), sizeof(ctl_field.text));
	ctl_field.pos = (unsigned)strlen(ctl_field.text);
}

// What was typed stands: a number, else the field as it was.
static void C_FieldCommit(void)
{
	float v = (float)atof(ctl_field.text), yaw = (float)atof(C_Get("m_yaw"));
	if (v > 0) {
		if (ctl_focus == 1) C_Set("sensitivity", va("%g", v));
		else if (ctl_focus == 2) Cvar_SetValue(&qwl_mouse_dpi, v);
		else if (ctl_focus == 3 && ctl_dpi > 0 && yaw > 0) C_Set("sensitivity", va("%.3g", 2.54f * 360 / (ctl_dpi * v * yaw)));
	}
	ctl_focus = 0;
}

// ---------------------------------------------------------------------------
// drawing

static void C_Label(float x, float y, const char *str)
{
	qwl_text_t t = TLabel(9, COL_FG_2);
	t.track = 0.2f;
	UI_TextAt(x, y, t, str);
}

static void C_Chip(qwl_rect_t r, int id, const char *label, qbool on)
{
	qwl_text_t t = TLabel(9, on ? COL_WHITE : COL_FG_2);
	t.track = 0.18f;
	UI_NineSlice(r, 8, on ? "rr-accent" : UI_Hover() == id ? "rr-surface-3" : "rr-surface", 1.0f);
	UI_TextBox(r, t, HA_CENTER, VA_MIDDLE, label);
	UI_Region(id, r);
}

// Unbind: a bin, not an X (an X reads as a key among keys), with no box round it.
static void C_Bin(qwl_rect_t r, int id)
{
	qbool hot = UI_Hover() == id;
	UI_Pic(Rect(r.x + (r.w - 16) / 2, r.y + (r.h - 16) / 2, 16, 16), "icon-trash", hot ? 1.0f : 0.5f);   // the icon alone: no box
	UI_Region(id, r);
	if (hot) UI_Tooltip("Unbind");
}

// A key: its name, "unbound" dim, or PRESS A KEY while it waits for one.
static void C_KeyChip(qwl_rect_t r, int id, int key, qbool waiting)
{
	qwl_text_t t = TLabel(9, waiting ? COL_WHITE : key >= 0 ? COL_WHITE : COL_FG_DIM);
	t.track = 0.15f;
	UI_NineSlice(r, 8, waiting ? "rr-accent" : UI_Hover() == id ? "rr-surface-3" : "rr-surface-2", 1.0f);
	UI_TextBox(r, t, HA_CENTER, VA_MIDDLE, waiting ? "PRESS A KEY" : key >= 0 ? C_KeyName(key) : "UNBOUND");
	UI_Region(id, r);
	if (waiting && UI_Hover() == id) UI_Tooltip("Press a key, or click here with the mouse button you want. ESC, or a click anywhere else: never mind.");
}

static void C_Switch(qwl_rect_t r, int id, const char *label, qbool on)
{
	qwl_text_t t = TLabel(9, COL_FG_2);
	t.track = 0.2f;
	UI_NineSlice(r, 8, UI_Hover() == id ? "rr-surface-3" : "rr-surface", 1.0f);
	UI_TextBox(Rect(r.x + 14, r.y, 0, r.h), t, HA_LEFT, VA_MIDDLE, label);
	UI_NineSlice(Rect(r.x + r.w - 60, r.y + (r.h - 20) / 2, 48, 20), 10, on ? "rr-accent" : "rr-button-dark-hot", 1.0f);
	UI_Circle(on ? r.x + r.w - 22 : r.x + r.w - 50, r.y + r.h / 2, 7, COL_WHITE);
	UI_Region(id, r);
}

// Back to the shotgun after firing: never, always, or only in 4on4
// (cl_weaponhide 2: deathmatch 1 only, where a death drops the weapon held;
// duels and 2on2 are deathmatch 3).
static void C_HideRow(qwl_rect_t r)
{
	static const char *const name[3] = { "NEVER", "ALWAYS", "ONLY IN 4ON4" };
	static const float w[3] = { 76, 84, 112 };
	qwl_text_t t = TLabel(9, COL_FG_2);
	int i, now = atoi(C_Get("cl_weaponhide"));
	float x = r.x + r.w - 6;
	t.track = 0.2f;
	UI_NineSlice(r, 8, "rr-surface", 1.0f);
	UI_TextBox(Rect(r.x + 14, r.y, 0, r.h), t, HA_LEFT, VA_MIDDLE, "BACK TO THE SHOTGUN AFTER FIRING");
	for (i = 2; i >= 0; i--) {   // right to left: the chips end at the row's right edge
		x -= w[i];
		C_Chip(Rect(x, r.y + 5, w[i], r.h - 10), HIT_CHIDE0 + i, name[i], now == i);
		x -= 4;
	}
	if (UI_Hover() == HIT_CHIDE0 + 2)
		UI_Tooltip("Only on deathmatch 1 servers, which is 4on4: there you drop the weapon you hold when you die. Duels and 2on2 are deathmatch 3.");
}

// A numeric field: as set, or being typed in.
static void C_Field(qwl_rect_t r, int id, int which, const char *shown)
{
	if (ctl_focus == which) UI_TextField(id, r, &ctl_field, NULL, true, false);
	else {
		CEditBox e;
		CEditBox_Init(&e, 40, 12);
		strlcpy(e.text, shown, sizeof(e.text));
		UI_TextField(id, r, &e, NULL, false, false);
	}
}

// An action's row: its name, its key (the first; +n others), a way to unbind it.
static void C_ActionRow(qwl_rect_t r, int a, const ctl_action_t *act)
{
	int more, key = C_KeyFor(act->cmd, &more);
	qbool waiting = ctl_wait == WAIT_ACTION && ctl_wait_arg == a;
	UI_Box(r, COL_ROW);
	UI_TextBox(Rect(r.x + 16, r.y, r.w, r.h), TLabel(10, COL_WHITE), HA_LEFT, VA_MIDDLE, act->label);
	C_KeyChip(Rect(r.x + r.w - 16 - 34 - 8 - 150, r.y + 6, 150, r.h - 12), HIT_CACT0 + a, key, waiting);
	if (more) UI_TextBox(Rect(r.x, r.y, r.w - 16 - 34 - 8 - 150 - 10, r.h), TBody(11, COL_FG_DIM), HA_RIGHT, VA_MIDDLE, va("+%d more", more));
	if (key >= 0) C_Bin(Rect(r.x + r.w - 16 - 34, r.y + 6, 34, r.h - 12), HIT_CACTX0 + a);
}

static void Draw_Move(qwl_rect_t r)
{
	qwl_rect_t left = RCutLeft(&r, (r.w - 40) / 2, 40), right = r;
	float y = left.y, sens = (float)atof(C_Get("sensitivity"));
	int a;

	C_Label(left.x, y, "MOVEMENT");
	y += 20;
	for (a = 0; a < CTL_MOVES; a++, y += 52) C_ActionRow(Rect(left.x, y, left.w, 46), a, &ctl_move[a]);

	y = right.y;
	C_Label(right.x, y, "SENSITIVITY");
	y += 22;
	{   // a slider (0.5 - 20) and the value, typed for the fine end
		qwl_rect_t track = Rect(right.x, y + 14, right.w - 140, 6);
		float u = Clamp01((sens - 0.5f) / 19.5f);
		UI_NineSlice(track, 3, "rr-surface-3", 1.0f);
		UI_NineSlice(Rect(track.x, track.y, max(6.0f, track.w * u), track.h), 3, "rr-accent", 1.0f);
		UI_Circle(track.x + track.w * u, track.y + 3, 9, COL_WHITE);
		ctl_slider = track;
		UI_Region(HIT_CSENS, Rect(track.x - 10, y, track.w + 20, 34));
		C_Field(Rect(right.x + right.w - 120, y, 120, 34), HIT_CSENSF, 1, C_Get("sensitivity"));
	}
	y += 58;
	C_Label(right.x, y, "CM / 360   (A FULL TURN: HOW FAR YOUR MOUSE MOVES)");
	y += 22;
	UI_TextBox(Rect(right.x, y, 60, 34), TBody(12, COL_FG_2), HA_LEFT, VA_MIDDLE, "DPI");
	C_Field(Rect(right.x + 44, y, 110, 34), HIT_CDPI, 2, va("%g", ctl_dpi));
	UI_TextBox(Rect(right.x + 176, y, 60, 34), TBody(12, COL_FG_2), HA_LEFT, VA_MIDDLE, "CM");
	C_Field(Rect(right.x + 212, y, 110, 34), HIT_CCM, 3, va("%.1f", C_Cm360()));
	UI_Paragraph(right.x, y + 46, TBody(11, COL_FG_DIM), right.w, 16, "Your mouse's DPI and how far you want to move it for a full turn: the sensitivity follows. Or type the sensitivity: the turn follows.");
	y += 96;
	C_Switch(Rect(right.x, y, right.w, 36), HIT_CINVERT, "INVERT MOUSE", atof(C_Get("m_pitch")) < 0);
}

static int C_StripAt(int slot);

// A row's weapons: the eight emblems, the best first (LG to the axe), CTL_GAP
// apart: full in its list with their place in it, faint out of it.
static void C_Strip(qwl_rect_t r, int slot, const ctl_row_t *row, qbool single)
{
	float pitch = (r.w + CTL_GAP) / CTL_WEAPONS, a = pitch - CTL_GAP;
	int i, j;
	ctl_strip[slot] = r;   // first: the emblems ask where the pointer is on it (C_StripAt) as they're drawn
	for (i = 0; i < CTL_WEAPONS; i++) {
		qwl_rect_t art = Rect(r.x + i * pitch, r.y + (r.h - a) / 2, a, a);
		int at = -1, wn = CTL_WEAPONS - i;   // emblem i: weapon 8 - i
		qbool hot = UI_Hover() == HIT_CSTRIP0 + slot && C_StripAt(slot) == wn;
		const char *pic = va("mastery/%s", ctl_weapon_art[wn - 1]);
		for (j = 0; j < row->n; j++) if (row->w[j] == wn) at = j;
		if (single && at > 0) at = -1;
		if (UI_PicExists(pic)) UI_Pic(art, pic, at >= 0 ? 1.0f : hot ? 0.6f : 0.25f);
		else {   // the art not baked: its name
			qwl_text_t t = TLabel(8, at >= 0 ? COL_WHITE : COL_FG_DIM);
			UI_TextBox(art, t, HA_CENTER, VA_MIDDLE, ctl_weapon[wn - 1]);
		}
		if (at >= 0 && !single) {   // its place in the list, a badge on the emblem's corner
			qwl_rect_t b = Rect(art.x + art.w - 15, art.y + 2, 13, 13);
			UI_Circle(b.x + b.w / 2, b.y + b.h / 2, 7, COL_WHITE);
			UI_TextBox(b, TBody(9, COL_ROW), HA_CENTER, VA_MIDDLE, va("%d", at + 1));
		}
		if (hot) UI_TooltipAt(ctl_weapon_name[wn - 1], art);
	}
	UI_Region(HIT_CSTRIP0 + slot, r);   // one for the eight: the weapon's worked out from where it's pressed
}

// The switch keys that set what fire key `key` fires: "C, F, Q" ("" none).
static const char *C_SwitchesOf(int key)
{
	static char out[96];
	int i;
	out[0] = 0;
	for (i = 0; i < ctl_nrows[LIST_SWITCH]; i++) {
		if (ctl_rows[LIST_SWITCH][i].target != key) continue;
		if (out[0]) strlcat(out, ", ", sizeof(out));
		strlcat(out, C_KeyName(ctl_rows[LIST_SWITCH][i].key), sizeof(out));
	}
	return out;
}

// A switch's target that's something else now (bound, and not a fire key):
// pressing the switch takes that away.
static qbool C_TargetClash(int target)
{
	int i;
	if (target < 0 || !C_Bind(target)[0]) return false;
	for (i = 0; i < ctl_nrows[LIST_FIRE]; i++) if (ctl_rows[LIST_FIRE][i].key == target) return false;
	return true;
}

static void C_SmallLabel(qwl_rect_t r, int ha, const char *str)
{
	qwl_text_t t = TLabel(8, COL_FG_2);
	t.track = 0.2f;
	UI_TextBox(r, t, ha, VA_MIDDLE, str);
}

static void Draw_Shoot(qwl_rect_t r, float dt)
{
	static const char *const title[LISTS] = { "FIRE KEYS", "SWITCH KEYS", "SELECT KEYS" };
	static const char *const say[LISTS] = {
		"A key that fires the first weapon of its list that you have.",
		"A key that sets what another key fires.",
		"A key that only takes a weapon out (fire with another).",
	};
	static const char *const example[LISTS] = { "MOUSE2  +fire 8 3 2 1", "Q  bind MOUSE2 +fire 8 3 2 1", "MOUSE4  weapon 7" };
	static const char *const add[LISTS] = { "+ ADD A FIRE KEY", "+ ADD A SWITCH KEY", "+ ADD A SELECT KEY" };
	const float rh = 8 + 28 + 8 + CTL_ART + 8;   // a row: its key(s), then the emblems under them
	float colw = (r.w - 2 * 24) / 3;
	float hw;
	int l, i;

	C_ReadRows();
	C_HideRow(Rect(r.x, r.y, min(r.w, 640.0f), 36));
	// how the emblems are picked; what the numbers on them are, under the ?
	{
		static const char hint[] = "Click the weapons in the order a key should try them. Click one again to take it out.";
		UI_TextFit(r.x, r.y + 52, TBody(12, COL_FG_2), r.w - 40, hint);
		hw = min(r.w - 40, UI_TextWidth(TBody(12, COL_FG_2), hint));
	}
	{
		qwl_rect_t q = Rect(r.x + hw + 10, r.y + 50, 20, 20);
		qbool hot = UI_Hover() == HIT_CHELP;
		UI_Circle(q.x + 10, q.y + 10, 10, hot ? COL_FG_2 : COL_FG_DIM);
		UI_TextBox(q, TBody(11, COL_ROW), HA_CENTER, VA_MIDDLE, "?");
		UI_Region(HIT_CHELP, q);
		if (hot) UI_TooltipAt("The numbers are an order: firing, a key takes the first of its weapons you have, with ammo. Don't have it, it falls back to the next.", q);
	}
	for (l = 0; l < LISTS; l++) {
		qwl_rect_t col = Rect(r.x + l * (colw + 24), r.y + 90, colw, r.h - 90);   // under the switch and the numbers' line
		qwl_rect_t list = Rect(col.x, col.y + 42, col.w - 12, col.h - 42 - 36 - 8);   // the rows (room for a scrollbar), over the ADD chip
		float sw = min(list.w - 20, CTL_WEAPONS * (CTL_ART + CTL_GAP) - CTL_GAP), bw = sw + 20;   // the emblems' width; a row's, round them
		qwl_scroll_t *sc = &ctl_col_scroll[l];
		float total = ctl_nrows[l] ? ctl_nrows[l] * (rh + 8) - 8 : 40, y;
		C_Label(col.x, col.y, title[l]);
		UI_TextFit(col.x, col.y + 18, TBody(11, COL_FG_DIM), col.w, say[l]);
		sc->max = max(0.0f, total - list.h);
		sc->to = bound(0, sc->to, sc->max);
		UI_ScrollStep(sc, dt);
		ctl_list_rect[l] = list;
		UI_ClipBegin(list);
		UI_HitBounds(list);   // a row scrolled half out is pressable only where it shows
		y = list.y - sc->pos;
		if (!ctl_nrows[l]) {   // the example, as a placeholder's
			UI_NineSlice(Rect(list.x, y, bw, 40), 8, "rr-surface", 0.5f);
			UI_TextBox(Rect(list.x + 14, y, bw - 28, 40), TBody(12, COL_FG_DIM), HA_LEFT, VA_MIDDLE, va("e.g.  %s", example[l]));
		}
		for (i = 0; i < ctl_nrows[l]; i++, y += rh + 8) {
			const ctl_row_t *row = &ctl_rows[l][i];
			int slot = l * CTL_ROWS + i;
			qwl_rect_t box = Rect(list.x, y, bw, rh);
			float sx = box.x + 10, ky = box.y + 8, kw = 92;
			qwl_rect_t bin = Rect(sx + sw - (sw + CTL_GAP) / CTL_WEAPONS / 2 + CTL_GAP / 2 - 14, ky, 28, 28);   // over the last emblem (the axe)
			if (y + rh < list.y || y > list.y + list.h) continue;   // scrolled out: nothing to draw or press
			UI_Box(box, COL_ROW);
			// the key's left edge on the first emblem's, the bin over the last
			C_KeyChip(Rect(sx, ky, kw, 28), HIT_CKEY0 + slot, row->key, ctl_wait == WAIT_REKEY && ctl_wait_arg == row->key);
			if (l == LIST_SWITCH) {   // "C SETS MOUSE2 TO FIRE": the key it sets, then what
				qwl_rect_t tg = Rect(sx + kw + 48, ky, kw, 28);
				C_SmallLabel(Rect(sx + kw, ky, 48, 28), HA_CENTER, "SETS");
				C_KeyChip(tg, HIT_CTGT0 + i, row->target, ctl_wait == WAIT_TARGET && ctl_wait_arg == row->key);
				C_SmallLabel(Rect(tg.x + tg.w + 8, ky, bin.x - tg.x - tg.w - 8, 28), HA_LEFT, "TO FIRE");
				if (C_TargetClash(row->target)) {   // it's something else now: a mark on it, why under the pointer
					UI_Circle(tg.x + tg.w - 6, tg.y + 6, 4, COL_GOLD);
					if (UI_Hover() == HIT_CTGT0 + i) {
						char why[160];
						snprintf(why, sizeof(why), "%s is \"%s\" now, not a fire key: ", C_KeyName(row->target), C_Bind(row->target));
						strlcat(why, C_KeyName(row->key), sizeof(why));
						strlcat(why, " replaces that.", sizeof(why));
						UI_Tooltip(why);
					}
				}
			}
			else if (l == LIST_FIRE && C_SwitchesOf(row->key)[0]) {   // the switch keys that change it
				C_SmallLabel(Rect(sx + kw + 12, ky, bin.x - sx - kw - 20, 28), HA_LEFT, va("CHANGED BY %s", C_SwitchesOf(row->key)));
			}
			C_Bin(bin, HIT_CDEL0 + slot);
			C_Strip(Rect(sx, ky + 28 + 8, sw, CTL_ART), slot, row, l == LIST_SELECT);
		}
		UI_HitBoundsEnd();
		UI_ClipEnd();
		if (sc->max > 0) {
			float th = list.h * list.h / (list.h + sc->max), ty = list.y + (list.h - th) * sc->pos / sc->max;
			UI_NineSlice(Rect(col.x + bw + 6, ty, 4, th), 2, "rr-white", 0.18f);
		}
		{
			qbool waiting = ctl_wait == WAIT_ADD && ctl_wait_arg == (int)l;
			C_Chip(Rect(col.x, col.y + col.h - 36, bw, 36), HIT_CADD0 + l, waiting ? "PRESS THE KEY FOR IT" : add[l], waiting);
			if (waiting && UI_Hover() == HIT_CADD0 + l) UI_Tooltip("Press a key, or click here with the mouse button you want. ESC, or a click anywhere else: never mind.");
		}
	}
}

static void Draw_Team(qwl_rect_t r)
{
	int a;
	float y = r.y, w = min(r.w, 640.0f);
	UI_TextFit(r.x, y, TBody(12, COL_FG_2), r.w, "What you tell your team at a key: where you are, what you took, what's lost, that it's safe, that you need help, that you're coming.");
	y += 30;
	for (a = 0; a < (int)(sizeof(ctl_team) / sizeof(*ctl_team)); a++, y += 52) C_ActionRow(Rect(r.x, y, w, 46), 16 + a, &ctl_team[a]);
}

void Controls_Draw(qwl_rect_t r, float dt)
{
	float x = r.x, old = PushAlpha(HeaderIn(3, 0.05f, 0.5f));
	int t;
	memset(ctl_strip, 0, sizeof(ctl_strip));
	memset(ctl_list_rect, 0, sizeof(ctl_list_rect));
	ctl_slider.w = 0;
	for (t = 0; t < CTL_TABS; t++) {   // the step's own tabs
		qwl_text_t lt = TLabel(9, t == ctl_tab_now ? COL_ACCENT : COL_FG_2);
		float w;
		lt.track = 0.2f;
		w = UI_TextWidth(lt, ctl_tab[t]) + 36;
		UI_NineSlice(Rect(x, r.y, w, 32), 8, t == ctl_tab_now ? "rr-surface-3" : UI_Hover() == HIT_CTAB0 + t ? "rr-surface-2" : "rr-surface", 1.0f);
		UI_TextBox(Rect(x, r.y, w, 32), lt, HA_CENTER, VA_MIDDLE, ctl_tab[t]);
		UI_Region(HIT_CTAB0 + t, Rect(x, r.y, w, 32));
		x += w + 6;
	}
	if (ctl_note[0]) UI_TextFit(x + 16, r.y + 10, TBody(12, COL_FG_DIM), r.x + r.w - x - 16, ctl_note);
	r = Rect(r.x, r.y + 52, r.w, r.h - 52);
	if (ctl_tab_now == CTL_MOVE) Draw_Move(r);
	else if (ctl_tab_now == CTL_SHOOT) Draw_Shoot(r, dt);
	else Draw_Team(r);
	PopAlpha(old);
}

// ---------------------------------------------------------------------------
// input

// The weapon under the pointer on a strip, 1-8 (0 none).
static int C_StripAt(int slot)
{
	qwl_rect_t r = ctl_strip[slot];
	if (r.w <= 0) return 0;
	return CTL_WEAPONS - bound(0, (int)((qwl_ui.mx - r.x) / ((r.w + CTL_GAP) / CTL_WEAPONS)), CTL_WEAPONS - 1);   // LG first (C_Strip)
}

// A key pressed while one's wanted: where it goes.
static void C_Took(int key)
{
	ctl_wait_t w = ctl_wait;
	int arg = ctl_wait_arg;
	ctl_wait = WAIT_NONE;
	if (w == WAIT_ACTION) {
		const ctl_action_t *act = arg >= 16 ? &ctl_team[arg - 16] : &ctl_move[arg];
		int old = C_KeyFor(act->cmd, NULL);
		if (old >= 0 && old != key) C_UnbindKey(old);   // the action moves to this key (others on it stay)
		C_BindKey(key, act->cmd);
	}
	else if (w == WAIT_ADD) {
		C_BindKey(key, arg == LIST_FIRE ? "+fire 7" : arg == LIST_SWITCH ? "bind mouse2 +fire 8 3 2 1" : "weapon 7");
	}
	else if (w == WAIT_REKEY && key != arg) {   // the row's bind moves to this key
		char *b = Q_strdup(C_Bind(arg));
		C_BindKey(key, b);
		C_UnbindKey(arg);
		Q_free(b);
	}
	else if (w == WAIT_TARGET) {
		int l, i;
		if (!C_Nameable(key)) {   // its name would break the bind it goes into
			snprintf(ctl_note, sizeof(ctl_note), "%s can't be the key a switch rebinds: pick another.", C_KeyName(key));
			return;
		}
		C_ReadRows();
		for (l = 0; l < LISTS; l++) for (i = 0; i < ctl_nrows[l]; i++) {
			if (l == LIST_SWITCH && ctl_rows[l][i].key == arg) {
				ctl_rows[l][i].target = key;
				C_Write(LIST_SWITCH, &ctl_rows[l][i]);
			}
		}
	}
	UI_Sound(QWL_SND_TICK);
}

// Waiting for a key for this: the chip pressed (id) waits.
static void C_Wait(ctl_wait_t w, int arg, int id)
{
	ctl_wait = w;
	ctl_wait_arg = arg;
	ctl_wait_id = id;
}

void Controls_Blur(void)
{
	if (ctl_focus) C_FieldCommit();
	ctl_wait = WAIT_NONE;
	ctl_sliding = false;
}

qbool Controls_Click(int id)
{
	static const int field_id[4] = { 0, HIT_CSENSF, HIT_CDPI, HIT_CCM };
	if (ctl_eat_click) {   // the mouse button just taken as a key
		ctl_eat_click = false;
		return true;
	}
	if (id == HIT_CHELP) return true;   // the ? only explains, under the pointer
	if (id < QWL_HITS_CONTROLS || id > HIT_CDEL_LAST) {
		Controls_Blur();
		return false;
	}
	if (ctl_focus && id != field_id[ctl_focus]) C_FieldCommit();   // another field too: what was typed stands first
	if (id >= HIT_CTAB0 && id <= HIT_CTAB_LAST) { ctl_tab_now = id - HIT_CTAB0; ctl_wait = WAIT_NONE; }
	else if (id >= HIT_CACT0 && id <= HIT_CACT_LAST) C_Wait(WAIT_ACTION, id - HIT_CACT0, id);
	else if (id >= HIT_CACTX0 && id <= HIT_CACTX_LAST) {
		int a = id - HIT_CACTX0, k;
		if (a >= 16 ? a - 16 < (int)(sizeof(ctl_team) / sizeof(*ctl_team)) : a < (int)(sizeof(ctl_move) / sizeof(*ctl_move))) {   // (the range has room for more than there are)
			k = C_KeyFor(a >= 16 ? ctl_team[a - 16].cmd : ctl_move[a].cmd, NULL);
			if (k >= 0) C_UnbindKey(k);
		}
	}
	else if (id == HIT_CSENS) ctl_sliding = true;
	else if (id == HIT_CSENSF) C_FieldOpen(1);
	else if (id == HIT_CDPI) C_FieldOpen(2);
	else if (id == HIT_CCM) C_FieldOpen(3);
	else if (id == HIT_CINVERT) C_Set("m_pitch", va("%g", -atof(C_Get("m_pitch"))));
	else if (id >= HIT_CHIDE0 && id <= HIT_CHIDE_LAST) {
		C_Set("cl_weaponhide", va("%d", id - HIT_CHIDE0));
		C_Set("cl_weaponhide_axe", "0");   // the shotgun, not the axe
	}
	else if (id >= HIT_CADD0 && id <= HIT_CADD_LAST) C_Wait(WAIT_ADD, id - HIT_CADD0, id);
	else if ((id >= HIT_CKEY0 && id <= HIT_CKEY_LAST) || id >= HIT_CSTRIP0) {   // a row's key, weapons or bin (the strips, then the bins: the last ids)
		int base = id >= HIT_CDEL0 ? HIT_CDEL0 : id >= HIT_CSTRIP0 ? HIT_CSTRIP0 : HIT_CKEY0;
		int slot = id - base, l = slot / CTL_ROWS, i = slot % CTL_ROWS;
		ctl_row_t row;
		C_ReadRows();
		if (i >= ctl_nrows[l]) return true;
		row = ctl_rows[l][i];
		if (base == HIT_CKEY0) C_Wait(WAIT_REKEY, row.key, id);
		else if (base == HIT_CDEL0) C_UnbindKey(row.key);
		else {   // a weapon pressed: out of the list if it's in, else onto its end (a select key: the one)
			int w = C_StripAt(slot), j, at = -1;
			if (!w) return true;
			for (j = 0; j < row.n; j++) if (row.w[j] == w) at = j;
			if (l == LIST_SELECT) { row.n = 1; row.w[0] = w; }
			else if (at >= 0 && row.n > 1) { memmove(&row.w[at], &row.w[at + 1], sizeof(int) * (row.n - at - 1)); row.n--; }
			else if (at < 0 && row.n < CTL_WEAPONS) row.w[row.n++] = w;
			C_Write((ctl_list_t)l, &row);
		}
	}
	else if (id >= HIT_CTGT0) {   // a switch row's target (what's past it: the rows' own, above)
		C_ReadRows();
		if (id - HIT_CTGT0 < ctl_nrows[LIST_SWITCH]) C_Wait(WAIT_TARGET, ctl_rows[LIST_SWITCH][id - HIT_CTGT0].key, id);
	}
	UI_Sound(QWL_SND_TICK);
	return true;
}

qbool Controls_Key(int key, wchar unichar)
{
	if (ctl_wait != WAIT_NONE) {   // the key wanted: any but ESC, which lets it go
		if (key == K_ESCAPE) ctl_wait = WAIT_NONE;
		else C_Took(key);
		return true;
	}
	if (ctl_focus) {
		if (key == K_ENTER || key == KP_ENTER) C_FieldCommit();
		else if (key == K_ESCAPE) ctl_focus = 0;
		else CEditBox_Key(&ctl_field, key, unichar);
		return true;
	}
	if (key == K_MWHEELUP || key == K_MWHEELDOWN) {   // over a list of SHOOTING: it scrolls
		int l;
		for (l = 0; l < LISTS; l++) {
			qwl_rect_t L = ctl_list_rect[l];
			if (L.w > 0 && qwl_ui.mx >= L.x && qwl_ui.mx < L.x + L.w && qwl_ui.my >= L.y && qwl_ui.my < L.y + L.h) {
				UI_ScrollBy(&ctl_col_scroll[l], key == K_MWHEELUP ? -64 : 64);
				return true;
			}
		}
	}
	return false;
}

qbool Controls_Mouse(const mouse_state_t *ms)
{
	if (ms->button_down >= 1) ctl_eat_click = false;   // a new press: an older one's release is past
	if (ctl_wait != WAIT_NONE && ms->button_down >= 1 && ms->button_down <= 8) {
		if (UI_Hover() == ctl_wait_id) {   // pressed on the chip waiting: that button is the key
			C_Took(K_MOUSE1 + ms->button_down - 1);
			ctl_eat_click = ms->button_down == 1;   // only the left one's release would be a click
			return true;
		}
		ctl_wait = WAIT_NONE;   // pressed anywhere else: never mind, the press does what it does
	}
	if (ms->button_up == 1 || !ms->buttons[1]) ctl_sliding = false;
	if (ms->button_down == 1 && ctl_slider.w > 0 && UI_Hover() == HIT_CSENS) ctl_sliding = true;
	if (ctl_sliding && ctl_slider.w > 0) {
		float u = Clamp01((qwl_ui.mx - ctl_slider.x) / ctl_slider.w);
		C_Set("sensitivity", va("%.2f", 0.5f + 19.5f * u));
		return true;
	}
	return false;
}

void Controls_Persist(qwl_persist_t *p)
{
	PERSIST(p, ctl_saved);
	PERSIST(p, ctl_snapped);
	PERSIST(p, ctl_touched);
	PERSIST(p, ctl_aliases);
	PERSIST(p, ctl_naliases);
	PERSIST(p, ctl_tab_now);
	PERSIST(p, ctl_col_scroll);
}

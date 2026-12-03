/*
QWLeague screen — SET UP YOUR QUAKE's CONTROLS tab, in three tabs of its own:

- MOVEMENT & MOUSE: forward / back / left / right / jump / rocket jump as
  keycaps in WASD's shape, and orb mode's orb where E is; sensitivity (a slider, a field), a cm/360 helper
  from the mouse's DPI, invert.
- SHOOTING: YOUR KEYS as tiles: the keys that fire (+fire and a weapon
  priority list: the first one you have that can fire), the keys that switch
  what another key fires (bind <key> +fire ...: LMB rockets, RMB rebound by
  Q / X ...), the keys that only select a weapon (weapon n), and back to the
  shotgun after firing; the key picked beside them, its weapons a grid of the
  game's own models.
- TEAM MESSAGES: report, took, safe, help, coming, lost, a card each: its
  key and an example of what the team reads.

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

#define CTL_KEYS    QWL_HOST_KEYS
#define CTL_ROWS    12    // a list's rows at most
#define CTL_WEAPONS 8
#define CTL_TILES_MIN 4   // YOUR KEYS' tiles a row: as few as fit...
#define CTL_TILES_MAX 8   // ...this many at most (then it scrolls)
#define CTL_TILE_H    84.0f   // a tile at its tallest

enum { CTL_MOVE, CTL_SHOOT, CTL_TEAM, CTL_TABS };

enum {
	HIT_CACT0 = QWL_HITS_CONTROLS, HIT_CACT_LAST = HIT_CACT0 + 31,           // an action's key (movement 0-15, team messages 16-31)
	HIT_CACTX0, HIT_CACTX_LAST = HIT_CACTX0 + 31,        // ...unbound
	HIT_CSENS, HIT_CSENSF, HIT_CDPI, HIT_CCM, HIT_CINVERT,
	HIT_CHIDE0, HIT_CHIDE_LAST = HIT_CHIDE0 + 2,          // back to the shotgun: never, always, in 4on4 (cl_weaponhide 0 1 2)
	HIT_CADD0, HIT_CADD_LAST = HIT_CADD0 + 2,            // add a fire / switch / select key
	HIT_CGRID,                                           // the picked key's weapons (which one: from where it's pressed)
	HIT_CHELP0, HIT_CHELP_LAST = HIT_CHELP0 + 2,          // a heading's ?: what that kind of key is (under the pointer; pressed, it stays)
	HIT_CKEY0, HIT_CKEY_LAST = HIT_CKEY0 + 3 * CTL_ROWS - 1,       // a row's key (pressed: another)
	HIT_CTGT0, HIT_CTGT_LAST = HIT_CTGT0 + CTL_ROWS - 1,           // a switch row's target key
	HIT_CTILE0, HIT_CTILE_LAST = HIT_CTILE0 + 3 * CTL_ROWS - 1,    // a key in YOUR KEYS: picked
	HIT_CDEL0, HIT_CDEL_LAST = HIT_CDEL0 + 3 * CTL_ROWS - 1        // a row's key unbound
};
typedef char ctl_hits_fit[(int)HIT_CDEL_LAST < (int)QWL_HITS_LOOKS ? 1 : -1];   // its ids stay under LOOKS' (qwl_page_setup.h)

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
	{ "ORB", "cmd orb" },   // orb mode's: throw the orb, or teleport to it (KTX's k_orb; the HUD's orb shows the key)
};
static const ctl_action_t ctl_team[] = {
	{ "REPORT", "tp_msgreport" }, { "TOOK", "tp_msgtook" }, { "SAFE", "tp_msgsafe" },
	{ "HELP", "tp_msghelp" }, { "COMING", "tp_msgcoming" }, { "LOST", "tp_msglost" },
};
// ...each one's when, and what the team reads (tp_msgs.c, a typical one): its
// word in the game's colour for it, then the rest.
typedef struct { const char *when, *word, *rest; } ctl_call_t;
static const ctl_call_t ctl_call[] = {
	{ "Where you are, what you have.", "", "ra:150/100 rl:12 [quad]" },
	{ "The item you just picked up.", "", "took ra [ra]" },
	{ "No enemy where you are.", "safe", " [quad] ra/rl" },
	{ "Enemies here: come.", "help", " [quad] 2" },
	{ "On your way.", "coming", " [ya]" },
	{ "Died here, or lost it.", "lost", " [quad]" },
};
#define CTL_CALLS ((int)(sizeof(ctl_team) / sizeof(*ctl_team)))
typedef char ctl_calls_fit[(int)(sizeof(ctl_call) / sizeof(*ctl_call)) == CTL_CALLS ? 1 : -1];
#define CTL_MOVES ((int)(sizeof(ctl_move) / sizeof(*ctl_move)))

static const char *const ctl_weapon[CTL_WEAPONS] = { "AXE", "SG", "SSG", "NG", "SNG", "GL", "RL", "LG" };
static const char *const ctl_weapon_name[CTL_WEAPONS] = {
	"Axe", "Shotgun", "Super shotgun", "Nailgun", "Super nailgun", "Grenade launcher", "Rocket launcher", "Lightning gun",
};
// The weapons as the game has them, from the player's paks: the ones lying in
// a map; the axe and the shotgun never lie in one, so the ones in your hands.
static const char *const ctl_weapon_model[CTL_WEAPONS] = {
	"progs/v_axe.mdl", "progs/v_shot.mdl", "progs/g_shot.mdl", "progs/g_nail.mdl",
	"progs/g_nail2.mdl", "progs/g_rock.mdl", "progs/g_rock2.mdl", "progs/g_light.mdl",
};
// ...each brought to one size: a model is fitted to its own bounds (the two
// in your hands to the view round them), so a short one looks small
static const float ctl_weapon_zoom[CTL_WEAPONS] = { 1.5f, 1.9f, 1.0f, 1.05f, 1.1f, 1.0f, 1.0f, 1.05f };
// Under the pointer while a key's waited for.
static const char ctl_wait_tip[] = "Press a key, or click here with the mouse button you want. ESC, or a click anywhere else: never mind.";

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
#define CTL_FIELD_MAX 12                     // ...its text at most (a number: %g's six digits are kept of it)
TRANSIENT static qbool ctl_sliding;
TRANSIENT static qwl_rect_t ctl_slider, ctl_grid;   // the slider; the picked key's weapons, where drawn
TRANSIENT static ctl_row_t ctl_rows[LISTS][CTL_ROWS];
TRANSIENT static int  ctl_help = -1;        // the heading whose ? was pressed: its explanation stays up till the next press (-1 none)
TRANSIENT static int  ctl_open = -1;         // the SHOOTING key picked (its slot: list * CTL_ROWS + row), -1 none: the first there is
TRANSIENT static int  ctl_nrows[LISTS];
TRANSIENT static qwl_rect_t ctl_keys_rect;   // SHOOTING's YOUR KEYS, where the wheel scrolls it...
static qwl_scroll_t ctl_keys_scroll;         // ...scrolled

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
	return QWL_Host_Binding(k);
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
	// cppcheck-suppress arrayIndexOutOfBoundsCond ; k is in range: checked against CTL_KEYS, ctl_touched's size
	ctl_touched[k] = true;
	Key_SetBinding(k, cmd);
}

static void C_UnbindKey(int k)
{
	if (k < 0 || k >= CTL_KEYS) return;
	// cppcheck-suppress arrayIndexOutOfBoundsCond ; k is in range: checked against CTL_KEYS, ctl_touched's size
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
	for (k = 0; k < CTL_KEYS; k++) ctl_saved[k] = QWL_Host_Binding(k)[0] ? Q_strdup(QWL_Host_Binding(k)) : NULL;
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

// A row's fire command, in one static buffer (till the next call): main thread.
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
	CEditBox_Init(&ctl_field, 40, CTL_FIELD_MAX);
	// (within its max: a paste fits; a longer number's digits past it are noise)
	strlcpy(ctl_field.text, which == 1 ? C_Get("sensitivity") : which == 2 ? va("%g", ctl_dpi) : va("%.1f", C_Cm360()),
	        min(sizeof(ctl_field.text), (size_t)CTL_FIELD_MAX + 1));
	ctl_field.pos = (unsigned)strlen(ctl_field.text);
}

// What was typed stands: a number, else the field as it was.
static void C_FieldCommit(void)
{
	float v = (float)atof(ctl_field.text), yaw = (float)atof(C_Get("m_yaw"));
	if (v > 0 && isfinite(v)) {   // ("inf" typed: the field as it was)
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
	UI_TextBox(Rect(r.x + 14, r.y, 0, r.h), t, HA_LEFT, VA_MIDDLE, "BACK TO SHOTGUN");
	for (i = 2; i >= 0; i--) {   // right to left: the chips end at the row's right edge
		x -= w[i];
		C_Chip(Rect(x, r.y + 5, w[i], r.h - 10), HIT_CHIDE0 + i, name[i], now == i);
		x -= 4;
	}
	if (UI_Hover() == HIT_CHIDE0 || UI_Hover() == HIT_CHIDE0 + 1)
		UI_Tooltip("After firing, whether you switch back to the shotgun.");
	if (UI_Hover() == HIT_CHIDE0 + 2)
		UI_Tooltip("Only on deathmatch 1 servers, which is 4on4: there you drop the weapon you hold when you die. Duels and 2on2 are deathmatch 3.");
}

// A numeric field: as set, or being typed in.
static void C_Field(qwl_rect_t r, int id, int which, const char *shown)
{
	UI_TextFieldFill("rr-surface");   // a well in its card
	if (ctl_focus == which) UI_TextField(id, r, &ctl_field, NULL, true, FIELD_PLAIN);
	else {
		CEditBox e;
		CEditBox_Init(&e, 40, 12);
		strlcpy(e.text, shown, sizeof(e.text));
		UI_TextField(id, r, &e, NULL, false, FIELD_PLAIN);
	}
}

// A card in r, as PLAYER's are: its box, its title and the line under it.
// What's left for its content.
// (line NULL: none, the content closer)
static qwl_rect_t C_Card(qwl_rect_t r, const char *title, const char *line)
{
	qwl_rect_t in = RInset(r, 20);
	float head = line ? 56 : 38;
	UI_Box(r, COL_ROW);
	UI_TextAt(in.x, in.y, THead(18, COL_WHITE), title);
	if (line) UI_TextFit(in.x, in.y + 26, TBody(11, COL_FG_DIM), in.w, line);
	return Rect(in.x, in.y + head, in.w, in.h - head);
}

// An action's key as a keycap in r (action a): the key on it, big (waiting:
// PRESS A KEY), what it does along its foot, +n when more keys do it too; its
// side under it, pressed in a little under the pointer. Bound, the bin shows
// on its corner under the pointer.
static void C_Keycap(qwl_rect_t r, int a, const ctl_action_t *act)
{
	const float depth = 6;
	int more, key = QWL_Host_KeyFor(act->cmd, &more), id = HIT_CACT0 + a, del = HIT_CACTX0 + a;
	qbool waiting = ctl_wait == WAIT_ACTION && ctl_wait_arg == a, hot = UI_Hover() == id || UI_Hover() == del;
	qwl_rect_t cap = Rect(r.x, r.y + (hot && !waiting ? 2 : 0), r.w, r.h - depth);
	const char *name = waiting ? "PRESS A KEY" : key >= 0 ? UI_Upper(Key_KeynumToString(key)) : "UNBOUND";
	qwl_text_t kt = THead(24, waiting || key >= 0 ? COL_WHITE : COL_FG_DIM), lt = TLabel(8, waiting ? COL_WHITE : COL_FG_2);
	lt.track = 0.2f;
	if (UI_TextWidth(kt, name) > cap.w - 20) kt = THead(15, kt.color);   // MOUSEWHEELUP, PRESS A KEY
	UI_NineSlice(Rect(r.x, r.y + depth, r.w, r.h - depth), 10, waiting ? "rr-accent-dim" : "rr-bg", 1.0f);   // its side
	UI_NineSlice(cap, 10, waiting ? "rr-accent" : hot ? "rr-surface-hi" : "rr-surface", 1.0f);
	UI_TextBox(Rect(cap.x, cap.y, cap.w, cap.h - (act->label[0] ? 22 : 0)), kt, HA_CENTER, VA_MIDDLE, name);
	UI_TextBox(Rect(cap.x, cap.y + cap.h - 28, cap.w, 20), lt, HA_CENTER, VA_MIDDLE, act->label);
	if (more && !waiting) UI_TextAt(cap.x + 10, cap.y + 8, TBody(10, COL_FG_DIM), va("+%d", more));
	UI_Region(id, r);
	if (key >= 0 && hot && !waiting) UI_UnbindButton(Rect(cap.x + cap.w - 30, cap.y + 4, 26, 26), del);
	if (waiting && UI_Hover() == id) UI_Tooltip(ctl_wait_tip);
}

// MOVEMENT: the keys as on a keyboard, WASD's shape: FORWARD over LEFT / BACK
// / RIGHT, JUMP the space bar under them, ROCKET JUMP beside it, ORB where E
// is (beside FORWARD, over RIGHT).
static void C_MoveKeys(qwl_rect_t c)
{
	const float w = 128, h = 100, gap = 12;
	float x = c.x + (c.w - 3 * w - 2 * gap) / 2, y = c.y + (c.h - 3 * h - 2 * gap) / 2;
	C_Keycap(Rect(x + w + gap, y, w, h), 0, &ctl_move[0]);   // FORWARD
	C_Keycap(Rect(x + 2 * (w + gap), y, w, h), 6, &ctl_move[6]);   // ORB
	y += h + gap;
	C_Keycap(Rect(x, y, w, h), 2, &ctl_move[2]);             // LEFT
	C_Keycap(Rect(x + w + gap, y, w, h), 1, &ctl_move[1]);   // BACK
	C_Keycap(Rect(x + 2 * (w + gap), y, w, h), 3, &ctl_move[3]);   // RIGHT
	y += h + gap;
	C_Keycap(Rect(x, y, 2 * w + gap, h), 4, &ctl_move[4]);   // JUMP
	C_Keycap(Rect(x + 2 * (w + gap), y, w, h), 5, &ctl_move[5]);   // ROCKET JUMP
}

// MOUSE: the sensitivity (a slider 0.5 - 20, the value typed for the fine
// end), the same as a full turn from the mouse's DPI, inverted or not.
static void C_Mouse(qwl_rect_t c)
{
	float y = c.y, sens = (float)atof(C_Get("sensitivity")), half = (c.w - 16) / 2;
	qwl_rect_t track = Rect(c.x, y + 22 + 18, c.w - 140, 8);
	float u = Clamp01((sens - 0.5f) / 19.5f);
	C_Label(c.x, y, "SENSITIVITY");
	UI_NineSlice(track, 4, "rr-surface", 1.0f);
	UI_NineSlice(Rect(track.x, track.y, max(8.0f, track.w * u), track.h), 4, "rr-accent", 1.0f);
	UI_Circle(track.x + track.w * u, track.y + 4, 11, COL_WHITE);
	ctl_slider = track;
	UI_Region(HIT_CSENS, Rect(track.x - 12, y + 22, track.w + 24, 44));
	C_Field(Rect(c.x + c.w - 120, y + 22, 120, 44), HIT_CSENSF, 1, C_Get("sensitivity"));
	y += 100;

	C_Label(c.x, y, "MOUSE DPI");
	C_Field(Rect(c.x, y + 20, half, 44), HIT_CDPI, 2, va("%g", ctl_dpi));
	C_Label(c.x + half + 16, y, "CM FOR A FULL TURN");
	C_Field(Rect(c.x + half + 16, y + 20, half, 44), HIT_CCM, 3, va("%.1f", C_Cm360()));
	y += 76;
	UI_Paragraph(c.x, y, TBody(12, COL_FG_DIM), c.w, 18,
	             "Give your mouse's DPI and how far you want to move it for a full turn: the sensitivity follows. "
	             "Or set the sensitivity: the turn follows.");
	C_Switch(Rect(c.x, c.y + c.h - 40, c.w, 40), HIT_CINVERT, "INVERT MOUSE", atof(C_Get("m_pitch")) < 0);
}

static void Draw_Move(qwl_rect_t r)
{
	qwl_rect_t left = RCutLeft(&r, (r.w - 20) / 2, 20);
	C_MoveKeys(C_Card(left, "MOVEMENT", "Click a key, then press the one you want on it."));
	C_Mouse(C_Card(r, "MOUSE", "How fast your mouse turns you."));
}

static int C_GridAt(void);

// Weapon wn (1-8) standing in cell, the game's own model, side on: lit, else
// a dark figure (lighter under the pointer); hot, turning.
static void C_Weapon(qwl_rect_t cell, int wn, qbool lit, qbool hot)
{
	float yaw = (hot ? (float)fmod(UI_AnimTime() * 90.0, 360.0) : 0), h = min(cell.w * 0.9f, cell.h * 1.6f), zoom = ctl_weapon_zoom[wn - 1];
	UI_ModelSample(1);   // many on the page: each at the screen's pixels
	if (!UI_Model(cell.x + cell.w / 2, cell.y + cell.h / 2 + h * 0.2f, h, ctl_weapon_model[wn - 1], yaw, 15, zoom,
	              lit ? COL_WHITE : hot ? COL_FG_DIM : COL_SURFACE_3, lit ? 1.0f : 0.0f, NULL, 1.0f)) {   // not loaded (yet): its name
		UI_TextBox(cell, TLabel(8, lit ? COL_WHITE : COL_FG_DIM), HA_CENTER, VA_MIDDLE, ctl_weapon[wn - 1]);
	}
}

// The grid's weapons, the best first: LG to the axe, four to a row.
#define CTL_GRID_COLS 4
static int C_GridWeapon(int cell)
{
	return CTL_WEAPONS - cell;
}

// The switch keys that set what fire key `key` fires: "C, F, Q" ("" none);
// one static buffer (till the next call): main thread.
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

// A key's tile in YOUR KEYS (list l, its i-th) in t, a keycap: the key, its
// first weapon under it (a switch: the key it sets over that), +n when it
// has more; picked, lit and ringed.
static void C_KeyTile(qwl_rect_t t, ctl_list_t l, int i)
{
	const ctl_row_t *k = &ctl_rows[l][i];
	int slot = l * CTL_ROWS + i, n = l == LIST_SELECT ? min(k->n, 1) : k->n;
	qbool picked = ctl_open == slot, hot = UI_Hover() == HIT_CTILE0 + slot;
	qwl_rect_t cap = Rect(t.x, t.y, t.w, t.h - 4), art;
	qwl_text_t kt = THead(15, COL_WHITE), st = TLabel(7, COL_FG_DIM);
	st.track = 0.15f;
	UI_NineSlice(Rect(t.x, t.y + 4, t.w, t.h - 4), 8, "rr-bg", 1.0f);   // its side
	UI_NineSlice(cap, 8, picked ? "rr-surface-3" : hot ? "rr-surface-2" : "rr-surface", 1.0f);
	if (picked) UI_NineSlice(RInset(cap, -1), 8, "rim-accent", 1.0f);
	UI_TextBox(Rect(cap.x + 4, cap.y + 4, cap.w - 8, 24), kt, HA_CENTER, VA_MIDDLE, C_KeyName(k->key));
	art = Rect(cap.x + 8, cap.y + 30, cap.w - 16, cap.h - 36);
	if (l == LIST_SWITCH) {
		UI_TextBox(Rect(cap.x, art.y - 2, cap.w, 12), st, HA_CENTER, VA_MIDDLE, va("SETS %s", C_KeyName(k->target)));
		art.y += 12;
		art.h -= 12;
	}
	if (n) C_Weapon(art, k->w[0], true, false);
	if (n > 1) UI_TextBox(Rect(cap.x, cap.y + cap.h - 18, cap.w - 6, 14), TBody(10, COL_FG_DIM), HA_RIGHT, VA_MIDDLE, va("+%d", n - 1));
	UI_Region(HIT_CTILE0 + slot, t);
}

// A section's last tile: + to add a key of list l (waiting: PRESS A KEY).
static void C_AddTile(qwl_rect_t t, ctl_list_t l)
{
	qbool waiting = ctl_wait == WAIT_ADD && ctl_wait_arg == (int)l, hot = UI_Hover() == HIT_CADD0 + l;
	qwl_text_t pt = waiting ? THead(12, COL_WHITE) : THead(26, hot ? COL_WHITE : COL_FG_DIM);
	qwl_rect_t cap = Rect(t.x, t.y, t.w, t.h - 4);
	UI_NineSlice(cap, 8, waiting ? "rr-accent" : hot ? "rr-surface-hi" : "rr-surface", 1.0f);
	UI_TextBox(cap, pt, HA_CENTER, VA_MIDDLE, waiting ? "PRESS A KEY" : "+");
	UI_Region(HIT_CADD0 + l, t);
	if (hot) UI_Tooltip(waiting ? ctl_wait_tip
	                            : l == LIST_FIRE ? "Add a fire key" : l == LIST_SWITCH ? "Add a switch key" : "Add a select key");
}

// List l's heading at (x, y) and its ?: what that kind of key is,
// under the pointer or pressed (it stays till the next press).
static void C_ListHead(ctl_list_t l, float x, float y)
{
	static const char *const head[LISTS] = { "FIRE", "SWITCH", "SELECT" };
	static const char *const help[LISTS] = {
		"A fire key shoots. It tries its weapons in order and fires the first one you have, with ammo: "
		"MOUSE1 set to rocket launcher, then lightning gun, fires rockets when you have them, else the lightning gun.",
		"A switch key changes what another key fires. Bind Q to set MOUSE2 to the rocket launcher, "
		"and after you press Q, MOUSE2 fires rockets until another switch key changes it. "
		"One fire button, and your other keys pick what it fires.",
		"A select key only takes a weapon out, without firing it: press 7 and you're holding the rocket launcher, "
		"then fire it with your fire key.",
	};
	qwl_text_t ht = THead(17, COL_WHITE);
	qwl_rect_t q = Rect(x + UI_TextWidth(ht, head[l]) + 10, y + 4, 20, 20);   // the ? on the heading's middle
	qbool up = UI_Hover() == HIT_CHELP0 + l || ctl_help == (int)l;
	UI_TextBox(Rect(x, y, 0, 28), ht, HA_LEFT, VA_MIDDLE, head[l]);
	UI_Circle(q.x + 10, q.y + 10, 10, up ? COL_FG_2 : COL_FG_DIM);
	UI_TextBox(q, TBody(12, COL_ROW), HA_CENTER, VA_MIDDLE, "?");
	UI_Region(HIT_CHELP0 + l, q);
	if (up) UI_TooltipAt(help[l], q);
}

// A section's rows of tiles at cols a row: its keys and the + tile.
static int C_TileRows(ctl_list_t l, int cols)
{
	return (ctl_nrows[l] + cols) / cols;
}

// YOUR KEYS in c: the fire, switch and select keys under their headings, as
// tiles, as many to a row as it takes for all of them to fit (scrolled only
// past that); each section's last tile adds one. BACK TO SHOTGUN at its foot.
static void C_KeyList(qwl_rect_t c, float dt)
{
	const float gap = 8, hh = 34, sect = 14, hide_h = 40;
	qwl_rect_t list = Rect(c.x, c.y, c.w, c.h - hide_h - 16);
	qwl_scroll_t *sc = &ctl_keys_scroll;
	float tw = 0, th = 0, total = 0, y;
	int l, i, cols;
	for (cols = CTL_TILES_MIN; ; cols++) {   // the fewest a row that fits (the most: scrolled)
		tw = (list.w - (cols - 1) * gap) / cols;
		th = min(CTL_TILE_H, tw * 0.8f);
		for (total = 0, l = 0; l < LISTS; l++) total += hh + C_TileRows((ctl_list_t)l, cols) * (th + gap) + sect;
		if (total <= list.h || cols == CTL_TILES_MAX) break;
	}
	sc->max = max(0.0f, total - list.h);
	sc->to = bound(0, sc->to, sc->max);
	UI_ScrollStep(sc, dt);
	ctl_keys_rect = list;
	UI_ClipBegin(RInset(list, -3));   // room for a picked tile's ring
	UI_HitBounds(list);   // a tile scrolled half out is pressable only where it shows
	y = list.y - sc->pos;
	for (l = 0; l < LISTS; l++) {
		C_ListHead((ctl_list_t)l, list.x, y);
		y += hh;
		for (i = 0; i <= ctl_nrows[l]; i++) {
			qwl_rect_t t = Rect(list.x + (i % cols) * (tw + gap), y + (i / cols) * (th + gap), tw, th);
			if (i < ctl_nrows[l]) C_KeyTile(t, (ctl_list_t)l, i);
			else C_AddTile(t, (ctl_list_t)l);
		}
		y += C_TileRows((ctl_list_t)l, cols) * (th + gap) + sect;
	}
	UI_HitBoundsEnd();
	UI_ClipEnd();
	if (sc->max > 0) {
		float bh = list.h * list.h / (list.h + sc->max), by = list.y + (list.h - bh) * sc->pos / sc->max;
		UI_NineSlice(Rect(list.x + list.w + 6, by, 4, bh), 2, "rr-white", 0.18f);
	}
	C_HideRow(Rect(c.x, c.y + c.h - hide_h, c.w, hide_h));
}

// The picked key's weapons in r, a tile each, four to a row, the best first:
// those it uses lit, with their place in its order (a select key: the one).
static void C_Grid(qwl_rect_t r, ctl_list_t l, const ctl_row_t *k)
{
	const float gap = 12;
	int c, j;
	ctl_grid = r;
	for (c = 0; c < CTL_WEAPONS; c++) {
		qwl_rect_t t = RCell(r, CTL_GRID_COLS, CTL_WEAPONS / CTL_GRID_COLS, gap, c);
		int wn = C_GridWeapon(c), at = -1;
		qbool hot = UI_Hover() == HIT_CGRID && C_GridAt() == wn;
		qwl_text_t nt = TLabel(9, COL_FG_DIM);
		nt.track = 0.2f;
		for (j = 0; j < k->n; j++) if (k->w[j] == wn) at = j;
		if (l == LIST_SELECT && at > 0) at = -1;
		if (at >= 0) nt.color = COL_WHITE;
		UI_NineSlice(t, 10, at >= 0 ? (hot ? "rr-surface-3" : "rr-surface-2") : hot ? "rr-surface-hi" : "rr-surface", 1.0f);
		if (at >= 0) UI_NineSlice(RInset(t, -1), 10, "rim-accent", 1.0f);
		UI_ClipBegin(RInset(t, 2));   // turning, the long ones stay in their tile
		C_Weapon(Rect(t.x + 12, t.y + 10, t.w - 24, t.h - 44), wn, at >= 0, hot);
		UI_ClipEnd();
		UI_TextBox(Rect(t.x, t.y + t.h - 32, t.w, 22), nt, HA_CENTER, VA_MIDDLE, UI_Upper(ctl_weapon_name[wn - 1]));
		if (at >= 0 && l != LIST_SELECT) {   // its place in the order
			UI_Circle(t.x + 20, t.y + 20, 11, COL_ACCENT);
			UI_TextBox(Rect(t.x + 9, t.y + 9, 22, 22), THead(13, COL_WHITE), HA_CENTER, VA_MIDDLE, va("%d", at + 1));
		}
	}
	UI_Region(HIT_CGRID, r);   // one for the eight: the weapon's worked out from where it's pressed
}

// The picked key in c: the key, big (pressed: another), what it does in
// words (a switch: the key it sets, pressed: another), REMOVE; its weapons
// under that, and how to pick them.
static void C_KeyEdit(qwl_rect_t c, ctl_list_t l, int i)
{
	const ctl_row_t *k = &ctl_rows[l][i];
	int slot = l * CTL_ROWS + i;
	qbool waiting = ctl_wait == WAIT_REKEY && ctl_wait_arg == k->key;
	qwl_rect_t key = Rect(c.x, c.y, 150, 56);
	qwl_text_t kt = THead(22, COL_WHITE), st = THead(15, COL_FG_2);
	float x = key.x + key.w + 18, cy = key.y + key.h / 2;
	const char *also = l == LIST_FIRE ? C_SwitchesOf(k->key) : "";
	if (waiting) kt = THead(14, COL_WHITE);
	UI_NineSlice(Rect(key.x, key.y + 5, key.w, key.h), 10, waiting ? "rr-accent-dim" : "rr-bg", 1.0f);   // its side
	UI_NineSlice(key, 10, waiting ? "rr-accent" : UI_Hover() == HIT_CKEY0 + slot ? "rr-surface-3" : "rr-surface-2", 1.0f);
	UI_TextBox(key, kt, HA_CENTER, VA_MIDDLE, waiting ? "PRESS A KEY" : C_KeyName(k->key));
	UI_Region(HIT_CKEY0 + slot, key);
	if (UI_Hover() == HIT_CKEY0 + slot && !waiting) UI_Tooltip("Click, then press another key for it.");
	if (l == LIST_SWITCH) {   // SETS [MOUSE2] TO FIRE
		qwl_rect_t tg = Rect(0, cy - 20, 110, 40);
		qbool tw = ctl_wait == WAIT_TARGET && ctl_wait_arg == k->key;
		x += UI_TextAt(x, cy - 8, st, "SETS") + 12;
		tg.x = x;
		UI_KeyChip(tg, HIT_CTGT0 + i, k->target, tw);
		if (C_TargetClash(k->target)) UI_Circle(tg.x + tg.w - 6, tg.y + 6, 4, COL_GOLD);
		x += tg.w + 12;
		UI_TextAt(x, cy - 8, st, "TO FIRE");
	}
	else UI_TextAt(x, cy - 8, st, l == LIST_SELECT ? "TAKES OUT" : also[0] ? va("FIRES  -  CHANGED BY %s", also) : "FIRES");
	UI_Button(HIT_CDEL0 + slot, Rect(c.x + c.w - 120, key.y + 8, 120, 40), BTN_MUTED, "REMOVE", 0);
	UI_TextBox(Rect(c.x, c.y + c.h - 18, c.w, 18), TBody(12, COL_FG_DIM), HA_CENTER, VA_MIDDLE,
	           l == LIST_SELECT ? "Click the weapon it takes out." : "Click weapons in the order it tries them. Again to take one out.");
	C_Grid(Rect(c.x, key.y + key.h + 20, c.w, c.h - key.h - 20 - 30), l, k);
}

// The key picked, if it's still there; else the first there is (fire keys
// first). False: none at all.
static qbool C_Picked(ctl_list_t *l, int *i)
{
	int k;
	if (ctl_open >= 0 && ctl_open % CTL_ROWS < ctl_nrows[ctl_open / CTL_ROWS]) {
		*l = (ctl_list_t)(ctl_open / CTL_ROWS);
		*i = ctl_open % CTL_ROWS;
		return true;
	}
	for (k = 0; k < LISTS; k++) {
		if (ctl_nrows[k]) {
			ctl_open = k * CTL_ROWS;
			*l = (ctl_list_t)k;
			*i = 0;
			return true;
		}
	}
	return false;
}

// SHOOTING: YOUR KEYS on the left as tiles, the key picked from them on the
// right, its weapons big.
static void Draw_Shoot(qwl_rect_t r, float dt)
{
	static const char *const title[LISTS] = { "FIRE KEY", "SWITCH KEY", "SELECT KEY" };
	qwl_rect_t left = RCutLeft(&r, (r.w - 20) / 2, 20);   // the two cards as wide
	ctl_list_t l;
	int i;

	C_ReadRows();
	for (i = 0; i < CTL_WEAPONS; i++) UI_PreloadModel(ctl_weapon_model[i]);
	C_KeyList(C_Card(left, "YOUR KEYS", NULL), dt);
	if (C_Picked(&l, &i)) C_KeyEdit(C_Card(r, title[l], NULL), l, i);
	else UI_TextBox(C_Card(r, "NO KEYS YET", NULL), TBody(13, COL_FG_DIM), HA_CENTER, VA_MIDDLE,
	                "Add a fire key on the left: the key you shoot with.");
}

// A team message's colour: the game's for its word (safe green, help
// yellow, lost red), else white.
static color_t C_CallColor(const char *word)
{
	if (!strcmp(word, "safe")) return COL_WIN_BRIGHT;
	if (!strcmp(word, "help")) return COL_GOLD;
	if (!strcmp(word, "lost")) return COL_LOSS;
	return COL_WHITE;
}

// Team message a in t: its name big in its colour, when you'd send it, its
// key, and the line your team reads from it.
static void C_Call(qwl_rect_t t, int a)
{
	const ctl_call_t *c = &ctl_call[a];
	const ctl_action_t blank = { "", ctl_team[a].cmd };   // the name's over it already
	qwl_rect_t in = RInset(t, 24), zone = Rect(in.x, in.y + 74, in.w, in.h - 74), well;
	float kh = min(112.0f, zone.h), kw = 150, x;
	qwl_text_t who = TBody(14, COL_TEAM2), say = TBody(14, C_CallColor(c->word)), rest = TBody(14, COL_WHITE);

	UI_Box(t, COL_ROW);
	UI_TextAt(in.x, in.y, THead(30, C_CallColor(c->word)), ctl_team[a].label);
	UI_TextFit(in.x, in.y + 42, TBody(13, COL_FG_DIM), in.w, c->when);
	C_Keycap(Rect(zone.x, zone.y + (zone.h - kh) / 2, kw, kh), 16 + a, &blank);

	well = Rect(zone.x + kw + 16, zone.y + (zone.h - 52) / 2 + 6, zone.w - kw - 16, 52);   // (with EXAMPLE over it, centred on the key)
	C_Label(well.x + 2, well.y - 18, "EXAMPLE");
	UI_NineSlice(well, 10, "rr-bg", 1.0f);
	UI_ClipBegin(well);
	x = well.x + 14;
	UI_TextBox(Rect(x, well.y, 0, well.h), who, HA_LEFT, VA_MIDDLE, "Player 1: ");
	x += UI_TextWidth(who, "Player 1: ");
	UI_TextBox(Rect(x, well.y, 0, well.h), say, HA_LEFT, VA_MIDDLE, c->word);
	x += UI_TextWidth(say, c->word);
	UI_TextBox(Rect(x, well.y, 0, well.h), rest, HA_LEFT, VA_MIDDLE, c->rest);
	UI_ClipEnd();
}

// TEAM MESSAGES: the six, three to a row, the page's width.
static void Draw_Team(qwl_rect_t r)
{
	const float gap = 20, w = (r.w - 2 * gap) / 3, h = (r.h - gap) / 2;
	int a;
	for (a = 0; a < CTL_CALLS; a++)
		C_Call(Rect(r.x + (a % 3) * (w + gap), r.y + (a / 3) * (h + gap), w, h), a);
}

// The step's own tabs, on the shell's sub-bar (as SETTINGS' groups are).
const char *Controls_TabLabel(int i)
{
	return i >= 0 && i < CTL_TABS ? ctl_tab[i] : NULL;
}

int Controls_TabNow(void)
{
	return ctl_tab_now;
}

void Controls_Tab(int i)
{
	if (i < 0 || i >= CTL_TABS || i == ctl_tab_now) return;
	if (ctl_focus) C_FieldCommit();   // what was typed stands first
	ctl_tab_now = i;
	ctl_wait = WAIT_NONE;
	Sound_Play(QWL_SND_TICK);
}

void Controls_Draw(qwl_rect_t r, float dt)
{
	float old = PushAlpha(HeaderIn(3, 0.05f, 0.5f));
	ctl_grid.w = 0;
	ctl_keys_rect.w = 0;
	ctl_slider.w = 0;
	if (ctl_note[0]) UI_TextFit(r.x, r.y, TBody(12, COL_FG_DIM), r.w, ctl_note);   // (its line kept, so nothing moves when it shows)
	r = Rect(r.x, r.y + 28, r.w, r.h - 28);
	if (ctl_tab_now == CTL_MOVE) Draw_Move(r);
	else if (ctl_tab_now == CTL_SHOOT) Draw_Shoot(r, dt);
	else Draw_Team(r);
	PopAlpha(old);
}

// ---------------------------------------------------------------------------
// input

// The weapon under the pointer on the picked key's grid, 1-8 (0 none).
static int C_GridAt(void)
{
	qwl_rect_t r = ctl_grid;
	int col, row, rows = CTL_WEAPONS / CTL_GRID_COLS;
	if (r.w <= 0 || r.h <= 0) return 0;
	col = bound(0, (int)((qwl_ui.mx - r.x) / (r.w / CTL_GRID_COLS)), CTL_GRID_COLS - 1);
	row = bound(0, (int)((qwl_ui.my - r.y) / (r.h / rows)), rows - 1);
	return C_GridWeapon(row * CTL_GRID_COLS + col);
}

// A key pressed while one's wanted: where it goes.
static void C_Took(int key)
{
	ctl_wait_t w = ctl_wait;
	int arg = ctl_wait_arg;
	ctl_wait = WAIT_NONE;
	if (w == WAIT_ACTION) {
		const ctl_action_t *act = arg >= 16 ? &ctl_team[arg - 16] : &ctl_move[arg];
		int old = QWL_Host_KeyFor(act->cmd, NULL);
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
	Sound_Play(QWL_SND_TICK);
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

// SHOOTING's key at slot (list * CTL_ROWS + row), read afresh; NULL when
// there's none there (any more). Borrowed till the rows are read again.
static const ctl_row_t *C_SlotRow(int slot)
{
	int l = slot / CTL_ROWS, i = slot % CTL_ROWS;
	if (slot < 0 || l >= LISTS) return NULL;
	C_ReadRows();
	return i < ctl_nrows[l] ? &ctl_rows[l][i] : NULL;
}

// A press on SHOOTING's own (id from HIT_CGRID on): a weapon of the picked
// key, a heading's ?, a key, its target, its tile, REMOVE. The ids in order:
// each branch takes the next range.
static void C_ClickShoot(int id)
{
	if (id == HIT_CGRID) {   // a weapon of the key picked: out of its list if it's in, else onto its end (a select key: the one)
		ctl_list_t l;
		int i, w = C_GridAt(), j, at = -1;
		ctl_row_t row;
		C_ReadRows();
		if (!w || !C_Picked(&l, &i)) return;
		row = ctl_rows[l][i];
		for (j = 0; j < row.n; j++) if (row.w[j] == w) at = j;
		if (l == LIST_SELECT) { row.n = 1; row.w[0] = w; }
		else if (at >= 0 && row.n > 1) { memmove(&row.w[at], &row.w[at + 1], sizeof(int) * (row.n - at - 1)); row.n--; }
		else if (at < 0 && row.n < CTL_WEAPONS) row.w[row.n++] = w;
		C_Write(l, &row);
	}
	else if (id <= HIT_CHELP_LAST) ctl_help = ctl_help == id - HIT_CHELP0 ? -1 : id - HIT_CHELP0;
	else if (id <= HIT_CKEY_LAST) {   // the picked key's own: pressed, another
		const ctl_row_t *k = C_SlotRow(id - HIT_CKEY0);
		if (k) C_Wait(WAIT_REKEY, k->key, id);
	}
	else if (id <= HIT_CTGT_LAST) {   // a switch key's target
		C_ReadRows();
		if (id - HIT_CTGT0 < ctl_nrows[LIST_SWITCH]) C_Wait(WAIT_TARGET, ctl_rows[LIST_SWITCH][id - HIT_CTGT0].key, id);
	}
	else if (id <= HIT_CTILE_LAST) {   // a key in YOUR KEYS: picked
		if (C_SlotRow(id - HIT_CTILE0)) ctl_open = id - HIT_CTILE0;
	}
	else {   // REMOVE
		const ctl_row_t *k = C_SlotRow(id - HIT_CDEL0);
		if (k) C_UnbindKey(k->key);
	}
}

qbool Controls_Click(int id)
{
	static const int field_id[4] = { 0, HIT_CSENSF, HIT_CDPI, HIT_CCM };
	if (id < HIT_CHELP0 || id > HIT_CHELP_LAST) ctl_help = -1;   // an explanation up goes with any other press
	if (ctl_eat_click) {   // the mouse button just taken as a key
		ctl_eat_click = false;
		return true;
	}
	if (id < QWL_HITS_CONTROLS || id > HIT_CDEL_LAST) {
		Controls_Blur();
		return false;
	}
	if (ctl_focus && id != field_id[ctl_focus]) C_FieldCommit();   // another field too: what was typed stands first
	// the ids in order: each branch takes the next range
	if (id <= HIT_CACT_LAST) C_Wait(WAIT_ACTION, id - HIT_CACT0, id);
	else if (id <= HIT_CACTX_LAST) {
		int a = id - HIT_CACTX0, k;
		if (a >= 16 ? a - 16 < CTL_CALLS : a < CTL_MOVES) {   // (the range has room for more than there are)
			k = QWL_Host_KeyFor(a >= 16 ? ctl_team[a - 16].cmd : ctl_move[a].cmd, NULL);
			if (k >= 0) C_UnbindKey(k);
		}
	}
	else if (id == HIT_CSENS) ctl_sliding = true;
	else if (id == HIT_CSENSF) C_FieldOpen(1);
	else if (id == HIT_CDPI) C_FieldOpen(2);
	else if (id == HIT_CCM) C_FieldOpen(3);
	else if (id == HIT_CINVERT) C_Set("m_pitch", va("%g", -atof(C_Get("m_pitch"))));
	else if (id <= HIT_CHIDE_LAST) {
		C_Set("cl_weaponhide", va("%d", id - HIT_CHIDE0));
		C_Set("cl_weaponhide_axe", "0");   // the shotgun, not the axe
	}
	else if (id <= HIT_CADD_LAST) C_Wait(WAIT_ADD, id - HIT_CADD0, id);
	else C_ClickShoot(id);
	Sound_Play(QWL_SND_TICK);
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
	if (key == K_MWHEELUP || key == K_MWHEELDOWN) {   // over SHOOTING's YOUR KEYS: it scrolls
		qwl_rect_t L = ctl_keys_rect;
		if (L.w > 0 && qwl_ui.mx >= L.x && qwl_ui.mx < L.x + L.w && qwl_ui.my >= L.y && qwl_ui.my < L.y + L.h) {
			UI_ScrollBy(&ctl_keys_scroll, key == K_MWHEELUP ? -64 : 64);
			return true;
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
	PERSIST(p, ctl_keys_scroll);
}

/*
QWLeague screen — SET UP YOUR QUAKE's glyph picker: a name or a team tag built
from Quake's own 256 characters, drawn in the player's own charset (what
their scoreboard shows), as the website's QuakeCharPicker builds them, with
its rules (frontend/src/lib/tokens/quakeCharsets.ts): a click adds a glyph at
the end, BACK takes the last off. The page and the rest: qwl_page_setup.c,
qwl_page_setup.h.

A name is the `name` setting, a tag the `team` setting: what servers outside
QWLeague show (QWLeague's matches set both, from the account). Saved
with the rest, by SAVE. Your clans' tags are there to take at a click.
The league name is the account's (what QWLeague's matches set): a name's
rules, saved to the account on the spot once you've said yes to the
website's fakenick warning, the server's refusal shown when it has one.
*/

#include "qwl_page_setup.h"

enum {
	HIT_GBACKDROP = QWL_HITS_GLYPHS,
	HIT_GGRID,   // the 256 as one region (a frame holds 256 at most: one each would leave none for the rest)
	HIT_GSPACE, HIT_GBACK, HIT_GCLEAR, HIT_GCANCEL, HIT_GOK,
	HIT_GCLAN0, HIT_GCLAN_LAST = HIT_GCLAN0 + 1
};

#define GLYPHS_MAX 40

// The website's: bytes hand-tested to survive in-game in ezQuake (2026-08-15,
// every one of the 256), the rest taken for broken.
static const int working[][2] = { { 14, 33 }, { 37, 58 }, { 60, 91 }, { 93, 159 }, { 161, 219 }, { 221, 254 } };
// ...and those it keeps out besides, for names (config quoting: " ; \ |, line
// ends) and for tags (KTX's space-separated team list: no space at all).
static const byte name_out[] = { 0x00, 0x0a, 0x0d, 0x22, 0x3b, 0x5c, 0x7c };
static const byte team_out[] = { 0x00, 0x20, 0x22, 0x5c };

// Each kind's title, what it says, its OK.
static const struct { const char *title, *say, *ok; } kinds[] = {
	[GLYPHS_NAME] = { "IN-GAME NAME",
		"Your name on servers outside QWLeague, from your own charset, as your scoreboard shows it. QWLeague matches use your league name. "
		"Fakenicking is strictly prohibited and can lead to a ban.", "USE NAME" },
	[GLYPHS_TEAM] = { "TEAM TAG",
		"Your team tag where a server doesn't set one for you, from your own charset. Up to 10 characters.", "USE TAG" },
	[GLYPHS_LEAGUE] = { "LEAGUE NAME",
		"Your name on every QWLeague server, saved to your account, from your own charset. Left empty, your username stands. "
		"Fakenicking is strictly prohibited and can lead to a ban.", "SAVE NAME" },
};
typedef char kinds_fit[sizeof(kinds) / sizeof(*kinds) == GLYPHS_LEAGUE + 1 ? 1 : -1];   // one each

static qbool         gl_open;
static glyphs_kind_t gl_kind;
static char          gl_bytes[GLYPHS_MAX];
TRANSIENT static char  gl_note[120];       // why the last didn't go (a rule, the server's answer)
TRANSIENT static qbool gl_confirm;         // the league name: asked to say yes to the warning...
TRANSIENT static qbool gl_saving;          // ...said yes, the save on its way
TRANSIENT static int   gl_save_gen;        // ...the save's outcome's error_gen when it went
TRANSIENT static qwl_rect_t gl_grid;       // where the 256 were drawn...
TRANSIENT static float gl_cell, gl_gap;    // ...each cell this big, this far apart

#define GLYPHS_CELL 21   // a glyph's cell at most
#define GLYPHS_GAP  2

// The glyph under the pointer on the grid, -1 none (between cells, off it).
static int Glyphs_Under(void)
{
	float x = qwl_ui.mx - gl_grid.x, y = qwl_ui.my - gl_grid.y, step = gl_cell + gl_gap;
	int c = (int)(x / step), r = (int)(y / step);
	if (gl_cell <= 0 || x < 0 || y < 0 || c > 15 || r > 15 || x - c * step > gl_cell || y - r * step > gl_cell) return -1;
	return r * 16 + c;
}

static int Glyphs_Max(void)
{
	return gl_kind == GLYPHS_TEAM ? 10 : QWL_NICK_MAX;
}

// Byte b allowed at position at.
static qbool Glyphs_Allowed(int b, int at)
{
	const byte *out = gl_kind == GLYPHS_TEAM ? team_out : name_out;
	int n = gl_kind == GLYPHS_TEAM ? (int)sizeof(team_out) : (int)sizeof(name_out), i;
	qbool ok = false;
	for (i = 0; i < (int)(sizeof(working) / sizeof(*working)); i++) if (b >= working[i][0] && b <= working[i][1]) ok = true;
	for (i = 0; i < n; i++) if (b == out[i]) ok = false;
	return ok && !(b == ' ' && at == 0);   // a space only between others: never first (nor last: at saving)
}

void Glyphs_Open(glyphs_kind_t kind, const char *bytes)
{
	gl_open = true;
	gl_kind = kind;
	gl_note[0] = '\0';
	gl_confirm = gl_saving = false;
	strlcpy(gl_bytes, bytes, min((int)sizeof(gl_bytes), Glyphs_Max() + 1));
	Sound_Play(QWL_SND_TICK);
}

qbool Glyphs_IsOpen(void)
{
	return gl_open;
}

static void Glyphs_Close(void)
{
	gl_open = false;
}

void Glyphs_Leave(void)
{
	Glyphs_Close();
}

// What's said changed (or is about to): any yes to the warning was for the
// name before.
static void Glyphs_Edited(void)
{
	gl_note[0] = '\0';
	gl_confirm = false;
}

static void Glyphs_Add(int b)
{
	int len = (int)strlen(gl_bytes);
	Glyphs_Edited();
	if (len >= Glyphs_Max() || !Glyphs_Allowed(b, len)) return;
	gl_bytes[len] = (char)b;
	gl_bytes[len + 1] = '\0';
	Sound_Play(QWL_SND_TICK);
}

// The league name's OK: first the warning to say yes to, then the save.
static void Glyphs_SaveLeague(void)
{
	if (gl_saving) return;
	if (!gl_confirm) {
		gl_confirm = true;
		Sound_Play(QWL_SND_TICK);
		return;
	}
	gl_save_gen = QWL_API_NickOutcome().error_gen;
	QWL_API_SetNick(gl_bytes);
	gl_saving = true;
}

// The save's answer, once it's in: refused, why (the picker stays); else closed.
static void Glyphs_SaveWait(void)
{
	qwl_outcome_t o;
	if (!gl_saving) return;
	o = QWL_API_NickOutcome();
	if (o.error_gen != gl_save_gen) {
		strlcpy(gl_note, o.error, sizeof(gl_note));
		gl_saving = gl_confirm = false;
		Sound_Play(QWL_SND_BACK);
	}
	else if (!o.busy) {
		gl_saving = false;
		Sound_Play(QWL_SND_CONFIRM);
		Glyphs_Close();
	}
}

// OK: into `name` or `team`; the league name to the account.
static void Glyphs_Ok(void)
{
	int len = (int)strlen(gl_bytes);
	cvar_t *v;
	if (len && gl_bytes[len - 1] == ' ') {
		strlcpy(gl_note, gl_kind == GLYPHS_TEAM ? "A tag can't end with a space." : "A name can't end with a space.", sizeof(gl_note));
		return;
	}
	if (gl_kind == GLYPHS_LEAGUE) {
		Glyphs_SaveLeague();
		return;
	}
	if ((v = Cvar_Find(gl_kind == GLYPHS_NAME ? "name" : "team"))) Cvar_Set(v, gl_bytes);
	Sound_Play(QWL_SND_CONFIRM);
	Glyphs_Close();
}

// ---------------------------------------------------------------------------
// drawing

// The way out, at the card's foot: as it was, or this (the league name: the
// warning to say yes to over it, while it's asked).
static void Glyphs_Foot(qwl_rect_t in, float y, float note_y)
{
	qwl_text_t t = TBody(13, COL_ACCENT);
	const char *label = kinds[gl_kind].ok;
	if (gl_confirm) {
		label = gl_saving ? "SAVING..." : "YES, SAVE IT";
		UI_TextFit(in.x, note_y, t, in.w,
		           gl_bytes[0] ? "Fakenicking is prohibited and can get you banned." : "No league name: your username stands.");
	}
	else if (gl_note[0]) UI_TextFit(in.x, note_y, t, in.w, gl_note);   // why the last didn't go
	UI_Button(HIT_GCANCEL, Rect(in.x, y, 140, 44), BTN_MUTED, gl_confirm ? "BACK" : "CANCEL", 0);
	UI_Button(HIT_GOK, Rect(in.x + in.w - 200, y, 200, 44), BTN_PRIMARY, label, 0);
}

static void Glyphs_Button(qwl_rect_t r, int id, const char *label)
{
	qwl_text_t t = TLabel(9, COL_WHITE);
	t.track = 0.2f;
	UI_NineSlice(r, 8, UI_Hover() == id ? "rr-surface-3" : "rr-surface", 1.0f);
	UI_TextBox(r, t, HA_CENTER, VA_MIDDLE, label);
	UI_Region(id, r);
}

// A button that takes your clan's tag (`tag`, raw QW text; i: your 4on4
// clan, 1 your 2on2) at r: the clan's own stays the clan's, on the website.
static void Glyphs_ClanButton(qwl_rect_t r, int i, const char *tag)
{
	qwl_text_t lt = TLabel(8, COL_FG_2), ut = TLabel(8, COL_ACCENT);
	const char *label = i ? "YOUR 2ON2 CLAN:" : "YOUR 4ON4 CLAN:";
	float lw, tw;
	lt.track = ut.track = 0.2f;
	lw = UI_TextWidth(lt, label);
	tw = r.w - (12 + lw + 10) - (UI_TextWidth(ut, "USE") + 12 + 10);   // the tag: what's left between
	UI_NineSlice(r, 8, UI_Hover() == HIT_GCLAN0 + i ? "rr-surface-3" : "rr-surface", 1.0f);
	UI_TextBox(Rect(r.x + 12, r.y, lw, r.h), lt, HA_LEFT, VA_MIDDLE, label);
	UI_QuakeText(r.x + 12 + lw + 10, r.y + 9, 16, tw, tag);
	UI_TextBox(Rect(r.x, r.y, r.w - 12, r.h), ut, HA_RIGHT, VA_MIDDLE, "USE");
	UI_Region(HIT_GCLAN0 + i, r);
	if (UI_Hover() == HIT_GCLAN0 + i) {
		UI_Tooltip("Copies your clan's tag here, as your own. Your clan's tag stays as it is: only your clan changes it, on the website.");
	}
}

// TEAM TAG's: your clans' tags, a button each across `in` from y (none: none,
// nothing drawn); where what's under them starts. Main thread (its copy of
// your profile).
static float Glyphs_ClanTags(qwl_rect_t in, float y, const qwl_me_t *me)
{
	static qwl_profile_t prof;   // the API's cached copy, copied in (big: not on the stack)
	float x = in.x, cw;
	int n = 0, i;
	if (gl_kind != GLYPHS_TEAM || me->state != QWL_ME_READY) return y;
	QWL_API_Profile(me->username, &prof);
	for (i = 0; i < 2; i++) n += prof.clans[i].name[0] && prof.clans[i].team[0];
	if (!n) return y;
	cw = (in.w - 8 * (n - 1)) / n;   // the field's width between them: its edges theirs
	for (i = 0; i < 2; i++) {
		if (!prof.clans[i].name[0] || !prof.clans[i].team[0]) continue;
		Glyphs_ClanButton(Rect(x, y, cw, 34), i, prof.clans[i].team);
		x += cw + 8;
	}
	return y + 34 + 12;
}

void Glyphs_Draw(float dt)
{
	qwl_me_t me = QWL_API_Me();
	float w = 16 * GLYPHS_CELL + 15 * GLYPHS_GAP + 2 * 28 + 80, h = min(CH - 40.0f, 880.0f), cell, y, foot_y, note_y, tools_y;   // the grid's width and a little
	qwl_rect_t p = Rect((CW - w) / 2, (CH - h) / 2, w, h), in = RInset(p, 28), box, grid;
	int len = (int)strlen(gl_bytes), i;
	(void)dt;
	if (!gl_open) return;
	Glyphs_SaveWait();

	{   // the card as tall as what's in it (the screen allowing): its parts measured first
		static qwl_profile_t prof;   // the API's cached copy, copied in (big: not on the stack)
		const char *say = kinds[gl_kind].say;
		float clans = 0;
		if (gl_kind == GLYPHS_TEAM && me.state == QWL_ME_READY) {
			QWL_API_Profile(me.username, &prof);
			if ((prof.clans[0].name[0] && prof.clans[0].team[0]) || (prof.clans[1].name[0] && prof.clans[1].team[0])) clans = 34 + 12;
		}
		h = 28 + 34 + UI_ParagraphHeight(TBody(12, COL_FG_2), in.w, 18, say) + 14 + 52 + 12 + clans + 32 + 14
		    + 16 * GLYPHS_CELL + 15 * GLYPHS_GAP + 14 + 30 + 44 + 28;
		h = min(CH - 40.0f, h);
		p = Rect((CW - w) / 2, (CH - h) / 2, w, h);
		in = RInset(p, 28);

		UI_Fill(Rect(0, 0, CW, CH), QWL_RGB(QWL_HEX_SHADE, 200));
		UI_Region(HIT_GBACKDROP, Rect(0, 0, CW, CH));   // the page under it takes nothing
		UI_Box(p, COL_ROW);
		UI_TextAt(in.x, in.y, THead(20, COL_WHITE), kinds[gl_kind].title);
		y = in.y + 34;
		y += UI_Paragraph(in.x, y, TBody(12, COL_FG_2), in.w, 18, say) + 14;
	}

	// what it says now
	box = Rect(in.x, y, in.w, 52);
	UI_NineSlice(box, 8, "rr-surface-2", 1.0f);
	if (len) UI_QuakeText(box.x + 14, box.y + 12, 28, box.w - 90, gl_bytes);
	else UI_TextBox(Rect(box.x + 14, box.y, box.w - 90, box.h), TBody(14, COL_FG_DIM), HA_LEFT, VA_MIDDLE,
	                gl_kind == GLYPHS_TEAM ? "no tag" : "no name");
	UI_TextBox(Rect(box.x, box.y, box.w - 14, box.h), TBody(11, COL_FG_DIM), HA_RIGHT, VA_MIDDLE, va("%d/%d", len, Glyphs_Max()));
	y += 52 + 12;

	y = Glyphs_ClanTags(in, y, &me);   // your clans' tags, to take at a click

	// SPACE / BACK / CLEAR, then the grid; the way out at the card's foot, the note row over it
	tools_y = y;
	{   // centred over the grid
		float bx = in.x + (in.w - (3 * 100 + 2 * 8)) / 2;
		Glyphs_Button(Rect(bx, tools_y, 100, 32), HIT_GSPACE, "SPACE");
		Glyphs_Button(Rect(bx + 108, tools_y, 100, 32), HIT_GBACK, "BACK");
		Glyphs_Button(Rect(bx + 216, tools_y, 100, 32), HIT_GCLEAR, "CLEAR");
	}
	y += 32 + 14;
	foot_y = p.y + p.h - 28 - 44;
	note_y = foot_y - 30;

	// the 256, in the player's charset: those that won't work dimmed, not to be had
	gl_gap = GLYPHS_GAP;
	cell = gl_cell = max(8.0f, min((float)GLYPHS_CELL, min((in.w - 15 * gl_gap) / 16, (note_y - 14 - y - 15 * gl_gap) / 16)));
	grid = gl_grid = Rect(in.x + (in.w - (16 * cell + 15 * gl_gap)) / 2, y, 16 * cell + 15 * gl_gap, 16 * cell + 15 * gl_gap);
	{
		int under = UI_Hover() == HIT_GGRID ? Glyphs_Under() : -1;
		for (i = 0; i < 256; i++) {
			qwl_rect_t c = Rect(grid.x + (i % 16) * (cell + gl_gap), grid.y + (i / 16) * (cell + gl_gap), cell, cell);
			char one[2] = { (char)i, 0 };
			qbool ok = i > 0 && Glyphs_Allowed(i, len) && len < Glyphs_Max();
			float old = PushAlpha(ok ? 1.0f : 0.18f);
			UI_Fill(c, ok && under == i ? COL_ROW_HOT : COL_ROW_ME);
			if (i) UI_QuakeText(c.x + cell * 0.15f, c.y + cell * 0.15f, cell * 0.7f, cell, one);
			PopAlpha(old);
		}
		UI_Region(HIT_GGRID, grid);
	}

	Glyphs_Foot(in, foot_y, note_y);
}

// ---------------------------------------------------------------------------
// input

qbool Glyphs_Click(int id)
{
	if (!gl_open) return false;
	if (gl_saving) return true;   // (its answer on its way: nothing changes under it)
	if (id == HIT_GGRID) {   // the glyph the pointer's on, if it may go in
		int b = Glyphs_Under();
		if (b > 0) Glyphs_Add(b);
	}
	else if (id == HIT_GSPACE) Glyphs_Add(' ');
	else if (id == HIT_GBACK && gl_bytes[0]) { gl_bytes[strlen(gl_bytes) - 1] = '\0'; Glyphs_Edited(); Sound_Play(QWL_SND_TICK); }
	else if (id == HIT_GCLEAR) { gl_bytes[0] = '\0'; Glyphs_Edited(); Sound_Play(QWL_SND_TICK); }
	else if (id >= HIT_GCLAN0 && id <= HIT_GCLAN_LAST) {
		static qwl_profile_t prof;
		qwl_me_t me = QWL_API_Me();
		const char *tag;
		int i;
		QWL_API_Profile(me.username, &prof);
		tag = prof.clans[id - HIT_GCLAN0].team;   // (raw QW text)
		gl_bytes[0] = '\0';
		for (i = 0; tag[i]; i++) Glyphs_Add((unsigned char)tag[i]);   // through the same rules as a click: what won't do is left out
	}
	else if (id == HIT_GOK) Glyphs_Ok();
	else if (id == HIT_GCANCEL && gl_confirm) { gl_confirm = false; Sound_Play(QWL_SND_BACK); }   // (BACK: to the name)
	else if (id == HIT_GCANCEL) { Glyphs_Close(); Sound_Play(QWL_SND_BACK); }
	return true;   // the backdrop too: nothing under it
}

qbool Glyphs_Key(int key, wchar unichar)
{
	if (!gl_open) return false;
	switch (key) {
		case K_ESCAPE:   // (a save on its way goes on: its name's shown, put back if it's refused)
			if (gl_confirm && !gl_saving) gl_confirm = false;
			else Glyphs_Close();
			Sound_Play(QWL_SND_BACK);
			break;
		case K_ENTER: case KP_ENTER:
			Glyphs_Ok();
			break;
		case K_BACKSPACE:
			Glyphs_Click(HIT_GBACK);
			break;
		default:
			if (unichar >= 32 && unichar < 127 && !gl_saving) Glyphs_Add((int)unichar);   // the keyboard's plain ones, as typed
			break;
	}
	return true;
}

void Glyphs_Persist(qwl_persist_t *p)
{
	PERSIST(p, gl_open);
	PERSIST(p, gl_kind);
	PERSIST(p, gl_bytes);
}

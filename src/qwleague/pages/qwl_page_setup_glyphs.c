/*
QWLeague screen — SET UP MY QUAKE's glyph picker: a name or a team tag built
from Quake's own 256 characters, drawn in the player's own charset (what
their scoreboard shows), as the website's QuakeCharPicker builds them, with
its rules (frontend/src/lib/tokens/quakeCharsets.ts): a click adds a glyph at
the end, BACK takes the last off. The page and the rest: qwl_page_setup.c,
qwl_page_setup.h.

A name is the account's in-game name: every QWLeague match (matchmaking, clan
matches, tournaments, pracs, the ladder) locks you to it, so
it's saved to the account (QWL_API_SetNick) as soon as it's confirmed,
not with the wizard's SAVE, and `name` with it. A tag is the `team` setting;
your clans' tags are there to take at a click.
*/

#include "qwl_page_setup.h"

enum {
	HIT_GBACKDROP = QWL_HITS_GLYPHS,
	HIT_GGRID,   // the 256 as one region (a frame holds 256 at most: one each would leave none for the rest)
	HIT_GSPACE, HIT_GBACK, HIT_GCLEAR, HIT_GCANCEL, HIT_GOK, HIT_GNO,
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

static qbool         gl_open;
static glyphs_kind_t gl_kind;
static char          gl_bytes[GLYPHS_MAX];
static qbool         gl_asking;            // a name: "set this as your in-game name?" up
TRANSIENT static qbool gl_saving;          // ...its save on the way (QWL_API_NickResult)
TRANSIENT static char  gl_note[120];       // why the last didn't go (a rule, the server's answer)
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
	return gl_kind == GLYPHS_NAME ? 31 : 10;
}

// Byte b allowed at position at.
static qbool Glyphs_Allowed(int b, int at)
{
	const byte *out = gl_kind == GLYPHS_NAME ? name_out : team_out;
	int n = gl_kind == GLYPHS_NAME ? (int)sizeof(name_out) : (int)sizeof(team_out), i;
	qbool ok = false;
	for (i = 0; i < (int)(sizeof(working) / sizeof(*working)); i++) if (b >= working[i][0] && b <= working[i][1]) ok = true;
	for (i = 0; i < n; i++) if (b == out[i]) ok = false;
	return ok && !(b == ' ' && at == 0);   // a space only between others: never first (nor last: at saving)
}

void Glyphs_FromUTF8(const char *utf8, char *dst, size_t n)
{
	const unsigned char *s = (const unsigned char *)utf8;
	size_t i = 0;
	while (*s && i + 1 < n) {
		unsigned int c = *s++;
		if (c >= 0xc0 && c < 0xe0 && (*s & 0xc0) == 0x80) c = ((c & 0x1f) << 6) | (*s++ & 0x3f);
		else if (c >= 0x80) {
			while ((*s & 0xc0) == 0x80) s++;
			continue;
		}
		if (c > 0 && c < 256) dst[i++] = (char)c;
	}
	dst[i] = '\0';
}

void Glyphs_Open(glyphs_kind_t kind, const char *bytes)
{
	gl_open = true;
	gl_kind = kind;
	gl_asking = gl_saving = false;
	gl_note[0] = '\0';
	strlcpy(gl_bytes, bytes, min((int)sizeof(gl_bytes), Glyphs_Max() + 1));
	UI_Sound(QWL_SND_TICK);
}

qbool Glyphs_IsOpen(void)
{
	return gl_open;
}

static void Glyphs_Close(void)
{
	gl_open = gl_asking = gl_saving = false;
}

static void Glyphs_Add(int b)
{
	int len = (int)strlen(gl_bytes);
	gl_note[0] = '\0';
	gl_asking = false;
	if (len >= Glyphs_Max() || !Glyphs_Allowed(b, len)) return;
	gl_bytes[len] = (char)b;
	gl_bytes[len + 1] = '\0';
	UI_Sound(QWL_SND_TICK);
}

// OK: a tag into `team`; a name asked about first, then saved to the account.
static void Glyphs_Ok(void)
{
	int len = (int)strlen(gl_bytes);
	if (len && gl_bytes[len - 1] == ' ') {
		strlcpy(gl_note, gl_kind == GLYPHS_NAME ? "A name can't end with a space." : "A tag can't end with a space.", sizeof(gl_note));
		return;
	}
	if (gl_kind == GLYPHS_TEAM) {
		cvar_t *v = Cvar_Find("team");
		if (v) Cvar_Set(v, gl_bytes);
		UI_Sound(QWL_SND_CONFIRM);
		Glyphs_Close();
		return;
	}
	if (len && !gl_asking) {   // setting one is a promise (clearing it isn't): the website asks too
		gl_asking = true;
		UI_Sound(QWL_SND_TICK);
		return;
	}
	gl_asking = false;
	gl_saving = true;
	gl_note[0] = '\0';
	QWL_API_SetNick(gl_bytes);
}

// ---------------------------------------------------------------------------
// drawing

static void Glyphs_Button(qwl_rect_t r, int id, const char *label)
{
	qwl_text_t t = TLabel(9, COL_WHITE);
	t.track = 0.2f;
	UI_NineSlice(r, 8, UI_Hover() == id ? "rr-surface-3" : "rr-surface", 1.0f);
	UI_TextBox(r, t, HA_CENTER, VA_MIDDLE, label);
	UI_Region(id, r);
}

void Glyphs_Draw(float dt)
{
	qwl_me_t me = QWL_API_Me();
	qwl_nick_t nick = QWL_API_NickResult();
	float w = 16 * GLYPHS_CELL + 15 * GLYPHS_GAP + 2 * 28 + 80, h = min(CH - 40.0f, 880.0f), cell, y, foot_y, note_y, tools_y;   // the grid's width and a little
	qwl_rect_t p = Rect((CW - w) / 2, (CH - h) / 2, w, h), in = RInset(p, 28), box, grid;
	int len = (int)strlen(gl_bytes), i;
	(void)dt;
	if (!gl_open) return;

	if (gl_saving && nick.state == QWL_NICK_SAVED) {   // in: the account has it, and `name` with it
		cvar_t *v = Cvar_Find("name");
		if (v && gl_bytes[0]) Cvar_Set(v, gl_bytes);
		Setup_Keep("name");   // the account has it: leaving the wizard doesn't take it back
		UI_Sound(QWL_SND_CONFIRM);
		Glyphs_Close();
		return;
	}
	if (gl_saving && nick.state == QWL_NICK_FAILED) {
		gl_saving = false;
		strlcpy(gl_note, nick.error[0] ? nick.error : "Couldn't save it.", sizeof(gl_note));
	}

	{   // the card as tall as what's in it (the screen allowing): its parts measured first
		static qwl_profile_t prof;   // the API's cached copy, copied in (big: not on the stack)
		const char *say = gl_kind == GLYPHS_NAME
			? "Built from your own charset, as your scoreboard shows it. Saved to your QWLeague account: QWLeague matches lock your name to it. Fakenicking is strictly prohibited and can lead to a ban."
			: "Your team tag where a server doesn't set one for you, from your own charset. Up to 10 characters.";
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
		UI_TextAt(in.x, in.y, THead(20, COL_WHITE), gl_kind == GLYPHS_NAME ? "IN-GAME NAME" : "TEAM TAG");
		y = in.y + 34;
		y += UI_Paragraph(in.x, y, TBody(12, COL_FG_2), in.w, 18, say) + 14;
	}

	// what it says now
	box = Rect(in.x, y, in.w, 52);
	UI_NineSlice(box, 8, "rr-surface-2", 1.0f);
	if (len) UI_QuakeText(box.x + 14, box.y + 12, 28, box.w - 90, gl_bytes);
	else UI_TextBox(Rect(box.x + 14, box.y, box.w - 90, box.h), TBody(14, COL_FG_DIM), HA_LEFT, VA_MIDDLE,
	                gl_kind == GLYPHS_NAME ? va("%s (your username)", me.username) : "no tag");
	UI_TextBox(Rect(box.x, box.y, box.w - 14, box.h), TBody(11, COL_FG_DIM), HA_RIGHT, VA_MIDDLE, va("%d/%d", len, Glyphs_Max()));
	y += 52 + 12;

	// your clans' tags, to take at a click
	if (gl_kind == GLYPHS_TEAM && me.state == QWL_ME_READY) {
		static qwl_profile_t prof;   // the API's cached copy, copied in (big: not on the stack)
		float x = in.x;
		QWL_API_Profile(me.username, &prof);
		for (i = 0; i < 2; i++) {
			char tag[16];
			qwl_rect_t c;
			if (!prof.clans[i].name[0] || !prof.clans[i].team[0]) continue;
			Glyphs_FromUTF8(prof.clans[i].team, tag, sizeof(tag));
			{   // a button that takes your clan's tag (a copy: the clan's own is the clan's, on the website)
				qwl_text_t lt = TLabel(8, COL_FG_2), ut = TLabel(8, COL_ACCENT);
				const char *label = i ? "YOUR 2ON2 CLAN:" : "YOUR 4ON4 CLAN:";
				float lw, tw = 16 * (float)strlen(tag);
				lt.track = ut.track = 0.2f;
				lw = UI_TextWidth(lt, label);
				c = Rect(x, y, 12 + lw + 10 + tw + 14 + UI_TextWidth(ut, "USE") + 12, 34);
				UI_NineSlice(c, 8, UI_Hover() == HIT_GCLAN0 + i ? "rr-surface-3" : "rr-surface", 1.0f);
				UI_TextBox(Rect(c.x + 12, c.y, lw, c.h), lt, HA_LEFT, VA_MIDDLE, label);
				UI_QuakeText(c.x + 12 + lw + 10, c.y + 9, 16, tw, tag);
				UI_TextBox(Rect(c.x, c.y, c.w - 12, c.h), ut, HA_RIGHT, VA_MIDDLE, "USE");
				UI_Region(HIT_GCLAN0 + i, c);
				if (UI_Hover() == HIT_GCLAN0 + i) UI_Tooltip("Copies your clan's tag here, as your own. Your clan's tag stays as it is: only your clan changes it, on the website.");
			}
			x += c.w + 8;
		}
		if (x > in.x) y += 34 + 12;
	}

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

	if (gl_note[0]) UI_TextFit(in.x, note_y, TBody(13, COL_ACCENT), in.w, gl_note);   // why the last didn't go
	else if (gl_saving) UI_TextFit(in.x, note_y, TBody(13, COL_FG_2), in.w, "Saving to your account...");

	// out: as it was, or this
	y = foot_y;
	if (gl_asking) {
		UI_Paragraph(in.x, note_y - 18, TBody(12, COL_WHITE), in.w, 17, "Set this as your in-game name? Fakenicking is strictly prohibited and can lead to a ban.");
		UI_Button(HIT_GNO, Rect(in.x, y, 140, 44), BTN_MUTED, "NO", 0);
		UI_Button(HIT_GOK, Rect(in.x + in.w - 200, y, 200, 44), BTN_PRIMARY, "YES, SAVE", 0);
	}
	else {
		UI_Button(HIT_GCANCEL, Rect(in.x, y, 140, 44), BTN_MUTED, "CANCEL", 0);
		UI_Button(HIT_GOK, Rect(in.x + in.w - 200, y, 200, 44), BTN_PRIMARY,
		          gl_saving ? "SAVING..." : gl_kind == GLYPHS_NAME ? "SAVE NAME" : "USE TAG", 0);
	}
}

// ---------------------------------------------------------------------------
// input

qbool Glyphs_Click(int id)
{
	if (!gl_open) return false;
	if (gl_saving) return true;   // its answer first
	if (id == HIT_GGRID) {   // the glyph the pointer's on, if it may go in
		int b = Glyphs_Under();
		if (b > 0) Glyphs_Add(b);
	}
	else if (id == HIT_GSPACE) Glyphs_Add(' ');
	else if (id == HIT_GBACK && gl_bytes[0]) { gl_bytes[strlen(gl_bytes) - 1] = '\0'; gl_asking = false; gl_note[0] = '\0'; UI_Sound(QWL_SND_TICK); }
	else if (id == HIT_GCLEAR) { gl_bytes[0] = '\0'; gl_asking = false; gl_note[0] = '\0'; UI_Sound(QWL_SND_TICK); }
	else if (id >= HIT_GCLAN0 && id <= HIT_GCLAN_LAST) {
		static qwl_profile_t prof;
		qwl_me_t me = QWL_API_Me();
		char tag[GLYPHS_MAX];
		int i;
		QWL_API_Profile(me.username, &prof);
		Glyphs_FromUTF8(prof.clans[id - HIT_GCLAN0].team, tag, sizeof(tag));
		gl_bytes[0] = '\0';
		for (i = 0; tag[i]; i++) Glyphs_Add((unsigned char)tag[i]);   // through the same rules as a click: what won't do is left out
	}
	else if (id == HIT_GOK) Glyphs_Ok();
	else if (id == HIT_GNO) { gl_asking = false; UI_Sound(QWL_SND_BACK); }
	else if (id == HIT_GCANCEL) { Glyphs_Close(); UI_Sound(QWL_SND_BACK); }
	return true;   // the backdrop too: nothing under it
}

qbool Glyphs_Key(int key, wchar unichar)
{
	if (!gl_open) return false;
	if (gl_saving) return true;
	switch (key) {
		case K_ESCAPE:
			if (gl_asking) gl_asking = false;
			else Glyphs_Close();
			UI_Sound(QWL_SND_BACK);
			break;
		case K_ENTER: case KP_ENTER:
			Glyphs_Ok();
			break;
		case K_BACKSPACE:
			Glyphs_Click(HIT_GBACK);
			break;
		default:
			if (unichar >= 32 && unichar < 127) Glyphs_Add((int)unichar);   // the keyboard's plain ones, as typed
			break;
	}
	return true;
}

void Glyphs_Persist(qwl_persist_t *p)
{
	PERSIST(p, gl_open);
	PERSIST(p, gl_kind);
	PERSIST(p, gl_bytes);
	PERSIST(p, gl_asking);
}

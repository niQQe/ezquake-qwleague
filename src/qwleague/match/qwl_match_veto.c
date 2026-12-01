/*
QWLeague match — 2. the lobby, an arranged match's (a tournament fixture's,
a clan prac's): its turn-based veto in place of the map vote (the web's
LobbyStage; the backend's "pick pick ban ban play"). In the vote's room (the
sides, the mode's place its tournament's name), MAP VETO and the turn's
seconds over the tournament's pool, a map a row: picked into the series by a
side (MAP n, whose pick, in that side's colour), banned (struck, sunk), the
decider (the one left), or free — on your side's captain's turn a PICK or
a BAN on each. Under them whose turn it is. The coin toss chose who starts;
each turn has its own clock, the server picking at random when it runs out.
Once the veto's done it's the vote's way on (qwl_match_lobby.c: MAPS SET, the
reveal, ENTERING GAME). Along the top right its controls (qwl_match_arranged.c).
*/

#include "qwl_match_internal.h"

#define VT_TITLE       "MAP VETO"
#define VT_TITLE_PX    50          // the title this big, the seconds after it this far...
#define VT_SECS_GAP    18
#define VT_TITLE_CLEAR 30          // ...its frame open this far past both
#define VT_IN_T        0.35f       // what arrives takes this
#define VT_ONE_COL     4           // the maps a row each: in one column up to this many, else two...
#define VT_COL_W       400         // ...a column at most this wide...
#define VT_COL_GAP     16
#define VT_CARD_H      76          // ...a row this tall at most...
#define VT_GAP         8
#define VT_NAME_X      18          // ...its name this far in, its button (or what became of it) this far from its right
#define VT_PAD         12
#define VT_BTN_W       96          // the PICK / BAN button
#define VT_BTN_H       30
#define VT_LAST        5           // a turn's last seconds tick
#define VT_CHIP_PAD    8           // a map's fate on its card: its chip this far round its words, they this big
#define VT_FATE_PX     11

TRANSIENT static int    vt_clock_was;   // the turn's seconds as last shown (its last ones tick)...
TRANSIENT static double vt_turn_seen;   // ...the turn they're for (its deadline)

// Your user id in the match (0: not in its list).
static int Vt_Me(const qwl_mm_t *mt)
{
	int i;
	for (i = 0; i < mt->n_players; i++) if (mt->players[i].me) return mt->players[i].user_id;
	return 0;
}

static qbool Vt_MyTurn(const qwl_mm_t *mt)
{
	return mt->status == QWL_SS_BANNING && mt->banner_id && mt->banner_id == Vt_Me(mt);
}

// Whose turn by name ("" none, or not in the lobby's list).
static const char *Vt_Banner(const qwl_mm_t *mt)
{
	int i;
	for (i = 0; i < mt->n_players; i++) if (mt->players[i].user_id == mt->banner_id) return mt->players[i].name;
	return "";
}

// A map's place in the series (1..; 0 not in it).
static int Vt_MapNo(const qwl_mm_t *mt, const char *map)
{
	int k;
	for (k = 0; k < mt->n_series; k++) if (!strcmp(mt->series[k].map, map)) return k + 1;
	return 0;
}

// The turn's seconds left (0 none on).
static int Vt_Left(const qwl_mm_t *mt)
{
	if (mt->status != QWL_SS_BANNING || !mt->veto_deadline) return 0;
	return (int)ceil(max(0.0, mt->veto_deadline - Sys_DoubleTime()));
}

// What became of a map, said at its card's right, in its colour (free: "").
static const char *Vt_Fate(const qwl_mm_t *mt, const qwl_mm_veto_t *m, color_t *c)
{
	int mine = mt->my_team, no = Vt_MapNo(mt, m->map);
	*c = COL_FG_2;
	if (m->banned) { *c = COL_LOSS; return m->banned == mine ? "BANNED BY YOU" : "BANNED"; }
	if (m->decider) { *c = COL_ACCENT; return no ? va("MAP %d  -  DECIDER", no) : "DECIDER"; }
	if (m->picked) {
		*c = m->picked > 0 ? Match_SideColor(m->picked != mine) : COL_FG;
		return va("MAP %d  -  %s", no, m->picked == mine ? "YOUR PICK" : m->picked > 0 ? "THEIR PICK" : "PICKED");
	}
	return "";
}

// A map's fate's words, in c.
static qwl_text_t Vt_FateText(color_t c)
{
	qwl_text_t t = TLabel(VT_FATE_PX, c);
	t.track = 0.25f;
	return t;
}

// What became of a map at its card's end (right: where it ends; cy its
// middle), its words alone in c (a ban's, over the sunk card); where they start.
static float Vt_FateWords(float right, float cy, const char *say, color_t c)
{
	qwl_text_t t = Vt_FateText(c);
	float w = UI_TextWidth(t, say);
	UI_TextAt(right - w, cy - UI_CapHeight(t) / 2, t, say);
	return right - w;
}

// ...its words white on a solid chip in c; where it starts.
static float Vt_FateChip(float right, float cy, const char *say, color_t c)
{
	qwl_text_t t = Vt_FateText(COL_WHITE);
	float w = UI_TextWidth(t, say) + 2 * VT_CHIP_PAD, h = UI_CapHeight(t) + 2 * VT_CHIP_PAD;
	UI_NineSliceTint(Rect(right - w, cy - h / 2, w, h), h / 2, "rr-white", c, 1.0f);
	UI_TextAt(right - w + VT_CHIP_PAD, cy - UI_CapHeight(t) / 2, t, say);
	return right - w;
}

// A map's card (the vote's frame round its shot): its name, and at its
// right what became of it or, free on your turn, its PICK / BAN. Picked it
// takes its side's colour; banned it's struck and sinks.
static void Draw_VtCard(const qwl_mm_t *mt, qwl_rect_t r, int i, float e)
{
	const qwl_mm_veto_t *m = &mt->veto[i];
	qbool can = Vt_MyTurn(mt) && !m->picked && !m->banned && !m->decider;
	float hk = UI_EaseK(HIT_VETO0 + i, can && UI_Hover() == HIT_VETO0 + i), old, bx;
	qwl_text_t nm = THead(22, m->banned ? COL_FG_DIM : COL_WHITE);
	color_t bezel = m->banned ? COL_BEZEL_BANNED : m->picked > 0 ? Match_SideColor(m->picked != mt->my_team)
	              : m->decider ? COL_ACCENT : ColorMix(COL_BEZEL, COL_BEZEL_HOT, hk);
	color_t fc;
	const char *say = Vt_Fate(mt, m, &fc);
	qwl_rect_t in;
	r = ROffset(r, 0, ROOM_CARD_SLIDE * (1 - e));
	old = PushAlpha(e);
	in = Room_CardFrame(r, m->map, bezel, ROOM_SHOT_DIM + (ROOM_SHOT_CLEAR - ROOM_SHOT_DIM) * (m->picked || m->decider ? 1 : hk));
	bx = in.x + in.w - VT_PAD;
	if (can) {
		qwl_rect_t b = Rect(bx - VT_BTN_W, in.y + (in.h - VT_BTN_H) / 2, VT_BTN_W, VT_BTN_H);
		UI_Button(HIT_VETO0 + i, b, mt->veto_ban ? BTN_DANGER : BTN_PRIMARY, mt->veto_ban ? "BAN" : "PICK", 0);
		bx = b.x;
	}
	else if (say[0] && m->banned) bx = Vt_FateWords(bx, in.y + in.h / 2, say, fc);
	else if (say[0]) bx = Vt_FateChip(bx, in.y + in.h / 2, say, fc);
	UI_TextBox(Rect(in.x + VT_NAME_X, in.y, bx - in.x - VT_NAME_X - VT_PAD, in.h), nm, HA_LEFT, VA_MIDDLE, UI_Upper(m->map));
	if (m->banned) {   // struck through
		float tw = UI_TextWidth(nm, UI_Upper(m->map)), ly = in.y + in.h / 2;
		UI_Line(in.x + VT_NAME_X - 4, ly, in.x + VT_NAME_X + tw + 4, ly, 2, COL_LOSS);
		Room_CardSink(r);
	}
	PopAlpha(old);
}

// How far either side of the middle the title's frame opens (room for the
// title and two figures: the room holds still as they count down).
static float Vt_TitleGap(void)
{
	qwl_text_t tt = THead(VT_TITLE_PX, COL_WHITE), num = THead(VT_TITLE_PX, COL_ACCENT);
	tt.track = 0.02f;
	return (UI_TextWidth(tt, VT_TITLE) + UI_TextWidth(num, "00") + VT_SECS_GAP) / 2 + VT_TITLE_CLEAR;
}

// Under the maps: whose turn it is, to do what (or why the server said no).
static const char *Vt_Say(const qwl_mm_t *mt)
{
	const char *who = Vt_Banner(mt), *alert = Match_Refused();
	if (alert[0]) return UI_Upper(alert);
	if (mt->status != QWL_SS_BANNING) return "THE MAPS ARE SET";
	if (Vt_MyTurn(mt)) return mt->veto_ban ? "YOUR TURN  -  BAN A MAP" : "YOUR TURN  -  PICK A MAP";
	if (who[0]) return va("%s IS %s", who, mt->veto_ban ? "BANNING" : "PICKING");
	return mt->veto_ban ? "THE OTHER SIDE IS BANNING" : "THE OTHER SIDE IS PICKING";
}

// Over the maps the title and the turn's seconds (the last ones ticking), its
// frame; under them, the frame upside down, whose turn it is.
static void Vt_Title(const qwl_mm_t *mt, const qwl_room_t *L, float gap, float e)
{
	float old = PushAlpha(e), cx = CW / 2, ty = Room_TitleY(L, e), tw, nw, x, y;
	int left = Vt_Left(mt);
	qwl_text_t tt = THead(VT_TITLE_PX, COL_WHITE), num = THead(VT_TITLE_PX, left && left <= VT_LAST ? COL_LOSS : COL_ACCENT);
	qwl_text_t sub = TLabel(16, Match_Refused()[0] ? COL_LOSS : Vt_MyTurn(mt) ? COL_ACCENT_HOT : COL_FG_2);
	const char *secs = left ? va("%d", left) : "";
	if (mt->veto_deadline != vt_turn_seen) { vt_turn_seen = mt->veto_deadline; vt_clock_was = 0; }   // a new turn: its own clock
	if (left != vt_clock_was) {
		if (vt_clock_was && left >= 1 && left <= VT_LAST && Vt_MyTurn(mt)) Sound_Play(QWL_SND_CLOCK);
		vt_clock_was = left;
	}
	tt.track = 0.02f; sub.track = 0.3f;
	sub.upper = false;   // (Vt_Say's lines in caps as given: a captain's name in one as written)
	tw = UI_TextWidth(tt, VT_TITLE);
	nw = secs[0] ? UI_TextWidth(num, "00") + VT_SECS_GAP : 0;
	x = cx - (tw + nw) / 2;
	y = ty - UI_CapHeight(tt) / 2;
	Room_Frames(L, gap, e);
	UI_TextAt(x, y, tt, VT_TITLE);
	if (secs[0]) UI_TextAt(x + tw + VT_SECS_GAP, y, num, secs);
	if (L->said) UI_TextBox(Rect(0, Room_SayY(L, e), CW, 0), sub, HA_CENTER, VA_MIDDLE, Vt_Say(mt));
	PopAlpha(old);
}

void Veto_Draw(float t)
{
	const qwl_mm_t *mt = Arranged_Session();
	const qwl_roster_t *ro = Match_Roster();
	int i, rows, cols, n;
	float e = ArriveIn(t, LOBBY_BAND_AT, VT_IN_T), cx = CW / 2, gap, gw, cw, ch, gh, gy;
	qwl_rect_t mode;
	qwl_room_t L;
	if (!mt) return;
	Arranged_MockThink();   // (qwl_mock veto: the other captain's turn)
	n = mt->n_veto;
	Room_Ground(e);
	mode = Room_Mode(e, 0);
	Arranged_Controls(0, e);
	gap = Vt_TitleGap();
	gw = Room_GridW(ro);
	cols = n > VT_ONE_COL ? 2 : 1;
	rows = max(1, (n + cols - 1) / cols);
	cw = min((float)VT_COL_W, (gw - (cols - 1) * VT_COL_GAP) / cols);
	ch = min((float)VT_CARD_H, (Room_BandMax(mode, gap) - (rows - 1) * VT_GAP) / rows);
	gh = rows * ch + (rows - 1) * VT_GAP;
	Room_Layout(max(gh, Room_SideH(max(ro->n_us, ro->n - ro->n_us))), mode, gap, &L);
	gy = L.gy + (L.band - gh) / 2;
	Vt_Title(mt, &L, gap, e);
	L.row_y = Room_LobbyRowY();   // (the lobby's row: down by the page's foot, the chat's room over it)
	Room_Sides(ro, &L, e);
	Room_Route(&L, e);
	for (i = 0; i < n; i++) {   // down the first column, then the second
		float gx = cx - (cols * cw + (cols - 1) * VT_COL_GAP) / 2 + (i / rows) * (cw + VT_COL_GAP);
		Draw_VtCard(mt, Rect(gx, gy + (i % rows) * (ch + VT_GAP), cw, ch), i, e);
	}
	LobbyChat_Draw(Room_FootY(&L), e);   // (the lobby's chat, up to whose turn it is)
	Arranged_Asks(0, e);   // (over it all)
}

qbool Veto_Click(int id)
{
	const qwl_mm_t *mt = Arranged_Session();
	int i = id - HIT_VETO0;
	if (id < HIT_VETO0 || id > HIT_VETO_LAST) return false;
	if (!mt || i >= mt->n_veto || !Vt_MyTurn(mt)) return true;
	if (!Arranged_MockVeto(i)) QWL_API_MatchVeto(mt->veto[i].map);   // (the mock's: played out there)
	Sound_Play(mt->veto_ban ? QWL_SND_BACK : QWL_SND_CONFIRM);
	return true;
}

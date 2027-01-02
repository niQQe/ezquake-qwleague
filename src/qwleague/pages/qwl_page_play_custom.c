/*
QWLeague screen — PLAY's custom game (the web's /custom, laid out as it is;
the lobby's API: qwl_api.h's "custom games"): a private lobby that outlives
its rounds. Its card is the last under a mode's queues on PLAY (a press makes
one, set to that mode); while you're in one, PLAY is the lobby, scrolling as the web's page
does: its head (what it is; LEAVE, CLOSE LOBBY, PLAY at its right); on the left
the teams (TEAM 1, VS, TEAM 2 on a fine dot grid fading to the card's edges,
who's waiting under them) and the series (the maps in order as numbered
shots; under them the pool, every map the mode takes as a shot, the captain's
to add from); on the right the settings and who the captain could invite.
Only the captain changes anything; everyone else sees it as it is. A round
started is an ordinary match (the match's state finds it: the lobby's
screens, the game, its end), and the lobby comes back when it ends. Invites
to you toast whatever page is up (qwl_notify.c). The series card is a file of
its own (qwl_page_play_series.c; the two share qwl_page_play.h).
*/

#include "qwl_page_play.h"


static const char *const cu_mode_ids[CU_MODES] = { "1on1", "2on2", "4on4", "aim" };   // the server's CUSTOM_MODES
static const char *const cu_mode_names[CU_MODES] = { "1ON1", "2ON2", "4ON4", "AIM" };
static const char *const cu_fmt_names[CU_FMTS] = { "BEST OF  -  MOST MAPS WINS", "PLAY ALL  -  EVERY MAP PLAYED" };

// Sizes, the web's (web px, WP).
#define CU_HEAD_H   WP(112)   // the head: what it is, its buttons on its title's row
#define CU_GAP      WP(24)    // between the cards
#define CU_RIGHT_W  WP(384)   // the right column: settings, invite
#define CU_TEAMS_W  WP(896)   // the teams at most this wide, in the card's middle
#define CU_TEAMS_MIN WP(288)  // the teams' card at least this tall
#define CU_SLOT_H   WP(80)    // a player's slot
#define CU_SLOT_GAP WP(8)
#define CU_ROW_H    WP(44)    // a setting's control, an invite row
#define CU_BTN_H    WP(48)
#define CU_DOT_TILE WP(80)    // the dot grid's tile (8 dots across: the web's 10 px apart)
#define CU_DOT_A    0.08f     // ...its dots this strong
#define CU_SEARCH_DELAY 0.25  // typing stopped this long: the search asked
#define CU_ABORT_HOLD 1.0     // ABORT ROUND takes no click till it's shown this long (it comes up where PLAY was)
#define CU_DLG_W    WP(520)   // ABORT ROUND's / CLOSE LOBBY's question: this wide
#define CU_DLG_EASE 12.0f     // ...coming and going this fast (UI_Ease)

TRANSIENT static qwl_custom_t   cu_lobby;
TRANSIENT static qwl_cl_cands_t cu_cands;
TRANSIENT static qwl_scroll_t   cu_scroll;   // the lobby, scrolled...
TRANSIENT static qwl_scroll_t   cu_inv_scroll;   // ...the invite list, in its card
TRANSIENT static int  cu_drop;               // the dropdown open: 0 none, CU_MODE, CU_SERVER, CU_FMT
TRANSIENT static CEditBox cu_search;         // the invite search...
TRANSIENT static qbool cu_typing, cu_search_ready;
TRANSIENT static char cu_query[QWL_CL_QUERY + 1];   // ...what's been asked
TRANSIENT static double cu_typed_at;
TRANSIENT static int  cu_want_mode = -1;     // the card pressed on a mode: the lobby set to it once it's yours
TRANSIENT static int  cu_member[QWL_CL_MEMBERS];   // a member's user, by its hit slot as drawn (a refetch before the click can't move it)
TRANSIENT static double cu_abort_t0;        // since when ABORT ROUND shows (UI_Now; 0: it doesn't), PLAY's double click kept off it
TRANSIENT static int  cu_cand[QWL_CL_FOUND];       // a candidate's user, by its row
// ABORT ROUND's / CLOSE LOBBY's question: up, about which (CU_ABORT, CU_CLOSE:
// kept while it goes), how far in
TRANSIENT static struct { qbool up; int what; float k; } cu_confirm;

static const qwl_custom_t *Cu_Lobby(void)
{
	QWL_API_Custom(&cu_lobby);
	return &cu_lobby;
}

qbool PlayCustom_Up(void)
{
	const qwl_custom_t *L = Cu_Lobby();
	return L->state == QWL_LADDER_READY && L->status != QWL_CL_NONE;
}

// The mode's place in cu_mode_ids, -1 none.
static int Cu_ModeAt(const char *mode)
{
	int i;
	for (i = 0; i < CU_MODES; i++) if (!strcmp(mode, cu_mode_ids[i])) return i;
	return -1;
}

static const char *Cu_ModeName(const char *mode)
{
	int i = Cu_ModeAt(mode);
	return i >= 0 ? cu_mode_names[i] : UI_Upper(mode);
}

static const qwl_cl_member_t *Cu_Member(const qwl_custom_t *L, int user_id)
{
	int i;
	for (i = 0; i < L->member_n; i++) if (L->members[i].user_id == user_id) return &L->members[i];
	return NULL;
}

static int Cu_Seated(const qwl_custom_t *L, qwl_seat_t seat)
{
	int i, n = 0;
	for (i = 0; i < L->member_n; i++) if (L->members[i].seat == seat) n++;
	return n;
}

qbool PlCu_Mine(const qwl_custom_t *L)
{
	return L->is_captain && L->status == QWL_CL_OPEN;
}

// The custom game's own colour (the web's --color-type-custom: common's grey-blue).
color_t PlayCustom_Tone(void)
{
	return RarityColor(0, 255);
}

// ---------------------------------------------------------------------------
// drawing: the pieces every card uses

// A small label over a block (the web's: tiny, wide, faint).
static void Cu_Label(float x, float y, const char *text)
{
	qwl_text_t t = TLabel(WP(9.6f), COL_FG_FAINT);
	t.track = 0.22f;
	UI_TextAt(x, y, t, text);
}

float PlCu_Title(float x, float y, const char *text)
{
	qwl_text_t t = THead(WP(14), COL_FG_2);
	t.track = 0.2f;
	UI_TextAt(x, y, t, text);
	return UI_CapHeight(t);
}

// A small square action: its icon, named under the pointer.
static void Cu_Action(int id, qwl_rect_t r, const char *icon, const char *name, color_t ink)
{
	UI_IconButton(id, r, icon, COL_SURFACE_3, ink);
	if (UI_Hover() == id) UI_Tooltip(name);
}

qbool PlCu_On(int region, const int *also, int n)
{
	int i, h = UI_Hover();
	if (h == HIT_CU0 + region) return true;
	for (i = 0; i < n; i++) if (h == HIT_CU0 + also[i]) return true;
	return false;
}

// ---------------------------------------------------------------------------
// drawing: the head

// What it is in a line, its parts dotted apart: BEST OF 3 . STOCKHOLM . ANTILAG . ORB MODE.
static void Cu_Summary(float x, float y, const qwl_custom_t *L, int n)
{
	qwl_text_t t = TLabel(WP(10.9f), COL_FG_DIM);
	const char *parts[4];
	int k = 0, i;
	t.track = 0.22f;
	parts[k++] = L->playall ? (n ? va("PLAY ALL %d", n) : "PLAY ALL  -  NO MAPS YET") : n ? va("BEST OF %d", n) : "BEST OF  -  NO MAPS YET";
	parts[k++] = Match_ServerCity(L->region);
	if (L->antilag) parts[k++] = "ANTILAG";
	if (L->orb) parts[k++] = "ORB MODE";
	for (i = 0; i < k; i++) {
		if (i) {
			UI_Circle(x + WP(6), y + UI_CapHeight(t) / 2, WP(2), COL_FG_FAINT);
			x += WP(12);
		}
		x += UI_TextAt(x, y, t, parts[i]) + WP(6);
	}
}

// ROUND IN PROGRESS: a green pill, its dot pulsing; its left edge's x back.
static float Cu_RoundPill(float right, float cy)
{
	qwl_text_t t = TLabel(WP(11), COL_WIN);
	float w = WP(36) + UI_TextWidth(t, "ROUND IN PROGRESS"), h = WP(30);
	qwl_rect_t r = Rect(right - w, cy - h / 2, w, h);
	t.track = 0.12f;
	UI_NineSliceTint(r, h / 2, "rr-white", ColorMix(COL_BG, COL_WIN, 0.12f), 1.0f);
	UI_NineSliceTint(r, h / 2, "rim-white", COL_WIN, 0.4f);
	UI_Circle(r.x + WP(16), cy, WP(4), UI_Pulse(QWL_HEX_WIN, 255));
	UI_TextAt(r.x + WP(26), cy - UI_CapHeight(t) / 2, t, "ROUND IN PROGRESS");
	return r.x;
}

// The head: CUSTOM GAME . INVITE ONLY with its lock, the mode big, what it
// is under it; its buttons at the right, centred on all of that's height.
static void Draw_CuHead(qwl_rect_t r, const qwl_custom_t *L, int n)
{
	qwl_text_t k = TLabel(WP(10), PlayCustom_Tone()), t = THead(WP(60), COL_WHITE);
	float x = r.x + r.w, ty = r.y + WP(26), sy = ty + UI_CapHeight(t) + WP(16);
	// (from the kicker's top to the summary's foot)
	float by = (r.y + sy + UI_CapHeight(TLabel(WP(10.9f), COL_FG_DIM))) / 2 - CU_BTN_H / 2;
	const qwl_cl_member_t *cap = Cu_Member(L, L->captain_id);
	k.track = 0.3f;
	UI_PicTint(Rect(r.x, r.y + WP(1), WP(13), WP(13)), "icon-lock", PlayCustom_Tone(), 1.0f);
	UI_TextAt(r.x + WP(20), r.y + WP(3), k, "CUSTOM GAME  -  INVITE ONLY");
	UI_TextAt(r.x, ty, t, Cu_ModeName(L->mode));
	Cu_Summary(r.x, sy, L, n);

	// its buttons, from the right: PLAY (or BACK TO LOBBY), CLOSE LOBBY, LEAVE
	if (L->status != QWL_CL_IN_ROUND || !L->is_captain) cu_abort_t0 = 0;
	else if (!cu_abort_t0) cu_abort_t0 = UI_Now();
	if (L->status == QWL_CL_IN_ROUND) {
		if (L->is_captain) {
			x -= WP(200);
			UI_Button(HIT_CU0 + CU_ABORT, Rect(x, by, WP(200), CU_BTN_H), BTN_DANGER, "ABORT ROUND", 0);
			if (UI_Hover() == HIT_CU0 + CU_ABORT) UI_Tooltip("END THE ROUND AND TAKE EVERYONE BACK TO THE LOBBY");
			x -= WP(12);
		}
		x = Cu_RoundPill(x, by + CU_BTN_H / 2) - WP(12);
	}
	else if (PlCu_Mine(L)) {
		qwl_rect_t b;
		x -= WP(170);
		b = Rect(x, by, WP(170), CU_BTN_H);
		if (L->start_blocker[0]) {
			UI_ButtonOff(b, "PLAY");
			UI_Region(HIT_CU0 + CU_START, b);   // (named under the pointer: why not)
			if (UI_Hover() == HIT_CU0 + CU_START) UI_Tooltip(UI_Upper(L->start_blocker));
		}
		else UI_Button(HIT_CU0 + CU_START, b, BTN_PRIMARY, "PLAY", 0.35f);
		x -= WP(12) + WP(170);
		UI_Button(HIT_CU0 + CU_CLOSE, Rect(x, by, WP(170), CU_BTN_H), BTN_DANGER, "CLOSE LOBBY", 0);
		if (UI_Hover() == HIT_CU0 + CU_CLOSE) UI_Tooltip("EVERYONE IS SENT OUT AND OPEN INVITES ARE CANCELLED");
		x -= WP(12);
	}
	else if (cap) {
		qwl_text_t wt = TBody(WP(14), COL_FG_DIM);
		const char *says = va("Waiting for %s to start the round.", cap->username);
		x -= UI_TextWidth(wt, says);
		UI_TextAt(x, by + CU_BTN_H / 2 - UI_CapHeight(wt) / 2, wt, says);
		x -= WP(20);
	}
	x -= WP(130);
	UI_Button(HIT_CU0 + CU_LEAVE, Rect(x, by, WP(130), CU_BTN_H), BTN_MUTED, "LEAVE", 0);
	if (UI_Hover() == HIT_CU0 + CU_LEAVE)
		UI_Tooltip(L->status == QWL_CL_IN_ROUND ? "THE ROUND KEEPS GOING WITHOUT YOU IN THE LOBBY"
		           : L->is_captain && L->member_n > 1 ? "THE CAPTAIN ARMBAND PASSES TO SOMEONE ELSE"
		           : "YOU CAN COME BACK ONLY IF THE CAPTAIN INVITES YOU AGAIN");
}

// ---------------------------------------------------------------------------
// drawing: the teams, who's waiting

// The teams' ground: a fine dot grid (gfx/qwl/dot-tile), fading out toward
// the card's edges as the web's mask fades it.
static void Cu_Dots(qwl_rect_t r)
{
	float x, y, fx = r.w * 0.22f, fy = r.h * 0.22f;
	UI_ClipBegin(r);
	for (y = r.y; y < r.y + r.h; y += CU_DOT_TILE)
		for (x = r.x; x < r.x + r.w; x += CU_DOT_TILE)
			UI_PicTint(Rect(x, y, CU_DOT_TILE, CU_DOT_TILE), "dot-tile", COL_WHITE, CU_DOT_A);
	UI_WashLeft(r, 0, COL_ROW, 1.0f, fx);   // the card's own colour over its edges
	UI_WashRight(r, 0, COL_ROW, 1.0f, fx);
	UI_PicTint(Rect(r.x, r.y, r.w, fy), "ramp-down", COL_ROW, 1.0f);
	UI_PicTint(Rect(r.x, r.y + r.h - fy, r.w, fy), "ramp", COL_ROW, 1.0f);
	UI_ClipEnd();
}

// A player in a team's slot (the web's): their portrait (round) large, the name big,
// CAPTAIN in the custom game's colour or YOU under it, on a plate washed in
// the team's colour from its left; the captain's moves on it under the
// pointer, on a pill at its right (to the other team, to the bench, the
// armband, out).
static void Draw_CuSlot(qwl_rect_t r, const qwl_custom_t *L, int mi, int slot, qwl_seat_t seat)
{
	const qwl_cl_member_t *m = &L->members[mi];
	qbool me = m->user_id == Me_Now()->id, cap = m->user_id == L->captain_id, mine = PlCu_Mine(L);
	color_t tc = seat == QWL_SEAT_TEAM1 ? COL_TEAM1 : COL_TEAM2;
	qwl_text_t nt = THead(WP(18), COL_WHITE), ct = TLabel(WP(9.6f), PlayCustom_Tone()), yt = TBody(WP(11.2f), COL_FG_FAINT);
	float av = WP(56), cy = r.y + r.h / 2, ab = WP(28), x = r.x + WP(12) + av + WP(14);
	int acts[4] = { CU_SWAP0 + slot, CU_BENCH0 + slot, CU_CAPT0 + slot, CU_KICK0 + slot };
	ct.track = 0.2f; nt.track = 0.04f;
	cu_member[slot] = m->user_id;
	UI_NineSliceTint(r, CU_RAD, "rr-white", COL_SURFACE, 1.0f);
	UI_WashLeft(r, CU_RAD, tc, 0.14f, r.w * 0.7f);
	UI_NineSliceTint(r, CU_RAD, "rim-white", ColorMix(COL_BORDER, tc, 0.35f), 1.0f);
	UI_Avatar(Rect(r.x + WP(12), cy - av / 2, av, av), m->avatar[0] ? m->avatar : NULL, 1.0f);
	if (cap || me) {
		UI_TextFit(x, cy - UI_CapHeight(nt) - WP(4), nt, r.x + r.w - x - WP(12), m->username);
		if (cap) UI_TextAt(x, cy + WP(7), ct, "CAPTAIN");
		else UI_TextAt(x, cy + WP(7), yt, "You");
	}
	else UI_TextFit(x, cy - UI_CapHeight(nt) / 2, nt, r.x + r.w - x - WP(12), m->username);
	if (!mine) return;
	UI_Region(HIT_CU0 + CU_SLOT0 + slot, r);   // (before its actions: they win over it)
	if (!PlCu_On(CU_SLOT0 + slot, acts, 4)) return;
	{
		int n = me ? 2 : 4;
		float pw = n * ab + (n - 1) * WP(4) + WP(8), ax;
		qwl_rect_t pill = Rect(r.x + r.w - WP(8) - pw, cy - (ab + WP(8)) / 2, pw, ab + WP(8));
		UI_Drop(pill, WP(14), 0.6f);
		UI_NineSliceTint(pill, WP(8), "rr-white", COL_SURFACE_2, 1.0f);
		ax = pill.x + WP(4);
		Cu_Action(HIT_CU0 + CU_SWAP0 + slot, Rect(ax, pill.y + WP(4), ab, ab),
		          seat == QWL_SEAT_TEAM1 ? "icon-chevron" : "icon-chevron-left",
		          seat == QWL_SEAT_TEAM1 ? "MOVE TO TEAM 2" : "MOVE TO TEAM 1", COL_FG_2);
		ax += ab + WP(4);
		Cu_Action(HIT_CU0 + CU_BENCH0 + slot, Rect(ax, pill.y + WP(4), ab, ab), "icon-chevron-up", "MOVE TO THE BENCH", COL_FG_2);
		if (me) return;
		ax += ab + WP(4);
		Cu_Action(HIT_CU0 + CU_CAPT0 + slot, Rect(ax, pill.y + WP(4), ab, ab), "icon-star", "MAKE CAPTAIN", COL_FG_2);
		ax += ab + WP(4);
		Cu_Action(HIT_CU0 + CU_KICK0 + slot, Rect(ax, pill.y + WP(4), ab, ab), "icon-trash", "REMOVE FROM THE LOBBY", COL_LOSS);
	}
}

static void Draw_CuOpenSlot(qwl_rect_t r, const qwl_custom_t *L)
{
	qwl_text_t t = TBody(WP(12), COL_FG_FAINT);
	UI_NineSliceTint(r, CU_RAD, "rr-white", COL_WELL, 1.0f);
	UI_NineSliceTint(r, CU_RAD, "rim-white", COL_BORDER_STRONG, 0.7f);
	UI_TextBox(r, t, HA_CENTER, VA_MIDDLE,
	           !PlCu_Mine(L) ? "Open slot" : Cu_Seated(L, QWL_SEAT_BENCH) ? "Move a player here" : "Invite someone to fill this slot");
}

// A team: its name in its colour, n/size, its slots.
static void Draw_CuTeam(qwl_rect_t r, const qwl_custom_t *L, qwl_seat_t seat, int *slot)
{
	qwl_text_t ht = THead(WP(16), seat == QWL_SEAT_TEAM1 ? COL_TEAM1 : COL_TEAM2), ct = TLabel(WP(12), COL_FG_FAINT);
	float y = r.y + WP(32);
	int i, n = 0;
	ht.track = 0.2f;
	UI_TextAt(r.x + WP(4), r.y, ht, seat == QWL_SEAT_TEAM1 ? "TEAM 1" : "TEAM 2");
	UI_TextBox(Rect(r.x, r.y + WP(2), r.w - WP(4), 0), ct, HA_RIGHT, VA_TOP, va("%d/%d", Cu_Seated(L, seat), L->team_size));
	for (i = 0; i < L->member_n && *slot < QWL_CL_MEMBERS; i++) {
		if (L->members[i].seat != seat) continue;
		Draw_CuSlot(Rect(r.x, y, r.w, CU_SLOT_H), L, i, (*slot)++, seat);
		y += CU_SLOT_H + CU_SLOT_GAP;
		n++;
	}
	for (; n < L->team_size; n++, y += CU_SLOT_H + CU_SLOT_GAP) Draw_CuOpenSlot(Rect(r.x, y, r.w, CU_SLOT_H), L);
}

// A chip in the waiting row: who, a tag after the name (NULL: none) in its
// colour, an invite's look (only its outline, the name dimmer), and room
// left at its right for buttons. Plain data.
typedef struct {
	const char *name, *tag;
	color_t     tag_c;
	qbool       invited;
	float       extra;
} cu_chip_t;

// The chip, its top left at (x, y); its width.
static float Draw_CuChip(float x, float y, const cu_chip_t *c)
{
	qwl_text_t nt = THead(WP(14), c->invited ? COL_FG_DIM : COL_WHITE), tt = TLabel(WP(8.8f), c->tag_c);
	float h = WP(34), w = WP(14) + UI_TextWidth(nt, c->name) + (c->tag ? WP(8) + UI_TextWidth(tt, c->tag) : 0) + WP(12) + c->extra;
	qwl_rect_t r = Rect(x, y, w, h);
	tt.track = 0.2f;
	if (!c->invited) UI_NineSliceTint(r, h / 2, "rr-white", COL_SURFACE_2, 1.0f);
	UI_NineSliceTint(r, h / 2, "rim-white", COL_BORDER, c->invited ? 0.8f : 1.0f);
	x += WP(14);
	x += UI_TextAt(x, y + h / 2 - UI_CapHeight(nt) / 2, nt, c->name) + WP(8);
	if (c->tag) UI_TextAt(x, y + h / 2 - UI_CapHeight(tt) / 2, tt, c->tag);
	return w;
}

// A seat button on benched player s's chip, its left edge at x, its middle at
// cy: TEAM 1 / TEAM 2 in its colour (that team full: quiet, not pressable); its width.
static float Cu_SeatButton(int s, float x, float cy, qwl_seat_t seat, const qwl_custom_t *L)
{
	int id = HIT_CU0 + (seat == QWL_SEAT_TEAM1 ? CU_T1_0 : CU_T2_0) + s;
	qbool full = Cu_Seated(L, seat) >= L->team_size;
	color_t c = seat == QWL_SEAT_TEAM1 ? COL_TEAM1 : COL_TEAM2;
	const char *what = seat == QWL_SEAT_TEAM1 ? "TEAM 1" : "TEAM 2";
	qwl_text_t t = TLabel(WP(9.6f), full ? COL_FG_FAINT : c);
	float w, h = WP(22);
	qwl_rect_t r;
	t.track = 0.12f;
	w = UI_TextWidth(t, what) + WP(16);
	r = Rect(x, cy - h / 2, w, h);
	UI_NineSliceTint(r, h / 2, "rim-white", full ? COL_BORDER : c, !full && UI_Hover() == id ? 1.0f : 0.6f);
	UI_TextBox(r, t, HA_CENTER, VA_MIDDLE, what);
	if (!full) UI_Region(id, r);
	return w;
}

#define CU_CHIPS_ROW WP(42)

// Who's waiting to play (the web's box under the teams): the benched (to a
// team, out), the invited (taken back); its height. Nothing waiting: 0.
static float Draw_CuWaiting(qwl_rect_t r, const qwl_custom_t *L, int *slot)
{
	float x, y, ab = WP(24), w;
	qbool mine = PlCu_Mine(L);
	int i, rows = 1;
	cu_chip_t chip;
	if (!Cu_Seated(L, QWL_SEAT_BENCH) && !L->invite_n) return 0;
	UI_NineSliceTint(r, CU_RAD, "rim-white", COL_BORDER, 0.6f);
	Cu_Label(r.x + WP(12), r.y + WP(12), "WAITING TO PLAY");
	x = r.x + WP(12);
	y = r.y + WP(32);
	for (i = 0; i < L->member_n && *slot < QWL_CL_MEMBERS; i++) {
		const qwl_cl_member_t *m = &L->members[i];
		float extra = 0, bx;
		int s;
		if (m->seat != QWL_SEAT_BENCH) continue;
		s = (*slot)++;
		cu_member[s] = m->user_id;
		if (mine) extra = WP(150) + (m->user_id != Me_Now()->id ? ab + WP(4) : 0);
		if (x + WP(240) + extra > r.x + r.w && x > r.x + WP(12)) { x = r.x + WP(12); y += CU_CHIPS_ROW; rows++; }
		chip.name = m->username;
		chip.tag = m->user_id == L->captain_id ? "CAPTAIN" : NULL;
		chip.tag_c = PlayCustom_Tone();
		chip.invited = false;
		chip.extra = extra;
		w = Draw_CuChip(x, y, &chip);
		if (mine) {
			bx = x + w - WP(8) - extra;
			bx += Cu_SeatButton(s, bx, y + WP(17), QWL_SEAT_TEAM1, L) + WP(6);
			bx += Cu_SeatButton(s, bx, y + WP(17), QWL_SEAT_TEAM2, L) + WP(6);
			if (m->user_id != Me_Now()->id) Cu_Action(HIT_CU0 + CU_KICK0 + s, Rect(bx, y + WP(5), ab, ab), "icon-trash",
			                                          "REMOVE FROM THE LOBBY", COL_LOSS);
		}
		x += w + WP(8);
	}
	for (i = 0; i < L->invite_n; i++) {
		const qwl_cl_invite_t *v = &L->invites[i];
		float extra = L->is_captain ? ab + WP(4) : 0;
		if (x + WP(200) > r.x + r.w && x > r.x + WP(12)) { x = r.x + WP(12); y += CU_CHIPS_ROW; rows++; }
		chip.name = v->username;
		chip.tag = "INVITED";
		chip.tag_c = COL_FG_FAINT;
		chip.invited = true;
		chip.extra = extra;
		w = Draw_CuChip(x, y, &chip);
		if (L->is_captain) Cu_Action(HIT_CU0 + CU_REVOKE0 + i, Rect(x + w - WP(8) - ab, y + WP(5), ab, ab), "icon-trash",
		                             "CANCEL THE INVITE", COL_LOSS);
		x += w + WP(8);
	}
	return WP(32) + rows * CU_CHIPS_ROW + WP(4);
}

// How tall what's waiting will draw (Draw_CuWaiting's rows, guessed the same way): 0 with none.
static float Cu_WaitingH(const qwl_custom_t *L)
{
	int n = Cu_Seated(L, QWL_SEAT_BENCH) + L->invite_n;
	return n ? WP(32) + (1 + (n - 1) / 3) * CU_CHIPS_ROW + WP(4) : 0;
}

// The teams' content: the two sides, and what's waiting under them.
static float Cu_TeamsContentH(const qwl_custom_t *L)
{
	float w = Cu_WaitingH(L);
	return WP(32) + max(1, L->team_size) * (CU_SLOT_H + CU_SLOT_GAP) + (w > 0 ? WP(24) + w : 0);
}

// The teams card (the web's, h tall: the spare height the column has): the
// dot grid, TEAM 1 . VS . TEAM 2 at a readable width in its middle, who's
// waiting under them.
static void Draw_CuTeams(qwl_rect_t r, const qwl_custom_t *L)
{
	float iw = min(CU_TEAMS_W, r.w - 2 * WP(32)), vs = WP(64), tw = (iw - vs - 2 * WP(32)) / 2, ch = Cu_TeamsContentH(L);
	float x = r.x + (r.w - iw) / 2, y = r.y + (r.h - ch) / 2, th = WP(32) + max(1, L->team_size) * (CU_SLOT_H + CU_SLOT_GAP);
	int slot = 0;
	qwl_text_t vt = THead(WP(36), COL_FG_FAINT);
	UI_Box(r, COL_ROW);
	Cu_Dots(RInset(r, 1));
	Draw_CuTeam(Rect(x, y, tw, th), L, QWL_SEAT_TEAM1, &slot);
	vt.track = 0.08f;
	UI_TextBox(Rect(x + tw + WP(32), y + WP(32), vs, th - WP(32)), vt, HA_CENTER, VA_MIDDLE, "VS");
	Draw_CuTeam(Rect(x + tw + vs + 2 * WP(32), y, tw, th), L, QWL_SEAT_TEAM2, &slot);
	Draw_CuWaiting(Rect(x, y + th + WP(24) - CU_SLOT_GAP, iw, Cu_WaitingH(L)), L, &slot);
}

// ---------------------------------------------------------------------------
// drawing: the settings, the invites

// The servers' names for the dropdown (city, your ping, offline / no
// antilag) into names, each pointing into cu_server_names (this frame's: as
// many as the list, more than va's ring holds); the lobby's own into *sel.
TRANSIENT static char cu_server_names[QWL_CL_SERVERS][64];
static int Cu_ServerNames(const qwl_custom_t *L, const char **names, int *sel)
{
	int i;
	*sel = 0;
	for (i = 0; i < L->server_n; i++) {
		const qwl_cl_server_t *s = &L->servers[i];
		char ping[16] = "";
		if (s->ping >= 0) snprintf(ping, sizeof(ping), "  -  %d MS", s->ping);
		snprintf(cu_server_names[i], sizeof(cu_server_names[i]), "%s%s%s", Match_ServerCity(s->region), ping,
		         !s->available ? "  -  OFFLINE" : L->antilag && !s->antilag ? "  -  NO ANTILAG" : "");   // (cut: a long city, for a label)
		names[i] = cu_server_names[i];
		if (!strcmp(s->region, L->region)) *sel = i;
	}
	return L->server_n;
}

// A setting on or off, antilag's, orb mode's (the web's toggle row): a
// rounded box, green while it's on, a square tick at its left; at, its hit.
static void Cu_Toggle(qwl_rect_t r, const qwl_custom_t *L, int at, qbool on, const char *label)
{
	qbool hot = UI_Hover() == HIT_CU0 + at;
	qwl_rect_t box = Rect(r.x + WP(12), r.y + r.h / 2 - WP(8), WP(16), WP(16));
	UI_NineSliceTint(r, WP(8), "rr-white", on ? ColorMix(COL_ROW, COL_WIN, 0.06f) : ColorMix(COL_ROW, COL_BG, 0.3f), 1.0f);
	UI_NineSliceTint(r, WP(8), "rim-white", on ? COL_WIN : COL_BORDER, on ? 0.5f : hot ? 1.0f : 0.6f);
	if (on) {
		UI_NineSliceTint(box, WP(4), "rr-white", COL_WIN, 1.0f);
		UI_PicTint(RInset(box, WP(3)), "icon-check", COL_BG, 1.0f);
	}
	else UI_NineSliceTint(box, WP(4), "rim-white", COL_BORDER_STRONG, 1.0f);
	UI_TextAt(box.x + box.w + WP(12), r.y + r.h / 2 - UI_CapHeight(TBody(WP(14), COL_FG)) / 2, TBody(WP(14), on ? COL_FG : COL_FG_DIM),
	          label);
	if (PlCu_Mine(L)) UI_Region(HIT_CU0 + at, r);
}

// The settings card's height (orb mode's row under MODE, always).
static float Cu_SettingsH(const qwl_custom_t *L)
{
	float toggles = WP(8) + CU_ROW_H + (L->antilag_available ? WP(8) + CU_ROW_H : 0);
	return CU_PAD + WP(20) + 3 * (WP(20) + WP(22) + CU_ROW_H) + toggles + CU_PAD;
}

// The settings card (the web's): MODE (orb mode under it), SERVER (and antilag under it), SERIES,
// each a label over its control; the captain's to change. The open dropdown
// last, over the rest.
static void Draw_CuSettings(qwl_rect_t r, const qwl_custom_t *L)
{
	qbool mine = PlCu_Mine(L), inert = qwl_ui.inert;
	const char *servers[QWL_CL_SERVERS];
	int sn, ss, mode = max(0, Cu_ModeAt(L->mode));
	qwl_rect_t in = RInset(r, CU_PAD), md, sv, fm;
	float y = in.y + WP(20) + WP(20);
	UI_Box(r, COL_ROW);
	PlCu_Title(in.x, in.y + WP(2), "SETTINGS");
	Cu_Label(in.x, y, "MODE");
	md = Rect(in.x, y + WP(22), in.w, CU_ROW_H);
	y += WP(22) + CU_ROW_H;
	Cu_Toggle(Rect(in.x, y + WP(8), in.w, CU_ROW_H), L, CU_ORB, L->orb, "Orb mode");   // (under MODE's dropdown: it opens over it)
	y += WP(8) + CU_ROW_H + WP(20);
	Cu_Label(in.x, y, "SERVER");
	sv = Rect(in.x, y + WP(22), in.w, CU_ROW_H);
	sn = Cu_ServerNames(L, servers, &ss);
	y += WP(22) + CU_ROW_H;
	if (L->antilag_available) {
		Cu_Toggle(Rect(in.x, y + WP(8), in.w, CU_ROW_H), L, CU_ANTILAG, L->antilag, "Antilag");
		y += WP(8) + CU_ROW_H;
	}
	y += WP(20);
	Cu_Label(in.x, y, "SERIES");
	fm = Rect(in.x, y + WP(22), in.w, CU_ROW_H);
	qwl_ui.inert = inert || !mine;   // (not the captain's, or a round on: shown, not pressable)
	if (cu_drop != CU_MODE) UI_Dropdown(md, HIT_CU0 + CU_MODE, cu_mode_names, CU_MODES, mode, false);
	if (cu_drop != CU_SERVER && sn) UI_Dropdown(sv, HIT_CU0 + CU_SERVER, servers, sn, ss, false);
	if (cu_drop != CU_FMT) UI_Dropdown(fm, HIT_CU0 + CU_FMT, cu_fmt_names, CU_FMTS, L->playall ? 1 : 0, false);
	if (cu_drop == CU_MODE) UI_Dropdown(md, HIT_CU0 + CU_MODE, cu_mode_names, CU_MODES, mode, true);
	if (cu_drop == CU_SERVER && sn) UI_Dropdown(sv, HIT_CU0 + CU_SERVER, servers, sn, ss, true);
	if (cu_drop == CU_FMT) UI_Dropdown(fm, HIT_CU0 + CU_FMT, cu_fmt_names, CU_FMTS, L->playall ? 1 : 0, true);
	qwl_ui.inert = inert;
}

// One player you could invite (the web's row): portrait (a green dot
// online), the name (and . friend), INVITE, else why not.
static void Draw_CuCand(qwl_rect_t r, const qwl_cl_cand_t *c, int i)
{
	static const struct { const char *reason, *says; } why[] = {
		{ "member", "Here" }, { "in_lobby", "In a lobby" }, { "in_match", "In match" }, { "invited", "Invited" }
	};
	qwl_text_t nt = TBody(WP(14), c->available ? COL_FG : COL_FG_FAINT), ft = TBody(WP(12), COL_FG_FAINT);
	float av = WP(32), cy = r.y + r.h / 2, x = r.x + WP(6) + av + WP(10), nw;
	const char *says = "";
	int k;
	cu_cand[i] = c->user_id;
	UI_Avatar(Rect(r.x + WP(6), cy - av / 2, av, av), c->avatar[0] ? c->avatar : NULL, 1.0f);
	if (c->online) {
		float dx = r.x + WP(6) + av / 2 + av * 0.35f, dy = cy + av * 0.35f;   // on the round portrait's edge, low right
		UI_Circle(dx, dy, WP(6), COL_ROW);
		UI_Circle(dx, dy, WP(4), COL_WIN);
	}
	nw = UI_TextWidth(nt, c->username);
	nw = min(nw, r.x + r.w - WP(100) - x);
	UI_TextFit(x, cy - UI_CapHeight(nt) / 2, nt, nw, c->username);
	if (c->friend_) UI_TextAt(x + nw + WP(4), cy - UI_CapHeight(ft) / 2, ft, " -  friend");
	if (c->available) {
		UI_Button(HIT_CU0 + CU_INV0 + i, Rect(r.x + r.w - WP(84), cy - WP(15), WP(80), WP(30)), BTN_MUTED, "INVITE", 0);
		return;
	}
	for (k = 0; k < (int)(sizeof(why) / sizeof(why[0])); k++) if (!strcmp(c->reason, why[k].reason)) says = why[k].says;
	UI_TextBox(Rect(r.x, r.y, r.w - WP(8), r.h), ft, HA_RIGHT, VA_MIDDLE, says);
}

// The invite card (the captain's; the web's fills the column's rest): the
// search, then who comes back (their friends while it's empty), the list
// scrolling in what's left of the card (the wheel on it), a thumb at its right.
static void Draw_CuInvite(qwl_rect_t r, const qwl_custom_t *L, float dt)
{
	qwl_rect_t in = RInset(r, CU_PAD), list;
	float y = in.y + WP(20) + WP(16) + WP(40) + WP(12), row = CU_ROW_H + WP(2);
	int i;
	UI_Box(r, COL_ROW);
	PlCu_Title(in.x, in.y + WP(2), "INVITE PLAYERS");
	if (!cu_search.max) CEditBox_Init(&cu_search, QWL_CL_QUERY, 32);   // (TRANSIENT: zeroed by a live reload)
	UI_TextField(HIT_CU0 + CU_SEARCH, Rect(in.x, in.y + WP(36), in.w, WP(40)), &cu_search, "Search any player", cu_typing, FIELD_PLAIN);
	if ((!cu_search_ready || curtime - cu_typed_at > CU_SEARCH_DELAY) && strcmp(cu_query, cu_search.text)) {
		strlcpy(cu_query, cu_search.text, sizeof(cu_query));
		UI_ScrollReset(&cu_inv_scroll);   // a new search: from its top
	}
	cu_search_ready = true;
	QWL_API_CustomCandidates(L->id, cu_query, &cu_cands);
	if (cu_cands.state != QWL_LADDER_READY || !cu_cands.count) {
		qwl_text_t t = TBody(WP(12), COL_FG_FAINT);
		const char *says = cu_cands.state != QWL_LADDER_READY ? "Looking..." : cu_query[0] ? "No players found."
		                 : "Type a name - your friends show here first.";
		UI_TextAt(in.x + WP(6), y + WP(8), t, says);
		return;
	}
	list = Rect(in.x, y, in.w, in.y + in.h - y);
	UI_ScrollStep(&cu_inv_scroll, dt);
	cu_inv_scroll.max = max(0.0f, cu_cands.count * row - WP(2) - list.h);
	UI_Region(HIT_CU0 + CU_INVLIST, list);   // (first: its rows' buttons win over it)
	UI_ClipBegin(list);
	for (i = 0; i < cu_cands.count; i++) {
		float ry = list.y + i * row - cu_inv_scroll.pos;
		if (ry + CU_ROW_H < list.y || ry > list.y + list.h) continue;
		Draw_CuCand(Rect(list.x, ry, list.w - (cu_inv_scroll.max > 0 ? WP(10) : 0), CU_ROW_H), &cu_cands.items[i], i);
	}
	UI_ClipEnd();
	UI_ScrollThumb(Rect(list.x + list.w - WP(4), list.y, WP(4), list.h), &cu_inv_scroll);
}

// A lobby just made from a mode's PLAY (PlayCustom_Enter): set to that mode,
// once it's in and yours.
static void Cu_WantedMode(const qwl_custom_t *L)
{
	qwl_cl_patch_t p;
	if (cu_want_mode < 0 || L->status != QWL_CL_OPEN || !L->is_captain) return;
	if (strcmp(L->mode, cu_mode_ids[cu_want_mode])) {
		memset(&p, 0, sizeof(p));
		p.set = QWL_CLP_MODE;
		strlcpy(p.mode, cu_mode_ids[cu_want_mode], sizeof(p.mode));
		QWL_API_CustomPatch(L->id, &p);
	}
	cu_want_mode = -1;
}

// The lobby's entrance, its parts one after another (PLAY's clock: it
// arrives again as the lobby comes up, qwl_page_play.c): the i-th's 0..1.
#define CU_IN_STEP 0.07f
#define CU_IN_DUR  0.45f
#define CU_IN_RISE WP(26)   // a card rises this far into place...
#define CU_IN_SLIDE WP(40)  // ...the head and the right column slide this far in
static float Cu_In(int i)
{
	return ArriveIn(PageClock(), 0.04f + CU_IN_STEP * i, CU_IN_DUR);
}

// ---------------------------------------------------------------------------
// ABORT ROUND's and CLOSE LOBBY's question

// Whether the question still has something to ask about: you the captain,
// and for ABORT ROUND, a round on.
static qbool Cu_ConfirmStands(const qwl_custom_t *L)
{
	return L->is_captain && (cu_confirm.what != CU_ABORT || L->status == QWL_CL_IN_ROUND);
}

// ABORT ROUND's / CLOSE LOBBY's question, over the lobby: what it does to
// everyone, CANCEL and the button again; gone by itself once it can't stand.
static void Cu_ConfirmDraw(const qwl_custom_t *L, float dt)
{
	qwl_text_t body = TBody(WP(14), COL_FG_2);
	qwl_dialog_btn_t btn[2];
	qwl_dialog_t d;
	qwl_rect_t room;
	qbool ending = cu_confirm.what == CU_ABORT;
	const char *say = ending ? "The round ends for everyone, and you're all taken back to the lobby."
	                         : "Everyone is sent out of the lobby and its open invites are cancelled.";
	if (cu_confirm.up && !Cu_ConfirmStands(L)) cu_confirm.up = false;
	cu_confirm.k = UI_Ease(cu_confirm.k, cu_confirm.up ? 1.0f : 0.0f, dt, CU_DLG_EASE);
	if (cu_confirm.k < 0.01f) return;
	memset(&d, 0, sizeof(d));
	d.w = CU_DLG_W;
	d.h = UI_ParagraphHeight(body, CU_DLG_W - 2 * DIALOG_PAD, WP(21), say);
	d.kicker = "CUSTOM GAME";
	d.title = ending ? "ABORT THE ROUND?" : "CLOSE THE LOBBY?";
	d.tone = COL_LOSS;
	d.shade = d.close = HIT_CU0 + CU_CONFIRM_NO;
	btn[0].id = HIT_CU0 + CU_CONFIRM_YES; btn[0].label = ending ? "ABORT ROUND" : "CLOSE LOBBY"; btn[0].kind = BTN_DANGER;
	btn[1].id = HIT_CU0 + CU_CONFIRM_NO;  btn[1].label = "CANCEL"; btn[1].kind = BTN_MUTED;
	d.btn = btn;
	d.n_btn = 2;
	room = Dialog_Begin(&d, cu_confirm.k);
	UI_Paragraph(room.x, room.y, body, room.w, WP(21), say);
	Dialog_End();
}

// The lobby, the web's page: the head; on the left the teams
// (taking the height the screen has spare) over the series; on the right the
// settings over the invites (the captain's), filling the column down to the
// left's foot. All of it scrolls. Coming in: the head from the left, the
// teams and the series rising one after the other, the right column from the
// right.
void PlayCustom_Draw(float dt)
{
	const qwl_custom_t *L = Cu_Lobby();
	float x0 = WP(70), x1 = CW - WP(70), top = BAR_H + WP(24), e, old;
	float lw = x1 - x0 - CU_RIGHT_W - CU_GAP, rx = x1 - CU_RIGHT_W, y0, by, sh, teams, left, seth, inv_y, inv_h, bottom;
	if (L->status == QWL_CL_NONE) return;
	Cu_WantedMode(L);
	UI_ScrollStep(&cu_scroll, dt);
	UI_ClipBegin(Rect(-qwl_ui.ox, top - WP(10), CW + 2 * qwl_ui.ox, PAGE_BOTTOM - top + WP(10)));
	y0 = top - cu_scroll.pos;
	e = Cu_In(0); old = PushAlpha(e);
	Draw_CuHead(Rect(x0 - CU_IN_SLIDE * (1 - e), y0, x1 - x0, CU_HEAD_H), L, PlCu_MapCount(L));
	PopAlpha(old);
	by = y0 + CU_HEAD_H + CU_GAP;
	sh = PlCu_SeriesH(L, lw);
	teams = max(max(CU_TEAMS_MIN, Cu_TeamsContentH(L) + 2 * WP(32)), PAGE_BOTTOM - WP(24) - (top + CU_HEAD_H + CU_GAP) - CU_GAP - sh);
	left = by + teams + CU_GAP + sh;
	seth = Cu_SettingsH(L);
	inv_y = by + seth + WP(20);
	inv_h = max(WP(320), left - inv_y);
	e = Cu_In(1); old = PushAlpha(e);
	Draw_CuTeams(Rect(x0, by + CU_IN_RISE * (1 - e), lw, teams), L);
	PopAlpha(old);
	e = Cu_In(3); old = PushAlpha(e);
	PlCu_SeriesDraw(Rect(x0, by + teams + CU_GAP + CU_IN_RISE * (1 - e), lw, sh), L, dt);
	PopAlpha(old);
	if (L->is_captain) {
		e = Cu_In(4); old = PushAlpha(e);
		Draw_CuInvite(Rect(rx + CU_IN_SLIDE * (1 - e), inv_y, CU_RIGHT_W, inv_h), L, dt);
		PopAlpha(old);
	}
	e = Cu_In(2); old = PushAlpha(e);
	Draw_CuSettings(Rect(rx + CU_IN_SLIDE * (1 - e), by, CU_RIGHT_W, seth), L);   // (last: its dropdowns open over the invites)
	PopAlpha(old);
	UI_ClipEnd();
	bottom = max(left, L->is_captain ? inv_y + inv_h : by + seth);
	cu_scroll.max = max(0.0f, bottom + cu_scroll.pos + WP(24) - PAGE_BOTTOM);
	Draw_ScrollShade(&cu_scroll, 0, CW);
	Cu_ConfirmDraw(L, dt);   // (last: over all of it)
}

// ---------------------------------------------------------------------------
// the way into it (PLAY's card: qwl_page_play.c)

qbool PlayCustom_Takes(int base)
{
	return Cu_ModeAt(qwl_modes[base].id) >= 0;   // (not 4on4 X)
}

void PlayCustom_Enter(int base)
{
	if (Match_QueueState() != Q_IDLE) return;
	Sound_Play(QWL_SND_TICK);
	if (PlayCustom_Up()) return;   // (yours: PLAY shows it)
	cu_want_mode = Cu_ModeAt(qwl_modes[base].id);
	QWL_API_CustomCreate();
}

// ---------------------------------------------------------------------------
// input

static qbool Cu_ClickMember(const qwl_custom_t *L, int at)
{
	const qwl_cl_member_t *m;
	int s, kind;
	if (at < CU_SWAP0 || at >= CU_REVOKE0) return false;
	kind = (at - CU_SWAP0) / QWL_CL_MEMBERS;
	s = (at - CU_SWAP0) % QWL_CL_MEMBERS;
	if (!(m = Cu_Member(L, cu_member[s]))) return true;   // (gone since it was drawn)
	switch (kind) {
		case 0: QWL_API_CustomSeat(L->id, m->user_id, m->seat == QWL_SEAT_TEAM1 ? QWL_SEAT_TEAM2 : QWL_SEAT_TEAM1); break;
		case 1: QWL_API_CustomSeat(L->id, m->user_id, QWL_SEAT_BENCH); break;
		case 2: QWL_API_CustomCaptain(L->id, m->user_id); break;
		case 3: QWL_API_CustomKick(L->id, m->user_id); break;
		case 4: QWL_API_CustomSeat(L->id, m->user_id, QWL_SEAT_TEAM1); break;
		default: QWL_API_CustomSeat(L->id, m->user_id, QWL_SEAT_TEAM2); break;
	}
	Sound_Play(QWL_SND_TICK);
	return true;
}

// A dropdown's ids pressed: opened, shut, or an entry picked.
static qbool Cu_ClickDrop(const qwl_custom_t *L, int at)
{
	qwl_cl_patch_t p;
	memset(&p, 0, sizeof(p));
	if (at == CU_MODE || at == CU_SERVER || at == CU_FMT) { cu_drop = cu_drop == at ? 0 : at; Sound_Play(QWL_SND_TICK); return true; }
	if (at > CU_FMT && at <= CU_FMT + CU_FMTS) {
		p.set = QWL_CLP_FORMAT;
		p.playall = at == CU_FMT + 2;   // (the second: PLAY ALL)
	}
	else if (at > CU_MODE && at < CU_MODE + 1 + CU_MODES) {
		p.set = QWL_CLP_MODE;
		strlcpy(p.mode, cu_mode_ids[at - CU_MODE - 1], sizeof(p.mode));
	}
	else if (at > CU_SERVER && at < CU_SERVER + 1 + L->server_n) {
		p.set = QWL_CLP_REGION;
		strlcpy(p.region, L->servers[at - CU_SERVER - 1].region, sizeof(p.region));
	}
	else if (at == CU_MODE_LAST || at == CU_FMT_LAST || (at > CU_SERVER && at <= CU_SERVER_LAST)) { cu_drop = 0; return true; }
	else return false;
	cu_drop = 0;
	PlCu_SeriesForget();   // (a mode drops the maps it can't play: the server's list again)
	QWL_API_CustomPatch(L->id, &p);
	Sound_Play(QWL_SND_TICK);
	return true;
}

// The head's buttons, an invite taken back or sent, antilag or orb mode flipped: false, none of them.
static qbool Cu_ClickLobby(const qwl_custom_t *L, int at)
{
	qwl_cl_patch_t p;
	qbool head = at == CU_LEAVE || at == CU_CLOSE || at == CU_ABORT || at == CU_START;
	if (head && QWL_API_CustomOutcome().act.busy > 0) return true;   // (one on its way: a double click's second press isn't another)
	if (at == CU_ABORT && UI_Now() - cu_abort_t0 < CU_ABORT_HOLD) return true;   // (just in PLAY's place: PLAY pressed twice)
	if (at == CU_CLOSE || at == CU_ABORT) {   // asked first: it ends it for everyone
		cu_confirm.up = true;
		cu_confirm.what = at;
		Sound_Play(QWL_SND_TICK);
		return true;
	}
	if (at == CU_LEAVE) QWL_API_CustomLeave(L->id);
	else if (at == CU_START) {
		if (L->start_blocker[0]) return true;   // (shown greyed: its reason named under the pointer)
		QWL_API_CustomStart(L->id);
	}
	else if (at >= CU_REVOKE0 && at < CU_REVOKE0 + L->invite_n) QWL_API_CustomRevoke(L->id, L->invites[at - CU_REVOKE0].id);
	else if (at >= CU_INV0 && at < CU_INV0 + QWL_CL_FOUND) QWL_API_CustomInvite(L->id, cu_cand[at - CU_INV0]);
	else if (at == CU_ANTILAG || at == CU_ORB) {
		memset(&p, 0, sizeof(p));
		p.set = at == CU_ORB ? QWL_CLP_ORB : QWL_CLP_ANTILAG;
		p.antilag = !L->antilag;
		p.orb = !L->orb;
		QWL_API_CustomPatch(L->id, &p);
	}
	else return false;
	Sound_Play(at == CU_LEAVE ? QWL_SND_BACK : at == CU_START ? QWL_SND_CONFIRM : QWL_SND_TICK);
	return true;
}

// The question's yes: the lobby closed, or its round ended, for everyone.
static void Cu_ConfirmYes(const qwl_custom_t *L)
{
	cu_confirm.up = false;
	if (!Cu_ConfirmStands(L) || QWL_API_CustomOutcome().act.busy > 0) return;
	if (cu_confirm.what == CU_CLOSE) QWL_API_CustomClose(L->id);
	else QWL_API_CustomAbort(L->id);
	Sound_Play(QWL_SND_BACK);
}

qbool PlayCustom_Click(int id)
{
	const qwl_custom_t *L = Cu_Lobby();
	int at = id - HIT_CU0;
	if (L->status == QWL_CL_NONE) return false;
	if (cu_confirm.up) {   // the question up: only its own
		if (at == CU_CONFIRM_YES) Cu_ConfirmYes(L);
		else if (at == CU_CONFIRM_NO) { cu_confirm.up = false; Sound_Play(QWL_SND_BACK); }
		return true;
	}
	if (cu_drop && (at < CU_MODE || at > CU_FMT_LAST)) {   // a dropdown open: anywhere else shuts it
		cu_drop = 0;
		return true;
	}
	cu_typing = at == CU_SEARCH;
	if (at < 0 || at >= CU_SLOT0) return true;   // (PLAY is the lobby: nothing else on it; a slot's, a map's own ground: its actions show)
	if (!Cu_ClickLobby(L, at) && !Cu_ClickMember(L, at) && !PlCu_SeriesClick(L, at)) Cu_ClickDrop(L, at);
	return true;
}

qbool PlayCustom_Key(int key, wchar unichar)
{
	if (cu_confirm.up) {   // the question has the keys: ESC no, ENTER yes
		if (key == K_ESCAPE) { cu_confirm.up = false; Sound_Play(QWL_SND_BACK); }
		else if (key == K_ENTER || key == KP_ENTER) Cu_ConfirmYes(Cu_Lobby());
		return true;
	}
	if (cu_drop && key == K_ESCAPE) { cu_drop = 0; return true; }
	if (key == K_MWHEELUP || key == K_MWHEELDOWN) {
		int h = UI_Hover() - HIT_CU0;
		qbool list = h == CU_INVLIST || (h >= CU_INV0 && h < CU_INV0 + QWL_CL_FOUND);   // on the invite list: it, else the lobby
		UI_ScrollBy(list ? &cu_inv_scroll : &cu_scroll, (key == K_MWHEELDOWN ? 1 : -1) * (list ? 60 : 120));
		return true;
	}
	if (!cu_typing && (key == K_PGUP || key == K_PGDN)) { UI_ScrollBy(&cu_scroll, key == K_PGDN ? 400 : -400); return true; }
	if (!cu_typing) return false;
	if (key == K_ESCAPE || key == K_ENTER || key == KP_ENTER) cu_typing = false;
	else {
		CEditBox_Key(&cu_search, key, unichar);
		cu_typed_at = curtime;
	}
	return true;
}

void PlayCustom_Forget(void)
{
	cu_drop = 0;
	cu_confirm.up = false;
	cu_typing = false;
	UI_ScrollReset(&cu_scroll);
	PlCu_SeriesForget();
}

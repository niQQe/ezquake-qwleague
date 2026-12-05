/*
QWLeague match — the room: what the match's views stand in between the
ready check and its end (the website's match room, which /play shows a
player in one), both its phases: the lobby's vote (qwl_match_lobby.c, which
builds on what's here) and, here, 8. your match while its game's on, PLAY in
its place.

The room, either phase: the sides' light at the screen's edges on the
greys; the mode at the top left; your side down the left, theirs down the
right, each player's portrait framed in the side's kit, their name and
rating, your teammates' voice on theirs (pressed: their volume, a mute); a
band of maps between them, centred between the mode and the queue box,
under its title on its frame's middle run and over a line on the frame
mirrored under it, each half of a frame in its side's colour; your team's
voice a box in the bottom row, its right up to the queue box's place, HOW
YOU CONNECT across it (the game on: level with the queue box; the lobby's
lower, by the page's foot, its chat in that place). A map's card in a frame
(its shot, a band round it).

The game on: SERIES and its score, each side's figure in its colour; the
series' maps down the middle, a card each in the lobby's frame: one played
banded in its winner's colour, WON or LOST and the frags; the one on lit,
LIVE and its clock after its MAP n, the frags so far; the rest to come,
sunk (the decider, or not needed once it's decided). Under them where the
game stands: warming up, starting, on, or, off its server, the time left
to get back in red. Getting back into the game is the queue box's (RESUME /
REJOIN / READY), under it all as on every page; going anywhere else is the
nav's. An arranged match's controls (ANTILAG, SERVER) along the top right,
LEAVE LOBBY at the bottom right across from your team's voice, its refusals where the game's state is said.
The game on, its controls in a box at the top right: where the game stands
and a line on it, what KTX lets you do in it (ready, pause, a technical
timeout's answers) as buttons, and a Custom round's captain's BACK TO LOBBY.
*/

#include "qwl_match_internal.h"

#define ROOM_MODE_H   54      // the mode (Overwatch's ROLE QUEUE) at the top left, over your side: this tall...
#define ROOM_MODE_DY  60
#define ROOM_MODE_SUB 16      // ...what it is this far under it...
#define ROOM_MODE_SLIDE 30    // ...sliding in from this far left...
#define ROOM_MODE_MAX_W 900   // ...as wide as this at most (cut: an arranged match's controls are on the right)
#define ROOM_SIDE_ELO 0.62f   // a player's elo under their name, this much its size...
#define ROOM_NAME_GAP 20      // ...their name this far off it...
#define ROOM_NAME_W   300     // ...in this much room at most...
#define ROOM_ELO_GAP  6       // ..."ELO" this far after its number
#define ROOM_PLACEMENT "IN PLACEMENT"   // ...in its place, grey, for a player still in placement
#define ROOM_GRID_W   1080    // the maps between the sides: in this much of the width at most, kept this far off the sides' names
#define ROOM_GRID_CLEAR 48
#define ROOM_FRAME_UP   17    // the title's frame (measured off Overwatch's): its run over the title this far above its middle...
#define ROOM_FRAME_DOWN 41    // ...out at the screen's edges this far below it, stepping between at 45 degrees...
#define ROOM_HDR_LINE   2     // ...a thin line this thick...
#define ROOM_HDR_PAST   14    // ...from just past the fuses' outer ends; running in to this far short of their inner ends...
#define ROOM_HDR_SHORT  10
#define ROOM_HDR_R      10    // ...its corners this round...
#define ROOM_HDR_TAB_W  94    // ...a tab on it at the screen's edge, as solid as it, this long...
#define ROOM_HDR_TAB_H  9     // ...this thick, its inner end cut at 45 degrees
#define ROOM_TITLE_AT 35      // the title's middle at least this far under the bar...
#define ROOM_MODE_GAP 36      // ...its frame (all of it: a long title brings its bend in under the mode) at least this far under the mode
#define ROOM_BEND_GAP 8       // ...(its bend beside the mode, this far off it at least, else under it)
#define ROOM_CLEAR_MIN 14     // ...and this far off the maps and the sides (the same below), or as far as there's room for up to...
#define ROOM_CLEAR_MAX 40
#define ROOM_FOOT     14      // all of it ending this far over the queue box (as it rests), centred between the two
#define ROOM_SAY_H    20      // where the game stands, under it all: about this tall
#define ROOM_FRAME_CELL 16    // a map card's frame (qwl_assets.py's lobby_frame): a corner's cell...
#define ROOM_FRAME_IN   9.5f  // ...the shot this far in, its corners this round...
#define ROOM_FRAME_R    6.5f
#define ROOM_SINK_DIM   110   // ...sunk: the ground laid over it this much
#define ROOM_CARD_H   72      // the game on: a map's card this tall at least, as tall as the sides allow up to...
#define ROOM_CARD_MAX 116
#define ROOM_GAP      8       // ...this far apart...
#define ROOM_COL_W    600     // ...this wide at most...
#define ROOM_CARD_PAD 18      // ...what's on it this far in (at the least card's size)
#define ROOM_LIVE_H   16      // LIVE after the map being played's MAP n (the same)
#define ROOM_TITLE_CLEAR 30   // the title's frame open this far past SERIES and its score...
#define ROOM_SCORE_GAP 26     // ...its score this far after it, the dash this far either side
#define ROOM_DASH_GAP 18
#define ROOM_VOICE_GAP 24     // your team's voice bar (ROOM_VOICE_H tall) and HOW YOU CONNECT this far either side of the queue box's place
#define ROOM_FRAME_TONE 0.45f // the frame's halves in their sides' colours, toned this far toward the ground
#define ROOM_SLIDE    20      // the frames (and what's on them) sliding in from this far
#define ROOM_IN_T     0.35f   // what arrives takes this...
#define ROOM_STEP     0.06f   // ...a piece after another this far apart

// A side's player, by how many it has (1on1's alone: largest; 4on4's four the
// least): their portrait, their name's size.
// a side's portraits, names and the gap between its rows, by how many it has
// (an arranged match's lobby holds a roster's worth: down to 8 a side)
static const struct { float face, name, gap; } room_side_face[] = {
	{ 104, 32, 20 }, { 92, 30, 20 }, { 80, 28, 20 }, { 72, 26, 20 }, { 60, 24, 14 }, { 52, 22, 12 }, { 46, 21, 10 }, { 40, 20, 8 },
};

// ---------------------------------------------------------------------------
// the room, both phases'

void Room_Ground(float e)
{
	Backdrop_Match();             // the match's backdrop under it (the series over's summary's), in place of the ground
	MatchFx_SideEdge(false, e);   // each side's light at its edge: the sides are its colour
	MatchFx_SideEdge(true, e);
}

// The mode at the top left (RANKED 1ON1), what it is under it (BEST OF 3),
// sliding in, dy lower than the lobby has it. Returns where it is at rest
// (what's laid out round it holds still as it slides in).
qwl_rect_t Room_Mode(float e, float dy)
{
	float old = PushAlpha(e), x = ROOM_SIDE_X - ROOM_MODE_SLIDE * (1 - e), y = BAR_H + ROOM_MODE_Y + dy, sy, w, sw;
	qwl_text_t md = THead(ROOM_MODE_H, COL_FG), st = TLabel(14, COL_FG_2);
	md.track = 0.02f; st.track = 0.3f;
	if (Arranged_Tournament()) sy = Arranged_Lockup(x, y, &w) + ROOM_MODE_SUB;   // a fixture's: its tournament's name, what it is under it
	else {
		w = UI_TextWidth(md, Match_QueueName(0));
		w = min(w, ROOM_MODE_MAX_W);
		UI_TextFit(x, y, md, ROOM_MODE_MAX_W, Match_QueueName(0));
		sy = y + UI_CapHeight(md) + ROOM_MODE_SUB;
	}
	sw = 3 + UI_TextAt(x + 3, sy, st, Match_FoundSub());   // (not inside max: a macro, it'd draw it twice)
	w = max(w, sw);
	PopAlpha(old);
	return Rect(ROOM_SIDE_X, y, w, sy + UI_CapHeight(st) - y);
}

// A path of straight runs through n points, its corners rounded (r at
// most; a short run's less), thick, in c.
static void Room_RoundedPath(const float *x, const float *y, int n, float r, float thick, color_t c)
{
	float ax = x[0], ay = y[0];   // where it's got to
	int i, k;
	for (i = 1; i < n - 1; i++) {
		float d1x = x[i] - x[i - 1], d1y = y[i] - y[i - 1], d2x = x[i + 1] - x[i], d2y = y[i + 1] - y[i];
		float l1 = (float)sqrt(d1x * d1x + d1y * d1y), l2 = (float)sqrt(d2x * d2x + d2y * d2y), cut = min(r, min(l1, l2) / 2);
		float bx1 = x[i] - d1x / l1 * cut, by1 = y[i] - d1y / l1 * cut, bx2 = x[i] + d2x / l2 * cut, by2 = y[i] + d2y / l2 * cut;
		UI_Line(ax, ay, bx1, by1, thick, c);
		ax = bx1; ay = by1;
		for (k = 1; k <= 6; k++) {   // the corner: a curve from the one run into the next (its point the control)
			float u = k / 6.0f, v = 1 - u;
			float qx = v * v * bx1 + 2 * u * v * x[i] + u * u * bx2, qy = v * v * by1 + 2 * u * v * y[i] + u * u * by2;
			UI_Line(ax, ay, qx, qy, thick, c);
			ax = qx; ay = qy;
		}
	}
	UI_Line(ax, ay, x[n - 1], y[n - 1], thick, c);
}

// How far out from the middle the title's frame's bend sets off (its top
// end; it reaches ROOM_FRAME_UP + ROOM_FRAME_DOWN further, down to the
// edge's run): past the gap and the fuses either side of it...
static float Room_BendIn(float gap)
{
	return gap + LOBBY_BAR_W + ROOM_HDR_PAST;
}

// ...how far in from the left its bend reaches.
static float Room_BendX(float gap)
{
	return CW / 2 - Room_BendIn(gap) - (ROOM_FRAME_UP + ROOM_FRAME_DOWN);
}

// The title's frame, after Overwatch's: either side a thin line in from the
// screen's edge, low, stepping up at 45 degrees (its corners rounded) to run
// over the fuse to just short of the title; on it at the edge a lighter tab,
// its inner end cut. by: the fuses' middle; gap: their inner ends from cx.
// below: the same upside down (the ballot's, under the maps). k: how far
// in (the lines ignore the overall alpha: k carries it). Each half in its
// colour.
static void Room_Frame(float cx, float by, float gap, qbool below, float k, color_t left, color_t right)
{
	float f = below ? -1 : 1, yu = by - f * ROOM_FRAME_UP, yl = by + f * ROOM_FRAME_DOWN, ty = below ? yl : yl - ROOM_HDR_TAB_H;
	float y0 = UI_SnapY(ty), y1 = UI_SnapY(ty + ROOM_HDR_TAB_H), row = 1.0f / qwl_ui.s, y;   // (the tab a screen pixel a row: its cut sharp)
	int s;
	for (s = -1; s <= 1; s += 2) {   // the left, then the right, each in its colour (its lines out of the ground as it comes in: UI_Line keeps no alpha)
		color_t c = s < 0 ? left : right, line = ColorMix(COL_BG, c, k);
		float xt = cx + s * Room_BendIn(gap), edge = s < 0 ? 0 : CW;
		float px[4] = { edge, xt + s * (ROOM_FRAME_UP + ROOM_FRAME_DOWN), xt, cx + s * (gap - ROOM_HDR_SHORT) }, py[4] = { yl, yl, yu, yu };   // the step out from xt at 45 degrees, either way up
		Room_RoundedPath(px, py, 4, ROOM_HDR_R, ROOM_HDR_LINE, line);
		for (y = y0; y < y1 - row / 2; y += row) {   // the tab: its rows longest along the line it's on, shorter a row away (its end cut at 45 degrees)
			float w = ROOM_HDR_TAB_W - (below ? y - y0 : y1 - y - row);
			UI_Fill(Rect(s < 0 ? 0 : CW - w, y, w, row), c);   // (a fill keeps the alpha it's drawn under: the line's colour as it is)
		}
	}
}

// The title's frame at the highest: clear of the bar, and under the mode —
// all of it, should its bend come in under the mode (a long title's), else
// only its run at the edge, the bend beside the mode. What's under it all at
// the lowest: over the queue box at rest (it holds still as the box grows a
// row).
static float Room_Top(qwl_rect_t mode, float gap)
{
	qbool under = mode.x + mode.w + ROOM_BEND_GAP > Room_BendX(gap);
	return max(BAR_H + ROOM_TITLE_AT + ROOM_FRAME_UP, mode.y + mode.h + ROOM_MODE_GAP + (under ? ROOM_FRAME_UP : -ROOM_FRAME_DOWN));
}

#define ROOM_ROW_FOOT 14   // the lobby's bottom row this far over the page's foot

float Room_LobbyRowY(void)
{
	return Match_Frame()->page_bottom - ROOM_ROW_FOOT - ROOM_VOICE_H;
}

static float Room_Bottom(void)
{
	return Match_Frame()->queue_rest_top - ROOM_FOOT;
}

float Room_BandMax(qwl_rect_t mode, float gap)
{
	return Room_Bottom() - ROOM_FRAME_UP - ROOM_SAY_H / 2 - Room_Top(mode, gap) - 2 * (ROOM_FRAME_DOWN + ROOM_CLEAR_MIN);
}

// The band centred between the title's highest and the foot, as much air
// round it as there's room for; lifted only should the queue box as it is
// cover it.
void Room_Layout(float band, qwl_rect_t mode, float gap, qwl_room_t *L)
{
	float top = Room_Top(mode, gap), bottom = Room_Bottom(), now = Match_Frame()->queue_box.y - ROOM_FOOT, room, clear, slack, lift;
	room = bottom - ROOM_FRAME_UP - ROOM_SAY_H / 2 - top - band;
	clear = bound((float)ROOM_CLEAR_MIN, room / 2 - ROOM_FRAME_DOWN, (float)ROOM_CLEAR_MAX);
	slack = max(0.0f, room - 2 * (ROOM_FRAME_DOWN + clear));
	L->band = band;
	L->by = top + slack / 2;
	L->gy = L->by + ROOM_FRAME_DOWN + clear;
	L->byb = L->gy + band + clear + ROOM_FRAME_DOWN;
	lift = max(0.0f, L->gy + band + clear - now);
	L->by -= lift; L->gy -= lift; L->byb -= lift;
	L->said = L->byb + ROOM_FRAME_UP + ROOM_SAY_H / 2 <= now;   // (no room left under it all: the queue box and the cards say it)
	L->row_y = Match_Frame()->queue_rest_top;
}

void Room_Frames(const qwl_room_t *L, float gap, float e)
{
	color_t fl = ColorMix(Match_SideColor(false), COL_BG, ROOM_FRAME_TONE), fr = ColorMix(Match_SideColor(true), COL_BG, ROOM_FRAME_TONE);
	Room_Frame(CW / 2, L->by - ROOM_SLIDE * (1 - e), gap, false, e, fl, fr);
	Room_Frame(CW / 2, L->byb + ROOM_SLIDE * (1 - e), gap, true, e, fl, fr);   // (into the queue box, should it reach it: it's drawn over)
}

float Room_TitleY(const qwl_room_t *L, float e)
{
	return L->by - ROOM_FRAME_UP - ROOM_SLIDE * (1 - e);
}

float Room_SayY(const qwl_room_t *L, float e)
{
	return L->byb + ROOM_FRAME_UP + ROOM_SLIDE * (1 - e);
}

float Room_FootY(const qwl_room_t *L)
{
	return L->said ? Room_SayY(L, 1) + ROOM_SAY_H / 2 : L->gy + L->band;
}

static int Room_SideSize(int n)
{
	return min(max(n, 1), (int)(sizeof(room_side_face) / sizeof(room_side_face[0]))) - 1;
}

// A side's height: its players' rows.
float Room_SideH(int n)
{
	float face = room_side_face[Room_SideSize(n)].face, gap = room_side_face[Room_SideSize(n)].gap;
	return n < 1 ? 0 : face + (n - 1) * (face + gap);
}

// A side of n's player's name and, under it, their elo, as set (their sizes).
static void Room_SideText(int n, qwl_text_t *nt, qwl_text_t *et)
{
	float ns = room_side_face[Room_SideSize(n)].name;
	*nt = TName(ns, COL_WHITE);   // (a nickname: as they wrote it)
	*et = THead(ns * ROOM_SIDE_ELO, COL_WHITE);
}

// ...the elo's line ("1,234 ELO"): its width (an arranged match's: no
// ratings shown, the web's; its captain's CAPTAIN in their place; still in
// placement: IN PLACEMENT, its elo provisional).
static float Room_EloW(qwl_text_t et, const qwl_match_player_t *pl)
{
	if (Match_Arranged()) return UI_TextWidth(et, "CAPTAIN");
	if (!pl->ranked) return UI_TextWidth(et, ROOM_PLACEMENT);
	return UI_TextWidth(et, FmtThousands(pl->elo)) + ROOM_ELO_GAP + UI_TextWidth(et, "ELO");
}

// How far in from its edge of the screen a side reaches: its portraits and
// the widest of its names and elos.
static float Room_SideReach(const qwl_roster_t *ro, int first, int n)
{
	float fs = room_side_face[Room_SideSize(n)].face, w = 0;
	qwl_text_t nt, et;
	int i;
	Room_SideText(n, &nt, &et);
	for (i = first; i < first + n; i++) {
		float nw = UI_TextWidth(nt, QwPlain(ro->p[i].name)), ew = Room_EloW(et, &ro->p[i]);
		nw = min((float)ROOM_NAME_W, nw);
		w = max(w, max(nw, ew));
	}
	return n > 0 ? ROOM_SIDE_X + fs + ROOM_NAME_GAP + w : 0;
}

// The maps' column at most as wide as fits between the sides' names.
float Room_GridW(const qwl_roster_t *ro)
{
	float reach = max(Room_SideReach(ro, 0, ro->n_us), Room_SideReach(ro, ro->n_us, ro->n - ro->n_us));
	return min((float)ROOM_GRID_W, CW - 2 * (reach + ROOM_GRID_CLEAR));
}

// A side: a player a row, a square portrait framed in the side's colour and
// their name, their elo under it in their tier's colour (an arranged match's:
// no ratings, its captain's CAPTAIN; one in placement: IN PLACEMENT); yours
// on the left (portrait first), theirs on the right (name first), evenly
// down it.
static void Draw_RoomSide(const qwl_roster_t *ro, float x, float y, qbool right, int first, int n, float e)
{
	qwl_match_side_t sd = Match_Side(right);
	float fs = room_side_face[Room_SideSize(n)].face, row = fs + room_side_face[Room_SideSize(n)].gap;
	float ns = room_side_face[Room_SideSize(n)].name, nh, eh, gap = ns * 0.3f;
	qwl_text_t nt, et, lt = THead(ns * ROOM_SIDE_ELO, COL_FG_2), cap = THead(ns * ROOM_SIDE_ELO, COL_ACCENT_HOT);
	int i;
	Room_SideText(n, &nt, &et);
	nh = UI_CapHeight(nt);
	eh = UI_CapHeight(et);
	for (i = 0; i < n; i++) {
		int p = first + i, elo = ro->p[p].elo;
		float ry = y + i * row, dx = (right ? ROOM_SIDE_SLIDE : -ROOM_SIDE_SLIDE) * (1 - e);
		qwl_rect_t face = Rect(right ? x - fs + dx : x + dx, ry, fs, fs), pic = RInset(face, fs * (MATCH_FACE_LINE + MATCH_FACE_GAP));
		const char *num = FmtThousands(elo);
		qbool rated = !Match_Arranged(), line = rated || ro->p[p].captain;   // (an arranged match's: no ratings; its captain said)
		float ty = ry + (fs - nh - (line ? gap + eh : 0)) / 2;
		float tx = right ? face.x - ROOM_NAME_GAP - ROOM_NAME_W : face.x + face.w + ROOM_NAME_GAP;
		float ex = right ? face.x - ROOM_NAME_GAP - Room_EloW(et, &ro->p[p]) : tx;
		UI_AvatarSquare(pic, ro->p[p].avatar, 1.0f);
		MatchFx_KitFrame(face, MatchFx_KitRadius(face), &sd);   // its frame, a gap off it, the corners parallel
		if (!right) MatchVoice_Face(face, p);   // yours: ringed as they talk, their voice's state
		UI_TextBox(Rect(tx, ty, ROOM_NAME_W, nh), nt, right ? HA_RIGHT : HA_LEFT, VA_MIDDLE, QwPlain(ro->p[p].name));
		if (!rated) {
			if (line) UI_TextAt(right ? face.x - ROOM_NAME_GAP - UI_TextWidth(cap, "CAPTAIN") : tx, ty + nh + gap, cap, "CAPTAIN");
			continue;
		}
		if (!ro->p[p].ranked) {   // its elo provisional: not shown (the web's)
			UI_TextAt(ex, ty + nh + gap, lt, ROOM_PLACEMENT);
			continue;
		}
		et.color = QWL_RGB(tiers[ro->p[p].me ? TierFor(elo) : TierByElo(elo)].hex, 255);   // under the name its elo in its tier's colour, "ELO" after it in grey
		UI_TextAt(ex, ty + nh + gap, et, num);
		UI_TextAt(ex + UI_TextWidth(et, num) + ROOM_ELO_GAP, ty + nh + gap, lt, "ELO");
	}
}

// The sides on the band: yours on the left, theirs on the right, each
// centred on it (your teammates' voice on their portraits); your team's
// voice a box of its own under your side, its right ROOM_VOICE_GAP off the
// queue box's place, its top the bottom row's (L->row_y); an arranged
// match's LEAVE LOBBY across from it, under theirs.
void Room_Sides(const qwl_roster_t *ro, const qwl_room_t *L, float e)
{
	int side = ro->n_us, total = ro->n;
	float old = PushAlpha(e);
	Draw_RoomSide(ro, ROOM_SIDE_X, L->gy + (L->band - Room_SideH(side)) / 2, false, 0, side, e);
	Draw_RoomSide(ro, CW - ROOM_SIDE_X, L->gy + (L->band - Room_SideH(total - side)) / 2, true, side, total - side, e);
	PopAlpha(old);
	if (MatchVoice_Shown()) {
		const qwl_match_frame_t *mf = Match_Frame();
		qwl_rect_t qb = mf->queue_box;
		float vw = min(qb.w, qb.x - ROOM_VOICE_GAP - ROOM_SIDE_X);   // (its right as far off the queue box's place as HOW YOU CONNECT)
		qwl_rect_t vb = Rect(qb.x - ROOM_VOICE_GAP - vw - ROOM_SIDE_SLIDE * (1 - e), L->row_y, vw, ROOM_VOICE_H);
		old = PushAlpha(e);
		UI_Drop(vb, 18, 0.7f);
		MatchVoice_Bar(vb);
		PopAlpha(old);
	}
	{
		const qwl_match_frame_t *mf = Match_Frame();
		float lx = mf->queue_box.x + mf->queue_box.w + ROOM_VOICE_GAP;
		Arranged_Leave(Rect(lx + ROOM_SIDE_SLIDE * (1 - e), L->row_y, CW - ROOM_SIDE_X - lx, ROOM_VOICE_H), e);
	}
}

// ---------------------------------------------------------------------------
// how you connect: the website's lobby's choice, Direct or through a qwfwd
// proxy (the matchmaker's pick, till you change it; QWL_API_MatchRoute)

#define ROOM_ROUTE_W     420   // its box, right of the queue box (the voice bar's height): this wide at most...
#define ROOM_LEAVE_ROOM  260   // ...this much of the row's right end left to an arranged match's LEAVE LOBBY...
#define ROOM_ROUTE_BTN   130   // ...CHANGE this wide...
#define ROOM_ROUTE_BTN_H 40    // ...this tall
#define ROOM_LIST_W      460   // its list: this wide at least...
#define ROOM_LIST_ROW    50    // ...a route a row this tall...
#define ROOM_LIST_PAD    12    // ...this far in...
#define ROOM_LIST_GAP    10    // ...over the box, this far off it
#define ROOM_LIST_TICK   18    // ...the one you connect by ticked, this big

TRANSIENT static qbool      route_open;                     // the list is up
TRANSIENT static qwl_rect_t route_box;                      // the box as last drawn (none: not shown)
TRANSIENT static char       mock_route[QWL_MM_ROUTE_KEY];   // (mock) the one picked

// The mock lobby's routes (qwl_mock lobby), as the website's dev previews have them.
static const qwl_mm_route_t room_mock_routes[] = {
	{ "", "Direct", "", 24 }, { "x:1", "Lomma", "lomma.invalid:30000", 19 }, { "r:se", "Stockholm", "se.invalid:30000", 27 },
	{ "x:2", "Hamburg", "hamburg.invalid:30000", 33 }, { "x:3", "Amsterdam", "ams.invalid:30000", -1 },
};

// The routes to show (the server's; the mock's), how many, and the one you
// connect by ("" direct).
static int Room_Routes(const qwl_mm_route_t **routes, const char **chosen)
{
	const qwl_mm_t *mt = Match_Session();
	if (mt) {
		*routes = mt->routes;
		*chosen = mt->route;
		return mt->n_routes;
	}
	*routes = room_mock_routes;
	*chosen = mock_route;
	return Match_Mocking() ? (int)(sizeof(room_mock_routes) / sizeof(room_mock_routes[0])) : 0;
}

// The fastest of n routes (-1: no ping known).
static int Room_Fastest(const qwl_mm_route_t *r, int n)
{
	int i, best = -1;
	for (i = 0; i < n; i++) {
		if (r[i].ms >= 0 && (best < 0 || r[i].ms < r[best].ms)) best = i;
	}
	return best;
}

// A route's ping as it reads (a ring buffer's: for immediate use).
static const char *Room_RoutePing(const qwl_mm_route_t *r)
{
	return r->ms >= 0 ? va("%d MS", r->ms) : "PING NOT KNOWN";
}

void Room_Route(const qwl_room_t *L, float e)
{
	const qwl_match_frame_t *mf = Match_Frame();
	const qwl_mm_route_t *routes;
	const char *chosen;
	qwl_text_t tt = THead(17, COL_WHITE), st = TLabel(10, COL_FG_2);
	float lx = mf->queue_box.x + mf->queue_box.w + ROOM_VOICE_GAP;
	float room = CW - ROOM_SIDE_X - lx - (Match_Arranged() ? ROOM_LEAVE_ROOM : 0);
	float pad, ty, old;
	int n = Room_Routes(&routes, &chosen), at;
	qwl_rect_t btn;
	route_box = Rect(0, 0, 0, 0);
	if (n < 2 || room < 2 * ROOM_ROUTE_BTN) return;   // no choice (direct alone), or no room for one
	for (at = 0; at < n && strcmp(routes[at].key, chosen); at++) {}
	if (at == n) at = 0;   // (direct)
	route_box = Rect(lx + ROOM_SIDE_SLIDE * (1 - e), L->row_y, min(room, (float)ROOM_ROUTE_W), ROOM_VOICE_H);
	pad = (route_box.h - ROOM_ROUTE_BTN_H) / 2;
	btn = Rect(route_box.x + route_box.w - pad - ROOM_ROUTE_BTN, route_box.y + pad, ROOM_ROUTE_BTN, ROOM_ROUTE_BTN_H);
	tt.track = 0.04f;
	st.track = 0.25f;
	if (at == Room_Fastest(routes, n)) st.color = COL_WIN;   // the fastest there is: said in green
	old = PushAlpha(e);
	UI_Drop(route_box, 18, 0.7f);
	UI_Box(route_box, COL_ROW);
	ty = route_box.y + (route_box.h - (UI_CapHeight(tt) + 8 + UI_CapHeight(st))) / 2;
	UI_TextFit(route_box.x + pad, ty, tt, btn.x - 12 - route_box.x - pad, "HOW YOU CONNECT");
	UI_TextFit(route_box.x + pad, ty + UI_CapHeight(tt) + 8, st, btn.x - 12 - route_box.x - pad,
	           va("%s  -  %s", routes[at].key[0] ? UI_Upper(routes[at].label) : "DIRECT", Room_RoutePing(&routes[at])));
	UI_Button(HIT_RT_CHANGE, btn, route_open ? BTN_PRIMARY : BTN_MUTED, "CHANGE", 0);
	if (UI_Hover() == HIT_RT_CHANGE) UI_Tooltip("Connect to the match's server directly, or through a proxy");
	PopAlpha(old);
}

// A route's row in the list: ticked if it's yours, FASTEST beside its ping
// if it is; lit under the pointer.
static void Room_RouteRow(qwl_rect_t row, const qwl_mm_route_t *r, int id, qbool mine, qbool fastest)
{
	qwl_text_t nt = THead(15, mine ? COL_WHITE : COL_FG), pt = TLabel(10, fastest ? COL_WIN : COL_FG_2), ft = TLabel(9, COL_WIN);
	float x = row.x + ROOM_LIST_PAD + ROOM_LIST_TICK + 12, pw;
	pt.track = ft.track = 0.25f;
	if (mine || UI_Hover() == id) UI_Card(row, COL_ROW_HOT);
	if (mine) UI_PicTint(Rect(row.x + ROOM_LIST_PAD, row.y + (row.h - ROOM_LIST_TICK) / 2, ROOM_LIST_TICK, ROOM_LIST_TICK), "icon-check",
	                     COL_ACCENT, 1.0f);
	pw = UI_TextWidth(pt, Room_RoutePing(r));
	UI_TextBox(Rect(row.x, row.y, row.w - ROOM_LIST_PAD, row.h), pt, HA_RIGHT, VA_MIDDLE, Room_RoutePing(r));
	if (fastest) UI_TextBox(Rect(row.x, row.y, row.w - ROOM_LIST_PAD - pw - 14, row.h), ft, HA_RIGHT, VA_MIDDLE, "FASTEST");
	UI_TextBox(Rect(x, row.y, row.w / 2, row.h), nt, HA_LEFT, VA_MIDDLE, r->key[0] ? UI_Upper(r->label) : "DIRECT");
	UI_Region(id, row);
}

void Room_RoutePicker(void)
{
	const qwl_mm_route_t *routes;
	const char *chosen;
	int n = Room_Routes(&routes, &chosen), fastest = Room_Fastest(routes, n), i;
	float w, h;
	qwl_rect_t list;
	if (!route_open || route_box.w <= 0 || n < 2) {   // (the box gone: the list with it)
		route_open = false;
		return;
	}
	w = max(route_box.w, (float)ROOM_LIST_W);
	h = n * ROOM_LIST_ROW + 2 * ROOM_LIST_PAD;
	list = Rect(route_box.x + route_box.w - w, route_box.y - ROOM_LIST_GAP - h, w, h);   // over the box, flush with its right
	UI_Region(HIT_RT_BACK, Rect(0, 0, CW, CH));   // outside it: closes it
	UI_Drop(list, 24, 0.8f);
	UI_Box(list, COL_ROW_TOP);
	for (i = 0; i < n; i++) {
		qwl_rect_t row = Rect(list.x + ROOM_LIST_PAD, list.y + ROOM_LIST_PAD + i * ROOM_LIST_ROW, list.w - 2 * ROOM_LIST_PAD,
		                      ROOM_LIST_ROW);
		Room_RouteRow(row, &routes[i], HIT_RT0 + i, !strcmp(routes[i].key, chosen), i == fastest);
	}
}

qbool Room_RouteClick(int id)
{
	const qwl_mm_route_t *routes;
	const char *chosen;
	int n;
	if (id == HIT_RT_CHANGE) {
		route_open = !route_open;
		Sound_Play(QWL_SND_TICK);
		return true;
	}
	if (id == HIT_RT_BACK) {
		route_open = false;
		return true;
	}
	if (id < HIT_RT0 || id > HIT_RT_LAST) return false;
	route_open = false;
	n = Room_Routes(&routes, &chosen);
	if (id - HIT_RT0 >= n) return true;
	if (Match_Session()) QWL_API_MatchRoute(routes[id - HIT_RT0].key);   // yours at once, the server told
	else strlcpy(mock_route, routes[id - HIT_RT0].key, sizeof(mock_route));
	Sound_Play(QWL_SND_CONFIRM);
	return true;
}

// A map's card's frame: the shot across it (cut to the card's shape: its
// middle), dimmed `dim` in a card's colour under what goes on it, then the
// frame over it — a band in `bezel`, a dark line hugging the shot
// (ROOM_FRAME_IN in all: qwl_assets.py's lobby_frame). Returns the shot's rect.
qwl_rect_t Room_CardFrame(qwl_rect_t r, const char *map, color_t bezel, float dim)
{
	qwl_rect_t in = RInset(r, ROOM_FRAME_IN);
	UI_Card(in, COL_ROW);
	UI_PicRounded(in, MapShot(map), SHOT_ASPECT, ROOM_FRAME_R, 1.0f);
	UI_PicRoundedTintAt(in, in, "solid-white", COL_ROW, ROOM_FRAME_R, dim);
	UI_NineSlice(r, ROOM_FRAME_CELL, "lb-frame-dark", 1.0f);
	UI_NineSliceTint(r, ROOM_FRAME_CELL, "lb-frame-band", bezel, 1.0f);
	return in;
}

// ...sunk: the ground laid over it a little (the frame's own corners).
void Room_CardSink(qwl_rect_t r)
{
	UI_NineSliceTint(r, ROOM_FRAME_CELL, "rr-white", COL_BG, ROOM_SINK_DIM / 255.0f);
}

// ---------------------------------------------------------------------------
// the game's controls: what our servers' KTX lets you do in it, a button
// each (its command sent as if you'd typed it), in a box at the top right,
// level with the mode (left of an arranged match's controls): where the game
// stands over a line on what you can do, the buttons after them; and a
// Custom round's captain's BACK TO LOBBY (the web's: the round called off,
// its server shut, everyone back in the lobby), asked first. (A matchmade
// server takes no `break` once the match is on: no vote to end it, no
// stopping its countdown. Each team has 3 pauses, each over by itself after
// 2 minutes unless extended: the agent's k_pause settings.)

#define ROOM_CTL_H     40      // a control this tall (the route's CHANGE)...
#define ROOM_CTL_PAD   40      // ...its label's width and this...
#define ROOM_CTL_MIN   112     // ...at least this wide (short of room: no wider than that)...
#define ROOM_CTL_GAP   10      // ...this far apart
#define ROOM_CTL_BOX_H 64      // the box: this tall...
#define ROOM_CTL_IN    14      // ...what's in it this far in...
#define ROOM_CTL_SAY_W 330     // ...its words this wide at most (cut short of the mode)...
#define ROOM_CTL_SAY_MIN 120   // ...dropped if there's less room than this for them...
#define ROOM_CTL_CLEAR 40      // ...the box kept this far off the mode (no room even for its buttons: not drawn)
#define ROOM_ASK_W     560     // BACK TO LOBBY's question: this wide...
#define ROOM_ASK_LINE  24      // ...its words' lines this far apart

typedef struct { const char *label, *cmd, *tip; qwl_button_t kind; } room_ctl_t;
// What's in the box: where the game stands (its colour), a line on it, its buttons.
typedef struct { const char *state, *say; color_t tone; int n; room_ctl_t c[ROOM_CTL_MAX]; } room_ctls_t;

TRANSIENT static struct { qbool up; float k; double last; } back_ask;   // BACK TO LOBBY's question
TRANSIENT static room_ctls_t  room_ctls;     // the game's controls as last drawn (none: not drawn): a click's, if it's still there
TRANSIENT static qwl_custom_t room_custom;   // the Custom lobby you're in (the round's: yours to call off as its captain)
TRANSIENT static room_mock_t  room_mock;     // qwl_mock ingame's: the game as its words have it

static const char room_ask_say[] = "The match stops for everyone and you all go back to the lobby.";

// Players on the game's server (not its spectators).
static int Room_Playing(void)
{
	int i, n = 0;
	for (i = 0; i < MAX_CLIENTS; i++)
		if (cl.players[i].name[0] && !cl.players[i].spectator) n++;
	return n;
}

static qbool Room_Mocked(void)
{
	return !Match_Session() && Match_Mocking() && room_mock.on;
}

// The game as it stands: its phase, paused, a player gone (KTX's technical
// timeout: the game paused for them), you ready; the mock's as its words
// have it. False: not on its server (nor mocked).
static qbool Room_GameNow(room_mock_t *g)
{
	int mins, ours, theirs;
	if (Room_Mocked()) {
		*g = room_mock;
		return true;
	}
	if (!Match_OnServer()) return false;
	g->on = false;
	g->phase = Match_GamePhase(&mins, &ours, &theirs);
	g->paused = cl.paused != 0;
	g->timeout = g->paused && Room_Playing() < Match_Roster()->n;
	g->ready = QWL_Host_Ready(cl.playernum);
	g->custom = false;
	return true;
}

// What our servers' KTX lets you do in its game as it stands, into out (none
// off its server): in its warmup, ready up or back down; the game on,
// pause it; paused, unpause it or give it more time; with a player gone
// (KTX's technical timeout: the game paused for them), play on
// short-handed, more time for them, or the match called off. Its count
// (out->n).
static int Room_ControlsNow(room_ctls_t *out)
{
	room_mock_t g;
	memset(out, 0, sizeof(*out));
	out->tone = COL_ACCENT;
	if (!Room_GameNow(&g)) return 0;
	if (g.phase == KTX_WARMUP) {
		static const room_ctl_t ready = { "READY", "ready", NULL, BTN_PRIMARY }, unready = { "NOT READY", "break", NULL, BTN_MUTED };
		out->state = "WARMUP";
		out->say = g.ready ? "You're ready: waiting for the rest" : "Ready up when you're set";
		out->c[out->n++] = g.ready ? unready : ready;
	}
	else if (g.phase == KTX_COUNTDOWN) {
		out->state = "STARTING";
		out->say = "The match is about to begin";
	}
	else if (g.phase == KTX_LIVE && g.timeout) {   // a player gone: KTX's technical timeout
		out->state = "PLAYER MISSING";
		out->say = "Wait for them, play on, or call it off";
		out->tone = COL_LOSS;
		out->c[out->n++] = (room_ctl_t){ "PROCEED", "proceed", "Vote to play on short-handed", BTN_MUTED };
		out->c[out->n++] = (room_ctl_t){ "+2 MIN", "extend", "Give the missing player two more minutes", BTN_MUTED };
		out->c[out->n++] = (room_ctl_t){ "ABORT", "abort", "Call the match off: no result (early in the timeout only)", BTN_DANGER };
	}
	else if (g.phase == KTX_LIVE && g.paused) {
		out->state = "PAUSED";
		out->say = "It resumes by itself after 2 min";
		out->tone = QWL_RGB(QWL_HEX_WARN, 255);
		out->c[out->n++] = (room_ctl_t){ "UNPAUSE", "pause", "The game resumes 3 s after", BTN_PRIMARY };
		out->c[out->n++] = (room_ctl_t){ "+2 MIN", "extend", "Keep it paused two more minutes", BTN_MUTED };
	}
	else if (g.phase == KTX_LIVE) {
		out->state = "LIVE";
		out->say = "3 pauses a team, 2 min each";
		out->tone = COL_WIN;
		out->c[out->n++] = (room_ctl_t){ "PAUSE", "pause", "Pause the game for everyone (one of your team's 3)", BTN_MUTED };
	}
	return out->n;
}

// A Custom round's, and you its lobby's captain: BACK TO LOBBY yours.
static qbool Room_CanGoBack(void)
{
	const qwl_mm_t *mt = Match_Session();
	if (Room_Mocked()) return room_mock.custom;
	if (!mt || !mt->custom_lobby) return false;
	QWL_API_Custom(&room_custom);
	return room_custom.id == mt->custom_lobby && room_custom.is_captain && room_custom.status == QWL_CL_IN_ROUND
	    && room_custom.session_id == mt->session_id;
}

// A control's width (its label's, padded; min_w at least).
static float Room_CtlW(const char *label, float min_w)
{
	qwl_text_t t = TLabel(ROOM_CTL_H * 0.32f, COL_FG);   // (UI_Button's label)
	float w;
	t.track = 0.2f;
	w = UI_TextWidth(t, label) + ROOM_CTL_PAD;
	return max(w, min_w);
}

// The buttons' width all told: the game's, BACK TO LOBBY's (each min_w at least).
static float Room_CtlsW(const room_ctls_t *c, qbool back, float min_w)
{
	float w = back ? Room_CtlW("BACK TO LOBBY", min_w) + ROOM_CTL_GAP : 0;
	int i;
	for (i = 0; i < c->n; i++) w += Room_CtlW(c->c[i].label, min_w) + ROOM_CTL_GAP;
	return w - ROOM_CTL_GAP;
}

// Where the game stands in its colour over its line, at x in sw (none: no room).
static void Room_CtlsSay(const room_ctls_t *c, float x, float cy, float sw)
{
	qwl_text_t kt = TLabel(10, c->tone), it = TBody(13, COL_FG_2);
	float h = UI_CapHeight(kt) + 8 + UI_CapHeight(it);
	if (sw <= 0) return;
	kt.track = 0.3f;
	UI_TextFit(x, cy - h / 2, kt, sw, c->state);
	UI_TextFit(x, cy - h / 2 + UI_CapHeight(kt) + 8, it, sw, c->say);
}

// In from the right (e of the way), its right edge `right`, level with the
// mode and kept off it: short of room its words go, then its buttons narrow
// to their labels; no room even so, it isn't drawn.
static void Room_Controls(float e, qwl_rect_t mode, float right)
{
	room_ctls_t c;
	qbool back = Room_CanGoBack(), said;
	qwl_text_t kt = TLabel(10, COL_FG), it = TBody(13, COL_FG);
	float bw, sw, w, x, cy, old, min_w = ROOM_CTL_MIN, left = mode.x + mode.w + ROOM_CTL_CLEAR;
	qwl_rect_t box;
	int i;
	room_ctls.n = 0;
	if ((!Room_ControlsNow(&c) && !back) || e <= 0) return;
	bw = Room_CtlsW(&c, back, min_w);
	if (2 * ROOM_CTL_IN + bw > right - left) {
		min_w = 0;
		bw = Room_CtlsW(&c, back, min_w);
	}
	if (2 * ROOM_CTL_IN + bw > right - left) return;
	room_ctls = c;
	if (!c.state) { c.state = "CUSTOM GAME"; c.say = "End the round for everyone"; }   // (off its server: BACK TO LOBBY alone)
	kt.track = 0.3f;
	sw = UI_TextWidth(kt, c.state);
	w = UI_TextWidth(it, c.say);
	sw = max(sw, w);
	sw = min(sw, (float)ROOM_CTL_SAY_W);
	w = right - left - 2 * ROOM_CTL_IN - bw - 2 * ROOM_CTL_GAP;   // (the room the words have)
	sw = min(sw, w);
	said = sw >= ROOM_CTL_SAY_MIN;
	w = 2 * ROOM_CTL_IN + bw + (said ? sw + 2 * ROOM_CTL_GAP : 0);
	box = Rect(right - w + ROOM_SIDE_SLIDE * (1 - e), mode.y, w, ROOM_CTL_BOX_H);
	cy = box.y + box.h / 2;
	old = PushAlpha(e);
	UI_Drop(box, 18, 0.7f);
	UI_Box(box, COL_ROW);
	Room_CtlsSay(&c, box.x + ROOM_CTL_IN, cy, said ? sw : 0);
	x = box.x + box.w - ROOM_CTL_IN;
	if (back) {   // the rightmost: it ends the round
		float bt = Room_CtlW("BACK TO LOBBY", min_w);
		x -= bt;
		UI_Button(HIT_RC_LOBBY, Rect(x, cy - ROOM_CTL_H / 2, bt, ROOM_CTL_H), BTN_DANGER, "BACK TO LOBBY", 0);
		if (UI_Hover() == HIT_RC_LOBBY) UI_Tooltip("Shut the server down and take everyone back to the Custom game's lobby");
		x -= ROOM_CTL_GAP;
	}
	for (i = c.n - 1; i >= 0; i--) {   // from the right, the first leftmost
		float bt = Room_CtlW(c.c[i].label, min_w);
		x -= bt;
		UI_Button(HIT_RC0 + i, Rect(x, cy - ROOM_CTL_H / 2, bt, ROOM_CTL_H), c.c[i].kind, c.c[i].label, 0);
		if (UI_Hover() == HIT_RC0 + i && c.c[i].tip) UI_Tooltip(c.c[i].tip);
		x -= ROOM_CTL_GAP;
	}
	PopAlpha(old);
}

static void Room_ControlsAsk(void)
{
	static const qwl_dialog_btn_t btn[2] = { { HIT_RC_YES, "BACK TO LOBBY", BTN_DANGER }, { HIT_RC_NO, "CANCEL", BTN_MUTED } };
	qwl_text_t t = TBody(17, COL_FG_2);
	double now = UI_Now();
	qwl_dialog_t d;
	qwl_rect_t room;
	if (back_ask.up && !Room_CanGoBack()) back_ask.up = false;   // (the round over meanwhile, or the armband gone: nothing to ask)
	back_ask.k = UI_Ease(back_ask.k, back_ask.up ? 1.0f : 0.0f, (float)bound(0, now - back_ask.last, 0.1), 12.0f);
	back_ask.last = now;
	if (back_ask.k < 0.01f) return;
	memset(&d, 0, sizeof(d));
	d.w = ROOM_ASK_W;
	d.h = UI_ParagraphHeight(t, ROOM_ASK_W - 2 * DIALOG_PAD, ROOM_ASK_LINE, room_ask_say);
	d.kicker = "CUSTOM GAME";
	d.title = "BACK TO THE LOBBY?";
	d.tone = COL_LOSS;
	d.shade = d.close = HIT_RC_NO;
	d.btn = btn;
	d.n_btn = 2;
	room = Dialog_Begin(&d, back_ask.k);
	UI_Paragraph(room.x, room.y, t, room.w, ROOM_ASK_LINE, room_ask_say);
	Dialog_End();
}

qbool Room_ControlsClick(int id)
{
	room_ctls_t c;
	int i = id - HIT_RC0;
	if (id == HIT_RC_LOBBY) { back_ask.up = true; Sound_Play(QWL_SND_TICK); return true; }
	if (id == HIT_RC_NO) { back_ask.up = false; Sound_Play(QWL_SND_BACK); return true; }
	if (id == HIT_RC_YES) {
		back_ask.up = false;
		if (Room_Mocked()) Match_MockIdle();   // (the mock's: back out of it)
		else if (Room_CanGoBack()) QWL_API_CustomAbort(room_custom.id);
		Sound_Play(QWL_SND_CONFIRM);
		return true;
	}
	if (id < HIT_RC0 || id > HIT_RC_LAST) return false;
	Room_ControlsNow(&c);   // (as it stands: only what was pressed, not what took its place since, PAUSE in UNPAUSE's)
	if (i >= room_ctls.n || i >= c.n || strcmp(c.c[i].label, room_ctls.c[i].label)) return true;
	if (!Room_Mocked()) Cbuf_AddText(va("cmd %s\n", c.c[i].cmd));   // (KTX's: forwarded to the server as typed)
	Sound_Play(QWL_SND_CONFIRM);
	return true;
}

void Room_MockControls(const room_mock_t *g)
{
	room_mock = *g;
	room_mock.on = true;
}

qbool Room_ControlsKey(int key)
{
	if (back_ask.up && UI_Now() - back_ask.last > 0.5) back_ask.up = false;   // (its view gone: it went with it)
	if (!back_ask.up || key == K_MOUSE1 || key == K_MOUSE2) return false;
	if (key == K_ESCAPE || key == K_BACKSPACE) { back_ask.up = false; Sound_Play(QWL_SND_BACK); }
	return true;   // (the question up has the keys)
}

// ---------------------------------------------------------------------------
// the game on

// The frags on the map being played, yours and theirs: off its server as
// it plays, else the live feed's (false: none yet, or it's warming up).
static qbool Room_Frags(const qwl_live_t *g, int mine, qwl_ktx_t ph, int ours_on, int theirs_on, int *ours, int *theirs)
{
	int k;
	qbool known = false;
	if (ph == KTX_LIVE) { *ours = ours_on; *theirs = theirs_on; return true; }
	if (ph != KTX_NONE) return false;   // warming up, starting: nothing played yet
	*ours = *theirs = 0;
	for (k = 0; k < g->player_count; k++) {
		const qwl_live_player_t *p = &g->players[k];
		if (p->frags < 0) continue;
		if (p->team == mine) *ours += p->frags;
		else *theirs += p->frags;
		known = true;
	}
	return known;
}

// A figure pair, yours first ("32 - 18"), px big: its width...
static float Room_FiguresW(float px, int ours, int theirs)
{
	return UI_TextWidth(THead(px, COL_WHITE), va("%d  -  %d", ours, theirs));
}

// ...drawn right-aligned to x, centred on cy; its left edge.
static float Room_Figures(float x, float cy, float px, int ours, int theirs)
{
	qwl_text_t t = THead(px, COL_WHITE);
	float w = Room_FiguresW(px, ours, theirs);
	UI_TextAt(x - w, cy - UI_CapHeight(t) / 2, t, va("%d  -  %d", ours, theirs));
	return x - w;
}

// A map of the series, its card (Room_CardFrame): MAP n and its name at its
// left; at its right how it went (played), how it's going (on), or what's
// to come.
static void Room_Card(qwl_rect_t r, const qwl_live_t *g, int m, int mine, const int *frags, qbool frags_known, const char *clock, float e)
{
	int won = m < g->map_count ? g->map_winner[m] : 0, need = g->bestof / 2 + 1;
	qbool live = !won && m == g->map_index, decided = !g->fixed && (g->score[0] >= need || g->score[1] >= need);   // (a fixed series plays all its maps)
	const char *map = m < g->map_count && g->maps[m][0] ? UI_Upper(g->maps[m]) : "NOT DRAWN YET";
	color_t bezel = won ? Match_SideColor(won != mine) : live ? COL_WHITE : COL_BEZEL;
	float k = r.h / ROOM_CARD_H, pad = ROOM_CARD_PAD * k, old, cy, ty, x;   // (what's on it grows with it)
	qwl_text_t lt = TLabel(11 * k, live ? COL_WHITE : COL_FG_2), nt = THead(22 * k, COL_WHITE), st = TLabel(13 * k, COL_FG_2);
	qwl_rect_t in;
	lt.track = 0.3f; st.track = 0.25f;
	r = ROffset(r, 0, ROOM_CARD_SLIDE * (1 - e));
	old = PushAlpha(e);
	in = Room_CardFrame(r, m < g->map_count ? g->maps[m] : "", bezel, live ? ROOM_SHOT_CLEAR : ROOM_SHOT_DIM);
	cy = in.y + in.h / 2;

	// MAP n over its name; the one on, LIVE and its clock after MAP n (from the
	// left: they hold still as the frags and the minutes change)
	ty = cy - (UI_CapHeight(lt) + 7 * k + UI_CapHeight(nt)) / 2;
	x = in.x + pad + UI_TextAt(in.x + pad, ty, lt, va("MAP %d", m + 1));
	UI_TextAt(in.x + pad, ty + UI_CapHeight(lt) + 7 * k, nt, map);
	if (live) {
		float lh = ROOM_LIVE_H * k, lcy = ty + UI_CapHeight(lt) / 2, fr = in.x + in.w - pad - (frags_known ? Room_FiguresW(26 * k, frags[0], frags[1]) + 16 * k : 0);
		x += 12 * k;
		x += UI_LiveBadge(x, lcy - lh / 2, lh) + 10 * k;
		if (clock[0]) {
			float cw = UI_TextWidth(lt, clock);
			UI_TextFit(x, lcy - UI_CapHeight(lt) / 2, lt, fr - x, clock);
			x += min(cw, fr - x);
		}
	}

	// at its right: WON / LOST and the frags; the frags so far; else what's to come
	x = in.x + in.w - pad;
	if (won) {
		int ours = g->map_score[m][mine - 1], theirs = g->map_score[m][2 - mine];
		if (ours || theirs) x = Room_Figures(x, cy, 26 * k, ours, theirs) - 16 * k;
		st.color = won == mine ? COL_WIN : COL_LOSS;
		UI_TextAt(x - UI_TextWidth(st, won == mine ? "WON" : "LOST"), cy - UI_CapHeight(st) / 2, st, won == mine ? "WON" : "LOST");
	}
	else if (live) {
		if (frags_known) Room_Figures(x, cy, 26 * k, frags[0], frags[1]);
	}
	else {
		const char *say = decided ? "NOT NEEDED" : !g->fixed && m == g->bestof - 1 && g->bestof > 1 ? "DECIDER" : "TO COME";
		st.color = COL_FG_DIM;
		UI_TextAt(x - UI_TextWidth(st, say), cy - UI_CapHeight(st) / 2, st, say);
	}
	if (!won && !live) Room_CardSink(r);   // to come: sunk, as the lobby's once its vote's closed
	PopAlpha(old);
}

void Room_Draw(void)
{
	int mine, games, first, shown, k, mins, ours_on, theirs_on, frags[2];
	const qwl_live_t *g = Match_Series(&mine);
	const qwl_roster_t *ro = Match_Roster();
	float t = PageClock(), cx = CW / 2, rejoin = Match_RejoinLeft(), sides, ch, gh, cw, tw, gap, right;
	qwl_ktx_t ph = Match_GamePhase(&mins, &ours_on, &theirs_on);
	qwl_text_t tt = THead(50, COL_WHITE), num = THead(50, Match_SideColor(false)), dash = THead(50, COL_FG_DIM);
	qwl_rect_t mode;
	qwl_room_t L;
	qbool known;
	char clock[32], us[8], them[8];
	if (!g) return;
	snprintf(us, sizeof(us), "%d", g->score[mine - 1]);
	snprintf(them, sizeof(them), "%d", g->score[2 - mine]);
	tt.track = 0.02f;
	tw = UI_TextWidth(tt, "SERIES") + ROOM_SCORE_GAP + UI_TextWidth(num, us) + ROOM_DASH_GAP + UI_TextWidth(dash, "-") + ROOM_DASH_GAP + UI_TextWidth(num, them);   // the title: SERIES and its score...
	gap = tw / 2 + ROOM_TITLE_CLEAR;   // ...its frame open round it
	known = Room_Frags(g, mine, ph, ours_on, theirs_on, &frags[0], &frags[1]);
	strlcpy(clock, ph == KTX_LIVE ? va("%d MIN LEFT", mins) : ph == KTX_WARMUP ? "WARMUP" : ph == KTX_COUNTDOWN ? "STARTING" : UI_Upper(g->status), sizeof(clock));

	// the maps as tall as the sides allow (the frames clear them both), no taller than the room has
	Room_Ground(ArriveIn(t, 0, ROOM_IN_T));
	mode = Room_Mode(ArriveIn(t, 0, ROOM_IN_T), ROOM_MODE_DY);
	right = Arranged_Controls(ROOM_MODE_DY, ArriveIn(t, 0, ROOM_IN_T));   // (an arranged match's: ANTILAG, SERVER)
	Room_Controls(ArriveIn(t, ROOM_STEP, ROOM_IN_T), mode, right - ROOM_CTL_GAP);   // the game's, left of them
	games = max(max(g->bestof, g->map_count), g->map_index + 1);   // (as ACTIVE GAMES counts them)
	games = bound(1, games, QWL_FEED_MAPS);
	first = bound(0, g->map_index - SHOT_REEL_SHOWN / 2, max(0, games - SHOT_REEL_SHOWN));   // SHOT_REEL_SHOWN at most, round the live map
	shown = min(games - first, SHOT_REEL_SHOWN);
	sides = Room_SideH(max(ro->n_us, ro->n - ro->n_us));
	ch = bound((float)ROOM_CARD_H, (sides - (shown - 1) * ROOM_GAP) / shown, (float)ROOM_CARD_MAX);
	ch = min(ch, (Room_BandMax(mode, gap) - (shown - 1) * ROOM_GAP) / shown);
	gh = shown * ch + (shown - 1) * ROOM_GAP;
	Room_Layout(max(gh, sides), mode, gap, &L);
	cw = min((float)ROOM_COL_W, Room_GridW(ro));

	// the title: SERIES and its score, each side's figure in its colour; its frame, and the one under the maps
	{
		float e = ArriveIn(t, ROOM_STEP, ROOM_IN_T), old = PushAlpha(e), x = cx - tw / 2, y = Room_TitleY(&L, e) - UI_CapHeight(tt) / 2;
		Room_Frames(&L, gap, e);
		x += UI_TextAt(x, y, tt, "SERIES") + ROOM_SCORE_GAP;
		x += UI_TextAt(x, y, num, us) + ROOM_DASH_GAP;
		x += UI_TextAt(x, y, dash, "-") + ROOM_DASH_GAP;
		num.color = Match_SideColor(true);
		UI_TextAt(x, y, num, them);
		PopAlpha(old);
	}

	Room_Sides(ro, &L, ArriveIn(t, ROOM_STEP, ROOM_IN_T));

	// the series' maps down the middle, one after another (a long series': the ones round the live map)
	for (k = 0; k < shown; k++)
		Room_Card(Rect(cx - cw / 2, L.gy + (L.band - gh) / 2 + k * (ch + ROOM_GAP), cw, ch), g, first + k, mine, frags, known, clock,
		          ArriveIn(t, ROOM_STEP * (2 + k), ROOM_IN_T));

	// under them, in the frame upside down: where the game stands
	if (L.said) {
		float e = ArriveIn(t, ROOM_STEP * (2 + shown), ROOM_IN_T), old = PushAlpha(e);
		qwl_text_t sub = TLabel(16, rejoin >= 0 || Match_Refused()[0] ? COL_LOSS : COL_FG_2);
		const char *say = rejoin >= 0 ? Match_RejoinSay(rejoin)   // (first: off the server, the forfeit's clock is running)
		                : Match_Refused()[0] ? UI_Upper(Match_Refused())   // the server said no to something you did here (a swap ...)
		                : ph == KTX_WARMUP ? "WARMUP  -  READY UP WHEN YOU'RE SET"
		                : ph == KTX_COUNTDOWN ? "THE MATCH IS STARTING"
		                : va("MAP %d OF %d  -  %s", g->map_index + 1, max(1, g->bestof), g->map[0] ? UI_Upper(g->map) : "ON NOW");
		sub.track = 0.3f;
		UI_TextBox(Rect(0, Room_SayY(&L, e), CW, 0), sub, HA_CENTER, VA_MIDDLE, say);
		PopAlpha(old);
	}
	Arranged_Asks(ROOM_MODE_DY, ArriveIn(t, 0, ROOM_IN_T));   // (an arranged match's questions to you, over it)
	Arranged_DrawDialogs();
	MatchVoice_Popup();   // a teammate's volume, over all of it
	Room_ControlsAsk();   // BACK TO LOBBY's question, over everything
}

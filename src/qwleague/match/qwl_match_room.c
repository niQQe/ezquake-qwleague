/*
QWLeague match — the room: what the match's views stand in between the
ready check and its end (the website's match room, which /play shows a
player in one), both its phases: the lobby's vote (qwl_match_lobby.c) and,
here, 8. your match while its game's on, PLAY in its place.

The room, either phase: the sides' light at the screen's edges on the
greys; the mode at the top left; your side down the left, theirs down the
right, each player's portrait framed in the side's kit, their name and
rating, your teammates' voice on theirs (pressed: their volume, a mute); a
band of maps between them, centred between the mode and the queue box,
under its title on its frame's middle run and over a line on the frame
mirrored under it, each half of a frame in its side's colour; your team's
voice a box at the foot, at the left, level with the queue box.

The game on: SERIES and its score, each side's figure in its colour; the
series' maps down the middle, a card each in the lobby's frame: one played
banded in its winner's colour, WON or LOST and the frags; the one on lit,
LIVE and its clock after its MAP n, the frags so far; the rest to come,
sunk (the decider, or not needed once it's decided). Under them where the
game stands: warming up, starting, on, or, off its server, the time left
to get back in red. Getting back into the game is the queue box's (RESUME /
REJOIN / READY), under it all as on every page; going anywhere else is the
nav's.
*/

#include "qwl_match_internal.h"

#define ROOM_MODE_DY  60      // the mode at the top left this much lower than the lobby has it (PLAY's nav over it)
#define ROOM_TITLE_AT 35      // the title's middle at least this far under the bar...
#define ROOM_MODE_GAP 36      // ...its frame (all of it: a long title brings its bend in under the mode) at least this far under the mode
#define ROOM_BEND_GAP 8       // ...(its bend beside the mode, this far off it at least, else under it)
#define ROOM_CLEAR_MIN 14     // ...and this far off the maps and the sides (the same below), or as far as there's room for up to...
#define ROOM_CLEAR_MAX 40
#define ROOM_FOOT     14      // all of it ending this far over the queue box (as it rests), centred between the two
#define ROOM_SAY_H    20      // where the game stands, under it all: about this tall
#define ROOM_CARD_H   72      // a map's card: this tall at least, as tall as the sides allow up to...
#define ROOM_CARD_MAX 116
#define ROOM_GAP      8       // ...this far apart...
#define ROOM_COL_W    600     // ...this wide at most
#define ROOM_LIVE_H   16      // LIVE after the map being played's MAP n (at the least card's size)
#define ROOM_VOICE_H  74      // your team's voice bar, a box under your side: as wide as the queue box (short of it), this tall...
#define ROOM_VOICE_GAP 24     // ...this far off it at least
#define ROOM_FRAME_TONE 0.45f // the frame's halves in their sides' colours, toned this far toward the ground
#define ROOM_SLIDE    20      // the frames (and what's on them) sliding in from this far
#define ROOM_IN_T     0.35f   // what arrives takes this...
#define ROOM_STEP     0.06f   // ...a piece after another this far apart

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

// A map of the series, its card (Lobby_CardFrame): MAP n and its name at its
// left; at its right how it went (played), how it's going (on), or what's
// to come.
static void Room_Card(qwl_rect_t r, const qwl_live_t *g, int m, int mine, const int *frags, qbool frags_known, const char *clock, float e)
{
	int won = m < g->map_count ? g->map_winner[m] : 0, need = g->bestof / 2 + 1;
	qbool live = !won && m == g->map_index, decided = !g->fixed && (g->score[0] >= need || g->score[1] >= need);   // (a fixed series plays all its maps)
	const char *map = m < g->map_count && g->maps[m][0] ? UI_Upper(g->maps[m]) : "NOT DRAWN YET";
	color_t bezel = won ? Match_SideColor(won != mine) : live ? COL_WHITE : QWL_RGB(LOBBY_HEX_BEZEL, 255);
	float k = r.h / ROOM_CARD_H, pad = 18 * k, old, cy, ty, x;   // (what's on it grows with it)
	qwl_text_t lt = TLabel(11 * k, live ? COL_WHITE : COL_FG_2), nt = THead(22 * k, COL_WHITE), st = TLabel(13 * k, COL_FG_2);
	qwl_rect_t in;
	lt.track = 0.3f; st.track = 0.25f;
	r = ROffset(r, 0, 26 * (1 - e));
	old = PushAlpha(e);
	in = Lobby_CardFrame(r, m < g->map_count ? g->maps[m] : "", bezel, live ? LOBBY_SHOT_CLEAR : LOBBY_SHOT_DIM);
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
			UI_TextFit(x, lcy - UI_CapHeight(lt) / 2, lt, fr - x, clock);
			x += min(UI_TextWidth(lt, clock), fr - x);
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
	if (!won && !live) Lobby_CardSink(r);   // to come: sunk, as the lobby's once its vote's closed
	PopAlpha(old);
}

// ---------------------------------------------------------------------------
// the room, both phases'

void Room_Ground(float e)
{
	MatchFx_SideEdge(false, e);   // each side's light at its edge, on the greys: the sides are its colour
	MatchFx_SideEdge(true, e);
}

// The title's frame at the highest: clear of the bar, and under the mode —
// all of it, should its bend come in under the mode (a long title's), else
// only its run at the edge, the bend beside the mode. What's under it all at
// the lowest: over the queue box at rest (it holds still as the box grows a
// row).
static float Room_Top(qwl_rect_t mode, float gap)
{
	qbool under = mode.x + mode.w + ROOM_BEND_GAP > Lobby_BendX(gap);
	return max(BAR_H + ROOM_TITLE_AT + LOBBY_FRAME_UP, mode.y + mode.h + ROOM_MODE_GAP + (under ? LOBBY_FRAME_UP : -LOBBY_FRAME_DOWN));
}

static float Room_Bottom(void)
{
	return QueueBox_RestTop() - ROOM_FOOT;
}

float Room_BandMax(qwl_rect_t mode, float gap)
{
	return Room_Bottom() - LOBBY_FRAME_UP - ROOM_SAY_H / 2 - Room_Top(mode, gap) - 2 * (LOBBY_FRAME_DOWN + ROOM_CLEAR_MIN);
}

// The band centred between the title's highest and the foot, as much air
// round it as there's room for; lifted only should the queue box as it is
// cover it.
void Room_Layout(float band, qwl_rect_t mode, float gap, qwl_room_t *L)
{
	float top = Room_Top(mode, gap), bottom = Room_Bottom(), now = QueueBox_Rect().y - ROOM_FOOT, room, clear, slack, lift;
	room = bottom - LOBBY_FRAME_UP - ROOM_SAY_H / 2 - top - band;
	clear = bound((float)ROOM_CLEAR_MIN, room / 2 - LOBBY_FRAME_DOWN, (float)ROOM_CLEAR_MAX);
	slack = max(0.0f, room - 2 * (LOBBY_FRAME_DOWN + clear));
	L->band = band;
	L->by = top + slack / 2;
	L->gy = L->by + LOBBY_FRAME_DOWN + clear;
	L->byb = L->gy + band + clear + LOBBY_FRAME_DOWN;
	lift = max(0.0f, L->gy + band + clear - now);
	L->by -= lift; L->gy -= lift; L->byb -= lift;
	L->said = L->byb + LOBBY_FRAME_UP + ROOM_SAY_H / 2 <= now;   // (no room left under it all: the queue box and the cards say it)
}

void Room_Frames(const qwl_room_t *L, float gap, float e)
{
	color_t fl = ColorMix(Match_SideColor(false), QWL_RGB(QWL_HEX_BG, 255), ROOM_FRAME_TONE), fr = ColorMix(Match_SideColor(true), QWL_RGB(QWL_HEX_BG, 255), ROOM_FRAME_TONE);
	Lobby_Frame(CW / 2, L->by - ROOM_SLIDE * (1 - e), gap, false, e, fl, fr);
	Lobby_Frame(CW / 2, L->byb + ROOM_SLIDE * (1 - e), gap, true, e, fl, fr);   // (into the queue box, should it reach it: it's drawn over)
}

float Room_TitleY(const qwl_room_t *L, float e)
{
	return L->by - LOBBY_FRAME_UP - ROOM_SLIDE * (1 - e);
}

float Room_SayY(const qwl_room_t *L, float e)
{
	return L->byb + LOBBY_FRAME_UP + ROOM_SLIDE * (1 - e);
}

void Room_Sides(const qwl_roster_t *ro, const qwl_room_t *L, float e)
{
	Lobby_Sides(ro, L->gy, L->band, e);
	if (MatchVoice_Shown()) {   // your team's voice, a box of its own under your side, its top level with the queue box's
		qwl_rect_t qb = QueueBox_Rect(), vb = Rect(LOBBY_SIDE_X - 40 * (1 - e), QueueBox_RestTop(), min(qb.w, qb.x - ROOM_VOICE_GAP - LOBBY_SIDE_X), ROOM_VOICE_H);
		float old = PushAlpha(e);
		UI_Drop(vb, 18, 0.7f);
		MatchVoice_Bar(vb);
		PopAlpha(old);
	}
}

// ---------------------------------------------------------------------------
// the game on

void Room_Draw(void)
{
	int mine, games, k, mins, ours_on, theirs_on, frags[2];
	const qwl_live_t *g = Match_Series(&mine);
	const qwl_roster_t *ro = Match_Roster();
	float t = PageClock(), cx = CW / 2, rejoin = Match_RejoinLeft(), sides, ch, gh, cw, tw, gap;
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
	tw = UI_TextWidth(tt, "SERIES") + 26 + UI_TextWidth(num, us) + 18 + UI_TextWidth(dash, "-") + 18 + UI_TextWidth(num, them);   // the title: SERIES and its score...
	gap = tw / 2 + 30;   // ...its frame open round it
	known = Room_Frags(g, mine, ph, ours_on, theirs_on, &frags[0], &frags[1]);
	strlcpy(clock, ph == KTX_LIVE ? va("%d MIN LEFT", mins) : ph == KTX_WARMUP ? "WARMUP" : ph == KTX_COUNTDOWN ? "STARTING" : UI_Upper(g->status), sizeof(clock));

	// the maps as tall as the sides allow (the frames clear them both), no taller than the room has
	Room_Ground(ArriveIn(t, 0, ROOM_IN_T));
	mode = Lobby_Mode(ArriveIn(t, 0, ROOM_IN_T), ROOM_MODE_DY);
	games = max(max(g->bestof, g->map_count), g->map_index + 1);   // (as ACTIVE GAMES counts them)
	games = bound(1, games, QWL_FEED_MAPS);
	sides = Lobby_SideH(max(ro->n_us, ro->n - ro->n_us));
	ch = bound((float)ROOM_CARD_H, (sides - (games - 1) * ROOM_GAP) / games, (float)ROOM_CARD_MAX);
	ch = min(ch, (Room_BandMax(mode, gap) - (games - 1) * ROOM_GAP) / games);
	gh = games * ch + (games - 1) * ROOM_GAP;
	Room_Layout(max(gh, sides), mode, gap, &L);
	cw = min((float)ROOM_COL_W, Lobby_GridW(ro));

	// the title: SERIES and its score, each side's figure in its colour; its frame, and the one under the maps
	{
		float e = ArriveIn(t, ROOM_STEP, ROOM_IN_T), old = PushAlpha(e), x = cx - tw / 2, y = Room_TitleY(&L, e) - UI_CapHeight(tt) / 2;
		Room_Frames(&L, gap, e);
		x += UI_TextAt(x, y, tt, "SERIES") + 26;
		x += UI_TextAt(x, y, num, us) + 18;
		x += UI_TextAt(x, y, dash, "-") + 18;
		num.color = Match_SideColor(true);
		UI_TextAt(x, y, num, them);
		PopAlpha(old);
	}

	Room_Sides(ro, &L, ArriveIn(t, ROOM_STEP, ROOM_IN_T));

	// the series' maps down the middle, one after another
	for (k = 0; k < games; k++)
		Room_Card(Rect(cx - cw / 2, L.gy + (L.band - gh) / 2 + k * (ch + ROOM_GAP), cw, ch), g, k, mine, frags, known, clock,
		          ArriveIn(t, ROOM_STEP * (2 + k), ROOM_IN_T));

	// under them, in the frame upside down: where the game stands
	if (L.said) {
		float e = ArriveIn(t, ROOM_STEP * (2 + games), ROOM_IN_T), old = PushAlpha(e);
		qwl_text_t sub = TLabel(16, rejoin >= 0 ? COL_LOSS : COL_FG_2);
		const char *say = rejoin >= 0 ? Match_RejoinSay(rejoin)
		                : ph == KTX_WARMUP ? "WARMUP  -  READY UP WHEN YOU'RE SET"
		                : ph == KTX_COUNTDOWN ? "THE MATCH IS STARTING"
		                : va("MAP %d OF %d  -  %s", g->map_index + 1, max(1, g->bestof), g->map[0] ? UI_Upper(g->map) : "ON NOW");
		sub.track = 0.3f;
		UI_TextBox(Rect(0, Room_SayY(&L, e), CW, 0), sub, HA_CENTER, VA_MIDDLE, say);
		PopAlpha(old);
	}
	MatchVoice_Popup();   // a teammate's volume, over all of it
}

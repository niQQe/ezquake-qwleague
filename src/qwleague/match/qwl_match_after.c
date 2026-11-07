/*
QWLeague match — 5. after a map: the views that follow it, one after
another over the map just played:

	the series going on    the scoreboard, the series' score, then black and
	                       SWITCHING MAP till the next map's up (the game)
	the series over        the scoreboard, VICTORY / DEFEAT, the progression,
	                       then the menu

The result is the match's state's (qwl_match_state.c: the game's, the
server's word on the series, or the mock's): it shows them (After_Show),
keeps them told (After_Update) and closes them when they're no longer wanted;
these only run their own time and draw. ESC (a click, ENTER) moves on:
mid-series it closes them (back to the game), over it goes to the next view.
*/

#include "qwl_match_internal.h"

#define AF_BOARD_SECS    4.5f    // the scoreboard this long, going over...
#define AF_OUT_T         0.4f    // ...this into what's next
#define AF_SERIES_SECS   3.4f    // the series going on: its score this long, then the switch...
#define AF_NEXT_SECS     (AF_BOARD_SECS + AF_SERIES_SECS)   // (KTX loads the next map 1 s + demo_scoreslength in, 6 on ours: under all this)
#define AF_SWITCH_MOCK   2.5f    // ...(the mock's: the next map loading this long)...
#define AF_SWITCH_HOLD   0.4f    // ...black at least this long...
#define AF_SWITCH_OUT    0.6f    // ...then going over this...
#define AF_SWITCH_MAX    45.0    // ...the next map not up in this (curtime): given up on
#define AF_VICTORY_SECS  6.0f    // the series over: VICTORY this long...
#define AF_PROGRESS_AT   (AF_BOARD_SECS + AF_VICTORY_SECS)
#define AF_PROGRESS_SECS 9.0f    // ...the progression this long (or till ESC)...
#define AF_END_AT        (AF_PROGRESS_AT + AF_PROGRESS_SECS)
#define AF_END_T         0.6f    // ...then going over this, to the menu
#define AF_GROUND_DIM    0.62f   // the map under it all darkened this much
#define AF_NEXT_R        60      // the countdown to the next map: top right, this far in, this far down, in this much width
#define AF_NEXT_Y        40
#define AF_NEXT_W        400
#define AF_IN_T          0.32f   // the countdown in over this, from AF_NEXT_AT
#define AF_NEXT_AT       0.15f
#define AF_GROUND_T      0.4f    // the map under it coming in over this

static struct {
	double at;                 // up since (UI_Now; 0: not up)
	qwl_result_t r;            // what it shows (the state's, as last told)
	double switch_at, done_at; // the series going on, the switch to the next map: begun (UI_Now; 0: not yet), the next map up (0: not yet)
	double switch_real;        // ...begun then (curtime: what it waits on runs on the engine's clock)
} af;

void After_Show(const qwl_result_t *r, qbool at_victory)
{
	memset(&af, 0, sizeof(af));
	af.r = *r;
	af.at = UI_Now() - (at_victory ? AF_BOARD_SECS : 0);
}

// The state's newer word on the map (its winner, the series over): the
// views take it; the series over while switching to a next map that won't
// come: on to the victory.
void After_Update(const qwl_result_t *r)
{
	qbool was_on = Result_SeriesOn(&af.r);
	if (!af.at) return;
	af.r = *r;
	if (was_on && !Result_SeriesOn(&af.r) && af.switch_at) {
		af.at = UI_Now() - AF_BOARD_SECS;
		af.switch_at = af.done_at = af.switch_real = 0;
	}
}

void After_Close(void)
{
	af.at = 0;
}

qbool After_Up(void)
{
	return af.at != 0;
}

// Done: closed; mid-series, the state told (the game: back to it).
static void After_Done(qbool to_game)
{
	After_Close();
	if (to_game) Match_AfterDone();
}

// Under it all: the map just played, darkened.
static void Af_Ground(float t)
{
	float e = ArriveIn(t, 0, AF_GROUND_T);
	MatchFx_MapGround(af.r.map, 1, e, AF_GROUND_DIM * e);
}

// Top right, the series going on: the next map, and in how long.
static void Draw_AfNext(float t)
{
	float left = max(0.0f, AF_NEXT_SECS - t), o = PushAlpha(ArriveIn(t, AF_NEXT_AT, AF_IN_T));
	qwl_text_t k = TLabel(12, COL_FG_2), n = THead(52, COL_WHITE);
	k.track = 0.3f;
	UI_TextBox(Rect(CW - AF_NEXT_R - AF_NEXT_W, AF_NEXT_Y, AF_NEXT_W, 18), k, HA_RIGHT, VA_MIDDLE, va("MAP %d OF %d IN", af.r.map_no + 1, af.r.maps));
	UI_TextBox(Rect(CW - AF_NEXT_R - AF_NEXT_W, AF_NEXT_Y + 22, AF_NEXT_W, 56), n, HA_RIGHT, VA_MIDDLE, va("%d", (int)ceil(left)));
	PopAlpha(o);
}

// The series going on: the board, its score, the countdown out — the screen
// going to black and SWITCHING MAP over it while the next map loads (under
// it from KTX's moment), then all of it going, the game (the next map)
// coming up. The next map never up: given up on (the game, as it is).
static qbool After_SeriesOn(float t)
{
	double now = UI_Now();
	float ts, out, bo = 1 - Clamp01((t - AF_BOARD_SECS) / AF_OUT_T);
	if (!af.switch_at && t >= AF_NEXT_SECS) { af.switch_at = now; af.switch_real = curtime; }
	if (af.switch_at && !af.done_at && now - af.switch_at > JOIN_BLACK_T + AF_SWITCH_HOLD
	    && (af.r.real ? Match_NextMapUp(af.r.map) : now - af.switch_at >= AF_SWITCH_MOCK))
		af.done_at = now;   // the next map's up (the mock's: a while)
	if (af.switch_real && !af.done_at && curtime - af.switch_real > AF_SWITCH_MAX) { After_Done(true); return false; }
	ts = af.switch_at ? (float)(now - af.switch_at) : -1;
	if (ts < JOIN_BLACK_T) {   // (once the switch is black, all of it's gone)
		Af_Ground(t);
		if (bo > 0) {
			float o = PushAlpha(bo);
			Scoreboard_Draw(&af.r, t);
			PopAlpha(o);
		}
		if (t >= AF_BOARD_SECS) Series_Draw(&af.r, t - AF_BOARD_SECS);
		Draw_AfNext(t);
	}
	if (ts < 0) return true;
	out = af.done_at ? 1 - EaseInOutCubic(Clamp01((float)(now - af.done_at) / AF_SWITCH_OUT)) : 1;
	if (out <= 0) { After_Done(true); return false; }   // the next map's up: the game it is
	{
		float o = PushAlpha(out);
		Join_Draw(ts, "SWITCHING MAP", NULL);
		PopAlpha(o);
	}
	return true;
}

// The series over: the board, VICTORY (or DEFEAT), the progression, each
// going over into the next; then all of it going, to the menu (the server's
// closing).
static qbool After_SeriesOver(float t)
{
	float bo = 1 - Clamp01((t - AF_BOARD_SECS) / AF_OUT_T), vo = 1 - Clamp01((t - AF_PROGRESS_AT) / AF_OUT_T);
	float out = 1 - EaseInOutCubic(Clamp01((t - AF_END_AT) / AF_END_T)), o;
	if (out <= 0) { After_Done(false); return false; }
	o = PushAlpha(out);
	Af_Ground(t);
	if (bo > 0) {
		float bo2 = PushAlpha(bo);
		Scoreboard_Draw(&af.r, t);
		PopAlpha(bo2);
	}
	if (t >= AF_BOARD_SECS && vo > 0) {
		float vo2 = PushAlpha(vo);
		Victory_Draw(&af.r, t - AF_BOARD_SECS);
		PopAlpha(vo2);
	}
	if (t >= AF_PROGRESS_AT) Progress_Draw(&af.r, t - AF_PROGRESS_AT);
	PopAlpha(o);
	return true;
}

qbool After_Draw(void)
{
	float t;
	if (!af.at) return false;
	t = (float)(UI_Now() - af.at);
	return Result_SeriesOn(&af.r) ? After_SeriesOn(t) : After_SeriesOver(t);
}

// ESC (a click, ENTER, SPACE): mid-series, closes it (the game, its own board,
// under it); the series over, on to the next view (the last: out).
qbool After_Key(int key)
{
	float t;
	if (!af.at) return false;
	if (key != K_ESCAPE && key != K_MOUSE1 && key != K_ENTER && key != K_SPACE) return true;
	if (Result_SeriesOn(&af.r)) { After_Done(true); return true; }
	t = (float)(UI_Now() - af.at);
	af.at = UI_Now() - (t < AF_BOARD_SECS ? AF_BOARD_SECS : t < AF_PROGRESS_AT ? AF_PROGRESS_AT : AF_END_AT);
	return true;
}

void After_Persist(qwl_persist_t *p)
{
	PERSIST(p, af);
}

/*
QWLeague match — 5. after a map: the views that follow it, one after
another over the map just played:

	the series going on    the scoreboard, the series' score (on the lobby's
	                       ground, not the map), then black and
	                       SWITCHING MAP till the next map's up (presented
	                       from there: qwl_match_intro.c, then the game)
	the series over        its end's run (After_End, below): VICTORY / DEFEAT
	                       over its game, its final board over its map, its
	                       play of the game over its demo; then its summary,
	                       held till its NEXT (or REQUEUE), then the
	                       progression and its feats, held till you go on:
	                       REQUEUE, its MATCH REPORT, its PLAY OF THE GAME
	                       (come in late), or ESC to the menu

The result is the match's state's (qwl_match_state.c: the game's, the
server's word on the series, or the mock's): it shows them (After_Show),
keeps them told (After_Update) and closes them when they're no longer wanted;
these only run their own time and draw. ESC (ENTER, SPACE) moves on:
mid-series it closes them (back to the game), over it goes to the next view;
the series over's buttons (NEXT, REQUEUE) are pressed (After_Click).
*/

#include "qwl_match_internal.h"

#define AF_BOARD_SECS    4.5f    // the scoreboard this long, going over...
#define AF_OUT_T         0.4f    // ...this into what's next
#define AF_SERIES_SECS   4.6f    // the series going on: its score this long (its glow builds up over most of it), then the switch...
#define AF_NEXT_SECS     (AF_BOARD_SECS + AF_SERIES_SECS)   // (KTX loads the next map 1 s + demo_scoreslength in, 6 on ours: under all this)
#define AF_SWITCH_MOCK   2.5f    // ...(the mock's: the next map loading this long)...
#define AF_SWITCH_HOLD   0.4f    // ...black at least this long, then the next map presented from it...
#define AF_SWITCH_MAX    45.0    // ...the next map not up in this (curtime): given up on
#define AF_GROUND_DIM    0.62f   // the map under it all darkened this much
#define AF_NEXT_R        60      // the countdown to the next map: top right, this far in, this far down, in this much width
#define AF_NEXT_Y        40
#define AF_NEXT_W        400
#define AF_IN_T          0.32f   // the countdown in over this, from AF_NEXT_AT
#define AF_NEXT_AT       0.15f
#define AF_GROUND_T      0.4f    // the map under it coming in over this

static void En_Late(void);

static struct {
	double at;                 // up since (UI_Now; 0: not up)
	qwl_result_t r;            // what it shows (the state's, as last told)
	double switch_at, done_at; // the series going on, the switch to the next map: begun (UI_Now; 0: not yet), the next map up (0: not yet)
	double switch_real;        // ...begun then (curtime: what it waits on runs on the engine's clock)
	double next_at;            // the series over: VICTORY / DEFEAT's NEXT pressed then, the progression from then (UI_Now; 0: not yet)
	qbool  summary;            // ...its sting seen already (over the game's end): its summary on its own
	int    applied;            // the series going on: its map's own report last applied (its snapshot's gen)
} af;
TRANSIENT static qwl_matchrep_t af_rep;   // (a snapshot: fetched again after a reload)

void After_Show(const qwl_result_t *r)
{
	memset(&af, 0, sizeof(af));
	af.r = *r;
	af.at = UI_Now();
}

// ...from its summary, its sting seen already (over the game's end).
static void After_ShowSummary(const qwl_result_t *r)
{
	After_Show(r);
	af.summary = true;
}

// ...straight to the progression (back from its late play of the game; the mock's).
void After_ShowProgress(const qwl_result_t *r)
{
	After_ShowSummary(r);
	af.next_at = af.at - AF_OUT_T;
}

// The state's newer word on the map (its winner, the series over): the
// views take it; the series over while switching to a next map that won't
// come: closed (the state shows the series' end once its game's left).
void After_Update(const qwl_result_t *r)
{
	qbool was_on = Result_SeriesOn(&af.r);
	if (!af.at) return;
	af.r = *r;
	if (was_on && !Result_SeriesOn(&af.r) && af.switch_at) After_Close();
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

// Under the series over's views past VICTORY / DEFEAT (the progression): the
// summary's own backdrop (Draw_MatchBackdrop), so NEXT goes over without a seam.
static void Af_MatchGround(void)
{
	UI_Fill(Rect(0, 0, CW, CH), COL_WELL);
	Draw_MatchBackdrop(1);
}

// Under the series going on's views: the game itself, flown over (the intro's
// camera) and darkened — the map just played, then the next once it's up
// under them; while that one loads, and out of a game (a mock's), the map's
// shot (not black: it would blink).
static void Af_Ground(float t)
{
	float e = ArriveIn(t, 0, AF_GROUND_T);
	if (cls.state == ca_active && !cls.demoplayback) {
		QWL_Host_Flyover(t);
		UI_Fill(Rect(0, 0, CW, CH), QWL_RGB(HEX_BLACK, (int)(255 * AF_GROUND_DIM * e)));
	}
	else MatchFx_MapGround(af.r.map, 1, e, AF_GROUND_DIM * e);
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
// it from KTX's moment). The next map up: its presentation takes over from
// the black, there and then (the state's: Match_AfterSwitched; a mock's too,
// after a while). The next map never up: given up on (the game, as it is).
static qbool After_SeriesOn(float t)
{
	double now = UI_Now();
	float ts, bo = 1 - Clamp01((t - AF_BOARD_SECS) / AF_OUT_T);
	if (!af.switch_at && t >= AF_NEXT_SECS) {   // the switch: its band up, with ENTERING GAME's sound (as the lobby's)
		af.switch_at = now;
		af.switch_real = curtime;
		Sound_Play(QWL_SND_ENTER);
	}
	if (af.switch_at && !af.done_at && now - af.switch_at > JOIN_BLACK_T + AF_SWITCH_HOLD
	    && (af.r.real ? Match_NextMapUp(af.r.map) : now - af.switch_at >= AF_SWITCH_MOCK))
		af.done_at = now;   // the next map's up (the mock's: a while)
	if (af.done_at) {   // the map's presented from this black
		After_Close();
		Match_AfterSwitched();
		return false;
	}
	if (af.switch_real && curtime - af.switch_real > AF_SWITCH_MAX) { After_Done(true); return false; }
	ts = af.switch_at ? (float)(now - af.switch_at) : -1;
	if (ts < JOIN_BLACK_T) {   // (once the switch is black, all of it's gone)
		Af_Ground(t);
		Draw_MatchBackdrop(1 - bo);   // the series' score: on the lobby's ground, coming in over the camera as the board goes
		if (bo > 0) {
			float o = PushAlpha(bo);
			Scoreboard_Draw(&af.r, t);
			PopAlpha(o);
		}
		if (t >= AF_BOARD_SECS) Series_Draw(&af.r, t - AF_BOARD_SECS);
		Draw_AfNext(t);
	}
	// (the camera kept under the black: let go, the host's way in would fade over the band)
	else if (cls.state == ca_active && !cls.demoplayback) QWL_Host_Flyover(t);
	if (ts >= 0) Join_Draw(ts, "SWITCHING MAP", NULL);
	return true;
}

// VICTORY / DEFEAT and its summary, t seconds in; its summary alone once its
// sting's been seen.
static void Af_Victory(float t)
{
	if (af.summary) Victory_Summary(&af.r, t);
	else Victory_Draw(&af.r, t);
}

// The series over (its game left): VICTORY / DEFEAT, then its summary,
// held till its NEXT; then going over into the progression, held till you go
// on (After_Key, After_Click).
static qbool After_SeriesOver(float t)
{
	float tp = af.next_at ? (float)(UI_Now() - af.next_at) : -1, so = 1 - Clamp01(tp / AF_OUT_T), o;
	if (tp < 0) {   // (all of the screen, till its NEXT)
		Af_Victory(t);
		return true;
	}
	Af_MatchGround();
	Progress_Draw(&af.r, tp);
	if (so > 0) {   // VICTORY / DEFEAT going over the progression
		o = PushAlpha(so);
		Af_Victory(t);
		PopAlpha(o);
	}
	return true;
}

// The series going on: its map's own report onto the result once it's in
// (the board's numbers past the frags: the game sends no more; the series'
// report isn't there till it's over), the views told.
static void Af_MapStats(void)
{
	const qwl_result_t *r = Result_Last();
	if (r->map_report <= 0 || r->watch || r->session != af.r.session) return;
	QWL_API_MatchReport(r->map_report, &af_rep);
	if (af_rep.gen == af.applied || !Result_ApplyReport(&af_rep)) return;
	af.applied = af_rep.gen;
	After_Update(Result_Last());
}

qbool After_Draw(void)
{
	float t;
	if (!af.at) return false;
	t = (float)(UI_Now() - af.at);
	if (!Result_SeriesOn(&af.r)) return After_SeriesOver(t);
	Af_MapStats();
	return After_SeriesOn(t);
}

// The series over: on to the progression (its NEXT).
static void After_Next(void)
{
	af.next_at = UI_Now();
	Sound_Play(QWL_SND_CONFIRM);
}

// ESC (ENTER, SPACE): mid-series, closes it (the game, its own board, under
// it). The series over: ESC out to the menu; on VICTORY / DEFEAT, ENTER or
// SPACE its NEXT, on the progression its show played out at once — none of it
// while a promotion on the summary is still landing (seen before it's left).
// (A click is After_Click's: the mouse never reaches the keys here; the
// summary's buttons aren't there till it's landed.)
qbool After_Key(int key)
{
	if (!af.at) return false;
	if (key != K_ESCAPE && key != K_ENTER && key != K_SPACE) return true;
	if (Result_SeriesOn(&af.r)) { After_Done(true); return true; }
	if (!af.next_at && (af.summary ? Victory_SummaryHolds : Victory_Holds)(&af.r, (float)(UI_Now() - af.at)))
		return true;   // (a rank-up still landing: seen first)
	if (key == K_ESCAPE) After_Done(false);
	else if (!af.next_at) After_Next();
	else af.next_at = min(af.next_at, UI_Now() - AF_OUT_T - PROGRESS_SHOW_T);   // (the progression: all of it there at once)
	return true;
}

qbool After_Click(int id, int *report)
{
	*report = 0;
	if (!af.at || Result_SeriesOn(&af.r)) return false;
	if (id == HIT_AFTER_NEXT && !af.next_at) After_Next();
	else if (id == HIT_AFTER_REPORT && af.next_at && af.r.report > 0) {
		*report = af.r.report;
		After_Done(false);
	}
	else if (id == HIT_AFTER_POTG && af.next_at && After_PotgLate()) {
		After_Close();
		En_Late();
	}
	else if (id == HIT_AFTER_REQUEUE) {
		After_Done(false);
		if (Match_Mocking()) Match_MockIdle();           // (a mock's queue set aside: the search is a real one)
		if (!Match_QueueCount()) Match_QueuePrimary();   // (the picked queue, as PLAY's press)
	}
	else return false;
	return true;
}

qbool After_Pointer(void)
{
	return af.at && !Result_SeriesOn(&af.r);
}

// ---------------------------------------------------------------------------
// the series over, from its end: its run (After_End)
//
// Its end seen in its game (its last map's intermission): VICTORY / DEFEAT
// over it, the screen down (TAB the match's board over it, not the game's),
// EN_OVER_SECS. Then its final board on a screen of its own over its map —
// flown over as the intro flies it while the game's still there, else its
// shot — EN_BOARD_SECS, never cut short for what's next; held on past them
// while its play of the game's still coming (the demo's analysis, then the
// demo: QWL_API_SessionHighlights, QWL_Demo_Fetch), till EN_WAIT_MAX into
// the run. Then that play of the game over its demo (the game left for it),
// through its player's eyes, from EN_LEAD before its moment to EN_TAIL after
// (the screen down; ESC skips it, TAB the match's board); then the summary.
// None (a forfeit, nothing picked, the demo not got): straight on; not in by
// EN_WAIT_MAX: on without it, the progression's button for it once it is.
// A watched series' run (qwl_match_watch.c: someone else's, on its stream):
// its winner named in the sting (Watch_Sting), no line-up, and after its
// play of the game its report (After_WatchDone), none of the views.
// The series' report, once the server has it, fills the board's numbers and
// your QWLR (Result_ApplyReport). A match found meanwhile: the run's over.
// Each screen goes into black over its last EN_FADE, out of it over its
// first. The run's clock is curtime: the UI's stands still while nothing of
// it draws, and the game's moments are the engine's.
#define EN_OVER_SECS   6.0f
#define EN_BOARD_SECS  8.0f
#define EN_WAIT_MAX    25.0
#define EN_FADE        0.4f
#define EN_LEAD        2.0f
#define EN_TAIL        1.5f
#define EN_STALL       15.0    // its demo not live in this: given up on
#define EN_TRACK_EVERY 0.5     // the eyes it's through reasserted this often (a seek can drop them)
#define EN_BOARD_SHADE 0.55f   // (the map flown over behind the board, as the intro's: shaded this much)
#define EN_BOARD_DIM   0.7f    // (TAB's board over the game: the game dimmed under it this much)
#define EN_HINT_H      30      // (the board's way on: a keycap this tall, this far in from the corner)
#define EN_HINT_IN     40
#define EN_SLOW_SPEED  100.0f  // a local game slowed under the sting (the mock's): its top speed (KTX's 320; its epilogue the same)...
#define EN_SLOW_MOUSE  0.3f    // ...the mouse turning this much slower
typedef enum { EN_OFF, EN_OVER, EN_BOARD, EN_LINEUP, EN_LOAD, EN_POTG } en_phase_t;
typedef enum { POTG_COMING, POTG_READY, POTG_NONE } en_potg_t;
static struct {
	en_phase_t  phase;
	after_end_t how;
	double began, since;     // the run, its phase began (curtime)
	double leave_at;         // a held screen going into black since (curtime; 0: not yet)
	double settled;          // the play of the game: its demo there, playing (curtime; 0: not yet)
	double tracked;          // the eyes last asked for (curtime)
	qbool  skip;             // a held screen's ESC: on as soon as it may
	qbool  seeking;          // its demo's seek to the moment asked
	qbool  down;             // the screen gone down in this phase (up again: the player's ESC, on)
	qbool  seen;             // the sting seen (over the game): its views from the summary
	qbool  watched;          // its play of the game played (no late button for it)
	qbool  late;             // the late one, from the progression: back there after
	en_potg_t potg;          // its play of the game, as last looked
	float  from, to;         // ...its window in its demo (seconds from the demo's start)
	char   player[40];       // ...whose eyes...
	int    user_id;          // ...their account (0 not known)
	int    applied;          // the report's snapshot last applied (its gen)
} en;
TRANSIENT static qwl_highlights_t en_hl;   // (snapshots: fetched again after a reload)
TRANSIENT static qwl_matchrep_t   en_rep;
TRANSIENT static qbool en_watched_done;     // a watched series' run over: its report to open...
TRANSIENT static int   en_watched_report;   // ...(0: not recorded yet)

static void En_Enter(en_phase_t ph)
{
	en.phase = ph;
	en.since = curtime;
	en.leave_at = en.settled = 0;
	en.skip = en.seeking = en.down = false;
	en.tracked = -10;
}

qbool After_EndUp(void)
{
	return en.phase != EN_OFF;
}

// Its play of the game, as it stands: the session's pick asked after till
// it's final (it won't change: no more asking), its demo fetched once picked.
static en_potg_t En_Potg(void)
{
	qwl_demo_fetch_t d;
	if (!en.how.session) return POTG_NONE;
	if (en_hl.state != QWL_LADDER_READY || !en_hl.final) QWL_API_SessionHighlights(en.how.session, &en_hl);
	if (en_hl.state == QWL_LADDER_FAILED) return POTG_NONE;
	if (en_hl.state != QWL_LADDER_READY || !en_hl.final) return POTG_COMING;
	if (!en_hl.potg) return POTG_NONE;
	QWL_Demo_Fetch(en_hl.match_id, en_hl.demo_url);
	d = QWL_Demo_FetchStatus();
	if (d.match_id != en_hl.match_id || d.state == QWL_DEMO_FETCHING || d.state == QWL_DEMO_IDLE) return POTG_COMING;
	return d.state == QWL_DEMO_READY ? POTG_READY : POTG_NONE;
}

// The series' report onto the result once it's in (and again if it's newer),
// the views up told. A watched series' result has none of its own: its
// highlights say which (the board's stats, as the players' get them).
static void En_Report(void)
{
	const qwl_result_t *r = Result_Last();
	int id = r->report;
	if (id <= 0 && r->watch && en_hl.report_id > 0) Result_SetReport(id = en_hl.report_id);
	if (id <= 0) return;
	QWL_API_MatchReport(id, &en_rep);
	if (en_rep.gen == en.applied || !Result_ApplyReport(&en_rep)) return;
	en.applied = en_rep.gen;
	After_Update(Result_Last());
}

// Whether the game you're in may be the next match's: one under way since
// this series ended (a custom round, an arranged match) has you on its
// server, or on the way to it.
static qbool En_NextOn(void)
{
	return Match_QueueState() >= Q_CONNECTING && Match_Id() != en.how.session && !Match_Mocking();
}

// The series' game (or its demo) left: never the next match's.
static void En_Leave(void)
{
	if (cls.state >= ca_connected && !En_NextOn()) Cbuf_AddText("disconnect\n");
}

void After_End(const after_end_t *how)
{
	const qwl_result_t *r = Result_Last();
	memset(&en, 0, sizeof(en));
	memset(&en_hl, 0, sizeof(en_hl));   // (a session before's)
	en.how = *how;
	en.began = curtime;
	After_Close();
	QWL_Host_ShowScores(false);
	UI_PreloadModel(QWL_HERO_MODEL);
	if (r->end_title[0]) {   // not played out (a forfeit): nothing to look back on, its views at once
		En_Leave();
		After_Show(r);
		Match_Want(MATCH_WANT_SCREEN);
		return;
	}
	if (!how->in_game && !cls.demoplayback) En_Leave();   // (its end not seen there: what follows is the client's)
	En_Enter(how->in_game && cls.state == ca_active ? EN_OVER : EN_BOARD);
	en.seen = en.phase == EN_OVER;
	if (en.seen && how->slow) QWL_Host_LocalSpeed(EN_SLOW_SPEED);
	Match_Want(en.phase == EN_OVER ? MATCH_WANT_GAME : MATCH_WANT_SCREEN);
}

// Out of it: the game's own pace again, its board down (TAB let go under the
// screen never reaches the game: held as it came up, the board would stay up
// after, the crosshair hidden with it), its demo or its game left.
void After_EndStop(void)
{
	if (!en.phase) return;
	if (en.how.slow) QWL_Host_LocalSpeed(0);
	en.phase = EN_OFF;
	QWL_Host_ShowScores(false);
	Cvar_SetValue(&cl_demospeed, 1);
	En_Leave();   // (the game's over: what follows is the client's)
}

// Through to the views: the summary (the sting seen), else from VICTORY /
// DEFEAT; the late one's back to the progression. A watched series' (none of
// it yours): its report, the screen's to open (After_WatchDone).
static void En_Finish(void)
{
	const qwl_result_t *r = Result_Last();
	qbool late = en.late, seen = en.seen;
	After_EndStop();
	if (r->watch) {
		en_watched_report = r->report > 0 ? r->report : en_hl.report_id;
		en_watched_done = true;
		Match_Want(MATCH_WANT_SCREEN);
		return;
	}
	if (late) After_ShowProgress(r);
	else if (seen) After_ShowSummary(r);
	else After_Show(r);
	Match_Want(MATCH_WANT_SCREEN);
}

// On to its play of the game: its demo up, the game left for it. Its demo
// not there after all (cancelled, a newer fetch): on without it.
static void En_Play(void)
{
	qwl_demo_fetch_t d = QWL_Demo_FetchStatus();
	if (d.state != QWL_DEMO_READY || d.match_id != en_hl.match_id) { En_Finish(); return; }
	if (en.how.slow) QWL_Host_LocalSpeed(0);
	En_Enter(EN_LOAD);
	en.watched = true;
	en.from = max(0.0f, en_hl.demo_offset + en_hl.start - EN_LEAD);
	en.to = en_hl.demo_offset + en_hl.end + EN_TAIL;
	strlcpy(en.player, en_hl.player, sizeof(en.player));
	en.user_id = en_hl.user_id;
	QWL_Host_ShowScores(false);
	Cbuf_AddText(va("disconnect\nplaydemo \"%s\"\n", d.path));
	Match_Want(MATCH_WANT_SCREEN);
}

qbool After_PotgLate(void)
{
	return !en.phase && !en.watched && en.potg == POTG_READY && af.r.session == en.how.session;
}

// The progression's PLAY OF THE GAME: the run again, its play of the game alone.
static void En_Late(void)
{
	en.late = true;
	En_Play();
}

// The play of the game's: whether the player brought the screen up over it
// once it had gone down (their ESC: on).
static qbool En_Skipped(void)
{
	if (key_dest != key_menu) en.down = true;
	return en.down && key_dest == key_menu && m_state == m_qwleague;
}

// A held screen's (the board, the line-up) way on once it's had its time (or
// its ESC): into black, then the line-up (asked for), its play of the game if
// it's there, else the views — held on while it's still coming, while the
// run's young enough.
static void En_Hold(float secs)
{
	Match_Want(MATCH_WANT_SCREEN);
	if (en.leave_at) {
		if (curtime - en.leave_at < EN_FADE) return;
		if (en.phase == EN_BOARD && en.how.lineup) En_Enter(EN_LINEUP);
		else if (en.potg == POTG_READY) En_Play();
		else En_Finish();
		return;
	}
	if (curtime - en.since < secs && !en.skip) return;
	if (en.potg == POTG_COMING && !en.skip && curtime - en.began < EN_WAIT_MAX && !(en.phase == EN_BOARD && en.how.lineup)) return;
	en.leave_at = curtime;
}

// Its demo up: on to the moment, then its play.
static void En_Load(void)
{
	if (en.seeking) {
		if (!cls.demoseeking) En_Enter(EN_POTG);
	}
	else if (cls.demoplayback && cls.state >= ca_active && demostarttime >= 0 && !cls.demoseeking) {
		CL_Demo_Jump(en.from, 0, DST_SEEKING_NORMAL);
		Cvar_SetValue(&cl_demospeed, 1);
		en.seeking = true;
	}
	else if (curtime - en.since > EN_STALL) {
		Com_Printf("QWLeague: the play of the game's demo would not play\n");
		En_Finish();
	}
}

// Through its player's eyes (the demo's player of their account).
static void En_Track(void)
{
	int i;
	if (curtime - en.tracked < EN_TRACK_EVERY) return;
	en.tracked = curtime;
	for (i = 0; i < MAX_CLIENTS; i++) {
		if (!Match_SlotIs(i, en.user_id, en.player)) continue;
		if (!cl.spec_locked || cl.spec_track != i) Cbuf_AddText(va("track %d\n", cl.players[i].userid));
		return;
	}
}

// The play of the game, the screen down; over (its time, its ESC, its demo
// gone): the screen up first, black, then on.
static void En_Replay(void)
{
	if (!cls.demoplayback) { En_Finish(); return; }
	if (cls.demoseeking) { Match_Want(MATCH_WANT_GAME); return; }
	if (!en.settled) en.settled = curtime;
	if (En_Skipped() || curtime - en.settled >= en.to - en.from) {
		Match_Want(MATCH_WANT_SCREEN);
		if (key_dest == key_menu && m_state == m_qwleague) En_Finish();
		return;
	}
	Match_Want(MATCH_WANT_GAME);
	En_Track();
}

// The sting over the game: its time, its ESC, or the game gone, and on.
static void En_Over(void)
{
	Match_Want(MATCH_WANT_GAME);
	if (en.how.slow) QWL_Host_SlowMouse(EN_SLOW_MOUSE);
	if (curtime - en.since >= EN_OVER_SECS || En_Skipped() || cls.state != ca_active) {
		if (en.how.slow) QWL_Host_LocalSpeed(0);
		QWL_Host_ShowScores(false);
		En_Enter(EN_BOARD);
	}
}

void After_EndThink(void)
{
	qwl_qstate_t q = Match_QueueState();
	if (en.phase || (af.at && !Result_SeriesOn(&af.r))) En_Report();
	if ((en.phase || (af.at && !Result_SeriesOn(&af.r))) && !en.watched) en.potg = En_Potg();
	if (!en.phase) return;
	if (q >= Q_FOUND && Match_Id() != en.how.session && !Match_Mocking()) {   // a match found (or a custom round begun): it's what's next
		After_EndStop();
		QWL_Demo_FetchCancel();   // (its demo off the line: the next game's)
		en.watched = true;        // (nor asked after)
		return;
	}
	switch (en.phase) {
		case EN_OVER:   En_Over(); break;
		case EN_BOARD:  En_Hold(EN_BOARD_SECS); break;
		case EN_LINEUP: En_Hold(LINEUP_SECS); break;
		case EN_LOAD:   Match_Want(MATCH_WANT_SCREEN); En_Load(); break;
		case EN_POTG:   En_Replay(); break;
		case EN_OFF:    break;
	}
}

// Black over it, a cover coming or going.
static void En_Cover(float k)
{
	if (k > 0) UI_Fill(Rect(0, 0, CW, CH), QWL_RGB(HEX_BLACK, (int)(255 * min(k, 1.0f))));
}

// A held screen's covers: out of black over its first EN_FADE, into it once leaving.
static void En_HoldCover(float t)
{
	En_Cover(max(1 - t / EN_FADE, en.leave_at ? (float)(curtime - en.leave_at) / EN_FADE : 0));
}

// The match's final board on its own over its map — flown over (the intro's
// camera) while the game's there, else its shot — the way on in the corner.
static void En_Board(float t)
{
	const qwl_result_t *r = Result_Last();
	if (cls.state == ca_active && !cls.demoplayback) {
		QWL_Host_Flyover(t);
		En_Cover(EN_BOARD_SHADE);
	}
	else MatchFx_MapGround(r->map, 1, 1, AF_GROUND_DIM);
	Scoreboard_Draw(r, t);
	UI_Keycap(CW - EN_HINT_IN - UI_KeycapWidth(EN_HINT_H, "ESC", "CONTINUE"), CH - EN_HINT_IN, EN_HINT_H, "ESC", "CONTINUE");
	En_HoldCover(t);
}

qbool Match_EndDraw(void)
{
	float t = (float)(curtime - en.since);
	switch (en.phase) {
		case EN_LOAD: case EN_POTG:   // (its seeks; the play of the game a frame before the screen goes)
			En_Cover(1);
			return true;
		case EN_BOARD:
			En_Board(t);
			return true;
		case EN_LINEUP:
			Lineup_Draw(Result_Last(), t);
			En_HoldCover(t);
			return true;
		case EN_OVER: case EN_OFF:
			break;
	}
	return false;
}

qbool Match_EndKey(int key)
{
	qbool on = key == K_ESCAPE || key == K_MOUSE1 || key == K_ENTER || key == K_SPACE;
	if (!en.phase) return false;
	if (on && (en.phase == EN_BOARD || en.phase == EN_LINEUP)) en.skip = true;
	else if (key == K_ESCAPE && en.phase == EN_LOAD) En_Finish();
	return true;
}

qbool Match_EndOverlayUp(void)
{
	return en.phase == EN_OVER || en.phase == EN_POTG;
}

// TAB held: the match's board over all of it, at once, the game dimmed under
// it (the game's own board, the replay's moment or the game's intermission,
// isn't drawn while the end's views are up: QWL_Host_EndOverlay).
static void En_TabBoard(void)
{
	if (!QWL_Host_ScoresUp()) return;
	En_Cover(EN_BOARD_DIM);
	Scoreboard_DrawStill(Result_Last());
}

// The sting over the game, into black at its end. The play of the game: out
// of black, back into it at its end. TAB over either.
void Match_EndOverlay(void)
{
	float t = (float)(curtime - en.since), secs = en.to - en.from;
	if (en.phase == EN_OVER) {
		if (Result_Last()->watch) Watch_Sting(t);   // (a watched series': its winner named)
		else Victory_Overlay(Result_SeriesWon(Result_Last()), t);
		En_Cover((t - (EN_OVER_SECS - EN_FADE)) / EN_FADE);
	}
	else if (!en.settled) { En_Cover(1); return; }
	else {
		t = (float)(curtime - en.settled);
		Con_ClearNotify();   // (the replay's console chatter: drawn over the bar, it would garble the tag)
		Potg_Draw(en.player, t, secs);
		En_Cover(max(1 - t / EN_FADE, (t - (secs - EN_FADE)) / EN_FADE));
	}
	En_TabBoard();
}

qbool After_WatchDone(int *report)
{
	*report = en_watched_report;
	if (!en_watched_done) return false;
	en_watched_done = false;
	return true;
}

void After_Persist(qwl_persist_t *p)
{
	PERSIST(p, af);
	PERSIST(p, en);
}

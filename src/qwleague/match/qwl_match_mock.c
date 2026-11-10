/*
QWLeague match — the mocks and the console's commands: every view of the
flow on show without a match (qwl_mock ...), the way into a game on its own
(qwl_intro), out of a match wherever it's got to (qwl_abort); the match's
end faked in a game (qwl_mock slowmo) and what follows it over a demo
(qwl_mock end), each its own run, here; and the progression's made-up
numbers (progress_mock). What they set, the match's state keeps
(qwl_match_state.c); the made-up map's result is qwl_match_result.c's.
*/

#include "qwl_match_internal.h"

#define MK_DRAW_LEFT 3.5f   // `qwl_mock draw`: the lobby this long before its vote's out (its last seconds, then the draw)

static qbool mock_kits;   // qwl_mock ... clan: the mock's a clan match, its sides in made-up kits (Match_Side)

// qwl_mock end: what follows the match's end, over a demo of ours (demos/qwl/;
// the word after it, else this one) found to its match's end (its
// intermission: the result made of it) under black, then on to its play of
// the game, this long before its end — with `lineup`, both sides lined up
// first (LINEUP_SECS, the demo waiting there meanwhile), going to black over
// the last MK_END_FADE — then that play of the game (POTG_SECS, the screen
// down; TAB the match's own final board over it, not the replay's moment)
// through the eyes of the side that took it's best; then the summary as the
// demo's sides have it (yours the side that took it, `defeat`: the other; its
// sting seen already, over the game's end). The demo not playing in
// MK_END_STALL, or with no match's end: given up on.
#define MK_END_DEMO    "match-1222.mvd.gz"
#define MK_END_FADE    0.4f
#define MK_POTG_BACK   75.0
#define MK_END_STALL   15.0
#define MK_END_FAR     99999.0  // (a seek's goal past any end: it stops at the intermission)
#define MK_TRACK_EVERY 0.5      // the eyes it's through reasserted this often (a seek can drop them)
typedef enum { MK_END_OFF, MK_END_LOAD, MK_END_FIND, MK_END_LINEUP, MK_END_POTG } mk_end_phase_t;
static struct {
	mk_end_phase_t phase;
	double since, settled;   // the phase began, its seek done (UI_Now; 0: not yet)
	double tracked;          // the eyes last asked for (curtime)
	int    mode, star;       // the mode asked for (-1: the demo's), the result's player it's through the eyes of
	qbool  won, lineup;      // yours the side that took it; the line-up before the play of the game
	qbool  down;             // the screen gone down in this phase (up again: the player's ESC, on)
} mk_end;
TRANSIENT static double mk_board_at;   // TAB held over the match's end or its play of the game since (UI_Now; 0: not held)

// qwl_mock slowmo: the match's end, faked, in a game (a local one on MK_SLOW_MAP
// if there's none): MK_SLOW_LEAD of it as it plays, then its end — the sting
// over it, the game going on under it slowed (the players' top speed cut, the
// mouse turning slower; TAB the match's board over it, made up, not the
// game's own) for MK_SLOW_SECS, going to black over its last MK_END_FADE —
// then what follows it (qwl_mock end's). Gravity stays the game's: cut
// alone, a jump goes higher, not slower (a slow jump needs its speed cut
// too, which only the server's game — KTX — can).
#define MK_SLOW_MAP    "dm4"
#define MK_SLOW_LEAD   2.0f
#define MK_SLOW_SECS   6.0f
#define MK_SLOW_SPEED  100.0f   // (KTX's top speed 320)
#define MK_SLOW_MOUSE  0.3f
typedef enum { MK_SLOW_OFF, MK_SLOW_LOAD, MK_SLOW_PLAY, MK_SLOW_END } mk_slow_phase_t;
static struct {
	mk_slow_phase_t phase;
	double since;            // the phase began (curtime: the UI's clock stands still while nothing of it draws)
	int    mode;
	qbool  won;
} mk_slow;

// The progression's numbers, made up: what the client isn't sent yet (the
// match's rating change, its feats, the career's counts).
const qwl_progress_mock_t progress_mock = {
	18,
	{
		{ "QUAD RUNNER", "Three quads in one map", 1 },          // (RarityHex's rare...
		{ "UNBROKEN", "Won a map without a death streak", 2 },   // ...epic...
		{ "THE CLOSER", "Took the deciding map", 3 },            // ...legendary)
	},
	411, 237, 18240, 2604100,
	1712,   // (in Diamond)
};

qbool MatchMock_Kits(void)
{
	return mock_kits;
}

void MatchMock_Persist(qwl_persist_t *p)
{
	PERSIST(p, mock_kits);
	PERSIST(p, mk_end);
	PERSIST(p, mk_slow);
}

// ---------------------------------------------------------------------------
// what follows the match's end, over a demo (qwl_mock end)

static void End_Enter(mk_end_phase_t ph)
{
	mk_end.phase = ph;
	mk_end.since = UI_Now();
	mk_end.settled = 0;
	mk_end.down = false;
	mk_end.tracked = -10;
}

// Off with demos/qwl/<demo> (a plain file name: it reaches a path), as a
// match of mode (-1: the demo's) your side won or lost, the line-up first or
// not. False: no such demo.
static qbool End_Start(const char *demo, int mode, qbool won, qbool lineup)
{
	char path[MAX_OSPATH];
	const char *c;
	for (c = demo; *c; c++) if (!isalnum((unsigned char)*c) && *c != '_' && *c != '-' && *c != '.') break;
	if (*c || !demo[0] || strstr(demo, "..")) { Com_Printf("qwl_mock end: not a demo's name \"%s\"\n", demo); return false; }
	if (snprintf(path, sizeof(path), "%s/demos/qwl/%s", com_gamedir, demo) >= (int)sizeof(path) || !COM_FileExists(path)) {
		Com_Printf("qwl_mock end: no demos/qwl/%s\n", demo);
		return false;
	}
	memset(&mk_end, 0, sizeof(mk_end));
	mk_end.mode = mode;
	mk_end.won = won;
	mk_end.lineup = lineup;
	End_Enter(MK_END_LOAD);
	After_Close();
	UI_PreloadModel(QWL_HERO_MODEL);
	Cbuf_AddText(va("disconnect\nplaydemo \"%s\"\n", path));
	Match_Want(MATCH_WANT_SCREEN);
	return true;
}

// Out of it, its demo with it.
static void End_Stop(void)
{
	mk_end.phase = MK_END_OFF;
	Cvar_SetValue(&cl_demospeed, 1);
	if (cls.demoplayback) Cbuf_AddText("disconnect\n");
}

// Through to the summary.
static void End_Finish(void)
{
	End_Stop();
	After_ShowSummary(Result_Last());
	Match_Want(MATCH_WANT_SCREEN);
}

// Through the star's eyes (the demo's player by that name).
static void End_Track(void)
{
	const char *name = Result_Last()->p[mk_end.star].name;
	int i;
	if (curtime - mk_end.tracked < MK_TRACK_EVERY) return;
	mk_end.tracked = curtime;
	for (i = 0; i < MAX_CLIENTS; i++) {
		if (cl.players[i].spectator || strcmp(cl.players[i].name, name)) continue;
		if (!cl.spec_locked || cl.spec_track != i) Cbuf_AddText(va("track %d\n", cl.players[i].userid));
		return;
	}
}

// The demo up: on to its match's end. Its intermission found: the result made
// of it, the star its winners' best; on to its play of the game (waiting
// there under the line-up, with one).
static void End_Load(void)
{
	const qwl_result_t *r = Result_Last();
	double end_t;
	if (mk_end.phase == MK_END_LOAD) {
		if (cls.demoplayback && cls.state >= ca_active && demostarttime >= 0 && !cls.demoseeking) {
			CL_Demo_Jump(MK_END_FAR, 0, DST_SEEKING_END);   // (held at its intermission)
			End_Enter(MK_END_FIND);
		}
		else if (UI_Now() - mk_end.since > MK_END_STALL) { Com_Printf("qwl_mock end: the demo would not play\n"); End_Stop(); }
		return;
	}
	if (cls.demoseeking) return;
	if (!cl.intermission) { Com_Printf("qwl_mock end: the demo has no match's end\n"); End_Stop(); return; }
	end_t = cls.demotime - demostarttime;
	Result_MockDemo(mk_end.mode, mk_end.won);
	mk_end.star = Result_MapWinner(r) == 2 ? r->n_us : 0;
	CL_Demo_Jump(max(0.0, end_t - MK_POTG_BACK), 0, DST_SEEKING_NORMAL);
	Cvar_SetValue(&cl_demospeed, 1);   // (seeking: held there under the line-up, else played once it's there)
	End_Enter(mk_end.lineup ? MK_END_LINEUP : MK_END_POTG);
}

// The play of the game's: its start (once a phase), and whether the player
// brought the screen up over it once it had gone down (their ESC: on).
static qbool End_Skipped(void)
{
	if (!mk_end.settled) mk_end.settled = UI_Now();
	if (key_dest != key_menu) mk_end.down = true;
	return mk_end.down && key_dest == key_menu && m_state == m_qwleague;
}

static void End_Think(void)
{
	double now = UI_Now();
	if (mk_end.phase >= MK_END_FIND && !cls.demoplayback) {   // the demo gone
		if (mk_end.phase == MK_END_FIND) { Com_Printf("qwl_mock end: the demo has no match's end\n"); End_Stop(); return; }
		if (mk_end.phase == MK_END_POTG) { End_Finish(); return; }
	}
	switch (mk_end.phase) {
		case MK_END_LOAD: case MK_END_FIND:
			Match_Want(MATCH_WANT_SCREEN);
			End_Load();
			break;
		case MK_END_LINEUP:
			Match_Want(MATCH_WANT_SCREEN);
			if (cls.demoseeking) break;
			if (!mk_end.settled) {   // there: held till its play
				mk_end.settled = now;
				Cvar_SetValue(&cl_demospeed, 0);
			}
			if (now - mk_end.since >= LINEUP_SECS) {
				Cvar_SetValue(&cl_demospeed, 1);
				End_Enter(MK_END_POTG);
			}
			break;
		case MK_END_POTG:
			if (cls.demoseeking) { Match_Want(MATCH_WANT_GAME); break; }
			if (End_Skipped() || now - mk_end.settled >= POTG_SECS) {   // over (in black): the screen up first, black, then out of the demo
				Match_Want(MATCH_WANT_SCREEN);
				if (key_dest == key_menu && m_state == m_qwleague) End_Finish();
				break;
			}
			Match_Want(MATCH_WANT_GAME);
			End_Track();
			break;
		case MK_END_OFF:
			break;
	}
}

// ---------------------------------------------------------------------------
// the match's end, faked, in a game (qwl_mock slowmo)

static void Slow_Enter(mk_slow_phase_t ph)
{
	mk_slow.phase = ph;
	mk_slow.since = curtime;
}

// Out of it: the game's own pace again.
static void Slow_Stop(void)
{
	if (mk_slow.phase == MK_SLOW_END) QWL_Host_LocalSpeed(0);
	mk_slow.phase = MK_SLOW_OFF;
}

static void Slow_Think(void)
{
	double t = curtime - mk_slow.since;
	if (mk_slow.phase != MK_SLOW_LOAD && cls.state != ca_active) { Slow_Stop(); return; }   // the game gone
	Match_Want(MATCH_WANT_GAME);
	switch (mk_slow.phase) {
		case MK_SLOW_LOAD:
			if (cls.state == ca_active) Slow_Enter(MK_SLOW_PLAY);
			break;
		case MK_SLOW_PLAY:
			if (t < MK_SLOW_LEAD) break;
			QWL_Host_LocalSpeed(MK_SLOW_SPEED);
			Slow_Enter(MK_SLOW_END);
			break;
		case MK_SLOW_END:
			QWL_Host_SlowMouse(MK_SLOW_MOUSE);
			if (t < MK_SLOW_SECS) break;
			Slow_Stop();
			End_Start(MK_END_DEMO, mk_slow.mode, mk_slow.won, false);
			break;
		case MK_SLOW_OFF:
			break;
	}
}

void MatchMock_EndThink(void)
{
	if (mk_slow.phase) Slow_Think();
	if (mk_end.phase) End_Think();
}

// Black over it, a cover coming or going.
static void End_Cover(float k)
{
	if (k > 0) UI_Fill(Rect(0, 0, CW, CH), QWL_RGB(HEX_BLACK, (int)(255 * min(k, 1.0f))));
}

qbool Match_EndDraw(void)
{
	float t = (float)(UI_Now() - mk_end.since);
	switch (mk_end.phase) {
		case MK_END_LOAD: case MK_END_FIND: case MK_END_POTG:   // (its seeks; the play of the game a frame before the screen goes)
			End_Cover(1);
			return true;
		case MK_END_LINEUP:
			Lineup_Draw(Result_Last(), t);
			End_Cover(max(1 - t / MK_END_FADE, (t - (LINEUP_SECS - MK_END_FADE)) / MK_END_FADE));   // (out of black, back into it)
			return true;
		case MK_END_OFF:
			break;
	}
	return false;
}

qbool Match_EndKey(int key)
{
	qbool on = key == K_ESCAPE || key == K_MOUSE1 || key == K_ENTER || key == K_SPACE;
	if (!mk_end.phase) return false;
	if (key == K_ESCAPE && mk_end.phase <= MK_END_FIND) End_Stop();
	else if (on && mk_end.phase == MK_END_LINEUP) mk_end.since = min(mk_end.since, UI_Now() - (LINEUP_SECS - MK_END_FADE));
	return true;
}

qbool Match_EndOverlayUp(void)
{
	return mk_slow.phase == MK_SLOW_END || mk_end.phase == MK_END_POTG;
}

// TAB held: the match's board over all of it (the game's own under it: the
// replay's moment, the local game's), arriving anew each time.
static void End_Board(void)
{
	if (!QWL_Host_ScoresUp()) { mk_board_at = 0; return; }
	if (!mk_board_at) mk_board_at = UI_Now();
	End_Cover(1);
	Scoreboard_Draw(Result_Last(), (float)(UI_Now() - mk_board_at));
}

// The match's end, faked: its sting over the game, into black at its end. The
// play of the game: out of black, back into it at its end. TAB over either.
void Match_EndOverlay(void)
{
	float t;
	if (mk_slow.phase == MK_SLOW_END) {
		t = (float)(curtime - mk_slow.since);
		Victory_Overlay(mk_slow.won, t);
		End_Cover((t - (MK_SLOW_SECS - MK_END_FADE)) / MK_END_FADE);
	}
	else if (!mk_end.settled) { End_Cover(1); return; }
	else {
		t = (float)(UI_Now() - mk_end.settled);
		Potg_Draw(&Result_Last()->p[mk_end.star], t);
		End_Cover(max(1 - t / MK_END_FADE, (t - (POTG_SECS - MK_END_FADE)) / MK_END_FADE));
	}
	End_Board();
}

// ---------------------------------------------------------------------------
// the command's words

static const char *const mock_flags[] = { "clan", "shots", "hold", "defeat", "lineup" };   // the words that aren't a mode
#define MOCK_FLAGS ((int)(sizeof(mock_flags) / sizeof(mock_flags[0])))

// Whether `word` is among the command's words from `from` on.
static qbool Mock_Has(int from, const char *word)
{
	int i;
	for (i = from; i < Cmd_Argc(); i++) if (!strcmp(Cmd_Argv(i), word)) return true;
	return false;
}

static qbool Mock_IsFlag(const char *word)
{
	int k;
	for (k = 0; k < MOCK_FLAGS; k++) if (!strcmp(word, mock_flags[k])) return true;
	return false;
}

// The mode among the command's words from `from` on, as typed (any case; -1:
// none); *other: the first word that's neither a mode nor a flag ("" none).
static int Mock_ModeArg(int from, const char **other)
{
	int i, mode = -1;
	*other = "";
	for (i = from; i < Cmd_Argc(); i++) {
		const char *a = Cmd_Argv(i);
		int m = Match_ModeIndex(a);
		if (m >= 0) mode = m;
		else if (!Mock_IsFlag(a) && !(*other)[0]) *other = a;
	}
	return mode;
}

// ---------------------------------------------------------------------------
// the commands

// The way into a game on its own, its options from word `from` on: [mode]
// [shots] [hold] [clan]. Typed into the console over the screen or a game:
// the console out of the way, the intro now. The queue as it was.
static void Mock_Intro(int from)
{
	const char *other;
	int mode = Mock_ModeArg(from, &other);
	if (key_dest == key_console && (m_state == m_qwleague || cls.state == ca_active)) Con_ToggleConsole_f();
	Match_IntroPreview(mode, Mock_Has(from, "shots"), Mock_Has(from, "hold"));
}

// A queue state forced, in [mode]'s queue (else as it is); the server's queue
// set aside till `qwl_mock idle`, the lobby held till the next qwl_mock.
static void Mock_Queue(int state)
{
	const char *other;
	int mode = Mock_ModeArg(2, &other);
	if (other[0]) { Com_Printf("qwl_mock: no mode \"%s\"\n", other); return; }
	Match_MockQueue((qwl_qstate_t)state, mode, 0);
}

// ...the lobby as if it had been up till its vote's last seconds: the maps
// drawn and revealed after them.
static void Mock_Draw(int unused)
{
	const char *other;
	int mode = Mock_ModeArg(2, &other);
	if (other[0]) { Com_Printf("qwl_mock: no mode \"%s\"\n", other); return; }
	Match_MockQueue(Q_LOBBY, mode, LOBBY_BAND_AT + LOBBY_VOTE_SECS - MK_DRAW_LEFT);
}

static void Mock_Idle(int unused)
{
	Match_MockIdle();
}

// What comes after a map, made up: mid-series, or the series over, won, lost
// or won by forfeit; [mode]'s (else the picked one's).
static void Mock_After(int kind)
{
	const char *other;
	int mode = Mock_ModeArg(2, &other);
	Result_Mock(mode >= 0 ? mode : Match_BaseOf(Match_Picked() & ~MATCH_UNRANKED), (qwl_after_mock_t)kind);
	After_Show(Result_Last());
	Match_Want(MATCH_WANT_SCREEN);
}

// A match called off, told, made up: in its game (the verdict), your doing
// with a cooldown (the verdict, its penalty), or before it started at no
// cost to you (the notice); [mode]'s (else the picked one's). A new one each
// time (the same match is never told twice).
typedef enum { MK_OFF_INGAME, MK_OFF_PENALTY, MK_OFF_NOTICE } mk_off_t;
#define MK_COOLDOWN 180.0   // (the penalty's: made up)
static void Mock_CalledOff(int kind)
{
	static qwl_mm_t mt;   // (large: not on the stack)
	static int id = -1000;
	const char *other;
	int mode = Mock_ModeArg(2, &other), k;
	memset(&mt, 0, sizeof(mt));
	mt.session_id = --id;
	strlcpy(mt.mode, qwl_modes[mode >= 0 ? mode : Match_BaseOf(Match_Picked() & ~MATCH_UNRANKED)].id, sizeof(mt.mode));
	mt.n_series = MATCH_BEST_OF;
	for (k = 0; k < mt.n_series; k++) strlcpy(mt.series[k].map, k ? "dm2" : "dm3", sizeof(mt.series[k].map));
	mt.series[0].winner = 1;
	strlcpy(mt.end_title, "Match called off", sizeof(mt.end_title));
	strlcpy(mt.end_body, kind == MK_OFF_INGAME ? "Its server stopped responding." : kind == MK_OFF_PENALTY
	        ? "You didn't ready up in time." : "A player declined the ready check.", sizeof(mt.end_body));
	mt.end_fault = kind == MK_OFF_PENALTY ? 1 : kind == MK_OFF_NOTICE ? 3 : 0;
	if (kind == MK_OFF_PENALTY) mt.cooldown_until = Sys_DoubleTime() + MK_COOLDOWN;
	Outcome_Show(&mt, kind == MK_OFF_INGAME);
	Match_Want(MATCH_WANT_SCREEN);
}

static void Mock_Servers(int unused)
{
	Match_MockServers();
}

// Your side in voice, made up: 0 off, 1 on, 2 on with a teammate's panel up,
// 3 left (its bar's JOIN), 4 joining.
static void Mock_Voice(int unused)
{
	int v = Cmd_Argc() > 2 ? atoi(Cmd_Argv(2)) : 1;
	MatchVoice_Mock(v != 0);
	MatchVoice_Open(v == 2 ? 1 : -1);
	if (v == 3) MatchVoice_Click(HIT_MV_JOIN);   // (out of it, as its LEAVE does)
	if (v == 4) MatchVoice_MockJoining();
}

// What follows the match's end, over a demo of ours (above): [mode] [demo]
// [defeat] [lineup] — the demo a file in demos/qwl/ (MK_END_DEMO else).
static void Mock_End(int unused)
{
	const char *demo;
	int mode = Mock_ModeArg(2, &demo);
	End_Start(demo[0] ? demo : MK_END_DEMO, mode, !Mock_Has(2, "defeat"), Mock_Has(2, "lineup"));
}

// The match's end, faked, in a game (above), then what follows it: [mode]
// [defeat].
static void Mock_SlowMo(int unused)
{
	const char *other;
	memset(&mk_slow, 0, sizeof(mk_slow));
	mk_slow.mode = Mock_ModeArg(2, &other);
	mk_slow.won = !Mock_Has(2, "defeat");
	Result_Mock(mk_slow.mode >= 0 ? mk_slow.mode : Match_BaseOf(Match_Picked() & ~MATCH_UNRANKED),
	            mk_slow.won ? AFTER_VICTORY : AFTER_DEFEAT);   // (TAB's board meanwhile)
	After_Close();
	Slow_Enter(cls.state == ca_active ? MK_SLOW_PLAY : MK_SLOW_LOAD);
	if (cls.state != ca_active) Cbuf_AddText("map " MK_SLOW_MAP "\n");
	if (key_dest == key_console) Con_ToggleConsole_f();
	Match_Want(MATCH_WANT_GAME);
}

// The search's sound alone (PLAY's is barred while connected).
static void Mock_QueueSound(int unused)
{
	UI_Sound(QWL_SND_QUEUE);
}

static const struct {
	const char *name;
	void      (*run)(int arg);
	int         arg;    // its own: a queue state, a kind of result, the first of its words
	qbool       view;   // it puts a view on show: the sides in kits by its words (`clan`), else plain
} mock_cmds[] = {
	{ "idle", Mock_Idle, 0, true }, { "search", Mock_Queue, Q_SEARCHING, true }, { "found", Mock_Queue, Q_FOUND, true },
	{ "ready", Mock_Queue, Q_READY, true }, { "connecting", Mock_Queue, Q_CONNECTING, true }, { "lobby", Mock_Queue, Q_LOBBY, true },
	{ "draw", Mock_Draw, 0, true }, { "ingame", Mock_Queue, Q_INGAME, true }, { "intro", Mock_Intro, 2, true },
	{ "score", Mock_After, AFTER_MAP, true }, { "end", Mock_End, 0, true }, { "slowmo", Mock_SlowMo, 0, true },
	{ "victory", Mock_After, AFTER_VICTORY, true }, { "defeat", Mock_After, AFTER_DEFEAT, true },
	{ "forfeit", Mock_After, AFTER_FORFEIT, true }, { "calledoff", Mock_CalledOff, MK_OFF_INGAME, true },
	{ "penalty", Mock_CalledOff, MK_OFF_PENALTY, true }, { "notice", Mock_CalledOff, MK_OFF_NOTICE, true },
	{ "servers", Mock_Servers, 0, false }, { "voice", Mock_Voice, 0, false }, { "queuesound", Mock_QueueSound, 0, false },
};
#define MOCK_CMDS ((int)(sizeof(mock_cmds) / sizeof(mock_cmds[0])))

// How it's typed: its words, the modes.
static void Mock_Usage(void)
{
	char s[512] = "qwl_mock <";
	int i;
	for (i = 0; i < MOCK_CMDS; i++) {
		if (i) strlcat(s, "|", sizeof(s));
		strlcat(s, mock_cmds[i].name, sizeof(s));
	}
	strlcat(s, "> [mode:", sizeof(s));
	for (i = 0; i < QWL_MODES; i++) {
		strlcat(s, " ", sizeof(s));
		strlcat(s, qwl_modes[i].id, sizeof(s));
	}
	strlcat(s, "] [clan] (end: [demo] [defeat] [lineup]; slowmo: [defeat])\n", sizeof(s));
	Com_Printf("%s", s);
}

// qwl_mock <what> [mode] [clan] (mock_cmds; clan: the sides two clans in
// made-up kits), qwl_intro [mode] [shots] [hold] [clan] (qwl_mock intro's
// shortcut), qwl_abort (dev: out of the match wherever it's got to — off the
// server, the match called off, out of the queue).
qbool Match_Command(const char *name)
{
	const char *a = Cmd_Argc() > 1 ? Cmd_Argv(1) : "";
	int i;
	if (!strcmp(name, "qwl_intro") || !strcmp(name, "qwl_abort") || !strcmp(name, "qwl_mock")) {   // (qwl_mock slowmo's, end's run over)
		if (mk_slow.phase) Slow_Stop();
		if (mk_end.phase) End_Stop();
	}
	if (!strcmp(name, "qwl_intro")) {
		mock_kits = Mock_Has(1, "clan");
		Mock_Intro(1);
		return true;
	}
	if (!strcmp(name, "qwl_abort")) {
		if (cls.state >= ca_connected) Cbuf_AddText("disconnect\n");
		if (Match_Mocking()) Match_MockIdle();
		else QWL_API_MatchAbort();
		return true;
	}
	if (strcmp(name, "qwl_mock")) return false;
	for (i = 0; i < MOCK_CMDS; i++) {
		if (strcmp(a, mock_cmds[i].name)) continue;
		if (mock_cmds[i].view) mock_kits = Mock_Has(2, "clan");
		mock_cmds[i].run(mock_cmds[i].arg);
		return true;
	}
	Mock_Usage();
	return true;
}

/*
QWLeague match — the mocks and the console's commands: every view of the
flow on show without a match (qwl_mock ...), the way into a game on its own
(qwl_intro), out of a match wherever it's got to (qwl_abort); the series'
end's run on a past match (qwl_mock end in a game, qwl_mock potg straight
to its board); and the progression's made-up numbers (progress_mock). What they set, the match's state keeps
(qwl_match_state.c); the made-up map's result is qwl_match_result.c's.
*/

#include "qwl_match_internal.h"

#define MK_DRAW_LEFT 3.5f   // `qwl_mock draw`: the lobby this long before its vote's out (its last seconds, then the draw)

static qbool mock_kits;   // qwl_mock ... clan: the mock's a clan match, its sides in made-up kits (Match_Side)
static qbool mock_black;  // ...clan black: the other clan all in QW's black

// qwl_mock end / potg: the series' end's run (After_End, qwl_match_after.c)
// on a past match of ours: its report (the word after it, MK_END_MATCH else)
// the result — yours the side that took it (`defeat`: the other) — and its
// session's play of the game the run's. `end`: in a game (a local one on
// MK_END_MAP if there's none), MK_END_LEAD of it as it plays, then its end:
// the sting over it, the game going on under it slowed (the players' top
// speed cut, the mouse turning slower; gravity stays the game's: cut alone, a
// jump goes higher, not slower — a slow jump needs its speed cut too, which
// only the server's game, KTX, can). `potg`: straight to its board (with
// `lineup`, both sides lined up after it). Its report not got (a match of
// another API's): on all the same with a made-up result, no play of the game.
#define MK_END_MATCH 1222   // (dev's: its play of the game final, its demo in the clips' cache)
#define MK_END_MAP   "dm4"
#define MK_END_LEAD  2.0f
#define MK_END_WAIT  8.0   // its report not in by this (curtime, from its game or its asking): on with a made-up result
#define MK_END_STALL 20.0  // its local game not up in this: given up on
// REPORT: potg's, its report coming; LOAD, PLAY: end's game.
typedef enum { MK_END_OFF, MK_END_REPORT, MK_END_LOAD, MK_END_PLAY } mk_end_phase_t;
static struct {
	mk_end_phase_t phase;
	double since;            // its game up (curtime)
	int    report;           // the match asked for
	qbool  won, lineup;
} mk_end;
TRANSIENT static qwl_matchrep_t mk_rep;   // (a snapshot: fetched again after a reload)

// qwl_mock <state> <seconds>: the state forced that long from now (time to
// tab out to another window first); its mode; when (curtime; 0: none waiting).
#define MK_LATER_MAX 60
TRANSIENT static struct { int state, mode; double at; } mk_later;
// qwl_mock score out of a game: a game loaded under it first (its views are
// drawn over the map flown over), then shown; its queue, since when (curtime;
// 0: none waiting).
TRANSIENT static struct { int code; double since; } mk_score;

// The summary's numbers, made up: the match's rating change, your Elo after it.
const qwl_progress_mock_t progress_mock = {
	18,
	1712,   // (in Diamond)
};
#define MK_RANKUP_ELO 1758   // qwl_mock victory rankup's: its +18 from 1740 (Diamond) over Master's line
static qbool mock_rankup;   // ...asked for
static qwl_mock_placement_t mock_placement;   // qwl_mock victory placement / placed

int MatchMock_Elo(void)
{
	return mock_rankup ? MK_RANKUP_ELO : progress_mock.elo;
}

qwl_mock_placement_t MatchMock_Placement(void)
{
	return mock_placement;
}

// The progression's, made up: the mastery families as the API has them (their
// tiers the registry's), each where it stood before the match and what it
// added — three of them over a tier by it (MATCHES to epic, FRAGS to
// legendary, the lightning gun to mythic), FRAGS the arsenal's sum; WINS'
// gain only a won series'. Then the achievements it unlocked, as many as
// qwl_mock progress asked (MK_PR_ACHS else), from the registry.
#define MK_PR_ACHS 2
static const struct {
	const char *id, *name;
	int before, gained;
	int tiers[5];   // (common .. mythic)
} mk_fams[] = {
	{ "matches", "Matches", 299, 1, { 20, 75, 300, 800, 1400 } },
	{ "wins", "Wins", 232, 1, { 15, 50, 200, 400, 600 } },
	{ "frags", "Frags", 17460, 50, { 500, 4000, 10000, 17500, 40000 } },
	{ "damage", "Damage", 4550140, 12400, { 50000, 300000, 1000000, 2500000, 7000000 } },
	{ "rl-kills", "Rocketeer", 10436, 21, { 300, 1500, 6000, 12000, 30000 } },
	{ "lg-kills", "Shaftmaster", 7489, 14, { 100, 500, 1250, 3000, 7500 } },
	{ "gl-kills", "Grenadier", 567, 3, { 25, 150, 500, 1000, 2000 } },
	{ "ssg-kills", "Gunslinger", 430, 4, { 50, 300, 750, 2000, 4000 } },
	{ "sg-kills", "Boomstick", 1238, 5, { 100, 750, 1500, 3500, 8000 } },
	{ "sng-kills", "Perforator", 120, 2, { 25, 100, 400, 1000, 2000 } },
	{ "ng-kills", "Nailer", 9, 0, { 5, 10, 30, 75, 150 } },
	{ "axe-kills", "Lumberjack", 6, 1, { 5, 30, 75, 150, 300 } },
};
#define MK_FAMS ((int)(sizeof(mk_fams) / sizeof(mk_fams[0])))
static const struct { const char *id, *name, *desc; int rarity; } mk_achs[PROGRESS_ACHS] = {
	{ "quad-runner", "Quad Runner", "Hold quad for 40% of all quad time in a 4on4 game", 3 },
	{ "rocket-surgeon", "Rocket Surgeon", "Land 15+ direct RL hits in a single match", 1 },
	{ "first-blood", "First Blood", "Get the match's first frag", 0 },
};
static int mock_achs = MK_PR_ACHS;   // qwl_mock progress's achievements

void MatchMock_Progress(qwl_progress_t *p, qbool won)
{
	int i, k;
	memset(p, 0, sizeof(*p));
	for (i = 0; i < MK_FAMS && i < QWL_FAM_MAX; i++) {
		qwl_progress_fam_t *f = &p->fam[p->n_fams++];
		strlcpy(f->id, mk_fams[i].id, sizeof(f->id));
		strlcpy(f->name, mk_fams[i].name, sizeof(f->name));
		f->before = mk_fams[i].before;
		f->gained = !strcmp(f->id, "wins") && !won ? 0 : mk_fams[i].gained;
		f->tier_count = 5;
		for (k = 0; k < f->tier_count; k++) { f->tiers[k].threshold = mk_fams[i].tiers[k]; f->tiers[k].rarity = k; }
	}
	for (i = 0; i < mock_achs && i < PROGRESS_ACHS; i++) {
		strlcpy(p->ach[i].id, mk_achs[i].id, sizeof(p->ach[i].id));
		strlcpy(p->ach[i].name, mk_achs[i].name, sizeof(p->ach[i].name));
		strlcpy(p->ach[i].desc, mk_achs[i].desc, sizeof(p->ach[i].desc));
		p->ach[i].rarity = mk_achs[i].rarity;
	}
	p->n_achs = i;
}

qbool MatchMock_Kits(void)
{
	return mock_kits;
}

qbool MatchMock_KitsBlack(void)
{
	return mock_kits && mock_black;
}

void MatchMock_Persist(qwl_persist_t *p)
{
	PERSIST(p, mock_kits);
	PERSIST(p, mock_black);
	PERSIST(p, mk_end);
	PERSIST(p, mock_achs);
	PERSIST(p, mock_rankup);
	PERSIST(p, mock_placement);
}

// ---------------------------------------------------------------------------
// the series' end on a past match (qwl_mock end, potg)

static void End_Stop(void)
{
	mk_end.phase = MK_END_OFF;
}

// A queue state asked for later (qwl_mock found 5), forced once its time
// comes; qwl_mock score's game up: its views.
void MatchMock_LaterThink(void)
{
	if (mk_score.since && cls.state == ca_active) {
		mk_score.since = 0;
		Result_Mock(mk_score.code, AFTER_MAP);
		After_Show(Result_Last());
		Match_Want(MATCH_WANT_SCREEN);
	}
	else if (mk_score.since && curtime - mk_score.since > MK_END_STALL) {
		mk_score.since = 0;
		Com_Printf("qwl_mock: its game (" MK_END_MAP ") didn't come up\n");
	}
	if (!mk_later.at || curtime < mk_later.at) return;
	mk_later.at = 0;
	Match_MockQueue((qwl_qstate_t)mk_later.state, mk_later.mode, 0);
}

// Its game up (end's), MK_END_LEAD of it played; its report in: the result
// made of it, and the run off.
void MatchMock_EndThink(void)
{
	after_end_t how;
	qbool in_game = mk_end.phase != MK_END_REPORT, ready;
	if (!mk_end.phase) return;
	Match_Want(in_game ? MATCH_WANT_GAME : MATCH_WANT_SCREEN);
	if (mk_end.phase == MK_END_LOAD) {
		if (cls.state == ca_active) { mk_end.phase = MK_END_PLAY; mk_end.since = curtime; }
		else if (curtime - mk_end.since > MK_END_STALL) { Com_Printf("qwl_mock: its game (" MK_END_MAP ") didn't come up\n"); End_Stop(); }
		return;
	}
	if (in_game && cls.state != ca_active) { End_Stop(); return; }   // the game gone
	QWL_API_MatchReport(mk_end.report, &mk_rep);
	ready = mk_rep.state == QWL_LADDER_READY && mk_rep.id == mk_end.report;
	if (!ready && mk_rep.state != QWL_LADDER_FAILED && curtime - mk_end.since < MK_END_WAIT) return;
	if (in_game && curtime - mk_end.since < MK_END_LEAD) return;
	if (ready) {
		Result_MockReport(&mk_rep, mk_end.won);
		how.session = mk_rep.session_id;
	}
	else {   // (not on this API: the flow all the same, made up, without a play of the game)
		Com_Printf("qwl_mock: no report for match %d here: a made-up result, no play of the game\n", mk_end.report);
		Result_Mock(Match_BaseOf(Match_Picked() & ~MATCH_QUICK), mk_end.won ? AFTER_VICTORY : AFTER_DEFEAT);
		how.session = 0;
	}
	how.in_game = how.slow = in_game;
	how.lineup = mk_end.lineup;
	End_Stop();
	After_End(&how);
}

// ---------------------------------------------------------------------------
// the command's words

// The words that aren't a mode.
static const char *const mock_flags[] = {
	"clan", "black", "shots", "hold", "defeat", "lineup", "rankup", "quick", "placement", "placed",
	"warmup", "ready", "countdown", "paused", "timeout", "custom",   // (ingame's game: Mock_Game)
	"over", "next",                                                  // (watch's: Mock_Watch)
};
#define MOCK_FLAGS ((int)(sizeof(mock_flags) / sizeof(mock_flags[0])))

// Whether `word` is among the command's words from `from` on.
static qbool Mock_Has(int from, const char *word)
{
	int i;
	for (i = from; i < Cmd_Argc(); i++) if (!strcmp(Cmd_Argv(i), word)) return true;
	return false;
}

// A word that's a count of seconds (a queue state's delay): its value, else -1.
static int Mock_Seconds(const char *word)
{
	char *end;
	long n;
	if (!isdigit((unsigned char)word[0])) return -1;
	errno = 0;
	n = strtol(word, &end, 10);
	return errno || *end || n > MK_LATER_MAX ? -1 : (int)n;
}

static qbool Mock_IsFlag(const char *word)
{
	int k;
	for (k = 0; k < MOCK_FLAGS; k++) if (!strcmp(word, mock_flags[k])) return true;
	return Mock_Seconds(word) >= 0;   // (a delay)
}

// The delay among the command's words from `from` on, seconds (0: none).
static int Mock_Delay(int from)
{
	int i, s;
	for (i = from; i < Cmd_Argc(); i++) if ((s = Mock_Seconds(Cmd_Argv(i))) > 0) return s;
	return 0;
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
// [shots] [hold] [clan]; with `map`, a further map of a series presented
// instead (the map, its name, the announcer: no VS). Typed into the console
// over the screen or a game: the console out of the way, the intro now. The
// queue as it was.
static void Mock_Intro(int from)
{
	const char *other;
	int mode = Mock_ModeArg(from, &other);
	if (key_dest == key_console && (m_state == m_qwleague || cls.state == ca_active)) Con_ToggleConsole_f();
	if (Mock_Has(from, "map")) Match_IntroPreviewMap(mode, Mock_Has(from, "hold"));
	else Match_IntroPreview(mode, Mock_Has(from, "shots"), Mock_Has(from, "hold"));
}

// A mocked queue's game (ingame): its controls as its words have it — warmup
// (ready: you are), countdown, else live (paused; timeout: a player gone);
// custom: a Custom round of yours (BACK TO LOBBY).
static void Mock_Game(void)
{
	room_mock_t g;
	memset(&g, 0, sizeof(g));
	g.phase = Mock_Has(2, "warmup") ? KTX_WARMUP : Mock_Has(2, "countdown") ? KTX_COUNTDOWN : KTX_LIVE;
	g.ready = Mock_Has(2, "ready");
	g.timeout = Mock_Has(2, "timeout");
	g.paused = g.timeout || Mock_Has(2, "paused");
	g.custom = Mock_Has(2, "custom");
	Room_MockControls(&g);
}

// A queue state forced, in [mode]'s queue (else as it is), now or [seconds]
// from now (up to MK_LATER_MAX: time to tab out first); the server's queue set
// aside till `qwl_mock idle`, the lobby held till the next qwl_mock. In its
// game (ingame): its controls too (Mock_Game).
static void Mock_Queue(int state)
{
	const char *other;
	int mode = Mock_ModeArg(2, &other), later = Mock_Delay(2);
	if (other[0]) { Com_Printf("qwl_mock: no mode \"%s\" (a delay: 1-%d seconds)\n", other, MK_LATER_MAX); return; }
	if (state == Q_INGAME) Mock_Game();
	mk_later.at = 0;
	if (!later) {
		Match_MockQueue((qwl_qstate_t)state, mode, 0);
		return;
	}
	mk_later.state = state;
	mk_later.mode = mode;
	mk_later.at = curtime + later;
	Com_Printf("qwl_mock: %s in %d s\n", Cmd_Argv(1), later);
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

// ...an arranged match's lobby (a tournament fixture's), its veto on your
// turn, its antilag vote and a server swap waiting: played out here.
static void Mock_Veto(int unused)
{
	Match_MockQueue(Q_LOBBY, Match_ModeIndex("4on4"), 0);
	Arranged_Mock();
}

static void Mock_Idle(int unused)
{
	mk_later.at = 0;   // (one waiting: off too)
	Match_MockIdle();
}

// What comes after a map, made up: mid-series, or the series over, won, lost
// or won by forfeit; [mode]'s (else the picked one's); `rankup`: its Elo
// crossing into a higher tier (the promotion's beats on the summary);
// `quick`: a Quick Play game (one map, no rating); `placement`: one of your
// placement games (no points, no tier); `placed`: your last one.
static void Mock_After(int kind)
{
	const char *other;
	int mode = Mock_ModeArg(2, &other);
	mock_rankup = Mock_Has(2, "rankup");
	mock_placement = Mock_Has(2, "placed") ? MOCK_PLACEMENT_LAST : Mock_Has(2, "placement") ? MOCK_PLACEMENT_GAME : MOCK_PLACEMENT_NONE;
	mode = mode >= 0 ? mode : Match_BaseOf(Match_Picked() & ~MATCH_QUICK);
	if (Mock_Has(2, "quick")) mode |= MATCH_QUICK;
	mk_score.since = 0;
	if (kind == AFTER_MAP && !(cls.state == ca_active && !cls.demoplayback)) {   // mid-series, no game: one loaded under it first
		mk_score.code = mode;
		mk_score.since = curtime;
		if (key_dest == key_console) Con_ToggleConsole_f();
		Cbuf_AddText("disconnect\nmap " MK_END_MAP "\n");
		return;
	}
	Result_Mock(mode, (qwl_after_mock_t)kind);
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
	strlcpy(mt.mode, qwl_modes[mode >= 0 ? mode : Match_BaseOf(Match_Picked() & ~MATCH_QUICK)].id, sizeof(mt.mode));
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

// A search, and a raise of your max ping offered in it.
static void Mock_CapOffer(int unused)
{
	Match_MockQueue(Q_SEARCHING, Match_ModeIndex("4on4"), 0);
	Offer_Mock();
}

// An official game of yours near, made up: a queue pressed asks about it,
// the ready check says it (`qwl_mock found` after).
static void Mock_Overlap(int unused)
{
	Match_MockQueue(Q_IDLE, -1, 0);
	Overlap_Mock();
}

static void Mock_Servers(int unused)
{
	Match_MockServers(!Mock_Has(2, "off"));
}

// Your side in voice, made up: 0 off, 1 on, 2 on with a teammate's panel up,
// 3 left (its bar's JOIN), 4 joining, 5 on with your last teammate dropping
// out and back (the join / leave cues).
static void Mock_Voice(int unused)
{
	int v = Cmd_Argc() > 2 ? atoi(Cmd_Argv(2)) : 1;
	MatchVoice_Mock(v != 0);
	MatchVoice_Open(v == 2 ? 1 : -1);
	if (v == 3) MatchVoice_Click(HIT_MV_JOIN);   // (out of it, as its LEAVE does)
	if (v == 4) MatchVoice_MockJoining();
	if (v == 5) MatchVoice_MockChurn();
}

// The series' end on a past match (above), in a game (`end`) or straight to
// its board (`potg`): [match] [defeat] (potg: [lineup]).
static void Mock_EndRun(int in_game)
{
	const char *word;
	char *end = NULL;
	long id = MK_END_MATCH;
	Mock_ModeArg(2, &word);
	if (word[0]) {
		errno = 0;
		id = strtol(word, &end, 10);
		if (errno || end == word || *end || id <= 0 || id > INT_MAX) { Com_Printf("qwl_mock: not a match \"%s\"\n", word); return; }
	}
	memset(&mk_end, 0, sizeof(mk_end));
	mk_end.report = (int)id;
	mk_end.won = !Mock_Has(2, "defeat");
	mk_end.lineup = Mock_Has(2, "lineup");
	After_Close();
	if (key_dest == key_console) Con_ToggleConsole_f();
	mk_end.since = curtime;
	if (!in_game) {
		mk_end.phase = MK_END_REPORT;
		Match_Want(MATCH_WANT_SCREEN);
		return;
	}
	mk_end.phase = cls.state == ca_active && !cls.demoplayback ? MK_END_PLAY : MK_END_LOAD;
	if (mk_end.phase == MK_END_LOAD) Cbuf_AddText("disconnect\nmap " MK_END_MAP "\n");
	Match_Want(MATCH_WANT_GAME);
}

// The progression on its own, made up (its sting and summary seen): [mode]
// [defeat] [0-3] — the achievements it unlocked (MK_PR_ACHS else).
static void Mock_Progress(int unused)
{
	const char *word;
	int mode = Mock_ModeArg(2, &word);
	mock_achs = MK_PR_ACHS;
	if (word[0]) {
		if (strlen(word) != 1 || word[0] < '0' || word[0] > '0' + PROGRESS_ACHS) {
			Com_Printf("qwl_mock progress: 0-%d achievements, not \"%s\"\n", PROGRESS_ACHS, word);
			return;
		}
		mock_achs = word[0] - '0';
	}
	Result_Mock(mode >= 0 ? mode : Match_BaseOf(Match_Picked() & ~MATCH_QUICK), Mock_Has(2, "defeat") ? AFTER_DEFEAT : AFTER_VICTORY);
	After_ShowProgress(Result_Last());
	if (key_dest == key_console) Con_ToggleConsole_f();
	Match_Want(MATCH_WANT_SCREEN);
}

// A match watched on its stream, made up: a map's end mid-series (`next`:
// from its switch to the next map, the map presented); `over`: its series'
// end (the sting, its final board), a recorded series' (MK_END_MATCH, else
// the match named) to its play of the game and its report; `clan`: two
// clans in their kits (a made-up one's).
static void Mock_Watch(int unused)
{
	const char *word;
	char *end = NULL;
	long id = MK_END_MATCH;
	Mock_ModeArg(2, &word);
	if (word[0]) {
		errno = 0;
		id = strtol(word, &end, 10);
		if (errno || end == word || *end || id <= 0 || id > INT_MAX) { Com_Printf("qwl_mock: not a match \"%s\"\n", word); return; }
	}
	if (key_dest == key_console) Con_ToggleConsole_f();
	Watch_Mock(Mock_Has(2, "over"), Mock_Has(2, "clan"), Mock_Has(2, "clan") ? 0 : (int)id);
	if (Mock_Has(2, "next")) Watch_MockNext();
}

// Matchmaking paused, made up (`off`: no longer).
static void Mock_Paused(int unused)
{
	Match_MockPaused(!Mock_Has(2, "off"));
}

// The search's sound alone (PLAY's is barred while connected).
static void Mock_QueueSound(int unused)
{
	Sound_Play(QWL_SND_QUEUE);
}

static const struct {
	const char *name;
	void      (*run)(int arg);
	int         arg;    // its own: a queue state, a kind of result, the first of its words
	qbool       view;   // it puts a view on show: the sides in kits by its words (`clan`), else plain
} mock_cmds[] = {
	{ "idle", Mock_Idle, 0, true }, { "search", Mock_Queue, Q_SEARCHING, true }, { "found", Mock_Queue, Q_FOUND, true },
	{ "ready", Mock_Queue, Q_READY, true }, { "connecting", Mock_Queue, Q_CONNECTING, true }, { "lobby", Mock_Queue, Q_LOBBY, true },
	{ "draw", Mock_Draw, 0, true }, { "veto", Mock_Veto, 0, true }, { "ingame", Mock_Queue, Q_INGAME, true },
	{ "intro", Mock_Intro, 2, true },
	{ "score", Mock_After, AFTER_MAP, true }, { "end", Mock_EndRun, 1, true }, { "potg", Mock_EndRun, 0, true },
	{ "progress", Mock_Progress, 0, true }, { "victory", Mock_After, AFTER_VICTORY, true }, { "defeat", Mock_After, AFTER_DEFEAT, true },
	{ "forfeit", Mock_After, AFTER_FORFEIT, true }, { "calledoff", Mock_CalledOff, MK_OFF_INGAME, true },
	{ "watch", Mock_Watch, 0, false },
	{ "penalty", Mock_CalledOff, MK_OFF_PENALTY, true }, { "notice", Mock_CalledOff, MK_OFF_NOTICE, true },
	{ "capoffer", Mock_CapOffer, 0, true }, { "overlap", Mock_Overlap, 0, true },
	{ "servers", Mock_Servers, 0, false }, { "voice", Mock_Voice, 0, false }, { "queuesound", Mock_QueueSound, 0, false },
	{ "paused", Mock_Paused, 0, false },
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
	strlcat(s, "] [clan [black]] [seconds: a queue state that long from now] ", sizeof(s));
	strlcat(s, "(victory: [rankup] [quick] [placement | placed]; end, potg: [match] [defeat]; ", sizeof(s));
	strlcat(s, "potg: [lineup]; progress: [defeat] [0-3])\n", sizeof(s));
	Com_Printf("%s", s);
}

// qwl_mock <what> [mode] [clan [black]] (mock_cmds; clan: the sides two clans
// in made-up kits; black: the other clan all in black), qwl_intro [map]
// [mode] [shots] [hold] [clan] (qwl_mock intro's shortcut), qwl_abort (dev:
// out of the match wherever it's got to — off the server, the match called
// off, out of the queue).
qbool Match_Command(const char *name)
{
	const char *a = Cmd_Argc() > 1 ? Cmd_Argv(1) : "";
	int i;
	if (!strcmp(name, "qwl_intro") || !strcmp(name, "qwl_abort") || !strcmp(name, "qwl_mock")) {   // (the series' end's run over)
		End_Stop();
		After_EndStop();
	}
	if (!strcmp(name, "qwl_intro")) {
		mock_kits = Mock_Has(1, "clan");
		mock_black = Mock_Has(1, "black");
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
		if (mock_cmds[i].view) { mock_kits = Mock_Has(2, "clan"); mock_black = Mock_Has(2, "black"); }
		mock_cmds[i].run(mock_cmds[i].arg);
		return true;
	}
	Mock_Usage();
	return true;
}

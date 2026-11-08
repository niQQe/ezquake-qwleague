/*
QWLeague match — the mocks and the console's commands: every view of the
flow on show without a match (qwl_mock ...), the way into a game on its own
(qwl_intro), out of a match wherever it's got to (qwl_abort); and the
progression's made-up numbers (progress_mock). What they set, the match's
state keeps (qwl_match_state.c); the made-up map's result is
qwl_match_result.c's.
*/

#include "qwl_match_internal.h"

#define MK_DRAW_LEFT 3.5f   // `qwl_mock draw`: the lobby this long before its vote's out (its last seconds, then the draw)

static qbool mock_kits;   // qwl_mock ... clan: the mock's a clan match, its sides in made-up kits (Match_Side)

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
};

qbool MatchMock_Kits(void)
{
	return mock_kits;
}

void MatchMock_Persist(qwl_persist_t *p)
{
	PERSIST(p, mock_kits);
}

// ---------------------------------------------------------------------------
// the command's words

static const char *const mock_flags[] = { "clan", "shots", "hold" };   // the words that aren't a mode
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

// What comes after a map, made up: mid-series, the series' last, or straight
// to its end won or lost; [mode]'s (else the picked one's).
static void Mock_After(int kind)
{
	const char *other;
	int mode = Mock_ModeArg(2, &other);
	Result_Mock(mode >= 0 ? mode : Match_BaseOf(Match_Picked() & ~MATCH_UNRANKED), (qwl_after_mock_t)kind);
	After_Show(Result_Last(), kind == AFTER_VICTORY || kind == AFTER_DEFEAT || kind == AFTER_FORFEIT);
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
	{ "score", Mock_After, AFTER_MAP, true }, { "final", Mock_After, AFTER_FINAL, true },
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
	strlcat(s, "] [clan]\n", sizeof(s));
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

/*
QWLeague match — watching someone else's match on its QTV stream (ACTIVE
GAMES' and SCHEDULE's WATCH): what a spectator gets as its maps end, as
players do but neither side's: never VICTORY or DEFEAT, nothing of yours (no
rating, no rank, no requeue).

	a map over, the series on   over the game: its board, the map's winner
	                            named in its colours over it ("RED TAKES
	                            THE MAP"), then the series' score
	                            (Scoreboard_Draw, Series_Draw: the players'),
	                            then SWITCHING MAP over black till the stream
	                            has the next map, which is presented as the
	                            players' further maps are: its name born of
	                            a blast, the announcer saying it, which map
	                            of the series it is, the series' score
	                            (Intro_DrawWatched); then the game
	the series over             the players' end run (After_End, its result
	                            the watched one's): the sting over the game
	                            with the winner named ("RED WINS",
	                            Watch_Sting), its final board, its play of
	                            the game over its demo; then its match report
	                            (the screen's: After_WatchDone)

Its game up (connected, in it), the screen steps aside for it, once: the
menu it was asked from never left over the game.

Which match it is: the stream asked for (Match_Watch), found in the active
games' feed (QWL_API_ActiveGames: its session, sides, series). The map's
result: the stream's scoreboard as the map ends (each player's side by the
feed's roster): its intermission, or the series' last, its epilogue
(Match_Epilogue). Side 1 is the left on every view (the roster's
Side_Make dresses the sides from the feed: Watch_Game). The views move on
each frame (Watch_Think), drawn or not; a match of your own found ends them.
qwl_mock watch [over] [clan] [next] plays it made up over the screen: a
map's end (next: from its switch to the next map), or the series' sting and
its final board; `over <match>` plays a recorded series' end through, its
play of the game and its report too (the players' mock's way:
Result_MockReport).
*/

#include "qwl_match_internal.h"

#define WT_BOARD_SECS  4.5f    // a map over: the board this long, the series' score after it...
#define WT_NEXT_SECS   (WT_BOARD_SECS + 4.6f)   // ...the switch from here (as the players': AF_NEXT_SECS)...
#define WT_SWITCH_HOLD 0.4     // ...black at least this long (UI_Now), the next map presented from it once it's up...
#define WT_SWITCH_MAX  45.0    // ...not up in this (curtime): given up on (the stream as it is)...
#define WT_SWITCH_MOCK 2.5     // ...(the mock's next map: up after this)
#define WT_GROUND_DIM  0.62f   // the game under the board darkened this much
#define WT_STING_SECS  6.0f    // the mock's sting this long (the run's: EN_OVER_SECS)
#define WT_TAG_X       40      // SPECTATING over the game: this far in from the top left...
#define WT_TAG_Y       30
#define WT_IN_T        0.4f    // what arrives takes this
#define WT_MOCK_WAIT   8.0     // the mock's recorded series not in by this (curtime): made up instead...
#define WT_MOCK_PLAYERS 8      // ...a 4on4's players, side 1 the first half

static struct {
	char   qtv[96];        // the stream asked for ("" none): what qtvplay was given
	qbool  seen;           // ...its playback seen under way (gone after it: the watch is over)
	qbool  shown;          // ...its game reached, the screen asked to step aside (once: opened again after, it stays)
	qwl_live_t g;          // its game as the feed last had it
	qbool  have;           // ...found there...
	qbool  gone;           // ...since left it (the series over: no next map coming)
	int    taken;          // the map whose end's been taken (cl.servercount; 0 none)
	double at;             // a map's views up since (UI_Now; 0: none)...
	double switch_at;      // ...the switch to the next map begun (UI_Now; 0: not yet)...
	double switch_since;   // ...(curtime: its give-up's clock)
	double intro_at;       // ...the next map presented since (UI_Now; 0: not yet)
	qbool  ending;         // the series over: the players' end run has it (till it's through)
	qbool  mock;           // qwl_mock watch's: made up, over the screen...
	int    mock_report;    // ...a recorded series' end, its report still being fetched (0: none)...
	double mock_asked;     // ...since (curtime)
	qwl_result_t r;        // the map's result as shown
	int    applied;        // ...its own report last applied (its snapshot's gen; 0: none yet)
} wt;
TRANSIENT static qwl_lives_t wt_lives;    // the feed's copy (big: here, not on the stack)...
TRANSIENT static int wt_lives_gen = -1;   // ...its snapshot last scanned
TRANSIENT static qwl_matchrep_t wt_rep;   // the mock's recorded series'
TRANSIENT static qwl_matchrep_t wt_maprep;   // the map just ended's own (the board's stats)
TRANSIENT static float wt_heard = MATCH_CUE_NONE;   // the views' clock as last heard (MatchFx_Cue)
static void Watch_MockThink(void);

qbool Match_Watch(const char *qtv)
{
	if (Match_OnServer()) return false;   // (qtvplay would take you off your own match's server: a forfeit)
	memset(&wt, 0, sizeof(wt));
	strlcpy(wt.qtv, qtv, sizeof(wt.qtv));
	wt_lives_gen = -1;   // (the feed scanned again for it)
	Cbuf_AddText(va("qtvplay %s\n", wt.qtv));   // (the feed's, its host checked: safe in a command)
	return true;
}

static void Watch_Stop(void)
{
	memset(&wt, 0, sizeof(wt));
}

const qwl_live_t *Watch_Game(void)
{
	return (wt.at || wt.ending) && (wt.have || wt.mock) ? &wt.g : NULL;
}

// The game watched, from the feed (refreshed every few seconds; scanned once
// a snapshot): the one on the stream asked for; kept as last found once it's
// left the feed (the series over: it goes; noted, gone).
static void Watch_Find(void)
{
	int i;
	QWL_API_ActiveGames(&wt_lives);
	if (wt_lives.gen == wt_lives_gen) return;
	wt_lives_gen = wt_lives.gen;
	for (i = 0; i < wt_lives.count; i++) {
		if (strcmp(wt_lives.items[i].qtv, wt.qtv)) continue;
		wt.g = wt_lives.items[i];
		wt.have = true;
		wt.gone = false;
		return;
	}
	wt.gone = wt.have && wt_lives.state == QWL_LADDER_READY;
}

// A side's name as the views say it: the roster's for a match watched (a
// clan's, a ladder team's), else a duel's player's.
static void Watch_SideName(int team, const qwl_result_t *r, char *out, size_t n)
{
	const char *name = Match_WatchedSideName(&wt.g, team);
	const qwl_result_player_t *first = team == 1 ? &r->p[0] : &r->p[r->n_us];
	qbool any = team == 1 ? r->n_us > 0 : r->n > r->n_us;
	strlcpy(out, name[0] ? name : any ? first->name : "", n);
}

// Player slot i's side by the feed's roster (0: not on it).
static int Watch_FeedSide(int i)
{
	int j;
	for (j = 0; j < wt.g.player_count; j++)
		if (Match_SlotIs(i, wt.g.players[j].user_id, wt.g.players[j].username)) return wt.g.players[j].team == 2 ? 2 : 1;
	return 0;
}

// Each side's KTX team on the stream's server (ktx[0] side 1's; "" none
// seen): a player's on it the feed's roster names; nobody named, side 1's
// the first player's.
static void Watch_KtxTeams(char ktx[2][MAX_INFO_KEY])
{
	int i, side;
	ktx[0][0] = ktx[1][0] = '\0';
	for (i = 0; i < MAX_CLIENTS; i++) {
		player_info_t *pi = &cl.players[i];   // (not const: Info_ValueForKey takes it so)
		if (!pi->name[0] || pi->spectator || !(side = Watch_FeedSide(i)) || ktx[side - 1][0]) continue;
		strlcpy(ktx[side - 1], Info_ValueForKey(pi->userinfo, "team"), MAX_INFO_KEY);
	}
	for (i = 0; i < MAX_CLIENTS && !ktx[0][0] && !ktx[1][0]; i++) {
		player_info_t *pi = &cl.players[i];
		if (pi->name[0] && !pi->spectator) strlcpy(ktx[0], Info_ValueForKey(pi->userinfo, "team"), MAX_INFO_KEY);
	}
}

// Player slot i's side on the stream: by the feed's roster, else by
// their KTX team against each side's (one side's alone known: not its, the
// other).
static int Watch_PlayerSide(int i, char ktx[2][MAX_INFO_KEY])   // (not const: gcc, of an array of arrays)
{
	const char *team;
	int side = Watch_FeedSide(i);
	if (side) return side;
	team = Info_ValueForKey(cl.players[i].userinfo, "team");
	if (ktx[1][0] && !strcmp(team, ktx[1])) return 2;
	return ktx[0][0] && strcmp(team, ktx[0]) ? 2 : 1;
}

// Everyone on the stream's server with their side and frags, side 1 first.
static void Watch_Players(qwl_result_t *r)
{
	char ktx[2][MAX_INFO_KEY];
	int i, k, c;
	Watch_KtxTeams(ktx);
	for (k = 1; k <= 2; k++) {
		for (i = 0; i < MAX_CLIENTS && r->n < QWL_MM_PLAYERS; i++) {
			player_info_t *pi = &cl.players[i];
			qwl_result_player_t *p;
			if (!pi->name[0] || pi->spectator || Watch_PlayerSide(i, ktx) != k) continue;
			p = &r->p[r->n++];
			p->team = k;
			strlcpy(p->name, pi->name, sizeof(p->name));
			for (c = 0; c < RC_COUNT; c++) p->stat[c] = -1;   // not sent to the client
			p->stat[RC_FRAGS] = pi->frags;
			p->top = pi->topcolor;
			p->bottom = pi->bottomcolor;
		}
		if (k == 1) r->n_us = r->n;
	}
}

// Where the series stands around this map, the feed's: its place (the
// first of its maps by this name not won yet, else the last by it), the maps
// each side had before it, and its winner once the feed has it.
static void Watch_Series(qwl_result_t *r)
{
	int i, n = min(min(wt.g.map_count, QWL_FEED_MAPS), QWL_MM_SERIES), at = -1;
	r->maps = bound(1, wt.g.bestof, QWL_MM_SERIES);
	r->fixed = wt.g.fixed;
	for (i = 0; i < n; i++) {
		strlcpy(r->series_map[i], wt.g.maps[i], sizeof(r->series_map[i]));
		r->series_won[i] = wt.g.map_winner[i] == 1 || wt.g.map_winner[i] == 2 ? wt.g.map_winner[i] : 0;
	}
	for (i = 0; i < n && at < 0; i++) if (!strcmp(wt.g.maps[i], r->map) && !r->series_won[i]) at = i;
	for (i = n - 1; i >= 0 && at < 0; i--) if (!strcmp(wt.g.maps[i], r->map)) at = i;
	r->map_no = at >= 0 ? at + 1 : bound(1, wt.g.map_index + 1, r->maps);
	for (i = 0; i < r->map_no - 1 && i < n; i++) {
		if (r->series_won[i] == 1) r->won_us++;
		else if (r->series_won[i] == 2) r->won_them++;
	}
	r->winner = at >= 0 ? r->series_won[at] : 0;   // (none yet: the frags say)
}

// The map just ended on the stream: its result. In KTX's epilogue the series
// is over by it, whatever the feed's last word on the maps before it.
static void Watch_FromStream(void)
{
	qwl_result_t *r = &wt.r;
	memset(r, 0, sizeof(*r));
	r->qwlr = -1;
	Watch_Players(r);
	Result_SortSides(r);
	Watch_SideName(1, r, r->side[0], sizeof(r->side[0]));
	Watch_SideName(2, r, r->side[1], sizeof(r->side[1]));
	strlcpy(r->map, host_mapname.string, sizeof(r->map));
	strlcpy(r->mode, UI_Upper(wt.g.mode), sizeof(r->mode));
	Watch_Series(r);
	r->session = wt.g.id;
	r->real = r->watch = true;
	r->over = Match_Epilogue();
	wt.applied = 0;
}

// The map's views up: its own report onto the board once it's in (the stream
// gives frags alone; the feed names the map's recorded match once its stats
// land, a moment after its end).
static void Watch_MapStats(void)
{
	int at = wt.r.map_no - 1, id;
	if (!wt.at || wt.mock || at < 0 || at >= wt.g.map_count || at >= QWL_FEED_MAPS) return;
	if ((id = wt.g.map_match[at]) <= 0 || strcmp(wt.g.maps[at], wt.r.map)) return;
	QWL_API_MatchReport(id, &wt_maprep);
	if (wt_maprep.gen != wt.applied && wt_maprep.id == id && Result_ReportStats(&wt.r, &wt_maprep)) wt.applied = wt_maprep.gen;
}

// The series over: its result the players' run's, the run begun (the
// sting over the stream's game while it's there; its play of the game
// through the session's highlights).
static void Watch_End(qbool in_game)
{
	after_end_t how;
	memset(&how, 0, sizeof(how));
	how.session = wt.r.session;
	how.in_game = in_game;
	Result_Watched(&wt.r);
	After_End(&how);
	wt.at = 0;
	wt.ending = true;
}

// The next map up: the stream's (a new map, its game on), the mock's after a while.
static qbool Watch_NextUp(double now)
{
	if (wt.mock) return now - wt.switch_at >= WT_SWITCH_MOCK;
	return cl.servercount != wt.taken && cls.state == ca_active && !cl.intermission;
}

// The series on, its views moved on (drawn or not: the screen up over them):
// the switch to the next map begun WT_NEXT_SECS in, the next map presented
// once it's up and the switch is black, the views through after it. The
// switch given up on (the views gone, the stream as it is): the next map not
// up in WT_SWITCH_MAX, or the game gone from the feed (no next map coming).
static void Watch_Advance(void)
{
	double now = UI_Now();
	if (!wt.at) return;
	if (!wt.switch_at && now - wt.at >= WT_NEXT_SECS) {
		wt.switch_at = now;
		wt.switch_since = curtime;
	}
	if (wt.switch_at && !wt.intro_at && now - wt.switch_at > JOIN_BLACK_T + WT_SWITCH_HOLD && Watch_NextUp(now)) wt.intro_at = now;
	if (wt.intro_at) {
		if (now - wt.intro_at >= INTRO_MAP_SECS) wt.at = 0;
		return;
	}
	if (wt.switch_at && (curtime - wt.switch_since > WT_SWITCH_MAX || wt.gone)) wt.at = 0;
}

// A match of your own found, or on its way in: it's what's next (the
// views' sides would dress its own: Watch_Game). A mocked queue's isn't
// (as the end run's: After_EndThink).
static qbool Watch_Ousted(void)
{
	qwl_qstate_t q = Match_QueueState();
	return q >= Q_FOUND && q <= Q_LOBBY && !Match_Mocking();
}

// Each frame: the stream followed. Its playback under way, then gone (a map
// change keeps it: connected, not active yet): the watch is over (its end
// run, under way, goes on: it leaves the stream for its demo). A map's end
// (once a map: its intermission, or the series' last, its epilogue): its
// views, or the series over, the end run; the next map up: the views gone. A
// match of your own found: over. The epilogue, not the intermission after it,
// as the players': by then someone may have left the board, and frags that
// don't count be on it.
void Watch_Think(void)
{
	qbool on = cls.mvdplayback == QTV_PLAYBACK && cls.state != ca_disconnected;
	if (wt.ending) {
		if (!After_EndUp()) Watch_Stop();   // (through: its report's the screen's)
		return;
	}
	if ((wt.qtv[0] || wt.mock) && Watch_Ousted()) { Watch_Stop(); return; }
	if (wt.mock) { Watch_MockThink(); return; }
	if (!wt.qtv[0]) return;
	if (on) wt.seen = true;
	else if (wt.seen) { Watch_Stop(); return; }
	if (!on) return;
	if (!wt.shown && cls.state == ca_active) {   // in its game: the game, not the screen it was asked from
		wt.shown = true;
		Match_Want(MATCH_WANT_GAME);
	}
	Watch_Find();
	Watch_Advance();
	Watch_MapStats();
	if (cls.state != ca_active || !(cl.intermission || Match_Epilogue()) || wt.taken == cl.servercount || !wt.have) return;
	wt.taken = cl.servercount;
	Watch_FromStream();
	if (!Result_SeriesOn(&wt.r)) { Watch_End(true); return; }
	wt.at = UI_Now();
	wt.switch_at = wt.intro_at = 0;
}

// SPECTATING at the top left.
static void Watch_Tag(float e)
{
	qwl_text_t t = TLabel(12, COL_FG_2);
	float o = PushAlpha(e);
	t.track = 0.35f;
	UI_TextAt(WT_TAG_X, WT_TAG_Y, t, "SPECTATING  -  QTV");
	PopAlpha(o);
}

// The series on, t seconds in: its board over the game, darkened (the map's
// winner named over it), then its score on the match's ground; over the
// screen (the mock's), the map's shot under it.
static void Watch_MapViews(float t, qbool screen)
{
	float bo = 1 - Clamp01((t - WT_BOARD_SECS) / WT_IN_T), e = ArriveIn(t, 0, WT_IN_T);
	if (screen) MatchFx_MapGround(wt.r.map, 1, e, WT_GROUND_DIM * e);
	else UI_Fill(Rect(0, 0, CW, CH), QWL_RGB(HEX_BLACK, (int)(255 * WT_GROUND_DIM * e)));
	Draw_MatchBackdrop(1 - bo);
	if (bo > 0) {
		float o = PushAlpha(bo);
		Scoreboard_Draw(&wt.r, t);
		PopAlpha(o);
	}
	if (t >= WT_BOARD_SECS) Series_Draw(&wt.r, t - WT_BOARD_SECS);
	Watch_Tag(e);
}

// The series' maps each side took, this one's counted.
static void Watch_Score(int *us, int *them)
{
	int w = Result_MapWinner(&wt.r);
	*us = wt.r.won_us + (w == 1);
	*them = wt.r.won_them + (w == 2);
}

void Watch_Sting(float t)
{
	int us, them, side;
	const char *word, *name;
	Watch_Score(&us, &them);
	side = us > them ? 1 : them > us ? 2 : 0;
	name = side ? QwPlain(wt.r.side[side - 1]) : "";
	word = side ? va("%s WINS", name) : va("DRAW  %d - %d", us, them);   // (the sting: its name as written, in white; WINS the win's green)
	Victory_OverlayNamed(word, side ? (int)strlen(name) : 0, side ? COL_WIN : COL_FG, side ? QWL_SND_VICTORY : QWL_SND_STING_BASS, t);
	Watch_Tag(ArriveIn(t, 0, WT_IN_T));
}

qbool Watch_OverlayUp(void)
{
	return wt.at && !wt.mock;
}

// The series on, its views as they stand (Watch_Advance moves them on), over
// the game (screen: over the screen, the mock's): the board and the series'
// score, then the switch's SWITCHING MAP over black, with ENTERING GAME's
// sound (as the players'), then the next map presented from it (the stream's
// map; the mock's next).
static void Watch_Between(qbool screen)
{
	double now = UI_Now();
	float t = (float)(now - wt.at), ts = wt.switch_at ? (float)(now - wt.switch_at) : -1;
	MatchFx_Cue(MatchFx_Heard(wt_heard, t), t, WT_NEXT_SECS, QWL_SND_ENTER);
	wt_heard = t;
	if (wt.intro_at) {
		const char *next = wt.mock ? wt.r.series_map[min(wt.r.map_no, QWL_MM_SERIES - 1)] : host_mapname.string;
		Intro_DrawWatched((float)(now - wt.intro_at), &wt.r, next);
		return;
	}
	if (ts < JOIN_BLACK_T) Watch_MapViews(t, screen);   // (once the switch is black, they're gone)
	if (ts >= 0) Join_Draw(ts, "SWITCHING MAP", NULL);
}

void Watch_Overlay(void)
{
	if (Watch_OverlayUp()) Watch_Between(false);
}

qbool Watch_Draw(void)
{
	float t;
	if (!wt.at || !wt.mock) return false;
	t = (float)(UI_Now() - wt.at);
	if (Result_SeriesOn(&wt.r)) Watch_Between(true);
	else {
		MatchFx_MapGround(wt.r.map, 1, 1, WT_GROUND_DIM);
		Watch_Sting(t);
	}
	return true;
}

qbool Watch_Key(int key)
{
	if (!wt.at || !wt.mock || key == K_MOUSE1 || key == K_MOUSE2) return false;
	if (key == K_ESCAPE || key == K_ENTER || key == K_SPACE) {
		Watch_Stop();
		Sound_Play(QWL_SND_BACK);
	}
	return true;
}

// ---------------------------------------------------------------------------
// qwl_mock watch [over] [clan] [next]

// The made-up game as the feed would have it, what the views read of it:
// a team game (eight players), two clans in their kits (clans).
static void Watch_MockGame(qbool clans)
{
	qwl_live_t *g = &wt.g;
	g->player_count = WT_MOCK_PLAYERS;
	g->clans = clans;
	strlcpy(g->clan[0].name, "Black Book", sizeof(g->clan[0].name));   // (qwl_mock's clans, kits and all: RECENT's)
	strlcpy(g->clan[1].name, "Slackers", sizeof(g->clan[1].name));
	g->clan[0].topcolor = 4;
	g->clan[0].bottomcolor = 12;
	g->clan[1].topcolor = 13;
	g->clan[1].bottomcolor = 3;
}

// The mock's recorded series, once its report's in: its result (side 1 its
// winner), its sting on from there. Not in by WT_MOCK_WAIT: made up instead,
// over (a recorded one's words: `over`, never `clan`).
static void Watch_MockReport(void)
{
	qbool ready;
	QWL_API_MatchReport(wt.mock_report, &wt_rep);
	ready = wt_rep.state == QWL_LADDER_READY && wt_rep.id == wt.mock_report;
	if (!ready && wt_rep.state != QWL_LADDER_FAILED && curtime - wt.mock_asked < WT_MOCK_WAIT) return;
	if (!ready) {
		Com_Printf("qwl_mock: no report for match %d here: a made-up series, no play of the game\n", wt.mock_report);
		Watch_Mock(true, false, 0);
		return;
	}
	Result_MockReport(&wt_rep, true);
	wt.r = *Result_Last();
	wt.r.p[0].me = false;   // (nobody's: a spectator's)
	wt.r.watch = true;
	wt.g.player_count = wt.r.n;   // (a team game or a duel, as the views tell them)
	wt.mock_report = 0;
	wt.at = UI_Now();
}

// qwl_mock watch's, each frame: its recorded series' report awaited; the
// series on, its views moved on (through: gone); over, its sting played,
// then on to the players' end run (its final board: the run's, over the
// screen).
static void Watch_MockThink(void)
{
	if (wt.mock_report) { Watch_MockReport(); return; }
	if (!wt.at) return;
	if (!Result_SeriesOn(&wt.r)) {
		if (UI_Now() - wt.at >= WT_STING_SECS) Watch_End(false);
		return;
	}
	Watch_Advance();
	if (!wt.at) Watch_Stop();   // (through)
}

// The made-up series: a 4on4 best of 3, Player 1-8 (side 1 the first four);
// its first map (dm3) side 1's, by its frags; over, its second (e1m2) too.
void Watch_Mock(qbool over, qbool clans, int report)
{
	static const int dm3[WT_MOCK_PLAYERS] = { 61, 55, 50, 46, 41, 40, 35, 32 };   // (212 to 148)
	static const int e1m2[WT_MOCK_PLAYERS] = { 58, 51, 44, 39, 47, 40, 33, 28 };  // (192 to 148)
	qwl_result_t *r = &wt.r;
	int i, c;
	memset(&wt, 0, sizeof(wt));
	wt.mock = true;
	Match_Want(MATCH_WANT_SCREEN);
	if (over && report > 0) {   // a recorded one: its report fetched first (Watch_MockThink)
		wt.mock_report = report;
		wt.mock_asked = curtime;
		return;
	}
	Watch_MockGame(clans);
	for (i = 0; i < WT_MOCK_PLAYERS; i++) {   // (Player N: made-up names)
		qwl_result_player_t *p = &r->p[r->n++];
		p->team = i < WT_MOCK_PLAYERS / 2 ? 1 : 2;
		snprintf(p->name, sizeof(p->name), "Player %d", i + 1);
		for (c = 0; c < RC_COUNT; c++) p->stat[c] = -1;
		p->stat[RC_FRAGS] = over ? e1m2[i] : dm3[i];
		p->top = p->bottom = -1;
	}
	r->n_us = WT_MOCK_PLAYERS / 2;
	r->qwlr = -1;
	Watch_SideName(1, r, r->side[0], sizeof(r->side[0]));
	Watch_SideName(2, r, r->side[1], sizeof(r->side[1]));
	strlcpy(r->map, over ? "e1m2" : "dm3", sizeof(r->map));
	strlcpy(r->mode, "4ON4 LADDER", sizeof(r->mode));
	r->maps = 3;
	r->map_no = over ? 2 : 1;
	r->won_us = over ? 1 : 0;
	strlcpy(r->series_map[0], "dm3", sizeof(r->series_map[0]));
	strlcpy(r->series_map[1], "e1m2", sizeof(r->series_map[1]));
	r->series_won[0] = over ? 1 : 0;
	r->watch = true;
	wt.at = UI_Now();
}

void Watch_MockNext(void)
{
	if (wt.mock && wt.at && Result_SeriesOn(&wt.r)) wt.at = UI_Now() - WT_NEXT_SECS + WT_IN_T;   // (just short of the switch)
}

void Watch_Persist(qwl_persist_t *p)
{
	PERSIST(p, wt);
}

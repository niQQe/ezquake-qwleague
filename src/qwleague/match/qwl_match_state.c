/*
QWLeague match — the match's state: where you stand in the queue and the
match it finds, from the server (QWL_API_Matchmaking: the queue polled as the
website does) when you have a session, else the mock's (qwl_mock, paced
here). Searching in one or more queues; a match found (its ready check) until
you're ready, then waiting on the others; ENTERING LOBBY, the lobby's vote and
its draw; its server joined with the match's token once the draw's been
shown; in the game, its warmup, countdown and live minutes as KTX has them;
off its server, KTX's clock on you to come back; a map ended, its result (the
server's word on the series, where it has it) and what follows it
(qwl_match_after.c's views); over, idle.

Every frame (Match_Think, from the screen's frame), whatever page is up. It
asks the screen to come up or go (qwl_match_want_t) and never draws. PLAY
shows it and presses its buttons; the shell's box under the PLAY tab and the
flow's views read it.
*/

#include "qwl_match_internal.h"

#define MS_QUEUES        16       // queues you can be in at once
#define MS_WAIT_SECS     300.0    // off its server before its game started: KTX's k_match_join_deadline (the agent's 300; a per-map budget it doesn't renew)
#define MS_FORFEIT_SECS  90.0     // ...after: KTX's k_match_forfeit_deadline (its default; the agent sets none)
#define MS_LATE_DRAW     120.0f   // the draw come in with no vote seen here (the client restarted): its reveal this long gone, straight on to joining
#define MS_JOIN_MAX      30.0     // ...and joined this long after the draw at the latest (curtime: shown or not)...
#define MS_JOIN_RETRY    10.0     // ...again every this long while it isn't (refused, or dropped before the game)
#define MS_MOCK_SEARCH   8.0      // (mock) searching this long...
#define MS_MOCK_READY    30.0     // ...the ready window...
#define MS_MOCK_OPP_WAIT 2.5      // ...the others readying up after you...
#define MS_CONNECT_HOLD  1.4      // ...entering the lobby: ENTERING LOBBY held this long (the server's too)...
#define MS_MOCK_LOBBY    (LOBBY_VOTE_AT + LOBBY_VOTE_SECS + LOBBY_PICKED_SECS)   // ...the lobby: its vote, the maps drawn
#define MS_MOCK_DRAW     3.5      // `qwl_mock draw`: the lobby this long before its vote's out (its last seconds, then the draw)
#define MS_MOCK_READY_EACH 1.2    // (mock) the others readying up one every this long
#define MS_INTRO_SETTLE  2.0      // qwl_intro from the command line: run once the screen's been up this long
#define MS_MOCK_KIT_US   12       // qwl_mock ... clan: your clan's shirt and pants (QW colours: yellow over green)...
#define MS_MOCK_PANTS_US 3
#define MS_MOCK_KIT_THEM 8        // ...theirs (purple over white): neither red nor blue
#define MS_MOCK_PANTS_THEM 0
#define MS_KIT_RED       4        // a ladder team's kit in the game (KTX: team 1 "red", team 2 "blue")
#define MS_KIT_BLUE      13
#define MS_INTRO_HOLD    (INTRO_OUT_AT - 0.01f)   // qwl_mock intro hold: its clock held here, all of it in, till a key lets it go

static int          picked;                 // the queue PLAY has picked (Match_Pick): a search from nothing starts there
static int          q_list[MS_QUEUES];      // the queues you're in (while qstate isn't idle): several solo ones,
static int          q_n;                    // or several premade-team ones, never the two kinds together
static qwl_qstate_t qstate = Q_IDLE;
static double       qstamp;                 // when the current queue state began (curtime: what it waits on)...
static double       qstamp_ui;              // ...(UI_Now: what's drawn from it)
static double       found_at;               // (mock) when the match was found: its ready window runs from here
static qbool        lobby_held;             // `qwl_mock lobby`: the lobby stays up till the next qwl_mock
static qbool        mocking;                // a qwl_mock state on show (till `qwl_mock idle`): the queue is the mock's, not the server's
static int          mock_id;                // (mock) its match: a new one, new faces (Match_Id)
static double       drawn_at;               // the series' maps came in (UI_Now; 0: not yet): the lobby's reveal runs from here...
static double       drawn_real;             // ...(curtime: what the join waits on at the latest)...
static qbool        saw_vote;               // ...the vote seen here (else the reveal's news to no one: skipped)
static int          seen_session;           // the server's match last seen (another: its draw and vote are to come)
static int          joined_for;             // the match whose server's been joined (from the lobby; in the game, the box's REJOIN)...
static double       joined_real;            // ...when last (curtime: tried again while it isn't)
static int          token_for;              // the match whose token is in your userinfo (taken out once it's over)...
static char         spectator_was[8];       // ...and your own `spectator`, put back with it
static int          ingame_session;         // the match whose server you've been in (the screen left for it once)...
static double       ingame_at;              // ...since when (UI_Now: the way into the game runs from here)...
static double       left_at;                // ...when you last left its server (curtime; 0: you're on it)...
static qbool        left_before_start;      // ...and whether its game hadn't started yet then (KTX's waiting budget, not the forfeit)...
static qwl_ktx_t    ingame_seen;            // ...its game as last seen from on its server...
static int          intro_done_for;         // ...the match the way into it has been shown for (the screen left once)
static double       intro_preview_at;       // qwl_intro: the way into a game, on its own (dev), since when (UI_Now; 0: none)...
static qbool        intro_pending;          // ...asked for before the screen was up: from its first frames
static int          intro_shots = -1;       // ...the screenshots taken through it (-1: none wanted)...
static int          intro_mode = -1;        // ...as a match of this mode (qwl_modes; -1: the picked one)...
static qbool        intro_over_game;        // ...asked for in a game: the screen up over it for the way in, the game back after, a real match's way
static qbool        mock_kits;              // qwl_mock ... clan: the mock's a clan match, its sides in kits (MS_MOCK_KIT_*)
static qbool        intro_hold;             // ...held once it's all in (its light still breathing) till a key lets it go
static qwl_mm_t     mm_played;              // the match last played in, as it last stood (its last map's result comes as it ends)
static qwl_result_t result;                 // the last map's result (after.c's views draw it)...
static char         result_map[MAX_QPATH];  // ...the map it's for (once a map)
static qwl_match_want_t want;               // what the screen's been asked to do, on the next frame
static qwl_mm_t     mm;                     // the server's queue and match (QWL_API_Matchmaking), this frame (kept over a reload: the frame after it draws before the next fetch)
TRANSIENT static qwl_qstats_t qstats;       // who's searching, each queue (QWL_API_QueueStats)

static void Queue_Set(qwl_qstate_t s)
{
	if (s == qstate) return;
	qstate = s;
	qstamp = curtime;
	qstamp_ui = UI_Now();
}

static qbool Queue_Live(void)
{
	return !mocking && QWL_API_HasSession();
}

// What the screen should do this frame: the highest asked for
// (qwl_match_want_t's order: a match found outranks the rest).
static void Want(qwl_match_want_t w)
{
	if (w > want) want = w;
}

// A queue code (qwl_modes) for a server mode id ("2on2"), -1 for none.
static int Queue_Code(const char *id)
{
	int i;
	for (i = 0; i < QWL_MODES; i++) if (!qwl_modes[i].arranged && !strcmp(qwl_modes[i].id, id)) return i;
	return -1;
}

// Whether the client is on the match's server (not some other one it was on before).
static qbool Queue_OnServer(const qwl_mm_t *m)
{
	return cls.state >= ca_connected && m->server[0] && !strcmp(cls.servername, m->server);
}

// The game on your match's server as KTX has it (none: not on it).
static qwl_ktx_t Game_Ktx(void)
{
	const char *st;
	if (qstate != Q_INGAME || !Queue_OnServer(&mm) || cls.state != ca_active) return KTX_NONE;
	st = Info_ValueForKey(cl.serverinfo, "status");
	if (!strcmp(st, "Countdown")) return KTX_COUNTDOWN;
	if (strstr(st, "min left")) return KTX_LIVE;
	return KTX_WARMUP;   // Standby, Forcestart, or nothing yet
}

// ---------------------------------------------------------------------------
// its server

// Join the match's server: this match's token in the userinfo KTX checks
// (its CanConnect), as a player. Both come from the API: only what a token
// and an address can be made of goes into the command. Your own `spectator`
// is kept, to put back once the match is over (Server_Forget).
static void Server_Join(void)
{
	const char *c;
	if (!mm.token[0] || !mm.server[0]) return;
	for (c = mm.token; *c; c++) if (!isalnum((unsigned char)*c) && *c != '-' && *c != '_') return;
	for (c = mm.server; *c; c++) if (!isalnum((unsigned char)*c) && *c != '.' && *c != ':' && *c != '-') return;
	if (!token_for) strlcpy(spectator_was, Cvar_String("spectator"), sizeof(spectator_was));
	token_for = mm.session_id;
	joined_for = mm.session_id;
	joined_real = curtime;
	Cbuf_AddText(va("setinfo qwleague_token \"%s\"; spectator 0; connect %s\n", mm.token, mm.server));
}

// The match over (or the session gone) and its server left: its token out
// of your userinfo (no other server is sent it), your `spectator` as it was.
// Every frame.
static void Server_Forget(void)
{
	const char *c;
	if (!token_for || Queue_OnServer(&mm_played) || (Queue_Live() && mm.phase == QWL_MM_MATCH && mm.session_id == token_for)) return;
	for (c = spectator_was; *c; c++) if (!isalnum((unsigned char)*c)) { spectator_was[0] = '\0'; break; }   // (only what a setting can be)
	Cbuf_AddText(va("setinfo qwleague_token \"\"; spectator \"%s\"\n", spectator_was));
	token_for = 0;
}

// Once the draw's been shown (the lobby's reveal, then a moment of ENTERING
// GAME) and the server's up: in, with the match's token. The vote not seen
// here (the client back after it): at once. The reveal not drawn (the screen
// down, minimized): MS_JOIN_MAX after the draw at the latest, on the engine's
// clock. Not in the game yet and not connected (refused, dropped): again,
// every MS_JOIN_RETRY.
static void Server_JoinWhenDrawn(void)
{
	float reveal = Lobby_JoinAt();
	if (mm.status != QWL_SS_ACTIVE || !mm.server[0] || !mm.token[0] || !drawn_at) return;
	if (joined_for == mm.session_id) {
		if (cls.state == ca_disconnected && curtime - joined_real > MS_JOIN_RETRY) Server_Join();
		return;
	}
	if (saw_vote && !(reveal > 0 && UI_Now() - drawn_at >= reveal) && curtime - drawn_real < MS_JOIN_MAX) return;
	Server_Join();
}

// A player of the session's by their name in the game (NULL: not on it, a bot).
static const qwl_mm_player_t *Session_Player(const qwl_mm_t *mt, const char *name)
{
	int j;
	for (j = 0; j < mt->n_players; j++) if (!strcasecmp(mt->players[j].name, name)) return &mt->players[j];
	return NULL;
}

// Your team's name on the server (KTX's), into out.
static void My_KtxTeam(char *out, size_t n)
{
	strlcpy(out, Info_ValueForKey(cl.players[cl.playernum].userinfo, "team"), n);   // (a copy: Info_ValueForKey hands back a few rotating buffers)
}

// Whether player slot i on the server is on your side: the session's roster
// says (its team against yours); someone not on it (a bot) by KTX's team, in a
// team game only — a duel's sides aren't teams, a clanmate opposite you may
// wear your team's name.
static qbool Side_Ours(const qwl_mm_t *mt, int i, const char *my_team)
{
	player_info_t *pi = &cl.players[i];   // (Info_ValueForKey takes no const)
	const qwl_mm_player_t *sp;
	if (i == cl.playernum) return true;
	if ((sp = Session_Player(mt, pi->name))) return sp->team == mt->my_team;
	return atoi(Info_ValueForKey(cl.serverinfo, "teamplay")) != 0 && my_team[0] && !strcmp(Info_ValueForKey(pi->userinfo, "team"), my_team);
}

// ---------------------------------------------------------------------------
// a map's result

int Result_Frags(const qwl_result_t *r, int team)
{
	int i, n = 0;
	for (i = 0; i < r->n; i++) if (r->p[i].team == team) n += max(0, r->p[i].stat[RC_FRAGS]);
	return n;
}

// The map's winner: the server's word where it has it (r->winner), else the frags.
int Result_MapWinner(const qwl_result_t *r)
{
	int a = Result_Frags(r, 1), b = Result_Frags(r, 2);
	return r->winner ? r->winner : a > b ? 1 : b > a ? 2 : 0;
}

qbool Result_SeriesOn(const qwl_result_t *r)
{
	int w = Result_MapWinner(r), clinch = r->maps / 2 + 1;
	if (r->over) return false;
	return !(r->map_no >= r->maps || r->won_us + (w == 1) >= clinch || r->won_them + (w == 2) >= clinch);
}

qbool Result_SeriesWon(const qwl_result_t *r)
{
	int w = Result_MapWinner(r);
	return r->won_us + (w == 1) > r->won_them + (w == 2);
}

static int Result_ByFrags(const void *a, const void *b)
{
	return ((const qwl_result_player_t *)b)->stat[RC_FRAGS] - ((const qwl_result_player_t *)a)->stat[RC_FRAGS];
}

// Each side's players by frags (yours first, then theirs, as they stand).
static void Result_Sort(qwl_result_t *r)
{
	qsort(r->p, r->n_us, sizeof(r->p[0]), Result_ByFrags);
	qsort(r->p + r->n_us, r->n - r->n_us, sizeof(r->p[0]), Result_ByFrags);
}

// The series as the server has it around this map: where it is in it, the
// maps each side had won before it (the series' maps played before it), and
// this one's winner once the server has it. Our side is the session's my_team.
static void Result_Series(qwl_result_t *r, const qwl_mm_t *mt)
{
	int i, at = -1;
	r->maps = max(1, mt->n_series);
	for (i = 0; i < mt->n_series; i++) if (!strcmp(mt->series[i].map, r->map)) at = i;
	r->map_no = at >= 0 ? at + 1 : 1;
	r->won_us = r->won_them = r->winner = 0;
	for (i = 0; i < mt->n_series; i++) {
		int w = mt->series[i].winner;
		if (!w) continue;
		w = w == mt->my_team ? 1 : 2;
		if (i == at) r->winner = w;
		else if (at < 0 || i < at) { if (w == 1) r->won_us++; else r->won_them++; }
	}
}

// A map of your match just ended (its server's intermission): its result
// from the game — everyone on the server (bots too) with their side and
// frags, the roster's portraits for those it has; the stats the client isn't
// sent (KTX posts them to the brain) left out for now — and where the series
// stands, the server's (Result_Series). Once a map: false when it's had its
// result already.
static qbool Result_FromGame(const qwl_mm_t *mt)
{
	qwl_result_t *r = &result;
	char my_team[MAX_INFO_KEY];
	int i, k, c;
	if (!strcmp(result_map, host_mapname.string) && r->session == mt->session_id) return false;
	strlcpy(result_map, host_mapname.string, sizeof(result_map));
	memset(r, 0, sizeof(*r));
	My_KtxTeam(my_team, sizeof(my_team));
	for (k = 0; k < 2; k++) {   // yours, then theirs
		for (i = 0; i < MAX_CLIENTS && r->n < MATCH_PLAYERS; i++) {
			player_info_t *pi = &cl.players[i];
			qbool ours = Side_Ours(mt, i, my_team);
			const qwl_mm_player_t *sp;
			qwl_result_player_t *p;
			if (!pi->name[0] || pi->spectator || ours != (k == 0)) continue;
			p = &r->p[r->n++];
			p->team = ours ? 1 : 2;
			p->me = i == cl.playernum;
			strlcpy(p->name, pi->name, sizeof(p->name));
			if ((sp = Session_Player(mt, pi->name))) strlcpy(p->avatar, sp->avatar, sizeof(p->avatar));
			for (c = 0; c < RC_COUNT; c++) p->stat[c] = -1;   // not sent to the client
			p->stat[RC_FRAGS] = pi->frags;
		}
		if (k == 0) r->n_us = r->n;
	}
	Result_Sort(r);
	for (k = 0; k < 2; k++) {   // each side's name: a team's (its players' team), a player's own (1on1)
		const qwl_result_player_t *p = k == 0 ? &r->p[0] : &r->p[r->n_us];
		if (k == 0 ? !r->n_us : r->n == r->n_us) continue;
		if (max(r->n_us, r->n - r->n_us) > 1) {
			for (i = 0; i < MAX_CLIENTS; i++) if (!strcmp(cl.players[i].name, p->name)) strlcpy(r->side[k], Info_ValueForKey(cl.players[i].userinfo, "team"), sizeof(r->side[k]));
		}
		if (!r->side[k][0]) strlcpy(r->side[k], p->name, sizeof(r->side[k]));
	}
	strlcpy(r->map, host_mapname.string, sizeof(r->map));
	strlcpy(r->mode, Match_ModeName(Queue_Code(mt->mode)), sizeof(r->mode));   // (the session's: the queue's gone by the last map)
	Result_Series(r, mt);
	r->session = mt->session_id;
	r->real = true;
	r->over = mt->status >= QWL_SS_FINISHED;
	return true;
}

// The session moved on (a later fetch: the server's word on this map's
// winner, or the series over — KTX reports it as the last map ends): the
// result as it now stands, the views told. Called off with no result: gone.
static void Result_Refresh(const qwl_mm_t *mt)
{
	qwl_result_t was = result;
	if (!After_Up() || !result.real || result.session != mt->session_id) return;
	if (mt->status == QWL_SS_ABORTED) { After_Close(); return; }
	Result_Series(&result, mt);
	result.over = result.over || mt->status >= QWL_SS_FINISHED;
	if (result.over != was.over || result.winner != was.winner || result.won_us != was.won_us || result.won_them != was.won_them)
		After_Update(&result);
}

// The mock's map: the mode's sides — the lobby's faces (Match_RosterMock),
// you among yours — made-up stats a player of that kind could have, a map of
// the mode's pool; each side by frags. A map mid-series (1 or 2 of 3: on 2,
// the one before won by this one's loser), or the last (3 of 3, 1-1 before
// it: yours taking it, or for a defeat theirs).
static void Result_Mock(int mode, qwl_after_mock_t kind)
{
	qwl_result_t *r = &result;
	int side = max(1, qwl_modes[mode].team_size), i, k;
	const qwl_roster_t *ro = Match_RosterMock(2 * side);
	unsigned seed = (unsigned)(curtime * 1000);
	static const char *maps[] = { "dm2", "dm3", "e1m2", "aerowalk", "ztndm3", "schloss" };
	memset(r, 0, sizeof(*r));
	r->n = ro->n;
	r->n_us = ro->n_us;
	for (i = 0; i < r->n; i++) {
		qwl_result_player_t *p = &r->p[i];
		qbool beaten = kind == AFTER_DEFEAT ? i < r->n_us : kind != AFTER_MAP && i >= r->n_us;   // (the last: the side that loses it a little weaker)
		float skill = 0.5f + Hash01((int)seed + i * 7) * (beaten ? 0.6f : 1.0f);
		p->team = i < r->n_us ? 1 : 2;
		p->me = ro->p[i].me;
		strlcpy(p->name, ro->p[i].name, sizeof(p->name));
		strlcpy(p->avatar, ro->p[i].avatar, sizeof(p->avatar));
		p->stat[RC_FRAGS] = (int)(skill * (side == 1 ? 30 : 22));
		p->stat[RC_DEATHS] = (int)((1.6f - min(skill, 1.5f)) * (side == 1 ? 24 : 18));
		p->stat[RC_DMG] = p->stat[RC_FRAGS] * 120 + (int)(1500 * Hash01((int)seed + i * 13));
		p->stat[RC_EWEP] = (int)(p->stat[RC_DMG] * (0.1f + 0.25f * Hash01((int)seed + i * 17)));
		for (k = RC_RA; k <= RC_MH; k++) p->stat[k] = (int)(skill * 6 * Hash01((int)seed + i * 19 + k));
		for (k = RC_QUAD; k <= RC_RING; k++) p->stat[k] = (int)(skill * 2.4f * Hash01((int)seed + i * 23 + k));
	}
	if (kind == AFTER_DEFEAT && r->n > r->n_us && Result_Frags(r, 2) <= Result_Frags(r, 1)) r->p[r->n_us].stat[RC_FRAGS] += Result_Frags(r, 1) - Result_Frags(r, 2) + 1;   // (theirs sure to take it)
	else if (kind != AFTER_MAP && kind != AFTER_DEFEAT && r->n_us && Result_Frags(r, 1) <= Result_Frags(r, 2)) r->p[0].stat[RC_FRAGS] += Result_Frags(r, 2) - Result_Frags(r, 1) + 1;   // (yours sure to take it)
	Result_Sort(r);
	strlcpy(r->map, maps[seed % (sizeof(maps) / sizeof(maps[0]))], sizeof(r->map));
	strlcpy(r->side[0], side == 1 && r->n_us ? r->p[0].name : "Clan 1", sizeof(r->side[0]));
	strlcpy(r->side[1], side == 1 && r->n > r->n_us ? r->p[r->n_us].name : "Clan 2", sizeof(r->side[1]));
	strlcpy(r->mode, Match_ModeName(mode), sizeof(r->mode));
	r->maps = MATCH_BEST_OF;
	if (kind == AFTER_MAP) {
		r->map_no = 1 + (int)(seed % 2);
		r->won_us = r->map_no == 2 && Result_Frags(r, 1) <= Result_Frags(r, 2);
	}
	else {
		r->map_no = MATCH_BEST_OF;
		r->won_us = 1;
	}
	r->won_them = r->map_no - 1 - r->won_us;
	result_map[0] = '\0';
}

// The views after a map are done with (after.c): mid-series, back to the game.
void Match_AfterDone(qbool to_game)
{
	if (to_game && result.real) Want(MATCH_WANT_GAME);
}

// Whether the map after `played` is up (the switch's black can go).
qbool Match_NextMapUp(const char *played)
{
	return cls.state == ca_active && strcmp(host_mapname.string, played);
}

// ---------------------------------------------------------------------------
// the queue and the match

// The draw come in (the series' maps): the lobby's reveal runs from now —
// or, the vote not seen here, is long gone (straight on to joining).
static void Queue_Drawn(void)
{
	if (drawn_at || !mm.n_series) return;
	drawn_at = UI_Now() - (saw_vote ? 0 : MS_LATE_DRAW);
	drawn_real = curtime;
}

// The queue from the server's: searching in its modes; a match found
// (ready check) until you're ready, then waiting on the others; the vote on,
// a moment of ENTERING LOBBY then the lobby, its server joined once the
// draw's been shown; on its server, in the match — the screen gone for the
// game the first time, back to the match from then on (rejoined if you left
// it); a map ended, its result; over, idle.
static void Queue_FromServer(void)
{
	int i, me_ready = 0, code;
	QWL_API_Matchmaking(&mm);
	if (mm.phase == QWL_MM_MATCH && ingame_session && mm.session_id == ingame_session) {
		if (mm_played.gen != mm.gen) mm_played = mm;
		Result_Refresh(&mm);
	}
	else if (ingame_session && mm.session_id == ingame_session && mm.status >= QWL_SS_FINISHED) Result_Refresh(&mm);   // its session over: the series' end
	// a map of it ended (its server's intermission): its result, the screen up for it — the
	// last map's too, though the session's over by then (KTX reports the series as it ends)
	if (ingame_session && mm_played.session_id == ingame_session && cl.intermission && cls.state == ca_active
	    && Queue_OnServer(&mm_played) && Result_FromGame(&mm_played)) {
		After_Show(&result, false);
		Want(MATCH_WANT_SCREEN);
	}
	if (mm.phase == QWL_MM_OFF) { q_n = 0; Queue_Set(Q_IDLE); return; }
	if (mm.phase == QWL_MM_QUEUED) {
		for (q_n = i = 0; i < mm.n_modes && q_n < MS_QUEUES; i++) if ((code = Queue_Code(mm.modes[i])) >= 0) q_list[q_n++] = code;
		Queue_Set(Q_SEARCHING);
		return;
	}
	if ((code = Queue_Code(mm.mode)) >= 0) { q_list[0] = code; q_n = 1; }
	if (mm.session_id != seen_session) { seen_session = mm.session_id; drawn_at = 0; saw_vote = false; }   // a match not seen before: its draw and vote to come
	for (i = 0; i < mm.n_players; i++) if (mm.players[i].me) me_ready = mm.players[i].ready;
	switch (mm.status) {
		case QWL_SS_READY_CHECK:
			if (!me_ready && qstate != Q_FOUND) Want(MATCH_WANT_FOUND);   // found: the screen up for it, wherever you are
			Queue_Set(me_ready ? Q_READY : Q_FOUND);
			break;
		case QWL_SS_ACTIVE:
			Queue_Drawn();
			if (cls.state == ca_active && Queue_OnServer(&mm) && ingame_session != mm.session_id) {   // in its game (loaded): the intro, then the game —
				ingame_session = mm.session_id;                                                      // the screen up for it (joined from it); joined
				ingame_at = UI_Now();                                                                 // some other way, the game as it is
				if (!(key_dest == key_menu && m_state == m_qwleague)) intro_done_for = mm.session_id;
			}
			if (ingame_session == mm.session_id) {
				qbool on = Queue_OnServer(&mm);
				if (on) { ingame_seen = Game_Ktx(); left_at = 0; }
				if (!on && !left_at) { left_at = curtime; left_before_start = ingame_seen != KTX_LIVE; }   // left it: KTX's clock on you runs from now
				Queue_Set(Q_INGAME);
				break;
			}
			Server_JoinWhenDrawn();
			// fall through: not in yet — ENTERING GAME over the connecting
		case QWL_SS_BANNING: case QWL_SS_SPAWNING:
			if (mm.status == QWL_SS_BANNING) saw_vote = true;
			if (mm.status == QWL_SS_SPAWNING) Queue_Drawn();
			if (qstate < Q_CONNECTING) Queue_Set(Q_CONNECTING);
			else if (qstate == Q_CONNECTING && curtime - qstamp > MS_CONNECT_HOLD) Queue_Set(Q_LOBBY);
			break;
		default: break;   // not fetched yet: as it was
	}
}

// The mock's queue, paced: searching a while, found, the others ready after
// you, a moment of ENTERING LOBBY, the lobby's vote and its draw, idle.
static void Queue_Mock(void)
{
	double el = curtime - qstamp;
	switch (qstate) {
		case Q_SEARCHING:
			if (el <= MS_MOCK_SEARCH) break;
			Queue_Set(Q_FOUND);
			found_at = curtime;
			mock_id--;   // a new match: new faces
			Want(MATCH_WANT_FOUND);
			break;
		case Q_FOUND:
			if (el > MS_MOCK_READY) Queue_Set(Q_IDLE);   // missed the ready window
			break;
		case Q_READY:
			if (el <= MS_MOCK_OPP_WAIT) break;
			Queue_Set(Q_CONNECTING);
			MatchVoice_Mock(true);   // everyone ready: in your team's voice, as a match joins it
			break;
		case Q_CONNECTING:
			if (el > MS_CONNECT_HOLD) Queue_Set(Q_LOBBY);
			break;
		case Q_LOBBY:
			if (el > MS_MOCK_LOBBY && !lobby_held) { Queue_Set(Q_IDLE); MatchVoice_Mock(false); }
			break;
		default:
			break;
	}
}

// The way into the game, and qwl_intro's own: started once the screen's up,
// screenshots through it ("shots"), done (the screen gone, once a match).
static void Intro_Think(void)
{
	static const float shot_at[] = { 0.37f, 0.43f, 0.5f, 0.58f, 0.7f, 0.83f, 1.0f, 1.6f, 6.5f };
	float t;
	if (intro_pending && key_dest == key_menu) { intro_pending = false; intro_preview_at = UI_Now() + MS_INTRO_SETTLE; }   // asked for on the command line: once the screen's settled
	if (intro_preview_at) {
		t = (float)(UI_Now() - intro_preview_at);
		if (intro_shots >= 0 && intro_shots < (int)(sizeof(shot_at) / sizeof(shot_at[0])) && t >= shot_at[intro_shots]) {
			Cbuf_AddText(va("screenshot qwl_intro_%d.png\n", intro_shots));
			intro_shots++;
		}
		if (intro_hold) t = min(t, MS_INTRO_HOLD);
		if (intro_over_game) Want(t >= INTRO_SECS ? MATCH_WANT_GAME : MATCH_WANT_SCREEN);
		if (t >= INTRO_SECS) { intro_preview_at = 0; intro_over_game = false; }
		return;
	}
	if (qstate == Q_INGAME && ingame_session != intro_done_for && UI_Now() - ingame_at >= INTRO_SECS) {
		intro_done_for = ingame_session;
		Want(MATCH_WANT_GAME);
	}
}

qwl_match_want_t Match_Think(void)
{
	qwl_match_want_t w;
	if (Queue_Live()) Queue_FromServer();
	else if (mocking) Queue_Mock();
	else if (qstate != Q_IDLE) { q_n = 0; Queue_Set(Q_IDLE); }   // signed out
	Server_Forget();
	Intro_Think();
	if (After_Up() && result.real && Result_SeriesOn(&result) && cls.state == ca_disconnected) After_Close();   // the server gone mid-series: the switch would wait on it for ever
	w = want;
	want = MATCH_WANT_NONE;
	return w;
}

// The match as the server has it, while it's on (NULL: the mock's).
const qwl_mm_t *Match_Session(void)
{
	return Queue_Live() && mm.phase == QWL_MM_MATCH ? &mm : NULL;
}

int Match_SeriesMaps(void)
{
	const qwl_mm_t *mt = Match_Session();
	return mt && mt->bestof > 0 ? mt->bestof : MATCH_BEST_OF;
}

// The match being shown: the server's session, else the mock's (each a new
// one: new faces, a fresh lobby).
int Match_Id(void)
{
	const qwl_mm_t *mt = Match_Session();
	return mt ? mt->session_id : mock_id;
}

double Match_DrawnAt(void)
{
	return Match_Session() ? drawn_at : 0;
}

// Where queue `code` is among the ones you're in (-1: not).
int Match_QueueIndex(int code)
{
	int i;
	for (i = 0; i < q_n; i++) if (q_list[i] == code) return i;
	return -1;
}

// Whether queue `code` can join the ones you're in: solo queues go together,
// premade-team ones go together, the two kinds don't.
qbool Match_QueueFits(int code)
{
	return q_n == 0 || qwl_modes[code & ~MATCH_UNRANKED].arranged == qwl_modes[q_list[0] & ~MATCH_UNRANKED].arranged;
}

// The server told the queues you're in now (each its mode: solo ranked ones
// only, the server's; Match_QueueToggle keeps the others out), on the servers
// you've picked.
static void Queue_Send(void)
{
	const char *ids[MS_QUEUES], *where[QWL_REGIONS];
	int i, n = 0, nw = Match_QueueRegions(where, QWL_REGIONS);   // (the servers picked: qwl_match_servers.c)
	for (i = 0; i < q_n; i++) if (!(q_list[i] & MATCH_UNRANKED) && !qwl_modes[q_list[i]].arranged) ids[n++] = qwl_modes[q_list[i]].id;
	if (n) QWL_API_QueueJoin(ids, n, where, nw);
	else QWL_API_QueueLeave();
}

// A queue pressed: idle, it starts the search; searching, it joins it (one
// that fits) or leaves it (one you're in; leaving the last ends the search).
void Match_QueueToggle(int code)
{
	int i;
	if (Queue_Live() && ((code & MATCH_UNRANKED) || qwl_modes[code & ~MATCH_UNRANKED].arranged)) return;   // unranked and premade teams: not the server's yet
	if (qstate == Q_IDLE) {
		q_list[0] = code;
		q_n = 1;
		Queue_Set(Q_SEARCHING);
		if (Queue_Live()) Queue_Send();
		UI_Sound(QWL_SND_QUEUE);
	}
	else if (qstate != Q_SEARCHING) return;
	else if ((i = Match_QueueIndex(code)) >= 0) {
		memmove(q_list + i, q_list + i + 1, (--q_n - i) * sizeof(q_list[0]));
		if (q_n == 0) Queue_Set(Q_IDLE);   // the search's clock runs on while there's one left
		if (Queue_Live()) Queue_Send();
		UI_Sound(QWL_SND_BACK);
	}
	else if (Match_QueueFits(code) && q_n < MS_QUEUES) {
		q_list[q_n++] = code;
		if (Queue_Live()) Queue_Send();
		UI_Sound(QWL_SND_CONFIRM);
	}
}

void Match_QueuePrimary(void)
{
	switch (qstate) {
		case Q_IDLE:      Match_QueueToggle(picked); break;
		case Q_SEARCHING: q_n = 0; Queue_Set(Q_IDLE); if (Queue_Live()) QWL_API_QueueLeave(); UI_Sound(QWL_SND_BACK); break;   // out of all of them
		case Q_FOUND:     Queue_Set(Q_READY); if (Queue_Live()) QWL_API_MatchReady(); UI_Sound(QWL_SND_CONFIRM); break;
		default: break;
	}
}

// The box's button: cancel the search, ready up; in the match, back to its
// game (in its warmup: ready, too), or (off its server) in again.
void Match_QueueAct(void)
{
	if (qstate == Q_SEARCHING || qstate == Q_FOUND) Match_QueuePrimary();
	else if (Match_OnServer()) {
		if (Game_Ktx() == KTX_WARMUP) Cbuf_AddText("ready\n");
		Want(MATCH_WANT_GAME);
	}
	else if ((qstate == Q_INGAME || (qstate == Q_LOBBY && joined_for == mm.session_id && cls.state == ca_disconnected)) && Queue_Live()) Server_Join();   // off it (or refused on the way in): in again
}

// The match found, declined (its modal's BACKSPACE): the server's, else the mock's.
void Match_QueueDecline(void)
{
	if (qstate != Q_FOUND) return;
	if (Queue_Live()) QWL_API_MatchDecline();
	Queue_Set(Q_IDLE);
	UI_Sound(QWL_SND_BACK);
}

// The mock's lobby left (its ESC): back to the server's queue.
void Match_MockIdle(void)
{
	mocking = lobby_held = false;
	Queue_Set(Q_IDLE);
	MatchVoice_Mock(false);
}

qwl_qstate_t Match_QueueState(void)
{
	return qstate;
}

// Seconds in the queue's state as drawn (UI_Now: an entrance can't be eaten by a stall).
float Match_StateAge(void)
{
	return (float)(UI_Now() - qstamp_ui);
}

float Match_FoundAge(void)
{
	return qstate == Q_FOUND ? Match_StateAge() : -1;
}

double Match_QueueClock(void)
{
	double t = curtime - qstamp;   // the queue's own clock: real time
	if (Queue_Live() && qstate == Q_SEARCHING && mm.searching_since) return Sys_DoubleTime() - mm.searching_since;   // since the server's search began (on the website too)
	if (qstate == Q_FOUND) return Match_ReadyLeft();
	return t;
}

// A queue's name: "RANKED 1ON1", "UNRANKED 2ON2", "PREMADE 4ON4".
const char *Match_ModeName(int code)
{
	const qwl_mode_t *m;
	if (code < 0) return "";
	m = &qwl_modes[code & ~MATCH_UNRANKED];
	if (code & MATCH_UNRANKED) return va("UNRANKED %s", UI_Upper(m->label));
	return va("%s %s", m->arranged ? "PREMADE" : "RANKED", UI_Upper(m->label));
}

int Match_QueueCount(void)
{
	return qstate == Q_IDLE ? 0 : q_n;
}

int Match_QueueCode(int i)
{
	return i >= 0 && i < q_n ? q_list[i] : -1;
}

const char *Match_QueueName(int i)
{
	if (intro_preview_at && intro_mode >= 0) return i == 0 ? Match_ModeName(intro_mode) : "";   // qwl_intro's match
	return Match_ModeName(Match_QueueCode(i));
}

void Match_Pick(int code)
{
	picked = code;
}

int Match_Picked(void)
{
	return picked;
}

// Why the server said no to the last search (or ready, or vote), while idle ("": nothing).
const char *Match_Error(void)
{
	return qstate == Q_IDLE && Queue_Live() ? mm.error : "";
}

// ---------------------------------------------------------------------------
// the match found, and its game

const char *Match_FoundGlyph(void) { return q_n ? Match_QueueGlyph(q_list[0]) : ""; }
const char *Match_FoundSub(void)   { return q_n ? Match_QueueSub(q_list[0]) : ""; }

int Match_FoundMode(void)
{
	return intro_preview_at && intro_mode >= 0 ? intro_mode : q_n ? q_list[0] & ~MATCH_UNRANKED : 0;
}

// The ready check's window and the seconds left of it (the server's, read off
// its clock; the mock's from when it was found).
float Match_ReadyWindow(void)
{
	return Queue_Live() && mm.ready_window > 0 ? mm.ready_window : (float)MS_MOCK_READY;
}

float Match_ReadyLeft(void)
{
	double left;
	if (qstate != Q_FOUND && qstate != Q_READY) return 0.0f;
	if (Queue_Live() && !mm.ready_deadline) return Match_ReadyWindow();
	left = Queue_Live() ? mm.ready_deadline - Sys_DoubleTime() : MS_MOCK_READY - (curtime - found_at);
	return (float)max(0.0, left);
}

// The lobby's vote (the server's): its window, and how much of it is left (0..1).
float Match_VoteWindow(void)
{
	return Match_Session() && mm.vote_window > 0 ? mm.vote_window : LOBBY_VOTE_SECS;
}

float Match_VoteLeft(void)
{
	const qwl_mm_t *mt = Match_Session();
	if (!mt || !mt->vote_deadline) return 1;   // (the mock's runs on the lobby's own clock)
	return Clamp01((float)(mt->vote_deadline - Sys_DoubleTime()) / Match_VoteWindow());
}

// Its players (both sides), and how many of them are ready: you once you've
// readied up; the others (mock) one by one as the window runs.
int Match_FoundPlayers(int *ready)
{
	int total = q_n ? 2 * qwl_modes[q_list[0] & ~MATCH_UNRANKED].team_size : 0, others;
	if (intro_preview_at) {   // qwl_intro's match: its mode's (else the picked one's) both sides, all in
		*ready = total = 2 * qwl_modes[intro_mode >= 0 ? intro_mode : picked & ~MATCH_UNRANKED].team_size;
		return total;
	}
	if (Queue_Live()) {   // the server's: who's ready of them
		int i;
		for (*ready = i = 0; i < mm.n_players; i++) *ready += mm.players[i].ready;
		return mm.n_players ? mm.n_players : total;
	}
	others = (int)((curtime - found_at) / MS_MOCK_READY_EACH);
	others = min(total - 1, others);
	*ready = qstate == Q_CONNECTING || qstate == Q_LOBBY ? total : max(0, others) + (qstate == Q_READY);
	return total;
}

// In the match, whether you're on its server now (the box's button: back to it, or rejoin).
qbool Match_OnServer(void)
{
	return qstate == Q_INGAME && Queue_OnServer(&mm);
}

// Out of the match's server while it's on: seconds left before KTX calls it
// (before its game started, its waiting budget: a no-show; after, the forfeit
// of the map — its k_match_forfeit_deadline from when you left; a teammate's
// "extend" adds time we don't see), -1 when you're on it.
float Match_RejoinLeft(void)
{
	if (qstate != Q_INGAME || !left_at) return -1;
	return (float)max(0.0, (left_before_start ? MS_WAIT_SECS : MS_FORFEIT_SECS) - (curtime - left_at));
}

// Off its server, `left` seconds to get back (Match_RejoinLeft, or what it
// last said as it goes): what's at stake.
const char *Match_RejoinSay(float left)
{
	return left > 0 ? va("YOU LEFT YOUR MATCH  -  REJOIN WITHIN %s OR %s", FmtClock(left),
	                     left_before_start ? "IT'S CALLED OFF AS A NO-SHOW" : "YOUR TEAM FORFEITS THE MAP")
	                : "TIME'S UP  -  YOUR TEAM MAY HAVE FORFEITED THE MAP";
}

// The match's game as its server has it (KTX's serverinfo "status": Standby,
// Forcestart, Countdown, "N min left"), on its server only; the frags, yours
// (your team's) and theirs.
qwl_ktx_t Match_GamePhase(int *mins_left, int *ours, int *theirs)
{
	qwl_ktx_t ph = Game_Ktx();
	char my_team[MAX_INFO_KEY];
	int i;
	*mins_left = *ours = *theirs = 0;
	if (ph == KTX_NONE) return ph;
	My_KtxTeam(my_team, sizeof(my_team));
	for (i = 0; i < MAX_CLIENTS; i++) {
		player_info_t *p = &cl.players[i];
		if (!p->name[0] || p->spectator) continue;
		if (Side_Ours(&mm, i, my_team)) *ours += p->frags;
		else *theirs += p->frags;
	}
	if (ph == KTX_LIVE) *mins_left = atoi(Info_ValueForKey(cl.serverinfo, "status"));
	return ph;
}

// ---------------------------------------------------------------------------
// your match as a series being played (PLAY draws it while you're in it)

// From its session, till the live feed has it: its players and their
// ratings, the maps drawn, who took each; the map on the first not taken.
// Nobody's frags (the feed's).
static void Ser_FromSession(qwl_live_t *g, const qwl_mm_t *mt)
{
	int i, k;
	memset(g, 0, sizeof(*g));
	g->id = mt->session_id;
	strlcpy(g->mode, mt->mode, sizeof(g->mode));
	g->bestof = mt->bestof;
	g->map_count = min(mt->n_series, QWL_FEED_MAPS);
	g->map_index = -1;
	for (k = 0; k < g->map_count; k++) {
		strlcpy(g->maps[k], mt->series[k].map, sizeof(g->maps[k]));
		g->map_winner[k] = mt->series[k].winner == 1 || mt->series[k].winner == 2 ? mt->series[k].winner : 0;
		if (g->map_winner[k]) g->score[g->map_winner[k] - 1]++;
		else if (g->map_index < 0) g->map_index = k;
	}
	if (g->map_index < 0) g->map_index = max(0, g->map_count - 1);
	if (g->map_count) strlcpy(g->map, g->maps[g->map_index], sizeof(g->map));
	g->clans = mt->clans;
	for (k = 0; k < 2; k++) g->clan[k] = mt->clan[k];
	for (i = 0; i < mt->n_players && g->player_count < QWL_FEED_PLAYERS; i++) {
		const qwl_mm_player_t *pl = &mt->players[i];
		qwl_live_player_t *p = &g->players[g->player_count];
		if (pl->team != 1 && pl->team != 2) continue;
		strlcpy(p->username, pl->name, sizeof(p->username));
		strlcpy(p->avatar, pl->avatar, sizeof(p->avatar));
		p->team = pl->team;
		p->elo = pl->elo;
		p->frags = -1;
		for (k = 0; k < QWL_FEED_MAPS; k++) p->map_frags[k] = -1;
		g->player_count++;
	}
}

// The mock's: the roster's sides (you first, on team 1), the first map
// yours, the second on, its frags drifting.
static void Ser_Mock(qwl_live_t *g)
{
	static const char *maps[] = { "dm3", "dm2", "e1m2" };
	const qwl_roster_t *ro = Match_Roster();
	int i, k;
	memset(g, 0, sizeof(*g));
	g->id = -1;
	strlcpy(g->mode, qwl_modes[Match_FoundMode()].id, sizeof(g->mode));
	strlcpy(g->region, "eu", sizeof(g->region));
	g->started = (double)time(NULL) - 14 * 60;
	g->bestof = MATCH_BEST_OF;
	g->map_count = MATCH_BEST_OF;
	g->map_index = 1;
	for (k = 0; k < g->map_count; k++) strlcpy(g->maps[k], maps[k], sizeof(g->maps[k]));
	strlcpy(g->map, maps[1], sizeof(g->map));
	strlcpy(g->status, "7 min left", sizeof(g->status));
	g->map_winner[0] = 1;
	g->score[0] = 1;
	for (i = 0; i < ro->n && g->player_count < QWL_FEED_PLAYERS; i++) {
		qwl_live_player_t *p = &g->players[g->player_count++];
		int team = i < ro->n_us ? 1 : 2, base = team == 1 ? 24 : 21;
		strlcpy(p->username, ro->p[i].name, sizeof(p->username));
		strlcpy(p->avatar, ro->p[i].avatar, sizeof(p->avatar));
		p->team = team;
		p->elo = ro->p[i].elo;
		p->frags = base - i % 4 * 3 + (int)(4 * sin(curtime * 0.3 + i));
		for (k = 0; k < QWL_FEED_MAPS; k++) p->map_frags[k] = -1;
		p->map_frags[0] = base + (team == 1 ? 6 : 0) - i % 4 * 3;
		g->map_score[0][team - 1] += p->map_frags[0];
	}
}

// Your match, as ACTIVE GAMES has a series: the live feed's entry for it once
// it's there (the maps' scores, everyone's frags, the server's clock), else
// made from its session; the mock's made up (each frame: its frags drift).
// Made again only when what it's made from changes. NULL: not in a match.
const qwl_live_t *Match_Series(int *mine)
{
	static qwl_live_t ser;
	static qwl_lives_t feed;   // (the API's snapshot: copied only when it's moved on)
	static int ser_feed = -1, ser_mm = -1, ser_for;
	const qwl_mm_t *mt = Match_Session();
	int i;
	if (qstate != Q_INGAME) return NULL;
	if (!mt) {
		Ser_Mock(&ser);
		ser_feed = -1;   // (the server's made again after it)
		*mine = 1;
		return &ser;
	}
	*mine = mt->my_team == 2 ? 2 : 1;
	QWL_API_ActiveGames(&feed);
	if (feed.gen == ser_feed && mt->gen == ser_mm && mt->session_id == ser_for) return &ser;
	ser_feed = feed.gen;
	ser_mm = mt->gen;
	ser_for = mt->session_id;
	for (i = 0; i < feed.count; i++)
		if (feed.items[i].id == mt->session_id) {
			ser = feed.items[i];
			return &ser;
		}
	Ser_FromSession(&ser, mt);
	return &ser;
}

// A side as the match screens show it: its name and the kit it wears in the
// game. A clan match (a prac, a fixture): the clan's name and its shirt over
// its pants, when both clans have a shirt and they differ (SideKits). A
// ladder team game: TEAM RED or TEAM BLUE, as KTX names and dresses its teams. A duel:
// no name, yours blue and theirs red. The mock's: a team game's sides red and
// blue (you blue), with `clan` among its words two clans in made-up kits.
qwl_match_side_t Match_Side(qbool them)
{
	static const char *mock_clan[2] = { "Black Book", "Slackers" };
	const qwl_roster_t *ro = Match_Roster();
	qwl_match_side_t s;
	int team = 0, top = -1, pants = -1;
	qbool teams = ro->n_us > 1 || ro->n - ro->n_us > 1;
	memset(&s, 0, sizeof(s));
	if (intro_preview_at || mocking) {
		if (mock_kits) {
			strlcpy(s.name, mock_clan[them], sizeof(s.name));
			top = them ? MS_MOCK_KIT_THEM : MS_MOCK_KIT_US;
			pants = them ? MS_MOCK_PANTS_THEM : MS_MOCK_PANTS_US;
		}
		else if (teams) team = them ? 1 : 2;
	}
	else if (mm.my_team == 1 || mm.my_team == 2) {   // (the sides index the clans)
		team = them ? 3 - mm.my_team : mm.my_team;
		if (mm.clans || mm.team_name[team - 1][0]) {
			const qwl_feed_clan_t *clan = &mm.clan[team - 1];
			if (mm.team_name[team - 1][0] && (teams || mm.clans)) strlcpy(s.name, mm.team_name[team - 1], sizeof(s.name));
			else if (mm.clans) strlcpy(s.name, clan->name[0] ? clan->name : clan->tag, sizeof(s.name));
			if (mm.clans && SideKits(mm.clan[0].topcolor, mm.clan[1].topcolor)) { top = clan->topcolor; pants = clan->bottomcolor; }
		}
		else if (teams) strlcpy(s.name, team == 1 ? "TEAM RED" : "TEAM BLUE", sizeof(s.name));
	}
	if (top < 0 && team && teams) top = pants = team == 1 ? MS_KIT_RED : MS_KIT_BLUE;   // a ladder team's (and a clan match's without kits)
	if (top >= 0) {
		s.top = QwLight(top, 255);
		s.pants = QwLight(pants >= 0 ? pants : top, 255);
	}
	else s.top = s.pants = QWL_RGB(them ? MATCH_HEX_THEM : MATCH_HEX_US, 255);
	if (!s.name[0] && teams && (intro_preview_at || mocking)) strlcpy(s.name, team == 1 ? "TEAM RED" : "TEAM BLUE", sizeof(s.name));
	return s;
}

color_t Match_SideColor(qbool them)
{
	return Match_Side(them).top;
}

// The way into the game while it runs, *t seconds into it (the screen draws
// only it: Intro_Draw); qwl_intro's own too.
qbool Match_Intro(float *t)
{
	if (intro_preview_at) {
		*t = (float)(UI_Now() - intro_preview_at);
		if (intro_hold) *t = min(*t, MS_INTRO_HOLD);
		return *t >= 0 && *t < INTRO_SECS;
	}
	*t = (float)(UI_Now() - ingame_at);
	return qstate == Q_INGAME && ingame_session != intro_done_for && *t < INTRO_SECS;
}

// A key while it runs: on to its end (it goes now).
qbool Match_IntroKey(int key)
{
	float t;
	if (!Match_Intro(&t)) return false;
	if ((key == K_ESCAPE || key == K_SPACE || key == K_ENTER || key == K_MOUSE1) && t < INTRO_OUT_AT) {
		if (intro_preview_at) { intro_preview_at = UI_Now() - INTRO_OUT_AT; intro_hold = false; }   // (held: let go)
		else ingame_at = UI_Now() - INTRO_OUT_AT;
	}
	return true;
}

// ---------------------------------------------------------------------------
// the modes and their queues

// The mode across the top a queue belongs to (the premade teams to theirs).
int Match_BaseOf(int mi)
{
	int i;
	if (!qwl_modes[mi].arranged) return mi;
	for (i = 0; i < MATCH_BASES; i++) if (qwl_modes[i].team_size == qwl_modes[mi].team_size) return i;
	return 0;
}

// Players searching queue `code` on a server (region id) or a continent (the
// server's queues; its unranked ones aren't yet: none).
int Match_PlaceWaiting(int code, const char *place, qbool continent)
{
	int i, k;
	if (code & MATCH_UNRANKED) return 0;   // (not the server's yet: no one's in one)
	for (i = 0; i < qstats.count; i++) {
		if (strcmp(qstats.modes[i].mode, qwl_modes[code].id)) continue;
		if (continent) { for (k = 0; k < qstats.modes[i].n_continents; k++) if (!strcmp(qstats.modes[i].continents[k].id, place)) return qstats.modes[i].continents[k].waiting; }
		else { for (k = 0; k < qstats.modes[i].n_regions; k++) if (!strcmp(qstats.modes[i].regions[k].id, place)) return qstats.modes[i].regions[k].waiting; }
	}
	return 0;
}

// Players searching queue `code` on the continent you queue on (matchmaking
// never pairs across them), and the mode tile i all told (its ranked,
// unranked and premade queues).
int Match_Waiting(int code)
{
	return Match_PlaceWaiting(code, Match_ServerContinent(), true);
}

int Match_ModeWaiting(int base)
{
	int i, n = 0;
	for (i = 0; i < QWL_MODES; i++) if (Match_BaseOf(i) == base) n += Match_Waiting(i) + Match_Waiting(i | MATCH_UNRANKED);
	return n;
}

// Who's searching: fetched while something shows it (PLAY, each frame).
void Match_WatchWaiting(void)
{
	QWL_API_QueueStats(&qstats);
	Match_WatchServers();
}

// Whether there's a count to show (fetched; signed out, or not yet: none).
qbool Match_WaitingKnown(void)
{
	return qstats.state == QWL_LADDER_READY;
}

// A queue's mode as a glyph ("1V1", "AIM"), and what it is ("SOLO  -  BEST OF 3").
const char *Match_QueueGlyph(int code)
{
	const qwl_mode_t *m = &qwl_modes[code & ~MATCH_UNRANKED];
	return Match_BaseOf(code & ~MATCH_UNRANKED) == MATCH_MODE_AIM ? "AIM" : va("%dV%d", m->team_size, m->team_size);
}

const char *Match_QueueSub(int code)
{
	const qwl_mode_t *m = &qwl_modes[code & ~MATCH_UNRANKED];
	if (code & MATCH_UNRANKED) return m->team_size > 1 ? "AUTO-FILLED  -  NO POINTS AT STAKE" : "SOLO  -  NO POINTS AT STAKE";
	return m->arranged ? "YOUR TEAM  -  BEST OF 3" : m->team_size > 1 ? "SOLO  -  AUTO-FILLED  -  BEST OF 3" : "SOLO  -  BEST OF 3";
}

// ---------------------------------------------------------------------------
// the mocks, the commands, what survives a reload

// A mode by its id, as typed (-1: none).
static int Mock_Mode(const char *id)
{
	int i;
	for (i = 0; i < QWL_MODES; i++) if (!strcasecmp(id, qwl_modes[i].id)) return i;
	return -1;
}

// The way into a game on its own (in a game: over it, the game back after),
// its options from argument `from` on: [mode] [shots] [hold]. The queue as it was.
static void Mock_Intro(int from)
{
	int i;
	// typed into the console over the screen or a game: the console out of the
	// way, the intro now
	if (key_dest == key_console && (m_state == m_qwleague || cls.state == ca_active)) Con_ToggleConsole_f();
	// in a game: over it now, then back to it; asked for on the command line
	// (nothing loaded yet): once the screen's up
	intro_over_game = cls.state == ca_active && !(key_dest == key_menu && m_state == m_qwleague);
	intro_pending = !intro_over_game && key_dest != key_menu;
	intro_preview_at = intro_pending ? 0 : UI_Now();
	intro_shots = -1;
	intro_mode = -1;
	intro_hold = false;
	mock_kits = false;
	for (i = from; i < Cmd_Argc(); i++) {
		int m = Mock_Mode(Cmd_Argv(i));
		if (!strcmp(Cmd_Argv(i), "clan")) mock_kits = true;
		if (!strcmp(Cmd_Argv(i), "shots")) intro_shots = 0;
		if (!strcmp(Cmd_Argv(i), "hold")) intro_hold = true;
		if (m >= 0) intro_mode = m;
	}
	mock_id--;   // its players afresh
	Want(MATCH_WANT_SCREEN);
}

// qwl_mock intro [mode] [shots] [hold] (qwl_intro its shortcut): Mock_Intro. qwl_mock
// idle|search|found|ready|connecting|lobby|draw|ingame [mode]: a queue state forced (the
// lobby held till the next qwl_mock; draw: it at its vote's last seconds, the
// maps drawn and revealed after them); the server's queue set aside till
// `qwl_mock idle`. qwl_mock score|final|victory|defeat [mode]: what comes
// after a map (mid-series, the series' last, straight to its end won or
// lost), made up.
qbool Match_Command(const char *name)
{
	const char *a = Cmd_Argc() > 1 ? Cmd_Argv(1) : "", *mode = Cmd_Argc() > 2 ? Cmd_Argv(2) : "";
	int i;
	if (!strcmp(name, "qwl_intro")) { Mock_Intro(1); return true; }
	if (!strcmp(name, "qwl_abort")) {   // (dev) out of the match wherever it's got to: off the server, the match called off, out of the queue
		if (cls.state >= ca_connected) Cbuf_AddText("disconnect\n");
		if (mocking) Match_MockIdle();
		else QWL_API_MatchAbort();
		return true;
	}
	if (strcmp(name, "qwl_mock")) return false;
	for (i = 2, mock_kits = false; i < Cmd_Argc(); i++) if (!strcmp(Cmd_Argv(i), "clan")) mock_kits = true;
	if (!strcmp(a, "intro")) { Mock_Intro(2); return true; }
	if (!strcmp(a, "servers")) { Match_MockServers(); return true; }
	if (!strcmp(a, "voice")) {   // your side in voice, made up: 0 off, 1 on, 2 on with a teammate's panel up, 3 left (its bar's JOIN), 4 joining
		i = Cmd_Argc() > 2 ? atoi(Cmd_Argv(2)) : 1;
		MatchVoice_Mock(i != 0);
		MatchVoice_Open(i == 2 ? 1 : -1);
		if (i == 3) MatchVoice_Click(HIT_MV_JOIN);   // (out of it, as its LEAVE does)
		if (i == 4) MatchVoice_MockJoining();
		return true;
	}
	if (!strcmp(a, "queuesound")) { UI_Sound(QWL_SND_QUEUE); return true; }   // the search's sound alone (play's barred while connected)
	if (!strcmp(a, "score") || !strcmp(a, "final") || !strcmp(a, "victory") || !strcmp(a, "defeat")) {
		qwl_after_mock_t kind = !strcmp(a, "score") ? AFTER_MAP : !strcmp(a, "final") ? AFTER_FINAL : !strcmp(a, "defeat") ? AFTER_DEFEAT : AFTER_VICTORY;
		i = Mock_Mode(mode);
		Result_Mock(i >= 0 ? i : Match_BaseOf(picked & ~MATCH_UNRANKED), kind);
		After_Show(&result, kind == AFTER_VICTORY || kind == AFTER_DEFEAT);
		Want(MATCH_WANT_SCREEN);
		return true;
	}
	if (strcmp(a, "idle") && strcmp(a, "search") && strcmp(a, "found") && strcmp(a, "ready") && strcmp(a, "connecting") && strcmp(a, "lobby") && strcmp(a, "draw") && strcmp(a, "ingame")) {
		Com_Printf("qwl_mock <idle|search|found|ready|connecting|lobby|draw|ingame|intro|score|final|victory|defeat|servers|voice> [mode: 1on1 aim 2on2 4on4 4on4x 2on2at 4on4at]\n");
		return true;
	}
	if (!strcmp(a, "idle")) { Match_MockIdle(); return true; }
	if ((i = Mock_Mode(mode)) >= 0) { q_list[0] = i; q_n = 1; }   // that mode's queue, alone
	else if (mode[0]) { Com_Printf("qwl_mock: no mode \"%s\"\n", mode); return true; }
	else if (!q_n) { q_list[0] = picked; q_n = 1; }   // the picked queue, if in none yet
	mocking = true;
	lobby_held = !strcmp(a, "lobby") || !strcmp(a, "draw");
	if (strcmp(a, "search")) mock_id--;   // a match of its own: new faces, a fresh lobby
	if (!strcmp(a, "search")) Queue_Set(Q_SEARCHING);
	else if (!strcmp(a, "found")) { Queue_Set(Q_FOUND); found_at = curtime; }   // the ready window from now
	else if (!strcmp(a, "ready")) { if (qstate != Q_FOUND) found_at = curtime; Queue_Set(Q_READY); }
	else if (!strcmp(a, "connecting")) Queue_Set(Q_CONNECTING);
	else if (!strcmp(a, "ingame")) Queue_Set(Q_INGAME);   // in the match (PLAY's view of it), its game not joined
	else Queue_Set(Q_LOBBY);
	if (qstate >= Q_CONNECTING) MatchVoice_Mock(true);   // past the ready check: in your team's voice, as a match joins it
	if (!strcmp(a, "draw")) {   // the lobby as if it had been up till its vote's last seconds
		qstamp = curtime - (LOBBY_VOTE_AT + LOBBY_VOTE_SECS - MS_MOCK_DRAW);
		qstamp_ui = UI_Now() - (LOBBY_VOTE_AT + LOBBY_VOTE_SECS - MS_MOCK_DRAW);
	}
	if (qstate != Q_SEARCHING) Want(MATCH_WANT_SCREEN);
	return true;
}

void Match_Persist(qwl_persist_t *p)
{
	PERSIST(p, picked);
	PERSIST(p, q_list);
	PERSIST(p, q_n);
	PERSIST(p, qstate);
	PERSIST(p, qstamp);
	PERSIST(p, qstamp_ui);
	PERSIST(p, found_at);
	PERSIST(p, lobby_held);
	PERSIST(p, mocking);
	PERSIST(p, mock_id);
	PERSIST(p, seen_session);
	PERSIST(p, drawn_at);
	PERSIST(p, drawn_real);
	PERSIST(p, saw_vote);
	PERSIST(p, joined_for);
	PERSIST(p, joined_real);
	PERSIST(p, token_for);
	PERSIST(p, spectator_was);
	PERSIST(p, ingame_session);
	PERSIST(p, ingame_at);
	PERSIST(p, left_at);
	PERSIST(p, left_before_start);
	PERSIST(p, ingame_seen);
	PERSIST(p, intro_done_for);
	PERSIST(p, intro_preview_at);
	PERSIST(p, intro_pending);
	PERSIST(p, intro_shots);
	PERSIST(p, intro_mode);
	PERSIST(p, intro_over_game);
	PERSIST(p, intro_hold);
	PERSIST(p, mock_kits);
	PERSIST(p, mm);
	PERSIST(p, mm_played);
	PERSIST(p, result);
	PERSIST(p, result_map);
	PERSIST(p, want);
	Lobby_Persist(p);   // (the views': what they show survives with it)
	MatchVoice_Persist(p);
	After_Persist(p);
}

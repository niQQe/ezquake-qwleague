/*
QWLeague match — the match's state: where you stand in the queue and the
match it finds, from the server (QWL_API_Matchmaking: the queue polled as the
website does) when you have a session, else the mock's (qwl_mock, paced
here; its commands: qwl_match_mock.c). Searching in one or more queues; a
match found (its ready check) until you're ready, then waiting on the others;
ENTERING LOBBY, the lobby's vote and its draw; its server joined with the
match's token once the draw's been shown; in the game, its warmup, countdown
and live minutes as KTX has them; off its server, KTX's clock on you to come
back; a map ended, its result (qwl_match_result.c: the server's word on the
series, where it has it) and what follows it (qwl_match_after.c's views);
over, idle.

Every frame (Match_Think, from the screen's frame), whatever page is up. It
asks the screen to come up or go (qwl_match_want_t) and never draws. PLAY
shows it and presses its buttons; the shell's box under the PLAY tab and the
flow's views read it.
*/

#include "qwl_match_internal.h"

#define MS_QUEUES        16       // queues you can be in at once
#define MS_WAIT_SECS     300.0    // off its server before its game started: KTX's k_match_join_deadline (the agent's 300; a per-map budget it doesn't renew)
#define MS_FORFEIT_SECS  90.0     // ...after: KTX's k_match_forfeit_deadline (its default; the agent sets none)
#define MS_LATE_DRAW     120.0f   // the draw come in with no vote seen here (a custom game's round): its reveal long gone, joined now
#define MS_JOIN_MAX      30.0     // ...and joined this long after the draw at the latest (curtime: shown or not)...
#define MS_JOIN_RETRY    10.0     // ...again every this long while it isn't (refused, or dropped before the game)...
#define MS_JOIN_TRIES    3        // ...this many times in all, then why (Match_JoinError; ENTER in the lobby: again)
#define MS_MOCK_SEARCH   8.0      // (mock) searching this long...
#define MS_MOCK_READY    30.0     // ...the ready window...
#define MS_MOCK_OPP_WAIT 2.5      // ...the others readying up after you...
#define MS_CONNECT_HOLD  1.4      // ...entering the lobby: ENTERING LOBBY held this long (the server's too)...
#define MS_MOCK_LOBBY    (LOBBY_BAND_AT + LOBBY_VOTE_SECS + LOBBY_PICKED_SECS)   // ...the lobby: its vote, the maps drawn
#define MS_MOCK_READY_EACH 1.2    // (mock) the others readying up one every this long
#define MS_ABORT_HOLD    2.0      // a match called off: where you stood held this long for the heartbeat's word (searching again, or not)
#define MS_READY_STALL   10.0     // the way in stalled (ESC steps out of it): the ready check this long past its time, still on...
#define MS_DRAW_STALL    15.0     // ...the vote this long past its time, no draw...
#define MS_SPAWN_STALL   40.0     // ...the draw in this long, its server not up...
#define MS_CONNECT_STALL 30.0     // ...or joined this long, connected but never in its game (nothing downloading)
#define MS_KTX_PROTO     1        // userinfo `qwl` on its server: this client, as KTX knows it (its epilogue; 1: the first)
#define MS_END_WAIT      5.0      // the series over (the server's word) with no map's end seen here: VICTORY / DEFEAT from its word after this

static int          picked;                 // the queue PLAY has picked (Match_Pick): a search from nothing starts there
static int          q_list[MS_QUEUES];      // the queues you're in (while qstate isn't idle): several solo ones,
static int          q_n;                    // or several premade-team ones, never the two kinds together
static qwl_qstate_t qstate = Q_IDLE;
static double       qstamp;                 // when the current queue state began (curtime: what it waits on)...
static double       qstamp_ui;              // ...(UI_Now: what's drawn from it)
static double       found_at;               // (mock) when the match was found: its ready window runs from here
static qbool        lobby_held;             // `qwl_mock lobby`: the lobby stays up till the next qwl_mock
static qbool        mocking;                // a qwl_mock state on show (till `qwl_mock idle`): the queue is the mock's, not the server's
static qbool        mock_paused;            // qwl_mock paused: matchmaking paused, made up (till `qwl_mock paused off`)
static int          mock_id;                // (mock) its match: a new one, new faces (Match_Id)
static double       drawn_at;               // the series' maps came in (UI_Now; 0: not yet): the lobby's reveal runs from here...
static double       drawn_real;             // ...(curtime: what the join waits on at the latest)...
TRANSIENT static int drawn_warmed;          // ...its maps' announcer lines loaded ahead so far, one a frame (the intro says them)
static qbool        saw_vote;               // ...the vote seen here (else the reveal's news to no one: skipped)
static int          seen_session;           // the server's match last seen (another: its draw and vote are to come)
static int          joined_for;             // the match whose server's been joined (from the lobby; in the game, the box's REJOIN)...
static double       joined_real;            // ...when last (curtime: tried again while it isn't)...
static int          join_tries;             // ...how many times since the draw (or since asked again)...
static char         join_error[64];         // ...why it can't be ("": nothing wrong)
static int          token_for;              // the match whose token is in your userinfo (taken out once it's over)...
static char         spectator_was[8];       // ...and your own `spectator`, put back with it
static int          ingame_session;         // the match whose server you've been in (the screen left for it once)...
static int          rejoin_for;             // ...REJOIN pressed for it: the screen gone for the game once you're back in (0: not asked)...
static double       left_at;                // ...when you last left its server (curtime; 0: you're on it)...
static qbool        left_unseen;            // ...left before the client started (or you signed in): when isn't known...
static qbool        left_before_start;      // ...and whether its game hadn't started yet then (KTX's waiting budget, not the forfeit)...
static qwl_ktx_t    ingame_seen;            // ...its game as last seen from on its server...
static double       wait_used;              // ...KTX's waiting budget spent off it before its game started, this map...
static char         wait_map[MAX_QPATH];    // ...(the map it's for)
static int          away_for;               // the match whose way in you stepped out of (Match_StepAway): the box's RETURN, back
static int          called_off_for;         // the match last seen called off (said once)...
static double       called_off_at;          // ...since (curtime)
static qbool        start_heard;            // the server's first word on you is in (the client started, or you signed in)...
static int          start_match;            // ...the match you were in by it (0: none), till its status is known
static int          ended_for;              // the series last seen over with its end's run off (from the game, or its word)...
static double       ended_at;               // ...over since (curtime; 0: not yet)
static int          over_for;               // the series whose end was seen in its game (its last map's intermission)
static qwl_mm_t     mm_played;              // the match last played in, as it last stood (its last map's result comes as it ends)
static qwl_match_want_t want;               // what the screen's been asked to do, on the next frame
static qwl_mm_t     mm;                     // the server's queue and match (QWL_API_Matchmaking), this frame (kept over a reload: the frame after it draws before the next fetch)
TRANSIENT static qwl_qstats_t qstats;       // who's searching, each queue (QWL_API_QueueStats)
TRANSIENT static qwl_live_t   ser;          // your match as a series (Match_Series), made again only when...
TRANSIENT static qwl_lives_t  ser_feed;     // ...the live feed (the API's snapshot: copied only when it's moved on)...
TRANSIENT static int          ser_feed_gen = -1, ser_mm_gen = -1, ser_for;   // ...or the session moves on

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
void Match_Want(qwl_match_want_t w)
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
	char on[MAX_OSPATH];
	QWL_Host_GameServer(on, sizeof(on));
	return cls.state >= ca_connected && m->server[0] && !strcmp(on, m->server);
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

qbool Match_Epilogue(void)
{
	return cls.state == ca_active && Info_ValueForKey(cl.serverinfo, "qwl_epilogue")[0];
}

// ---------------------------------------------------------------------------
// its server

// Whether s is letters, digits and `also` only.
static qbool Server_Clean(const char *s, const char *also)
{
	for (; *s; s++) if (!isalnum((unsigned char)*s) && !strchr(also, *s)) return false;
	return true;
}

// The qwfwd proxy your route goes through (its host:port; "" direct: none
// chosen, the choice isn't one of the routes, or a try through it already
// failed: the rest go direct, as a proxy that's down would hold you out).
static const char *Server_Proxy(void)
{
	int i;
	if (join_tries > 0 && joined_for == mm.session_id) return "";
	for (i = 0; i < mm.n_routes; i++) {
		if (mm.route[0] && !strcmp(mm.routes[i].key, mm.route)) return mm.routes[i].addr;
	}
	return "";
}

// Join the match's server: this match's token in the userinfo KTX checks
// (its CanConnect), and `qwl` saying it's this client (KTX's epilogue: for
// those on it only), as a player, through your route. All come from the API:
// only what a token and an address can be made of goes into the command
// (anything else: why it can't be joined). The route is cl_proxyaddr only
// for the connect, which reads it there and then, your own put straight back
// in the same command (as it's a saved setting, a match's left in it would
// outlive the match: a SAVE, a crash, the next connect); one that can't be
// put in a command whole goes back as none. The engine's told it's your
// match's server, to offer it CSQC, till Server_Forget. Your own `spectator`
// is kept, to put back once the match is over (Server_Forget).
static void Server_Join(void)
{
	const char *via = Server_Proxy(), *own = Cvar_String("cl_proxyaddr");
	if (!mm.token[0] || !mm.server[0]) return;
	if (!Server_Clean(mm.token, "-_") || !Server_Clean(mm.server, ".:-") || !Server_Clean(via, ".:-")) {
		strlcpy(join_error, "THE MATCH'S SERVER CAN'T BE JOINED", sizeof(join_error));
		return;
	}
	if (!Server_Clean(own, ".:-@") || strlen(own) >= MAX_OSPATH) own = "";
	if (!token_for) strlcpy(spectator_was, Cvar_String("spectator"), sizeof(spectator_was));
	token_for = mm.session_id;
	QWL_Host_SetMatchServer(mm.server, via);
	joined_for = mm.session_id;
	joined_real = curtime;
	join_tries++;
	Cbuf_AddText(va("setinfo qwleague_token \"%s\"; setinfo qwl %d; spectator 0; cl_proxyaddr \"%s\"; connect %s; cl_proxyaddr \"%s\"\n",
	                mm.token, MS_KTX_PROTO, via, mm.server, own));
}

// The token and `qwl` out of your userinfo (your `spectator` as it was)
// whenever it could reach a server that isn't its match's: on any other server, even
// mid-series (Server_Join puts it back on the way in again); between servers
// once the match is over. Every frame, before anything's joined (a join's
// connect is queued after the setinfo this queues).
static void Server_Forget(void)
{
	const char *c;
	char at[MAX_OSPATH];
	qbool on = Queue_Live() && mm.phase == QWL_MM_MATCH && mm.session_id == token_for, elsewhere;   // its match still on
	if (!token_for) {   // (a live reload that lost our state: the engine's lets go of it too)
		QWL_Host_SetMatchServer("", "");
		return;
	}
	QWL_Host_GameServer(at, sizeof(at));
	elsewhere = at[0] && strcmp(at, mm.server) && strcmp(at, mm_played.server);   // on or headed for another (connecting: ca_disconnected)
	if (cls.state >= ca_connected ? Queue_OnServer(&mm_played) || (on && Queue_OnServer(&mm)) : on && !elsewhere) return;
	for (c = spectator_was; *c; c++) if (!isalnum((unsigned char)*c)) { spectator_was[0] = '\0'; break; }   // (only what a setting can be)
	Cbuf_AddText(va("setinfo qwleague_token \"\"; setinfo qwl \"\"; spectator \"%s\"\n", spectator_was));
	QWL_Host_SetMatchServer("", "");
	token_for = 0;
}

// Once the draw's been shown (the lobby's reveal, then a moment of ENTERING
// GAME) and the server's up: in, with the match's token. The vote not seen
// here (a custom game's round): at once. (A match already on as the client
// starts isn't joined here: Queue_LeftAlready.) The reveal not drawn (the screen
// down, minimized): MS_JOIN_MAX after the draw at the latest, on the engine's
// clock. Not in the game yet and not connected (refused, dropped): again,
// every MS_JOIN_RETRY, MS_JOIN_TRIES in all; then why, for the lobby to say.
static void Server_JoinWhenDrawn(void)
{
	float reveal = Lobby_JoinAt();
	if (mm.status != QWL_SS_ACTIVE || !mm.server[0] || !mm.token[0] || !drawn_at) return;
	if (joined_for == mm.session_id) {
		if (cls.state != ca_disconnected || curtime - joined_real <= MS_JOIN_RETRY) return;
		if (join_tries < MS_JOIN_TRIES) Server_Join();
		else if (!join_error[0]) strlcpy(join_error, "COULDN'T JOIN THE MATCH'S SERVER  -  ENTER TO TRY AGAIN", sizeof(join_error));
		return;
	}
	if (saw_vote && !(reveal > 0 && UI_Now() - drawn_at >= reveal) && curtime - drawn_real < MS_JOIN_MAX) return;
	Server_Join();
}

const char *Match_JoinError(void)
{
	return Match_Session() ? join_error : "";
}

// The match's server: seconds left to join it before it's called off as a
// no-show (-1: not said).
static float Server_JoinLeft(void)
{
	return mm.connect_deadline ? (float)max(0.0, mm.connect_deadline - Sys_DoubleTime()) : -1;
}

// The way in (the ready check waited out, the lobby, ENTERING GAME) stalled:
// why, for its modal to say, ESC stepping out of it ("": going as it should).
// Never a way out of the match itself: the server's still holding you to it.
const char *Match_Stalled(void)
{
	const char *why = NULL, *out = cls.state >= ca_active ? "ESC TO GO BACK TO YOUR GAME" : "ESC TO WAIT IN THE MENU";
	double now = Sys_DoubleTime();
	float left;
	if (!Match_Session() || qstate < Q_READY || qstate > Q_LOBBY) return "";
	if (QWL_API_Offline()) why = "CAN'T REACH QWLEAGUE";
	else if (join_error[0]) why = join_error;
	else if (qstate == Q_READY && mm.ready_deadline && now - mm.ready_deadline > MS_READY_STALL) why = "STILL WAITING ON THE SERVER";
	else if (mm.status == QWL_SS_BANNING && mm.vote_deadline && now - mm.vote_deadline > MS_DRAW_STALL) why = "STILL WAITING FOR THE DRAW";
	else if (drawn_real && mm.status != QWL_SS_ACTIVE && curtime - drawn_real > MS_SPAWN_STALL) why = "ITS SERVER IS TAKING A WHILE";
	else if (joined_for == mm.session_id && cls.state > ca_disconnected && cls.state < ca_active && !cls.download
		&& curtime - joined_real > MS_CONNECT_STALL) why = "STILL CONNECTING TO ITS SERVER";
	if (!why) return "";
	left = mm.status == QWL_SS_ACTIVE ? Server_JoinLeft() : -1;
	return left >= 0 ? va("%s  -  JOIN WITHIN %s  -  %s", why, FmtClock(left), out) : va("%s  -  %s", why, out);
}

// Out of the way in, its modal down: to the game you're in, else the menu as
// it was. Ready and waiting on the others, any time (everyone in, you're
// brought back: the vote's on); past that, only once it's stalled (the state
// goes on: its server's joined when it's up).
qbool Match_StepAway(void)
{
	if (qstate != Q_READY && !Match_Stalled()[0]) return false;
	away_for = Match_Id();
	if (cls.state >= ca_active) Match_Want(MATCH_WANT_GAME);
	return true;
}

qbool Match_SteppedAway(void)
{
	return away_for && away_for == Match_Id() && qstate >= Q_READY && qstate <= Q_LOBBY;
}

// The views after a map are done with (after.c) mid-series, left early or
// the next map never up: back to the game, as it is.
void Match_AfterDone(void)
{
	if (Result_Last()->real) Match_Want(MATCH_WANT_GAME);
}

// ...run to their end, the series' next map up: it's presented
// (qwl_match_intro.c), then the game; a mock's on its own, as qwl_intro map.
void Match_AfterSwitched(void)
{
	if (Result_Last()->real) Match_IntroNextMap();
	else Match_IntroPreviewMap(-1, false);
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
	drawn_warmed = 0;
}

// The draw's maps' announcer lines loaded ahead, one a frame: none stalls the
// intro as it's first said.
static void Drawn_Warm(void)
{
	if (drawn_at && drawn_warmed < mm.n_series && drawn_warmed < QWL_MM_SERIES) {
		Sound_MapPreload(mm.series[drawn_warmed].map, drawn_warmed + 1);
		drawn_warmed++;
	}
}

// The series you played in over: its end's run (After_End: VICTORY / DEFEAT,
// its board, its play of the game, then its views). Its end seen in its game
// (the last map's intermission, the result the game's): from there and then,
// over the game, its server kept for the board's flight over its map. By the
// server's word alone (forfeited, your side away; its server gone; the last
// map's end missed): once MS_END_WAIT has gone without one, from its word, its
// server left if you're still on it.
static void Queue_SeriesEnded(void)
{
	after_end_t how;
	if (!ingame_session || ended_for == ingame_session) return;
	if (over_for != ingame_session) {
		if (mm.session_id != ingame_session || mm.status != QWL_SS_FINISHED) return;
		if (!ended_at) ended_at = curtime;
		if (curtime - ended_at < MS_END_WAIT || (cl.intermission && Queue_OnServer(&mm_played))) return;
		Result_FromSession(&mm);
	}
	ended_for = ingame_session;
	ended_at = 0;
	how.session = ingame_session;
	how.in_game = over_for == ingame_session && Queue_OnServer(&mm_played);
	how.slow = how.in_game && Match_Epilogue();   // (its mouse slowed with the game: KTX slows the players)
	how.lineup = false;
	After_End(&how);
}

// The match you've played in, kept as it last stood: the server's newer word
// on its map (the series over too: its session finished); a map of it ended
// (its server's intermission; the series' last, its epilogue), its result —
// mid-series the screen up for it there and then; the last map's (the series over by it: KTX reports the
// series as it ends) kept for once the game's been left (Queue_SeriesEnded).
static void Queue_Played(void)
{
	if (mm.phase == QWL_MM_MATCH && ingame_session && mm.session_id == ingame_session) {
		if (mm_played.gen != mm.gen) mm_played = mm;
		Result_Refresh(&mm);
	}
	else if (ingame_session && mm.session_id == ingame_session && mm.status >= QWL_SS_FINISHED) Result_Refresh(&mm);   // its session over: the series' end
	if (ingame_session && mm_played.session_id == ingame_session && (cl.intermission || Match_Epilogue()) && cls.state == ca_active
	    && Queue_OnServer(&mm_played) && Result_FromGame(&mm_played)) {
		if (!Result_SeriesOn(Result_Last())) over_for = ingame_session;
		else {
			After_Show(Result_Last());
			Match_Want(MATCH_WANT_SCREEN);
		}
	}
	Queue_SeriesEnded();
}

// The server's first word on you since the client started (or you signed in):
// the match you're in by it. Still on its way in (its vote, its spawning),
// it's followed here like any other; its game on already, it's one you left
// (Queue_Match): back in it only when you say so.
static void Queue_FirstWord(void)
{
	if (!mm.heard) {
		start_heard = false;
		start_match = 0;
		return;
	}
	if (!start_heard) start_match = mm.phase == QWL_MM_MATCH ? mm.session_id : 0;
	start_heard = true;
	if (mm.session_id != start_match || (mm.status != QWL_SS_NONE && mm.status != QWL_SS_ACTIVE)) start_match = 0;
}

// The match that was on already at the server's first word: in it, off its
// server, as if left just now, but for when; the screen on PLAY, with REJOIN.
static void Queue_LeftAlready(void)
{
	start_match = 0;
	if (ingame_session == mm.session_id || Queue_OnServer(&mm)) return;   // (its state kept over a reload)
	ingame_session = mm.session_id;
	left_at = curtime;
	left_unseen = true;
	Match_Want(MATCH_WANT_ROOM);
}

// Its game on: on its server, in the match — the screen gone for the game
// the first time (the intro, then the game; joined some other way, the game
// as it is), back to the match from then on, gone again when you asked back
// in (REJOIN); off it, KTX's clock on you.
// False: not in it yet.
static qbool Queue_InGame(void)
{
	qbool on = Queue_OnServer(&mm);
	if (cls.state == ca_active && on && ingame_session != mm.session_id) {   // in its game (loaded)
		ingame_session = mm.session_id;
		wait_map[0] = '\0';
		ended_at = 0;   // (a wait on the last match's end isn't this one's)
		left_at = 0;    // (nor its leaving)
		join_tries = 0;
		join_error[0] = '\0';
		Match_IntroBegin(mm.session_id, !(key_dest == key_menu && m_state == m_qwleague));   // (the screen not up: no way in to show)
	}
	if (ingame_session != mm.session_id) return false;
	if (on && cls.state == ca_active && strcmp(wait_map, host_mapname.string)) {   // a map of it: KTX's budget whole again
		strlcpy(wait_map, host_mapname.string, sizeof(wait_map));
		wait_used = 0;
	}
	if (on) {
		if (left_at && left_before_start && !left_unseen) wait_used += curtime - left_at;   // back before the game: its cost
		ingame_seen = Game_Ktx();
		left_at = 0;
		left_unseen = false;
		if (rejoin_for == mm.session_id && cls.state == ca_active) {   // back in by REJOIN: not left behind the screen it was asked from
			rejoin_for = 0;
			Match_Want(MATCH_WANT_GAME);
		}
	}
	if (!on && !left_at) { left_at = curtime; left_before_start = ingame_seen != KTX_LIVE; }   // left it: KTX's clock on you runs from now
	Queue_Set(Q_INGAME);
	return true;
}

// The match you were in called off (a ready check missed, its server not
// started or not joined, its game ended early), or gone from under you:
// told once, in the server's words (qwl_match_outcome.c weighs it: a
// verdict, or a notice), and on the console (in a game, the screen's down
// till the verdict brings it up). Out of it already — you declined — you're
// told only of what it cost you. The queue box shows the search it put you
// back in, if it did.
static void Queue_CalledOff(void)
{
	if (called_off_for == mm.session_id) return;
	called_off_for = mm.session_id;
	called_off_at = curtime;
	if (mm.session_id != seen_session) return;   // (not one you'd been in: nothing to say)
	if (qstate < Q_FOUND && !(mm.end_fault == 1 && (mm.cooldown_until || mm.queue_ban_until))) return;
	Outcome_Show(&mm, qstate == Q_INGAME || ingame_session == mm.session_id);
	Com_Printf("QWLeague: %s. %s\n", mm.gone ? "Match no longer available" : mm.end_title[0] ? mm.end_title : "Match called off", mm.end_body);
}

// The match found, as the server has it: a ready check until you're ready,
// then waiting on the others; the vote on, a moment of ENTERING LOBBY then
// the lobby, its server joined once the draw's been shown; its game on.
static void Queue_Match(void)
{
	int i, me_ready = 0, code;
	if ((code = Queue_Code(mm.mode)) >= 0) {   // (Quick Play's named as it)
		q_list[0] = mm.quick_play ? code | MATCH_QUICK : code;
		q_n = 1;
	}
	if (mm.session_id != seen_session) {   // a match not seen before: its draw and vote to come
		seen_session = mm.session_id;
		drawn_at = 0;
		saw_vote = false;
		join_tries = 0;
		join_error[0] = '\0';
		away_for = 0;
		Outcome_Yield(mm.session_id);   // (what was said of the last match goes: this one's on)
	}
	for (i = 0; i < mm.n_players; i++) if (mm.players[i].me) me_ready = mm.players[i].ready;
	switch (mm.status) {
		case QWL_SS_ABORTED:   // called off: said, where you stood held a moment for the heartbeat's word, then idle
			Queue_CalledOff();
			if (curtime - called_off_at > MS_ABORT_HOLD) { q_n = 0; Queue_Set(Q_IDLE); }
			break;
		case QWL_SS_READY_CHECK:
			if (!me_ready && qstate != Q_FOUND) {   // found (or your ready turned down): the screen up for it, wherever you are
				away_for = 0;
				Match_Want(MATCH_WANT_FOUND);
			}
			Queue_Set(me_ready ? Q_READY : Q_FOUND);
			break;
		case QWL_SS_ACTIVE:
			Queue_Drawn();
			if (start_match == mm.session_id) Queue_LeftAlready();
			if (Queue_InGame()) break;
			Server_JoinWhenDrawn();
			// fall through: not in yet — ENTERING GAME over the connecting
		case QWL_SS_BANNING: case QWL_SS_SPAWNING:
			if (mm.status == QWL_SS_BANNING) saw_vote = true;
			if (mm.status == QWL_SS_SPAWNING) Queue_Drawn();
			// stepped out of its ready check, a custom round, straight from its lobby, or an arranged match's lobby joined
			// mid-way: the screen up for it
			if (qstate < Q_CONNECTING && (Match_SteppedAway() || mm.custom_lobby || mm.fixture_id || mm.prac_id)) {
				away_for = 0;
				Match_Want(MATCH_WANT_FOUND);
			}
			if (qstate < Q_CONNECTING) Queue_Set(Q_CONNECTING);
			else if (qstate == Q_CONNECTING && curtime - qstamp > MS_CONNECT_HOLD) Queue_Set(Q_LOBBY);
			break;
		default: break;   // not fetched yet: as it was
	}
}

// The queue from the server's: searching in its modes; a match found
// (Queue_Match); the match you played in (Queue_Played); over, idle.
static void Queue_FromServer(void)
{
	int i, code;
	QWL_API_Matchmaking(&mm);
	Queue_FirstWord();
	Queue_Played();
	if (mm.phase == QWL_MM_OFF) {
		if (mm.session_id && (mm.status == QWL_SS_ABORTED || mm.gone)) Queue_CalledOff();   // (declined, called off; gone: a 404)
		q_n = 0;
		Queue_Set(Q_IDLE);
		return;
	}
	if (mm.phase == QWL_MM_QUEUED) {
		for (q_n = i = 0; i < mm.n_modes && q_n < MS_QUEUES; i++)   // (in Quick Play's pool: those queues)
			if ((code = Queue_Code(mm.modes[i])) >= 0 && (!mm.search_quick_play || qwl_modes[code].quick_play))
				q_list[q_n++] = mm.search_quick_play ? code | MATCH_QUICK : code;
		Queue_Set(Q_SEARCHING);
		return;
	}
	Queue_Match();
}

// The mock's match is a team mode's: its voice is a team's, a duel has none
// (as the real one's: qwl_voice.c joins only a side of more than one).
static qbool Mock_TeamMode(void)
{
	return q_n && qwl_modes[q_list[0] & ~MATCH_QUICK].team_size > 1;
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
			Match_Want(MATCH_WANT_FOUND);
			break;
		case Q_FOUND:
			if (el > MS_MOCK_READY) Queue_Set(Q_IDLE);   // missed the ready window
			break;
		case Q_READY:
			if (el <= MS_MOCK_OPP_WAIT) break;
			if (Match_SteppedAway()) {   // (as a real one's: brought back for the vote)
				away_for = 0;
				Match_Want(MATCH_WANT_FOUND);
			}
			Queue_Set(Q_CONNECTING);
			MatchVoice_Mock(Mock_TeamMode());   // everyone ready: in your team's voice, as a match joins it (a duel has none)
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

TRANSIENT static qwl_match_frame_t frame_in;   // what the screen last handed in

void Match_SetFrame(const qwl_match_frame_t *f) { frame_in = *f; }
const qwl_match_frame_t *Match_Frame(void) { return &frame_in; }

qwl_match_want_t Match_Think(void)
{
	const qwl_result_t *r = Result_Last();
	qwl_match_want_t w;
	Server_Forget();   // (first: a join this frame queues its connect after it)
	Drawn_Warm();
	if (mocking && QWL_API_HasSession()) {   // a real match found while a mock's on show: the mock goes (its ready check can't wait)
		QWL_API_Matchmaking(&mm);
		if (mm.phase == QWL_MM_MATCH && mm.status == QWL_SS_READY_CHECK) Match_MockIdle();
	}
	if (Queue_Live()) Queue_FromServer();
	else if (mocking) Queue_Mock();
	else if (qstate != Q_IDLE) { q_n = 0; Queue_Set(Q_IDLE); }   // signed out
	Match_IntroThink();
	MatchMock_LaterThink();
	MatchMock_EndThink();
	After_EndThink();
	Watch_Think();
	if (After_Up() && r->real && Result_SeriesOn(r) && cls.state == ca_disconnected) After_Close();   // the server gone mid-series: the switch would wait on it for ever
	w = want;
	want = MATCH_WANT_NONE;
	return w;
}

// The match as the server has it, while it's on (NULL: the mock's).
const qwl_mm_t *Match_Session(void)
{
	return Queue_Live() && mm.phase == QWL_MM_MATCH ? &mm : NULL;
}

// The server's match whose sides the views paint: the one on (as last
// fetched); its sides gone with it, the views after its last map up, the one
// played.
const qwl_mm_t *Match_SideMatch(void)
{
	const qwl_result_t *r = Result_Last();
	if (mm.my_team != 1 && mm.my_team != 2 && (After_Up() || After_EndUp()) && r->real && r->session == mm_played.session_id)
		return &mm_played;
	return &mm;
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
// premade-team ones go together, Quick Play's together (a search is in one
// pool, the ladder's or Quick Play's); the kinds don't mix.
qbool Match_QueueFits(int code)
{
	return q_n == 0 || (qwl_modes[code & ~MATCH_QUICK].arranged == qwl_modes[q_list[0] & ~MATCH_QUICK].arranged
	                    && (code & MATCH_QUICK) == (q_list[0] & MATCH_QUICK));
}

// The server told the queues you're in now (each its mode: solo ones only, the
// ladder's or Quick Play's, the server's; Match_QueueToggle keeps premade
// teams out), on the continent in use: made your home first when you have
// none (the one PLAY shows, the server's suggestion).
static void Queue_Send(void)
{
	const char *ids[MS_QUEUES];
	qwl_queue_join_t j;
	int i, n = 0;
	for (i = 0; i < q_n; i++) if (!qwl_modes[q_list[i] & ~MATCH_QUICK].arranged) ids[n++] = qwl_modes[q_list[i] & ~MATCH_QUICK].id;
	if (!n) { QWL_API_QueueLeave(); return; }
	if (!Match_HomeSet()) QWL_API_SetMatchmaking(Match_ServerContinent(), Match_PingCap());
	j.modes = ids;
	j.n = n;
	j.continent = Match_ServerContinent();
	j.quick_play = (q_list[0] & MATCH_QUICK) != 0;          // (Match_QueueFits: all of them one pool's)
	QWL_API_QueueJoin(&j);
}

// A search begun in queue code (an idle press's, asked about or not).
void Match_QueueStart(int code)
{
	q_list[0] = code;
	q_n = 1;
	Queue_Set(Q_SEARCHING);
	if (Queue_Live()) Queue_Send();
	Sound_Play(QWL_SND_QUEUE);
}

// A queue pressed: idle, it starts the search (an official game of yours
// near: asked first); searching, it joins it (one that fits) or leaves it
// (one you're in; leaving the last ends the search).
void Match_QueueToggle(int code)
{
	int i;
	if (Queue_Live() && qwl_modes[code & ~MATCH_QUICK].arranged) return;   // premade teams: not the server's yet
	if ((code & MATCH_QUICK) && !qwl_modes[code & ~MATCH_QUICK].quick_play) return;   // (a mode without Quick Play)
	if (qstate == Q_IDLE) {
		if (!Overlap_Ask(code)) Match_QueueStart(code);   // (asked: QUEUE ANYWAY starts it)
	}
	else if (qstate != Q_SEARCHING) return;
	else if ((i = Match_QueueIndex(code)) >= 0) {
		memmove(q_list + i, q_list + i + 1, (--q_n - i) * sizeof(q_list[0]));
		if (q_n == 0) Queue_Set(Q_IDLE);   // the search's clock runs on while there's one left
		if (Queue_Live()) Queue_Send();
		Sound_Play(QWL_SND_BACK);
	}
	else if (Match_QueueFits(code) && q_n < MS_QUEUES) {
		q_list[q_n++] = code;
		if (Queue_Live()) Queue_Send();
		Sound_Play(QWL_SND_CONFIRM);
	}
}

void Match_QueuePrimary(void)
{
	switch (qstate) {
		case Q_IDLE:      Match_QueueToggle(picked); break;
		case Q_SEARCHING:   // out of all of them
			q_n = 0;
			Queue_Set(Q_IDLE);
			if (Queue_Live()) QWL_API_QueueLeave();
			Sound_Play(QWL_SND_BACK);
			break;
		case Q_FOUND:     Queue_Set(Q_READY); if (Queue_Live()) QWL_API_MatchReady(); Sound_Play(QWL_SND_CONFIRM); break;
		default: break;
	}
}

// The box's button: cancel the search, ready up; in the match, back to its
// game (in its warmup: ready, too), or (off its server, or refused on the way
// in and given up on) in again, its tries afresh.
void Match_QueueAct(void)
{
	if (Match_SteppedAway()) {   // back to the way in (and, its server given up on, in again)
		away_for = 0;
		Match_Want(MATCH_WANT_SCREEN);
	}
	if (qstate == Q_SEARCHING || qstate == Q_FOUND) Match_QueuePrimary();
	else if (Match_OnServer()) {
		if (Game_Ktx() == KTX_WARMUP) Cbuf_AddText("ready\n");
		Match_Want(MATCH_WANT_GAME);
	}
	else if ((qstate == Q_INGAME || (qstate == Q_LOBBY && joined_for == mm.session_id && cls.state == ca_disconnected)) && Queue_Live()) {
		join_tries = 0;
		join_error[0] = '\0';
		if (qstate == Q_INGAME) rejoin_for = mm.session_id;   // (the first way in has its intro, then the game)
		Server_Join();
	}
}

// The match found, declined (its modal's DECLINE): the server's, else the mock's.
void Match_QueueDecline(void)
{
	if (qstate != Q_FOUND) return;
	if (Queue_Live()) QWL_API_MatchDecline();
	Queue_Set(Q_IDLE);
	Sound_Play(QWL_SND_BACK);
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
	if (Match_IntroMode() >= 0) return i == 0 ? Match_ModeName(Match_IntroMode()) : "";   // qwl_intro's match
	if (i == 0 && Match_Arranged()) return Arranged_Title();   // a fixture's: its tournament's name in the mode's place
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
	return qstate == Q_IDLE && Queue_Live() && !mm.error_for ? mm.error : "";
}

// Why the server said no to something you did in the match shown (a vote
// cast too late ...), while it's on ("": nothing).
const char *Match_Refused(void)
{
	const qwl_mm_t *mt = Match_Session();
	return mt && mt->error_for == mt->session_id ? mt->error : "";
}

// ---------------------------------------------------------------------------
// the match found, and its game

const char *Match_FoundGlyph(void) { return q_n ? Match_QueueGlyph(q_list[0]) : ""; }
const char *Match_FoundSub(void)   { return q_n ? Match_QueueSub(q_list[0]) : ""; }

int Match_FoundMode(void)
{
	return Match_IntroMode() >= 0 ? Match_IntroMode() : q_n ? q_list[0] & ~MATCH_QUICK : 0;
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
	int total = q_n ? 2 * qwl_modes[q_list[0] & ~MATCH_QUICK].team_size : 0, others;
	if (Match_Previewing()) {   // qwl_intro's match: its mode's (else the picked one's) both sides, all in
		*ready = total = 2 * qwl_modes[Match_IntroMode() >= 0 ? Match_IntroMode() : picked & ~MATCH_QUICK].team_size;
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

// In the match, off its server.
qbool Match_Left(void)
{
	return qstate == Q_INGAME && left_at;
}

// Out of the match's server while it's on: seconds left before KTX calls it
// (before its game started, its waiting budget: a no-show; after, the forfeit
// of the map — its k_match_forfeit_deadline from when you left; a teammate's
// "extend" adds time we don't see), -1 when you're on it, or left before the
// client started (KTX's clock on you runs, from when isn't known).
float Match_RejoinLeft(void)
{
	if (!Match_Left() || left_unseen) return -1;
	return (float)max(0.0, (left_before_start ? MS_WAIT_SECS - wait_used : MS_FORFEIT_SECS) - (curtime - left_at));
}

// Off its server, `left` seconds to get back (Match_RejoinLeft, or what it
// last said as it goes; -1: how long isn't known): what's at stake.
const char *Match_RejoinSay(float left)
{
	if (left < 0) return "YOUR MATCH IS ON  -  REJOIN, OR YOUR TEAM MAY FORFEIT THE MAP";
	return left > 0 ? va("YOU LEFT YOUR MATCH  -  REJOIN WITHIN %s OR %s", FmtClock(left),
	                     left_before_start ? "IT'S CALLED OFF AS A NO-SHOW" : "YOUR TEAM FORFEITS THE MAP")
	                : "TIME'S UP  -  YOUR TEAM MAY HAVE FORFEITED THE MAP";
}

#define KTX_MINS_MAX 999   // "N min left" read at most this big (KTX's timelimit is far under)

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
	Match_KtxTeam(my_team, sizeof(my_team));
	for (i = 0; i < MAX_CLIENTS; i++) {
		player_info_t *p = &cl.players[i];
		if (!p->name[0] || p->spectator) continue;
		if (Match_SideOurs(&mm, i, my_team)) *ours += p->frags;
		else *theirs += p->frags;
	}
	if (ph == KTX_LIVE && !QWL_ParseInt(Info_ValueForKey(cl.serverinfo, "status"), 0, KTX_MINS_MAX, mins_left)) *mins_left = 0;   // ("15 min left")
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
		p->elo = pl->ranked ? pl->elo : 0;   // (in placement: provisional, never shown)
		p->frags = -1;
		for (k = 0; k < QWL_FEED_MAPS; k++) p->map_frags[k] = -1;
		g->player_count++;
	}
}

// The mock's: the roster's sides (you first, on team 1), the first map
// yours, the second on, its frags drifting.
static void Ser_Mock(qwl_live_t *g)
{
	static const char *const maps[] = { "dm3", "dm2", "e1m2" };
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
		p->elo = ro->p[i].ranked ? ro->p[i].elo : 0;
		p->frags = base - i % 4 * 3 + (int)(4 * sin(UI_AnimTime() * 0.3 + i));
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
	const qwl_mm_t *mt = Match_Session();
	int i;
	if (qstate != Q_INGAME) return NULL;
	if (!mt) {
		Ser_Mock(&ser);
		ser_feed_gen = -1;   // (the server's made again after it)
		*mine = 1;
		return &ser;
	}
	*mine = mt->my_team == 2 ? 2 : 1;
	QWL_API_ActiveGames(&ser_feed);
	if (ser_feed.gen == ser_feed_gen && mt->gen == ser_mm_gen && mt->session_id == ser_for) return &ser;
	ser_feed_gen = ser_feed.gen;
	ser_mm_gen = mt->gen;
	ser_for = mt->session_id;
	for (i = 0; i < ser_feed.count; i++)
		if (ser_feed.items[i].id == mt->session_id) {
			ser = ser_feed.items[i];
			return &ser;
		}
	Ser_FromSession(&ser, mt);
	return &ser;
}

// ---------------------------------------------------------------------------
// who's searching

// Players searching queue `code` on a continent (its pool's: the ladder's,
// or Quick Play's).
int Match_ContinentWaiting(int code, const char *continent)
{
	int i, k;
	qbool quick = (code & MATCH_QUICK) != 0;
	for (i = 0; i < qstats.count; i++) {
		if (qstats.modes[i].quick_play != quick || strcmp(qstats.modes[i].mode, qwl_modes[code & ~MATCH_QUICK].id)) continue;
		for (k = 0; k < qstats.modes[i].n_continents; k++) if (!strcmp(qstats.modes[i].continents[k].id, continent)) return qstats.modes[i].continents[k].waiting;
	}
	return 0;
}

// Players searching queue `code` on the continent you queue on (matchmaking
// never pairs across them), and the mode tile i all told (its ranked, Quick
// Play and premade queues).
int Match_Waiting(int code)
{
	return Match_ContinentWaiting(code, Match_ServerContinent());
}

int Match_ModeWaiting(int base)
{
	int i, n = 0;
	for (i = 0; i < QWL_MODES; i++) if (Match_BaseOf(i) == base) n += Match_Waiting(i) + Match_Waiting(i | MATCH_QUICK);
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

// Whether an admin has paused matchmaking (the queue stats': fetched while
// something shows it, Match_WatchPaused; or qwl_mock paused).
qbool Match_Paused(void)
{
	return mock_paused || (qstats.state == QWL_LADDER_READY && qstats.paused);
}

// ...fetched by what shows it on every page (the top bar), each frame.
void Match_WatchPaused(void)
{
	QWL_API_QueueStats(&qstats);
}

// ---------------------------------------------------------------------------
// the mock's (qwl_match_mock.c's commands), what survives a reload

qbool Match_Mocking(void)
{
	return mocking;
}

// A queue state forced, the server's queue set aside till Match_MockIdle:
// that mode's queue alone (else as it is, the picked one if none), a match of
// its own past searching (new faces, a fresh lobby), the lobby held till the
// next; `into` seconds into it already (`qwl_mock draw`: its vote's last seconds).
void Match_MockQueue(qwl_qstate_t s, int mode, float into)
{
	if (mode >= 0) { q_list[0] = mode; q_n = 1; }
	else if (!q_n) { q_list[0] = picked; q_n = 1; }
	mocking = true;
	lobby_held = s == Q_LOBBY;
	if (s != Q_SEARCHING) Match_NewMockMatch();
	if (s == Q_FOUND || (s == Q_READY && qstate != Q_FOUND)) found_at = curtime;   // the ready window from now
	Queue_Set(s);
	if (qstate >= Q_CONNECTING) MatchVoice_Mock(Mock_TeamMode());   // past the ready check: in your team's voice, as a match joins it
	if (into > 0) {
		qstamp = curtime - into;
		qstamp_ui = UI_Now() - into;
	}
	if (s == Q_FOUND) Match_Want(MATCH_WANT_FOUND);   // as a real one's: the screen up for it, from whatever window you're in
	else if (qstate != Q_SEARCHING) Match_Want(MATCH_WANT_SCREEN);
}

// The mock's lobby left (its ESC, qwl_mock idle): back to the server's queue.
void Match_MockIdle(void)
{
	mocking = lobby_held = false;
	Queue_Set(Q_IDLE);
	MatchVoice_Mock(false);
}

// (mock) a match of its own: new faces, a fresh lobby.
void Match_NewMockMatch(void)
{
	mock_id--;
}

// qwl_mock paused [off]: matchmaking paused, made up, or no longer.
void Match_MockPaused(qbool on)
{
	mock_paused = on;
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
	PERSIST(p, mock_paused);
	PERSIST(p, mock_id);
	PERSIST(p, seen_session);
	PERSIST(p, drawn_at);
	PERSIST(p, drawn_real);
	PERSIST(p, saw_vote);
	PERSIST(p, joined_for);
	PERSIST(p, joined_real);
	PERSIST(p, join_tries);
	PERSIST(p, join_error);
	PERSIST(p, token_for);
	PERSIST(p, spectator_was);
	PERSIST(p, ingame_session);
	PERSIST(p, rejoin_for);
	PERSIST(p, left_at);
	PERSIST(p, left_unseen);
	PERSIST(p, left_before_start);
	PERSIST(p, start_heard);
	PERSIST(p, start_match);
	PERSIST(p, ingame_seen);
	PERSIST(p, wait_used);
	PERSIST(p, wait_map);
	PERSIST(p, away_for);
	PERSIST(p, called_off_for);
	PERSIST(p, called_off_at);
	PERSIST(p, ended_for);
	PERSIST(p, ended_at);
	PERSIST(p, over_for);
	PERSIST(p, mm);
	PERSIST(p, mm_played);
	PERSIST(p, want);
	Match_IntroPersist(p);
	Result_Persist(p);   // (the views' and the mock's: what they show survives with it)
	Ready_Persist(p);
	Outcome_Persist(p);
	Offer_Persist(p);
	Overlap_Persist(p);
	MatchMock_Persist(p);
	Lobby_Persist(p);
	Arranged_Persist(p);
	MatchVoice_Persist(p);
	After_Persist(p);
	Watch_Persist(p);   // (a watch's views and its end run's sting read it)
}

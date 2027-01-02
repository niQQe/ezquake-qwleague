/*
QWLeague API client: matchmaking — the queue and the match it finds (qwl_api.h's
qwl_mm_t), and who's searching (qwl_qstats_t). The match's state
(src/qwleague/match/qwl_match_state.c) reads the snapshot every frame and
decides what it means; this only fetches and sends. The client's shape and
the shared machinery: qwl_api_internal.h.
*/

#include "quakedef.h"
#include "qwl_api.h"
#include "qwl_api_internal.h"
#include "qwl_host.h"

#include <SDL_timer.h>

// Polled as the website does (frontend matchmaking.svelte.ts): the heartbeat
// keeps a search alive (the server drops one unheard for 90 s) and says when
// it's matched; the match itself is fetched every second while it forms.
// QWL_API_Frame schedules both, whatever the screen is doing. A write answers
// with what it changed and the snapshot takes that at once; a fetch begun
// before a write (or before the account changed) is dropped (mm_edits), none
// begins while one is on its way, and the next is due once it's answered. Times the server sends are read against the
// server's own clock as it answered (its "now"), never the PC's; the windows they close come from the match's own
// times (its making, its round's start).

#define MM_BEAT_SEARCHING  3.0   // the heartbeat while searching or in a match...
#define MM_BEAT_IDLE       8.0   // ...and idle (it finds a search begun on the website)
#define MM_SESSION_FORMING 1.0   // the match while it forms...
#define MM_SESSION_ACTIVE  3.0   // ...and once it's on...
#define MM_SESSION_DUE     0.25  // ...and round a deadline everyone's watching (the vote's: its draw), from this before it...
#define MM_SESSION_DUE_FOR 5.0   // ...to this after it (the draw still not in: back to forming's pace, the stall said)
#define MM_FETCH_FLOOR     0.25  // either fetched no sooner than this after it last began, however often it's made due
#define MM_DUE             -1000.0   // (a fetch's last time: due now)
#define MM_DOUBT_GAP       15.0   // a request refused for its session: who you are asked again, at most this often

// All of it under qwla_mutex.
static qwl_mm_t mm;
static double   mm_beat_at = MM_DUE, mm_session_at = MM_DUE;   // when each was last fetched
static double   mm_beat_sent = MM_DUE, mm_session_sent = MM_DUE;   // ...and last begun (MM_FETCH_FLOOR)
static qbool    mm_beat_busy, mm_session_busy;                 // ...one of each at a time
static int      mm_edits;                 // writes made (and account changes): a fetch begun before one is stale
static int      mm_my_id;                 // who you are, as the match's GET says
static int      mm_declined;              // the match you declined: the heartbeat lagging on it isn't heard
static int      mm_over_heard = -1;       // the heartbeat still on your finished match: mm_edits then (-1: it isn't)...
static double   mm_over_sent = MM_DUE;    // ...when it was last asked to let go of it (MM_LetGoLocked)
static unsigned mm_owner;                 // the session (a hash of its cookie) the snapshot is for
static const char *mm_full;               // a table that filled (its name; NULL none) and its size: said once, from the frame
static int      mm_full_n;

double QWLA_MMTime(json_t *o, const char *k)
{
	json_t *v = json_object_get(o, k);
	return json_is_number(v) && isfinite(json_number_value(v)) && json_number_value(v) > 0 ? json_number_value(v) : 0;
}

double QWLA_MMLocal(json_t *o, const char *k, double got)
{
	double v = QWLA_MMTime(o, k), now = QWLA_MMTime(o, "now");
	return v ? got + (v - (now ? now : (double)time(NULL))) : 0;
}

static qwl_ss_t MM_Status(const char *s)
{
	static const char *names[] = { "", "ready_check", "banning", "spawning", "active", "finished", "aborted" };
	int i;
	for (i = 1; i < (int)(sizeof(names) / sizeof(names[0])); i++) if (!strcmp(s, names[i])) return (qwl_ss_t)i;
	return QWL_SS_NONE;
}

static unsigned MM_Owner(void)
{
	unsigned h = 2166136261u;
	const char *c;
	for (c = qwla_session; *c; c++) h = (h ^ (unsigned char)*c) * 16777619u;
	return h;
}

// The match's deadlines as the PC's clock (`got`: when the answer came), and
// the windows they close: the ready check's from the match's making, the
// vote's from its round's start (else the making).
static void MM_Times(json_t *r, double got)
{
	double made = QWLA_MMTime(r, "created_at"), ban = QWLA_MMTime(r, "current_ban_started_at"), from = ban ? ban : made;
	mm.ready_deadline = QWLA_MMLocal(r, "ready_deadline", got);
	mm.vote_deadline = QWLA_MMLocal(r, "vote_deadline", got);
	mm.connect_deadline = QWLA_MMLocal(r, "connect_deadline", got);
	if (made && QWLA_MMTime(r, "ready_deadline") > made) mm.ready_window = (float)(QWLA_MMTime(r, "ready_deadline") - made);
	if (from && QWLA_MMTime(r, "vote_deadline") > from) mm.vote_window = (float)(QWLA_MMTime(r, "vote_deadline") - from);
}

// A prac's or fixture's sides: its clans, in their kits, and the sides' names.
static void MM_Sides(json_t *r)
{
	json_t *c1 = json_object_get(r, "team1_clan"), *c2 = json_object_get(r, "team2_clan");
	memset(mm.clan, 0, sizeof(mm.clan));
	mm.clans = json_is_object(c1) && json_is_object(c2);
	if (mm.clans) {
		QWLA_ParseClan(c1, &mm.clan[0]);
		QWLA_ParseClan(c2, &mm.clan[1]);
	}
	QWLA_CopyStr(r, "team1_name", mm.team_name[0], sizeof(mm.team_name[0]));
	QWLA_CopyStr(r, "team2_name", mm.team_name[1], sizeof(mm.team_name[1]));
}

// The roster (me: your user id, 0 unknown), QWL_MM_PLAYERS at most.
static void MM_Players(json_t *r, int me)
{
	json_t *e;
	size_t i;
	mm.n_players = 0;
	json_array_foreach(json_object_get(r, "players"), i, e) {
		qwl_mm_player_t *p;
		if (mm.n_players >= QWL_MM_PLAYERS) { mm_full = "matchmaking players (QWL_MM_PLAYERS)"; mm_full_n = QWL_MM_PLAYERS; break; }
		p = &mm.players[mm.n_players++];
		memset(p, 0, sizeof(*p));
		p->user_id = QWLA_JInt(e, "user_id");
		QWLA_CopyStr(e, "username", p->name, sizeof(p->name));
		QWLA_CopyStr(e, "avatar_id", p->avatar, sizeof(p->avatar));
		QWLA_CopyStr(e, "cover_id", p->cover, sizeof(p->cover));
		QWLA_CopyStr(e, "country", p->country, sizeof(p->country));
		p->elo = QWLA_JInt(e, "elo");
		p->ranked = json_is_true(json_object_get(e, "ranked"));
		p->team = QWLA_JSide(e, "team");
		p->ready = json_is_true(json_object_get(e, "ready"));
		p->connected = json_is_number(json_object_get(e, "connected_at"));
		p->masked = json_is_true(json_object_get(e, "masked"));
		p->captain = json_is_true(json_object_get(e, "is_captain"));
		p->me = me && p->user_id == me;
	}
}

// The map pool, each map's picks and bans so far and its weight in the draw
// (QWL_POOL_MAPS at most; what isn't a name skipped).
static void MM_Pool(json_t *r)
{
	json_t *v, *counts = json_object_get(r, "vote_counts"), *weights = json_object_get(r, "vote_weights");
	size_t i;
	mm.n_pool = 0;
	json_array_foreach(json_object_get(r, "pool"), i, v) {
		qwl_mm_map_t *m;
		json_t *c;
		if (!json_is_string(v)) continue;
		if (mm.n_pool >= QWL_POOL_MAPS) { mm_full = "the map pool (QWL_POOL_MAPS)"; mm_full_n = QWL_POOL_MAPS; break; }
		m = &mm.pool[mm.n_pool++];
		memset(m, 0, sizeof(*m));
		strlcpy(m->map, json_string_value(v), sizeof(m->map));
		c = json_object_get(counts, m->map);
		m->picks = QWLA_JInt(c, "picks");
		m->bans = QWLA_JInt(c, "bans");
		m->weight = QWLA_JNum(weights, m->map, 0);
	}
}

// Your own votes, marked on the pool's maps: only the GET and /vote's answer
// carry them (else the last ones stand).
static void MM_MyVotes(json_t *r)
{
	json_t *v = json_object_get(r, "my_votes"), *e;
	size_t i;
	int k;
	if (!json_is_array(v)) return;
	for (k = 0; k < mm.n_pool; k++) mm.pool[k].mine = 0;
	json_array_foreach(v, i, e) {
		char map[QWL_MAP_NAME], kind[8];
		QWLA_CopyStr(e, "map", map, sizeof(map));
		QWLA_CopyStr(e, "kind", kind, sizeof(kind));
		for (k = 0; k < mm.n_pool; k++) if (!strcmp(mm.pool[k].map, map)) mm.pool[k].mine = strcmp(kind, "ban") ? 1 : -1;
	}
}

// The series' maps, filled by their index (0..QWL_MM_SERIES - 1; others
// skipped), each one's winner as it's played.
static void MM_Series(json_t *r)
{
	json_t *e;
	size_t i;
	mm.n_series = 0;
	memset(mm.series, 0, sizeof(mm.series));   // (filled by index: a gap mustn't keep the last answer's)
	json_array_foreach(json_object_get(r, "series_maps"), i, e) {
		int at = QWLA_JInt(e, "map_index");
		if (at < 0) continue;
		if (at >= QWL_MM_SERIES) { mm_full = "a series' maps (QWL_MM_SERIES)"; mm_full_n = QWL_MM_SERIES; continue; }
		QWLA_CopyStr(e, "map", mm.series[at].map, sizeof(mm.series[0].map));
		mm.series[at].winner = QWLA_JSide(e, "winner_team");
		mm.series[at].forfeit = json_is_true(json_object_get(e, "forfeit"));
		mm.series[at].match_id = max(0, QWLA_JInt(e, "match_id"));   // (null till its stats land)
		mm.n_series = max(mm.n_series, at + 1);
	}
}

// Your match's server and your token for it: both become a connect command,
// so the host is letters, digits, '.' and '-' only, the port 1..65535 and
// the token letters, digits, '-' and '_' (c-standard §12); anything else, or
// too long to keep whole, is none.
static void MM_Server(json_t *r)
{
	json_t *host = json_object_get(r, "server_host"), *tok = json_object_get(r, "my_match_token");
	int port = QWLA_JInt(r, "server_port");
	mm.server[0] = '\0';
	if (json_is_string(host) && json_string_length(host) < sizeof(mm.server) - 6 && QWLA_Chars(json_string_value(host), ".-")
	    && port > 0 && port <= 65535)
		snprintf(mm.server, sizeof(mm.server), "%s:%d", json_string_value(host), port);
	if (!json_is_string(tok)) return;   // (only the GET carries it: else the last one stands)
	mm.token[0] = '\0';
	if (json_string_length(tok) < sizeof(mm.token) && QWLA_Chars(json_string_value(tok), "-_"))
		strlcpy(mm.token, json_string_value(tok), sizeof(mm.token));
}

// mm.route: key, when it's one of the routes; else direct.
static void MM_PickRoute(const char *key)
{
	int i;
	mm.route[0] = '\0';
	for (i = 0; i < mm.n_routes; i++) {
		if (!strcmp(mm.routes[i].key, key)) strlcpy(mm.route, key, sizeof(mm.route));
	}
}

// How you can connect to its server (a player's; a spectator, an ended match:
// none) and the one you connect by. A proxy's key and address reach a request
// and a command (cl_proxyaddr): the key letters, digits, ':', '_' and '-', the
// host letters, digits, '.' and '-', the port 1..65535 (c-standard §12); one
// that isn't, or won't fit whole, is dropped. Only the GET carries them.
static void MM_Routes(json_t *r)
{
	json_t *a = json_object_get(r, "my_routes"), *chosen = json_object_get(r, "my_route"), *e;
	size_t i;
	if (!json_is_array(a)) return;   // (a write's answer: the last ones stand)
	mm.n_routes = 0;
	json_array_foreach(a, i, e) {
		const char *key = json_string_value(json_object_get(e, "key")), *host = json_string_value(json_object_get(e, "host"));
		int port = QWLA_JInt(e, "port");
		qwl_mm_route_t *ro;
		if (mm.n_routes >= QWL_MM_ROUTES) { mm_full = "connect routes (QWL_MM_ROUTES)"; mm_full_n = QWL_MM_ROUTES; break; }
		ro = &mm.routes[mm.n_routes];
		if (!key || strlcpy(ro->key, key, sizeof(ro->key)) >= sizeof(ro->key) || (key[0] && !QWLA_Chars(key, ":_-"))) continue;
		ro->addr[0] = '\0';
		if (key[0]) {   // a proxy: its address, whole (6: room for ':' and the port)
			if (!host || strlen(host) >= sizeof(ro->addr) - 6 || !QWLA_Chars(host, ".-") || port < 1 || port > 65535) continue;
			snprintf(ro->addr, sizeof(ro->addr), "%s:%d", host, port);
		}
		QWLA_CopyStr(e, "label", ro->label, sizeof(ro->label));
		ro->ms = json_is_integer(json_object_get(e, "ms")) ? bound(0, QWLA_JInt(e, "ms"), 9999) : -1;
		mm.n_routes++;
	}
	MM_PickRoute(json_is_string(chosen) ? json_string_value(chosen) : "");
}

// Your team's Discord voice channel. Not every write's answer has it: one
// that doesn't leaves the last word standing.
static void MM_Discord(json_t *r)
{
	json_t *v = json_object_get(r, "my_voice_link");
	if (!v) return;
	if (!json_is_string(v) || !QWLA_DiscordChannel(json_string_value(v), mm.discord, sizeof(mm.discord))) mm.discord[0] = '\0';
}

// How it ended, for you (the GET and the writes' answers both carry it): the
// words, whose doing it was, a penalty's end, your rating's move.
static void MM_Ending(json_t *r, double got)
{
	static const char *const faults[] = { "", "you", "team", "opponent" };
	char f[12];
	int k;
	QWLA_CopyStr(r, "end_reason", mm.end_reason, sizeof(mm.end_reason));
	QWLA_CopyStr(r, "my_end_title", mm.end_title, sizeof(mm.end_title));
	QWLA_CopyStr(r, "my_end_body", mm.end_body, sizeof(mm.end_body));
	QWLA_CopyStr(r, "my_end_fault", f, sizeof(f));
	mm.end_fault = 0;
	for (k = 1; k < (int)(sizeof(faults) / sizeof(faults[0])); k++) if (!strcmp(f, faults[k])) mm.end_fault = k;
	mm.cooldown_until = QWLA_MMLocal(r, "my_cooldown_until", got);
	mm.queue_ban_until = QWLA_MMLocal(r, "my_queue_ban_until", got);
	mm.elo_known = json_is_integer(json_object_get(r, "my_elo_delta"));
	mm.elo_delta = mm.elo_known ? bound(-1000, QWLA_JInt(r, "my_elo_delta"), 1000) : 0;
}

void QWLA_MMSession(json_t *r, double got)
{
	qwla_full_t full = { NULL, 0 };
	qbool lobby_said;
	char st[24];
	// only the GET says who you are: kept for the writes' answers
	if (json_is_integer(json_object_get(r, "my_user_id"))) mm_my_id = QWLA_JInt(r, "my_user_id");
	QWLA_CopyStr(r, "status", st, sizeof(st));
	mm.session_id = QWLA_JInt(r, "id");
	mm.report_id = max(0, QWLA_JInt(r, "recorded_match_id"));   // (null till the series is reported)
	mm.status = MM_Status(st);
	QWLA_CopyStr(r, "mode", mm.mode, sizeof(mm.mode));
	mm.quick_play = QWLA_JFlag(r, "quick_play");
	mm.custom_lobby = max(0, QWLA_JInt(r, "custom_lobby_id"));
	mm.bestof = bound(0, QWLA_JInt(r, "bestof"), QWL_MM_SERIES);
	QWLA_CopyStr(r, "series_format", st, sizeof(st));
	mm.fixed = !strcmp(st, "fixed");
	if (json_is_integer(json_object_get(r, "my_team"))) mm.my_team = QWLA_JInt(r, "my_team");
	MM_Times(r, got);
	MM_Sides(r);
	MM_Players(r, mm_my_id);
	MM_Pool(r);
	MM_MyVotes(r);
	mm.picks_per_player = QWLA_JInt(r, "picks_per_player");
	mm.bans_per_player = QWLA_JInt(r, "bans_per_player");
	MM_Series(r);
	MM_Server(r);
	MM_Routes(r);
	MM_Discord(r);
	MM_Ending(r, got);
	lobby_said = QWLA_MMArranged(r, got, &mm, &full);
	if (full.what) { mm_full = full.what; mm_full_n = full.n; }
	// an arranged match's lobby the GET says you're not in (left, a refused join, not joined yet): not yours to be held in
	if (lobby_said && mm.lobby != QWL_LOBBY_JOINED && mm.status != QWL_SS_FINISHED && mm.status != QWL_SS_ABORTED)
		mm.phase = QWL_MM_OFF;
	// ended: what's become of you (searching again, or not) is the heartbeat's, now. Over, off;
	// called off, it stays the snapshot's match till that word (no idle between it and the search it put you back in)
	if (mm.status == QWL_SS_FINISHED || mm.status == QWL_SS_ABORTED) mm_beat_at = MM_DUE;
	if (mm.status == QWL_SS_FINISHED) mm.phase = QWL_MM_OFF;
	mm.gen = ++qwla_snap_gen;
}

// A match found (session sid): held now, and nothing of the last one's
// kept, so it's never joined by mistake nor its sides painted; fetched now.
// Under qwla_mutex.
static void MM_Found(int sid)
{
	mm.phase = QWL_MM_MATCH;
	mm.session_id = sid;
	mm.status = QWL_SS_NONE;
	mm.mode[0] = mm.server[0] = mm.token[0] = mm.discord[0] = '\0';
	mm.n_series = mm.n_players = mm.n_pool = mm.bestof = mm.my_team = 0;
	mm.ready_deadline = mm.vote_deadline = mm.connect_deadline = 0;
	mm.ready_window = mm.vote_window = 0;
	mm.clans = mm.gone = mm.elo_known = mm.quick_play = mm.fixed = false;
	mm.custom_lobby = 0;
	memset(mm.team_name, 0, sizeof(mm.team_name));
	mm.end_reason[0] = mm.end_title[0] = mm.end_body[0] = '\0';
	mm.end_fault = mm.elo_delta = 0;
	mm.cooldown_until = mm.queue_ban_until = 0;
	mm.n_routes = 0;
	mm.route[0] = '\0';
	memset(&mm.fixture_id, 0, sizeof(mm) - offsetof(qwl_mm_t, fixture_id));   // (an arranged match's: the struct's tail)
	if (mm.error_for) { mm.error[0] = '\0'; mm.error_for = 0; mm.error_join = false; }   // the last match's refusals went with it
	mm_session_at = MM_DUE;
}

void QWLA_MMBeat(json_t *r, double got)
{
	json_t *v;
	size_t i;
	char st[16];
	int sid = QWLA_JInt(r, "session_id");
	qbool ended = mm.status == QWL_SS_FINISHED || mm.status == QWL_SS_ABORTED;
	qbool over = sid == mm_declined || (sid == mm.session_id && ended);   // that one's done (the heartbeat may lag)
	QWLA_CopyStr(r, "status", st, sizeof(st));
	mm.heard = true;
	mm.n_modes = 0;
	json_array_foreach(json_object_get(r, "modes"), i, v) {
		if (!json_is_string(v)) continue;
		if (mm.n_modes >= QWL_MM_MODES) { mm_full = "the queue's modes (QWL_MM_MODES)"; mm_full_n = QWL_MM_MODES; break; }
		strlcpy(mm.modes[mm.n_modes++], json_string_value(v), sizeof(mm.modes[0]));
	}
	mm.search_quick_play = QWLA_JFlag(r, "quick_play");
	if (!strcmp(st, "matched") && sid > 0 && !over) {
		if (mm.phase != QWL_MM_MATCH || mm.session_id != sid) MM_Found(sid);
	}
	else if (mm.phase == QWL_MM_MATCH && !ended && mm.session_id != mm_declined)   // the match held isn't the heartbeat's any more,
		mm_session_at = MM_DUE;   // its end not read: the match first (what became of it), this word after it
	else if (!strcmp(st, "waiting")) {
		mm.phase = QWL_MM_QUEUED;
		mm.searching_since = QWLA_MMLocal(r, "joined_at", got);
	}
	else mm.phase = QWL_MM_OFF;
	mm_over_heard = !strcmp(st, "matched") && sid > 0 && sid == mm.session_id && mm.status == QWL_SS_FINISHED ? mm_edits : -1;
	mm.gen = ++qwla_snap_gen;
	mm_beat_at = got;
}

static int MM_Beat_Job(void *p)
{
	static char buf[QWLA_RESP_MAX];   // (one beat at a time: mm_beat_busy)
	qwla_buf_t out = { buf, 0, sizeof(buf) };
	char err[160];
	json_error_t jerr;
	json_t *root = NULL;
	int edits = (int)(intptr_t)p;
	long status = QWLA_Request("POST", "/api/queue/heartbeat", "{}", true, &out, NULL, err, sizeof(err));
	double got = Sys_DoubleTime();
	if (status == 200) root = json_loads(buf, 0, &jerr);
	SDL_LockMutex(qwla_mutex);
	if (root && edits == mm_edits) QWLA_MMBeat(root, got);
	else mm_beat_at = root ? MM_DUE : got;   // stale: again now; failed: at the usual pace
	mm_beat_busy = false;
	SDL_UnlockMutex(qwla_mutex);
	if (root) json_decref(root);
	return 0;
}

static int MM_Session_Job(void *p)
{
	static char buf[QWLA_RESP_MAX * 2];   // (one at a time: mm_session_busy)
	qwla_buf_t out = { buf, 0, sizeof(buf) };
	char err[160], path[64];
	json_error_t jerr;
	json_t *root = NULL;
	int id, edits;
	long status;
	double got;
	SDL_LockMutex(qwla_mutex);
	id = mm.session_id;
	edits = mm_edits;
	SDL_UnlockMutex(qwla_mutex);
	(void)p;
	snprintf(path, sizeof(path), "/api/session/%d", id);
	status = QWLA_Request("GET", path, NULL, true, &out, NULL, err, sizeof(err));
	got = Sys_DoubleTime();
	if (status == 200) root = json_loads(buf, 0, &jerr);
	SDL_LockMutex(qwla_mutex);
	if (edits != mm_edits || id != mm.session_id) mm_session_at = MM_DUE;   // stale: again now
	else {
		if (root) QWLA_MMSession(root, got);
		else if (status == 404) { mm.phase = QWL_MM_OFF; mm.gone = true; }   // not ours (any more)
		mm_session_at = got;
	}
	mm_session_busy = false;
	SDL_UnlockMutex(qwla_mutex);
	if (root) json_decref(root);
	return 0;
}

// The writes (your home continent, join, leave, ready, decline, vote): queued
// and sent one at a time, in the order made — a leave right after a join must
// reach the server after it, a join after the continent it's on — by one job
// at a time (mm_act_running), so the one response buffer is only ever its. A
// full queue refuses the newest, and says so. A join pings the servers first
// when it must (MM_JoinReady), and is dropped when a join or a leave made
// meanwhile is queued behind it.
#define MM_ACTS 8
#define MM_JOIN "/api/queue/join"
#define MM_LEAVE "/api/queue/leave"
#define MM_HOME "/api/me/matchmaking"
#define MM_READY_TRIES 3        // a ready lost to the network or a 5xx is sent again, up to this in all...
#define MM_READY_GAP_MS 750     // ...this apart, while its check is still open
// body: malloc'd (json_dumps), freed once sent; about: its match (0 the queue); continent: a join's (any other write: "");
// tries: sends so far (a ready's); save: SETTINGS' save (its refusal is mm_save's); quiet: nobody asked for it (no refusal said)
typedef struct { char path[64]; char *body; int about; char continent[8]; int tries; qbool save, quiet; } mm_act_t;
static mm_act_t mm_acts[MM_ACTS];   // qwla_mutex, as are the six below
static qwl_outcome_t mm_save;       // what came of SETTINGS' saves (QWL_API_SaveOutcome)
static int      mm_act_head, mm_act_n;
static qbool    mm_act_running;
static qbool    mm_home_failed;     // your continent's write refused: the join queued behind it isn't sent (it'd search the old one)...
static qbool    mm_me_stale;        // ...and who you are fetched again, its continent and cap the server's (QWL_API_Frame)

// Whether a write to `path` is queued (behind the one being sent). Under qwla_mutex.
static qbool MM_QueuedLocked(const char *path)
{
	int i;
	for (i = 0; i < mm_act_n; i++) if (!strcmp(mm_acts[(mm_act_head + i) % MM_ACTS].path, path)) return true;
	return false;
}

// Whether a join or a leave is queued. Under qwla_mutex.
static qbool MM_SearchQueuedLocked(void)
{
	return MM_QueuedLocked(MM_JOIN) || MM_QueuedLocked(MM_LEAVE);
}

static qbool MM_SearchQueued(void)
{
	qbool q;
	SDL_LockMutex(qwla_mutex);
	q = MM_SearchQueuedLocked();
	SDL_UnlockMutex(qwla_mutex);
	return q;
}

// A join's way ready: the continent it's on set (its write not refused) and
// your pings to it fresh (a sweep, when not). False with err set when they
// can't be; false with err "" when a later join or a leave has taken its
// place (before the sweep, or during it).
static qbool MM_JoinReady(const char *continent, char *err, size_t errn)
{
	qbool home_failed;
	err[0] = '\0';
	SDL_LockMutex(qwla_mutex);
	home_failed = mm_home_failed;
	mm_home_failed = false;
	SDL_UnlockMutex(qwla_mutex);
	if (home_failed) { strlcpy(err, "Couldn't change your continent - try again", errn); return false; }
	if (MM_SearchQueued()) return false;
	return QWLA_PingsEnsure(continent, err, errn) && !MM_SearchQueued();
}

// A join not sent: why (err; "" a later write took its place, nothing to say)
// is the queue's error, and the search guessed at is off. Under qwla_mutex,
// for the account it was made for (owner).
static void MM_JoinDroppedLocked(unsigned owner, const char *err)
{
	if (owner != mm_owner || !err[0]) return;
	strlcpy(mm.error, err, sizeof(mm.error));
	mm.error_for = 0;
	if (mm.phase == QWL_MM_QUEUED && !MM_SearchQueuedLocked()) { mm.phase = QWL_MM_OFF; mm.n_modes = 0; }
	mm_edits++;
	mm_beat_at = MM_DUE;
	mm.gen = ++qwla_snap_gen;
}

// Your continent's write answered: body the session it answered with (NULL:
// refused, or no answer). Taken, its continent, cap and choices are yours; refused,
// the join behind it isn't sent and who you are is fetched again. An account
// since gone (owner): none of it is this one's.
static void MM_HomeDone(const char *body, unsigned owner)
{
	qwl_me_t me;
	qbool ok = body && QWLA_ParseMe(body, &me);
	SDL_LockMutex(qwla_mutex);
	if (owner != mm_owner) {
		SDL_UnlockMutex(qwla_mutex);
		return;
	}
	if (ok) {
		strlcpy(qwla_me.continent, me.continent, sizeof(qwla_me.continent));
		strlcpy(qwla_me.suggested_continent, me.suggested_continent, sizeof(qwla_me.suggested_continent));
		qwla_me.ping_cap_ms = me.ping_cap_ms;
		qwla_me.always = me.always;
		qwla_me.never = me.never;
		QWLA_BestPingStaleLocked();
	}
	else {
		mm_home_failed = MM_QueuedLocked(MM_JOIN);
		mm_me_stale = true;
	}
	SDL_UnlockMutex(qwla_mutex);
}

// Whether a ready for match `about` still has a check to answer: the same
// account's, that match's, not declined, its window open a gap longer. Under
// qwla_mutex.
static qbool MM_ReadyOpenLocked(int about, unsigned owner)
{
	if (owner != mm_owner || about != mm.session_id || about == mm_declined || mm.status != QWL_SS_READY_CHECK) return false;
	return !mm.ready_deadline || Sys_DoubleTime() < mm.ready_deadline - MM_READY_GAP_MS / 1000.0;
}

// Whether the ready `a`, its send failed with `status` (<= 0: no answer), is
// sent again: lost (no answer, a 5xx), its check still open, the queue not
// full. Queued again if so (taken, checked again: a decline may go first).
// Under qwla_mutex.
static qbool MM_ReadyAgainLocked(const mm_act_t *a, long status, unsigned owner)
{
	size_t n = strlen(a->path);
	if (status > 0 && status < 500) return false;   // refused: said, not argued with
	if (n < 6 || strcmp(a->path + n - 6, "/ready") || a->tries >= MM_READY_TRIES) return false;
	if (!MM_ReadyOpenLocked(a->about, owner) || mm_act_n == MM_ACTS) return false;
	mm_acts[(mm_act_head + mm_act_n) % MM_ACTS] = *a;   // (body NULL: a ready's none)
	mm_act_n++;
	return true;
}

// Write `a` refused (status, body its answer), or not answered (why):
// said where it's shown. Under qwla_mutex.
static void MM_RefusedLocked(const mm_act_t *a, long status, const char *body, const char *why)
{
	char *to = a->save ? mm_save.error : mm.error;
	size_t n = a->save ? sizeof(mm_save.error) : sizeof(mm.error);
	if (a->quiet) return;
	if (status > 0) QWLA_Error(status, body, to, n);
	else strlcpy(to, why, n);
	if (a->save) {
		mm_save.error_gen++;
		return;
	}
	mm.error_for = a->about;
	mm.error_join = a->about && strlen(a->path) > 5 && !strcmp(a->path + strlen(a->path) - 5, "/join");
}

static int MM_Act_Job(void *p)
{
	static char buf[QWLA_RESP_MAX * 2];   // (one at a time: mm_act_running)
	(void)p;
	for (;;) {
		qwla_buf_t out = { buf, 0, sizeof(buf) };
		mm_act_t a;
		char err[160];
		json_error_t jerr;
		json_t *root = NULL;
		long status;
		double got;
		unsigned owner;
		SDL_LockMutex(qwla_mutex);
		if (!mm_act_n) { mm_act_running = false; SDL_UnlockMutex(qwla_mutex); return 0; }
		a = mm_acts[mm_act_head];
		mm_acts[mm_act_head].body = NULL;   // (the job's now: freed below, never through the slot)
		mm_act_head = (mm_act_head + 1) % MM_ACTS;
		mm_act_n--;
		owner = mm_owner;
		if (a.tries && !MM_ReadyOpenLocked(a.about, owner)) {   // a ready again, its check over meanwhile: not sent
			SDL_UnlockMutex(qwla_mutex);
			continue;
		}
		SDL_UnlockMutex(qwla_mutex);
		if (!strcmp(a.path, MM_JOIN) && !MM_JoinReady(a.continent, err, sizeof(err))) {
			SDL_LockMutex(qwla_mutex);
			MM_JoinDroppedLocked(owner, err);
			SDL_UnlockMutex(qwla_mutex);
			free(a.body);
			continue;
		}
		status = QWLA_Request("POST", a.path, a.body ? a.body : "{}", true, &out, NULL, err, sizeof(err));
		got = Sys_DoubleTime();
		a.tries++;
		if (status != 200 && !a.body) {
			qbool again;
			SDL_LockMutex(qwla_mutex);
			again = MM_ReadyAgainLocked(&a, status, owner);
			SDL_UnlockMutex(qwla_mutex);
			if (again) { SDL_Delay(MM_READY_GAP_MS); continue; }
		}
		if (!strcmp(a.path, MM_HOME)) MM_HomeDone(status == 200 ? buf : NULL, owner);   // (its answer's your session, not the match's)
		else if (status == 200) root = json_loads(buf, 0, &jerr);
		SDL_LockMutex(qwla_mutex);
		if (owner == mm_owner) {   // (an account since gone: none of it is this one's)
			mm_edits++;   // what was being fetched is from before this
			if (a.save && mm_save.busy > 0) mm_save.busy--;
			if (status != 200) MM_RefusedLocked(&a, status, buf, err);
			else if (root && json_object_get(root, "players")) QWLA_MMSession(root, got);   // /ready, /vote, /decline: the match now
			mm_beat_at = mm_session_at = MM_DUE;   // and everything again, now
			mm.gen = ++qwla_snap_gen;
		}
		SDL_UnlockMutex(qwla_mutex);
		if (root) json_decref(root);
		free(a.body);
	}
}

// A write queued (body: malloc'd, or NULL; taken over), about match `about`
// (0: the queue), a join's on `continent` (any other write: ""): a refusal is
// said where that's shown. False when it's not on its way (mm.error why).
// Under qwla_mutex.
static qbool MM_ActLocked(const char *path, char *body, int about, const char *continent)
{
	mm_act_t *a;
	mm.error_for = about;
	mm.error_join = false;
	if (mm_act_n == MM_ACTS) {
		strlcpy(mm.error, "Too many requests at once - try again", sizeof(mm.error));
		mm.gen = ++qwla_snap_gen;
		free(body);
		return false;
	}
	mm.error[0] = '\0';
	mm.gen = ++qwla_snap_gen;   // (seen as cleared: the same refusal again is news)
	a = &mm_acts[(mm_act_head + mm_act_n) % MM_ACTS];
	strlcpy(a->path, path, sizeof(a->path));
	a->body = body;
	a->about = about;
	strlcpy(a->continent, continent, sizeof(a->continent));
	a->tries = 0;
	a->save = a->quiet = false;
	mm_act_n++;
	if (mm_act_running) return true;
	if (QWLA_Submit(MM_Act_Job, NULL)) mm_act_running = true;
	else {   // no worker free: refused (the snapshot's own guesses are set right by the next fetch)
		mm_act_n--;
		free(body);
		strlcpy(mm.error, "Busy - try again", sizeof(mm.error));
		mm.gen = ++qwla_snap_gen;
	}
	return mm_act_running;
}

// Your queue row let go of once its match is finished, as the website's Close
// does: until then the heartbeat answers that match, over a custom game begun
// since. Only a finished one's: a match called off may put you back in the
// queue in that same row. Asked again at the idle heartbeat's pace while it's
// still heard, never past a write made since (a search begun is that row
// too). Nothing said of it. No write on its way. Under qwla_mutex.
static void MM_LetGoLocked(double now)
{
	char error[sizeof(mm.error)];
	int error_for = mm.error_for;
	qbool error_join = mm.error_join;
	if (mm_over_heard != mm_edits || now - mm_over_sent < MM_BEAT_IDLE) return;
	mm_over_heard = -1;
	mm_over_sent = now;
	strlcpy(error, mm.error, sizeof(error));
	if (MM_ActLocked(MM_LEAVE, NULL, 0, "")) mm_acts[(mm_act_head + mm_act_n - 1) % MM_ACTS].quiet = true;
	strlcpy(mm.error, error, sizeof(mm.error));
	mm.error_for = error_for;
	mm.error_join = error_join;
}

// Another account (or none): nothing of the last one's kept — its snapshot,
// who it was, its queued writes; what's in flight for it is stale.
static void MM_Reset(void)
{
	while (mm_act_n) {   // its writes, unsent
		free(mm_acts[mm_act_head].body);
		mm_acts[mm_act_head].body = NULL;
		mm_act_head = (mm_act_head + 1) % MM_ACTS;
		mm_act_n--;
	}
	memset(&mm, 0, sizeof(mm));
	memset(&mm_save, 0, sizeof(mm_save));
	mm.gen = ++qwla_snap_gen;
	mm_my_id = mm_declined = 0;
	mm_edits++;
	mm_beat_at = mm_session_at = mm_beat_sent = mm_session_sent = mm_over_sent = MM_DUE;
	mm_owner = MM_Owner();
}

static double mm_doubt_at = -1000;   // a 401 last had who you are asked again (main thread: QWL_API_Frame)

void QWL_API_Frame(void)
{
	double now = Sys_DoubleTime();
	const char *full;
	int full_n;
	qbool due, me_stale;
	SDL_LockMutex(qwla_mutex);
	due = mm.status == QWL_SS_BANNING && mm.vote_deadline && now > mm.vote_deadline - MM_SESSION_DUE
	      && now < mm.vote_deadline + MM_SESSION_DUE_FOR;   // (the draw any moment)
	if (MM_Owner() != mm_owner) MM_Reset();   // signed in, out, or as someone else
	if (qwla_session[0] && !mm_act_running && !mm_act_n) MM_LetGoLocked(now);
	if (qwla_session[0] && !mm_act_running && !mm_act_n) {   // (a write on its way: no fetch till its answer, which re-arms them — one begun before it would still read the old)
		if (!mm_beat_busy && now - mm_beat_sent >= MM_FETCH_FLOOR
		    && now - mm_beat_at > (mm.phase == QWL_MM_OFF ? MM_BEAT_IDLE : MM_BEAT_SEARCHING)
		    && QWLA_Submit(MM_Beat_Job, (void *)(intptr_t)mm_edits)) {
			mm_beat_busy = true;
			mm_beat_sent = now;
		}
		if (mm.phase == QWL_MM_MATCH && !mm_session_busy && now - mm_session_sent >= MM_FETCH_FLOOR
		    && now - mm_session_at > (due ? MM_SESSION_DUE : mm.status == QWL_SS_ACTIVE ? MM_SESSION_ACTIVE : MM_SESSION_FORMING)
		    && QWLA_Submit(MM_Session_Job, NULL)) {
			mm_session_busy = true;
			mm_session_sent = now;
		}
	}
	full = mm_full;
	full_n = mm_full_n;
	mm_full = NULL;
	me_stale = mm_me_stale;
	mm_me_stale = false;
	SDL_UnlockMutex(qwla_mutex);
	if (full) QWL_TableFull(full, full_n);
	// a 401: the session's likely over; /api/me says, and signs you out if so (one inside the gap waits for it)
	if (now - mm_doubt_at > MM_DOUBT_GAP && QWLA_TakeRefused()) {
		mm_doubt_at = now;
		me_stale = true;
	}
	// (who you are fetched again: your continent's write refused, what you are on the server's again; or a 401)
	if (me_stale) QWL_API_Refresh();
	QWLA_AuthFrame();
	QWLA_EventsFrame();
	QWLA_CustomFrame();
}

void QWLA_MatchmakingDue(void)
{
	SDL_LockMutex(qwla_mutex);
	mm_beat_at = MM_DUE;
	if (mm.phase == QWL_MM_MATCH) mm_session_at = MM_DUE;
	SDL_UnlockMutex(qwla_mutex);
}

// The queue and the match as they stand, into the caller's copy — only when
// it changed (gen: every snapshot's own, so a copy from before a reset can't
// pass for current).
void QWL_API_Matchmaking(qwl_mm_t *out)
{
	SDL_LockMutex(qwla_mutex);
	if (out->gen != mm.gen) *out = mm;
	SDL_UnlockMutex(qwla_mutex);
}

void QWL_API_QueueJoin(const qwl_queue_join_t *j)
{
	json_t *o = json_object(), *a = json_array();
	char *body = NULL;
	int i;
	if (o && a) {
		for (i = 0; i < j->n; i++) json_array_append_new(a, json_string(j->modes[i]));
		json_object_set_new(o, "modes", a);
		a = NULL;   // (o's now)
		json_object_set_new(o, "quick_play", json_boolean(j->quick_play));
		body = json_dumps(o, JSON_COMPACT);
	}
	if (a) json_decref(a);
	if (o) json_decref(o);
	if (!body) return;   // (out of memory: no search, none guessed at)
	SDL_LockMutex(qwla_mutex);   // searching at once (the server agrees, or the next heartbeat says not)
	if (mm.phase == QWL_MM_OFF) { mm.phase = QWL_MM_QUEUED; mm.searching_since = Sys_DoubleTime(); }
	for (mm.n_modes = 0; mm.n_modes < j->n && mm.n_modes < QWL_MM_MODES; mm.n_modes++)
		strlcpy(mm.modes[mm.n_modes], j->modes[mm.n_modes], sizeof(mm.modes[0]));
	mm.search_quick_play = j->quick_play;
	mm_edits++;
	mm.gen = ++qwla_snap_gen;
	MM_ActLocked(MM_JOIN, body, 0, j->continent);
	SDL_UnlockMutex(qwla_mutex);
}

// Whether a continent and a cap are ones the API takes.
static qbool MM_HomeOk(const char *continent, int cap)
{
	return QWLA_Continent(continent) && cap >= QWL_PING_CAP_MIN && cap <= QWL_PING_CAP_MAX;
}

// POST /api/me/matchmaking's body, malloc'd (NULL: out of memory). The lists
// of p (NULL: none sent, so the stored ones stay) are sent empty too: that
// clears them.
static char *MM_HomeBody(const char *continent, int cap, const qwl_mm_prefs_t *p)
{
	json_t *o = json_object();
	char *body;
	int bad = !o || json_object_set_new(o, "continent", json_string(continent)) || json_object_set_new(o, "ping_cap_ms", json_integer(cap));
	if (!bad && p) {
		bad = json_object_set_new(o, "allowed_regions", QWLA_RegionSetJson(&p->always))
		      || json_object_set_new(o, "blocked_regions", QWLA_RegionSetJson(&p->never));
	}
	body = bad ? NULL : json_dumps(o, JSON_COMPACT);
	if (o) json_decref(o);
	return body;
}

void QWL_API_SetMatchmaking(const char *continent, int ping_cap_ms)
{
	char *body;
	if (!MM_HomeOk(continent, ping_cap_ms) || !(body = MM_HomeBody(continent, ping_cap_ms, NULL))) return;
	SDL_LockMutex(qwla_mutex);
	strlcpy(qwla_me.continent, continent, sizeof(qwla_me.continent));   // (at once: the server's agreeing is in order behind it)
	qwla_me.ping_cap_ms = ping_cap_ms;
	MM_ActLocked(MM_HOME, body, 0, "");
	SDL_UnlockMutex(qwla_mutex);
}

qbool QWL_API_SaveMatchmaking(const qwl_mm_prefs_t *p)
{
	char *body;
	qbool queued;
	if (!MM_HomeOk(p->continent, p->ping_cap_ms) || !(body = MM_HomeBody(p->continent, p->ping_cap_ms, p))) return false;
	SDL_LockMutex(qwla_mutex);
	mm_save.error[0] = '\0';
	queued = MM_ActLocked(MM_HOME, body, 0, "");
	if (queued) {   // (its job waits on the mutex: marked before it's sent)
		mm_acts[(mm_act_head + mm_act_n - 1) % MM_ACTS].save = true;
		mm_save.busy++;
		strlcpy(qwla_me.continent, p->continent, sizeof(qwla_me.continent));
		qwla_me.ping_cap_ms = p->ping_cap_ms;
		qwla_me.always = p->always;
		qwla_me.never = p->never;
	}
	else {   // the save's to say, not the queue's
		strlcpy(mm_save.error, mm.error, sizeof(mm_save.error));
		mm_save.error_gen++;
		mm.error[0] = '\0';
	}
	SDL_UnlockMutex(qwla_mutex);
	return queued;
}

qwl_outcome_t QWL_API_SaveOutcome(void)
{
	qwl_outcome_t out;
	SDL_LockMutex(qwla_mutex);
	out = mm_save;
	SDL_UnlockMutex(qwla_mutex);
	return out;
}

void QWL_API_QueueLeave(void)
{
	SDL_LockMutex(qwla_mutex);
	if (mm.phase == QWL_MM_QUEUED) { mm.phase = QWL_MM_OFF; mm.n_modes = 0; }
	mm_edits++;
	mm.gen = ++qwla_snap_gen;
	MM_ActLocked(MM_LEAVE, NULL, 0, "");
	SDL_UnlockMutex(qwla_mutex);
}

// A write on the match (/ready, /decline, /vote). Under qwla_mutex.
static void MM_SessionActLocked(const char *what, char *body)
{
	char path[64];
	if (mm.session_id <= 0) { free(body); return; }
	snprintf(path, sizeof(path), "/api/session/%d/%s", mm.session_id, what);
	MM_ActLocked(path, body, mm.session_id, "");
}

void QWL_API_MatchRoute(const char *key)
{
	int i;
	SDL_LockMutex(qwla_mutex);
	for (i = 0; i < mm.n_routes && strcmp(mm.routes[i].key, key); i++) {}
	if (i < mm.n_routes && strcmp(mm.route, key)) {   // one of yours (allowlisted as parsed), and another than now
		strlcpy(mm.route, key, sizeof(mm.route));      // yours at once...
		mm_edits++;                                    // ...a fetch on its way from before it not taken
		mm.gen = ++qwla_snap_gen;
		MM_SessionActLocked("route", QWLA_Body(json_pack("{s:s}", "route", key)));
	}
	SDL_UnlockMutex(qwla_mutex);
}

void QWL_API_MatchReady(void)
{
	int i;
	SDL_LockMutex(qwla_mutex);   // ready at once
	for (i = 0; i < mm.n_players; i++) if (mm.players[i].me) mm.players[i].ready = true;
	mm_edits++;
	mm.gen = ++qwla_snap_gen;
	MM_SessionActLocked("ready", NULL);
	SDL_UnlockMutex(qwla_mutex);
}

// Out of the match at once, by the write `what` (/decline, /leave): the
// heartbeat may still say matched a while, and isn't heard on it.
static void MM_Out(const char *what)
{
	SDL_LockMutex(qwla_mutex);
	MM_SessionActLocked(what, NULL);
	mm_declined = mm.session_id;
	mm.phase = QWL_MM_OFF;
	mm_edits++;
	mm.gen = ++qwla_snap_gen;
	SDL_UnlockMutex(qwla_mutex);
}

void QWL_API_MatchDecline(void) { MM_Out("decline"); }
void QWL_API_LobbyLeave(void)   { MM_Out("leave"); }

void QWL_API_LobbyJoin(int session_id)
{
	if (session_id <= 0) return;
	SDL_LockMutex(qwla_mutex);   // held at once (its answer, or the next fetch, says whether you're in)
	if (mm_declined == session_id) mm_declined = 0;   // (left before: heard again)
	if (mm.phase != QWL_MM_MATCH || mm.session_id != session_id) MM_Found(session_id);
	mm_edits++;
	mm.gen = ++qwla_snap_gen;
	MM_SessionActLocked("join", NULL);
	SDL_UnlockMutex(qwla_mutex);
}

void QWLA_MMSessionAct(const char *what, char *body)
{
	SDL_LockMutex(qwla_mutex);
	MM_SessionActLocked(what, body);
	SDL_UnlockMutex(qwla_mutex);
}

void QWL_API_MatchAbort(void)
{
	char path[64];
	SDL_LockMutex(qwla_mutex);   // out of it at once, as declining is (the heartbeat may still say matched a while: not heard)
	if (mm.session_id > 0) {
		snprintf(path, sizeof(path), "/api/admin/sessions/%d/abort", mm.session_id);
		MM_ActLocked(path, NULL, mm.session_id, "");
		mm_declined = mm.session_id;
	}
	MM_ActLocked(MM_LEAVE, NULL, 0, "");   // (after it: the abort puts everyone back in the queue)
	mm.phase = QWL_MM_OFF;
	mm.n_modes = 0;
	mm_edits++;
	mm.gen = ++qwla_snap_gen;
	SDL_UnlockMutex(qwla_mutex);
}

void QWL_API_MatchVote(const char *map, qbool pick)
{
	json_t *o = json_pack("{ss ss}", "map", map, "kind", pick ? "pick" : "ban");
	char *body = o ? json_dumps(o, JSON_COMPACT) : NULL;
	int k;
	if (o) json_decref(o);
	if (!body) return;
	SDL_LockMutex(qwla_mutex);   // cast (or taken back) at once
	for (k = 0; k < mm.n_pool; k++) {
		qwl_mm_map_t *m = &mm.pool[k];
		if (strcmp(m->map, map)) continue;
		if (m->mine == (pick ? 1 : -1)) { m->mine = 0; if (pick) m->picks--; else m->bans--; }
		else if (!m->mine) { m->mine = pick ? 1 : -1; if (pick) m->picks++; else m->bans++; }
	}
	mm_edits++;
	mm.gen = ++qwla_snap_gen;
	MM_SessionActLocked("vote", body);
	SDL_UnlockMutex(qwla_mutex);
}

// ---------------------------------------------------------------------------
// who's searching (qwl_api.h's qwl_qstats_t)

// A mode's {place: waiting} into `out` (at most `max`); returns how many.
static int QStats_Places(json_t *places, qwl_qcount_t *out, int max)
{
	const char *place;
	json_t *n;
	int k = 0;
	json_object_foreach(places, place, n) {
		if (k >= max) break;
		strlcpy(out[k].id, place, sizeof(out[0].id));
		out[k++].waiting = QWLA_JIntOr(n, 0);
	}
	return k;
}

// A pool's modes (the ladder's: the answer's top; Quick Play's: its
// quick_play block, the same shape) onto q's.
static void QStats_Pool(json_t *pool, qbool quick_play, qwl_qstats_t *q)
{
	json_t *by = json_object_get(pool, "by_mode_continent"), *by_region = json_object_get(pool, "by_mode_region"), *conts;
	const char *mode;
	json_object_foreach(by, mode, conts) {
		// (more modes than the PLAY page has queues for: the rest aren't shown)
		if (q->count >= QWL_QSTATS_MODES) {
			QWL_TableFull("the queues' modes (QWL_QSTATS_MODES)", QWL_QSTATS_MODES);
			break;
		}
		strlcpy(q->modes[q->count].mode, mode, sizeof(q->modes[0].mode));
		q->modes[q->count].quick_play = quick_play;
		q->modes[q->count].n_continents = QStats_Places(conts, q->modes[q->count].continents, QWL_QSTATS_CONTINENTS);
		q->modes[q->count].n_regions = QStats_Places(json_object_get(by_region, mode), q->modes[q->count].regions, QWL_QSTATS_PLACES);
		q->count++;
	}
}

static void Parse_QStats(json_t *root, void *o)
{
	qwl_qstats_t *q = (qwl_qstats_t *)o;
	q->count = 0;
	q->paused = json_is_false(json_object_get(root, "matchmaking_enabled"));
	QStats_Pool(root, false, q);
	QStats_Pool(json_object_get(root, "quick_play"), true, q);
}

static qwla_cache_t kc_qstats = QWLA_CACHE_LIVE(qwl_qstats_t, Parse_QStats, 5);

void QWL_API_QueueStats(qwl_qstats_t *out)
{
	QWLA_CacheGet(&kc_qstats, "queue", "/api/queue/stats", out);
}

// the game servers (qwl_api.h's qwl_regions_t)
static void Parse_Regions(json_t *root, void *o)
{
	qwl_regions_t *r = (qwl_regions_t *)o;
	json_t *l;
	size_t i;
	r->count = 0;
	json_array_foreach(json_object_get(root, "locations"), i, l) {
		if (r->count >= QWL_REGIONS) { QWL_TableFull("regions (QWL_REGIONS)", QWL_REGIONS); break; }
		QWLA_CopyStr(l, "region", r->items[r->count].id, sizeof(r->items[0].id));
		QWLA_CopyStr(l, "continent", r->items[r->count].continent, sizeof(r->items[0].continent));
		QWLA_CopyStr(l, "city", r->items[r->count].city, sizeof(r->items[0].city));
		QWLA_CopyStr(l, "country", r->items[r->count].country, sizeof(r->items[0].country));
		r->items[r->count].available = json_is_true(json_object_get(l, "available"));
		r->items[r->count].offline = json_is_true(json_object_get(l, "offline"));
		if (r->items[r->count].id[0]) r->count++;
	}
}

static qwla_cache_t kc_regions = QWLA_CACHE_LIVE(qwl_regions_t, Parse_Regions, 30);

void QWL_API_Regions(qwl_regions_t *out)
{
	QWLA_CacheGet(&kc_regions, "regions", "/api/regions", out);
}

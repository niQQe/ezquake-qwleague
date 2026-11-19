/*
QWLeague API client: custom games (qwl_api.h's "custom games"): your lobby,
the maps a mode offers, who to invite, the invites to you; the changes, one
after another in the order asked; the event stream's word on them; your
presence in an open lobby beat while you're in one. The client's shape and the
shared machinery: qwl_api_internal.h.
*/

#include "quakedef.h"
#include "qwl_api.h"
#include "qwl_api_internal.h"
#include "qwl_host.h"   // QWL_TableFull

#define CL_POLL_SEC     20    // the lobby while the event stream is down...
#define CL_LIVE_SEC     120   // ...and behind its word
#define CL_PEND_POLL    30    // the invites to you, the same way
#define CL_PEND_LIVE    120
#define CL_BEAT_SEC     60    // your presence in an open lobby (the server drops you after 300 s without)
#define CL_ACTS         8     // changes waiting at most

// ---------------------------------------------------------------------------
// the snapshots: each parser takes what fits its table and drops a map or a
// server whose name isn't [A-Za-z0-9_-] (a map's becomes a picture's path)

// A name fit to keep: a string that fits n whole and passes the allowlist.
static qbool CL_Name(json_t *v, char *dst, size_t n)
{
	if (!json_is_string(v) || strlen(json_string_value(v)) >= n) return false;
	strlcpy(dst, json_string_value(v), n);
	return QWLA_Chars(dst, "_-");
}

static qwl_seat_t CL_Seat(const char *s)
{
	if (!strcmp(s, "team1")) return QWL_SEAT_TEAM1;
	if (!strcmp(s, "team2")) return QWL_SEAT_TEAM2;
	return QWL_SEAT_BENCH;
}

static void Parse_Members(json_t *r, qwl_custom_t *L)
{
	json_t *e;
	size_t i;
	json_array_foreach(json_object_get(r, "members"), i, e) {
		qwl_cl_member_t *m;
		char seat[8];
		if (L->member_n >= QWL_CL_MEMBERS) { QWL_TableFull("a custom lobby's members (QWL_CL_MEMBERS)", QWL_CL_MEMBERS); break; }
		m = &L->members[L->member_n++];
		m->user_id = QWLA_JInt(e, "user_id");
		QWLA_CopyStr(e, "seat", seat, sizeof(seat));
		m->seat = CL_Seat(seat);
		QWLA_CopyStr(e, "username", m->username, sizeof(m->username));
		QWLA_CopyStr(e, "avatar_id", m->avatar, sizeof(m->avatar));
	}
	json_array_foreach(json_object_get(r, "invites"), i, e) {
		qwl_cl_invite_t *v;
		if (L->invite_n >= QWL_CL_INVITES) { QWL_TableFull("a custom lobby's invites (QWL_CL_INVITES)", QWL_CL_INVITES); break; }
		v = &L->invites[L->invite_n++];
		v->id = QWLA_JInt(e, "id");
		v->user_id = QWLA_JInt(e, "user_id");
		QWLA_CopyStr(e, "username", v->username, sizeof(v->username));
		QWLA_CopyStr(e, "avatar_id", v->avatar, sizeof(v->avatar));
	}
}

// The maps in order, each its bans out of {map: bits} (bits outside GL / LG dropped).
static void Parse_Maps(json_t *r, qwl_custom_t *L)
{
	json_t *bans = json_object_get(r, "map_bans"), *e;
	size_t i;
	json_array_foreach(json_object_get(r, "map_list"), i, e) {
		json_int_t b;
		if (L->map_n >= QWL_CL_MAPS) { QWL_TableFull("a custom lobby's maps (QWL_CL_MAPS)", QWL_CL_MAPS); break; }
		if (!CL_Name(e, L->maps[L->map_n], sizeof(L->maps[0]))) continue;
		b = json_integer_value(json_object_get(bans, L->maps[L->map_n]));   // (0 when absent or not a number)
		L->bans[L->map_n++] = (int)(b & (QWL_CL_BAN_GL | QWL_CL_BAN_LG));
	}
}

static void Parse_Servers(json_t *r, qwl_custom_t *L)
{
	json_t *e, *p;
	size_t i;
	json_array_foreach(json_object_get(r, "servers"), i, e) {
		qwl_cl_server_t *s;
		if (L->server_n >= QWL_CL_SERVERS) { QWL_TableFull("a custom lobby's servers (QWL_CL_SERVERS)", QWL_CL_SERVERS); break; }
		s = &L->servers[L->server_n];
		if (!CL_Name(json_object_get(e, "region"), s->region, sizeof(s->region))) continue;
		L->server_n++;
		p = json_object_get(e, "ping");
		// qwl-check: allow narrow ; range-checked first: 0..10000
		s->ping = json_is_number(p) && json_number_value(p) >= 0 && json_number_value(p) < 10000 ? (int)json_number_value(p) : -1;
		s->antilag = QWLA_JFlag(e, "antilag");
		s->available = QWLA_JFlag(e, "available");
	}
}

static void Parse_Lobby(json_t *root, void *out)
{
	qwl_custom_t *L = (qwl_custom_t *)out;
	json_t *r = json_object_get(root, "lobby");
	char status[12], format[12];
	if (!json_is_object(root)) { L->state = QWL_LADDER_FAILED; return; }
	if (!json_is_object(r)) return;   // in none: status NONE
	L->id = QWLA_JInt(r, "id");
	QWLA_CopyStr(r, "status", status, sizeof(status));
	L->status = !strcmp(status, "in_round") ? QWL_CL_IN_ROUND : !strcmp(status, "open") ? QWL_CL_OPEN : QWL_CL_NONE;
	if (L->id <= 0) L->status = QWL_CL_NONE;
	L->captain_id = QWLA_JInt(r, "captain_id");
	L->is_captain = QWLA_JFlag(r, "is_captain");
	QWLA_CopyStr(r, "mode", L->mode, sizeof(L->mode));
	L->team_size = bound(0, QWLA_JInt(r, "team_size"), QWL_CL_MEMBERS / 2);
	QWLA_CopyStr(r, "series_format", format, sizeof(format));
	L->playall = !strcmp(format, "fixed");
	if (!CL_Name(json_object_get(r, "region"), L->region, sizeof(L->region))) L->region[0] = '\0';
	L->antilag = QWLA_JFlag(r, "antilag");
	L->antilag_available = QWLA_JFlag(r, "antilag_available");
	L->session_id = max(0, QWLA_JInt(r, "session_id"));
	QWLA_CopyStr(r, "start_blocker", L->start_blocker, sizeof(L->start_blocker));
	Parse_Maps(r, L);
	Parse_Servers(r, L);
	Parse_Members(r, L);
}

static void Parse_Pool(json_t *root, void *out)
{
	qwl_cl_pool_t *P = (qwl_cl_pool_t *)out;
	json_t *e;
	size_t i;
	json_array_foreach(json_object_get(root, "maps"), i, e) {
		if (P->count >= QWL_CL_POOL) { QWL_TableFull("a mode's custom maps (QWL_CL_POOL)", QWL_CL_POOL); break; }
		if (CL_Name(e, P->maps[P->count], sizeof(P->maps[0]))) P->count++;
	}
}

static void Parse_Cands(json_t *root, void *out)
{
	qwl_cl_cands_t *C = (qwl_cl_cands_t *)out;
	json_t *e;
	size_t i;
	json_array_foreach(json_object_get(root, "items"), i, e) {
		qwl_cl_cand_t *c;
		if (C->count >= QWL_CL_FOUND) { QWL_TableFull("who to invite (QWL_CL_FOUND)", QWL_CL_FOUND); break; }
		c = &C->items[C->count++];
		c->user_id = QWLA_JInt(e, "user_id");
		QWLA_CopyStr(e, "username", c->username, sizeof(c->username));
		QWLA_CopyStr(e, "avatar_id", c->avatar, sizeof(c->avatar));
		c->friend_ = QWLA_JFlag(e, "friend");
		c->online = QWLA_JFlag(e, "online");
		c->available = QWLA_JFlag(e, "available");
		QWLA_CopyStr(e, "reason", c->reason, sizeof(c->reason));
	}
}

static void Parse_Pends(json_t *root, void *out)
{
	qwl_cl_pends_t *P = (qwl_cl_pends_t *)out;
	json_t *e, *from;
	size_t i;
	json_array_foreach(json_object_get(root, "items"), i, e) {
		qwl_cl_pend_t *v;
		if (P->count >= QWL_CL_PENDING) { QWL_TableFull("custom invites to you (QWL_CL_PENDING)", QWL_CL_PENDING); break; }
		v = &P->items[P->count++];
		v->id = QWLA_JInt(e, "id");
		QWLA_CopyStr(e, "mode", v->mode, sizeof(v->mode));
		from = json_object_get(e, "from");
		QWLA_CopyStr(from, "username", v->from, sizeof(v->from));
		QWLA_CopyStr(from, "avatar_id", v->avatar, sizeof(v->avatar));
	}
}

static qwla_cache_t kc_lobby = QWLA_CACHE_ME(qwl_custom_t, Parse_Lobby, CL_POLL_SEC);
static qwla_cache_t kc_pool  = QWLA_CACHE(qwl_cl_pool_t, Parse_Pool);
static qwla_cache_t kc_cands = QWLA_CACHE_LIVE(qwl_cl_cands_t, Parse_Cands, 5);
static qwla_cache_t kc_pends = QWLA_CACHE_ME(qwl_cl_pends_t, Parse_Pends, CL_PEND_POLL);

#define CL_MINE "/api/custom/mine"
#define CL_PENDING "/api/custom/invites/pending"

void QWL_API_Custom(qwl_custom_t *out)
{
	QWLA_CacheGet(&kc_lobby, "me", CL_MINE, out);
}

void QWL_API_CustomPool(const char *mode, qwl_cl_pool_t *out)
{
	char en[3 * 16 + 1];
	if (!mode[0] || strlen(mode) >= 16) return;
	QWLA_CacheGet(&kc_pool, mode, va("/api/custom/map-options?mode=%s", QWLA_UrlName(en, sizeof(en), mode)), out);
}

void QWL_API_CustomCandidates(int lobby, const char *q, qwl_cl_cands_t *out)
{
	char low[QWL_CL_QUERY + 1], key[64], enc[3 * QWL_CL_QUERY + 1];   // (key: an int, '|', the query: always fits)
	int i;
	if (lobby <= 0) return;
	for (i = 0; i < QWL_CL_QUERY && q[i]; i++) low[i] = (char)tolower((unsigned char)q[i]);   // a query: its letters, any case
	low[i] = '\0';
	snprintf(key, sizeof(key), "%d|%s", lobby, low);
	QWLA_CacheGet(&kc_cands, key, va("/api/custom/%d/invite-candidates?q=%s", lobby, QWLA_UrlName(enc, sizeof(enc), low)), out);
}

void QWL_API_CustomInvites(qwl_cl_pends_t *out)
{
	QWLA_CacheGet(&kc_pends, "me", CL_PENDING, out);
}

// kc's held snapshot for key asked for again. Under qwla_mutex.
static void CL_StaleLocked(qwla_cache_t *kc, const char *key)
{
	qwla_slot_t *s = QWLA_CacheFind(kc, key);
	if (s) QWLA_CacheEdited(s, true);
}

// ---------------------------------------------------------------------------
// the changes: one at a time, in order; the lobby (and who you'd invite)
// fetched again after each

typedef struct {
	char  method[8];
	char  path[96];
	char *body;   // malloc'd JSON, or NULL ({})
	int   sess;   // the account it's for (qwla_session_gen)
} cl_act_t;

static cl_act_t         cl_acts[CL_ACTS];   // qwla_mutex, as is everything down to cl_outcome_sess
static int              cl_act_head, cl_act_n;
static qbool            cl_act_running;
static qwl_cl_outcome_t cl_outcome;
static int              cl_outcome_sess;

// The outcome reset when it's the last account's. Under qwla_mutex.
static void CL_OutcomeOwnLocked(void)
{
	if (cl_outcome_sess == qwla_session_gen) return;
	memset(&cl_outcome, 0, sizeof(cl_outcome));
	cl_outcome_sess = qwla_session_gen;
}

static int CL_Act_Job(void *p)
{
	static char buf[QWLA_RESP_MAX];   // (one at a time: cl_act_running)
	(void)p;
	for (;;) {
		qwla_buf_t out = { buf, 0, sizeof(buf) };
		cl_act_t a;
		char err[160];
		const char *body;
		long status;
		SDL_LockMutex(qwla_mutex);
		if (!cl_act_n) { cl_act_running = false; SDL_UnlockMutex(qwla_mutex); return 0; }
		a = cl_acts[cl_act_head];
		cl_acts[cl_act_head].body = NULL;   // (the job's now: freed below)
		cl_act_head = (cl_act_head + 1) % CL_ACTS;
		cl_act_n--;
		SDL_UnlockMutex(qwla_mutex);
		body = a.body ? a.body : strcmp(a.method, "DELETE") ? "{}" : NULL;   // (a POST or PATCH always carries one)
		status = QWLA_Request(a.method, a.path, body, true, &out, NULL, err, sizeof(err));
		SDL_LockMutex(qwla_mutex);
		if (a.sess == qwla_session_gen) {   // (signed out, or in as someone else, meanwhile: not theirs)
			CL_OutcomeOwnLocked();
			cl_outcome.busy = max(0, cl_outcome.busy - 1);
			if (status != 200) {
				if (status > 0) QWLA_Error(status, buf, cl_outcome.error, sizeof(cl_outcome.error));
				else strlcpy(cl_outcome.error, err, sizeof(cl_outcome.error));
				cl_outcome.error_gen++;
			}
			CL_StaleLocked(&kc_lobby, "me");
			CL_StaleLocked(&kc_pends, "me");
			{   // who you'd invite: every query held (their reasons moved)
				int i;
				for (i = 0; i < QWLA_CACHE_SLOTS; i++) if (kc_cands.slot[i].data) QWLA_CacheEdited(&kc_cands.slot[i], true);
			}
		}
		SDL_UnlockMutex(qwla_mutex);
		free(a.body);
	}
}

// A change queued (body: malloc'd JSON or NULL; taken over). Main thread.
static void CL_Act(const char *method, const char *path, char *body)
{
	cl_act_t *a;
	SDL_LockMutex(qwla_mutex);
	CL_OutcomeOwnLocked();
	if (!qwla_session[0] || cl_act_n == CL_ACTS || strlen(path) >= sizeof(a->path)) {   // (a path cut would be another one: refused)
		strlcpy(cl_outcome.error,
		        !qwla_session[0] ? "Sign in first." : cl_act_n == CL_ACTS ? "Too many requests at once - try again." : "Couldn't ask that.",
		        sizeof(cl_outcome.error));
		cl_outcome.error_gen++;
		SDL_UnlockMutex(qwla_mutex);
		free(body);
		return;
	}
	a = &cl_acts[(cl_act_head + cl_act_n) % CL_ACTS];
	strlcpy(a->method, method, sizeof(a->method));
	strlcpy(a->path, path, sizeof(a->path));
	a->body = body;
	a->sess = qwla_session_gen;
	cl_act_n++;
	cl_outcome.busy++;
	if (!cl_act_running) {
		if (QWLA_Submit(CL_Act_Job, NULL)) cl_act_running = true;
		else {   // no worker free: refused
			cl_act_n--;
			cl_outcome.busy--;
			a->body = NULL;
			free(body);
			strlcpy(cl_outcome.error, "Busy - try again.", sizeof(cl_outcome.error));
			cl_outcome.error_gen++;
		}
	}
	SDL_UnlockMutex(qwla_mutex);
}

// The JSON of o (taken over), malloc'd; NULL when o is.
static char *CL_Body(json_t *o)
{
	char *body = o ? json_dumps(o, JSON_COMPACT) : NULL;
	if (o) json_decref(o);
	return body;
}

static char *CL_UserBody(int user_id)
{
	return CL_Body(json_pack("{s:i}", "user_id", user_id));
}

void QWL_API_CustomCreate(void)              { CL_Act("POST", "/api/custom", CL_Body(json_pack("{s:n}", "region"))); }
void QWL_API_CustomLeave(int lobby)          { CL_Act("POST", va("/api/custom/%d/leave", lobby), NULL); }
void QWL_API_CustomClose(int lobby)          { CL_Act("POST", va("/api/custom/%d/close", lobby), NULL); }
void QWL_API_CustomStart(int lobby)          { CL_Act("POST", va("/api/custom/%d/start", lobby), NULL); }
void QWL_API_CustomAbort(int lobby)          { CL_Act("POST", va("/api/custom/%d/abort", lobby), NULL); }
void QWL_API_CustomKick(int lobby, int u)    { CL_Act("POST", va("/api/custom/%d/kick", lobby), CL_UserBody(u)); }
void QWL_API_CustomCaptain(int lobby, int u) { CL_Act("POST", va("/api/custom/%d/captain", lobby), CL_UserBody(u)); }
void QWL_API_CustomInvite(int lobby, int u)  { CL_Act("POST", va("/api/custom/%d/invites", lobby), CL_UserBody(u)); }
void QWL_API_CustomRevoke(int lobby, int id) { CL_Act("DELETE", va("/api/custom/%d/invites/%d", lobby, id), NULL); }
void QWL_API_CustomAccept(int id)            { CL_Act("POST", va("/api/custom/invites/%d/accept", id), NULL); }
void QWL_API_CustomDecline(int id)           { CL_Act("POST", va("/api/custom/invites/%d/decline", id), NULL); }

void QWL_API_CustomSeat(int lobby, int user_id, qwl_seat_t seat)
{
	static const char *const seats[] = { "bench", "team1", "team2" };
	if ((unsigned)seat > QWL_SEAT_TEAM2) return;
	CL_Act("POST", va("/api/custom/%d/seat", lobby), CL_Body(json_pack("{s:i, s:s}", "user_id", user_id, "seat", seats[seat])));
}

// The patch's map list (and, with them, its bans) into o.
static void CL_PatchMaps(json_t *o, const qwl_cl_patch_t *p)
{
	json_t *maps = json_array(), *bans = (p->set & QWL_CLP_BANS) ? json_object() : NULL;
	int i, n = bound(0, p->map_n, QWL_CL_MAPS);
	for (i = 0; i < n; i++) {
		if (p->set & QWL_CLP_MAPS) json_array_append_new(maps, json_string(p->maps[i]));
		if (bans) json_object_set_new(bans, p->maps[i], json_integer(p->bans[i] & (QWL_CL_BAN_GL | QWL_CL_BAN_LG)));
	}
	if (p->set & QWL_CLP_MAPS) json_object_set_new(o, "map_list", maps);
	else json_decref(maps);
	if (bans) json_object_set_new(o, "map_bans", bans);
}

void QWL_API_CustomPatch(int lobby, const qwl_cl_patch_t *p)
{
	json_t *o = json_object();
	if (!o) return;
	if (p->set & QWL_CLP_MODE) json_object_set_new(o, "mode", json_string(p->mode));
	if (p->set & (QWL_CLP_MAPS | QWL_CLP_BANS)) CL_PatchMaps(o, p);
	if (p->set & QWL_CLP_FORMAT) json_object_set_new(o, "series_format", json_string(p->playall ? "fixed" : "bestof"));
	if (p->set & QWL_CLP_REGION) json_object_set_new(o, "region", json_string(p->region));
	if (p->set & QWL_CLP_ANTILAG) json_object_set_new(o, "antilag", json_boolean(p->antilag));
	CL_Act("PATCH", va("/api/custom/%d", lobby), CL_Body(o));
}

qwl_cl_outcome_t QWL_API_CustomOutcome(void)
{
	qwl_cl_outcome_t r;
	SDL_LockMutex(qwla_mutex);
	CL_OutcomeOwnLocked();
	r = cl_outcome;
	SDL_UnlockMutex(qwla_mutex);
	return r;
}

// ---------------------------------------------------------------------------
// the event stream's word, the presence beat (main thread)

void QWLA_CustomEvent(const char *type, const char *data)
{
	qbool lobby = !strcmp(type, "custom_lobby_updated"), removed = !strcmp(type, "custom_removed");
	qbool invites = !strcmp(type, "custom_invite_received") || !strcmp(type, "custom_invite_revoked");
	char reason[sizeof(cl_outcome.removed)];
	if (!lobby && !removed && !invites) return;
	if (removed) {   // (read before the lock: nothing long held under it)
		json_t *root = json_loads(data, 0, NULL);
		QWLA_CopyStr(root, "reason", reason, sizeof(reason));
		if (root) json_decref(root);
	}
	SDL_LockMutex(qwla_mutex);
	if (removed) {
		CL_OutcomeOwnLocked();
		strlcpy(cl_outcome.removed, reason, sizeof(cl_outcome.removed));
		cl_outcome.removed_gen++;
	}
	if (lobby || removed) CL_StaleLocked(&kc_lobby, "me");
	if (invites) CL_StaleLocked(&kc_pends, "me");
	SDL_UnlockMutex(qwla_mutex);
}

void QWLA_CustomLive(qbool live)
{
	SDL_LockMutex(qwla_mutex);
	kc_lobby.fresh = live ? CL_LIVE_SEC : CL_POLL_SEC;
	kc_pends.fresh = live ? CL_PEND_LIVE : CL_PEND_POLL;
	if (live) {   // (what changed while it was down wasn't heard)
		CL_StaleLocked(&kc_lobby, "me");
		CL_StaleLocked(&kc_pends, "me");
	}
	SDL_UnlockMutex(qwla_mutex);
}

void QWLA_CustomFrame(void)
{
	static double beat_at = -1000;
	static int    beat_lobby, round_seen;
	double now = Sys_DoubleTime();
	int lobby = 0, round = 0;
	SDL_LockMutex(qwla_mutex);
	if (qwla_session[0]) {
		qwla_slot_t *s = QWLA_CacheWant(&kc_lobby, "me", CL_MINE);   // known whatever page is up
		const qwl_custom_t *L = (const qwl_custom_t *)s->data;
		if (L && L->state == QWL_LADDER_READY) {
			if (L->status == QWL_CL_OPEN) lobby = L->id;
			if (L->status == QWL_CL_IN_ROUND) round = L->session_id;
		}
		QWLA_CacheWant(&kc_pends, "me", CL_PENDING);   // (an invite toasts whatever page is up)
	}
	SDL_UnlockMutex(qwla_mutex);
	if (lobby && (lobby != beat_lobby || now - beat_at > CL_BEAT_SEC)) {
		QWLA_Fire("POST", va("/api/custom/%d/heartbeat", lobby), NULL, NULL);
		beat_lobby = lobby;
		beat_at = now;
	}
	if (round && round != round_seen) QWLA_MatchmakingDue();   // a round began: its match found now
	round_seen = round;
}

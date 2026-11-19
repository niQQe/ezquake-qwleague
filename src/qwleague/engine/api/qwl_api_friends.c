/*
QWLeague API client: friends: the list, the requests to you, finding a player
by name and asking them, accepting, declining, removing. The client's shape
and the shared machinery: qwl_api_internal.h.
*/

#include "quakedef.h"
#include "qwl_api.h"
#include "qwl_api_internal.h"
#include "qwl_host.h"

static void Parse_Friends(json_t *r, void *out)
{
	qwl_friends_t *F = (qwl_friends_t *)out;
	json_t *e;
	size_t i;
	json_array_foreach(json_object_get(r, "items"), i, e) {
		qwl_friend_t *o;
		if (F->count >= QWL_FRIENDS_MAX) { QWL_TableFull("friends (QWL_FRIENDS_MAX)", QWL_FRIENDS_MAX); break; }
		o = &F->items[F->count++];
		o->user_id = QWLA_JInt(e, "user_id");
		QWLA_CopyStr(e, "username", o->username, sizeof(o->username));
		QWLA_CopyStr(e, "avatar_id", o->avatar, sizeof(o->avatar));
		o->elo = QWLA_JInt(e, "elo");
		o->online = json_is_true(json_object_get(e, "online"));
		o->away = json_is_true(json_object_get(e, "away"));
		o->in_game = json_is_true(json_object_get(e, "in_game"));
		o->queueing = json_is_true(json_object_get(e, "queueing"));
		QWLA_CopyStr(e, "game_mode", o->game_mode, sizeof(o->game_mode));
		QWLA_CopyStr(e, "game_kind", o->game_kind, sizeof(o->game_kind));
		QWLA_CopyStr(e, "queue_modes", o->queue_modes, sizeof(o->queue_modes));
	}
}

static void Parse_FReqs(json_t *r, void *out)
{
	qwl_freqs_t *R = (qwl_freqs_t *)out;
	json_t *e, *v;
	size_t i;
	json_array_foreach(json_object_get(r, "items"), i, e) {
		qwl_freq_t *o;
		json_t *from = json_object_get(e, "from");
		if (R->count >= QWL_FREQ_MAX) { QWL_TableFull("friend requests (QWL_FREQ_MAX)", QWL_FREQ_MAX); break; }
		o = &R->items[R->count++];
		o->id = QWLA_JInt(e, "id");
		v = json_object_get(e, "created_at");
		o->created_at = json_is_number(v) ? json_number_value(v) : 0;
		if (!json_is_object(from)) continue;
		QWLA_CopyStr(from, "username", o->username, sizeof(o->username));
		QWLA_CopyStr(from, "avatar_id", o->avatar, sizeof(o->avatar));
	}
}

static void Parse_Find(json_t *r, void *out)
{
	qwl_find_t *F = (qwl_find_t *)out;
	json_t *e;
	size_t i;
	json_array_foreach(json_object_get(r, "items"), i, e) {
		if (F->count >= QWL_FIND_MAX) { QWL_TableFull("players found (QWL_FIND_MAX)", QWL_FIND_MAX); break; }
		if (json_is_string(e)) strlcpy(F->names[F->count++], json_string_value(e), sizeof(F->names[0]));
	}
}

// How fresh the lists are kept: polled while the event stream is down, and
// with it up only a slow refresh behind its word (QWLA_FriendsLive).
#define FRIENDS_POLL_SEC   10
#define FRIENDS_LIVE_SEC   30   // (no event says a friend's game began: this is how late that can show)
#define REQUESTS_POLL_SEC  15
#define REQUESTS_LIVE_SEC  60

static qwla_cache_t kc_friends = QWLA_CACHE_ME(qwl_friends_t, Parse_Friends, FRIENDS_POLL_SEC);
static qwla_cache_t kc_freqs   = QWLA_CACHE_ME(qwl_freqs_t, Parse_FReqs, REQUESTS_POLL_SEC);
static qwla_cache_t kc_find    = QWLA_CACHE_LIVE(qwl_find_t, Parse_Find, 10);

void QWL_API_Friends(qwl_friends_t *out)
{
	QWLA_CacheGet(&kc_friends, "me", "/api/friends", out);
}

void QWL_API_FriendRequests(qwl_freqs_t *out)
{
	QWLA_CacheGet(&kc_freqs, "me", "/api/friends/requests", out);
}

void QWL_API_FindPlayers(const char *q, qwl_find_t *out)
{
	char key[96], en[3 * sizeof(key)], path[sizeof(en) + 64];
	int i;
	for (i = 0; i < (int)sizeof(key) - 1 && q[i]; i++) key[i] = tolower((unsigned char)q[i]);   // a query: its letters, any case
	key[i] = '\0';
	snprintf(path, sizeof(path), "/api/players/search?q=%s&limit=%d", QWLA_UrlName(en, sizeof(en), key), QWL_FIND_MAX);
	QWLA_CacheGet(&kc_find, key, path, out);
}

// ---------------------------------------------------------------------------
// the event stream's word (qwl_api_events.c; main thread)

// kc's snapshot asked for again (when one is held: none means nobody's
// looking, and the first look fetches it anyway).
static void Stale(qwla_cache_t *kc)
{
	qwla_slot_t *s;
	SDL_LockMutex(qwla_mutex);
	if ((s = QWLA_CacheFind(kc, "me")) != NULL) QWLA_CacheEdited(s, true);
	SDL_UnlockMutex(qwla_mutex);
}

void QWLA_FriendsStale(void)        { Stale(&kc_friends); }
void QWLA_FriendRequestsStale(void) { Stale(&kc_freqs); }

void QWLA_FriendsLive(qbool live)
{
	SDL_LockMutex(qwla_mutex);
	kc_friends.fresh = live ? FRIENDS_LIVE_SEC : FRIENDS_POLL_SEC;
	kc_freqs.fresh = live ? REQUESTS_LIVE_SEC : REQUESTS_POLL_SEC;
	SDL_UnlockMutex(qwla_mutex);
}

void QWLA_FriendName(int user_id, char *dst, size_t n)
{
	qwla_slot_t *s = QWLA_CacheFind(&kc_friends, "me");
	const qwl_friends_t *F = s ? (const qwl_friends_t *)s->data : NULL;
	int i;
	dst[0] = '\0';
	for (i = 0; F && i < F->count; i++) {
		if (F->items[i].user_id == user_id) {
			QWLA_CopyText(F->items[i].username, dst, n);
			return;
		}
	}
}

// ---------------------------------------------------------------------------
// changes: the snapshot first (under mutex), then the request

static void Friends_Drop(int user_id)
{
	qwla_slot_t *s;
	qwl_friends_t *F;
	int i;
	SDL_LockMutex(qwla_mutex);
	if ((s = QWLA_CacheFind(&kc_friends, "me")) != NULL) {
		F = (qwl_friends_t *)s->data;
		for (i = 0; i < F->count && F->items[i].user_id != user_id; i++) {}
		if (i < F->count) {
			memmove(&F->items[i], &F->items[i + 1], (F->count - i - 1) * sizeof(F->items[0]));
			F->count--;
			QWLA_CacheEdited(s, false);
		}
	}
	SDL_UnlockMutex(qwla_mutex);
}

// A request answered: out of the list here; the friends asked for again (an
// accepted one is among them now).
static void FReqs_Drop(int id)
{
	qwla_slot_t *s;
	qwl_freqs_t *R;
	int i;
	SDL_LockMutex(qwla_mutex);
	if ((s = QWLA_CacheFind(&kc_freqs, "me")) != NULL) {
		R = (qwl_freqs_t *)s->data;
		for (i = 0; i < R->count && R->items[i].id != id; i++) {}
		if (i < R->count) {
			memmove(&R->items[i], &R->items[i + 1], (R->count - i - 1) * sizeof(R->items[0]));
			R->count--;
		}
		QWLA_CacheEdited(s, false);
	}
	SDL_UnlockMutex(qwla_mutex);
}

void QWL_API_FriendRemove(int user_id)
{
	Friends_Drop(user_id);
	QWLA_Fire("DELETE", va("/api/friends/%d", user_id), &kc_friends, "me");
}

void QWL_API_FriendAccept(int id)
{
	FReqs_Drop(id);
	QWLA_Fire("POST", va("/api/friends/requests/%d/accept", id), &kc_friends, "me");
}

void QWL_API_FriendDecline(int id)
{
	FReqs_Drop(id);
	QWLA_Fire("POST", va("/api/friends/requests/%d/decline", id), &kc_freqs, "me");
}

// ---------------------------------------------------------------------------
// asking someone: its answer is wanted (sent, befriended, or why not)

static qwl_fadd_t friend_ask;        // a friend asked for: qwla_mutex...
static int        friend_ask_sess;   // ...and the account it's for (qwla_session_gen)

typedef struct { int sess; char *body; } fadd_args_t;   // body: malloc'd (json_dumps)

static int FriendAdd_Job(void *p)
{
	fadd_args_t *a = (fadd_args_t *)p;
	char buf[1024], err[160];
	qwla_buf_t out = { buf, 0, sizeof(buf) };
	long status = QWLA_Request("POST", "/api/friends/request", a->body, true, &out, NULL, err, sizeof(err));
	json_t *root = status == 200 ? json_loads(buf, 0, NULL) : NULL;
	qwla_slot_t *s;
	SDL_LockMutex(qwla_mutex);
	if (a->sess == qwla_session_gen) {   // (signed out, or in as someone else, meanwhile: not theirs)
		if (root) {
			friend_ask.state = QWL_FADD_SENT;
			friend_ask.befriended = json_is_true(json_object_get(root, "befriended"));
			if (friend_ask.befriended && (s = QWLA_CacheFind(&kc_friends, "me")) != NULL) QWLA_CacheEdited(s, true);   // they're in the list now
		}
		else {
			friend_ask.state = QWL_FADD_FAILED;
			if (status > 0) QWLA_Error(status, buf, friend_ask.error, sizeof(friend_ask.error));
			else strlcpy(friend_ask.error, err, sizeof(friend_ask.error));
		}
		friend_ask.gen = ++qwla_snap_gen;
	}
	SDL_UnlockMutex(qwla_mutex);
	if (root) json_decref(root);
	free(a->body);
	free(a);
	return 0;
}

void QWL_API_FriendAdd(const char *username)
{
	json_t *o = json_pack("{s:s}", "username", username);
	fadd_args_t *a = (fadd_args_t *)malloc(sizeof(*a));
	char *body = o ? json_dumps(o, JSON_COMPACT) : NULL;
	if (o) json_decref(o);
	if (!body || !a) {
		free(body);
		free(a);
		return;
	}
	a->body = body;
	SDL_LockMutex(qwla_mutex);
	a->sess = friend_ask_sess = qwla_session_gen;
	friend_ask.state = QWL_FADD_BUSY;
	friend_ask.befriended = false;
	friend_ask.error[0] = '\0';
	strlcpy(friend_ask.username, username, sizeof(friend_ask.username));
	friend_ask.gen = ++qwla_snap_gen;
	SDL_UnlockMutex(qwla_mutex);
	if (!QWLA_Submit(FriendAdd_Job, a)) {
		free(body);
		free(a);
		SDL_LockMutex(qwla_mutex);
		friend_ask.state = QWL_FADD_FAILED;
		strlcpy(friend_ask.error, "Busy - try again.", sizeof(friend_ask.error));
		friend_ask.gen = ++qwla_snap_gen;
		SDL_UnlockMutex(qwla_mutex);
	}
}

qwl_fadd_t QWL_API_FriendAddResult(void)
{
	qwl_fadd_t r;
	SDL_LockMutex(qwla_mutex);
	r = friend_ask;
	if (friend_ask_sess != qwla_session_gen) {   // the last account's: none (gen kept: a copy can tell it changed)
		memset(&r, 0, sizeof(r));
		r.gen = friend_ask.gen;
	}
	SDL_UnlockMutex(qwla_mutex);
	return r;
}

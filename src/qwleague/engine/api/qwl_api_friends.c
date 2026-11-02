/*
QWLeague API client: friends: the list, the requests to you, finding a player
by name and asking them, accepting, declining, removing. The client's shape
and the shared machinery: qwl_api_internal.h.
*/

#include "quakedef.h"
#include "qwl_api.h"
#include "qwl_api_internal.h"

static void Parse_Friends(json_t *r, void *out)
{
	qwl_friends_t *F = (qwl_friends_t *)out;
	json_t *e;
	size_t i;
	json_array_foreach(json_object_get(r, "items"), i, e) {
		qwl_friend_t *o;
		if (F->count >= QWL_FRIENDS_MAX) break;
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
		if (R->count >= QWL_FREQ_MAX) break;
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
		if (F->count >= QWL_FIND_MAX) break;
		if (json_is_string(e)) strlcpy(F->names[F->count++], json_string_value(e), sizeof(F->names[0]));
	}
}

static qwla_cache_t kc_friends = QWLA_CACHE_LIVE(qwl_friends_t, Parse_Friends, 10);
static qwla_cache_t kc_freqs   = QWLA_CACHE_LIVE(qwl_freqs_t, Parse_FReqs, 15);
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
	char key[96], en[160];
	int i;
	for (i = 0; q[i] && i < (int)sizeof(key) - 1; i++) key[i] = tolower((unsigned char)q[i]);   // a query: its letters, any case
	key[i] = '\0';
	QWLA_UrlName(en, sizeof(en), key);
	QWLA_CacheGet(&kc_find, key, va("/api/players/search?q=%s&limit=%d", en, QWL_FIND_MAX), out);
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
	QWLA_Fire("DELETE", va("/api/friends/%d", user_id), NULL, &kc_friends, "me");
}

void QWL_API_FriendAccept(int id)
{
	FReqs_Drop(id);
	QWLA_Fire("POST", va("/api/friends/requests/%d/accept", id), NULL, &kc_friends, "me");
}

void QWL_API_FriendDecline(int id)
{
	FReqs_Drop(id);
	QWLA_Fire("POST", va("/api/friends/requests/%d/decline", id), NULL, &kc_freqs, "me");
}

// ---------------------------------------------------------------------------
// asking someone: its answer is wanted (sent, befriended, or why not)

static qwl_fadd_t fadd;   // qwla_mutex

static int FriendAdd_Job(void *p)
{
	char *body = (char *)p, buf[1024], err[160];
	qwla_buf_t out = { buf, 0, sizeof(buf) };
	long status = QWLA_Request("POST", "/api/friends/request", body, true, &out, NULL, err, sizeof(err));
	json_t *root = status == 200 ? json_loads(buf, 0, NULL) : NULL;
	qwla_slot_t *s;
	SDL_LockMutex(qwla_mutex);
	if (root) {
		fadd.state = QWL_FADD_SENT;
		fadd.befriended = json_is_true(json_object_get(root, "befriended"));
		if (fadd.befriended && (s = QWLA_CacheFind(&kc_friends, "me")) != NULL) QWLA_CacheEdited(s, true);   // they're in the list now
	}
	else {
		fadd.state = QWL_FADD_FAILED;
		if (status > 0) QWLA_Error(status, buf, fadd.error, sizeof(fadd.error));
		else strlcpy(fadd.error, err, sizeof(fadd.error));
	}
	fadd.gen = ++qwla_snap_gen;
	SDL_UnlockMutex(qwla_mutex);
	if (root) json_decref(root);
	free(body);
	return 0;
}

void QWL_API_FriendAdd(const char *username)
{
	json_t *o = json_pack("{s:s}", "username", username);
	char *body = o ? json_dumps(o, JSON_COMPACT) : NULL;
	if (o) json_decref(o);
	if (!body) return;
	SDL_LockMutex(qwla_mutex);
	fadd.state = QWL_FADD_BUSY;
	fadd.befriended = false;
	fadd.error[0] = '\0';
	strlcpy(fadd.username, username, sizeof(fadd.username));
	fadd.gen = ++qwla_snap_gen;
	SDL_UnlockMutex(qwla_mutex);
	if (!QWLA_Submit(FriendAdd_Job, body)) {
		free(body);
		SDL_LockMutex(qwla_mutex);
		fadd.state = QWL_FADD_FAILED;
		strlcpy(fadd.error, "Busy - try again.", sizeof(fadd.error));
		fadd.gen = ++qwla_snap_gen;
		SDL_UnlockMutex(qwla_mutex);
	}
}

qwl_fadd_t QWL_API_FriendAddResult(void)
{
	qwl_fadd_t r;
	SDL_LockMutex(qwla_mutex);
	r = fadd;
	SDL_UnlockMutex(qwla_mutex);
	return r;
}

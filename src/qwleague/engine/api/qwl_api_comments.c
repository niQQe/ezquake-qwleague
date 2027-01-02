/*
QWLeague API client: a match report's comments, the website's thread
(routers/comments.py). The thread is a keyed snapshot (qwl_api_cache.c) of
GET /api/matches/<id>/comments, fetched again each minute while it's read;
posting, deleting, reacting and voting go through an ordered change queue
(qwl_api_act.c) whose every answer asks for the thread again. A reaction or
a vote is shown at once in the thread held, its refetch held till it lands.

The server tells every stream when any thread changes (match_comments_updated
{match_id}, to everyone): only the report being read is fetched again for
it, and no sooner than CM_REFETCH_SEC after its last, so a busy thread is a
fetch every couple of seconds at most, never one an event.
*/

#include "quakedef.h"
#include "qwl_api.h"
#include "qwl_api_internal.h"
#include "qwl_host.h"   // QWL_TableFull

#include <jansson.h>
#include <limits.h>

#define CM_REFETCH_SEC 2.0   // the open thread fetched again for an event no sooner than this after the last

const qwl_emoji_t qwl_emoji[QWL_EMOJI] = {
	{ "grin", "\xF0\x9F\x98\x80" }, { "joy", "\xF0\x9F\x98\x82" }, { "rofl", "\xF0\x9F\xA4\xA3" },
	{ "sweat_smile", "\xF0\x9F\x98\x85" }, { "wink", "\xF0\x9F\x98\x89" }, { "cool", "\xF0\x9F\x98\x8E" },
	{ "thinking", "\xF0\x9F\xA4\x94" }, { "upside_down", "\xF0\x9F\x99\x83" }, { "wow", "\xF0\x9F\x98\xAE" },
	{ "scream", "\xF0\x9F\x98\xB1" }, { "mind_blown", "\xF0\x9F\xA4\xAF" }, { "sob", "\xF0\x9F\x98\xAD" },
	{ "smiling_tear", "\xF0\x9F\xA5\xB2" }, { "triumph", "\xF0\x9F\x98\xA4" }, { "rage", "\xF0\x9F\x98\xA1" },
	{ "sleeping", "\xF0\x9F\x98\xB4" }, { "thumbsup", "\xF0\x9F\x91\x8D" }, { "thumbsdown", "\xF0\x9F\x91\x8E" },
	{ "clap", "\xF0\x9F\x91\x8F" }, { "raised_hands", "\xF0\x9F\x99\x8C" }, { "handshake", "\xF0\x9F\xA4\x9D" },
	{ "muscle", "\xF0\x9F\x92\xAA" }, { "pray", "\xF0\x9F\x99\x8F" }, { "eyes", "\xF0\x9F\x91\x80" },
	{ "fire", "\xF0\x9F\x94\xA5" }, { "skull", "\xF0\x9F\x92\x80" }, { "poop", "\xF0\x9F\x92\xA9" },
	{ "dart", "\xF0\x9F\x8E\xAF" }, { "boom", "\xF0\x9F\x92\xA5" }, { "goat", "\xF0\x9F\x90\x90" },
	{ "clown", "\xF0\x9F\xA4\xA1" }, { "imp", "\xF0\x9F\x98\x88" }, { "axe", "\xF0\x9F\xAA\x93" },
	{ "gun", "\xF0\x9F\x94\xAB" }, { "bomb", "\xF0\x9F\x92\xA3" }, { "rocket", "\xF0\x9F\x9A\x80" },
	{ "zap", "\xE2\x9A\xA1" }, { "shield", "\xF0\x9F\x9B\xA1\xEF\xB8\x8F" }, { "blood", "\xF0\x9F\xA9\xB8" },
	{ "gamepad", "\xF0\x9F\x8E\xAE" }, { "trophy", "\xF0\x9F\x8F\x86" }, { "gold", "\xF0\x9F\xA5\x87" },
	{ "tada", "\xF0\x9F\x8E\x89" }, { "heart", "\xE2\x9D\xA4\xEF\xB8\x8F" }, { "broken_heart", "\xF0\x9F\x92\x94" },
	{ "sparkles", "\xE2\x9C\xA8" }, { "popcorn", "\xF0\x9F\x8D\xBF" }, { "salt", "\xF0\x9F\xA7\x82" },
	{ "peppe", "" }, { "linkbox", "" }, { "diehuman", "" },
	{ "leo", "" }, { "cryEyes", "" }, { "faceQuad", "" },
	{ "facePent", "" }, { "quad", "" },
};
typedef char cm_faces_fit[QWL_EMOJI - QWL_EMOJI_FACES == 8 ? 1 : -1];   // (the web's CUSTOM_EMOJI: eight)

static int    cm_open;           // the thread last asked for (main thread)
static qbool  cm_due;            // ...the server said it changed since
static double cm_marked = -100;  // ...when it was last marked to be fetched again

// qwl_emoji[i] (0 <= i < QWL_EMOJI) as the server has a reaction: its glyph, a face's code.
static const char *Cm_Wire(int i)
{
	return qwl_emoji[i].glyph[0] ? qwl_emoji[i].glyph : qwl_emoji[i].code;
}

// A reaction's id as the server has it: its index in qwl_emoji, -1 one the
// client doesn't know.
static int Cm_Emoji(const char *id)
{
	int i;
	for (i = 0; id && i < QWL_EMOJI; i++) {
		if (!strcmp(id, Cm_Wire(i))) return i;
	}
	return -1;
}

// Its reactions: a count each it knows (held at SHRT_MAX), and yours.
static void Parse_Reactions(json_t *e, qwl_comment_t *o)
{
	json_t *rx = json_object_get(e, "reactions"), *v;
	const char *k;
	int i;
	o->my_rx = (signed char)Cm_Emoji(json_string_value(json_object_get(e, "my_reaction")));
	if (!json_is_object(rx)) return;
	json_object_foreach(rx, k, v) {
		if ((i = Cm_Emoji(k)) >= 0) o->rx[i] = (short)bound(0, QWLA_JIntOr(v, 0), SHRT_MAX);
	}
}

// One comment: its id positive and its body a string that fits whole, empty
// only when it's a deleted placeholder (kept for the replies under it: no
// body, no author); anything else dropped (false). Its author none when it's
// gone.
static qbool Parse_Comment(json_t *e, qwl_comment_t *o)
{
	json_t *a = json_object_get(e, "author");
	const char *body = json_string_value(json_object_get(e, "body"));
	o->id = QWLA_JInt(e, "id");
	o->deleted = QWLA_JFlag(e, "deleted");
	if (o->id <= 0 || !body || (!body[0] && !o->deleted) || strlen(body) >= sizeof(o->body)) return false;
	strlcpy(o->body, o->deleted ? "" : body, sizeof(o->body));
	o->at = json_number_value(json_object_get(e, "created_at"));
	o->can_delete = QWLA_JFlag(e, "can_delete");
	o->parent_id = max(0, QWLA_JIntOr(json_object_get(e, "parent_id"), 0));
	o->score = QWLA_JInt(e, "score");
	o->my_vote = (signed char)bound(-1, QWLA_JInt(e, "my_vote"), 1);
	Parse_Reactions(e, o);
	if (json_is_object(a) && !o->deleted) {
		o->user_id = QWLA_JInt(a, "user_id");
		QWLA_CopyStr(a, "username", o->who, sizeof(o->who));
		QWLA_CopyStr(a, "avatar_id", o->avatar, sizeof(o->avatar));
	}
	return true;
}

// Whether `id` is one of the first n already held (a thread walks replies by
// id: a second one with it, or one its own parent, would repeat it endlessly).
static qbool Comment_Held(const qwl_comments_t *t, int n, int id)
{
	int i;
	for (i = 0; i < n; i++) if (t->items[i].id == id) return true;
	return false;
}

static void Parse_Comments(json_t *r, void *out)
{
	qwl_comments_t *t = (qwl_comments_t *)out;
	json_t *list = json_object_get(r, "comments");
	size_t i, n, from;
	if (!json_is_array(list)) {
		t->state = QWL_LADDER_FAILED;
		return;
	}
	t->closed = QWLA_JFlag(r, "closed");
	n = json_array_size(list);
	if (n > QWL_COMMENTS_MAX) QWL_TableFull("a match's comments (QWL_COMMENTS_MAX)", QWL_COMMENTS_MAX);
	from = n > QWL_COMMENTS_MAX ? n - QWL_COMMENTS_MAX : 0;   // (the latest kept)
	for (i = from; i < n; i++) {
		qwl_comment_t *c = &t->items[t->count];
		if (Parse_Comment(json_array_get(list, i), c) && c->parent_id != c->id && !Comment_Held(t, t->count, c->id)) t->count++;
		else memset(c, 0, sizeof(*c));   // (nothing of a dropped one left in the slot for the next)
	}
	t->total = (int)min(n, (size_t)INT_MAX);
}

static qwla_cache_t kc_comments = QWLA_CACHE_ME(qwl_comments_t, Parse_Comments, 60);

static void Cm_Key(int match_id, char *key, size_t n)
{
	snprintf(key, n, "comments|%d", match_id);
}

void QWL_API_MatchComments(int match_id, qwl_comments_t *out)
{
	char key[96], path[64];
	double now = Sys_DoubleTime();
	qwla_slot_t *s;
	if (match_id != cm_open) cm_due = false;
	cm_open = match_id;
	Cm_Key(match_id, key, sizeof(key));
	if (cm_due && now - cm_marked >= CM_REFETCH_SEC) {
		SDL_LockMutex(qwla_mutex);
		if ((s = QWLA_CacheFind(&kc_comments, key)) != NULL) QWLA_CacheEdited(s, true);
		SDL_UnlockMutex(qwla_mutex);
		cm_due = false;
		cm_marked = now;
	}
	snprintf(path, sizeof(path), "/api/matches/%d/comments", match_id);
	QWLA_CacheGet(&kc_comments, match_id > 0 ? key : "", path, out);
}

void QWLA_CommentsEvent(const char *data)
{
	json_t *root = json_loads(data, 0, NULL);
	if (!root) return;
	if (cm_open > 0 && QWLA_JInt(root, "match_id") == cm_open) cm_due = true;
	json_decref(root);
}

// ---------------------------------------------------------------------------
// the changes: one at a time, in order (qwla_actq_t)

// After each answer: the threads held, asked for again. Under qwla_mutex.
static void Cm_Done(void)
{
	int i;
	for (i = 0; i < QWLA_CACHE_SLOTS; i++) {
		if (kc_comments.slot[i].data) QWLA_CacheEdited(&kc_comments.slot[i], true);
	}
}

static qwla_actq_t cm_q = QWLA_ACTQ(Cm_Done);

qbool QWL_API_CommentPost(int match_id, int parent_id, const char *text)
{
	char body[QWL_COMMENT_TEXT], path[64], *json;
	qbool in;
	if (match_id <= 0 || !QWLA_BodyText(text, QWL_COMMENT_LEN, body, sizeof(body))) return false;
	SDL_LockMutex(qwla_mutex);
	in = qwla_session[0] != '\0';
	SDL_UnlockMutex(qwla_mutex);
	if (!in) return false;
	snprintf(path, sizeof(path), "/api/matches/%d/comments", match_id);
	json = QWLA_Body(parent_id > 0 ? json_pack("{s:s, s:i}", "body", body, "parent_id", parent_id)
	                               : json_pack("{s:s}", "body", body));
	if (!json) {
		QWLA_ActRefuse(&cm_q, "Couldn't post that.");
		return false;
	}
	return QWLA_Act(&cm_q, "POST", path, json);
}

void QWL_API_CommentDelete(int comment_id)
{
	char path[64];
	if (comment_id <= 0) return;
	snprintf(path, sizeof(path), "/api/comments/%d", comment_id);
	QWLA_Act(&cm_q, "DELETE", path, NULL);   // (nothing shown before it lands: nothing to undo)
}

// The thread held for match_id's comment_id (NULL: none held), its slot in *s. Under qwla_mutex.
static qwl_comment_t *Cm_Held(int match_id, int comment_id, qwla_slot_t **s)
{
	char key[96];
	qwl_comments_t *t;
	int i;
	Cm_Key(match_id, key, sizeof(key));
	if (!(*s = QWLA_CacheFind(&kc_comments, key)) || !(t = (qwl_comments_t *)(*s)->data)) return NULL;
	for (i = 0; i < t->count; i++) if (t->items[i].id == comment_id) return &t->items[i];
	return NULL;
}

// A reaction or vote queued (body malloc'd JSON or NULL, taken over), the
// thread held for match_id kept from a refetch till it lands: true when it's
// on its way. Main thread.
static qbool Cm_Send(int match_id, const char *method, const char *path, char *body)
{
	char key[96];
	qwla_hold_t hold;
	Cm_Key(match_id, key, sizeof(key));
	hold.kc = &kc_comments;
	hold.key = key;
	return QWLA_ActHeld(&cm_q, method, path, body, &hold);
}

// The thread held: your reaction on comment_id made emoji (-1: none), the
// counts with it. Under qwla_mutex.
static void Cm_ReactHeld(int match_id, int comment_id, int emoji)
{
	qwla_slot_t *s;
	qwl_comment_t *c = Cm_Held(match_id, comment_id, &s);
	if (!c) return;
	if (c->my_rx >= 0 && c->my_rx < QWL_EMOJI && c->rx[c->my_rx] > 0) c->rx[c->my_rx]--;
	c->my_rx = (signed char)emoji;
	if (emoji >= 0 && emoji < QWL_EMOJI && c->rx[emoji] < SHRT_MAX) c->rx[emoji]++;
	QWLA_CacheEdited(s, false);
}

void QWL_API_CommentReact(int match_id, int comment_id, int emoji)
{
	char path[64], *body = NULL;
	if (comment_id <= 0 || emoji < -1 || emoji >= QWL_EMOJI) return;
	snprintf(path, sizeof(path), "/api/comments/%d/reaction", comment_id);
	if (emoji >= 0 && !(body = QWLA_Body(json_pack("{s:s}", "emoji", Cm_Wire(emoji))))) {
		QWLA_ActRefuse(&cm_q, "Couldn't react to that.");
		return;
	}
	if (!Cm_Send(match_id, emoji < 0 ? "DELETE" : "PUT", path, body)) return;
	SDL_LockMutex(qwla_mutex);
	Cm_ReactHeld(match_id, comment_id, emoji);   // (shown at once; it sets yours, so the server's answer can't count it twice)
	SDL_UnlockMutex(qwla_mutex);
}

void QWL_API_CommentVote(int match_id, int comment_id, int vote)
{
	char path[64], *body;
	qwla_slot_t *s;
	qwl_comment_t *c;
	if (comment_id <= 0 || vote < -1 || vote > 1) return;
	snprintf(path, sizeof(path), "/api/comments/%d/vote", comment_id);
	if (!(body = QWLA_Body(json_pack("{s:i}", "value", vote)))) {
		QWLA_ActRefuse(&cm_q, "Couldn't vote on that.");
		return;
	}
	if (!Cm_Send(match_id, "PUT", path, body)) return;
	SDL_LockMutex(qwla_mutex);
	if ((c = Cm_Held(match_id, comment_id, &s)) != NULL && c->my_vote != vote) {   // (shown at once, the same way)
		c->score = QWLA_AddSat(c->score, vote - c->my_vote);
		c->my_vote = (signed char)vote;
		QWLA_CacheEdited(s, false);
	}
	SDL_UnlockMutex(qwla_mutex);
}

qwl_outcome_t QWL_API_CommentsOutcome(void)
{
	return QWLA_ActOutcome(&cm_q);
}

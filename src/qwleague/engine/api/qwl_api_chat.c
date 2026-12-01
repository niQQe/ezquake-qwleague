/*
QWLeague API client: direct messages. This session's conversations with
your friends, held in memory only — never in a file, a cvar or the cache —
and gone when the client closes or the account changes. Yours go out with
POST /api/chat/dm (shown at once as SENDING, then settled by its answer);
theirs, and your own sent from elsewhere (the website), come over the event
stream (qwl_api_events.c) as `dm` events. Every message carries a client id
the server remembers for a minute, so a retry of one whose answer was lost
is delivered once.

A match lobby's room too: what's said in the lobby of the session you're in
(POST /api/chat/lobby out, `lobby_chat` events in), held for that session
only. Its messages go only when said, never retried; the server's rate limit
is kept here as well, so a held-down ENTER is marked SLOW here, not sent.
The server's bucket is also the DMs', so a burst of DMs can still make the
room's next one SLOW (its 429). The rest of the client's shape:
qwl_api_internal.h.
*/

#include "quakedef.h"
#include "qwl_api.h"
#include "qwl_api_internal.h"
#include "qwl_sha256.h"

#include <jansson.h>
#include <time.h>

#define CHAT_PATH "/api/chat/dm"
#define ROOM_PATH "/api/chat/lobby"
#define ROOM_BURST   5.0      // the server's bucket (chat.py RATE_BURST, RATE_PER_SEC): a burst of this...
#define ROOM_PER_SEC 1.0      // ...then this many a second

typedef struct {
	int      peer_id;          // whose (0: the slot is free)
	char     peer[QWL_CHAT_NAME];
	int      unread, received;
	int      head, count;      // the ring: msgs[(head + i) % QWL_CHAT_MSGS], oldest first
	int      gen;              // bumped (qwla_snap_gen) on every change
	unsigned last;             // chat.tick when it last changed: the list's order, the quietest gives way
	qwl_chat_msg_t msgs[QWL_CHAT_MSGS];
} conv_t;

static struct {               // qwla_mutex, every field
	int      sess;             // the account it's for (qwla_session_gen)
	int      gen;              // the list's: bumped on any change
	unsigned tick;
	conv_t   conv[QWL_CHAT_PEERS];
} chat;

// ---------------------------------------------------------------------------
// the conversations (all under qwla_mutex)

// The account changed since they were made: the last one's are gone.
static void Chat_Own(void)
{
	if (chat.sess == qwla_session_gen) return;
	memset(chat.conv, 0, sizeof(chat.conv));
	chat.sess = qwla_session_gen;
	chat.gen = ++qwla_snap_gen;
}

static void Touch(conv_t *c)
{
	c->last = ++chat.tick;
	c->gen = chat.gen = ++qwla_snap_gen;
}

static conv_t *Conv_Find(int peer_id)
{
	int i;
	for (i = 0; i < QWL_CHAT_PEERS; i++) {
		if (chat.conv[i].peer_id == peer_id) return &chat.conv[i];
	}
	return NULL;
}

// peer_id's conversation, made when there's none: in a free slot, else in
// the quietest one's (dropped: the list is a window, as the header says). Its
// name kept fresh when one is given ("" keeps what it has).
static conv_t *Conv_Make(int peer_id, const char *peer)
{
	conv_t *c = Conv_Find(peer_id);
	int i;
	if (!c) {
		c = Conv_Find(0);
		if (!c) {
			for (c = &chat.conv[0], i = 1; i < QWL_CHAT_PEERS; i++) {
				if (chat.conv[i].last < c->last) c = &chat.conv[i];
			}
		}
		memset(c, 0, sizeof(*c));
		c->peer_id = peer_id;
	}
	if (peer[0]) QWLA_CopyText(peer, c->peer, sizeof(c->peer));
	return c;
}

static qwl_chat_msg_t *Msg_At(conv_t *c, int i)
{
	return &c->msgs[(c->head + i) % QWL_CHAT_MSGS];
}

// A message added last (the oldest dropped for room: a conversation is a
// window on the session, not its record).
static qwl_chat_msg_t *Msg_Push(conv_t *c, qwl_chat_status_t status, const char *client_id, const char *text)
{
	qwl_chat_msg_t *m;
	if (c->count == QWL_CHAT_MSGS) {
		c->head = (c->head + 1) % QWL_CHAT_MSGS;
		c->count--;
	}
	m = Msg_At(c, c->count++);
	memset(m, 0, sizeof(*m));
	m->status = status;
	m->at = (double)time(NULL);
	strlcpy(m->client_id, client_id, sizeof(m->client_id));
	strlcpy(m->text, text, sizeof(m->text));
	Touch(c);
	return m;
}

// Yours in c with client_id, NULL when there's none ("" matches none).
static qwl_chat_msg_t *Msg_Mine(conv_t *c, const char *client_id)
{
	int i;
	if (!client_id[0]) return NULL;
	for (i = c->count - 1; i >= 0; i--) {
		qwl_chat_msg_t *m = Msg_At(c, i);
		if (m->status != QWL_CHAT_IN && !strcmp(m->client_id, client_id)) return m;
	}
	return NULL;
}

// ---------------------------------------------------------------------------
// sending

typedef struct { int sess, peer_id; char client_id[QWL_CHAT_ID]; char *body; } send_args_t;   // body: malloc'd (json_dumps)

// A fresh client id: 32 hex digits off the OS's generator (unique across
// restarts too: the server dedupes on it for a minute). False when none came.
static qbool NewId(char *dst, size_t n)
{
	unsigned char raw[16];
	if (n < 2 * sizeof(raw) + 1 || !QWLA_RandomBytes(raw, sizeof(raw))) return false;
	QWL_Hex(raw, sizeof(raw), dst);
	return true;
}

// What the answer to a send says of it.
static qwl_chat_status_t Send_Outcome(long status, const char *body)
{
	json_t *root;
	const char *said;
	qwl_chat_status_t out = QWL_CHAT_FAILED;
	if (status == 429) return QWL_CHAT_SLOW;
	if (status == 409) return QWL_CHAT_GHOST;   // (the server's one 409 here: you're appearing offline)
	if (status != 200 || !(root = json_loads(body, 0, NULL))) return QWL_CHAT_FAILED;
	said = json_string_value(json_object_get(root, "status"));
	if (said && !strcmp(said, "delivered")) out = QWL_CHAT_SENT;
	else if (said && !strcmp(said, "offline")) out = QWL_CHAT_OFFLINE;
	json_decref(root);
	return out;
}

// A send's outcome onto its message, if it's still there and the account the
// same (a delivery the stream told of first stays SENT). Under qwla_mutex.
static void Send_Settle(int sess, int peer_id, const char *client_id, qwl_chat_status_t status)
{
	conv_t *c;
	qwl_chat_msg_t *m;
	if (sess != qwla_session_gen || chat.sess != sess) return;   // (signed out, or in as someone else, meanwhile)
	if (!(c = Conv_Find(peer_id)) || !(m = Msg_Mine(c, client_id)) || m->status == QWL_CHAT_SENT) return;
	m->status = status;
	c->gen = chat.gen = ++qwla_snap_gen;
}

static int Send_Job(void *p)
{
	send_args_t *a = (send_args_t *)p;
	char buf[512], err[QWL_ERROR_LEN];
	qwla_buf_t out = { buf, 0, sizeof(buf) };
	long status = QWLA_Request("POST", CHAT_PATH, a->body, true, &out, NULL, err, sizeof(err));
	qwl_chat_status_t outcome = Send_Outcome(status, buf);
	SDL_LockMutex(qwla_mutex);
	Send_Settle(a->sess, a->peer_id, a->client_id, outcome);
	SDL_UnlockMutex(qwla_mutex);
	free(a->body);
	free(a);
	return 0;
}

// The request for a message already shown SENDING: on a worker, its outcome
// settled there; failed at once when it can't be made or queued. Main thread.
static void Send_Submit(int sess, int peer_id, const char *client_id, const char *text)
{
	json_t *o = json_pack("{s:i, s:s, s:s}", "to", peer_id, "text", text, "client_id", client_id);
	send_args_t *a = (send_args_t *)malloc(sizeof(*a));
	char *body = o ? json_dumps(o, JSON_COMPACT) : NULL;
	if (o) json_decref(o);
	if (body && a) {
		a->sess = sess;
		a->peer_id = peer_id;
		strlcpy(a->client_id, client_id, sizeof(a->client_id));
		a->body = body;
		if (QWLA_Submit(Send_Job, a)) return;
	}
	free(body);
	free(a);
	SDL_LockMutex(qwla_mutex);
	Send_Settle(sess, peer_id, client_id, QWL_CHAT_FAILED);
	SDL_UnlockMutex(qwla_mutex);
}

qbool QWL_API_ChatSend(int peer_id, const char *peer, const char *text)
{
	char body[QWL_CHAT_TEXT], id[QWL_CHAT_ID];
	int sess;
	if (peer_id <= 0 || !QWLA_BodyText(text, QWL_CHAT_LEN, body, sizeof(body)) || !NewId(id, sizeof(id))) return false;
	SDL_LockMutex(qwla_mutex);
	if (!qwla_session[0]) {
		SDL_UnlockMutex(qwla_mutex);
		return false;
	}
	Chat_Own();
	Msg_Push(Conv_Make(peer_id, peer), QWL_CHAT_SENDING, id, body);
	sess = qwla_session_gen;
	SDL_UnlockMutex(qwla_mutex);
	Send_Submit(sess, peer_id, id, body);
	return true;
}

void QWL_API_ChatRetry(int peer_id, const char *client_id)
{
	char id[QWL_CHAT_ID], body[QWL_CHAT_TEXT];
	conv_t *c;
	qwl_chat_msg_t *m;
	int sess;
	SDL_LockMutex(qwla_mutex);
	Chat_Own();
	c = Conv_Find(peer_id);
	m = c && peer_id > 0 ? Msg_Mine(c, client_id) : NULL;
	if (!m || m->status == QWL_CHAT_SENDING || m->status == QWL_CHAT_SENT) {
		SDL_UnlockMutex(qwla_mutex);
		return;
	}
	// one that surely didn't go goes as new: under its old id the server would answer as it did
	if (m->status != QWL_CHAT_FAILED && !NewId(m->client_id, sizeof(m->client_id))) {
		SDL_UnlockMutex(qwla_mutex);
		return;
	}
	m->status = QWL_CHAT_SENDING;
	strlcpy(id, m->client_id, sizeof(id));
	strlcpy(body, m->text, sizeof(body));
	Touch(c);
	sess = qwla_session_gen;
	SDL_UnlockMutex(qwla_mutex);
	Send_Submit(sess, peer_id, id, body);
}

// ---------------------------------------------------------------------------
// what the stream brings

// A client id from outside: kept when it's 1..QWL_CHAT_ID-1 of [A-Za-z0-9-]
// (it's only ever compared), else none.
static void ClientId(json_t *root, char *dst, size_t n)
{
	const char *s = json_string_value(json_object_get(root, "client_id"));
	size_t i;
	dst[0] = '\0';
	if (!s || strlen(s) >= n) return;
	for (i = 0; s[i]; i++) {
		if (!isalnum((unsigned char)s[i]) && s[i] != '-') return;
	}
	strlcpy(dst, s, n);
}

// The parser: {from: {id, name}, to, text, client_id}, checked here once —
// ids positive, the text a non-empty string that fits whole (never cut), the
// client id allowlisted; anything else is dropped.
void QWLA_ChatEvent(const char *data)
{
	json_t *root = json_loads(data, 0, NULL), *from;
	const char *text;
	char name[QWL_CHAT_NAME], client_id[QWL_CHAT_ID];
	conv_t *c;
	qwl_chat_msg_t *m;
	int from_id, to, me;

	if (!root) return;
	from = json_object_get(root, "from");
	from_id = json_is_object(from) ? QWLA_JInt(from, "id") : 0;
	to = QWLA_JInt(root, "to");
	text = json_string_value(json_object_get(root, "text"));
	if (from_id <= 0 || to <= 0 || from_id == to || !text || !text[0] || strlen(text) >= QWL_CHAT_TEXT) {
		json_decref(root);
		return;
	}
	QWLA_CopyStr(from, "name", name, sizeof(name));
	ClientId(root, client_id, sizeof(client_id));

	SDL_LockMutex(qwla_mutex);
	Chat_Own();
	me = qwla_me.id;
	if (me > 0 && from_id == me) {   // yours: this client's (settled), or sent from elsewhere
		char peer[QWL_CHAT_NAME];
		QWLA_FriendName(to, peer, sizeof(peer));
		c = Conv_Make(to, peer);
		if ((m = Msg_Mine(c, client_id)) != NULL) {
			m->status = QWL_CHAT_SENT;
			c->gen = chat.gen = ++qwla_snap_gen;
		}
		else Msg_Push(c, QWL_CHAT_SENT, client_id, text);
	}
	else if (me > 0 && to == me) {
		c = Conv_Make(from_id, name);
		Msg_Push(c, QWL_CHAT_IN, "", text);
		c->unread++;
		c->received++;
	}
	SDL_UnlockMutex(qwla_mutex);
	json_decref(root);
}

// ---------------------------------------------------------------------------
// a match lobby's room (all of its state under qwla_mutex)

static struct {
	int      sess;             // the account it's for (qwla_session_gen)
	int      session_id;       // whose lobby (0: none)
	int      gen;
	int      head, count;      // the ring: msgs[(head + i) % QWL_ROOM_MSGS], oldest first
	int      unread[2];        // to all, to your team
	int      received;         // others', ever in it
	double   tokens, filled;   // the rate's bucket (Sys_DoubleTime: main thread only)...
	qbool    bucket;           // ...made (the first say finds it full)
	qwl_room_msg_t msgs[QWL_ROOM_MSGS];
} room;

// Who said a message: their id and name, their side, and whether to their team only.
typedef struct { int id; const char *name; int side; qbool team; } room_from_t;

// session_id is older than this account's room: the room has moved on past it.
static qbool Room_Older(int session_id)
{
	return room.sess == qwla_session_gen && session_id < room.session_id;
}

// For the account signed in and session_id (another's: started empty).
static void Room_Own(int session_id)
{
	if (room.sess == qwla_session_gen && room.session_id == session_id) return;
	room.sess = qwla_session_gen;
	room.session_id = session_id;
	room.head = room.count = room.unread[0] = room.unread[1] = room.received = 0;
	room.gen = ++qwla_snap_gen;
}

static qwl_room_msg_t *Room_At(int i)
{
	return &room.msgs[(room.head + i) % QWL_ROOM_MSGS];
}

// A message added last (the oldest dropped for room).
static qwl_room_msg_t *Room_Push(qwl_chat_status_t status, const room_from_t *from, const char *client_id, const char *text)
{
	qwl_room_msg_t *m;
	if (room.count == QWL_ROOM_MSGS) {
		room.head = (room.head + 1) % QWL_ROOM_MSGS;
		room.count--;
	}
	m = Room_At(room.count++);
	memset(m, 0, sizeof(*m));
	m->status = status;
	m->from_id = from->id;
	QWLA_CopyText(from->name, m->from, sizeof(m->from));
	m->side = from->side;
	m->team = from->team;
	m->at = (double)time(NULL);
	strlcpy(m->client_id, client_id, sizeof(m->client_id));
	strlcpy(m->text, text, sizeof(m->text));
	room.gen = ++qwla_snap_gen;
	return m;
}

// Yours with client_id, NULL when there's none ("" matches none).
static qwl_room_msg_t *Room_Mine(const char *client_id)
{
	int i;
	if (!client_id[0]) return NULL;
	for (i = room.count - 1; i >= 0; i--) {
		qwl_room_msg_t *m = Room_At(i);
		if (m->status != QWL_CHAT_IN && !strcmp(m->client_id, client_id)) return m;
	}
	return NULL;
}

// One more within the rate (the server's bucket as the room's own says drain
// it; DMs drain the server's too): true, taken.
static qbool Room_Token(void)
{
	double now = Sys_DoubleTime();
	if (!room.bucket) {
		room.tokens = ROOM_BURST;
		room.filled = now;
		room.bucket = true;
	}
	room.tokens = min(ROOM_BURST, room.tokens + (now - room.filled) * ROOM_PER_SEC);
	room.filled = now;
	if (room.tokens < 1.0) return false;
	room.tokens -= 1.0;
	return true;
}

typedef struct { int sess, session_id; char client_id[QWL_CHAT_ID]; char *body; } room_args_t;   // body: malloc'd (json_dumps)

// A say's outcome onto its message, if the room is still that session's and
// the account the same (one the stream told of first stays SENT).
static void Room_Settle(int sess, int session_id, const char *client_id, qwl_chat_status_t status)
{
	qwl_room_msg_t *m;
	SDL_LockMutex(qwla_mutex);
	if (sess == qwla_session_gen && room.sess == sess && room.session_id == session_id
	    && (m = Room_Mine(client_id)) != NULL && m->status != QWL_CHAT_SENT) {
		m->status = status;
		room.gen = ++qwla_snap_gen;
	}
	SDL_UnlockMutex(qwla_mutex);
}

static int Room_Job(void *p)
{
	room_args_t *a = (room_args_t *)p;
	char buf[512], err[QWL_ERROR_LEN];
	qwla_buf_t out = { buf, 0, sizeof(buf) };
	long status = QWLA_Request("POST", ROOM_PATH, a->body, true, &out, NULL, err, sizeof(err));
	Room_Settle(a->sess, a->session_id, a->client_id, status == 200 ? QWL_CHAT_SENT : status == 429 ? QWL_CHAT_SLOW : QWL_CHAT_FAILED);
	free(a->body);
	free(a);
	return 0;
}

// The request for a message already shown SENDING: on a worker, its outcome
// settled there; FAILED at once when it can't be made or queued. Main thread.
static void Room_Submit(int sess, int session_id, qbool team, const char *client_id, const char *text)
{
	json_t *o = json_pack("{s:i, s:b, s:s, s:s}", "session_id", session_id, "team", team, "text", text, "client_id", client_id);
	room_args_t *a = (room_args_t *)malloc(sizeof(*a));
	char *body = o ? json_dumps(o, JSON_COMPACT) : NULL;
	if (o) json_decref(o);
	if (body && a) {
		a->sess = sess;
		a->session_id = session_id;
		strlcpy(a->client_id, client_id, sizeof(a->client_id));
		a->body = body;
		if (QWLA_Submit(Room_Job, a)) return;
	}
	free(body);
	free(a);
	Room_Settle(sess, session_id, client_id, QWL_CHAT_FAILED);
}

qbool QWL_API_RoomSay(int session_id, int side, qbool team, const char *text)
{
	char body[QWL_CHAT_TEXT], id[QWL_CHAT_ID];
	room_from_t me;
	qbool go;
	int sess;
	if (session_id <= 0 || !QWLA_BodyText(text, QWL_CHAT_LEN, body, sizeof(body)) || !NewId(id, sizeof(id))) return false;
	SDL_LockMutex(qwla_mutex);
	if (!qwla_session[0] || Room_Older(session_id)) {
		SDL_UnlockMutex(qwla_mutex);
		return false;
	}
	Room_Own(session_id);
	go = Room_Token();
	me.id = qwla_me.id;
	me.name = qwla_me.username;
	me.side = side;
	me.team = team;
	Room_Push(go ? QWL_CHAT_SENDING : QWL_CHAT_SLOW, &me, id, body);
	sess = qwla_session_gen;
	SDL_UnlockMutex(qwla_mutex);
	if (go) Room_Submit(sess, session_id, team, id, body);   // (over the rate: marked, never sent)
	return true;
}

// The parser: {session_id, from: {id, name}, side, team, text, client_id},
// checked here once — ids positive, side 1 or 2, the text a non-empty string
// that fits whole; anything else is dropped. An older session's than the
// room's is too (it's moved on); a newer one's starts it afresh.
void QWLA_RoomEvent(const char *data)
{
	json_t *root = json_loads(data, 0, NULL), *from;
	const char *text;
	char name[QWL_CHAT_NAME], client_id[QWL_CHAT_ID];
	qwl_room_msg_t *m;
	room_from_t who;
	int session_id;

	if (!root) return;
	from = json_object_get(root, "from");
	who.id = json_is_object(from) ? QWLA_JInt(from, "id") : 0;
	session_id = QWLA_JInt(root, "session_id");
	who.side = QWLA_JInt(root, "side");
	who.team = json_is_true(json_object_get(root, "team"));
	text = json_string_value(json_object_get(root, "text"));
	if (session_id <= 0 || who.id <= 0 || (who.side != 1 && who.side != 2) || !text || !text[0] || strlen(text) >= QWL_CHAT_TEXT) {
		json_decref(root);
		return;
	}
	QWLA_CopyStr(from, "name", name, sizeof(name));
	who.name = name;
	ClientId(root, client_id, sizeof(client_id));

	SDL_LockMutex(qwla_mutex);
	if (qwla_me.id > 0 && !Room_Older(session_id)) {
		Room_Own(session_id);
		if (who.id != qwla_me.id) {
			Room_Push(QWL_CHAT_IN, &who, "", text);
			room.unread[who.team != 0]++;
			room.received++;
		}
		else if ((m = Room_Mine(client_id)) != NULL) {   // yours, this client's: settled as the server has it (side, cleaned text)
			m->status = QWL_CHAT_SENT;
			m->side = who.side;
			strlcpy(m->text, text, sizeof(m->text));
			room.gen = ++qwla_snap_gen;
		}
		else Room_Push(QWL_CHAT_SENT, &who, client_id, text);
	}
	SDL_UnlockMutex(qwla_mutex);
	json_decref(root);
}

void QWL_API_RoomChat(int session_id, qwl_room_chat_t *out)
{
	int i;
	SDL_LockMutex(qwla_mutex);
	if (room.sess != qwla_session_gen || room.session_id != session_id || session_id <= 0) {
		if (out->session_id != session_id || out->count) {
			memset(out, 0, offsetof(qwl_room_chat_t, msgs));
			out->session_id = session_id;
		}
	}
	else if (out->gen != room.gen || out->session_id != session_id) {
		out->gen = room.gen;
		out->session_id = session_id;
		out->count = room.count;
		out->unread[0] = room.unread[0];
		out->unread[1] = room.unread[1];
		out->received = room.received;
		for (i = 0; i < room.count; i++) out->msgs[i] = *Room_At(i);
	}
	SDL_UnlockMutex(qwla_mutex);
}

void QWL_API_RoomRead(int session_id, qbool team)
{
	SDL_LockMutex(qwla_mutex);
	if (room.sess == qwla_session_gen && room.session_id == session_id && room.unread[team != 0]) {
		room.unread[team != 0] = 0;
		room.gen = ++qwla_snap_gen;
	}
	SDL_UnlockMutex(qwla_mutex);
}

// ---------------------------------------------------------------------------
// reading

void QWL_API_ChatList(qwl_chat_list_t *out)
{
	conv_t *order[QWL_CHAT_PEERS];
	int i, j, n = 0;
	SDL_LockMutex(qwla_mutex);
	Chat_Own();
	if (out->gen == chat.gen) {
		SDL_UnlockMutex(qwla_mutex);
		return;
	}
	for (i = 0; i < QWL_CHAT_PEERS; i++) {   // the latest first (a dozen: an insertion sort)
		conv_t *c = &chat.conv[i];
		if (!c->peer_id) continue;
		for (j = n; j > 0 && order[j - 1]->last < c->last; j--) order[j] = order[j - 1];
		order[j] = c;
		n++;
	}
	memset(out, 0, sizeof(*out));
	out->gen = chat.gen;
	out->count = n;
	for (i = 0; i < n; i++) {
		qwl_chat_peer_t *p = &out->items[i];
		const conv_t *c = order[i];
		p->peer_id = c->peer_id;
		strlcpy(p->peer, c->peer, sizeof(p->peer));
		p->unread = c->unread;
		p->received = c->received;
		out->unread += c->unread;
		if (c->count > 0) {
			const qwl_chat_msg_t *m = &c->msgs[(c->head + c->count - 1) % QWL_CHAT_MSGS];
			p->last_mine = m->status != QWL_CHAT_IN;
			QWLA_CopyText(m->text, p->last, sizeof(p->last));
		}
	}
	SDL_UnlockMutex(qwla_mutex);
}

void QWL_API_ChatThread(int peer_id, qwl_chat_thread_t *out)
{
	conv_t *c;
	int i;
	SDL_LockMutex(qwla_mutex);
	Chat_Own();
	c = peer_id > 0 ? Conv_Find(peer_id) : NULL;
	if (!c) {
		if (out->peer_id || out->count) {
			out->peer_id = out->count = 0;
			out->peer[0] = '\0';
			out->gen = chat.gen;
		}
	}
	else if (out->peer_id != peer_id || out->gen != c->gen) {
		out->gen = c->gen;
		out->peer_id = c->peer_id;
		strlcpy(out->peer, c->peer, sizeof(out->peer));
		out->count = c->count;
		for (i = 0; i < c->count; i++) out->msgs[i] = *Msg_At(c, i);
	}
	SDL_UnlockMutex(qwla_mutex);
}

void QWL_API_ChatRead(int peer_id)
{
	conv_t *c;
	SDL_LockMutex(qwla_mutex);
	Chat_Own();
	if (peer_id > 0 && (c = Conv_Find(peer_id)) != NULL && c->unread) {
		c->unread = 0;
		c->gen = chat.gen = ++qwla_snap_gen;
	}
	SDL_UnlockMutex(qwla_mutex);
}

/*
QWLeague API client: direct messages. This session's conversations with
your friends, held in memory only — never in a file, a cvar or the cache —
and gone when the client closes or the account changes. Yours go out with
POST /api/chat/dm (shown at once as SENDING, then settled by its answer);
theirs, and your own sent from elsewhere (the website), come over the event
stream (qwl_api_events.c) as `dm` events. Every message carries a client id
the server remembers for a minute, so a retry of one whose answer was lost
is delivered once. The rest of the client's shape: qwl_api_internal.h.
*/

#include "quakedef.h"
#include "qwl_api.h"
#include "qwl_api_internal.h"

#include <jansson.h>
#include <time.h>

#define CHAT_PATH "/api/chat/dm"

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
	static const char hex[] = "0123456789abcdef";
	unsigned char raw[16];
	size_t i;
	if (n < 2 * sizeof(raw) + 1 || !QWLA_RandomBytes(raw, sizeof(raw))) return false;
	for (i = 0; i < sizeof(raw); i++) {
		dst[2 * i] = hex[raw[i] >> 4];
		dst[2 * i + 1] = hex[raw[i] & 15];
	}
	dst[2 * sizeof(raw)] = '\0';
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

// The length of the well-formed UTF-8 character at s (RFC 3629: no overlong
// form, surrogate or code point past U+10FFFF), 0 when it isn't one. s is
// NUL-terminated: nothing past a byte that fails is read.
static size_t Utf8Char(const unsigned char *s)
{
	unsigned char lo = 0x80, hi = 0xBF;
	size_t n, i;
	if (s[0] < 0x80) return 1;
	if (s[0] >= 0xC2 && s[0] <= 0xDF) n = 2;
	else if (s[0] >= 0xE0 && s[0] <= 0xEF) n = 3;
	else if (s[0] >= 0xF0 && s[0] <= 0xF4) n = 4;
	else return 0;
	if (s[0] == 0xE0) lo = 0xA0;        // (below: overlong)
	else if (s[0] == 0xED) hi = 0x9F;   // (above: a surrogate)
	else if (s[0] == 0xF0) lo = 0x90;   // (below: overlong)
	else if (s[0] == 0xF4) hi = 0x8F;   // (above: past U+10FFFF)
	if (s[1] < lo || s[1] > hi) return 0;
	for (i = 2; i < n; i++) {
		if ((s[i] & 0xC0) != 0x80) return 0;
	}
	return n;
}

// text as it goes out, into dst: trimmed of the spaces round it, and a byte
// that isn't UTF-8 (the edit box holds the clipboard's ANSI bytes) made a '?',
// as the field draws it, so the body always encodes. False when that leaves
// nothing, more than QWL_CHAT_LEN characters (counted as the server counts:
// code points), or more than dst holds.
static qbool Outgoing(const char *text, char *dst, size_t n)
{
	const unsigned char *s = (const unsigned char *)text;
	size_t len, i = 0, out = 0, chars = 0, k;
	while (*s && isspace(*s)) s++;
	len = strlen((const char *)s);
	while (len > 0 && isspace(s[len - 1])) len--;
	if (len == 0) return false;
	while (i < len) {
		k = Utf8Char(s + i);   // (a sequence never runs into the trimmed spaces: they aren't continuation bytes)
		if (out + (k ? k : 1) >= n || ++chars > QWL_CHAT_LEN) return false;
		if (k) memcpy(dst + out, s + i, k);
		else dst[out] = '?';
		out += k ? k : 1;
		i += k ? k : 1;
	}
	dst[out] = '\0';
	return true;
}

qbool QWL_API_ChatSend(int peer_id, const char *peer, const char *text)
{
	char body[QWL_CHAT_TEXT], id[QWL_CHAT_ID];
	int sess;
	if (peer_id <= 0 || !Outgoing(text, body, sizeof(body)) || !NewId(id, sizeof(id))) return false;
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

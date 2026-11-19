/*
QWLeague API client: the public interface's part for direct messages
(qwl_api_chat.c). Part of qwl_api.h, which includes it (after what it
needs): include that, not this.
*/
#ifndef QWL_API_CHAT_H
#define QWL_API_CHAT_H

#ifndef QWL_API_H
#error "qwl_api_chat.h is a part of qwl_api.h: include that"
#endif

// Direct messages (qwl_api_chat.c): this session's conversations with your
// friends, in memory only (gone when the client closes or the account
// changes; never written anywhere). Sent with POST /api/chat/dm; theirs come
// over the event stream. A message reaches a friend only while they're
// connected: one to a friend who isn't is marked OFFLINE, not kept for them.
#define QWL_CHAT_PEERS 12                        // conversations held (the quietest gives way to a new one)
#define QWL_CHAT_MSGS  100                       // messages a conversation holds (the oldest go first)
#define QWL_CHAT_LEN   300                       // characters a message may have (the server's cap)
#define QWL_CHAT_TEXT  (QWL_CHAT_LEN * 4 + 1)    // ...its bytes as UTF-8, at most, and its NUL
#define QWL_CHAT_ID    40                        // a message's client id (32 hex digits), its NUL
#define QWL_CHAT_PEEK  160                       // a conversation's last message, as the list (and its toast) shows it
#define QWL_CHAT_NAME  40                        // a friend's name, as the friends list has it, its NUL
typedef enum {
	QWL_CHAT_IN,        // theirs
	QWL_CHAT_SENDING,   // yours, on its way
	QWL_CHAT_SENT,      // yours, delivered
	QWL_CHAT_OFFLINE,   // yours, not delivered: they weren't connected
	QWL_CHAT_SLOW,      // yours, refused: sent too fast (429)
	QWL_CHAT_GHOST,     // yours, refused: you're appearing offline (409; go online to chat)
	QWL_CHAT_FAILED     // yours, not known to have gone: no answer, or the server's error
} qwl_chat_status_t;
typedef struct {
	qwl_chat_status_t status;
	double at;                      // when it was sent or came (the PC's time(): shown, never timed)
	char   client_id[QWL_CHAT_ID];  // yours: what a retry sends again
	char   text[QWL_CHAT_TEXT];     // UTF-8
} qwl_chat_msg_t;
// One conversation, oldest message first.
typedef struct {
	int   gen;                      // bumped on every change
	int   peer_id;                  // whose (0: none held for the id asked)
	char  peer[QWL_CHAT_NAME];
	int   count;
	qwl_chat_msg_t msgs[QWL_CHAT_MSGS];
} qwl_chat_thread_t;
typedef struct {
	int   peer_id;
	char  peer[QWL_CHAT_NAME];
	int   unread;                   // theirs since you last read it
	int   received;                 // theirs, ever this session (a new one: it went up)
	qbool last_mine;
	char  last[QWL_CHAT_PEEK];      // its last message, cut on a character
} qwl_chat_peer_t;
// Every conversation, the latest first.
typedef struct {
	int   gen;                      // bumped on every change
	int   count;
	int   unread;                   // over all of them
	qwl_chat_peer_t items[QWL_CHAT_PEERS];
} qwl_chat_list_t;
// Into out only when it changed (gen; out must start zeroed or hold an
// earlier answer: a thread is ~125 KB, so a caller keeps one, static). Main thread.
void  QWL_API_ChatList(qwl_chat_list_t *out);
void  QWL_API_ChatThread(int peer_id, qwl_chat_thread_t *out);
// text to a friend, trimmed, as UTF-8 (a byte that isn't, as the edit box's
// pasted ANSI, goes as '?', the way the field draws it): false, nothing sent,
// when it's empty, longer than QWL_CHAT_LEN characters, or you're not signed
// in. Shown at once as SENDING. Main thread.
qbool QWL_API_ChatSend(int peer_id, const char *peer, const char *text);
// One of yours that didn't go (OFFLINE, SLOW, GHOST, FAILED) sent again: a FAILED
// one under its own id (the server delivers it once, however often it's
// asked), the others as new. Anything else is ignored. Main thread.
void  QWL_API_ChatRetry(int peer_id, const char *client_id);
void  QWL_API_ChatRead(int peer_id);      // theirs in it read: its unread to 0. Main thread.

#endif

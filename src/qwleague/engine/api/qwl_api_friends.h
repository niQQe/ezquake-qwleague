/*
QWLeague API client: the public interface's part for friends: the list,
requests, finding a player, asking one (qwl_api_friends.c). Part of
qwl_api.h, which includes it (after what it needs): include that, not this.
*/
#ifndef QWL_API_FRIENDS_H
#define QWL_API_FRIENDS_H

#ifndef QWL_API_H
#error "qwl_api_friends.h is a part of qwl_api.h: include that"
#endif

// Friends: GET /api/friends, the server's order (in a game, queueing, online,
// then by name): fetched again when the event stream says they changed, and
// every 30 s behind it (every 10 s while it's down).
#define QWL_FRIENDS_MAX 100
typedef struct {
	int   user_id;
	char  username[40], avatar[32];
	int   elo;
	qbool online, away, in_game, queueing;
	char  game_mode[16], game_kind[16];   // in a game: its mode ("4on4", "2on2at") and kind ("queue", "prac", "tournament")
	char  queue_modes[64];                // queueing: the modes, comma separated ("1on1,2on2")
} qwl_friend_t;
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;
	int   count;
	qwl_friend_t items[QWL_FRIENDS_MAX];
	char  error[QWL_ERROR_LEN];
} qwl_friends_t;
void QWL_API_Friends(qwl_friends_t *out);
void QWL_API_FriendRemove(int user_id);   // DELETE /api/friends/<user_id>: gone from the snapshot at once

// Friend requests to you: GET /api/friends/requests, newest first: when the
// event stream says one came, and every 60 s behind it (every 15 s while it's down).
#define QWL_FREQ_MAX 20
typedef struct { int id; double created_at; char username[40], avatar[32]; } qwl_freq_t;
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;
	int   count;
	qwl_freq_t items[QWL_FREQ_MAX];
	char  error[QWL_ERROR_LEN];
} qwl_freqs_t;
void QWL_API_FriendRequests(qwl_freqs_t *out);
void QWL_API_FriendAccept(int id);    // POST .../<id>/accept: gone from the requests at once, the friends fetched again
void QWL_API_FriendDecline(int id);   // POST .../<id>/decline

// Players by name: GET /api/players/search?q= (exact, then prefix, then the
// rest), a snapshot a query.
#define QWL_FIND_MAX 8
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;
	int   count;
	char  names[QWL_FIND_MAX][40];
	char  error[QWL_ERROR_LEN];
} qwl_find_t;
void QWL_API_FindPlayers(const char *q, qwl_find_t *out);

// Asking someone to be your friend: POST /api/friends/request. How the last
// one went (gen: bumped when it's answered): befriended when they had asked
// you already; failed with the server's reason.
typedef enum { QWL_FADD_IDLE, QWL_FADD_BUSY, QWL_FADD_SENT, QWL_FADD_FAILED } qwl_fadd_state_t;
typedef struct {
	qwl_fadd_state_t state;
	int   gen;
	qbool befriended;
	char  username[40];
	char  error[QWL_ERROR_LEN];
} qwl_fadd_t;
void       QWL_API_FriendAdd(const char *username);
qwl_fadd_t QWL_API_FriendAddResult(void);

#endif

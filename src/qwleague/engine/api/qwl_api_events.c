/*
QWLeague API client: the event stream. While a session is held, one
connection to GET /api/stream (the server-sent events the website's tabs
hold too) on a worker of its own, kept up by itself: a drop is retried after
a wait that doubles to EV_BACKOFF_MAX, stretched at random so clients cut
off together don't all come back at once; a connection that goes quiet past
the server's keepalive is taken as dead; a refusal (the session's gone)
waits for the next account instead of retrying. Its events are handed out
on the main thread, each frame (QWLA_EventsFrame): a direct message to the
conversations (qwl_api_chat.c), word that your friends changed to their
lists (qwl_api_friends.c). The wire: qwl_api_sse.c; the transport: QWLA_Stream.
*/

#include "quakedef.h"
#include "qwl_update.h"
#include "qwl_api.h"
#include "qwl_api_internal.h"
#include "qwl_host.h"
#include "qwl_pool.h"

#include <stdint.h>
#include <SDL_mutex.h>
#include <SDL_thread.h>
#include <SDL_timer.h>

#define EV_PATH         "/api/stream"
#define EV_STALL_SEC    12L     // no byte for this long (the server's keepalive comes every 4 s): the connection's dead
#define EV_BACKOFF_MIN  1.0     // seconds before the first retry...
#define EV_BACKOFF_MAX  30.0    // ...doubling up to this
#define EV_JITTER       0.5     // each wait stretched by up to this much of itself, at random
#define EV_STEADY_SEC   30.0    // a connection up this long: the next drop starts the waits over
#define EV_NAP_MS       250     // the worker's longest wait between looks at what's wanted
#define EV_QUEUE        16      // events read and not yet handed out
#define EV_REFETCH_SEC  2.0     // the friends asked for again at most this often, however many events say they changed

typedef struct { char type[QWLA_SSE_TYPE]; char data[QWLA_SSE_DATA]; } ev_event_t;

// Shared by the worker and the main thread, every field under ev_lock.
static struct {
	qbool quit;
	qbool signed_in;            // a session is held...
	int   want;                 // ...and its account (qwla_session_gen): the one to stream for
	int   refused;              // an account the server refused the stream (401: its session's over): not tried again (-1: none)
	qwl_events_state_t state;
	double retry_sec;           // RETRYING: the wait before the next try
	char  why[QWL_ERROR_LEN];   // why the last connection ended
	int   lives;                // connections for `want` that went live: past the first, each is a reconnect
	qbool reconnected;          // live again after a drop: what it may have missed is to be fetched
	ev_event_t queue[EV_QUEUE]; // read, not yet handed out (a ring from head)
	int   head, n;
	qbool overflowed;           // the oldest was dropped for room since the main thread looked
} ev;
static SDL_mutex *ev_lock;
static SDL_cond  *ev_wake;      // signalled when what's wanted changes (or quit)
static qwl_pool_t ev_pool;      // one thread, running Events_Job till quit

// The worker's alone (the pool's single thread runs the single Events_Job):
static qwla_sse_t ev_sse;       // the connection's parser
static int        ev_conn;      // the account the connection is for
static double     ev_live_at;   // when it went live (-1: it hasn't)

// ---------------------------------------------------------------------------
// the worker

// One event read whole, into the ring for the main thread (the oldest
// dropped, said, when it's full). curl's thread.
static void Ev_Emit(const char *type, const char *data, void *ctx)
{
	ev_event_t *e;
	(void)ctx;
	SDL_LockMutex(ev_lock);
	if (ev.n == EV_QUEUE) {
		ev.head = (ev.head + 1) % EV_QUEUE;
		ev.n--;
		ev.overflowed = true;
	}
	e = &ev.queue[(ev.head + ev.n) % EV_QUEUE];
	strlcpy(e->type, type, sizeof(e->type));
	strlcpy(e->data, data, sizeof(e->data));
	ev.n++;
	SDL_UnlockMutex(ev_lock);
}

// A chunk of the stream: live from its first byte (the server's ": connected"),
// then through the parser. curl's thread.
static void Ev_Bytes(const char *b, size_t n, void *ctx)
{
	(void)ctx;
	if (ev_live_at < 0) {
		ev_live_at = Sys_DoubleTime();
		SDL_LockMutex(ev_lock);
		ev.state = QWL_EVENTS_LIVE;
		if (ev.lives++ > 0) ev.reconnected = true;
		SDL_UnlockMutex(ev_lock);
	}
	QWLA_SseFeed(&ev_sse, b, n, Ev_Emit, NULL);
}

// Still wanted: not quitting, and the account the connection is for still
// the one signed in. curl's thread.
static qbool Ev_GoOn(void *ctx)
{
	qbool go;
	(void)ctx;
	SDL_LockMutex(ev_lock);
	go = !ev.quit && ev.signed_in && ev.want == ev_conn;
	SDL_UnlockMutex(ev_lock);
	return go;
}

// A uniform number in [0, 1) off a xorshift32 state (the waits' spread: no
// secret, so not the OS's generator each time, and rand() isn't a worker's).
static double Ev_Rand(uint32_t *x)
{
	*x ^= *x << 13;
	*x ^= *x >> 17;
	*x ^= *x << 5;
	return (double)*x / 4294967296.0;
}

// Waits, under ev_lock, till the account it's for is no longer wanted, quit
// is asked, or ms have gone by; woken early by the main thread.
static void Ev_Wait(int conn, Uint32 ms)
{
	Uint32 until = SDL_GetTicks() + ms;
	while (!ev.quit && ev.signed_in && ev.want == conn && !SDL_TICKS_PASSED(SDL_GetTicks(), until)) {
		SDL_CondWaitTimeout(ev_wake, ev_lock, EV_NAP_MS);
	}
}

// One connection's end: refused (401, the session over: not tried again for
// this account), or the wait before the next try, longer each time it didn't
// last (a 403 too: a proxy's or a moment's, never the stream gone for good).
// Under ev_lock.
static void Ev_Ended(long status, const char *err, double *backoff, uint32_t *rng)
{
	double wait_sec;
	if (status == 401) {
		ev.refused = ev_conn;
		ev.state = QWL_EVENTS_REFUSED;
		strlcpy(ev.why, "the server refused this session", sizeof(ev.why));
		return;
	}
	if (ev_live_at >= 0 && Sys_DoubleTime() - ev_live_at >= EV_STEADY_SEC) *backoff = EV_BACKOFF_MIN;
	wait_sec = *backoff * (1.0 + EV_JITTER * Ev_Rand(rng));
	*backoff = min(*backoff * 2, EV_BACKOFF_MAX);
	if (status > 0 && status != 200) snprintf(ev.why, sizeof(ev.why), "answered %ld", status);
	else strlcpy(ev.why, err[0] ? err : "the server closed it", sizeof(ev.why));
	ev.state = QWL_EVENTS_RETRYING;
	ev.retry_sec = wait_sec;
	Ev_Wait(ev_conn, (Uint32)(wait_sec * 1000));
}

static int Events_Job(void *unused)
{
	double backoff = EV_BACKOFF_MIN;
	uint32_t rng = 0;
	qwla_stream_t s = { Ev_Bytes, Ev_GoOn, NULL, EV_STALL_SEC };
	char err[QWL_ERROR_LEN];
	long status;

	(void)unused;
	if (!QWLA_RandomBytes((unsigned char *)&rng, sizeof(rng)) || !rng) rng = SDL_GetTicks() | 1;   // (xorshift's state is never 0)
	for (;;) {
		SDL_LockMutex(ev_lock);
		while (!ev.quit && (!ev.signed_in || ev.refused == ev.want)) {
			ev.state = ev.signed_in ? QWL_EVENTS_REFUSED : QWL_EVENTS_OFF;
			SDL_CondWaitTimeout(ev_wake, ev_lock, EV_NAP_MS);
		}
		if (ev.quit) {
			ev.state = QWL_EVENTS_OFF;
			SDL_UnlockMutex(ev_lock);
			return 0;
		}
		if (ev_conn != ev.want) {   // another account: its first connection, the waits started over
			ev_conn = ev.want;
			ev.lives = 0;
			backoff = EV_BACKOFF_MIN;
		}
		ev.state = QWL_EVENTS_CONNECTING;
		SDL_UnlockMutex(ev_lock);

		QWLA_SseReset(&ev_sse);
		ev_live_at = -1;
		status = QWLA_Stream(EV_PATH, &s, err, sizeof(err));

		SDL_LockMutex(ev_lock);
		if (!ev.quit) Ev_Ended(status, err, &backoff, &rng);
		SDL_UnlockMutex(ev_lock);
	}
}

// ---------------------------------------------------------------------------
// the main thread

static qwl_events_state_t ev_shown = QWL_EVENTS_OFF;   // the state last said (main thread)
static qbool  friends_due, requests_due;               // an event said they changed: fetched again...
static double friends_at = -1000, requests_at = -1000; // ...no sooner than EV_REFETCH_SEC after the last time (main thread)

qwl_events_state_t QWL_API_EventsState(void)
{
	return ev_shown;
}

// One event, by its name (a custom lobby's: qwl_api_custom.c; a tournament's:
// qwl_api_challenge.c; a clan's or a prac's: qwl_api_clans.c); the website's others are nothing the client uses.
static void Ev_Dispatch(const ev_event_t *e)
{
	if (!strcmp(e->type, "dm")) QWLA_ChatEvent(e->data);
	else if (!strcmp(e->type, "lobby_chat")) QWLA_RoomEvent(e->data);
	else if (!strcmp(e->type, "match_comments_updated")) QWLA_CommentsEvent(e->data);
	else if (!strcmp(e->type, "presence_changed") || !strcmp(e->type, "friend_queue_changed")
	         || !strcmp(e->type, "friend_removed")) friends_due = true;
	else if (!strcmp(e->type, "friend_accepted")) friends_due = requests_due = true;
	else if (!strcmp(e->type, "friend_request")) requests_due = true;
	else if (!strcmp(e->type, "session_updated")) QWLA_MatchmakingDue();   // (a custom round, a fixture's lobby: no beat brings it soon)
	else if (!strcmp(e->type, "cap_offer")) QWLA_CapOfferEvent(e->data);
	else if (!strcmp(e->type, "client_release")) QWL_Update_Released(e->data);   // (a release published: every one required, qwl_update.c)
	else if (!strncmp(e->type, "tournament_", 11)) QWLA_TournamentEvent(e->type);
	else if (!strncmp(e->type, "clan_", 5) || !strncmp(e->type, "prac_", 5)) QWLA_ClanEvent(e->type);
	else QWLA_CustomEvent(e->type, e->data);
}

// The lists an event said changed, asked for again (a burst of events, one fetch).
static void Ev_Refetch(double now)
{
	if (friends_due && now - friends_at >= EV_REFETCH_SEC) {
		QWLA_FriendsStale();
		friends_due = false;
		friends_at = now;
	}
	if (requests_due && now - requests_at >= EV_REFETCH_SEC) {
		QWLA_FriendRequestsStale();
		requests_due = false;
		requests_at = now;
	}
}

// A change in how the stream stands, said once (developer detail).
static void Ev_Say(qwl_events_state_t state, double retry_sec, const char *why)
{
	switch (state) {
	case QWL_EVENTS_OFF:        Com_DPrintf("qwl events: off\n"); break;
	case QWL_EVENTS_CONNECTING: Com_DPrintf("qwl events: connecting\n"); break;
	case QWL_EVENTS_LIVE:       Com_DPrintf("qwl events: live\n"); break;
	case QWL_EVENTS_RETRYING:   Com_DPrintf("qwl events: dropped (%s), again in %.1f s\n", why, retry_sec); break;
	case QWL_EVENTS_REFUSED:    Com_DPrintf("qwl events: %s; waiting for a sign-in\n", why); break;
	}
}

void QWLA_EventsFrame(void)
{
	static ev_event_t got[EV_QUEUE];   // what the stream brought this frame (main thread only)
	char why[QWL_ERROR_LEN];
	qwl_events_state_t state;
	double retry_sec;
	qbool signed_in, reconnected, overflowed;
	int i, n = 0, gen;

	if (!ev_lock) return;
	SDL_LockMutex(qwla_mutex);
	gen = qwla_session_gen;
	signed_in = qwla_session[0] != '\0';
	SDL_UnlockMutex(qwla_mutex);

	SDL_LockMutex(ev_lock);
	if (ev.want != gen || ev.signed_in != signed_in) {
		ev.want = gen;
		ev.signed_in = signed_in;
		SDL_CondSignal(ev_wake);
	}
	for (; ev.n > 0; ev.n--, ev.head = (ev.head + 1) % EV_QUEUE) got[n++] = ev.queue[ev.head];
	reconnected = ev.reconnected;
	overflowed = ev.overflowed;
	ev.reconnected = ev.overflowed = false;
	state = ev.state;
	retry_sec = ev.retry_sec;
	strlcpy(why, ev.why, sizeof(why));
	SDL_UnlockMutex(ev_lock);

	if (state != ev_shown) {
		Ev_Say(state, retry_sec, why);
		if ((state == QWL_EVENTS_LIVE) != (ev_shown == QWL_EVENTS_LIVE)) {
			QWLA_FriendsLive(state == QWL_EVENTS_LIVE);
			QWLA_CustomLive(state == QWL_EVENTS_LIVE);
		}
		ev_shown = state;
	}
	if (signed_in) QWL_API_Me();   // (its retry kept going while no page asks, minimised or in a game: a message is placed by your id)
	if (overflowed) QWL_TableFull("events read and not yet handed out (EV_QUEUE)", EV_QUEUE);
	if (reconnected) {   // (what changed while it was down wasn't heard)
		friends_due = requests_due = true;
		QWLA_CapOfferStale();
	}
	for (i = 0; i < n; i++) Ev_Dispatch(&got[i]);
	Ev_Refetch(Sys_DoubleTime());
}

static const char *const ev_names[] = { "off", "connecting", "live", "retrying", "refused" };   // qwl_events' words, by state
typedef char ev_names_fit[sizeof(ev_names) / sizeof(ev_names[0]) == QWL_EVENTS_REFUSED + 1 ? 1 : -1];

static void Events_f(void)
{
	Com_Printf("qwl events: %s\n", ev_names[ev_shown]);
}

void QWLA_EventsInit(void)
{
	if (ev_lock) return;
	ev.refused = -1;
	ev_lock = SDL_CreateMutex();
	ev_wake = ev_lock ? SDL_CreateCond() : NULL;
	if (!ev_wake || !QWL_Pool_Start(&ev_pool, "QWLeague events", 1) || !QWL_Pool_Submit(&ev_pool, Events_Job, NULL)) {
		Com_Printf("&cf00qwl&r: no event stream (%s): direct messages won't arrive, friends are polled\n", SDL_GetError());
		if (ev_wake) SDL_DestroyCond(ev_wake);
		if (ev_lock) SDL_DestroyMutex(ev_lock);
		ev_wake = NULL;
		ev_lock = NULL;
		return;
	}
	Cmd_AddCommand("qwl_events", Events_f);
}

qbool QWLA_EventsDrain(Uint32 until)
{
	if (!ev_lock) return true;
	SDL_LockMutex(ev_lock);
	ev.quit = true;
	SDL_CondSignal(ev_wake);
	SDL_UnlockMutex(ev_lock);
	return QWL_Pool_Drain(&ev_pool, until);   // (curl asks Ev_GoOn about once a second)
}

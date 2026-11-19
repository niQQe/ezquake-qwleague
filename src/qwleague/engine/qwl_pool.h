/*
QWLeague worker pools: a few threads, made once at start-up, that run the
jobs queued for them in turn — see qwl_pool.c.

Nothing in the client makes a thread mid-session: one made while the GPU
driver has frames queued held it up ~100 ms (a page's first visit stalled).
Work that would have had a thread of its own goes to a pool instead:

  the API's requests        qwl_api.c's pool (QWLA_Submit), short
  long jobs                 QWL_Jobs_Run: a replay's download, the game
                            assets it lacks, a sign-in waiting on the browser
  voice                     qwl_voice.c's pool of one, running its worker
                            (qwl_voice_worker.c) till quit
  the event stream          qwl_api_events.c's pool of one, holding its
                            connection till quit

The loaders with queues of their own (qwl_picload.c, qwl_model3d.c,
qwl_stream.c) keep their own workers, also started at QWL_Host_Init.
*/
#ifndef QWL_POOL_H
#define QWL_POOL_H

#include <SDL_mutex.h>
#include <SDL_thread.h>

#define QWL_POOL_QUEUE 64

typedef struct {
	SDL_ThreadFunction fn;
	void *arg;
} qwl_pool_job_t;

typedef struct {
	SDL_mutex *lock;
	SDL_cond *wake;
	qwl_pool_job_t queue[QWL_POOL_QUEUE];
	int head, queued;
	int pending;                       // queued + running
	int threads;                       // started
} qwl_pool_t;

// Its threads (once; more calls do nothing). False when none could be made.
qbool QWL_Pool_Start(qwl_pool_t *pool, const char *name, int threads);
// Queues fn(arg) for a worker. False when the queue is full or the pool has
// no thread: the caller still owns arg (and treats the job as not started).
qbool QWL_Pool_Submit(qwl_pool_t *pool, SDL_ThreadFunction fn, void *arg);
// Nothing queued or running.
qbool QWL_Pool_Idle(qwl_pool_t *pool);
// Waits till nothing's queued or running, or SDL_GetTicks() passes `until`:
// true when it's idle. Main thread, at quit.
qbool QWL_Pool_Drain(qwl_pool_t *pool, Uint32 until);
// Quitting: every pool's jobs asked to end soon (a transfer aborts at its
// next progress call, a wait gives up). Set once by the main thread at quit,
// read by any thread; never cleared.
void  QWL_Pool_Quit(void);
qbool QWL_Pool_Quitting(void);

// The long jobs' pool (QWL_Host_Init starts it).
void  QWL_Jobs_Start(void);
qbool QWL_Jobs_Run(SDL_ThreadFunction fn, void *arg);
qbool QWL_Jobs_Drain(Uint32 until);   // ...QWL_Pool_Drain's, at quit

#endif

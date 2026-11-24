/*
QWLeague worker pools — see qwl_pool.h.
*/

#include "quakedef.h"
#include "qwl_pool.h"
#include <SDL_atomic.h>
#include <SDL_timer.h>

#define QWL_JOBS_THREADS 3   // a replay's download, its assets, a sign-in, an import (minutes): three at once, a fourth waits

#define DRAIN_POLL_MS    5   // a drain looks again this often

static qwl_pool_t jobs;
static SDL_atomic_t quitting;   // QWL_Pool_Quit's (any thread reads it)

static int Pool_Worker(void *arg)
{
	qwl_pool_t *pool = arg;
	qwl_pool_job_t job;
	for (;;) {
		SDL_LockMutex(pool->lock);
		while (!pool->queued) SDL_CondWait(pool->wake, pool->lock);
		job = pool->queue[pool->head];
		pool->head = (pool->head + 1) % QWL_POOL_QUEUE;
		pool->queued--;
		SDL_UnlockMutex(pool->lock);
		job.fn(job.arg);
		SDL_LockMutex(pool->lock);
		pool->pending--;
		SDL_UnlockMutex(pool->lock);
	}
	return 0;
}

qbool QWL_Pool_Start(qwl_pool_t *pool, const char *name, int threads)
{
	int i;
	if (pool->lock) return pool->threads > 0;
	// no lock or no wake-up: no threads (a worker waiting on no condition would
	// spin), so every submit is refused and its caller says it's busy
	if (!(pool->wake = SDL_CreateCond()) || !(pool->lock = SDL_CreateMutex())) {
		Com_Printf("%s: no workers (%s)\n", name, SDL_GetError());
		if (pool->wake) SDL_DestroyCond(pool->wake);
		pool->wake = NULL;
		return false;
	}
	for (i = 0; i < threads; i++) {
		SDL_Thread *t = SDL_CreateThread(Pool_Worker, name, pool);
		if (!t) {
			Com_Printf("%s: no worker thread (%s)\n", name, SDL_GetError());
			break;
		}
		SDL_DetachThread(t);
		pool->threads++;
	}
	return pool->threads > 0;
}

qbool QWL_Pool_Submit(qwl_pool_t *pool, SDL_ThreadFunction fn, void *arg)
{
	qbool queued = false;
	if (!pool->lock) return false;   // not started
	SDL_LockMutex(pool->lock);
	if (pool->threads > 0 && pool->queued < QWL_POOL_QUEUE) {
		qwl_pool_job_t *j = &pool->queue[(pool->head + pool->queued) % QWL_POOL_QUEUE];
		j->fn = fn;
		j->arg = arg;
		pool->queued++;
		pool->pending++;
		SDL_CondSignal(pool->wake);
		queued = true;
	}
	SDL_UnlockMutex(pool->lock);
	return queued;
}

qbool QWL_Pool_Idle(qwl_pool_t *pool)
{
	qbool idle;
	if (!pool->lock) return true;
	SDL_LockMutex(pool->lock);
	idle = pool->pending == 0;
	SDL_UnlockMutex(pool->lock);
	return idle;
}

qbool QWL_Pool_Drain(qwl_pool_t *pool, Uint32 until)
{
	while (!QWL_Pool_Idle(pool)) {
		if (SDL_TICKS_PASSED(SDL_GetTicks(), until)) return false;
		SDL_Delay(DRAIN_POLL_MS);
	}
	return true;
}

void QWL_Pool_Quit(void)
{
	SDL_AtomicSet(&quitting, 1);
}

qbool QWL_Pool_Quitting(void)
{
	return SDL_AtomicGet(&quitting) != 0;
}

void QWL_Jobs_Start(void)
{
	QWL_Pool_Start(&jobs, "QWLeague jobs", QWL_JOBS_THREADS);
}

qbool QWL_Jobs_Run(SDL_ThreadFunction fn, void *arg)
{
	return QWL_Pool_Submit(&jobs, fn, arg);
}

qbool QWL_Jobs_Drain(Uint32 until)
{
	return QWL_Pool_Drain(&jobs, until);
}

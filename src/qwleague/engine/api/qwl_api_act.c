/*
QWLeague API client: an area's changes sent in order (qwl_api_internal.h's
qwla_actq_t): queued, sent one at a time by one job at a time, what came of
them kept for the screen. The custom lobby's and the tournaments' changes go
this way. The client's shape and the shared machinery: qwl_api_internal.h.
*/

#include "quakedef.h"
#include "qwl_api.h"
#include "qwl_api_internal.h"

// The outcome reset when it's the last account's. Under qwla_mutex.
static void Act_OwnLocked(qwla_actq_t *q)
{
	if (q->out_sess == qwla_session_gen) return;
	memset(&q->out, 0, sizeof(q->out));
	q->out_sess = qwla_session_gen;
}

// A refusal kept: the server's words (status > 0), else the transport's. Under qwla_mutex.
static void Act_RefusedLocked(qwla_actq_t *q, long status, const char *body, const char *err)
{
	if (status > 0) QWLA_Error(status, body, q->out.error, sizeof(q->out.error));
	else strlcpy(q->out.error, err, sizeof(q->out.error));
	q->out.error_gen++;
}

static int Act_Job(void *p)
{
	qwla_actq_t *q = (qwla_actq_t *)p;
	for (;;) {
		qwla_buf_t out = { q->buf, 0, sizeof(q->buf) };
		qwla_act_t a;
		char err[160];
		const char *body;
		long status;
		SDL_LockMutex(qwla_mutex);
		if (!q->n) { q->running = false; SDL_UnlockMutex(qwla_mutex); return 0; }
		a = q->acts[q->head];
		q->acts[q->head].body = NULL;   // (the job's now: freed below)
		q->head = (q->head + 1) % QWLA_ACTS;
		q->n--;
		if (a.sess != qwla_session_gen) {   // made for an account since gone: never sent as this one
			SDL_UnlockMutex(qwla_mutex);
			free(a.body);
			continue;
		}
		SDL_UnlockMutex(qwla_mutex);
		body = a.body ? a.body : strcmp(a.method, "DELETE") ? "{}" : NULL;   // (a POST or PATCH always carries one)
		status = QWLA_Request(a.method, a.path, body, true, &out, NULL, err, sizeof(err));
		SDL_LockMutex(qwla_mutex);
		if (a.sess == qwla_session_gen) {   // (signed out, or in as someone else, meanwhile: not theirs)
			Act_OwnLocked(q);
			q->out.busy = max(0, q->out.busy - 1);
			if (status != 200) Act_RefusedLocked(q, status, q->buf, err);
			q->done();
		}
		SDL_UnlockMutex(qwla_mutex);
		free(a.body);
	}
}

// A refusal before anything's sent (why), body freed. Under qwla_mutex.
static void Act_NotSentLocked(qwla_actq_t *q, const char *why, char *body)
{
	strlcpy(q->out.error, why, sizeof(q->out.error));
	q->out.error_gen++;
	free(body);
}

void QWLA_Act(qwla_actq_t *q, const char *method, const char *path, char *body)
{
	qwla_act_t *a;
	SDL_LockMutex(qwla_mutex);
	Act_OwnLocked(q);
	if (!qwla_session[0]) Act_NotSentLocked(q, "Sign in first.", body);
	else if (q->n == QWLA_ACTS) Act_NotSentLocked(q, "Too many requests at once - try again.", body);
	else if (strlen(path) >= sizeof(a->path)) Act_NotSentLocked(q, "Couldn't ask that.", body);   // (a path cut would be another one)
	else {
		a = &q->acts[(q->head + q->n) % QWLA_ACTS];
		strlcpy(a->method, method, sizeof(a->method));
		strlcpy(a->path, path, sizeof(a->path));
		a->body = body;
		a->sess = qwla_session_gen;
		q->n++;
		q->out.busy++;
		if (!q->running) {
			if (QWLA_Submit(Act_Job, q)) q->running = true;
			else {   // no worker free: refused
				q->n--;
				q->out.busy--;
				a->body = NULL;
				Act_NotSentLocked(q, "Busy - try again.", body);
			}
		}
	}
	SDL_UnlockMutex(qwla_mutex);
}

void QWLA_ActRefuse(qwla_actq_t *q, const char *why)
{
	SDL_LockMutex(qwla_mutex);
	Act_OwnLocked(q);
	Act_NotSentLocked(q, why, NULL);
	SDL_UnlockMutex(qwla_mutex);
}

qwl_outcome_t QWLA_ActOutcome(qwla_actq_t *q)
{
	qwl_outcome_t r;
	SDL_LockMutex(qwla_mutex);
	Act_OwnLocked(q);
	r = q->out;
	SDL_UnlockMutex(qwla_mutex);
	return r;
}

char *QWLA_Body(json_t *o)
{
	char *body = o ? json_dumps(o, JSON_COMPACT) : NULL;
	if (o) json_decref(o);
	return body;
}

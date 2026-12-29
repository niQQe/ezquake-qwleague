/*
The trophies tournaments give, from the site's library: a 3D model or a flat
picture an admin put there, fetched when a trophy room first shows it — see
qwl_trophy.c.
*/

#ifndef QWL_TROPHY_H
#define QWL_TROPHY_H

#include "qwl_api.h"

typedef enum {
	QWL_TROPHY_FETCHING,   // on its way (or being checked): nothing to draw yet
	QWL_TROPHY_READY,      // whole, and what the server said it is: QWL_Trophy_Art draws
	QWL_TROPHY_FAILED      // it couldn't be fetched (tried again a minute on)
} qwl_trophy_state_t;

// Its lock, before any job of ours. Once, from QWL_Host_Init.
void QWL_Trophy_Init(void);

// How trophy t is, fetching it if it isn't here: ask each frame it's to be
// drawn (the ones asked for last keep their textures). t is copied; one of
// kind QWL_TROPHY_NONE, or past TROPHY_MAX a session, is FAILED. Main thread.
qwl_trophy_state_t QWL_Trophy_Ask(const qwl_trophy_t *t);

// What a READY trophy is drawn by, into (dst, n): a model's path for
// UI_Model, a flat one's picture name for UI_Pic. MAX_QPATH holds either.
// Any thread.
void QWL_Trophy_Art(const qwl_trophy_t *t, char *dst, size_t n);

#endif // QWL_TROPHY_H

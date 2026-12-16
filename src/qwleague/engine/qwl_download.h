/*
A file fetched over https on a worker, whole or not at all — see
qwl_download.c.
*/

#ifndef QWL_DOWNLOAD_H
#define QWL_DOWNLOAD_H

#include <stdint.h>

// How a download went. The words for each are the caller's: it knows what
// the file was (a demo, the game's own files).
typedef enum {
	QWL_DL_OK,
	QWL_DL_NO_START,     // it couldn't start (no transfer could be made)
	QWL_DL_CANCELLED,    // go_on said stop, or the game is quitting
	QWL_DL_DISK,         // the file couldn't be written (a full drive)
	QWL_DL_TOO_BIG,      // past max_bytes
	QWL_DL_NO_ANSWER,    // the host never answered
	QWL_DL_STALLED,      // it answered, then stopped sending
	QWL_DL_UNREACHABLE,  // no connection to it (no route, no name)
	QWL_DL_FAILED,       // anything else of curl's (its words in detail)
	QWL_DL_NOT_FOUND,    // a 404
	QWL_DL_EMPTY,        // a 200 with fewer than min_bytes: no file
	QWL_DL_REFUSED,      // another HTTP status
	QWL_DL_PLACE         // whole, but it couldn't be moved into place
} qwl_dl_result_t;

typedef struct {
	const char *url;        // https only (http too on a dev box: an API on plain http): curl refuses anything else
	const char *path;       // into, through <path>.part: put in place only whole
	int64_t     max_bytes;  // a bigger one refused (QWL_DL_TOO_BIG)
	int64_t     min_bytes;  // a 200 with fewer is no file (QWL_DL_EMPTY)
	// each progress tick, now and total bytes (total 0: unknown): false
	// stops it (QWL_DL_CANCELLED). NULL: never stopped. On the worker.
	qbool     (*go_on)(void *ctx, int64_t now, int64_t total);
	// each piece as it's written (a hash kept as it comes). NULL: none. On the worker.
	void      (*piece)(void *ctx, const void *data, size_t n);
	void       *ctx;
} qwl_dl_t;

// d->url into d->path: an answer put in place only whole and as a 200 of at
// least d->min_bytes, through <path>.part (removed on any failure); no
// session sent (a public file). Returns how it went; *status the HTTP status
// (0: none came); detail curl's own words for QWL_DL_FAILED ("" else).
// Blocks till done: on a worker (a pool's job), never the main thread.
qwl_dl_result_t QWL_Download(const qwl_dl_t *d, long *status, char *detail, size_t detailn);

#endif // QWL_DOWNLOAD_H

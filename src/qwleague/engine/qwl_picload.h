/*
QWLeague UI pictures decoded off the main thread — see qwl_picload.c.
*/
#ifndef QWL_PICLOAD_H
#define QWL_PICLOAD_H

// Ask for gfx/qwl/<name>.png to be decoded (once; asking again while it's
// queued or decoding does nothing).
void  QWL_PicLoad_Request(const char *name);
// Main thread: one finished decode, if any — the caller uploads it
// (R_UploadUIPicPixels) and Q_free()s data. data is NULL when it failed.
qbool QWL_PicLoad_Take(char *name, size_t n, byte **data, int *w, int *h, qbool *alpha);

// True when nothing is queued, decoding or waiting to be uploaded.
qbool QWL_PicLoad_Idle(void);

#endif

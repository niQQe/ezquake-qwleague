/*
QWLeague UI animation streaming: covers and frames played like video from
gfx/qwl/stream/<name>.avif (the website's own files, listed in streams.txt by
tools/qwl_assets.py), decoded ahead on worker threads into one texture per
stream; and our AVIF stills (the release packs its big pictures so:
tools/qwl_pack.py). See qwl_stream.c.
*/
#ifndef QWL_STREAM_H
#define QWL_STREAM_H

// The frame due now of stream `name` ("cover-s1-61", "frame-crimson"), as a
// picture to draw this frame; NULL while the first frame decodes or when the
// stream doesn't exist (draw the still instead).
mpic_t *QWL_Stream_Frame(const char *name);
// Once a frame, before drawing: closes streams nobody has drawn lately.
void    QWL_Stream_Tick(void);
void    QWL_Stream_Start(void);   // its workers (QWL_Host_Init; else on first use)
qbool   QWL_Stream_Idle(void);    // every open stream is showing (the screenshot pass waits for it)

// Our own picture `path` (qwl_pack.c), an AVIF still (its first image), as
// *w x *h RGBA, straight alpha. Returns owned: malloc's (Q_free, which is
// free(), takes it: R_DecodeImageFile's callers do). NULL when it isn't
// ours, isn't AVIF, is broken or past QWL_STILL_MAX a side, there's no memory,
// or the build has no AVIF. Any thread.
#define QWL_STILL_MAX 8192
byte   *QWL_Avif_Still(const char *path, int *w, int *h);

#endif

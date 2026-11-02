/*
QWLeague UI animation streaming: covers and frames played like video from
gfx/qwl/stream/<name>.avif (the website's own files, listed in streams.txt by
tools/qwl_assets.py), decoded ahead on worker threads into one texture per
stream. See qwl_stream.c.
*/
#ifndef QWL_STREAM_H
#define QWL_STREAM_H

// The frame due now of stream `name` ("cover-s1-61", "frame-crimson"), as a
// picture to draw this frame; NULL while the first frame decodes or when the
// stream doesn't exist (draw the still instead).
mpic_t *QWL_Stream_Frame(const char *name);
// Whether `name` is baked as a stream (opens it).
qbool   QWL_Stream_Available(const char *name);
// Once a frame, before drawing: closes streams nobody has drawn lately.
void    QWL_Stream_Tick(void);
void    QWL_Stream_Start(void);
qbool   QWL_Stream_Idle(void);    // every open stream is showing (the screenshot pass waits for it)   // its workers (QWL_Host_Init; else on first use)

#endif

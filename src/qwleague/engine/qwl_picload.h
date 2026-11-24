/*
QWLeague pictures and model textures loaded off the main thread — see
qwl_picload.c. Include after r_texture.h (mpic_t).
*/
#ifndef QWL_PICLOAD_H
#define QWL_PICLOAD_H

typedef enum {
	QWL_PIC_UI,     // gfx/qwl/<name>.png, premultiplied: a screen's picture (qwl_ui_draw.c)
	QWL_PIC_FILE,   // <name>, one of our own .png (qwl_pack.c), as it is: a model's texture (qwl_model3d.c)
} qwl_pic_kind_t;

// Its workers (QWL_Host_Init; else on the first request).
void  QWL_PicLoad_Start(void);

// Ask for a picture, once: asking again while it's on its way does nothing.
// mode: the texture's TEX_* (QWL_PIC_FILE; a UI picture's are fixed).
// Request: wanted on screen now, so it goes ahead of everything prefetched.
// True when it's on its way; false when the queue is full: ask again later.
qbool QWL_PicLoad_Request(qwl_pic_kind_t kind, const char *name, int mode);
qbool QWL_PicLoad_Prefetch(qwl_pic_kind_t kind, const char *name, int mode);

// Main thread, once a frame: puts what's decoded on the GPU a band of rows at
// a time, for about `budget` seconds (always one band, so it moves on). A
// finished model texture goes to qwl_model3d.c (QWL_Model3D_TextureIn); a UI
// picture waits for QWL_PicLoad_Take.
void  QWL_PicLoad_Pump(double budget);

// Main thread: one finished UI picture, if any, ready to draw (its texnum
// invalid when it couldn't be read).
qbool QWL_PicLoad_Take(char *name, size_t n, mpic_t *pic);

// True when nothing is queued, decoding, uploading or waiting to be taken.
qbool QWL_PicLoad_Idle(void);

#endif

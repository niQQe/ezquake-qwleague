/*
QWLeague UI text at exact pixel sizes (FreeType) — see qwl_text.c.
*/
#ifndef QWL_TEXT_H
#define QWL_TEXT_H

typedef struct {
	texture_ref tex;
	float s, t, sw, th;    // texture rect
	int   w, h;            // bitmap size in pixels (0 for a space)
	int   left, top;       // from the pen: right / up to the bitmap's top-left
} qwl_glyph_t;

// Glyph `ch` of font 0 (body) / 1 (display) rasterised at `px` pixels per em
// (on its first draw). False when FreeType or the font file isn't available,
// or it's new and this frame's rasterising budget is spent: draw it from the
// charsets.
qbool QWL_Text_Glyph(int font, int px, unsigned char ch, qwl_glyph_t *out);

#endif

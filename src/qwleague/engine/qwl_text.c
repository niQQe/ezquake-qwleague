/*
QWLeague UI text, rasterised at the exact pixel size it's shown at — see
qwl_text.h.

Charset bitmaps scaled on the GPU never look right at small sizes (soft,
uneven, gritty under nearest filtering). Like a browser, this asks FreeType
for each font at the real pixel size of the text (light hinting, grayscale)
and hands back where each glyph sits so the UI can draw it 1:1 on whole
pixels.

Glyphs are rasterised one at a time, the first time each (font, size,
character) is drawn, and packed into shared atlas pages: a headline at 4K
costs the handful of letters it uses, not a whole alphabet of 400-pixel
glyphs (which took tens of milliseconds and tens of megabytes a size). New
glyphs share a small budget a frame; one past it is drawn from the baked
charset for that frame (QWL_Text_Glyph says no), so a page's first frame
never waits on FreeType.

Fonts: fonts/IBMPlexSans-Medium.ttf (body) and SairaCondensed-ExtraBold.ttf
(display), our own art (qwl_pack.c), shipped with the client. Pages and
glyphs are kept for the session and dropped by a vid_restart. Without
FreeType or the font files every call returns false and the UI falls back to
its baked charsets.
*/

#include "quakedef.h"
#include "qwl_host.h"
#include "r_texture.h"
#include "qwl_text.h"
#include "qwl_pack.h"
#include "r_renderer.h"

#ifdef EZ_FREETYPE_SUPPORT
#include <ft2build.h>
#include FT_FREETYPE_H

#define QT_FIRST    32
#define QT_COUNT    95
#define QT_PAGE     2048     // an atlas page's side
#define QT_PAGES    16
#define QT_GLYPHS   8192     // glyphs kept (a power of two: the hash table)
#define QT_BUDGET   0.003    // seconds a frame rasterising new glyphs
#define QT_MAX_PX   960      // the largest glyph (a headline digit at 4K: well under a page)
#define QT_GAMMA    0.78f    // coverage^gamma: a touch heavier, like browsers on dark ground

typedef struct {
	texture_ref tex;
	int shelf_y, shelf_h, shelf_x;   // the open shelf; below it, free
} qt_page_t;

typedef struct {
	qbool used, failed;              // failed: no room for it, the charset draws it
	short font, px;
	unsigned char ch;
	qwl_glyph_t g;
} qt_glyph_t;

static FT_Library  lib;
static FT_Face     faces[2];
static byte       *face_files[2];     // their bytes (owned: FreeType reads them as long as a face lives, the session)
static int         face_px[2];        // the size each face is set to
static qbool       tried;
static qt_page_t   pages[QT_PAGES];
static int         num_pages;
static qt_glyph_t  glyphs[QT_GLYPHS];
static int         restart_seen = -1;
static byte        gamma_lut[256];
static double      budget_frame = -1, budget_used;
static const char *const files[2] = { "IBMPlexSans-Medium.ttf", "SairaCondensed-ExtraBold.ttf" };

static qbool Init(void)
{
	int i;
	if (tried) return lib != NULL;
	tried = true;
	for (i = 0; i < 256; i++) gamma_lut[i] = (byte)(powf(i / 255.0f, QT_GAMMA) * 255 + 0.5f);
	if (FT_Init_FreeType(&lib)) {
		lib = NULL;
		return false;
	}
	for (i = 0; i < 2; i++) {
		char path[MAX_QPATH];
		size_t len = 0;
		qbool named = snprintf(path, sizeof(path), "fonts/%s", files[i]) < (int)sizeof(path);
		face_files[i] = named ? QWL_Pack_Read(path, &len) : NULL;   // (QWL_PACK_READ_MAX keeps len within an FT_Long)
		if (!face_files[i] || FT_New_Memory_Face(lib, face_files[i], (FT_Long)len, 0, &faces[i])) {
			Com_Printf("qwl text: missing %s - using the baked charsets\n", path);
			free(face_files[i]);
			face_files[i] = NULL;
			faces[i] = NULL;
		}
	}
	return true;
}

// A vid_restart freed the pages: every glyph is made again as it's drawn.
static void Forget(void)
{
	memset(pages, 0, sizeof(pages));
	num_pages = 0;
	memset(glyphs, 0, sizeof(glyphs));
	restart_seen = vid_restart_count;
}

static unsigned Hash(int font, int px, unsigned char ch)
{
	return ((unsigned)font * 2654435761u ^ (unsigned)px * 40503u ^ ch * 2246822519u) & (QT_GLYPHS - 1);
}

// Room for a w x h box (its 1-pixel clear border included): a shelf of the
// newest page, a new shelf under it, else a new page. False when full.
static qbool Place(int w, int h, qt_page_t **page, int *x, int *y)
{
	qt_page_t *p = num_pages ? &pages[num_pages - 1] : NULL;
	if (w > QT_PAGE || h > QT_PAGE) return false;
	if (p && p->shelf_x + w > QT_PAGE) {                // the shelf's full: a new one under it
		p->shelf_y += p->shelf_h;
		p->shelf_x = p->shelf_h = 0;
	}
	if (!p || p->shelf_y + h > QT_PAGE) {               // the page is: a new page
		if (num_pages >= QT_PAGES) {
			QWL_TableFull("glyph pages (QT_PAGES)", QT_PAGES);
			return false;
		}
		p = &pages[num_pages];
		memset(p, 0, sizeof(*p));
		p->tex = R_LoadTexture(va("qwltext:page%d", num_pages), QT_PAGE, QT_PAGE, NULL, TEX_ALPHA | TEX_NOCOMPRESS | TEX_NOSCALE | TEX_NO_TEXTUREMODE, 4);
		if (!R_TextureReferenceIsValid(p->tex)) return false;
		renderer.TextureWrapModeClamp(p->tex);
		renderer.TextureSetFiltering(p->tex, texture_minification_linear, texture_magnification_linear);   // made empty: no filtering set yet
		num_pages++;
	}
	*page = p;
	*x = p->shelf_x;
	*y = p->shelf_y;
	p->shelf_x += w;
	p->shelf_h = max(p->shelf_h, h);
	return true;
}

// Rasterises one glyph into a page. Its box is uploaded with a clear border,
// so filtering at the glyph's edge only ever reads transparent texels.
static qbool Rasterise(qt_glyph_t *e, int font, int px, unsigned char ch)
{
	FT_Face face = faces[font];
	FT_GlyphSlot gs;
	qt_page_t *page;
	int gw, gh, bw, bh, x, y, r, c;
	byte *box;

	if (face_px[font] != px) {
		if (FT_Set_Pixel_Sizes(face, 0, px)) return false;
		face_px[font] = px;
	}
	if (FT_Load_Char(face, ch, FT_LOAD_RENDER | FT_LOAD_TARGET_LIGHT)) return false;
	gs = face->glyph;
	gw = gs->bitmap.width;
	gh = gs->bitmap.rows;
	memset(e, 0, sizeof(*e));
	e->used = true;
	e->font = font;
	e->px = px;
	e->ch = ch;
	e->g.left = gs->bitmap_left;
	e->g.top = gs->bitmap_top;
	if (gw <= 0 || gh <= 0) return true;   // a space: nothing to draw
	bw = gw + 2;
	bh = gh + 2;
	if (!Place(bw, bh, &page, &x, &y)) return false;
	box = (byte *)Q_calloc((size_t)bw * (size_t)bh, 4);   // (bw, bh fit a page: Place)
	for (r = 0; r < gh; r++) {
		const byte *src = gs->bitmap.buffer + r * gs->bitmap.pitch;
		byte *o = box + ((r + 1) * bw + 1) * 4;
		for (c = 0; c < gw; c++, o += 4) o[0] = o[1] = o[2] = o[3] = gamma_lut[src[c]];   // premultiplied white
	}
	renderer.TextureReplaceSubImageRGBA(page->tex, x, y, bw, bh, box);
	Q_free(box);
	e->g.tex = page->tex;
	e->g.w = gw;
	e->g.h = gh;
	e->g.s = (float)(x + 1) / QT_PAGE;
	e->g.t = (float)(y + 1) / QT_PAGE;
	e->g.sw = (float)gw / QT_PAGE;
	e->g.th = (float)gh / QT_PAGE;
	return true;
}

qbool QWL_Text_Glyph(int font, int px, unsigned char ch, qwl_glyph_t *out)
{
	unsigned h, i, n;
	qt_glyph_t *e;
	double t0;

	if (font < 0 || font > 1 || px < 4 || px > QT_MAX_PX || ch < QT_FIRST || ch >= QT_FIRST + QT_COUNT) return false;
	if (!Init() || !faces[font]) return false;
	if (restart_seen != vid_restart_count) Forget();
	for (n = 0, i = h = Hash(font, px, ch); n < QT_GLYPHS; n++, i = (i + 1) & (QT_GLYPHS - 1)) {
		e = &glyphs[i];
		if (!e->used) break;
		if (e->font == font && e->px == px && e->ch == ch) {
			*out = e->g;
			return !e->failed;
		}
	}
	if (n >= QT_GLYPHS) {
		QWL_TableFull("glyphs (QT_GLYPHS)", QT_GLYPHS);
		return false;
	}

	// new: within this frame's budget, else the charset draws it this frame
	if (budget_frame != curtime) {
		budget_frame = curtime;
		budget_used = 0;
	}
	if (budget_used >= QT_BUDGET) return false;
	t0 = Sys_DoubleTime();
	if (!Rasterise(e, font, px, ch)) {
		memset(e, 0, sizeof(*e));
		e->used = e->failed = true;
		e->font = font;
		e->px = px;
		e->ch = ch;
	}
	budget_used += Sys_DoubleTime() - t0;
	if (e->failed) return false;
	*out = e->g;
	return true;
}

#else

qbool QWL_Text_Glyph(int font, int px, unsigned char ch, qwl_glyph_t *out)
{
	return false;
}

#endif

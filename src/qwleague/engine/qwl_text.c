/*
QWLeague UI text, rasterised at the exact pixel size it's shown at — see
qwl_text.h.

Charset bitmaps scaled on the GPU never look right at small sizes (soft,
uneven, gritty under nearest filtering). Like a browser, this asks FreeType
for each font at the real pixel size of the text (light hinting, grayscale),
packs the 95 printable ASCII glyphs of that size into one texture, and hands
back where each glyph sits so the UI can draw it 1:1 on whole pixels.

Fonts: <gamedir>/fonts/IBMPlexSans-Medium.ttf (body) and
SairaCondensed-ExtraBold.ttf (display), shipped with the client. Atlases are
made on first use per (font, size), kept for the session, and rebuilt after a
vid_restart. Without FreeType or the font files every call returns false and
the UI falls back to its baked charsets.
*/

#include "quakedef.h"
#include "r_texture.h"
#include "qwl_text.h"
#include "r_renderer.h"

#ifdef EZ_FREETYPE_SUPPORT
#include <ft2build.h>
#include FT_FREETYPE_H

#define QT_FIRST   32
#define QT_COUNT   95
#define QT_ATLASES 256   // every (font, size) the screens use stays resident: no rebuilding in a frame
#define QT_GAMMA   0.78f    // coverage^gamma: a touch heavier, like browsers on dark ground

typedef struct {
	qbool used;
	int   font, px, restart_seen;
	texture_ref tex;
	qwl_glyph_t g[QT_COUNT];
} qt_atlas_t;

static FT_Library  lib;
static FT_Face     faces[2];
static qbool       tried;
static qt_atlas_t  atlases[QT_ATLASES];
static const char *files[2] = { "IBMPlexSans-Medium.ttf", "SairaCondensed-ExtraBold.ttf" };

extern int vid_restart_count;

static qbool Init(void)
{
	int i;
	if (tried) return lib != NULL;
	tried = true;
	if (FT_Init_FreeType(&lib)) {
		lib = NULL;
		return false;
	}
	for (i = 0; i < 2; i++) {
		if (FT_New_Face(lib, va("%s/fonts/%s", com_gamedir, files[i]), 0, &faces[i])) {
			Com_Printf("qwl text: missing %s/fonts/%s - using the baked charsets\n", com_gamedir, files[i]);
			faces[i] = NULL;
		}
	}
	return true;
}

// Rasterise font at px and pack its glyphs into one texture (shelf packing).
static qbool Build(qt_atlas_t *a, int font, int px)
{
	FT_Face face = faces[font];
	int w = px <= 28 ? 256 : px <= 56 ? 512 : px <= 110 ? 1024 : px <= 220 ? 2048 : 4096, h = 0, x = 1, y = 1, row = 0, i, pass;
	byte *rgba = NULL;

	if (!face || FT_Set_Pixel_Sizes(face, 0, px)) return false;
	// pass 0 measures the height the shelves need, pass 1 renders into it
	for (pass = 0; pass < 2; pass++) {
		x = 1; y = 1; row = 0;
		for (i = 0; i < QT_COUNT; i++) {
			FT_GlyphSlot gs;
			int gw, gh, r, c;
			if (FT_Load_Char(face, QT_FIRST + i, FT_LOAD_RENDER | FT_LOAD_TARGET_LIGHT)) continue;
			gs = face->glyph;
			gw = gs->bitmap.width;
			gh = gs->bitmap.rows;
			if (x + gw + 1 > w) { x = 1; y += row + 1; row = 0; }
			if (pass == 1) {
				qwl_glyph_t *g = &a->g[i];
				g->w = gw; g->h = gh;
				g->left = gs->bitmap_left;
				g->top = gs->bitmap_top;
				g->s = (float)x / w; g->t = (float)y / h;
				g->sw = (float)gw / w; g->th = (float)gh / h;
				for (r = 0; r < gh; r++) {
					for (c = 0; c < gw; c++) {
						float cov = gs->bitmap.buffer[r * gs->bitmap.pitch + c] / 255.0f;
						byte v = (byte)(powf(cov, QT_GAMMA) * 255 + 0.5f);
						byte *o = rgba + ((y + r) * w + (x + c)) * 4;
						o[0] = o[1] = o[2] = o[3] = v;               // premultiplied white
					}
				}
			}
			x += gw + 1;
			row = max(row, gh);
		}
		if (pass == 0) {
			h = y + row + 1;
			h = (h + 3) & ~3;
			rgba = (byte *)Q_calloc(w * h, 4);
		}
	}
	a->tex = R_LoadTexture(va("qwltext:%d:%d", font, px), w, h, rgba, TEX_ALPHA | TEX_NOCOMPRESS | TEX_NOSCALE | TEX_NO_TEXTUREMODE, 4);
	Q_free(rgba);
	if (!R_TextureReferenceIsValid(a->tex)) return false;
	renderer.TextureWrapModeClamp(a->tex);
	for (i = 0; i < QT_COUNT; i++) a->g[i].tex = a->tex;
	return true;
}

// The atlas of (font, px), built on first use. The last few asked are
// remembered: a string is drawn at one size, so its glyphs all hit the cache.
static qt_atlas_t *Atlas(int font, int px)
{
	static qt_atlas_t *recent[4];
	static int recent_next;
	qt_atlas_t *a = NULL, *spare = NULL;
	int i;
	if (font < 0 || font > 1 || px < 4 || px > 480) return NULL;   // huge display figures stay sharp at 4K
	for (i = 0; i < 4; i++) {
		qt_atlas_t *r = recent[i];
		if (r && r->used && r->font == font && r->px == px && r->restart_seen == vid_restart_count) return r;
	}
	if (!Init() || !faces[font]) return NULL;
	for (i = 0; i < QT_ATLASES && !a; i++) {
		if (atlases[i].used && atlases[i].font == font && atlases[i].px == px) a = &atlases[i];
		else if (!atlases[i].used && !spare) spare = &atlases[i];
	}
	if (a && a->restart_seen != vid_restart_count) {        // vid_restart freed the texture
		a->used = false;
		spare = a;
		a = NULL;
	}
	if (!a) {
		if (!spare) {
			// full: reuse a slot, giving its texture back first
			spare = &atlases[(font * 131 + px) % QT_ATLASES];
			if (spare->restart_seen == vid_restart_count && R_TextureReferenceIsValid(spare->tex)) R_DeleteTexture(&spare->tex);
			for (i = 0; i < 4; i++) if (recent[i] == spare) recent[i] = NULL;
		}
		memset(spare, 0, sizeof(*spare));
		if (!Build(spare, font, px)) return NULL;
		spare->used = true;
		spare->font = font;
		spare->px = px;
		spare->restart_seen = vid_restart_count;
		a = spare;
	}
	recent[recent_next] = a;
	recent_next = (recent_next + 1) & 3;
	return a;
}

qbool QWL_Text_Glyph(int font, int px, unsigned char ch, qwl_glyph_t *out)
{
	qt_atlas_t *a;
	if (ch < QT_FIRST || ch >= QT_FIRST + QT_COUNT || !(a = Atlas(font, px))) return false;
	*out = a->g[ch - QT_FIRST];
	return true;
}

const qwl_glyph_t *QWL_Text_Glyphs(int font, int px)
{
	qt_atlas_t *a = Atlas(font, px);
	return a ? a->g : NULL;
}

#else

qbool QWL_Text_Glyph(int font, int px, unsigned char ch, qwl_glyph_t *out)
{
	return false;
}

const qwl_glyph_t *QWL_Text_Glyphs(int font, int px)
{
	return NULL;
}

#endif

/*
QWLeague Setup's drawing core (qwl_setup_gfx.c), shared by the window's
drawing (qwl_setup_draw.c) and its carousel (qwl_setup_show.c): one canvas
(a 32-bit DIB the size of the window), images (premultiplied BGRA) drawn on
it smoothly at any size, opacity and turn, rounded fills, text by GDI or as
an image (so it can fade and scale), and the card's shape and shadow put on
last. The window's thread only.
*/

#ifndef QWL_SETUP_GFX_H
#define QWL_SETUP_GFX_H

#include "qwl_setup.h"

// the client's tokens (src/qwleague/generated/qwl_theme.h: keep them in step)
#define HEX_BG         0x08080a
#define HEX_SURFACE    0x101014
#define HEX_SURFACE_2  0x1d1d24
#define HEX_SURFACE_3  0x262630
#define HEX_FOOT       0x0b0b0e
#define HEX_FG         0xededee
#define HEX_FG_2       0xbabac2
#define HEX_FG_3       0x7c7c88
#define HEX_ACCENT     0xff3b1f
#define HEX_ACCENT_HOT 0xff5a3c
#define HEX_WIN        0x34d977
#define HEX_LOSS       0xff3050
#define HEX_WHITE      0xffffff
#define HEX_PURPLE     0xa55aff   // the rank-up's (the master tier's)

// The client's two faces as GDI names them (the program's own, put in by Draw_Init: RES_FONT_*).
#define FACE_BODY      L"IBM Plex Sans Medm"
#define FACE_DISPLAY   L"Saira Condensed ExtraBold"

#define SHOW_W         460        // the carousel's width (units at scale 1): the card's left panel

// An image: premultiplied BGRA, owned (Img_Free).
typedef struct {
	uint32_t *px;
	int       w, h;
} img_t;

// Where an image goes: its middle, its size there, its opacity (0-1), its turn (radians).
typedef struct {
	float x, y, w, h;
	float alpha;
	float angle;
} place_t;

// Text drawn as an image: its face, size (px at 96 DPI), colour, letter spacing (px), and the width it wraps at (0: one line).
typedef struct {
	const wchar_t *face;
	int            px;
	int            hex;
	int            track;
	int            wrap;
} text_style_t;

// ---- the canvas

// Made (again) w x h; false when there's no memory for it.
qbool Gfx_Canvas(int w, int h);
void  Gfx_Free(void);
// Its DC (for GDI's lines; NULL before Gfx_Canvas).
HDC   Gfx_DC(void);
// text's (UTF-8) width in px in font, no letter spacing; false when it can't be measured.
qbool Gfx_TextWidth(HFONT font, const char *text, int *px);
// Everything cleared (transparent black), the clip off.
void  Gfx_Clear(void);
// Fills and images drawn only inside r from now (Gfx_NoClip: anywhere).
void  Gfx_Clip(RECT r);
void  Gfx_NoClip(void);
// r filled with hex at alpha, its corners rounded by rad, its edges smooth.
void  Gfx_Fill(RECT r, int rad, int hex, float alpha);
// img drawn at `at` (bilinear: smooth at any size and turn).
void  Gfx_Blit(const img_t *img, const place_t *at);
// The pixels in r darkened by map (a byte a pixel, r's size: 255 black).
void  Gfx_Darken(RECT r, const uint8_t *map);
// text (UTF-8) by GDI in r: its font, colour and DrawText flags; a
// label's letters spread by track px (one line: placed here, as DrawText
// centres without the spread).
void  Gfx_Text(RECT r, HFONT font, int hex, UINT flags, const char *text);
void  Gfx_Track(int track);
// The card's shape and shadow (Gfx_Shape: once per size; rad its corners)
// put on what's drawn, then the window shown with it.
qbool Gfx_Shape(RECT card, int rad, int reach, int drop);
void  Gfx_Present(HWND wnd);

// ---- images

qbool Img_Make(img_t *img, int w, int h);
void  Img_Free(img_t *img);
// A picture from the program's resources (PNG or JPEG), scaled to w x h
// (h 0: by its aspect; cover: filled, cropped to the middle); false when
// it can't be read.
qbool Img_Resource(img_t *img, int id, int w, int h);
qbool Img_Cover(img_t *img, int id, int w, int h);
// A soft disc d across, hex, alpha a in the middle fading out (k: how fast).
qbool Img_Glow(img_t *img, int d, int hex, float a, float k);
// A ring d across, from inner to outer (fractions of the radius), hex;
// sweep: its alpha turning round it (a spinner's), else even.
qbool Img_Ring(img_t *img, int d, float inner, float outer, int hex);
qbool Img_Sweep(img_t *img, int d, float inner, float outer, int hex);
// face at px (its size as drawn), smoothed as quality says (CLEARTYPE_QUALITY,
// ANTIALIASED_QUALITY); owned: DeleteObject. NULL when it can't be made.
HFONT Gfx_Font(const wchar_t *face, int px, DWORD quality);
// text (UTF-8) in style as an image (its size, as it's drawn); false when there's none.
qbool Img_Text(img_t *img, const text_style_t *style, const char *text);

// ---- the carousel (qwl_setup_show.c)

// Its pictures and text made for a scale and a panel pw x ph px (again).
void Show_Art(float scale, int pw, int ph);
void Show_Free(void);
// The carousel drawn in p at now (Gfx_Now), its slide moving on with the time.
void Show_Draw(RECT p, double now);
// Slide i on (a bar pressed; SETUP_SLIDES of them); bar i's place in p.
void Show_Jump(int i);
RECT Show_Dot(RECT p, int i);

// ---- time and easing

double Gfx_Now(void);   // seconds, monotonic (the performance counter)
float  Ease_Out(float k);       // cubic
float  Ease_Expo(float k);      // fast then slow (the captions')
float  Ease_Back(float k);      // past and back (a pop)
float  Clamp01(float k);
// How far t (seconds since) is into a part from `from`, `len` long: 0-1.
float  Part(double t, double from, double len);

#endif // QWL_SETUP_GFX_H

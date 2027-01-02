/*
QWLeague Setup's drawing core — see qwl_setup_gfx.h. Everything is drawn
into one canvas by hand (smooth images and fills: bilinear, premultiplied)
or by GDI (text); the card's shape and shadow last, then the canvas is the
layered window's picture (UpdateLayeredWindow). Pictures are decoded and
scaled by WIC.
*/

#include "qwl_setup_gfx.h"

#define COBJMACROS
#include <objbase.h>
#include <wincodec.h>
#include <math.h>

static struct {
	HDC       dc;
	HBITMAP   bmp;
	HGDIOBJ   was;
	uint32_t *px;
	int       w, h;
	RECT      clip;
	uint8_t  *cover, *shade;   // per pixel: how much is card (0-255), the shadow's under the rest
	int       track;           // Gfx_Text's letter spacing, px
} cv;

// ---------------------------------------------------------------------------
// pixels

static uint8_t Byte(float v)
{
	return v <= 0 ? 0 : v >= 1 ? 255 : (uint8_t)(v * 255 + 0.5f);
}

static uint32_t Premul(int hex, float a)
{
	unsigned k = Byte(a);
	return ((uint32_t)k << 24) | ((((hex >> 16) & 0xff) * k / 255) << 16) | ((((hex >> 8) & 0xff) * k / 255) << 8)
	       | ((hex & 0xff) * k / 255);
}

// src (premultiplied) over *dst.
static void Over(uint32_t *dst, uint32_t src)
{
	unsigned a = src >> 24, k = 255 - a, d = *dst;
	if (!a) return;
	if (a == 255) {
		*dst = src;
		return;
	}
	*dst = (((src >> 24) + ((d >> 24) * k + 127) / 255) << 24) | ((((src >> 16) & 0xff) + (((d >> 16) & 0xff) * k + 127) / 255) << 16)
	       | ((((src >> 8) & 0xff) + (((d >> 8) & 0xff) * k + 127) / 255) << 8) | ((src & 0xff) + ((d & 0xff) * k + 127) / 255);
}

// p scaled by a (0-256).
static uint32_t Scale(uint32_t p, unsigned a)
{
	return ((((p >> 24) * a) >> 8) << 24) | (((((p >> 16) & 0xff) * a) >> 8) << 16) | (((((p >> 8) & 0xff) * a) >> 8) << 8)
	       | (((p & 0xff) * a) >> 8);
}

// img at (x, y), 0 outside it.
static uint32_t At(const img_t *img, int x, int y)
{
	return x < 0 || y < 0 || x >= img->w || y >= img->h ? 0 : img->px[y * img->w + x];
}

// img sampled at (u, v) between its pixels' middles, bilinear.
static uint32_t Sample(const img_t *img, float u, float v)
{
	int x = (int)floorf(u), y = (int)floorf(v);
	unsigned fx = (unsigned)((u - x) * 256), fy = (unsigned)((v - y) * 256);
	uint32_t a = At(img, x, y), b = At(img, x + 1, y), c = At(img, x, y + 1), d = At(img, x + 1, y + 1), out = 0;
	int shift;
	for (shift = 0; shift < 32; shift += 8) {
		unsigned top = ((a >> shift) & 0xff) * (256 - fx) + ((b >> shift) & 0xff) * fx;
		unsigned low = ((c >> shift) & 0xff) * (256 - fx) + ((d >> shift) & 0xff) * fx;
		out |= ((top * (256 - fy) + low * fy) >> 16) << shift;
	}
	return out;
}

// ---------------------------------------------------------------------------
// the canvas

static HBITMAP Dib(int w, int h, uint32_t **bits)
{
	BITMAPINFO bi;
	memset(&bi, 0, sizeof(bi));
	bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
	bi.bmiHeader.biWidth = w;
	bi.bmiHeader.biHeight = -h;
	bi.bmiHeader.biPlanes = 1;
	bi.bmiHeader.biBitCount = 32;
	bi.bmiHeader.biCompression = BI_RGB;
	return CreateDIBSection(NULL, &bi, DIB_RGB_COLORS, (void **)bits, NULL, 0);
}

void Gfx_Free(void)
{
	if (cv.dc) {
		SelectObject(cv.dc, cv.was);
		DeleteDC(cv.dc);
	}
	if (cv.bmp) DeleteObject(cv.bmp);
	free(cv.cover);
	free(cv.shade);
	memset(&cv, 0, sizeof(cv));
}

qbool Gfx_Canvas(int w, int h)
{
	Gfx_Free();
	if (!(cv.bmp = Dib(w, h, &cv.px)) || !(cv.dc = CreateCompatibleDC(NULL))) {
		Gfx_Free();
		return false;
	}
	cv.was = SelectObject(cv.dc, cv.bmp);
	cv.w = w;
	cv.h = h;
	SetBkMode(cv.dc, TRANSPARENT);
	Gfx_NoClip();
	return true;
}

HDC Gfx_DC(void)
{
	return cv.dc;
}

HFONT Gfx_Font(const wchar_t *face, int px, DWORD quality)
{
	return CreateFontW(-px, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, quality,
	                   DEFAULT_PITCH, face);
}

qbool Gfx_TextWidth(HFONT font, const char *text, int *px)
{
	wchar_t w[SETUP_WHY];
	HGDIOBJ was;
	SIZE size;
	qbool ok;
	if (!cv.dc || !Setup_Wide(text, w, sizeof(w) / sizeof(w[0]))) return false;
	was = SelectObject(cv.dc, font);
	SetTextCharacterExtra(cv.dc, 0);
	ok = GetTextExtentPoint32W(cv.dc, w, (int)wcslen(w), &size);
	SelectObject(cv.dc, was);
	if (ok) *px = size.cx;
	return ok;
}

void Gfx_Clear(void)
{
	GdiFlush();
	memset(cv.px, 0, (size_t)cv.w * cv.h * 4);
	Gfx_NoClip();
}

void Gfx_Clip(RECT r)
{
	RECT all;
	SetRect(&all, 0, 0, cv.w, cv.h);
	IntersectRect(&cv.clip, &r, &all);
}

void Gfx_NoClip(void)
{
	SetRect(&cv.clip, 0, 0, cv.w, cv.h);
}

// How far (x, y)'s middle is outside the rounded rect r (radius rad): < 0 inside.
static float Outside(const RECT *r, float rad, int x, int y)
{
	float cx = x + 0.5f, cy = y + 0.5f, dx = 0, dy = 0;
	if (cx < r->left + rad) dx = r->left + rad - cx;
	else if (cx > r->right - rad) dx = cx - (r->right - rad);
	if (cy < r->top + rad) dy = r->top + rad - cy;
	else if (cy > r->bottom - rad) dy = cy - (r->bottom - rad);
	if (dx > 0 || dy > 0) return sqrtf(dx * dx + dy * dy) - rad;
	return -min(min(cx - r->left, r->right - cx), min(cy - r->top, r->bottom - cy));
}

void Gfx_Fill(RECT r, int rad, int hex, float alpha)
{
	uint32_t full = Premul(hex, alpha);
	RECT in;
	int x, y;
	if (alpha <= 0 || !IntersectRect(&in, &r, &cv.clip)) return;
	GdiFlush();   // (GDI's text first)
	rad = min(rad, min(r.right - r.left, r.bottom - r.top) / 2);
	for (y = in.top; y < in.bottom; y++) {
		for (x = in.left; x < in.right; x++) {
			float k = 0.5f - Outside(&r, (float)rad, x, y);   // (square: inside's a whole pixel in)
			if (k >= 1) Over(&cv.px[y * cv.w + x], full);
			// cppcheck-suppress knownConditionTrueFalse ; k varies by pixel (Outside): cppcheck reads its min() as a constant
			else if (k > 0) Over(&cv.px[y * cv.w + x], Premul(hex, alpha * k));
		}
	}
}

void Gfx_Blit(const img_t *img, const place_t *at)
{
	float c = cosf(at->angle), s = sinf(at->angle), sx, sy, hw = at->w / 2, hh = at->h / 2, ex, ey;
	unsigned a = (unsigned)(Clamp01(at->alpha) * 256);
	int x, y, x0, x1, y0, y1;
	if (!img->px || a == 0 || at->w < 1 || at->h < 1) return;
	GdiFlush();
	sx = img->w / at->w;
	sy = img->h / at->h;
	ex = fabsf(c) * hw + fabsf(s) * hh;
	ey = fabsf(s) * hw + fabsf(c) * hh;
	x0 = max((int)floorf(at->x - ex), (int)cv.clip.left);
	x1 = min((int)ceilf(at->x + ex), (int)cv.clip.right);
	y0 = max((int)floorf(at->y - ey), (int)cv.clip.top);
	y1 = min((int)ceilf(at->y + ey), (int)cv.clip.bottom);
	for (y = y0; y < y1; y++) {
		for (x = x0; x < x1; x++) {
			float dx = x + 0.5f - at->x, dy = y + 0.5f - at->y;
			float u = (dx * c + dy * s) * sx + img->w / 2.0f - 0.5f, v = (dy * c - dx * s) * sy + img->h / 2.0f - 0.5f;
			if (u <= -1 || v <= -1 || u >= img->w || v >= img->h) continue;
			Over(&cv.px[y * cv.w + x], a >= 256 ? Sample(img, u, v) : Scale(Sample(img, u, v), a));
		}
	}
}

void Gfx_Darken(RECT r, const uint8_t *map)
{
	int x, y, w = r.right - r.left;
	GdiFlush();
	for (y = max((int)r.top, 0); y < min((int)r.bottom, cv.h); y++) {
		for (x = max((int)r.left, 0); x < min((int)r.right, cv.w); x++) {
			unsigned k = 255 - map[(y - r.top) * w + (x - r.left)];
			uint32_t *p = &cv.px[y * cv.w + x];
			*p = (*p & 0xff000000u) | (((((*p >> 16) & 0xff) * k) / 255) << 16) | (((((*p >> 8) & 0xff) * k) / 255) << 8)
			     | (((*p & 0xff) * k) / 255);
		}
	}
}

void Gfx_Track(int track)
{
	cv.track = track;
}

void Gfx_Text(RECT r, HFONT font, int hex, UINT flags, const char *text)
{
	wchar_t w[SETUP_WHY * 2];
	HGDIOBJ was;
	SIZE size;
	if (!Setup_Wide(text, w, sizeof(w) / sizeof(w[0]))) return;
	was = SelectObject(cv.dc, font);   // (put back after: a font left selected can't be deleted)
	SetTextColor(cv.dc, RGB((hex >> 16) & 0xff, (hex >> 8) & 0xff, hex & 0xff));
	SetTextCharacterExtra(cv.dc, cv.track);
	if (cv.track && (flags & (DT_CENTER | DT_RIGHT)) && GetTextExtentPoint32W(cv.dc, w, (int)wcslen(w), &size)) {
		size.cx -= cv.track;   // (the spread after the last letter)
		r.left = (flags & DT_RIGHT) ? r.right - size.cx : (r.left + r.right - size.cx) / 2;
		r.right = r.left + size.cx + cv.track;
		flags &= ~(UINT)(DT_CENTER | DT_RIGHT);
	}
	DrawTextW(cv.dc, w, -1, &r, flags | DT_NOPREFIX);
	SelectObject(cv.dc, was);
	cv.track = 0;
}

qbool Gfx_Shape(RECT card, int rad, int reach, int drop)
{
	RECT low = card;
	int x, y;
	free(cv.cover);
	free(cv.shade);
	cv.cover = (uint8_t *)malloc((size_t)cv.w * cv.h);
	cv.shade = (uint8_t *)malloc((size_t)cv.w * cv.h);
	if (!cv.cover || !cv.shade) {   // (both or neither: Gfx_Present reads both)
		free(cv.cover);
		free(cv.shade);
		cv.cover = cv.shade = NULL;
		return false;
	}
	OffsetRect(&low, 0, drop);
	for (y = 0; y < cv.h; y++) {
		for (x = 0; x < cv.w; x++) {
			float d = Outside(&low, (float)rad, x, y) / (float)reach;
			cv.cover[y * cv.w + x] = Byte(0.5f - Outside(&card, (float)rad, x, y));
			cv.shade[y * cv.w + x] = Byte(d < 0 ? 0.55f : 0.55f * (1 - d) * (1 - d));
		}
	}
	return true;
}

// The shape put on: the card's pixels opaque, its corners smooth (premultiplied), the shadow under the rest.
static void PutShape(void)
{
	uint32_t *p = cv.px, c;
	int i, n = cv.w * cv.h;
	unsigned k, a;
	GdiFlush();
	for (i = 0; i < n; i++, p++) {
		k = cv.cover[i];
		if (k == 255) {
			*p |= 0xff000000u;
			continue;
		}
		c = *p;
		a = k + cv.shade[i] * (255 - k) / 255;
		*p = (a << 24) | ((((c >> 16) & 0xff) * k / 255) << 16) | ((((c >> 8) & 0xff) * k / 255) << 8) | ((c & 0xff) * k / 255);
	}
}

void Gfx_Present(HWND wnd)
{
	BLENDFUNCTION bf = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
	POINT src = { 0, 0 }, at;
	SIZE size;
	RECT wr;
	if (!cv.dc || !cv.cover) return;
	PutShape();
	GetWindowRect(wnd, &wr);
	at.x = wr.left;
	at.y = wr.top;
	size.cx = cv.w;
	size.cy = cv.h;
	UpdateLayeredWindow(wnd, NULL, &at, &size, cv.dc, &src, 0, &bf, ULW_ALPHA);
}

// ---------------------------------------------------------------------------
// images

qbool Img_Make(img_t *img, int w, int h)
{
	img->w = w;
	img->h = h;
	img->px = w > 0 && h > 0 ? (uint32_t *)calloc((size_t)w * h, 4) : NULL;
	return img->px != NULL;
}

void Img_Free(img_t *img)
{
	free(img->px);
	memset(img, 0, sizeof(*img));
}

// The resource's picture decoded (WIC) into *src (the caller's to release); false when it can't be.
static qbool Decode(IWICImagingFactory *wic, int id, IWICBitmapSource **src)
{
	HINSTANCE inst = GetModuleHandleW(NULL);
	HRSRC r = FindResourceW(inst, MAKEINTRESOURCEW(id), (LPCWSTR)RT_RCDATA);
	HGLOBAL g = r ? LoadResource(inst, r) : NULL;
	IWICStream *stream = NULL;
	IWICBitmapDecoder *dec = NULL;
	IWICBitmapFrameDecode *frame = NULL;
	IWICFormatConverter *conv = NULL;   // (the factory's, not WICConvertBitmapSource: windowscodecs.dll isn't imported)
	qbool ok = g && SUCCEEDED(IWICImagingFactory_CreateStream(wic, &stream))
	           && SUCCEEDED(IWICStream_InitializeFromMemory(stream, (BYTE *)LockResource(g), SizeofResource(inst, r)))
	           && SUCCEEDED(IWICImagingFactory_CreateDecoderFromStream(wic, (IStream *)stream, NULL, WICDecodeMetadataCacheOnLoad, &dec))
	           && SUCCEEDED(IWICBitmapDecoder_GetFrame(dec, 0, &frame))
	           && SUCCEEDED(IWICImagingFactory_CreateFormatConverter(wic, &conv))
	           && SUCCEEDED(IWICFormatConverter_Initialize(conv, (IWICBitmapSource *)frame, &GUID_WICPixelFormat32bppPBGRA,
	                                                       WICBitmapDitherTypeNone, NULL, 0.0, WICBitmapPaletteTypeCustom));
	if (ok) *src = (IWICBitmapSource *)conv;   // (the caller's now)
	else if (conv) IWICFormatConverter_Release(conv);
	if (frame) IWICBitmapFrameDecode_Release(frame);
	if (dec) IWICBitmapDecoder_Release(dec);
	if (stream) IWICStream_Release(stream);
	return ok;
}

// The resource's picture, its middle (sw x sh of it, cropped) scaled to w x h into img.
static qbool Scaled(img_t *img, int id, int w, int h, qbool cover)
{
	IWICImagingFactory *wic = NULL;
	IWICBitmapSource *src = NULL;
	IWICBitmapClipper *clip = NULL;
	IWICBitmapScaler *scale = NULL;
	UINT pw = 0, ph = 0;
	WICRect crop;
	qbool ok = false;
	if (FAILED(CoCreateInstance(&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER, &IID_IWICImagingFactory, (void **)&wic))) {
		return false;
	}
	if (Decode(wic, id, &src) && SUCCEEDED(IWICBitmapSource_GetSize(src, &pw, &ph)) && pw && ph) {
		if (!h) h = (int)((double)w * ph / pw + 0.5);
		crop.Width = cover ? (INT)min((double)pw, (double)ph * w / h) : (INT)pw;
		crop.Height = cover ? (INT)min((double)ph, (double)pw * h / w) : (INT)ph;
		crop.X = ((INT)pw - crop.Width) / 2;
		crop.Y = ((INT)ph - crop.Height) / 2;
		ok = SUCCEEDED(IWICImagingFactory_CreateBitmapClipper(wic, &clip)) && SUCCEEDED(IWICBitmapClipper_Initialize(clip, src, &crop))
		     && SUCCEEDED(IWICImagingFactory_CreateBitmapScaler(wic, &scale))
		     && SUCCEEDED(IWICBitmapScaler_Initialize(scale, (IWICBitmapSource *)clip, (UINT)w, (UINT)h, WICBitmapInterpolationModeFant))
		     && Img_Make(img, w, h) && SUCCEEDED(IWICBitmapScaler_CopyPixels(scale, NULL, (UINT)w * 4, (UINT)(w * h * 4), (BYTE *)img->px));
	}
	if (!ok) Img_Free(img);
	if (scale) IWICBitmapScaler_Release(scale);
	if (clip) IWICBitmapClipper_Release(clip);
	if (src) IWICBitmapSource_Release(src);
	IWICImagingFactory_Release(wic);
	return ok;
}

qbool Img_Resource(img_t *img, int id, int w, int h)
{
	return Scaled(img, id, w, h, false);
}

qbool Img_Cover(img_t *img, int id, int w, int h)
{
	return Scaled(img, id, w, h, true);
}

qbool Img_Glow(img_t *img, int d, int hex, float a, float k)
{
	float r = d / 2.0f;
	int x, y;
	if (!Img_Make(img, d, d)) return false;
	for (y = 0; y < d; y++) {
		for (x = 0; x < d; x++) {
			float t = 1.0f - sqrtf((x + 0.5f - r) * (x + 0.5f - r) + (y + 0.5f - r) * (y + 0.5f - r)) / r;
			img->px[y * d + x] = t > 0 ? Premul(hex, a * powf(t, k)) : 0;
		}
	}
	return true;
}

// A ring's pixels: alpha by how far between inner and outer (smooth edges), times turn(angle).
static qbool Ring(img_t *img, int d, float inner, float outer, int hex, qbool sweep)
{
	float r = d / 2.0f;
	int x, y;
	if (!Img_Make(img, d, d)) return false;
	for (y = 0; y < d; y++) {
		for (x = 0; x < d; x++) {
			float dx = x + 0.5f - r, dy = y + 0.5f - r, at = sqrtf(dx * dx + dy * dy);
			float edge = min(at - inner * r, outer * r - at) + 0.5f, turn = 1;
			if (sweep) turn = 0.5f + 0.5f * cosf(2 * atan2f(dy, dx));   // (two bright arcs round it)
			img->px[y * d + x] = edge > 0 ? Premul(hex, Clamp01(edge) * turn) : 0;
		}
	}
	return true;
}

qbool Img_Ring(img_t *img, int d, float inner, float outer, int hex)
{
	return Ring(img, d, inner, outer, hex, false);
}

qbool Img_Sweep(img_t *img, int d, float inner, float outer, int hex)
{
	return Ring(img, d, inner, outer, hex, true);
}

qbool Img_Text(img_t *img, const text_style_t *style, const char *text)
{
	wchar_t w[SETUP_WHY * 2];
	HFONT font;
	HBITMAP bmp;
	HGDIOBJ was_font, was_bmp;
	uint32_t *px;
	SIZE size;
	RECT r;
	HDC dc;
	int i;
	if (!Setup_Wide(text, w, sizeof(w) / sizeof(w[0])) || !(dc = CreateCompatibleDC(NULL))) return false;
	font = Gfx_Font(style->face, style->px, ANTIALIASED_QUALITY);
	was_font = SelectObject(dc, font);
	SetTextCharacterExtra(dc, style->track);
	SetRect(&r, 0, 0, style->wrap ? style->wrap : 4096, 0);
	DrawTextW(dc, w, -1, &r, DT_CALCRECT | DT_NOPREFIX | (style->wrap ? DT_WORDBREAK : DT_SINGLELINE));
	if (!style->wrap && GetTextExtentPoint32W(dc, w, (int)wcslen(w), &size)) r.right = size.cx;   // (DT_CALCRECT leaves the spacing out)
	r.right += 2;   // (a glyph's overhang)
	if (!(bmp = Dib(r.right, r.bottom, &px)) || !Img_Make(img, r.right, r.bottom)) {
		if (bmp) DeleteObject(bmp);
		SelectObject(dc, was_font);
		DeleteObject(font);
		DeleteDC(dc);
		return false;
	}
	was_bmp = SelectObject(dc, bmp);
	SetBkMode(dc, TRANSPARENT);
	SetTextColor(dc, RGB(255, 255, 255));
	DrawTextW(dc, w, -1, &r, DT_NOPREFIX | (style->wrap ? DT_WORDBREAK : DT_SINGLELINE));
	GdiFlush();
	for (i = 0; i < r.right * r.bottom; i++) img->px[i] = Premul(style->hex, (px[i] & 0xff) / 255.0f);   // (white on black: its coverage)
	SelectObject(dc, was_bmp);
	SelectObject(dc, was_font);
	DeleteObject(bmp);
	DeleteObject(font);
	DeleteDC(dc);
	return true;
}

// ---------------------------------------------------------------------------
// time and easing

double Gfx_Now(void)
{
	static LARGE_INTEGER freq;
	LARGE_INTEGER now;
	if (!freq.QuadPart) QueryPerformanceFrequency(&freq);
	QueryPerformanceCounter(&now);
	return (double)now.QuadPart / (double)freq.QuadPart;
}

float Clamp01(float k)
{
	return k < 0 ? 0 : k > 1 ? 1 : k;
}

float Ease_Out(float k)
{
	k = 1 - Clamp01(k);
	return 1 - k * k * k;
}

float Ease_Expo(float k)
{
	k = Clamp01(k);
	return k >= 1 ? 1 : 1 - powf(2, -10 * k);
}

float Ease_Back(float k)
{
	const float c = 2.2f;
	k = Clamp01(k) - 1;
	return 1 + (c + 1) * k * k * k + c * k * k;
}

float Part(double t, double from, double len)
{
	return Clamp01((float)((t - from) / len));
}

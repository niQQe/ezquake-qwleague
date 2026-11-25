/*
QWLeague Setup: its one window. On the client's black, the logo over an
ember glow and QWLeague under it (QWL in the accent); then what's going on:
INSTALL with where to and a desktop shortcut, then each step with its bar
(the release asked for, the files there checked, the rest downloading,
installing), then the client started and the window gone. Failed: why, and
TRY AGAIN. Run as uninstall.exe (the uninstall entry's) it copies itself
out of the install and runs from there (/uninstall <dir>): UNINSTALL, and
whether the player's own files go too. Borderless, dragged anywhere, sized
for the monitor's DPI; its fonts and logo are its own (qwl_setup.rc). The
work is qwl_setup_install.c's, on its worker. See qwl_setup.h.
*/

#include "qwl_setup.h"

#define COBJMACROS
#include <objbase.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <wincodec.h>
#include <dwmapi.h>
#include <math.h>

#include "qwl_setup_res.h"

// the client's tokens (src/qwleague/generated/qwl_theme.h: keep them in step)
#define HEX_BG        0x08080a
#define HEX_SURFACE   0x14141a
#define HEX_SURFACE_3 0x262630
#define HEX_FG        0xededee
#define HEX_FG_2      0xbabac2
#define HEX_ACCENT    0xff3b1f
#define HEX_ACCENT_HOT 0xff5a3c
#define HEX_WIN       0x34d977
#define HEX_LOSS      0xff3050
#define RGBHEX(h)     RGB(((h) >> 16) & 0xff, ((h) >> 8) & 0xff, (h) & 0xff)

// the window's layout, in pixels at 96 DPI (S() scales them)
#define WIN_W        520
#define WIN_H        480
#define LOGO_W       92
#define LOGO_Y       58
#define GLOW_R       190          // the ember glow behind the logo: its radius...
#define GLOW_A       0.30f        // ...its strength at the middle
#define MARK_Y       170          // QWLEAGUE
#define MARK_PX      42
#define TAG_Y        222          // the line under it (welcome only)...
#define HEAD_Y       236          // ...in its place on every other screen, the heading
#define LABEL_PX     12
#define BODY_PX      15
#define HEAD_PX      26
#define BODY_X       60           // the body's column: left edge, width
#define BODY_W       400
#define BTN_W        240
#define BTN_H        52
#define BTN_PX       22
#define BAR_H        6
#define CHECK_PX     16
#define CLOSE_PX     40
#define TRACK_PX     2            // a label's letter spacing
#define TICK_MS      33           // the bar's sweep, redrawn this often while working
#define DONE_MS      1500         // DONE: STARTING QWLEAGUE this long, then gone
#define SWEEP_S      1.4          // the sweep's trip along the bar (seconds)

// What can be pressed.
typedef enum { HIT_NONE, HIT_CLOSE, HIT_MAIN, HIT_CHANGE, HIT_CHECK } hit_t;

static struct {
	HWND        wnd;
	HINSTANCE   inst;
	UINT        dpi;
	HFONT       mark, head, button, body, label;
	HBITMAP     logo, glow;            // premultiplied BGRA, at the DPI's size
	int         logo_w, logo_h, glow_d;
	hit_t       hot, down;
	qbool       uninstall;             // the window's an uninstaller (/uninstall <dir>)
	qbool       desktop, wipe;         // the checkbox's, by mode
	wchar_t     dir[SETUP_PATH];
	char        refused[SETUP_WHY];    // the folder picked isn't one it installs into ("" fine)
	double      t0;                    // the sweep's clock (seconds)
} win;

static int S(int px)
{
	return MulDiv(px, (int)win.dpi, 96);
}

static double Now(void)
{
	return (double)GetTickCount64() / 1000.0;
}

// ---------------------------------------------------------------------------
// its art: fonts and the logo from its resources, the glow made

static void LoadFonts(void)
{
	static const int ids[] = { RES_FONT_MARK, RES_FONT_BODY };
	DWORD n;
	int i;
	for (i = 0; i < 2; i++) {
		HRSRC r = FindResourceW(win.inst, MAKEINTRESOURCEW(ids[i]), (LPCWSTR)RT_RCDATA);
		HGLOBAL g = r ? LoadResource(win.inst, r) : NULL;
		if (g) AddFontMemResourceEx(LockResource(g), SizeofResource(win.inst, r), NULL, &n);   // (failed: GDI's fallback face)
	}
}

static HFONT Font(const wchar_t *face, int px)
{
	return CreateFontW(-S(px), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
	                   CLEARTYPE_QUALITY, DEFAULT_PITCH, face);
}

// A premultiplied 32-bit top-down DIB w x h; its pixels into *bits.
static HBITMAP Dib(int w, int h, void **bits)
{
	BITMAPINFO bi;
	memset(&bi, 0, sizeof(bi));
	bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
	bi.bmiHeader.biWidth = w;
	bi.bmiHeader.biHeight = -h;
	bi.bmiHeader.biPlanes = 1;
	bi.bmiHeader.biBitCount = 32;
	bi.bmiHeader.biCompression = BI_RGB;
	return CreateDIBSection(NULL, &bi, DIB_RGB_COLORS, bits, NULL, 0);
}

// The logo PNG (its resource) decoded and scaled to w across (WIC), into win.logo.
static void LoadLogo(int w)
{
	IWICImagingFactory *wic = NULL;
	IWICStream *stream = NULL;
	IWICBitmapDecoder *dec = NULL;
	IWICBitmapFrameDecode *frame = NULL;
	IWICBitmapScaler *scale = NULL;
	IWICFormatConverter *conv = NULL;
	HRSRC r = FindResourceW(win.inst, MAKEINTRESOURCEW(RES_LOGO), (LPCWSTR)RT_RCDATA);
	HGLOBAL g = r ? LoadResource(win.inst, r) : NULL;
	UINT pw, ph;
	void *bits;
	int h;
	if (!g || FAILED(CoCreateInstance(&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER, &IID_IWICImagingFactory, (void **)&wic))) return;
	if (SUCCEEDED(IWICImagingFactory_CreateStream(wic, &stream))
	    && SUCCEEDED(IWICStream_InitializeFromMemory(stream, (BYTE *)LockResource(g), SizeofResource(win.inst, r)))
	    && SUCCEEDED(IWICImagingFactory_CreateDecoderFromStream(wic, (IStream *)stream, NULL, WICDecodeMetadataCacheOnDemand, &dec))
	    && SUCCEEDED(IWICBitmapDecoder_GetFrame(dec, 0, &frame)) && SUCCEEDED(IWICBitmapFrameDecode_GetSize(frame, &pw, &ph)) && pw
	    && SUCCEEDED(IWICImagingFactory_CreateBitmapScaler(wic, &scale))
	    && SUCCEEDED(IWICBitmapScaler_Initialize(scale, (IWICBitmapSource *)frame, (UINT)w, (UINT)(h = (int)((UINT)w * ph / pw)),
	                                             WICBitmapInterpolationModeFant))
	    && SUCCEEDED(IWICImagingFactory_CreateFormatConverter(wic, &conv))
	    && SUCCEEDED(IWICFormatConverter_Initialize(conv, (IWICBitmapSource *)scale, &GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone,
	                                                NULL, 0, WICBitmapPaletteTypeCustom))
	    && (win.logo = Dib(w, h, &bits)) != NULL) {
		IWICFormatConverter_CopyPixels(conv, NULL, (UINT)w * 4, (UINT)(w * h * 4), (BYTE *)bits);
		win.logo_w = w;
		win.logo_h = h;
	}
	if (conv) IWICFormatConverter_Release(conv);
	if (scale) IWICBitmapScaler_Release(scale);
	if (frame) IWICBitmapFrameDecode_Release(frame);
	if (dec) IWICBitmapDecoder_Release(dec);
	if (stream) IWICStream_Release(stream);
	IWICImagingFactory_Release(wic);
}

// The ember glow: the accent, strongest in the middle, gone at its edge (premultiplied).
static void MakeGlow(int d)
{
	uint32_t *px;
	float r = d / 2.0f, k, a;
	int x, y;
	if (!(win.glow = Dib(d, d, (void **)&px))) return;
	win.glow_d = d;
	for (y = 0; y < d; y++) {
		for (x = 0; x < d; x++) {
			k = 1.0f - sqrtf((x - r) * (x - r) + (y - r) * (y - r)) / r;
			a = k > 0 ? GLOW_A * k * k : 0;
			px[y * d + x] = ((uint32_t)(a * 255) << 24) | ((uint32_t)(a * ((HEX_ACCENT >> 16) & 0xff)) << 16)
			                | ((uint32_t)(a * ((HEX_ACCENT >> 8) & 0xff)) << 8) | (uint32_t)(a * (HEX_ACCENT & 0xff));
		}
	}
}

static void FreeArt(void)
{
	HFONT *owned[] = { &win.mark, &win.head, &win.button, &win.body, &win.label };
	int i;
	for (i = 0; i < 5; i++) {
		if (*owned[i]) DeleteObject((HGDIOBJ)*owned[i]);
		*owned[i] = NULL;
	}
	if (win.logo) DeleteObject(win.logo);
	if (win.glow) DeleteObject(win.glow);
	win.logo = win.glow = NULL;
}

// Everything sized for the DPI made again.
static void MakeArt(void)
{
	FreeArt();
	win.mark = Font(L"Saira Condensed ExtraBold", MARK_PX);
	win.head = Font(L"Saira Condensed ExtraBold", HEAD_PX);
	win.button = Font(L"Saira Condensed ExtraBold", BTN_PX);
	win.body = Font(L"IBM Plex Sans Medm", BODY_PX);
	win.label = Font(L"IBM Plex Sans Medm", LABEL_PX);
	LoadLogo(S(LOGO_W));
	MakeGlow(S(GLOW_R * 2));
}

// ---------------------------------------------------------------------------
// layout: where each thing is, by phase

static RECT Box(int x, int y, int w, int h)
{
	RECT r;
	SetRect(&r, S(x), S(y), S(x + w), S(y + h));
	return r;
}

static RECT HitRect(hit_t hit, setup_phase_t phase)
{
	static const RECT none = { 0, 0, 0, 0 };
	qbool welcome = phase == SP_WELCOME, uninstall = phase == SP_UNINSTALL;
	switch (hit) {
	case HIT_CLOSE:  return Box(WIN_W - CLOSE_PX - 4, 4, CLOSE_PX, CLOSE_PX);
	case HIT_MAIN:   return welcome || uninstall || phase == SP_FAILED || phase == SP_REMOVED
	                        ? Box((WIN_W - BTN_W) / 2, welcome ? 286 : phase == SP_FAILED ? 344 : 316, BTN_W, BTN_H) : none;
	case HIT_CHANGE: return welcome ? Box(BODY_X + BODY_W - 64, 364, 64, 22) : none;
	case HIT_CHECK:  return welcome ? Box(BODY_X, 412, 200, 22) : uninstall ? Box(BODY_X, 390, BODY_W, 22) : none;
	case HIT_NONE:   break;
	}
	return none;
}

static hit_t HitAt(int x, int y)
{
	setup_status_t st;
	POINT p;
	hit_t h;
	Setup_Status(&st);
	p.x = x;
	p.y = y;
	for (h = HIT_CLOSE; h <= HIT_CHECK; h++) {
		RECT r = HitRect(h, st.phase);
		if (PtInRect(&r, p)) return h;
	}
	return HIT_NONE;
}

// ---------------------------------------------------------------------------
// drawing

static void Fill(HDC dc, RECT r, int hex)
{
	SetDCBrushColor(dc, RGBHEX(hex));
	FillRect(dc, &r, (HBRUSH)GetStockObject(DC_BRUSH));
}

// text (UTF-8) in r, its font, colour and DrawText flags; a label's letters
// spread (one line: DrawText centres it without the spread, so it's placed here).
static void Text(HDC dc, RECT r, HFONT font, int hex, UINT flags, const char *text)
{
	wchar_t w[SETUP_WHY * 2];
	SIZE size;
	if (!Setup_Wide(text, w, sizeof(w) / sizeof(w[0]))) return;
	SelectObject(dc, font);
	SetTextColor(dc, RGBHEX(hex));
	SetTextCharacterExtra(dc, font == win.label ? S(TRACK_PX) : 0);
	if (font == win.label && (flags & (DT_CENTER | DT_RIGHT)) && GetTextExtentPoint32W(dc, w, (int)wcslen(w), &size)) {
		size.cx -= S(TRACK_PX);   // (the spread after the last letter)
		r.left = (flags & DT_RIGHT) ? r.right - size.cx : (r.left + r.right - size.cx) / 2;
		r.right = r.left + size.cx + S(TRACK_PX);
		flags &= ~(UINT)(DT_CENTER | DT_RIGHT);
	}
	DrawTextW(dc, w, -1, &r, flags | DT_NOPREFIX);
}

static void Blend(HDC dc, HBITMAP bmp, int x, int y, int w, int h)
{
	HDC src = CreateCompatibleDC(dc);
	BLENDFUNCTION bf = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
	HGDIOBJ old = SelectObject(src, bmp);
	AlphaBlend(dc, x, y, w, h, src, 0, 0, w, h, bf);
	SelectObject(src, old);
	DeleteDC(src);
}

// The top: the glow, the logo, QWLEAGUE (QWL in the accent), the line
// under it (NULL: none, a heading's there).
static void DrawTop(HDC dc, const char *tag)
{
	int cx = S(WIN_W) / 2, w_qwl, w_all;
	SIZE a, b;
	RECT r;
	if (win.glow) Blend(dc, win.glow, cx - win.glow_d / 2, S(LOGO_Y) + win.logo_h / 2 - win.glow_d / 2, win.glow_d, win.glow_d);
	if (win.logo) Blend(dc, win.logo, cx - win.logo_w / 2, S(LOGO_Y), win.logo_w, win.logo_h);
	SelectObject(dc, win.mark);
	SetTextCharacterExtra(dc, 0);
	GetTextExtentPoint32W(dc, L"QWL", 3, &a);
	GetTextExtentPoint32W(dc, L"EAGUE", 5, &b);
	w_qwl = a.cx;
	w_all = a.cx + b.cx;
	SetTextColor(dc, RGBHEX(HEX_ACCENT));
	TextOutW(dc, cx - w_all / 2, S(MARK_Y), L"QWL", 3);
	SetTextColor(dc, RGBHEX(HEX_FG));
	TextOutW(dc, cx - w_all / 2 + w_qwl, S(MARK_Y), L"EAGUE", 5);
	if (!tag) return;
	r = Box(0, TAG_Y, WIN_W, 20);
	Text(dc, r, win.label, HEX_FG_2, DT_CENTER | DT_SINGLELINE | DT_VCENTER, tag);
}

static void DrawClose(HDC dc)
{
	RECT r = HitRect(HIT_CLOSE, SP_WELCOME);
	int cx = (r.left + r.right) / 2, cy = (r.top + r.bottom) / 2, k = S(6);
	HPEN pen = CreatePen(PS_SOLID, S(2) > 1 ? S(2) - 1 : 1, RGBHEX(win.hot == HIT_CLOSE ? HEX_FG : HEX_FG_2));
	HGDIOBJ old = SelectObject(dc, pen);
	if (win.hot == HIT_CLOSE) Fill(dc, r, HEX_SURFACE);
	MoveToEx(dc, cx - k, cy - k, NULL);
	LineTo(dc, cx + k + 1, cy + k + 1);
	MoveToEx(dc, cx + k, cy - k, NULL);
	LineTo(dc, cx - k - 1, cy + k + 1);
	SelectObject(dc, old);
	DeleteObject(pen);
}

static void DrawButton(HDC dc, setup_phase_t phase, const char *label)
{
	RECT r = HitRect(HIT_MAIN, phase);
	Fill(dc, r, win.hot == HIT_MAIN ? HEX_ACCENT_HOT : HEX_ACCENT);
	Text(dc, r, win.button, 0xffffff, DT_CENTER | DT_SINGLELINE | DT_VCENTER, label);
}

// A tick in box, white.
static void DrawTick(HDC dc, RECT box)
{
	POINT pts[3];
	int u = box.right - box.left;
	HPEN pen = CreatePen(PS_SOLID, max(u / 8, 1), RGB(255, 255, 255));
	HGDIOBJ old = SelectObject(dc, pen);
	pts[0].x = box.left + u * 22 / 100;
	pts[0].y = box.top + u * 52 / 100;
	pts[1].x = box.left + u * 42 / 100;
	pts[1].y = box.top + u * 72 / 100;
	pts[2].x = box.left + u * 80 / 100;
	pts[2].y = box.top + u * 30 / 100;
	Polyline(dc, pts, 3);
	SelectObject(dc, old);
	DeleteObject(pen);
}

static void DrawCheck(HDC dc, setup_phase_t phase, qbool on, const char *label)
{
	RECT r = HitRect(HIT_CHECK, phase), box, inner;
	SetRect(&box, r.left, r.top + (r.bottom - r.top - S(CHECK_PX)) / 2, r.left + S(CHECK_PX), 0);
	box.bottom = box.top + S(CHECK_PX);
	Fill(dc, box, on ? HEX_ACCENT : win.hot == HIT_CHECK ? HEX_FG_2 : HEX_SURFACE_3);
	inner = box;
	InflateRect(&inner, -S(2), -S(2));
	if (!on) Fill(dc, inner, HEX_BG);
	else DrawTick(dc, box);
	r.left = box.right + S(10);
	Text(dc, r, win.body, win.hot == HIT_CHECK ? HEX_FG : HEX_FG_2, DT_LEFT | DT_SINGLELINE | DT_VCENTER, label);
}

// The bar at y, k full; a sweep along it while it's working.
static void DrawBar(HDC dc, int y, float k, qbool working)
{
	RECT track = Box(BODY_X, y, BODY_W, BAR_H), fill = track, sweep;
	int w = track.right - track.left, at;
	Fill(dc, track, HEX_SURFACE_3);
	fill.right = fill.left + (int)(w * (k < 0 ? 0 : k > 1 ? 1 : k));
	Fill(dc, fill, HEX_ACCENT);
	if (!working) return;
	at = (int)(fmod(Now() - win.t0, SWEEP_S) / SWEEP_S * (w + S(80))) - S(80);
	SetRect(&sweep, track.left + max(at, 0), track.top, track.left + min(at + S(80), w), track.bottom);
	if (sweep.right > sweep.left) Fill(dc, sweep, k > 0 && sweep.left < fill.right ? HEX_ACCENT_HOT : HEX_SURFACE);
}

static void DrawWelcome(HDC dc)
{
	char path[SETUP_PATH * 3];
	RECT r;
	DrawButton(dc, SP_WELCOME, "INSTALL");
	r = Box(BODY_X, 362, BODY_W, 14);
	Text(dc, r, win.label, HEX_FG_2, DT_LEFT | DT_SINGLELINE | DT_VCENTER, "INSTALL TO");
	Setup_Utf8(win.dir, path, sizeof(path));
	r = Box(BODY_X, 380, BODY_W - 72, 22);
	Text(dc, r, win.body, win.refused[0] ? HEX_LOSS : HEX_FG, DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_PATH_ELLIPSIS, path);
	r = Box(BODY_X + BODY_W - 64, 380, 64, 22);
	Text(dc, r, win.label, win.hot == HIT_CHANGE ? HEX_ACCENT_HOT : HEX_ACCENT, DT_RIGHT | DT_SINGLELINE | DT_VCENTER, "CHANGE");
	if (win.refused[0]) {
		r = Box(BODY_X, 438, BODY_W, 22);
		Text(dc, r, win.body, HEX_LOSS, DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS, win.refused);
	}
	DrawCheck(dc, SP_WELCOME, win.desktop, "Desktop shortcut");
}

static void DrawWorking(HDC dc, const setup_status_t *st)
{
	static const char *const heads[] = { "", "GETTING THE NEWEST VERSION", "DOWNLOADING", "INSTALLING" };
	char line[96];
	float k = st->total > 0 ? (float)((double)st->done / (double)st->total) : 0;
	const char *head = st->phase == SP_REMOVING ? "UNINSTALLING" : heads[st->phase];
	RECT r = Box(0, HEAD_Y, WIN_W, 36);
	if (st->phase == SP_CHECKING && st->total > 0) head = "CHECKING FILES";
	Text(dc, r, win.head, HEX_FG, DT_CENTER | DT_SINGLELINE | DT_VCENTER, head);
	if (st->version[0] && st->phase != SP_REMOVING) {
		snprintf(line, sizeof(line), "VERSION %s", st->version);
		r = Box(0, 278, WIN_W, 18);
		Text(dc, r, win.label, HEX_FG_2, DT_CENTER | DT_SINGLELINE | DT_VCENTER, line);
	}
	DrawBar(dc, 330, k, true);
	if (st->phase == SP_DOWNLOADING && st->total > 0) {
		snprintf(line, sizeof(line), "%.0f MB of %.0f MB", st->done / 1048576.0, st->total / 1048576.0);
		r = Box(BODY_X, 346, BODY_W, 22);
		Text(dc, r, win.body, HEX_FG_2, DT_LEFT | DT_SINGLELINE | DT_VCENTER, line);
		snprintf(line, sizeof(line), "%d%%", (int)(k * 100));
		Text(dc, r, win.head, HEX_FG, DT_RIGHT | DT_SINGLELINE | DT_VCENTER, line);
	}
}

// A heading, why (wrapped: under it when it failed, last when uninstalling),
// and the button; uninstalling, where from and the player's files' checkbox.
static void DrawOutcome(HDC dc, const setup_status_t *st, int tone, const char *head, const char *button)
{
	RECT r = Box(0, HEAD_Y, WIN_W, 36);
	char from[SETUP_PATH * 3];
	Text(dc, r, win.head, tone, DT_CENTER | DT_SINGLELINE | DT_VCENTER, head);
	if (st->why[0]) {   // (two lines at most)
		r = Box(BODY_X, st->phase == SP_UNINSTALL ? 424 : 282, BODY_W, 48);
		Text(dc, r, win.body, HEX_LOSS, DT_CENTER | DT_WORDBREAK | DT_END_ELLIPSIS, st->why);
	}
	if (st->phase == SP_UNINSTALL) {
		Setup_Utf8(win.dir, from, sizeof(from));
		r = Box(BODY_X, 276, BODY_W, 20);
		Text(dc, r, win.label, HEX_FG_2, DT_CENTER | DT_SINGLELINE | DT_VCENTER | DT_PATH_ELLIPSIS, from);
		DrawCheck(dc, SP_UNINSTALL, win.wipe, "Also delete my settings, configs and demos");
	}
	if (button) DrawButton(dc, st->phase, button);
}

static void Draw(HDC dc, int w, int h)
{
	setup_status_t st;
	RECT all;
	Setup_Status(&st);
	SetRect(&all, 0, 0, w, h);
	Fill(dc, all, HEX_BG);
	SetBkMode(dc, TRANSPARENT);
	DrawTop(dc, st.phase == SP_WELCOME ? "MATCHMAKING AND RANKED LADDER FOR QUAKEWORLD" : NULL);
	DrawClose(dc);
	switch (st.phase) {
	case SP_WELCOME:     DrawWelcome(dc); break;
	case SP_CHECKING:    // falls through
	case SP_DOWNLOADING: // falls through
	case SP_FINISHING:   // falls through
	case SP_REMOVING:    DrawWorking(dc, &st); break;
	case SP_DONE:        DrawOutcome(dc, &st, HEX_WIN, "STARTING QWLEAGUE", NULL); break;
	case SP_FAILED:      DrawOutcome(dc, &st, HEX_LOSS, "THE INSTALL DIDN'T FINISH", "TRY AGAIN"); break;
	case SP_UNINSTALL:   DrawOutcome(dc, &st, HEX_FG, "UNINSTALL QWLEAGUE", "UNINSTALL"); break;
	case SP_REMOVED:     DrawOutcome(dc, &st, HEX_FG, "QWLEAGUE IS UNINSTALLED", "CLOSE"); break;
	}
}

static void Paint(void)
{
	PAINTSTRUCT ps;
	RECT r;
	HDC dc = BeginPaint(win.wnd, &ps), back = CreateCompatibleDC(dc);
	HBITMAP bmp;
	HGDIOBJ old;
	GetClientRect(win.wnd, &r);
	bmp = CreateCompatibleBitmap(dc, r.right, r.bottom);
	old = SelectObject(back, bmp);
	Draw(back, r.right, r.bottom);
	BitBlt(dc, 0, 0, r.right, r.bottom, back, 0, 0, SRCCOPY);
	SelectObject(back, old);
	DeleteObject(bmp);
	DeleteDC(back);
	EndPaint(win.wnd, &ps);
}

// ---------------------------------------------------------------------------
// what the player does

// The folder picker: a folder of its own under what they pick (unless it's
// empty, or an install already).
static void PickDir(void)
{
	IFileOpenDialog *dlg = NULL;
	IShellItem *item = NULL;
	wchar_t *picked = NULL, probe[SETUP_PATH];
	WIN32_FIND_DATAW fd;
	HANDLE h;
	DWORD opts;
	if (FAILED(CoCreateInstance(&CLSID_FileOpenDialog, NULL, CLSCTX_INPROC_SERVER, &IID_IFileOpenDialog, (void **)&dlg))) return;
	if (SUCCEEDED(IFileOpenDialog_GetOptions(dlg, &opts)) && SUCCEEDED(IFileOpenDialog_SetOptions(dlg, opts | FOS_PICKFOLDERS))
	    && SUCCEEDED(IFileOpenDialog_Show(dlg, win.wnd)) && SUCCEEDED(IFileOpenDialog_GetResult(dlg, &item))
	    && SUCCEEDED(IShellItem_GetDisplayName(item, SIGDN_FILESYSPATH, &picked)) && wcslen(picked) < SETUP_PATH - 16) {
		_snwprintf(probe, SETUP_PATH, L"%ls\\*", picked);
		probe[SETUP_PATH - 1] = L'\0';
		h = FindFirstFileW(probe, &fd);
		while (h != INVALID_HANDLE_VALUE && (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) && FindNextFileW(h, &fd)) {
		}
		_snwprintf(probe, SETUP_PATH, L"%ls\\qwleague_install.json", picked);
		if (h == INVALID_HANDLE_VALUE || GetFileAttributesW(probe) != INVALID_FILE_ATTRIBUTES || !wcscmp(fd.cFileName, L"..")) {
			_snwprintf(win.dir, SETUP_PATH, L"%ls", picked);   // (empty, or an install: there)
		}
		else _snwprintf(win.dir, SETUP_PATH, L"%ls%lsQWLeague", picked, picked[wcslen(picked) - 1] == L'\\' ? L"" : L"\\");
		win.dir[SETUP_PATH - 1] = L'\0';
		if (h != INVALID_HANDLE_VALUE) FindClose(h);
	}
	CoTaskMemFree(picked);
	if (item) IShellItem_Release(item);
	IFileOpenDialog_Release(dlg);
	win.refused[0] = '\0';
	Setup_DirRefused(win.dir, win.refused, sizeof(win.refused));
}

static void Go(void)
{
	setup_job_t job;
	memset(&job, 0, sizeof(job));
	memcpy(job.dir, win.dir, sizeof(job.dir));
	job.desktop = win.desktop;
	job.wipe = win.wipe;
	job.notify = win.wnd;
	win.t0 = Now();
	if (win.uninstall) Setup_StartUninstall(&job);
	else Setup_StartInstall(&job);
	SetTimer(win.wnd, 1, TICK_MS, NULL);
}

static void Press(hit_t hit)
{
	setup_status_t st;
	RECT main;
	Setup_Status(&st);
	main = HitRect(hit, st.phase);
	if (IsRectEmpty(&main)) return;   // (not on screen now: Enter while it's working)
	if (hit == HIT_CLOSE || (hit == HIT_MAIN && st.phase == SP_REMOVED)) {
		PostMessageW(win.wnd, WM_CLOSE, 0, 0);
	}
	else if (hit == HIT_CHANGE) PickDir();
	else if (hit == HIT_CHECK && win.uninstall) win.wipe = !win.wipe;
	else if (hit == HIT_CHECK) win.desktop = !win.desktop;
	else if (hit == HIT_MAIN && !win.refused[0]) Go();
	InvalidateRect(win.wnd, NULL, FALSE);
}

// The worker moved on: DONE starts the client and closes; the bar's clock stops when it's over.
static void Tick(void)
{
	setup_status_t st;
	Setup_Status(&st);
	if (st.phase == SP_DONE) {
		KillTimer(win.wnd, 1);
		if (!Setup_Launch(win.dir)) {
			Setup_Fail("QWLeague is installed, but it couldn't start: open it from the Start menu.");
			return;
		}
		SetTimer(win.wnd, 2, DONE_MS, NULL);
	}
	else if (st.phase == SP_FAILED || st.phase == SP_UNINSTALL || st.phase == SP_REMOVED) KillTimer(win.wnd, 1);
	InvalidateRect(win.wnd, NULL, FALSE);
}

static void Hover(int x, int y)
{
	hit_t h = HitAt(x, y);
	TRACKMOUSEEVENT tme;
	if (h == win.hot) return;
	win.hot = h;
	memset(&tme, 0, sizeof(tme));
	tme.cbSize = sizeof(tme);
	tme.dwFlags = TME_LEAVE;
	tme.hwndTrack = win.wnd;
	TrackMouseEvent(&tme);
	InvalidateRect(win.wnd, NULL, FALSE);
}

static void Resized(UINT dpi, const RECT *at)
{
	win.dpi = dpi;
	MakeArt();
	SetWindowPos(win.wnd, NULL, at->left, at->top, S(WIN_W), S(WIN_H), SWP_NOZORDER | SWP_NOACTIVATE);
	InvalidateRect(win.wnd, NULL, FALSE);
}

static LRESULT CALLBACK WndProc(HWND w, UINT msg, WPARAM wp, LPARAM lp)
{
	POINT p;
	switch (msg) {
	case WM_NCHITTEST:   // anywhere but a control drags it
		p.x = (short)LOWORD(lp);
		p.y = (short)HIWORD(lp);
		ScreenToClient(w, &p);
		return HitAt(p.x, p.y) == HIT_NONE ? HTCAPTION : HTCLIENT;
	case WM_SETCURSOR:
		if (LOWORD(lp) != HTCLIENT) break;
		SetCursor(LoadCursorW(NULL, (LPCWSTR)(win.hot != HIT_NONE ? IDC_HAND : IDC_ARROW)));
		return TRUE;
	case WM_MOUSEMOVE:   Hover((short)LOWORD(lp), (short)HIWORD(lp)); return 0;
	case WM_MOUSELEAVE:  win.hot = HIT_NONE; InvalidateRect(w, NULL, FALSE); return 0;
	case WM_LBUTTONDOWN: win.down = HitAt((short)LOWORD(lp), (short)HIWORD(lp)); return 0;
	case WM_LBUTTONUP:
		if (win.down != HIT_NONE && win.down == HitAt((short)LOWORD(lp), (short)HIWORD(lp))) Press(win.down);
		win.down = HIT_NONE;
		return 0;
	case WM_KEYDOWN:
		if (wp == VK_RETURN) Press(HIT_MAIN);
		else if (wp == VK_ESCAPE) Press(HIT_CLOSE);
		return 0;
	case WM_SETUP_TICK:  Tick(); return 0;
	case WM_TIMER:
		if (wp == 2) DestroyWindow(w);
		else InvalidateRect(w, NULL, FALSE);
		return 0;
	case WM_DPICHANGED:  Resized(HIWORD(wp), (const RECT *)lp); return 0;
	case WM_ERASEBKGND:  return 1;
	case WM_PAINT:       Paint(); return 0;
	case WM_CLOSE:       Setup_Stop(); DestroyWindow(w); return 0;
	case WM_DESTROY:     PostQuitMessage(0); return 0;
	}
	return DefWindowProcW(w, msg, wp, lp);
}

// ---------------------------------------------------------------------------
// starting

// Run as uninstall.exe (in the install): copied out to the temp folder and
// started from there (/uninstall <dir>), so the install's folder can go.
// False when it isn't that, or the copy couldn't start.
static qbool HandOff(void)
{
	wchar_t self[SETUP_PATH], tmp[SETUP_PATH], cmd[SETUP_PATH * 3], *name;
	STARTUPINFOW si;
	PROCESS_INFORMATION pi;
	DWORD len = GetModuleFileNameW(NULL, self, SETUP_PATH);
	if (!len || len >= SETUP_PATH || !(name = wcsrchr(self, L'\\')) || _wcsicmp(name + 1, SETUP_UNINSTALL)) return false;
	*name = L'\0';   // (self: the install's folder now)
	if (!GetTempPathW(SETUP_PATH - 32, tmp) || _snwprintf(tmp + wcslen(tmp), 32, L"qwleague-uninstall.exe") < 0) return false;
	*name = L'\\';
	if (!CopyFileW(self, tmp, FALSE)) return false;
	*name = L'\0';
	_snwprintf(cmd, SETUP_PATH * 3, L"\"%ls\" /uninstall \"%ls\"", tmp, self);
	cmd[SETUP_PATH * 3 - 1] = L'\0';
	memset(&si, 0, sizeof(si));
	si.cb = sizeof(si);
	if (!CreateProcessW(tmp, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) return false;
	CloseHandle(pi.hThread);
	CloseHandle(pi.hProcess);
	return true;
}

// The command line read: /uninstall <dir> makes the window an uninstaller.
static void ReadArgs(void)
{
	int n;
	wchar_t **argv = CommandLineToArgvW(GetCommandLineW(), &n);
	if (argv && n == 3 && !_wcsicmp(argv[1], L"/uninstall") && wcslen(argv[2]) < SETUP_PATH) {
		win.uninstall = true;
		memcpy(win.dir, argv[2], (wcslen(argv[2]) + 1) * sizeof(wchar_t));
	}
	LocalFree(argv);
}

static qbool MakeWindow(int show)
{
	WNDCLASSEXW wc;
	DWORD round = 2;   // (DWMWCP_ROUND: Windows 11's corners)
	POINT at = { 0, 0 };
	HMONITOR mon = MonitorFromPoint(at, MONITOR_DEFAULTTOPRIMARY);
	MONITORINFO mi;
	memset(&wc, 0, sizeof(wc));
	wc.cbSize = sizeof(wc);
	wc.style = CS_DROPSHADOW;
	wc.lpfnWndProc = WndProc;
	wc.hInstance = win.inst;
	wc.hIcon = LoadIconW(win.inst, MAKEINTRESOURCEW(RES_ICON));
	wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
	wc.lpszClassName = L"QWLeagueSetup";
	if (!RegisterClassExW(&wc)) return false;
	mi.cbSize = sizeof(mi);
	GetMonitorInfoW(mon, &mi);
	win.dpi = GetDpiForSystem();
	win.wnd = CreateWindowExW(WS_EX_APPWINDOW, wc.lpszClassName, win.uninstall ? L"Uninstall QWLeague" : L"QWLeague Setup",
	                          WS_POPUP | WS_MINIMIZEBOX | WS_SYSMENU,
	                          (mi.rcWork.left + mi.rcWork.right - S(WIN_W)) / 2, (mi.rcWork.top + mi.rcWork.bottom - S(WIN_H)) / 2,
	                          S(WIN_W), S(WIN_H), NULL, NULL, win.inst, NULL);
	if (!win.wnd) return false;
	win.dpi = GetDpiForWindow(win.wnd);
	MakeArt();
	DwmSetWindowAttribute(win.wnd, 33, &round, sizeof(round));   // (33: DWMWA_WINDOW_CORNER_PREFERENCE; older Windows: square)
	ShowWindow(win.wnd, show);
	return true;
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, PWSTR cmdline, int show)
{
	MSG msg;
	win.inst = inst;
	if (HandOff()) return 0;
	if (FAILED(CoInitializeEx(NULL, COINIT_APARTMENTTHREADED))) return 1;
	ReadArgs();
	if (!Setup_Init()) {
		MessageBoxW(NULL, L"Windows' internet access couldn't start.", L"QWLeague Setup", MB_ICONERROR);
		return 1;
	}
	LoadFonts();
	win.desktop = true;
	if (win.uninstall) Setup_SetPhase(SP_UNINSTALL);
	else {
		Setup_DefaultDir(win.dir, SETUP_PATH);
		Setup_DirRefused(win.dir, win.refused, sizeof(win.refused));
	}
	if (!MakeWindow(show)) return 1;
	while (GetMessageW(&msg, NULL, 0, 0) > 0) {
		TranslateMessage(&msg);
		DispatchMessageW(&msg);
	}
	FreeArt();
	CoUninitialize();
	return 0;
}

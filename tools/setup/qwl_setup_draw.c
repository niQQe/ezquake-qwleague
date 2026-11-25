/*
QWLeague Setup: drawing its window. A card with rounded corners and a soft
shadow (the window is layered: both are its own), the feature carousel on
its left (qwl_setup_show.c), the install on its right: the phase's screen —
INSTALL (where to, the shortcuts); installing, step by step; QWLeague
installed (PLAY, CLOSE); failed (why, TRY AGAIN); the uninstaller's — over a
footer with the screen's button or the download's bar. Where each control
is (Draw_Hit) is where it's drawn. Sizes are px at 96 DPI (S()). See
qwl_setup.h.
*/

#include "qwl_setup_gfx.h"
#include "qwl_setup_res.h"

#include <math.h>

#define CARD_W     1100
#define CARD_H     640
#define CARD_R     16           // its corners
#define SHADOW     24           // its shadow reaches this far out...
#define DROP       6            // ...this much lower
#define PANEL_W    SHOW_W       // the carousel's width
#define DONE_LEAD  "Sign in with Google, Discord or your email the first time you start it. It keeps itself up to date from now on."
#define RX         524          // the install side's column: left edge, width
#define RW         512
#define FOOT_Y     540          // the footer...
#define BTN_Y      562          // ...its button
#define BTN_H      56
#define BTN_PAD    40           // the button's text this far from its ends
#define BTN_MIN    180
#define RIGHT_PAD  40           // the footer's right margin
#define KICK_Y     74           // the screen's kicker, heading, lead...
#define HEAD_Y     94
#define LEAD_Y     158
#define BADGE_Y    62           // ...below a badge (installed, uninstalled)
#define BADGED     66
#define LABEL_Y    244          // the location's label, field...
#define FIELD_Y    266
#define FIELD_H    48
#define REFUSED_Y  318
#define CHECK_Y    346          // ...the checkboxes
#define CHECK_GAP  34
#define STEP_Y     240          // installing: its steps
#define STEP_GAP   44
#define BAR_Y      598          // the footer's bar...
#define BAR_H      8
#define ROW_Y      552          // ...the line over it
#define WBTN_W     36           // the window's own buttons
#define WBTN_H     32

static struct {
	float  s;
	HFONT  head, button, pct, lead, body, label, small;
	img_t  glow, sweep, spin;      // the button's glow, the bar's sweep, a step's spinner
	double t0;                     // the screen's clock (the spinner, the sweep)
} dr = { 1 };

static int S(float px)
{
	return (int)(px * dr.s + 0.5f);
}

// A rect on the card (its shadow's margin added), in window px.
static RECT At(float x, float y, float w, float h)
{
	RECT r;
	int m = S(SHADOW);
	SetRect(&r, m + S(x), m + S(y), m + S(x + w), m + S(y + h));
	return r;
}

// ---------------------------------------------------------------------------
// its art

void Draw_Init(HINSTANCE inst)
{
	static const int ids[] = { RES_FONT_MARK, RES_FONT_BODY };
	DWORD n;
	int i;
	for (i = 0; i < 2; i++) {
		HRSRC r = FindResourceW(inst, MAKEINTRESOURCEW(ids[i]), (LPCWSTR)RT_RCDATA);
		HGLOBAL g = r ? LoadResource(inst, r) : NULL;
		if (g) AddFontMemResourceEx(LockResource(g), SizeofResource(inst, r), NULL, &n);   // (failed: GDI's fallback face)
	}
}

static HFONT Font(const wchar_t *face, int px)
{
	return Gfx_Font(face, S((float)px), CLEARTYPE_QUALITY);
}

void Draw_Free(void)
{
	HFONT *owned[] = { &dr.head, &dr.button, &dr.pct, &dr.lead, &dr.body, &dr.label, &dr.small };
	int i;
	for (i = 0; i < (int)(sizeof(owned) / sizeof(owned[0])); i++) {
		if (*owned[i]) DeleteObject((HGDIOBJ)*owned[i]);
		*owned[i] = NULL;
	}
	Img_Free(&dr.glow);
	Img_Free(&dr.sweep);
	Img_Free(&dr.spin);
	Show_Free();
	Gfx_Free();
}

SIZE Draw_WindowSize(float scale)
{
	SIZE s;
	s.cx = (int)((CARD_W + 2 * SHADOW) * scale + 0.5f);
	s.cy = (int)((CARD_H + 2 * SHADOW) * scale + 0.5f);
	return s;
}

float Draw_FitScale(UINT dpi, int w, int h)
{
	float s = dpi / 96.0f, fit = min((float)w / (CARD_W + 2 * SHADOW), (float)h / (CARD_H + 2 * SHADOW));
	return fit < s ? fit : s;
}

void Draw_Art(const setup_view_t *v)
{
	SIZE size = Draw_WindowSize(v->scale);
	Draw_Free();
	dr.s = v->scale;
	dr.head = Font(FACE_DISPLAY, 46);
	dr.button = Font(FACE_DISPLAY, 24);
	dr.pct = Font(FACE_DISPLAY, 28);
	dr.lead = Font(FACE_BODY, 16);
	dr.body = Font(FACE_BODY, 15);
	dr.label = Font(FACE_BODY, 12);
	dr.small = Font(FACE_BODY, 13);
	Img_Glow(&dr.glow, S(160), HEX_ACCENT, 0.5f, 1.6f);
	Img_Glow(&dr.sweep, S(90), HEX_WHITE, 0.45f, 1.0f);
	Img_Sweep(&dr.spin, S(22), 0.72f, 1.0f, HEX_ACCENT);
	if (!Gfx_Canvas(size.cx, size.cy) || !Gfx_Shape(At(0, 0, CARD_W, CARD_H), S(CARD_R), S(SHADOW), S(DROP))) {
		Draw_Free();   // (nothing drawn: Draw_Show draws only with a canvas)
		return;
	}
	Show_Art(dr.s, S(PANEL_W), S(CARD_H));
}

// ---------------------------------------------------------------------------
// layout: where each thing is, by phase

static qbool HasButton(setup_phase_t phase)
{
	return phase == SP_WELCOME || phase == SP_DONE || phase == SP_FAILED || phase == SP_UNINSTALL || phase == SP_REMOVED;
}

static const char *ButtonLabel(setup_phase_t phase)
{
	switch (phase) {
	case SP_WELCOME:     return "INSTALL";
	case SP_DONE:        return "PLAY";
	case SP_FAILED:      return "TRY AGAIN";
	case SP_UNINSTALL:   return "UNINSTALL";
	case SP_REMOVED:     return "CLOSE";
	case SP_CHECKING:    // falls through
	case SP_DOWNLOADING: // falls through
	case SP_FINISHING:   // falls through
	case SP_REMOVING:    break;
	}
	return "";
}

// The footer's button, as wide as its label needs.
static RECT MainButton(setup_phase_t phase)
{
	float width = BTN_MIN;
	int px;
	if (Gfx_TextWidth(dr.button, ButtonLabel(phase), &px)) width = max(width, px / dr.s + 2 * BTN_PAD);
	return At(CARD_W - RIGHT_PAD - width, BTN_Y, width, BTN_H);
}

RECT Draw_Hit(const setup_view_t *v, hit_t hit, setup_phase_t phase)
{
	static const RECT none = { 0, 0, 0, 0 };
	qbool welcome = phase == SP_WELCOME;
	RECT r;
	dr.s = v->scale;
	if (hit >= HIT_DOT0 && hit <= HIT_LAST) {
		r = Show_Dot(At(0, 0, PANEL_W, CARD_H), hit - HIT_DOT0);
		InflateRect(&r, S(2), S(10));
		return r;
	}
	switch (hit) {
	case HIT_CLOSE:  return At(CARD_W - 10 - WBTN_W, 10, WBTN_W, WBTN_H);
	case HIT_MIN:    return At(CARD_W - 14 - 2 * WBTN_W, 10, WBTN_W, WBTN_H);
	case HIT_MAIN:   return HasButton(phase) ? MainButton(phase) : none;
	case HIT_SECOND:
		if (phase != SP_DONE) return none;
		r = MainButton(phase);
		r.right = r.left - S(12);
		r.left = r.right - S(110);
		return r;
	case HIT_CHANGE: return welcome ? At(RX + RW - 150, FIELD_Y, 150, FIELD_H) : none;
	case HIT_CHECK:  return welcome || phase == SP_UNINSTALL ? At(RX, CHECK_Y, welcome ? 280 : RW, 26) : none;
	case HIT_CHECK2: return welcome ? At(RX, CHECK_Y + CHECK_GAP, 280, 26) : none;
	case HIT_NONE:   // falls through
	case HIT_DOT0:   // falls through
	case HIT_LAST:   break;
	}
	return none;
}

qbool Draw_OnCard(const setup_view_t *v, int x, int y)
{
	RECT card;
	POINT p;
	dr.s = v->scale;
	card = At(0, 0, CARD_W, CARD_H);
	p.x = x;
	p.y = y;
	return PtInRect(&card, p);
}

void Draw_Slide(int i)
{
	Show_Jump(i);
}

// ---------------------------------------------------------------------------
// drawing: the pieces

static void Label(RECT r, int hex, UINT flags, const char *text)
{
	Gfx_Track(S(2.4f));
	Gfx_Text(r, dr.label, hex, flags | DT_SINGLELINE | DT_VCENTER, text);
}

// A tick in box, hex.
static void DrawTick(RECT box, int hex)
{
	POINT pts[3];
	int u = box.right - box.left;
	HPEN pen;
	HGDIOBJ old;
	GdiFlush();
	pen = CreatePen(PS_SOLID, max(u / 8, 2), RGB((hex >> 16) & 0xff, (hex >> 8) & 0xff, hex & 0xff));
	old = SelectObject(Gfx_DC(), pen);
	pts[0].x = box.left + u * 27 / 100;
	pts[0].y = box.top + u * 52 / 100;
	pts[1].x = box.left + u * 44 / 100;
	pts[1].y = box.top + u * 68 / 100;
	pts[2].x = box.left + u * 74 / 100;
	pts[2].y = box.top + u * 34 / 100;
	Polyline(Gfx_DC(), pts, 3);
	SelectObject(Gfx_DC(), old);
	DeleteObject(pen);
}

static void DrawWindowButtons(const setup_view_t *v)
{
	RECT close = Draw_Hit(v, HIT_CLOSE, SP_WELCOME), min = Draw_Hit(v, HIT_MIN, SP_WELCOME);
	int cx = (close.left + close.right) / 2, cy = (close.top + close.bottom) / 2, k = S(6);
	HPEN pen;
	HGDIOBJ old;
	if (v->hot == HIT_CLOSE) Gfx_Fill(close, S(8), HEX_SURFACE_3, 1);
	if (v->hot == HIT_MIN) Gfx_Fill(min, S(8), HEX_SURFACE_3, 1);
	GdiFlush();
	pen = CreatePen(PS_SOLID, max(S(1.5f), 1), RGB(0xbb, 0xbb, 0xc4));
	old = SelectObject(Gfx_DC(), pen);
	MoveToEx(Gfx_DC(), cx - k, cy - k, NULL);
	LineTo(Gfx_DC(), cx + k + 1, cy + k + 1);
	MoveToEx(Gfx_DC(), cx + k, cy - k, NULL);
	LineTo(Gfx_DC(), cx - k - 1, cy + k + 1);
	cx = (min.left + min.right) / 2;
	MoveToEx(Gfx_DC(), cx - k, cy, NULL);
	LineTo(Gfx_DC(), cx + k + 1, cy);
	SelectObject(Gfx_DC(), old);
	DeleteObject(pen);
}

static void DrawButton(const setup_view_t *v, setup_phase_t phase)
{
	RECT r = Draw_Hit(v, HIT_MAIN, phase);
	place_t glow;
	glow.x = (r.left + r.right) / 2.0f;
	glow.y = (r.top + r.bottom) / 2.0f + S(10);
	glow.w = (r.right - r.left) * 1.25f;
	glow.h = (r.bottom - r.top) * 1.5f;
	glow.alpha = v->hot == HIT_MAIN ? 0.75f : 0.55f;
	glow.angle = 0;
	Gfx_Blit(&dr.glow, &glow);
	if (v->hot == HIT_MAIN) OffsetRect(&r, 0, -S(1));
	Gfx_Fill(r, S(12), v->hot == HIT_MAIN ? HEX_ACCENT_HOT : HEX_ACCENT, 1);
	Gfx_Text(r, dr.button, HEX_WHITE, DT_CENTER | DT_SINGLELINE | DT_VCENTER, ButtonLabel(phase));
}

static void DrawCheck(const setup_view_t *v, hit_t hit, setup_phase_t phase, qbool on, const char *label)
{
	RECT r = Draw_Hit(v, hit, phase), box, inner;
	qbool hot = v->hot == hit;
	SetRect(&box, r.left, r.top + (r.bottom - r.top - S(20)) / 2, r.left + S(20), 0);
	box.bottom = box.top + S(20);
	Gfx_Fill(box, S(6), on ? (hot ? HEX_ACCENT_HOT : HEX_ACCENT) : (hot ? HEX_FG_3 : HEX_SURFACE_3), 1);
	inner = box;
	InflateRect(&inner, -S(2), -S(2));
	if (!on) Gfx_Fill(inner, S(4), HEX_BG, 1);
	else DrawTick(box, HEX_WHITE);
	r.left = box.right + S(12);
	Gfx_Text(r, dr.body, hot ? HEX_FG : HEX_FG_2, DT_LEFT | DT_SINGLELINE | DT_VCENTER, label);
}

// The kicker, the heading and the lead from y (below a badge when there's one).
static void DrawHead(const char *kick, const char *head, const char *lead, int lead_hex, float y)
{
	Label(At(RX, y, RW, 16), HEX_FG_3, DT_LEFT, kick);
	Gfx_Text(At(RX, y + HEAD_Y - KICK_Y, RW, 56), dr.head, HEX_FG, DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS, head);
	Gfx_Text(At(RX, y + LEAD_Y - KICK_Y, RW, 76), dr.lead, lead_hex, DT_LEFT | DT_WORDBREAK | DT_END_ELLIPSIS, lead);
}

static void DrawBadge(int hex)
{
	Gfx_Fill(At(RX, BADGE_Y, 56, 56), S(28), hex, 0.16f);
	DrawTick(At(RX + 14, BADGE_Y + 14, 28, 28), hex);
}

// The folder: its label, a field with the path (and CHANGE FOLDER while it can change).
static void DrawFolder(const setup_view_t *v, const char *label, qbool change)
{
	char path[SETUP_PATH * 3];
	RECT r = At(RX, FIELD_Y, RW, FIELD_H), in = r, text;
	Label(At(RX, LABEL_Y, RW, 16), HEX_FG_3, DT_LEFT, label);
	Gfx_Fill(r, S(10), v->refused[0] ? HEX_LOSS : HEX_SURFACE_3, 1);
	InflateRect(&in, -1, -1);
	Gfx_Fill(in, S(10) - 1, HEX_BG, 1);
	Setup_Utf8(v->dir, path, sizeof(path));
	text = r;
	text.left += S(16);
	text.right -= change ? S(160) : S(16);
	Gfx_Text(text, dr.body, HEX_FG, DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_PATH_ELLIPSIS, path);
	if (change) {
		text = Draw_Hit(v, HIT_CHANGE, SP_WELCOME);
		text.right -= S(16);
		Label(text, v->hot == HIT_CHANGE ? HEX_ACCENT_HOT : HEX_ACCENT, DT_RIGHT, "CHANGE FOLDER");
	}
	if (v->refused[0]) {
		Gfx_Text(At(RX, REFUSED_Y, RW, 20), dr.small, HEX_LOSS, DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS, v->refused);
	}
}

// The bar: k full (< 0: not known, a sweep along it).
static void DrawBar(float k)
{
	RECT track = At(RX, BAR_Y, CARD_W - RIGHT_PAD - RX, BAR_H), fill = track;
	int w = track.right - track.left;
	double t = Gfx_Now() - dr.t0;
	place_t sweep;
	Gfx_Fill(track, S(BAR_H / 2), HEX_SURFACE_3, 1);
	fill.right = fill.left + (int)(w * Clamp01(k));
	if (k >= 0 && fill.right - fill.left >= S(BAR_H)) Gfx_Fill(fill, S(BAR_H / 2), HEX_ACCENT, 1);
	Gfx_Clip(k >= 0 ? fill : track);
	sweep.x = track.left - dr.sweep.w / 2.0f + (float)fmod(t / 1.4, 1.0) * (w + dr.sweep.w);
	sweep.y = (track.top + track.bottom) / 2.0f;
	sweep.w = (float)dr.sweep.w;
	sweep.h = (float)S(BAR_H);
	sweep.alpha = k >= 0 ? 0.7f : 0.5f;
	sweep.angle = 0;
	Gfx_Blit(&dr.sweep, &sweep);
	Gfx_NoClip();
}

// A step: done (a green tick), now (a spinner), or to come (a ring).
static void DrawStep(int i, int now, const char *text)
{
	RECT dot = At(RX, STEP_Y + i * STEP_GAP, 22, 22), inner = dot, r = At(RX + 36, STEP_Y + i * STEP_GAP - 4, RW - 36, 30);
	place_t spin;
	InflateRect(&inner, -S(2), -S(2));
	if (i < now) {
		Gfx_Fill(dot, S(11), HEX_WIN, 1);
		DrawTick(dot, HEX_BG);
	}
	else if (i > now) {
		Gfx_Fill(dot, S(11), HEX_SURFACE_3, 1);
		Gfx_Fill(inner, S(9), HEX_SURFACE, 1);
	}
	else {
		spin.x = (dot.left + dot.right) / 2.0f;
		spin.y = (dot.top + dot.bottom) / 2.0f;
		spin.w = spin.h = (float)dr.spin.w;
		spin.alpha = 1;
		spin.angle = (float)fmod((Gfx_Now() - dr.t0) / 0.9, 1.0) * 6.2831853f;
		Gfx_Blit(&dr.spin, &spin);
	}
	Gfx_Text(r, dr.body, i < now ? HEX_FG_2 : i == now ? HEX_FG : HEX_FG_3, DT_LEFT | DT_SINGLELINE | DT_VCENTER, text);
}

static void DrawFootFrame(void)
{
	RECT foot = At(PANEL_W, FOOT_Y, CARD_W - PANEL_W, CARD_H - FOOT_Y), rule = foot;
	Gfx_Fill(foot, 0, HEX_FOOT, 1);
	rule.bottom = rule.top + max(S(1), 1);
	Gfx_Fill(rule, 0, HEX_SURFACE_2, 1);
}

// The footer's line over the bar: what's in of all (and how fast), the percentage.
static void DrawProgress(const setup_view_t *v, const setup_status_t *st)
{
	char line[96];
	float k = st->total > 0 ? (float)((double)st->done / (double)st->total) : -1;
	RECT r = At(RX, ROW_Y, CARD_W - RIGHT_PAD - RX, 34);
	line[0] = '\0';
	if (st->phase == SP_DOWNLOADING && st->total > 0) {
		int n = snprintf(line, sizeof(line), "%.0f MB of %.0f MB", st->done / BYTES_MB, st->total / BYTES_MB);
		if (v->rate > 0 && n > 0 && n < (int)sizeof(line)) {
			snprintf(line + n, sizeof(line) - n, "  \xC2\xB7  %.1f MB/s", v->rate / BYTES_MB);
		}
	}
	else if (st->phase == SP_CHECKING && st->total > 0) strlcpy(line, "Checking the files already there", sizeof(line));
	else if (st->phase == SP_REMOVING) strlcpy(line, "Removing QWLeague's files", sizeof(line));
	Gfx_Text(r, dr.small, HEX_FG_2, DT_LEFT | DT_SINGLELINE | DT_VCENTER, line);
	if (k >= 0) {
		snprintf(line, sizeof(line), "%d%%", (int)(k * 100));
		Gfx_Text(r, dr.pct, HEX_FG, DT_RIGHT | DT_SINGLELINE | DT_VCENTER, line);
	}
	DrawBar(st->phase == SP_FINISHING ? 1.0f : k);
}

// The welcome footer's left: the download's size and the room on the drive.
static void DrawNeed(const setup_view_t *v, const setup_status_t *st)
{
	char line[64];
	RECT r = At(RX, BTN_Y + 4, 300, 24);
	if (st->release > 0) {
		snprintf(line, sizeof(line), "%.0f MB download", st->release / BYTES_MB);
		Gfx_Text(r, dr.small, HEX_FG, DT_LEFT | DT_SINGLELINE | DT_VCENTER, line);
	}
	OffsetRect(&r, 0, S(st->release > 0 ? 24.0f : 12.0f));
	Gfx_Text(r, dr.small, HEX_FG_2, DT_LEFT | DT_SINGLELINE | DT_VCENTER, v->room);
}

// ---------------------------------------------------------------------------
// drawing: the screens

static void DrawWelcome(const setup_view_t *v, const setup_status_t *st)
{
	DrawHead("QWLEAGUE SETUP", "INSTALL QWLEAGUE", "Ranked QuakeWorld: matchmaking, the ladder, voice and your stats, in one client.",
	         HEX_FG_2, KICK_Y);
	DrawFolder(v, "INSTALL LOCATION", true);
	DrawCheck(v, HIT_CHECK, SP_WELCOME, v->desktop, "Create a desktop shortcut");
	DrawCheck(v, HIT_CHECK2, SP_WELCOME, v->startmenu, "Add QWLeague to the Start menu");
	DrawNeed(v, st);
	DrawButton(v, SP_WELCOME);
}

static void DrawWorking(const setup_view_t *v, const setup_status_t *st)
{
	char kick[64];
	int now = st->phase == SP_DOWNLOADING ? 1 : st->phase == SP_FINISHING ? 2 : 0;
	if (st->version[0]) snprintf(kick, sizeof(kick), "VERSION %s", st->version);
	else strlcpy(kick, "QWLEAGUE SETUP", sizeof(kick));
	if (st->phase == SP_REMOVING) {
		DrawHead("QWLEAGUE", "UNINSTALLING QWLEAGUE", "Removing what QWLeague installed.", HEX_FG_2, KICK_Y);
	}
	else {
		DrawHead(kick, "INSTALLING QWLEAGUE", "Take a look round while it comes in.", HEX_FG_2, KICK_Y);
		DrawStep(0, now, st->phase == SP_CHECKING && st->total > 0 ? "Checking your files" : "Getting the newest version");
		DrawStep(1, now, "Downloading");
		DrawStep(2, now, "Installing");
	}
	DrawProgress(v, st);
}

static void DrawOutcome(const setup_view_t *v, const setup_status_t *st)
{
	char kick[64];
	snprintf(kick, sizeof(kick), "VERSION %s", st->version);
	switch (st->phase) {
	case SP_DONE:
		DrawBadge(HEX_WIN);
		DrawHead(kick, "QWLEAGUE IS INSTALLED", v->note[0] ? v->note : DONE_LEAD, v->note[0] ? HEX_LOSS : HEX_FG_2, KICK_Y + BADGED);
		Gfx_Text(Draw_Hit(v, HIT_SECOND, SP_DONE), dr.button, v->hot == HIT_SECOND ? HEX_FG : HEX_FG_3,
		         DT_CENTER | DT_SINGLELINE | DT_VCENTER, "CLOSE");
		break;
	case SP_FAILED:
		DrawHead("QWLEAGUE SETUP", "THE INSTALL DIDN'T FINISH", st->why, HEX_LOSS, KICK_Y);
		break;
	case SP_UNINSTALL:
		DrawHead("QWLEAGUE", "UNINSTALL QWLEAGUE", "This removes QWLeague from this PC.", HEX_FG_2, KICK_Y);
		DrawFolder(v, "INSTALLED IN", false);
		DrawCheck(v, HIT_CHECK, SP_UNINSTALL, v->wipe, "Also delete my settings, configs and demos");
		if (st->why[0]) Gfx_Text(At(RX, CHECK_Y + CHECK_GAP + 6, RW, 44), dr.small, HEX_LOSS, DT_LEFT | DT_WORDBREAK, st->why);
		break;
	case SP_REMOVED:
		DrawBadge(HEX_WIN);
		DrawHead("QWLEAGUE", "QWLEAGUE IS UNINSTALLED", "Thanks for playing.", HEX_FG_2, KICK_Y + BADGED);
		break;
	case SP_WELCOME:     // falls through
	case SP_CHECKING:    // falls through
	case SP_DOWNLOADING: // falls through
	case SP_FINISHING:   // falls through
	case SP_REMOVING:    break;
	}
	DrawButton(v, st->phase);
}

void Draw_Show(HWND wnd, const setup_view_t *v, const setup_status_t *st)
{
	if (!Gfx_DC()) return;
	if (!dr.t0) dr.t0 = Gfx_Now();
	dr.s = v->scale;
	Gfx_Clear();
	Gfx_Fill(At(0, 0, CARD_W, CARD_H), 0, HEX_SURFACE, 1);
	Show_Draw(At(0, 0, PANEL_W, CARD_H), Gfx_Now());
	DrawFootFrame();
	DrawWindowButtons(v);
	switch (st->phase) {
	case SP_WELCOME:     DrawWelcome(v, st); break;
	case SP_CHECKING:    // falls through
	case SP_DOWNLOADING: // falls through
	case SP_FINISHING:   // falls through
	case SP_REMOVING:    DrawWorking(v, st); break;
	case SP_DONE:        // falls through
	case SP_FAILED:      // falls through
	case SP_UNINSTALL:   // falls through
	case SP_REMOVED:     DrawOutcome(v, st); break;
	}
	Gfx_Present(wnd);
}

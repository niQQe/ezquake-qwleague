/*
QWLeague screen — the side panel, Overwatch's: in from the right edge over
everything, the window's full height, the rest dimmed behind it; its head (a
kicker over a title, a line under it, its close) and what it holds follow it
in. And what its two users share — notifications (qwl_notify.c) and friends
(qwl_friends.c): the slide, the keyboard while it's open, the shade over its
list's foot, their lists rebuilt only when what they're made from changes,
their examples. Siblings: qwl_menu_common.c and the rest qwl_menu.h lists.
*/

#include "qwl_menu.h"

#define SIDE_HEAD_H     WP(104)
#define SIDE_CONTENT_AT 0.12f   // its content follows the panel in this late, row by row

float SideClock(double t0)
{
	return ViewClock(t0) - SIDE_CONTENT_AT;
}

void Draw_Cross(qwl_rect_t x, int id, float k)
{
	float cx = x.x + x.w / 2, cy = x.y + x.h / 2, d = x.w * 0.2f;
	color_t c = QWL_RGB(UI_Hover() == id ? HEX_WHITE : QWL_HEX_FG_DIM, (int)(255 * k));
	if (UI_Hover() == id) UI_NineSlice(x, WP(6), "rr-surface-hi", 1.0f);
	UI_Line(cx - d, cy - d, cx + d, cy + d, WP(1.6f), c);
	UI_Line(cx - d, cy + d, cx + d, cy - d, WP(1.6f), c);
	UI_Region(id, x);
}

qwl_rect_t Draw_SidePanel(float k, double t0, const qwl_side_t *S)
{
	qwl_rect_t p = Rect(CW - SIDE_W * EaseInOutCubic(k), 0, SIDE_W, CH);
	float e = Stagger(SideClock(t0), 0, 0.04f, 0.4f), o;

	// everything behind it dims, the bars too; anywhere on it shuts the panel
	UI_Fill(Rect(0, 0, CW, CH), QWL_RGB(QWL_HEX_BG, (int)(170 * k)));   // (linear: the dim just fades)
	UI_Backdrop(S->scrim, Rect(0, 0, CW, CH));

	UI_Drop(p, WP(40), 0.9f);
	UI_Backdrop(S->panel, p);
	UI_Fill(p, COL_SURFACE);
	UI_ClipBegin(p);
	UI_PicTint(Rect(p.x - WP(160), p.y - WP(200), WP(520), WP(400)), "glow-white", COL_ACCENT, 0.12f);
	UI_ClipEnd();
	UI_Fill(Rect(p.x, p.y, 1, p.h), COL_BORDER_STRONG);

	// its head: the kicker, the title, the line under it; its close
	o = PushAlpha(e);
	{
		qwl_text_t kt = TLabel(WP(9), COL_ACCENT_HOT), tt = THead(WP(28), COL_WHITE), st = TLabel(WP(9), COL_FG_DIM);
		float x = p.x + WP(26) + WP(24) * (1 - e);
		kt.track = 0.45f; tt.track = 0.04f; st.track = 0.28f;
		UI_TextAt(x, p.y + WP(20), kt, S->kicker);
		UI_TextAt(x, p.y + WP(42), tt, S->title);
		if (S->sub && S->sub[0]) UI_TextAt(x, p.y + WP(42) + UI_CapHeight(tt) + WP(12), st, S->sub);
		Draw_Cross(Rect(x - WP(26) + p.w - WP(52), p.y + WP(26), WP(30), WP(30)), S->close, 1.0f);
		UI_Fill(Rect(x - WP(26) + WP(20), p.y + SIDE_HEAD_H - 1, p.w - WP(40), 1), COL_RULE);
	}
	PopAlpha(o);
	return Rect(p.x, p.y + SIDE_HEAD_H, p.w, p.h - SIDE_HEAD_H);
}

// ---------------------------------------------------------------------------
// what the two panels share

void Side_Open(qwl_sidepanel_t *s)
{
	s->open = true;
	s->t0 = UI_Now();
	UI_ScrollReset(&s->scroll);
}

// The slide's timeline runs at a steady rate either way (a reversal mid-slide
// carries on from where it is); the easing is in the drawing (Draw_SidePanel).
// The panel itself fades in over the first half of it.
qbool Side_Draw(qwl_sidepanel_t *s, float dt, void (*panel)(float dt))
{
	float o;
	s->k = s->open ? min(1.0f, s->k + dt / SIDE_OPEN_S) : max(0.0f, s->k - dt / SIDE_SHUT_S);
	if (s->k <= 0) return false;
	o = PushAlpha(min(1.0f, s->k * 2));
	panel(dt);
	PopAlpha(o);
	return true;
}

int Side_Key(qwl_sidepanel_t *s, int key)
{
	switch (key) {
		case K_MOUSE1:
		case K_MOUSE2:
		case '`':
		case '~':           return SIDE_KEY_PASS;   // clicks come through the panel's click; the console stays reachable
		case K_MWHEELUP:    UI_ScrollBy(&s->scroll, -120); return SIDE_KEY_USED;
		case K_MWHEELDOWN:  UI_ScrollBy(&s->scroll, 120); return SIDE_KEY_USED;
		case K_UPARROW:     UI_ScrollBy(&s->scroll, -60); return SIDE_KEY_USED;
		case K_DOWNARROW:   UI_ScrollBy(&s->scroll, 60); return SIDE_KEY_USED;
		default:            return SIDE_KEY_OTHER;
	}
}

void Side_Shade(const qwl_sidepanel_t *s, qwl_rect_t list)
{
	if (s->scroll.pos < s->scroll.max - 1) UI_Pic(Rect(list.x, list.y + list.h - WP(48), list.w, WP(48)), "shade-bottom", 0.9f);
}

qbool Side_Changed(int seen[2], int gen, qbool mock, int mock_gen)
{
	int m = mock ? mock_gen : -1;
	if (seen[0] == gen && seen[1] == m) return false;
	seen[0] = gen;
	seen[1] = m;
	return true;
}

void Side_MockDrop(void *items, int *n, size_t size, int i, int *gen)
{
	if (i < 0 || i >= *n) return;
	memmove((byte *)items + i * size, (byte *)items + (i + 1) * size, (*n - i - 1) * size);
	(*n)--;
	(*gen)++;
}

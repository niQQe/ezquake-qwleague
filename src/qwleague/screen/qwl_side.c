/*
QWLeague screen — what's laid over a page, either of two shapes, the same
surface and head:
  the side panel  Overwatch's: in from the right edge over everything, the
                  window's full height, the rest dimmed behind it; its head (a
                  kicker over a title, a line under it, its close) and what it
                  holds follow it in. And what its two users share —
                  notifications (qwl_notify.c) and friends (qwl_friends.c): the
                  slide, the keyboard while it's open, the shade over its
                  list's foot, their lists rebuilt only when what they're made
                  from changes, their examples.
  the dialog      every modal the client has (the series' maps, the patch
                  notes, a replay's hand-off, a match called off): the page
                  shaded, a card on the screen's middle, the panel's head, its
                  buttons along its foot. Not the matchmaking flow's bands
                  (qwl_match_join.c): those say the match is moving on.
Siblings: qwl_menu_common.c and the rest qwl_menu.h lists.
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
// the dialog

#define DLG_HEAD_H  WP(96)    // its head (kicker, title), the line under it at its foot...
#define DLG_GAP     WP(22)    // ...its content this far under it; its buttons this far under the content
#define DLG_RISE    WP(16)    // coming in: up from this far down
#define DLG_SHADE   210       // the page under it shaded this much (of 255)
#define DLG_GLOW    0.12f     // its tone's light in the card's top left, as the side panel's
#define DLG_BTN_H   WP(38)    // a button: this tall, this wide at least...
#define DLG_BTN_W   WP(120)
#define DLG_BTN_PAD WP(56)    // ...its label's width and this, past that
#define DLG_BTN_GAP WP(12)
#define DLG_CROSS   WP(30)

TRANSIENT static float      dlg_alpha;   // the alpha Dialog_Begin pushed over (Dialog_End puts it back)...
TRANSIENT static qwl_rect_t dlg_card;    // ...the card it drew

float Dialog_Chrome(const qwl_dialog_t *d)
{
	return (d->title ? DLG_HEAD_H + DLG_GAP : DIALOG_PAD) + (d->n_btn ? DLG_GAP + DLG_BTN_H : 0) + DIALOG_PAD;
}

qwl_rect_t Dialog_Begin(const qwl_dialog_t *d, float k)
{
	qwl_rect_t page = Rect(-qwl_ui.ox, 0, CW + 2 * qwl_ui.ox, CH), card;
	float x, y;
	int i;
	dlg_alpha = PushAlpha(k);
	UI_Fill(page, QWL_RGB(QWL_HEX_SHADE, DLG_SHADE));
	UI_Backdrop(d->shade, page);
	card = dlg_card = ROffset(RCentered(Rect(0, 0, CW, CH), d->w, d->h + Dialog_Chrome(d)), 0, DLG_RISE * (1 - k));
	UI_Drop(card, WP(40), 0.9f);
	UI_NineSliceTint(card, DIALOG_RADIUS, "rr-white", COL_SURFACE, 1.0f);   // solid: the side panel's surface
	UI_PicRoundedTintAt(card, Rect(card.x - WP(160), card.y - WP(200), WP(520), WP(400)), "glow-white", d->tone, DIALOG_RADIUS, DLG_GLOW);
	UI_Backdrop(HIT_MODAL, card);   // on it: nothing under it takes the click
	x = card.x + DIALOG_PAD;
	y = card.y + DIALOG_PAD;
	if (d->title) {   // the side panel's head: the kicker in its tone, the title, the line under them
		qwl_text_t kt = TLabel(WP(9), d->tone), tt = THead(WP(28), COL_WHITE);
		kt.track = 0.45f; tt.track = 0.04f;
		if (d->kicker) UI_TextAt(x, card.y + WP(26), kt, d->kicker);
		UI_TextFit(x, card.y + WP(48), tt, card.w - 2 * DIALOG_PAD - (d->close ? DLG_CROSS : 0), d->title);
		UI_Fill(Rect(x, card.y + DLG_HEAD_H - 1, card.w - 2 * DIALOG_PAD, 1), COL_RULE);
		y = card.y + DLG_HEAD_H + DLG_GAP;
	}
	if (d->close) Draw_Cross(Rect(card.x + card.w - DIALOG_PAD - DLG_CROSS + WP(8), card.y + WP(22), DLG_CROSS, DLG_CROSS), d->close, 1.0f);
	for (x = card.x + card.w - DIALOG_PAD, i = 0; i < d->n_btn; i++) {   // from the foot's right: the first the rightmost
		float bw = max(DLG_BTN_W, UI_TextWidth(TLabel(WP(12), COL_WHITE), d->btn[i].label) + DLG_BTN_PAD);
		x -= bw;
		UI_Button(d->btn[i].id, Rect(x, card.y + card.h - DIALOG_PAD - DLG_BTN_H, bw, DLG_BTN_H), d->btn[i].kind, d->btn[i].label,
		          d->btn[i].kind == BTN_PRIMARY ? 0.15f : 0);
		x -= DLG_BTN_GAP;
	}
	return Rect(card.x + DIALOG_PAD, y, card.w - 2 * DIALOG_PAD, d->h);
}

qwl_rect_t Dialog_Card(void)
{
	return dlg_card;
}

void Dialog_End(void)
{
	PopAlpha(dlg_alpha);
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

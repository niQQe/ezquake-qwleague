/*
QWLeague screen — a fetch that isn't in, in place of what it would show
(Draw_Fetch): on its way, the spinner once it's taken a moment and that the
server's slow after a while; failed, why and TRY AGAIN. And a page with
nothing to show (Draw_EmptyPanel); the spinner itself, and ENTERING ...
beside it (the match flow's). Siblings: qwl_menu_common.c and the rest
qwl_menu.h lists.
*/

#include "qwl_menu.h"

#define FETCH_SHOW   0.15   // a loader shows only once a fetch has taken this long (a quick answer never flashes one)...
#define FETCH_IN     0.25   // ...fading in over this...
#define FETCH_SLOW   5.0    // ...and says the server's slow once it's taken this long
#define FETCH_GAP    0.5    // not drawn for this long: a wait drawn again is a new one
#define FETCH_CLOCKS 8
#define FETCH_FULL   WP(240)   // the full failed panel's height (emblem to its note): a box this tall takes it; a smaller one, a line or two
#define FETCH_ICON   WP(36)    // the full panel's emblem: its disc's radius
#define FETCH_RETRIED 0.9      // TRY AGAIN pressed: the spinner this long, whatever comes back meanwhile

TRANSIENT static struct { char what[40]; double since, seen; } fetch_clock[FETCH_CLOCKS];
TRANSIENT static double fetch_retried = -1000;   // when TRY AGAIN was last pressed
TRANSIENT static double fetch_ids_at;             // the frame Fetch_RetryId last handed ids out in...
TRANSIENT static int    fetch_ids_n;              // ...and how many

// Past the last id (more TRY AGAINs on screen than HIT_RETRY0..LAST), the
// rest share it: they still work, but light together.
int Fetch_RetryId(void)
{
	const int ids = HIT_RETRY_LAST - HIT_RETRY0 + 1;
	if (UI_Now() != fetch_ids_at) { fetch_ids_at = UI_Now(); fetch_ids_n = 0; }
	if (fetch_ids_n < ids) return HIT_RETRY0 + fetch_ids_n++;
	QWL_TableFull("TRY AGAINs a frame (HIT_RETRY0..HIT_RETRY_LAST)", ids);
	return HIT_RETRY_LAST;
}

void Fetch_Retry(void)
{
	fetch_retried = UI_Now();
	QWL_API_RetryNow();
}

// How long what's been on its way, as drawn: since it was first drawn
// loading without a break.
static double Fetch_Waited(const char *what)
{
	double now = UI_Now();
	int i, pick = 0;
	for (i = 0; i < FETCH_CLOCKS; i++) {
		if (!strcmp(fetch_clock[i].what, what)) { pick = i; break; }
		if (fetch_clock[i].seen < fetch_clock[pick].seen) pick = i;
	}
	if (i == FETCH_CLOCKS || now - fetch_clock[pick].seen > FETCH_GAP) {
		strlcpy(fetch_clock[pick].what, what, sizeof(fetch_clock[0].what));
		fetch_clock[pick].since = now;
	}
	fetch_clock[pick].seen = now;
	return now - fetch_clock[pick].since;
}

static void Fetch_Loading(qwl_rect_t r, const char *what)
{
	double waited = Fetch_Waited(what), shown = UI_Now() - fetch_retried < FETCH_RETRIED ? max(waited, FETCH_SHOW + FETCH_IN) : waited;   // asked for: shown at once
	float a = Clamp01((float)((shown - FETCH_SHOW) / FETCH_IN)), old, cx = r.x + r.w / 2, cy = r.y + r.h / 2;
	qbool slow = waited > FETCH_SLOW;
	qwl_text_t t = TLabel(WP(11), COL_FG_DIM), s = TBody(WP(12.5f), COL_FG_DIM);
	if (a <= 0) return;
	old = PushAlpha(a);
	t.track = 0.3f;
	if (r.h >= FETCH_FULL / 2) {   // the spinner over what's coming; slow, that the server is
		float top = cy - WP(slow ? 44 : 32);
		Draw_Spinner(cx, top + WP(16), WP(16));
		UI_TextBox(Rect(r.x, top + WP(46), r.w, 0), t, HA_CENTER, VA_TOP, va("LOADING %s", what));
		if (slow) UI_TextBox(Rect(r.x, top + WP(68), r.w, 0), s, HA_CENTER, VA_TOP, "The server is slow to answer. Still trying...");
	}
	else {   // a line: the spinner beside it
		const char *say = slow ? "STILL LOADING  -  THE SERVER IS SLOW" : va("LOADING %s", what);
		float tw = UI_TextWidth(t, say), x = cx - (tw + WP(30)) / 2;
		Draw_Spinner(x + WP(10), cy, WP(10));
		UI_TextBox(Rect(x + WP(30), r.y, tw, r.h), t, HA_LEFT, VA_MIDDLE, say);
	}
	PopAlpha(old);
}

static void Fetch_Failed(qwl_rect_t r, const char *what, const char *error)
{
	qbool off = QWL_API_Offline();
	const char *title = off ? "CAN'T REACH QWLEAGUE" : va("COULDN'T LOAD %s", what), *icon = off ? "icon-offline" : "icon-alert";
	float cx = r.x + r.w / 2, cy = r.y + r.h / 2;
	qwl_text_t k = TLabel(WP(11), COL_LOSS);
	int retry = Fetch_RetryId();
	k.track = 0.25f;
	if (r.h >= FETCH_FULL) {   // the emblem, what failed, why, and the way to try again
		qwl_text_t h = THead(WP(24), COL_WHITE), b = TBody(WP(14), COL_FG_2), n = TLabel(WP(9), COL_FG_DIM);
		float y = cy - FETCH_FULL / 2, ic = y + FETCH_ICON;
		h.track = 0.06f;
		n.track = 0.3f;
		UI_PicTint(RCentered(Rect(cx, ic, 0, 0), FETCH_ICON * 5, FETCH_ICON * 5), "glow-white", COL_LOSS, 0.18f);
		UI_Circle(cx, ic, FETCH_ICON, HexMix(QWL_HEX_LOSS, QWL_HEX_BG, 0.82f));
		UI_PicTint(RCentered(Rect(cx, ic, 0, 0), FETCH_ICON, FETCH_ICON), icon, COL_LOSS, 1.0f);
		y = ic + FETCH_ICON + WP(18);
		UI_TextBox(Rect(r.x, y, r.w, 0), h, HA_CENTER, VA_TOP, title);
		y += WP(36);
		y += UI_ParagraphCentred(cx, y, b, min(r.w - WP(40), WP(460)), WP(19), 2, error[0] ? error : "Something went wrong on the way.");
		UI_Button(retry, Rect(cx - WP(80), y + WP(14), WP(160), WP(38)), BTN_MUTED, "TRY AGAIN", 0);
		UI_TextBox(Rect(r.x, y + WP(62), r.w, 0), n, HA_CENTER, VA_TOP, "OR WAIT: IT TRIES AGAIN BY ITSELF");
	}
	else {   // a line (a second for why, when there's room): the emblem, what failed, TRY AGAIN beside it
		qwl_text_t link = TLabel(WP(11), UI_Hover() == retry ? COL_WHITE : COL_ACCENT);
		const char *again = "TRY AGAIN";
		qbool two = r.h >= WP(64) && error[0];
		float tw = UI_TextWidth(k, title), lw, x, ly = two ? cy - WP(12) : cy;
		link.track = 0.25f;
		lw = UI_TextWidth(link, again);
		x = cx - (WP(24) + tw + WP(18) + lw) / 2;
		UI_PicTint(RCentered(Rect(x + WP(8), ly, 0, 0), WP(16), WP(16)), icon, COL_LOSS, 1.0f);
		UI_TextBox(Rect(x + WP(24), ly - WP(10), tw, WP(20)), k, HA_LEFT, VA_MIDDLE, title);
		UI_TextBox(Rect(x + WP(24) + tw + WP(18), ly - WP(10), lw, WP(20)), link, HA_LEFT, VA_MIDDLE, again);
		UI_Region(retry, Rect(x + WP(24) + tw + WP(10), ly - WP(14), lw + WP(16), WP(28)));
		if (two) UI_ParagraphCentred(cx, ly + WP(16), TBody(WP(12), COL_FG_DIM), r.w - WP(24), WP(16), 1, error);
	}
}

void Draw_Fetch(qwl_rect_t r, qwl_ladder_state_t state, const char *what, const char *error)
{
	if (state == QWL_LADDER_FAILED && UI_Now() - fetch_retried < FETCH_RETRIED) Fetch_Loading(r, what);   // just asked again: it's on its way
	else if (state == QWL_LADDER_FAILED) Fetch_Failed(r, what, error);
	else if (state != QWL_LADDER_READY) Fetch_Loading(r, what);
}

void Draw_EmptyPanel(qwl_rect_t r, const char *title, const char *line, int button, const char *label)
{
	qwl_text_t h = THead(WP(30), COL_WHITE), b = TBody(WP(13), COL_FG_DIM);
	UI_NineSlice(r, WP(14), "rr-surface-grad", 1.0f);
	UI_PicTint(Rect(r.x + r.w * 0.2f, r.y - WP(60), r.w * 0.6f, WP(300)), "glow-white", COL_ACCENT, 0.08f);
	UI_NineSlice(r, WP(14), "rim-border", 0.8f);
	UI_TextBox(Rect(r.x, r.y + WP(64), r.w, 0), h, HA_CENTER, VA_TOP, title);
	UI_TextBox(Rect(r.x, r.y + WP(64) + UI_CapHeight(h) + WP(16), r.w, 0), b, HA_CENTER, VA_TOP, line);
	if (label) UI_Button(button, Rect(r.x + r.w / 2 - WP(100), r.y + WP(160), WP(200), WP(48)), BTN_PRIMARY, label, 0);
}

// ---------------------------------------------------------------------------
// the spinner, and ENTERING ... beside it

#define SPIN_TURN    1.1     // the spinner: seconds its blades take round...
#define SPIN_TRI     2.6     // ...its triangle, the other way
// What's being entered (ENTERING LOBBY, ENTERING GAME) in caps, the spinner
// beside it, centred in band (cut to it), dx off its middle: the ready
// modal's, the join modal's.
void Draw_Entering(qwl_rect_t band, const char *what, float dx)
{
	qwl_text_t m = THead(QWL_ENTER_PX, COL_WHITE);
	const float gap = 22;
	float tw, x;
	m.track = QWL_ENTER_TRACK;
	tw = UI_TextWidth(m, what);
	x = band.x + band.w / 2 - (tw + gap + 2 * QWL_SPIN_R) / 2 + dx;
	UI_ClipBegin(band);
	UI_TextBox(Rect(x, band.y, tw, band.h), m, HA_LEFT, VA_MIDDLE, what);
	Draw_Spinner(x + tw + gap + QWL_SPIN_R, band.y + band.h / 2, QWL_SPIN_R);
	UI_ClipEnd();
}

// The spinner (three blades round a triangle turning the other way,
// breathing), r its radius, centred at (cx, cy).
void Draw_Spinner(float cx, float cy, float r)
{
	Draw_SpinnerTint(cx, cy, r, COL_WHITE);
}

void Draw_SpinnerTint(float cx, float cy, float r, color_t tint)
{
	double t = UI_AnimTime();
	float breathe = 0.86f + 0.14f * (float)sin(t * 3.1);
	UI_PicSpin(RCentered(Rect(cx, cy, 0, 0), 2 * r, 2 * r), "spin-blades", (float)(fmod(t / SPIN_TURN, 1.0) * 2 * M_PI), tint, 1.0f);
	UI_PicSpin(RCentered(Rect(cx, cy, 0, 0), r * breathe, r * breathe), "spin-tri",
	           (float)(-fmod(t / SPIN_TRI, 1.0) * 2 * M_PI), tint, 0.9f);
}

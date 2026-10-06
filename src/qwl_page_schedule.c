/*
QWLeague screen — SCHEDULED GAMES: every clan practice and tournament game
ahead, soonest first (the web's /schedule). The next one is a versus banner
— each side's colour and honeycomb from its edge, the clock counting down
between them — and the rest follow day by day, a versus card each: when,
the two sides facing off, what it is. Filtered by kind. qwl_mock_schedule
puts examples on top (the dev client shows them from the start).
*/

#include "qwl_menu.h"

enum {
	HIT_SC_ROW0 = QWL_HITS_SCHEDULE, HIT_SC_ROW_LAST = HIT_SC_ROW0 + QWL_UP_MAX - 1,
	HIT_SC_HERO, HIT_SC_KIND0, HIT_SC_KIND2 = HIT_SC_KIND0 + 2
};

static const char *sc_kinds[3] = { "ALL", "TOURNAMENTS", "PRACTICE" };
static const unsigned sc_side_bright[2] = { 0xff5a5a, 0x6f6fff };   // the sides when no kit says otherwise
static const unsigned sc_side_fill[2]   = { 0x600000, 0x363692 };

static int          sc_kind;
static qwl_scroll_t sc_scroll;
static qwl_glide_t  sc_kind_glide;
static double       sc_t0 = -10;
#ifdef QWL_HOT
static qbool        sc_mock = true;              // qwl_mock_schedule: example games on top (the dev client shows them)
#else
static qbool        sc_mock;                     // qwl_mock_schedule: example games on top (dev)
#endif

#define SC_ROW_H   WP(84)
#define SC_HERO_H  WP(250)

// ---------------------------------------------------------------------------
// the sides

static qbool Sc_Kits(const qwl_up_t *m)
{
	return m->side[0].topcolor >= 0 && m->side[1].topcolor >= 0 && m->side[0].topcolor != m->side[1].topcolor;
}

color_t Up_Bright(const qwl_up_t *m, int s)
{
	if (Sc_Kits(m)) return m->side[s].topcolor == 16 ? QWL_RGB(0x8a8a8a, 255) : QwBright(m->side[s].topcolor, 255);
	return QWL_RGB(sc_side_bright[s], 255);
}

color_t Up_Fill(const qwl_up_t *m, int s)
{
	return Sc_Kits(m) ? QwSwatch(m->side[s].topcolor, 255) : QWL_RGB(sc_side_fill[s], 255);
}

// A side's tile: a clan's tag on its kit, a player's initial on the side's colour.
static void Sc_Tile(qwl_rect_t t, const qwl_up_t *m, int s, float px)
{
	const qwl_up_side_t *d = &m->side[s];
	char ini[2] = { d->name[0] ? (char)toupper((unsigned char)d->name[0]) : '?', 0 };
	UI_NineSliceTint(t, t.h * 0.22f, "rr-white", Up_Fill(m, s), 1.0f);
	UI_NineSlice(t, t.h * 0.22f, "rim-strong", 0.8f);
	UI_TextBox(t, THead(px, COL_WHITE), HA_CENTER, VA_MIDDLE, d->tag[0] ? QwPlain(d->tag) : ini);
}

// "OVERDUE", "STARTING", "IN 45M", "IN 2H 14M", "IN 3D 4H".
const char *Up_Until(double when)
{
	int s = (int)(when - (double)time(NULL));
	if (s < -3600) return "OVERDUE";   // the server still has it ahead, long past its kickoff
	if (s <= 60) return "STARTING";
	if (s < 3600) return va("IN %dM", s / 60);
	if (s < 86400) return va("IN %dH %02dM", s / 3600, (s % 3600) / 60);
	return va("IN %dD %dH", s / 86400, (s % 86400) / 3600);
}

// What a game is: a tournament's name (gold) or PRACTICE, then its stage or format.
static const char *Sc_What(const qwl_up_t *m)
{
	return m->kind == QWL_UP_PRAC ? va("%s PRACTICE", UI_Upper(m->mode[0] ? m->mode : "4on4")) : m->event[0] ? m->event : "TOURNAMENT";
}

static const char *Sc_Detail(const qwl_up_t *m)
{
	if (m->kind != QWL_UP_PRAC && m->stage[0]) return m->stage;
	if (m->bestof > 1) return m->fixed ? va("GAME OF %d", m->bestof) : va("BEST OF %d", m->bestof);
	return "";
}

static qbool Sc_Shown(const qwl_up_t *m)
{
	return sc_kind == 0 || (sc_kind == 1 ? m->kind != QWL_UP_PRAC : m->kind == QWL_UP_PRAC);
}

// ---------------------------------------------------------------------------
// the next game, as a banner

static void Sc_Hero(qwl_rect_t r, const qwl_up_t *m, float e)
{
	float cx = r.x + r.w / 2, cy = r.y + r.h / 2, fw = r.w * 0.55f, pulse = 0.5f + 0.5f * (float)sin(curtime * 4);
	qbool live = m->status == QWL_UP_LIVE;
	int s;
	r = ROffset(r, 0, WP(12) * (1 - e));
	UI_Region(HIT_SC_HERO, r);

	// the ground: dark (a tournament game: the stage behind it, warm), each
	// side's colour and honeycomb from its edge, fading in toward the clock
	UI_NineSlice(r, WP(14), "rr-surface-grad", 1.0f);
	if (m->kind != QWL_UP_PRAC) {
		UI_PicRounded(r, "tourn/stage-color", 1920.0f / 860.0f, WP(14), 0.55f);
		UI_NineSliceTint(r, WP(14), "rr-white", RGBA_TO_COLOR(8, 6, 4, 255), 0.45f);
	}
	UI_ClipBegin(RInset(r, 1));
	UI_PicTint(Rect(r.x - WP(10), cy - fw / 2, fw, fw), "flank-plate", Up_Bright(m, 0), 0.5f);
	UI_PicTint(Rect(r.x - WP(10), cy - fw / 2, fw, fw), "flank-hex", Up_Bright(m, 0), 0.6f);
	UI_PicTint(Rect(r.x + r.w - fw + WP(10), cy - fw / 2, fw, fw), "flank-plate-r", Up_Bright(m, 1), 0.5f);
	UI_PicTint(Rect(r.x + r.w - fw + WP(10), cy - fw / 2, fw, fw), "flank-hex-r", Up_Bright(m, 1), 0.6f);
	UI_PicTint(Rect(cx - WP(260), r.y - WP(60), WP(520), r.h + WP(120)), "glow-white", RGBA_TO_COLOR(0, 0, 0, 255), 0.7f);
	UI_ClipEnd();
	if (live) UI_NineSlice(r, WP(14), "rim-accent", 0.5f + 0.4f * pulse);
	else if (m->kind != QWL_UP_PRAC) UI_NineSliceTint(r, WP(14), "rim-white", COL_GOLD, 0.6f);
	else UI_NineSlice(r, WP(14), "rim-border", 0.9f);

	// the sides, facing in: the tile big, the name, the seed
	for (s = 0; s < 2; s++) {
		const qwl_up_side_t *d = &m->side[s];
		qwl_text_t nt = THead(WP(30), COL_WHITE), sd = TLabel(WP(8.5f), QWL_RGB(0xffffff, 170));
		float tw = WP(84), tx = s == 0 ? r.x + WP(60) : r.x + r.w - WP(60) - tw, room = r.w / 2 - WP(240) - tw;
		nt.track = 0.04f; sd.track = 0.3f;
		UI_PicTint(Rect(tx - tw * 0.6f, cy - tw * 1.1f, tw * 2.2f, tw * 2.2f), "glow-white", Up_Bright(m, s), 0.25f);
		Sc_Tile(Rect(tx, cy - tw / 2, tw, tw), m, s, WP(24));
		if (s == 0) {
			UI_TextFit(tx + tw + WP(22), cy - UI_CapHeight(nt) / 2 - (d->seed ? WP(8) : 0), nt, room, d->name[0] ? d->name : "TBD");
			if (d->seed) UI_TextAt(tx + tw + WP(22), cy + UI_CapHeight(nt) / 2 + WP(4), sd, va("SEED %d", d->seed));
		}
		else {
			float nw = min(UI_TextWidth(nt, d->name[0] ? d->name : "TBD"), room);
			UI_TextFit(tx - WP(22) - nw, cy - UI_CapHeight(nt) / 2 - (d->seed ? WP(8) : 0), nt, room, d->name[0] ? d->name : "TBD");
			if (d->seed) UI_TextBox(Rect(tx - WP(22) - WP(200), cy + UI_CapHeight(nt) / 2 + WP(4), WP(200), 0), sd, HA_RIGHT, VA_TOP, va("SEED %d", d->seed));
		}
	}

	// the clock between them
	{
		qwl_text_t k = TLabel(WP(9), live ? COL_ACCENT : COL_FG_2), big = THead(WP(46), COL_WHITE);
		qwl_text_t what = TLabel(WP(9.5f), m->kind == QWL_UP_PRAC ? COL_ACCENT : COL_GOLD), det = TLabel(WP(8.5f), COL_FG_DIM);
		const char *clock;
		int left = (int)(m->when - (double)time(NULL));
		k.track = 0.45f; big.track = 0.04f; what.track = 0.3f; det.track = 0.25f;
		if (live) clock = "LIVE";
		else if (left < 86400) clock = va("%02d:%02d:%02d", max(0, left) / 3600, (max(0, left) % 3600) / 60, max(0, left) % 60);
		else clock = va("%dD %02dH", left / 86400, (left % 86400) / 3600);
		UI_TextBox(Rect(cx - WP(200), r.y + WP(40), WP(400), 0), k, HA_CENTER, VA_TOP, live ? "ON NOW" : "NEXT UP");
		if (live) {
			big.color = COL_ACCENT;
			UI_Circle(cx - UI_TextWidth(big, clock) / 2 - WP(18), r.y + WP(66) + UI_CapHeight(big) / 2, WP(6), QWL_RGB(QWL_HEX_ACCENT, (int)(140 + 115 * pulse)));
		}
		UI_TextBox(Rect(cx - WP(220), r.y + WP(66), WP(440), 0), big, HA_CENTER, VA_TOP, clock);
		UI_TextBox(Rect(cx - WP(220), r.y + WP(66) + UI_CapHeight(big) + WP(22), WP(440), 0), what, HA_CENTER, VA_TOP, Sc_What(m));
		UI_TextBox(Rect(cx - WP(220), r.y + WP(66) + UI_CapHeight(big) + WP(40), WP(440), 0), det, HA_CENTER, VA_TOP,
		           va("%s%s%s", Sc_Detail(m), Sc_Detail(m)[0] ? "  -  " : "", FmtDate(m->when, "%a %b %d  %H:%M")));
		if (m->casters[0]) UI_TextBox(Rect(cx - WP(220), r.y + r.h - WP(30), WP(440), 0), det, HA_CENTER, VA_TOP, va("CAST BY %s", UI_Upper(m->casters)));
	}
}

// ---------------------------------------------------------------------------
// a game, as a card

static void Sc_Row(qwl_rect_t r, const qwl_up_t *m, int slot)
{
	int id = HIT_SC_ROW0 + slot;
	qbool tourn = m->kind != QWL_UP_PRAC, live = m->status == QWL_UP_LIVE, played = m->status == QWL_UP_PLAYED;
	float kh = UI_HoverK(id), cy = r.y + r.h / 2, lw = tourn ? WP(214) : WP(150);   // the left block: the stage's art for a tournament game
	float cx = r.x + lw + WP(10) + (r.w - lw - WP(10) - WP(320)) / 2, tx = r.x + WP(24);
	float o = PushAlpha(played ? 0.55f : 1.0f);
	UI_Region(id, r);

	UI_NineSlice(r, WP(12), "rr-surface-2", 1.0f);
	UI_NineSlice(r, WP(12), "rr-surface-row-hot", 0.6f * kh);
	if (live) UI_WashLeft(r, WP(12), COL_ACCENT, 0.12f, r.w * 0.5f);
	else if (tourn) UI_WashLeft(r, WP(12), COL_GOLD, 0.07f + 0.04f * kh, r.w * 0.6f);   // a tournament game: warmer

	// a tournament game: a window onto the stage on the left, warm, its time on it
	if (tourn) {
		qwl_rect_t art = Rect(r.x + WP(6), r.y + WP(6), lw - WP(6), r.h - WP(12));
		UI_PicRounded(art, "tourn/stage-color", 1920.0f / 860.0f, WP(8), 1.0f);
		UI_NineSliceTint(art, WP(8), "rr-white", RGBA_TO_COLOR(8, 6, 4, 255), 0.38f);
		UI_ClipBegin(art);
		UI_PicTint(Rect(art.x - art.w * 0.2f, art.y + art.h * 0.3f, art.w * 1.4f, art.h * 1.2f), "glow-white", COL_GOLD, 0.22f + 0.1f * kh);
		UI_ClipEnd();
		UI_NineSliceTint(art, WP(8), "rim-white", COL_GOLD, 0.45f);
		tx = art.x + WP(18);
	}

	// when: the kickoff big, the countdown (or LIVE / PLAYED) under it
	{
		qwl_text_t tm = THead(WP(24), COL_WHITE), un = TLabel(WP(8.5f), live ? COL_ACCENT : tourn ? COL_GOLD : COL_FG_DIM);
		un.track = 0.25f; tm.track = 0.04f;
		UI_TextAt(tx, cy - UI_CapHeight(tm) + WP(2), tm, FmtDate(m->when, "%H:%M"));
		if (live) {
			qwl_rect_t b = Rect(tx, cy + WP(8), UI_TextWidth(TLabel(WP(8), 0), "LIVE") + WP(24), WP(17));
			UI_NineSlice(b, WP(4), "rr-accent", 1.0f);
			UI_Circle(b.x + WP(8), b.y + b.h / 2, WP(3), QWL_RGB(0xffffff, (int)(140 + 115 * (0.5f + 0.5f * sin(curtime * 4)))));
			UI_TextBox(Rect(b.x + WP(15), b.y, b.w - WP(15), b.h), TLabel(WP(8), COL_WHITE), HA_LEFT, VA_MIDDLE, "LIVE");
		}
		else UI_TextAt(tx, cy + WP(10), un, played ? "PLAYED" : Up_Until(m->when));
		if (!tourn) UI_Fill(Rect(r.x + lw, r.y + WP(14), 1, r.h - WP(28)), COL_RULE_FAINT);
	}

	// the sides, facing off across VS, each lit in its colour
	{
		qwl_text_t nt = THead(WP(18), COL_WHITE), vs = TLabel(WP(10), COL_FG_FAINT);
		float tile = WP(38), room = cx - WP(40) - tile - WP(14) - (r.x + lw + WP(20)), nw;
		const qwl_up_side_t *a = &m->side[0], *b = &m->side[1];
		nt.track = 0.04f; vs.track = 0.3f;
		UI_ClipBegin(RInset(r, 1));
		UI_PicTint(Rect(cx - WP(40) - tile - WP(180), cy - WP(60), WP(240), WP(120)), "glow-white", Up_Bright(m, 0), 0.12f + 0.06f * kh);
		UI_PicTint(Rect(cx + WP(40) + tile - WP(60), cy - WP(60), WP(240), WP(120)), "glow-white", Up_Bright(m, 1), 0.12f + 0.06f * kh);
		UI_ClipEnd();
		Sc_Tile(Rect(cx - WP(40) - tile, cy - tile / 2, tile, tile), m, 0, WP(12));
		nw = min(UI_TextWidth(nt, a->name[0] ? a->name : "TBD"), room);
		UI_TextFit(cx - WP(40) - tile - WP(14) - nw, cy - UI_CapHeight(nt) / 2, nt, room, a->name[0] ? a->name : "TBD");
		UI_TextBox(Rect(cx - WP(30), cy - WP(10), WP(60), WP(20)), vs, HA_CENTER, VA_MIDDLE, "VS");
		Sc_Tile(Rect(cx + WP(40), cy - tile / 2, tile, tile), m, 1, WP(12));
		UI_TextFit(cx + WP(40) + tile + WP(14), cy - UI_CapHeight(nt) / 2, nt, room, b->name[0] ? b->name : "TBD");
	}

	// what it is, and who's casting it
	{
		qwl_text_t wt = TLabel(WP(9), m->kind == QWL_UP_PRAC ? COL_ACCENT : COL_GOLD), dt = TLabel(WP(8), COL_FG_DIM);
		float rx = r.x + r.w - WP(24), w = WP(290);
		wt.track = 0.25f; dt.track = 0.22f;
		UI_Fill(Rect(rx - w - WP(16), r.y + WP(14), 1, r.h - WP(28)), tourn ? QWL_RGB(QWL_HEX_WARN, 60) : COL_RULE_FAINT);
		if (tourn) {
			UI_PicTint(Rect(rx - w, cy - WP(19), WP(11), WP(11)), "icon-tournaments", COL_GOLD, 1.0f);
			UI_TextFit(rx - w + WP(16), cy - WP(18), wt, w - WP(16), Sc_What(m));
		}
		else UI_TextFit(rx - w, cy - WP(18), wt, w, Sc_What(m));
		UI_TextFit(rx - w, cy - WP(3), dt, w, va("%s%s%s", Sc_Detail(m), m->region[0] ? "  -  " : "", UI_Upper(m->region)));
		if (m->casters[0]) UI_TextFit(rx - w, cy + WP(12), dt, w, va("CAST BY %s", UI_Upper(m->casters)));
	}

	// the frame: live in the accent; a tournament game in gold, a gold line
	// along its top; else the border, the accent under the pointer
	if (live) UI_NineSlice(r, WP(12), "rim-accent", 0.6f);
	else if (tourn) {
		UI_NineSliceTint(r, WP(12), "rim-white", COL_GOLD, 0.35f + 0.35f * kh);
		UI_Pic(Rect(r.x + WP(30), r.y, r.w - WP(60), 1), "line-fade", 0.0f);
		UI_PicTint(Rect(r.x + lw, r.y - WP(4), r.w - lw - WP(30), WP(8)), "glow-line", COL_GOLD, 0.35f + 0.25f * kh);
	}
	else {
		UI_NineSlice(r, WP(12), "rim-border", 0.8f * (1 - kh));
		UI_NineSlice(r, WP(12), "rim-accent", 0.6f * kh);
	}
	PopAlpha(o);
}

// ---------------------------------------------------------------------------
// examples (qwl_mock_schedule): every kind and state at once, after the web's mock

static void Sc_MockSide(qwl_up_side_t *s, const char *name, const char *tag, int top, int seed)
{
	strlcpy(s->name, name, sizeof(s->name));
	strlcpy(s->tag, tag, sizeof(s->tag));
	s->topcolor = top;
	s->seed = seed;
}

static int Sc_Mock(qwl_up_t *out, int cap)
{
	double now = (double)time(NULL);
	qwl_up_t *m;
	if (cap < 5) return 0;
	memset(out, 0, 5 * sizeof(*out));
	m = &out[0];   // on now: the top two seeds
	m->kind = QWL_UP_OFFICIAL; m->status = QWL_UP_LIVE; m->when = now - 1200; strlcpy(m->mode, "4on4", 16); strlcpy(m->region, "eu", 8);
	strlcpy(m->event, "QWLEAGUE SEASON 2", 64); strlcpy(m->stage, "DIVISION 1 - GROUP - ROUND 3", 48); strlcpy(m->casters, "Milton", 64);
	Sc_MockSide(&m->side[0], "Black Book", "Book", 4, 1); Sc_MockSide(&m->side[1], "Hell Xpress", "HX", 13, 2);
	m = &out[1];   // a practice this evening
	m->kind = QWL_UP_PRAC; m->when = now + 2 * 3600 + 14 * 60; strlcpy(m->mode, "4on4", 16); strlcpy(m->region, "eu", 8); m->bestof = 3;
	Sc_MockSide(&m->side[0], "KOFF", "koff", 12, 0); Sc_MockSide(&m->side[1], "Suddendeath", "sd", 3, 0);
	m = &out[2];   // a semifinal tomorrow
	m->kind = QWL_UP_OFFICIAL; m->when = now + 26 * 3600; strlcpy(m->mode, "4on4", 16); strlcpy(m->region, "eu", 8);
	strlcpy(m->event, "QWLEAGUE SEASON 2", 64); strlcpy(m->stage, "PLAYOFFS - SEMIFINAL", 48); strlcpy(m->casters, "Reppie, bps", 64);
	Sc_MockSide(&m->side[0], "Slackers", "sr", 4, 3); Sc_MockSide(&m->side[1], "Ving", "ving", 11, 6);
	m = &out[3];   // a duel later in the week
	m->kind = QWL_UP_OFFICIAL; m->when = now + 3 * 86400 + 5 * 3600; strlcpy(m->mode, "1on1", 16); strlcpy(m->region, "eu", 8);
	strlcpy(m->event, "DUEL MASTERS WEEKLY", 64); strlcpy(m->stage, "PLAYOFFS - ROUND 2", 48);
	Sc_MockSide(&m->side[0], "Milton", "", -1, 4); Sc_MockSide(&m->side[1], "ParadokS", "", -1, 5);
	m = &out[4];   // played earlier today
	m->kind = QWL_UP_PRAC; m->status = QWL_UP_PLAYED; m->when = now - 3 * 3600; strlcpy(m->mode, "2on2", 16); strlcpy(m->region, "eu", 8); m->bestof = 3;
	Sc_MockSide(&m->side[0], "Gubbgrottan", "gg", 2, 0); Sc_MockSide(&m->side[1], "Zero Day", "0day", 0, 0);
	return 5;
}

// ---------------------------------------------------------------------------
// the page

static float Sc_ChipsW(void)
{
	qwl_text_t t = TLabel(WP(11.5f), 0);
	float w = 0;
	int i;
	t.track = 0.2f;
	for (i = 0; i < 3; i++) w += UI_TextWidth(t, sc_kinds[i]) + WP(34) * (32.0f / 34.0f) + (i ? WP(34) * (6.0f / 34.0f) : 0);
	return w;
}

// "TODAY", "TOMORROW", else the weekday.
static const char *Sc_DayLabel(double when)
{
	time_t now = time(NULL), tom = now + 86400;
	char today[16], tomorrow[16];
	strftime(today, sizeof(today), "%Y%m%d", localtime(&now));
	strftime(tomorrow, sizeof(tomorrow), "%Y%m%d", localtime(&tom));
	if (!strcmp(FmtDate(when, "%Y%m%d"), today)) return "TODAY";
	if (!strcmp(FmtDate(when, "%Y%m%d"), tomorrow)) return "TOMORROW";
	return FmtDate(when, "%A");
}

// The schedule as the page shows it: what came back, the examples on top
// when they're on, soonest first. Returns how many (and the API's state).
static int Sc_Assemble(qwl_upcoming_t *out)
{
	static qwl_upcoming_t snap;
	int n = 0, k, j;
	qwl_up_t tmp;
	QWL_API_Upcoming(&snap);
	*out = snap;
	if (sc_mock && snap.state == QWL_LADDER_READY) {
		n = Sc_Mock(out->items, QWL_UP_MAX);
		memcpy(out->items + n, snap.items, (QWL_UP_MAX - n) * sizeof(snap.items[0]));
		out->count = min(QWL_UP_MAX, snap.count + n);
	}
	for (k = 1; k < out->count; k++) {
		tmp = out->items[k];
		for (j = k; j > 0 && out->items[j - 1].when > tmp.when; j--) out->items[j] = out->items[j - 1];
		out->items[j] = tmp;
	}
	return out->count;
}

// The games still to come or on now (for HOME's column), soonest first.
int Up_Ahead(qwl_up_t *out, int cap)
{
	static qwl_upcoming_t all;
	int i, n = 0;
	Sc_Assemble(&all);
	for (i = 0; i < all.count && n < cap; i++) {
		const qwl_up_t *m = &all.items[i];
		if (m->status == QWL_UP_LIVE || (m->status == QWL_UP_AHEAD && m->when > (double)time(NULL) - 60)) out[n++] = *m;
	}
	return n;
}

static void Draw_Schedule(float dt)
{
	static qwl_upcoming_t shown;
	qwl_upcoming_t *U = &shown;
	float w = WP(PROF_W), x0 = (CW - w) / 2, y0, y, e, old;
	int i, hero = -1, slot = 0;
	char day[16] = "";

	Sc_Assemble(U);
	UI_ScrollStep(&sc_scroll, dt);
	y0 = BAR_H + WP(30) - sc_scroll.pos;

	// header, and the kinds on its right
	e = HeaderIn(0, 0, 0.6f); old = PushAlpha(e);
	{
		qwl_text_t k = TLabel(WP(9), COL_ACCENT), t = THead(WP(40), COL_WHITE);
		k.track = 0.45f;
		UI_TextAt(x0, y0 + WP(8), k, "COMING UP");
		UI_TextAt(x0, y0 + WP(26) + WP(10) * (1 - e), t, "SCHEDULED GAMES");
		UI_TextAt(x0, y0 + WP(78), TBody(WP(13), COL_FG_DIM), "Every tournament game and clan practice ahead, soonest first.");
		UI_Chips(x0 + w - Sc_ChipsW(), y0 + WP(40), WP(34), WP(11.5f), sc_kinds, 3, sc_kind, HIT_SC_KIND0, 0, &sc_kind_glide, dt);
	}
	PopAlpha(old);
	y = y0 + WP(120);

	if (U->state != QWL_LADDER_READY && !U->count) {
		qwl_text_t t = TLabel(WP(11), U->state == QWL_LADDER_FAILED ? COL_LOSS : COL_FG_DIM);
		t.track = 0.3f;
		UI_TextBox(Rect(x0, y + WP(60), w, 0), t, HA_CENTER, VA_TOP, U->state == QWL_LADDER_FAILED ? va("SCHEDULE UNAVAILABLE  -  %s", U->error) : "LOADING THE SCHEDULE...");
		sc_scroll.max = 0;
		return;
	}

	// the next game ahead (or on now): the banner
	// (on now first; else the soonest still ahead — a game the server still
	// calls upcoming though its kickoff is long gone stays in the list)
	for (i = 0; i < U->count && hero < 0; i++) if (Sc_Shown(&U->items[i]) && U->items[i].status == QWL_UP_LIVE) hero = i;
	for (i = 0; i < U->count && hero < 0; i++)
		if (Sc_Shown(&U->items[i]) && U->items[i].status == QWL_UP_AHEAD && U->items[i].when > (double)time(NULL) - 60) hero = i;
	if (hero >= 0) {
		Sc_Hero(Rect(x0, y, w, SC_HERO_H), &U->items[hero], HeaderIn(1, 0, 0.7f));
		y += SC_HERO_H + WP(30);
	}
	else {
		qwl_text_t h = THead(WP(24), COL_FG_2);
		UI_TextBox(Rect(x0, y + WP(40), w, 0), h, HA_CENTER, VA_TOP, "NOTHING ON THE SCHEDULE");
		UI_TextBox(Rect(x0, y + WP(40) + UI_CapHeight(h) + WP(14), w, 0), TBody(WP(12.5f), COL_FG_DIM), HA_CENTER, VA_TOP,
		           "Tournament games and clan practices land here as they're booked.");
		y += WP(140);
	}

	// the rest, day by day
	for (i = 0; i < U->count; i++) {
		const qwl_up_t *m = &U->items[i];
		float ce;
		if (!Sc_Shown(m) || i == hero) continue;
		ce = Stagger(ViewClock(sc_t0), min(slot, 10) + 2, 0.05f, 0.55f);
		if (strcmp(day, FmtDate(m->when, "%Y%m%d"))) {
			qwl_text_t dl = THead(WP(24), COL_WHITE), dd = TLabel(WP(9.5f), COL_FG_DIM);
			const char *label = Sc_DayLabel(m->when);
			float tx;
			if (day[0]) y += WP(14);   // a breath before each new day
			strlcpy(day, FmtDate(m->when, "%Y%m%d"), sizeof(day));
			dl.track = 0.06f; dd.track = 0.25f;
			if (strcmp(label, "TODAY")) dl.color = COL_FG;
			old = PushAlpha(ce);
			tx = x0 + UI_TextAt(x0, y, dl, label) + WP(16);
			tx += UI_TextAt(tx, y + UI_CapHeight(dl) - UI_CapHeight(dd), dd, FmtDate(m->when, "%B %d")) + WP(20);
			UI_Pic(Rect(tx, y + UI_CapHeight(dl) / 2, x0 + w - tx, 1), "line-fade", 0.45f);
			PopAlpha(old);
			y += UI_CapHeight(dl) + WP(18);
		}
		if (y + SC_ROW_H > BAR_H && y < CH) {
			old = PushAlpha(ce);
			Sc_Row(Rect(x0, y + WP(10) * (1 - ce), w, SC_ROW_H), m, slot);
			PopAlpha(old);
		}
		slot++;
		y += SC_ROW_H + WP(10);
	}
	sc_scroll.max = max(0.0f, y + sc_scroll.pos + WP(20) - PAGE_BOTTOM);
	Draw_ScrollShade(&sc_scroll, 0, CW);
}

static void Schedule_Enter(void)
{
	sc_t0 = curtime;
	UI_ScrollReset(&sc_scroll);
}

static qbool Schedule_Click(int id)
{
	if (id >= HIT_SC_KIND0 && id <= HIT_SC_KIND2) {
		if (sc_kind != id - HIT_SC_KIND0) {
			sc_kind = id - HIT_SC_KIND0;
			sc_t0 = curtime;
			UI_ScrollReset(&sc_scroll);
			S_LocalSound("misc/menu1.wav");
		}
	}
	else if (id == HIT_SC_HERO || (id >= HIT_SC_ROW0 && id <= HIT_SC_ROW_LAST)) { /* the cards say; they don't open anything yet */ }
	else return false;
	return true;
}

static qbool Schedule_Key(int key, wchar unichar)
{
	if (key == K_LEFTARROW || key == K_RIGHTARROW) {
		sc_kind = (sc_kind + (key == K_RIGHTARROW ? 1 : 2)) % 3;
		sc_t0 = curtime;
		UI_ScrollReset(&sc_scroll);
		return true;
	}
	return false;
}

static void Schedule_Prefetch(void)
{
	static qwl_upcoming_t u;
	QWL_API_Upcoming(&u);
}

// qwl_mock_schedule [0|1]: example games atop the schedule
static qbool Schedule_Command(const char *name)
{
	if (strcmp(name, "qwl_mock_schedule")) return false;
	sc_mock = Cmd_Argc() > 1 ? atoi(Cmd_Argv(1)) != 0 : !sc_mock;
	return true;
}

static void Schedule_Persist(qwl_persist_t *p)
{
	PERSIST(p, sc_kind);
	PERSIST(p, sc_mock);
}

const qwl_page_t page_schedule = { .draw = Draw_Schedule, .enter = Schedule_Enter, .click = Schedule_Click, .key = Schedule_Key,
                                   .scroll = &sc_scroll, .prefetch = Schedule_Prefetch, .command = Schedule_Command,
                                   .persist = Schedule_Persist };

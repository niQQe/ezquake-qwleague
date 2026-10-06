/*
QWLeague screen — SCHEDULED GAMES: every clan practice and tournament game
ahead (the web's /schedule). The game on now (else the next) is the
banner: no box, the two sides facing off over the page, each lit in its
colour from behind, the score or the clock big between them. Under it the
week, a day at a time, and the day's games as rows after the Overwatch
League's schedule: the kind's strip, when and its state, the sides over
the score or the kickoff, a cell to watch it from. Filtered by kind.
qwl_mock_schedule puts examples in (the dev client shows them from the
start).
*/

#include "qwl_menu.h"

#define SC_DAYS 8   // today, the six days after it, then LATER

enum {
	HIT_SC_ROW0 = QWL_HITS_SCHEDULE, HIT_SC_ROW_LAST = HIT_SC_ROW0 + QWL_UP_MAX - 1,
	HIT_SC_HERO, HIT_SC_KIND0, HIT_SC_KIND2 = HIT_SC_KIND0 + 2,
	HIT_SC_DAY0, HIT_SC_DAY_LAST = HIT_SC_DAY0 + SC_DAYS - 1, HIT_SC_WATCH, HIT_SC_TWITCH,
	HIT_SC_RWATCH0, HIT_SC_RWATCH_LAST = HIT_SC_RWATCH0 + QWL_UP_MAX - 1,
	HIT_SC_RTWITCH0, HIT_SC_RTWITCH_LAST = HIT_SC_RTWITCH0 + QWL_UP_MAX - 1
};

static const char *sc_kinds[3] = { "ALL", "TOURNAMENTS", "PRACTICE" };
static const unsigned sc_side_bright[2] = { 0xff5a5a, 0x6f6fff };   // the sides when no kit says otherwise
static const int      sc_side_kit[2]    = { 4, 13 };                // ...and their banners: red, blue

static int          sc_kind;
static int          sc_day;                      // the day picked on the strip (0 today .. SC_DAYS - 1 later)
static qbool        sc_picked;                   // picked by hand; until then the first day with games
static qwl_scroll_t sc_scroll;
static qwl_glide_t  sc_kind_glide, sc_day_glide;
static double       sc_t0 = -10;
#ifdef QWL_HOT
static qbool        sc_mock = true;              // qwl_mock_schedule: example games in (the dev client shows them)
#else
static qbool        sc_mock;                     // qwl_mock_schedule: example games in (dev)
#endif

#define SC_HERO_H  WP(272)
#define SC_WEEK_H  WP(90)
#define SC_ROW_H   WP(92)
#define SC_STRIP_W WP(14)                        // a row's kind strip down its left
#define SC_CELL_W  WP(190)                       // ...and the cell at its end (watch it, who's casting it)
#define SC_MID_W   WP(250)                       // ...and the gap between its two banners (the score, its stage)
#define SC_SLANT   (96.0f / 256.0f)              // a tab's slanted ends: across per down (slant-cap)

// ---------------------------------------------------------------------------
// the sides

static qbool Sc_Kits(const qwl_up_t *m)
{
	return m->side[0].topcolor >= 0 && m->side[1].topcolor >= 0 && m->side[0].topcolor != m->side[1].topcolor;
}

color_t Up_Bright(const qwl_up_t *m, int s)
{
	if (Sc_Kits(m)) return QwLight(m->side[s].topcolor, 255);
	return QWL_RGB(sc_side_bright[s], 255);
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

// A side's banner: a clan's in its kit, its tag across it; a player's in the
// side's colour, their initial.
static void Sc_Banner(qwl_rect_t c, const qwl_up_t *m, int s, float glow)
{
	const qwl_up_side_t *d = &m->side[s];
	char ini[2] = { d->name[0] ? (char)toupper((unsigned char)d->name[0]) : '?', 0 };
	int top = Sc_Kits(m) ? d->topcolor : sc_side_kit[s];
	Draw_Banner(c, d->name[0] ? d->name : "TBD", d->tag[0] ? d->tag : ini, top, Sc_Kits(m) && d->bottomcolor >= 0 ? d->bottomcolor : top, glow);
}

// A tab rising from a bottom edge at y, centred on cx: a plate narrowing up
// both its slanted ends ('/""\'), in `c`, its label in `lc`.
static void Sc_Tag(float cx, float y, const char *label, color_t c, color_t lc)
{
	qwl_text_t t = TLabel(WP(8), lc);
	float h = WP(18), cw = h * SC_SLANT, w;
	t.track = 0.25f;
	w = UI_TextWidth(t, label) + 2 * cw + WP(18);
	UI_PicTint(Rect(cx - w / 2, y - h, cw, h), "slant-cap-r", c, 1.0f);
	UI_PicTint(Rect(cx - w / 2 + cw, y - h, w - 2 * cw, h), "solid-white", c, 1.0f);
	UI_PicTint(Rect(cx + w / 2 - cw, y - h, cw, h), "slant-cap-v", c, 1.0f);
	UI_TextBox(Rect(cx - w / 2, y - h, w, h), t, HA_CENTER, VA_MIDDLE, label);
}

// What a game is: a tournament's name (and division) or the mode's practice;
// then its stage or format.
static const char *Sc_What(const qwl_up_t *m)
{
	if (m->kind == QWL_UP_PRAC) return va("%s PRACTICE", UI_Upper(m->mode[0] ? m->mode : "4on4"));
	return va("%s%s%s", m->event[0] ? m->event : "TOURNAMENT", m->division[0] ? "  -  " : "", UI_Upper(m->division));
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

// A game's place on the strip: days from today (anything before today is
// today's — played or overdue), the far ones LATER.
static int Sc_DayOf(double when)
{
	time_t now = time(NULL), w = (time_t)when;
	struct tm a = *localtime(&now), b = *localtime(&w);
	a.tm_hour = b.tm_hour = 12;   // noon to noon: a daylight-saving hour can't tip it
	a.tm_min = b.tm_min = a.tm_sec = b.tm_sec = 0;
	a.tm_isdst = b.tm_isdst = -1;
	return bound(0, (int)floor(difftime(mktime(&b), mktime(&a)) / 86400 + 0.5), SC_DAYS - 1);
}

// Noon on the day `i` days from today.
static time_t Sc_DayNoon(int i)
{
	time_t now = time(NULL);
	struct tm a = *localtime(&now);
	a.tm_mday += i; a.tm_hour = 12; a.tm_min = a.tm_sec = 0; a.tm_isdst = -1;
	return mktime(&a);
}

// ---------------------------------------------------------------------------
// the next game, as a banner

// The game on ACTIVE GAMES a live one here is (its clans, or its two
// players, either way round); *swap when its sides run the other way.
static const qwl_live_t *Sc_LiveOf(const qwl_up_t *m, qbool *swap)
{
	const qwl_lives_t *L = Live_Games();
	int i, t;
	for (i = 0; i < L->count; i++) {
		const qwl_live_t *g = &L->items[i];
		char nm[2][40] = { "", "" };
		if (g->clans) for (t = 0; t < 2; t++) strlcpy(nm[t], QwPlain(g->clan[t].name), sizeof(nm[t]));
		else for (t = 0; t < g->player_count; t++) if (g->players[t].team == 1 || g->players[t].team == 2) strlcpy(nm[g->players[t].team - 1], g->players[t].username, sizeof(nm[0]));
		if (!nm[0][0] || !nm[1][0]) continue;
		for (t = 0; t < 2; t++)
			if (!strcasecmp(nm[t], m->side[0].name) && !strcasecmp(nm[1 - t], m->side[1].name)) { *swap = t == 1; return g; }
	}
	return NULL;
}

static char sc_watch[96];   // the banner's stream (what qtvplay takes), "" = none
static char sc_twitch[48];  // ...its caster's Twitch channel, "" = none
static int  sc_hero_day;    // the banner's game's day on the strip

// A banner's button: a pill in `c` (lighter under the pointer, a glow
// behind), its icon and label in white.
static void Sc_Pill(qwl_rect_t b, int id, color_t c, const char *icon, const char *label)
{
	qwl_text_t t = TLabel(WP(10.5f), COL_WHITE);
	float k = UI_HoverK(id);
	t.track = 0.3f;
	UI_PicTint(Rect(b.x - WP(30), b.y - WP(24), b.w + WP(60), b.h + WP(48)), "glow-white", c, 0.15f + 0.2f * k);
	UI_NineSliceTint(b, b.h / 2, "rr-white", c, 0.85f + 0.15f * k);
	UI_NineSliceTint(b, b.h / 2, "rr-white", COL_WHITE, 0.12f * k);
	UI_PicTint(Rect(b.x + WP(24), b.y + b.h / 2 - WP(6), WP(12), WP(12)), icon, COL_WHITE, 1.0f);
	UI_TextBox(Rect(b.x + WP(44), b.y, b.w, b.h), t, HA_LEFT, VA_MIDDLE, label);
	UI_Region(id, b);
}

// The banner's middle line: the score of a game on now (the leader white),
// else the clock — how long it's been going, or the countdown to it.
static void Sc_HeroClock(float cx, float cy, const qwl_up_t *m, const qwl_live_t *g, qbool swap)
{
	qwl_text_t big = TS(F_DISPLAY, WP(84), 0.02f, COL_WHITE);
	if (g) {
		int a = g->score[swap ? 1 : 0], b = g->score[swap ? 0 : 1];
		qwl_text_t col = TS(F_DISPLAY, WP(56), 0, COL_FG_FAINT);
		float y = cy - UI_CapHeight(big) / 2;
		big.color = a >= b ? COL_WHITE : COL_FG_2;
		UI_TextBox(Rect(cx - WP(300), y, WP(300) - WP(36), 0), big, HA_RIGHT, VA_TOP, va("%d", a));
		big.color = b >= a ? COL_WHITE : COL_FG_2;
		UI_TextBox(Rect(cx + WP(36), y, WP(300), 0), big, HA_LEFT, VA_TOP, va("%d", b));
		UI_TextBox(Rect(cx - WP(30), cy - UI_CapHeight(col) / 2 - WP(4), WP(60), 0), col, HA_CENTER, VA_TOP, ":");
		return;
	}
	{
		int left = (int)(m->when - (double)time(NULL)), t = abs(left);
		const char *clock = m->status == QWL_UP_LIVE || left < 0 ? va("%d:%02d", t / 60, t % 60)
		                  : left < 86400 ? va("%02d:%02d:%02d", t / 3600, (t % 3600) / 60, t % 60) : va("%dD %02dH", t / 86400, (t % 86400) / 3600);
		UI_TextBox(Rect(cx - WP(300), cy - UI_CapHeight(big) / 2, WP(600), 0), big, HA_CENTER, VA_TOP, clock);
	}
}

// The game on now (else the next), as the page's banner: no box — the two
// sides facing off over the page, each lit in its colour from behind and
// fading out into it, the score or the clock big between them; what it is
// above, what's happening (and WATCH LIVE) under.
static void Sc_Hero(qwl_rect_t r, const qwl_up_t *m, float e)
{
	qbool live = m->status == QWL_UP_LIVE, tourn = m->kind != QWL_UP_PRAC, swap = false;
	const qwl_live_t *g = live ? Sc_LiveOf(m, &swap) : NULL;
	float cx = r.x + r.w / 2, cy, pulse = 0.5f + 0.5f * (float)sin(curtime * 4);
	int s;
	r = ROffset(r, 0, WP(12) * (1 - e));
	cy = r.y + WP(122);   // the line the sides and the score sit on
	UI_Region(HIT_SC_HERO, r);
	sc_watch[0] = '\0';
	strlcpy(sc_twitch, m->twitch, sizeof(sc_twitch));

	// the light: each side's colour welling up behind its banner; a hairline under it all
	for (s = 0; s < 2; s++) {
		float gx = s == 0 ? r.x + r.w * 0.24f : r.x + r.w * 0.76f;
		UI_PicTint(Rect(gx - WP(440), cy - WP(240), WP(880), WP(480)), "glow-white", Up_Bright(m, s), 0.22f);
	}
	if (live) UI_PicTint(Rect(cx - WP(240), r.y - WP(70), WP(480), WP(240)), "glow-white", COL_ACCENT, 0.1f + 0.06f * pulse);
	UI_Pic(Rect(r.x, r.y + r.h - 1, r.w, 1), "line-fade", 0.5f);

	// the sides: the banner big, the name out from it, the seed under
	for (s = 0; s < 2; s++) {
		const qwl_up_side_t *d = &m->side[s];
		const char *name = d->name[0] ? d->name : "TBD";
		qwl_text_t nt = THead(WP(40), COL_WHITE), sd = TLabel(WP(9), COL_FG_DIM);
		float bh = WP(132), bw = bh * QWL_BANNER_ASPECT, bx = s == 0 ? cx - WP(200) - bw : cx + WP(200);
		float room = r.w / 2 - WP(200) - bw - WP(70), nw, ny;
		nt.track = 0.03f; sd.track = 0.3f;
		nw = min(UI_TextWidth(nt, name), room);
		ny = cy - UI_CapHeight(nt) / 2 - (d->seed ? WP(8) : 0);
		Sc_Banner(Rect(bx, cy - bh / 2, bw, bh), m, s, 0.25f);
		UI_TextFit(s == 0 ? bx - WP(34) - nw : bx + bw + WP(34), ny, nt, room, name);
		if (d->seed) UI_TextBox(Rect(s == 0 ? bx - WP(34) - WP(200) : bx + bw + WP(34), ny + UI_CapHeight(nt) + WP(12), WP(200), 0), sd,
		                        s == 0 ? HA_RIGHT : HA_LEFT, VA_TOP, va("SEED %d", d->seed));
	}

	// above: LIVE breathing (else NEXT UP), what it is and its stage
	{
		qwl_text_t kk = TLabel(WP(11), live ? COL_ACCENT_HOT : COL_FG_2), ev = TLabel(WP(9.5f), tourn ? COL_GOLD : COL_FG_DIM);
		const char *det = Sc_Detail(m), *lab = live ? "LIVE" : "NEXT UP";
		kk.track = 0.5f; ev.track = 0.3f;
		if (live) UI_Circle(cx - UI_TextWidth(kk, lab) / 2 - WP(14), r.y + WP(20) + UI_CapHeight(kk) / 2, WP(4.5f), QWL_RGB(QWL_HEX_ACCENT, (int)(130 + 125 * pulse)));
		UI_TextBox(Rect(cx - WP(200), r.y + WP(20), WP(400), 0), kk, HA_CENTER, VA_TOP, lab);
		UI_TextBox(Rect(cx - WP(240), r.y + WP(42), WP(480), 0), ev, HA_CENTER, VA_TOP, det[0] ? va("%s  -  %s", Sc_What(m), det) : Sc_What(m));
	}

	Sc_HeroClock(cx, cy, m, g, swap);

	// under: the maps and what's being played, WATCH LIVE — else when, and who's casting
	{
		qwl_text_t sub = TLabel(WP(10), COL_FG);
		float y = cy + WP(50);
		sub.track = 0.28f;
		if (g) {
			int n = max(g->bestof, g->map_count), i;
			float pw = WP(28), pg = WP(6), px = cx - (n * pw + (n - 1) * pg) / 2;
			for (i = 0; i < n && i < QWL_FEED_MAPS; i++) {
				qwl_rect_t pip = Rect(px + i * (pw + pg), y, pw, WP(4));
				int win = g->map_winner[i];
				if (win && swap) win = 3 - win;
				if (win) UI_NineSliceTint(pip, WP(2), "rr-white", Up_Bright(m, win - 1), 1.0f);
				else if (i == g->map_index) UI_NineSliceTint(pip, WP(2), "rr-white", COL_ACCENT_HOT, 0.45f + 0.55f * pulse);
				else UI_NineSliceTint(pip, WP(2), "rr-white", COL_WHITE, 0.14f);
			}
			UI_TextBox(Rect(cx - WP(240), y + WP(16), WP(480), 0), sub, HA_CENTER, VA_TOP,
			           va("MAP %d  -  %s%s%s", g->map_index + 1, UI_Upper(g->map[0] ? g->map : "?"), g->status[0] ? "  -  " : "", UI_Upper(g->status)));
			strlcpy(sc_watch, g->qtv, sizeof(sc_watch));
		}
		else {
			sub.color = COL_FG_DIM;
			UI_TextBox(Rect(cx - WP(260), y + WP(8), WP(520), 0), sub, HA_CENTER, VA_TOP,
			           live ? "IN PROGRESS" : m->casters[0] ? va("%s  -  CAST BY %s", UI_Upper(FmtDate(m->when, "%a %b %d  %H:%M")), UI_Upper(m->casters))
			                                                : UI_Upper(FmtDate(m->when, "%A %B %d  %H:%M")));
		}
		// the buttons, side by side: WATCH LIVE (its stream, in here), the
		// caster's Twitch (in the browser)
		{
			qwl_text_t wt = TLabel(WP(10.5f), COL_WHITE);
			const char *tl = UI_Upper(m->twitch_by);
			float bh = WP(36), gap = WP(12), ww, tw, x;
			wt.track = 0.3f;
			ww = sc_watch[0] ? UI_TextWidth(wt, "WATCH LIVE") + WP(64) : 0;
			tw = m->twitch[0] ? UI_TextWidth(wt, tl) + WP(64) : 0;
			x = cx - (ww + tw + (ww > 0 && tw > 0 ? gap : 0)) / 2;
			if (ww > 0) {
				Sc_Pill(Rect(x, y + WP(44), ww, bh), HIT_SC_WATCH, COL_ACCENT, "icon-play", "WATCH LIVE");
				x += ww + gap;
			}
			if (tw > 0) Sc_Pill(Rect(x, y + WP(44), tw, bh), HIT_SC_TWITCH, COL_TWITCH, "icon-twitch", tl);
		}
	}
}

// ---------------------------------------------------------------------------
// the week: a tile a day — its name, its date big, how many games; the day
// picked a lit accent tile standing out of the row

static void Sc_Week(qwl_rect_t bar, const int *n, const qbool *gold, const qbool *live, float dt)
{
	float gap = WP(8), tw = (bar.w - gap * (SC_DAYS - 1)) / SC_DAYS, pulse = 0.5f + 0.5f * (float)sin(curtime * 4);
	qwl_rect_t g;
	int i;
	UI_Glide(&sc_day_glide, bar.x + sc_day * (tw + gap), tw, dt, 16.0f);
	for (i = 0; i < SC_DAYS; i++) {
		qwl_rect_t t = Rect(bar.x + i * (tw + gap), bar.y, tw, bar.h);
		float k = UI_HoverK(HIT_SC_DAY0 + i);
		UI_Drop(t, WP(12), 0.5f);
		UI_NineSlice(t, WP(10), "rr-surface-2", 1.0f);
		UI_NineSlice(t, WP(10), "rr-surface-row-hot", 0.7f * k);
		UI_Fill(Rect(t.x + WP(10), t.y, t.w - WP(20), 1), QWL_RGB(0xffffff, 26 + (int)(30 * k)));   // the lit top edge
		UI_NineSlice(t, WP(10), "rim-border", 0.7f);
		if (gold[i]) UI_Fill(Rect(t.x + WP(16), t.y + t.h - 2, t.w - WP(32), 2), QWL_RGB(QWL_HEX_WARN, 200));
		UI_Region(HIT_SC_DAY0 + i, t);
	}
	// the day picked: an accent tile standing out above and below the row, gliding to the next one picked
	g = Rect(sc_day_glide.x - WP(4), bar.y - WP(8), sc_day_glide.w + WP(8), bar.h + WP(16));
	UI_PicTint(Rect(g.x - g.w * 0.5f, g.y - g.h * 0.6f, g.w * 2, g.h * 2.2f), "glow-white", COL_ACCENT, 0.3f);
	UI_Drop(g, WP(16), 0.7f);
	UI_NineSlice(g, WP(12), "rr-accent", 1.0f);
	UI_NineSlice(g, WP(12), "rim-accent-light", 0.8f);
	UI_Fill(Rect(g.x + WP(12), g.y, g.w - WP(24), 2), QWL_RGB(0xffffff, 120));
	for (i = 0; i < SC_DAYS; i++) {
		qwl_rect_t t = Rect(bar.x + i * (tw + gap), bar.y, tw, bar.h);
		qbool sel = i == sc_day, hot = UI_Hover() == HIT_SC_DAY0 + i;
		time_t d = Sc_DayNoon(i);
		qwl_text_t lb = TLabel(WP(10.5f), sel ? COL_WHITE : i == 0 ? COL_ACCENT_HOT : n[i] ? COL_FG_2 : COL_FG_FAINT);
		qwl_text_t dn = THead(WP(38), sel || hot ? COL_WHITE : n[i] ? COL_FG : COL_FG_FAINT);
		qwl_text_t ct = TLabel(WP(9), sel ? COL_WHITE : live[i] ? UI_LivePulse() : gold[i] ? COL_GOLD : COL_FG_DIM);
		char wd[8], dd[8];
		strftime(wd, sizeof(wd), "%a", localtime(&d));
		strftime(dd, sizeof(dd), "%d", localtime(&d));
		lb.track = 0.32f; dn.track = 0.02f; ct.track = 0.28f;
		if (sel) ct.color = QWL_RGB(0xffffff, live[i] ? (int)(160 + 95 * pulse) : 220);
		UI_TextBox(Rect(t.x, t.y + WP(12), t.w, 0), lb, HA_CENTER, VA_TOP, i == 0 ? "TODAY" : i == SC_DAYS - 1 ? "LATER" : UI_Upper(wd));
		UI_TextBox(Rect(t.x, t.y + WP(28), t.w, 0), dn, HA_CENTER, VA_TOP, va(i == SC_DAYS - 1 ? "%d+" : "%d", atoi(dd)));
		UI_TextBox(Rect(t.x, t.y + t.h - WP(19), t.w, 0), ct, HA_CENTER, VA_TOP,
		           !n[i] ? "-" : live[i] ? "LIVE NOW" : n[i] == 1 ? "1 GAME" : va("%d GAMES", n[i]));
	}
}

// ---------------------------------------------------------------------------
// a game, as a row (after the Overwatch League's schedule)

static char sc_row_qtv[QWL_UP_MAX][96];      // row slot -> its stream (a game on now), "" = none
static char sc_row_twitch[QWL_UP_MAX][48];   // ...its caster's Twitch channel, "" = none

// A button filling `b` of a row's cell: tinted in `c` with a lit edge,
// solid under the pointer; its icon and label (a kicker over it, if any)
// in `hot`, white once lit.
static void Sc_CellButton(qwl_rect_t b, int id, color_t c, color_t hot, const char *icon, const char *kicker, const char *label)
{
	float k = UI_HoverK(id), ic = WP(11), lw, x, ty;
	qwl_text_t t = THead(WP(14), k > 0.5f ? COL_WHITE : hot), kt = TLabel(WP(7), k > 0.5f ? COL_WHITE : COL_FG_DIM);
	t.track = 0.1f; kt.track = 0.32f;
	lw = min(UI_TextWidth(t, label), b.w - WP(28) - ic - WP(8));
	x = b.x + (b.w - (ic + WP(8) + lw)) / 2;
	ty = b.y + b.h / 2 - UI_CapHeight(t) / 2 + (kicker ? WP(7) : 0);
	UI_PicTint(b, "solid-white", c, 0.16f + 0.84f * k);
	UI_PicTint(Rect(b.x, b.y, 2, b.h), "solid-white", c, 1.0f);
	if (kicker) UI_TextBox(Rect(b.x, ty - WP(17), b.w, 0), kt, HA_CENTER, VA_TOP, kicker);
	UI_PicTint(Rect(x, ty + UI_CapHeight(t) / 2 - ic / 2, ic, ic), icon, t.color, 1.0f);
	UI_TextFit(x + ic + WP(8), ty, t, lw, label);
	UI_Region(id, b);
}

// A game: the kind's strip down its left (gold a tournament's), when and its
// state, the two sides facing off over the score (on now) or the kickoff —
// its stage over that, what it is on a tab rising from the foot — and the
// cell at its end: WATCH (its stream, in here) while it's on, its caster's
// Twitch (in the browser) — two buttons sharing the cell when it has both.
static void Sc_Row(qwl_rect_t r, const qwl_up_t *m, int slot)
{
	int id = HIT_SC_ROW0 + slot, wid = HIT_SC_RWATCH0 + slot, tid = HIT_SC_RTWITCH0 + slot, s;
	qbool tourn = m->kind != QWL_UP_PRAC, live = m->status == QWL_UP_LIVE, played = m->status == QWL_UP_PLAYED, swap = false;
	const qwl_live_t *g = live ? Sc_LiveOf(m, &swap) : NULL;
	float k = UI_EaseK(id, UI_Hover() == id || UI_Hover() == wid || UI_Hover() == tid), cx = r.x + SC_STRIP_W + (r.w - SC_STRIP_W - SC_CELL_W) / 2, cy = r.y + r.h / 2;
	float pulse = 0.5f + 0.5f * (float)sin(curtime * 4), o = PushAlpha(played ? 0.6f : 1.0f);
	qwl_rect_t cell = Rect(r.x + r.w - SC_CELL_W, r.y, SC_CELL_W, r.h);
	sc_row_qtv[slot][0] = sc_row_twitch[slot][0] = '\0';
	UI_Region(id, r);

	// the row: flat, its cell a shade darker, the strip
	UI_Drop(r, WP(14), 0.45f);
	UI_Fill(r, COL_SURFACE);
	UI_Fill(r, QWL_RGB(0xffffff, (int)(10 * k)));
	UI_Fill(cell, QWL_RGB(0x000000, 80));
	UI_Fill(Rect(r.x, r.y, SC_STRIP_W, r.h), tourn ? COL_GOLD : COL_ACCENT);

	// when, and its state
	{
		qwl_text_t dt = THead(WP(17), COL_FG_DIM), st = THead(WP(16), COL_ACCENT_HOT);
		const char *state = live ? "LIVE NOW" : played ? "PLAYED" : Up_Until(m->when);
		float x = r.x + SC_STRIP_W + WP(30);
		dt.track = 0.03f; st.track = 0.03f;
		if (live) st.color = QWL_RGB(QWL_HEX_ACCENT_HOT, (int)(150 + 105 * pulse));
		else if (played) st.color = COL_FG_DIM;
		else if (!strcmp(state, "OVERDUE")) st.color = COL_LOSS;
		UI_TextAt(x, cy - UI_CapHeight(dt) - WP(4), dt, FmtDate(m->when, "%a, %b %d"));
		UI_TextAt(x, cy + WP(5), st, state);
	}

	// the sides facing off, a banner each
	for (s = 0; s < 2; s++) {
		const qwl_up_side_t *d = &m->side[s];
		const char *name = d->name[0] ? d->name : "TBD";
		qwl_text_t nt = THead(WP(24), COL_WHITE);
		float bh = r.h * 0.64f, bw = bh * QWL_BANNER_ASPECT, bx = s == 0 ? cx - SC_MID_W / 2 - bw : cx + SC_MID_W / 2, room = WP(260), nw;
		nt.track = 0.03f;
		if (g && g->score[s ^ swap] < g->score[!s ^ swap]) nt.color = COL_FG_2;   // behind on maps
		nw = min(UI_TextWidth(nt, name), room);
		Sc_Banner(Rect(bx, cy - bh / 2, bw, bh), m, s, 0.12f * k);
		UI_TextFit(s == 0 ? bx - WP(20) - nw : bx + bw + WP(20), cy - UI_CapHeight(nt) / 2, nt, room, name);
	}

	// between them: the score, else the kickoff; the stage over it, what it is under
	{
		qwl_text_t big = THead(WP(34), played ? COL_FG_DIM : COL_WHITE), up = TLabel(WP(8.5f), COL_FG);
		const char *det = Sc_Detail(m);
		up.track = 0.25f; big.track = 0.04f;
		if (g) {
			int a = g->score[swap ? 1 : 0], b = g->score[swap ? 0 : 1];
			qwl_text_t dash = THead(WP(30), COL_FG_DIM);
			float y = cy - UI_CapHeight(big) / 2;
			big.color = a >= b ? COL_WHITE : COL_FG_2;
			UI_TextBox(Rect(cx - WP(100), y, WP(100) - WP(14), 0), big, HA_RIGHT, VA_TOP, va("%d", a));
			big.color = b >= a ? COL_WHITE : COL_FG_2;
			UI_TextBox(Rect(cx + WP(14), y, WP(100), 0), big, HA_LEFT, VA_TOP, va("%d", b));
			UI_TextBox(Rect(cx - WP(10), cy - UI_CapHeight(dash) / 2, WP(20), 0), dash, HA_CENTER, VA_TOP, "-");
		}
		else UI_TextBox(Rect(cx - WP(70), cy - UI_CapHeight(big) / 2, WP(140), 0), big, HA_CENTER, VA_TOP, FmtDate(m->when, "%H:%M"));
		if (det[0]) {   // fitted between the banners
			float dw = min(UI_TextWidth(up, det), SC_MID_W - WP(16));
			UI_TextFit(cx - dw / 2, r.y + WP(10), up, SC_MID_W - WP(16), det);
		}
		Sc_Tag(cx, r.y + r.h, UI_Upper(Sc_What(m)), COL_BG, tourn ? COL_GOLD : COL_FG_2);
	}

	// its cell: WATCH while it's on, the caster's Twitch — each a button
	// filling its share of the cell; a caster with no channel, named
	{
		qbool watch = g && g->qtv[0], tw = m->twitch[0] != 0;
		qwl_rect_t top = cell, bottom = cell;
		if (watch && tw) {
			top.h = cell.h / 2;
			bottom = Rect(cell.x, cell.y + top.h + 1, cell.w, cell.h - top.h - 1);
		}
		if (watch) {
			Sc_CellButton(top, wid, COL_ACCENT, COL_ACCENT_HOT, "icon-play", NULL, "WATCH");
			strlcpy(sc_row_qtv[slot], g->qtv, sizeof(sc_row_qtv[slot]));
		}
		if (tw) {
			Sc_CellButton(watch ? bottom : cell, tid, COL_TWITCH, COL_TWITCH_HOT, "icon-twitch", watch ? NULL : "CAST BY", UI_Upper(m->twitch_by));
			strlcpy(sc_row_twitch[slot], m->twitch, sizeof(sc_row_twitch[slot]));
		}
		else if (m->casters[0] && !watch) {
			qwl_text_t ck = TLabel(WP(7.5f), COL_FG_DIM), cn = THead(WP(12), COL_FG);
			float nw = min(UI_TextWidth(cn, m->casters), cell.w - WP(28));
			ck.track = 0.32f; cn.track = 0.04f;
			UI_TextBox(Rect(cell.x, cy - WP(16), cell.w, 0), ck, HA_CENTER, VA_TOP, "CAST BY");
			UI_TextFit(cell.x + (cell.w - nw) / 2, cy + WP(3), cn, cell.w - WP(28), m->casters);
		}
	}
	PopAlpha(o);
}

// ---------------------------------------------------------------------------
// examples (qwl_mock_schedule): every kind and state at once, after the web's mock

static void Sc_MockSide(qwl_up_side_t *s, const char *name, const char *tag, int top, int bottom, int seed)
{
	strlcpy(s->name, name, sizeof(s->name));
	strlcpy(s->tag, tag, sizeof(s->tag));
	s->topcolor = top;
	s->bottomcolor = bottom;
	s->seed = seed;
}

#define SC_MOCK_N 8

// An example's clans wear their real kits where the directory has them
// (dev only, and only as often as the examples are rebuilt).
static void Sc_MockKits(qwl_up_t *out, int n)
{
	static qwl_clans_t dir[2];   // 4on4, 2on2
	int i, s, j;
	QWL_API_Clans("4on4", &dir[0]);
	QWL_API_Clans("2on2", &dir[1]);
	for (i = 0; i < n; i++) {
		const qwl_clans_t *D = &dir[!strcasecmp(out[i].mode, "2on2")];
		for (s = 0; s < 2; s++) {
			qwl_up_side_t *d = &out[i].side[s];
			if (!d->tag[0]) continue;   // a player
			for (j = 0; j < D->count; j++)
				if (!strcasecmp(QwPlain(D->clans[j].name), d->name)) { d->topcolor = D->clans[j].topcolor; d->bottomcolor = D->clans[j].bottomcolor; break; }
		}
	}
}

static int Sc_Mock(qwl_up_t *out, int cap)
{
	double now = (double)time(NULL);
	qwl_up_t *m;
	if (cap < SC_MOCK_N) return 0;
	memset(out, 0, SC_MOCK_N * sizeof(*out));
	m = &out[0];   // on now
	m->kind = QWL_UP_OFFICIAL; m->status = QWL_UP_LIVE; m->when = now - 1200; strlcpy(m->mode, "4on4", 16); strlcpy(m->region, "eu", 8);
	strlcpy(m->event, "QWLEAGUE SEASON 2", 64); strlcpy(m->division, "DIVISION 1", 32); strlcpy(m->stage, "GROUP - ROUND 3", 48); strlcpy(m->casters, "Milton", 64); strlcpy(m->twitch, "milton_qw", 48); strlcpy(m->twitch_by, "Milton", 40);
	Sc_MockSide(&m->side[0], "Black Book", "Book", 4, 0, 1); Sc_MockSide(&m->side[1], "Slackers", "sr", 13, 12, 3);   // ACTIVE GAMES' example
	m = &out[1];   // a practice this evening
	m->kind = QWL_UP_PRAC; m->when = now + 2 * 3600 + 14 * 60; strlcpy(m->mode, "4on4", 16); strlcpy(m->region, "eu", 8); m->bestof = 3;
	Sc_MockSide(&m->side[0], "KOFF", "koff", 12, 4, 0); Sc_MockSide(&m->side[1], "Suddendeath", "sd", 3, 3, 0);
	m = &out[2];   // a semifinal tomorrow
	m->kind = QWL_UP_OFFICIAL; m->when = now + 26 * 3600; strlcpy(m->mode, "4on4", 16); strlcpy(m->region, "eu", 8);
	strlcpy(m->event, "QWLEAGUE SEASON 2", 64); strlcpy(m->stage, "PLAYOFFS - SEMIFINAL", 48); strlcpy(m->casters, "Reppie, bps", 64); strlcpy(m->twitch, "reppie", 48); strlcpy(m->twitch_by, "Reppie", 40);
	Sc_MockSide(&m->side[0], "Hell Xpress", "HX", 12, 4, 2); Sc_MockSide(&m->side[1], "Ving", "ving", 11, 2, 6);
	m = &out[3];   // a practice the same night
	m->kind = QWL_UP_PRAC; m->when = now + 28 * 3600; strlcpy(m->mode, "2on2", 16); strlcpy(m->region, "eu", 8); m->bestof = 3;
	Sc_MockSide(&m->side[0], "Deathbound", "db", 0, 13, 0); Sc_MockSide(&m->side[1], "The Cleaners", "tc", 7, 7, 0);
	m = &out[4];   // a duel later in the week
	m->kind = QWL_UP_OFFICIAL; m->when = now + 3 * 86400 + 5 * 3600; strlcpy(m->mode, "1on1", 16); strlcpy(m->region, "eu", 8);
	strlcpy(m->event, "DUEL MASTERS WEEKLY", 64); strlcpy(m->stage, "PLAYOFFS - ROUND 2", 48);
	Sc_MockSide(&m->side[0], "Milton", "", -1, -1, 4); Sc_MockSide(&m->side[1], "ParadokS", "", -1, -1, 5);
	m = &out[5];   // the final at the weekend
	m->kind = QWL_UP_OFFICIAL; m->when = now + 5 * 86400 + 2 * 3600; strlcpy(m->mode, "4on4", 16); strlcpy(m->region, "eu", 8);
	strlcpy(m->event, "QWLEAGUE SEASON 2", 64); strlcpy(m->stage, "PLAYOFFS - GRAND FINAL", 48); strlcpy(m->casters, "Reppie, Milton", 64);
	Sc_MockSide(&m->side[0], "Black Book", "Book", 4, 0, 1); Sc_MockSide(&m->side[1], "Slackers", "sr", 13, 12, 3);
	m = &out[6];   // booked further out
	m->kind = QWL_UP_PRAC; m->when = now + 10 * 86400; strlcpy(m->mode, "4on4", 16); strlcpy(m->region, "na", 8); m->bestof = 5;
	Sc_MockSide(&m->side[0], "Fragomatic", "fm", 2, 12, 0); Sc_MockSide(&m->side[1], "Rage", "rage", 13, 4, 0);
	m = &out[7];   // played earlier today
	m->kind = QWL_UP_PRAC; m->status = QWL_UP_PLAYED; m->when = now - 3 * 3600; strlcpy(m->mode, "2on2", 16); strlcpy(m->region, "eu", 8); m->bestof = 3;
	Sc_MockSide(&m->side[0], "Gubbgrottan", "gg", 2, 2, 0); Sc_MockSide(&m->side[1], "Zero Day", "0day", 0, 4, 0);
	Sc_MockKits(out, SC_MOCK_N);
	return SC_MOCK_N;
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

// The schedule as the page shows it: what came back, the examples in when
// they're on, soonest first. Rebuilt only when the snapshot changes (or,
// with the examples in, once a second: they're timed from now).
static const qwl_upcoming_t *Sc_Assemble(void)
{
	static qwl_upcoming_t snap, all;
	static int gen = -1;
	static time_t at;
	static qbool mocked;
	time_t now = time(NULL);
	int n = 0, k, j;
	qwl_up_t tmp;
	QWL_API_Upcoming(&snap);
	if (snap.gen == gen && sc_mock == mocked && (!sc_mock || now == at)) return &all;
	gen = snap.gen; mocked = sc_mock; at = now;
	all = snap;
	if (sc_mock && snap.state == QWL_LADDER_READY) {
		n = Sc_Mock(all.items, QWL_UP_MAX);
		memcpy(all.items + n, snap.items, (QWL_UP_MAX - n) * sizeof(snap.items[0]));
		all.count = min(QWL_UP_MAX, snap.count + n);
	}
	for (k = 1; k < all.count; k++) {
		tmp = all.items[k];
		for (j = k; j > 0 && all.items[j - 1].when > tmp.when; j--) all.items[j] = all.items[j - 1];
		all.items[j] = tmp;
	}
	return &all;
}

// The games still to come or on now (for HOME's column), soonest first.
int Up_Ahead(qwl_up_t *out, int cap)
{
	const qwl_upcoming_t *U = Sc_Assemble();
	int i, n = 0;
	for (i = 0; i < U->count && n < cap; i++) {
		const qwl_up_t *m = &U->items[i];
		if (m->status == QWL_UP_LIVE || (m->status == QWL_UP_AHEAD && m->when > (double)time(NULL) - 60)) out[n++] = *m;
	}
	return n;
}

static void Sc_PickDay(int day)
{
	day = bound(0, day, SC_DAYS - 1);
	sc_picked = true;
	if (day == sc_day) return;
	sc_day = day;
	sc_t0 = curtime;
	S_LocalSound("misc/menu1.wav");
}

static void Draw_Schedule(float dt)
{
	const qwl_upcoming_t *U = Sc_Assemble();
	float w = WP(PROF_W), x0 = (CW - w) / 2, y0, y, e, old;
	int i, hero = -1, slot = 0, n[SC_DAYS] = { 0 };
	qbool gold[SC_DAYS] = { false }, live[SC_DAYS] = { false };

	UI_ScrollStep(&sc_scroll, dt);
	y0 = BAR_H + WP(30) - sc_scroll.pos;

	// header, and the kinds on its right
	e = HeaderIn(0, 0, 0.6f); old = PushAlpha(e);
	{
		qwl_text_t k = TLabel(WP(9), COL_ACCENT), t = THead(WP(40), COL_WHITE);
		k.track = 0.45f;
		UI_TextAt(x0, y0 + WP(8), k, "COMING UP");
		UI_TextAt(x0, y0 + WP(26) + WP(10) * (1 - e), t, "SCHEDULED GAMES");
		UI_Chips(x0 + w - Sc_ChipsW(), y0 + WP(30), WP(34), WP(11.5f), sc_kinds, 3, sc_kind, HIT_SC_KIND0, 0, &sc_kind_glide, dt);
	}
	PopAlpha(old);
	y = y0 + WP(92);

	if (U->state != QWL_LADDER_READY && !U->count) {
		qwl_text_t t = TLabel(WP(11), U->state == QWL_LADDER_FAILED ? COL_LOSS : COL_FG_DIM);
		t.track = 0.3f;
		UI_TextBox(Rect(x0, y + WP(60), w, 0), t, HA_CENTER, VA_TOP, U->state == QWL_LADDER_FAILED ? va("SCHEDULE UNAVAILABLE  -  %s", U->error) : "LOADING THE SCHEDULE...");
		sc_scroll.max = 0;
		return;
	}

	// the week's tally; until a day's picked, the first with anything on
	for (i = 0; i < U->count; i++) {
		const qwl_up_t *m = &U->items[i];
		int d = Sc_DayOf(m->when);
		if (!Sc_Shown(m)) continue;
		n[d]++;
		gold[d] |= m->kind != QWL_UP_PRAC;
		live[d] |= m->status == QWL_UP_LIVE;
	}
	if (!sc_picked) for (sc_day = 0; sc_day < SC_DAYS - 1 && !n[sc_day]; sc_day++) {}
	if (!n[sc_day] && !sc_picked) sc_day = 0;

	// the next game ahead (or on now): the banner
	// (on now first; else the soonest still ahead — a game the server still
	// calls upcoming though its kickoff is long gone stays on its day)
	for (i = 0; i < U->count && hero < 0; i++) if (Sc_Shown(&U->items[i]) && U->items[i].status == QWL_UP_LIVE) hero = i;
	for (i = 0; i < U->count && hero < 0; i++)
		if (Sc_Shown(&U->items[i]) && U->items[i].status == QWL_UP_AHEAD && U->items[i].when > (double)time(NULL) - 60) hero = i;
	if (hero >= 0) {
		sc_hero_day = Sc_DayOf(U->items[hero].when);
		Sc_Hero(Rect(x0, y, w, SC_HERO_H), &U->items[hero], HeaderIn(1, 0, 0.7f));
		y += SC_HERO_H + WP(28);
	}

	// the week, and the day picked on it
	e = HeaderIn(2, 0, 0.6f); old = PushAlpha(e);
	Sc_Week(Rect(x0, y + WP(10) * (1 - e), w, SC_WEEK_H), n, gold, live, dt);
	PopAlpha(old);
	y += SC_WEEK_H + WP(34);
	// the day, as a heading
	{
		time_t d = Sc_DayNoon(sc_day);
		qwl_text_t dl = THead(WP(46), COL_WHITE), dd = TLabel(WP(10), n[sc_day] ? COL_ACCENT_HOT : COL_FG_FAINT);
		const char *day = sc_day == SC_DAYS - 1 ? va("LATER  -  FROM %s", FmtDate((double)d, "%b %d")) : FmtDate((double)d, "%A, %b %d");
		float tx;
		dl.track = 0.02f; dd.track = 0.28f;
		tx = x0 + UI_TextAt(x0, y, dl, day) + WP(20);
		UI_TextAt(tx, y + UI_CapHeight(dl) - UI_CapHeight(dd), dd, n[sc_day] == 1 ? "1 GAME" : va("%d GAMES", n[sc_day]));
		y += UI_CapHeight(dl) + WP(30);
	}

	// its games, a row each
	for (i = 0; i < U->count; i++) {
		const qwl_up_t *m = &U->items[i];
		float ce;
		if (!Sc_Shown(m) || Sc_DayOf(m->when) != sc_day) continue;
		ce = Stagger(ViewClock(sc_t0), min(slot, 10) + 2, 0.05f, 0.55f);
		if (y + SC_ROW_H > BAR_H && y < CH) {
			old = PushAlpha(ce);
			Sc_Row(Rect(x0, y + WP(10) * (1 - ce), w, SC_ROW_H), m, slot);
			PopAlpha(old);
		}
		slot++;
		y += SC_ROW_H + WP(16);
	}
	if (!slot) {
		qwl_text_t h = THead(WP(22), COL_FG_2);
		UI_TextBox(Rect(x0, y + WP(30), w, 0), h, HA_CENTER, VA_TOP, sc_day == SC_DAYS - 1 ? "NOTHING BOOKED FURTHER OUT" : "NOTHING ON THIS DAY");
		UI_TextBox(Rect(x0, y + WP(30) + UI_CapHeight(h) + WP(14), w, 0), TBody(WP(12.5f), COL_FG_DIM), HA_CENTER, VA_TOP,
		           "Tournament games and clan practices land here as they're booked.");
		y += WP(120);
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
			sc_picked = false;   // the strip goes back to the first day with any of this kind
			sc_t0 = curtime;
			UI_ScrollReset(&sc_scroll);
			S_LocalSound("misc/menu1.wav");
		}
	}
	else if (id >= HIT_SC_DAY0 && id <= HIT_SC_DAY_LAST) Sc_PickDay(id - HIT_SC_DAY0);
	else if (id == HIT_SC_HERO) Sc_PickDay(sc_hero_day);   // the banner's game: its day
	else if (id == HIT_SC_WATCH) {
		if (sc_watch[0]) {
			Cbuf_AddText(va("qtvplay %s\n", sc_watch));
			S_LocalSound("misc/menu1.wav");
		}
	}
	else if (id >= HIT_SC_RWATCH0 && id <= HIT_SC_RWATCH_LAST) {
		if (sc_row_qtv[id - HIT_SC_RWATCH0][0]) {
			Cbuf_AddText(va("qtvplay %s\n", sc_row_qtv[id - HIT_SC_RWATCH0]));
			S_LocalSound("misc/menu1.wav");
		}
	}
	else if (id == HIT_SC_TWITCH) {
		if (sc_twitch[0]) {
			QWL_API_OpenURL(va("https://www.twitch.tv/%s", sc_twitch));
			S_LocalSound("misc/menu1.wav");
		}
	}
	else if (id >= HIT_SC_RTWITCH0 && id <= HIT_SC_RTWITCH_LAST) {
		if (sc_row_twitch[id - HIT_SC_RTWITCH0][0]) {
			QWL_API_OpenURL(va("https://www.twitch.tv/%s", sc_row_twitch[id - HIT_SC_RTWITCH0]));
			S_LocalSound("misc/menu1.wav");
		}
	}
	else if (id >= HIT_SC_ROW0 && id <= HIT_SC_ROW_LAST) { /* the rows say; they don't open anything yet */ }
	else return false;
	return true;
}

// Left / right: the day before / after on the strip.
static qbool Schedule_Key(int key, wchar unichar)
{
	if (key == K_LEFTARROW || key == K_RIGHTARROW) {
		Sc_PickDay(sc_day + (key == K_RIGHTARROW ? 1 : -1));
		return true;
	}
	return false;
}

static void Schedule_Prefetch(void)
{
	static qwl_upcoming_t u;
	QWL_API_Upcoming(&u);
}

// qwl_mock_schedule [0|1]: example games in the schedule; qwl_schedule_day <n>: the day on the strip
static qbool Schedule_Command(const char *name)
{
	if (!strcmp(name, "qwl_schedule_day")) Sc_PickDay(atoi(Cmd_Argv(1)));
	else if (!strcmp(name, "qwl_mock_schedule")) sc_mock = Cmd_Argc() > 1 ? atoi(Cmd_Argv(1)) != 0 : !sc_mock;
	else return false;
	return true;
}

static void Schedule_Persist(qwl_persist_t *p)
{
	PERSIST(p, sc_kind);
	PERSIST(p, sc_day);
	PERSIST(p, sc_picked);
	PERSIST(p, sc_mock);
}

const qwl_page_t page_schedule = { .draw = Draw_Schedule, .enter = Schedule_Enter, .click = Schedule_Click, .key = Schedule_Key,
                                   .scroll = &sc_scroll, .prefetch = Schedule_Prefetch, .command = Schedule_Command,
                                   .persist = Schedule_Persist };

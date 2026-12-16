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
#include "qwl_match.h"
#include "qwl_page_mocks.h"

#define SC_DAYS 8   // today, the six days after it, then LATER
#define SC_KINDS 3  // the kinds on the sub-bar (sc_kinds)

enum {
	HIT_SC_HERO = QWL_HITS_SCHEDULE,
	HIT_SC_DAY0, HIT_SC_DAY_LAST = HIT_SC_DAY0 + SC_DAYS - 1, HIT_SC_WATCH, HIT_SC_TWITCH,
	HIT_SC_RWATCH0, HIT_SC_RWATCH_LAST = HIT_SC_RWATCH0 + QWL_UP_MAX - 1,
	HIT_SC_RTWITCH0, HIT_SC_RTWITCH_LAST = HIT_SC_RTWITCH0 + QWL_UP_MAX - 1,
	SC_ROW_KEY0, SC_ROW_KEY_LAST = SC_ROW_KEY0 + QWL_UP_MAX - 1   // a row's eased light (UI_EaseK's key, never a region: the row isn't pressed)
};

static const char *sc_kinds[SC_KINDS] = { "ALL", "TOURNAMENTS", "PRACTICE" };
static const int      sc_side_kit[2]    = { 4, 13 };                // a side with no kit: its banner red, blue

static int          sc_kind;
static int          sc_day;                      // the day picked on the strip (0 today .. SC_DAYS - 1 later)
static qbool        sc_picked;                   // picked by hand; until then the first day with games
static qwl_scroll_t sc_scroll;
TRANSIENT static qwl_glide_t  sc_day_glide;
TRANSIENT static double       sc_t0 = -10;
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
#define SC_FAR     (400 * 86400.0)               // a clock this far out at most (a cast to int stays in range)

TRANSIENT static qwl_upcoming_t sc_snap, sc_all;   // the API's snapshot (the prefetch's too); the schedule shown (Up_Feed)...
TRANSIENT static int    sc_all_gen = -1;           // ...made from this gen of it...
TRANSIENT static time_t sc_all_at;                 // ...at this second (the examples are timed from now)...
TRANSIENT static int    sc_all_day = -1;           // ...on this day (DayKey: the strip starts from today)...
TRANSIENT static qbool  sc_all_mocked;             // ...with the examples or not
TRANSIENT static int    sc_item_day[QWL_UP_MAX];   // ...each game's day on the strip (Sc_DayOf), worked out as it's made

// ---------------------------------------------------------------------------
// the sides

static qbool Sc_Kits(const qwl_up_t *m)
{
	return SideKits(m->side[0].topcolor, m->side[1].topcolor);
}

// A side's light (s 0 or 1): its kit, else red / blue.
static color_t Sc_Light(const qwl_up_t *m, int s)
{
	return SideLightOf(true, m->side[0].topcolor, m->side[1].topcolor, s + 1, 255);
}

// Seconds from now to `when`, kept to SC_FAR either way.
static int Sc_SecondsTo(double when)
{
	return (int)bound(-SC_FAR, when - (double)time(NULL), SC_FAR);
}

// "OVERDUE", "STARTING", "IN 45M", "IN 2H 14M", "IN 3D 4H".
const char *Up_Until(double when)
{
	int s = Sc_SecondsTo(when);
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
	return FmtSeriesLen(m->bestof, m->fixed);
}

static qbool Sc_Shown(const qwl_up_t *m)
{
	return sc_kind == 0 || (sc_kind == 1 ? m->kind != QWL_UP_PRAC : m->kind == QWL_UP_PRAC);
}

// A game's place on the strip: days from today (anything before today is
// today's — played or overdue), the far ones LATER.
static int Sc_DayOf(double when)
{
	struct tm a, b;
	if (!LocalTm(time(NULL), &a) || !LocalTmAt(when, &b)) return 0;
	a.tm_hour = b.tm_hour = 12;   // noon to noon: a daylight-saving hour can't tip it
	a.tm_min = b.tm_min = a.tm_sec = b.tm_sec = 0;
	a.tm_isdst = b.tm_isdst = -1;
	return bound(0, (int)floor(difftime(mktime(&b), mktime(&a)) / 86400 + 0.5), SC_DAYS - 1);
}

// Noon on the day `i` days from today; (time_t)-1 with no local calendar
// (the dates made from it then say nothing).
static time_t Sc_DayNoon(int i)
{
	struct tm a;
	if (!LocalTm(time(NULL), &a)) return (time_t)-1;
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

TRANSIENT static char sc_watch[96];   // the banner's stream (what qtvplay takes), "" = none
TRANSIENT static char sc_twitch[48];  // ...its caster's Twitch channel, "" = none
TRANSIENT static int  sc_hero_day;    // the banner's game's day on the strip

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
		qwl_score_look_t sl = { big, TS(F_DISPLAY, WP(56), 0, COL_FG_FAINT), ":", WP(36), -WP(4) };
		Draw_SeriesScore(Rect(cx, cy, 0, 0), a, b, SeriesLead(a, b), SeriesLead(b, a), &sl);
		return;
	}
	{
		int left = Sc_SecondsTo(m->when), t = abs(left);
		const char *clock = m->status == QWL_UP_LIVE || left < 0 ? va("%d:%02d", t / 60, t % 60)
		                  : left < 86400 ? va("%02d:%02d:%02d", t / 3600, (t % 3600) / 60, t % 60) : va("%dD %02dH", t / 86400, (t % 86400) / 3600);
		UI_TextBox(Rect(cx - WP(300), cy - UI_CapHeight(big) / 2, WP(600), 0), big, HA_CENTER, VA_TOP, clock);
	}
}

// The banner's sides: each one's banner big, its name out from it, its seed
// under; cy the line they sit on.
static void Sc_HeroSides(qwl_rect_t r, float cx, float cy, const qwl_up_t *m)
{
	int s;
	for (s = 0; s < 2; s++) {
		const qwl_up_side_t *d = &m->side[s];
		const char *name = d->name[0] ? d->name : "TBD";
		qwl_text_t nt = THead(WP(40), COL_WHITE), sd = TLabel(WP(9), COL_FG_DIM);
		float bh = WP(132), bw = bh * QWL_BANNER_ASPECT, bx = s == 0 ? cx - WP(200) - bw : cx + WP(200);
		float room = r.w / 2 - WP(200) - bw - WP(70), nw, ny;
		nt.track = 0.03f; sd.track = 0.3f;
		nw = UI_TextWidth(nt, name);
		nw = min(nw, room);
		ny = cy - UI_CapHeight(nt) / 2 - (d->seed ? WP(8) : 0);
		Sc_Banner(Rect(bx, cy - bh / 2, bw, bh), m, s, 0.25f);
		UI_TextFit(s == 0 ? bx - WP(34) - nw : bx + bw + WP(34), ny, nt, room, name);
		if (d->seed) UI_TextBox(Rect(s == 0 ? bx - WP(34) - WP(200) : bx + bw + WP(34), ny + UI_CapHeight(nt) + WP(12), WP(200), 0), sd,
		                        s == 0 ? HA_RIGHT : HA_LEFT, VA_TOP, va("SEED %d", d->seed));
	}
}

// Under the banner's middle line, from y: the series' maps and what's being
// played (on now), else when and who's casting; then its buttons side by side
// — WATCH LIVE (its stream, in here), the caster's Twitch (in the browser).
static void Sc_HeroFoot(float cx, float y, const qwl_up_t *m, const qwl_live_t *g, qbool swap)
{
	qwl_text_t sub = TLabel(WP(10), COL_FG);
	sub.track = 0.28f;
	if (g) {
		int n = max(g->bestof, g->map_count), i;
		float pw = WP(28), pg = WP(6), px = cx - (n * pw + (n - 1) * pg) / 2;
		for (i = 0; i < n && i < QWL_FEED_MAPS; i++) {
			qwl_rect_t pip = Rect(px + i * (pw + pg), y, pw, WP(4));
			int win = g->map_winner[i];
			if (win && swap) win = 3 - win;
			if (win) UI_NineSliceTint(pip, WP(2), "rr-white", Sc_Light(m, win - 1), 1.0f);
			else if (i == g->map_index) UI_NineSliceTint(pip, WP(2), "rr-white", COL_ACCENT_HOT, 0.45f + 0.55f * UI_PulseK());
			else UI_NineSliceTint(pip, WP(2), "rr-white", COL_WHITE, 0.14f);
		}
		UI_TextBox(Rect(cx - WP(240), y + WP(16), WP(480), 0), sub, HA_CENTER, VA_TOP,
		           va("MAP %d  -  %s%s%s", g->map_index + 1, UI_Upper(g->map[0] ? g->map : "?"), g->status[0] ? "  -  " : "", UI_Upper(g->status)));
		strlcpy(sc_watch, g->id > 0 ? g->qtv : "", sizeof(sc_watch));   // (an example's stream is made up: its host's lookup would hold the frame)
	}
	else {
		sub.color = COL_FG_DIM;
		UI_TextBox(Rect(cx - WP(260), y + WP(8), WP(520), 0), sub, HA_CENTER, VA_TOP,
		           m->status == QWL_UP_LIVE ? "IN PROGRESS" : m->casters[0] ? va("%s  -  CAST BY %s", UI_Upper(FmtDate(m->when, "%a %b %d  %H:%M")), UI_Upper(m->casters))
		                                                                 : UI_Upper(FmtDate(m->when, "%A %B %d  %H:%M")));
	}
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

// The game on now (else the next), as the page's banner: no box — the two
// sides facing off over the page, each lit in its colour from behind and
// fading out into it, the score or the clock big between them; what it is
// above, what's happening (and WATCH LIVE) under.
static void Sc_Hero(qwl_rect_t r, const qwl_up_t *m, float e)
{
	qbool live = m->status == QWL_UP_LIVE, tourn = m->kind != QWL_UP_PRAC, swap = false;
	const qwl_live_t *g = live ? Sc_LiveOf(m, &swap) : NULL;
	float cx = r.x + r.w / 2, cy;
	int s;
	r = ROffset(r, 0, WP(12) * (1 - e));
	cy = r.y + WP(122);   // the line the sides and the score sit on
	UI_Region(HIT_SC_HERO, r);
	sc_watch[0] = '\0';
	strlcpy(sc_twitch, m->twitch, sizeof(sc_twitch));

	// the light: each side's colour welling up behind its banner; a hairline under it all
	for (s = 0; s < 2; s++) {
		float gx = s == 0 ? r.x + r.w * 0.24f : r.x + r.w * 0.76f;
		UI_PicTint(Rect(gx - WP(440), cy - WP(240), WP(880), WP(480)), "glow-white", Sc_Light(m, s), 0.22f);
	}
	if (live) UI_PicTint(Rect(cx - WP(240), r.y - WP(70), WP(480), WP(240)), "glow-white", COL_ACCENT, 0.1f + 0.06f * UI_PulseK());
	UI_Pic(Rect(r.x, r.y + r.h - 1, r.w, 1), "line-fade", 0.5f);

	Sc_HeroSides(r, cx, cy, m);

	// above: LIVE breathing (else NEXT UP), what it is and its stage
	{
		qwl_text_t kk = TLabel(WP(11), live ? COL_ACCENT_HOT : COL_FG_2), ev = TLabel(WP(9.5f), tourn ? COL_GOLD : COL_FG_DIM);
		const char *det = Sc_Detail(m), *lab = live ? "LIVE" : "NEXT UP";
		kk.track = 0.5f; ev.track = 0.3f;
		if (live) UI_Circle(cx - UI_TextWidth(kk, lab) / 2 - WP(14), r.y + WP(20) + UI_CapHeight(kk) / 2, WP(4.5f), UI_Pulse(QWL_HEX_ACCENT, 130));
		UI_TextBox(Rect(cx - WP(200), r.y + WP(20), WP(400), 0), kk, HA_CENTER, VA_TOP, lab);
		UI_TextBox(Rect(cx - WP(240), r.y + WP(42), WP(480), 0), ev, HA_CENTER, VA_TOP, det[0] ? va("%s  -  %s", Sc_What(m), det) : Sc_What(m));
	}

	Sc_HeroClock(cx, cy, m, g, swap);
	Sc_HeroFoot(cx, cy + WP(50), m, g, swap);
}

// ---------------------------------------------------------------------------
// the week: a tile a day — its name, its date big, how many games; the day
// picked a lit accent tile standing out of the row

static void Sc_Week(qwl_rect_t bar, const int *n, const qbool *gold, const qbool *live, float dt)
{
	float gap = WP(8), tw = (bar.w - gap * (SC_DAYS - 1)) / SC_DAYS;
	qwl_rect_t g;
	int i;
	UI_Glide(&sc_day_glide, bar.x + sc_day * (tw + gap), tw, dt, 16.0f);
	for (i = 0; i < SC_DAYS; i++) {
		qwl_rect_t t = Rect(bar.x + i * (tw + gap), bar.y, tw, bar.h);
		UI_GrowBegin(HIT_SC_DAY0 + i, t);   // under the pointer all of it grows a little
		UI_Box(t, ColorMix(COL_ROW, COL_ROW_HOT, UI_HoverK(HIT_SC_DAY0 + i)));
		if (gold[i]) UI_Fill(Rect(t.x + WP(16), t.y + t.h - 2, t.w - WP(32), 2), QWL_RGB(QWL_HEX_WARN, 200));
		UI_Region(HIT_SC_DAY0 + i, t);
		UI_GrowEnd();
	}
	// the day picked: an accent tile standing out above and below the row, gliding to the next one picked
	g = Rect(sc_day_glide.x - WP(4), bar.y - WP(8), sc_day_glide.w + WP(8), bar.h + WP(16));
	UI_PicTint(Rect(g.x - g.w * 0.5f, g.y - g.h * 0.6f, g.w * 2, g.h * 2.2f), "glow-white", COL_ACCENT, 0.3f);
	UI_Card(g, COL_ACCENT);
	for (i = 0; i < SC_DAYS; i++) {
		qwl_rect_t t = Rect(bar.x + i * (tw + gap), bar.y, tw, bar.h);
		qbool sel = i == sc_day, hot = UI_Hover() == HIT_SC_DAY0 + i;
		struct tm d = { 0 };   // (LocalTm failing leaves it: zeros, never garbage)
		qwl_text_t lb = TLabel(WP(10.5f), sel ? COL_WHITE : i == 0 ? COL_ACCENT_HOT : n[i] ? COL_FG_2 : COL_FG_FAINT);
		qwl_text_t dn = THead(WP(38), sel || hot ? COL_WHITE : n[i] ? COL_FG : COL_FG_FAINT);
		qwl_text_t ct = TLabel(WP(9), sel ? COL_WHITE : live[i] ? UI_LivePulse() : gold[i] ? COL_GOLD : COL_FG_DIM);
		char wd[8] = "";
		UI_GrowBegin(HIT_SC_DAY0 + i, t);   // ...its words with it
		if (LocalTm(Sc_DayNoon(i), &d)) strftime(wd, sizeof(wd), "%a", &d);
		lb.track = 0.32f; dn.track = 0.02f; ct.track = 0.28f;
		if (sel) ct.color = live[i] ? UI_Pulse(HEX_WHITE, 160) : QWL_RGB(HEX_WHITE, 220);
		UI_TextBox(Rect(t.x, t.y + WP(12), t.w, 0), lb, HA_CENTER, VA_TOP, i == 0 ? "TODAY" : i == SC_DAYS - 1 ? "LATER" : UI_Upper(wd));
		UI_TextBox(Rect(t.x, t.y + WP(28), t.w, 0), dn, HA_CENTER, VA_TOP, va(i == SC_DAYS - 1 ? "%d+" : "%d", d.tm_mday));
		UI_TextBox(Rect(t.x, t.y + t.h - WP(19), t.w, 0), ct, HA_CENTER, VA_TOP,
		           !n[i] ? "-" : live[i] ? "LIVE NOW" : n[i] == 1 ? "1 GAME" : va("%d GAMES", n[i]));
		UI_GrowEnd();
	}
}

// ---------------------------------------------------------------------------
// a game, as a row (after the Overwatch League's schedule)

TRANSIENT static char sc_row_qtv[QWL_UP_MAX][96];      // row slot -> its stream (a game on now), "" = none
TRANSIENT static char sc_row_twitch[QWL_UP_MAX][48];   // ...its caster's Twitch channel, "" = none

// A shade over the part of a row's box at its right end, from b's left on
// (the whole cell's height: its round corners the box's, square where it
// meets the rest), cut to b.
static void Sc_CellShade(qwl_rect_t b, qwl_rect_t cell, color_t c, float a)
{
	UI_ClipBegin(Rect(b.x, max(b.y, cell.y + 1), b.w - 1, min(b.y + b.h, cell.y + cell.h - 1) - max(b.y, cell.y + 1)));
	UI_NineSliceTint(Rect(cell.x - 2 * QWL_RADIUS_SOFT, cell.y + 1, cell.w + 2 * QWL_RADIUS_SOFT - 1, cell.h - 2), QWL_RADIUS_SOFT - 1, "rr-white", c, a);
	UI_ClipEnd();
}

// A button filling `b` of a row's cell: tinted in `c` with a lit edge,
// solid under the pointer; its icon and label (a kicker over it, if any)
// in `hot`, white once lit.
static void Sc_CellButton(qwl_rect_t b, qwl_rect_t cell, int id, color_t c, color_t hot, const char *icon, const char *kicker, const char *label)
{
	float k = UI_HoverK(id), ic = WP(11), lw, x, ty;
	qwl_text_t t = THead(WP(14), k > 0.5f ? COL_WHITE : hot), kt = TLabel(WP(7), k > 0.5f ? COL_WHITE : COL_FG_DIM);
	t.track = 0.1f; kt.track = 0.32f;
	lw = UI_TextWidth(t, label);
	lw = min(lw, b.w - WP(28) - ic - WP(8));
	x = b.x + (b.w - (ic + WP(8) + lw)) / 2;
	ty = b.y + b.h / 2 - UI_CapHeight(t) / 2 + (kicker ? WP(7) : 0);
	Sc_CellShade(b, cell, c, 0.16f + 0.84f * k);
	UI_PicTint(Rect(b.x, b.y, 2, b.h), "solid-white", c, 1.0f);
	if (kicker) UI_TextBox(Rect(b.x, ty - WP(17), b.w, 0), kt, HA_CENTER, VA_TOP, kicker);
	UI_PicTint(Rect(x, ty + UI_CapHeight(t) / 2 - ic / 2, ic, ic), icon, t.color, 1.0f);
	UI_TextFit(x + ic + WP(8), ty, t, lw, label);
	UI_Region(id, b);
}

// A row's left: when, and its state (on now breathing; overdue in red).
static void Sc_RowWhen(qwl_rect_t r, float cy, const qwl_up_t *m)
{
	qbool live = m->status == QWL_UP_LIVE, played = m->status == QWL_UP_PLAYED;
	qwl_text_t dt = THead(WP(17), COL_FG_DIM), st = THead(WP(16), COL_ACCENT_HOT);
	const char *state = live ? "LIVE NOW" : played ? "PLAYED" : Up_Until(m->when);
	float x = r.x + SC_STRIP_W + WP(30);
	dt.track = 0.03f; st.track = 0.03f;
	if (live) st.color = UI_Pulse(QWL_HEX_ACCENT_HOT, 150);
	else if (played) st.color = COL_FG_DIM;
	else if (!strcmp(state, "OVERDUE")) st.color = COL_LOSS;
	UI_TextAt(x, cy - UI_CapHeight(dt) - WP(4), dt, FmtDate(m->when, "%a, %b %d"));
	UI_TextAt(x, cy + WP(5), st, state);
}

// A row's middle: the sides facing off, a banner each (k: the row lit), the
// score between them (on now), else the kickoff; the stage over it, what it is
// on a tab rising from the foot.
static void Sc_RowMiddle(qwl_rect_t r, float cx, float cy, const qwl_up_t *m, const qwl_live_t *g, qbool swap, float k)
{
	qbool tourn = m->kind != QWL_UP_PRAC, played = m->status == QWL_UP_PLAYED;
	qwl_text_t big = THead(WP(34), played ? COL_FG_DIM : COL_WHITE), up = TLabel(WP(8.5f), COL_FG);
	const char *det = Sc_Detail(m);
	int s;
	for (s = 0; s < 2; s++) {
		const qwl_up_side_t *d = &m->side[s];
		const char *name = d->name[0] ? d->name : "TBD";
		qwl_text_t nt = THead(WP(24), COL_WHITE);
		float bh = r.h * 0.64f, bw = bh * QWL_BANNER_ASPECT, bx = s == 0 ? cx - SC_MID_W / 2 - bw : cx + SC_MID_W / 2, room = WP(260), nw;
		nt.track = 0.03f;
		if (g && g->score[s ^ swap] < g->score[(1 - s) ^ swap]) nt.color = COL_FG_2;   // behind on maps
		nw = UI_TextWidth(nt, name);
		nw = min(nw, room);
		Sc_Banner(Rect(bx, cy - bh / 2, bw, bh), m, s, 0.12f * k);
		UI_TextFit(s == 0 ? bx - WP(20) - nw : bx + bw + WP(20), cy - UI_CapHeight(nt) / 2, nt, room, name);
	}
	up.track = 0.25f; big.track = 0.04f;
	if (g) {
		int a = g->score[swap ? 1 : 0], b = g->score[swap ? 0 : 1];
		qwl_score_look_t sl = { big, THead(WP(30), COL_FG_DIM), "-", WP(14), 0 };
		Draw_SeriesScore(Rect(cx, cy, 0, 0), a, b, SeriesLead(a, b), SeriesLead(b, a), &sl);
	}
	else UI_TextBox(Rect(cx - WP(70), cy - UI_CapHeight(big) / 2, WP(140), 0), big, HA_CENTER, VA_TOP, FmtDate(m->when, "%H:%M"));
	if (det[0]) {   // fitted between the banners
		float dw = UI_TextWidth(up, det);
		dw = min(dw, SC_MID_W - WP(16));
		UI_TextFit(cx - dw / 2, r.y + WP(10), up, SC_MID_W - WP(16), det);
	}
	Sc_Tag(cx, r.y + r.h, UI_Upper(Sc_What(m)), COL_BG, tourn ? COL_GOLD : COL_FG_2);
}

// A row's cell: WATCH while it's on, the caster's Twitch — each a button
// filling its share of the cell; a caster with no channel, named.
static void Sc_RowCell(qwl_rect_t cell, float cy, const qwl_up_t *m, const qwl_live_t *g, int slot)
{
	qbool watch = g && g->id > 0 && g->qtv[0], tw = m->twitch[0] != 0;   // (an example's stream is made up)
	qwl_rect_t top = cell, bottom = cell;
	if (watch && tw) {
		top.h = cell.h / 2;
		bottom = Rect(cell.x, cell.y + top.h + 1, cell.w, cell.h - top.h - 1);
	}
	if (watch) {
		Sc_CellButton(top, cell, HIT_SC_RWATCH0 + slot, COL_ACCENT, COL_ACCENT_HOT, "icon-play", NULL, "WATCH");
		strlcpy(sc_row_qtv[slot], g->qtv, sizeof(sc_row_qtv[slot]));
	}
	if (tw) {
		Sc_CellButton(watch ? bottom : cell, cell, HIT_SC_RTWITCH0 + slot, COL_TWITCH, COL_TWITCH_HOT, "icon-twitch", watch ? NULL : "CAST BY", UI_Upper(m->twitch_by));
		strlcpy(sc_row_twitch[slot], m->twitch, sizeof(sc_row_twitch[slot]));
	}
	else if (m->casters[0] && !watch) {
		qwl_text_t ck = TLabel(WP(7.5f), COL_FG_DIM), cn = THead(WP(12), COL_FG);
		float nw = UI_TextWidth(cn, m->casters);
		nw = min(nw, cell.w - WP(28));
		ck.track = 0.32f; cn.track = 0.04f;
		UI_TextBox(Rect(cell.x, cy - WP(16), cell.w, 0), ck, HA_CENTER, VA_TOP, "CAST BY");
		UI_TextFit(cell.x + (cell.w - nw) / 2, cy + WP(3), cn, cell.w - WP(28), m->casters);
	}
}

// A game: the kind's strip down its left (gold a tournament's), when and its
// state, the two sides facing off over the score (on now) or the kickoff —
// its stage over that, what it is on a tab rising from the foot — and the
// cell at its end: WATCH (its stream, in here) while it's on, its caster's
// Twitch (in the browser) — two buttons sharing the cell when it has both.
// It isn't pressed itself (nothing to open yet): it lights while its buttons are.
static void Sc_Row(qwl_rect_t r, const qwl_up_t *m, int slot)
{
	qbool live = m->status == QWL_UP_LIVE, swap = false, on = UI_Hover() == HIT_SC_RWATCH0 + slot || UI_Hover() == HIT_SC_RTWITCH0 + slot;
	const qwl_live_t *g = live ? Sc_LiveOf(m, &swap) : NULL;
	float k = UI_EaseK(SC_ROW_KEY0 + slot, on), cx = r.x + SC_STRIP_W + (r.w - SC_STRIP_W - SC_CELL_W) / 2, cy = r.y + r.h / 2;
	float o = PushAlpha(m->status == QWL_UP_PLAYED ? 0.6f : 1.0f);
	qwl_rect_t cell = Rect(r.x + r.w - SC_CELL_W, r.y, SC_CELL_W, r.h);
	UI_GrowBeginK(r, on ? 1.0f : 0.0f);   // its buttons under the pointer: all of it grows a little
	sc_row_qtv[slot][0] = sc_row_twitch[slot][0] = '\0';

	// the row: the box every page's rows are, its cell a shade darker, the strip
	UI_Box(r, ColorMix(COL_ROW, COL_ROW_HOT, k));
	Sc_CellShade(cell, cell, COL_BLACK, 80 / 255.0f);
	UI_PanelLeft(r, SC_STRIP_W, m->kind != QWL_UP_PRAC ? COL_GOLD : COL_ACCENT);

	Sc_RowWhen(r, cy, m);
	Sc_RowMiddle(r, cx, cy, m, g, swap, k);
	Sc_RowCell(cell, cy, m, g, slot);
	PopAlpha(o);
	UI_GrowEnd();
}

// ---------------------------------------------------------------------------
// the page

// The schedule as the page shows it: what came back, the examples in when
// they're on, soonest first, each game's day on the strip worked out with it.
// Rebuilt only when the snapshot changes or a new day starts (or, with the
// examples in, once a second: they're timed from now).
const qwl_upcoming_t *Up_Feed(void)
{
	time_t now = time(NULL);
	int k, j, day = DayKey((double)now);
	qwl_up_t tmp;
	QWL_API_Upcoming(&sc_snap);
	if (sc_snap.gen == sc_all_gen && sc_mock == sc_all_mocked && day == sc_all_day && (!sc_mock || now == sc_all_at)) return &sc_all;
	sc_all_gen = sc_snap.gen; sc_all_mocked = sc_mock; sc_all_at = now; sc_all_day = day;
	sc_all = sc_snap;
	if (sc_mock && sc_snap.state == QWL_LADDER_READY) {
		int n = Mock_Upcoming(sc_all.items, QWL_UP_MAX);
		memcpy(sc_all.items + n, sc_snap.items, (QWL_UP_MAX - n) * sizeof(sc_snap.items[0]));
		sc_all.count = min(QWL_UP_MAX, sc_snap.count + n);
	}
	for (k = 1; k < sc_all.count; k++) {
		tmp = sc_all.items[k];
		for (j = k; j > 0 && sc_all.items[j - 1].when > tmp.when; j--) sc_all.items[j] = sc_all.items[j - 1];
		sc_all.items[j] = tmp;
	}
	for (k = 0; k < sc_all.count; k++) sc_item_day[k] = Sc_DayOf(sc_all.items[k].when);
	return &sc_all;
}

// The games still to come or on now (for HOME's column), soonest first.
int Up_Ahead(qwl_up_t *out, int cap)
{
	const qwl_upcoming_t *U = Up_Feed();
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
	sc_t0 = UI_Now();
	Sound_Play(QWL_SND_TICK);
}

// The day picked, as a heading at y (the profile's history's, RECENT's): its
// weekday and date (LATER: from when), how many games at its right.
static void Sc_DayHead(float x0, float w, float y, int games)
{
	time_t d = Sc_DayNoon(sc_day);
	qwl_text_t dc = THead(WP(20), games ? COL_FG_2 : COL_FG_FAINT);
	const char *cnt = games == 1 ? "1 GAME" : va("%d GAMES", games);
	float ty = sc_day == SC_DAYS - 1 ? Draw_DayHeadingText(x0, y, va("LATER  -  FROM %s", FmtDate((double)d, "%B %d"))) : Draw_DayHeading(x0, y, (double)d);
	dc.track = 0.04f;
	UI_TextAt(x0 + w - UI_TextWidth(dc, cnt), ty, dc, cnt);
}

static void Draw_Schedule(float dt)
{
	const qwl_upcoming_t *U = Up_Feed();
	float w = WP(PROF_W), x0 = (CW - w) / 2, y0, y, e, old;
	int i, hero = -1, slot = 0, n[SC_DAYS] = { 0 };
	qbool gold[SC_DAYS] = { false }, live[SC_DAYS] = { false };

	UI_ScrollStep(&sc_scroll, dt);
	y0 = SUBNAV_BOTTOM + WP(22) - sc_scroll.pos;   // the kinds are the sub-bar's; no page title (the top bar says SCHEDULE)
	y = y0;

	if (U->state != QWL_LADDER_READY && !U->count) {
		Draw_Fetch(Rect(x0, y, w, FETCH_PANEL_H), U->state, "THE SCHEDULE", U->error);
		sc_scroll.max = 0;
		return;
	}

	// the week's tally; until a day's picked, the first with anything on
	for (i = 0; i < U->count; i++) {
		const qwl_up_t *m = &U->items[i];
		int d = sc_item_day[i];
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
		sc_hero_day = sc_item_day[hero];
		Sc_Hero(Rect(x0, y, w, SC_HERO_H), &U->items[hero], HeaderIn(0, 0, 0.7f));
		y += SC_HERO_H + WP(28);
	}

	// the week, and the day picked on it, as a heading
	e = HeaderIn(1, 0, 0.6f); old = PushAlpha(e);
	Sc_Week(Rect(x0, y + WP(10) * (1 - e), w, SC_WEEK_H), n, gold, live, dt);
	PopAlpha(old);
	y += SC_WEEK_H + WP(24);
	Sc_DayHead(x0, w, y, n[sc_day]);
	y += DAY_H + WP(8);

	// its games, a row each
	for (i = 0; i < U->count; i++) {
		const qwl_up_t *m = &U->items[i];
		float ce;
		if (!Sc_Shown(m) || sc_item_day[i] != sc_day) continue;
		ce = Stagger(ViewClock(sc_t0), min(slot, 10) + 2, 0.05f, 0.55f);
		if (y + SC_ROW_H > BAR_H && y < CH) {
			old = PushAlpha(ce);
			Sc_Row(Rect(x0, y + WP(10) * (1 - ce), w, SC_ROW_H), m, slot);
			PopAlpha(old);
		}
		slot++;
		y += SC_ROW_H + WP(16);
	}
	if (!slot) {   // nothing that day: said, in the panel every page says it in
		old = PushAlpha(Stagger(ViewClock(sc_t0), 2, 0, 0.55f));
		Draw_EmptyPanel(Rect(x0, y, w, EMPTY_NOTE_H), sc_day == SC_DAYS - 1 ? "NOTHING BOOKED FURTHER OUT" : "NOTHING ON THIS DAY",
		                "Tournament games and clan practices land here as they're booked.", 0, NULL);
		PopAlpha(old);
		y += EMPTY_NOTE_H;
	}
	sc_scroll.max = max(0.0f, y + sc_scroll.pos + WP(20) - PAGE_BOTTOM);
	Draw_ScrollShade(&sc_scroll, 0, CW);
}

static void Schedule_Enter(void)
{
	sc_t0 = UI_Now();
	UI_ScrollReset(&sc_scroll);
}

static qbool Schedule_Click(int id)
{
	if (id >= HIT_SC_DAY0 && id <= HIT_SC_DAY_LAST) Sc_PickDay(id - HIT_SC_DAY0);
	else if (id == HIT_SC_HERO) Sc_PickDay(sc_hero_day);   // the banner's game: its day
	else if (id == HIT_SC_WATCH) {
		if (sc_watch[0] && Match_Watch(sc_watch)) Sound_Play(QWL_SND_TICK);
	}
	else if (id >= HIT_SC_RWATCH0 && id <= HIT_SC_RWATCH_LAST) {
		if (sc_row_qtv[id - HIT_SC_RWATCH0][0] && Match_Watch(sc_row_qtv[id - HIT_SC_RWATCH0])) Sound_Play(QWL_SND_TICK);
	}
	else if (id == HIT_SC_TWITCH) {
		if (sc_twitch[0]) {
			QWL_API_OpenURL(va("https://www.twitch.tv/%s", sc_twitch));
			Sound_Play(QWL_SND_TICK);
		}
	}
	else if (id >= HIT_SC_RTWITCH0 && id <= HIT_SC_RTWITCH_LAST) {
		if (sc_row_twitch[id - HIT_SC_RTWITCH0][0]) {
			QWL_API_OpenURL(va("https://www.twitch.tv/%s", sc_row_twitch[id - HIT_SC_RTWITCH0]));
			Sound_Play(QWL_SND_TICK);
		}
	}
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
	QWL_API_Upcoming(&sc_snap);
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
	PERSIST(p, sc_scroll);
}

// Its kinds, on the sub-bar.
static const char *Schedule_KindLabel(int i)
{
	return sc_kinds[i];
}

static int Schedule_KindNow(void)
{
	return sc_kind;
}

static void Schedule_Kind(int i)
{
	if (i == sc_kind) return;
	sc_kind = i;
	sc_picked = false;   // the strip goes back to the first day with any of this kind
	sc_t0 = UI_Now();
	UI_ScrollReset(&sc_scroll);
	Sound_Play(QWL_SND_TICK);
}

static const qwl_navtabs_t schedule_subnav = { .label = Schedule_KindLabel, .count = SC_KINDS,
                                               .selected = Schedule_KindNow, .pick = Schedule_Kind };

const qwl_page_t page_schedule = { .draw = Draw_Schedule, .enter = Schedule_Enter, .click = Schedule_Click, .key = Schedule_Key,
                                   .scroll = &sc_scroll, .prefetch = Schedule_Prefetch, .command = Schedule_Command,
                                   .persist = Schedule_Persist, .subnav = &schedule_subnav };

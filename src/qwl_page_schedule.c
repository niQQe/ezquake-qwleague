/*
QWLeague screen — SCHEDULED GAMES: every clan practice and tournament game
ahead (the web's /schedule). The next one is a banner — each side on an
angled plate in its colour, its banner at the slant, the countdown rolling
between them — and under it the week, a day at a time: pick a day on the
strip and its games are matchup cards, the two sides facing off across the
kickoff. Filtered by kind. qwl_mock_schedule puts examples in (the dev
client shows them from the start).
*/

#include "qwl_menu.h"

#define SC_DAYS 8   // today, the six days after it, then LATER

enum {
	HIT_SC_ROW0 = QWL_HITS_SCHEDULE, HIT_SC_ROW_LAST = HIT_SC_ROW0 + QWL_UP_MAX - 1,
	HIT_SC_HERO, HIT_SC_KIND0, HIT_SC_KIND2 = HIT_SC_KIND0 + 2,
	HIT_SC_DAY0, HIT_SC_DAY_LAST = HIT_SC_DAY0 + SC_DAYS - 1, HIT_SC_WATCH
};

static const char *sc_kinds[3] = { "ALL", "TOURNAMENTS", "PRACTICE" };
static const unsigned sc_side_bright[2] = { 0xff5a5a, 0x6f6fff };   // the sides when no kit says otherwise
static const unsigned sc_side_fill[2]   = { 0x600000, 0x363692 };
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

#define SC_HERO_H  WP(270)
#define SC_WEEK_H  WP(90)
#define SC_CARD_H  WP(116)
#define SC_SLANT   (96.0f / 256.0f)              // the plates' slant: across per down (slant-cap)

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

// A side's second colour: a clan's pants when they differ from its shirt,
// else its light again.
static color_t Sc_Second(const qwl_up_t *m, int s)
{
	int b = m->side[s].bottomcolor;
	if (!Sc_Kits(m) || b < 0 || b == m->side[s].topcolor) return Up_Bright(m, s);
	return b == 16 ? QWL_RGB(0x8a8a8a, 255) : QwBright(b, 255);
}

// A side's plate, `pw` wide: from r's outer edge (rounded with it, `rad`) in
// to a slant, in the side's colours — the shirt's light strongest at the
// edge, dimming toward the slant (the banner's ground), the pants' honeycomb
// over it and lit along the slant. The two slants run parallel. `k` lights
// it (the pointer on the card).
static void Sc_Plate(qwl_rect_t r, int s, float pw, float rad, const qwl_up_t *m, float k)
{
	color_t fill = Up_Fill(m, s), lit = Up_Bright(m, s), two = Sc_Second(m, s);
	float cw = r.h * SC_SLANT, x = s == 0 ? r.x : r.x + r.w - pw, a = 0.42f + 0.1f * k, la = 0.5f + 0.15f * k, hw = min(pw, r.h * 2.2f);
	qwl_rect_t flat = Rect(s == 0 ? x : x + cw, r.y, pw - cw, r.h), cap = Rect(s == 0 ? x + pw - cw : x, r.y, cw, r.h);
	qwl_rect_t end = Rect(s == 0 ? r.x : r.x + r.w - rad, r.y, rad, r.h), round = Rect(s == 0 ? r.x : r.x + r.w - 2 * rad, r.y, 2 * rad, r.h);
	qwl_rect_t lights = Rect(s == 0 ? r.x - WP(10) : r.x + r.w - hw + WP(10), r.y + r.h / 2 - hw / 2, hw, hw);
	// the plate; its outer end a rounded plate (a clip only cuts square), and
	// the light there too, at the strength it has at the edge
	UI_ClipBegin(end);
	UI_NineSliceTint(round, rad, "rr-white", fill, a);
	UI_NineSliceTint(round, rad, "rr-white", lit, la * 0.72f);
	UI_ClipEnd();
	UI_PicTint(Rect(s == 0 ? flat.x + rad : flat.x, r.y, flat.w - rad, r.h), "solid-white", fill, a);
	UI_PicTint(cap, s == 0 ? "slant-cap" : "slant-cap-r", fill, a);
	UI_ClipBegin(Rect(s == 0 ? flat.x + rad : flat.x, r.y, flat.w - rad, r.h));
	UI_PicTint(lights, s == 0 ? "flank-plate" : "flank-plate-r", lit, la);
	UI_PicTint(lights, s == 0 ? "flank-hex" : "flank-hex-r", two, 0.45f + 0.2f * k);
	UI_ClipEnd();
	UI_PicTint(cap, s == 0 ? "slant-edge" : "slant-edge-r", two, 0.7f + 0.3f * k);
}

// A broadcast tab hanging from y, centred on cx: a plate `w` wide narrowing
// down both slanted ends ('\___/'), in `c`.
static void Sc_Tab(float cx, float y, float w, float h, color_t c, float a)
{
	float cw = h * SC_SLANT;
	UI_PicTint(Rect(cx - w / 2, y, cw, h), "slant-cap-f", c, a);
	UI_PicTint(Rect(cx - w / 2 + cw, y, w - 2 * cw, h), "solid-white", c, a);
	UI_PicTint(Rect(cx + w / 2 - cw, y, cw, h), "slant-cap", c, a);
}

// A parallelogram over r, its ends slanting '/' `sw` across, in `c`.
static void Sc_Para(qwl_rect_t r, float sw, color_t c, float a)
{
	UI_PicTint(Rect(r.x, r.y, sw, r.h), "slant-cap-r", c, a);
	UI_PicTint(Rect(r.x + sw, r.y, r.w - 2 * sw, r.h), "solid-white", c, a);
	UI_PicTint(Rect(r.x + r.w - sw, r.y, sw, r.h), "slant-cap", c, a);
}

// A soft shadow under a box, cast a little down.
static void Sc_Drop(qwl_rect_t r, float spread, float a)
{
	UI_NineSlice(Rect(r.x - spread * 0.7f, r.y - spread * 0.4f, r.w + spread * 1.4f, r.h + spread * 1.6f), spread, "drop-soft", a);
}

// Where a plate's slant crosses r's middle.
static float Sc_SlantMid(qwl_rect_t r, int s, float pw)
{
	return s == 0 ? r.x + pw - r.h * SC_SLANT / 2 : r.x + r.w - pw + r.h * SC_SLANT / 2;
}

// A side's banner just inside its slant and its name out toward the edge
// (with its seed under it), `ch` the banner's height.
static void Sc_Side(qwl_rect_t r, int s, float pw, const qwl_up_t *m, float ch, float px, float glow)
{
	const qwl_up_side_t *d = &m->side[s];
	const char *name = d->name[0] ? d->name : "TBD";
	qwl_text_t nt = THead(px, COL_WHITE), sd = TLabel(px * 0.36f, QWL_RGB(0xffffff, 180));
	float cwid = ch * 2 / 3, sx = Sc_SlantMid(r, s, pw), cy = r.y + r.h / 2;
	float crx = s == 0 ? sx - cwid - px * 0.25f : sx + px * 0.25f, gap = px * 0.6f, room, nw, ny;
	nt.track = 0.04f; sd.track = 0.3f;
	room = s == 0 ? crx - gap - (r.x + px) : r.x + r.w - px - (crx + cwid + gap);
	nw = min(UI_TextWidth(nt, name), room);
	ny = cy - UI_CapHeight(nt) / 2 - (d->seed ? UI_CapHeight(sd) : 0);
	Sc_Banner(Rect(crx, cy - ch / 2, cwid, ch), m, s, glow);
	if (s == 0) {
		UI_TextFit(crx - gap - nw, ny, nt, room, name);
		if (d->seed) UI_TextBox(Rect(crx - gap - WP(200), ny + UI_CapHeight(nt) + UI_CapHeight(sd) * 1.4f, WP(200), 0), sd, HA_RIGHT, VA_TOP, va("SEED %d", d->seed));
	}
	else {
		UI_TextFit(crx + cwid + gap, ny, nt, room, name);
		if (d->seed) UI_TextAt(crx + cwid + gap, ny + UI_CapHeight(nt) + UI_CapHeight(sd) * 1.4f, sd, va("SEED %d", d->seed));
	}
}

// What a game is: a tournament's name or the mode's practice; then its stage or format.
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

// The fine print: stage or format, then the casters if any, else the region.
static const char *Sc_Fine(const qwl_up_t *m)
{
	static char buf[192];
	const char *det = Sc_Detail(m), *region = m->casters[0] ? "" : m->region;
	snprintf(buf, sizeof(buf), "%s%s%s", det, det[0] && region[0] ? "  -  " : "", UI_Upper(region));
	if (m->casters[0]) strlcat(buf, va("%sCAST BY %s", buf[0] ? "  -  " : "", UI_Upper(m->casters)), sizeof(buf));
	return buf;
}

// The kicker over a game: a tournament's name in gold behind its trophy, else the practice in the accent.
static void Sc_Kicker(float cx, float y, float w, const qwl_up_t *m, float px)
{
	qwl_text_t t = TLabel(px, m->kind == QWL_UP_PRAC ? COL_ACCENT_HOT : COL_GOLD);
	const char *what = Sc_What(m);
	float tw, ic = px * 1.2f;
	t.track = 0.3f;
	tw = min(UI_TextWidth(t, what), w);
	if (m->kind == QWL_UP_PRAC) { UI_TextFit(cx - tw / 2, y, t, w, what); return; }
	UI_PicTint(Rect(cx - (tw + ic + px * 0.6f) / 2, y + UI_CapHeight(t) / 2 - ic / 2, ic, ic), "icon-tournaments", COL_GOLD, 1.0f);
	UI_TextFit(cx - (tw + ic + px * 0.6f) / 2 + ic + px * 0.6f, y, t, w - ic, what);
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
	static qwl_lives_t L;
	int i, t;
	Live_Games(&L);
	for (i = 0; i < L.count; i++) {
		const qwl_live_t *g = &L.items[i];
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

// On now: the series score big, a pip a map (won in the winner's colour, the
// one being played breathing), what's being played, and WATCH LIVE. Without
// the game's feed: how long it's been going.
static void Sc_HeroLive(qwl_rect_t r, const qwl_up_t *m, const qwl_live_t *g, qbool swap, float y)
{
	float cx = r.x + r.w / 2, pulse = 0.5f + 0.5f * (float)sin(curtime * 4);
	qwl_text_t big = TS(F_DISPLAY, WP(88), 0.02f, COL_WHITE), sub = TLabel(WP(10.5f), COL_FG), col = TS(F_DISPLAY, WP(54), 0, COL_FG_FAINT);
	sub.track = 0.3f;
	if (g) {
		int a = g->score[swap ? 1 : 0], b = g->score[swap ? 0 : 1], n = max(g->bestof, g->map_count), i;
		float pw = WP(30), pg = WP(6), px = cx - (n * pw + (n - 1) * pg) / 2, sy = y + WP(4);
		big.color = a >= b ? COL_WHITE : COL_FG_2;
		UI_TextBox(Rect(cx - WP(240), sy, WP(240) - WP(34), 0), big, HA_RIGHT, VA_TOP, va("%d", a));
		big.color = b >= a ? COL_WHITE : COL_FG_2;
		UI_TextBox(Rect(cx + WP(34), sy, WP(240), 0), big, HA_LEFT, VA_TOP, va("%d", b));
		UI_TextBox(Rect(cx - WP(30), sy + UI_CapHeight(big) / 2 - UI_CapHeight(col) / 2 - WP(4), WP(60), 0), col, HA_CENTER, VA_TOP, ":");
		// a pip a map
		for (i = 0; i < n && i < QWL_FEED_MAPS; i++) {
			qwl_rect_t p = Rect(px + i * (pw + pg), sy + UI_CapHeight(big) + WP(22), pw, WP(5));
			int win = g->map_winner[i];
			if (win && swap) win = 3 - win;
			if (win) UI_NineSliceTint(p, WP(2), "rr-white", Up_Bright(m, win - 1), 1.0f);
			else if (i == g->map_index) UI_NineSliceTint(p, WP(2), "rr-white", COL_ACCENT_HOT, 0.45f + 0.55f * pulse);
			else UI_NineSliceTint(p, WP(2), "rr-white", COL_WHITE, 0.14f);
		}
		UI_TextBox(Rect(cx - WP(200), sy + UI_CapHeight(big) + WP(40), WP(400), 0), sub, HA_CENTER, VA_TOP,
		           va("MAP %d  -  %s%s%s", g->map_index + 1, UI_Upper(g->map[0] ? g->map : "?"), g->status[0] ? "  -  " : "", UI_Upper(g->status)));
		strlcpy(sc_watch, g->qtv, sizeof(sc_watch));
	}
	else {
		int left = max(0, (int)((double)time(NULL) - m->when));
		big.color = COL_WHITE;
		UI_TextBox(Rect(cx - WP(240), y + WP(4), WP(480), 0), big, HA_CENTER, VA_TOP, va("%d:%02d", left / 60, left % 60));
		UI_TextBox(Rect(cx - WP(200), y + WP(4) + UI_CapHeight(big) + WP(22), WP(400), 0), sub, HA_CENTER, VA_TOP, "IN PROGRESS");
		sc_watch[0] = '\0';
	}
	// WATCH LIVE: the broadcast, in here
	if (sc_watch[0]) {
		qwl_text_t wt = TLabel(WP(11), COL_WHITE);
		float k = UI_HoverK(HIT_SC_WATCH), bw = WP(190), bh = WP(42);
		qwl_rect_t b = Rect(cx - bw / 2, r.y + r.h - bh - WP(22), bw, bh);
		wt.track = 0.3f;
		UI_PicTint(Rect(b.x - WP(40), b.y - WP(30), b.w + WP(80), b.h + WP(60)), "glow-white", COL_ACCENT, 0.2f + 0.2f * k);
		UI_NineSlice(b, WP(8), "rr-accent", 1.0f);
		UI_NineSlice(b, WP(8), "rr-accent-hot", k);
		UI_PicTint(Rect(b.x + WP(42), b.y + bh / 2 - WP(7), WP(14), WP(14)), "icon-play", COL_WHITE, 1.0f);
		UI_TextBox(Rect(b.x + WP(66), b.y, b.w, bh), wt, HA_LEFT, VA_MIDDLE, "WATCH LIVE");
		UI_Region(HIT_SC_WATCH, b);
	}
}

static void Sc_Hero(qwl_rect_t r, const qwl_up_t *m, float e)
{
	qbool live = m->status == QWL_UP_LIVE, tourn = m->kind != QWL_UP_PRAC, swap = false;
	const qwl_live_t *g = live ? Sc_LiveOf(m, &swap) : NULL;
	const char *shot = g && g->map[0] ? va("mapshot/%s", g->map) : NULL;
	float pw, cx, k = UI_HoverK(HIT_SC_HERO), pulse = 0.5f + 0.5f * (float)sin(curtime * 4);
	int s;
	r = ROffset(r, 0, WP(12) * (1 - e));
	pw = r.w / 2 - WP(200); cx = r.x + r.w / 2;
	UI_Region(HIT_SC_HERO, r);

	// the ground: the map being played, else (a tournament game) the stage, warm; the plates over it
	UI_NineSlice(r, WP(16), "rr-surface-grad", 1.0f);
	if (shot && UI_PicExists(shot)) {
		UI_PicRounded(r, shot, 16.0f / 9.0f, WP(16), 1.0f);
		UI_NineSliceTint(r, WP(16), "rr-white", RGBA_TO_COLOR(6, 6, 10, 255), 0.5f);
	}
	else if (tourn) {
		UI_PicRounded(r, "tourn/stage-color", 1920.0f / 860.0f, WP(16), 0.8f);
		UI_NineSliceTint(r, WP(16), "rr-white", RGBA_TO_COLOR(8, 6, 4, 255), 0.4f);
	}
	UI_ClipBegin(RInset(r, 1));
	UI_PicTint(Rect(cx - WP(300), r.y - WP(40), WP(600), r.h + WP(80)), "glow-white", RGBA_TO_COLOR(0, 0, 0, 255), 0.65f);
	if (live) UI_PicTint(Rect(cx - WP(240), r.y - WP(120), WP(480), WP(260)), "glow-white", COL_ACCENT, 0.22f + 0.1f * pulse);
	else if (tourn) UI_PicTint(Rect(cx - WP(260), r.y + r.h * 0.45f, WP(520), r.h), "glow-white", COL_GOLD, 0.22f);
	UI_ClipEnd();
	for (s = 0; s < 2; s++) Sc_Plate(r, s, pw, WP(16), m, 0.5f * k);
	for (s = 0; s < 2; s++) Sc_Side(r, s, pw, m, WP(176), WP(34), 0.3f);

	// the tab hanging from the top: LIVE in the accent, its dot breathing; else NEXT UP on glass
	{
		qwl_text_t tt = THead(WP(18), COL_WHITE);
		const char *lab = live ? "LIVE" : "NEXT UP";
		float tw = UI_TextWidth(tt, lab) + (live ? WP(20) : 0), th = WP(36), w = tw + WP(84);
		tt.track = 0.2f;
		if (live) {
			UI_PicTint(Rect(cx - w, r.y - WP(10), 2 * w, WP(60)), "glow-white", COL_ACCENT, 0.35f + 0.2f * pulse);
			Sc_Tab(cx, r.y + 1, w, th, COL_ACCENT, 1.0f);
			UI_Circle(cx - tw / 2 + WP(5), r.y + 1 + th / 2, WP(5), QWL_RGB(0xffffff, (int)(130 + 125 * pulse)));
			UI_TextBox(Rect(cx - tw / 2 + WP(20), r.y + 1, tw, th), tt, HA_LEFT, VA_MIDDLE, lab);
		}
		else {
			Sc_Tab(cx, r.y + 1, w, th, RGBA_TO_COLOR(10, 10, 14, 255), 0.85f);
			tt.color = tourn ? COL_GOLD : COL_ACCENT_HOT;
			UI_TextBox(Rect(cx - w / 2, r.y + 1, w, th), tt, HA_CENTER, VA_MIDDLE, lab);
		}
	}

	// the middle: what it is; on now the score, else the countdown; its stage and date
	{
		qwl_text_t det = TLabel(WP(10), COL_FG_2);
		float mw = r.w - 2 * pw - WP(40), y = r.y + WP(54);
		det.track = 0.25f;
		Sc_Kicker(cx, y, mw, m, WP(12));
		if (live) Sc_HeroLive(r, m, g, swap, y + WP(22));
		else {
			Draw_CountTiles(QWL_COUNT_SCHEDULE, cx, y + WP(28), m->when, WP(66), WP(76));
			UI_TextBox(Rect(cx - mw / 2, y + WP(128), mw, 0), det, HA_CENTER, VA_TOP, Sc_Detail(m)[0] ? Sc_Detail(m) : UI_Upper(m->mode));
			det.color = COL_FG_DIM;
			UI_TextBox(Rect(cx - mw / 2, y + WP(148), mw, 0), det, HA_CENTER, VA_TOP,
			           m->casters[0] ? va("%s  -  CAST BY %s", FmtDate(m->when, "%a %b %d  %H:%M"), UI_Upper(m->casters)) : FmtDate(m->when, "%A %B %d  %H:%M"));
		}
	}

	if (live) UI_NineSlice(r, WP(16), "rim-accent", 0.55f + 0.35f * pulse);
	else if (tourn) UI_NineSliceTint(r, WP(16), "rim-white", COL_GOLD, 0.55f + 0.3f * k);
	else UI_NineSlice(r, WP(16), "rim-strong", 0.9f);
}

// ---------------------------------------------------------------------------
// the week: a slanted tile a day — its name, its date big, how many games;
// the day picked a lit accent tile standing out of the row

static void Sc_Week(qwl_rect_t bar, const int *n, const qbool *gold, const qbool *live, float dt)
{
	float sw = bar.h * 0.22f, gap = WP(6), tw = (bar.w - gap * (SC_DAYS - 1)) / SC_DAYS, pulse = 0.5f + 0.5f * (float)sin(curtime * 4);
	qwl_rect_t g;
	int i;
	UI_Glide(&sc_day_glide, bar.x + sc_day * (tw + gap), tw, dt, 16.0f);
	for (i = 0; i < SC_DAYS; i++) {
		qwl_rect_t t = Rect(bar.x + i * (tw + gap), bar.y, tw, bar.h);
		float k = UI_HoverK(HIT_SC_DAY0 + i);
		Sc_Para(t, sw, RGBA_TO_COLOR(16, 16, 21, 255), 0.96f);
		Sc_Para(t, sw, RGBA_TO_COLOR(52, 52, 64, 255), 0.6f * k);
		UI_Fill(Rect(t.x + sw, t.y, t.w - sw, 1), QWL_RGB(0xffffff, 26 + (int)(30 * k)));   // the lit top edge
		if (gold[i]) UI_Fill(Rect(t.x + WP(4), t.y + t.h - 2, t.w - sw - WP(4), 2), QWL_RGB(QWL_HEX_WARN, 200));
		UI_Region(HIT_SC_DAY0 + i, t);
	}
	// the day picked: an accent tile standing out above and below the row, gliding to the next one picked
	g = Rect(sc_day_glide.x - WP(4), bar.y - WP(8), sc_day_glide.w + WP(8), bar.h + WP(16));
	UI_PicTint(Rect(g.x - g.w * 0.5f, g.y - g.h * 0.6f, g.w * 2, g.h * 2.2f), "glow-white", COL_ACCENT, 0.3f);
	Sc_Drop(g, WP(16), 0.7f);
	Sc_Para(g, g.h * 0.22f, COL_ACCENT, 1.0f);
	UI_PicTint(Rect(g.x, g.y, g.h * 0.22f, g.h), "slant-edge-r", COL_WHITE, 0.35f);
	UI_PicTint(Rect(g.x + g.w - g.h * 0.22f, g.y, g.h * 0.22f, g.h), "slant-edge", COL_WHITE, 0.35f);
	UI_Fill(Rect(g.x + g.h * 0.22f, g.y, g.w - g.h * 0.22f, 2), QWL_RGB(0xffffff, 120));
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
// a game, as a matchup card

static void Sc_Card(qwl_rect_t r, const qwl_up_t *m, int slot, qbool later)
{
	int id = HIT_SC_ROW0 + slot, s;
	qbool tourn = m->kind != QWL_UP_PRAC, live = m->status == QWL_UP_LIVE, played = m->status == QWL_UP_PLAYED;
	float kh = UI_HoverK(id), cx = r.x + r.w / 2, pw = r.w / 2 - WP(160), mw = WP(270), pulse = 0.5f + 0.5f * (float)sin(curtime * 4);
	float o = PushAlpha(played ? 0.55f : 1.0f);
	r.y -= WP(3) * kh;   // under the pointer it lifts
	UI_Region(id, r);
	Sc_Drop(r, WP(18) + WP(8) * kh, 0.6f + 0.25f * kh);

	// the ground: near black, so the plates stand out; a tournament game's,
	// the stage, warm, showing between them
	UI_NineSlice(r, WP(12), "rr-ink", 1.0f);
	if (tourn) {
		UI_PicRounded(r, "tourn/stage-color", 1920.0f / 860.0f, WP(12), 0.75f);
		UI_NineSliceTint(r, WP(12), "rr-white", RGBA_TO_COLOR(8, 6, 4, 255), 0.45f);
		UI_ClipBegin(RInset(r, 1));
		UI_PicTint(Rect(cx - WP(220), r.y + r.h * 0.35f, WP(440), r.h * 1.3f), "glow-white", COL_GOLD, 0.2f + 0.1f * kh);
		UI_ClipEnd();
	}
	for (s = 0; s < 2; s++) Sc_Plate(r, s, pw, WP(12), m, 0.4f + 0.6f * kh);
	for (s = 0; s < 2; s++) Sc_Side(r, s, pw, m, r.h * 0.86f, WP(24), 0.12f + 0.12f * kh);

	// the middle: what it is, the kickoff big, how long until (or LIVE / PLAYED), the fine print
	{
		qwl_text_t tm = THead(WP(38), played ? COL_FG_2 : COL_WHITE), un = TLabel(WP(10), tourn ? COL_GOLD : COL_FG);
		qwl_text_t fn = TLabel(WP(8.5f), COL_FG_DIM);
		float y = r.y + WP(16);
		tm.track = 0.04f; un.track = 0.3f; fn.track = 0.22f;
		Sc_Kicker(cx, y, mw, m, WP(10));
		UI_TextBox(Rect(cx - mw / 2, y + WP(19), mw, 0), tm, HA_CENTER, VA_TOP, FmtDate(m->when, "%H:%M"));
		if (live) {
			float lw = UI_TextWidth(TLabel(WP(9), 0), "LIVE") + WP(28);
			qwl_rect_t b = Rect(cx - lw / 2, y + WP(52), lw, WP(18));
			UI_NineSlice(b, WP(4), "rr-accent", 1.0f);
			UI_Circle(b.x + WP(9), b.y + b.h / 2, WP(3), QWL_RGB(0xffffff, (int)(140 + 115 * pulse)));
			UI_TextBox(Rect(b.x + WP(16), b.y, b.w - WP(16), b.h), TLabel(WP(9), COL_WHITE), HA_LEFT, VA_MIDDLE, "LIVE");
		}
		else {
			const char *st = played ? "PLAYED" : later ? UI_Upper(FmtDate(m->when, "%a %b %d")) : Up_Until(m->when);
			if (m->when < (double)Sc_DayNoon(0) - 12 * 3600) st = va("%s  -  %s", st, UI_Upper(FmtDate(m->when, "%a %b %d")));   // left over from an earlier day
			UI_TextBox(Rect(cx - mw / 2, y + WP(56), mw, 0), un, HA_CENTER, VA_TOP, st);
		}
		if (Sc_Fine(m)[0]) {
			float fw = min(UI_TextWidth(fn, Sc_Fine(m)), mw + WP(40));
			UI_TextFit(cx - fw / 2, y + WP(78), fn, mw + WP(40), Sc_Fine(m));
		}
	}

	// the frame: a lit top edge; live in the accent; a tournament game in
	// gold, a gold light along its top; else the border, the accent under the pointer
	UI_Fill(Rect(r.x + WP(12), r.y, r.w - WP(24), 1), QWL_RGB(0xffffff, 40 + (int)(40 * kh)));
	if (live) UI_NineSlice(r, WP(12), "rim-accent", 0.5f + 0.4f * pulse);
	else if (tourn) {
		UI_NineSliceTint(r, WP(12), "rim-white", COL_GOLD, 0.4f + 0.4f * kh);
		UI_PicTint(Rect(cx - WP(200), r.y - WP(4), WP(400), WP(8)), "glow-line", COL_GOLD, 0.45f + 0.3f * kh);
	}
	else {
		UI_NineSlice(r, WP(12), "rim-border", 0.8f * (1 - kh));
		UI_NineSlice(r, WP(12), "rim-accent", 0.6f * kh);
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

// An example's clans wear their real kits where the directory has them.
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
	strlcpy(m->event, "QWLEAGUE SEASON 2", 64); strlcpy(m->stage, "DIVISION 1 - GROUP - ROUND 3", 48); strlcpy(m->casters, "Milton", 64);
	Sc_MockSide(&m->side[0], "Black Book", "Book", 4, 0, 1); Sc_MockSide(&m->side[1], "Slackers", "sr", 13, 12, 3);   // ACTIVE GAMES' example
	m = &out[1];   // a practice this evening
	m->kind = QWL_UP_PRAC; m->when = now + 2 * 3600 + 14 * 60; strlcpy(m->mode, "4on4", 16); strlcpy(m->region, "eu", 8); m->bestof = 3;
	Sc_MockSide(&m->side[0], "KOFF", "koff", 12, 4, 0); Sc_MockSide(&m->side[1], "Suddendeath", "sd", 3, 3, 0);
	m = &out[2];   // a semifinal tomorrow
	m->kind = QWL_UP_OFFICIAL; m->when = now + 26 * 3600; strlcpy(m->mode, "4on4", 16); strlcpy(m->region, "eu", 8);
	strlcpy(m->event, "QWLEAGUE SEASON 2", 64); strlcpy(m->stage, "PLAYOFFS - SEMIFINAL", 48); strlcpy(m->casters, "Reppie, bps", 64);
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
// they're on, soonest first. Returns how many (and the API's state).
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
	static qwl_upcoming_t shown;
	qwl_upcoming_t *U = &shown;
	float w = WP(PROF_W), x0 = (CW - w) / 2, y0, y, e, old;
	int i, hero = -1, slot = 0, n[SC_DAYS] = { 0 };
	qbool gold[SC_DAYS] = { false }, live[SC_DAYS] = { false };

	Sc_Assemble(U);
	UI_ScrollStep(&sc_scroll, dt);
	y0 = BAR_H + WP(30) - sc_scroll.pos;

	// behind it all, the stage, dim, drifting slower than the page
	UI_Pic(Rect(0, BAR_H - WP(60) - sc_scroll.pos * 0.4f, CW, CW * 860.0f / 1920.0f), "tourn/stage-color", 0.45f);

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
		Sc_Hero(Rect(x0, y, w, SC_HERO_H), &U->items[hero], HeaderIn(1, 0, 0.7f));
		y += SC_HERO_H + WP(28);
	}

	// the week, and the day picked on it
	e = HeaderIn(2, 0, 0.6f); old = PushAlpha(e);
	Sc_Week(Rect(x0, y + WP(10) * (1 - e), w, SC_WEEK_H), n, gold, live, dt);
	PopAlpha(old);
	y += SC_WEEK_H + WP(34);
	{
		time_t d = Sc_DayNoon(sc_day);
		qwl_text_t dl = THead(WP(26), COL_WHITE), dd = TLabel(WP(10), COL_FG_DIM);
		float tx;
		dl.track = 0.05f; dd.track = 0.28f;
		tx = x0 + UI_TextAt(x0, y, dl, sc_day == 0 ? "TODAY" : sc_day == 1 ? "TOMORROW" : sc_day == SC_DAYS - 1 ? "LATER" : FmtDate((double)d, "%A")) + WP(16);
		tx += UI_TextAt(tx, y + UI_CapHeight(dl) - UI_CapHeight(dd), dd,
		                sc_day == SC_DAYS - 1 ? va("FROM %s", UI_Upper(FmtDate((double)d, "%B %d"))) : UI_Upper(FmtDate((double)d, "%B %d"))) + WP(16);
		tx += UI_TextAt(tx, y + UI_CapHeight(dl) - UI_CapHeight(dd), TLabel(WP(10), n[sc_day] ? COL_ACCENT_HOT : COL_FG_FAINT),
		                n[sc_day] == 1 ? "1 GAME" : va("%d GAMES", n[sc_day])) + WP(20);
		UI_Pic(Rect(tx, y + UI_CapHeight(dl) / 2, x0 + w - tx, 1), "line-fade", 0.45f);
		y += UI_CapHeight(dl) + WP(22);
	}

	// its games, a matchup card each
	for (i = 0; i < U->count; i++) {
		const qwl_up_t *m = &U->items[i];
		float ce;
		if (!Sc_Shown(m) || Sc_DayOf(m->when) != sc_day) continue;
		ce = Stagger(ViewClock(sc_t0), min(slot, 10) + 2, 0.05f, 0.55f);
		if (y + SC_CARD_H > BAR_H && y < CH) {
			old = PushAlpha(ce);
			Sc_Card(Rect(x0, y + WP(10) * (1 - ce), w, SC_CARD_H), m, slot, sc_day == SC_DAYS - 1);
			PopAlpha(old);
		}
		slot++;
		y += SC_CARD_H + WP(12);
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
	else if (id == HIT_SC_HERO) {   // the banner's game: its day
		static qwl_upcoming_t U;
		qwl_up_t next;
		Sc_Assemble(&U);
		if (Up_Ahead(&next, 1)) Sc_PickDay(Sc_DayOf(next.when));
	}
	else if (id == HIT_SC_WATCH) {
		if (sc_watch[0]) {
			Cbuf_AddText(va("qtvplay %s\n", sc_watch));
			S_LocalSound("misc/menu1.wav");
		}
	}
	else if (id >= HIT_SC_ROW0 && id <= HIT_SC_ROW_LAST) { /* the cards say; they don't open anything yet */ }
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

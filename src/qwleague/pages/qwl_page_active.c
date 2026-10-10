/*
QWLeague screen — ACTIVE GAMES: the series being played right now, a row a
game, read like the Recent games strip: the two sides (their players, their
points, their frags on the map in progress), then the series' maps — the
finished ones by their winner, the live one lit with its clock and score,
the rest to come — then a rail to watch it live (QTV, inside the client).
Refreshed every few seconds. qwl_mock_live puts examples on top (dev).
*/

#include "qwl_menu.h"

#define AC_NAMES 96   // pressable player names on screen

enum {
	HIT_AC_ROW0 = QWL_HITS_ACTIVE, HIT_AC_ROW_LAST = HIT_AC_ROW0 + QWL_LIVE_MAX - 1,
	HIT_AC_WATCH0, HIT_AC_WATCH_LAST = HIT_AC_WATCH0 + QWL_LIVE_MAX - 1,
	HIT_AC_NAME0, HIT_AC_NAME_LAST = HIT_AC_NAME0 + AC_NAMES - 1,
	HIT_AC_PLAY
};

#define AC_PAD     WP(14)
#define AC_SIDE_W  WP(380)
#define AC_RAIL_W  WP(196)
#define AC_HEAD_H  WP(40)
#define AC_PLAYER  WP(28)

static qwl_scroll_t ac_scroll;
TRANSIENT static double       ac_t0 = -10;
#ifdef QWL_HOT
static qbool        ac_mock = true;                // qwl_mock_live: example games on top (the dev client shows them from the start)
#else
static qbool        ac_mock;                       // qwl_mock_live: example games on top (dev)
#endif
TRANSIENT static char         ac_qtv[QWL_LIVE_MAX][96];      // row slot -> its stream
TRANSIENT static char         ac_names[AC_NAMES][40];
TRANSIENT static int          ac_name_n;

static const unsigned ac_side_bright[3] = { 0x8a8a8a, 0xff5a5a, 0x6f6fff };
static const unsigned ac_side_fill[3]   = { 0x45454f, 0x600000, 0x363692 };

static int Ac_Name(const char *username)
{
	if (!username[0] || ac_name_n >= AC_NAMES) return -1;
	strlcpy(ac_names[ac_name_n], username, sizeof(ac_names[0]));
	return ac_name_n++;
}

// A side's colours: the clans' kits when both have one and they differ,
// else red / blue (as Recent games).
static qbool Ac_Kits(const qwl_live_t *g)
{
	return g->clans && g->clan[0].topcolor >= 0 && g->clan[1].topcolor >= 0 && g->clan[0].topcolor != g->clan[1].topcolor;
}

static color_t Ac_Bright(const qwl_live_t *g, int team)
{
	if (team < 1 || team > 2) return QWL_RGB(ac_side_bright[0], 255);
	if (Ac_Kits(g)) return QwLight(g->clan[team - 1].topcolor, 255);
	return QWL_RGB(ac_side_bright[team], 255);
}

static color_t Ac_Fill(const qwl_live_t *g, int team)
{
	if (team < 1 || team > 2) return QWL_RGB(ac_side_fill[0], 255);
	if (Ac_Kits(g)) return QwSwatch(g->clan[team - 1].topcolor, 255);
	return QWL_RGB(ac_side_fill[team], 255);
}

// A side's frags on the map in progress (players not reported yet count 0).
static int Ac_Frags(const qwl_live_t *g, int team, qbool *known)
{
	int k, sum = 0;
	*known = false;
	for (k = 0; k < g->player_count; k++) {
		if (g->players[k].team != team || g->players[k].frags < 0) continue;
		sum += g->players[k].frags;
		*known = true;
	}
	return sum;
}

static int Ac_SideCount(const qwl_live_t *g, int team)
{
	int k, n = 0;
	for (k = 0; k < g->player_count; k++) n += g->players[k].team == team;
	return n;
}

// A duel's side is its player, on one line; a team's, its header and players.
static qbool Ac_OneLine(const qwl_live_t *g, int team)
{
	return !g->clans && Ac_SideCount(g, team) == 1;
}

static float Ac_SideH(const qwl_live_t *g, int team)
{
	return Ac_OneLine(g, team) ? AC_HEAD_H : AC_HEAD_H + WP(4) + Ac_SideCount(g, team) * AC_PLAYER + WP(8);
}

static float Ac_RowH(const qwl_live_t *g)
{
	return max(WP(250), 2 * AC_PAD + WP(32) + Ac_SideH(g, 1) + WP(10) + Ac_SideH(g, 2));
}

// ---------------------------------------------------------------------------
// a row

// A side: its box (its colour washing in, a rounded pill inside the edge),
// its name and series score, then its players — portrait, name, points, and
// their frags on the live map in a box of the side's colour.
static float Ac_Side(float x0, float y, float w, const qwl_live_t *g, int team)
{
	qwl_rect_t box = Rect(x0, y, w, Ac_SideH(g, team));
	color_t c = Ac_Bright(g, team);
	qbool leads = g->score[team - 1] > g->score[2 - team];
	qwl_text_t nt = THead(WP(17), COL_WHITE), st = TS(F_DISPLAY, WP(28), 0.02f, leads ? COL_WHITE : COL_FG_2);
	const char *name = g->clans ? g->clan[team - 1].name : team == 1 ? "RED" : "BLUE", *sc = va("%d", g->score[team - 1]);
	float cy = y + AC_HEAD_H / 2, x = x0 + WP(24), sw = UI_TextWidth(st, sc);
	int k, row = 0;
	nt.track = 0.04f;

	UI_NineSlice(box, WP(10), "rr-surface-row", 1.0f);
	UI_WashLeft(box, WP(10), c, leads ? 0.2f : 0.1f, w * 0.85f);
	UI_NineSliceTint(Rect(box.x + WP(9), box.y + WP(10), WP(4), box.h - WP(20)), WP(2), "rr-white", c, 1.0f);
	UI_TextAt(x0 + w - WP(14) - sw, cy - UI_CapHeight(st) / 2, st, sc);
	if (Ac_OneLine(g, team)) {
		// a duel: the player is the side — portrait, name, points, frags, score
		const qwl_live_player_t *p = NULL;
		qwl_text_t et = TS(F_DISPLAY, WP(13), 0.02f, COL_FG_DIM);
		qwl_rect_t fb = Rect(x0 + w - WP(14) - sw - WP(16) - WP(32), cy - WP(9), WP(32), WP(18));
		int slot;
		for (k = 0; k < g->player_count && !p; k++) if (g->players[k].team == team) p = &g->players[k];
		slot = Ac_Name(p->username);
		if (slot >= 0 && UI_Hover() == HIT_AC_NAME0 + slot) nt.color = COL_ACCENT_HOT;
		UI_Portrait(Rect(x, cy - WP(14), WP(28), WP(28)), p->avatar[0] ? p->avatar : NULL, NULL, c, 0);
		x += WP(38);
		UI_TextFit(x, cy - UI_CapHeight(nt) / 2, nt, fb.x - WP(70) - x, p->username);
		if (slot >= 0) UI_Region(HIT_AC_NAME0 + slot, Rect(x - WP(4), cy - WP(12), min(UI_TextWidth(nt, p->username), fb.x - WP(70) - x) + WP(8), WP(24)));
		if (p->elo) UI_TextAt(fb.x - WP(12) - UI_TextWidth(et, va("%d", p->elo)), cy - UI_CapHeight(et) / 2, et, va("%d", p->elo));
		UI_NineSliceTint(fb, WP(3), "rr-white", Ac_Fill(g, team), p->frags >= 0 ? 1.0f : 0.35f);
		UI_TextBox(fb, TS(F_DISPLAY, WP(12), 0.02f, COL_WHITE), HA_CENTER, VA_MIDDLE, p->frags >= 0 ? va("%d", p->frags) : "-");
		return box.h;
	}
	if (g->clans) {
		qwl_rect_t tile = Rect(x, cy - WP(12), WP(40), WP(24));
		UI_NineSliceTint(tile, WP(5), "rr-white", Ac_Fill(g, team), 1.0f);
		UI_TextBox(tile, TLabel(WP(9), COL_WHITE), HA_CENTER, VA_MIDDLE, QwPlain(g->clan[team - 1].tag));
		x += WP(52);
	}
	else {
		UI_Circle(x + WP(4), cy, WP(4), c);
		x += WP(18);
	}
	UI_TextFit(x, cy - UI_CapHeight(nt) / 2, nt, x0 + w - WP(30) - sw - x, name);

	for (k = 0; k < g->player_count; k++) {
		const qwl_live_player_t *p = &g->players[k];
		float py = y + AC_HEAD_H + WP(2) + row * AC_PLAYER + AC_PLAYER / 2;
		int slot;
		qbool hot;
		qwl_text_t pn, et = TS(F_DISPLAY, WP(13), 0.02f, COL_FG_DIM);
		qwl_rect_t fb = Rect(x0 + w - WP(14) - WP(32), py - WP(9), WP(32), WP(18));
		if (p->team != team) continue;
		row++;
		slot = Ac_Name(p->username);
		hot = slot >= 0 && UI_Hover() == HIT_AC_NAME0 + slot;
		pn = TBody(WP(13), hot ? COL_ACCENT_HOT : COL_FG);
		UI_Portrait(Rect(x0 + WP(24), py - WP(11), WP(22), WP(22)), p->avatar[0] ? p->avatar : NULL, NULL, COL_SURFACE_3, 0);
		UI_TextFit(x0 + WP(56), py - UI_CapHeight(pn) / 2, pn, w - WP(56) - WP(120), p->username);
		if (slot >= 0) UI_Region(HIT_AC_NAME0 + slot, Rect(x0 + WP(52), py - WP(11), min(UI_TextWidth(pn, p->username), w - WP(176)) + WP(8), WP(22)));
		if (p->elo) UI_TextAt(fb.x - WP(12) - UI_TextWidth(et, va("%d", p->elo)), py - UI_CapHeight(et) / 2, et, va("%d", p->elo));
		// their frags on the live map
		UI_NineSliceTint(fb, WP(3), "rr-white", Ac_Fill(g, team), p->frags >= 0 ? 1.0f : 0.35f);
		UI_TextBox(fb, TS(F_DISPLAY, WP(12), 0.02f, COL_WHITE), HA_CENTER, VA_MIDDLE, p->frags >= 0 ? va("%d", p->frags) : "-");
	}
	return box.h;
}

// The map in progress: its art, LIVE pulsing, the server's clock, and the
// sides' frags so far, big.
static void Ac_LiveCard(qwl_rect_t c, const qwl_live_t *g)
{
	const char *pic = va("mapshot/%s", g->map[0] ? g->map : "_none");
	float cx = c.x + c.w / 2, pulse = 0.5f + 0.5f * (float)sin(curtime * 4);
	qwl_text_t mn = THead(WP(17), COL_WHITE), kt = TLabel(WP(8), COL_WHITE), ct = TLabel(WP(9), QWL_RGB(0xffffff, 200));
	qwl_text_t ft = TS(F_DISPLAY, WP(40), 0.02f, COL_WHITE);
	qbool k1, k2;
	int f1 = Ac_Frags(g, 1, &k1), f2 = Ac_Frags(g, 2, &k2);
	mn.track = 0.06f; kt.track = 0.3f; ct.track = 0.25f;
	UI_PicRounded(c, UI_PicExists(pic) ? pic : "mapshot/_none", 16.0f / 9.0f, WP(10), 1.0f);
	UI_NineSliceTint(c, WP(10), "rr-white", COL_BLACK, 80 / 255.0f);
	UI_ClipBegin(c);
	UI_PicTint(Rect(c.x - c.w * 0.3f, c.y - c.h * 0.5f, c.w * 1.6f, c.h * 1.2f), "glow-white", COL_ACCENT, 0.10f + 0.05f * pulse);
	UI_ClipEnd();
	// LIVE, its dot breathing; the map; the clock
	{
		qwl_rect_t badge = Rect(c.x + WP(12), c.y + WP(12), UI_TextWidth(kt, "LIVE") + WP(26), WP(18));
		UI_NineSlice(badge, WP(4), "rr-accent", 1.0f);
		UI_Circle(badge.x + WP(9), badge.y + badge.h / 2, WP(3), QWL_RGB(0xffffff, (int)(140 + 115 * pulse)));
		UI_TextBox(Rect(badge.x + WP(16), badge.y, badge.w - WP(16), badge.h), kt, HA_LEFT, VA_MIDDLE, "LIVE");
	}
	UI_TextAt(c.x + WP(12), c.y + WP(40), mn, g->map[0] ? g->map : "WARMING UP");
	UI_TextAt(c.x + WP(12), c.y + WP(40) + UI_CapHeight(mn) + WP(8), ct, va("MAP %d  -  %s", g->map_index + 1, g->status[0] ? g->status : "STARTING"));
	// the frags so far
	if (k1 || k2) {
		const char *a = va("%d", f1), *b = va("%d", f2);
		float fy = c.y + c.h - WP(20) - UI_CapHeight(ft);
		ft.color = Ac_Bright(g, 1);
		UI_TextAt(cx - WP(16) - UI_TextWidth(ft, a), fy, ft, a);
		UI_TextBox(Rect(cx - WP(8), fy, WP(16), UI_CapHeight(ft)), TS(F_DISPLAY, WP(20), 0, QWL_RGB(0xffffff, 150)), HA_CENTER, VA_MIDDLE, ":");
		ft.color = Ac_Bright(g, 2);
		UI_TextAt(cx + WP(16), fy, ft, b);
	}
	UI_NineSliceTint(c, WP(10), "rim-white", COL_ACCENT, 0.5f + 0.3f * pulse);
}

// A map of the series that isn't the live one: played (its winner) or to come.
static void Ac_MapCard(qwl_rect_t c, const qwl_live_t *g, int i)
{
	qwl_text_t kt = TLabel(WP(8), COL_FG_FAINT), mn = THead(WP(14), COL_FG);
	kt.track = 0.3f; mn.track = 0.05f;
	if (i < g->map_count && g->map_winner[i]) {
		const char *pic = va("mapshot/%s", g->maps[i]);
		color_t wc = Ac_Bright(g, g->map_winner[i]);
		UI_PicRounded(c, UI_PicExists(pic) ? pic : "mapshot/_none", 16.0f / 9.0f, WP(8), 1.0f);
		UI_NineSliceTint(c, WP(8), "rr-white", COL_BLACK, 130 / 255.0f);
		UI_TextAt(c.x + WP(12), c.y + WP(12), kt, va("MAP %d", i + 1));
		UI_TextAt(c.x + WP(12), c.y + WP(28), mn, g->maps[i]);
		UI_Circle(c.x + WP(16), c.y + c.h - WP(18), WP(4), wc);
		UI_TextAt(c.x + WP(26), c.y + c.h - WP(18) - UI_CapHeight(TLabel(WP(8), 0)) / 2, TLabel(WP(8), wc),
		          g->clans ? QwPlain(g->clan[g->map_winner[i] - 1].tag) : g->map_winner[i] == 1 ? "RED" : "BLUE");

	}
	else {
		UI_NineSlice(c, WP(8), "rr-ink", 0.55f);
		UI_NineSlice(c, WP(8), "rim-dim", 0.5f);
		UI_TextAt(c.x + WP(12), c.y + WP(12), kt, va("MAP %d", i + 1));
		if (i < g->map_count && g->maps[i][0]) UI_TextAt(c.x + WP(12), c.y + WP(28), TLabel(WP(10), COL_FG_FAINT), g->maps[i]);
		UI_TextBox(c, TLabel(WP(8), COL_FG_FAINT), HA_CENTER, VA_MIDDLE, "TO COME");
	}
}

static void Ac_Row(qwl_rect_t r, const qwl_live_t *g, int slot)
{
	int id = HIT_AC_ROW0 + slot, games = max(max(g->bestof, g->map_count), g->map_index + 1), k;
	float kh = UI_HoverK(id), x, y, mw, gap = WP(8);
	const char *mode = g->mode;
	qwl_rect_t side = Rect(r.x + AC_PAD, r.y + AC_PAD, AC_SIDE_W, r.h - 2 * AC_PAD), strip, rail;
	UI_GrowBegin(id, r);   // under the pointer all of it grows a little
	strlcpy(ac_qtv[slot], g->qtv, sizeof(ac_qtv[0]));
	UI_Region(id, r);

	UI_NineSlice(r, WP(12), "rr-surface-2", 1.0f);
	UI_NineSlice(r, WP(12), "rr-surface-row-hot", 0.5f * kh);
	UI_WashLeft(r, WP(12), COL_ACCENT, 0.06f, r.w * 0.4f);   // live: the accent, faintly

	// what it is: LIVE MODE - BEST OF n, the event in gold for a fixture
	{
		qwl_text_t md = THead(WP(19), COL_ACCENT), dim = TLabel(WP(8.5f), COL_FG_DIM), ev = TLabel(WP(9), COL_GOLD);
		float ml = side.y + WP(4) + UI_CapHeight(md) / 2, mx = side.x;
		md.track = 0.08f; dim.track = 0.25f; ev.track = 0.3f;
		if (g->tournament) mx += UI_TextAt(mx, ml - UI_CapHeight(ev) / 2, ev, g->event[0] ? g->event : "TOURNAMENT") + WP(12);
		mx += UI_TextAt(mx, ml - UI_CapHeight(md) / 2, md, g->prac ? va("%s PRACTICE", UI_Upper(mode)) : mode) + WP(12);
		if (g->bestof > 1) UI_TextAt(mx, ml - UI_CapHeight(dim) / 2, dim, g->fixed ? va("GAME OF %d", g->bestof) : va("BEST OF %d", g->bestof));
	}
	y = side.y + WP(32);
	y += Ac_Side(side.x, y, side.w, g, 1) + WP(10);
	Ac_Side(side.x, y, side.w, g, 2);

	// the series: the live map wide, the rest beside it
	rail = Rect(r.x + r.w - AC_PAD - AC_RAIL_W, side.y, AC_RAIL_W, side.h);
	strip = Rect(side.x + side.w + AC_PAD, side.y, rail.x - AC_PAD - (side.x + side.w + AC_PAD), side.h);
	mw = games > 1 ? strip.w * 0.5f : strip.w;
	x = strip.x;
	Ac_LiveCard(Rect(x, strip.y, mw, strip.h), g);
	if (games > 1) {
		float cw = (strip.w - mw - gap * games) / (games - 1);
		x += mw + gap;
		for (k = 0; k < games && k < QWL_FEED_MAPS; k++) {
			if (k == g->map_index) continue;
			Ac_MapCard(Rect(x, strip.y, cw, strip.h), g, k);
			x += cw + gap;
		}
	}

	// the rail: how long it's been going, and watching it
	{
		qwl_text_t lt = TLabel(WP(8.5f), COL_FG_DIM), big = THead(WP(22), COL_WHITE), wt = TLabel(WP(10), COL_WHITE);
		qwl_rect_t btn = Rect(rail.x + WP(12), rail.y + rail.h - WP(44), rail.w - WP(12), WP(44));
		int mins = g->started > 0 ? (int)(((double)time(NULL) - g->started) / 60) : -1;
		qbool can = g->qtv[0] != 0, hot = can && UI_Hover() == HIT_AC_WATCH0 + slot;
		lt.track = 0.3f; big.track = 0.04f; wt.track = 0.3f;
		UI_Fill(Rect(rail.x, rail.y + WP(4), 1, rail.h - WP(8)), COL_RULE_FAINT);
		UI_TextAt(rail.x + WP(16), rail.y + WP(8), lt, "PLAYING FOR");
		UI_TextAt(rail.x + WP(16), rail.y + WP(26), big, mins >= 0 ? va("%d MIN", mins) : "-");
		UI_TextAt(rail.x + WP(16), rail.y + WP(26) + UI_CapHeight(big) + WP(10), lt, UI_Upper(g->region));
		// WATCH LIVE: the QTV broadcast, in here
		{
			float o = PushAlpha(can ? 1.0f : 0.35f);
			UI_NineSlice(btn, WP(8), "rr-accent", 1.0f);
			UI_NineSlice(btn, WP(8), "rr-accent-hot", hot ? 1.0f : 0.0f);
			UI_PicTint(Rect(btn.x + WP(16), btn.y + btn.h / 2 - WP(6), WP(12), WP(12)), "icon-play", COL_WHITE, 1.0f);
			UI_TextBox(Rect(btn.x + WP(36), btn.y, btn.w, btn.h), wt, HA_LEFT, VA_MIDDLE, can ? "WATCH LIVE" : "NO BROADCAST");
			if (can) UI_Region(HIT_AC_WATCH0 + slot, btn);
			PopAlpha(o);
		}
	}

	UI_NineSlice(r, WP(12), "rim-border", 0.8f * (1 - kh));
	UI_NineSlice(r, WP(12), "rim-accent", 0.6f * kh);
	UI_GrowEnd();
}

// ---------------------------------------------------------------------------
// examples (qwl_mock_live)

static void Ac_MockTeam(qwl_live_t *g, int team, const char *const *names, int n, int base_frags)
{
	static const char *avatars[] = { "avatar-113", "avatar-7", "", "avatar-42" };
	int i;
	for (i = 0; i < n && g->player_count < QWL_FEED_PLAYERS; i++) {
		qwl_live_player_t *p = &g->players[g->player_count++];
		strlcpy(p->username, names[i], sizeof(p->username));
		strlcpy(p->avatar, avatars[i % 4], sizeof(p->avatar));
		p->team = team;
		p->elo = 1520 + (i * 173 + team * 61) % 380;
		p->frags = base_frags - i * 3 + (int)(4 * sin(curtime * 0.3 + i + team));
	}
}

static int Ac_Mock(qwl_live_t *out, int cap)
{
	static const char *a4[] = { "Javve", "Milton", "wimpeeh", "sae" }, *b4[] = { "razor", "ParadokS", "Grisling", "Zero" };
	static const char *a1[] = { "eQu" }, *b1[] = { "bernkaoch" };
	double now = (double)time(NULL);
	qwl_live_t *g;
	if (cap < 2) return 0;
	g = &out[0];
	memset(g, 0, sizeof(*g));
	g->id = -1; strlcpy(g->mode, "4ON4", sizeof(g->mode)); strlcpy(g->region, "eu", sizeof(g->region));
	g->started = now - 31 * 60; g->bestof = 3; g->score[0] = 1; g->score[1] = 0; g->map_index = 1;
	g->map_count = 3; strlcpy(g->maps[0], "dm3", 24); strlcpy(g->maps[1], "dm2", 24); strlcpy(g->maps[2], "e1m2", 24);
	g->map_winner[0] = 1; strlcpy(g->map, "dm2", sizeof(g->map)); strlcpy(g->status, "7 MIN LEFT", sizeof(g->status));
	g->tournament = g->clans = true; strlcpy(g->event, "QWLEAGUE SEASON 2", sizeof(g->event));
	strlcpy(g->clan[0].name, "Black Book", 40); strlcpy(g->clan[0].tag, "BOOK", 16); g->clan[0].topcolor = 4;
	strlcpy(g->clan[1].name, "Slackers", 40); strlcpy(g->clan[1].tag, "SR", 16); g->clan[1].topcolor = 13;
	strlcpy(g->qtv, "1@se.qwleague.com:28000", sizeof(g->qtv));
	Ac_MockTeam(g, 1, a4, 4, 31);
	Ac_MockTeam(g, 2, b4, 4, 27);

	g = &out[1];
	memset(g, 0, sizeof(*g));
	g->id = -2; strlcpy(g->mode, "1ON1", sizeof(g->mode)); strlcpy(g->region, "eu", sizeof(g->region));
	g->started = now - 4 * 60; g->bestof = 3; g->map_index = 0; g->map_count = 1;
	strlcpy(g->maps[0], "aerowalk", 24); strlcpy(g->map, "aerowalk", sizeof(g->map)); strlcpy(g->status, "4 MIN LEFT", sizeof(g->status));
	Ac_MockTeam(g, 1, a1, 1, 14);
	Ac_MockTeam(g, 2, b1, 1, 11);
	return 2;
}

// ---------------------------------------------------------------------------
// the page

// The games on now as the page shows them: what came back, the examples on
// top when they're on (SCHEDULED GAMES reads them too, for its live banner).
// Rebuilt only when the snapshot changes — or every frame with the examples
// in, their frags drifting (dev).
const qwl_lives_t *Live_Games(void)
{
	static qwl_lives_t snap, all;
	static int gen = -1;
	static qbool mocked;
	int n;
	QWL_API_ActiveGames(&snap);
	if (snap.gen == gen && ac_mock == mocked && !ac_mock) return &all;
	gen = snap.gen; mocked = ac_mock;
	all = snap;
	if (!ac_mock || snap.state != QWL_LADDER_READY) return &all;
	n = Ac_Mock(all.items, QWL_LIVE_MAX);
	memcpy(all.items + n, snap.items, (QWL_LIVE_MAX - n) * sizeof(snap.items[0]));
	all.count = min(QWL_LIVE_MAX, snap.count + n);
	return &all;
}

static void Draw_Active(float dt)
{
	const qwl_lives_t *L = Live_Games();
	float w = WP(PROF_W), x0 = (CW - w) / 2, y0, y, e, old;
	int i;

	UI_ScrollStep(&ac_scroll, dt);
	y0 = BAR_H + WP(30) - ac_scroll.pos;
	ac_name_n = 0;

	// header, and how many are live
	e = HeaderIn(0, 0, 0.6f); old = PushAlpha(e);
	{
		qwl_text_t k = TLabel(WP(9), COL_ACCENT), t = THead(WP(40), COL_WHITE);
		k.track = 0.45f;
		UI_TextAt(x0, y0 + WP(8), k, "LIVE NOW");
		UI_TextAt(x0, y0 + WP(26) + WP(10) * (1 - e), t, "ACTIVE GAMES");
		UI_TextAt(x0, y0 + WP(78), TBody(WP(13), COL_FG_DIM), "The series being played right now. Watch any of them live, right here.");
		if (L->state == QWL_LADDER_READY && L->count) {
			qwl_text_t n = THead(WP(30), COL_WHITE), nl = TLabel(WP(8.5f), COL_FG_DIM);
			float pulse = 0.5f + 0.5f * (float)sin(curtime * 4);
			nl.track = 0.3f;
			UI_TextBox(Rect(x0, y0 + WP(28), w, 0), n, HA_RIGHT, VA_TOP, va("%d", L->count));
			UI_TextBox(Rect(x0, y0 + WP(28) + UI_CapHeight(n) + WP(8), w, 0), nl, HA_RIGHT, VA_TOP, L->count == 1 ? "GAME LIVE" : "GAMES LIVE");
			UI_Circle(x0 + w - UI_TextWidth(n, va("%d", L->count)) - WP(14), y0 + WP(28) + UI_CapHeight(n) / 2, WP(4), QWL_RGB(QWL_HEX_ACCENT, (int)(140 + 115 * pulse)));
		}
	}
	PopAlpha(old);
	y = y0 + WP(120);

	if (L->state != QWL_LADDER_READY && !L->count) {
		qwl_text_t t = TLabel(WP(11), L->state == QWL_LADDER_FAILED ? COL_LOSS : COL_FG_DIM);
		t.track = 0.3f;
		UI_TextBox(Rect(x0, y + WP(60), w, 0), t, HA_CENTER, VA_TOP, L->state == QWL_LADDER_FAILED ? va("ACTIVE GAMES UNAVAILABLE  -  %s", L->error) : "LOOKING FOR GAMES...");
		ac_scroll.max = 0;
		return;
	}
	if (!L->count) {
		// nothing live: say so, big, and the way to start one
		qwl_rect_t panel = Rect(x0, y, w, WP(260));
		qwl_text_t h = THead(WP(30), COL_WHITE), b = TBody(WP(13), COL_FG_DIM);
		e = HeaderIn(1, 0, 0.6f); old = PushAlpha(e);
		UI_NineSlice(panel, WP(14), "rr-surface-grad", 1.0f);
		UI_PicTint(Rect(panel.x + panel.w * 0.2f, panel.y - WP(60), panel.w * 0.6f, WP(300)), "glow-white", COL_ACCENT, 0.08f);
		UI_NineSlice(panel, WP(14), "rim-border", 0.8f);
		UI_TextBox(Rect(panel.x, panel.y + WP(64), panel.w, 0), h, HA_CENTER, VA_TOP, "NO GAMES RUNNING");
		UI_TextBox(Rect(panel.x, panel.y + WP(64) + UI_CapHeight(h) + WP(16), panel.w, 0), b, HA_CENTER, VA_TOP, "Nobody's mid-match right now. Queue up and be the first on the board.");
		UI_Button(HIT_AC_PLAY, Rect(panel.x + panel.w / 2 - WP(100), panel.y + WP(160), WP(200), WP(48)), BTN_PRIMARY, "FIND A MATCH", 0);
		PopAlpha(old);
		ac_scroll.max = 0;
		return;
	}

	for (i = 0; i < L->count; i++) {
		const qwl_live_t *g = &L->items[i];
		float rh = Ac_RowH(g), ce = Stagger(ViewClock(ac_t0), min(i, 8), 0.06f, 0.55f);
		if (y + rh > BAR_H && y < CH) {
			old = PushAlpha(ce);
			Ac_Row(Rect(x0, y + WP(14) * (1 - ce), w, rh), g, i);
			PopAlpha(old);
		}
		y += rh + WP(14);
	}
	ac_scroll.max = max(0.0f, y + ac_scroll.pos + WP(20) - PAGE_BOTTOM);
	Draw_ScrollShade(&ac_scroll, 0, CW);
}

static void Active_Enter(void)
{
	ac_t0 = UI_Now();
	UI_ScrollReset(&ac_scroll);
}

static qbool Active_Click(int id)
{
	if (id >= HIT_AC_WATCH0 && id <= HIT_AC_WATCH_LAST) {
		// into the broadcast, here in the client
		if (ac_qtv[id - HIT_AC_WATCH0][0]) {
			Cbuf_AddText(va("qtvplay %s\n", ac_qtv[id - HIT_AC_WATCH0]));
			UI_Sound(QWL_SND_CONFIRM);
		}
	}
	else if (id >= HIT_AC_NAME0 && id <= HIT_AC_NAME_LAST) Profile_Open(ac_names[id - HIT_AC_NAME0]);
	else if (id == HIT_AC_PLAY) Page_Go(TAB_PLAY);
	else if (id >= HIT_AC_ROW0 && id <= HIT_AC_ROW_LAST) { /* the row: its parts act, the ground doesn't */ }
	else return false;
	return true;
}

static void Active_Hover(int id)
{
	if (id >= HIT_AC_NAME0 && id <= HIT_AC_NAME_LAST) Prefetch_Player(ac_names[id - HIT_AC_NAME0]);
}

static void Active_Prefetch(void)
{
	static qwl_lives_t l;
	QWL_API_ActiveGames(&l);
}

// qwl_mock_live [0|1]: example live games atop the page
static qbool Active_Command(const char *name)
{
	if (strcmp(name, "qwl_mock_live")) return false;
	ac_mock = Cmd_Argc() > 1 ? atoi(Cmd_Argv(1)) != 0 : !ac_mock;
	return true;
}

static void Active_Persist(qwl_persist_t *p)
{
	PERSIST(p, ac_mock);
	PERSIST(p, ac_scroll);
}

const qwl_page_t page_active = { .draw = Draw_Active, .enter = Active_Enter, .click = Active_Click, .scroll = &ac_scroll,
                                 .hover = Active_Hover, .prefetch = Active_Prefetch, .command = Active_Command,
                                 .persist = Active_Persist };

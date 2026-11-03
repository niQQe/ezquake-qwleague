/*
QWLeague screen — ACTIVE GAMES: the series being played right now, a row a
game, read like Recent games: its mode in its colour, the two sides (each
one's players by points, on slips), then the series' maps, a shot each with
its board on it — the finished ones as they ended, the live one lit with its
clock and the frags so far, the rest to come, faint. Under the pointer a game
offers WATCH LIVE at its right; pressed, its broadcast plays in here (QTV).
Refreshed every few seconds. qwl_mock_live puts examples on top (dev).
*/

#include "qwl_match.h"

#define AC_NAMES 96   // pressable player names on screen

enum {
	HIT_AC_ROW0 = QWL_HITS_ACTIVE, HIT_AC_ROW_LAST = HIT_AC_ROW0 + QWL_LIVE_MAX - 1,   // a game: pressed, watched (its broadcast)
	HIT_AC_NAME0, HIT_AC_NAME_LAST = HIT_AC_NAME0 + AC_NAMES - 1,
	HIT_AC_PLAY
};

#define AC_PAD     WP(14)
#define AC_SIDE_W  WP(380)
#define AC_TO_COME 0.35f     // a map to come: its shot this faint
#define AC_WATCH_W WP(340)   // the row under the pointer: WATCH LIVE at its right, the row darkening in from its edge over this...
#define AC_WATCH_PX WP(26)   // ...the words this big
#define AC_HEAD_H  WP(40)    // a side: its name and score...
#define AC_SLIP_H  WP(34)    // ...then a player a slip, this tall...
#define AC_SLIP_GAP WP(4)    // ...this far apart

static qwl_scroll_t ac_scroll;
TRANSIENT static double       ac_t0 = -10;
#ifdef QWL_HOT
static qbool        ac_mock = true;                // qwl_mock_live: example games on top (the dev client shows them from the start)
#else
static qbool        ac_mock;                       // qwl_mock_live: example games on top (dev)
#endif
TRANSIENT static char         ac_qtv[QWL_LIVE_MAX][96];      // row slot -> its stream
TRANSIENT static int          ac_row_names[QWL_LIVE_MAX][2]; // the name slots a row drew last frame [first, end)
TRANSIENT static char         ac_names[AC_NAMES][40];
TRANSIENT static int          ac_name_n;


static int Ac_Name(const char *username)
{
	if (!username[0] || ac_name_n >= AC_NAMES) return -1;
	strlcpy(ac_names[ac_name_n], username, sizeof(ac_names[0]));
	return ac_name_n++;
}

// A side's colours (SideLight / SideSwatch): the clans' kits when both have
// one and they differ, else red / blue (as Recent games).
static int Ac_Kit(const qwl_live_t *g, int team)
{
	return g->clans && team >= 1 && SideKits(g->clan[0].topcolor, g->clan[1].topcolor) ? g->clan[team - 1].topcolor : -1;
}

static color_t Ac_Bright(const qwl_live_t *g, int team)
{
	return SideLight(team, Ac_Kit(g, team), 255);
}

static color_t Ac_Fill(const qwl_live_t *g, int team)
{
	return SideSwatch(team, Ac_Kit(g, team), 255);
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

static float Ac_SideH(const qwl_live_t *g, int team)
{
	return AC_HEAD_H + Ac_SideCount(g, team) * (AC_SLIP_H + AC_SLIP_GAP) + WP(6);
}

static int Ac_NameHit(const char *username)
{
	int slot = Ac_Name(username);
	return slot >= 0 ? HIT_AC_NAME0 + slot : -1;
}

// A map of the series' board (Draw_ShotBoard): the live one's frags so far,
// a played one's as it ended (the players who've a figure on it); the sides'
// totals over the players past a duel, the clans' tags beside them, the sides
// in their kits.
static void Ac_Board(const qwl_live_t *g, int mi, qwl_shotboard_t *b, qwl_shotline_t *lines)
{
	qbool live = mi == g->map_index, k1, k2;
	int k;
	memset(b, 0, sizeof(*b));
	for (k = 0; k < g->player_count; k++) {
		const qwl_live_player_t *p = &g->players[k];
		int f = live ? p->frags : mi < QWL_FEED_MAPS ? p->map_frags[mi] : -1;
		if (f < 0) continue;
		lines[b->n].who = lines[b->n].username = p->username;
		lines[b->n].frags = f;
		lines[b->n].team = p->team;
		b->n++;
	}
	b->lines = lines;
	b->frags[0] = live ? Ac_Frags(g, 1, &k1) : g->map_score[mi][0];
	b->frags[1] = live ? Ac_Frags(g, 2, &k2) : g->map_score[mi][1];
	b->winner = live ? 0 : g->map_winner[mi];
	b->sides = g->player_count > 2;
	if (g->clans) for (k = 0; k < 2; k++) b->side_name[k] = g->clan[k].tag;   // raw: Draw_ShotBoard reads it plain
	for (k = 0; k < 3; k++) {
		b->swatch[k] = Ac_Fill(g, k);
		b->light[k] = Ac_Bright(g, k);
	}
	b->hit = Ac_NameHit;
}

// A row's height: its sides', or what its biggest board needs.
static float Ac_RowH(const qwl_live_t *g)
{
	qwl_shotline_t lines[QWL_FEED_PLAYERS];
	qwl_shotboard_t b;
	float sides = 2 * AC_PAD + WP(32) + Ac_SideH(g, 1) + WP(10) + Ac_SideH(g, 2), shots = 0, h;
	int k;
	for (k = 0; k < g->map_count && k < QWL_FEED_MAPS; k++) {
		Ac_Board(g, k, &b, lines);
		h = ShotBoardH(&b);
		shots = max(shots, h);
	}
	h = 2 * AC_PAD + SHOT_TOP + shots + WP(24);
	return max(max(WP(250), sides), h);
}

// ---------------------------------------------------------------------------
// a row

// A side, open on the row (no box of its own): its name in its colour — a
// clan's tag on its kit before it — and its series score at the end; then its
// players, the most points first, each on a slip
// (UI_PlayerSlip, as Recent games' players): portrait, name (to their
// profile), their tier's badge and their points in its colour. Their frags
// are the maps' (on the shots), not here.
static float Ac_Side(float x0, float y, float w, const qwl_live_t *g, int team)
{
	const qwl_live_player_t *by[QWL_FEED_PLAYERS];
	qbool leads = g->score[team - 1] > g->score[2 - team];
	qwl_text_t nt = THead(WP(18), Ac_Bright(g, team)), st = TS(F_DISPLAY, WP(28), 0.02f, leads ? COL_WHITE : COL_FG_DIM);
	const char *name = g->clans ? g->clan[team - 1].name : team == 1 ? "RED" : "BLUE", *sc = va("%d", g->score[team - 1]);
	float cy = y + AC_HEAD_H / 2 - WP(3), x = x0, sw = UI_TextWidth(st, sc), sy;
	int k, j, n = 0;
	nt.track = 0.06f;

	UI_TextAt(x0 + w - sw, cy - UI_CapHeight(st) / 2, st, sc);
	if (g->clans) {
		qwl_rect_t tile = Rect(x, cy - WP(11), WP(40), WP(22));
		UI_Card(tile, Ac_Fill(g, team));
		UI_TextBox(tile, TLabel(WP(9), COL_WHITE), HA_CENTER, VA_MIDDLE, QwPlain(g->clan[team - 1].tag));
		x += WP(50);
	}
	UI_TextFit(x, cy - UI_CapHeight(nt) / 2, nt, x0 + w - WP(16) - sw - x, UI_Upper(QwPlain(name)));

	for (k = 0; k < g->player_count; k++) {   // its players, the most points first
		const qwl_live_player_t *p = &g->players[k];
		if (p->team != team) continue;
		for (j = n++; j > 0 && by[j - 1]->elo < p->elo; j--) by[j] = by[j - 1];
		by[j] = p;
	}
	sy = y + AC_HEAD_H;
	for (k = 0; k < n; k++, sy += AC_SLIP_H + AC_SLIP_GAP) {
		const qwl_live_player_t *p = by[k];
		qwl_rect_t slip = Rect(x0, sy, w, AC_SLIP_H);
		int hit = Ac_NameHit(p->username), ti = TierByElo(p->elo);
		qbool hot = hit >= 0 && UI_Hover() == hit;
		float av = slip.h - WP(8), scy = slip.y + slip.h / 2, nx = slip.x + WP(4) + av + WP(10), ew, bs = WP(18), nw;
		qwl_text_t pn = THead(WP(14), hot ? COL_ACCENT_HOT : COL_WHITE), et = TS(F_DISPLAY, WP(14), 0.02f, QWL_RGB(tiers[ti].hex, 255));
		const char *es = p->elo ? va("%d", p->elo) : "-";
		UI_PlayerSlip(slip, false);
		UI_Avatar(Rect(slip.x + WP(4), scy - av / 2, av, av), p->avatar[0] ? p->avatar : NULL, 1.0f);
		ew = UI_TextWidth(et, es);
		UI_TextAt(slip.x + slip.w - WP(12) - ew, scy - UI_CapHeight(et) / 2, et, es);
		if (p->elo) Draw_TierBadge(Rect(slip.x + slip.w - WP(12) - ew - WP(8) - bs, scy - bs / 2, bs, bs), ti, false);
		nw = UI_TextWidth(pn, p->username);
		nw = min(nw, slip.x + slip.w - WP(12) - ew - WP(16) - bs - nx);
		UI_TextFit(nx, scy - UI_CapHeight(pn) / 2, pn, nw, QwPlain(p->username));
		if (hit >= 0) UI_Region(hit, Rect(nx - WP(4), slip.y, nw + WP(8), slip.h));
	}
	return Ac_SideH(g, team);
}

// The map in progress, as Recent games shows a map: its shot, its board on it
// (the frags so far); LIVE pulsing before its name, the server's clock at its
// right, its edge in the accent, breathing.
static void Ac_LiveCard(qwl_rect_t c, const qwl_live_t *g)
{
	qwl_shotline_t lines[QWL_FEED_PLAYERS];
	qwl_shotboard_t b;
	qwl_text_t mn = TLabel(WP(10), QWL_RGB(HEX_WHITE, 230)), ct = TLabel(WP(9), QWL_RGB(HEX_WHITE, 200));
	float pulse = 0.5f + 0.5f * (float)sin(UI_AnimTime() * 4), lw, cw;
	const char *clock = g->status[0] ? UI_Upper(g->status) : "STARTING";
	mn.track = 0.3f; ct.track = 0.25f;
	Draw_MapShot(c, g->map[0] ? g->map : "", NULL);
	lw = UI_LiveBadge(c.x + WP(12), c.y + WP(8), WP(18));
	cw = UI_TextWidth(ct, clock);
	Draw_ShadowText(c.x + WP(12) + lw + WP(10), c.y + WP(12), mn, c.w - lw - cw - WP(48), g->map[0] ? UI_Upper(g->map) : "WARMING UP");
	Draw_ShadowText(c.x + c.w - WP(14) - cw, c.y + WP(13), ct, cw, clock);
	Ac_Board(g, g->map_index, &b, lines);
	Draw_ShotBoard(c, &b, true);
	UI_NineSliceTint(c, WP(8), "rim-white", COL_ACCENT, 0.5f + 0.3f * pulse);
}

// A map of the series that isn't the live one, as Recent games shows it:
// played, its shot with its board on it as it ended; to come, its shot faint
// (the map the vote drew; MAP n till it's known), TO COME over it.
static void Ac_MapCard(qwl_rect_t c, const qwl_live_t *g, int i)
{
	if (i < g->map_count && g->map_winner[i]) {
		qwl_shotline_t lines[QWL_FEED_PLAYERS];
		qwl_shotboard_t b;
		Ac_Board(g, i, &b, lines);
		Draw_MapShot(c, g->maps[i], UI_Upper(g->maps[i]));
		Draw_ShotBoard(c, &b, true);
	}
	else {
		const char *map = i < g->map_count ? g->maps[i] : "";
		float old = PushAlpha(AC_TO_COME);
		Draw_MapShot(c, map, map[0] ? UI_Upper(map) : va("MAP %d", i + 1));
		PopAlpha(old);
		UI_TextBox(c, TLabel(WP(8.5f), COL_FG_DIM), HA_CENTER, VA_MIDDLE, "TO COME");
	}
}

// The row under the pointer (k: how far it's come): at its right, the row
// darkening in from its edge, the play mark and WATCH LIVE, centred on its
// height, sliding in from the left as the flow's modals say what's coming
// (ENTERING GAME: QWL_ENTER_SLIDE); no broadcast, said, quieter.
static void Ac_WatchPrompt(qwl_rect_t r, const qwl_live_t *g, float k)
{
	qbool can = g->qtv[0] != 0;
	const char *what = can ? "WATCH LIVE" : "NO BROADCAST";
	qwl_text_t t = THead(AC_WATCH_PX, can ? COL_WHITE : COL_FG_DIM);
	float e = EaseOutCubic(k), cy = r.y + r.h / 2, ic = AC_WATCH_PX * 0.8f, tw, x, o;
	if (e <= 0.01f) return;
	t.track = 0.06f;
	tw = UI_TextWidth(t, what);
	UI_WashRight(RInset(r, 1), QWL_RADIUS_SOFT, COL_BLACK, 0.85f * e, AC_WATCH_W);   // inside the row's edge, its corners kept
	o = PushAlpha(e);
	x = r.x + r.w - WP(36) - tw - (can ? ic + WP(14) : 0) - QWL_ENTER_SLIDE * (1 - e);
	if (can) {
		UI_PicTint(Rect(x, cy - ic / 2, ic, ic), "icon-play", COL_ACCENT, 1.0f);
		x += ic + WP(14);
	}
	UI_TextAt(x, cy - UI_CapHeight(t) / 2, t, what);
	PopAlpha(o);
}

static void Ac_Row(qwl_rect_t r, const qwl_live_t *g, int slot)
{
	int id = HIT_AC_ROW0 + slot, games = max(max(g->bestof, g->map_count), g->map_index + 1), k, hv = UI_Hover();
	// under the pointer while it's on the row or one of its names (numbered the
	// same way every frame, so last frame's range holds)
	qbool on = hv == id || (hv >= HIT_AC_NAME0 + ac_row_names[slot][0] && hv < HIT_AC_NAME0 + ac_row_names[slot][1]);
	float kh = UI_EaseK(id, on), x, y, mw, gap = WP(8);
	const char *mode = g->mode;
	qwl_rect_t side = Rect(r.x + AC_PAD, r.y + AC_PAD, AC_SIDE_W, r.h - 2 * AC_PAD), strip;
	UI_GrowBeginK(r, on ? 1.0f : 0.0f);   // ...and all of it grows a little
	strlcpy(ac_qtv[slot], g->id > 0 ? g->qtv : "", sizeof(ac_qtv[0]));   // an example's stream is made up: pressed, its host's lookup would hold the frame for seconds
	ac_row_names[slot][0] = ac_name_n;
	UI_Region(id, r);   // first: its names, drawn on it, win over it

	UI_Box(r, COL_ROW);   // the box every page's rows are
	UI_WashLeft(r, QWL_RADIUS_SOFT, COL_ACCENT, 0.06f, r.w * 0.4f);   // live: the accent, faintly

	// what it is: MODE - BEST OF n - how long it's been going - where, the
	// event in gold for a fixture
	{
		int mi = Match_ModeIndex(mode);
		qwl_text_t md = THead(WP(19), Match_ModeColorOf(mode)), dim = TLabel(WP(8.5f), COL_FG_DIM), ev = TLabel(WP(9), COL_GOLD);
		float ml = side.y + WP(4) + UI_CapHeight(md) / 2, mx = side.x;
		int mins = g->started > 0 ? (int)(((double)time(NULL) - g->started) / 60) : -1;
		const char *len = g->bestof > 1 ? (g->fixed ? va("GAME OF %d  -  ", g->bestof) : va("BEST OF %d  -  ", g->bestof)) : "";
		const char *name = mi >= 0 ? UI_Upper(qwl_modes[mi].label) : UI_Upper(mode);
		md.track = 0.08f; dim.track = 0.25f; ev.track = 0.3f;
		if (g->tournament) mx += UI_TextAt(mx, ml - UI_CapHeight(ev) / 2, ev, g->event[0] ? g->event : "TOURNAMENT") + WP(12);
		mx += UI_TextAt(mx, ml - UI_CapHeight(md) / 2, md, g->prac ? va("%s PRACTICE", name) : name) + WP(12);
		UI_TextAt(mx, ml - UI_CapHeight(dim) / 2, dim, va("%s%s%s", len, mins >= 0 ? va("%d MIN  -  ", mins) : "", UI_Upper(g->region)));
	}
	y = side.y + WP(32);
	y += Ac_Side(side.x, y, side.w, g, 1) + WP(10);
	Ac_Side(side.x, y, side.w, g, 2);

	// the series, a map a card in its order (Recent games' look): the live one
	// lit, its frags so far; the played ones as they ended; the rest to come.
	// Over it all at the right, the row under the pointer, WATCH LIVE
	strip = Rect(side.x + side.w + AC_PAD, side.y, r.x + r.w - AC_PAD - (side.x + side.w + AC_PAD), side.h);
	games = min(games, QWL_FEED_MAPS);
	mw = (strip.w - gap * (games - 1)) / games;
	for (k = 0, x = strip.x; k < games; k++, x += mw + gap) {
		qwl_rect_t c = Rect(x, strip.y, mw, strip.h);
		if (k == g->map_index) Ac_LiveCard(c, g);
		else Ac_MapCard(c, g, k);
	}
	Ac_WatchPrompt(r, g, kh);
	ac_row_names[slot][1] = ac_name_n;
	UI_GrowEnd();
}

// ---------------------------------------------------------------------------
// examples (qwl_mock_live)

// A side of an example: its players, their frags on the live map drifting,
// on each map already played a figure (the map's winners ahead); then each
// played map's totals (the maps' winners set first).
static void Ac_MockTeam(qwl_live_t *g, int team, const char *const *names, int n, int base_frags)
{
	static const char *avatars[] = { "avatar-113", "avatar-7", "", "avatar-42" };
	int i, k;
	for (i = 0; i < n && g->player_count < QWL_FEED_PLAYERS; i++) {
		qwl_live_player_t *p = &g->players[g->player_count++];
		strlcpy(p->username, names[i], sizeof(p->username));
		strlcpy(p->avatar, avatars[i % 4], sizeof(p->avatar));
		p->team = team;
		p->elo = 1520 + (i * 173 + team * 61) % 380;
		p->frags = base_frags - i * 3 + (int)(4 * sin(curtime * 0.3 + i + team));
		for (k = 0; k < QWL_FEED_MAPS; k++) {
			p->map_frags[k] = k < g->map_count && g->map_winner[k] ? base_frags - i * 3 + k * 2 + (g->map_winner[k] == team ? 6 : 0) : -1;
			if (p->map_frags[k] >= 0) g->map_score[k][team - 1] += p->map_frags[k];
		}
	}
}

static int Ac_Mock(qwl_live_t *out, int cap)
{
	static const char *a4[] = { "Javve", "Milton", "wimpeeh", "sae" }, *b4[] = { "razor", "ParadokS", "Grisling", "Zero" };
	static const char *a1[] = { "eQu" }, *b1[] = { "bernkaoch" }, *a2[] = { "Splash", "Kream" }, *b2[] = { "Ake", "Dirtbox" };
	double now = (double)time(NULL);
	qwl_live_t *g;
	if (cap < 3) return 0;
	g = &out[0];
	memset(g, 0, sizeof(*g));
	g->id = -1; strlcpy(g->mode, "4ON4", sizeof(g->mode)); strlcpy(g->region, "eu", sizeof(g->region));
	g->started = now - 31 * 60; g->bestof = 3; g->score[0] = 1; g->score[1] = 0; g->map_index = 1;
	g->map_count = 3; strlcpy(g->maps[0], "dm3", sizeof(g->maps[0])); strlcpy(g->maps[1], "dm2", sizeof(g->maps[0])); strlcpy(g->maps[2], "e1m2", sizeof(g->maps[0]));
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
	strlcpy(g->maps[0], "aerowalk", sizeof(g->maps[0])); strlcpy(g->map, "aerowalk", sizeof(g->map)); strlcpy(g->status, "4 MIN LEFT", sizeof(g->status));
	Ac_MockTeam(g, 1, a1, 1, 14);
	Ac_MockTeam(g, 2, b1, 1, 11);

	g = &out[2];
	memset(g, 0, sizeof(*g));
	g->id = -3; strlcpy(g->mode, "2ON2", sizeof(g->mode)); strlcpy(g->region, "eu", sizeof(g->region));
	g->started = now - 17 * 60; g->bestof = 3; g->score[0] = 1; g->score[1] = 1; g->map_index = 2; g->map_count = 3;
	strlcpy(g->maps[0], "dm4", sizeof(g->maps[0])); strlcpy(g->maps[1], "dm6", sizeof(g->maps[0])); strlcpy(g->maps[2], "ztndm3", sizeof(g->maps[0]));
	g->map_winner[0] = 2; g->map_winner[1] = 1; strlcpy(g->map, "ztndm3", sizeof(g->map)); strlcpy(g->status, "2 MIN LEFT", sizeof(g->status));
	Ac_MockTeam(g, 1, a2, 2, 22);
	Ac_MockTeam(g, 2, b2, 2, 24);
	return 3;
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
	if (id >= HIT_AC_ROW0 && id <= HIT_AC_ROW_LAST) {   // a game: into its broadcast, here in the client
		if (ac_qtv[id - HIT_AC_ROW0][0]) {
			Cbuf_AddText(va("qtvplay %s\n", ac_qtv[id - HIT_AC_ROW0]));
			UI_Sound(QWL_SND_CONFIRM);
		}
	}
	else if (id >= HIT_AC_NAME0 && id <= HIT_AC_NAME_LAST) Profile_Open(ac_names[id - HIT_AC_NAME0]);
	else if (id == HIT_AC_PLAY) Page_Go(TAB_PLAY);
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

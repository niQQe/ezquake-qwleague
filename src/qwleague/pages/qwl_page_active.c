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
#include "qwl_page_mocks.h"

#define AC_NAMES 96   // pressable player names on screen

enum {
	HIT_AC_ROW0 = QWL_HITS_ACTIVE, HIT_AC_ROW_LAST = HIT_AC_ROW0 + QWL_LIVE_MAX - 1,   // a game: pressed, watched (its broadcast)
	HIT_AC_NAME0, HIT_AC_NAME_LAST = HIT_AC_NAME0 + AC_NAMES - 1,
	HIT_AC_PLAY,
	HIT_AC_BACK0, HIT_AC_BACK_LAST = HIT_AC_BACK0 + QWL_LIVE_MAX - 1,   // a game's maps slid back (its reel's arrows)...
	HIT_AC_ON0, HIT_AC_ON_LAST = HIT_AC_ON0 + QWL_LIVE_MAX - 1          // ...and on
};
typedef char ac_hits_fit[(int)HIT_AC_ON_LAST < (int)QWL_HITS_SCHEDULE ? 1 : -1];   // its ids stay under the next range's

#define AC_PAD     WP(14)
#define AC_SIDE_W  WP(380)
#define AC_TO_COME 0.35f     // a map to come: its shot this faint
#define AC_WATCH_PX WP(26)   // the row under the pointer: WATCH LIVE over its live map, this big at most
#define AC_HEAD_H  WP(40)    // a side: its name and score...
#define AC_SLIP_H  WP(34)    // ...then a player a slip, this tall...
#define AC_SLIP_GAP WP(4)    // ...this far apart

static qwl_scroll_t ac_scroll;
TRANSIENT static double       ac_t0 = -10;
static qbool        ac_mock;                       // qwl_mock_live: example games on top (dev; off: the real feed alone)
TRANSIENT static char         ac_qtv[QWL_LIVE_MAX][96];      // row slot -> its stream
TRANSIENT static int          ac_row_names[QWL_LIVE_MAX][2]; // the name slots a row drew last frame [first, end)
TRANSIENT static qwl_reel_t   ac_reel[QWL_LIVE_MAX];         // a row's maps, SHOT_REEL_SHOWN at a time...
TRANSIENT static int          ac_reel_live[QWL_LIVE_MAX];    // ...kept on its live map, this one last frame
TRANSIENT static char         ac_name_buf[AC_NAMES][QWL_NAME_LEN];
TRANSIENT static qwl_names_t  ac_names = { "pressable names (AC_NAMES)", HIT_AC_NAME0, AC_NAMES, ac_name_buf, 0 };
TRANSIENT static qwl_lives_t  ac_snap, ac_all;             // the API's snapshot (the prefetch's too); the games shown (Live_Games)
TRANSIENT static int          ac_all_gen = -1;            // ...ac_all made from this gen of it...
TRANSIENT static qbool        ac_all_mocked;              // ...with the examples or not

// A side's frags on the map in progress (players not reported yet count 0).
static int Ac_Frags(const qwl_live_t *g, int team)
{
	int k, sum = 0;
	for (k = 0; k < g->player_count; k++)
		if (g->players[k].team == team && g->players[k].frags >= 0) sum += g->players[k].frags;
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
	return Names_Hit(&ac_names, username);
}

// A map of the series' board (Draw_ShotBoard): the live one's frags so far,
// a played one's as it ended (the players who've a figure on it); the sides'
// totals over the players past a duel, the clans' tags beside them, the sides
// in their kits. mi < QWL_FEED_MAPS.
static void Ac_Board(const qwl_live_t *g, int mi, qwl_shotboard_t *b, qwl_shotline_t *lines)
{
	qbool live = mi == g->map_index;
	int k, n = 0;
	for (k = 0; k < g->player_count; k++) {
		const qwl_live_player_t *p = &g->players[k];
		int f = live ? p->frags : p->map_frags[mi];
		if (f < 0) continue;
		lines[n].who = lines[n].username = p->username;
		lines[n].frags = f;
		lines[n].team = p->team;
		n++;
	}
	ShotBoard_Init(b, lines, n, live ? Ac_Frags(g, 1) : g->map_score[mi][0], live ? Ac_Frags(g, 2) : g->map_score[mi][1],
	               live ? 0 : g->map_winner[mi], g->player_count > 2, Ac_NameHit);
	ShotBoard_Sides(b, g->clans ? g->clan[0].tag : NULL, g->clans ? g->clan[1].tag : NULL,   // raw: Draw_ShotBoard reads them as QW text
	                g->clans ? g->clan : NULL);
}

// A row's boards, built once a frame (its height and its cards read them):
// each map of the series shown — played, live, to come.
typedef struct {
	int games;
	qwl_shotboard_t b[QWL_FEED_MAPS];
	qwl_shotline_t lines[QWL_FEED_MAPS][QWL_FEED_PLAYERS];
} ac_boards_t;

static void Ac_Boards(const qwl_live_t *g, ac_boards_t *B)
{
	int k;
	B->games = max(max(g->bestof, g->map_count), g->map_index + 1);
	B->games = min(B->games, QWL_FEED_MAPS);
	for (k = 0; k < B->games; k++) Ac_Board(g, k, &B->b[k], B->lines[k]);
}

// A row's height: its sides', or what its biggest played board needs.
static float Ac_RowH(const qwl_live_t *g, const ac_boards_t *B)
{
	float sides = 2 * AC_PAD + WP(32) + Ac_SideH(g, 1) + WP(10) + Ac_SideH(g, 2), shots = 0, h;
	int k;
	for (k = 0; k < g->map_count && k < B->games; k++) {
		h = ShotBoardH(&B->b[k]);
		shots = max(shots, h);
	}
	h = 2 * AC_PAD + SHOT_TOP + shots + WP(24);
	return max(max(WP(250), sides), h);
}

// ---------------------------------------------------------------------------
// a row

// A side, open on the row (no box of its own): its name in its colour (a
// fixture's in white: its clan's tag carries the kit) — the tag on its kit
// before it — and its series score at the end; then its players, the most
// points first, each on a slip (UI_PlayerSlip, as Recent games' players):
// portrait, name (to their profile), their tier's badge and their points in
// its colour (not in a tournament's game: it isn't the ladder's). Their frags
// are the maps' (on the shots), not here.
static float Ac_Side(float x0, float y, float w, const qwl_live_t *g, int team)
{
	const qwl_live_player_t *by[QWL_FEED_PLAYERS];
	qbool leads = g->score[team - 1] > g->score[2 - team];
	int top1 = g->clan[0].topcolor, top2 = g->clan[1].topcolor;
	qwl_text_t nt = TName(WP(18), g->tournament ? COL_WHITE : SideLightOf(g->clans, top1, top2, team, 255));   // (a clan's name as written)
	qwl_text_t st = TS(F_DISPLAY, WP(28), 0.02f, leads ? COL_WHITE : COL_FG_DIM);
	const char *name = g->clans ? g->clan[team - 1].name : team == 1 ? "RED" : "BLUE", *sc = va("%d", g->score[team - 1]);
	float cy = y + AC_HEAD_H / 2 - WP(3), x = x0, sw = UI_TextWidth(st, sc), sy;
	int k, j, n = 0;
	nt.track = 0.06f;

	UI_TextAt(x0 + w - sw, cy - UI_CapHeight(st) / 2, st, sc);
	if (g->clans) {
		qwl_rect_t tile = Rect(x, cy - WP(11), WP(40), WP(22));
		Draw_ClanTag(tile, g->clan, team);
		x += WP(50);
	}
	UI_TextFit(x, cy - UI_CapHeight(nt) / 2, nt, x0 + w - WP(16) - sw - x, QwPlain(name));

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
		float av = slip.h - WP(8), scy = slip.y + slip.h / 2, nx = slip.x + WP(4) + av + WP(10), bs = WP(18), nw;
		float end = slip.x + slip.w - WP(12);   // (the name's room ends here; the points and the tier take theirs off it)
		qwl_text_t pn = THead(WP(14), hot ? COL_ACCENT_HOT : COL_WHITE), et = TS(F_DISPLAY, WP(14), 0.02f, QWL_RGB(tiers[ti].hex, 255));
		UI_PlayerSlip(slip, false);
		UI_Avatar(Rect(slip.x + WP(4), scy - av / 2, av, av), p->avatar[0] ? p->avatar : NULL, 1.0f);
		if (!g->tournament) {   // the ladder's points and tier (a tournament's game isn't the ladder's: none)
			const char *es = p->elo ? va("%d", p->elo) : "-";
			float ew = UI_TextWidth(et, es);
			UI_TextAt(end - ew, scy - UI_CapHeight(et) / 2, et, es);
			if (p->elo) Draw_TierBadge(Rect(end - ew - WP(8) - bs, scy - bs / 2, bs, bs), ti, false);
			end -= ew + bs;
		}
		nw = UI_TextWidth(pn, p->username);
		nw = min(nw, end - WP(16) - nx);
		UI_TextFit(nx, scy - UI_CapHeight(pn) / 2, pn, nw, QwPlain(p->username));
		if (hit >= 0) UI_Region(hit, Rect(nx - WP(4), slip.y, nw + WP(8), slip.h));
	}
	return Ac_SideH(g, team);
}

// The map in progress, as Recent games shows a map: its shot, its board on it
// (the frags so far); LIVE pulsing before its name, the server's clock at its
// right, its edge in the accent, breathing.
static void Ac_LiveCard(qwl_rect_t c, const qwl_live_t *g, const qwl_shotboard_t *b)
{
	qwl_text_t mn = TLabel(WP(10), QWL_RGB(HEX_WHITE, 230)), ct = TLabel(WP(9), QWL_RGB(HEX_WHITE, 200));
	float lw, cw;
	const char *clock = g->status[0] ? UI_Upper(g->status) : "STARTING";
	mn.track = 0.3f; ct.track = 0.25f;
	Draw_MapShot(c, g->map[0] ? g->map : "", NULL);
	lw = UI_LiveBadge(c.x + WP(12), c.y + WP(8), WP(18));
	cw = UI_TextWidth(ct, clock);
	Draw_ShadowText(c.x + WP(12) + lw + WP(10), c.y + WP(12), mn, c.w - lw - cw - WP(48), g->map[0] ? UI_Upper(g->map) : "WARMING UP");
	Draw_ShadowText(c.x + c.w - WP(14) - cw, c.y + WP(13), ct, cw, clock);
	Draw_ShotBoard(c, b, true);
	UI_NineSliceTint(c, WP(8), "rim-white", COL_ACCENT, 0.5f + 0.3f * UI_PulseK());
}

// A map of the series that isn't the live one, as Recent games shows it:
// played, its shot with its board on it as it ended; to come, its shot faint
// (the map the vote drew; MAP n till it's known), TO COME over it.
static void Ac_MapCard(qwl_rect_t c, const qwl_live_t *g, int i, const qwl_shotboard_t *b)
{
	if (i < g->map_count && g->map_winner[i]) {
		Draw_MapShot(c, g->maps[i], UI_Upper(g->maps[i]));
		Draw_ShotBoard(c, b, true);
	}
	else {
		const char *map = i < g->map_count ? g->maps[i] : "";
		float old = PushAlpha(AC_TO_COME);
		Draw_MapShot(c, map, map[0] ? UI_Upper(map) : va("MAP %d", i + 1));
		PopAlpha(old);
		UI_TextBox(c, TLabel(WP(8.5f), COL_FG_DIM), HA_CENTER, VA_MIDDLE, "TO COME");
	}
}

// The row under the pointer (k: how far it's come): over its live map, c, the
// shot darkening, the play mark and WATCH LIVE centred on it (made smaller to
// fit a narrow card), sliding in from the left as the flow's modals say
// what's coming (ENTERING GAME: QWL_ENTER_SLIDE); no broadcast, said, quieter.
static void Ac_WatchPrompt(qwl_rect_t c, const qwl_live_t *g, float k)
{
	qbool can = g->qtv[0] != 0;
	const char *what = can ? "WATCH LIVE" : "NO BROADCAST";
	qwl_text_t t = THead(AC_WATCH_PX, can ? COL_WHITE : COL_FG_DIM);
	float e = EaseOutCubic(k), cy = c.y + c.h / 2, ic, tw, x, o, all;
	if (e <= 0.01f) return;
	t.track = 0.06f;
	ic = t.px * 0.8f;
	all = UI_TextWidth(t, what) + (can ? ic + WP(14) : 0);
	if (all > c.w - WP(40)) t.px *= (c.w - WP(40)) / all;   // a narrow card: smaller, inside it
	ic = t.px * 0.8f;
	tw = UI_TextWidth(t, what);
	all = tw + (can ? ic + WP(14) : 0);
	UI_NineSliceTint(c, WP(8), "rr-white", COL_BLACK, 0.72f * e);   // the shot darkened, its corners kept
	o = PushAlpha(e);
	x = c.x + (c.w - all) / 2 - QWL_ENTER_SLIDE * (1 - e);
	if (can) {
		UI_PicTint(Rect(x, cy - ic / 2, ic, ic), "icon-play", COL_ACCENT, 1.0f);
		x += ic + WP(14);
	}
	UI_TextAt(x, cy - UI_CapHeight(t) / 2, t, what);
	PopAlpha(o);
}

// A game's maps, SHOT_REEL_SHOWN at a time: its reel's window round the
// live one, kept on it as the series moves on (between, slid by hand).
static void Ac_Reel(int slot, const qwl_live_t *g, const ac_boards_t *B, float dt)
{
	ShotReel_Step(&ac_reel[slot], g->id, B->games, g->map_index, dt);
	if (ac_reel_live[slot] != g->map_index) {   // the live map moved on: the window follows it
		ac_reel_live[slot] = g->map_index;
		ShotReel_Show(&ac_reel[slot], g->map_index);
	}
}

// The maps as a game's reel shows them (Ac_Reel's), its arrows over them.
static void Ac_Strip(qwl_rect_t strip, const qwl_live_t *g, int slot, const ac_boards_t *B, float kh)
{
	const qwl_reel_t *rl = &ac_reel[slot];
	int shown = ShotReel_Shown(rl), k;
	float gap = WP(8), mw = (strip.w - gap * (shown - 1)) / max(1, shown);
	UI_ClipBegin(strip);   // (inside the row's grow: the clip grows with it)
	for (k = 0; k < B->games; k++) {
		qwl_rect_t c = Rect(strip.x + ShotReel_At(rl, k) * (mw + gap), strip.y, mw, strip.h);
		if (!ShotReel_Seen(rl, k)) continue;
		if (k != g->map_index) {
			Ac_MapCard(c, g, k, &B->b[k]);
			continue;
		}
		Ac_LiveCard(c, g, &B->b[k]);
		Ac_WatchPrompt(c, g, kh);
	}
	UI_ClipEnd();
	Draw_ShotReelArrows(strip, rl, HIT_AC_BACK0 + slot, HIT_AC_ON0 + slot);
}

static void Ac_Row(qwl_rect_t r, const qwl_live_t *g, int slot, const ac_boards_t *B)
{
	int id = HIT_AC_ROW0 + slot;
	// under the pointer while it's on the row or one of its names (numbered the
	// same way every frame, so last frame's range holds)
	qbool on = UI_Hover() == id || Names_Under(&ac_names, ac_row_names[slot][0], ac_row_names[slot][1]);
	float kh = UI_EaseK(id, on), y;
	const char *mode = g->mode;
	qwl_rect_t side, strip;
	UI_GrowBeginK(r, on ? 1.0f : 0.0f);   // ...and all of it grows a little
	strlcpy(ac_qtv[slot], g->id > 0 ? g->qtv : "", sizeof(ac_qtv[0]));   // an example's stream is made up: pressed, its host's lookup would hold the frame for seconds
	ac_row_names[slot][0] = Names_Mark(&ac_names);
	UI_Region(id, r);   // first: its names, drawn on it, win over it

	UI_Box(r, COL_ROW);   // the box every page's rows are
	UI_WashLeft(r, QWL_RADIUS_SOFT, g->tournament ? COL_GOLD : COL_ACCENT, 0.06f, r.w * 0.4f);   // live: faintly (a fixture: gold)
	if (g->tournament) Draw_EventBar(RCutTop(&r, EVENT_BAR_H, 0), g->event, g->stage, g->final, NULL);   // (its sides name the clans)
	side = Rect(r.x + AC_PAD, r.y + AC_PAD, AC_SIDE_W, r.h - 2 * AC_PAD);

	// what it is: MODE - BEST OF n - how long it's been going - where, QUICK
	// PLAY / TEAM before it in its type's colour (the solo ladder's the rule,
	// unsaid; a fixture's event is its bar's)
	{
		int mi = Match_ModeIndex(mode);
		qwl_text_t md = THead(WP(19), Match_ModeColorOf(mode)), dim = TLabel(WP(8.5f), COL_FG_DIM), ty = TLabel(WP(9), COL_FG_DIM);
		float ml = side.y + WP(4) + UI_CapHeight(md) / 2, mx = side.x;
		int mins = g->started > 0 ? (int)(((double)time(NULL) - g->started) / 60) : -1;
		const char *len = FmtSeriesLen(g->bestof, g->fixed);
		const char *name = mi >= 0 ? UI_Upper(qwl_modes[mi].label) : UI_Upper(mode);
		md.track = 0.08f; dim.track = 0.25f; ty.track = 0.3f;
		if (!g->tournament && (g->type == QWL_GT_QP || g->type == QWL_GT_TEAM)) {
			ty.color = GameTypeColor(g->type, 255);
			mx += UI_TextAt(mx, ml - UI_CapHeight(ty) / 2, ty, GameTypeName(g->type)) + WP(12);
			if (mi >= 0) name = UI_Upper(qwl_modes[Match_BaseOf(mi)].label);   // (its format: TEAM said already)
		}
		mx += UI_TextAt(mx, ml - UI_CapHeight(md) / 2, md, g->prac ? va("%s PRACTICE", name) : name) + WP(12);
		UI_TextAt(mx, ml - UI_CapHeight(dim) / 2, dim, va("%s%s%s%s", len, len[0] ? "  -  " : "", mins >= 0 ? va("%d MIN  -  ", mins) : "", UI_Upper(g->region)));
	}
	y = side.y + WP(32);
	y += Ac_Side(side.x, y, side.w, g, 1) + WP(10);
	Ac_Side(side.x, y, side.w, g, 2);

	// the series, a map a card in its order (Recent games' look): the live one
	// lit, its frags so far; the played ones as they ended; the rest to come.
	// Over the live one, the row under the pointer, WATCH LIVE
	strip = Rect(side.x + side.w + AC_PAD, side.y, r.x + r.w - AC_PAD - (side.x + side.w + AC_PAD), side.h);
	Ac_Strip(strip, g, slot, B, kh);
	ac_row_names[slot][1] = Names_Mark(&ac_names);
	UI_GrowEnd();
}

// ---------------------------------------------------------------------------
// the page

// The games on now as the page shows them: what came back, the examples on
// top when they're on (SCHEDULED GAMES reads them too, for its live banner).
// Rebuilt only when the snapshot changes — or every frame with the examples
// in, their frags drifting (dev).
const qwl_lives_t *Live_Games(void)
{
	int n;
	QWL_API_ActiveGames(&ac_snap);
	if (ac_snap.gen == ac_all_gen && ac_mock == ac_all_mocked && !ac_mock) return &ac_all;
	ac_all_gen = ac_snap.gen; ac_all_mocked = ac_mock;
	ac_all = ac_snap;
	if (!ac_mock || ac_snap.state != QWL_LADDER_READY) return &ac_all;
	n = Mock_Live(ac_all.items, QWL_LIVE_MAX);
	memcpy(ac_all.items + n, ac_snap.items, (QWL_LIVE_MAX - n) * sizeof(ac_snap.items[0]));
	ac_all.count = min(QWL_LIVE_MAX, ac_snap.count + n);
	return &ac_all;
}

const qwl_live_t *Live_GameOf(const char *a, const char *b, qbool *swap)
{
	const qwl_lives_t *L = Live_Games();
	int i, t;
	for (i = 0; i < L->count; i++) {
		const qwl_live_t *g = &L->items[i];
		char nm[2][40] = { "", "" };
		if (g->clans) for (t = 0; t < 2; t++) strlcpy(nm[t], QwPlain(g->clan[t].name), sizeof(nm[t]));
		else for (t = 0; t < g->player_count; t++) {
			int side = g->players[t].team;
			if (side == 1 || side == 2) strlcpy(nm[side - 1], g->players[t].username, sizeof(nm[0]));
		}
		if (!nm[0][0] || !nm[1][0]) continue;
		for (t = 0; t < 2; t++)
			if (!strcasecmp(nm[t], a) && !strcasecmp(nm[1 - t], b)) { *swap = t == 1; return g; }
	}
	return NULL;
}

static void Draw_Active(float dt)
{
	const qwl_lives_t *L = Live_Games();
	float x0 = PageMargin(), w = CW - 2 * x0, y0, y, e, old;   // the screen's width, as the ladder's
	int i;

	UI_ScrollStep(&ac_scroll, dt);
	y0 = BAR_H + WP(30) - ac_scroll.pos;
	Names_Reset(&ac_names);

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
			nl.track = 0.3f;
			UI_TextBox(Rect(x0, y0 + WP(28), w, 0), n, HA_RIGHT, VA_TOP, va("%d", L->count));
			UI_TextBox(Rect(x0, y0 + WP(28) + UI_CapHeight(n) + WP(8), w, 0), nl, HA_RIGHT, VA_TOP, L->count == 1 ? "GAME LIVE" : "GAMES LIVE");
			UI_Circle(x0 + w - UI_TextWidth(n, va("%d", L->count)) - WP(14), y0 + WP(28) + UI_CapHeight(n) / 2, WP(4), UI_Pulse(QWL_HEX_ACCENT, 140));
		}
	}
	PopAlpha(old);
	y = y0 + WP(120);

	if (L->state != QWL_LADDER_READY && !L->count) {
		Draw_Fetch(Rect(x0, y, w, FETCH_PANEL_H), L->state, "LIVE GAMES", L->error);
		ac_scroll.max = 0;
		return;
	}
	if (!L->count) {
		// nothing live: say so, big, and the way to start one
		e = HeaderIn(1, 0, 0.6f); old = PushAlpha(e);
		Draw_EmptyPanel(Rect(x0, y, w, EMPTY_PANEL_H), "NO GAMES RUNNING", "Nobody's mid-match right now. Queue up and be the first on the board.", HIT_AC_PLAY, "FIND A MATCH");
		PopAlpha(old);
		ac_scroll.max = 0;
		return;
	}

	for (i = 0; i < L->count; i++) {
		const qwl_live_t *g = &L->items[i];
		ac_boards_t B;
		float rh, ce = Stagger(ViewClock(ac_t0), min(i, 8), 0.06f, 0.55f);
		Ac_Boards(g, &B);
		Ac_Reel(i, g, &B, dt);
		rh = Ac_RowH(g, &B) + (g->tournament ? EVENT_BAR_H : 0);   // (a fixture's event bar over it)
		if (y + rh > BAR_H && y < CH) {
			old = PushAlpha(ce);
			Ac_Row(Rect(x0, y + WP(14) * (1 - ce), w, rh), g, i, &B);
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
	if (id >= HIT_AC_BACK0 && id <= HIT_AC_BACK_LAST) ShotReel_Move(&ac_reel[id - HIT_AC_BACK0], -1);   // a game's maps slid back...
	else if (id >= HIT_AC_ON0 && id <= HIT_AC_ON_LAST) ShotReel_Move(&ac_reel[id - HIT_AC_ON0], 1);       // ...and on
	else if (id >= HIT_AC_ROW0 && id <= HIT_AC_ROW_LAST) {   // a game: into its broadcast, here in the client
		// (its stream, followed: a spectator's views as its maps end; not from your own match's server)
		if (ac_qtv[id - HIT_AC_ROW0][0] && Match_Watch(ac_qtv[id - HIT_AC_ROW0])) Sound_Play(QWL_SND_CONFIRM);
	}
	else if (Names_Get(&ac_names, id)) Profile_Open(Names_Get(&ac_names, id));
	else if (id == HIT_AC_PLAY) Page_Go(TAB_PLAY);
	else return false;
	return true;
}

static void Active_Hover(int id)
{
	Prefetch_Player(Names_Get(&ac_names, id));   // (NULL, not a name: nothing)
}

static void Active_Prefetch(void)
{
	QWL_API_ActiveGames(&ac_snap);
}

// Whether a game's on (up to LIVE_EVERY_S late). The nav asks each frame,
// whichever page is up, and reading the games each frame fetches them every
// few seconds: they're read for LIVE_LOOK_S, one fetch's worth, every
// LIVE_EVERY_S.
#define LIVE_EVERY_S 15
#define LIVE_LOOK_S  3
static qbool Active_Live(void)
{
	TRANSIENT static double looked = -LIVE_EVERY_S;
	double now = UI_Now();
	if (now - looked >= LIVE_EVERY_S) looked = now;
	if (now - looked < LIVE_LOOK_S) Live_Games();
	return ac_all.count > 0;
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
                                 .persist = Active_Persist, .live = Active_Live };

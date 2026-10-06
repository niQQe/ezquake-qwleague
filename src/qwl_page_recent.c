/*
QWLeague screen — RECENT GAMES: every reported match, newest first, day by
day, a row a match across the full width of the screen, read like an
esports match strip: the scoreboard (the two sides, the series score),
then a screenshot per game of the format — the map, its score, a bar in
its winner's colour; games a series never needed stand as ghosts — then
when, and the way to the report. Tournament fixtures wear gold. Filtered
by mode and region, a page at a time. qwl_mock_feed puts examples of every
format on top (dev).
*/

#include "qwl_menu.h"

#define RC_NAMES 160   // pressable player names on screen

enum {
	HIT_RC_CARD0 = QWL_HITS_RECENT, HIT_RC_CARD_LAST = HIT_RC_CARD0 + QWL_FEED_MAX - 1,
	HIT_RC_NAME0, HIT_RC_NAME_LAST = HIT_RC_NAME0 + RC_NAMES - 1,
	HIT_RC_MODE0, HIT_RC_MODE7 = HIT_RC_MODE0 + 7,
	HIT_RC_REGION0, HIT_RC_REGION4 = HIT_RC_REGION0 + 4,
	HIT_RC_PREV, HIT_RC_NEXT
};

static const char *rc_modes[8][2] = {
	{ "", "ALL MODES" }, { "1on1", "1ON1" }, { "aim", "AIM" }, { "2on2", "2ON2" }, { "4on4", "4ON4" },
	{ "4on4x", "4ON4 X" }, { "2on2at", "2ON2 TEAM" }, { "4on4at", "4ON4 TEAM" }
};
static const char *rc_regions[5][2] = { { "", "ALL" }, { "eu", "EU" }, { "na", "NA" }, { "oce", "OCE" }, { "sa", "SA" } };

static int          rc_mode, rc_region, rc_offset;
static double       rc_t0 = -10;                 // the feed's entrance clock: page enter, a filter, a page turn
static qwl_scroll_t rc_scroll;
static qwl_glide_t  rc_mode_glide, rc_region_glide;
static int          rc_card_id[QWL_FEED_MAX];    // card slot -> match id
static int          rc_row_names[QWL_FEED_MAX][2];   // the name slots a row drew last frame [first, end)
static char         rc_names[RC_NAMES][40];
static qbool        rc_mock;                     // qwl_mock_feed: example matches on top (dev)
static int          rc_name_n;

// Team colours where no clan kit says otherwise (the web's matchmaking red / blue).
static const unsigned rc_side_bright[3] = { 0x8a8a8a, 0xff5a5a, 0x6f6fff };
static const unsigned rc_side_fill[3]   = { 0x45454f, 0x600000, 0x363692 };

#define RC_GOLD QWL_RGB(QWL_HEX_WARN, 255)

static float RcIn(int i)
{
	return Stagger(ViewClock(rc_t0), min(i, 10), 0.05f, 0.55f);
}

static void Rc_Filter(int mode, int region, int offset)
{
	if (mode == rc_mode && region == rc_region && offset == rc_offset) return;
	rc_mode = mode;
	rc_region = region;
	rc_offset = max(0, offset);
	rc_t0 = curtime;
	UI_ScrollReset(&rc_scroll);
	S_LocalSound("misc/menu1.wav");
}

static int Rc_Name(const char *username)
{
	if (!username[0] || rc_name_n >= RC_NAMES) return -1;
	strlcpy(rc_names[rc_name_n], username, sizeof(rc_names[0]));
	return rc_name_n++;
}

// ---------------------------------------------------------------------------
// a row

// A side's colours: the clan's kit when both clans have one and they differ,
// else red / blue. `fill` is the frag box (the scoreboard swatch), `bright`
// the light (bars, dots, glows).
static qbool Rc_Kits(const qwl_feed_item_t *m)
{
	return m->clans && m->clan[0].topcolor >= 0 && m->clan[1].topcolor >= 0 && m->clan[0].topcolor != m->clan[1].topcolor;
}

static color_t Rc_Bright(const qwl_feed_item_t *m, int team)
{
	if (team < 1 || team > 2) return QWL_RGB(rc_side_bright[0], 255);
	if (Rc_Kits(m)) return m->clan[team - 1].topcolor == 16 ? QWL_RGB(0x8a8a8a, 255) : QwBright(m->clan[team - 1].topcolor, 255);
	return QWL_RGB(rc_side_bright[team], 255);
}

static color_t Rc_Fill(const qwl_feed_item_t *m, int team)
{
	if (team < 1 || team > 2) return QWL_RGB(rc_side_fill[0], 255);
	if (Rc_Kits(m)) return QwSwatch(m->clan[team - 1].topcolor, 255);
	return QWL_RGB(rc_side_fill[team], 255);
}

// What a side is called: its clan, its one player, else RED / BLUE.
static const char *Rc_SideName(const qwl_feed_item_t *m, int team, const char **username)
{
	const qwl_feed_map_t *mp = &m->maps[0];
	const char *one = NULL;
	int k, n = 0;
	*username = "";
	if (m->clans) return m->clan[team - 1].name;
	for (k = 0; k < mp->player_count; k++) {
		if (mp->players[k].team != team) continue;
		n++;
		one = mp->players[k].username[0] ? mp->players[k].username : mp->players[k].name;
		*username = mp->players[k].username;
	}
	if (n == 1) return one;
	*username = "";
	return team == 1 ? "RED" : "BLUE";
}

// Text on a map's art, as the game draws it: a dark copy a pixel under.
static float Rc_Shadowed(float x, float y, qwl_text_t t, const char *s)
{
	qwl_text_t sh = t;
	sh.color = QWL_RGB(0x000000, 200);
	UI_TextAt(x + 1, y + 1, sh, s);
	return UI_TextAt(x, y, t, s);
}

#define RC_PAD     WP(14)
#define RC_BOARD_W WP(360)
#define RC_TAIL_W  WP(192)
#define RC_SHOT_TOP WP(36)   // a map card: its name above the scoreboard
#define RC_SHOT_ROW WP(20)   // a scoreboard line
#define RC_CARD_MAX WP(250)  // a map card's widest (a short series doesn't stretch)
#define RC_POTM_H  WP(286)  // the player of the match's card in the rail

#define RC_HEAD_H  WP(40)   // a side's header line
#define RC_PLAYER  WP(28)   // a player's line under it

// A side's players (the series' list), in order.
static int Rc_SidePlayers(const qwl_feed_item_t *m, int team, const qwl_feed_player_t **out)
{
	int k, n = 0;
	for (k = 0; k < m->player_count; k++) if (m->players[k].team == team) out[n++] = &m->players[k];
	return n;
}

// A player's points, and what the match moved them by.
static void Rc_Points(float right, float cy, const qwl_feed_player_t *p, float px)
{
	int d = p->elo_after - p->elo_before;
	qwl_text_t et = TS(F_DISPLAY, px, 0.02f, COL_FG);
	const char *e = va("%d", p->elo_after);
	float pw;
	if (!p->elo_before || !p->elo_after) return;   // unrated
	pw = UI_TextWidth(TS(F_DISPLAY, px * 0.8f, 0.02f, 0), d > 0 ? va("+%d", d) : va("%d", d)) + px * 0.8f * 1.6f;
	UI_DeltaPill(right - pw / 2, cy - px * 0.8f * 0.85f, d, px * 0.8f);
	UI_TextAt(right - pw - WP(8) - UI_TextWidth(et, e), cy - UI_CapHeight(et) / 2, et, e);
}

// A player's name, pressable: their profile.
static void Rc_PlayerName(float x, float cy, float room, qwl_text_t nt, const qwl_feed_player_t *p)
{
	const char *who = p->username[0] ? p->username : p->name;
	int slot = Rc_Name(p->username);
	qbool hot = slot >= 0 && UI_Hover() == HIT_RC_NAME0 + slot;
	float nw = min(UI_TextWidth(nt, who), room);
	if (hot) nt.color = COL_ACCENT_HOT;
	UI_TextFit(x, cy - UI_CapHeight(nt) / 2, nt, room, who);
	if (slot >= 0) UI_Region(HIT_RC_NAME0 + slot, Rect(x - WP(4), cy - WP(11), nw + WP(8), WP(22)));
}

// A side on the scoreboard: its header (its colour along the edge, the tag
// tile or a dot, its name, the series score; the winner's marked and bright,
// the loser's sunk back), then its players with their
// portraits and points. A duel's side is its player: the header carries
// the portrait and points itself. Returns the height it took.
static float Rc_SideBlock(float x0, float y, float w, const qwl_feed_item_t *m, int team)
{
	const qwl_feed_player_t *pl[QWL_FEED_PLAYERS];
	int n = Rc_SidePlayers(m, team, pl), k;
	qbool won = m->winner_team == team, lost = m->winner_team && !won, duel = n == 1;
	color_t c = Rc_Bright(m, team), edge = lost ? QWL_RGB(0x5a5a66, 255) : c;
	qwl_rect_t head = Rect(x0, y, w, RC_HEAD_H);
	qwl_text_t st = TS(F_DISPLAY, WP(28), 0.02f, won ? (m->tournament ? RC_GOLD : COL_WHITE) : COL_FG_FAINT);
	const char *sc = va("%d", m->score[team - 1]);
	float cy = y + RC_HEAD_H / 2, x = x0 + WP(14), sw = UI_TextWidth(st, sc), right = x0 + w - WP(14) - sw - WP(16);

	UI_NineSlice(head, WP(6), "rr-ink", lost ? 0.5f : 0.9f);
	UI_Fill(Rect(head.x, head.y + WP(4), WP(3), head.h - WP(8)), edge);
	if (m->clans) {
		qwl_rect_t tile = Rect(x, cy - WP(12), WP(40), WP(24));
		UI_NineSliceTint(tile, WP(5), "rr-white", Rc_Fill(m, team), lost ? 0.6f : 1.0f);
		UI_TextBox(tile, TLabel(WP(9), COL_WHITE), HA_CENTER, VA_MIDDLE, QwPlain(m->clan[team - 1].tag));
		x += WP(52);
	}
	else if (duel) {
		UI_Portrait(Rect(x, cy - WP(14), WP(28), WP(28)), pl[0]->avatar[0] ? pl[0]->avatar : NULL, NULL, edge, 0);
		x += WP(38);
	}
	else {
		UI_Circle(x + WP(4), cy, WP(4), edge);
		x += WP(18);
	}
	if (duel && !m->clans) {
		qwl_text_t nt = THead(WP(17), lost ? COL_FG_DIM : COL_WHITE);
		nt.track = 0.04f;
		Rc_PlayerName(x, cy, right - x - WP(110), nt, pl[0]);
		Rc_Points(right, cy, pl[0], WP(14));
	}
	else {
		const char *user, *name = Rc_SideName(m, team, &user);
		int slot = Rc_Name(user);
		qbool hot = slot >= 0 && UI_Hover() == HIT_RC_NAME0 + slot;
		qwl_text_t nt = THead(WP(17), hot ? COL_ACCENT_HOT : lost ? COL_FG_DIM : COL_WHITE);
		nt.track = 0.04f;
		UI_TextFit(x, cy - UI_CapHeight(nt) / 2, nt, right - x, name);
	}
	if (won) UI_PicTint(Rect(x0 + w - WP(22) - sw - WP(8), cy - WP(5), WP(8), WP(10)), "icon-chevron-left", c, 1.0f);   // the winner, marked
	UI_TextAt(x0 + w - WP(14) - sw, cy - UI_CapHeight(st) / 2, st, sc);
	y += RC_HEAD_H;
	if (duel && !m->clans) return RC_HEAD_H;

	// the players
	for (k = 0; k < n; k++) {
		float py = y + WP(2) + k * RC_PLAYER + RC_PLAYER / 2, o = PushAlpha(lost ? 0.75f : 1.0f);
		UI_Portrait(Rect(x0 + WP(14), py - WP(11), WP(22), WP(22)), pl[k]->avatar[0] ? pl[k]->avatar : NULL, NULL, COL_SURFACE_3, 0);
		Rc_PlayerName(x0 + WP(46), py, w - WP(46) - WP(140), TBody(WP(13), COL_FG), pl[k]);
		Rc_Points(x0 + w - WP(14), py, pl[k], WP(13));
		PopAlpha(o);
	}
	return RC_HEAD_H + WP(4) + n * RC_PLAYER;
}

// The scoreboard block's height: what it was, then both sides.
static float Rc_BoardH(const qwl_feed_item_t *m)
{
	const qwl_feed_player_t *pl[QWL_FEED_PLAYERS];
	float h = WP(32);
	int team;
	for (team = 1; team <= 2; team++) {
		int n = Rc_SidePlayers(m, team, pl);
		h += RC_HEAD_H + (n == 1 && !m->clans ? 0 : WP(4) + n * RC_PLAYER);
	}
	return h + WP(10);
}

// What's around a row's pictures: the row's ground, lit as far as the
// pointer lights it (the corner mask paints in it).
static color_t Rc_RowGround(float kh)
{
	return RGBA_TO_COLOR((int)(19 + 18 * 0.6f * kh), (int)(19 + 20 * 0.6f * kh), (int)(25 + 25 * 0.6f * kh), 255);
}

// A frag box: the scoreboard's swatch with the number on it.
static void Rc_FragBox(qwl_rect_t b, int frags, color_t fill, float a)
{
	float o = PushAlpha(a);
	UI_NineSliceTint(b, WP(3), "rr-white", fill, 1.0f);
	UI_TextBox(b, TS(F_DISPLAY, b.h * 0.7f, 0.02f, COL_WHITE), HA_CENTER, VA_MIDDLE, va("%d", frags));
	PopAlpha(o);
}

// The scoreboard's height on a map: the sides' totals and a rule (a team
// game), then a line a player.
static float Rc_ShotBodyH(const qwl_feed_map_t *mp)
{
	return (mp->player_count > 2 ? 2 * RC_SHOT_ROW + WP(14) : 0) + mp->player_count * RC_SHOT_ROW;
}

// The scoreboard on a map's screenshot, as the web draws it: the sides'
// totals in their colours (the bigger first, a team game), a rule, then
// every player by frags; a side that lost the map dimmed. Names open profiles.
static void Rc_ShotBoard(qwl_rect_t c, const qwl_feed_item_t *m, const qwl_feed_map_t *mp, float y)
{
	int order[QWL_FEED_PLAYERS], n = mp->player_count, k, j;
	float x = c.x + WP(14);
	if (n > 2) {
		int first = mp->t2 > mp->t1 ? 2 : 1;
		for (k = 0; k < 2; k++) {
			int team = k ? 3 - first : first, tot = team == 1 ? mp->t1 : mp->t2;
			Rc_FragBox(Rect(x, y + WP(2), WP(34), WP(17)), tot, Rc_Fill(m, team), mp->winner_team && mp->winner_team != team ? 0.65f : 1.0f);
			if (m->clans) Rc_Shadowed(x + WP(42), y + WP(10) - UI_CapHeight(TLabel(WP(9), 0)) / 2, TLabel(WP(9), QWL_RGB(0xffffff, 215)), QwPlain(m->clan[team - 1].tag));
			y += RC_SHOT_ROW;
		}
		UI_Pic(Rect(x, y + WP(6), c.w - WP(28), 1), "line-fade", m->tournament ? 0.9f : 0.7f);
		y += WP(14);
	}
	for (k = 0; k < n; k++) {
		for (j = k; j > 0 && mp->players[order[j - 1]].frags < mp->players[k].frags; j--) order[j] = order[j - 1];
		order[j] = k;
	}
	for (k = 0; k < n; k++) {
		const qwl_feed_line_t *p = &mp->players[order[k]];
		const char *who = p->username[0] ? p->username : p->name;
		int slot = Rc_Name(p->username);
		qbool hot = slot >= 0 && UI_Hover() == HIT_RC_NAME0 + slot;
		qwl_text_t nt = TBody(WP(11.5f), hot ? COL_ACCENT_HOT : COL_WHITE), sh = TBody(WP(11.5f), QWL_RGB(0x000000, 200));
		float room = c.w - WP(70), nw = min(UI_TextWidth(nt, who), room);
		Rc_FragBox(Rect(x, y + WP(2), WP(30), WP(17)), p->frags, Rc_Fill(m, p->team), mp->winner_team && mp->winner_team != p->team ? 0.65f : 1.0f);
		UI_TextFit(x + WP(38) + 1, y + WP(10) - UI_CapHeight(nt) / 2 + 1, sh, room, who);
		UI_TextFit(x + WP(38), y + WP(10) - UI_CapHeight(nt) / 2, nt, room, who);
		if (slot >= 0) UI_Region(HIT_RC_NAME0 + slot, Rect(x + WP(34), y, nw + WP(8), RC_SHOT_ROW));
		y += RC_SHOT_ROW;
	}
}

// One game of the format: a played map as a screenshot (its name and a dot
// in its winner's colour along the top, the scoreboard centred on the art),
// or a ghost for a game the series never needed.
static void Rc_MapCard(qwl_rect_t c, const qwl_feed_item_t *m, int gi, color_t ground)
{
	qwl_text_t mn = TLabel(WP(10), QWL_RGB(0xffffff, 230));
	mn.track = 0.3f;
	if (gi >= m->map_count) {
		UI_NineSlice(c, WP(8), "rr-ink", 0.55f);
		UI_NineSlice(c, WP(8), "rim-dim", 0.5f);
		UI_TextAt(c.x + WP(14), c.y + WP(12), TLabel(WP(9), COL_FG_FAINT), va("MAP %d", gi + 1));
		UI_TextBox(c, TLabel(WP(8.5f), COL_FG_FAINT), HA_CENTER, VA_MIDDLE, "NOT PLAYED");
		return;
	}
	{
		const qwl_feed_map_t *mp = &m->maps[gi];
		const char *pic = va("mapshot/%s", mp->map);
		float aw = c.h * 16 / 9, ah = c.h, body = Rc_ShotBodyH(mp), top = c.y + RC_SHOT_TOP, room = c.y + c.h - WP(12) - top;
		if (aw < c.w) { aw = c.w; ah = c.w * 9 / 16; }
		UI_ClipBegin(c);
		UI_Pic(Rect(c.x + (c.w - aw) / 2, c.y + (c.h - ah) / 2, aw, ah), UI_PicExists(pic) ? pic : "mapshot/_none", 1.0f);
		UI_Fill(c, RGBA_TO_COLOR(0, 0, 0, 90));   // the web's darkening: the scoreboard reads over any map
		UI_ClipEnd();
		Rc_Shadowed(c.x + WP(14), c.y + WP(12), mn, mp->map);
		if (mp->winner_team) UI_Circle(c.x + c.w - WP(16), c.y + WP(12) + UI_CapHeight(mn) / 2, WP(3.5f), Rc_Bright(m, mp->winner_team));
		Rc_ShotBoard(c, m, mp, top + max(0.0f, (room - body) / 2));
		UI_NineSliceTint(c, WP(8), "rr-hole", ground, 1.0f);   // round the shot's corners
		UI_NineSlice(c, WP(8), "rim-strong", 0.8f);
	}
}

// A row's height: what its biggest map's scoreboard needs, the scoreboard
// block's at least.
static float Rc_RowH(const qwl_feed_item_t *m)
{
	float shots = 0;
	int k;
	for (k = 0; k < m->map_count; k++) shots = max(shots, Rc_ShotBodyH(&m->maps[k]));
	float h = max(2 * RC_PAD + Rc_BoardH(m), 2 * RC_PAD + RC_SHOT_TOP + shots + WP(16));
	return m->potm ? max(h, 2 * RC_PAD + RC_POTM_H + WP(30) + WP(38)) : h;   // room for the player of the match
}

// The player of the match, as a card in the rail: their own cover behind
// everything (the living one where it's baked), a gold title across the top,
// their portrait in their frame with a gold glow, their name and rating, and
// what they did over the series — frags, K/D, efficiency, damage.
static void Rc_Potm(qwl_rect_t r, const qwl_feed_item_t *m, color_t ground)
{
	const char *who = m->potm_username[0] ? m->potm_username : m->potm_name, *cv = m->potm_cover[0] ? m->potm_cover : "cover-2";
	int slot = Rc_Name(m->potm_username), k;
	qbool hot = slot >= 0 && UI_Hover() == HIT_RC_NAME0 + slot;
	float cx = r.x + r.w / 2, av = WP(52), y, aw = r.w, ah = r.w * 4 / 3;
	qwl_text_t kick = TLabel(WP(7.5f), COL_GOLD), nt = THead(WP(17), hot ? COL_ACCENT_HOT : COL_WHITE);
	kick.track = 0.3f; nt.track = 0.04f;
	if (ah < r.h) { ah = r.h; aw = r.h * 3 / 4; }

	// their cover, cover-cropped, darkened toward the foot where the figures sit
	UI_ClipBegin(r);
	UI_Pic(Rect(cx - aw / 2, r.y + (r.h - ah) / 2, aw, ah), va("covers/%s", cv), 1.0f);
	UI_Stream(Rect(cx - aw / 2, r.y + (r.h - ah) / 2, aw, ah), va("cover-%s", cv), 1.0f);
	UI_Fill(r, RGBA_TO_COLOR(0, 0, 0, 40));
	UI_Pic(Rect(r.x, r.y + r.h * 0.45f, r.w, r.h * 0.55f), "shade-bottom", 1.0f);
	UI_Pic(Rect(r.x, r.y, r.w, WP(56)), "shade-top", 0.9f);
	UI_PicTint(Rect(cx - r.w * 0.6f, r.y - WP(20), r.w * 1.2f, WP(120)), "glow-white", COL_GOLD, 0.16f);
	UI_ClipEnd();
	UI_NineSliceTint(r, WP(10), "rr-hole", ground, 1.0f);

	// the title, gold, across the top: a star, then two lines
	y = r.y + WP(10);
	UI_PicTint(Rect(cx - WP(5), y, WP(10), WP(10)), "icon-star", COL_GOLD, 1.0f);
	y += WP(15);
	UI_TextAt(cx - UI_TextWidth(kick, "PLAYER OF") / 2, y, kick, "PLAYER OF");
	UI_TextAt(cx - UI_TextWidth(kick, "THE MATCH") / 2, y + UI_CapHeight(kick) + WP(5), kick, "THE MATCH");
	y += 2 * UI_CapHeight(kick) + WP(10);

	// them: the portrait in their frame, their name, their rating
	UI_Portrait(Rect(cx - av / 2, y + WP(6), av, av), m->potm_avatar[0] ? m->potm_avatar : NULL, m->potm_frame[0] ? m->potm_frame : NULL, COL_GOLD, 0.35f);
	y += av + WP(18);
	UI_TextFit(cx - min(UI_TextWidth(nt, who), r.w - WP(16)) / 2, y, nt, r.w - WP(16), who);
	if (slot >= 0) UI_Region(HIT_RC_NAME0 + slot, Rect(r.x, y - WP(4), r.w, WP(24)));
	y += UI_CapHeight(nt) + WP(8);
	if (m->potm_rating >= 0) UI_QwlrChip(Rect(cx - WP(30), y, WP(60), WP(22)), m->potm_rating, WP(11.5f));

	// the series in four figures, two by two
	{
		const char *v[4], *l[4] = { "FRAGS", "K/D", "EFF", "DMG" };
		qwl_text_t vt = TS(F_DISPLAY, WP(16), 0.02f, COL_WHITE), lt = TLabel(WP(7), QWL_RGB(0xffffff, 150));
		float cw = (r.w - WP(16)) / 2, chh = UI_CapHeight(vt) + WP(7) + UI_CapHeight(lt) + WP(12), gy = r.y + r.h - 2 * chh - WP(6);
		int f = m->potm_frags, d = m->potm_deaths;
		lt.track = 0.25f;
		v[0] = va("%d", f);
		v[1] = d ? va("%.2f", (float)f / d) : va("%d", f);
		v[2] = va("%d%%", f + d ? (int)(100.0f * f / (f + d) + 0.5f) : 0);
		v[3] = m->potm_damage > 0 ? FmtK(m->potm_damage) : "-";
		UI_Fill(Rect(r.x + WP(10), gy - WP(6), r.w - WP(20), 1), QWL_RGB(QWL_HEX_WARN, 80));
		for (k = 0; k < 4; k++) {
			float x = r.x + WP(8) + (k % 2) * cw, cyy = gy + (k / 2) * chh;
			UI_TextAt(x + cw / 2 - UI_TextWidth(vt, v[k]) / 2, cyy + WP(4), vt, v[k]);
			UI_TextAt(x + cw / 2 - UI_TextWidth(lt, l[k]) / 2, cyy + WP(4) + UI_CapHeight(vt) + WP(7), lt, l[k]);
			if (k % 2) UI_Fill(Rect(x, cyy + WP(4), 1, chh - WP(10)), QWL_RGB(0xffffff, 40));
		}
	}
	UI_NineSliceTint(r, WP(10), "rim-white", COL_GOLD, 0.55f);
}

static void Rc_Row(qwl_rect_t r, const qwl_feed_item_t *m, int slot)
{
	int id = HIT_RC_CARD0 + slot, games = max(m->map_count, m->bestof), k, hv = UI_Hover();
	// hot while the pointer is anywhere on it: itself, or one of its names
	// (numbered the same way every frame, so last frame's range holds)
	qbool on = hv == id || (hv >= HIT_RC_NAME0 + rc_row_names[slot][0] && hv < HIT_RC_NAME0 + rc_row_names[slot][1]);
	float kh = UI_EaseK(id, on), x, ch, cw, avail;
	qbool t = m->tournament;
	qwl_rect_t board;
	const char *mode = m->mode;
	rc_card_id[slot] = m->id;
	rc_row_names[slot][0] = rc_name_n;
	UI_Region(id, r);   // first: what's drawn on it (names) wins over it
	for (k = 0; k < 8; k++) if (!strcasecmp(rc_modes[k][0], m->mode)) mode = rc_modes[k][1];

	UI_NineSlice(r, WP(12), "rr-surface", 0.95f);
	UI_NineSlice(r, WP(12), "rr-surface-row-hot", 0.6f * kh);
	if (t) {
		UI_ClipBegin(RInset(r, 1));
		UI_PicTint(Rect(r.x, r.y, r.w * 0.5f, r.h), "hwash", RC_GOLD, 0.08f + 0.05f * kh);
		UI_ClipEnd();
	}

	// the scoreboard: what it was, then the two sides
	board = Rect(r.x + RC_PAD, r.y + RC_PAD, RC_BOARD_W, r.h - 2 * RC_PAD);
	{
		float top = board.y;
		// the mode in the accent, big; the event in gold before it; the rest
		// small: every label centres on the line's middle
		qwl_text_t mt = TLabel(WP(9), RC_GOLD), md = THead(WP(19), COL_ACCENT), dim = TLabel(WP(8.5f), COL_FG_DIM);
		float mx = board.x, ml = top + WP(4) + UI_CapHeight(md) / 2;
		mt.track = 0.3f; md.track = 0.08f; dim.track = 0.25f;
		if (t) {
			UI_PicTint(Rect(mx, ml - WP(7), WP(13), WP(13)), "icon-tournaments", RC_GOLD, 1.0f);
			mx += WP(19);
			{
				const char *ev = m->event[0] ? m->event : "TOURNAMENT";
				float sw = m->stage[0] ? UI_TextWidth(TLabel(WP(8), 0), m->stage) + WP(22) : 0, room = board.x + board.w - mx - sw;
				UI_TextFit(mx, ml - UI_CapHeight(mt) / 2, mt, room, ev);
				mx += min(UI_TextWidth(mt, ev), room) + WP(10);
			}
			if (m->stage[0]) {
				qwl_text_t sg = TLabel(WP(8), m->final ? COL_BG : RC_GOLD);
				float sw = UI_TextWidth(sg, m->stage) + WP(12);
				qwl_rect_t pill = Rect(mx, ml - WP(7.5f), sw, WP(15));
				sg.track = 0.25f;
				if (m->final) UI_NineSliceTint(pill, WP(4), "rr-white", RC_GOLD, 1.0f);
				else UI_NineSliceTint(pill, WP(4), "rim-white", RC_GOLD, 0.5f);
				UI_TextBox(pill, sg, HA_CENTER, VA_MIDDLE, m->stage);
				mx += sw + WP(12);
			}
			if (mx + UI_TextWidth(md, mode) < board.x + board.w) mx += UI_TextAt(mx, ml - UI_CapHeight(md) / 2, md, mode) + WP(12);   // only where there's room
		}
		else mx += UI_TextAt(mx, ml - UI_CapHeight(md) / 2, md, m->prac ? va("%s PRACTICE", mode) : mode) + WP(12);
		if (m->bestof > 0) {
			const char *fmt = m->fixed ? va("GAME OF %d", m->bestof) : va("BEST OF %d", m->bestof);
			if (mx + UI_TextWidth(dim, fmt) < board.x + board.w) mx += UI_TextAt(mx, ml - UI_CapHeight(dim) / 2, dim, fmt) + WP(10);
		}
		if (m->forfeit) UI_TextAt(mx, ml - UI_CapHeight(dim) / 2, TLabel(WP(8.5f), RC_GOLD), "FORFEIT");
		top += WP(32);
		top += Rc_SideBlock(board.x, top, board.w, m, 1) + WP(10);
		Rc_SideBlock(board.x, top, board.w, m, 2);
	}

	// the games: a screenshot per game of the format
	x = board.x + board.w + RC_PAD;
	avail = r.x + r.w - RC_PAD - RC_TAIL_W - x;
	ch = board.h;
	cw = min(RC_CARD_MAX, (avail - (games - 1) * WP(8)) / max(1, games));
	for (k = 0; k < games && k < QWL_FEED_MAPS; k++) Rc_MapCard(Rect(x + k * (cw + WP(8)), board.y, cw, ch), m, k, Rc_RowGround(kh));

	// the rail: the player of the match (a team game) or when, big; the way
	// to the report at its foot, when it was just above it
	{
		qwl_rect_t rail = Rect(r.x + r.w - RC_PAD - RC_TAIL_W, board.y, RC_TAIL_W, board.h);
		qwl_rect_t btn = Rect(rail.x + WP(12), rail.y + rail.h - WP(38), rail.w - WP(12), WP(38));
		qwl_text_t ag = THead(WP(18), COL_WHITE), tm = TLabel(WP(8.5f), COL_FG_DIM), rp = TLabel(WP(9), kh > 0.5f ? COL_WHITE : COL_FG_2);
		ag.track = 0.05f; tm.track = 0.12f; rp.track = 0.3f;
		UI_Fill(Rect(rail.x, rail.y + WP(4), 1, rail.h - WP(8)), COL_RULE_FAINT);
		if (m->potm) {
			Rc_Potm(Rect(rail.x + WP(12), rail.y, rail.w - WP(12), btn.y - WP(30) - rail.y), m, Rc_RowGround(kh));
			UI_TextBox(Rect(rail.x + WP(12), btn.y - WP(20), rail.w - WP(12), 0), tm, HA_CENTER, VA_TOP, va("%s  -  %s", FmtAgo(m->when), FmtDate(m->when, "%H:%M")));
		}
		else {
			UI_TextAt(rail.x + WP(14), rail.y + WP(6), ag, FmtAgo(m->when));
			UI_TextAt(rail.x + WP(14), rail.y + WP(30), tm, FmtDate(m->when, "%b %d  %H:%M"));
		}
		UI_NineSlice(btn, WP(8), kh > 0.5f ? "rr-accent" : "rr-surface-3", kh > 0.5f ? kh : 1.0f);
		UI_NineSlice(btn, WP(8), "rim-strong", 0.8f * (1 - kh));
		UI_TextBox(Rect(btn.x + WP(14), btn.y, btn.w, btn.h), rp, HA_LEFT, VA_MIDDLE, "REPORT");
		UI_PicTint(Rect(btn.x + btn.w - WP(24) + WP(4) * kh, btn.y + btn.h / 2 - WP(6), WP(12), WP(12)), "icon-chevron", rp.color, 1.0f);
	}

	rc_row_names[slot][1] = rc_name_n;

	// the frame: gold for a fixture, the accent under the pointer
	if (t) UI_NineSliceTint(r, WP(12), "rim-white", RC_GOLD, 0.4f + 0.4f * kh);
	else {
		UI_NineSlice(r, WP(12), "rim-border", 0.8f * (1 - kh));
		UI_NineSlice(r, WP(12), "rim-accent", 0.85f * kh);
	}
}

// ---------------------------------------------------------------------------
// examples (qwl_mock_feed): one of every format, so each can be seen

static void Rc_MockSide(qwl_feed_item_t *m, int k, const char *map, int t1, int t2, const char *const *names, int per_side)
{
	qwl_feed_map_t *mp = &m->maps[k];
	int i;
	strlcpy(mp->map, map, sizeof(mp->map));
	mp->t1 = t1;
	mp->t2 = t2;
	mp->winner_team = t1 > t2 ? 1 : 2;
	mp->player_count = 0;
	for (i = 0; i < 2 * per_side; i++) {
		qwl_feed_line_t *p = &mp->players[mp->player_count++];
		strlcpy(p->name, names[i], sizeof(p->name));
		strlcpy(p->username, names[i], sizeof(p->username));
		p->team = i < per_side ? 1 : 2;
		p->frags = (i < per_side ? t1 : t2) / per_side + (i % per_side == 0 ? 3 : -1);
	}
}

// The series' players: their portraits, their points moved by the result.
static void Rc_MockPlayers(qwl_feed_item_t *m, const char *const *names, int per_side)
{
	static const char *avatars[] = { "avatar-113", "avatar-7", "avatar-42", "", "avatar-88", "avatar-21", "", "avatar-64" };
	int i;
	m->player_count = 0;
	for (i = 0; i < 2 * per_side && i < QWL_FEED_PLAYERS; i++) {
		qwl_feed_player_t *p = &m->players[m->player_count++];
		int team = i < per_side ? 1 : 2, won = m->winner_team == team;
		strlcpy(p->name, names[i], sizeof(p->name));
		strlcpy(p->username, names[i], sizeof(p->username));
		strlcpy(p->avatar, avatars[i % 8], sizeof(p->avatar));
		p->team = team;
		p->elo_before = 1480 + (i * 137) % 420;
		p->elo_after = p->elo_before + (won ? 14 + i % 9 : -(12 + i % 7));
	}
}

static int Rc_Mock(qwl_feed_item_t *out, int cap)
{
	static const char *duel[] = { "Milton", "ParadokS" };
	static const char *four[] = { "Javve", "Milton", "wimpeeh", "sae", "razor", "ParadokS", "Grisling", "Zero" };
	static const char *two[] = { "Peppe", "rusti", "bps", "reppie" };
	double now = (double)time(NULL);
	int n = 0;
	qwl_feed_item_t *m;
	if (cap < 3) return 0;

	// a tournament final that went the distance: 3-2 between two clans
	m = &out[n++];
	memset(m, 0, sizeof(*m));
	m->id = -1; m->when = now - 1800; strlcpy(m->mode, "4on4", sizeof(m->mode));
	m->bestof = 5; m->score[0] = 3; m->score[1] = 2; m->winner_team = 1; m->map_count = 5;
	m->tournament = m->clans = m->final = true;
	strlcpy(m->event, "QWLEAGUE SEASON 2", sizeof(m->event)); strlcpy(m->stage, "FINAL", sizeof(m->stage));
	strlcpy(m->clan[0].name, "Black Book", sizeof(m->clan[0].name)); strlcpy(m->clan[0].tag, "BOOK", sizeof(m->clan[0].tag)); m->clan[0].topcolor = 4;
	strlcpy(m->clan[1].name, "Slackers", sizeof(m->clan[1].name)); strlcpy(m->clan[1].tag, "SR", sizeof(m->clan[1].tag)); m->clan[1].topcolor = 13;
	Rc_MockSide(m, 0, "dm3", 212, 188, four, 4);
	Rc_MockSide(m, 1, "dm2", 174, 230, four, 4);
	Rc_MockSide(m, 2, "e1m2", 201, 167, four, 4);
	Rc_MockSide(m, 3, "schloss", 159, 222, four, 4);
	Rc_MockSide(m, 4, "dm3", 240, 216, four, 4);
	Rc_MockPlayers(m, four, 4);
	m->potm = true; strlcpy(m->potm_username, "Javve", sizeof(m->potm_username)); strlcpy(m->potm_avatar, "avatar-113", sizeof(m->potm_avatar)); m->potm_team = 1; m->potm_rating = 1.62f;
	strlcpy(m->potm_cover, "cover-11", sizeof(m->potm_cover)); strlcpy(m->potm_frame, "frame-amber", sizeof(m->potm_frame));
	m->potm_frags = 287; m->potm_deaths = 164; m->potm_damage = 41800; m->potm_maps = 5;

	// a practice best of five over in three
	m = &out[n++];
	memset(m, 0, sizeof(*m));
	m->id = -2; m->when = now - 5400; strlcpy(m->mode, "2on2", sizeof(m->mode));
	m->bestof = 5; m->score[0] = 0; m->score[1] = 3; m->winner_team = 2; m->map_count = 3;
	m->prac = m->clans = true;
	strlcpy(m->clan[0].name, "Hell Xpress", sizeof(m->clan[0].name)); strlcpy(m->clan[0].tag, "HX", sizeof(m->clan[0].tag)); m->clan[0].topcolor = 12;
	strlcpy(m->clan[1].name, "Ving", sizeof(m->clan[1].name)); strlcpy(m->clan[1].tag, "VING", sizeof(m->clan[1].tag)); m->clan[1].topcolor = 3;
	Rc_MockSide(m, 0, "aerowalk", 41, 66, two, 2);
	Rc_MockSide(m, 1, "ztndm3", 52, 70, two, 2);
	Rc_MockSide(m, 2, "bravado", 38, 61, two, 2);
	Rc_MockPlayers(m, two, 2);
	m->potm = true; strlcpy(m->potm_username, "bps", sizeof(m->potm_username)); m->potm_team = 2; m->potm_rating = 1.41f;
	strlcpy(m->potm_cover, "cover-7", sizeof(m->potm_cover));
	m->potm_frags = 107; m->potm_deaths = 61; m->potm_damage = 15300; m->potm_maps = 3;

	// a duel best of three to the decider
	m = &out[n++];
	memset(m, 0, sizeof(*m));
	m->id = -3; m->when = now - 9000; strlcpy(m->mode, "1on1", sizeof(m->mode));
	m->bestof = 3; m->score[0] = 2; m->score[1] = 1; m->winner_team = 1; m->map_count = 3;
	Rc_MockSide(m, 0, "aerowalk", 21, 14, duel, 1);
	Rc_MockSide(m, 1, "ztndm3", 12, 19, duel, 1);
	Rc_MockSide(m, 2, "dm6", 25, 22, duel, 1);
	Rc_MockPlayers(m, duel, 1);
	return n;
}

// ---------------------------------------------------------------------------
// the page

static float Rc_ChipsWidth(const char *const *labels, int n, float h, float px)
{
	qwl_text_t t = TLabel(px, 0);
	float w = 0;
	int i;
	t.track = 0.2f;
	for (i = 0; i < n; i++) w += UI_TextWidth(t, labels[i]) + h * (32.0f / 34.0f) + (i ? h * (6.0f / 34.0f) : 0);
	return w;
}

// "TODAY", "YESTERDAY", else the weekday.
static const char *Rc_DayLabel(double when)
{
	time_t now = time(NULL), yday_t = now - 86400;
	char today[16], yday[16];
	strftime(today, sizeof(today), "%Y%m%d", localtime(&now));
	strftime(yday, sizeof(yday), "%Y%m%d", localtime(&yday_t));
	if (!strcmp(FmtDate(when, "%Y%m%d"), today)) return "TODAY";
	if (!strcmp(FmtDate(when, "%Y%m%d"), yday)) return "YESTERDAY";
	return FmtDate(when, "%A");
}

static void Draw_Recent(float dt)
{
	static qwl_feed_t snap;
	qwl_feed_t *F = &snap;
	float w = WP(PROF_W), x0 = (CW - w) / 2, y0, y, e, old;
	int i;
	char day[16] = "";

	QWL_API_Feed(rc_modes[rc_mode][0], rc_regions[rc_region][0], rc_offset, F);
	if (rc_mock && F->state == QWL_LADDER_READY && rc_offset == 0) {
		// examples on top of what came back: a copy, so the snapshot stays the API's
		static qwl_feed_t shown;
		int n;
		shown = *F;
		n = Rc_Mock(shown.items, QWL_FEED_MAX);
		memcpy(shown.items + n, F->items, (QWL_FEED_MAX - n) * sizeof(F->items[0]));
		shown.count = min(QWL_FEED_MAX, F->count + n);
		F = &shown;
	}
	UI_ScrollStep(&rc_scroll, dt);
	y0 = BAR_H + WP(30) - rc_scroll.pos;
	rc_name_n = 0;

	// header, and the filters on its right
	e = HeaderIn(0, 0, 0.6f); old = PushAlpha(e);
	{
		qwl_text_t k = TLabel(WP(9), COL_ACCENT), t = THead(WP(40), COL_WHITE);
		k.track = 0.45f;
		UI_TextAt(x0, y0 + WP(8), k, "THE FEED");
		UI_TextAt(x0, y0 + WP(26) + WP(10) * (1 - e), t, "RECENT GAMES");
		UI_TextAt(x0, y0 + WP(78), TBody(WP(13), COL_FG_DIM), "Every reported match, newest first. Press one for its full report.");
	}
	PopAlpha(old);
	e = HeaderIn(1, 0.06f, 0.6f); old = PushAlpha(e);
	{
		const char *ml[8], *rl[5];
		float fy = y0 + WP(112), rw;
		for (i = 0; i < 8; i++) ml[i] = rc_modes[i][1];
		for (i = 0; i < 5; i++) rl[i] = rc_regions[i][1];
		rw = Rc_ChipsWidth(rl, 5, WP(34), WP(11.5f));
		UI_Chips(x0, fy, WP(34), WP(11.5f), ml, 8, rc_mode, HIT_RC_MODE0, 0, &rc_mode_glide, dt);
		UI_Chips(x0 + w - rw, fy, WP(34), WP(11.5f), rl, 5, rc_region, HIT_RC_REGION0, 0, &rc_region_glide, dt);
	}
	PopAlpha(old);
	y = y0 + WP(176);

	if (F->state != QWL_LADDER_READY && !F->count) {
		qwl_text_t t = TLabel(WP(11), F->state == QWL_LADDER_FAILED ? COL_LOSS : COL_FG_DIM);
		t.track = 0.3f;
		UI_TextBox(Rect(x0, y + WP(60), w, 0), t, HA_CENTER, VA_TOP, F->state == QWL_LADDER_FAILED ? va("RECENT GAMES UNAVAILABLE  -  %s", F->error) : "LOADING MATCHES...");
		rc_scroll.max = 0;
		return;
	}
	if (!F->count) {
		UI_TextBox(Rect(x0, y + WP(40), w, 0), THead(WP(18), COL_FG_2), HA_CENTER, VA_TOP, "NO MATCHES HERE");
		UI_TextBox(Rect(x0, y + WP(70), w, 0), TBody(WP(12), COL_FG_DIM), HA_CENTER, VA_TOP,
		           rc_mode || rc_region ? "Nothing for these filters yet." : "No matches yet. Play one and it lands here.");
		rc_scroll.max = 0;
		return;
	}

	// day by day, a row a match
	for (i = 0; i < F->count; i++) {
		const qwl_feed_item_t *m = &F->items[i];
		float ce = RcIn(i);
		if (strcmp(day, FmtDate(m->when, "%Y%m%d"))) {
			// a new day: its name big, the date, a rule, how many games
			int n = 0, j;
			qwl_text_t dl = THead(WP(26), COL_WHITE), dd = TLabel(WP(9.5f), COL_FG_DIM);
			const char *label = Rc_DayLabel(m->when), *cnt;
			float tx, cw2;
			strlcpy(day, FmtDate(m->when, "%Y%m%d"), sizeof(day));
			for (j = i; j < F->count && !strcmp(day, FmtDate(F->items[j].when, "%Y%m%d")); j++) n++;
			if (i) y += WP(18);
			dl.track = 0.06f; dd.track = 0.25f;
			if (strcmp(label, "TODAY")) dl.color = COL_FG;
			old = PushAlpha(ce);
			tx = x0 + UI_TextAt(x0, y, dl, label) + WP(16);
			tx += UI_TextAt(tx, y + UI_CapHeight(dl) - UI_CapHeight(dd), dd, FmtDate(m->when, "%B %d")) + WP(20);
			cnt = va("%d %s", n, n == 1 ? "GAME" : "GAMES");
			cw2 = UI_TextWidth(dd, cnt);
			UI_Pic(Rect(tx, y + UI_CapHeight(dl) / 2, x0 + w - cw2 - WP(20) - tx, 1), "line-fade", 0.45f);
			UI_TextAt(x0 + w - cw2, y + UI_CapHeight(dl) - UI_CapHeight(dd), dd, cnt);
			PopAlpha(old);
			y += UI_CapHeight(dl) + WP(20);
		}
		{
			float rh = Rc_RowH(m);
			if (y + rh > BAR_H && y < CH) {
				old = PushAlpha(ce);
				Rc_Row(Rect(x0, y + WP(14) * (1 - ce), w, rh), m, i);
				PopAlpha(old);
			}
			y += rh + WP(12);
		}
	}
	y += WP(16);

	// pages
	if (F->total > QWL_FEED_MAX || rc_offset > 0) {
		qwl_text_t pt = TLabel(WP(8.5f), COL_FG_DIM);
		qbool has_prev = rc_offset > 0, has_next = rc_offset + F->count < F->total;
		float bw = WP(110);
		pt.track = 0.3f;
		UI_TextAt(x0, y + WP(12), pt, va("SHOWING %d-%d OF %d MATCHES", rc_offset + 1, rc_offset + F->count, F->total));
		old = PushAlpha(has_prev ? 1.0f : 0.3f);
		qwl_ui.inert = !has_prev;   // the end of the line: shown, not pressable
		UI_Button(HIT_RC_PREV, Rect(x0 + w - 2 * bw - WP(8), y, bw, WP(36)), BTN_MUTED, "PREV", 0);
		PopAlpha(old);
		old = PushAlpha(has_next ? 1.0f : 0.3f);
		qwl_ui.inert = !has_next;
		UI_Button(HIT_RC_NEXT, Rect(x0 + w - bw, y, bw, WP(36)), BTN_MUTED, "NEXT", 0);
		qwl_ui.inert = false;
		PopAlpha(old);
		y += WP(56);
	}

	rc_scroll.max = max(0.0f, y + rc_scroll.pos - PAGE_BOTTOM);
	Draw_ScrollShade(&rc_scroll, 0, CW);
}

static void Recent_Enter(void)
{
	rc_t0 = curtime;
	UI_ScrollReset(&rc_scroll);
}

static qbool Recent_Click(int id)
{
	if (id >= HIT_RC_CARD0 && id <= HIT_RC_CARD_LAST) { if (rc_card_id[id - HIT_RC_CARD0] > 0) MatchReport_Open(rc_card_id[id - HIT_RC_CARD0]); }   // an example has no report
	else if (id >= HIT_RC_NAME0 && id <= HIT_RC_NAME_LAST) Profile_Open(rc_names[id - HIT_RC_NAME0]);
	else if (id >= HIT_RC_MODE0 && id <= HIT_RC_MODE7) Rc_Filter(id - HIT_RC_MODE0, rc_region, 0);
	else if (id >= HIT_RC_REGION0 && id <= HIT_RC_REGION4) Rc_Filter(rc_mode, id - HIT_RC_REGION0, 0);
	else if (id == HIT_RC_PREV) Rc_Filter(rc_mode, rc_region, rc_offset - QWL_FEED_MAX);
	else if (id == HIT_RC_NEXT) Rc_Filter(rc_mode, rc_region, rc_offset + QWL_FEED_MAX);
	else return false;
	return true;
}

static qbool Recent_Key(int key, wchar unichar)
{
	if (key == K_LEFTARROW || key == K_RIGHTARROW) {
		Rc_Filter((rc_mode + (key == K_RIGHTARROW ? 1 : 7)) % 8, rc_region, 0);
		return true;
	}
	return false;
}

static void Recent_Hover(int id)
{
	if (id >= HIT_RC_NAME0 && id <= HIT_RC_NAME_LAST) Prefetch_Player(rc_names[id - HIT_RC_NAME0]);
}

static void Recent_Prefetch(void)
{
	static qwl_feed_t f;
	QWL_API_Feed(rc_modes[rc_mode][0], rc_regions[rc_region][0], rc_offset, &f);
}

// qwl_mock_feed [0|1]: example matches of every format atop the feed
static qbool Recent_Command(const char *name)
{
	if (strcmp(name, "qwl_mock_feed")) return false;
	rc_mock = Cmd_Argc() > 1 ? atoi(Cmd_Argv(1)) != 0 : !rc_mock;
	return true;
}

static void Recent_Persist(qwl_persist_t *p)
{
	PERSIST(p, rc_mode);
	PERSIST(p, rc_region);
	PERSIST(p, rc_offset);
	PERSIST(p, rc_mock);
}

const qwl_page_t page_recent = { .draw = Draw_Recent, .enter = Recent_Enter, .click = Recent_Click, .key = Recent_Key,
                                 .scroll = &rc_scroll, .hover = Recent_Hover, .prefetch = Recent_Prefetch, .command = Recent_Command,
                                 .persist = Recent_Persist };

/*
QWLeague screen — RECENT GAMES: every reported match, newest first, day by
day, the full width of the screen. A match is a row: on the left its score
bug (the two sides as bars in their colours, the score at their ends), then
a "screenshot" per map played filling the rest — the map's art under an
in-game style scoreboard. Tournament fixtures wear gold. Filtered by mode
and region, a page at a time.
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
static char         rc_names[RC_NAMES][40];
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

#define RC_ROW_H    WP(236)
#define RC_BOARD_W  WP(480)
#define RC_PAD      WP(14)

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

// A frag box: the scoreboard's swatch with the number on it.
static void Rc_FragBox(qwl_rect_t b, int frags, color_t fill, float a)
{
	float o = PushAlpha(a);
	UI_NineSliceTint(b, WP(3), "rr-white", fill, 1.0f);
	UI_TextBox(b, TS(F_DISPLAY, b.h * 0.66f, 0.02f, COL_WHITE), HA_CENTER, VA_MIDDLE, va("%d", frags));
	PopAlpha(o);
}

// A side's players, as small portraits overlapping; more than four: +N.
static void Rc_Portraits(float x, float cy, float d, const qwl_feed_item_t *m, int team)
{
	int k, n = 0, shown = 0;
	for (k = 0; k < m->player_count; k++) if (m->players[k].team == team) n++;
	for (k = 0; k < m->player_count && shown < 4; k++) {
		const qwl_feed_player_t *p = &m->players[k];
		if (p->team != team) continue;
		UI_Portrait(Rect(x + shown * d * 0.78f, cy - d / 2, d, d), p->avatar[0] ? p->avatar : NULL, NULL, COL_BG, 0);
		shown++;
	}
	if (n > shown) UI_TextAt(x + shown * d * 0.78f + d * 0.4f, cy - UI_CapHeight(TLabel(WP(9), 0)) / 2, TLabel(WP(9), COL_FG_DIM), va("+%d", n - shown));
}

// A side's bar in the score bug: its colour and the honeycomb washing in from
// the left, the tag tile (a clan) or its dot, its name over its players, and
// its score at the end. The winner's bar is lit; the loser's sinks back.
static void Rc_TeamBar(qwl_rect_t b, const qwl_feed_item_t *m, int team)
{
	const char *user, *name = Rc_SideName(m, team, &user);
	qbool won = m->winner_team == team, lost = m->winner_team && !won;
	color_t c = Rc_Bright(m, team);
	int slot = Rc_Name(user);
	qbool hot = slot >= 0 && UI_Hover() == HIT_RC_NAME0 + slot;
	float cy = b.y + b.h / 2, side = b.w * 1.2f, x = b.x + WP(18), lit = won ? 1.0f : lost ? 0.45f : 0.7f;
	qwl_text_t nt = THead(WP(21), hot ? COL_ACCENT_HOT : lost ? COL_FG_2 : COL_WHITE);
	qwl_text_t st = TS(F_DISPLAY, WP(48), 0.02f, won ? COL_WHITE : COL_FG_FAINT);
	const char *sc = va("%d", m->score[team - 1]);
	float sw = UI_TextWidth(st, sc), nw;
	nt.track = 0.05f;

	UI_NineSlice(b, WP(8), "rr-ink", 0.9f);
	UI_ClipBegin(b);
	UI_PicTint(Rect(b.x - WP(30), cy - side / 2, side, side), "flank-plate", c, 0.60f * lit);
	UI_PicTint(Rect(b.x - WP(30), cy - side / 2, side, side), "flank-hex", c, 0.55f * lit);
	if (won) UI_PicTint(Rect(b.x + b.w - sw - WP(90), b.y - WP(30), sw + WP(150), b.h + WP(60)), "glow-white", c, 0.22f);
	UI_ClipEnd();
	UI_Fill(Rect(b.x, b.y + WP(8), WP(4), b.h - WP(16)), c);
	UI_NineSlice(b, WP(8), "rim-strong", won ? 0.9f : 0.5f);

	// the tag tile, or a dot in the side's colour
	if (m->clans) {
		qwl_rect_t tile = Rect(x, cy - WP(21), WP(42), WP(42));
		UI_NineSliceTint(tile, WP(8), "rr-white", Rc_Fill(m, team), 1.0f);
		UI_NineSlice(tile, WP(8), "rim-strong", 0.9f);
		UI_TextBox(tile, THead(WP(13), COL_WHITE), HA_CENTER, VA_MIDDLE, QwPlain(m->clan[team - 1].tag));
		x += WP(54);
	}
	// the name over the players
	nw = min(UI_TextWidth(nt, name), b.x + b.w - sw - WP(40) - x);
	UI_TextFit(x, cy - WP(20), nt, b.x + b.w - sw - WP(40) - x, name);
	if (slot >= 0) UI_Region(HIT_RC_NAME0 + slot, Rect(x - WP(4), cy - WP(24), nw + WP(8), WP(28)));
	Rc_Portraits(x, cy + WP(16), WP(22), m, team);
	// the score at the end
	UI_TextAt(b.x + b.w - WP(20) - sw, cy - UI_CapHeight(st) / 2, st, sc);
}

// The left of a row: what it was (mode, format, the event in gold), when,
// and the two sides' bars.
static void Rc_Board(qwl_rect_t r, const qwl_feed_item_t *m)
{
	qbool t = m->tournament;
	qwl_text_t mt = THead(WP(14), t ? RC_GOLD : COL_FG), dim = TLabel(WP(8.5f), COL_FG_DIM);
	float x = r.x, cy = r.y + WP(12), bh = (r.h - WP(34) - WP(8)) / 2;
	const char *mode = m->mode;
	int k;
	mt.track = 0.12f; dim.track = 0.25f;
	for (k = 0; k < 8; k++) if (!strcasecmp(rc_modes[k][0], m->mode)) mode = rc_modes[k][1];
	if (t) {
		UI_PicTint(Rect(x, cy - WP(7), WP(14), WP(14)), "icon-tournaments", RC_GOLD, 1.0f);
		x += WP(22);
		x += UI_TextAt(x, cy - UI_CapHeight(mt) / 2, mt, m->event[0] ? m->event : "TOURNAMENT") + WP(12);
		if (m->stage[0]) {
			qwl_text_t sg = TLabel(WP(8), m->final ? COL_BG : RC_GOLD);
			float sw = UI_TextWidth(sg, m->stage) + WP(12);
			qwl_rect_t pill = Rect(x, cy - WP(8), sw, WP(16));
			sg.track = 0.25f;
			if (m->final) UI_NineSliceTint(pill, WP(4), "rr-white", RC_GOLD, 1.0f);
			else UI_NineSliceTint(pill, WP(4), "rim-white", RC_GOLD, 0.5f);
			UI_TextBox(pill, sg, HA_CENTER, VA_MIDDLE, m->stage);
			x += sw + WP(12);
		}
	}
	else x += UI_TextAt(x, cy - UI_CapHeight(mt) / 2, mt, m->prac ? va("%s PRACTICE", mode) : mode) + WP(12);
	if (m->bestof > 0) x += UI_TextAt(x, cy - UI_CapHeight(dim) / 2, dim, m->fixed ? va("GAME OF %d", m->bestof) : va("BEST OF %d", m->bestof)) + WP(12);
	if (m->forfeit) {
		qwl_rect_t ff = Rect(x, cy - WP(7), UI_TextWidth(TLabel(WP(7.5f), 0), "FORFEIT") + WP(10), WP(14));
		UI_NineSliceTint(ff, WP(2), "rr-white", RC_GOLD, 0.85f);
		UI_TextBox(ff, TLabel(WP(7.5f), COL_BG), HA_CENTER, VA_MIDDLE, "FORFEIT");
	}
	UI_TextBox(Rect(r.x, cy - UI_CapHeight(dim) / 2, r.w, 0), dim, HA_RIGHT, VA_TOP, va("%s  -  %s", FmtDate(m->when, "%H:%M"), FmtAgo(m->when)));
	Rc_TeamBar(Rect(r.x, r.y + WP(34), r.w, bh), m, 1);
	Rc_TeamBar(Rect(r.x, r.y + WP(34) + bh + WP(8), r.w, bh), m, 2);
}

// One side's column on a map's scoreboard: its total and tag, then its
// players by frags.
static void Rc_ShotTeam(float x, float y, float w, const qwl_feed_item_t *m, const qwl_feed_map_t *mp, int team)
{
	int order[QWL_FEED_PLAYERS], n = 0, k, j, total = team == 1 ? mp->t1 : mp->t2;
	float lost = mp->winner_team && mp->winner_team != team ? 0.6f : 1.0f, rh = WP(22);
	qwl_text_t tg = TLabel(WP(10), COL_WHITE);
	tg.track = 0.2f;
	for (k = 0; k < mp->player_count; k++) {
		if (mp->players[k].team != team) continue;
		for (j = n; j > 0 && mp->players[order[j - 1]].frags < mp->players[k].frags; j--) order[j] = order[j - 1];
		order[j] = k;
		n++;
	}
	if (n == 1) {
		// a duel: the player is the side, big; no list under it
		const qwl_feed_line_t *p = &mp->players[order[0]];
		const char *who = p->username[0] ? p->username : p->name;
		int slot = Rc_Name(p->username);
		qbool hot = slot >= 0 && UI_Hover() == HIT_RC_NAME0 + slot;
		qwl_text_t nt = THead(WP(17), hot ? COL_ACCENT_HOT : COL_WHITE);
		float nw = min(UI_TextWidth(nt, who), w - WP(56));
		nt.track = 0.04f;
		Rc_FragBox(Rect(x, y, WP(44), WP(28)), p->frags, Rc_Fill(m, team), lost);
		UI_TextFit(x + WP(54) + 1, y + WP(14) - UI_CapHeight(nt) / 2 + 1, THead(WP(17), QWL_RGB(0x000000, 200)), w - WP(56), who);
		UI_TextFit(x + WP(54), y + WP(14) - UI_CapHeight(nt) / 2, nt, w - WP(56), who);
		if (slot >= 0) UI_Region(HIT_RC_NAME0 + slot, Rect(x + WP(50), y, nw + WP(8), WP(28)));
		return;
	}
	Rc_FragBox(Rect(x, y, WP(40), WP(24)), total, Rc_Fill(m, team), lost);
	Rc_Shadowed(x + WP(50), y + WP(12) - UI_CapHeight(tg) / 2, tg, m->clans ? QwPlain(m->clan[team - 1].tag) : team == 1 ? "RED" : "BLUE");
	UI_Fill(Rect(x, y + WP(31), w, 1), QWL_RGB(0xffffff, 60));
	y += WP(38);
	for (k = 0; k < n; k++) {
		const qwl_feed_line_t *p = &mp->players[order[k]];
		int slot = Rc_Name(p->username);
		qbool hot = slot >= 0 && UI_Hover() == HIT_RC_NAME0 + slot;
		qwl_text_t nt = TBody(WP(12.5f), hot ? COL_ACCENT_HOT : COL_WHITE);
		const char *who = p->username[0] ? p->username : p->name;
		float nw = min(UI_TextWidth(nt, who), w - WP(44));
		Rc_FragBox(Rect(x, y + WP(2), WP(32), WP(19)), p->frags, Rc_Fill(m, team), lost);
		UI_TextFit(x + WP(40) + 1, y + WP(11) - UI_CapHeight(nt) / 2 + 1, TBody(WP(12.5f), QWL_RGB(0x000000, 200)), w - WP(44), who);
		UI_TextFit(x + WP(40), y + WP(11) - UI_CapHeight(nt) / 2, nt, w - WP(44), who);
		if (slot >= 0) UI_Region(HIT_RC_NAME0 + slot, Rect(x + WP(36), y, nw + WP(8), rh));
		y += rh;
	}
}

// A map, as a screenshot: its art cover-cropped to the tile, the game's
// number and the map's name in the corner, the frags per side, and the
// scoreboard as the game shows it in teamplay — a column per side.
static void Rc_Shot(qwl_rect_t s, const qwl_feed_item_t *m, int mi)
{
	const qwl_feed_map_t *mp = &m->maps[mi];
	const char *pic = va("mapshot/%s", mp->map);
	float aw, ah, cw;
	qwl_text_t kick = TLabel(WP(8), QWL_RGB(0xffffff, 170)), mn = THead(WP(22), COL_WHITE);
	kick.track = 0.3f; mn.track = 0.06f;
	if (s.w / s.h > 16.0f / 9.0f) { aw = s.w; ah = s.w * 9 / 16; }
	else { ah = s.h; aw = s.h * 16 / 9; }
	UI_ClipBegin(s);
	UI_Pic(Rect(s.x + (s.w - aw) / 2, s.y + (s.h - ah) / 2, aw, ah), UI_PicExists(pic) ? pic : "mapshot/_none", 1.0f);
	// the winner's light from its side of the shot
	if (mp->winner_team) UI_PicTint(Rect(mp->winner_team == 1 ? s.x - s.w * 0.4f : s.x + s.w * 0.6f, s.y - s.h * 0.3f, s.w * 0.8f, s.h * 1.6f), "glow-white", Rc_Bright(m, mp->winner_team), 0.12f);
	UI_ClipEnd();

	// the corner: which game, the map, and the frags per side
	if (m->map_count > 1) Rc_Shadowed(s.x + WP(14), s.y + WP(12), kick, va("GAME %d", mi + 1));
	Rc_Shadowed(s.x + WP(14), s.y + (m->map_count > 1 ? WP(32) : WP(16)), mn, mp->map);
	{
		qwl_text_t ft = TS(F_DISPLAY, WP(20), 0.02f, COL_WHITE);
		const char *a = va("%d", mp->t1), *b = va("%d", mp->t2);
		float rx = s.x + s.w - WP(14), bw = UI_TextWidth(ft, b), cy = s.y + (m->map_count > 1 ? WP(34) : WP(18));
		ft.color = mp->winner_team == 2 ? COL_WHITE : QWL_RGB(0xffffff, 140);
		Rc_Shadowed(rx - bw, cy, ft, b);
		Rc_Shadowed(rx - bw - WP(18), cy, TS(F_DISPLAY, WP(14), 0, QWL_RGB(0xffffff, 120)), ":");
		ft.color = mp->winner_team == 1 ? COL_WHITE : QWL_RGB(0xffffff, 140);
		Rc_Shadowed(rx - bw - WP(26) - UI_TextWidth(ft, a), cy, ft, a);
		UI_Circle(rx - bw - WP(34) - UI_TextWidth(ft, a), cy + UI_CapHeight(ft) / 2, WP(3.5f), mp->winner_team ? Rc_Bright(m, mp->winner_team) : COL_FG_DIM);
	}

	// the scoreboard: a column per side where there's room, else one under the other
	cw = (s.w - WP(28) - WP(24)) / 2;
	if (cw >= WP(150)) {
		Rc_ShotTeam(s.x + WP(14), s.y + WP(74), cw, m, mp, 1);
		Rc_ShotTeam(s.x + WP(14) + cw + WP(24), s.y + WP(74), cw, m, mp, 2);
	}
	else {
		int n1 = 0, k;
		for (k = 0; k < mp->player_count; k++) n1 += mp->players[k].team == 1;
		Rc_ShotTeam(s.x + WP(14), s.y + WP(74), s.w - WP(28), m, mp, 1);
		Rc_ShotTeam(s.x + WP(14), s.y + WP(74) + (n1 > 1 ? WP(44) + n1 * WP(22) : WP(40)), s.w - WP(28), m, mp, 2);
	}
	UI_NineSlice(s, WP(10), "rim-strong", 0.7f);
}

static void Rc_Row(qwl_rect_t r, const qwl_feed_item_t *m, int slot)
{
	int id = HIT_RC_CARD0 + slot, k;
	float kh = UI_HoverK(id), sx, sw, gap = WP(10), tw;
	qwl_rect_t board;
	rc_card_id[slot] = m->id;
	UI_Region(id, r);   // first: what's drawn on it (names) wins over it

	UI_NineSlice(r, WP(14), "rr-surface", 0.95f);
	UI_NineSlice(r, WP(14), "rr-surface-row-hot", 0.5f * kh);
	board = Rect(r.x + RC_PAD, r.y + RC_PAD, RC_BOARD_W, r.h - 2 * RC_PAD);
	Rc_Board(board, m);

	// the shots fill the rest of the row
	sx = board.x + board.w + RC_PAD;
	sw = r.x + r.w - RC_PAD - sx;
	tw = (sw - (m->map_count - 1) * gap) / max(1, m->map_count);
	for (k = 0; k < m->map_count; k++) Rc_Shot(Rect(sx + k * (tw + gap), board.y, tw, board.h), m, k);

	// the frame: gold for a fixture, the accent under the pointer
	if (m->tournament) UI_NineSliceTint(r, WP(14), "rim-white", RC_GOLD, 0.4f + 0.4f * kh);
	else {
		UI_NineSlice(r, WP(14), "rim-border", 0.8f * (1 - kh));
		UI_NineSlice(r, WP(14), "rim-accent", 0.8f * kh);
	}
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
	float side = max(WP(40), CW * 0.03f), x0 = side, w = CW - 2 * side, y0, y, e, old;
	int i;
	char day[16] = "";

	QWL_API_Feed(rc_modes[rc_mode][0], rc_regions[rc_region][0], rc_offset, F);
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
		float fy = y0 + WP(40), rw, mw;
		for (i = 0; i < 8; i++) ml[i] = rc_modes[i][1];
		for (i = 0; i < 5; i++) rl[i] = rc_regions[i][1];
		rw = Rc_ChipsWidth(rl, 5, WP(34), WP(11.5f));
		mw = Rc_ChipsWidth(ml, 8, WP(34), WP(11.5f));
		UI_Chips(x0 + w - rw, fy, WP(34), WP(11.5f), rl, 5, rc_region, HIT_RC_REGION0, 0, &rc_region_glide, dt);
		UI_Fill(Rect(x0 + w - rw - WP(18), fy + WP(7), 1, WP(20)), COL_RULE);
		UI_Chips(x0 + w - rw - WP(36) - mw, fy, WP(34), WP(11.5f), ml, 8, rc_mode, HIT_RC_MODE0, 0, &rc_mode_glide, dt);
	}
	PopAlpha(old);
	y = y0 + WP(124);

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
		if (y + RC_ROW_H > BAR_H && y < CH) {
			old = PushAlpha(ce);
			Rc_Row(Rect(x0, y + WP(14) * (1 - ce), w, RC_ROW_H), m, i);
			PopAlpha(old);
		}
		y += RC_ROW_H + WP(14);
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
	if (id >= HIT_RC_CARD0 && id <= HIT_RC_CARD_LAST) MatchReport_Open(rc_card_id[id - HIT_RC_CARD0]);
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

static void Recent_Persist(qwl_persist_t *p)
{
	PERSIST(p, rc_mode);
	PERSIST(p, rc_region);
	PERSIST(p, rc_offset);
}

const qwl_page_t page_recent = { .draw = Draw_Recent, .enter = Recent_Enter, .click = Recent_Click, .key = Recent_Key,
                                 .scroll = &rc_scroll, .hover = Recent_Hover, .prefetch = Recent_Prefetch, .persist = Recent_Persist };

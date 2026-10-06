/*
QWLeague screen — RECENT GAMES: every reported match, newest first, day by
day, as a gallery across the full width of the screen. A match is a tile:
a "screenshot" of its deciding map (the map's art under an in-game style
scoreboard) with a slanted banner across its foot, the two sides in their
colours and the score between them. Under the pointer a series opens up
map by map. Tournament fixtures wear gold. Filtered by mode and region, a
page at a time.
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
// a tile

#define RC_GAP      WP(16)
#define RC_BANNER_H WP(60)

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

// One side's column on a map's scoreboard: its total and tag, then its
// players by frags, as many as fit above `bottom`.
static void Rc_ShotTeam(float x, float y, float w, float bottom, const qwl_feed_item_t *m, const qwl_feed_map_t *mp, int team)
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
	for (k = 0; k < n && y + rh <= bottom; k++) {   // as many as fit above the banner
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

// A plate on a slant: a rectangle ending (and / or starting) on the "/"
// diagonal, `sl` wide, in `c`.
static void Rc_SlantPlate(qwl_rect_t r, float sl, qbool start, qbool end, color_t c, float a)
{
	float x0 = r.x + (start ? sl : 0), x1 = r.x + r.w - (end ? sl : 0), o = PushAlpha(a);
	if (start) UI_PicTint(Rect(r.x, r.y, sl, r.h), "slant-lr", c, 1.0f);
	UI_Fill(Rect(x0, r.y, x1 - x0, r.h), c);
	if (end) UI_PicTint(Rect(x1, r.y, sl, r.h), "slant-ul", c, 1.0f);
	PopAlpha(o);
}

// The banner across a tile's foot: each side's plate in its colour with the
// honeycomb in it and its name, the score on a dark badge between them, a
// pip per map above the badge in the colour of who took it.
static void Rc_Banner(qwl_rect_t t, const qwl_feed_item_t *m)
{
	float bh = RC_BANNER_H, by = t.y + t.h - bh, cx = t.x + t.w / 2, sl = bh * 0.42f, half = WP(58), cut = WP(4);
	qwl_rect_t lp = Rect(t.x, by, cx - half - cut - t.x + sl, bh), rp = Rect(cx + half + cut - sl, by, t.x + t.w - (cx + half + cut - sl), bh);
	qwl_rect_t badge = Rect(cx - half - sl / 2, by, 2 * half + sl, bh);
	int k;
	UI_Fill(Rect(t.x, by - 1, t.w, bh + 1), RGBA_TO_COLOR(0, 0, 0, 200));
	for (k = 1; k <= 2; k++) {
		qwl_rect_t pr = k == 1 ? lp : rp;
		qbool won = m->winner_team == k, lost = m->winner_team && !won;
		color_t c = Rc_Bright(m, k), fill = Rc_Fill(m, k);
		const char *user, *name = Rc_SideName(m, k, &user);
		int slot = Rc_Name(user);
		qbool hot = slot >= 0 && UI_Hover() == HIT_RC_NAME0 + slot;
		qwl_text_t nt = THead(WP(17), hot ? COL_ACCENT_HOT : lost ? QWL_RGB(0xffffff, 150) : COL_WHITE);
		float side = pr.w * 1.3f, room = pr.w - sl - WP(30), nw, nx;
		nt.track = 0.05f;
		Rc_SlantPlate(pr, sl, k == 2, k == 1, fill, lost ? 0.70f : 1.0f);
		UI_ClipBegin(Rect(pr.x + (k == 2 ? sl : 0), pr.y, pr.w - sl, pr.h));
		UI_PicTint(Rect(k == 1 ? pr.x - WP(20) : pr.x + pr.w - side + WP(20), pr.y + pr.h / 2 - side / 2, side, side),
		           k == 1 ? "flank-hex" : "flank-hex-r", c, lost ? 0.25f : 0.55f);
		UI_ClipEnd();
		if (won) UI_Fill(Rect(pr.x + (k == 2 ? sl : 0), pr.y, pr.w - sl, WP(3)), c);   // the winner's edge, lit
		if (m->clans) {
			// the clan's tag ahead of its name
			name = va("%s  %s", QwPlain(m->clan[k - 1].tag), name);
		}
		nw = min(UI_TextWidth(nt, name), room);
		nx = k == 1 ? pr.x + WP(16) : pr.x + pr.w - WP(16) - nw;
		UI_TextFit(nx, by + bh / 2 - UI_CapHeight(nt) / 2, nt, room, name);
		if (slot >= 0) UI_Region(HIT_RC_NAME0 + slot, Rect(nx - WP(4), by, nw + WP(8), bh));
	}
	// the score on its badge
	Rc_SlantPlate(badge, sl, true, true, QWL_RGB(0x0b0b0e, 255), 1.0f);
	{
		qwl_text_t sw = TS(F_DISPLAY, WP(30), 0.02f, m->tournament ? RC_GOLD : COL_WHITE), sls = TS(F_DISPLAY, WP(30), 0.02f, COL_FG_FAINT);
		const char *a = va("%d", m->score[0]), *b = va("%d", m->score[1]);
		float cap = UI_CapHeight(sw), cy = by + bh / 2;
		UI_TextAt(cx - WP(12) - UI_TextWidth(sw, a), cy - cap / 2, m->winner_team == 1 ? sw : sls, a);
		UI_TextBox(Rect(cx - WP(6), cy - WP(10), WP(12), WP(20)), TS(F_DISPLAY, WP(16), 0, COL_FG_DIM), HA_CENTER, VA_MIDDLE, "-");
		UI_TextAt(cx + WP(12), cy - cap / 2, m->winner_team == 2 ? sw : sls, b);
	}
	// a pip per map, above the badge
	if (m->bestof > 0) {
		float pw = WP(12), px = cx - (m->map_count * pw + (m->map_count - 1) * WP(4)) / 2;
		for (k = 0; k < m->map_count; k++) {
			int wt = m->maps[k].winner_team;
			UI_PicTint(Rect(px + k * (pw + WP(4)) - WP(4), by - WP(16) - WP(4), pw + WP(8), pw + WP(8)), "hex-cell", wt ? Rc_Bright(m, wt) : COL_FG_DIM, 0.95f);
		}
	}
}

// What a series came to, map by map: shown over the art under the pointer.
static void Rc_Series(qwl_rect_t t, const qwl_feed_item_t *m, float top, float bottom)
{
	float rh = min(WP(30), (bottom - top) / max(1, m->map_count)), y = top;
	int k;
	for (k = 0; k < m->map_count; k++) {
		const qwl_feed_map_t *mp = &m->maps[k];
		qwl_text_t gt = TLabel(WP(8.5f), QWL_RGB(0xffffff, 150)), mn = THead(WP(16), COL_WHITE), ft = TS(F_DISPLAY, WP(17), 0.02f, COL_WHITE);
		const char *a = va("%d", mp->t1), *b = va("%d", mp->t2);
		float rx = t.x + t.w - WP(16), cy = y + rh / 2, bw, gw;
		gt.track = 0.3f;
		gw = Rc_Shadowed(t.x + WP(16), cy - UI_CapHeight(gt) / 2, gt, va("GAME %d", k + 1));
		Rc_Shadowed(t.x + WP(16) + gw + WP(14), cy - UI_CapHeight(mn) / 2, mn, mp->map);
		ft.color = mp->winner_team == 2 ? COL_WHITE : QWL_RGB(0xffffff, 120);
		bw = UI_TextWidth(ft, b);
		Rc_Shadowed(rx - bw, cy - UI_CapHeight(ft) / 2, ft, b);
		ft.color = mp->winner_team == 1 ? COL_WHITE : QWL_RGB(0xffffff, 120);
		Rc_Shadowed(rx - bw - WP(16) - UI_TextWidth(ft, a), cy - UI_CapHeight(ft) / 2, ft, a);
		UI_TextBox(Rect(rx - bw - WP(16), cy - WP(8), WP(16), WP(16)), TS(F_DISPLAY, WP(12), 0, QWL_RGB(0xffffff, 120)), HA_CENTER, VA_MIDDLE, ":");
		UI_PicTint(Rect(rx - bw - WP(16) - UI_TextWidth(ft, a) - WP(26), cy - WP(9), WP(18), WP(18)), "hex-cell", mp->winner_team ? Rc_Bright(m, mp->winner_team) : COL_FG_DIM, 0.95f);
		if (k) UI_Fill(Rect(t.x + WP(16), y, t.w - WP(32), 1), QWL_RGB(0xffffff, 40));
		y += rh;
	}
}

// A match as a tile: the deciding map as a screenshot — its art, what the
// match was and when along the top, the game's scoreboard on it — and the
// banner across its foot. Under the pointer it lifts and a series turns to
// its maps. Opens the match report.
static void Rc_Tile(qwl_rect_t t, const qwl_feed_item_t *m, int slot)
{
	int id = HIT_RC_CARD0 + slot, k;
	const qwl_feed_map_t *mp = &m->maps[max(0, m->map_count - 1)];
	const char *pic = va("mapshot/%s", mp->map), *mode = m->mode;
	float kh = UI_HoverK(id), aw, ah, top, bottom, series = m->map_count > 1 ? kh : 0, o;
	qwl_text_t kt = TLabel(WP(9), m->tournament ? RC_GOLD : COL_WHITE), at = TLabel(WP(8.5f), QWL_RGB(0xffffff, 170));
	t = ROffset(t, 0, -WP(4) * kh);
	rc_card_id[slot] = m->id;
	UI_Region(id, t);   // first: what's drawn on it (names) wins over it
	kt.track = 0.3f; at.track = 0.25f;
	for (k = 0; k < 8; k++) if (!strcasecmp(rc_modes[k][0], m->mode)) mode = rc_modes[k][1];

	// the shot: the map's art cover-cropped, darker while the series shows
	if (t.w / t.h > 16.0f / 9.0f) { aw = t.w; ah = t.w * 9 / 16; }
	else { ah = t.h; aw = t.h * 16 / 9; }
	UI_ClipBegin(t);
	UI_Pic(Rect(t.x + (t.w - aw) / 2 - aw * 0.03f * kh, t.y + (t.h - ah) / 2 - ah * 0.03f * kh, aw * (1 + 0.06f * kh), ah * (1 + 0.06f * kh)), UI_PicExists(pic) ? pic : "mapshot/_none", 1.0f);
	UI_Fill(t, RGBA_TO_COLOR(0, 0, 0, (int)(150 * series)));
	if (mp->winner_team) UI_PicTint(Rect(mp->winner_team == 1 ? t.x - t.w * 0.4f : t.x + t.w * 0.6f, t.y - t.h * 0.2f, t.w * 0.8f, t.h * 1.4f), "glow-white", Rc_Bright(m, mp->winner_team), 0.14f);
	UI_ClipEnd();

	// along the top: what it was, when
	{
		float x = t.x + WP(14), y = t.y + WP(12);
		if (m->tournament) {
			UI_PicTint(Rect(x, y - WP(2), WP(13), WP(13)), "icon-tournaments", RC_GOLD, 1.0f);
			x += WP(19);
			x += Rc_Shadowed(x, y, kt, m->stage[0] ? va("%s  -  %s", m->event[0] ? m->event : "TOURNAMENT", m->stage) : m->event[0] ? m->event : "TOURNAMENT");
		}
		else x += Rc_Shadowed(x, y, kt, m->prac ? va("%s PRACTICE", mode) : mode);
		if (m->bestof > 0) Rc_Shadowed(x + WP(10), y, at, m->fixed ? va("GAME OF %d", m->bestof) : va("BEST OF %d", m->bestof));
		if (m->forfeit) Rc_Shadowed(x + WP(10) + UI_TextWidth(at, va("BEST OF %d", m->bestof)) + WP(10), y, TLabel(WP(8.5f), RC_GOLD), "FORFEIT");
		UI_TextBox(Rect(t.x, y, t.w - WP(14), 0), at, HA_RIGHT, VA_TOP, FmtAgo(m->when));
	}

	// the deciding map's scoreboard; under the pointer, a series map by map
	top = t.y + WP(42);
	bottom = t.y + t.h - RC_BANNER_H - WP(24);
	o = PushAlpha(1 - series);
	{
		qwl_text_t mn = TLabel(WP(9.5f), COL_WHITE);
		float cw = (t.w - WP(28) - WP(20)) / 2;
		mn.track = 0.3f;
		Rc_Shadowed(t.x + WP(14), top, mn, m->map_count > 1 ? va("%s  -  GAME %d", mp->map, m->map_count) : mp->map);
		Rc_ShotTeam(t.x + WP(14), top + WP(20), cw, bottom, m, mp, 1);
		Rc_ShotTeam(t.x + WP(14) + cw + WP(20), top + WP(20), cw, bottom, m, mp, 2);
	}
	PopAlpha(o);
	if (series > 0.01f) {
		o = PushAlpha(series);
		Rc_Series(t, m, top, bottom + WP(10));
		PopAlpha(o);
	}

	Rc_Banner(t, m);

	// the frame: gold for a fixture, the accent under the pointer
	if (m->tournament) UI_NineSliceTint(t, WP(12), "rim-white", RC_GOLD, 0.45f + 0.4f * kh);
	else {
		UI_NineSlice(t, WP(12), "rim-strong", 0.8f * (1 - kh));
		UI_NineSlice(t, WP(12), "rim-accent", 0.9f * kh);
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

	// day by day, a gallery of tiles
	{
		int cols = 3, col = 0;
		float tw = (w - (cols - 1) * RC_GAP) / cols, th = tw * 9 / 16;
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
				if (i) y += (col ? th + RC_GAP : 0) + WP(18);
				col = 0;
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
			if (y + th > BAR_H && y < CH) {
				old = PushAlpha(ce);
				Rc_Tile(Rect(x0 + col * (tw + RC_GAP), y + WP(14) * (1 - ce), tw, th), m, i);
				PopAlpha(old);
			}
			if (++col == cols) { col = 0; y += th + RC_GAP; }
		}
		if (col) y += th + RC_GAP;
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

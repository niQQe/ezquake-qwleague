/*
QWLeague screen — RECENT GAMES: every reported match, newest first, day by
day (the web's /recent). A match is a card: who played whom and the score
over a column per map played, each map's art behind its frags. Tournament
fixtures wear gold. Filtered by mode and region, a page at a time.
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
// a card

// A side's colours: the clan's kit when both clans have one and they differ,
// else red / blue. `fill` is the frag box (the scoreboard swatch), `bright`
// the light (dots, glows, names).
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

static float Rc_ColumnH(const qwl_feed_map_t *mp)
{
	float h = WP(10) + WP(14) + WP(10) + mp->player_count * WP(24) + WP(10);
	if (mp->player_count > 2) h += 2 * WP(24) + WP(13);
	return max(WP(150), h);
}

static float Rc_CardW(const qwl_feed_item_t *m)
{
	return max(WP(352), m->map_count * WP(160));
}

static float Rc_CardH(const qwl_feed_item_t *m)
{
	float cols = 0;
	int k;
	for (k = 0; k < m->map_count; k++) cols = max(cols, Rc_ColumnH(&m->maps[k]));
	return (m->tournament ? WP(32) : 0) + WP(32) + WP(68) + cols;
}

// A frag box: the scoreboard's swatch with the number on it.
static void Rc_FragBox(float x, float cy, int frags, color_t fill, float a)
{
	qwl_rect_t b = Rect(x, cy - WP(10), WP(32), WP(20));
	float o = PushAlpha(a);
	UI_NineSliceTint(b, WP(3), "rr-white", fill, 1.0f);
	UI_TextBox(b, TS(F_DISPLAY, WP(13), 0.02f, COL_WHITE), HA_CENTER, VA_MIDDLE, va("%d", frags));
	PopAlpha(o);
}

// One map: its art, its name and who took it, the sides' totals (team
// games), then every player by frags.
static void Rc_Column(qwl_rect_t c, const qwl_feed_item_t *m, const qwl_feed_map_t *mp)
{
	int order[QWL_FEED_PLAYERS], n = mp->player_count, k, j;
	float y = c.y + WP(10);
	const char *pic = va("mapcol/%s", mp->map);
	qwl_text_t mn = TLabel(WP(10), QWL_RGB(0xffffff, 230));
	mn.track = 0.3f;
	UI_Pic(c, UI_PicExists(pic) ? pic : "mapcol/_none", 1.0f);
	UI_TextAt(c.x + WP(10), y, mn, mp->map);
	if (mp->winner_team) UI_Circle(c.x + c.w - WP(13), y + WP(5), WP(3), Rc_Bright(m, mp->winner_team));
	y += WP(14) + WP(10);
	if (n > 2) {
		// the sides' totals, the bigger first, a rule under them
		int first = mp->t2 > mp->t1 ? 2 : 1;
		for (k = 0; k < 2; k++) {
			int team = k ? 3 - first : first, tot = team == 1 ? mp->t1 : mp->t2;
			Rc_FragBox(c.x + WP(10), y + WP(10), tot, Rc_Fill(m, team), mp->winner_team && mp->winner_team != team ? 0.65f : 1.0f);
			if (m->clans) {
				qwl_text_t tg = TLabel(WP(10), QWL_RGB(0xffffff, 215));
				UI_TextBox(Rect(c.x + WP(48), y, c.w - WP(56), WP(20)), tg, HA_LEFT, VA_MIDDLE, QwPlain(m->clan[team - 1].tag));
			}
			y += WP(24);
		}
		UI_Pic(Rect(c.x + WP(10), y + WP(2), c.w - WP(20), 1), "line-fade", m->tournament ? 0.9f : 0.6f);
		y += WP(13);
	}
	// players by frags
	for (k = 0; k < n; k++) {
		for (j = k; j > 0 && mp->players[order[j - 1]].frags < mp->players[k].frags; j--) order[j] = order[j - 1];
		order[j] = k;
	}
	for (k = 0; k < n; k++) {
		const qwl_feed_line_t *p = &mp->players[order[k]];
		int slot = Rc_Name(p->username);
		qbool hot = slot >= 0 && UI_Hover() == HIT_RC_NAME0 + slot;
		qwl_text_t nt = TBody(WP(12.5f), hot ? COL_ACCENT_HOT : COL_WHITE);
		float nw;
		Rc_FragBox(c.x + WP(10), y + WP(10), p->frags, Rc_Fill(m, p->team), mp->winner_team && mp->winner_team != p->team ? 0.65f : 1.0f);
		nw = min(UI_TextWidth(nt, p->username[0] ? p->username : p->name), c.w - WP(60));
		UI_TextFit(c.x + WP(50), y + WP(10) - UI_CapHeight(nt) / 2, nt, c.w - WP(60), p->username[0] ? p->username : p->name);
		if (slot >= 0) UI_Region(HIT_RC_NAME0 + slot, Rect(c.x + WP(46), y, nw + WP(8), WP(20)));
		y += WP(24);
	}
}

static void Rc_Side(qwl_rect_t r, const qwl_feed_item_t *m, int team, qbool lost)
{
	const char *user, *name = Rc_SideName(m, team, &user);
	int slot = Rc_Name(user);
	qbool hot = slot >= 0 && UI_Hover() == HIT_RC_NAME0 + slot, right = team == 2;
	qwl_text_t nt = THead(WP(16), hot ? COL_ACCENT_HOT : lost ? COL_FG_DIM : COL_WHITE);
	float cy = r.y + r.h / 2, x = right ? r.x + r.w : r.x, tw, room;
	nt.track = 0.06f;
	if (m->clans) {
		// the clan's tag on a tile in its colour, the outer edge
		qwl_rect_t tile = Rect(right ? x - WP(36) : x, cy - WP(18), WP(36), WP(36));
		UI_NineSliceTint(tile, WP(8), "rr-white", Rc_Fill(m, team), 1.0f);
		UI_NineSlice(tile, WP(8), "rim-strong", 0.9f);
		UI_TextBox(tile, THead(WP(12), COL_WHITE), HA_CENTER, VA_MIDDLE, QwPlain(m->clan[team - 1].tag));
		x += right ? -WP(46) : WP(46);
	}
	else {
		UI_Circle(right ? x - WP(4) : x + WP(4), cy, WP(4), Rc_Bright(m, team));
		x += right ? -WP(16) : WP(16);
	}
	room = r.w - (right ? r.x + r.w - x : x - r.x);   // what the dot / tile left
	tw = min(UI_TextWidth(nt, name), room);
	UI_TextFit(right ? x - tw : x, cy - UI_CapHeight(nt) / 2, nt, room, name);
	if (slot >= 0) UI_Region(HIT_RC_NAME0 + slot, Rect((right ? x - tw : x) - WP(4), cy - WP(12), tw + WP(8), WP(24)));
}

static void Rc_Card(qwl_rect_t r, const qwl_feed_item_t *m, int slot)
{
	int id = HIT_RC_CARD0 + slot, k;
	float k_h = UI_HoverK(id), y;
	qbool t = m->tournament;
	color_t frame = t ? RC_GOLD : COL_WHITE;
	r = ROffset(r, 0, -WP(3) * k_h);
	rc_card_id[slot] = m->id;
	UI_Region(id, r);   // first: what's drawn on it (names) wins over it

	UI_NineSlice(r, WP(12), "rr-surface", 1.0f);
	y = r.y;

	// a fixture: the event across the top in gold, its stage on the right
	if (t) {
		qwl_rect_t band = Rect(r.x, y, r.w, WP(32));
		qwl_text_t ev = TLabel(WP(10), COL_FG), stg = TLabel(WP(8.5f), m->final ? COL_BG : RC_GOLD);
		ev.track = 0.3f; stg.track = 0.25f;
		UI_ClipBegin(RInset(r, 1));
		UI_PicTint(Rect(band.x, band.y, band.w, band.h), "hwash", RC_GOLD, 0.16f);
		UI_ClipEnd();
		UI_Fill(Rect(band.x, band.y + band.h - 1, band.w, 1), QWL_RGB(QWL_HEX_WARN, 64));
		UI_PicTint(Rect(band.x + WP(12), band.y + WP(9), WP(14), WP(14)), "icon-tournaments", RC_GOLD, 1.0f);
		if (m->stage[0]) {
			float sw = UI_TextWidth(stg, m->stage) + WP(12);
			qwl_rect_t pill = Rect(band.x + band.w - WP(12) - sw, band.y + WP(8), sw, WP(16));
			if (m->final) UI_NineSliceTint(pill, WP(4), "rr-white", RC_GOLD, 1.0f);
			else UI_NineSliceTint(pill, WP(4), "rim-white", RC_GOLD, 0.45f);
			UI_TextBox(pill, stg, HA_CENTER, VA_MIDDLE, m->stage);
			UI_TextFit(band.x + WP(34), band.y + band.h / 2 - UI_CapHeight(ev) / 2, ev, band.w - WP(60) - sw, m->event[0] ? m->event : "TOURNAMENT");
		}
		else UI_TextFit(band.x + WP(34), band.y + band.h / 2 - UI_CapHeight(ev) / 2, ev, band.w - WP(48), m->event[0] ? m->event : "TOURNAMENT");
		y += WP(32);
	}

	// the sides' light from either edge, behind the result
	UI_ClipBegin(Rect(r.x + 1, y, r.w - 2, WP(100)));
	UI_PicTint(Rect(r.x - r.w * 0.35f, y - WP(40), r.w * 0.8f, WP(180)), "glow-white", Rc_Bright(m, 1), m->winner_team == 1 ? 0.24f : 0.14f);
	UI_PicTint(Rect(r.x + r.w * 0.55f, y - WP(40), r.w * 0.8f, WP(180)), "glow-white", Rc_Bright(m, 2), m->winner_team == 2 ? 0.24f : 0.14f);
	UI_ClipEnd();

	// meta: MODE - BO3 (or the map, for a single one) on the left, the time on the right
	{
		qwl_text_t mt = TLabel(WP(8.5f), t ? RC_GOLD : COL_FG_2), dim = TLabel(WP(8.5f), COL_FG_DIM);
		const char *mode = m->mode;
		float x = r.x + WP(14), cy = y + WP(16);
		int k2;
		mt.track = dim.track = 0.25f;
		for (k2 = 0; k2 < 8; k2++) if (!strcasecmp(rc_modes[k2][0], m->mode)) mode = rc_modes[k2][1];
		if (m->prac) mode = va("%s PRACTICE", mode);
		x += UI_TextAt(x, cy - UI_CapHeight(mt) / 2, mt, mode);
		if (m->bestof > 0) x += WP(10) + UI_TextAt(x + WP(10), cy - UI_CapHeight(dim) / 2, dim, m->fixed ? va("GAME OF %d", m->bestof) : va("BO%d", m->bestof));
		else x += WP(10) + UI_TextAt(x + WP(10), cy - UI_CapHeight(dim) / 2, dim, m->map);
		if (m->forfeit) {
			qwl_rect_t ff = Rect(x + WP(10), cy - WP(7), UI_TextWidth(TLabel(WP(7.5f), 0), "FORFEIT") + WP(10), WP(14));
			UI_NineSliceTint(ff, WP(2), "rr-white", RC_GOLD, 0.85f);
			UI_TextBox(ff, TLabel(WP(7.5f), COL_BG), HA_CENTER, VA_MIDDLE, "FORFEIT");
		}
		UI_TextBox(Rect(r.x, cy - UI_CapHeight(dim) / 2, r.w - WP(14), 0), TS(F_BODY, WP(10), 0, COL_FG_DIM), HA_RIGHT, VA_TOP, FmtDate(m->when, "%H:%M"));
		UI_Fill(Rect(r.x + 1, y + WP(32) - 1, r.w - 2, 1), t ? QWL_RGB(QWL_HEX_WARN, 38) : COL_RULE_FAINT);
		y += WP(32);
	}

	// the result: side, score, side
	{
		qwl_text_t sw = TS(F_DISPLAY, WP(30), 0.02f, t ? RC_GOLD : COL_WHITE), sl = TS(F_DISPLAY, WP(30), 0.02f, COL_FG_FAINT);
		const char *a = va("%d", m->score[0]), *b = va("%d", m->score[1]);
		float cx = r.x + r.w / 2, cy = y + WP(34), cap = UI_CapHeight(sw), aw = UI_TextWidth(sw, a), bw = UI_TextWidth(sw, b);
		float half = max(aw, bw) + WP(22);
		Rc_Side(Rect(r.x + WP(14), y, r.w / 2 - half - WP(18), WP(68)), m, 1, m->winner_team == 2);
		Rc_Side(Rect(cx + half + WP(4), y, r.w / 2 - half - WP(18), WP(68)), m, 2, m->winner_team == 1);
		UI_TextAt(cx - WP(14) - aw, cy - cap / 2, m->winner_team == 1 ? sw : sl, a);
		UI_TextBox(Rect(cx - WP(8), cy - WP(10), WP(16), WP(20)), TS(F_DISPLAY, WP(16), 0, QWL_RGB(QWL_HEX_FG_DIM, 160)), HA_CENTER, VA_MIDDLE, "-");
		UI_TextAt(cx + WP(14), cy - cap / 2, m->winner_team == 2 ? sw : sl, b);
		y += WP(68);
	}

	// a column per map
	{
		float cw = r.w / m->map_count, ch = r.y + r.h - y;
		UI_ClipBegin(Rect(r.x + 1, y, r.w - 2, ch - 1));
		for (k = 0; k < m->map_count; k++) {
			Rc_Column(Rect(r.x + k * cw, y, cw, ch), m, &m->maps[k]);
			if (k) UI_Fill(Rect(r.x + k * cw, y, 1, ch), QWL_RGB(0x000000, 128));
		}
		UI_ClipEnd();
		UI_Fill(Rect(r.x + 1, y, r.w - 2, 1), t ? QWL_RGB(QWL_HEX_WARN, 52) : COL_RULE_FAINT);
	}

	// the frame: gold for a fixture; the accent under the pointer
	if (t) UI_NineSliceTint(r, WP(12), "rim-white", frame, 0.35f + 0.35f * k_h);
	else UI_NineSlice(r, WP(12), "rim-border", 0.8f * (1 - k_h));
	if (!t) UI_NineSlice(r, WP(12), "rim-accent", 0.75f * k_h);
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
	time_t now = time(NULL);
	char today[16], yday[16];
	time_t y = now - 86400;
	strftime(today, sizeof(today), "%Y%m%d", localtime(&now));
	strftime(yday, sizeof(yday), "%Y%m%d", localtime(&y));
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
	UI_ScrollStep(&rc_scroll, dt);
	y0 = BAR_H + WP(30) - rc_scroll.pos;
	rc_name_n = 0;

	// header
	e = HeaderIn(0, 0, 0.6f); old = PushAlpha(e);
	{
		qwl_text_t k = TLabel(WP(9), COL_ACCENT), t = THead(WP(40), COL_WHITE);
		k.track = 0.45f;
		UI_TextAt(x0, y0 + WP(8), k, "THE FEED");
		UI_TextAt(x0, y0 + WP(26) + WP(10) * (1 - e), t, "RECENT GAMES");
		UI_TextAt(x0, y0 + WP(78), TBody(WP(13), COL_FG_DIM), "Every reported match, newest first. Press one for its full report.");
	}
	PopAlpha(old);

	// filters: modes on the left, regions on the right
	e = HeaderIn(1, 0.06f, 0.6f); old = PushAlpha(e);
	{
		const char *ml[8], *rl[5];
		float fy = y0 + WP(112), rw;
		for (i = 0; i < 8; i++) ml[i] = rc_modes[i][1];
		for (i = 0; i < 5; i++) rl[i] = rc_regions[i][1];
		UI_Chips(x0, fy, WP(32), WP(11), ml, 8, rc_mode, HIT_RC_MODE0, 0, &rc_mode_glide, dt);
		rw = Rc_ChipsWidth(rl, 5, WP(32), WP(11));
		UI_Chips(x0 + w - rw, fy, WP(32), WP(11), rl, 5, rc_region, HIT_RC_REGION0, 0, &rc_region_glide, dt);
	}
	PopAlpha(old);
	y = y0 + WP(172);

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

	// day by day; within a day the cards flow left to right and wrap
	{
		float x = x0, row_h = 0, gap = WP(16);
		for (i = 0; i < F->count; i++) {
			const qwl_feed_item_t *m = &F->items[i];
			float cw = min(Rc_CardW(m), w), ch = Rc_CardH(m), ce = RcIn(i);
			if (strcmp(day, FmtDate(m->when, "%Y%m%d"))) {
				// a new day: its name and date, a hairline, how many games
				int n = 0, j;
				qwl_text_t dl = TLabel(WP(11), COL_FG), dd = TLabel(WP(9), COL_FG_FAINT);
				float tx;
				strlcpy(day, FmtDate(m->when, "%Y%m%d"), sizeof(day));
				for (j = i; j < F->count && !strcmp(day, FmtDate(F->items[j].when, "%Y%m%d")); j++) n++;
				if (i) y += row_h + WP(28);
				dl.track = 0.3f; dd.track = 0.2f;
				if (strcmp(Rc_DayLabel(m->when), "TODAY")) dl.color = COL_FG_2;
				old = PushAlpha(ce);
				tx = x0 + UI_TextAt(x0, y, dl, Rc_DayLabel(m->when)) + WP(12);
				tx += UI_TextAt(tx, y + WP(1), dd, FmtDate(m->when, "%b %d")) + WP(16);
				{
					const char *cnt = va("%d %s", n, n == 1 ? "GAME" : "GAMES");
					float cw2 = UI_TextWidth(dd, cnt);
					UI_Pic(Rect(tx, y + WP(5), x0 + w - cw2 - WP(16) - tx, 1), "line-fade", 0.4f);
					UI_TextAt(x0 + w - cw2, y + WP(1), dd, cnt);
				}
				PopAlpha(old);
				y += WP(28);
				x = x0;
				row_h = 0;
			}
			else if (x + cw > x0 + w + 1) {
				y += row_h + gap;
				x = x0;
				row_h = 0;
			}
			if (y + ch > BAR_H && y < CH) {
				old = PushAlpha(ce);
				Rc_Card(Rect(x, y + WP(14) * (1 - ce), cw, ch), m, i);
				PopAlpha(old);
			}
			x += cw + gap;
			row_h = max(row_h, ch);
		}
		y += row_h + WP(30);
	}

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

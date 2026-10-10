/*
QWLeague screen — LADDER: podium and table.
*/

#include "qwl_menu.h"

enum {
	HIT_LROW0 = QWL_HITS_LADDER, HIT_LROW_LAST = HIT_LROW0 + 23,   // rows on screen (the last: yours, docked)
	HIT_LSTATS, HIT_LPLAY,
	HIT_LREGION, HIT_LREGION_OPT0, HIT_LREGION_OPT3 = HIT_LREGION_OPT0 + 3, HIT_LREGION_OUT   // the region dropdown, its options, outside it
};

// ---------------------------------------------------------------------------
// drawing — LADDER (frontend /ladder): the modes on the sub-bar, then one
// list from #1 down (the top three with their profile cards); yours docked
// when it's off screen.

static int    ladder_mode = 0;          // index into qwl_mock_modes
static int    ladder_region = 0;        // index into ladder_regions
TRANSIENT static qbool  region_open;              // its dropdown is open
static double ladder_t0 = 0;            // rows' entrance clock: page enter or mode change
static qwl_scroll_t ladder_scroll;   // rows scrolled off the top
TRANSIENT static char   lrow_names[24][40];       // who the row regions point at

// The continents a ladder is kept on (the API's), as the dropdown names them.
static const char *const ladder_region_ids[] = { "eu", "na", "oce", "sa" };
static const char *const ladder_regions[] = { "EUROPE", "NORTH AMERICA", "OCEANIA", "SOUTH AMERICA" };
#define FX_LADDER_HEX QWL_HITS_LADDER   // FX emitter ids (qwl_fx.h) have their own space: two per row from here
#define LADDER_REGIONS 4

static void Ladder_Restart(void)
{
	region_open = false;
	ladder_t0 = UI_Now();
	UI_ScrollReset(&ladder_scroll);
}

static void Ladder_Enter(void)
{
	Ladder_Restart();
	ladder_t0 = UI_Now() + PG_IN_AT;     // in step with the page's own arrival
}

static void Ladder_Mode(int m)
{
	m = (m + QWL_MODES) % QWL_MODES;
	if (m != ladder_mode) {
		ladder_mode = m;
		Ladder_Restart();
		UI_Sound(QWL_SND_TICK);
	}
}

static float LadderClock(void)
{
	return (qwl_page_time.value >= 0 || qwl_autoshot.integer) ? PageClock() : (float)(UI_Now() - ladder_t0);
}

// Element i's entrance: 0..1, staggered `step` seconds apart.
static float LadderIn(int i, float step, float dur)
{
	return Stagger(LadderClock(), i, step, dur);
}





// Last results, oldest first, as tinted W / L chips.
static void Draw_FormPips(float x, float cy, float sz, const char *form)
{
	int i;
	for (i = 0; i < 5; i++) {
		qwl_rect_t p = Rect(x + i * (sz + 4), cy - sz / 2, sz, sz);
		char f = form[i];
		qwl_text_t t = TLabel(sz * 0.42f, f == 'W' ? COL_WIN : COL_LOSS);
		t.track = 0;
		if (f != 'W' && f != 'L') {
			UI_NineSlice(p, 4, "rr-surface-3", 0.5f);
			continue;
		}
		UI_NineSlice(p, 4, f == 'W' ? "rr-win-dim" : "rr-loss-dim", 1.0f);
		UI_NineSlice(p, 4, f == 'W' ? "rim-win-soft" : "rim-loss-soft", 0.8f);
		UI_TextBox(p, t, HA_CENTER, VA_MIDDLE, f == 'W' ? "W" : "L");
	}
}

static int WinRate(const qwl_lrow_t *r)
{
	int g = r->wins + r->losses;
	return g ? (int)(100.0f * r->wins / g + 0.5f) : 0;
}

// "YOU" tag after a name.
static void Draw_YouTag(float x, float cy)
{
	qwl_text_t t = TLabel(7, COL_WHITE);
	t.track = 0.12f;
	UI_NineSlice(Rect(x, cy - 6.5f, UI_TextWidth(t, "YOU") + 10, 13), 3, "rr-accent", 1.0f);
	UI_TextBox(Rect(x, cy - 6.5f, UI_TextWidth(t, "YOU") + 10, 13), t, HA_CENTER, VA_MIDDLE, "YOU");
}

// Name, flag and YOU tag on one line, cap line at y; returns the width.
static float Draw_NameLine(float x, float y, qwl_text_t t, const char *name, const char *cc, qbool me)
{
	float w = UI_TextAt(x, y, t, name), cy = y + UI_CapHeight(t) / 2;
	w += 7;
	w += Draw_Flag(x + w, cy, cc);
	if (me) {
		w += 6;
		Draw_YouTag(x + w, cy);
	}
	return w;
}

// A row: rank, avatar, name and tier, the stats on the right. The top three
// stand taller, edged in their place's colour, with the player's own profile
// card (cover, framed portrait) where the others have the avatar.
#define LR_H      60                    // a row
#define LR_TOP_H  100                   // ...one of the top three
#define LR_CARD_H (LR_TOP_H - 14)       // ...its profile card (3:4)
#define LR_GAP    6
#define LR_RANK_W(big) ((big) ? 80.0f : 60.0f)

static float LadderRowH(int rank)
{
	return rank <= 3 ? LR_TOP_H : LR_H;
}

// Column layout of a row: left to right, then the stats right to left.
typedef struct { float rank, avatar, name, form, wl, rate, pts; } qwl_lcols_t;

static qwl_lcols_t LadderCols(qwl_rect_t r, qbool big)
{
	qwl_lcols_t c;
	c.rank = r.x + 10;                                     // the rank's box starts here, LR_RANK_W wide
	c.avatar = c.rank + LR_RANK_W(big);
	c.name = c.avatar + (big ? LR_CARD_H * 0.75f + 20 : 56);
	c.pts = r.x + r.w - 26;                                // right edges from here on
	c.rate = c.pts - (big ? 170 : 150);
	c.wl = c.rate - 110;
	c.form = c.wl - 96 - (5 * 17 + 4 * 4);                 // left edge
	return c;
}

static void Draw_LadderRow(int id, qwl_rect_t row, const qwl_lrow_t *p, int rank, qbool me)
{
	qbool big = rank <= 3, hot = UI_Hover() == id;
	qwl_lcols_t c = LadderCols(row, big);
	int ti = TierByElo(p->elo);
	float cy = row.y + row.h / 2, av = 42;
	color_t place = RankColor(rank, COL_ACCENT);
	UI_GrowBegin(id, row);   // under the pointer all of it grows a little
	Seed_Player(p->name, p->avatar, p->cover, p->frame);

	// the row, lifted off the ground: flat, its corners soft, no edge (yours outlined in the
	// accent), the top three lighter. A full-height left border (the top three's in their
	// colour, yours and the one under the pointer the accent): the row's shape in the colour
	// under its face moved in, so it follows the corners
	{
		qwl_rect_t face = row;
		if (big || me || hot) {
			UI_NineSliceTint(Rect(row.x, row.y, 3 * QWL_RADIUS_SOFT, row.h), QWL_RADIUS_SOFT, "rr-white", big && !me ? place : COL_ACCENT, 1.0f);
			face = Rect(row.x + 3, row.y, row.w - 3, row.h);
		}
		UI_NineSliceTint(face, QWL_RADIUS_SOFT, "rr-white", me ? COL_ROW_ME : hot ? COL_ROW_HOT : big ? COL_ROW_TOP : COL_ROW, 1.0f);
		if (me) UI_NineSlice(row, QWL_RADIUS_SOFT, "rim-accent", 0.9f);
	}

	UI_TextBox(Rect(c.rank, row.y, LR_RANK_W(big), row.h), THead(big ? 36 : 24, big ? place : COL_WHITE), HA_CENTER, VA_MIDDLE, va("%d", rank));
	if (me && qwl_hexframe.integer) {   // qwl_hexframe 1 (dev, this machine only): yours in the Overload hex frame
		float hs = big ? LR_CARD_H * 0.92f : av * 1.5f;
		Draw_HexFrame(Rect(c.avatar + (big ? LR_CARD_H * 0.75f : av) / 2 - hs / 2, cy - hs / 2, hs, hs), HFRAME_OVERLOAD, p->avatar, "hooded",
		              FX_LADDER_HEX + (id - HIT_LROW0) * 2);
	}
	else if (big) {   // their profile card: the cover, the framed portrait
		qwl_card_t card;
		card.name = ""; card.avatar = p->avatar; card.cover = p->cover; card.frame = p->frame; card.online = false;
		UI_ProfileCard(Rect(c.avatar, cy - LR_CARD_H / 2, LR_CARD_H * 0.75f, LR_CARD_H), &card);
	}
	else UI_Avatar(Rect(c.avatar, cy - av / 2, av, av), p->avatar, 1.0f);
	{
		qwl_text_t nm = TS(F_DISPLAY, big ? 21 : 17, 0.02f, COL_WHITE), tl = TLabel(big ? 9 : 8, QWL_RGB(tiers[ti].hex, 255));
		float ts = big ? 17 : 14, gap = big ? 9 : 6, top = cy - (UI_CapHeight(nm) + gap + ts) / 2;
		tl.track = 0.3f;
		Draw_NameLine(c.name, top, nm, p->name, p->country, me);
		UI_Pic(Rect(c.name, top + UI_CapHeight(nm) + gap, ts, ts), va("tier-%s", tiers[ti].name), 1.0f);
		UI_TextBox(Rect(c.name + ts + 6, top + UI_CapHeight(nm) + gap, 0, ts), tl, HA_LEFT, VA_MIDDLE, tiers[ti].label);
	}
	Draw_FormPips(c.form, cy, 17, p->form);
	{
		qwl_text_t w = TS(F_DISPLAY, 15, 0.02f, COL_WIN), d = TS(F_DISPLAY, 15, 0, COL_FG_DIM), l = TS(F_DISPLAY, 15, 0.02f, COL_LOSS);
		const char *ws = va("%d", p->wins);
		char ls[12];
		float lw, dw = UI_TextWidth(d, "-") + 4, ww = UI_TextWidth(w, ws);
		snprintf(ls, sizeof(ls), "%d", p->losses);
		lw = UI_TextWidth(l, ls);
		UI_TextBox(Rect(c.wl - lw - dw - ww, row.y, ww, row.h), w, HA_LEFT, VA_MIDDLE, va("%d", p->wins));
		UI_TextBox(Rect(c.wl - lw - dw + 2, row.y, dw, row.h), d, HA_LEFT, VA_MIDDLE, "-");
		UI_TextBox(Rect(c.wl - lw, row.y, lw, row.h), l, HA_LEFT, VA_MIDDLE, ls);
	}
	UI_TextBox(Rect(c.rate - 90, row.y, 90, row.h), TS(F_DISPLAY, 15, 0.02f, COL_FG), HA_RIGHT, VA_MIDDLE, va("%d%%", WinRate(p)));
	{
		qwl_text_t pv = THead(big ? 25 : 21, COL_WHITE), pl = TLabel(8, COL_FG_DIM);
		float top = cy - (UI_CapHeight(pv) + 8 + 9) / 2;
		pl.track = 0.3f;
		UI_TextBox(Rect(c.pts - 160, top, 160, 0), pv, HA_RIGHT, VA_TOP, FmtThousands(p->elo));
		if (p->has_delta && p->delta) pl = TS(F_DISPLAY, 12, 0.04f, p->delta > 0 ? COL_WIN : COL_LOSS);
		UI_TextBox(Rect(c.pts - 160, top + UI_CapHeight(pv) + 8, 160, 0), pl, HA_RIGHT, VA_TOP,
		           p->has_delta && p->delta ? FmtDelta(p->delta) : "POINTS");
	}
	UI_Region(id, row);
	UI_GrowEnd();
}

// Placeholder row while the ladder loads: a sheen passes along it.
static void Draw_LadderSkeleton(qwl_rect_t row, int i)
{
	float ph = (float)fmod(curtime * 0.8 - i * 0.08, 1.4), av = row.h - 24;
	qwl_lcols_t c = LadderCols(row, false);
	UI_NineSliceTint(row, QWL_RADIUS_SOFT, "rr-white", COL_ROW, 1.0f);
	UI_Circle(c.avatar + av / 2, row.y + row.h / 2, av / 2, COL_BORDER);
	UI_NineSlice(Rect(c.name, row.y + row.h / 2 - 12, 150, 10), 4, "rr-surface-3", 0.6f);
	UI_NineSlice(Rect(c.name, row.y + row.h / 2 + 4, 90, 8), 3, "rr-surface-3", 0.4f);
	if (ph < 1.0f) UI_Pic(Rect(row.x - 200 + (row.w + 400) * ph, row.y, 200, row.h), "glow-line", 0.12f);
}

// The list from #1 down, laid out on the page (the page scrolls); returns
// its height. *mine: where your row was laid out (h 0: not in it).
static float Draw_LadderTable(qwl_rect_t r, const qwl_ladder_t *L, const char *me_name, qwl_rect_t *mine)
{
	qwl_lcols_t c = LadderCols(r, false);
	const float head_h = 26;
	int i, slot = 0;
	float y;

	*mine = Rect(0, 0, 0, 0);
	{
		qwl_text_t h = TLabel(8, COL_FG_DIM);
		h.track = 0.3f;
		UI_TextBox(Rect(c.rank, r.y, LR_RANK_W(false), 14), h, HA_CENTER, VA_MIDDLE, "#");
		UI_TextBox(Rect(c.avatar, r.y, 0, 14), h, HA_LEFT, VA_MIDDLE, "PLAYER");
		UI_TextBox(Rect(c.form, r.y, 0, 14), h, HA_LEFT, VA_MIDDLE, "LAST 5");
		UI_TextBox(Rect(c.wl - 80, r.y, 80, 14), h, HA_RIGHT, VA_MIDDLE, "W-L");
		UI_TextBox(Rect(c.rate - 90, r.y, 90, 14), h, HA_RIGHT, VA_MIDDLE, "WINRATE");
		UI_TextBox(Rect(c.pts - 90, r.y, 90, 14), h, HA_RIGHT, VA_MIDDLE, "POINTS");
	}
	r.y += head_h;

	if (L->state == QWL_LADDER_LOADING || L->state == QWL_LADDER_EMPTY) {
		for (i = 0; i < 6; i++) {
			float e = LadderIn(i, 0.045f, 0.5f), old = PushAlpha(e * (1 - i / 8.0f));
			Draw_LadderSkeleton(Rect(r.x + 40 * (1 - e), r.y + i * (LR_H + LR_GAP), r.w, LR_H), i);
			PopAlpha(old);
		}
		return head_h + 6 * (LR_H + LR_GAP);
	}
	if (L->state == QWL_LADDER_FAILED) {
		UI_NineSliceTint(Rect(r.x, r.y, r.w, 90), QWL_RADIUS_SOFT, "rr-white", COL_ROW, 1.0f);
		UI_TextBox(Rect(r.x, r.y + 26, r.w, 0), THead(15, COL_FG), HA_CENTER, VA_TOP, "COULDN'T LOAD THE LADDER");
		UI_TextBox(Rect(r.x, r.y + 52, r.w, 0), TBody(11, COL_FG_DIM), HA_CENTER, VA_TOP, va("%s  -  retrying shortly", L->error));
		return head_h + 90;
	}
	if (!L->count) {
		float e = LadderIn(0, 0, 0.6f), old = PushAlpha(e);
		qwl_rect_t box = Rect(r.x, r.y + 20 * (1 - e), r.w, 120);
		UI_NineSliceTint(box, QWL_RADIUS_SOFT, "rr-white", COL_ROW, 1.0f);
		UI_TextBox(Rect(box.x, box.y + 36, box.w, 0), THead(16, COL_FG), HA_CENTER, VA_TOP, "NO ONE ON THIS LADDER YET");
		UI_TextBox(Rect(box.x, box.y + 64, box.w, 0), TBody(11, COL_FG_DIM), HA_CENTER, VA_TOP,
		           va("Play %s to claim a spot.", qwl_mock_modes[ladder_mode].label));
		PopAlpha(old);
		return head_h + 120;
	}
	for (y = r.y, i = 0; i < L->count; i++) {
		float h = LadderRowH(i + 1), e, old;
		qbool me = !strcasecmp(L->rows[i].name, me_name);
		if (me) *mine = Rect(r.x, y, r.w, h);
		if (y + h >= BAR_H && y <= PAGE_BOTTOM && slot < 23) {   // on screen (23 is your docked row)
			e = LadderIn(min(i, 12), 0.05f, 0.6f);
			old = PushAlpha(e);
			strlcpy(lrow_names[slot], L->rows[i].name, sizeof(lrow_names[slot]));
			UI_HitBounds(Rect(0, BAR_H + 4, CW, PAGE_BOTTOM - BAR_H - 4));   // half under the bars: pressable where it shows
			Draw_LadderRow(HIT_LROW0 + slot, Rect(r.x + 48 * (1 - e), y, r.w, h), &L->rows[i], i + 1, me);
			UI_HitBoundsEnd();
			PopAlpha(old);
			slot++;
		}
		y += h + LR_GAP;
	}
	return y - r.y + head_h;
}

// Yours, docked over the foot of the list while your own row is off screen
// (or there's none: unranked, a way to play).
static void Draw_LadderDock(qwl_rect_t dock, const qwl_ladder_t *L, int me_i)
{
	UI_Drop(dock, 24, 0.9f);
	if (me_i >= 0) {
		strlcpy(lrow_names[23], L->rows[me_i].name, sizeof(lrow_names[23]));
		Draw_LadderRow(HIT_LROW0 + 23, dock, &L->rows[me_i], me_i + 1, true);
		return;
	}
	UI_NineSliceTint(Rect(dock.x, dock.y, 3 * QWL_RADIUS_SOFT, dock.h), QWL_RADIUS_SOFT, "rr-white", COL_ACCENT, 1.0f);
	UI_NineSliceTint(Rect(dock.x + 3, dock.y, dock.w - 3, dock.h), QWL_RADIUS_SOFT, "rr-white", COL_ROW, 1.0f);
	UI_TextBox(Rect(dock.x + 26, dock.y, 0, dock.h), TS(F_DISPLAY, 18, 0.02f, COL_WHITE), HA_LEFT, VA_MIDDLE,
	           L->state == QWL_LADDER_READY ? "UNRANKED IN THIS MODE" : "...");
	UI_TextBox(Rect(dock.x, dock.y, dock.w - 170, dock.h), TBody(12, COL_FG_DIM), HA_RIGHT, VA_MIDDLE, "Play ranked matches in this mode to claim a spot.");
	UI_Button(HIT_LPLAY, Rect(dock.x + dock.w - 150, dock.y + (dock.h - 40) / 2, 130, 40), BTN_PRIMARY, "PLAY", 0.2f);
}

/*
After the web's /ladder: its modes on the sub-bar (ladder_subnav, the
shell's), no page title (the top bar says LADDER); a line with the season,
how many are ranked and the way to the statistics (on the web for now).
Below it one list from #1 down, a row a player; the top three taller, edged
in their place's colour, each with their own profile card (cover, portrait).
Your own row docks over the foot of the list while it's off screen. The page
scrolls under the sub-bar. Everything arrives staggered: the line, then the
rows top to bottom.
*/
#define LADDER_TOP (SUBNAV_BOTTOM + 22)   // where the page starts, under the sub-bar
static void Draw_Ladder(float dt)
{
	float m = max(48.0f, CW * 0.05f), top;   // full width, its left under the sub-bar's
	qwl_rect_t page;
	qwl_ladder_t L;
	qwl_me_t me = QWL_API_Me();
	const qwl_mode_t *mode = &qwl_mock_modes[ladder_mode];
	int i, me_i = -1;
	float e, old;

	qwl_season_t S;
	qwl_rect_t region_box;

	QWL_API_Ladder(mode->id, ladder_region_ids[ladder_region], &L);
	QWL_API_Season(&S);
	for (i = 0; i < L.count; i++) {
		if (!strcasecmp(L.rows[i].name, me.username)) me_i = i;
	}
	UI_ScrollStep(&ladder_scroll, dt);
	page = Rect(m, LADDER_TOP - ladder_scroll.pos, CW - 2 * m, 4000);
	top = page.y;

	// the season's header (Overwatch's): the season big, the ladder and how many on it; the
	// region to pick; how long the season has left and how far in it is; the statistics
	{
		qwl_rect_t bar = RCutTop(&page, 72, 26), b;
		qwl_text_t st = THead(46, COL_WHITE), sub = TLabel(10, COL_FG_DIM), ends = TLabel(10, COL_WHITE);
		const char *title = S.number > 0 ? va("SEASON %d", S.number) : S.state == QWL_LADDER_READY ? "OFF SEASON" : "SEASON";
		float cx, cy = bar.y + 14;   // the controls' row, level with the title
		st.track = 0.02f; sub.track = 0.3f; ends.track = 0.3f;
		e = HeaderIn(0, 0, 0.6f); old = PushAlpha(e);
		UI_TextAt(bar.x, bar.y + 2, st, title);
		UI_TextAt(bar.x, bar.y + 2 + UI_CapHeight(st) + 12, sub, L.state == QWL_LADDER_LOADING ? "LOADING..."
		          : va("%s LADDER  -  %d RANKED", UI_Upper(mode->label), L.total));
		// on the right, right to left: the statistics, the region, the season's clock
		b = Rect(bar.x + bar.w - 150, cy, 150, 40);
		UI_Button(HIT_LSTATS, b, BTN_MUTED, "STATISTICS", 0);
		region_box = Rect(b.x - 12 - 210, cy, 210, 40);
		cx = region_box.x - 32;
		if (S.ends_at > 0) {
			double now = (double)time(NULL), left = S.ends_at - now;
			float done = (float)bound(0.0, (now - S.starts_at) / (S.ends_at - S.starts_at), 1.0);
			int days = (int)ceil(left / 86400.0), hours = (int)ceil(left / 3600.0);
			const char *ends_in = left <= 0 ? "ENDING NOW" : hours <= 48 ? va("ENDS IN %d HOUR%s", hours, hours == 1 ? "" : "S")
			                                                      : va("ENDS IN %d DAYS", days);
			UI_TextBox(Rect(cx - 220, cy + 6, 220, 0), ends, HA_RIGHT, VA_TOP, ends_in);
			UI_Fill(Rect(cx - 220, cy + 28, 220, 4), COL_SURFACE_3);
			UI_Fill(Rect(cx - 220, cy + 28, 220 * done, 4), COL_ACCENT);
		}
		else if (S.number > 0) UI_TextBox(Rect(cx - 220, cy, 220, 40), ends, HA_RIGHT, VA_MIDDLE, "IN PROGRESS");
		PopAlpha(old);
	}

	// the list, then how far the page can scroll (past the dock, so the last rows clear it)
	{
		qwl_rect_t mine;
		float h = Draw_LadderTable(page, &L, me.username, &mine);
		qwl_rect_t dock = Rect(page.x, PAGE_BOTTOM - LR_H - 16, page.w, LR_H);
		ladder_scroll.max = max(0.0f, page.y + h + LR_H + 40 - PAGE_BOTTOM - (top - LADDER_TOP));
		if (L.state == QWL_LADDER_READY && (mine.h <= 0 || mine.y < LADDER_TOP || mine.y + mine.h > dock.y)) {
			e = LadderIn(4, 0.05f, 0.6f); old = PushAlpha(e);
			Draw_LadderDock(ROffset(dock, 0, 30 * (1 - e)), &L, me_i);
			PopAlpha(old);
		}
	}
	// rows fade out into the footer rather than being cut by it
	Draw_ScrollShade(&ladder_scroll, 0, CW);
	// the region last: open, its list lies over the rows
	e = HeaderIn(0, 0, 0.6f); old = PushAlpha(e);
	UI_Dropdown(region_box, HIT_LREGION, ladder_regions, LADDER_REGIONS, ladder_region, region_open);
	PopAlpha(old);
}

// ---------------------------------------------------------------------------
// the page

static qbool Ladder_Click(int id)
{
	qbool was_open = region_open;
	region_open = false;   // any click closes it (the box toggles it, below)
	if (id == HIT_LREGION) { region_open = !was_open; UI_Sound(QWL_SND_TICK); }
	else if (id >= HIT_LREGION_OPT0 && id <= HIT_LREGION_OPT3) {
		if (ladder_region != id - HIT_LREGION_OPT0) {
			ladder_region = id - HIT_LREGION_OPT0;
			Ladder_Restart();
		}
		UI_Sound(QWL_SND_TICK);
	}
	else if (id == HIT_LREGION_OUT) { /* outside it: closed above */ }
	else if (id >= HIT_LROW0 && id <= HIT_LROW_LAST) Profile_Open(lrow_names[id - HIT_LROW0]);
	else if (id == HIT_LSTATS) { QWL_API_OpenSite(va("/ladder/statistics?mode=%s", qwl_mock_modes[ladder_mode].id)); UI_Sound(QWL_SND_TICK); }
	else if (id == HIT_LPLAY) Page_Go(TAB_PLAY);
	else return false;
	return true;
}

static qbool Ladder_Key(int key, wchar unichar)
{
	if (key == K_ESCAPE && region_open) { region_open = false; return true; }
	if (key == K_LEFTARROW || key == K_RIGHTARROW) { Ladder_Mode(ladder_mode + (key == K_RIGHTARROW ? 1 : -1)); return true; }
	if (key >= '1' && key <= '7') { Ladder_Mode(key - '1'); return true; }
	return false;
}

static void Ladder_Hover(int id)
{
	if (id >= HIT_LROW0 && id <= HIT_LROW_LAST) Prefetch_Player(lrow_names[id - HIT_LROW0]);
}

static void Ladder_Prefetch(void)
{
	static qwl_ladder_t l;
	QWL_API_Ladder(qwl_mock_modes[ladder_mode].id, ladder_region_ids[ladder_region], &l);
}

static void Ladder_Persist(qwl_persist_t *p)
{
	PERSIST(p, ladder_mode);
	PERSIST(p, ladder_region);
	PERSIST(p, ladder_t0);
	PERSIST(p, ladder_scroll);
}

// Its modes, on the sub-bar.
static int Ladder_ModeNow(void)
{
	return ladder_mode;
}

static const char *Ladder_ModeLabel(int i)
{
	return qwl_mock_modes[i].label;
}

static const qwl_navtabs_t ladder_subnav = { Ladder_ModeLabel, QWL_MODES, Ladder_ModeNow, Ladder_Mode };

const qwl_page_t page_ladder = { .draw = Draw_Ladder, .enter = Ladder_Enter, .click = Ladder_Click, .key = Ladder_Key,
                                 .scroll = &ladder_scroll, .hover = Ladder_Hover, .prefetch = Ladder_Prefetch, .persist = Ladder_Persist,
                                 .subnav = &ladder_subnav };

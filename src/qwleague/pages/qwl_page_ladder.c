/*
QWLeague screen — LADDER, after Overwatch's leaderboard: a place of its own,
the top bar holding BACK and the modes (ladder_topnav). The title on the left
(the season and region over it, how many are ranked under it), the season's
clock on the right; a row of filters (the search, the season, the region,
the statistics); then the list from #1 down in its own window, a row a player:
the place on a light plate, the tier and the points on a dark block, the
portrait, the name on the player's own cover, and along the rest how many
games, W-L, the win rate and the last five. Under it the ways through it
(GO TO ME, the top, a page up / down, the bottom). Everything arrives
staggered: the title, the filters, the rows top down.
*/

#include "qwl_menu.h"

#define LADDER_ROWS       24    // rows drawn in the list's window at most
#define LADDER_SEASONS    10    // the season dropdown's options at most (the newest): what fits under it
#define LF_H              40    // the filters' row: its height...
#define LF_GAP            12    // ...between them
#define LF_SEARCH_W       340   // ...the search's width, the season's, the region's, the statistics'
#define LF_SEASON_W       180
#define LF_REGION_W       220
#define LF_STATS_W        150
#define LADDER_PAGER_BAND 76    // under the list: the band the pager sits in...
#define LADDER_PAGER_H    40    // ...its buttons' height (centred in it)
#define LR_PIP            20    // a last-five chip...
#define LR_PIP_GAP        4     // ...apart

enum {
	HIT_LROW0 = QWL_HITS_LADDER, HIT_LROW_LAST = HIT_LROW0 + LADDER_ROWS - 1,   // rows on screen
	HIT_LSTATS, HIT_LSEARCH,
	HIT_LREGION, HIT_LREGION_OPT0, HIT_LREGION_OPT3 = HIT_LREGION_OPT0 + 3, HIT_LREGION_OUT,   // the region dropdown, its options, outside it
	// ...the season's: its options, then outside it (UI_DropdownLook's id + 1 + n, n options: anywhere in here past them)
	HIT_LSEASON, HIT_LSEASON_OPT0, HIT_LSEASON_LAST = HIT_LSEASON_OPT0 + LADDER_SEASONS,
	HIT_LGOME, HIT_LFIRST, HIT_LPREV, HIT_LNEXT, HIT_LLAST          // under the list
};

static int    ladder_mode = 0;          // index into qwl_mock_modes
static int    ladder_region = 0;        // index into ladder_regions
static int    ladder_season = 0;        // the season's id; 0: the one on now (live)
enum { LDROP_NONE, LDROP_REGION, LDROP_SEASON };
TRANSIENT static int    ladder_drop;              // the dropdown open (one at a time)
// The season dropdown's options, rebuilt when the seasons (or the one on now) change.
TRANSIENT static struct {
	int  gen, now;                       // what they were built from: the list's gen, the number of the one on now
	int  n, ids[LADDER_SEASONS];          // ...their ids (0: the live ladder)...
	char labels[LADDER_SEASONS][24];      // ...and names
	const char *shown[LADDER_SEASONS];    // the names, as the dropdown takes them
	qbool listed;                         // the list is in (else one option: the season on now)
} sopt = { -1, -1 };
static double ladder_t0 = 0;            // rows' entrance clock: page enter, a mode or a region
static qwl_scroll_t ladder_scroll;      // the list scrolled in its window
TRANSIENT static char   lrow_names[LADDER_ROWS][40];   // who the row regions point at
TRANSIENT static CEditBox ladder_search;          // the search: names holding it
TRANSIENT static qbool  search_on;                // ...has the keys
TRANSIENT static float  me_at = -1;               // your row's place in the list (units from its top), -1 none
TRANSIENT static float  list_h;                   // the list's window

// The continents a ladder is kept on (the API's), as the dropdown names them.
static const char *const ladder_region_ids[] = { "eu", "na", "oce", "sa" };
static const char *const ladder_regions[] = { "EUROPE", "NORTH AMERICA", "OCEANIA", "SOUTH AMERICA" };
#define LADDER_REGIONS 4
#define FX_LADDER_HEX QWL_HITS_LADDER   // FX emitter ids (qwl_fx.h) have their own space: two per row from here

static void Ladder_Restart(void)
{
	ladder_drop = LDROP_NONE;
	ladder_t0 = UI_Now();
	UI_ScrollReset(&ladder_scroll);
}

static void Ladder_Enter(void)
{
	Ladder_Restart();
	search_on = false;
	CEditBox_Init(&ladder_search, 40, 32);   // a fresh search: what was typed last time doesn't filter this visit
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

// The search's edit box, ready (it's TRANSIENT: zeroed by a live reload).
static CEditBox *Search(void)
{
	if (!ladder_search.max) CEditBox_Init(&ladder_search, 40, 32);
	return &ladder_search;
}

// A row the search lets through: its name holds what's typed (any case).
static qbool SearchShows(const qwl_lrow_t *p)
{
	const char *q = Search()->text;
	char a[40], b[MAX_EDITTEXT + 1];
	if (!q[0]) return true;
	strlcpy(a, p->name, sizeof(a));
	strlcpy(b, q, sizeof(b));
	Q_strlwr(a);
	Q_strlwr(b);
	return strstr(a, b) != NULL;
}

// The season dropdown's options (sopt), newest first: the one on now is the
// live ladder (id 0); between seasons, with none on, CURRENT leads them. Before
// the list's in: the one on now alone. Rebuilt only when what they come from changes.
static void SeasonOptions(const qwl_season_t *now)
{
	static qwl_seasons_t all;   // a snapshot: QWLA_CacheGet copies only what's newer
	int i, n = 0;
	qbool any_on = false;
	QWL_API_Seasons(&all);
	if (all.gen == sopt.gen && now->number == sopt.now && sopt.n) return;
	sopt.gen = all.gen;
	sopt.now = now->number;
	for (i = 0; i < all.count; i++) any_on |= all.items[i].active;
	if (all.count && !any_on) {
		sopt.ids[n] = 0;
		strlcpy(sopt.labels[n++], "CURRENT", sizeof(sopt.labels[0]));
	}
	for (i = 0; i < all.count && n < LADDER_SEASONS; i++, n++) {
		sopt.ids[n] = all.items[i].active ? 0 : all.items[i].id;
		snprintf(sopt.labels[n], sizeof(sopt.labels[n]), "SEASON %d", all.items[i].number);
	}
	sopt.listed = n > 0;
	if (!n) {
		sopt.ids[0] = 0;
		snprintf(sopt.labels[0], sizeof(sopt.labels[0]), now->number > 0 ? "SEASON %d" : "SEASON", now->number);
		n = 1;
	}
	for (i = 0; i < n; i++) sopt.shown[i] = sopt.labels[i];
	sopt.n = n;
}

// The option shown picked: ladder_season's, or -1 (not listed).
static int SeasonPicked(void)
{
	int i;
	for (i = 0; i < sopt.n; i++) if (sopt.ids[i] == ladder_season) return i;
	return -1;
}

// Last results, oldest first, as tinted W / L chips.
static void Draw_FormPips(float x, float cy, float sz, const char *form)
{
	int i;
	for (i = 0; i < 5; i++) {
		qwl_rect_t p = Rect(x + i * (sz + LR_PIP_GAP), cy - sz / 2, sz, sz);
		char f = form[i];
		qwl_text_t t = TLabel(sz * 0.42f, f == 'W' ? COL_WIN : COL_LOSS);
		t.track = 0;
		if (f != 'W' && f != 'L') {
			UI_NineSlice(p, 4, "rr-surface-3", 1.0f);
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

// Name, flag and YOU tag on one line, cap line at y.
static void Draw_NameLine(float x, float y, qwl_text_t t, const char *name, const char *cc, qbool me)
{
	float w = UI_TextAt(x, y, t, name), cy = y + UI_CapHeight(t) / 2;
	w += 7;
	w += Draw_Flag(x + w, cy, cc);
	if (me) Draw_YouTag(x + w + 6, cy);
}

// A row, one solid shape (Overwatch's, without its gaps), laid on the
// screen's pixels, left to right: the place on a light plate (the top
// three's in their colour; rounded where it ends the row, square where it
// meets the rest), the tier's emblem and the points on a dark block, the
// portrait, the name on the player's cover (the cover fading into the
// block), then the row's own plate the rest of the way: games, W-L and win
// rate, the last five at its end. Yours edged in the accent.
#define LR_H      58
#define LR_GAP    6
#define LR_RANK_W 66
#define LR_PTS_W  176
#define LR_NAME_W 380
#define LR_END    18      // the last five this far in from the row's end; then, right to left, each
#define LR_RATE_R 40      // stat's right edge this far left of the one after it (the win rate's of the chips)
#define LR_WL_R   200     // ...W-L's of the win rate's
#define LR_GAMES_R 120    // ...the games' of W-L's
#define LR_STAT_W 240     // a stat's box (right-aligned in it)

static void Draw_LadderRow(int id, qwl_rect_t row, const qwl_lrow_t *p, int rank, qbool me)
{
	qbool hot = UI_Hover() == id;
	int ti = TierByElo(p->elo);
	color_t pc = rank <= 3 ? RankColor(rank, COL_FG) : COL_FG;
	float cy, x1, x2, x3, x4;
	qwl_rect_t place, pts, face, name, rest;
	Seed_Player(p->name, p->avatar, p->cover, p->frame);
	UI_GrowBegin(id, row);   // under the pointer all of it grows a little

	// its shape on the screen's pixels (in the grow): the row's box and where
	// each piece ends, so the card and the fills meet exactly
	row = UI_SnapRect(row);
	cy = row.y + row.h / 2;
	x1 = UI_SnapX(row.x + LR_RANK_W);
	x2 = UI_SnapX(x1 + LR_PTS_W);
	x3 = UI_SnapX(x2 + row.h);
	x4 = UI_SnapX(x3 + LR_NAME_W);
	place = Rect(row.x, row.y, x1 - row.x, row.h);
	pts = Rect(x1, row.y, x2 - x1, row.h);
	face = Rect(x2, row.y, x3 - x2, row.h);
	name = Rect(x3, row.y, x4 - x3, row.h);
	rest = Rect(x4, row.y, row.x + row.w - x4, row.h);

	// the row's card: its outline, rounded at both ends; the rest of the way is its plate
	UI_Card(row, me ? COL_ROW_ME : hot ? COL_ROW_HOT : COL_ROW);
	// the place: the card's left end in its colour (rounded there), square where the band starts
	UI_Card(place, pc);
	UI_Fill(Rect(UI_SnapX(place.x + QWL_RADIUS_SOFT), row.y, x1 - UI_SnapX(place.x + QWL_RADIUS_SOFT), row.h), pc);
	// one dark band under the points, the portrait and the name
	UI_Fill(Rect(x1, row.y, x4 - x1, row.h), COL_SURFACE);

	UI_TextBox(place, THead(rank >= 100 ? 22 : 28, COL_INK), HA_CENTER, VA_MIDDLE, va("%d", rank));

	// the tier and the points
	Draw_TierBadge(Rect(pts.x + 14, cy - 18, 36, 36), ti, false);
	UI_TextBox(Rect(pts.x + 60, row.y, pts.w - 74, row.h), THead(21, COL_WHITE), HA_RIGHT, VA_MIDDLE, FmtThousands(p->elo));

	// the portrait, the name on their cover
	if (me && qwl_hexframe.integer) {   // qwl_hexframe 1 (dev, this machine only): yours in the Overload hex frame
		float hs = face.h * 1.5f;
		Draw_HexFrame(RCentered(face, hs, hs), HFRAME_OVERLOAD, p->avatar, "hooded", FX_LADDER_HEX + (id - HIT_LROW0) * 2);
	}
	else UI_Avatar(face, p->avatar, 1.0f);
	UI_PicRoundedAt(name, Rect(name.x, cy - name.w * 2 / 3.0f, name.w, name.w * 4 / 3.0f), va("covers/%s", p->cover[0] ? p->cover : "cover-2"), 0, 1.0f);
	UI_PicTint(Rect(name.x, name.y, name.w * 0.75f, name.h), "hwash", COL_SURFACE, 1.0f);   // the cover fading in behind the name
	{
		qwl_text_t nm = TS(F_DISPLAY, 17, 0.02f, COL_WHITE), tl = TLabel(9, QWL_RGB(tiers[ti].hex, 255));
		float top = cy - (UI_CapHeight(nm) + 9 + UI_CapHeight(tl)) / 2;
		tl.track = 0.3f;
		Draw_NameLine(name.x + 16, top, nm, p->name, p->country, me);
		UI_TextAt(name.x + 16, top + UI_CapHeight(nm) + 9, tl, tiers[ti].label);
	}

	// the rest: games, W-L, win rate, the last five
	{
		qwl_text_t v = THead(15, COL_WHITE), w = THead(15, COL_WIN), l = THead(15, COL_LOSS), d = THead(15, COL_FG_DIM);
		float pips = 5 * LR_PIP + 4 * LR_PIP_GAP, r = rest.x + rest.w - LR_END - pips, lw, dw, ww;
		const char *ws = va("%d", p->wins);
		char ls[12];
		Draw_FormPips(r, cy, LR_PIP, p->form);
		r -= LR_RATE_R;
		UI_TextBox(Rect(r - LR_STAT_W, row.y, LR_STAT_W, row.h), v, HA_RIGHT, VA_MIDDLE, va("%d%% WIN RATE", WinRate(p)));
		r -= LR_WL_R;
		snprintf(ls, sizeof(ls), "%d", p->losses);
		lw = UI_TextWidth(l, ls); dw = UI_TextWidth(d, "-") + 8; ww = UI_TextWidth(w, ws);
		UI_TextBox(Rect(r - lw, row.y, lw, row.h), l, HA_LEFT, VA_MIDDLE, ls);
		UI_TextBox(Rect(r - lw - dw + 4, row.y, dw, row.h), d, HA_LEFT, VA_MIDDLE, "-");
		UI_TextBox(Rect(r - lw - dw - ww, row.y, ww, row.h), w, HA_LEFT, VA_MIDDLE, ws);
		r -= LR_GAMES_R;
		UI_TextBox(Rect(r - LR_STAT_W, row.y, LR_STAT_W, row.h), v, HA_RIGHT, VA_MIDDLE, va("%d GAMES PLAYED", p->matches));
	}
	if (me) UI_NineSlice(row, QWL_RADIUS_SOFT, "rim-accent", 1.0f);
	UI_Region(id, row);
	UI_GrowEnd();
}

// Placeholder row while the ladder loads: its shape (snapped, as a row's),
// a sheen along it.
static void Draw_LadderSkeleton(qwl_rect_t row, int i)
{
	float ph = (float)fmod(curtime * 0.8 - i * 0.08, 1.4), x1, x2;
	row = UI_SnapRect(row);
	x1 = UI_SnapX(row.x + LR_RANK_W);
	x2 = UI_SnapX(x1 + LR_PTS_W);
	UI_Card(row, COL_ROW);
	UI_Card(Rect(row.x, row.y, x1 - row.x, row.h), COL_SURFACE_3);
	UI_Fill(Rect(UI_SnapX(row.x + QWL_RADIUS_SOFT), row.y, x1 - UI_SnapX(row.x + QWL_RADIUS_SOFT), row.h), COL_SURFACE_3);
	UI_Fill(Rect(x1, row.y, x2 - x1, row.h), COL_SURFACE);
	UI_NineSlice(Rect(x2 + row.h + 16, row.y + row.h / 2 - 12, 150, 10), 4, "rr-surface-3", 1.0f);
	UI_NineSlice(Rect(x2 + row.h + 16, row.y + row.h / 2 + 4, 90, 8), 3, "rr-surface-3", 1.0f);
	if (ph < 1.0f) UI_Pic(Rect(row.x - 200 + (row.w + 400) * ph, row.y, 200, row.h), "glow-line", 0.12f);
}

// A word across the list's window (loading failed, nobody on it, nobody found).
static void Draw_LadderNote(qwl_rect_t r, const char *head, const char *line)
{
	float e = LadderIn(0, 0, 0.6f), old = PushAlpha(e);
	qwl_rect_t box = Rect(r.x, r.y + 20 * (1 - e), r.w, 120);
	UI_Card(box, COL_ROW);
	UI_TextBox(Rect(box.x, box.y + 36, box.w, 0), THead(16, COL_FG), HA_CENTER, VA_TOP, head);
	UI_TextBox(Rect(box.x, box.y + 64, box.w, 0), TBody(11, COL_FG_DIM), HA_CENTER, VA_TOP, line);
	PopAlpha(old);
}

// The list from #1 down in its window `win` (clipped to it, scrolled in it);
// returns its height. Sets me_at: where your row sits in it.
static float Draw_LadderList(qwl_rect_t win, const qwl_ladder_t *L, const char *me_name)
{
	int i, slot = 0, shown = 0;
	float y = win.y - ladder_scroll.pos;

	me_at = -1;
	if (L->state == QWL_LADDER_LOADING || L->state == QWL_LADDER_EMPTY) {
		for (i = 0; i < 6; i++) {
			float e = LadderIn(i, 0.045f, 0.5f), old = PushAlpha(e);
			Draw_LadderSkeleton(Rect(win.x + 40 * (1 - e), win.y + i * (LR_H + LR_GAP), win.w, LR_H), i);
			PopAlpha(old);
		}
		return 6 * (LR_H + LR_GAP);
	}
	if (L->state == QWL_LADDER_FAILED) {
		Draw_LadderNote(win, "COULDN'T LOAD THE LADDER", va("%s  -  retrying shortly", L->error));
		return 120;
	}
	if (!L->count) {
		if (ladder_season) Draw_LadderNote(win, "NO ONE FINISHED THIS SEASON HERE", "No one was ranked on this ladder when the season ended.");
		else Draw_LadderNote(win, "NO ONE ON THIS LADDER YET", va("Play %s to claim a spot.", qwl_mock_modes[ladder_mode].label));
		return 120;
	}
	UI_ClipBegin(Rect(win.x - WP_GROW, win.y, win.w + 2 * WP_GROW, win.h));   // room across for a row growing under the pointer
	for (i = 0; i < L->count; i++) {
		qbool me = !strcasecmp(L->rows[i].name, me_name);
		if (!SearchShows(&L->rows[i])) continue;
		if (me) me_at = y - (win.y - ladder_scroll.pos);
		if (y + LR_H >= win.y && y <= win.y + win.h && slot < LADDER_ROWS) {   // in the window
			float e = LadderIn(min(shown, 12), 0.05f, 0.6f), old = PushAlpha(e);
			strlcpy(lrow_names[slot], L->rows[i].name, sizeof(lrow_names[slot]));
			Draw_LadderRow(HIT_LROW0 + slot, Rect(win.x + 48 * (1 - e), y, win.w, LR_H), &L->rows[i], i + 1, me);
			PopAlpha(old);
			slot++;
		}
		shown++;
		y += LR_H + LR_GAP;
	}
	UI_ClipEnd();
	if (!shown) Draw_LadderNote(win, "NO ONE BY THAT NAME", va("No one on this ladder's top %d holds \"%s\".", L->count, Search()->text));
	return shown * (LR_H + LR_GAP);
}

// Under the list, centred: GO TO ME, then the top and a page up, a page down
// and the bottom (a chevron; the ends with a bar at it).
static void Draw_LadderPager(float cx, float y)
{
	static const struct { int id; qbool down, end; } keys[4] = {
		{ HIT_LFIRST, false, true }, { HIT_LPREV, false, false }, { HIT_LNEXT, true, false }, { HIT_LLAST, true, true },
	};
	float bw = 44, h = LADDER_PAGER_H, gw = 170, x = cx - (gw + 14 + 4 * bw + 3 * 8 + 16) / 2;
	int i;
	UI_Button(HIT_LGOME, Rect(x, y, gw, h), BTN_MUTED, "GO TO ME", 0);
	x += gw + 14;
	for (i = 0; i < 4; i++) {
		qwl_rect_t b = Rect(x, y, bw, h), ic = RCentered(b, 16, 16);
		if (keys[i].end) ic = ROffset(ic, keys[i].down ? -3 : 3, 0);   // room for the bar
		UI_Button(keys[i].id, b, BTN_MUTED, "", 0);
		UI_PicTint(ic, keys[i].down ? "icon-chevron" : "icon-chevron-left", COL_WHITE, 1.0f);
		if (keys[i].end) UI_Fill(Rect(keys[i].down ? ic.x + ic.w + 1 : ic.x - 3, ic.y + 1, 2, ic.h - 2), COL_WHITE);
		x += bw + 8 + (i == 1 ? 16 : 0);   // a gap between the ways up and the ways down
	}
}

#define LADDER_TOP (BAR_H + 26)   // the title's top
static void Draw_Ladder(float dt)
{
	float m = max(48.0f, CW * 0.05f), w = CW - 2 * m, y = LADDER_TOP, e, old, list;
	qwl_ladder_t L;
	qwl_me_t me = QWL_API_Me();
	const qwl_mode_t *mode = &qwl_mock_modes[ladder_mode];
	qwl_season_t S;
	qwl_rect_t region_box, season_box, win;
	int ss;

	QWL_API_Season(&S);
	SeasonOptions(&S);
	if ((ss = SeasonPicked()) < 0 && sopt.listed) {   // a season no longer listed: the live ladder
		ladder_season = 0;
		ss = SeasonPicked();
	}
	QWL_API_Ladder(mode->id, ladder_region_ids[ladder_region], ladder_season, &L);

	// the title: the season and region over it, how many are ranked under it; the season's clock on the right
	e = HeaderIn(0, 0, 0.6f); old = PushAlpha(e);
	{
		qwl_text_t k = TLabel(12, COL_ACCENT), t = THead(56, COL_WHITE), sub = TLabel(11, COL_FG_DIM), ends = TLabel(11, COL_WHITE);
		const char *season = ladder_season && ss >= 0 ? sopt.labels[ss] : S.number > 0 ? va("SEASON %d", S.number) : S.state == QWL_LADDER_READY ? "OFF SEASON" : "SEASON";
		float ty;
		k.track = 0.3f; t.track = 0.02f; sub.track = 0.3f; ends.track = 0.3f;
		UI_TextAt(m, y, k, va("%s  -  %s", season, ladder_regions[ladder_region]));
		ty = y + UI_CapHeight(k) + 14;
		UI_TextAt(m, ty, t, va("%s LADDER", UI_Upper(mode->label)));
		UI_TextAt(m, ty + UI_CapHeight(t) + 14, sub, L.state == QWL_LADDER_LOADING ? "LOADING..."
		          : va("TOP %d  -  %s RANKED%s", L.count, FmtThousands(L.total), ladder_season ? "  -  FINAL STANDINGS" : ""));
		if (S.ends_at > 0 && !ladder_season) {   // the clock: the live season's only
			double now = (double)time(NULL), left = S.ends_at - now;
			float done = (float)bound(0.0, (now - S.starts_at) / (S.ends_at - S.starts_at), 1.0), bw = 280;
			int days = (int)ceil(left / 86400.0), hours = (int)ceil(left / 3600.0);
			const char *ends_in = left <= 0 ? "ENDING NOW" : hours <= 48 ? va("ENDS IN %d HOUR%s", hours, hours == 1 ? "" : "S")
			                                                      : va("ENDS IN %d DAYS", days);
			UI_TextBox(Rect(m + w - bw, ty + 6, bw, 0), ends, HA_RIGHT, VA_TOP, ends_in);
			UI_Fill(Rect(m + w - bw, ty + 30, bw, 5), COL_SURFACE_3);
			UI_Fill(Rect(m + w - bw, ty + 30, bw * done, 5), COL_ACCENT);
		}
		y = ty + UI_CapHeight(t) + 14 + UI_CapHeight(sub) + 26;
	}
	PopAlpha(old);

	// the filters: the search on the left; the season, the region and the statistics on the right
	e = HeaderIn(1, 0.06f, 0.6f); old = PushAlpha(e);
	UI_TextField(HIT_LSEARCH, Rect(m, y, LF_SEARCH_W, LF_H), Search(), "SEARCH A PLAYER", search_on, false);
	UI_Button(HIT_LSTATS, Rect(m + w - LF_STATS_W, y, LF_STATS_W, LF_H), BTN_MUTED, "STATISTICS", 0);
	region_box = Rect(m + w - LF_STATS_W - LF_GAP - LF_REGION_W, y, LF_REGION_W, LF_H);
	season_box = Rect(region_box.x - LF_GAP - LF_SEASON_W, y, LF_SEASON_W, LF_H);
	PopAlpha(old);
	y += LF_H + 18;

	// the list in its window, the ways through it in the band under it
	win = Rect(m, y, w, PAGE_BOTTOM - LADDER_PAGER_BAND - y);
	list_h = win.h;
	UI_ScrollStep(&ladder_scroll, dt);
	UI_HitBounds(win);   // a row half out of the window answers where it shows
	list = Draw_LadderList(win, &L, me.username);
	UI_HitBoundsEnd();
	ladder_scroll.max = max(0.0f, list - LR_GAP - win.h);
	e = LadderIn(4, 0.05f, 0.6f); old = PushAlpha(e);
	Draw_LadderPager(m + w / 2, PAGE_BOTTOM - LADDER_PAGER_BAND + (LADDER_PAGER_BAND - LADDER_PAGER_H) / 2);
	PopAlpha(old);

	// the dropdowns last: open, a list lies over the rows (light boxes: they stand off the room)
	e = HeaderIn(1, 0.06f, 0.6f); old = PushAlpha(e);
	UI_DropdownLook(season_box, HIT_LSEASON, sopt.shown, sopt.n, ss, ladder_drop == LDROP_SEASON, &ui_drop_light);
	UI_DropdownLook(region_box, HIT_LREGION, ladder_regions, LADDER_REGIONS, ladder_region, ladder_drop == LDROP_REGION, &ui_drop_light);
	PopAlpha(old);
}

// ---------------------------------------------------------------------------
// the page

static qbool Ladder_Click(int id)
{
	int was_open = ladder_drop;
	ladder_drop = LDROP_NONE;        // any click closes a dropdown (its box toggles it, below)
	search_on = id == HIT_LSEARCH;   // ...and takes the keys from the search, but its own
	if (id == HIT_LREGION || id == HIT_LSEASON) {
		int which = id == HIT_LREGION ? LDROP_REGION : LDROP_SEASON;
		ladder_drop = was_open == which ? LDROP_NONE : which;
		UI_Sound(QWL_SND_TICK);
	}
	else if (id >= HIT_LSEASON_OPT0 && id <= HIT_LSEASON_LAST) {
		int i = id - HIT_LSEASON_OPT0;
		if (i >= sopt.n) return true;   // past its options: outside it (closed above)
		if (ladder_season != sopt.ids[i]) {
			ladder_season = sopt.ids[i];
			Ladder_Restart();
		}
		UI_Sound(QWL_SND_TICK);
	}
	else if (id >= HIT_LREGION_OPT0 && id <= HIT_LREGION_OPT3) {
		if (ladder_region != id - HIT_LREGION_OPT0) {
			ladder_region = id - HIT_LREGION_OPT0;
			Ladder_Restart();
		}
		UI_Sound(QWL_SND_TICK);
	}
	else if (id == HIT_LREGION_OUT || id == HIT_LSEARCH) { /* closed above; the search took the keys */ }
	else if (id >= HIT_LROW0 && id <= HIT_LROW_LAST) Profile_Open(lrow_names[id - HIT_LROW0]);
	else if (id == HIT_LSTATS) { QWL_API_OpenSite(va("/ladder/statistics?mode=%s", qwl_mock_modes[ladder_mode].id)); UI_Sound(QWL_SND_TICK); }
	else if (id == HIT_LGOME) {   // you, in the middle of the window (not on it: nothing to go to)
		if (me_at < 0) return true;
		ladder_scroll.to = bound(0, me_at - list_h / 2 + LR_H / 2, ladder_scroll.max);
		UI_Sound(QWL_SND_TICK);
	}
	else if (id == HIT_LFIRST) ladder_scroll.to = 0;
	else if (id == HIT_LPREV) UI_ScrollBy(&ladder_scroll, -list_h);
	else if (id == HIT_LNEXT) UI_ScrollBy(&ladder_scroll, list_h);
	else if (id == HIT_LLAST) ladder_scroll.to = ladder_scroll.max;
	else return false;
	return true;
}

static qbool Ladder_Key(int key, wchar unichar)
{
	if (key == K_MWHEELUP || key == K_MWHEELDOWN || key == K_UPARROW || key == K_DOWNARROW || key == K_PGUP || key == K_PGDN)
		return false;   // the list scrolls, whatever has the keys
	if (key == K_ESCAPE && ladder_drop != LDROP_NONE) { ladder_drop = LDROP_NONE; return true; }
	if (key == K_BACKSPACE && !search_on && Search()->text[0]) search_on = true;   // fixing what was typed: not BACK out of the page
	if (search_on) {   // the search has the keys: ESC / ENTER give them back
		char before[sizeof(ladder_search.text)];
		if (key == K_ESCAPE || key == K_ENTER || key == KP_ENTER) {
			search_on = false;
			return true;
		}
		strlcpy(before, Search()->text, sizeof(before));
		CEditBox_Key(Search(), key, unichar);
		if (strcmp(before, Search()->text)) UI_ScrollReset(&ladder_scroll);   // another filter: from the top
		return true;
	}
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
	QWL_API_Ladder(qwl_mock_modes[ladder_mode].id, ladder_region_ids[ladder_region], ladder_season, &l);
}

static void Ladder_Persist(qwl_persist_t *p)
{
	PERSIST(p, ladder_mode);
	PERSIST(p, ladder_region);
	PERSIST(p, ladder_season);
	PERSIST(p, ladder_t0);
	PERSIST(p, ladder_scroll);
}

// Out of it (BACK, ESC): home.
static void Ladder_Back(void)
{
	Page_Go(TAB_HOME);
}

// Its modes, in the top bar beside BACK.
static int Ladder_ModeNow(void)
{
	return ladder_mode;
}

static const char *Ladder_ModeLabel(int i)
{
	return qwl_mock_modes[i].label;
}

static const qwl_navtabs_t ladder_topnav = { Ladder_ModeLabel, QWL_MODES, Ladder_ModeNow, Ladder_Mode };

const qwl_page_t page_ladder = { .draw = Draw_Ladder, .enter = Ladder_Enter, .click = Ladder_Click, .key = Ladder_Key,
                                 .scroll = &ladder_scroll, .hover = Ladder_Hover, .prefetch = Ladder_Prefetch, .persist = Ladder_Persist,
                                 .topnav = &ladder_topnav, .back = Ladder_Back };

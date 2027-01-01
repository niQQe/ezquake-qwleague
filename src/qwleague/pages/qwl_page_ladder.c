/*
QWLeague screen — LADDER, after Overwatch's leaderboard: a place of its own,
the top bar holding BACK and the modes (ladder_topnav). The title on the left
(the season and region over it, how many are ranked under it), the season's
clock on the right; a row of filters (RANKINGS or STATISTICS, the search, the
season, the region). STATISTICS, as the website's: the mode's players by their
averages (qwl_page_stats.c) in the list's place. RANKINGS:
the list from #1 down in its own window, a row a player:
the place on a light plate, the tier and the points, the portrait, the name
and the tier's name, and along the rest how many games, W-L, the win rate
and the last five. Under it the ways through it
(GO TO ME, the top, a page up / down, the bottom). Everything arrives
staggered: the title, the filters, the rows top down.
*/

#include "qwl_menu.h"
#include "qwl_match.h"
#include "qwl_page_stats.h"

#define LADDER_ROWS       24    // rows drawn in the list's window at most
#define LF_H              40    // the filters' row: its height...
#define LF_GAP            12    // ...between them
#define LF_VIEW_GAP       22    // ...after RANKINGS / STATISTICS
#define LF_SEARCH_W       340   // ...the search's width, the season's, the region's
#define LF_SEASON_W       180
#define LF_REGION_W       220
#define LADDER_PAGER_BAND 76    // under the list: the band the pager sits in...
#define LADDER_PAGER_H    40    // ...its buttons' height (centred in it)
#define LR_PIP            20    // a last-five chip
#define LE_H              300   // no one on the ladder: its panel this tall at most...
#define LE_ART_A          0.32f // ...the mode's art (PLAY's tile's, grey and still) this faint on its right

enum { LADDER_RANKS, LADDER_STATS };   // the page's two views
enum {
	HIT_LROW0 = QWL_HITS_LADDER, HIT_LROW_LAST = HIT_LROW0 + LADDER_ROWS - 1,   // rows on screen
	HIT_LSEARCH,
	HIT_LREGION, HIT_LREGION_OPT0, HIT_LREGION_OPT_LAST = HIT_LREGION_OPT0 + QWL_CONTINENTS - 1, HIT_LREGION_OUT,   // the region dropdown, its options (the continents), outside it
	// ...the season's: its options, then outside it (UI_DropdownLook's id + 1 + n, n options: anywhere in here past them)
	HIT_LSEASON, HIT_LSEASON_OPT0, HIT_LSEASON_LAST = HIT_LSEASON_OPT0 + SEASON_OPTS,
	HIT_LGOME, HIT_LFIRST, HIT_LPREV, HIT_LNEXT, HIT_LLAST,         // under the list
	HIT_LPLAY,                                                      // no one on it yet: PLAY the mode
	HIT_LVIEW0, HIT_LVIEW_LAST = HIT_LVIEW0 + LADDER_STATS          // RANKINGS, STATISTICS
};

static int    ladder_mode = 0;          // index into qwl_modes: a ranked one (below MATCH_BASES; the retired Team modes have no ladder)
static int    ladder_region = 0;        // index into qwl_continents
static int    ladder_season = 0;        // the season's id; 0: the one on now (live)
static int    ladder_view = LADDER_RANKS;
enum { LDROP_NONE, LDROP_REGION, LDROP_SEASON };
TRANSIENT static int    ladder_drop;              // the dropdown open (one at a time)
TRANSIENT static qwl_season_opts_t sopt = SEASON_OPTS_INIT;   // the season dropdown's options
TRANSIENT static double ladder_t0 = 0;  // rows' entrance clock: page enter, a mode or a region
static qwl_scroll_t ladder_scroll;      // the list scrolled in its window
TRANSIENT static char   lrow_names[LADDER_ROWS][40];   // who the row regions point at
TRANSIENT static CEditBox ladder_search;          // the search: names holding it
TRANSIENT static qbool  search_on;                // ...has the keys
TRANSIENT static float  me_at = -1;               // your row's place in the list (units from its top), -1 none
TRANSIENT static float  list_h;                   // the list's window
TRANSIENT static qwl_ladder_t ladder_snap;        // the ladder shown (QWL_API_Ladder copies in only what's newer; the prefetch's too)
#define FX_LADDER_HEX QWL_HITS_LADDER   // FX emitter ids (qwl_fx.h) have their own space: two per row from here

static void Ladder_Restart(void)
{
	ladder_drop = LDROP_NONE;
	ladder_t0 = UI_Now();
	UI_ScrollReset(&ladder_scroll);
	StatsPanel_Restart();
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
	m = (m + MATCH_BASES) % MATCH_BASES;
	if (m != ladder_mode) {
		ladder_mode = m;
		Ladder_Restart();
		Sound_Play(QWL_SND_TICK);
	}
}

void Ladder_Open(int mode)
{
	ladder_mode = (mode + MATCH_BASES) % MATCH_BASES;
	Page_Go(TAB_LADDER);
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

// A row, one box (Overwatch's, without its gaps), laid on the screen's
// pixels, left to right: the place on a light plate (the top three's in
// their colour; rounded where it ends the row, square where it meets the
// rest), the tier's emblem and the points, the portrait, the name and the
// tier's name, then games, W-L and win rate, the last five at its end. Yours
// edged in the accent. Still in placement (listed after the ranked): its
// place "?", the unranked emblem, no points, IN PLACEMENT for its tier.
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
	color_t tc = p->ranked ? QWL_RGB(tiers[ti].hex, 255) : COL_UNRANKED;
	color_t pc = p->ranked && rank <= 3 ? RankColor(rank, COL_FG) : COL_FG, plate = me ? COL_ROW_ME : hot ? COL_ROW_HOT : COL_ROW;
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

	// the row's box: rounded at both ends, one grey all along (hot, yours)
	UI_Box(row, plate);
	// the place: the card's left end in its colour (rounded there), square where the band starts
	UI_Card(place, pc);
	UI_Fill(Rect(UI_SnapX(place.x + QWL_RADIUS_SOFT), row.y, x1 - UI_SnapX(place.x + QWL_RADIUS_SOFT), row.h), pc);

	UI_TextBox(place, THead(rank >= 100 ? 22 : 28, COL_INK), HA_CENTER, VA_MIDDLE, p->ranked ? va("%d", rank) : "?");

	// the tier and the points
	if (p->ranked) Draw_TierBadge(Rect(pts.x + 14, cy - 18, 36, 36), ti, false);
	else UI_Pic(Rect(pts.x + 14, cy - 18, 36, 36), "tier-unranked", 1.0f);
	UI_TextBox(Rect(pts.x + 60, row.y, pts.w - 74, row.h), THead(21, p->ranked ? COL_WHITE : COL_FG_DIM), HA_RIGHT, VA_MIDDLE,
	           p->ranked ? FmtThousands(p->elo) : "-");

	// the portrait, the name
	if (me && qwl_hexframe.integer) {   // qwl_hexframe 1 (dev, this machine only): yours in the Overload hex frame
		float hs = face.h * 1.5f;
		Draw_HexFrame(RCentered(face, hs, hs), HFRAME_OVERLOAD, p->avatar, "hooded", FX_LADDER_HEX + (id - HIT_LROW0) * 2);
	}
	else UI_Avatar(face, p->avatar, 1.0f);
	{
		qwl_text_t nm = TS(F_DISPLAY, 17, 0.02f, COL_WHITE), tl = TLabel(9, tc);
		float top = cy - (UI_CapHeight(nm) + 9 + UI_CapHeight(tl)) / 2;
		tl.track = 0.3f;
		Draw_NameLine(name.x + 16, top, nm, p->name, p->country, me);
		UI_TextAt(name.x + 16, top + UI_CapHeight(nm) + 9, tl, p->ranked ? tiers[ti].label : "IN PLACEMENT");
	}

	// the rest: games, W-L, win rate, the last five
	{
		qwl_text_t v = THead(15, COL_WHITE);
		float pips = FormWidth(LR_PIP), r = rest.x + rest.w - LR_END - pips;
		Draw_Form(r, cy, LR_PIP, p->form);
		r -= LR_RATE_R;
		UI_TextBox(Rect(r - LR_STAT_W, row.y, LR_STAT_W, row.h), v, HA_RIGHT, VA_MIDDLE, va("%d%% WIN RATE", WinRate(p)));
		r -= LR_WL_R;
		Draw_Record(r, cy, 15, p->wins, p->losses);
		r -= LR_GAMES_R;
		UI_TextBox(Rect(r - LR_STAT_W, row.y, LR_STAT_W, row.h), v, HA_RIGHT, VA_MIDDLE, va("%d GAMES PLAYED", p->matches));
	}
	if (me) UI_NineSlice(row, QWL_RADIUS_SOFT, "rim-accent", 1.0f);
	UI_Region(id, row);
	UI_GrowEnd();
}

// Placeholder row while the ladder loads: its shape (snapped, as a row's),
// the place's plate, two bars where the name goes, a sheen along it.
static void Draw_LadderSkeleton(qwl_rect_t row, int i)
{
	float ph = (float)fmod(UI_AnimTime() * 0.8 - i * 0.08, 1.4), x1, x2;
	row = UI_SnapRect(row);
	x1 = UI_SnapX(row.x + LR_RANK_W);
	x2 = UI_SnapX(x1 + LR_PTS_W);
	UI_Box(row, COL_ROW);
	UI_Card(Rect(row.x, row.y, x1 - row.x, row.h), COL_SURFACE_3);
	UI_Fill(Rect(UI_SnapX(row.x + QWL_RADIUS_SOFT), row.y, x1 - UI_SnapX(row.x + QWL_RADIUS_SOFT), row.h), COL_SURFACE_3);
	UI_NineSlice(Rect(x2 + row.h + 16, row.y + row.h / 2 - 12, 150, 10), 4, "rr-surface-3", 1.0f);
	UI_NineSlice(Rect(x2 + row.h + 16, row.y + row.h / 2 + 4, 90, 8), 3, "rr-surface-3", 1.0f);
	if (ph < 1.0f) UI_Pic(Rect(row.x - 200 + (row.w + 400) * ph, row.y, 200, row.h), "glow-line", 0.12f);
}

// A word across the list's window (nobody found).
static void Draw_LadderNote(qwl_rect_t r, const char *head, const char *line)
{
	float e = LadderIn(0, 0, 0.6f), old = PushAlpha(e);
	qwl_rect_t box = Rect(r.x, r.y + 20 * (1 - e), r.w, 120);
	UI_Box(box, COL_ROW);
	UI_TextBox(Rect(box.x, box.y + 36, box.w, 0), THead(16, COL_FG), HA_CENTER, VA_TOP, head);
	UI_TextBox(Rect(box.x, box.y + 64, box.w, 0), TBody(11, COL_FG_DIM), HA_CENTER, VA_TOP, line);
	PopAlpha(old);
}

// No one on the ladder (this season's, or none finished the one looked at):
// a panel across the window's top - on its right the mode's art from PLAY's
// tile, grey, still and faint, cut only by the panel; on its left the mode
// in its colour, the headline, a line, and (the season on now) PLAY it.
// Returns its height.
static float Draw_LadderEmpty(qwl_rect_t win)
{
	int base = Match_BaseOf(ladder_mode);
	float e = LadderIn(0, 0, 0.6f), old = PushAlpha(e), x, y, a;
	qwl_rect_t r = Rect(win.x, win.y + 20 * (1 - e), win.w, min(win.h, LE_H));
	qwl_text_t k = TLabel(11, Match_ModeColor(base, 255)), hd = THead(34, COL_WHITE), b = TBody(13, COL_FG_2);
	const char *mode = UI_Upper(qwl_modes[ladder_mode].label);
	k.track = 0.35f; hd.track = 0.02f;
	UI_Box(r, COL_ROW);
	a = PushAlpha(LE_ART_A);
	Match_DrawModeArtRight(base, r, RInset(r, 1), 99, true);
	PopAlpha(a);
	x = r.x + 56;
	y = r.y + (r.h - (UI_CapHeight(k) + 18 + UI_CapHeight(hd) + 18 + UI_CapHeight(b) + (ladder_season ? 0 : 34 + 46))) / 2;
	UI_TextAt(x, y, k, va("%s  LADDER", mode));
	y += UI_CapHeight(k) + 18;
	UI_TextAt(x, y, hd, ladder_season ? "NO ONE FINISHED THIS SEASON HERE" : "NO ONE ON THIS LADDER YET");
	y += UI_CapHeight(hd) + 18;
	UI_TextAt(x, y, b, ladder_season ? "No one was ranked on this ladder when the season ended."
	                                 : va("Win your first ranked %s match to take the top spot.", qwl_modes[ladder_mode].label));
	if (!ladder_season)
		UI_Button(HIT_LPLAY, Rect(x, y + UI_CapHeight(b) + 34, 240, 46), BTN_PRIMARY, va("PLAY %s", mode), 0.2f);
	PopAlpha(old);
	return r.h;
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
	if (L->state == QWL_LADDER_FAILED) {   // (in the window, all of it: a large UI scale leaves it short)
		float h = min(win.h, FETCH_PANEL_H);
		Draw_Fetch(Rect(win.x, win.y, win.w, h), L->state, "THE LADDER", L->error);
		return h;
	}
	if (!L->count) return Draw_LadderEmpty(win);
	UI_ClipBegin(Rect(win.x - WP_GROW, win.y, win.w + 2 * WP_GROW, win.h));   // room across for a row growing under the pointer
	for (i = 0; i < L->count; i++) {
		qbool me = !strcasecmp(L->rows[i].name, me_name);
		if (!SearchShows(&L->rows[i])) continue;
		if (me) me_at = y - (win.y - ladder_scroll.pos);
		if (y + LR_H >= win.y && y <= win.y + win.h && slot >= LADDER_ROWS) QWL_TableFull("ladder rows (LADDER_ROWS)", LADDER_ROWS);   // (in the window, not drawn)
		else if (y + LR_H >= win.y && y <= win.y + win.h) {   // in the window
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

// What's under the title: how many are ranked, or on the statistics' board.
static const char *Ladder_Sub(const qwl_ladder_t *L)
{
	int total, min_maps;
	if (ladder_view == LADDER_STATS)
		return !StatsPanel_Size(&total, &min_maps) ? "" : total == 1 ? va("1 PLAYER  -  AT LEAST %d MAPS PLAYED", min_maps)
		       : va("%s PLAYERS  -  AT LEAST %d MAPS PLAYED", FmtThousands(total), min_maps);
	return L->state == QWL_LADDER_FAILED ? "STANDINGS UNAVAILABLE" : L->state != QWL_LADDER_READY ? "LOADING..."
	       : va("TOP %d  -  %s RANKED%s", L->count, FmtThousands(L->total), ladder_season ? "  -  FINAL STANDINGS" : "");
}

// The season's clock, at `right`, from y: how long's left, a bar of how much is gone.
static void Draw_SeasonClock(float right, float y, const qwl_season_t *S)
{
	qwl_text_t t = TLabel(11, COL_WHITE);
	double now = (double)time(NULL), left = S->ends_at - now, span = S->ends_at - S->starts_at;
	float done = span > 0 ? (float)bound(0.0, (now - S->starts_at) / span, 1.0) : 1.0f, bw = 280;   // (no length to it: all of it gone)
	int days = (int)ceil(left / 86400.0), hours = (int)ceil(left / 3600.0);
	t.track = 0.3f;
	UI_TextBox(Rect(right - bw, y, bw, 0), t, HA_RIGHT, VA_TOP, left <= 0 ? "ENDING NOW"
	           : hours <= 48 ? va("ENDS IN %d HOUR%s", hours, hours == 1 ? "" : "S") : va("ENDS IN %d DAYS", days));
	UI_Fill(Rect(right - bw, y + 24, bw, 5), COL_SURFACE_3);
	UI_Fill(Rect(right - bw, y + 24, bw * done, 5), COL_ACCENT);
}

// The title from (m, y), w wide: the season and region over it, how many
// under it, the season's clock on the right. Where the filters start.
static float Draw_LadderTitle(float m, float y, float w, const qwl_ladder_t *L, const qwl_season_t *S)
{
	qwl_text_t k = TLabel(12, COL_ACCENT), t = THead(56, COL_WHITE), sub = TLabel(11, COL_FG_DIM);
	int ss = Season_Index(&sopt, ladder_season);
	const char *season = ladder_season && ss >= 0 ? sopt.labels[ss] : S->number > 0 ? Season_Name(S->name, S->number)
	                     : S->state == QWL_LADDER_READY ? "OFF SEASON" : "SEASON";
	k.track = 0.3f; t.track = 0.02f; sub.track = 0.3f;
	UI_TextAt(m, y, k, va("%s  -  %s", season, qwl_continents[ladder_region].name));
	y += UI_CapHeight(k) + 14;
	if (S->ends_at > 0 && !ladder_season) Draw_SeasonClock(m + w, y + 6, S);   // (the live season's only)
	UI_TextAt(m, y, t, va("%s %s", UI_Upper(qwl_modes[ladder_mode].label), ladder_view == LADDER_STATS ? "STATISTICS" : "LADDER"));
	y += UI_CapHeight(t) + 14;
	UI_TextAt(m, y, sub, Ladder_Sub(L));
	return y + UI_CapHeight(sub) + 26;
}

// The filters from the left: RANKINGS or STATISTICS, then the search, or the
// statistics' categories (no room beside the dropdowns, which start at
// `right`: on a line of their own under them). Where the list starts.
static float Draw_LadderFilters(float m, float y, float right)
{
	static const char *const views[LADDER_STATS + 1] = { "RANKINGS", "STATISTICS" };
	qwl_pickrow_t v = { views, LADDER_STATS + 1, ladder_view, HIT_LVIEW0, false };
	float x = m + UI_PickRow(m, y, LF_H, &v) + LF_VIEW_GAP;
	if (ladder_view == LADDER_RANKS)
		UI_TextField(HIT_LSEARCH, Rect(x, y, LF_SEARCH_W, LF_H), Search(), "SEARCH A PLAYER", search_on, FIELD_PLAIN);
	else {
		if (x + StatsPanel_CategoriesWidth(LF_H) > right - LF_GAP) {
			x = m;
			y += LF_H + LF_GAP;
		}
		StatsPanel_Categories(x, y, LF_H, true);
	}
	return y + LF_H + 18;
}

// RANKINGS: the list in its window, the ways through it in the band under it.
static void Draw_LadderRanks(float m, float y, float w, const qwl_ladder_t *L)
{
	qwl_rect_t win = Rect(m, y, w, PAGE_BOTTOM - LADDER_PAGER_BAND - y);
	float list, old;
	list_h = win.h;
	UI_HitBounds(win);   // a row half out of the window answers where it shows
	list = Draw_LadderList(win, L, Me_Now()->username);
	UI_HitBoundsEnd();
	ladder_scroll.max = max(0.0f, list - LR_GAP - win.h);
	old = PushAlpha(LadderIn(4, 0.05f, 0.6f));
	if (L->count)   // (no rows: nothing to page through)
		Draw_LadderPager(m + w / 2, PAGE_BOTTOM - LADDER_PAGER_BAND + (LADDER_PAGER_BAND - LADDER_PAGER_H) / 2);
	PopAlpha(old);
}

// STATISTICS: the panel scrolled in the same window, down to the page's foot.
static void Draw_LadderStats(float m, float y, float w)
{
	qwl_stats_of_t of = { NULL };
	float end;
	of.mode = qwl_modes[ladder_mode].id;
	of.region = qwl_continents[ladder_region].id;
	of.season = ladder_season;
	list_h = PAGE_BOTTOM - y;
	UI_ClipBegin(Rect(m - WP_GROW, y - 2, w + 2 * WP_GROW, list_h + 2));
	end = StatsPanel_Draw(m, y - ladder_scroll.pos, w, &of) + ladder_scroll.pos;
	UI_ClipEnd();
	ladder_scroll.max = max(0.0f, end + WP(24) - PAGE_BOTTOM);
}

#define LADDER_TOP (BAR_H + 26)   // the title's top
static void Draw_Ladder(float dt)
{
	float m = PageMargin(), w = CW - 2 * m, y, fy, old;
	const qwl_ladder_t *L = &ladder_snap;
	static qwl_season_t S;   // a snapshot: QWLA_CacheGet copies only what's newer
	const char *regions[QWL_CONTINENTS];
	qwl_rect_t region_box, season_box;
	int i;

	QWL_API_Season(&S);
	Season_Options(&sopt, &S);
	Season_Keep(&sopt, &ladder_season);
	QWL_API_Ladder(qwl_modes[ladder_mode].id, qwl_continents[ladder_region].id, ladder_season, &ladder_snap);

	old = PushAlpha(HeaderIn(0, 0, 0.6f));
	fy = Draw_LadderTitle(m, LADDER_TOP, w, L, &S);
	PopAlpha(old);

	// the filters: what's shown and the search on the left; the season and the region on the right
	region_box = Rect(m + w - LF_REGION_W, fy, LF_REGION_W, LF_H);
	season_box = Rect(region_box.x - LF_GAP - LF_SEASON_W, fy, LF_SEASON_W, LF_H);
	old = PushAlpha(HeaderIn(1, 0.06f, 0.6f));
	y = Draw_LadderFilters(m, fy, season_box.x);
	PopAlpha(old);

	UI_ScrollStep(&ladder_scroll, dt);
	if (ladder_view == LADDER_STATS) Draw_LadderStats(m, y, w);
	else Draw_LadderRanks(m, y, w, L);

	// the dropdowns last: open, a list lies over the rows (light boxes: they stand off the room)
	old = PushAlpha(HeaderIn(1, 0.06f, 0.6f));
	UI_DropdownLook(season_box, HIT_LSEASON, sopt.shown, sopt.n, Season_Index(&sopt, ladder_season),
	                ladder_drop == LDROP_SEASON, &ui_drop_light);
	for (i = 0; i < QWL_CONTINENTS; i++) regions[i] = qwl_continents[i].name;
	UI_DropdownLook(region_box, HIT_LREGION, regions, QWL_CONTINENTS, ladder_region, ladder_drop == LDROP_REGION, &ui_drop_light);
	PopAlpha(old);
}

// ---------------------------------------------------------------------------
// the page

static qbool Ladder_Click(int id)
{
	int was_open = ladder_drop, stats = StatsPanel_Click(id);
	ladder_drop = LDROP_NONE;        // any click closes a dropdown (its box toggles it, below)
	search_on = id == HIT_LSEARCH;   // ...and takes the keys from the search, but its own
	if (stats != STATS_NOT_MINE) {
		if (stats == STATS_TURNED) UI_ScrollReset(&ladder_scroll);
		return true;
	}
	if (id >= HIT_LVIEW0 && id <= HIT_LVIEW_LAST) {
		if (ladder_view != id - HIT_LVIEW0) {
			ladder_view = id - HIT_LVIEW0;
			Ladder_Restart();
		}
		Sound_Play(QWL_SND_TICK);
	}
	else if (id == HIT_LREGION || id == HIT_LSEASON) {
		int which = id == HIT_LREGION ? LDROP_REGION : LDROP_SEASON;
		ladder_drop = was_open == which ? LDROP_NONE : which;
		Sound_Play(QWL_SND_TICK);
	}
	else if (id >= HIT_LSEASON_OPT0 && id <= HIT_LSEASON_LAST) {
		int i = id - HIT_LSEASON_OPT0;
		if (i >= sopt.n) return true;   // past its options: outside it (closed above)
		if (ladder_season != sopt.ids[i]) {
			ladder_season = sopt.ids[i];
			Ladder_Restart();
		}
		Sound_Play(QWL_SND_TICK);
	}
	else if (id >= HIT_LREGION_OPT0 && id <= HIT_LREGION_OPT_LAST) {
		if (ladder_region != id - HIT_LREGION_OPT0) {
			ladder_region = id - HIT_LREGION_OPT0;
			Ladder_Restart();
		}
		Sound_Play(QWL_SND_TICK);
	}
	else if (id == HIT_LREGION_OUT || id == HIT_LSEARCH) { /* closed above; the search took the keys */ }
	else if (id >= HIT_LROW0 && id <= HIT_LROW_LAST) Profile_Open(lrow_names[id - HIT_LROW0]);
	else if (id == HIT_LGOME) {   // you, in the middle of the window (not on it: nothing to go to)
		if (me_at < 0) return true;
		ladder_scroll.to = bound(0, me_at - list_h / 2 + LR_H / 2, ladder_scroll.max);
		Sound_Play(QWL_SND_TICK);
	}
	else if (id == HIT_LPLAY) {   // PLAY, this mode picked (searching: the mode looked at, the search left as it is)
		Match_Pick(Match_QueueState() == Q_IDLE ? ladder_mode : Match_BaseOf(ladder_mode));
		Page_Go(TAB_PLAY);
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
	// fixing what was typed: not BACK out of the page
	if (key == K_BACKSPACE && ladder_view == LADDER_RANKS && !search_on && Search()->text[0]) search_on = true;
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
	if (key >= '1' && key < '1' + MATCH_BASES) { Ladder_Mode(key - '1'); return true; }
	return false;
}

static void Ladder_Hover(int id)
{
	if (id >= HIT_LROW0 && id <= HIT_LROW_LAST) Prefetch_Player(lrow_names[id - HIT_LROW0]);
	else StatsPanel_Hover(id);
}

static void Ladder_Prefetch(void)
{
	QWL_API_Ladder(qwl_modes[ladder_mode].id, qwl_continents[ladder_region].id, ladder_season, &ladder_snap);
}

static void Ladder_Persist(qwl_persist_t *p)
{
	PERSIST(p, ladder_mode);
	PERSIST(p, ladder_region);
	PERSIST(p, ladder_season);
	PERSIST(p, ladder_view);
	PERSIST(p, ladder_scroll);
	StatsPanel_Persist(p);   // (the tournaments' too: once, here)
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
	return qwl_modes[i].label;
}

static const qwl_navtabs_t ladder_topnav = { .label = Ladder_ModeLabel, .count = MATCH_BASES,
                                             .selected = Ladder_ModeNow, .pick = Ladder_Mode };

const qwl_page_t page_ladder = { .draw = Draw_Ladder, .enter = Ladder_Enter, .click = Ladder_Click, .key = Ladder_Key,
                                 .scroll = &ladder_scroll, .hover = Ladder_Hover, .prefetch = Ladder_Prefetch, .persist = Ladder_Persist,
                                 .topnav = &ladder_topnav, .back = Ladder_Back };

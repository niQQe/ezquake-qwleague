/*
QWLeague screen — the statistics panel (qwl_page_stats.h), the website's
PopulationStatsPanel: who leads the whole board in each of the category's
headline figures, on cards; then the players, a page at a time, a row each:
the place, the portrait, the name (in a tournament, the team) and the
category's columns, under the families they're in. A column's heading sorts
the board by it (again: the other way); the sorted one is shaded down the
rows, each column's best on the page starred. A player opens their profile.
*/

#include "qwl_page_stats.h"

#define PS_LEADS    4            // the leaders' cards: how many...
#define PS_LEAD_H   WP(96)       // ...their height...
#define PS_LEAD_FACE WP(64)      // ...the portrait in one...
#define PS_LEAD_GAP WP(14)       // ...and apart
#define PS_FAMS_H   WP(24)       // over the rows: the families' line...
#define PS_HEADS_H  WP(38)       // ...and the columns' headings
#define PS_ROW_H    WP(52)       // a row...
#define PS_FACE     WP(36)       // ...its portrait...
#define PS_ROW_GAP  WP(6)
#define PS_PLACE_W  WP(70)       // ...its place's plate...
#define PS_TEAM_W   WP(240)      // ...its team (a tournament's)...
#define PS_COL_W    WP(131)      // ...a column, at most...
#define PS_COLS_MAX 8
#define PS_COLS_K   0.64f        // ...the columns together at most this much of the row (a narrow screen squeezes them)
#define PS_PAGER_H  WP(42)

enum {
	HIT_PS_CAT0 = QWL_HITS_STATS, HIT_PS_CAT_LAST = HIT_PS_CAT0 + 2,
	HIT_PS_COL0, HIT_PS_COL_LAST = HIT_PS_COL0 + PS_COLS_MAX - 1,
	HIT_PS_LEAD0, HIT_PS_LEAD_LAST = HIT_PS_LEAD0 + PS_LEADS - 1,
	HIT_PS_ROW0, HIT_PS_ROW_LAST = HIT_PS_ROW0 + QWL_PSTATS_PAGE - 1,
	HIT_PS_PREV, HIT_PS_NEXT
};
typedef char stats_hits_fit[HIT_PS_NEXT < QWL_HITS_STATS + 1000 ? 1 : -1];

// How a figure's said: what's before it, its decimals, what's after.
static const struct { const char *pre; int dec; const char *unit; } ps_says[QWL_ST_COUNT] = {
	[QWL_ST_RANK] = { "#", 0, "" }, [QWL_ST_RATING] = { "", 2, "" }, [QWL_ST_EFF] = { "", 0, "%" },
	[QWL_ST_FRAGS] = { "", 1, "" }, [QWL_ST_KD] = { "", 2, "" },
	[QWL_ST_SPREE] = { "", 0, "" }, [QWL_ST_QUAD_SPREE] = { "", 0, "" }, [QWL_ST_MATCHES] = { "", 0, "" },
	[QWL_ST_RL_TAKEN] = { "", 1, "" }, [QWL_ST_RL_KILLS] = { "", 1, "" },
	[QWL_ST_RL_DROPPED] = { "", 1, "" }, [QWL_ST_RL_XFER] = { "", 1, "" },
	[QWL_ST_LG_TAKEN] = { "", 1, "" }, [QWL_ST_LG_KILLS] = { "", 1, "" },
	[QWL_ST_LG_DROPPED] = { "", 1, "" }, [QWL_ST_LG_XFER] = { "", 1, "" },
	[QWL_ST_RA] = { "", 1, "" }, [QWL_ST_YA] = { "", 1, "" }, [QWL_ST_GA] = { "", 1, "" }, [QWL_ST_MH] = { "", 1, "" },
	[QWL_ST_QUAD] = { "", 1, "" }, [QWL_ST_PENT] = { "", 1, "" }, [QWL_ST_RING] = { "", 1, "" },
};

// A column: its figure, its heading; pic: the heading's picture (NULL: its words), as wide as aspect x its height.
typedef struct { qwl_stat_t st; const char *head, *pic; float aspect; } ps_col_t;
typedef struct { const char *name; int n; } ps_fam_t;                                // a family and how many columns are in it
typedef struct { qwl_stat_t st; const char *label; } ps_lead_t;
typedef struct {
	const char *label;
	const ps_col_t *cols; int n_cols;
	const ps_fam_t *fams; int n_fams;
	ps_lead_t leads[PS_LEADS];
	qwl_stat_t first;                   // what it's sorted by till a heading's pressed
} ps_cat_t;

static const ps_col_t ps_general[] = {   // (the first, and its family: a ladder's only)
	{ QWL_ST_RANK, "RANK" }, { QWL_ST_RATING, "QWLR" }, { QWL_ST_EFF, "EFF %" }, { QWL_ST_FRAGS, "AVG FRAGS" }, { QWL_ST_KD, "K/D" },
	{ QWL_ST_SPREE, "FRAGSTREAK" }, { QWL_ST_QUAD_SPREE, "QUAD SPREE" }, { QWL_ST_MATCHES, "MATCHES" },
};
static const ps_fam_t ps_general_fams[] = { { "LADDER", 1 }, { "RATING", 1 }, { "COMBAT", 3 }, { "RECORDS", 2 }, { "GAMES", 1 } };
static const ps_col_t ps_weapon[] = {
	{ QWL_ST_RL_TAKEN, "TAKEN" }, { QWL_ST_RL_KILLS, "KILLS" }, { QWL_ST_RL_DROPPED, "DROPPED" }, { QWL_ST_RL_XFER, "TRANSFERS" },
	{ QWL_ST_LG_TAKEN, "TAKEN" }, { QWL_ST_LG_KILLS, "KILLS" }, { QWL_ST_LG_DROPPED, "DROPPED" }, { QWL_ST_LG_XFER, "TRANSFERS" },
};
static const ps_fam_t ps_weapon_fams[] = { { "ROCKET LAUNCHER  -  A MAP", 4 }, { "LIGHTNING GUN  -  A MAP", 4 } };
static const ps_col_t ps_item[] = {
	{ QWL_ST_RA, "RED ARMOR", "items/red-armor", 1.34f }, { QWL_ST_YA, "YELLOW ARMOR", "items/yellow-armor", 1.34f },
	{ QWL_ST_GA, "GREEN ARMOR", "items/green-armor", 1.34f }, { QWL_ST_MH, "MEGA HEALTH", "items/mega-health", 1.02f },
	{ QWL_ST_QUAD, "QUAD DAMAGE", "items/quad", 0.72f }, { QWL_ST_PENT, "PENTAGRAM", "items/pent", 0.95f },
	{ QWL_ST_RING, "RING", "items/ring", 0.96f },
};
static const ps_fam_t ps_item_fams[] = { { "ARMOR & HEALTH  -  A MAP", 4 }, { "POWERUPS  -  A MAP", 3 } };
#define N_OF(a) ((int)(sizeof(a) / sizeof((a)[0])))
#define PS_CATS 3
static const ps_cat_t ps_cats[PS_CATS] = {
	{ "GENERAL", ps_general, N_OF(ps_general), ps_general_fams, N_OF(ps_general_fams),
	  { { QWL_ST_EFF, "MOST EFFICIENT" }, { QWL_ST_FRAGS, "TOP FRAGGER" }, { QWL_ST_KD, "BEST K/D" }, { QWL_ST_SPREE, "LONGEST STREAK" } },
	  QWL_ST_EFF },
	{ "WEAPON CONTROL", ps_weapon, N_OF(ps_weapon), ps_weapon_fams, N_OF(ps_weapon_fams),
	  { { QWL_ST_RL_TAKEN, "RL TAKEN" }, { QWL_ST_RL_KILLS, "RL KILLS" }, { QWL_ST_LG_TAKEN, "LG TAKEN" },
	    { QWL_ST_LG_KILLS, "LG KILLS" } },
	  QWL_ST_RL_TAKEN },
	{ "ITEM CONTROL", ps_item, N_OF(ps_item), ps_item_fams, N_OF(ps_item_fams),
	  { { QWL_ST_RA, "RED ARMOR" }, { QWL_ST_MH, "MEGA HEALTH" }, { QWL_ST_QUAD, "QUAD DAMAGE" }, { QWL_ST_PENT, "PENTAGRAM" } },
	  QWL_ST_RA },
};
typedef char stats_cats_fit[HIT_PS_CAT_LAST - HIT_PS_CAT0 + 1 == PS_CATS ? 1 : -1];
typedef char stats_cols_fit[N_OF(ps_general) <= PS_COLS_MAX && N_OF(ps_weapon) <= PS_COLS_MAX && N_OF(ps_item) <= PS_COLS_MAX ? 1 : -1];

static int   ps_cat;                              // the category (ps_cats)
static int   ps_by = QWL_ST_EFF;                  // ...sorted by this figure (a qwl_stat_t)...
static qbool ps_least_first;                      // ...the least first
static int   ps_page;                             // the board's page, 0 the first
TRANSIENT static char   ps_whose[128];            // the board it's on, by its name (another: from the top)...
TRANSIENT static qbool  ps_tourn;                 // ...a tournament's (no ranks)
TRANSIENT static double ps_t0 = -10;              // the panel's entrance clock
TRANSIENT static qwl_pstats_t  ps_asked;          // the page asked for...
TRANSIENT static qwl_pstats_t  ps_shown;          // ...and the last one in, on show till it is (a sort doesn't blink the table)...
TRANSIENT static int    ps_page_shown;            // ...which page of the board it is
TRANSIENT static qwl_pleader_t ps_lead[PS_LEADS];          // the leaders asked for (the category picked)...
TRANSIENT static qwl_pleader_t ps_lead_shown[PS_LEADS];    // ...and on show, with the page, of this category:
TRANSIENT static int    ps_cat_shown;                      // all of it swapped in at once, so nothing arrives empty
TRANSIENT static char   ps_names[QWL_PSTATS_PAGE][QWL_NAME_LEN], ps_lead_names[PS_LEADS][QWL_NAME_LEN];   // who a row's, a card's region is

static float PS_In(int i, float step, float dur)
{
	return Stagger(ViewClock(ps_t0), i, step, dur);
}

// A figure as it's said ("64%", "1.78", "#4"); none of it: "?" a rank, "-" the rest. va's ring.
static const char *PS_Say(qwl_stat_t st, float v)
{
	if (v <= QWL_STAT_NONE) return st == QWL_ST_RANK ? "?" : "-";
	return va("%s%.*f%s", ps_says[st].pre, ps_says[st].dec, v, ps_says[st].unit);
}

static void PS_Labels(const char *out[PS_CATS])
{
	int i;
	for (i = 0; i < PS_CATS; i++) out[i] = ps_cats[i].label;
}

float StatsPanel_Categories(float x, float y, float h, qbool soft)
{
	const char *labels[PS_CATS];
	qwl_pickrow_t p = { labels, PS_CATS, ps_cat, HIT_PS_CAT0, soft };
	PS_Labels(labels);
	return UI_PickRow(x, y, h, &p);
}

float StatsPanel_CategoriesWidth(float h)
{
	const char *labels[PS_CATS];
	qwl_pickrow_t p = { labels, PS_CATS, 0, 0, false };
	PS_Labels(labels);
	return UI_PickRowWidth(h, &p);
}

// ---------------------------------------------------------------------------
// whose, and what's asked for

static qbool PS_Settled(qwl_ladder_state_t st)
{
	return st == QWL_LADDER_READY || st == QWL_LADDER_FAILED;
}

// The category's leaders asked for (with the page, not after it); once it's
// on show, the other categories' too, so picking one waits on its page only.
static qbool PS_AskLeaders(const qwl_stats_of_t *of)
{
	static qwl_pleader_t ahead[PS_CATS][PS_LEADS];   // (main thread: snapshots only to warm the cache, one each)
	qbool all = true;
	int i, c;
	for (i = 0; i < PS_LEADS; i++) {
		QWL_API_StatLeader(of, ps_cats[ps_cat].leads[i].st, &ps_lead[i]);
		all &= PS_Settled(ps_lead[i].state);
	}
	if (ps_shown.state != QWL_LADDER_READY) return all;
	for (c = 0; c < PS_CATS; c++)
		for (i = 0; c != ps_cat && i < PS_LEADS; i++) QWL_API_StatLeader(of, ps_cats[c].leads[i].st, &ahead[c][i]);
	return all;
}

// The leaders asked for aren't the ones on show (another figure, or newer).
static qbool PS_LeadersNew(void)
{
	int i;
	for (i = 0; i < PS_LEADS; i++)
		if (ps_lead[i].gen != ps_lead_shown[i].gen || strcmp(ps_lead[i].key, ps_lead_shown[i].key)) return true;
	return false;
}

// On another board: its first page, arriving afresh; a tournament has no
// ranks to stay sorted by. Then this frame's page of it and its leaders,
// swapped in together once both are in (till then the last ones stay on).
static void PS_Follow(const qwl_stats_of_t *of)
{
	char whose[sizeof(ps_whose)];
	qwl_stat_sort_t sort;
	qbool leaders, first;
	if (of->slug) snprintf(whose, sizeof(whose), "%.63s|%d", of->slug, of->division);
	else snprintf(whose, sizeof(whose), "/%.15s|%.15s|%d", of->mode, of->region, of->season);
	ps_tourn = of->slug != NULL;
	if (strcmp(whose, ps_whose)) {
		if (ps_whose[0]) ps_page = 0;   // (none yet: a live reload, the page it was on)
		strlcpy(ps_whose, whose, sizeof(ps_whose));
		memset(&ps_shown, 0, sizeof(ps_shown));
	}
	if (of->slug && ps_by == QWL_ST_RANK) {
		ps_by = ps_cats[ps_cat].first;
		ps_least_first = false;
	}
	sort.by = (qwl_stat_t)bound(0, ps_by, QWL_ST_COUNT - 1);
	sort.least_first = ps_least_first;
	QWL_API_PlayerStats(of, sort, ps_page, &ps_asked);
	leaders = PS_AskLeaders(of);
	if (!PS_Settled(ps_asked.state) || (!leaders && ps_asked.state == QWL_LADDER_READY)) return;
	if (ps_asked.gen == ps_shown.gen && !strcmp(ps_asked.key, ps_shown.key) && ps_cat == ps_cat_shown && !PS_LeadersNew()) return;
	first = ps_shown.state != QWL_LADDER_READY;
	ps_shown = ps_asked;
	ps_page_shown = ps_page;
	memcpy(ps_lead_shown, ps_lead, sizeof(ps_lead));
	ps_cat_shown = ps_cat;
	if (first) ps_t0 = UI_Now();   // (arriving: in from here, not from when it was asked for)
}

// ---------------------------------------------------------------------------
// the leaders

// Who leads the board in one figure: their portrait, the figure big, the name.
static void PS_Lead(int id, qwl_rect_t r, const ps_lead_t *what, const qwl_pleader_t *L)
{
	qbool someone = L->count > 0 && L->who.v[what->st] > QWL_STAT_NONE;
	qwl_text_t k = TLabel(WP(12), COL_FG_DIM), v = THead(WP(34), COL_WHITE), n = TName(WP(20), COL_FG_2);
	float pad = (r.h - PS_LEAD_FACE) / 2, tx = r.x + 2 * pad + PS_LEAD_FACE, room = r.x + r.w - tx - WP(12), y;
	k.track = 0.16f;
	if (someone) UI_GrowBegin(id, r);
	UI_Box(r, someone && UI_Hover() == id ? COL_ROW_HOT : COL_ROW);
	if (someone) UI_Avatar(Rect(r.x + pad, r.y + pad, PS_LEAD_FACE, PS_LEAD_FACE), L->who.avatar, 1.0f);
	else UI_Circle(r.x + pad + PS_LEAD_FACE / 2, r.y + r.h / 2, PS_LEAD_FACE / 2, COL_SURFACE_3);
	y = r.y + (r.h - UI_CapHeight(k) - UI_CapHeight(v) - UI_CapHeight(n) - WP(22)) / 2;
	UI_TextFit(tx, y, k, room, what->label);
	y += UI_CapHeight(k) + WP(11);
	UI_TextAt(tx, y, v, someone ? PS_Say(what->st, L->who.v[what->st]) : "-");
	y += UI_CapHeight(v) + WP(11);
	if (someone) {
		UI_TextFit(tx, y, n, room, L->who.name);
		UI_Region(id, r);
		UI_GrowEnd();
	}
}

static float PS_Leaders(float x, float y, float w)
{
	const ps_cat_t *c = &ps_cats[ps_cat_shown];
	int i;
	for (i = 0; i < PS_LEADS; i++) {
		qwl_rect_t r = RCol(Rect(x, y, w, PS_LEAD_H), PS_LEADS, PS_LEAD_GAP, i);
		float e = PS_In(i, 0.05f, 0.55f), old = PushAlpha(e);
		strlcpy(ps_lead_names[i], ps_lead_shown[i].who.name, sizeof(ps_lead_names[i]));
		PS_Lead(HIT_PS_LEAD0 + i, ROffset(r, 0, WP(14) * (1 - e)), &c->leads[i], &ps_lead_shown[i]);
		PopAlpha(old);
	}
	return y + PS_LEAD_H + WP(22);
}

// ---------------------------------------------------------------------------
// the table

// Its columns across the row: where each part is, what they are.
typedef struct {
	float x, w;                          // the row's
	float face_x, name_x, team_x, col_x, col_w;   // (team_x < 0: no team)
	const ps_col_t *cols; int n_cols;
	const ps_fam_t *fams; int n_fams;
	float best[PS_COLS_MAX];             // each column's best on the page (QWL_STAT_NONE: none to star)
} ps_grid_t;

// A column's best on the page: the most, of two players or more; a place and
// what's given away have none.
static float PS_Best(qwl_stat_t st)
{
	float best = QWL_STAT_NONE;
	int i;
	if (ps_shown.count < 2 || st == QWL_ST_RANK || st == QWL_ST_RL_DROPPED || st == QWL_ST_LG_DROPPED) return QWL_STAT_NONE;
	for (i = 0; i < ps_shown.count; i++) best = max(best, ps_shown.rows[i].v[st]);
	return best > 0 ? best : QWL_STAT_NONE;   // (all nought: nobody's)
}

static void PS_Grid(ps_grid_t *g, float x, float w, qbool tourn)
{
	const ps_cat_t *c = &ps_cats[ps_cat_shown];
	int i, skip = tourn && c->cols[0].st == QWL_ST_RANK ? 1 : 0;
	g->x = x; g->w = w;
	g->cols = c->cols + skip; g->n_cols = c->n_cols - skip;
	g->fams = c->fams + skip; g->n_fams = c->n_fams - skip;
	g->col_w = min(PS_COL_W, w * PS_COLS_K / g->n_cols);
	g->col_x = x + w - WP(8) - g->n_cols * g->col_w;
	g->face_x = x + PS_PLACE_W;
	g->name_x = g->face_x + WP(14) + PS_FACE + WP(16);
	g->team_x = tourn ? g->col_x - PS_TEAM_W : -1;
	for (i = 0; i < g->n_cols; i++) g->best[i] = PS_Best(g->cols[i].st);
}

// A column's heading: its words, or its picture; sorted by, lit with an
// arrow the way it runs. All of it sorts.
static void PS_Heading(int id, qwl_rect_t r, const ps_col_t *c)
{
	qbool on = (int)c->st == ps_by, hot = UI_Hover() == id;
	qwl_text_t t = TLabel(WP(13.5f), on ? COL_ACCENT_HOT : hot ? COL_WHITE : COL_FG_DIM);
	float cw = WP(11), tw, cy = r.y + r.h / 2, mid = r.x + r.w / 2;
	t.track = 0.06f;
	if (c->pic) {
		float h = WP(33) * (1 + 0.1f * UI_HoverK(id));
		tw = h * c->aspect;
		UI_Pic(Rect(mid - tw / 2, cy - h / 2, tw, h), c->pic, 1.0f);
		if (hot) UI_TooltipAt(c->head, r);
	}
	else {
		float iw = c->st == QWL_ST_RATING ? UI_QwlrIconW(t) : 0;   // (QWLR: its emblem before the word)
		tw = UI_TextWidth(t, c->head);
		tw = min(tw, r.w - 2 * cw - WP(8) - iw);
		if (iw > 0) UI_QwlrIcon(mid - (tw + iw) / 2, cy, t, 1);
		UI_TextFit(mid - (tw + iw) / 2 + iw, cy - UI_CapHeight(t) / 2, t, tw + 1, c->head);
		tw += iw;
	}
	if (on) UI_PicTint(Rect(mid + tw / 2 + WP(5), cy - cw / 4, cw, cw / 2),
	                   ps_least_first ? "icon-caret-up" : "icon-caret-down", COL_ACCENT_HOT, 1.0f);
	UI_Region(id, r);
}

// The families over the headings, a rule between them; the headings. Where the rows start.
static float PS_Heads(float y, const ps_grid_t *g)
{
	qwl_text_t f = TLabel(WP(12), COL_FG_FAINT), h = TLabel(WP(13.5f), COL_FG_DIM);
	float x = g->col_x, hy = y + PS_FAMS_H;
	int i;
	f.track = 0.2f; h.track = 0.06f;
	for (i = 0; i < g->n_fams; i++) {
		qwl_rect_t r = Rect(x, y, g->fams[i].n * g->col_w, PS_FAMS_H);
		UI_TextBox(r, f, HA_CENTER, VA_MIDDLE, g->fams[i].name);
		if (i) UI_Fill(Rect(x, y + WP(4), 1, PS_FAMS_H + PS_HEADS_H - WP(10)), COL_RULE);
		x += r.w;
	}
	UI_TextBox(Rect(g->x, hy, PS_PLACE_W, PS_HEADS_H), h, HA_CENTER, VA_MIDDLE, "#");
	UI_TextBox(Rect(g->name_x, hy, WP(120), PS_HEADS_H), h, HA_LEFT, VA_MIDDLE, "PLAYER");
	if (g->team_x >= 0) UI_TextBox(Rect(g->team_x, hy, WP(120), PS_HEADS_H), h, HA_LEFT, VA_MIDDLE, "TEAM");
	for (i = 0; i < g->n_cols; i++) PS_Heading(HIT_PS_COL0 + i, Rect(g->col_x + i * g->col_w, hy, g->col_w, PS_HEADS_H), &g->cols[i]);
	return hy + PS_HEADS_H;
}

// A player's figure in column i; the column's best starred.
static void PS_Figure(qwl_rect_t r, const ps_grid_t *g, int i, float v)
{
	qwl_stat_t st = g->cols[i].st;
	qbool none = v <= QWL_STAT_NONE, best = !none && v == g->best[i];
	qwl_text_t t = THead(WP(20), none ? COL_FG_FAINT : st == QWL_ST_RATING ? UI_QwlrColor(v) : best ? COL_ACCENT_HOT : COL_FG);
	const char *s = PS_Say(st, v);
	float sz = WP(13);
	UI_TextBox(r, t, HA_CENTER, VA_MIDDLE, s);
	if (best) UI_PicTint(Rect(r.x + r.w / 2 + UI_TextWidth(t, s) / 2 + WP(5), r.y + (r.h - sz) / 2, sz, sz),
	                     "icon-star-fill", COL_GOLD, 1.0f);
}

// A player's row: `place` on this sort of the board, yours edged in the accent.
static void PS_Row(int id, float y, const ps_grid_t *g, const qwl_pstat_t *p, int place)
{
	qwl_rect_t row = Rect(g->x, y, g->w, PS_ROW_H);
	qbool me = Me_Now()->username[0] && !strcasecmp(p->name, Me_Now()->username), hot = UI_Hover() == id;
	qwl_text_t n = TName(WP(24), COL_WHITE), tm = THead(WP(18), COL_FG_2);
	float cy, room = (g->team_x >= 0 ? g->team_x : g->col_x) - g->name_x - WP(50), nw;
	int i;
	UI_GrowBegin(id, row);
	row = UI_SnapRect(row);
	cy = row.y + row.h / 2;
	UI_Box(row, me ? COL_ROW_ME : hot ? COL_ROW_HOT : COL_ROW);
	for (i = 0; i < g->n_cols; i++)
		if ((int)g->cols[i].st == ps_by) UI_Fill(Rect(g->col_x + i * g->col_w, row.y + 1, g->col_w, row.h - 2), COL_ROW_SORT);
	UI_PanelLeft(row, PS_PLACE_W, ps_least_first ? COL_FG : RankColor(place, COL_FG));
	UI_TextBox(Rect(row.x, row.y, PS_PLACE_W, row.h), THead(place >= 1000 ? WP(18) : WP(24), COL_INK),
	           HA_CENTER, VA_MIDDLE, va("%d", place));
	UI_Avatar(Rect(g->face_x + WP(14), cy - PS_FACE / 2, PS_FACE, PS_FACE), p->avatar, 1.0f);
	nw = UI_TextWidth(n, p->name);
	nw = min(nw, room);
	UI_TextFit(g->name_x, cy - UI_CapHeight(n) / 2, n, nw + 1, p->name);
	Draw_FlagSized(g->name_x + nw + WP(12), cy, WP(15), p->country);
	if (g->team_x >= 0) UI_TextFit(g->team_x, cy - UI_CapHeight(tm) / 2, tm, g->col_x - g->team_x - WP(16), p->team[0] ? p->team : "-");
	for (i = 0; i < g->n_cols; i++) PS_Figure(Rect(g->col_x + i * g->col_w, row.y, g->col_w, row.h), g, i, p->v[g->cols[i].st]);
	if (me) UI_NineSlice(row, QWL_RADIUS_SOFT, "rim-accent", 1.0f);
	UI_Region(id, row);
	UI_GrowEnd();
}

// Under the rows: which of the board these are, and the pages either side.
static float PS_Pager(float y, const ps_grid_t *g)
{
	int from = ps_page_shown * QWL_PSTATS_PAGE;
	float bw = WP(120);
	qwl_text_t t = TLabel(WP(12), COL_FG_DIM);
	t.track = 0.2f;
	if (ps_shown.total <= QWL_PSTATS_PAGE) return y;
	UI_TextBox(Rect(g->x, y, g->w / 2, PS_PAGER_H), t, HA_LEFT, VA_MIDDLE,
	           va("%d - %d OF %s PLAYERS", from + 1, from + ps_shown.count, FmtThousands(ps_shown.total)));
	if (ps_page_shown > 0) UI_Button(HIT_PS_PREV, Rect(g->x + g->w - 2 * bw - WP(8), y, bw, PS_PAGER_H), BTN_MUTED, "PREV", 0);
	if (from + ps_shown.count < ps_shown.total) UI_Button(HIT_PS_NEXT, Rect(g->x + g->w - bw, y, bw, PS_PAGER_H), BTN_MUTED, "NEXT", 0);
	return y + PS_PAGER_H;
}

// No one on the board: why, and how they get on it.
static float PS_Empty(float x, float y, float w, qbool tourn)
{
	float old = PushAlpha(PS_In(1, 0, 0.55f));
	Draw_EmptyPanel(Rect(x, y, w, EMPTY_NOTE_H), "NO STATISTICS YET",
	                tourn ? "They appear here once the first match has been played."
	                      : va("A player is listed after %d maps played in the season.", max(1, ps_shown.min_maps)), 0, NULL);
	PopAlpha(old);
	return y + EMPTY_NOTE_H;
}

float StatsPanel_Draw(float x, float y, float w, const qwl_stats_of_t *of)
{
	ps_grid_t g;
	int i;
	ps_cat = bound(0, ps_cat, PS_CATS - 1);
	PS_Follow(of);
	if (ps_shown.state != QWL_LADDER_READY) {
		Draw_Fetch(Rect(x, y, w, FETCH_PANEL_H), ps_asked.state, "STATISTICS", ps_asked.error);
		return y + FETCH_PANEL_H;
	}
	if (!ps_shown.count) {
		ps_page = 0;   // (past its end: the board's shorter now)
		return PS_Empty(x, y, w, of->slug != NULL);
	}
	y = PS_Leaders(x, y, w);
	PS_Grid(&g, x, w, of->slug != NULL);
	{
		float old = PushAlpha(PS_In(2, 0.05f, 0.55f));
		y = PS_Heads(y, &g);
		PopAlpha(old);
	}
	for (i = 0; i < ps_shown.count; i++) {
		float e = PS_In(3 + min(i, 12), 0.035f, 0.5f), old;
		strlcpy(ps_names[i], ps_shown.rows[i].name, sizeof(ps_names[i]));
		if (y < CH && y + PS_ROW_H > 0) {
			old = PushAlpha(e);
			PS_Row(HIT_PS_ROW0 + i, y + WP(10) * (1 - e), &g, &ps_shown.rows[i], ps_page_shown * QWL_PSTATS_PAGE + i + 1);
			PopAlpha(old);
		}
		y += PS_ROW_H + PS_ROW_GAP;
	}
	return PS_Pager(y + WP(10), &g);
}

qbool StatsPanel_Size(int *total, int *min_maps)
{
	*total = ps_shown.total;
	*min_maps = ps_shown.min_maps;
	return ps_shown.state == QWL_LADDER_READY;
}

// ---------------------------------------------------------------------------
// its hooks, called by the page it's on

void StatsPanel_Restart(void)
{
	ps_t0 = UI_Now();
}

// Sorted by column i of the category (again: the other way), from the first page.
static void PS_SortBy(int i)
{
	const ps_cat_t *c = &ps_cats[ps_cat_shown];
	int skip = c->cols[0].st == QWL_ST_RANK && ps_tourn ? 1 : 0;   // (a tournament's: no ranks)
	qwl_stat_t st;
	if (i + skip >= c->n_cols) return;
	st = c->cols[i + skip].st;
	ps_least_first = (int)st == ps_by ? !ps_least_first : st == QWL_ST_RANK;   // (a place: the first first)
	ps_by = st;
	ps_page = 0;
}

int StatsPanel_Click(int id)
{
	if (id >= HIT_PS_CAT0 && id <= HIT_PS_CAT_LAST) {
		if (ps_cat == id - HIT_PS_CAT0) return STATS_TAKEN;
		ps_cat = id - HIT_PS_CAT0;
		ps_by = ps_cats[ps_cat].first;
		ps_least_first = false;
		ps_page = 0;
		StatsPanel_Restart();
	}
	else if (id >= HIT_PS_COL0 && id <= HIT_PS_COL_LAST) {
		PS_SortBy(id - HIT_PS_COL0);
		Sound_Play(QWL_SND_TICK);
		return STATS_TAKEN;   // (the heading pressed stays under the pointer)
	}
	else if (id == HIT_PS_PREV || id == HIT_PS_NEXT)   // (from the one on show)
		ps_page = max(0, ps_page_shown + (id == HIT_PS_NEXT ? 1 : -1));
	else if (id >= HIT_PS_LEAD0 && id <= HIT_PS_LEAD_LAST) { Profile_Open(ps_lead_names[id - HIT_PS_LEAD0]); return STATS_TAKEN; }
	else if (id >= HIT_PS_ROW0 && id <= HIT_PS_ROW_LAST) { Profile_Open(ps_names[id - HIT_PS_ROW0]); return STATS_TAKEN; }
	else return STATS_NOT_MINE;
	Sound_Play(QWL_SND_TICK);
	return STATS_TURNED;
}

void StatsPanel_Hover(int id)
{
	if (id >= HIT_PS_LEAD0 && id <= HIT_PS_LEAD_LAST) Prefetch_Player(ps_lead_names[id - HIT_PS_LEAD0]);
	else if (id >= HIT_PS_ROW0 && id <= HIT_PS_ROW_LAST) Prefetch_Player(ps_names[id - HIT_PS_ROW0]);
}

void StatsPanel_Persist(qwl_persist_t *p)
{
	PERSIST(p, ps_cat);
	PERSIST(p, ps_by);
	PERSIST(p, ps_least_first);
	PERSIST(p, ps_page);
}

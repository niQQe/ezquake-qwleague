/*
QWLeague screen — TOURNAMENTS: a tournament's INFORMATION tab — its phase, overview, map pool,
divisions, rules; what's scheduled, what was just played (qwl_page_tourn.h).
*/

#include "qwl_page_tourn.h"

#define TI_FIX_ROWS 5   // a fixtures' panel's rows at most (scheduled, recent results)

// At a glance, at (x0, y), w wide: the big numbers (teams, divisions, maps,
// group matches played of all: lit while it's on). The next panel's top.
static float TI_Glance(float x0, float y, float w, const qwl_tdetail_t *D, const qwl_tfixes_t *F)
{
	struct { char v[24]; const char *l; } f[4] = { { "", NULL } };
	qwl_rect_t r = Rect(x0, y, w, WP(104));
	qbool live = !strcmp(D->t.status, "active");
	float old = PushAlpha(TourIn(1, 0, 0.6f));
	int i, played = 0, total = 0;
	for (i = 0; i < F->count; i++) {
		if (strcmp(F->items[i].stage, "group")) continue;
		total++;
		played += !strcmp(F->items[i].status, "finished");
	}
	snprintf(f[0].v, 24, "%d", D->t.team_count); f[0].l = "TEAMS";
	snprintf(f[1].v, 24, "%d", D->div_count); f[1].l = D->div_count == 1 ? "DIVISION" : "DIVISIONS";
	snprintf(f[2].v, 24, "%d", D->map_count); f[2].l = "MAPS IN POOL";
	snprintf(f[3].v, 24, "%d/%d", played, total); f[3].l = "MATCHES PLAYED";
	UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
	UI_NineSlice(r, WP(12), "rim-border", 0.8f);
	for (i = 0; i < 4; i++) {
		qwl_rect_t c = RCol(RInsetXY(r, WP(24), WP(20)), 4, WP(16), i);
		qwl_text_t v = THead(WP(36), i == 3 && live ? COL_ACCENT_HOT : COL_WHITE), l = TLabel(WP(7.5f), COL_FG_DIM);
		l.track = 0.3f;
		if (i) UI_Fill(Rect(c.x - WP(8), c.y + WP(6), 1, c.h - WP(12)), COL_RULE);
		UI_TextAt(c.x + WP(8), c.y + WP(4), v, f[i].v);
		UI_TextAt(c.x + WP(8), c.y + WP(4) + UI_CapHeight(v) + WP(10), l, f[i].l);
	}
	PopAlpha(old);
	return y + r.h + WP(18);
}

// OVERVIEW: region, mode, its dates, teams, its format. The next panel's top.
static float TI_Overview(float x0, float y, float w, const qwl_tdetail_t *D)
{
	static const char *const ks[6] = { "REGION", "MODE", "STARTS", "ENDS", "TEAMS", "FORMAT" };
	qwl_rect_t r = Rect(x0, y, w, WP(222));
	char v[6][48];
	float old = PushAlpha(TourIn(2, 0, 0.6f));
	int i;
	snprintf(v[0], 48, "%s", TourRegionName(D->t.region));
	snprintf(v[1], 48, "%s", UI_Upper(D->t.mode));
	snprintf(v[2], 48, "%s", FmtDate(D->t.starts_at, "%b %d, %Y"));
	snprintf(v[3], 48, "%s", FmtDate(D->t.ends_at, "%b %d, %Y"));
	snprintf(v[4], 48, "%d", D->t.team_count);
	snprintf(v[5], 48, "%d DIVISION%s  -  BO%d", D->div_count, D->div_count == 1 ? "" : "S", max(1, D->t.bestof_group));
	Draw_Panel(r, "OVERVIEW", NULL);
	for (i = 0; i < 6; i++) {
		qwl_rect_t c = RCell(Rect(r.x + WP(20), r.y + WP(66), r.w - WP(40), r.h - WP(86)), 3, 2, WP(12), i);
		qwl_text_t k = TLabel(WP(7.5f), COL_ACCENT), vt = TS(F_DISPLAY, WP(15), 0.02f, COL_WHITE);
		k.track = 0.3f;
		UI_NineSlice(c, WP(8), "rr-surface", 1.0f);
		UI_TextAt(c.x + WP(14), c.y + WP(14), k, ks[i]);
		UI_TextFit(c.x + WP(14), c.y + WP(32), vt, c.w - WP(28), v[i]);
	}
	PopAlpha(old);
	return y + r.h + WP(18);
}

// MAP POOL: each map's shot and name, arriving one after another (none: no
// panel). The next panel's top.
static float TI_Pool(float x0, float y, float w, const qwl_tdetail_t *D)
{
	qwl_rect_t r = Rect(x0, y, w, WP(68) + WP(120));
	float old, mw;
	int i;
	if (!D->map_count) return y;
	old = PushAlpha(TourIn(3, 0, 0.6f));
	mw = (r.w - WP(40) - (D->map_count - 1) * WP(10)) / D->map_count;
	Draw_Panel(r, "MAP POOL", va("%d MAPS", D->map_count));
	for (i = 0; i < D->map_count; i++) {
		qwl_rect_t m = Rect(r.x + WP(20) + i * (mw + WP(10)), r.y + WP(66), mw, WP(104));
		const char *pic = va("clipround/%s", D->map_pool[i]);
		float o2 = PushAlpha(TourIn(4 + i, 0.05f, 0.5f));
		UI_Pic(m, UI_PicExists(pic) ? pic : "clipround/_none", 1.0f);
		UI_NineSlice(m, WP(8), "rim-strong", 0.9f);
		UI_TextAt(m.x + WP(10), m.y + m.h - WP(22), THead(WP(13), COL_WHITE), D->map_pool[i]);
		PopAlpha(o2);
	}
	PopAlpha(old);
	return y + r.h + WP(18);
}

// A division's card in c (i: its place): its number, name, teams and how
// many go to the playoffs; it opens its STANDINGS.
static void TI_DivCard(qwl_rect_t c, const qwl_tdetail_t *D, int i)
{
	int id = HIT_TO_DIVCARD0 + i;
	float k = UI_HoverK(id);
	UI_NineSlice(c, WP(10), k > 0.5f ? "rr-surface-hi" : "rr-surface", 1.0f);
	UI_NineSlice(c, WP(10), k > 0.5f ? "rim-accent" : "rim-border", 0.8f);
	UI_NineSlice(Rect(c.x + WP(14), c.y + WP(14), WP(42), WP(42)), WP(8), "rr-accent-dim", 1.0f);
	UI_TextBox(Rect(c.x + WP(14), c.y + WP(14), WP(42), WP(42)), THead(WP(18), COL_ACCENT_HOT), HA_CENTER, VA_MIDDLE,
	           va("%02d", D->divs[i].ordinal));
	UI_TextAt(c.x + WP(70), c.y + WP(20), THead(WP(15), COL_WHITE), D->divs[i].name);
	UI_TextAt(c.x + WP(70), c.y + WP(42), TBody(WP(11), COL_FG_DIM),
	          va("%d teams%s", D->divs[i].team_count,
	             D->divs[i].playoff_seeds ? va("  -  top %d to playoffs", D->divs[i].playoff_seeds) : ""));
	UI_TextBox(Rect(c.x, c.y, c.w - WP(16), c.h), TLabel(WP(8), k > 0.5f ? COL_ACCENT_HOT : COL_FG_DIM), HA_RIGHT, VA_MIDDLE, "STANDINGS");
	UI_Region(id, c);
}

// DIVISIONS: their cards, two across (none: no panel). The next panel's top.
static float TI_Divisions(float x0, float y, float w, const qwl_tdetail_t *D)
{
	qwl_rect_t r = Rect(x0, y, w, WP(68) + ((D->div_count + 1) / 2) * WP(82));
	float old, cw = (r.w - WP(52)) / 2;
	int i;
	if (!D->div_count) return y;
	old = PushAlpha(TourIn(5, 0, 0.6f));
	Draw_Panel(r, "DIVISIONS", NULL);
	for (i = 0; i < D->div_count; i++)
		TI_DivCard(Rect(r.x + WP(20) + (i % 2) * (cw + WP(12)), r.y + WP(66) + (i / 2) * WP(82), cw, WP(70)), D, i);
	PopAlpha(old);
	return y + r.h + WP(18);
}

// RULES: what's posted (else that none is). Its foot.
static float TI_Rules(float x0, float y, float w, const qwl_tdetail_t *D)
{
	qwl_rect_t r = Rect(x0, y, w, D->rules[0] ? WP(200) : WP(110));
	float old = PushAlpha(TourIn(6, 0, 0.6f));
	Draw_Panel(r, "RULES", NULL);
	UI_ClipBegin(Rect(r.x + WP(20), r.y + WP(60), r.w - WP(40), r.h - WP(72)));
	UI_Paragraph(r.x + WP(20), r.y + WP(68), TBody(WP(12), D->rules[0] ? COL_FG_2 : COL_FG_DIM), r.w - WP(40), WP(18),
	             D->rules[0] ? D->rules : "No rules posted yet.");
	UI_ClipEnd();
	PopAlpha(old);
	return y + r.h;
}

// A fixtures' panel: its title, what it says when it has none, its rows,
// its entrance's place (TourIn).
typedef struct {
	const char *title, *none, *none_says;
	const qwl_tfix_t *pick[TI_FIX_ROWS];
	int n, at;
} ti_fixes_t;

// One fixture's row in row (k: its place, a rule over all but the first):
// its sides, and the maps each took once it's played, else LIVE or its date.
static void TI_FixRow(qwl_rect_t row, const qwl_tfix_t *f, int k)
{
	qbool fin = !strcmp(f->status, "finished"), live = !strcmp(f->status, "live");
	float cy = row.y + row.h / 2;
	if (k) UI_Fill(Rect(row.x, row.y, row.w, 1), COL_RULE_FAINT);
	Draw_TSide(row.x, cy - WP(10), row.w - WP(40), &f->t1, false, fin && f->winner == f->t1.id, WP(11));
	Draw_TSide(row.x, cy + WP(10), row.w - WP(40), &f->t2, false, fin && f->winner == f->t2.id, WP(11));
	if (fin) {
		UI_TextBox(Rect(row.x, cy - WP(18), row.w - WP(4), WP(16)), TS(F_DISPLAY, WP(13), 0, f->winner == f->t1.id ? COL_WIN : COL_FG_DIM),
		           HA_RIGHT, VA_MIDDLE, va("%d", f->t1_maps));
		UI_TextBox(Rect(row.x, cy + WP(2), row.w - WP(4), WP(16)), TS(F_DISPLAY, WP(13), 0, f->winner == f->t2.id ? COL_WIN : COL_FG_DIM),
		           HA_RIGHT, VA_MIDDLE, va("%d", f->t2_maps));
	}
	else UI_TextBox(Rect(row.x, row.y, row.w - WP(4), row.h), TLabel(WP(7.5f), live ? COL_WIN : COL_FG_DIM), HA_RIGHT, VA_MIDDLE,
	                live ? "LIVE" : f->deadline > 0 ? FmtDate(f->deadline, "%b %d") : "TBD");
}

// p's panel at (x, y), w wide. The next panel's top.
static float TI_Fixes(float x, float y, float w, const ti_fixes_t *p)
{
	qwl_rect_t r = Rect(x, y, w, WP(66) + (p->n ? p->n * WP(52) : WP(80)));
	float old = PushAlpha(TourIn(p->at, 0.08f, 0.6f));
	int k;
	Draw_Panel(r, p->title, NULL);
	if (!p->n) {
		qwl_text_t t = TLabel(WP(8), COL_FG_DIM);
		t.track = 0.3f;
		UI_TextBox(Rect(r.x, r.y + WP(76), r.w, 0), t, HA_CENTER, VA_TOP, p->none);
		UI_TextBox(Rect(r.x, r.y + WP(96), r.w, 0), TBody(WP(10.5f), COL_FG_FAINT), HA_CENTER, VA_TOP, p->none_says);
	}
	for (k = 0; k < p->n; k++) TI_FixRow(Rect(r.x + WP(12), r.y + WP(60) + k * WP(52), r.w - WP(24), WP(48)), p->pick[k], k);
	PopAlpha(old);
	return y + r.h + WP(18);
}

// The right: SCHEDULED (soonest deadline first) over RECENT RESULTS (newest,
// the list's last, first). Its foot.
static float TI_Right(float x, float y, float w, const qwl_tfixes_t *F)
{
	ti_fixes_t sch = { "SCHEDULED", "NOTHING SCHEDULED", "Kickoffs appear once two clans agree on one.", { NULL }, 0, 2 };
	ti_fixes_t res = { "RECENT RESULTS", "NO RESULTS YET", "Finished matches land here.", { NULL }, 0, 3 };
	int i;
	for (i = 0; i < F->count && sch.n < TI_FIX_ROWS; i++)
		if (!strcmp(F->items[i].status, "pending") || !strcmp(F->items[i].status, "live")) sch.pick[sch.n++] = &F->items[i];
	for (i = F->count - 1; i >= 0 && res.n < TI_FIX_ROWS; i--)
		if (!strcmp(F->items[i].status, "finished")) res.pick[res.n++] = &F->items[i];
	y = TI_Fixes(x, y, w, &sch);
	return TI_Fixes(x, y, w, &res);
}

float Draw_TInfo(float x0, float y, float w, const qwl_tdetail_t *D, const qwl_tfixes_t *F)
{
	float lw = w - WP(340), ly = y, ry;
	ly = Draw_TYours(x0, ly, lw, F);
	ly = TI_Glance(x0, ly, lw, D, F);
	ly = TI_Overview(x0, ly, lw, D);
	ly = TI_Pool(x0, ly, lw, D);
	ly = TI_Divisions(x0, ly, lw, D);
	ly = TI_Rules(x0, ly, lw, D);
	ry = TI_Right(x0 + lw + WP(20), y, WP(320), F);   // (apart: max would draw it twice)
	return max(ly, ry);
}

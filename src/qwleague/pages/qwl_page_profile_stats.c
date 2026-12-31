/*
QWLeague screen — PROFILE: STATISTICS (qwl_page_profile.h).
*/

#include "qwl_page_profile.h"

// The game types' filter: every type, then each on now (the retired team
// ladder isn't one; a Custom game is never in statistics), as the site's.
#define ST_TYPES 4
static const char *const st_type_names[ST_TYPES] = { "ALL GAME TYPES", "RANKED", "QUICK PLAY", "TOURNAMENTS" };
static const qwl_gtype_t st_type_ids[ST_TYPES - 1] = { QWL_GT_SOLO, QWL_GT_QP, QWL_GT_TOURNEY };

static int    stat_mode;       // 0 overall, else 1 + qwl_profile_mode_ids index
static int    stat_type = 1;   // 0 every game type together, else 1 + a st_type_ids index (the solo ladder's: the API's default)
TRANSIENT static double stat_t0 = -10;   // the mode picked last: its figures come in anew from here

static const char *StatModeId(int i) { return i == 0 ? "overall" : qwl_profile_mode_ids[i - 1]; }
static const char *StatModeLabel(int i) { return i == 0 ? "OVERALL" : UI_Upper(ProfModeLabel(i - 1)); }

static void Stat_Mode(int m)
{
	if (m < 0 || m > QWL_PROFILE_MODES || m == stat_mode) return;   // any mode: one not played says so
	stat_mode = m;
	stat_t0 = UI_Now();
	Sound_Play(QWL_SND_TICK);
}

static void Stat_Type(int t)
{
	if (t < 0 || t >= ST_TYPES || t == stat_type) return;
	stat_type = t;
	stat_t0 = UI_Now();
	Sound_Play(QWL_SND_TICK);
}

// The type picked as the career's asked (-1: all of them), and as said in a
// line ("QUICK PLAY "; the solo ladder's, the rule, unsaid).
static int StatKind(void) { return stat_type > 0 ? (int)st_type_ids[stat_type - 1] : -1; }
static const char *StatTypeWord(void)
{
	return StatKind() >= 0 && StatKind() != QWL_GT_SOLO ? va("%s ", GameTypeName((qwl_gtype_t)StatKind())) : "";
}

static float StatIn(int i, float step, float dur)
{
	return Stagger(ViewClock(max(stat_t0, prof_tab_t0)), i, step, dur);   // a mode change or the tab, whichever came last
}

// A section's title, the overview's way (big, outside its boxes), a hint on
// its right; returns where its boxes start.
static float Draw_StatHead(float x, float y, float w, const char *title, const char *hint)
{
	Draw_SectionTitle(x, y, w, OV_TITLE, title, hint);
	return y + OV_TITLE + WP(12);
}

// Overwatch's stat tile: the figure big, a rule, what it is under it.
static void Draw_StatTile(qwl_rect_t r, const char *value, const char *label, color_t c, float vpx)
{
	qwl_text_t v = THead(vpx, c), l = TLabel(WP(9.5f), COL_FG_2);
	float top;
	l.track = 0.25f;
	UI_Box(r, COL_ROW);
	top = r.y + (r.h - (UI_CapHeight(v) + WP(14) + 1 + WP(12) + UI_CapHeight(l))) / 2;
	UI_TextBox(Rect(r.x, top, r.w, 0), v, HA_CENTER, VA_TOP, value);
	UI_Fill(Rect(r.x + WP(18), top + UI_CapHeight(v) + WP(14), r.w - WP(36), 1), COL_RULE);
	UI_TextBox(Rect(r.x, top + UI_CapHeight(v) + WP(14) + 1 + WP(12), r.w, 0), l, HA_CENTER, VA_TOP, label);
}

// A match award's tile (i: MATCH MVP, MAP MVPS, MVP RATE), Overwatch's: an
// emblem on the left (its icon in a hexagon of its colour, a light behind
// it), beside it the figure big, a rule, what it is.
static void Draw_AwardTile(qwl_rect_t t, int i, const char *value)
{
	static const char *const icons[3] = { "icon-award-trophy", "icon-award-medal", "icon-award-laurel" }, *const al[3] = { "MATCH MVP", "MAP MVPS", "MVP RATE" };
	color_t c = i == 0 ? COL_GOLD : COL_ACCENT;
	qwl_text_t v = THead(WP(32), i == 0 ? COL_GOLD : COL_WHITE), l = TLabel(WP(9.5f), COL_FG_2);
	float hs = min(WP(84), t.h - WP(28)), hx = t.x + WP(26), hy = t.y + (t.h - hs) / 2, tx = hx + hs + WP(26), top;
	l.track = 0.25f;
	top = t.y + (t.h - (UI_CapHeight(v) + WP(16) + 1 + WP(14) + UI_CapHeight(l))) / 2;   // the figure, the rule, the words: centred
	UI_Box(t, COL_ROW);
	UI_PicTint(Rect(hx - hs * 0.6f, hy - hs * 0.6f, hs * 2.2f, hs * 2.2f), "glow-white", c, 0.16f);
	UI_PicTint(Rect(hx, hy, hs, hs), "hex-badge", COL_BAND, 1.0f);
	UI_PicTint(Rect(hx, hy, hs, hs), "hex-badge", c, 0.14f);
	UI_PicTint(Rect(hx, hy, hs, hs), "hex-badge-rim", c, 0.9f);
	UI_PicTint(RCentered(Rect(hx, hy, hs, hs), hs * 0.58f, hs * 0.58f), icons[i], c, 1.0f);
	UI_TextAt(tx, top, v, value);
	UI_Fill(Rect(tx, top + UI_CapHeight(v) + WP(16), t.x + t.w - WP(26) - tx, 1), COL_RULE);
	UI_TextAt(tx, top + UI_CapHeight(v) + WP(16) + 1 + WP(14), l, al[i]);
}

#define ST_ROW  WP(36)   // a stat table's row
#define ST_ITEM_WASH 0.3f   // an item's tile: its colour washing down from its top this strongly
#define ST_GAP  WP(4)
#define ST_GRID WP(24)   // the grid's gap: three columns, a row of sections each

TRANSIENT static qwl_career_t st_career;   // the mode's career, a snapshot: refreshed only when it changes

// ---- the first row: win rate, QWLR, the career's six figures, the points
// over the season. Each section under its title at (x, y), w across, its boxes
// rowh tall; each returns where its boxes start (Draw_StatHead's).

// WIN RATE: the ring, the figure in it, wins / losses / games along the foot.
static float St_WinRate(float x, float y, float w, float rowh, int wins, int losses)
{
	int games = wins + losses, wr = games ? (int)(100.0f * wins / games + 0.5f) : -1;
	qwl_rect_t g;
	float cx, cy, rad = WP(58), sweep, by, e = StatIn(1, 0, 0.7f), old = PushAlpha(e);
	qwl_text_t big = THead(WP(36), COL_WHITE), pc = THead(WP(18), COL_ACCENT);
	by = Draw_StatHead(x, y, w, "WIN RATE", NULL);
	g = Rect(x, by + WP(12) * (1 - e), w, rowh);
	UI_Box(g, COL_ROW);
	cx = g.x + g.w / 2; cy = g.y + WP(20) + rad / 0.40f * 0.5f;
	sweep = (wr >= 0 ? wr / 100.0f : 0) * EaseOutQuint(StatIn(2, 0, 1.1f));
	UI_PicTint(RCentered(Rect(cx, cy, 0, 0), rad * 3.2f, rad * 3.2f), "glow-white", COL_ACCENT, 0.12f);
	UI_Sprite(RCentered(Rect(cx, cy, 0, 0), rad / 0.40f, rad / 0.40f), "ring-arc", (int)(sweep * 100 + 0.5f), 11, 101, 1.0f);
	{
		const char *v = wr >= 0 ? va("%d", (int)(wr * EaseOutQuint(StatIn(2, 0, 1.1f)) + 0.5f)) : "-";
		float vw = UI_TextWidth(big, v), pw = wr >= 0 ? UI_TextWidth(pc, "%") : 0;
		UI_TextAt(cx - (vw + pw) / 2, cy - UI_CapHeight(big) / 2, big, v);
		if (wr >= 0) UI_TextAt(cx - (vw + pw) / 2 + vw + WP(2), cy - UI_CapHeight(big) / 2 + UI_CapHeight(big) - UI_CapHeight(pc), pc, "%");
	}
	{   // wins on the left, losses on the right, a bar split between them, the games under it
		qwl_text_t wv = THead(WP(26), COL_WIN), lv = THead(WP(26), COL_LOSS), gl = TLabel(WP(9), COL_FG_DIM);
		float bx = g.x + WP(20), bw = g.w - WP(40), fy = g.y + g.h - WP(84), bar = fy + UI_CapHeight(wv) + WP(22), split = games ? bw * wins / games : bw / 2;
		char a[16], b[16];
		gl.track = 0.25f;
		snprintf(a, sizeof(a), "%d", wins); snprintf(b, sizeof(b), "%d", losses);
		UI_TextAt(bx, fy, wv, a);
		UI_TextAt(bx + UI_TextWidth(wv, a) + WP(8), fy + UI_CapHeight(wv) - UI_CapHeight(gl), gl, "WINS");
		UI_TextBox(Rect(bx, fy, bw, 0), lv, HA_RIGHT, VA_TOP, b);
		UI_TextBox(Rect(bx, fy + UI_CapHeight(lv) - UI_CapHeight(gl), bw - UI_TextWidth(lv, b) - WP(8), 0), gl, HA_RIGHT, VA_TOP, "LOSSES");
		UI_NineSliceTint(Rect(bx, bar, bw, WP(8)), WP(4), "rr-white", COL_LOSS, 1.0f);
		if (wins) UI_NineSliceTint(Rect(bx, bar, max(WP(8), split * EaseOutQuint(StatIn(2, 0, 1.1f))), WP(8)), WP(4), "rr-white", COL_WIN, 1.0f);
		UI_TextBox(Rect(bx, bar + WP(20), bw, 0), gl, HA_CENTER, VA_TOP, va("%d GAMES", games));
	}
	PopAlpha(old);
	return by;
}

// QWLR: their average rating, the season's (OVERALL: the modes' together, by
// games), its emblem over it.
static float St_Qwlr(float x, float y, float w, float rowh, const qwl_pmode_t *modes)
{
	qwl_rect_t q;
	float r = -1, ic, by, e, old;
	qwl_text_t v = THead(WP(36), COL_FG_FAINT), l = TLabel(WP(9.5f), COL_FG_2), sub = TS(F_BODY, WP(12), 0.02f, COL_FG_DIM);
	int n = 0, i;
	l.track = 0.25f;
	if (stat_mode) r = modes[stat_mode - 1].qwlr;
	else {
		float sum = 0;
		for (i = 0; i < QWL_PROFILE_MODES; i++) {
			int g = modes[i].wins + modes[i].losses;
			if (modes[i].qwlr < 0 || !g) continue;
			sum += modes[i].qwlr * g;
			n += g;
		}
		r = n ? sum / n : -1;
	}
	e = StatIn(1, 0.05f, 0.7f); old = PushAlpha(e);
	by = Draw_StatHead(x, y, w, "QWLR", NULL);
	q = Rect(x, by + WP(12) * (1 - e), w, rowh);
	UI_Box(q, COL_ROW);
	ic = q.y + q.h * 0.34f;
	UI_PicTint(RCentered(Rect(q.x + q.w / 2, ic, 0, 0), WP(150), WP(130)), "glow-white", r >= 0 ? UI_QwlrColor(r) : COL_FG_FAINT, 0.14f);
	UI_Pic(RCentered(Rect(q.x + q.w / 2, ic, 0, 0), WP(64), WP(64)), r >= 0 ? "icon-qwlr" : "icon-qwlr-mono", r >= 0 ? 1.0f : 0.35f);
	if (r >= 0) v.color = UI_QwlrColor(r);
	UI_TextBox(Rect(q.x, q.y + q.h * 0.6f, q.w, 0), v, HA_CENTER, VA_TOP, r >= 0 ? va("%.2f", r) : "-");
	UI_TextBox(Rect(q.x, q.y + q.h * 0.6f + UI_CapHeight(v) + WP(14), q.w, 0), l, HA_CENTER, VA_TOP, "AVERAGE QWLR");
	UI_TextBox(Rect(q.x, q.y + q.h * 0.6f + UI_CapHeight(v) + WP(14) + UI_CapHeight(l) + WP(10), q.w, 0), sub, HA_CENTER, VA_TOP,
	           r >= 0 ? UI_QwlrTier(r) : "No rated matches yet");
	PopAlpha(old);
	return by;
}

// The career: six tiles, three by two.
static float St_Career(float x, float y, float w, float rowh)
{
	const qwl_career_t *C = &st_career;
	const char *labels[6] = { "EFFICIENCY", "K / D", "AVG FRAGS", "MATCHES", "FRAGSTREAK", "QUAD SPREE" };
	char b[6][16];
	float tg = WP(10), tw = (w - 2 * tg) / 3, th = (rowh - tg) / 2, by, e, old;
	int i;
	snprintf(b[0], sizeof(b[0]), "%d%%", C->efficiency); snprintf(b[1], sizeof(b[1]), "%.2f", C->kd); snprintf(b[2], sizeof(b[2]), "%.1f", C->avg_frags);
	snprintf(b[3], sizeof(b[3]), "%d", C->matches);
	snprintf(b[4], sizeof(b[4]), "%s", C->best_spree > 0 ? va("%d", C->best_spree) : "-");
	snprintf(b[5], sizeof(b[5]), "%s", C->best_quad_run > 0 ? va("%d", C->best_quad_run) : "-");
	e = StatIn(2, 0, 0.7f); old = PushAlpha(e);
	by = Draw_StatHead(x, y, w, "CAREER", va("%d MATCHES  -  %d MAPS", C->matches, C->maps_played));
	PopAlpha(old);
	for (i = 0; i < 6; i++) {
		float ei = StatIn(3 + i, 0.04f, 0.5f), o2 = PushAlpha(ei);
		Draw_StatTile(Rect(x + (i % 3) * (tw + tg), by + (i / 3) * (th + tg) + WP(8) * (1 - ei), tw, th), b[i], labels[i], i == 0 ? COL_WIN : COL_WHITE, WP(34));
		PopAlpha(o2);
	}
	return by;
}

// The mode's points over the season, as tall as the rest of the row
// (OVERALL: the box, saying why not).
static float St_Chart(float x, float y, float w, float rowh, const qwl_seasonm_t *M)
{
	const char *mode = StatModeId(stat_mode);
	qwl_rect_t cr;
	float by, e = StatIn(4, 0, 0.6f), old = PushAlpha(e);
	by = Draw_StatHead(x, y, w, "POINTS OVER THE SEASON", NULL);
	cr = Rect(x, by + WP(12) * (1 - e), w, rowh);
	if (StatKind() == QWL_GT_QP || StatKind() == QWL_GT_TOURNEY) {   // no points at stake in them: no chart
		qwl_text_t t = TLabel(WP(10), COL_FG_2), b2 = TBody(WP(12), COL_FG_DIM);
		t.track = 0.25f;
		UI_Box(cr, COL_ROW);
		UI_TextBox(Rect(cr.x, cr.y + cr.h / 2 - WP(18), cr.w, 0), t, HA_CENTER, VA_TOP,
		           va("%s MOVES NO POINTS", GameTypeName((qwl_gtype_t)StatKind())));
		UI_TextBox(Rect(cr.x, cr.y + cr.h / 2 + WP(6), cr.w, 0), b2, HA_CENTER, VA_TOP, "Pick a ladder to see its points over the season.");
	}
	else if (!stat_mode) {   // a mode's points over the season (OVERALL: no one ladder)
		qwl_text_t t = TLabel(WP(10), COL_FG_2), b2 = TBody(WP(12), COL_FG_DIM);
		t.track = 0.25f;
		UI_Box(cr, COL_ROW);
		UI_TextBox(Rect(cr.x, cr.y + cr.h / 2 - WP(18), cr.w, 0), t, HA_CENTER, VA_TOP, "POINTS ARE KEPT PER MODE");
		UI_TextBox(Rect(cr.x, cr.y + cr.h / 2 + WP(6), cr.w, 0), b2, HA_CENTER, VA_TOP, "Pick a mode to see its points over the season.");
	}
	else {
		Draw_PointsMoved(Rect(x, y, w, OV_TITLE), VA_MIDDLE, M->items, M->n, mode);
		Draw_PointsChart(cr, M, mode, EaseOutCubic(StatIn(1, 0.55f, 1.1f)));
	}
	PopAlpha(old);
	return by;
}

// The match awards (team series): a row of their own from y, wide tiles on
// the tables' grid. Returns the next row's top.
static float St_Awards(float x0, float y, float w)
{
	const qwl_career_t *C = &st_career;
	float cw = (w - 2 * ST_GRID) / 3, ah = WP(124), by, e, old;
	char aw[3][12];
	int i;
	snprintf(aw[0], sizeof(aw[0]), "%d", C->match_mvps); snprintf(aw[1], sizeof(aw[1]), "%d", C->map_mvps);
	snprintf(aw[2], sizeof(aw[2]), "%d%%", (int)(100.0f * C->match_mvps / C->mvp_eligible + 0.5f));
	e = StatIn(5, 0, 0.6f); old = PushAlpha(e);
	by = Draw_StatHead(x0, y, w, "MATCH AWARDS", va("%d TEAM SERIES", C->mvp_eligible));
	PopAlpha(old);
	for (i = 0; i < 3; i++) {
		float ei = StatIn(6 + i, 0.05f, 0.5f), o2 = PushAlpha(ei);
		Draw_AwardTile(Rect(x0 + i * (cw + ST_GRID), by + WP(8) * (1 - ei), cw, ah), i, aw[i]);
		PopAlpha(o2);
	}
	return by + ah + ST_GRID + WP(8);
}

// ---- the second row: item control (all left of the chart's column), weapon
// control (under the chart). Each returns where its boxes start.

static float St_Items(float x0, float y, float iw, float rowh)
{
	static const char *const art[QWL_CAREER_ITEMS] = { "red-armor", "yellow-armor", "green-armor", "mega-health", "quad", "pent", "ring" };
	static const float aspect[QWL_CAREER_ITEMS] = { 256 / 191.0f, 256 / 191.0f, 256 / 192.0f, 256 / 251.0f, 184 / 256.0f, 244 / 256.0f, 246 / 256.0f };
	static const unsigned glow[QWL_CAREER_ITEMS] = { QWL_HEX_ITEM_GLOW_RED, QWL_HEX_ITEM_GLOW_YELLOW, QWL_HEX_ITEM_GLOW_GREEN, HEX_WHITE,
	                                                 QWL_HEX_ITEM_GLOW_QUAD, QWL_HEX_ITEM_GLOW_RED, QWL_HEX_ITEM_GLOW_RING };
	const qwl_career_t *C = &st_career;
	float tg = WP(10), tw = (iw - (QWL_CAREER_ITEMS - 1) * tg) / QWL_CAREER_ITEMS, by, e, old;
	int i;
	e = StatIn(5, 0, 0.6f); old = PushAlpha(e);
	by = Draw_StatHead(x0, y, iw, "ITEM CONTROL", "AVG PER MAP  -  TOTAL");
	PopAlpha(old);
	for (i = 0; i < QWL_CAREER_ITEMS; i++) {
		qwl_rect_t t = Rect(x0 + i * (tw + tg), by, tw, rowh);
		float ei = StatIn(6 + i, 0.04f, 0.5f), o2 = PushAlpha(ei * (C->items[i] ? 1.0f : 0.45f)), ih = WP(48), iwd = ih * aspect[i];
		float avg = C->items_avg[i] >= -1.5f ? C->items_avg[i] : C->maps_played ? C->items[i] / (float)C->maps_played : 0;
		qwl_text_t v = THead(WP(24), COL_WHITE), l = TLabel(WP(9), COL_FG_DIM);
		l.track = 0.2f;
		{   // its colour washing down the tile from its top, the item lit in it, the figures under it
			color_t gc = QWL_RGB(glow[i], 255);
			qwl_rect_t stage = Rect(t.x, t.y, t.w, WP(92));
			UI_Box(t, COL_ROW);
			UI_PicRoundedTintAt(RInset(t, 1), Rect(t.x, t.y, t.w, t.h * 0.85f), "ramp-down", gc, QWL_RADIUS_SOFT - 1, ST_ITEM_WASH);
			UI_PicTint(Rect(t.x + t.w / 2 - WP(44), stage.y + stage.h - WP(52), WP(88), WP(64)), "glow-white", gc, 0.35f * ei);
			UI_Pic(Rect(t.x + t.w / 2 - iwd * 0.6f, stage.y + stage.h - ih * 1.2f - WP(10) + WP(6) * (1 - ei), iwd * 1.2f, ih * 1.2f), va("items/%s", art[i]), 1.0f);
			UI_TextBox(Rect(t.x, stage.y + stage.h + WP(16), t.w, 0), v, HA_CENTER, VA_TOP, C->items_avg[i] == -1 ? "-" : va("%.1f", avg));
			UI_TextBox(Rect(t.x, stage.y + stage.h + WP(16) + UI_CapHeight(v) + WP(11), t.w, 0), l, HA_CENTER, VA_TOP, va("%s TOTAL", FmtThousands(C->items[i])));
		}
		PopAlpha(o2);
	}
	return by;
}

static float St_Weapons(float wx, float y, float w, float rowh)
{
	static const char *const wk[2] = { "rl", "lg" }, *const lab[4] = { "TAKEN", "DROPPED", "KILLS", "PASSED" };
	static const float aspect[2] = { 256 / 129.0f, 256 / 142.0f };
	const qwl_career_t *C = &st_career;
	float th = (rowh - WP(10)) / 2, by, e, old;
	int i;
	e = StatIn(7, 0, 0.6f); old = PushAlpha(e);
	by = Draw_StatHead(wx, y, w, "WEAPON CONTROL", "AVG PER MAP");
	PopAlpha(old);
	for (i = 0; i < 2; i++) {
		qwl_rect_t p = Rect(wx, by + i * (th + WP(10)), w, th), wb;
		float ei = StatIn(8 + i, 0.05f, 0.5f), o2 = PushAlpha(ei), cw = (p.w - WP(96) - WP(8)) / 4;
		int j;
		UI_Box(p, COL_ROW);
		wb = UI_PanelLeft(p, WP(96), COL_SURFACE_3);   // the weapon's panel, a shade up from the row
		UI_Pic(Rect(wb.x + wb.w / 2 - WP(30) * aspect[i] / 2, wb.y + wb.h / 2 - WP(20), WP(30) * aspect[i], WP(30)), va("items/%s", wk[i]), 1.0f);
		UI_TextBox(Rect(wb.x, wb.y + wb.h / 2 + WP(14), wb.w, 0), TLabel(WP(9), COL_FG_2), HA_CENTER, VA_TOP, UI_Upper(wk[i]));
		for (j = 0; j < 4; j++) {
			int n = C->control[i][j];
			float avg = C->control_avg[i][j] >= -1.5f ? C->control_avg[i][j] : C->maps_played ? n / (float)C->maps_played : 0, o3 = PushAlpha(n ? 1.0f : 0.4f);
			qwl_text_t v = THead(WP(20), COL_WHITE), l = TLabel(WP(8), COL_FG_DIM);
			float cx = wb.x + wb.w + WP(4) + cw * j, ty = p.y + (p.h - (UI_CapHeight(v) + WP(10) + UI_CapHeight(l))) / 2;
			l.track = 0.15f;
			UI_TextBox(Rect(cx, ty, cw, 0), v, HA_CENTER, VA_TOP, C->control_avg[i][j] == -1 ? "-" : va("%.1f", avg));
			UI_TextBox(Rect(cx, ty + UI_CapHeight(v) + WP(10), cw, 0), l, HA_CENTER, VA_TOP, lab[j]);
			PopAlpha(o3);
		}
		PopAlpha(o2);
	}
	return by;
}

// ---- the third row: three stat tables — combat, weapon accuracy, win rate
// per map — from y. Returns their foot.
static float St_Tables(float x0, float y, float w)
{
	const qwl_career_t *C = &st_career;
	struct { const char *l; char v[24]; } rows[9];
	int n = 0, tallest, i;
	float cw = (w - 2 * ST_GRID) / 3, by, e, old;
	qwl_rect_t a, b, m;
#define ROW(lab, ...) do { rows[n].l = lab; snprintf(rows[n].v, sizeof(rows[n].v), __VA_ARGS__); n++; } while (0)
	ROW("KILLS", "%s", FmtThousands(C->kills));
	ROW("SPAWN FRAGS", "%s", FmtThousands(C->spawn_frags));
	ROW("SUICIDES", "%s", FmtThousands(C->suicides));
	if (C->teamkills > 0) ROW("TEAMKILLS", "%s", FmtThousands(C->teamkills));
	ROW("DAMAGE GIVEN", "%s", FmtThousands(C->dmg_given));
	ROW("DAMAGE TAKEN", "%s", FmtThousands(C->dmg_taken));
	ROW("DAMAGE / DEATH", "%s", FmtThousands(C->avg_taken_to_die >= 0 ? (int)C->avg_taken_to_die : C->deaths ? C->dmg_taken / C->deaths : 0));
	if (C->dmg_team > 0) ROW("TEAM DAMAGE", "%s", FmtThousands(C->dmg_team));
	if (C->dmg_self > 0) ROW("SELF DAMAGE", "%s", FmtThousands(C->dmg_self));
#undef ROW
	tallest = max(QWL_WEAPONS, C->map_count);
	tallest = max(n, tallest);
	e = StatIn(9, 0, 0.6f); old = PushAlpha(e);
	by = Draw_StatHead(x0, y, cw, "COMBAT", "TOTALS");
	Draw_StatHead(x0 + cw + ST_GRID, y, cw, "WEAPON ACCURACY", NULL);
	if (C->map_count) Draw_StatHead(x0 + 2 * (cw + ST_GRID), y, cw, "WIN RATE PER MAP", NULL);
	a = Rect(x0, by, cw, 0); b = Rect(x0 + cw + ST_GRID, by, cw, 0); m = Rect(x0 + 2 * (cw + ST_GRID), by, cw, 0);
	PopAlpha(old);
	for (i = 0; i < tallest; i++) {
		float ry = by + i * (ST_ROW + ST_GAP), ei = StatIn(10 + min(i, 10), 0.03f, 0.5f), o2 = PushAlpha(ei);
		qwl_text_t l = TLabel(WP(10), COL_FG_2), v = THead(WP(15), COL_WHITE), k = TS(F_BODY, WP(11), 0, COL_FG_DIM);
		l.track = 0.2f;
		if (i < n) {   // combat
			qwl_rect_t r = Rect(a.x, ry, a.w, ST_ROW);
			UI_Box(r, COL_ROW);
			UI_TextBox(Rect(r.x + WP(16), r.y, r.w, r.h), l, HA_LEFT, VA_MIDDLE, rows[i].l);
			UI_TextBox(Rect(r.x, r.y, r.w - WP(16), r.h), v, HA_RIGHT, VA_MIDDLE, rows[i].v);
		}
		if (i < QWL_WEAPONS) {   // accuracy, a bar for it
			qwl_rect_t r = Rect(b.x, ry, b.w, ST_ROW);
			int acc = C->weapons[i].accuracy;
			float o3 = PushAlpha(acc < 0 && !C->weapons[i].kills ? 0.4f : 1.0f), bx = r.x + WP(64), bw = r.w - WP(64) - WP(150);
			float fill = acc > 0 ? acc / 100.0f * EaseOutQuint(StatIn(11 + i, 0.04f, 0.9f)) : 0;
			UI_Box(r, COL_ROW);
			UI_TextBox(Rect(r.x + WP(16), r.y, r.w, r.h), l, HA_LEFT, VA_MIDDLE, UI_Upper(qwl_weapon_ids[i]));
			UI_NineSliceTint(Rect(bx, r.y + r.h / 2 - WP(3), bw, WP(6)), WP(3), "rr-white", COL_BAND, 1.0f);
			if (fill > 0) UI_NineSliceTint(Rect(bx, r.y + r.h / 2 - WP(3), max(WP(6), bw * fill), WP(6)), WP(3), "rr-white", COL_ACCENT, 1.0f);
			v.color = acc >= 0 ? COL_WHITE : COL_FG_FAINT;
			UI_TextBox(Rect(r.x, r.y, r.w - WP(80), r.h), v, HA_RIGHT, VA_MIDDLE, acc >= 0 ? va("%d%%", acc) : "-");
			UI_TextBox(Rect(r.x, r.y, r.w - WP(16), r.h), k, HA_RIGHT, VA_MIDDLE, FmtThousands(C->weapons[i].kills));
			PopAlpha(o3);
		}
		if (i < C->map_count) {   // a map: its win rate as a bar, a streak flagged
			qwl_rect_t r = Rect(m.x, ry, m.w, ST_ROW);
			int mwr = C->maps[i].winrate;
			color_t c = mwr >= 50 ? COL_WIN : COL_LOSS;
			float bx = r.x + WP(124), bw = r.w - WP(124) - WP(170), grow = EaseOutQuint(StatIn(11 + i, 0.03f, 0.9f));
			UI_Box(r, COL_ROW);
			UI_TextFit(r.x + WP(16), r.y + (r.h - UI_CapHeight(l)) / 2, l, WP(104), UI_Upper(C->maps[i].map));
			UI_NineSliceTint(Rect(bx, r.y + r.h / 2 - WP(3), bw, WP(6)), WP(3), "rr-white", COL_BAND, 1.0f);
			UI_NineSliceTint(Rect(bx, r.y + r.h / 2 - WP(3), max(WP(6), bw * max(2, mwr) / 100.0f * grow), WP(6)), WP(3), "rr-white", c, 1.0f);
			v.color = c;
			UI_TextBox(Rect(r.x, r.y, r.w - WP(90), r.h), v, HA_RIGHT, VA_MIDDLE, va("%d%%", mwr));
			UI_TextBox(Rect(r.x, r.y, r.w - WP(16), r.h), k, HA_RIGHT, VA_MIDDLE, va("%d-%d", C->maps[i].wins, C->maps[i].losses));
			if (C->maps[i].streak >= 3) UI_PicTint(Rect(r.x + r.w - WP(76), r.y + r.h / 2 - WP(7), WP(14), WP(14)), "icon-flame", COL_ACCENT_HOT, 1.0f);
		}
		PopAlpha(o2);
	}
	return by + tallest * (ST_ROW + ST_GAP);
}

float ProfStats_Draw(float x0, float y0, float w, const qwl_profile_t *P, const char *who, float dt)
{
	// the first row's columns: win rate, QWLR, the career, the points chart (the rows under it: what's left of the chart's column, and it)
	float y = y0, e, old, c1 = w * 0.17f, cq = w * 0.13f, c3 = (w - c1 - cq - 3 * ST_GRID) * 0.48f, c2 = w - c1 - cq - c3 - 3 * ST_GRID, by, rowh;
	int i, wins = 0, losses = 0;
	qwl_seasonp_t SP = Prof_SeasonModes(P, who);   // the season looked at's
	const qwl_pmode_t *modes = SP.modes;
	qwl_seasonm_t M = Prof_SeasonMatches(P, who, prof_season);

	y += WP(42) + WP(26);   // the season's and the mode's dropdowns above it (Draw_Profile draws them last: they open over this)
	if (SP.state != QWL_LADDER_READY) {   // the season's standings not in: no made-up record
		Draw_Fetch(Rect(x0, y, w, FETCH_PANEL_H), SP.state, "THE SEASON", SP.error);
		return y + FETCH_PANEL_H;
	}

	QWL_API_Career(who, StatModeId(stat_mode), prof_season_all ? QWL_SEASON_ALL : prof_season, StatKind(), &st_career);
	if (StatKind() == QWL_GT_SOLO && !prof_season_all) {   // the ladder's record, as its standings have it
		if (stat_mode == 0) {
			for (i = 0; i < QWL_PROFILE_MODES; i++) { wins += modes[i].wins; losses += modes[i].losses; }
		}
		else { wins = modes[stat_mode - 1].wins; losses = modes[stat_mode - 1].losses; }
	}
	else {   // (another type's, or every season's: its maps', the career's; a Quick Play game is one)
		for (i = 0; i < st_career.map_count; i++) { wins += st_career.maps[i].wins; losses += st_career.maps[i].losses; }
	}
	if (st_career.state != QWL_LADDER_READY) {
		Draw_Fetch(Rect(x0, y, w, FETCH_PANEL_H), st_career.state, "STATS", st_career.error);
		return y + FETCH_PANEL_H;
	}
	if (!st_career.matches) {
		qwl_rect_t r = Rect(x0, y, w, WP(150));
		e = StatIn(1, 0, 0.6f); old = PushAlpha(e);
		UI_Box(r, COL_ROW);
		UI_TextBox(Rect(r.x, r.y + WP(52), r.w, 0), TLabel(WP(13), COL_FG_2), HA_CENTER, VA_TOP,
		           va("NO %s%s MATCHES %s", StatTypeWord(), StatModeLabel(stat_mode), prof_season ? "THAT SEASON" : "YET"));
		UI_TextBox(Rect(r.x, r.y + WP(80), r.w, 0), TBody(WP(12), COL_FG_DIM), HA_CENTER, VA_TOP,
		           va("Stats appear here once %s plays %s games.", P->username, StatKind() == QWL_GT_QP ? "Quick Play" : "these"));
		PopAlpha(old);
		return y + r.h;
	}

	// the first row; then the match awards (team series)
	rowh = WP(252);
	St_WinRate(x0, y, c1, rowh, wins, losses);
	St_Qwlr(x0 + c1 + ST_GRID, y, cq, rowh, modes);
	St_Career(x0 + c1 + cq + 2 * ST_GRID, y, c2, rowh);
	by = St_Chart(x0 + w - c3, y, c3, rowh, &M);
	y = by + rowh + ST_GRID + WP(8);
	if (st_career.mvp_eligible > 0) y = St_Awards(x0, y, w);

	// the second row; the third
	rowh = WP(170);
	St_Items(x0, y, w - c3 - ST_GRID, rowh);
	by = St_Weapons(x0 + w - c3, y, c3, rowh);
	y = by + rowh + ST_GRID + WP(8);
	return St_Tables(x0, y, w);
}

void ProfStats_Dropdowns(float x0, float y0)
{
	const char *sl[QWL_PROFILE_MODES + 1];
	float e, old;
	int i;
	sl[0] = "OVERALL";
	for (i = 0; i < QWL_PROFILE_MODES; i++) sl[i + 1] = ProfModeLabel(i);
	e = TabIn(0, 0, 0.5f); old = PushAlpha(e);
	Draw_ProfSeasonDrop(Rect(x0, y0, PROF_SEASON_W, OV_DROP));   // the season, the mode beside it, the game type beside that
	UI_Dropdown(Rect(x0 + PROF_SEASON_W + WP(10), y0, WP(280), OV_DROP), HIT_SMODE, sl, QWL_PROFILE_MODES + 1, stat_mode, prof_drop == PDROP_STAT_MODE);
	UI_Dropdown(Rect(x0 + PROF_SEASON_W + WP(300), y0, WP(240), OV_DROP), HIT_STYPE, st_type_names, ST_TYPES, stat_type,
	            prof_drop == PDROP_STAT_TYPE);
	PopAlpha(old);
}

qbool ProfStats_Click(int id, int was_open)
{
	if (id == HIT_SMODE) { prof_drop = was_open == PDROP_STAT_MODE ? PDROP_NONE : PDROP_STAT_MODE; Sound_Play(QWL_SND_TICK); }
	else if (id > HIT_SMODE && id < HIT_SMODE_LAST) Stat_Mode(id - HIT_SMODE - 1);
	else if (id == HIT_SMODE_LAST) { /* outside it: the page closed it */ }
	else if (id == HIT_STYPE) { prof_drop = was_open == PDROP_STAT_TYPE ? PDROP_NONE : PDROP_STAT_TYPE; Sound_Play(QWL_SND_TICK); }
	else if (id > HIT_STYPE && id < HIT_STYPE_LAST) Stat_Type(id - HIT_STYPE - 1);
	else if (id == HIT_STYPE_LAST) { /* outside it: the page closed it */ }
	else return false;
	return true;
}

void ProfStats_Persist(qwl_persist_t *p)
{
	PERSIST(p, stat_mode);
	PERSIST(p, stat_type);
}

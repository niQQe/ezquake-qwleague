/*
QWLeague screen — PROFILE: OVERVIEW (qwl_page_profile.h).
*/

#include "qwl_page_profile.h"
#include "qwl_match.h"

static int         prof_mode;      // the mode looked at: index into qwl_profile_mode_ids
static int         map_metric;     // the maps compared by: 0 win rate, 1 games
TRANSIENT static double      mode_t0 = -10;  // the mode picked last: what's of it comes in anew from here
TRANSIENT static double      maps_t0 = -10;  // ...the maps' metric picked last: the maps alone come in anew
TRANSIENT static qwl_glide_t mode_glide;     // the picked mode's highlight, easing to it (x: its row's top)

static void Profile_Mode(int m)
{
	m = (m + QWL_PROFILE_MODES) % QWL_PROFILE_MODES;   // (it indexes the profile's modes)
	prof_drop = PDROP_NONE;
	if (m != prof_mode) {
		prof_mode = m;
		mode_t0 = UI_Now();
		Sound_Play(QWL_SND_TICK);
	}
}
//
// After Overwatch's, in three columns, each under a title of its own (its
// dropdown on the title's row). Matches played in every mode, a bar each
// (press one to look at it), the season picked over them; the mode looked
// at: its season in three figures, its points over the season (a chart); and
// its maps compared (rows as the modes'), by win rate or by
// games. A mode picked switches them; nothing replays.

static const char *const map_metric_labels[2] = { "WIN RATE", "GAMES" };

#define OV_CHART_MIN WP(120)   // the mode's points over the season: the chart's height at least (else down to the modes' foot)...
#define OV_CHART_PAD WP(16)    // ...its insides' margin...
#define OV_CHART_AXIS WP(44)  // ...the points' names down its left, the plot right of them
#define COL_OV_AREA  QWL_RGB(QWL_HEX_ACCENT, 70)   // under the points' line (fading down from it)
#define OV_TIER_LINE_A 120     // a tier's threshold across the chart: its colour this strong (of 255)
#define OV_POLY_A      0.16f  // the season tiles' facets (stage-poly): tinted their colour this strongly
#define OV_ART_W WP(84)   // a mode row's art: PLAY's tile in small (its living art), this wide...
#define OV_ART_H WP(46)   // ...this tall, in a row OV_ROW_MIN tall (grown with a taller one)
#define OV_COL_H   WP(456)   // the modes' column this tall (its rows shared out over it), the chart's foot level with its foot
#define OV_ROW_GAP WP(6)     // ...its rows this far apart
#define OV_ROW_MIN WP(60)    // ...a row's contents laid out for this height (centred in a taller one)
#define OV_ROW_H   ((OV_COL_H - (QWL_PROFILE_MODES - 1) * OV_ROW_GAP) / QWL_PROFILE_MODES)   // ...each row's share of it

TRANSIENT static int    ov_pt_ids[OV_PTS_MAX];   // the match each of the chart's points ends (0: none, the start)
TRANSIENT static qwl_art_clock_t ov_art_clock = ART_CLOCK_INIT;   // the row whose art is playing (under the pointer), since when
TRANSIENT static qwl_career_t ov_career;   // the mode's career (its maps), a snapshot: refreshed only when it changes

// Mode row i's art, PLAY's tile in small, in r: under the pointer (not the
// mode looked at) it plays; the mode looked at, its end in colour; else still
// and grey, as PLAY's tiles.
static void Draw_OvModeArt(int i, qwl_rect_t r, qbool sel, qbool hot)
{
	int mi = Match_ModeIndex(qwl_profile_mode_ids[i]), base = mi >= 0 ? Match_BaseOf(mi) : 0;
	qbool play = hot && !sel;
	float t = Match_ModeArtTime(&ov_art_clock, i, play);
	UI_Card(r, COL_BAND);
	Match_DrawModeArt(base, r, r, t, !sel && (!play || t <= 0));
}

// The mode's ranked points over the season, oldest first, into pts: the
// points going into its first match, then after each; idx[k] the match point
// k ends (-1: the start). Returns how many.
static int Ov_Points(const qwl_pmatch_t *m, int n, const char *mode, int *pts, int *idx)
{
	int k, c = 0;
	for (k = n - 1; k >= 0 && c < OV_PTS_MAX; k--) {   // (the first adds two: OV_PTS_MAX >= 2)
		if (strcmp(m[k].mode, mode) || !m[k].ranked || m[k].elo_after <= 0) continue;
		if (!c && m[k].elo_before > 0) { pts[c] = m[k].elo_before; idx[c++] = -1; }
		pts[c] = m[k].elo_after;
		idx[c++] = k;
	}
	return c;
}

// The points over the season in r, as a line drawn in from the left (e),
// edge to edge: a few gridlines named with their points; the tiers'
// thresholds in its range in their colours, named over them; under the line
// its colour, fading down. Each match a ring on it (the peak white, named);
// under the pointer, a match is named (press it for its report).
static void Draw_Points(qwl_rect_t r, const qwl_pmatch_t *m, const int *pts, const int *idx, int n, float e)
{
	qwl_rect_t in = Rect(r.x + OV_CHART_PAD + OV_CHART_AXIS, r.y + OV_CHART_PAD + WP(14), r.w - 2 * OV_CHART_PAD - OV_CHART_AXIS, r.h - 2 * OV_CHART_PAD - WP(14));
	qwl_text_t gk = TLabel(WP(7.5f), COL_FG_DIM), tk = TLabel(WP(7.5f), COL_FG_2), pk = TLabel(WP(8), COL_WHITE);
	int k, t, lo = pts[0], hi = pts[0], peak = 0, hot = -1, grid;
	float span, step, reach, x, y, px, py, d;
	gk.track = 0.15f; tk.track = 0.25f; pk.track = 0.25f;
	for (k = 1; k < n; k++) {
		lo = min(lo, pts[k]);
		hi = max(hi, pts[k]);
		if (pts[k] > pts[peak]) peak = k;
	}
	span = (float)max(hi - lo + 40, 80);   // a little air over and under it; a flat season isn't a cliff
	lo = (lo + hi) / 2 - (int)(span / 2);
	step = in.w / (n - 1);
	reach = in.x + in.w * e;
#define OV_Y(v) (in.y + in.h - in.h * ((v) - lo) / span)
	UI_Box(r, COL_ROW);
	grid = span > 400 ? 100 : span > 160 ? 50 : 25;   // gridlines on round points, three to eight of them, named left of the plot
	for (t = (lo / grid + 1) * grid; t < lo + span; t += grid)
		UI_TextBox(Rect(r.x + OV_CHART_PAD, OV_Y(t), OV_CHART_AXIS - WP(10), 0), gk, HA_RIGHT, VA_MIDDLE, FmtThousands(t));
	UI_ClipBegin(Rect(in.x - WP(3), r.y, in.w + WP(6), r.h));   // the ground and the line in the plot (a hair past its edges: UI_Line drops a segment whose end the clip hides, and the newest point sits on its right edge)
	d = 1.0f / qwl_ui.s;   // a screen pixel: the ground's columns meet edge to edge (wider ones would band)
	for (x = floorf(in.x / d) * d; x < reach; x += d) {   // the ground under the line...
		float u = Clamp01((x - in.x) / in.w) * (n - 1);
		int a = min((int)u, n - 2);
		y = OV_Y(pts[a] + (pts[a + 1] - pts[a]) * (u - a));
		UI_Fill(Rect(x, y, d, in.y + in.h - y), COL_OV_AREA);
	}
	UI_PicTint(Rect(in.x - 1, in.y, in.w + 2, in.h + 1), "ramp", COL_ROW, 1.0f);   // ...fading down into the box
	for (t = (lo / grid + 1) * grid; t < lo + span; t += grid) UI_Fill(Rect(in.x, OV_Y(t), in.w, 1), COL_RULE_STRONG);   // over it, the gridlines
	for (t = 1; tiers[t].min > 0; t++) {   // the thresholds in its range (tiers[]: highest first, Eternal's never reached)
		if (tiers[t].min <= lo || tiers[t].min >= lo + span) continue;
		y = OV_Y(tiers[t].min);
		UI_Fill(Rect(in.x, y, in.w, 1), QWL_RGB(tiers[t].hex, OV_TIER_LINE_A));
		tk.color = QWL_RGB(tiers[t].hex, 255);
		UI_TextBox(Rect(in.x, y - WP(4), in.w - WP(4), 0), tk, HA_RIGHT, VA_BOTTOM, tiers[t].label);
	}
	for (k = 0; k + 1 < n; k++) {   // the line, as far as it's come
		float x0 = in.x + k * step, x1 = x0 + step, y0 = OV_Y(pts[k]), y1 = OV_Y(pts[k + 1]);
		if (x0 >= reach) break;
		if (x1 > reach) { y1 = y0 + (y1 - y0) * (reach - x0) / step; x1 = reach; }
		UI_Line(x0, y0, x1, y1, WP(2.5f), COL_ACCENT);
	}
	UI_ClipEnd();
	for (k = 0; k < n; k++) {   // the matches: rings on the line
		qwl_rect_t col = Rect(in.x + k * step - step / 2, r.y, step, r.h);
		px = in.x + k * step; py = OV_Y(pts[k]);
		ov_pt_ids[k] = idx[k] >= 0 ? m[idx[k]].id : 0;
		if (idx[k] < 0 || px > reach) continue;
		if (UI_Hover() == HIT_POPT0 + k) hot = k;
		d = hot == k ? WP(13) : k == peak ? WP(11) : WP(9);
		UI_NineSliceTint(RCentered(Rect(px, py, 0, 0), d, d), d / 2, "rr-white", k == peak ? COL_WHITE : COL_ACCENT, 1.0f);
		UI_NineSliceTint(RCentered(Rect(px, py, 0, 0), d * 0.45f, d * 0.45f), d * 0.225f, "rr-white", COL_ROW, 1.0f);
		UI_Region(HIT_POPT0 + k, col);
	}
	if (in.x + peak * step <= reach) {   // the peak, named over it
		px = in.x + peak * step; py = OV_Y(pts[peak]);
		UI_TextBox(Rect(bound(in.x, px - WP(60), in.x + in.w - WP(120)), py - WP(12), WP(120), 0), pk,
		           px < in.x + WP(60) ? HA_LEFT : px > in.x + in.w - WP(60) ? HA_RIGHT : HA_CENTER, VA_BOTTOM, va("PEAK %s", FmtThousands(pts[peak])));
	}
	if (hot >= 0) {
		const qwl_pmatch_t *h = &m[idx[hot]];
		int moved = hot > 0 ? pts[hot] - pts[hot - 1] : h->elo_after - h->elo_before;
		UI_Fill(Rect(in.x + hot * step, in.y, 1, in.h), COL_RULE_STRONG);
		UI_Tooltip(va("%s  %+d  -  %s POINTS%s%s", h->won ? "WIN" : "LOSS", moved, FmtThousands(pts[hot]), h->opponents[0] ? "  -  VS " : "", h->opponents));
	}
#undef OV_Y
}

void Draw_PointsMoved(qwl_rect_t r, qwl_valign_t v, const qwl_pmatch_t *m, int n, const char *mode)
{
	int pts[OV_PTS_MAX], idx[OV_PTS_MAX], np = Ov_Points(m, n, mode, pts, idx), moved;
	qwl_text_t t = THead(WP(17), COL_WIN);
	if (np < 2) return;
	moved = pts[np - 1] - pts[0];
	t.track = 0.02f;
	if (moved < 0) t.color = COL_LOSS;
	UI_TextBox(r, t, HA_RIGHT, v, va("%+d", moved));
}

// Whether the mode's ladder matches are all placement games (none ranked,
// some played); the rest (Quick Play, tournaments, pracs) move no points.
static qbool Ov_OnlyPlacement(const qwl_pmatch_t *m, int n, const char *mode)
{
	int k, some = 0;
	for (k = 0; k < n; k++) {
		if (strcmp(m[k].mode, mode) || (m[k].type != QWL_GT_SOLO && m[k].type != QWL_GT_TEAM)) continue;
		if (m[k].ranked) return false;
		some++;
	}
	return some > 0;
}

void Draw_PointsChart(qwl_rect_t r, const qwl_seasonm_t *M, const char *mode, float reveal)
{
	int pts[OV_PTS_MAX], idx[OV_PTS_MAX], np = Ov_Points(M->items, M->n, mode, pts, idx);
	qwl_text_t hc = TLabel(WP(9), COL_FG_DIM);
	const char *why = prof_season ? "NOT ENOUGH RANKED MATCHES THAT SEASON" : "NOT ENOUGH RANKED MATCHES YET";
	if (np >= 2) {
		Draw_Points(r, M->items, pts, idx, np, reveal);
		return;
	}
	hc.track = 0.3f;
	UI_Box(r, COL_ROW);
	if (M->state != QWL_LADDER_READY) Draw_Fetch(r, M->state, "MATCHES", M->error);
	else {
		if (Ov_OnlyPlacement(M->items, M->n, mode))
			why = prof_season ? "ONLY PLACEMENT GAMES THAT SEASON: NO POINTS" : "POINTS SHOW ONCE PLACEMENT IS DONE";
		UI_TextBox(r, hc, HA_CENTER, VA_MIDDLE, why);
	}
}

// What's of the mode picked: in from the tab's arrival or the mode's, whichever was last.
static float ModeIn(int i, float step, float dur)
{
	return Stagger(ViewClock(max(mode_t0, prof_tab_t0)), i, step, dur);
}

// Every mode, its matches played (press one to look at it), down the left
// column from top, its rows filling OV_COL_H. Returns its foot.
static float Ov_Modes(float lx, float lw, float top, const int *games, int most, float dt)
{
	float y = top, e, old;
	int i;
	for (i = 0; i < QWL_PROFILE_MODES; i++) {   // the rows' ground
		e = TabIn(1 + i, 0.04f, 0.5f); old = PushAlpha(e);
		UI_GrowBegin(HIT_POROW0 + i, Rect(lx, y + i * (OV_ROW_H + OV_ROW_GAP), lw, OV_ROW_H));
		UI_Box(Rect(lx, y + i * (OV_ROW_H + OV_ROW_GAP), lw, OV_ROW_H), UI_Hover() == HIT_POROW0 + i ? COL_ROW_HOT : COL_ROW);
		UI_GrowEnd();
		PopAlpha(old);
	}
	e = TabIn(1 + prof_mode, 0.04f, 0.5f); old = PushAlpha(e);
	// the highlight, easing to the mode picked
	Draw_PickedRow(&mode_glide, lx, lw, y, prof_mode * (OV_ROW_H + OV_ROW_GAP), OV_ROW_H, HIT_POROW0 + prof_mode, dt);
	PopAlpha(old);
	for (i = 0; i < QWL_PROFILE_MODES; i++) {
		qwl_rect_t row = Rect(lx, y, lw, OV_ROW_H), bar;
		qbool sel = i == prof_mode, hot = UI_Hover() == HIT_POROW0 + i;
		qwl_text_t lb = THead(WP(16), sel || hot ? COL_WHITE : COL_FG), ct = TS(F_DISPLAY, WP(13), 0.02f, sel ? COL_WHITE : COL_FG_2);
		// a row taller than its contents: its art grown, the rest centred
		float k = max(1.0f, row.h / OV_ROW_MIN), th = OV_ART_W * k, pad = (row.h - OV_ROW_MIN) / 2;
		e = TabIn(1 + i, 0.04f, 0.5f); old = PushAlpha(e);
		UI_GrowBegin(HIT_POROW0 + i, row);   // ...its contents with it
		Draw_OvModeArt(i, Rect(row.x + WP(8), row.y + (row.h - OV_ART_H * k) / 2, th, OV_ART_H * k), sel, hot);
		UI_TextAt(row.x + WP(10) + th + WP(14), row.y + pad + WP(13), lb, UI_Upper(ProfModeLabel(i)));
		UI_TextBox(Rect(row.x, row.y + pad + WP(14), row.w - WP(14), 0), ct, HA_RIGHT, VA_TOP,
		           games[i] == 1 ? "1 MATCH" : va("%d MATCHES", games[i]));
		bar = Rect(row.x + WP(10) + th + WP(14), row.y + row.h - pad - WP(17), row.w - th - WP(38), WP(6));
		UI_NineSliceTint(bar, WP(3), "rr-white", sel ? COL_ACCENT_DEEP : COL_SURFACE_3, 1.0f);   // on the accent: its deep, its fill white
		if (games[i]) UI_NineSliceTint(Rect(bar.x, bar.y, max(WP(6), bar.w * games[i] / most), bar.h), WP(3), "rr-white", sel ? COL_WHITE : COL_FG_DIM, 1.0f);
		UI_Region(HIT_POROW0 + i, row);
		UI_GrowEnd();
		PopAlpha(old);
		y += OV_ROW_H + OV_ROW_GAP;
	}
	return y;
}

// The mode looked at, the middle column (its title at y0, its boxes from
// top): its season in three tiles, its points over the season under them.
// Still in placement: the ranking tile unranked's (IN PLACEMENT, no points,
// how far through placement), the other two as played. Returns its foot.
static float Ov_Season(float mx, float mw, float y0, float top, const qwl_pmode_t *pm, int g, const qwl_seasonm_t *M)
{
	int ti = TierByElo(pm->elo), i;
	qwl_rect_t box = Rect(mx, top, mw, WP(232));
	float y, e, old;
	e = TabIn(0, 0, 0.5f); old = PushAlpha(e);
	Draw_OvTitle(mx, y0, mw, "SEASON STATS");
	PopAlpha(old);
	{   // three tiles, Overwatch's: its picture, the figure big, a rule, what it is, a line under
		qwl_text_t v = THead(WP(38), COL_WHITE), l = TLabel(WP(10.5f), COL_FG_2), sub = TS(F_BODY, WP(12), 0.02f, COL_FG_DIM);
		float tg = WP(10), tw = (mw - 2 * tg) / 3, ih = WP(66);
		int wr = g ? (int)(100.0f * pm->wins / g + 0.5f) : 0;
		char fig[3][24], lab[3][24], det[3][32];
		l.track = 0.25f;
		strlcpy(fig[0], pm->placed ? FmtThousands(pm->elo) : "-", sizeof(fig[0]));
		strlcpy(lab[0], pm->placed ? UI_Upper(tiers[ti].label) : pm->played ? "IN PLACEMENT" : "UNRANKED", sizeof(lab[0]));
		if (pm->placed) strlcpy(det[0], pm->peak ? va("Peak %s points", FmtThousands(pm->peak)) : "", sizeof(det[0]));
		else strlcpy(det[0], pm->played ? FmtPlacement(pm->wins + pm->losses, Prof_PlacementGames()) : "", sizeof(det[0]));
		strlcpy(fig[1], pm->qwlr >= 0 ? va("%.2f", pm->qwlr) : "-", sizeof(fig[1]));
		strlcpy(lab[1], "AVERAGE QWLR", sizeof(lab[1]));
		strlcpy(det[1], pm->qwlr >= 0 ? va("%s", UI_QwlrTier(pm->qwlr)) : "No rated matches yet", sizeof(det[1]));
		strlcpy(fig[2], g ? va("%d%%", wr) : "-", sizeof(fig[2]));
		strlcpy(lab[2], "WIN RATE", sizeof(lab[2]));
		strlcpy(det[2], g ? va("%d wins  -  %d losses", pm->wins, pm->losses) : "", sizeof(det[2]));
		for (i = 0; i < 3; i++) {
			// Overwatch's: its emblem up top on faint facets of its colour (a glow behind it), fading
			// out down the tile; under it, the figure big, what it is, a line
			qwl_rect_t t, st;
			// unranked: all of them grey (in placement: the ranking's)
			color_t sc = !pm->played || (i == 0 && !pm->placed) ? COL_UNRANKED
			           : i == 0 ? QWL_RGB(tiers[ti].hex, 255) : i == 1 ? COL_ACCENT : COL_ACCENT_HOT;
			float ic, fy;
			e = ModeIn(1 + i, 0.06f, 0.6f); old = PushAlpha(e);
			t = Rect(mx + i * (tw + tg) + WP(16) * (1 - e), box.y, tw, box.h);
			st = Rect(t.x, t.y, t.w, WP(104));
			UI_Box(t, COL_SURFACE);   // darker than a row: the facets and the emblem's light show on it
			// low-poly facets in its colour, faint, fading out slowly; inside its edge. The ranking
			// tile's light up in waves over them: single facets flaring as a wave reaches them
			UI_PicRoundedTintAt(RInset(t, 1), FacetArt(st.x, st.y, st.w), "stage-poly", sc, QWL_RADIUS_SOFT - 1, OV_POLY_A);
			if (i == 0) Draw_FacetWaves(RInset(t, 1), FacetArt(st.x, st.y, st.w), sc, 0);
			ic = st.y + st.h / 2;
			UI_ClipBegin(RInset(t, 1));   // the glow behind the emblem: inside its edge too
			UI_PicTint(RCentered(Rect(t.x + t.w / 2, ic, 0, 0), ih * 2.4f, ih * 2.0f), "glow-white", sc, 0.22f);
			UI_ClipEnd();
			if (i == 0 && pm->rank > 0) {   // their place on the ladder, in its corner
				qwl_text_t rk = THead(WP(18), COL_WHITE);
				rk.track = 0.02f;
				UI_TextAt(t.x + WP(12), t.y + WP(12), rk, va("#%d", pm->rank));
			}
			if (i == 0) {   // the tier's sigil, living (unranked, in placement: its emblem)
				if (pm->placed) Draw_TierBadge(Rect(t.x + (t.w - ih) / 2, ic - ih / 2, ih, ih), ti, true);
				else UI_Pic(Rect(t.x + (t.w - ih) / 2, ic - ih / 2, ih, ih), "tier-unranked", 1.0f);   // unranked: its own emblem (PLAY's)
			}
			else if (i == 1) UI_Pic(RCentered(Rect(t.x + t.w / 2, ic, 0, 0), ih * 0.86f, ih * 0.86f), pm->played ? "icon-qwlr" : "icon-qwlr-mono", pm->qwlr >= 0 ? 1.0f : 0.35f);   // QWLR's emblem (unranked: in grey)
			else UI_Sprite(RCentered(Rect(t.x + t.w / 2, ic, 0, 0), ih * 1.1f, ih * 1.1f), pm->played ? "ring-arc" : "ring-arc-mono", g ? (int)(wr * e + 0.5f) : 0, 11, 101, 1.0f);   // a ring that much full, filling (unranked: in grey)
			v.color = i == 1 ? (pm->qwlr >= 0 ? UI_QwlrColor(pm->qwlr) : COL_FG_FAINT) : COL_WHITE;
			l.color = sc;   // what it is, in the tile's colour (the tier's: GRANDMASTER in its red)
			fy = st.y + st.h + WP(2) + (t.y + t.h - (st.y + st.h + WP(2)) - (UI_CapHeight(v) + WP(14) + UI_CapHeight(l) + WP(10) + UI_CapHeight(sub))) / 2;
			UI_TextBox(Rect(t.x, fy, t.w, 0), v, HA_CENTER, VA_TOP, fig[i]);
			UI_TextBox(Rect(t.x, fy + UI_CapHeight(v) + WP(14), t.w, 0), l, HA_CENTER, VA_TOP, lab[i]);
			UI_TextBox(Rect(t.x, fy + UI_CapHeight(v) + WP(14) + UI_CapHeight(l) + WP(10), t.w, 0), sub, HA_CENTER, VA_TOP, det[i]);
			PopAlpha(old);
		}
	}

	// its points over the season
	y = box.y + box.h + WP(28);
	{
		qwl_text_t h = THead(WP(17), COL_WHITE);
		const char *mode = qwl_profile_mode_ids[prof_mode];
		float ch;
		h.track = 0.02f;
		e = ModeIn(4, 0.06f, 0.5f); old = PushAlpha(e);
		UI_TextAt(mx, y, h, "POINTS OVER THE SEASON");
		Draw_PointsMoved(Rect(mx, y, mw, 0), VA_TOP, M->items, M->n, mode);
		y += UI_CapHeight(h) + WP(14);
		ch = max(OV_CHART_MIN, top + OV_COL_H - y);   // its foot level with the modes' last row
		Draw_PointsChart(Rect(mx + WP(16) * (1 - e), y, mw, ch), M, mode, EaseOutCubic(ModeIn(1, 0.55f, 1.1f)));
		PopAlpha(old);
		y += ch;
	}
	return y;
}

// The mode looked at's maps compared, the right column (its title at y0,
// its rows from top), by win rate or by games; *metric: where its dropdown
// goes. Returns its foot.
static float Ov_Maps(float rx, float rw, float y0, float top, const char *who, qwl_rect_t *metric)
{
	int order[QWL_CAREER_MAPS], k, j, n;
	float best = 1, y = top, e, old;
	QWL_API_Career(who, qwl_profile_mode_ids[prof_mode], prof_season, QWL_GT_SOLO, &ov_career);
	*metric = Rect(rx + rw - WP(200), y0, WP(200), OV_DROP);
	e = TabIn(0, 0, 0.5f); old = PushAlpha(e);
	Draw_OvTitle(rx, y0, rw - WP(210), "MAP COMPARISON");
	PopAlpha(old);
	n = min(ov_career.map_count, 10);
	for (k = 0; k < ov_career.map_count; k++) order[k] = k;
	for (k = 1; k < ov_career.map_count; k++) {   // by the metric, highest first (insertion: a dozen at most)
		int v = order[k];
		float mv = map_metric ? (float)(ov_career.maps[v].wins + ov_career.maps[v].losses) : (float)ov_career.maps[v].winrate;
		for (j = k - 1; j >= 0; j--) {
			int u = order[j];
			if ((map_metric ? (float)(ov_career.maps[u].wins + ov_career.maps[u].losses) : (float)ov_career.maps[u].winrate) >= mv) break;
			order[j + 1] = u;
		}
		order[j + 1] = v;
	}
	for (k = 0; k < n; k++) best = max(best, map_metric ? (float)(ov_career.maps[order[k]].wins + ov_career.maps[order[k]].losses) : 100.0f);
	if (!n) {
		qwl_text_t t = TLabel(WP(10), COL_FG_DIM);
		t.track = 0.25f;
		UI_Box(Rect(rx, y, rw, WP(90)), COL_ROW);
		if (ov_career.state != QWL_LADDER_READY) Draw_Fetch(Rect(rx, y, rw, WP(90)), ov_career.state, "MAPS", ov_career.error);
		else UI_TextBox(Rect(rx, y, rw, WP(90)), t, HA_CENTER, VA_MIDDLE, prof_season ? "NO MAPS PLAYED IN THIS MODE THAT SEASON" : "NO MAPS PLAYED IN THIS MODE YET");
		y += WP(90);
	}
	for (k = 0; k < n; k++) {   // as the modes' rows: its art in a tile, the name, the figure, a bar under them
		const char *map = ov_career.maps[order[k]].map;
		int g = ov_career.maps[order[k]].wins + ov_career.maps[order[k]].losses;
		float v = map_metric ? (float)g : (float)ov_career.maps[order[k]].winrate, th = OV_ART_W;
		float lead_v = map_metric ? (float)(ov_career.maps[order[0]].wins + ov_career.maps[order[0]].losses) : (float)ov_career.maps[order[0]].winrate;
		qbool lead = v > 0 && v >= lead_v;   // the best, every one tied for it
		qwl_rect_t row = Rect(rx, y, rw, WP(60)), bar;
		qwl_text_t lb = THead(WP(16), COL_FG), ct = TS(F_DISPLAY, WP(13), 0.02f, lead ? COL_ACCENT : COL_FG_2);
		e = Stagger(ViewClock(max(max(mode_t0, maps_t0), prof_tab_t0)), 1 + k, 0.05f, 0.5f); old = PushAlpha(e);
		row = ROffset(row, WP(16) * (1 - e), 0);
		UI_Box(row, COL_ROW);
		UI_PicRounded(Rect(row.x + WP(8), row.y + (row.h - OV_ART_H) / 2, th, OV_ART_H), MapShot(map), SHOT_ASPECT, QWL_RADIUS_SOFT, 1.0f);
		UI_TextAt(row.x + WP(10) + th + WP(14), row.y + WP(13), lb, UI_Upper(map));
		UI_TextBox(Rect(row.x, row.y + WP(14), row.w - WP(14), 0), ct, HA_RIGHT, VA_TOP, map_metric ? va("%d", g) : va("%d%%", ov_career.maps[order[k]].winrate));
		bar = Rect(row.x + WP(10) + th + WP(14), row.y + row.h - WP(17), row.w - th - WP(38), WP(6));
		UI_NineSliceTint(bar, WP(3), "rr-white", COL_SURFACE_3, 1.0f);
		if (v > 0) UI_NineSliceTint(Rect(bar.x, bar.y, max(WP(6), bar.w * v / best), bar.h), WP(3), "rr-white", lead ? COL_ACCENT : COL_FG_DIM, 1.0f);
		PopAlpha(old);
		y += WP(60) + WP(6);
	}
	return y;
}

float ProfOverview_Draw(float x0, float y0, float w, const qwl_profile_t *P, const char *who, qwl_ov_drops_t *drops, float dt)
{
	float gap = WP(44), lw = w * 0.27f, rw = w * 0.33f, mw = w - lw - rw - 2 * gap;
	float lx = x0, mx = lx + lw + gap, rx = mx + mw + gap, bottom = y0, top = y0 + OV_TITLE + WP(18);   // the columns' top, under their titles
	int i, games[QWL_PROFILE_MODES], most = 1;
	qwl_seasonp_t SP = Prof_SeasonModes(P, who);   // the season looked at's
	qwl_seasonm_t M = Prof_SeasonMatches(P, who, prof_season);
	drops->season = Rect(lx, y0, PROF_SEASON_W, OV_DROP);   // drawn last (its menu over the rest); there whatever comes back, to pick another
	if (SP.state != QWL_LADDER_READY) {   // the season's standings not in: nothing made up
		Draw_Fetch(Rect(x0, top, w, FETCH_PANEL_H), SP.state, "THE SEASON", SP.error);
		return top + FETCH_PANEL_H;
	}
	for (i = 0; i < QWL_PROFILE_MODES; i++) {
		games[i] = SP.modes[i].wins + SP.modes[i].losses;
		most = max(most, games[i]);
	}
	// every mode (over them, the season looked at); the mode looked at: its season, its points; its maps
	bottom = max(bottom, Ov_Modes(lx, lw, top, games, most, dt));
	bottom = max(bottom, Ov_Season(mx, mw, y0, top, &SP.modes[prof_mode], games[prof_mode], &M));
	bottom = max(bottom, Ov_Maps(rx, rw, y0, top, who, &drops->metric));
	return bottom;
}

void ProfOverview_Dropdowns(const qwl_ov_drops_t *drops)
{
	float e, old;
	e = TabIn(0, 0, 0.5f); old = PushAlpha(e);
	if (drops->metric.w > 0) UI_Dropdown(drops->metric, HIT_POMET, map_metric_labels, 2, map_metric, prof_drop == PDROP_OV_METRIC);   // (laid out only when the page drew its column)
	if (drops->season.w > 0) Draw_ProfSeasonDrop(drops->season);
	PopAlpha(old);
}

qbool ProfOverview_Click(int id, int was_open)
{
	if (id >= HIT_POROW0 && id <= HIT_POROW_LAST) Profile_Mode(id - HIT_POROW0);
	else if (id >= HIT_POPT0 && id <= HIT_POPT_LAST) {   // a match on the chart: its report
		if (ov_pt_ids[id - HIT_POPT0] > 0) MatchReport_Open(ov_pt_ids[id - HIT_POPT0]);
	}
	else if (id == HIT_POMET) { prof_drop = was_open == PDROP_OV_METRIC ? PDROP_NONE : PDROP_OV_METRIC; Sound_Play(QWL_SND_TICK); }
	else if (id == HIT_POMET + 1 || id == HIT_POMET + 2) {
		if (map_metric != id - HIT_POMET - 1) { map_metric = id - HIT_POMET - 1; maps_t0 = UI_Now(); }
		Sound_Play(QWL_SND_TICK);
	}
	else if (id == HIT_POMET_LAST) { /* outside an open dropdown: the page closed it */ }
	else return false;
	return true;
}

// LEFT / RIGHT step through the modes.
qbool ProfOverview_Key(int key)
{
	if (key != K_LEFTARROW && key != K_RIGHTARROW) return false;
	Profile_Mode(prof_mode + (key == K_RIGHTARROW ? 1 : -1));
	return true;
}

void ProfOverview_Persist(qwl_persist_t *p)
{
	PERSIST(p, prof_mode);
	PERSIST(p, map_metric);
}

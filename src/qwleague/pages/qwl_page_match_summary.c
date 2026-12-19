/*
QWLeague screen — MATCH REPORT: SUMMARY — the game in brief: the players, each
one's rank as it left them (the badge, the points, how far through the tier,
what this game moved), then the maps, each one's shot with its board on it
(Draw_MrShot) (qwl_page_match.h).
*/

#include "qwl_page_match.h"

#define MS_SLIP_H   WP(80)    // a player's slip
#define MS_SLIP_GAP WP(8)
#define MS_BOX_HEAD WP(58)    // a side's box: its name over its slips
#define MS_RANK_W   WP(330)   // a slip's rank: the badge, the points, the bar, the change
#define MS_UNPLAYED_DARK 0.5f  // a map the series never needed: its shot shaded this much more
#define MS_WATCH_H   WP(36)   // a map's replay button, under its shot...
#define MS_WATCH_GAP WP(10)   // ...this far below it

// A player's rank as the game left them, in w from x: the tier's badge; its
// name and the points on top (PROMOTED / DEMOTED beside when it changed
// tier), the change at the end in green or red; under them the bar through
// the tier — where they stand, what this game added (green) or took (red,
// a ghost of what was).
static void Ms_Rank(float x, float cy, float w, const qwl_mr_player_t *p)
{
	int was = TierByElo(p->elo_before), ti = TierByElo(p->elo_after), d = p->elo_after - p->elo_before;
	int lo = tiers[ti].min, hi = ti > 1 ? tiers[ti - 1].min : lo + 200;   // (the top tier: a bar's worth past its floor)
	color_t tc = QWL_RGB(tiers[ti].hex, 255);
	qwl_text_t tn = TLabel(WP(9.5f), tc), pt = TS(F_DISPLAY, WP(22), 0.02f, COL_WHITE), dt = TS(F_DISPLAY, WP(22), 0.02f, d > 0 ? COL_WIN : d < 0 ? COL_LOSS : COL_FG_DIM);
	const char *ds = d > 0 ? va("+%d", d) : va("%d", d), *ps = va("%d", p->elo_after);
	float bs = WP(58), tx = x + bs + WP(14), dw = UI_TextWidth(dt, ds), top = cy - WP(14), right = x + w;
	qwl_rect_t bar = Rect(tx, cy + WP(12), right - tx, WP(6));
	float f0 = bound(0.0f, (float)(min(p->elo_before, p->elo_after) - lo) / (hi - lo), 1.0f), f1 = bound(0.0f, (float)(max(p->elo_before, p->elo_after) - lo) / (hi - lo), 1.0f);
	tn.track = 0.25f;
	Draw_TierBadge(Rect(x, cy - bs / 2, bs, bs), ti, false);
	UI_TextAt(tx, top - UI_CapHeight(pt) / 2, pt, ps);
	UI_TextAt(tx + UI_TextWidth(pt, ps) + WP(10), top - UI_CapHeight(tn) / 2, tn, tiers[ti].label);
	UI_TextAt(right - dw, top - UI_CapHeight(dt) / 2, dt, ds);
	if (was != ti) {   // a tier crossed
		qwl_text_t ct = TLabel(WP(8), ti < was ? COL_WIN : COL_LOSS);
		const char *cs = ti < was ? "PROMOTED" : "DEMOTED";
		ct.track = 0.25f;
		UI_TextAt(right - dw - WP(12) - UI_TextWidth(ct, cs), top - UI_CapHeight(ct) / 2, ct, cs);
	}
	// the bar through the tier: where they stand; this game's part of it
	UI_NineSliceTint(bar, WP(3), "rr-white", COL_GROOVE, 1.0f);
	if (was != ti) { f0 = d > 0 ? 0 : f0; f1 = d < 0 ? 1 : f1; }   // came in from the tier under (or fell from the one over): the bar's whole end is this game's
	UI_BarPart(bar, WP(3), 0, f0, tc, 1.0f);
	UI_BarPart(bar, WP(3), f0, f1, d >= 0 ? COL_WIN : COL_LOSS, d >= 0 ? 1.0f : 0.45f);
}

// What stands in a player's rank when the game didn't move it, or hid it.
static const char *Ms_Unrated(const qwl_matchrep_t *M, const qwl_mr_player_t *p)
{
	if (M->quick_play) return "QUICK PLAY";
	if (!p->elo_before || !p->elo_after) return "UNRANKED GAME";
	return p->placement_done ? "PLACEMENTS COMPLETE" : "PLACEMENT GAME";
}

// The players, a box a side (the winners' lit, WINNER by their name), the best
// rated first: each on a slip (UI_PlayerSlip) — their portrait, their name (a
// team game's player of the match gold, the MVP badge beside) over their
// rating for the game, and their rank as it left them (Ms_Rank; in placement:
// said so).
static float Ms_Players(float x0, float y, float w, const qwl_matchrep_t *M, float e)
{
	const qwl_mr_map_t *series = &MrSeries(M)->all;   // everyone who played, from every map
	const float gap = WP(16), cw = (w - gap) / 2;
	float bottom = y, old = PushAlpha(e);
	int t, i, j;
	y += WP(12) * (1 - e);
	for (t = 1; t <= 2; t++) {
		const qwl_mr_player_t *by[QWL_MR_PLAYERS];
		const char *side = MrSideLabel(M, t);
		int n = 0;
		qwl_rect_t box;
		qwl_text_t hd = TName(WP(18), MrLight(M, t, 255));   // (a side's label: a duel's player as written)
		float sy;
		for (i = 0; i < series->player_count; i++) {
			const qwl_mr_player_t *p = &series->players[i];
			if (p->team != t) continue;
			for (j = n++; j > 0 && by[j - 1]->rating < p->rating; j--) by[j] = by[j - 1];
			by[j] = p;
		}
		box = Rect(x0 + (t - 1) * (cw + gap), y, cw, MS_BOX_HEAD + n * (MS_SLIP_H + MS_SLIP_GAP) + MS_SLIP_GAP);
		hd.track = 0.12f;
		UI_Box(box, COL_ROW);
		if (M->winner_team == t) {
			float bx = box.x + WP(24) + QwTextWidth(hd, side) + WP(12);   // (the side: QW text)
			UI_WashLeft(box, QWL_RADIUS_SOFT, MrLight(M, t, 255), 0.10f, box.w * 0.6f);
			UI_Badge(bx, box.y + WP(22) + UI_CapHeight(hd) / 2 - WP(10), WP(20), "WINNER", COL_WIN, "rim-win-soft");
		}
		Draw_QwText(box.x + WP(24), box.y + WP(22), hd, box.w - WP(48), side);   // (QW text: a clan's tag)
		sy = box.y + MS_BOX_HEAD;
		for (i = 0; i < n; i++) {
			const qwl_mr_player_t *p = by[i];
			// (a team game's: a duel has no player of the match)
			qbool mvp = M->team_mode && M->potm_count && p->username[0] && !strcasecmp(M->potm[0].username, p->username);
			int hit = MrNameHit(p->username);
			qbool hot = hit >= 0 && UI_Hover() == hit;
			qwl_rect_t s = Rect(box.x + WP(8), sy, box.w - WP(16), MS_SLIP_H);
			float av = s.h - WP(16), nx = s.x + WP(8) + av + WP(16), cy = s.y + s.h / 2, ny = cy - WP(10), nw, rx = s.x + s.w - WP(20) - MS_RANK_W;
			qwl_text_t nt = TName(WP(19), hot ? COL_ACCENT_HOT : mvp ? COL_GOLD : MrIsMe(p) ? COL_ACCENT : COL_WHITE);
			qwl_text_t rl = TLabel(WP(8.5f), COL_FG_DIM), rt = TS(F_DISPLAY, WP(15), 0.02f, p->rating >= 0 ? UI_QwlrColor(p->rating) : COL_FG_FAINT);
			float o = PushAlpha(MrIn(1 + i + (t - 1) * 4, 0.04f, 0.5f)), lw, ix;
			rl.track = 0.25f;
			UI_PlayerSlip(s, mvp);
			UI_Avatar(Rect(s.x + WP(8), cy - av / 2, av, av), p->avatar[0] ? p->avatar : NULL, 1.0f);
			nw = UI_TextWidth(nt, MrWho(p));
			nw = min(nw, rx - WP(24) - nx - (mvp ? UI_MvpBadgeW(WP(20)) + WP(12) : 0));
			UI_TextFit(nx, ny - UI_CapHeight(nt) / 2, nt, nw, MrWho(p));
			if (mvp) UI_MvpBadge(nx + nw + WP(12), ny, WP(20));
			lw = UI_TextAt(nx, cy + WP(14) - UI_CapHeight(rl) / 2, rl, "QWL RATING");   // their rating for the game, under the name
			ix = nx + lw + WP(10);
			ix += UI_QwlrIcon(ix, cy + WP(14), rt, p->rating);   // QWLR's emblem before the figure
			UI_TextAt(ix, cy + WP(14) - UI_CapHeight(rt) / 2, rt, MrFmt(p, MC_QWLR));
			UI_Fill(Rect(rx - WP(20), s.y + WP(14), 1, s.h - WP(28)), COL_RULE_FAINT);
			if (p->elo_before && p->elo_after && p->ranked) Ms_Rank(rx, cy, MS_RANK_W, p);
			else UI_TextBox(Rect(rx, s.y, MS_RANK_W, s.h), TLabel(WP(10), COL_FG_FAINT), HA_CENTER, VA_MIDDLE, Ms_Unrated(M, p));
			if (hit >= 0) UI_Region(hit, Rect(nx - WP(4), s.y, nw + WP(8), s.h / 2));
			PopAlpha(o);
			sy += MS_SLIP_H + MS_SLIP_GAP;
		}
		bottom = max(bottom, box.y + box.h);
	}
	PopAlpha(old);
	return bottom;
}

// The maps, three to a row: each one's shot with its board on it
// (Draw_MrShot), all of a row as tall as its biggest board needs, and under
// each played one its replay to watch here (none kept: said so); after them
// the maps the series never needed (a sweep's decider), their shots shaded
// further, NOT PLAYED on them. Pressed (a played one): MAP BY MAP, scrolled to
// it, where each is told in full.
// A map the series never needed in c: its shot shaded further, NOT PLAYED on it.
static void Ms_Unplayed(qwl_rect_t c, const char *map)
{
	qwl_text_t np = TLabel(WP(12), COL_FG_2);
	np.track = 0.3f;
	Draw_MapShot(c, map, UI_Upper(map));
	UI_NineSliceTint(c, WP(8), "rr-white", COL_BLACK, MS_UNPLAYED_DARK);
	UI_TextBox(c, np, HA_CENTER, VA_MIDDLE, "NOT PLAYED");
}

// Played map k in c (pressed: MAP BY MAP, when there are several), its replay
// under it (none kept: said so).
static void Ms_Played(qwl_rect_t c, const qwl_matchrep_t *M, int k)
{
	qwl_rect_t b = Rect(c.x, c.y + c.h + MS_WATCH_GAP, c.w, MS_WATCH_H);
	if (M->map_count > 1) UI_Region(HIT_MRMAP0 + k, c);   // first: the names on it win over it
	Draw_MrShot(c, M, &M->maps[k], true);
	if (UI_Hover() == HIT_MRMAP0 + k) UI_NineSliceTint(c, WP(8), "rim-white", COL_WHITE, 0.5f);
	if (M->maps[k].has_demo) {
		UI_Button(HIT_MRWATCH0 + k, b, BTN_PRIMARY, "WATCH REPLAY", 0);
		return;
	}
	UI_Box(b, COL_ROW);
	UI_TextBox(b, TLabel(WP(10), COL_FG_FAINT), HA_CENTER, VA_MIDDLE, "NO DEMO KEPT");
}

static float Ms_Maps(float x0, float y, float w, const qwl_matchrep_t *M)
{
	const float gap = WP(12), tw = (w - 2 * gap) / 3;
	int i, k, n = M->map_count + M->unplayed_count;
	for (i = 0; i < n; i += 3) {
		float h = tw / SHOT_ASPECT, mh;
		for (k = i; k < i + 3 && k < M->map_count; k++) { mh = MrShotH(M, &M->maps[k], tw); h = max(h, mh); }
		for (k = i; k < i + 3 && k < n; k++) {
			float e = MrIn(9 + k, 0.06f, 0.5f), o = PushAlpha(e);
			qwl_rect_t c = Rect(x0 + (k - i) * (tw + gap), y + WP(10) * (1 - e), tw, h);
			if (k >= M->map_count) Ms_Unplayed(c, M->unplayed[k - M->map_count]);   // never needed
			else Ms_Played(c, M, k);
			PopAlpha(o);
		}
		y += h + (i < M->map_count ? MS_WATCH_GAP + MS_WATCH_H : 0) + gap;   // a row with a played map: its replays under it
	}
	return y - gap;
}

float Draw_MrSummary(float x0, float y, float w, const qwl_matchrep_t *M)
{
	y = MrHeading(x0, y, w, "THE PLAYERS", "RANKS AS THE GAME LEFT THEM");
	y = Ms_Players(x0, y, w, M, MrIn(0, 0, 0.6f)) + WP(36);
	y = MrHeading(x0, y, w, M->map_count == 1 ? "THE MAP" : "THE MAPS", va("%s PLAYED", FmtClock(MrSeries(M)->all.duration)));
	return Ms_Maps(x0, y, w, M) + WP(40);
}

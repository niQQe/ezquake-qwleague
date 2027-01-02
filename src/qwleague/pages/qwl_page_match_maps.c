/*
QWLeague screen — MATCH REPORT: MAP BY MAP — each map under its title, one
box: its card (the shot with its board on it, the name, the replay and the
score, its top three by QWL rating a plate each) over its table. The table is
OVERALL's too (qwl_page_match.h).
*/

#include "qwl_page_match.h"

#define MR_CARD_H    WP(84)    // its card, at least (its name, the score)...
#define MR_SHOT_W    WP(340)   // ...its shot, the board on it
#define MR_TOP_H     WP(68)    // ...a plate of its top three
#define MR_TOP_GAP   WP(8)
#define MR_TOP_COL   WP(80)    // ...a figure's column on it: all one width, so the plates' line up
#define MR_NAME_W    WP(200)   // the table: its names' column
#define MR_STAR      WP(10)    // ...a figure that led the lobby's star
#define MR_WATCH_W   WP(150)   // a map's WATCH REPLAY, on its title's row
#define MR_ROW_H     WP(36)    // ...a line
#define MR_HEAD_H    WP(52)    // ...its heads
#define MR_SKIP_H    (MR_SHOT_W / SHOT_ASPECT + WP(16))   // a map the series never needed: its card, as tall as its shot

typedef struct { const char *label; unsigned color; int group; qbool star; } qwl_mr_col_t;   // color: hex, 0 none
static const qwl_mr_col_t mr_cols[MC_COLS] = {
	{ "QWLR", QWL_HEX_ACCENT_HOT, 0, false },
	{ "EFF", 0, 1, true }, { "F", 0, 1, true }, { "D", 0, 1, false }, { "S", 0, 1, false }, { "TK", 0, 1, false },
	{ "GVN", 0, 2, true }, { "TKN", 0, 2, false }, { "EW", 0, 2, true },
	{ "YA", QWL_HEX_MR_YA, 3, true }, { "RA", QWL_HEX_MR_RA, 3, true }, { "MH", QWL_HEX_MR_MH, 3, true },
	{ "SG", 0, 4, true }, { "LG", 0, 4, true }, { "RL-T", QWL_HEX_MR_RLT, 4, true }, { "RL-K", QWL_HEX_MR_RLK, 4, true }, { "RL-D", QWL_HEX_MR_RLD, 4, false },
	{ "Q", QWL_HEX_MR_QUAD, 5, true }, { "P", QWL_HEX_MR_PENT, 5, true }, { "R", QWL_HEX_MR_RING, 5, true },
};
static const char *mr_groups[6] = { "RATING", "COMBAT", "DAMAGE", "ARMOR & HEALTH", "WEAPONS", "POWERUPS" };

// The columns' share of the table's width past the names: the rating's chip
// and the frags' box wider, so a figure stays centred with its star beside it.
static float MrColK(int c)
{
	return c == MC_QWLR ? 1.7f : c == MC_F ? 1.15f : 1.0f;
}

// Where each column starts past the names (at[MC_COLS]: their end), over w.
static void MrColumns(float w, float *at)
{
	float k = 0;
	int c;
	for (c = 0; c < MC_COLS; c++) k += MrColK(c);
	at[0] = 0;
	for (c = 0; c < MC_COLS; c++) at[c + 1] = at[c] + (w - MR_NAME_W) * MrColK(c) / k;
}

// ---------------------------------------------------------------------------
// the table

// A side's line on a map: its players' added up, its rating their mean.
static void MrTeamLine(const qwl_mr_map_t *m, int team, qwl_mr_player_t *o)
{
	int i, rn = 0;
	float rs = 0;
	memset(o, 0, sizeof(*o));
	o->team = team;
	for (i = 0; i < m->player_count; i++) {
		const qwl_mr_player_t *p = &m->players[i];
		if (p->team != team) continue;
		MrAddLine(o, p);
		if (p->rating >= 0) { rs += p->rating; rn++; }
	}
	o->rating = rn ? rs / rn : -1;
}

static float MrTableH(const qwl_mr_map_t *m, qbool team_mode)
{
	return MR_HEAD_H + (m->player_count + (team_mode ? 2 : 0)) * MR_ROW_H + WP(6);
}

// A star by a figure that led the lobby.
static void MrStar(float x, float cy)
{
	UI_PicTint(Rect(x, cy - MR_STAR / 2, MR_STAR, MR_STAR), "icon-star-fill", COL_GOLD, 1.0f);
}

// The table's heads: the groups over their columns with dividers, then each
// column's label in its colour.
static void MrTableHeads(qwl_rect_t r, const float *at, qbool team_mode, qbool any_rating)
{
	qwl_text_t g = TLabel(WP(7.5f), COL_FG_DIM), h = TLabel(WP(8), COL_FG_DIM);
	int c, g0 = 0;
	g.track = 0.3f; h.track = 0.12f;
	UI_TextAt(r.x + WP(18), r.y + WP(30), h, team_mode ? "TEAM / PLAYER" : "PLAYER");
	for (c = 0; c <= MC_COLS; c++) {
		if (c == MC_COLS || mr_cols[c].group != mr_cols[g0].group) {
			float gx = r.x + MR_NAME_W + at[g0], gw = at[c] - at[g0];
			UI_TextBox(Rect(gx, r.y + WP(10), gw, 0), g, HA_CENTER, VA_TOP, mr_groups[mr_cols[g0].group]);
			UI_Fill(Rect(gx, r.y, 1, r.h), COL_RULE_FAINT);   // top to foot
			g0 = c;
		}
	}
	for (c = 0; c < MC_COLS; c++) {
		h.color = mr_cols[c].color ? QWL_RGB(mr_cols[c].color, 255) : COL_FG_DIM;
		if (c == MC_QWLR) {   // QWLR's emblem before its word, the two centred
			float iw = UI_QwlrIconW(h), x = r.x + MR_NAME_W + (at[c] + at[c + 1] - iw - UI_TextWidth(h, mr_cols[c].label)) / 2;
			if (!any_rating) h.color = COL_FG_FAINT;
			x += UI_QwlrIcon(x, r.y + WP(30) + UI_CapHeight(h) / 2, h, any_rating ? 1 : -1);
			UI_TextAt(x, r.y + WP(30), h, mr_cols[c].label);
			continue;
		}
		UI_TextBox(Rect(r.x + MR_NAME_W + at[c], r.y + WP(30), at[c + 1] - at[c], 0), h, HA_CENTER, VA_TOP, mr_cols[c].label);
	}
	UI_Fill(Rect(r.x, r.y + MR_HEAD_H - 1, r.w, 1), COL_RULE);
}

// A side's line: a band in its swatch, its colour down the edge, its name,
// its figures added up.
static void MrTableSide(qwl_rect_t rr, const float *at, const qwl_mr_map_t *m, const qwl_matchrep_t *M, int t)
{
	qwl_mr_player_t tl;
	qwl_text_t nt = THead(WP(13), COL_WHITE);
	int c;
	MrTeamLine(m, t, &tl);
	UI_Fill(rr, MrSwatch(M, t, 70));
	UI_Fill(Rect(rr.x, rr.y, WP(3), rr.h), MrLight(M, t, 255));
	UI_Fill(Rect(rr.x + WP(17), rr.y + rr.h / 2 - WP(5), WP(10), WP(10)), MrLight(M, t, 255));
	Draw_QwText(rr.x + WP(35), rr.y + rr.h / 2 - UI_CapHeight(nt) / 2, nt, MR_NAME_W, MrTeamLabel(M, t));
	for (c = 0; c < MC_COLS; c++) {
		qwl_text_t vt = TS(F_DISPLAY, WP(12), 0.02f, c == MC_QWLR && tl.rating >= 0 ? UI_QwlrColor(tl.rating) : COL_FG);
		if (c == MC_QWLR && tl.rating < 0) continue;
		UI_TextBox(Rect(rr.x + MR_NAME_W + at[c], rr.y, at[c + 1] - at[c], rr.h), vt, HA_CENTER, VA_MIDDLE, MrFmt(&tl, c));
	}
}

// A player's line: their side's colour faint under it, a hairline over it
// (rule: under another player's; the heads and a side's band have their own
// edge), the accent down the edge when it's you, their name (to their
// profile), their figures — the rating on its chip, the frags on their side's
// swatch, each figure that led the lobby starred (the figure centred in its
// column, the star after it).
static void MrTablePlayer(qwl_rect_t rr, const float *at, const qwl_matchrep_t *M, const qwl_mr_player_t *p, qbool team_mode, qbool rule, const float *best, const qbool *tie_all, int n)
{
	int hit = MrRowHit(), c;
	float cy = rr.y + rr.h / 2;
	qwl_text_t nt = TBody(WP(13), MrIsMe(p) ? COL_ACCENT : COL_WHITE);
	if (p->team) UI_Fill(rr, MrLight(M, p->team, 14));
	if (hit >= 0) {
		if (UI_Hover() == hit) UI_Fill(rr, COL_RULE_FAINT);
		UI_Region(hit, rr);
	}
	if (rule) UI_Fill(Rect(rr.x, rr.y, rr.w, 1), COL_RULE_FAINT);
	if (MrIsMe(p)) UI_Fill(Rect(rr.x, rr.y, WP(3), rr.h), COL_ACCENT);
	Draw_MrName(rr.x + (team_mode ? WP(35) : WP(17)), cy - UI_CapHeight(nt) / 2, nt, MrWho(p), p->username, MR_NAME_W - WP(44));
	for (c = 0; c < MC_COLS; c++) {
		float v = MrStat(p, c), cx = rr.x + MR_NAME_W + (at[c] + at[c + 1]) / 2;
		qbool lead = mr_cols[c].star && !tie_all[c] && v == best[c] && n > 1;
		if (c == MC_QWLR) {
			qwl_rect_t chip = Rect(cx - WP(24), cy - WP(11), WP(48), WP(22));
			if (p->rating < 0) { UI_TextBox(chip, TS(F_BODY, WP(12), 0, COL_FG_FAINT), HA_CENTER, VA_MIDDLE, "-"); continue; }
			UI_QwlrChip(chip, p->rating, WP(11.5f));
			if (v == best[c] && n > 1) MrStar(chip.x + chip.w + WP(3), cy);
		}
		else if (c == MC_F) {
			qwl_rect_t chip = Rect(cx - WP(15), cy - WP(11), WP(30), WP(22));
			color_t top, bottom;
			SideTones(M->clans ? M->clan : NULL, p->team, &top, &bottom);
			Draw_FragBox(chip, p->frags, top, bottom);
			if (lead) MrStar(chip.x + chip.w + WP(3), cy);
		}
		else {
			color_t col = lead ? (mr_cols[c].color ? QWL_RGB(mr_cols[c].color, 255) : COL_ACCENT_HOT)
			            : mr_cols[c].color && v > 0 ? QWL_RGB(mr_cols[c].color, 200) : v > 0 ? COL_FG_2 : COL_FG_FAINT;
			qwl_text_t vt = TS(F_BODY, WP(12), 0, col);
			const char *s = MrFmt(p, c);
			float tw = UI_TextWidth(vt, s);
			UI_TextAt(cx - tw / 2, cy - UI_CapHeight(vt) / 2, vt, s);
			if (lead) MrStar(cx + tw / 2 + WP(3), cy);
		}
	}
}

// A map's table, from (x0, y): the heads, then each side's line over its
// players (a team game), the players by frags (fewer deaths first on a tie).
static float MrTable(float x0, float y, float w, const qwl_mr_map_t *m, qbool team_mode, const qwl_matchrep_t *M)
{
	int order[QWL_MR_PLAYERS], n = m->player_count, i, j, k, c, row = 0;
	float at[MC_COLS + 1], best[MC_COLS];
	qbool any_rating = false, tie_all[MC_COLS];
	qwl_rect_t r = Rect(x0, y, w, MrTableH(m, team_mode));

	for (i = 0; i < n; i++) { order[i] = i; any_rating |= m->players[i].rating >= 0; }
	for (i = 1; i < n; i++) for (j = i; j > 0; j--) {
		const qwl_mr_player_t *a = &m->players[order[j - 1]], *b = &m->players[order[j]];
		if (b->frags > a->frags || (b->frags == a->frags && b->deaths < a->deaths)) { int t = order[j]; order[j] = order[j - 1]; order[j - 1] = t; }
	}
	// the leaders: each column's best figure, unless everyone has it (or no one anything)
	for (c = 0; c < MC_COLS; c++) {
		float lo = 1e9f, v;
		best[c] = -1e9f;
		for (i = 0; i < n; i++) { v = MrStat(&m->players[i], c); best[c] = max(best[c], v); lo = min(lo, v); }
		tie_all[c] = lo == best[c] || best[c] <= 0;
	}

	MrColumns(w, at);
	MrTableHeads(r, at, team_mode, any_rating);
	y = r.y + MR_HEAD_H;
	for (j = 0; j < (team_mode ? 2 : 1); j++) {
		if (team_mode) {
			float o = PushAlpha(MrIn(8 + row++, 0.03f, 0.5f));
			MrTableSide(Rect(r.x + 1, y, r.w - 2, MR_ROW_H), at, m, M, j + 1);
			PopAlpha(o);
			y += MR_ROW_H;
		}
		for (i = 0, k = 0; i < n; i++) {
			const qwl_mr_player_t *p = &m->players[order[i]];
			float o;
			if (team_mode && p->team != j + 1) continue;
			o = PushAlpha(MrIn(8 + row++, 0.03f, 0.5f));
			MrTablePlayer(Rect(r.x + 1, y, r.w - 2, MR_ROW_H), at, M, p, team_mode, k++ > 0, best, tie_all, n);
			PopAlpha(o);
			y += MR_ROW_H;
		}
	}
	return r.y + r.h;
}

float Draw_MrTable(float x0, float y, float w, const qwl_mr_map_t *m, qbool team_mode, const qwl_matchrep_t *M, float e)
{
	qwl_rect_t r = Rect(x0, y + WP(10) * (1 - e), w, MrTableH(m, team_mode));
	float old = PushAlpha(e);
	UI_NineSlice(r, WP(12), "rr-surface-2", 1.0f);   // as dark as the player plates
	UI_NineSlice(r, WP(12), "rim-border", 0.7f);
	y = MrTable(r.x, r.y, r.w, m, team_mode, M);
	PopAlpha(old);
	return y;
}

// ---------------------------------------------------------------------------
// the card

// One of the map's best by QWL rating, on a plate of their own: their
// portrait, the place (in its colour) over their name (the first, a team
// game's MVP of the map: MAP MVP; a duel has none), then their figures in a
// strip divided by hairlines.
static void Draw_MrTopRow(qwl_rect_t r, const qwl_mr_player_t *p, int place, qbool mvp)
{
	const char *l[7] = { "QWLR", "FRAGS", "K/D", "EFF", "DMG", "LG", "RL KILLS" };
	const char *v[7];
	int hit = MrNameHit(p->username), n = 7, k;
	qbool hot = hit >= 0 && UI_Hover() == hit;
	color_t pc = RankColor(place, COL_FG_2), vc;
	qwl_text_t kick = TLabel(WP(8), pc), name = THead(WP(19), hot ? COL_ACCENT_HOT : COL_WHITE);
	qwl_text_t val = TS(F_DISPLAY, WP(17), 0.02f, COL_WHITE), lab = TLabel(WP(7), COL_FG_FAINT);
	float x, cy = r.y + r.h / 2, av = r.h - WP(20), rx = r.x + r.w - WP(16) - n * MR_TOP_COL;
	kick.track = 0.3f; lab.track = 0.2f;
	v[0] = MrFmt(p, MC_QWLR);
	v[1] = MrFmt(p, MC_F);
	v[2] = va("%.2f", KdRatio(p->frags, p->deaths));
	v[3] = MrFmt(p, MC_EFF);
	v[4] = MrFmt(p, MC_GVN);
	v[5] = MrFmt(p, MC_LG);
	v[6] = MrFmt(p, MC_RLK);

	UI_NineSlice(r, WP(10), "rr-surface-2", 1.0f);
	UI_NineSlice(r, WP(10), hot ? "rim-accent" : "rim-border", hot ? 0.7f : 0.9f);
	UI_Avatar(Rect(r.x + WP(16), cy - av / 2, av, av), p->avatar[0] ? p->avatar : NULL, 1.0f);
	x = r.x + WP(16) + av + WP(14);
	UI_TextAt(x, cy - WP(15), kick, mvp ? "MAP MVP" : place == 1 ? "1ST" : place == 2 ? "2ND" : "3RD");
	UI_TextFit(x, cy - WP(1), name, min(WP(220), rx - WP(20) - x), QwPlain(MrWho(p)));
	// the strip, right-aligned: each figure over its label in a column of MR_TOP_COL, hairlines between
	for (k = 0; k < n; k++, rx += MR_TOP_COL) {
		if (k) UI_Fill(Rect(rx, cy - WP(14), 1, WP(28)), COL_RULE_FAINT);
		vc = k == 0 && p->rating >= 0 ? UI_QwlrColor(p->rating) : COL_WHITE;
		val.color = vc;
		if (k == 0) {   // the rating: QWLR's emblem before it, the two centred
			float iw = UI_QwlrIconW(val), qx = rx + (MR_TOP_COL - iw - UI_TextWidth(val, v[k])) / 2;
			qx += UI_QwlrIcon(qx, cy - WP(16) + UI_CapHeight(val) / 2, val, p->rating);
			UI_TextAt(qx, cy - WP(16), val, v[k]);
		}
		else UI_TextBox(Rect(rx, cy - WP(16), MR_TOP_COL, 0), val, HA_CENTER, VA_TOP, v[k]);
		UI_TextBox(Rect(rx, cy + WP(6), MR_TOP_COL, 0), lab, HA_CENTER, VA_TOP, l[k]);
	}
	if (hit >= 0) UI_Region(hit, r);
}

// The map's best three by their QWL rating for it (the rated: none rated,
// none shown); *n how many.
static void MrTopThree(const qwl_mr_map_t *m, const qwl_mr_player_t **top, int *n)
{
	int k, j;
	*n = 0;
	for (k = 0; k < m->player_count; k++) {   // insertion, kept to three
		const qwl_mr_player_t *p = &m->players[k];
		if (p->rating < 0) continue;
		if (*n < 3) j = (*n)++;
		else if (p->rating > top[2]->rating) j = 2;
		else continue;
		for (; j > 0 && top[j - 1]->rating < p->rating; j--) top[j] = top[j - 1];
		top[j] = p;
	}
}

// A map's card's height: its name and top three, or its shot's, the taller.
static float MrCardH(const qwl_matchrep_t *M, const qwl_mr_map_t *m)
{
	const qwl_mr_player_t *top[3];
	int n;
	float named, shot;
	MrTopThree(m, top, &n);
	named = MR_CARD_H + n * (MR_TOP_H + MR_TOP_GAP) + WP(2);
	shot = MrShotH(M, m, MR_SHOT_W) + WP(16);
	return max(named, shot);
}

float MrMapH(const qwl_matchrep_t *M, int mi)
{
	return MR_TITLE_H + MrCardH(M, &M->maps[mi]) + MrTableH(&M->maps[mi], M->team_mode);
}

// The score between the sides' names, right-aligned at rx on cy: the frags in
// a dark box, the winner's green.
static void Draw_MrMapScore(float rx, float cy, const qwl_matchrep_t *M, const qwl_mr_map_t *m)
{
	qwl_score_look_t sl = { TS(F_DISPLAY, WP(24), 0.02f, COL_WHITE), TS(F_DISPLAY, WP(16), 0, COL_FG_DIM), ":", WP(14), 0 };
	qwl_text_t nt = TBody(WP(12.5f), COL_FG_2);
	const char *n1 = MrSideLabel(M, 1), *n2 = MrSideLabel(M, 2);
	float nw1 = QwTextWidth(nt, n1), nw2 = QwTextWidth(nt, n2);   // (the sides: QW text)
	float w1 = UI_TextWidth(sl.fig, va("%d", m->t1)), w2 = UI_TextWidth(sl.fig, va("%d", m->t2));
	float bw = w1 + w2 + WP(46), bx = rx - nw2 - WP(14) - bw;
	qwl_rect_t box = Rect(bx, cy - WP(20), bw, WP(40));
	float left = bx - WP(14) - nw1;
	Draw_QwText(rx - nw2, cy - UI_CapHeight(nt) / 2, nt, nw2, n2);
	UI_NineSlice(box, WP(8), "rr-ink", 0.8f);
	UI_NineSlice(box, WP(8), "rim-strong", 1.0f);
	Draw_SeriesScore(box, m->t1, m->t2, m->winner_team == 1 ? COL_WIN : COL_FG_2, m->winner_team == 2 ? COL_WIN : COL_FG_2, &sl);
	Draw_QwText(left, cy - UI_CapHeight(nt) / 2, nt, nw1, n1);
}

// A map: its title (the profile's section titles': GAME n OF m), its replay
// right-aligned on the title's row, then one box — its card over its table.
// The card: the shot with its board on it; the map's name large (faint
// behind it all too), the score along the top, its top three under them.
float Draw_MrMap(float x0, float y, float w, const qwl_matchrep_t *M, int mi, float e)
{
	const qwl_mr_map_t *m = &M->maps[mi];
	const qwl_mr_player_t *top[3];
	qwl_rect_t r = Rect(x0, y + MR_TITLE_H + WP(14) * (1 - e), w, MrCardH(M, m)), art;
	float old = PushAlpha(e), x, rx;
	int n, k;

	MrHeading(x0, y, w, va("GAME %d OF %d", mi + 1, M->map_count + M->unplayed_count), NULL);
	if (m->has_demo) UI_Button(HIT_MRWATCH0 + mi, Rect(x0 + w - MR_WATCH_W, y, MR_WATCH_W, MR_TITLE_H - WP(10)), BTN_PRIMARY, "WATCH REPLAY", 0);
	art = Rect(r.x + WP(8), r.y + WP(8), MR_SHOT_W, r.h - WP(16));
	x = art.x + art.w + WP(30);
	rx = r.x + r.w - WP(24);

	{   // the box, the card and its table
		qwl_rect_t box = Rect(r.x, r.y, r.w, r.h + MrTableH(m, M->team_mode));
		UI_NineSlice(box, WP(12), "rr-surface-grad", 1.0f);
		UI_ClipBegin(Rect(box.x, r.y + r.h, box.w, box.h - r.h));   // the table darker, as the player plates over it
		UI_NineSlice(box, WP(12), "rr-surface-2", 1.0f);
		UI_ClipEnd();
		UI_NineSlice(box, WP(12), "rim-border", 0.8f);
	}
	UI_ClipBegin(RInset(r, 1));
	UI_PicTint(Rect(r.x + r.w * 0.55f, r.y - r.h * 0.6f, r.w * 0.6f, r.h * 2.2f), "glow-white", MrLight(M, m->winner_team, 255), 0.10f);
	UI_TextBox(Rect(r.x, r.y + r.h - WP(96), r.w - WP(10), 0), THead(WP(110), COL_RULE_FAINT), HA_RIGHT, VA_TOP, m->map);
	UI_ClipEnd();
	UI_Fill(Rect(r.x + 1, r.y + r.h - 1, r.w - 2, 1), COL_RULE);   // the card from its table
	Draw_MrShot(art, M, m, false);   // (the card names the map)

	UI_TextAt(x, r.y + WP(28), THead(WP(34), COL_WHITE), m->map);
	Draw_MrMapScore(rx, r.y + WP(46), M, m);
	MrTopThree(m, top, &n);
	for (k = 0; k < n; k++) {   // the first the map's MVP only in a team game, and only if it's them
		qbool mvp = !k && M->team_mode && (!m->mvp[0] || !strcasecmp(MrWho(top[k]), m->mvp));
		Draw_MrTopRow(Rect(x, r.y + WP(74) + k * (MR_TOP_H + MR_TOP_GAP), rx - x, MR_TOP_H), top[k], k + 1, mvp);
	}

	y = MrTable(r.x, r.y + r.h, r.w, m, M->team_mode, M);
	PopAlpha(old);
	return y;
}

float MrUnplayedH(void)
{
	return MR_TITLE_H + MR_SKIP_H;
}

// A map the vote drew that the series never needed (k: its place among
// them): its title (GAME n OF m, NOT PLAYED beside), then a card as a played
// map's, quieter — its shot, its name, why it wasn't played; no score, no table.
float Draw_MrUnplayed(float x0, float y, float w, const qwl_matchrep_t *M, int k, float e)
{
	const char *map = M->unplayed[k];
	qwl_rect_t r = Rect(x0, y + MR_TITLE_H + WP(14) * (1 - e), w, MR_SKIP_H), art;
	qwl_text_t why = TLabel(WP(11), COL_FG_DIM);
	float old = PushAlpha(e), x;

	MrHeading(x0, y, w, va("GAME %d OF %d", M->map_count + k + 1, M->map_count + M->unplayed_count), "NOT PLAYED");
	art = Rect(r.x + WP(8), r.y + WP(8), MR_SHOT_W, r.h - WP(16));
	x = art.x + art.w + WP(30);
	UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
	UI_NineSlice(r, WP(12), "rim-border", 0.8f);
	UI_ClipBegin(RInset(r, 1));
	UI_TextBox(Rect(r.x, r.y + r.h - WP(96), r.w - WP(10), 0), THead(WP(110), COL_RULE_FAINT), HA_RIGHT, VA_TOP, map);
	UI_ClipEnd();
	Draw_MapShot(art, map, NULL);
	UI_TextAt(x, r.y + WP(28), THead(WP(34), COL_FG_2), map);
	why.track = 0.3f;
	UI_TextAt(x, r.y + WP(28) + WP(34) + WP(14), why, va("THE SERIES WAS DECIDED %d-%d BEFORE IT", max(M->score[0], M->score[1]), min(M->score[0], M->score[1])));
	PopAlpha(old);
	return r.y + r.h;
}

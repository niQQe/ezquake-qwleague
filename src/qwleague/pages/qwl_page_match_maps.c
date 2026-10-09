/*
QWLeague screen — MATCH REPORT: the maps — each one's head and MVP over its scoreboard (qwl_page_match.h).
*/

#include "qwl_page_match.h"

enum { MC_QWLR, MC_EFF, MC_F, MC_D, MC_S, MC_TK, MC_GVN, MC_TKN, MC_EW, MC_YA, MC_RA, MC_MH,
       MC_SG, MC_LG, MC_RLT, MC_RLK, MC_RLD, MC_Q, MC_P, MC_R, MC_COLS };
typedef struct { const char *label; unsigned color; int group; qbool star; } qwl_mr_col_t;
static const qwl_mr_col_t mr_cols[MC_COLS] = {
	{ "QWLR", 0xff5a3c, 0, false },
	{ "EFF", 0, 1, true }, { "F", 0, 1, true }, { "D", 0, 1, false }, { "S", 0, 1, false }, { "TK", 0, 1, false },
	{ "GVN", 0, 2, true }, { "TKN", 0, 2, false }, { "EW", 0, 2, true },
	{ "YA", 0xf5c542, 3, true }, { "RA", 0xff4d4d, 3, true }, { "MH", 0x6aa8ff, 3, true },
	{ "SG", 0, 4, true }, { "LG", 0, 4, true }, { "RL-T", 0x37d6e6, 4, true }, { "RL-K", 0xe879f9, 4, true }, { "RL-D", 0xa78bfa, 4, false },
	{ "Q", 0x4aa3ff, 5, true }, { "P", 0xff2e43, 5, true }, { "R", 0xe6b44d, 5, true },
};
static const char *mr_groups[6] = { "RATING", "COMBAT", "DAMAGE", "ARMOR & HEALTH", "WEAPONS", "POWERUPS" };

static float MrStat(const qwl_mr_player_t *p, int c)
{
	switch (c) {
		case MC_QWLR: return p->rating;
		case MC_EFF:  return p->frags + p->deaths > 0 ? 100.0f * p->frags / (p->frags + p->deaths) : 0;
		case MC_F:    return (float)p->frags;
		case MC_D:    return (float)p->deaths;
		case MC_S:    return (float)p->suicides;
		case MC_TK:   return (float)p->tk;
		case MC_GVN:  return (float)p->given;
		case MC_TKN:  return (float)p->taken;
		case MC_EW:   return (float)p->ew;
		case MC_YA:   return (float)p->ya;
		case MC_RA:   return (float)p->ra;
		case MC_MH:   return (float)p->mh;
		case MC_SG:   return p->sg_a ? 100.0f * p->sg_h / p->sg_a : 0;
		case MC_LG:   return p->lg_a ? 100.0f * p->lg_h / p->lg_a : 0;
		case MC_RLT:  return (float)p->rl_t;
		case MC_RLK:  return (float)p->rl_k;
		case MC_RLD:  return (float)p->rl_d;
		case MC_Q:    return (float)p->quad;
		case MC_P:    return (float)p->pent;
		default:      return (float)p->ring;
	}
}

static const char *MrFmt(const qwl_mr_player_t *p, int c)
{
	float v = MrStat(p, c);
	switch (c) {
		case MC_EFF: return va("%.1f%%", v);
		case MC_GVN: case MC_TKN: case MC_EW: return v >= 1000 ? va("%.1fk", v / 1000) : va("%d", (int)v);
		case MC_SG: return p->sg_a ? va("%d%%", (int)(v + 0.5f)) : "-";
		case MC_LG: return p->lg_a ? va("%d%%", (int)(v + 0.5f)) : "-";
		default: return va("%d", (int)v);
	}
}

// Sums a team's line (rating: their mean).
static void MrTeamLine(const qwl_mr_map_t *m, int team, qwl_mr_player_t *o)
{
	int i, n = 0, rn = 0;
	float rs = 0;
	memset(o, 0, sizeof(*o));
	o->team = team;
	for (i = 0; i < m->player_count; i++) {
		const qwl_mr_player_t *p = &m->players[i];
		if (p->team != team) continue;
		n++;
		o->frags += p->frags; o->deaths += p->deaths; o->suicides += p->suicides; o->tk += p->tk;
		o->given += p->given; o->taken += p->taken; o->ew += p->ew;
		o->ya += p->ya; o->ra += p->ra; o->mh += p->mh;
		o->sg_h += p->sg_h; o->sg_a += p->sg_a; o->lg_h += p->lg_h; o->lg_a += p->lg_a;
		o->rl_t += p->rl_t; o->rl_k += p->rl_k; o->rl_d += p->rl_d;
		o->quad += p->quad; o->pent += p->pent; o->ring += p->ring;
		if (p->rating >= 0) { rs += p->rating; rn++; }
	}
	o->rating = rn ? rs / rn : -1;
}

float Draw_MrTable(float x0, float y0, float w, const qwl_mr_map_t *m, qbool team_mode, const qwl_matchrep_t *M, float e)
{
	int order[QWL_MR_PLAYERS], n = m->player_count, i, j, c, rows = n + (team_mode ? 2 : 0), row = 0;
	float name_w = WP(200), cw = (w - name_w - WP(16)) / MC_COLS, rh = WP(36), head = WP(52), y, best[MC_COLS];
	qbool any_rating = false, tie_all[MC_COLS];
	qwl_rect_t r = Rect(x0, y0, w, head + rows * rh + WP(6));
	float old = PushAlpha(e);

	for (i = 0; i < n; i++) { order[i] = i; any_rating |= m->players[i].rating >= 0; }
	for (i = 1; i < n; i++) for (j = i; j > 0; j--) {           // frags, then fewer deaths
		const qwl_mr_player_t *a = &m->players[order[j - 1]], *b = &m->players[order[j]];
		if (b->frags > a->frags || (b->frags == a->frags && b->deaths < a->deaths)) { int t = order[j]; order[j] = order[j - 1]; order[j - 1] = t; }
	}
	// leaders: the best figure of each column that counts in a player's favour
	for (c = 0; c < MC_COLS; c++) {
		float lo = 1e9f;
		best[c] = -1e9f;
		for (i = 0; i < n; i++) { float v = MrStat(&m->players[i], c); best[c] = max(best[c], v); lo = min(lo, v); }
		tie_all[c] = lo == best[c] || best[c] <= 0;
	}

	r = ROffset(r, 0, WP(10) * (1 - e));
	UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
	UI_NineSlice(r, WP(12), "rim-border", 0.7f);

	// group headers over their columns, with dividers
	{
		qwl_text_t g = TLabel(WP(7.5f), COL_FG_DIM), h = TLabel(WP(8), COL_FG_DIM);
		int g0 = 0;
		g.track = 0.3f; h.track = 0.12f;
		UI_TextAt(r.x + WP(18), r.y + WP(30), h, team_mode ? "TEAM / PLAYER" : "PLAYER");
		for (c = 0; c <= MC_COLS; c++) {
			if (c == MC_COLS || mr_cols[c].group != mr_cols[g0].group) {
				float gx = r.x + name_w + g0 * cw, gw = (c - g0) * cw;
				UI_TextBox(Rect(gx, r.y + WP(10), gw, 0), g, HA_CENTER, VA_TOP, mr_groups[mr_cols[g0].group]);
				UI_Fill(Rect(gx, r.y + WP(8), 1, r.h - WP(16)), COL_RULE_FAINT);
				g0 = c;
			}
		}
		for (c = 0; c < MC_COLS; c++) {
			h.color = mr_cols[c].color ? QWL_RGB(mr_cols[c].color, 255) : COL_FG_DIM;
			if (c == MC_QWLR && !any_rating) h.color = COL_FG_FAINT;
			UI_TextBox(Rect(r.x + name_w + c * cw, r.y + WP(30), cw, 0), h, HA_CENTER, VA_TOP, mr_cols[c].label);
		}
		UI_Fill(Rect(r.x, r.y + head - 1, r.w, 1), COL_RULE);
	}

	y = r.y + head;
	for (j = 0; j < (team_mode ? 2 : 1); j++) {
		if (team_mode) {
			qwl_mr_player_t tl;
			int t = j + 1;
			MrTeamLine(m, t, &tl);
			{
				qwl_rect_t rr = Rect(r.x + 1, y, r.w - 2, rh);
				float re = HeaderIn(8 + row, 0.03f, 0.5f), o2 = PushAlpha(re);
				UI_Fill(rr, QWL_RGB(mr_team_chip[t], 70));
				UI_Fill(Rect(rr.x, rr.y, WP(3), rr.h), QWL_RGB(mr_team_glow[t], 255));
				UI_Fill(Rect(r.x + WP(18), y + rh / 2 - WP(5), WP(10), WP(10)), QWL_RGB(mr_team_glow[t], 255));
				UI_TextAt(r.x + WP(36), y + rh / 2 - UI_CapHeight(THead(WP(13), 0)) / 2, THead(WP(13), COL_WHITE), MrTeamLabel(M, t));
				for (c = 0; c < MC_COLS; c++) {
					qwl_rect_t cell = Rect(r.x + name_w + c * cw, y, cw, rh);
					qwl_text_t vt = TS(F_DISPLAY, WP(12), 0.02f, COL_FG);
					if (c == MC_QWLR) { if (tl.rating >= 0) UI_TextBox(cell, TS(F_DISPLAY, WP(12), 0.02f, QwlrColor(tl.rating)), HA_CENTER, VA_MIDDLE, va("%.2f", tl.rating)); continue; }
					UI_TextBox(cell, vt, HA_CENTER, VA_MIDDLE, MrFmt(&tl, c));
				}
				PopAlpha(o2);
			}
			y += rh;
			row++;
		}
		for (i = 0; i < n; i++) {
			const qwl_mr_player_t *p = &m->players[order[i]];
			qwl_rect_t rr;
			float re, o2;
			if (team_mode && p->team != j + 1) continue;
			rr = Rect(r.x + 1, y, r.w - 2, rh);
			re = HeaderIn(8 + row, 0.03f, 0.5f); o2 = PushAlpha(re);
			{
				int rid = HIT_MRROW0 + (mr_row_n++ % 64);
				if (UI_Hover() == rid) UI_Fill(rr, COL_RULE_FAINT);
				UI_Region(rid, rr);
			}
			UI_Fill(Rect(r.x + WP(14), y, r.w - WP(28), 1), COL_RULE_FAINT);
			if (MrIsMe(p)) UI_Fill(Rect(rr.x, rr.y, WP(3), rr.h), COL_ACCENT);
			Draw_MrName(r.x + (team_mode ? WP(36) : WP(18)), y + rh / 2 - UI_CapHeight(TBody(WP(13), 0)) / 2,
			            TBody(WP(13), MrIsMe(p) ? COL_ACCENT : COL_WHITE), p->username[0] ? p->username : p->name, p->username, name_w - WP(44), false);
			for (c = 0; c < MC_COLS; c++) {
				qwl_rect_t cell = Rect(r.x + name_w + c * cw, y, cw, rh);
				float v = MrStat(p, c);
				qbool lead = mr_cols[c].star && !tie_all[c] && v == best[c] && n > 1;
				float cxm = cell.x + cell.w / 2;
				if (c == MC_QWLR) {
					if (p->rating >= 0) {
						qwl_rect_t chip = Rect(cxm - WP(24), y + rh / 2 - WP(11), WP(48), WP(22));
						UI_QwlrChip(chip, p->rating, WP(11.5f));
						if (any_rating && p->rating == best[MC_QWLR] && n > 1) UI_PicTint(Rect(chip.x + chip.w + WP(3), y + rh / 2 - WP(5), WP(10), WP(10)), "icon-star", COL_GOLD, 1.0f);
					}
					else UI_TextBox(cell, TS(F_BODY, WP(12), 0, COL_FG_FAINT), HA_CENTER, VA_MIDDLE, "-");
					continue;
				}
				if (c == MC_F) {
					qwl_rect_t chip = Rect(cxm - WP(15), y + rh / 2 - WP(11), WP(30), WP(22));
					UI_NineSliceTint(chip, WP(3), "rr-white", QWL_RGB(mr_team_chip[bound(0, p->team, 2)], 255), 1.0f);
					UI_TextBox(chip, TS(F_DISPLAY, WP(12.5f), 0.02f, COL_WHITE), HA_CENTER, VA_MIDDLE, va("%d", p->frags));
					if (lead) UI_PicTint(Rect(chip.x + chip.w + WP(3), y + rh / 2 - WP(5), WP(10), WP(10)), "icon-star", COL_GOLD, 1.0f);
					continue;
				}
				{
					color_t col = lead ? (mr_cols[c].color ? QWL_RGB(mr_cols[c].color, 255) : COL_ACCENT_HOT)
					            : mr_cols[c].color && v > 0 ? QWL_RGB(mr_cols[c].color, 200) : v > 0 ? COL_FG_2 : COL_FG_FAINT;
					qwl_text_t vt = TS(F_BODY, WP(12), 0, col);
					const char *s = MrFmt(p, c);
					float tw = UI_TextWidth(vt, s);
					UI_TextAt(cxm - tw / 2, y + rh / 2 - UI_CapHeight(vt) / 2, vt, s);
					if (lead) UI_PicTint(Rect(cxm + tw / 2 + WP(3), y + rh / 2 - WP(5), WP(10), WP(10)), "icon-star", COL_GOLD, 1.0f);
				}
			}
			PopAlpha(o2);
			y += rh;
			row++;
		}
	}
	PopAlpha(old);
	return r.y + r.h;
}

// A map's card: its art with the frags on it, the name large, the score, MVP,
// and the demo — watched here, or on the hub.
// The map's MVP among its players (a team game names one; a duel's winner is it).
static const qwl_mr_player_t *MrMapMvp(const qwl_matchrep_t *M, const qwl_mr_map_t *m)
{
	int k;
	if (!M->team_mode || !m->mvp[0]) return NULL;
	for (k = 0; k < m->player_count; k++) {
		const qwl_mr_player_t *p = &m->players[k];
		if (!strcasecmp(p->username[0] ? p->username : p->name, m->mvp)) return p;
	}
	return NULL;
}

#define MR_MAP_H     WP(156)   // a map's head
#define MR_MVP_H     WP(76)    // the MVP plate inside it, when there is one
#define MR_MVP_GAP   WP(10)

// A map's head, with its MVP plate when there is one.
float MrMapHeadH(const qwl_matchrep_t *M, const qwl_mr_map_t *m)
{
	return MR_MAP_H + (MrMapMvp(M, m) ? MR_MVP_H + MR_MVP_GAP : 0);
}

// The map's MVP, after the web's: one plate, their portrait, MAP MVP in the
// award's gold over their name, then the figures in a strip divided by hairlines.
static void Draw_MrMapMvp(qwl_rect_t r, const qwl_mr_player_t *p)
{
	const char *who = p->username[0] ? p->username : p->name;
	int slot = p->username[0] ? MrName(p->username) : -1, n = 0, k;
	qbool hot = slot >= 0 && UI_Hover() == HIT_MRNAME0 + slot;
	qwl_text_t kick = TLabel(WP(8), COL_GOLD), name = THead(WP(19), hot ? COL_ACCENT_HOT : COL_WHITE);
	qwl_text_t val = TS(F_DISPLAY, WP(17), 0.02f, COL_WHITE), lab = TLabel(WP(7), COL_FG_FAINT);
	const char *v[7], *l[7];
	color_t vc[7];
	float x, cy = r.y + r.h / 2, av = WP(48);
	kick.track = 0.3f; lab.track = 0.2f;
	if (p->rating >= 0) { v[n] = va("%.2f", p->rating); l[n] = "QWLR"; vc[n++] = UI_QwlrColor(p->rating); }
	v[n] = va("%d", p->frags); l[n] = "FRAGS"; vc[n++] = COL_WHITE;
	v[n] = p->deaths ? va("%.2f", (float)p->frags / p->deaths) : va("%d", p->frags); l[n] = "K/D"; vc[n++] = COL_WHITE;
	v[n] = va("%d%%", p->frags + p->deaths ? (int)(100.0f * p->frags / (p->frags + p->deaths) + 0.5f) : 0); l[n] = "EFF"; vc[n++] = COL_WHITE;
	v[n] = FmtK(p->given); l[n] = "DMG"; vc[n++] = COL_WHITE;
	v[n] = va("%d%%", p->lg_a ? (int)(100.0f * p->lg_h / p->lg_a + 0.5f) : 0); l[n] = "LG"; vc[n++] = COL_WHITE;
	v[n] = va("%d", p->rl_k); l[n] = "RL KILLS"; vc[n++] = COL_WHITE;

	UI_NineSlice(r, WP(10), "rr-surface-2", 1.0f);
	UI_NineSlice(r, WP(10), hot ? "rim-accent" : "rim-border", hot ? 0.7f : 0.9f);
	UI_Portrait(Rect(r.x + WP(16), cy - av / 2, av, av), p->avatar[0] ? p->avatar : NULL, NULL, COL_GOLD, 0);
	x = r.x + WP(16) + av + WP(14);
	UI_TextAt(x, cy - WP(17), kick, "MAP MVP");
	UI_TextFit(x, cy - WP(3), name, WP(220), who);
	// the strip, right-aligned: each figure over its label, hairlines between
	{
		float colw[7], total = 0, rx;
		for (k = 0; k < n; k++) { colw[k] = max(UI_TextWidth(val, v[k]), UI_TextWidth(lab, l[k])) + WP(28); total += colw[k]; }
		rx = r.x + r.w - WP(16) - total + WP(14);
		for (k = 0; k < n; k++) {
			float cx = rx + colw[k] / 2 - WP(14);
			if (k) UI_Fill(Rect(rx - WP(14), cy - WP(14), 1, WP(28)), COL_RULE_FAINT);
			val.color = vc[k];
			UI_TextBox(Rect(cx - colw[k] / 2, cy - WP(16), colw[k], 0), val, HA_CENTER, VA_TOP, v[k]);
			UI_TextBox(Rect(cx - colw[k] / 2, cy + WP(6), colw[k], 0), lab, HA_CENTER, VA_TOP, l[k]);
			rx += colw[k];
		}
	}
	if (slot >= 0) UI_Region(HIT_MRNAME0 + slot, r);
}

float Draw_MrMap(float x0, float y0, float w, const qwl_matchrep_t *M, int mi, float e)
{
	const qwl_mr_map_t *m = &M->maps[mi];
	const qwl_mr_player_t *mvp = MrMapMvp(M, m);
	float extra = mvp ? MR_MVP_H + MR_MVP_GAP : 0;
	qwl_rect_t r = Rect(x0, y0, w, MR_MAP_H + extra), art;
	float old = PushAlpha(e), ah;
	int i;
	const char *pic = va("clipround/%s", m->map);

	// the divider: GAME 1 OF 2 - AEROWALK
	{
		qwl_text_t dt = TLabel(WP(8.5f), COL_FG_2);
		const char *s = va("GAME %d OF %d  -  %s", mi + 1, M->map_count, UI_Upper(m->map));
		float tw = UI_TextWidth(dt, s) + WP(28), cx = x0 + w / 2;
		dt.track = 0.3f;
		tw = UI_TextWidth(dt, s) + WP(28);
		UI_Fill(Rect(x0 + WP(40), y0 + WP(11), w / 2 - tw / 2 - WP(52), 1), COL_RULE);
		UI_Fill(Rect(cx + tw / 2 + WP(12), y0 + WP(11), w / 2 - tw / 2 - WP(52), 1), COL_RULE);
		UI_NineSlice(Rect(cx - tw / 2, y0, tw, WP(22)), WP(11), "rr-surface", 1.0f);
		UI_NineSlice(Rect(cx - tw / 2, y0, tw, WP(22)), WP(11), "rim-accent", 0.45f);
		UI_TextBox(Rect(cx - tw / 2, y0, tw, WP(22)), dt, HA_CENTER, VA_MIDDLE, s);
	}
	r.y += WP(40);
	r = ROffset(r, 0, WP(14) * (1 - e));
	ah = MR_MAP_H - WP(16);   // the screen keeps its size; the MVP plate takes the extra height beside it
	art = Rect(r.x + WP(8), r.y + WP(8), ah * 16 / 9, ah);

	UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
	// the map's name, huge and faint, behind everything on the right
	UI_ClipBegin(RInset(r, 1));
	UI_PicTint(Rect(r.x + r.w * 0.55f, r.y - r.h * 0.6f, r.w * 0.6f, r.h * 2.2f), "glow-white", QWL_RGB(mr_team_glow[m->winner_team > 0 ? m->winner_team : 0], 255), 0.10f);
	UI_TextBox(Rect(r.x, r.y + r.h - WP(96), r.w - WP(10), 0), THead(WP(110), COL_RULE_FAINT), HA_RIGHT, VA_TOP, m->map);
	UI_ClipEnd();
	UI_NineSlice(r, WP(12), "rim-border", 0.8f);
	UI_Pic(art, UI_PicExists(pic) ? pic : "clipround/_none", 1.0f);
	UI_NineSlice(art, WP(8), "rim-strong", 0.8f);

	// frags on the art, per side
	{
		float y = art.y + art.h - WP(14) - 2 * WP(22);
		for (i = 1; i <= 2; i++) {
			int f = i == 1 ? m->t1 : m->t2, k;
			const char *who = MrTeamLabel(M, i);
			if (!M->team_mode) for (k = 0; k < m->player_count; k++) if (m->players[k].team == i) who = m->players[k].username[0] ? m->players[k].username : m->players[k].name;
			UI_NineSliceTint(Rect(art.x + WP(12), y, WP(28), WP(18)), WP(3), "rr-white", QWL_RGB(mr_team_chip[i], 255), 1.0f);
			UI_TextBox(Rect(art.x + WP(12), y, WP(28), WP(18)), TS(F_DISPLAY, WP(11), 0.02f, COL_WHITE), HA_CENTER, VA_MIDDLE, va("%d", f));
			UI_TextFit(art.x + WP(46), y + WP(9) - UI_CapHeight(TBody(WP(11.5f), 0)) / 2, TBody(WP(11.5f), COL_WHITE), art.w - WP(56), who);
			y += WP(22);
		}
	}

	{
		float x = art.x + art.w + WP(30), rx = r.x + r.w - WP(24);
		qwl_text_t sub = TLabel(WP(8.5f), COL_FG_DIM);
		sub.track = 0.3f;
		UI_TextAt(x, r.y + WP(28), THead(WP(34), COL_WHITE), m->map);
		if (mvp) Draw_MrMapMvp(Rect(x, r.y + WP(74), r.x + r.w - x - WP(24), MR_MVP_H), mvp);
		UI_Fill(Rect(x, r.y + WP(76) + extra, r.x + r.w - x - WP(24), 1), COL_RULE);
		UI_TextAt(x, r.y + WP(96) + extra, sub, va("GAME %d  -  %s", mi + 1, FmtClock(m->duration)));
		// the score between the two sides' names
		{
			qwl_text_t st = TS(F_DISPLAY, WP(24), 0.02f, COL_WHITE), nt = TBody(WP(12.5f), COL_FG_2);
			const char *n1 = MrTeamLabel(M, 1), *n2 = MrTeamLabel(M, 2);
			char s1[8], s2[8];
			float cw2, cy = r.y + WP(46), bx;
			int k;
			if (!M->team_mode) for (k = 0; k < m->player_count; k++) {
				if (m->players[k].team == 1) n1 = m->players[k].username[0] ? m->players[k].username : m->players[k].name;
				if (m->players[k].team == 2) n2 = m->players[k].username[0] ? m->players[k].username : m->players[k].name;
			}
			snprintf(s1, sizeof(s1), "%d", m->t1); snprintf(s2, sizeof(s2), "%d", m->t2);
			cw2 = UI_TextWidth(st, s1) + UI_TextWidth(st, s2) + WP(46);
			bx = rx - UI_TextWidth(nt, n2) - WP(14) - cw2;
			UI_TextAt(rx - UI_TextWidth(nt, n2), cy - UI_CapHeight(nt) / 2, nt, n2);
			UI_NineSlice(Rect(bx, cy - WP(20), cw2, WP(40)), WP(8), "rr-ink", 0.8f);
			UI_NineSlice(Rect(bx, cy - WP(20), cw2, WP(40)), WP(8), "rim-strong", 1.0f);
			st.color = m->winner_team == 1 ? COL_WIN : COL_FG_2;
			UI_TextAt(bx + WP(14), cy - UI_CapHeight(st) / 2, st, s1);
			UI_TextBox(Rect(bx, cy - WP(20), cw2, WP(40)), TS(F_DISPLAY, WP(16), 0, COL_FG_DIM), HA_CENTER, VA_MIDDLE, ":");
			st.color = m->winner_team == 2 ? COL_WIN : COL_FG_2;
			UI_TextAt(bx + cw2 - WP(14) - UI_TextWidth(st, s2), cy - UI_CapHeight(st) / 2, st, s2);
			UI_TextAt(bx - WP(14) - UI_TextWidth(nt, n1), cy - UI_CapHeight(nt) / 2, nt, n1);
		}
		// the demo
		{
			float bw = WP(150), bh = WP(32), by = r.y + r.h - WP(20) - bh, bx = rx - bw;
			if (m->hub_url[0]) {
				float hw = WP(70);
				qbool hot = UI_Hover() == HIT_MRHUB0 + mi;
				qwl_rect_t b = Rect(rx - hw, by, hw, bh);
				UI_NineSlice(b, WP(6), hot ? "rr-surface-hi" : "rr-ink", 0.85f);
				UI_NineSlice(b, WP(6), hot ? "rim-dim" : "rim-strong", 1.0f);
				UI_TextBox(b, TLabel(WP(9), hot ? COL_WHITE : COL_FG_2), HA_CENTER, VA_MIDDLE, "HUB");
				UI_Region(HIT_MRHUB0 + mi, b);
				strlcpy(mr_hub[mi], m->hub_url, sizeof(mr_hub[0]));
				bx -= hw + WP(8);
			}
			if (m->has_demo && mi < QWL_MR_MAPS) {
				qwl_clip_t *c = &mr_watch[mi];
				int k, pov = -1;
				memset(c, 0, sizeof(*c));
				c->id = 0;
				c->match_id = m->match_id;
				c->start_s = 0;
				c->end_s = m->duration > 0 ? m->duration : 600;
				c->has_demo = true;
				strlcpy(c->map, m->map, sizeof(c->map));
				strlcpy(c->mode, M->mode, sizeof(c->mode));
				snprintf(c->title, sizeof(c->title), "%s  -  game %d", m->map, mi + 1);
				// watch through your own eyes when you played, else the map's MVP's
				for (k = 0; k < m->player_count; k++) if (MrIsMe(&m->players[k])) pov = k;
				for (k = 0; pov < 0 && k < m->player_count; k++) if (m->mvp[0] && !strcasecmp(m->players[k].username, m->mvp)) pov = k;
				if (pov < 0) pov = 0;
				strlcpy(c->perspective, m->players[pov].name, sizeof(c->perspective));
				UI_Button(HIT_MRWATCH0 + mi, Rect(bx, by, bw, bh), BTN_PRIMARY, "WATCH REPLAY", 0);
			}
		}
	}
	PopAlpha(old);
	return r.y + r.h;
}

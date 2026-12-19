/*
QWLeague screen — MATCH REPORT: OVERALL — the whole game in figures. The
player of the match (a team game's: a duel's winner is its MVP) and the
runners-up; the two sides set against each other, a bar a figure
(Overwatch's team comparison: the bar split between them by their shares,
the side ahead lit); then every player's figures for the whole series in the
scoreboard's table (qwl_page_match.h).
*/

#include "qwl_page_match.h"

#define MT_ROW_H   WP(54)    // a figure's line in the comparison
#define MT_VAL_W   WP(96)    // ...its sides' figures, either end
#define MT_AWARD_H WP(296)   // the player of the match's plate
#define MT_MENTION WP(288)   // ...the runners-up beside it, this wide

// The comparison's figures: the table's columns (MrStat / MrFmt), named in full.
static const struct { const char *label; int col; } mt_rows[] = {
	{ "FRAGS", MC_F }, { "EFFICIENCY", MC_EFF }, { "DAMAGE GIVEN", MC_GVN }, { "ENEMY WEAPON DAMAGE", MC_EW },
	{ "LG ACCURACY", MC_LG }, { "SG ACCURACY", MC_SG }, { "ROCKET KILLS", MC_RLK }, { "RED ARMORS", MC_RA },
	{ "YELLOW ARMORS", MC_YA }, { "MEGA HEALTHS", MC_MH }, { "QUADS", MC_Q }, { "PENTS", MC_P },
};
#define MT_ROWS ((int)(sizeof(mt_rows) / sizeof(mt_rows[0])))

// ---------------------------------------------------------------------------
// the player of the match (the web's AwardPanel)

// The case for them: eight figures in two rows of four, each one they led
// the lobby in edged gold and starred; under them the star's key.
static void Mt_AwardFigures(qwl_rect_t r, const qwl_matchrep_t *M)
{
	struct { const char *l; const char *v; int lead; } f[8];
	int i;
	f[0].l = "FRAGS";        f[0].v = va("%d", M->potm[0].frags);  f[0].lead = M->potm[0].leads & QWL_LEAD_FRAGS;
	f[1].l = "DEATHS";       f[1].v = va("%d", M->potm[0].deaths); f[1].lead = 0;
	f[2].l = "K/D";          f[2].v = va("%.2f", KdRatio(M->potm[0].frags, M->potm[0].deaths)); f[2].lead = M->potm[0].leads & QWL_LEAD_KD;
	f[3].l = "EFFICIENCY";   f[3].v = va("%d%%", (int)(M->potm[0].eff * 100 + 0.5f)); f[3].lead = M->potm[0].leads & QWL_LEAD_EFF;
	f[4].l = "DAMAGE";       f[4].v = FmtK(M->potm[0].damage);    f[4].lead = M->potm[0].leads & QWL_LEAD_DMG;
	f[5].l = "LG ACCURACY";  f[5].v = va("%d%%", (int)(max(0, M->potm[0].lg) * 100 + 0.5f)); f[5].lead = M->potm[0].leads & QWL_LEAD_LG;
	f[6].l = "ROCKET KILLS"; f[6].v = va("%d", M->potm[0].rl_kills); f[6].lead = M->potm[0].leads & QWL_LEAD_RL;
	f[7].l = "RED ARMORS";   f[7].v = va("%d", M->potm[0].ra);    f[7].lead = M->potm[0].leads & QWL_LEAD_RA;
	for (i = 0; i < 8; i++) {
		qwl_rect_t t = RCell(r, 4, 2, WP(8), i);
		float te = MrIn(1 + i, 0.04f, 0.5f), o = PushAlpha(te);
		qwl_text_t l = TLabel(WP(7), f[i].lead ? COL_GOLD : COL_FG_FAINT), v = THead(WP(21), COL_WHITE);
		l.track = 0.2f;
		t = ROffset(t, 0, WP(6) * (1 - te));
		UI_NineSlice(t, WP(6), "rr-surface-2", 0.95f);
		if (f[i].lead) UI_NineSliceTint(t, WP(6), "rim-white", COL_GOLD, 0.55f);
		else UI_NineSlice(t, WP(6), "rim-border", 0.7f);
		UI_TextAt(t.x + WP(10), t.y + WP(11), l, f[i].l);
		if (f[i].lead) UI_PicTint(Rect(t.x + t.w - WP(19), t.y + WP(8), WP(10), WP(10)), "icon-star-fill", COL_GOLD, 1.0f);
		UI_TextAt(t.x + WP(10), t.y + WP(27), v, f[i].v);
		PopAlpha(o);
	}
	if (M->potm[0].leads) {
		qwl_text_t l = TLabel(WP(6.5f), COL_FG_FAINT);
		l.track = 0.22f;
		UI_PicTint(Rect(r.x, r.y + r.h + WP(4), WP(9), WP(9)), "icon-star-fill", COL_GOLD, 1.0f);
		UI_TextAt(r.x + WP(13), r.y + r.h + WP(6), l, "BEST IN THE LOBBY");
	}
}

// The runners-up (AwardMentions), a card each down r: their portrait, their
// place and name, their frags, efficiency and damage, their rating.
static void Mt_AwardMentions(qwl_rect_t r, const qwl_matchrep_t *M)
{
	float my = r.y + WP(22), ch = (r.h - WP(22) - (M->potm_count - 2) * WP(8)) / max(1, M->potm_count - 1);
	qwl_text_t k = TLabel(WP(7.5f), COL_FG_DIM);
	int i;
	k.track = 0.3f;
	ch = min(ch, WP(86));
	UI_TextAt(r.x, r.y, k, "HONOURABLE MENTIONS");
	for (i = 1; i < M->potm_count; i++) {
		qwl_rect_t c = Rect(r.x, my + (i - 1) * (ch + WP(8)), r.w, ch);
		float ce = MrIn(2 + i, 0.06f, 0.6f), o = PushAlpha(ce), cy = c.y + c.h / 2, nx;
		qwl_text_t rk = THead(WP(14), COL_ACCENT), nt = THead(WP(14), COL_WHITE), sub = TS(F_BODY, WP(10), 0, COL_FG_DIM);
		c = ROffset(c, WP(10) * (1 - ce), 0);
		UI_NineSlice(c, WP(10), "rr-surface-grad", 1.0f);
		UI_NineSlice(c, WP(10), "rim-border", 0.9f);
		UI_Portrait(Rect(c.x + WP(14), cy - WP(20), WP(40), WP(40)), M->potm[i].avatar, M->potm[i].frame);
		nx = c.x + WP(66);
		nx += UI_TextAt(nx, cy - WP(14), rk, va("#%d", i + 1)) + WP(7);
		Draw_MrName(nx, cy - WP(14), nt, M->potm[i].username[0] ? M->potm[i].username : M->potm[i].name, M->potm[i].username,
		            c.x + c.w - nx - WP(92));   // (the rating and its emblem at the right)
		UI_TextAt(c.x + WP(66), cy + WP(6), sub, va("%d frags  -  %d%%  -  %s dmg", M->potm[i].frags, (int)(M->potm[i].eff * 100 + 0.5f), FmtK(M->potm[i].damage)));
		if (M->potm[i].rating >= 0) {
			qwl_text_t v = TS(F_DISPLAY, WP(18), 0.02f, UI_QwlrColor(M->potm[i].rating));
			const char *s = va("%.2f", M->potm[i].rating);
			UI_TextBox(Rect(c.x, cy - UI_CapHeight(v) / 2, c.w - WP(16), 0), v, HA_RIGHT, VA_TOP, s);
			UI_QwlrIcon(c.x + c.w - WP(16) - UI_TextWidth(v, s) - UI_QwlrIconW(v), cy, v, M->potm[i].rating);   // its emblem before it
		}
		PopAlpha(o);
	}
}

// The player of the match: a warm plate edged gold, MVP written large and
// faint across it; their profile card, the award as a gold headline over
// their name, their rating and its tier on the right, the case for them
// under it all (Mt_AwardFigures); the runners-up beside it. Returns its foot.
static float Mt_Award(float x0, float y, float w, const qwl_matchrep_t *M)
{
	const float mw = M->potm_count > 1 ? MT_MENTION : 0, gap = mw ? WP(14) : 0;
	const char *who = M->potm[0].username[0] ? M->potm[0].username : M->potm[0].name;
	float e = MrIn(0, 0, 0.7f), old = PushAlpha(e), x, rx;
	qwl_rect_t r = Rect(x0, y + WP(12) * (1 - e), w - mw - gap, MT_AWARD_H), card;

	UI_NineSlice(r, WP(14), "rr-surface-grad", 1.0f);
	UI_ClipBegin(RInset(r, 1));
	UI_PicTint(Rect(r.x - r.w * 0.15f, r.y - r.h * 0.9f, r.w * 0.7f, r.h * 2.6f), "glow-white", COL_GOLD, 0.10f);
	UI_PicTint(Rect(r.x + r.w * 0.5f, r.y + r.h * 0.2f, r.w * 0.7f, r.h * 1.4f), "glow-white", COL_GOLD, 0.07f);
	UI_TextBox(Rect(r.x, r.y + r.h - WP(118), r.w - WP(6), 0), THead(WP(150), QWL_RGB(QWL_HEX_GOLD_WEB, 16)), HA_RIGHT, VA_TOP, "MVP");
	UI_ClipEnd();
	UI_NineSliceTint(r, WP(14), "rim-white", COL_GOLD, 0.55f);

	card = Rect(r.x + WP(32), r.y + (r.h - WP(214)) / 2, WP(160), WP(214));
	{
		qwl_card_t c = { who, M->potm[0].avatar, M->potm[0].cover, M->potm[0].frame, false };
		int hit = MrNameHit(M->potm[0].username);
		UI_ProfileCard(card, &c);
		if (hit >= 0) {
			if (UI_Hover() == hit) UI_NineSlice(card, WP(12), "rim-accent", 0.9f);
			UI_Region(hit, card);
		}
	}
	x = card.x + card.w + WP(28);
	rx = r.x + r.w - WP(32);
	{
		qwl_text_t h = THead(WP(14), COL_GOLD), n = TName(WP(54), COL_WHITE);
		h.track = 0.42f;
		UI_TextAt(x, r.y + WP(30), h, "PLAYER OF THE MATCH");
		Draw_MrName(x, r.y + WP(66), n, who, M->potm[0].username, rx - x - WP(205));   // (the rating and its emblem at the right)
	}
	if (M->potm[0].rating >= 0) {
		color_t qc = UI_QwlrColor(M->potm[0].rating);
		const char *qs = va("%.2f", M->potm[0].rating);
		qwl_text_t k = TLabel(WP(7), COL_FG_FAINT), v = TS(F_DISPLAY, WP(38), 0.02f, qc), t = TLabel(WP(8.5f), qc);
		k.track = 0.25f; t.track = 0.22f;
		UI_TextBox(Rect(x, r.y + WP(46), rx - x, 0), k, HA_RIGHT, VA_TOP, "QWL RATING");
		UI_TextBox(Rect(x, r.y + WP(62), rx - x, 0), v, HA_RIGHT, VA_TOP, qs);
		UI_QwlrIcon(rx - UI_TextWidth(v, qs) - UI_QwlrIconW(v), r.y + WP(62) + UI_CapHeight(v) / 2, v, M->potm[0].rating);   // its emblem
		UI_TextBox(Rect(x, r.y + WP(62) + UI_CapHeight(v) + WP(9), rx - x, 0), t, HA_RIGHT, VA_TOP, UI_QwlrTier(M->potm[0].rating));
	}
	Mt_AwardFigures(Rect(x, r.y + WP(146), rx - x, 2 * WP(56) + WP(8)), M);
	if (mw) Mt_AwardMentions(Rect(r.x + r.w + gap, r.y, mw, r.h), M);
	PopAlpha(old);
	return r.y + r.h;
}

// ---------------------------------------------------------------------------
// the sides compared

// A figure set side against side: the label over the middle, each side's
// figure at its end (the one ahead in its colour, bright), the bar between
// split by their shares — each side's colour from its own end, meeting flat,
// the one behind dimmed. Nothing on either: an even bare groove.
static void Mt_Row(qwl_rect_t r, const qwl_matchrep_t *M, const qwl_mr_player_t *side, int k, float e)
{
	int col = mt_rows[k].col;
	float a = MrStat(&side[1], col), b = MrStat(&side[2], col), tot = a + b;
	const char *sa = MrFmt(&side[1], col), *sb = MrFmt(&side[2], col);
	qwl_text_t l = TLabel(WP(9), COL_FG_2), ta = TS(F_DISPLAY, WP(20), 0.02f, COL_WHITE), tb = ta;
	qwl_rect_t bar = Rect(r.x + MT_VAL_W, r.y + r.h - WP(18), r.w - 2 * MT_VAL_W, WP(8));
	float split = tot > 0 ? a / tot : 0.5f, grow = EaseOutCubic(e);
	color_t ca = MrLight(M, 1, 255), cb = MrLight(M, 2, 255);
	l.track = 0.25f;
	ta.color = tot <= 0 ? COL_FG_DIM : a >= b ? ca : COL_FG_2;
	tb.color = tot <= 0 ? COL_FG_DIM : b >= a ? cb : COL_FG_2;
	UI_TextBox(Rect(bar.x, r.y + WP(10), bar.w, 0), l, HA_CENTER, VA_TOP, mt_rows[k].label);
	UI_TextAt(r.x, bar.y + bar.h / 2 - UI_CapHeight(ta) / 2, ta, sa);
	UI_TextAt(r.x + r.w - UI_TextWidth(tb, sb), bar.y + bar.h / 2 - UI_CapHeight(tb) / 2, tb, sb);
	UI_Card(bar, COL_WELL);
	if (tot <= 0) return;
	UI_BarPart(bar, WP(3), 0, split * grow, ca, a >= b ? 1.0f : 0.45f);
	UI_BarPart(bar, WP(3), 1 - (1 - split) * grow, 1, cb, b >= a ? 1.0f : 0.45f);
}

// The comparison: a box, the sides named at its top corners, the figures in
// two columns.
static float Mt_Compare(float x0, float y, float w, const qwl_matchrep_t *M, const qwl_mr_player_t *side)
{
	const int per = (MT_ROWS + 1) / 2;
	const float pad = WP(28), gap = WP(56), cw = (w - 2 * pad - gap) / 2;
	qwl_rect_t box = Rect(x0, y, w, WP(64) + per * MT_ROW_H + WP(20));
	qwl_text_t hd = TName(WP(18), MrLight(M, 1, 255)), mid = TLabel(WP(10), COL_FG_DIM);   // (hd: a duel's player as written)
	int k;
	hd.track = 0.12f; mid.track = 0.3f;
	UI_Box(box, COL_ROW);
	Draw_QwText(box.x + pad, box.y + WP(26), hd, w / 3, MrSideLabel(M, 1));   // (the sides: QW text)
	hd.color = MrLight(M, 2, 255);
	{
		float nw = QwTextWidth(hd, MrSideLabel(M, 2));
		nw = min(nw, w / 3 - pad);
		Draw_QwText(box.x + w - pad - nw, box.y + WP(26), hd, nw, MrSideLabel(M, 2));
	}
	UI_TextBox(Rect(box.x, box.y + WP(28), w, 0), mid, HA_CENTER, VA_TOP, M->team_mode ? "TEAM COMPARISON" : "HEAD TO HEAD");
	UI_Fill(Rect(box.x + pad, box.y + WP(60), w - 2 * pad, 1), COL_RULE_FAINT);
	UI_Fill(Rect(box.x + w / 2, box.y + WP(76), 1, per * MT_ROW_H - WP(16)), COL_RULE_FAINT);
	for (k = 0; k < MT_ROWS; k++) {
		float e = MrIn(1 + k, 0.03f, 0.6f), o = PushAlpha(e);
		Mt_Row(Rect(box.x + pad + (k / per) * (cw + gap), box.y + WP(64) + (k % per) * MT_ROW_H, cw, MT_ROW_H), M, side, k, e);
		PopAlpha(o);
	}
	return box.y + box.h;
}

float Draw_MrStats(float x0, float y, float w, const qwl_matchrep_t *M)
{
	const qwl_mr_series_t *S = MrSeries(M);
	float e = MrIn(0, 0, 0.6f), old;

	if (M->team_mode && M->potm_count) y = Mt_Award(x0, y, w, M) + WP(36);
	old = PushAlpha(e);
	y = MrHeading(x0, y + WP(12) * (1 - e), w, M->map_count > 1 ? "THE SERIES" : "THE MAP", M->map_count > 1 ? va("%d MAPS  -  %s PLAYED", M->map_count, FmtClock(S->all.duration)) : va("%s PLAYED", FmtClock(S->all.duration)));
	PopAlpha(old);
	y = Mt_Compare(x0, y, w, M, S->side) + WP(40);
	y = MrHeading(x0, y, w, "EVERY PLAYER", M->map_count > 1 ? "THE WHOLE SERIES" : NULL);
	y = Draw_MrTable(x0, y, w, &S->all, M->team_mode, M, MrIn(MT_ROWS + 1, 0, 0.7f));
	return y + WP(40);
}

/*
QWLeague screen — TOURNAMENTS: one tournament — its frame (the head, the phase track), and its
STANDINGS, FIXTURES, PLAYOFFS and TEAMS tabs (qwl_page_tourn.h).
*/

#include "qwl_page_tourn.h"

TRANSIENT static qwl_glide_t tev_div_glide;   // the divisions' chips: the picked one's wash
TRANSIENT static float       tev_head_k = 1;   // the head: 1 full (INFORMATION), 0 folded to a strip (the other tabs), eased between

// A side of a fixture: tile and name, mirrored for the right-hand team.
void Draw_TSide(float x, float cy, float maxw, const qwl_tside_t *s, qbool right, qbool won, float px)
{
	qwl_text_t t = TBody(px, won ? COL_WHITE : COL_FG_2);
	float tile = px * 1.9f, nw;
	const char *nm = s->name[0] ? s->name : "TBD";
	if (!s->name[0]) t.color = COL_FG_FAINT;
	nw = UI_TextWidth(t, nm);
	nw = min(nw, maxw - tile - px);
	if (right) {
		if (s->name[0]) Draw_TSideTile(Rect(x + maxw - tile, cy - tile / 2, tile, tile), s);
		UI_TextFit(x + maxw - tile - px * 0.8f - nw, cy - UI_CapHeight(t) / 2, t, nw + 1, nm);
	}
	else {
		if (s->name[0]) Draw_TSideTile(Rect(x, cy - tile / 2, tile, tile), s);
		UI_TextFit(x + tile + px * 0.8f, cy - UI_CapHeight(t) / 2, t, maxw - tile - px, nm);
	}
}

// Division chips (when there is more than one).
static float Draw_TDivChips(float x, float y, const qwl_tdetail_t *D, float dt)
{
	char names[QWL_TDIV_MAX][32];
	const char *labs[QWL_TDIV_MAX];
	int i, n = min(D->div_count, QWL_TDIV_MAX);
	if (n < 2) return y;
	for (i = 0; i < n; i++) {
		strlcpy(names[i], UI_Upper(D->divs[i].name), sizeof(names[i]));
		labs[i] = names[i];
	}
	UI_Chips(x, y, WP(30), WP(9), labs, n, tour_div, HIT_TO_DIV0, 0, &tev_div_glide, dt);
	return y + WP(46);
}

static float Draw_TStandings(float x0, float y, float w, const qwl_tdetail_t *D, float dt)
{
	static qwl_tstand_t S;
	int i, cut;
	float rh = WP(54), head = WP(98);
	qwl_rect_t r;
	if (!D->div_count) return y;
	tour_div = bound(0, tour_div, D->div_count - 1);
	y = Draw_TDivChips(x0, y, D, dt);
	QWL_API_TStandings(tour_slug, D->divs[tour_div].id, &S);
	cut = D->divs[tour_div].playoff_seeds;
	r = Rect(x0, y, w, head + max(1, S.count) * rh + WP(10));
	{
		float e = TourIn(1, 0, 0.6f), old = PushAlpha(e);
		static const char *cols[6] = { "P", "W", "L", "MAPS", "DIFF", "FRAGS" };
		static const float cx[6] = { 0.56f, 0.63f, 0.70f, 0.78f, 0.86f, 0.94f };
		qwl_text_t h = TLabel(WP(8), COL_FG_DIM);
		h.track = 0.25f;
		Draw_Panel(r, va("STANDINGS  -  %s", UI_Upper(D->divs[tour_div].name)), "WINS  -  MAP DIFF  -  HEAD-TO-HEAD  -  FRAG DIFF");
		UI_TextAt(r.x + WP(24), r.y + WP(72), h, "#");
		UI_TextAt(r.x + WP(64), r.y + WP(72), h, "CLAN");
		for (i = 0; i < 6; i++) UI_TextBox(Rect(r.x + r.w * cx[i] - WP(40), r.y + WP(72), WP(80), 0), h, HA_CENTER, VA_TOP, cols[i]);
		if (S.state != QWL_LADDER_READY && !S.count) Draw_Fetch(Rect(r.x, r.y + head, r.w, rh), S.state, "STANDINGS", S.error);
		for (i = 0; i < S.count; i++) {
			qwl_rect_t row = Rect(r.x + 1, r.y + head + i * rh, r.w - 2, rh);
			float re = TourIn(2 + min(i, 12), 0.04f, 0.5f), o2 = PushAlpha(re), cy = row.y + rh / 2;
			int rank = S.rows[i].rank ? S.rows[i].rank : i + 1, diff = S.rows[i].map_wins - S.rows[i].map_losses, fd = S.rows[i].frags_for - S.rows[i].frags_against;
			color_t rc = RankColor(rank, COL_FG_2);
			const char *v[6];
			char b[6][16];
			int k;
			if (i < cut) UI_Fill(Rect(row.x, row.y, WP(3), row.h), COL_ACCENT);
			if (i) UI_Fill(Rect(row.x + WP(14), row.y, row.w - WP(28), 1), COL_RULE_FAINT);
			UI_TextBox(Rect(row.x + WP(14), row.y, WP(30), rh), TS(F_DISPLAY, WP(16), 0, rc), HA_CENTER, VA_MIDDLE, va("%d", rank));
			Draw_TSideTile(Rect(row.x + WP(62), cy - WP(17), WP(34), WP(34)), &S.rows[i].side);
			UI_TextFit(row.x + WP(108), cy - UI_CapHeight(THead(WP(15), 0)) / 2, THead(WP(15), COL_WHITE), row.w * 0.4f, S.rows[i].side.name);
			snprintf(b[0], 16, "%d", S.rows[i].played); snprintf(b[1], 16, "%d", S.rows[i].wins); snprintf(b[2], 16, "%d", S.rows[i].losses);
			snprintf(b[3], 16, "%d-%d", S.rows[i].map_wins, S.rows[i].map_losses); snprintf(b[4], 16, "%+d", diff);
			snprintf(b[5], 16, "%s", S.rows[i].frags_for || S.rows[i].frags_against ? va("%+d", fd) : "-");
			for (k = 0; k < 6; k++) v[k] = b[k];
			for (k = 0; k < 6; k++) {
				color_t c = k == 1 ? COL_WIN : k == 2 ? COL_LOSS : k == 4 ? (diff > 0 ? COL_WIN : diff < 0 ? COL_LOSS : COL_FG_2) : COL_FG;
				UI_TextBox(Rect(row.x + row.w * cx[k] - WP(40), row.y, WP(80), rh), TS(F_DISPLAY, WP(14), 0.02f, c), HA_CENTER, VA_MIDDLE, v[k]);
			}
			// the playoff line under the last seed through
			if (cut && i == cut - 1 && i < S.count - 1) {
				qwl_text_t pl = TLabel(WP(7), COL_ACCENT);
				float lx;
				pl.track = 0.3f;
				for (lx = row.x + WP(14); lx < row.x + row.w - WP(120); lx += WP(10)) UI_Fill(Rect(lx, row.y + rh - 1, WP(5), 1), COL_ACCENT);
				UI_TextBox(Rect(row.x, row.y + rh - WP(8), row.w - WP(14), WP(14)), pl, HA_RIGHT, VA_MIDDLE, "PLAYOFF LINE");
			}
			PopAlpha(o2);
		}
		PopAlpha(old);
	}
	return r.y + r.h;
}

// A fixture as a card: the round and state along the top, two banners facing
// off, the score (or VS) between; played ones open their report. One that
// offers you something has its strip along its foot (qwl_page_tourn_play.c).
void Draw_TMatchCard(qwl_rect_t r, const qwl_tfix_t *f, int idx, float e)
{
	qbool fin = !strcmp(f->status, "finished"), live = !strcmp(f->status, "live");
	int hid = HIT_TO_FIX0 + (idx % QWL_TFIX_MAX);
	float k = f->match_id ? UI_HoverK(hid) : 0, old = PushAlpha(e), cx = r.x + r.w / 2, cy;
	qwl_text_t nm = THead(WP(14), COL_WHITE), st = TLabel(WP(7.5f), live ? COL_WIN : fin ? COL_FG_DIM : COL_FG_2);
	const char *n1 = f->t1.name[0] ? UI_Upper(f->t1.name) : "TBD";
	char n2[48];
	UI_GrowBeginK(r, f->match_id ? UI_HoverKQuick(hid) : 0);   // one with a report: under the pointer all of it grows a little
	r = ROffset(r, 0, WP(10) * (1 - e) - WP(3) * k);
	cy = r.y + WP(64);
	tour_fix_match[idx % QWL_TFIX_MAX] = f->match_id;
	st.track = 0.3f;
	snprintf(n2, sizeof(n2), "%s", f->t2.name[0] ? UI_Upper(f->t2.name) : "TBD");
	UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
	UI_ClipBegin(RInset(r, 1));
	UI_PicTint(Rect(r.x - r.w * 0.2f, r.y - r.h * 0.6f, r.w * 0.55f, r.h * 2.2f), "glow-white", QwBright(f->t1.topcolor, 255), fin && f->winner == f->t1.id ? 0.18f : 0.08f);
	UI_PicTint(Rect(r.x + r.w * 0.65f, r.y - r.h * 0.6f, r.w * 0.55f, r.h * 2.2f), "glow-white", QwBright(f->t2.topcolor, 255), fin && f->winner == f->t2.id ? 0.18f : 0.08f);
	UI_ClipEnd();
	UI_NineSlice(r, WP(12), live ? "rim-win-soft" : "rim-border", 1.0f - k);
	UI_NineSlice(r, WP(12), "rim-accent", 0.8f * k);
	if (f->match_id) UI_Region(hid, r);
	if (live) UI_Circle(r.x + WP(20), r.y + WP(20), WP(3.5f), UI_LivePulse());
	UI_TextAt(r.x + (live ? WP(30) : WP(18)), r.y + WP(16), st, live ? "LIVE" : fin ? "FINAL" : f->deadline > 0 ? va("PLAY BY %s", FmtDate(f->deadline, "%b %d")) : "TO BE SCHEDULED");
	if (f->match_id) UI_TextBox(Rect(r.x, r.y + WP(14), r.w - WP(18), 0), TLabel(WP(7.5f), k > 0.5f ? COL_ACCENT_HOT : COL_FG_FAINT), HA_RIGHT, VA_TOP, "MATCH REPORT");
	// banners, names under them
	if (f->t1.name[0]) Draw_TSideTile(Rect(r.x + WP(30), cy - WP(24), WP(48), WP(48)), &f->t1);
	if (f->t2.name[0]) Draw_TSideTile(Rect(r.x + r.w - WP(78), cy - WP(24), WP(48), WP(48)), &f->t2);
	nm.color = fin && f->winner != f->t1.id ? COL_FG_DIM : COL_WHITE;
	UI_TextFit(r.x + WP(90), cy - UI_CapHeight(nm) / 2, nm, cx - WP(64) - (r.x + WP(90)), n1);
	nm.color = fin && f->winner != f->t2.id ? COL_FG_DIM : COL_WHITE;
	UI_TextBox(Rect(cx + WP(64), cy - UI_CapHeight(nm) / 2, r.x + r.w - WP(90) - (cx + WP(64)), 0), nm, HA_RIGHT, VA_TOP, n2);
	if (fin || live) {
		qwl_score_look_t sl = { TS(F_DISPLAY, WP(26), 0.02f, COL_WHITE), TS(F_DISPLAY, WP(16), 0, COL_FG_FAINT), ":", WP(12), 0 };
		Draw_SeriesScore(Rect(cx, cy, 0, 0), f->t1_maps, f->t2_maps, fin && f->winner == f->t1.id ? COL_WIN : COL_FG_2, fin && f->winner == f->t2.id ? COL_WIN : COL_FG_2, &sl);
	}
	else UI_TextBox(Rect(cx - WP(40), cy - WP(20), WP(80), WP(40)), THead(WP(18), COL_ACCENT), HA_CENTER, VA_MIDDLE, "VS");
	if (r.h > TOUR_CARD_H + 1) Draw_TAction(Rect(r.x, r.y + TOUR_CARD_H, r.w, r.h - TOUR_CARD_H), f, idx);
	PopAlpha(old);
	UI_GrowEnd();
}

// A group-stage fixture of round `round` in division div_id (0: any).
static qbool TFix_InRound(const qwl_tfix_t *f, int round, int div_id)
{
	return !strcmp(f->stage, "group") && f->round == round && (!div_id || f->division_id == div_id);
}

static float Draw_TFixtures(float x0, float y, float w, const qwl_tdetail_t *D, const qwl_tfixes_t *F, float dt)
{
	int i, round, idx = 0, maxr = 0, div_id;
	float gap = WP(14), cw = (w - gap) / 2;
	if (D->div_count) { tour_div = bound(0, tour_div, D->div_count - 1); y = Draw_TDivChips(x0, y, D, dt); }
	div_id = D->div_count ? D->divs[tour_div].id : 0;
	for (i = 0; i < F->count; i++) if (!strcmp(F->items[i].stage, "group")) maxr = max(maxr, F->items[i].round);
	if (F->state != QWL_LADDER_READY && !F->count) {
		Draw_Fetch(Rect(x0, y, w, FETCH_PANEL_H), F->state, "FIXTURES", F->error);
		return y + FETCH_PANEL_H;
	}
	for (round = 1; round <= maxr; round++) {
		int sel[QWL_TFIX_MAX], n = 0, k;
		for (i = 0; i < F->count; i++) if (TFix_InRound(&F->items[i], round, div_id)) sel[n++] = i;
		if (!n) continue;
		Draw_GroupHead(x0, y, w, va("ROUND %d", round), COL_ACCENT, va("%d MATCHES", n));
		y += WP(30);
		for (k = 0; k < n; k += 2) {   // two a row, a row as tall as its cards (one with a strip: both)
			const qwl_tfix_t *a = &F->items[sel[k]], *b = k + 1 < n ? &F->items[sel[k + 1]] : NULL;
			float ch = TOUR_CARD_H + (TourActionFor(a) != TA_NONE || (b && TourActionFor(b) != TA_NONE) ? TOUR_ACTION_H : 0);
			if (y < CH && y + ch > BAR_H) {
				Draw_TMatchCard(Rect(x0, y, cw, ch), a, idx, TourIn(1 + min(idx, 10), 0.04f, 0.55f));
				if (b) Draw_TMatchCard(Rect(x0 + cw + gap, y, cw, ch), b, idx + 1, TourIn(2 + min(idx, 9), 0.04f, 0.55f));
			}
			idx += 2;
			y += ch + gap;
		}
		y += WP(18);
	}
	if (!maxr) {   // none drawn yet: said, in the panel every page says it in
		float old = PushAlpha(TourIn(1, 0, 0.55f));
		Draw_EmptyPanel(Rect(x0, y, w, EMPTY_NOTE_H), "NO FIXTURES YET", "The group stage's fixtures appear here once they're drawn.", 0, NULL);
		PopAlpha(old);
		y += EMPTY_NOTE_H;
	}
	return y;
}

// The bracket: a column per round, matches joined to the next by lines,
// the champion at the end.
static float Draw_TPlayoffs(float x0, float y, float w, const qwl_tdetail_t *D, float dt)
{
	static qwl_tbracket_t B;
	int rd, i;
	float colw, boxw = WP(230), boxh = WP(66), top, h;
	if (!D->div_count) return y;
	tour_div = bound(0, tour_div, D->div_count - 1);
	y = Draw_TDivChips(x0, y, D, dt);
	QWL_API_TBracket(tour_slug, D->divs[tour_div].id, &B);
	if (!B.rounds) {
		qwl_rect_t r = Rect(x0, y, w, WP(160));
		UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
		if (B.state != QWL_LADDER_READY) Draw_Fetch(r, B.state, "THE BRACKET", B.error);
		else {
			UI_TextBox(Rect(r.x, r.y + WP(56), r.w, 0), THead(WP(18), COL_FG_2), HA_CENTER, VA_TOP, "NO PLAYOFFS YET");
			UI_TextBox(Rect(r.x, r.y + WP(88), r.w, 0), TBody(WP(12), COL_FG_DIM), HA_CENTER, VA_TOP, "The bracket appears once the group stage is done.");
		}
		return r.y + r.h;
	}
	colw = (w - WP(260)) / B.rounds;
	boxw = min(boxw, colw - WP(40));
	h = max(1, B.per_round[0]) * (boxh + WP(28));
	top = y + WP(40);
	{
		qwl_text_t rt = TLabel(WP(8.5f), COL_FG_DIM);
		rt.track = 0.3f;
		UI_TextAt(x0, y, TLabel(WP(9), COL_ACCENT), B.tree_name[0] ? B.tree_name : "PLAYOFFS");
		for (rd = 0; rd < B.rounds; rd++) {
			int left = B.rounds - rd;
			const char *nm = left == 1 ? "FINAL" : left == 2 ? "SEMIFINALS" : left == 3 ? "QUARTERFINALS" : va("ROUND %d", rd + 1);
			UI_TextAt(x0 + rd * colw, y + WP(20), rt, nm);
		}
	}
	for (rd = 0; rd < B.rounds; rd++) {
		int n = B.per_round[rd];
		float slot = h / max(1, n);
		for (i = 0; i < n; i++) {
			const qwl_tfix_t *f = &B.m[rd][i];
			float bx = x0 + rd * colw, by = top + slot * i + (slot - boxh) / 2, e = TourIn(1 + rd * 2 + i, 0.05f, 0.6f), old = PushAlpha(e);
			qwl_rect_t b = Rect(bx + WP(14) * (1 - e), by, boxw, boxh);
			qbool fin = !strcmp(f->status, "finished");
			int s;
			// the line to the next round's match
			if (rd + 1 < B.rounds) {
				float nslot = h / max(1, B.per_round[rd + 1]), ny = top + nslot * (i / 2) + nslot / 2, my = by + boxh / 2, mx = bx + boxw + (colw - boxw) / 2;
				color_t lc = fin ? TourHue(tour_slug, 220) : QWL_RGB(HEX_WHITE, 40);
				float lt = fin ? 2.5f : 1.5f;
				UI_Fill(Rect(bx + boxw, my, mx - bx - boxw, lt), lc);
				UI_Fill(Rect(mx, min(my, ny), lt, fabsf(ny - my)), lc);
				UI_Fill(Rect(mx, ny, x0 + (rd + 1) * colw - mx, lt), lc);
			}
			UI_NineSlice(b, WP(8), "rr-surface-grad", 1.0f);
			UI_NineSlice(b, WP(8), "rim-border", 0.9f);
			for (s = 0; s < 2; s++) {
				const qwl_tside_t *sd = s ? &f->t2 : &f->t1;
				qbool won = fin && f->winner == sd->id && sd->id;
				float ry = b.y + s * boxh / 2, cy = ry + boxh / 4;
				if (s) UI_Fill(Rect(b.x, ry, b.w, 1), COL_RULE_FAINT);
				if (won) UI_Fill(Rect(b.x, ry + WP(3), WP(3), boxh / 2 - WP(6)), COL_ACCENT);
				Draw_TSide(b.x + WP(10), cy, b.w - WP(50), sd, false, won, WP(12));
				UI_TextBox(Rect(b.x, ry, b.w - WP(12), boxh / 2), TS(F_DISPLAY, WP(14), 0, won ? COL_WIN : COL_FG_DIM), HA_RIGHT, VA_MIDDLE,
				           fin || !strcmp(f->status, "live") ? va("%d", s ? f->t2_maps : f->t1_maps) : "-");
			}
			PopAlpha(old);
		}
	}
	// the champion
	{
		const qwl_tfix_t *fin = B.per_round[B.rounds - 1] ? &B.m[B.rounds - 1][0] : NULL;
		const qwl_tside_t *ch = fin && !strcmp(fin->status, "finished") ? (fin->winner == fin->t1.id ? &fin->t1 : &fin->t2) : NULL;
		float cx = x0 + B.rounds * colw + WP(20), cy = top + h / 2, e = TourIn(2 + B.rounds * 2, 0.05f, 0.8f), old = PushAlpha(e);
		qwl_rect_t c = Rect(cx, cy - WP(110), WP(220), WP(220));
		color_t gold = COL_GOLD;
		qwl_text_t k = TLabel(WP(9), gold);
		k.track = 0.4f;
		UI_PicTint(Rect(c.x - WP(80), c.y - WP(80), c.w + WP(160), c.h + WP(160)), "glow-white", gold, ch ? 0.2f : 0.06f);
		if (ch) UI_PicTint(Rect(c.x + c.w / 2 - WP(70), c.y - WP(160), WP(140), WP(260)), "relic-beam", gold, 0.45f + 0.15f * (float)sin(UI_AnimTime() * 1.5));
		UI_NineSlice(c, WP(14), "rr-ink", 0.85f);
		UI_NineSliceTint(c, WP(14), "rim-white", gold, ch ? 0.6f : 0.2f);
		UI_TextBox(Rect(c.x, c.y + WP(22), c.w, 0), k, HA_CENTER, VA_TOP, "CHAMPION");
		if (ch) {
			Draw_Banner(Rect(c.x + c.w / 2 - WP(40), c.y + WP(46), WP(80), WP(90)), ch->name, ch->team, ch->topcolor, ch->bottomcolor, 0.3f);
			UI_TextBox(Rect(c.x + WP(10), c.y + WP(150), c.w - WP(20), 0), THead(WP(20), COL_WHITE), HA_CENTER, VA_TOP, ch->name);
			UI_PicTint(Rect(c.x + c.w / 2 - WP(8), c.y + WP(186), WP(16), WP(16)), "icon-star-fill", gold, 1.0f);
		}
		else {
			UI_TextBox(Rect(c.x, c.y + WP(96), c.w, 0), THead(WP(26), COL_FG_FAINT), HA_CENTER, VA_TOP, "?");
			UI_TextBox(Rect(c.x, c.y + WP(150), c.w, 0), TBody(WP(11), COL_FG_DIM), HA_CENTER, VA_TOP, "To be decided");
		}
		PopAlpha(old);
	}
	return top + h + WP(20);
}

static float Draw_TTeams(float x0, float y, float w, const qwl_tdetail_t *D)
{
	static qwl_tteams_t T;
	int i, n = 0;
	float gap = WP(16), cw = (w - 2 * gap) / 3, ch = WP(196);
	QWL_API_TTeams(tour_slug, &T);
	if (T.state != QWL_LADDER_READY && !T.count) {
		Draw_Fetch(Rect(x0, y, w, FETCH_PANEL_H), T.state, "TEAMS", T.error);
		return y + FETCH_PANEL_H;
	}
	for (i = 0; i < T.count; i++) {
		qwl_rect_t r = Rect(x0 + (n % 3) * (cw + gap), y + (n / 3) * (ch + gap), cw, ch);
		const char *div = "";
		int d, k;
		float e = TourIn(1 + min(n, 12), 0.04f, 0.6f), old;
		n++;
		if (r.y > CH || r.y + r.h < BAR_H) continue;
		old = PushAlpha(e);
		r = ROffset(r, 0, WP(10) * (1 - e));
		for (d = 0; d < D->div_count; d++) if (D->divs[d].id == T.teams[i].side.division_id) div = D->divs[d].name;
		UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
		UI_NineSliceTint(r, WP(12), "rim-white", QwBright(T.teams[i].side.topcolor, 255), 0.18f);
		Draw_Banner(Rect(r.x + WP(16), r.y + WP(12), WP(56), WP(63)), T.teams[i].side.name, T.teams[i].side.team, T.teams[i].side.topcolor, T.teams[i].side.bottomcolor, 0.12f);
		UI_TextFit(r.x + WP(84), r.y + WP(26), THead(WP(17), COL_WHITE), r.w - WP(100), T.teams[i].side.name);
		UI_TextAt(r.x + WP(84), r.y + WP(50), TLabel(WP(8), COL_FG_DIM),
		          T.teams[i].side.seed ? va("SEED %d%s%s", T.teams[i].side.seed, div[0] ? "  -  " : "", UI_Upper(div)) : UI_Upper(div));
		UI_Fill(Rect(r.x + WP(18), r.y + WP(86), r.w - WP(36), 1), COL_RULE_FAINT);
		for (k = 0; k < T.teams[i].roster_n && k < 4; k++) {
			float px = r.x + WP(18) + (k % 2) * ((r.w - WP(36)) / 2), py = r.y + WP(100) + (k / 2) * WP(44);
			int hit = TourName(T.teams[i].roster[k]);
			qbool hot = hit >= 0 && UI_Hover() == hit;
			UI_Avatar(Rect(px, py, WP(32), WP(32)), T.teams[i].avatars[k], 1.0f);
			UI_TextFit(px + WP(40), py + WP(16) - UI_CapHeight(TBody(WP(12), 0)) / 2, TBody(WP(12), hot ? COL_ACCENT_HOT : COL_FG), (r.w - WP(36)) / 2 - WP(46), T.teams[i].roster[k]);
			if (hit >= 0) UI_Region(hit, Rect(px, py, (r.w - WP(36)) / 2 - WP(6), WP(32)));
		}
		if (T.teams[i].roster_n > 4) UI_TextBox(Rect(r.x, r.y + r.h - WP(22), r.w - WP(18), 0), TLabel(WP(7.5f), COL_FG_FAINT), HA_RIGHT, VA_TOP, va("+%d MORE", T.teams[i].roster_n - 4));
		PopAlpha(old);
	}
	return y + ((n + 2) / 3) * (ch + gap);
}

// The event's phases as stepped plates, edge to edge (Overwatch's season
// tracks): what's done marked done, the phase now lit with its progress
// filling it, what's to come dimmed; each with its number, name and a line
// of what it holds.
static void Draw_TPhaseTrack(qwl_rect_t r, const qwl_tdetail_t *D, const qwl_tfixes_t *F)
{
	static const char *names[4] = { "REGISTRATION", "GROUP STAGE", "PLAYOFFS", "CHAMPION" };
	int i, cur, played = 0, total = 0, po = 0, po_done = 0;
	qbool done = !strcmp(D->t.status, "completed"), signup = !strcmp(D->t.status, "signup");
	float gap = WP(6), pw = (r.w - 3 * gap) / 4;
	for (i = 0; i < F->count; i++) {
		qbool fin = !strcmp(F->items[i].status, "finished");
		if (!strcmp(F->items[i].stage, "group")) { total++; played += fin; }
		else { po++; po_done += fin; }
	}
	cur = done ? 4 : signup ? 0 : po ? 2 : 1;
	for (i = 0; i < 4; i++) {
		qwl_rect_t p = Rect(r.x + i * (pw + gap), r.y, pw, r.h);
		qbool past = i < cur, now = i == cur;
		qwl_text_t n = TLabel(WP(10), now ? COL_ACCENT_HOT : COL_FG_FAINT), t = THead(WP(22), now ? COL_WHITE : past ? COL_FG_2 : COL_FG_DIM);
		qwl_text_t sub = TBody(WP(13), now ? COL_FG_2 : COL_FG_DIM);
		const char *say;
		float fill = 0;
		n.track = 0.3f;
		if (i == 0) say = past ? "Closed" : D->t.signup_closes_at > 0 ? va("Closes %s", FmtDate(D->t.signup_closes_at, "%b %d")) : "Open";
		else if (i == 1) { say = total ? va("%d of %d played", played, total) : "Draw pending"; fill = total ? played / (float)total : 0; }
		else if (i == 2) { say = po ? va("%d of %d played", po_done, po) : "After the groups"; fill = po ? po_done / (float)po : 0; }
		else say = done ? "Crowned" : D->t.ends_at > 0 ? FmtDate(D->t.ends_at, "%b %d") : "TBD";

		UI_Box(p, now ? COL_ROW_HOT : COL_ROW);
		if (now) {   // lit: its progress filling it, an accent foot
			if (fill > 0) UI_Card(Rect(p.x, p.y, max(WP(8), p.w * fill), p.h), QWL_RGB(QWL_HEX_ACCENT, 46));
			UI_Fill(Rect(p.x, p.y + p.h - WP(3), p.w, WP(3)), COL_ACCENT);
			UI_PicTint(Rect(p.x, p.y + p.h - WP(36), p.w, WP(70)), "glow-white", COL_ACCENT, 0.25f);
		}
		else if (past) UI_Fill(Rect(p.x, p.y + p.h - WP(3), p.w, WP(3)), QWL_RGB(QWL_HEX_ACCENT, 130));
		UI_TextAt(p.x + WP(18), p.y + WP(14), n, va("%02d", i + 1));
		if (past) UI_PicTint(Rect(p.x + p.w - WP(36), p.y + WP(12), WP(22), WP(22)), "icon-check", COL_ACCENT, 1.0f);
		else if (now) UI_Circle(p.x + p.w - WP(25), p.y + WP(23), WP(5) + WP(1.5f) * (2 * UI_PulseK() - 1), COL_ACCENT_HOT);
		UI_TextAt(p.x + WP(18), p.y + WP(34), t, names[i]);
		UI_TextAt(p.x + WP(18), p.y + WP(66), sub, say);
	}
}

// The head: the event's key art full bleed, its lockup on the left, the
// countdown on the right, the phase track along the foot. Full on
// INFORMATION; on the other sections it folds to a strip (Overwatch keeps
// the big presentation for a place's landing view), so what they change
// starts under the top bar — easing between the two as the section changes.
// Where it ends.
static float Draw_TourHead(float x0, float y, float w, float dt, const qwl_tdetail_t *D, const qwl_tfixes_t *F)
{
	float h, top = y - WP(26), e = TourHeadIn(0, 0, 0.8f), old = PushAlpha(e), lx = x0, ly = top + WP(56), hk;
	qbool live = !strcmp(D->t.status, "active"), signup = !strcmp(D->t.status, "signup");
	qwl_text_t sub = TLabel(WP(9.5f), COL_FG_2);
	tev_head_k += ((tour_tab == TOUR_TAB_INFO ? 1.0f : 0.0f) - tev_head_k) * min(1.0f, dt * 9);
	hk = tev_head_k;
	h = WP(232) + (WP(430) - WP(232)) * hk;
	sub.track = 0.3f;
	// the art runs on down behind the tabs' content (deep under a wash there),
	// not stopping with the header
	Draw_TourBand(top, WP(1250), D->t.slug, e, "tourn/stage-mono");
	// a scrim so what sits on the art reads: one wash, top to the very bottom
	// of the page — light over the header, deepening through a baked ramp
	// (smooth: no strips, no seam) into the dark behind the content, which
	// runs on as far as the page does; deep pools behind the lockup (left)
	// and the countdown (right)
	{
		float y0w = top + h * 0.5f, y1w = top + h + WP(90), page = 20000;
		UI_Fill(Rect(-qwl_ui.ox, top, CW, page), QWL_RGB(QWL_HEX_SCRIM, (int)(110 * e)));
		UI_PicTint(Rect(-qwl_ui.ox, y0w, CW, y1w - y0w), "ramp", COL_SCRIM, 0.72f * e);
		UI_Fill(Rect(-qwl_ui.ox, y1w, CW, page), QWL_RGB(QWL_HEX_SCRIM, (int)(184 * e)));
	}
	UI_PicTint(Rect(x0 - WP(260), top - WP(40), w * 0.75f + WP(260), h + WP(60)), "glow-white", COL_BLACK, 0.85f * e);
	UI_PicTint(Rect(x0 + w - WP(380), top + WP(60), WP(520), WP(260)), "glow-white", COL_BLACK, 0.7f * e);
	Draw_Embers(Rect(0, top, CW, h), 20, e);
	Draw_TourStatus(lx, ly, WP(22), D->t.status);
	ly += WP(46);
	{
		qwl_lockup_t L = { 0 };
		L.x = lx; L.y = ly; L.w = w * 0.62f; L.name = D->t.name; L.slug = D->t.slug; L.big = WP(44) + WP(18) * hk;
		L.t = (float)min(UI_Now() - tour_t0, (double)PageClock() + 1);
		ly = Draw_TourLockup(&L) + WP(24);
	}
	UI_TextAt(lx, ly, sub, va("%s   -   %s   -   %d TEAMS   -   BO%d / BO%d", UI_Upper(D->t.mode), TourRegionName(D->t.region), D->t.team_count, max(1, D->t.bestof_group), max(1, D->t.bestof_playoff)));
	{
		float o2 = PushAlpha(e * hk);   // the dates: the full head's
		UI_TextAt(lx, ly + WP(22), TBody(WP(12), COL_FG_DIM), va("%s - %s", FmtDate(D->t.starts_at, "%B %d"), FmtDate(D->t.ends_at, "%B %d, %Y")));
		PopAlpha(o2);
	}
	if (live || signup) {
		double when = live ? D->t.ends_at : (D->t.signup_closes_at > 0 ? D->t.signup_closes_at : D->t.starts_at);
		float tw = WP(48) + WP(16) * hk, cxx = x0 + w - (4 * tw + 3 * tw * 0.16f) / 2, cy0 = top + WP(80) + WP(70) * hk;
		qwl_text_t k = TLabel(WP(7.5f), COL_FG_DIM);
		k.track = 0.45f;
		UI_TextBox(Rect(cxx - WP(150), cy0, WP(300), 0), k, HA_CENTER, VA_TOP, live ? "TOURNAMENT ENDS IN" : "STARTS IN");
		Draw_CountTiles(QWL_COUNT_HEAD, cxx, cy0 + WP(18), when, tw, WP(50) + WP(18) * hk);
	}
	if (hk > 0.5f) {   // the phase track: the full head's. It stays put while the
		// head folds over it (cut at the head's foot), gone in the fold's first half
		float o2 = PushAlpha(e * EaseOutCubic((hk - 0.5f) * 2));
		UI_ClipBegin(Rect(-qwl_ui.ox, top, CW, h));
		Draw_TPhaseTrack(Rect(x0, top + WP(430) - WP(106), w, WP(96)), D, F);
		UI_ClipEnd();
		PopAlpha(o2);
	}
	PopAlpha(old);
	return top + h + WP(10);
}

float Draw_TourDetail(float x0, float y, float w, float dt)
{
	static qwl_tdetail_t D;
	static qwl_tfixes_t F;
	int i;
	QWL_API_Tournament(tour_slug, &D);
	QWL_API_TFixtures(tour_slug, &F);
	if (D.state != QWL_LADDER_READY) {
		Draw_TourBand(y - WP(26), WP(430), tour_slug, 0.4f, "tourn/stage-mono");
		Draw_Fetch(Rect(x0, y, w, FETCH_PANEL_H), D.state, "THE TOURNAMENT", D.error);
		return y + FETCH_PANEL_H;
	}
	TourPlay_Begin(&D);
	y = Draw_TourHead(x0, y, w, dt, &D, &F);

	// the sections are the top bar's (tour_topnav); PLAYOFFS once a division
	// has a bracket, or it's done
	tour_has_po = !strcmp(D.t.status, "completed");
	for (i = 0; i < D.div_count; i++) tour_has_po |= D.divs[i].playoff_seeds > 0;
	if (tour_tab == TOUR_TAB_PLAYOFFS && !tour_has_po) tour_tab = TOUR_TAB_INFO;
	y += WP(24);
	switch (tour_tab) {
		case TOUR_TAB_INFO:      return Draw_TInfo(x0, y, w, &D, &F);
		case TOUR_TAB_STANDINGS: return Draw_TStandings(x0, y, w, &D, dt);
		case TOUR_TAB_FIXTURES:  return Draw_TFixtures(x0, y, w, &D, &F, dt);
		case TOUR_TAB_PLAYOFFS:  return Draw_TPlayoffs(x0, y, w, &D, dt);
		default:                 return Draw_TTeams(x0, y, w, &D);
	}
}

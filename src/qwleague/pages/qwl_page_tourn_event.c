/*
QWLeague screen — TOURNAMENTS: one tournament — its frame (the head, the
phase track), and its STANDINGS (a row a team, after the ladder's), PLAYOFFS,
STATISTICS (the ladder's panel, qwl_page_stats.c) and TEAMS tabs. FIXTURES is
in qwl_page_tourn_rounds.c, INFORMATION in qwl_page_tourn_info.c
(qwl_page_tourn.h).
*/

#include "qwl_page_tourn.h"
#include "qwl_page_stats.h"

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

// ---------------------------------------------------------------------------
// STANDINGS

#define TS_ROW_H   WP(72)    // a team's row...
#define TS_ROW_GAP WP(7)
#define TS_PLACE_W WP(80)    // ...its place's plate...
#define TS_BADGE_W WP(86)    // ...its emblem's room, the emblem this tall
#define TS_BADGE_H WP(58)
#define TS_HEADS_H WP(30)    // the headings over the rows
#define TS_PIP     WP(26)    // a last-five chip
#define TS_COLS_K  0.56f     // the columns together at most this much of the row (a narrow screen squeezes them)

typedef enum { TS_PLAYED, TS_WL, TS_MAPS, TS_DIFF, TS_FRAGS, TS_FORM, TS_COLS } ts_col_t;
static const struct { const char *head; float w; } ts_cols[TS_COLS] = {   // w: of what they share
	{ "PLAYED", 90 }, { "W - L", 130 }, { "MAPS", 120 }, { "DIFF", 110 }, { "FRAGS", 120 }, { "LAST 5", 170 },
};

// A team's last results in the group stage as Draw_Form takes them, oldest
// first. One pass over the fixtures, the latest kept by round (a round's
// later fixtures first), newest first.
static void TS_Form(const qwl_tfixes_t *F, int team, char form[QWL_FORM_LEN + 1])
{
	char back[QWL_FORM_LEN];
	int rounds[QWL_FORM_LEN], n = 0, i, k;
	for (i = F->count - 1; i >= 0; i--) {
		const qwl_tfix_t *f = &F->items[i];
		if (f->round < 1 || strcmp(f->stage, "group") || !TourPlayed(f) || (f->t1.id != team && f->t2.id != team)) continue;
		k = 0;
		while (k < n && rounds[k] >= f->round) k++;           // its place among the kept...
		if (k >= QWL_FORM_LEN) continue;                      // ...none: older than all of them
		n = min(n + 1, QWL_FORM_LEN);                         // (full: the oldest falls off)
		memmove(rounds + k + 1, rounds + k, (size_t)(n - 1 - k) * sizeof(rounds[0]));
		memmove(back + k + 1, back + k, (size_t)(n - 1 - k));
		rounds[k] = f->round;
		back[k] = f->winner == team ? 'W' : f->winner ? 'L' : '-';
	}
	for (i = 0; i < n; i++) form[i] = back[n - 1 - i];
	form[n] = '\0';
}

static color_t TS_SignColor(int v)
{
	return v > 0 ? COL_WIN : v < 0 ? COL_LOSS : COL_FG_2;
}

// Column c's middle and width in a row ending at `right`, the columns `all` wide together.
static qwl_rect_t TS_Col(ts_col_t c, qwl_rect_t row, float all)
{
	float sum = 0, before = 0;
	int i;
	for (i = 0; i < TS_COLS; i++) {
		if (i < (int)c) before += ts_cols[i].w;
		sum += ts_cols[i].w;
	}
	return Rect(row.x + row.w - all + all * before / sum, row.y, all * ts_cols[c].w / sum, row.h);
}

static void TS_Row(qwl_rect_t row, const qwl_tstand_t *S, int i, const char *form, float cols)
{
	const qwl_tside_t *s = &S->rows[i].side;
	int rank = S->rows[i].rank > 0 ? S->rows[i].rank : i + 1, maps = S->rows[i].map_wins - S->rows[i].map_losses;
	int frags = S->rows[i].frags_for - S->rows[i].frags_against, hit = TourSolo(s) ? TourName(s->username) : -1;
	qbool me = TourMine(s), any = S->rows[i].frags_for || S->rows[i].frags_against;
	qwl_text_t n = TourSolo(s) ? TName(WP(30), COL_WHITE) : THead(WP(30), COL_WHITE), v = THead(WP(24), COL_FG);
	qwl_text_t sub = TLabel(WP(12.5f), me ? COL_ACCENT_HOT : COL_FG_DIM);
	float nx, room, top, sz;
	qwl_rect_t c;
	if (hit >= 0) UI_GrowBegin(hit, row);
	row = UI_SnapRect(row);
	nx = row.x + TS_PLACE_W + TS_BADGE_W + WP(12);
	room = row.x + row.w - cols - nx - WP(12);
	UI_Box(row, me ? COL_ROW_ME : hit >= 0 && UI_Hover() == hit ? COL_ROW_HOT : COL_ROW);
	UI_PanelLeft(row, TS_PLACE_W, RankColor(rank, COL_FG));
	UI_TextBox(Rect(row.x, row.y, TS_PLACE_W, row.h), THead(WP(35), COL_INK), HA_CENTER, VA_MIDDLE, va("%d", rank));
	Draw_TBadge(row.x + TS_PLACE_W + (TS_BADGE_W - Draw_TBadgeW(TS_BADGE_H, s)) / 2 + WP(4), row.y + row.h / 2, TS_BADGE_H, s);
	n.track = 0.02f; sub.track = 0.26f;
	n = TourFit(n, s->name, room, 0.6f);
	top = row.y + (row.h - UI_CapHeight(n) - WP(11) - UI_CapHeight(sub)) / 2;
	UI_TextFit(nx, top, n, room, s->name);
	UI_TextAt(nx, top + UI_CapHeight(n) + WP(11), sub, me ? "YOUR TEAM" : s->seed > 0 ? va("SEED %d", s->seed) : "");

	UI_TextBox(TS_Col(TS_PLAYED, row, cols), v, HA_CENTER, VA_MIDDLE, va("%d", S->rows[i].played));
	c = TS_Col(TS_WL, row, cols);
	Draw_RecordMid(c.x + c.w / 2, row.y + row.h / 2, WP(28), S->rows[i].wins, S->rows[i].losses);
	UI_TextBox(TS_Col(TS_MAPS, row, cols), v, HA_CENTER, VA_MIDDLE, va("%d - %d", S->rows[i].map_wins, S->rows[i].map_losses));
	v.color = TS_SignColor(maps);
	UI_TextBox(TS_Col(TS_DIFF, row, cols), v, HA_CENTER, VA_MIDDLE, va("%+d", maps));
	v.color = any ? TS_SignColor(frags) : COL_FG_FAINT;
	UI_TextBox(TS_Col(TS_FRAGS, row, cols), v, HA_CENTER, VA_MIDDLE, any ? va("%+d", frags) : "-");
	c = TS_Col(TS_FORM, row, cols);
	sz = min(TS_PIP, (c.w - WP(16)) / FormWidth(1));
	Draw_Form(c.x + (c.w - FormWidth(sz)) / 2, row.y + row.h / 2, sz, form);
	if (me) UI_NineSlice(row, QWL_RADIUS_SOFT, "rim-accent", 1.0f);
	if (hit >= 0) {
		UI_Region(hit, row);
		UI_GrowEnd();
	}
}

// The line between who goes through and who doesn't, its words in the middle. Its height.
static float TS_Cut(float x, float y, float w, int through)
{
	qwl_text_t t = TLabel(WP(15), COL_ACCENT_HOT);
	const char *s = va("TOP %d GO TO THE PLAYOFFS", through);
	float tw, h = WP(40), arm;
	t.track = 0.26f;
	tw = UI_TextWidth(t, s) + WP(38);
	arm = (w - tw) / 2;
	UI_TextBox(Rect(x, y, w, h), t, HA_CENTER, VA_MIDDLE, s);
	UI_Fill(Rect(x, y + h / 2 - 1, arm, 2), COL_ACCENT);
	UI_Fill(Rect(x + w - arm, y + h / 2 - 1, arm, 2), COL_ACCENT);
	return h + TS_ROW_GAP;
}

static float Draw_TStandings(float x0, float y, float w, const qwl_tdetail_t *D, const qwl_tfixes_t *F)
{
	static qwl_tstand_t S;   // (main thread: its copy of the snapshot)
	qwl_text_t h = TLabel(WP(13.5f), COL_FG_DIM);
	float cols = min(WP(865), w * TS_COLS_K), old;
	int i, cut;
	if (!D->div_count) {
		Draw_EmptyPanel(Rect(x0, y, w, EMPTY_NOTE_H), "NO STANDINGS YET", "They appear once the teams are drawn into divisions.", 0, NULL);
		return y + EMPTY_NOTE_H;
	}
	tour_div = bound(0, tour_div, D->div_count - 1);
	y = Draw_TDivs(x0, y, D);
	QWL_API_TStandings(tour_slug, D->divs[tour_div].id, &S);
	if (S.state != QWL_LADDER_READY && !S.count) {
		Draw_Fetch(Rect(x0, y, w, FETCH_PANEL_H), S.state, "STANDINGS", S.error);
		return y + FETCH_PANEL_H;
	}
	if (!S.count) {
		Draw_EmptyPanel(Rect(x0, y, w, EMPTY_NOTE_H), "NO TEAMS HERE YET", "The division's teams appear here once they're drawn.", 0, NULL);
		return y + EMPTY_NOTE_H;
	}
	cut = D->divs[tour_div].playoff_seeds;
	h.track = 0.18f;
	old = PushAlpha(TourIn(1, 0, 0.55f));
	UI_TextBox(Rect(x0, y, TS_PLACE_W, TS_HEADS_H), h, HA_CENTER, VA_TOP, "#");
	UI_TextBox(Rect(x0 + TS_PLACE_W + TS_BADGE_W + WP(12), y, WP(200), TS_HEADS_H), h, HA_LEFT, VA_TOP,
	           TourSolo(&S.rows[0].side) ? "PLAYER" : "CLAN");
	for (i = 0; i < TS_COLS; i++) UI_TextBox(TS_Col((ts_col_t)i, Rect(x0, y, w, TS_HEADS_H), cols), h, HA_CENTER, VA_TOP, ts_cols[i].head);
	PopAlpha(old);
	y += TS_HEADS_H;
	for (i = 0; i < S.count; i++) {
		char form[QWL_FORM_LEN + 1];
		float e = TourIn(2 + min(i, 12), 0.04f, 0.5f);
		TS_Form(F, S.rows[i].side.id, form);
		old = PushAlpha(e);
		if (i && i == cut) y += TS_Cut(x0, y, w, cut);
		TS_Row(Rect(x0 + WP(40) * (1 - e), y, w, TS_ROW_H), &S, i, form, cols);
		PopAlpha(old);
		y += TS_ROW_H + TS_ROW_GAP;
	}
	UI_TextAt(x0, y + WP(12), TBody(WP(14), COL_FG_DIM), "Ranked by wins, then map difference, head-to-head and frag difference.");
	return y + WP(30);
}

// ---------------------------------------------------------------------------
// PLAYOFFS

#define PO_BOX_W   WP(470)   // a match's box at most...
#define PO_BOX_H   WP(120)
#define PO_BOX_GAP WP(32)    // ...and the next one under it, apart
#define PO_JOIN_W  WP(56)    // the lines between two rounds, at least
#define PO_HEAD_H  WP(60)    // the rounds' names over them
#define PO_CHAMP   WP(220)   // the champion's card, square

// The line from a match (its box's end at (x0, y0)) to its next round's (its start at (x1, y1)).
static void PO_Join(float x0, float y0, float x1, float y1, qbool decided)
{
	color_t c = decided ? TourHue(tour_slug, 220) : QWL_RGB(HEX_WHITE, 40);
	float t = decided ? 2.5f : 1.5f, mx = (x0 + x1) / 2;
	UI_Fill(Rect(x0, y0, mx - x0, t), c);
	UI_Fill(Rect(mx, min(y0, y1), t, fabsf(y1 - y0)), c);
	UI_Fill(Rect(mx, y1, x1 - mx, t), c);
}

// A match: its sides, one over the other, and the maps each took.
static void PO_Match(qwl_rect_t b, const qwl_tfix_t *f)
{
	qbool fin = TourPlayed(f), any = fin || !strcmp(f->status, "live");
	int s;
	UI_Box(b, TourMySide(f) ? COL_ROW_ME : COL_ROW);
	for (s = 0; s < 2; s++) {
		const qwl_tside_t *sd = s ? &f->t2 : &f->t1;
		qbool won = fin && f->winner == sd->id && sd->id;
		float ry = b.y + s * b.h / 2;
		if (s) UI_Fill(Rect(b.x, ry, b.w, 1), COL_RULE_FAINT);
		Draw_TSide(b.x + WP(12), ry + b.h / 4, b.w - WP(64), sd, false, won, WP(25));
		UI_TextBox(Rect(b.x, ry, b.w - WP(16), b.h / 2), THead(WP(32), won ? COL_WIN : COL_FG_DIM), HA_RIGHT, VA_MIDDLE,
		           any ? va("%d", s ? f->t2_maps : f->t1_maps) : "-");
	}
}

// The champion in c, gold; ch NULL: not yet.
static void PO_Champion(qwl_rect_t c, const qwl_tside_t *ch)
{
	color_t gold = COL_GOLD;
	qwl_text_t k = TLabel(WP(13), gold), n = THead(WP(27), COL_WHITE);
	float mid = c.x + c.w / 2, room = c.w - WP(20);
	k.track = 0.4f;
	UI_PicTint(Rect(c.x - WP(80), c.y - WP(80), c.w + WP(160), c.h + WP(160)), "glow-white", gold, ch ? 0.2f : 0.06f);
	if (ch) UI_PicTint(Rect(mid - WP(70), c.y - WP(160), WP(140), WP(260)), "relic-beam", gold,
	                   0.45f + 0.15f * (float)sin(UI_AnimTime() * 1.5));
	UI_NineSlice(c, WP(14), "rr-ink", 0.85f);
	UI_NineSliceTint(c, WP(14), "rim-white", gold, ch ? 0.6f : 0.2f);
	UI_TextBox(Rect(c.x, c.y + WP(22), c.w, 0), k, HA_CENTER, VA_TOP, "CHAMPION");
	if (!ch) {
		UI_TextBox(Rect(c.x, c.y + WP(96), c.w, 0), THead(WP(26), COL_FG_FAINT), HA_CENTER, VA_TOP, "?");
		UI_TextBox(Rect(c.x, c.y + WP(150), c.w, 0), TBody(WP(15), COL_FG_DIM), HA_CENTER, VA_TOP, "To be decided");
		return;
	}
	Draw_Banner(Rect(mid - WP(40), c.y + WP(46), WP(80), WP(90)), ch->name, ch->team, ch->topcolor, ch->bottomcolor, 0.3f);
	UI_TextBox(Rect(c.x + WP(10), c.y + WP(150), room, 0), TourFit(n, ch->name, room, 0.6f), HA_CENTER, VA_TOP, ch->name);
	UI_PicTint(Rect(mid - WP(8), c.y + WP(186), WP(16), WP(16)), "icon-star-fill", gold, 1.0f);
}

// The rounds' names, colw apart, under the bracket's own.
static void PO_Heads(float x0, float y, float colw, const qwl_tbracket_t *B)
{
	qwl_text_t t = THead(WP(24), COL_FG_2);
	int rd;
	t.track = 0.08f;
	UI_TextAt(x0, y, TLabel(WP(12.5f), COL_ACCENT), B->tree_name[0] ? B->tree_name : "PLAYOFFS");
	for (rd = 0; rd < B->rounds; rd++) {
		int left = B->rounds - rd;
		UI_TextAt(x0 + rd * colw, y + WP(24), t,
		          left == 1 ? "FINAL" : left == 2 ? "SEMIFINALS" : left == 3 ? "QUARTERFINALS" : va("ROUND %d", rd + 1));
	}
}

// The bracket: a column per round, matches joined to the next by lines,
// the champion at the end.
static float Draw_TPlayoffs(float x0, float y, float w, const qwl_tdetail_t *D)
{
	static qwl_tbracket_t B;   // (main thread: its copy of the snapshot)
	const qwl_tfix_t *fin;
	float colw, boxw, top, h, old;
	int rd, i;
	if (!D->div_count) return y;
	tour_div = bound(0, tour_div, D->div_count - 1);
	y = Draw_TDivs(x0, y, D);
	QWL_API_TBracket(tour_slug, D->divs[tour_div].id, &B);
	if (!B.rounds && B.state != QWL_LADDER_READY) {
		Draw_Fetch(Rect(x0, y, w, FETCH_PANEL_H), B.state, "THE BRACKET", B.error);
		return y + FETCH_PANEL_H;
	}
	if (!B.rounds) {
		Draw_EmptyPanel(Rect(x0, y, w, EMPTY_NOTE_H), "NO PLAYOFFS YET", "The bracket appears once the group stage is done.", 0, NULL);
		return y + EMPTY_NOTE_H;
	}
	colw = (w - PO_CHAMP - WP(40)) / B.rounds;
	boxw = min(PO_BOX_W, colw - PO_JOIN_W);
	h = max(1, B.per_round[0]) * (PO_BOX_H + PO_BOX_GAP);
	h = max(h, PO_CHAMP + WP(40));
	top = y + PO_HEAD_H;
	PO_Heads(x0, y, colw, &B);
	for (rd = 0; rd < B.rounds; rd++) {
		float slot = h / max(1, B.per_round[rd]), bx = x0 + rd * colw;
		for (i = 0; i < B.per_round[rd]; i++) {
			float by = top + slot * i + (slot - PO_BOX_H) / 2, e = TourIn(1 + rd * 2 + i, 0.05f, 0.6f);
			old = PushAlpha(e);
			if (rd + 1 < B.rounds) {
				float next = h / max(1, B.per_round[rd + 1]);
				PO_Join(bx + boxw, by + PO_BOX_H / 2, bx + colw, top + next * (i / 2) + next / 2, TourPlayed(&B.m[rd][i]));
			}
			PO_Match(Rect(bx + WP(14) * (1 - e), by, boxw, PO_BOX_H), &B.m[rd][i]);
			PopAlpha(old);
		}
	}
	fin = B.per_round[B.rounds - 1] ? &B.m[B.rounds - 1][0] : NULL;
	old = PushAlpha(TourIn(2 + B.rounds * 2, 0.05f, 0.8f));
	PO_Champion(Rect(x0 + B.rounds * colw + WP(20), top + h / 2 - PO_CHAMP / 2, PO_CHAMP, PO_CHAMP),
	            !fin || !TourPlayed(fin) || !fin->winner ? NULL : fin->winner == fin->t1.id ? &fin->t1 : &fin->t2);
	PopAlpha(old);
	return top + h + WP(20);
}

// ---------------------------------------------------------------------------
// STATISTICS

static float Draw_TStatistics(float x0, float y, float w, const qwl_tdetail_t *D)
{
	const char *labels[QWL_TDIV_MAX + 1] = { "ALL" };
	qwl_pickrow_t p = { labels, 0, 0, HIT_TO_SDIV0, false };
	qwl_stats_of_t of = { NULL };
	float cats = StatsPanel_CategoriesWidth(TOUR_PICK_H), x = x0;
	int i, divs = min(D->div_count, QWL_TDIV_MAX);
	tour_stat_div = divs < 2 ? 0 : bound(0, tour_stat_div, divs);
	for (i = 0; i < divs; i++) labels[1 + i] = D->divs[i].name;
	p.n = divs < 2 ? 0 : divs + 1;
	p.sel = tour_stat_div;
	if (p.n) {   // the divisions on the left, the categories on the right (no room: under them)
		float used = UI_PickRow(x0, y, TOUR_PICK_H, &p);
		if (used + WP(30) + cats > w) y += TOUR_PICK_H + WP(10);
		else x = x0 + w - cats;
	}
	StatsPanel_Categories(x, y, TOUR_PICK_H, p.n > 0);
	of.slug = tour_slug;
	of.division = tour_stat_div ? D->divs[tour_stat_div - 1].id : 0;
	return StatsPanel_Draw(x0, y + TOUR_PICK_H + TOUR_PICK_GAP, w, &of);
}

// ---------------------------------------------------------------------------
// TEAMS

#define TT_HEAD_H  WP(103)   // a team's card: its head...
#define TT_BADGE_H WP(80)
#define TT_FACE    WP(54)    // ...a player's portrait in its roster...
#define TT_ACROSS  3         // ...so many across...
#define TT_PAD     WP(23)
#define TT_LINE    WP(70)    // ...a line of them
#define TT_GAP     WP(16)    // the cards apart

// How tall team t's card is (a 1on1's player: the head alone).
static float TT_Height(const qwl_tteams_t *T, int t)
{
	if (TourSolo(&T->teams[t].side)) return TT_HEAD_H;
	return TT_HEAD_H + TT_PAD + max(1, (T->teams[t].roster_n + TT_ACROSS - 1) / TT_ACROSS) * TT_LINE + TT_PAD - (TT_LINE - TT_FACE);
}

// Its record in the standings S, drawn to `right`; nothing while it isn't in them.
static void TT_Record(float right, float cy, const qwl_tstand_t *S, int team)
{
	int i;
	for (i = 0; i < S->count; i++) {
		if (S->rows[i].side.id == team) {
			Draw_Record(right, cy, WP(31), S->rows[i].wins, S->rows[i].losses);
			return;
		}
	}
}

static void TT_Player(qwl_rect_t r, const qwl_tteams_t *T, int t, int k)
{
	const char *who = T->teams[t].roster[k];
	int hit = TourName(who);
	qbool captain = T->teams[t].captain == k;
	qwl_text_t n = TName(WP(27), hit >= 0 && UI_Hover() == hit ? COL_ACCENT_HOT : COL_WHITE), c = TLabel(WP(11.5f), COL_GOLD);
	float x = r.x + TT_FACE + WP(14), room = r.w - TT_FACE - WP(20), top;
	c.track = 0.2f;
	n = TourFit(n, who, room, 0.6f);
	top = r.y + (TT_FACE - UI_CapHeight(n) - (captain ? WP(9) + UI_CapHeight(c) : 0)) / 2;
	UI_AvatarSquare(Rect(r.x, r.y, TT_FACE, TT_FACE), T->teams[t].avatars[k], 1.0f);
	UI_TextFit(x, top, n, room, who);
	if (captain) UI_TextAt(x, top + UI_CapHeight(n) + WP(9), c, "CAPTAIN");
	if (hit >= 0) UI_Region(hit, Rect(r.x, r.y, r.w, TT_FACE));
}

// Team t's card: its head (emblem, name, seed and division, its record in S), its roster.
static void TT_Card(qwl_rect_t r, const qwl_tteams_t *T, int t, const qwl_tdetail_t *D, const qwl_tstand_t *S)
{
	const qwl_tside_t *s = &T->teams[t].side;
	qbool solo = TourSolo(s), me = TourMine(s);
	int hit = solo ? TourName(s->username) : -1, d, k;
	qwl_text_t n = solo ? TName(WP(40), COL_WHITE) : THead(WP(40), COL_WHITE), sub = TLabel(WP(14), COL_FG_DIM);
	const char *div = "", *seed = s->seed > 0 ? va("SEED %d", s->seed) : "";
	float nx = r.x + TT_PAD + Draw_TBadgeW(TT_BADGE_H, s) + WP(21), room = r.x + r.w - WP(120) - nx;
	float cw = (r.w - 2 * TT_PAD) / TT_ACROSS, top;
	qwl_rect_t head = Rect(r.x + 1, r.y + 1, r.w - 2, TT_HEAD_H - 1);
	for (d = 0; d < D->div_count; d++) if (D->divs[d].id == s->division_id) div = D->divs[d].name;
	if (hit >= 0) UI_GrowBegin(hit, r);
	UI_Box(r, me ? COL_ROW_ME : COL_ROW);
	if (!me) {   // the head a step lighter, its round corners the card's
		UI_ClipBegin(head);
		UI_Card(Rect(head.x, head.y, head.w, solo ? head.h - 1 : head.h + 2 * QWL_RADIUS_SOFT),
		        hit >= 0 && UI_Hover() == hit ? COL_ROW_HOT : COL_ROW_TOP);
		UI_ClipEnd();
	}
	Draw_TBadge(r.x + TT_PAD, r.y + TT_HEAD_H / 2, TT_BADGE_H, s);
	n.track = 0.02f; sub.track = 0.26f;
	n = TourFit(n, s->name, room, 0.55f);
	top = r.y + (TT_HEAD_H - UI_CapHeight(n) - WP(13) - UI_CapHeight(sub)) / 2;
	UI_TextFit(nx, top, n, room, s->name);
	UI_TextFit(nx, top + UI_CapHeight(n) + WP(13), sub, room, va("%s%s%s", seed, seed[0] && div[0] ? "  -  " : "", div));
	TT_Record(r.x + r.w - TT_PAD, r.y + TT_HEAD_H / 2, S, s->id);
	for (k = 0; !solo && k < T->teams[t].roster_n; k++)
		TT_Player(Rect(r.x + TT_PAD + (k % TT_ACROSS) * cw, r.y + TT_HEAD_H + TT_PAD + (k / TT_ACROSS) * TT_LINE, cw, TT_LINE), T, t, k);
	if (!solo && !T->teams[t].roster_n)
		UI_TextBox(Rect(r.x + TT_PAD, r.y + TT_HEAD_H + TT_PAD, r.w, TT_FACE), TBody(WP(15), COL_FG_DIM), HA_LEFT, VA_MIDDLE,
		           "No players named yet.");
	if (me) UI_NineSlice(r, QWL_RADIUS_SOFT, "rim-accent", 1.0f);
	if (hit >= 0) {
		UI_Region(hit, r);
		UI_GrowEnd();
	}
}

static float Draw_TTeams(float x0, float y, float w, const qwl_tdetail_t *D)
{
	static qwl_tteams_t T;   // (main thread: their copies of the snapshots)
	static qwl_tstand_t S;
	int pick[QWL_TTEAM_MAX], i, n = 0, div_id = 0;
	float cw = (w - TT_GAP) / 2;
	qbool drawn = false;   // the teams are drawn into divisions: a division at a time
	QWL_API_TTeams(tour_slug, &T);
	if (T.state != QWL_LADDER_READY && !T.count) {
		Draw_Fetch(Rect(x0, y, w, FETCH_PANEL_H), T.state, "TEAMS", T.error);
		return y + FETCH_PANEL_H;
	}
	for (i = 0; i < T.count; i++) drawn |= T.teams[i].side.division_id > 0;
	if (drawn && D->div_count) {
		tour_div = bound(0, tour_div, D->div_count - 1);
		y = Draw_TDivs(x0, y, D);
		div_id = D->divs[tour_div].id;
		QWL_API_TStandings(tour_slug, div_id, &S);
	}
	for (i = 0; i < T.count; i++) if (!div_id || T.teams[i].side.division_id == div_id) pick[n++] = i;
	if (!n) {
		Draw_EmptyPanel(Rect(x0, y, w, EMPTY_NOTE_H), "NO TEAMS YET", "They appear here as they sign up.", 0, NULL);
		return y + EMPTY_NOTE_H;
	}
	for (i = 0; i < n; i += 2) {   // two a row, the row as tall as the taller
		float h = TT_Height(&T, pick[i]), e = TourIn(1 + min(i, 12), 0.04f, 0.6f), old;
		if (i + 1 < n) h = max(h, TT_Height(&T, pick[i + 1]));
		if (y < CH && y + h > 0) {
			old = PushAlpha(e);
			TT_Card(Rect(x0, y + WP(12) * (1 - e), cw, h), &T, pick[i], D, &S);
			if (i + 1 < n) TT_Card(Rect(x0 + cw + TT_GAP, y + WP(12) * (1 - e), cw, h), &T, pick[i + 1], D, &S);
			PopAlpha(old);
		}
		y += h + TT_GAP;
	}
	return y;
}

// ---------------------------------------------------------------------------
// the frame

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
		qbool fin = TourPlayed(&F->items[i]);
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

#define TH_FULL_H WP(430)   // the head: full, on INFORMATION...
#define TH_FOLD_H WP(137)   // ...and folded, on the rest

// What it is, in a line: the mode, where, how many teams, how long its matches.
static const char *TH_What(const qwl_tdetail_t *D)
{
	return va("%s   -   %s   -   %d TEAMS   -   BO%d / BO%d", UI_Upper(D->t.mode), TourRegionName(D->t.region), D->t.team_count,
	          max(1, D->t.bestof_group), max(1, D->t.bestof_playoff));
}

// The folded head's words: how it stands, its name on one line, what it is.
static void TH_Strip(float x0, float top, float w, const qwl_tdetail_t *D)
{
	qwl_text_t t = THead(WP(61), COL_WHITE), sub = TLabel(WP(13.5f), COL_FG_2);
	float room = w * 0.66f, y = top + WP(34);
	t.track = 0.02f; sub.track = 0.28f;
	t = TourFit(t, D->t.name, room, 0.5f);
	Draw_TourStatus(x0, y, WP(22), D->t.status);
	y += WP(22) + WP(15);
	UI_TextFit(x0, y + (UI_CapHeight(THead(WP(61), COL_WHITE)) - UI_CapHeight(t)) / 2, t, room, D->t.name);
	UI_TextFit(x0, y + UI_CapHeight(THead(WP(61), COL_WHITE)) + WP(15), sub, room, TH_What(D));
}

// The head: the event's key art full bleed, its lockup on the left, the
// countdown on the right, the phase track along the foot. Full on
// INFORMATION; on the other sections it folds to a strip (Overwatch keeps
// the big presentation for a place's landing view), so what they change
// starts under the top bar — easing between the two as the section changes.
// Where it ends.
static float Draw_TourHead(float x0, float y, float w, float dt, const qwl_tdetail_t *D, const qwl_tfixes_t *F)
{
	float h, top = y - WP(26), e = TourHeadIn(0, 0, 0.8f), old = PushAlpha(e), lx = x0, ly = top + WP(56), hk, full;
	const char *says = "";
	double when;
	qwl_text_t sub = TLabel(WP(13.5f), COL_FG_2);
	tev_head_k += ((tour_tab == TOUR_TAB_INFO ? 1.0f : 0.0f) - tev_head_k) * min(1.0f, dt * 9);
	hk = tev_head_k;
	h = TH_FOLD_H + (TH_FULL_H - TH_FOLD_H) * hk;
	full = Clamp01(hk * 2 - 1);   // the big lockup and the track: gone in the fold's first half, the strip's title in over its second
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
	if (full > 0) {
		qwl_lockup_t L = { 0 };
		float o2 = PushAlpha(e * full);
		Draw_TourStatus(lx, ly, WP(22), D->t.status);
		L.x = lx; L.y = ly + WP(46); L.w = w * 0.62f; L.name = D->t.name; L.slug = D->t.slug; L.big = WP(44) + WP(18) * hk;
		L.t = (float)min(UI_Now() - tour_t0, (double)PageClock() + 1);
		ly = Draw_TourLockup(&L) + WP(24);
		UI_TextAt(lx, ly, sub, TH_What(D));
		UI_TextAt(lx, ly + WP(26), TBody(WP(16), COL_FG_DIM),  TourDates(&D->t));
		PopAlpha(o2);
	}
	else {
		float o2 = PushAlpha(e * Clamp01(1 - hk * 2));
		TH_Strip(x0, top, w, D);
		PopAlpha(o2);
	}
	when = TourCountsTo(&D->t, &says);
	if (when > 0) {
		float tw = WP(68), cxx = x0 + w - (4 * tw + 3 * tw * 0.16f) / 2, cy0 = top + WP(42) + WP(108) * hk;
		qwl_text_t k = TLabel(WP(12), COL_FG_DIM);
		k.track = 0.3f;
		UI_TextBox(Rect(cxx - WP(200), cy0 - WP(4), WP(400), 0), k, HA_CENTER, VA_TOP, says);
		Draw_CountTiles(QWL_COUNT_HEAD, cxx, cy0 + WP(18), when, tw, WP(68));
	}
	if (full > 0) {   // the phase track: the full head's. It stays put while the
		// head folds over it (cut at the head's foot)
		float o2 = PushAlpha(e * EaseOutCubic(full));
		UI_ClipBegin(Rect(-qwl_ui.ox, top, CW, h));
		Draw_TPhaseTrack(Rect(x0, top + TH_FULL_H - WP(106), w, WP(96)), D, F);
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
		case TOUR_TAB_STANDINGS: return Draw_TStandings(x0, y, w, &D, &F);
		case TOUR_TAB_FIXTURES:  return Draw_TFixtures(Rect(x0, y, w, 0), &D, &F, dt);
		case TOUR_TAB_PLAYOFFS:  return Draw_TPlayoffs(x0, y, w, &D);
		case TOUR_TAB_STATS:     return Draw_TStatistics(x0, y, w, &D);
		default:                 return Draw_TTeams(x0, y, w, &D);
	}
}

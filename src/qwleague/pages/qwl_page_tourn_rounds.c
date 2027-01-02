/*
QWLeague screen — TOURNAMENTS: a tournament's FIXTURES tab: the group
stage's rounds along the top, the one on now picked till another is; under
them that round's matches, a row each (INFORMATION's YOUR MATCHES are the
same rows): how it stands at its left, the two sides facing off, the score
between, and at its end what there is to do — your own match's actions
(qwl_page_tourn_play.c), the stream of one on now, a played one's report.
Its siblings: qwl_page_tourn.h.
*/

#include "qwl_page_tourn.h"
#include "qwl_match.h"

#define FX_STATE_W  WP(236)   // a row: how it stands...
#define FX_MID_W    WP(190)   // ...the score, between the sides...
#define FX_CELL_W   WP(222)   // ...the cell at its end...
#define FX_BADGE_H  WP(80)    // ...a side's emblem...
#define FX_BADGE_GAP WP(23)   // ...and its name beside it...
#define FX_NAME_PX  WP(37)    // ...this big, down to this much of it for a long one
#define FX_NAME_LEAST 0.6f
#define RD_SHOWN    12        // the rounds in the strip at once (more: the ones round the picked one)
#define RD_H        WP(84)    // ...a tile...
#define RD_GAP      WP(9)
#define RD_W        WP(260)   // ...this wide at most
#define RD_STAND    WP(6)     // ...the picked one standing out of the row by this much

TRANSIENT static char tf_stream[QWL_TFIX_MAX][96];   // a row's stream (its game's on now), "" none
TRANSIENT static qwl_glide_t tf_round_glide;         // the picked round's tile

qbool TourPlayed(const qwl_tfix_t *f)
{
	return !strcmp(f->status, "finished") || !strcmp(f->status, "forfeit");
}

float Draw_TDivs(float x, float y, const qwl_tdetail_t *D)
{
	const char *labels[QWL_TDIV_MAX];
	qwl_pickrow_t p = { labels, 0, tour_div, HIT_TO_DIV0, false };
	int i;
	p.n = min(D->div_count, QWL_TDIV_MAX);
	if (p.n < 2) return y;
	for (i = 0; i < p.n; i++) labels[i] = D->divs[i].name;
	UI_PickRow(x, y, TOUR_PICK_H, &p);
	return y + TOUR_PICK_H + TOUR_PICK_GAP;
}

// ---------------------------------------------------------------------------
// a fixture's row

// How it stands, in two lines: the first in *c.
static void TF_State(const qwl_tfix_t *f, const qwl_live_t *g, const char *line[2], color_t *c)
{
	qwl_taction_t a = TourActionFor(f);
	const char *by = f->deadline > 0 ? va("PLAY BY %s", FmtDate(f->deadline, "%b %d")) : "NO DATE YET";
	int maps = f->t1_maps + f->t2_maps;
	*c = TourMySide(f) ? COL_WHITE : COL_FG_2;
	line[0] = TourMySide(f) ? "YOUR MATCH" : "NOT SCHEDULED";
	line[1] = by;
	if (TourPlayed(f)) {
		qbool given = !strcmp(f->status, "forfeit");   // (its maps were given, not played)
		*c = COL_FG_2;
		line[0] = given ? "FORFEIT" : "FINAL";
		line[1] = maps && !given ? va("%d MAP%s PLAYED", maps, maps == 1 ? "" : "S") : "";
	}
	else if (!strcmp(f->status, "live")) {
		*c = UI_Pulse(QWL_HEX_ACCENT_HOT, 160);
		line[0] = "LIVE NOW";
		line[1] = g ? va("MAP %d  -  %s", g->map_index + 1, UI_Upper(g->map))
		          : a == TA_JOIN ? "THE LOBBY IS OPEN" : a == TA_IN ? "YOU'RE IN THE LOBBY" : "";
	}
	else if (f->challenge.id) {
		const char *when = FmtDate(f->challenge.kickoff, "%a %d %b  %H:%M");
		if (a == TA_SCHEDULED && !TourMySide(f)) line[0] = "SCHEDULED";
		else if (a == TA_SENT) line[0] = "WAITING ON THEM";
		else if (a == TA_RESPOND) line[0] = "YOU'RE CHALLENGED";
		if (a != TA_NONE) line[1] = when;
	}
}

// A side in r: its emblem toward the score (the left side's at r's right
// end), its name outside it; the loser's dim.
static void TF_Side(qwl_rect_t r, const qwl_tside_t *s, qbool left, qbool dim)
{
	float edge = left ? r.x + r.w : r.x, cy = r.y + r.h / 2, room = r.w;
	qwl_text_t t = THead(FX_NAME_PX, !s->name[0] ? COL_FG_FAINT : dim ? COL_FG_DIM : COL_WHITE);
	const char *name = s->name[0] ? s->name : "TBD";
	float bw = s->name[0] ? Draw_TBadgeW(FX_BADGE_H, s) : 0, nw, x;
	t.track = 0.02f;
	room -= bw + FX_BADGE_GAP;
	t = TourFit(t, name, room, FX_NAME_LEAST);
	nw = UI_TextWidth(t, name);
	nw = min(nw, room);
	if (bw > 0) Draw_TBadge(left ? edge - bw : edge, cy, FX_BADGE_H, s);
	x = left ? edge - bw - FX_BADGE_GAP - nw : edge + bw + FX_BADGE_GAP;
	UI_TextFit(x, cy - UI_CapHeight(t) / 2, t, nw + 1, name);
}

// The score in the maps each took (on now: the game's own count), else VS.
static void TF_Score(float cx, float cy, const qwl_tfix_t *f, const qwl_live_t *g, qbool swap)
{
	int a = f->t1_maps, b = f->t2_maps;
	if (g) { a = g->score[swap ? 1 : 0]; b = g->score[swap ? 0 : 1]; }
	if (g || TourPlayed(f) || !strcmp(f->status, "live")) {
		qwl_score_look_t L = { THead(WP(54), COL_WHITE), THead(WP(40), COL_FG_DIM), "-", WP(16), 0 };
		Draw_SeriesScore(Rect(cx, cy, 0, 0), a, b, SeriesLead(a, b), SeriesLead(b, a), &L);
	}
	else UI_TextBox(Rect(cx - FX_MID_W / 2, cy, FX_MID_W, 0), THead(WP(35), COL_FG_DIM), HA_CENTER, VA_MIDDLE, "VS");
}

// The cell at its end: what it offers you, else its stream, else its report
// (the row's own region: all of it opens that).
static void TF_Cell(qwl_rect_t cell, const qwl_tfix_t *f, const qwl_live_t *g, int slot)
{
	qwl_cellbtn_t watch = { COL_ACCENT, COL_WHITE, 0.82f, WP(19), "icon-play", NULL, "WATCH" };
	qwl_cellbtn_t report = { COL_SURFACE_3, COL_FG_2, 0, WP(19), NULL, NULL, "MATCH REPORT" };
	tf_stream[slot][0] = '\0';
	if (Draw_TActCell(cell, f, slot)) return;
	if (g && g->id > 0 && g->qtv[0]) {   // (an example's stream is made up)
		strlcpy(tf_stream[slot], g->qtv, sizeof(tf_stream[slot]));
		UI_CellButton(HIT_TO_WATCH0 + slot, cell, cell, &watch);
		return;
	}
	UI_CellShade(cell, cell, COL_BLACK, 0.3f);
	if (f->match_id > 0) UI_CellButton(HIT_TO_FIX0 + slot, cell, cell, &report);
}

void Draw_TFixRow(qwl_rect_t r, const qwl_tfix_t *f, int idx)
{
	int slot = idx % QWL_TFIX_MAX, hid = HIT_TO_FIX0 + slot;
	qbool swap = false, over = TourPlayed(f) && f->winner, mine = TourMySide(f) != 0, opens = f->match_id > 0;
	const qwl_live_t *g = !strcmp(f->status, "live") ? Live_GameOf(f->t1.name, f->t2.name, &swap) : NULL;
	qwl_text_t t1 = THead(WP(22), COL_FG_2), t2 = THead(WP(17), COL_FG_DIM);
	const char *line[2];
	float cx, cy, room;
	tour_fix_match[slot] = f->match_id;
	if (opens) {
		UI_Region(hid, r);
		UI_GrowBegin(hid, r);
	}
	r = UI_SnapRect(r);
	cx = r.x + FX_STATE_W + (r.w - FX_STATE_W - FX_CELL_W) / 2;
	cy = r.y + r.h / 2;
	room = (r.w - FX_STATE_W - FX_CELL_W - FX_MID_W) / 2 - WP(10);
	UI_Box(r, mine ? COL_ROW_ME : opens && UI_Hover() == hid ? COL_ROW_HOT : COL_ROW);

	TF_State(f, g, line, &t1.color);
	t1.track = t2.track = 0.04f;
	UI_TextFit(r.x + WP(30), line[1][0] ? cy - UI_CapHeight(t1) - WP(6) : cy - UI_CapHeight(t1) / 2, t1, FX_STATE_W - WP(40), line[0]);
	UI_TextFit(r.x + WP(30), cy + WP(6), t2, FX_STATE_W - WP(40), line[1]);

	TF_Side(Rect(cx - FX_MID_W / 2 - room, r.y, room, r.h), &f->t1, true, over && f->winner != f->t1.id);
	TF_Side(Rect(cx + FX_MID_W / 2, r.y, room, r.h), &f->t2, false, over && f->winner != f->t2.id);
	TF_Score(cx, cy, f, g, swap);
	TF_Cell(Rect(r.x + r.w - FX_CELL_W, r.y, FX_CELL_W, r.h), f, g, slot);
	if (mine) UI_NineSlice(r, QWL_RADIUS_SOFT, "rim-accent", 1.0f);
	if (opens) UI_GrowEnd();
}

// ---------------------------------------------------------------------------
// the rounds

typedef struct { int n, played, live; double deadline; } tf_round_t;   // a round's matches; the last day to play them (0: none said)

// The division's rounds, by number (R[1]..): how many there are.
static int TF_Rounds(const qwl_tfixes_t *F, int div_id, tf_round_t R[TOUR_ROUNDS_MAX + 1])
{
	int i, last = 0;
	memset(R, 0, (TOUR_ROUNDS_MAX + 1) * sizeof(R[0]));
	for (i = 0; i < F->count; i++) {
		const qwl_tfix_t *f = &F->items[i];
		int r = f->round;
		if (strcmp(f->stage, "group") || (div_id && f->division_id != div_id) || r < 1 || r > TOUR_ROUNDS_MAX) continue;
		R[r].n++;
		R[r].played += TourPlayed(f);
		R[r].live += !strcmp(f->status, "live");
		R[r].deadline = max(R[r].deadline, f->deadline);
		last = max(last, r);
	}
	return last;
}

// The round on now: the first with a match still to play (none: the last).
static int TF_RoundNow(const tf_round_t *R, int last)
{
	int r;
	for (r = 1; r <= last; r++) if (R[r].played < R[r].n) return r;
	return last;
}

static const char *TF_RoundSays(const tf_round_t *R)
{
	if (R->live) return "LIVE NOW";
	if (R->played == R->n) return "ALL PLAYED";
	if (R->played) return va("%d OF %d PLAYED", R->played, R->n);
	return R->deadline > 0 ? va("BY %s", FmtDate(R->deadline, "%b %d")) : R->n == 1 ? "1 MATCH" : va("%d MATCHES", R->n);
}

// The strip of rounds, a tile each, `now` the one picked: an accent tile
// standing out of the row, gliding to the next one picked. Where it ends.
static float TF_Strip(qwl_rect_t bar, const tf_round_t *R, int last, int now, float dt)
{
	int shown = min(last, RD_SHOWN), first = bound(1, now - RD_SHOWN / 2, last - shown + 1), i;
	float tw = (bar.w - RD_GAP * (shown - 1)) / shown;
	tw = min(tw, RD_W);
	for (i = 0; i < shown; i++) {
		qwl_rect_t t = Rect(bar.x + i * (tw + RD_GAP), bar.y, tw, bar.h);
		int id = HIT_TO_ROUND0 + first + i;
		UI_GrowBegin(id, t);
		UI_Box(t, ColorMix(COL_ROW, COL_ROW_HOT, UI_HoverK(id)));
		UI_Region(id, t);
		UI_GrowEnd();
	}
	UI_Glide(&tf_round_glide, (now - first) * (tw + RD_GAP), tw, dt, 16.0f);
	UI_Card(Rect(bar.x + tf_round_glide.x - RD_STAND / 2, bar.y - RD_STAND, tf_round_glide.w + RD_STAND, bar.h + 2 * RD_STAND), COL_ACCENT);
	for (i = 0; i < shown; i++) {
		qwl_rect_t t = Rect(bar.x + i * (tw + RD_GAP), bar.y, tw, bar.h);
		const tf_round_t *rd = &R[first + i];
		qbool on = first + i == now;
		qwl_text_t n = THead(WP(29), on || UI_Hover() == HIT_TO_ROUND0 + first + i ? COL_WHITE : rd->played == rd->n ? COL_FG_2 : COL_FG);
		qwl_text_t s = TLabel(WP(12.5f), on ? COL_WHITE : rd->live ? COL_ACCENT_HOT : COL_FG_DIM);
		const char *name = va("ROUND %d", first + i), *says = TF_RoundSays(rd);
		float y = t.y + (t.h - UI_CapHeight(n) - WP(12) - UI_CapHeight(s)) / 2;
		s.track = 0.16f;
		n = TourFit(n, name, t.w - WP(12), 0.6f);
		s = TourFit(s, says, t.w - WP(12), 0.7f);
		UI_TextBox(Rect(t.x, y, t.w, 0), n, HA_CENTER, VA_TOP, name);
		UI_TextBox(Rect(t.x, t.y + t.h - (y - t.y) - UI_CapHeight(s), t.w, 0), s, HA_CENTER, VA_TOP, says);
	}
	return bar.y + bar.h + WP(26);
}

float Draw_TFixtures(qwl_rect_t at, const qwl_tdetail_t *D, const qwl_tfixes_t *F, float dt)
{
	tf_round_t R[TOUR_ROUNDS_MAX + 1];
	int i, last, now, div_id, k = 0;
	float x0 = at.x, y = at.y, w = at.w, old;
	tour_div = bound(0, tour_div, max(0, D->div_count - 1));
	y = Draw_TDivs(x0, y, D);
	if (F->state != QWL_LADDER_READY && !F->count) {
		Draw_Fetch(Rect(x0, y, w, FETCH_PANEL_H), F->state, "FIXTURES", F->error);
		return y + FETCH_PANEL_H;
	}
	div_id = D->div_count ? D->divs[tour_div].id : 0;
	last = TF_Rounds(F, div_id, R);
	old = PushAlpha(TourIn(1, 0, 0.55f));
	if (!last) {   // none drawn yet: said, in the panel every page says it in
		Draw_EmptyPanel(Rect(x0, y, w, EMPTY_NOTE_H), "NO FIXTURES YET",
		                "The group stage's fixtures appear here once they're drawn.", 0, NULL);
		PopAlpha(old);
		return y + EMPTY_NOTE_H;
	}
	now = tour_round >= 1 && tour_round <= last ? tour_round : TF_RoundNow(R, last);
	y = TF_Strip(Rect(x0, y + RD_STAND, w, RD_H), R, last, now, dt);
	PopAlpha(old);
	for (i = 0; i < F->count; i++) {
		const qwl_tfix_t *f = &F->items[i];
		float e = TourIn(2 + min(k, 10), 0.05f, 0.55f);
		if (strcmp(f->stage, "group") || f->round != now || (div_id && f->division_id != div_id)) continue;
		old = PushAlpha(e);
		if (y < CH && y + TOUR_FIX_H > 0) Draw_TFixRow(Rect(x0, y + WP(12) * (1 - e), w, TOUR_FIX_H), f, k);
		PopAlpha(old);
		k++;
		y += TOUR_FIX_H + TOUR_FIX_GAP;
	}
	return y;
}

qbool TourRounds_Click(int id)
{
	if (id >= HIT_TO_ROUND0 && id <= HIT_TO_ROUND_LAST) {
		tour_round = id - HIT_TO_ROUND0;
		Sound_Play(QWL_SND_TICK);
	}
	else if (id >= HIT_TO_WATCH0 && id <= HIT_TO_WATCH_LAST) {
		if (tf_stream[id - HIT_TO_WATCH0][0] && Match_Watch(tf_stream[id - HIT_TO_WATCH0])) Sound_Play(QWL_SND_CONFIRM);
	}
	else return false;
	return true;
}

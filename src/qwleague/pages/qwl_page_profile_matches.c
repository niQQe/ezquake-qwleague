/*
QWLeague screen — PROFILE: MATCHES, the match history; and the match row the overview shows too (qwl_page_profile.h).
*/

#include "qwl_page_profile.h"
#include "qwl_match.h"

static int  hist_mode;                                // the history's filter: 0 every mode, else 1 + qwl_profile_mode_ids index...
static int  hist_type;                                // ...0 every game type, else 1 + a hist_type_ids index...
static int  hist_res;                                 // ...0 every result, 1 won, 2 lost
static const char *const hist_type_names[PROF_HIST_TYPES] = { "ALL GAME TYPES", "RANKED", "TEAM", "QUICK PLAY", "TOURNAMENTS", "CUSTOM" };
static const qwl_gtype_t hist_type_ids[PROF_HIST_TYPES - 1] = { QWL_GT_SOLO, QWL_GT_TEAM, QWL_GT_QP, QWL_GT_TOURNEY, QWL_GT_CUSTOM };
#define HIST_RES 3
static const char *const hist_res_names[HIST_RES] = { "ALL RESULTS", "WINS", "LOSSES" };
TRANSIENT static int  prof_match_ids[QWL_PROFILE_MATCHES];      // a row's match (its region's slot)
TRANSIENT static char prof_opp[QWL_PROFILE_MATCHES][PROF_USER_LEN];   // single-opponent rows: who the name points at

#define PM_ROW_H   WP(92)    // the history's rows: as tall as the achievements' cards (the overview's are compact)
#define PM_ROW_GAP WP(10)

// A match as a row of the history: every map of its series in slices,
// VICTORY / DEFEAT and the score, its mode (in its colour, as RECENT GAMES
// has it; its game type beside it in the type's, the solo ladder's the rule
// and unsaid) and maps, who against (one player: pressable, their profile),
// the points it moved, when. Opens its report.
static void Draw_MatchRow(qwl_rect_t r, const qwl_pmatch_t *m, int slot)
{
	int d = m->elo_after - m->elo_before;
	qbool hot = UI_Hover() == HIT_PMATCH0 + slot;
	color_t res = m->won ? COL_WIN : COL_LOSS;
	float k = bound(1.0f, r.h / WP(58), 1.45f);   // a taller row: its type and gaps grow with it
	qwl_text_t rt = THead(WP(15) * k, res), sc = THead(WP(15) * k, COL_WHITE), mp = TLabel(WP(9) * k, COL_FG_DIM), op = TS(F_BODY, WP(12) * k, 0.02f, COL_FG);
	qwl_text_t dt = THead(WP(15) * k, m->elo_before && d ? (d > 0 ? COL_WIN : COL_LOSS) : COL_FG_DIM), ag = TLabel(WP(8.5f) * k, COL_FG_DIM);
	float th = r.h * 2.1f, x = r.x + th + WP(16) * k;
	float qx = r.x + r.w - WP(16) * k - WP(76) * k - WP(118) * k;   // the rating's badge, before the points: the text stops short of it
	float ty = r.y + (r.h - (UI_CapHeight(rt) + (m->opponents[0] ? WP(10) * k + UI_CapHeight(op) : 0))) / 2;   // no one named: one line, centred
	char maps[80] = "";
	int i;
	UI_GrowBegin(HIT_PMATCH0 + slot, r);   // under the pointer all of it grows a little
	mp.track = 0.25f; ag.track = 0.25f;
	for (i = 0; i < m->map_count && i < 3; i++) {
		if (i) strlcat(maps, "  -  ", sizeof(maps));
		strlcat(maps, m->maps[i], sizeof(maps));
	}
	if (!maps[0]) strlcpy(maps, m->map, sizeof(maps));
	UI_Box(r, hot ? COL_ROW_HOT : COL_ROW);
	{   // every map of the series: its art side by side, square, cut apart on a slant
		int n = max(1, min(m->map_count, 3)), j;
		float sl = r.h * 0.32f, g = WP(3), sw = (th - (n - 1) * g - sl) / n;   // the slant: across per its height
		UI_Card(Rect(r.x, r.y, th, r.h), COL_BAND);   // its own dark behind the cuts: the row's hover doesn't show through them
		for (j = 0; j < n; j++) {
			const char *map = m->map_count ? m->maps[j] : m->map;
			UI_PicSlanted(Rect(r.x + j * (sw + g), r.y, sw + (j == n - 1 ? sl : 0), r.h), MapShot(map), SHOT_ASPECT,
			              j ? sl : 0, j < n - 1 ? sl : 0, j ? 0 : QWL_RADIUS_SOFT, 1.0f);   // the first's left corners: the row's
		}
	}
	{   // VICTORY 2-0  MAPS; vs who
		float w = UI_TextAt(x, ty, rt, m->won ? "VICTORY" : "DEFEAT");
		w += WP(10) * k + UI_TextAt(x + w + WP(10) * k, ty, sc, va("%d - %d", m->score_us, m->score_them));
		{   // its mode in its colour, its type in the type's, then its maps
			float mx = x + w + WP(14) * k, my = ty + UI_CapHeight(rt) - UI_CapHeight(mp);
			int mi = Match_ModeIndex(m->mode);
			qwl_text_t mc = mp;
			mc.color = Match_ModeColorOf(m->mode);   // (its format's: a team ladder's 2on2 is 2on2, TEAM beside it)
			mx += UI_TextAt(mx, my, mc, mi >= 0 ? UI_Upper(qwl_modes[Match_BaseOf(mi)].label) : UI_Upper(m->mode)) + WP(10) * k;
			if (m->type != QWL_GT_SOLO) {
				mc.color = GameTypeColor(m->type, 255);
				mx += UI_TextAt(mx, my, mc, GameTypeName(m->type)) + WP(10) * k;
			}
			UI_TextFit(mx, my, mp, qx - WP(14) * k - mx, UI_Upper(maps));
		}
		if (m->opponents[0] && !strchr(m->opponents, ',')) {   // one player: their name, to their profile
			qbool ohot = UI_Hover() == HIT_POPP0 + slot;
			float vw = UI_TextAt(x, ty + UI_CapHeight(rt) + WP(10) * k, op, "vs "), ow;
			op.color = ohot ? COL_ACCENT_HOT : COL_WHITE;
			ow = UI_TextAt(x + vw, ty + UI_CapHeight(rt) + WP(10) * k, op, m->opponents);
			strlcpy(prof_opp[slot], m->opponents, sizeof(prof_opp[0]));
			UI_Region(HIT_POPP0 + slot, Rect(x + vw - WP(4), ty + UI_CapHeight(rt) + WP(4), ow + WP(8), UI_CapHeight(op) + WP(12)));
		}
		else UI_TextFit(x, ty + UI_CapHeight(rt) + WP(10) * k, op, qx - WP(14) * k - x, m->opponents[0] ? va("vs %s", m->opponents) : "");
	}
	UI_QwlrBadge(qx, r.y + r.h / 2, WP(30) * k, m->qwlr);   // their rating in it (unrated: a dash)
	UI_TextBox(Rect(r.x, ty, r.w - WP(16) * k, 0), dt, HA_RIGHT, VA_TOP, m->elo_before && d ? FmtDelta(d) : "-");
	UI_TextBox(Rect(r.x, ty + UI_CapHeight(dt) + WP(10) * k, r.w - WP(16) * k, 0), ag, HA_RIGHT, VA_TOP, FmtAgo(m->when));
	prof_match_ids[slot] = m->id;
	UI_Region(HIT_PMATCH0 + slot, r);
	UI_GrowEnd();
}

// A tab's title row (the overview's columns, the match history): the title
// big, its figure or its dropdown on the same row.
float ProfMatches_Draw(float x0, float y0, float w, const qwl_profile_t *P, const char *who)
{
	qwl_seasonm_t M = Prof_SeasonMatches(P, who, prof_hist_season);   // the season picked's, or the latest of any
	int rows = 0, order[QWL_PROFILE_MATCHES], days[QWL_PROFILE_MATCHES], day = -1, i, j;   // days: each row's (DayKey)
	qbool filtered = hist_mode || hist_type || hist_res || prof_hist_season != QWL_SEASON_ALL;
	float y = y0 + OV_TITLE + WP(18);

	// newest first, whatever order they came in; only the filters' mode, type and result
	for (i = 0; i < M.n && i < QWL_PROFILE_MATCHES; i++) {
		if (hist_mode && strcmp(M.items[i].mode, qwl_profile_mode_ids[hist_mode - 1])) continue;
		if (hist_type && M.items[i].type != hist_type_ids[hist_type - 1]) continue;
		if (hist_res && M.items[i].won != (hist_res == 1)) continue;
		for (j = rows; j > 0 && M.items[order[j - 1]].when < M.items[i].when; j--) order[j] = order[j - 1];
		order[j] = i;
		rows++;
	}
	for (i = 0; i < rows; i++) days[i] = DayKey(M.items[order[i]].when);
	Draw_OvTitle(x0, y0, w, "MATCH HISTORY");
	if (!rows) {
		UI_Box(Rect(x0, y, w, WP(100)), COL_ROW);
		if (M.state != QWL_LADDER_READY) Draw_Fetch(Rect(x0, y, w, WP(100)), M.state, "MATCHES", M.error);
		else UI_TextBox(Rect(x0, y, w, WP(100)), TBody(WP(12), COL_FG_DIM), HA_CENTER, VA_MIDDLE,
		                filtered ? "No matches for these filters yet." : "No matches yet.");
		return y + WP(100) - y0;
	}
	for (i = 0; i < rows; i++) {
		const qwl_pmatch_t *m = &M.items[order[i]];
		float e = TabIn(1 + min(i, 14), 0.025f, 0.5f), old;
		if (days[i] != day) {
			// a new day: its date, and how it went
			int wn = 0, ls = 0;
			qwl_text_t rec = THead(WP(20), COL_WIN), none = THead(WP(20), COL_FG_FAINT);
			day = days[i];
			for (j = i; j < rows && days[j] == day; j++) {
				if (M.items[order[j]].won) wn++; else ls++;
			}
			rec.track = 0.04f;
			old = PushAlpha(e);
			if (i) y += WP(10);
			if (y + DAY_H > BAR_H && y < CH) {
				float ty = Draw_DayHeading(x0, y, m->when);
				float lw = UI_TextWidth(rec, va("%dW", wn)) + WP(10) + UI_TextWidth(rec, va("%dL", ls));
				none.track = 0.04f;
				UI_TextAt(x0 + w - lw, ty, wn ? rec : none, va("%dW", wn));
				rec.color = COL_LOSS;
				UI_TextAt(x0 + w - UI_TextWidth(rec, va("%dL", ls)), ty, ls ? rec : none, va("%dL", ls));
			}
			PopAlpha(old);
			y += DAY_H;
		}
		old = PushAlpha(e);
		if (y + PM_ROW_H > BAR_H && y < CH) Draw_MatchRow(Rect(x0, y + WP(10) * (1 - e), w, PM_ROW_H), m, i);
		PopAlpha(old);
		y += PM_ROW_H + PM_ROW_GAP;
	}
	return y - y0;
}

void ProfMatches_Dropdowns(float x0, float y0, float w)
{
	const char *hl[QWL_PROFILE_MODES + 1];
	float e, old;
	qwl_rect_t tb, rb, sb;
	int i;
	hl[0] = "ALL MODES";
	for (i = 0; i < QWL_PROFILE_MODES; i++) hl[i + 1] = ProfModeLabel(i);
	// the season's, the result's, the type's, the mode's; the open one drawn last (its list over the rest)
	e = TabIn(0, 0, 0.5f); old = PushAlpha(e);
	rb = Rect(x0 + w - 2 * WP(240) - WP(180) - 2 * WP(10), y0, WP(180), OV_DROP);
	tb = Rect(x0 + w - 2 * WP(240) - WP(10), y0, WP(240), OV_DROP);
	sb = Rect(rb.x - WP(10) - PROF_SEASON_W, y0, PROF_SEASON_W, OV_DROP);
	if (prof_drop != PDROP_SEASON) Draw_ProfSeasonDrop(sb);
	if (prof_drop != PDROP_HIST_RES) UI_Dropdown(rb, HIT_HRES, hist_res_names, HIST_RES, hist_res, false);
	if (prof_drop != PDROP_HIST_TYPE) UI_Dropdown(tb, HIT_HTYPE, hist_type_names, PROF_HIST_TYPES, hist_type, false);
	UI_Dropdown(Rect(x0 + w - WP(240), y0, WP(240), OV_DROP), HIT_HMODE, hl, QWL_PROFILE_MODES + 1, hist_mode, prof_drop == PDROP_HIST_MODE);
	if (prof_drop == PDROP_HIST_TYPE) UI_Dropdown(tb, HIT_HTYPE, hist_type_names, PROF_HIST_TYPES, hist_type, true);
	if (prof_drop == PDROP_HIST_RES) UI_Dropdown(rb, HIT_HRES, hist_res_names, HIST_RES, hist_res, true);
	if (prof_drop == PDROP_SEASON) Draw_ProfSeasonDrop(sb);
	PopAlpha(old);
}

// A row opens its match report; a single opponent's name, their profile.
qbool ProfMatches_Click(int id, int was_open)
{
	if (id >= HIT_POPP0 && id <= HIT_POPP_LAST) Profile_Open(prof_opp[id - HIT_POPP0]);
	else if (id >= HIT_PMATCH0 && id <= HIT_PMATCH_LAST) MatchReport_Open(prof_match_ids[id - HIT_PMATCH0]);
	else if (id == HIT_HMODE) { prof_drop = was_open == PDROP_HIST_MODE ? PDROP_NONE : PDROP_HIST_MODE; Sound_Play(QWL_SND_TICK); }
	else if (id > HIT_HMODE && id < HIT_HMODE_LAST) {
		if (hist_mode != id - HIT_HMODE - 1) { hist_mode = id - HIT_HMODE - 1; prof_tab_t0 = UI_Now(); UI_ScrollReset(&prof_scroll); }
		Sound_Play(QWL_SND_TICK);
	}
	else if (id == HIT_HMODE_LAST) { /* outside it: the page closed it */ }
	else if (id == HIT_HTYPE) { prof_drop = was_open == PDROP_HIST_TYPE ? PDROP_NONE : PDROP_HIST_TYPE; Sound_Play(QWL_SND_TICK); }
	else if (id > HIT_HTYPE && id < HIT_HTYPE_LAST) {
		if (hist_type != id - HIT_HTYPE - 1) { hist_type = id - HIT_HTYPE - 1; prof_tab_t0 = UI_Now(); UI_ScrollReset(&prof_scroll); }
		Sound_Play(QWL_SND_TICK);
	}
	else if (id == HIT_HTYPE_LAST) { /* outside it: the page closed it */ }
	else if (id == HIT_HRES) { prof_drop = was_open == PDROP_HIST_RES ? PDROP_NONE : PDROP_HIST_RES; Sound_Play(QWL_SND_TICK); }
	else if (id > HIT_HRES && id < HIT_HRES_LAST) {
		if (hist_res != id - HIT_HRES - 1) { hist_res = id - HIT_HRES - 1; prof_tab_t0 = UI_Now(); UI_ScrollReset(&prof_scroll); }
		Sound_Play(QWL_SND_TICK);
	}
	else if (id == HIT_HRES_LAST) { /* outside it: the page closed it */ }
	else return false;
	return true;
}

// An opponent's name under the pointer: their profile fetched ahead.
void ProfMatches_Hover(int id)
{
	if (id >= HIT_POPP0 && id <= HIT_POPP_LAST) Prefetch_Player(prof_opp[id - HIT_POPP0]);
}

void ProfMatches_Persist(qwl_persist_t *p)
{
	PERSIST(p, hist_mode);
	PERSIST(p, hist_type);
	PERSIST(p, hist_res);
}

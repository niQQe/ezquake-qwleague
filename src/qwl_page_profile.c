/*
QWLeague screen — PROFILE, after Overwatch's career profile: a header (the
player's icon and banner) over the OVERVIEW / MATCHES / STATISTICS / MASTERY /
ACHIEVEMENTS / RELICS / CLIPS tabs, which hold the top bar.
*/

#include "qwl_menu.h"

enum {
	HIT_PMATCH0 = QWL_HITS_PROFILE, HIT_PMATCH_LAST = HIT_PMATCH0 + 49,   // match rows
	HIT_POPP0, HIT_POPP_LAST = HIT_POPP0 + 49,                 // their opponent's name
	HIT_PTWITCH,
	HIT_HMODE, HIT_HMODE_LAST = HIT_HMODE + 2 + QWL_PROFILE_MODES,   // the history's mode filter (box, all + modes, outside)
	HIT_SMODE, HIT_SMODE_LAST = HIT_SMODE + 2 + QWL_PROFILE_MODES,   // statistics: the mode's dropdown (box, overall + modes, outside)
	HIT_POROW0, HIT_POROW6 = HIT_POROW0 + 6,                   // overview: a mode's row
	HIT_POMODE, HIT_POMODE_LAST = HIT_POMODE + 1 + QWL_MODES,  // ...the mode's dropdown (its box, options, outside)
	HIT_POMET, HIT_POMET_LAST = HIT_POMET + 3,                 // ...the maps' metric's (its box, 2 options, outside)
	HIT_ACAT0, HIT_ACAT5 = HIT_ACAT0 + 5,                      // achievements: all, then a rarity
	HIT_AFILT, HIT_AFILT_LAST = HIT_AFILT + 4                  // ...the filter's dropdown (its box, 3 options, outside)
};

#define FX_PROFILE_HEX QWL_HITS_PROFILE   // FX emitter ids (qwl_fx.h) have their own space: four from here

static int    prof_mode = 0;            // index into qwl_mock_modes / qwl_profile_mode_ids
static int    prof_drop;                // a dropdown open: 0 none, 1 the overview's mode, 2 its maps' metric, 3 the achievements' filter, 4 the statistics' mode, 5 the history's mode
static int    map_metric;               // the maps compared by: 0 win rate, 1 games
static double mode_t0 = -10;            // the mode picked last: what's of it comes in anew from here
static double maps_t0 = -10;            // ...the maps' metric picked last: the maps alone come in anew
static qwl_glide_t mode_glide;          // the picked mode's highlight, easing to it (x: its row's top)
static int    hist_mode;                // the match history: 0 every mode, else 1 + qwl_profile_mode_ids index
static int    ach_cat;                  // achievements: 0 all, else 1 + a rarity
static int    ach_filter;               // ...0 all, 1 earned, 2 locked
static qwl_scroll_t prof_scroll;
static int    prof_match_ids[QWL_PROFILE_MATCHES];

static void Profile_Mode(int m)
{
	m = (m + QWL_MODES) % QWL_MODES;
	prof_drop = 0;
	if (m != prof_mode) {
		prof_mode = m;
		mode_t0 = curtime;
		UI_Sound(QWL_SND_TICK);
	}
}







// ---- whose profile, which tab --------------------------------------------
//
// The profile shows the signed-in player unless a name elsewhere was pressed
// (ladder, roster, an opponent, a clip's maker or POV): then that player's,
// with BACK to wherever it was opened from.

#define PROF_TABS    8                // the last (CUSTOMIZATION) on your own profile only
#define PROF_CLIPS   6
#define PROF_CUSTOM  7
static const char *prof_tab_names[PROF_TABS] = { "OVERVIEW", "MATCHES", "STATISTICS", "MASTERY", "ACHIEVEMENTS", "RELICS", "CLIPS", "CUSTOMIZATION" };
char   prof_user[40];            // "" = the signed-in player
static int    prof_tab = 0;
static double prof_tab_t0 = -10;        // the tab's content enters from here
static qwl_clips_t prof_clips;          // the player's clips: the CLIPS tab's count
static int    stat_mode = 0;            // Statistics: 0 overall, else 1 + qwl_profile_mode_ids index
static double stat_t0 = -10;
static qwl_prof_back_t prof_hist[PROF_HIST];
static int    prof_hist_n = 0;
static char   prof_opp[QWL_PROFILE_MATCHES][40];   // single-opponent rows: who the name points at

static void Profile_Tab(int t)
{
	t = bound(0, t, prof_user[0] ? PROF_CUSTOM - 1 : PROF_CUSTOM);   // CUSTOMIZATION is yours alone
	prof_drop = 0;
	if (t == prof_tab) return;
	prof_tab = t;
	if (t == PROF_CUSTOM) Customization_Enter();
	prof_tab_t0 = curtime;
	UI_ScrollReset(&prof_scroll);
	UI_Sound(QWL_SND_TICK);
}

// Entrance of the i-th element of the current tab's content.
float TabIn(int i, float step, float dur)
{
	return Stagger(ViewClock(prof_tab_t0), i, step, dur);
}

static void Profile_Show(const char *who, int ptab)
{
	strlcpy(prof_user, who, sizeof(prof_user));
	prof_tab = ptab;
	prof_tab_t0 = curtime;
	UI_ScrollReset(&prof_scroll);
	if (tab == TAB_PROFILE) {   // in place: the page arrives again, on its new player
		page_t0 = curtime;
		UI_Sound(QWL_SND_TICK);
		UI_Sound(QWL_SND_WHOOSH);
	}
	else Page_Go(TAB_PROFILE);
}

// Open `name`'s profile (the signed-in player's own for NULL / their name).
void Profile_Open(const char *name)
{
	qwl_me_t me = QWL_API_Me();
	const char *who = (name && name[0] && strcasecmp(name, me.username)) ? name : "";
	if (tab == TAB_PROFILE && !strcasecmp(prof_user, who)) return;
	if (prof_hist_n == PROF_HIST) {
		memmove(prof_hist, prof_hist + 1, sizeof(prof_hist[0]) * (PROF_HIST - 1));
		prof_hist_n--;
	}
	prof_hist[prof_hist_n].tab = tab;
	prof_hist[prof_hist_n].ptab = prof_tab;
	strlcpy(prof_hist[prof_hist_n].user, prof_user, sizeof(prof_hist[0].user));
	prof_hist_n++;
	Profile_Show(who, 0);
}

// Back to where the profile was opened from (home when nothing opened it).
static void Profile_Back(void)
{
	if (!prof_hist_n) {
		if (prof_user[0]) Profile_Show("", 0);
		else Page_Go(TAB_HOME);
		return;
	}
	prof_hist_n--;
	if (prof_hist[prof_hist_n].tab == TAB_PROFILE) Profile_Show(prof_hist[prof_hist_n].user, prof_hist[prof_hist_n].ptab);
	else {
		strlcpy(prof_user, prof_hist[prof_hist_n].user, sizeof(prof_user));
		prof_tab = prof_hist[prof_hist_n].ptab;
		Page_Go(prof_hist[prof_hist_n].tab);
	}
}





// ---- MATCHES ----------------------------------------------------------------

#define PM_ROW_H   WP(92)    // the history's rows: as tall as the achievements' cards (the overview's are compact)
#define PM_ROW_GAP WP(10)
#define PM_DAY_H   WP(54)

// A match as a row (the overview's last matches, the match history): every
// map of its series in slices, the result down its edge, VICTORY / DEFEAT and
// the score, the maps (and its mode, with_mode), who against (one player:
// pressable, their profile), the points it moved, when. Opens its report.
static void Draw_MatchRow(qwl_rect_t r, const qwl_pmatch_t *m, int slot, qbool with_mode)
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
	if (with_mode) {   // its mode first
		char t[80];
		snprintf(t, sizeof(t), "%s  -  %s", ClipModeLabel(m->mode), maps);
		strlcpy(maps, t, sizeof(maps));
	}
	UI_Card(r, hot ? COL_ROW_HOT : COL_ROW);
	{   // every map of the series: its art side by side, square, cut apart on a slant
		int n = max(1, min(m->map_count, 3)), j;
		float sl = r.h * 0.32f, g = WP(3), sw = (th - (n - 1) * g - sl) / n;   // the slant: across per its height
		UI_Card(Rect(r.x, r.y, th, r.h), COL_BAND);   // its own dark behind the cuts: the row's hover doesn't show through them
		for (j = 0; j < n; j++) {
			const char *map = m->map_count ? m->maps[j] : m->map, *pic = va("mapshot/%s", map[0] ? map : "_none");
			UI_PicSlanted(Rect(r.x + j * (sw + g), r.y, sw + (j == n - 1 ? sl : 0), r.h), UI_PicExists(pic) ? pic : "mapshot/_none", 16.0f / 9.0f,
			              j ? sl : 0, j < n - 1 ? sl : 0, j ? 0 : QWL_RADIUS_SOFT, 1.0f);   // the first's left corners: the row's
		}
	}
	UI_Fill(Rect(r.x + th, r.y, WP(3), r.h), res);
	{   // VICTORY 2-0  MAPS; vs who
		float w = UI_TextAt(x, ty, rt, m->won ? "VICTORY" : "DEFEAT");
		w += WP(10) * k + UI_TextAt(x + w + WP(10) * k, ty, sc, va("%d - %d", m->score_us, m->score_them));
		UI_TextFit(x + w + WP(14) * k, ty + UI_CapHeight(rt) - UI_CapHeight(mp), mp, qx - WP(14) * k - (x + w + WP(14) * k), UI_Upper(maps));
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
#define OV_TITLE WP(42)   // a column's title row: the title, its figure or its dropdown
#define OV_DROP  WP(42)   // ...a dropdown's height on it

static void Draw_OvTitle(float x, float y, float w, const char *title)
{
	qwl_text_t t = THead(WP(24), COL_WHITE);
	t.track = 0.02f;
	UI_TextBox(Rect(x, y, w, OV_TITLE), t, HA_LEFT, VA_MIDDLE, title);
}

// The match history, under its title row (its mode filter on the right,
// Draw_Profile draws it last): day by day, newest first, each day headed with
// its date and record; every match a row (Draw_MatchRow). Returns its height.
static float Draw_MatchTable(float x0, float y0, float w, const qwl_profile_t *P)
{
	int rows = 0, order[QWL_PROFILE_MATCHES], i, j;
	float y = y0 + OV_TITLE + WP(18);
	char day[16] = "";

	// newest first, whatever order they came in; the mode filtered for only
	for (i = 0; i < P->match_count && i < QWL_PROFILE_MATCHES; i++) {
		if (hist_mode && strcmp(P->matches[i].mode, qwl_profile_mode_ids[hist_mode - 1])) continue;
		for (j = rows; j > 0 && P->matches[order[j - 1]].when < P->matches[i].when; j--) order[j] = order[j - 1];
		order[j] = i;
		rows++;
	}
	{
		qwl_text_t c = TLabel(WP(10), COL_FG_DIM);
		float tw;
		c.track = 0.25f;
		Draw_OvTitle(x0, y0, w, "MATCH HISTORY");
		tw = UI_TextWidth(THead(WP(24), 0), "MATCH HISTORY");
		UI_TextBox(Rect(x0 + tw + WP(20), y0, 0, OV_TITLE), c, HA_LEFT, VA_MIDDLE, rows == 1 ? "1 MATCH" : va("%d MATCHES", rows));
	}
	if (!rows) {
		UI_Card(Rect(x0, y, w, WP(100)), COL_ROW);
		UI_TextBox(Rect(x0, y, w, WP(100)), TBody(WP(12), COL_FG_DIM), HA_CENTER, VA_MIDDLE,
		           P->state != QWL_LADDER_READY ? "Loading..." : hist_mode ? "No matches in this mode yet." : "No matches yet.");
		return y + WP(100) - y0;
	}
	for (i = 0; i < rows; i++) {
		const qwl_pmatch_t *m = &P->matches[order[i]];
		float e = TabIn(1 + min(i, 14), 0.025f, 0.5f), old;
		if (strcmp(day, FmtDate(m->when, "%Y%m%d"))) {
			// a new day: its date, and how it went
			int wn = 0, ls = 0;
			qwl_text_t dh = THead(WP(20), COL_WHITE), rec = THead(WP(20), COL_WIN), none = THead(WP(20), COL_FG_FAINT);
			strlcpy(day, FmtDate(m->when, "%Y%m%d"), sizeof(day));
			for (j = i; j < rows && !strcmp(day, FmtDate(P->matches[order[j]].when, "%Y%m%d")); j++) {
				if (P->matches[order[j]].won) wn++; else ls++;
			}
			dh.track = 0.08f; rec.track = 0.04f;
			old = PushAlpha(e);
			if (i) y += WP(10);
			if (y + PM_DAY_H > BAR_H && y < CH) {
				float ty = y + (PM_DAY_H - UI_CapHeight(dh)) / 2;
				float tw = UI_TextAt(x0 + WP(2), ty, dh, FmtDate(m->when, "%A, %B %d"));
				float lw = UI_TextWidth(rec, va("%dW", wn)) + WP(10) + UI_TextWidth(rec, va("%dL", ls));
				none.track = 0.04f;
				UI_TextAt(x0 + w - lw, ty, wn ? rec : none, va("%dW", wn));
				rec.color = COL_LOSS;
				UI_TextAt(x0 + w - UI_TextWidth(rec, va("%dL", ls)), ty, ls ? rec : none, va("%dL", ls));
				UI_Pic(Rect(x0 + WP(2) + tw + WP(16), ty + UI_CapHeight(dh) / 2, w - tw - lw - WP(50), 1), "line-fade", 0.35f);
			}
			PopAlpha(old);
			y += PM_DAY_H;
		}
		old = PushAlpha(e);
		if (y + PM_ROW_H > BAR_H && y < CH) Draw_MatchRow(Rect(x0, y + WP(10) * (1 - e), w, PM_ROW_H), m, i, true);
		PopAlpha(old);
		y += PM_ROW_H + PM_ROW_GAP;
	}
	return y - y0;
}

// ---- STATISTICS -------------------------------------------------------------

static const char *StatModeId(int i) { return i == 0 ? "overall" : qwl_profile_mode_ids[i - 1]; }
static const char *StatModeLabel(int i) { return i == 0 ? "OVERALL" : UI_Upper(qwl_mock_modes[i - 1].label); }

static void Stat_Mode(int m, const qwl_profile_t *P)
{
	if (m < 0 || m > QWL_PROFILE_MODES || m == stat_mode) return;
	if (m > 0 && !P->modes[m - 1].played) return;
	stat_mode = m;
	stat_t0 = curtime;
	UI_Sound(QWL_SND_TICK);
}

static float StatIn(int i, float step, float dur)
{
	return Stagger(ViewClock(max(stat_t0, prof_tab_t0)), i, step, dur);   // a mode change or the tab, whichever came last
}

// A section's title, the overview's way (big, outside its boxes), a hint on
// its right; returns where its boxes start.
static float Draw_StatHead(float x, float y, float w, const char *title, const char *hint)
{
	qwl_text_t h = TLabel(WP(10), COL_FG_DIM);
	h.track = 0.25f;
	Draw_OvTitle(x, y, w, title);
	if (hint) UI_TextBox(Rect(x, y, w, OV_TITLE), h, HA_RIGHT, VA_MIDDLE, hint);
	return y + OV_TITLE + WP(12);
}

// Overwatch's stat tile: the figure big, a rule, what it is under it.
static void Draw_StatTile(qwl_rect_t r, const char *value, const char *label, color_t c, float vpx)
{
	qwl_text_t v = THead(vpx, c), l = TLabel(WP(9.5f), COL_FG_2);
	float top;
	l.track = 0.25f;
	UI_Card(r, COL_ROW);
	top = r.y + (r.h - (UI_CapHeight(v) + WP(14) + 1 + WP(12) + UI_CapHeight(l))) / 2;
	UI_TextBox(Rect(r.x, top, r.w, 0), v, HA_CENTER, VA_TOP, value);
	UI_Fill(Rect(r.x + WP(18), top + UI_CapHeight(v) + WP(14), r.w - WP(36), 1), COL_RULE);
	UI_TextBox(Rect(r.x, top + UI_CapHeight(v) + WP(14) + 1 + WP(12), r.w, 0), l, HA_CENTER, VA_TOP, label);
}

#define ST_ROW  WP(36)   // a stat table's row
#define ST_GAP  WP(4)

static float Draw_StatsTab(float x0, float y0, float w, const qwl_profile_t *P, const char *who, float dt)
{
	static qwl_career_t C;   // kept between frames: refreshed only when it changes
	const float G = WP(24);   // the grid's gap: three columns, a row of sections each
	float y = y0, e, old, c1 = w * 0.24f, c3 = (w - c1 - 2 * G) * 0.45f, c2 = w - c1 - c3 - 2 * G, by, rowh;
	int i, wins = 0, losses = 0, games, wr;
	qbool awards;

	y += WP(42) + WP(26);   // the mode's dropdown above it (Draw_Profile draws it last: it opens over this)

	if (stat_mode == 0) {
		for (i = 0; i < QWL_PROFILE_MODES; i++) { wins += P->modes[i].wins; losses += P->modes[i].losses; }
	}
	else { wins = P->modes[stat_mode - 1].wins; losses = P->modes[stat_mode - 1].losses; }
	games = wins + losses;
	wr = games ? (int)(100.0f * wins / games + 0.5f) : -1;

	QWL_API_Career(who, StatModeId(stat_mode), &C);
	if (C.state != QWL_LADDER_READY) {
		qwl_text_t t = TLabel(WP(11), C.state == QWL_LADDER_FAILED ? COL_LOSS : COL_FG_DIM);
		t.track = 0.3f;
		UI_TextAt(x0 + WP(4), y + WP(30), t, C.state == QWL_LADDER_FAILED ? va("STATS UNAVAILABLE  -  %s", C.error) : "LOADING STATS...");
		return y + WP(80);
	}
	if (!C.matches) {
		qwl_rect_t r = Rect(x0, y, w, WP(150));
		e = StatIn(1, 0, 0.6f); old = PushAlpha(e);
		UI_Card(r, COL_ROW);
		UI_TextBox(Rect(r.x, r.y + WP(52), r.w, 0), TLabel(WP(13), COL_FG_2), HA_CENTER, VA_TOP, va("NO %s MATCHES YET", StatModeLabel(stat_mode)));
		UI_TextBox(Rect(r.x, r.y + WP(80), r.w, 0), TBody(WP(12), COL_FG_DIM), HA_CENTER, VA_TOP,
		           va("Stats appear here once %s plays ranked games.", P->username));
		PopAlpha(old);
		return y + r.h;
	}
	awards = C.mvp_eligible > 0;

	// ---- the first row: win rate, the career's six figures, the match awards (team modes)
	rowh = WP(252);
	{
		// win rate: the ring, the figure in it, wins / losses / games along the foot
		qwl_rect_t g;
		float cx, cy, rad = WP(58), sweep;
		qwl_text_t big = THead(WP(36), COL_WHITE), pc = THead(WP(18), COL_ACCENT);
		e = StatIn(1, 0, 0.7f); old = PushAlpha(e);
		by = Draw_StatHead(x0, y, c1, "WIN RATE", NULL);
		g = Rect(x0, by + WP(12) * (1 - e), c1, rowh);
		UI_Card(g, COL_ROW);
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
	}
	{
		// the career: six tiles, three by two
		const char *labels[6] = { "EFFICIENCY", "K / D", "AVG FRAGS", "MATCHES", "FRAGSTREAK", "QUAD SPREE" };
		char b[6][16];
		float kx = x0 + c1 + G, kw = awards ? c2 : c2 + G + c3, tg = WP(10), tw = (kw - 2 * tg) / 3, th = (rowh - tg) / 2;
		snprintf(b[0], 16, "%d%%", C.efficiency); snprintf(b[1], 16, "%.2f", C.kd); snprintf(b[2], 16, "%.1f", C.avg_frags);
		snprintf(b[3], 16, "%d", C.matches);
		snprintf(b[4], 16, "%s", C.best_spree > 0 ? va("%d", C.best_spree) : "-");
		snprintf(b[5], 16, "%s", C.best_quad_run > 0 ? va("%d", C.best_quad_run) : "-");
		e = StatIn(2, 0, 0.7f); old = PushAlpha(e);
		by = Draw_StatHead(kx, y, kw, "CAREER", va("%d MATCHES  -  %d MAPS", C.matches, C.maps_played));
		PopAlpha(old);
		for (i = 0; i < 6; i++) {
			float ei = StatIn(3 + i, 0.04f, 0.5f), o2 = PushAlpha(ei);
			Draw_StatTile(Rect(kx + (i % 3) * (tw + tg), by + (i / 3) * (th + tg) + WP(8) * (1 - ei), tw, th), b[i], labels[i], i == 0 ? COL_WIN : COL_WHITE, WP(34));
			PopAlpha(o2);
		}
	}
	if (awards) {
		// the awards: three tiles, Overwatch's — an emblem (its icon in a hexagon of its colour), the figure big, a rule, what it is
		const char *al[3] = { "MATCH MVP", "MAP MVPS", "MVP RATE" };
		static const char *const icons[3] = { "icon-award-trophy", "icon-award-medal", "icon-award-laurel" };
		char av[3][12];
		float ax = x0 + c1 + c2 + 2 * G, tg = WP(10), tw = (c3 - 2 * tg) / 3;
		snprintf(av[0], 12, "%d", C.match_mvps); snprintf(av[1], 12, "%d", C.map_mvps);
		snprintf(av[2], 12, "%d%%", (int)(100.0f * C.match_mvps / C.mvp_eligible + 0.5f));
		e = StatIn(4, 0, 0.6f); old = PushAlpha(e);
		by = Draw_StatHead(ax, y, c3, "MATCH AWARDS", va("%d TEAM SERIES", C.mvp_eligible));
		PopAlpha(old);
		for (i = 0; i < 3; i++) {
			float ei = StatIn(5 + i, 0.05f, 0.5f), o2 = PushAlpha(ei);
			qwl_rect_t t = Rect(ax + i * (tw + tg), by + WP(8) * (1 - ei), tw, rowh);
			color_t c = i == 0 ? COL_GOLD : COL_ACCENT;
			qwl_text_t v = THead(WP(32), i == 0 ? COL_GOLD : COL_WHITE), l = TLabel(WP(9.5f), COL_FG_2);
			float top;
			l.track = 0.25f;
			UI_Card(t, COL_ROW);
			{   // its emblem: the icon in a hexagon of the award's colour, a light behind it
				float hs = WP(84), hx = t.x + (t.w - hs) / 2;
				float hy = t.y + (t.h - (hs + WP(18) + UI_CapHeight(v) + WP(16) + 1 + WP(14) + UI_CapHeight(l))) / 2;   // the whole of it centred
				UI_PicTint(Rect(hx - hs * 0.6f, hy - hs * 0.6f, hs * 2.2f, hs * 2.2f), "glow-white", c, 0.16f);
				UI_PicTint(Rect(hx, hy, hs, hs), "hex-badge", COL_BAND, 1.0f);
				UI_PicTint(Rect(hx, hy, hs, hs), "hex-badge", c, 0.14f);
				UI_PicTint(Rect(hx, hy, hs, hs), "hex-badge-rim", c, 0.9f);
				UI_PicTint(RCentered(Rect(hx, hy, hs, hs), hs * 0.58f, hs * 0.58f), icons[i], c, 1.0f);
				top = hy + hs + WP(18);
			}
			UI_TextBox(Rect(t.x, top, t.w, 0), v, HA_CENTER, VA_TOP, av[i]);
			UI_Fill(Rect(t.x + WP(16), top + UI_CapHeight(v) + WP(16), t.w - WP(32), 1), COL_RULE);
			UI_TextBox(Rect(t.x, top + UI_CapHeight(v) + WP(16) + 1 + WP(14), t.w, 0), l, HA_CENTER, VA_TOP, al[i]);
			PopAlpha(o2);
		}
	}
	y = by + rowh + G + WP(8);

	// ---- the second row: item control (two columns' width), weapon control (the third)
	rowh = WP(170);
	{
		static const char *art[QWL_CAREER_ITEMS] = { "red-armor", "yellow-armor", "green-armor", "mega-health", "quad", "pent", "ring" };
		static const float aspect[QWL_CAREER_ITEMS] = { 256 / 191.0f, 256 / 191.0f, 256 / 192.0f, 256 / 251.0f, 184 / 256.0f, 244 / 256.0f, 246 / 256.0f };
		static const unsigned glow[QWL_CAREER_ITEMS] = { 0xff2e43, 0xf5c542, 0x34d977, 0xffffff, 0x4aa3ff, 0xff2e43, 0xe6b44d };
		float iw = c1 + G + c2, tg = WP(10), tw = (iw - (QWL_CAREER_ITEMS - 1) * tg) / QWL_CAREER_ITEMS;
		e = StatIn(5, 0, 0.6f); old = PushAlpha(e);
		by = Draw_StatHead(x0, y, iw, "ITEM CONTROL", "AVG PER MAP  -  TOTAL");
		PopAlpha(old);
		for (i = 0; i < QWL_CAREER_ITEMS; i++) {
			qwl_rect_t t = Rect(x0 + i * (tw + tg), by, tw, rowh);
			float ei = StatIn(6 + i, 0.04f, 0.5f), o2 = PushAlpha(ei * (C.items[i] ? 1.0f : 0.45f)), ih = WP(48), iwd = ih * aspect[i];
			float avg = C.items_avg[i] >= -1.5f ? C.items_avg[i] : C.maps_played ? C.items[i] / (float)C.maps_played : 0;
			qwl_text_t v = THead(WP(24), COL_WHITE), l = TLabel(WP(9), COL_FG_DIM);
			l.track = 0.2f;
			{   // the item lit from below in its colour on a darker stage, a bar of the colour, the figures under it
				color_t gc = QWL_RGB(glow[i], 255);
				qwl_rect_t stage = Rect(t.x, t.y, t.w, WP(92));
				UI_Card(t, COL_ROW);
				UI_Card(stage, COL_BAND);
				UI_Fill(Rect(stage.x, stage.y + stage.h - 2 * QWL_RADIUS_SOFT, stage.w, 2 * QWL_RADIUS_SOFT), COL_BAND);   // square at its foot
				UI_PicTint(Rect(stage.x, stage.y + stage.h * 0.25f, stage.w, stage.h * 0.75f), "vwash", gc, 0.28f);
				UI_PicTint(Rect(t.x + t.w / 2 - WP(44), stage.y + stage.h - WP(52), WP(88), WP(64)), "glow-white", gc, 0.35f * ei);
				UI_Pic(Rect(t.x + t.w / 2 - iwd * 0.6f, stage.y + stage.h - ih * 1.2f - WP(10) + WP(6) * (1 - ei), iwd * 1.2f, ih * 1.2f), va("items/%s", art[i]), 1.0f);
				UI_Fill(Rect(stage.x, stage.y + stage.h, stage.w, WP(2)), gc);
				UI_TextBox(Rect(t.x, stage.y + stage.h + WP(16), t.w, 0), v, HA_CENTER, VA_TOP, C.items_avg[i] == -1 ? "-" : va("%.1f", avg));
				UI_TextBox(Rect(t.x, stage.y + stage.h + WP(16) + UI_CapHeight(v) + WP(11), t.w, 0), l, HA_CENTER, VA_TOP, va("%s TOTAL", FmtThousands(C.items[i])));
			}
			PopAlpha(o2);
		}
	}
	{
		static const char *wk[2] = { "rl", "lg" }, *lab[4] = { "TAKEN", "DROPPED", "KILLS", "PASSED" };
		static const float aspect[2] = { 256 / 129.0f, 256 / 142.0f };
		float wx = x0 + c1 + c2 + 2 * G, th = (rowh - WP(10)) / 2;
		e = StatIn(7, 0, 0.6f); old = PushAlpha(e);
		by = Draw_StatHead(wx, y, c3, "WEAPON CONTROL", "AVG PER MAP");
		PopAlpha(old);
		for (i = 0; i < 2; i++) {
			qwl_rect_t p = Rect(wx, by + i * (th + WP(10)), c3, th), wb = Rect(p.x, p.y, WP(96), p.h);
			float ei = StatIn(8 + i, 0.05f, 0.5f), o2 = PushAlpha(ei), cw = (p.w - wb.w - WP(8)) / 4;
			int j;
			UI_Card(p, COL_ROW);
			UI_Card(wb, COL_BAND);
			UI_Fill(Rect(wb.x + wb.w - 2 * QWL_RADIUS_SOFT, wb.y, 2 * QWL_RADIUS_SOFT, wb.h), COL_BAND);   // square where it meets the figures
			UI_Pic(Rect(wb.x + wb.w / 2 - WP(30) * aspect[i] / 2, wb.y + wb.h / 2 - WP(20), WP(30) * aspect[i], WP(30)), va("items/%s", wk[i]), 1.0f);
			UI_TextBox(Rect(wb.x, wb.y + wb.h / 2 + WP(14), wb.w, 0), TLabel(WP(9), COL_FG_2), HA_CENTER, VA_TOP, UI_Upper(wk[i]));
			for (j = 0; j < 4; j++) {
				int n = C.control[i][j];
				float avg = C.control_avg[i][j] >= -1.5f ? C.control_avg[i][j] : C.maps_played ? n / (float)C.maps_played : 0, o3 = PushAlpha(n ? 1.0f : 0.4f);
				qwl_text_t v = THead(WP(20), COL_WHITE), l = TLabel(WP(8), COL_FG_DIM);
				float cx = wb.x + wb.w + WP(4) + cw * j, ty = p.y + (p.h - (UI_CapHeight(v) + WP(10) + UI_CapHeight(l))) / 2;
				l.track = 0.15f;
				UI_TextBox(Rect(cx, ty, cw, 0), v, HA_CENTER, VA_TOP, C.control_avg[i][j] == -1 ? "-" : va("%.1f", avg));
				UI_TextBox(Rect(cx, ty + UI_CapHeight(v) + WP(10), cw, 0), l, HA_CENTER, VA_TOP, lab[j]);
				PopAlpha(o3);
			}
			PopAlpha(o2);
		}
	}
	y = by + rowh + G + WP(8);

	// ---- the third row: three stat tables — combat, weapon accuracy, win rate per map
	{
		struct { const char *l; char v[24]; } rows[9];
		int n = 0, tallest;
		float cw = (w - 2 * G) / 3;
		qwl_rect_t a, b, m;
#define ROW(lab, ...) do { rows[n].l = lab; snprintf(rows[n].v, sizeof(rows[n].v), __VA_ARGS__); n++; } while (0)
		ROW("KILLS", "%s", FmtThousands(C.kills));
		ROW("SPAWN FRAGS", "%s", FmtThousands(C.spawn_frags));
		ROW("SUICIDES", "%s", FmtThousands(C.suicides));
		if (C.teamkills > 0) ROW("TEAMKILLS", "%s", FmtThousands(C.teamkills));
		ROW("DAMAGE GIVEN", "%s", FmtThousands(C.dmg_given));
		ROW("DAMAGE TAKEN", "%s", FmtThousands(C.dmg_taken));
		ROW("DAMAGE / DEATH", "%s", FmtThousands(C.avg_taken_to_die >= 0 ? (int)C.avg_taken_to_die : C.deaths ? C.dmg_taken / C.deaths : 0));
		if (C.dmg_team > 0) ROW("TEAM DAMAGE", "%s", FmtThousands(C.dmg_team));
		if (C.dmg_self > 0) ROW("SELF DAMAGE", "%s", FmtThousands(C.dmg_self));
#undef ROW
		tallest = max(n, max(QWL_WEAPONS, C.map_count));
		e = StatIn(9, 0, 0.6f); old = PushAlpha(e);
		by = Draw_StatHead(x0, y, cw, "COMBAT", "TOTALS");
		Draw_StatHead(x0 + cw + G, y, cw, "WEAPON ACCURACY", NULL);
		if (C.map_count) Draw_StatHead(x0 + 2 * (cw + G), y, cw, "WIN RATE PER MAP", NULL);
		a = Rect(x0, by, cw, 0); b = Rect(x0 + cw + G, by, cw, 0); m = Rect(x0 + 2 * (cw + G), by, cw, 0);
		PopAlpha(old);
		for (i = 0; i < tallest; i++) {
			float ry = by + i * (ST_ROW + ST_GAP), ei = StatIn(10 + min(i, 10), 0.03f, 0.5f), o2 = PushAlpha(ei);
			qwl_text_t l = TLabel(WP(10), COL_FG_2), v = THead(WP(15), COL_WHITE), k = TS(F_BODY, WP(11), 0, COL_FG_DIM);
			l.track = 0.2f;
			if (i < n) {   // combat
				qwl_rect_t r = Rect(a.x, ry, a.w, ST_ROW);
				UI_Card(r, COL_ROW);
				UI_TextBox(Rect(r.x + WP(16), r.y, r.w, r.h), l, HA_LEFT, VA_MIDDLE, rows[i].l);
				UI_TextBox(Rect(r.x, r.y, r.w - WP(16), r.h), v, HA_RIGHT, VA_MIDDLE, rows[i].v);
			}
			if (i < QWL_WEAPONS) {   // accuracy, a bar for it
				qwl_rect_t r = Rect(b.x, ry, b.w, ST_ROW);
				int acc = C.weapons[i].accuracy;
				float o3 = PushAlpha(acc < 0 && !C.weapons[i].kills ? 0.4f : 1.0f), bx = r.x + WP(64), bw = r.w - WP(64) - WP(150);
				float fill = acc > 0 ? acc / 100.0f * EaseOutQuint(StatIn(11 + i, 0.04f, 0.9f)) : 0;
				UI_Card(r, COL_ROW);
				UI_TextBox(Rect(r.x + WP(16), r.y, r.w, r.h), l, HA_LEFT, VA_MIDDLE, UI_Upper(qwl_weapon_ids[i]));
				UI_NineSliceTint(Rect(bx, r.y + r.h / 2 - WP(3), bw, WP(6)), WP(3), "rr-white", COL_BAND, 1.0f);
				if (fill > 0) UI_NineSliceTint(Rect(bx, r.y + r.h / 2 - WP(3), max(WP(6), bw * fill), WP(6)), WP(3), "rr-white", COL_ACCENT, 1.0f);
				v.color = acc >= 0 ? COL_WHITE : COL_FG_FAINT;
				UI_TextBox(Rect(r.x, r.y, r.w - WP(80), r.h), v, HA_RIGHT, VA_MIDDLE, acc >= 0 ? va("%d%%", acc) : "-");
				UI_TextBox(Rect(r.x, r.y, r.w - WP(16), r.h), k, HA_RIGHT, VA_MIDDLE, FmtThousands(C.weapons[i].kills));
				PopAlpha(o3);
			}
			if (i < C.map_count) {   // a map: its win rate as a bar, a streak flagged
				qwl_rect_t r = Rect(m.x, ry, m.w, ST_ROW);
				int mwr = C.maps[i].winrate;
				color_t c = mwr >= 50 ? COL_WIN : COL_LOSS;
				float bx = r.x + WP(124), bw = r.w - WP(124) - WP(170), grow = EaseOutQuint(StatIn(11 + i, 0.03f, 0.9f));
				UI_Card(r, COL_ROW);
				UI_TextFit(r.x + WP(16), r.y + (r.h - UI_CapHeight(l)) / 2, l, WP(104), UI_Upper(C.maps[i].map));
				UI_NineSliceTint(Rect(bx, r.y + r.h / 2 - WP(3), bw, WP(6)), WP(3), "rr-white", COL_BAND, 1.0f);
				UI_NineSliceTint(Rect(bx, r.y + r.h / 2 - WP(3), max(WP(6), bw * max(2, mwr) / 100.0f * grow), WP(6)), WP(3), "rr-white", c, 1.0f);
				v.color = c;
				UI_TextBox(Rect(r.x, r.y, r.w - WP(90), r.h), v, HA_RIGHT, VA_MIDDLE, va("%d%%", mwr));
				UI_TextBox(Rect(r.x, r.y, r.w - WP(16), r.h), k, HA_RIGHT, VA_MIDDLE, va("%d-%d", C.maps[i].wins, C.maps[i].losses));
				if (C.maps[i].streak >= 3) UI_PicTint(Rect(r.x + r.w - WP(76), r.y + r.h / 2 - WP(7), WP(14), WP(14)), "icon-flame", COL_ACCENT_HOT, 1.0f);
			}
			PopAlpha(o2);
		}
		y = by + tallest * (ST_ROW + ST_GAP);
	}
	return y;
}

// ---- MASTERY ----------------------------------------------------------------

static void Draw_MasteryCard(qwl_rect_t r, const qwl_achs_t *A, int f, int idx)
{
	const char *names[5] = { "COMMON", "RARE", "EPIC", "LEGENDARY", "MYTHIC" };
	int cur = A->fams[f].current, n = A->fams[f].tier_count, tier = 0, i, goal;
	qbool maxed;
	float pct, e = TabIn(1 + idx, 0.045f, 0.6f), old = PushAlpha(e);
	int prev, next;
	color_t id;
	char key[24];
	for (i = 0; i < n; i++) if (cur >= A->fams[f].tiers[i].threshold) tier = i + 1;
	maxed = tier >= n;
	goal = maxed ? n - 1 : tier;
	prev = tier > 0 ? A->fams[f].tiers[tier - 1].threshold : 0;
	next = maxed ? A->fams[f].tiers[n - 1].threshold : A->fams[f].tiers[tier].threshold;
	pct = maxed ? 1.0f : bound(0.0f, (cur - prev) / (float)max(1, next - prev), 1.0f);
	id = tier > 0 ? RarityColor(A->fams[f].tiers[tier - 1].rarity, 255) : COL_LOCKED_LIT;

	r = ROffset(r, 0, WP(10) * (1 - e));
	UI_Card(r, COL_ROW);   // flat, as every card: no rim, no line along its top

	// header: art, name + tier, the count
	{
		qwl_rect_t art = Rect(r.x + WP(16), r.y + WP(16), WP(64), WP(64));
		qwl_text_t nt = THead(WP(19), COL_WHITE), st = TLabel(WP(9.5f), COL_FG_DIM), ct = THead(WP(28), tier > 0 ? COL_WHITE : COL_FG_FAINT);
		const char *wkey = A->fams[f].id;
		float x = art.x + art.w + WP(14);
		st.track = 0.15f;
		strlcpy(key, wkey, sizeof(key));
		if (strstr(key, "-kills")) *strstr(key, "-kills") = '\0';
		UI_Card(art, COL_BAND);   // its art on a dark square, lit from below in the rarity reached
		UI_PicTint(Rect(art.x, art.y + art.h * 0.3f, art.w, art.h * 0.7f), "vwash", id, tier > 0 ? 0.35f : 0.12f);
		if (UI_PicExists(va("mastery/%s", key))) UI_Pic(art, va("mastery/%s", key), 1.0f);
		else UI_TextBox(art, THead(WP(16), id), HA_CENTER, VA_MIDDLE, va("%c", toupper(A->fams[f].name[0])));
		UI_TextFit(x, art.y + WP(12), nt, r.w - (x - r.x) - WP(110), A->fams[f].name);
		{
			float sx = x;
			if (tier > 0) {
				qwl_text_t tt = st;
				tt.color = id;
				sx += UI_TextAt(sx, art.y + WP(42), tt, names[A->fams[f].tiers[tier - 1].rarity]);
				sx += UI_TextAt(sx, art.y + WP(42), st, "  -  ");
			}
			UI_TextFit(sx, art.y + WP(42), st, r.x + r.w - WP(16) - sx, UI_Upper(A->fams[f].unit));
		}
		UI_TextBox(Rect(r.x, art.y + WP(10), r.w - WP(16), 0), ct, HA_RIGHT, VA_TOP, FmtThousands(cur));
	}

	// the climb
	{
		float bx = r.x + WP(16), bw = r.w - WP(32), by = r.y + WP(118), grow = EaseOutQuint(TabIn(2 + idx, 0.05f, 1.1f));
		qwl_text_t tl = TLabel(WP(9.5f), id), pt = THead(WP(13), id);
		tl.track = 0.15f;
		UI_TextAt(bx, by - WP(17), tl, maxed ? "MASTERED" : va("TO %s", names[A->fams[f].tiers[goal].rarity]));
		UI_TextBox(Rect(bx, by - WP(18), bw, 0), pt, HA_RIGHT, VA_TOP, va("%d%%", (int)(pct * 100 + 0.5f)));
		UI_NineSlice(Rect(bx, by, bw, WP(7)), WP(3.5f), "rr-bg", 1.0f);
		if (pct * grow > 0.005f) {
			qwl_rect_t fill = Rect(bx, by, max(WP(7), bw * pct * grow), WP(7));
			float sh = (float)fmod(curtime * 0.38 + idx * 0.12, 1.6);
			UI_PicTint(Rect(fill.x - WP(6), fill.y - WP(8), fill.w + WP(12), WP(23)), "glow-line", id, 0.6f);
			UI_NineSliceTint(fill, WP(3.5f), "rr-white", id, 1.0f);
			// a sheen sweeping along the fill
			if (sh < 1.0f) {
				UI_ClipBegin(fill);
				UI_Fill(Rect(fill.x - fill.w * 0.35f + sh * fill.w * 1.7f, fill.y, fill.w * 0.25f, fill.h), QWL_RGB(0xffffff, 70));
				UI_ClipEnd();
			}
		}
		UI_TextBox(Rect(bx, by + WP(14), bw, 0), TLabel(WP(9), COL_FG_2), HA_RIGHT, VA_TOP, maxed ? "MAXED" : va("%s TO GO", FmtThousands(next - cur)));
	}

	// tier ladder: rarity names, diamonds lit as reached, thresholds
	{
		float ly = r.y + r.h - WP(60), cw = (r.w - WP(32)) / max(1, n);
		UI_Fill(Rect(r.x + WP(16), ly - WP(10), r.w - WP(32), 1), COL_RULE);
		for (i = 0; i < n; i++) {
			float cx = r.x + WP(16) + cw * (i + 0.5f);
			int rr = A->fams[f].tiers[i].rarity;
			qbool done = cur >= A->fams[f].tiers[i].threshold, act = !done && i == tier;
			color_t c = done || act ? RarityColor(rr, 255) : COL_LOCKED;
			qwl_text_t nl = TLabel(WP(8.5f), c);
			nl.track = 0.06f;
			UI_TextBox(Rect(cx - cw / 2, ly, cw, 0), nl, HA_CENTER, VA_TOP, names[rr]);
			if (done) UI_PicTint(Rect(cx - WP(9), ly + WP(10), WP(18), WP(18)), "diamond", c, 1.0f);
			else if (act) UI_PicTint(Rect(cx - WP(9), ly + WP(10), WP(18), WP(18)), "diamond-ring", c, 0.6f + 0.4f * (float)sin(curtime * 3.9));
			else UI_PicTint(Rect(cx - WP(7), ly + WP(12), WP(14), WP(14)), "diamond-ring", COL_LOCKED_DEEP, 1.0f);
			UI_TextBox(Rect(cx - cw / 2, ly + WP(34), cw, 0), TS(F_BODY, WP(10.5f), 0, done ? c : act ? COL_FG_2 : COL_LOCKED), HA_CENTER, VA_TOP, FmtK(A->fams[f].tiers[i].threshold));
		}
	}
	PopAlpha(old);
}

static float Draw_MasteryTab(float x0, float y0, float w, const char *who)
{
	static qwl_achs_t snap;   // kept between frames: refreshed only when it changes
	qwl_achs_t *A = &snap;
	const int cols = 4;   // four across: the page is wide (career, four; arsenal, two rows of four)
	float y = y0, cw = (w - (cols - 1) * WP(14)) / cols, ch = WP(218);
	int g, i, k, earned = 0, total = 0;
	QWL_API_Achievements(who, A);
	if (A->state != QWL_LADDER_READY) {
		qwl_text_t t = TLabel(WP(11), A->state == QWL_LADDER_FAILED ? COL_LOSS : COL_FG_DIM);
		t.track = 0.3f;
		UI_TextAt(x0 + WP(4), y + WP(10), t, A->state == QWL_LADDER_FAILED ? "MASTERY UNAVAILABLE" : "LOADING MASTERY...");
		return y + WP(60);
	}
	for (i = 0; i < A->fam_count; i++) for (k = 0; k < A->fams[i].tier_count; k++) {
		total++;
		earned += A->fams[i].current >= A->fams[i].tiers[k].threshold;
	}
	for (g = 0; g < 2; g++) {
		int n = 0;
		{   // the section's title, the overview's way
			qwl_text_t h = TLabel(WP(10), COL_FG_DIM);
			h.track = 0.25f;
			Draw_OvTitle(x0, y, w, g ? "ARSENAL" : "CAREER");
			UI_TextBox(Rect(x0, y, w, OV_TITLE), h, HA_RIGHT, VA_MIDDLE, g ? "WEAPON KILLS" : va("%d / %d TIERS", earned, total));
			y += OV_TITLE + WP(12);
		}
		for (i = 0; i < A->fam_count; i++) {
			qbool weapon = strstr(A->fams[i].id, "-kills") != NULL;
			if (weapon != (g == 1)) continue;
			Draw_MasteryCard(Rect(x0 + (n % cols) * (cw + WP(14)), y + (n / cols) * (ch + WP(14)), cw, ch), A, i, n + g * 4);
			n++;
		}
		y += ((n + cols - 1) / cols) * (ch + WP(14)) + WP(22);
	}
	return y;
}

// ---- ACHIEVEMENTS -----------------------------------------------------------

// After Overwatch's: what's earned and the rarities down the left (the one
// picked filled), a filter (a dropdown), and the feats two across, each a
// card: its emblem in a dark block, its name and what it takes, earned or
// not along its foot, its rarity on the right.

static const char *const ach_cats[6] = { "ALL", "COMMON", "RARE", "EPIC", "LEGENDARY", "MYTHIC" };
static const char *const ach_filters[3] = { "ALL", "EARNED", "LOCKED" };

static void Draw_FeatCard(qwl_rect_t r, const char *id, const char *name, const char *desc, int rarity, qbool earned, int idx)
{
	color_t c = RarityColor(rarity, 255);
	float e = TabIn(2 + min(idx, 20), 0.03f, 0.55f), old = PushAlpha(e);
	qwl_rect_t em;
	r = ROffset(r, 0, WP(8) * (1 - e));
	em = Rect(r.x, r.y, r.h, r.h);
	UI_Card(r, COL_ROW);
	UI_Card(em, COL_BAND);
	UI_Fill(Rect(em.x + em.w - 2 * QWL_RADIUS_SOFT, em.y, 2 * QWL_RADIUS_SOFT, em.h), COL_BAND);   // square where it meets the text
	if (UI_PicExists(va("ach/%s", id))) UI_Pic(RInset(em, r.h * 0.14f), va("ach/%s", id), earned ? 1.0f : 0.3f);
	else UI_PicTint(RCentered(em, r.h * 0.3f, r.h * 0.3f), earned ? "icon-check" : "icon-lock", earned ? c : COL_FG_FAINT, 1.0f);
	{
		float x = em.x + em.w + WP(18), tw = r.x + r.w - x - WP(18);
		qwl_text_t nt = THead(WP(15), earned ? COL_WHITE : COL_FG_2), rt = TLabel(WP(9), c), st = TLabel(WP(10), earned ? COL_WIN : COL_FG_FAINT);
		rt.track = 0.25f; st.track = 0.2f;
		UI_TextFit(x, r.y + WP(16), nt, tw - WP(110), name);
		UI_TextBox(Rect(x, r.y + WP(17), tw, 0), rt, HA_RIGHT, VA_TOP, UI_Upper(ach_cats[1 + bound(0, rarity, 4)]));
		if (desc && desc[0]) {
			qwl_rect_t clip = Rect(x, r.y + WP(36), tw, r.h - WP(36) - WP(30));
			UI_ClipBegin(clip);
			UI_Paragraph(x, r.y + WP(40), TBody(WP(12), earned ? COL_FG_2 : COL_FG_DIM), tw, WP(17), desc);
			UI_ClipEnd();
		}
		UI_TextAt(x, r.y + r.h - WP(24), st, earned ? "EARNED" : "LOCKED");
	}
	PopAlpha(old);
}

static float Draw_AchievementsTab(float x0, float y0, float w, const char *who)
{
	static qwl_achs_t snap;   // kept between frames: refreshed only when it changes
	qwl_achs_t *A = &snap;
	float lw = w * 0.2f, gap = WP(36), gx = x0 + lw + gap, gw = w - lw - gap, y = y0, e, old;
	int i, k = 0, idx = 0, got[6] = { 0 }, all[6] = { 0 };
	QWL_API_Achievements(who, A);
	if (A->state != QWL_LADDER_READY) {
		qwl_text_t t = TLabel(WP(11), A->state == QWL_LADDER_FAILED ? COL_LOSS : COL_FG_DIM);
		t.track = 0.3f;
		UI_TextAt(x0 + WP(4), y + WP(10), t, A->state == QWL_LADDER_FAILED ? "ACHIEVEMENTS UNAVAILABLE" : "LOADING ACHIEVEMENTS...");
		return y + WP(60);
	}
	for (i = 0; i < A->count; i++) {
		int rr = 1 + bound(0, A->items[i].rarity, 4);
		all[0]++; all[rr]++;
		got[0] += A->items[i].earned; got[rr] += A->items[i].earned;
	}

	// what's earned, the rarities
	e = TabIn(0, 0, 0.6f); old = PushAlpha(e);
	UI_TextAt(x0, y0 + WP(8), THead(WP(26), COL_WHITE), va("%d / %d EARNED", A->earned, A->count));
	for (i = 0; i < 6; i++) {
		qwl_rect_t row = Rect(x0, y0 + WP(52) + i * WP(60), lw, WP(52));
		qbool sel = i == ach_cat, hot = UI_Hover() == HIT_ACAT0 + i;
		UI_GrowBegin(HIT_ACAT0 + i, row);   // under the pointer all of it grows a little
		UI_Card(row, sel ? COL_ACCENT : hot ? COL_ROW_HOT : COL_ROW);
		if (i && !sel) UI_Fill(Rect(row.x, row.y + WP(14), WP(3), row.h - WP(28)), RarityColor(i - 1, 255));
		UI_TextBox(Rect(row.x + WP(18), row.y, row.w, row.h), THead(WP(17), COL_WHITE), HA_LEFT, VA_MIDDLE, ach_cats[i]);
		UI_TextBox(Rect(row.x, row.y, row.w - WP(18), row.h), TS(F_DISPLAY, WP(14), 0.02f, sel ? COL_WHITE : COL_FG_2), HA_RIGHT, VA_MIDDLE, va("%d/%d", got[i], all[i]));
		UI_Region(HIT_ACAT0 + i, row);
		UI_GrowEnd();
	}
	PopAlpha(old);

	// the feats, two across: earned first, as the web lists them
	y += WP(42) + WP(18);
	{
		float cw = (gw - WP(14)) / 2, ch = WP(118);
		int pass;
		for (pass = 0; pass < 2; pass++) {
			if ((pass == 0 && ach_filter == 2) || (pass == 1 && ach_filter == 1)) continue;
			for (i = 0; i < A->count; i++) {
				if (A->items[i].earned != (pass == 0)) continue;
				if (ach_cat && A->items[i].rarity != ach_cat - 1) continue;
				Draw_FeatCard(Rect(gx + (k % 2) * (cw + WP(14)), y + (k / 2) * (ch + WP(12)), cw, ch), A->items[i].id, A->items[i].name, A->items[i].desc, A->items[i].rarity, A->items[i].earned, idx++);
				k++;
			}
		}
		if (!k) {
			qwl_text_t t = TLabel(WP(10), COL_FG_DIM);
			t.track = 0.25f;
			UI_Card(Rect(gx, y, gw, WP(90)), COL_ROW);
			UI_TextBox(Rect(gx, y, gw, WP(90)), t, HA_CENTER, VA_MIDDLE, ach_filter == 1 ? "NONE EARNED HERE YET" : "NOTHING HERE");
			k = 2;
			ch = WP(90) - WP(12);
		}
		y += ((k + 1) / 2) * (ch + WP(12));
	}
	// the filter last: open, it lies over the cards
	e = TabIn(0, 0, 0.6f); old = PushAlpha(e);
	UI_Dropdown(Rect(gx, y0, WP(240), WP(42)), HIT_AFILT, ach_filters, 3, ach_filter, prof_drop == 3);
	PopAlpha(old);
	return max(y, y0 + WP(52) + 6 * WP(60));
}

// ---- RELICS -----------------------------------------------------------------

// The relic catalog (frontend tokens/relics.ts): art, name, kind, rarity.
typedef struct { const char *id, *name, *kind, *rarity, *blurb; unsigned light; float aspect; } qwl_relic_def_t;
static const qwl_relic_def_t relic_defs[] = {
	{ "beta-tester", "Beta Tester", "EVENT", "RARE", "Played 10+ games during the QWLeague beta.", 0x60a5fa, 471 / 720.0f },
};

static const qwl_relic_def_t *RelicDef(const char *id)
{
	int i;
	for (i = 0; i < (int)(sizeof(relic_defs) / sizeof(relic_defs[0])); i++) if (!strcmp(relic_defs[i].id, id)) return &relic_defs[i];
	return NULL;
}

// A relic on its plinth: a column of its light, the art floating over a lit
// ring, motes rising.
static void Draw_RelicStand(qwl_rect_t r, const qwl_relic_def_t *d, float e, float scale, int seed)
{
	color_t c = QWL_RGB(d->light, 255);
	float cx = r.x + r.w / 2, base = r.y + r.h, ah = r.h * 0.74f * scale, aw = ah * d->aspect;
	float bob = (float)sin(curtime * 1.3 + seed) * WP(6) * scale;
	int i;
	UI_PicTint(Rect(cx - r.w * 0.42f, r.y + r.h * 0.05f, r.w * 0.84f, r.h * 0.95f), "relic-beam", c, 0.55f * e);
	UI_PicTint(Rect(cx - r.w * 0.6f, r.y - r.h * 0.05f, r.w * 1.2f, r.h * 0.9f), "glow-white", c, 0.18f * e);
	UI_PicTint(Rect(cx - WP(150) * scale, base - WP(44) * scale, WP(300) * scale, WP(88) * scale), "relic-plinth", c, 0.9f * e);
	for (i = 0; i < 9; i++) {
		float u = (float)fmod(curtime * (0.12 + 0.03 * (i % 3)) + Hash01(seed * 31 + i), 1.0);
		float mx = cx + (Hash01(seed * 17 + i * 7) - 0.5f) * WP(220) * scale, my = base - WP(20) - u * r.h * 0.8f;
		UI_Circle(mx, my, WP(1.6f) * scale, QWL_RGB(d->light, (int)(200 * sin(u * M_PI) * e)));
	}
	UI_Pic(Rect(cx - aw / 2, base - WP(36) * scale - ah + bob - WP(24) * (1 - e), aw, ah), va("relics/%s", d->id), e);
}

static float Draw_RelicsTab(float x0, float y0, float w, const char *who, const char *display)
{
	static qwl_relics_t R;
	qwl_rect_t room;
	float e = TabIn(0, 0, 0.7f), old = PushAlpha(e), y;
	int i;
	QWL_API_Relics(who, &R);
	room = Rect(x0, y0, w, R.state == QWL_LADDER_READY && R.count ? WP(990) : WP(420));
	UI_NineSlice(room, WP(14), "rr-panel", 1.0f);
	// the room: a faint grid of columns, dark at the edges
	for (i = 1; i < 12; i++) UI_Fill(Rect(room.x + room.w * i / 12, room.y + WP(2), 1, room.h - WP(4)), QWL_RGB(0xffffff, 5));
	UI_NineSlice(room, WP(14), "rim-border", 0.9f);
	{
		qwl_text_t k = TLabel(WP(9), COL_FG_DIM), t = THead(WP(30), COL_WHITE), p = TS(F_BODY, WP(10.5f), 0, COL_FG_DIM);
		const char *cnt = va("%d relic%s", R.count, R.count == 1 ? "" : "s");
		float pw = UI_TextWidth(p, cnt) + WP(24);
		k.track = 0.45f;
		UI_TextAt(room.x + WP(32), room.y + WP(32), k, "TROPHY ROOM");
		UI_TextAt(room.x + WP(32), room.y + WP(52), t, va("%s'S RELICS", UI_Upper(display)));
		UI_NineSlice(Rect(room.x + room.w - WP(32) - pw, room.y + WP(60), pw, WP(22)), WP(11), "rr-surface-2", 1.0f);
		UI_TextBox(Rect(room.x + room.w - WP(32) - pw, room.y + WP(60), pw, WP(22)), p, HA_CENTER, VA_MIDDLE, cnt);
	}
	y = room.y + WP(110);
	if (R.state != QWL_LADDER_READY) {
		UI_TextBox(Rect(room.x, y + WP(160), room.w, 0), TLabel(WP(11), COL_FG_DIM), HA_CENTER, VA_TOP, R.state == QWL_LADDER_FAILED ? "RELICS UNAVAILABLE" : "LOADING...");
	}
	else if (!R.count) {
		UI_TextBox(Rect(room.x, y + WP(140), room.w, 0), THead(WP(20), COL_FG_2), HA_CENTER, VA_TOP, "AN EMPTY ROOM");
		UI_TextBox(Rect(room.x, y + WP(172), room.w, 0), TBody(WP(12), COL_FG_DIM), HA_CENTER, VA_TOP, "Relics are won: tournaments, season finishes, special awards and events.");
	}
	else {
		// the centre plinth holds the first; the rest stand in the niches below
		const qwl_relic_def_t *d = RelicDef(R.items[0].id);
		float hero_e = TabIn(1, 0, 0.9f);
		if (d) {
			qwl_rect_t stand = Rect(room.x + room.w / 2 - WP(200), y, WP(400), WP(420));
			color_t c = QWL_RGB(d->light, 255);
			qwl_rect_t pl = Rect(room.x + room.w / 2 - WP(144), y + WP(436), WP(288), WP(122));
			qwl_text_t kt = TLabel(WP(8.5f), c), nt = THead(WP(20), COL_WHITE), bt = TBody(WP(11.5f), COL_FG_2), et = TLabel(WP(8), COL_FG_DIM);
			kt.track = 0.3f; et.track = 0.3f;
			Draw_RelicStand(stand, d, hero_e, 1.0f, 3);
			UI_NineSlice(pl, WP(8), "rr-surface", 0.95f);
			UI_NineSliceTint(pl, WP(8), "rim-white", c, 0.25f);
			UI_TextBox(Rect(pl.x, pl.y + WP(18), pl.w, 0), kt, HA_CENTER, VA_TOP, va("%s  -  %s", d->rarity, d->kind));
			UI_TextBox(Rect(pl.x, pl.y + WP(36), pl.w, 0), nt, HA_CENTER, VA_TOP, UI_Upper(d->name));
			UI_TextBox(Rect(pl.x + WP(10), pl.y + WP(66), pl.w - WP(20), 0), bt, HA_CENTER, VA_TOP, R.items[0].context[0] ? R.items[0].context : d->blurb);
			UI_TextBox(Rect(pl.x, pl.y + WP(94), pl.w, 0), et, HA_CENTER, VA_TOP, va("EARNED  %s", FmtDate(R.items[0].earned_at, "%b %Y")));
		}
		y += WP(590);
		// four niches
		for (i = 0; i < 4; i++) {
			float nw = (room.w - WP(64) - 3 * WP(14)) / 4, ne = TabIn(3 + i, 0.07f, 0.6f), o2 = PushAlpha(ne);
			qwl_rect_t n = Rect(room.x + WP(32) + i * (nw + WP(14)), y + WP(10) * (1 - ne), nw, WP(250));
			const qwl_relic_def_t *nd = i + 1 < R.count ? RelicDef(R.items[i + 1].id) : NULL;
			qwl_text_t lt = TLabel(WP(8.5f), COL_FG_DIM);
			lt.track = 0.35f;
			UI_NineSlice(n, WP(10), "rr-surface", 0.7f);
			UI_NineSlice(n, WP(10), "rim-border", 0.7f);
			if (nd) Draw_RelicStand(Rect(n.x, n.y + WP(10), n.w, n.h - WP(56)), nd, ne, 0.5f, 7 + i);
			else {
				// the silhouette of what could stand here
				const qwl_relic_def_t *ghost = &relic_defs[0];
				float gh = WP(130), gw = gh * ghost->aspect;
				UI_PicTint(Rect(n.x + n.w / 2 - gw / 2, n.y + WP(36), gw, gh), va("relics/%s", ghost->id), QWL_RGB(0x000000, 255), 0.55f);
				UI_PicTint(Rect(n.x + n.w / 2 - WP(60), n.y + WP(160), WP(120), WP(30)), "relic-plinth", COL_BORDER_STRONG, 0.6f);
			}
			UI_Fill(Rect(n.x, n.y + n.h - WP(40), n.w, 1), COL_RULE);
			UI_TextBox(Rect(n.x, n.y + n.h - WP(40), n.w, WP(40)), lt, HA_CENTER, VA_MIDDLE, nd ? UI_Upper(nd->name) : "EMPTY");
			PopAlpha(o2);
		}
	}
	PopAlpha(old);
	return room.y + room.h;
}

// Whose profile is up: the pressed player's, else the signed-in one's.
static const char *ProfileWho(void)
{
	static char who[64];
	qwl_me_t me = QWL_API_Me();
	strlcpy(who, prof_user[0] ? prof_user : me.username, sizeof(who));
	return who;
}
// ---- the header, on every tab -----------------------------------------------
//
// Overwatch's layout, our own card: the player's profile card (their living
// cover, their portrait in its frame) stands on the left; across it, at its
// middle, a banner — cut on a slant at its end, large hexes in the accent
// fading out from behind the card. On it: the name big, the clans under it
// on their own banners; the main mode, said plainly, its tier's sigil
// living; and their whole record, all modes, said so.

#define PH_CARD WP(180)                // the card's width (3:4): the header's height is its
#define PH_BAN  WP(150)                // the banner's height, centred on the card
#define PH_SLANT (96.0f / 256.0f)       // the banner's end: across per down (slant-cap)

// The mode they've played most: the header speaks for it.
static int ProfileMainMode(const qwl_profile_t *P)
{
	int i, best = 0, most = -1;
	for (i = 0; i < QWL_PROFILE_MODES; i++) {
		int g = P->modes[i].wins + P->modes[i].losses;
		if (g > most) { most = g; best = i; }
	}
	return best;
}

// A clan's colours, for its banner: the profile names the clan, the clans'
// directory has its kit. Looked up once a clan (not every frame); one the
// directory doesn't hold keeps the default kit.
typedef struct { char slug[48]; int top, bottom; qbool known; } qwl_clan_look_t;
static qwl_clan_look_t clan_looks[2];   // [0] their 4on4 clan, [1] their 2on2

static const qwl_clan_look_t *ClanLook(int k, const char *slug)
{
	qwl_clan_look_t *L = &clan_looks[k];
	if (strcmp(L->slug, slug)) {
		memset(L, 0, sizeof(*L));
		strlcpy(L->slug, slug, sizeof(L->slug));
		L->top = 4; L->bottom = 13;   // red over blue until it's found
	}
	if (!L->known && slug[0]) {
		static qwl_clans_t dir;
		int i;
		QWL_API_Clans(k ? "2on2" : "4on4", &dir);
		for (i = 0; i < dir.count; i++) {
			if (strcmp(dir.clans[i].slug, slug)) continue;
			L->top = dir.clans[i].topcolor;
			L->bottom = dir.clans[i].bottomcolor;
			break;
		}
		L->known = i < dir.count || dir.state == QWL_LADDER_READY || dir.state == QWL_LADDER_FAILED;
	}
	return L;
}

// A figure over its label, left at x, as wide as the wider; returns that width.
static float Draw_HeadFigure(float x, float top, const char *value, const char *label, color_t c)
{
	qwl_text_t v = THead(WP(24), c), l = TLabel(WP(8.5f), COL_FG_DIM);
	float w;
	l.track = 0.3f;
	w = max(UI_TextWidth(v, value), UI_TextWidth(l, label));
	UI_TextBox(Rect(x, top, w, 0), v, HA_CENTER, VA_TOP, value);
	UI_TextBox(Rect(x, top + UI_CapHeight(v) + WP(11), w, 0), l, HA_CENTER, VA_TOP, label);
	return w;
}

// Every mode they're ranked in, best first, as many as fit in r, under a
// COMPETITIVE head, as Overwatch's rank plates: a plate washed in the tier's
// colour from its left, its right end pointed (a pennant laid down); the emblem
// (living) larger than the plate, over its left end; the mode over the tier;
// its place on the ladder at its end.
static void Draw_RankedModes(qwl_rect_t r, const qwl_profile_t *P)
{
	int order[QWL_PROFILE_MODES], n = 0, i, j;
	qwl_text_t hd = TLabel(WP(9), COL_FG_DIM), md = TLabel(WP(8.5f), COL_WHITE), tn = THead(WP(14), COL_WHITE);
	float ph = WP(44), em = WP(70), tw = WP(236), tg = WP(10), slant = ph * 0.42f, x = r.x, top, cy;   // slant: the point's length
	hd.track = 0.3f; md.track = 0.25f; tn.track = 0.03f;
	for (i = 0; i < QWL_PROFILE_MODES; i++) {   // ranked, by points (insertion: seven at most)
		if (!P->modes[i].played) continue;
		for (j = n; j > 0 && P->modes[order[j - 1]].elo < P->modes[i].elo; j--) order[j] = order[j - 1];
		order[j] = i;
		n++;
	}
	top = r.y + (r.h - (UI_CapHeight(hd) + WP(8) + em)) / 2;
	UI_TextAt(x, top, hd, n ? "COMPETITIVE" : "NOT RANKED YET");
	cy = top + UI_CapHeight(hd) + WP(8) + em / 2;
	for (i = 0; i < n; i++) {
		int ti = TierByElo(P->modes[order[i]].elo);
		color_t tc = QWL_RGB(tiers[ti].hex, 255);
		qwl_rect_t pl = Rect(x + em * 0.4f, cy - ph / 2, tw - em * 0.4f - slant, ph);
		float tx = x + em + WP(8), ty = cy - (UI_CapHeight(md) + WP(8) + UI_CapHeight(tn)) / 2;
		if (x + tw > r.x + r.w) {   // no room for this one: how many more
			UI_TextBox(Rect(x, cy - ph / 2, 0, ph), THead(WP(18), COL_FG_2), HA_LEFT, VA_MIDDLE, va("+%d", n - i));
			break;
		}
		// the plate: its body and its point (two triangles, its upper and lower half), the tier's colour washed in from the left
		UI_Fill(pl, COL_ROW_HOT);
		{   // a pixel into the body: the triangles' soft edge would leave a seam
			float px = 1.0f / qwl_ui.s;
			UI_PicTint(Rect(pl.x + pl.w - px, pl.y, slant + px, ph / 2), "slant-cap-v", COL_ROW_HOT, 1.0f);
			UI_PicTint(Rect(pl.x + pl.w - px, pl.y + ph / 2, slant + px, ph / 2), "slant-cap", COL_ROW_HOT, 1.0f);
		}
		UI_PicTint(Rect(pl.x, pl.y, pl.w * 0.85f, ph), "hwash", tc, 0.32f);
		UI_Fill(Rect(pl.x, pl.y, WP(3), ph), tc);
		// the emblem over its left end, larger than it
		Draw_TierBadge(Rect(x, cy - em / 2, em, em), ti, true);
		{   // its place on the ladder at the plate's end, in the place's colour
			const qwl_pmode_t *pm = &P->modes[order[i]];
			qwl_text_t rk = THead(WP(22), RankColor(pm->rank, COL_WHITE));
			float rw = 0;
			if (pm->rank > 0) {
				const char *rs = va("#%d", pm->rank);
				rw = UI_TextWidth(rk, rs) + WP(10);
				UI_TextAt(pl.x + pl.w - UI_TextWidth(rk, rs), cy - UI_CapHeight(rk) / 2, rk, rs);
			}
			UI_TextAt(tx, ty, md, UI_Upper(qwl_mock_modes[order[i]].label));
			tn.color = COL_WHITE;
			UI_TextFit(tx, ty + UI_CapHeight(md) + WP(8), tn, pl.x + pl.w - rw - tx, tiers[ti].label);
		}
		x += tw + tg;
	}
}

static void Draw_ProfileHeader(qwl_rect_t r, const qwl_profile_t *P, const qwl_card_t *wear, qbool own)
{
	qwl_rect_t card = Rect(r.x, r.y, PH_CARD, PH_CARD * 4 / 3);
	// with the hex frame the portrait leads, as Overwatch's does: a slimmer
	// band, the frame larger and breaking out over its top and foot
	qbool hexed = own && qwl_hexframe.integer;
	float banh = hexed ? WP(112) : PH_BAN;
	float slant = banh * PH_SLANT, by = card.y + (card.h - banh) / 2, x, ranked_x;
	qwl_rect_t ban = Rect(r.x + PH_CARD / 2, by, r.w - PH_CARD / 2 - slant, banh);   // from behind the card's middle; its slanted end after
	int mm = ProfileMainMode(P), ti = TierByElo(P->modes[mm].elo);
	color_t tier = QWL_RGB(tiers[ti].hex, 255);   // their main mode's: the card's light

	// the banner: its body and slanted end, the hexes out from behind the card, an accent line along its top and foot
	UI_Fill(ban, COL_ROW);
	UI_PicTint(Rect(ban.x + ban.w, ban.y, slant, ban.h), "slant-cap-v", COL_ROW, 1.0f);
	UI_PicTint(Rect(ban.x, ban.y, ban.w * 0.7f, WP(2)), "hwash", COL_ACCENT, 0.9f);
	UI_PicTint(Rect(ban.x, ban.y + ban.h - WP(2), ban.w * 0.4f, WP(2)), "hwash", COL_ACCENT, 0.5f);

	// the card: the tier's light behind it, a shadow under it, then the card itself (no name: it's on the banner);
	// qwl_hexframe 1 (dev, this machine only): your own shows the animated hex frame and its hero instead
	if (hexed) {
		Draw_HexFrame(RCentered(card, WP(206), WP(206)), HFRAME_OVERLOAD, wear->avatar, "hooded", FX_PROFILE_HEX);
	}
	else {
		qwl_card_t c = *wear;
		UI_PicTint(RInset(card, -card.w * 0.6f), "glow-white", tier, 0.3f);
		UI_Drop(card, 22, 1.0f);
		c.name = "";
		UI_ProfileCard(card, &c);
	}

	x = card.x + card.w + WP(36);
	// the name and flag; their clans under them, each on its banner
	{
		qwl_text_t nm = THead(WP(46), COL_WHITE), cn = TS(F_DISPLAY, WP(14), 0.02f, COL_WHITE), cm = TLabel(WP(8), COL_FG_DIM);
		qbool any = P->clans[0].name[0] || P->clans[1].name[0];
		float bw = WP(22), bh = WP(31), ny = by + (banh - UI_CapHeight(nm) - (any ? WP(18) + bh : 0)) / 2, nw, cx = x;
		int k;
		nm.track = 0.01f; cm.track = 0.3f;
		nw = UI_TextAt(x, ny, nm, P->username);
		nw += WP(14) + Draw_Flag(x + nw + WP(14), ny + UI_CapHeight(nm) / 2, P->country);
		for (k = 0; k < 2; k++) {
			const qwl_clan_look_t *L;
			float cy = ny + UI_CapHeight(nm) + WP(18), tw;
			if (!P->clans[k].name[0]) continue;
			L = ClanLook(k, P->clans[k].slug);
			Draw_Banner(Rect(cx, cy, bw, bh), P->clans[k].name, P->clans[k].team, L->top, L->bottom, 0.2f);
			tw = UI_TextAt(cx + bw + WP(10), cy + WP(3), cn, P->clans[k].name);
			UI_TextAt(cx + bw + WP(10), cy + WP(3) + UI_CapHeight(cn) + WP(7), cm, k ? "2ON2 CLAN" : "4ON4 CLAN");
			cx += bw + WP(10) + max(tw, UI_TextWidth(cm, "4ON4 CLAN")) + WP(26);
		}
		x += max(nw, cx - x) + WP(40);
	}
	UI_Fill(Rect(x, by + WP(30), 1, banh - WP(60)), COL_RULE_STRONG);
	x += WP(40);

	ranked_x = x;   // the modes they're ranked in go here, once the record's place on the right is known

	// their whole record, all modes (said so over it), right-aligned; their Twitch at the end
	{
		qwl_text_t hd = TLabel(WP(9), COL_FG_DIM);
		float right = ban.x + ban.w - WP(10), top, fx, gw = 0;
		int i, wins = 0, games = 0;
		char m[16], wr[16];
		hd.track = 0.3f;
		for (i = 0; i < QWL_PROFILE_MODES; i++) { wins += P->modes[i].wins; games += P->modes[i].wins + P->modes[i].losses; }
		strlcpy(m, FmtThousands(games), sizeof(m));
		snprintf(wr, sizeof(wr), games ? "%d%%" : "-", games ? (int)(100.0f * wins / games + 0.5f) : 0);
		if (P->twitch[0]) {
			qwl_text_t t = TLabel(WP(10), COL_WHITE);
			float bw = WP(34) + UI_TextWidth(t, "TWITCH") + WP(18);
			qwl_rect_t b = Rect(right - bw, by + (banh - WP(38)) / 2, bw, WP(38));
			t.track = 0.2f;
			UI_Card(b, UI_Hover() == HIT_PTWITCH ? COL_TWITCH_HOT : COL_TWITCH);
			UI_Pic(Rect(b.x + WP(12), b.y + b.h / 2 - WP(8), WP(16), WP(16)), "icon-twitch", 1.0f);
			UI_TextBox(Rect(b.x + WP(34), b.y, b.w, b.h), t, HA_LEFT, VA_MIDDLE, "TWITCH");
			UI_Region(HIT_PTWITCH, b);
			right = b.x - WP(36);
		}
		{   // their widths first, to right-align them as a group
			qwl_text_t v = THead(WP(24), 0), l = TLabel(WP(8.5f), 0);
			l.track = 0.3f;
			gw = max(UI_TextWidth(v, m), UI_TextWidth(l, "MATCHES")) + max(UI_TextWidth(v, wr), UI_TextWidth(l, "WIN RATE")) + WP(30);
			top = by + (banh - (UI_CapHeight(hd) + WP(16) + UI_CapHeight(v) + WP(11) + UI_CapHeight(l))) / 2;
		}
		fx = right - gw;
		if (fx < ranked_x + WP(200)) fx = right;   // no room for the record: the modes first
		else {
			UI_Fill(Rect(fx - WP(40), by + WP(30), 1, banh - WP(60)), COL_RULE_STRONG);
			UI_TextAt(fx, top, hd, "ALL MODES");
		top += UI_CapHeight(hd) + WP(16);
			fx += Draw_HeadFigure(fx, top, m, "MATCHES", COL_WHITE) + WP(30);
			Draw_HeadFigure(fx, top, wr, "WIN RATE", COL_WHITE);
			fx = right - gw - WP(56);
		}
		Draw_RankedModes(Rect(ranked_x, by, fx - ranked_x, banh), P);
	}
}

// ---- OVERVIEW -----------------------------------------------------------------
//
// After Overwatch's, in three columns, each under a title of its own (its
// dropdown on the title's row). Matches played in every mode, a bar each
// (press one to look at it); the mode looked at: its season in three figures
// and its last three matches (the map, who against, the score, the points it
// moved, when); and its maps compared, a filled bar each, by win rate or by
// games. A mode picked switches them; nothing replays.

static const char *const map_metric_labels[2] = { "WIN RATE", "GAMES" };

#define OV_LAST  3        // the last matches shown: the page fits without a scroll

// The overview; *mode_box / *metric_box: where its dropdowns go (drawn last,
// over the rest). Returns its bottom.
// What's of the mode picked: in from the tab's arrival or the mode's, whichever was last.
static float ModeIn(int i, float step, float dur)
{
	return Stagger(ViewClock(max(mode_t0, prof_tab_t0)), i, step, dur);
}

static float Draw_OverviewTab(float x0, float y0, float w, const qwl_profile_t *P, const char *who, qwl_rect_t *mode_box, qwl_rect_t *metric_box, float dt)
{
	float gap = WP(44), lw = w * 0.27f, rw = w * 0.33f, mw = w - lw - rw - 2 * gap;
	float lx = x0, mx = lx + lw + gap, rx = mx + mw + gap, bottom = y0, top = y0 + OV_TITLE + WP(18);   // the columns' top, under their titles
	int i, games[QWL_PROFILE_MODES], total = 0, most = 1;
	float e, old;
	for (i = 0; i < QWL_PROFILE_MODES; i++) {
		games[i] = P->modes[i].wins + P->modes[i].losses;
		total += games[i];
		most = max(most, games[i]);
	}

	// matches played, every mode
	{
		float y = top;
		e = TabIn(0, 0, 0.5f); old = PushAlpha(e);
		Draw_OvTitle(lx, y0, lw, "MATCHES PLAYED");
		UI_TextBox(Rect(lx, y0, lw, OV_TITLE), THead(WP(30), COL_WHITE), HA_RIGHT, VA_MIDDLE, FmtThousands(total));
		PopAlpha(old);
		for (i = 0; i < QWL_PROFILE_MODES; i++) {   // the rows' ground
			e = TabIn(1 + i, 0.04f, 0.5f); old = PushAlpha(e);
			UI_GrowBegin(HIT_POROW0 + i, Rect(lx, y + i * WP(66), lw, WP(60)));
			UI_Card(Rect(lx, y + i * WP(66), lw, WP(60)), UI_Hover() == HIT_POROW0 + i ? COL_ROW_HOT : COL_ROW);
			UI_GrowEnd();
			PopAlpha(old);
		}
		UI_Glide(&mode_glide, y + prof_mode * WP(66), WP(60), dt, 18.0f);   // the highlight, easing to the mode picked
		e = TabIn(1 + prof_mode, 0.04f, 0.5f); old = PushAlpha(e);
		{   // grown as its row is
			qwl_rect_t hl = Rect(lx, mode_glide.x, lw, WP(60));
			UI_GrowBegin(HIT_POROW0 + prof_mode, hl);
			UI_Card(hl, COL_ROW_TOP);
			UI_Fill(Rect(hl.x, hl.y, WP(3), hl.h), COL_ACCENT);
			UI_GrowEnd();
		}
		PopAlpha(old);
		for (i = 0; i < QWL_PROFILE_MODES; i++) {
			qwl_rect_t row = Rect(lx, y, lw, WP(60)), bar;
			qbool sel = i == prof_mode, hot = UI_Hover() == HIT_POROW0 + i;
			qwl_text_t lb = THead(WP(16), sel || hot ? COL_WHITE : COL_FG), ct = TS(F_DISPLAY, WP(13), 0.02f, sel ? COL_WHITE : COL_FG_2);
			float th = WP(42);
			e = TabIn(1 + i, 0.04f, 0.5f); old = PushAlpha(e);
			UI_GrowBegin(HIT_POROW0 + i, row);   // ...its contents with it
			UI_PicRounded(Rect(row.x + WP(10), row.y + (row.h - th) / 2, th, th), va("tile-%s", qwl_profile_mode_ids[i]), 432.0f / 222.0f, QWL_RADIUS_SOFT, games[i] ? 1.0f : 0.35f);
			UI_TextAt(row.x + WP(10) + th + WP(14), row.y + WP(13), lb, UI_Upper(qwl_mock_modes[i].label));
			UI_TextBox(Rect(row.x, row.y + WP(14), row.w - WP(14), 0), ct, HA_RIGHT, VA_TOP, games[i] == 1 ? "1 MATCH" : va("%d MATCHES", games[i]));
			bar = Rect(row.x + WP(10) + th + WP(14), row.y + row.h - WP(17), row.w - th - WP(38), WP(6));
			UI_NineSliceTint(bar, WP(3), "rr-white", COL_SURFACE_3, 1.0f);
			if (games[i]) UI_NineSliceTint(Rect(bar.x, bar.y, max(WP(6), bar.w * games[i] / most), bar.h), WP(3), "rr-white", sel ? COL_ACCENT : COL_FG_DIM, 1.0f);
			UI_Region(HIT_POROW0 + i, row);
			UI_GrowEnd();
			PopAlpha(old);
			y += WP(60) + WP(6);
		}
		bottom = max(bottom, y);
	}

	// the mode looked at: its season, its last matches
	{
		const qwl_pmode_t *pm = &P->modes[prof_mode];
		int ti = TierByElo(pm->elo), g = games[prof_mode], n = 0, k;
		qwl_rect_t box = Rect(mx, top, mw, WP(232));
		float y;
		*mode_box = Rect(mx + mw - WP(240), y0, WP(240), OV_DROP);
		e = TabIn(0, 0, 0.5f); old = PushAlpha(e);
		{
			qwl_season_t S;
			QWL_API_Season(&S);
			Draw_OvTitle(mx, y0, mw - WP(250), S.number > 0 ? va("SEASON %d", S.number) : "SEASON");
		}
		PopAlpha(old);
		{   // three tiles, Overwatch's: its picture, the figure big, a rule, what it is, a line under
			qwl_text_t v = THead(WP(38), COL_WHITE), l = TLabel(WP(10.5f), COL_FG_2), sub = TS(F_BODY, WP(12), 0.02f, COL_FG_DIM);
			float tg = WP(10), tw = (mw - 2 * tg) / 3, ih = WP(66);
			int wr = g ? (int)(100.0f * pm->wins / g + 0.5f) : 0;
			char fig[3][24], lab[3][24], det[3][32];
			l.track = 0.25f;
			strlcpy(fig[0], pm->played ? FmtThousands(pm->elo) : "-", sizeof(fig[0]));
			strlcpy(lab[0], pm->played ? va("%s", UI_Upper(tiers[ti].label)) : "UNRANKED", sizeof(lab[0]));
			strlcpy(det[0], pm->peak ? va("Peak %s points", FmtThousands(pm->peak)) : "", sizeof(det[0]));
			strlcpy(fig[1], pm->qwlr >= 0 ? va("%.2f", pm->qwlr) : "-", sizeof(fig[1]));
			strlcpy(lab[1], "AVERAGE QWLR", sizeof(lab[1]));
			strlcpy(det[1], pm->qwlr >= 0 ? va("%s", UI_QwlrTier(pm->qwlr)) : "No rated matches yet", sizeof(det[1]));
			strlcpy(fig[2], g ? va("%d%%", wr) : "-", sizeof(fig[2]));
			strlcpy(lab[2], "WIN RATE", sizeof(lab[2]));
			strlcpy(det[2], g ? va("%d wins  -  %d losses", pm->wins, pm->losses) : "", sizeof(det[2]));
			for (i = 0; i < 3; i++) {
				// two parts, Overwatch's: a stage for its emblem (the emblem's colour, a light from below,
				// the hexes faint, a glow behind it) and a bar of that colour; under it, the figure big,
				// what it is, a line
				qwl_rect_t t, st;
				color_t sc = i == 0 ? QWL_RGB(tiers[ti].hex, 255) : i == 1 ? COL_ACCENT : COL_ACCENT_HOT;
				float ic, fy;
				e = ModeIn(1 + i, 0.06f, 0.6f); old = PushAlpha(e);
				t = Rect(mx + i * (tw + tg) + WP(16) * (1 - e), box.y, tw, box.h);
				st = Rect(t.x, t.y, t.w, WP(104));
				UI_Card(t, COL_ROW);
				UI_Card(st, COL_BAND);
				UI_Fill(Rect(st.x, st.y + st.h - 2 * QWL_RADIUS_SOFT, st.w, 2 * QWL_RADIUS_SOFT), COL_BAND);   // square at its foot
				UI_ClipBegin(st);
				UI_PicTint(Rect(st.x - st.w * 0.2f, st.y, WP(900) * st.h / WP(150), st.h), "banner-hex", sc, 0.12f);
				UI_ClipEnd();
				UI_PicTint(Rect(st.x, st.y + st.h * 0.2f, st.w, st.h * 0.8f), "vwash", sc, 0.3f);
				ic = st.y + st.h / 2;
				UI_PicTint(RCentered(Rect(t.x + t.w / 2, ic, 0, 0), ih * 2.4f, ih * 2.0f), "glow-white", sc, 0.22f);
				UI_Fill(Rect(st.x, st.y + st.h, st.w, WP(2)), sc);
				if (i == 0) {   // the tier's sigil, living
					if (pm->played) Draw_TierBadge(Rect(t.x + (t.w - ih) / 2, ic - ih / 2, ih, ih), ti, true);
					else UI_Pic(Rect(t.x + (t.w - ih) / 2, ic - ih / 2, ih, ih), va("tier-%s", tiers[ti].name), 0.35f);
				}
				else if (i == 1) UI_Pic(RCentered(Rect(t.x + t.w / 2, ic, 0, 0), ih * 0.86f, ih * 0.86f), "icon-qwlr", pm->qwlr >= 0 ? 1.0f : 0.35f);   // QWLR's emblem
				else UI_Sprite(RCentered(Rect(t.x + t.w / 2, ic, 0, 0), ih * 1.1f, ih * 1.1f), "ring-arc", g ? (int)(wr * e + 0.5f) : 0, 11, 101, 1.0f);   // a ring that much full, filling
				v.color = i == 1 ? (pm->qwlr >= 0 ? QwlrColor(pm->qwlr) : COL_FG_FAINT) : COL_WHITE;
				fy = st.y + st.h + WP(2) + (t.y + t.h - (st.y + st.h + WP(2)) - (UI_CapHeight(v) + WP(14) + UI_CapHeight(l) + WP(10) + UI_CapHeight(sub))) / 2;
				UI_TextBox(Rect(t.x, fy, t.w, 0), v, HA_CENTER, VA_TOP, fig[i]);
				UI_TextBox(Rect(t.x, fy + UI_CapHeight(v) + WP(14), t.w, 0), l, HA_CENTER, VA_TOP, lab[i]);
				UI_TextBox(Rect(t.x, fy + UI_CapHeight(v) + WP(14) + UI_CapHeight(l) + WP(10), t.w, 0), sub, HA_CENTER, VA_TOP, det[i]);
				PopAlpha(old);
			}
		}

		// its last five matches
		y = box.y + box.h + WP(28);
		{
			qwl_text_t h = THead(WP(17), COL_WHITE), hc = TLabel(WP(9), COL_FG_DIM);
			for (k = 0; k < P->match_count && n < OV_LAST; k++) n += !strcmp(P->matches[k].mode, qwl_profile_mode_ids[prof_mode]);
			h.track = 0.02f; hc.track = 0.3f;
			e = ModeIn(4, 0.06f, 0.5f); old = PushAlpha(e);
			UI_TextAt(mx, y, h, n == 1 ? "LAST MATCH" : n ? va("LAST %d MATCHES", n) : "LAST MATCHES");
			UI_TextBox(Rect(mx, y + UI_CapHeight(h) - UI_CapHeight(hc), mw, 0), hc, HA_RIGHT, VA_TOP, UI_Upper(qwl_mock_modes[prof_mode].label));
			y += UI_CapHeight(h) + WP(14);
			if (!n) {
				UI_Card(Rect(mx, y, mw, WP(70)), COL_ROW);
				UI_TextBox(Rect(mx, y, mw, WP(70)), hc, HA_CENTER, VA_MIDDLE, P->state == QWL_LADDER_READY ? "NO MATCHES IN THIS MODE YET" : "LOADING...");
				y += WP(70);
			}
			PopAlpha(old);
			for (n = 0, k = 0; k < P->match_count && n < OV_LAST; k++) {
				if (strcmp(P->matches[k].mode, qwl_profile_mode_ids[prof_mode])) continue;
				e = ModeIn(5 + n, 0.06f, 0.5f); old = PushAlpha(e);
				Draw_MatchRow(Rect(mx + WP(16) * (1 - e), y, mw, WP(58)), &P->matches[k], n, false);
				PopAlpha(old);
				y += WP(58) + WP(6);
				n++;
			}
			bottom = max(bottom, y);
		}
	}

	// its maps compared
	{
		static qwl_career_t C;
		int order[QWL_CAREER_MAPS], k, j, n;
		float best = 1, y = top;
		QWL_API_Career(who, qwl_profile_mode_ids[prof_mode], &C);
		*metric_box = Rect(rx + rw - WP(200), y0, WP(200), OV_DROP);
		e = TabIn(0, 0, 0.5f); old = PushAlpha(e);
		Draw_OvTitle(rx, y0, rw - WP(210), "MAP COMPARISON");
		PopAlpha(old);
		n = min(C.map_count, 10);
		for (k = 0; k < C.map_count; k++) order[k] = k;
		for (k = 1; k < C.map_count; k++) {   // by the metric, highest first (insertion: a dozen at most)
			int v = order[k];
			float mv = map_metric ? (float)(C.maps[v].wins + C.maps[v].losses) : (float)C.maps[v].winrate;
			for (j = k - 1; j >= 0; j--) {
				int u = order[j];
				if ((map_metric ? (float)(C.maps[u].wins + C.maps[u].losses) : (float)C.maps[u].winrate) >= mv) break;
				order[j + 1] = u;
			}
			order[j + 1] = v;
		}
		for (k = 0; k < n; k++) best = max(best, map_metric ? (float)(C.maps[order[k]].wins + C.maps[order[k]].losses) : 100.0f);
		if (!n) {
			qwl_text_t t = TLabel(WP(10), COL_FG_DIM);
			t.track = 0.25f;
			UI_Card(Rect(rx, y, rw, WP(90)), COL_ROW);
			UI_TextBox(Rect(rx, y, rw, WP(90)), t, HA_CENTER, VA_MIDDLE, C.state == QWL_LADDER_READY || C.state == QWL_LADDER_FAILED ? "NO MAPS PLAYED IN THIS MODE YET" : "LOADING...");
			y += WP(90);
		}
		for (k = 0; k < n; k++) {
			const char *map = C.maps[order[k]].map, *pic = va("mapshot/%s", map);
			int g = C.maps[order[k]].wins + C.maps[order[k]].losses;
			float v = map_metric ? (float)g : (float)C.maps[order[k]].winrate, rh = WP(54);
			qwl_rect_t row = Rect(rx, y, rw, rh), bar = Rect(rx + rh, y, rw - rh, rh);
			float fw = max(QWL_RADIUS_SOFT, bar.w * v / best);
			e = Stagger(ViewClock(max(max(mode_t0, maps_t0), prof_tab_t0)), 1 + k, 0.05f, 0.5f); old = PushAlpha(e);
			row = ROffset(row, WP(16) * (1 - e), 0);
			bar = ROffset(bar, WP(16) * (1 - e), 0);
			// one piece: the map's art runs on under the bar (its rounded right end hidden there); the bar's
			// left end square against it, its right end soft
			UI_PicRounded(Rect(row.x, row.y, rh + 2 * QWL_RADIUS_SOFT, rh), UI_PicExists(pic) ? pic : "mapshot/_none", 16.0f / 9.0f, QWL_RADIUS_SOFT, 1.0f);
			UI_Card(bar, COL_ROW);
			UI_Fill(Rect(bar.x, bar.y, 2 * QWL_RADIUS_SOFT, bar.h), COL_ROW);
			UI_Card(Rect(bar.x, bar.y, fw, bar.h), k == 0 ? COL_ACCENT : COL_ROW_ME);
			UI_Fill(Rect(bar.x, bar.y, min(fw, 2 * QWL_RADIUS_SOFT), bar.h), k == 0 ? COL_ACCENT : COL_ROW_ME);
			UI_TextBox(Rect(bar.x + WP(16), bar.y, bar.w, bar.h), THead(WP(16), COL_WHITE), HA_LEFT, VA_MIDDLE, UI_Upper(map));
			UI_TextBox(Rect(bar.x, bar.y, bar.w - WP(16), bar.h), THead(WP(16), COL_WHITE), HA_RIGHT, VA_MIDDLE,
			           map_metric ? va("%d", g) : va("%d%%", C.maps[order[k]].winrate));
			PopAlpha(old);
			y += rh + WP(6);
		}
		bottom = max(bottom, y);
	}
	return bottom;
}

static void Draw_Profile(float dt)
{
	qwl_me_t me = QWL_API_Me();
	static qwl_profile_t snap;   // kept between frames: refreshed only when it changes
	qwl_profile_t *P = &snap;
	const char *who = ProfileWho();
	qbool own = !prof_user[0];
	float m = max(48.0f, CW * 0.05f), x0 = m, w = CW - 2 * m, y0, cy, e, old, bottom;
	qwl_rect_t mode_box = Rect(0, 0, 0, 0), metric_box = Rect(0, 0, 0, 0);

	QWL_API_Profile(who, P);
	if (!P->username[0]) strlcpy(P->username, who, sizeof(P->username));
	if (own && P->state != QWL_LADDER_READY) {
		strlcpy(P->avatar, me.avatar_id, sizeof(P->avatar));
		strlcpy(P->cover, me.cover_id, sizeof(P->cover));
		strlcpy(P->frame, me.frame_id, sizeof(P->frame));
	}
	else if (P->state != QWL_LADDER_READY) {
		int sd = Seed_Find(who);
		if (sd >= 0) {
			strlcpy(P->avatar, seeds[sd].avatar, sizeof(P->avatar));
			strlcpy(P->cover, seeds[sd].cover, sizeof(P->cover));
			strlcpy(P->frame, seeds[sd].frame, sizeof(P->frame));
		}
	}
	else Seed_Player(who, P->avatar, P->cover, P->frame);
	QWL_API_Clips(who, "new", "", &prof_clips);   // the CLIPS tab's count (the top bar's)

	// the page scrolls under the top bar, header and all
	UI_ScrollStep(&prof_scroll, dt);
	y0 = BAR_H + WP(30) - prof_scroll.pos;
	e = HeaderIn(0, 0, 0.7f); old = PushAlpha(e);
	{   // what they wear; on CUSTOMIZATION, the item picked tried on (the snapshot left as it is)
		const qwl_item_t *it = own && prof_tab == PROF_CUSTOM ? Customization_Preview() : NULL;
		qwl_card_t wear;
		wear.name = P->username; wear.avatar = P->avatar; wear.cover = P->cover; wear.frame = P->frame; wear.online = P->online;
		if (it && it->kind == QWL_KIND_AVATAR) wear.avatar = it->id;
		else if (it && it->kind == QWL_KIND_COVER) wear.cover = it->id;
		else if (it) wear.frame = it->id;
		Draw_ProfileHeader(Rect(x0, y0 + WP(18) * (1 - e), w, PH_CARD * 4 / 3), P, &wear, own);
	}
	PopAlpha(old);

	cy = y0 + PH_CARD * 4 / 3 + WP(40);
	switch (prof_tab) {
	case 0:
		bottom = Draw_OverviewTab(x0, cy, w, P, who, &mode_box, &metric_box, dt);
		break;
	case 1:
		bottom = cy + Draw_MatchTable(x0, cy, w, P);
		break;
	case 2:
		bottom = Draw_StatsTab(x0, cy, w, P, who, dt);
		break;
	case 3:
		bottom = Draw_MasteryTab(x0, cy, w, who);
		break;
	case 4:
		bottom = Draw_AchievementsTab(x0, cy, w, who);
		break;
	case 5:
		bottom = Draw_RelicsTab(x0, cy, w, who, P->username);
		break;
	case PROF_CLIPS:
		bottom = Draw_ClipsTab(x0, cy, w, who, dt);
		break;
	default:
		bottom = own ? Draw_Customization(x0, cy, w) : cy;
		break;
	}

	// how far the page can scroll: its bottom, plus air, past the footer line
	prof_scroll.max = max(0.0f, bottom + prof_scroll.pos + WP(30) - PAGE_BOTTOM);
	// content fades out into the footer rather than being cut by it
	Draw_ScrollShade(&prof_scroll, 0, CW);
	if (P->state == QWL_LADDER_FAILED) {
		qwl_text_t t = TLabel(8, COL_LOSS);
		t.track = 0.3f;
		UI_TextBox(Rect(0, BAR_H + 10, x0 + w, 0), t, HA_RIGHT, VA_TOP, va("PROFILE UNAVAILABLE  -  %s", P->error));
	}
	if (own && prof_tab == PROF_CUSTOM) Draw_CustomizationBar();
	// the tabs' dropdowns last: open, they lie over the rest
	if (prof_tab == 1) {
		const char *hl[QWL_PROFILE_MODES + 1];
		int i;
		hl[0] = "ALL MODES";
		for (i = 0; i < QWL_PROFILE_MODES; i++) hl[i + 1] = qwl_mock_modes[i].label;
		e = TabIn(0, 0, 0.5f); old = PushAlpha(e);
		UI_Dropdown(Rect(x0 + w - WP(240), cy, WP(240), OV_DROP), HIT_HMODE, hl, QWL_PROFILE_MODES + 1, hist_mode, prof_drop == 5);
		PopAlpha(old);
	}
	if (prof_tab == 2) {
		const char *sl[QWL_PROFILE_MODES + 1];
		int i;
		sl[0] = "OVERALL";
		for (i = 0; i < QWL_PROFILE_MODES; i++) sl[i + 1] = qwl_mock_modes[i].label;
		e = TabIn(0, 0, 0.5f); old = PushAlpha(e);
		UI_Dropdown(Rect(x0, cy, WP(280), WP(42)), HIT_SMODE, sl, QWL_PROFILE_MODES + 1, stat_mode, prof_drop == 4);
		PopAlpha(old);
	}
	if (prof_tab == 0) {
		const char *ml[QWL_MODES];
		int i;
		for (i = 0; i < QWL_MODES; i++) ml[i] = qwl_mock_modes[i].label;
		e = TabIn(0, 0, 0.5f); old = PushAlpha(e);
		UI_Dropdown(metric_box, HIT_POMET, map_metric_labels, 2, map_metric, prof_drop == 2);
		UI_Dropdown(mode_box, HIT_POMODE, ml, QWL_MODES, prof_mode, prof_drop == 1);
		PopAlpha(old);
	}
}

// ---------------------------------------------------------------------------
// the page

// The avatar is always your own profile, back leading to where you were.
static qbool Profile_Nav(void)
{
	Profile_Open(NULL);
	return true;
}

static qbool Profile_Click(int id)
{
	int was = prof_drop;
	if (prof_tab == PROF_CUSTOM && Customization_Click(id)) return true;
	prof_drop = 0;   // any click closes an open dropdown (its box toggles it, below)
	if (id >= HIT_POROW0 && id <= HIT_POROW6) Profile_Mode(id - HIT_POROW0);
	else if (id == HIT_POMODE) { prof_drop = was == 1 ? 0 : 1; UI_Sound(QWL_SND_TICK); }
	else if (id > HIT_POMODE && id <= HIT_POMODE + QWL_MODES) Profile_Mode(id - HIT_POMODE - 1);
	else if (id == HIT_POMET) { prof_drop = was == 2 ? 0 : 2; UI_Sound(QWL_SND_TICK); }
	else if (id == HIT_POMET + 1 || id == HIT_POMET + 2) {
		if (map_metric != id - HIT_POMET - 1) { map_metric = id - HIT_POMET - 1; maps_t0 = curtime; }
		UI_Sound(QWL_SND_TICK);
	}
	else if (id >= HIT_ACAT0 && id <= HIT_ACAT5) {
		if (ach_cat != id - HIT_ACAT0) { ach_cat = id - HIT_ACAT0; prof_tab_t0 = curtime; }
		UI_Sound(QWL_SND_TICK);
	}
	else if (id == HIT_AFILT) { prof_drop = was == 3 ? 0 : 3; UI_Sound(QWL_SND_TICK); }
	else if (id > HIT_AFILT && id < HIT_AFILT_LAST) {
		if (ach_filter != id - HIT_AFILT - 1) { ach_filter = id - HIT_AFILT - 1; prof_tab_t0 = curtime; }
		UI_Sound(QWL_SND_TICK);
	}
	else if (id == HIT_POMODE_LAST || id == HIT_POMET_LAST || id == HIT_AFILT_LAST) { /* outside an open dropdown: closed above */ }
	else if (id == HIT_PTWITCH) {
		static qwl_profile_t p;   // a snapshot copy, to read the channel from
		QWL_API_Profile(ProfileWho(), &p);
		if (p.twitch[0]) { QWL_API_OpenURL(va("https://www.twitch.tv/%s", p.twitch)); UI_Sound(QWL_SND_TICK); }
	}
	else if (id >= HIT_POPP0 && id <= HIT_POPP_LAST) Profile_Open(prof_opp[id - HIT_POPP0]);
	else if (id >= HIT_PMATCH0 && id <= HIT_PMATCH_LAST) MatchReport_Open(prof_match_ids[id - HIT_PMATCH0]);
	else if (id == HIT_HMODE) { prof_drop = was == 5 ? 0 : 5; UI_Sound(QWL_SND_TICK); }
	else if (id > HIT_HMODE && id < HIT_HMODE_LAST) {
		if (hist_mode != id - HIT_HMODE - 1) { hist_mode = id - HIT_HMODE - 1; prof_tab_t0 = curtime; UI_ScrollReset(&prof_scroll); }
		UI_Sound(QWL_SND_TICK);
	}
	else if (id == HIT_HMODE_LAST) { /* outside it: closed above */ }
	else if (id == HIT_SMODE) { prof_drop = was == 4 ? 0 : 4; UI_Sound(QWL_SND_TICK); }
	else if (id > HIT_SMODE && id < HIT_SMODE_LAST) {
		qwl_profile_t *P = (qwl_profile_t *)Q_calloc(1, sizeof(qwl_profile_t));
		QWL_API_Profile(ProfileWho(), P);
		Stat_Mode(id - HIT_SMODE - 1, P);
		Q_free(P);
	}
	else if (id == HIT_SMODE_LAST) { /* outside it: closed above */ }
	else return false;
	return true;
}

static qbool Profile_Key(int key, wchar unichar)
{
	if (key == K_ESCAPE && prof_drop) { prof_drop = 0; return true; }   // an open dropdown first
	if (key == K_LEFTARROW || key == K_RIGHTARROW) {
		if (prof_tab == 0) Profile_Mode(prof_mode + (key == K_RIGHTARROW ? 1 : -1));
		else Profile_Tab(prof_tab + (key == K_RIGHTARROW ? 1 : -1));
		return true;
	}
	return false;
}

static void Profile_Hover(int id)
{
	if (id >= HIT_POPP0 && id <= HIT_POPP_LAST) Prefetch_Player(prof_opp[id - HIT_POPP0]);
}

// qwl_profile [name [tab]]: a player's profile (yours for ""), a tab of it
static qbool Profile_Command(const char *name)
{
	if (strcmp(name, "qwl_profile")) return false;
	if (Cmd_Argc() > 1) Profile_Open(Cmd_Argv(1));
	else Profile_Show("", 0);
	if (Cmd_Argc() > 2) Profile_Tab(atoi(Cmd_Argv(2)));
	return true;
}

static void Profile_Persist(qwl_persist_t *p)
{
	PERSIST(p, prof_mode);
	PERSIST(p, prof_user);
	PERSIST(p, prof_tab);
	PERSIST(p, map_metric);
	PERSIST(p, hist_mode);
	PERSIST(p, ach_cat);
	PERSIST(p, ach_filter);
	Customization_Persist(p);
	PERSIST(p, stat_mode);
	PERSIST(p, prof_hist);
	PERSIST(p, prof_hist_n);
}

// Its tabs, in the top bar: a profile is a place stepped into (Overwatch's).
static const char *Profile_TabLabel(int i)
{
	static char clips[24];
	if (i == PROF_CUSTOM && prof_user[0]) return NULL;   // someone else's: no CUSTOMIZATION
	if (i != PROF_CLIPS || !prof_clips.total) return prof_tab_names[i];
	snprintf(clips, sizeof(clips), "CLIPS  %d", prof_clips.total);
	return clips;
}

static int Profile_TabNow(void)
{
	return prof_tab;
}

static const qwl_navtabs_t profile_topnav = { Profile_TabLabel, PROF_TABS, Profile_TabNow, Profile_Tab };

const qwl_page_t page_profile = { .draw = Draw_Profile, .nav = Profile_Nav, .click = Profile_Click, .key = Profile_Key, .scroll = &prof_scroll,
                                  .hover = Profile_Hover, .command = Profile_Command, .persist = Profile_Persist,
                                  .topnav = &profile_topnav, .back = Profile_Back };

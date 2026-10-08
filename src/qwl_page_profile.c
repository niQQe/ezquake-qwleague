/*
QWLeague screen — PROFILE, after Overwatch's career profile: a header (the
player's icon and banner) over the OVERVIEW / MATCHES / STATISTICS / MASTERY /
ACHIEVEMENTS / RELICS / CLIPS tabs, which hold the top bar.
*/

#include "qwl_menu.h"

enum {
	HIT_PMATCH0 = QWL_HITS_PROFILE, HIT_PMATCH_LAST = HIT_PMATCH0 + 49,   // match rows
	HIT_POPP0, HIT_POPP_LAST = HIT_POPP0 + 49,                 // their opponent's name
	HIT_PALL, HIT_PSEEALL, HIT_PTWITCH,
	HIT_SMODE, HIT_SMODE_LAST = HIT_SMODE + 2 + QWL_PROFILE_MODES,   // statistics: the mode's dropdown (box, overall + modes, outside)
	HIT_POROW0, HIT_POROW6 = HIT_POROW0 + 6,                   // overview: a mode's row
	HIT_POMODE, HIT_POMODE_LAST = HIT_POMODE + 1 + QWL_MODES,  // ...the mode's dropdown (its box, options, outside)
	HIT_POMET, HIT_POMET_LAST = HIT_POMET + 3,                 // ...the maps' metric's (its box, 2 options, outside)
	HIT_ACAT0, HIT_ACAT5 = HIT_ACAT0 + 5,                      // achievements: all, then a rarity
	HIT_AFILT, HIT_AFILT_LAST = HIT_AFILT + 4                  // ...the filter's dropdown (its box, 3 options, outside)
};

static int    prof_mode = 0;            // index into qwl_mock_modes / qwl_profile_mode_ids
static int    prof_drop;                // a dropdown open: 0 none, 1 the overview's mode, 2 its maps' metric, 3 the achievements' filter, 4 the statistics' mode
static int    map_metric;               // the maps compared by: 0 win rate, 1 games
static double mode_t0 = -10;            // the mode picked last: what's of it comes in anew from here
static double maps_t0 = -10;            // ...the maps' metric picked last: the maps alone come in anew
static qwl_glide_t mode_glide;          // the picked mode's highlight, easing to it (x: its row's top)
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

// The web's MatchList: date, mode, opponent, result, points, QWLR, maps.
#define PM_ROW_H   WP(76)
#define PM_ROW_GAP WP(8)
#define PM_DAY_H   WP(38)

// One match as a card: the result's colour along its left edge and washing
// in, the map's screen, VICTORY / DEFEAT over the mode, the score big, who
// it was against and on what, the points it moved, its QWLR, how long ago.
// Lights up and leans in under the pointer; opens the match report.
static void Draw_MatchCard(qwl_rect_t r, const qwl_pmatch_t *m, int slot)
{
	int id = HIT_PMATCH0 + slot, k, d = m->elo_after - m->elo_before;
	float kh = UI_HoverK(id), cy, x;
	color_t rc = m->won ? COL_WIN : COL_LOSS;
	qwl_rect_t art;
	cy = r.y + r.h / 2;
	prof_match_ids[slot] = m->id;
	UI_Region(id, r);

	UI_NineSlice(r, WP(10), "rr-surface-row", 1.0f);
	UI_NineSlice(r, WP(10), "rr-surface-row-hot", kh);
	UI_WashLeft(r, WP(10), rc, 0.12f + 0.12f * kh, WP(420));   // the result's colour washing in; stronger under the pointer
	// the result: a slim rounded pill inside the edge, not a bar against it
	UI_NineSliceTint(Rect(r.x + WP(9), r.y + WP(14), WP(4), r.h - WP(28)), WP(2), "rr-white", rc, 1.0f);

	// the maps: a dark well holding a slice of each map's screen, side by side
	// (one map fills it). The well is one solid colour, so the corner mask
	// that rounds the screens matches it exactly.
	art = Rect(r.x + WP(22), r.y + WP(8), (r.h - WP(16)) * 16 / 9, r.h - WP(16));
	{
		color_t well = COL_HOLE;
		int n = max(1, min(m->map_count, 3)), i;
		qwl_rect_t in = RInset(art, WP(2));
		float gap = WP(2), sw = (in.w - (n - 1) * gap) / n;
		UI_NineSliceTint(art, WP(8), "rr-white", well, 1.0f);
		for (i = 0; i < n; i++) {
			qwl_rect_t s = Rect(in.x + i * (sw + gap), in.y, sw, in.h);
			const char *pic = va("mapshot/%s", m->map_count ? m->maps[i] : m->map);
			float ah = s.h, aw = s.h * 16 / 9;
			UI_ClipBegin(s);
			UI_Pic(Rect(s.x + (s.w - aw) / 2, s.y, aw, ah), UI_PicExists(pic) ? pic : "mapshot/_none", 1.0f);
			UI_ClipEnd();
		}
		UI_NineSliceTint(in, WP(6), "rr-hole", well, 1.0f);
	}

	// the verdict, the mode under it
	x = art.x + art.w + WP(20);
	{
		qwl_text_t v = THead(WP(19), rc), md = TLabel(WP(8.5f), COL_FG_DIM);
		v.track = 0.12f; md.track = 0.3f;
		UI_TextAt(x, cy - WP(17), v, m->won ? "VICTORY" : "DEFEAT");
		UI_TextAt(x, cy + WP(7), md, m->mode);
	}

	// the score, big: ours in the result's colour
	{
		qwl_text_t s = TS(F_DISPLAY, WP(28), 0.02f, rc), s2 = TS(F_DISPLAY, WP(28), 0.02f, COL_FG_2), c = TS(F_DISPLAY, WP(16), 0, COL_FG_DIM);
		const char *a = va("%d", m->score_us), *b = va("%d", m->score_them);
		float sc = r.x + WP(340), cap = UI_CapHeight(s);
		UI_TextAt(sc - WP(12) - UI_TextWidth(s, a), cy - cap / 2, s, a);
		UI_TextBox(Rect(sc - WP(10), r.y, WP(20), r.h), c, HA_CENTER, VA_MIDDLE, ":");
		UI_TextAt(sc + WP(12), cy - cap / 2, s2, b);
	}

	// who against, and the maps
	x = r.x + WP(410);
	{
		qwl_text_t vs = TLabel(WP(8), COL_FG_DIM), ot, mp = TLabel(WP(8.5f), COL_FG_DIM);
		qbool single = m->opponents[0] && !strchr(m->opponents, ',');
		qbool ohot = single && UI_Hover() == HIT_POPP0 + slot;
		float vw, ow, room = r.x + r.w - WP(46) - WP(340) - WP(20) - x;   // up to the points column
		char maps[80] = "";
		vs.track = 0.3f; mp.track = 0.2f;
		ot = TBody(WP(14), ohot ? COL_ACCENT_HOT : COL_WHITE);
		for (k = 0; k < m->map_count; k++) {
			if (k) strlcat(maps, "  -  ", sizeof(maps));
			strlcat(maps, m->maps[k], sizeof(maps));
		}
		if (!m->opponents[0]) {
			// no one on record (an old import): the map is the line
			qwl_text_t mt = THead(WP(15), COL_WHITE);
			mt.track = 0.08f;
			UI_TextFit(x, cy - UI_CapHeight(mt) / 2, mt, room, maps[0] ? maps : m->map);
		}
		else {
			vw = UI_TextAt(x, cy - WP(14), vs, "VS") + WP(8);
			ow = min(UI_TextWidth(ot, m->opponents), room - vw);
			UI_TextFit(x + vw, cy - WP(15), ot, room - vw, m->opponents);
			if (single) {
				strlcpy(prof_opp[slot], m->opponents, sizeof(prof_opp[0]));
				if (ohot) UI_Fill(Rect(x + vw, cy + WP(1), ow, 1), COL_ACCENT_HOT);
				UI_Region(HIT_POPP0 + slot, Rect(x + vw - WP(4), cy - WP(19), ow + WP(8), WP(24)));
			}
			UI_TextFit(x, cy + WP(9), mp, room, maps[0] ? maps : m->map);
		}
	}

	// points moved, the rating, how long ago
	{
		float rx = r.x + r.w - WP(46);
		qwl_text_t ago = TLabel(WP(8.5f), COL_FG_2), dt = TS(F_BODY, WP(10.5f), 0, COL_FG_DIM);
		ago.track = 0.25f;
		UI_TextBox(Rect(rx - WP(110), cy - WP(17), WP(110), 0), ago, HA_RIGHT, VA_TOP, FmtAgo(m->when));
		// within the week: the day under "3 DAYS AGO"; older, the first line is the date and this its time
		UI_TextBox(Rect(rx - WP(110), cy + WP(5), WP(110), 0), dt, HA_RIGHT, VA_TOP, FmtDate(m->when, (double)time(NULL) - m->when < 7 * 86400 ? "%b %d  %H:%M" : "%H:%M"));
		UI_PicTint(Rect(r.x + r.w - WP(30) + WP(4) * kh, cy - WP(6), WP(12), WP(12)), "icon-chevron", kh > 0.5f ? COL_ACCENT_HOT : COL_FG_DIM, 0.4f + 0.6f * kh);
		{
			// the match's QWLR, labelled like the points; none: a dash
			qwl_text_t ql = TLabel(WP(7.5f), COL_FG_DIM);
			ql.track = 0.3f;
			UI_TextAt(rx - WP(190), cy - WP(19), ql, "QWLR");
			if (m->qwlr >= 0) UI_QwlrChip(Rect(rx - WP(190), cy - WP(4), WP(54), WP(22)), m->qwlr, WP(12));
			else UI_TextAt(rx - WP(190), cy, TS(F_DISPLAY, WP(16), 0, COL_FG_FAINT), "-");
		}
		if (m->elo_before) {
			qwl_text_t p = TS(F_DISPLAY, WP(22), 0.02f, COL_WHITE), lab = TLabel(WP(7.5f), COL_FG_DIM);
			float px = rx - WP(340);
			lab.track = 0.3f;
			UI_TextAt(px, cy - WP(19), lab, "POINTS");
			px += UI_TextAt(px, cy - WP(3), p, va("%d", m->elo_after)) + WP(10);
			UI_DeltaPill(px + WP(18), cy - WP(4), d, WP(10));
		}
	}
}

// The match history: day by day, newest first, each day headed with its
// date and record; every match a card (Draw_MatchCard).
static float Draw_MatchTable(float x0, float y0, float w, const qwl_profile_t *P, int max_rows, qbool full)
{
	int rows = min(P->match_count, max_rows), order[QWL_PROFILE_MATCHES], i, j;
	float y = y0;
	char day[16] = "";

	if (full) {
		Draw_PanelTitle(x0, y0 - WP(31), "MATCH HISTORY");
		if (P->match_total) {
			qwl_text_t c = TS(F_BODY, WP(11), 0, COL_FG_DIM);
			UI_TextAt(x0 + WP(13) + UI_TextWidth(TLabel(WP(14), 0), "MATCH HISTORY") + WP(30), y0 - WP(30), c,
			          va("%d of %d", rows, P->match_total));
		}
		Draw_PanelLink(x0 + w, y0 - WP(30), "FULL HISTORY ON THE WEB", HIT_PALL);
	}
	else {
		Draw_PanelTitle(x0, y0 - WP(31), "LAST MATCHES");
		Draw_PanelLink(x0 + w, y0 - WP(30), "SEE FULL MATCH HISTORY", HIT_PSEEALL);
	}
	if (!rows) {
		UI_Card(Rect(x0, y0, w, WP(100)), COL_ROW);
		UI_TextBox(Rect(x0, y0, w, WP(100)), TBody(WP(12), COL_FG_DIM), HA_CENTER, VA_MIDDLE, P->state == QWL_LADDER_READY ? "No matches yet." : "Loading...");
		return WP(100);
	}
	// newest first, whatever order they came in
	for (i = 0; i < P->match_count && i < QWL_PROFILE_MATCHES; i++) {
		for (j = i; j > 0 && P->matches[order[j - 1]].when < P->matches[i].when; j--) order[j] = order[j - 1];
		order[j] = i;
	}
	for (i = 0; i < rows; i++) {
		const qwl_pmatch_t *m = &P->matches[order[i]];
		float e = full ? TabIn(1 + min(i, 14), 0.025f, 0.5f) : HeaderIn(6 + i, 0.03f, 0.5f), old;
		if (strcmp(day, FmtDate(m->when, "%Y%m%d"))) {
			// a new day: its date, and how it went
			int wn = 0, ls = 0;
			qwl_text_t dh = TLabel(WP(9.5f), COL_FG_2), rec = TLabel(WP(9), COL_WIN), none = TLabel(WP(9), COL_FG_FAINT);
			strlcpy(day, FmtDate(m->when, "%Y%m%d"), sizeof(day));
			for (j = i; j < rows && !strcmp(day, FmtDate(P->matches[order[j]].when, "%Y%m%d")); j++) {
				if (P->matches[order[j]].won) wn++; else ls++;
			}
			dh.track = 0.3f; rec.track = 0.2f;
			old = PushAlpha(e);
			if (i) y += WP(10);
			if (y + PM_DAY_H > BAR_H && y < CH) {
				float tw = UI_TextAt(x0 + WP(2), y + WP(12), dh, FmtDate(m->when, "%A, %B %d"));
				float lw = UI_TextWidth(rec, va("%dW", wn)) + WP(8) + UI_TextWidth(rec, va("%dL", ls));
				none.track = 0.2f;
				UI_TextAt(x0 + w - lw, y + WP(12), wn ? rec : none, va("%dW", wn));
				rec.color = COL_LOSS;
				UI_TextAt(x0 + w - UI_TextWidth(rec, va("%dL", ls)), y + WP(12), ls ? rec : none, va("%dL", ls));
				UI_Pic(Rect(x0 + WP(2) + tw + WP(16), y + WP(17), w - tw - lw - WP(50), 1), "line-fade", 0.35f);
			}
			PopAlpha(old);
			y += PM_DAY_H;
		}
		old = PushAlpha(e);
		if (y + PM_ROW_H > BAR_H && y < CH) Draw_MatchCard(Rect(x0, y + WP(10) * (1 - e), w, PM_ROW_H), m, i);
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

static float Draw_StatsTab(float x0, float y0, float w, const qwl_profile_t *P, const char *who, float dt)
{
	static qwl_career_t C;   // kept between frames: refreshed only when it changes
	const float G = WP(20);   // the grid's gap: three columns, a row of panels each
	float y = y0, e, old, c1 = w * 0.24f, c3 = (w - c1 - 2 * G) * 0.45f, c2 = w - c1 - c3 - 2 * G, row_b;
	int i, wins = 0, losses = 0, games, wr;
	qbool awards;

	y += WP(42) + WP(20);   // the mode's dropdown above it (Draw_Profile draws it last: it opens over this)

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

	// ---- the first row: the win-rate gauge, six career figures, the match awards (team modes)
	awards = C.mvp_eligible > 0;
	{
		qwl_rect_t g = Rect(x0, y, c1, WP(296)), k = Rect(x0 + c1 + G, y, awards ? c2 : c2 + G + c3, WP(296));
		float cx = g.x + g.w / 2, cy = g.y + WP(150), rad = WP(62), sweep;
		qwl_text_t big = TS(F_DISPLAY, WP(40), 0.02f, COL_WHITE), pc = TS(F_DISPLAY, WP(20), 0, COL_ACCENT), lab = TLabel(WP(8), COL_FG_DIM);
		lab.track = 0.35f;
		e = StatIn(1, 0, 0.7f); old = PushAlpha(e);
		g = ROffset(g, 0, WP(12) * (1 - e));
		UI_Card(g, COL_ROW);
		UI_Pic(Rect(g.x - g.w * 0.3f, g.y - g.h * 0.5f, g.w * 1.2f, g.h * 1.1f), "glow-accent", 0.22f);
		UI_NineSlice(g, WP(12), "rim-accent", 0.55f);
		Draw_PanelHead(g, stat_mode ? va("%s WIN RATE", StatModeLabel(stat_mode)) : "OVERALL WIN RATE", NULL);
		cy = g.y + WP(150);
		// a baked sprite, a frame per percent (tools/qwl_assets.py ring_arc): the
		// ring's radius is 0.40 of its cell
		sweep = (wr >= 0 ? wr / 100.0f : 0) * EaseOutQuint(StatIn(2, 0, 1.1f));
		UI_Sprite(RCentered(Rect(cx, cy, 0, 0), rad / 0.40f, rad / 0.40f), "ring-arc", (int)(sweep * 100 + 0.5f), 11, 101, 1.0f);
		{
			const char *v = wr >= 0 ? va("%d", (int)(wr * EaseOutQuint(StatIn(2, 0, 1.1f)) + 0.5f)) : "-";
			float vw = UI_TextWidth(big, v), pw = wr >= 0 ? UI_TextWidth(pc, "%") : 0;
			UI_TextAt(cx - (vw + pw) / 2, cy - UI_CapHeight(big) / 2 - WP(6), big, v);
			if (wr >= 0) UI_TextAt(cx - (vw + pw) / 2 + vw + WP(2), cy - UI_CapHeight(big) / 2 - WP(6) + UI_CapHeight(big) - UI_CapHeight(pc), pc, "%");
			UI_TextBox(Rect(g.x, cy + UI_CapHeight(big) / 2 + WP(4), g.w, 0), lab, HA_CENTER, VA_TOP, "WIN RATE");
		}
		{
			struct { const char *v, *l; color_t c; } gs[3];
			char a[12], b[12], c[12];
			snprintf(a, sizeof(a), "%d", wins); snprintf(b, sizeof(b), "%d", losses); snprintf(c, sizeof(c), "%d", games);
			gs[0].v = a; gs[0].l = "WINS"; gs[0].c = COL_WIN;
			gs[1].v = b; gs[1].l = "LOSSES"; gs[1].c = COL_LOSS;
			gs[2].v = c; gs[2].l = "GAMES"; gs[2].c = COL_FG_2;
			for (i = 0; i < 3; i++) {
				float cw = (g.w - WP(32)) / 3, sx = g.x + WP(16) + cw * i;   // a third of the panel each
				qwl_text_t v = TS(F_DISPLAY, WP(19), 0.02f, gs[i].c);
				UI_TextBox(Rect(sx, g.y + WP(242), cw, 0), v, HA_CENTER, VA_TOP, gs[i].v);
				UI_TextBox(Rect(sx, g.y + WP(242) + UI_CapHeight(v) + WP(7), cw, 0), lab, HA_CENTER, VA_TOP, gs[i].l);
				if (i) UI_Fill(Rect(sx, g.y + WP(242), 1, WP(28)), COL_RULE_STRONG);
			}
		}
		PopAlpha(old);

		e = StatIn(2, 0, 0.7f); old = PushAlpha(e);
		k = ROffset(k, 0, WP(12) * (1 - e));
		Draw_Panel(k, "CAREER", va("%d MATCHES  -  %d MAPS", C.matches, C.maps_played));
		{
			const char *labels[6] = { "EFFICIENCY", "K / D", "AVG FRAGS", "MATCHES", "FRAGSTREAK", "QUAD SPREE" };
			const char *vals[6];
			char b[6][16];
			snprintf(b[0], 16, "%d%%", C.efficiency); snprintf(b[1], 16, "%.2f", C.kd); snprintf(b[2], 16, "%.1f", C.avg_frags);
			snprintf(b[3], 16, "%d", C.matches);
			snprintf(b[4], 16, "%s", C.best_spree > 0 ? va("%d", C.best_spree) : "-");
			snprintf(b[5], 16, "%s", C.best_quad_run > 0 ? va("%d", C.best_quad_run) : "-");
			for (i = 0; i < 6; i++) vals[i] = b[i];
			for (i = 0; i < 6; i++) {
				qwl_rect_t in = Rect(k.x + WP(20), k.y + WP(66), k.w - WP(40), k.h - WP(86));
				float ei = StatIn(3 + i, 0.04f, 0.5f), o2 = PushAlpha(ei);
				Draw_Well(ROffset(RCell(in, 3, 2, WP(12), i), 0, WP(8) * (1 - ei)), vals[i], labels[i], i == 0 ? COL_WIN : COL_WHITE, WP(30));
				PopAlpha(o2);
			}
		}
		PopAlpha(old);
	}
	if (awards) {
		qwl_rect_t r = Rect(x0 + c1 + c2 + 2 * G, y, c3, WP(296));
		char a[12], b[12], c[12];
		e = StatIn(4, 0, 0.6f); old = PushAlpha(e);
		Draw_Panel(r, "MATCH AWARDS", va("%d TEAM SERIES", C.mvp_eligible));
		snprintf(a, sizeof(a), "%d", C.match_mvps); snprintf(b, sizeof(b), "%d", C.map_mvps);
		snprintf(c, sizeof(c), "%d%%", (int)(100.0f * C.match_mvps / C.mvp_eligible + 0.5f));
		{   // stacked, the column's height
			qwl_rect_t in = Rect(r.x + WP(20), r.y + WP(66), r.w - WP(40), r.h - WP(86));
			Draw_Well(RCell(in, 1, 3, WP(12), 0), a, "PLAYER OF THE MATCH", COL_GOLD, WP(26));
			Draw_Well(RCell(in, 1, 3, WP(12), 1), b, "MAP MVPS", COL_WHITE, WP(26));
			Draw_Well(RCell(in, 1, 3, WP(12), 2), c, "MVP RATE", COL_WHITE, WP(26));
		}
		PopAlpha(old);
	}
	y += WP(296) + G;

	// ---- the second row: item control (two columns' width), weapon control (the third)
	row_b = 0;

	// ---- item control: the item, its per-map average, the total
	{
		static const char *art[QWL_CAREER_ITEMS] = { "red-armor", "yellow-armor", "green-armor", "mega-health", "quad", "pent", "ring" };
		static const float aspect[QWL_CAREER_ITEMS] = { 256 / 191.0f, 256 / 191.0f, 256 / 192.0f, 256 / 251.0f, 184 / 256.0f, 244 / 256.0f, 246 / 256.0f };
		static const unsigned glow[QWL_CAREER_ITEMS] = { 0xff2e43, 0xf5c542, 0x34d977, 0xffffff, 0x4aa3ff, 0xff2e43, 0xe6b44d };
		qwl_rect_t r = Rect(x0, y, c1 + G + c2, WP(230));
		qbool any = false;
		for (i = 0; i < QWL_CAREER_ITEMS; i++) any |= C.items[i] > 0;
		if (any) {
			e = StatIn(5, 0, 0.6f); old = PushAlpha(e);
			Draw_Panel(r, "ITEM CONTROL", "AVG PER MAP  -  TOTAL");
			for (i = 0; i < QWL_CAREER_ITEMS; i++) {
				qwl_rect_t c = RCol(Rect(r.x + WP(20), r.y + WP(72), r.w - WP(40), WP(120)), QWL_CAREER_ITEMS, WP(8), i);
				float a = C.items[i] ? 1.0f : 0.4f, o2 = PushAlpha(a), ih = WP(50), iw = ih * aspect[i];
				float ei = StatIn(6 + i, 0.04f, 0.5f);
				float avg = C.items_avg[i] >= -1.5f ? C.items_avg[i] : C.maps_played ? C.items[i] / (float)C.maps_played : 0;
				qwl_text_t v = TS(F_DISPLAY, WP(21), 0.02f, COL_WHITE), t = TS(F_BODY, WP(10), 0, COL_FG_DIM);
				UI_PicTint(Rect(c.x + c.w / 2 - WP(40), c.y - WP(4), WP(80), WP(60)), "glow-white", QWL_RGB(glow[i], 255), 0.32f * ei);
				UI_Pic(Rect(c.x + c.w / 2 - iw / 2, c.y + WP(4) + WP(6) * (1 - ei), iw, ih), va("items/%s", art[i]), ei);
				UI_TextBox(Rect(c.x, c.y + WP(68), c.w, 0), v, HA_CENTER, VA_TOP, C.items_avg[i] == -1 ? "-" : va("%.1f", avg));
				UI_TextBox(Rect(c.x, c.y + WP(68) + UI_CapHeight(v) + WP(8), c.w, 0), t, HA_CENTER, VA_TOP, FmtThousands(C.items[i]));
				PopAlpha(o2);
			}
			PopAlpha(old);
			row_b = r.h;
		}
	}

	// ---- weapon control: RL and LG, taken / dropped / enemy kills / transfers
	{
		static const char *wk[2] = { "rl", "lg" }, *lab[4] = { "TAKEN", "DROPPED", "KILLS", "PASSED" };   // short: four to a third of the page
		static const float aspect[2] = { 256 / 129.0f, 256 / 142.0f };
		qwl_rect_t r = Rect(row_b > 0 ? x0 + c1 + c2 + 2 * G : x0, y, row_b > 0 ? c3 : w, WP(230));
		e = StatIn(7, 0, 0.6f); old = PushAlpha(e);
		Draw_Panel(r, "WEAPON CONTROL", "AVG PER MAP  -  TOTAL");
		for (i = 0; i < 2; i++) {
			float ry = r.y + WP(68) + i * WP(80), cy = ry + WP(36);
			int j;
			if (i) UI_Fill(Rect(r.x + WP(20), ry - WP(2), r.w - WP(40), 1), COL_RULE);
			UI_PicTint(Rect(r.x + WP(16), cy - WP(28), WP(96), WP(44)), "glow-white", COL_WHITE, 0.10f);
			UI_Pic(Rect(r.x + WP(64) - WP(36) * aspect[i] / 2, cy - WP(26), WP(36) * aspect[i], WP(36)), va("items/%s", wk[i]), 1.0f);
			UI_TextBox(Rect(r.x + WP(20), cy + WP(16), WP(88), 0), TLabel(WP(9), COL_FG_2), HA_CENTER, VA_TOP, wk[i]);
			for (j = 0; j < 4; j++) {
				qwl_rect_t c = RCol(Rect(r.x + WP(112), ry + WP(4), r.w - WP(124), WP(64)), 4, WP(6), j);
				int n = C.control[i][j];
				float avg = C.control_avg[i][j] >= -1.5f ? C.control_avg[i][j] : C.maps_played ? n / (float)C.maps_played : 0;
				float o2 = PushAlpha(n ? 1.0f : 0.4f);
				qwl_text_t v = TS(F_DISPLAY, WP(21), 0.02f, COL_WHITE), t = TS(F_BODY, WP(10), 0, COL_FG_DIM), l = TLabel(WP(8), COL_FG_DIM);
				l.track = 0.12f;
				UI_TextBox(Rect(c.x, c.y + WP(6), c.w, 0), v, HA_CENTER, VA_TOP, C.control_avg[i][j] == -1 ? "-" : va("%.1f", avg));
				UI_TextBox(Rect(c.x, c.y + WP(6) + UI_CapHeight(v) + WP(8), c.w, 0), t, HA_CENTER, VA_TOP, FmtThousands(n));
				UI_TextBox(Rect(c.x, c.y + WP(6) + UI_CapHeight(v) + WP(26), c.w, 0), l, HA_CENTER, VA_TOP, lab[j]);
				PopAlpha(o2);
			}
		}
		PopAlpha(old);
		y += max(row_b, r.h) + G;
	}

	// ---- the third row: combat totals, weapon accuracy, win rate per map, side by side
	{
		struct { const char *l; char v[24]; } rows[9];
		int n = 0;
		float cw = (w - 2 * G) / 3, rh = WP(36), h, mh = C.map_count ? WP(66) + C.map_count * WP(34) + WP(8) : 0;
		qwl_rect_t a, b;
#define ROW(lab, ...) do { rows[n].l = lab; snprintf(rows[n].v, sizeof(rows[n].v), __VA_ARGS__); n++; } while (0)
		ROW("KILLS", "%s", FmtThousands(C.kills));
		ROW("SPAWN FRAGS", "%s", FmtThousands(C.spawn_frags));
		ROW("SUICIDES", "%s", FmtThousands(C.suicides));
		if (C.teamkills > 0) ROW("TEAMKILLS", "%s", FmtThousands(C.teamkills));
		ROW("DMG GIVEN", "%s", FmtThousands(C.dmg_given));
		ROW("DMG TAKEN", "%s", FmtThousands(C.dmg_taken));
		ROW("DMG / DEATH", "%s", FmtThousands(C.avg_taken_to_die >= 0 ? (int)C.avg_taken_to_die : C.deaths ? C.dmg_taken / C.deaths : 0));
		if (C.dmg_team > 0) ROW("TEAM DMG", "%s", FmtThousands(C.dmg_team));
		if (C.dmg_self > 0) ROW("SELF DMG", "%s", FmtThousands(C.dmg_self));
#undef ROW
		h = WP(66) + max(n, QWL_WEAPONS) * rh + WP(10);
		a = Rect(x0, y, cw, h);
		b = Rect(x0 + cw + G, y, cw, h);
		e = StatIn(8, 0, 0.6f); old = PushAlpha(e);
		UI_Card(a, COL_ROW);
		UI_Card(b, COL_ROW);
		Draw_PanelHead(a, "COMBAT", "TOTALS");
		Draw_PanelHead(b, "WEAPON ACCURACY", "ACC  -  KILLS");
		for (i = 0; i < n; i++) {
			qwl_rect_t row = Rect(a.x + WP(20), a.y + WP(60) + i * (h - WP(70)) / n, a.w - WP(40), (h - WP(70)) / n);
			qwl_text_t l = TLabel(WP(10), COL_FG_2), v = TS(F_DISPLAY, WP(17), 0.02f, COL_WHITE);
			l.track = 0.2f;
			if (i) UI_Fill(Rect(row.x, row.y, row.w, 1), COL_RULE_FAINT);
			UI_TextBox(row, l, HA_LEFT, VA_MIDDLE, rows[i].l);
			UI_TextBox(row, v, HA_RIGHT, VA_MIDDLE, rows[i].v);
		}
		for (i = 0; i < QWL_WEAPONS; i++) {
			qwl_rect_t row = Rect(b.x + WP(20), b.y + WP(60) + i * (h - WP(70)) / QWL_WEAPONS, b.w - WP(40), (h - WP(70)) / QWL_WEAPONS);
			int acc = C.weapons[i].accuracy;
			qbool unused = acc < 0 && !C.weapons[i].kills;
			float o2 = PushAlpha(unused ? 0.4f : 1.0f), bw = b.w - WP(40) - WP(56) - WP(150), fill = acc > 0 ? acc / 100.0f * EaseOutQuint(StatIn(9 + i, 0.04f, 0.9f)) : 0;
			qwl_text_t l = TLabel(WP(10), COL_FG_2), v = TS(F_DISPLAY, WP(17), 0.02f, acc >= 0 ? COL_WHITE : COL_FG_FAINT), k = TS(F_BODY, WP(11), 0, COL_FG_DIM);
			l.track = 0.2f;
			if (i) UI_Fill(Rect(row.x, row.y, row.w, 1), COL_RULE_FAINT);
			UI_TextBox(row, l, HA_LEFT, VA_MIDDLE, UI_Upper(qwl_weapon_ids[i]));
			// accuracy as a bar, the web's figure beside it
			UI_NineSlice(Rect(row.x + WP(56), row.y + row.h / 2 - WP(3), bw, WP(6)), WP(3), "rr-surface-3", 1.0f);
			if (fill > 0) UI_NineSlice(Rect(row.x + WP(56), row.y + row.h / 2 - WP(3), max(WP(6), bw * fill), WP(6)), WP(3), "rr-accent", 1.0f);
			UI_TextBox(Rect(row.x, row.y, row.w - WP(64), row.h), v, HA_RIGHT, VA_MIDDLE, acc >= 0 ? va("%d%%", acc) : "-");
			UI_TextBox(row, k, HA_RIGHT, VA_MIDDLE, FmtThousands(C.weapons[i].kills));
			PopAlpha(o2);
		}
		// win rate per map, the row's third: glowing bars, hot streaks flagged
		if (C.map_count) {
			qwl_rect_t r = Rect(x0 + 2 * (cw + G), y, cw, mh);
			Draw_Panel(r, "WIN RATE PER MAP", "WIN%  -  W-L");
			for (i = 0; i < C.map_count; i++) {
				float ry = r.y + WP(62) + i * WP(34), cy = ry + WP(15), bx = r.x + WP(110), bw = r.w - WP(110) - WP(180);   // room on the right: win%, W-L, a streak's flame
				int mwr = C.maps[i].winrate;
				color_t c = mwr >= 50 ? COL_WIN : COL_LOSS;
				float grow = EaseOutQuint(StatIn(11 + i, 0.03f, 0.9f));
				qwl_text_t l = TLabel(WP(10.5f), COL_FG_2), v = TS(F_DISPLAY, WP(15), 0.02f, c), k = TS(F_BODY, WP(11), 0, COL_FG_DIM);
				l.track = 0.08f;
				UI_TextFit(r.x + WP(20), cy - UI_CapHeight(l) / 2, l, WP(100), UI_Upper(C.maps[i].map));
				UI_NineSlice(Rect(bx, cy - WP(5), bw, WP(10)), WP(5), "rr-bg", 0.8f);
				UI_PicTint(Rect(bx - WP(6), cy - WP(14), (bw * max(2, mwr) / 100.0f) * grow + WP(12), WP(28)), "glow-line", c, 0.5f);
				UI_NineSliceTint(Rect(bx, cy - WP(5), max(WP(10), bw * max(2, mwr) / 100.0f * grow), WP(10)), WP(5), "rr-white", c, 1.0f);
				UI_TextBox(Rect(bx + bw, ry, WP(62), WP(30)), v, HA_RIGHT, VA_MIDDLE, va("%d%%", mwr));
				UI_TextBox(Rect(bx + bw, ry, WP(118), WP(30)), k, HA_RIGHT, VA_MIDDLE, va("%d-%d", C.maps[i].wins, C.maps[i].losses));
				if (C.maps[i].streak >= 3) {
					UI_PicTint(Rect(r.x + r.w - WP(46), cy - WP(8), WP(16), WP(16)), "icon-flame", COL_ACCENT_HOT, 1.0f);
					UI_TextAt(r.x + r.w - WP(28), cy - UI_CapHeight(TS(F_DISPLAY, WP(12), 0, 0)) / 2, TS(F_DISPLAY, WP(12), 0, COL_WIN), va("%d", C.maps[i].streak));
				}
			}
		}
		PopAlpha(old);
		y += max(h, mh) + G;
	}

	return y;
}

// ---- MASTERY ----------------------------------------------------------------


// One mastery track (the web's MasteryCard): art, name, the tier reached,
// the climb to the next one, and the ladder of all of them.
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
	UI_Card(r, COL_ROW);
	if (tier > 0) UI_PicTint(Rect(r.x - r.w * 0.25f, r.y - r.h * 0.7f, r.w * 0.9f, r.h * 1.4f), "glow-white", id, 0.16f);
	UI_NineSliceTint(r, QWL_RADIUS_SOFT, "rim-white", id, tier > 0 ? 0.28f : 0.10f);   // the card's own corner
	UI_PicTint(Rect(r.x + WP(8), r.y - WP(1), r.w * 0.6f, WP(3)), "glow-line", id, tier > 0 ? 0.9f : 0.35f);

	// header: art, name + tier, the count
	{
		qwl_rect_t art = Rect(r.x + WP(14), r.y + WP(14), WP(52), WP(52));
		qwl_text_t nt = THead(WP(15), COL_WHITE), st = TLabel(WP(8.5f), COL_FG_DIM), ct = TS(F_DISPLAY, WP(22), 0.02f, tier > 0 ? COL_WHITE : COL_FG_FAINT);
		const char *wkey = A->fams[f].id;
		float x = art.x + art.w + WP(12);
		st.track = 0.15f;
		strlcpy(key, wkey, sizeof(key));
		if (strstr(key, "-kills")) *strstr(key, "-kills") = '\0';
		UI_NineSlice(art, WP(8), "rr-ink", 1.0f);
		UI_PicTint(RInset(art, -WP(6)), "glow-white", id, 0.25f);
		UI_NineSliceTint(art, WP(8), "rim-white", id, 0.3f);
		if (UI_PicExists(va("mastery/%s", key))) UI_Pic(art, va("mastery/%s", key), 1.0f);
		else UI_TextBox(art, THead(WP(16), id), HA_CENTER, VA_MIDDLE, va("%c", toupper(A->fams[f].name[0])));
		UI_TextFit(x, art.y + WP(10), nt, r.w - (x - r.x) - WP(100), A->fams[f].name);
		{
			float sx = x;
			if (tier > 0) {
				qwl_text_t tt = st;
				tt.color = id;
				sx += UI_TextAt(sx, art.y + WP(34), tt, names[A->fams[f].tiers[tier - 1].rarity]);
				sx += UI_TextAt(sx, art.y + WP(34), st, "  -  ");
			}
			UI_TextFit(sx, art.y + WP(34), st, r.x + r.w - WP(100) - sx, UI_Upper(A->fams[f].unit));
		}
		UI_TextBox(Rect(r.x, art.y + WP(14), r.w - WP(16), 0), ct, HA_RIGHT, VA_TOP, FmtThousands(cur));
	}

	// the climb
	{
		float bx = r.x + WP(14), bw = r.w - WP(28), by = r.y + WP(96), grow = EaseOutQuint(TabIn(2 + idx, 0.05f, 1.1f));
		qwl_text_t tl = TLabel(WP(8), id), pt = TS(F_DISPLAY, WP(11), 0, id);
		tl.track = 0.15f;
		UI_TextAt(bx, by - WP(14), tl, maxed ? "MASTERED" : va("TO %s", names[A->fams[f].tiers[goal].rarity]));
		UI_TextBox(Rect(bx, by - WP(15), bw, 0), pt, HA_RIGHT, VA_TOP, va("%d%%", (int)(pct * 100 + 0.5f)));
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
		UI_TextBox(Rect(bx, by + WP(12), bw, 0), TLabel(WP(7.5f), id), HA_RIGHT, VA_TOP, maxed ? "MAXED" : va("%s TO GO", FmtThousands(next - cur)));
	}

	// tier ladder: rarity names, diamonds lit as reached, thresholds
	{
		float ly = r.y + r.h - WP(52), cw = (r.w - WP(28)) / max(1, n);
		UI_Fill(Rect(r.x + WP(14), ly - WP(8), r.w - WP(28), 1), COL_RULE);
		for (i = 0; i < n; i++) {
			float cx = r.x + WP(14) + cw * (i + 0.5f);
			int rr = A->fams[f].tiers[i].rarity;
			qbool done = cur >= A->fams[f].tiers[i].threshold, act = !done && i == tier;
			color_t c = done || act ? RarityColor(rr, 255) : COL_LOCKED;
			qwl_text_t nl = TLabel(WP(7.5f), c);
			nl.track = 0.06f;
			UI_TextBox(Rect(cx - cw / 2, ly, cw, 0), nl, HA_CENTER, VA_TOP, names[rr]);
			if (done) UI_PicTint(Rect(cx - WP(9), ly + WP(10), WP(18), WP(18)), "diamond", c, 1.0f);
			else if (act) UI_PicTint(Rect(cx - WP(9), ly + WP(10), WP(18), WP(18)), "diamond-ring", c, 0.6f + 0.4f * (float)sin(curtime * 3.9));
			else UI_PicTint(Rect(cx - WP(7), ly + WP(12), WP(14), WP(14)), "diamond-ring", COL_LOCKED_DEEP, 1.0f);
			UI_TextBox(Rect(cx - cw / 2, ly + WP(31), cw, 0), TS(F_BODY, WP(9), 0, done ? c : act ? COL_FG_2 : COL_LOCKED), HA_CENTER, VA_TOP, FmtK(A->fams[f].tiers[i].threshold));
		}
	}
	PopAlpha(old);
}

static float Draw_MasteryTab(float x0, float y0, float w, const char *who)
{
	static qwl_achs_t snap;   // kept between frames: refreshed only when it changes
	qwl_achs_t *A = &snap;
	const int cols = 4;   // four across: the page is wide (career, four; arsenal, two rows of four)
	float y = y0, cw = (w - (cols - 1) * WP(14)) / cols, ch = WP(178);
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
		Draw_GroupHead(x0, y, w, g ? "ARSENAL" : "CAREER", COL_ACCENT, g ? NULL : va("%d / %d TIERS", earned, total));
		y += WP(26);
		for (i = 0; i < A->fam_count; i++) {
			qbool weapon = strstr(A->fams[i].id, "-kills") != NULL;
			if (weapon != (g == 1)) continue;
			Draw_MasteryCard(Rect(x0 + (n % cols) * (cw + WP(14)), y + (n / cols) * (ch + WP(14)), cw, ch), A, i, n + g * 4);
			n++;
		}
		y += ((n + cols - 1) / cols) * (ch + WP(14)) + WP(18);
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
		UI_Card(row, sel ? COL_ACCENT : hot ? COL_ROW_HOT : COL_ROW);
		if (i && !sel) UI_Fill(Rect(row.x, row.y + WP(14), WP(3), row.h - WP(28)), RarityColor(i - 1, 255));
		UI_TextBox(Rect(row.x + WP(18), row.y, row.w, row.h), THead(WP(17), COL_WHITE), HA_LEFT, VA_MIDDLE, ach_cats[i]);
		UI_TextBox(Rect(row.x, row.y, row.w - WP(18), row.h), TS(F_DISPLAY, WP(14), 0.02f, sel ? COL_WHITE : COL_FG_2), HA_RIGHT, VA_MIDDLE, va("%d/%d", got[i], all[i]));
		UI_Region(HIT_ACAT0 + i, row);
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

// How many are ranked in mode m (its ladder, Europe): 0 until it's in.
static int LadderSize(int m)
{
	static qwl_ladder_t L;   // a snapshot copy: large, kept off the stack
	QWL_API_Ladder(qwl_profile_mode_ids[m], "eu", &L);
	return L.state == QWL_LADDER_READY ? L.total : 0;
}

// Every mode they're ranked in, best first, as many as fit in r, under a
// COMPETITIVE head, as Overwatch's rank plates: a plate washed in the tier's
// colour from its left, its right end pointed (a pennant laid down); the emblem
// (living) larger than the plate, over its left end; the mode over the tier.
static void Draw_RankedModes(qwl_rect_t r, const qwl_profile_t *P)
{
	int order[QWL_PROFILE_MODES], n = 0, i, j;
	qwl_text_t hd = TLabel(WP(9), COL_FG_DIM), md = TLabel(WP(8.5f), COL_WHITE), tn = THead(WP(16), COL_WHITE);
	float ph = WP(44), em = WP(70), tw = WP(196), tg = WP(14), slant = ph * 0.42f, x = r.x, top, cy;   // slant: the point's length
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
		UI_TextAt(tx, ty, md, UI_Upper(qwl_mock_modes[order[i]].label));
		tn.color = COL_WHITE;
		UI_TextFit(tx, ty + UI_CapHeight(md) + WP(8), tn, pl.x + pl.w - tx, tiers[ti].label);
		x += tw + tg;
	}
}

static void Draw_ProfileHeader(qwl_rect_t r, const qwl_profile_t *P, const qwl_card_t *wear)
{
	qwl_rect_t card = Rect(r.x, r.y, PH_CARD, PH_CARD * 4 / 3);
	float slant = PH_BAN * PH_SLANT, by = card.y + (card.h - PH_BAN) / 2, x, ranked_x;
	qwl_rect_t ban = Rect(r.x + PH_CARD / 2, by, r.w - PH_CARD / 2 - slant, PH_BAN);   // from behind the card's middle; its slanted end after
	int mm = ProfileMainMode(P), ti = TierByElo(P->modes[mm].elo);
	color_t tier = QWL_RGB(tiers[ti].hex, 255);   // their main mode's: the card's light

	// the banner: its body and slanted end, the hexes out from behind the card, an accent line along its top and foot
	UI_Fill(ban, COL_ROW);
	UI_PicTint(Rect(ban.x + ban.w, ban.y, slant, ban.h), "slant-cap-v", COL_ROW, 1.0f);
	UI_PicTint(Rect(ban.x + PH_CARD * 0.25f, ban.y, WP(900) * ban.h / WP(150), ban.h), "banner-hex", COL_ACCENT, 0.3f);   // from the card's edge
	UI_PicTint(Rect(ban.x, ban.y, ban.w * 0.7f, WP(2)), "hwash", COL_ACCENT, 0.9f);
	UI_PicTint(Rect(ban.x, ban.y + ban.h - WP(2), ban.w * 0.4f, WP(2)), "hwash", COL_ACCENT, 0.5f);

	// the card: the tier's light behind it, a shadow under it, then the card itself (no name: it's on the banner)
	UI_PicTint(RInset(card, -card.w * 0.6f), "glow-white", tier, 0.3f);
	UI_Drop(card, 22, 1.0f);
	{
		qwl_card_t c = *wear;
		c.name = "";
		UI_ProfileCard(card, &c);
	}

	x = card.x + card.w + WP(36);
	// the name and flag; their clans under them, each on its banner
	{
		qwl_text_t nm = THead(WP(46), COL_WHITE), cn = TS(F_DISPLAY, WP(14), 0.02f, COL_WHITE), cm = TLabel(WP(8), COL_FG_DIM);
		qbool any = P->clans[0].name[0] || P->clans[1].name[0];
		float bw = WP(22), bh = WP(31), ny = by + (PH_BAN - UI_CapHeight(nm) - (any ? WP(18) + bh : 0)) / 2, nw, cx = x;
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
	UI_Fill(Rect(x, by + WP(30), 1, PH_BAN - WP(60)), COL_RULE_STRONG);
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
			qwl_rect_t b = Rect(right - bw, by + (PH_BAN - WP(38)) / 2, bw, WP(38));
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
			top = by + (PH_BAN - (UI_CapHeight(hd) + WP(16) + UI_CapHeight(v) + WP(11) + UI_CapHeight(l))) / 2;
		}
		fx = right - gw;
		if (fx < ranked_x + WP(200)) fx = right;   // no room for the record: the modes first
		else {
			UI_Fill(Rect(fx - WP(40), by + WP(30), 1, PH_BAN - WP(60)), COL_RULE_STRONG);
			UI_TextAt(fx, top, hd, "ALL MODES");
		top += UI_CapHeight(hd) + WP(16);
			fx += Draw_HeadFigure(fx, top, m, "MATCHES", COL_WHITE) + WP(30);
			Draw_HeadFigure(fx, top, wr, "WIN RATE", COL_WHITE);
			fx = right - gw - WP(56);
		}
		Draw_RankedModes(Rect(ranked_x, by, fx - ranked_x, PH_BAN), P);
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

#define OV_TITLE WP(42)   // a column's title row: the title, its figure or its dropdown
#define OV_DROP  WP(42)   // ...a dropdown's height on it
#define OV_LAST  3        // the last matches shown: the page fits without a scroll

// A column's title, big, on its row.
static void Draw_OvTitle(float x, float y, float w, const char *title)
{
	qwl_text_t t = THead(WP(24), COL_WHITE);
	t.track = 0.02f;
	UI_TextBox(Rect(x, y, w, OV_TITLE), t, HA_LEFT, VA_MIDDLE, title);
}

// One of the last matches: the result down its left, the map, who against,
// the series score, the points it moved, when.
static void Draw_OvMatch(qwl_rect_t r, const qwl_pmatch_t *m, int slot)
{
	int d = m->elo_after - m->elo_before;
	qbool hot = UI_Hover() == HIT_PMATCH0 + slot;
	color_t res = m->won ? COL_WIN : COL_LOSS;
	qwl_text_t rt = THead(WP(15), res), sc = THead(WP(15), COL_WHITE), mp = TLabel(WP(9), COL_FG_DIM), op = TS(F_BODY, WP(12), 0.02f, COL_FG);
	qwl_text_t dt = THead(WP(15), m->elo_before && d ? (d > 0 ? COL_WIN : COL_LOSS) : COL_FG_DIM), ag = TLabel(WP(8.5f), COL_FG_DIM);
	float th = r.h * 2.1f, x = r.x + th + WP(16), ty = r.y + (r.h - (UI_CapHeight(rt) + WP(10) + UI_CapHeight(op))) / 2;
	char maps[80] = "";
	int i;
	mp.track = 0.25f; ag.track = 0.25f;
	for (i = 0; i < m->map_count && i < 3; i++) {
		if (i) strlcat(maps, "  -  ", sizeof(maps));
		strlcat(maps, m->maps[i], sizeof(maps));
	}
	if (!maps[0]) strlcpy(maps, m->map, sizeof(maps));
	UI_Card(r, hot ? COL_ROW_HOT : COL_ROW);
	{   // every map of the series: its art side by side, square, cut apart on a slant
		int n = max(1, min(m->map_count, 3)), k;
		float sl = r.h * 0.32f, g = WP(3), sw = (th - (n - 1) * g - sl) / n;   // the slant: across per its height
		UI_Fill(Rect(r.x, r.y, th, r.h), COL_BAND);   // its own dark behind the cuts: the row's hover doesn't show through them
		for (k = 0; k < n; k++) {
			const char *map = m->map_count ? m->maps[k] : m->map, *pic = va("mapshot/%s", map[0] ? map : "_none");
			UI_PicSlanted(Rect(r.x + k * (sw + g), r.y, sw + (k == n - 1 ? sl : 0), r.h), UI_PicExists(pic) ? pic : "mapshot/_none", 16.0f / 9.0f,
			              k ? sl : 0, k < n - 1 ? sl : 0, 1.0f);
		}
	}
	UI_Fill(Rect(r.x + th, r.y, WP(3), r.h), res);
	{   // VICTORY 2-0  MAPS; vs who
		float w = UI_TextAt(x, ty, rt, m->won ? "VICTORY" : "DEFEAT");
		w += WP(10) + UI_TextAt(x + w + WP(10), ty, sc, va("%d - %d", m->score_us, m->score_them));
		UI_TextAt(x + w + WP(14), ty + UI_CapHeight(rt) - UI_CapHeight(mp), mp, UI_Upper(maps));
		UI_TextFit(x, ty + UI_CapHeight(rt) + WP(10), op, r.x + r.w - x - WP(120), m->opponents[0] ? va("vs %s", m->opponents) : "");
	}
	UI_TextBox(Rect(r.x, ty, r.w - WP(16), 0), dt, HA_RIGHT, VA_TOP, m->elo_before && d ? FmtDelta(d) : "-");
	UI_TextBox(Rect(r.x, ty + UI_CapHeight(dt) + WP(10), r.w - WP(16), 0), ag, HA_RIGHT, VA_TOP, FmtAgo(m->when));
	UI_Region(HIT_PMATCH0 + slot, r);
}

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
			UI_Card(Rect(lx, y + i * WP(66), lw, WP(60)), UI_Hover() == HIT_POROW0 + i ? COL_ROW_HOT : COL_ROW);
			PopAlpha(old);
		}
		UI_Glide(&mode_glide, y + prof_mode * WP(66), WP(60), dt, 18.0f);   // the highlight, easing to the mode picked
		e = TabIn(1 + prof_mode, 0.04f, 0.5f); old = PushAlpha(e);
		UI_Card(Rect(lx, mode_glide.x, lw, WP(60)), COL_ROW_TOP);
		UI_Fill(Rect(lx, mode_glide.x, WP(3), WP(60)), COL_ACCENT);
		PopAlpha(old);
		for (i = 0; i < QWL_PROFILE_MODES; i++) {
			qwl_rect_t row = Rect(lx, y, lw, WP(60)), bar;
			qbool sel = i == prof_mode, hot = UI_Hover() == HIT_POROW0 + i;
			qwl_text_t lb = THead(WP(16), sel || hot ? COL_WHITE : COL_FG), ct = TS(F_DISPLAY, WP(13), 0.02f, sel ? COL_WHITE : COL_FG_2);
			float th = WP(42);
			e = TabIn(1 + i, 0.04f, 0.5f); old = PushAlpha(e);
			UI_PicRounded(Rect(row.x + WP(10), row.y + (row.h - th) / 2, th, th), va("tile-%s", qwl_profile_mode_ids[i]), 432.0f / 222.0f, QWL_RADIUS_SOFT, games[i] ? 1.0f : 0.35f);
			UI_TextAt(row.x + WP(10) + th + WP(14), row.y + WP(13), lb, UI_Upper(qwl_mock_modes[i].label));
			UI_TextBox(Rect(row.x, row.y + WP(14), row.w - WP(14), 0), ct, HA_RIGHT, VA_TOP, games[i] == 1 ? "1 MATCH" : va("%d MATCHES", games[i]));
			bar = Rect(row.x + WP(10) + th + WP(14), row.y + row.h - WP(17), row.w - th - WP(38), WP(6));
			UI_NineSliceTint(bar, WP(3), "rr-white", COL_SURFACE_3, 1.0f);
			if (games[i]) UI_NineSliceTint(Rect(bar.x, bar.y, max(WP(6), bar.w * games[i] / most), bar.h), WP(3), "rr-white", sel ? COL_ACCENT : COL_FG_DIM, 1.0f);
			UI_Region(HIT_POROW0 + i, row);
			PopAlpha(old);
			y += row.h + WP(6);
		}
		bottom = max(bottom, y);
	}

	// the mode looked at: its season, its last matches
	{
		const qwl_pmode_t *pm = &P->modes[prof_mode];
		int ti = TierByElo(pm->elo), g = games[prof_mode], n = 0, k;
		qwl_rect_t box = Rect(mx, top, mw, WP(206));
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
			qwl_text_t v = THead(WP(32), COL_WHITE), l = TLabel(WP(9.5f), COL_FG_2), sub = TS(F_BODY, WP(11), 0.02f, COL_FG_DIM);
			float tg = WP(10), tw = (mw - 2 * tg) / 3, ih = WP(60);
			int wr = g ? (int)(100.0f * pm->wins / g + 0.5f) : 0;
			color_t rc = pm->rank > 0 ? RankColor(pm->rank, COL_FG) : COL_FG_FAINT;
			char fig[3][24], lab[3][24], det[3][32];
			l.track = 0.25f;
			strlcpy(fig[0], pm->played ? FmtThousands(pm->elo) : "-", sizeof(fig[0]));
			strlcpy(lab[0], pm->played ? va("%s", UI_Upper(tiers[ti].label)) : "UNRANKED", sizeof(lab[0]));
			strlcpy(det[0], pm->peak ? va("Peak %s points", FmtThousands(pm->peak)) : "", sizeof(det[0]));
			strlcpy(fig[1], pm->rank > 0 ? va("#%d", pm->rank) : "-", sizeof(fig[1]));
			strlcpy(lab[1], "EUROPE RANK", sizeof(lab[1]));
			strlcpy(det[1], pm->rank > 0 && LadderSize(prof_mode) ? va("Top %d%%", max(1, (int)(100.0f * pm->rank / LadderSize(prof_mode) + 0.5f))) : "", sizeof(det[1]));
			strlcpy(fig[2], g ? va("%d%%", wr) : "-", sizeof(fig[2]));
			strlcpy(lab[2], "WIN RATE", sizeof(lab[2]));
			strlcpy(det[2], !g ? "" : pm->qwlr >= 0 ? va("%d-%d  -  QWLR %.2f", pm->wins, pm->losses, pm->qwlr) : va("%d wins  -  %d losses", pm->wins, pm->losses), sizeof(det[2]));
			for (i = 0; i < 3; i++) {
				qwl_rect_t t;
				float ic, ry;
				e = ModeIn(1 + i, 0.06f, 0.6f); old = PushAlpha(e);
				t = Rect(mx + i * (tw + tg) + WP(16) * (1 - e), box.y, tw, box.h);
				UI_Card(t, COL_ROW);
				ic = t.y + WP(20) + ih / 2;
				if (i == 0) {   // the tier's sigil, living
					if (pm->played) Draw_TierBadge(Rect(t.x + (t.w - ih) / 2, ic - ih / 2, ih, ih), ti, true);
					else UI_Pic(Rect(t.x + (t.w - ih) / 2, ic - ih / 2, ih, ih), va("tier-%s", tiers[ti].name), 0.35f);
				}
				else if (i == 1) {   // a medallion in the place's colour (gold, silver, bronze)
					float mr = ih * 0.42f;
					UI_Circle(t.x + t.w / 2, ic, mr, rc);
					UI_Circle(t.x + t.w / 2, ic, mr - WP(3), COL_ROW_TOP);
					UI_PicTint(Rect(t.x + t.w / 2 - mr * 0.5f, ic - mr * 0.5f, mr, mr), "icon-ladder", rc, 1.0f);
				}
				else UI_Sprite(RCentered(Rect(t.x + t.w / 2, ic, 0, 0), ih * 1.08f, ih * 1.08f), "ring-arc", g ? (int)(wr * e + 0.5f) : 0, 11, 101, 1.0f);   // a ring that much full, filling
				v.color = i == 1 ? (pm->rank > 0 ? rc : COL_FG_FAINT) : COL_WHITE;
				UI_TextBox(Rect(t.x, t.y + WP(20) + ih + WP(14), t.w, 0), v, HA_CENTER, VA_TOP, fig[i]);
				ry = t.y + WP(20) + ih + WP(14) + UI_CapHeight(v) + WP(16);
				UI_Fill(Rect(t.x + WP(18), ry, t.w - WP(36), 1), COL_RULE);
				UI_TextBox(Rect(t.x, ry + WP(12), t.w, 0), l, HA_CENTER, VA_TOP, lab[i]);
				UI_TextBox(Rect(t.x, ry + WP(12) + UI_CapHeight(l) + WP(9), t.w, 0), sub, HA_CENTER, VA_TOP, det[i]);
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
				prof_match_ids[n] = P->matches[k].id;
				Draw_OvMatch(Rect(mx + WP(16) * (1 - e), y, mw, WP(58)), &P->matches[k], n);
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
		Draw_ProfileHeader(Rect(x0, y0 + WP(18) * (1 - e), w, PH_CARD * 4 / 3), P, &wear);
	}
	PopAlpha(old);

	cy = y0 + PH_CARD * 4 / 3 + WP(40);
	switch (prof_tab) {
	case 0:
		bottom = Draw_OverviewTab(x0, cy, w, P, who, &mode_box, &metric_box, dt);
		break;
	case 1:
		bottom = cy + WP(36) + Draw_MatchTable(x0, cy + WP(36), w, P, QWL_PROFILE_MATCHES, true);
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
	else if (id == HIT_PSEEALL) Profile_Tab(1);
	else if (id == HIT_PALL) { QWL_API_OpenSite(va("/p/%s", ProfileWho())); UI_Sound(QWL_SND_TICK); }
	else if (id == HIT_PTWITCH) {
		static qwl_profile_t p;   // a snapshot copy, to read the channel from
		QWL_API_Profile(ProfileWho(), &p);
		if (p.twitch[0]) { QWL_API_OpenURL(va("https://www.twitch.tv/%s", p.twitch)); UI_Sound(QWL_SND_TICK); }
	}
	else if (id >= HIT_POPP0 && id <= HIT_POPP_LAST) Profile_Open(prof_opp[id - HIT_POPP0]);
	else if (id >= HIT_PMATCH0 && id <= HIT_PMATCH_LAST) MatchReport_Open(prof_match_ids[id - HIT_PMATCH0]);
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

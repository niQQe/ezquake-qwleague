/*
QWLeague screen — PROFILE: the card, facts, and the SUMMARY / MATCHES / STATISTICS / MASTERY / ACHIEVEMENTS / RELICS tabs.
*/

#include "qwl_menu.h"

enum {
	HIT_PMODE0 = QWL_HITS_PROFILE, HIT_PMODE6 = HIT_PMODE0 + 6,   // mode chips
	HIT_PTAB0, HIT_PTAB6 = HIT_PTAB0 + 6,                      // section tabs
	HIT_PMATCH0, HIT_PMATCH_LAST = HIT_PMATCH0 + 49,           // match rows
	HIT_POPP0, HIT_POPP_LAST = HIT_POPP0 + 49,                 // their opponent's name
	HIT_PCUSTOM, HIT_PALL, HIT_PSEEALL, HIT_PSTATS, HIT_PBACK,
	HIT_SMODE0, HIT_SMODE7 = HIT_SMODE0 + 7                    // statistics: overall + modes
};

static int    prof_mode = 0;            // index into qwl_mock_modes / qwl_profile_mode_ids
static double prof_t0 = 0;              // mode-dependent parts re-enter from here
static qwl_glide_t pmode_glide;
static qwl_scroll_t prof_scroll;
static int    prof_match_ids[QWL_PROFILE_MATCHES];

static void Profile_Mode(int m)
{
	m = (m + QWL_MODES) % QWL_MODES;
	if (m != prof_mode) {
		prof_mode = m;
		prof_t0 = curtime;
		S_LocalSound("misc/menu1.wav");
	}
}

// Mode-dependent entrance (season box, performance), i-th element.
static float ProfileIn(int i, float step, float dur)
{
	return Stagger(ViewClock(prof_t0), i, step, dur);
}






// ---- left column ----------------------------------------------------------

static void Draw_ProfileFacts(qwl_rect_t r, const qwl_profile_t *P)
{
	struct { const char *label, *value; qbool accent, flag; } rows[6];
	char since[16], tw[64];
	int n = 0, i;
	// own copies: FmtDate / va hand out rotating buffers the drawing below reuses
	strlcpy(since, P->created_at ? FmtDate(P->created_at, "%b %Y") : "-", sizeof(since));
	snprintf(tw, sizeof(tw), "twitch.tv/%s", P->twitch);
	rows[n].label = "QW WIKI"; rows[n].value = P->qw_wiki[0] ? P->qw_wiki : "N/A"; rows[n].accent = P->qw_wiki[0] != 0; rows[n++].flag = false;
	if (P->twitch[0]) { rows[n].label = "TWITCH"; rows[n].value = tw; rows[n].accent = true; rows[n++].flag = false; }
	rows[n].label = "MEMBER SINCE"; rows[n].value = since; rows[n].accent = false; rows[n++].flag = false;
	rows[n].label = "COUNTRY"; rows[n].value = P->country[0] ? P->country : "-"; rows[n].accent = false; rows[n++].flag = true;
	if (P->clan4[0]) { rows[n].label = "4ON4 CLAN"; rows[n].value = P->clan4; rows[n].accent = true; rows[n++].flag = false; }
	if (P->clan2[0]) { rows[n].label = "2ON2 CLAN"; rows[n].value = P->clan2; rows[n].accent = true; rows[n++].flag = false; }
	for (i = 0; i < n; i++) {
		qwl_rect_t row = Rect(r.x + WP(4), r.y + WP(27) * i, r.w - WP(8), WP(27));
		qwl_text_t l = TLabel(WP(10.5f), COL_FG_DIM), v = TS(F_BODY, WP(11.5f), 0.02f, rows[i].accent ? COL_ACCENT : COL_FG_2);
		l.track = 0.25f;
		UI_TextBox(row, l, HA_LEFT, VA_MIDDLE, rows[i].label);
		UI_TextBox(row, v, HA_RIGHT, VA_MIDDLE, rows[i].accent ? rows[i].value : UI_Upper(rows[i].value));
		if (rows[i].flag && P->country[0]) {
			float w = UI_TextWidth(v, rows[i].value);
			Draw_Flag(row.x + row.w - w - WP(8) - 17.6f, row.y + row.h / 2, P->country);
		}
	}
}

// GitHub-style calendar: 13 weeks, a cell per day, shaded by matches played.
static void Draw_ActivityPanel(qwl_rect_t r, const qwl_profile_t *P)
{
	static const char *dow[] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
	const int weeks = 13;
	time_t now = time(NULL);
	struct tm today = *localtime(&now), d;
	double day0, start;
	float gx = r.x + WP(65), gy = r.y + WP(89), step_x = WP(17.4f), step_y = WP(17.6f), cell = WP(13);
	int w, k, prev_month = -1;
	qwl_text_t dl = TS(F_BODY, WP(11.5f), 0, COL_FG_DIM);

	UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
	Draw_PanelTitle(r.x + WP(20), r.y + WP(17), "RECENT ACTIVITY");
	UI_Fill(Rect(r.x + WP(20), r.y + WP(46), r.w - WP(40), 1), COL_RULE);

	today.tm_hour = today.tm_min = today.tm_sec = 0;
	day0 = (double)mktime(&today);
	start = day0 - today.tm_wday * 86400.0 - (weeks - 1) * 7 * 86400.0;
	for (k = 0; k < 7; k++) {
		UI_TextBox(Rect(r.x, gy + k * step_y, WP(56), cell), dl, HA_RIGHT, VA_MIDDLE, dow[k]);
	}
	for (w = 0; w < weeks; w++) {
		time_t wt = (time_t)(start + w * 7 * 86400.0 + 43200);
		d = *localtime(&wt);
		if (d.tm_mon != prev_month) {
			char mb[8];
			if (strftime(mb, sizeof(mb), "%b", &d)) UI_TextAt(gx + w * step_x, r.y + WP(68), dl, mb);
			prev_month = d.tm_mon;
		}
		for (k = 0; k < 7; k++) {
			double key = start + (w * 7 + k) * 86400.0;
			int count = 0, i;
			const char *shade;
			float a = 1.0f;
			if (key > day0) continue;                                     // the future
			for (i = 0; i < P->match_count; i++) {
				if (P->matches[i].when >= key && P->matches[i].when < key + 86400) count++;
			}
			if (!count) { shade = "rr-surface-3"; a = 0.7f; }
			else if (count == 1) { shade = "rr-accent"; a = 0.32f; }
			else if (count <= 4) { shade = "rr-accent"; a = 0.62f; }
			else shade = "rr-accent";
			UI_NineSlice(Rect(gx + w * step_x, gy + k * step_y, cell, cell), WP(2), shade, a);
		}
	}
	// legend
	{
		qwl_text_t t = TLabel(WP(9), COL_FG_DIM);
		float x = r.x + r.w - WP(20), y = r.y + r.h - WP(28);
		float sw = WP(11);
		t.track = 0.2f;
		x -= UI_TextWidth(t, "+5 MATCHES");
		UI_TextAt(x, y, t, "+5 MATCHES");
		x -= WP(8) + sw;  UI_NineSlice(Rect(x, y - WP(1), sw, sw), WP(2), "rr-accent", 1.0f);
		x -= WP(6) + sw;  UI_NineSlice(Rect(x, y - WP(1), sw, sw), WP(2), "rr-accent", 0.62f);
		x -= WP(6) + sw;  UI_NineSlice(Rect(x, y - WP(1), sw, sw), WP(2), "rr-accent", 0.32f);
		x -= WP(8) + UI_TextWidth(t, "1 MATCH");
		UI_TextAt(x, y, t, "1 MATCH");
	}
}

static void Draw_AchievementsPanel(qwl_rect_t r, const qwl_profile_t *P)
{
	qwl_text_t k = TLabel(WP(9.5f), COL_FG_DIM);
	float y = r.y + WP(68);
	int i;
	k.track = 0.25f;
	UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
	Draw_PanelTitle(r.x + WP(20), r.y + WP(17), "ACHIEVEMENTS");
	UI_Fill(Rect(r.x + WP(20), r.y + WP(46), r.w - WP(40), 1), COL_RULE);
	if (!P->ach_earned) {
		qwl_text_t t = TLabel(WP(9.5f), COL_FG_DIM);
		t.track = 0.25f;
		UI_TextBox(Rect(r.x, r.y + WP(84), r.w, 0), t, HA_CENTER, VA_TOP, P->state == QWL_LADDER_READY ? "NO ACHIEVEMENTS" : "LOADING...");
		t.color = COL_FG_FAINT;
		t.px = WP(8);
		UI_TextBox(Rect(r.x, r.y + WP(104), r.w, 0), t, HA_CENTER, VA_TOP, "KEEP PLAYING TO EARN");
		return;
	}
	UI_TextAt(r.x + WP(20), y, k, "EARNED");
	{
		qwl_text_t v = TS(F_DISPLAY, WP(14), 0.02f, COL_WHITE), dim = TS(F_DISPLAY, WP(14), 0.02f, COL_FG_DIM);
		const char *tot = va(" / %d", P->ach_total);
		float tw = UI_TextWidth(dim, tot);
		UI_TextAt(r.x + r.w - WP(20) - tw, y - WP(2), dim, tot);
		UI_TextBox(Rect(r.x, y - WP(2), r.w - WP(20) - tw, 0), v, HA_RIGHT, VA_TOP, va("%d", P->ach_earned));
	}
	y += WP(22);
	UI_NineSlice(Rect(r.x + WP(20), y, r.w - WP(40), WP(6)), WP(3), "rr-surface-3", 1.0f);
	UI_NineSlice(Rect(r.x + WP(20), y, max(WP(6), (r.w - WP(40)) * P->ach_earned / (float)max(1, P->ach_total)), WP(6)), WP(3), "rr-accent", 1.0f);
	y += WP(22);
	for (i = 0; i < min(4, P->ach_earned); i++) {
		const char *rr = P->ach_rarity[i];
		color_t c = !strcmp(rr, "legendary") ? COL_GOLD : !strcmp(rr, "epic") ? COL_TIER_MASTER : !strcmp(rr, "rare") ? COL_TIER_DIAMOND : COL_FG_DIM;
		UI_Circle(r.x + WP(23), y + WP(6), WP(3), c);
		UI_TextAt(r.x + WP(34), y + WP(2), TLabel(WP(11), COL_FG_2), P->ach_names[i]);
		y += WP(24);
	}
}

// ---- right column ---------------------------------------------------------

// Tier figure groups in the season box and the bottom strip.
static void Draw_SeasonBox(qwl_rect_t r, const qwl_profile_t *P, const qwl_pmode_t *pm, const qwl_mode_t *mode)
{
	int ti = TierByElo(pm->elo), games = pm->wins + pm->losses;
	float e = ProfileIn(0, 0, 0.6f), old, x0 = r.x, y0 = r.y;
	qwl_text_t lab = TLabel(WP(10), COL_FG_DIM);
	lab.track = 0.3f;

	// banner art (cropped from the right, like object-right), a shade, and
	// the tier's light from the top centre
	UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
	UI_Pic(r, "season-banner", 0.9f);
	UI_NineSlice(r, WP(12), "rr-ink", 0.45f);
	if (pm->played) UI_Pic(Rect(x0 + WP(303) - WP(420), y0 - WP(200), WP(840), WP(400)), va("bloom-%s", tiers[ti].name), 0.35f * e);
	UI_NineSlice(r, WP(12), "rim-dim", 0.3f);

	{
		qwl_text_t k = TLabel(WP(15), COL_WHITE), m = TLabel(WP(15), COL_ACCENT);
		float x = x0 + WP(20), y = y0 + WP(20);
		k.track = m.track = 0.3f;
		UI_Fill(Rect(x, y - 1, WP(3), UI_CapHeight(k) + 2), COL_ACCENT);
		x += WP(13) + UI_TextAt(x + WP(13), y, k, "SEASON 1");
		x += WP(10) + UI_TextAt(x + WP(10), y, TLabel(WP(15), COL_FG_DIM), "/");
		UI_TextAt(x + WP(10), y, m, UI_Upper(mode->label));
	}

	old = PushAlpha(e);
	{
		// tier medallion, points, peak
		qwl_text_t pv = TS(F_DISPLAY, WP(27), 0.03f, COL_WHITE);
		Draw_TierBadge(Rect(x0 + WP(303 - 27), y0 + WP(76), WP(54), WP(54)), ti, pm->played);
		UI_TextBox(Rect(x0, y0 + WP(158) - UI_CapHeight(pv) / 2, WP(606), 0), pv, HA_CENTER, VA_TOP,
		           pm->played ? FmtThousands((int)(pm->elo * (0.7f + 0.3f * e))) : "-");
		UI_TextBox(Rect(x0, y0 + WP(183), WP(606), 0), lab, HA_CENTER, VA_TOP,
		           !pm->played ? "UNRANKED" : pm->peak > pm->elo ? va("PEAK  %s", FmtThousands(pm->peak)) : "AT PEAK");
		UI_Circle(x0 + WP(381), y0 + WP(160), WP(2), QWL_RGB(QWL_HEX_ACCENT, 160));

		// record + winrate
		UI_TextAt(x0 + WP(404), y0 + WP(86), lab, "RECORD");
		{
			qwl_text_t w = TS(F_DISPLAY, WP(24), 0.02f, COL_WIN), d = TS(F_DISPLAY, WP(24), 0, COL_FG_DIM), l = TS(F_DISPLAY, WP(24), 0.02f, COL_LOSS);
			float x = x0 + WP(404), y = y0 + WP(103);
			x += UI_TextAt(x, y, w, va("%d", pm->wins)) + WP(2);
			x += UI_TextAt(x, y, d, "-") + WP(2);
			UI_TextAt(x, y, l, va("%d", pm->losses));
		}
		UI_TextAt(x0 + WP(404), y0 + WP(141), lab, "WINRATE");
		UI_TextAt(x0 + WP(404), y0 + WP(158), TS(F_DISPLAY, WP(24), 0.02f, COL_WHITE),
		          games ? va("%d%%", (int)(100.0f * pm->wins / games + 0.5f)) : "-");
		UI_Fill(Rect(x0 + WP(494), y0 + WP(84), 1, WP(96)), COL_RULE_STRONG);

		// QWLR, season average, on its gauge
		{
			float q = pm->qwlr, gx = x0 + WP(527), gw = WP(192), gy = y0 + WP(156), u = gw / 2.5f;
			static const float bounds[5] = { 0, 0.9f, 1.3f, 1.7f, 2.5f };
			qwl_text_t qt = TLabel(WP(10), COL_FG_2), small = TS(F_BODY, WP(9.5f), 0, COL_FG_DIM);
			int s;
			qt.track = 0.25f;
			UI_Pic(Rect(gx, y0 + WP(87), WP(10), WP(10)), "logo-mark", 1.0f);
			UI_TextAt(gx + WP(16), y0 + WP(88), qt, "QWLR");
			UI_TextAt(gx + WP(18) + UI_TextWidth(qt, "QWLR") + WP(6), y0 + WP(88), small, "(season average)");
			UI_TextAt(gx, y0 + WP(110), TS(F_DISPLAY, WP(38), 0.02f, q >= 0 ? QwlrColor(q) : COL_FG_DIM), q >= 0 ? va("%.2f", q) : "-");
			for (s = 0; s < 4; s++) {
				float sx = gx + bounds[s] * u + (s ? WP(2) : 0), ex = gx + bounds[s + 1] * u - (s < 3 ? WP(2) : 0);
				UI_NineSlice(Rect(sx, gy, ex - sx, WP(4)), WP(2), "rr-surface-3", 1.0f);
				if (q >= bounds[s] && q < bounds[s + 1]) {
					UI_Fill(Rect(sx, gy, min(ex, gx + q * u) - sx, WP(4)), QwlrColor(q));
				}
			}
			if (q >= 0) UI_Fill(Rect(gx + min(q, 2.5f) * u - WP(1), gy - WP(5), WP(2.5f), WP(14)), COL_WHITE);
			UI_TextAt(gx, gy + WP(13), small, "0");
			UI_TextAt(gx + u * 1.0f - WP(6), gy + WP(13), small, "1.0");
			UI_TextAt(gx + u * 2.0f - WP(6), gy + WP(13), small, "2.0");
		}
	}
	PopAlpha(old);

	// bottom strip
	{
		float sy = y0 + WP(225), cy = y0 + WP(253), x = x0 + WP(20);
		qwl_text_t n = TS(F_DISPLAY, WP(15), 0.02f, COL_WHITE), t = TS(F_BODY, WP(14), 0, COL_FG_DIM), rk = TLabel(WP(14), COL_FG_2);
		const char *s1 = va("%d", games), *s2 = games ? va("%d%%", (int)(100.0f * pm->wins / games + 0.5f)) : "-";
		rk.track = 0.3f;
		UI_Fill(Rect(x0, sy, r.w, 1), COL_RULE_STRONG);
		UI_TextAt(x, cy - UI_CapHeight(n) / 2, n, s1);          x += UI_TextWidth(n, s1) + WP(5);
		UI_TextAt(x, cy - UI_CapHeight(t) / 2, t, "matches");   x += UI_TextWidth(t, "matches") + WP(12);
		UI_TextAt(x, cy - UI_CapHeight(n) / 2, n, s2);          x += UI_TextWidth(n, s2) + WP(5);
		UI_TextAt(x, cy - UI_CapHeight(t) / 2, t, "wins");      x += UI_TextWidth(t, "wins") + WP(16);
		UI_Fill(Rect(x, cy - WP(15), 1, WP(30)), COL_RULE_STRONG); x += WP(20);
		UI_Pic(Rect(x, cy - WP(12), WP(24), WP(24)), va("tier-%s", tiers[ti].name), 1.0f); x += WP(32);
		UI_TextAt(x, cy - UI_CapHeight(rk) / 2, rk, "RANK");    x += UI_TextWidth(rk, "RANK") + WP(9);
		UI_TextAt(x, cy - UI_CapHeight(n) / 2, n, pm->rank ? va("%d", pm->rank) : "-");
		{
			const char *eu = pm->rank ? va("#%d", pm->rank) : "-", *co = pm->country_rank ? va("#%d", pm->country_rank) : "-";
			float rx = x0 + r.w - WP(20) - UI_TextWidth(n, eu);
			UI_TextAt(rx, cy - UI_CapHeight(n) / 2, n, eu);
			UI_TextBox(Rect(rx - WP(30), cy - WP(8), WP(22), WP(16)), TLabel(WP(9), COL_FG_DIM), HA_CENTER, VA_MIDDLE, "EU");
			rx -= WP(48) + UI_TextWidth(n, co);
			UI_TextAt(rx, cy - UI_CapHeight(n) / 2, n, co);
			Draw_Flag(rx - WP(8) - 17.6f, cy, P->country);
		}
	}
}

static void Draw_PerformancePanel(qwl_rect_t r, const qwl_profile_t *P, const qwl_pmode_t *pm, const char *mode_id)
{
	int idx[PROF_RECENT], n = 0, i, wins = 0, frags = 0, deaths = 0, skill = 0, skill_n = 0, qn = 0, fn = 0;
	float qsum = 0;
	float x0 = r.x, y0 = r.y;
	qwl_text_t sub = TLabel(WP(10), COL_FG_DIM);
	sub.track = 0.3f;

	for (i = 0; i < P->match_count && n < PROF_RECENT; i++) {             // newest first
		if (!strcmp(P->matches[i].mode, mode_id)) idx[n++] = i;
	}
	for (i = 0; i < n; i++) {
		const qwl_pmatch_t *m = &P->matches[idx[i]];
		wins += m->won;
		frags += m->frags; deaths += m->deaths; fn++;
		skill += m->skill_sum; skill_n += m->skill_n;
		if (m->qwlr >= 0) { qsum += m->qwlr; qn++; }
	}

	UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
	Draw_PanelTitle(x0 + WP(20), y0 + WP(19), "RECENT PERFORMANCE");
	Draw_PanelLink(x0 + r.w - WP(20), y0 + WP(20), "SEE MORE STATS", HIT_PSTATS);

	// LAST n MATCHES  -  [badge] 2,132 AVG SKILL LEVEL OF MATCH
	{
		float x = x0 + WP(20), cy = y0 + WP(79);
		qwl_text_t b = TS(F_DISPLAY, WP(11), 0.02f, COL_WHITE);
		x += UI_TextAt(x, cy - UI_CapHeight(sub) / 2, sub, "LAST ") ;
		x += UI_TextAt(x, cy - UI_CapHeight(b) / 2, b, va("%d", n)) + WP(4);
		x += UI_TextAt(x, cy - UI_CapHeight(sub) / 2, sub, "MATCHES") + WP(10);
		if (skill_n && n) {
			int avg = (int)(skill / (float)skill_n + 0.5f);
			x += UI_TextAt(x, cy - UI_CapHeight(sub) / 2, sub, "-") + WP(10);
			UI_Pic(Rect(x, cy - WP(11), WP(22), WP(22)), va("tier-%s", tiers[TierByElo(avg)].name), 1.0f);
			x += WP(28);
			x += UI_TextAt(x, cy - UI_CapHeight(b) / 2, b, FmtThousands(avg)) + WP(8);
			UI_TextAt(x, cy - UI_CapHeight(sub) / 2, sub, "AVG SKILL LEVEL OF MATCH");
		}
	}

	// points trend: our points after each ranked match, oldest to newest
	{
		qwl_rect_t box = Rect(x0 + WP(20), y0 + WP(107), r.w - WP(40), WP(199));
		qwl_text_t l = TLabel(WP(8.5f), COL_FG_FAINT), ax = TS(F_BODY, WP(11), 0, COL_FG_DIM);
		float pts[PROF_RECENT], lo = 1e9f, hi = -1e9f;
		int np = 0;
		l.track = 0.35f;
		UI_NineSlice(box, WP(10), "rr-surface", 1.0f);
		UI_TextAt(box.x + WP(20), box.y + WP(24), l, "POINTS TREND");
		for (i = n - 1; i >= 0; i--) {
			const qwl_pmatch_t *m = &P->matches[idx[i]];
			if (m->ranked && m->elo_after) pts[np++] = (float)m->elo_after;
		}
		for (i = 0; i < np; i++) { lo = min(lo, pts[i]); hi = max(hi, pts[i]); }
		if (np < 2) {
			UI_TextBox(box, TBody(WP(12), COL_FG_DIM), HA_CENTER, VA_MIDDLE, P->state == QWL_LADDER_READY ? "Not enough ranked matches in this mode yet." : "Loading...");
		}
		else {
			qbool up = pts[np - 1] >= pts[0];
			color_t c = up ? COL_WIN : COL_LOSS;
			float px = box.x + WP(20), pw = box.w - WP(40), ptop = box.y + WP(54), pbot = box.y + WP(157);
			float span = max(1.0f, hi - lo), grow = ProfileIn(1, 0, 0.8f);
			int col, cols = (int)(pw / 2);   // a strip every 2 units over the line (the 2D batch is finite)
			int d = (int)(pts[np - 1] - pts[0]);
			UI_TextBox(Rect(box.x, box.y + WP(22), box.w - WP(20), 0), TS(F_BODY, WP(11), 0, c), HA_RIGHT, VA_TOP, d >= 0 ? va("+%d", d) : va("%d", d));
			// area: the gradient in one piece under the whole plot, then the
			// panel's own solid colour laid over everything above the line, a
			// strip every 2 units. Solid strips can overlap without a seam;
			// gradient strips each sampling their own rows left lines through
			// the fill where they met.
			UI_Pic(Rect(px, ptop, pw, pbot - ptop), up ? "trend-fill-win" : "trend-fill-loss", 1.0f);
			for (col = 0; col < cols; col++) {
				float u = (col + 0.5f) / cols * (np - 1), f = u - floor(u);
				int a = (int)floor(u), b = min(np - 1, a + 1);
				float v = pts[a] + (pts[b] - pts[a]) * f;
				float y = pbot - (v - lo) / span * (pbot - ptop) * grow;
				UI_Fill(Rect(px + col * pw / cols - 0.5f, ptop - 1, pw / cols + 1.0f, y - ptop + 1), COL_SURFACE);
			}
			for (i = 1; i < np; i++) {
				float xa = px + pw * (i - 1) / (np - 1), xb = px + pw * i / (np - 1);
				float ya = pbot - (pts[i - 1] - lo) / span * (pbot - ptop) * grow, yb = pbot - (pts[i] - lo) / span * (pbot - ptop) * grow;
				UI_Line(xa, ya, xb, yb, WP(1.6f), c);
			}
			UI_TextAt(px, box.y + WP(167), ax, va("%d", (int)pts[0]));
			UI_TextBox(Rect(px, box.y + WP(167), pw, 0), ax, HA_RIGHT, VA_TOP, va("%d", (int)pts[np - 1]));
		}
	}

	// six tiles
	{
		const char *labels[6] = { "AVG FRAGS", "WINRATE", "RECORD", "EFFICIENCY", "K / D", "QWLR" };
		const char *vals[6];
		color_t cols[6];
		char rec[24];
		int wr = n ? (int)(100.0f * wins / n + 0.5f) : 0;
		float q = qn ? qsum / qn : -1;
		snprintf(rec, sizeof(rec), "%d-%d", wins, n - wins);
		vals[0] = fn ? va("%.1f", frags / (float)fn) : "-";
		vals[1] = n ? va("%d%%", wr) : "-";
		vals[2] = n ? rec : "-";
		vals[3] = frags + deaths ? va("%d%%", (int)(100.0f * frags / (frags + deaths) + 0.5f)) : "-";
		vals[4] = deaths ? va("%.2f", frags / (float)deaths) : fn ? va("%d", frags) : "-";
		vals[5] = q >= 0 ? va("%.2f", q) : "-";
		for (i = 0; i < 6; i++) cols[i] = COL_WHITE;
		if (n) { cols[1] = WinrateColor(wr); cols[2] = wins * 2 >= n ? COL_WIN : COL_LOSS; }
		if (q >= 0) cols[5] = QwlrColor(q);
		for (i = 0; i < 6; i++) {
			float tw = (r.w - WP(40) - 5 * WP(13)) / 6;
			qwl_rect_t t = Rect(x0 + WP(20) + i * (tw + WP(13)), y0 + WP(323), tw, WP(70));
			float e = ProfileIn(2 + i, 0.05f, 0.55f), old = PushAlpha(e);
			qwl_text_t vt = TS(F_DISPLAY, WP(21), 0.03f, cols[i]), lt = TLabel(WP(8.5f), COL_FG_DIM);
			lt.track = 0.3f;
			t = ROffset(t, 0, WP(8) * (1 - e));
			UI_NineSlice(t, WP(10), "rr-surface", 1.0f);
			UI_TextAt(t.x + WP(16), t.y + WP(26) - UI_CapHeight(vt) / 2, vt, vals[i]);
			if (i == 5) {
				UI_Pic(Rect(t.x + WP(16), t.y + WP(46), WP(8), WP(8)), "logo-mark", 1.0f);
				UI_TextAt(t.x + WP(28), t.y + WP(50) - UI_CapHeight(lt) / 2, lt, labels[i]);
			}
			else UI_TextAt(t.x + WP(16), t.y + WP(50) - UI_CapHeight(lt) / 2, lt, labels[i]);
			PopAlpha(old);
		}
	}
}

// ---- whose profile, which tab --------------------------------------------
//
// The profile shows the signed-in player unless a name elsewhere was pressed
// (ladder, roster, an opponent, a clip's maker or POV): then that player's,
// with BACK to wherever it was opened from.

#define PROF_TABS    7
static const char *prof_tab_names[PROF_TABS] = { "SUMMARY", "MATCHES", "STATISTICS", "MASTERY", "ACHIEVEMENTS", "RELICS", "CLIPS" };
char   prof_user[40];            // "" = the signed-in player
static int    prof_tab = 0;
static double prof_tab_t0 = -10;        // the tab's content enters from here
static qwl_glide_t ptab_glide;
static int    stat_mode = 0;            // Statistics: 0 overall, else 1 + qwl_profile_mode_ids index
static double stat_t0 = -10;
static qwl_glide_t smode_glide;
static qwl_prof_back_t prof_hist[PROF_HIST];
static int    prof_hist_n = 0;
static char   prof_opp[QWL_PROFILE_MATCHES][40];   // single-opponent rows: who the name points at

static void Profile_Tab(int t)
{
	t = bound(0, t, PROF_TABS - 1);
	if (t == prof_tab) return;
	prof_tab = t;
	prof_tab_t0 = curtime;
	UI_ScrollReset(&prof_scroll);
	S_LocalSound("misc/menu1.wav");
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
	prof_tab_t0 = prof_t0 = curtime;
	UI_ScrollReset(&prof_scroll);
	if (tab == TAB_PROFILE) {
		page_prev = TAB_PROFILE;     // re-enter in place: the page fades up on its new player
		page_t0 = curtime;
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
	S_LocalSound("misc/menu1.wav");
}

static void Profile_Back(void)
{
	if (!prof_hist_n) { Profile_Show("", 0); return; }
	prof_hist_n--;
	if (prof_hist[prof_hist_n].tab == TAB_PROFILE) Profile_Show(prof_hist[prof_hist_n].user, prof_hist[prof_hist_n].ptab);
	else {
		strlcpy(prof_user, prof_hist[prof_hist_n].user, sizeof(prof_user));
		prof_tab = prof_hist[prof_hist_n].ptab;
		Page_Go(prof_hist[prof_hist_n].tab);
	}
	S_LocalSound("misc/menu1.wav");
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
		color_t well = QWL_RGB(0x0c0d11, 255);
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
		UI_NineSlice(Rect(x0, y0, w, WP(100)), WP(12), "rr-surface-grad", 1.0f);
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
	S_LocalSound("misc/menu1.wav");
}

static float StatIn(int i, float step, float dur)
{
	return Stagger(ViewClock(max(stat_t0, prof_tab_t0)), i, step, dur);   // a mode change or the tab, whichever came last
}

static float Draw_StatsTab(float x0, float y0, float w, const qwl_profile_t *P, const char *who, float dt)
{
	static qwl_career_t C;   // kept between frames: refreshed only when it changes
	float y = y0, e, old;
	int i, wins = 0, losses = 0, games, wr;

	// mode pills: overall + every mode, unplayed ones dimmed (the web's selector)
	{
		const char *labels[QWL_PROFILE_MODES + 1];
		unsigned unplayed = 0;
		for (i = 0; i <= QWL_PROFILE_MODES; i++) {
			labels[i] = i ? qwl_mock_modes[i - 1].label : "OVERALL";   // raw: UI_Upper has four buffers
			if (i > 0 && !P->modes[i - 1].played) unplayed |= 1u << i;
		}
		e = TabIn(0, 0, 0.5f); old = PushAlpha(e);
		UI_Chips(x0, y, WP(34), WP(12.5f), labels, QWL_PROFILE_MODES + 1, stat_mode, HIT_SMODE0, unplayed, &smode_glide, dt);
		PopAlpha(old);
		y += WP(54);
	}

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
		UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
		UI_TextBox(Rect(r.x, r.y + WP(52), r.w, 0), TLabel(WP(13), COL_FG_2), HA_CENTER, VA_TOP, va("NO %s MATCHES YET", StatModeLabel(stat_mode)));
		UI_TextBox(Rect(r.x, r.y + WP(80), r.w, 0), TBody(WP(12), COL_FG_DIM), HA_CENTER, VA_TOP,
		           va("Stats appear here once %s plays ranked games.", P->username));
		PopAlpha(old);
		return y + r.h;
	}

	// ---- hero: the win-rate gauge beside six career figures
	{
		qwl_rect_t g = Rect(x0, y, WP(280), WP(296)), k = Rect(x0 + WP(296), y, w - WP(296), WP(296));
		float cx = g.x + g.w / 2, cy = g.y + WP(150), rad = WP(62), sweep;
		qwl_text_t big = TS(F_DISPLAY, WP(40), 0.02f, COL_WHITE), pc = TS(F_DISPLAY, WP(20), 0, COL_ACCENT), lab = TLabel(WP(8), COL_FG_DIM);
		lab.track = 0.35f;
		e = StatIn(1, 0, 0.7f); old = PushAlpha(e);
		g = ROffset(g, 0, WP(12) * (1 - e));
		UI_NineSlice(g, WP(12), "rr-surface-grad", 1.0f);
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
				float sx = g.x + g.w / 2 + (i - 1) * WP(76);
				qwl_text_t v = TS(F_DISPLAY, WP(19), 0.02f, gs[i].c);
				UI_TextBox(Rect(sx - WP(38), g.y + WP(242), WP(76), 0), v, HA_CENTER, VA_TOP, gs[i].v);
				UI_TextBox(Rect(sx - WP(38), g.y + WP(242) + UI_CapHeight(v) + WP(7), WP(76), 0), lab, HA_CENTER, VA_TOP, gs[i].l);
				if (i) UI_Fill(Rect(sx - WP(38), g.y + WP(242), 1, WP(28)), COL_RULE_STRONG);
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
		y += WP(296) + WP(20);
	}

	// ---- match awards (team modes)
	if (C.mvp_eligible > 0) {
		qwl_rect_t r = Rect(x0, y, w, WP(170));
		char a[12], b[12], c[12];
		e = StatIn(4, 0, 0.6f); old = PushAlpha(e);
		Draw_Panel(r, "MATCH AWARDS", va("%d TEAM SERIES", C.mvp_eligible));
		snprintf(a, sizeof(a), "%d", C.match_mvps); snprintf(b, sizeof(b), "%d", C.map_mvps);
		snprintf(c, sizeof(c), "%d%%", (int)(100.0f * C.match_mvps / C.mvp_eligible + 0.5f));
		{
			qwl_rect_t in = Rect(r.x + WP(20), r.y + WP(66), r.w - WP(40), WP(84));
			Draw_Well(RCol(in, 3, WP(12), 0), a, "PLAYER OF THE MATCH", COL_GOLD, WP(30));
			Draw_Well(RCol(in, 3, WP(12), 1), b, "MAP MVPS", COL_WHITE, WP(30));
			Draw_Well(RCol(in, 3, WP(12), 2), c, "MVP RATE", COL_WHITE, WP(30));
		}
		PopAlpha(old);
		y += r.h + WP(20);
	}

	// ---- item control: the item, its per-map average, the total
	{
		static const char *art[QWL_CAREER_ITEMS] = { "red-armor", "yellow-armor", "green-armor", "mega-health", "quad", "pent", "ring" };
		static const float aspect[QWL_CAREER_ITEMS] = { 256 / 191.0f, 256 / 191.0f, 256 / 192.0f, 256 / 251.0f, 184 / 256.0f, 244 / 256.0f, 246 / 256.0f };
		static const unsigned glow[QWL_CAREER_ITEMS] = { 0xff2e43, 0xf5c542, 0x34d977, 0xffffff, 0x4aa3ff, 0xff2e43, 0xe6b44d };
		qwl_rect_t r = Rect(x0, y, w, WP(200));
		qbool any = false;
		for (i = 0; i < QWL_CAREER_ITEMS; i++) any |= C.items[i] > 0;
		if (any) {
			e = StatIn(5, 0, 0.6f); old = PushAlpha(e);
			Draw_Panel(r, "ITEM CONTROL", "AVG PER MAP  -  TOTAL");
			for (i = 0; i < QWL_CAREER_ITEMS; i++) {
				qwl_rect_t c = RCol(Rect(r.x + WP(20), r.y + WP(64), r.w - WP(40), WP(120)), QWL_CAREER_ITEMS, WP(8), i);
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
			y += r.h + WP(20);
		}
	}

	// ---- weapon control: RL and LG, taken / dropped / enemy kills / transfers
	{
		static const char *wk[2] = { "rl", "lg" }, *lab[4] = { "TAKEN", "DROPPED", "ENEMY KILLS", "TRANSFERS" };
		static const float aspect[2] = { 256 / 129.0f, 256 / 142.0f };
		qwl_rect_t r = Rect(x0, y, w, WP(68) + 2 * WP(76) + WP(14));
		e = StatIn(7, 0, 0.6f); old = PushAlpha(e);
		Draw_Panel(r, "WEAPON CONTROL", "AVG PER MAP  -  TOTAL");
		for (i = 0; i < 2; i++) {
			float ry = r.y + WP(64) + i * WP(80), cy = ry + WP(36);
			int j;
			if (i) UI_Fill(Rect(r.x + WP(20), ry - WP(2), r.w - WP(40), 1), COL_RULE);
			UI_PicTint(Rect(r.x + WP(16), cy - WP(28), WP(96), WP(44)), "glow-white", COL_WHITE, 0.10f);
			UI_Pic(Rect(r.x + WP(64) - WP(36) * aspect[i] / 2, cy - WP(26), WP(36) * aspect[i], WP(36)), va("items/%s", wk[i]), 1.0f);
			UI_TextBox(Rect(r.x + WP(20), cy + WP(16), WP(88), 0), TLabel(WP(9), COL_FG_2), HA_CENTER, VA_TOP, wk[i]);
			for (j = 0; j < 4; j++) {
				qwl_rect_t c = RCol(Rect(r.x + WP(130), ry + WP(4), r.w - WP(150), WP(64)), 4, WP(10), j);
				int n = C.control[i][j];
				float avg = C.control_avg[i][j] >= -1.5f ? C.control_avg[i][j] : C.maps_played ? n / (float)C.maps_played : 0;
				float o2 = PushAlpha(n ? 1.0f : 0.4f);
				qwl_text_t v = TS(F_DISPLAY, WP(21), 0.02f, COL_WHITE), t = TS(F_BODY, WP(10), 0, COL_FG_DIM), l = TLabel(WP(8), COL_FG_DIM);
				l.track = 0.3f;
				UI_TextBox(Rect(c.x, c.y + WP(6), c.w, 0), v, HA_CENTER, VA_TOP, C.control_avg[i][j] == -1 ? "-" : va("%.1f", avg));
				UI_TextBox(Rect(c.x, c.y + WP(6) + UI_CapHeight(v) + WP(8), c.w, 0), t, HA_CENTER, VA_TOP, FmtThousands(n));
				UI_TextBox(Rect(c.x, c.y + WP(6) + UI_CapHeight(v) + WP(26), c.w, 0), l, HA_CENTER, VA_TOP, lab[j]);
				PopAlpha(o2);
			}
		}
		PopAlpha(old);
		y += r.h + WP(20);
	}

	// ---- combat totals | weapon accuracy, side by side
	{
		struct { const char *l; char v[24]; } rows[9];
		int n = 0;
		float cw = (w - WP(20)) / 2, rh = WP(36), h;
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
		b = Rect(x0 + cw + WP(20), y, cw, h);
		e = StatIn(8, 0, 0.6f); old = PushAlpha(e);
		UI_NineSlice(a, WP(12), "rr-surface-grad", 1.0f);
		UI_NineSlice(b, WP(12), "rr-surface-grad", 1.0f);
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
			float o2 = PushAlpha(unused ? 0.4f : 1.0f), bw = WP(120), fill = acc > 0 ? acc / 100.0f * EaseOutQuint(StatIn(9 + i, 0.04f, 0.9f)) : 0;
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
		PopAlpha(old);
		y += h + WP(20);
	}

	// ---- win rate per map: glowing bars, hot streaks flagged
	if (C.map_count) {
		qwl_rect_t r = Rect(x0, y, w, WP(66) + C.map_count * WP(34) + WP(8));
		e = StatIn(10, 0, 0.6f); old = PushAlpha(e);
		Draw_Panel(r, "WIN RATE PER MAP", "WIN%  -  W-L");
		for (i = 0; i < C.map_count; i++) {
			float ry = r.y + WP(62) + i * WP(34), cy = ry + WP(15), bx = r.x + WP(130), bw = r.w - WP(130) - WP(170);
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
		PopAlpha(old);
		y += r.h;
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
	id = tier > 0 ? RarityColor(A->fams[f].tiers[tier - 1].rarity, 255) : QWL_RGB(0x5a616b, 255);

	r = ROffset(r, 0, WP(10) * (1 - e));
	UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
	if (tier > 0) UI_PicTint(Rect(r.x - r.w * 0.25f, r.y - r.h * 0.7f, r.w * 0.9f, r.h * 1.4f), "glow-white", id, 0.16f);
	UI_NineSliceTint(r, WP(12), "rim-white", id, tier > 0 ? 0.28f : 0.10f);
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
			color_t c = done || act ? RarityColor(rr, 255) : QWL_RGB(0x4a4f57, 255);
			qwl_text_t nl = TLabel(WP(7.5f), c);
			nl.track = 0.06f;
			UI_TextBox(Rect(cx - cw / 2, ly, cw, 0), nl, HA_CENTER, VA_TOP, names[rr]);
			if (done) UI_PicTint(Rect(cx - WP(9), ly + WP(10), WP(18), WP(18)), "diamond", c, 1.0f);
			else if (act) UI_PicTint(Rect(cx - WP(9), ly + WP(10), WP(18), WP(18)), "diamond-ring", c, 0.6f + 0.4f * (float)sin(curtime * 3.9));
			else UI_PicTint(Rect(cx - WP(7), ly + WP(12), WP(14), WP(14)), "diamond-ring", QWL_RGB(0x2a2e35, 255), 1.0f);
			UI_TextBox(Rect(cx - cw / 2, ly + WP(31), cw, 0), TS(F_BODY, WP(9), 0, done ? c : act ? COL_FG_2 : QWL_RGB(0x4a4f57, 255)), HA_CENTER, VA_TOP, FmtK(A->fams[f].tiers[i].threshold));
		}
	}
	PopAlpha(old);
}

static float Draw_MasteryTab(float x0, float y0, float w, const char *who)
{
	static qwl_achs_t snap;   // kept between frames: refreshed only when it changes
	qwl_achs_t *A = &snap;
	float y = y0, cw = (w - WP(14)) / 2, ch = WP(178);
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
			Draw_MasteryCard(Rect(x0 + (n % 2) * (cw + WP(14)), y + (n / 2) * (ch + WP(14)), cw, ch), A, i, n + g * 4);
			n++;
		}
		y += ((n + 1) / 2) * (ch + WP(14)) + WP(18);
	}
	return y;
}

// ---- ACHIEVEMENTS -----------------------------------------------------------

static void Draw_FeatCard(qwl_rect_t r, const char *id, const char *name, const char *desc, int rarity, qbool earned, int idx)
{
	color_t c = RarityColor(rarity, 255);
	float e = TabIn(2 + min(idx, 20), 0.03f, 0.55f), old = PushAlpha(e);
	qwl_rect_t em = Rect(r.x + WP(14), r.y + (r.h - WP(64)) / 2, WP(64), WP(64));
	r = ROffset(r, 0, WP(8) * (1 - e));
	em = ROffset(em, 0, WP(8) * (1 - e));
	UI_NineSlice(r, WP(11), "rr-surface-grad", 1.0f);
	if (earned) {
		UI_PicTint(Rect(r.x - r.w * 0.2f, r.y - r.h, r.w * 0.8f, r.h * 2), "glow-white", c, 0.2f);
		UI_NineSliceTint(r, WP(11), "rim-white", c, 0.5f);
	}
	else UI_NineSlice(r, WP(11), "rim-border", 0.8f);
	UI_PicTint(Rect(r.x + WP(8), r.y - WP(1), r.w * 0.55f, WP(3)), "glow-line", c, earned ? 0.95f : 0.5f);

	UI_NineSlice(em, WP(8), "rr-ink", 1.0f);
	UI_NineSliceTint(em, WP(8), "rim-white", c, earned ? 0.4f : 0.18f);
	if (UI_PicExists(va("ach/%s", id))) {
		UI_Pic(em, va("ach/%s", id), earned ? 1.0f : 0.28f);
	}
	else UI_PicTint(RCentered(em, WP(26), WP(26)), earned ? "icon-check" : "icon-lock", earned ? c : RarityColor(rarity, 150), 1.0f);
	{
		float x = em.x + em.w + WP(14), tw = r.x + r.w - x - WP(34);
		qwl_text_t nt = THead(WP(13.5f), earned ? c : QWL_RGB(0xd6dae0, 255));
		UI_TextFit(x, r.y + WP(22), nt, tw, name);
		if (desc && desc[0]) {
			qwl_rect_t clip = Rect(x, r.y + WP(40), tw + WP(24), WP(36));
			UI_ClipBegin(clip);
			UI_Paragraph(x, r.y + WP(44), TBody(WP(11.5f), earned ? COL_FG_2 : COL_FG_DIM), tw + WP(20), WP(16), desc);
			UI_ClipEnd();
		}
	}
	if (earned) {
		float bx = r.x + r.w - WP(22), by = r.y + WP(20);
		UI_Circle(bx, by, WP(9), COL_WIN);
		UI_PicTint(Rect(bx - WP(6), by - WP(6), WP(12), WP(12)), "icon-check", QWL_RGB(0x08130c, 255), 1.0f);
	}
	PopAlpha(old);
}

static float Draw_AchievementsTab(float x0, float y0, float w, const char *who)
{
	static const char *rnames[5] = { "COMMON", "RARE", "EPIC", "LEGENDARY", "MYTHIC" };
	static qwl_achs_t snap;   // kept between frames: refreshed only when it changes
	qwl_achs_t *A = &snap;
	float y = y0, e, old;
	int rr, i, idx = 0;
	QWL_API_Achievements(who, A);
	if (A->state != QWL_LADDER_READY) {
		qwl_text_t t = TLabel(WP(11), A->state == QWL_LADDER_FAILED ? COL_LOSS : COL_FG_DIM);
		t.track = 0.3f;
		UI_TextAt(x0 + WP(4), y + WP(10), t, A->state == QWL_LADDER_FAILED ? "ACHIEVEMENTS UNAVAILABLE" : "LOADING ACHIEVEMENTS...");
		return y + WP(60);
	}

	// summary: how far through the feats, on a lit bar
	{
		qwl_rect_t r = Rect(x0, y, w, WP(118));
		float pct = A->count ? A->earned / (float)A->count : 0, grow = EaseOutQuint(TabIn(1, 0, 1.1f));
		qwl_text_t h = TLabel(WP(14), COL_FG_2), big = TS(F_DISPLAY, WP(22), 0.02f, COL_WHITE), dim = TS(F_DISPLAY, WP(22), 0.02f, COL_FG_DIM);
		qwl_text_t sub = TLabel(WP(8.5f), COL_FG_FAINT), pc = TLabel(WP(9), COL_ACCENT), of = TS(F_BODY, WP(10.5f), 0, COL_FG_FAINT);
		const char *tot = va(" / %d", A->count);
		h.track = 0.3f; sub.track = 0.18f; pc.track = 0.15f;
		e = TabIn(0, 0, 0.6f); old = PushAlpha(e);
		UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
		UI_Pic(Rect(r.x - r.w * 0.15f, r.y - r.h * 1.2f, r.w * 0.6f, r.h * 2.4f), "glow-accent", 0.12f);
		UI_NineSlice(r, WP(12), "rim-accent", 0.3f);
		UI_PicTint(Rect(r.x + WP(8), r.y - WP(1), r.w * 0.6f, WP(3)), "glow-line", COL_ACCENT, 0.9f);
		UI_PicTint(Rect(r.x + WP(14), r.y + WP(16), WP(20), WP(20)), "diamond", COL_ACCENT, 1.0f);
		UI_TextAt(r.x + WP(42), r.y + WP(21), h, "ACHIEVEMENTS");
		UI_TextAt(r.x + r.w - WP(20) - UI_TextWidth(dim, tot), r.y + WP(18), dim, tot);
		UI_TextBox(Rect(r.x, r.y + WP(18), r.w - WP(20) - UI_TextWidth(dim, tot), 0), big, HA_RIGHT, VA_TOP, va("%d", A->earned));
		UI_TextAt(r.x + WP(20), r.y + WP(50), sub, "UNLOCK FEATS OF SKILL ACROSS FIVE RARITIES");
		UI_NineSlice(Rect(r.x + WP(20), r.y + WP(70), r.w - WP(40), WP(7)), WP(3.5f), "rr-bg", 1.0f);
		if (pct > 0) {
			qwl_rect_t f = Rect(r.x + WP(20), r.y + WP(70), max(WP(7), (r.w - WP(40)) * pct * grow), WP(7));
			UI_PicTint(Rect(f.x - WP(6), f.y - WP(8), f.w + WP(12), WP(23)), "glow-line", COL_ACCENT, 0.6f);
			UI_NineSlice(f, WP(3.5f), "rr-accent", 1.0f);
		}
		UI_TextAt(r.x + WP(20), r.y + WP(90), pc, va("%d%% UNLOCKED", (int)(pct * 100 + 0.5f)));
		UI_TextBox(Rect(r.x, r.y + WP(89), r.w - WP(20), 0), of, HA_RIGHT, VA_TOP, va("%d of %d earned", A->earned, A->count));
		PopAlpha(old);
		y += r.h + WP(30);
	}

	// by rarity, three across
	for (rr = 0; rr < 5; rr++) {
		int n = 0, got = 0, k = 0;
		float cw = (w - 2 * WP(12)) / 3, ch = WP(96);
		for (i = 0; i < A->count; i++) if (A->items[i].rarity == rr) { n++; got += A->items[i].earned; }
		if (!n) continue;
		Draw_GroupHead(x0, y, w, rnames[rr], RarityColor(rr, 255), va("%d/%d", got, n));
		y += WP(28);
		// earned first, as the web lists them
		for (i = 0; i < A->count; i++) {
			if (A->items[i].rarity != rr || !A->items[i].earned) continue;
			Draw_FeatCard(Rect(x0 + (k % 3) * (cw + WP(12)), y + (k / 3) * (ch + WP(12)), cw, ch), A->items[i].id, A->items[i].name, A->items[i].desc, rr, true, idx++);
			k++;
		}
		for (i = 0; i < A->count; i++) {
			if (A->items[i].rarity != rr || A->items[i].earned) continue;
			Draw_FeatCard(Rect(x0 + (k % 3) * (cw + WP(12)), y + (k / 3) * (ch + WP(12)), cw, ch), A->items[i].id, A->items[i].name, A->items[i].desc, rr, false, idx++);
			k++;
		}
		y += ((k + 2) / 3) * (ch + WP(12)) + WP(22);
	}
	return y;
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
				UI_PicTint(Rect(n.x + n.w / 2 - WP(60), n.y + WP(160), WP(120), WP(30)), "relic-plinth", QWL_RGB(0x3a3d46, 255), 0.6f);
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
static void Draw_Profile(float dt)
{
	qwl_me_t me = QWL_API_Me();
	static qwl_profile_t snap;   // kept between frames: refreshed only when it changes
	qwl_profile_t *P = &snap;
	const qwl_pmode_t *pm;
	const char *who = ProfileWho();
	qbool own = !prof_user[0];
	float x0 = (CW - WP(PROF_W)) / 2, y0, e, old, bottom;
	int i;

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
	pm = &P->modes[prof_mode];

	// the page scrolls under the top bar, like the site's
	UI_ScrollStep(&prof_scroll, dt);
	y0 = BAR_H + WP(30) - prof_scroll.pos;

	// ---- left
	e = HeaderIn(0, 0, 0.7f); old = PushAlpha(e);
	{
		qwl_card_t c = { P->username, P->avatar, P->cover, P->frame, P->online };
		qwl_rect_t cr = Rect(x0, y0 + WP(24) * (1 - e), WP(310), WP(415));
		// unknown looks: a plate breathing until they're in, never the defaults
		if (P->state == QWL_LADDER_READY || own || Seed_Find(who) >= 0) UI_ProfileCard(cr, &c);
		else {
			UI_NineSlice(cr, WP(12), "rr-surface-grad", 1.0f);
			UI_NineSlice(cr, WP(12), "rim-dim", 0.25f + 0.15f * (float)sin(curtime * 4));
		}
	}
	PopAlpha(old);
	e = HeaderIn(1, 0.07f, 0.6f); old = PushAlpha(e);
	{
		// your own: CUSTOMIZE PROFILE; someone else's: back to where you came from
		qwl_rect_t b = Rect(x0, y0 + WP(440), WP(310), WP(40));
		int id = own ? HIT_PCUSTOM : HIT_PBACK;
		qwl_text_t t = TLabel(WP(13), COL_WHITE);
		t.track = 0.06f;
		if (own) {
			UI_NineSlice(b, WP(6), UI_Hover() == id ? "rr-surface-hi" : "rr-ink", 0.9f);
			UI_NineSlice(b, WP(6), UI_Hover() == id ? "rim-accent" : "rim-strong", 1.0f);
			UI_TextBox(b, t, HA_CENTER, VA_MIDDLE, "CUSTOMIZE PROFILE");
		}
		if (own) UI_Region(id, b);
		Draw_ProfileFacts(Rect(x0, y0 + (own ? WP(499) : WP(440)), WP(310), WP(27) * 6), P);
	}
	PopAlpha(old);
	{
		int facts = 4 + (P->twitch[0] != 0) + (P->clan4[0] != 0) + (P->clan2[0] != 0);
		float ay = y0 + (own ? WP(499) : WP(440)) + WP(27) * facts + WP(26);
		e = HeaderIn(2, 0.07f, 0.6f); old = PushAlpha(e);
		Draw_ActivityPanel(Rect(x0, ay, WP(310), WP(253)), P);
		Draw_AchievementsPanel(Rect(x0, ay + WP(276), WP(310), P->ach_earned ? WP(110) + WP(24) * min(4, P->ach_earned) : WP(150)), P);
		PopAlpha(old);
		bottom = ay + WP(276) + WP(210);
	}

	// ---- right
	{
		float rx = x0 + WP(PROF_RX), rw = WP(PROF_RW), cy = y0 + WP(65);
		qwl_text_t t = TS(F_DISPLAY, WP(15), 0.04f, COL_FG_DIM);
		float x = rx, tx = 0, tw = 0;
		static qwl_clips_t clsnap;
		qwl_clips_t *CL = &clsnap;
		t.upper = true;
		QWL_API_Clips(who, "new", "", CL);   // the CLIPS tab's count
		e = HeaderIn(0, 0, 0.6f); old = PushAlpha(e);
		for (i = 0; i < PROF_TABS; i++) {
			float w = UI_TextWidth(t, prof_tab_names[i]);
			if (i == prof_tab) { tx = x; tw = w; }
			x += w + WP(20) + (i == PROF_TABS - 1 && CL->total ? WP(26) : 0);
		}
		UI_Glide(&ptab_glide, tx, tw, dt, 18.0f);
		x = rx;
		for (i = 0; i < PROF_TABS; i++) {
			float w = UI_TextWidth(t, prof_tab_names[i]);
			t.color = i == prof_tab ? COL_WHITE : UI_Hover() == HIT_PTAB0 + i ? COL_FG : COL_FG_DIM;
			UI_TextBox(Rect(x, y0 + WP(8), w, WP(28)), t, HA_LEFT, VA_MIDDLE, prof_tab_names[i]);
			if (i == PROF_TABS - 1 && CL->total) {
				qwl_rect_t bd = Rect(x + w + WP(7), y0 + WP(13), WP(18), WP(18));
				UI_NineSlice(bd, WP(9), "rr-surface-3", 1.0f);
				UI_TextBox(bd, TS(F_BODY, WP(10), 0, COL_FG_2), HA_CENTER, VA_MIDDLE, va("%d", CL->total));
				w += WP(26);
			}
			UI_Region(HIT_PTAB0 + i, Rect(x - WP(8), y0 + WP(4), w + WP(16), WP(40)));
			x += w + WP(20);
		}
		UI_Fill(Rect(ptab_glide.x, y0 + WP(42), ptab_glide.w, WP(3)), COL_ACCENT);
		UI_Fill(Rect(rx, y0 + WP(45), rw, 1), COL_RULE_STRONG);
		// region + season pickers
		{
			const char *labs[2] = { "EUROPE", "SEASON 1 (CURRENT)" };
			float ws[2] = { WP(137), WP(161) }, px = rx + rw;
			qwl_text_t lt = TLabel(WP(10.5f), COL_WHITE);
			lt.track = 0.05f;
			for (i = 1; i >= 0; i--) {
				qwl_rect_t b;
				px -= ws[i];
				b = Rect(px, y0 + WP(5), ws[i], WP(32));
				UI_NineSlice(b, WP(6), "rr-surface-2", 1.0f);
				UI_NineSlice(b, WP(6), "rim-dim", 0.6f);
				UI_TextBox(Rect(b.x + WP(11), b.y, 0, b.h), lt, HA_LEFT, VA_MIDDLE, labs[i]);
				UI_Pic(Rect(b.x + b.w - WP(20), b.y + b.h / 2 - WP(5), WP(10), WP(10)), "icon-chevron-down", 0.7f);
				px -= WP(21);
			}
		}
		PopAlpha(old);

		switch (prof_tab) {
		case 0:
			// mode chips, the selected one in an accent wash that glides
			{
				const char *labels[QWL_MODES];
				for (i = 0; i < QWL_MODES; i++) labels[i] = qwl_mock_modes[i].label;
				e = HeaderIn(1, 0.06f, 0.6f); old = PushAlpha(e);
				UI_Chips(rx, y0 + WP(65), WP(34), WP(12.5f), labels, QWL_MODES, prof_mode, HIT_PMODE0, 0, &pmode_glide, dt);
				PopAlpha(old);
			}
			e = max(HeaderIn(2, 0.06f, 0.6f), 0) * TabIn(0, 0, 0.5f); old = PushAlpha(e);
			Draw_SeasonBox(Rect(rx, y0 + WP(119) + WP(16) * (1 - e), rw, WP(280)), P, pm, &qwl_mock_modes[prof_mode]);
			PopAlpha(old);
			e = HeaderIn(3, 0.06f, 0.6f) * TabIn(1, 0.06f, 0.5f); old = PushAlpha(e);
			Draw_PerformancePanel(Rect(rx, y0 + WP(419) + WP(16) * (1 - e), rw, WP(416)), P, pm, qwl_profile_mode_ids[prof_mode]);
			PopAlpha(old);
			e = HeaderIn(4, 0.06f, 0.6f) * TabIn(2, 0.06f, 0.5f); old = PushAlpha(e);
			bottom = max(bottom, y0 + WP(886) + Draw_MatchTable(rx, y0 + WP(886) + WP(16) * (1 - e), rw, P, 10, false));
			PopAlpha(old);
			break;
		case 1:
			bottom = max(bottom, cy + WP(36) + Draw_MatchTable(rx, cy + WP(36), rw, P, QWL_PROFILE_MATCHES, true));
			break;
		case 2:
			bottom = max(bottom, Draw_StatsTab(rx, cy, rw, P, who, dt));
			break;
		case 3:
			bottom = max(bottom, Draw_MasteryTab(rx, cy, rw, who));
			break;
		case 4:
			bottom = max(bottom, Draw_AchievementsTab(rx, cy, rw, who));
			break;
		case 5:
			bottom = max(bottom, Draw_RelicsTab(rx, cy, rw, who, P->username));
			break;
		default:
			bottom = max(bottom, Draw_ClipsTab(rx, cy, rw, who, dt));
			break;
		}
	}

	// how far the page can scroll: its bottom, plus air, past the footer line
	prof_scroll.max = max(0.0f, bottom + prof_scroll.pos + WP(30) - PAGE_BOTTOM);
	// content fades out into the footer rather than being cut by it
	Draw_ScrollShade(&prof_scroll, 0, CW);
	if (P->state == QWL_LADDER_FAILED) {
		qwl_text_t t = TLabel(8, COL_LOSS);
		t.track = 0.3f;
		UI_TextBox(Rect(0, BAR_H + 10, x0 + WP(PROF_W), 0), t, HA_RIGHT, VA_TOP, va("PROFILE UNAVAILABLE  -  %s", P->error));
	}
}

// ---------------------------------------------------------------------------
// the page

// PROFILE in the nav (and the avatar) is always your own.
static qbool Profile_Nav(void)
{
	prof_hist_n = 0;
	if (tab == TAB_PROFILE) { if (prof_user[0]) Profile_Show("", 0); }
	else { prof_user[0] = '\0'; prof_tab = 0; Page_Go(TAB_PROFILE); }
	S_LocalSound("misc/menu1.wav");
	return true;
}

static qbool Profile_Click(int id)
{
	if (id >= HIT_PMODE0 && id <= HIT_PMODE6) Profile_Mode(id - HIT_PMODE0);
	else if (id >= HIT_PTAB0 && id <= HIT_PTAB6) Profile_Tab(id - HIT_PTAB0);
	else if (id == HIT_PSEEALL) Profile_Tab(1);
	else if (id == HIT_PSTATS) { stat_mode = prof_mode + 1; stat_t0 = curtime; Profile_Tab(2); }
	else if (id == HIT_PALL) { QWL_API_OpenSite(va("/p/%s", ProfileWho())); S_LocalSound("misc/menu1.wav"); }
	else if (id == HIT_PBACK) Profile_Back();
	else if (id == HIT_PCUSTOM) { QWL_API_OpenSite("/settings"); S_LocalSound("misc/menu1.wav"); }
	else if (id >= HIT_POPP0 && id <= HIT_POPP_LAST) Profile_Open(prof_opp[id - HIT_POPP0]);
	else if (id >= HIT_PMATCH0 && id <= HIT_PMATCH_LAST) MatchReport_Open(prof_match_ids[id - HIT_PMATCH0]);
	else if (id >= HIT_SMODE0 && id <= HIT_SMODE7) {
		qwl_profile_t *P = (qwl_profile_t *)Q_calloc(1, sizeof(qwl_profile_t));
		QWL_API_Profile(ProfileWho(), P);
		Stat_Mode(id - HIT_SMODE0, P);
		Q_free(P);
	}
	else return false;
	return true;
}

static qbool Profile_Key(int key, wchar unichar)
{
	if ((key == K_ESCAPE || key == K_BACKSPACE) && prof_user[0]) { Profile_Back(); return true; }   // someone else's: back to where it was opened from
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
	PERSIST(p, stat_mode);
	PERSIST(p, prof_hist);
	PERSIST(p, prof_hist_n);
}

const qwl_page_t page_profile = { .draw = Draw_Profile, .nav = Profile_Nav, .click = Profile_Click, .key = Profile_Key, .scroll = &prof_scroll,
                                  .hover = Profile_Hover, .command = Profile_Command, .persist = Profile_Persist };

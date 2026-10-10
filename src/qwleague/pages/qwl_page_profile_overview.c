/*
QWLeague screen — PROFILE: OVERVIEW (qwl_page_profile.h).
*/

#include "qwl_page_profile.h"

static int         prof_mode;      // the mode looked at: index into qwl_mock_modes / qwl_profile_mode_ids
static int         map_metric;     // the maps compared by: 0 win rate, 1 games
TRANSIENT static double      mode_t0 = -10;  // the mode picked last: what's of it comes in anew from here
TRANSIENT static double      maps_t0 = -10;  // ...the maps' metric picked last: the maps alone come in anew
TRANSIENT static qwl_glide_t mode_glide;     // the picked mode's highlight, easing to it (x: its row's top)

static void Profile_Mode(int m)
{
	m = (m + QWL_MODES) % QWL_MODES;
	prof_drop = PDROP_NONE;
	if (m != prof_mode) {
		prof_mode = m;
		mode_t0 = UI_Now();
		UI_Sound(QWL_SND_TICK);
	}
}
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

float ProfOverview_Draw(float x0, float y0, float w, const qwl_profile_t *P, const char *who, qwl_rect_t *mode_box, qwl_rect_t *metric_box, float dt)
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

void ProfOverview_Dropdowns(qwl_rect_t mode_box, qwl_rect_t metric_box)
{
	const char *ml[QWL_MODES];
	float e, old;
	int i;
	for (i = 0; i < QWL_MODES; i++) ml[i] = qwl_mock_modes[i].label;
	e = TabIn(0, 0, 0.5f); old = PushAlpha(e);
	UI_Dropdown(metric_box, HIT_POMET, map_metric_labels, 2, map_metric, prof_drop == PDROP_OV_METRIC);
	UI_Dropdown(mode_box, HIT_POMODE, ml, QWL_MODES, prof_mode, prof_drop == PDROP_OV_MODE);
	PopAlpha(old);
}

qbool ProfOverview_Click(int id, int was_open)
{
	if (id >= HIT_POROW0 && id <= HIT_POROW6) Profile_Mode(id - HIT_POROW0);
	else if (id == HIT_POMODE) { prof_drop = was_open == PDROP_OV_MODE ? PDROP_NONE : PDROP_OV_MODE; UI_Sound(QWL_SND_TICK); }
	else if (id > HIT_POMODE && id <= HIT_POMODE + QWL_MODES) Profile_Mode(id - HIT_POMODE - 1);
	else if (id == HIT_POMET) { prof_drop = was_open == PDROP_OV_METRIC ? PDROP_NONE : PDROP_OV_METRIC; UI_Sound(QWL_SND_TICK); }
	else if (id == HIT_POMET + 1 || id == HIT_POMET + 2) {
		if (map_metric != id - HIT_POMET - 1) { map_metric = id - HIT_POMET - 1; maps_t0 = UI_Now(); }
		UI_Sound(QWL_SND_TICK);
	}
	else if (id == HIT_POMODE_LAST || id == HIT_POMET_LAST) { /* outside an open dropdown: the page closed it */ }
	else return false;
	return true;
}

// LEFT / RIGHT step through the modes.
qbool ProfOverview_Key(int key)
{
	if (key != K_LEFTARROW && key != K_RIGHTARROW) return false;
	Profile_Mode(prof_mode + (key == K_RIGHTARROW ? 1 : -1));
	return true;
}

void ProfOverview_Persist(qwl_persist_t *p)
{
	PERSIST(p, prof_mode);
	PERSIST(p, map_metric);
}

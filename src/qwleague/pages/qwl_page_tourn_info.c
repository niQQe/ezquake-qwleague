/*
QWLeague screen — TOURNAMENTS: a tournament's INFORMATION tab — its phase, overview, map pool,
divisions, rules; what's scheduled, what was just played (qwl_page_tourn.h).
*/

#include "qwl_page_tourn.h"

float Draw_TInfo(float x0, float y, float w, const qwl_tdetail_t *D, const qwl_tfixes_t *F)
{
	float lw = w - WP(340), rx = x0 + lw + WP(20), rw = WP(320), ly = y, ry = y;
	int i, played = 0, total = 0;
	qbool live = !strcmp(D->t.status, "active");
	for (i = 0; i < F->count; i++) {
		if (strcmp(F->items[i].stage, "group")) continue;
		total++;
		played += !strcmp(F->items[i].status, "finished");
	}

	// at a glance: the big numbers
	{
		struct { char v[24]; const char *l; } f[4] = { { "", NULL } };
		qwl_rect_t r = Rect(x0, ly, lw, WP(104));
		float e = TourIn(1, 0, 0.6f), old = PushAlpha(e);
		snprintf(f[0].v, 24, "%d", D->t.team_count); f[0].l = "TEAMS";
		snprintf(f[1].v, 24, "%d", D->div_count); f[1].l = D->div_count == 1 ? "DIVISION" : "DIVISIONS";
		snprintf(f[2].v, 24, "%d", D->map_count); f[2].l = "MAPS IN POOL";
		snprintf(f[3].v, 24, "%d/%d", played, total); f[3].l = "MATCHES PLAYED";
		UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
		UI_NineSlice(r, WP(12), "rim-border", 0.8f);
		for (i = 0; i < 4; i++) {
			qwl_rect_t c = RCol(RInsetXY(r, WP(24), WP(20)), 4, WP(16), i);
			qwl_text_t v = THead(WP(36), i == 3 && live ? COL_ACCENT_HOT : COL_WHITE), l = TLabel(WP(7.5f), COL_FG_DIM);
			l.track = 0.3f;
			if (i) UI_Fill(Rect(c.x - WP(8), c.y + WP(6), 1, c.h - WP(12)), COL_RULE);
			UI_TextAt(c.x + WP(8), c.y + WP(4), v, f[i].v);
			UI_TextAt(c.x + WP(8), c.y + WP(4) + UI_CapHeight(v) + WP(10), l, f[i].l);
		}
		PopAlpha(old);
		ly += r.h + WP(18);
	}
	// overview
	{
		qwl_rect_t r = Rect(x0, ly, lw, WP(222));
		const char *ks[6] = { "REGION", "MODE", "STARTS", "ENDS", "TEAMS", "FORMAT" };
		char v[6][48];
		float e = TourIn(2, 0, 0.6f), old = PushAlpha(e);
		snprintf(v[0], 48, "%s", TourRegionName(D->t.region));
		snprintf(v[1], 48, "%s", UI_Upper(D->t.mode));
		snprintf(v[2], 48, "%s", FmtDate(D->t.starts_at, "%b %d, %Y"));
		snprintf(v[3], 48, "%s", FmtDate(D->t.ends_at, "%b %d, %Y"));
		snprintf(v[4], 48, "%d", D->t.team_count);
		snprintf(v[5], 48, "%d DIVISION%s  -  BO%d", D->div_count, D->div_count == 1 ? "" : "S", max(1, D->t.bestof_group));
		Draw_Panel(r, "OVERVIEW", NULL);
		for (i = 0; i < 6; i++) {
			qwl_rect_t c = RCell(Rect(r.x + WP(20), r.y + WP(66), r.w - WP(40), r.h - WP(86)), 3, 2, WP(12), i);
			qwl_text_t k = TLabel(WP(7.5f), COL_ACCENT), vt = TS(F_DISPLAY, WP(15), 0.02f, COL_WHITE);
			k.track = 0.3f;
			UI_NineSlice(c, WP(8), "rr-surface", 1.0f);
			UI_TextAt(c.x + WP(14), c.y + WP(14), k, ks[i]);
			UI_TextFit(c.x + WP(14), c.y + WP(32), vt, c.w - WP(28), v[i]);
		}
		PopAlpha(old);
		ly += r.h + WP(18);
	}
	// map pool
	if (D->map_count) {
		qwl_rect_t r = Rect(x0, ly, lw, WP(68) + WP(120));
		float e = TourIn(3, 0, 0.6f), old = PushAlpha(e), mw = (r.w - WP(40) - (D->map_count - 1) * WP(10)) / D->map_count;
		Draw_Panel(r, "MAP POOL", va("%d MAPS", D->map_count));
		for (i = 0; i < D->map_count; i++) {
			qwl_rect_t m = Rect(r.x + WP(20) + i * (mw + WP(10)), r.y + WP(66), mw, WP(104));
			const char *pic = va("clipround/%s", D->map_pool[i]);
			float me = TourIn(4 + i, 0.05f, 0.5f), o2 = PushAlpha(me);
			UI_Pic(m, UI_PicExists(pic) ? pic : "clipround/_none", 1.0f);
			UI_NineSlice(m, WP(8), "rim-strong", 0.9f);
			UI_TextAt(m.x + WP(10), m.y + m.h - WP(22), THead(WP(13), COL_WHITE), D->map_pool[i]);
			PopAlpha(o2);
		}
		PopAlpha(old);
		ly += r.h + WP(18);
	}
	// divisions
	if (D->div_count) {
		qwl_rect_t r = Rect(x0, ly, lw, WP(68) + ((D->div_count + 1) / 2) * WP(82));
		float e = TourIn(5, 0, 0.6f), old = PushAlpha(e);
		Draw_Panel(r, "DIVISIONS", NULL);
		for (i = 0; i < D->div_count; i++) {
			qwl_rect_t c = Rect(r.x + WP(20) + (i % 2) * ((r.w - WP(52)) / 2 + WP(12)), r.y + WP(66) + (i / 2) * WP(82), (r.w - WP(52)) / 2, WP(70));
			int id = HIT_TO_DIVCARD0 + i;
			float k = UI_HoverK(id);
			UI_NineSlice(c, WP(10), k > 0.5f ? "rr-surface-hi" : "rr-surface", 1.0f);
			UI_NineSlice(c, WP(10), k > 0.5f ? "rim-accent" : "rim-border", 0.8f);
			UI_NineSlice(Rect(c.x + WP(14), c.y + WP(14), WP(42), WP(42)), WP(8), "rr-accent-dim", 1.0f);
			UI_TextBox(Rect(c.x + WP(14), c.y + WP(14), WP(42), WP(42)), THead(WP(18), COL_ACCENT_HOT), HA_CENTER, VA_MIDDLE, va("%02d", D->divs[i].ordinal));
			UI_TextAt(c.x + WP(70), c.y + WP(20), THead(WP(15), COL_WHITE), D->divs[i].name);
			UI_TextAt(c.x + WP(70), c.y + WP(42), TBody(WP(11), COL_FG_DIM), va("%d teams%s", D->divs[i].team_count, D->divs[i].playoff_seeds ? va("  -  top %d to playoffs", D->divs[i].playoff_seeds) : ""));
			UI_TextBox(Rect(c.x, c.y, c.w - WP(16), c.h), TLabel(WP(8), k > 0.5f ? COL_ACCENT_HOT : COL_FG_DIM), HA_RIGHT, VA_MIDDLE, "STANDINGS");
			UI_Region(id, c);
		}
		PopAlpha(old);
		ly += r.h + WP(18);
	}
	// rules
	{
		qwl_rect_t r = Rect(x0, ly, lw, D->rules[0] ? WP(200) : WP(110));
		float e = TourIn(6, 0, 0.6f), old = PushAlpha(e);
		Draw_Panel(r, "RULES", NULL);
		UI_ClipBegin(Rect(r.x + WP(20), r.y + WP(60), r.w - WP(40), r.h - WP(72)));
		UI_Paragraph(r.x + WP(20), r.y + WP(68), TBody(WP(12), D->rules[0] ? COL_FG_2 : COL_FG_DIM), r.w - WP(40), WP(18), D->rules[0] ? D->rules : "No rules posted yet.");
		UI_ClipEnd();
		PopAlpha(old);
		ly += r.h;
	}

	// right: scheduled, recent results
	{
		int pass;
		for (pass = 0; pass < 2; pass++) {
			const qwl_tfix_t *pick[5];
			int n = 0, k;
			qwl_rect_t r;
			float e = TourIn(2 + pass, 0.08f, 0.6f), old = PushAlpha(e);
			// scheduled: soonest deadline first; results: newest (last in the list) first
			if (!pass) {
				for (i = 0; i < F->count && n < 5; i++) if (!strcmp(F->items[i].status, "pending") || !strcmp(F->items[i].status, "live")) pick[n++] = &F->items[i];
			}
			else {
				for (i = F->count - 1; i >= 0 && n < 5; i--) if (!strcmp(F->items[i].status, "finished")) pick[n++] = &F->items[i];
			}
			r = Rect(rx, ry, rw, WP(66) + (n ? n * WP(52) : WP(80)));
			Draw_Panel(r, pass ? "RECENT RESULTS" : "SCHEDULED", NULL);
			if (!n) {
				qwl_text_t t = TLabel(WP(8), COL_FG_DIM);
				t.track = 0.3f;
				UI_TextBox(Rect(r.x, r.y + WP(76), r.w, 0), t, HA_CENTER, VA_TOP, pass ? "NO RESULTS YET" : "NOTHING SCHEDULED");
				UI_TextBox(Rect(r.x, r.y + WP(96), r.w, 0), TBody(WP(10.5f), COL_FG_FAINT), HA_CENTER, VA_TOP, pass ? "Finished matches land here." : "Kickoffs appear once two clans agree on one.");
			}
			for (k = 0; k < n; k++) {
				const qwl_tfix_t *f = pick[k];
				qwl_rect_t row = Rect(r.x + WP(12), r.y + WP(60) + k * WP(52), r.w - WP(24), WP(48));
				qbool fin = !strcmp(f->status, "finished");
				float cy = row.y + row.h / 2;
				if (k) UI_Fill(Rect(row.x, row.y, row.w, 1), COL_RULE_FAINT);
				Draw_TSide(row.x, cy - WP(10), row.w - WP(40), &f->t1, false, fin && f->winner == f->t1.id, WP(11));
				Draw_TSide(row.x, cy + WP(10), row.w - WP(40), &f->t2, false, fin && f->winner == f->t2.id, WP(11));
				if (fin) {
					UI_TextBox(Rect(row.x, cy - WP(18), row.w - WP(4), WP(16)), TS(F_DISPLAY, WP(13), 0, f->winner == f->t1.id ? COL_WIN : COL_FG_DIM), HA_RIGHT, VA_MIDDLE, va("%d", f->t1_maps));
					UI_TextBox(Rect(row.x, cy + WP(2), row.w - WP(4), WP(16)), TS(F_DISPLAY, WP(13), 0, f->winner == f->t2.id ? COL_WIN : COL_FG_DIM), HA_RIGHT, VA_MIDDLE, va("%d", f->t2_maps));
				}
				else UI_TextBox(Rect(row.x, row.y, row.w - WP(4), row.h), TLabel(WP(7.5f), !strcmp(f->status, "live") ? COL_WIN : COL_FG_DIM), HA_RIGHT, VA_MIDDLE,
				                !strcmp(f->status, "live") ? "LIVE" : f->deadline > 0 ? FmtDate(f->deadline, "%b %d") : "TBD");
			}
			PopAlpha(old);
			ry += r.h + WP(18);
		}
	}
	return max(ly, ry);
}

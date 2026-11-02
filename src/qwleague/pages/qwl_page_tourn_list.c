/*
QWLeague screen — TOURNAMENTS: the circuit — the spotlight, then every tournament as an art
card, upcoming & live or completed, by region (qwl_page_tourn.h).
*/

#include "qwl_page_tourn.h"

// An event as a poster: its key art lit in its hue, its numeral huge and faint,
// the lockup at the foot; it lifts and brightens under the pointer.
static void Draw_TourCard(qwl_rect_t r, const qwl_tourn_t *T, int slot, float e)
{
	int id = HIT_TO_CARD0 + slot;
	float k = UI_HoverK(id), old = PushAlpha(e);
	color_t hue = TourHue(T->slug, 255);
	char l1[64], l2[64], num[8];
	r = ROffset(r, 0, WP(16) * (1 - e));
	UI_GrowBegin(id, r);   // under the pointer all of it grows a little
	strlcpy(tour_card_slug[slot], T->slug, sizeof(tour_card_slug[0]));
	TourLockup(T->name, l1, l2, num, sizeof(l1));
	UI_PicTint(Rect(r.x - r.w * 0.3f, r.y - r.h * 0.2f, r.w * 1.6f, r.h * 1.4f), "glow-white", hue, 0.05f + 0.14f * k);
	UI_NineSlice(r, WP(14), "rr-bg", 1.0f);
	UI_PicTint(r, "tourn/poster-mono", hue, 0.75f + 0.25f * k);
	UI_PicTint(r, "tourn/poster-mono", COL_WHITE, 0.06f);
	if (num[0]) UI_TextBox(Rect(r.x, r.y + WP(20), r.w, 0), THead(r.w * 0.62f, TourHue(T->slug, 26)), HA_CENTER, VA_TOP, num);
	UI_NineSlice(r, WP(14), "rim-strong", 1.0f - k);
	UI_NineSliceTint(r, WP(14), "rim-white", hue, 0.8f * k);
	UI_Region(id, r);
	Draw_TourStatus(r.x + WP(16), r.y + WP(16), WP(20), T->status);
	{
		float x = r.x + WP(20), y = r.y + r.h - WP(150);
		qwl_text_t a = TLabel(WP(8.5f), COL_FG_2), b = THead(WP(26), COL_WHITE), m = TLabel(WP(8), hue), d = TBody(WP(11), COL_FG_DIM);
		a.track = 0.4f; m.track = 0.3f;
		if (l1[0]) UI_TextFit(x, y, a, r.w - WP(40), l1);
		UI_TextFit(x, y + WP(18), b, r.w - WP(40), l2);
		UI_TextAt(x, y + WP(58), m, va("%s  -  %s", UI_Upper(T->mode), TourRegionName(T->region)));
		UI_TextAt(x, y + WP(78), d, va("%s - %s", FmtDate(T->starts_at, "%b %d"), FmtDate(T->ends_at, "%b %d, %Y")));
		UI_Fill(Rect(x, y + WP(102), r.w - WP(40), 1), COL_RULE);
		UI_TextAt(x, y + WP(116), TLabel(WP(8), COL_FG_2), va("%d TEAMS   -   %d DIV   -   BO%d", T->team_count, T->division_count, max(1, T->bestof_group)));
		UI_PicTint(Rect(r.x + r.w - WP(34) + WP(6) * k, y + WP(112), WP(14), WP(14)), "icon-chevron", k > 0.5f ? hue : COL_FG_DIM, 1.0f);
	}
	PopAlpha(old);
	UI_GrowEnd();
}

// The match to watch: the featured event's live fixture, else its next one —
// two banners facing off over the score (or VS).
static float Draw_TourSpotlight(float x0, float y, float w, const qwl_tourn_t *T, float e)
{
	static qwl_tfixes_t F;
	const qwl_tfix_t *f = NULL;
	int i;
	QWL_API_TFixtures(T->slug, &F);
	for (i = 0; i < F.count && !f; i++) if (!strcmp(F.items[i].status, "live")) f = &F.items[i];
	for (i = 0; i < F.count && !f; i++) if (!strcmp(F.items[i].status, "pending") && F.items[i].t1.name[0] && F.items[i].t2.name[0]) f = &F.items[i];
	if (!f) return y;
	{
		float h = WP(220), old = PushAlpha(e), cx = x0 + w / 2, cy = y + WP(112), slide = WP(60) * (1 - e);
		qbool live = !strcmp(f->status, "live");
		qwl_text_t k = TLabel(WP(9), live ? COL_WIN : TourHue(T->slug, 255)), nm = THead(WP(28), COL_WHITE), sub = TLabel(WP(8), COL_FG_DIM);
		k.track = 0.5f; sub.track = 0.3f;
		// the band: dark across the whole screen, each side lit in its clan's colour
		UI_Fill(Rect(-qwl_ui.ox, y, CW, h), QWL_RGB(QWL_HEX_SCRIM, 200));
		UI_PicTint(Rect(-qwl_ui.ox - CW * 0.1f, y - h * 0.5f, CW * 0.55f, h * 2), "glow-white", QwBright(f->t1.topcolor, 255), 0.14f);
		UI_PicTint(Rect(CW * 0.55f - qwl_ui.ox, y - h * 0.5f, CW * 0.55f, h * 2), "glow-white", QwBright(f->t2.topcolor, 255), 0.14f);
		UI_Fill(Rect(-qwl_ui.ox, y, CW, 1), COL_RULE);
		UI_Fill(Rect(-qwl_ui.ox, y + h - 1, CW, 1), COL_RULE);
		if (live) UI_Circle(cx - UI_TextWidth(k, "LIVE NOW") / 2 - WP(12), y + WP(30), WP(4), UI_LivePulse());
		UI_TextBox(Rect(x0, y + WP(24), w, 0), k, HA_CENTER, VA_TOP, live ? "LIVE NOW" : "MATCH SPOTLIGHT");
		// the sides slide in from their edges
		Draw_Banner(Rect(cx - WP(250) - slide, cy - WP(54), WP(96), WP(108)), f->t1.name, f->t1.team, f->t1.topcolor, f->t1.bottomcolor, 0.22f);
		UI_TextBox(Rect(x0, cy - UI_CapHeight(nm) / 2, cx - WP(272) - x0 - slide, 0), nm, HA_RIGHT, VA_TOP, UI_Upper(f->t1.name));
		Draw_Banner(Rect(cx + WP(154) + slide, cy - WP(54), WP(96), WP(108)), f->t2.name, f->t2.team, f->t2.topcolor, f->t2.bottomcolor, 0.22f);
		UI_TextAt(cx + WP(272) + slide, cy - UI_CapHeight(nm) / 2, nm, UI_Upper(f->t2.name));
		if (live) {
			qwl_text_t sc = TS(F_DISPLAY, WP(52), 0.02f, COL_WHITE);
			UI_TextBox(Rect(cx - WP(110), cy - WP(34), WP(86), WP(68)), sc, HA_RIGHT, VA_MIDDLE, va("%d", f->t1_maps));
			UI_TextBox(Rect(cx - WP(24), cy - WP(34), WP(48), WP(68)), TS(F_DISPLAY, WP(30), 0, COL_FG_DIM), HA_CENTER, VA_MIDDLE, ":");
			UI_TextBox(Rect(cx + WP(24), cy - WP(34), WP(86), WP(68)), sc, HA_LEFT, VA_MIDDLE, va("%d", f->t2_maps));
		}
		else {
			float vs = EaseOutQuint(Clamp01((float)(UI_Now() - tour_t0 - 0.6) / 0.5f));
			UI_PicTint(Rect(cx - WP(90), cy - WP(50), WP(180), WP(100)), "glow-white", TourHue(T->slug, 255), 0.2f * vs);
			UI_TextBox(Rect(cx - WP(80), cy - WP(34) - WP(12) * (1 - vs), WP(160), WP(68)), THead(WP(40), QWL_RGB(HEX_WHITE, (int)(255 * vs))), HA_CENTER, VA_MIDDLE, "VS");
		}
		UI_TextBox(Rect(x0, y + h - WP(34), w, 0), sub, HA_CENTER, VA_TOP,
		           va("ROUND %d%s", f->round, f->deadline > 0 && !live ? va("   -   PLAY BY %s", FmtDate(f->deadline, "%b %d")) : ""));
		PopAlpha(old);
		return y + h;
	}
}

float Draw_TourList(float x0, float y, float w, float dt)
{
	static qwl_tourns_t L;
	const qwl_tourn_t *feat = NULL;
	int i, n = 0;
	QWL_API_Tournaments(&L);
	for (i = 0; i < L.count && !feat; i++) if (!strcmp(L.items[i].status, "active")) feat = &L.items[i];
	for (i = 0; i < L.count && !feat; i++) if (!strcmp(L.items[i].status, "signup")) feat = &L.items[i];
	if (L.state != QWL_LADDER_READY && !L.count) {
		qwl_text_t t = TLabel(WP(11), L.state == QWL_LADDER_FAILED ? COL_LOSS : COL_FG_DIM);
		t.track = 0.3f;
		UI_TextBox(Rect(x0, y + WP(120), w, 0), t, HA_CENTER, VA_TOP, L.state == QWL_LADDER_FAILED ? va("TOURNAMENTS UNAVAILABLE  -  %s", L.error) : "LOADING TOURNAMENTS...");
		return y + WP(200);
	}
	if (feat) {
		strlcpy(tour_card_slug[QWL_TOURN_MAX - 1], feat->slug, sizeof(tour_card_slug[0]));
		y = Draw_TourHero(x0, y, w, feat, HIT_TO_STAGE, TourHeadIn(0, 0, 0.8f), true);
		y = Draw_TourSpotlight(x0, y, w, feat, TourHeadIn(3, 0, 0.8f)) + WP(48);
	}

	// all events: which on the left, regions on the right
	{
		static const char *const labs[2] = { "UPCOMING & LIVE", "COMPLETED" };
		qwl_text_t kk = TLabel(WP(9), COL_ACCENT);
		float old;
		kk.track = 0.5f;
		UI_TextAt(x0, y - WP(22), kk, "THE CIRCUIT");
		old = PushAlpha(TourHeadIn(3, 0, 0.6f));
		UI_TextAt(x0, y + WP(6), THead(WP(17), COL_WHITE), labs[tour_list_tab]);   // which (the sub-bar picks it)
		UI_Fill(Rect(x0, y + WP(37), w, 1), COL_RULE);
		{
			qwl_text_t ct = TLabel(WP(8.5f), COL_FG_DIM);
			float rx = x0 + w;
			ct.track = 0.15f;
			for (i = 4; i >= 0; i--) {
				const char *lab = i ? UI_Upper(tour_regions[i]) : "ALL";
				float bw = UI_TextWidth(ct, lab) + WP(24);
				qbool sel = i == tour_region, hot = UI_Hover() == HIT_TO_REGION0 + i;
				qwl_rect_t b;
				rx -= bw;
				b = Rect(rx, y, bw, WP(28));
				ct.color = sel ? COL_ACCENT_HOT : hot ? COL_WHITE : COL_FG_DIM;
				UI_NineSlice(b, WP(14), sel ? "rr-accent-dim" : "rr-surface", sel ? 1.0f : 0.7f);
				UI_NineSlice(b, WP(14), sel ? "rim-accent" : "rim-strong", 0.9f);
				UI_TextBox(b, ct, HA_CENTER, VA_MIDDLE, lab);
				UI_Region(HIT_TO_REGION0 + i, b);
				rx -= WP(6);
			}
		}
		PopAlpha(old);
		y += WP(60);
	}
	{
		float gap = WP(18), cw = (w - 3 * gap) / 4, ch = cw * 760.0f / 600.0f;
		for (i = 0; i < L.count && n < QWL_TOURN_MAX - 1; i++) {
			const qwl_tourn_t *T = &L.items[i];
			qbool done = !strcmp(T->status, "completed");
			if (done != (tour_list_tab == 1)) continue;
			if (tour_region && strcmp(T->region, tour_regions[tour_region])) continue;
			Draw_TourCard(Rect(x0 + (n % 4) * (cw + gap), y + (n / 4) * (ch + gap), cw, ch), T, n, TourIn(4 + min(n, 8), 0.07f, 0.7f));
			n++;
		}
		if (!n) {
			UI_TextBox(Rect(x0, y + WP(40), w, 0), THead(WP(18), COL_FG_2), HA_CENTER, VA_TOP, tour_list_tab ? "NO COMPLETED TOURNAMENTS" : "NOTHING UPCOMING");
			UI_TextBox(Rect(x0, y + WP(70), w, 0), TBody(WP(12), COL_FG_DIM), HA_CENTER, VA_TOP, tour_region ? "Nothing in this region yet." : "New tournaments open for signup here.");
			y += WP(120);
		}
		else y += ((n + 3) / 4) * (ch + gap);
	}
	return y;
}

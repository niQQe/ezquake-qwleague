/*
QWLeague screen — PROFILE: MASTERY (qwl_page_profile.h).
*/

#include "qwl_page_profile.h"

#define MS_BAR_H      WP(7)    // a card's climb: the bar's height...
#define MS_BAR_BODY   0.45f    // ...its fill's body this strong, brightening to its colour at the tip...
#define MS_TIP_BREATH 1.9f     // ...the tip breathing this fast (radians a second; each card its own phase)...
#define MS_TIP_GLOW_W WP(40)   // ...its light this wide...
#define MS_TIP_CORE   WP(5)    // ...its white core this big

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
	UI_Box(r, COL_ROW);   // flat, as every card: no rim, no line along its top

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
		float bx = r.x + WP(16), bw = r.w - WP(32), by = r.y + WP(118), grow = EaseOutQuint(TabIn(2 + idx, 0.05f, 1.1f)), rad = MS_BAR_H / 2;
		qwl_text_t tl = TLabel(WP(9.5f), id), pt = THead(WP(13), id);
		tl.track = 0.15f;
		UI_TextAt(bx, by - WP(17), tl, maxed ? "MASTERED" : va("TO %s", names[A->fams[f].tiers[goal].rarity]));
		UI_TextBox(Rect(bx, by - WP(18), bw, 0), pt, HA_RIGHT, VA_TOP, va("%d%%", (int)(pct * 100 + 0.5f)));
		UI_NineSlice(Rect(bx, by, bw, MS_BAR_H), rad, "rr-bg", 1.0f);
		if (pct * grow > 0.005f) {
			// the fill: its body deeper, brightening to its colour at the tip; the tip (not mastered)
			// alive: a light in its colour round a white core, breathing slowly, each card in its own time
			qwl_rect_t fill = Rect(bx, by, max(MS_BAR_H, bw * pct * grow), MS_BAR_H);
			float tx = fill.x + fill.w - rad, cy = fill.y + fill.h / 2, b = 0.5f + 0.5f * (float)sin(UI_Now() * MS_TIP_BREATH + idx * 2.3);
			UI_PicTint(Rect(fill.x - WP(6), fill.y - WP(8), fill.w + WP(12), WP(23)), "glow-line", id, 0.3f);
			UI_NineSliceTint(fill, rad, "rr-white", id, MS_BAR_BODY);
			UI_PicRoundedTintAt(fill, fill, "ramp-x", id, rad, 1.0f);
			if (!maxed) {
				UI_PicTint(RCentered(Rect(tx, cy, 0, 0), MS_TIP_GLOW_W, MS_TIP_GLOW_W * 0.6f), "glow-white", id, 0.35f + 0.35f * b);
				UI_NineSliceTint(RCentered(Rect(tx, cy, 0, 0), MS_TIP_CORE, MS_TIP_CORE), MS_TIP_CORE / 2, "rr-white", COL_WHITE, 0.55f + 0.45f * b);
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

float ProfMastery_Draw(float x0, float y0, float w, const char *who)
{
	static qwl_achs_t snap;   // kept between frames: refreshed only when it changes
	qwl_achs_t *A = &snap;
	const int cols = 4;   // four across: the page is wide (career, four; arsenal, two rows of four)
	float y = y0, cw = (w - (cols - 1) * WP(14)) / cols, ch = WP(218);
	int g, i, k, earned = 0, total = 0;
	QWL_API_Achievements(who, A);
	if (A->state != QWL_LADDER_READY) {
		Draw_Fetch(Rect(x0, y, w, FETCH_PANEL_H), A->state, "MASTERY", A->error);
		return y + FETCH_PANEL_H;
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
			if (weapon != (g == 1) || A->fams[i].tier_count <= 0) continue;   // (no tiers: nothing to climb, nothing to index)
			Draw_MasteryCard(Rect(x0 + (n % cols) * (cw + WP(14)), y + (n / cols) * (ch + WP(14)), cw, ch), A, i, n + g * 4);
			n++;
		}
		y += ((n + cols - 1) / cols) * (ch + WP(14)) + WP(22);
	}
	return y;
}

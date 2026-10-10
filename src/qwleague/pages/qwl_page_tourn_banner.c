/*
QWLeague screen — TOURNAMENTS: the banner — the band of key art lit in the event's hue, the
name's lockup, the hero the list and a tournament open on (qwl_page_tourn.h).
*/

#include "qwl_page_tourn.h"

// The banner: art (the marine breaks out above the frame), and over its
// darkened left the tournament: kind and status, its name, four figures.

// Embers drifting up through a rect (the stage's life).
void Draw_StageEmbers(qwl_rect_t r, int n, float a)
{
	int i;
	for (i = 0; i < n; i++) {
		float u = (float)fmod(curtime * (0.05 + 0.04 * Hash01(i * 7)) + Hash01(i * 13), 1.0);
		float x = r.x + r.w * (0.25f + 0.5f * Hash01(i * 31)) + (float)sin(curtime * 0.7 + i) * 14, y = r.y + r.h * (1 - u);
		UI_Circle(x, y, 1.2f + 1.4f * Hash01(i * 5), QWL_RGB(QWL_HEX_EMBER, (int)(220 * a * sin(u * M_PI))));
	}
}

// The stage: the key art, the event's lockup in the middle (status, name, what
// it is), a countdown, the calls to act. Pressing anywhere opens it.
// The key art in a full-bleed band, lit in the event's hue: pushed in as it
// arrives, drifting against the pointer (parallax), melting into the page.
void Draw_TourBand(float top, float h, const char *slug, float e, const char *pic)
{
	float px = (qwl_ui.mx >= 0 ? qwl_ui.mx / CW - 0.5f : 0) * -WP(26), py = (qwl_ui.my >= 0 ? qwl_ui.my / CH - 0.5f : 0) * -WP(10);
	// the colour key art when it's baked (tools/art), else the greyscale one lit
	// in the event's hue; covering the band at its own aspect, never stretched
	qbool color = UI_PicExists("tourn/stage-color");
	float aw = 1920, ah = color ? 860 : 760;
	float push = 1 + 0.07f * (1 - e), sc = max(CW / aw, h / ah) * 1.06f * push, bw = aw * sc, bh = ah * sc;
	qwl_rect_t art = Rect(CW / 2 - bw / 2 + px - qwl_ui.ox, top + h / 2 - bh / 2 + py, bw, bh);
	color_t hue = TourHue(slug, 255);
	if (color) UI_Pic(art, "tourn/stage-color", e);
	else {
		UI_PicTint(art, pic, hue, 0.9f * e);
		UI_PicTint(art, pic, COL_WHITE, 0.10f * e);                               // a little of the art's own light
	}
	UI_PicTint(Rect(CW * 0.15f - qwl_ui.ox, top - h * 0.3f, CW * 0.7f, h * 1.2f), "glow-white", hue, 0.10f * e);
}

// The event's name as a lockup: the first words tracked small, the last two
// huge — stamped in (from a little larger, a flash as it lands), a giant
// faint numeral behind.
float Draw_TourLockup(float x, float y, float w, const char *name, qbool center, float t, float big, const char *slug)
{
	char l1[64], l2[64], num[8];
	float stamp = EaseOutQuint(Clamp01((t - 0.25f) / 0.45f)), kick = Clamp01((t - 0.15f) / 0.4f);
	qwl_text_t a = TLabel(big * 0.3f, COL_FG_2), b = THead(big, COL_WHITE);   // fixed size: a new size rasterises a whole atlas
	qwl_halign_t ha = center ? HA_CENTER : HA_LEFT;
	color_t hue = TourHue(slug, 255);
	float cap;
	TourLockup(name, l1, l2, num, sizeof(l1));
	a.track = 0.55f;
	if (num[0]) {
		qwl_text_t nt = THead(big * 3.2f, TourHue(slug, (int)(18 * stamp)));
		UI_TextBox(Rect(center ? x : x - big * 0.2f, y - big * 0.9f, w, 0), nt, center ? HA_CENTER : HA_LEFT, VA_TOP, num);
	}
	if (l1[0]) {
		float o = PushAlpha(kick);
		UI_TextBox(Rect(x, y, w, 0), a, ha, VA_TOP, l1);
		PopAlpha(o);
		y += UI_CapHeight(a) + big * 0.32f;
	}
	{
		float o = PushAlpha(stamp), flash = stamp > 0 && stamp < 1 ? (1 - stamp) : 0;
		cap = UI_CapHeight(THead(big, 0));
		UI_PicTint(Rect(center ? x + w / 2 - big * 6 : x - big, y - big * 0.8f, big * (center ? 12 : 9), cap + big * 1.6f), "glow-white", hue, 0.10f + 0.35f * flash);
		UI_TextBox(Rect(x, y - WP(14) * (1 - stamp), w, 0), b, ha, VA_TOP, l2);   // it settles down into place
		PopAlpha(o);
	}
	return y + cap;
}

float Draw_TourHero(float x0, float y, float w, const qwl_tourn_t *T, int id, float e, qbool big)
{
	float h = WP(560), top = y - WP(26), cx = x0 + w / 2, ly, t = (float)min(UI_Now() - tour_t0, (double)PageClock() + 1);
	qbool live = !strcmp(T->status, "active"), signup = !strcmp(T->status, "signup");
	color_t hue = TourHue(T->slug, 255);
	float old = PushAlpha(e);
	Draw_TourBand(top, h, T->slug, e, "tourn/stage-mono");
	UI_PicTint(Rect(cx - WP(110), top + h * 0.42f, WP(220), h * 0.5f), "relic-beam", hue, 0.35f + 0.15f * (float)sin(curtime * 1.6));
	Draw_StageEmbers(Rect(0, top, CW, h), 34, e);
	if (id) UI_Region(id, Rect(x0, top + WP(30), w, h - WP(60)));

	ly = top + WP(70);
	{
		qwl_text_t k = TLabel(WP(10), hue), sub = TLabel(WP(10), COL_FG_2);
		float sw;
		k.track = 0.6f; sub.track = 0.35f;
		UI_TextBox(Rect(x0, ly, w, 0), k, HA_CENTER, VA_TOP, live ? "LIVE NOW  -  QWLEAGUE PRESENTS" : signup ? "SIGNUP OPEN  -  QWLEAGUE PRESENTS" : "QWLEAGUE PRESENTS");
		ly += WP(40);
		ly = Draw_TourLockup(x0, ly, w, T->name, true, (float)min(UI_Now() - tour_t0, (double)PageClock() + 1), WP(84), T->slug) + WP(28);
		UI_TextBox(Rect(x0, ly, w, 0), sub, HA_CENTER, VA_TOP,
		           va("%s   -   %s   -   %d TEAMS   -   BO%d / BO%d", UI_Upper(T->mode), TourRegionName(T->region), T->team_count, max(1, T->bestof_group), max(1, T->bestof_playoff)));
		ly += WP(30);
		sw = UI_TextWidth(TLabel(WP(9), 0), live ? "IN PROGRESS" : signup ? "SIGNUP OPEN" : "COMPLETED") + WP(22) * 1.6f;
		Draw_TourStatus(cx - sw / 2, ly, WP(22), T->status);
		ly += WP(44);
	}
	if (live || signup) {
		double when = live ? T->ends_at : (T->signup_closes_at > 0 ? T->signup_closes_at : T->starts_at);
		qwl_text_t k = TLabel(WP(8), COL_FG_DIM);
		float ce = EaseOutQuint(Clamp01((t - 0.5f) / 0.6f)), o = PushAlpha(ce);
		k.track = 0.45f;
		UI_TextBox(Rect(x0, ly, w, 0), k, HA_CENTER, VA_TOP, live ? "TOURNAMENT ENDS IN" : T->signup_closes_at > 0 ? "SIGNUP CLOSES IN" : "STARTS IN");
		Draw_CountTiles(QWL_COUNT_STAGE, cx, ly + WP(18) + WP(12) * (1 - ce), when, WP(82), WP(86));
		PopAlpha(o);
		ly += WP(18) + WP(86) + WP(28);
	}
	if (big && id) {
		float be = EaseOutQuint(Clamp01((t - 0.65f) / 0.6f)), o = PushAlpha(be);
		UI_Button(HIT_TO_FEAT, Rect(cx - WP(210), ly + WP(10) * (1 - be), WP(204), WP(46)), BTN_PRIMARY, "VIEW TOURNAMENT", 0);
		UI_Button(HIT_TO_FEATSTAND, Rect(cx + WP(6), ly + WP(10) * (1 - be), WP(204), WP(46)), BTN_MUTED, "STANDINGS", 0);
		PopAlpha(o);
	}
	PopAlpha(old);
	return top + h;
}

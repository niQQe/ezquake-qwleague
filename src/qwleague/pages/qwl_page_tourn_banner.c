/*
QWLeague screen — TOURNAMENTS: the banner — the band of key art lit in the event's hue, the
name's lockup, the hero the list and a tournament open on (qwl_page_tourn.h).
*/

#include "qwl_page_tourn.h"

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


// The stage: the key art (the band, a beam and embers rising through it), the
// event's lockup in the middle (status, name, what it is), a countdown, the
// calls to act (big). Pressing anywhere opens it (id; 0: not pressable).
float Draw_TourHero(float x0, float y, float w, const qwl_tourn_t *T, int id, float e, qbool big)
{
	float h = WP(560), top = y - WP(26), cx = x0 + w / 2, ly, t = (float)min(UI_Now() - tour_t0, (double)PageClock() + 1);
	qbool live = !strcmp(T->status, "active"), signup = !strcmp(T->status, "signup");
	color_t hue = TourHue(T->slug, 255);
	float old = PushAlpha(e);
	Draw_TourBand(top, h, T->slug, e, "tourn/stage-mono");
	UI_PicTint(Rect(cx - WP(110), top + h * 0.42f, WP(220), h * 0.5f), "relic-beam", hue, 0.35f + 0.15f * (float)sin(UI_AnimTime() * 1.6));
	Draw_Embers(Rect(0, top, CW, h), 34, e);
	if (id) UI_Region(id, Rect(x0, top + WP(30), w, h - WP(60)));

	ly = top + WP(70);
	{
		qwl_text_t k = TLabel(WP(10), hue), sub = TLabel(WP(10), COL_FG_2);
		qwl_lockup_t L = { 0 };
		float sw;
		k.track = 0.6f; sub.track = 0.35f;
		UI_TextBox(Rect(x0, ly, w, 0), k, HA_CENTER, VA_TOP, live ? "LIVE NOW  -  QWLEAGUE PRESENTS" : signup ? "SIGNUP OPEN  -  QWLEAGUE PRESENTS" : "QWLEAGUE PRESENTS");
		ly += WP(40);
		L.x = x0; L.y = ly; L.w = w; L.name = T->name; L.slug = T->slug; L.center = true; L.big = WP(84);
		L.t = (float)min(UI_Now() - tour_t0, (double)PageClock() + 1);
		ly = Draw_TourLockup(&L) + WP(28);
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

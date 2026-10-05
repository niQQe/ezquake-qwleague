/*
QWLeague screen — HOME: the promo carousel, featured, shop row, upcoming.
*/

#include "qwl_menu.h"

enum {
	HIT_PROMO0 = QWL_HITS_HOME, HIT_PROMO5 = HIT_PROMO0 + 5,
	HIT_CTA_SHOP, HIT_CTA_PLAY, HIT_SHOP_ALL,
	HIT_SHOPTILE0, HIT_SHOPTILE3 = HIT_SHOPTILE0 + 3,
	HIT_UPC_ALL, HIT_UPC_T0, HIT_UPC_T1, HIT_UPC_M0, HIT_UPC_M6 = HIT_UPC_M0 + 6
};

// Backgrounds are land-hero-<index> (tools/qwl_assets.py: one abstract
// background per slide's purpose).
const qwl_promo_t promos[] = {
	{ "SEASON 1  -  PREMIUM", "BLOOD MOON RISING",
	  "Six premium living covers, rebuilt frame by frame. On sale only while Season 1 lasts - ownership is forever.",
	  "24,000", "anim-cover-s1-59", FEAT_ANIM, 230, 311, "VIEW IN SHOP", CTA_SHOP, NULL },
	{ "NEW IN THE SHOP", "COME ALIVE",
	  "Animated covers that play behind your name on the ladder, in match rooms and on your profile.",
	  "9,000", "anim-cover-s1-39-hero", FEAT_ANIM, 230, 311, "VIEW IN SHOP", CTA_SHOP, NULL },
	{ "SIGNATURE FRAMES", "BLACK HOLE",
	  "Signature frames move a lot or stage an event every loop. Wear one around your avatar and every lobby knows it.",
	  "12,000", "anim-frame-blackhole", FEAT_ANIM, 300, 300, "VIEW IN SHOP", CTA_SHOP, NULL },
	{ "COLLECTION", "PICK YOUR FACE",
	  "One hundred and fourteen hand-made portraits. Every one of them is yours to buy, keep and wear.",
	  "2,000", "land-feature-avatars", FEAT_PIC, 316, 237, "VIEW IN SHOP", CTA_SHOP, NULL },
	{ "RANKED  -  SEASON 1", "THE CLIMB IS ON",
	  "Best of three, every mode, every region. Points, tiers and a rank that follows you everywhere - Bronze to Eternal.",
	  NULL, NULL, FEAT_LADDER, 360, 330, "VIEW LADDER", CTA_LADDER, NULL },
	{ "TOURNAMENT", "QWL CUP #3",
	  "Sixteen teams, double elimination, one trophy. Sign-ups close the day before - bring your four.",
	  NULL, NULL, FEAT_TOURNEY, 360, 330, "VIEW TOURNAMENT", CTA_SITE, "/tournaments" },
};
#define QWL_PROMOS ((int)(sizeof(promos) / sizeof(promos[0])))
#define PROMO_SECS 8.0

static int    promo_sel = 0;
static double promo_t0 = 0;        // when the current slide came up
static float  pip_w[8];            // eased carousel-pip widths
static int    promo_prev = 0;

static void Promo_Select(int i)
{
	i = ((i % QWL_PROMOS) + QWL_PROMOS) % QWL_PROMOS;
	if (i == promo_sel) return;
	promo_prev = promo_sel;
	promo_sel = i;
	promo_t0 = curtime;
}


// Ladder slide: a live-looking top five with tier badges, your row pinned.
static void Draw_FeatureLadder(qwl_rect_t f, float alpha)
{
	qwl_me_t me = QWL_API_Me();
	qwl_rect_t in;
	int i, a = (int)(255 * alpha);
	UI_NineSlice(f, 14, "rr-surface-grad", 0.97f * alpha);
	in = RInset(f, 20);
	{
		qwl_text_t h = TLabel(9, QWL_RGB(QWL_HEX_FG_DIM, a));
		h.track = 0.3f;
		UI_TextBox(RCutTop(&in, 14, 14), h, HA_LEFT, VA_MIDDLE, "EUROPE  -  1ON1  -  TOP 5");
	}
	for (i = 0; i < 5; i++) {
		const qwl_mock_lrow_t *l = &qwl_mock_ladder[i];
		qwl_rect_t row = RCutTop(&in, 36, 4);
		int ti = TierByElo(l->pts);
		qwl_text_t rk = THead(16, QWL_RGB(i < 3 ? QWL_HEX_WARN : QWL_HEX_FG_DIM, a));
		qwl_text_t nm = TBody(13, QWL_RGB(QWL_HEX_FG, a)), pts = THead(14, QWL_RGB(QWL_HEX_FG, a));
		if (i == 0) UI_NineSlice(row, 8, "rr-accent-dim", 0.8f * alpha);
		UI_TextBox(Rect(row.x + 8, row.y, 26, row.h), rk, HA_CENTER, VA_MIDDLE, va("%d", l->rank));
		UI_Pic(Rect(row.x + 42, row.y + 6, 24, 24), va("tier-%s", tiers[ti].name), alpha);
		UI_TextBox(Rect(row.x + 76, row.y, 0, row.h), nm, HA_LEFT, VA_MIDDLE, l->name);
		UI_TextBox(Rect(row.x, row.y, row.w - 10, row.h), pts, HA_RIGHT, VA_MIDDLE, FmtThousands(l->pts));
	}
	// you, pinned under a hairline
	in.y += 4;
	UI_Fill(Rect(in.x, in.y, in.w, 1), QWL_RGB(QWL_HEX_BORDER, (int)(200 * alpha)));
	in.y += 10;
	{
		qwl_rect_t row = Rect(in.x, in.y, in.w, 40);
		int ti = TierFor(me.elo);
		qwl_text_t rk = THead(16, QWL_RGB(QWL_HEX_ACCENT, a)), nm = THead(14, QWL_RGB(0xffffff, a));
		UI_NineSlice(row, 8, "rr-surface-3", 0.9f * alpha);
		UI_NineSlice(row, 8, "rim-accent", 0.9f * alpha);
		UI_TextBox(Rect(row.x + 8, row.y, 26, row.h), rk, HA_CENTER, VA_MIDDLE, "12");
		UI_Pic(Rect(row.x + 42, row.y + 7, 26, 26), va("tier-%s", tiers[ti].name), alpha);
		UI_TextBox(Rect(row.x + 76, row.y, 0, row.h), nm, HA_LEFT, VA_MIDDLE, me.username);
		UI_TextBox(Rect(row.x, row.y, row.w - 10, row.h), THead(14, QWL_RGB(QWL_HEX_FG, a)), HA_RIGHT, VA_MIDDLE, FmtThousands(me.elo));
	}
}

// Tournament slide: the event card — banner, name, when, format, slots.
static void Draw_FeatureTourney(qwl_rect_t f, float alpha)
{
	int a = (int)(255 * alpha);
	qwl_rect_t in, banner;
	// mock event: Sunday 11 Oct 2026 19:00 CET
	const double starts = 1791738000.0;
	double left = starts - (double)time(NULL);
	UI_NineSlice(f, 14, "rr-surface-grad", 0.97f * alpha);
	banner = RInset(RCutTop(&f, 150 + 6, 0), 6);
	banner.h = 150 - 6;
	UI_Pic(banner, "land-feature-tournament", alpha);
	in = RInsetXY(f, 20, 12);
	{
		qwl_text_t t = THead(20, QWL_RGB(0xffffff, a)), k = TLabel(8, QWL_RGB(QWL_HEX_ACCENT, a));
		k.track = 0.3f;
		UI_TextAt(in.x, in.y + 4, k, "SIGN-UPS OPEN");
		UI_TextAt(in.x, in.y + 22, t, "QWL CUP #3");
	}
	{
		const char *rows[3][2] = { { "WHEN", "SUN 11 OCT  -  19:00 CET" }, { "FORMAT", "4ON4  -  DOUBLE ELIMINATION" }, { "PRIZE", "TROPHY  +  50,000 RUNES" } };
		int i;
		for (i = 0; i < 3; i++) {
			float y = in.y + 56 + i * 22;
			UI_TextAt(in.x, y, TLabel(8, QWL_RGB(QWL_HEX_FG_DIM, a)), rows[i][0]);
			UI_TextAt(in.x + 74, y - 1, TS(F_DISPLAY, 12, 0.05f, QWL_RGB(QWL_HEX_FG, a)), rows[i][1]);
		}
	}
	{
		// slots bar + countdown
		float y = in.y + 132, w = in.w;
		qwl_text_t l = TLabel(8, QWL_RGB(QWL_HEX_FG_DIM, a)), v = THead(12, QWL_RGB(QWL_HEX_FG, a));
		UI_TextAt(in.x, y, l, "TEAMS");
		UI_TextBox(Rect(in.x, y - 2, w, 0), v, HA_RIGHT, VA_TOP, "12 / 16");
		UI_NineSlice(Rect(in.x, y + 16, w, 6), 3, "rr-surface-3", alpha);
		UI_NineSlice(Rect(in.x, y + 16, w * 12 / 16.0f, 6), 3, "rr-accent", alpha);
		if (left > 0) {
			int d = (int)(left / 86400), h = (int)(fmod(left, 86400) / 3600), m = (int)(fmod(left, 3600) / 60);
			UI_TextAt(in.x, y + 38, TLabel(8, QWL_RGB(QWL_HEX_FG_DIM, a)), "STARTS IN");
			UI_TextBox(Rect(in.x, y + 35, w, 0), THead(14, QWL_RGB(QWL_HEX_WARN, a)), HA_RIGHT, VA_TOP, va("%dD  %02dH  %02dM", d, h, m));
		}
	}
}

// Feature art for the current slide, centred on (cx, cy), at most max_h tall.
static void Draw_PromoFeature(const qwl_promo_t *p, float cx, float cy, float max_h, float alpha)
{
	float k = min(1.0f, max_h / p->fh), fw = p->fw * k, fh = p->fh * k;
	qwl_rect_t f = Rect(cx - fw / 2, cy - fh / 2, fw, fh);
	if (p->kind == FEAT_LADDER) { Draw_FeatureLadder(Rect(cx - p->fw / 2, cy - p->fh / 2, p->fw, p->fh), alpha); return; }
	if (p->kind == FEAT_TOURNEY) {
		qwl_rect_t t = Rect(cx - p->fw / 2, cy - (p->fh + 40) / 2, p->fw, p->fh + 40);
		Draw_FeatureTourney(t, alpha);
		return;
	}
	UI_Pic(RCentered(f, fw * 2.4f, fw * 2.4f), "bloom-accent", 0.45f * alpha);
	if (p->kind == FEAT_ANIM && p->fw == p->fh) {
		// a frame is worn: show it around an avatar (the frame's inner 50%)
		qwl_rect_t av = RCentered(f, fw * 0.5f, fw * 0.5f);
		UI_Circle(av.x + av.w / 2, av.y + av.h / 2, av.w * 0.52f, QWL_RGB(0x0a0a0c, (int)(230 * alpha)));
		UI_Pic(av, "avatar-round", alpha);
		UI_Anim(f, p->feature, 0, true, alpha);
		return;
	}
	if (p->kind == FEAT_ANIM) UI_Anim(f, p->feature, 0, true, alpha);
	else UI_Pic(f, p->feature, alpha);
}

// Carousel motion, Apple-style: a time-based timeline with real easing curves
// (no exponential chase). The outgoing slide eases out to the left together;
// the incoming one arrives element by element, ~70 ms apart, decelerating in
// from the right. t = seconds since the slide changed.
#define TR_OUT      0.24f   // outgoing content (clears before the new copy arrives)
#define TR_BG       0.90f   // background cross-dissolve
#define TR_IN_START 0.24f   // first incoming element
#define TR_IN_STEP  0.07f   // stagger
#define TR_IN_DUR   0.62f


typedef struct { float t; qbool out; } qwl_motion_t;

// Element i's opacity and horizontal offset at this point of the timeline.
static void Motion(qwl_motion_t m, int i, float dist, float *a, float *dx)
{
	if (m.out) {
		float p = Clamp01(m.t / TR_OUT);
		*a = 1 - EaseOutQuint(p);          // opacity drops fast...
		*dx = -dist * 0.6f * EaseInCubic(p);   // ...while it starts to drift left
	}
	else {
		float e = EaseOutQuint(Clamp01((m.t - TR_IN_START - i * TR_IN_STEP) / TR_IN_DUR));
		*a = e;
		*dx = dist * (1 - e);
	}
}

// Hero copy; returns the y below it (layout ignores motion, so the buttons
// under it never move).
static float Draw_PromoCopy(const qwl_promo_t *p, float x, float y, float w, qwl_motion_t m)
{
	float a, dx, tw;
	qwl_text_t tag, head, body;

	Motion(m, 0, 26, &a, &dx);
	tag = TLabel(9, QWL_RGB(0xffffff, (int)(255 * a)));
	tag.track = 0.3f;
	tw = UI_TextWidth(tag, p->tag);
	UI_NineSlice(Rect(x + dx, y, tw + 18, 20), 6, "rr-accent", a);
	UI_TextBox(Rect(x + dx + 9, y, tw, 20), tag, HA_LEFT, VA_MIDDLE, p->tag);
	y += 36;

	Motion(m, 1, 26, &a, &dx);
	head = THead(44, QWL_RGB(QWL_HEX_FG, (int)(255 * a)));
	head.track = 0.01f;
	UI_TextAt(x + dx, y, head, p->headline);
	y += UI_CapHeight(head) + 18;

	Motion(m, 2, 26, &a, &dx);
	body = TBody(13, QWL_RGB(QWL_HEX_FG_2, (int)(220 * a)));
	y += UI_Paragraph(x + dx, y, body, w, 20, p->blurb) + 6;

	if (p->price) {
		qwl_text_t pr;
		Motion(m, 3, 26, &a, &dx);
		pr = THead(18, QWL_RGB(QWL_HEX_WARN, (int)(255 * a)));
		UI_Pic(Rect(x + dx, y - 2, 20, 20), "coin", a);
		UI_TextAt(x + dx + 27, y + 1, pr, p->price);
		UI_TextAt(x + dx + 27 + UI_TextWidth(pr, p->price) + 9, y + 6, TLabel(8, QWL_RGB(QWL_HEX_FG_2, (int)(220 * a))), "RUNES");
		y += 20;
	}
	return y;
}

// A section header: label left, optional action link right, hairline under.
static void Draw_SectionHead(qwl_rect_t r, const char *label, const char *action, int action_id)
{
	qwl_text_t t = THead(16, COL_WHITE);
	t.track = 0.06f;
	UI_TextBox(r, t, HA_LEFT, VA_MIDDLE, label);
	if (action) {
		qwl_text_t a = TLabel(9, UI_Hover() == action_id ? COL_ACCENT_HOT : COL_FG_2);
		float w = UI_TextWidth(a, action);
		a.track = 0.25f;
		w = UI_TextWidth(a, action);
		UI_TextBox(Rect(r.x + r.w - w - 16, r.y, w, r.h), a, HA_LEFT, VA_MIDDLE, action);
		UI_Pic(Rect(r.x + r.w - 11, r.y + r.h / 2 - 5.5f, 11, 11), "icon-chevron", UI_Hover() == action_id ? 1.0f : 0.7f);
		UI_Region(action_id, Rect(r.x + r.w - w - 24, r.y, w + 24, r.h));
	}
	UI_Pic(Rect(r.x, r.y + r.h + 8, r.w, 2), "line-fade", 0.55f);
}

// The featured panel: the shop carousel, art and copy inside one rounded box.
static void Draw_Featured(qwl_rect_t r, float dt)
{
	const qwl_promo_t *p = &promos[promo_sel];
	qwl_rect_t in = RInset(r, 40);
	float copy_w = min(400.0f, r.w * 0.42f), y;
	int i;

	if (promo_t0 == 0) promo_t0 = curtime;
	if (curtime - promo_t0 > PROMO_SECS && UI_Hover() < HIT_PROMO0) Promo_Select(promo_sel + 1);
	{
		float t = qwl_promo_time.value >= 0 ? qwl_promo_time.value : (float)(curtime - promo_t0), fcx = r.x + r.w * 0.74f, fcy = r.y + r.h * 0.5f;
		qwl_motion_t in_m, out_m;
		float k = EaseInOutCubic(Clamp01(t / TR_BG));
		in_m.t = out_m.t = t; in_m.out = false; out_m.out = true;

		// background: cross-dissolve on an ease-in-out curve
		if (k < 1.0f) UI_Pic(r, va("land-hero-%d", promo_prev), 1.0f);
		UI_Pic(r, va("land-hero-%d", promo_sel), k);

		// feature: the old one eases out left; the new one follows the copy in,
		// from further right, settling up from 96% scale
		if (t < TR_OUT && promo_prev != promo_sel) {
			float a, dx;
			Motion(out_m, 0, 50, &a, &dx);
			Draw_PromoFeature(&promos[promo_prev], fcx + dx, fcy, r.h * 0.82f, a);
		}
		{
			float e = EaseOutQuint(Clamp01((t - TR_IN_START - 0.06f) / (TR_IN_DUR + 0.25f)));
			Draw_PromoFeature(p, fcx + 56 * (1 - e), fcy, r.h * 0.82f * (0.96f + 0.04f * e), e);
		}

		UI_Pic(Rect(in.x, in.y, 220, 220 * 96.0f / 817.0f), "land-logo", 1.0f);
		if (t < TR_OUT && promo_prev != promo_sel) Draw_PromoCopy(&promos[promo_prev], in.x, in.y + 52, copy_w, out_m);
		y = Draw_PromoCopy(p, in.x, in.y + 52, copy_w, in_m) + 24;
	}
	{
		qwl_text_t lab = TLabel(15.84f, 0);   // UI_Button's label size for 44 tall
		float bw = max(172.0f, UI_TextWidth(lab, p->cta) * 1.25f + 40);
		UI_Button(HIT_CTA_SHOP, Rect(in.x, y, bw, 44), BTN_PRIMARY, p->cta, 0.2f);
		UI_Button(HIT_CTA_PLAY, Rect(in.x + bw + 12, y, 132, 44), BTN_MUTED, "PLAY NOW", 0);
	}

	// carousel pips, bottom right: the live one is a long accent bar that fills
	{
		float x = r.x + r.w - 40, cy = r.y + r.h - 28;
		for (i = QWL_PROMOS - 1; i >= 0; i--) {
			qbool sel = (i == promo_sel), hot = (UI_Hover() == HIT_PROMO0 + i);
			float w;
			pip_w[i] = UI_Ease(pip_w[i] ? pip_w[i] : 10, sel ? 34.0f : 10.0f, dt, 9.0f);
			w = pip_w[i];
			x -= w;
			UI_NineSlice(Rect(x, cy - 3, w, 6), 3, "rr-white", sel ? 0.25f : hot ? 0.7f : 0.35f);
			if (sel && w > 12) {
				float k = (float)min(1.0, (curtime - promo_t0) / PROMO_SECS);
				UI_NineSlice(Rect(x, cy - 3, max(6.0f, w * k), 6), 3, "rr-accent", 1.0f);
			}
			UI_Region(HIT_PROMO0 + i, Rect(x - 4, cy - 10, w + 8, 20));
			x -= 8;
		}
	}
}

// Each category has its own colour across the shop row (tint, strip, label,
// hover rim): gfx/qwl/shop-tint-<tint>, rim-<tint>, rr-<tint>.
typedef struct { const char *name, *kind, *art, *price, *tint; unsigned hex; } qwl_shop_tile_t;
static const qwl_shop_tile_t shop_tiles[] = {
	{ "BLOOD MOON RISING", "PREMIUM COVER",   "land-card-0", "24,000", "gold",   0xf5b21a },
	{ "RICTUS",            "LIVING COVER",    "land-card-1", "9,000",  "violet", 0xb06bff },
	{ "BLACK HOLE",        "SIGNATURE FRAME", "land-card-2", "12,000", "blue",   0x3b9dff },
	{ "RECRUIT PORTRAITS", "AVATARS",         "land-card-3", "2,000",  "teal",   0x58e5d4 },
};

static void Draw_ShopRow(qwl_rect_t r)
{
	qwl_rect_t head = RCutTop(&r, 22, 20);
	int i, n = (int)(sizeof(shop_tiles) / sizeof(shop_tiles[0]));
	Draw_SectionHead(head, "SHOP", "VIEW ALL", HIT_SHOP_ALL);
	for (i = 0; i < n; i++) {
		qwl_rect_t c = RCol(r, n, 16, i), art;
		qbool hot = (UI_Hover() == HIT_SHOPTILE0 + i);
		const qwl_shop_tile_t *st = &shop_tiles[i];
		qwl_text_t name = THead(13, COL_WHITE), kind = TLabel(8, QWL_RGB(st->hex, 255)), price = THead(13, COL_GOLD);
		qwl_rect_t tile;
		UI_Region(HIT_SHOPTILE0 + i, c);
		c = ROffset(c, 0, hot ? -3.0f : 0.0f);
		tile = c;
		UI_Panel(c, PANEL_RAISED);
		UI_Pic(c, va("shop-tint-%s", st->tint), hot ? 1.0f : 0.75f);       // category tint, rising from the bottom
		art = RCutTop(&c, c.w * 0.5625f, 0);
		UI_Pic(RInset(art, 4), st->art, hot ? 1.0f : 0.9f);
		UI_NineSlice(Rect(art.x + 14, art.y + art.h + 2, 28, 3), 1.5f, va("rr-%s", st->tint), 1.0f);   // category strip
		if (hot) UI_NineSlice(tile, 14, va("rim-%s", st->tint), 0.9f);
		c = RInsetXY(c, 14, 0);
		name.track = 0.04f;
		kind.track = 0.25f;
		UI_TextFit(c.x, c.y + 12, name, c.w, st->name);
		UI_TextAt(c.x, c.y + 31, kind, st->kind);
		UI_Pic(Rect(c.x + c.w - UI_TextWidth(price, shop_tiles[i].price) - 20, c.y + 25, 14, 14), "coin", 1.0f);
		UI_TextBox(Rect(c.x, c.y + 27, c.w, 0), price, HA_RIGHT, VA_TOP, shop_tiles[i].price);
	}
}

// ---------------------------------------------------------------------------
// UPCOMING (right column of HOME): tournaments, then scheduled matches.
// MOCK: these tables stand in for /api/tournaments and the schedule feed.
// Times are offsets from "now" so the column always looks current.

#define UP_CUP3 99999   // sentinel start: the fixed QWL Cup #3 date

typedef struct {
	const char *name, *format, *art;
	int start_min;            // minutes from now (negative = running)
	int teams, slots;
} qwl_up_tourney_t;

static const qwl_up_tourney_t up_tourneys[] = {
	{ "QWL CUP #3",          "4ON4  -  DOUBLE ELIM", "land-feature-tournament", UP_CUP3,              12, 16 },
	{ "DUEL MASTERS WEEKLY", "1ON1  -  SINGLE ELIM", "tile-1on1",               -35,                  32, 32 },
};

typedef struct {
	const char *a_tag, *a_name, *b_tag, *b_name;
	unsigned a_hex, b_hex;
	const char *mode;
	int start_min;            // minutes from now (negative = live)
	int a_score, b_score;     // shown when live
} qwl_up_match_t;

static const qwl_up_match_t up_matches[] = {
	{ "EW", "Ember Wolves", "NS", "Night Shift",  0xff5a3c, 0x5c8cff, "4ON4  -  CUP #2 FINAL", -14, 112, 98 },
	{ "IS", "Iron Saints",  "VR", "Void Runners", 0xc8cbd0, 0xa855f7, "2ON2",                 95,   0, 0 },
	{ "RS", "Red Static",   "QS", "Quad Squad",   0xee1133, 0x34d977, "4ON4  -  CLAN WAR",     260,  0, 0 },
	{ "GH", "Grave Hounds", "AX", "Axe Club",     0x58e5d4, 0xc1763d, "4ON4  -  CUP #3",       26 * 60 + 40, 0, 0 },
	{ "LB", "Lava Bros",    "FH", "Frag Harbour", 0xf5b400, 0x5c8cff, "2ON2",                 50 * 60 + 15, 0, 0 },
	{ "DM", "Deathmatch Co","RJ", "Rocket Jumpers",0xa855f7, 0xff3b1f, "4ON4  -  CUP #3",       74 * 60 + 30, 0, 0 },
};

// "LIVE", "IN 1H 35M", "TODAY 20:00", "TOMORROW 20:00", "SAT 11  -  19:00"
static const char *UpWhen(int start_min)
{
	static char buf[32];
	time_t now = time(NULL), t = now + (time_t)start_min * 60;
	struct tm lt, ln;
	if (start_min >= 6 * 60) t = (t + 900) / 1800 * 1800;   // mock schedules start on :00 / :30
	if (start_min == UP_CUP3) t = 1791738000;               // QWL Cup #3: Sun 11 Oct 19:00 CET, as on its slide
	lt = *localtime(&t); ln = *localtime(&now);
	static const char *wd[] = { "SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT" };
	if (start_min <= 0) return "LIVE";
	if (start_min < 6 * 60) {
		if (start_min >= 60) snprintf(buf, sizeof(buf), "IN %dH %02dM", start_min / 60, start_min % 60);
		else snprintf(buf, sizeof(buf), "IN %dM", start_min);
	}
	else if (lt.tm_yday == ln.tm_yday) snprintf(buf, sizeof(buf), "TODAY %02d:%02d", lt.tm_hour, lt.tm_min);
	else if (t - now < 48 * 3600 && (lt.tm_yday == ln.tm_yday + 1 || lt.tm_yday == 0)) snprintf(buf, sizeof(buf), "TOMORROW %02d:%02d", lt.tm_hour, lt.tm_min);
	else snprintf(buf, sizeof(buf), "%s %d  -  %02d:%02d", wd[lt.tm_wday], lt.tm_mday, lt.tm_hour, lt.tm_min);
	return buf;
}

// A clan badge: tinted disc, ring, tag letters.
static void Draw_TeamBadge(float cx, float cy, float r, const char *tag, unsigned hex)
{
	UI_Circle(cx, cy, r, QWL_RGB(0x16161c, 255));
	UI_Ring(cx, cy, r, 1.8f, QWL_RGB(hex, 230));
	UI_TextBox(Rect(cx - r, cy - r, 2 * r, 2 * r), THead(r * 0.82f, QWL_RGB(hex, 255)), HA_CENTER, VA_MIDDLE, tag);
}

static void Draw_LivePill(float x, float y)
{
	float pulse = 0.5f + 0.5f * (float)sin(curtime * 4.0);
	qwl_text_t t = TLabel(8, COL_WHITE);
	t.track = 0.25f;
	UI_NineSlice(Rect(x, y, 46, 16), 5, "rr-accent", 1.0f);
	UI_Circle(x + 9, y + 8, 2.6f, QWL_RGB(0xffffff, (int)(150 + 105 * pulse)));
	UI_TextBox(Rect(x + 16, y, 30, 16), t, HA_LEFT, VA_MIDDLE, "LIVE");
}

static void Draw_UpTourney(qwl_rect_t box, const qwl_up_tourney_t *t, int id)
{
	qbool hot = (UI_Hover() == id), live = t->start_min <= 0;
	qwl_rect_t c = RInset(box, 10), art = RCutLeft(&c, 92, 14);
	qwl_text_t name = THead(15, COL_WHITE), meta = TLabel(8, COL_FG_DIM);
	float k = t->slots ? (float)t->teams / t->slots : 0;

	UI_NineSlice(box, 12, hot ? "rr-surface-3" : "rr-surface-2-grad", hot ? 0.9f : 0.7f);
	if (hot) UI_NineSlice(box, 12, "rim-accent", 0.8f);
	UI_Pic(art, t->art, 1.0f);
	name.track = 0.03f;
	meta.track = 0.2f;
	UI_TextFit(c.x, c.y + 4, name, c.w - 62, t->name);
	UI_TextAt(c.x, c.y + 23, meta, t->format);
	if (live) {
		Draw_LivePill(c.x + c.w - 46, c.y);
		UI_TextAt(c.x, c.y + 40, TS(F_DISPLAY, 11, 0.05f, COL_ACCENT_HOT), va("ROUND OF 16  -  %d PLAYERS", t->teams));
	}
	else {
		qwl_text_t su = TLabel(8, hot ? COL_WHITE : COL_ACCENT);
		su.track = 0.25f;
		UI_NineSlice(Rect(c.x + c.w - 58, c.y, 58, 16), 5, hot ? "rr-accent" : "rr-accent-dim", 1.0f);
		UI_TextBox(Rect(c.x + c.w - 58, c.y, 58, 16), su, HA_CENTER, VA_MIDDLE, "SIGN UP");
		UI_TextAt(c.x, c.y + 38, TS(F_DISPLAY, 11, 0.05f, COL_GOLD), UpWhen(t->start_min));
		UI_TextBox(Rect(c.x, c.y + 38, c.w, 0), TLabel(8, COL_FG_2), HA_RIGHT, VA_TOP, va("%d / %d", t->teams, t->slots));
		UI_NineSlice(Rect(c.x, c.y + c.h - 4, c.w, 4), 2, "rr-surface-3", 1.0f);
		UI_NineSlice(Rect(c.x, c.y + c.h - 4, max(4.0f, c.w * k), 4), 2, "rr-accent", 1.0f);
	}
	UI_Region(id, box);
}

static void Draw_UpMatch(qwl_rect_t row, const qwl_up_match_t *m, int id)
{
	qbool hot = (UI_Hover() == id), live = m->start_min <= 0;
	qwl_text_t nm = TBody(12, COL_FG), when = TLabel(8, COL_FG_2), mode = TLabel(8, COL_FG_DIM);
	float cy, half = row.w / 2;

	if (live) {
		UI_NineSlice(RInsetXY(row, -10, 0), 10, "rr-accent-dim", 0.9f);
		UI_NineSlice(RInsetXY(row, -10, 0), 10, "rim-accent", 0.5f);
	}
	else if (hot) {
		UI_NineSlice(RInsetXY(row, -10, 0), 10, "rr-surface-3", 0.7f);
	}

	// top line: when / mode
	when.track = mode.track = 0.2f;
	if (live) Draw_LivePill(row.x, row.y + 7);
	else UI_TextBox(Rect(row.x, row.y + 7, 0, 16), when, HA_LEFT, VA_MIDDLE, UpWhen(m->start_min));
	UI_TextBox(Rect(row.x, row.y + 7, row.w, 16), mode, HA_RIGHT, VA_MIDDLE, m->mode);

	// teams: badge name  [score | VS]  name badge
	cy = row.y + row.h - 19;
	Draw_TeamBadge(row.x + 12, cy, 12, m->a_tag, m->a_hex);
	UI_TextFit(row.x + 30, cy - UI_CapHeight(nm) / 2, nm, half - 60, m->a_name);
	if (live) UI_TextBox(Rect(row.x + half - 32, cy - 8, 64, 16), THead(16, COL_WHITE), HA_CENTER, VA_MIDDLE, va("%d : %d", m->a_score, m->b_score));
	else UI_TextBox(Rect(row.x + half - 20, cy - 8, 40, 16), TLabel(9, COL_FG_DIM), HA_CENTER, VA_MIDDLE, "VS");
	UI_TextBox(Rect(row.x + half + 30, cy - 8, half - 60, 16), nm, HA_RIGHT, VA_MIDDLE, m->b_name);
	Draw_TeamBadge(row.x + row.w - 12, cy, 12, m->b_tag, m->b_hex);
	UI_Region(id, RInsetXY(row, -10, 0));
}

static void Draw_Upcoming(qwl_rect_t r)
{
	qwl_rect_t head = RCutTop(&r, 22, 20), in;
	qwl_text_t sub = TLabel(9, COL_FG_DIM);
	int i, nt = (int)(sizeof(up_tourneys) / sizeof(up_tourneys[0])), nm = (int)(sizeof(up_matches) / sizeof(up_matches[0]));

	Draw_SectionHead(head, "UPCOMING", "SCHEDULE", HIT_UPC_ALL);
	UI_Panel(r, PANEL_RAISED);
	in = RInset(r, 20);
	sub.track = 0.3f;

	UI_TextBox(RCutTop(&in, 12, 14), sub, HA_LEFT, VA_MIDDLE, "TOURNAMENTS");
	for (i = 0; i < nt; i++) {
		Draw_UpTourney(RCutTop(&in, 82, 10), &up_tourneys[i], HIT_UPC_T0 + i);
	}
	in.y += 12; in.h -= 12;
	UI_TextBox(RCutTop(&in, 12, 10), sub, HA_LEFT, VA_MIDDLE, "MATCHES");
	for (i = 0; i < nm && in.h >= 62; i++) {
		qwl_rect_t row = RInsetXY(RCutTop(&in, 62, 6), 10, 0);
		Draw_UpMatch(row, &up_matches[i], HIT_UPC_M0 + i);
		if (i > 0 || up_matches[0].start_min > 0) UI_Fill(Rect(row.x, row.y - 3, row.w, 1), QWL_RGB(QWL_HEX_BORDER, i ? 130 : 0));
	}
}

/*
The start page, laid out like Blizzard's launchers (Battle.net / Diablo IV):
a featured panel (the shop carousel) and a shop row in a wide left column,
patch notes in a column on the right. Everything sits in rounded panels on
the page ground; nothing is stacked full-width.
*/
static void Draw_Home(float dt)
{
	float m = max(48.0f, CW * 0.05f);
	qwl_rect_t page = Rect(m, BAR_H + 36, CW - 2 * m, CH - BAR_H - 36 - FOOT_H - 28);
	qwl_rect_t right = RCutRight(&page, min(440.0f, max(340.0f, page.w * 0.29f)), 28);
	float tile_w = (page.w - 3 * 16) / 4;
	qwl_rect_t shop = RCutBottom(&page, 22 + 20 + tile_w * 0.5625f + 52, 32);

	Draw_Featured(page, dt);
	Draw_ShopRow(shop);
	Draw_Upcoming(right);
}

// ---------------------------------------------------------------------------
// the page

static qbool Home_Click(int id)
{
	if (id >= HIT_PROMO0 && id <= HIT_PROMO5) { Promo_Select(id - HIT_PROMO0); S_LocalSound("misc/menu1.wav"); }
	else if (id == HIT_CTA_SHOP) {
		// the slide's own call to action
		const qwl_promo_t *p = &promos[promo_sel];
		if (p->cta_kind == CTA_SITE) QWL_API_OpenSite(p->cta_path);
		else Page_Go((p->cta_kind == CTA_LADDER) ? TAB_LADDER : TAB_SHOP);
		S_LocalSound("misc/menu2.wav");
	}
	else if (id == HIT_CTA_PLAY) { Page_Go(TAB_PLAY); S_LocalSound("misc/menu2.wav"); }
	else if (id == HIT_SHOP_ALL || (id >= HIT_SHOPTILE0 && id <= HIT_SHOPTILE3)) { Page_Go(TAB_SHOP); S_LocalSound("misc/menu1.wav"); }
	else if (id == HIT_UPC_T0 || id == HIT_UPC_T1) { QWL_API_OpenSite("/tournaments"); S_LocalSound("misc/menu1.wav"); }
	else if (id == HIT_UPC_ALL || (id >= HIT_UPC_M0 && id <= HIT_UPC_M6)) { QWL_API_OpenSite("/schedule"); S_LocalSound("misc/menu1.wav"); }
	else return false;
	return true;
}

static qbool Home_Key(int key, wchar unichar)
{
	if (key == K_LEFTARROW || key == K_RIGHTARROW) { Promo_Select(promo_sel + (key == K_RIGHTARROW ? 1 : -1)); return true; }
	if (key == K_ENTER || key == K_SPACE) return Home_Click(HIT_CTA_SHOP);
	return false;
}

static void Home_Persist(qwl_persist_t *p)
{
	PERSIST(p, promo_sel);
	PERSIST(p, promo_prev);
	PERSIST(p, promo_t0);
}

const qwl_page_t page_home = { .draw = Draw_Home, .click = Home_Click, .key = Home_Key, .persist = Home_Persist };

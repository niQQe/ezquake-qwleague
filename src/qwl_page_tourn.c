/*
QWLeague screen — TOURNAMENTS: the circuit and one tournament (info, standings, fixtures, playoffs, teams).
*/

#include "qwl_menu.h"

enum {
	HIT_TO_FEAT = QWL_HITS_TOURN, HIT_TO_STAGE, HIT_TO_FEATSTAND,
	HIT_TO_CARD0, HIT_TO_CARD_LAST = HIT_TO_CARD0 + 23,
	HIT_TO_LTAB0, HIT_TO_LTAB1, HIT_TO_REGION0, HIT_TO_REGION4 = HIT_TO_REGION0 + 4,
	HIT_TO_TAB0, HIT_TO_TAB4 = HIT_TO_TAB0 + 4, HIT_TO_DIV0, HIT_TO_DIV3 = HIT_TO_DIV0 + 3,
	HIT_TO_DIVCARD0, HIT_TO_DIVCARD3 = HIT_TO_DIVCARD0 + 3,
	HIT_TO_FIX0, HIT_TO_FIX_LAST = HIT_TO_FIX0 + 127, HIT_TO_NAME0, HIT_TO_NAME_LAST = HIT_TO_NAME0 + 63, HIT_TO_CRUMB
};

// ---------------------------------------------------------------------------
// drawing — TOURNAMENTS (frontend /tournaments, /tournaments/<slug>/...)
//
// The list: the live (else the next) tournament on the banner the marine
// breaks out of, then every tournament as an art card, upcoming & live or
// completed, by region. A tournament: the banner with its countdown, and
// Information (phase, overview, map pool, divisions, rules; what's scheduled,
// what was just played), Standings, Fixtures by round, the Playoffs bracket
// to its champion, and the Teams.

static int    tour_view = 0;              // 0 the list, 1 a tournament
static char   tour_slug[64];
static int    tour_tab = 0;               // INFORMATION STANDINGS FIXTURES PLAYOFFS TEAMS
static int    tour_list_tab = 0;          // 0 upcoming & live, 1 completed
static int    tour_region = 0;            // 0 all, then eu na oce sa
static int    tour_div = 0;               // division index on standings / fixtures / playoffs
static double tour_t0 = -10, tour_tab_t0 = -10;
static float  tour_scroll = 0, tour_scroll_to = 0, tour_scroll_max = 0;
static float  ttab_x = -1, ttab_w = 0, tlt_x = -1, tlt_w = 0;
static char   tour_card_slug[QWL_TOURN_MAX][64];
static int    tour_fix_match[QWL_TFIX_MAX];
static char   tour_names[64][40];
static int    tour_name_n;
static const char *tour_regions[5] = { "", "eu", "na", "oce", "sa" };
static const char *tour_region_labels[5] = { "ALL REGIONS", "EUROPE", "NORTH AMERICA", "OCEANIA", "SOUTH AMERICA" };
static const char *tour_tab_names[5] = { "INFORMATION", "STANDINGS", "FIXTURES", "PLAYOFFS", "TEAMS" };
static int    tour_view_prev = 0;         // the view being wiped away
static double tour_switch_t0 = -10;       // when list <-> tournament last changed

// Each event's own light: a hue picked from its slug, so no two read alike
// (ember, frost, venom, royal, gold, crimson) — the key art is lit in it.
static const unsigned tour_hues[6] = { 0xff4a26, 0x3ba9ff, 0x37d67a, 0xa855f7, 0xf5b21a, 0xe0245e };
static color_t TourHue(const char *slug, int a)
{
	unsigned h = 5381;
	while (*slug) h = h * 33 + (unsigned char)*slug++;
	return QWL_RGB(tour_hues[h % 6], a);
}

// A clan's crest: a heater shield in its shirt colour, its pants colour laid
// over it in one of four heraldic patterns (picked by its name), a gloss, a
// gilt rim, the tag across it.
static void Draw_Crest(qwl_rect_t r, const char *name, const char *tag, int top, int bottom, float glow)
{
	unsigned h = 7;
	const char *n;
	qwl_text_t t;
	char tg[8];
	int i, k = 0;
	for (n = name; *n; n++) h = h * 31 + (unsigned char)*n;
	if (glow > 0) UI_PicTint(RInset(r, -r.w * 0.5f), "glow-white", QwBright(top, 255), glow);
	UI_Pic(RInset(r, -r.w * 0.06f), "crest/shadow", 1.0f);
	UI_PicTint(r, "crest/shield", QwSwatch(top, 255), 1.0f);
	UI_PicTint(r, va("crest/pat%u", h % 4), QwBright(bottom, 255), 0.75f);
	UI_PicTint(r, "crest/gloss", COL_WHITE, 0.22f);
	UI_PicTint(r, "crest/rim", RGBA_TO_COLOR(0xf2, 0xc8, 0x7a, 255), 0.95f);
	// the tag: the clan's own (colour codes stripped), else its initials
	tag = QwPlain(tag && tag[0] ? tag : name);
	for (i = 0; tag[i] && k < 4; i++) if (isalnum((unsigned char)tag[i])) tg[k++] = toupper((unsigned char)tag[i]);
	tg[k] = '\0';
	t = TS(F_DISPLAY, r.h * (k > 3 ? 0.2f : 0.26f), 0.02f, COL_WHITE);
	UI_TextBox(Rect(r.x, r.y + r.h * 0.13f + 1, r.w, r.h * 0.6f), TS(F_DISPLAY, t.px, 0.02f, RGBA_TO_COLOR(0, 0, 0, 160)), HA_CENTER, VA_MIDDLE, tg);
	UI_TextBox(Rect(r.x, r.y + r.h * 0.13f, r.w, r.h * 0.6f), t, HA_CENTER, VA_MIDDLE, tg);
}

// A name split for a lockup: everything but the last two words small above,
// the last two large ("QWLEAGUE" / "SEASON 2"); `num` gets a trailing number.
static void TourLockup(const char *name, char *l1, char *l2, char *num, size_t n)
{
	const char *w[12];
	int nw = 0, i, cut;
	char buf[96], *tok;
	strlcpy(buf, UI_Upper(name), sizeof(buf));
	for (tok = strtok(buf, " "); tok && nw < 12; tok = strtok(NULL, " ")) w[nw++] = tok;
	l1[0] = l2[0] = num[0] = '\0';
	cut = nw >= 3 ? nw - 2 : nw == 2 ? 1 : 0;
	for (i = 0; i < nw; i++) {
		char *dst = i < cut ? l1 : l2;
		if (dst[0]) strlcat(dst, " ", n);
		strlcat(dst, w[i], n);
	}
	if (nw && isdigit((unsigned char)w[nw - 1][0])) snprintf(num, n, "%02d", atoi(w[nw - 1]));
}

static float TourIn(int i, float step, float dur)
{
	float t = (qwl_page_time.value >= 0 || qwl_autoshot.integer) ? PageClock()
	        : (float)min(min(curtime - tour_t0, curtime - tour_tab_t0), (double)PageClock());
	return EaseOutQuint(Clamp01((t - i * step) / dur));
}

// The page's frame (stage, header, spotlight, tab bars): enters with the page
// or the tournament, never again on a tab change — only content does that.
static float HeadIn(int i, float step, float dur)
{
	float t = (qwl_page_time.value >= 0 || qwl_autoshot.integer) ? PageClock() : (float)min(curtime - tour_t0, (double)PageClock());
	return EaseOutQuint(Clamp01((t - i * step) / dur));
}

static void Tour_Open(const char *slug)
{
	tour_view_prev = tour_view;
	tour_switch_t0 = curtime;
	strlcpy(tour_slug, slug, sizeof(tour_slug));
	tour_view = 1;
	tour_tab = 0;
	tour_div = 0;
	tour_t0 = tour_tab_t0 = curtime;
	tour_scroll = tour_scroll_to = 0;
	S_LocalSound("misc/menu1.wav");
}

static void Tour_Back(void)
{
	tour_view_prev = tour_view;
	tour_switch_t0 = curtime;
	tour_view = 0;
	tour_t0 = tour_tab_t0 = curtime;
	tour_scroll = tour_scroll_to = 0;
	S_LocalSound("misc/menu1.wav");
}

static void Tour_Tab(int t)
{
	if (t == tour_tab) return;
	tour_tab = t;
	tour_tab_t0 = curtime;
	tour_scroll = tour_scroll_to = 0;
	S_LocalSound("misc/menu1.wav");
}

static const char *RegionName(const char *r)
{
	int i;
	for (i = 1; i < 5; i++) if (!strcmp(r, tour_regions[i])) return tour_region_labels[i];
	return UI_Upper(r);
}

// The status as a pill: SIGNUP OPEN green, IN PROGRESS accent (live dot), COMPLETED grey.
static float Draw_TourStatus(float x, float y, float h, const char *status)
{
	qbool live = !strcmp(status, "active"), signup = !strcmp(status, "signup"), done = !strcmp(status, "completed");
	const char *lab = live ? "IN PROGRESS" : signup ? "SIGNUP OPEN" : done ? "COMPLETED" : UI_Upper(status);
	color_t c = live ? COL_WIN : signup ? COL_GOLD : COL_FG_DIM;
	qwl_text_t t = TLabel(h * 0.42f, c);
	float w;
	t.track = 0.25f;
	w = UI_TextWidth(t, lab) + h * 1.6f;
	UI_NineSlice(Rect(x, y, w, h), h / 2, "rr-ink", 0.75f);
	UI_NineSliceTint(Rect(x, y, w, h), h / 2, "rim-white", c, 0.45f);
	UI_Circle(x + h * 0.55f, y + h / 2, h * 0.14f, live ? RGBA_TO_COLOR(52, 217, 119, (int)(150 + 105 * sin(curtime * 4))) : c);
	UI_TextBox(Rect(x + h * 0.9f, y, w - h * 0.9f, h), t, HA_LEFT, VA_MIDDLE, lab);
	return w;
}

// A clan's tag tile in its colours (the clans page's), or a player's portrait.
static void Draw_TSideTile(qwl_rect_t r, const qwl_tside_t *s)
{
	if (s->username[0] && !s->team[0]) { UI_Portrait(r, s->avatar, NULL, QWL_RGB(0x3a3c46, 255), 0); return; }
	Draw_Crest(Rect(r.x + r.w * 0.06f, r.y, r.w * 0.88f, r.h), s->name, s->team, s->topcolor, s->bottomcolor, 0);
}

static int TourName(const char *who)
{
	int n = tour_name_n;
	tour_name_n = (tour_name_n + 1) % 64;
	strlcpy(tour_names[n], who, sizeof(tour_names[0]));
	return n;
}

// ---- the banner ---------------------------------------------------------------

// The banner: art (the marine breaks out above the frame), and over its
// darkened left the tournament: kind and status, its name, four figures.
// Big countdown tiles: DD HH MM SS, each on dark glass, a label under it.
static void Draw_CountTiles(float cx, float y, double when, float tw, float th)
{
	static int last[2][4] = { { -1, -1, -1, -1 }, { -1, -1, -1, -1 } }, prev[2][4];
	static double changed[2][4];
	double left = when - (double)time(NULL);
	int v[4], i, set = tw > WP(70) ? 0 : 1;   // the stage's and the head's tiles roll apart
	static const char *labs[4] = { "DAYS", "HOURS", "MINUTES", "SECONDS" };
	float gap = tw * 0.16f, x = cx - (4 * tw + 3 * gap) / 2;
	if (left < 0) left = 0;
	v[0] = (int)(left / 86400); left -= v[0] * 86400.0;
	v[1] = (int)(left / 3600); left -= v[1] * 3600.0;
	v[2] = (int)(left / 60); v[3] = (int)left - v[2] * 60;
	for (i = 0; i < 4; i++) {
		qwl_rect_t t = Rect(x + i * (tw + gap), y, tw, th), face = Rect(t.x, t.y + th * 0.06f, t.w, t.h * 0.7f);
		qwl_text_t d = TS(F_DISPLAY, th * 0.5f, 0.02f, i == 3 ? COL_ACCENT_HOT : COL_WHITE), l = TLabel(th * 0.12f, COL_FG_DIM);
		float u;
		if (v[i] != last[set][i]) { prev[set][i] = last[set][i] < 0 ? v[i] : last[set][i]; last[set][i] = v[i]; changed[set][i] = curtime; }
		u = EaseOutQuint(Clamp01((float)(curtime - changed[set][i]) / 0.35f));
		l.track = 0.3f;
		UI_NineSlice(t, th * 0.14f, "rr-ink", 0.78f);
		UI_NineSlice(t, th * 0.14f, i == 3 ? "rim-accent" : "rim-strong", i == 3 ? 0.6f : 1.0f);
		// the new figure rolls down into place, the old one rolls out below
		UI_ClipBegin(face);
		if (u < 1) UI_TextBox(ROffset(face, 0, face.h * u), d, HA_CENTER, VA_MIDDLE, va("%02d", prev[set][i]));
		UI_TextBox(ROffset(face, 0, -face.h * (1 - u)), d, HA_CENTER, VA_MIDDLE, va("%02d", v[i]));
		UI_ClipEnd();
		UI_Fill(Rect(t.x + th * 0.14f, t.y + t.h * 0.42f, t.w - th * 0.28f, 1), RGBA_TO_COLOR(0, 0, 0, 110));   // the flap's seam
		UI_TextBox(Rect(t.x, t.y + t.h - th * 0.27f, t.w, 0), l, HA_CENTER, VA_TOP, labs[i]);
		if (i < 3) UI_TextBox(Rect(t.x + t.w, t.y + th * 0.06f, gap, t.h * 0.7f), TS(F_DISPLAY, th * 0.34f, 0, COL_FG_FAINT), HA_CENTER, VA_MIDDLE, ":");
	}
}

// Embers drifting up through a rect (the stage's life).
static void Draw_StageEmbers(qwl_rect_t r, int n, float a)
{
	int i;
	for (i = 0; i < n; i++) {
		float u = (float)fmod(curtime * (0.05 + 0.04 * Hash01(i * 7)) + Hash01(i * 13), 1.0);
		float x = r.x + r.w * (0.25f + 0.5f * Hash01(i * 31)) + (float)sin(curtime * 0.7 + i) * 14, y = r.y + r.h * (1 - u);
		UI_Circle(x, y, 1.2f + 1.4f * Hash01(i * 5), RGBA_TO_COLOR(255, 110, 60, (int)(220 * a * sin(u * M_PI))));
	}
}

// The stage: the key art, the event's lockup in the middle (status, name, what
// it is), a countdown, the calls to act. Pressing anywhere opens it.
// The key art in a full-bleed band, lit in the event's hue: pushed in as it
// arrives, drifting against the pointer (parallax), melting into the page.
static void Draw_TourBand(float top, float h, const char *slug, float e, const char *pic)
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
static float Draw_TourLockup(float x, float y, float w, const char *name, qbool center, float t, float big, const char *slug)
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

static float Draw_TourHero(float x0, float y, float w, const qwl_tourn_t *T, int id, float e, qbool big)
{
	float h = WP(560), top = y - WP(26), cx = x0 + w / 2, ly, t = (float)min(curtime - tour_t0, (double)PageClock() + 1);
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
		ly = Draw_TourLockup(x0, ly, w, T->name, true, (float)min(curtime - tour_t0, (double)PageClock() + 1), WP(84), T->slug) + WP(28);
		UI_TextBox(Rect(x0, ly, w, 0), sub, HA_CENTER, VA_TOP,
		           va("%s   -   %s   -   %d TEAMS   -   BO%d / BO%d", UI_Upper(T->mode), RegionName(T->region), T->team_count, max(1, T->bestof_group), max(1, T->bestof_playoff)));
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
		Draw_CountTiles(cx, ly + WP(18) + WP(12) * (1 - ce), when, WP(82), WP(86));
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
	(void)big;
	return top + h;
}

// ---- the list -----------------------------------------------------------------

// An event as a poster: its key art lit in its hue, its numeral huge and faint,
// the lockup at the foot; it lifts and brightens under the pointer.
static void Draw_TourCard(qwl_rect_t r, const qwl_tourn_t *T, int slot, float e)
{
	int id = HIT_TO_CARD0 + slot;
	float k = UI_HoverK(id), old = PushAlpha(e);
	color_t hue = TourHue(T->slug, 255);
	char l1[64], l2[64], num[8];
	r = ROffset(r, 0, WP(16) * (1 - e) - WP(6) * k);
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
		UI_TextAt(x, y + WP(58), m, va("%s  -  %s", UI_Upper(T->mode), RegionName(T->region)));
		UI_TextAt(x, y + WP(78), d, va("%s - %s", FmtDate(T->starts_at, "%b %d"), FmtDate(T->ends_at, "%b %d, %Y")));
		UI_Fill(Rect(x, y + WP(102), r.w - WP(40), 1), QWL_RGB(0xffffff, 14));
		UI_TextAt(x, y + WP(116), TLabel(WP(8), COL_FG_2), va("%d TEAMS   -   %d DIV   -   BO%d", T->team_count, T->division_count, max(1, T->bestof_group)));
		UI_PicTint(Rect(r.x + r.w - WP(34) + WP(6) * k, y + WP(112), WP(14), WP(14)), "icon-chevron", k > 0.5f ? hue : COL_FG_DIM, 1.0f);
	}
	PopAlpha(old);
}

// The match to watch: the featured event's live fixture, else its next one —
// two crests facing off over the score (or VS).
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
		UI_Fill(Rect(-qwl_ui.ox, y, CW, h), RGBA_TO_COLOR(6, 6, 8, 200));
		UI_PicTint(Rect(-qwl_ui.ox - CW * 0.1f, y - h * 0.5f, CW * 0.55f, h * 2), "glow-white", QwBright(f->t1.topcolor, 255), 0.14f);
		UI_PicTint(Rect(CW * 0.55f - qwl_ui.ox, y - h * 0.5f, CW * 0.55f, h * 2), "glow-white", QwBright(f->t2.topcolor, 255), 0.14f);
		UI_Fill(Rect(-qwl_ui.ox, y, CW, 1), QWL_RGB(0xffffff, 16));
		UI_Fill(Rect(-qwl_ui.ox, y + h - 1, CW, 1), QWL_RGB(0xffffff, 16));
		if (live) UI_Circle(cx - UI_TextWidth(k, "LIVE NOW") / 2 - WP(12), y + WP(30), WP(4), RGBA_TO_COLOR(52, 217, 119, (int)(150 + 105 * sin(curtime * 4))));
		UI_TextBox(Rect(x0, y + WP(24), w, 0), k, HA_CENTER, VA_TOP, live ? "LIVE NOW" : "MATCH SPOTLIGHT");
		// the sides slide in from their edges
		Draw_Crest(Rect(cx - WP(250) - slide, cy - WP(54), WP(96), WP(108)), f->t1.name, f->t1.team, f->t1.topcolor, f->t1.bottomcolor, 0.22f);
		UI_TextBox(Rect(x0, cy - UI_CapHeight(nm) / 2, cx - WP(272) - x0 - slide, 0), nm, HA_RIGHT, VA_TOP, UI_Upper(f->t1.name));
		Draw_Crest(Rect(cx + WP(154) + slide, cy - WP(54), WP(96), WP(108)), f->t2.name, f->t2.team, f->t2.topcolor, f->t2.bottomcolor, 0.22f);
		UI_TextAt(cx + WP(272) + slide, cy - UI_CapHeight(nm) / 2, nm, UI_Upper(f->t2.name));
		if (live) {
			qwl_text_t sc = TS(F_DISPLAY, WP(52), 0.02f, COL_WHITE);
			UI_TextBox(Rect(cx - WP(110), cy - WP(34), WP(86), WP(68)), sc, HA_RIGHT, VA_MIDDLE, va("%d", f->t1_maps));
			UI_TextBox(Rect(cx - WP(24), cy - WP(34), WP(48), WP(68)), TS(F_DISPLAY, WP(30), 0, COL_FG_DIM), HA_CENTER, VA_MIDDLE, ":");
			UI_TextBox(Rect(cx + WP(24), cy - WP(34), WP(86), WP(68)), sc, HA_LEFT, VA_MIDDLE, va("%d", f->t2_maps));
		}
		else {
			float vs = EaseOutQuint(Clamp01((float)(curtime - tour_t0 - 0.6) / 0.5f));
			UI_PicTint(Rect(cx - WP(90), cy - WP(50), WP(180), WP(100)), "glow-white", TourHue(T->slug, 255), 0.2f * vs);
			UI_TextBox(Rect(cx - WP(80), cy - WP(34) - WP(12) * (1 - vs), WP(160), WP(68)), THead(WP(40), RGBA_TO_COLOR(255, 255, 255, (int)(255 * vs))), HA_CENTER, VA_MIDDLE, "VS");
		}
		UI_TextBox(Rect(x0, y + h - WP(34), w, 0), sub, HA_CENTER, VA_TOP,
		           va("ROUND %d%s", f->round, f->deadline > 0 && !live ? va("   -   PLAY BY %s", FmtDate(f->deadline, "%b %d")) : ""));
		PopAlpha(old);
		return y + h;
	}
}

static float Draw_TourList(float x0, float y, float w, float dt)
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
		y = Draw_TourHero(x0, y, w, feat, HIT_TO_STAGE, HeadIn(0, 0, 0.8f), true);
		y = Draw_TourSpotlight(x0, y, w, feat, HeadIn(3, 0, 0.8f)) + WP(48);
	}

	// all events: tabs on the left, regions on the right
	{
		qwl_text_t tt = THead(WP(17), COL_FG_DIM);
		const char *labs[2] = { "UPCOMING & LIVE", "COMPLETED" };
		qwl_text_t kk = TLabel(WP(9), COL_ACCENT);
		kk.track = 0.5f;
		UI_TextAt(x0, y - WP(22), kk, "THE CIRCUIT");
		float x = x0, tx = 0, tw = 0, old = PushAlpha(HeadIn(3, 0, 0.6f));
		for (i = 0; i < 2; i++) {
			float lw = UI_TextWidth(tt, labs[i]);
			if (i == tour_list_tab) { tx = x; tw = lw; }
			tt.color = i == tour_list_tab ? COL_WHITE : UI_Hover() == HIT_TO_LTAB0 + i ? COL_FG : COL_FG_DIM;
			UI_TextAt(x, y + WP(6), tt, labs[i]);
			UI_Region(HIT_TO_LTAB0 + i, Rect(x - WP(8), y - WP(4), lw + WP(16), WP(36)));
			x += lw + WP(32);
		}
		if (tlt_x < 0) { tlt_x = tx; tlt_w = tw; }
		tlt_x = UI_Ease(tlt_x, tx, dt, 18.0f);
		tlt_w = UI_Ease(tlt_w, tw, dt, 18.0f);
		UI_Fill(Rect(x0, y + WP(37), w, 1), QWL_RGB(0xffffff, 14));
		UI_Fill(Rect(tlt_x, y + WP(35), tlt_w, WP(3)), COL_ACCENT);
		UI_PicTint(Rect(tlt_x - WP(20), y + WP(26), tlt_w + WP(40), WP(20)), "glow-line", COL_ACCENT, 0.6f);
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

// ---- one tournament -------------------------------------------------------------

// A side of a fixture: tile and name, mirrored for the right-hand team.
static void Draw_TSide(float x, float cy, float maxw, const qwl_tside_t *s, qbool right, qbool won, float px)
{
	qwl_text_t t = TBody(px, won ? COL_WHITE : COL_FG_2);
	float tile = px * 1.9f, nw;
	const char *nm = s->name[0] ? s->name : "TBD";
	if (!s->name[0]) t.color = COL_FG_FAINT;
	nw = min(UI_TextWidth(t, nm), maxw - tile - px);
	if (right) {
		if (s->name[0]) Draw_TSideTile(Rect(x + maxw - tile, cy - tile / 2, tile, tile), s);
		UI_TextFit(x + maxw - tile - px * 0.8f - nw, cy - UI_CapHeight(t) / 2, t, nw + 1, nm);
	}
	else {
		if (s->name[0]) Draw_TSideTile(Rect(x, cy - tile / 2, tile, tile), s);
		UI_TextFit(x + tile + px * 0.8f, cy - UI_CapHeight(t) / 2, t, maxw - tile - px, nm);
	}
}

// Division chips (when there is more than one).
static float Draw_TDivChips(float x, float y, const qwl_tdetail_t *D)
{
	int i;
	qwl_text_t ct = TLabel(WP(9), COL_FG_DIM);
	if (D->div_count < 2) return y;
	ct.track = 0.2f;
	for (i = 0; i < D->div_count; i++) {
		const char *lab = UI_Upper(D->divs[i].name);
		float bw = UI_TextWidth(ct, lab) + WP(26);
		qbool sel = i == tour_div, hot = UI_Hover() == HIT_TO_DIV0 + i;
		qwl_rect_t b = Rect(x, y, bw, WP(30));
		ct.color = sel ? COL_ACCENT_HOT : hot ? COL_WHITE : COL_FG_DIM;
		UI_NineSlice(b, WP(8), sel ? "rr-accent-dim" : "rr-surface", sel ? 1.0f : 0.8f);
		UI_NineSlice(b, WP(8), sel ? "rim-accent" : "rim-strong", 0.9f);
		UI_TextBox(b, ct, HA_CENTER, VA_MIDDLE, lab);
		UI_Region(HIT_TO_DIV0 + i, b);
		x += bw + WP(8);
	}
	return y + WP(46);
}

static float Draw_TInfo(float x0, float y, float w, const qwl_tdetail_t *D, const qwl_tfixes_t *F)
{
	float lw = w - WP(340), rx = x0 + lw + WP(20), rw = WP(320), ly = y, ry = y;
	int i, played = 0, total = 0, rounds = 0;
	qbool live = !strcmp(D->t.status, "active"), done = !strcmp(D->t.status, "completed"), signup = !strcmp(D->t.status, "signup");
	for (i = 0; i < F->count; i++) {
		if (strcmp(F->items[i].stage, "group")) continue;
		total++;
		played += !strcmp(F->items[i].status, "finished");
		rounds = max(rounds, F->items[i].round);
	}

	// at a glance: the big numbers
	{
		struct { char v[24]; const char *l; } f[4];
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
			if (i) UI_Fill(Rect(c.x - WP(8), c.y + WP(6), 1, c.h - WP(12)), QWL_RGB(0xffffff, 16));
			UI_TextAt(c.x + WP(8), c.y + WP(4), v, f[i].v);
			UI_TextAt(c.x + WP(8), c.y + WP(4) + UI_CapHeight(v) + WP(10), l, f[i].l);
		}
		PopAlpha(old);
		ly += r.h + WP(18);
		(void)done; (void)signup;
	}
	// overview
	{
		qwl_rect_t r = Rect(x0, ly, lw, WP(222));
		const char *ks[6] = { "REGION", "MODE", "STARTS", "ENDS", "TEAMS", "FORMAT" };
		char v[6][48];
		float e = TourIn(2, 0, 0.6f), old = PushAlpha(e);
		snprintf(v[0], 48, "%s", RegionName(D->t.region));
		snprintf(v[1], 48, "%s", UI_Upper(D->t.mode));
		snprintf(v[2], 48, "%s", FmtDate(D->t.starts_at, "%b %d, %Y"));
		snprintf(v[3], 48, "%s", FmtDate(D->t.ends_at, "%b %d, %Y"));
		snprintf(v[4], 48, "%d", D->t.team_count);
		snprintf(v[5], 48, "%d DIVISION%s  -  BO%d", D->div_count, D->div_count == 1 ? "" : "S", max(1, D->t.bestof_group));
		UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
		Draw_PanelHead(r, "OVERVIEW", NULL);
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
		UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
		Draw_PanelHead(r, "MAP POOL", va("%d MAPS", D->map_count));
		for (i = 0; i < D->map_count; i++) {
			qwl_rect_t m = Rect(r.x + WP(20) + i * (mw + WP(10)), r.y + WP(66), mw, WP(104));
			const char *pic = va("clipround/%s", D->map_pool[i]);
			float me = TourIn(4 + i, 0.05f, 0.5f), o2 = PushAlpha(me);
			UI_Pic(m, UI_PicExists(pic) ? pic : "clipround/_none", 1.0f);
			UI_NineSlice(m, WP(8), "rim-strong", 0.9f);
			UI_TextAt(m.x + WP(10), m.y + m.h - WP(22), THead(WP(13), COL_WHITE), UI_Upper(D->map_pool[i]));
			PopAlpha(o2);
		}
		PopAlpha(old);
		ly += r.h + WP(18);
	}
	// divisions
	if (D->div_count) {
		qwl_rect_t r = Rect(x0, ly, lw, WP(68) + ((D->div_count + 1) / 2) * WP(82));
		float e = TourIn(5, 0, 0.6f), old = PushAlpha(e);
		UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
		Draw_PanelHead(r, "DIVISIONS", NULL);
		for (i = 0; i < D->div_count; i++) {
			qwl_rect_t c = Rect(r.x + WP(20) + (i % 2) * ((r.w - WP(52)) / 2 + WP(12)), r.y + WP(66) + (i / 2) * WP(82), (r.w - WP(52)) / 2, WP(70));
			int id = HIT_TO_DIVCARD0 + i;
			float k = UI_HoverK(id);
			UI_NineSlice(c, WP(10), k > 0.5f ? "rr-surface-hi" : "rr-surface", 1.0f);
			UI_NineSlice(c, WP(10), k > 0.5f ? "rim-accent" : "rim-border", 0.8f);
			UI_NineSlice(Rect(c.x + WP(14), c.y + WP(14), WP(42), WP(42)), WP(8), "rr-accent-dim", 1.0f);
			UI_TextBox(Rect(c.x + WP(14), c.y + WP(14), WP(42), WP(42)), THead(WP(18), COL_ACCENT_HOT), HA_CENTER, VA_MIDDLE, va("%02d", D->divs[i].ordinal));
			UI_TextAt(c.x + WP(70), c.y + WP(20), THead(WP(15), COL_WHITE), UI_Upper(D->divs[i].name));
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
		UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
		Draw_PanelHead(r, "RULES", NULL);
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
			UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
			Draw_PanelHead(r, pass ? "RECENT RESULTS" : "SCHEDULED", NULL);
			if (!n) {
				qwl_text_t t = TLabel(WP(8), COL_FG_DIM);
				t.track = 0.3f;
				UI_TextBox(Rect(r.x, r.y + WP(76), r.w, 0), t, HA_CENTER, VA_TOP, pass ? "NO RESULTS YET" : "NOTHING SCHEDULED");
				UI_TextBox(Rect(r.x, r.y + WP(96), r.w, 0), TBody(WP(10.5f), COL_FG_FAINT), HA_CENTER, VA_TOP, pass ? "Finished matches land here." : "Kickoffs appear once two clans agree one.");
			}
			for (k = 0; k < n; k++) {
				const qwl_tfix_t *f = pick[k];
				qwl_rect_t row = Rect(r.x + WP(12), r.y + WP(60) + k * WP(52), r.w - WP(24), WP(48));
				qbool fin = !strcmp(f->status, "finished");
				float cy = row.y + row.h / 2;
				if (k) UI_Fill(Rect(row.x, row.y, row.w, 1), QWL_RGB(0xffffff, 8));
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
	(void)rounds;
	return max(ly, ry);
}

static float Draw_TStandings(float x0, float y, float w, const qwl_tdetail_t *D)
{
	static qwl_tstand_t S;
	int i, cut;
	float rh = WP(54), head = WP(98);
	qwl_rect_t r;
	if (!D->div_count) return y;
	tour_div = bound(0, tour_div, D->div_count - 1);
	y = Draw_TDivChips(x0, y, D);
	QWL_API_TStandings(tour_slug, D->divs[tour_div].id, &S);
	cut = D->divs[tour_div].playoff_seeds;
	r = Rect(x0, y, w, head + max(1, S.count) * rh + WP(10));
	{
		float e = TourIn(1, 0, 0.6f), old = PushAlpha(e);
		static const char *cols[6] = { "P", "W", "L", "MAPS", "DIFF", "FRAGS" };
		static const float cx[6] = { 0.56f, 0.63f, 0.70f, 0.78f, 0.86f, 0.94f };
		qwl_text_t h = TLabel(WP(8), COL_FG_DIM);
		h.track = 0.25f;
		UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
		Draw_PanelHead(r, va("STANDINGS  -  %s", UI_Upper(D->divs[tour_div].name)), "WINS  -  MAP DIFF  -  HEAD-TO-HEAD  -  FRAG DIFF");
		UI_TextAt(r.x + WP(24), r.y + WP(72), h, "#");
		UI_TextAt(r.x + WP(64), r.y + WP(72), h, "CLAN");
		for (i = 0; i < 6; i++) UI_TextBox(Rect(r.x + r.w * cx[i] - WP(40), r.y + WP(72), WP(80), 0), h, HA_CENTER, VA_TOP, cols[i]);
		if (S.state != QWL_LADDER_READY && !S.count) UI_TextBox(Rect(r.x, r.y + head, r.w, rh), TLabel(WP(10), COL_FG_DIM), HA_CENTER, VA_MIDDLE, "LOADING...");
		for (i = 0; i < S.count; i++) {
			qwl_rect_t row = Rect(r.x + 1, r.y + head + i * rh, r.w - 2, rh);
			float re = TourIn(2 + min(i, 12), 0.04f, 0.5f), o2 = PushAlpha(re), cy = row.y + rh / 2;
			int rank = S.rows[i].rank ? S.rows[i].rank : i + 1, diff = S.rows[i].map_wins - S.rows[i].map_losses, fd = S.rows[i].frags_for - S.rows[i].frags_against;
			color_t rc = rank == 1 ? QWL_RGB(0xf5b400, 255) : rank == 2 ? QWL_RGB(0xd4d8de, 255) : rank == 3 ? QWL_RGB(0xd08a52, 255) : COL_FG_2;
			const char *v[6];
			char b[6][16];
			int k;
			if (i < cut) UI_Fill(Rect(row.x, row.y, WP(3), row.h), COL_ACCENT);
			if (i) UI_Fill(Rect(row.x + WP(14), row.y, row.w - WP(28), 1), QWL_RGB(0xffffff, 8));
			UI_TextBox(Rect(row.x + WP(14), row.y, WP(30), rh), TS(F_DISPLAY, WP(16), 0, rc), HA_CENTER, VA_MIDDLE, va("%d", rank));
			Draw_TSideTile(Rect(row.x + WP(62), cy - WP(17), WP(34), WP(34)), &S.rows[i].side);
			UI_TextFit(row.x + WP(108), cy - UI_CapHeight(THead(WP(15), 0)) / 2, THead(WP(15), COL_WHITE), row.w * 0.4f, UI_Upper(S.rows[i].side.name));
			snprintf(b[0], 16, "%d", S.rows[i].played); snprintf(b[1], 16, "%d", S.rows[i].wins); snprintf(b[2], 16, "%d", S.rows[i].losses);
			snprintf(b[3], 16, "%d-%d", S.rows[i].map_wins, S.rows[i].map_losses); snprintf(b[4], 16, "%+d", diff);
			snprintf(b[5], 16, "%s", S.rows[i].frags_for || S.rows[i].frags_against ? va("%+d", fd) : "-");
			for (k = 0; k < 6; k++) v[k] = b[k];
			for (k = 0; k < 6; k++) {
				color_t c = k == 1 ? COL_WIN : k == 2 ? COL_LOSS : k == 4 ? (diff > 0 ? COL_WIN : diff < 0 ? COL_LOSS : COL_FG_2) : COL_FG;
				UI_TextBox(Rect(row.x + row.w * cx[k] - WP(40), row.y, WP(80), rh), TS(F_DISPLAY, WP(14), 0.02f, c), HA_CENTER, VA_MIDDLE, v[k]);
			}
			// the playoff line under the last seed through
			if (cut && i == cut - 1 && i < S.count - 1) {
				qwl_text_t pl = TLabel(WP(7), COL_ACCENT);
				float lx;
				pl.track = 0.3f;
				for (lx = row.x + WP(14); lx < row.x + row.w - WP(120); lx += WP(10)) UI_Fill(Rect(lx, row.y + rh - 1, WP(5), 1), COL_ACCENT);
				UI_TextBox(Rect(row.x, row.y + rh - WP(8), row.w - WP(14), WP(14)), pl, HA_RIGHT, VA_MIDDLE, "PLAYOFF LINE");
			}
			PopAlpha(o2);
		}
		PopAlpha(old);
	}
	return r.y + r.h;
}

// A fixture as a card: the round and state along the top, two crests facing
// off, the score (or VS) between; played ones open their report.
static void Draw_TMatchCard(qwl_rect_t r, const qwl_tfix_t *f, int idx, float e)
{
	qbool fin = !strcmp(f->status, "finished"), live = !strcmp(f->status, "live");
	int hid = HIT_TO_FIX0 + (idx % QWL_TFIX_MAX);
	float k = f->match_id ? UI_HoverK(hid) : 0, old = PushAlpha(e), cx = r.x + r.w / 2, cy;
	qwl_text_t nm = THead(WP(14), COL_WHITE), st = TLabel(WP(7.5f), live ? COL_WIN : fin ? COL_FG_DIM : COL_FG_2);
	const char *n1 = f->t1.name[0] ? UI_Upper(f->t1.name) : "TBD";
	char n2[48];
	r = ROffset(r, 0, WP(10) * (1 - e) - WP(3) * k);
	cy = r.y + WP(64);
	tour_fix_match[idx % QWL_TFIX_MAX] = f->match_id;
	st.track = 0.3f;
	snprintf(n2, sizeof(n2), "%s", f->t2.name[0] ? UI_Upper(f->t2.name) : "TBD");
	UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
	UI_ClipBegin(RInset(r, 1));
	UI_PicTint(Rect(r.x - r.w * 0.2f, r.y - r.h * 0.6f, r.w * 0.55f, r.h * 2.2f), "glow-white", QwBright(f->t1.topcolor, 255), fin && f->winner == f->t1.id ? 0.18f : 0.08f);
	UI_PicTint(Rect(r.x + r.w * 0.65f, r.y - r.h * 0.6f, r.w * 0.55f, r.h * 2.2f), "glow-white", QwBright(f->t2.topcolor, 255), fin && f->winner == f->t2.id ? 0.18f : 0.08f);
	UI_ClipEnd();
	UI_NineSlice(r, WP(12), live ? "rim-win-soft" : "rim-border", 1.0f - k);
	UI_NineSlice(r, WP(12), "rim-accent", 0.8f * k);
	if (f->match_id) UI_Region(hid, r);
	if (live) UI_Circle(r.x + WP(20), r.y + WP(20), WP(3.5f), RGBA_TO_COLOR(52, 217, 119, (int)(150 + 105 * sin(curtime * 4))));
	UI_TextAt(r.x + (live ? WP(30) : WP(18)), r.y + WP(16), st, live ? "LIVE" : fin ? "FINAL" : f->deadline > 0 ? va("PLAY BY %s", FmtDate(f->deadline, "%b %d")) : "TO BE SCHEDULED");
	if (f->match_id) UI_TextBox(Rect(r.x, r.y + WP(14), r.w - WP(18), 0), TLabel(WP(7.5f), k > 0.5f ? COL_ACCENT_HOT : COL_FG_FAINT), HA_RIGHT, VA_TOP, "MATCH REPORT");
	// crests, names under them
	if (f->t1.name[0]) Draw_TSideTile(Rect(r.x + WP(30), cy - WP(24), WP(48), WP(48)), &f->t1);
	if (f->t2.name[0]) Draw_TSideTile(Rect(r.x + r.w - WP(78), cy - WP(24), WP(48), WP(48)), &f->t2);
	nm.color = fin && f->winner != f->t1.id ? COL_FG_DIM : COL_WHITE;
	UI_TextFit(r.x + WP(90), cy - UI_CapHeight(nm) / 2, nm, cx - WP(64) - (r.x + WP(90)), n1);
	nm.color = fin && f->winner != f->t2.id ? COL_FG_DIM : COL_WHITE;
	UI_TextBox(Rect(cx + WP(64), cy - UI_CapHeight(nm) / 2, r.x + r.w - WP(90) - (cx + WP(64)), 0), nm, HA_RIGHT, VA_TOP, n2);
	if (fin || live) {
		qwl_text_t a = TS(F_DISPLAY, WP(26), 0.02f, fin && f->winner == f->t1.id ? COL_WIN : COL_FG_2), b = a;
		b.color = fin && f->winner == f->t2.id ? COL_WIN : COL_FG_2;
		UI_TextBox(Rect(cx - WP(58), cy - WP(20), WP(46), WP(40)), a, HA_RIGHT, VA_MIDDLE, va("%d", f->t1_maps));
		UI_TextBox(Rect(cx - WP(12), cy - WP(20), WP(24), WP(40)), TS(F_DISPLAY, WP(16), 0, COL_FG_FAINT), HA_CENTER, VA_MIDDLE, ":");
		UI_TextBox(Rect(cx + WP(12), cy - WP(20), WP(46), WP(40)), b, HA_LEFT, VA_MIDDLE, va("%d", f->t2_maps));
	}
	else UI_TextBox(Rect(cx - WP(40), cy - WP(20), WP(80), WP(40)), THead(WP(18), COL_ACCENT), HA_CENTER, VA_MIDDLE, "VS");
	PopAlpha(old);
}

static float Draw_TFixtures(float x0, float y, float w, const qwl_tdetail_t *D, const qwl_tfixes_t *F)
{
	int i, round, idx = 0, maxr = 0, div_id;
	float gap = WP(14), cw = (w - gap) / 2, ch = WP(104);
	if (D->div_count) { tour_div = bound(0, tour_div, D->div_count - 1); y = Draw_TDivChips(x0, y, D); }
	div_id = D->div_count ? D->divs[tour_div].id : 0;
	for (i = 0; i < F->count; i++) if (!strcmp(F->items[i].stage, "group")) maxr = max(maxr, F->items[i].round);
	if (F->state != QWL_LADDER_READY && !F->count) {
		UI_TextBox(Rect(x0, y + WP(30), w, 0), TLabel(WP(10), COL_FG_DIM), HA_CENTER, VA_TOP, "LOADING FIXTURES...");
		return y + WP(80);
	}
	for (round = 1; round <= maxr; round++) {
		int n = 0, k = 0;
		for (i = 0; i < F->count; i++) if (!strcmp(F->items[i].stage, "group") && F->items[i].round == round && (!div_id || F->items[i].division_id == div_id)) n++;
		if (!n) continue;
		Draw_GroupHead(x0, y, w, va("ROUND %d", round), COL_ACCENT, va("%d MATCHES", n));
		y += WP(30);
		for (i = 0; i < F->count; i++) {
			const qwl_tfix_t *f = &F->items[i];
			qwl_rect_t r;
			if (strcmp(f->stage, "group") || f->round != round || (div_id && f->division_id != div_id)) continue;
			r = Rect(x0 + (k % 2) * (cw + gap), y + (k / 2) * (ch + gap), cw, ch);
			if (r.y < CH && r.y + r.h > BAR_H) Draw_TMatchCard(r, f, idx, TourIn(1 + min(idx, 10), 0.04f, 0.55f));
			idx++;
			k++;
		}
		y += ((k + 1) / 2) * (ch + gap) + WP(18);
	}
	if (!maxr) {
		UI_TextBox(Rect(x0, y + WP(30), w, 0), THead(WP(16), COL_FG_2), HA_CENTER, VA_TOP, "NO FIXTURES YET");
		y += WP(80);
	}
	return y;
}

// The bracket: a column per round, matches joined to the next by lines,
// the champion at the end.
static float Draw_TPlayoffs(float x0, float y, float w, const qwl_tdetail_t *D)
{
	static qwl_tbracket_t B;
	int rd, i;
	float colw, boxw = WP(230), boxh = WP(66), top, h;
	if (!D->div_count) return y;
	tour_div = bound(0, tour_div, D->div_count - 1);
	y = Draw_TDivChips(x0, y, D);
	QWL_API_TBracket(tour_slug, D->divs[tour_div].id, &B);
	if (!B.rounds) {
		qwl_rect_t r = Rect(x0, y, w, WP(160));
		UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
		UI_TextBox(Rect(r.x, r.y + WP(56), r.w, 0), THead(WP(18), COL_FG_2), HA_CENTER, VA_TOP, B.state == QWL_LADDER_READY ? "NO PLAYOFFS YET" : "LOADING...");
		UI_TextBox(Rect(r.x, r.y + WP(88), r.w, 0), TBody(WP(12), COL_FG_DIM), HA_CENTER, VA_TOP, "The bracket appears once the group stage is done.");
		return r.y + r.h;
	}
	colw = (w - WP(260)) / B.rounds;
	boxw = min(boxw, colw - WP(40));
	h = max(1, B.per_round[0]) * (boxh + WP(28));
	top = y + WP(40);
	{
		qwl_text_t rt = TLabel(WP(8.5f), COL_FG_DIM);
		rt.track = 0.3f;
		UI_TextAt(x0, y, TLabel(WP(9), COL_ACCENT), UI_Upper(B.tree_name[0] ? B.tree_name : "PLAYOFFS"));
		for (rd = 0; rd < B.rounds; rd++) {
			int left = B.rounds - rd;
			const char *nm = left == 1 ? "FINAL" : left == 2 ? "SEMIFINALS" : left == 3 ? "QUARTERFINALS" : va("ROUND %d", rd + 1);
			UI_TextAt(x0 + rd * colw, y + WP(20), rt, nm);
		}
	}
	for (rd = 0; rd < B.rounds; rd++) {
		int n = B.per_round[rd];
		float slot = h / max(1, n);
		for (i = 0; i < n; i++) {
			const qwl_tfix_t *f = &B.m[rd][i];
			float bx = x0 + rd * colw, by = top + slot * i + (slot - boxh) / 2, e = TourIn(1 + rd * 2 + i, 0.05f, 0.6f), old = PushAlpha(e);
			qwl_rect_t b = Rect(bx + WP(14) * (1 - e), by, boxw, boxh);
			qbool fin = !strcmp(f->status, "finished");
			int s;
			// the line to the next round's match
			if (rd + 1 < B.rounds) {
				float nslot = h / max(1, B.per_round[rd + 1]), ny = top + nslot * (i / 2) + nslot / 2, my = by + boxh / 2, mx = bx + boxw + (colw - boxw) / 2;
				color_t lc = fin ? TourHue(tour_slug, 220) : QWL_RGB(0xffffff, 40);
				float lt = fin ? 2.5f : 1.5f;
				UI_Fill(Rect(bx + boxw, my, mx - bx - boxw, lt), lc);
				UI_Fill(Rect(mx, min(my, ny), lt, fabs(ny - my)), lc);
				UI_Fill(Rect(mx, ny, x0 + (rd + 1) * colw - mx, lt), lc);
			}
			UI_NineSlice(b, WP(8), "rr-surface-grad", 1.0f);
			UI_NineSlice(b, WP(8), "rim-border", 0.9f);
			for (s = 0; s < 2; s++) {
				const qwl_tside_t *sd = s ? &f->t2 : &f->t1;
				qbool won = fin && f->winner == sd->id && sd->id;
				float ry = b.y + s * boxh / 2, cy = ry + boxh / 4;
				if (s) UI_Fill(Rect(b.x, ry, b.w, 1), QWL_RGB(0xffffff, 10));
				if (won) UI_Fill(Rect(b.x, ry + WP(3), WP(3), boxh / 2 - WP(6)), COL_ACCENT);
				Draw_TSide(b.x + WP(10), cy, b.w - WP(50), sd, false, won, WP(12));
				UI_TextBox(Rect(b.x, ry, b.w - WP(12), boxh / 2), TS(F_DISPLAY, WP(14), 0, won ? COL_WIN : COL_FG_DIM), HA_RIGHT, VA_MIDDLE,
				           fin || !strcmp(f->status, "live") ? va("%d", s ? f->t2_maps : f->t1_maps) : "-");
			}
			PopAlpha(old);
		}
	}
	// the champion
	{
		const qwl_tfix_t *fin = B.per_round[B.rounds - 1] ? &B.m[B.rounds - 1][0] : NULL;
		const qwl_tside_t *ch = fin && !strcmp(fin->status, "finished") ? (fin->winner == fin->t1.id ? &fin->t1 : &fin->t2) : NULL;
		float cx = x0 + B.rounds * colw + WP(20), cy = top + h / 2, e = TourIn(2 + B.rounds * 2, 0.05f, 0.8f), old = PushAlpha(e);
		qwl_rect_t c = Rect(cx, cy - WP(110), WP(220), WP(220));
		color_t gold = COL_GOLD;
		qwl_text_t k = TLabel(WP(9), gold);
		k.track = 0.4f;
		UI_PicTint(Rect(c.x - WP(80), c.y - WP(80), c.w + WP(160), c.h + WP(160)), "glow-white", gold, ch ? 0.2f : 0.06f);
		if (ch) UI_PicTint(Rect(c.x + c.w / 2 - WP(70), c.y - WP(160), WP(140), WP(260)), "relic-beam", gold, 0.45f + 0.15f * (float)sin(curtime * 1.5));
		UI_NineSlice(c, WP(14), "rr-ink", 0.85f);
		UI_NineSliceTint(c, WP(14), "rim-white", gold, ch ? 0.6f : 0.2f);
		UI_TextBox(Rect(c.x, c.y + WP(22), c.w, 0), k, HA_CENTER, VA_TOP, "CHAMPION");
		if (ch) {
			Draw_Crest(Rect(c.x + c.w / 2 - WP(40), c.y + WP(46), WP(80), WP(90)), ch->name, ch->team, ch->topcolor, ch->bottomcolor, 0.3f);
			UI_TextBox(Rect(c.x + WP(10), c.y + WP(150), c.w - WP(20), 0), THead(WP(20), COL_WHITE), HA_CENTER, VA_TOP, UI_Upper(ch->name));
			UI_PicTint(Rect(c.x + c.w / 2 - WP(8), c.y + WP(186), WP(16), WP(16)), "icon-star", gold, 1.0f);
		}
		else {
			UI_TextBox(Rect(c.x, c.y + WP(96), c.w, 0), THead(WP(26), COL_FG_FAINT), HA_CENTER, VA_TOP, "?");
			UI_TextBox(Rect(c.x, c.y + WP(150), c.w, 0), TBody(WP(11), COL_FG_DIM), HA_CENTER, VA_TOP, "To be decided");
		}
		PopAlpha(old);
	}
	return top + h + WP(20);
}

static float Draw_TTeams(float x0, float y, float w, const qwl_tdetail_t *D)
{
	static qwl_tteams_t T;
	int i, n = 0;
	float gap = WP(16), cw = (w - 2 * gap) / 3, ch = WP(196);
	QWL_API_TTeams(tour_slug, &T);
	if (T.state != QWL_LADDER_READY && !T.count) {
		UI_TextBox(Rect(x0, y + WP(30), w, 0), TLabel(WP(10), COL_FG_DIM), HA_CENTER, VA_TOP, "LOADING TEAMS...");
		return y + WP(80);
	}
	for (i = 0; i < T.count; i++) {
		qwl_rect_t r = Rect(x0 + (n % 3) * (cw + gap), y + (n / 3) * (ch + gap), cw, ch);
		const char *div = "";
		int d, k;
		float e = TourIn(1 + min(n, 12), 0.04f, 0.6f), old;
		n++;
		if (r.y > CH || r.y + r.h < BAR_H) continue;
		old = PushAlpha(e);
		r = ROffset(r, 0, WP(10) * (1 - e));
		for (d = 0; d < D->div_count; d++) if (D->divs[d].id == T.teams[i].side.division_id) div = D->divs[d].name;
		UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
		UI_NineSliceTint(r, WP(12), "rim-white", QwBright(T.teams[i].side.topcolor, 255), 0.18f);
		Draw_Crest(Rect(r.x + WP(16), r.y + WP(12), WP(56), WP(63)), T.teams[i].side.name, T.teams[i].side.team, T.teams[i].side.topcolor, T.teams[i].side.bottomcolor, 0.12f);
		UI_TextFit(r.x + WP(84), r.y + WP(26), THead(WP(17), COL_WHITE), r.w - WP(100), UI_Upper(T.teams[i].side.name));
		UI_TextAt(r.x + WP(84), r.y + WP(50), TLabel(WP(8), COL_FG_DIM),
		          T.teams[i].side.seed ? va("SEED %d%s%s", T.teams[i].side.seed, div[0] ? "  -  " : "", UI_Upper(div)) : UI_Upper(div));
		UI_Fill(Rect(r.x + WP(18), r.y + WP(86), r.w - WP(36), 1), QWL_RGB(0xffffff, 10));
		for (k = 0; k < T.teams[i].roster_n && k < 4; k++) {
			float px = r.x + WP(18) + (k % 2) * ((r.w - WP(36)) / 2), py = r.y + WP(100) + (k / 2) * WP(44);
			int slot = TourName(T.teams[i].roster[k]);
			qbool hot = UI_Hover() == HIT_TO_NAME0 + slot;
			UI_Avatar(Rect(px, py, WP(32), WP(32)), T.teams[i].avatars[k], 1.0f);
			UI_TextFit(px + WP(40), py + WP(16) - UI_CapHeight(TBody(WP(12), 0)) / 2, TBody(WP(12), hot ? COL_ACCENT_HOT : COL_FG), (r.w - WP(36)) / 2 - WP(46), T.teams[i].roster[k]);
			UI_Region(HIT_TO_NAME0 + slot, Rect(px, py, (r.w - WP(36)) / 2 - WP(6), WP(32)));
		}
		if (T.teams[i].roster_n > 4) UI_TextBox(Rect(r.x, r.y + r.h - WP(22), r.w - WP(18), 0), TLabel(WP(7.5f), COL_FG_FAINT), HA_RIGHT, VA_TOP, va("+%d MORE", T.teams[i].roster_n - 4));
		PopAlpha(old);
	}
	return y + ((n + 2) / 3) * (ch + gap);
}

// The phases as a lit track: REGISTRATION — GROUP STAGE — PLAYOFFS — CHAMPION,
// filled to where the event is, the current node pulsing.
static void Draw_TPhaseTrack(qwl_rect_t r, const qwl_tdetail_t *D, const qwl_tfixes_t *F)
{
	static const char *names[4] = { "REGISTRATION", "GROUP STAGE", "PLAYOFFS", "CHAMPION" };
	int i, cur, played = 0, total = 0, po = 0;
	qbool done = !strcmp(D->t.status, "completed"), signup = !strcmp(D->t.status, "signup");
	float fill, x;
	for (i = 0; i < F->count; i++) {
		if (!strcmp(F->items[i].stage, "group")) { total++; played += !strcmp(F->items[i].status, "finished"); }
		else po++;
	}
	cur = done ? 3 : signup ? 0 : po ? 2 : 1;
	fill = done ? 1.0f : (cur + (cur == 1 && total ? played / (float)total : 0.0f) * 1.0f) / 3.0f;
	UI_Fill(Rect(r.x, r.y + r.h / 2 - 1, r.w, 2), QWL_RGB(0xffffff, 26));
	UI_Fill(Rect(r.x, r.y + r.h / 2 - 1, r.w * fill, 2), COL_ACCENT);
	UI_PicTint(Rect(r.x + r.w * fill - WP(60), r.y + r.h / 2 - WP(12), WP(120), WP(24)), "glow-white", COL_ACCENT, 0.4f);
	for (i = 0; i < 4; i++) {
		qbool past = i < cur, now = i == cur;
		qwl_text_t l = TLabel(WP(8), now ? COL_WHITE : past ? COL_FG_2 : COL_FG_FAINT);
		x = r.x + r.w * i / 3.0f;
		l.track = 0.3f;
		float cy = r.y + r.h / 2;
		if (now) {
			UI_Circle(x, cy, WP(15) + WP(3) * (float)sin(curtime * 3), RGBA_TO_COLOR(255, 59, 31, 70));
			UI_Circle(x, cy, WP(10), COL_ACCENT);
			UI_Circle(x, cy, WP(4), COL_WHITE);
		}
		else if (past) {
			UI_Circle(x, cy, WP(12), COL_ACCENT);
			UI_PicTint(Rect(x - WP(8), cy - WP(8), WP(16), WP(16)), "icon-check", COL_WHITE, 1.0f);
		}
		else {
			UI_Circle(x, cy, WP(9), COL_SURFACE_3);
			UI_Circle(x, cy, WP(5), COL_BG);
		}
		UI_TextBox(Rect(i == 0 ? x - WP(12) : x - WP(80), r.y + r.h / 2 + WP(22), i == 3 ? WP(92) : WP(160), 0), l, i == 0 ? HA_LEFT : i == 3 ? HA_RIGHT : HA_CENTER, VA_TOP, names[i]);
		if (now && i == 1 && total) UI_TextBox(Rect(x - WP(80), r.y + r.h / 2 + WP(38), WP(160), 0), TBody(WP(10.5f), COL_FG_DIM), HA_CENTER, VA_TOP, va("%d of %d played", played, total));
	}
}

static float Draw_TourDetail(float x0, float y, float w, float dt)
{
	static qwl_tdetail_t D;
	static qwl_tfixes_t F;
	int i;
	QWL_API_Tournament(tour_slug, &D);
	QWL_API_TFixtures(tour_slug, &F);
	if (D.state != QWL_LADDER_READY) {
		Draw_TourBand(y - WP(26), WP(430), tour_slug, 0.4f, "tourn/stage-mono");
		UI_TextBox(Rect(x0, y + WP(120), w, 0), TLabel(WP(11), D.state == QWL_LADDER_FAILED ? COL_LOSS : COL_FG_DIM), HA_CENTER, VA_TOP,
		           D.state == QWL_LADDER_FAILED ? va("TOURNAMENT UNAVAILABLE  -  %s", D.error) : "LOADING TOURNAMENT...");
		return y + WP(200);
	}
	// the head: the event's key art full bleed, its lockup on the left, the
	// countdown on the right, the phase track along the foot
	{
		float h = WP(430), top = y - WP(26), e = HeadIn(0, 0, 0.8f), old = PushAlpha(e), lx = x0, ly = top + WP(56);
		qbool live = !strcmp(D.t.status, "active"), signup = !strcmp(D.t.status, "signup");
		qwl_text_t crumb = TLabel(WP(8.5f), UI_Hover() == HIT_TO_CRUMB ? COL_WHITE : COL_FG_DIM), sub = TLabel(WP(9.5f), COL_FG_2);
		float cw;
		crumb.track = 0.35f; sub.track = 0.3f;
		// the art runs on down behind the tabs' content (deep under a wash there),
		// not stopping with the header
		Draw_TourBand(top, WP(1250), D.t.slug, e, "tourn/stage-mono");
		// a scrim so what sits on the art reads: the whole band dimmed, deep
		// pools behind the lockup (left) and the countdown (right), the foot
		// darker under the phase track, the rest of the page darker still
		{
			// one wash, top to the very bottom of the page: light over the header,
			// deepening through a baked ramp (smooth: no strips, no seam) into the
			// dark behind the content, which runs on as far as the page does
			float y0w = top + h * 0.5f, y1w = top + h + WP(90), page = 20000;
			color_t ink = RGBA_TO_COLOR(6, 6, 8, 255);
			UI_Fill(Rect(-qwl_ui.ox, top, CW, page), RGBA_TO_COLOR(6, 6, 8, (int)(110 * e)));
			UI_PicTint(Rect(-qwl_ui.ox, y0w, CW, y1w - y0w), "ramp", ink, 0.72f * e);
			UI_Fill(Rect(-qwl_ui.ox, y1w, CW, page), RGBA_TO_COLOR(6, 6, 8, (int)(184 * e)));
		}
		UI_PicTint(Rect(x0 - WP(260), top - WP(40), w * 0.75f + WP(260), h + WP(60)), "glow-white", RGBA_TO_COLOR(0, 0, 0, 255), 0.85f * e);
		UI_PicTint(Rect(x0 + w - WP(380), top + WP(60), WP(520), WP(260)), "glow-white", RGBA_TO_COLOR(0, 0, 0, 255), 0.7f * e);
		Draw_StageEmbers(Rect(0, top, CW, h), 20, e);
		cw = UI_TextAt(lx + WP(16), ly, crumb, "ALL TOURNAMENTS");
		UI_PicTint(Rect(lx, ly - WP(1), WP(11), WP(11)), "icon-chevron-left", crumb.color, 1.0f);
		UI_Region(HIT_TO_CRUMB, Rect(lx - WP(6), ly - WP(8), cw + WP(28), WP(26)));
		ly += WP(36);
		Draw_TourStatus(lx, ly, WP(22), D.t.status);
		ly += WP(46);
		ly = Draw_TourLockup(lx, ly, w * 0.62f, D.t.name, false, (float)min(curtime - tour_t0, (double)PageClock() + 1), WP(62), D.t.slug) + WP(24);
		UI_TextAt(lx, ly, sub, va("%s   -   %s   -   %d TEAMS   -   BO%d / BO%d", UI_Upper(D.t.mode), RegionName(D.t.region), D.t.team_count, max(1, D.t.bestof_group), max(1, D.t.bestof_playoff)));
		UI_TextAt(lx, ly + WP(22), TBody(WP(12), COL_FG_DIM), va("%s - %s", FmtDate(D.t.starts_at, "%B %d"), FmtDate(D.t.ends_at, "%B %d, %Y")));
		if (live || signup) {
			double when = live ? D.t.ends_at : (D.t.signup_closes_at > 0 ? D.t.signup_closes_at : D.t.starts_at);
			float tw = WP(64), cxx = x0 + w - (4 * tw + 3 * tw * 0.16f) / 2;
			qwl_text_t k = TLabel(WP(7.5f), COL_FG_DIM);
			k.track = 0.45f;
			UI_TextBox(Rect(cxx - WP(150), top + WP(150), WP(300), 0), k, HA_CENTER, VA_TOP, live ? "TOURNAMENT ENDS IN" : "STARTS IN");
			Draw_CountTiles(cxx, top + WP(168), when, tw, WP(68));
		}
		Draw_TPhaseTrack(Rect(x0 + WP(70), top + h - WP(96), w - WP(140), WP(20)), &D, &F);
		PopAlpha(old);
		y = top + h + WP(10);
	}

	// pill tabs (PLAYOFFS once a division has a bracket, or it's done)
	{
		qwl_text_t tt = TLabel(WP(10), COL_FG_DIM);
		float x, tx = 0, tw = 0, total = 0, bw[5], old = PushAlpha(HeadIn(1, 0, 0.6f));
		qbool has_po = !strcmp(D.t.status, "completed");
		qwl_rect_t bar;
		for (i = 0; i < D.div_count; i++) has_po |= D.divs[i].playoff_seeds > 0;
		if (tour_tab == 3 && !has_po) tour_tab = 0;
		tt.track = 0.22f;
		for (i = 0; i < 5; i++) { bw[i] = (i == 3 && !has_po) ? 0 : UI_TextWidth(tt, tour_tab_names[i]) + WP(40); total += bw[i]; }
		bar = Rect(x0 + w / 2 - total / 2 - WP(5), y, total + WP(10), WP(46));
		UI_NineSlice(bar, WP(23), "rr-ink", 0.8f);
		UI_NineSlice(bar, WP(23), "rim-strong", 1.0f);
		x = bar.x + WP(5);
		for (i = 0; i < 5; i++) { if (!bw[i]) continue; if (i == tour_tab) { tx = x; tw = bw[i]; } x += bw[i]; }
		if (ttab_x < 0) { ttab_x = tx; ttab_w = tw; }
		ttab_x = UI_Ease(ttab_x, tx, dt, 18.0f);
		ttab_w = UI_Ease(ttab_w, tw, dt, 18.0f);
		UI_PicTint(Rect(ttab_x - WP(20), y - WP(10), ttab_w + WP(40), WP(66)), "glow-white", TourHue(D.t.slug, 255), 0.35f);
		UI_NineSliceTint(Rect(ttab_x, y + WP(5), ttab_w, WP(36)), WP(18), "rr-white", TourHue(D.t.slug, 255), 1.0f);
		x = bar.x + WP(5);
		for (i = 0; i < 5; i++) {
			if (!bw[i]) continue;
			tt.color = i == tour_tab ? COL_WHITE : UI_Hover() == HIT_TO_TAB0 + i ? COL_WHITE : COL_FG_DIM;
			UI_TextBox(Rect(x, y + WP(5), bw[i], WP(36)), tt, HA_CENTER, VA_MIDDLE, tour_tab_names[i]);
			UI_Region(HIT_TO_TAB0 + i, Rect(x, y + WP(5), bw[i], WP(36)));
			x += bw[i];
		}
		PopAlpha(old);
		y += WP(72);
	}
	switch (tour_tab) {
		case 0:  return Draw_TInfo(x0, y, w, &D, &F);
		case 1:  return Draw_TStandings(x0, y, w, &D);
		case 2:  return Draw_TFixtures(x0, y, w, &D, &F);
		case 3:  return Draw_TPlayoffs(x0, y, w, &D);
		default: return Draw_TTeams(x0, y, w, &D);
	}
}

static void Draw_Tournaments(float dt)
{
	float w = WP(PROF_W), x0 = (CW - w) / 2, y0, bottom;
	float u = EaseInOutCubic(Clamp01((float)(curtime - tour_switch_t0) / 0.6f));
	int dir = tour_view > tour_view_prev ? 1 : -1;
	tour_name_n = 0;
	tour_scroll_to = bound(0, tour_scroll_to, tour_scroll_max);
	tour_scroll = UI_Ease(tour_scroll, tour_scroll_to, dt, 14.0f);
	y0 = BAR_H + WP(26) - tour_scroll;
	// the view being left slides off under a sweep of light; the new one arrives
	if (u < 1 && tour_view_prev != tour_view) {
		// the view being left is shown as it was (its own entrance clocks held
		// at done, else it would re-enter from nothing and blink out) while it
		// fades and slides away
		double t0 = tour_t0, tt0 = tour_tab_t0;
		float old = PushAlpha(1 - u), ox = qwl_ui.ox;
		tour_t0 = tour_tab_t0 = curtime - 10;
		qwl_ui.inert = true;
		qwl_ui.ox = ox - dir * WP(80) * u;
		if (tour_view_prev) Draw_TourDetail(x0, BAR_H + WP(26), w, dt); else Draw_TourList(x0, BAR_H + WP(26), w, dt);
		qwl_ui.ox = ox;
		qwl_ui.inert = false;
		tour_t0 = t0; tour_tab_t0 = tt0;
		PopAlpha(old);
	}
	{
		// the new one plays its own entrance; it only slides in here
		float old = PushAlpha(1), ox = qwl_ui.ox;
		if (u < 1 && tour_view_prev != tour_view) qwl_ui.ox = ox + dir * WP(120) * (1 - u);
		bottom = tour_view ? Draw_TourDetail(x0, y0, w, dt) : Draw_TourList(x0, y0, w, dt);
		qwl_ui.ox = ox;
		PopAlpha(old);
	}
	if (u < 1 && tour_view_prev != tour_view) {
		float sx = dir > 0 ? -CW * 0.3f + CW * 1.6f * u : CW * 1.3f - CW * 1.6f * u;
		UI_PicTint(Rect(sx - qwl_ui.ox, BAR_H - WP(6), CW * 0.3f, WP(16)), "glow-line", TourHue(tour_slug, 255), 0.8f * (float)sin(u * M_PI));
	}
	tour_scroll_max = max(0.0f, bottom + tour_scroll + WP(40) - (CH - 37));
	if (tour_scroll_max > 0) UI_Pic(Rect(0, CH - 37 - 48, CW, 48), "shade-bottom", 0.85f);
}

// ---------------------------------------------------------------------------
// the page

// A tournament about to be opened: its detail and fixtures; once open, every
// tab's data (standings, brackets per division, teams) so switching is instant.
static void Preload_Tournament(const char *slug, qbool all)
{
	static qwl_tdetail_t d;
	static qwl_tfixes_t f;
	static qwl_tstand_t st[QWL_TDIV_MAX];
	static qwl_tbracket_t br[QWL_TDIV_MAX];
	static qwl_tteams_t tm;
	int i;
	if (!slug || !slug[0]) return;
	QWL_API_Tournament(slug, &d);
	QWL_API_TFixtures(slug, &f);
	if (!all || d.state != QWL_LADDER_READY || strcmp(d.t.slug, slug)) return;
	for (i = 0; i < d.div_count && i < QWL_TDIV_MAX; i++) {
		QWL_API_TStandings(slug, d.divs[i].id, &st[i]);
		QWL_API_TBracket(slug, d.divs[i].id, &br[i]);
	}
	QWL_API_TTeams(slug, &tm);
}

// Arriving from another page: the circuit, at the top.
static void Tour_Enter(void)
{
	tour_view = tour_view_prev = 0;
	tour_tab = 0;
	tour_scroll = tour_scroll_to = 0;
	tour_t0 = tour_tab_t0 = curtime;
}

// TOURNAMENTS in the nav while in one: back to the circuit.
static qbool Tour_Nav(void)
{
	if (tab != TAB_TOURN || !tour_view) return false;
	Tour_Back();
	return true;
}

static void Tour_SetFilter(int *v, int to)
{
	if (*v == to) return;
	*v = to;
	tour_tab_t0 = curtime;
	S_LocalSound("misc/menu1.wav");
}

static qbool Tour_Click(int id)
{
	if (id == HIT_TO_FEAT || id == HIT_TO_STAGE) Tour_Open(tour_card_slug[QWL_TOURN_MAX - 1]);
	else if (id == HIT_TO_FEATSTAND) { Tour_Open(tour_card_slug[QWL_TOURN_MAX - 1]); tour_tab = 1; }
	else if (id >= HIT_TO_CARD0 && id <= HIT_TO_CARD_LAST) Tour_Open(tour_card_slug[id - HIT_TO_CARD0]);
	else if (id == HIT_TO_LTAB0 || id == HIT_TO_LTAB1) Tour_SetFilter(&tour_list_tab, id - HIT_TO_LTAB0);
	else if (id >= HIT_TO_REGION0 && id <= HIT_TO_REGION4) Tour_SetFilter(&tour_region, id - HIT_TO_REGION0);
	else if (id >= HIT_TO_TAB0 && id <= HIT_TO_TAB4) Tour_Tab(id - HIT_TO_TAB0);
	else if (id >= HIT_TO_DIV0 && id <= HIT_TO_DIV3) Tour_SetFilter(&tour_div, id - HIT_TO_DIV0);
	else if (id >= HIT_TO_DIVCARD0 && id <= HIT_TO_DIVCARD3) { tour_div = id - HIT_TO_DIVCARD0; Tour_Tab(1); }
	else if (id >= HIT_TO_FIX0 && id <= HIT_TO_FIX_LAST) { if (tour_fix_match[id - HIT_TO_FIX0] > 0) MatchReport_Open(tour_fix_match[id - HIT_TO_FIX0]); }
	else if (id >= HIT_TO_NAME0 && id <= HIT_TO_NAME_LAST) Profile_Open(tour_names[id - HIT_TO_NAME0]);
	else if (id == HIT_TO_CRUMB) Tour_Back();
	else return false;
	return true;
}

static qbool Tour_Key(int key, wchar unichar)
{
	if ((key == K_ESCAPE || key == K_BACKSPACE) && tour_view) { Tour_Back(); return true; }
	return false;
}

static void Tour_Scroll(float units)
{
	tour_scroll_to = Scroll_By(tour_scroll_to, units, tour_scroll_max);
}

// A card under the pointer: its detail and fixtures, ahead.
static void Tour_Hover(int id)
{
	if (id >= HIT_TO_CARD0 && id <= HIT_TO_CARD_LAST) Preload_Tournament(tour_card_slug[id - HIT_TO_CARD0], false);
	else if (id == HIT_TO_FEAT || id == HIT_TO_STAGE || id == HIT_TO_FEATSTAND) Preload_Tournament(tour_card_slug[QWL_TOURN_MAX - 1], false);
	if (tour_view) Preload_Tournament(tour_slug, true);   // open: every tab's data
}

static void Tour_Prefetch(void)
{
	static qwl_tourns_t t;
	QWL_API_Tournaments(&t);
}

// qwl_tour <slug> [tab]: a tournament, a tab of it
static qbool Tour_Command(const char *name)
{
	if (strcmp(name, "qwl_tour")) return false;
	if (Cmd_Argc() > 1) {
		if (tab != TAB_TOURN) Page_Go(TAB_TOURN);
		Tour_Open(Cmd_Argv(1));
		if (Cmd_Argc() > 2) Tour_Tab(atoi(Cmd_Argv(2)));
	}
	return true;
}

static void Tour_Persist(qwl_persist_t *p)
{
	PERSIST(p, tour_view);
	PERSIST(p, tour_slug);
	PERSIST(p, tour_tab);
	PERSIST(p, tour_list_tab);
	PERSIST(p, tour_region);
	PERSIST(p, tour_div);
}

const qwl_page_t page_tourn = { .draw = Draw_Tournaments, .enter = Tour_Enter, .nav = Tour_Nav, .click = Tour_Click, .key = Tour_Key,
                                .scroll = Tour_Scroll, .hover = Tour_Hover, .prefetch = Tour_Prefetch, .command = Tour_Command,
                                .persist = Tour_Persist };

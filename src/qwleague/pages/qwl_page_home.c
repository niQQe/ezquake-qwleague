/*
QWLeague screen — HOME: the start page. The season's art over most of the
screen, embers rising from its foot; top left, the season: a line in the
accent, its headline, which season, a few words on it; down the right, a
dark panel the page's height with what's on (after Overwatch's): the games
live now, the tournaments, the matches to come; under the copy, what's new
(qwl_news.c). Nothing over the art's middle.
*/

#include "qwl_menu.h"
#include "qwl_match.h"

#define HM_LIVE      3        // games live now, at most...
#define HM_MATCHES   7        // ...the matches to come, at most
#define HM_TOURS     4        // ...the tournaments (upcoming or on now)
#define HM_NOTE_H    64       // a section's feed not in: its loader or why it failed, this tall

enum {
	HIT_LIVE_ALL = QWL_HITS_HOME, HIT_LIVE0, HIT_LIVE_LAST = HIT_LIVE0 + HM_LIVE - 1,
	HIT_TOUR_ALL, HIT_TOUR0, HIT_TOUR_LAST = HIT_TOUR0 + HM_TOURS - 1,
	HIT_UPC_ALL, HIT_UPC0, HIT_UPC_LAST = HIT_UPC0 + HM_MATCHES - 1
};

#define HM_BG_ASPECT (1672 / 941.0f)   // (home-bg's: its width over its height)
#define HM_BG_SCALE  0.78f    // the art this much of the screen, its edges fading into the ground over...
#define HM_BG_FADE   0.12f    // ...this much of it (each edge)
#define HM_SHADE_L   0.5f     // ...shaded toward its left (of the width), under the copy
#define HM_EMBERS    56       // embers rising from the foot (Draw_Embers)
#define HM_IN_T      0.55f    // the copy arriving: each line over this...
#define HM_IN_STEP   0.08f    // ...one after another...
#define HM_IN_SLIDE  36       // ...from this far left
#define HM_COPY_W    480      // the copy this wide at most
#define HM_HEAD_PX   64       // its headline this big
#define HM_PANEL_W   400      // the panel down the right: this wide at most (of the width: HM_PANEL_SHARE)...
#define HM_PANEL_SHARE 0.3f
#define HM_PANEL_FEATHER 180  // ...its edge feathered into the art over this...
#define HM_PAD       24       // ...what's in it this far in
#define HM_LIVE_H    100      // a game live now: a tile this tall (a tournament's: HM_TOUR_H)...
#define HM_TOUR_H    88
#define HM_HEAD_H    30       // a section's head
#define HM_ROW_H     46       // ...a match to come: a row this tall
#define HM_SEC_GAP   26       // its sections this far apart

// The season, as the copy says it (for now: the website has no season's copy to fetch).
static const char *const hm_kicker = "NEW SEASON  -  NOW LIVE";
static const char *const hm_headline = "FIRE AT WILL";
static const char *const hm_season = "SEASON 2";
static const char *const hm_blurb =
	"A fresh ranked ladder in 1on1, 2on2 and 4on4. New maps join the pool, the vote decides what's played, "
	"and every match earns runes toward this season's covers, frames and avatars. Climb before it ends.";

// The season's art, most of the screen (never stretched), its edges fading
// into a black ground: the art's own darks are black, and fading them into
// the page's ground (COL_BG, a shade lighter) left a grey band round it.
// Shaded toward the top left, under the copy.
static void Draw_HomeGround(float e)
{
	float w = max((float)CW, CH * HM_BG_ASPECT) * HM_BG_SCALE, h = w / HM_BG_ASPECT;
	qwl_rect_t art = Rect((CW - w) / 2, (CH - h) / 2, w, h);
	float fx = w * HM_BG_FADE, fy = h * HM_BG_FADE;
	UI_Fill(Rect(0, 0, CW, CH), COL_BLACK);
	UI_Pic(art, "home-bg", e);
	// its edges into the ground: left, right, top, foot
	UI_PicTint(Rect(art.x, art.y, fx, art.h), "hwash", COL_BLACK, 1.0f);
	UI_PicTint(Rect(art.x + art.w - fx, art.y, fx, art.h), "edge-glare-r", COL_BLACK, 1.0f);
	UI_PicSpin(Rect(art.x, art.y, art.w, fy), "ramp", (float)M_PI, COL_BLACK, 1.0f);
	UI_PicTint(Rect(art.x, art.y + art.h - fy, art.w, fy), "ramp", COL_BLACK, 1.0f);
	UI_PicTint(Rect(0, 0, CW * HM_SHADE_L, CH), "hwash", COL_BLACK, 0.7f * e);
}

// An element's entrance, `at` seconds into the page's.
static float Hm_In(float at)
{
	return ArriveIn(PageClock(), at, HM_IN_T);
}

// Top left, the season: a line in the accent, its headline, which season, a
// few words; each line in from the left after the last. Where it ends.
static float Draw_HomeCopy(float x, float y)
{
	qwl_text_t k = TLabel(13, COL_ACCENT), h = THead(HM_HEAD_PX, COL_WHITE), sn = THead(26, COL_ACCENT), b = TBody(15, COL_FG);
	int i;
	k.track = 0.35f;
	h.track = 0.02f;
	sn.track = 0.08f;
	for (i = 0; i < 4; i++) {   // each line in from the left after the last
		float e = Hm_In(0.15f + i * HM_IN_STEP), o = PushAlpha(e), lx = x - HM_IN_SLIDE * (1 - e);
		if (i == 0) { UI_TextAt(lx, y, k, hm_kicker); y += 28; }
		else if (i == 1) { UI_TextAt(lx, y, h, hm_headline); y += UI_CapHeight(h) + 20; }
		else if (i == 2) { UI_TextAt(lx, y, sn, hm_season); y += UI_CapHeight(sn) + 22; }
		else {
			UI_Fill(Rect(lx, y, 56, 3), COL_ACCENT);   // a rule under it
			y += 18 + UI_Paragraph(lx, y + 18, b, min((float)HM_COPY_W, CW * 0.4f), 22, hm_blurb);
		}
		PopAlpha(o);
	}
	return y;
}

static qwl_scroll_t hm_scroll;   // the panel on the right, scrolled
TRANSIENT static qwl_art_clock_t hm_art_clock = ART_CLOCK_INIT;   // the tile whose mode art is playing (the pointer on it), since when
TRANSIENT static qwl_tourns_t hm_tourns;                         // the tournaments (QWL_API_Tournaments; the prefetch's too)
TRANSIENT static char hm_tour_slug[HM_TOURS][64];                // a tournament tile -> the one it opens

// ---------------------------------------------------------------------------
// What's on (the panel on the right): the games live now (ACTIVE GAMES'),
// the tournaments coming up or on now, then the matches to come (the
// schedule's own: Up_Ahead, qwl_page_schedule.c).


// When something starts, the panel's way (a match to come's, a tournament's):
// within six hours how long till it ("IN 1H 35M", Up_Until), else its day
// and time.
static const char *Hm_When(double when)
{
	return when - (double)time(NULL) < 6 * 3600 ? Up_Until(when) : FmtDate(when, "%a %d  %H:%M");
}

// A mode's living art on a tile (PLAY's: its tile's right part), cut to the
// tile: under the pointer it plays, else still and grey.
static void Draw_TileModeArt(qwl_rect_t r, const char *mode, int id)
{
	int mi = Match_ModeIndex(mode);
	qbool play = UI_Hover() == id;
	float t = Match_ModeArtTime(&hm_art_clock, id, play);
	Match_DrawModeArtRight(mi >= 0 ? Match_BaseOf(mi) : 0, r, r, t, !play || t <= 0);
}

// A tile (after Overwatch's): its art filling it (cropped, never
// stretched), dimmed till the pointer's on it, then lifting and drawing in a
// touch (a mode's living art: playing); a dark fade up from its foot; a tag
// top left (LIVE, pulsing); over the fade, its title, a line under it, and a
// figure at its right. aspect 0: art is a mode's id.
static void Draw_Tile(qwl_rect_t r, const char *art, float aspect, const char *tag, qbool live, const char *title, const char *sub, const char *right, int id)
{
	float k = UI_HoverK(id), z = 1 + 0.05f * k, aw = aspect > 0 ? max(r.w, r.h * aspect) * z : 0, ah = aspect > 0 ? aw / aspect : 0;
	qwl_text_t tt = THead(19, COL_WHITE), st = TLabel(9, COL_FG_2), rt = THead(22, COL_WHITE), gt = TLabel(8, COL_WHITE);
	float rw = right ? UI_TextWidth(rt, right) + 16 : 0;   // the figure's room (the title stops short of it)
	if (right) rw = max(64.0f, rw);
	UI_GrowBegin(id, r);
	UI_Region(id, r);
	UI_Card(r, QWL_RGB(QWL_HEX_TILE, 255));
	if (aspect > 0) UI_PicRoundedTintAt(r, Rect(r.x + (r.w - aw) / 2, r.y + (r.h - ah) / 2, aw, ah), art, HexMix(QWL_HEX_TILE_DIM, HEX_WHITE, k), QWL_RADIUS_SOFT, 1.0f);
	else Draw_TileModeArt(r, art, id);
	UI_PicTint(Rect(r.x, r.y + r.h * 0.3f, r.w, r.h * 0.7f), "ramp", COL_BLACK, 0.92f);   // the fade under the words
	if (live) UI_LiveBadge(r.x + 12, r.y + 12, 16);
	else if (tag) {
		float tw;
		gt.track = 0.25f;
		tw = UI_TextWidth(gt, tag) + 16;
		UI_NineSlice(Rect(r.x + 12, r.y + 12, tw, 16), 5, "rr-accent", 1.0f);
		UI_TextBox(Rect(r.x + 12, r.y + 12, tw, 16), gt, HA_CENTER, VA_MIDDLE, tag);
	}
	tt.track = 0.02f;
	st.track = 0.2f;
	UI_TextFit(r.x + 14, r.y + r.h - 34 - UI_CapHeight(tt), tt, r.w - 28 - rw, title);
	UI_TextFit(r.x + 14, r.y + r.h - 22, st, r.w - 28, sub);
	if (right) UI_TextBox(Rect(r.x, r.y + r.h - 34 - UI_CapHeight(rt) - 2, r.w - 14, UI_CapHeight(rt) + 4), rt, HA_RIGHT, VA_MIDDLE, right);
	UI_Fill(Rect(r.x, r.y + r.h - 3, r.w * k, 3), COL_ACCENT);   // the pointer on it: an accent edge along its foot
	if (k > 0.01f) UI_NineSliceTint(r, QWL_RADIUS_SOFT, "rim-white-6", COL_WHITE, 0.6f * k);
	UI_GrowEnd();
}

// A game live now, as a tile: its map's shot, who (the clans, a duel's two,
// else the mode), the mode and map, the series' score.
static void Draw_LiveTile(qwl_rect_t r, const qwl_live_t *g, int id)
{
	const char *a = "", *b = "", *shot = MapShot(g->map);
	char title[96];
	int i;
	if (g->clans) { a = g->clan[0].tag[0] ? g->clan[0].tag : g->clan[0].name; b = g->clan[1].tag[0] ? g->clan[1].tag : g->clan[1].name; }
	else if (g->player_count == 2) {
		for (i = 0; i < g->player_count; i++) { if (g->players[i].team == 1) a = g->players[i].username; else b = g->players[i].username; }
	}
	if (a[0] && b[0]) snprintf(title, sizeof(title), "%s  VS  %s", UI_Upper(QwPlain(a)), UI_Upper(QwPlain(b)));
	else snprintf(title, sizeof(title), "%s  -  %d PLAYERS", UI_Upper(g->mode), g->player_count);
	Draw_Tile(r, shot, SHOT_ASPECT, NULL, true, title,
	          va("%s  -  %s%s%s", UI_Upper(g->mode), UI_Upper(g->map), g->status[0] ? "  -  " : "", UI_Upper(g->status)), va("%d - %d", g->score[0], g->score[1]), id);
}

// A tournament, as a tile: its mode's living art, its name, its mode and how
// many teams, and when (on now: IN PROGRESS; signing up: SIGN UP on it, when
// signup closes); how many teams at its right.
static void Draw_TourTile(qwl_rect_t r, const qwl_tourn_t *t, int id)
{
	qbool live = !strcmp(t->status, "active"), signup = !strcmp(t->status, "signup");
	const char *when = live ? "IN PROGRESS" : signup && t->signup_closes_at > 0 ? va("SIGNUP CLOSES %s", UI_Upper(Hm_When(t->signup_closes_at)))
	                 : t->starts_at > 0 ? va("STARTS %s", UI_Upper(Hm_When(t->starts_at))) : "COMING UP";
	Draw_Tile(r, t->mode, 0, signup ? "SIGN UP" : NULL, live, UI_Upper(t->name), va("%s  -  %s", UI_Upper(t->mode), when),
	          t->team_count > 0 ? va("%d TEAMS", t->team_count) : NULL, id);
}

// The tournaments the panel shows (HM_TOURS at most): the ones on now, then
// the ones coming up, as the list orders them; *n how many.
static void Hm_Tours(const qwl_tourn_t **out, int *n)
{
	int pass, i;
	*n = 0;
	QWL_API_Tournaments(&hm_tourns);
	for (pass = 0; pass < 2; pass++)
		for (i = 0; i < hm_tourns.count && *n < HM_TOURS; i++) {
			const qwl_tourn_t *t = &hm_tourns.items[i];
			qbool live = !strcmp(t->status, "active");
			if (strcmp(t->status, "completed") && live == !pass) out[(*n)++] = t;
		}
}

// A match to come, as a row (the box every page's rows are): the two sides,
// when and what under them; live, washed in the accent.
static void Draw_MatchRow(qwl_rect_t r, const qwl_up_t *m, int id)
{
	qbool live = m->status == QWL_UP_LIVE;
	qwl_text_t nt = THead(13, COL_WHITE), st = TLabel(8, live ? COL_ACCENT : COL_FG_2);
	const char *when = live ? "LIVE" : Hm_When(m->when);
	UI_GrowBegin(id, r);
	UI_Region(id, r);
	UI_Box(r, ColorMix(COL_ROW, COL_ROW_HOT, UI_HoverK(id)));
	if (live) UI_WashLeft(r, QWL_RADIUS_SOFT, COL_ACCENT, 0.08f, r.w * 0.5f);
	nt.track = 0.02f;
	st.track = 0.2f;
	UI_TextFit(r.x + 16, r.y + 10, nt, r.w - 32, va("%s  VS  %s", UI_Upper(m->side[0].name), UI_Upper(m->side[1].name)));
	UI_TextFit(r.x + 16, r.y + r.h - 10 - UI_CapHeight(st), st, r.w - 32,
	           va("%s  -  %s", UI_Upper(when), m->kind == QWL_UP_PRAC ? va("%s PRACTICE", UI_Upper(m->mode)) : UI_Upper(m->event)));
	UI_GrowEnd();
}

// A section's head in the panel: its name, how many, where "ALL" goes
// (Draw_PanelLink); a rule under it.
static void Draw_PanelHead(qwl_rect_t r, const char *label, int count, const char *action, int action_id)
{
	qwl_text_t t = TLabel(12, COL_WHITE), n = TLabel(12, COL_ACCENT);
	t.track = n.track = 0.3f;
	UI_TextAt(r.x, r.y, t, label);
	if (count > 0) UI_TextAt(r.x + UI_TextWidth(t, label) + 10, r.y, n, va("%d", count));
	Draw_PanelLink(r.x + r.w, r.y + 1, action, action_id);
	UI_Pic(Rect(r.x, r.y + UI_CapHeight(t) + 10, r.w, 2), "line-fade", 0.55f);
}

// The panel down the right, the page's height (after Overwatch's): dark, its
// edge feathered into the art; in it what's on — the games live now, the
// tournaments, the matches to come — each section in after the last. More
// than it holds: it scrolls (the wheel), fading out at its foot.
static void Draw_HomePanel(float dt)
{
	qwl_up_t games[HM_MATCHES];
	const qwl_tourn_t *tours[HM_TOURS];
	float pw = min((float)HM_PANEL_W, CW * HM_PANEL_SHARE), e = Hm_In(0.1f), o, top;
	qwl_rect_t panel = Rect(CW - pw + 40 * (1 - e), BAR_H, pw, PAGE_BOTTOM - BAR_H), view = RInset(panel, HM_PAD), in, sec;
	int i, nt, nm = Up_Ahead(games, HM_MATCHES);
	const qwl_lives_t *L = Live_Games();   // (ACTIVE GAMES': the examples on top with qwl_mock_live)
	const qwl_upcoming_t *U = Up_Feed();
	int n = min(L->count, HM_LIVE);
	Hm_Tours(tours, &nt);
	UI_ScrollStep(&hm_scroll, dt);
	in = Rect(view.x, view.y - hm_scroll.pos, view.w, 100000);
	top = in.y;
	o = PushAlpha(e);
	UI_PicTint(Rect(panel.x - HM_PANEL_FEATHER, panel.y, HM_PANEL_FEATHER, panel.h), "edge-glare-r", COL_BAND, 1.0f);
	UI_Fill(panel, COL_BAND);
	UI_Fill(Rect(panel.x, panel.y, 1, panel.h), COL_RULE);
	UI_ClipBegin(Rect(panel.x + 1, panel.y, panel.w - 1, panel.h));

	{   // live now
		float se = Hm_In(0.2f), so = PushAlpha(se);
		sec = RCutTop(&in, HM_HEAD_H, 0);
		Draw_PanelHead(Rect(sec.x + 20 * (1 - se), sec.y, sec.w, sec.h), "LIVE NOW", n ? L->count : 0, "ALL GAMES", HIT_LIVE_ALL);
		if (!n && L->state != QWL_LADDER_READY) Draw_Fetch(RCutTop(&in, HM_NOTE_H, HM_SEC_GAP), L->state, "GAMES", L->error);
		else if (!n) UI_TextBox(RCutTop(&in, 40, HM_SEC_GAP), TBody(12, COL_FG_DIM), HA_LEFT, VA_MIDDLE, "No games on right now.");
		for (i = 0; i < n; i++) Draw_LiveTile(RCutTop(&in, HM_LIVE_H, i == n - 1 ? HM_SEC_GAP : 10), &L->items[i], HIT_LIVE0 + i);
		PopAlpha(so);
	}
	{   // tournaments
		float se = Hm_In(0.3f), so = PushAlpha(se);
		sec = RCutTop(&in, HM_HEAD_H, 0);
		Draw_PanelHead(Rect(sec.x + 20 * (1 - se), sec.y, sec.w, sec.h), "TOURNAMENTS", nt, "ALL", HIT_TOUR_ALL);
		if (!nt && hm_tourns.state != QWL_LADDER_READY) Draw_Fetch(RCutTop(&in, HM_NOTE_H, HM_SEC_GAP), hm_tourns.state, "TOURNAMENTS", hm_tourns.error);
		else if (!nt) UI_TextBox(RCutTop(&in, 40, HM_SEC_GAP), TBody(12, COL_FG_DIM), HA_LEFT, VA_MIDDLE, "No tournaments coming up.");
		for (i = 0; i < nt; i++) {
			strlcpy(hm_tour_slug[i], tours[i]->slug, sizeof(hm_tour_slug[i]));
			Draw_TourTile(RCutTop(&in, HM_TOUR_H, i == nt - 1 ? HM_SEC_GAP : 10), tours[i], HIT_TOUR0 + i);
		}
		PopAlpha(so);
	}
	{   // the matches to come
		float se = Hm_In(0.4f), so = PushAlpha(se);
		sec = RCutTop(&in, HM_HEAD_H, 0);
		Draw_PanelHead(Rect(sec.x + 20 * (1 - se), sec.y, sec.w, sec.h), "UPCOMING", nm, "SCHEDULE", HIT_UPC_ALL);
		if (!nm && U->state != QWL_LADDER_READY) Draw_Fetch(RCutTop(&in, HM_NOTE_H, 0), U->state, "MATCHES", U->error);
		else if (!nm) UI_TextBox(RCutTop(&in, 40, 0), TBody(12, COL_FG_DIM), HA_LEFT, VA_MIDDLE, "Nothing booked yet.");
		for (i = 0; i < nm; i++) Draw_MatchRow(RCutTop(&in, HM_ROW_H, 6), &games[i], HIT_UPC0 + i);
		PopAlpha(so);
	}
	UI_ClipEnd();
	hm_scroll.max = max(0.0f, in.y - top - view.h);
	if (hm_scroll.max - hm_scroll.pos > 1)   // more under it: its foot fading into the panel
		UI_PicTint(Rect(panel.x + 1, panel.y + panel.h - 60, panel.w - 1, 60), "ramp", COL_BAND, 1.0f);
	PopAlpha(o);
}

static void Draw_Home(float dt)
{
	float m = max(48.0f, CW * 0.06f), y, e = Hm_In(0.15f + 4 * HM_IN_STEP);   // (e: the news after the copy's lines)
	Import_FirstRun();   // (signed in the first time, landing here: the import of an old ezQuake offered, once)
	Draw_HomeGround(Hm_In(0));
	Draw_Embers(Rect(0, 0, CW, CH), HM_EMBERS, Hm_In(0.1f));
	y = Draw_HomeCopy(m, BAR_H + 70);
	Draw_NewsCard(m - HM_IN_SLIDE * (1 - e), y + 40, min((float)HM_COPY_W, CW * 0.4f), e);
	Draw_HomePanel(dt);
}

static void Home_Prefetch(void)
{
	UI_Preload("home-bg");
	QWL_API_Tournaments(&hm_tourns);
}

static qbool Home_Click(int id)
{
	if (id == HIT_LIVE_ALL || (id >= HIT_LIVE0 && id <= HIT_LIVE_LAST)) Page_Go(TAB_ACTIVE);
	else if (id == HIT_TOUR_ALL) Page_Go(TAB_TOURN);
	else if (id >= HIT_TOUR0 && id <= HIT_TOUR_LAST) Tournament_Open(hm_tour_slug[id - HIT_TOUR0], TOUR_TAB_INFO);
	else if (id == HIT_UPC_ALL || (id >= HIT_UPC0 && id <= HIT_UPC_LAST)) Page_Go(TAB_SCHEDULE);   // the schedule, here
	else return false;
	return true;
}

static void Home_Persist(qwl_persist_t *p)
{
	PERSIST(p, hm_scroll);
	News_Persist(p);
}

static const char *Home_Hint(void)
{
	return "CLICK  open      ~  console";
}

const qwl_page_t page_home = { .draw = Draw_Home, .click = Home_Click, .prefetch = Home_Prefetch, .persist = Home_Persist,
                               .scroll = &hm_scroll, .command = News_Command, .hint = Home_Hint };   // (its notes: the screen's, over any page)

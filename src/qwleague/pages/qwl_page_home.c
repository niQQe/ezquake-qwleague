/*
QWLeague screen — HOME: the start page. The season's art over most of the
screen, embers rising from its foot; top left, the season: a line in the
accent, its headline, which season, a few words on it; down the right, a
dark panel the page's height with what's on (after Overwatch's): the games
live now, the tournaments, the matches to come; under the copy, what's new
(qwl_page_home_news.c). Nothing over the art's middle.
*/

#include "qwl_menu.h"
#include "qwl_match.h"

#define HM_LIVE      3        // games live now, at most...
#define HM_MATCHES   7        // ...the matches to come, at most
#define HM_TOURS     4        // ...the tournaments (up_tourneys)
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
#define HM_EMBERS    56       // embers rising from the foot...
#define HM_EMBER_T   7.0f     // ...each taking about this long (its own pace) to rise...
#define HM_EMBER_UP  0.85f    // ...this far up the screen at most, fading out as it goes
#define HM_HEX_EMBER 0xff8a3c
#define HM_HEX_EMBER_HOT 0xffd8a0
#define HM_IN_T      0.55f    // the copy arriving: each line over this...
#define HM_IN_STEP   0.08f    // ...one after another...
#define HM_IN_SLIDE  36       // ...from this far left
#define HM_COPY_W    480      // the copy this wide at most
#define HM_HEAD_PX   64       // its headline this big
#define HM_PANEL_W   400      // the panel down the right: this wide at most (of the width: HM_PANEL_SHARE)...
#define HM_PANEL_SHARE 0.3f
#define HM_PANEL_FEATHER 180  // ...its edge feathered into the art over this...
#define HM_PAD       24       // ...what's in it this far in
#define HM_HEX_PANEL QWL_HEX_BAND
#define HM_LIVE_H    100      // a game live now: a tile this tall (a tournament's: HM_TOUR_H)...
#define HM_TOUR_H    88
#define HM_HEAD_H    30       // a section's head
#define HM_ROW_H     46       // ...a match to come: a row this tall
#define HM_HEX_ROW   0x15171d
#define HM_HEX_ROW_HOT 0x1f222b
#define HM_DIM       0x9a9aa2  // a tile's art dimmed to this (the pointer on it: as it is)
#define HM_SEC_GAP   26       // its sections this far apart

// The season, as the copy says it (for now: the website has no season's copy to fetch).
static const char *const hm_kicker = "NEW SEASON  -  NOW LIVE";
static const char *const hm_headline = "FIRE AT WILL";
static const char *const hm_season = "SEASON 2";
static const char *const hm_blurb =
	"A fresh ranked ladder in 1on1, 2on2 and 4on4. New maps join the pool, the vote decides what's played, "
	"and every match earns runes toward this season's covers, frames and avatars. Climb before it ends.";

// The season's art, most of the screen (never stretched), its edges fading
// into the ground; shaded toward the top left, under the copy.
static void Draw_HomeGround(float e)
{
	float w = max((float)CW, CH * HM_BG_ASPECT) * HM_BG_SCALE, h = w / HM_BG_ASPECT;
	qwl_rect_t art = Rect((CW - w) / 2, (CH - h) / 2, w, h);
	float fx = w * HM_BG_FADE, fy = h * HM_BG_FADE;
	UI_Fill(Rect(0, 0, CW, CH), COL_BG);
	UI_Pic(art, "home-bg", e);
	// its edges into the ground: left, right, top, foot
	UI_PicTint(Rect(art.x, art.y, fx, art.h), "hwash", COL_BG, 1.0f);
	UI_PicTint(Rect(art.x + art.w - fx, art.y, fx, art.h), "edge-glare-r", COL_BG, 1.0f);
	UI_PicSpin(Rect(art.x, art.y, art.w, fy), "ramp", (float)M_PI, COL_BG, 1.0f);
	UI_PicTint(Rect(art.x, art.y + art.h - fy, art.w, fy), "ramp", COL_BG, 1.0f);
	UI_PicTint(Rect(0, 0, CW * HM_SHADE_L, CH), "hwash", COL_BLACK, 0.7f * e);
}

// Embers rising from the foot: each at its own pace, swaying as it goes,
// flickering, fading out on the way up; every pass from a new place (and a
// new pace), their passes shuffled — the whole never repeats.
static void Draw_HomeEmbers(float e)
{
	float now = (float)UI_AnimTime();
	int i;
	UI_BlendAdd();
	for (i = 0; i < HM_EMBERS; i++) {
		float period = HM_EMBER_T * (0.6f + 0.8f * Hash01(i * 7 + 1)), ph = (now + period * Hash01(i * 13 + 2)) / period;
		int pass = (int)floor(ph), h = i * 97 + pass * 31;
		float u = ph - pass, rise = CH * HM_EMBER_UP * (0.45f + 0.55f * Hash01(h + 3));
		float x = CW * Hash01(h + 4) + CW * 0.03f * (float)sin(now * (0.6f + 0.9f * Hash01(h + 5)) + i) * u;
		float y = CH + 8 - rise * u, sz = 2.5f + 4.5f * Hash01(h + 6) * Hash01(h + 6);
		float life = (float)sin(M_PI * u) * (1 - u * 0.6f), flick = 0.7f + 0.3f * (float)sin(now * (9 + 7 * Hash01(h + 7)) + i * 3);
		float a = life * flick * e;
		if (a <= 0.01f) continue;
		UI_PicTint(RCentered(Rect(x, y, 0, 0), sz * 7, sz * 7), "glow-white", QWL_RGB(HM_HEX_EMBER, 255), 0.35f * a);   // its glow
		UI_PicTint(RCentered(Rect(x, y, 0, 0), sz * 1.6f, sz * 1.6f), "glow-white", QWL_RGB(HM_HEX_EMBER_HOT, 255), 0.9f * a);   // its spark
	}
	UI_BlendNormal();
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

// ---------------------------------------------------------------------------
// What's on (the panel on the right): tournaments, then scheduled matches.
// MOCK: the tournaments table stands in for /api/tournaments; the matches
// are the schedule's own (Up_Ahead, qwl_page_schedule.c).
// Times are offsets from "now" so the column always looks current.

typedef struct {
	const char *name, *format, *art;   // art: a picture, or a mode's id (PLAY's living art: its tile's)
	float aspect;             // its art's width over its height (a mode's: 0)
	int start_min;            // minutes from now (negative = running)
	int teams, slots;
} qwl_up_tourney_t;

static const qwl_up_tourney_t up_tourneys[] = {
	{ "QWL CUP #3",          "4ON4  -  DOUBLE ELIM", "land-feature-tournament", 1080 / 450.0f, 6 * 24 * 60 + 300, 12, 16 },
	{ "DUEL MASTERS WEEKLY", "1ON1  -  SINGLE ELIM", "1on1",                    0,             -35,              32, 32 },
	{ "2ON2 SPRING CUP",     "2ON2  -  SWISS",       "2on2",                    0,             5 * 60 + 20,      21, 32 },
	{ "AIM CHALLENGE #4",    "AIM  -  ROUND ROBIN",  "aim",                     0,             2 * 24 * 60 + 90,  9, 16 },
};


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
	Match_DrawModeArt(mi >= 0 ? Match_BaseOf(mi) : 0, r, Rect(r.x + r.w * 0.42f, r.y, r.w * 0.58f, r.h), t, !play || t <= 0);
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
	UI_GrowBegin(id, r);
	UI_Region(id, r);
	UI_Card(r, QWL_RGB(HM_HEX_ROW, 255));
	if (aspect > 0) UI_PicRoundedTintAt(r, Rect(r.x + (r.w - aw) / 2, r.y + (r.h - ah) / 2, aw, ah), art, HexMix(HM_DIM, HEX_WHITE, k), QWL_RADIUS_SOFT, 1.0f);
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
	UI_TextFit(r.x + 14, r.y + r.h - 34 - UI_CapHeight(tt), tt, r.w - 28 - (right ? 64 : 0), title);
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

// A tournament, as a tile: its art, its name, its format and when (or the
// round it's in, live), how full. (Its start an offset from now, on the hour
// or the half: the mock's.)
static void Draw_TourTile(qwl_rect_t r, const qwl_up_tourney_t *t, int id)
{
	qbool live = t->start_min <= 0;
	double when = floor(((double)time(NULL) + t->start_min * 60.0) / 1800) * 1800;
	Draw_Tile(r, t->art, t->aspect, live ? NULL : "SIGN UP", live, t->name,
	          va("%s  -  %s", t->format, live ? "ROUND OF 16" : UI_Upper(Hm_When(when))), va("%d/%d", t->teams, t->slots), id);
}

// A match to come, as a row: the two sides, when and what under them; live, lit in the accent.
static void Draw_MatchRow(qwl_rect_t r, const qwl_up_t *m, int id)
{
	qbool live = m->status == QWL_UP_LIVE;
	float k = UI_HoverK(id);
	qwl_text_t nt = THead(13, COL_WHITE), st = TLabel(8, live ? COL_ACCENT : COL_FG_2);
	const char *when = live ? "LIVE" : Hm_When(m->when);
	UI_GrowBegin(id, r);
	UI_Region(id, r);
	UI_Card(r, HexMix(HM_HEX_ROW, HM_HEX_ROW_HOT, k));
	UI_Fill(Rect(r.x, r.y, 3, r.h), live ? COL_ACCENT : Up_Bright(m, 0));   // its edge: a side's colour (live: the accent)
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
	float pw = min((float)HM_PANEL_W, CW * HM_PANEL_SHARE), e = Hm_In(0.1f), o, top;
	qwl_rect_t panel = Rect(CW - pw + 40 * (1 - e), BAR_H, pw, PAGE_BOTTOM - BAR_H), view = RInset(panel, HM_PAD), in, sec;
	int i, nt = min((int)(sizeof(up_tourneys) / sizeof(up_tourneys[0])), HM_TOURS), nm = Up_Ahead(games, HM_MATCHES);
	const qwl_lives_t *L = Live_Games();   // (ACTIVE GAMES': the examples on top with qwl_mock_live)
	const qwl_upcoming_t *U = Up_Feed();
	int n = min(L->count, HM_LIVE);
	UI_ScrollStep(&hm_scroll, dt);
	in = Rect(view.x, view.y - hm_scroll.pos, view.w, 100000);
	top = in.y;
	o = PushAlpha(e);
	UI_PicTint(Rect(panel.x - HM_PANEL_FEATHER, panel.y, HM_PANEL_FEATHER, panel.h), "edge-glare-r", QWL_RGB(HM_HEX_PANEL, 255), 1.0f);
	UI_Fill(panel, QWL_RGB(HM_HEX_PANEL, 255));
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
		for (i = 0; i < nt; i++) Draw_TourTile(RCutTop(&in, HM_TOUR_H, i == nt - 1 ? HM_SEC_GAP : 10), &up_tourneys[i], HIT_TOUR0 + i);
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
		UI_PicTint(Rect(panel.x + 1, panel.y + panel.h - 60, panel.w - 1, 60), "ramp", QWL_RGB(HM_HEX_PANEL, 255), 1.0f);
	PopAlpha(o);
}

static void Draw_Home(float dt)
{
	float m = max(48.0f, CW * 0.06f), y, e = Hm_In(0.15f + 4 * HM_IN_STEP);   // (e: the news after the copy's lines)
	Draw_HomeGround(Hm_In(0));
	Draw_HomeEmbers(Hm_In(0.1f));
	y = Draw_HomeCopy(m, BAR_H + 70);
	Draw_NewsCard(m - HM_IN_SLIDE * (1 - e), y + 40, min((float)HM_COPY_W, CW * 0.4f), e);
	Draw_HomePanel(dt);
}

static void Home_Prefetch(void)
{
	UI_Preload("home-bg");
}

static qbool Home_Click(int id)
{
	if (News_Click(id)) return true;
	if (id == HIT_LIVE_ALL || (id >= HIT_LIVE0 && id <= HIT_LIVE_LAST)) Page_Go(TAB_ACTIVE);
	else if (id == HIT_TOUR_ALL || (id >= HIT_TOUR0 && id <= HIT_TOUR_LAST)) { QWL_API_OpenSite("/tournaments"); UI_Sound(QWL_SND_TICK); }
	else if (id == HIT_UPC_ALL || (id >= HIT_UPC0 && id <= HIT_UPC_LAST)) Page_Go(TAB_SCHEDULE);   // the schedule, here
	else return false;
	return true;
}

static qbool Home_Key(int key, wchar unichar)
{
	return News_Key(key);
}

static void Home_Persist(qwl_persist_t *p)
{
	PERSIST(p, hm_scroll);
	News_Persist(p);
}

const qwl_page_t page_home = { .draw = Draw_Home, .click = Home_Click, .key = Home_Key, .prefetch = Home_Prefetch, .persist = Home_Persist,
                               .scroll = &hm_scroll, .overlay = Draw_NewsReader, .command = News_Command, .leave = News_Leave };

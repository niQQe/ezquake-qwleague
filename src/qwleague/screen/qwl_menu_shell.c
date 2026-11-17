/*
QWLeague screen — the shell: backdrop, top bar with PLAY, the sub-bar, the
queue box, the offline strip, footer hints.
*/

#include "qwl_match.h"
#include "qwl_host.h"

// The PLAY tab (tools/qwl_assets.py's TB_TAB_*; its corners a card's): over
// the band and under it by TB_TAB_OVER.
#define TB_TAB_W    260
#define TB_TAB_OVER 13
#define TB_TAB_H    (TB_H + 2 * TB_TAB_OVER)
#define TB_TAB_Y    (TB_Y - TB_TAB_OVER)

#define TB_HOME_WASH     0.16f   // the HOME block off its page: the accent washed over the bar this much (a nav cell's hover)...
#define TB_HOME_WASH_HOT 0.30f   // ...under the pointer this much (an open cell's)

#define TB_GAP_X  10                      // tab edge -> wing end (black between)
#define TB_WING_GLOW_W 240                // PLAY's light along each wing's end: this far out...
#define TB_WING_GLOW   0.30f              // ...this strong at the end (breathing a little over it)
#define TB_HOME_W SUBNAV_X                // the home block (the sub-bar starts at its edge)
#define NAV_PX    19                      // the nav's type
#define TB_AVATAR 40                      // your avatar on the bar, in a square cell the bar's height (even room round it)
#define TB_GEAR_W 62                      // the account cluster's cells: settings...
#define TB_CELL_W 58                      // ...the patch notes, the friends, the bell
#define TB_ICON   22                      // ...their icons (the friends' a little bigger)
#define TB_ICON_PALS 24
#define TB_NAV_END 30                     // the nav stops this short of PLAY's wing end and of the account cluster
#define PILL_H    15                      // a count on a button's shoulder: its pill, this tall at least as wide...
#define PILL_UP   19                      // ...its top this far over the cell's middle

typedef struct { const char *label, *brief; int tab; } qwl_nav_t;
// Your profile isn't in it: the avatar opens it (Draw_Account).
// The nav runs left to right from the home block across the left wing;
// whatever the wing can't hold carries on in the right wing, after PLAY,
// in the same order. `brief` is what a label shortens to when the right
// wing runs out of room too.
static const qwl_nav_t nav_items[] = {
	{ "LADDER", "LADDER", TAB_LADDER }, { "SHOP", "SHOP", TAB_SHOP },
	{ "CLANS", "CLANS", TAB_CLANS }, { "TOURNAMENTS", "TOURNEYS", TAB_TOURN }, { "ACTIVE GAMES", "ACTIVE", TAB_ACTIVE },
	{ "RECENT GAMES", "RECENT", TAB_RECENT }, { "SCHEDULE", "SCHEDULE", TAB_SCHEDULE }, { "CLIPS", "CLIPS", TAB_CLIPS },
};
#define NAV_GAP 40

// How many of the nav's first items the left wing holds within `room`.
static int NavLeftCount(float room)
{
	qwl_text_t t = THead(NAV_PX, COL_FG);
	float x = 0;
	int i, n = (int)(sizeof(nav_items) / sizeof(nav_items[0]));
	t.track = 0.06f;
	for (i = 0; i < n; i++) {
		x += (i ? NAV_GAP : 0) + UI_TextWidth(t, nav_items[i].label);
		if (x > room) return i;
	}
	return n;
}

// The ground (qwl_ground.c), under every page.
// A page's hole in the backdrop (SET UP MY QUAKE's live preview: the game
// under the screen showing through), asked for each frame it's wanted: the
// backdrop's drawn before the page, so it's last frame's.
TRANSIENT static qwl_rect_t bd_hole;
TRANSIENT static int bd_hole_frame = -10;

void Backdrop_Hole(qwl_rect_t r)
{
	bd_hole = r;
	bd_hole_frame = cls.framecount;
}

// The match's backdrop: after Overwatch's rank screen, a gradient dark at the
// top, lighter down, its sides lit (summary-ground), and the QWL mark huge
// and faint over it, cut by the screen's edges, settling in from a little
// bigger. In place of the ground while a view asks for it (Backdrop_Match).
#define BD_LOGO_H     2.6f    // the mark this tall (of the height), its middle this far down, this strong...
#define BD_LOGO_Y     0.5f
#define BD_LOGO_A     0.015f
#define BD_LOGO_FROM  1.12f   // ...settling in from this much bigger
#define BD_LOGO_ASPECT (52.0f / 58.0f)   // (logo-big: the mark's width over its height, tools/qwl_assets.py)
#define BD_MATCH_T    0.6f    // asked for, it comes in over the ground over this

TRANSIENT static int    bd_match_frame = -10;   // the frame a view last asked for the match's backdrop...
TRANSIENT static double bd_match_since;         // ...asking since (UI_Now)

void Draw_MatchBackdrop(float k)
{
	float e = EaseOutCubic(k), h = CH * BD_LOGO_H * (BD_LOGO_FROM + (1 - BD_LOGO_FROM) * e), w = h * BD_LOGO_ASPECT;
	if (k <= 0) return;
	UI_Pic(Rect(0, 0, CW, CH), "summary-ground", k);
	UI_PicTint(Rect((CW - w) / 2, CH * BD_LOGO_Y - h / 2, w, h), "logo-big", COL_FG, BD_LOGO_A * k);
}

void Backdrop_Match(void)
{
	if (cls.framecount - bd_match_frame > 1) bd_match_since = UI_Now();
	bd_match_frame = cls.framecount;
}

// How much of the match's backdrop is over the ground: asked for last frame,
// coming in since it was first asked; not, none (the ground straight back).
static float BD_MatchK(void)
{
	return cls.framecount - bd_match_frame > 1 ? 0 : ArriveIn((float)(UI_Now() - bd_match_since), 0, BD_MATCH_T);
}

void Draw_Backdrop(void)
{
	qwl_rect_t h = bd_hole, band[4];
	int i;
	if (cls.framecount - bd_hole_frame > 1 || h.w <= 0 || h.h <= 0) {
		Ground_Draw(false);
		Draw_MatchBackdrop(BD_MatchK());
		return;
	}
	band[0] = Rect(0, 0, CW, h.y);                          // above it
	band[1] = Rect(0, h.y + h.h, CW, CH - h.y - h.h);       // under it
	band[2] = Rect(0, h.y, h.x, h.h);                       // left of it
	band[3] = Rect(h.x + h.w, h.y, CW - h.x - h.w, h.h);    // right of it
	for (i = 0; i < 4; i++) {
		if (band[i].w <= 0 || band[i].h <= 0) continue;
		UI_ClipBegin(band[i]);
		Ground_Draw(false);
		UI_ClipEnd();
	}
}

// The backdrop again within `band` only (the ground under the top bar and the
// footer, over page content that scrolled beneath them).
void Draw_BackdropBand(qwl_rect_t band)
{
	UI_ClipBegin(band);
	Ground_Draw(false);   // (the bars' bands: never the hole's)
	Draw_MatchBackdrop(BD_MatchK());
	UI_ClipEnd();
}

// The backdrop again over content scrolled up under a floating bar: solid
// from y0 to y1, then less and less of it down to y2 — the content fading
// out as it nears the bar rather than cut at an edge (a gradient mask, drawn
// as strips of the ground at rising alpha, eased).
#define FADE_STRIPS 16
void Draw_BackdropFade(float y0, float y1, float y2)
{
	float step = (y2 - y1) / FADE_STRIPS, old;
	int i;
	Draw_BackdropBand(Rect(0, y0, CW, y1 - y0));
	for (i = 0; i < FADE_STRIPS; i++) {
		float u = 1 - (i + 0.5f) / FADE_STRIPS;
		old = PushAlpha(u * u * (3 - 2 * u));
		UI_ClipBegin(Rect(0, y1 + i * step, CW, step));
		Ground_Draw(true);   // (no black under it: faded, that would only darken what's under)
		UI_ClipEnd();
		PopAlpha(old);
	}
}

// One nav label, left edge at x, its cell reaching `pad` either side (so the
// cells of a group meet); returns its width. Under the pointer its cell
// fills with a soft wash of the accent; the open page's, stronger, an accent
// border along its foot.
static float Draw_NavLabel(const qwl_nav_t *it, const char *label, float x, float pad)
{
	qwl_text_t t = THead(NAV_PX, COL_FG);
	qbool active = (it->tab >= 0 && (int)tab == it->tab);
	float k = it->tab >= 0 ? UI_HoverK(HIT_TAB0 + it->tab) : 0, w, cx, cw;

	t.track = 0.06f;
	t.color = it->tab < 0 ? COL_FG_FAINT : (active || k > 0.5f) ? COL_WHITE : COL_FG;
	w = UI_TextWidth(t, label);
	cx = x - pad;   // its cell: the band's height, after Overwatch's
	cw = w + 2 * pad;
	UI_NavCell(Rect(cx, TB_Y, cw, TB_H), HIT_TAB0 + it->tab, active, k);
	UI_TextBox(Rect(x, TB_Y, w, TB_H), t, HA_LEFT, VA_MIDDLE, label);
	if (it->tab >= 0) {
		UI_Region(HIT_TAB0 + it->tab, Rect(cx, TB_Y, cw, TB_H));
	}
	return w;
}

// A group of nav labels within [x0, x1], pressed to x1 (`to_end`) or x0. Out
// of room it tightens, then takes the brief labels, then tightens more,
// then drops from its far end. Returns where its last label's text ends.
static float Draw_NavGroup(const qwl_nav_t *items, int n, float x0, float x1, qbool to_end)
{
	qwl_text_t t = THead(NAV_PX, COL_FG);
	float room = x1 - x0, gap = NAV_GAP, total = 0, x;
	qbool brief = false;
	int i;
	t.track = 0.06f;
	for (;;) {
		total = 0;
		for (i = 0; i < n; i++) total += UI_TextWidth(t, brief ? items[i].brief : items[i].label);
		if (total + gap * (n - 1) <= room || n <= 1) break;
		if (gap > 22) gap -= 2;
		else if (!brief) { brief = true; gap = 28; }
		else if (gap > 14) gap -= 2;
		else n--;
	}
	x = to_end ? x1 - total - gap * (n - 1) : x0;
	for (i = 0; i < n; i++) {
		const char *label = brief ? items[i].brief : items[i].label;
		x += Draw_NavLabel(&items[i], label, x, gap / 2) + gap;
	}
	return x - gap;
}

// A count on a button's shoulder (over 9: 9+), in a pill of colour c.
static void Draw_CountPill(qwl_rect_t cell, int n, color_t c)
{
	qwl_text_t t = TLabel(8, COL_WHITE);
	const char *s = n > 9 ? "9+" : va("%d", n);
	float w = UI_TextWidth(t, s) + 8;
	qwl_rect_t b = Rect(cell.x + cell.w / 2, cell.y + cell.h / 2 - PILL_UP, max((float)PILL_H, w), PILL_H);
	UI_NineSliceTint(b, PILL_H / 2.0f, "rr-white", c, 1.0f);
	UI_TextBox(b, t, HA_CENTER, VA_MIDDLE, s);
}

// The account cluster, laid right to left from the bar's right edge:
// settings, the avatar, the patch notes, the friends, then the bell, each in
// a cell on the bar itself. Each a nav cell like the nav's labels (the wash
// under the pointer, the flash as it's pressed, the open one's filled, its
// border growing along its foot). Returns where it begins.
static float Draw_Account(void)
{
	qwl_rect_t row = Rect(0, TB_Y, CW, TB_H);
	qwl_rect_t gear = RCutRight(&row, TB_GEAR_W, 0), av = RCutRight(&row, TB_H, 0), notes = RCutRight(&row, TB_CELL_W, 0), pals = RCutRight(&row, TB_CELL_W, 0), bell = RCutRight(&row, TB_CELL_W, 0);
	qbool on;
	int n;

	on = tab == TAB_SETTINGS || tab == TAB_SETUP;
	UI_NavCell(gear, HIT_SETTINGS, on, UI_HoverK(HIT_SETTINGS));
	UI_Pic(RCentered(gear, TB_ICON, TB_ICON), "icon-gear", on || UI_Hover() == HIT_SETTINGS ? 1.0f : 0.75f);
	UI_Region(HIT_SETTINGS, gear);

	// the avatar: your profile (it has no place in the nav)
	on = tab == TAB_PROFILE;
	UI_NavCell(av, HIT_TAB0 + TAB_PROFILE, on, UI_HoverK(HIT_TAB0 + TAB_PROFILE));
	UI_Avatar(RCentered(av, TB_AVATAR, TB_AVATAR), Me_Now()->avatar_id, 1.0f);   // yours, as you wear it
	UI_Region(HIT_TAB0 + TAB_PROFILE, av);

	// the patch notes (up over any page), how many updates you haven't read on its shoulder
	on = News_IsOpen();
	UI_NavCell(notes, HIT_PATCHNOTES, on, UI_HoverK(HIT_PATCHNOTES));
	UI_Pic(RCentered(notes, TB_ICON, TB_ICON), "icon-changelog", on || UI_Hover() == HIT_PATCHNOTES ? 1.0f : 0.85f);
	if ((n = News_Unread()) > 0) Draw_CountPill(notes, n, COL_ACCENT);
	if (UI_Hover() == HIT_PATCHNOTES) UI_Tooltip("PATCH NOTES");
	UI_Region(HIT_PATCHNOTES, notes);

	// friends (their panel open: the open one): on its shoulder your messages
	// unread, else how many ask to be, in the accent; else how many are on, in green
	on = Friends_IsOpen();
	UI_NavCell(pals, HIT_FRIENDS, on, UI_HoverK(HIT_FRIENDS));
	UI_Pic(RCentered(pals, TB_ICON_PALS, TB_ICON_PALS), "icon-friends", on || UI_Hover() == HIT_FRIENDS ? 1.0f : 0.85f);
	if ((n = Chat_UnreadAll()) > 0) Draw_CountPill(pals, n, COL_ACCENT);   // (messages first: someone's waiting on you)
	else if ((n = Friends_Asking()) > 0) Draw_CountPill(pals, n, COL_ACCENT);
	else if ((n = Friends_Online()) > 0) Draw_CountPill(pals, n, COL_WIN_DEEP);
	UI_Region(HIT_FRIENDS, pals);

	// notifications: the bell (its panel open: the open one), how many are unread on its shoulder
	on = Notify_IsOpen();
	UI_NavCell(bell, HIT_BELL, on, UI_HoverK(HIT_BELL));
	UI_Pic(RCentered(bell, TB_ICON, TB_ICON), "icon-bell", on || UI_Hover() == HIT_BELL ? 1.0f : 0.85f);
	if ((n = Notify_Unread()) > 0) Draw_CountPill(bell, n, COL_ACCENT);
	UI_Region(HIT_BELL, bell);
	return bell.x;
}

#define SPIN_TURN    1.1     // the spinner: seconds its blades take round...
#define SPIN_TRI     2.6     // ...its triangle, the other way
// What's being entered (ENTERING LOBBY, ENTERING GAME) in caps, the spinner
// beside it, centred in band (cut to it), dx off its middle: the ready
// modal's, the join modal's.
void Draw_Entering(qwl_rect_t band, const char *what, float dx)
{
	qwl_text_t m = THead(QWL_ENTER_PX, COL_WHITE);
	const float gap = 22;
	float tw, x;
	m.track = QWL_ENTER_TRACK;
	tw = UI_TextWidth(m, what);
	x = band.x + band.w / 2 - (tw + gap + 2 * QWL_SPIN_R) / 2 + dx;
	UI_ClipBegin(band);
	UI_TextBox(Rect(x, band.y, tw, band.h), m, HA_LEFT, VA_MIDDLE, what);
	Draw_Spinner(x + tw + gap + QWL_SPIN_R, band.y + band.h / 2, QWL_SPIN_R);
	UI_ClipEnd();
}

// The spinner (three blades round a triangle turning the other way,
// breathing), r its radius, centred at (cx, cy).
void Draw_Spinner(float cx, float cy, float r)
{
	Draw_SpinnerTint(cx, cy, r, COL_WHITE);
}

void Draw_SpinnerTint(float cx, float cy, float r, color_t tint)
{
	double t = UI_AnimTime();
	float breathe = 0.86f + 0.14f * (float)sin(t * 3.1);
	UI_PicSpin(RCentered(Rect(cx, cy, 0, 0), 2 * r, 2 * r), "spin-blades", (float)(fmod(t / SPIN_TURN, 1.0) * 2 * M_PI), tint, 1.0f);
	UI_PicSpin(RCentered(Rect(cx, cy, 0, 0), r * breathe, r * breathe), "spin-tri", (float)(-fmod(t / SPIN_TRI, 1.0) * 2 * M_PI), tint, 0.9f);
}

// PLAY while you're in your match (on its server or not): not a search — IN
// MATCH, still; off its server, REJOIN, a red dot breathing beside it.
#define IM_DOT       7       // the red dot's radius
static void Draw_PlayInMatch(qwl_rect_t plate)
{
	qbool off = Match_RejoinLeft() >= 0;
	const char *what = off ? "REJOIN" : "IN MATCH";
	qwl_text_t t = THead(34, COL_WHITE);
	float pulse = 0.5f + 0.5f * (float)sin(UI_AnimTime() * 7.0), tw, x, cy = plate.y + plate.h / 2 - 2;
	color_t dot = COL_LOSS;
	t.track = 0.06f;
	if (!off) {
		UI_TextBox(Rect(plate.x, plate.y, plate.w, plate.h - 4), t, HA_CENTER, VA_MIDDLE, what);
		return;
	}
	tw = UI_TextWidth(t, what);
	x = plate.x + plate.w / 2 - (tw + IM_DOT * 2 + 14) / 2;
	UI_BlendAdd();
	UI_PicTint(RCentered(Rect(x + IM_DOT, cy, 0, 0), IM_DOT * 6, IM_DOT * 6), "glow-white", dot, 0.25f + 0.45f * pulse);   // its glow, breathing
	UI_BlendNormal();
	UI_Circle(x + IM_DOT, cy, IM_DOT * (0.8f + 0.2f * pulse), dot);
	UI_TextBox(Rect(x + IM_DOT * 2 + 14, plate.y, tw, plate.h - 4), t, HA_LEFT, VA_MIDDLE, what);
}

// PLAY while you're in a queue: the spinner in its middle, its light going
// out across the tab in soft rings, one after another, cut to the tab. Over
// its drifting facets. (How long you've waited is the queue box's to say.)
#define SPIN_RINGS   3       // its light: rings going out at once...
#define SPIN_RING_T  1.8     // ...each taking this long to cross the tab...
#define SPIN_RING_A  0.22f   // ...this bright as it sets off
static void Draw_PlayQueueing(qwl_rect_t plate)
{
	float cx = plate.x + plate.w / 2, cy = plate.y + plate.h / 2, reach = plate.w * 1.1f;
	int i;

	// the light going out
	UI_ClipBegin(plate);
	UI_BlendAdd();
	for (i = 0; i < SPIN_RINGS; i++) {
		float u = (float)fmod(UI_AnimTime() / SPIN_RING_T + (double)i / SPIN_RINGS, 1.0), d = QWL_SPIN_R * 2 + reach * EaseOutCubic(u);
		float a = Clamp01(u / 0.2f) * (1 - u) * (1 - u);   // in from nothing, out to nothing: no ring starts or ends with a blink
		UI_Pic(RCentered(Rect(cx, cy, 0, 0), d, d), "ring-soft", SPIN_RING_A * a);
	}
	UI_BlendNormal();
	UI_ClipEnd();

	Draw_Spinner(cx, cy, QWL_SPIN_R);
}

// The band's rows, on the screen's pixels: the black strip over it, the black
// between its wings and the wings themselves meet it exactly (a fill is
// pixel-snapped, a picture drawn where it falls: laid at a fraction they leave
// a row of the ground between them).
static qwl_rect_t BarBand(void)
{
	return UI_SnapRect(Rect(0, TB_Y, CW, TB_H));
}

// Facets drifting up through `r` (cut to it): a lattice of
// triangles `rows` to its height, rising `rise` units a second without end,
// each faintly lit (`base`) and now and then flaring (to `flare`) and fading
// on its own time (shuffled: none in step, nothing travelling round it).
// White light, added over what's there: PLAY's while you're in a queue.
static void Draw_FacetDrift(qwl_rect_t r, float rows, float rise_v, float base, float flare)
{
	double now = UI_AnimTime();
	float rh = r.h / rows, side = rh / TRI_H;   // a row's height, a triangle's side
	float rise = (float)fmod(now * rise_v, (double)rh);
	int row0 = (int)floor(now * rise_v / rh);   // rows risen so far: a row's own number is j - row0, kept as it goes up
	int cols = (int)(r.w / side) + 3, j, i, up;
	UI_ClipBegin(r);
	UI_BlendAdd();
	for (j = -1; j <= (int)rows + 1; j++) {
		float y = r.y + r.h - (j + 1) * rh - rise;   // from the foot up
		int jw = j - row0;
		for (i = -1; i < cols; i++) {
			for (up = 0; up < 2; up++) {
				float x = r.x + i * side + (up ? 0 : side * 0.5f) - ((jw & 1) ? side * 0.5f : 0);
				float ph = Hash01(jw * 977 + i * 31 + up), period = 2.0f + 2.5f * Hash01(jw * 131 + i * 7 + up + 5000);
				float wave = (float)sin(2 * M_PI * (now / period + ph));
				float k = base + flare * (float)pow(max(0.0f, wave), 6.0);   // a brief flare, then nothing a while
				UI_PicTint(Rect(x, y, side, rh), up ? "facet-up" : "facet-down", COL_WHITE, k);
			}
		}
	}
	UI_BlendNormal();
	UI_ClipEnd();
}

#define PRESS_GLOW_A   0.8f   // PLAY pressed: its light flaring round it this strongly (going out over UI_FLASH_S)
#define FOUND_FLASH_T  0.9f   // PLAY as a match is found: its flash of green going out over this...
#define FOUND_GLOW_A   0.9f   // ...this strong at first...
#define FOUND_BREATH_A 0.25f  // ...its light breathing after, this strong at most
#define SEARCH_ROWS   2.4f    // PLAY's while you're in a queue: the triangles' rows to its height...
#define SEARCH_RISE   9.0f    // ...drifting up this many units a second...
#define SEARCH_BASE   0.04f   // ...every triangle this faint...
#define SEARCH_FLARE  0.30f   // ...and at its flare this bright
#define CALL_COPIES   6       // PLAY calling (not on it, not searching): copies of its outline going out...
#define CALL_PERIOD   2.6     // ...each taking this long (seconds)...
#define CALL_MARGIN   46      // ...the aura sprite's margin round the tab (topbar-play-aura)...
#define CALL_GROW     0.6f    // ...growing this much as it goes...
#define CALL_GLOW_W   520     // ...and a glow round it all, this big
#define CALL_GLOW_H   240
#define PULSE_W       1.8     // the bar's slow pulse (the wings' warmth, the call's glow), radians a second
#define ARRIVE_T      0.7f    // arriving on PLAY: a flare out along the band over this

// What PLAY is doing now: on its page, searching (a queue), a match found,
// in your match; the pointer on it; the bar's slow pulse.
typedef struct { qbool here, hot, queued, found, ingame; float pulse; } qwl_playtab_t;

// The band: two flat wings, ending square and sharp either side of the black
// the tab stands in (that black under the wings' ends: nothing shows
// between); the wings' ends warm with PLAY's light, the accent rising along
// each towards it.
static void MainBar_Band(float wing_l, float wing_r, float pulse)
{
	qwl_rect_t band = BarBand();
	UI_Fill(Rect(wing_l - 1, band.y, wing_r - wing_l + 2, band.h), COL_BLACK);
	UI_Pic(Rect(0, band.y, wing_l, band.h), "topbar-band", 1.0f);
	UI_Pic(Rect(wing_r, band.y, CW - wing_r, band.h), "topbar-band", 1.0f);
	UI_PicTint(Rect(wing_l - TB_WING_GLOW_W, band.y, TB_WING_GLOW_W, band.h), "ramp-x", COL_ACCENT, TB_WING_GLOW + 0.06f * pulse);
	UI_PicTint(Rect(wing_r, band.y, TB_WING_GLOW_W, band.h), "ramp-x-r", COL_ACCENT, TB_WING_GLOW + 0.06f * pulse);
}

// The home block: HOME open, the clear accent; elsewhere the bar with a wash
// of it, as a nav cell under the pointer (stronger under it: an open
// cell's); the QWL mark on it, as the way home.
#define TB_MARK_H 32
static void MainBar_Home(void)
{
	float mw = TB_MARK_H * 396.0f / 416.0f;   // (logo-mark-white's aspect)
	if (tab == TAB_HOME) UI_Pic(Rect(0, TB_Y, TB_HOME_W, TB_H), "topbar-home", 1.0f);
	else {
		float k = UI_HoverK(HIT_HOME);
		UI_Fill(Rect(0, TB_Y, TB_HOME_W, TB_H), QWL_RGB(QWL_HEX_ACCENT, (int)(255 * (TB_HOME_WASH + (TB_HOME_WASH_HOT - TB_HOME_WASH) * k))));
	}
	UI_Pic(Rect(TB_HOME_W / 2 - mw / 2, TB_Y + TB_H / 2 - TB_MARK_H / 2, mw, TB_MARK_H), "logo-mark-white", 1.0f);
	UI_Region(HIT_HOME, Rect(0, TB_Y, TB_HOME_W, TB_H));
}

// PLAY calling, while you're neither on it nor searching: its light radiating
// sideways along the band (like Overwatch's) — copies of its blurred outline
// growing outward from its centre and fading, each softer than the spacing
// between them, so it reads as one continuous outflow; a steady core so the
// edge never goes dark between copies, and a glow round it all.
static void MainBar_Call(qwl_rect_t tabr, const qwl_playtab_t *P)
{
	const float aw = TB_TAB_W + 2 * CALL_MARGIN, ah = TB_TAB_H + 2 * CALL_MARGIN;   // the sprite, its margin and all
	float tcx = tabr.x + tabr.w / 2, tcy = tabr.y + tabr.h / 2;
	double t = UI_AnimTime();
	int k;
	for (k = 0; k < CALL_COPIES; k++) {
		float u = (float)fmod(t / CALL_PERIOD + (double)k / CALL_COPIES, 1.0);
		float sc = 1.0f + CALL_GROW * u;
		float a = 0.75f * (float)pow(1.0 - u, 1.5) * (float)min(1.0, u * 4.0);
		if (P->hot) a *= 1.35f;
		UI_Pic(Rect(tcx - aw * sc / 2, tcy - ah * sc / 2, aw * sc, ah * sc), "topbar-play-aura", a);
	}
	UI_Pic(Rect(tcx - aw / 2, tcy - ah / 2, aw, ah), "topbar-play-aura", P->hot ? 0.7f : 0.5f);
	UI_Pic(Rect(tcx - CALL_GLOW_W / 2, tcy - CALL_GLOW_H / 2, CALL_GLOW_W, CALL_GLOW_H), "glow-accent", 0.2f + 0.15f * P->pulse + (P->hot ? 0.15f : 0.0f));
}

// The tab's plate as PLAY is: a match found, a flash of green off it as it
// lights, then its light breathing till the ready modal's up; in your match,
// lit and still; searching, lit (a match found: green), facets drifting up
// inside it; on its page, its colour quieter; else plain, lit under the
// pointer. Pressed, it flashes as a nav cell does, filled white cooling to
// the hot accent, its light flaring round it; arriving on its page, a flare
// runs out along the band from it, both ways, and fades.
static void MainBar_Plate(qwl_rect_t tabr, const qwl_playtab_t *P)
{
	float cx = tabr.x + tabr.w / 2;
	if (P->found && Match_FoundAge() >= 0) {
		float u = Clamp01(Match_FoundAge() / FOUND_FLASH_T), a = (1 - u) * (1 - u), k = EaseOutCubic(u);
		UI_BlendAdd();
		UI_PicTint(RCentered(tabr, tabr.w * (1.3f + 1.4f * k), tabr.h * (1.8f + 2.6f * k)), "glow-white", COL_WIN, FOUND_GLOW_A * a + FOUND_BREATH_A * (0.5f + 0.5f * (float)sin(UI_AnimTime() * 5)));
		UI_BlendNormal();
	}
	if (P->ingame) UI_Plate(tabr, "topbar-play-hot", 1.0f);
	else if (P->queued) {
		UI_Plate(tabr, P->found ? "topbar-play-found" : "topbar-play-hot", 1.0f);
		Draw_FacetDrift(tabr, SEARCH_ROWS, SEARCH_RISE, SEARCH_BASE, SEARCH_FLARE);
	}
	else if (P->here) UI_PlateTint(tabr, "topbar-play", COL_SUBDUED, 1.0f);   // where you are: its colour quieter, still solid
	else {
		UI_Plate(tabr, "topbar-play", 1.0f);
		if (P->hot) UI_Plate(tabr, "topbar-play-hot", 1.0f);   // (lit over it: still loading, the plain one shows)
	}
	{   // pressed (the word stays on it)
		float u = Clamp01(UI_FlashSince(HIT_TAB0 + TAB_PLAY) / UI_FLASH_S);
		if (u < 1) {
			float e = 1 - (1 - u) * (1 - u);
			color_t c = UI_FlashColor(e);
			UI_BlendAdd();
			UI_PicTint(RCentered(tabr, tabr.w * (1.3f + 0.5f * e), tabr.h * (2.0f + 1.0f * e)), "glow-white", c, PRESS_GLOW_A * (1 - e));
			UI_BlendNormal();
			UI_NineSliceTint(tabr, QWL_RADIUS_SOFT, "rr-white", c, 1 - e);
		}
	}
	if (P->here) {   // arriving
		float u = Clamp01(PageClock() / ARRIVE_T), w = CW * (0.15f + 0.85f * EaseOutCubic(u)), a = (1 - u) * (1 - u);
		if (a > 0.01f) {
			UI_BlendAdd();
			UI_PicTint(Rect(cx - w / 2, TB_Y + TB_H - 14, w, 28), "glow-white", COL_ACCENT_HOT, 0.9f * a);
			UI_PicTint(Rect(cx - w * 0.35f, TB_Y - 6, w * 0.7f, TB_H + 12), "glow-white", COL_ACCENT, 0.35f * a);
			UI_BlendNormal();
		}
	}
}

// What's on the tab: MATCH FOUND (white as it lights, cooling), IN MATCH /
// REJOIN, the search's spinner, else PLAY.
static void MainBar_Word(qwl_rect_t tabr, const qwl_playtab_t *P)
{
	if (P->found && Match_FoundAge() >= 0) {
		qwl_text_t t = THead(30, COL_WHITE);
		float u = Clamp01(Match_FoundAge() / FOUND_FLASH_T);
		UI_BlendAdd();
		UI_PicTint(RCentered(tabr, tabr.w * 1.1f, tabr.h * 1.4f), "glow-white", COL_WHITE, 0.8f * (1 - u) * (1 - u));
		UI_BlendNormal();
		t.track = 0.06f;
		UI_TextBox(Rect(tabr.x, tabr.y, tabr.w, tabr.h - 4), t, HA_CENTER, VA_MIDDLE, "MATCH FOUND");
	}
	else if (P->ingame) Draw_PlayInMatch(tabr);
	else if (P->queued) Draw_PlayQueueing(tabr);   // searching: what's happening and the time, in PLAY's place
	else {
		qwl_text_t t = THead(46, COL_WHITE);
		t.track = 0.04f;
		UI_TextBox(Rect(tabr.x, tabr.y, tabr.w, tabr.h - 4), t, HA_CENTER, VA_MIDDLE, "PLAY");
	}
}

/*
Top bar, after Overwatch's: a black strip, then a flat dark band in two
wings, ending square and sharp either side of the black the PLAY tab stands
in, the tab over and under the band (its corners a card's). Home block at the
far left, nav in the left wing, account cluster in the right wing with the
avatar and settings flush to the edge. The tab is baked (tools/qwl_assets.py
"top bar"); its size is mirrored by the TB_* constants. `in`: seconds since
the nav came (back) up; it fades in.
*/
static void Draw_MainBar(float in)
{
	float cx = CW / 2;
	qwl_rect_t tabr = Rect(cx - TB_TAB_W / 2, TB_TAB_Y, TB_TAB_W, TB_TAB_H);
	float wing_l = UI_SnapX(cx - TB_TAB_W / 2 - TB_GAP_X);   // the left wing ends here...
	float wing_r = UI_SnapX(cx + TB_TAB_W / 2 + TB_GAP_X);   // ...the right one starts here (on pixels: they meet the black exactly)
	int navs = (int)(sizeof(nav_items) / sizeof(nav_items[0])), nav_split;   // the nav items the left wing holds; the rest go right
	float cluster_x, old, left_end;
	qwl_playtab_t P;
	P.here = tab == TAB_PLAY;
	P.hot = UI_Hover() == HIT_TAB0 + TAB_PLAY;
	P.queued = Match_QueueState() != Q_IDLE;                                   // in a queue: PLAY works, on every page
	P.ingame = Match_QueueState() == Q_INGAME;                                 // ...in your match: not searching, the spinner's not its
	P.found = P.queued && !P.ingame && Match_QueueState() != Q_SEARCHING;      // ...a match found, on its way to it (the ready check, the lobby): lit green
	P.pulse = 0.5f + 0.5f * (float)sin(UI_AnimTime() * PULSE_W);

	MainBar_Band(wing_l, wing_r, P.pulse);
	UI_Preload("topbar-play-hot");   // (the lit plate loading ahead of the first hover: it never shows black)
	UI_Preload("topbar-play-found");
	MainBar_Home();
	cluster_x = Draw_Account();
	old = PushAlpha(EaseOutCubic(Clamp01(in / 0.3f)));

	// the nav from the home block across the left wing, as far as it goes
	nav_split = NavLeftCount(wing_l - TB_NAV_END - (TB_HOME_W + NAV_GAP / 2));
	left_end = Draw_NavGroup(nav_items, nav_split, TB_HOME_W + NAV_GAP / 2, wing_l - TB_NAV_END, false);   // the first cell starts where the home block ends

	// PLAY: its call, its plate, the word on it
	if (!P.here && !P.queued) MainBar_Call(tabr, &P);
	MainBar_Plate(tabr, &P);
	MainBar_Word(tabr, &P);
	UI_Region(HIT_TAB0 + TAB_PLAY, tabr);

	// the rest of it after the PLAY tab, up to the account cluster: its first
	// label as far from PLAY as the left wing's last (PLAY in the middle of them)
	if (nav_split < navs)
		Draw_NavGroup(nav_items + nav_split, navs - nav_split, wing_r + max((float)TB_NAV_END, wing_l - left_end), cluster_x - TB_NAV_END, false);
	PopAlpha(old);
}

// Whether a page's tabs show now: a page may have none for the view it's on
// (its first label NULL).
qbool NavTabs_Shown(const qwl_navtabs_t *tabs)
{
	return tabs && tabs->count > 0 && tabs->label(0);
}

// A page's tabs as they are now: their labels and glyphs; returns how many
// (up to 16, ending early at a NULL label).
static int NavTabsGather(const qwl_navtabs_t *tabs, const char **labels, const char **icons)
{
	int n = 0, most = min(tabs->count, 16);
	while (n < most && (labels[n] = tabs->label(n)) != NULL) {
		icons[n] = tabs->icon ? tabs->icon(n) : NULL;
		n++;
	}
	return n;
}

// A place stepped into (a page's topnav): its tabs hold the bar, one flat
// band, the nav and PLAY gone; the home block is the way back out. `in`:
// seconds since they arrived (they come in one after another).
static void Draw_OwnBar(const qwl_navtabs_t *own, float in)
{
	const char *labels[16], *icons[16];
	qbool back_hot = UI_Hover() == HIT_BACK;
	qwl_rect_t home = Rect(0, TB_Y, TB_HOME_W, TB_H);
	int n = NavTabsGather(own, labels, icons);

	UI_Pic(BarBand(), "topbar-band", 1.0f);
	UI_Pic(home, back_hot ? "topbar-home-hot" : "topbar-home", 1.0f);
	UI_PicTint(RCentered(ROffset(home, back_hot ? -2 : 0, 0), TB_ICON, TB_ICON), "icon-chevron-left", COL_WHITE, 1.0f);
	UI_Region(HIT_BACK, home);
	Draw_Account();
	UI_NavTabs(Rect(TB_HOME_W, TB_Y, 0, TB_H), NAV_PX, NAV_GAP / 2, labels, icons, n, own->selected ? own->selected() : 0, HIT_TOPNAV0, in);
}

// The queue, while you're in one, on every page: a box at the foot of the
// screen, in the middle (on PLAY where its hint sat). On top how long you've
// waited and what's happening, and while searching its button: CANCEL (a
// match found is the ready modal's, Ready_Draw; out of its stalled way in,
// RETURN to it). Under that every queue you're in, a row each, in its mode's
// colour: the box grows up as you add one. It rises in as you queue and
// sinks away as you leave. A series over with you still in its voice, the
// box stays for that minute: its time left and the voice's bar (LEAVE).
#define QB_W     400
#define QB_HEAD  60    // the time, the state, the button
#define QB_ROW   30    // a queue
#define QB_GAP   22    // above the footer
#define QB_VOICE 64    // your team's voice under it, while you're in a match (qwl_match_voice.c)
#define QB_PAD   20    // its content in from its sides
#define QB_RISE  14    // it rises in from this far down
#define QB_BTN_W 96    // its button...
#define QB_BTN_H 36
#define QB_BTN_R 16    // ...this far in from its right
#define QB_DOT   3.5f  // the live dot before what's happening
#define QB_MARK_W 4    // a queue's mark in its colour: this wide...
#define QB_MARK_H 14   // ...this tall
TRANSIENT static struct {
	float k;               // how far in
	double last;           // drawn then (UI_Now)
	qwl_qstate_t shown;    // what it says (kept while it sinks away)...
	double clock;          // ...the time it shows...
	int rows;              // ...and how many queues it lists
	qbool gg;              // ...or (idle) the series over, its voice's minute after
} qbox = { 0, 0, Q_IDLE, 0, 0, false };

// In the match, what the box says: off its server, to rejoin; on it, its game as KTX has it.
static const char *Qb_InGame(void)
{
	int mn, a, b;
	qwl_ktx_t ph = Match_GamePhase(&mn, &a, &b);
	if (Match_RejoinLeft() >= 0) return "LEFT  -  REJOIN";
	return ph == KTX_WARMUP ? "WARMUP" : ph == KTX_COUNTDOWN ? "COUNTDOWN" : ph == KTX_LIVE ? va("LIVE  -  %d MIN LEFT  -  %d : %d", mn, a, b) : "IN MATCH";
}

// While the server can't be reached: a strip over the footer saying so, that
// it's reconnecting (every fetch keeps trying at its pace) and TRY NOW; it
// rises in and sinks away once something gets an answer.
#define OFF_W    560    // the strip's width...
#define OFF_H    42     // ...height...
#define OFF_LIFT 12     // ...its gap above the footer
#define OFF_PAD  14     // ...inside it: its sides' margin...
#define OFF_ICON 20     // ...the emblem's size...
#define OFF_BTN  104    // ...TRY NOW's width...
#define OFF_SPIN 8      // ...the spinner's radius between the words...
#define OFF_GAP  14     // ...and the gaps round it
TRANSIENT static float off_k;   // its rise, 0..1 (the queue box stands on it)
TRANSIENT static qwl_rect_t qbox_r;   // the queue box as last drawn (h 0: not up)

// A search (or ready, or vote) the server turned down while you're on
// another page: a toast saying why (PLAY says it over its own bar).
TRANSIENT static char qb_said[128];   // the refusal last seen ("": none)

static void Queue_SayRefused(void)
{
	const char *err = Match_Error();
	if (!strcmp(err, qb_said)) return;
	strlcpy(qb_said, err, sizeof(qb_said));
	if (err[0] && tab != TAB_PLAY) Notify_Problem("Matchmaking failed", err);
}

// The queue box as it was last drawn (not up: none tall, at the page's foot).
qwl_rect_t QueueBox_Rect(void)
{
	return qbox_r.h > 0 ? qbox_r : Rect(CW / 2 - QB_W / 2, PAGE_BOTTOM, QB_W, 0);
}

// ...its top at rest with the queues you're in, without the voice row: what a page lays out against.
// Its height: its head, a row a queue, the voice's row.
static float QueueBox_H(int rows, qbool voice)
{
	return QB_HEAD + rows * QB_ROW + (rows ? 10 : 0) + (voice ? QB_VOICE : 0);
}

float QueueBox_RestTop(void)
{
	return PAGE_BOTTOM - QB_GAP - QueueBox_H(Match_QueueCount(), false);
}

void Draw_QueueBox(void)
{
	double now = UI_Now();
	qwl_qstate_t s = Match_QueueState();
	int n = Match_QueueCount(), i;
	qbool voice;
	float e, old, cap, h, gg = MatchVoice_Grace();   // (the series over, still in its voice: the minute left)
	qwl_rect_t r;
	color_t accent = Match_QueueColor(0);
	qwl_text_t tt = THead(30, COL_WHITE), kt = TLabel(10, accent), nt = TLabel(11, COL_WHITE);

	Queue_SayRefused();

	qbox.k = UI_Ease(qbox.k, s != Q_IDLE || gg >= 0 ? 1.0f : 0.0f, (float)bound(0, now - qbox.last, 0.1), 12.0f);
	qbox.last = now;
	if (s != Q_IDLE) { qbox.shown = s; qbox.gg = false; qbox.clock = Match_RejoinLeft() >= 0 ? Match_RejoinLeft() : Match_QueueClock(); qbox.rows = n; }
	else if (gg >= 0) { qbox.shown = Q_IDLE; qbox.gg = true; qbox.clock = gg; qbox.rows = 0; }
	qbox_r.h = 0;
	if (qbox.k < 0.01f || (qbox.shown == Q_IDLE && !qbox.gg)) return;
	e = EaseOutCubic(qbox.k);
	voice = MatchVoice_Shown() && (gg >= 0 || (qbox.shown == Q_INGAME && tab != TAB_PLAY));   // (PLAY in a match has it under your side)
	h = QueueBox_H(qbox.rows, voice);
	r = Rect(CW / 2 - QB_W / 2, PAGE_BOTTOM - QB_GAP - h + QB_RISE * (1 - e) - EaseOutCubic(off_k) * (OFF_H + OFF_LIFT), QB_W, h);   // (over the offline strip, while it's up)
	qbox_r = r;
	old = PushAlpha(e);
	UI_Drop(r, 18, 0.7f);
	UI_Box(r, COL_ROW);

	// the head: the time (found: left to ready up), what's happening, the button
	kt.track = 0.3f;
	nt.track = 0.25f;
	if (s == Q_INGAME && Match_RejoinLeft() >= 0) tt.color = COL_LOSS;   // left the match: the time to rejoin it, in red
	UI_TextBox(Rect(r.x + QB_PAD, r.y, 0, QB_HEAD), tt, HA_LEFT, VA_MIDDLE, FmtClock(qbox.clock));
	{
		float x = r.x + QB_PAD + UI_TextWidth(tt, "00:00") + 16, o, pk;
		qbool pinging = qbox.shown == Q_SEARCHING && Match_Pinging(&pk);   // (the search's first second or two: your ping to the servers)
		cap = UI_CapHeight(kt);
		o = PushAlpha(qbox.shown == Q_SEARCHING ? 0.45f + 0.55f * (0.5f + 0.5f * (float)sin(UI_AnimTime() * 4.2)) : 1.0f);
		UI_Circle(x + 3, r.y + QB_HEAD / 2 - cap / 2, QB_DOT, accent);   // live
		PopAlpha(o);
		UI_TextAt(x + 13, r.y + QB_HEAD / 2 - cap, kt, pinging ? "CHECKING PING"
		          : qbox.shown == Q_SEARCHING ? "SEARCHING" : qbox.shown == Q_FOUND ? "MATCH FOUND"
		          : qbox.shown == Q_READY ? "WAITING FOR OPPONENT" : qbox.shown == Q_INGAME ? Qb_InGame()
		          : qbox.shown == Q_IDLE ? "SERIES OVER" : "CONNECTING");
	}
	if (Match_SteppedAway()) UI_Button(HIT_QUEUE_ACT, Rect(r.x + r.w - QB_BTN_R - QB_BTN_W, r.y + (QB_HEAD - QB_BTN_H) / 2, QB_BTN_W, QB_BTN_H), BTN_PRIMARY, "RETURN", 0);   // back to the way in
	if (s == Q_SEARCHING) UI_Button(HIT_QUEUE_ACT, Rect(r.x + r.w - QB_BTN_R - QB_BTN_W, r.y + (QB_HEAD - QB_BTN_H) / 2, QB_BTN_W, QB_BTN_H), BTN_MUTED, "CANCEL", 0);   // found: the ready modal's
	if (s == Q_INGAME) {   // back to it: rejoin; in its warmup, ready; else resume
		int mn, a, b;
		qwl_ktx_t ph = Match_GamePhase(&mn, &a, &b);
		UI_Button(HIT_QUEUE_ACT, Rect(r.x + r.w - QB_BTN_R - QB_BTN_W, r.y + (QB_HEAD - QB_BTN_H) / 2, QB_BTN_W, QB_BTN_H), BTN_PRIMARY, !Match_OnServer() ? "REJOIN" : ph == KTX_WARMUP ? "READY" : "RESUME", 0);
	}

	// the queues, a row each: its mode's colour, its whole name
	if (qbox.rows) UI_HLine(r.x + QB_PAD, r.y + QB_HEAD, r.w - 2 * QB_PAD, COL_RULE_FAINT);
	for (i = 0; i < qbox.rows && i < n; i++) {
		float y = r.y + QB_HEAD + 5 + i * QB_ROW;
		UI_Card(Rect(r.x + QB_PAD, y + QB_ROW / 2 - QB_MARK_H / 2, QB_MARK_W, QB_MARK_H), Match_QueueColor(i));
		UI_TextBox(Rect(r.x + QB_PAD + 14, y, r.w - QB_PAD - 14 - QB_PAD, QB_ROW), nt, HA_LEFT, VA_MIDDLE, Match_QueueName(i));
	}
	if (voice) MatchVoice_Bar(Rect(r.x + 8, r.y + r.h - QB_VOICE + 2, r.w - 16, QB_VOICE - 10));
	PopAlpha(old);
}

// The top bar: the nav, or the open page's own tabs in its place (topnav).
TRANSIENT static const qwl_navtabs_t *tb_shown;   // whose tabs hold the bar (NULL: the nav)...
TRANSIENT static double tb_since;                 // ...since when

void Draw_TopBar(const qwl_navtabs_t *own)
{
	if (!NavTabs_Shown(own)) own = NULL;   // none for the view it's on: the nav
	if (own != tb_shown || tb_since == 0) { tb_shown = own; tb_since = UI_Now(); }
	UI_Fill(Rect(0, 0, CW, BarBand().y), COL_BLACK);   // the black strip over it, to the band's top exactly
	if (own) Draw_OwnBar(own, (float)(UI_Now() - tb_since));
	else Draw_MainBar((float)(UI_Now() - tb_since));
}

// The open page's own tabs (qwl_page_t.subnav) on the sub-bar: under the top
// bar, its left with the first nav cell's, the same for every page. When
// they change (another page's, or this one's), the band eases from the width it had to
// theirs (growing out from its left if there was none) and they arrive one
// after another.
#define SUBNAV_MORPH_S 0.32f
TRANSIENT static const qwl_navtabs_t *sn_shown;   // whose tabs the band holds
TRANSIENT static char   sn_first[48];             // ...the first of them, and how many (a page's own can change)
TRANSIENT static int    sn_n;
TRANSIENT static double sn_since;                 // when they arrived
TRANSIENT static float  sn_from_w, sn_band_w;     // the band's width then, and as last drawn

void Draw_SubNav(const qwl_navtabs_t *sn)
{
	const char *labels[16], *icons[16];
	int n;
	float u, px = 17, pad = 26, room = CW - 2 * TB_HOME_W;
	n = sn ? NavTabsGather(sn, labels, icons) : 0;
	if (sn != sn_shown || n != sn_n || (n && strcmp(labels[0], sn_first))) {   // another page's tabs, or this page's changed (its labels may be built afresh: by what they say)
		sn_from_w = sn_n ? sn_band_w : 0;
		sn_shown = sn;
		sn_n = n;
		strlcpy(sn_first, n ? labels[0] : "", sizeof(sn_first));
		sn_since = UI_Now();
	}
	if (!n) { sn_band_w = 0; return; }
	// many tabs: tighter, then smaller, until they fit (the nav does the same)
	while (UI_SubNavWidth(px, pad, labels, icons, n) > room && (pad > 12 || px > 13)) {
		if (pad > 12) pad -= 2;
		else px -= 1;
	}
	u = EaseOutCubic(Clamp01((float)(UI_Now() - sn_since) / SUBNAV_MORPH_S));
	sn_band_w = sn_from_w + (UI_SubNavWidth(px, pad, labels, icons, n) - sn_from_w) * u;
	UI_SubNav(Rect(TB_HOME_W, SUBNAV_Y, sn_band_w, SUBNAV_H), px, pad, labels, icons, n, sn->selected(), HIT_SUBNAV0, (float)(UI_Now() - sn_since));
}

// The offline strip (OFF_*): the emblem, CAN'T REACH QWLEAGUE, the spinner,
// Reconnecting..., TRY NOW on the right.
void Draw_OfflineStrip(float dt)
{
	const char *say = "CAN'T REACH QWLEAGUE";
	qwl_rect_t r, row;
	qwl_text_t h = TLabel(12, COL_WHITE), b = TBody(12, COL_FG_2);
	float old, sx;
	off_k = UI_Ease(off_k, QWL_API_Offline() ? 1.0f : 0.0f, dt, 8.0f);
	if (off_k < 0.01f) return;
	old = PushAlpha(off_k);
	h.track = 0.2f;
	r = Rect(CW / 2 - OFF_W / 2, PAGE_BOTTOM - OFF_LIFT - OFF_H + (1 - EaseOutCubic(off_k)) * (OFF_H + OFF_LIFT), OFF_W, OFF_H);
	UI_PicTint(RInsetXY(r, -40, -24), "glow-white", COL_LOSS, 0.14f);
	UI_Card(r, HexMix(QWL_HEX_LOSS, QWL_HEX_BG, 0.86f));
	row = RInsetXY(r, OFF_PAD, 0);
	UI_PicTint(RCentered(Rect(row.x + OFF_ICON / 2, row.y + row.h / 2, 0, 0), OFF_ICON, OFF_ICON), "icon-offline", COL_LOSS, 1.0f);
	UI_Button(Fetch_RetryId(), RInsetXY(RCutRight(&row, OFF_BTN, 0), 0, 7), BTN_MUTED, "TRY NOW", 0);
	row = RInsetXY(row, OFF_ICON + OFF_GAP, 0);
	UI_TextBox(row, h, HA_LEFT, VA_MIDDLE, say);
	sx = row.x + UI_TextWidth(h, say) + OFF_GAP + OFF_SPIN;
	Draw_Spinner(sx, row.y + row.h / 2, OFF_SPIN);
	UI_TextBox(Rect(sx + OFF_SPIN + OFF_GAP / 2, row.y, row.w, row.h), b, HA_LEFT, VA_MIDDLE, "Reconnecting...");
	PopAlpha(old);
}

// DISCONNECT while on your match's server: a first press asks (LEAVE
// MATCH?), a second within DC_SURE_S leaves — one stray click mid-match isn't
// a forfeit. Anywhere else, at once.
#define DC_SURE_S 3.0
TRANSIENT static double dc_asked;   // asked since (UI_Now; 0: not)

static qbool Footer_Asking(void)
{
	return dc_asked && UI_Now() - dc_asked < DC_SURE_S && Match_OnServer();
}

qbool Footer_Disconnect(void)
{
	if (!Match_OnServer() || Footer_Asking()) { dc_asked = 0; return true; }
	dc_asked = UI_Now();
	return false;
}

// In a game (SET UP MY QUAKE's own preview game isn't one): the footer offers
// the way back to it.
static qbool Footer_InGame(void)
{
	return cls.state >= ca_connected && !QWL_Host_PreviewMapName();
}

TRANSIENT static qbool foot_up;   // the footer up this frame (Footer_Update)

void Footer_Update(void)
{
	foot_up = Footer_InGame() || SysMsg_Check();
}

qbool Footer_Needed(void)
{
	return foot_up;
}

float Footer_H(void)
{
	return foot_up ? FOOT_H : 0;
}

void Draw_FooterHints(const char *hint)
{
	qwl_rect_t foot = Rect(40, PAGE_BOTTOM, CW - 80, FOOT_H), band = Rect(0, PAGE_BOTTOM, CW, FOOT_H), r = foot, dc, rs;
	qwl_text_t t = TBody(11, COL_FG_DIM), l = TLabel(8, COL_WIN), sv = TBody(11, COL_FG_2);
	qbool ingame = Footer_InGame(), said;
	float sw = 0, lw = 0, words = foot.x + foot.w;   // in a game: its words' widths; where the left's words must stop
	l.track = 0.3f;
	if (ingame) {   // the in-game block on the right, laid out first: the broadcast stops short of it
		dc = RCutRight(&r, 120, 8); rs = RCutRight(&r, 120, 18);
		sw = UI_TextWidth(sv, cls.servername);
		lw = UI_TextWidth(l, "IN GAME");
		words = r.x + r.w - sw - 12 - lw - 9 - 3 - 24;   // the dot's left edge, then air
	}
	// a ground of its own: scrolling pages pass under it
	UI_Fill(band, QWL_RGB(QWL_HEX_BAND, 235));
	UI_Pic(Rect(0, PAGE_BOTTOM, CW, 2), "line-fade", 0.6f);
	// the site's broadcast, while it's up, is the footer: all of it but the in-game block
	said = Draw_SystemMessage(band, foot.x, words);
	if (!said) UI_TextBox(foot, t, HA_LEFT, VA_MIDDLE, hint ? hint : "ESC  back");   // the page's keys (qwl_page_t.hint)
	if (ingame) {
		// in a game: this screen is the in-game menu too — say where, offer the way back
		dc = RInsetXY(dc, 0, 5); rs = RInsetXY(rs, 0, 5);
		UI_Button(HIT_DISCONNECT, dc, Footer_Asking() ? BTN_DANGER : BTN_MUTED, Footer_Asking() ? "LEAVE MATCH?" : "DISCONNECT", 0);
		UI_Button(HIT_RESUME, rs, BTN_PRIMARY, "RESUME", 0.15f);
		UI_TextBox(r, sv, HA_RIGHT, VA_MIDDLE, cls.servername);
		UI_TextBox(Rect(r.x, r.y, r.w - sw - 12, r.h), l, HA_RIGHT, VA_MIDDLE, "IN GAME");
		UI_Circle(r.x + r.w - sw - 12 - lw - 9, r.y + r.h / 2, 3, COL_WIN);
	}
	else if (!said) {
		t.color = COL_FG_FAINT;
		UI_TextBox(foot, t, HA_RIGHT, VA_MIDDLE, va("%s  -  %s", Me_Now()->username, QWL_API_Host()));
	}
}

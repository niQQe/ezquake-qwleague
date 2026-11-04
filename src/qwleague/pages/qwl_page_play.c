/*
QWLeague screen — PLAY, after Overwatch's play screen: a room of its own
(the shell cross-fades its own ground in; the PLAY tab goes quiet, a
flare running out along the bar as you arrive). The modes across the top as
tiles, each with its own living art (the one picked in its colour, over its
paint); under them on the left the mode's title and its queues (ranked, the
premade team where there is one, unranked) — click one to join it, more to
join several that fit together; beside them your showcase (Draw_Showcase):
the warrior, live, as you've dressed him (PROFILE > CUSTOMIZATION), arriving
in a column of light, and you as your profile shows you, with how the mode's
going for you. The queues you're in are the shell's box at the foot
(Draw_QueueBox), on every page.
*/

#include "qwl_match.h"

#define PL_QUEUES     3          // a mode's queues at most: ranked solo, its premade team, unranked
#define PL_CONTINENTS 8          // the servers' bar: the continents at most

enum {
	HIT_TILE0 = QWL_HITS_PLAY, HIT_TILE_LAST = HIT_TILE0 + MATCH_BASES - 1,   // the modes, across the top
	HIT_CARD0, HIT_CARD_LAST = HIT_CARD0 + PL_QUEUES - 1,                    // the picked mode's queues
	HIT_SV_CONT0, HIT_SV_CONT_LAST = HIT_SV_CONT0 + PL_CONTINENTS - 1,       // the servers' bar along the foot: the continents...
	HIT_SV_ROW0, HIT_SV_ROW_LAST = HIT_SV_ROW0 + QWL_REGIONS - 1,            // ...and the continent's servers
	HIT_PL_CARD,                                                              // your card: your profile...
	HIT_PL_GAME0, HIT_PL_GAME_LAST = HIT_PL_GAME0 + 4,                        // ...your latest games (SC_GAMES): their reports
	HIT_PL_MAPS, HIT_PL_LADDER,                                               // the square buttons under the queues: the season's maps, the mode's ladder
	HIT_PM_OUT, HIT_PM_CLOSE,                                                 // SEASON MAPS (the modal): outside it, CLOSE...
	HIT_PM_TAB0, HIT_PM_TAB_LAST = HIT_PM_TAB0 + QWL_POOL_MODES - 1           // ...its queues' tabs
};


#define PL_LEFT_W     WP(470)    // the left column (the mode, its queues) across...
#define PL_LEFT_HEAD  WP(150)    // ...its head (the mode's name, SELECT A QUEUE) over its queues...
#define PL_TOOL       WP(48)     // ...the square buttons under them (the season's maps, the mode's ladder), right-aligned
#define PL_LOCKED     0.65f      // a queue that can't join the ones you're in: this much of the ground laid over it
#define PL_HEX_PILL   0x101117   // who's searching: its pill, dark on the tiles and cards
#define PL_BADGE_H    40         // the rejoin badge under the modes: this tall

#define PL_PICKED_TONE 0.5f      // a picked tile's plate: its mode's colour toned this far toward a plate's (the paint behind its art shows)
#define PL_DOCK_PAD   11         // the servers' bar all along the foot (on it, edge to edge): this padding round what's in it (its height theirs: PL_DOCK_H)...
#define PL_DOCK_REGION 320       // ...the continents its left this wide, the region's servers the rest, one row
#define PL_SV_CHIP_MAX 200       // a server's chip (flag, city, count): at most this wide (as wide as its name needs, what's left shared)...
#define PL_SV_CHIP_H  34         // ...this tall...
#define PL_SV_ON      0.40f      // ...yours the accent as though this opaque over the bar (mixed: solid, as every card)
#define PL_DOCK_H     (PL_SV_CHIP_H + 2 * PL_DOCK_PAD)   // (the bar: its chips and its padding)
TRANSIENT static qwl_art_clock_t art_clock = ART_CLOCK_INIT;   // the tile whose art is playing (the pointer on it), since when
TRANSIENT static float badge_k, badge_left; // the rejoin badge: how far in, what it last said (Draw_RejoinBadge)
TRANSIENT static char  pl_cont_drawn[PL_CONTINENTS][8], pl_sv_drawn[QWL_REGIONS][16];   // what the bar's regions were drawn as (a click takes that, not a list re-sorted since)

// The queue picked (the match's state keeps it: a search from nothing starts
// there) — a mode across the top, its premade team, or its unranked queue —
// and the mode it shows (a premade team: the mode across the top it's under).
static int Play_Picked(void)
{
	return Match_Picked() & ~MATCH_UNRANKED;
}

static int Play_Base(void)
{
	return Match_BaseOf(Play_Picked());
}
// ---------------------------------------------------------------------------
// drawing


// A base mode's queues (PL_QUEUES at most): ranked solo, its premade team if
// it has one (Aim has none), and unranked (the mode's index with
// MATCH_UNRANKED set). Returns how many.
static int Queues(int base, int *out)
{
	int n = 0, i;
	out[n++] = base;
	if (base != MATCH_MODE_AIM)
		for (i = MATCH_BASES; i < QWL_MODES && n < PL_QUEUES - 1; i++)
			if (qwl_modes[i].arranged && qwl_modes[i].team_size == qwl_modes[base].team_size) out[n++] = i;
	out[n++] = base | MATCH_UNRANKED;
	return n;
}

// An element's entrance, `delay` into the page's, over `dur`: 0..1.
static float In(float delay, float dur)
{
	return ArriveIn(PageClock(), delay, dur);
}

// Your name on the page: your account's, "YOU" till it's in.
static const char *Pl_Me(const qwl_me_t *me)
{
	return UI_Upper(me->state == QWL_ME_READY ? me->username : "YOU");
}

// Who's searching, as the website's mode cards show it: the players glyph and
// the count on a dark pill, its right edge at x; the win green when anyone's
// in, quiet when none.
static void Draw_Waiting(float x, float y, int n)
{
	qwl_text_t t = THead(WP(16), n > 0 ? COL_WIN : COL_FG_DIM);
	const char *s = va("%d", n);
	float ic = WP(14), w = WP(10) + ic + WP(6) + UI_TextWidth(t, s) + WP(10), h = WP(26);
	qwl_rect_t r = Rect(x - w, y, w, h);
	UI_Card(r, QWL_RGB(PL_HEX_PILL, 255));
	UI_PicTint(Rect(r.x + WP(10), r.y + (h - ic) / 2, ic, ic), "icon-users", n > 0 ? COL_WIN : COL_FG_DIM, 1.0f);
	UI_TextBox(Rect(r.x + WP(10) + ic + WP(6), r.y, w, h), t, HA_LEFT, VA_MIDDLE, s);
}

// A mode tile's art, in `box` (the tile's right part), cut to the whole
// tile's rounded corners so nothing ends on a line: under the pointer (not
// picked) it plays; picked, its end over its paint; else still and grey.
static void Draw_TileArt(int base, qwl_rect_t tile, qwl_rect_t box)
{
	qbool picked = Play_Base() == base, play = UI_Hover() == HIT_TILE0 + base && !picked;   // under the pointer, not picked
	float t = Match_ModeArtTime(&art_clock, base, play);
	Match_DrawModeArt(base, tile, box, t, !picked && (!play || t <= 0));   // still and grey: not picked, nor yet playing
}

static void Draw_ModeTile(int i, qwl_rect_t r)
{
	const qwl_mode_t *m = &qwl_modes[i];
	qbool sel = Play_Base() == i;
	float k = UI_HoverK(HIT_TILE0 + i);
	float rim = sel ? 1.0f : k;
	qwl_rect_t art = Rect(r.x + r.w * 0.42f, r.y, r.w * 0.58f, r.h);

	UI_Region(HIT_TILE0 + i, r);
	UI_GrowBegin(HIT_TILE0 + i, r);
	if (sel) UI_Card(r, HexMix(Match_ModeHex(i), QWL_HEX_BOX, PL_PICKED_TONE));   // picked: its mode's colour
	else UI_Box(r, COL_ROW);
	Draw_TileArt(i, r, art);
	{   // its name, and under it who's searching it (all its queues told), clear of the art
		int n = Match_ModeWaiting(i);
		qwl_text_t nt = THead(WP(26), COL_WHITE), wt = TLabel(WP(11), n > 0 ? COL_WIN : COL_FG_DIM);
		float nh = UI_CapHeight(nt), wh = UI_CapHeight(wt), gap = WP(9), y = r.y + (Match_WaitingKnown() ? r.h - nh - gap - wh : r.h - nh) / 2;
		wt.track = 0.25f;
		UI_TextAt(r.x + WP(24), y, nt, UI_Upper(m->label));
		if (Match_WaitingKnown()) UI_TextAt(r.x + WP(24), y + nh + gap, wt, va("%d SEARCHING", n));
	}
	if (rim > 0.01f) UI_NineSliceTint(r, QWL_RADIUS_SOFT, "rim-white-thick", Match_ModeColor(i, 255), rim);   // picked or under the pointer: edged thick in its colour
	UI_GrowEnd();
}

// A queue: the mode's colour on a block at its left with who's on a side,
// what it is on the plate. Under the pointer the plate turns white and says
// PLAY with an arrow, bottom right; it stays white while it's your queue,
// searching (it says so and counts).
static void Draw_QueueCard(int slot, int q, int base, qwl_rect_t r)   // base: the mode tile it's shown under (its colour)
{
	qwl_qstate_t qstate = Match_QueueState();
	qbool un = (q & MATCH_UNRANKED) != 0, mine = qstate != Q_IDLE && Match_QueueIndex(q) >= 0;
	// searching, a queue that can't join yours is locked (solo and premade
	// don't mix); once a match is found, all of them are
	qbool locked = qstate == Q_SEARCHING ? !mine && !Match_QueueFits(q) : qstate != Q_IDLE;
	const char *does = qstate == Q_IDLE ? "PLAY" : mine ? "LEAVE" : "ADD";   // what a press does
	float k = locked ? 0.0f : UI_HoverK(HIT_CARD0 + slot), bw = r.h * 1.25f, lit = mine ? 1.0f : k;   // lit: how white
	qbool ink = lit > 0.5f;   // dark text once it's more white than not
	qwl_text_t nt = THead(WP(26), ink ? COL_INK : COL_WHITE), st = TLabel(WP(12), mine ? Match_ModeColor(base, 255) : ink ? COL_INK : COL_FG_2);
	const char *glyph = Match_QueueGlyph(q), *sub = Match_QueueSub(q);

	st.track = 0.2f;
	if (mine) sub = qstate == Q_SEARCHING ? "IN QUEUE" : "MATCH FOUND";   // the time's in the box at the foot
	if (!locked) UI_Region(HIT_CARD0 + slot, r);
	UI_GrowBegin(HIT_CARD0 + slot, r);
	// the card's one rounded shape, cut in two where the block meets the plate:
	// the plate (white as it lights) right of the cut, the block (the mode's
	// colour; unranked, quieter) left of it. One outline: no corner rounds at
	// the cut, and nothing under the block's edge to show through it
	UI_ClipBegin(Rect(r.x + bw, r.y, r.w - bw, r.h));
	UI_Box(r, COL_ROW);
	if (lit > 0.01f) {
		float o = PushAlpha(lit);
		UI_Card(r, COL_WHITE);
		PopAlpha(o);
	}
	UI_ClipEnd();
	UI_ClipBegin(Rect(r.x, r.y, bw, r.h));
	UI_Box(r, COL_ROW);
	if (un) UI_Box(r, COL_ROW_HOT);
	else UI_Card(r, Match_ModeColor(base, 255));
	UI_ClipEnd();
	if (mine) UI_PicTint(Rect(r.x + r.w - WP(36), r.y + WP(14), WP(20), WP(20)), "icon-check", Match_ModeColor(base, 255), 1.0f);   // yours: ticked
	if (Match_WaitingKnown()) Draw_Waiting(r.x + r.w - (mine ? WP(48) : WP(16)), r.y + WP(11), Match_Waiting(q));   // who's searching it
	UI_TextBox(Rect(r.x, r.y, bw, r.h), THead(WP(38), un ? Match_ModeColor(base, 255) : COL_WHITE), HA_CENTER, VA_MIDDLE, glyph);
	UI_TextAt(r.x + bw + WP(26), r.y + r.h / 2 - UI_CapHeight(nt) - WP(6), nt, Match_ModeName(q));
	UI_TextAt(r.x + bw + WP(26), r.y + r.h / 2 + WP(8), st, sub);
	if (!locked && k > 0.01f) {   // what a press does (PLAY, ADD, LEAVE), the arrow nudging on
		qwl_text_t pt = TLabel(WP(13), COL_INK);
		float o = PushAlpha(k), cw = WP(12), right = r.x + r.w - WP(20), ty, cap;
		pt.track = 0.3f;
		cap = UI_CapHeight(pt);
		ty = r.y + r.h - WP(16) - cap;
		UI_TextAt(right - cw - WP(8) - UI_TextWidth(pt, does), ty, pt, does);
		UI_PicTint(Rect(right - cw + WP(4) * k, ty + cap / 2 - cw / 2, cw, cw), "icon-chevron", COL_INK, 1.0f);
		PopAlpha(o);
	}
	if (locked && !mine) UI_Card(r, QWL_RGB(QWL_HEX_BG, (int)(255 * PL_LOCKED)));   // can't join: sunk under the ground's colour (yours stays lit)
	UI_GrowEnd();
}

// A mode switch: the left column's old content slides out to the left as it
// fades, the new one in from the left moving right, as quick, overlapping a touch.
#define PL_SWAP_OUT    0.12f   // seconds the old content takes to go
#define PL_SWAP_IN_AT  0.07f   // ...when the new one starts in (from the left)
#define PL_SWAP_IN     0.26f   // ...and how long it takes to slide in
#define PL_SWAP_FADE   0.35f   // ...and to fade in, evenly: slower than it moves
TRANSIENT static int    left_base = -1, left_prev = -1;   // the mode the left column shows, and the one going out (-1: none)
TRANSIENT static double left_t0 = -10;                     // when it last changed (UI_Now)

// A square button under the queues: its icon, named under the pointer.
static void Draw_ToolButton(int id, qwl_rect_t r, const char *icon, const char *name)
{
	float ic = WP(20);
	UI_GrowBegin(id, r);
	UI_Box(r, COL_ROW);
	UI_Pic(RCentered(r, ic, ic), icon, 1.0f);
	UI_Region(id, r);
	UI_GrowEnd();
	if (UI_Hover() == id) UI_Tooltip(name);
}

// The left column for mode `base`: its name, its queues, where and on what.
// A mode's column, its foot at `bottom` (the showcase's): its name, SELECT A
// QUEUE, its queues, its square buttons under the last of them (to the
// right, spaced as the queues are). Laid out for the most queues a
// mode has, so the name stands at one height whichever mode it is.
static void Draw_LeftContent(int base, float x, float bottom)
{
	int q[PL_QUEUES], n = Queues(base, q), i;
	float w = PL_LEFT_W, ch = WP(104), gap = WP(12), y = bottom - (PL_LEFT_HEAD + PL_QUEUES * (ch + gap) + PL_TOOL);
	qwl_text_t k = TLabel(WP(15), Match_ModeColor(base, 255));
	k.track = 0.3f;
	UI_TextAt(x, y, THead(WP(84), COL_WHITE), UI_Upper(qwl_modes[base].label));
	UI_TextAt(x, y + WP(98), k, "SELECT A QUEUE");
	y += PL_LEFT_HEAD;
	for (i = 0; i < n; i++) Draw_QueueCard(i, q[i], base, Rect(x, y + i * (ch + gap), w, ch));
	y += n * (ch + gap);
	Draw_ToolButton(HIT_PL_MAPS, Rect(x + w - 2 * PL_TOOL - gap, y, PL_TOOL, PL_TOOL), "icon-map", "SEASON MAPS");
	Draw_ToolButton(HIT_PL_LADDER, Rect(x + w - PL_TOOL, y, PL_TOOL, PL_TOOL), "icon-ladder", va("%s LADDER", UI_Upper(qwl_modes[base].label)));
}

static void Draw_Left(float x, float bottom, float e)   // bottom: its foot
{
	int base = Play_Base();
	float old = PushAlpha(e), t, out, in, fade, o;
	if (base != left_base) {
		left_prev = left_base;   // -1 the first time: nothing to slide out
		left_base = base;
		left_t0 = UI_Now();
	}
	x -= WP(40) * (1 - e);
	t = (float)(UI_Now() - left_t0);
	out = Clamp01(t / PL_SWAP_OUT);
	in = left_prev < 0 ? 1 : EaseOutCubic(Clamp01((t - PL_SWAP_IN_AT) / PL_SWAP_IN));
	fade = left_prev < 0 ? 1 : Clamp01((t - PL_SWAP_IN_AT) / PL_SWAP_FADE);
	if (left_prev >= 0 && out < 1) {
		qbool inert = qwl_ui.inert;
		qwl_ui.inert = true;   // on its way out: not to be pressed
		o = PushAlpha((1 - out) * (1 - out));   // mostly gone before the new one shows
		Draw_LeftContent(left_prev, x - WP(70) * out * out, bottom);
		PopAlpha(o);
		qwl_ui.inert = inert;
	}
	o = PushAlpha(fade);
	Draw_LeftContent(base, x - WP(50) * (1 - in), bottom);
	PopAlpha(o);
	PopAlpha(old);
}

// Where Overwatch stands your hero: the warrior (Draw_Hero), standing in your
// showcase (Draw_Showcase) in the mode's light, as you've dressed him in
// PROFILE > CUSTOMIZATION.
#define PL_HERO_H     WP(540)   // his box: he stands about this tall (less where the page is short)
TRANSIENT static qwl_gaze_t hero_look;  // his eyes on the pointer

// As PLAY opens (Overwatch's) the light comes
// up quick, white whatever the mode, from over his head to the floor: soft
// bands of all widths side by side, each swelling and stretching at its own
// pace, the widest and brightest in the middle with a near-white heart; short
// faint streaks sliding down them; small upright cards of light rising
// through it, soft white, some outlined, some faintly filled. Up, it fades at
// once, and he's there behind it, fading in. On the page clock: a stall can't
// eat it. As Overwatch's does: the room built, a beat, then the light, stretched
// out up and down at once; he comes inside it, washed in it, as it fades fast.
#define PL_LIGHT_AT    0.28f   // the room's cells built (qwl_ground.c), a beat on, the light is there...
#define PL_LIGHT_IN    0.10f   // ...stretched out up and down from its middle at once
#define PL_HERO_AT     0.36f   // then he comes, inside it...
#define PL_HERO_IN     0.72f   // ...over this
#define PL_LIGHT_OUT   1.20f   // ...fading from then on, over this (to a quarter by halfway: the rest its tail)
#define PL_LIGHT_MAIN  (PL_LIGHT_IN + PL_LIGHT_OUT * 0.5f)   // (the light itself, from coming on to a quarter: its tail and the cards after it aren't)
#define PL_LINGER_OUT  2.10f   // its streaks and cards stay on a little after him, fading over this
#define PL_LIGHT_TALL  1.25f   // the light from a little over his head (this of his height above his feet)...
#define PL_LIGHT_BELOW WP(40)  // ...to this far under his feet
#define PL_LIGHT_W     (PL_HERO_H * 0.38f)   // the middle band across...
#define PL_LIGHT_SPAN  (PL_HERO_H * 0.65f)   // ...and the rest of it spread over this, round him
#define PL_BANDS       5       // the middle one and four smaller either side of it
#define PL_STREAKS     14
#define PL_MOTES       18      // the cards rising
#define PL_EMBERS      12      // embers drifting up as it goes, the last of it...
#define PL_EMBER_OUT   1.60f   // ...fading over this
#define PL_EMBER_LAST  (PL_LIGHT_IN * 4)   // ...the last setting off this long after the light's up (each at PL_LIGHT_IN * (1 + 3 * r))

// A steady random number in 0..1 for thing i of kind k.
#define LIGHT_HASH(i, k) Hash01((i) * 131 + (k) * 7919)

static void Draw_ArrivalLight(float cx, float foot, float t)
{
	float out = 1 - Clamp01((t - PL_LIGHT_AT - PL_LIGHT_IN) / PL_LIGHT_OUT), up = EaseOutCubic(Clamp01((t - PL_LIGHT_AT) / PL_LIGHT_IN));
	float a = (t < PL_LIGHT_AT ? 0 : 1) * out * out;   // there at once; down quick at first, then a short tail
	float stay = 1 - Clamp01((t - PL_LIGHT_AT - PL_LIGHT_IN) / PL_LINGER_OUT), al = (t < PL_LIGHT_AT ? 0 : 1) * stay * stay;   // ...the streaks and cards a while longer
	float top = foot - PL_HERO_H * PL_LIGHT_TALL, bot = foot + PL_LIGHT_BELOW, mid = (top + bot) / 2, h;
	float w = PL_LIGHT_W, span = PL_LIGHT_SPAN;
	color_t c = COL_WHITE;   // always white, whatever the mode
	int i;
	if (t < PL_LIGHT_AT || t > PL_LIGHT_AT + PL_EMBER_LAST + PL_EMBER_OUT) return;   // before it, or the last ember gone
	top = mid - (mid - top) * (0.05f + 0.95f * up);   // stretched out from its middle
	bot = mid + (bot - mid) * (0.05f + 0.95f * up);
	h = bot - top;
	UI_BlendAdd();
	// the bands: the middle one, and smaller ones close either side of it, each
	// swelling, stretching, bobbing and drifting at its own pace
	for (i = 0; i < PL_BANDS; i++) {
		float r0 = LIGHT_HASH(i, 1), r1 = LIGHT_HASH(i, 2), r2 = LIGHT_HASH(i, 3);
		float bw = i == 0 ? w : w * (0.2f + 0.25f * r1), x = i == 0 ? cx : cx + (i & 1 ? -1 : 1) * (w * 0.5f + w * (0.1f + 0.3f * r0));
		float d = (float)fabs(x - cx) / (span * 0.5f);   // how far out: 0 the middle
		float swell = 0.6f + 0.4f * (float)sin(t * (5 + 3 * r2) + i * 2.1f), stretch = 1 + 0.12f * (float)sin(t * (4 + 2 * r1) + i);
		float bh = h * (1 - 0.55f * min(1.0f, d)) * stretch, bob = h * 0.03f * (float)sin(t * (5 + 3 * r1) + i);
		x += w * 0.08f * (float)sin(t * (3 + 2 * r0) + i);   // drifting a little, side to side
		// shorter the further out, centred on the middle: together a diamond
		UI_PicTint(Rect(x - bw / 2, top + (h - bh) * 0.5f + bob, bw, bh), "light-band", c, (i == 0 ? 0.6f : 0.18f + 0.14f * r2) * swell * a);
	}
	UI_PicTint(RCentered(Rect(cx, mid, 0, 0), w * 2.6f, w * 2.6f), "glow-white", COL_WHITE, 0.14f * a);   // the heart: a round glow, faint
	// the streaks: thin lines of their own lengths, sliding down
	for (i = 0; i < PL_STREAKS; i++) {
		float r0 = LIGHT_HASH(i, 5), r1 = LIGHT_HASH(i, 6), len = h * (0.03f + 0.05f * r1);   // short
		float y = top + (float)fmod(r0 * h + t * WP(40) * (0.5f + r1), h - len);   // kept between the light's top and foot
		UI_PicTint(Rect(cx + (r0 - 0.5f) * span * 0.9f - WP(1), y, WP(2), len), "light-band", c, (0.08f + 0.08f * r1) * al);   // faint
	}
	// the cards: small, upright, rising; outlined or faintly filled; fading at the ends
	for (i = 0; i < PL_MOTES; i++) {
		float r0 = LIGHT_HASH(i, 8), r1 = LIGHT_HASH(i, 9), r2 = LIGHT_HASH(i, 10);
		float sz = WP(8) + WP(20) * r1, u = (float)fmod(r2 + t * (0.06f + 0.08f * r0), 1.0);
		float x = cx + (r0 - 0.5f) * span, y = bot - u * h, k = (float)sin(u * M_PI) * al;
		qwl_rect_t m = Rect(x - sz * 0.38f, y - sz / 2, sz * 0.76f, sz);
		if (r2 > 0.5f) UI_Fill(m, QWL_RGB(HEX_WHITE, (int)(22 * k)));   // soft
		else {
			float l = max(1.0f, WP(1.5f));
			color_t e = QWL_RGB(HEX_WHITE, (int)(50 * k));
			UI_Fill(Rect(m.x, m.y, m.w, l), e);
			UI_Fill(Rect(m.x, m.y + m.h - l, m.w, l), e);
			UI_Fill(Rect(m.x, m.y + l, l, m.h - 2 * l), e);
			UI_Fill(Rect(m.x + m.w - l, m.y + l, l, m.h - 2 * l), e);
		}
	}
	// embers: coming up as the light goes, drifting up and swaying, the last to fade
	for (i = 0; i < PL_EMBERS; i++) {
		float r0 = LIGHT_HASH(i, 12), r1 = LIGHT_HASH(i, 13), r2 = LIGHT_HASH(i, 14);
		float since = t - PL_LIGHT_AT - PL_LIGHT_IN * (1 + 3 * r2);   // each its own moment
		float life = 1 - Clamp01(since / PL_EMBER_OUT), k = Clamp01(since / 0.2f) * life * life * (3 - 2 * life);   // a smooth fade: gentle in, gentle out
		float y = mid + h * (0.35f - 0.5f * r1) - since * WP(90) * (0.6f + 0.8f * r0);
		float x = cx + (r0 - 0.5f) * span + WP(10) * (float)sin(t * (2 + 2 * r1) + i), sz = WP(4) + WP(6) * r2;
		if (since <= 0 || k <= 0) continue;
		if (i % 3 == 0) k *= 0.55f + 0.45f * (float)sin(t * (14 + 8 * r1) + i);   // some blink as they go
		UI_PicTint(RCentered(Rect(x, y, 0, 0), sz * 3, sz * 3), "glow-white", c, 0.35f * k);   // its glow
		UI_Circle(x, y, sz * 0.25f, QWL_RGB(HEX_WHITE, (int)(230 * k)));      // its spark
	}
	UI_BlendNormal();
}

// ---------------------------------------------------------------------------
// your showcase (Overwatch's hero gallery and player card in one): a box
// from the queues to the right edge, in three columns. Its left your
// warrior's stage — him, live, as you've dressed him, in the mode's light,
// arriving in his column of it, his head and shoulders over the box's top.
// It stands in the middle of the room; the box runs from it to the right edge. Its middle you, as your profile shows you (your
// card, name and flag, tier, points, ladder place: pressed, your profile) over
// how the picked queue's mode is going for you — win rate, record, the
// streak you're on, your rating, your last ten. Its right your latest games
// (pressed: their reports).

#define SC_H        WP(360)    // the box: this tall
#define SC_STAGE_W  WP(300)    // the stage across (the room's middle)
#define SC_GAMES_W  WP(270)    // the latest games' column across
#define SC_PAD      WP(24)     // the columns' margins
#define SC_CARD     WP(100)    // your card's width (3:4)
#define SC_FORM     10         // results in the form strip
#define SC_GAMES    5          // latest games listed
#define SC_GAME_GAP WP(5)      // between the latest games (they share the column's height)
TRANSIENT static int pl_game_id[SC_GAMES];   // a latest game's row -> its match, as drawn

// Another mode picked, Overwatch's: what showed goes (left, fading, quick);
// the new comes in from the right a piece at a time — you, the figures one
// after another, the last ten's squares popping in down the row, the games
// down their column.
#define SC_SWAP_OUT  0.14f    // the old going
#define SC_SWAP_AT   0.08f    // the new's first piece setting off...
#define SC_SWAP_IN   0.34f    // ...each piece's way in...
#define SC_SWAP_STEP 0.035f   // ...one after another...
#define SC_SWAP_SQ   0.02f    // ...the squares quicker
#define SC_SLIDE     WP(36)   // ...from this far right
TRANSIENT static int    sc_mode = -1, sc_prev = -1;   // the mode shown, the one going (-1: none)
TRANSIENT static double sc_t0;

// A piece's way in, `at` seconds after the first's: 0..1. t < 0: in (the old one, going).
static float Sc_In(float t, float at)
{
	return t < 0 ? 1 : EaseOutCubic(Clamp01((t - SC_SWAP_AT - at) / SC_SWAP_IN));
}

// Draw a piece at its way in: faded, a way to the right. Returns the overall alpha to pop.
static float Sc_Piece(float e, float *x)
{
	*x += SC_SLIDE * (1 - e);
	return PushAlpha(e);
}

// How the picked mode's going lately (your profile's last matches in it):
// the last SC_FORM, newest first; the streak (+ won, - lost in a row).
typedef struct { int n, streak; const qwl_pmatch_t *m[SC_FORM]; } sc_form_t;

static void Sc_Form(const qwl_profile_t *P, const char *mode, sc_form_t *f)
{
	int i;
	memset(f, 0, sizeof(*f));
	for (i = 0; i < P->match_count && f->n < SC_FORM; i++) {
		const qwl_pmatch_t *m = &P->matches[i];
		if (strcasecmp(m->mode, mode)) continue;
		if (abs(f->streak) == f->n && (f->streak == 0 || (f->streak > 0) == m->won)) f->streak += m->won ? 1 : -1;   // unbroken so far: it grows
		f->m[f->n++] = m;
	}
}

// A section's label, small caps over what it heads; returns where that starts.
static float Sc_Label(float x, float y, const char *label)
{
	qwl_text_t t = TLabel(WP(9), COL_FG_2);
	t.track = 0.32f;
	UI_TextAt(x, y, t, label);
	return y + UI_CapHeight(t) + WP(14);
}

// One figure: big over its name, from x.
static void Sc_Figure(float x, float y, const char *value, color_t c, const char *label)
{
	qwl_text_t v = THead(WP(28), c), l = TLabel(WP(8), COL_FG_DIM);
	l.track = 0.3f;
	UI_TextAt(x, y, v, value);
	UI_TextAt(x, y + UI_CapHeight(v) + WP(12), l, label);
}

// The stage: the mode's light behind him and pooled at his feet, the floor's
// line of light under him, him (in his arrival's light, over the box's top).
static void Sc_Stage(qwl_rect_t st, float top, float e, float dt)   // top: the highest his head may go
{
	color_t mc = Match_ModeColor(Play_Base(), 255);
	float cx = st.x + st.w / 2, foot = st.y + st.h - WP(30), hh = min(PL_HERO_H, foot - top);
	float t = PageClock(), he = EaseOutCubic(Clamp01((t - PL_HERO_AT) / PL_HERO_IN));
	UI_ClipBegin(st);
	UI_BlendAdd();
	UI_PicTint(RCentered(Rect(cx, st.y + st.h * 0.45f, 0, 0), st.w * 1.5f, st.h * 1.2f), "glow-white", mc, 0.16f * e);
	UI_PicTint(Rect(st.x, foot - WP(2), st.w, WP(4)), "line-fade", COL_WHITE, 0.18f * e);   // the floor's line under him
	UI_BlendNormal();
	Draw_HeroGlow(cx, foot, hh, mc, e);
	UI_ClipEnd();
	UI_ClipBegin(Rect(0, 0, CW, st.y + st.h));   // over the box's top, but his reflection kept to its floor
	Draw_Hero(cx, foot, hh, mc, &hero_look, 1, Customization_HeroWear(), dt, he);
	Draw_ArrivalLight(cx, foot, t);   // over him: he's there behind it as it fades
	UI_ClipEnd();
}

// You, as your profile shows you: your card (the cover, your portrait in its
// frame), your name and flag beside it — the same whatever the mode (still
// as modes change: Sc_Standing is the mode's). Returns its foot.
#define SC_NAME_PX WP(30)
#define SC_TIER_H  WP(44)   // the tier's line: its badge this tall (its aura spills past it)
#define SC_TIER_PX WP(15)   // the tier's name
#define SC_PTS_PX  WP(20)   // the points and ladder place under it: figures this big

// Where the lines beside the card go (it at x, y): the name's top, the
// tier's, the points'; and their left.
static void Sc_Lines(float x, float y, float *nx, float *top, float *ty, float *py)
{
	float ch = SC_CARD * 4 / 3, nc = UI_CapHeight(THead(SC_NAME_PX, 0)), pc = UI_CapHeight(THead(SC_PTS_PX, 0));
	*nx = x + SC_CARD + WP(20);
	*top = y + (ch - (nc + WP(12) + SC_TIER_H + WP(10) + pc)) / 2;
	*ty = *top + nc + WP(12);
	*py = *ty + SC_TIER_H + WP(10);
}

static float Sc_Identity(float x, float y, float w, const qwl_me_t *me)
{
	qwl_rect_t card = Rect(x, y, SC_CARD, SC_CARD * 4 / 3);
	color_t tc = QWL_RGB(tiers[TierByElo(me->elo)].hex, 255);
	qwl_text_t nt = THead(SC_NAME_PX, COL_WHITE);
	float nx, top, ty, py, nw;
	qwl_card_t c;
	memset(&c, 0, sizeof(c));
	c.name = "";
	c.avatar = me->avatar_id[0] ? me->avatar_id : NULL;
	c.cover = me->cover_id[0] ? me->cover_id : NULL;
	c.frame = me->frame_id[0] ? me->frame_id : NULL;
	UI_PicTint(RInset(card, -card.w * 0.5f), "glow-white", tc, 0.22f);
	UI_Drop(card, 18, 1.0f);
	UI_ProfileCard(card, &c);
	Sc_Lines(x, y, &nx, &top, &ty, &py);
	nw = min(UI_TextWidth(nt, Pl_Me(me)), x + w - WP(30) - nx);
	UI_TextFit(nx, top, nt, nw, Pl_Me(me));
	Draw_Flag(nx + nw + WP(10), top + UI_CapHeight(nt) / 2, me->country);
	return card.y + card.h;
}

// A figure on the standing's line: big, its name small after it on its
// foot. Returns its width.
static float Sc_Stat(float x, float y, const char *value, color_t c, const char *label)
{
	qwl_text_t v = THead(SC_PTS_PX, c), l = TLabel(WP(9), COL_FG_DIM);
	float vw;
	l.track = 0.3f;
	vw = UI_TextAt(x, y, v, value) + WP(8);
	return vw + UI_TextAt(x + vw, y + UI_CapHeight(v) - UI_CapHeight(l), l, label);
}

// Where you stand in mode mi, under your name: your tier, then your points
// and your place on its ladder (in the place's colour), a rule between.
// Not played in it: the unranked badge, and said so.
static void Sc_Standing(float x, float y, const qwl_pmode_t *pm, int mi, float t)
{
	qwl_text_t tn = TLabel(SC_TIER_PX, COL_FG_2), un = TLabel(WP(11), COL_FG_2);
	float nx, top, ty, py, o, pc = UI_CapHeight(THead(SC_PTS_PX, 0));
	qwl_rect_t badge;
	tn.track = un.track = 0.25f;
	Sc_Lines(x, y, &nx, &top, &ty, &py);
	o = Sc_Piece(Sc_In(t, 0), &nx);
	badge = Rect(nx - WP(4), ty, SC_TIER_H, SC_TIER_H);
	if (!pm) {
		UI_Pic(badge, "tier-unranked", 1.0f);
		UI_TextAt(nx + SC_TIER_H + WP(6), ty + SC_TIER_H / 2 - UI_CapHeight(tn) / 2, tn, "UNRANKED");
		UI_TextAt(nx, py + pc / 2 - UI_CapHeight(un) / 2, un, "NO RANKED GAMES IN THIS MODE YET");
	}
	else {
		int ti = TierByElo(pm->elo);
		float rx;
		tn.color = QWL_RGB(tiers[ti].hex, 255);
		Draw_TierBadge(badge, ti, true);   // alive: its aura, sheen and sparks (Diamond and up)
		UI_TextAt(nx + SC_TIER_H + WP(6), ty + SC_TIER_H / 2 - UI_CapHeight(tn) / 2, tn, UI_Upper(tiers[ti].label));
		rx = nx + Sc_Stat(nx, py, FmtThousands(pm->elo), COL_WHITE, "POINTS") + WP(16);
		if (pm->rank > 0) {
			UI_Fill(Rect(rx, py - WP(3), 1, pc + WP(6)), COL_RULE_STRONG);
			Sc_Stat(rx + WP(16), py, va("#%d", pm->rank), RankColor(pm->rank, COL_WHITE), va("%s LADDER", UI_Upper(qwl_modes[mi].label)));
		}
	}
	PopAlpha(o);
}

// The mode in four figures across w; your last ten under them, under their
// title (a square each, oldest to newest: green won, red lost, an outline not
// played yet; none played: a dash). Returns its foot.
static float Sc_Season(float x, float y, float w, const sc_form_t *F, const qwl_pmode_t *pm, int mi, float t)
{
	qwl_text_t lt = TLabel(WP(9), COL_FG_2);
	int games = pm ? pm->wins + pm->losses : 0, i;
	float cw = w / 4, sq = WP(16), gap = WP(6), px, o;
	const char *value[4];
	color_t vc[4];
	static const char *const label[4] = { "WIN RATE", "RECORD", "STREAK", "QWLR" };
	lt.track = 0.32f;
	value[0] = games ? va("%d%%", (int)(100.0f * pm->wins / games + 0.5f)) : "-";
	value[1] = pm ? va("%d-%d", pm->wins, pm->losses) : "-";
	value[2] = F->streak ? va("%c%d", F->streak > 0 ? 'W' : 'L', abs(F->streak)) : "-";
	value[3] = pm && pm->qwlr >= 0 ? va("%.2f", pm->qwlr) : "-";
	vc[0] = vc[1] = COL_WHITE;
	vc[2] = F->streak > 0 ? COL_WIN : F->streak < 0 ? COL_LOSS : COL_WHITE;
	vc[3] = pm && pm->qwlr >= 0 ? UI_QwlrColor(pm->qwlr) : COL_WHITE;

	px = x;
	o = Sc_Piece(Sc_In(t, SC_SWAP_STEP), &px);
	y = Sc_Label(px, y, va("YOUR %s", UI_Upper(qwl_modes[mi].label)));
	PopAlpha(o);
	for (i = 0; i < 4; i++) {   // the figures, one after another
		px = x + i * cw;
		o = Sc_Piece(Sc_In(t, (2 + i) * SC_SWAP_STEP), &px);
		Sc_Figure(px, y, value[i], vc[i], label[i]);
		PopAlpha(o);
	}
	y += WP(60);
	px = x;
	o = Sc_Piece(Sc_In(t, 6 * SC_SWAP_STEP), &px);
	UI_TextAt(px, y, lt, "LAST 10");
	PopAlpha(o);
	y += UI_CapHeight(lt) + WP(10);
	if (!F->n) {   // none played in it: a dash, as the figures say
		px = x;
		o = Sc_Piece(Sc_In(t, 7 * SC_SWAP_STEP), &px);
		UI_TextAt(px, y + sq / 2 - UI_CapHeight(THead(WP(20), 0)) / 2, THead(WP(20), COL_WHITE), "-");
		PopAlpha(o);
		return y + sq;
	}
	for (i = SC_FORM - 1; i >= 0; i--) {   // the squares, oldest to newest, popping in down the row
		float e = Sc_In(t, 6 * SC_SWAP_STEP + (SC_FORM - 1 - i) * SC_SWAP_SQ), k = 0.6f + 0.4f * e;
		qwl_rect_t b = RCentered(Rect(x + (SC_FORM - 1 - i) * (sq + gap) + sq / 2, y + sq / 2, 0, 0), sq * k, sq * k);
		o = PushAlpha(e);
		if (i >= F->n) UI_NineSliceTint(b, WP(2), "rim-white", COL_FG_FAINT, 0.6f);
		else UI_NineSliceTint(b, WP(2), "rr-white", F->m[i]->won ? COL_WIN : COL_LOSS, F->m[i]->won ? 0.9f : 0.75f);
		PopAlpha(o);
	}
	return y + sq;
}

// Your latest games in the mode, a slip each (pressed: its report), SC_GAMES
// of them filling the column down to `bottom`: the result (in its colour) and
// score over the maps, the points it moved over how long ago. None yet (or
// not in: `state`): said so.
static void Sc_Games(float x, float y, float w, float bottom, const sc_form_t *F, qwl_ladder_state_t state, float t)
{
	qwl_text_t rt = THead(WP(15), COL_WHITE), mt = TLabel(WP(8), COL_FG_DIM);
	int i;
	float px = x, o = Sc_Piece(Sc_In(t, 2 * SC_SWAP_STEP), &px), gh;
	mt.track = 0.25f;
	y = Sc_Label(px, y, "LATEST GAMES");
	if (!F->n) {
		qwl_text_t nt = mt;
		if (state == QWL_LADDER_FAILED) nt.color = COL_LOSS;
		UI_TextAt(px, y + WP(4), nt, state == QWL_LADDER_READY ? "NO GAMES IN THIS MODE YET" : state == QWL_LADDER_FAILED ? "COULDN'T LOAD YOUR GAMES" : "LOADING...");
	}
	PopAlpha(o);
	gh = (bottom - y - (SC_GAMES - 1) * SC_GAME_GAP) / SC_GAMES;
	for (i = 0; i < F->n && i < SC_GAMES; i++, y += gh + SC_GAME_GAP) {   // down the column, one after another
		const qwl_pmatch_t *m = F->m[i];
		int id = HIT_PL_GAME0 + i, d = m->elo_before && m->elo_after ? m->elo_after - m->elo_before : 0, k;
		char maps[64] = "";
		const char *ago = UI_Upper(FmtAgo(m->when));
		float l1 = y + gh / 2 - WP(8), l2 = y + gh / 2 + WP(10), tx, rx, lw;
		qwl_rect_t r;
		px = x;
		o = Sc_Piece(Sc_In(t, (3 + i) * SC_SWAP_STEP), &px);
		r = Rect(px, y, w, gh);
		tx = r.x + WP(18);
		rx = r.x + r.w - WP(14);
		for (k = 0; k < m->map_count && k < 3; k++) { if (k) strlcat(maps, "  -  ", sizeof(maps)); strlcat(maps, UI_Upper(m->maps[k]), sizeof(maps)); }
		if (!maps[0]) strlcpy(maps, UI_Upper(m->map), sizeof(maps));
		UI_GrowBegin(id, r);   // under the pointer all of it grows a little
		UI_PlayerSlip(r, false);
		// the result and score; the points it moved at the right
		rt.color = m->won ? COL_WIN : COL_LOSS;
		lw = UI_TextAt(tx, l1 - UI_CapHeight(rt) / 2, rt, m->won ? "WON" : "LOST");
		rt.color = COL_WHITE;
		UI_TextAt(tx + lw + WP(10), l1 - UI_CapHeight(rt) / 2, rt, va("%d-%d", m->score_us, m->score_them));
		if (d) {
			qwl_text_t dt = THead(WP(14), d > 0 ? COL_WIN : COL_LOSS);
			const char *ds = va("%+d", d);
			UI_TextAt(rx - UI_TextWidth(dt, ds), l1 - UI_CapHeight(dt) / 2, dt, ds);
		}
		// the maps; how long ago at the right
		UI_TextAt(rx - UI_TextWidth(mt, ago), l2 - UI_CapHeight(mt) / 2, mt, ago);
		UI_TextFit(tx, l2 - UI_CapHeight(mt) / 2, mt, rx - UI_TextWidth(mt, ago) - WP(14) - tx, maps);
		pl_game_id[i] = m->id;
		if (m->id > 0) UI_Region(id, r);
		UI_GrowEnd();
		PopAlpha(o);
	}
}

// What's mode mi's in the box, `t` into its way in (< 0: in): where you
// stand in it, how it's going (from y), your latest games.
static void Sc_Content(float x, float y, float w, float gx, qwl_rect_t box, const qwl_profile_t *P, int mi, float t)
{
	qbool loaded = P->state == QWL_LADDER_READY;
	const qwl_pmode_t *pm = loaded && P->modes[mi].played ? &P->modes[mi] : NULL;
	sc_form_t F;
	Sc_Form(P, qwl_modes[mi].id, &F);
	if (loaded) Sc_Standing(x, box.y + WP(26), pm, mi, t);   // (till then: no standing to show, not "unranked")
	Sc_Season(x, y, w, &F, pm, mi, t);
	Sc_Games(gx, box.y + WP(26), SC_GAMES_W, box.y + box.h - WP(26), &F, P->state, t);
}

static void Draw_Showcase(qwl_rect_t box, float top, float e, float dt)   // top: the highest his head may go
{
	static qwl_profile_t P;
	qwl_me_t me = QWL_API_Me();
	int mi = Play_Picked();
	float x, w, gx, y, t, old = PushAlpha(e);
	box.y += WP(14) * (1 - e);
	x = box.x + SC_STAGE_W + SC_PAD;
	gx = box.x + box.w - SC_PAD - SC_GAMES_W;
	w = gx - SC_PAD - x;
	if (me.username[0]) QWL_API_Profile(me.username, &P);

	UI_Box(box, COL_ROW);
	UI_Fill(Rect(box.x + SC_STAGE_W, box.y + WP(24), 1, box.h - WP(48)), COL_RULE);   // the columns' edges
	UI_Fill(Rect(gx - SC_PAD, box.y + WP(24), 1, box.h - WP(48)), COL_RULE);
	Sc_Stage(Rect(box.x, box.y, SC_STAGE_W, box.h), top, e, dt);

	// another mode: what showed goes, the new comes in (the first time: it comes in with the page)
	if (mi != sc_mode) {
		sc_prev = sc_mode;
		sc_mode = mi;
		sc_t0 = UI_Now();
	}
	t = (float)(UI_Now() - sc_t0);
	// you (the same whatever the mode: still), the line under you
	y = Sc_Identity(x, box.y + WP(26), w, &me);
	UI_Region(HIT_PL_CARD, Rect(x, box.y, w, y - box.y + WP(10)));   // you: your profile
	y += WP(22);
	UI_Fill(Rect(x, y, w, 1), COL_RULE);
	y += WP(22);
	UI_ClipBegin(Rect(box.x + SC_STAGE_W + 1, box.y, box.w - SC_STAGE_W - 1, box.h));   // the pieces slide within the box
	if (sc_prev >= 0 && t < SC_SWAP_OUT) {
		qbool inert = qwl_ui.inert;
		float out = t / SC_SWAP_OUT, o = PushAlpha((1 - out) * (1 - out)), dx = -WP(40) * out * out;
		qwl_ui.inert = true;   // on its way out: not to be pressed
		Sc_Content(x + dx, y, w, gx + dx, box, &P, sc_prev, -1);
		qwl_ui.inert = inert;
		PopAlpha(o);
	}
	Sc_Content(x, y, w, gx, box, &P, mi, t);
	UI_ClipEnd();
	PopAlpha(old);
}

// Out of your match's server while it's on: a red badge under the modes —
// what's at stake and the time left (KTX's: its join budget before the game
// started, the forfeit after). Rejoining is the box's (under PLAY).
static void Draw_RejoinBadge(float cx, float y, float dt)
{
	float left = Match_RejoinLeft(), e, old, tw;
	qwl_text_t t = TLabel(WP(13), COL_WHITE);
	const char *what;
	qwl_rect_t r;
	if (left >= 0) badge_left = left;   // (going: what it last said, as it fades)
	badge_k = UI_Ease(badge_k, left >= 0 ? 1.0f : 0.0f, dt, 10.0f);
	if (badge_k < 0.01f) return;
	e = EaseOutCubic(badge_k);
	left = badge_left;
	t.track = 0.2f;
	what = left > 0 ? va("YOU LEFT YOUR MATCH  -  REJOIN WITHIN %s OR %s", FmtClock(left),
	                     Match_RejoinNoShow() ? "IT'S CALLED OFF AS A NO-SHOW" : "YOUR TEAM FORFEITS THE MAP")
	                : "TIME'S UP  -  YOUR TEAM MAY HAVE FORFEITED THE MAP";
	tw = UI_TextWidth(t, what) + WP(48);
	r = Rect(cx - tw / 2, y - WP(10) * (1 - e), tw, WP(PL_BADGE_H));
	old = PushAlpha(e);
	UI_Drop(r, 14, 0.6f);
	UI_Card(r, COL_LOSS);
	UI_TextBox(r, t, HA_CENTER, VA_MIDDLE, what);
	PopAlpha(old);
}

// Over the servers' bar: why the last search was refused; else, not in a
// queue, a hint; in your match on its server, the game as KTX has it. (Left
// it: the badge under the modes says what's at stake, the box under PLAY
// rejoins.)
static void Draw_QueueBar(float cx, float y)
{
	qwl_qstate_t qstate = Match_QueueState();
	qwl_text_t t = TLabel(WP(13), COL_FG_DIM);
	t.track = 0.3f;
	if (Match_Error()[0]) {   // the server said no to the last search (or ready, or vote): why
		qwl_text_t w = TLabel(WP(13), COL_LOSS);
		w.track = 0.2f;
		UI_TextBox(Rect(cx - WP(450), y, WP(900), WP(56)), w, HA_CENTER, VA_MIDDLE, UI_Upper(Match_Error()));
	}
	else if (qstate == Q_IDLE) UI_TextBox(Rect(cx - WP(300), y, WP(600), WP(56)), t, HA_CENTER, VA_MIDDLE, "PICK A QUEUE TO FIND A MATCH");
	else if (qstate == Q_INGAME && Match_RejoinLeft() < 0) {   // on its server: its game as KTX has it
		int mn, a, b;
		qwl_ktx_t ph = Match_GamePhase(&mn, &a, &b);
		UI_TextBox(Rect(cx - WP(450), y, WP(900), WP(56)), t, HA_CENTER, VA_MIDDLE,
		           ph == KTX_WARMUP ? "WARMUP  -  PRESS READY (OR TYPE READY IN THE GAME) WHEN YOU'RE SET"
		           : ph == KTX_COUNTDOWN ? "THE MATCH IS STARTING"
		           : ph == KTX_LIVE ? va("MATCH ON  -  %d MIN LEFT  -  %d : %d", mn, a, b)
		           : "YOUR MATCH IS ON  -  FINISH IT TO QUEUE AGAIN");
	}
}

// ---------------------------------------------------------------------------
// the servers' bar along the foot (the website's queue dock: Match_Servers):
// where you're matched is the whole search's, not a mode's, so it's the
// page's own, fixed under everything. Its left the world's regions, one at a
// time (the others say who's searching the picked mode there); the rest the
// region's servers, every one in a row, to take in or out — the busiest
// first, the down ones last (a server's city and how it stands in its
// tooltip). Searching, it shows but can't change.

// A chip's count: how many accept it, of the `need` a match of the picked
// mode takes ("2/4"); returns its width (drawn at `x` from the right when `draw`).
static float ServerChip_Count(float rx, float y, float h, const match_server_t *sv, int need, float px, qbool draw)
{
	qwl_text_t k = THead(px + WP(1), sv->waiting ? COL_WIN : COL_FG_DIM), kn = THead(px, COL_FG_2);
	const char *a = va("%d", sv->waiting), *b = va("/%d", need);
	float aw = UI_TextWidth(k, a), bw = UI_TextWidth(kn, b);
	if (draw) {
		float ky = y + (h - UI_CapHeight(k)) / 2;
		UI_TextAt(rx - bw, ky + UI_CapHeight(k) - UI_CapHeight(kn), kn, b);
		UI_TextAt(rx - bw - aw, ky, k, a);
	}
	return aw + bw;
}

// A chip's own width for its city at `px` (its flag, the name, its count).
static float ServerChip_Width(const match_server_t *sv, int need, float px)
{
	float right = sv->offline ? WP(16) : ServerChip_Count(0, 0, 0, sv, need, px, false) + WP(8);
	qwl_text_t t = THead(px, COL_FG);
	t.track = 0.06f;
	return WP(39) + UI_TextWidth(t, UI_Upper(sv->city)) + right + WP(10);
}

// A server's chip: its flag, its city (smaller should the row be full; whole
// in its tooltip), how many of those a match needs already accept it (a meter
// along its foot: "2/4", the picked mode's), or a red mark when it's down
// (faded). Yours the accent, softened into the bar (PL_SV_ON), its city
// white; the rest a step off it. `id` its region (none: locked); `tip`, its hover's.
static void Draw_ServerChip(qwl_rect_t c, const match_server_t *sv, int need, int id, int tip, float px)
{
	qwl_text_t t = THead(px, sv->offline ? COL_FG_FAINT : sv->on ? COL_WHITE : COL_FG);
	float hk = UI_HoverK(tip), right_x = c.x + c.w - WP(8), nx = c.x + WP(39);
	t.track = 0.06f;
	UI_NineSliceTint(c, QWL_RADIUS_SOFT, "rr-white", sv->on ? ColorMix(COL_ROW, COL_ACCENT, PL_SV_ON + 0.1f * hk) : ColorMix(COL_ROW_TOP, COL_ROW_HOT, hk), 1.0f);
	{
		float old = PushAlpha(sv->offline ? 0.3f : 1.0f);   // (down: faded)
		Draw_FlagH(c.x + WP(9), c.y + c.h / 2, WP(12), sv->flag);
		PopAlpha(old);
	}
	if (sv->offline) {   // down: a red mark where the count goes
		UI_Fill(Rect(right_x - WP(10), c.y + c.h / 2 - WP(1), WP(10), WP(2)), COL_LOSS);
		right_x -= WP(16);
	}
	else {
		right_x -= ServerChip_Count(right_x, c.y, c.h, sv, need, px, true) + WP(8);
		if (sv->waiting) UI_Fill(Rect(c.x + WP(4), c.y + c.h - WP(2), (c.w - WP(8)) * Clamp01((float)sv->waiting / max(1, need)), WP(2)), sv->waiting >= need ? COL_WIN : COL_ACCENT);   // how close a game is there
	}
	UI_TextFit(nx, c.y + (c.h - UI_CapHeight(t)) / 2, t, right_x - nx, UI_Upper(sv->city));
	if (UI_Hover() == tip)   // its city, and how it stands
		UI_Tooltip(va("%s  -  %s", UI_Upper(sv->city), sv->offline ? "DOWN" : sv->waiting ? va("%d OF %d SEARCHING%s", sv->waiting, need, sv->on ? "" : "  -  NOT PICKED") : sv->on ? "NOBODY SEARCHING YET" : "NOT PICKED"));
	if (id) UI_Region(id, c);
	else UI_Backdrop(tip, c);   // (locked, or down: not to press, still named on hover)
}

// `bar`: all along the foot, edge to edge; `x0`, `x1`: the page's content,
// what's in it kept to them.
static void Draw_ServerDock(qwl_rect_t bar, float x0, float x1, float e)
{
	match_continent_t cs[PL_CONTINENTS];
	match_server_t sv[QWL_REGIONS];
	int nc = Match_ServerContinents(cs, PL_CONTINENTS), n = Match_Servers(sv, QWL_REGIONS), i, need = 2 * qwl_modes[Play_Base()].team_size;
	qbool locked = Match_QueueState() != Q_IDLE;
	qwl_rect_t left = Rect(x0, bar.y, WP(PL_DOCK_REGION), bar.h), mid = Rect(left.x + left.w, bar.y, x1 - left.x - left.w, bar.h);
	float old = PushAlpha(e), x, cw = 0;

	UI_Fill(bar, COL_ROW);
	UI_Fill(Rect(bar.x, bar.y, bar.w, 1), COL_BOX_RIM);   // its top edge, crisp on the ground
	UI_Fill(Rect(mid.x, bar.y + WP(PL_DOCK_PAD), 1, bar.h - 2 * WP(PL_DOCK_PAD)), COL_BOX_RIM);

	// the regions
	for (i = 0, x = left.x; i < nc; i++) {
		qbool on = !strcmp(cs[i].id, Match_ServerContinent());
		qwl_text_t t = THead(WP(14), on ? COL_WHITE : !cs[i].available ? COL_FG_FAINT : UI_HoverK(HIT_SV_CONT0 + i) > 0.5f ? COL_FG : COL_FG_DIM);
		const char *name = cs[i].name;
		float w = UI_TextWidth(t, name), ty = bar.y + (bar.h - UI_CapHeight(t)) / 2, extra = cs[i].waiting && !on ? WP(18) : 0;
		t.track = 0.04f;
		UI_TextAt(x, ty, t, name);
		if (cs[i].waiting && !on) UI_TextAt(x + w + WP(5), ty, THead(WP(13), COL_WIN), va("%d", cs[i].waiting));
		if (on) UI_Fill(Rect(x, ty + UI_CapHeight(t) + WP(5), w, WP(2)), COL_ACCENT);
		if (cs[i].available && !on && !locked) UI_Region(HIT_SV_CONT0 + i, Rect(x - WP(6), bar.y, w + extra + WP(12), bar.h));
		strlcpy(pl_cont_drawn[i], cs[i].id, sizeof(pl_cont_drawn[0]));
		x += w + extra + WP(16);
	}

	// its servers, all of them in a row, the busiest first: each as wide as
	// its name needs, what's left shared out (to PL_SV_CHIP_MAX); too many to
	// fit, the names a size smaller till they do (never cut)
	{
		float room = mid.w - 2 * WP(PL_DOCK_PAD) - (n - 1) * WP(6), px = WP(12), need_w = 0, share;
		for (; px >= WP(9); px -= WP(0.5f)) {
			for (need_w = 0, i = 0; i < n; i++) need_w += ServerChip_Width(&sv[i], need, px);
			if (need_w <= room) break;
		}
		px = max(px, WP(9));
		share = n ? max(0, room - need_w) / n : 0;
		for (i = 0, x = mid.x + WP(PL_DOCK_PAD); i < n; i++, x += cw + WP(6)) {
			cw = ServerChip_Width(&sv[i], need, px) + share;
			cw = min(WP(PL_SV_CHIP_MAX), cw);
			strlcpy(pl_sv_drawn[i], sv[i].id, sizeof(pl_sv_drawn[0]));
			Draw_ServerChip(Rect(x, bar.y + WP(PL_DOCK_PAD), cw, WP(PL_SV_CHIP_H)), &sv[i], need, sv[i].offline || locked ? 0 : HIT_SV_ROW0 + i, HIT_SV_ROW0 + i, px);
		}
	}
	if (!n && Match_ServersFailed()) UI_TextBox(mid, TLabel(WP(10), COL_LOSS), HA_CENTER, VA_MIDDLE, "COULDN'T GET THE SERVER LIST  -  TRYING AGAIN SHORTLY");
	else if (!n) UI_TextBox(mid, TLabel(WP(10), COL_FG_FAINT), HA_CENTER, VA_MIDDLE, Match_ServersKnown() ? "NO SERVERS IN THIS REGION RIGHT NOW" : "FINDING THE SERVERS...");
	PopAlpha(old);
}

// ---------------------------------------------------------------------------
// SEASON MAPS (the square button under the queues), the website's modal: a
// tab per queue (opening on the one picked) and its maps this season as
// tiles. A premade team plays its solo mode's pool (Match_PoolOf): no tab of
// its own, the solo one says so. The pools are the lobby vote's.

#define PM_W     WP(1040)   // the modal across...
#define PM_PAD   WP(36)     // ...its margins
#define PM_COLS  4          // the maps, this many a row...
#define PM_GAP   WP(14)     // ...this far apart
#define PM_TAB_H WP(34)     // the queues' tabs
TRANSIENT static qbool pm_open;              // up (it eases in and out: pm_k)
TRANSIENT static float pm_k;
TRANSIENT static int   pm_tab = -1;          // the pool shown (an index into pm_maps); -1: the picked queue's, once they're in
TRANSIENT static qwl_glide_t pm_glide;       // the tabs' wash
TRANSIENT static qwl_season_maps_t pm_maps;  // a snapshot: QWLA_CacheGet copies only what's newer

static void Pm_Open(void)
{
	pm_open = true;
	pm_tab = -1;
	pm_glide.live = false;
	UI_Sound(QWL_SND_CONFIRM);
}

static void Pm_Close(void)
{
	pm_open = false;
	UI_Sound(QWL_SND_BACK);
}

// A mode's label by its id, else the id.
static const char *Pm_Label(const char *id)
{
	int i;
	for (i = 0; i < QWL_MODES; i++) if (!strcmp(qwl_modes[i].id, id)) return qwl_modes[i].label;
	return id;
}

// The premade team playing pool `id` too, else NULL.
static const char *Pm_Team(const char *id)
{
	char pool[16];
	int i;
	for (i = 0; i < QWL_MODES; i++) {
		Match_PoolOf(i, pool, sizeof(pool));
		if (strcmp(qwl_modes[i].id, id) && !strcmp(pool, id)) return qwl_modes[i].label;
	}
	return NULL;
}

// A map: its screenshot, its place in the pool top left, its name along the foot.
static void Pm_Tile(qwl_rect_t r, const char *map, int i)
{
	qwl_text_t nt = THead(WP(20), COL_WHITE), num = TLabel(WP(9), COL_WHITE);
	qwl_rect_t chip = Rect(r.x + WP(10), r.y + WP(10), WP(28), WP(18));
	Draw_MapShot(r, map, NULL);
	UI_NineSliceTint(chip, WP(4), "rr-white", COL_BLACK, 0.6f);
	UI_TextBox(chip, num, HA_CENTER, VA_MIDDLE, va("%02d", i + 1));
	Draw_ShadowText(r.x + WP(14), r.y + r.h - WP(14) - UI_CapHeight(nt), nt, r.w - WP(28), UI_Upper(map));
}

// One line in the middle of the maps' room (none, failed).
static void Pm_Note(qwl_rect_t room, const char *line)
{
	UI_TextBox(room, TLabel(WP(11), COL_FG_DIM), HA_CENTER, VA_MIDDLE, line);
}

static void Draw_SeasonMaps(float dt)
{
	static qwl_season_t season;
	const char *tabs[QWL_POOL_MODES], *team, *title;
	qwl_text_t eb = TLabel(WP(10), COL_ACCENT), tt = THead(WP(34), COL_WHITE), ds = TBody(WP(13), COL_FG_2), it = TLabel(WP(10), COL_FG_2);
	float tw = (PM_W - 2 * PM_PAD - (PM_COLS - 1) * PM_GAP) / PM_COLS, th = tw / SHOT_ASPECT, gh, h, x, y, a;
	int n = 0, rows = 2, i;
	qwl_rect_t card;
	pm_k = UI_Ease(pm_k, pm_open ? 1.0f : 0.0f, dt, 12.0f);
	if (pm_k < 0.01f) return;
	QWL_API_SeasonMaps(&pm_maps);
	QWL_API_Season(&season);
	if (pm_maps.state == QWL_LADDER_READY) n = min(pm_maps.count, QWL_POOL_MODES);
	if (pm_tab < 0 && n) {   // in: open on the picked queue's pool, else the first
		char want[16];
		Match_PoolOf(Play_Picked(), want, sizeof(want));
		for (pm_tab = 0, i = 0; i < n; i++) if (!strcmp(pm_maps.modes[i].mode, want)) pm_tab = i;
	}
	if (pm_tab >= n) pm_tab = n ? 0 : -1;
	for (i = 0; i < n; i++) rows = max(rows, (pm_maps.modes[i].count + PM_COLS - 1) / PM_COLS);   // as tall as the biggest pool: a tab never changes it
	gh = rows * th + (rows - 1) * PM_GAP;
	eb.track = it.track = 0.32f;
	h = PM_PAD + UI_CapHeight(eb) + WP(14) + UI_CapHeight(tt) + WP(16) + UI_CapHeight(ds) + WP(26) + PM_TAB_H + WP(22)
	  + UI_CapHeight(it) + WP(16) + gh + WP(28) + WP(38) + PM_PAD;

	a = PushAlpha(pm_k);
	UI_Fill(Rect(-qwl_ui.ox, 0, CW + 2 * qwl_ui.ox, CH), QWL_RGB(QWL_HEX_SHADE, 200));
	UI_Backdrop(HIT_PM_OUT, Rect(-qwl_ui.ox, 0, CW + 2 * qwl_ui.ox, CH));   // outside it: closes it
	card = ROffset(RCentered(Rect(0, 0, CW, CH), PM_W, h), 0, WP(16) * (1 - pm_k));
	UI_Drop(card, 30, 1.0f);
	UI_Box(card, COL_ROW);
	UI_Backdrop(HIT_MODAL, card);   // on it: nothing under it

	x = card.x + PM_PAD;
	y = card.y + PM_PAD;
	UI_TextAt(x, y, eb, "SEASON MAPS");
	y += UI_CapHeight(eb) + WP(14);
	title = season.number <= 0 ? "THIS SEASON" : season.name[0] ? UI_Upper(season.name) : va("SEASON %d", season.number);
	UI_TextFit(x, y, tt, card.w - 2 * PM_PAD, title);
	y += UI_CapHeight(tt) + WP(16);
	UI_TextAt(x, y, ds, "The maps each queue plays. Every match's map vote is drawn from its queue's pool.");
	y += UI_CapHeight(ds) + WP(26);
	for (i = 0; i < n; i++) tabs[i] = Pm_Label(pm_maps.modes[i].mode);
	if (n > 1) UI_Chips(x, y, PM_TAB_H, WP(12), tabs, n, pm_tab, HIT_PM_TAB0, 0, &pm_glide, dt);
	y += PM_TAB_H + WP(22);

	if (pm_tab >= 0) {   // the pool: how many, who else plays it; its maps
		const qwl_mode_pool_t *P = &pm_maps.modes[pm_tab];
		float w = UI_TextAt(x, y, it, va("%d %s IN ROTATION", P->count, P->count == 1 ? "MAP" : "MAPS"));
		if ((team = Pm_Team(P->mode)) != NULL) UI_TextAt(x + w + WP(12), y, TLabel(WP(10), COL_FG_DIM), va("-  %s PLAYS THIS POOL TOO", UI_Upper(team)));
		y += UI_CapHeight(it) + WP(16);
		for (i = 0; i < P->count; i++) Pm_Tile(Rect(x + (i % PM_COLS) * (tw + PM_GAP), y + (i / PM_COLS) * (th + PM_GAP), tw, th), P->maps[i], i);
		if (!P->count) Pm_Note(Rect(x, y, card.w - 2 * PM_PAD, gh), "NO MAPS HAVE BEEN CHOSEN FOR THIS SEASON YET");
	}
	else {
		y += UI_CapHeight(it) + WP(16);
		if (pm_maps.state == QWL_LADDER_FAILED) Draw_Fetch(Rect(x, y, card.w - 2 * PM_PAD, gh), pm_maps.state, "THE MAP POOLS", pm_maps.error);
		else if (pm_maps.state == QWL_LADDER_READY) Pm_Note(Rect(x, y, card.w - 2 * PM_PAD, gh), "NO MAPS HAVE BEEN CHOSEN FOR THIS SEASON YET");
		else for (i = 0; i < 2 * PM_COLS; i++) UI_Card(Rect(x + (i % PM_COLS) * (tw + PM_GAP), y + (i / PM_COLS) * (th + PM_GAP), tw, th), COL_ROW_HOT);   // coming: their places
	}
	UI_Button(HIT_PM_CLOSE, Rect(card.x + card.w - PM_PAD - WP(120), card.y + card.h - PM_PAD - WP(38), WP(120), WP(38)), BTN_MUTED, "CLOSE", 0);
	PopAlpha(a);
}

// Up, it has the keys: ESC closes it, the arrows step through its tabs.
static qbool Pm_Key(int key)
{
	int n = pm_maps.state == QWL_LADDER_READY ? min(pm_maps.count, QWL_POOL_MODES) : 0;
	if (key == K_ESCAPE || key == K_BACKSPACE) Pm_Close();
	else if ((key == K_LEFTARROW || key == K_RIGHTARROW) && n > 1 && pm_tab >= 0) {
		pm_tab = (pm_tab + (key == K_RIGHTARROW ? 1 : n - 1)) % n;
		UI_Sound(QWL_SND_TICK);
	}
	return true;
}

static void Draw_Play(float dt)
{
	float x0 = WP(70), x1 = CW - WP(70), th = WP(84), gap = WP(14), cx = CW / 2;
	float tw = (x1 - x0 - (MATCH_BASES - 1) * gap) / MATCH_BASES, ty = BAR_H + WP(28), top = ty + th + WP(46);
	float bar = PAGE_BOTTOM - WP(PL_DOCK_H) - WP(64);   // what the search is doing, over the servers' bar
	int i;

	Match_WatchWaiting();   // who's searching (the tiles and cards say)

	if (login_pass.text[0]) {
		// never keep a password around once we're in
		memset(login_pass.text, 0, sizeof(login_pass.text));
		login_pass.pos = 0;
	}
	// the modes drop in, one after another
	for (i = 0; i < MATCH_BASES; i++) {
		float e = In(0.05f + 0.05f * i, 0.35f), old = PushAlpha(e);
		Draw_ModeTile(i, Rect(x0 + i * (tw + gap), ty - WP(16) * (1 - e), tw, th));
		PopAlpha(old);
	}
	// low in the room: the showcase a little over what the search is doing, the mode's column
	// down to it; his head up as far as the modes allow
	Draw_Showcase(Rect(cx - SC_STAGE_W / 2, bar - WP(64) - SC_H, x1 - (cx - SC_STAGE_W / 2), SC_H), top, In(PL_LIGHT_AT, 0.6f), dt);   // (with his light): he stands in the room's middle
	Draw_Left(x0, bar - WP(64), In(0.2f, 0.45f));   // its foot on the showcase's
	Draw_QueueBar(cx, bar);   // the servers' bar all along the foot, what the search is doing over it
	Draw_ServerDock(Rect(-qwl_ui.ox, PAGE_BOTTOM - WP(PL_DOCK_H), CW + 2 * qwl_ui.ox, WP(PL_DOCK_H)), x0, x1, In(0.32f, 0.45f));
	Draw_RejoinBadge(cx, ty + th + WP(12), dt);
}

// ---------------------------------------------------------------------------
// the page

static qbool Play_Click(int id)
{
	if (id >= HIT_TILE0 && id <= HIT_TILE_LAST) {
		if (Play_Base() != id - HIT_TILE0) {   // queued or not: browsing (the queues you're in are the match's state's)
			Match_Pick(id - HIT_TILE0);
			UI_Sound(QWL_SND_TICK);
		}
	}
	else if (id >= HIT_CARD0 && id <= HIT_CARD_LAST) {
		int q[PL_QUEUES], n = Queues(Play_Base(), q), pick = id - HIT_CARD0;
		if (pick >= n) return true;
		if (Match_QueueState() == Q_IDLE) Match_Pick(q[pick]);
		Match_QueueToggle(q[pick]);   // start, join or leave (one that doesn't fit does nothing)
	}
	else if (id >= HIT_SV_CONT0 && id <= HIT_SV_CONT_LAST) {
		Match_PickContinent(pl_cont_drawn[id - HIT_SV_CONT0]);
		UI_Sound(QWL_SND_TICK);
	}
	else if (id >= HIT_SV_ROW0 && id <= HIT_SV_ROW_LAST) {
		Match_ToggleServer(pl_sv_drawn[id - HIT_SV_ROW0]);
		UI_Sound(QWL_SND_TICK);
	}
	else if (id == HIT_PL_CARD) Profile_Open(NULL);
	else if (id == HIT_PL_LADDER) Ladder_Open(Play_Base());
	else if (id == HIT_PL_MAPS) Pm_Open();
	else if (id == HIT_PM_OUT || id == HIT_PM_CLOSE) Pm_Close();
	else if (id >= HIT_PM_TAB0 && id <= HIT_PM_TAB_LAST) {
		pm_tab = id - HIT_PM_TAB0;
		UI_Sound(QWL_SND_TICK);
	}
	else if (id >= HIT_PL_GAME0 && id <= HIT_PL_GAME_LAST) {
		if (pl_game_id[id - HIT_PL_GAME0] > 0) MatchReport_Open(pl_game_id[id - HIT_PL_GAME0]);
	}
	else return false;
	return true;
}

static qbool Play_Key(int key, wchar unichar)
{
	if (pm_open) return Pm_Key(key);
	switch (key) {
		case K_LEFTARROW:
		case K_RIGHTARROW:
			Match_Pick((Play_Base() + (key == K_RIGHTARROW ? 1 : MATCH_BASES - 1)) % MATCH_BASES);
			return true;
		case '1': case '2': case '3': case '4': case '5': case '6': case '7': case '8': case '9':
			if (key - '1' >= MATCH_BASES) return false;
			Match_Pick(key - '1');   // a mode across the top, by its place
			return true;
		case K_ENTER:
		case K_SPACE:
			Match_QueuePrimary();
			return true;
		case K_BACKSPACE:   // out of the search (a match found is declined in its modal: Match_QueueDecline)
			if (Match_QueueState() == Q_SEARCHING) Match_QueuePrimary();
			return true;
		default:
			return false;
	}
}


// Ahead of the first visit: him read and his textures
// loading, so the page arrives with him on it, not a stall.
static void Play_Prefetch(void)
{
	UI_PreloadModel(QWL_HERO_MODEL);
	UI_Preload("light-band");   // the light he arrives in
	Match_PrefetchModeArt();   // the modes' art, and the paint behind it
	QWL_API_SeasonMaps(&pm_maps);   // SEASON MAPS: its pools there when it opens
}

// The ground's colour: the picked mode's.
static color_t Play_Ground(void)
{
	return Match_PickedColor();
}

// The ground turning into his lit stage (after Overwatch's: smaller cells,
// soft, fading into a haze) over his arrival's light itself: from its coming on
// till it's down to its tail (PL_LIGHT_MAIN), most of it while it's brightest.
static float Play_Stage(void)
{
	return EaseOutCubic(Clamp01((PageClock() - PL_LIGHT_AT) / PL_LIGHT_MAIN));
}

const qwl_page_t page_play = { .draw = Draw_Play, .click = Play_Click, .key = Play_Key, .prefetch = Play_Prefetch, .ground = Play_Ground, .stage = Play_Stage,
                               .overlay = Draw_SeasonMaps };

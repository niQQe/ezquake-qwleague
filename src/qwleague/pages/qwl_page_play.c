/*
QWLeague screen — PLAY: a room of its own
(the shell cross-fades its own ground in; the PLAY tab goes quiet, a
flare running out along the bar as you arrive). The modes across the top as
tiles, each with its own living art (the one picked in its colour, over its
paint); under them on the left the mode's title and its queues (ranked, the
Quick Play) — click one to join it, more to join several that fit together —
and, the last card under them, the custom game (a private lobby, set to the
mode you're on: while you're in one PLAY is that lobby,
qwl_page_play_custom.c); beside them your showcase (Draw_Showcase):
the warrior, live, as you've dressed him (PROFILE > CUSTOMIZATION), arriving
in a column of light, and you as your profile shows you, with how the mode's
going for you. The queues you're in are the shell's box at the foot
(Draw_QueueBox), on every page. In a match, PLAY is that match instead
(Room_Draw: the lobby's look, its game on). The servers' bar along the foot
and SEASON MAPS are files of their own (qwl_page_play.h).
*/

#include "qwl_page_play.h"

#define PL_LEFT_W     WP(470)    // the left column (the mode, its queues) across...
#define PL_LEFT_HEAD  WP(150)    // ...its head (the mode's name, SELECT A QUEUE) over its queues...
#define PL_TOOL       WP(48)     // ...the square buttons under them (the season's maps, the mode's ladder), right-aligned
#define PL_ORB_W      WP(150)    // ...1on1's THE ORB on the left of them, this wide
#define PL_LOCKED     0.65f      // a queue that can't join the ones you're in: this much of the ground laid over it
#define PL_PICKED_TONE 0.5f      // a picked tile's plate: its mode's colour toned this far toward a plate's (the paint behind its art shows)
TRANSIENT static qwl_art_clock_t art_clock = ART_CLOCK_INIT;   // the tile whose art is playing (the pointer on it), since when
TRANSIENT static int pl_view;   // what PLAY showed last frame: 1 the queues, 2 a custom lobby (0: not yet)

// The queue picked (the match's state keeps it: a search from nothing starts
// there) — a mode across the top, its premade team, or its Quick Play queue —
// and the mode it shows (a premade team: the mode across the top it's under).
int Play_Picked(void)
{
	return Match_Picked() & ~MATCH_QUICK;
}

// ...the mode across the top it's under.
static int Play_Base(void)
{
	return Match_BaseOf(Play_Picked());
}
// ---------------------------------------------------------------------------
// drawing


// A base mode's queues (PL_QUEUES at most): ranked solo, and Quick Play if it
// has it (the mode's index with MATCH_QUICK set; the premade teams are gone
// from the server: a custom game is the card after them). Returns how many.
static int Queues(int base, int *out)
{
	int n = 0;
	out[n++] = base;
	if (qwl_modes[base].quick_play) out[n++] = base | MATCH_QUICK;
	return n;
}

// An element's entrance, `delay` into the page's, over `dur`: 0..1.
static float In(float delay, float dur)
{
	return ArriveIn(PageClock(), delay, dur);
}

// Your name on the page: your account's (as you wrote it), "YOU" till it's in.
static const char *Pl_Me(const qwl_me_t *me)
{
	return me->state == QWL_ME_READY ? me->username : "YOU";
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
	UI_Card(r, COL_PILL);
	UI_PicTint(Rect(r.x + WP(10), r.y + (h - ic) / 2, ic, ic), "icon-users", n > 0 ? COL_WIN : COL_FG_DIM, 1.0f);
	UI_TextBox(Rect(r.x + WP(10) + ic + WP(6), r.y, w, h), t, HA_LEFT, VA_MIDDLE, s);
}

// A mode tile's art at its right (Match_DrawModeArtRight), cut to the whole
// tile's rounded corners so nothing ends on a line: under the pointer (not
// picked) it plays; picked, its end over its paint; else still and grey.
static void Draw_TileArt(int base, qwl_rect_t tile)
{
	qbool picked = Play_Base() == base, play = UI_Hover() == HIT_TILE0 + base && !picked;   // under the pointer, not picked
	float t = Match_ModeArtTime(&art_clock, base, play);
	Match_DrawModeArtRight(base, tile, tile, t, !picked && (!play || t <= 0));   // still and grey: not picked, nor yet playing
}

static void Draw_ModeTile(int i, qwl_rect_t r)
{
	const qwl_mode_t *m = &qwl_modes[i];
	qbool sel = Play_Base() == i;
	float k = UI_HoverK(HIT_TILE0 + i);
	float rim = sel ? 1.0f : k;

	UI_Region(HIT_TILE0 + i, r);
	UI_GrowBegin(HIT_TILE0 + i, r);
	if (sel) UI_Card(r, HexMix(Match_ModeHex(i), QWL_HEX_BOX, PL_PICKED_TONE));   // picked: its mode's colour
	else UI_Box(r, COL_ROW);
	Draw_TileArt(i, r);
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

// A card of the mode's column: a block at its left (its glyph, or its icon),
// what it is on the plate. Under the pointer the plate turns white and says
// what a press does with an arrow, bottom right; it stays white while it's
// yours. Locked, it's sunk under the ground's colour and can't be pressed.
typedef struct {
	const char *glyph, *icon;         // on its block: the glyph, or (none) the icon
	const char *name, *sub, *does;    // what it is, under it, what a press does
	color_t tone;                     // its colour: the block's (quiet: the glyph's, on a dark block), yours' tick and sub
	qbool quiet, mine, locked;
	int waiting;                      // who's searching it (< 0: not said)
} pl_card_t;

static void Draw_Card(int id, qwl_rect_t r, const pl_card_t *c)
{
	float k = c->locked ? 0.0f : UI_HoverK(id), bw = r.h * 1.25f, lit = c->mine ? 1.0f : k, ic = WP(30);   // lit: how white
	qbool ink = lit > 0.5f;   // dark text once it's more white than not
	qwl_text_t nt = THead(WP(26), ink ? COL_INK : COL_WHITE), st = TLabel(WP(12), c->mine ? c->tone : ink ? COL_INK : COL_FG_2);

	st.track = 0.2f;
	if (!c->locked) UI_Region(id, r);
	UI_GrowBegin(id, r);
	// the card's one rounded shape, cut in two where the block meets the plate:
	// the plate (white as it lights) right of the cut, the block (its colour;
	// quiet, a dark one) left of it. One outline: no corner rounds at the cut,
	// and nothing under the block's edge to show through it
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
	if (c->quiet) UI_Box(r, COL_ROW_HOT);
	else UI_Card(r, c->tone);
	UI_ClipEnd();
	if (c->mine) UI_PicTint(Rect(r.x + r.w - WP(36), r.y + WP(14), WP(20), WP(20)), "icon-check", c->tone, 1.0f);   // yours: ticked
	if (c->waiting >= 0) Draw_Waiting(r.x + r.w - (c->mine ? WP(48) : WP(16)), r.y + WP(11), c->waiting);   // who's searching it
	if (c->glyph) UI_TextBox(Rect(r.x, r.y, bw, r.h), THead(WP(38), c->quiet ? c->tone : COL_WHITE), HA_CENTER, VA_MIDDLE, c->glyph);
	else UI_PicTint(RCentered(Rect(r.x, r.y, bw, r.h), ic, ic), c->icon, c->quiet ? c->tone : COL_WHITE, 1.0f);
	UI_TextAt(r.x + bw + WP(26), r.y + r.h / 2 - UI_CapHeight(nt) - WP(6), nt, c->name);
	UI_TextAt(r.x + bw + WP(26), r.y + r.h / 2 + WP(8), st, c->sub);
	if (!c->locked && k > 0.01f) {   // what a press does (PLAY, ADD, LEAVE; CREATE), the arrow nudging on
		qwl_text_t pt = TLabel(WP(13), COL_INK);
		float o = PushAlpha(k), cw = WP(12), right = r.x + r.w - WP(20), ty, cap;
		pt.track = 0.3f;
		cap = UI_CapHeight(pt);
		ty = r.y + r.h - WP(16) - cap;
		UI_TextAt(right - cw - WP(8) - UI_TextWidth(pt, c->does), ty, pt, c->does);
		UI_PicTint(Rect(right - cw + WP(4) * k, ty + cap / 2 - cw / 2, cw, cw), "icon-chevron", COL_INK, 1.0f);
		PopAlpha(o);
	}
	if (c->locked && !c->mine) UI_Card(r, QWL_RGB(QWL_HEX_BG, (int)(255 * PL_LOCKED)));   // can't be pressed: sunk (yours stays lit)
	UI_GrowEnd();
}

// Whether an admin has paused matchmaking for you (an admin may still search:
// the API lets them, the match a test).
static qbool Play_Shut(void)
{
	return Match_Paused() && !Me_Now()->is_admin;
}

// A queue's card: the mode's colour on its block (Quick Play's, quieter) with
// who's on a side, who's searching it; white while it's your queue, searching
// (it says so; the time's in the box at the foot). Matchmaking paused, every
// one's locked, a pause on its block, PAUSED under it.
static void Draw_QueueCard(int slot, int q, int base, qwl_rect_t r)   // base: the mode tile it's shown under (its colour)
{
	qwl_qstate_t qstate = Match_QueueState();
	pl_card_t c;
	memset(&c, 0, sizeof(c));
	c.mine = qstate != Q_IDLE && Match_QueueIndex(q) >= 0;
	// searching, a queue that can't join yours is locked (solo and premade
	// don't mix); once a match is found, all of them are
	c.locked = qstate == Q_SEARCHING ? !c.mine && !Match_QueueFits(q) : qstate != Q_IDLE;
	c.does = qstate == Q_IDLE ? "PLAY" : c.mine ? "LEAVE" : "ADD";
	c.quiet = (q & MATCH_QUICK) != 0;
	c.tone = Match_ModeColor(base, 255);
	c.glyph = Match_QueueGlyph(q);
	c.name = Match_ModeName(q);
	c.sub = !c.mine ? Match_QueueSub(q) : qstate == Q_SEARCHING ? "IN QUEUE" : "MATCH FOUND";
	c.waiting = Match_WaitingKnown() ? Match_Waiting(q) : -1;
	if (qstate == Q_IDLE && Play_Shut()) {
		c.locked = true;
		c.glyph = NULL;
		c.icon = "icon-pause";
		c.sub = "PAUSED";
		c.waiting = -1;
	}
	Draw_Card(HIT_CARD0 + slot, r, &c);
}

// The custom game's card, the last of the column: its lock on its own colour
// (PlayCustom_Tone), named for the mode you're on where a lobby takes it (a
// press makes one set to it: PlayCustom_Enter; it's the captain's to change
// there). Sunk while you search or a match is on: it can't, then.
static void Draw_CustomCard(int base, qwl_rect_t r)
{
	pl_card_t c;
	memset(&c, 0, sizeof(c));
	c.locked = Match_QueueState() != Q_IDLE;
	c.does = PlayCustom_Up() ? "OPEN" : "CREATE";
	c.tone = PlayCustom_Tone();
	c.icon = "icon-lock";
	c.name = PlayCustom_Takes(base) ? va("CUSTOM %s", UI_Upper(qwl_modes[base].label)) : "CUSTOM GAME";
	c.sub = PlayCustom_Up() ? "YOUR LOBBY" : "PRIVATE LOBBY  -  INVITE ONLY  -  NO POINTS";
	c.waiting = -1;
	Draw_Card(HIT_PL_CUSTOM, r, &c);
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
// QUEUE, its queues, the custom game's card after them, its square buttons
// under the last (to the right, spaced as the cards are). Laid out for the
// most cards a mode has, so the name stands at one height whichever mode it is.
static void Draw_LeftContent(int base, float x, float bottom)
{
	int q[PL_QUEUES], n = Queues(base, q), i;
	float w = PL_LEFT_W, ch = WP(104), gap = WP(12), y = bottom - (PL_LEFT_HEAD + PL_CARDS * (ch + gap) + PL_TOOL);
	qbool paused = Match_Paused();
	qwl_text_t k = TLabel(WP(15), paused ? COL_GOLD : Match_ModeColor(base, 255));
	k.track = 0.3f;
	UI_TextAt(x, y, THead(WP(84), COL_WHITE), UI_Upper(qwl_modes[base].label));
	UI_TextAt(x, y + WP(98), k, !paused ? "SELECT A QUEUE" : Play_Shut() ? "MATCHMAKING IS PAUSED" : "PAUSED  -  ADMIN BYPASS");
	y += PL_LEFT_HEAD;
	for (i = 0; i < n; i++) Draw_QueueCard(i, q[i], base, Rect(x, y + i * (ch + gap), w, ch));
	Draw_CustomCard(base, Rect(x, y + n * (ch + gap), w, ch));
	y += (n + 1) * (ch + gap);
	if (base == Match_ModeIndex("1on1")) PlayOrb_Button(Rect(x, y, PL_ORB_W, PL_TOOL));   // (the orb's mode: its intro again)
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

// Your hero: the warrior (Draw_Hero), standing in your
// showcase (Draw_Showcase) in the mode's light, as you've dressed him in
// PROFILE > CUSTOMIZATION.
#define PL_HERO_H     WP(540)   // his box: he stands about this tall (less where the page is short)
TRANSIENT static qwl_gaze_t hero_look;  // his eyes on the pointer

// As PLAY opens the light comes
// up quick, white whatever the mode, from over his head to the floor: soft
// bands of all widths side by side, each swelling and stretching at its own
// pace, the widest and brightest in the middle with a near-white heart; short
// faint streaks sliding down them; small upright cards of light rising
// through it, soft white, some outlined, some faintly filled. Up, it fades at
// once, and he's there behind it, fading in. On the page clock: a stall can't
// eat it. In order: the room built, a beat, then the light, stretched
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
// your showcase (your warrior and your player card in one): a box
// from the queues to the right edge, in three columns. Its left your
// warrior's stage — him, live, as you've dressed him, in the mode's light,
// arriving in his column of it, his head and shoulders over the box's top.
// It stands in the middle of the room; the box runs from it to the right edge. Its middle you, as your profile shows you (your
// card, name and flag, tier, points, ladder place: pressed, your profile) over
// how the picked queue's mode is going for you — win rate, record, the
// streak you're on, your rating, your last games. Its right your latest games
// (pressed: their reports).

#define SC_H        WP(360)    // the box: this tall
#define SC_STAGE_W  WP(300)    // the stage across (the room's middle)
#define SC_GAMES_W  WP(270)    // the latest games' column across
#define SC_PAD      WP(24)     // the columns' margins
#define SC_CARD     WP(100)    // your card's width (3:4)
#define SC_FORM     15         // results in the form strip at most (only those played)
#define SC_CHIP     WP(22)     // ...a result's chip (W or L on it) this big...
#define SC_CHIP_GAP WP(5)      // ...this far apart
#define SC_GAME_GAP WP(5)      // between the latest games (they share the column's height)
TRANSIENT static int pl_game_id[SC_GAMES];   // a latest game's row -> its match, as drawn
TRANSIENT static qwl_profile_t sc_profile;  // yours, a snapshot: QWLA_CacheGet copies only what's newer

// Another mode picked: what showed goes (left, fading, quick);
// the new comes in from the right a piece at a time — you, the figures one
// after another, the last games' chips popping in down the row, the games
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

// How the picked mode's going lately (your profile's last ranked matches in
// it this season, not Quick Play's or a season gone by):
// the last SC_FORM, newest first; the streak (+ won, - lost in a row).
typedef struct { int n, streak; const qwl_pmatch_t *m[SC_FORM]; } sc_form_t;

TRANSIENT static qwl_season_t sc_season;   // a snapshot (QWLA_CacheGet copies only what's newer): the season on now

// How many placement games a season's mode starts with (0: not known yet).
static int Sc_PlacementGames(void)
{
	QWL_API_Season(&sc_season);
	return sc_season.state == QWL_LADDER_READY ? sc_season.placement_games : 0;
}

// When the season on now began (0: none on, or not known yet: every game counts).
static double Sc_SeasonStart(void)
{
	QWL_API_Season(&sc_season);
	return sc_season.state == QWL_LADDER_READY && sc_season.number > 0 ? sc_season.starts_at : 0;
}

static void Sc_Form(const qwl_profile_t *P, const char *mode, sc_form_t *f)
{
	double since = Sc_SeasonStart();
	int i;
	memset(f, 0, sizeof(*f));
	for (i = 0; i < P->match_count && f->n < SC_FORM; i++) {
		const qwl_pmatch_t *m = &P->matches[i];
		if (strcasecmp(m->mode, mode) || m->type != QWL_GT_SOLO || m->when < since) continue;   // (the ladder's, this season's)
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

#define SC_FIGURE_PX 28   // a season figure's size (Sc_Figure; QWLR's emblem sized to it)

// One figure: big over its name, from x, each centred on the wider's middle;
// returns the wider's width.
static float Sc_Figure(float x, float y, const char *value, color_t c, const char *label)
{
	qwl_text_t v = THead(WP(SC_FIGURE_PX), c), l = TLabel(WP(8), COL_FG_DIM);
	float w, lw;
	l.track = 0.3f;
	w = UI_TextWidth(v, value);
	lw = UI_TextWidth(l, label);
	w = max(w, lw);
	UI_TextBox(Rect(x, y, w, 0), v, HA_CENTER, VA_TOP, value);
	UI_TextBox(Rect(x, y + UI_CapHeight(v) + WP(12), w, 0), l, HA_CENTER, VA_TOP, label);
	return w;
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
	Draw_Hero(cx, foot, hh, 0, mc, &hero_look, 1, Hero_WearList(-1), dt, he);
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
	qwl_text_t nt = TName(SC_NAME_PX, COL_WHITE);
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
	nw = UI_TextWidth(nt, Pl_Me(me));
	nw = min(nw, x + w - WP(30) - nx);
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
// Not played in it: the unranked badge, and said so; still in placement: the
// same badge, IN PLACEMENT, how far through it you are.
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
	else if (!pm->placed) {
		UI_Pic(badge, "tier-unranked", 1.0f);
		UI_TextAt(nx + SC_TIER_H + WP(6), ty + SC_TIER_H / 2 - UI_CapHeight(tn) / 2, tn, "IN PLACEMENT");
		UI_TextAt(nx, py + pc / 2 - UI_CapHeight(un) / 2, un, UI_Upper(FmtPlacement(pm->wins + pm->losses, Sc_PlacementGames())));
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

// The mode in four figures across w; your last games under them (up to
// SC_FORM, only those played), under their title: a chip each, oldest to
// newest, W on green, L on red (none played: a dash). Centred down from y to
// bottom.
static void Sc_Season(float x, float y, float w, float bottom, const sc_form_t *F, const qwl_pmode_t *pm, float t)
{
	qwl_text_t lt = TLabel(WP(9), COL_FG_2), rl = THead(WP(12), COL_BG);
	int games = pm ? pm->wins + pm->losses : 0, i, n;
	float cw = w / 4, px, o, fw, fh = WP(60);
	const char *value[4];
	color_t vc[4];
	static const char *const label[4] = { "WIN RATE", "RECORD", "STREAK", "QWLR" };
	lt.track = 0.32f;
	value[0] = pm && games ? va("%d%%", (int)(100.0f * pm->wins / games + 0.5f)) : "-";
	value[1] = pm ? va("%d-%d", pm->wins, pm->losses) : "-";
	value[2] = F->streak ? va("%c%d", F->streak > 0 ? 'W' : 'L', abs(F->streak)) : "-";
	value[3] = pm && pm->qwlr >= 0 ? va("%.2f", pm->qwlr) : "-";
	vc[0] = vc[1] = COL_WHITE;
	vc[2] = F->streak > 0 ? COL_WIN : F->streak < 0 ? COL_LOSS : COL_WHITE;
	vc[3] = pm && pm->qwlr >= 0 ? UI_QwlrColor(pm->qwlr) : COL_WHITE;

	y += max(0.0f, (bottom - y - (fh + UI_CapHeight(lt) + WP(10) + SC_CHIP)) / 2);
	for (i = 0; i < 4; i++) {   // the figures, one after another
		px = x + i * cw;
		o = Sc_Piece(Sc_In(t, (1 + i) * SC_SWAP_STEP), &px);
		fw = Sc_Figure(px, y, value[i], vc[i], label[i]);
		if (i == 3) {   // QWLR: its emblem after the figure
			qwl_text_t fv = THead(WP(SC_FIGURE_PX), 0);
			UI_QwlrIcon(px + fw + WP(10), y + UI_CapHeight(fv) / 2, fv, pm ? pm->qwlr : -1);
		}
		PopAlpha(o);
	}
	y += fh;
	n = min(F->n, (int)((w + SC_CHIP_GAP) / (SC_CHIP + SC_CHIP_GAP)));   // as many as fit
	px = x;
	o = Sc_Piece(Sc_In(t, 5 * SC_SWAP_STEP), &px);
	UI_TextAt(px, y, lt, n ? va("LAST %d", n) : "LAST GAMES");
	PopAlpha(o);
	y += UI_CapHeight(lt) + WP(10);
	if (!n) {   // none played in it: a dash, as the figures say
		px = x;
		o = Sc_Piece(Sc_In(t, 6 * SC_SWAP_STEP), &px);
		UI_TextAt(px, y + SC_CHIP / 2 - UI_CapHeight(THead(WP(20), 0)) / 2, THead(WP(20), COL_WHITE), "-");
		PopAlpha(o);
		return;
	}
	for (i = n - 1; i >= 0; i--) {   // the chips, oldest to newest, popping in down the row
		int k = n - 1 - i;
		float e = Sc_In(t, 5 * SC_SWAP_STEP + k * SC_SWAP_SQ), z = 0.6f + 0.4f * e;
		qwl_rect_t b = RCentered(Rect(x + k * (SC_CHIP + SC_CHIP_GAP) + SC_CHIP / 2, y + SC_CHIP / 2, 0, 0), SC_CHIP * z, SC_CHIP * z);
		o = PushAlpha(e);
		UI_NineSliceTint(b, WP(3), "rr-white", F->m[i]->won ? COL_WIN : COL_LOSS, 1.0f);
		UI_TextBox(b, rl, HA_CENTER, VA_MIDDLE, F->m[i]->won ? "W" : "L");
		PopAlpha(o);
	}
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

// Mode mi (qwl_modes) in your profile: its place in qwl_profile_mode_ids,
// found by its id; -1 none.
static int Sc_ProfMode(int mi)
{
	int k;
	for (k = 0; k < QWL_PROFILE_MODES; k++) if (!strcmp(qwl_profile_mode_ids[k], qwl_modes[mi].id)) return k;
	return -1;
}

// What's mode mi's in the box, `t` into its way in (< 0: in): where you
// stand in it, how it's going (from y), your latest games.
static void Sc_Content(float x, float y, float w, float gx, qwl_rect_t box, const qwl_profile_t *P, int mi, float t)
{
	qbool loaded = P->state == QWL_LADDER_READY;
	int pk = Sc_ProfMode(mi);
	const qwl_pmode_t *pm = loaded && pk >= 0 && P->modes[pk].played ? &P->modes[pk] : NULL;
	sc_form_t F;
	Sc_Form(P, qwl_modes[mi].id, &F);
	if (loaded) Sc_Standing(x, box.y + WP(26), pm, mi, t);   // (till then: no standing to show, not "unranked")
	Sc_Season(x, y, w, box.y + box.h - WP(26), &F, pm, t);
	Sc_Games(gx, box.y + WP(26), SC_GAMES_W, box.y + box.h - WP(26), &F, P->state, t);
}

static void Draw_Showcase(qwl_rect_t box, float top, float e, float dt)   // top: the highest his head may go
{
	const qwl_me_t *me = Me_Now();
	int mi = Play_Picked();
	float x, w, gx, y, t, old = PushAlpha(e);
	box.y += WP(14) * (1 - e);
	x = box.x + SC_STAGE_W + SC_PAD;
	gx = box.x + box.w - SC_PAD - SC_GAMES_W;
	w = gx - SC_PAD - x;
	if (me->username[0]) QWL_API_Profile(me->username, &sc_profile);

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
	y = Sc_Identity(x, box.y + WP(26), w, me);
	UI_Region(HIT_PL_CARD, Rect(x, box.y, w, y - box.y + WP(10)));   // you: your profile
	y += WP(22);
	UI_Fill(Rect(x, y, w, 1), COL_RULE);
	y += WP(22);
	UI_ClipBegin(Rect(box.x + SC_STAGE_W + 1, box.y, box.w - SC_STAGE_W - 1, box.h));   // the pieces slide within the box
	if (sc_prev >= 0 && t < SC_SWAP_OUT) {
		qbool inert = qwl_ui.inert;
		float out = t / SC_SWAP_OUT, o = PushAlpha((1 - out) * (1 - out)), dx = -WP(40) * out * out;
		qwl_ui.inert = true;   // on its way out: not to be pressed
		Sc_Content(x + dx, y, w, gx + dx, box, &sc_profile, sc_prev, -1);
		qwl_ui.inert = inert;
		PopAlpha(o);
	}
	Sc_Content(x, y, w, gx, box, &sc_profile, mi, t);
	UI_ClipEnd();
	PopAlpha(old);
}

// Over the servers' bar: why the last search was refused; else, not in a
// queue, matchmaking paused (gold) or a hint. (In a match PLAY is the match's room: Room_Draw.)
static void Draw_QueueBar(float cx, float y)
{
	qwl_text_t t = TLabel(WP(13), COL_FG_DIM);
	t.track = 0.3f;
	if (Match_Error()[0]) {   // the server said no to the last search (or ready, or vote): why
		qwl_text_t w = TLabel(WP(13), COL_LOSS);
		w.track = 0.2f;
		UI_TextBox(Rect(cx - WP(450), y, WP(900), WP(56)), w, HA_CENTER, VA_MIDDLE, UI_Upper(Match_Error()));
		return;
	}
	if (Match_QueueState() != Q_IDLE) return;
	if (!Match_Paused()) {
		UI_TextBox(Rect(cx - WP(300), y, WP(600), WP(56)), t, HA_CENTER, VA_MIDDLE, "PICK A QUEUE TO FIND A MATCH");
		return;
	}
	t.color = COL_GOLD;   // paused: why the queues are shut, and what still runs
	UI_TextBox(Rect(cx - WP(450), y, WP(900), WP(56)), t, HA_CENTER, VA_MIDDLE,
	           Play_Shut() ? "MATCHMAKING IS PAUSED  -  CUSTOM GAMES STILL RUN" : "MATCHMAKING IS PAUSED  -  ADMINS CAN STILL SEARCH");
}

static void Draw_Play(float dt)
{
	float x0 = WP(70), x1 = CW - WP(70), th = WP(84), gap = WP(14), cx = CW / 2;
	float tw = (x1 - x0 - (MATCH_BASES - 1) * gap) / MATCH_BASES, ty = BAR_H + WP(28), top = ty + th + WP(46);
	float bar = PAGE_BOTTOM - WP(PL_DOCK_H) - WP(64);   // what the search is doing, over the bar along the foot
	int i;

	Match_WatchWaiting();   // who's searching (the tiles and cards say)
	Overlap_Watch();        // an official game of yours near: in before a queue's pressed

	if (Match_QueueState() == Q_INGAME) {   // in a match: it, in place of the queues
		Room_Draw();
		return;
	}
	{   // the queues or the lobby: a switch between them in place, the page arriving again (each its own entrance)
		int view = Match_QueueState() == Q_IDLE && PlayCustom_Up() ? 2 : 1;
		if (view != pl_view) {
			if (pl_view) {
				qwl_page_t0 = UI_Now();
				Sound_Play(QWL_SND_WHOOSH);
			}
			if (pl_view == 2) PlayCustom_Forget();   // (out of the lobby: what was open in it shut)
			pl_view = view;
		}
		if (view == 2) {   // in a custom lobby: it (a round of it is a match: the flow's)
			PlayCustom_Draw(dt);
			return;
		}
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
	PlayDock_Draw(Rect(-qwl_ui.ox, PAGE_BOTTOM - WP(PL_DOCK_H), CW + 2 * qwl_ui.ox, WP(PL_DOCK_H)), x0, x1, In(0.32f, 0.45f), dt);
}

// ---------------------------------------------------------------------------
// the page

static qbool Play_Click(int id)
{
	if (PlayOrb_Up() || id == HIT_PL_ORB) return PlayOrb_Click(id);
	if (Match_QueueState() == Q_IDLE && PlayCustom_Up()) return PlayCustom_Click(id);
	if (id >= HIT_TILE0 && id <= HIT_TILE_LAST) {
		if (Play_Base() != id - HIT_TILE0) {   // queued or not: browsing (the queues you're in are the match's state's)
			Match_Pick(id - HIT_TILE0);
			Sound_Play(QWL_SND_TICK);
		}
	}
	else if (id >= HIT_CARD0 && id <= HIT_CARD_LAST) {
		int q[PL_QUEUES], n = Queues(Play_Base(), q), pick = id - HIT_CARD0;
		if (pick >= n) return true;
		if (Match_QueueState() == Q_IDLE) Match_Pick(q[pick]);
		Match_QueueToggle(q[pick]);   // start, join or leave (one that doesn't fit does nothing)
	}
	else if (id == HIT_PL_CUSTOM) PlayCustom_Enter(Play_Base());
	else if (id == HIT_PL_CARD) Profile_Open(NULL);
	else if (id == HIT_PL_LADDER) Ladder_Open(Play_Base());
	else if (id == HIT_PL_MAPS) PlayMaps_Open();
	else if (id >= HIT_PL_GAME0 && id <= HIT_PL_GAME_LAST) {
		if (pl_game_id[id - HIT_PL_GAME0] > 0) MatchReport_Open(pl_game_id[id - HIT_PL_GAME0]);
	}
	else return PlayDock_Click(id) || PlayMaps_Click(id);
	return true;
}

// PLAY's keys that start and stop a search, while you search in a game (a map
// of your own, another server: the screen can still be up over it): pressed
// for the game, they don't end the search. The queue box's button does.
static qbool Play_KeyForGame(int key)
{
	return Match_QueueState() == Q_SEARCHING && cls.state >= ca_connected && (key == K_ENTER || key == K_SPACE || key == K_BACKSPACE);
}

static qbool Play_Key(int key, wchar unichar)
{
	if (PlayOrb_Up()) return PlayOrb_Key(key);
	if (PlayMaps_Up()) return PlayMaps_Key(key);
	if (Match_QueueState() == Q_IDLE && PlayCustom_Up()) return PlayCustom_Key(key, unichar);
	if (key == K_SPACE && QWL_Host_KeyRepeating(K_SPACE)) return true;   // (held: one press, not a search on, off, on ...)
	if (Play_KeyForGame(key)) return true;
	if (Match_QueueState() == Q_INGAME) {   // in a match: ENTER back to its game (rejoined, if you left it)
		if (key != K_ENTER && key != K_SPACE) return false;
		Match_QueueAct();
		return true;
	}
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
	PlayMaps_Prefetch();   // SEASON MAPS: its pools there when it opens
	UI_Preload("orb-stage");   // THE ORB's stage: there when it comes up by itself
}

// The ground's colour: the picked mode's (in a match, the greys: its sides are its colour).
static color_t Play_Ground(void)
{
	return Match_QueueState() == Q_INGAME ? 0 : Match_PickedColor();
}

// The ground turning into his lit stage (smaller cells,
// soft, fading into a haze) over his arrival's light itself: from its coming on
// till it's down to its tail (PL_LIGHT_MAIN), most of it while it's brightest.
static float Play_Stage(void)
{
	if (Match_QueueState() == Q_INGAME) return 0;   // (no one arrives: the match is on it)
	return EaseOutCubic(Clamp01((PageClock() - PL_LIGHT_AT) / PL_LIGHT_MAIN));
}

// Left: a teammate's volume panel (your match's room) shut, not up again on the way back; THE ORB shut.
static void Play_Leave(void)
{
	MatchVoice_Open(-1);
	PlayOrb_Forget();
}

// The pointer's buttons: THE ORB's while it's up (a mouse button for its key), else the foot's slider's.
static void Play_Mouse(const mouse_state_t *ms)
{
	if (PlayOrb_Up()) PlayOrb_Mouse(ms);
	else PlayDock_Mouse(ms);
}

// Over the page: SEASON MAPS, THE ORB.
static void Play_Overlay(float dt)
{
	PlayMaps_Draw(dt);
	PlayOrb_Draw(dt);
}

static void Play_Persist(qwl_persist_t *p)
{
	PlayOrb_Persist(p);
}

const qwl_page_t page_play = { .draw = Draw_Play, .leave = Play_Leave, .click = Play_Click, .key = Play_Key, .mouse = Play_Mouse,
                               .prefetch = Play_Prefetch, .ground = Play_Ground, .stage = Play_Stage, .overlay = Play_Overlay,
                               .persist = Play_Persist };

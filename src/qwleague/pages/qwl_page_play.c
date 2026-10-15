/*
QWLeague screen — PLAY, after Overwatch's play screen: a room of its own
(the shell cross-fades its own ground in; the PLAY tab goes quiet, a
flare running out along the bar as you arrive). The modes across the top as
tiles, each with its own living art (the one picked in its colour, over its
paint); under them on the left the mode's title and its queues (ranked, the
premade team where there is one, unranked) — click one to join it, more to
join several that fit together; on the right your group, a slot for each
player the mode puts on a side; in the middle the warrior, live, as you've
dressed him (PROFILE > CUSTOMIZATION), arriving in a column of light — or,
where he can't be drawn, you on a card. The queues you're in are the
shell's box at the foot (Draw_QueueBox), on every page.
*/

#include "qwl_menu.h"

enum {
	HIT_TILE0 = QWL_HITS_PLAY, HIT_TILE4 = HIT_TILE0 + 4,   // the modes, across the top
	HIT_CARD0, HIT_CARD2 = HIT_CARD0 + 2,                // the picked mode's queues: ranked solo, premade, unranked
	HIT_MAPS, HIT_SERVER
};

#define PL_BASES      5          // modes across the top: the solo ones (qwl_mock_modes 0..4)

#define FX_PLAY_HEX   QWL_HITS_PLAY   // FX emitter ids (qwl_fx.h) have their own space: two from here

#define PL_HEX_AIM    0x2fb8e0
#define PL_HEX_2ON2   0x3fbf6a
#define PL_HEX_4ON4   0x8a6cf5
#define PL_HEX_4ON4X  0xe8a530
#define PL_LOCKED     0.65f      // a queue that can't join the ones you're in: this much of the ground laid over it
#define PL_UNRANKED   0x100      // a queue: its mode (qwl_mock_modes), this set for the mode's unranked one
#define PL_QMAX       16         // queues you can be in at once

static int          mode_sel = 0;           // qwl_mock_modes: the queue picked (a base mode, or its premade team)
static qbool        unranked;               // ...and whether it's the mode's unranked queue
static int          q_list[PL_QMAX];        // the queues you're in (while qstate isn't idle): several solo ones,
static int          q_n;                    // or several premade-team ones, never the two kinds together
static qwl_qstate_t qstate = Q_IDLE;
static double       qstamp = 0;             // when the current queue state began

// ---------------------------------------------------------------------------
// queue flow (mock)

static void Queue_Set(qwl_qstate_t s)
{
	qstate = s;
	qstamp = curtime;
}

void Queue_Think(void)
{
	double el = curtime - qstamp;
	switch (qstate) {
		case Q_SEARCHING:
			if (el > MOCK_SEARCH_SECS) {
				Queue_Set(Q_FOUND);
				S_LocalSound("misc/secret.wav");
			}
			break;
		case Q_FOUND:
			if (el > MOCK_READY_SECS) {
				Queue_Set(Q_IDLE); // missed the ready window
			}
			break;
		case Q_READY:
			if (el > MOCK_OPP_WAIT) {
				Queue_Set(Q_CONNECTING);
			}
			break;
		case Q_CONNECTING:
			if (el > MOCK_CONNECT_SECS) {
				Queue_Set(Q_IDLE);
			}
			break;
		default:
			break;
	}
}

// Where queue `code` is among the ones you're in (-1: not).
static int Queue_Index(int code)
{
	int i;
	for (i = 0; i < q_n; i++) if (q_list[i] == code) return i;
	return -1;
}

// Whether queue `code` can join the ones you're in: solo queues go together,
// premade-team ones go together, the two kinds don't.
static qbool Queue_Fits(int code)
{
	return q_n == 0 || qwl_mock_modes[code & ~PL_UNRANKED].arranged == qwl_mock_modes[q_list[0] & ~PL_UNRANKED].arranged;
}

// A queue pressed: idle, it starts the search; searching, it joins it (one
// that fits) or leaves it (one you're in; leaving the last ends the search).
static void Queue_Toggle(int code)
{
	int i;
	if (qstate == Q_IDLE) {
		q_list[0] = code;
		q_n = 1;
		Queue_Set(Q_SEARCHING);
		UI_Sound(QWL_SND_CONFIRM);
	}
	else if (qstate != Q_SEARCHING) return;
	else if ((i = Queue_Index(code)) >= 0) {
		memmove(q_list + i, q_list + i + 1, (--q_n - i) * sizeof(q_list[0]));
		if (q_n == 0) Queue_Set(Q_IDLE);   // the search's clock runs on while there's one left
		UI_Sound(QWL_SND_BACK);
	}
	else if (Queue_Fits(code) && q_n < PL_QMAX) {
		q_list[q_n++] = code;
		UI_Sound(QWL_SND_CONFIRM);
	}
}

static void Queue_Primary(void)
{
	switch (qstate) {
		case Q_IDLE:      Queue_Toggle(mode_sel | (unranked ? PL_UNRANKED : 0)); break;
		case Q_SEARCHING: q_n = 0; Queue_Set(Q_IDLE); UI_Sound(QWL_SND_BACK); break;   // out of all of them
		case Q_FOUND:     Queue_Set(Q_READY); UI_Sound(QWL_SND_CONFIRM); break;
		default: break;
	}
}

// The queue for the screen's box under the PLAY tab (qwl_menu_shell.c), on
// every page: where it stands, the time to show, which queue, and its button.
qwl_qstate_t Play_QueueState(void)
{
	return qstate;
}

double Play_QueueClock(void)
{
	double t = curtime - qstamp;   // the queue's own clock: real time
	return qstate == Q_FOUND ? MOCK_READY_SECS - t : t;
}

// A queue's name: "RANKED 1ON1", "UNRANKED 2ON2", "PREMADE 4ON4".
static const char *Queue_Name(int code)
{
	const qwl_mode_t *m = &qwl_mock_modes[code & ~PL_UNRANKED];
	if (code & PL_UNRANKED) return va("UNRANKED %s", UI_Upper(m->label));
	return va("%s %s", m->arranged ? "PREMADE" : "RANKED", UI_Upper(m->label));
}

int Play_QueueCount(void)
{
	return qstate == Q_IDLE ? 0 : q_n;
}

const char *Play_QueueName(int i)
{
	return i >= 0 && i < q_n ? Queue_Name(q_list[i]) : "";
}

void Play_QueueAct(void)
{
	if (qstate == Q_SEARCHING || qstate == Q_FOUND) Queue_Primary();   // cancel the search, or ready up
}

// ---------------------------------------------------------------------------
// drawing

// The mode across the top a queue belongs to (the premade teams to theirs).
static int BaseOf(int mi)
{
	int i;
	if (!qwl_mock_modes[mi].arranged) return mi;
	for (i = 0; i < PL_BASES; i++) if (qwl_mock_modes[i].team_size == qwl_mock_modes[mi].team_size) return i;
	return 0;
}

// A base mode's queues: ranked solo, its premade team if it has one, and
// unranked (the mode's index with PL_UNRANKED set). Returns how many.
static int Queues(int base, int *out)
{
	int n = 0, i;
	out[n++] = base;
	for (i = PL_BASES; i < QWL_MODES; i++)
		if (qwl_mock_modes[i].arranged && qwl_mock_modes[i].team_size == qwl_mock_modes[base].team_size && base != 1) out[n++] = i;
	out[n++] = base | PL_UNRANKED;
	return n;
}

static unsigned ModeHex(int base)
{
	static const unsigned hex[PL_BASES] = { QWL_HEX_ACCENT, PL_HEX_AIM, PL_HEX_2ON2, PL_HEX_4ON4, PL_HEX_4ON4X };
	return hex[bound(0, base, PL_BASES - 1)];
}

static color_t ModeColor(int base, int a)
{
	return QWL_RGB(ModeHex(base), a);
}

// A picked mode tile's plate: its colour toned PL_PICKED_TONE % toward a
// plate's, so the paint behind its art (the full colour) shows on it.
#define PL_PICKED_TONE 50
static color_t PickedPlate(int base)
{
	unsigned c = ModeHex(base), out = 0;
	int sh;
	for (sh = 0; sh <= 16; sh += 8)
		out |= (unsigned)((((c >> sh) & 0xff) * (100 - PL_PICKED_TONE) + ((HEX_ROW >> sh) & 0xff) * PL_PICKED_TONE) / 100) << sh;
	return QWL_RGB(out, 255);
}

// The picked mode's colour: the room's coloured facets take it (the shell's
// Draw_PlayGround).
color_t Play_Accent(void)
{
	return ModeColor(BaseOf(mode_sel), 255);
}

color_t Play_QueueColor(int i)
{
	return ModeColor(BaseOf(i >= 0 && i < q_n ? q_list[i] & ~PL_UNRANKED : mode_sel), 255);
}

// Element i of the page arriving: 0..1.
static float In(float delay, float dur)
{
	return EaseOutCubic(Clamp01((PageClock() - delay) / dur));
}

// A mode tile's living art (the warrior, tools/art, cut out of its black,
// over paint in the mode's colour) in place of its picture: two poses.
// Under the pointer (and not picked) it plays: the first glides in, then the
// second takes its place where it ended, growing and coming down at you.
// Otherwise it's the second, still.
#define PL_ART_AT     0.06f   // the pointer on it: after this...
#define PL_ART_GLIDE  0.34f   // ...the first gliding in (eased in and out)
#define PL_ART_HOLD   0.10f   // ...held this long
#define PL_ART_SWAP   0.28f   // ...the second taking over, growing
#define PL_ART_TALL   1.9f    // the figure this many times the tile's height (its upper body shows)
#define PL_HEX_IDLE   0x50586e   // not picked and still, the figure in this (its plate's slate), its shading kept
#define PL_ART_FLASH  0.42f   // the second's red flash as it lands, fading this fast
#define PL_RISE         0.30f // behind it as it plays: bands in the mode's colour rising into its box from below as the first glides in, this long...
#define PL_RISE_OVER    (92 / 208.0f)   // ...their tips this much of the box's height above it once risen (tools/qwl_assets.py's paint_rise)
#define PL_PAINT_FRAMES 14    // ...then a broad white strip painted back down its right (tools/qwl_assets.py's PAINT_FRAMES)...
#define PL_PAINT_WHITE  0.22f // ...with the punch (the second taking over), this long
typedef struct {
	const char *first, *then, *then_mask, *then_mono;   // the second, its silhouette, and in grey (not picked, still)
	float aspect;             // the pictures' width over height
	float at_x;               // the figure centred this far across the box
	float first_k;            // the first this much bigger than the figure...
	float first_y;            // ...ending this far lower (tile heights)...
	float from_x, from_y;     // ...gliding in from this far right and down of there
	float then_k0, then_k1;   // the second growing from this size to this...
	float then_y;             // ...ending this far lower (tile heights)...
	float then_drop;          // ...having come down this far
	qbool cut;                // the second replacing the first at once, where it ends (none of that)
} pl_art_t;
#define PL_PORTRAIT (1024 / 1536.0f)
static const pl_art_t art_punch = {   // leaping in from the bottom right, then the punch coming at you
	"play/warrior-leap", "play/warrior-punch", "play/warrior-punch-mask", "play/warrior-punch-mono", PL_PORTRAIT, 0.62f, 1.3f, 0.0f, 0.6f, 0.6f, 0.85f, 1.10f, 0.3f, 0.3f, false
};
static const pl_art_t art_aim = {     // AIM: standing, sliding in from the right, then aiming down the launcher at you
	"play/warrior-stand", "play/warrior-aim", "play/warrior-aim-mask", "play/warrior-aim-mono", PL_PORTRAIT, 0.62f, 1.15f, 0.22f, 1.6f, 0.0f, 1.0f, 1.18f, 0.2f, 0.2f, false
};
static const pl_art_t art_duo = {     // 2ON2: the two of them from behind, rising from below, then turned to you, arm in arm
	"play/buddies-back", "play/buddies-front", "play/buddies-front-mask", "play/buddies-front-mono", PL_PORTRAIT, 0.62f, 1.0f, 0.08f, 0.0f, 0.9f, 1.0f, 1.18f, 0.2f, 0.2f, false
};
static const pl_art_t art_squad = {   // 4ON4 and 4ON4 X: the four of them in a line, rising from below, then cut to them saluting you
	"play/squad-line", "play/squad-salute", "play/squad-salute-mask", "play/squad-salute-mono", 4 / 3.0f, 0.52f, 1.15f, 0.15f, 0.0f, 0.9f, 1.35f, 1.35f, 0.55f, 0.0f, true
};
static const pl_art_t *const arts[] = { &art_punch, &art_aim, &art_duo, &art_squad };   // by mode; 4ON4 X has the last (4ON4's)
TRANSIENT static int    art_hover = -1;   // the tile whose art is playing (the pointer on it), since when (UI_Now)
TRANSIENT static double art_t0 = -10;

// The white stroke `p` (0..1) of the way laid down, in `box` (cut to the
// tile's rounded corners): the frame it's on, and the next coming in over it
// (each lays down more than the last).
static void Draw_WhiteStroke(qwl_rect_t tile, qwl_rect_t box, float p)
{
	float f = Clamp01(p) * (PL_PAINT_FRAMES - 1);
	int i = (int)f;
	if (p <= 0) return;
	UI_PicRoundedTintAt(tile, box, va("play/paint-white-%02d", i), COL_WHITE, QWL_RADIUS_SOFT, 1.0f);
	if (i + 1 < PL_PAINT_FRAMES && f > i) UI_PicRoundedTintAt(tile, box, va("play/paint-white-%02d", i + 1), COL_WHITE, QWL_RADIUS_SOFT, f - i);
}

// Its living art, laid out in `box` (the tile's right part) and cut to the
// whole tile's rounded corners, so nothing ends on a line; picked, it's the
// sequence's end, still, over its paint.
static void Draw_TileArt(int base, qwl_rect_t tile, qwl_rect_t box)
{
	const pl_art_t *art = arts[bound(0, base, (int)(sizeof(arts) / sizeof(arts[0])) - 1)];
	qbool picked = BaseOf(mode_sel) == base, play = UI_Hover() == HIT_TILE0 + base && !picked;   // under the pointer, not picked
	float t, glide, swap, h = box.h * PL_ART_TALL, w = h * art->aspect, x = box.x + box.w * art->at_x - w / 2, y = box.y - h * 0.06f;
	qbool idle;
	if (play && art_hover != base) { art_hover = base; art_t0 = UI_Now(); }
	else if (!play && art_hover == base) art_hover = -1;
	t = play ? (float)(UI_Now() - art_t0) - PL_ART_AT : 99;   // not playing: its end, still
	idle = !picked && (!play || t <= 0);   // still and grey: not picked, nor yet playing
	if (idle) t = 99;
	glide = EaseInOutCubic(Clamp01(t / PL_ART_GLIDE));
	swap = art->cut ? (t >= PL_ART_GLIDE + PL_ART_HOLD ? 1.0f : 0.0f) : EaseOutCubic(Clamp01((t - PL_ART_GLIDE - PL_ART_HOLD) / PL_ART_SWAP));
	if (!idle) {   // the paint behind it, while it plays or picked
		float hh = box.h * (1 + PL_RISE_OVER);   // the bands, from below its foot to its top
		UI_PicRoundedTintAt(tile, Rect(box.x, box.y + box.h - hh * EaseOutCubic(Clamp01(t / PL_RISE)), box.w, hh), "play/paint-rise", ModeColor(base, 255), QWL_RADIUS_SOFT, 1.0f);
		Draw_WhiteStroke(tile, box, EaseOutCubic(Clamp01((t - PL_ART_GLIDE - PL_ART_HOLD) / PL_PAINT_WHITE)));
	}
	if (!idle && swap < 1) {
		float dx = box.h * art->from_x * (1 - glide), dy = box.h * (art->first_y + art->from_y * (1 - glide)), w1 = w * art->first_k, h1 = h * art->first_k;
		UI_PicRoundedAt(tile, Rect(x + w / 2 - w1 / 2 + dx, y + dy, w1, h1), art->first, QWL_RADIUS_SOFT, Clamp01(t / (PL_ART_GLIDE * 0.5f)) * (1 - swap));
	}
	if (swap > 0) {
		float sc = art->then_k0 + (art->then_k1 - art->then_k0) * swap, down = box.h * (art->then_y - art->then_drop * (1 - swap));
		qwl_rect_t at = RCentered(Rect(x + w / 2, y + h / 2 + down, 0, 0), w * sc, h * sc);
		float flash = 1 - Clamp01((t - PL_ART_GLIDE - PL_ART_HOLD) / PL_ART_FLASH);
		if (idle) UI_PicRoundedTintAt(tile, at, art->then_mono, QWL_RGB(PL_HEX_IDLE, 255), QWL_RADIUS_SOFT, 1.0f);
		else UI_PicRoundedAt(tile, at, art->then, QWL_RADIUS_SOFT, swap);
		if (flash > 0) UI_PicRoundedTintAt(tile, at, art->then_mask, COL_IMPACT, QWL_RADIUS_SOFT, flash * flash);   // landing: filled red, fading fast
	}
}

static void Draw_ModeTile(int i, qwl_rect_t r)
{
	const qwl_mode_t *m = &qwl_mock_modes[i];
	qbool sel = BaseOf(mode_sel) == i;
	float k = UI_HoverK(HIT_TILE0 + i);
	color_t plate = sel ? PickedPlate(i) : COL_ROW;
	float rim = sel ? 1.0f : k;
	qwl_rect_t art = Rect(r.x + r.w * 0.42f, r.y, r.w * 0.58f, r.h);

	UI_Region(HIT_TILE0 + i, r);
	UI_GrowBegin(HIT_TILE0 + i, r);
	UI_Card(r, plate);
	Draw_TileArt(i, r, art);
	UI_TextBox(Rect(r.x + WP(24), r.y, r.w * 0.5f, r.h), THead(WP(26), COL_WHITE), HA_LEFT, VA_MIDDLE, UI_Upper(m->label));
	if (rim > 0.01f) UI_NineSliceTint(r, QWL_RADIUS_SOFT, "rim-white-thick", ModeColor(i, 255), rim);   // picked or under the pointer: edged thick in its colour
	UI_GrowEnd();
}

// A queue: the mode's colour on a block at its left with who's on a side,
// what it is on the plate. Under the pointer the plate turns white and says
// PLAY with an arrow, bottom right; it stays white while it's your queue,
// searching (it says so and counts).
static void Draw_QueueCard(int slot, int q, int base, qwl_rect_t r)   // base: the mode tile it's shown under (its colour)
{
	int mi = q & ~PL_UNRANKED;
	const qwl_mode_t *m = &qwl_mock_modes[mi];
	qbool un = (q & PL_UNRANKED) != 0, mine = qstate != Q_IDLE && Queue_Index(q) >= 0;
	// searching, a queue that can't join yours is locked (solo and premade
	// don't mix); once a match is found, all of them are
	qbool locked = qstate == Q_SEARCHING ? !mine && !Queue_Fits(q) : qstate != Q_IDLE;
	const char *does = qstate == Q_IDLE ? "PLAY" : mine ? "LEAVE" : "ADD";   // what a press does
	float k = locked ? 0.0f : UI_HoverK(HIT_CARD0 + slot), bw = r.h * 1.25f, lit = mine ? 1.0f : k;   // lit: how white
	qbool ink = lit > 0.5f;   // dark text once it's more white than not
	qwl_text_t nt = THead(WP(26), ink ? COL_INK : COL_WHITE), st = TLabel(WP(12), mine ? ModeColor(base, 255) : ink ? COL_INK : COL_FG_2);
	const char *glyph = base == 1 ? "AIM" : va("%dV%d", m->team_size, m->team_size);
	const char *sub = un ? (m->team_size > 1 ? "AUTO-FILLED  -  NO POINTS AT STAKE" : "SOLO  -  NO POINTS AT STAKE")
	                : m->arranged ? "YOUR TEAM  -  BEST OF 3" : m->team_size > 1 ? "SOLO  -  AUTO-FILLED  -  BEST OF 3" : "SOLO  -  BEST OF 3";

	st.track = 0.2f;
	if (mine) sub = qstate == Q_SEARCHING ? "IN QUEUE" : "MATCH FOUND";   // the time's in the box at the foot
	if (!locked) UI_Region(HIT_CARD0 + slot, r);
	UI_GrowBegin(HIT_CARD0 + slot, r);
	// the card's one rounded shape, cut in two where the block meets the plate:
	// the plate (white as it lights) right of the cut, the block (the mode's
	// colour; unranked, quieter) left of it. One outline: no corner rounds at
	// the cut, and nothing under the block's edge to show through it
	UI_ClipBegin(Rect(r.x + bw, r.y, r.w - bw, r.h));
	UI_Card(r, COL_ROW);
	if (lit > 0.01f) {
		float o = PushAlpha(lit);
		UI_Card(r, COL_WHITE);
		PopAlpha(o);
	}
	UI_ClipEnd();
	UI_ClipBegin(Rect(r.x, r.y, bw, r.h));
	UI_Card(r, COL_ROW);
	UI_Card(r, un ? COL_ROW_HOT : ModeColor(base, 255));
	UI_ClipEnd();
	if (mine) UI_PicTint(Rect(r.x + r.w - WP(36), r.y + WP(14), WP(20), WP(20)), "icon-check", ModeColor(base, 255), 1.0f);   // yours: ticked
	UI_TextBox(Rect(r.x, r.y, bw, r.h), THead(WP(38), un ? ModeColor(base, 255) : COL_WHITE), HA_CENTER, VA_MIDDLE, glyph);
	UI_TextAt(r.x + bw + WP(26), r.y + r.h / 2 - UI_CapHeight(nt) - WP(6), nt, Queue_Name(q));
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

// The left column for mode `base`: its name, its queues, where and on what.
static void Draw_LeftContent(int base, float x, float y)
{
	int q[3], n = Queues(base, q), i;
	float w = WP(470), ch = WP(104);
	qwl_text_t k = TLabel(WP(15), ModeColor(base, 255));
	k.track = 0.3f;
	UI_TextAt(x, y, THead(WP(84), COL_WHITE), UI_Upper(qwl_mock_modes[base].label));
	UI_TextAt(x, y + WP(98), k, "SELECT A QUEUE");
	y += WP(150);
	for (i = 0; i < n; i++) Draw_QueueCard(i, q[i], base, Rect(x, y + i * (ch + WP(12)), w, ch));
	y += n * (ch + WP(12)) + WP(16);
	{   // where it'll be played, and on what
		qwl_text_t t = TLabel(WP(11), COL_FG_2);
		qwl_rect_t a = Rect(x, y, WP(258), WP(44)), b = Rect(x + WP(270), y, WP(200), WP(44));   // as wide as the queues
		t.track = 0.2f;
		UI_Card(a, COL_ROW);
		UI_Pic(Rect(a.x + WP(14), a.y + a.h / 2 - WP(5), WP(16), WP(10)), "flag-se", 1.0f);
		UI_TextBox(Rect(a.x + WP(40), a.y, a.w, a.h), t, HA_LEFT, VA_MIDDLE, "EUROPE  -  STOCKHOLM");
		UI_Region(HIT_SERVER, a);
		UI_Card(b, COL_ROW);
		UI_Pic(Rect(b.x + WP(14), b.y + b.h / 2 - WP(7), WP(14), WP(14)), "icon-map", 1.0f);
		UI_TextBox(Rect(b.x + WP(38), b.y, b.w, b.h), t, HA_LEFT, VA_MIDDLE, "SEASON MAPS");
		UI_Region(HIT_MAPS, b);
	}
}

static void Draw_Left(float x, float y, float e)
{
	int base = BaseOf(mode_sel);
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
		Draw_LeftContent(left_prev, x - WP(70) * out * out, y);
		PopAlpha(o);
		qwl_ui.inert = inert;
	}
	o = PushAlpha(fade);
	Draw_LeftContent(base, x - WP(50) * (1 - in), y);
	PopAlpha(o);
	PopAlpha(old);
}

// Your group: a slot for each player the mode puts on a side — yours, then
// the rest (to invite for a premade team, filled for you on a solo queue).
static void Draw_Group(float right, float y, float e)
{
	const qwl_mode_t *m = &qwl_mock_modes[mode_sel];
	qwl_me_t me = QWL_API_Me();
	int ti = TierFor(me.elo), i;
	float old = PushAlpha(e), w = WP(480), x;
	qwl_text_t k = TLabel(WP(14), COL_FG_2);
	k.track = 0.25f;
	right += WP(40) * (1 - e);
	x = right - w;
	UI_TextBox(Rect(x, y, w, 0), THead(WP(84), COL_WHITE), HA_RIGHT, VA_TOP, "GROUP");
	UI_TextBox(Rect(x, y + WP(98), w, 0), k, HA_RIGHT, VA_TOP, va("GROUP MEMBERS  %d / %d", 1, m->team_size));
	y += WP(150);
	{
		qwl_rect_t me_r = Rect(x, y, w, WP(88));
		qwl_text_t nt = THead(WP(24), COL_WHITE), tt = TLabel(WP(12), QWL_RGB(tiers[ti].hex, 255));
		const char *name = UI_Upper(me.state == QWL_ME_READY ? me.username : "YOU");
		float tier = WP(30), nx = me_r.x + WP(96), ncy = me_r.y + WP(22) + UI_CapHeight(nt) / 2;
		tt.track = 0.25f;
		UI_Card(me_r, COL_ROW);
		UI_Avatar(Rect(me_r.x + WP(18), me_r.y + WP(14), WP(60), WP(60)), me.avatar_id, 1.0f);
		UI_TextAt(nx, me_r.y + WP(22), nt, name);
		Draw_TierBadge(Rect(nx + UI_TextWidth(nt, name) + WP(10), ncy - tier / 2, tier, tier), ti, false);   // your tier's emblem beside your name
		UI_TextAt(me_r.x + WP(96), me_r.y + WP(54), tt, va("%s  -  %s", UI_Upper(tiers[ti].label), FmtThousands(me.elo)));
		y += me_r.h + WP(10);
	}
	for (i = 1; i < m->team_size; i++, y += WP(70) + WP(10)) {
		qwl_rect_t r = Rect(x, y, w, WP(70));
		UI_Card(r, COL_ROW);
		if (m->arranged) UI_TextBox(r, THead(WP(32), COL_FG_DIM), HA_CENTER, VA_MIDDLE, "+");
		else UI_TextBox(r, TLabel(WP(12), COL_FG_FAINT), HA_CENTER, VA_MIDDLE, "FILLED FOR YOU");
	}
	PopAlpha(old);
}

// One figure on the stage card: big, its name under it, centred in r.
static void Draw_StageStat(qwl_rect_t r, const char *value, color_t c, const char *label)
{
	qwl_text_t v = THead(WP(28), c), l = TLabel(WP(10), COL_FG_DIM);
	l.track = 0.3f;
	UI_TextBox(Rect(r.x, r.y, r.w, 0), v, HA_CENTER, VA_TOP, value);
	UI_TextBox(Rect(r.x, r.y + UI_CapHeight(v) + WP(10), r.w, 0), l, HA_CENTER, VA_TOP, label);
}

// Where Overwatch stands your hero: the warrior (Draw_Hero), standing on the
// floor above the queue bar in the mode's light, as you've dressed him in
// PROFILE > CUSTOMIZATION. False when he can't be drawn: the card stands there.
#define PL_HERO_H     WP(560)   // his box: he stands about this tall
TRANSIENT static qwl_gaze_t hero_look;  // his eyes on the pointer

// The floor the hero stands on: polished black from `horizon` down, the room's
// facets stopping at it, a soft line of light where it meets them, a sheen
// near it and seams running to the middle for depth.
static void Draw_Floor(float cx, float horizon, float e)
{
	float old = PushAlpha(e), y = horizon, h = CH - horizon;
	int i;
	UI_Fill(Rect(0, y + WP(18), CW, h), COL_BG);
	UI_PicTint(Rect(0, y - WP(10), CW, WP(28)), "ramp", COL_BG, 1.0f);   // the facets dimming into it
	for (i = -8; i <= 8; i++) {   // seams to the middle, faint
		UI_Line(cx + i * WP(90), y + WP(18), cx + i * WP(260), CH, 1, QWL_RGB(QWL_HEX_FG, 9));
	}
	UI_BlendAdd();
	UI_PicTint(Rect(cx - CW * 0.45f, y + WP(4), CW * 0.9f, WP(70)), "glow-white", COL_WHITE, 0.09f);   // the sheen
	UI_PicTint(Rect(0, y + WP(16), CW, WP(4)), "line-fade", COL_WHITE, 0.22f);                     // the line where it meets the wall
	UI_BlendNormal();
	PopAlpha(old);
}

// As PLAY opens (Overwatch's) the light comes
// up quick, white whatever the mode, from over his head to the floor: soft
// bands of all widths side by side, each swelling and stretching at its own
// pace, the widest and brightest in the middle with a near-white heart; short
// faint streaks sliding down them; small upright cards of light rising
// through it, soft white, some outlined, some faintly filled. Up, it fades at
// once, and he's there behind it, fading in. On the page clock: a stall can't
// eat it. As Overwatch's does: a beat, the light stretched out up and down
// almost at once; he comes inside it, washed in it, as it fades fast.
#define PL_LIGHT_AT    0.35f   // a beat after PLAY opens, the light is there...
#define PL_LIGHT_IN    0.10f   // ...stretched out up and down from its middle at once
#define PL_HERO_AT     0.51f   // then he comes, inside it...
#define PL_HERO_IN     0.72f   // ...over this
#define PL_LIGHT_OUT   1.20f   // ...fading from then on, over this
#define PL_LINGER_OUT  2.10f   // its streaks and cards stay on a little after him, fading over this
#define PL_LIGHT_TALL  1.25f   // the light from a little over his head (this of his height above his feet)...
#define PL_LIGHT_BELOW WP(40)  // ...to this far under his feet
#define PL_LIGHT_W     PL_HERO_H * 0.38f   // the middle band across...
#define PL_LIGHT_SPAN  PL_HERO_H * 0.65f   // ...and the rest of it spread over this, round him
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

static qbool Draw_StageHero(float cx, float e, float dt)
{
	int base = BaseOf(mode_sel);
	float foot = PAGE_BOTTOM - WP(108), t = PageClock(), he = EaseOutCubic(Clamp01((t - PL_HERO_AT) / PL_HERO_IN));
	qbool drawn;

	Draw_Floor(cx, foot - WP(80), e);
	Draw_HeroGlow(cx, foot, PL_HERO_H, ModeColor(base, 255), e);
	drawn = Draw_Hero(cx, foot, PL_HERO_H, ModeColor(base, 255), &hero_look, Customization_HeroWear(), dt, he);
	Draw_ArrivalLight(cx, foot, t);   // over him: he's there behind it as it fades
	return drawn;
}

// ...else you, on a card — your portrait as you wear it (with qwl_hexframe 1
// the animated Overload hex frame and its hero), your name, your tier, and
// how your season stands in the mode.
static void Draw_Stage(float cx, float y, float e)
{
	qwl_me_t me = QWL_API_Me();
	int ti = TierFor(me.elo), base = BaseOf(mode_sel);
	float old = PushAlpha(e), w = WP(340), h = WP(420), pz = WP(150);
	qwl_rect_t card = Rect(cx - w / 2, y + WP(14) * (1 - e), w, h);
	qwl_text_t nt = THead(WP(34), COL_WHITE), tn = TLabel(WP(12), QWL_RGB(tiers[ti].hex, 255));
	float py = card.y + WP(34), ny = py + pz + WP(22), sy;
	tn.track = 0.3f;

	UI_BlendAdd();
	UI_PicTint(RCentered(Rect(cx, card.y + h * 0.4f, 0, 0), w * 2.2f, h * 1.6f), "glow-white", ModeColor(base, 255), 0.1f * e);
	UI_BlendNormal();
	UI_Drop(card, 26, 1.0f);
	UI_Card(card, COL_ROW);
	UI_Fill(Rect(card.x, card.y, card.w, WP(3)), ModeColor(base, 255));   // the mode's colour along its top
	if (qwl_hexframe.integer) {   // kept to the card: its column of light stops at the card's top
		UI_ClipBegin(card);
		Draw_HexFrame(RCentered(Rect(cx, py + pz / 2, 0, 0), pz * 1.25f, pz * 1.25f), HFRAME_OVERLOAD, me.avatar_id, "hooded", FX_PLAY_HEX);
		UI_ClipEnd();
	}
	else UI_Portrait(RCentered(Rect(cx, py + pz / 2, 0, 0), pz * 0.62f, pz * 0.62f), me.avatar_id, me.frame_id, QWL_RGB(tiers[ti].hex, 255), 0.25f);
	UI_TextBox(Rect(card.x, ny, card.w, 0), nt, HA_CENTER, VA_TOP, UI_Upper(me.state == QWL_ME_READY ? me.username : "YOU"));
	{   // the tier: its sigil and its name, centred
		float bs = WP(26), tw = bs + WP(8) + UI_TextWidth(tn, UI_Upper(tiers[ti].label)), tx = cx - tw / 2, ty = ny + UI_CapHeight(nt) + WP(16);
		Draw_TierBadge(Rect(tx, ty + UI_CapHeight(tn) / 2 - bs / 2, bs, bs), ti, false);
		UI_TextAt(tx + bs + WP(8), ty, tn, UI_Upper(tiers[ti].label));
		sy = ty + UI_CapHeight(tn) + WP(28);
	}
	// the season in the mode: two rows of two (mock until the stats hook-up)
	UI_Fill(Rect(card.x + WP(24), sy - WP(14), card.w - WP(48), 1), COL_RULE);
	{
		float cw = (card.w - WP(48)) / 2, rh = WP(64);
		qwl_rect_t c = Rect(card.x + WP(24), sy, cw, rh);
		Draw_StageStat(c, FmtThousands(me.elo), COL_WHITE, "POINTS");
		Draw_StageStat(ROffset(c, cw, 0), "#3", COL_WHITE, va("%s LADDER", UI_Upper(qwl_mock_modes[base].label)));
		Draw_StageStat(ROffset(c, 0, rh), "63%", COL_WIN, "WIN RATE");
		Draw_StageStat(ROffset(c, cw, rh), "24-14", COL_WHITE, "RECORD");
	}
	PopAlpha(old);
}

// The foot of the page: a hint while you're not in a queue.
static void Draw_QueueBar(float cx, float y)
{
	qwl_text_t t = TLabel(WP(13), COL_FG_DIM);
	t.track = 0.3f;
	if (qstate == Q_IDLE) UI_TextBox(Rect(cx - WP(300), y, WP(600), WP(56)), t, HA_CENTER, VA_MIDDLE, "PICK A QUEUE TO FIND A MATCH");
	// in one, it's all in the box under PLAY (the shell's, on every page)
}

static void Draw_Play(float dt)
{
	float x0 = WP(70), x1 = CW - WP(70), th = WP(84), gap = WP(14);
	float tw = (x1 - x0 - (PL_BASES - 1) * gap) / PL_BASES, ty = BAR_H + WP(28), top = ty + th + WP(46);
	int i;

	if (login_pass.text[0]) {
		// never keep a password around once we're in
		memset(login_pass.text, 0, sizeof(login_pass.text));
		login_pass.pos = 0;
	}
	// the modes drop in, one after another
	for (i = 0; i < PL_BASES; i++) {
		float e = In(0.05f + 0.05f * i, 0.35f), old = PushAlpha(e);
		Draw_ModeTile(i, Rect(x0 + i * (tw + gap), ty - WP(16) * (1 - e), tw, th));
		PopAlpha(old);
	}
	if (!Draw_StageHero(CW / 2, In(0.35f, 0.6f), dt)) Draw_Stage(CW / 2, top, In(0.35f, 0.6f));
	Draw_Left(x0, top, In(0.2f, 0.45f));
	Draw_Group(x1, top, In(0.28f, 0.45f));
	Draw_QueueBar(CW / 2, PAGE_BOTTOM - WP(84));
}

// ---------------------------------------------------------------------------
// the page

static qbool Play_Click(int id)
{
	if (id >= HIT_TILE0 && id <= HIT_TILE4) {
		if (BaseOf(mode_sel) != id - HIT_TILE0) {   // queued or not: browsing (the queues you're in are q_list)
			mode_sel = id - HIT_TILE0;
			unranked = false;
			UI_Sound(QWL_SND_TICK);
		}
	}
	else if (id >= HIT_CARD0 && id <= HIT_CARD2) {
		int q[3], n = Queues(BaseOf(mode_sel), q), pick = id - HIT_CARD0, mi;
		qbool un;
		if (pick >= n) return true;
		mi = q[pick] & ~PL_UNRANKED; un = (q[pick] & PL_UNRANKED) != 0;
		if (qstate == Q_IDLE) { mode_sel = mi; unranked = un; }
		Queue_Toggle(q[pick]);   // start, join or leave (one that doesn't fit does nothing)
	}
	else if (id == HIT_MAPS || id == HIT_SERVER) { /* one server, the season's maps: nothing to pick yet */ }
	else return false;
	return true;
}

static qbool Play_Key(int key, wchar unichar)
{
	switch (key) {
		case K_LEFTARROW:
		case K_RIGHTARROW:
			mode_sel = (BaseOf(mode_sel) + (key == K_RIGHTARROW ? 1 : PL_BASES - 1)) % PL_BASES;
			unranked = false;
			return true;
		case '1': case '2': case '3': case '4': case '5':
			mode_sel = key - '1';
			unranked = false;
			return true;
		case K_ENTER:
		case K_SPACE:
			Queue_Primary();
			return true;
		case K_BACKSPACE:
			if (qstate == Q_SEARCHING || qstate == Q_FOUND) Queue_Set(Q_IDLE);
			return true;
		default:
			return false;
	}
}

// qwl_mock idle|search|found|ready|connecting — force a queue state
static qbool Play_Command(const char *name)
{
	const char *a = Cmd_Argc() > 1 ? Cmd_Argv(1) : "";
	if (strcmp(name, "qwl_mock")) return false;
	if (!strcmp(a, "idle")) Queue_Set(Q_IDLE);
	else if (!strcmp(a, "search")) {   // in the picked queue, if in none yet
		if (!q_n) { q_list[0] = mode_sel | (unranked ? PL_UNRANKED : 0); q_n = 1; }
		Queue_Set(Q_SEARCHING);
	}
	else if (!strcmp(a, "found")) Queue_Set(Q_FOUND);
	else if (!strcmp(a, "ready")) Queue_Set(Q_READY);
	else if (!strcmp(a, "connecting")) Queue_Set(Q_CONNECTING);
	else Com_Printf("qwl_mock <idle|search|found|ready|connecting>\n");
	return true;
}

// Ahead of the first visit: him read and his textures
// loading, so the page arrives with him on it, not a stall.
static void Play_Prefetch(void)
{
	int i;
	UI_PreloadModel(QWL_HERO_MODEL);
	UI_Preload("light-band");   // the light he arrives in
	for (i = 0; i < (int)(sizeof(arts) / sizeof(arts[0])); i++) {   // the modes' art, and the paint behind it
		UI_Preload(arts[i]->first);
		UI_Preload(arts[i]->then);
		UI_Preload(arts[i]->then_mask);
		UI_Preload(arts[i]->then_mono);
	}
	UI_Preload("play/paint-rise");
	for (i = 0; i < PL_PAINT_FRAMES; i++) UI_Preload(va("play/paint-white-%02d", i));
}

static void Play_Persist(qwl_persist_t *p)
{
	PERSIST(p, mode_sel);
	PERSIST(p, unranked);
	PERSIST(p, qstate);
	PERSIST(p, qstamp);
	PERSIST(p, q_list);
	PERSIST(p, q_n);
}

const qwl_page_t page_play = { .draw = Draw_Play, .click = Play_Click, .key = Play_Key, .command = Play_Command, .prefetch = Play_Prefetch,
                               .persist = Play_Persist };

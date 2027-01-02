/*
QWLeague screen — PLAY: the Orb intro's stage. The arena (gfx/qwl/orb-stage.png,
baked by tools/qwl_orb_stage.py with the eye it was drawn from:
generated/qwl_orb_stage.h) and the orb acted out on it, through that eye, scene
by scene on a loop: thrown up past a level's lip and teleported to, up there;
thrown across a gap and teleported to in flight, the drop onto the far ledge;
thrown through the other player, teleported in on top of them (a telefrag, the
kill feed saying so); left stuck by them till it bursts. You in the accent,
them grey, each a capsule on its ring; the orb a white core crackling blue,
lighting the floor under it. Everything is a function of the scene's clock
(UI_AnimTime: still in a shot pass), its crackle rolled per tick from a hash,
so nothing is kept frame to frame. (The intro itself: qwl_page_play_orb.c.)
*/

#include "qwl_page_play.h"
#include "qwl_orb_stage.h"

#define OS_SCENES   4         // the scenes, in turn...
#define OS_SCENE_T  4.2       // ...each this long (seconds), then the next
#define OS_TELE_AT  1.5       // step 02 (TELEPORT) pressed: the first scene from this far in, the throw seen
#define OS_THROW_AT 0.35f     // a scene's throw: this far in, reaching the wall over this...
#define OS_FLY      0.5f
#define OS_WALL_AT  V3(330, 150, OS_WALL_Z0 - 1)   // ...where it sticks over the upper level (the first scene's, the telefrag's)

#define OS_BODY_H   56.0f     // a player: this tall (units), this round...
#define OS_BODY_R   13.0f
#define OS_RING_R   20.0f     // ...on a ring this wide, a shadow this wide
#define OS_SHADOW_R 18.0f
#define OS_HAND_Y   42.0f     // ...throwing from this high, this far forward of their middle
#define OS_HAND_D   8.0f
#define OS_SEGS     32        // a ring on the floor: this many straight pieces
#define OS_NAME_PX  20.0f     // a player's name: this big (units), this far over them
#define OS_NAME_GAP 8.0f

#define OS_TICK     0.045     // the orb's crackle rolled anew this often (seconds: the in-game orb's ORB_TICK)
#define OS_ARCS     6         // ...its arcs, each this many kinks, this long (units, at most + the most added)
#define OS_KINKS    4
#define OS_ARC_LEN  14.0f
#define OS_ARC_ADD  16.0f
#define OS_CORE_R   6.5f      // ...its core, its glow
#define OS_GLOW_R   34.0f
#define OS_POOL_R   70.0f     // the light it throws on the floor under it, its shadow there
#define OS_DOT_R    9.0f
#define OS_SHADE    0.35f     // a player's far side: this much darker

#define OS_BEAM_H   150.0f    // a teleport's column of light: this tall, this wide, its ring going out this far
#define OS_BEAM_R   16.0f
#define OS_BEAM_OUT 30.0f
#define OS_GONE     0.2f      // ...the leaving faded over this, the landing in over this, its column fading over...
#define OS_LANDED   0.8f      // ...this
#define OS_FUSE_R   24.0f     // a stuck orb's fuse: a ring this wide on the floor by it, running out
#define OS_DROP_R   14.0f     // a teleport in flight: its ring going out from this wide, this much more, over...
#define OS_DROP_OUT 26.0f
#define OS_DROP_T   0.5f      // ...this
#define OS_GIBS     26        // a telefrag: this many bits, flying for this long
#define OS_GIBS_T   1.6f
#define OS_GRAVITY  700.0f    // units / s², the bits'
#define OS_BURST_R  110.0f    // a burst's flash at its widest; its ring on the floor
#define OS_BURST_RING 90.0f
#define OS_BURST_T  0.6f      // ...over this
#define OS_HIT      "-72"     // ...what it takes off them (100 at its heart, less further out: KTX's T_RadiusDamage),
#define OS_HIT_PX   30.0f     // this big, rising this far as it fades
#define OS_HIT_RISE 24.0f
#define OS_FEED_IN  0.2f      // the kill feed: in over this, out over the scene's last this
#define OS_FEED_OUT 0.4f

typedef struct { float x, y, z; } os_v3_t;
typedef struct { float x, y, s; } os_pt_t;   // on the canvas, and what a unit there is at that depth

// The eye, set to the rect the stage is drawn in.
typedef struct {
	qwl_rect_t r;
	float k;                         // canvas units a stage unit
	os_v3_t fwd, right, up;
} os_view_t;

// A scene's moment: who's where, the orb, what shows of its light.
typedef struct {
	int step;                        // the intro's step it's at (0 .. ORB_STEPS - 1)
	os_v3_t me, opp;                 // the players (their feet)...
	float me_a, opp_a;               // ...how present (opp_a 0: no one else)
	qbool orb, trail;                // the orb out (at orb_at), its trail behind it (from `from`)
	os_v3_t orb_at, from;
	int beams;                       // teleports' columns of light: where, how present
	os_v3_t beam[2];
	float beam_a[2];
	float fuse, burst, gibs, feed;   // a stuck orb's fuse left, a burst's k, a telefrag's bits' time, the kill feed (< 0: none)
	float drop;                      // a teleport in flight: its ring going out (< 0: none), at drop_at
	os_v3_t at, drop_at;             // where the fuse, the burst and the bits are
} os_frame_t;

TRANSIENT static double os_t0;     // the scene's clock (UI_AnimTime)...
TRANSIENT static int    os_scene;  // ...and the scene
TRANSIENT static int    os_step;   // the intro's step it was at as last drawn (OrbStage_Step)

// ---------------------------------------------------------------------------
// the eye

static os_v3_t V3(float x, float y, float z)
{
	os_v3_t v;
	v.x = x; v.y = y; v.z = z;
	return v;
}

static os_v3_t Os_Norm(os_v3_t v)
{
	float l = sqrtf(v.x * v.x + v.y * v.y + v.z * v.z);
	return l > 0 ? V3(v.x / l, v.y / l, v.z / l) : V3(0, 0, 1);
}

static os_view_t Os_View(qwl_rect_t r)
{
	os_view_t v;
	v.r = r;
	v.k = r.w / OS_W;
	v.fwd = Os_Norm(V3(OS_AIM_X - OS_CAM_X, OS_AIM_Y - OS_CAM_Y, OS_AIM_Z - OS_CAM_Z));
	v.right = Os_Norm(V3(v.fwd.z, 0, -v.fwd.x));
	v.up = V3(v.fwd.y * v.right.z - v.fwd.z * v.right.y, v.fwd.z * v.right.x - v.fwd.x * v.right.z,
	          v.fwd.x * v.right.y - v.fwd.y * v.right.x);
	return v;
}

// A point of the arena on the canvas (tools/qwl_orb_stage.py's proj).
static os_pt_t Os_P(const os_view_t *v, os_v3_t p)
{
	os_pt_t o;
	float dx = p.x - OS_CAM_X, dy = p.y - OS_CAM_Y, dz = p.z - OS_CAM_Z;
	float zc = max(1.0f, dx * v->fwd.x + dy * v->fwd.y + dz * v->fwd.z);   // (nothing here is behind the eye)
	o.s = OS_F / zc * v->k;
	o.x = v->r.x + (OS_W / 2) * v->k + (dx * v->right.x + dy * v->right.y + dz * v->right.z) * o.s;
	o.y = v->r.y + (OS_H / 2) * v->k - (dx * v->up.x + dy * v->up.y + dz * v->up.z) * o.s;
	return o;
}

// The floor's height under (x, z): the upper level's, the ledge's, else 0.
static float Os_FloorY(float x, float z)
{
	if (x >= OS_UP_X0 && x <= OS_UP_X1 && z >= OS_UP_Z0 && z <= OS_UP_Z1) return OS_UP_H;
	if (x >= OS_LL_X0 && x <= OS_LL_X1 && z >= OS_LL_Z0 && z <= OS_LL_Z1) return OS_LL_H;
	return 0;
}

// [0, 1) from n, the same every time.
static float Os_Rand(unsigned n)
{
	n = (n ^ 61u) ^ (n >> 16);
	n *= 9u;
	n ^= n >> 4;
	n *= 0x27d4eb2du;
	n ^= n >> 15;
	return (float)(n & 0xffffffu) / (float)0x1000000;
}

static os_v3_t Os_Lerp(os_v3_t a, os_v3_t b, float k)
{
	return V3(a.x + (b.x - a.x) * k, a.y + (b.y - a.y) * k, a.z + (b.z - a.z) * k);
}

// ---------------------------------------------------------------------------
// what's drawn on it

// A ring flat on the floor round c, `frac` of it, from the side away from the eye on round.
static void Os_Ring(const os_view_t *v, os_v3_t c, float rad, color_t col, float frac)
{
	int i, n = (int)(OS_SEGS * Clamp01(frac));
	os_pt_t a = Os_P(v, V3(c.x, c.y, c.z + rad)), b;
	for (i = 1; i <= n; i++) {
		float an = (float)M_PI / 2 - i * 2 * (float)M_PI / OS_SEGS;
		b = Os_P(v, V3(c.x + cosf(an) * rad, c.y, c.z + sinf(an) * rad));
		UI_Line(a.x, a.y, b.x, b.y, max(1.0f, 2 * a.s), col);
		a = b;
	}
}

// A soft blot (the glow, tinted, at alpha a) flat on the floor at `at`, rad across: a shadow, a pool of light.
static void Os_Blot(const os_view_t *v, os_v3_t at, float rad, color_t tint, float a)
{
	os_pt_t p = Os_P(v, at), q = Os_P(v, V3(at.x + rad, at.y, at.z));
	float w = fabsf(q.x - p.x);
	UI_PicTint(Rect(p.x - w, p.y - w * 0.4f, 2 * w, w * 0.8f), "glow-white", tint, a);
}

// A player: their shadow and ring on the floor, a capsule (shaded on one side, a visor across it), their name over it.
static void Os_Player(const os_view_t *v, os_v3_t at, color_t col, float a, const char *name)
{
	os_pt_t b, t;
	qwl_text_t nt;
	float w, old;
	if (a <= 0) return;
	b = Os_P(v, at);
	t = Os_P(v, V3(at.x, at.y + OS_BODY_H, at.z));
	w = OS_BODY_R * b.s;
	old = PushAlpha(a);
	Os_Blot(v, at, OS_SHADOW_R, COL_BLACK, 1.0f);
	Os_Ring(v, at, OS_RING_R, col, 1);
	UI_NineSliceTint(Rect(b.x - w, t.y, 2 * w, b.y - t.y), w, "rr-white", col, 1.0f);
	UI_NineSliceTint(Rect(b.x, t.y, w, b.y - t.y), w, "rr-white", COL_BLACK, OS_SHADE);
	UI_Fill(Rect(b.x - w * 0.55f, t.y + w * 0.7f, w * 1.1f, w * 0.32f), COL_WHITE);
	nt = THead(OS_NAME_PX * b.s, col);
	UI_TextAt(b.x - UI_TextWidth(nt, name) / 2, t.y - OS_NAME_GAP * b.s - UI_CapHeight(nt), nt, name);
	PopAlpha(old);
}

// The orb's arcs round p, rolled from `seed`.
static void Os_Arcs(os_pt_t p, unsigned seed)
{
	int i, j;
	for (i = 0; i < OS_ARCS; i++) {
		unsigned s = seed + (unsigned)i * 8u;
		float an = Os_Rand(s) * 2 * (float)M_PI, len = (OS_ARC_LEN + Os_Rand(s + 1) * OS_ARC_ADD) * p.s;
		float px = p.x, py = p.y, x, y;
		for (j = 1; j <= OS_KINKS; j++) {
			an += (Os_Rand(s + 1 + (unsigned)j) - 0.5f) * 0.9f;
			x = p.x + cosf(an) * len * j / OS_KINKS;
			y = p.y + sinf(an) * len * j / OS_KINKS;
			UI_Line(px, py, x, y, max(1.0f, 1.6f * p.s), COL_ORB);
			px = x;
			py = y;
		}
	}
}

// The orb at `at`, t into the scene: its light pooled under it, its glow, its arcs (rolled anew each tick), its core.
static void Os_Orb(const os_view_t *v, os_v3_t at, double t)
{
	os_pt_t p = Os_P(v, at);
	os_v3_t floor = V3(at.x, Os_FloorY(at.x, at.z), at.z);
	unsigned tick = (unsigned)(t / OS_TICK) * 64u;
	float g = OS_GLOW_R * p.s;
	UI_BlendAdd();
	Os_Blot(v, floor, OS_POOL_R, COL_ORB, 0.5f);
	UI_BlendNormal();
	Os_Blot(v, floor, OS_DOT_R, COL_BLACK, 0.9f);
	UI_BlendAdd();
	UI_PicTint(Rect(p.x - g, p.y - g, 2 * g, 2 * g), "glow-white", COL_ORB, 1.0f);
	Os_Arcs(p, tick);
	UI_BlendNormal();
	UI_Circle(p.x, p.y, OS_CORE_R * p.s * (0.9f + 0.2f * Os_Rand(tick + 63)), COL_WHITE);
}

// The orb's way from `from` to `to`, dashed.
static void Os_Trail(const os_view_t *v, os_v3_t from, os_v3_t to)
{
	os_pt_t a = Os_P(v, from), b = Os_P(v, to);
	float dx = b.x - a.x, dy = b.y - a.y, len = sqrtf(dx * dx + dy * dy), dash = 6 * a.s, d, old;
	if (len < 1 || dash <= 0) return;
	old = PushAlpha(0.5f);
	for (d = 0; d < len; d += 2.4f * dash) {
		float e = min(len, d + dash);
		UI_Line(a.x + dx * d / len, a.y + dy * d / len, a.x + dx * e / len, a.y + dy * e / len, max(1.0f, 2 * a.s), COL_ORB);
	}
	PopAlpha(old);
}

// A teleport's column of light at `at` (where they left, where they landed), its ring going out as it fades.
static void Os_Beam(const os_view_t *v, os_v3_t at, float a)
{
	os_pt_t b = Os_P(v, at), t = Os_P(v, V3(at.x, at.y + OS_BEAM_H, at.z));
	float w = OS_BEAM_R * b.s, old = PushAlpha(a);
	UI_BlendAdd();
	UI_PicTint(Rect(b.x - w, t.y, 2 * w, b.y - t.y), "beam-up", COL_ORB, 0.8f);
	UI_BlendNormal();
	Os_Ring(v, at, OS_BEAM_R + (1 - a) * OS_BEAM_OUT, COL_ORB, 1);
	PopAlpha(old);
}

// A burst at `at`, k through it: the flash swelling as it fades, its ring out along the floor.
static void Os_Burst(const os_view_t *v, os_v3_t at, float k)
{
	os_pt_t p = Os_P(v, at);
	float g = (OS_GLOW_R + k * OS_BURST_R) * p.s, old;
	UI_BlendAdd();
	UI_PicTint(Rect(p.x - g, p.y - g, 2 * g, 2 * g), "glow-white", COL_WHITE, 1 - k);
	UI_BlendNormal();
	old = PushAlpha(1 - k);
	Os_Ring(v, V3(at.x, Os_FloorY(at.x, at.z), at.z - 6), OS_RING_R + k * OS_BURST_RING, COL_ORB, 1);
	PopAlpha(old);
}

// A telefrag's bits, t seconds after: thrown out of where they stood, falling, still on the floor once down.
static void Os_Gibs(const os_view_t *v, os_v3_t at, float t)
{
	float old = PushAlpha(1 - Clamp01((t - OS_GIBS_T + 0.4f) / 0.4f));
	unsigned i;
	for (i = 0; i < OS_GIBS; i++) {
		float vx = (Os_Rand(i * 4u) - 0.5f) * 260, vy = 120 + Os_Rand(i * 4u + 1) * 220, vz = (Os_Rand(i * 4u + 2) - 0.5f) * 260;
		float sz = 3 + Os_Rand(i * 4u + 3) * 4, x = at.x + vx * t, z = at.z + vz * t;
		float y = max(Os_FloorY(x, z), at.y + 30 + vy * t - OS_GRAVITY / 2 * t * t);
		os_pt_t p = Os_P(v, V3(x, y, z));
		UI_Fill(Rect(p.x - sz * p.s, p.y - sz * p.s, 2 * sz * p.s, 2 * sz * p.s), COL_GIB);
	}
	PopAlpha(old);
}

// The kill feed's line, top right of the stage: THEM was telefragged by YOU.
static void Os_Feed(const os_view_t *v, float a)
{
	static const char mid[] = "  was telefragged by  ";
	qwl_text_t them = THead(WP(17), COL_FG_2), by = TBody(WP(14), COL_FG), you = THead(WP(17), COL_ACCENT);
	float w = UI_TextWidth(them, "THEM") + UI_TextWidth(by, mid) + UI_TextWidth(you, "YOU"), h = WP(34);
	float x = v->r.x + v->r.w - WP(16) - w, y = v->r.y + WP(16), cy = y + h / 2, old = PushAlpha(a);
	UI_NineSliceTint(Rect(x - WP(12), y, w + WP(24), h), WP(6), "rr-white", COL_BLACK, 0.7f);
	x += UI_TextAt(x, cy - UI_CapHeight(them) / 2, them, "THEM");
	x += UI_TextAt(x, cy - UI_CapHeight(by) / 2, by, mid);
	UI_TextAt(x, cy - UI_CapHeight(you) / 2, you, "YOU");
	PopAlpha(old);
}

// ---------------------------------------------------------------------------
// the scenes: each fills a moment from its clock t (seconds in)

static void Os_Empty(os_frame_t *f)
{
	memset(f, 0, sizeof(*f));
	f->me_a = 1;
	f->fuse = f->burst = f->gibs = f->feed = f->drop = -1;
}

static os_v3_t Os_Hand(os_v3_t feet)
{
	return V3(feet.x + OS_HAND_D, feet.y + OS_HAND_Y, feet.z + OS_HAND_D);
}

// The orb thrown from `hand` (OS_THROW_AT in), reaching `to` over `fly`, slowing as it sticks.
static void Os_Throw(os_frame_t *f, float t, float fly, os_v3_t hand, os_v3_t to)
{
	float k = Clamp01((t - OS_THROW_AT) / fly);
	f->orb = t > OS_THROW_AT;
	f->orb_at = Os_Lerp(hand, to, EaseOutCubic(k));
	f->trail = k < 1;
	f->from = hand;
}

// A teleport, `at` seconds in, from where they stand to `to`: gone there, the orb with them; a column at each end.
static void Os_Teleport(os_frame_t *f, float t, float at, os_v3_t to)
{
	if (t < at) return;
	if (t < at + 3 * OS_GONE) {
		f->beam[f->beams] = f->me;
		f->beam_a[f->beams++] = 1 - Clamp01((t - at) / (3 * OS_GONE));
	}
	f->me = to;
	f->me_a = Clamp01((t - at) / OS_GONE);
	f->orb = false;
	f->beam[f->beams] = to;
	f->beam_a[f->beams++] = 1 - Clamp01((t - at) / OS_LANDED);
}

// Up a level: thrown from the floor over the upper level's lip, stuck on the wall; there.
static void Os_SceneUp(os_frame_t *f, float t)
{
	f->me = V3(110, 0, 80);
	f->step = t < OS_TELE_AT + 0.1f ? 0 : 1;
	Os_Throw(f, t, OS_FLY, Os_Hand(f->me), OS_WALL_AT);
	Os_Teleport(f, t, 1.75f, V3(330, OS_UP_H, 296));
}

// Across the gap: thrown from the upper level, teleported to in flight; the drop onto the ledge.
static void Os_SceneGap(os_frame_t *f, float t)
{
	const float at = 1.2f, fly = 0.9f, fall = 0.45f;
	os_v3_t hand, aim = V3(OS_LL_X0, OS_UP_H + 46, 262), o;   // (aim: thrown at the far side, past the ledge)
	float k, top;
	f->step = 2;
	f->me = V3(350, OS_UP_H, 215);
	hand = Os_Hand(f->me);
	f->orb = t > OS_THROW_AT && t < at;
	f->orb_at = Os_Lerp(hand, aim, Clamp01((t - OS_THROW_AT) / fly));
	f->trail = true;
	f->from = hand;
	if (t < at) return;
	o = Os_Lerp(hand, aim, Clamp01((at - OS_THROW_AT) / fly));   // (where it was when they went to it)
	k = Clamp01((t - at) / fall);
	top = o.y - OS_HAND_Y;
	Os_Teleport(f, t, at, V3(o.x, top - (top - OS_LL_H) * k * k, o.z));
	f->beams = t < at + 3 * OS_GONE ? 1 : 0;   // (in the air: no column where they land, its ring instead)
	f->drop = Clamp01((t - at) / OS_DROP_T);
	f->drop_at = V3(o.x, o.y - 20, o.z);
}

// A telefrag: thrown through them (players don't stop it), stuck behind them; teleported in on top of them.
static void Os_SceneFrag(os_frame_t *f, float t)
{
	const float at = 1.55f;
	f->step = 3;
	f->me = V3(110, 0, 80);
	f->opp = V3(322, OS_UP_H, 296);
	f->opp_a = 1;
	Os_Throw(f, t, OS_FLY, Os_Hand(f->me), OS_WALL_AT);
	Os_Teleport(f, t, at, V3(326, OS_UP_H, 296));
	if (t < at) return;
	f->opp_a = 0;
	f->gibs = t - at;
	f->at = f->opp;
	f->feed = Clamp01((t - at) / OS_FEED_IN) * (1 - Clamp01((t - (float)OS_SCENE_T + OS_FEED_OUT) / OS_FEED_OUT));
}

// A burst: stuck on the ledge's face by them, left: its fuse runs out, it goes off.
static void Os_SceneBurst(os_frame_t *f, float t)
{
	const float stuck = 0.75f, at = 2.75f;
	os_v3_t stick = V3(72, 34, OS_LL_Z0 - 1);
	f->step = 4;
	f->me = V3(150, 0, 70);
	f->opp = V3(60, 0, 160);
	f->opp_a = 1;
	if (t < at) Os_Throw(f, t, OS_FLY - 0.1f, Os_Hand(f->me), stick);   // (nearer: there sooner)
	if (t > stuck && t < at) {
		f->fuse = 1 - (t - stuck) / (at - stuck);
		f->at = V3(stick.x, 0, stick.z - 20);
	}
	if (t >= at) {
		f->burst = Clamp01((t - at) / OS_BURST_T);
		f->at = stick;
	}
}

// ---------------------------------------------------------------------------
// the stage

void OrbStage_Play(int step)
{
	os_scene = step <= 1 ? 0 : min(step - 1, OS_SCENES - 1);
	os_t0 = UI_AnimTime() - (step == 1 ? OS_TELE_AT : 0);
}

// The scene's moment now (the next scene once one's done); t: how far in.
static void Os_Now(os_frame_t *f, double *t)
{
	double now = UI_AnimTime();
	if (now - os_t0 > OS_SCENE_T || now < os_t0) {
		os_scene = (os_scene + 1) % OS_SCENES;
		os_t0 = now;
	}
	*t = now - os_t0;
	Os_Empty(f);
	switch (os_scene) {
		case 0:  Os_SceneUp(f, (float)*t); break;
		case 1:  Os_SceneGap(f, (float)*t); break;
		case 2:  Os_SceneFrag(f, (float)*t); break;
		default: Os_SceneBurst(f, (float)*t); break;
	}
}

int OrbStage_Step(void)
{
	return os_step;
}

// The orb and its trail.
static void Os_OrbOut(const os_view_t *v, const os_frame_t *f, double t)
{
	if (f->trail) Os_Trail(v, f->from, f->orb_at);
	Os_Orb(v, f->orb_at, t);
}

// What's on the floor, the farther first (them, you, the orb: by depth); then the teleports' light.
static void Os_Actors(const os_view_t *v, const os_frame_t *f, double t)
{
	qbool orb_first = f->orb && f->orb_at.z > f->me.z, opp_first = f->opp_a > 0 && f->opp.z >= f->me.z;
	int i;
	if (orb_first) Os_OrbOut(v, f, t);
	if (opp_first) Os_Player(v, f->opp, COL_FG_2, f->opp_a, "THEM");
	Os_Player(v, f->me, COL_ACCENT, f->me_a, "YOU");
	if (f->opp_a > 0 && !opp_first) Os_Player(v, f->opp, COL_FG_2, f->opp_a, "THEM");
	if (f->orb && !orb_first) Os_OrbOut(v, f, t);
	for (i = 0; i < f->beams; i++) Os_Beam(v, f->beam[i], f->beam_a[i]);
}

// A burst and what it does to them: the flash over them, what it took off them rising off them.
static void Os_BurstHit(const os_view_t *v, const os_frame_t *f)
{
	os_pt_t o = Os_P(v, V3(f->opp.x, f->opp.y + OS_BODY_H + 16, f->opp.z));
	qwl_text_t ht = THead(OS_HIT_PX * o.s, COL_LOSS);
	float old;
	Os_Burst(v, f->at, f->burst);
	Os_Player(v, f->opp, COL_FG_2, 1, "THEM");
	old = PushAlpha(1 - f->burst * 0.6f);
	UI_TextAt(o.x - UI_TextWidth(ht, OS_HIT) / 2, o.y - f->burst * OS_HIT_RISE * o.s, ht, OS_HIT);
	PopAlpha(old);
}

void OrbStage_Draw(qwl_rect_t r)
{
	os_view_t v = Os_View(r);
	os_frame_t f;
	double t;
	float old;
	Os_Now(&f, &t);
	os_step = f.step;
	UI_Pic(r, "orb-stage", 1.0f);
	UI_ClipBegin(r);
	Os_Actors(&v, &f, t);
	if (f.fuse >= 0) Os_Ring(&v, f.at, OS_FUSE_R, COL_ACCENT, f.fuse);
	if (f.drop >= 0) {
		old = PushAlpha(1 - f.drop);
		Os_Ring(&v, f.drop_at, OS_DROP_R + f.drop * OS_DROP_OUT, COL_ORB, 1);
		PopAlpha(old);
	}
	if (f.gibs >= 0) Os_Gibs(&v, f.at, f.gibs);
	if (f.burst >= 0) Os_BurstHit(&v, &f);
	if (f.feed > 0) Os_Feed(&v, f.feed);
	UI_ClipEnd();
}

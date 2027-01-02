/*
Warps in the game's 3D view (qwl_warp.h): the frame's warps kept, aged, seen
from the eye and handed to the renderer's pass.
*/
#include "quakedef.h"
#include "qwl_warp.h"
#include "qwl_host.h"
#include "r_local.h"
#include "pmove.h"
#include "r_particles_qmb.h"   // lhrandom

#define WARP_SLOTS        16       // warps up at once, drawn or not

#define WARP_NEAR         8.0f     // units ahead of the eye a warp must be to be drawn
#define WARP_REACH_MAX    0.35f    // a warp's reach on screen at most, a share of the view's height (one at the eye)
#define WARP_SEEN_SLACK   12.0f    // a warp is in sight when the line to it from the eye stops this near it
#define WARP_TIME_WRAP    1000.0   // seconds: the shimmer's clock wraps, so a float holds it finely

#define WARP_SHIMMER_IN   0.12f    // a timed shimmer comes up over this share of its life, then dies away over the rest

// The warps there are.
typedef enum {
	WARP_HOLD,     // a lens held on an orb while it's there
	WARP_RIPPLE,   // a burst's ring
	WARP_PINCH,    // where a player teleported out: the picture twisted shut...
	WARP_SCAR,     // ...and a shimmer left hanging there
	WARP_ARRIVE,   // where a player landed: the picture bulged out once
	WARP_KINDS
} warp_kind_t;

// What each kind is. shape: the shader's. reach: its radius in the world (a ripple's at its end),
// units. strength: the shader's (a lens's and a ripple's shift at their peak as a share of their
// reach; a pinch's twist, radians). life: seconds (a held lens's fade in, and out).
typedef struct warp_spec_s {
	qwl_warp_shape_t shape;
	float reach;
	float strength;
	float life;
} warp_spec_t;

static const warp_spec_t warp_specs[] = {
	{ WARP_SHAPE_LENS,   44.0f,  0.07f,  0.25f },   // WARP_HOLD: an orb's lens
	{ WARP_SHAPE_RIPPLE, 200.0f, 0.035f, 0.55f },   // WARP_RIPPLE: a burst's ring, as far as its damage reaches
	{ WARP_SHAPE_PINCH,  84.0f,  2.6f,   0.75f },   // WARP_PINCH: twice a player's size, so it's seen across a room
	{ WARP_SHAPE_LENS,   70.0f,  0.2f,   1.8f },    // WARP_SCAR: the air where they stood still shaking, long enough to be noticed
	{ WARP_SHAPE_LENS,   64.0f,  0.32f,  0.5f },    // WARP_ARRIVE: a hard bulge, a player's size and a half, let go at once
};
typedef char warp_specs_fit[(int)(sizeof(warp_specs) / sizeof(warp_specs[0])) == WARP_KINDS ? 1 : -1];

// One warp. Plain data.
typedef struct warp_s {
	warp_kind_t kind;
	int    key;                // a held lens's entity; 0 for the rest
	vec3_t origin;
	double born;               // cl.time
	float  fade;               // 0..1: a held lens's, as it's held in sight; a timed warp's, in sight or not (a shimmer's dying away)
	int    held;               // the frame a lens was last held (warp_frame)
	float  seed;               // its shimmer's phase, so no two move as one
	qbool  live;
} warp_t;

static warp_t warps[WARP_SLOTS];
static int    warp_frame;      // frames drawn, so a lens knows whether this one held it

// A free slot made fresh for a warp of kind at origin, else NULL (full).
static warp_t *Warp_New(warp_kind_t kind, const vec3_t origin)
{
	int i;

	for (i = 0; i < WARP_SLOTS; i++) {
		warp_t *w = &warps[i];

		if (w->live)
			continue;
		memset(w, 0, sizeof(*w));
		w->kind = kind;
		VectorCopy(origin, w->origin);
		w->born = cl.time;
		w->seed = lhrandom(0, 2 * (float)M_PI);
		w->live = true;
		return w;
	}

	QWL_TableFull("warps (WARP_SLOTS)", WARP_SLOTS);
	return NULL;
}

void QWL_Warp_Hold(int key, const vec3_t origin)
{
	warp_t *w = NULL;
	int i;

	if (key <= 0)
		return;
	for (i = 0; i < WARP_SLOTS && !w; i++) {
		if (warps[i].live && warps[i].key == key)
			w = &warps[i];
	}
	if (!w) {
		w = Warp_New(WARP_HOLD, origin);
		if (!w)
			return;
		w->key = key;
	}

	VectorCopy(origin, w->origin);
	w->held = warp_frame;
}

void QWL_Warp_Ripple(const vec3_t origin)
{
	Warp_New(WARP_RIPPLE, origin);
}

void QWL_Warp_Pinch(const vec3_t origin)
{
	Warp_New(WARP_PINCH, origin);
	Warp_New(WARP_SCAR, origin);
}

void QWL_Warp_Arrive(const vec3_t origin)
{
	Warp_New(WARP_ARRIVE, origin);
}

// Is origin in sight from the eye: nothing of the world between?
static qbool Warp_InSight(const vec3_t origin)
{
	vec3_t from, to, d;
	trace_t hit;

	VectorCopy(r_refdef.vieworg, from);
	VectorCopy(origin, to);
	hit = PM_TraceLine(from, to);
	if (hit.fraction >= 1)
		return true;
	VectorSubtract(hit.endpos, to, d);
	return VectorLength(d) <= WARP_SEEN_SLACK;
}

// Ages w by a frame: a lens's fade toward whether it's held and in sight, a timed warp's progress.
// Its progress (0..1), or -1 once it's over (its slot freed).
static float Warp_Age(warp_t *w, qbool in_sight)
{
	const warp_spec_t *spec = &warp_specs[w->kind];
	float t;

	if (w->kind == WARP_HOLD) {
		float step = (float)cls.frametime / spec->life;

		if (w->held == warp_frame && in_sight)
			w->fade = min(1, w->fade + step);
		else
			w->fade = max(0, w->fade - step);
		if (w->fade <= 0 && w->held != warp_frame) {
			w->live = false;
			return -1;
		}
		return 0;
	}

	t = (float)(cl.time - w->born) / spec->life;
	if (t >= 1 || t < 0) {   // over, or a clock that went back (a new map)
		w->live = false;
		return -1;
	}
	w->fade = in_sight ? 1 : 0;
	if (spec->shape == WARP_SHAPE_LENS)   // a timed shimmer: up fast, then dying away
		w->fade *= t < WARP_SHIMMER_IN ? t / WARP_SHIMMER_IN : (1 - t) / (1 - WARP_SHIMMER_IN);
	return t;
}

// The 3D view's rectangle on screen, in pixels from its bottom left: x, y, width, height. False when it has none.
static qbool Warp_View(float view[4])
{
	if (vid.width <= 0 || vid.height <= 0 || r_refdef.vrect.width <= 0 || r_refdef.vrect.height <= 0)
		return false;

	view[0] = (float)r_refdef.vrect.x * glwidth / vid.width;
	view[1] = (float)(vid.height - r_refdef.vrect.y - r_refdef.vrect.height) * glheight / vid.height;
	view[2] = (float)r_refdef.vrect.width * glwidth / vid.width;
	view[3] = (float)r_refdef.vrect.height * glheight / vid.height;
	return true;
}

// Where origin is on screen, as the 3D view's projection has it (R_SetupViewport): its centre (pixels) and
// reach units round it, in pixels, in at. False when it's behind the eye or off the view.
static qbool Warp_Project(const vec3_t origin, float reach, const float view[4], float at[3])
{
	float tan_y = tanf((float)DEG2RAD(r_refdef.fov_y) / 2);
	float tan_x = tan_y * r_refdef.vrect.width / r_refdef.vrect.height;
	vec3_t d;
	float z;

	VectorSubtract(origin, r_refdef.vieworg, d);
	z = DotProduct(d, vpn);
	if (z < WARP_NEAR || tan_y <= 0)
		return false;

	at[0] = view[0] + (1 + DotProduct(d, vright) / (z * tan_x)) * view[2] / 2;
	at[1] = view[1] + (1 + DotProduct(d, vup) / (z * tan_y)) * view[3] / 2;
	at[2] = min(reach / (z * tan_y) * view[3] / 2, view[3] * WARP_REACH_MAX);

	return at[0] + at[2] > view[0] && at[0] - at[2] < view[0] + view[2]
		&& at[1] + at[2] > view[1] && at[1] - at[2] < view[1] + view[3];
}

// w aged a frame and, if it shows, added to frame.
static void Warp_Add(warp_t *w, const float view[4], qwl_warp_frame_t *frame)
{
	const warp_spec_t *spec = &warp_specs[w->kind];
	float progress = Warp_Age(w, Warp_InSight(w->origin));
	float *at, *how;

	if (progress < 0 || w->fade <= 0 || frame->count >= QWL_WARPS_DRAWN)
		return;
	at = frame->at[frame->count];
	how = frame->how[frame->count];
	if (!Warp_Project(w->origin, spec->reach, view, at))
		return;

	at[3] = (float)spec->shape;
	how[0] = spec->strength;
	how[1] = progress;
	how[2] = w->fade;
	how[3] = w->seed;
	frame->count++;
}

void QWL_Warp_Draw(void)
{
	qwl_warp_frame_t frame;
	float view[4];
	int i;

	memset(&frame, 0, sizeof(frame));
	if (cls.state != ca_active) {
		memset(warps, 0, sizeof(warps));   // out of the game: none carried into the next
		return;
	}
	if (glwidth > 0 && glheight > 0 && Warp_View(view)) {
		for (i = 0; i < WARP_SLOTS; i++) {
			if (warps[i].live)
				Warp_Add(&warps[i], view, &frame);
		}
	}
	warp_frame++;
	if (frame.count == 0)
		return;

	frame.view[0] = view[0] / glwidth;
	frame.view[1] = view[1] / glheight;
	frame.view[2] = (view[0] + view[2]) / glwidth;
	frame.view[3] = (view[1] + view[3]) / glheight;
	frame.pixels[0] = (float)glwidth;
	frame.pixels[1] = (float)glheight;
	frame.time = (float)fmod(cl.time, WARP_TIME_WRAP);

#ifdef RENDERER_OPTION_MODERN_OPENGL
	if (R_UseModernOpenGL()) {
		GLM_QWL_Warp(&frame);
		return;
	}
#endif
#ifdef RENDERER_OPTION_CLASSIC_OPENGL
	if (R_UseImmediateOpenGL()) {
		GLC_QWL_Warp(&frame);
	}
#endif
}

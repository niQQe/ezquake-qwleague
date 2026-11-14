/*
Orb mode's orb in the game (qwl_orb.h): its charge drawn each frame, its light
and hum kept on it, and its burst.
*/
#include "quakedef.h"
#include "qwl_orb.h"
#include "qwl_host.h"
#include "gl_model.h"
#include "vx_stuff.h"
#include "r_lighting.h"
#include "r_particles_qmb.h"
#include "pmove.h"
#include "qmb_particles.h"
#include "qsound.h"

#define ORB_MODEL         "progs/s_light.spr"   // KTX's orb.c sends these two
#define ORB_EFFECTS       (EF_RED | EF_GREEN | EF_BLUE)
#define ORB_BURST_SOUND   "qwl/orb_burst.wav"   // tools/qwl_sounds.py

// The charge is redrawn every frame where the orb is now, so a flying orb stays a ball and leaves nothing behind.
// Its crackle (the arcs' jitter, the core, the light, a strike) is rolled anew each tick: a buzz, not a smooth glow.
#define ORB_TICK          0.045    // seconds
#define ORB_FRAME_LIFE    2.0f     // a frame's particles live this many frames, so none blink out between frames
#define ORB_FRAME_LIFE_MIN 0.013f  // seconds, when the frame time is unknown (VX_LightningBeam's)
#define ORB_SEEN_TIMEOUT  1.0      // seconds unseen before a slot goes to another orb

#define ORB_SLOTS         32       // orbs drawn at once: one per player at most

#define ORB_LIGHT_RADIUS  200.0f   // a rocket's light (r_part_trails.c), scaled by r_rocketlight as it is
#define ORB_LIGHT_LOW     0.75f    // each tick's light is a random share of it, between these two
#define ORB_LIGHT_HIGH    1.1f
#define ORB_LIGHT_LIFE    0.1f
#define ORB_GLOBE_ON      2        // CL_NewDlight's bubble: gl_rl_globe's flash-blended globe, as a rocket's
#define ORB_GLOBE_OFF     1

#define ORB_CORE_SIZE     5.5f     // the white sphere, its size rolled between these each tick (a billboard's half-width)
#define ORB_CORE_FLARE    6.5f
#define ORB_GLOW_SIZE     10.0f    // a faint glow just round it, so it reads as lit

// Arcs wrap round the core, each spinning on its own tilted orbit and lasting a while before another takes its place.
#define ORB_ARCS          7
#define ORB_ARC_JOINTS    8        // segments per arc, so it curves
#define ORB_ARC_RADIUS_MIN 6.0f    // its orbit's radius
#define ORB_ARC_RADIUS_MAX 9.0f
#define ORB_ARC_SPAN_MIN  1.0f     // radians of the orbit it covers
#define ORB_ARC_SPAN_MAX  2.2f
#define ORB_ARC_SPIN_MIN  7.0f     // radians a second, either way
#define ORB_ARC_SPIN_MAX  14.0f
#define ORB_ARC_LIFE_MIN  0.2f     // seconds on one orbit
#define ORB_ARC_LIFE_MAX  0.55f
#define ORB_ARC_JITTER    0.8f     // a joint's crackle off the orbit, any way
#define ORB_ARC_WIDTH     1.2f

// Bolts (a strike off the orb, the burst's): straight to their end but for a kink at each inner joint.
#define ORB_BOLT_JOINTS   4
#define ORB_BOLT_KINK     0.3f     // a joint's kink, as a share of its segment's length

#define ORB_STRIKE_REACH  96.0f    // a strike lands on a surface this near
#define ORB_STRIKE_WIDTH  2.0f
#define ORB_SPARKS        2        // where a strike lands
#define ORB_SPARK_SPEED   80.0f
#define ORB_SPARK_LIFE    0.3f

// The burst: a stuck orb run out (KTX sends it as TE_TAREXPLOSION, its damage reaching some 140 units).
#define ORB_BURST_NEAR       24.0f    // a blob explosion this near an orb...
#define ORB_BURST_RECENT     0.5      // ...seen this lately (seconds) is its burst
#define ORB_BURST_LIGHT      380.0f   // its flash's radius, gone in ORB_BURST_LIGHT_LIFE
#define ORB_BURST_LIGHT_LIFE 0.35f
#define ORB_BURST_FLASH      34.0f    // the white pop at its heart (a billboard's half-width), shrinking away
#define ORB_BURST_FLASH_LIFE 0.22f
#define ORB_BURST_RINGS      2        // shockwaves, any tilt
#define ORB_BURST_RING_REACH 120.0f   // how wide a ring grows (from nothing) in its life
#define ORB_BURST_RING_LIFE  0.45f
#define ORB_BURST_BOLTS      12       // bolts thrown out, each to a surface or its reach
#define ORB_BURST_REACH_MIN  70.0f
#define ORB_BURST_REACH_MAX  140.0f
#define ORB_BURST_BOLT_WIDTH 3.0f
#define ORB_BURST_BOLT_LIFE  0.3f     // thinning away all the while
#define ORB_BURST_SPARKS     36
#define ORB_BURST_SPARK_SPEED 320.0f
#define ORB_BURST_SPARK_LIFE 0.9f

static const byte orb_core_colour[4]  = { 255, 255, 255, 255 };
static const byte orb_glow_colour[4]  = { 120, 130, 150, 255 };
static const byte orb_bolt_colour[4]  = { 230, 238, 255, 255 };   // arcs and bolts
static const byte orb_spark_colour[4] = { 235, 242, 255, 255 };   // sparks and the burst's pop
static const byte orb_ring_colour[4]  = { 170, 195, 255, 255 };
static const byte orb_light_colour[3] = { 215, 225, 255 };

// One arc: its orbit (the plane of u and v, at radius), where on it it is, and the joints' crackle this tick.
typedef struct orb_arc_s {
	vec3_t u, v;                    // unit, at right angles
	float  radius;
	float  angle;                   // its start, radians, at born
	float  span;
	float  spin;                    // radians a second
	double born, dies;              // cl.time
	vec3_t jitter[ORB_ARC_JOINTS + 1];
} orb_arc_t;

// A bolt: where it ends, and each inner joint's kink off the straight line to there.
typedef struct orb_bolt_s {
	vec3_t end;
	vec3_t kink[ORB_BOLT_JOINTS - 1];
} orb_bolt_t;

// One orb's charge. Plain data.
typedef struct orb_charge_s {
	int        number;              // its entity; 0 for a free slot
	double     seen;                // cl.time it was last drawn
	vec3_t     origin;              // where it was then
	double     next_tick;           // cl.time
	float      light;               // this tick's share of ORB_LIGHT_RADIUS
	float      core;                // this tick's core size
	orb_arc_t  arcs[ORB_ARCS];
	orb_bolt_t strike;
	qbool      striking;            // strike is this tick's
} orb_charge_t;

static orb_charge_t orb_charges[ORB_SLOTS];

qbool QWL_Orb_Is(const entity_state_t *state)
{
	const model_t *model;

	if ((state->effects & ORB_EFFECTS) != ORB_EFFECTS)
		return false;
	if (state->number <= 0 || state->number >= MAX_EDICTS)
		return false;
	if (state->modelindex <= 0 || state->modelindex >= MAX_MODELS)
		return false;

	model = cl.model_precache[state->modelindex];

	return model != NULL && strcmp(model->name, ORB_MODEL) == 0;
}

// The orb's slot: its own, else one unseen for ORB_SEEN_TIMEOUT (or a clock that went back), made fresh. NULL when full.
static orb_charge_t *ChargeFor(int number)
{
	orb_charge_t *free_slot = NULL;
	int i;

	for (i = 0; i < ORB_SLOTS; i++) {
		orb_charge_t *charge = &orb_charges[i];

		if (charge->number == number)
			return charge;
		if (!free_slot && (charge->number == 0 || fabs(cl.time - charge->seen) > ORB_SEEN_TIMEOUT))
			free_slot = charge;
	}

	if (!free_slot) {
		QWL_TableFull("orbs on screen (ORB_SLOTS)", ORB_SLOTS);
		return NULL;
	}

	memset(free_slot, 0, sizeof(*free_slot));
	free_slot->number = number;
	free_slot->next_tick = cl.time;
	S_PrecacheSound(ORB_BURST_SOUND);   // loaded now, not as it bursts
	return free_slot;
}

static void RandomDir(vec3_t dir)
{
	do {
		dir[0] = lhrandom(-1, 1);
		dir[1] = lhrandom(-1, 1);
		dir[2] = lhrandom(-1, 1);
	} while (VectorNormalize(dir) < 0.1f);
}

static void RandomOffset(vec3_t offset, float reach)
{
	offset[0] = lhrandom(-reach, reach);
	offset[1] = lhrandom(-reach, reach);
	offset[2] = lhrandom(-reach, reach);
}

// A fresh orbit for an arc, from now: any tilt, any start, either way round.
static void ArcNew(orb_arc_t *arc)
{
	vec3_t axis;

	RandomDir(axis);
	PerpendicularVector(arc->u, axis);
	CrossProduct(axis, arc->u, arc->v);

	arc->radius = lhrandom(ORB_ARC_RADIUS_MIN, ORB_ARC_RADIUS_MAX);
	arc->angle = lhrandom(0, 2 * (float)M_PI);
	arc->span = lhrandom(ORB_ARC_SPAN_MIN, ORB_ARC_SPAN_MAX);
	arc->spin = lhrandom(ORB_ARC_SPIN_MIN, ORB_ARC_SPIN_MAX) * ((rand() & 1) ? 1 : -1);
	arc->born = cl.time;
	arc->dies = cl.time + lhrandom(ORB_ARC_LIFE_MIN, ORB_ARC_LIFE_MAX);
}

// A bolt from start to the first surface along dir, or to reach: its end and kinks. False when start is in a wall.
static qbool RollBolt(vec3_t start, const vec3_t dir, float reach, orb_bolt_t *bolt, trace_t *hit)
{
	vec3_t end;
	float kink;
	int j;

	VectorMA(start, reach, dir, end);
	*hit = PM_TraceLine(start, end);
	if (hit->startsolid)
		return false;

	VectorCopy(hit->endpos, bolt->end);
	kink = reach * hit->fraction / ORB_BOLT_JOINTS * ORB_BOLT_KINK;
	for (j = 0; j < ORB_BOLT_JOINTS - 1; j++)
		RandomOffset(bolt->kink[j], kink);
	return true;
}

static void DrawBolt(const orb_bolt_t *bolt, const vec3_t start, float width, float life)
{
	vec3_t from, to, step;
	int j;

	VectorSubtract(bolt->end, start, step);
	VectorScale(step, 1.0f / ORB_BOLT_JOINTS, step);

	VectorCopy(start, from);
	for (j = 0; j < ORB_BOLT_JOINTS - 1; j++) {
		VectorMA(start, j + 1, step, to);
		VectorAdd(to, bolt->kink[j], to);
		AddParticle(p_lightningbeam, from, 1, width, life, (byte *)orb_bolt_colour, to);
		VectorCopy(to, from);
	}
	VectorCopy(bolt->end, to);
	AddParticle(p_lightningbeam, from, 1, width, life, (byte *)orb_bolt_colour, to);
}

// A strike, if a random direction meets a surface within ORB_STRIKE_REACH, with sparks thrown where it lands.
static qbool RollStrike(vec3_t origin, orb_bolt_t *strike)
{
	vec3_t dir, spark;
	trace_t hit;
	int k;

	RandomDir(dir);
	if (!RollBolt(origin, dir, ORB_STRIKE_REACH, strike, &hit) || hit.fraction >= 1)
		return false;

	for (k = 0; k < ORB_SPARKS; k++) {
		VectorScale(hit.plane.normal, ORB_SPARK_SPEED, spark);
		spark[0] += lhrandom(-ORB_SPARK_SPEED, ORB_SPARK_SPEED);
		spark[1] += lhrandom(-ORB_SPARK_SPEED, ORB_SPARK_SPEED);
		spark[2] += lhrandom(-ORB_SPARK_SPEED, ORB_SPARK_SPEED);
		AddParticle(p_smallspark, hit.endpos, 1, 1, ORB_SPARK_LIFE, (byte *)orb_spark_colour, spark);
	}
	return true;
}

// This tick's crackle: the core, each arc's jitter (and a new orbit for any whose time is up), and maybe a strike.
// QMB only (the strike's sparks).
static void Roll(orb_charge_t *charge, vec3_t origin)
{
	int i, j;

	charge->core = lhrandom(ORB_CORE_SIZE, ORB_CORE_FLARE);

	for (i = 0; i < ORB_ARCS; i++) {
		orb_arc_t *arc = &charge->arcs[i];

		if (cl.time >= arc->dies || arc->dies > cl.time + ORB_ARC_LIFE_MAX)
			ArcNew(arc);
		for (j = 0; j <= ORB_ARC_JOINTS; j++)
			RandomOffset(arc->jitter[j], ORB_ARC_JITTER);
	}

	charge->striking = RollStrike(origin, &charge->strike);
}

static void DrawArc(const orb_arc_t *arc, const vec3_t origin, float life)
{
	vec3_t from, to;
	float start = arc->angle + arc->spin * (float)(cl.time - arc->born);
	float angle;
	int j;

	for (j = 0; j <= ORB_ARC_JOINTS; j++) {
		angle = start + arc->span * j / ORB_ARC_JOINTS;
		VectorMA(origin, arc->radius * cosf(angle), arc->u, to);
		VectorMA(to, arc->radius * sinf(angle), arc->v, to);
		VectorAdd(to, arc->jitter[j], to);
		if (j > 0)
			AddParticle(p_lightningbeam, from, 1, ORB_ARC_WIDTH, life, (byte *)orb_bolt_colour, to);
		VectorCopy(to, from);
	}
}

// The charge where the orb is this frame.
static void Draw(const orb_charge_t *charge, vec3_t origin)
{
	vec3_t still = { 0, 0, 0 };
	float life = max(cls.frametime * ORB_FRAME_LIFE, ORB_FRAME_LIFE_MIN);
	int i;

	AddParticle(p_muzzleflash, origin, 1, ORB_GLOW_SIZE, life, (byte *)orb_glow_colour, still);
	AddParticle(p_muzzleflash, origin, 1, charge->core, life, (byte *)orb_core_colour, still);
	AddParticle(p_muzzleflash, origin, 1, charge->core, life, (byte *)orb_core_colour, still);   // twice: solid, not a haze

	for (i = 0; i < ORB_ARCS; i++)
		DrawArc(&charge->arcs[i], origin, life);

	if (charge->striking)
		DrawBolt(&charge->strike, origin, ORB_STRIKE_WIDTH, life);
}

qbool QWL_Orb_Link(const entity_state_t *state, vec3_t origin)
{
	orb_charge_t *charge = ChargeFor(state->number);
	customlight_t light = { lt_custom };
	float radius;

	// KTX starts the hum where the orb was thrown; keep it on the orb.
	S_SetEntityOrigin(state->number, origin);

	if (!charge)
		return false;

	charge->seen = cl.time;
	VectorCopy(origin, charge->origin);
	// A tick far ahead is a clock that went back (a new map): start over.
	if (charge->next_tick > cl.time + ORB_TICK)
		charge->next_tick = cl.time;
	if (cl.time >= charge->next_tick) {
		charge->next_tick = cl.time + ORB_TICK;
		charge->light = lhrandom(ORB_LIGHT_LOW, ORB_LIGHT_HIGH);
		if (qmb_initialized)
			Roll(charge, origin);
	}

	radius = ORB_LIGHT_RADIUS * charge->light * bound(0, r_rocketlight.value, 1);
	if (radius >= 1) {
		memcpy(light.color, orb_light_colour, sizeof(light.color));
		CL_NewDlightEx(state->number, origin, radius, ORB_LIGHT_LIFE, &light, gl_rl_globe.integer ? ORB_GLOBE_ON : ORB_GLOBE_OFF);
	}

	if (!qmb_initialized)
		return false;

	Draw(charge, origin);
	return true;
}

// The orb seen last near pos, lately: its slot, else NULL.
static orb_charge_t *ChargeNear(const vec3_t pos)
{
	vec3_t d;
	int i;

	for (i = 0; i < ORB_SLOTS; i++) {
		orb_charge_t *charge = &orb_charges[i];

		if (charge->number == 0 || fabs(cl.time - charge->seen) > ORB_BURST_RECENT)
			continue;
		VectorSubtract(pos, charge->origin, d);
		if (VectorLength(d) <= ORB_BURST_NEAR)
			return charge;
	}

	return NULL;
}

static void BurstFlash(vec3_t pos)
{
	dlight_t *flash = CL_AllocDlight(0);
	vec3_t still = { 0, 0, 0 };

	VectorCopy(pos, flash->origin);
	flash->radius = ORB_BURST_LIGHT;
	flash->die = cl.time + ORB_BURST_LIGHT_LIFE;
	flash->decay = ORB_BURST_LIGHT / ORB_BURST_LIGHT_LIFE;
	flash->type = lt_custom;
	memcpy(flash->color, orb_light_colour, sizeof(flash->color));

	AddParticle(p_muzzleflash, pos, 1, ORB_BURST_FLASH, ORB_BURST_FLASH_LIFE, (byte *)orb_spark_colour, still);
}

qbool QWL_Orb_Burst(vec3_t pos)
{
	orb_charge_t *charge = ChargeNear(pos);
	orb_bolt_t bolt;
	trace_t hit;
	vec3_t dir, angles;
	int i;

	if (!charge || !qmb_initialized)
		return false;
	charge->number = 0;   // gone: its slot free for the next orb

	BurstFlash(pos);

	for (i = 0; i < ORB_BURST_RINGS; i++) {
		angles[0] = lhrandom(0, 360);
		angles[1] = lhrandom(0, 360);
		angles[2] = lhrandom(0, 360);
		AddParticle(p_2dshockwave, pos, 1, ORB_BURST_RING_REACH / ORB_BURST_RING_LIFE, ORB_BURST_RING_LIFE,
			(byte *)orb_ring_colour, angles);
	}

	for (i = 0; i < ORB_BURST_BOLTS; i++) {
		RandomDir(dir);
		if (RollBolt(pos, dir, lhrandom(ORB_BURST_REACH_MIN, ORB_BURST_REACH_MAX), &bolt, &hit))
			DrawBolt(&bolt, pos, ORB_BURST_BOLT_WIDTH, ORB_BURST_BOLT_LIFE);
	}

	VectorClear(dir);
	AddParticle(p_spark, pos, ORB_BURST_SPARKS, ORB_BURST_SPARK_SPEED, ORB_BURST_SPARK_LIFE, (byte *)orb_spark_colour, dir);

	S_StartSound(-1, 0, S_PrecacheSound(ORB_BURST_SOUND), pos, 1, 1);
	return true;
}

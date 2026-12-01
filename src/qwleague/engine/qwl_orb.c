/*
Orb mode's orb in the game (qwl_orb.h): its charge drawn each frame, its light,
hum and warp kept on it, its burst, a player teleporting out to it (where they
left, where they land), and the orb's state as KTX tells it, for the HUD: the
local player's own, or in a demo or QTV each player's.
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
#include "qwl_warp.h"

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

// A teleport to the orb: KTX's teleport_player sends a fog where the player stood, then one just ahead of where
// they land (beside the orb), in one packet. A fog by an orb seen lately, just after another, is the landing; the
// one before it, the leaving.
#define ORB_TELE_NEAR        96.0f    // a landing's fog is this near the orb (32 ahead of a spot under it)
#define ORB_TELE_SAME        0.001    // seconds: fogs this close in cl.time came in one packet

// The leaving, made to be noticed from across a room and for a second after (that an orb was used is what the other
// player plays on): a flash that lights the room, a pop, bolts drawn in from well round the player to where they
// stood, sparks after them, their shape left standing in light and dying away, embers rising off it.
#define ORB_VANISH_HALF      14.0f    // the box round their origin: half its width, its foot and head
#define ORB_VANISH_FOOT      -22.0f   // (a player's is 16, -24 and 32: these a little in)
#define ORB_VANISH_HEAD      28.0f
#define ORB_VANISH_LIGHT     320.0f   // the flash's radius, gone in ORB_VANISH_LIGHT_LIFE
#define ORB_VANISH_LIGHT_LIFE 0.55f
#define ORB_VANISH_FLASH     30.0f    // the pop where they stood (a billboard's half-width), shrinking away
#define ORB_VANISH_FLASH_LIFE 0.3f
#define ORB_VANISH_BOLTS     14
#define ORB_VANISH_BOLT_REACH 2.6f    // a bolt starts this many times as far out as the player's box reaches (DrawnInBolts)
#define ORB_VANISH_BOLT_WIDTH 2.5f
#define ORB_VANISH_BOLT_LIFE 0.45f
#define ORB_VANISH_SPARKS    30
#define ORB_VANISH_SPARK_PULL 3.0f    // a spark's speed: its distance to the middle this many times a second
#define ORB_VANISH_SPARK_LIFE 0.55f
#define ORB_GHOST_GLOWS      7        // their shape left in light (Ghost): glows stood foot to head...
#define ORB_GHOST_SIZE       17.0f    // ...each this big (a billboard's half-width), shrinking away...
#define ORB_GHOST_LIFE_MIN   0.7f     // ...the ends first, the middle last (seconds)
#define ORB_GHOST_LIFE_MAX   1.4f
#define ORB_EMBERS           18       // sparks rising off where they stood...
#define ORB_EMBER_RISE_MIN   50.0f    // ...this fast (the engine pulls them back down a little)...
#define ORB_EMBER_RISE_MAX   150.0f
#define ORB_EMBER_DRIFT      24.0f    // ...drifting this much sideways...
#define ORB_EMBER_LIFE       1.2f

// The landing, for the others to see (never the one who landed): they're beamed in. A thin pillar of lightning
// struck down onto the spot, light run up through their body from the feet, a ring run out over the floor under them,
// the picture bulged out once. Tall and thin: seen from far, without filling the screen.
#define ORB_LEFT_NEAR        48.0f    // who it was: the player this near the leaving's fog a packet ago (it's at their origin)
#define ORB_ARRIVE_LIGHT     220.0f   // its light's radius, gone in ORB_ARRIVE_LIGHT_LIFE
#define ORB_ARRIVE_LIGHT_LIFE 0.4f
#define ORB_BEAM_UP          230.0f   // the pillar: from this far over them (the ceiling, if it's nearer)...
#define ORB_BEAM_DOWN        64.0f    // ...to the floor under them, looked for this far down
#define ORB_BEAM_STRANDS     3        // ...strands of lightning side by side...
#define ORB_BEAM_SPREAD      4.0f     // ...each this far off its middle at most, at either end...
#define ORB_BEAM_KINK        0.3f     // ...kinked this much of what a bolt of its length would be (near straight)...
#define ORB_BEAM_WIDTH       4.5f
#define ORB_BEAM_LIFE        0.42f    // ...thinning away over this
#define ORB_RISE_GLOWS       5        // the light run up through them: glows set off from the floor...
#define ORB_RISE_SIZE        15.0f    // ...each this big (a billboard's half-width), shrinking away...
#define ORB_RISE_REACH       62.0f    // ...the fastest of them this far up by the end (over a player's head)...
#define ORB_RISE_LIFE        0.45f
#define ORB_ARRIVE_RING      52.0f    // the ring over the floor: how wide it grows in its life
#define ORB_ARRIVE_RING_LIFE 0.35f
#define ORB_ARRIVE_RING_LIFT 2.0f     // ...this far over the floor, clear of it
#define ORB_ARRIVE_SPARKS    7        // sparks thrown up off the floor where the pillar lands...
#define ORB_ARRIVE_SPARK_UP  110.0f   // ...this fast at most, and half as fast sideways
#define ORB_ARRIVE_SPARK_LIFE 0.45f

// What KTX tells of an orb ("//qwl orb ...", "//qwl orbof <slot> ..."): five numbers, each seconds in 0..ORB_TELL_MAX.
#define ORB_TELL_NUMBERS     5
#define ORB_TELL_MAX         3600.0

// qwl_orb_mock: an effect played this far ahead of the eye (short of a wall), so it's seen from outside.
#define ORB_MOCK_AHEAD       160.0f
#define ORB_MOCK_WALL        24.0f    // kept this far off a wall in the way
#define ORB_MOCK_EYE         22.0f    // a player's origin is this far under their eye

static const byte orb_core_colour[4]  = { 255, 255, 255, 255 };
static const byte orb_glow_colour[4]  = { 120, 130, 150, 255 };
static const byte orb_bolt_colour[4]  = { 230, 238, 255, 255 };   // arcs and bolts
static const byte orb_spark_colour[4] = { 235, 242, 255, 255 };   // sparks and the burst's pop
static const byte orb_ring_colour[4]  = { 170, 195, 255, 255 };
static const byte orb_ghost_colour[4] = { 150, 185, 255, 255 };   // a player's shape left where they teleported out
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

// An orb as KTX last told it, for the HUD. Plain data.
typedef struct orb_told_s {
	qbool  on;                      // orb mode's on: told a state, not "off"
	int    servercount;             // ...on this map (cl.servercount: small, so two servers can share one)...
	char   server[MAX_OSPATH];      // ...of this server (QWL_Host_GameServer)
	int    out;                     // QWL_ORB_NONE / _FLYING / _STUCK
	double ready_at, burst_at;      // cl.time
	float  cooldown, life;          // seconds
} orb_told_t;

static orb_told_t orb_told;                // the local player's ("//qwl orb")
static orb_told_t orb_seen[MAX_CLIENTS];   // each player's, by slot, in a demo or QTV ("//qwl orbof")

static vec3_t orb_fog_at;           // the last teleport fog that wasn't a landing by an orb...
static double orb_fog_time = -1;    // ...and its cl.time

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

// A bolt's kinks, for one length long.
static void RollKinks(orb_bolt_t *bolt, float length)
{
	float kink = length / ORB_BOLT_JOINTS * ORB_BOLT_KINK;
	int j;

	for (j = 0; j < ORB_BOLT_JOINTS - 1; j++)
		RandomOffset(bolt->kink[j], kink);
}

// A bolt from start to the first surface along dir, or to reach: its end and kinks. False when start is in a wall.
static qbool RollBolt(vec3_t start, const vec3_t dir, float reach, orb_bolt_t *bolt, trace_t *hit)
{
	vec3_t end;

	VectorMA(start, reach, dir, end);
	*hit = PM_TraceLine(start, end);
	if (hit->startsolid)
		return false;

	VectorCopy(hit->endpos, bolt->end);
	RollKinks(bolt, reach * hit->fraction);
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
	float life = max((float)cls.frametime * ORB_FRAME_LIFE, ORB_FRAME_LIFE_MIN);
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
	QWL_Warp_Hold(state->number, origin);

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

// An orb seen within reach of pos, lately: its slot, else NULL.
static orb_charge_t *ChargeNear(const vec3_t pos, float reach)
{
	vec3_t d;
	int i;

	for (i = 0; i < ORB_SLOTS; i++) {
		orb_charge_t *charge = &orb_charges[i];

		if (charge->number == 0 || fabs(cl.time - charge->seen) > ORB_BURST_RECENT)
			continue;
		VectorSubtract(pos, charge->origin, d);
		if (VectorLength(d) <= reach)
			return charge;
	}

	return NULL;
}

// A flash of the orb's light at pos, radius wide, gone in life seconds: the room lit by it.
static void Flash(const vec3_t pos, float radius, float life)
{
	dlight_t *flash = CL_AllocDlight(0);

	VectorCopy(pos, flash->origin);
	flash->radius = radius;
	flash->die = (float)(cl.time + life);   // (the engine's dlight keeps its time a float)
	flash->decay = radius / life;
	flash->type = lt_custom;
	memcpy(flash->color, orb_light_colour, sizeof(flash->color));
}

// Shockwaves run out from pos, any tilt, each to reach in life seconds. QMB only.
static void Rings(vec3_t pos, int count, float reach, float life)
{
	vec3_t angles;
	int i;

	for (i = 0; i < count; i++) {
		angles[0] = lhrandom(0, 360);
		angles[1] = lhrandom(0, 360);
		angles[2] = lhrandom(0, 360);
		AddParticle(p_2dshockwave, pos, 1, reach / life, life, (byte *)orb_ring_colour, angles);
	}
}

// What a set of bolts thrown out from a point is: how many, how far each reaches (to a surface or one of these), how
// wide, how long it lasts.
typedef struct orb_throw_s {
	int   count;
	float reach_min, reach_max;
	float width;
	float life;
} orb_throw_t;

// Bolts thrown out from pos, any way, each to the first surface or its reach. QMB only.
static void ThrowBolts(vec3_t pos, const orb_throw_t *thrown)
{
	orb_bolt_t bolt;
	trace_t hit;
	vec3_t dir;
	int i;

	for (i = 0; i < thrown->count; i++) {
		RandomDir(dir);
		if (RollBolt(pos, dir, lhrandom(thrown->reach_min, thrown->reach_max), &bolt, &hit))
			DrawBolt(&bolt, pos, thrown->width, thrown->life);
	}
}

// An orb's burst at pos: its flash, a ring bending the picture, shockwaves, bolts to the walls round it, sparks and
// its sound. QMB only.
static void Burst(vec3_t pos)
{
	static const orb_throw_t bolts = {
		ORB_BURST_BOLTS, ORB_BURST_REACH_MIN, ORB_BURST_REACH_MAX, ORB_BURST_BOLT_WIDTH, ORB_BURST_BOLT_LIFE
	};
	vec3_t still = { 0, 0, 0 };

	Flash(pos, ORB_BURST_LIGHT, ORB_BURST_LIGHT_LIFE);
	AddParticle(p_muzzleflash, pos, 1, ORB_BURST_FLASH, ORB_BURST_FLASH_LIFE, (byte *)orb_spark_colour, still);
	QWL_Warp_Ripple(pos);
	Rings(pos, ORB_BURST_RINGS, ORB_BURST_RING_REACH, ORB_BURST_RING_LIFE);
	ThrowBolts(pos, &bolts);
	AddParticle(p_spark, pos, ORB_BURST_SPARKS, ORB_BURST_SPARK_SPEED, ORB_BURST_SPARK_LIFE, (byte *)orb_spark_colour, still);

	S_StartSound(-1, 0, S_PrecacheSound(ORB_BURST_SOUND), pos, 1, 1);
}

qbool QWL_Orb_Burst(vec3_t pos)
{
	orb_charge_t *charge = ChargeNear(pos, ORB_BURST_NEAR);

	if (!charge || !qmb_initialized)
		return false;
	charge->number = 0;   // gone: its slot free for the next orb

	Burst(pos);
	return true;
}

// A random point in a player's box round their origin pos.
static void RandomInPlayer(const vec3_t pos, vec3_t point)
{
	point[0] = pos[0] + lhrandom(-ORB_VANISH_HALF, ORB_VANISH_HALF);
	point[1] = pos[1] + lhrandom(-ORB_VANISH_HALF, ORB_VANISH_HALF);
	point[2] = pos[2] + lhrandom(ORB_VANISH_FOOT, ORB_VANISH_HEAD);
}

// A player's shape left in light at pos: glows stood from foot to head, each shrinking away, the ends first, the
// middle last. QMB only.
static void Ghost(const vec3_t pos)
{
	vec3_t at, still = { 0, 0, 0 };
	int i;

	for (i = 0; i < ORB_GHOST_GLOWS; i++) {
		float up = (float)i / (ORB_GHOST_GLOWS - 1);         // 0 the foot, 1 the head
		float mid = 1 - (float)fabs(2 * up - 1);             // 0 at either end, 1 in the middle
		float life = ORB_GHOST_LIFE_MIN + (ORB_GHOST_LIFE_MAX - ORB_GHOST_LIFE_MIN) * mid;

		VectorCopy(pos, at);
		at[2] += ORB_VANISH_FOOT + (ORB_VANISH_HEAD - ORB_VANISH_FOOT) * up;
		AddParticle(p_muzzleflash, at, 1, ORB_GHOST_SIZE, life, (byte *)orb_ghost_colour, still);
	}
}

// Bolts drawn in to where a player stood (pos) from points round their body, ORB_VANISH_BOLT_REACH times as far out
// as their box. QMB only.
static void DrawnInBolts(const vec3_t pos)
{
	vec3_t start, out;
	orb_bolt_t bolt;
	int i;

	VectorCopy(pos, bolt.end);
	for (i = 0; i < ORB_VANISH_BOLTS; i++) {
		RandomInPlayer(pos, start);
		VectorSubtract(start, pos, out);
		VectorMA(pos, ORB_VANISH_BOLT_REACH, out, start);
		RollKinks(&bolt, VectorLength(out) * ORB_VANISH_BOLT_REACH);
		DrawBolt(&bolt, start, ORB_VANISH_BOLT_WIDTH, ORB_VANISH_BOLT_LIFE);
	}
}

// Where a player teleported out to their orb: the room lit, the picture twisted shut there and left shaking, a pop,
// bolts drawn in from well round them to where they stood, sparks after them, their shape left standing in light and
// embers rising off it.
static void Vanish(vec3_t pos)
{
	vec3_t start, vel, still = { 0, 0, 0 };
	int i;

	QWL_Warp_Pinch(pos);
	Flash(pos, ORB_VANISH_LIGHT, ORB_VANISH_LIGHT_LIFE);
	if (!qmb_initialized)
		return;

	AddParticle(p_muzzleflash, pos, 1, ORB_VANISH_FLASH, ORB_VANISH_FLASH_LIFE, (byte *)orb_spark_colour, still);
	DrawnInBolts(pos);
	Ghost(pos);

	for (i = 0; i < ORB_VANISH_SPARKS; i++) {   // drawn in after them
		RandomInPlayer(pos, start);
		VectorSubtract(pos, start, vel);
		VectorScale(vel, ORB_VANISH_SPARK_PULL, vel);
		AddParticle(p_smallspark, start, 1, 1, ORB_VANISH_SPARK_LIFE, (byte *)orb_spark_colour, vel);
	}
	for (i = 0; i < ORB_EMBERS; i++) {          // rising off where they stood
		RandomInPlayer(pos, start);
		vel[0] = lhrandom(-ORB_EMBER_DRIFT, ORB_EMBER_DRIFT);
		vel[1] = lhrandom(-ORB_EMBER_DRIFT, ORB_EMBER_DRIFT);
		vel[2] = lhrandom(ORB_EMBER_RISE_MIN, ORB_EMBER_RISE_MAX);
		AddParticle(p_smallspark, start, 1, 1, ORB_EMBER_LIFE, (byte *)orb_spark_colour, vel);
	}
}

// The pillar of lightning struck down onto pos: from over it (the ceiling, or ORB_BEAM_UP) to the floor under it,
// a few strands side by side. foot: where it lands. QMB only.
static void Pillar(vec3_t pos, vec3_t foot)
{
	vec3_t top, start, end;
	orb_bolt_t bolt;
	trace_t hit;
	int i;

	VectorCopy(pos, end);
	end[2] += ORB_BEAM_UP;
	hit = PM_TraceLine(pos, end);
	VectorCopy(hit.startsolid ? end : hit.endpos, top);
	VectorCopy(pos, end);
	end[2] -= ORB_BEAM_DOWN;
	hit = PM_TraceLine(pos, end);
	VectorCopy(hit.startsolid ? pos : hit.endpos, foot);

	for (i = 0; i < ORB_BEAM_STRANDS; i++) {
		VectorCopy(top, start);
		start[0] += lhrandom(-ORB_BEAM_SPREAD, ORB_BEAM_SPREAD);
		start[1] += lhrandom(-ORB_BEAM_SPREAD, ORB_BEAM_SPREAD);
		VectorCopy(foot, bolt.end);
		bolt.end[0] += lhrandom(-ORB_BEAM_SPREAD, ORB_BEAM_SPREAD);
		bolt.end[1] += lhrandom(-ORB_BEAM_SPREAD, ORB_BEAM_SPREAD);
		RollKinks(&bolt, (top[2] - foot[2]) * ORB_BEAM_KINK);
		DrawBolt(&bolt, start, ORB_BEAM_WIDTH, ORB_BEAM_LIFE);
	}
}

// Where a player landed by their orb (pos: their origin), for another to see: beamed in. The picture bulged out
// once and a soft light; then the pillar struck down onto them, light run up through their body from the floor, a
// ring run out flat over the floor and sparks thrown up off it. False without QMB: the bulge and the light alone.
static qbool Arrive(vec3_t pos)
{
	vec3_t foot, at, vel, flat = { 0, 0, 0 };
	int i;

	QWL_Warp_Arrive(pos);
	Flash(pos, ORB_ARRIVE_LIGHT, ORB_ARRIVE_LIGHT_LIFE);
	if (!qmb_initialized)
		return false;

	Pillar(pos, foot);
	VectorClear(vel);
	for (i = 0; i < ORB_RISE_GLOWS; i++) {   // each faster than the last: spread up their body as they go
		vel[2] = ORB_RISE_REACH / ORB_RISE_LIFE * (i + 1) / ORB_RISE_GLOWS;
		AddParticle(p_muzzleflash, foot, 1, ORB_RISE_SIZE, ORB_RISE_LIFE, (byte *)orb_ghost_colour, vel);
	}
	VectorCopy(foot, at);
	at[2] += ORB_ARRIVE_RING_LIFT;
	AddParticle(p_2dshockwave, at, 1, ORB_ARRIVE_RING / ORB_ARRIVE_RING_LIFE, ORB_ARRIVE_RING_LIFE, (byte *)orb_ring_colour, flat);
	for (i = 0; i < ORB_ARRIVE_SPARKS; i++) {
		vel[0] = lhrandom(-ORB_ARRIVE_SPARK_UP, ORB_ARRIVE_SPARK_UP) / 2;
		vel[1] = lhrandom(-ORB_ARRIVE_SPARK_UP, ORB_ARRIVE_SPARK_UP) / 2;
		vel[2] = lhrandom(ORB_ARRIVE_SPARK_UP / 2, ORB_ARRIVE_SPARK_UP);
		AddParticle(p_smallspark, at, 1, 1, ORB_ARRIVE_SPARK_LIFE, (byte *)orb_spark_colour, vel);
	}
	return true;
}

// Who teleported out from pos: the player (no spectator) who stood nearest it in the packet before this one, within
// ORB_LEFT_NEAR; -1 none (they weren't in sight). The leaving's fog is at their very origin, so the nearest is them,
// whoever else stands by; and the packet before is whole on any server and in a demo, whose players are read after
// its fogs.
static int WhoLeft(const vec3_t pos)
{
	const frame_t *frame = &cl.frames[cl.oldparsecount & UPDATE_MASK];
	float best = ORB_LEFT_NEAR;
	int i, who = -1;
	vec3_t d;

	for (i = 0; i < MAX_CLIENTS; i++) {
		const player_state_t *state = &frame->playerstate[i];
		float away;

		if (state->messagenum != cl.oldparsecount || cl.players[i].spectator || !cl.players[i].name[0])
			continue;
		VectorSubtract(state->origin, pos, d);
		away = VectorLength(d);
		if (away <= best) {
			best = away;
			who = i;
		}
	}
	return who;
}

// Where player `who` stands as this packet has them, in origin. False when it hasn't said: who is -1, they're out of
// sight, or it's a demo's packet (its players are read after its fogs).
static qbool StandsAt(int who, vec3_t origin)
{
	const player_state_t *state;

	if (who < 0)
		return false;
	state = &cl.frames[cl.parsecount & UPDATE_MASK].playerstate[who];
	if (state->messagenum != cl.parsecount)
		return false;
	VectorCopy(state->origin, origin);
	return true;
}

qbool QWL_Orb_Teleport(vec3_t pos)
{
	const orb_charge_t *orb = ChargeNear(pos, ORB_TELE_NEAR);
	vec3_t at;
	int who;

	if (!orb || fabs(cl.time - orb_fog_time) >= ORB_TELE_SAME) {
		VectorCopy(pos, orb_fog_at);
		orb_fog_time = cl.time;
		return false;
	}

	orb_fog_time = -1;
	who = WhoLeft(orb_fog_at);
	Vanish(orb_fog_at);
	if (who == cl.viewplayernum)
		return true;   // the eye's own player landed: none of it for them, the fog neither (it's for the others to see)
	if (!StandsAt(who, at))
		VectorCopy(orb->origin, at);   // (not told where they stand: where their orb was, which is where they land)
	return Arrive(at);
}

// "qwl_orb_mock teleport|arrive|burst": the effect, as if seen from outside, ORB_MOCK_AHEAD in front of the eye (a
// teleport's two ends where a player's origin would be). For looking at the effects without a second player: nothing
// is sent, and no sound plays for the teleport's (the server's).
static void Mock_f(void)
{
	const char *what = Cmd_Argc() > 1 ? Cmd_Argv(1) : "";
	vec3_t from, to, dir;
	trace_t hit;

	if (cls.state != ca_active) {
		Com_Printf("qwl_orb_mock: in a game only\n");
		return;
	}

	VectorCopy(r_refdef.vieworg, from);
	VectorCopy(vpn, dir);
	VectorMA(from, ORB_MOCK_AHEAD, dir, to);
	hit = PM_TraceLine(from, to);
	VectorMA(from, max(0, ORB_MOCK_AHEAD * hit.fraction - ORB_MOCK_WALL), dir, to);

	if (!strcmp(what, "teleport")) {
		to[2] -= ORB_MOCK_EYE;
		Vanish(to);
	}
	else if (!strcmp(what, "arrive")) {
		to[2] -= ORB_MOCK_EYE;
		Arrive(to);
	}
	else if (!strcmp(what, "burst") && qmb_initialized) {
		Burst(to);
	}
	else {
		Com_Printf("usage: qwl_orb_mock teleport|arrive|burst (QMB particles on for the burst)\n");
	}
}

void QWL_Orb_Init(void)
{
	Cmd_AddCommand("qwl_orb_mock", Mock_f);
}

// One number of a told line, from *s on: true and *v when it's a finite one in 0..ORB_TELL_MAX, *s moved past it.
static qbool TellNumber(const char **s, float *v)
{
	char *end;
	double d = strtod(*s, &end);

	if (end == *s || !isfinite(d) || d < 0 || d > ORB_TELL_MAX)
		return false;
	*v = (float)d;
	*s = end;
	return true;
}

// A told state ("<ready in> <cooldown> <out> <left> <life>", or "off") into t, as of now on this server and map;
// a line not understood leaves it off.
static void Told_Read(orb_told_t *t, const char *args)
{
	float n[ORB_TELL_NUMBERS];   // ready in, cooldown, out, left, life
	int i;

	t->on = false;
	t->servercount = cl.servercount;
	QWL_Host_GameServer(t->server, sizeof(t->server));   // (the game's, also through a proxy)
	for (i = 0; i < ORB_TELL_NUMBERS; i++) {
		if (!TellNumber(&args, &n[i]))
			return;   // "off", or a line not understood: no HUD
	}
	if (n[2] != QWL_ORB_NONE && n[2] != QWL_ORB_FLYING && n[2] != QWL_ORB_STUCK)
		return;

	t->on = true;
	t->ready_at = cl.time + n[0];
	t->cooldown = n[1];
	t->out = (int)n[2];
	t->burst_at = cl.time + n[3];
	t->life = n[4];
}

void QWL_Orb_Tell(const char *args)
{
	Told_Read(&orb_told, args);
}

void QWL_Orb_TellOf(const char *args)
{
	char *end;
	long slot = strtol(args, &end, 10);

	if (end == args || slot < 0 || slot >= MAX_CLIENTS)
		return;   // (no slot, or not a player's: nothing kept)
	Told_Read(&orb_seen[slot], end);
}

qbool QWL_Orb_Hud(qwl_orb_hud_t *hud)
{
	char server[MAX_OSPATH];
	const orb_told_t *t = &orb_told;
	int track = Cam_TrackNum();

	memset(hud, 0, sizeof(*hud));
	if (cls.mvdplayback) {   // a demo or QTV: the tracked player's (none while flying free)
		if (track < 0 || track >= MAX_CLIENTS)
			return false;
		t = &orb_seen[track];
	}
	QWL_Host_GameServer(server, sizeof(server));
	if (!t->on || t->servercount != cl.servercount || strcmp(t->server, server)
			|| cls.state != ca_active || cl.intermission)
		return false;   // (told on another server, or another map: not this one's)

	hud->ready_in = (float)max(0, t->ready_at - cl.time);
	hud->cooldown = t->cooldown;
	hud->out = t->out;
	hud->left = t->out == QWL_ORB_STUCK ? (float)max(0, t->burst_at - cl.time) : 0;
	hud->life = t->life;
	return true;
}

/*
QWLeague UI framework: a standing character's idle, as a pose for UI_Model —
breathing, a slow weight shift and, now and then, a look round; and its eyes
on the pointer while you move it (UI_CharacterLookAt), back to its own
glances a few seconds after you stop. For a rig with the standard bones
(hips, spine, chest, neck, head, shoulder.L/R, upperarm.L/R ...; the
characters' rigs made by tools/blender). See qwl_ui.c.

The idle is worked out from the clock alone, no state (the gaze is the
caller's, a qwl_gaze_t): each ten seconds is a slot that may hold one look
(its side, size, start and hold picked by the slot's number and the seed), so
it never runs like a loop and two characters with different seeds look round
at different times.
*/

#include "quakedef.h"
#include "qwl_ui.h"
#include "qwl_host.h"

#define IDLE_BREATH   4.6     // seconds a breath takes, in and out and the pause
#define IDLE_SWAY     9.2     // ...the weight going over and back
#define IDLE_SLOT     10.0    // ...each chance of a look
#define LOOK_FOR      3.5     // ...the pointer held after it last moved
#define LOOK_YAW      32.0f   // the most it turns to the pointer, degrees, across
#define LOOK_UP       14.0f   // ...up, and down
#define LOOK_DOWN     10.0f
#define IDLE_BONES    8       // the bones an idle turns
#define IDLE_POSES    4       // poses whose bones stay good at once (a rotating set: a screen of characters)

// 0..1 for a slot's dice: a hash of the slot, the seed and which one.
static float Dice(int slot, unsigned seed, int which)
{
	unsigned h = (unsigned)slot * 2654435761u ^ seed * 40503u ^ (unsigned)which * 2246822519u;
	h ^= h >> 15; h *= 2246822519u; h ^= h >> 13; h *= 3266489917u; h ^= h >> 16;
	return (h & 0xffffff) / (float)0xffffff;
}

static float Smooth(float x)
{
	x = x < 0 ? 0 : x > 1 ? 1 : x;
	return x * x * (3 - 2 * x);
}

// One breath, 0..1: in over 40 % of it, out over 45 %, then still.
static float Breath(double t)
{
	float p = (float)fmod(t / IDLE_BREATH, 1.0);
	if (p < 0.40f) return Smooth(p / 0.40f);
	if (p < 0.85f) return 1 - Smooth((p - 0.40f) / 0.45f);
	return 0;
}

// The look in the slot t falls in: *yaw / *pitch the head's turn now (degrees).
static void Look(double t, unsigned seed, float *yaw, float *pitch)
{
	int slot = (int)floor(t / IDLE_SLOT);
	float in = (float)(t - slot * IDLE_SLOT), start, hold, k;

	*yaw = *pitch = 0;
	if (Dice(slot, seed, 0) < 0.3f) return;                      // some slots, nothing
	start = 1 + 2.5f * Dice(slot, seed, 1);                      // ...a look starts within the slot
	hold = 1.4f + 1.4f * Dice(slot, seed, 2);
	if (in < start || in > start + 1.0f + hold + 1.3f) return;
	k = in < start + 1.0f ? Smooth((in - start) / 1.0f)          // turns to it
	  : in < start + 1.0f + hold ? 1                             // holds it
	  : 1 - Smooth((in - start - 1.0f - hold) / 1.3f);           // turns back, slower
	*yaw = k * (Dice(slot, seed, 3) < 0.5f ? -1 : 1) * (7 + 8 * Dice(slot, seed, 4));
	*pitch = k * (-2 + 5 * Dice(slot, seed, 5));
}

void UI_CharacterLookAt(qwl_gaze_t *look, float head_x, float head_y, float depth, float dt)
{
	float mx = qwl_ui.mx, my = qwl_ui.my, ty = 0, tp = 0, tw = 0;
	if (mx >= 0 && !qwl_autoshot.integer) {   // screenshots: the pointer's wherever the desk left it
		if (fabs(mx - look->mx) + fabs(my - look->my) > 0.5f) look->moved = curtime;
		look->mx = mx; look->my = my;
		if (curtime - look->moved < LOOK_FOR) {
			tw = 1;
			ty = bound(-LOOK_YAW, (float)(atan2(mx - head_x, depth) * 180 / M_PI), LOOK_YAW);
			tp = bound(-LOOK_DOWN, (float)(atan2(head_y - my, depth) * 180 / M_PI), LOOK_UP);
		}
	}
	// the eyes lead, the turn follows: quick to the pointer, slow back to itself
	look->yaw = UI_Ease(look->yaw, ty, dt, tw > 0 ? 6.0f : 2.0f);
	look->pitch = UI_Ease(look->pitch, tp, dt, tw > 0 ? 6.0f : 2.0f);
	look->weight = UI_Ease(look->weight, tw, dt, tw > 0 ? 5.0f : 1.2f);
}

// The pose's bones live here (the pose points at them): a rotating set, so a
// pose stays good while the next IDLE_POSES - 1 are made.
static qwl_bone_pose_t idle_bones[IDLE_POSES][IDLE_BONES];
static int idle_slot;

void UI_CharacterIdle(double t, unsigned seed, float arms, const qwl_gaze_t *look, qwl_model_pose_t *pose)
{
	qwl_bone_pose_t *b = idle_bones[idle_slot = (idle_slot + 1) % IDLE_POSES];
	float k = Breath(t + 1.3 * (seed & 7)), sway = (float)sin(2 * M_PI * (t / IDLE_SWAY + 0.17 * (seed & 3))), yaw, pitch;
	int n = 0;

	Look(t, seed, &yaw, &pitch);
	if (look) {   // following the pointer: its own glance fades out under it
		yaw += (look->yaw - yaw) * look->weight;
		pitch += (-look->pitch - pitch) * look->weight;   // up is a nod back
	}
	// the turn is the head's: the helmet turns in the collar, the chest stays
	// square (turning it would swing the arms, and the hands are planted)
#define BONE(name, x, y, z) if (n < IDLE_BONES) (b[n].bone = (name), b[n].rot[0] = (x), b[n].rot[1] = (y), b[n].rot[2] = (z), n++)
	BONE("spine", -0.8f * k, 0.35f * sway, 0);                   // the weight shifts above the hips: the feet stay planted
	BONE("chest", -1.8f * k, -0.3f * sway, 0);
	BONE("neck",  1.2f * k + 0.15f * pitch, 0, 0.1f * yaw);
	BONE("head",  0.8f * k + 0.85f * pitch, 0.5f * sway, 0.9f * yaw);
	BONE("shoulder.L", 0, -2.2f * k, 0);                         // the shoulders rise
	BONE("shoulder.R", 0, 2.2f * k, 0);
	BONE("upperarm.L", 0, arms + 1.4f * k, 0);                   // ...the arms down from the A-pose, and hanging
	BONE("upperarm.R", 0, -arms - 1.4f * k, 0);                  // on as the shoulders rise
#undef BONE
	memset(pose, 0, sizeof(*pose));   // (an .mdl's dress and the rest: none)
	pose->bones = b;
	pose->bone_count = n;
}

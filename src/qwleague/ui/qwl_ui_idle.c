/*
QWLeague UI framework: a standing character's idle, as a pose for UI_Model —
breathing, a slow weight shift and, now and then, a look round. For a rig with
the standard bones (hips, spine, chest, neck, head, shoulder.L/R,
upperarm.L/R ...; the soldier's, D:\qwl-models\blend\soldier\rig_breathe.py).
See qwl_ui.c.

It's worked out from the clock alone, no state: each ten seconds is a slot
that may hold one look (its side, size, start and hold picked by the slot's
number and the seed), so it never runs like a loop and two characters with
different seeds look round at different times.
*/

#include "quakedef.h"
#include "qwl_ui.h"

#define IDLE_BREATH   4.6     // seconds a breath takes, in and out and the pause
#define IDLE_SWAY     9.2     // ...the weight going over and back
#define IDLE_SLOT     10.0    // ...each chance of a look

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

void UI_CharacterIdle(double t, unsigned seed, qwl_model_pose_t *pose)
{
	static qwl_bone_pose_t b[8];
	float k = Breath(t + 1.3 * (seed & 7)), sway = (float)sin(2 * M_PI * (t / IDLE_SWAY + 0.17 * (seed & 3))), yaw, pitch;
	int n = 0;

	Look(t, seed, &yaw, &pitch);
	// the turn shared up the body: most of it the head's, the chest a touch
#define BONE(name, x, y, z) (b[n].bone = (name), b[n].rot[0] = (x), b[n].rot[1] = (y), b[n].rot[2] = (z), n++)
	BONE("spine", -0.8f * k, 0.35f * sway, 0);                   // the weight shifts above the hips: the feet stay planted
	BONE("chest", -1.8f * k, -0.3f * sway, 0.15f * yaw);
	BONE("neck",  1.2f * k + 0.3f * pitch, 0, 0.30f * yaw);
	BONE("head",  0.8f * k + 0.7f * pitch, 0.5f * sway, 0.55f * yaw);
	BONE("shoulder.L", 0, -2.2f * k, 0);                         // the shoulders rise
	BONE("shoulder.R", 0, 2.2f * k, 0);
	BONE("upperarm.L", 0, 1.4f * k, 0);                          // ...the arms hang on: the hands stay where they
	BONE("upperarm.R", 0, -1.4f * k, 0);                         // are (Meshy's mesh joins them to the belt)
#undef BONE
	pose->frame = 0;
	pose->bones = b;
	pose->bone_count = n;
}

/*
QWLeague screen — SETTINGS, DEV: the VFX Lab.

Effects rendered offline (tools/qwl_vfx.py: Unity or Blender builds and
renders them from code, the sprite sheet is baked as gfx/qwl/vfx-<name>, its
alpha as rendered: smoke covers, light at least as opaque as it is bright)
played on a stage to judge them in the client itself: over the dark, or over a
rank badge and a card as they'd sit on a page; slowed down, looped, or stepped
frame by frame. Every sheet the asset bake lists as vfx-* shows up here.
*/

#include "qwl_menu.h"
#include "qwl_anims.h"

#define VL_MAX       16    // the effects listed at most
#define VL_GAP       1.2   // seconds of dark between loops
#define VL_SHOT_T    0.8f  // the moment screenshots catch (qwl_autoshot): the burst at its fullest

enum { VL_SPEED_1, VL_SPEED_HALF, VL_SPEED_QUARTER, VL_SPEEDS };
enum { VL_BACK_DARK, VL_BACK_BADGE, VL_BACK_CARD, VL_BACKS };   // what's under the effect
static const char *const vl_speed_labels[VL_SPEEDS] = { "1X", "0.5X", "0.25X" };
static const float vl_speeds[VL_SPEEDS] = { 1.0f, 0.5f, 0.25f };
static const char *const vl_back_labels[VL_BACKS] = { "DARK", "BADGE", "CARD" };

enum {
	HIT_VL_FX0 = QWL_HITS_VFXLAB, HIT_VL_FX_LAST = HIT_VL_FX0 + VL_MAX - 1,   // the effect chips
	HIT_VL_SPEED0, HIT_VL_SPEED_LAST = HIT_VL_SPEED0 + VL_SPEEDS - 1,
	HIT_VL_BACK0, HIT_VL_BACK_LAST = HIT_VL_BACK0 + VL_BACKS - 1,
	HIT_VL_PLAY, HIT_VL_LOOP, HIT_VL_PAUSE, HIT_VL_STAGE
};
typedef char vl_hits_fit[(int)HIT_VL_STAGE < (int)QWL_HITS_FRIENDS ? 1 : -1];   // its ids stay under the next range's

static int   vl_sel = 0;
static int   vl_speed = 0;
static int   vl_back = 0;
static qbool vl_loop = true;
TRANSIENT static qbool  vl_paused = false;
TRANSIENT static double vl_t0 = 0;      // UI_Now() the run started
TRANSIENT static float  vl_held = 0;    // the playhead while paused, seconds into the run
TRANSIENT static qwl_glide_t vl_fx_glide, vl_speed_glide, vl_back_glide;

// The baked effects, in the header's order (names after "vfx-").
static int VfxLab_List(const qwl_anim_def_t **out)
{
	const qwl_anim_def_t *d;
	int n = 0;
	for (d = qwl_anim_defs; d->name; d++) {
		if (strncmp(d->name, "vfx-", 4)) continue;
		if (n == VL_MAX) {   // more than the lab lists
			QWL_TableFull("VFX Lab effects (VL_MAX)", VL_MAX);
			break;
		}
		out[n++] = d;
	}
	return n;
}

// The run from its start (opening the lab, PLAY, another effect).
void VfxLab_Enter(void)
{
	vl_t0 = UI_Now();
	vl_held = 0;
	vl_paused = false;
}

// Seconds into the run, slowed by the speed picked.
static float VfxLab_Time(void)
{
	if (qwl_autoshot.integer) return VL_SHOT_T;
	return vl_paused ? vl_held : (float)(UI_Now() - vl_t0) * vl_speeds[vl_speed];
}

static void VfxLab_Pause(qbool on)
{
	if (on == vl_paused) return;
	if (on) vl_held = VfxLab_Time();
	else vl_t0 = UI_Now() - vl_held / vl_speeds[vl_speed];
	vl_paused = on;
}

// Under the effect: what a page would have there.
static void VfxLab_Backdrop(float cx, float cy, float side)
{
	if (vl_back == VL_BACK_BADGE) {
		float b = side * 0.28f;
		UI_PicTint(Rect(cx - b / 2, cy - b / 2, b, b), "hex-badge", COL_SURFACE_3, 1.0f);
		UI_PicTint(Rect(cx - b / 2, cy - b / 2, b, b), "hex-badge-rim", COL_GOLD, 1.0f);
	}
	else if (vl_back == VL_BACK_CARD) {
		float w = side * 0.42f, h = w * 4 / 3;
		qwl_card_t card = { "Player 1", NULL, NULL, NULL, true };
		UI_ProfileCard(Rect(cx - w / 2, cy - h / 2, w, h), &card);
	}
}

static void VfxLab_Stage(qwl_rect_t stage, const qwl_anim_def_t *d)
{
	float side = min(stage.w, stage.h) - 40, cx = stage.x + stage.w / 2, cy = stage.y + stage.h / 2;
	float run = d->frames / d->fps, t = VfxLab_Time();
	int f;
	if (vl_loop && !vl_paused && t > run + VL_GAP) {   // round again
		vl_t0 = UI_Now();
		t = 0;
	}
	f = (int)(t * d->fps);

	UI_Card(stage, COL_BG);
	UI_Backdrop(HIT_VL_STAGE, stage);
	VfxLab_Backdrop(cx, cy, side);
	if (f >= 0 && f < d->frames) UI_AnimFrame(Rect(cx - side / 2, cy - side / 2, side, side), d->name, f, 1.0f);

	{   // the run, under the stage: the playhead over it, the frame and time
		qwl_rect_t bar = Rect(stage.x + 24, stage.y + stage.h - 26, stage.w - 48, 3);
		float k = Clamp01(t / run);
		qwl_text_t lt = TLabel(9, COL_FG_DIM);
		UI_Fill(bar, COL_RULE_STRONG);
		UI_Fill(Rect(bar.x, bar.y, bar.w * k, bar.h), COL_ACCENT);
		UI_TextBox(Rect(bar.x, bar.y - 22, bar.w, 14), lt, HA_RIGHT, VA_MIDDLE,
		           va("FRAME %d / %d   %.2fS", min(f, d->frames - 1) + 1, d->frames, min(t, run)));
	}
}

void VfxLab_Draw(qwl_rect_t page, float dt)
{
	const qwl_anim_def_t *fx[VL_MAX];
	const char *labels[VL_MAX];
	int i, n = VfxLab_List(fx);
	qwl_rect_t side = RCutLeft(&page, min(380.0f, page.w * 0.28f), 32), stage = page;
	float y = side.y, e = HeaderIn(0, 0, 0.6f), old = PushAlpha(e);

	UI_TextAt(side.x, y + 26, THead(26, COL_WHITE), "VFX LAB");
	y += 44;
	y += UI_Paragraph(side.x, y + 12, TBody(13, COL_FG_DIM), side.w, 19,
	                  "Effects built in Unity (Shuriken on the VFX Essential shader) or Blender from code, rendered by tools/qwl_vfx.py and played back as sprite sheets over the page.") + 22;
	if (!n) {
		UI_Paragraph(side.x, y + 12, TBody(13, COL_FG_2), side.w, 19, "No effects baked yet: run tools/qwl_vfx.py <effect> --bake.");
		PopAlpha(old);
		return;
	}
	vl_sel = (vl_sel >= 0 && vl_sel < n) ? vl_sel : 0;

	for (i = 0; i < n; i++) labels[i] = fx[i]->name + 4;
	UI_TextAt(side.x, y + 9, TLabel(9, COL_FG_2), "EFFECT");
	UI_Chips(side.x, y + 18, 32, 11, labels, n, vl_sel, HIT_VL_FX0, 0, &vl_fx_glide, dt);
	y += 72;
	UI_TextAt(side.x, y + 9, TLabel(9, COL_FG_2), "SPEED");
	UI_Chips(side.x, y + 18, 32, 11, vl_speed_labels, VL_SPEEDS, vl_speed, HIT_VL_SPEED0, 0, &vl_speed_glide, dt);
	y += 72;
	UI_TextAt(side.x, y + 9, TLabel(9, COL_FG_2), "UNDER IT");
	UI_Chips(side.x, y + 18, 32, 11, vl_back_labels, VL_BACKS, vl_back, HIT_VL_BACK0, 0, &vl_back_glide, dt);
	y += 80;

	UI_Button(HIT_VL_PLAY, Rect(side.x, y, side.w, 44), BTN_PRIMARY, "REPLAY", 0);
	y += 54;
	UI_Button(HIT_VL_LOOP, RCol(Rect(side.x, y, side.w, 40), 2, 10, 0), BTN_MUTED, vl_loop ? "LOOP: ON" : "LOOP: OFF", 0);
	UI_Button(HIT_VL_PAUSE, RCol(Rect(side.x, y, side.w, 40), 2, 10, 1), BTN_MUTED, vl_paused ? "PLAY" : "PAUSE", 0);
	y += 56;
	UI_Paragraph(side.x, y + 12, TLabel(9, COL_FG_FAINT), side.w, 18,
	             va("%d FRAMES AT %g FPS. SPACE REPLAYS; PAUSED, LEFT / RIGHT STEP A FRAME.", fx[vl_sel]->frames, fx[vl_sel]->fps));
	PopAlpha(old);

	old = PushAlpha(HeaderIn(1, 0.06f, 0.6f));
	VfxLab_Stage(stage, fx[vl_sel]);
	PopAlpha(old);
}

qbool VfxLab_Click(int id)
{
	if (id >= HIT_VL_FX0 && id <= HIT_VL_FX_LAST) { vl_sel = id - HIT_VL_FX0; VfxLab_Enter(); }
	else if (id >= HIT_VL_SPEED0 && id <= HIT_VL_SPEED_LAST) {
		float t = VfxLab_Time();
		vl_speed = id - HIT_VL_SPEED0;
		if (!vl_paused) vl_t0 = UI_Now() - t / vl_speeds[vl_speed];   // the playhead stays put
	}
	else if (id >= HIT_VL_BACK0 && id <= HIT_VL_BACK_LAST) vl_back = id - HIT_VL_BACK0;
	else if (id == HIT_VL_PLAY || id == HIT_VL_STAGE) VfxLab_Enter();
	else if (id == HIT_VL_LOOP) vl_loop = !vl_loop;
	else if (id == HIT_VL_PAUSE) VfxLab_Pause(!vl_paused);
	else return false;
	Sound_Play(QWL_SND_TICK);
	return true;
}

qbool VfxLab_Key(int key)
{
	const qwl_anim_def_t *fx[VL_MAX];
	int n = VfxLab_List(fx);
	switch (key) {
		case K_SPACE:
		case K_ENTER:
			VfxLab_Enter();
			return true;
		case K_LEFTARROW:
		case K_RIGHTARROW:
			if (!n) return true;
			VfxLab_Pause(true);
			vl_held = max(0.0f, vl_held + (key == K_RIGHTARROW ? 1 : -1) / fx[min(vl_sel, n - 1)]->fps);
			return true;
		default:
			return false;
	}
}

void VfxLab_Persist(qwl_persist_t *p)
{
	PERSIST(p, vl_sel);
	PERSIST(p, vl_speed);
	PERSIST(p, vl_back);
	PERSIST(p, vl_loop);
}

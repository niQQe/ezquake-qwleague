/*
Orb mode's orb on the game's HUD: the "orb" element, placed, aligned, scaled
and moved like any other (scr_newhud 1, the HUD editor; hud_orb_*), and drawn
over the classic status bar too (scr_newhud 0), where it's the one element.

A round badge, still (pictures from gfx/qwl/orb-hud.png and orb-ring.png,
tools/qwl_orb_icon.py): a deep red disc under a bright rim, the orb on it in
white, a core with three short bolts of lightning:
  - ready: the badge lit; as it comes ready it pops once, its ring running out
    from it and fading;
  - thrown, and on its cooldown: the badge greyed and dark;
  - while the thrown orb is stuck: its ring round the badge, whole as it
    sticks, draining as its life runs out.
On a small badge hanging from the round badge's foot, the key bound to "cmd
orb"; with none, UNBOUND, red.
It shows only while the server has orb mode on (KTX has told it so).
In the HUD editor with no orb told, it's drawn ready, to be placed. With the
sheets missing, nothing.

Its state: qwl_orb.c (KTX tells the player's client on every change).
Main thread only.
*/
#include "quakedef.h"
#include "hud.h"
#include "keys.h"
#include "hud_editor.h"   // (after keys.h: its mouse_state_t)
#include "qwl_orb.h"
#include "common_draw.h"   // HUD_BeforeDraw
#include "qwl_host.h"      // QWL_Host_KeyFor

// The pictures (tools/qwl_orb_icon.py), gfx/qwl/<sheet>.png: the orb's badge, ready and dark, side by side; its
// ring's frames, frame i (i + 1) / OH_RING_FRAMES of the way round.
#define OH_SHEET        "orb-hud"
#define OH_COLS         2
#define OH_RING_SHEET   "orb-ring"
#define OH_RING_COLS    8
#define OH_RING_FRAMES  32

#define OH_READY       0       // the badge lit...
#define OH_DARK        1       // ...and dark

#define OH_SIZE        24.0f   // the round badge's frame's side in the HUD's units at hud_orb_scale 1
#define OH_SCALE_MIN   0.1f    // hud_orb_scale's range: smaller is nothing...
#define OH_SCALE_MAX   8.0f    // ...larger, past the screen

// Where it starts (its hud_orb_* defaults; the player moves it from there): at the screen's right edge just above
// the classic status bar's weapons, which the heads-up bar (cl_sbar 0) stacks up that edge, the shotgun's 24-wide
// icon on top, its top 204 units up (sbar.c: -68 - 7 * 16 over the bar's 24); the same spot with the new HUD.
#define OH_HOME_Y      "-208"

// The key bound to it on a small badge hanging from the round badge's foot, its top touching it: the key's name
// in characters (OH_CHAR at scale 1); the round badge reaches OH_BADGE of a frame from its middle.
#define OH_CHAR        8.0f
#define OH_KEY_SCALE   0.45f   // the key's name, a seventh of the orb's height
#define OH_BADGE       0.39f
#define OH_CAP_PAD_X   1.5f    // the badge round its name
#define OH_CAP_PAD_Y   1.0f
#define OH_CMD         "cmd orb"

// Coming ready: the orb pops (drawn bigger, settling) and its ring runs out from it, fading.
#define OH_PULSE       0.6     // seconds
#define OH_POP         0.2f    // how much bigger the orb starts
#define OH_PULSE_GROW  0.6f    // how much bigger the ring ends

static const byte oh_unbound[3] = { 0xff, 0x30, 0x50 };   // QWL_HEX_LOSS: UNBOUND
static const byte oh_cap[3]     = { 0x26, 0x26, 0x30 };   // QWL_HEX_SURFACE_3: the key's badge...
static const byte oh_key[3]     = { 0xd8, 0xd8, 0xde };   // ...the key on it

static hud_t  *oh_hud;         // the element...
static cvar_t *oh_scale;       // ...its settings (HUD_FindVar)
static qbool   oh_ready;       // it was ready last frame...
static double  oh_ready_at;    // ...since this (cls.realtime)

// Where the icon goes: its middle and its side.
typedef struct { float cx, cy, size; } oh_box_t;

// What it shows now: the orb's frame drawn `scale` of its box (> 1: the pop as it comes ready), its ring's frame
// (-1 none) at ring_scale and ring_alpha. Plain data.
typedef struct {
	int   frame;
	float scale;
	int   ring;
	float ring_scale, ring_alpha;
} oh_look_t;

// The look for o now: dark while thrown and recharging, its ring draining while it's stuck, its live frames once
// ready (popping, its ring running out, as it comes ready).
static void OrbHud_Look(const qwl_orb_hud_t *o, oh_look_t *look)
{
	qbool ready = o->out == QWL_ORB_NONE && o->ready_in <= 0;
	float u;

	if (ready && !oh_ready)
		oh_ready_at = cls.realtime;
	oh_ready = ready;

	look->scale = 1;
	look->ring = -1;
	look->ring_scale = 1;
	look->ring_alpha = 1;
	if (!ready) {
		look->frame = OH_DARK;
		if (o->out == QWL_ORB_STUCK && o->life > 0)
			look->ring = (int)ceilf(bound(0, o->left / o->life, 1) * OH_RING_FRAMES) - 1;
		return;
	}

	look->frame = OH_READY;
	u = (float)((cls.realtime - oh_ready_at) / OH_PULSE);
	if (u >= 0 && u < 1) {
		look->scale = 1 + OH_POP * (1 - u) * (1 - u);
		look->ring = OH_RING_FRAMES - 1;
		look->ring_scale = 1 + OH_PULSE_GROW * (1 - (1 - u) * (1 - u));
		look->ring_alpha = (1 - u) * (1 - u);
	}
}

// Frame `frame` of `sheet` (`cols` frames wide) in box, at alpha.
static void OrbHud_Frame(mpic_t *sheet, int cols, int frame, oh_box_t box, float alpha)
{
	int side = sheet->width / cols;

	if (side <= 0 || frame < 0 || alpha <= 0)
		return;
	Draw_SAlphaSubPic(box.cx - box.size / 2, box.cy - box.size / 2, sheet, (frame % cols) * side,
	                  (frame / cols) * side, side, side, box.size / side, bound(0, alpha, 1));
}

// The orb, size square at (x, y), for o.
static void OrbHud_Icon(float x, float y, float size, const qwl_orb_hud_t *o)
{
	mpic_t *sheet = Draw_CachePicSafe("gfx/qwl/" OH_SHEET, false, true);
	mpic_t *rings = Draw_CachePicSafe("gfx/qwl/" OH_RING_SHEET, false, true);
	oh_box_t orb = { x + size / 2, y + size / 2, size }, ring = orb;
	oh_look_t look;

	OrbHud_Look(o, &look);
	ring.size *= look.ring_scale;
	orb.size *= look.scale;
	if (rings)
		OrbHud_Frame(rings, OH_RING_COLS, look.ring, ring, look.ring_alpha);
	if (sheet)
		OrbHud_Frame(sheet, OH_COLS, look.frame, orb, 1);
}

// The key bound to the orb, upper case, into name (size bytes); "UNBOUND" with none.
static const char *OrbHud_KeyText(int key, char *name, size_t size)
{
	if (key < 0)
		return "UNBOUND";
	strlcpy(name, Key_KeynumToString(key), size);
	return Q_strupr(name);
}

// The key badge's height at scale s.
static float OrbHud_KeyHeight(float s)
{
	return OH_CHAR * OH_KEY_SCALE * s + 2 * OH_CAP_PAD_Y * s;
}

// The badge, its top's middle at (cx, top), at scale s: key's name; with none (key < 0), UNBOUND, red.
static void OrbHud_Key(float cx, float top, float s, int key)
{
	float scale = OH_KEY_SCALE * s;
	char name[32];
	const char *text = OrbHud_KeyText(key, name, sizeof(name));
	float w = Draw_StringLengthColors(text, -1, scale, true) + 2 * OH_CAP_PAD_X * s;
	float h = OrbHud_KeyHeight(s);
	float cy = top + h / 2;
	const byte *ink = key >= 0 ? oh_key : oh_unbound;
	clrinfo_t colour;

	Draw_AlphaFillRGB(cx - w / 2, cy - h / 2, w, h, RGBA_TO_COLOR(oh_cap[0], oh_cap[1], oh_cap[2], 255));
	colour.c = RGBA_TO_COLOR(ink[0], ink[1], ink[2], 255);
	colour.i = 0;
	Draw_SColoredStringAligned((int)(cx - w / 2), (int)(cy - OH_CHAR * scale / 2), text, &colour, 1, scale, 1, true,
	                           text_align_center, cx + w / 2);
}

// The element: the orb, its key's badge hanging from its foot, as wide as the wider (the HUD keeps it all on
// screen), the orb in the middle.
static void SCR_HUD_DrawOrb(hud_t *hud)
{
	qwl_orb_hud_t o;
	char name[32];
	float s, size, w, foot, h;
	int x, y, key = QWL_Host_KeyFor(OH_CMD, NULL);

	if (!oh_scale)
		oh_scale = HUD_FindVar(hud, "scale");
	if (!QWL_Orb_Hud(&o) && hud_editor_mode == hud_editmode_off)
		return;   // (in the editor with none: drawn ready, to be placed)

	s = isfinite(oh_scale->value) ? bound(OH_SCALE_MIN, oh_scale->value, OH_SCALE_MAX) : 1.0f;   // (the console's: any number)
	size = ceilf(OH_SIZE * s);
	w = Draw_StringLengthColors(OrbHud_KeyText(key, name, sizeof(name)), -1, OH_KEY_SCALE * s, true) + 2 * OH_CAP_PAD_X * s;
	w = max(size, w);
	foot = size * (0.5f + OH_BADGE);   // the round badge's foot, from the element's top
	h = foot + OrbHud_KeyHeight(s);
	h = max(size, h);
	if (!HUD_PrepareDraw(hud, (int)ceilf(w), (int)ceilf(h), &x, &y))
		return;
	OrbHud_Icon(x + (w - size) / 2, (float)y, size, &o);
	OrbHud_Key(x + w / 2, y + foot, s, key);
}

void QWL_Orb_HudInit(void)
{
	oh_hud = HUD_Register(
		"orb", NULL, "Orb mode's orb: whether it's ready, its cooldown, and a thrown orb's time left to teleport to.",
		HUD_PLUSMINUS, ca_active, 8, SCR_HUD_DrawOrb,
		"1", "screen", "right", "bottom", "0", OH_HOME_Y, "0", "0 0 0", NULL,
		"scale", "1",
		NULL
	);
}

void QWL_Orb_HudClassic(void)
{
	if (!oh_hud)
		return;
	HUD_BeforeDraw();
	HUD_DrawObject(oh_hud);
	HUD_AfterDraw();
}

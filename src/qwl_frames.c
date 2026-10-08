/*
QWLeague screen — animated hex portrait frames, after Overwatch's hero-level
frames (its 60 and 80, measured frame by frame): a pointy-top hexagon round
the portrait, light rising behind it, energy in the air about it, shards
shed off its edge.

Each frame is layers baked by tools/qwl_assets.py (hexframe-<style>*) put
together here, back to front, and moved on the clock:

	behind   the column of light (+ emblem), the glow (haze out, neon bleed in)
	         the portrait, filling the hexagon's interior
	body     the frame itself, opaque
	over     the band's cracks as light, then the style's own: veins of
	         electricity and the lightning strike (Overload), foot-light and
	         embers (Molten); shards from both

`r` is the frame's box: the hexagon's circumradius is HF_R of its width.
*/

#include "qwl_menu.h"

#define FX_LAB    0x7f000   // FX emitter ids (qwl_fx.h) for the lab: four per frame
#define HF_R      0.46f    // the hexagon's circumradius, in frame widths (qwl_assets.py HF_R)
#define HF_SPAN   1.6f     // the glow and vein layers' size, in frame widths (HF_GLOW_SPAN)
#define HF_PORTRAIT (2 * HF_R * 0.866f * 0.88f)   // the portrait's width: fills the interior, its edge under the band

#define FX_RED       0xff2a2a
#define FX_RED_HOT   0xff4a5a
#define FX_PINK      0xffd8e2
#define FX_GOLD      0xffa236
#define FX_GOLD_PALE 0xffe0a8
#define FX_PEACH     0xff9a70

// shards: flat crystal flakes thrown off the frame's edge, tumbling
static const qwl_fx_t shards_overload = {
	"fx-tri", FX_HEX, HF_R, HF_R + 0.04f, 7, 4, 1.1f, 0.4f, 0.2f, 0.08f, FX_OUTWARD, 25, -0.05f, 0.9f,
	0.05f, 0.02f, 0, 160, 120, FX_PINK, FX_RED_HOT, 0.95f, true
};
static const qwl_fx_t shards_molten = {
	"fx-tri", FX_HEX, HF_R, HF_R + 0.04f, 9, 5, 1.3f, 0.4f, 0.22f, 0.08f, FX_OUTWARD, 25, -0.08f, 0.8f,
	0.055f, 0.02f, 0, 140, 110, FX_GOLD_PALE, FX_GOLD, 0.95f, true
};
// embers: rising off Molten's top edges
static const qwl_fx_t embers_molten = {
	"fx-dot", FX_HEX, HF_R * 0.9f, HF_R, 7, 0, 1.6f, 0.5f, 0.12f, 0.05f, 270, 35, -0.1f, 0.4f,
	0.06f, 0.015f, 0, 0, 0, FX_GOLD_PALE, FX_GOLD, 0.9f, false
};

// A flicker in [lo, 1]: steps 20 times a second, `salt` keeps two apart.
static float Flicker(float lo, int salt)
{
	return lo + (1 - lo) * Hash01((int)(curtime * 20) * 7 + salt);
}

static void Behind(qwl_rect_t r, int style, float cx, float cy, float U)
{
	double t = curtime;
	float breathe = 0.82f + 0.18f * (float)sin(t * 2.2);
	const char *st = style == HFRAME_OVERLOAD ? "overload" : "molten";

	if (style == HFRAME_OVERLOAD) {
		// a hard-sided red column with the league's mark near its top: solid
		// colour over the scene, then the same again as light
		qwl_rect_t col = Rect(cx - U * 0.21f, cy - U * 1.0f, U * 0.42f, U * 1.0f);
		float f = Flicker(0.88f, 1);
		UI_PicTint(col, "fx-pillar", QWL_RGB(FX_RED, 255), 0.85f * f);
		UI_BlendAdd();
		UI_PicTint(col, "fx-pillar", QWL_RGB(FX_RED, 255), 0.3f * f);
		UI_PicTint(RCentered(Rect(cx, cy - U * 0.72f, 0, 0), U * 0.15f, U * 0.15f), "logo-mark-white", QWL_RGB(FX_PINK, 255), 0.55f * f);
		UI_BlendNormal();
	}
	else {
		UI_BlendAdd();
		UI_PicTint(Rect(cx - U * 0.2f, cy - U * 1.0f, U * 0.4f, U * 1.0f), "fx-beams", QWL_RGB(FX_GOLD, 255), 0.8f * Flicker(0.8f, 2));
		UI_BlendNormal();
	}
	UI_BlendAdd();
	UI_Pic(RCentered(r, U * HF_SPAN, U * HF_SPAN), va("hexframe-%s-glow", st), breathe);
	UI_BlendNormal();
}

// Overload's strike: every few seconds a thick bolt draws an S down through
// the frame (above it to below it), its head racing ahead, its tail
// following and thinning out.
static void Strike(float cx, float cy, float U, int id)
{
	static const float ctrl[4][2] = { { 0.1f, -1.05f }, { -0.95f, -0.25f }, { 1.05f, 0.3f }, { -0.15f, 1.0f } };
	const double gap = 3.4;
	float px[FX_PATH_MAX], py[FX_PATH_MAX];
	int n = (int)floor(curtime / gap), i, m = 0;
	float ph = (float)(curtime - n * gap);
	float head = min(1.0f, ph / 0.09f), tail = Clamp01((ph - 0.14f) / 0.4f);
	float mirror = Hash01(n * 5 + id) < 0.5f ? -1.0f : 1.0f;   // it turns either way

	if (ph > 0.6f || head <= tail) return;
	for (i = 0; i <= 32; i++) {
		float u = tail + (head - tail) * i / 32.0f, v = 1 - u;
		float bx = v * v * v * ctrl[0][0] + 3 * v * v * u * ctrl[1][0] + 3 * v * u * u * ctrl[2][0] + u * u * u * ctrl[3][0];
		float by = v * v * v * ctrl[0][1] + 3 * v * v * u * ctrl[1][1] + 3 * v * u * u * ctrl[2][1] + u * u * u * ctrl[3][1];
		px[m] = cx + bx * U * mirror;
		py[m] = cy + by * U;
		m++;
	}
	FX_BoltPath(px, py, m, U * 0.034f * (1 - tail * 0.6f), FX_RED, 1 - tail * 0.5f, n);
}

static void Over(qwl_rect_t r, int style, float cx, float cy, float U, int id)
{
	double t = curtime;
	const char *st = style == HFRAME_OVERLOAD ? "overload" : "molten";

	UI_BlendAdd();
	if (style == HFRAME_OVERLOAD) {
		// the band's veins flicker; the electricity in the air crossfades
		// between its four shapes and stutters
		float ph = (float)(t * 1.7), f = ph - (float)floor(ph);
		int v = (int)floor(ph) & 3;
		float k = Flicker(0.55f, 3);
		qwl_rect_t vr = RCentered(r, U * HF_SPAN, U * HF_SPAN);
		UI_Pic(r, va("hexframe-%s-cracks", st), Flicker(0.5f, 4));
		UI_Pic(vr, va("hexframe-veins-%d", v), (1 - f) * k);
		UI_Pic(vr, va("hexframe-veins-%d", (v + 1) & 3), f * k);
		// a glint pops on the frame's edge now and then
		{
			int g = (int)floor(t / 0.35);
			float gp = (float)((t - g * 0.35) / 0.35), ang = Hash01(g * 3 + id) * 6.2832f, s = U * 0.16f * (float)sin(gp * M_PI);
			float gx = cx + cosf(ang) * U * (HF_R + 0.03f), gy = cy + sinf(ang) * U * (HF_R + 0.03f);
			UI_Pic(Rect(gx - s / 2, gy - s / 2, s, s), "glint", 0.9f);
		}
	}
	else {
		// molten: the seams breathe slowly; a fan of light spills from the foot
		UI_Pic(r, va("hexframe-%s-cracks", st), 0.65f + 0.35f * (float)sin(t * 1.4));
		UI_PicTint(Rect(cx - U * 0.5f, cy + U * 0.36f, U, U * 0.75f), "fx-fan", QWL_RGB(FX_PEACH, 255), 0.45f + 0.15f * (float)sin(t * 2.6));
	}
	UI_BlendNormal();

	if (style == HFRAME_OVERLOAD) {
		FX_Emit(id, &shards_overload, cx, cy, U, 1.0f);
		Strike(cx, cy, U, id);
	}
	else {
		FX_Emit(id, &embers_molten, cx, cy, U, 1.0f);
		FX_Emit(id + 1, &shards_molten, cx, cy, U, 1.0f);
	}
}

void Draw_HexFrame(qwl_rect_t r, int style, const char *avatar, int id)
{
	float U = r.w, cx = r.x + r.w / 2, cy = r.y + r.h / 2;
	const char *st = style == HFRAME_OVERLOAD ? "overload" : "molten";

	Behind(r, style, cx, cy, U);
	UI_Avatar(RCentered(r, U * HF_PORTRAIT, U * HF_PORTRAIT), avatar, 1.0f);
	UI_Pic(r, va("hexframe-%s", st), 1.0f);
	Over(r, style, cx, cy, U, id);
}

// qwl_fxlab 1 (dev): both frames large over the screen, and at a profile
// card's size beside them, to judge them in motion.
void Draw_FxLab(void)
{
	static const char *names[HFRAME_COUNT] = { "OVERLOAD", "MOLTEN" };
	qwl_me_t me = QWL_API_Me();
	int i;

	UI_Fill(Rect(0, 0, CW, CH), QWL_RGB(QWL_HEX_SCRIM, 235));
	for (i = 0; i < HFRAME_COUNT; i++) {
		float cx = CW * (0.3f + 0.4f * i), U = 240, cy = CH * 0.5f;
		Draw_HexFrame(Rect(cx - U / 2, cy - U / 2, U, U), i, me.avatar_id, FX_LAB + i * 4);
		Draw_HexFrame(Rect(cx + U * 0.62f, cy + U * 0.1f, 84, 84), i, me.avatar_id, FX_LAB + i * 4 + 2);
		UI_TextBox(Rect(cx - U, cy + U * 0.62f, 2 * U, 0), TS(F_DISPLAY, 30, 0.04f, COL_WHITE), HA_CENTER, VA_TOP, names[i]);
	}
}

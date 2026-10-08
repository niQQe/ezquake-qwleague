/*
QWLeague screen — animated hex portrait frames, after Overwatch's hero-level
frames (its 60 and 80, measured frame by frame): a pointy-top hexagon round
the portrait, light rising behind it, energy in the air about it, shards
shed off its edge.

Each frame is layers baked by tools/qwl_assets.py put together here, back
to front. The living ones (hexlive-*) are seamless loops of flowing noise,
crossfaded frame to frame, so the light rises, runs and breathes rather than
blinks:

	behind   the column of light (+ the league's mark in Overload's), the air
	         round the frame (a drifting haze; for Overload the ground round
	         it shattered, its seams lit and light running out along them;
	         Molten's shimmering foot-light)
	         the portrait, breathing, filling the hexagon's interior
	body     the frame itself, opaque (hexframe-<style>)
	over     the band alive: its glass panes glowing, light along their
	         seams, the neon breathing; then shards (and Molten's embers)

`r` is the frame's box: the hexagon's circumradius is HF_R of its width.
*/

#include "qwl_menu.h"

#define FX_LAB    0x7f000   // FX emitter ids (qwl_fx.h) for the lab: eight per frame
#define HF_R      0.46f    // the hexagon's circumradius, in frame widths (qwl_assets.py HF_R)
#define HF_HERO_UP 0.25f    // a hero's layers reach this far above the frame's box (qwl_assets.py HF_HERO_UP)
#define HF_SPAN   1.8f     // the aura layer's size, in frame widths (HF_GLOW_SPAN)
#define HF_PORTRAIT (2 * HF_R * 0.866f * 0.9f)    // the portrait's width: fills the neon's interior, its edge under the band

#define FX_EMBLEM    0xd8202c
#define FX_PINK      0xd01a28
#define FX_WHITE     0xff9aa2
#define FX_GOLD      0xffa236
#define FX_GOLD_PALE 0xffe0a8

// shards: flat crystal flakes thrown off the frame's edge, tumbling
static const qwl_fx_t shards_overload = {
	"fx-tri", FX_HEX, HF_R, HF_R + 0.06f, 5, 4, 1.4f, 0.4f, 0.16f, 0.06f, FX_OUTWARD, 25, -0.04f, 0.8f,
	0.075f, 0.04f, 0, 120, 90, FX_WHITE, FX_PINK, 1.0f, true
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

// motes: small sparks rising up the column from the frame, fading out —
// live, so they never repeat; a few shards drifting up among them. Born on
// a line across the column's foot (the emitter sits there, not at the
// frame's centre).
static const qwl_fx_t motes_overload = {
	"fx-dot", FX_LINE, 0, 0.2f, 12, 4, 1.6f, 0.5f, 0.32f, 0.12f, 270, 4, -0.05f, 0,
	0.04f, 0.012f, 0, 0, 0, FX_WHITE, FX_PINK, 0.9f, false
};
static const qwl_fx_t motes_molten = {
	"fx-dot", FX_LINE, 0, 0.14f, 12, 4, 1.6f, 0.5f, 0.32f, 0.12f, 270, 4, -0.05f, 0,
	0.04f, 0.012f, 0, 0, 0, FX_GOLD_PALE, FX_GOLD, 0.9f, false
};
static const qwl_fx_t rising_overload = {
	"fx-tri", FX_LINE, 0, 0.18f, 1.5f, 1, 2.2f, 0.5f, 0.18f, 0.06f, 270, 8, -0.03f, 0,
	0.035f, 0.015f, 0, 90, 70, FX_WHITE, FX_PINK, 0.85f, true
};
static const qwl_fx_t rising_molten = {
	"fx-tri", FX_LINE, 0, 0.12f, 1.5f, 1, 2.2f, 0.5f, 0.18f, 0.06f, 270, 8, -0.03f, 0,
	0.035f, 0.015f, 0, 90, 70, FX_GOLD_PALE, FX_GOLD, 0.85f, true
};

// The portrait, alive: it breathes (a slow swell) and drifts a little, as
// Overwatch's hero busts do inside theirs; it stays under the band.
static void Portrait(qwl_rect_t r, const char *avatar, float U)
{
	double t = curtime;
	float s = U * HF_PORTRAIT * (1.0f + 0.025f * (float)sin(t * 0.9));
	float dx = U * 0.008f * (float)sin(t * 0.55), dy = U * 0.008f * (float)sin(t * 0.7 + 1.1);
	UI_Avatar(RCentered(Rect(r.x + dx, r.y + dy, r.w, r.h), s, s), avatar, 1.0f);
}

void Draw_HexFrame(qwl_rect_t r, int style, const char *avatar, const char *hero, int id)
{
	float U = r.w, cx = r.x + r.w / 2, cy = r.y + r.h / 2;
	// a hero's two layers share a box reaching above the frame's; they breathe together
	qwl_rect_t hr = Rect(r.x, r.y - U * HF_HERO_UP + U * 0.006f * (float)sin(curtime * 0.9), U, U * (1 + HF_HERO_UP));
	const char *st = style == HFRAME_OVERLOAD ? "overload" : "molten";
	float pw = style == HFRAME_OVERLOAD ? 0.6f : 0.45f;
	qwl_rect_t col = Rect(cx - U * pw / 2, cy - U * 1.1f, U * pw, U * 1.1f);

	// behind: the column (its red gradient still and covering; its light,
	// the only thing moving in it, a loop added over it),
	// the league's mark in Overload's, the air round the frame
	UI_Pic(col, va("hexframe-%s-column", st), 0.95f);
	if (style == HFRAME_OVERLOAD) {
		UI_PicTint(RCentered(Rect(cx, cy - U * 0.7f, 0, 0), U * 0.28f, U * 0.28f), "logo-mark-white", QWL_RGB(FX_EMBLEM, 255), 0.85f);
	}
	UI_BlendAdd();
	UI_AnimBlend(col, va("hexlive-%s-pillar", st), 1.0f);   // its beams, a 4 s loop
	UI_AnimBlend(col, va("hexlive-%s-shine", st), 1.0f);    // its white light, 7 s: repeating only every 28 s
	// a soft light where the beams leave the frame, slowly swelling
	UI_PicTint(RCentered(Rect(cx, cy - U * HF_R, 0, 0), U * pw * 1.3f, U * 0.45f), "glow-white",
	           QWL_RGB(style == HFRAME_OVERLOAD ? FX_PINK : FX_GOLD_PALE, 255), 0.4f + 0.15f * (float)sin(curtime * 1.3));
	UI_AnimBlend(RCentered(r, U * HF_SPAN, U * HF_SPAN), va("hexlive-%s-aura", st), 1.0f);
	UI_BlendNormal();
	FX_Emit(id + 2, style == HFRAME_OVERLOAD ? &motes_overload : &motes_molten, cx, cy - U * 0.42f, U, 1.0f);
	FX_Emit(id + 3, style == HFRAME_OVERLOAD ? &rising_overload : &rising_molten, cx, cy - U * 0.42f, U, 1.0f);

	if (hero) UI_Pic(hr, va("hexhero-%s-inner", hero), 1.0f);   // black, then the figure, kept to the interior
	else Portrait(r, avatar, U);
	UI_Pic(r, va("hexframe-%s", st), 1.0f);

	// over: the band alive (its panes glowing, light along their seams, the
	// neon breathing), then what it sheds
	UI_BlendAdd();
	UI_AnimBlend(r, va("hexlive-%s-band", st), 1.0f);
	UI_BlendNormal();
	if (hero) UI_Pic(hr, va("hexhero-%s-over", hero), 1.0f);    // its head, in front of the frame's top
	if (style == HFRAME_OVERLOAD) {
		FX_Emit(id, &shards_overload, cx, cy, U, 1.0f);
	}
	else {
		FX_Emit(id, &embers_molten, cx, cy, U, 1.0f);
		FX_Emit(id + 1, &shards_molten, cx, cy, U, 1.0f);
	}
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
		Draw_HexFrame(Rect(cx - U / 2, cy - U / 2, U, U), i, me.avatar_id, i == HFRAME_OVERLOAD ? "hooded" : NULL, FX_LAB + i * 8);
		Draw_HexFrame(Rect(cx + U * 0.62f, cy + U * 0.1f, 84, 84), i, me.avatar_id, i == HFRAME_OVERLOAD ? "hooded" : NULL, FX_LAB + i * 8 + 4);
		UI_TextBox(Rect(cx - U, cy + U * 0.62f, 2 * U, 0), TS(F_DISPLAY, 30, 0.04f, COL_WHITE), HA_CENTER, VA_TOP, names[i]);
	}
}

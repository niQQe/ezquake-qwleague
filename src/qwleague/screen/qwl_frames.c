/*
QWLeague screen — animated hex portrait frames, after Overwatch's hero-level
frames (its 60 and 80, measured frame by frame): a pointy-top hexagon round
the portrait, light rising behind it, energy in the air about it, shards
shed off its edge.

Each frame is layers baked by tools/qwl_assets.py put together here, back
to front. The living ones (hexlive-*) are seamless flipbook loops of
different lengths (4, 6 and 7 s, so the whole repeats rarely), crossfaded
frame to frame and drawn as light; what covers stays still:

	behind   the column: its red gradient (hexframe-<style>-column), its
	         beams (-pillar) and its white light (-shine) over it, a glow at
	         its foot, shards drifting up it; the haze round the frame (-aura)
	         the portrait, or a hero's body on black (hexhero-<hero>-inner)
	body     the frame itself, opaque (hexframe-<style>)
	over     the band's glass flaring and its cracks swept with light
	         (-band); shards shed off the edge; a hero's head (-over)

`r` is the frame's box: the hexagon's circumradius is HF_R of its width.
*/

#include "qwl_menu.h"

#define FX_LAB    0x7f000   // FX emitter ids (qwl_fx.h) for the lab: two per frame
#define HF_STYLES 2         // the frames (qwl_hexframe_t)
#define HF_R      0.46f    // the hexagon's circumradius, in frame widths (qwl_assets.py HF_R)
#define HF_HERO_UP 0.25f    // a hero's layers reach this far above the frame's box (qwl_assets.py HF_HERO_UP)
#define HF_SPAN   1.8f     // the aura layer's size, in frame widths (HF_GLOW_SPAN)
#define HF_PORTRAIT (2 * HF_R * 0.866f * 0.9f)    // the portrait's width: fills the neon's interior, its edge under the band

// shards: flat crystal flakes thrown off the frame's edge, tumbling
static const qwl_fx_t shards_overload = {
	"fx-tri", UI_FX_HEX, HF_R, HF_R + 0.06f, 5, 4, 1.4f, 0.4f, 0.16f, 0.06f, UI_FX_OUTWARD, 25, -0.04f, 0.8f,
	0.075f, 0.04f, 120, 90, QWL_HEX_OVERLOAD_PALE, QWL_HEX_OVERLOAD, 1.0f, true
};
static const qwl_fx_t shards_molten = {
	"fx-tri", UI_FX_HEX, HF_R, HF_R + 0.04f, 9, 5, 1.3f, 0.4f, 0.22f, 0.08f, UI_FX_OUTWARD, 25, -0.08f, 0.8f,
	0.055f, 0.02f, 140, 110, QWL_HEX_MOLTEN_PALE, QWL_HEX_MOLTEN, 0.95f, true
};

// a few shards drifting up the column from the frame — live, so they
// never repeat. Born on a line across the column's foot (the emitter sits
// there, not at the frame's centre).
static const qwl_fx_t rising_overload = {
	"fx-tri", UI_FX_LINE, 0, 0.18f, 3, 2, 2.2f, 0.5f, 0.18f, 0.06f, 270, 8, -0.03f, 0,
	0.035f, 0.015f, 90, 70, QWL_HEX_OVERLOAD_PALE, QWL_HEX_OVERLOAD, 0.85f, true
};
static const qwl_fx_t rising_molten = {
	"fx-tri", UI_FX_LINE, 0, 0.12f, 1.5f, 1, 2.2f, 0.5f, 0.18f, 0.06f, 270, 8, -0.03f, 0,
	0.035f, 0.015f, 90, 70, QWL_HEX_MOLTEN_PALE, QWL_HEX_MOLTEN, 0.85f, true
};

// The portrait: the avatar filling the interior, its edge under the band.
static void Portrait(qwl_rect_t r, const char *avatar, float U)
{
	UI_Avatar(RCentered(r, U * HF_PORTRAIT, U * HF_PORTRAIT), avatar, 1.0f);
}

void Draw_HexFrame(qwl_rect_t r, qwl_hexframe_t style, const char *avatar, const char *hero, int id)
{
	float U = r.w, cx = r.x + r.w / 2, cy = r.y + r.h / 2;
	// a hero's two layers share a box reaching above the frame's; it stands still
	qwl_rect_t hr = Rect(r.x, r.y - U * HF_HERO_UP, U, U * (1 + HF_HERO_UP));
	const char *st = style == HFRAME_OVERLOAD ? "overload" : "molten";
	float pw = style == HFRAME_OVERLOAD ? 0.6f : 0.45f;
	qwl_rect_t col = Rect(cx - U * pw / 2, cy - U * 0.75f, U * pw, U * 0.75f);   // short enough to clear the top bar on a profile

	// behind: the column (its red gradient still and covering; its light,
	// the only thing moving in it, a loop added over it),
	// the air round the frame
	UI_Pic(col, va("hexframe-%s-column", st), 0.95f);
	UI_BlendAdd();
	UI_AnimBlend(col, va("hexlive-%s-pillar", st), 1.0f);   // its beams, a 4 s loop
	UI_AnimBlend(col, va("hexlive-%s-shine", st), 1.0f);    // its white light, 7 s: repeating only every 28 s
	// a soft light where the beams leave the frame, slowly swelling
	UI_PicTint(RCentered(Rect(cx, cy - U * HF_R, 0, 0), U * pw * 1.3f, U * 0.45f), "glow-white",
	           QWL_RGB(style == HFRAME_OVERLOAD ? QWL_HEX_OVERLOAD : QWL_HEX_MOLTEN_PALE, 255), 0.4f + 0.15f * (float)sin(UI_AnimTime() * 1.3));
	UI_AnimBlend(RCentered(r, U * HF_SPAN, U * HF_SPAN), va("hexlive-%s-aura", st), 1.0f);
	UI_BlendNormal();
	UI_FxEmit(id + 1, style == HFRAME_OVERLOAD ? &rising_overload : &rising_molten, cx, cy - U * 0.42f, U, 1.0f);

	if (hero) UI_Pic(hr, va("hexhero-%s-inner", hero), 1.0f);   // black, then the figure, kept to the interior
	else Portrait(r, avatar, U);
	UI_Pic(r, va("hexframe-%s", st), 1.0f);

	// over: the band alive (its panes glowing, light along their seams, the
	// neon breathing), then what it sheds
	UI_BlendAdd();
	UI_AnimBlend(r, va("hexlive-%s-band", st), 1.0f);
	UI_BlendNormal();
	if (style == HFRAME_OVERLOAD) {
		UI_FxEmit(id, &shards_overload, cx, cy, U, 1.0f);
	}
	else {
		UI_FxEmit(id, &shards_molten, cx, cy, U, 1.0f);
	}
	// a hero's head last: in front of the frame's top and of everything it sheds
	if (hero) UI_Pic(hr, va("hexhero-%s-over", hero), 1.0f);
}

// qwl_fxlab 1 (dev): both frames large over the screen, and at a profile
// card's size beside them, to judge them in motion.
void Draw_FxLab(void)
{
	static const char *names[HF_STYLES] = { "OVERLOAD", "MOLTEN" };
	const char *avatar = Me_Now()->avatar_id;
	int i;

	UI_Fill(Rect(0, 0, CW, CH), QWL_RGB(QWL_HEX_SCRIM, 235));
	for (i = 0; i < HF_STYLES; i++) {
		float cx = CW * (0.3f + 0.4f * i), U = 240, cy = CH * 0.5f;
		Draw_HexFrame(Rect(cx - U / 2, cy - U / 2, U, U), (qwl_hexframe_t)i, avatar, i == HFRAME_OVERLOAD ? "hooded" : NULL, FX_LAB + i * 4);
		Draw_HexFrame(Rect(cx + U * 0.62f, cy + U * 0.1f, 84, 84), (qwl_hexframe_t)i, avatar, i == HFRAME_OVERLOAD ? "hooded" : NULL, FX_LAB + i * 4 + 2);
		UI_TextBox(Rect(cx - U, cy + U * 0.62f, 2 * U, 0), TS(F_DISPLAY, 30, 0.04f, COL_WHITE), HA_CENTER, VA_TOP, names[i]);
	}
}

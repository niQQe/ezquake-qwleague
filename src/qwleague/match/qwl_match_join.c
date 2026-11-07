/*
QWLeague match — 3. the way into a game: ENTERING GAME as the lobby's done
(and SWITCHING MAP as a series' next map loads), over black, as the ready
check's modal. And a phase's band, the lobby's VOTE FOR YOUR MAPS and VOTE CLOSED.
*/

#include "qwl_match_internal.h"

// A phase's band (Match_PhaseBand), measured off Overwatch's at 60 fps:
#define PB_H         0.095f   // this much of the screen's height, about its middle, opening to it from nothing (as the modals: MODAL_GROW_T)...
#define PB_LIT_T     0.25f    // ...its colour coming up out of a deep shade of it over this...
#define PB_DEEP      0.5f     // ...(that far toward black)
#define PB_TEXT_OUT  0.2f     // going: what it says fading out over this, then...
#define PB_OUT_T     0.25f    // ...it closing up to a line over this (easing into it)...
#define PB_OUT_A     0.4f     // ...fading as it does, to this by the time it's a line...
#define PB_LINE_H    2        // ...this thick...
#define PB_LINE_T    0.1f     // ...which fades out over this, at its end
#define PB_DIM       0.62f    // what's under it: dimmed this much, toward a near-black of its colour...
#define PB_DIM_TINT  0.14f    // ...(that much of it)...
#define PB_DIM_T     0.15f    // ...over this
#define PB_TEXT      0.036f   // what it says: this tall (of the screen's height), sliding in from this, once it's open...
#define PB_TEXT_AT   0.6f
#define PB_TEXT_T    0.45f    // ...over this...
#define PB_SLIDE     150      // ...from this far left
#define PB_GLOW_A    0.22f    // its light on what's either side of it

// A modal's band and the strip under it as one, h tall in all about cy, the
// strip strip_h of it: drawn, the strip first and on up under the band (no row
// between them), into *band and *strip.
void Match_ModalBand(float cy, float h, float strip_h, qwl_rect_t *band, qwl_rect_t *strip)
{
	*band = UI_SnapRect(Rect(0, cy - h / 2, CW, h - strip_h));
	*strip = UI_SnapRect(Rect(0, band->y + band->h, CW, strip_h));
	if (strip->h > 0) UI_Fill(Rect(strip->x, strip->y - 2, strip->w, strip->h + 2), COL_MODAL_STRIP);
	UI_Fill(*band, COL_MODAL_BAND);
}

// The modal on the way into a game (the lobby's ENTERING GAME, SWITCHING
// MAP between a series' maps), as the ready check's: all under it going to
// black, a band growing from its middle, a sliver of the strip under it (as
// ENTERING LOBBY's: MODAL_SLIM_*; the ready check's timings: MODAL_*); in the
// band what's happening, the spinner beside it, sliding in from the left;
// on the strip under it, should it have gone wrong, why. t: seconds it's
// been up.
void Join_Draw(float t, const char *what, const char *why)
{
	float dim = EaseOutCubic(Clamp01(t / JOIN_BLACK_T)), grow = EaseOutCubic(Clamp01(t / MODAL_GROW_T));
	float h = (MODAL_SLIM_H + MODAL_SLIM_STRIP) * grow, e = ArriveIn(t, MODAL_IN_AT, MODAL_IN_T), o;
	qwl_rect_t band, strip;
	UI_Backdrop(HIT_MODAL_BACK, Rect(0, 0, CW, CH));   // nothing under it takes a click
	UI_Fill(Rect(0, 0, CW, CH), QWL_RGB(HEX_BLACK, (int)(255 * dim)));
	if (h < 1) return;
	Match_ModalBand(CH / 2 + MODAL_SLIM_STRIP * grow / 2, h, MODAL_SLIM_STRIP * grow, &band, &strip);   // the band (what it says) on the screen's middle, the strip hanging under it
	if (e <= 0) return;
	o = PushAlpha(e);
	Draw_Entering(band, what, -QWL_ENTER_SLIDE * (1 - e));
	if (why && why[0] && strip.h > 0) {
		qwl_text_t wt = TLabel(12, COL_LOSS);
		wt.track = 0.3f;
		UI_TextBox(strip, wt, HA_CENTER, VA_MIDDLE, why);
	}
	PopAlpha(o);
}

// A phase's band, after Overwatch's: what's under it dimming toward a near
// black of its colour; the band opening from nothing across the screen's
// middle to its height (as the flow's modals), its colour coming up out of a
// deep shade of it, its light either side of it; what it says sliding in
// from the left once it's open. At its end what it says
// fading out, then the band closing up about its middle to a thin line,
// fading as it does, the line going out, the dim going with it. t: seconds it's been up, of secs.
void Match_PhaseBand(float t, float secs, const char *what, unsigned hex)
{
	color_t c = QWL_RGB(hex, 255);
	float close_at = secs - PB_LINE_T - PB_OUT_T, p = Clamp01((t - close_at) / PB_OUT_T), go = EaseInOutCubic(p);
	float out = 1 - Clamp01((t - close_at) / (PB_OUT_T + PB_LINE_T)), line = 1 - Clamp01((t - (secs - PB_LINE_T)) / PB_LINE_T);
	float grow = EaseOutCubic(Clamp01(t / MODAL_GROW_T)), lit = EaseOutCubic(Clamp01(t / PB_LIT_T));
	float h = max(CH * PB_H * grow * (1 - go), p > 0 ? PB_LINE_H : 0), cy = CH / 2;
	float e = ArriveIn(t, PB_TEXT_AT, PB_TEXT_T), fade = 1 - Clamp01((t - (close_at - PB_TEXT_OUT)) / PB_TEXT_OUT), o;
	qwl_rect_t band;
	qwl_text_t m = THead(CH * PB_TEXT, COL_WHITE);
	if (t < 0 || t >= secs) return;
	o = PushAlpha(PB_DIM * EaseOutCubic(Clamp01(t / PB_DIM_T)) * out);
	UI_Fill(Rect(0, 0, CW, CH), ColorMix(COL_BLACK, c, PB_DIM_TINT));
	PopAlpha(o);
	if (h < 1) return;
	band = UI_SnapRect(Rect(0, cy - h / 2, CW, h));
	UI_BlendAdd();
	UI_PicTint(RCentered(Rect(CW / 2, cy, 0, 0), CW * 1.4f, h * 3.2f), "glow-white", c, PB_GLOW_A * lit * out);
	UI_BlendNormal();
	o = PushAlpha((PB_OUT_A + (1 - PB_OUT_A) * (1 - go)) * line);   // closing: fading with its height, a line, then gone
	UI_Fill(band, ColorMix(ColorMix(c, COL_BLACK, PB_DEEP), c, lit));
	PopAlpha(o);
	m.track = 0.04f;
	if (e * fade > 0) {
		o = PushAlpha(e * fade);
		UI_ClipBegin(band);
		UI_TextBox(ROffset(band, -PB_SLIDE * (1 - e), 0), m, HA_CENTER, VA_MIDDLE, what);
		UI_ClipEnd();
		PopAlpha(o);
	}
}

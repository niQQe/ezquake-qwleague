/*
QWLeague screen — motion: the page's clock, the easing curves, entrances
(Stagger, ArriveIn) on it and a view's clock, a page's alpha pushed and
popped, colours mixed, a stable hash for what varies, embers rising. Its
siblings: qwl_menu_common.c (the rest of the shared helpers), qwl_fmt.c,
qwl_tier.c, qwl_mapshot.c, qwl_fetch.c, qwl_side.c, qwl_ground.c;
qwl_menu_helpers.h declares them all.
*/

#include "qwl_menu.h"

double qwl_page_t0 = -10;

float PageTime(void)
{
	if (qwl_page_time.value >= 0) return qwl_page_time.value;
	if (qwl_autoshot.integer) return 10;   // screenshots: settled pages, whatever the frame rate
	return (float)(UI_Now() - qwl_page_t0);
}

float PageClock(void) { return PageTime() - PG_IN_AT; }

float Clamp01(float v) { return v > 0 ? (v < 1 ? v : 1) : 0; }   // (NaN: 0)
float EaseInCubic(float t) { return t * t * t; }
float EaseOutQuint(float t) { float u = 1 - t; return 1 - u * u * u * u * u; }
float EaseOutCubic(float t) { float u = 1 - t; return 1 - u * u * u; }
float EaseInOutCubic(float t) { return t < 0.5f ? 4 * t * t * t : 1 - (float)pow(-2 * t + 2, 3) / 2; }

// Eased out past its end and back: an overshoot that settles.
float EaseOutBack(float u)
{
	float c = 1.70158f;
	return 1 + (c + 1) * (u - 1) * (u - 1) * (u - 1) + c * (u - 1) * (u - 1);
}

// Colour a toward colour b by k (0..1), channel by channel, opaque.
color_t ColorMix(color_t a, color_t b, float k)
{
	byte x[4], y[4];
	COLOR_TO_RGBA(a, x);
	COLOR_TO_RGBA(b, y);
	return RGBA_TO_COLOR((byte)(x[0] + (y[0] - x[0]) * k), (byte)(x[1] + (y[1] - x[1]) * k), (byte)(x[2] + (y[2] - x[2]) * k), 255);
}

// Hex a toward hex b by k (0..1), channel by channel, opaque.
color_t HexMix(unsigned a, unsigned b, float k)
{
	return ColorMix(QWL_RGB(a, 255), QWL_RGB(b, 255), k);
}

// A cheap stable hash -> [0, 1).
float Hash01(int n)
{
	unsigned int x = (unsigned int)n * 2654435761u;
	x ^= x >> 15; x *= 2246822519u; x ^= x >> 13;
	return (x & 0xffffff) / (float)0x1000000;
}

// The i-th item's entrance, 0..1 eased, on clock `t`: it starts i * step in
// and fades up over dur — at the Overwatch tempo: every entrance in the
// client runs QWL_ENTER_PACE of the dur it's given, eased out (a part pops
// in quick and settles, rather than drifting in).
#define QWL_ENTER_PACE 0.35f

float Stagger(float t, int i, float step, float dur)
{
	return EaseOutCubic(Clamp01((t - i * step) / (dur * QWL_ENTER_PACE)));
}

// Seconds since a view inside the page opened at t0, never more than the
// page's own (a view that opens with the page enters with it); frozen like
// the page clock for qwl_page_time and the screenshot pass.
float ViewClock(double t0)
{
	if (qwl_page_time.value >= 0 || qwl_autoshot.integer) return PageClock();
	return (float)min(UI_Now() - t0, (double)PageClock());
}

float ArriveIn(float t, float at, float dur)
{
	return EaseOutCubic(Clamp01((t - at) / dur));
}

// The page's frame (header, mode tabs): it runs off the page's arrival only,
// so switching a view inside it leaves it standing still.
float HeaderIn(int i, float step, float dur)
{
	return Stagger(PageClock(), i, step, dur);
}

float PushAlpha(float a) { return Draw_MultiplyOverallAlpha(a); }
void  PopAlpha(float old) { Draw_SetOverallAlpha(old); }

// Embers rising through r from its foot: each at its own pace, swaying as it
// goes, flickering, fading out on the way up; every pass from a new place (and
// a new pace), their passes shuffled, so the whole never repeats. On the
// ambient clock (UI_AnimTime), added light.
#define EMBER_T  7.0f    // each about this long (its own pace) to rise...
#define EMBER_UP 0.85f   // ...this much of r at most
void Draw_Embers(qwl_rect_t r, int n, float a)
{
	float now = (float)UI_AnimTime();
	int i;
	UI_BlendAdd();
	for (i = 0; i < n; i++) {
		float period = EMBER_T * (0.6f + 0.8f * Hash01(i * 7 + 1)), ph = (now + period * Hash01(i * 13 + 2)) / period;
		int pass = (int)floor(ph), h = i * 97 + pass * 31;
		float u = ph - pass, rise = r.h * EMBER_UP * (0.45f + 0.55f * Hash01(h + 3));
		float x = r.x + r.w * Hash01(h + 4) + r.w * 0.03f * (float)sin(now * (0.6f + 0.9f * Hash01(h + 5)) + i) * u;
		float y = r.y + r.h + 8 - rise * u, sz = 2.5f + 4.5f * Hash01(h + 6) * Hash01(h + 6);
		float life = (float)sin(M_PI * u) * (1 - u * 0.6f), flick = 0.7f + 0.3f * (float)sin(now * (9 + 7 * Hash01(h + 7)) + i * 3);
		float k = life * flick * a;
		if (k <= 0.01f) continue;
		UI_PicTint(RCentered(Rect(x, y, 0, 0), sz * 7, sz * 7), "glow-white", QWL_RGB(QWL_HEX_EMBER, 255), 0.35f * k);         // its glow
		UI_PicTint(RCentered(Rect(x, y, 0, 0), sz * 1.6f, sz * 1.6f), "glow-white", QWL_RGB(QWL_HEX_EMBER_HOT, 255), 0.9f * k);   // its spark
	}
	UI_BlendNormal();
}

#version 120

#ezquake-definitions

// QWLeague: the 3D view bent round the frame's warps (qwl_warp.c) — the
// classic renderer's twin of qwl_warp.fragment.glsl (GLC_QWL_Warp). Each pixel
// is drawn from somewhere near it: a lens magnifies round its centre, its edge
// shimmering; a ripple's shell refracts as it runs out; a pinch twists and
// draws the picture in, then lets it go. Every warp is still at its centre and
// its reach's edge, so none has a seam. Pixels no warp reaches are left as they
// were (discarded), as is everything outside the 3D view.

#define WARPS       8      // QWL_WARPS_DRAWN
#define PI          3.14159265

#define RIPPLE_BAND 0.16   // a ripple's shell, as a share of its reach
#define RIPPLE_PEAK 2.33   // 1 / the most x * exp(-x * x) reaches: the shell's shift peaks at its strength
#define PINCH_DRAW  0.5    // how far out a pinch at its tightest draws from, as a share of the distance
#define PINCH_IN    0.6    // a pinch's shape in time: < 1 shuts fast and lets go slow

uniform sampler2D base;
uniform vec4 warpAt[WARPS];    // centre (pixels), reach (pixels), kind (0 lens, 1 ripple, 2 pinch)
uniform vec4 warpHow[WARPS];   // strength, progress 0..1, fade 0..1, seed
uniform int warpCount;
uniform vec4 warpView;         // the 3D view in texture coords: x0, y0, x1, y1
uniform vec2 warpPixels;
uniform float warpTime;

varying vec2 TextureCoord;

// 0 at u = 0 and u = 1, 1 at a third of the way: a warp with no seam.
float Bump(float u)
{
	return 6.75 * u * (1.0 - u) * (1.0 - u);
}

vec2 Turn(vec2 d, float angle)
{
	float c = cos(angle), s = sin(angle);
	return vec2(c * d.x - s * d.y, s * d.x + c * d.y);
}

// The shift (pixels) one warp gives a pixel d from its centre, r = length(d) < its reach.
vec2 Shift(vec2 d, float r, vec4 at, vec4 how)
{
	vec2 dir = d / max(r, 0.001);
	float u = r / at.z;

	if (at.w < 0.5) {   // lens: drawn from nearer the centre, its edge rippling round and round
		float a = atan(d.y, d.x);
		float wave = 0.7 + 0.3 * sin(5.0 * a + 3.1 * warpTime + how.w) * sin(9.0 * u - 4.0 * warpTime);
		float swirl = 0.35 * sin(2.3 * warpTime + how.w + 6.0 * u);
		return -(dir * wave + vec2(-dir.y, dir.x) * swirl) * Bump(u) * how.x * at.z;
	}
	if (at.w < 1.5) {   // ripple: a shell running out, slowing, gone by its end
		float front = 1.0 - (1.0 - how.y) * (1.0 - how.y);
		float g = (u - front) / RIPPLE_BAND;
		float fade = (1.0 - how.y) * (1.0 - how.y);
		return -dir * g * exp(-g * g) * RIPPLE_PEAK * how.x * at.z * fade;
	}
	// pinch: twisted and drawn in, tightest at the centre
	float pull = sin(PI * pow(how.y, PINCH_IN)) * (1.0 - u) * (1.0 - u);
	return Turn(d, how.x * pull) * (1.0 + PINCH_DRAW * pull) - d;
}

void main()
{
	vec2 p = TextureCoord * warpPixels;
	vec2 shift = vec2(0.0);
	bool touched = false;
	int i;

	if (any(lessThan(TextureCoord, warpView.xy)) || any(greaterThan(TextureCoord, warpView.zw))) {
		discard;
	}

	for (i = 0; i < WARPS; i++) {
		vec2 d;
		float r;

		if (i >= warpCount) {
			break;
		}
		d = p - warpAt[i].xy;
		r = length(d);
		if (r < warpAt[i].z) {
			shift += Shift(d, r, warpAt[i], warpHow[i]) * warpHow[i].z;
			touched = true;
		}
	}
	if (!touched) {
		discard;
	}

	gl_FragColor = vec4(texture2D(base, clamp((p + shift) / warpPixels, warpView.xy, warpView.zw)).rgb, 1.0);
}

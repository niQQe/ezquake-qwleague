/*
QWLeague particle effects — see qwl_fx.c.

Immediate mode, like the rest of the UI: a page calls FX_Emit with the same
id every frame it wants an effect, at the spot it draws it. Positions,
speeds and sizes are in units of the emitter's `size` (a badge's width, say),
so one recipe fits any badge and the particles follow the spot as the page
scrolls, slides or grows.

	static const qwl_fx_t embers = { "fx-dot", FX_DISC, 0, 0.4f, ... };
	FX_Emit(HIT_X, &embers, cx, cy, badge_w, 1.0f);
*/
#ifndef QWL_FX_H
#define QWL_FX_H

// Where particles are born, in size units about the emitter's centre.
typedef enum {
	FX_POINT,    // at the centre
	FX_DISC,     // anywhere within r1
	FX_RING,     // between r0 and r1, any angle
	FX_HEX,      // on a pointy-top hexagon's outline, r0..r1 out from it
	FX_LINE,     // along a horizontal line r1 either side of the centre
} qwl_fx_shape_t;

#define FX_OUTWARD 999.0f   // qwl_fx_t.dir: away from the centre, where each was born

typedef struct {
	const char    *sprite;            // gfx/qwl/<sprite>: white art (fx-dot, fx-spark, fx-shard ...)
	qwl_fx_shape_t shape;
	float          r0, r1;            // the shape's radii (see qwl_fx_shape_t)
	float          rate;              // born per second
	int            burst;             // born at once when the emitter appears
	float          life, life_var;    // seconds, +/- var
	float          speed, speed_var;  // size units / second
	float          dir, spread;       // degrees, screen-wise: 270 is up; +/- spread; or FX_OUTWARD
	float          gravity;           // size units / s², down (negative rises)
	float          drag;              // fraction of speed lost per second
	float          size0, size1;      // size units at birth / at death
	float          stretch;           // > 0: drawn along its path, longer by this x speed (sparks)
	float          spin, spin_var;    // degrees / second (unstretched sprites)
	int            col0, col1;        // 0xRRGGBB at birth / at death
	float          alpha;             // at its brightest
	qbool          solid;             // drawn over what's below; otherwise added as light
} qwl_fx_t;

// Steps and draws emitter `id`'s particles at (cx, cy) in canvas units, `size`
// canvas units to the size unit; `alpha` fades the whole effect (births too).
// An emitter not drawn for a moment is dropped with its particles.
void FX_Emit(int id, const qwl_fx_t *fx, float cx, float cy, float size, float alpha);
// The next FX_Emit of `id` also births `n` at once: hover flourishes, unlocks.
void FX_Burst(int id, int n);

// Lightning from (x1, y1) to (x2, y2), canvas units: a jagged arc that
// re-forks 15 times a second, a hot core in a `col` glow, `thick` across.
// `seed` keeps neighbouring bolts from forking alike.
void FX_Bolt(float x1, float y1, float x2, float y2, float thick, int col, float alpha, int seed);

// Lightning along an authored path (canvas units, up to FX_PATH_MAX points):
// the path's shape is kept, its points jittered across it as it crackles.
#define FX_PATH_MAX 64
void FX_BoltPath(const float *px, const float *py, int n, float thick, int col, float alpha, int seed);

#endif

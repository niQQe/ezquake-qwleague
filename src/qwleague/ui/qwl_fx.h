/*
QWLeague particle effects — see qwl_fx.c.

Immediate mode, like the rest of the UI: a page calls UI_FxEmit with the same
id every frame it wants an effect, at the spot it draws it. Positions,
speeds and sizes are in units of the emitter's `size` (a badge's width, say),
so one recipe fits any badge and the particles follow the spot as the page
scrolls, slides or grows.

	static const qwl_fx_t shards = { "fx-tri", UI_FX_HEX, 0.46f, 0.5f, ... };
	UI_FxEmit(FX_BASE, &shards, cx, cy, frame_w, 1.0f);
*/
#ifndef QWL_FX_H
#define QWL_FX_H

// Where particles are born, in size units about the emitter's centre.
typedef enum {
	UI_FX_HEX,   // on a pointy-top hexagon's outline, r0..r1 out from it
	UI_FX_LINE,  // along a horizontal line r1 either side of the centre
} qwl_fx_shape_t;

#define UI_FX_OUTWARD 999.0f   // qwl_fx_t.dir: away from the centre, where each was born

typedef struct {
	const char    *sprite;            // gfx/qwl/<sprite>: white art (fx-tri)
	qwl_fx_shape_t shape;
	float          r0, r1;            // the shape's radii (see qwl_fx_shape_t)
	float          rate;              // born per second
	int            burst;             // born at once when the emitter appears
	float          life, life_var;    // seconds, +/- var
	float          speed, speed_var;  // size units / second
	float          dir, spread;       // degrees, screen-wise: 270 is up; +/- spread; or UI_FX_OUTWARD
	float          gravity;           // size units / s², down (negative rises)
	float          drag;              // fraction of speed lost per second
	float          size0, size1;      // size units at birth / at death
	float          spin, spin_var;    // degrees / second
	int            col0, col1;        // 0xRRGGBB at birth / at death
	float          alpha;             // at its brightest
	qbool          solid;             // drawn over what's below; otherwise added as light
} qwl_fx_t;

// Steps and draws emitter `id`'s particles at (cx, cy) in canvas units, `size`
// canvas units to the size unit; `alpha` fades the whole effect (births too).
// An emitter not drawn for a moment is dropped with its particles.
void UI_FxEmit(int id, const qwl_fx_t *fx, float cx, float cy, float size, float alpha);

#endif

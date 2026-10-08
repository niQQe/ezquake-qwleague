/*
QWLeague particle effects — light that moves: embers, sparks, shards, rings,
lightning (qwl_fx.h has the model).

One pool of particles is shared by every emitter; each particle remembers its
emitter and lives in that emitter's size units, relative to its centre, so
drawing is a scale and an offset. Emitters are found by id; one not drawn
for EMIT_IDLE seconds is reused, and its particles with it. Steps run on the
real clock, clamped, so a stalled frame doesn't throw everything at once.

Light (the default) is drawn additively (UI_BlendAdd): it brightens what's
below and overlapping sparks bloom, which is what makes effects read as
energy rather than as stickers. Sprites turn with UI_PicSpin.
*/
#include "quakedef.h"
#include "qwl_ui.h"
#include "qwl_fx.h"

#define FX_MAX     1024    // particles, all emitters
#define EMIT_MAX   32
#define EMIT_IDLE  0.3     // seconds undrawn before an emitter is dropped
#define STEP_MAX   0.05f   // a frame's step at most (seconds)
#define DEG        0.017453293f

typedef struct {
	float x, y, vx, vy;    // size units, size units / s
	float age, life;
	float rot, spin;       // radians, radians / s
	short em;              // emitter slot; -1 free
	short gen;             // the slot's generation it was born to
} fx_particle_t;

typedef struct {
	int    id;
	short  gen;
	qbool  used;
	double seen;           // curtime last drawn
	float  owed;           // births carried to the next frame
	int    burst;          // births asked for by FX_Burst
} fx_emitter_t;

static fx_particle_t parts[FX_MAX];
static fx_emitter_t  emitters[EMIT_MAX];
static int           part_cursor;
static qbool         pool_ready;
static unsigned int  rng = 0x9e3779b9u;

static float Rand01(void)
{
	rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
	return (rng >> 8) / 16777216.0f;
}

static float RandPM(void) { return Rand01() * 2 - 1; }

// Deterministic, for the bolts: the same seed forks the same way.
static float Hash(unsigned int n)
{
	n = (n ^ 61) ^ (n >> 16); n *= 9; n ^= n >> 4; n *= 0x27d4eb2d; n ^= n >> 15;
	return (n & 0xffffff) / 16777216.0f;
}

static color_t Mix(int a, int b, float u, float alpha)
{
	int r = (int)(((a >> 16) & 255) + ((((b >> 16) & 255) - ((a >> 16) & 255)) * u));
	int g = (int)(((a >> 8) & 255) + ((((b >> 8) & 255) - ((a >> 8) & 255)) * u));
	int bl = (int)((a & 255) + (((b & 255) - (a & 255)) * u));
	return RGBA_TO_COLOR(r, g, bl, (byte)bound(0, (int)(alpha * 255), 255));
}

static fx_emitter_t *EmitterFor(int id, int *slot)
{
	int i, idle = -1;

	if (!pool_ready) {
		for (i = 0; i < FX_MAX; i++) parts[i].em = -1;
		pool_ready = true;
	}
	for (i = 0; i < EMIT_MAX; i++) {
		if (emitters[i].used && emitters[i].id == id) {
			*slot = i;
			return &emitters[i];
		}
		if (idle < 0 && (!emitters[i].used || curtime - emitters[i].seen > EMIT_IDLE)) idle = i;
	}
	if (idle < 0) return NULL;
	emitters[idle].id = id;
	emitters[idle].gen++;          // the old owner's particles are now strays
	emitters[idle].used = true;
	emitters[idle].seen = curtime;
	emitters[idle].owed = 0;
	emitters[idle].burst = -1;     // the recipe's own burst on the first frame
	*slot = idle;
	return &emitters[idle];
}

// Where a newborn starts, in size units.
static void BirthPlace(const qwl_fx_t *fx, float *x, float *y)
{
	float a = Rand01() * 6.2831853f, r;

	switch (fx->shape) {
	case FX_DISC:
		r = fx->r1 * sqrtf(Rand01());
		*x = cosf(a) * r; *y = sinf(a) * r;
		return;
	case FX_RING:
		r = fx->r0 + (fx->r1 - fx->r0) * Rand01();
		*x = cosf(a) * r; *y = sinf(a) * r;
		return;
	case FX_HEX: {
		// a point on one of six edges of a pointy-top hexagon of radius r0,
		// pushed out by up to r1 - r0
		int e = (int)(Rand01() * 6) % 6;
		float a0 = (e * 60 - 90) * DEG, a1 = ((e + 1) * 60 - 90) * DEG, u = Rand01();
		float out = 1 + (fx->r1 - fx->r0) / max(0.001f, fx->r0) * Rand01();
		*x = (cosf(a0) + (cosf(a1) - cosf(a0)) * u) * fx->r0 * out;
		*y = (sinf(a0) + (sinf(a1) - sinf(a0)) * u) * fx->r0 * out;
		return;
	}
	case FX_LINE:
		*x = RandPM() * fx->r1; *y = 0;
		return;
	default:
		*x = *y = 0;
	}
}

static void Birth(const qwl_fx_t *fx, int slot, short gen)
{
	fx_particle_t *p = NULL;
	float dir, speed;
	int i;

	for (i = 0; i < FX_MAX; i++) {
		int k = (part_cursor + i) % FX_MAX;
		fx_particle_t *q = &parts[k];
		if (q->em < 0 || q->gen != emitters[q->em].gen) {
			p = q;
			part_cursor = (k + 1) % FX_MAX;
			break;
		}
	}
	if (!p) return;   // the pool is full: the effect thins rather than stalls

	BirthPlace(fx, &p->x, &p->y);
	dir = fx->dir == FX_OUTWARD ? atan2f(p->y, p->x) : fx->dir * DEG;
	dir += RandPM() * fx->spread * DEG;
	speed = fx->speed + RandPM() * fx->speed_var;
	p->vx = cosf(dir) * speed;
	p->vy = sinf(dir) * speed;
	p->age = 0;
	p->life = max(0.05f, fx->life + RandPM() * fx->life_var);
	p->rot = Rand01() * 6.2831853f;
	p->spin = (fx->spin + RandPM() * fx->spin_var) * DEG;
	p->em = (short)slot;
	p->gen = gen;
}

void FX_Burst(int id, int n)
{
	int slot;
	fx_emitter_t *e = EmitterFor(id, &slot);
	if (e) e->burst = max(e->burst, 0) + n;
}

void FX_Emit(int id, const qwl_fx_t *fx, float cx, float cy, float size, float alpha)
{
	int slot, i, n;
	fx_emitter_t *e = EmitterFor(id, &slot);
	float dt, keep;

	if (!e || size <= 0) return;
	dt = bound(0.0f, (float)(curtime - e->seen), STEP_MAX);
	e->seen = curtime;

	// births: the recipe's burst on appearing, FX_Burst's, then the steady rate
	n = e->burst < 0 ? fx->burst : e->burst;
	e->burst = 0;
	if (alpha > 0.01f) {
		e->owed += fx->rate * dt;
		n += (int)e->owed;
		e->owed -= (int)e->owed;
	}
	while (n-- > 0) Birth(fx, slot, e->gen);

	if (!fx->solid) UI_BlendAdd();
	keep = max(0.0f, 1 - fx->drag * dt);
	for (i = 0; i < FX_MAX; i++) {
		fx_particle_t *p = &parts[i];
		float u, fade, s, x, y;
		color_t c;

		if (p->em != slot || p->gen != e->gen) continue;
		p->age += dt;
		if (p->age >= p->life) {
			p->em = -1;
			continue;
		}
		p->vx *= keep;
		p->vy = p->vy * keep + fx->gravity * dt;
		p->x += p->vx * dt;
		p->y += p->vy * dt;
		p->rot += p->spin * dt;

		u = p->age / p->life;
		fade = min(1.0f, u * 8) * (1 - u);              // a quick swell, a long fade
		s = (fx->size0 + (fx->size1 - fx->size0) * u) * size;
		x = cx + p->x * size;
		y = cy + p->y * size;
		c = Mix(fx->col0, fx->col1, u, fx->alpha * fade * alpha);
		if (fx->stretch > 0) {
			float v = sqrtf(p->vx * p->vx + p->vy * p->vy);
			float len = s + v * fx->stretch * size;
			UI_PicSpin(Rect(x - len / 2, y - s / 2, len, s), fx->sprite, atan2f(p->vy, p->vx), c, 1.0f);
		}
		else {
			UI_PicSpin(Rect(x - s / 2, y - s / 2, s, s), fx->sprite, p->rot, c, 1.0f);
		}
	}
	if (!fx->solid) UI_BlendNormal();
}

// ---------------------------------------------------------------------------
// lightning

#define BOLT_DEPTH 4                       // 2^4 = 16 segments
#define BOLT_PTS   ((1 << BOLT_DEPTH) + 1)

// The arc's points by midpoint displacement: each split pushes the middle
// sideways by up to `jag` of the span, half as much at each finer level.
static void BoltPoints(float x1, float y1, float x2, float y2, float jag, unsigned int seed, float *px, float *py)
{
	int step, i;
	float nx = -(y2 - y1), ny = x2 - x1;   // the side direction, span long

	px[0] = x1; py[0] = y1;
	px[BOLT_PTS - 1] = x2; py[BOLT_PTS - 1] = y2;
	for (step = BOLT_PTS - 1; step > 1; step /= 2, jag *= 0.5f) {
		for (i = 0; i + step < BOLT_PTS; i += step) {
			int m = i + step / 2;
			float off = (Hash(seed + m * 131u + step * 7919u) * 2 - 1) * jag;
			px[m] = (px[i] + px[i + step]) / 2 + nx * off;
			py[m] = (py[i] + py[i + step]) / 2 + ny * off;
		}
	}
}

static void BoltStroke(const float *px, const float *py, int n, float thick, color_t c)
{
	int i;
	for (i = 0; i + 1 < n; i++) {
		float dx = px[i + 1] - px[i], dy = py[i + 1] - py[i];
		float len = sqrtf(dx * dx + dy * dy) + thick;   // overlap: the round ends join
		float mx = (px[i] + px[i + 1]) / 2, my = (py[i] + py[i + 1]) / 2;
		UI_PicSpin(Rect(mx - len / 2, my - thick / 2, len, thick), "fx-bolt", atan2f(dy, dx), c, 1.0f);
	}
}

void FX_BoltPath(const float *px, const float *py, int n, float thick, int col, float alpha, int seed)
{
	float jx[FX_PATH_MAX], jy[FX_PATH_MAX];
	unsigned int s = (unsigned int)seed * 2654435761u + (unsigned int)(curtime * 24);
	int i;

	if (alpha <= 0.01f || n < 2) return;
	n = min(n, FX_PATH_MAX);
	// jagged: each inner point knocked sideways (across its neighbours) by up to
	// most of the stroke's core width, re-rolled 24 times a second
	for (i = 0; i < n; i++) {
		float dx = px[min(i + 1, n - 1)] - px[max(i - 1, 0)], dy = py[min(i + 1, n - 1)] - py[max(i - 1, 0)];
		float len = max(0.001f, sqrtf(dx * dx + dy * dy));
		float off = (i == 0 || i == n - 1) ? 0 : (Hash(s + i * 97u) * 2 - 1) * thick * 0.7f;
		jx[i] = px[i] - dy / len * off;
		jy[i] = py[i] + dx / len * off;
	}
	UI_BlendAdd();
	BoltStroke(jx, jy, n, thick * 4.5f, Mix(col, col, 0, alpha * 0.4f));
	BoltStroke(jx, jy, n, thick * 2, Mix(col, 0xffffff, 0.35f, alpha * 0.6f));
	BoltStroke(jx, jy, n, thick, Mix(col, 0xffffff, 0.85f, alpha));
	UI_BlendNormal();
}

void FX_Bolt(float x1, float y1, float x2, float y2, float thick, int col, float alpha, int seed)
{
	float px[BOLT_PTS], py[BOLT_PTS], fx_[BOLT_PTS], fy[BOLT_PTS];
	unsigned int s = (unsigned int)seed * 2654435761u + (unsigned int)(curtime * 15);
	int at;

	if (alpha <= 0.01f) return;
	BoltPoints(x1, y1, x2, y2, 0.22f, s, px, py);
	// a fork: off a point in the arc's first half, a shorter, thinner arc
	at = 2 + (int)(Hash(s ^ 0x5bd1e995u) * (BOLT_PTS / 2 - 2));
	{
		float dx = x2 - x1, dy = y2 - y1, turn = (Hash(s + 17) * 2 - 1) * 0.9f;
		float ex = px[at] + (dx * cosf(turn) - dy * sinf(turn)) * 0.4f;
		float ey = py[at] + (dx * sinf(turn) + dy * cosf(turn)) * 0.4f;
		BoltPoints(px[at], py[at], ex, ey, 0.3f, s * 3 + 1, fx_, fy);
	}

	UI_BlendAdd();
	BoltStroke(px, py, BOLT_PTS, thick * 4, Mix(col, col, 0, alpha * 0.35f));     // glow
	BoltStroke(fx_, fy, BOLT_PTS, thick * 2.5f, Mix(col, col, 0, alpha * 0.25f));
	BoltStroke(px, py, BOLT_PTS, thick, Mix(col, 0xffffff, 0.7f, alpha));            // white-hot core
	BoltStroke(fx_, fy, BOLT_PTS, thick * 0.6f, Mix(col, 0xffffff, 0.5f, alpha * 0.7f));
	UI_BlendNormal();
}

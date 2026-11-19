/*
QWLeague screen — the ground every page stands on.

Overwatch's menu room, as measured off its screens, in greys (each of their
blues at its own brightness): large flat triangles, sharp-edged and
borderless — four steps from near black up to a dark grey, no two alike side
by side (they'd melt into one shape) — and the light laid over the whole of
it as theirs is: the cells lighter towards the top and darker towards the
foot, and a lighter grey glowing in from the left and right edges, smooth
across the cells' seams, the middle left dark behind the content. A page
with a colour of its own (qwl_page_t.ground: PLAY the picked mode's, a clan
its kit's) has it in a
scattering of the cells — those whose own random number beats their three
neighbours': spread evenly, never two side by side — the rest of the ground
as ever. As you arrive at a page (or its colour changes) the ground is built
from both sides to the middle — cell after cell, the outermost first, each
growing from its centre to its size as it comes up from the dark into its
tone (the new page's), quick and then settling, the two sides meeting in the
middle; settled, each one breathes on its own, a touch lighter and
darker, out of step with its neighbours. A cell is a picture (facet-up /
facet-down, white, tinted; tools/qwl_assets.py).

A page may turn its ground into a lit stage as something arrives on it
(qwl_page_t.stage: PLAY as the warrior teleports in), after Overwatch's play
screen: the room cross-fading into an even grey haze, a step brighter, with
small cells over the top of it, their edges soft as though seen through it
(facet-soft-*), fading out gently into the haze most of the way down.

And the match's backdrop, in the ground's place while a view asks for it
(Backdrop_Match: the lobby, a match's room) or drawn by a view itself (the
series over's). One of the screen's shared helpers (qwl_menu_helpers.h): it
draws with the UI and the helpers only, so the match flow uses it too.
*/

#include "qwl_menu.h"

#define GR_SIDE    0.52f   // a cell's side, in screen heights (theirs: about half the screen)
#define GR_MAT_SPREAD 0.14f // arriving: the cells built in from both sides to the middle — the outermost at once, the middle's this much later...
#define GR_MAT     0.07f   // ...each built over this long (quint out: quick, then settling)...
#define GR_BUILD_SC 0.50f  // ...from this much of its size (grown from its centre)...
#define GR_MAT_DARK 0.50f  // ...from this bright (of its tone; the page it's leaving's)
#define GR_GONE    1.0f    // not drawn this long (a match, a cut scene): it arrives again
#define GR_BREATH  0.12f   // settled: each this much lighter and darker, on its own...
#define GR_BREATH_W 0.30f  // ...at about this pace (radians a second), give or take half
#define GR_COLOUR_Y  1.35f         // a page's own colour (in a scattering of the cells): each this much brighter than the grey it stands in for...
#define GR_MUTE      0.35f         // ...greyed this much (its own hue kept, quieter)
#define GR_EDGE_LIFT 0.20f         // a cell's step this much more out at the sides than in the middle
#define GR_TONE_K    0.70f         // a cell's tone: its own step this much of the way from deepest to lightest...
#define GR_TOP_K     1.10f         // ...and up to this much more the nearer the top it is (past the lightest: the cells up there light, down at the foot dark)
#define GR_GLOW_W    0.28f         // the edges' light: in this far from each side (of the width)...
#define GR_GLOW      0.88f         // ...this strong at the side (over the cells), falling off smoothly (ramp-x)
#define GR_BUILD_OUT 0.92f         // arriving: a cell's start by how far out it is (the rest, GR_BUILD_JIT, its own)...
#define GR_BUILD_JIT 0.08f
#define GR_BREATH_2  2.37f         // ...settled: its breath two waves, the second this much quicker...
#define GR_BREATH_MIX 0.65f        // ...the first this much of it
#define GR_CY        0.45f         // the lattice centred this far down the screen
#define GR_STAGE_SIDE 0.13f        // the lit stage: its cells' side, in screen heights (small: many of them), fading into its haze (QWL_HEX_GROUND_HAZE)...
#define GR_STAGE_VAR 0.42f         // ...a cell up to this much lighter or darker than the haze (at the top)...
#define GR_STAGE_TOP 0.25f         // ...all of them this much lighter, the higher up...
#define GR_STAGE_FADE 0.65f        // ...the pattern gone into the haze by here (of the height), easing out all the way, from...
#define GR_STAGE_CLEAR 0.05f       // ...here
#define GR_STAGE_HOLD 0.85f        // ...all of it near the top till this much of the way, then easing away
#define FACET_SOFT_PAD 0.12f       // (facet-soft-*: the triangle this much of its width in from each side; tools/qwl_assets.py)
#define GR_MAX_COLS  64            // the lattice's reach either side, across (an ultrawide's ~12)
#define GR_TONES     4             // a cell's steps (four: a cell meets two already toned, one's always left)
#define GR_CACHE     2048          // the cells a ground (or a stage) holds on screen at most: past the lattice's reach (GR_MAX_COLS)

// What each of a cell's random numbers (GR_Hash's k) is for.
enum { GR_SEED_TONE = 5, GR_SEED_BREATH_A = 11, GR_SEED_BREATH_B = 13, GR_SEED_BUILD = 17, GR_SEED_COLOUR = 29, GR_SEED_STAGE = 41 };

// A cell's step from the deepest towards the lightest: tone 0..3.
static const float gr_step[GR_TONES] = { 0.0f, 0.38f, 0.68f, 1.0f };

// A cell's random number for `k` (0..1): its place mixed through MurmurHash3's
// finalizer, so neighbours' don't fall into a pattern. `up`: which of the two
// cells at (i, j).
static float GR_Hash(int i, int j, int up, int k)
{
	unsigned h = (unsigned)i * 0x8da6b343u ^ (unsigned)j * 0xd8163841u ^ (unsigned)(k * 2 + up) * 0xcb1ab31fu;
	h ^= h >> 16; h *= 0x85ebca6bu; h ^= h >> 13; h *= 0xc2b2ae35u; h ^= h >> 16;
	return (h & 0xffff) / 65535.0f;
}

// Whether cell (i, j, up) is one of the coloured scattering: its random
// number over its three neighbours' (a ▲ meets the ▼ either side of it and
// the one under it; a ▼ the ▲ either side and the one over it).
static qbool GR_Coloured(int i, int j, int up)
{
	float r = GR_Hash(i, j, up, GR_SEED_COLOUR);
	if (up) return r > GR_Hash(i - 1, j, 0, GR_SEED_COLOUR) && r > GR_Hash(i, j, 0, GR_SEED_COLOUR) && r > GR_Hash(i, j + 1, 0, GR_SEED_COLOUR);
	return r > GR_Hash(i, j, 1, GR_SEED_COLOUR) && r > GR_Hash(i + 1, j, 1, GR_SEED_COLOUR) && r > GR_Hash(i, j - 1, 1, GR_SEED_COLOUR);
}

// The tone a cell takes by its own random number (r), or, where that's a
// neighbour's (`a`, `b`: -1 none), the next one along that's neither.
static int GR_Tone(float r, int a, int b)
{
	int tone = min(GR_TONES - 1, (int)(r * GR_TONES)), i;
	for (i = 0; i < GR_TONES; i++) {
		int t = (tone + i) % GR_TONES;
		if (t != a && t != b) return t;
	}
	return tone;
}

// A colour from its channels (0..255 floats) scaled `k` times as far from
// `from`'s, opaque.
static color_t GR_Scale(const float c[3], color_t from, float k)
{
	byte b[4], o[4];
	int i;
	COLOR_TO_RGBA(from, b);
	for (i = 0; i < 3; i++) o[i] = (byte)bound(0, b[i] + (c[i] - b[i]) * k, 255);
	return RGBA_TO_COLOR(o[0], o[1], o[2], 255);
}

// A colour's brightness (its channels, 0..255): Rec. 709's luma.
static float GR_Luma(float r, float g, float b)
{
	return 0.2126f * r + 0.7152f * g + 0.0722f * b;
}

// Cell (i, j, up) of the triangle lattice of `side` round (cx, cy) — rows
// stepping half a side across, ▲ and ▼ in turn along each: its box, and in
// *gx, *gy its centre.
static qwl_rect_t GR_Lattice(float cx, float cy, float side, int i, int j, int up, float *gx, float *gy)
{
	float h = side * TRI_H;
	qwl_rect_t r = Rect(cx - j * side * 0.5f + i * side + (up ? 0 : side * 0.5f), cy + j * h, side, h);
	*gx = r.x + side / 2;
	*gy = r.y + h * (up ? 2.0f / 3 : 1.0f / 3);
	return r;
}

// A cell's colour, mixed here and drawn opaque (so where neighbours overlap a
// hair at their seams it can't show): `v` of the way from the deepest grey to
// the lightest; a coloured one (`hue`, else 0) the page's colour instead, brought
// to GR_COLOUR_Y times that grey's brightness and greyed by GR_MUTE; then `k`
// times as far from the black.
static color_t GR_Cell(float v, color_t hue, float k)
{
	byte d[4], m[4], u[4];
	float c[3];
	int i;
	COLOR_TO_RGBA(QWL_RGB(QWL_HEX_GROUND_DEEP, 255), d);
	COLOR_TO_RGBA(QWL_RGB(QWL_HEX_GROUND_MID, 255), m);
	for (i = 0; i < 3; i++) c[i] = d[i] + (m[i] - d[i]) * v;
	if (hue) {
		float y = GR_Luma(c[0], c[1], c[2]) * GR_COLOUR_Y, f, hy;
		COLOR_TO_RGBA(hue, u);
		hy = GR_Luma(u[0], u[1], u[2]);
		f = y / max(1.0f, hy);
		for (i = 0; i < 3; i++) c[i] = y + (min(255.0f, u[i] * f) - y) * (1 - GR_MUTE);
	}
	return GR_Scale(c, QWL_RGB(QWL_HEX_GROUND_SEAM, 255), k);
}

// The cells as a call draws them, worked out once: they're a function of the
// call's look, the clock and the canvas alone, and a frame draws the ground
// a score of times (the backdrop, the bars' bands, each strip of a fade),
// each cut to its own stretch. A call with the same as the last draws these.
typedef struct { qwl_rect_t r; color_t c; qbool up; } gr_cell_t;
typedef struct {
	qbool  valid;
	float  t, s, cw, ch;           // what they were worked out for...
	double now;
	color_t hue, was;
	int    n;                      // ...and them, in the order they're drawn
	gr_cell_t cells[GR_CACHE];
} gr_cells_t;
TRANSIENT static gr_cells_t gr_room;      // the ground's
TRANSIENT static gr_cells_t gr_stage;     // the lit stage's

// Whether C holds what's asked for; if not, it's emptied to take it.
static qbool GR_Cached(gr_cells_t *C, float t, color_t hue, color_t was, double now)
{
	if (C->valid && C->t == t && C->hue == hue && C->was == was && C->now == now
	    && C->s == qwl_ui.s && C->cw == CW && C->ch == CH) return true;
	C->valid = true;
	C->t = t; C->hue = hue; C->was = was; C->now = now;
	C->s = qwl_ui.s; C->cw = CW; C->ch = CH;
	C->n = 0;
	return false;
}

static void GR_Keep(gr_cells_t *C, qwl_rect_t r, color_t c, qbool up)
{
	if (C->n >= GR_CACHE) {
		QWL_TableFull("ground cells on screen (GR_CACHE)", GR_CACHE);
		return;
	}
	C->cells[C->n].r = r;
	C->cells[C->n].c = c;
	C->cells[C->n].up = up;
	C->n++;
}

// The room's lattice as GR_Room lays it: a cell's side and height, the
// middle, the overlap at its edges, the build's moment t, the breath's clock,
// the look it's going into (hue) and leaving (was).
typedef struct { float side, h, cx, cy, sc, t, now; color_t hue, was; } gr_lay_t;

// A cell of the lattice: its column and row, ▲ (up) or ▼, its tone.
typedef struct { int i, j, up, tone; } gr_at_t;

// A cell's own slow breath (e: how built it is), never in step with a
// neighbour's: what it adds to its lift.
static float GR_Breath(const gr_at_t *at, float now, float e)
{
	float a = GR_Hash(at->i, at->j, at->up, GR_SEED_BREATH_A), b = GR_Hash(at->i, at->j, at->up, GR_SEED_BREATH_B);
	float pace = GR_BREATH_W * (0.5f + a);
	return e * GR_BREATH * (GR_BREATH_MIX * (float)sin(now * pace + b * 6.283f)
	                        + (1 - GR_BREATH_MIX) * (float)sin(now * pace * GR_BREATH_2 + a * 6.283f));
}

// One cell kept (on the screen and built yet; else nothing): built from the
// middle out, lighter towards the top and a touch brighter at the sides,
// coming up out of the dark into its tone, in the look it's going into
// (blended from the one it's leaving while it builds), grown from its centre.
static void GR_Facet(gr_cells_t *C, const gr_lay_t *L, const gr_at_t *at)
{
	float gx, gy, out, q, e, lift, v, g;
	qwl_rect_t r = GR_Lattice(L->cx, L->cy, L->side, at->i, at->j, at->up, &gx, &gy);
	qbool coloured;
	color_t c;
	if (r.x > CW || r.x + r.w < 0 || r.y > CH || r.y + r.h < 0) return;
	out = Clamp01((float)fabs(gx - L->cx) / (CW / 2));   // how far out to its side (0 the middle, 1 the edge)
	q = Clamp01((L->t - GR_MAT_SPREAD * (GR_BUILD_OUT * (1 - out) + GR_BUILD_JIT * GR_Hash(at->i, at->j, at->up, GR_SEED_BUILD))) / GR_MAT);
	if (q <= 0) return;   // not built yet: the black under it
	e = EaseOutQuint(q);
	coloured = (L->hue || L->was) && GR_Coloured(at->i, at->j, at->up);
	v = (GR_TONE_K * gr_step[at->tone] + GR_TOP_K * Clamp01(1 - gy / CH)) * (1 - GR_EDGE_LIFT + GR_EDGE_LIFT * out);
	lift = GR_MAT_DARK + (1 - GR_MAT_DARK) * e + GR_Breath(at, L->now, e);   // materializing: dark, coming up into its tone
	c = GR_Cell(v, coloured ? L->hue : 0, lift);
	if (e < 1) c = ColorMix(GR_Cell(v, coloured ? L->was : 0, lift), c, e);
	g = L->sc * (GR_BUILD_SC + (1 - GR_BUILD_SC) * e);   // arriving: built, grown from its centre to its size
	GR_Keep(C, Rect(gx - L->side * g / 2, gy - (gy - r.y) * g, L->side * g, L->h * g), c, at->up);
}

// The room's cells: `t` seconds since it arrived, each cell materializing at
// its own moment out of the dark of the look it's leaving (`was`) into
// `hue`'s (either 0: no colour of its own, the greys only); settled,
// breathing.
static void GR_Room(gr_cells_t *C, float t, color_t hue, color_t was)
{
	int above[2 * GR_MAX_COLS + 1], row[2 * GR_MAX_COLS + 1];   // the last row's ▲ tones, this row's
	gr_lay_t L;
	double anim = UI_AnimTime();
	int rows, cols, i;
	gr_at_t at;

	if (GR_Cached(C, t, hue, was, anim)) return;
	L.side = CH * GR_SIDE;
	L.h = L.side * TRI_H;
	L.cx = CW / 2;
	L.cy = CH * GR_CY;
	L.sc = 1 + 3.0f / (qwl_ui.s * L.side);   // a cell a screen pixel or so past each edge, so neighbours meet without a gap
	L.t = t;
	L.now = (float)anim;
	L.hue = hue;
	L.was = was;
	rows = (int)(CH / L.h / 2) + 2;
	cols = min(GR_MAX_COLS, (int)(CW / L.side / 2) + rows + 2);
	for (i = 0; i <= 2 * cols; i++) above[i] = -1;
	for (at.j = -rows; at.j <= rows; at.j++) {
		int left = -1;
		for (at.i = -cols; at.i <= cols; at.i++) {
			for (at.up = 1; at.up >= 0; at.up--) {   // along the row: ▲ then ▼, each beside the last; a ▼ under the ▲ above it
				at.tone = left = GR_Tone(GR_Hash(at.i, at.j, at.up, GR_SEED_TONE), left, at.up ? -1 : above[at.i + cols]);
				if (at.up) row[at.i + cols] = at.tone;
				GR_Facet(C, &L, &at);
			}
		}
		memcpy(above, row, sizeof(above));
	}
}

// The ground, k of it shown (its cells: GR_Room, each drawn only where the
// clip lets it show: UI_PicTint culls the rest at once), then the light at the
// sides. The black under the cells first (what shows at their seams), unless
// it's laid `over` content, where it would only darken it.
static void Draw_Cells(float k, float t, color_t hue, color_t was, qbool over)
{
	gr_cells_t *C = &gr_room;
	int i;
	if (!over) UI_Fill(Rect(0, 0, CW, CH), QWL_RGB(QWL_HEX_GROUND_SEAM, (int)(255 * k)));
	GR_Room(C, t, hue, was);
	for (i = 0; i < C->n; i++) UI_PicTint(C->cells[i].r, C->cells[i].up ? "facet-up" : "facet-down", C->cells[i].c, k);
	// the light: the lighter grey glowing in from either side, over the cells' seams
	UI_PicTint(Rect(0, 0, CW * GR_GLOW_W, CH), "ramp-x-r", QWL_RGB(QWL_HEX_GROUND_GLOW, 255), k * GR_GLOW);
	UI_PicTint(Rect(CW * (1 - GR_GLOW_W), 0, CW * GR_GLOW_W, CH), "ramp-x", QWL_RGB(QWL_HEX_GROUND_GLOW, 255), k * GR_GLOW);
}

// The lit stage's small soft cells along the top, each fading into the haze
// the further down it is (the canvas alone decides them: worked out once).
static void GR_Stage(gr_cells_t *C)
{
	static const float step[GR_TONES] = { -1.0f, -0.33f, 0.33f, 1.0f };
	float side = CH * GR_STAGE_SIDE, h = side * TRI_H, pad = side * FACET_SOFT_PAD, fade_y = CH * GR_STAGE_FADE;
	int rows = (int)(fade_y / h) + 2, cols = (int)(CW / side / 2) + rows + 2, i, j, up;
	float z[3];
	byte hz[4];
	if (GR_Cached(C, 0, 0, 0, 0)) return;
	COLOR_TO_RGBA(QWL_RGB(QWL_HEX_GROUND_HAZE, 255), hz);
	for (i = 0; i < 3; i++) z[i] = hz[i];
	for (j = -1; j <= rows; j++) {   // (only the rows over where it's faded out: the haze is all there is below)
		for (i = -cols; i <= cols; i++) {
			for (up = 1; up >= 0; up--) {
				float gx, gy, f, k;
				qwl_rect_t r = GR_Lattice(CW / 2, 0, side, i, j, up, &gx, &gy);
				int tone = GR_Tone(GR_Hash(i, j, up, GR_SEED_STAGE), -1, -1);
				f = 1 - Clamp01((gy / CH - GR_STAGE_CLEAR) / (GR_STAGE_FADE - GR_STAGE_CLEAR));
				if (f <= 0 || r.x > CW || r.x + side < 0) continue;
				f = Clamp01(f / GR_STAGE_HOLD);
				f = f * f * (3 - 2 * f);
				k = 1 + (GR_STAGE_VAR * step[tone] + GR_STAGE_TOP * (1 - gy / fade_y)) * f;   // its tone, fading to the haze's further down
				GR_Keep(C, Rect(r.x - pad, r.y - pad, side + 2 * pad, h + 2 * pad), GR_Scale(z, COL_BLACK, k), up);
			}
		}
	}
}

// The lit stage over the room, `a` of it (0..1): the haze, then its cells.
static void Draw_Stage(float a)
{
	int i;
	if (a <= 0.003f) return;   // (gone: none of it, not the haze's fill)
	UI_Fill(Rect(0, 0, CW, CH), QWL_RGB(QWL_HEX_GROUND_HAZE, (int)(255 * a)));
	GR_Stage(&gr_stage);
	for (i = 0; i < gr_stage.n; i++) UI_PicTint(gr_stage.cells[i].r, gr_stage.cells[i].up ? "facet-soft-up" : "facet-soft-down", gr_stage.cells[i].c, a);
}

typedef struct {
	double arrived;        // when it last arrived: the page (or its colour) changed, or it's back
	double drawn;          // when it was last drawn (gone long enough: it arrives again)
	color_t hue, was;      // the page's colour, and the one it's coming up out of (0: none of its own)
	int scene;             // which page it's for
	float stage;           // how much of it is the page's lit stage (0..1)
} gr_state_t;
TRANSIENT static gr_state_t ground;

// Once a frame, before it's drawn: the page it's under (`scene`: its tab), its
// own colour (`hue`, in a scattering of the cells; 0 none) and how much of it
// is a lit stage (`stage`, 0..1). The page or its colour changing, or back
// after a while away, it arrives again.
void Ground_Update(int scene, color_t hue, float stage)
{
	double now = UI_Now();
	if (now - ground.drawn > GR_GONE) {
		ground.arrived = now;
		ground.was = hue;
	}
	else if (scene != ground.scene || hue != ground.hue) {
		ground.arrived = now;
		ground.was = ground.hue;
	}
	ground.scene = scene;
	ground.hue = hue;
	ground.stage = stage;
	ground.drawn = now;
}

// The ground, all of it (Draw_Backdrop; again in the bars' bands). `over`:
// laid faded over content (no black under its cells).
void Ground_Draw(qbool over)
{
	Draw_Cells(1.0f, (float)(UI_Now() - ground.arrived), ground.hue, ground.was, over);
	Draw_Stage(ground.stage);
}

// The greys alone, as a page's ground has them (no colour of its own),
// under no page (VICTORY / DEFEAT's sting), k of it, t seconds into its
// arrival: built in from the sides, then breathing.
void Ground_DrawGreys(float k, float t)
{
	Draw_Cells(k, t, 0, 0, false);
}

// The match's backdrop: after Overwatch's rank screen, a gradient dark at the
// top, lighter down, its sides lit (summary-ground), and the QWL mark huge
// and faint over it, cut by the screen's edges, settling in from a little
// bigger. In place of the ground while a view asks for it (Backdrop_Match).
#define BD_LOGO_H     2.6f    // the mark this tall (of the height), its middle this far down, this strong...
#define BD_LOGO_Y     0.5f
#define BD_LOGO_A     0.015f
#define BD_LOGO_FROM  1.12f   // ...settling in from this much bigger
#define BD_LOGO_ASPECT (52.0f / 58.0f)   // (logo-big: the mark's width over its height, tools/qwl_assets.py)
#define BD_MATCH_T    0.6f    // asked for, it comes in over the ground over this

TRANSIENT static int    bd_match_frame = -10;   // the frame a view last asked for the match's backdrop...
TRANSIENT static double bd_match_since;         // ...asking since (UI_Now)

void Draw_MatchBackdrop(float k)
{
	float e = EaseOutCubic(k), h = CH * BD_LOGO_H * (BD_LOGO_FROM + (1 - BD_LOGO_FROM) * e), w = h * BD_LOGO_ASPECT;
	if (k <= 0) return;
	UI_Pic(Rect(0, 0, CW, CH), "summary-ground", k);
	UI_PicTint(Rect((CW - w) / 2, CH * BD_LOGO_Y - h / 2, w, h), "logo-big", COL_FG, BD_LOGO_A * k);
}

void Backdrop_Match(void)
{
	if (cls.framecount - bd_match_frame > 1) bd_match_since = UI_Now();
	bd_match_frame = cls.framecount;
}

// The match's backdrop, as much of it as is asked for: asked for last frame,
// coming in since it was first asked; not, none (the ground straight back).
void Draw_MatchBackdropAsked(void)
{
	float k = cls.framecount - bd_match_frame > 1 ? 0 : ArriveIn((float)(UI_Now() - bd_match_since), 0, BD_MATCH_T);
	Draw_MatchBackdrop(k);
}

/*
QWLeague match — the light the flow's views are lit with: a side's colour
along its edge of the screen (a glare, or the hex frames' column laid along
it), the blast the intro's VS and a series' score are born of, the map just
played under it all; a tournament's name lit as a match's title.
*/

#include "qwl_match_internal.h"

// A side's edge (MatchFx_SideEdge): a glare of its colour along it, this wide, this strong...
#define FX_GLARE_W         130
#define FX_GLARE_A         0.05f
#define FX_EDGE_REACH      95         // ...and off it a light reaching in this far at most...
#define FX_EDGE_A          0.018f     // ...each slice of it this strong (they add up)...
#define FX_EDGE_SLICE      48         // ...each this tall...
#define FX_EDGE_STEP       8          // ...one every this far down; over it beams, spread down it...
#define FX_EDGE_BEAMS      14
#define FX_EDGE_BEAM_H     210        // ...each about this tall...
#define FX_EDGE_BEAM_REACH 105        // ...reaching in this far at most...
#define FX_EDGE_BEAM_A     0.1f       // ...this strong at most...
#define FX_EDGE_DRIFT      70         // ...drifting up and down this far
#define FX_JET_T           0.32f      // the blast (MatchFx_Blast; its colours COL_BLAST_*): its jet shooting up off the screen over this...
#define FX_SPARKS          40         // ...sparks flung up with it
#define FX_BEAMS_A         0.55f      // the hex frames' column along an edge (MatchFx_EdgeLight): its beams this strong, its shine this...
#define FX_SHINE_A         0.45f
#define FX_EDGE_GLARE      0.12f      // ...a glare along it this strong
#define TT_BLADE_T         0.25f      // a tournament's title (MatchFx_TourTitle): a blade of light drawn across it over this...
#define TT_OPEN_AT         0.22f      // ...opening from this long in into its words...
#define TT_OPEN_T          0.32f      // ...over this...
#define TT_COOL_T          0.8f       // ...white-hot as they come, cooling over this
#define TT_STRIPS          28         // their face: white at the top, paling to the tournament's colour at the foot, in this many strips...
#define TT_TOP_TINT        0.1f       // ...the top this much of it (a shine's white shows on it), the foot this much more
#define TT_FOOT_TINT       0.34f
#define TT_GLOW_RINGS      5          // their glow: copies of them added round them in its colour, in rings (tt_rings)...
#define TT_GLOW_DIRS       12         // ...this many to a ring...
#define TT_GLOW_A          0.028f     // ...each this strong, breathing
#define TT_SMALL_TRACK     0.55f      // the small words above: tracked this wide, closing in from this much wider
#define TT_SMALL_IN        0.9f
#define TT_SHINE_SLOT      4.5f       // then a shine through them: one in each stretch this long...
#define TT_SHINE_JIT       2.0f       // ...somewhere in its first this much (shuffled: never a beat)...
#define TT_SHINE_T         0.9f       // ...crossing them in this long...
#define TT_SHINE_W         0.7f       // ...this many of their height wide, leaning this much across its height
#define TT_SHINE_LEAN      0.55f
#define TT_STROBE_REACH    1.5f       // a strobe off the screen's left edge behind them (edgelive-white: the hex frames' light laid
                                      // along it, its beams dying out on the way): reaching this many of their width past their left
                                      // (the beams then end about their end), this many of their height tall...
#define TT_STROBE_H        1.3f
#define TT_STROBE_FADE     0.25f      // ...fading in over this much of its height from its top and its foot (in slices)...
#define TT_STROBE_SLICES   20
#define TT_STROBE_IN       0.45f      // ...shooting out over this as they open...
#define TT_STROBE_BEAMS_A  0.6f       // ...its beams this strong, its shine (paled) this
#define TT_STROBE_SHINE_A  0.5f

// Light added over the screen, its colour, this strong (UI_BlendAdd's).
void MatchFx_Light(float x, float y, float w, float h, const char *pic, color_t c, float a)
{
	if (a > 0.003f) UI_PicTint(RCentered(Rect(x, y, 0, 0), w, h), pic, c, min(a, 1.0f));
}

// A blast (the intro's, VS born of it), m seconds in, at x, y, sized by sz
// (the intro's: the screen's height): a point of light erupting — a flash,
// a ring of light going out, a jet of light shooting up, sparks flung up with
// it — and gone in about 0.6 s. Light added over the screen.
void MatchFx_Blast(float cx, float cy, float m, float sz)
{
	// the point, erupting: a flash, rays, a ring of light going out; the blast going up —
	// a jet of light shooting up off the screen, its tail after it, sparks flung up with it
	float pt = Clamp01((m - 0.05f) / 0.06f) * (1 - Clamp01((m - 0.12f) / 0.05f));
	float burst = m < 0.1f ? 0 : m < 0.17f ? EaseOutCubic((m - 0.1f) / 0.07f) : 1 - EaseInOutCubic(Clamp01((m - 0.17f) / 0.3f));
	float ring = Clamp01((m - 0.1f) / 0.5f), rd = sz * 2.1f * EaseOutCubic(ring);
	float head = cy - sz * 0.75f * EaseOutCubic(Clamp01((m - 0.1f) / FX_JET_T));      // the jet's top, off the screen...
	float tail = cy - sz * 0.75f * EaseInCubic(Clamp01((m - 0.16f) / FX_JET_T));      // ...and its foot after it
	float jet = Clamp01((m - 0.1f) / 0.03f) * (1 - Clamp01((m - 0.16f - FX_JET_T * 0.6f) / (FX_JET_T * 0.4f)));
	int i;
	UI_BlendAdd();
	MatchFx_Light(cx, cy, sz * 0.083f, sz * 0.083f, "glow-white", COL_WHITE, pt);
	MatchFx_Light(cx, cy, sz * 1.15f, sz * 1.05f, "glow-white", COL_BLAST_FLASH, burst * 1.2f);
	MatchFx_Light(cx, cy, sz * 0.55f, sz * 0.5f, "glow-white", COL_WHITE, burst);
	MatchFx_Light(cx, cy, sz * 1.9f, sz * 1.3f, "fuse-flare", COL_BLAST_FLARE, burst * 0.95f);
	if (ring > 0 && ring < 1) MatchFx_Light(cx, cy, rd, rd, "ring-soft", COL_BLAST_RING, (1 - ring) * (1 - ring) * 0.7f);
	if (tail - head > 2) {
		float h = tail - head;
		UI_PicTint(Rect(cx - sz * 0.042f * (1 + burst), head, sz * 0.083f * (1 + burst), h), "light-band", COL_BLAST_JET, min(1.0f, jet * 0.8f));
		UI_PicTint(Rect(cx - sz * 0.008f, head, sz * 0.017f, h), "light-band", COL_WHITE, min(1.0f, jet));
	}
	for (i = 0; i < FX_SPARKS; i++) {   // flung up with it, slowing, falling back a little, going out
		float born = 0.1f + 0.08f * Hash01(i * 3), life = 0.45f + 0.35f * Hash01(i * 5), u = (m - born) / life;
		float vx = (Hash01(i * 7) - 0.5f) * sz * 0.62f, vy = -sz * (0.7f + 1.0f * Hash01(i * 11)), tt = u * life;
		float sx = cx + vx * tt, sy = cy + vy * tt + 0.5f * sz * 1.6f * tt * tt, d = (4 + 8 * Hash01(i * 13)) * sz / 1080;
		if (u <= 0 || u >= 1) continue;
		MatchFx_Light(sx, sy, d, d * 3, "glow-white", u < 0.3f ? COL_WHITE : COL_BLAST_SPARK, (1 - u) * 0.95f);
	}
	UI_BlendNormal();
}

// A screen edge's light, in its side's colour (theirs: the right), after the
// hex frames' pillars: a faint glare along the edge; off it a soft light
// reaching in, its reach a smooth wave along the edge that rolls slowly (thin
// slices of a beam close enough to blend); over that, beams drifting slowly
// up and down, each growing and dying back on its own slow beat, tall enough
// to run into their neighbours, so it moves but is never jagged.
void MatchFx_SideEdge(qbool right, float e)
{
	color_t c = Match_SideColor(right);
	float now = (float)UI_AnimTime(), ph = right ? 2.1f : 0, y;
	int i, sd = right ? 101 : 0;
	UI_BlendAdd();
	UI_PicTint(Rect(right ? CW - FX_GLARE_W : 0, 0, FX_GLARE_W, CH), right ? "edge-glare-r" : "edge-glare", c, FX_GLARE_A * e);
	for (y = -FX_EDGE_SLICE; y < CH + FX_EDGE_SLICE; y += FX_EDGE_STEP) {
		float w = 0.5f * (float)sin(y * 0.0045f + now * 0.21f + ph) + 0.3f * (float)sin(y * 0.0110f - now * 0.13f + ph * 2)
		        + 0.2f * (float)sin(y * 0.0190f + now * 0.29f + ph * 3);   // -1..1
		float reach = FX_EDGE_REACH * (0.68f + 0.32f * w);
		UI_PicTint(Rect(right ? CW - reach : 0, y - FX_EDGE_SLICE / 2, reach, FX_EDGE_SLICE), right ? "edge-beam-r" : "edge-beam", c,
		           FX_EDGE_A * (0.8f + 0.2f * w) * e);
	}
	for (i = 0; i < FX_EDGE_BEAMS; i++) {
		float drift = FX_EDGE_DRIFT * (float)sin(now * (0.14f + 0.18f * Hash01(sd + i * 41)) + 6.28f * Hash01(sd + i * 43));
		float by = CH * (i + 0.5f + 0.6f * (Hash01(sd + i * 3) - 0.5f)) / FX_EDGE_BEAMS + drift, hgt = FX_EDGE_BEAM_H * (0.8f + 0.4f * Hash01(sd + i * 5));
		float f1 = 0.3f + 0.5f * Hash01(sd + i * 11), f2 = 0.7f + 1.1f * Hash01(sd + i * 13), bph = 6.28f * Hash01(sd + i * 17);
		float on = 0.5f + 0.5f * (float)sin(now * f1 + bph) * (float)sin(now * f2 * 0.37f + bph * 2);
		float reach = FX_EDGE_BEAM_REACH * (0.65f + 0.35f * Hash01(sd + i * 19)) * (0.62f + 0.38f * on);   // each its own length, swelling and ebbing
		UI_PicTint(Rect(right ? CW - reach : 0, by - hgt / 2, reach, hgt), right ? "edge-beam-r" : "edge-beam", c, FX_EDGE_BEAM_A * (0.35f + 0.65f * on) * e);
	}
	UI_BlendNormal();
}

// A side's light on its edge of the screen, after the hex frames' column
// laid along it (qwl_assets.py's edgelive): beams standing on the edge and
// reaching in, the side's colour paling to white, swelling and dimming on
// their own (a 4 s loop); thin white ones and washes coming and going over
// them (7 s: the two repeat together only every 28 s); a faint glare along
// the edge. k: its strength.
void MatchFx_EdgeLight(qbool right, float reach, float k)
{
	const char *sd = right ? "them" : "us", *r = right ? "-r" : "";
	float w = CW * reach;
	qwl_rect_t box = Rect(right ? CW - w : 0, 0, w, CH);
	UI_BlendAdd();
	UI_PicTint(Rect(right ? CW - w * 0.5f : 0, 0, w * 0.5f, CH), right ? "edge-glare-r" : "edge-glare",
	           Match_SideColor(right), FX_EDGE_GLARE * k);
	UI_AnimBlend(box, va("edgelive-%s-beams%s", sd, r), FX_BEAMS_A * k);
	UI_AnimBlend(box, va("edgelive-%s-shine%s", sd, r), FX_SHINE_A * k);
	UI_BlendNormal();
}

void MatchFx_Cue(float was, float t, float at, qwl_snd_t s)
{
	if (was < at && t >= at) Sound_Play(s);
}

#define FB_W     200   // a foot button this big, the next this far along, the row this far up, rising in from this far down
#define FB_H     46
#define FB_GAP   12
#define FB_UP    66
#define FB_RISE  18

void MatchFx_FootButtons(const match_button_t *b, int n, float e)
{
	int i, shown = 0;
	float x, y = CH - FB_UP + FB_RISE * (1 - e), o;
	if (e <= 0) return;
	for (i = 0; i < n && i < MATCH_BUTTONS; i++) if (b[i].label) shown++;
	x = (CW - shown * FB_W - (shown - 1) * FB_GAP) / 2;
	o = PushAlpha(e);
	for (i = 0; i < n && i < MATCH_BUTTONS; i++) {
		if (!b[i].label) continue;
		if (b[i].off) UI_ButtonOff(Rect(x, y, FB_W, FB_H), b[i].label);
		else UI_Button(b[i].id, Rect(x, y, FB_W, FB_H), b[i].kind, b[i].label, 0);
		x += FB_W + FB_GAP;
	}
	PopAlpha(o);
}

void MatchFx_CueMap(float was, float t, float at, const char *map)
{
	if (was < at && t >= at) Sound_Map(map);
}

// A clock first heard (a view opening, the client back mid-way, a reload) or
// gone back: none of what it has passed plays — unless it has only just
// started, when what's at its start does.
float MatchFx_Heard(float heard, float t)
{
	if (heard != MATCH_CUE_NONE && t >= heard) return heard;
	return t < MATCH_CUE_FRESH ? -0.001f : t;
}

// A map over the screen, on black: its shot filling it (never stretched),
// `zoom` times that, coming in with e, a shade of black `dim` over it.
void MatchFx_MapGround(const char *map, float zoom, float e, float dim)
{
	float w = max((float)CW, CH * SHOT_ASPECT) * zoom, h = w / SHOT_ASPECT;
	UI_Fill(Rect(0, 0, CW, CH), COL_BLACK);
	UI_Pic(Rect((CW - w) / 2, (CH - h) / 2, w, h), MapShot(map), e);
	UI_Fill(Rect(0, 0, CW, CH), QWL_RGB(HEX_BLACK, (int)(255 * dim)));
}

// A portrait's frame's corner radius in its slot: the portrait's own, a gap
// off it (MATCH_FACE_*), the corners parallel.
float MatchFx_KitRadius(qwl_rect_t slot)
{
	float in = slot.w * (MATCH_FACE_LINE + MATCH_FACE_GAP);
	return (slot.w - 2 * in) * QWL_AVATAR_SQ_R + in;
}

// A portrait's frame in its side's kit (the lobby's, VS's): the shirt's colour
// over the pants', split across the middle as the game's scoreboard box is;
// one colour, one frame.
void MatchFx_KitFrame(qwl_rect_t slot, float radius, const qwl_match_side_t *sd)
{
	if (sd->top == sd->pants) { UI_NineSliceTint(slot, radius, "rim-white-6", sd->top, 1.0f); return; }
	UI_ClipBegin(Rect(slot.x, slot.y, slot.w, slot.h / 2));
	UI_NineSliceTint(slot, radius, "rim-white-6", sd->top, 1.0f);
	UI_ClipEnd();
	UI_ClipBegin(Rect(slot.x, slot.y + slot.h / 2, slot.w, slot.h - slot.h / 2));
	UI_NineSliceTint(slot, radius, "rim-white-6", sd->pants, 1.0f);
	UI_ClipEnd();
}

// ---------------------------------------------------------------------------
// a tournament's name as a match's title (MatchFx_TourTitle)

static const float tt_rings[TT_GLOW_RINGS] = { 0.02f, 0.045f, 0.075f, 0.11f, 0.16f };

// Its big words.
typedef struct {
	qwl_text_t b;              // their style
	float      x, y, cap, w;   // where they stand, how tall, how wide
	color_t    hue;            // the tournament's colour
	const char *s;
} tt_words_t;

// Their glow: copies of them added in c round them, k strong (of TT_GLOW_A).
static void TT_Glow(const tt_words_t *wd, color_t c, float k)
{
	qwl_text_t t = wd->b;
	int r, d;
	float o = PushAlpha(min(1.0f, TT_GLOW_A * k));
	t.color = c;
	UI_BlendAdd();
	for (r = 0; r < TT_GLOW_RINGS; r++) {
		for (d = 0; d < TT_GLOW_DIRS; d++) {
			float a = (d + 0.5f * (r & 1)) * (float)(2 * M_PI) / TT_GLOW_DIRS;   // (odd rings between the even's: no spokes)
			float R = wd->cap * tt_rings[r];
			UI_TextAt(wd->x + R * cosf(a), wd->y + R * sinf(a), t, wd->s);
		}
	}
	UI_BlendNormal();
	PopAlpha(o);
}

// Their face, heat of the way to white all over: white at the top, paling
// to the tournament's colour at the foot (strip by strip, each clipped).
static void TT_Face(const tt_words_t *wd, float heat)
{
	qwl_text_t t = wd->b;
	float sh = wd->cap / TT_STRIPS;
	int j;
	for (j = 0; j < TT_STRIPS; j++) {
		float k = (j + 0.5f) / TT_STRIPS, top = wd->y + j * sh, bot = top + sh + 1;   // (+1: no seam between strips)
		if (j == 0) top -= wd->cap;                // the first and last reach well past the caps: what overshoots them
		if (j == TT_STRIPS - 1) bot += wd->cap;
		t.color = ColorMix(COL_WHITE, wd->hue, (TT_TOP_TINT + TT_FOOT_TINT * k * k) * (1 - heat));
		UI_ClipBegin(Rect(wd->x - wd->cap, top, wd->w + 2 * wd->cap, bot - top));
		UI_TextAt(wd->x, wd->y, t, wd->s);
		UI_ClipEnd();
	}
}

// A strobe of the tournament's light off the screen's left edge toward them,
// from `top` to `bot`, `reach` long: the hex frames' living light laid along
// the edge (beams swelling and dying back on their own beats, white ones
// coming and going), fading out toward its top and foot (a slice at a time,
// each clipped: light can't be faded by a mask). Behind them.
static void TT_Strobe(const tt_words_t *wd, float top, float bot, float reach)
{
	qwl_rect_t sheet = Rect(0, top, reach * 1.1f, bot - top);   // (past the clip: a frame's last column bleeds the next's edge)
	color_t pale = ColorMix(wd->hue, COL_WHITE, 0.6f);
	float sh = (bot - top) / TT_STROBE_SLICES;
	int j;
	if (reach < 1 || bot <= top) return;
	UI_BlendAdd();
	for (j = 0; j < TT_STROBE_SLICES; j++) {
		float edge = Clamp01(min(j + 0.5f, TT_STROBE_SLICES - j - 0.5f) / (TT_STROBE_SLICES * TT_STROBE_FADE));
		float k = edge * edge * (3 - 2 * edge);
		UI_ClipBegin(Rect(0, top + j * sh, reach, sh + 1));
		UI_AnimBlendTint(sheet, "edgelive-white-beams", wd->hue, TT_STROBE_BEAMS_A * k);
		UI_AnimBlendTint(sheet, "edgelive-white-shine", pale, TT_STROBE_SHINE_A * k);
		UI_ClipEnd();
	}
	UI_BlendNormal();
}

// The way in, t seconds in: a blade of light drawn across where they stand,
// flares at its ends, opening into them. Their open half-height (of theirs)
// in *open; how white-hot they still are.
static float TT_Blade(const tt_words_t *wd, float t, float *open)
{
	float u = EaseOutCubic(Clamp01(t / TT_BLADE_T)), e = EaseOutCubic(Clamp01((t - TT_OPEN_AT) / TT_OPEN_T));
	float heat = 1 - Clamp01((t - TT_OPEN_AT) / TT_COOL_T), cy = wd->y + wd->cap / 2, k = 1 - e * e, len = wd->w * u;
	*open = e;
	if (k <= 0.01f || u <= 0) return heat;
	UI_BlendAdd();
	UI_PicTint(Rect(wd->x - wd->cap * 0.3f, cy - wd->cap * 0.35f, len + wd->cap * 0.6f, wd->cap * 0.7f), "glow-line", wd->hue, k);
	UI_PicTint(Rect(wd->x, cy - wd->cap * (0.05f + 0.5f * e), len, wd->cap * (0.1f + e)), "glow-line", COL_WHITE, k);
	MatchFx_Light(wd->x, cy, wd->cap * 3, wd->cap * 3, "fuse-flare", wd->hue, k);
	MatchFx_Light(wd->x + len, cy, wd->cap * 3.5f, wd->cap * 3.5f, "fuse-flare", wd->hue, k);
	MatchFx_Light(wd->x + len, cy, wd->cap * 1.2f, wd->cap * 1.2f, "fuse-flare", COL_WHITE, k);
	UI_BlendNormal();
	return heat;
}

// Where a shine through them is (0..1; outside it: none): one somewhere in
// each TT_SHINE_SLOT. The ambient clock.
static float TT_ShineAt(void)
{
	double a = UI_AnimTime();
	int slot = (int)(a / TT_SHINE_SLOT);
	return (float)((a - slot * TT_SHINE_SLOT - Hash01(slot) * TT_SHINE_JIT) / TT_SHINE_T);
}

// A shine u of the way through them: a band of white leaning across them, a
// star riding their top edge with it.
static void TT_Shine(const tt_words_t *wd, float u)
{
	int j;
	float bw = wd->cap * TT_SHINE_W, lean = wd->cap * TT_SHINE_LEAN, sh = wd->cap / TT_STRIPS, cx, k;
	qwl_text_t t = wd->b;
	if (u <= 0 || u >= 1) return;
	k = sinf((float)M_PI * u);
	cx = wd->x - bw - lean + (wd->w + 2 * (bw + lean)) * EaseInOutCubic(u);
	t.color = COL_WHITE;
	for (j = 0; j < TT_STRIPS; j++) {   // a strip at a time, each further along the higher it is
		float bx = cx + lean * (0.5f - (j + 0.5f) / TT_STRIPS);
		UI_ClipBegin(Rect(bx - bw / 2, wd->y + j * sh, bw, sh + 1));
		UI_TextAt(wd->x, wd->y, t, wd->s);
		UI_ClipEnd();
	}
	if (cx + lean / 2 < wd->x || cx + lean / 2 > wd->x + wd->w) return;
	UI_BlendAdd();
	MatchFx_Light(cx + lean / 2, wd->y, wd->cap * 2.2f * k, wd->cap * 2.2f * k, "fuse-flare", wd->hue, k);
	MatchFx_Light(cx + lean / 2, wd->y, wd->cap * 0.8f * k, wd->cap * 0.8f * k, "fuse-flare", COL_WHITE, k);
	UI_BlendNormal();
}

// The small words over the big ones, at y, tracked in from wide: where the big ones stand.
static float TT_Small(const qwl_lockup_t *L, const char *l1, float y, float *w)
{
	qwl_text_t a = TLabel(L->big * 0.3f, L->top ? L->top : COL_FG_2);   // (fixed size: a new size rasterises a whole atlas)
	float e = EaseOutCubic(Clamp01((L->t - 0.05f) / 0.5f)), o = PushAlpha(e), tw;
	a.track = TT_SMALL_TRACK;
	tw = UI_TextWidth(a, l1);
	*w = max(*w, tw);
	a.track += TT_SMALL_IN * (1 - e);
	UI_TextAt(L->x, y, a, l1);
	PopAlpha(o);
	return y + UI_CapHeight(a) + L->big * 0.32f;
}

float MatchFx_TourTitle(const qwl_lockup_t *L, float *w)
{
	char l1[64], l2[64], num[8];
	tt_words_t wd;
	double at = UI_AnimTime();
	float y = L->y, t = L->t, open, heat, reach;
	float breath = 0.85f + 0.15f * (float)(0.6 * sin(at * 1.3) + 0.4 * sin(at * 2.9 + 1));   // (two paces: never quite the same)
	TourLockup(L->name, l1, l2, num, sizeof(l1));
	*w = 0;
	if (num[0]) {   // a giant faint numeral behind, coming up with them
		qwl_text_t nt = THead(L->big * 3.2f, TourHue(L->slug, (int)(18 * EaseOutQuint(Clamp01((t - TT_OPEN_AT) / 0.6f)))));
		UI_TextAt(L->x - L->big * 0.2f, y - L->big * 0.9f, nt, num);
	}
	if (l1[0]) y = TT_Small(L, l1, y, w);
	wd.b = THead(L->big, COL_WHITE);
	wd.x = L->x;
	wd.y = y;
	wd.cap = UI_CapHeight(wd.b);
	wd.s = l2;
	wd.w = UI_TextWidth(wd.b, l2);
	wd.hue = TourHue(L->slug, 255);
	*w = max(*w, wd.w);
	reach = (L->x + wd.w * TT_STROBE_REACH) * EaseOutCubic(Clamp01((t - TT_OPEN_AT * 0.5f) / TT_STROBE_IN));
	TT_Strobe(&wd, wd.y + wd.cap * (1 - TT_STROBE_H) / 2, wd.y + wd.cap * (1 + TT_STROBE_H) / 2, reach);   // (centred on them)
	heat = TT_Blade(&wd, t, &open);
	if (open > 0) {   // opening out from the blade
		float cy = wd.y + wd.cap / 2, hh = wd.cap * (0.5f + TT_GLOW_RINGS * 0.1f) * open;
		float u = heat > 0 ? 0 : TT_ShineAt(), shine = u > 0 && u < 1 ? sinf((float)M_PI * u) : 0;   // (home: now and then a shine)
		UI_ClipBegin(Rect(wd.x - wd.cap, cy - hh, wd.w + 2 * wd.cap, 2 * hh));
		TT_Glow(&wd, wd.hue, breath + 1.5f * heat + 0.7f * shine);
		TT_Face(&wd, heat);
		TT_Shine(&wd, u);
		UI_ClipEnd();
	}
	return y + wd.cap;
}

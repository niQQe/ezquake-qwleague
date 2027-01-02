/*
QWLeague match — 6a. a promotion, on the series over's summary (the web's
RankUpScreen, on the summary itself; the summary: qwl_match_victory.c).

The count climbing into a higher tier: held just under its line while the
// old tier's light is drawn in to the emblem (streaks spiralling in, a ring
// closing, the emblem trembling, its own light going; the web's riser) for
// RU_CHARGE; then the blast — a flash, shockwaves and sparks in the new
// tier's colour, the old emblem blown apart, the new one landing, RANK UP
// slammed in over it and the tier's name under it a letter at a time in its
// colour (the web's stinger, its hit on the flash), the room's tint going
// over to the new tier — and the count running on from the line.
*/

#include "qwl_match_internal.h"

#define RU_CHARGE   0.85f   // the wind-up this long (the web's 820 ms)...
#define RU_RESUME   0.35f   // ...the count on again this after the blast
#define RU_SFX_LEAD 0.1f    // the stinger this before the blast (its run-up: its hit on the flash)
#define RU_FLASH_T  0.5f    // the blast: its flash this long, this strong at its first (of 255: the screen not lost to it)...
#define RU_FLASH_A  130
#define RU_WAVE_T   0.9f    // ...its shockwaves out over this (the second this behind), this far (of the emblem)
#define RU_WAVE_GAP 0.12f
#define RU_WAVE_K   6.0f
#define RU_BURST_T  0.35f   // ...the old emblem blown apart over this, this much bigger
#define RU_BURST_K  0.6f
#define RU_LAND_T   0.45f   // ...the new one landing over this, from this much bigger
#define RU_LAND_K   0.5f
#define RU_TINT_T   1.6f    // ...the room's tint going over to it over this
#define RU_STREAKS  18      // the wind-up's streaks: this many, a trail of this many motes each, its head this big
#define RU_TRAIL    4
#define RU_MOTE_PX  11
#define RU_SPARKS   28      // the blast's sparks
#define RU_SPARK_T  1.1f
#define RU_SHAKE    4.0f    // the tremble at its worst (px), this fast (radians a second)
#define RU_SHAKE_HZ 70.0f
#define RU_LETTER   0.035f  // a slammed word: a letter this after the last, each over this, from this much bigger
#define RU_SLAM_T   0.28f
#define RU_SLAM_K   1.4f
#define RU_NAME_AT  0.32f   // the tier's name this after the blast (RANK UP first)
#define RU_SEEN     1.3f    // ...all of it landed this after the blast: the summary's way on held back till then
#define RU_UNDER    0.01f   // the count held this far under the line through the wind-up (the old tier's bar full, all but)

TRANSIENT static float ru_heard = MATCH_CUE_NONE;   // the summary's clock as last heard (its cues)

// Your Elo s into the summary, and a promotion's beats when its count
// crosses into a higher tier: up to the line (held just under it through the
// wind-up), then on from it after the blast. Else as Victory_Elo counts it.
victory_elo_t Rankup_Count(const qwl_result_t *r, float s, rankup_t *ru)
{
	victory_elo_t v = Victory_Elo(r, 1);   // (where it ends)
	float frac, t = s - SU_COUNT_AT, rest;
	memset(ru, 0, sizeof(*ru));
	ru->from = TierFor(v.before);
	ru->to = TierFor(v.shown);
	ru->on = !r->placement && v.known && v.delta > 0 && ru->to < ru->from;   // (a placement game: no tier yet to rise from)
	if (!ru->on) return Victory_Elo(r, ArriveIn(s, SU_COUNT_AT, SU_COUNT_T));
	ru->line = tiers[ru->to].min;
	frac = Clamp01((float)(ru->line - v.before) / v.delta);
	ru->at = SU_COUNT_AT + SU_COUNT_T * frac;
	ru->blast = ru->at + RU_CHARGE;
	rest = SU_COUNT_T * (1 - frac);
	if (s < ru->at) {
		v = Victory_Elo(r, Clamp01(t / SU_COUNT_T));
		v.shown = min(v.shown, ru->line - 1);
		v.pos = min(v.pos, ru->line - RU_UNDER);
	}
	else if (s < ru->blast) {
		v = Victory_Elo(r, frac);
		v.shown = ru->line - 1;
		v.pos = ru->line - RU_UNDER;   // (the bar full, all but: the old tier's)
	}
	else v = Victory_Elo(r, frac + (1 - frac) * (rest > 0 ? EaseOutCubic(Clamp01((s - ru->blast - RU_RESUME) / rest)) : 1));
	if (s >= ru->blast) {   // (over the line at the blast)
		v.shown = max(v.shown, ru->line);
		v.pos = max(v.pos, (float)ru->line);
	}
	return v;
}

// Where the wind-up is (0..1; 0 before it, 1 at the blast).
static float Ru_Charge(const rankup_t *ru, float s)
{
	return Clamp01((s - ru->at) / RU_CHARGE);
}

// A word slammed in a letter at a time from t0 (each from bigger, settling),
// centred on cx, its middle on cy; its letters this far apart (of the size).
typedef struct {
	const char *word;
	float cx, cy, px, track, t0;
	color_t color;
} ru_slam_t;

static void Ru_Slam(const ru_slam_t *w, float s)
{
	qwl_text_t tt = THead(w->px, w->color);
	char ch[2] = { 0, 0 };
	float total = 0, x;
	int i, n = (int)strlen(w->word);
	for (i = 0; i < n; i++) { ch[0] = w->word[i]; total += UI_TextWidth(tt, ch) + (i < n - 1 ? w->track * w->px : 0); }
	x = w->cx - total / 2;
	for (i = 0; i < n; i++) {
		float e = Clamp01((s - w->t0 - i * RU_LETTER) / RU_SLAM_T), lw, k, o;
		qwl_text_t lt = tt;
		ch[0] = w->word[i];
		lw = UI_TextWidth(tt, ch);
		if (e > 0 && ch[0] != ' ') {
			k = 1 + RU_SLAM_K * (1 - EaseOutCubic(e));
			lt.px = w->px * k;
			o = PushAlpha(Clamp01(e * 2.5f));
			UI_TextBox(Rect(x + lw / 2 - lw * k, w->cy - lt.px, 2 * lw * k, 2 * lt.px), lt, HA_CENTER, VA_MIDDLE, ch);
			PopAlpha(o);
		}
		x += lw + w->track * w->px;
	}
}

// Under the emblem: the room's tint, the old tier's gathering through the
// wind-up and going over to the new one's after the blast.
static void Ru_Tint(const rankup_t *ru, float s)
{
	float cx = CW / 2, cy = CH * SU_EMBLEM_Y, c = Ru_Charge(ru, s);
	float to = s >= ru->blast ? EaseInOutCubic(Clamp01((s - ru->blast) / RU_TINT_T)) : 0;
	if (!ru->on || s < ru->at) return;
	UI_BlendAdd();
	MatchFx_Light(cx, cy, CW * 1.2f, CH * 1.1f, "glow-white", QWL_RGB(tiers[ru->from].hex, 255), 0.18f * c * (1 - to));
	MatchFx_Light(cx, cy, CW * 1.2f, CH * 1.1f, "glow-white", QWL_RGB(tiers[ru->to].hex, 255), 0.22f * to);
	UI_BlendNormal();
}

// The wind-up over the emblem: streaks spiralling in to it, each a trail of
// motes going from the old tier's colour to white; a ring closing on it.
static void Ru_Wind(const rankup_t *ru, float s, float cx, float cy)
{
	float c = Ru_Charge(ru, s), ring = SU_EMBLEM * (2.6f - 1.5f * EaseInCubic(c));
	color_t oc = QWL_RGB(tiers[ru->from].hex, 255);
	int i, k;
	if (s < ru->at || s >= ru->blast) return;
	UI_BlendAdd();
	UI_PicTint(RCentered(Rect(cx, cy, 0, 0), ring, ring), "ring-soft", oc, 0.25f + 0.6f * c);
	for (i = 0; i < RU_STREAKS; i++) {
		float ph = Clamp01(c * 1.3f - 0.3f * ((i * 7) % RU_STREAKS) / RU_STREAKS);   // (each in its own time)
		for (k = 0; k < RU_TRAIL; k++) {
			float u = Clamp01(ph - k * 0.06f), rad = SU_EMBLEM * (1.6f - 1.45f * EaseInCubic(u));
			float a = (float)(2 * M_PI * i / RU_STREAKS + 2.4f * u), x = cx + rad * (float)cos(a), y = cy + rad * (float)sin(a);
			float px = RU_MOTE_PX - k * 2, lit = (1 - k * 0.22f) * (float)sin(M_PI * u);
			if (u <= 0 || u >= 1) continue;
			if (!k) MatchFx_Light(x, y, px * 4, px * 4, "glow-white", oc, 0.5f * lit);   // (the streak's head lit)
			UI_PicTint(RCentered(Rect(x, y, 0, 0), px, px), "mote-diamond", u > 0.7f ? COL_WHITE : oc, lit);
		}
	}
	UI_BlendNormal();
}

// The blast: a flash over the screen, two shockwaves and sparks in the new
// tier's colour, the old emblem blown apart off the new one.
static void Ru_Blast(const rankup_t *ru, float s, float cx, float cy)
{
	float b = s - ru->blast, k;
	color_t nc = QWL_RGB(tiers[ru->to].hex, 255);
	int i, w;
	if (b < 0 || b > RU_SPARK_T + RU_WAVE_GAP) return;
	if (b < RU_BURST_T) {   // the old emblem, blown apart
		float e = b / RU_BURST_T, sz = SU_EMBLEM * (1 + RU_BURST_K * EaseOutCubic(e)), o = PushAlpha((1 - e) * (1 - e));
		Draw_TierBadge(RCentered(Rect(cx, cy, 0, 0), sz, sz), ru->from, false);
		PopAlpha(o);
	}
	UI_BlendAdd();
	if (b < RU_FLASH_T) UI_Fill(Rect(0, 0, CW, CH), QWL_RGB(0xffffff, (int)(RU_FLASH_A * (1 - b / RU_FLASH_T) * (1 - b / RU_FLASH_T))));
	for (w = 0; w < 2; w++) {
		float e = (b - w * RU_WAVE_GAP) / RU_WAVE_T, sz;
		if (e <= 0 || e >= 1) continue;
		sz = SU_EMBLEM * (0.8f + RU_WAVE_K * EaseOutCubic(e));
		UI_PicTint(RCentered(Rect(cx, cy, 0, 0), sz, sz), "ring-soft", w ? COL_WHITE : nc, (1 - e) * (1 - e) * (w ? 0.35f : 1.0f));
	}
	k = Clamp01(b / RU_SPARK_T);
	MatchFx_Light(cx, cy, SU_EMBLEM * 3.2f, SU_EMBLEM * 3.2f, "glow-white", nc, 0.9f * (1 - k));
	for (i = 0; i < RU_SPARKS && k < 1; i++) {
		float a = (float)(2 * M_PI * (i + 0.5f * ((i * 5) % 3)) / RU_SPARKS);
		float reach = SU_EMBLEM * (0.9f + 0.5f * ((i * 7) % 4)) * EaseOutCubic(k);
		float px = 6 + 4 * (1 - k);
		qwl_rect_t at = RCentered(Rect(cx + reach * (float)cos(a), cy + reach * (float)sin(a), 0, 0), px, px);
		UI_PicTint(at, "mote-diamond", i % 3 ? nc : COL_WHITE, 1 - k * k);
	}
	UI_BlendNormal();
}

// Over the emblem: the wind-up (PROMOTION over it), the blast; then RANK UP
// over it and the new tier's name under it, slammed in, kept.
void Rankup_Over(const rankup_t *ru, float s)
{
	float cx = CW / 2, cy = CH * SU_EMBLEM_Y, top = cy - SU_EMBLEM / 2 - 30, ny = cy + SU_EMBLEM / 2 + 12 + SU_TIER_PX / 2;
	color_t nc = QWL_RGB(tiers[ru->to].hex, 255);
	ru_slam_t w;
	if (!ru->on || s < ru->at) return;
	Ru_Wind(ru, s, cx, cy);
	if (s < ru->blast) {   // what's coming, quietly
		qwl_text_t et = TLabel(11, COL_FG_DIM);
		float o = PushAlpha(Ru_Charge(ru, s));
		et.track = 0.45f;
		UI_TextBox(Rect(0, top - 6, CW, 12), et, HA_CENTER, VA_MIDDLE, "PROMOTION");
		PopAlpha(o);
		return;
	}
	Ru_Blast(ru, s, cx, cy);
	UI_BlendAdd();   // the name's light, lasting
	MatchFx_Light(cx, ny, SU_EMBLEM * 2.6f, SU_TIER_PX * 3, "glow-white", nc, 0.35f * Clamp01((s - ru->blast - RU_NAME_AT) / RU_SLAM_T));
	UI_BlendNormal();
	w.word = "RANK UP";
	w.cx = cx; w.cy = top; w.px = 20; w.track = 0.4f; w.t0 = ru->blast + 0.05f; w.color = COL_WHITE;
	Ru_Slam(&w, s);
	w.word = tiers[ru->to].label;
	w.cy = ny; w.px = SU_TIER_PX * 1.2f; w.track = 0.04f; w.t0 = ru->blast + RU_NAME_AT; w.color = nc;
	Ru_Slam(&w, s);
}

// Whether a promotion still has to land, s into the summary (its way on held
// back till it has: nobody requeues past their rank-up unseen).
qbool Rankup_Holds(const qwl_result_t *r, float s)
{
	rankup_t ru;
	Rankup_Count(r, s, &ru);
	return ru.on && s < ru.blast + RU_SEEN;
}

// Its cues: the riser as the wind-up starts, the stinger its run-up before the blast.
static void Ru_Sound(const rankup_t *ru, float s)
{
	float was = MatchFx_Heard(ru_heard, s);
	ru_heard = s;
	if (!ru->on) return;
	MatchFx_Cue(was, s, ru->at, QWL_SND_RANKUP_RISE);
	MatchFx_Cue(was, s, ru->blast - RU_SFX_LEAD, QWL_SND_RANKUP);
}

void Rankup_Under(const rankup_t *ru, float s)
{
	Ru_Sound(ru, s);
	Ru_Tint(ru, s);
}

void Rankup_Look(const rankup_t *ru, float s, rankup_look_t *out)
{
	float charge = ru->on ? Ru_Charge(ru, s) : 0, land = ru->on && s >= ru->blast ? Clamp01((s - ru->blast) / RU_LAND_T) : 1;
	out->scale = 1 + RU_LAND_K * (1 - EaseOutBack(land));
	out->dx = ru->on && s < ru->blast && s >= ru->at ? RU_SHAKE * charge * charge * (float)sin(s * RU_SHAKE_HZ) : 0;
	out->dim = ru->on && s < ru->blast ? 0.7f * charge : 0;
	out->flash = ru->on && s >= ru->blast ? 1 - Clamp01((s - ru->blast) / RU_FLASH_T) : 0;
	out->way_on = ru->blast + RU_SEEN;
	out->slams_name = ru->on && s >= ru->blast;
}

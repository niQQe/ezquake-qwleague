/*
QWLeague match — 2b. the draw revealed, after Overwatch's BAN RESULTS
(measured off a recording at 60 fps, its sound lined up with its frames):
VOTE RESULTS over the dark; the series' maps' slots in a row, each marked
(MAP 1, MAP 2, DECIDER); a low swell under it all (rise), the ground warming
with it; each map landing in turn — white, clearing to its shot, a column of
beams shooting up and down off it, embers rising, a boom (reveal) — about
every half second and quickening; the swell cut off; after a beat the last
landing heavier (reveal_last: the screen lit, a ring going out); a hold;
then the lobby's ENTERING GAME (Reveal_JoinAt).
*/

#include "qwl_match_internal.h"

#define DR_IN_T      0.3f     // the dark coming over the lobby, VOTE RESULTS in, over this...
#define DR_SLOTS_AT  0.15f    // ...the slots and the line from here, one after another, each over...
#define DR_SLOT_T    0.25f
#define DR_SLOT_STAG 0.06f
#define DR_RISE_T    2.4f     // ...the swell under them this long from then (qwl_sounds.py's RISE_SECS)
#define DR_FIRST     1.0f     // the first map landing here, the rest after it (dr_gap)...
#define DR_LAST_GAP  1.0f     // ...the last a beat after the one before (never while the swell's on)...
#define DR_LAST_LEAD 0.14f    // ...its sound drawing in this long before it lands (qwl_sounds.py's LAST_HIT)
#define DR_HOLD      2.7f     // all landed: held this long, then the modal
#define DR_CARD_W    0.36f    // a map's card: at most this much of the screen's height wide...
#define DR_CARD_GAP  40
#define DR_ROW_Y     0.5f     // ...the row's middle this far down (the screen's), VOTE RESULTS over it:...
#define DR_TITLE_UP  118      // ...its middle this far over the row...
#define DR_SUB_UP    72       // ...what's played under it, this far
#define DR_CARD_R    6        // its corners
#define DR_NAME_GAP  18       // its name under it
#define DR_TAG_H     0.42f    // which map it is (MAP 1, DECIDER): over a shade up this much of it from its foot...
#define DR_TAG_A     0.8f     // ...this dark at its foot...
#define DR_TAG_FOOT  16       // ...the words this far up from it
#define DR_PILLAR_X  70       // the ground's pillars either side of the row: this far past its ends
#define DR_FLASH_T   0.35f    // a map landing: white, clearing over this...
#define DR_POP       0.12f    // ...landing this much larger (the last: DR_LAST_K times), settling over...
#define DR_POP_T     0.3f
#define DR_LAST_K    1.6f
#define DR_BEAMS     28       // ...a column of beams shooting up and down off it (the hex frames' light, stood up)...
#define DR_BEAM_SHOT 0.16f    // ...each out to its length over this...
#define DR_BEAM_STAG 0.07f    // ...the column's beams leaving within this of each other...
#define DR_BEAM_A    0.75f    // ...this strong at most...
#define DR_FLASH_COL 0.45f    // ...its white core dying over this...
#define DR_EMBERS    26       // ...embers drifting up off it
#define DR_REST_BEAMS 5       // landed: a few beams staying on it, each breathing on its own...
#define DR_REST_A    0.14f    // ...this strong at most
#define DR_HEX_WARM  0xffb050   // the column: its broad beams' warmth...
#define DR_HEX_HOT   0xffe6b0   // ...its thin ones, white-hot (an ember, fresh)...
#define DR_HEX_EMBER 0xffa040   // ...an ember, cooling
#define DR_GLOW_REST 0.13f    // a landed map's light, staying
#define DR_WARM_A    0.42f    // the ground's warmth at the swell's height...
#define DR_WARM_REST 0.55f    // ...this much of it once all's landed

static const float dr_gap[] = { 0.53f, 0.27f, 0.26f };   // each after the one before it, quickening (Overwatch's): the last of these from then on

// When map k of n lands (seconds into the reveal).
static float Dr_LandAt(int k, int n)
{
	float at = DR_FIRST;
	int i;
	if (k == n - 1) return max(n > 1 ? Dr_LandAt(k - 1, n) + DR_LAST_GAP : 0, DR_SLOTS_AT + DR_RISE_T + DR_LAST_LEAD);
	for (i = 0; i < k; i++) at += dr_gap[min(i, (int)(sizeof(dr_gap) / sizeof(dr_gap[0])) - 1)];
	return at;
}

float Reveal_JoinAt(int n)
{
	return n > 0 ? Dr_LandAt(n - 1, n) + DR_HOLD : 0;
}

// One of a column's beams at x, w wide, standing on cy: shooting up `up` and
// down `down` (either 0: not that way) as `shot` goes 0..1. Light added.
static void Dr_Beam(float x, float cy, float w, float up, float down, color_t c, float a)
{
	if (a <= 0.003f) return;
	if (up > 1) UI_PicTint(Rect(x - w / 2, cy - up, w, up), "beam-up", c, min(a, 1.0f));
	if (down > 1) UI_PicTint(Rect(x - w / 2, cy, w, down), "beam-down", c, min(a, 1.0f));
}

// A map landing, a seconds ago, its card r (last: the heavier), after
// Overwatch's: a column of beams shooting up and down off it toward the
// screen's edges — broad ones in its colour, thin hot ones paling to white,
// each its own length and life, leaving close together, dying back — over a
// white core flaring and dying; embers drifting up off it, fluttering, going
// out; the last's light over the screen and a ring going out. Once landed, a
// few beams stay on it, each swelling and ebbing on its own beat. Light added
// over what's there.
static void Dr_LandLight(qwl_rect_t r, float a, qbool last, int seed)
{
	float cx = r.x + r.w / 2, cy = r.y + r.h / 2, k = last ? DR_LAST_K : 1, now = (float)curtime;
	float core = 1 - Clamp01(a / (DR_FLASH_COL * k)), d = core * core;
	color_t warm = QWL_RGB(DR_HEX_WARM, 255), hot = QWL_RGB(DR_HEX_HOT, 255);
	int i, sd = seed * 97;
	UI_BlendAdd();
	MatchFx_Light(cx, cy, r.w * 1.8f * k, r.h * 2.6f, "glow-white", QWL_HEX_ACCENT, 0.6f * d + DR_GLOW_REST * (0.85f + 0.15f * (float)sin(now * 1.3f + seed * 2.1f)));
	for (i = 0; i < DR_REST_BEAMS; i++) {   // staying: each its own place, width, beat
		float ph = 6.28f * Hash01(sd + i * 29), f = 0.5f + 0.7f * Hash01(sd + i * 31);
		float on = 0.5f + 0.5f * (float)sin(now * f + ph), in = EaseOutCubic(Clamp01((a - 0.3f) / 0.6f));
		float x = cx + (Hash01(sd + i * 37) - 0.5f) * r.w * 0.8f, len = CH * (0.18f + 0.14f * on);
		Dr_Beam(x, cy, r.w * (0.12f + 0.15f * Hash01(sd + i * 41)), len, len * 0.8f, COL_ACCENT_HOT, DR_REST_A * in * (0.3f + 0.7f * on));
	}
	for (i = 0; i < DR_BEAMS * k; i++) {   // the column, shooting out
		float h = Hash01(sd + i * 3);
		qbool thin = Hash01(sd + i * 5) < 0.4f;
		float born = DR_BEAM_STAG * Hash01(sd + i * 7), life = (thin ? 0.35f + 0.3f * h : 0.6f + 0.5f * h) * k, q = (a - born) / life;
		float off = Hash01(sd + i * 11) - 0.5f, x = cx + off * (float)fabs(off) * 2 * r.w * 0.75f * k;   // thicker toward its middle
		float w = (thin ? 5 + 9 * Hash01(sd + i * 13) : 28 + 70 * Hash01(sd + i * 13)) * (r.w / 300) * k;
		float shot = EaseOutCubic(Clamp01((a - born) / DR_BEAM_SHOT)), fade = (1 - q) * (1 - q);
		float up = CH * (0.4f + 0.6f * Hash01(sd + i * 17)) * shot, down = CH * (0.3f + 0.55f * Hash01(sd + i * 19)) * shot;
		if (q < 0 || q >= 1) continue;
		Dr_Beam(x, cy, w, up, down, thin ? ColorMix(hot, COL_WHITE, fade) : ColorMix(COL_ACCENT_HOT, warm, 0.4f * fade), DR_BEAM_A * fade * (thin ? 1 : 0.55f));
	}
	if (d > 0) {   // its white core
		float cw = r.w * 0.5f * k * (1 + 0.4f * d);
		UI_PicTint(Rect(cx - cw / 2, cy - CH * 0.62f, cw, CH * 1.24f), "light-band", COL_ACCENT_HOT, 0.8f * d);
		UI_PicTint(Rect(cx - cw * 0.1f, cy - CH * 0.5f, cw * 0.2f, CH), "light-band", COL_WHITE, 0.9f * d);
	}
	if (last && a < 0.6f) {
		float ring = EaseOutCubic(a / 0.6f), rd = r.w * 3.2f * ring;
		MatchFx_Light(CW / 2, cy, CW * 1.6f, CH * 1.6f, "glow-white", QWL_HEX_ACCENT_HOT, 0.45f * d);
		MatchFx_Light(cx, cy, rd, rd, "ring-soft", QWL_HEX_ACCENT_HOT, (1 - ring) * (1 - ring) * 0.7f);
	}
	for (i = 0; i < DR_EMBERS * k; i++) {   // drifting up off it, fluttering, cooling, going out
		float born = 0.25f * Hash01(sd + i * 23), life = 0.7f + 0.7f * Hash01(sd + i * 43), u = (a - born) / life, tt = a - born;
		float sx = cx + (Hash01(sd + i * 47) - 0.5f) * r.w * 1.1f + r.w * 0.06f * (float)sin(tt * (5 + 4 * Hash01(sd + i * 53)) + 6.28f * Hash01(sd + i * 59));
		float sy = cy + (Hash01(sd + i * 61) - 0.3f) * r.h * 0.6f - tt * r.h * (0.5f + 0.9f * Hash01(sd + i * 67));
		float sz = (3 + 5 * Hash01(sd + i * 71)) * (r.w / 300);
		if (u <= 0 || u >= 1) continue;
		MatchFx_Light(sx, sy, sz * 1.4f, sz * 2.2f, "glow-white", u < 0.25f ? DR_HEX_HOT : DR_HEX_EMBER, (1 - u) * (u < 0.1f ? u / 0.1f : 1));
	}
	UI_BlendNormal();
}

// A slot (r), its map landed a seconds ago (< 0: not yet, an empty frame
// coming in with e, which map it'll be in it, faint): white, clearing to its
// shot, larger and settling, its frame white cooling to the accent, which map
// it is on a shade at its foot; its name under it after.
static void Dr_Card(qwl_rect_t r, const char *map, const char *tag, float a, float e, qbool last)
{
	color_t dim = ColorMix(COL_FG_2, QWL_RGB(QWL_HEX_BG, 255), 0.55f);
	qwl_text_t tg = TLabel(13, last && strcmp(tag, "DECIDER") == 0 ? COL_ACCENT_HOT : COL_WHITE);
	tg.track = 0.32f;
	if (a < 0) {   // waiting: an empty frame
		qwl_rect_t s = RCentered(r, r.w * (0.92f + 0.08f * e), r.h * (0.92f + 0.08f * e));
		float o = PushAlpha(e);
		UI_Card(s, QWL_RGB(MATCH_HEX_STRIP, 255));
		UI_NineSliceTint(s, DR_CARD_R, "rim-white-6", dim, 1.0f);
		tg.color = dim;
		UI_TextBox(s, tg, HA_CENTER, VA_MIDDLE, tag);
		PopAlpha(o);
		return;
	}
	{
		float pop = 1 + DR_POP * (last ? DR_LAST_K : 1) * (1 - EaseOutCubic(Clamp01(a / DR_POP_T)));
		float flash = 1 - EaseOutCubic(Clamp01(a / DR_FLASH_T)), n = EaseOutCubic(Clamp01((a - 0.1f) / 0.25f));
		qwl_rect_t s = RCentered(r, r.w * pop, r.h * pop);
		qwl_text_t nm = THead(30, COL_WHITE);
		float o;
		UI_Card(s, QWL_RGB(MATCH_HEX_PANEL, 255));
		UI_PicRounded(s, MapShot(map), SHOT_ASPECT, DR_CARD_R, 1.0f);
		UI_PicRoundedTintAt(s, Rect(s.x, s.y + s.h * (1 - DR_TAG_H), s.w, s.h * DR_TAG_H), "ramp", COL_BLACK, DR_CARD_R, DR_TAG_A);
		UI_TextBox(Rect(s.x, s.y + s.h - DR_TAG_FOOT - 14, s.w, 14), tg, HA_CENTER, VA_MIDDLE, tag);
		if (flash > 0) UI_PicRoundedTintAt(s, s, "solid-white", COL_WHITE, DR_CARD_R, flash);
		UI_NineSliceTint(s, DR_CARD_R, "rim-white-6", ColorMix(COL_WHITE, COL_ACCENT, EaseOutCubic(Clamp01(a / 0.5f))), 1.0f);
		o = PushAlpha(n);
		UI_TextBox(Rect(r.x - 40, r.y + r.h + DR_NAME_GAP + 8 * (1 - n), r.w + 80, 30), nm, HA_CENTER, VA_TOP, UI_Upper(map));
		PopAlpha(o);
	}
}

void Reveal_Draw(float u, float was, const char maps[][QWL_MAP_NAME], int n)
{
	float in = EaseOutCubic(Clamp01(u / DR_IN_T)), cw, ch, x0, y, nx[QWL_MM_SERIES], xa, xb, warm, last_at, o;
	int k;
	if (u < 0 || n < 1) return;
	n = min(n, QWL_MM_SERIES);
	last_at = Dr_LandAt(n - 1, n);

	// its sounds: the swell and the vote's hit (VOTE FOR YOUR MAPS's) as the slots come; each map as it lands; the last drawing in before it
	MatchFx_Cue(was, u, DR_SLOTS_AT, QWL_SND_RISE);
	MatchFx_Cue(was, u, DR_SLOTS_AT, QWL_SND_VOTE_HIT);
	for (k = 0; k < n - 1; k++) MatchFx_Cue(was, u, Dr_LandAt(k, n), QWL_SND_REVEAL);
	MatchFx_Cue(was, u, last_at - DR_LAST_LEAD, QWL_SND_REVEAL_LAST);

	cw = min(CH * DR_CARD_W, (CW * 0.8f - (n - 1) * DR_CARD_GAP) / n);
	ch = cw / SHOT_ASPECT;
	x0 = CW / 2 - (n * cw + (n - 1) * DR_CARD_GAP) / 2;
	y = CH * DR_ROW_Y - ch / 2;
	for (k = 0; k < n; k++) nx[k] = x0 + k * (cw + DR_CARD_GAP) + cw / 2;
	xa = x0 - DR_PILLAR_X;
	xb = x0 + n * cw + (n - 1) * DR_CARD_GAP + DR_PILLAR_X;

	// the dark over the lobby; its warmth swelling with the swell, from below and either side of the row
	o = PushAlpha(in);
	UI_Fill(Rect(0, 0, CW, CH), QWL_RGB(QWL_HEX_BG, 255));
	PopAlpha(o);
	warm = u < last_at ? (float)pow(Clamp01((u - DR_SLOTS_AT) / DR_RISE_T), 1.5) : 1 - (1 - DR_WARM_REST) * EaseOutCubic(Clamp01((u - last_at) / 0.8f));
	warm *= DR_WARM_A;
	UI_BlendAdd();
	MatchFx_Light(CW / 2, CH * 0.8f, CW * 1.3f, CH * 1.1f, "glow-white", QWL_HEX_ACCENT_DEEP, warm);
	for (k = 0; k < 2; k++) {   // a pillar of it either side of the row, each breathing on its own
		float bx = k ? xb + cw * 0.3f : xa - cw * 0.3f, w = cw * 0.8f;
		UI_PicTint(Rect(bx - w / 2, 0, w, CH), "light-band", COL_ACCENT_DEEP, warm * 0.55f * (0.82f + 0.18f * (float)sin(curtime * (0.7 + 0.23 * k) + k * 2.4)));
	}
	UI_BlendNormal();

	{   // the title
		float e = ArriveIn(u, 0, DR_IN_T), o2 = PushAlpha(e);
		qwl_text_t tt = THead(50, COL_WHITE), sub = TLabel(12, COL_FG_2);
		sub.track = 0.3f;
		UI_TextBox(Rect(0, y - DR_TITLE_UP - 25 - 20 * (1 - e), CW, 50), tt, HA_CENTER, VA_MIDDLE, "VOTE RESULTS");
		UI_TextBox(Rect(0, y - DR_SUB_UP - 8 - 20 * (1 - e), CW, 16), sub, HA_CENTER, VA_MIDDLE,
		           n > 1 ? va("BEST OF %d  -  IN PLAY ORDER", n) : "ONE MAP");
		PopAlpha(o2);
	}

	// the slots, each landing in turn: its light behind it, it (the series' last of more than one: its DECIDER)
	for (k = 0; k < n; k++) {
		qwl_rect_t r = Rect(nx[k] - cw / 2, y, cw, ch);
		float a = u - Dr_LandAt(k, n), e = ArriveIn(u, DR_SLOTS_AT + k * DR_SLOT_STAG, DR_SLOT_T);
		if (e <= 0) continue;
		if (a >= 0) Dr_LandLight(r, a, k == n - 1, k + 1);
		Dr_Card(r, maps[k], n > 1 && k == n - 1 ? "DECIDER" : va("MAP %d", k + 1), a, e, k == n - 1);
	}
}

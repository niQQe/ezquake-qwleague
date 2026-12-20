/*
QWLeague match — 6. the series over. Still in its game (the end's run,
qwl_match_after.c): its sting over the game going on under it, both sides
lined up as PLAY's hero, its play of the game over the replay. Then, its
game left, a view on its own, after Overwatch's. First its sting (measured
off a recording, frame by frame): VICTORY (green) or DEFEAT (red) born of a
burst of light along the screen's middle, then going (seen already over the
game: the summary on its own, out of black). Then its summary, after
Overwatch's rank screen: your tier's emblem in the middle, lit from above,
its name under it on a bracket; the mode huge and faint at the top left,
the word over it, the series (its score, each map and who took it) under;
your Elo at the top right, what it gained or lost beside it; your QWLR on
the right; the way to the next tier across the foot (each tier's badge at
its ends, your Elo under its head, this series' part in the word's colour);
REQUEUE and NEXT under it all, the UI's buttons (qwl_match_after.c takes
the presses). Its count crossing into a higher tier: the web's promotion on
the emblem (qwl_match_rankup.c; its way on held back till it's landed). Behind the sting the
menu's ground in its greys, its sides lit in the word's colour, going with
it; behind the summary its own gradient and the QWL mark, huge and faint,
cut by the screen's edges.
*/

#include "qwl_match_internal.h"

// The backdrop: under the sting the menu's ground, built in at this much of
// its own pace (a page's: too quick to see), its sides lit in the word's
// colour this far in, this strong, coming in over BD_IN_T (going with the
// sting's word); as it goes, the match's backdrop coming in over BD_GROUND_T
// (Draw_MatchBackdrop: the summary's gradient, the QWL mark).
#define BD_CELLS_PACE 0.4f
#define BD_SIDE_W     0.32f
#define BD_SIDE_A     0.35f
#define BD_IN_T       1.2f
#define BD_GROUND_T   0.9f

// The sting, measured off a recording of Overwatch's, frame by frame; b:
// seconds since its birth.
#define ST_BIRTH      0.35f   // a point of light born in the middle from here...
#define ST_Y          0.5f    // ...all of it along this line (of the height): the middle
#define ST_POINT_T    0.12f   // the point growing over this...
#define ST_FLASH_AT   0.1f    // ...bursting into a flash across the screen from here, at its brightest...
#define ST_FLASH_PEAK 0.16f
#define ST_FLASH_OUT  0.45f   // ...gone by here, the word huge in it (its own sizes: glyphs made once, never one a frame)
#define ST_GIANT_PX   280
#define ST_RING_T     0.6f    // a ring of light going out over this...
#define ST_BEAM_T     2.2f    // ...a beam along the line, from this tall (of the height), thinning to a thread and gone over this
#define ST_BEAM_H     0.2f
#define ST_BAND_H     0.36f   // the flash a band across the screen this tall (of the height)...
#define ST_STREAKS    7       // ...streaks of light along it above and below in its wake (speed lines), within this much of the height...
#define ST_STREAK_SPAN 0.34f
#define ST_STREAK_T   0.6f    // ...closing in on the line and gone over this...
#define ST_BLOOM_T    0.6f    // ...its colour blooming in the middle after it, gone over this
#define ST_SPARKS     170     // sparks flung out along it with the flash, both ways, fanning out up to ST_SPARK_FAN (radians) off it...
#define ST_SPARK_FAN  0.45f
#define ST_SPARK_BORN 0.12f   // ...born over this from it...
#define ST_SPARK_V    1.5f    // ...at up to this much of the width a second, slowing (this much of their speed gone a second)...
#define ST_SPARK_DRAG 2.6f
#define ST_SPARK_LIFE 1.1f    // ...gone in up to this; a loss's slower, heavier, sagging (ST_SPARK_SAG of the height a second down)
#define ST_SPARK_SAG  0.22f
#define ST_WORD_AT    0.42f   // the word at its size out of the flash from here...
#define ST_WORD_PX    136
#define ST_COOL_T     0.6f    // ...white-hot, cooling to its colour over this...
#define ST_ECHO_T     0.9f    // ...its echoes (bigger, grey) closing in on it over this
#define ST_ECHO_A     0.3f
#define ST_ECHO_BIG   1.45f   // ...the biggest this much its size...
#define ST_WORD_EDGE  48      // ...kept this far in from the screen's edges (a long word: all its sizes smaller)
#define ST_OUT_AT     2.6f    // its word and light going from here, over this
#define ST_OUT_T      0.5f

// The summary, s: seconds since it began (ST_SUM_AT into the sting).
#define ST_SUM_AT     2.9f
#define SU_IN_T       0.45f   // each part coming in over this, from this far down
#define SU_RISE       18
#define SU_MARGIN     56      // the corners' parts this far in from the sides, the top's this far down
#define SU_TOP        40
#define SU_MODE_PX    92      // top left: the mode this big, this faint; the word over it this big...
#define SU_MODE_A     0.1f
#define SU_WORD_PX    60
#define SU_SHOT_W     96      // ...the series' maps under it as shots this big, this far apart, a chip on each this big
#define SU_SHOT_H     54
#define SU_SHOT_GAP   8
#define SU_CHIP       18
// the middle (SU_EMBLEM: qwl_match_internal.h): a bracket under the tier's name, out this far either side, its dip in this far, this deep
#define SU_BRK_W      330
#define SU_BRK_IN     210
#define SU_BRK_DIP    26
#define SU_ELO_PX     64      // top right: your Elo this big, what it gained or lost on a pill this tall beside it
#define SU_PILL_H     34
#define SU_QWLR_ICON  92      // the right: QWLR's emblem this big, its middle this far down
#define SU_QWLR_Y     0.44f
#define SU_BAR_W      0.46f   // the foot: the way to the next tier this wide (of the width), this thick, this far down...
#define SU_BAR_H      12
#define SU_BAR_Y      0.79f
#define SU_BAR_BADGE  62      // ...a tier's badge at either end this big (its count: SU_COUNT_AT)

// The sting's hit (VICTORY's or DEFEAT's) played as its light is born, VS's
// sub-bass hit under it (as loud as it): its loudest lands with the flash and the word.
TRANSIENT static float vi_heard = MATCH_CUE_NONE;   // its clock as last heard (MatchFx_Cue)

// ---------------------------------------------------------------------------
// the sting

// Its sounds on a clock t seconds in (*heard: where it was last heard): its
// hit (QWL_SND_VICTORY, QWL_SND_DEFEAT; QWL_SND_STING_BASS: none but the
// sub-bass), the sub-bass under it.
static void St_Sound(float *heard, qwl_snd_t hit, float t)
{
	float was = MatchFx_Heard(*heard, t);
	MatchFx_Cue(was, t, ST_BIRTH, hit);
	MatchFx_Cue(was, t, ST_BIRTH, QWL_SND_STING_BASS);
	*heard = t;
}

// The word's text, px big.
static qwl_text_t St_Text(float px, color_t c)
{
	qwl_text_t tt = THead(px, c);
	tt.track = 0.04f;
	tt.upper = false;   // (its words in caps as given: a name in them as written)
	return tt;
}

// The word centred across the screen, its capitals' middle at cy, px big.
static void St_Word(float cy, float px, color_t c, const char *word)
{
	qwl_text_t tt = St_Text(px, c);
	UI_TextAt((CW - UI_TextWidth(tt, word)) / 2, cy - UI_CapHeight(tt) / 2, tt, word);
}

// ...its first `lead` characters in white, the rest in c ("NAME WINS": the name a name, WINS the win's).
static void St_WordLed(float cy, float px, color_t c, const char *word, int lead)
{
	qwl_text_t tt = St_Text(px, COL_WHITE);
	char head[64];
	float x = (CW - UI_TextWidth(tt, word)) / 2, y = cy - UI_CapHeight(tt) / 2;
	strlcpy(head, word, min((size_t)lead + 1, sizeof(head)));
	x += UI_TextAt(x, y, tt, head);
	tt.color = c;
	UI_TextAt(x, y, tt, word + strlen(head));
}

// How big word's sizes are drawn: as they are, else all smaller alike so its
// biggest echo fits across the screen (a long name: "BLACK BOOK WINS").
static float St_Fit(const char *word)
{
	float room = CW - 2 * ST_WORD_EDGE, w = UI_TextWidth(St_Text(ST_WORD_PX * ST_ECHO_BIG, COL_WHITE), word);
	return w > room ? room / w : 1;
}

// The sparks flung out along the line at cy with the flash, b seconds since
// the sting's birth: both ways from the middle, fast and slowing, streaked
// with their speed, white-hot cooling to its colour c, going out one by one.
// A win's lift a little as they fly; a loss's are slower and heavier,
// sagging as they go. Light added (the caller's UI_BlendAdd).
static void St_Sparks(qbool won, float cy, float b, color_t c)
{
	int i;
	for (i = 0; i < ST_SPARKS; i++) {
		float born = ST_FLASH_AT + ST_SPARK_BORN * Hash01(i * 3), life = ST_SPARK_LIFE * (0.45f + 0.55f * Hash01(i * 5));
		float tt = b - born, u = tt / life, dir = i % 2 ? 1.0f : -1.0f, v0, dist, speed, x, y, len, a;
		color_t sc = ColorMix(c, COL_WHITE, max(0.0f, 1 - u * 2.5f));   // (white-hot, cooling)
		if (u <= 0 || u >= 1) continue;
		v0 = CW * ST_SPARK_V * (0.25f + 0.75f * Hash01(i * 7)) * (won ? 1.0f : 0.6f);
		dist = v0 / ST_SPARK_DRAG * (1 - (float)exp(-ST_SPARK_DRAG * tt));   // (slowing: drag on it)
		speed = v0 * (float)exp(-ST_SPARK_DRAG * tt);
		x = CW / 2 + dir * (CW * 0.02f * Hash01(i * 11) + dist);
		y = cy + (Hash01(i * 13) - 0.5f) * CH * 0.03f + dist * (float)tan(ST_SPARK_FAN * (Hash01(i * 17) * 2 - 1) * Hash01(i * 23))
		    + (won ? -CH * 0.06f * tt : CH * ST_SPARK_SAG * tt * tt);   // (a win's lift; a loss's sag)
		len = 8 + speed * 0.08f;                          // streaked with its speed
		a = min(1.0f, 1.6f * (1 - u) * (1 - u)) * (u < 0.06f ? u / 0.06f : 1);
		MatchFx_Light(x - dir * len * 0.4f, y, len * 1.3f, 18, "glow-white", c, a * 0.35f);   // its colour round it...
		MatchFx_Light(x - dir * len * 0.4f, y, len, 6 + 3 * Hash01(i * 19), "glow-white", sc, a);
		MatchFx_Light(x, y, 9, 7, "glow-white", COL_WHITE, a * (1 - u));   // ...its hot head
	}
}

// Its light, b seconds since its birth, along the line at cy in colour c: the
// point growing, bursting into a flash across the screen; a ring going out; a
// beam along the line thinning to a thread; sparks flung out along it. Light
// added over the screen.
static void St_Light(qbool won, float cy, float b, color_t c)
{
	float cx = CW / 2, grow = EaseOutCubic(Clamp01(b / ST_POINT_T));
	float pt = grow * (1 - Clamp01((b - ST_FLASH_AT - 0.04f) / 0.06f));
	float fl = b < ST_FLASH_AT ? 0 : b < ST_FLASH_PEAK ? EaseOutCubic((b - ST_FLASH_AT) / (ST_FLASH_PEAK - ST_FLASH_AT))
	         : 1 - EaseInOutCubic(Clamp01((b - ST_FLASH_PEAK) / (ST_FLASH_OUT - ST_FLASH_PEAK)));
	float rk = Clamp01((b - ST_FLASH_AT) / ST_RING_T), rd = CW * 1.7f * EaseOutCubic(rk);
	float bk = Clamp01((b - ST_FLASH_AT) / ST_BEAM_T), beam = b > ST_FLASH_AT ? 1 - EaseInCubic(bk) : 0;
	float bh = CH * ST_BEAM_H * (float)pow(1 - bk, 4) + 4;
	float bloom = Clamp01((b - ST_FLASH_AT) / 0.08f) * (1 - EaseInOutCubic(Clamp01((b - ST_FLASH_PEAK) / ST_BLOOM_T)));
	float sk = Clamp01((b - ST_FLASH_AT) / ST_STREAK_T);
	color_t flash = ColorMix(c, COL_WHITE, won ? 0.75f : 0.3f);
	int i;
	UI_BlendAdd();
	MatchFx_Light(cx, cy, CH * (0.04f + 0.16f * grow), CH * (0.03f + 0.09f * grow), "glow-white", ColorMix(c, COL_WHITE, 0.4f), pt);
	MatchFx_Light(cx, cy, CW * 4.0f, CH * ST_BAND_H, "glow-white", flash, fl);              // the flash: a band right across, white-out...
	MatchFx_Light(cx, cy, CW * 4.0f, CH * ST_BAND_H * 0.6f, "glow-white", flash, fl);
	MatchFx_Light(cx, cy, CW * 1.2f, CH * 0.5f, "glow-white", COL_WHITE, fl * (won ? 1.0f : 0.5f));   // ...hottest in the middle
	MatchFx_Light(cx, cy, CW * 1.1f, CH * 0.55f, "glow-white", c, bloom * 0.9f);             // its colour blooming after it
	MatchFx_Light(cx, cy, CW * 0.6f, CH * 0.3f, "glow-white", c, bloom * 0.7f);
	if (rk > 0 && rk < 1) MatchFx_Light(cx, cy, rd, rd * 0.55f, "ring-soft", flash, (1 - rk) * (1 - rk));
	for (i = 0; sk > 0 && sk < 1 && i < ST_STREAKS; i++) {   // the speed lines: long, thin, some white, some its colour
		float off = (Hash01(i * 13) - 0.5f) * CH * ST_STREAK_SPAN * (1 - 0.5f * sk), len = CW * (0.5f + 0.9f * Hash01(i * 29));
		color_t lc = i % 2 ? COL_WHITE : flash;
		MatchFx_Light(CW * Hash01(i * 41), cy + off, len, 3 + 7 * Hash01(i * 53), "glow-white", lc, (1 - sk) * (1 - sk));
	}
	MatchFx_Light(cx, cy, CW * 2.2f, bh * 2.6f, "glow-white", c, beam * 0.8f);              // the beam: its colour round it...
	MatchFx_Light(cx, cy, CW * 2.0f, bh * 0.5f + 3, "glow-white", won ? COL_WHITE : flash, beam);   // ...a hot core...
	MatchFx_Light(cx, cy, CW * 3.0f, 3, "glow-white", won ? COL_WHITE : flash, beam);           // ...and a thread along it
	St_Sparks(won, cy, b, c);
	UI_BlendNormal();
}

// What a sting says: a win's or a loss's, its word, its colour; the word's
// first `lead` characters white (a name before WINS; 0: none).
typedef struct { qbool won; const char *word; color_t c; int lead; } st_say_t;

// The word, b seconds since the sting's birth: huge in the flash, then at
// its size out of it, white-hot cooling to its colour, its echoes closing in
// on it (fixed sizes, a long word's all smaller alike: St_Fit; fading one
// into the next: no glyphs made a frame); its light breathing behind it
// once it's there.
static void St_Words(const st_say_t *s, float cy, float b)
{
	qbool won = s->won;
	const char *word = s->word;
	color_t c = s->c;
	float giant = Clamp01((b - ST_FLASH_AT) / 0.05f) * (1 - Clamp01((b - ST_FLASH_PEAK - 0.12f) / 0.17f));
	float w = Clamp01((b - ST_WORD_AT) / 0.08f), hot = 1 - EaseInOutCubic(Clamp01((b - ST_WORD_AT) / ST_COOL_T));
	float ek = Clamp01((b - ST_WORD_AT) / ST_ECHO_T), o, k;
	if (giant <= 0 && w <= 0) return;
	k = St_Fit(word);
	if (giant > 0) {
		o = PushAlpha(giant);
		St_Word(cy, ST_GIANT_PX * k, ColorMix(c, COL_WHITE, won ? 0.7f : 0.15f), word);
		PopAlpha(o);
	}
	if (w <= 0) return;
	UI_BlendAdd();
	MatchFx_Light(CW / 2, cy, ST_WORD_PX * 7, ST_WORD_PX * 2.2f, "glow-white", c, w * (0.16f + 0.05f * (float)sin(UI_AnimTime() * 2.2)));
	UI_BlendNormal();
	if (ek < 1) {   // the echoes: the biggest going first, the next after it
		o = PushAlpha(ST_ECHO_A * w * (1 - Clamp01(ek / 0.55f)));
		St_Word(cy, ST_WORD_PX * ST_ECHO_BIG * k, COL_FG_2, word);
		PopAlpha(o);
		o = PushAlpha(ST_ECHO_A * w * Clamp01(ek / 0.15f) * (1 - Clamp01((ek - 0.25f) / 0.75f)));
		St_Word(cy, ST_WORD_PX * 1.2f * k, COL_FG_2, word);
		PopAlpha(o);
	}
	o = PushAlpha(w);
	if (s->lead > 0) St_WordLed(cy, ST_WORD_PX * k, ColorMix(c, COL_WHITE, hot), word, s->lead);
	else St_Word(cy, ST_WORD_PX * k, ColorMix(c, COL_WHITE, hot), word);
	PopAlpha(o);
}

// ---------------------------------------------------------------------------
// the backdrop

// Behind it all, t seconds in: the dark. Under the sting (`sting` of it: going
// as its word does), the menu's ground in its greys, built in from the sides,
// its sides lit in the word's colour c. As the summary comes (g: 0..1), the
// match's backdrop (Draw_MatchBackdrop: the lobby's too).
static void Vi_Backdrop(color_t c, float t, float g, float sting)
{
	float e = EaseOutCubic(Clamp01(t / BD_IN_T)), a = BD_SIDE_A * e * sting;
	UI_Fill(Rect(0, 0, CW, CH), COL_WELL);
	if (sting > 0) Ground_DrawGreys(sting, t * BD_CELLS_PACE);
	if (a > 0) {
		UI_BlendAdd();
		UI_PicTint(Rect(0, 0, CW * BD_SIDE_W, CH), "ramp-x-r", c, a);
		UI_PicTint(Rect(CW * (1 - BD_SIDE_W), 0, CW * BD_SIDE_W, CH), "ramp-x", c, a);
		UI_PicTint(Rect(0, 0, CW * BD_SIDE_W * 0.5f, CH), "edge-glare", c, a);
		UI_PicTint(Rect(CW * (1 - BD_SIDE_W * 0.5f), 0, CW * BD_SIDE_W * 0.5f, CH), "edge-glare-r", c, a);
		UI_BlendNormal();
	}
	Draw_MatchBackdrop(g);
}

// ---------------------------------------------------------------------------
// the summary

victory_elo_t Victory_Elo(const qwl_result_t *r, float k)
{
	qwl_me_t me = QWL_API_Me();
	victory_elo_t v;
	v.known = r->elo_known;
	v.delta = r->elo_known ? r->elo_delta : 0;
	v.before = (r->real ? me.elo : MatchMock_Elo()) - v.delta;
	v.shown = v.before + (int)(v.delta * k + (v.delta < 0 ? -0.5f : 0.5f));
	v.pos = v.before + v.delta * k;
	return v;
}

// A chip: a letter or a count, white on `fill`.
static void Su_Chip(qwl_rect_t r, color_t fill, const char *s)
{
	UI_Card(r, fill);
	UI_TextBox(r, THead(r.h * 0.62f, COL_WHITE), HA_CENTER, VA_MIDDLE, s);
}

// Top left: the mode huge and faint, the word over it.
static void Su_Word(const qwl_result_t *r, qbool won, color_t c, float e)
{
	float x = SU_MARGIN - SU_RISE * (1 - e), o = PushAlpha(e), m;
	qwl_text_t mt = THead(SU_MODE_PX, COL_WHITE), wt = THead(SU_WORD_PX, c);
	m = PushAlpha(SU_MODE_A);
	UI_TextAt(x, SU_TOP, mt, UI_Upper(r->mode));
	PopAlpha(m);
	UI_TextAt(x, SU_TOP + SU_MODE_PX * 0.55f, wt, won ? "VICTORY" : "DEFEAT");
	PopAlpha(o);
}

// ...and the series under it — its score, each map a shot, who took it on a
// chip (yours W, theirs L), a map not played dimmed; not played out (a
// forfeit), how and why under that.
static void Su_Title(const qwl_result_t *r, qbool won, color_t c, float e)
{
	int win = Result_MapWinner(r), us = r->won_us + (win == 1), them = r->won_them + (win == 2);
	int n = max(1, min(r->maps, QWL_MM_SERIES)), i;
	float x = SU_MARGIN - SU_RISE * (1 - e), y = SU_TOP, sy = y + SU_MODE_PX * 0.55f + SU_WORD_PX + 14, o;
	float sw = min((float)SU_SHOT_W, (CW - 2 * SU_MARGIN - (n - 1) * SU_SHOT_GAP) / n);   // (a long series': narrower, on screen)
	qwl_text_t st = TLabel(14, COL_FG_2), nt = TLabel(10, COL_WHITE);
	Su_Word(r, won, c, e);
	o = PushAlpha(e);
	st.track = nt.track = 0.25f;
	UI_TextAt(x, sy, st, va("SERIES   %d - %d", us, them));
	for (i = 0; i < n; i++) {
		qwl_rect_t sh = Rect(x + i * (sw + SU_SHOT_GAP), sy + 22, sw, SU_SHOT_H * sw / SU_SHOT_W);
		int w = r->series_won[i];
		float so = PushAlpha(w ? 1.0f : 0.35f);
		Draw_MapShot(sh, r->series_map[i], NULL);
		UI_TextFit(sh.x + 6, sh.y + sh.h - 6 - UI_CapHeight(nt), nt, sh.w - 12, UI_Upper(r->series_map[i]));
		PopAlpha(so);
		if (w) Su_Chip(Rect(sh.x + sh.w - SU_CHIP - 4, sh.y + 4, SU_CHIP, SU_CHIP), w == 1 ? COL_WIN_DEEP : COL_LOSS_DEEP,
		               w == 1 ? "W" : "L");
	}
	if (r->end_title[0]) {
		qwl_text_t ht = TLabel(14, c), bt = TBody(13, COL_FG);
		ht.track = 0.25f;
		UI_TextAt(x, sy + 22 + SU_SHOT_H + 16, ht, UI_Upper(r->end_title));
		UI_TextFit(x, sy + 22 + SU_SHOT_H + 36, bt, CW * 0.3f, r->end_body);
	}
	PopAlpha(o);
}

void Victory_Word(const qwl_result_t *r, float e)
{
	qbool won = Result_SeriesWon(r);
	Su_Word(r, won, won ? COL_WIN : COL_LOSS, e);
}

// The middle: your tier's emblem lit from above, its name under it on a
// bracket — the emblem first (e1), then the name (e2; 0 while a promotion
// slams its own in), then the bracket drawn out from the middle (e3). A
// promotion's: the emblem this much bigger (landing), this far aside (the
// wind-up's tremble), this much darkened (its light drawn off it).
typedef struct {
	int   ti;
	float e1, e2, e3;
	float scale, dx, dim;
} su_emblem_t;

static void Su_Emblem(const su_emblem_t *em)
{
	int ti = em->ti;
	float e1 = em->e1, e2 = em->e2, e3 = em->e3;
	color_t tc = QWL_RGB(tiers[ti].hex, 255);
	float cx = CW / 2 + em->dx, cy = CH * SU_EMBLEM_Y, sz = SU_EMBLEM * (0.85f + 0.15f * EaseOutBack(e1)) * em->scale;
	float ny = cy + SU_EMBLEM / 2 + 12;
	float by = ny + SU_TIER_PX + 14, half = SU_BRK_W * EaseOutCubic(e3), o;
	qwl_text_t nt = THead(SU_TIER_PX, COL_WHITE);
	color_t lc = QWL_RGB(QWL_HEX_FG_DIM, 255);
	if (e1 > 0) {
		UI_BlendAdd();   // the light from above, a pool round it
		UI_PicTint(Rect(cx - SU_EMBLEM * 0.55f, 0, SU_EMBLEM * 1.1f, cy), "light-band", COL_WHITE, 0.16f * e1);
		MatchFx_Light(cx, cy, SU_EMBLEM * 2.6f, SU_EMBLEM * 2.2f, "glow-white", tc, 0.28f * e1 * (1 - em->dim));
		UI_BlendNormal();
		o = PushAlpha(e1);
		Draw_TierBadge(Rect(cx - sz / 2, cy - sz / 2, sz, sz), ti, true);
		PopAlpha(o);
	}
	if (e2 > 0) {
		o = PushAlpha(e2);
		UI_TextBox(Rect(0, ny + 8 * (1 - e2), CW, SU_TIER_PX), nt, HA_CENTER, VA_MIDDLE, tiers[ti].label);   // (still: the art trembles)
		PopAlpha(o);
	}
	if (e3 > 0) {   // the bracket: out from the middle, dipping under the name
		float in = min(half, (float)SU_BRK_IN), d = SU_BRK_DIP * Clamp01(half / SU_BRK_IN);
		o = PushAlpha(0.7f * e3);
		UI_Line(cx - in, by + d, cx + in, by + d, 1.5f, lc);
		if (half > SU_BRK_IN) {
			float out = SU_BRK_IN + (half - SU_BRK_IN), mid = SU_BRK_IN + 0.3f * (half - SU_BRK_IN);
			UI_Line(cx - SU_BRK_IN, by + d, cx - mid, by, 1.5f, lc);
			UI_Line(cx + SU_BRK_IN, by + d, cx + mid, by, 1.5f, lc);
			UI_Line(cx - mid, by, cx - out, by, 1.5f, lc);
			UI_Line(cx + mid, by, cx + out, by, 1.5f, lc);
		}
		PopAlpha(o);
	}
}

// Top right: your Elo, counting; what it gained or lost on a pill beside it,
// in the word's colour (the server not having said yet: PENDING).
static void Su_Elo(qbool won, const victory_elo_t *v, float e)
{
	float right = CW - SU_MARGIN + SU_RISE * (1 - e), y = SU_TOP + 16, o = PushAlpha(e), pw;
	qwl_text_t lt = TLabel(12, COL_FG_2), nt = THead(SU_ELO_PX, COL_WHITE), pt = THead(17, COL_WHITE);
	const char *num = FmtThousands(v->shown), *pill;
	qwl_rect_t pr;
	lt.track = 0.3f;
	UI_TextBox(Rect(right - 400, y, 400, 14), lt, HA_RIGHT, VA_MIDDLE, "ELO");
	UI_TextBox(Rect(right - 400, y + 16, 400, SU_ELO_PX), nt, HA_RIGHT, VA_MIDDLE, num);
	pill = v->known && v->delta ? va("%s   %+d", won ? "VICTORY" : "DEFEAT", v->shown - v->before) : v->known ? "NO CHANGE" : "PENDING";
	pw = UI_TextWidth(pt, pill) + 28;
	pr = Rect(right - UI_TextWidth(nt, num) - 18 - pw, y + 16 + (SU_ELO_PX - SU_PILL_H) / 2, pw, SU_PILL_H);
	UI_Fill(pr, v->known && v->delta ? (v->delta > 0 ? COL_WIN_DEEP : COL_LOSS_DEEP) : COL_ROW);
	if (!(v->known && v->delta)) pt.color = COL_FG_DIM;
	UI_TextBox(pr, pt, HA_CENTER, VA_MIDDLE, pill);
	PopAlpha(o);
}

// The right: your QWLR over the series, counting up (k: 0..1) in its band's
// colour (the final one's), the band's name under it, its emblem beside it (where Overwatch
// has the hero). Not known yet (the demos' analysis brings it): PENDING.
static void Su_Qwlr(const qwl_result_t *r, float e, float k)
{
	qbool known = r->qwlr >= 0;
	float q = r->qwlr * k, cy = CH * SU_QWLR_Y, ix = CW - SU_MARGIN - SU_QWLR_ICON + SU_RISE * (1 - e), tr = ix - 16, o = PushAlpha(e);
	color_t col = known ? UI_QwlrColor(r->qwlr) : COL_FG_FAINT;   // (its band's from the start: never through the lower ones)
	qwl_text_t lt = TLabel(12, COL_FG_2), nt = THead(48, col), bt = TLabel(12, col);
	lt.track = bt.track = 0.3f;
	UI_Pic(Rect(ix, cy - SU_QWLR_ICON / 2, SU_QWLR_ICON, SU_QWLR_ICON), "icon-qwlr", known ? 1.0f : 0.3f);
	UI_TextBox(Rect(tr - 400, cy - 44, 400, 14), lt, HA_RIGHT, VA_MIDDLE, "QWLR - THIS SERIES");
	UI_TextBox(Rect(tr - 400, cy - 28, 400, 50), nt, HA_RIGHT, VA_MIDDLE, known ? va("%.2f", q) : "-");
	UI_TextBox(Rect(tr - 400, cy + 26, 400, 14), bt, HA_RIGHT, VA_MIDDLE, known ? UI_QwlrTier(r->qwlr) : "PENDING");
	PopAlpha(o);
}

// The left (QWLR's mirror): the Runes this match earned you — the rune, its
// count, the event that boosted it, your balance after — revealed as the web
// does it once the Elo's counted (or when the payout comes in, if later): a
// charge of light at the rune, its landing (a flash, a ring going out, embers
// flung up), the count running up; then the rune's light breathing. The
// payout's the server's own (QWL_API_MatchReward: the ledger's row, asked
// after till it's in); nothing paid, nothing shown. Made up for a mock's
// result (the web's preview amounts: a win's, a loss's).
#define SR_AT        (SU_COUNT_AT + SU_COUNT_T + 0.45f)   // in from here (the summary's seconds)...
#define SR_CHARGE    0.3f    // ...its light drawn in this long, then it lands...
#define SR_COUNT_AT  0.45f   // ...the count running from here over this
#define SR_COUNT_T   1.0f
#define SR_FLASH_T   0.35f   // its landing's flash going over this; the rune popping to its size over this
#define SR_POP_T     0.3f
#define SR_BREATH    1.7     // its light breathing this fast after (radians a second)
#define SR_RUNE_H    84      // the rune this tall, its text this far right of it
#define SR_GAP       18
#define SR_EMBERS    16      // embers flung off it at the landing: this many, living up to this long
#define SR_EMBER_T   1.1f
#define SR_RING_T    0.55f   // the ring out to this many times the rune over this
#define SR_RING_R    2.6f
#define SR_MOCK_WIN  100     // (mock) a win's payout, a loss's, the balance before it
#define SR_MOCK_LOSS 25
#define SR_MOCK_BAL  1237

typedef struct { int runes, balance; char event[48]; float at; } su_pay_t;

TRANSIENT static qwl_reward_t su_rw;          // the match's payout as the server has it...
TRANSIENT static int          su_rw_for = -1; // ...for this report...
TRANSIENT static float        su_rw_at = -1;  // ...in since this second of the summary (-1: not yet)

// The payout (false: none, or not in yet): the server's, asked after till it's
// in, or the mock's made up.
static qbool Su_Payout(const qwl_result_t *r, qbool won, float s, su_pay_t *p)
{
	memset(p, 0, sizeof(*p));
	if (!r->real) {
		p->runes = won ? SR_MOCK_WIN : SR_MOCK_LOSS;
		p->balance = SR_MOCK_BAL + p->runes;
		return true;
	}
	if (su_rw_for != r->report || s < su_rw_at) {   // another match's, or its summary over again
		memset(&su_rw, 0, sizeof(su_rw));
		su_rw_for = r->report;
		su_rw_at = -1;
	}
	if (su_rw.runes <= 0 && r->report > 0) QWL_API_MatchReward(r->report, &su_rw);
	if (su_rw.runes <= 0) return false;
	if (su_rw_at < 0) su_rw_at = s;
	p->runes = su_rw.runes;
	p->balance = su_rw.balance;
	p->at = su_rw_at;
	if (su_rw.event[0]) snprintf(p->event, sizeof(p->event), "%gX %s", su_rw.multiplier, UI_Upper(su_rw.event));
	return true;
}

// The rune's light at (cx, cy), t seconds into the reveal: drawn in, the
// landing's flash, ring and embers, then breathing.
static void Su_RuneLight(float cx, float cy, float t)
{
	float ch = Clamp01(t / SR_CHARGE), land = t - SR_CHARGE, ring = Clamp01(land / SR_RING_T);
	float flash = land < 0 ? 0 : 1 - Clamp01(land / SR_FLASH_T), rd = SR_RUNE_H * SR_RING_R * EaseOutCubic(ring);
	float breath = 0.5f + 0.5f * (float)sin(UI_AnimTime() * SR_BREATH);
	int i;
	UI_BlendAdd();
	MatchFx_Light(cx, cy, SR_RUNE_H * 2.2f, SR_RUNE_H * 2.2f, "glow-white", COL_EMBER_HALO,
	              land < 0 ? 0.5f * ch * ch : 0.3f + 0.08f * breath + 0.4f * flash);
	MatchFx_Light(cx, cy, SR_RUNE_H * 1.1f, SR_RUNE_H * 1.1f, "glow-white", COL_EMBER_CORE, 0.9f * flash);
	if (ring > 0 && ring < 1) MatchFx_Light(cx, cy, rd, rd, "ring-soft", COL_EMBER_AMBER, (1 - ring) * (1 - ring) * 0.8f);
	for (i = 0; i < SR_EMBERS; i++) {   // flung out and up, slowing, going out
		float life = SR_EMBER_T * (0.55f + 0.45f * Hash01(i * 5)), u = land / life, a = (float)M_PI * (0.15f + 0.7f * Hash01(i * 3));
		float v = SR_RUNE_H * (1.2f + 1.6f * Hash01(i * 7)), tt = EaseOutCubic(Clamp01(u)) * life, d = 3 + 4 * Hash01(i * 11);
		if (u <= 0 || u >= 1) continue;
		MatchFx_Light(cx + (float)cos(a) * v * tt * (i % 2 ? 1 : -1), cy - (float)sin(a) * v * tt, d, d * 2.5f, "glow-white",
		              ColorMix(COL_EMBER_CORE, COL_EMBER_AMBER, Hash01(i * 13)), (1 - u) * 0.95f);
	}
	UI_BlendNormal();
}

// The payout, s seconds into the summary: the rune in its light, beside it
// RUNES EARNED over the count, the event's boost and your balance under it
// (laid out as QWLR is, mirrored).
static void Su_Runes(const qwl_result_t *r, qbool won, float s)
{
	su_pay_t p;
	float t, k, rh, rw, x = SU_MARGIN, cy = CH * SU_QWLR_Y, tx, o;
	qwl_text_t lt = TLabel(12, COL_FG_2), nt = THead(48, COL_CREAM), et = TLabel(12, COL_WIN);
	qwl_text_t bt = TLabel(12, COL_FG_DIM);
	if (!Su_Payout(r, won, s, &p) || (t = s - max(SR_AT, p.at)) <= 0) return;
	k = EaseOutCubic(Clamp01((t - SR_COUNT_AT) / SR_COUNT_T));
	rh = SR_RUNE_H * (t < SR_CHARGE ? 0.7f + 0.15f * (t / SR_CHARGE) : 0.85f + 0.15f * EaseOutBack(Clamp01((t - SR_CHARGE) / SR_POP_T)));
	rw = rh * QWL_RUNE_ASPECT;
	tx = x + SR_RUNE_H * QWL_RUNE_ASPECT + SR_GAP;
	Su_RuneLight(x + SR_RUNE_H * QWL_RUNE_ASPECT / 2, cy, t);
	o = PushAlpha(ArriveIn(t, 0, SR_CHARGE));
	UI_Pic(Rect(x + (SR_RUNE_H * QWL_RUNE_ASPECT - rw) / 2, cy - rh / 2, rw, rh), "rune", 1.0f);
	PopAlpha(o);
	o = PushAlpha(ArriveIn(t, SR_CHARGE, SU_IN_T));
	lt.track = et.track = bt.track = 0.3f;
	UI_TextBox(Rect(tx, cy - 44, 400, 14), lt, HA_LEFT, VA_MIDDLE, "RUNES EARNED");
	UI_TextBox(Rect(tx, cy - 28, 400, 50), nt, HA_LEFT, VA_MIDDLE, va("+%d", (int)(p.runes * k + 0.5f)));
	if (p.event[0]) UI_TextBox(Rect(tx, cy + 26, 400, 14), et, HA_LEFT, VA_MIDDLE, p.event);
	if (p.balance >= 0)
		UI_TextBox(Rect(tx, cy + (p.event[0] ? 46 : 26), 400, 14), bt, HA_LEFT, VA_MIDDLE, va("%s TOTAL", FmtThousands(p.balance)));
	PopAlpha(o);
}

// A tier's place on the way from tier ti to the next (0..1).
static float Su_TierK(int ti, float v)
{
	int next = ti - 1;
	return next >= 1 ? Clamp01((v - tiers[ti].min) / (tiers[next].min - tiers[ti].min)) : 1;
}

// The foot: the way to the next tier, your tier's badge at its left and the
// next's at its right, each one's first point under it; how far along it is
// over it, how far to go. The bar rounded, its groove dark, filled to where
// you were in your tier's colour and this series' part of it in the word's
// (counted in with the Elo), lit along its length; a light sweeping it now and
// then; its head marked, your Elo under the mark, the head lit — brighter,
// throwing sparks, while it counts. A promotion's blast flashes it.
#define SB_H        14      // the bar this thick (its ends round)...
#define SB_MARK     7       // ...its head's mark out this far either side of it, this wide
#define SB_MARK_W   2
#define SB_SWEEP_A  2.3     // ...a light along it every this many seconds and every this many (two, out of step: no beat to it)
#define SB_SWEEP_B  3.7
#define SB_SWEEP_W  70      // ...its light this wide
#define SB_SPARKS   6       // ...a counting head's sparks, flying back off it this far, over this
#define SB_SPARK_D  26
#define SB_SPARK_T  0.6f
#define SB_LABEL    6       // ...the Elos under the badges and the mark this far under them, in this much either side
#define SB_LABEL_W  40
#define SB_BADGE_GAP 16     // ...the badges this far off its ends, its headline this far over it
#define SB_HEAD_UP  26
#define SB_BREATH   1.9f    // ...its head breathing this fast once it's still (radians a second)

typedef struct {   // the bar laid out
	qwl_rect_t bar;
	int   ti;              // the tier it's in (tiers[]), the next's ti - 1
	float lo, hi, at;      // where you were, where this series took you, where the count is (0..1 of the tier)
	qbool counting;
	color_t c, tc;         // the word's colour (this series' part), the tier's (where you were)
} sb_t;

// Its ends: each tier's badge, its first point under it; over it, how far
// along, how far to go.
static void Sb_Ends(const sb_t *b, const victory_elo_t *v)
{
	qwl_rect_t bar = b->bar;
	int next = b->ti - 1;
	float cy = bar.y + SB_H / 2, by = cy + SU_BAR_BADGE / 2 + SB_LABEL, hy = bar.y - SB_HEAD_UP;
	qwl_text_t lt = TLabel(14, COL_WHITE), pt = TLabel(14, b->c), rt = TLabel(12, COL_FG_2), et = THead(15, COL_FG_2);
	const char *head = "RANK PROGRESS:  ";
	lt.track = pt.track = rt.track = 0.2f;
	et.track = 0.04f;
	Draw_TierBadge(Rect(bar.x - SU_BAR_BADGE - SB_BADGE_GAP, cy - SU_BAR_BADGE / 2, SU_BAR_BADGE, SU_BAR_BADGE), b->ti, false);
	UI_TextBox(Rect(bar.x - SU_BAR_BADGE - SB_BADGE_GAP - SB_LABEL_W, by, SU_BAR_BADGE + 2 * SB_LABEL_W, 16), et, HA_CENTER, VA_TOP,
	           FmtThousands(tiers[b->ti].min));
	if (next >= 1) {
		Draw_TierBadge(Rect(bar.x + bar.w + SB_BADGE_GAP, cy - SU_BAR_BADGE / 2, SU_BAR_BADGE, SU_BAR_BADGE), next, false);
		UI_TextBox(Rect(bar.x + bar.w + SB_BADGE_GAP - SB_LABEL_W, by, SU_BAR_BADGE + 2 * SB_LABEL_W, 16), et, HA_CENTER, VA_TOP,
		           FmtThousands(tiers[next].min));
	}
	UI_TextAt(bar.x, hy, lt, head);
	UI_TextAt(bar.x + UI_TextWidth(lt, head), hy, pt, va("%d%%", (int)(b->at * 100 + 0.5f)));
	UI_TextBox(Rect(bar.x, hy, bar.w, UI_CapHeight(rt)), rt, HA_RIGHT, VA_TOP,
	           next >= 1 ? va("%d TO %s", max(0, tiers[next].min - v->shown), tiers[next].label) : "THE TOP TIER");
}

// Its fill: the groove, where you were (the tier's colour), this series' part
// (the word's), lit along it — round at its start, cut square at its head
// (each run drawn round past the cut, cut there); a light sweeping it now and
// then; a promotion's blast flashing it.
static void Sb_Fill(const sb_t *b, float flash)
{
	qwl_rect_t bar = b->bar, fill = Rect(bar.x, bar.y, bar.w * b->hi, SB_H), lit = Rect(bar.x, bar.y, fill.w + SB_H, SB_H);
	float rad = SB_H / 2.0f, x = bar.x, y = bar.y, w = bar.w;
	int i;
	UI_NineSlice(bar, rad, "rr-bg", 1.0f);
	if (b->hi <= 0.001f) return;
	UI_PicTint(Rect(fill.x - 8, fill.y - 9, fill.w + 16, SB_H + 18), "glow-line", b->c, b->counting ? 0.6f : 0.35f);
	UI_ClipBegin(fill);
	if (b->lo > 0.001f) UI_NineSliceTint(Rect(x, y, w * b->lo + SB_H, SB_H), rad, "rr-white", b->tc, 0.85f);
	if (b->hi > b->lo) {   // (round at the bar's start when it's the first of it, cut where it meets the rest)
		float gx = b->lo > 0.001f ? x + w * b->lo - SB_H : x;
		UI_ClipBegin(Rect(x + w * b->lo, y, w * (b->hi - b->lo), SB_H));
		UI_NineSliceTint(Rect(gx, y, x + w * b->hi + SB_H - gx, SB_H), rad, "rr-white", b->c, 0.95f);
		UI_ClipEnd();
	}
	UI_PicRoundedTintAt(lit, lit, "ramp-x", COL_WHITE, rad, 0.25f);   // (its length lit, brighter toward the head)
	UI_BlendAdd();
	for (i = 0; i < 2; i++) {
		double per = i ? SB_SWEEP_B : SB_SWEEP_A, u = fmod(UI_AnimTime() / per + i * 0.43, 1.0) * 1.6 - 0.3;
		if (u <= 0 || u >= 1) continue;
		MatchFx_Light(fill.x + fill.w * (float)u, y + SB_H / 2, SB_SWEEP_W, SB_H * 3, "glow-white", COL_WHITE,
		              0.55f * (float)sin(M_PI * u));
	}
	if (flash > 0) UI_Fill(fill, QWL_RGB(0xffffff, (int)(220 * flash)));   // a promotion's blast
	UI_BlendNormal();
	UI_ClipEnd();
}

// Its head: lit (breathing once it's still; counting, brighter, sparks flying
// back off it), marked, your Elo under the mark (kept over the bar).
static void Sb_Head(const sb_t *b, const victory_elo_t *v)
{
	qwl_rect_t bar = b->bar;
	float hx = bar.x + bar.w * b->at, cy = bar.y + SB_H / 2, k = b->counting ? 1 : 0.5f + 0.5f * (float)sin(UI_AnimTime() * SB_BREATH), mw;
	qwl_text_t mt = THead(17, COL_WHITE);
	const char *mine = FmtThousands(v->shown);
	int i;
	mt.track = 0.04f;
	UI_BlendAdd();
	MatchFx_Light(hx, cy, b->counting ? 90 : 60, SB_H * (b->counting ? 4.0f : 3.0f), "glow-white", b->c, 0.35f + 0.45f * k);
	for (i = 0; b->counting && i < SB_SPARKS; i++) {
		float ph = (float)fmod(UI_AnimTime() / SB_SPARK_T + i * 0.618, 1.0);
		float sx = hx - SB_SPARK_D * ph, sy = cy + (float)sin(i * 2.1 + ph * 4) * SB_H * ph;
		UI_PicTint(RCentered(Rect(sx, sy, 0, 0), 5, 5), "mote-diamond", i % 2 ? COL_WHITE : b->c, 1 - ph);
	}
	UI_BlendNormal();
	UI_Fill(Rect(hx - SB_MARK_W / 2.0f, bar.y - SB_MARK, SB_MARK_W, SB_H + 2 * SB_MARK), COL_WHITE);
	mw = UI_TextWidth(mt, mine) / 2;
	hx = bound(bar.x + mw, hx, bar.x + bar.w - mw);
	UI_TextBox(Rect(hx - 100, bar.y + SB_H + SB_MARK + SB_LABEL, 200, 18), mt, HA_CENTER, VA_TOP, mine);
}

static void Su_Bar(color_t c, const victory_elo_t *v, float e, float flash)
{
	sb_t b;
	float w = CW * SU_BAR_W, o = PushAlpha(e);
	b.bar = Rect((CW - w) / 2, CH * SU_BAR_Y + SU_RISE * (1 - e), w, SB_H);
	b.ti = TierFor((int)floorf(v->pos));
	b.lo = Su_TierK(b.ti, min((float)v->before, v->pos));
	b.hi = Su_TierK(b.ti, max((float)v->before, v->pos));
	b.at = Su_TierK(b.ti, v->pos);
	b.counting = v->shown != v->before + v->delta && v->delta;
	b.c = c;
	b.tc = QWL_RGB(tiers[b.ti].hex, 255);
	Sb_Ends(&b, v);
	Sb_Fill(&b, flash);
	Sb_Head(&b, v);
	PopAlpha(o);
}


// The middle, a game with no rating to show (no tier, no Elo, no way to the
// next): a Quick Play game's (none at stake), a placement game's (yours
// hidden till they're done): what it was, lit from above as the emblem is,
// then what that means under it (the website's words).
#define SU_QP_PX      72      // what it was this big; what it means this big, this far under it
#define SU_QP_BODY_PX 18
#define SU_QP_GAP     22

static void Su_Unrated(const qwl_result_t *r, float e1, float e2)
{
	const char *title = r->quick_play ? "QUICK PLAY" : r->placement_done ? "PLACEMENTS COMPLETE" : "PLACEMENT MATCH";
	const char *body = r->quick_play ? "This match doesn't move your ladder rating."
	                 : r->placement_done ? "Your rank has been decided - it's revealed as you continue."
	                 : "Your points stay hidden until your placements are done.";
	float cx = CW / 2, cy = CH * SU_EMBLEM_Y, o;
	qwl_text_t tt = THead(SU_QP_PX, COL_WHITE), bt = TBody(SU_QP_BODY_PX, COL_FG_DIM);
	tt.track = 0.04f;
	if (e1 > 0) {
		UI_BlendAdd();   // the light from above
		UI_PicTint(Rect(cx - SU_EMBLEM * 0.55f, 0, SU_EMBLEM * 1.1f, cy), "light-band", COL_WHITE, 0.16f * e1);
		UI_BlendNormal();
		o = PushAlpha(e1);
		UI_TextBox(Rect(0, cy - SU_QP_PX / 2 + SU_RISE * (1 - e1), CW, SU_QP_PX), tt, HA_CENTER, VA_MIDDLE, title);
		PopAlpha(o);
	}
	if (e2 > 0) {
		o = PushAlpha(e2);
		UI_TextBox(Rect(0, cy + SU_QP_PX / 2 + SU_QP_GAP, CW, SU_QP_BODY_PX + 4), bt, HA_CENTER, VA_MIDDLE, body);
		PopAlpha(o);
	}
}

// A rated game's parts: your tier's emblem, your Elo, the way to the next
// tier, a promotion's beats round the emblem as the count crosses the line
// (qwl_match_rankup.c). When the way on comes in (the summary's seconds).
static float Su_Rated(const qwl_result_t *r, qbool won, color_t c, float s)
{
	rankup_t ru;
	rankup_look_t look;
	victory_elo_t v = Rankup_Count(r, s, &ru);
	su_emblem_t em;
	Rankup_Look(&ru, s, &look);
	Rankup_Under(&ru, s);
	em.ti = TierFor(v.shown);
	em.e1 = ArriveIn(s, 0, SU_IN_T);
	em.e2 = look.slams_name ? 0 : ArriveIn(s, 0.15f, SU_IN_T);   // (the new tier's name: Rankup_Over slams its own in)
	em.e3 = ArriveIn(s, 0.25f, 0.6f);
	em.scale = look.scale;
	em.dx = look.dx;
	em.dim = look.dim;
	Su_Emblem(&em);
	Rankup_Over(&ru, s);
	Su_Elo(won, &v, ArriveIn(s, 0.3f, SU_IN_T));
	Su_Bar(c, &v, ArriveIn(s, 0.5f, SU_IN_T), look.flash);
	return ru.on ? look.way_on : 0.9f;   // (a rank-up's once it's landed)
}

// The summary, s seconds since it began: each part coming in after the last.
static void Su_Draw(const qwl_result_t *r, qbool won, color_t c, float s)
{
	static const match_button_t buttons[] = { { HIT_AFTER_REQUEUE, BTN_MUTED, "REQUEUE" }, { HIT_AFTER_NEXT, BTN_PRIMARY, "NEXT" } };
	float way_on = 0.9f;
	if (r->quick_play || r->placement) Su_Unrated(r, ArriveIn(s, 0, SU_IN_T), ArriveIn(s, 0.15f, SU_IN_T));
	else way_on = Su_Rated(r, won, c, s);
	Su_Title(r, won, c, ArriveIn(s, 0.1f, SU_IN_T));
	Su_Qwlr(r, ArriveIn(s, 0.4f, SU_IN_T), ArriveIn(s, SU_COUNT_AT, SU_COUNT_T));
	Su_Runes(r, won, s);
	MatchFx_FootButtons(buttons, 2, ArriveIn(s, way_on, SU_IN_T));
}

// ---------------------------------------------------------------------------
// over the game at its end (the screen down)

// The sting over the game going on slowed under it, darkened (nothing on the
// dark: the game shows through), the word held.
#define OV_DIM    0.5f    // the dark this deep, coming in over this
#define OV_DIM_T  0.5f

TRANSIENT static float ov_heard = MATCH_CUE_NONE;   // its clock as last heard (MatchFx_Cue)

void Victory_Overlay(qbool won, float t)
{
	color_t c = won ? COL_WIN : COL_LOSS;
	float b = t - ST_BIRTH;
	St_Sound(&ov_heard, won ? QWL_SND_VICTORY : QWL_SND_DEFEAT, t);
	UI_Fill(Rect(0, 0, CW, CH), QWL_RGB(HEX_BLACK, (int)(255 * OV_DIM * EaseOutCubic(Clamp01(t / OV_DIM_T)))));
	if (b <= 0) return;
	{
		st_say_t say = { won, won ? "VICTORY" : "DEFEAT", c, 0 };
		St_Light(won, CH * ST_Y, b, c);
		St_Words(&say, CH * ST_Y, b);
	}
}

void Victory_OverlayNamed(const char *word, int lead, color_t c, qwl_snd_t hit, float t)
{
	float b = t - ST_BIRTH;
	st_say_t say = { true, word, c, lead };
	St_Sound(&ov_heard, hit, t);
	UI_Fill(Rect(0, 0, CW, CH), QWL_RGB(HEX_BLACK, (int)(255 * OV_DIM * EaseOutCubic(Clamp01(t / OV_DIM_T)))));
	if (b <= 0) return;
	St_Light(true, CH * ST_Y, b, c);
	St_Words(&say, CH * ST_Y, b);
}

// ---------------------------------------------------------------------------
// the play of the game (over its replay: the screen down)

// The title: in from the left on a band of the accent's colour (a light
// sweeping across it), the player under it on black, then off to the right.
#define PT_X          0.07f   // this far in (of the width), the band's middle this far down (clear of the play in the middle)...
#define PT_Y          0.27f
#define PT_IN_AT      0.25f   // ...in from here over this, sliding this far...
#define PT_IN_T       0.45f
#define PT_SLIDE      90
#define PT_OFF_AT     2.8f    // ...off from here, over PT_IN_T
#define PT_TITLE_PX   64
#define PT_NAME_PX    30
#define PT_PAD        18      // the band this much round its words; the name's strip this far under it
#define PT_NAME_GAP   8
#define PT_SWEEP_AT   0.5f    // the light across it from here, over this
#define PT_SWEEP_T    0.8f
// Round it: a bar across the top (this tall, of the height, in over
// PT_BAR_T; none at the foot, where the game's HUD is). In it, at its left, a
// recording's red dot pulsing and REPLAY, the tag after them from PT_TAG_AT;
// at its right ESC's way out, a keycap this tall. All of it going over the
// last PT_OUT_T. The announcer saying "play of the game" as the title comes
// in, VS's sub-bass under it.
#define PT_BAR_H      0.085f
#define PT_BAR_T      0.4f
#define PT_DOT_R      7       // the dot's radius, its glow this many times it; REPLAY this big, this far after it...
#define PT_DOT_GLOW   4.0f
#define PT_REC_PX     18
#define PT_REC_GAP    12
#define PT_TAG_GAP    34      // ...the tag this far after REPLAY
#define PT_TAG_AT     3.1f
#define PT_TAG_PX     14
#define PT_KEY_H      38
#define PT_OUT_T      0.5f

TRANSIENT static float pt_heard = MATCH_CUE_NONE;   // its clock as last heard (MatchFx_Cue)

static void Pt_Title(const char *name, float t)
{
	qwl_text_t tt = THead(PT_TITLE_PX, COL_WHITE), nt = THead(PT_NAME_PX, COL_WHITE);
	const char *title = "PLAY OF THE GAME";
	float in = ArriveIn(t, PT_IN_AT, PT_IN_T), off = EaseInCubic(Clamp01((t - PT_OFF_AT) / PT_IN_T));
	float x = CW * PT_X - PT_SLIDE * (1 - in) + PT_SLIDE * off, cap = UI_CapHeight(tt), ncap = UI_CapHeight(nt);
	float bw = UI_TextWidth(tt, title) + 2 * PT_PAD, bh = cap + 2 * PT_PAD, u = Clamp01((t - PT_SWEEP_AT) / PT_SWEEP_T), o;
	qwl_rect_t band = Rect(x, CH * PT_Y - bh / 2, bw * EaseOutCubic(in), bh);
	qwl_rect_t strip = Rect(x, band.y + bh + PT_NAME_GAP, UI_TextWidth(nt, name) + 2 * PT_PAD, ncap + PT_PAD);
	if (in * (1 - off) <= 0) return;
	o = PushAlpha(in * (1 - off));
	UI_BlendAdd();
	MatchFx_Light(x + bw / 2, band.y + bh / 2, bw * 1.5f, bh * 3, "glow-white", COL_ACCENT, 0.35f);   // its colour round it
	UI_BlendNormal();
	UI_Fill(band, COL_ACCENT);
	UI_PicTint(band, "ramp-x", COL_ACCENT_DEEP, 0.8f);   // (deepening to its end)
	UI_ClipBegin(band);
	UI_TextAt(x + PT_PAD, band.y + PT_PAD, tt, title);
	if (u > 0 && u < 1) {   // the light across it
		UI_BlendAdd();
		MatchFx_Light(band.x - bh + (bw + 2 * bh) * EaseInOutCubic(u), band.y + bh / 2, bh * 1.2f, bh * 2, "glow-white", COL_WHITE,
		              0.8f * (float)sin(M_PI * u));
		UI_BlendNormal();
	}
	UI_ClipEnd();
	UI_Fill(Rect(strip.x, strip.y, strip.w * EaseOutCubic(ArriveIn(t, PT_IN_AT + 0.12f, PT_IN_T)), strip.h), COL_BLACK);
	UI_TextAt(strip.x + PT_PAD, strip.y + PT_PAD / 2, nt, name);
	PopAlpha(o);
}

void Potg_Draw(const char *who, float t, float secs)
{
	float bars = EaseOutCubic(Clamp01(t / PT_BAR_T)) * (1 - EaseInOutCubic(Clamp01((t - (secs - PT_OUT_T)) / PT_OUT_T)));
	float bh = CH * PT_BAR_H * bars, tag = ArriveIn(t, PT_TAG_AT, PT_IN_T) * bars, x = CW * PT_X + PT_DOT_R, o, was;
	const char *name = QwPlain(who);
	qwl_text_t kt = TLabel(PT_TAG_PX, COL_ACCENT), nt = TName(PT_TAG_PX + 8, COL_WHITE), rt = THead(PT_REC_PX, COL_WHITE);
	was = MatchFx_Heard(pt_heard, t);
	MatchFx_Cue(was, t, PT_IN_AT, QWL_SND_POTG);
	MatchFx_Cue(was, t, PT_IN_AT, QWL_SND_VS_BASS);
	pt_heard = t;
	UI_Fill(Rect(0, 0, CW, bh), COL_BLACK);
	Pt_Title(name, t);
	if (bars <= 0) return;
	o = PushAlpha(bars);
	UI_BlendAdd();
	MatchFx_Light(x, bh / 2, PT_DOT_R * PT_DOT_GLOW, PT_DOT_R * PT_DOT_GLOW, "glow-white", COL_LOSS, 0.6f * UI_PulseK());   // its glow
	UI_BlendNormal();
	UI_Circle(x, bh / 2, PT_DOT_R, UI_Pulse(QWL_HEX_LOSS, 90));
	rt.track = 0.12f;
	x += PT_DOT_R + PT_REC_GAP;
	UI_TextBox(Rect(x, 0, CW, bh), rt, HA_LEFT, VA_MIDDLE, "REPLAY");
	x += UI_TextWidth(rt, "REPLAY") + PT_TAG_GAP;
	UI_Keycap(CW * (1 - PT_X) - UI_KeycapWidth(PT_KEY_H, "ESC", "SKIP"), bh / 2, PT_KEY_H, "ESC", "SKIP");
	PopAlpha(o);
	if (tag <= 0) return;
	kt.track = 0.3f;
	o = PushAlpha(tag);
	UI_TextBox(Rect(x, 0, CW, bh), kt, HA_LEFT, VA_MIDDLE, "PLAY OF THE GAME");
	UI_TextBox(Rect(x + UI_TextWidth(kt, "PLAY OF THE GAME") + 16, 0, CW, bh), nt, HA_LEFT, VA_MIDDLE, name);
	PopAlpha(o);
}

// ---------------------------------------------------------------------------
// the line-up (the screen up, over the game held still)

// On the match's backdrop (the summary's, the lobby's), the sides in one
// row, the one that took it first, lit, the other dimmed: each player as
// PLAY's hero (yours in the gear you picked; his eyes on the pointer),
// standing in a pool of light on a polished floor, a card under them with
// their portrait, name and frags.
#define LU_SLOT_MAX   340     // a player's room across, at most; the sides this far apart, the row this far in at least
#define LU_SIDE_GAP   80
#define LU_MARGIN     60
#define LU_FOOT_Y     0.71f   // their feet this far down (of the height)
#define LU_HERO       1.15f   // the hero this many times his room tall...
#define LU_HERO_MAX   0.52f   // ...at most this much of the height
#define LU_CARD_W     200     // the card at most this wide, this tall, this far under the feet...
#define LU_CARD_H     110
#define LU_CARD_GAP   26
#define LU_FACE       48      // ...its portrait this big, this far down it
#define LU_FACE_Y     10
#define LU_HEAD_Y     0.06f   // each side's head this far down: what it did, its name, its frags
#define LU_IN_AT      0.3f    // each in from here, one after another this far apart, over this, rising this far
#define LU_IN_STEP    0.08f
#define LU_IN_T       0.6f
#define LU_RISE       30
#define LU_BEATEN_LIT 0.2f    // the beaten side lit this much, its cards darkened this much
#define LU_BEATEN_DIM 0.3f
#define LU_TURN       18      // each turned to the middle up to this much (degrees: the row's ends)

TRANSIENT static float lu_heard = MATCH_CUE_NONE;     // its clock as last heard (MatchFx_Cue)
TRANSIENT static qwl_gaze_t lu_look[QWL_MM_PLAYERS];  // each hero's eyes on the pointer
TRANSIENT static double lu_last;                      // its last frame (UI_Now): their eyes move by the time since

// A player's place in the row: its middle, its feet, its room across; drawn
// at this much of the screen's pixels (several on it: the frame's atlas
// fits them all); on the beaten side.
typedef struct {
	float x, foot, room, sample;
	qbool beaten;
} lu_spot_t;

// Player p (the i-th in the row) at s, e (0..1) of the way in, dt seconds
// since the last frame.
static void Lu_Player(const qwl_result_player_t *p, const lu_spot_t *s, float e, int i, float dt)
{
	float h = min(s->room * LU_HERO, CH * LU_HERO_MAX), rise = LU_RISE * (1 - e), y = s->foot + rise;
	float yaw = LU_TURN * (s->x - CW / 2) / (CW / 2), cw = min((float)LU_CARD_W, s->room - 12), o;   // (0 faces you)
	color_t pool = s->beaten ? COL_FG_FAINT : COL_WIN, fill = s->beaten ? ColorMix(COL_ROW, COL_BLACK, LU_BEATEN_DIM) : COL_ROW;
	color_t name = p->me ? COL_GOLD : s->beaten ? COL_FG_2 : COL_WHITE;
	qwl_rect_t card = Rect(s->x - cw / 2, s->foot + LU_CARD_GAP + rise, cw, LU_CARD_H);
	qwl_text_t nt = TName(s->room < 160 ? 14 : 17, name), ft = TLabel(12, s->beaten ? COL_FG_2 : COL_WHITE);
	const char *wear = p->me ? Hero_WearList(-1) : NULL;   // (yours: as you're dressed)
	Draw_HeroGlow(s->x, y, h, pool, e * (s->beaten ? 0.4f : 1));
	UI_ModelSample(s->sample);
	if (s->beaten) UI_ModelLit(LU_BEATEN_LIT);
	Draw_Hero(s->x, y, h, yaw, s->beaten ? COL_FG_2 : COL_WIN, &lu_look[i], (unsigned)i + 1, wear, dt, e);
	o = PushAlpha(e);
	UI_Card(card, fill);
	if (p->me) UI_NineSliceTint(card, QWL_RADIUS_SOFT, "rim-white", COL_GOLD, 1.0f);   // you, edged
	UI_AvatarSquare(Rect(s->x - LU_FACE / 2, card.y + LU_FACE_Y, LU_FACE, LU_FACE), p->avatar, 1.0f);
	UI_TextBox(Rect(card.x + 6, card.y + LU_FACE_Y + LU_FACE + 6, card.w - 12, 22), nt, HA_CENTER, VA_MIDDLE, QwPlain(p->name));
	ft.track = 0.3f;
	UI_TextBox(Rect(card.x, card.y + LU_FACE_Y + LU_FACE + 30, card.w, 14), ft, HA_CENTER, VA_MIDDLE,
	           va("%d FRAGS", p->stat[RC_FRAGS]));
	PopAlpha(o);
}

// A side's head over its players, its middle at cx: what it did, its name
// (a clan's: in its kit's two colours, the beaten side's settled darker),
// its frags.
static void Lu_Head(const qwl_result_t *r, int team, float cx, qbool beaten, float e)
{
	qwl_text_t kt = TLabel(13, beaten ? COL_LOSS : COL_WIN), nt = THead(36, beaten ? COL_FG_2 : COL_WHITE), ft = TLabel(12, COL_FG_2);
	float y = CH * LU_HEAD_Y, o = PushAlpha(e);
	qwl_match_side_t sd = Match_Side(team == 2);
	if (beaten) { sd.top = ColorMix(sd.top, COL_BG, LU_BEATEN_DIM); sd.pants = ColorMix(sd.pants, COL_BG, LU_BEATEN_DIM); }
	kt.track = ft.track = 0.3f;
	UI_TextBox(Rect(cx - CW / 4, y, CW / 2, 16), kt, HA_CENTER, VA_MIDDLE, beaten ? "DEFEATED" : "WINNERS");
	MatchFx_KitText(Rect(cx - CW / 4, y + 20, CW / 2, 40), nt, HA_CENTER, &sd, QwPlain(r->side[team - 1]));
	UI_TextBox(Rect(cx - CW / 4, y + 64, CW / 2, 14), ft, HA_CENTER, VA_MIDDLE, va("%d FRAGS", Result_Frags(r, team)));
	PopAlpha(o);
}

void Lineup_Draw(const qwl_result_t *r, float t)
{
	int won = Result_MapWinner(r) == 2 ? 2 : 1, order[QWL_MM_PLAYERS], n = 0, nw, i;
	float room, x0, e = ArriveIn(t, 0, LU_IN_T), dt = lu_last ? (float)min(0.1, UI_Now() - lu_last) : 0;
	MatchFx_Cue(MatchFx_Heard(lu_heard, t), t, LU_IN_AT, QWL_SND_WHOOSH);
	lu_heard = t;
	lu_last = UI_Now();
	for (i = 0; i < r->n; i++) if (r->p[i].team == won) order[n++] = i;
	nw = n;
	for (i = 0; i < r->n; i++) if (r->p[i].team != won) order[n++] = i;
	Draw_MatchBackdrop(e);
	if (!n) return;
	room = min((float)LU_SLOT_MAX, (CW - 2 * LU_MARGIN - LU_SIDE_GAP) / (float)n);
	x0 = (CW - room * n - (nw < n ? LU_SIDE_GAP : 0)) / 2;
	if (nw) Lu_Head(r, won, x0 + room * nw / 2, false, e);
	if (nw < n) Lu_Head(r, 3 - won, x0 + room * nw + LU_SIDE_GAP + room * (n - nw) / 2, true, e);
	for (i = 0; i < n; i++) {
		lu_spot_t s = { x0 + room * (i + 0.5f) + (i >= nw ? LU_SIDE_GAP : 0), CH * LU_FOOT_Y, room, n > 4 ? 0.6f : 1, i >= nw };
		Lu_Player(&r->p[order[i]], &s, ArriveIn(t, LU_IN_AT + LU_IN_STEP * i, LU_IN_T), i, dt);
	}
}

// ---------------------------------------------------------------------------
// VICTORY / DEFEAT

// The summary on its own (its sting seen already, over the game's end): out
// of black over SO_IN_T, the match's backdrop coming up under it (as the
// sting's going brings it), its parts in from SO_PARTS_AT, a whoosh with them.
#define SO_IN_T      0.8f
#define SO_PARTS_AT  0.45f

TRANSIENT static float so_heard = MATCH_CUE_NONE;   // its clock as last heard (MatchFx_Cue)

qbool Victory_Holds(const qwl_result_t *r, float t)
{
	return Rankup_Holds(r, t - ST_BIRTH - ST_SUM_AT);
}

qbool Victory_SummaryHolds(const qwl_result_t *r, float t)
{
	return Rankup_Holds(r, t - SO_PARTS_AT);
}

void Victory_Summary(const qwl_result_t *r, float t)
{
	qbool won = Result_SeriesWon(r);
	color_t c = won ? COL_WIN : COL_LOSS;
	float black = 1 - EaseOutCubic(Clamp01(t / SO_IN_T));
	MatchFx_Cue(MatchFx_Heard(so_heard, t), t, SO_PARTS_AT, QWL_SND_WHOOSH);
	so_heard = t;
	Vi_Backdrop(c, t, EaseInOutCubic(Clamp01(t / BD_GROUND_T)), 0);
	if (t >= SO_PARTS_AT) Su_Draw(r, won, c, t - SO_PARTS_AT);
	if (black > 0) UI_Fill(Rect(0, 0, CW, CH), QWL_RGB(HEX_BLACK, (int)(255 * black)));
}

void Victory_Draw(const qwl_result_t *r, float t)
{
	qbool won = Result_SeriesWon(r);
	color_t c = won ? COL_WIN : COL_LOSS;
	float cy = CH * ST_Y, b = t - ST_BIRTH, out = 1 - EaseInOutCubic(Clamp01((b - ST_OUT_AT) / ST_OUT_T)), o;
	St_Sound(&vi_heard, won ? QWL_SND_VICTORY : QWL_SND_DEFEAT, t);
	Vi_Backdrop(c, t, EaseInOutCubic(Clamp01((b - ST_OUT_AT) / BD_GROUND_T)), out);
	if (b <= 0) return;
	if (out > 0) {
		st_say_t say = { won, won ? "VICTORY" : "DEFEAT", c, 0 };
		o = PushAlpha(out);
		St_Light(won, cy, b, c);
		St_Words(&say, cy, b);
		PopAlpha(o);
	}
	if (b >= ST_SUM_AT) Su_Draw(r, won, c, b - ST_SUM_AT);
}

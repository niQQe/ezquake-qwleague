/*
QWLeague match — 6. the series over: VICTORY (or DEFEAT), after Overwatch's
team screen. Over the map played: the word, born of the blast and cooling to
its colour (a defeat's comes in quietly), the series' score and the mode
under it; your side standing in a row on a polished floor — each player's
character (the same one for everyone, for now), lit from above in
your side's colour, coming up one after another — and under each, on a
plate, their name.
*/

#include "qwl_match_internal.h"

#define VI_TITLE_PX   96      // the word this big (the canvas is 720 tall: under qwl_text.c's QT_MAX_PX at 4K)...
#define VI_TITLE_Y    0.13f   // ...its middle this far down (of the height)...
#define VI_TITLE_AT   0.15f   // ...coming in from here, over...
#define VI_TITLE_T    0.35f
#define VI_COOL_AT    0.25f   // ...white-hot, cooling from here, over...
#define VI_COOL_T     0.6f
#define VI_BLAST      0.7f    // ...born of a blast this big (of the height)
#define VI_SUB_AT     0.5f    // the series' score under it from here
#define VI_FOOT       0.8f    // the characters: standing here (of the height)...
#define VI_HERO_H1    0.58f   // ...this tall, alone (of the height), down to...
#define VI_HERO_H4    0.44f   // ...this, VI_HEROES of them (the most shown)...
#define VI_HEROES     4
#define VI_GAP        0.2f    // ...this far apart (of the width)...
#define VI_HERO_AT    0.45f   // ...coming up from here, one after another...
#define VI_HERO_STEP  0.14f
#define VI_HERO_T     0.5f    // ...each over this, from this far down
#define VI_HERO_RISE  36
#define VI_BEAM_A     0.22f   // ...lit from above this strong (a defeat's: VI_DEFEAT_LIGHT of it)
#define VI_DEFEAT_LIGHT 0.45f
#define VI_PLATE_W    210     // a name's plate under each: this wide, this tall, this far under the foot
#define VI_PLATE_H    46
#define VI_PLATE_Y    18
#define VI_FADE_T     0.4f    // it all coming in over what was before it

TRANSIENT static qwl_gaze_t vi_look[QWL_MM_PLAYERS];   // each character's eyes, following the pointer
TRANSIENT static double vi_last;                      // drawn last then (UI_Now): its characters' step

// The series' score, its mode, and your rating's move once the server's said it.
static const char *Vi_Score(const qwl_result_t *r, int win)
{
	const char *s = va("SERIES  %d - %d   -   %s", r->won_us + (win == 1), r->won_them + (win == 2), r->mode);
	return r->elo_known && r->elo_delta ? va("%s   -   RATING %+d", s, r->elo_delta) : s;
}

// The word, the score under it (not played out: how, first, and why, after).
static void Draw_ViTitle(const qwl_result_t *r, qbool won, float t)
{
	float e = ArriveIn(t, VI_TITLE_AT, VI_TITLE_T), hot = won ? 1 - EaseInOutCubic(Clamp01((t - VI_COOL_AT) / VI_COOL_T)) : 0;
	float cy = CH * VI_TITLE_Y, se = ArriveIn(t, VI_SUB_AT, 0.35f), o;
	color_t c = won ? COL_WIN : COL_LOSS;
	qwl_text_t tt = THead(VI_TITLE_PX, COL_WHITE), st = TLabel(16, COL_FG_2);
	int win = Result_MapWinner(r);
	if (won && t > VI_TITLE_AT - 0.1f) MatchFx_Blast(CW / 2, cy, t - (VI_TITLE_AT - 0.1f), CH * VI_BLAST);
	o = PushAlpha(e);
	if (hot > 0) {   // the light it's born in, going as it cools
		UI_BlendAdd();
		MatchFx_Light(CW / 2, cy, VI_TITLE_PX * 7, VI_TITLE_PX * 2.4f, "glow-white", c, 0.5f * hot);
		UI_BlendNormal();
	}
	tt.color = ColorMix(c, COL_WHITE, hot);
	tt.track = 0.04f;
	UI_TextBox(Rect(0, cy - VI_TITLE_PX * 0.6f + (won ? 0 : 14 * (1 - e)), CW, VI_TITLE_PX * 1.2f), tt, HA_CENTER, VA_MIDDLE, won ? "VICTORY" : "DEFEAT");
	PopAlpha(o);
	o = PushAlpha(se);
	st.track = 0.35f;
	if (r->end_title[0]) {   // not played out (a forfeit): how, the server's words, in the word's colour, why under it all
		qwl_text_t ht = TLabel(18, c), bt = TBody(15, COL_FG);
		ht.track = 0.3f;
		UI_TextBox(Rect(0, cy + VI_TITLE_PX * 0.62f + 8 * (1 - se), CW, 24), ht, HA_CENTER, VA_MIDDLE, UI_Upper(r->end_title));
		UI_TextBox(Rect(0, cy + VI_TITLE_PX * 0.62f + 30 + 8 * (1 - se), CW, 24), st, HA_CENTER, VA_MIDDLE, Vi_Score(r, win));
		UI_TextBox(Rect(0, cy + VI_TITLE_PX * 0.62f + 58 + 8 * (1 - se), CW, 24), bt, HA_CENTER, VA_MIDDLE, r->end_body);
	}
	else UI_TextBox(Rect(0, cy + VI_TITLE_PX * 0.62f + 8 * (1 - se), CW, 24), st, HA_CENTER, VA_MIDDLE, Vi_Score(r, win));
	PopAlpha(o);
}

// A player of your side: their character in the light from above, their name
// on a plate under it.
static void Draw_ViPlayer(const qwl_result_player_t *p, int i, int n, float cx, float foot, float h, float light, float e, float dt)
{
	color_t c = Match_SideColor(false);
	qwl_rect_t plate = Rect(cx - VI_PLATE_W / 2, foot + VI_PLATE_Y, VI_PLATE_W, VI_PLATE_H);
	qwl_text_t nt = THead(22, COL_WHITE), yt = TLabel(10, COL_ACCENT);
	float o, f = foot + VI_HERO_RISE * (1 - e);
	UI_BlendAdd();   // the light from above, a pool at the foot
	UI_PicTint(Rect(cx - h * 0.3f, 0, h * 0.6f, f), "light-band", c, VI_BEAM_A * light * e);
	UI_BlendNormal();
	Draw_HeroGlow(cx, f, h, c, light * e);
	if (n > 1) UI_ModelSample(1.0f);   // (several: each at the screen's own pixels, so they all fit the frame's atlas)
	Draw_Hero(cx, f, h, 0, c, &vi_look[i], (unsigned)(i + 1) * 7, NULL, dt, e);
	o = PushAlpha(e);
	UI_Card(plate, COL_ROW);
	UI_Fill(Rect(plate.x, plate.y, plate.w, 3), c);   // its side's colour along its top
	if (p->me) {
		yt.track = 0.3f;
		UI_TextBox(Rect(plate.x, plate.y + 5, plate.w, 14), yt, HA_CENTER, VA_MIDDLE, "YOU");
	}
	UI_TextBox(Rect(plate.x + 10, plate.y + (p->me ? 8 : 0), plate.w - 20, plate.h), nt, HA_CENTER, VA_MIDDLE, UI_Upper(QwPlain(p->name)));
	PopAlpha(o);
}

void Victory_Draw(const qwl_result_t *r, float t)
{
	qbool won = Result_SeriesWon(r);
	int n = max(1, min(r->n_us, VI_HEROES)), i;
	float h = CH * (VI_HERO_H1 + (VI_HERO_H4 - VI_HERO_H1) * (n - 1) / (float)(VI_HEROES - 1)), gap = CW * VI_GAP, foot = CH * VI_FOOT;
	float light = won ? 1 : VI_DEFEAT_LIGHT, o = PushAlpha(Clamp01(t / VI_FADE_T));
	double now = UI_Now();
	float dt = vi_last > 0 && now > vi_last ? (float)min(now - vi_last, 0.1) : 0;
	vi_last = now;
	UI_Fill(Rect(0, foot, CW, CH - foot), QWL_RGB(HEX_BLACK, 110));   // the floor, a shade under the ground
	for (i = 0; i < n && i < r->n_us; i++) {
		float e = ArriveIn(t, VI_HERO_AT + i * VI_HERO_STEP, VI_HERO_T);
		if (e > 0) Draw_ViPlayer(&r->p[i], i, n, CW / 2 + (i - (n - 1) / 2.0f) * gap, foot, h, light, e, dt);
	}
	Draw_ViTitle(r, won, t);
	PopAlpha(o);
}

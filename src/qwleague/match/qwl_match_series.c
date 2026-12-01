/*
QWLeague match — 5b. the series going on, its score after a map: each side's
name beside its maps won (out towards its edge) as they stood before this
one, a glow building up from each edge of the screen in its side's colours
(after Overwatch's BAN RESULTS:
soft and slow, light adrift in it, and small shapes flying in from the edge
all the while — where theirs are squares, ours are triangles: small bright
ones fast, a few large faint outlined ones slowly, each straight in at its
own steady speed, fading as it goes; a kit of two colours glows in both, the
shirt's above and the pants' below, blending where they meet); then the map's
winner's going up — a sound winding up to it, its boom, the blast at it, the
old number rolling up and away, the new one born of it, its side's glow
swelling, white-hot, cooling to the accent. The numbers are never a side's
colour (the accent's once it has a map, white with none): only a side's name
and its glow wear its colours.
*/

#include "qwl_match_internal.h"

#define SE_IN_T      0.32f   // what's in it arriving takes this...
#define SE_FADE_T    0.4f    // ...(the board going over it this long)...
#define SE_IN_AT     0.15f   // ...the sides' names and scores in from here...
#define SE_SLIDE     60      // ...from this far off the middle
#define SE_GLOW_T    3.6f    // each side's glow building up from its edge over this (slowly: most of the view)...
#define SE_GLOW_LOW  0.12f   // ...from this much of its strength...
#define SE_REACH     0.34f   // ...reaching in this far (of the width) at first...
#define SE_REACH_UP  0.16f   // ...and this much further once it's grown
#define SE_LIGHT_UP  1.5f    // ...the map's winner's this much stronger once its score's gone up
#define SE_KIT_Y     0.24f   // ...the shirt's colour's body this far down the screen, the pants' as far up from its foot...
#define SE_KIT_H     1.3f    // ...each this tall (of the height: they meet and blend across the middle)...
#define SE_KIT_MIX_AT 0.38f  // ...a triangle the shirt's colour above this, the pants' as far from the foot, between them a blend
#define SE_BLACK_UP  1.3f    // ...a black one's dark this much stronger than a colour's light (it has less to show against)
#define SE_SWAY      0.08f   // its two lights adrift up and down by this much of the height...
#define SE_DRIFTS    4       // ...and this many more streaming in from the edge, one after another
#define SE_SHAPES    36      // triangles flying in from a side's edge...
#define SE_LARGE_EVERY 5     // ...one in this many a large one:
#define SE_WAY       0.5f    // ...each this far in at most (of the width: the glow's reach once grown)...
#define SE_SMALL_PX  12      // ...the small ones (filled, bright) this big at least, up to this much more...
#define SE_SMALL_MORE 9
#define SE_SMALL_V   130     // ...at this speed at least (canvas units a second), up to this much more...
#define SE_SMALL_VMORE 200
#define SE_LARGE_PX  34      // ...the large (outlined, faint) likewise
#define SE_LARGE_MORE 24
#define SE_LARGE_V   30
#define SE_LARGE_VMORE 25
#define SE_TRI_H     0.866f  // a triangle this tall for its width (the art's)
#define SE_UP_AT     1.5f    // the map's winner's going up this long in (born of the blast), rolling over...
#define SE_SND_LEAD  1.5f    // ...its sound from this long before (series_up: its wind-up, then its boom; qwl_sounds.py's SERIES_UP_AT)...
#define SE_ROLL_T    0.3f
#define SE_COOL_T    0.7f    // ...white-hot, cooling over this
#define SE_PX        200     // a side's score this big (the canvas is 720 tall: 600 pixels at 4K, under qwl_text.c's QT_MAX_PX), its middle this far off the screen's...
#define SE_DX        125
#define SE_NAME_PX   64      // ...its name beside it, on its side (out to the edge), as big as fits...
#define SE_NAME_GAP  70      // ...this far off its score's digits...
#define SE_NAME_EDGE 40      // ...and at least this far in from the screen's edge
#define SE_NAME_MIN  0.4f    // ...shrunk to fit no smaller than this much of its size
#define SE_HEAD_PX   22      // the map over it all...
#define SE_HEAD_UP   86      // ...this far over the scores' tops
#define SE_BLAST     0.6f    // the blast this big (of the screen's height)

TRANSIENT static float se_heard = MATCH_CUE_NONE;   // its clock as last heard (MatchFx_Cue)

// A number in 0..1 from n, the same each time: a shape's place and pace
// (Wang's integer hash).
static float Se_Rand(unsigned n)
{
	n = (n ^ 61u) ^ (n >> 16);
	n *= 9u;
	n ^= n >> 4;
	n *= 0x27d4eb2du;
	n ^= n >> 15;
	return (float)(n & 0xffffu) / 65535.0f;
}

// A kit's light `mix` of the way from its shirt's colour to its pants' (a
// black one has none: the other's alone).
static color_t Se_KitMix(const qwl_match_side_t *sd, float mix)
{
	return sd->top_black ? sd->pants : sd->pants_black ? sd->top : ColorMix(sd->top, sd->pants, mix);
}

// Where along its way in one of a side's stream is (0..1), each way taking
// secs; *turn: a number for this time round, so it comes back somewhere else
// (nothing repeats). id: its own.
static float Se_Flow(unsigned id, double now, float secs, unsigned *turn)
{
	double at = now / secs + Se_Rand(id);
	*turn = id * 31u + (unsigned)fmod(at, 4096.0) * 131u;
	return (float)(at - floor(at));
}

// The triangles flying in from a side's edge (light added: inside
// UI_BlendAdd), k strong: each comes in at the edge, flies straight in at its
// own steady speed and fades as it goes, then comes again at another height,
// turned another way. Its way and its speed never change (not the glow's
// reach, which grows: a flight timed by that would race while it grew). The
// small ones are filled, bright and fast; one in SE_LARGE_EVERY is large, outlined and
// faint, and slow: nearer and further, as it reads.
static void Se_Shapes(qbool right, float k)
{
	qwl_match_side_t sd = Match_Side(right);
	double now = UI_AnimTime();
	int i;
	for (i = 0; i < SE_SHAPES; i++) {
		unsigned id = (unsigned)i * 7u + (right ? 1000u : 0u), turn;
		qbool large = i % SE_LARGE_EVERY == 0;
		float v = large ? SE_LARGE_V + SE_LARGE_VMORE * Se_Rand(id + 5) : SE_SMALL_V + SE_SMALL_VMORE * Se_Rand(id + 5);
		float way = CW * SE_WAY * (large ? 0.8f : 0.6f + 0.4f * Se_Rand(id + 6));
		float ph = Se_Flow(id, now, way / v, &turn), a = min(1.0f, ph / 0.1f) * (float)pow(1 - ph, 1.3) * k;
		float sz = large ? SE_LARGE_PX + SE_LARGE_MORE * Se_Rand(turn + 3) : SE_SMALL_PX + SE_SMALL_MORE * Se_Rand(turn + 3);
		float x = right ? CW - way * ph : way * ph, y = CH * (0.04f + 0.92f * Se_Rand(turn + 4));
		float spin = 2 * (float)M_PI * Se_Rand(turn + 7);
		float mix = Clamp01((y / CH - SE_KIT_MIX_AT) / (1 - 2 * SE_KIT_MIX_AT));   // (the colour of where it flies)
		qbool black = mix < 0.5f ? sd.top_black : sd.pants_black;
		color_t c = black ? COL_BLACK : Se_KitMix(&sd, mix), pale = black ? c : ColorMix(c, COL_WHITE, 0.35f);
		if (black) UI_BlendNormal();   // (black: laid over the screen, not added to it)
		if (large) UI_PicSpin(RCentered(Rect(x, y, 0, 0), sz, sz), "spin-tri", spin, c, (black ? 0.8f : 0.5f) * a);
		else UI_PicSpin(RCentered(Rect(x, y, 0, 0), sz, sz * SE_TRI_H), "facet-up", spin, pale, 0.95f * a);
		if (black) UI_BlendAdd();
	}
}

// One of the glow's lights, a strong, or (its colour QW's black) its dark:
// black laid over the screen there instead, SE_BLACK_UP as strong (between
// UI_BlendAdd and UI_BlendNormal). at: its middle (x, y) and its size (w, h).
static void Se_Lit(qwl_rect_t at, color_t c, qbool black, float a)
{
	if (!black) {
		MatchFx_Light(at.x, at.y, at.w, at.h, "glow-white", c, a);
		return;
	}
	UI_BlendNormal();
	MatchFx_Light(at.x, at.y, at.w, at.h, "glow-white", COL_BLACK, a * SE_BLACK_UP);
	UI_BlendAdd();
}

// A side's glow, built up from its edge of the screen (grow: 0..1), k
// strong, in its kit's colours: the shirt's over the upper half of the
// screen, the pants' over the lower, blending where they meet in the middle
// (a plain kit's: one colour). Each half its own body off the edge, a light
// adrift up and down over it, and more streaming in from the edge one after
// another, so it's never still; a pale line along the edge; its triangles
// flying in, each the colour of where it flies. A black shirt or black pants:
// that half a dark growing in from the edge, its triangles black (Se_Lit).
static void Se_SideGlow(qbool right, float grow, float k)
{
	qwl_match_side_t sd = Match_Side(right);
	double now = UI_AnimTime() + (right ? 4.3 : 0);   // (the two sides out of step)
	float reach = CW * (SE_REACH + SE_REACH_UP * grow), edge = right ? CW : 0, x = right ? CW - reach * 0.1f : reach * 0.1f;
	float y1 = CH * (SE_KIT_Y + SE_SWAY * (float)sin(now * 1.1)), y2 = CH * (1 - SE_KIT_Y + SE_SWAY * (float)sin(now * 0.9 + 2.1));
	int i;
	UI_BlendAdd();
	// (their sizes and strengths: measured against the reference's brightness across the screen)
	Se_Lit(Rect(edge, CH * SE_KIT_Y, reach * 2.6f, CH * SE_KIT_H), sd.top, sd.top_black, 0.75f * k);
	Se_Lit(Rect(edge, CH * (1 - SE_KIT_Y), reach * 2.6f, CH * SE_KIT_H), sd.pants, sd.pants_black, 0.75f * k);
	Se_Lit(Rect(x, y1, reach * 2.0f, CH * 0.8f), sd.top, sd.top_black, 0.4f * k);
	Se_Lit(Rect(x, y2, reach * 2.0f, CH * 0.8f), sd.pants, sd.pants_black, 0.4f * k);
	for (i = 0; i < SE_DRIFTS; i++) {
		unsigned id = 5000u + (unsigned)i * 13u + (right ? 1000u : 0u), turn;
		float ph = Se_Flow(id, now, 5.0f + 3.0f * Se_Rand(id + 1), &turn), a = min(1.0f, ph / 0.2f) * (1 - ph);
		float dy = CH * ((i % 2 ? 0.54f : 0.08f) + 0.38f * Se_Rand(turn + 2));   // (in its colour's half: the pants' below)
		Se_Lit(Rect(right ? CW - reach * ph : reach * ph, dy, reach, CH * (0.35f + 0.3f * Se_Rand(turn + 3))),
		       i % 2 ? sd.pants : sd.top, i % 2 ? sd.pants_black : sd.top_black, 0.3f * a * k);
	}
	if (!sd.top_black || !sd.pants_black)   // (all black: no line of light)
		UI_PicTint(Rect(right ? CW - reach * 0.25f : 0, 0, reach * 0.25f, CH), right ? "edge-glare-r" : "edge-glare",
		           ColorMix(Se_KitMix(&sd, 0.5f), COL_WHITE, 0.4f), 0.3f * k);
	Se_Shapes(right, k);
	UI_BlendNormal();
}

// A side's name beside its score (its box, its digits `digits` wide in the middle of it), on its side: out to the
// screen's edge from them, as big as fits.
static void Se_Name(qwl_rect_t box, float digits, qbool right, const qwl_match_side_t *sd, const char *name)
{
	qwl_text_t t = TName(SE_NAME_PX, sd->top);   // (a side's name as written)
	float inner = box.x + box.w / 2 + (right ? 1 : -1) * (digits / 2 + SE_NAME_GAP);
	float room = right ? CW - SE_NAME_EDGE - inner : inner - SE_NAME_EDGE;
	float w = UI_TextWidth(t, name);
	if (room <= 0)
		return;
	if (w > room)
		t.px = max(SE_NAME_PX * SE_NAME_MIN, SE_NAME_PX * room / w);
	MatchFx_KitText(Rect(right ? inner : SE_NAME_EDGE, box.y, room, box.h), t, right ? HA_LEFT : HA_RIGHT, sd, name);
}

void Series_Draw(const qwl_result_t *r, float t)
{
	int side;
	float e = ArriveIn(t, SE_IN_AT, SE_IN_T), o = PushAlpha(Clamp01(t / SE_FADE_T));
	float roll = Clamp01((t - SE_UP_AT) / SE_ROLL_T), hot = 1 - EaseInOutCubic(Clamp01((t - SE_UP_AT) / SE_COOL_T));
	float cy = CH * 0.52f;
	qwl_text_t nt = THead(SE_PX, COL_WHITE), k = TLabel(SE_HEAD_PX, COL_FG_2);
	float grow = Clamp01((t - SE_IN_AT) / SE_GLOW_T);
	if (Result_MapWinner(r))   // its score going up: one sound, winding up to its boom as the score lands
		MatchFx_Cue(MatchFx_Heard(se_heard, t), t, SE_UP_AT - SE_SND_LEAD, QWL_SND_SERIES_UP);
	se_heard = t;
	for (side = 0; side < 2; side++) {   // each side's glow growing in, the map's winner's swelling as its score goes up
		qbool won = Result_MapWinner(r) == side + 1;
		float up = won ? 1 + (SE_LIGHT_UP - 1) * ArriveIn(t, SE_UP_AT, SE_COOL_T) : 1;
		Se_SideGlow(side == 1, grow, (SE_GLOW_LOW + (1 - SE_GLOW_LOW) * grow * grow * (3 - 2 * grow)) * e * up);   // (eased in and out)
	}
	k.track = 0.35f;
	UI_TextBox(Rect(0, cy - SE_PX * 0.6f - SE_HEAD_UP, CW, SE_HEAD_PX * 1.4f), k, HA_CENTER, VA_MIDDLE,
	           va("MAP %d OF %d  -  %s%s", r->map_no, r->maps, UI_Upper(r->map), r->map_forfeit ? "  -  BY FORFEIT" : ""));
	for (side = 0; side < 2; side++) {
		qwl_match_side_t sd = Match_Side(side == 1);
		int was = side == 0 ? r->won_us : r->won_them;
		qbool won = Result_MapWinner(r) == side + 1;
		color_t nc = was > 0 ? COL_ACCENT : COL_WHITE;   // (never a side's colour: the accent's once it has a map, white with none)
		float x = CW / 2 + (side == 0 ? -1 : 1) * (SE_DX + SE_SLIDE * (1 - e)), w = SE_DX * 1.8f;
		qwl_rect_t box = Rect(x - w / 2, cy - SE_PX * 0.6f, w, SE_PX * 1.2f);
		float io = PushAlpha(e);
		Se_Name(box, UI_TextWidth(nt, va("%d", won ? was + 1 : was)), side == 1, &sd, QwPlain(r->side[side]));
		nt.color = won || roll <= 0 ? nc : ColorMix(nc, COL_BG, 0.35f);   // (the map's loser's settling darker)
		if (!won || roll <= 0) {
			UI_TextBox(box, nt, HA_CENTER, VA_MIDDLE, va("%d", was));
		}
		else {   // rolling up: the old away above, the new up from below, white-hot
			float u = EaseOutCubic(roll), d = SE_PX * 1.1f, ro;
			UI_ClipBegin(box);
			ro = PushAlpha(1 - u);
			UI_TextBox(Rect(box.x, box.y - d * u, box.w, box.h), nt, HA_CENTER, VA_MIDDLE, va("%d", was));
			PopAlpha(ro);
			nt.color = ColorMix(COL_ACCENT, COL_WHITE, hot);   // (white-hot, cooling to the accent)
			UI_TextBox(Rect(box.x, box.y + d * (1 - u), box.w, box.h), nt, HA_CENTER, VA_MIDDLE, va("%d", was + 1));
			UI_ClipEnd();
		}
		PopAlpha(io);
		if (won && t > SE_UP_AT - 0.1f) {   // the blast it's born of (its burst peaks as it rolls)
			MatchFx_Blast(x, cy, t - (SE_UP_AT - 0.1f), CH * SE_BLAST);
			if (hot > 0) {
				UI_BlendAdd();
				MatchFx_Light(x, cy, SE_PX * 2.4f, SE_PX * 2, "glow-white", sd.top, hot * 0.5f);   // (its side's light behind it)
				UI_BlendNormal();
			}
		}
	}
	{   // between them
		float io = PushAlpha(e);
		nt.color = COL_FG_DIM;
		UI_TextBox(Rect(CW / 2 - 40, cy - SE_PX * 0.6f, 80, SE_PX * 1.2f), nt, HA_CENTER, VA_MIDDLE, ":");
		PopAlpha(io);
	}
	PopAlpha(o);
}

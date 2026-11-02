/*
QWLeague match — 5b. the series going on, its score after a map: each side's
name over its maps won as they stood before this one, the screen's edges lit
in the sides' colours (the hex frames' column along each); then the map's
winner's going up — the blast at it, the old number rolling up and away, the
new one born of it white-hot, cooling to its side's colour, its side's light
swelling.
*/

#include "qwl_match_internal.h"

#define SE_IN_T      0.32f   // what's in it arriving takes this...
#define SE_FADE_T    0.4f    // ...(the board going over it this long)...
#define SE_IN_AT     0.15f   // ...the sides' names and scores in from here...
#define SE_SLIDE     60      // ...from this far off the middle
#define SE_REACH     0.3f    // each side's light on its edge reaching in this far (of the width)...
#define SE_LIGHT_UP  1.6f    // ...the map's winner's this much stronger once its score's gone up
#define SE_UP_AT     1.0f    // the map's winner's going up this long in (born of the blast), rolling over...
#define SE_ROLL_T    0.3f
#define SE_COOL_T    0.7f    // ...white-hot, cooling over this
#define SE_PX        200     // a side's score this big (the canvas is 720 tall: 600 pixels at 4K, under qwl_text.c's QT_MAX_PX), its middle this far off the screen's...
#define SE_DX        125
#define SE_NAME_PX   26      // ...its name over it
#define SE_HEAD_PX   22      // ...the map over it all
#define SE_BLAST     0.6f    // the blast this big (of the screen's height)

void Series_Draw(const qwl_result_t *r, float t)
{
	int side;
	float e = ArriveIn(t, SE_IN_AT, SE_IN_T), o = PushAlpha(Clamp01(t / SE_FADE_T));
	float roll = Clamp01((t - SE_UP_AT) / SE_ROLL_T), hot = 1 - EaseInOutCubic(Clamp01((t - SE_UP_AT) / SE_COOL_T));
	float cy = CH * 0.52f;
	qwl_text_t nt = THead(SE_PX, COL_WHITE), st = THead(SE_NAME_PX, COL_WHITE), k = TLabel(SE_HEAD_PX, COL_FG_2);
	for (side = 0; side < 2; side++) {   // each side's light on its edge, the map's winner's swelling as its score goes up
		qbool won = Result_MapWinner(r) == side + 1;
		float up = won ? 1 + (SE_LIGHT_UP - 1) * ArriveIn(t, SE_UP_AT, SE_COOL_T) : 1;
		MatchFx_EdgeLight(side == 1, SE_REACH, e * up);
	}
	k.track = 0.35f;
	UI_TextBox(Rect(0, cy - SE_PX * 0.6f - SE_NAME_PX - 60, CW, SE_HEAD_PX * 1.4f), k, HA_CENTER, VA_MIDDLE, va("MAP %d OF %d  -  %s", r->map_no, r->maps, UI_Upper(r->map)));
	for (side = 0; side < 2; side++) {
		unsigned hex = side == 0 ? MATCH_HEX_US : MATCH_HEX_THEM;
		int was = side == 0 ? r->won_us : r->won_them;
		qbool won = Result_MapWinner(r) == side + 1;
		float x = CW / 2 + (side == 0 ? -1 : 1) * (SE_DX + SE_SLIDE * (1 - e)), w = SE_DX * 1.8f;
		qwl_rect_t box = Rect(x - w / 2, cy - SE_PX * 0.6f, w, SE_PX * 1.2f);
		float io = PushAlpha(e);
		st.color = QWL_RGB(hex, 255);
		UI_TextBox(Rect(x - CW * 0.2f, box.y - SE_NAME_PX - 6, CW * 0.4f, SE_NAME_PX), st, HA_CENTER, VA_MIDDLE, UI_Upper(r->side[side]));
		nt.color = won || roll <= 0 ? QWL_RGB(hex, 255) : HexMix(hex, QWL_HEX_BG, 0.35f);   // (the map's loser's settling darker)
		if (!won || roll <= 0) {
			UI_TextBox(box, nt, HA_CENTER, VA_MIDDLE, va("%d", was));
		}
		else {   // rolling up: the old away above, the new up from below, white-hot
			float u = EaseOutCubic(roll), d = SE_PX * 1.1f, ro;
			UI_ClipBegin(box);
			ro = PushAlpha(1 - u);
			UI_TextBox(Rect(box.x, box.y - d * u, box.w, box.h), nt, HA_CENTER, VA_MIDDLE, va("%d", was));
			PopAlpha(ro);
			nt.color = HexMix(hex, HEX_WHITE, hot);
			UI_TextBox(Rect(box.x, box.y + d * (1 - u), box.w, box.h), nt, HA_CENTER, VA_MIDDLE, va("%d", was + 1));
			UI_ClipEnd();
		}
		PopAlpha(io);
		if (won && t > SE_UP_AT - 0.1f) {   // the blast it's born of (its burst peaks as it rolls)
			MatchFx_Blast(x, cy, t - (SE_UP_AT - 0.1f), CH * SE_BLAST);
			if (hot > 0) {
				UI_BlendAdd();
				MatchFx_Light(x, cy, SE_PX * 2.4f, SE_PX * 2, "glow-white", hex, hot * 0.5f);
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

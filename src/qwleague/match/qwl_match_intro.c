/*
QWLeague match — 4. VS, the way into the game (Match_Intro runs it once
the game's entered): the map, a blast giving birth to VS, the sides coming in
either side of it, then the game.
*/

#include "qwl_match_internal.h"

#define IN_MAP_AT      0.3f     // the way into the game (Intro_Draw): ENTERING GAME going, then the map cut in...
#define IN_CUT_T       0.06f    // ...(cut in over this)...
#define IN_PUSH        0.06f    // ...drawing in this much over it all...
#define IN_SHADE       0.25f    // ...a shade on it till the sides come; the blast (MatchFx_Blast) in the middle...
#define IN_VS          0.11f    // ...VS born of the blast this long after the map, over...
#define IN_VS_T        0.3f
#define IN_VS_COOL     0.3f     // ...white-hot, cooling to its colours from here, over...
#define IN_VS_COOL_T   0.45f
#define IN_VS_IN       0.95f    // ...drawing in from here, over...
#define IN_VS_IN_T     0.4f
#define IN_SIDES       1.12f    // ...the sides coming in half way through it, over...
#define IN_SIDES_T     0.35f
#define IN_SIDE_W      0.31f    // a side: this much of the screen's width...
#define IN_SIDE_GAP    0.075f   // ...this far either side of the middle (VS's room)...
#define IN_SLIDE       40       // ...sliding in from this far out
#define IN_ROW         0.078f   // a row this much of the screen's height (2 or fewer a side: _BIG)...
#define IN_ROW_BIG     0.1f
#define IN_ROW_GAP     4
#define IN_BAR         0.035f   // ...its colour's edge this much of its width
#define IN_SND_HIT     0.12f    // its sounds: VS slamming in this far after the map (the blast at its brightest), its riser out of the black...
#define IN_SND_LEAD    0.33f    // ...this long before it (qwl_sounds.py's VS_HIT); the sides sweeping in as they come (IN_SIDES)

TRANSIENT static float in_heard = MATCH_CUE_NONE;   // its clock as last heard (MatchFx_Cue)

// A side in the way into the game, after Overwatch's: a row a player — their
// cover across it, a tile with their portrait, their name over a shade from
// it, their tier's badge at its end, the side's colour along the edge toward
// VS.
static void Draw_IntroSide(const qwl_roster_t *ro, qwl_rect_t box, qbool right, int first, int n, float e)
{
	color_t c = QWL_RGB(right ? MATCH_HEX_THEM : MATCH_HEX_US, 255);
	float rh = CH * (n <= 2 ? IN_ROW_BIG : IN_ROW);
	float h = n * rh + (n - 1) * IN_ROW_GAP, y = box.y + (box.h - h) / 2, bar = box.w * IN_BAR;
	float old = PushAlpha(e), x = box.x + (right ? 1 : -1) * IN_SLIDE * (1 - e);
	int i;
	for (i = 0; i < n; i++, y += rh + IN_ROW_GAP) {
		int p = first + i;
		qwl_rect_t r = Rect(x, y, box.w, rh), tile = Rect(right ? x + bar : x, y, rh, rh);
		qwl_text_t nt = THead(rh * 0.34f, COL_WHITE);
		float tx = tile.x + tile.w + 18;
		UI_PicRoundedAt(r, Rect(r.x, r.y + r.h / 2 - r.w * 2 / 3.0f, r.w, r.w * 4 / 3.0f), va("covers/%s", ro->p[p].cover[0] ? ro->p[p].cover : "cover-2"), 0, 1.0f);
		UI_PicTint(Rect(tile.x + tile.w, r.y, r.w * 0.55f, r.h), "hwash", QWL_RGB(MATCH_HEX_PANEL, 255), 1.0f);   // a shade from the tile under the name
		UI_Card(tile, QWL_RGB(MATCH_HEX_PANEL, 255));
		UI_AvatarSquare(RInset(tile, rh * 0.1f), ro->p[p].avatar, 1.0f);
		UI_Fill(Rect(right ? r.x : r.x + r.w - bar, r.y, bar, r.h), c);   // the side's colour, toward VS
		UI_TextBox(Rect(tx, r.y, r.w * 0.6f, r.h), nt, HA_LEFT, VA_MIDDLE, UI_Upper(ro->p[p].name));
		{   // at its end, their tier's badge
			float bs = rh * 0.7f, bx = right ? r.x + r.w - bs - rh * 0.15f : r.x + r.w - bar - bs - rh * 0.15f;
			Draw_TierBadge(Rect(bx, r.y + (rh - bs) / 2, bs, bs), ro->p[p].me ? TierFor(ro->p[p].elo) : TierByElo(ro->p[p].elo), false);
		}
	}
	PopAlpha(old);
}

// The way into the game (Match_Intro), after Overwatch's (measured off a
// recording, frame by frame): ENTERING GAME going to black; the map cut in
// (IN_MAP_AT); a point of light in the middle erupting — a white-gold flash,
// rays and a ring of light going out, a jet of light shooting up off the
// screen, sparks flung up with it (MatchFx_Blast) — and gone, VS born of it
// (IN_VS) white-hot, cooling to its colours; VS drawing in (IN_VS_IN) as the
// sides come in either side (IN_SIDES), the map's name bottom right; a hold;
// all of it going to the game, your view (INTRO_OUT_AT). Its sounds: a riser
// out of the black into VS slamming in, the sides sweeping in. t: seconds into
// it; a preview (qwl_intro) without a match: the mock's players.
void Intro_Draw(float t)
{
	const qwl_roster_t *ro = Match_Roster();
	const char *map = Lobby_FirstMap();
	float out = 1 - EaseInOutCubic(Clamp01((t - INTRO_OUT_AT) / (INTRO_SECS - INTRO_OUT_AT)));
	float m = t - IN_MAP_AT, cx = CW / 2, cy = CH * 0.5f, old, was = MatchFx_Heard(in_heard, t);
	float sides = EaseOutCubic(Clamp01((m - IN_SIDES) / IN_SIDES_T));   // (half way through VS drawing in)
	MatchFx_Cue(was, t, IN_MAP_AT + IN_SND_HIT - IN_SND_LEAD, QWL_SND_VS);
	MatchFx_Cue(was, t, IN_MAP_AT + IN_SIDES, QWL_SND_VS_SIDES);
	in_heard = t;
	old = PushAlpha(out);

	{   // the ground: black, then the map cut in, drawing in slowly, a shade on it till the sides come
		MatchFx_MapGround(map, 1.0f + IN_PUSH * Clamp01(t / INTRO_SECS), Clamp01(m / IN_CUT_T), IN_SHADE * (1 - sides));
	}
	if (t < IN_MAP_AT) {   // ENTERING GAME going
		float o = PushAlpha(1 - EaseOutCubic(t / IN_MAP_AT));
		Join_Draw(JOIN_BLACK_T + 1, "ENTERING GAME");   // (all of it in)
		PopAlpha(o);
	}

	if (m > 0) MatchFx_Blast(cx, cy, m, CH);
	{   // VS, born of the blast: out of its light, white-hot, swelling past its size and
		// settling, cooling to its colours; holding; then drawing in to make room as the
		// sides come (they set off half way through it); its light behind it, breathing
		// (pictures: scaled freely, no glyphs to rasterise)
		float born = Clamp01((m - IN_VS) / IN_VS_T), land = 0.3f + 0.7f * EaseOutBack(born);
		float shrink = EaseInOutCubic(Clamp01((m - IN_VS_IN) / IN_VS_IN_T)), k = land * (1 - 0.55f * shrink);
		float hot = 1 - EaseInOutCubic(Clamp01((m - IN_VS_COOL) / IN_VS_COOL_T));
		float w = CH * 0.42f * k, h = w * MATCH_VS_ASPECT, a = Clamp01(born * 3);
		if (born > 0) {
			qwl_rect_t vr = Rect(cx - w / 2, cy - h / 2, w, h);
			UI_BlendAdd();
			MatchFx_Light(cx, cy, w * 1.6f, h * 1.4f, "glow-white", QWL_HEX_ACCENT, a * (0.3f + 0.08f * (float)sin(curtime * 2.4)));   // the accent's light round it...
			MatchFx_Light(cx, cy, w * 1.6f, h * 1.4f, "glow-white", HEX_WHITE, a * 0.6f * hot);                                    // ...white while it's hot
			UI_BlendNormal();
			UI_Pic(vr, "vs-mark", a);
			if (hot > 0) UI_Pic(vr, "vs-mark-white", a * hot);   // white-hot over it, cooling off
		}
	}
	if (sides > 0) {   // the sides, either side of it
		float pw = CW * IN_SIDE_W, gap = CW * IN_SIDE_GAP;
		Draw_IntroSide(ro, Rect(cx - gap - pw, 0, pw, CH), false, 0, ro->n_us, sides);
		Draw_IntroSide(ro, Rect(cx + gap, 0, pw, CH), true, ro->n_us, ro->n - ro->n_us, sides);
	}
	{   // bottom right: what it is, and the map
		float e = EaseOutCubic(Clamp01((m - 0.37f) / 0.25f)), o = PushAlpha(e);
		qwl_text_t k = TLabel(14, COL_ACCENT), mp = THead(CH * 0.075f, COL_WHITE);
		k.track = 0.35f;
		UI_TextBox(Rect(CW * 0.5f + 30 * (1 - e), CH * 0.85f - 26, CW * 0.47f, 22), k, HA_RIGHT, VA_MIDDLE,
		           va("%s  -  MAP 1 OF %d", Match_QueueName(0), Match_SeriesMaps()));
		UI_TextBox(Rect(CW * 0.5f + 30 * (1 - e), CH * 0.85f, CW * 0.47f, CH * 0.09f), mp, HA_RIGHT, VA_MIDDLE, UI_Upper(map));
		PopAlpha(o);
	}
	PopAlpha(old);
}

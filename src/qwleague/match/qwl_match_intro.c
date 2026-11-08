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
#define IN_VS_WELL     0.75f    // ...a dark well behind it this deep, a shadow under it this dark...
#define IN_VS_SHADOW   0.7f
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
#define IN_HEAD_H      0.45f    // a side's name over it: a strip this much of a row's height
#define IN_TITLE_Y     0.1f     // what it is and the map, top centre, this far down...
#define IN_TOP_SHADE   0.8f     // what it is and the map, top centre: over a shade this dark at the top...
#define IN_TOP_SHADE_H 0.32f    // ...falling off over this much of the screen
#define IN_SND_HIT     0.12f    // its sounds: VS slamming in this far after the map (the blast at its brightest), its riser out of the black...
#define IN_SND_LEAD    0.33f    // ...this long before it (qwl_sounds.py's VS_HIT); the sides sweeping in as they come (IN_SIDES)

TRANSIENT static float in_heard = MATCH_CUE_NONE;   // its clock as last heard (MatchFx_Cue)
TRANSIENT static double in_from;                     // when it began on the UI's clock: the flyover runs on real time (held, it keeps flying)

// A line centred across the screen in a box at y, h tall, a dark copy a
// little under it so it reads over the map.
static void In_ShadowCentred(float y, float h, qwl_text_t t, const char *s)
{
	qwl_text_t sh = t;
	sh.color = QWL_RGB(HEX_BLACK, 220);
	UI_TextBox(Rect(2, y + 2, CW, h), sh, HA_CENTER, VA_MIDDLE, s);
	UI_TextBox(Rect(0, y, CW, h), t, HA_CENTER, VA_MIDDLE, s);
}

// A side in the way into the game, after Overwatch's: its name over it (a
// clan's, a ladder team's: Match_Side), then a row a player — a solid strip,
// their portrait framed in the side's kit as the lobby's are, their name,
// their tier's badge alive at its end. (Not their cover: a cover is the
// profile card's, not a row's ground.)
static void Draw_IntroSide(const qwl_roster_t *ro, qwl_rect_t box, qbool right, int first, int n, float e)
{
	qwl_match_side_t sd = Match_Side(right);
	float rh = CH * (n <= 2 ? IN_ROW_BIG : IN_ROW);
	float h = n * rh + (n - 1) * IN_ROW_GAP, y = box.y + (box.h - h) / 2;
	float old = PushAlpha(e), x = box.x + (right ? 1 : -1) * IN_SLIDE * (1 - e);
	int i;
	if (sd.name[0]) {   // the side's name over its first row: a card as its rows are, its kit's swatch (shirt over pants), the name in white
		float hh = rh * IN_HEAD_H, cs = hh * 0.46f;
		qwl_rect_t head = Rect(x, y - IN_ROW_GAP - hh, box.w, hh), chip = Rect(head.x + rh * 0.1f, head.y + (hh - cs) / 2, cs, cs);
		qwl_text_t tt = THead(hh * 0.42f, COL_WHITE);
		tt.track = 0.14f;
		UI_Box(head, QWL_RGB(QWL_HEX_BOX, 255));
		UI_Fill(Rect(chip.x, chip.y, chip.w, chip.h / 2), sd.top);
		UI_Fill(Rect(chip.x, chip.y + chip.h / 2, chip.w, chip.h - chip.h / 2), sd.pants);
		UI_TextBox(Rect(chip.x + cs + hh * 0.4f, head.y, head.w - cs - hh, hh), tt, HA_LEFT, VA_MIDDLE, UI_Upper(QwPlain(sd.name)));
	}
	for (i = 0; i < n; i++, y += rh + IN_ROW_GAP) {
		int p = first + i;
		qwl_rect_t r = Rect(x, y, box.w, rh), slot = RInset(Rect(x, y, rh, rh), rh * 0.1f);
		qwl_rect_t pic = RInset(slot, slot.w * (MATCH_FACE_LINE + MATCH_FACE_GAP));
		qwl_text_t nt = THead(rh * 0.34f, COL_WHITE);
		float tx = slot.x + slot.w + rh * 0.22f;
		UI_Box(r, QWL_RGB(QWL_HEX_BOX, 255));   // the UI's card, edged
		UI_AvatarSquare(pic, ro->p[p].avatar, 1.0f);
		MatchFx_KitFrame(slot, MatchFx_KitRadius(slot), &sd);   // its frame, a gap off it, the corners parallel
		UI_TextBox(Rect(tx, r.y, r.w * 0.6f, r.h), nt, HA_LEFT, VA_MIDDLE, UI_Upper(QwPlain(ro->p[p].name)));
		{   // at its end, their tier's badge, alive (Diamond and up: its aura, sheen and sparks)
			float bs = rh * 0.7f, bx = r.x + r.w - bs - rh * 0.15f;
			Draw_TierBadge(Rect(bx, r.y + (rh - bs) / 2, bs, bs), ro->p[p].me ? TierFor(ro->p[p].elo) : TierByElo(ro->p[p].elo), true);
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
// sides come in either side (IN_SIDES), the map's name top centre; a hold;
// all of it going to the game, your view (INTRO_OUT_AT). Its sounds: a riser
// out of the black into VS slamming in, the sides sweeping in. t: seconds into
// it; a preview (qwl_intro) without a match: the mock's players.

// Which of the series' maps `map` is (1 on): the first of them not played
// yet by that name (a client back mid-series comes in on its second, third);
// not one of them (a preview), the first.
static int In_MapNo(const char *map)
{
	const qwl_mm_t *mt = Match_Session();
	int i;
	if (mt) for (i = 0; i < mt->n_series; i++) if (!mt->series[i].winner && !strcmp(mt->series[i].map, map)) return i + 1;
	return 1;
}

void Intro_Draw(float t)
{
	const qwl_roster_t *ro = Match_Roster();
	// the map: the one loaded when it's over a game (a mock's in a game too:
	// the map it flies over), else the draw's first
	const char *map = cls.state == ca_active && host_mapname.string[0] ? host_mapname.string : Lobby_FirstMap();
	float out = 1 - EaseInOutCubic(Clamp01((t - INTRO_OUT_AT) / (INTRO_SECS - INTRO_OUT_AT)));
	float m = t - IN_MAP_AT, cx = CW / 2, cy = CH * 0.5f, old, was = MatchFx_Heard(in_heard, t);
	float sides = EaseOutCubic(Clamp01((m - IN_SIDES) / IN_SIDES_T));   // (half way through VS drawing in)
	MatchFx_Cue(was, t, IN_MAP_AT + IN_SND_HIT - IN_SND_LEAD, QWL_SND_VS);
	MatchFx_Cue(was, t, IN_MAP_AT + IN_SIDES, QWL_SND_VS_SIDES);
	if (t < in_heard || in_heard == MATCH_CUE_NONE) in_from = UI_Now() - t;   // begun (again)
	in_heard = t;
	old = PushAlpha(out);

	if (cls.state == ca_active) {   // in its game: the map itself behind it, flown over, black till it cuts in
		float cut = Clamp01(m / IN_CUT_T);
		QWL_Host_Flyover(max(0.0f, (float)(UI_Now() - in_from) - IN_MAP_AT));
		UI_Fill(Rect(0, 0, CW, CH), QWL_RGB(HEX_BLACK, (int)(255 * max(1 - cut, IN_SHADE * (1 - sides)))));
	}
	else {   // the ground: black, then the map's shot cut in, drawing in slowly, a shade on it till the sides come
		MatchFx_MapGround(map, 1.0f + IN_PUSH * Clamp01(t / INTRO_SECS), Clamp01(m / IN_CUT_T), IN_SHADE * (1 - sides));
	}
	if (t < IN_MAP_AT) {   // ENTERING GAME going
		float o = PushAlpha(1 - EaseOutCubic(t / IN_MAP_AT));
		Join_Draw(JOIN_BLACK_T + 1, "ENTERING GAME", NULL);   // (all of it in)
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
			// over the live map: a soft dark well behind it and a shadow under it, so it holds over a bright wall
			UI_PicTint(Rect(cx - w * 1.4f, cy - h * 1.7f, w * 2.8f, h * 3.4f), "glow-white", COL_BLACK, a * IN_VS_WELL);
			UI_PicTint(Rect(vr.x + h * 0.04f, vr.y + h * 0.06f, vr.w, vr.h), "vs-mark", COL_BLACK, a * IN_VS_SHADOW);
			UI_BlendAdd();
			MatchFx_Light(cx, cy, w * 1.6f, h * 1.4f, "glow-white", COL_ACCENT, a * (0.3f + 0.08f * (float)sin(UI_AnimTime() * 2.4)));   // the accent's light round it...
			MatchFx_Light(cx, cy, w * 1.6f, h * 1.4f, "glow-white", COL_WHITE, a * 0.6f * hot);                                    // ...white while it's hot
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
	{   // top, centred: what it is, and the map, settling down into place — over a shade
		// down from the top and each with a shadow, so they read over any map
		float e = EaseOutCubic(Clamp01((m - 0.37f) / 0.25f)), o = PushAlpha(e), dy = -24 * (1 - e);
		qwl_text_t k = TLabel(14, COL_ACCENT), mp = THead(CH * 0.075f, COL_WHITE);
		k.track = 0.35f;
		UI_Pic(Rect(0, 0, CW, CH * IN_TOP_SHADE_H), "shade-top", IN_TOP_SHADE);
		In_ShadowCentred(CH * IN_TITLE_Y + dy, 22, k, va("%s  -  MAP %d OF %d", Match_QueueName(0), In_MapNo(map), Match_SeriesMaps()));
		In_ShadowCentred(CH * IN_TITLE_Y + 26 + dy, CH * 0.09f, mp, UI_Upper(map));
		PopAlpha(o);
	}
	PopAlpha(old);

	if (cls.state == ca_active) UI_Fill(Rect(0, 0, CW, CH), QWL_RGB(HEX_BLACK, (int)(255 * (1 - out))));   // over a game: out to black (the way into its eyes comes out of it: QWL_Host_Camera)
}

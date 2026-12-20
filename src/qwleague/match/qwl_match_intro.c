/*
QWLeague match — 4. VS, the way into the game (Match_Intro runs it once
the game's entered): the map, a blast giving birth to VS, the sides coming in
either side of it, then the game; what it is, the map and the server it's on
(its flag, its city) at the top. And a further map of the series presented,
after the switch to it: the map flown over, its name in the middle of the
screen, the announcer saying it, then the game (no VS, no sides: they're the
match's way in, seen once).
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
#define IN_SERVER_PX   16       // the server it's played on, under the map's name: this tall...
#define IN_SERVER_H    22       // ...in a row this tall...
#define IN_SERVER_GAP  6        // ...this far under it...
#define IN_FLAG_K      1.25f    // ...its flag before it this much its letters' height, this much of that before them
#define IN_FLAG_GAP    0.5f
#define IN_SHADOW_D    2        // text over the map (In_Shadowed): a dark copy this far down and right of it...
#define IN_SHADOW_A    220      // ...this dark (of 255)
// Its sounds: VS's hit as it's born (IN_VS) and a sub-bass hit under it, the
// announcer saying the map...
#define IN_SND_MAP     1.35f    // ...this far after it
// A further map of the series presented (In_DrawMap), from the map's cut in:
#define IN_BAND_OUT    0.25f    // the switch's band and black going over this, the map already in under them (no black between)
#define IN_NAME_SND    0.9f     // its name born of the blast as VS is (In_Born), the announcer saying it this long after the map's in...
#define IN_NAME_H      0.15f    // ...this much of the screen's height, once it's settled...
#define IN_NAME_LIGHT_W 1.5f    // ...its light this wide (of the screen's height)...
#define IN_NAME_WELL   0.6f     // ...a soft dark well behind it this strong, so it reads over a bright wall
#define IN_NAME_SHADE  0.2f     // ...the map under it shaded this much once it's there...
#define IN_NAME_NO_K   0.27f    // ...which map of the series it is (MAP n OF m) over it this much its height, white...
#define IN_NAME_NO_GAP 0.12f    // ...this much of its height over it
#define IN_NAME_REST   0.5f     // what's played (top left) and the series' score (top right) in from here, the name landed, over...
#define IN_NAME_REST_T 0.35f
#define IN_CORNER_Y    0.07f    // what's played, top left: on a row this far down the screen...
#define IN_CORNER_PX   54       // ...this tall (the lobby's mode's: ROOM_MODE_H; the series' score's)...
#define IN_CORNER_SUB_PX 18     // ...in letters this tall, in its middle...
#define IN_CORNER_SLIDE 30      // ...sliding in from this far left
#define IN_SCORE_SEP   16       // the series' score, top right, on the corner's row and as tall: each number this far off the colon...
#define IN_SCORE_W     116      // ...the numbers in this much room...
#define IN_SCORE_NAME_GAP 18    // ...a side's name this far off them, either side...
#define IN_SCORE_NAME_PX 28     // ...this tall

TRANSIENT static float in_heard = MATCH_CUE_NONE;   // its clock as last heard (MatchFx_Cue)
TRANSIENT static double in_from;                     // when it began on the UI's clock: the flyover runs on real time (held, it keeps flying)

// Text over the map, in r's middle row: a dark copy a little under it so it
// reads over any wall.
static void In_Shadowed(qwl_rect_t r, qwl_text_t t, qwl_halign_t ha, const char *s)
{
	qwl_text_t sh = t;
	sh.color = QWL_RGB(HEX_BLACK, IN_SHADOW_A);
	UI_TextBox(Rect(r.x + IN_SHADOW_D, r.y + IN_SHADOW_D, r.w, r.h), sh, ha, VA_MIDDLE, s);
	UI_TextBox(r, t, ha, VA_MIDDLE, s);
}

// ...a line centred across the screen in a box at y, h tall.
static void In_ShadowCentred(float y, float h, qwl_text_t t, const char *s)
{
	In_Shadowed(Rect(0, y, CW, h), t, HA_CENTER, s);
}

// The server the match is played on, centred across the screen in a box at
// y, h tall: its flag (none known: none) and its city, over the map with a
// dark copy under the words. Nothing when the match doesn't say (a mock's:
// Stockholm).
static void In_Server(float y, float h)
{
	const qwl_mm_t *mt = Match_Session();
	const char *region = mt ? mt->region : "se";
	qwl_text_t t = TLabel(IN_SERVER_PX, COL_WHITE);
	char city[64], cc[8];
	float fh, f, x;
	if (!region[0]) return;
	t.track = 0.35f;
	strlcpy(city, Match_ServerCity(region), sizeof(city));   // (va's ring and a static: kept at once)
	strlcpy(cc, Match_ServerCountry(region), sizeof(cc));
	fh = UI_CapHeight(t) * IN_FLAG_K;
	f = FlagWidth(fh, cc);
	if (f > 0) f += fh * IN_FLAG_GAP;
	x = (CW - f - UI_TextWidth(t, city)) / 2;
	if (f > 0) Draw_FlagSized(x, y + h / 2, fh, cc);
	In_Shadowed(Rect(x + f, y, CW, h), t, HA_LEFT, city);
}

// What the blast gives birth to in the middle of the screen (VS; a further
// map's name), m seconds after the map's cut in: how far it's born (0..1,
// returned); *land: its size as it lands, swelling past it and settling;
// *hot: how white-hot it still is, cooling.
static float In_Born(float m, float *land, float *hot)
{
	float born = Clamp01((m - IN_VS) / IN_VS_T);
	*land = 0.3f + 0.7f * EaseOutBack(born);
	*hot = 1 - EaseInOutCubic(Clamp01((m - IN_VS_COOL) / IN_VS_COOL_T));
	return born;
}

// ...its light behind it in the screen's middle, w by h, a strong: the
// accent's round it, breathing, white over that while it's hot.
static void In_BornLight(float w, float h, float a, float hot)
{
	UI_BlendAdd();
	MatchFx_Light(CW / 2, CH * 0.5f, w, h, "glow-white", COL_ACCENT, a * (0.3f + 0.08f * (float)sin(UI_AnimTime() * 2.4)));
	MatchFx_Light(CW / 2, CH * 0.5f, w, h, "glow-white", COL_WHITE, a * 0.6f * hot);
	UI_BlendNormal();
}

// A side in the way into the game, after Overwatch's: its name over it (a
// clan's, a ladder team's: Match_Side), then a row a player — a solid strip,
// their portrait framed in the side's kit as the lobby's are, their name.
// (Not their cover: a cover is the profile card's, not a row's ground; no
// rank badge either.)
static void Draw_IntroSide(const qwl_roster_t *ro, qwl_rect_t box, qbool right, int first, int n, float e)
{
	qwl_match_side_t sd = Match_Side(right);
	float rh = CH * (n <= 2 ? IN_ROW_BIG : IN_ROW);
	float h = n * rh + (n - 1) * IN_ROW_GAP, y = box.y + (box.h - h) / 2;
	float old = PushAlpha(e), x = box.x + (right ? 1 : -1) * IN_SLIDE * (1 - e);
	int i;
	// the side's name over its first row: a card as its rows are, its kit's swatch (shirt over pants), the name in
	// white (a clan's: its kit's two colours)
	if (sd.name[0]) {
		float hh = rh * IN_HEAD_H, cs = hh * 0.46f;
		qwl_rect_t head = Rect(x, y - IN_ROW_GAP - hh, box.w, hh), chip = Rect(head.x + rh * 0.1f, head.y + (hh - cs) / 2, cs, cs);
		qwl_text_t tt = THead(hh * 0.42f, COL_WHITE);
		tt.track = 0.14f;
		UI_Box(head, QWL_RGB(QWL_HEX_BOX, 255));
		UI_Fill(Rect(chip.x, chip.y, chip.w, chip.h / 2), sd.top);
		UI_Fill(Rect(chip.x, chip.y + chip.h / 2, chip.w, chip.h - chip.h / 2), sd.pants);
		MatchFx_KitText(Rect(chip.x + cs + hh * 0.4f, head.y, head.w - cs - hh, hh), tt, HA_LEFT, &sd, QwPlain(sd.name));
	}
	for (i = 0; i < n; i++, y += rh + IN_ROW_GAP) {
		int p = first + i;
		qwl_rect_t r = Rect(x, y, box.w, rh), slot = RInset(Rect(x, y, rh, rh), rh * 0.1f);
		qwl_rect_t pic = RInset(slot, slot.w * (MATCH_FACE_LINE + MATCH_FACE_GAP));
		qwl_text_t nt = TName(rh * 0.34f, COL_WHITE);
		float tx = slot.x + slot.w + rh * 0.22f;
		UI_Box(r, QWL_RGB(QWL_HEX_BOX, 255));   // the UI's card, edged
		UI_AvatarSquare(pic, ro->p[p].avatar, 1.0f);
		MatchFx_KitFrame(slot, MatchFx_KitRadius(slot), &sd);   // its frame, a gap off it, the corners parallel
		UI_TextBox(Rect(tx, r.y, r.w * 0.6f, r.h), nt, HA_LEFT, VA_MIDDLE, QwPlain(ro->p[p].name));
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
// all of it going to the game, your view (INTRO_OUT_AT). Its sounds: a
// cinematic hit as VS is born over a sub-bass one, then the announcer
// saying the map (one it has a word for). t: seconds into
// it; a preview (qwl_intro) without a match: the mock's players. A further
// map of the series: In_DrawMap's instead.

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

// The ground under it, t in: the map itself flown over (in its game), else
// its shot drawing in slowly over `secs`; black till it cuts in (IN_MAP_AT),
// `shade` dark over it after; `label`, the black's from before it, going
// (NULL: none, the caller's own).
static void In_Ground(float t, float secs, const char *map, float shade, const char *label)
{
	float cut = Clamp01((t - IN_MAP_AT) / IN_CUT_T);
	if (cls.state == ca_active && !cls.demoplayback) {   // in its game: black till it cuts in (a stream's: its shot, the camera its)
		QWL_Host_Flyover(max(0.0f, (float)(UI_Now() - in_from) - IN_MAP_AT));
		UI_Fill(Rect(0, 0, CW, CH), QWL_RGB(HEX_BLACK, (int)(255 * max(1 - cut, shade))));
	}
	else MatchFx_MapGround(map, 1.0f + IN_PUSH * Clamp01(t / secs), cut, shade);
	if (label && t < IN_MAP_AT) {
		float o = PushAlpha(1 - EaseOutCubic(t / IN_MAP_AT));
		Join_Draw(JOIN_BLACK_T + 1, label, NULL);   // (all of it in)
		PopAlpha(o);
	}
}

// A side's name beside the series' score, ending at xr on the row at y, in
// its side's colour, no dark copy under it: a ladder team's RED / BLUE, else
// `name` — a duel's player (yours blue, theirs red), a clan (its kit's two
// colours, the pants' under the shirt's: MatchFx_KitText). Returns its width.
static float In_ScoreName(float xr, float y, qbool them, const char *name)
{
	qwl_match_side_t sd = Match_Side(them);
	qwl_text_t t = TName(IN_SCORE_NAME_PX, sd.top);   // (a side's name as written)
	const char *s = sd.ladder ? sd.name : QwPlain(name);
	float w = UI_TextWidth(t, s);
	MatchFx_KitText(Rect(xr - CW / 2, y, CW / 2, IN_CORNER_PX), t, HA_RIGHT, &sd, s);
	return w;
}

// A further map's presentation: the map before it's result (the series'
// score, its sides' names), this map's place in the series, what's played.
typedef struct { const qwl_result_t *r; int no, maps; const char *what; } in_next_t;

// The series' score going into this map, at the top right, across from
// what's played (In_MapCorner: its row, its height, the same way in from the
// screen's edge, over its shade): each side's name (In_ScoreName) either side
// of the maps it has won (each number the accent's once it's over 0, the
// colon between them white) (the last map's result r, its winner the server's
// or by its frags; a preview without one: 1 : 0, the lobby's sides).
static void In_SeriesScore(const qwl_result_t *r, float e)
{
	qwl_match_side_t ours = Match_Side(false), theirs = Match_Side(true);
	qbool known = r->maps > 0 && r->side[0][0] && r->side[1][0];
	int w = known ? Result_MapWinner(r) : 1, us = known ? r->won_us + (w == 1) : 1, them = known ? r->won_them + (w == 2) : 0;
	qwl_text_t num = THead(IN_CORNER_PX, COL_WHITE);
	float o = PushAlpha(e), y = CH * IN_CORNER_Y, half = IN_SCORE_W / 2.0f;
	float xr = CW - ROOM_SIDE_X + IN_CORNER_SLIDE * (1 - e);
	float cx = xr - In_ScoreName(xr, y, true, known ? r->side[1] : theirs.name) - IN_SCORE_NAME_GAP - half;
	In_Shadowed(Rect(cx - IN_SCORE_SEP, y, 2 * IN_SCORE_SEP, IN_CORNER_PX), num, HA_CENTER, ":");
	num.color = us > 0 ? COL_ACCENT : COL_WHITE;   // (a map won: the accent's; none yet, white)
	In_Shadowed(Rect(cx - half, y, half - IN_SCORE_SEP, IN_CORNER_PX), num, HA_RIGHT, va("%d", us));
	num.color = them > 0 ? COL_ACCENT : COL_WHITE;
	In_Shadowed(Rect(cx + IN_SCORE_SEP, y, half - IN_SCORE_SEP, IN_CORNER_PX), num, HA_LEFT, va("%d", them));
	In_ScoreName(cx - half - IN_SCORE_NAME_GAP, y, false, known ? r->side[0] : ours.name);
	PopAlpha(o);
}

// What's being played, at the top left as the lobby has its mode
// (ROOM_SIDE_X), on the series' score's row, sliding in from the left; over
// a shade down from the top, with a dark copy under it, so it reads over any
// map.
static void In_MapCorner(const char *what, float e)
{
	float o = PushAlpha(e), x = ROOM_SIDE_X - IN_CORNER_SLIDE * (1 - e), y = CH * IN_CORNER_Y;
	qwl_text_t sub = TLabel(IN_CORNER_SUB_PX, COL_ACCENT);
	sub.track = 0.3f;
	UI_Pic(Rect(0, 0, CW, CH * IN_TOP_SHADE_H), "shade-top", IN_TOP_SHADE);
	In_Shadowed(Rect(x, y, CW / 2, IN_CORNER_PX), sub, HA_LEFT, what);
	PopAlpha(o);
}

// A further map of the series, presented as VS is on the way into the match:
// the switch's SWITCHING MAP held till the map's in under it, then going off
// it (never black between them), the map flown over; the same blast in the
// middle of the screen (MatchFx_Blast) and the map's name born of it where VS
// would be — out of its light, white-hot, swelling past its size and
// settling, cooling to the accent, which map of the series it is over it in
// white; VS's sub-bass boom as it's born (not its hit), the announcer saying
// the map soon after; then what's played at the top left
// and the series' score at the top right; a hold; all of it going to the game,
// your view (INTRO_MAP_OUT_AT). t: seconds into it.
static void In_DrawMap(float t, const char *map, const in_next_t *nx)
{
	float out = 1 - EaseInOutCubic(Clamp01((t - INTRO_MAP_OUT_AT) / (INTRO_MAP_SECS - INTRO_MAP_OUT_AT)));
	float m = t - IN_MAP_AT, was = MatchFx_Heard(in_heard, t), cx = CW / 2, cy = CH * 0.5f, old;
	float land, hot, born = In_Born(m, &land, &hot), a = Clamp01(born * 3);
	float rest = EaseOutCubic(Clamp01((m - IN_NAME_REST) / IN_NAME_REST_T));   // the score and the corner, once the name's landed
	float nh = CH * IN_NAME_H * land;
	qwl_text_t name = THead(nh, ColorMix(COL_ACCENT, COL_WHITE, hot)), no = TLabel(nh * IN_NAME_NO_K, COL_WHITE);   // (hot: white)
	no.track = 0.3f;
	MatchFx_Cue(was, t, IN_MAP_AT + IN_VS, QWL_SND_VS_BASS);   // (the boom alone: not VS's hit over it)
	MatchFx_CueMap(was, t, IN_MAP_AT + IN_NAME_SND, map, nx->no);
	if (t < in_heard || in_heard == MATCH_CUE_NONE) in_from = UI_Now() - t;   // begun (again)
	in_heard = t;
	old = PushAlpha(out);
	In_Ground(t, INTRO_MAP_SECS, map, IN_NAME_SHADE * a, NULL);
	if (t < IN_MAP_AT + IN_BAND_OUT) {   // the switch's band and its black: held till the map's in under them, then going off it
		float o = PushAlpha(1 - EaseInOutCubic(Clamp01((t - IN_MAP_AT) / IN_BAND_OUT)));
		Join_Draw(JOIN_BLACK_T + 1, "SWITCHING MAP", NULL);   // (all of it in)
		PopAlpha(o);
	}
	if (m > 0) MatchFx_Blast(cx, cy, m, CH);
	if (born > 0) {   // the name, born of the blast (as VS: a dark well behind it, the accent's light round it, white while it's hot)
		float o = PushAlpha(a);
		UI_PicTint(Rect(cx - CH * 0.9f, cy - nh * 1.9f, CH * 1.8f, nh * 3.8f), "glow-white", COL_BLACK, IN_NAME_WELL);
		In_BornLight(CH * IN_NAME_LIGHT_W * land, nh * 3.0f, 1, hot);   // (its alpha: the name's, pushed)
		In_ShadowCentred(cy - nh / 2, nh, name, UI_Upper(map));
		In_ShadowCentred(cy - nh / 2 - nh * (IN_NAME_NO_GAP + IN_NAME_NO_K), nh * IN_NAME_NO_K, no, va("MAP %d OF %d", nx->no, nx->maps));
		PopAlpha(o);
	}
	if (rest > 0) {
		In_MapCorner(nx->what, rest);   // (first: its shade is under the score too)
		In_SeriesScore(nx->r, rest);
	}
	PopAlpha(old);
	// over a game: out to black, as the match's way in
	if (cls.state == ca_active) UI_Fill(Rect(0, 0, CW, CH), QWL_RGB(HEX_BLACK, (int)(255 * (1 - out))));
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
	if (Match_IntroSwitched()) {   // a further map of the series: presented, no more
		in_next_t nx;
		nx.r = Result_Last();
		nx.no = Match_Previewing() ? 2 : In_MapNo(map);   // (a preview has no series: its second map, as the first further one is)
		nx.maps = Match_SeriesMaps();
		nx.what = Match_QueueName(0);
		In_DrawMap(t, map, &nx);
		return;
	}
	MatchFx_Cue(was, t, IN_MAP_AT + IN_VS, QWL_SND_INTRO);
	MatchFx_Cue(was, t, IN_MAP_AT + IN_VS, QWL_SND_VS_BASS);
	MatchFx_CueMap(was, t, IN_MAP_AT + IN_SND_MAP, map, In_MapNo(map));
	if (t < in_heard || in_heard == MATCH_CUE_NONE) in_from = UI_Now() - t;   // begun (again)
	in_heard = t;
	old = PushAlpha(out);

	In_Ground(t, INTRO_SECS, map, IN_SHADE * (1 - sides), "ENTERING GAME");   // (a shade on it till the sides come)

	if (m > 0) MatchFx_Blast(cx, cy, m, CH);
	{   // VS, born of the blast: out of its light, white-hot, swelling past its size and
		// settling, cooling to its colours; holding; then drawing in to make room as the
		// sides come (they set off half way through it); its light behind it, breathing
		// (pictures: scaled freely, no glyphs to rasterise)
		float land, hot, born = In_Born(m, &land, &hot);
		float shrink = EaseInOutCubic(Clamp01((m - IN_VS_IN) / IN_VS_IN_T)), k = land * (1 - 0.55f * shrink);
		float w = CH * 0.42f * k, h = w * MATCH_VS_ASPECT, a = Clamp01(born * 3);
		if (born > 0) {
			qwl_rect_t vr = Rect(cx - w / 2, cy - h / 2, w, h);
			// over the live map: a soft dark well behind it and a shadow under it, so it holds over a bright wall
			UI_PicTint(Rect(cx - w * 1.4f, cy - h * 1.7f, w * 2.8f, h * 3.4f), "glow-white", COL_BLACK, a * IN_VS_WELL);
			UI_PicTint(Rect(vr.x + h * 0.04f, vr.y + h * 0.06f, vr.w, vr.h), "vs-mark", COL_BLACK, a * IN_VS_SHADOW);
			In_BornLight(w * 1.6f, h * 1.4f, a, hot);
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
		In_Server(CH * IN_TITLE_Y + 26 + CH * 0.09f + IN_SERVER_GAP + dy, IN_SERVER_H);
		PopAlpha(o);
	}
	PopAlpha(old);

	if (cls.state == ca_active) UI_Fill(Rect(0, 0, CW, CH), QWL_RGB(HEX_BLACK, (int)(255 * (1 - out))));   // over a game: out to black (the way into its eyes comes out of it: QWL_Host_Camera)
}

void Intro_DrawWatched(float t, const qwl_result_t *r, const char *map)
{
	in_next_t nx;
	nx.r = r;
	nx.no = min(r->map_no + 1, r->maps);
	nx.maps = r->maps;
	nx.what = r->mode;
	In_DrawMap(t, map, &nx);
}

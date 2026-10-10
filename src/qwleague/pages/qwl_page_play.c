/*
QWLeague screen — PLAY, after Overwatch's play screen: a room of its own
(the shell cross-fades its own ground in; the PLAY tab goes quiet, a
flare running out along the bar as you arrive). The modes across the top as
tiles, the one picked in its colour; under it on the left the mode's
title and its queues (ranked, the premade team where there is one,
unranked) — click one to find a match; on the right your group,
a slot for each player the mode puts on a side; in the middle, where
Overwatch stands your hero, you on a card: your portrait as you wear it,
name, tier and how your season stands. The queue's state along the foot.
*/

#include "qwl_menu.h"

#define PL_HELMETS 2       // the hero's helmets (helmets[])

enum {
	HIT_TILE0 = QWL_HITS_PLAY, HIT_TILE4 = HIT_TILE0 + 4,   // the modes, across the top
	HIT_CARD0, HIT_CARD2 = HIT_CARD0 + 2,                // the picked mode's queues: ranked solo, premade, unranked
	HIT_PRIMARY,                                         // cancel / ready
	HIT_MAPS, HIT_SERVER,
	HIT_HELMET0, HIT_HELMET_LAST = HIT_HELMET0 + PL_HELMETS - 1   // the hero's helmets
};

#define PL_BASES      5          // modes across the top: the solo ones (qwl_mock_modes 0..4)

#define FX_PLAY_HEX   QWL_HITS_PLAY   // FX emitter ids (qwl_fx.h) have their own space: two from here

#define PL_HEX_AIM    0x2fb8e0
#define PL_HEX_2ON2   0x3fbf6a
#define PL_HEX_4ON4   0x8a6cf5
#define PL_HEX_4ON4X  0xe8a530
#define PL_HEX_PLATE  0x1d1f28   // a tile / card's own plate (COL_ROW's)

static int          mode_sel = 0;           // qwl_mock_modes: the queue picked (a base mode, or its premade team)
static qbool        unranked;               // ...and whether it's the mode's unranked queue
static qwl_qstate_t qstate = Q_IDLE;
static double       qstamp = 0;             // when the current queue state began

// ---------------------------------------------------------------------------
// queue flow (mock)

static void Queue_Set(qwl_qstate_t s)
{
	qstate = s;
	qstamp = curtime;
}

void Queue_Think(void)
{
	double el = curtime - qstamp;
	switch (qstate) {
		case Q_SEARCHING:
			if (el > MOCK_SEARCH_SECS) {
				Queue_Set(Q_FOUND);
				S_LocalSound("misc/secret.wav");
			}
			break;
		case Q_FOUND:
			if (el > MOCK_READY_SECS) {
				Queue_Set(Q_IDLE); // missed the ready window
			}
			break;
		case Q_READY:
			if (el > MOCK_OPP_WAIT) {
				Queue_Set(Q_CONNECTING);
			}
			break;
		case Q_CONNECTING:
			if (el > MOCK_CONNECT_SECS) {
				Queue_Set(Q_IDLE);
			}
			break;
		default:
			break;
	}
}

static void Queue_Primary(void)
{
	switch (qstate) {
		case Q_IDLE:      Queue_Set(Q_SEARCHING); UI_Sound(QWL_SND_CONFIRM); break;
		case Q_SEARCHING: Queue_Set(Q_IDLE);      UI_Sound(QWL_SND_BACK); break;
		case Q_FOUND:     Queue_Set(Q_READY);     UI_Sound(QWL_SND_CONFIRM); break;
		default: break;
	}
}

// ---------------------------------------------------------------------------
// drawing

// The mode across the top a queue belongs to (the premade teams to theirs).
static int BaseOf(int mi)
{
	int i;
	if (!qwl_mock_modes[mi].arranged) return mi;
	for (i = 0; i < PL_BASES; i++) if (qwl_mock_modes[i].team_size == qwl_mock_modes[mi].team_size) return i;
	return 0;
}

// A base mode's queues: ranked solo, its premade team if it has one, and
// unranked (the mode's index with PL_UNRANKED set). Returns how many.
#define PL_UNRANKED 0x100
static int Queues(int base, int *out)
{
	int n = 0, i;
	out[n++] = base;
	for (i = PL_BASES; i < QWL_MODES; i++)
		if (qwl_mock_modes[i].arranged && qwl_mock_modes[i].team_size == qwl_mock_modes[base].team_size && base != 1) out[n++] = i;
	out[n++] = base | PL_UNRANKED;
	return n;
}

static color_t ModeColor(int base, int a)
{
	static const unsigned hex[PL_BASES] = { QWL_HEX_ACCENT, PL_HEX_AIM, PL_HEX_2ON2, PL_HEX_4ON4, PL_HEX_4ON4X };
	return QWL_RGB(hex[bound(0, base, PL_BASES - 1)], a);
}

// The picked mode's colour: the room's coloured facets take it (the shell's
// Draw_PlayGround).
color_t Play_Accent(void)
{
	return ModeColor(BaseOf(mode_sel), 255);
}

// Element i of the page arriving: 0..1.
static float In(float delay, float dur)
{
	return EaseOutCubic(Clamp01((PageClock() - delay) / dur));
}

static void Draw_ModeTile(int i, qwl_rect_t r)
{
	const qwl_mode_t *m = &qwl_mock_modes[i];
	qbool sel = BaseOf(mode_sel) == i;
	float k = UI_HoverK(HIT_TILE0 + i);
	color_t plate = sel ? ModeColor(i, 255) : QWL_RGB(PL_HEX_PLATE, 235);
	qwl_rect_t art = Rect(r.x + r.w * 0.42f, r.y, r.w * 0.58f, r.h);

	UI_Region(HIT_TILE0 + i, r);
	UI_GrowBegin(HIT_TILE0 + i, r);
	UI_Card(r, plate);
	UI_PicRounded(art, m->art, 432 / 222.0f, QWL_RADIUS_SOFT, sel ? 0.9f : 0.45f + 0.3f * k);
	UI_PicTint(Rect(art.x, r.y, WP(70), r.h), "hwash", plate, 1.0f);   // the art fading into the plate
	UI_TextBox(Rect(r.x + WP(24), r.y, r.w * 0.5f, r.h), THead(WP(26), COL_WHITE), HA_LEFT, VA_MIDDLE, UI_Upper(m->label));
	UI_GrowEnd();
}

// A queue: the mode's colour on a block at its left with who's on a side,
// what it is on the plate. Searching, it says so and counts.
static void Draw_QueueCard(int slot, int q, qwl_rect_t r)
{
	int mi = q & ~PL_UNRANKED, base = BaseOf(mi);
	const qwl_mode_t *m = &qwl_mock_modes[mi];
	qbool un = (q & PL_UNRANKED) != 0, mine = mi == mode_sel && un == unranked && qstate != Q_IDLE;
	float k = UI_HoverK(HIT_CARD0 + slot), bw = r.h * 1.25f;
	qwl_text_t nt = THead(WP(26), COL_WHITE), st = TLabel(WP(12), mine ? ModeColor(base, 255) : COL_FG_2);
	const char *glyph = base == 1 ? "AIM" : va("%dV%d", m->team_size, m->team_size);
	const char *sub = un ? (m->team_size > 1 ? "AUTO-FILLED  -  NO POINTS AT STAKE" : "SOLO  -  NO POINTS AT STAKE")
	                : m->arranged ? "YOUR TEAM  -  BEST OF 3" : m->team_size > 1 ? "SOLO  -  AUTO-FILLED  -  BEST OF 3" : "SOLO  -  BEST OF 3";

	st.track = 0.2f;
	if (mine) sub = qstate == Q_SEARCHING ? va("SEARCHING   %s", FmtClock(curtime - qstamp)) : "MATCH FOUND";
	UI_Region(HIT_CARD0 + slot, r);
	UI_GrowBegin(HIT_CARD0 + slot, r);
	UI_Card(r, QWL_RGB(PL_HEX_PLATE, (int)(225 + 30 * k)));
	// the block (unranked: quieter, the mode's colour in its glyph): its left
	// corners the card's, square where it meets the plate
	UI_Card(Rect(r.x, r.y, bw, r.h), un ? COL_ROW_HOT : ModeColor(base, 255));
	UI_Fill(Rect(r.x + bw - QWL_RADIUS_SOFT, r.y, QWL_RADIUS_SOFT, r.h), un ? COL_ROW_HOT : ModeColor(base, 255));
	if (mine) UI_Fill(Rect(r.x + bw, r.y + r.h - WP(3), (r.w - bw) * (0.5f + 0.5f * (float)sin(curtime * 3)), WP(3)), ModeColor(base, 255));
	UI_TextBox(Rect(r.x, r.y, bw, r.h), THead(WP(38), un ? ModeColor(base, 255) : COL_WHITE), HA_CENTER, VA_MIDDLE, glyph);
	UI_TextAt(r.x + bw + WP(26), r.y + r.h / 2 - UI_CapHeight(nt) - WP(6), nt, un ? va("UNRANKED %s", UI_Upper(m->label)) : m->arranged ? "PREMADE TEAM" : va("RANKED %s", UI_Upper(m->label)));
	UI_TextAt(r.x + bw + WP(26), r.y + r.h / 2 + WP(8), st, sub);
	UI_GrowEnd();
}

static void Draw_Left(float x, float y, float e)
{
	int base = BaseOf(mode_sel), q[3], n = Queues(base, q), i;
	float old = PushAlpha(e), w = WP(560), ch = WP(104);
	qwl_text_t k = TLabel(WP(15), ModeColor(base, 255));
	k.track = 0.3f;
	x -= WP(40) * (1 - e);
	UI_TextAt(x, y, THead(WP(84), COL_WHITE), UI_Upper(qwl_mock_modes[base].label));
	UI_TextAt(x, y + WP(98), k, "SELECT A QUEUE");
	y += WP(150);
	for (i = 0; i < n; i++) Draw_QueueCard(i, q[i], Rect(x, y + i * (ch + WP(12)), w, ch));
	y += n * (ch + WP(12)) + WP(16);
	{   // where it'll be played, and on what
		qwl_text_t t = TLabel(WP(11), COL_FG_2);
		qwl_rect_t a = Rect(x, y, WP(290), WP(44)), b = Rect(x + WP(302), y, WP(200), WP(44));
		t.track = 0.2f;
		UI_Card(a, QWL_RGB(PL_HEX_PLATE, 200));
		UI_Pic(Rect(a.x + WP(14), a.y + a.h / 2 - WP(5), WP(16), WP(10)), "flag-se", 1.0f);
		UI_TextBox(Rect(a.x + WP(40), a.y, a.w, a.h), t, HA_LEFT, VA_MIDDLE, "EUROPE  -  STOCKHOLM");
		UI_Region(HIT_SERVER, a);
		UI_Card(b, QWL_RGB(PL_HEX_PLATE, 200));
		UI_Pic(Rect(b.x + WP(14), b.y + b.h / 2 - WP(7), WP(14), WP(14)), "icon-map", 1.0f);
		UI_TextBox(Rect(b.x + WP(38), b.y, b.w, b.h), t, HA_LEFT, VA_MIDDLE, "SEASON MAPS");
		UI_Region(HIT_MAPS, b);
	}
	PopAlpha(old);
}

// Your group: a slot for each player the mode puts on a side — yours, then
// the rest (to invite for a premade team, filled for you on a solo queue).
static void Draw_Group(float right, float y, float e)
{
	const qwl_mode_t *m = &qwl_mock_modes[mode_sel];
	qwl_me_t me = QWL_API_Me();
	int ti = TierFor(me.elo), i;
	float old = PushAlpha(e), w = WP(480), x;
	qwl_text_t k = TLabel(WP(14), COL_FG_2);
	k.track = 0.25f;
	right += WP(40) * (1 - e);
	x = right - w;
	UI_TextBox(Rect(x, y, w, 0), THead(WP(84), COL_WHITE), HA_RIGHT, VA_TOP, "GROUP");
	UI_TextBox(Rect(x, y + WP(98), w, 0), k, HA_RIGHT, VA_TOP, va("GROUP MEMBERS  %d / %d", 1, m->team_size));
	y += WP(150);
	{
		qwl_rect_t me_r = Rect(x, y, w, WP(88));
		qwl_text_t nt = THead(WP(24), COL_WHITE), tt = TLabel(WP(12), QWL_RGB(tiers[ti].hex, 255));
		tt.track = 0.25f;
		UI_Card(me_r, QWL_RGB(PL_HEX_PLATE, 235));
		UI_Fill(Rect(me_r.x, me_r.y, WP(3), me_r.h), ModeColor(BaseOf(mode_sel), 255));
		UI_Avatar(Rect(me_r.x + WP(18), me_r.y + WP(14), WP(60), WP(60)), me.avatar_id, 1.0f);
		UI_TextAt(me_r.x + WP(96), me_r.y + WP(22), nt, UI_Upper(me.state == QWL_ME_READY ? me.username : "YOU"));
		UI_TextAt(me_r.x + WP(96), me_r.y + WP(54), tt, va("%s  -  %s", UI_Upper(tiers[ti].label), FmtThousands(me.elo)));
		y += me_r.h + WP(10);
	}
	for (i = 1; i < m->team_size; i++, y += WP(70) + WP(10)) {
		qwl_rect_t r = Rect(x, y, w, WP(70));
		UI_Card(r, QWL_RGB(PL_HEX_PLATE, 150));
		if (m->arranged) UI_TextBox(r, THead(WP(32), COL_FG_DIM), HA_CENTER, VA_MIDDLE, "+");
		else UI_TextBox(r, TLabel(WP(12), COL_FG_FAINT), HA_CENTER, VA_MIDDLE, "FILLED FOR YOU");
	}
	PopAlpha(old);
}

// One figure on the stage card: big, its name under it, centred in r.
static void Draw_StageStat(qwl_rect_t r, const char *value, color_t c, const char *label)
{
	qwl_text_t v = THead(WP(28), c), l = TLabel(WP(10), COL_FG_DIM);
	l.track = 0.3f;
	UI_TextBox(Rect(r.x, r.y, r.w, 0), v, HA_CENTER, VA_TOP, value);
	UI_TextBox(Rect(r.x, r.y + UI_CapHeight(v) + WP(10), r.w, 0), l, HA_CENTER, VA_TOP, label);
}

// Where Overwatch stands your hero: the warrior, live in 3D, rigged (his
// .rig, his helmet a part of it on the head bone) and alive — breathing, now
// and then looking round, his eyes on the pointer — standing on the floor
// above the queue bar in the mode's light (progs/characters, made by
// tools/qwl_model3d.py). False when he can't be drawn: the card stands there.
#define PL_HERO_MODEL "progs/characters/warrior.md3"
#define PL_HERO_ARMS  14.0f    // degrees his arms come down from the A-pose he was made in
#define PL_HERO_H     WP(560)   // his box: he stands about this tall

// His helmets: parts of his model (part-helmet-<name>, placed on his head in
// Blender), each also on its own for its card here
// (warrior_part-helmet-<name>.md3).
static const struct { const char *part, *preview, *label; } helmets[PL_HELMETS] = {
	{ "helmet-combat", "progs/characters/warrior_part-helmet-combat.md3", "COMBAT" },
	{ "helmet-viking", "progs/characters/warrior_part-helmet-viking.md3", "VIKING" },
};
static int helmet;           // the one he wears
TRANSIENT static qwl_gaze_t hero_look;  // his eyes on the pointer

// The helmets on cards beside him, each turning slowly, live: click one to
// wear it. The worn one's card is lit and edged in the mode's colour.
static void Draw_HelmetPick(float x, float y, int base, float e)
{
	qwl_text_t t = TLabel(WP(11), COL_FG_DIM), tl = TLabel(WP(10), COL_FG_DIM);
	float old = PushAlpha(e), sz = WP(96), gap = WP(12);
	int i;
	t.track = 0.3f; tl.track = 0.25f;
	UI_TextAt(x, y, t, "HELMET");
	y += UI_CapHeight(t) + WP(12);
	for (i = 0; i < PL_HELMETS; i++) {
		qwl_rect_t r = Rect(x, y + i * (sz + gap), sz, sz);
		float k = UI_HoverK(HIT_HELMET0 + i), on = i == helmet ? 1.0f : 0.0f;
		UI_Region(HIT_HELMET0 + i, r);
		UI_GrowBegin(HIT_HELMET0 + i, r);
		UI_Card(r, QWL_RGB(PL_HEX_PLATE, (int)(200 + 40 * max(k, on))));
		UI_Model(r.x + r.w / 2, r.y + r.h - WP(26), r.h - WP(36), helmets[i].preview, (float)curtime * 25 + i * 90, 8, 1.45f,
		         ModeColor(base, 255), 0.55f + 0.45f * max(k, on), NULL, 1);
		tl.color = on > 0 ? COL_WHITE : COL_FG_DIM;
		UI_TextBox(Rect(r.x, r.y + r.h - WP(18), r.w, 0), tl, HA_CENTER, VA_TOP, helmets[i].label);
		if (on > 0) UI_Fill(Rect(r.x, r.y, WP(3), r.h), ModeColor(base, 255));   // worn: the mode's colour down its side
		UI_GrowEnd();
	}
	PopAlpha(old);
}

// The floor the hero stands on: polished black from `horizon` down, the room's
// facets stopping at it, a soft line of light where it meets them, a sheen
// near it and seams running to the middle for depth.
static void Draw_Floor(float cx, float horizon, float e)
{
	float old = PushAlpha(e), y = horizon, h = CH - horizon;
	int i;
	UI_Fill(Rect(0, y + WP(18), CW, h), COL_BG);
	UI_PicTint(Rect(0, y - WP(10), CW, WP(28)), "ramp", COL_BG, 1.0f);   // the facets dimming into it
	for (i = -8; i <= 8; i++) {   // seams to the middle, faint
		UI_Line(cx + i * WP(90), y + WP(18), cx + i * WP(260), CH, 1, QWL_RGB(QWL_HEX_FG, 9));
	}
	UI_BlendAdd();
	UI_PicTint(Rect(cx - CW * 0.45f, y + WP(4), CW * 0.9f, WP(70)), "glow-white", COL_WHITE, 0.09f);   // the sheen
	UI_PicTint(Rect(0, y + WP(16), CW, WP(4)), "line-fade", COL_WHITE, 0.22f);                     // the line where it meets the wall
	UI_BlendNormal();
	PopAlpha(old);
}

static qbool Draw_StageHero(float cx, float e, float dt)
{
	int base = BaseOf(mode_sel);
	qwl_model_pose_t idle;
	float foot = PAGE_BOTTOM - WP(108) + WP(14) * (1 - e);
	qbool drawn;

	Draw_Floor(cx, foot - WP(80), e);
	UI_BlendAdd();
	UI_PicTint(RCentered(Rect(cx, foot - PL_HERO_H * 0.45f, 0, 0), PL_HERO_H * 1.3f, PL_HERO_H * 1.2f), "glow-white", ModeColor(base, 255), 0.14f * e);
	UI_PicTint(RCentered(Rect(cx, foot, 0, 0), PL_HERO_H * 0.7f, WP(60)), "glow-white", ModeColor(base, 255), 0.35f * e);
	UI_BlendNormal();
	UI_CharacterLookAt(&hero_look, cx, foot - PL_HERO_H * 0.82f, PL_HERO_H * 0.9f, dt);
	UI_CharacterIdle(curtime, 1, PL_HERO_ARMS, &hero_look, &idle);   // breathing, looking round, following the pointer
	idle.wear = helmets[helmet].part;
	UI_ModelReflect(0.45f);   // standing on the polished floor
	drawn = UI_Model(cx, foot, PL_HERO_H, PL_HERO_MODEL, 0, 4, 1, ModeColor(base, 255), 1, &idle, e);
	if (drawn) Draw_HelmetPick(cx + PL_HERO_H * 0.3f, foot - PL_HERO_H * 0.62f, base, e);
	return drawn;
}

// ...else you, on a card — your portrait as you wear it (with qwl_hexframe 1
// the animated Overload hex frame and its hero), your name, your tier, and
// how your season stands in the mode.
static void Draw_Stage(float cx, float y, float e)
{
	qwl_me_t me = QWL_API_Me();
	int ti = TierFor(me.elo), base = BaseOf(mode_sel);
	float old = PushAlpha(e), w = WP(340), h = WP(420), pz = WP(150);
	qwl_rect_t card = Rect(cx - w / 2, y + WP(14) * (1 - e), w, h);
	qwl_text_t nt = THead(WP(34), COL_WHITE), tn = TLabel(WP(12), QWL_RGB(tiers[ti].hex, 255));
	float py = card.y + WP(34), ny = py + pz + WP(22), sy;
	tn.track = 0.3f;

	UI_BlendAdd();
	UI_PicTint(RCentered(Rect(cx, card.y + h * 0.4f, 0, 0), w * 2.2f, h * 1.6f), "glow-white", ModeColor(base, 255), 0.1f * e);
	UI_BlendNormal();
	UI_Drop(card, 26, 1.0f);
	UI_Card(card, QWL_RGB(PL_HEX_PLATE, 245));
	UI_Fill(Rect(card.x, card.y, card.w, WP(3)), ModeColor(base, 255));   // the mode's colour along its top
	if (qwl_hexframe.integer) {   // kept to the card: its column of light stops at the card's top
		UI_ClipBegin(card);
		Draw_HexFrame(RCentered(Rect(cx, py + pz / 2, 0, 0), pz * 1.25f, pz * 1.25f), HFRAME_OVERLOAD, me.avatar_id, "hooded", FX_PLAY_HEX);
		UI_ClipEnd();
	}
	else UI_Portrait(RCentered(Rect(cx, py + pz / 2, 0, 0), pz * 0.62f, pz * 0.62f), me.avatar_id, me.frame_id, QWL_RGB(tiers[ti].hex, 255), 0.25f);
	UI_TextBox(Rect(card.x, ny, card.w, 0), nt, HA_CENTER, VA_TOP, UI_Upper(me.state == QWL_ME_READY ? me.username : "YOU"));
	{   // the tier: its sigil and its name, centred
		float bs = WP(26), tw = bs + WP(8) + UI_TextWidth(tn, UI_Upper(tiers[ti].label)), tx = cx - tw / 2, ty = ny + UI_CapHeight(nt) + WP(16);
		Draw_TierBadge(Rect(tx, ty + UI_CapHeight(tn) / 2 - bs / 2, bs, bs), ti, false);
		UI_TextAt(tx + bs + WP(8), ty, tn, UI_Upper(tiers[ti].label));
		sy = ty + UI_CapHeight(tn) + WP(28);
	}
	// the season in the mode: two rows of two (mock until the stats hook-up)
	UI_Fill(Rect(card.x + WP(24), sy - WP(14), card.w - WP(48), 1), COL_RULE);
	{
		float cw = (card.w - WP(48)) / 2, rh = WP(64);
		qwl_rect_t c = Rect(card.x + WP(24), sy, cw, rh);
		Draw_StageStat(c, FmtThousands(me.elo), COL_WHITE, "POINTS");
		Draw_StageStat(ROffset(c, cw, 0), "#3", COL_WHITE, va("%s LADDER", UI_Upper(qwl_mock_modes[base].label)));
		Draw_StageStat(ROffset(c, 0, rh), "63%", COL_WIN, "WIN RATE");
		Draw_StageStat(ROffset(c, cw, rh), "24-14", COL_WHITE, "RECORD");
	}
	PopAlpha(old);
}

// The queue along the foot: a hint idle; searching, the clock and a way out;
// found, the call to ready up.
static void Draw_QueueBar(float cx, float y)
{
	qwl_text_t t = TLabel(WP(13), COL_FG_DIM);
	t.track = 0.3f;
	switch (qstate) {
		case Q_IDLE:
			UI_TextBox(Rect(cx - WP(300), y, WP(600), WP(56)), t, HA_CENTER, VA_MIDDLE, "PICK A QUEUE TO FIND A MATCH");
			break;
		case Q_SEARCHING:
			UI_Button(HIT_PRIMARY, Rect(cx - WP(190), y, WP(380), WP(56)), BTN_MUTED, va("SEARCHING  %s   -   CANCEL", FmtClock(curtime - qstamp)), 0);
			break;
		case Q_FOUND: {
			float left = (float)(MOCK_READY_SECS - (curtime - qstamp));
			qwl_rect_t b = Rect(cx - WP(190), y, WP(380), WP(56));
			UI_Button(HIT_PRIMARY, b, BTN_PRIMARY, "MATCH FOUND  -  READY", 0.5f + 0.3f * (float)sin(curtime * 5));
			UI_Fill(Rect(b.x + WP(12), b.y + b.h - WP(5), (b.w - WP(24)) * Clamp01(left / (float)MOCK_READY_SECS), 2), COL_WHITE);
			break;
		}
		case Q_READY:
			UI_Button(HIT_PRIMARY, Rect(cx - WP(190), y, WP(380), WP(56)), BTN_MUTED, "WAITING FOR OPPONENT", 0);
			break;
		case Q_CONNECTING:
			UI_Button(HIT_PRIMARY, Rect(cx - WP(190), y, WP(380), WP(56)), BTN_MUTED, "CONNECTING", 0);
			break;
	}
}

static void Draw_Play(float dt)
{
	float x0 = WP(70), x1 = CW - WP(70), th = WP(84), gap = WP(14);
	float tw = (x1 - x0 - (PL_BASES - 1) * gap) / PL_BASES, ty = BAR_H + WP(28), top = ty + th + WP(46);
	int i;

	if (login_pass.text[0]) {
		// never keep a password around once we're in
		memset(login_pass.text, 0, sizeof(login_pass.text));
		login_pass.pos = 0;
	}
	// the modes drop in, one after another
	for (i = 0; i < PL_BASES; i++) {
		float e = In(0.05f + 0.05f * i, 0.35f), old = PushAlpha(e);
		Draw_ModeTile(i, Rect(x0 + i * (tw + gap), ty - WP(16) * (1 - e), tw, th));
		PopAlpha(old);
	}
	if (!Draw_StageHero(CW / 2, In(0.35f, 0.6f), dt)) Draw_Stage(CW / 2, top, In(0.35f, 0.6f));
	Draw_Left(x0, top, In(0.2f, 0.45f));
	Draw_Group(x1, top, In(0.28f, 0.45f));
	Draw_QueueBar(CW / 2, PAGE_BOTTOM - WP(84));
}

// ---------------------------------------------------------------------------
// the page

static qbool Play_Click(int id)
{
	if (id >= HIT_TILE0 && id <= HIT_TILE4) {
		if (qstate == Q_IDLE && BaseOf(mode_sel) != id - HIT_TILE0) {
			mode_sel = id - HIT_TILE0;
			unranked = false;
			UI_Sound(QWL_SND_TICK);
		}
	}
	else if (id >= HIT_CARD0 && id <= HIT_CARD2) {
		int q[3], n = Queues(BaseOf(mode_sel), q), pick = id - HIT_CARD0, mi;
		qbool un;
		if (pick >= n) return true;
		mi = q[pick] & ~PL_UNRANKED; un = (q[pick] & PL_UNRANKED) != 0;
		if (qstate == Q_IDLE) { mode_sel = mi; unranked = un; Queue_Primary(); }
		else if (qstate == Q_SEARCHING && mi == mode_sel && un == unranked) Queue_Primary();   // its own card again: cancel
	}
	else if (id == HIT_PRIMARY) Queue_Primary();
	else if (id == HIT_MAPS || id == HIT_SERVER) { /* one server, the season's maps: nothing to pick yet */ }
	else if (id >= HIT_HELMET0 && id <= HIT_HELMET_LAST) {
		if (helmet != id - HIT_HELMET0) { helmet = id - HIT_HELMET0; UI_Sound(QWL_SND_TICK); }
	}
	else return false;
	return true;
}

static qbool Play_Key(int key, wchar unichar)
{
	switch (key) {
		case K_LEFTARROW:
		case K_RIGHTARROW:
			if (qstate == Q_IDLE) { mode_sel = (BaseOf(mode_sel) + (key == K_RIGHTARROW ? 1 : PL_BASES - 1)) % PL_BASES; unranked = false; }
			return true;
		case '1': case '2': case '3': case '4': case '5':
			if (qstate == Q_IDLE) { mode_sel = key - '1'; unranked = false; }
			return true;
		case K_ENTER:
		case K_SPACE:
			Queue_Primary();
			return true;
		case K_BACKSPACE:
			if (qstate == Q_SEARCHING || qstate == Q_FOUND) Queue_Set(Q_IDLE);
			return true;
		default:
			return false;
	}
}

// qwl_mock idle|search|found|ready|connecting — force a queue state
static qbool Play_Command(const char *name)
{
	const char *a = Cmd_Argc() > 1 ? Cmd_Argv(1) : "";
	if (strcmp(name, "qwl_mock")) return false;
	if (!strcmp(a, "idle")) Queue_Set(Q_IDLE);
	else if (!strcmp(a, "search")) Queue_Set(Q_SEARCHING);
	else if (!strcmp(a, "found")) Queue_Set(Q_FOUND);
	else if (!strcmp(a, "ready")) Queue_Set(Q_READY);
	else if (!strcmp(a, "connecting")) Queue_Set(Q_CONNECTING);
	else Com_Printf("qwl_mock <idle|search|found|ready|connecting>\n");
	return true;
}

// Ahead of the first visit: him and his helmets read and their textures
// loading, so the page arrives with him on it, not a stall.
static void Play_Prefetch(void)
{
	int i;
	UI_PreloadModel(PL_HERO_MODEL);
	for (i = 0; i < PL_HELMETS; i++) UI_PreloadModel(helmets[i].preview);
}

static void Play_Persist(qwl_persist_t *p)
{
	PERSIST(p, mode_sel);
	PERSIST(p, unranked);
	PERSIST(p, qstate);
	PERSIST(p, qstamp);
	PERSIST(p, helmet);
}

const qwl_page_t page_play = { .draw = Draw_Play, .click = Play_Click, .key = Play_Key, .command = Play_Command, .prefetch = Play_Prefetch,
                               .persist = Play_Persist };

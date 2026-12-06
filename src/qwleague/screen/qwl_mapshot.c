/*
QWLeague screen — a match's sides and its maps as the web draws them: QW's
shirt / pants palette, a side's light and swatch (a clan's kit, else red /
blue; a clan's kit in its two tones), a series' score, a tournament game's
event bar, and the map shot — a map's screenshot with its scoreboard on it
(RECENT GAMES, ACTIVE GAMES, the MATCH REPORT) — and the reel a long
series' shots slide along. Siblings: qwl_menu_common.c
and the rest qwl_menu.h lists.
*/

#include "qwl_menu.h"

// ---------------------------------------------------------------------------
// QW colours

// ezQuake's shirt / pants palette (frontend tokens/qwColors.ts): `swatch` is
// the scoreboard box, `bright` the same hue lifted for accents (16 = black).
static const unsigned qw_swatch[17] = { 0x7b7b7b, 0x533b1b, 0x4f4f73, 0x373707, 0x470000, 0x5f4707, 0x8f4333, 0x7f533f,
                                        0x573743, 0x5f333f, 0x6b5747, 0x2f4337, 0x7b6307, 0x2f2f7f, 0xb7330f, 0x8b0000, 0x000000 };
static const unsigned qw_bright[17] = { 0xb8b8b8, 0xb8833c, 0x7e7eb8, 0xb8b817, 0xb80000, 0xb88a0e, 0xb85642, 0xb8785b,
                                        0xb8748e, 0xb8637a, 0xb8967a, 0x81b897, 0xb8940a, 0x4444b8, 0xb8330f, 0xb80000, 0x6a6a74 };
color_t QwBright(int c, int a) { return QWL_RGB(qw_bright[bound(0, c, 16)], a); }
color_t QwSwatch(int c, int a) { return QWL_RGB(qw_swatch[bound(0, c, 16)], a); }
// A kit colour as a side's light: QwBright, but 16 (no colour) a grey that
// still reads as lit.
color_t QwLight(int c, int a) { return c == 16 ? QWL_RGB(QWL_HEX_KIT_NONE, a) : QwBright(c, a); }

// ---------------------------------------------------------------------------
// a match's sides

qbool SideKits(int top1, int top2)
{
	return top1 >= 0 && top2 >= 0 && top1 != top2;
}

// A side's light (text, dots, bars) and swatch (a scoreboard's frag box) — a
// clan's kit when the side has one (`kit`: its top colour; -1: none, red /
// blue), 0 for no side.
static color_t SideLight(int team, int kit, int a)
{
	static const unsigned hex[3] = { QWL_HEX_SIDE_NONE, QWL_HEX_SIDE1, QWL_HEX_SIDE2 };
	if (team < 1 || team > 2) return QWL_RGB(hex[0], a);
	return kit >= 0 ? QwLight(kit, a) : QWL_RGB(hex[team], a);
}

static color_t SideSwatch(int team, int kit, int a)
{
	static const unsigned hex[3] = { QWL_HEX_SWATCH_NONE, QWL_HEX_SWATCH1, QWL_HEX_SWATCH2 };
	if (team < 1 || team > 2) return QWL_RGB(hex[0], a);
	return kit >= 0 ? QwSwatch(kit, a) : QWL_RGB(hex[team], a);
}

int SideKitOf(qbool clans, int top1, int top2, int team)
{
	return clans && team >= 1 && team <= 2 && SideKits(top1, top2) ? (team == 1 ? top1 : top2) : -1;
}

color_t SideLightOf(qbool clans, int top1, int top2, int team, int a)
{
	return SideLight(team, SideKitOf(clans, top1, top2, team), a);
}

color_t SideSwatchOf(qbool clans, int top1, int top2, int team, int a)
{
	return SideSwatch(team, SideKitOf(clans, top1, top2, team), a);
}

// ---------------------------------------------------------------------------
// a score

color_t SeriesLead(int mine, int theirs)
{
	return mine >= theirs ? COL_WHITE : COL_FG_2;
}

void Draw_SeriesScore(qwl_rect_t r, int a, int b, color_t ca, color_t cb, const qwl_score_look_t *L)
{
	qwl_text_t ta = L->fig, tb = L->fig;
	const char *sa = va("%d", a), *sb = va("%d", b);
	float cy = r.y + r.h / 2, mid = r.w > 0 ? r.x + r.w / 2 : r.x, wa = UI_TextWidth(ta, sa), wb = UI_TextWidth(tb, sb);
	float xa = r.w > 0 ? r.x + L->gap : r.x - L->gap - wa, xb = r.w > 0 ? r.x + r.w - L->gap - wb : r.x + L->gap;
	ta.color = ca;
	tb.color = cb;
	UI_TextAt(xa, cy - UI_CapHeight(ta) / 2, ta, sa);
	UI_TextAt(mid - UI_TextWidth(L->sep, L->mark) / 2, cy - UI_CapHeight(L->sep) / 2 + L->sep_dy, L->sep, L->mark);
	UI_TextAt(xb, cy - UI_CapHeight(tb) / 2, tb, sb);
}

// ---------------------------------------------------------------------------
// a side's kit in two tones, a clan's tag, a tournament game's event bar

void SideTones(const qwl_feed_clan_t *clans, int team, color_t *top, color_t *bottom)
{
	const qwl_feed_clan_t *c = clans && team >= 1 && team <= 2 ? &clans[team - 1] : NULL;
	int top1 = clans ? clans[0].topcolor : -1, top2 = clans ? clans[1].topcolor : -1;
	if (c && c->topcolor >= 0 && c->topcolor <= 16 && c->bottomcolor >= 0 && c->bottomcolor <= 16) {
		*top = QwSwatch(c->topcolor, 255);
		*bottom = QwSwatch(c->bottomcolor, 255);
		return;
	}
	*top = *bottom = SideSwatchOf(clans != NULL, top1, top2, team, 255);
}

// A rounded box in two tones, the bottom half in `bottom` (the corners kept); one when they're the same.
static void KitFill(qwl_rect_t r, float radius, color_t top, color_t bottom)
{
	UI_NineSliceTint(r, radius, "rr-white", top, 1.0f);
	if (top == bottom) return;
	UI_ClipBegin(Rect(r.x, r.y + r.h / 2, r.w, r.h / 2));
	UI_NineSliceTint(r, radius, "rr-white", bottom, 1.0f);
	UI_ClipEnd();
}

void Draw_ClanTag(qwl_rect_t tile, const qwl_feed_clan_t *clans, int team)
{
	color_t top, bottom;
	qwl_text_t tt = TLabel(WP(9), COL_WHITE);
	const char *tag = clans[team - 1].tag;
	float w;
	SideTones(clans, team, &top, &bottom);
	KitFill(tile, WP(4), top, bottom);
	w = QwTextWidth(tt, tag);
	w = min(w, tile.w - WP(4));
	Draw_QwText(tile.x + (tile.w - w) / 2, tile.y + (tile.h - UI_CapHeight(tt)) / 2, tt, tile.w - WP(4), tag);
}

#define EB_PAD      WP(14)    // in from its ends
#define EB_BADGE    WP(30)    // the trophy's gold badge, the trophy on it
#define EB_ICON     WP(18)
#define EB_WASH     0.24f     // its gold at its left, fading over this much of it
#define EB_WASH_W   0.9f
#define EB_TAG_W    WP(42)    // a clan's tag on its kit
#define EB_TAG_H    WP(22)
#define EB_GAP      WP(12)
#define EB_PILL_H   WP(22)    // the final's pill
#define EB_PILL_PAD WP(10)
#define EB_EVENT_W  0.45f     // the event's name: this much of it at most (a long one cut)

// A clan in the face-off, its name in white (the tag on its kit carries its
// colours; outside: on the left for team 1, the right for team 2), from x; its width.
static float EventBar_Clan(float x, float cy, const qwl_feed_clan_t *clans, int team)
{
	qwl_text_t nt = THead(WP(17), COL_WHITE);
	const char *name = UI_Upper(clans[team - 1].name);   // (the API's text: not QW)
	float nw = UI_TextWidth(nt, name), tx = team == 1 ? x : x + nw + EB_GAP;
	Draw_ClanTag(Rect(tx, cy - EB_TAG_H / 2, EB_TAG_W, EB_TAG_H), clans, team);
	UI_TextAt(team == 1 ? x + EB_TAG_W + EB_GAP : x, cy - UI_CapHeight(nt) / 2, nt, name);
	return EB_TAG_W + EB_GAP + nw;
}

// The face-off's width: each clan's tag and name, VS between them.
static float EventBar_FaceW(const qwl_feed_clan_t *clans, qwl_text_t vs)
{
	qwl_text_t nt = THead(WP(17), COL_WHITE);
	float w1 = UI_TextWidth(nt, UI_Upper(clans[0].name)), w2 = UI_TextWidth(nt, UI_Upper(clans[1].name));
	return 2 * (EB_TAG_W + EB_GAP) + w1 + w2 + 3 * EB_GAP + UI_TextWidth(vs, "VS");
}

// The stage after the event's name, from x: the final's in a filled gold pill, the rest in gold; its width.
static float EventBar_Stage(float x, float cy, const char *stage, qbool final)
{
	qwl_text_t st = TLabel(WP(10.5f), final ? COL_BLACK : COL_GOLD);
	float w;
	st.track = 0.28f;
	w = UI_TextWidth(st, stage);
	if (!final) {
		UI_TextAt(x, cy - UI_CapHeight(st) / 2, st, stage);
		return w;
	}
	UI_NineSliceTint(Rect(x, cy - EB_PILL_H / 2, w + 2 * EB_PILL_PAD, EB_PILL_H), WP(4), "rr-white", COL_GOLD, 1.0f);
	UI_TextAt(x + EB_PILL_PAD, cy - UI_CapHeight(st) / 2, st, stage);
	return w + 2 * EB_PILL_PAD;
}

void Draw_EventBar(qwl_rect_t bar, const char *event, const char *stage, qbool final, const qwl_feed_clan_t *clans)
{
	qwl_text_t et = THead(WP(19), COL_WHITE), vs = TLabel(WP(10), COL_FG_DIM);
	float cy = bar.y + bar.h / 2, x = bar.x + EB_PAD, fw;
	qwl_rect_t badge = Rect(x, cy - EB_BADGE / 2, EB_BADGE, EB_BADGE);
	et.track = 0.04f; vs.track = 0.3f;
	UI_ClipBegin(bar);   // (its top corner the row's round one, its foot square: the wash runs on under it, cut)
	UI_WashLeft(Rect(bar.x, bar.y, bar.w, bar.h + 2 * QWL_RADIUS_SOFT), QWL_RADIUS_SOFT, COL_GOLD, EB_WASH, bar.w * EB_WASH_W);
	UI_ClipEnd();
	UI_Fill(Rect(bar.x, bar.y + bar.h - 1, bar.w, 1), COL_RULE);
	UI_NineSliceTint(badge, WP(6), "rr-white", COL_GOLD, 1.0f);   // the trophy, dark on gold
	UI_PicTint(RCentered(badge, EB_ICON, EB_ICON), "icon-tournaments", COL_BLACK, 0.85f);
	x += EB_BADGE + EB_GAP;
	{
		const char *ev = UI_Upper(event && event[0] ? event : "TOURNAMENT");
		float ew = UI_TextWidth(et, ev);
		ew = min(ew, bar.w * EB_EVENT_W);
		UI_TextFit(x, cy - UI_CapHeight(et) / 2, et, ew, ev);
		x += ew + EB_GAP * 1.5f;
	}
	if (stage && stage[0]) x += EventBar_Stage(x, cy, stage, final) + 2 * EB_GAP;
	if (!clans) return;
	fw = EventBar_FaceW(clans, vs);   // the face-off at its right (none when it'd run into the stage: the row names them)
	if (bar.x + bar.w - EB_PAD - fw < x) return;
	x = bar.x + bar.w - EB_PAD - fw;
	x += EventBar_Clan(x, cy, clans, 1) + 1.5f * EB_GAP;
	x += UI_TextAt(x, cy - UI_CapHeight(vs) / 2, vs, "VS") + 1.5f * EB_GAP;
	EventBar_Clan(x, cy, clans, 2);
}

// ---------------------------------------------------------------------------
// the map shot: a map's screenshot with its scoreboard on it, the web's look

#define SHOT_ROW   WP(20)          // a line of the board
#define SHOT_LINES 16              // ...the most it has
#define SHOT_DARK  (90 / 255.0f)   // the darkening over the art: the board reads over any map

const char *MapShot(const char *map)
{
	const char *pic = va("mapshot/%s", map);
	return UI_PicExists(pic) ? pic : "mapshot/_none";
}

float Draw_ShadowText(float x, float y, qwl_text_t t, float room, const char *s)
{
	qwl_text_t sh = t;
	float w = UI_TextWidth(t, s);
	sh.color = QWL_RGB(HEX_BLACK, 200);
	UI_TextFit(x + 1, y + 1, sh, room, s);
	UI_TextFit(x, y, t, room, s);
	return min(w, room);
}

void Draw_FragBox(qwl_rect_t b, int frags, color_t top, color_t bottom)
{
	KitFill(b, WP(3), top, bottom);
	UI_TextBox(b, TS(F_DISPLAY, b.h * 0.7f, 0.02f, COL_WHITE), HA_CENTER, VA_MIDDLE, va("%d", frags));
}

static qwl_text_t ShotName(void)
{
	qwl_text_t t = TLabel(WP(10), QWL_RGB(HEX_WHITE, 230));
	t.track = 0.3f;
	return t;
}

void Draw_MapShot(qwl_rect_t c, const char *map, const char *name)
{
	UI_PicRounded(c, MapShot(map), SHOT_ASPECT, WP(8), 1.0f);
	UI_NineSliceTint(c, WP(8), "rr-white", COL_BLACK, SHOT_DARK);
	if (name) Draw_ShadowText(c.x + WP(14), c.y + WP(12), ShotName(), c.w - WP(44), name);
}

void ShotBoard_Init(qwl_shotboard_t *b, const qwl_shotline_t *lines, int n, int f1, int f2, int winner, qbool sides, int (*hit)(const char *username))
{
	memset(b, 0, sizeof(*b));
	b->lines = lines;
	b->n = n;
	b->frags[0] = f1;
	b->frags[1] = f2;
	b->winner = winner;
	b->sides = sides;
	b->hit = hit;
}

void ShotBoard_Sides(qwl_shotboard_t *b, const char *name1, const char *name2, const qwl_feed_clan_t *clans)
{
	int k;
	b->side_name[0] = name1;
	b->side_name[1] = name2;
	for (k = 0; k < 3; k++) {
		SideTones(clans, k, &b->swatch[k], &b->pants[k]);
		b->light[k] = SideLightOf(clans != NULL, clans ? clans[0].topcolor : -1, clans ? clans[1].topcolor : -1, k, 255);
	}
}

float ShotBoardH(const qwl_shotboard_t *b)
{
	return (b->sides ? 2 * SHOT_ROW + WP(14) : 0) + b->n * SHOT_ROW;
}

// The board: the sides' totals in their swatches (the bigger first) and a
// rule, a team game; then every player by frags (both sides alike, the
// winner marked by the dot by the shot's name); names open profiles. Under the shot's name, in the middle of what's
// left of it; from the left, or centred as wide as its longest line. A team
// or a winner past 2 (the parsers give 0..2) is no side's.
void Draw_ShotBoard(qwl_rect_t c, const qwl_shotboard_t *b, qbool centred)
{
	qwl_text_t nt = TBody(WP(11.5f), COL_WHITE), st = TLabel(WP(9), QWL_RGB(HEX_WHITE, 215));
	int order[SHOT_LINES], n = min(b->n, SHOT_LINES), win = bound(0, b->winner, 2), k, j;
	float room = c.w - WP(70), bw = c.w - WP(28), x, y, w;
	if (win) UI_Circle(c.x + c.w - WP(16), c.y + WP(12) + UI_CapHeight(ShotName()) / 2, WP(3.5f), b->light[win]);
	if (centred) {   // as wide as its longest line
		bw = 0;
		for (k = 0; k < n; k++) { w = UI_TextWidth(nt, QwPlain(b->lines[k].who)); bw = max(bw, WP(38) + min(w, room)); }
		for (k = 0; b->sides && k < 2; k++) {
			if (!b->side_name[k]) continue;
			w = QwTextWidth(st, b->side_name[k]);
			bw = max(bw, WP(42) + min(w, room));
		}
	}
	x = centred ? c.x + (c.w - bw) / 2 : c.x + WP(14);
	y = c.y + SHOT_TOP + max(0.0f, (c.h - SHOT_TOP - WP(12) - ShotBoardH(b)) / 2);
	if (b->sides) {
		int first = b->frags[1] > b->frags[0] ? 2 : 1;
		for (k = 0; k < 2; k++) {
			int t = k ? 3 - first : first;
			Draw_FragBox(Rect(x, y + WP(2), WP(34), WP(17)), b->frags[t - 1], b->swatch[t], b->pants[t]);
			if (b->side_name[t - 1]) {   // (QW text: its coloured characters gold, a dark copy under it on the art)
				qwl_text_t sh = st;
				sh.color = QWL_RGB(HEX_BLACK, 200);
				UI_TextFit(x + WP(42) + 1, y + WP(10) - UI_CapHeight(st) / 2 + 1, sh, room, QwPlain(b->side_name[t - 1]));
				Draw_QwText(x + WP(42), y + WP(10) - UI_CapHeight(st) / 2, st, room, b->side_name[t - 1]);
			}
			y += SHOT_ROW;
		}
		UI_Pic(Rect(x, y + WP(6), bw, 1), "line-fade", 0.7f);
		y += WP(14);
	}
	for (k = 0; k < n; k++) {   // by frags
		for (j = k; j > 0 && b->lines[order[j - 1]].frags < b->lines[k].frags; j--) order[j] = order[j - 1];
		order[j] = k;
	}
	for (k = 0; k < n; k++) {
		const qwl_shotline_t *p = &b->lines[order[k]];
		int hit = b->hit && p->username[0] ? b->hit(p->username) : -1, team = bound(0, p->team, 2);
		nt.color = hit >= 0 && UI_Hover() == hit ? COL_ACCENT_HOT : COL_WHITE;
		Draw_FragBox(Rect(x, y + WP(2), WP(30), WP(17)), p->frags, b->swatch[team], b->pants[team]);
		w = Draw_ShadowText(x + WP(38), y + WP(10) - UI_CapHeight(nt) / 2, nt, room, QwPlain(p->who));
		if (hit >= 0) UI_Region(hit, Rect(x + WP(34), y, w + WP(8), SHOT_ROW));
		y += SHOT_ROW;
	}
}

// The map's art for a clip: its top corners rounded (a card's top), or flat:
// square, rounded where it's drawn.
const char *ClipThumb(const char *map, qbool flat)
{
	const char *n = va("%s/%s", flat ? "clipflat" : "clipthumb", map[0] ? map : "_none");
	return map[0] && UI_PicExists(n) ? n : flat ? "clipflat/_none" : "clipthumb/_none";
}

// ---------------------------------------------------------------------------
// the reel: a long series' maps, SHOT_REEL_SHOWN at a time

#define REEL_EASE    14.0f     // the slide's speed (UI_Ease)
#define REEL_ARROW_H WP(34)    // an arrow's pill: this tall...
#define REEL_ARROW_W WP(62)    // ...this wide (the chevron and how many that way)
#define REEL_ARROW_IN WP(10)   // ...in from the window's end

// The first map's index that keeps the window [first, first + shown) inside n.
static int Reel_Clamp(int first, int n, int shown)
{
	return bound(0, first, max(0, n - shown));
}

int ShotReel_Shown(const qwl_reel_t *rl)
{
	return min(rl->n, SHOT_REEL_SHOWN);
}

int ShotReel_Step(qwl_reel_t *rl, int id, int n, int focus, float dt)
{
	int shown;
	rl->n = max(0, n);
	shown = ShotReel_Shown(rl);
	if (rl->id != id) {   // another series: its window round its focus, at once
		rl->id = id;
		rl->first = Reel_Clamp(focus >= 0 ? focus - shown / 2 : 0, rl->n, shown);
		rl->pos = (float)rl->first;
	}
	rl->first = Reel_Clamp(rl->first, rl->n, shown);
	rl->pos = UI_Ease(rl->pos, (float)rl->first, dt, REEL_EASE);
	return shown;
}

float ShotReel_At(const qwl_reel_t *rl, int k)
{
	return (float)k - rl->pos;
}

qbool ShotReel_Seen(const qwl_reel_t *rl, int k)
{
	float at = ShotReel_At(rl, k);
	return at > -1.0f && at < (float)ShotReel_Shown(rl);
}

void ShotReel_Move(qwl_reel_t *rl, int dir)
{
	rl->first = Reel_Clamp(rl->first + (dir < 0 ? -1 : 1), rl->n, ShotReel_Shown(rl));
	Sound_Play(QWL_SND_TICK);
}

void ShotReel_Show(qwl_reel_t *rl, int k)
{
	int shown = ShotReel_Shown(rl);
	if (k < 0 || k >= rl->n) return;
	if (k < rl->first) rl->first = k;
	else if (k >= rl->first + shown) rl->first = Reel_Clamp(k - shown + 1, rl->n, shown);
}

// One arrow: an opaque pill (it sits on the shots) with its chevron and how
// many maps lie that way, lit under the pointer.
static void Reel_Arrow(qwl_rect_t b, int id, int dir, int more)
{
	float k = UI_HoverK(id), ic = b.h * 0.5f;
	qwl_text_t t = THead(b.h * 0.42f, k > 0.5f ? COL_WHITE : COL_FG);
	color_t ink = k > 0.5f ? COL_ACCENT_HOT : COL_FG;
	const char *s = va("%d", more);
	float tw = UI_TextWidth(t, s), x = b.x + (b.w - tw - ic - WP(4)) / 2, ty = b.y + (b.h - UI_CapHeight(t)) / 2;
	UI_Box(b, k > 0.5f ? COL_SURFACE_3 : COL_BG);
	if (dir < 0) {   // the chevron outside, the count inside
		UI_PicTint(Rect(x, b.y + (b.h - ic) / 2, ic, ic), "icon-chevron-left", ink, 1.0f);
		UI_TextAt(x + ic + WP(4), ty, t, s);
	}
	else {
		UI_TextAt(x, ty, t, s);
		UI_PicTint(Rect(x + tw + WP(4), b.y + (b.h - ic) / 2, ic, ic), "icon-chevron", ink, 1.0f);
	}
	UI_Region(id, b);
}

void Draw_ShotReelArrows(qwl_rect_t r, const qwl_reel_t *rl, int prev_id, int next_id)
{
	int shown = ShotReel_Shown(rl), after = rl->n - rl->first - shown;
	float cy = r.y + r.h / 2 - REEL_ARROW_H / 2;
	if (rl->first > 0) Reel_Arrow(Rect(r.x + REEL_ARROW_IN, cy, REEL_ARROW_W, REEL_ARROW_H), prev_id, -1, rl->first);
	if (after > 0) Reel_Arrow(Rect(r.x + r.w - REEL_ARROW_IN - REEL_ARROW_W, cy, REEL_ARROW_W, REEL_ARROW_H), next_id, 1, after);
}

/*
QWLeague screen — a match's sides and its maps as the web draws them: QW's
shirt / pants palette, a side's light and swatch (a clan's kit, else red /
blue), a series' score, and the map shot — a map's screenshot with its
scoreboard on it (RECENT GAMES, ACTIVE GAMES, the MATCH REPORT). Siblings:
qwl_menu_common.c and the rest qwl_menu.h lists.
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

void Draw_FragBox(qwl_rect_t b, int frags, color_t swatch)
{
	UI_NineSliceTint(b, WP(3), "rr-white", swatch, 1.0f);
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

void ShotBoard_Sides(qwl_shotboard_t *b, const char *name1, const char *name2, qbool clans, int top1, int top2)
{
	int k;
	b->side_name[0] = name1;
	b->side_name[1] = name2;
	for (k = 0; k < 3; k++) {
		b->swatch[k] = SideSwatchOf(clans, top1, top2, k, 255);
		b->light[k] = SideLightOf(clans, top1, top2, k, 255);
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
		if (b->sides) for (k = 0; k < 2; k++) if (b->side_name[k]) { w = UI_TextWidth(st, QwPlain(b->side_name[k])); bw = max(bw, WP(42) + min(w, room)); }
	}
	x = centred ? c.x + (c.w - bw) / 2 : c.x + WP(14);
	y = c.y + SHOT_TOP + max(0.0f, (c.h - SHOT_TOP - WP(12) - ShotBoardH(b)) / 2);
	if (b->sides) {
		int first = b->frags[1] > b->frags[0] ? 2 : 1;
		for (k = 0; k < 2; k++) {
			int t = k ? 3 - first : first;
			Draw_FragBox(Rect(x, y + WP(2), WP(34), WP(17)), b->frags[t - 1], b->swatch[t]);
			if (b->side_name[t - 1]) Draw_ShadowText(x + WP(42), y + WP(10) - UI_CapHeight(st) / 2, st, room, QwPlain(b->side_name[t - 1]));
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
		Draw_FragBox(Rect(x, y + WP(2), WP(30), WP(17)), p->frags, b->swatch[team]);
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

/*
QWLeague match — 5a. a map's scoreboard, as it's won (after Overwatch's, its
stats Quake's), over the map just played: the map and how it went for you on
top; a header bar naming the columns; your side's rows (blue, you lit), VS
between the sides with each one's frags, then theirs (red). A row: the
side's colour on a tag with the player's place, their portrait, their name,
then their frags, deaths, damage and enemy-weapon damage, the armours they
took (red, yellow, green) and megas, the powerups (quad, pent, ring).

It arrives as Overwatch's does: the header dropping in, your side's rows in
from the left one after another, theirs from the right, VS opening between
them, the numbers counting up.
*/

#include "qwl_match_internal.h"

#define SB_HEX_HEAD     0xdfe3ea   // the header bar, light...
#define SB_HEX_HEAD_INK 0x2a2d36   // ...its column names dark
#define SB_HEX_RA       MATCH_HEX_THEM   // the armours' and powerups' colours (Quake's: red armour and pent, yellow armour and ring the same)
#define SB_HEX_YA       0xffd24a
#define SB_HEX_GA       0x5ed36b
#define SB_HEX_MH       0x7cc8ff
#define SB_HEX_QUAD     MATCH_HEX_US
#define SB_HEX_PENT     SB_HEX_RA
#define SB_HEX_RING     SB_HEX_YA
#define SB_SIDE_TONE    0.62f      // a row: its side's colour toned this far toward the ground (yours this far: SB_ME_TONE)...
#define SB_ME_TONE      0.25f
#define SB_BAND_TONE    0.12f      // ...the pickups' band a shade darker again
#define SB_W            1180       // the board: this wide at most...
#define SB_W_SHARE      0.7f       // ...this much of the screen
#define SB_HEAD_H       44         // its header bar
#define SB_ROW_H        66         // a row (a side of one: SB_ROW_H1)...
#define SB_ROW_H1       92
#define SB_ROW_GAP      3
#define SB_ROW_MIN      34         // ...no less, however many (sized to the room, its title kept clear above)...
#define SB_TITLE_ROOM   112        // ...the title's room over it
#define SB_VS_H         84         // VS between the sides
#define SB_TAG_W        44         // the tag
#define SB_IN_T         0.32f      // each thing arriving takes this...
#define SB_HEAD_AT      0.15f      // ...the header from here...
#define SB_ROWS_AT      0.3f       // ...your rows from here, one after another...
#define SB_THEM_AT      0.55f      // ...theirs from here...
#define SB_STAGGER      0.045f
#define SB_SLIDE        70         // ...each from this far out
#define SB_VS_AT        0.45f      // VS opening from here
#define SB_COUNT_T      0.6f       // the numbers counting up over this
#define SB_FRAGS_PX     52         // each side's frags either side of VS: this big, this far off its middle
#define SB_FRAGS_DX     80

static const struct { const char *head; unsigned hex; float w; int group; } sb_cols[RC_COUNT] = {
	{ "F", 0, 64, 0 }, { "D", 0, 56, 0 }, { "DMG", 0, 96, 0 }, { "EWEP", 0, 88, 0 },
	{ "RA", SB_HEX_RA, 52, 1 }, { "YA", SB_HEX_YA, 52, 1 }, { "GA", SB_HEX_GA, 52, 1 }, { "MH", SB_HEX_MH, 52, 1 },
	{ "Q", SB_HEX_QUAD, 44, 2 }, { "P", SB_HEX_PENT, 44, 2 }, { "R", SB_HEX_RING, 44, 2 },
};

// The stat columns' x (their middles) across the board, right to left from
// its end cell: filled into cx[], returns where the name's room ends.
static float Sb_Columns(qwl_rect_t board, float *cx)
{
	float x = board.x + board.w - 16;
	int c;
	for (c = RC_COUNT - 1; c >= 0; c--) {
		cx[c] = x - sb_cols[c].w / 2;
		x -= sb_cols[c].w + (c > 0 && sb_cols[c - 1].group != sb_cols[c].group ? 14 : 0);
	}
	return x;
}

// A player's row: the tag (their side's colour, their place), the portrait,
// the name, the stats (the pickups on a band of their own).
static void Draw_SbRow(qwl_rect_t r, const qwl_result_player_t *p, int place, const float *cx, float name_end, float count)
{
	unsigned side = p->team == 1 ? MATCH_HEX_US : MATCH_HEX_THEM;
	color_t plate = HexMix(side, QWL_HEX_BG, p->me ? SB_ME_TONE : SB_SIDE_TONE);
	color_t band = HexMix(side, QWL_HEX_BG, (p->me ? SB_ME_TONE : SB_SIDE_TONE) + SB_BAND_TONE);
	qwl_rect_t tag = Rect(r.x, r.y, SB_TAG_W, r.h), face = Rect(tag.x + tag.w, r.y, r.h, r.h);
	qwl_text_t nt = THead(r.h * 0.36f, COL_WHITE), vt = THead(r.h * 0.3f, COL_WHITE), pt = THead(r.h * 0.3f, COL_WHITE);
	float x0 = 1e9f, x1 = -1e9f;
	int c;
	UI_Fill(r, plate);
	for (c = 0; c < RC_COUNT; c++) if (sb_cols[c].group == 1) { x0 = min(x0, cx[c] - sb_cols[c].w / 2); x1 = max(x1, cx[c] + sb_cols[c].w / 2); }
	UI_Fill(Rect(x0 - 7, r.y, x1 - x0 + 14, r.h), band);   // the pickups' band
	UI_Fill(tag, QWL_RGB(side, 255));
	UI_TextBox(tag, pt, HA_CENTER, VA_MIDDLE, va("%d", place));
	UI_Fill(face, HexMix(side, QWL_HEX_BG, 0.8f));
	UI_AvatarSquare(RInset(face, r.h * 0.08f), p->avatar, 1.0f);
	UI_TextBox(Rect(face.x + face.w + 20, r.y, name_end - face.x - face.w - 30, r.h), nt, HA_LEFT, VA_MIDDLE, UI_Upper(QwPlain(p->name)));
	for (c = 0; c < RC_COUNT; c++) {
		int v = (int)(p->stat[c] * count + 0.5f);
		if (p->stat[c] < 0) {   // not known (the game's board: the client isn't sent it)
			vt.color = COL_FG_DIM;
			UI_TextBox(Rect(cx[c] - sb_cols[c].w / 2, r.y, sb_cols[c].w, r.h), vt, HA_CENTER, VA_MIDDLE, "-");
			continue;
		}
		vt.color = c >= RC_RA && v > 0 ? QWL_RGB(sb_cols[c].hex, 255) : v > 0 || c < RC_RA ? COL_WHITE : COL_FG_DIM;
		UI_TextBox(Rect(cx[c] - sb_cols[c].w / 2, r.y, sb_cols[c].w, r.h), vt, HA_CENTER, VA_MIDDLE, c == RC_DMG || c == RC_EWEP ? FmtThousands(v) : va("%d", v));
	}
	if (p->me) UI_NineSliceTint(r, 8, "rim-white-6", COL_WHITE, 0.9f);   // you, edged
}

// Either side of VS: each side's frags this map, counting up.
static void Draw_SbFrags(const qwl_result_t *res, float cx, float cy, float t)
{
	int a = Result_Frags(res, 1), b = Result_Frags(res, 2), side;
	qwl_text_t ft = THead(SB_FRAGS_PX, COL_WHITE);
	float count = ArriveIn(t, SB_VS_AT, SB_COUNT_T);
	for (side = 1; side <= 2; side++) {
		ft.color = QWL_RGB(side == 1 ? MATCH_HEX_US : MATCH_HEX_THEM, 255);
		UI_TextBox(Rect(side == 1 ? cx - SB_FRAGS_DX - 160 : cx + SB_FRAGS_DX, cy - 40, 160, 80), ft, side == 1 ? HA_RIGHT : HA_LEFT, VA_MIDDLE,
		           va("%d", (int)((side == 1 ? a : b) * count + 0.5f)));
	}
}

void Scoreboard_Draw(const qwl_result_t *res, float t)
{
	float rh, bw, y, cx[RC_COUNT], name_end;
	qwl_rect_t board;
	int i, them_n = res->n - res->n_us;
	rh = max(res->n_us, them_n) <= 1 ? SB_ROW_H1 : SB_ROW_H;
	rh = max((float)SB_ROW_MIN, min(rh, (CH - 2 * SB_TITLE_ROOM - SB_HEAD_H - SB_VS_H) / max(1, res->n) - SB_ROW_GAP));   // a full house: the rows shrink to fit
	bw = min((float)SB_W, CW * SB_W_SHARE);
	board = Rect((CW - bw) / 2, 0, bw, SB_HEAD_H + res->n * (rh + SB_ROW_GAP) + SB_VS_H);
	board.y = max((float)SB_TITLE_ROOM, (CH - board.h) / 2 + 30);
	name_end = Sb_Columns(board, cx);

	{   // above it: the map, and how it went for you
		float e = ArriveIn(t, 0.05f, SB_IN_T), o = PushAlpha(e);
		int win = Result_MapWinner(res);
		qwl_text_t k = TLabel(13, COL_FG_2), w = THead(44, win == 1 ? COL_WIN : win == 2 ? COL_LOSS : COL_FG);
		k.track = 0.35f;
		UI_TextBox(Rect(board.x, board.y - 104 - 16 * (1 - e), board.w, 20), k, HA_LEFT, VA_MIDDLE, va("MAP %d OF %d  -  %s", res->map_no, res->maps, UI_Upper(res->map)));
		UI_TextBox(Rect(board.x, board.y - 82 - 16 * (1 - e), board.w, 56), w, HA_LEFT, VA_MIDDLE, win == 1 ? "VICTORY" : win == 2 ? "DEFEAT" : "DRAW");
		PopAlpha(o);
	}
	{   // the header bar: the columns' names
		float e = ArriveIn(t, SB_HEAD_AT, SB_IN_T), o = PushAlpha(e);
		qwl_rect_t h = Rect(board.x, board.y - 18 * (1 - e), board.w, SB_HEAD_H);
		qwl_text_t ht = THead(17, QWL_RGB(SB_HEX_HEAD_INK, 255));
		int c;
		UI_Fill(h, QWL_RGB(SB_HEX_HEAD, 255));
		for (c = 0; c < RC_COUNT; c++) {
			ht.color = sb_cols[c].hex ? HexMix(sb_cols[c].hex, SB_HEX_HEAD_INK, 0.25f) : QWL_RGB(SB_HEX_HEAD_INK, 255);
			UI_TextBox(Rect(cx[c] - sb_cols[c].w / 2, h.y, sb_cols[c].w, h.h), ht, HA_CENTER, VA_MIDDLE, sb_cols[c].head);
		}
		PopAlpha(o);
	}
	y = board.y + SB_HEAD_H + SB_ROW_GAP;
	for (i = 0; i < res->n; i++) {   // the rows: yours in from the left, then theirs from the right, one after another
		qbool theirs = i >= res->n_us;
		float at = theirs ? SB_THEM_AT + (i - res->n_us) * SB_STAGGER : SB_ROWS_AT + i * SB_STAGGER, e = ArriveIn(t, at, SB_IN_T), o;
		float count = ArriveIn(t, at, SB_COUNT_T);
		if (i == res->n_us) {   // between the sides: VS, its lines opening out, each side's frags either side
			float ve = ArriveIn(t, SB_VS_AT, 0.4f), vy = y + SB_VS_H / 2, lw = (board.w / 2 - 150) * ve;
			float vo = PushAlpha(ve), mw = 120, mh = mw * MATCH_VS_ASPECT;
			UI_Fill(Rect(board.x + board.w / 2 - 150 - lw, vy - 1, lw, 2), COL_RULE);
			UI_Fill(Rect(board.x + board.w / 2 + 150, vy - 1, lw, 2), COL_RULE);
			UI_Pic(Rect(board.x + board.w / 2 - mw / 2, vy - mh / 2, mw, mh), "vs-mark", 1.0f);
			Draw_SbFrags(res, board.x + board.w / 2, vy, t);
			PopAlpha(vo);
			y += SB_VS_H;
		}
		if (e > 0) {
			o = PushAlpha(e);
			Draw_SbRow(Rect(board.x + (theirs ? 1 : -1) * SB_SLIDE * (1 - e), y, board.w, rh), &res->p[i], theirs ? i - res->n_us + 1 : i + 1, cx, name_end, count);
			PopAlpha(o);
		}
		y += rh + SB_ROW_GAP;
	}
}

/*
QWLeague match — 5a. a map's scoreboard, as it's won (after Overwatch's, its
stats Quake's), over the map just played: the map and how it went for you on
top; a header bar naming the columns; each side under a strip in its
colour (its name, its frags all told), yours first, then theirs. A row, the
UI's dark card as the way into the game's are: a tag with the player's
place, their portrait framed in their side's kit, their name, then their
frags, deaths, damage and enemy-weapon damage, the armours they took (red,
yellow, green) and megas, the powerups (quad, pent, ring).

It arrives as Overwatch's does: the header dropping in, your side's rows in
from the left one after another, theirs from the right, the numbers counting
up. Held still (Scoreboard_DrawStill: TAB over the game's end), it's all
there at once.
*/

#include "qwl_match_internal.h"

#define SB_BAND_DARK    0.3f       // a row: its tag and the pickups' band its card darkened this much, its portrait's frame this far in
#define SB_FACE_IN      0.1f
#define SB_W            1180       // the board: this wide at most...
#define SB_W_SHARE      0.7f       // ...this much of the screen
#define SB_HEAD_H       36         // its header bar
#define SB_ROW_H        54         // a row (a side of one: SB_ROW_H1)...
#define SB_ROW_H1       72
#define SB_ROW_GAP      3
#define SB_ROW_MIN      30         // ...no less, however many (sized to the room, its title kept clear above)...
#define SB_TITLE_ROOM   112        // ...the title's room over it
#define SB_SIDE_H       36         // a side's strip, its colour darkened this much; the sides this far apart
#define SB_SIDE_DARK    0.3f
#define SB_SIDE_GAP     14
#define SB_TAG_W        44         // the tag
#define SB_IN_T         0.32f      // each thing arriving takes this...
#define SB_HEAD_AT      0.15f      // ...the header from here...
#define SB_ROWS_AT      0.3f       // ...your rows from here, one after another...
#define SB_THEM_AT      0.55f      // ...theirs from here...
#define SB_STAGGER      0.045f
#define SB_SLIDE        70         // ...each from this far out
#define SB_COUNT_T      0.6f       // the numbers counting up over this
#define SB_STILL_T      5.0f       // (past every arrival and count: held still)
#define SB_KICKER_UP    104        // over it: the map this far above it, how it went this far
#define SB_WORD_UP      82
#define SB_WORD_PX      44         // ...this big (a long one smaller: the board's width)

static const struct { const char *head; unsigned hex; float w; int group; } sb_cols[RC_COUNT] = {
	{ "F", 0, 64, 0 }, { "D", 0, 56, 0 }, { "DMG", 0, 96, 0 }, { "EWEP", 0, 88, 0 },
	{ "RA", QWL_HEX_ITEM_RED, 52, 1 }, { "YA", QWL_HEX_ITEM_YELLOW, 52, 1 }, { "GA", QWL_HEX_ITEM_GREEN, 52, 1 }, { "MH", QWL_HEX_ITEM_MEGA, 52, 1 },
	{ "Q", QWL_HEX_ITEM_QUAD, 44, 2 }, { "P", QWL_HEX_ITEM_RED, 44, 2 }, { "R", QWL_HEX_ITEM_YELLOW, 44, 2 },   // (Quake's: pent red as red armour, ring yellow as yellow)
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

// A player's row: the tag (their place), the portrait in their side's kit,
// the name, the stats (the pickups on a band of their own).
static void Draw_SbRow(qwl_rect_t r, const qwl_result_player_t *p, int place, const float *cx, float name_end, float count)
{
	qwl_match_side_t sd = Match_Side(p->team != 1);
	color_t band = ColorMix(COL_ROW, COL_BLACK, SB_BAND_DARK);
	qwl_rect_t tag = Rect(r.x, r.y, SB_TAG_W, r.h), face = Rect(tag.x + tag.w, r.y, r.h, r.h);
	qwl_rect_t slot = RInset(face, r.h * SB_FACE_IN), pic = RInset(slot, slot.w * (MATCH_FACE_LINE + MATCH_FACE_GAP));
	qwl_text_t nt = TName(r.h * 0.36f, COL_WHITE), vt = THead(r.h * 0.3f, COL_WHITE), pt = THead(r.h * 0.3f, COL_WHITE);
	float x0 = 1e9f, x1 = -1e9f;
	int c;
	UI_Box(r, COL_ROW);   // the UI's card, edged
	for (c = 0; c < RC_COUNT; c++) if (sb_cols[c].group == 1) { x0 = min(x0, cx[c] - sb_cols[c].w / 2); x1 = max(x1, cx[c] + sb_cols[c].w / 2); }
	UI_Fill(Rect(x0 - 7, r.y + 1, x1 - x0 + 14, r.h - 2), band);   // the pickups' band (inside the card's edge)
	UI_Fill(Rect(tag.x + 1, tag.y + 1, tag.w - 1, tag.h - 2), band);
	UI_TextBox(tag, pt, HA_CENTER, VA_MIDDLE, va("%d", place));
	UI_AvatarSquare(pic, p->avatar, 1.0f);
	MatchFx_KitFrame(slot, MatchFx_KitRadius(slot), &sd);   // its frame, a gap off it, the corners parallel (the lobby's, VS's)
	UI_TextBox(Rect(face.x + face.w + 20, r.y, name_end - face.x - face.w - 30, r.h), nt, HA_LEFT, VA_MIDDLE, QwPlain(p->name));
	for (c = 0; c < RC_COUNT; c++) {
		int v = Q_rint(p->stat[c] * count);
		if (p->stat[c] < 0 && c != RC_FRAGS) {   // not known (the game's board: the client isn't sent it); frags always are, below 0 too
			vt.color = COL_FG_DIM;
			UI_TextBox(Rect(cx[c] - sb_cols[c].w / 2, r.y, sb_cols[c].w, r.h), vt, HA_CENTER, VA_MIDDLE, "-");
			continue;
		}
		vt.color = c >= RC_RA && v > 0 ? QWL_RGB(sb_cols[c].hex, 255) : v > 0 || c < RC_RA ? COL_WHITE : COL_FG_DIM;
		UI_TextBox(Rect(cx[c] - sb_cols[c].w / 2, r.y, sb_cols[c].w, r.h), vt, HA_CENTER, VA_MIDDLE, c == RC_DMG || c == RC_EWEP ? FmtThousands(v) : va("%d", v));
	}
}

// A side's strip over its rows, in its colour: its name, its frags all told
// (team 1 yours, 2 theirs), counted `count` of the way up.
static void Draw_SbSide(qwl_rect_t r, const qwl_result_t *res, int team, const float *cx, float count)
{
	qwl_text_t nt = TName(r.h * 0.5f, COL_WHITE), ft = THead(r.h * 0.5f, COL_WHITE);
	qwl_match_side_t sd = Match_Side(team == 2), ink = sd;
	nt.track = 0.08f;
	UI_Card(r, sd.top_black ? COL_BLACK : ColorMix(sd.top, COL_BLACK, SB_SIDE_DARK));
	// (the strip is the shirt's colour already, a black shirt's black: the name white on it, the pants' under it)
	if (sd.top != sd.pants || sd.top_black) {
		ink.top = COL_WHITE;
		ink.top_black = false;
	}
	MatchFx_KitText(Rect(r.x + SB_TAG_W, r.y, cx[RC_FRAGS] - r.x - SB_TAG_W, r.h), nt, HA_LEFT, &ink,
	                QwPlain(res->side[team - 1]));
	UI_TextBox(Rect(cx[RC_FRAGS] - sb_cols[RC_FRAGS].w / 2, r.y, sb_cols[RC_FRAGS].w, r.h), ft, HA_CENTER, VA_MIDDLE,
	           va("%d", Q_rint(Result_Frags(res, team) * count)));
}

void Scoreboard_Draw(const qwl_result_t *res, float t)
{
	float rh, bw, y, cx[RC_COUNT], name_end;
	qwl_rect_t board;
	int i, k, them_n = res->n - res->n_us, sides = (res->n_us > 0) + (them_n > 0);
	rh = max(res->n_us, them_n) <= 1 ? SB_ROW_H1 : SB_ROW_H;
	rh = max((float)SB_ROW_MIN, min(rh, (CH - 2 * SB_TITLE_ROOM - SB_HEAD_H - sides * (SB_SIDE_H + SB_ROW_GAP) - SB_SIDE_GAP)
	         / max(1, res->n) - SB_ROW_GAP));   // a full house: the rows shrink to fit
	bw = min((float)SB_W, CW * SB_W_SHARE);
	board = Rect((CW - bw) / 2, 0, bw, SB_HEAD_H + res->n * (rh + SB_ROW_GAP) + sides * (SB_SIDE_H + SB_ROW_GAP) + SB_SIDE_GAP);
	board.y = max((float)SB_TITLE_ROOM, (CH - board.h) / 2 + 30);
	name_end = Sb_Columns(board, cx);

	{   // above it: the map, and how it went for you (watched: who took it, in their colour)
		float e = ArriveIn(t, 0.05f, SB_IN_T), o = PushAlpha(e), ww;
		int win = Result_MapWinner(res);
		qwl_text_t kt = TLabel(13, COL_FG_2), w = THead(SB_WORD_PX, win == 1 ? COL_WIN : win == 2 ? COL_LOSS : COL_FG);
		const char *word = win == 1 ? "VICTORY" : win == 2 ? "DEFEAT" : "DRAW";
		if (res->watch && win) {
			w.color = Match_SideColor(win == 2);
			word = va("%s TAKES THE MAP", QwPlain(res->side[win - 1]));
			w.upper = false;   // (a side's name in it as written)
		}
		ww = UI_TextWidth(w, word);
		if (ww > board.w) w.px *= board.w / ww;   // (a long name: smaller, within the board)
		kt.track = 0.35f;
		UI_TextBox(Rect(board.x, board.y - SB_KICKER_UP - 16 * (1 - e), board.w, 20), kt, HA_LEFT, VA_MIDDLE,
		           va("MAP %d OF %d  -  %s", res->map_no, res->maps, UI_Upper(res->map)));
		UI_TextBox(Rect(board.x, board.y - SB_WORD_UP - 16 * (1 - e), board.w, 56), w, HA_LEFT, VA_MIDDLE, word);
		PopAlpha(o);
	}
	{   // the header bar: the columns' names
		float e = ArriveIn(t, SB_HEAD_AT, SB_IN_T), o = PushAlpha(e);
		qwl_rect_t h = Rect(board.x, board.y - 18 * (1 - e), board.w, SB_HEAD_H);
		qwl_text_t ht = THead(15, QWL_RGB(QWL_HEX_SB_INK, 255));
		int c;
		UI_Fill(h, COL_SB_HEAD);
		for (c = 0; c < RC_COUNT; c++) {
			ht.color = sb_cols[c].hex ? HexMix(sb_cols[c].hex, QWL_HEX_SB_INK, 0.25f) : QWL_RGB(QWL_HEX_SB_INK, 255);
			UI_TextBox(Rect(cx[c] - sb_cols[c].w / 2, h.y, sb_cols[c].w, h.h), ht, HA_CENTER, VA_MIDDLE, sb_cols[c].head);
		}
		PopAlpha(o);
	}
	y = board.y + SB_HEAD_H + SB_ROW_GAP;
	for (k = 0; k < 2; k++) {   // each side: its strip, then its rows, yours in from the left, theirs from the right, one after another
		int from = k == 0 ? 0 : res->n_us, to = k == 0 ? res->n_us : res->n;
		float at0 = k == 0 ? SB_ROWS_AT : SB_THEM_AT, e = ArriveIn(t, at0, SB_IN_T), o;
		if (from >= to) continue;
		o = PushAlpha(e);
		Draw_SbSide(Rect(board.x + (k ? 1 : -1) * SB_SLIDE * (1 - e), y, board.w, SB_SIDE_H), res, k + 1, cx, ArriveIn(t, at0, SB_COUNT_T));
		PopAlpha(o);
		y += SB_SIDE_H + SB_ROW_GAP;
		for (i = from; i < to; i++) {
			float at = at0 + (i - from + 1) * SB_STAGGER, ei = ArriveIn(t, at, SB_IN_T);
			if (ei > 0) {
				o = PushAlpha(ei);
				Draw_SbRow(Rect(board.x + (k ? 1 : -1) * SB_SLIDE * (1 - ei), y, board.w, rh), &res->p[i], i - from + 1, cx, name_end,
				           ArriveIn(t, at, SB_COUNT_T));
				PopAlpha(o);
			}
			y += rh + SB_ROW_GAP;
		}
		y += SB_SIDE_GAP;
	}
}

void Scoreboard_DrawStill(const qwl_result_t *res)
{
	Scoreboard_Draw(res, SB_STILL_T);
}

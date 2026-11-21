/*
QWLeague screen — PLAY's custom lobby (qwl_page_play_custom.c): its series
card, the web's. Its maps in order as numbered shots, gliding to their places
as the order changes (the captain's: a pill on each to move it, its cross to
take it out; an aim map's weapon bans under it), the next place to fill, and
under them the pool, every map the mode takes, pressed to add. The list as
it's changed here is shown at once and sent; the server's word replaces it
once every change is answered. Siblings: qwl_page_play.h.
*/

#include "qwl_page_play.h"

#define CS_CARD_MIN WP(168)   // a map on the track at least this wide...
#define CS_TILE_MIN WP(136)   // ...a map in the pool
#define CS_GAP      WP(12)    // between the track's cards...
#define CS_TILE_GAP WP(8)     // ...the pool's tiles
#define CS_WPN_H    WP(52)    // an aim map's weapons, under its shot
#define CS_HEAD_H   WP(36)    // a heading's row (SERIES, MAP POOL)
#define CS_POOL_AT  WP(32)    // the pool this far under the track
#define CS_PILL_H   WP(26)    // the order pill...
#define CS_PILL_W   WP(30)    // ...each half
#define CS_GLIDE    16.0f     // a card's glide to its place (UI_Ease's rate)

// The maps as shown: the edit's or the server's, in order, with their bans.
typedef struct {
	int n;
	const char (*maps)[32];
	const int *bans;
} cs_maps_t;

TRANSIENT static qwl_cl_pool_t cs_pool;   // (a tile's region: CU_POOL0 + its index in it)

// The map list as it's being changed here.
TRANSIENT static struct {
	qbool live;
	int   lobby, gen;          // the lobby, and its snapshot's gen once every change was answered (-1: some aren't)
	int   map_n;
	char  maps[QWL_CL_MAPS][32];
	int   bans[QWL_CL_MAPS];
} cs_edit;

// ---------------------------------------------------------------------------
// the map list: changed here at once, sent

// The maps as shown (into *m): the edit while one's on its way, else the
// server's. Every change answered, the snapshot then held is from before the
// last one's word (its refetch was asked as it was answered): the edit stays
// till one after it comes in.
static void Cs_Maps(const qwl_custom_t *L, cs_maps_t *m)
{
	qwl_cl_outcome_t o = QWL_API_CustomOutcome();
	if (cs_edit.live && o.act.busy > 0) cs_edit.gen = -1;
	else if (cs_edit.live && cs_edit.gen < 0) cs_edit.gen = L->gen;
	if (cs_edit.live && (cs_edit.lobby != L->id || (o.act.busy == 0 && cs_edit.gen >= 0 && L->gen != cs_edit.gen))) cs_edit.live = false;
	m->n = cs_edit.live ? cs_edit.map_n : L->map_n;
	m->maps = (const char (*)[32])(cs_edit.live ? cs_edit.maps : L->maps);
	m->bans = cs_edit.live ? cs_edit.bans : L->bans;
}

int PlCu_MapCount(const qwl_custom_t *L)
{
	cs_maps_t m;
	Cs_Maps(L, &m);
	return m.n;
}

void PlCu_SeriesForget(void)
{
	cs_edit.live = false;
}

// The edit begun from what's shown (when none is on).
static void Cs_EditBegin(const qwl_custom_t *L)
{
	if (cs_edit.live) return;
	cs_edit.live = true;
	cs_edit.lobby = L->id;
	cs_edit.map_n = L->map_n;
	memcpy(cs_edit.maps, L->maps, sizeof(cs_edit.maps));
	memcpy(cs_edit.bans, L->bans, sizeof(cs_edit.bans));
}

// The edit sent: its maps (`what`: QWL_CLP_MAPS), or its bans (QWL_CLP_BANS).
static void Cs_EditSend(const qwl_custom_t *L, unsigned what)
{
	qwl_cl_patch_t p;
	memset(&p, 0, sizeof(p));
	p.set = what;
	p.map_n = cs_edit.map_n;
	memcpy(p.maps, cs_edit.maps, sizeof(p.maps));
	memcpy(p.bans, cs_edit.bans, sizeof(p.bans));
	cs_edit.gen = -1;
	QWL_API_CustomPatch(L->id, &p);
}

static void Cs_MapAdd(const qwl_custom_t *L, const char *map)
{
	Cs_EditBegin(L);
	// qwl-check: allow table ; the pool's full: the add does nothing (its list shows it full)
	if (cs_edit.map_n >= QWL_CL_MAPS) return;
	strlcpy(cs_edit.maps[cs_edit.map_n], map, sizeof(cs_edit.maps[0]));
	cs_edit.bans[cs_edit.map_n++] = 0;   // (aim: the server lays its defaults on a map added)
	Cs_EditSend(L, QWL_CLP_MAPS);
}

// The edit's maps, as many as its table holds (it never holds more).
static int Cs_EditN(void)
{
	return bound(0, cs_edit.map_n, QWL_CL_MAPS);
}

static void Cs_MapRemove(const qwl_custom_t *L, int i)
{
	int n, tail;
	Cs_EditBegin(L);
	n = Cs_EditN();
	if (i < 0 || i >= n) return;
	tail = n - i - 1;   // (the maps after it, moved up one)
	if (tail > 0) {
		memmove(cs_edit.maps[i], cs_edit.maps[i + 1], tail * sizeof(cs_edit.maps[0]));
		memmove(&cs_edit.bans[i], &cs_edit.bans[i + 1], tail * sizeof(cs_edit.bans[0]));
	}
	cs_edit.map_n = n - 1;
	Cs_EditSend(L, QWL_CLP_MAPS);
}

// Map i swapped with its neighbour `by` away (-1 earlier, 1 later).
static void Cs_MapMove(const qwl_custom_t *L, int i, int by)
{
	char m[32];
	int b, j = i + by, n;
	Cs_EditBegin(L);
	n = Cs_EditN();
	if (i < 0 || j < 0 || i >= n || j >= n) return;
	strlcpy(m, cs_edit.maps[i], sizeof(m));
	strlcpy(cs_edit.maps[i], cs_edit.maps[j], sizeof(m));
	strlcpy(cs_edit.maps[j], m, sizeof(m));
	b = cs_edit.bans[i];
	cs_edit.bans[i] = cs_edit.bans[j];
	cs_edit.bans[j] = b;
	Cs_EditSend(L, QWL_CLP_MAPS);
}

// An aim map's ban flipped (a map listed twice shares its: every one of it).
static void Cs_MapBan(const qwl_custom_t *L, int i, int bit)
{
	int j, now, n;
	Cs_EditBegin(L);
	n = Cs_EditN();
	if (i < 0 || i >= n) return;
	now = cs_edit.bans[i] ^ bit;
	for (j = 0; j < n; j++) if (!strcmp(cs_edit.maps[j], cs_edit.maps[i])) cs_edit.bans[j] = now;
	Cs_EditSend(L, QWL_CLP_BANS);
}

// ---------------------------------------------------------------------------
// drawing

// A grid laid out as the web's auto-fill: columns at least `least` wide
// filling w exactly, `gap` apart; each cell's width into *cw.
static int Cs_Cols(float w, float least, float gap, float *cw)
{
	int cols = max(1, (int)((w + gap) / (least + gap)));
	*cw = (w - gap * (cols - 1)) / cols;
	return cols;
}

// A map's shot, cover-cut to r, darkened `dim` (a colour laid over it, not
// alpha), a shade up its foot (the web's gradient).
static void Cs_Shot(qwl_rect_t r, const char *map, float rad, float dim)
{
	UI_PicRounded(r, MapShot(map), SHOT_ASPECT, rad, 1.0f);
	if (dim > 0) UI_NineSliceTint(r, rad, "rr-white", COL_BLACK, dim);
	UI_NineSlice(Rect(r.x + 1, r.y + r.h * 0.3f, r.w - 2, r.h * 0.7f - 1), rad, "rr-shade-bottom", 0.95f);
}

// A heading in the series card, its line at the right (SERIES, MAP POOL).
static void Cs_Head(qwl_rect_t row, const char *title, const char *line, color_t line_c)
{
	qwl_text_t lt = TLabel(WP(9.9f), line_c);
	lt.track = 0.2f;
	PlCu_Title(row.x, row.y + WP(2), title);
	UI_TextBox(Rect(row.x, row.y + WP(3), row.w, 0), lt, HA_RIGHT, VA_TOP, line);
}

// An aim map's weapon centred in cell: its name (faded banned), a dot on it,
// green allowed, red banned; pressable as id (-1: not the captain's).
static void Cs_Weapon(qwl_rect_t cell, int id, const char *what, qbool banned)
{
	qwl_text_t t = THead(WP(18), banned ? COL_FG_FAINT : COL_WHITE);
	float w = UI_TextWidth(t, what), cx = cell.x + cell.w / 2, cy = cell.y + cell.h / 2, dy = cy - UI_CapHeight(t) / 2 - WP(1);
	UI_TextAt(cx - w / 2, cy - UI_CapHeight(t) / 2, t, what);
	UI_Circle(cx + w / 2 + WP(3), dy, WP(6), COL_BG);
	UI_Circle(cx + w / 2 + WP(3), dy, WP(4), banned ? COL_LOSS : COL_WIN);
	if (id < 0) return;
	UI_Region(id, Rect(cx - w / 2 - WP(8), cy - WP(16), w + WP(16), WP(32)));
	if (UI_Hover() == id) UI_Tooltip(banned ? va("%s: BANNED  -  PRESS TO ALLOW", what) : va("%s: ALLOWED  -  PRESS TO BAN", what));
}

// The captain's order on a map's card: a slim dark pill at its foot's right,
// earlier and later its halves (an end's half quiet, not pressable), there
// all the time.
static void Cs_OrderPill(qwl_rect_t shot, int i, int n)
{
	qwl_rect_t p = Rect(shot.x + shot.w - WP(8) - 2 * CS_PILL_W, shot.y + shot.h - WP(8) - CS_PILL_H, 2 * CS_PILL_W, CS_PILL_H);
	int k;
	UI_NineSliceTint(p, CS_PILL_H / 2, "rr-white", COL_BG, 1.0f);
	for (k = 0; k < 2; k++) {
		int id = HIT_CU0 + (k ? CU_MAPR0 : CU_MAPL0) + i;
		qbool can = k ? i < n - 1 : i > 0, hot = can && UI_Hover() == id;
		qwl_rect_t h = Rect(p.x + k * CS_PILL_W, p.y, CS_PILL_W, CS_PILL_H);
		float ic = WP(11);
		if (hot) {   // the half lit, its own end rounded
			UI_ClipBegin(h);
			UI_NineSliceTint(p, CS_PILL_H / 2, "rr-white", COL_SURFACE_3, 1.0f);
			UI_ClipEnd();
		}
		UI_PicTint(RCentered(h, ic, ic), k ? "icon-chevron" : "icon-chevron-left", !can ? COL_FG_FAINT : hot ? COL_WHITE : COL_FG_2, 1.0f);
		if (!can) continue;
		UI_Region(id, h);
		if (hot) UI_Tooltip(k ? "PLAY LATER" : "PLAY EARLIER");
	}
	UI_Fill(Rect(p.x + CS_PILL_W, p.y + WP(6), 1, CS_PILL_H - WP(12)), COL_RULE);
	UI_NineSliceTint(p, CS_PILL_H / 2, "rim-white", COL_WHITE, 0.1f);
}

// A map on the track (the web's), the i-th of m: its shot 16:10, its place
// big at its top left, its name along its foot; an aim map's weapons under
// it. The captain's order on it always (Cs_OrderPill); under the pointer,
// its cross (out of the series) at its top right.
static void Draw_CsCard(qwl_rect_t c, const qwl_custom_t *L, int i, const cs_maps_t *m)
{
	qbool mine = PlCu_Mine(L);
	qwl_text_t it = THead(WP(30), COL_WHITE), nt = THead(WP(16), COL_WHITE);
	qwl_rect_t shot = Rect(c.x, c.y, c.w, c.w * 10 / 16);
	int acts[3] = { CU_MAPX0 + i, CU_MAPL0 + i, CU_MAPR0 + i };
	float room = shot.w - WP(24) - (mine ? 2 * CS_PILL_W + WP(8) : 0);
	nt.track = 0.06f;
	UI_NineSliceTint(c, CU_RAD, "rr-white", COL_SURFACE, 1.0f);
	Cs_Shot(shot, m->maps[i], CU_RAD, 0.15f);
	Draw_ShadowText(shot.x + WP(10), shot.y + WP(8), it, shot.w, va("%d", i + 1));
	Draw_ShadowText(shot.x + WP(12), shot.y + shot.h - WP(10) - UI_CapHeight(nt), nt, room, UI_Upper(m->maps[i]));
	if (!strcmp(L->mode, "aim")) {
		qwl_rect_t wr = Rect(c.x + c.w / 6, shot.y + shot.h, c.w / 3, CS_WPN_H);   // (the two a third of the way in from each side)
		UI_Fill(Rect(c.x + WP(8), shot.y + shot.h, c.w - WP(16), 1), COL_RULE_FAINT);
		Cs_Weapon(wr, mine ? HIT_CU0 + CU_GL0 + i : -1, "GL", (m->bans[i] & QWL_CL_BAN_GL) != 0);
		Cs_Weapon(ROffset(wr, c.w / 3, 0), mine ? HIT_CU0 + CU_LG0 + i : -1, "LG", (m->bans[i] & QWL_CL_BAN_LG) != 0);
	}
	UI_NineSliceTint(c, CU_RAD, "rim-white-thick", COL_WHITE, 0.08f);
	if (!mine) return;
	UI_Region(HIT_CU0 + CU_CARD0 + i, shot);
	if (m->n > 1) Cs_OrderPill(shot, i, m->n);
	if (!PlCu_On(CU_CARD0 + i, acts, 3)) return;
	UI_Circle(shot.x + shot.w - WP(20), shot.y + WP(20), WP(14), COL_BG);
	Draw_Cross(Rect(shot.x + shot.w - WP(34), shot.y + WP(6), WP(28), WP(28)), HIT_CU0 + CU_MAPX0 + i, 1.0f);
	if (UI_Hover() == HIT_CU0 + CU_MAPX0 + i) UI_Tooltip("TAKE OUT OF THE SERIES");
}

// The place after the last map (n of them): its number, PICK FROM THE POOL, dashed.
static void Draw_CsNext(qwl_rect_t c, int n)
{
	qwl_text_t nt = THead(WP(30), COL_FG_FAINT), lt = TLabel(WP(8.8f), COL_FG_FAINT);
	float cy = c.y + c.h / 2;
	lt.track = 0.22f;
	UI_NineSliceTint(c, CU_RAD, "rim-white-thick", COL_WHITE, 0.1f);
	UI_TextBox(Rect(c.x, cy - WP(20), c.w, 0), nt, HA_CENTER, VA_TOP, va("%d", n + 1));
	UI_TextBox(Rect(c.x, cy - WP(20) + UI_CapHeight(nt) + WP(10), c.w, 0), lt, HA_CENTER, VA_TOP, "PICK FROM THE POOL");
}

// The track's cards gliding to their places (the web's flip): each kept by
// its map and which time it's listed, eased from where it was drawn last to
// where it stands now (new: there at once); its offset in the track, at
// `cols` across, a cell `step` apart (x, y).
TRANSIENT static struct { char key[40]; float x, y; } cs_glide[QWL_CL_MAPS];
TRANSIENT static int cs_glide_n;
static void Cs_Glide(const cs_maps_t *m, int cols, const float step[2], float dt)
{
	struct { char key[40]; float x, y; } was[QWL_CL_MAPS];
	int i, j, k, was_n = cs_glide_n;
	memcpy(was, cs_glide, sizeof(was));
	for (i = 0; i < m->n; i++) {
		float tx = (i % cols) * step[0], ty = (i / cols) * step[1];
		int nth = 0;
		for (j = 0; j < i; j++) if (!strcmp(m->maps[j], m->maps[i])) nth++;
		snprintf(cs_glide[i].key, sizeof(cs_glide[i].key), "%s#%d", m->maps[i], nth);   // (a 31-letter name and its count: fits)
		cs_glide[i].x = tx;
		cs_glide[i].y = ty;
		for (k = 0; k < was_n; k++) {
			if (strcmp(was[k].key, cs_glide[i].key)) continue;
			cs_glide[i].x = UI_Ease(was[k].x, tx, dt, CS_GLIDE);
			cs_glide[i].y = UI_Ease(was[k].y, ty, dt, CS_GLIDE);
			break;
		}
	}
	cs_glide_n = m->n;
}

// The track's cells: the maps, and the next place (the captain's, room left).
static int Cs_Items(const qwl_custom_t *L, int n)
{
	return n + (PlCu_Mine(L) && n < QWL_CL_MAPS ? 1 : 0);
}

// A card's height at width cw: its shot, an aim map's weapons under it.
static float Cs_CardH(const qwl_custom_t *L, float cw)
{
	return cw * 10 / 16 + (!strcmp(L->mode, "aim") ? CS_WPN_H : 0);
}

// A map in the pool (the web's; the s-th), its shot 16:10 darker till the
// pointer's on it, its places in m in green at its top left (and its edge
// green), + at its top right under the pointer, its name along its foot.
static void Draw_CsTile(qwl_rect_t t, const char *map, int s, const cs_maps_t *m)
{
	int id = HIT_CU0 + CU_POOL0 + s, j, places = 0;
	qbool hot = UI_Hover() == id, full = m->n >= QWL_CL_MAPS;
	qwl_text_t nt = THead(WP(12), COL_WHITE), pt = THead(WP(9.6f), COL_BLACK);
	float px = t.x + WP(6);
	nt.track = 0.06f;
	for (j = 0; j < m->n; j++) if (!strcmp(m->maps[j], map)) places++;
	UI_GrowBegin(id, t);
	Cs_Shot(t, map, WP(8), full ? 0.7f : places ? 0.3f : hot ? 0.2f : 0.55f);
	for (j = 0; j < m->n; j++) {
		const char *at;
		float w;
		if (strcmp(m->maps[j], map)) continue;
		at = va("%d", j + 1);
		w = UI_TextWidth(pt, at) + WP(8);
		w = max(WP(20), w);
		UI_NineSliceTint(Rect(px, t.y + WP(6), w, WP(20)), WP(10), "rr-white", COL_WIN, 1.0f);
		UI_TextBox(Rect(px, t.y + WP(6), w, WP(20)), pt, HA_CENTER, VA_MIDDLE, at);
		px += w + WP(4);
	}
	if (hot && !full) {
		UI_Circle(t.x + t.w - WP(16), t.y + WP(16), WP(10), COL_BG);
		UI_PicTint(RCentered(Rect(t.x + t.w - WP(16), t.y + WP(16), 0, 0), WP(10), WP(10)), "icon-plus", COL_WHITE, 1.0f);
	}
	Draw_ShadowText(t.x + WP(8), t.y + t.h - WP(8) - UI_CapHeight(nt), nt, t.w - WP(16), UI_Upper(map));
	if (places) UI_NineSliceTint(t, WP(8), "rim-white-thick", COL_WIN, 0.6f);
	else if (hot && !full) UI_NineSliceTint(t, WP(8), "rim-white-thick", COL_WHITE, 0.2f);
	if (!full) UI_Region(id, t);
	UI_GrowEnd();
}

// The pool's height in w: its head and its rows of tiles.
static float Cs_PoolH(float w)
{
	float tw;
	int cols = Cs_Cols(w, CS_TILE_MIN, CS_TILE_GAP, &tw), rows = (cs_pool.count + cols - 1) / cols;
	return CS_HEAD_H + rows * (tw * 10 / 16 + CS_TILE_GAP) - CS_TILE_GAP;
}

// The pool (the captain's, the lobby open): MAP POOL headed as the series is,
// every map the mode takes as a tile; pressed, added to the series. Tiles off
// the screen aren't drawn (nor pressable).
static void Draw_CsPool(qwl_rect_t r, const cs_maps_t *m)
{
	float tw, th;
	int cols = Cs_Cols(r.w, CS_TILE_MIN, CS_TILE_GAP, &tw), i;
	th = tw * 10 / 16;
	Cs_Head(r, "MAP POOL", m->n >= QWL_CL_MAPS ? "SERIES FULL" : "CLICK TO ADD", COL_FG_FAINT);
	for (i = 0; i < cs_pool.count; i++) {
		float x = r.x + (i % cols) * (tw + CS_TILE_GAP), y = r.y + CS_HEAD_H + (i / cols) * (th + CS_TILE_GAP);
		if (y > PAGE_BOTTOM || y + th < BAR_H) continue;
		Draw_CsTile(Rect(x, y, tw, th), cs_pool.maps[i], i, m);
	}
}

float PlCu_SeriesH(const qwl_custom_t *L, float w)
{
	float iw = w - 2 * CU_PAD, cw, h;
	int cols = Cs_Cols(iw, CS_CARD_MIN, CS_GAP, &cw), items = Cs_Items(L, PlCu_MapCount(L)), rows = (items + cols - 1) / cols;
	h = CU_PAD + CS_HEAD_H + (rows ? rows * (Cs_CardH(L, cw) + CS_GAP) - CS_GAP : WP(64)) + CU_PAD;
	if (!PlCu_Mine(L)) return h;
	QWL_API_CustomPool(L->mode, &cs_pool);
	return cs_pool.state == QWL_LADDER_READY ? h + CS_POOL_AT + Cs_PoolH(iw) : h;
}

// The series' line: how many of how many, the odd-count rule first when it's broken.
static void Cs_SeriesHead(qwl_rect_t row, const qwl_custom_t *L, int n)
{
	qbool odd_bad = !L->playall && n % 2 == 0 && n > 0;
	const char *line = va("%d / %d MAPS", n, QWL_CL_MAPS);
	if (odd_bad) line = va("BEST OF NEEDS AN ODD NUMBER OF MAPS  -  %s", line);
	Cs_Head(row, "SERIES", line, odd_bad ? COL_LOSS : COL_FG_FAINT);
}

void PlCu_SeriesDraw(qwl_rect_t r, const qwl_custom_t *L, float dt)
{
	qwl_rect_t in = RInset(r, CU_PAD);
	float cw, ch, y = in.y + CS_HEAD_H, step[2];
	cs_maps_t m;
	int cols = Cs_Cols(in.w, CS_CARD_MIN, CS_GAP, &cw), items, i;
	Cs_Maps(L, &m);
	items = Cs_Items(L, m.n);
	ch = Cs_CardH(L, cw);
	UI_Box(r, COL_ROW);
	Cs_SeriesHead(Rect(in.x, in.y, in.w, CS_HEAD_H), L, m.n);
	if (!items) {
		qwl_rect_t e = Rect(in.x, y, in.w, WP(64));
		UI_NineSliceTint(e, CU_RAD, "rim-white-thick", COL_WHITE, 0.1f);
		UI_TextBox(e, TBody(WP(13), COL_FG_FAINT), HA_CENTER, VA_MIDDLE, "The captain hasn't picked any maps yet.");
		return;
	}
	if (m.n < items) Draw_CsNext(Rect(in.x + (m.n % cols) * (cw + CS_GAP), y + (m.n / cols) * (ch + CS_GAP), cw, cw * 10 / 16), m.n);
	step[0] = cw + CS_GAP;
	step[1] = ch + CS_GAP;
	Cs_Glide(&m, cols, step, dt);
	for (i = m.n - 1; i >= 0; i--)   // (the first last: a card moving earlier passes over the one it swaps with)
		Draw_CsCard(Rect(in.x + cs_glide[i].x, y + cs_glide[i].y, cw, ch), L, i, &m);
	y += ((items + cols - 1) / cols) * step[1] - CS_GAP;
	if (!PlCu_Mine(L) || cs_pool.state != QWL_LADDER_READY) return;
	Draw_CsPool(Rect(in.x, y + CS_POOL_AT, in.w, Cs_PoolH(in.w)), &m);
}

qbool PlCu_SeriesClick(const qwl_custom_t *L, int at)
{
	if (at >= CU_MAPX0 && at < CU_MAPX0 + QWL_CL_MAPS) Cs_MapRemove(L, at - CU_MAPX0);
	else if (at >= CU_MAPL0 && at < CU_MAPL0 + QWL_CL_MAPS) Cs_MapMove(L, at - CU_MAPL0, -1);
	else if (at >= CU_MAPR0 && at < CU_MAPR0 + QWL_CL_MAPS) Cs_MapMove(L, at - CU_MAPR0, 1);
	else if (at >= CU_GL0 && at < CU_GL0 + QWL_CL_MAPS) Cs_MapBan(L, at - CU_GL0, QWL_CL_BAN_GL);
	else if (at >= CU_LG0 && at < CU_LG0 + QWL_CL_MAPS) Cs_MapBan(L, at - CU_LG0, QWL_CL_BAN_LG);
	else if (at >= CU_POOL0 && at < CU_POOL0 + QWL_CL_POOL) {
		if (at - CU_POOL0 >= cs_pool.count) return true;
		Cs_MapAdd(L, cs_pool.maps[at - CU_POOL0]);
	}
	else return false;
	Sound_Play(QWL_SND_TICK);
	return true;
}

/*
QWLeague screen — PLAY: SEASON MAPS (the square button under the queues),
the website's modal: a tab per queue (opening on the one picked) and its maps
this season as tiles. A premade team plays its solo mode's pool
(Match_PoolOf): no tab of its own, the solo one says so. The pools are the
lobby vote's. (The rest of PLAY: qwl_page_play.c, qwl_page_play.h.)
*/

#include "qwl_page_play.h"

#define PM_W     WP(1040)   // the modal across...
#define PM_PAD   WP(36)     // ...its margins
#define PM_COLS  4          // the maps, this many a row...
#define PM_GAP   WP(14)     // ...this far apart
#define PM_TAB_H WP(34)     // the queues' tabs
TRANSIENT static qbool pm_open;              // up (it eases in and out: pm_k)
TRANSIENT static float pm_k;
TRANSIENT static int   pm_tab = -1;          // the pool shown (an index into pm_maps); -1: the picked queue's, once they're in
TRANSIENT static qwl_glide_t pm_glide;       // the tabs' wash
TRANSIENT static qwl_season_maps_t pm_maps;  // snapshots (QWLA_CacheGet copies only what's newer): the pools...
TRANSIENT static qwl_season_t      pm_season; // ...and the season on now (the title)

void PlayMaps_Open(void)
{
	pm_open = true;
	pm_tab = -1;
	pm_glide.live = false;
	UI_Sound(QWL_SND_CONFIRM);
}

static void Pm_Close(void)
{
	pm_open = false;
	UI_Sound(QWL_SND_BACK);
}

// A mode's label by its id, else the id.
static const char *Pm_Label(const char *id)
{
	int i;
	for (i = 0; i < QWL_MODES; i++) if (!strcmp(qwl_modes[i].id, id)) return qwl_modes[i].label;
	return id;
}

// The premade team playing pool `id` too, else NULL.
static const char *Pm_Team(const char *id)
{
	char pool[16];
	int i;
	for (i = 0; i < QWL_MODES; i++) {
		Match_PoolOf(i, pool, sizeof(pool));
		if (strcmp(qwl_modes[i].id, id) && !strcmp(pool, id)) return qwl_modes[i].label;
	}
	return NULL;
}

// A map: its screenshot, its place in the pool top left, its name along the foot.
static void Pm_Tile(qwl_rect_t r, const char *map, int i)
{
	qwl_text_t nt = THead(WP(20), COL_WHITE), num = TLabel(WP(9), COL_WHITE);
	qwl_rect_t chip = Rect(r.x + WP(10), r.y + WP(10), WP(28), WP(18));
	Draw_MapShot(r, map, NULL);
	UI_NineSliceTint(chip, WP(4), "rr-white", COL_BLACK, 0.6f);
	UI_TextBox(chip, num, HA_CENTER, VA_MIDDLE, va("%02d", i + 1));
	Draw_ShadowText(r.x + WP(14), r.y + r.h - WP(14) - UI_CapHeight(nt), nt, r.w - WP(28), UI_Upper(map));
}

// One line in the middle of the maps' room (none, failed).
static void Pm_Note(qwl_rect_t room, const char *line)
{
	UI_TextBox(room, TLabel(WP(11), COL_FG_DIM), HA_CENTER, VA_MIDDLE, line);
}

void PlayMaps_Draw(float dt)
{
	const char *tabs[QWL_POOL_MODES], *team, *title;
	qwl_text_t eb = TLabel(WP(10), COL_ACCENT), tt = THead(WP(34), COL_WHITE), ds = TBody(WP(13), COL_FG_2), it = TLabel(WP(10), COL_FG_2);
	float tw = (PM_W - 2 * PM_PAD - (PM_COLS - 1) * PM_GAP) / PM_COLS, th = tw / SHOT_ASPECT, gh, h, x, y, a;
	int n = 0, rows = 2, i;
	qwl_rect_t card;
	pm_k = UI_Ease(pm_k, pm_open ? 1.0f : 0.0f, dt, 12.0f);
	if (pm_k < 0.01f) return;
	QWL_API_SeasonMaps(&pm_maps);
	QWL_API_Season(&pm_season);
	if (pm_maps.state == QWL_LADDER_READY) n = min(pm_maps.count, QWL_POOL_MODES);
	if (pm_tab < 0 && n) {   // in: open on the picked queue's pool, else the first
		char want[16];
		Match_PoolOf(Play_Picked(), want, sizeof(want));
		for (pm_tab = 0, i = 0; i < n; i++) if (!strcmp(pm_maps.modes[i].mode, want)) pm_tab = i;
	}
	if (pm_tab >= n) pm_tab = n ? 0 : -1;
	for (i = 0; i < n; i++) rows = max(rows, (pm_maps.modes[i].count + PM_COLS - 1) / PM_COLS);   // as tall as the biggest pool: a tab never changes it
	gh = rows * th + (rows - 1) * PM_GAP;
	eb.track = it.track = 0.32f;
	h = PM_PAD + UI_CapHeight(eb) + WP(14) + UI_CapHeight(tt) + WP(16) + UI_CapHeight(ds) + WP(26) + PM_TAB_H + WP(22)
	  + UI_CapHeight(it) + WP(16) + gh + WP(28) + WP(38) + PM_PAD;

	a = PushAlpha(pm_k);
	UI_Fill(Rect(-qwl_ui.ox, 0, CW + 2 * qwl_ui.ox, CH), QWL_RGB(QWL_HEX_SHADE, 200));
	UI_Backdrop(HIT_PM_OUT, Rect(-qwl_ui.ox, 0, CW + 2 * qwl_ui.ox, CH));   // outside it: closes it
	card = ROffset(RCentered(Rect(0, 0, CW, CH), PM_W, h), 0, WP(16) * (1 - pm_k));
	UI_Drop(card, 30, 1.0f);
	UI_Box(card, COL_ROW);
	UI_Backdrop(HIT_MODAL, card);   // on it: nothing under it

	x = card.x + PM_PAD;
	y = card.y + PM_PAD;
	UI_TextAt(x, y, eb, "SEASON MAPS");
	y += UI_CapHeight(eb) + WP(14);
	title = pm_season.number <= 0 ? "THIS SEASON" : pm_season.name[0] ? UI_Upper(pm_season.name) : va("SEASON %d", pm_season.number);
	UI_TextFit(x, y, tt, card.w - 2 * PM_PAD, title);
	y += UI_CapHeight(tt) + WP(16);
	UI_TextAt(x, y, ds, "The maps each queue plays. Every match's map vote is drawn from its queue's pool.");
	y += UI_CapHeight(ds) + WP(26);
	for (i = 0; i < n; i++) tabs[i] = Pm_Label(pm_maps.modes[i].mode);
	if (n > 1) UI_Chips(x, y, PM_TAB_H, WP(12), tabs, n, pm_tab, HIT_PM_TAB0, 0, &pm_glide, dt);
	y += PM_TAB_H + WP(22);

	if (pm_tab >= 0) {   // the pool: how many, who else plays it; its maps
		const qwl_mode_pool_t *P = &pm_maps.modes[pm_tab];
		float w = UI_TextAt(x, y, it, va("%d %s IN ROTATION", P->count, P->count == 1 ? "MAP" : "MAPS"));
		if ((team = Pm_Team(P->mode)) != NULL) UI_TextAt(x + w + WP(12), y, TLabel(WP(10), COL_FG_DIM), va("-  %s PLAYS THIS POOL TOO", UI_Upper(team)));
		y += UI_CapHeight(it) + WP(16);
		for (i = 0; i < P->count; i++) Pm_Tile(Rect(x + (i % PM_COLS) * (tw + PM_GAP), y + (i / PM_COLS) * (th + PM_GAP), tw, th), P->maps[i], i);
		if (!P->count) Pm_Note(Rect(x, y, card.w - 2 * PM_PAD, gh), "NO MAPS HAVE BEEN CHOSEN FOR THIS SEASON YET");
	}
	else {
		y += UI_CapHeight(it) + WP(16);
		if (pm_maps.state == QWL_LADDER_FAILED) Draw_Fetch(Rect(x, y, card.w - 2 * PM_PAD, gh), pm_maps.state, "THE MAP POOLS", pm_maps.error);
		else if (pm_maps.state == QWL_LADDER_READY) Pm_Note(Rect(x, y, card.w - 2 * PM_PAD, gh), "NO MAPS HAVE BEEN CHOSEN FOR THIS SEASON YET");
		else for (i = 0; i < 2 * PM_COLS; i++) UI_Card(Rect(x + (i % PM_COLS) * (tw + PM_GAP), y + (i / PM_COLS) * (th + PM_GAP), tw, th), COL_ROW_HOT);   // coming: their places
	}
	UI_Button(HIT_PM_CLOSE, Rect(card.x + card.w - PM_PAD - WP(120), card.y + card.h - PM_PAD - WP(38), WP(120), WP(38)), BTN_MUTED, "CLOSE", 0);
	PopAlpha(a);
}

// Up, it has the keys: ESC closes it, the arrows step through its tabs.
qbool PlayMaps_Key(int key)
{
	int n = pm_maps.state == QWL_LADDER_READY ? min(pm_maps.count, QWL_POOL_MODES) : 0;
	if (key == K_ESCAPE || key == K_BACKSPACE) Pm_Close();
	else if ((key == K_LEFTARROW || key == K_RIGHTARROW) && n > 1 && pm_tab >= 0) {
		pm_tab = (pm_tab + (key == K_RIGHTARROW ? 1 : n - 1)) % n;
		UI_Sound(QWL_SND_TICK);
	}
	return true;
}

qbool PlayMaps_Up(void)
{
	return pm_open;
}

// Outside it or CLOSE shut it; a tab, its pool.
qbool PlayMaps_Click(int id)
{
	if (id == HIT_PM_OUT || id == HIT_PM_CLOSE) Pm_Close();
	else if (id >= HIT_PM_TAB0 && id <= HIT_PM_TAB_LAST) {
		pm_tab = id - HIT_PM_TAB0;
		UI_Sound(QWL_SND_TICK);
	}
	else return false;
	return true;
}

void PlayMaps_Prefetch(void)
{
	QWL_API_SeasonMaps(&pm_maps);
}

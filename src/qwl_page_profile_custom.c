/*
QWLeague screen — PROFILE: CUSTOMIZATION, your own profile's last tab. After
Overwatch's: the kinds of things you wear down the left (portraits, covers,
frames), what you have of each; the kind picked as groups of tiles, what you
own first, the rest locked with its price; pick one to try it on in the
header, and EQUIP it (or find it in the Shop) from the bar along the foot.
*/

#include "qwl_menu.h"

enum {
	HIT_CUKIND0 = QWL_HITS_CUSTOM, HIT_CUKIND2 = HIT_CUKIND0 + 2,   // the kinds, down the left
	HIT_CUTILE0, HIT_CUTILE_LAST = HIT_CUTILE0 + 127,           // tiles on screen
	HIT_CUFILTER, HIT_CUFILTER_LAST = HIT_CUFILTER + 4,         // the filter's dropdown (box, 3 options, outside)
	HIT_CUEQUIP, HIT_CUSHOP
};

#define CU_TILES 128

static const qwl_kind_t cu_kinds[3] = { QWL_KIND_AVATAR, QWL_KIND_COVER, QWL_KIND_FRAME };
static const char *const cu_kind_names[3] = { "PORTRAITS", "COVERS", "FRAMES" };
static const char *const cu_filters[3] = { "ALL", "OWNED", "LOCKED" };

static int    cu_kind = 1;               // index into cu_kinds
static int    cu_sel = -1;               // catalog index picked (tried on in the header), -1 none
static int    cu_filter;                 // 0 all, 1 owned, 2 locked
static qbool  cu_filter_open;
static int    cu_tile[CU_TILES];         // region slot -> catalog index
static double cu_t0 = -10;               // the grid's entrance: the tab, a kind, a filter

// A kind's groups, as the Shop sorts them (a tier, or the beta-era covers).
typedef struct { const char *label, *tier; int legacy; } qwl_cu_group_t;
static const qwl_cu_group_t cu_groups[3][4] = {
	{ { "PORTRAITS", NULL, -1 } },
	{ { "PREMIUM", "premium", 0 }, { "LIVING", "living", 0 }, { "STATIC", "static", 0 }, { "LEGACY", NULL, 1 } },
	{ { "SIGNATURE", "signature", -1 }, { "STANDARD", "standard", -1 }, { "BASIC", "basic", -1 } },
};
static const int cu_group_n[3] = { 1, 4, 3 };

static qbool CuInGroup(const qwl_item_t *it, const qwl_cu_group_t *g)
{
	if (g->legacy >= 0 && it->legacy != g->legacy) return false;
	return !g->tier || !strcmp(it->tier, g->tier);
}

static qbool CuShown(const qwl_item_t *it)
{
	qbool owned = QWL_API_Owns(it->id);
	return it->kind == cu_kinds[cu_kind] && (cu_filter == 0 || (cu_filter == 1) == owned);
}

static float CuIn(int i)
{
	return Stagger(ViewClock(cu_t0), min(i, 24), 0.02f, 0.5f);
}

// The item tried on in the header: the one picked, while this tab is up.
const qwl_item_t *Customization_Preview(void)
{
	return cu_sel >= 0 && cu_sel < QWL_CATALOG_COUNT ? &qwl_catalog[cu_sel] : NULL;
}

void Customization_Enter(void)
{
	cu_t0 = curtime;
	cu_sel = -1;
	cu_filter_open = false;
	QWL_API_ActionClear();
}

// A kind down the left: its name, how many of it you have, the one picked filled.
static void Draw_CuKind(qwl_rect_t r, int i)
{
	int k, owned = 0, total = 0;
	qbool sel = i == cu_kind, hot = UI_Hover() == HIT_CUKIND0 + i;
	qwl_text_t t = THead(WP(17), COL_WHITE), n = TS(F_DISPLAY, WP(14), 0.02f, sel ? COL_WHITE : COL_FG_2);
	for (k = 0; k < QWL_CATALOG_COUNT; k++) {
		if (qwl_catalog[k].kind != cu_kinds[i]) continue;
		total++;
		owned += QWL_API_Owns(qwl_catalog[k].id);
	}
	UI_Card(r, sel ? COL_ACCENT : hot ? COL_ROW_HOT : COL_ROW);
	UI_TextBox(Rect(r.x + WP(18), r.y, r.w, r.h), t, HA_LEFT, VA_MIDDLE, cu_kind_names[i]);
	UI_TextBox(Rect(r.x, r.y, r.w - WP(18), r.h), n, HA_RIGHT, VA_MIDDLE, va("%d/%d", owned, total));
	UI_Region(HIT_CUKIND0 + i, r);
}

// A tile: the item on its own ground; locked, dimmed with a lock and its
// price; worn, a check; picked, the accent round it.
static void Draw_CuTile(qwl_rect_t r, int ci, int slot, float e)
{
	const qwl_item_t *it = &qwl_catalog[ci];
	qbool owned = QWL_API_Owns(it->id), worn = owned && Item_Equipped(it), hot = UI_Hover() == HIT_CUTILE0 + slot;
	float old = PushAlpha(e);
	UI_Card(r, hot ? COL_ROW_HOT : COL_ROW);
	Draw_ItemArt(it->kind == QWL_KIND_COVER ? r : RInset(r, r.w * 0.06f), it, owned ? 1.0f : 0.45f, hot);
	if (!owned) {
		float ls = r.w * 0.2f;
		qwl_text_t p = TS(F_DISPLAY, r.w * 0.13f, 0.02f, COL_WHITE);
		UI_Circle(r.x + r.w - ls * 0.9f, r.y + ls * 0.9f, ls * 0.62f, COL_SCRIM);
		UI_PicTint(Rect(r.x + r.w - ls * 1.3f, r.y + ls * 0.5f, ls * 0.8f, ls * 0.8f), "icon-lock", COL_WHITE, 1.0f);
		UI_Pic(Rect(r.x + r.w * 0.07f, r.y + r.h - r.w * 0.2f, r.w * 0.13f, r.w * 0.13f), "coin", 1.0f);
		UI_TextAt(r.x + r.w * 0.23f, r.y + r.h - r.w * 0.18f, p, FmtThousands(it->price));
	}
	if (worn) {
		float cs = r.w * 0.22f;
		UI_Circle(r.x + r.w - cs * 0.8f, r.y + cs * 0.8f, cs * 0.55f, COL_ACCENT);
		UI_PicTint(Rect(r.x + r.w - cs * 1.15f, r.y + cs * 0.45f, cs * 0.7f, cs * 0.7f), "icon-check", COL_WHITE, 1.0f);
	}
	if (ci == cu_sel) UI_NineSlice(r, QWL_RADIUS_SOFT, "rim-accent", 1.0f);
	else if (hot) UI_NineSlice(r, QWL_RADIUS_SOFT, "rim-dim", 1.0f);
	if (slot >= 0) {
		cu_tile[slot] = ci;
		UI_Region(HIT_CUTILE0 + slot, r);
	}
	PopAlpha(old);
}

// The tab, from (x0, y0), w wide; returns its bottom. Its foot bar (EQUIP)
// stays put at the foot of the page: Draw_CustomizationBar, after the page.
float Draw_Customization(float x0, float y0, float w)
{
	float lw = w * 0.2f, gap = WP(36), gx = x0 + lw + gap, gw = w - lw - gap, y = y0, bottom = y0;
	qwl_kind_t kind = cu_kinds[cu_kind];
	float tw = kind == QWL_KIND_COVER ? WP(120) : WP(104), th = kind == QWL_KIND_COVER ? tw * 4 / 3 : tw, tgap = WP(10);
	int cols = max(1, (int)((gw + tgap) / (tw + tgap))), i, g, slot = 0, n = 0;

	// the kinds
	{
		qwl_text_t h = TLabel(WP(13), COL_WHITE);
		h.track = 0.12f;
		UI_TextAt(x0, y0 + WP(14), h, "COLLECTION");
		for (i = 0; i < 3; i++) {
			float e = TabIn(1 + i, 0.04f, 0.5f), old = PushAlpha(e);
			Draw_CuKind(Rect(x0, y0 + WP(52) + i * WP(60), lw, WP(52)), i);
			PopAlpha(old);
		}
		bottom = y0 + WP(52) + 3 * WP(60);
	}

	// the filter (its dropdown last, over the grid), the way to the Shop
	UI_Button(HIT_CUSHOP, Rect(gx + gw - WP(220), y, WP(220), WP(42)), BTN_MUTED, "GET MORE IN THE SHOP", 0);
	y += WP(42) + WP(18);

	// the groups: a band with its name and count, then its tiles, owned first
	for (g = 0; g < cu_group_n[cu_kind]; g++) {
		const qwl_cu_group_t *grp = &cu_groups[cu_kind][g];
		int pass, count = 0, owned = 0, col = 0;
		for (i = 0; i < QWL_CATALOG_COUNT; i++) {
			if (!CuShown(&qwl_catalog[i]) || !CuInGroup(&qwl_catalog[i], grp)) continue;
			count++;
			owned += QWL_API_Owns(qwl_catalog[i].id);
		}
		if (!count) continue;
		{
			qwl_rect_t band = Rect(gx, y, gw, WP(38));
			qwl_text_t t = TLabel(WP(11), COL_WHITE), c = TS(F_DISPLAY, WP(12), 0.02f, COL_FG_2);
			t.track = 0.25f;
			UI_Card(band, COL_ROW_TOP);
			UI_TextBox(Rect(band.x + WP(16), band.y, band.w, band.h), t, HA_LEFT, VA_MIDDLE, grp->label);
			UI_TextBox(Rect(band.x, band.y, band.w - WP(16), band.h), c, HA_RIGHT, VA_MIDDLE, va("%d / %d OWNED", owned, count));
			y += band.h + WP(10);
		}
		for (pass = 0; pass < 2; pass++) {   // what you own, then the rest
			for (i = 0; i < QWL_CATALOG_COUNT; i++) {
				const qwl_item_t *it = &qwl_catalog[i];
				qwl_rect_t r;
				if (!CuShown(it) || !CuInGroup(it, grp) || QWL_API_Owns(it->id) != (pass == 0)) continue;
				r = Rect(gx + col * (tw + tgap), y, tw, th);
				if (r.y + r.h >= BAR_H && r.y <= PAGE_BOTTOM) Draw_CuTile(r, i, slot < CU_TILES ? slot++ : -1, CuIn(n));
				n++;
				if (++col == cols) { col = 0; y += th + tgap; }
			}
		}
		if (col) y += th + tgap;
		y += WP(16);
	}
	if (!n) {
		qwl_text_t t = TLabel(WP(10), COL_FG_DIM);
		t.track = 0.25f;
		UI_Card(Rect(gx, y, gw, WP(90)), COL_ROW);
		UI_TextBox(Rect(gx, y, gw, WP(90)), t, HA_CENTER, VA_MIDDLE, cu_filter == 1 ? "NONE OF THESE YET  -  THE SHOP HAS THEM" : "NOTHING HERE");
		y += WP(90);
	}
	bottom = max(bottom, y + WP(90));   // and air for the bar along the foot
	// the filter's dropdown last: open, it lies over the tiles
	{
		float e = TabIn(0, 0, 0.5f), old = PushAlpha(e);
		qwl_text_t f = TLabel(WP(11), COL_FG_DIM);
		f.track = 0.25f;
		UI_TextBox(Rect(gx, y0, 0, WP(42)), f, HA_LEFT, VA_MIDDLE, "FILTER");
		UI_Dropdown(Rect(gx + WP(76), y0, WP(220), WP(42)), HIT_CUFILTER, cu_filters, 3, cu_filter, cu_filter_open);
		PopAlpha(old);
	}
	return bottom;
}

// The bar along the foot: the item picked and what you can do with it.
void Draw_CustomizationBar(void)
{
	const qwl_item_t *it = Customization_Preview();
	qwl_rect_t bar = Rect(0, PAGE_BOTTOM - WP(76), CW, WP(76)), b;
	char msg[128];
	qwl_act_state_t st = QWL_API_Action(msg, sizeof(msg));
	if (!it) return;
	UI_Fill(bar, COL_SCRIM);
	b = Rect(CW / 2 - WP(170), bar.y + WP(16), WP(160), WP(44));
	{
		qwl_text_t k = TLabel(WP(9), RarityColor(it->rarity, 255)), nm = THead(WP(18), COL_WHITE);
		k.track = 0.3f;
		UI_TextBox(Rect(0, bar.y + WP(18), b.x - WP(28), 0), nm, HA_RIGHT, VA_TOP, it->name);
		UI_TextBox(Rect(0, bar.y + WP(18) + UI_CapHeight(nm) + WP(10), b.x - WP(28), 0), k, HA_RIGHT, VA_TOP,
		           st == QWL_ACT_OK || st == QWL_ACT_FAILED ? msg : UI_Upper(it->tier));
	}
	if (QWL_API_Owns(it->id)) {
		qbool worn = Item_Equipped(it);
		UI_Button(HIT_CUEQUIP, b, worn ? BTN_MUTED : BTN_PRIMARY, st == QWL_ACT_BUSY ? "ONE MOMENT..." : worn ? "EQUIPPED" : "EQUIP", worn ? 0 : 0.2f);
	}
	else UI_Button(HIT_CUSHOP, b, BTN_PRIMARY, va("%s RUNES", FmtThousands(it->price)), 0.2f);
	UI_Button(HIT_CUSHOP, Rect(b.x + b.w + WP(20), b.y, WP(160), b.h), BTN_MUTED, "IN THE SHOP", 0);
}

qbool Customization_Click(int id)
{
	qbool was = cu_filter_open;
	cu_filter_open = false;   // any click closes it (its box toggles it, below)
	if (id >= HIT_CUKIND0 && id <= HIT_CUKIND2) {
		if (cu_kind != id - HIT_CUKIND0) { cu_kind = id - HIT_CUKIND0; cu_sel = -1; cu_t0 = curtime; QWL_API_ActionClear(); }
		UI_Sound(QWL_SND_TICK);
	}
	else if (id >= HIT_CUTILE0 && id <= HIT_CUTILE_LAST) {
		int ci = cu_tile[id - HIT_CUTILE0];
		cu_sel = cu_sel == ci ? -1 : ci;   // again: back to what you wear
		QWL_API_ActionClear();
		UI_Sound(QWL_SND_TICK);
	}
	else if (id == HIT_CUFILTER) { cu_filter_open = !was; UI_Sound(QWL_SND_TICK); }
	else if (id > HIT_CUFILTER && id < HIT_CUFILTER_LAST) {
		if (cu_filter != id - HIT_CUFILTER - 1) { cu_filter = id - HIT_CUFILTER - 1; cu_t0 = curtime; }
		UI_Sound(QWL_SND_TICK);
	}
	else if (id == HIT_CUFILTER_LAST) { /* outside it: closed above */ }
	else if (id == HIT_CUEQUIP) {
		const qwl_item_t *it = Customization_Preview();
		if (!it || !QWL_API_Owns(it->id) || Item_Equipped(it) || QWL_API_Action(NULL, 0) == QWL_ACT_BUSY) return true;
		Item_Equip(it);
		UI_Sound(QWL_SND_CONFIRM);
	}
	else if (id == HIT_CUSHOP) Page_Go(TAB_SHOP);
	else return false;
	return true;
}

// ESC closes an open filter first.
qbool Customization_Key(int key)
{
	if (key != K_ESCAPE || !cu_filter_open) return false;
	cu_filter_open = false;
	return true;
}

void Customization_Persist(qwl_persist_t *p)
{
	PERSIST(p, cu_kind);
	PERSIST(p, cu_filter);
}

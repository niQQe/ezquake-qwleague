/*
QWLeague screen — PROFILE: CUSTOMIZATION, your own profile's last tab: your
collection. After Overwatch's: the kinds of things you wear down the left
(portraits, covers, frames), how many you have of each; the kind picked as
groups of tiles, only what you own; pick one to try it on in the header, and
EQUIP it from the bar along the foot. (The rest is the Shop's to show.) Last,
your CHARACTER: the warrior PLAY stands in its middle, live, and the helmets
he can wear beside him — click one and he wears it.
*/

#include "qwl_page_profile.h"

#define CU_KINDS    4       // down the left: the catalog's three, then your character
#define CU_CHARACTER 3
#define CU_HELMETS  3       // the warrior's helmets (cu_helmets[])

enum {
	HIT_CUKIND0 = QWL_HITS_CUSTOM, HIT_CUKIND_LAST = HIT_CUKIND0 + CU_KINDS - 1,   // the kinds, down the left
	HIT_CUTILE0, HIT_CUTILE_LAST = HIT_CUTILE0 + 127,           // tiles on screen
	HIT_CUEQUIP, HIT_CUSHOP,
	HIT_CUHELMET0, HIT_CUHELMET_LAST = HIT_CUHELMET0 + CU_HELMETS - 1   // CHARACTER: his helmets
};

#define CU_TILES 128

static const qwl_kind_t cu_kinds[CU_CHARACTER] = { QWL_KIND_AVATAR, QWL_KIND_COVER, QWL_KIND_FRAME };
static const char *const cu_kind_names[CU_KINDS] = { "PORTRAITS", "COVERS", "FRAMES", "CHARACTER" };

// The warrior's helmets: parts of his model (part-helmet-<name>, placed on
// his head in Blender), each also on its own for its card here
// (warrior_part-helmet-<name>.md3).
static const struct { const char *part, *preview, *label; } cu_helmets[CU_HELMETS] = {
	{ "helmet-combat", "progs/characters/warrior_part-helmet-combat.md3", "COMBAT" },
	{ "helmet-viking", "progs/characters/warrior_part-helmet-viking.md3", "VIKING" },
	{ "helmet-hairpiece", "progs/characters/warrior_part-helmet-hairpiece.md3", "HAIRPIECE" },
};
static int cu_helmet;                              // the one he wears
TRANSIENT static qwl_gaze_t cu_look;               // his eyes on the pointer, here

const char *Customization_HeroWear(void)
{
	return cu_helmets[bound(0, cu_helmet, CU_HELMETS - 1)].part;
}

void Customization_Prefetch(void)
{
	int i;
	UI_PreloadModel(QWL_HERO_MODEL);
	for (i = 0; i < CU_HELMETS; i++) UI_PreloadModel(cu_helmets[i].preview);
}

static int    cu_kind = 1;               // index into cu_kinds
static int    cu_sel = -1;               // catalog index picked (tried on in the header), -1 none
TRANSIENT static int    cu_tile[CU_TILES];         // region slot -> catalog index
TRANSIENT static double cu_t0 = -10;               // the grid's entrance: the tab, a kind
TRANSIENT static qwl_glide_t cu_glide;             // the picked kind's highlight, easing to it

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

// In the collection: of the kind picked, and yours.
static qbool CuShown(const qwl_item_t *it)
{
	return cu_kind < CU_CHARACTER && it->kind == cu_kinds[cu_kind] && QWL_API_Owns(it->id);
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
	cu_t0 = UI_Now();
	cu_sel = -1;
	QWL_API_ActionClear();
}

// A kind down the left: its name, how many of it you have (over its ground
// and the picked one's highlight: Draw_Customization).
static void Draw_CuKind(qwl_rect_t r, int i)
{
	int k, owned = 0;
	qbool sel = i == cu_kind;
	qwl_text_t t = THead(WP(17), COL_WHITE), n = TS(F_DISPLAY, WP(14), 0.02f, sel ? COL_WHITE : COL_FG_2);
	UI_GrowBegin(HIT_CUKIND0 + i, r);   // under the pointer all of it grows a little
	if (i == CU_CHARACTER) owned = CU_HELMETS;
	else for (k = 0; k < QWL_CATALOG_COUNT; k++) {
		if (qwl_catalog[k].kind == cu_kinds[i]) owned += QWL_API_Owns(qwl_catalog[k].id);
	}
	UI_TextBox(Rect(r.x + WP(18), r.y, r.w, r.h), t, HA_LEFT, VA_MIDDLE, cu_kind_names[i]);
	UI_TextBox(Rect(r.x, r.y, r.w - WP(18), r.h), n, HA_RIGHT, VA_MIDDLE, va("%d", owned));
	UI_Region(HIT_CUKIND0 + i, r);
	UI_GrowEnd();
}

// A tile: the item on its own ground; worn, a check; picked, the accent round it.
static void Draw_CuTile(qwl_rect_t r, int ci, int slot, float e)
{
	const qwl_item_t *it = &qwl_catalog[ci];
	qbool worn = Item_Equipped(it), hot = UI_Hover() == HIT_CUTILE0 + slot;
	float old = PushAlpha(e);
	UI_GrowBeginK(r, slot >= 0 ? UI_HoverKQuick(HIT_CUTILE0 + slot) : 0);   // under the pointer all of it grows a little
	UI_Box(r, hot ? COL_ROW_HOT : COL_ROW);
	Draw_ItemArt(it->kind == QWL_KIND_COVER ? r : RInset(r, r.w * 0.06f), it, 1.0f, hot);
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
	UI_GrowEnd();
}

// CHARACTER, from (x, y), w wide: the warrior on his stage, live, and his
// helmets on cards beside him, each turning slowly; the one he wears lit and
// edged in the accent. Returns its bottom.
static float Draw_CuCharacter(float x, float y, float w, float dt)
{
	qwl_rect_t stage = Rect(x, y, w, WP(600));
	float hero_h = WP(520), foot = stage.y + stage.h - WP(40), cx = stage.x + stage.w * 0.4f;
	float sz = WP(120), gap = WP(12), hx = stage.x + stage.w * 0.68f, hy = stage.y + WP(70);
	qwl_text_t t = TLabel(WP(11), COL_FG_DIM), tl = TLabel(WP(10), COL_FG_DIM);
	int i;
	t.track = 0.3f; tl.track = 0.25f;
	UI_Box(stage, COL_ROW);
	Draw_HeroGlow(cx, foot, hero_h, COL_ACCENT, 1.0f);
	UI_TextAt(hx, hy, t, "HELMET");
	hy += UI_CapHeight(t) + WP(14);
	for (i = 0; i < CU_HELMETS; i++) {
		qwl_rect_t r = Rect(hx, hy + i * (sz + gap), sz, sz);
		float k = UI_HoverK(HIT_CUHELMET0 + i), on = i == cu_helmet ? 1.0f : 0.0f;
		UI_Region(HIT_CUHELMET0 + i, r);
		UI_GrowBegin(HIT_CUHELMET0 + i, r);
		UI_Box(r, k > 0.5f ? COL_ROW_HOT : COL_ROW_TOP);
		UI_Model(r.x + r.w / 2, r.y + r.h - WP(30), r.h - WP(42), cu_helmets[i].preview, (float)UI_AnimTime() * 25 + i * 90, 8, 1.45f,
		         COL_ACCENT, 0.55f + 0.45f * max(k, on), NULL, 1);
		tl.color = on > 0 ? COL_WHITE : COL_FG_DIM;
		UI_TextBox(Rect(r.x, r.y + r.h - WP(20), r.w, 0), tl, HA_CENTER, VA_TOP, cu_helmets[i].label);
		if (on > 0) UI_NineSlice(r, QWL_RADIUS_SOFT, "rim-accent", 1.0f);   // worn
		UI_GrowEnd();
	}
	Draw_Hero(cx, foot, hero_h, COL_ACCENT, &cu_look, 1, Customization_HeroWear(), dt, TabIn(1, 0.1f, 0.5f));
	return stage.y + stage.h;
}

// A catalog kind's collection, from (x, y), w wide: a band a group (its name,
// how many), then its tiles; only what you own. Returns its bottom.
static float Draw_CuGrid(float x, float y, float w)
{
	qwl_kind_t kind = cu_kinds[cu_kind];
	float tw = kind == QWL_KIND_COVER ? WP(120) : WP(104), th = kind == QWL_KIND_COVER ? tw * 4 / 3 : tw, tgap = WP(10);
	int cols = max(1, (int)((w + tgap) / (tw + tgap))), i, g, slot = 0, n = 0;

	for (g = 0; g < cu_group_n[cu_kind]; g++) {
		const qwl_cu_group_t *grp = &cu_groups[cu_kind][g];
		int count = 0, col = 0;
		for (i = 0; i < QWL_CATALOG_COUNT; i++) count += CuShown(&qwl_catalog[i]) && CuInGroup(&qwl_catalog[i], grp);
		if (!count) continue;
		{
			qwl_rect_t band = Rect(x, y, w, WP(38));
			qwl_text_t t = TLabel(WP(11), COL_WHITE), c = TS(F_DISPLAY, WP(12), 0.02f, COL_FG_2);
			t.track = 0.25f;
			UI_Box(band, COL_ROW_TOP);
			UI_TextBox(Rect(band.x + WP(16), band.y, band.w, band.h), t, HA_LEFT, VA_MIDDLE, grp->label);
			UI_TextBox(Rect(band.x, band.y, band.w - WP(16), band.h), c, HA_RIGHT, VA_MIDDLE, count == 1 ? "1 ITEM" : va("%d ITEMS", count));
			y += band.h + WP(10);
		}
		for (i = 0; i < QWL_CATALOG_COUNT; i++) {
			const qwl_item_t *it = &qwl_catalog[i];
			qwl_rect_t r;
			if (!CuShown(it) || !CuInGroup(it, grp)) continue;
			r = Rect(x + col * (tw + tgap), y, tw, th);
			if (r.y + r.h >= BAR_H && r.y <= PAGE_BOTTOM) Draw_CuTile(r, i, slot < CU_TILES ? slot++ : -1, CuIn(n));
			n++;
			if (++col == cols) { col = 0; y += th + tgap; }
		}
		if (col) y += th + tgap;
		y += WP(16);
	}
	if (!n) {
		qwl_text_t t = TLabel(WP(10), COL_FG_DIM);
		t.track = 0.25f;
		UI_Box(Rect(x, y, w, WP(90)), COL_ROW);
		UI_TextBox(Rect(x, y, w, WP(90)), t, HA_CENTER, VA_MIDDLE, "NONE OF THESE YET  -  THE SHOP HAS THEM");
		y += WP(90);
	}
	return y + WP(90);   // and air for the bar along the foot
}

// The tab, from (x0, y0), w wide; returns its bottom. Its foot bar (EQUIP)
// stays put at the foot of the page: Draw_CustomizationBar, after the page.
float Draw_Customization(float x0, float y0, float w, float dt)
{
	float lw = w * 0.2f, gap = WP(36), gx = x0 + lw + gap, gw = w - lw - gap, y = y0, bottom, kinds;
	int i;

	// the kinds
	{
		qwl_text_t h = TLabel(WP(13), COL_WHITE);
		float e, old;
		h.track = 0.12f;
		UI_TextAt(x0, y0 + WP(14), h, "COLLECTION");
		for (i = 0; i < CU_KINDS; i++) {   // the rows' grounds, the picked one's highlight easing over them, then what's on them
			qwl_rect_t row = Rect(x0, y0 + WP(52) + i * WP(60), lw, WP(52));
			e = TabIn(1 + i, 0.04f, 0.5f); old = PushAlpha(e);
			UI_GrowBegin(HIT_CUKIND0 + i, row);
			UI_Box(row, UI_Hover() == HIT_CUKIND0 + i ? COL_ROW_HOT : COL_ROW);
			UI_GrowEnd();
			PopAlpha(old);
		}
		e = TabIn(1 + cu_kind, 0.04f, 0.5f); old = PushAlpha(e);
		Draw_PickedRow(&cu_glide, x0, lw, y0 + WP(52), cu_kind * WP(60), WP(52), HIT_CUKIND0 + cu_kind, dt);
		PopAlpha(old);
		for (i = 0; i < CU_KINDS; i++) {
			e = TabIn(1 + i, 0.04f, 0.5f); old = PushAlpha(e);
			Draw_CuKind(Rect(x0, y0 + WP(52) + i * WP(60), lw, WP(52)), i);
			PopAlpha(old);
		}
		kinds = y0 + WP(52) + CU_KINDS * WP(60);
	}

	// what this kind is (a catalog's: the way to the Shop for more), then it
	{
		qwl_text_t h = THead(WP(24), COL_WHITE);
		h.track = 0.02f;
		UI_TextBox(Rect(gx, y, gw, WP(42)), h, HA_LEFT, VA_MIDDLE, cu_kind_names[cu_kind]);
	}
	if (cu_kind != CU_CHARACTER) UI_Button(HIT_CUSHOP, Rect(gx + gw - WP(220), y, WP(220), WP(42)), BTN_MUTED, "GET MORE IN THE SHOP", 0);
	y += WP(42) + WP(18);
	bottom = cu_kind == CU_CHARACTER ? Draw_CuCharacter(gx, y, gw, dt) : Draw_CuGrid(gx, y, gw);
	return max(kinds, bottom);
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
		qwl_text_t k = TLabel(WP(9), st == QWL_ACT_FAILED ? COL_LOSS : RarityColor(it->rarity, 255)), nm = THead(WP(18), COL_WHITE);
		k.track = 0.3f;
		UI_TextBox(Rect(0, bar.y + WP(18), b.x - WP(28), 0), nm, HA_RIGHT, VA_TOP, it->name);
		UI_TextBox(Rect(0, bar.y + WP(18) + UI_CapHeight(nm) + WP(10), b.x - WP(28), 0), k, HA_RIGHT, VA_TOP,
		           st == QWL_ACT_OK || st == QWL_ACT_FAILED ? msg : UI_Upper(it->tier));
	}
	{
		qbool worn = Item_Equipped(it);
		UI_Button(HIT_CUEQUIP, b, worn ? BTN_MUTED : BTN_PRIMARY, st == QWL_ACT_BUSY ? "ONE MOMENT..." : worn ? "EQUIPPED" : "EQUIP", worn ? 0 : 0.2f);
	}
}

qbool Customization_Click(int id)
{
	if (id >= HIT_CUKIND0 && id <= HIT_CUKIND_LAST) {
		if (cu_kind != id - HIT_CUKIND0) { cu_kind = id - HIT_CUKIND0; cu_sel = -1; cu_t0 = UI_Now(); QWL_API_ActionClear(); }
		UI_Sound(QWL_SND_TICK);
	}
	else if (id >= HIT_CUTILE0 && id <= HIT_CUTILE_LAST) {
		int ci = cu_tile[id - HIT_CUTILE0];
		cu_sel = cu_sel == ci ? -1 : ci;   // again: back to what you wear
		QWL_API_ActionClear();
		UI_Sound(QWL_SND_TICK);
	}
	else if (id == HIT_CUEQUIP) {
		const qwl_item_t *it = Customization_Preview();
		if (!it || !QWL_API_Owns(it->id) || Item_Equipped(it) || QWL_API_Action(NULL, 0) == QWL_ACT_BUSY) return true;
		Item_Equip(it);
		UI_Sound(QWL_SND_CONFIRM);
	}
	else if (id == HIT_CUSHOP) Page_Go(TAB_SHOP);
	else if (id >= HIT_CUHELMET0 && id <= HIT_CUHELMET_LAST) {
		if (cu_helmet != id - HIT_CUHELMET0) { cu_helmet = id - HIT_CUHELMET0; UI_Sound(QWL_SND_TICK); }
	}
	else return false;
	return true;
}

void Customization_Persist(qwl_persist_t *p)
{
	PERSIST(p, cu_kind);
	PERSIST(p, cu_sel);
	PERSIST(p, cu_helmet);
}

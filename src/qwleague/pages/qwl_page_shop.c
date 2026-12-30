/*
QWLeague screen — SHOP: covers, frames and avatars. STORE, its landing page,
shows each kind off and opens it (qwl_page_shop_store.c); each kind's own
page lays all of it out in a grid, the covers' premium ones in a vault over
it. Any of them pressed opens the showroom over the page. What the two files
share: qwl_page_shop.h.
*/

#include "qwl_page_shop.h"

// ---------------------------------------------------------------------------
// drawing — SHOP: every cover, frame and avatar the web shop sells
// (qwl_catalog.h, generated from its tokens), bought with Runes through the
// site's own endpoints. STORE is the landing page: the season's premium
// collection, then a showcase for each kind that opens it. A kind's page: its
// head and tier chips, then its grid (it scrolls). An item pressed opens the
// showroom: your card wearing it, the price and BUY / EQUIP.

#define SHOP_TABS      5
#define SHOP_STORE     0   // the landing page
static const char *const shop_tab_names[SHOP_TABS] = { "STORE", "COVERS", "FRAMES", "AVATARS", "LEGACY" };

static int    shop_tab = SHOP_STORE;
TRANSIENT static int shop_sel = -1;      // catalog index being bought: BUY's confirm and its answer are its (-1: none)
static int    shop_tier = 0;            // a kind's page's chip: 0 ALL, else its tier's index + 1
TRANSIENT static qwl_glide_t shop_tier_glide;   // ...the chips' wash
TRANSIENT static qbool  shop_confirm = false;     // BUY pressed once: the next press spends
static qwl_scroll_t shop_scroll;
TRANSIENT static int    shop_hit_item[SHOP_HITS_MAX];   // region slot -> catalog index
TRANSIENT static float  shop_hover_k[QWL_CATALOG_COUNT];
TRANSIENT static float  shop_clip = 0;           // the grid's top edge: tiles fade out above it
TRANSIENT static int    shop_show = -1;          // catalog index in the showroom (-1: shut; shut on leaving the page)...
TRANSIENT static int    shop_show_ci = -1;       // ...what it draws (kept while it fades out)...
TRANSIENT static float  shop_show_k;             // ...how far in, 0..1

// A cover of `season` in `tier`: the ones an event sells are a set of their own.
static qbool F_CoverOf(const qwl_item_t *it, int season, const char *tier)
{
	return it->kind == QWL_KIND_COVER && it->season == season && !it->event && !strcmp(it->tier, tier);
}

qbool ShopF_Premium(const qwl_item_t *it)   { return F_CoverOf(it, QWL_CATALOG_SEASON, "premium"); }
qbool ShopF_Living(const qwl_item_t *it)    { return F_CoverOf(it, QWL_CATALOG_SEASON, "living"); }
qbool ShopF_Static(const qwl_item_t *it)    { return F_CoverOf(it, QWL_CATALOG_SEASON, "static"); }
static qbool F_Living1(const qwl_item_t *it)   { return F_CoverOf(it, 1, "living"); }
static qbool F_Static1(const qwl_item_t *it)   { return F_CoverOf(it, 1, "static"); }
static qbool F_Event(const qwl_item_t *it)     { return it->kind == QWL_KIND_COVER && it->event; }
qbool ShopF_Legacy(const qwl_item_t *it)    { return it->kind == QWL_KIND_COVER && !it->season; }
// (an earlier season's premium covers have left the shop: only their owners see them, on their profile)
static qbool F_Cover(const qwl_item_t *it)
{
	return it->kind == QWL_KIND_COVER && it->season && (strcmp(it->tier, "premium") || it->season == QWL_CATALOG_SEASON);
}
static qbool F_Frame(const qwl_item_t *it)     { return it->kind == QWL_KIND_FRAME; }
qbool ShopF_NewFrame(const qwl_item_t *it)  { return F_Frame(it) && it->season == QWL_CATALOG_SEASON; }
static qbool F_Frame1(const qwl_item_t *it)    { return F_Frame(it) && it->season == 1; }
qbool ShopF_Avatar(const qwl_item_t *it)    { return it->kind == QWL_KIND_AVATAR; }

static const shop_tier_t tiers_covers[] = { { "SEASON 2 LIVING", ShopF_Living }, { "SEASON 2", ShopF_Static },
                                            { "SEASON 1 LIVING", F_Living1 }, { "SEASON 1", F_Static1 }, { "EVENTS", F_Event } };
static const shop_tier_t tiers_frames[] = { { "SEASON 2", ShopF_NewFrame }, { "SEASON 1", F_Frame1 } };
static const shop_tier_t tiers_avatars[] = { { "AVATARS", ShopF_Avatar } };
static const shop_tier_t tiers_legacy[] = { { "LEGACY", ShopF_Legacy } };

#define TIERS(t) t, (int)(sizeof(t) / sizeof((t)[0]))
const shop_cat_t shop_cats[SHOP_CATS] = {
	{ "PROFILE COVERS", "The art behind your card. Static, living and premium.", "covers",  F_Cover,  1, TIERS(tiers_covers), ShopF_Premium },
	{ "AVATAR FRAMES",  "A ring round your portrait, most of them alive.",       "frames",  F_Frame,  2, TIERS(tiers_frames), NULL },
	{ "AVATARS",        "The face on your card.",                                "avatars", ShopF_Avatar, 3, TIERS(tiers_avatars), NULL },
	{ "LEGACY COVERS",  "The beta-era set, kept for those who were there.",      "covers",  ShopF_Legacy, 4, TIERS(tiers_legacy), NULL },
};
#undef TIERS

static const char *ItemKindLabel(const qwl_item_t *it)
{
	if (it->kind == QWL_KIND_AVATAR) return "AVATAR";
	if (it->kind == QWL_KIND_FRAME) return va("%s FRAME", UI_Upper(it->tier));
	return va("%s COVER", UI_Upper(it->tier));
}

// The page an item is sold on.
static int Shop_TabOf(const qwl_item_t *it)
{
	if (it->kind == QWL_KIND_FRAME) return 2;
	if (it->kind == QWL_KIND_AVATAR) return 3;
	return it->season ? 1 : 4;
}

int Shop_Count(shop_filter_t want, int *owned)
{
	int i, n = 0, o = 0;
	for (i = 0; i < QWL_CATALOG_COUNT; i++) {
		if (!want(&qwl_catalog[i])) continue;
		n++;
		if (QWL_API_Owns(qwl_catalog[i].id)) o++;
	}
	if (owned) *owned = o;
	return n;
}

int Shop_Pick(shop_filter_t want, int *out, int n)
{
	int i, f, got = 0;
	for (f = 0; f < QWL_CATALOG_COUNT && got < n; f++) {
		qbool any = false;
		for (i = 0; i < QWL_CATALOG_COUNT && got < n; i++) {
			if (qwl_catalog[i].featured < f) continue;
			any = true;
			if (qwl_catalog[i].featured == f && want(&qwl_catalog[i])) out[got++] = i;
		}
		if (!any) break;
	}
	for (i = 0; i < QWL_CATALOG_COUNT && got < n; i++) {
		if (qwl_catalog[i].featured < 0 && want(&qwl_catalog[i])) out[got++] = i;
	}
	return got;
}

static void Shop_Tab(int t)
{
	t = (t + SHOP_TABS) % SHOP_TABS;
	if (t != shop_tab) {
		shop_tab = t;
		shop_tier = 0;
		shop_sel = shop_show = -1;
		UI_ScrollReset(&shop_scroll);
		Sound_Play(QWL_SND_TICK);
	}
}

static void Shop_Select(int i)
{
	if (i != shop_sel) {
		shop_sel = i;
		shop_confirm = false;
		QWL_API_ActionClear();
	}
	Sound_Play(QWL_SND_TICK);
}

// Item ci in the showroom (opening it, or stepping to it).
static void Shop_Open(int ci)
{
	shop_show = shop_show_ci = ci;
	Shop_Select(ci);
}

static void Shop_Shut(void)
{
	shop_show = -1;
	shop_confirm = false;
	Sound_Play(QWL_SND_BACK);
}

void Shop_OwnedTag(float x, float y, float s, qbool worn)
{
	qwl_text_t t = TLabel(8.5f * s, worn ? COL_BG : COL_WIN);
	const char *label = worn ? "EQUIPPED" : "OWNED";
	qwl_rect_t tag;
	t.track = 0.14f;
	tag = Rect(x, y, UI_TextWidth(t, label) + 26 * s, 20 * s);
	UI_NineSliceTint(tag, 6 * s, "rr-white", worn ? COL_WIN : COL_BG, 1.0f);
	UI_PicTint(Rect(tag.x + 6 * s, tag.y + 5 * s, 10 * s, 10 * s), "icon-check", worn ? COL_BG : COL_WIN, 1.0f);
	UI_TextAt(tag.x + 20 * s, tag.y + tag.h / 2 - UI_CapHeight(t) / 2, t, label);
}

void Shop_CoverCard(qwl_rect_t r, int ci, qbool live)
{
	float rad = r.w * 16 / 300;   // the covers' baked corner
	UI_Drop(r, r.w * 0.08f, 0.75f);
	UI_NineSlice(r, rad, "rr-surface-grad", 1.0f);   // under the art while it loads
	Draw_ItemArt(r, &qwl_catalog[ci], 1.0f, live);
	UI_NineSlice(r, rad, "rim-dim", 0.35f);
}

// ---------------------------------------------------------------------------
// a kind's page: its head (the kind's name, your Runes, its tiers as chips;
// fixed) over its grid (it scrolls) the page's width, every kind in the same
// tiles, its product on a card. Pressing one opens the showroom.

#define KIND_HEAD_H  64      // the head over the grid: name and Runes...
#define KIND_CHIP_H  30      // ...and the tiers' chips under it
#define CELL_GAP     12
#define ART_STRETCH  1.15f   // how far past its pixels art may be drawn before it shows

float Shop_Native(float px)
{
	return qwl_ui.s > 0 ? px * ART_STRETCH / qwl_ui.s : px;
}

// One tile, the web shop's, the same for every kind: the product as a card
// standing on a stage (a cover on the card itself, a frame or an avatar on a
// plain plate), then its name, what it is, and the price, or IN YOUR
// COLLECTION, or that it isn't for sale now. Owned ones are tagged on the card. The season's premium
// covers are the web's brass tiles: a warm plate, a brass edge. Sizes are the
// web's at its 229 wide tile (SHOP_TILE_W), scaled to this one. Under the
// pointer, PREVIEW under its card: pressing it opens the showroom.
#define SHOP_TILE_W   229.0f
#define SHOP_STAGE_H  350.0f
#define SHOP_META_H   100.0f
#define SHOP_TILE_MIN 168.0f   // a tile's least width (the row's filled exactly)

static void Draw_ShopTileMeta(qwl_rect_t r, float top, const qwl_item_t *it, float s)
{
	float x = r.x + 16 * s, w = r.w - 32 * s, y = top + 16 * s;
	qbool premium = it->featured >= 0;
	qwl_text_t nm = premium ? TS(F_DISPLAY, 12.5f * s, 0.1f, COL_WHITE) : TS(F_DISPLAY, 14 * s, 0.01f, COL_FG);
	qwl_text_t sub = TBody(12 * s, COL_FG_DIM), pr = TS(F_DISPLAY, 16 * s, 0.01f, COL_FG);
	static const char *const kinds[3] = { "Profile covers", "Avatar frames", "Avatars" };
	const char *kind = kinds[it->kind == QWL_KIND_FRAME ? 1 : it->kind == QWL_KIND_AVATAR ? 2 : 0];

	UI_Fill(Rect(r.x, top, r.w, 1), QWL_RGB(QWL_HEX_BORDER, 128));
	UI_TextFit(x, y, nm, w, premium ? UI_Upper(it->name) : it->name);
	y += 22 * s;
	UI_TextFit(x, y, sub, w, va("%s  -  %s", kind, it->season ? va("Season %d", it->season) : "Legacy"));
	y += 26 * s;
	if (QWL_API_Owns(it->id)) {
		UI_TextAt(x, y, TS(F_DISPLAY, 14 * s, 0.01f, COL_WIN), "In your collection");
		return;
	}
	if (!QWL_API_OnSale(it->id)) {
		UI_TextAt(x, y, TS(F_DISPLAY, 14 * s, 0.01f, COL_FG_DIM), "Not for sale");
		return;
	}
	UI_Pic(Rect(x + 2 * s, y - 2 * s, 16 * s * QWL_RUNE_ASPECT, 16 * s), "rune", 1.0f);
	UI_TextAt(x + 22 * s, y, pr, FmtThousands(Shop_Price(it)));
}

// The hint that pressing opens the showroom: a dark chip, the eye and
// PREVIEW, centred on cx with its top at y, at scale s, k how present.
static void Shop_PreviewTag(float cx, float y, float s, float k)
{
	qwl_text_t t = TLabel(8.5f * s, COL_WHITE);
	qwl_rect_t tag;
	float old;
	if (k < 0.01f) return;
	t.track = 0.14f;
	tag = Rect(0, y, UI_TextWidth(t, "PREVIEW") + 32 * s, 20 * s);
	tag.x = cx - tag.w / 2;
	old = PushAlpha(k);
	UI_NineSliceTint(tag, 6 * s, "rr-white", COL_BG, 1.0f);
	UI_NineSliceTint(tag, 6 * s, "rim-white", COL_WHITE, 0.15f);
	UI_PicTint(Rect(tag.x + 8 * s, tag.y + 4 * s, 12 * s, 12 * s), "icon-eye", COL_WHITE, 1.0f);
	UI_TextAt(tag.x + 24 * s, tag.y + tag.h / 2 - UI_CapHeight(t) / 2, t, "PREVIEW");
	PopAlpha(old);
}

static void Draw_ShopCell(qwl_rect_t r, int ci, int slot, float dt)
{
	const qwl_item_t *it = &qwl_catalog[ci];
	qbool hot = slot >= 0 && UI_Hover() == HIT_SHITEM0 + slot;
	qbool premium = it->featured >= 0;
	float s = r.w / SHOP_TILE_W, k, cw = 160 * s, ch = cw * 416 / 308, rad = 12 * s;
	qwl_rect_t stage = Rect(r.x, r.y, r.w, SHOP_STAGE_H * s), card;

	shop_hover_k[ci] = UI_Ease(shop_hover_k[ci], hot ? 1.0f : 0.0f, dt, 14.0f);
	k = shop_hover_k[ci];
	UI_GrowBeginK(r, slot >= 0 ? UI_HoverKQuick(HIT_SHITEM0 + slot) : 0);   // under the pointer all of it grows a little

	// the tile, and the stage across its top (the tile's own corners, cut off at the stage's foot)
	UI_NineSliceTint(r, rad, "rr-white", premium ? COL_PCARD : COL_SURFACE, 1.0f);
	UI_ClipBegin(stage);
	UI_NineSliceTint(r, rad, "rr-white", premium ? COL_PSTAGE : COL_SURFACE_2, premium ? 1.0f : 0.4f);
	if (premium) UI_PicTint(Rect(r.x - r.w * 0.1f, r.y - stage.h * 0.78f, r.w * 1.2f, stage.h * 1.56f), "glow-white", COL_WHITE, 0.06f);
	UI_ClipEnd();

	// the product: the card, standing in the stage's middle
	card = Rect(r.x + (r.w - cw) / 2, stage.y + (stage.h - ch) / 2, cw, ch);
	UI_CardThumb(card, it->kind == QWL_KIND_COVER ? it->id : NULL, it->kind == QWL_KIND_FRAME ? it->id : NULL,
	             it->kind == QWL_KIND_AVATAR ? it->id : NULL);
	if (QWL_API_Owns(it->id)) Shop_OwnedTag(card.x + 6 * s, card.y + 6 * s, s, Item_Equipped(it));
	Shop_PreviewTag(card.x + card.w / 2, card.y + card.h + (stage.y + stage.h - card.y - card.h) / 2 - 10 * s, s, k);
	Draw_ShopTileMeta(r, stage.y + stage.h, it, s);

	if (premium) UI_NineSliceTint(r, rad, "rim-white", COL_BRASS, 0.42f + 0.2f * k);
	else UI_NineSliceTint(r, rad, "rim-white", COL_BORDER, 0.6f);
	if (slot >= 0) UI_Region(HIT_SHITEM0 + slot, r);
	UI_GrowEnd();
}

int Shop_Price(const qwl_item_t *it)
{
	return QWL_API_Price(it->id, it->price);
}

int Shop_Slot(int *slot, int ci)
{
	if (*slot >= SHOP_HITS_MAX) {
		QWL_TableFull("shop tiles (SHOP_HITS_MAX)", SHOP_HITS_MAX);
		return -1;
	}
	shop_hit_item[*slot] = ci;
	return (*slot)++;
}

// The showroom's price, or that you own it, at y in the column col; the action in btn.
static void Show_Buy(qwl_rect_t col, float y, qwl_rect_t btn, const qwl_item_t *it)
{
	qbool owned = QWL_API_Owns(it->id), worn = owned && Item_Equipped(it);
	int runes = QWL_API_Runes(), price = Shop_Price(it);
	char msg[128];
	qwl_act_state_t st = QWL_API_Action(msg, sizeof(msg));

	if (!owned) {
		qwl_text_t pv = THead(26, COL_CREAM), pl = TLabel(8, COL_FG_DIM);
		pl.track = 0.3f;
		UI_Pic(Rect(col.x, y - 3, 22 * QWL_RUNE_ASPECT, 22), "rune", 1.0f);
		UI_TextAt(col.x + 22 * QWL_RUNE_ASPECT + 10, y, pv, FmtThousands(price));
		UI_TextBox(Rect(col.x, y + 6, col.w, 0), pl, HA_RIGHT, VA_TOP, runes >= 0 ? va("YOU HAVE %s", FmtThousands(runes)) : "RUNES");
	}
	else {
		qwl_text_t t = TLabel(11, worn ? COL_ACCENT_HOT : COL_WIN);
		t.track = 0.3f;
		UI_TextAt(col.x, y + 6, t, worn ? "EQUIPPED" : "IN YOUR COLLECTION");
	}
	if (st == QWL_ACT_OK || st == QWL_ACT_FAILED)
		UI_TextBox(Rect(col.x, btn.y + btn.h + 10, col.w, 0), TBody(11, st == QWL_ACT_OK ? COL_WIN : COL_LOSS), HA_CENTER, VA_TOP, msg);
	if (st == QWL_ACT_BUSY) UI_Button(HIT_SHBUY, btn, BTN_MUTED, "ONE MOMENT...", 0);
	else if (!owned && !QWL_API_OnSale(it->id)) UI_ButtonOff(btn, "NOT FOR SALE");
	else if (!owned && runes >= 0 && runes < price) UI_Button(HIT_SHRUNES, btn, BTN_MUTED, "GET MORE RUNES", 0);
	else if (!owned)
		UI_Button(HIT_SHBUY, btn, BTN_PRIMARY, shop_confirm ? va("CONFIRM  -  %s RUNES", FmtThousands(price)) : "BUY",
		          shop_confirm ? 0.45f : 0.2f);
	else if (!worn) UI_Button(HIT_SHEQUIP, btn, BTN_PRIMARY, "EQUIP", 0.2f);
	else UI_Button(HIT_SHEQUIP, btn, BTN_MUTED, "EQUIPPED", 0);
}

// What the showroom says an item is.
static const char *Show_Blurb(const qwl_item_t *it)
{
	if (it->event) return "On sale only while its event is on. Yours for good once you have it.";
	if (it->featured >= 0) return va("Season %d premium. Leaves the shop for good when the season ends.", it->season);
	if (it->kind == QWL_KIND_COVER) return it->animated ? "A living cover: it moves behind your card everywhere it's shown."
	                                                    : "Behind your card on the ladder, in lobbies and on your profile.";
	if (it->kind == QWL_KIND_FRAME) return it->animated ? "Animated, round your portrait wherever your card is shown."
	                                                    : "Round your portrait wherever your card is shown.";
	return "Your face on your card, in lobbies, on the ladder and in chat.";
}

// Up to cap catalog indices passing want into out, in the grid's order: the
// dearest first, else the catalog's; how many.
static int Shop_Order(shop_filter_t want, int *out, int cap)
{
	int n = 0, i, j;
	for (i = 0; i < QWL_CATALOG_COUNT && n < cap; i++) {
		if (!want(&qwl_catalog[i])) continue;
		for (j = n++; j > 0 && qwl_catalog[out[j - 1]].price < qwl_catalog[i].price; j--) out[j] = out[j - 1];
		out[j] = i;
	}
	return n;
}

// A tier of the grid from at's top left, at.w wide: its title (none: NULL),
// then a cell for every item that passes `want`, wrapped into rows. Returns
// the height used.
static float Draw_ShopTier(qwl_rect_t at, const char *title, shop_filter_t want, int *slot, float dt)
{
	int idx[QWL_CATALOG_COUNT], n, cols, i, row;
	float x = at.x, y = at.y, w = at.w, cw, ch, y0 = y;

	n = Shop_Order(want, idx, QWL_CATALOG_COUNT);
	if (!n) return 0;
	cols = max(1, (int)((w + CELL_GAP) / (SHOP_TILE_MIN + CELL_GAP)));
	cw = (w - CELL_GAP * (cols - 1)) / cols;   // fill the row exactly
	ch = cw * (SHOP_STAGE_H + SHOP_META_H) / SHOP_TILE_W;
	if (title) {
		float a = Clamp01((y + SECTION_TITLE_H - shop_clip) / 20), old = PushAlpha(a);
		Draw_SectionTitle(x, y, w, SECTION_TITLE_H, title, NULL);
		PopAlpha(old);
		y += SECTION_TITLE_H + 8;
	}
	for (row = 0; row * cols < n; row++) {
		for (i = row * cols; i < n && i < (row + 1) * cols; i++) {
			float cy = y, e, old;
			if (cy + ch < shop_clip - 30 || cy > PAGE_BOTTOM) continue;
			e = HeaderIn(4 + min(i, 18), 0.02f, 0.45f);
			old = PushAlpha(e);
			Draw_ShopCell(Rect(x + (i % cols) * (cw + CELL_GAP), cy + 14 * (1 - e), cw, ch), idx[i], Shop_Slot(slot, idx[i]), dt);
			PopAlpha(old);
		}
		y += ch + CELL_GAP;
	}
	return (y - y0) + 18;
}

// The covers page's top: the season's premium covers in a vault of their
// own: a warm plate in a double brass frame, a gem at each inner corner, the
// covers on lit plinths across it, each its name and price under it. All of it alive, each piece on its own clock (shuffled
// phases, lengths that don't divide, a fresh pick every time round, so
// nothing moves in step and no loop shows): brass dust rising, two pools of
// light drifting, the cards floating, a light running down one now and then,
// a glint on a gem or a card's edge. Hovered, a card lifts, lit, and plays;
// bought from its button under it, or pressed, opened in the showroom.
// Returns the height used.
#define VAULT_H      300
#define VAULT_PAD    26
#define VAULT_CARD_W 128.0f
#define VAULT_GAP    40
#define VAULT_FOOT   58     // under a card: its name, and its price or button
#define VAULT_MAX    SHOP_VAULT_MAX
#define VAULT_DUST   28
#define VAULT_INSET  7      // the inner frame, in from the outer
#define VAULT_SKIP   0.3f   // a glint's or a light's round: this many of them pass with nothing

TRANSIENT static int shop_vault[VAULT_MAX];   // the vault's covers, this frame (catalog indices)...
TRANSIENT static int shop_vault_n;            // ...how many

// A thing that happens now and then on its own clock: its slot `id`, every
// `every` seconds or so (each time round a fresh length, some times skipped),
// lasting `len`. Its progress 0..1 while it's on, else -1. How far along its
// round (0..1) and the round's number come back in *n for a fresh pick.
static float Vault_Now(int id, float every, float len, int *n)
{
	double t = UI_AnimTime() + 37.0 * Hash01(id * 11 + 3);
	float period = every * (0.75f + 0.5f * Hash01(id * 5 + 1));
	double u = t / period;
	float at;
	*n = (int)floor(u);
	if (Hash01(*n * 31 + id * 7) < VAULT_SKIP) return -1;   // this time round, nothing
	at = (float)(u - *n) * period - Hash01(*n * 13 + id) * (period - len);
	return at >= 0 && at < len ? at / len : -1;
}

// A glint: a star flaring and gone, at (x, y), size d, at progress u (0..1).
static void Vault_Glint(float x, float y, float d, float u)
{
	float a = sinf(u * (float)M_PI);
	d *= 0.6f + 0.4f * a;
	UI_PicTint(Rect(x - d / 2, y - d / 2, d, d), "fuse-flare", COL_EMBER_CORE, a * 0.9f);
}

// The backdrop's facets: the match report head's (Draw_FacetBand), in brass
// and large, coming in from each end of r and fading out toward its middle,
// lighting in waves as they cross; edge to edge, its corners (rad round)
// followed in thin slices, a clip being square.
#define VAULT_POLY_W 0.42f   // each end's facets: this much of the plate across...
#define VAULT_POLY_A 0.2f    // ...this strong at the end
#define VAULT_SLICES 4       // each rounded corner's slices

static void Vault_FacetsIn(qwl_rect_t r, qwl_rect_t clip)
{
	float fw = r.w * VAULT_POLY_W, tile = r.h / FacetArt(0, 0, 1).h;   // (a tile as tall as the plate: large facets)
	UI_ClipBegin(clip);
	Draw_FacetBand(Rect(r.x, r.y, fw, r.h), COL_BRASS, VAULT_POLY_A, 1, tile);
	Draw_FacetBand(Rect(r.x + r.w - fw, r.y, fw, r.h), COL_BRASS, VAULT_POLY_A, -1, tile);
	UI_ClipEnd();
}

void Shop_Facets(qwl_rect_t r, float rad)
{
	float sh = rad / VAULT_SLICES;
	int i;
	Vault_FacetsIn(r, Rect(r.x, r.y + rad, r.w, r.h - 2 * rad));
	for (i = 0; i < VAULT_SLICES; i++) {   // each slice in as far as the corner's curve at its outer edge
		float dy = rad - i * sh, in = rad - sqrtf(max(0.0f, rad * rad - dy * dy));
		Vault_FacetsIn(r, Rect(r.x + in, r.y + i * sh, r.w - 2 * in, sh));
		Vault_FacetsIn(r, Rect(r.x + in, r.y + r.h - (i + 1) * sh, r.w - 2 * in, sh));
	}
}

// The plate and its frame, the light pools, the facets, the dust.
static void Vault_Plate(qwl_rect_t r)
{
	double t = UI_AnimTime();
	qwl_rect_t in = RInset(r, VAULT_INSET);
	float gx[2], gy[2];
	int i, n;

	UI_Drop(r, 28, 0.65f);
	UI_NineSliceTint(r, 16, "rr-white", COL_PCARD, 1.0f);
	Shop_Facets(r, 16);
	UI_ClipBegin(r);
	UI_BlendAdd();
	gx[0] = r.x + r.w * (0.62f + 0.1f * (float)sin(t / 7.3));
	gy[0] = r.y + r.h * (0.4f + 0.15f * (float)sin(t / 5.1 + 1.7));
	gx[1] = r.x + r.w * (0.2f + 0.08f * (float)sin(t / 9.7 + 4.1));
	gy[1] = r.y + r.h * (0.7f + 0.12f * (float)sin(t / 6.3 + 0.6));
	UI_PicTint(Rect(gx[0] - r.w * 0.4f, gy[0] - r.h, r.w * 0.8f, r.h * 2), "glow-white", COL_BRASS, 0.1f);
	UI_PicTint(Rect(gx[1] - r.w * 0.3f, gy[1] - r.h * 0.9f, r.w * 0.6f, r.h * 1.8f), "glow-white", COL_EMBER_HALO, 0.07f);
	for (i = 0; i < VAULT_DUST; i++) {   // brass dust, rising and drifting
		float life = 3.0f + 2.5f * Hash01(i * 7 + 1);
		double u = (t + 19.0 * Hash01(i * 13 + 5)) / life;
		float k, x, y, sz, a;
		n = (int)floor(u);
		k = (float)(u - n);
		x = r.x + 12 + (r.w - 24) * Hash01(i * 977 + n * 131) + 10 * (float)sin(k * 3 + 6.28f * Hash01(n + i));
		y = r.y + r.h * (0.35f + 0.65f * Hash01(i * 31 + n * 17)) - (18 + 30 * Hash01(i + n * 3)) * k;
		sz = 1.0f + 1.6f * Hash01(i * 3 + n * 7);
		a = sinf(k * (float)M_PI) * (0.25f + 0.35f * Hash01(n * 5 + i));
		UI_PicTint(Rect(x - 3 * sz, y - 3 * sz, 6 * sz, 6 * sz), "glow-white", ColorMix(COL_BRASS, COL_EMBER_CORE, Hash01(i + n)),
		           a * 0.5f);
		UI_PicTint(Rect(x - sz / 2, y - sz / 2, sz, sz), "glow-white", COL_EMBER_CORE, a);
	}
	UI_BlendNormal();
	UI_ClipEnd();

	UI_NineSliceTint(r, 16, "rim-white", COL_BRASS, 0.6f);
	UI_NineSliceTint(in, 11, "rim-white", COL_BRASS, 0.2f);
	for (i = 0; i < 4; i++) {   // the gems, each its own glint now and then
		float cx = i % 2 ? in.x + in.w - 10 : in.x + 10, cy = i / 2 ? in.y + in.h - 10 : in.y + 10, u = Vault_Now(100 + i, 9, 0.7f, &n);
		UI_PicTint(Rect(cx - 9, cy - 9, 18, 18), "glow-white", COL_BRASS, 0.35f);
		UI_PicTint(Rect(cx - 3.5f, cy - 3.5f, 7, 7), "diamond", COL_BRASS, 1.0f);
		if (u >= 0) { UI_BlendAdd(); Vault_Glint(cx, cy, 30, u); UI_BlendNormal(); }
	}
}

// One cover on its plinth: a beam of light behind it breathing, a pool under
// it, the card floating; now and then a light running down it, or a glint on
// its edge. Under the plinth its name, then its price; hovered (or while its
// buying is under way) the price becomes its button: BUY, then CONFIRM; EQUIP
// once it's yours.
static void Vault_Button(qwl_rect_t b, int v, const qwl_item_t *it, qbool sel)
{
	qbool owned = QWL_API_Owns(it->id);
	int runes = QWL_API_Runes();
	qwl_act_state_t st = QWL_API_Action(NULL, 0);

	if (sel && st == QWL_ACT_BUSY) UI_Button(HIT_SHVAULT0 + v, b, BTN_MUTED, "ONE MOMENT...", 0);
	else if (owned) UI_Button(HIT_SHVAULT0 + v, b, Item_Equipped(it) ? BTN_MUTED : BTN_PRIMARY, Item_Equipped(it) ? "EQUIPPED" : "EQUIP",
	                          0.2f);
	else if (!QWL_API_OnSale(it->id)) UI_ButtonOff(b, "NOT FOR SALE");
	else if (runes >= 0 && runes < Shop_Price(it)) UI_Button(HIT_SHVAULT0 + v, b, BTN_MUTED, "GET RUNES", 0);
	else if (sel && shop_confirm) UI_Button(HIT_SHVAULT0 + v, b, BTN_PRIMARY, "CONFIRM", 0.45f);
	else UI_Button(HIT_SHVAULT0 + v, b, BTN_PRIMARY, "BUY", 0.2f);
}

static void Vault_Foot(qwl_rect_t card, float foot, int v, const qwl_item_t *it, qbool hot)
{
	float cx = card.x + card.w / 2;
	qbool sel = shop_vault[v] == shop_sel;
	char msg[128];
	qwl_act_state_t st = QWL_API_Action(msg, sizeof(msg));
	qwl_text_t nm = TS(F_DISPLAY, 10.5f, 0.16f, COL_WHITE), pr = TS(F_DISPLAY, 13, 0.01f, COL_CREAM);
	qwl_rect_t b = Rect(cx - card.w * 0.42f, foot + 28, card.w * 0.84f, 24);

	if (sel && (st == QWL_ACT_OK || st == QWL_ACT_FAILED))
		UI_TextBox(Rect(cx - card.w, foot + 12, card.w * 2, 0), TBody(10.5f, st == QWL_ACT_OK ? COL_WIN : COL_LOSS), HA_CENTER, VA_TOP,
		           msg);
	else UI_TextBox(Rect(cx - card.w, foot + 12, card.w * 2, 0), nm, HA_CENTER, VA_TOP, UI_Upper(it->name));
	if (hot || UI_Hover() == HIT_SHVAULT0 + v || (sel && (shop_confirm || st == QWL_ACT_BUSY))) {
		Vault_Button(b, v, it, sel);
		return;
	}
	if (QWL_API_Owns(it->id)) {
		qwl_text_t o = TLabel(8, COL_WIN);
		o.track = 0.25f;
		UI_TextBox(Rect(cx - card.w, foot + 34, card.w * 2, 0), o, HA_CENTER, VA_TOP, Item_Equipped(it) ? "EQUIPPED" : "OWNED");
	}
	else {
		const char *p = FmtThousands(Shop_Price(it));
		float rh = 13, w = rh * QWL_RUNE_ASPECT + 5 + UI_TextWidth(pr, p);
		UI_Pic(Rect(cx - w / 2, foot + 34 + UI_CapHeight(pr) / 2 - rh / 2, rh * QWL_RUNE_ASPECT, rh), "rune", 1.0f);
		UI_TextAt(cx - w / 2 + rh * QWL_RUNE_ASPECT + 5, foot + 34, pr, p);
	}
}

static void Vault_Card(qwl_rect_t card, int v, int slot, float dt)
{
	int ci = shop_vault[v], n;
	const qwl_item_t *it = &qwl_catalog[ci];
	qbool hot = slot >= 0 && (UI_Hover() == HIT_SHITEM0 + slot || UI_Hover() == HIT_SHVAULT0 + v);
	double t = UI_AnimTime();
	float k, rad = card.w * 16 / 300, cx = card.x + card.w / 2, foot = card.y + card.h + 10, u;
	float bob = 2.5f * (float)sin(t * (0.8 + 0.3 * Hash01(ci * 3)) + 6.28 * Hash01(ci * 7 + 2));
	float breath = 0.5f + 0.5f * (float)sin(t * (0.6 + 0.25 * Hash01(ci * 5)) + 6.28 * Hash01(ci * 11 + 4));

	shop_hover_k[ci] = UI_Ease(shop_hover_k[ci], hot ? 1.0f : 0.0f, dt, 12.0f);
	k = shop_hover_k[ci];

	// the plinth: a beam up behind, a pool on the floor, a brass edge
	UI_BlendAdd();
	UI_PicTint(Rect(cx - card.w * 0.55f, card.y - 30, card.w * 1.1f, card.h + 50), "glow-white", COL_BRASS,
	           0.06f + 0.05f * breath + 0.12f * k);
	UI_PicTint(Rect(cx - card.w * 0.8f, foot - 10, card.w * 1.6f, 20), "glow-white", COL_EMBER_AMBER, 0.18f + 0.1f * breath + 0.2f * k);
	UI_BlendNormal();
	UI_PicTint(Rect(cx - card.w * 0.62f, foot, card.w * 1.24f, 1.5f), "line-fade", COL_BRASS, 0.75f);
	if (slot >= 0) UI_Region(HIT_SHITEM0 + slot, Rect(card.x - 6, card.y - 6, card.w + 12, foot + VAULT_FOOT - card.y + 6));

	card.y += bob - 7 * k;
	Shop_CoverCard(card, ci, k > 0.5f);
	UI_BlendAdd();
	if ((u = Vault_Now(200 + ci, 7, 0.9f, &n)) >= 0) {   // a light running down it
		float e = u * u * (3 - 2 * u), sh = card.h * 0.5f;
		UI_PicRoundedTintAt(card, Rect(card.x - 4, card.y - sh + e * (card.h + sh), card.w + 8, sh), "glow-white", COL_EMBER_CORE, rad,
		                    0.22f * sinf(u * (float)M_PI));
	}
	if ((u = Vault_Now(300 + ci, 6, 0.6f, &n)) >= 0) {   // a glint on its edge, somewhere new each time
		float p = Hash01(n * 19 + ci);
		Vault_Glint(Hash01(n * 7 + ci) < 0.5f ? card.x + 1 : card.x + card.w - 1, card.y + card.h * (0.1f + 0.8f * p), 28, u);
	}
	UI_BlendNormal();
	if (QWL_API_Owns(it->id)) Shop_OwnedTag(card.x + 6, card.y + 6, 0.7f, Item_Equipped(it));
	Shop_PreviewTag(cx, card.y + card.h - 22, 0.8f, k);
	Vault_Foot(card, foot, v, it, hot);
}

static float Draw_ShopBand(qwl_rect_t at, shop_filter_t want, int *slot, float dt)
{
	float x = at.x, y = at.y, w = at.w;
	int n = Shop_Pick(want, shop_vault, VAULT_MAX), i;
	float e = HeaderIn(3, 0.05f, 0.5f), old, cw, ch, gap, x0;
	qwl_rect_t r, cards;

	shop_vault_n = n;
	if (n <= 0) return 0;
	r = Rect(x, y + 16 * (1 - e), w, VAULT_H);
	cards = RInset(r, VAULT_PAD);
	ch = cards.h - VAULT_FOOT - 18;
	cw = min(VAULT_CARD_W, ch * 308 / 416);
	ch = cw * 416 / 308;
	gap = n > 1 ? min((float)VAULT_GAP, (cards.w - n * cw) / (n - 1)) : 0;
	x0 = cards.x + (cards.w - (n * cw + (n - 1) * gap)) / 2;

	old = PushAlpha(e);
	Vault_Plate(r);
	for (i = 0; i < n; i++)
		Vault_Card(Rect(x0 + i * (cw + gap), cards.y + 10, cw, ch), i, Shop_Slot(slot, shop_vault[i]), dt);
	PopAlpha(old);
	return VAULT_H + 22;
}

// The grid: the band (if the kind has one), then every tier under its title;
// a chip picked, its tier alone.
static float Draw_ShopGrid(float x, float y, float w, int *slot, float dt)
{
	const shop_cat_t *cat = &shop_cats[shop_tab - 1];
	float h;
	int t;

	if (shop_tier > 0 && shop_tier <= cat->ntiers)
		return Draw_ShopTier(Rect(x, y, w, 0), NULL, cat->tiers[shop_tier - 1].want, slot, dt);
	h = cat->band ? Draw_ShopBand(Rect(x, y, w, 0), cat->band, slot, dt) : 0;
	for (t = 0; t < cat->ntiers; t++)
		h += Draw_ShopTier(Rect(x, y + h, w, 0), cat->ntiers > 1 ? cat->tiers[t].label : NULL, cat->tiers[t].want, slot, dt);
	return h;
}

// The head over the grid (fixed): the kind's name, how many and how many
// you own; your Runes on the right; the tiers' chips under (with more than one).
static void Draw_ShopHead(float x, float y, float w, float dt)
{
	const shop_cat_t *cat = &shop_cats[shop_tab - 1];
	const char *labels[SHOP_TIERS_MAX + 1];
	int owned, n = Shop_Count(cat->want, &owned), i;
	qwl_text_t title = THead(28, COL_WHITE), sub = TBody(12, COL_FG_DIM);

	title.track = 0.02f;
	UI_TextAt(x, y + 6, title, cat->title);
	UI_TextAt(x, y + 6 + UI_CapHeight(title) + 12, sub, va("%d %s  -  you own %d", n, cat->unit, owned));
	Shop_Wallet(x + w, y);
	if (cat->ntiers < 2) return;
	labels[0] = "ALL";
	for (i = 0; i < cat->ntiers; i++) labels[i + 1] = cat->tiers[i].label;
	UI_Chips(x, y + KIND_HEAD_H, KIND_CHIP_H, 10.5f, labels, cat->ntiers + 1, shop_tier, HIT_SHTIER0, 0, &shop_tier_glide, dt);
}

// A kind's page: the head (fixed), the grid under it (scrolls). Returns the grid's height.
static float Draw_ShopKind(float x, float top, float w, int *slot, float dt)
{
	const shop_cat_t *cat = &shop_cats[shop_tab - 1];
	float gy = top + KIND_HEAD_H + (cat->ntiers > 1 ? KIND_CHIP_H + 18 : 0), h, old, e = HeaderIn(2, 0.06f, 0.5f);

	old = PushAlpha(e);
	Draw_ShopHead(x, top, w, dt);
	PopAlpha(old);

	shop_clip = gy;
	UI_ClipBegin(Rect(x - 24, gy - 4, w + 48, PAGE_BOTTOM - (gy - 4)));
	h = Draw_ShopGrid(x, gy + 6 - shop_scroll.pos, w, slot, dt);
	UI_ClipEnd();
	shop_scroll.max = max(0.0f, h - (PAGE_BOTTOM - gy) + 20);
	return h;
}

// ---------------------------------------------------------------------------
// the showroom: an item pressed (a tile, a vault cover, the landing page's)
// opens over the page in the client's dialog, the web's "try it on": on a lit
// stage your own card wearing it, beside it the thing itself as big as its art
// goes; the season's premium in the vault's brass. What it is, its price and
// BUY / EQUIP on the right. The arrows (and the arrow keys) step through the
// page it's sold on, in its grid's order; ESC, the cross or a click outside
// shut it.

#define SHOW_CARD_W  WP(308)   // the cards on the stage: the web's profile card
#define SHOW_CARD_H  WP(416)
#define SHOW_PAD     WP(30)    // the stage's inside
#define SHOW_GAP     WP(40)    // between your card and the item
#define SHOW_LABEL_H WP(40)    // under each card: what it is
#define SHOW_COL_W   WP(300)   // the right column...
#define SHOW_COL_GAP WP(40)    // ...in from the stage
#define SHOW_ARROW   WP(52)    // the step buttons beside the dialog
#define SHOW_BTN_H   46        // BUY / EQUIP (Show_Buy's sizes are raw units)...
#define SHOW_PRICE_H 50        // ...the price row over it...
#define SHOW_ANSWER_H WP(34)   // ...and the buy's answer under it
#define SHOW_STAGE_W (2 * SHOW_PAD + 2 * SHOW_CARD_W + SHOW_GAP)

// The items the showroom steps through: item ci's page in its grid's order
// (the vault's first, then each tier, or only the chip picked while that page
// is up), their catalog indices into out (QWL_CATALOG_COUNT of room); how many.
static int Show_List(int ci, int *out)
{
	int page = Shop_TabOf(&qwl_catalog[ci]), n = 0, t;
	const shop_cat_t *cat = &shop_cats[page - 1];
	int only = page == shop_tab ? shop_tier - 1 : -1;   // the chip picked's tier (-1: all of them)
	if (cat->band && only < 0) n = Shop_Pick(cat->band, out, VAULT_MAX);
	for (t = 0; t < cat->ntiers; t++) {
		if (only >= 0 && only != t) continue;
		n += Shop_Order(cat->tiers[t].want, out + n, QWL_CATALOG_COUNT - n);
	}
	return n;
}

// Where ci is in list (n long); -1: not there.
static int Show_Index(const int *list, int n, int ci)
{
	int i;
	for (i = 0; i < n; i++) if (list[i] == ci) return i;
	return -1;
}

// The showroom's item `dir` along its list (-1 back, 1 on, round its ends).
static void Show_Step(int dir)
{
	int list[QWL_CATALOG_COUNT], n, i;
	if (shop_show < 0) return;
	n = Show_List(shop_show, list);
	i = Show_Index(list, n, shop_show);
	if (n > 1 && i >= 0) Shop_Open(list[(i + dir + n) % n]);
}

// The item itself in r (a card's size): a cover as its card, a frame or a
// portrait as big as its art goes, in the middle. Premium: a light runs down
// it now and then.
static void Show_Item(qwl_rect_t r, int ci)
{
	const qwl_item_t *it = &qwl_catalog[ci];
	float d;
	int n;
	if (it->kind == QWL_KIND_COVER) {
		float u = it->featured >= 0 ? Vault_Now(400 + ci, 6, 1.1f, &n) : -1;
		Shop_CoverCard(r, ci, true);
		if (u >= 0) {
			float e = u * u * (3 - 2 * u), sh = r.h * 0.5f;
			UI_BlendAdd();
			UI_PicRoundedTintAt(r, Rect(r.x - 4, r.y - sh + e * (r.h + sh), r.w + 8, sh), "glow-white", COL_EMBER_CORE, r.w * 16 / 300,
			                    0.2f * sinf(u * (float)M_PI));
			UI_BlendNormal();
		}
		return;
	}
	if (it->kind == QWL_KIND_FRAME) {
		d = min(r.w, Shop_Native(ART_FRAME));
		Draw_ItemArt(RCentered(r, d, d), it, 1.0f, true);
		return;
	}
	d = min(r.w * 0.8f, Shop_Native(ART_AVATAR));
	UI_Circle(r.x + r.w / 2, r.y + r.h / 2, d / 2 + 3, COL_RULE_STRONG);
	UI_Avatar(RCentered(r, d, d), it->id, 1.0f);
}

// The stage, r: a dark plate lit in the item's tone (premium: the vault's warm
// plate and brass facets), a pool of light breathing along its floor; your
// card wearing the item on the left, the item on the right, each named under it.
static void Show_Stage(qwl_rect_t r, int ci, color_t tone)
{
	const qwl_item_t *it = &qwl_catalog[ci];
	const qwl_me_t *me = Me_Now();
	static const char *const what[3] = { "THE COVER", "THE FRAME", "THE PORTRAIT" };
	float rad = WP(14), breath = 0.5f + 0.5f * (float)sin(UI_AnimTime() * 0.9);
	float y = r.y + SHOW_PAD, floor = y + SHOW_CARD_H;
	qwl_rect_t you = Rect(r.x + SHOW_PAD, y, SHOW_CARD_W, SHOW_CARD_H), item = ROffset(you, SHOW_CARD_W + SHOW_GAP, 0);
	qwl_text_t lt = TLabel(WP(9), COL_FG_DIM);
	qwl_card_t c;

	UI_NineSliceTint(r, rad, "rr-white", it->featured >= 0 ? COL_PCARD : COL_WELL, 1.0f);
	if (it->featured >= 0) Shop_Facets(r, rad);
	UI_ClipBegin(r);
	UI_BlendAdd();
	UI_PicTint(Rect(r.x - r.w * 0.1f, r.y - r.h * 0.5f, r.w * 1.2f, r.h * 1.3f), "glow-white", tone, 0.07f + 0.03f * breath);
	UI_PicTint(Rect(r.x + r.w * 0.05f, floor - WP(18), r.w * 0.9f, WP(36)), "glow-white", tone, 0.16f + 0.08f * breath);
	UI_BlendNormal();
	UI_ClipEnd();
	UI_PicTint(Rect(r.x + r.w * 0.06f, floor + WP(8), r.w * 0.88f, 1.5f), "line-fade", tone, 0.6f);
	UI_NineSliceTint(r, rad, "rim-white", it->featured >= 0 ? COL_BRASS : COL_BORDER, 0.5f);

	c.name = me->username; c.avatar = me->avatar_id; c.cover = me->cover_id; c.frame = me->frame_id; c.online = true;
	if (it->kind == QWL_KIND_COVER) c.cover = it->id;
	else if (it->kind == QWL_KIND_FRAME) c.frame = it->id;
	else c.avatar = it->id;
	UI_Drop(you, you.w * 0.08f, 0.75f);
	UI_ProfileCard(you, &c);
	Show_Item(item, ci);

	lt.track = 0.3f;
	UI_TextBox(Rect(you.x, floor + WP(22), you.w, 0), lt, HA_CENTER, VA_TOP, "ON YOUR CARD");
	UI_TextBox(Rect(item.x, floor + WP(22), item.w, 0), lt, HA_CENTER, VA_TOP,
	           what[it->kind == QWL_KIND_FRAME ? 1 : it->kind == QWL_KIND_AVATAR ? 2 : 0]);
}

// The right column: what the item is, how it's shown, where it stands in its
// list (at of n; at -1: not in it); at its foot the price (or that it's
// yours) and BUY / EQUIP, room left under it for the buy's answer.
static void Show_Info(qwl_rect_t col, int ci, int at, int n)
{
	const qwl_item_t *it = &qwl_catalog[ci];
	qwl_text_t body = TBody(WP(15), COL_FG_2), note = TBody(WP(13), COL_FG_DIM), pos = TLabel(WP(9), COL_FG_DIM);
	qwl_rect_t btn = Rect(col.x, col.y + col.h - SHOW_BTN_H - SHOW_ANSWER_H, col.w, SHOW_BTN_H);
	const char *how = it->kind == QWL_KIND_COVER ? "Shown on your own card: your portrait and name, this cover behind them."
	                : it->kind == QWL_KIND_FRAME ? "Shown on your own card: your portrait and name, this frame round them."
	                                             : "Shown on your own card: this portrait, with your cover, frame and name.";
	float y = col.y + WP(10);

	y += UI_Paragraph(col.x, y, body, col.w, WP(23), Show_Blurb(it)) + WP(16);
	UI_Paragraph(col.x, y, note, col.w, WP(20), how);
	pos.track = 0.3f;
	if (n > 1 && at >= 0) UI_TextBox(Rect(col.x, btn.y - SHOW_PRICE_H - WP(38), col.w, 0), pos, HA_LEFT, VA_TOP, va("%d OF %d", at + 1, n));
	Show_Buy(col, btn.y - SHOW_PRICE_H, btn, it);
}

// The step buttons, round, either side of the dialog's card, lit under the pointer.
static void Show_Arrows(qwl_rect_t card)
{
	int k;
	for (k = 0; k < 2; k++) {
		int id = k ? HIT_SHNEXT : HIT_SHPREV;
		qbool hot = UI_Hover() == id;
		float cx = k ? card.x + card.w + WP(28) + SHOW_ARROW / 2 : card.x - WP(28) - SHOW_ARROW / 2, cy = card.y + card.h / 2;
		qwl_rect_t b = Rect(cx - SHOW_ARROW / 2, cy - SHOW_ARROW / 2, SHOW_ARROW, SHOW_ARROW);
		UI_Circle(cx, cy, SHOW_ARROW / 2 + 1, hot ? COL_FG_DIM : COL_RULE_STRONG);
		UI_Circle(cx, cy, SHOW_ARROW / 2, hot ? COL_SURFACE_3 : COL_SURFACE);
		UI_PicTint(RCentered(b, WP(18), WP(18)), k ? "icon-chevron" : "icon-chevron-left", hot ? COL_WHITE : COL_FG_2, 1.0f);
		UI_Region(id, b);
	}
}

// The page's overlay: the showroom, easing in and out.
static void Shop_Overlay(float dt)
{
	int list[QWL_CATALOG_COUNT], n, at, ci = shop_show_ci;
	const qwl_item_t *it;
	qwl_dialog_t d;
	qwl_rect_t room;
	color_t tone;

	shop_show_k = UI_Ease(shop_show_k, shop_show >= 0 ? 1.0f : 0.0f, dt, 12.0f);
	if (shop_show_k < 0.01f || ci < 0 || ci >= QWL_CATALOG_COUNT) return;
	it = &qwl_catalog[ci];
	tone = it->featured >= 0 ? COL_BRASS : RarityColor(it->rarity, 255);
	n = Show_List(ci, list);
	at = Show_Index(list, n, ci);
	memset(&d, 0, sizeof(d));
	d.w = 2 * DIALOG_PAD + SHOW_STAGE_W + SHOW_COL_GAP + SHOW_COL_W;
	d.h = 2 * SHOW_PAD + SHOW_CARD_H + SHOW_LABEL_H;
	d.kicker = va("%s  -  %s", it->featured >= 0 ? va("SEASON %d PREMIUM", it->season) : RarityName(it->rarity), ItemKindLabel(it));
	d.title = UI_Upper(it->name);
	d.tone = tone;
	d.shade = HIT_SHOUT;
	d.close = HIT_SHCLOSE;
	room = Dialog_Begin(&d, EaseOutCubic(shop_show_k));
	Show_Stage(Rect(room.x, room.y, SHOW_STAGE_W, room.h), ci, tone);
	Show_Info(Rect(room.x + room.w - SHOW_COL_W, room.y, SHOW_COL_W, room.h), ci, at, n);
	if (n > 1) Show_Arrows(Dialog_Card());
	Dialog_End();
}

// ---------------------------------------------------------------------------
// your Runes

// Your Runes: a dark chip, the rune in the web's ember treatment (RuneEmber,
// the account menu's): a halo breathing round it, spilling past the chip, and
// embers trickling up off it; its warm light inside the chip, which carries a
// faint amber edge; the balance in cream. Each ember slot lives its own
// length on its own offset and starts somewhere new every time round, so
// nothing moves in step and no loop shows. Right-aligned at (right, y);
// returns the height used.
#define WALLET_H     48
#define WALLET_RUNE  30.0f   // the rune's height (the web's is 20: its motion scaled by this / 20)
#define WALLET_EMBERS 6
float Shop_Wallet(float right, float y)
{
	int runes = QWL_API_Runes(), i;
	double t = UI_Now();
	qwl_text_t num = TS(F_DISPLAY, 20, 0.01f, runes >= 0 ? COL_CREAM : COL_FG_DIM);
	const char *bal = runes >= 0 ? FmtThousands(runes) : "-";
	float rw = WALLET_RUNE * QWL_RUNE_ASPECT, w = 16 + rw + 12 + UI_TextWidth(num, bal) + 20, sc = WALLET_RUNE / 20;
	qwl_rect_t r = Rect(right - w, y, w, WALLET_H);
	float cx = r.x + 16 + rw / 2, cy = r.y + WALLET_H / 2, breath = (float)sin(t * 2.1), hs = WALLET_RUNE * 3.4f * (1 + 0.04f * breath);

	UI_NineSlice(r, 10, "rr-button-dark", 1.0f);
	UI_ClipBegin(r);   // the rune's light inside the chip, from its left
	UI_PicTint(Rect(cx - 80, r.y - 30, 160, r.h + 60), "glow-white", COL_EMBER_HALO, 0.2f + 0.04f * breath);
	UI_ClipEnd();
	UI_NineSliceTint(r, 10, "rim-white", COL_EMBER_AMBER, 0.2f);
	UI_PicTint(Rect(cx - hs / 2, cy - hs / 2, hs, hs), "glow-white", COL_EMBER_HALO, 0.24f + 0.05f * breath);
	for (i = 0; i < WALLET_EMBERS; i++) {
		float life = 1.0f + 0.8f * Hash01(i * 7 + 1);
		double u = (t + 5.0f * Hash01(i * 13 + 5)) / life;
		int n = (int)floor(u), seed = i * 977 + n * 131;
		float k = (float)(u - n), age = k * life;
		float ex = cx + (Hash01(seed) - 0.5f) * 0.7f * WALLET_RUNE + (Hash01(seed + 2) - 0.5f) * 6 * sc * age
		         + 0.6f * sc * (float)sin(age * 4 + 6.28f * Hash01(seed + 6));   // a lazy sway
		float ey = cy + (Hash01(seed + 1) * 0.65f - 0.2f) * WALLET_RUNE - (7 + 9 * Hash01(seed + 3)) * sc * age;
		float sz = (1.0f + 1.4f * Hash01(seed + 4)) * sc, al = (float)pow(1 - k, 1.5) * 0.6f;
		color_t c = ColorMix(COL_EMBER_CORE, COL_EMBER_AMBER, Hash01(seed + 5));
		UI_PicTint(Rect(ex - 3 * sz, ey - 3 * sz, 6 * sz, 6 * sz), "glow-white", c, al);
		UI_PicTint(Rect(ex - sz, ey - sz, 2 * sz, 2 * sz), "glow-white", COL_EMBER_CORE, al);
	}
	UI_Pic(Rect(cx - rw / 2, cy - WALLET_RUNE / 2, rw, WALLET_RUNE), "rune", 1.0f);
	UI_TextAt(r.x + 16 + rw + 12, cy - UI_CapHeight(num) / 2, num, bal);
	return WALLET_H + 16;
}

static void Draw_Shop(float dt)
{
	float w = PageContentW(1560), x0 = (CW - w) / 2, gy0 = SUBNAV_BOTTOM + 22;   // under the sub-bar (the shell draws it: shop_subnav)
	int slot = 0;

	UI_ScrollStep(&shop_scroll, dt);
	if (shop_tab != SHOP_STORE) {
		Draw_ShopKind(x0, gy0, w, &slot, dt);
		Draw_ScrollShade(&shop_scroll, 0, CW);   // (the page the screen's width)
		return;
	}
	shop_clip = gy0;
	// a hard edge under the sub-bar (and above the footer): the page
	// scrolls beneath them rather than over them
	UI_ClipBegin(Rect(x0 - 24, gy0 - 8, w + 48, PAGE_BOTTOM - (gy0 - 8)));
	{
		float h = ShopStore_Draw(x0, gy0 - shop_scroll.pos, w, &slot);
		UI_ClipEnd();
		shop_scroll.max = max(0.0f, h - (PAGE_BOTTOM - gy0) + 20);
	}
	Draw_ScrollShade(&shop_scroll, 0, CW);   // (the page the screen's width)
}

// ---------------------------------------------------------------------------
// the page

// The action on item ci (the showroom's button, or a vault cover's): equip it
// if it's yours; else, not for sale now, nothing; with too few Runes, the site's top-up; else arm, then
// spend.
static void Shop_Act(int ci)
{
	const qwl_item_t *it;
	int runes = QWL_API_Runes();
	if (ci < 0 || ci >= QWL_CATALOG_COUNT || QWL_API_Action(NULL, 0) == QWL_ACT_BUSY) return;
	it = &qwl_catalog[ci];
	if (ci != shop_sel) { shop_sel = ci; shop_confirm = false; QWL_API_ActionClear(); }
	if (QWL_API_Owns(it->id)) {
		if (!Item_Equipped(it)) { Item_Equip(it); Sound_Play(QWL_SND_CONFIRM); }
		return;
	}
	if (!QWL_API_OnSale(it->id)) return;
	if (runes >= 0 && runes < Shop_Price(it)) { QWL_API_OpenSite("/shop"); Sound_Play(QWL_SND_TICK); return; }
	if (!shop_confirm) { shop_confirm = true; QWL_API_ActionClear(); Sound_Play(QWL_SND_TICK); }
	else { shop_confirm = false; QWL_API_Buy(it->id); Sound_Play(QWL_SND_CONFIRM); }
}

static qbool Shop_Click(int id)
{
	if (id >= HIT_SHITEM0 && id <= HIT_SHITEM_LAST) {
		Shop_Open(shop_hit_item[id - HIT_SHITEM0]);
	}
	else if (id >= HIT_SHCAT0 && id <= HIT_SHCAT_LAST) Shop_Tab(shop_cats[id - HIT_SHCAT0].tab);
	else if (id >= HIT_SHTIER0 && id <= HIT_SHTIER_LAST) {
		if (id - HIT_SHTIER0 != shop_tier) { shop_tier = id - HIT_SHTIER0; UI_ScrollReset(&shop_scroll); Sound_Play(QWL_SND_TICK); }
	}
	else if (id == HIT_SHHERO) Shop_Tab(shop_cats[0].tab);   // the premium collection: the covers' vault
	else if (id == HIT_SHBUY || id == HIT_SHEQUIP) Shop_Act(shop_show);
	else if (id == HIT_SHOUT || id == HIT_SHCLOSE) Shop_Shut();
	else if (id == HIT_SHPREV || id == HIT_SHNEXT) Show_Step(id == HIT_SHNEXT ? 1 : -1);
	else if (id >= HIT_SHVAULT0 && id <= HIT_SHVAULT_LAST) {
		if (id - HIT_SHVAULT0 < shop_vault_n) Shop_Act(shop_vault[id - HIT_SHVAULT0]);
	}
	else return false;
	return true;
}

// The showroom up, it has the keys: ESC shuts it, the arrows step. Else the
// arrows step through the tabs.
static qbool Shop_Key(int key, wchar unichar)
{
	if (shop_show >= 0) {
		if (key == K_ESCAPE || key == K_BACKSPACE) Shop_Shut();
		else if (key == K_LEFTARROW || key == K_RIGHTARROW) Show_Step(key == K_RIGHTARROW ? 1 : -1);
		return true;
	}
	if (key == K_LEFTARROW || key == K_RIGHTARROW) { Shop_Tab(shop_tab + (key == K_RIGHTARROW ? 1 : -1)); return true; }
	return false;
}

static void Shop_Persist(qwl_persist_t *p)
{
	PERSIST(p, shop_tab);
	PERSIST(p, shop_tier);
	PERSIST(p, shop_scroll);
}

// Left: the showroom shut at once, CONFIRM disarmed.
static void Shop_Leave(void)
{
	shop_show = -1;
	shop_show_k = 0;
	shop_confirm = false;
}

static int Shop_TabNow(void)
{
	return shop_tab;
}

static const char *Shop_TabLabel(int i)
{
	return shop_tab_names[i];
}

static const char *Shop_TabIcon(int i)
{
	static const char *const icons[SHOP_TABS] = { "icon-shop-featured", "icon-shop-covers", "icon-shop-frames", "icon-shop-avatars", "icon-shop-legacy" };
	return icons[i];
}

static const qwl_navtabs_t shop_subnav = { .label = Shop_TabLabel, .count = SHOP_TABS, .selected = Shop_TabNow,
                                           .pick = Shop_Tab, .icon = Shop_TabIcon };

const qwl_page_t page_shop = { .draw = Draw_Shop, .click = Shop_Click, .key = Shop_Key, .scroll = &shop_scroll, .persist = Shop_Persist,
                               .subnav = &shop_subnav, .leave = Shop_Leave, .overlay = Shop_Overlay };

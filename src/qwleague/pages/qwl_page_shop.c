/*
QWLeague screen — SHOP: covers, frames and avatars. STORE, its landing page,
shows each kind off and opens it (qwl_page_shop_store.c); each kind's own
page lays all of it out in a grid, the one pressed opening a drawer under its
row, the covers' premium ones in a vault over it. What the two files share:
qwl_page_shop.h.
*/

#include "qwl_page_shop.h"

// ---------------------------------------------------------------------------
// drawing — SHOP: every cover, frame and avatar the web shop sells
// (qwl_catalog.h, generated from its tokens), bought with Runes through the
// site's own endpoints. STORE is the landing page: the season's premium
// collection, then a showcase for each kind that opens it. A kind's page: its
// head and tier chips, then its grid (it scrolls), the item pressed opening a
// drawer with the price and BUY / EQUIP.

#define SHOP_TABS      5
#define SHOP_STORE     0   // the landing page
static const char *const shop_tab_names[SHOP_TABS] = { "STORE", "COVERS", "FRAMES", "AVATARS", "LEGACY" };

static int    shop_tab = SHOP_STORE;
TRANSIENT static int shop_sel = -1;      // catalog index in the drawer (-1: shut; opened by a press, shut on leaving the page)
static int    shop_tier = 0;            // a kind's page's chip: 0 ALL, else its tier's index + 1
TRANSIENT static qwl_glide_t shop_tier_glide;   // ...the chips' wash
TRANSIENT static qbool  shop_confirm = false;     // BUY pressed once: the next press spends
static qwl_scroll_t shop_scroll;
TRANSIENT static int    shop_hit_item[SHOP_HITS_MAX];   // region slot -> catalog index
TRANSIENT static float  shop_hover_k[QWL_CATALOG_COUNT];
TRANSIENT static float  shop_clip = 0;           // the grid's top edge: tiles fade out above it

qbool ShopF_Premium(const qwl_item_t *it)   { return it->kind == QWL_KIND_COVER && !strcmp(it->tier, "premium"); }
qbool ShopF_Living(const qwl_item_t *it)    { return it->kind == QWL_KIND_COVER && !it->legacy && !strcmp(it->tier, "living"); }
qbool ShopF_Static(const qwl_item_t *it)    { return it->kind == QWL_KIND_COVER && !it->legacy && !strcmp(it->tier, "static"); }
static qbool F_Cover(const qwl_item_t *it)     { return it->kind == QWL_KIND_COVER && !it->legacy; }
static qbool F_Plain(const qwl_item_t *it)     { return F_Cover(it) && !ShopF_Premium(it); }
qbool ShopF_Legacy(const qwl_item_t *it)    { return it->kind == QWL_KIND_COVER && it->legacy; }
static qbool F_Frame(const qwl_item_t *it)     { return it->kind == QWL_KIND_FRAME; }
qbool ShopF_Signature(const qwl_item_t *it) { return it->kind == QWL_KIND_FRAME && !strcmp(it->tier, "signature"); }
qbool ShopF_StdFrame(const qwl_item_t *it)  { return it->kind == QWL_KIND_FRAME && !strcmp(it->tier, "standard"); }
static qbool F_Basic(const qwl_item_t *it)     { return it->kind == QWL_KIND_FRAME && !strcmp(it->tier, "basic"); }
qbool ShopF_Avatar(const qwl_item_t *it)    { return it->kind == QWL_KIND_AVATAR; }

static const shop_tier_t tiers_covers[] = { { "COVERS", F_Plain } };
static const shop_tier_t tiers_frames[] = { { "SIGNATURE", ShopF_Signature }, { "STANDARD", ShopF_StdFrame }, { "BASIC", F_Basic } };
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
	return it->legacy ? 4 : 1;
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
		shop_sel = -1;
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

// An item opened from the landing page: its own page, it in the try-on panel.
static void Shop_Show(int ci)
{
	Shop_Tab(Shop_TabOf(&qwl_catalog[ci]));
	Shop_Select(ci);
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
// tiles, its product on a card. Pressing one opens a drawer under its row:
// your card wearing it, what it is, the price and BUY / EQUIP; pressing it
// again shuts it.

#define KIND_HEAD_H  64      // the head over the grid: name and Runes...
#define KIND_CHIP_H  30      // ...and the tiers' chips under it
#define CELL_GAP     12
#define ART_STRETCH  1.15f   // how far past its pixels art may be drawn before it shows
#define DRAWER_H     212
#define DRAWER_CARD_H 172    // your card in it

TRANSIENT static float shop_drawer_k;   // the drawer's opening, 0..1...
TRANSIENT static int   shop_drawer_ci = -1;   // ...and what's in it (kept while it shuts)

float Shop_Native(float px)
{
	return qwl_ui.s > 0 ? px * ART_STRETCH / qwl_ui.s : px;
}

// One tile, the web shop's, the same for every kind: the product as a card
// standing on a stage (a cover on the card itself, a frame or an avatar on a
// plain plate), then its name, what it is, and the price, or IN YOUR
// COLLECTION. Owned ones are tagged on the card. The season's premium
// covers are the web's brass tiles: a warm plate, a brass edge. Sizes are the
// web's at its 229 wide tile (SHOP_TILE_W), scaled to this one. The one
// pressed (its drawer open) is edged in the accent.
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
	UI_TextFit(x, y, sub, w, va("%s  -  %s", kind, it->legacy ? "Legacy" : "Season 1"));
	y += 26 * s;
	if (QWL_API_Owns(it->id)) {
		UI_TextAt(x, y, TS(F_DISPLAY, 14 * s, 0.01f, COL_WIN), "In your collection");
		return;
	}
	UI_Pic(Rect(x + 2 * s, y - 2 * s, 16 * s * QWL_RUNE_ASPECT, 16 * s), "rune", 1.0f);
	UI_TextAt(x + 22 * s, y, pr, FmtThousands(it->price));
}

static void Draw_ShopCell(qwl_rect_t r, int ci, int slot, float dt)
{
	const qwl_item_t *it = &qwl_catalog[ci];
	qbool hot = slot >= 0 && UI_Hover() == HIT_SHITEM0 + slot, sel = (ci == shop_sel);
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
	Draw_ShopTileMeta(r, stage.y + stage.h, it, s);

	if (premium) UI_NineSliceTint(r, rad, "rim-white", COL_BRASS, 0.42f + 0.2f * k);
	else UI_NineSliceTint(r, rad, "rim-white", COL_BORDER, 0.6f);
	if (sel) UI_NineSlice(r, rad, "rim-accent", 0.95f);
	if (slot >= 0) UI_Region(HIT_SHITEM0 + slot, r);
	UI_GrowEnd();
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

// The drawer's price, or that you own it, at y in the column col; the action in btn.
static void Drawer_Buy(qwl_rect_t col, float y, qwl_rect_t btn, const qwl_item_t *it)
{
	qbool owned = QWL_API_Owns(it->id), worn = owned && Item_Equipped(it);
	int runes = QWL_API_Runes();
	char msg[128];
	qwl_act_state_t st = QWL_API_Action(msg, sizeof(msg));

	if (!owned) {
		qwl_text_t pv = THead(26, COL_CREAM), pl = TLabel(8, COL_FG_DIM);
		pl.track = 0.3f;
		UI_Pic(Rect(col.x, y - 3, 22 * QWL_RUNE_ASPECT, 22), "rune", 1.0f);
		UI_TextAt(col.x + 22 * QWL_RUNE_ASPECT + 10, y, pv, FmtThousands(it->price));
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
	else if (!owned && runes >= 0 && runes < it->price) UI_Button(HIT_SHRUNES, btn, BTN_MUTED, "GET MORE RUNES", 0);
	else if (!owned)
		UI_Button(HIT_SHBUY, btn, BTN_PRIMARY, shop_confirm ? va("CONFIRM  -  %s RUNES", FmtThousands(it->price)) : "BUY",
		          shop_confirm ? 0.45f : 0.2f);
	else if (!worn) UI_Button(HIT_SHEQUIP, btn, BTN_PRIMARY, "EQUIP", 0.2f);
	else UI_Button(HIT_SHEQUIP, btn, BTN_MUTED, "EQUIPPED", 0);
}

// What the drawer says an item is.
static const char *Drawer_Blurb(const qwl_item_t *it)
{
	if (it->featured >= 0) return "Season 1 premium. Leaves the shop for good when the season ends.";
	if (it->kind == QWL_KIND_COVER) return it->animated ? "A living cover: it moves behind your card everywhere it's shown."
	                                                    : "Behind your card on the ladder, in lobbies and on your profile.";
	if (it->kind == QWL_KIND_FRAME) return it->animated ? "Animated, round your portrait wherever your card is shown."
	                                                    : "Round your portrait wherever your card is shown.";
	return "Your face on your card, in lobbies, on the ladder and in chat.";
}

// The drawer under a row, r its full size (drawn opening, the top
// shop_drawer_k of it shown): your card wearing the item, the item itself
// beside it (a frame or an avatar, at its pixels), what it is, the price and
// the action.
static void Draw_ShopDrawer(qwl_rect_t r, const qwl_item_t *it)
{
	const qwl_me_t *me = Me_Now();
	color_t lit = it->featured >= 0 ? COL_BRASS : RarityColor(it->rarity, 255);
	qwl_rect_t in = RInsetXY(r, 24, 20), col = Rect(r.x + r.w - 24 - 280, in.y, 280, in.h);
	float ch = DRAWER_CARD_H, cw = ch * 3 / 4, x = in.x, tw;
	qwl_card_t c;
	qwl_text_t k = TLabel(8.5f, lit), nm = THead(26, COL_WHITE), body = TBody(13, COL_FG_DIM);

	UI_ClipBegin(Rect(r.x - 30, r.y - 4, r.w + 60, r.h * shop_drawer_k + 4));
	UI_NineSliceTint(r, 14, "rr-white", COL_WELL, 1.0f);
	UI_ClipBegin(r);
	UI_PicTint(Rect(r.x - r.w * 0.15f, r.y - r.h, r.w * 0.6f, r.h * 3), "glow-white", lit, 0.1f);
	UI_ClipEnd();
	UI_NineSliceTint(r, 14, "rim-white", it->featured >= 0 ? COL_BRASS : COL_BORDER, 0.6f);

	c.name = me->username; c.avatar = me->avatar_id; c.cover = me->cover_id; c.frame = me->frame_id; c.online = true;
	if (it->kind == QWL_KIND_COVER) c.cover = it->id;
	else if (it->kind == QWL_KIND_FRAME) c.frame = it->id;
	else c.avatar = it->id;
	UI_ProfileCard(Rect(x, in.y, cw, ch), &c);
	x += cw + 24;
	if (it->kind != QWL_KIND_COVER) {   // the item itself, as big as its art goes
		float d = min(ch, Shop_Native(it->kind == QWL_KIND_FRAME ? ART_FRAME : ART_AVATAR));
		if (it->kind == QWL_KIND_FRAME) Draw_ItemArt(Rect(x, in.y + (ch - d) / 2, d, d), it, 1.0f, true);
		else {
			UI_Circle(x + d / 2, in.y + ch / 2, d / 2 + 2, COL_RULE_STRONG);
			UI_Avatar(Rect(x, in.y + (ch - d) / 2, d, d), it->id, 1.0f);
		}
		x += d + 28;
	}

	tw = col.x - 32 - x;
	k.track = 0.3f;
	nm.track = 0.02f;
	UI_TextAt(x, in.y + 26, k, va("%s  -  %s", it->featured >= 0 ? "SEASON 1 PREMIUM" : RarityName(it->rarity), ItemKindLabel(it)));
	UI_TextFit(x, in.y + 46, nm, tw, it->name);
	UI_Paragraph(x, in.y + 46 + UI_CapHeight(nm) + 18, body, tw, 19, Drawer_Blurb(it));

	Drawer_Buy(col, in.y + 34, Rect(col.x, in.y + 84, col.w, 46), it);
	UI_ClipEnd();
}

// A tier of the grid from at's top left, at.w wide: its title (none: NULL),
// then a cell for every item that passes `want`, wrapped into rows, the
// drawer under the picked one's row. Returns the height used.
static float Draw_ShopTier(qwl_rect_t at, const char *title, shop_filter_t want, int *slot, float dt)
{
	int idx[QWL_CATALOG_COUNT], n = 0, cols, i, row;
	float x = at.x, y = at.y, w = at.w, cw, ch, y0 = y;

	for (i = 0; i < QWL_CATALOG_COUNT; i++) if (want(&qwl_catalog[i])) idx[n++] = i;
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
		int picked = -1;
		for (i = row * cols; i < n && i < (row + 1) * cols; i++) {
			float cy = y, e, old;
			if (idx[i] == shop_drawer_ci && shop_drawer_k > 0.01f) picked = idx[i];
			if (cy + ch < shop_clip - 30 || cy > PAGE_BOTTOM) continue;
			e = HeaderIn(4 + min(i, 18), 0.02f, 0.45f);
			old = PushAlpha(e);
			Draw_ShopCell(Rect(x + (i % cols) * (cw + CELL_GAP), cy + 14 * (1 - e), cw, ch), idx[i], Shop_Slot(slot, idx[i]), dt);
			PopAlpha(old);
		}
		y += ch + CELL_GAP;
		if (picked >= 0) {
			Draw_ShopDrawer(Rect(x, y, w, DRAWER_H), &qwl_catalog[picked]);
			y += (DRAWER_H + CELL_GAP) * shop_drawer_k;
		}
	}
	return (y - y0) + 18;
}

// The covers page's top: the season's premium covers in a vault of their
// own: a warm plate in a double brass frame, a gem at each inner corner, the
// covers on lit plinths across it, each its name and price under it. All of it alive, each piece on its own clock (shuffled
// phases, lengths that don't divide, a fresh pick every time round, so
// nothing moves in step and no loop shows): brass dust rising, two pools of
// light drifting, the cards floating, a light running down one now and then,
// a glint on a gem or a card's edge. Hovered, a card lifts, lit, and plays.
// Bought from the vault itself: no drawer. Returns the height used.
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
	else if (runes >= 0 && runes < it->price) UI_Button(HIT_SHVAULT0 + v, b, BTN_MUTED, "GET RUNES", 0);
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
		const char *p = FmtThousands(it->price);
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

// The grid: the band (if the kind has one), then every tier under its title,
// or the one chip picked.
static float Draw_ShopGrid(float x, float y, float w, int *slot, float dt)
{
	const shop_cat_t *cat = &shop_cats[shop_tab - 1];
	float h = cat->band ? Draw_ShopBand(Rect(x, y, w, 0), cat->band, slot, dt) : 0;
	int t;

	if (shop_tier > 0 && shop_tier <= cat->ntiers)
		return h + Draw_ShopTier(Rect(x, y + h, w, 0), NULL, cat->tiers[shop_tier - 1].want, slot, dt);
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
	qbool open = shop_sel >= 0 && shop_sel < QWL_CATALOG_COUNT && cat->want(&qwl_catalog[shop_sel])
	          && !(cat->band && cat->band(&qwl_catalog[shop_sel]));   // (the vault's are bought where they stand)

	if (open && shop_sel != shop_drawer_ci) {   // another's: it opens afresh under that one's row
		shop_drawer_ci = shop_sel;
		shop_drawer_k = 0;
	}
	shop_drawer_k = UI_Ease(shop_drawer_k, open ? 1.0f : 0.0f, dt, 12.0f);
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

// The action on item ci (the drawer's button, or a vault cover's): equip it
// if it's yours; else, with too few Runes, the site's top-up; else arm, then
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
	if (runes >= 0 && runes < it->price) { QWL_API_OpenSite("/shop"); Sound_Play(QWL_SND_TICK); return; }
	if (!shop_confirm) { shop_confirm = true; QWL_API_ActionClear(); Sound_Play(QWL_SND_TICK); }
	else { shop_confirm = false; QWL_API_Buy(it->id); Sound_Play(QWL_SND_CONFIRM); }
}

static qbool Shop_Click(int id)
{
	if (id >= HIT_SHITEM0 && id <= HIT_SHITEM_LAST) {
		int ci = shop_hit_item[id - HIT_SHITEM0];
		if (shop_tab == SHOP_STORE) Shop_Show(ci);
		else if (ci == shop_sel) { shop_sel = -1; shop_confirm = false; Sound_Play(QWL_SND_TICK); }   // its drawer shut
		else Shop_Select(ci);
	}
	else if (id >= HIT_SHCAT0 && id <= HIT_SHCAT_LAST) Shop_Tab(shop_cats[id - HIT_SHCAT0].tab);
	else if (id >= HIT_SHTIER0 && id <= HIT_SHTIER_LAST) {
		if (id - HIT_SHTIER0 != shop_tier) { shop_tier = id - HIT_SHTIER0; UI_ScrollReset(&shop_scroll); Sound_Play(QWL_SND_TICK); }
	}
	else if (id == HIT_SHHERO) {
		int ci;
		if (Shop_Pick(ShopF_Premium, &ci, 1) == 1) Shop_Show(ci);
		else Shop_Tab(1);
	}
	else if (id == HIT_SHBUY || id == HIT_SHEQUIP) Shop_Act(shop_sel);
	else if (id >= HIT_SHVAULT0 && id <= HIT_SHVAULT_LAST) {
		if (id - HIT_SHVAULT0 < shop_vault_n) Shop_Act(shop_vault[id - HIT_SHVAULT0]);
	}
	else return false;
	return true;
}

static qbool Shop_Key(int key, wchar unichar)
{
	if (key == K_LEFTARROW || key == K_RIGHTARROW) { Shop_Tab(shop_tab + (key == K_RIGHTARROW ? 1 : -1)); return true; }
	return false;
}

static void Shop_Persist(qwl_persist_t *p)
{
	PERSIST(p, shop_tab);
	PERSIST(p, shop_tier);
	PERSIST(p, shop_scroll);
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
                               .subnav = &shop_subnav };

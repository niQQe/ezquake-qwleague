/*
QWLeague screen — SHOP: covers, frames and portraits, the try-on panel.
*/

#include "qwl_menu.h"

#define SHOP_HITS_MAX  120   // tiles on screen with regions

enum {
	HIT_SHITEM0 = QWL_HITS_SHOP, HIT_SHITEM_LAST = HIT_SHITEM0 + SHOP_HITS_MAX - 1,   // tiles on screen
	HIT_SHBUY, HIT_SHEQUIP
};
typedef char shop_hits_fit[(int)HIT_SHEQUIP < (int)QWL_HITS_PROFILE ? 1 : -1];   // its ids stay under the next page's

// ---------------------------------------------------------------------------
// drawing — SHOP: every cover, frame and portrait the web shop sells
// (qwl_catalog.h, generated from its tokens), bought with Runes through the
// site's own endpoints. Category tabs; a grid of tiles grouped by tier, each
// in its rarity's colour; on the right a try-on panel — your own profile card
// wearing the item — with the price and BUY / EQUIP. The grid scrolls; the
// panel stays put.

#define SHOP_TABS      5
static const char *const shop_tab_names[SHOP_TABS] = { "FEATURED", "COVERS", "FRAMES", "AVATARS", "LEGACY" };   // (HOME's boxes open it on one by its index)
#define RUNE_ASPECT    (99.0f / 128.0f)   // the rune's art (web /rune.png), w / h

static int    shop_tab = 0;
static int    shop_sel = -1;            // catalog index in the try-on panel
TRANSIENT static qbool  shop_confirm = false;     // BUY pressed once: the next press spends
static qwl_scroll_t shop_scroll;
TRANSIENT static int    shop_hit_item[SHOP_HITS_MAX];   // region slot -> catalog index
TRANSIENT static float  shop_hover_k[QWL_CATALOG_COUNT];
TRANSIENT static float  shop_clip = 0;           // the grid's top edge: tiles fade out above it


static const char *ItemKindLabel(const qwl_item_t *it)
{
	if (it->kind == QWL_KIND_AVATAR) return "PORTRAIT";
	if (it->kind == QWL_KIND_FRAME) return va("%s FRAME", UI_Upper(it->tier));
	return va("%s COVER", UI_Upper(it->tier));
}

static void Shop_Tab(int t)
{
	t = (t + SHOP_TABS) % SHOP_TABS;
	if (t != shop_tab) {
		shop_tab = t;
		UI_ScrollReset(&shop_scroll);
		UI_Sound(QWL_SND_TICK);
	}
}

static void Shop_Select(int i)
{
	if (i != shop_sel) {
		shop_sel = i;
		shop_confirm = false;
		QWL_API_ActionClear();
	}
	UI_Sound(QWL_SND_TICK);
}

// One tile, the web shop's: the product as a card standing on a stage (a
// cover on the card itself, a frame or a portrait on a plain plate), then
// its name, what it is, and the price, or IN YOUR COLLECTION. Owned ones are
// tagged on the card. The season's premium covers are the web's brass tiles:
// a warm plate, a brass edge, a brass hairline along the top. Sizes are the
// web's at its 229 wide tile (SHOP_TILE_W), scaled to this one. The selected
// one (in the try-on panel) is edged in the accent.
#define SHOP_TILE_W   229.0f
#define SHOP_STAGE_H  350.0f
#define SHOP_META_H   100.0f

static void Draw_ShopTile(qwl_rect_t r, int ci, int slot, float dt)
{
	const qwl_item_t *it = &qwl_catalog[ci];
	qbool hot = slot >= 0 && UI_Hover() == HIT_SHITEM0 + slot, sel = (ci == shop_sel);
	qbool owned = QWL_API_Owns(it->id), worn = owned && Item_Equipped(it), premium = it->featured >= 0;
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
	if (owned) {
		// the tag on the art: EQUIPPED filled green, OWNED green on black
		qwl_text_t t = TLabel(8.5f * s, worn ? COL_BG : COL_WIN);
		qwl_rect_t tag;
		t.track = 0.14f;
		tag = Rect(card.x + 6 * s, card.y + 6 * s, UI_TextWidth(t, worn ? "EQUIPPED" : "OWNED") + 26 * s, 20 * s);
		UI_NineSliceTint(tag, 6 * s, "rr-white", worn ? COL_WIN : COL_BG, worn ? 1.0f : 0.7f);
		UI_PicTint(Rect(tag.x + 6 * s, tag.y + 5 * s, 10 * s, 10 * s), "icon-check", worn ? COL_BG : COL_WIN, 1.0f);
		UI_TextAt(tag.x + 20 * s, tag.y + tag.h / 2 - UI_CapHeight(t) / 2, t, worn ? "EQUIPPED" : "OWNED");
	}

	// the wording: name, what it is, the price
	{
		float x = r.x + 16 * s, w = r.w - 32 * s, y = stage.y + stage.h + 16 * s;
		qwl_text_t nm = premium ? TS(F_DISPLAY, 12.5f * s, 0.1f, COL_WHITE) : TS(F_DISPLAY, 14 * s, 0.01f, COL_FG);
		qwl_text_t sub = TBody(12 * s, COL_FG_DIM), pr = TS(F_DISPLAY, 16 * s, 0.01f, COL_FG);
		static const char *const kinds[3] = { "Profile covers", "Avatar frames", "Avatars" };
		const char *kind = kinds[it->kind == QWL_KIND_FRAME ? 1 : it->kind == QWL_KIND_AVATAR ? 2 : 0];

		if (premium) UI_PicTint(Rect(x, stage.y + stage.h, w, 1), "glow-line", COL_BRASS, 0.3f);   // a hairline, not a rule edge to edge
		else UI_Fill(Rect(r.x, stage.y + stage.h, r.w, 1), QWL_RGB(QWL_HEX_BORDER, 128));
		UI_TextFit(x, y, nm, w, premium ? UI_Upper(it->name) : it->name);
		y += 22 * s;
		UI_TextFit(x, y, sub, w, va("%s  -  %s", kind, it->legacy ? "Legacy" : "Season 1"));
		y += 26 * s;
		if (owned) {
			qwl_text_t o = TS(F_DISPLAY, 14 * s, 0.01f, COL_WIN);
			UI_TextAt(x, y, o, "In your collection");
		}
		else {
			UI_Pic(Rect(x + 2 * s, y - 2 * s, 16 * s * RUNE_ASPECT, 16 * s), "rune", 1.0f);
			UI_TextAt(x + 22 * s, y, pr, FmtThousands(it->price));
		}
	}

	if (premium) {
		UI_NineSliceTint(r, rad, "rim-white", COL_BRASS, 0.42f + 0.2f * k);
		UI_PicTint(Rect(r.x + rad, r.y, r.w - 2 * rad, 1), "glow-line", COL_BRASS, 0.8f);
	}
	else UI_NineSliceTint(r, rad, "rim-white", COL_BORDER, 0.6f);
	if (sel) UI_NineSlice(r, rad, "rim-accent", 0.95f);
	if (slot >= 0) UI_Region(HIT_SHITEM0 + slot, r);
	UI_GrowEnd();
}

// A section of the grid: its title (the profile's, `hint` on the right), then
// tiles for every catalog item that passes `want`, wrapped into rows. Returns
// the height used.
typedef qbool (*shop_filter_t)(const qwl_item_t *it);
static float Draw_ShopSection(float x, float y, float w, const char *title, const char *hint, shop_filter_t want, int *slot, int max_items, float dt)
{
	float tw = 168, gap = 12, th;                                   // every kind the same tile, as on the web
	int cols = max(1, (int)((w + gap) / (tw + gap))), n = 0, i;
	float y0 = y;
	tw = (w - gap * (cols - 1)) / cols;                             // fill the row exactly
	th = tw * (SHOP_STAGE_H + SHOP_META_H) / SHOP_TILE_W;

	for (i = 0; i < QWL_CATALOG_COUNT; i++) {
		const qwl_item_t *it = &qwl_catalog[i];
		if (!want(it)) continue;
		if (n == 0 && title) {
			float a = Clamp01((y + SECTION_TITLE_H - shop_clip) / 20), old = PushAlpha(a);   // rising under the sub-bar: fading out
			Draw_SectionTitle(x, y, w, SECTION_TITLE_H, title, hint);
			PopAlpha(old);
			y += SECTION_TITLE_H + 6;
		}
		if (max_items && n >= max_items) break;
		{
			float tx = x + (n % cols) * (tw + gap), ty = y + (n / cols) * (th + gap);
			if (ty + th > shop_clip + 8 && ty < PAGE_BOTTOM) {
				// rising under the header: fade out rather than overlap it
				float vis = Clamp01((ty + th - shop_clip) / (th * 0.55f));
				float e = HeaderIn(3 + min(n, 18), 0.025f, 0.5f), old = PushAlpha(e * vis * vis);
				int s = *slot < SHOP_HITS_MAX ? (*slot)++ : -1;
				if (s < 0) QWL_TableFull("shop tiles (SHOP_HITS_MAX)", SHOP_HITS_MAX);   // (drawn, not pressable)
				if (s >= 0) shop_hit_item[s] = i;
				Draw_ShopTile(Rect(tx, ty + 16 * (1 - e), tw, th), i, s, dt);
				PopAlpha(old);
			}
		}
		n++;
	}
	if (!n) return 0;
	return (y - y0) + ((n + cols - 1) / cols) * (th + gap) + 26;
}

static qbool F_Premium(const qwl_item_t *it)   { return it->kind == QWL_KIND_COVER && !strcmp(it->tier, "premium"); }
static qbool F_Living(const qwl_item_t *it)    { return it->kind == QWL_KIND_COVER && !it->legacy && !strcmp(it->tier, "living"); }
static qbool F_Static(const qwl_item_t *it)    { return it->kind == QWL_KIND_COVER && !it->legacy && !strcmp(it->tier, "static"); }
static qbool F_Legacy(const qwl_item_t *it)    { return it->kind == QWL_KIND_COVER && it->legacy; }
static qbool F_Signature(const qwl_item_t *it) { return it->kind == QWL_KIND_FRAME && !strcmp(it->tier, "signature"); }
static qbool F_StdFrame(const qwl_item_t *it)  { return it->kind == QWL_KIND_FRAME && !strcmp(it->tier, "standard"); }
static qbool F_Basic(const qwl_item_t *it)     { return it->kind == QWL_KIND_FRAME && !strcmp(it->tier, "basic"); }
static qbool F_Avatar(const qwl_item_t *it)    { return it->kind == QWL_KIND_AVATAR; }

// The try-on panel: your card wearing the item, what it is, and the action.
static void Draw_ShopPanel(qwl_rect_t r)
{
	const qwl_item_t *it = (shop_sel >= 0 && shop_sel < QWL_CATALOG_COUNT) ? &qwl_catalog[shop_sel] : NULL;
	const qwl_me_t *me = Me_Now();
	qwl_rect_t in = RInset(r, 22);
	int runes = QWL_API_Runes();

	UI_NineSlice(r, 14, "rr-surface-grad", 1.0f);
	if (!it) {
		qwl_text_t t = TLabel(10, COL_FG_DIM);
		t.track = 0.3f;
		UI_TextBox(r, t, HA_CENTER, VA_MIDDLE, "PICK AN ITEM TO TRY IT ON");
		return;
	}
	UI_NineSlice(r, 14, RarityTint(it->rarity), 0.35f);
	{
		qwl_text_t k = TLabel(8.5f, RarityColor(it->rarity, 255)), nm = THead(26, COL_WHITE);
		k.track = 0.3f; nm.track = 0.02f;
		UI_TextAt(in.x, in.y, k, va("%s  -  %s", RarityName(it->rarity), ItemKindLabel(it)));
		UI_TextFit(in.x, in.y + 18, nm, in.w, it->name);
		in.y += 18 + UI_CapHeight(nm) + 22;
	}
	// try-on: your card, this item swapped in
	{
		float cw = min(in.w, 240.0f), ch = cw * 4 / 3;
		qwl_card_t c;
		c.name = me->username; c.avatar = me->avatar_id; c.cover = me->cover_id; c.frame = me->frame_id; c.online = true;
		if (it->kind == QWL_KIND_COVER) c.cover = it->id;
		else if (it->kind == QWL_KIND_FRAME) c.frame = it->id;
		else c.avatar = it->id;
		UI_ProfileCard(Rect(in.x + (in.w - cw) / 2, in.y, cw, ch), &c);
		{
			qwl_text_t t = TLabel(7, COL_FG_DIM);
			t.track = 0.3f;
			UI_TextBox(Rect(in.x, in.y + ch + 10, in.w, 0), t, HA_CENTER, VA_TOP, "PREVIEW ON YOUR CARD");
		}
		in.y += ch + 34;
	}
	// price / state, then the action
	{
		qbool owned = QWL_API_Owns(it->id), worn = owned && Item_Equipped(it);
		qwl_rect_t btn = Rect(in.x, r.y + r.h - 22 - 46, in.w, 46);
		char msg[128];
		qwl_act_state_t st = QWL_API_Action(msg, sizeof(msg));
		if (!owned) {
			qwl_text_t pv = THead(30, COL_GOLD), pl = TLabel(8, COL_FG_DIM);
			const char *p = FmtThousands(it->price);
			float w = UI_TextWidth(pv, p) + 34;
			pl.track = 0.3f;
			UI_Pic(Rect(in.x + (in.w - w) / 2 + 3, in.y - 2, 26 * RUNE_ASPECT, 26), "rune", 1.0f);
			UI_TextAt(in.x + (in.w - w) / 2 + 34, in.y, pv, p);
			UI_TextBox(Rect(in.x, in.y + UI_CapHeight(pv) + 10, in.w, 0), pl, HA_CENTER, VA_TOP,
			           runes >= 0 ? va("YOU HAVE %s RUNES", FmtThousands(runes)) : "RUNES");
		}
		else {
			qwl_text_t t = TLabel(10, worn ? COL_ACCENT_HOT : COL_WIN);
			t.track = 0.3f;
			UI_TextBox(Rect(in.x, in.y + 6, in.w, 0), t, HA_CENTER, VA_TOP, worn ? "EQUIPPED" : "IN YOUR COLLECTION");
		}
		if (!strcmp(it->tier, "premium")) {
			qwl_text_t t = TLabel(7.5f, COL_GOLD);
			t.track = 0.3f;
			UI_TextBox(Rect(in.x, btn.y - 44, in.w, 0), t, HA_CENTER, VA_TOP, "PREMIUM  -  LEAVES THE SHOP WITH SEASON 1");
		}
		if (st == QWL_ACT_OK || st == QWL_ACT_FAILED) {
			qwl_text_t t = TBody(11, st == QWL_ACT_OK ? COL_WIN : COL_LOSS);
			UI_TextBox(Rect(in.x, btn.y - 24, in.w, 0), t, HA_CENTER, VA_TOP, msg);
		}
		if (st == QWL_ACT_BUSY) {
			UI_Button(HIT_SHBUY, btn, BTN_MUTED, "ONE MOMENT...", 0);
		}
		else if (!owned) {
			if (runes >= 0 && runes < it->price) {
				UI_Button(HIT_SHRUNES, btn, BTN_MUTED, "GET MORE RUNES", 0);
			}
			else {
				UI_Button(HIT_SHBUY, btn, BTN_PRIMARY, shop_confirm ? va("CONFIRM  -  %s RUNES", FmtThousands(it->price)) : "BUY", shop_confirm ? 0.45f : 0.2f);
			}
		}
		else if (!worn) {
			UI_Button(HIT_SHEQUIP, btn, BTN_PRIMARY, "EQUIP", 0.2f);
		}
		else {
			UI_Button(HIT_SHEQUIP, btn, BTN_MUTED, "EQUIPPED", 0);
		}
	}
}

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
static float Draw_ShopWallet(float right, float y)
{
	int runes = QWL_API_Runes(), i;
	double t = UI_Now();
	qwl_text_t num = TS(F_DISPLAY, 20, 0.01f, runes >= 0 ? COL_CREAM : COL_FG_DIM);
	const char *bal = runes >= 0 ? FmtThousands(runes) : "-";
	float rw = WALLET_RUNE * RUNE_ASPECT, w = 16 + rw + 12 + UI_TextWidth(num, bal) + 20, sc = WALLET_RUNE / 20;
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
	float w = PageContentW(1560), x0 = (CW - w) / 2;
	float panel_w = 340, gw = w - panel_w - 28, y, e, old;
	int slot = 0, i;
	float gy0 = SUBNAV_BOTTOM + 22;   // under the sub-bar (the shell draws it: shop_subnav)

	if (shop_sel < 0) {
		for (i = 0; i < QWL_CATALOG_COUNT; i++) if (qwl_catalog[i].featured == 0) shop_sel = i;
	}

	// the grid (scrolls) ---------------------------------------------------
	UI_ScrollStep(&shop_scroll, dt);
	{
		float h = 0;
		shop_clip = gy0;
		y = gy0 - shop_scroll.pos;
		// a hard edge under the sub-bar (and above the footer): the grid
		// scrolls beneath them rather than over them
		UI_ClipBegin(Rect(x0 - 12, gy0 - 8, gw + 24, PAGE_BOTTOM - (gy0 - 8)));
		switch (shop_tab) {
			case 0:
				h += Draw_ShopSection(x0, y + h, gw, "PREMIUM COLLECTION", "SEASON 1 ONLY", F_Premium, &slot, 0, dt);
				h += Draw_ShopSection(x0, y + h, gw, "SIGNATURE FRAMES", NULL, F_Signature, &slot, 0, dt);
				h += Draw_ShopSection(x0, y + h, gw, "LIVING COVERS", NULL, F_Living, &slot, 12, dt);
				break;
			case 1:
				h += Draw_ShopSection(x0, y + h, gw, "PREMIUM", NULL, F_Premium, &slot, 0, dt);
				h += Draw_ShopSection(x0, y + h, gw, "LIVING", NULL, F_Living, &slot, 0, dt);
				h += Draw_ShopSection(x0, y + h, gw, "STATIC", NULL, F_Static, &slot, 0, dt);
				break;
			case 2:
				h += Draw_ShopSection(x0, y + h, gw, "SIGNATURE", NULL, F_Signature, &slot, 0, dt);
				h += Draw_ShopSection(x0, y + h, gw, "STANDARD", NULL, F_StdFrame, &slot, 0, dt);
				h += Draw_ShopSection(x0, y + h, gw, "BASIC", NULL, F_Basic, &slot, 0, dt);
				break;
			case 3:
				h += Draw_ShopSection(x0, y + h, gw, "PORTRAITS", NULL, F_Avatar, &slot, 0, dt);
				break;
			default:
				h += Draw_ShopSection(x0, y + h, gw, "LEGACY COVERS", NULL, F_Legacy, &slot, 0, dt);
				break;
		}
		if (h == 0) {
			qwl_text_t t = TLabel(10, COL_FG_DIM);
			t.track = 0.3f;
			UI_TextBox(Rect(x0, gy0 + 60, gw, 0), t, HA_CENTER, VA_TOP, "YOU OWN EVERYTHING HERE");
		}
		UI_ClipEnd();
		shop_scroll.max = max(0.0f, h - (PAGE_BOTTOM - gy0) + 20);
		// the grid passes under the header: fade it out there and into the footer
		Draw_ScrollShade(&shop_scroll, 0, x0 + gw + 14);
	}

	// your Runes, then the try-on panel (both fixed) --------------------------
	e = HeaderIn(2, 0.06f, 0.6f); old = PushAlpha(e);
	{
		float wy = Draw_ShopWallet(x0 + w + 20 * (1 - e), gy0);
		Draw_ShopPanel(Rect(x0 + w - panel_w + 20 * (1 - e), gy0 + wy, panel_w, PAGE_BOTTOM - 22 - gy0 - wy));
	}
	PopAlpha(old);
}

// ---------------------------------------------------------------------------
// the page

static qbool Shop_Click(int id)
{
	if (id >= HIT_SHITEM0 && id <= HIT_SHITEM_LAST) Shop_Select(shop_hit_item[id - HIT_SHITEM0]);
	else if (id == HIT_SHBUY) {
		if (shop_sel < 0 || QWL_API_Action(NULL, 0) == QWL_ACT_BUSY) return true;
		// press once to arm, again to spend
		if (!shop_confirm) { shop_confirm = true; QWL_API_ActionClear(); UI_Sound(QWL_SND_TICK); }
		else { shop_confirm = false; QWL_API_Buy(qwl_catalog[shop_sel].id); UI_Sound(QWL_SND_CONFIRM); }
	}
	else if (id == HIT_SHEQUIP) {
		const qwl_item_t *it;
		if (shop_sel < 0 || !QWL_API_Owns(qwl_catalog[shop_sel].id) || Item_Equipped(&qwl_catalog[shop_sel])) return true;
		it = &qwl_catalog[shop_sel];
		Item_Equip(it);
		UI_Sound(QWL_SND_CONFIRM);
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
	PERSIST(p, shop_sel);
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

static const qwl_navtabs_t shop_subnav = { Shop_TabLabel, SHOP_TABS, Shop_TabNow, Shop_Tab, Shop_TabIcon };

const qwl_page_t page_shop = { .draw = Draw_Shop, .click = Shop_Click, .key = Shop_Key, .scroll = &shop_scroll, .persist = Shop_Persist,
                               .subnav = &shop_subnav };

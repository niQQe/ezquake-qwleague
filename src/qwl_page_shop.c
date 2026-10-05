/*
QWLeague screen — SHOP: covers, frames and portraits, the try-on panel.
*/

#include "qwl_menu.h"

enum {
	HIT_SHTAB0 = QWL_HITS_SHOP, HIT_SHTAB4 = HIT_SHTAB0 + 4,   // categories
	HIT_SHITEM0, HIT_SHITEM_LAST = HIT_SHITEM0 + 119,          // tiles on screen
	HIT_SHBUY, HIT_SHEQUIP, HIT_SHHIDE
};

// ---------------------------------------------------------------------------
// drawing — SHOP: every cover, frame and portrait the web shop sells
// (qwl_catalog.h, generated from its tokens), bought with Runes through the
// site's own endpoints. Category tabs; a grid of tiles grouped by tier, each
// in its rarity's colour; on the right a try-on panel — your own profile card
// wearing the item — with the price and BUY / EQUIP. The grid scrolls; the
// panel stays put.

#define SHOP_TABS      5
static const char *shop_tab_names[SHOP_TABS] = { "FEATURED", "COVERS", "FRAMES", "AVATARS", "LEGACY" };
static const char *rarity_names[5] = { "common", "rare", "epic", "legendary", "mythic" };
static const unsigned rarity_hex[5] = { 0x8b929c, 0x3b9dff, 0xb06bff, 0xf5b21a, 0xff4133 };

static int    shop_tab = 0;
static int    shop_sel = -1;            // catalog index in the try-on panel
static qbool  shop_hide_owned = false;
static qbool  shop_confirm = false;     // BUY pressed once: the next press spends
static float  shop_scroll = 0, shop_scroll_to = 0, shop_scroll_max = 0;
static float  stab2_x = -1, stab2_w = 0;
static int    shop_hit_item[SHOP_HITS_MAX];   // region slot -> catalog index
static float  shop_hover_k[QWL_CATALOG_COUNT];
static float  shop_clip = 0;           // the grid's top edge: tiles fade out above it

static color_t RarityCol(int r, int a) { return QWL_RGB(rarity_hex[bound(0, r, 4)], a); }

static const char *ItemKindLabel(const qwl_item_t *it)
{
	if (it->kind == QWL_KIND_AVATAR) return "PORTRAIT";
	if (it->kind == QWL_KIND_FRAME) return va("%s FRAME", UI_Upper(it->tier));
	return va("%s COVER", UI_Upper(it->tier));
}

static qbool ItemEquipped(const qwl_item_t *it)
{
	qwl_me_t me = QWL_API_Me();
	const char *cur = it->kind == QWL_KIND_COVER ? me.cover_id : it->kind == QWL_KIND_FRAME ? me.frame_id : me.avatar_id;
	return cur[0] && !strcmp(cur, it->id);
}

static void Shop_Tab(int t)
{
	t = (t + SHOP_TABS) % SHOP_TABS;
	if (t != shop_tab) {
		shop_tab = t;
		shop_scroll = shop_scroll_to = 0;
		S_LocalSound("misc/menu1.wav");
	}
}

static void Shop_Select(int i)
{
	if (i != shop_sel) {
		shop_sel = i;
		shop_confirm = false;
		QWL_API_ActionClear();
	}
	S_LocalSound("misc/menu1.wav");
}

// The art of one item in r: a cover full-bleed, a frame round your own
// portrait, a portrait on its own.
// Tiles show the crisp still and play the item only while `live` (hovered):
// a screenful of streams would decode a dozen videos at once.
static void Draw_ItemArt(qwl_rect_t r, const qwl_item_t *it, float alpha, qbool live)
{
	if (it->kind == QWL_KIND_COVER) {
		UI_Pic(r, va("covers/%s", it->id), alpha);
		if (live && it->animated) UI_Stream(r, va("cover-%s", it->id), alpha);
	}
	else if (it->kind == QWL_KIND_FRAME) {
		qwl_me_t me = QWL_API_Me();
		qwl_rect_t f = RCentered(r, min(r.w, r.h) * 0.92f, min(r.w, r.h) * 0.92f);
		qwl_rect_t pr = RCentered(f, f.w * 0.6f, f.w * 0.6f);
		UI_Avatar(pr, me.avatar_id, alpha);
		if (!(live && it->animated && UI_Stream(f, it->id, alpha))) UI_Pic(f, va("frames/%s", it->id), alpha);
	}
	else {
		float d = min(r.w, r.h) * 0.78f;
		UI_Avatar(RCentered(r, d, d), it->id, alpha);
	}
}

// One tile: art on its rarity's light, name, kind, and the price (or OWNED /
// EQUIPPED). Hover lifts it and lights its rim; the selected one keeps the rim.
static void Draw_ShopTile(qwl_rect_t r, int ci, int slot, float dt)
{
	const qwl_item_t *it = &qwl_catalog[ci];
	qbool hot = slot >= 0 && UI_Hover() == HIT_SHITEM0 + slot, sel = (ci == shop_sel);
	qbool owned = QWL_API_Owns(it->id), worn = owned && ItemEquipped(it);
	float k, info = it->kind == QWL_KIND_AVATAR ? 38 : 50;
	qwl_rect_t art, strip;
	const char *rn = rarity_names[bound(0, it->rarity, 4)];

	shop_hover_k[ci] = UI_Ease(shop_hover_k[ci], hot || sel ? 1.0f : 0.0f, dt, 14.0f);
	k = shop_hover_k[ci];
	r.y -= 4 * k;                                                        // lift
	art = Rect(r.x, r.y, r.w, r.h - info);
	strip = Rect(r.x, r.y + r.h - info, r.w, info);

	UI_NineSlice(r, 10, "rr-surface-grad", 1.0f);
	if (it->kind != QWL_KIND_COVER) {
		// a stage for frames and portraits: the rarity's light from below
		UI_Pic(Rect(r.x, r.y, r.w, r.h), va("shop-tint-r-%s", rn), 0.35f + 0.25f * k);
	}
	Draw_ItemArt(it->kind == QWL_KIND_COVER ? Rect(art.x, art.y, art.w, art.w * 4 / 3) : RInset(art, 8), it, owned ? 0.85f : 1.0f, hot);
	if (it->kind == QWL_KIND_COVER) {
		// covers fill the tile; the strip sits on a shade over the art's foot
		UI_Pic(Rect(r.x, strip.y - 40, r.w, 40 + info), "shade-bottom", 0.9f);
	}
	UI_Fill(Rect(r.x + 8, strip.y, r.w - 16, 1), RarityCol(it->rarity, 120));

	{
		qwl_text_t nm = TLabel(9.5f, COL_WHITE), kd = TLabel(7, RarityCol(it->rarity, 255));
		qwl_text_t pr = TS(F_DISPLAY, 12, 0.02f, COL_GOLD);
		float y = strip.y + (it->kind == QWL_KIND_AVATAR ? 9 : 10);
		nm.track = 0.08f; kd.track = 0.25f;
		UI_TextFit(r.x + 10, y, nm, r.w - 20, it->name);
		if (it->kind == QWL_KIND_AVATAR) {
			y += 15;
		}
		else {
			UI_TextAt(r.x + 10, y + 15, kd, ItemKindLabel(it));
			y += 15;
		}
		if (worn) {
			qwl_text_t e = TLabel(7.5f, COL_ACCENT_HOT);
			e.track = 0.25f;
			UI_TextBox(Rect(r.x, y, r.w - 10, 0), e, HA_RIGHT, VA_TOP, "EQUIPPED");
		}
		else if (owned) {
			qwl_text_t o = TLabel(7.5f, COL_WIN);
			o.track = 0.25f;
			UI_TextBox(Rect(r.x, y, r.w - 10, 0), o, HA_RIGHT, VA_TOP, "OWNED");
		}
		else {
			const char *p = FmtThousands(it->price);
			float w = UI_TextWidth(pr, p);
			UI_TextAt(r.x + r.w - 10 - w, y - 1, pr, p);
			UI_Pic(Rect(r.x + r.w - 10 - w - 15, y - 2, 12, 12), "coin", 1.0f);
		}
	}
	if (k > 0.01f) UI_NineSlice(r, 10, va("rim-r-%s", rn), (sel ? 0.95f : 0.6f) * k);
	if (slot >= 0) UI_Region(HIT_SHITEM0 + slot, r);
}

// A section of the grid: a title, then tiles for every catalog item that
// passes `want`, wrapped into rows. Returns the height used.
typedef qbool (*shop_filter_t)(const qwl_item_t *it);
static float Draw_ShopSection(float x, float y, float w, const char *title, shop_filter_t want, qwl_kind_t kind, int *slot, int max_items, float dt)
{
	float tw = kind == QWL_KIND_AVATAR ? 112 : 168, gap = 14;
	float th = kind == QWL_KIND_COVER ? tw * 4 / 3 + 50 : kind == QWL_KIND_FRAME ? tw + 50 : tw + 38;
	int cols = max(1, (int)((w + gap) / (tw + gap))), n = 0, i;
	float y0 = y;
	tw = (w - gap * (cols - 1)) / cols;                             // fill the row exactly
	th = kind == QWL_KIND_COVER ? tw * 4 / 3 + 50 : kind == QWL_KIND_FRAME ? tw + 50 : tw + 38;

	for (i = 0; i < QWL_CATALOG_COUNT; i++) {
		const qwl_item_t *it = &qwl_catalog[i];
		if (!want(it) || (shop_hide_owned && QWL_API_Owns(it->id))) continue;
		if (n == 0 && title) {
			qwl_text_t t = TLabel(11, COL_WHITE);
			float a = Clamp01((y - shop_clip + 10) / 20), old = PushAlpha(a);
			t.track = 0.3f;
			UI_Fill(Rect(x, y - 1, 3, UI_CapHeight(t) + 2), COL_ACCENT);
			UI_TextAt(x + 12, y, t, title);
			PopAlpha(old);
			y += 30;
		}
		if (max_items && n >= max_items) break;
		{
			float tx = x + (n % cols) * (tw + gap), ty = y + (n / cols) * (th + gap);
			if (ty + th > shop_clip + 8 && ty < CH - 37) {
				// rising under the header: fade out rather than overlap it
				float vis = Clamp01((ty + th - shop_clip) / (th * 0.55f));
				float e = HeaderIn(3 + min(n, 18), 0.025f, 0.5f), old = PushAlpha(e * vis * vis);
				int s = *slot < SHOP_HITS_MAX ? (*slot)++ : -1;
				if (s >= 0) shop_hit_item[s] = i;
				qwl_ui.inert = (ty < shop_clip - 4 || ty + th > CH - 37);
				Draw_ShopTile(Rect(tx, ty + 16 * (1 - e), tw, th), i, s, dt);
				qwl_ui.inert = false;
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
	qwl_me_t me = QWL_API_Me();
	qwl_rect_t in = RInset(r, 22);
	int runes = QWL_API_Runes();

	UI_NineSlice(r, 14, "rr-surface-grad", 1.0f);
	if (!it) {
		qwl_text_t t = TLabel(10, COL_FG_DIM);
		t.track = 0.3f;
		UI_TextBox(r, t, HA_CENTER, VA_MIDDLE, "PICK AN ITEM TO TRY IT ON");
		return;
	}
	UI_Pic(r, va("shop-tint-r-%s", rarity_names[bound(0, it->rarity, 4)]), 0.35f);
	{
		qwl_text_t k = TLabel(8.5f, RarityCol(it->rarity, 255)), nm = THead(26, COL_WHITE);
		k.track = 0.3f; nm.track = 0.02f;
		UI_TextAt(in.x, in.y, k, va("%s  -  %s", UI_Upper(rarity_names[bound(0, it->rarity, 4)]), ItemKindLabel(it)));
		UI_TextFit(in.x, in.y + 18, nm, in.w, it->name);
		in.y += 18 + UI_CapHeight(nm) + 22;
	}
	// try-on: your card, this item swapped in
	{
		float cw = min(in.w, 240.0f), ch = cw * 4 / 3;
		qwl_card_t c;
		c.name = me.username; c.avatar = me.avatar_id; c.cover = me.cover_id; c.frame = me.frame_id; c.online = true;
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
		qbool owned = QWL_API_Owns(it->id), worn = owned && ItemEquipped(it);
		qwl_rect_t btn = Rect(in.x, r.y + r.h - 22 - 46, in.w, 46);
		char msg[128];
		qwl_act_state_t st = QWL_API_Action(msg, sizeof(msg));
		if (!owned) {
			qwl_text_t pv = THead(30, COL_GOLD), pl = TLabel(8, COL_FG_DIM);
			const char *p = FmtThousands(it->price);
			float w = UI_TextWidth(pv, p) + 34;
			pl.track = 0.3f;
			UI_Pic(Rect(in.x + (in.w - w) / 2, in.y - 2, 26, 26), "coin", 1.0f);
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

static void Draw_Shop(float dt)
{
	float w = min(CW - 2 * max(48.0f, CW * 0.05f), 1560.0f), x0 = (CW - w) / 2;
	float panel_w = 340, gw = w - panel_w - 28, y, e, old;
	int slot = 0, runes = QWL_API_Runes(), i;
	float top = BAR_H + 30;

	if (shop_sel < 0) {
		for (i = 0; i < QWL_CATALOG_COUNT; i++) if (qwl_catalog[i].featured == 0) shop_sel = i;
	}

	// header (fixed) -----------------------------------------------------
	e = HeaderIn(0, 0, 0.6f); old = PushAlpha(e);
	{
		qwl_text_t k = TLabel(9, COL_ACCENT), t = THead(42, COL_WHITE), b = TBody(13, COL_FG_2);
		k.track = 0.45f; t.track = 0.01f;
		UI_TextAt(x0 + 30 * (1 - e), top, k, "SEASON 1  -  COSMETICS");
		UI_TextAt(x0 + 30 * (1 - e), top + 20, t, "SHOP");
		UI_TextAt(x0 + 30 * (1 - e), top + 20 + UI_CapHeight(t) + 16, b, "Covers, frames and portraits. Paid in Runes, earned in every ranked match.");
	}
	{
		// balance + get runes
		qwl_rect_t gb = Rect(x0 + w - 150, top + 14, 150, 40);
		qwl_text_t v = THead(22, COL_GOLD), l = TLabel(8, COL_FG_DIM);
		const char *amt = runes >= 0 ? FmtThousands(runes) : "-";
		float bw = UI_TextWidth(v, amt) + 30 + 58, bx = gb.x - 14 - bw;
		l.track = 0.3f;
		UI_NineSlice(Rect(bx, gb.y, bw, gb.h), 8, "rr-surface-2", 1.0f);
		UI_NineSlice(Rect(bx, gb.y, bw, gb.h), 8, "rim-r-legendary", 0.35f);
		UI_Pic(Rect(bx + 12, gb.y + gb.h / 2 - 10, 20, 20), "coin", 1.0f);
		UI_TextBox(Rect(bx + 40, gb.y, 0, gb.h), v, HA_LEFT, VA_MIDDLE, amt);
		UI_TextBox(Rect(bx, gb.y, bw - 12, gb.h), l, HA_RIGHT, VA_MIDDLE, "RUNES");
		UI_Button(HIT_SHRUNES, gb, BTN_MUTED, "GET RUNES", 0);
	}
	PopAlpha(old);

	// tabs + hide owned (fixed) ------------------------------------------
	e = HeaderIn(1, 0.06f, 0.6f); old = PushAlpha(e);
	{
		qwl_rect_t bar = Rect(x0, top + 96, w, 34);
		qwl_text_t t = THead(15, COL_FG_DIM);
		float x = bar.x, tx = 0, tw = 0;
		t.track = 0.08f;
		for (i = 0; i < SHOP_TABS; i++) {
			float tw2 = UI_TextWidth(t, shop_tab_names[i]);
			t.color = i == shop_tab ? COL_WHITE : UI_Hover() == HIT_SHTAB0 + i ? COL_FG : COL_FG_DIM;
			UI_TextBox(Rect(x, bar.y, tw2, bar.h - 4), t, HA_LEFT, VA_MIDDLE, shop_tab_names[i]);
			UI_Region(HIT_SHTAB0 + i, Rect(x - 12, bar.y, tw2 + 24, bar.h));
			if (i == shop_tab) { tx = x; tw = tw2; }
			x += tw2 + 34;
		}
		if (stab2_x < 0) { stab2_x = tx; stab2_w = tw; }
		stab2_x = UI_Ease(stab2_x, tx, dt, 16.0f);
		stab2_w = UI_Ease(stab2_w, tw, dt, 16.0f);
		UI_Pic(Rect(bar.x, bar.y + bar.h - 1, bar.w, 1), "line-fade", 0.5f);
		UI_Pic(Rect(stab2_x + stab2_w / 2 - 50, bar.y + bar.h - 14, 100, 20), "glow-line", 0.9f);
		UI_Fill(Rect(stab2_x, bar.y + bar.h - 3, stab2_w, 3), COL_ACCENT);
		{
			qwl_text_t h = TLabel(9, shop_hide_owned ? COL_WHITE : COL_FG_2);
			float hw = UI_TextWidth(h, "HIDE OWNED");
			qwl_rect_t sw = Rect(bar.x + gw - 40, bar.y + 7, 40, 20);
			h.track = 0.2f;
			hw = UI_TextWidth(h, "HIDE OWNED");
			UI_TextBox(Rect(sw.x - 12 - hw, bar.y, hw, bar.h - 4), h, HA_LEFT, VA_MIDDLE, "HIDE OWNED");
			UI_NineSlice(sw, 10, shop_hide_owned ? "rr-accent" : "rr-button-dark-hot", 1.0f);
			UI_Circle(shop_hide_owned ? sw.x + sw.w - 10 : sw.x + 10, sw.y + 10, 7, COL_WHITE);
			UI_Region(HIT_SHHIDE, Rect(sw.x - 18 - hw, bar.y, hw + 18 + sw.w, bar.h));
		}
	}
	PopAlpha(old);

	// the grid (scrolls) ---------------------------------------------------
	shop_scroll_to = bound(0, shop_scroll_to, shop_scroll_max);
	shop_scroll = UI_Ease(shop_scroll, shop_scroll_to, dt, 14.0f);
	{
		float gy0 = top + 154, h = 0;
		shop_clip = gy0;
		y = gy0 - shop_scroll;
		// a hard edge under the tabs (and above the footer): the grid scrolls
		// beneath them rather than over them
		UI_ClipBegin(Rect(x0 - 12, gy0 - 8, gw + 24, CH - 37 - (gy0 - 8)));
		switch (shop_tab) {
			case 0:
				h += Draw_ShopSection(x0, y + h, gw, "PREMIUM COLLECTION  -  SEASON 1 ONLY", F_Premium, QWL_KIND_COVER, &slot, 0, dt);
				h += Draw_ShopSection(x0, y + h, gw, "SIGNATURE FRAMES", F_Signature, QWL_KIND_FRAME, &slot, 0, dt);
				h += Draw_ShopSection(x0, y + h, gw, "LIVING COVERS", F_Living, QWL_KIND_COVER, &slot, 12, dt);
				break;
			case 1:
				h += Draw_ShopSection(x0, y + h, gw, "PREMIUM", F_Premium, QWL_KIND_COVER, &slot, 0, dt);
				h += Draw_ShopSection(x0, y + h, gw, "LIVING", F_Living, QWL_KIND_COVER, &slot, 0, dt);
				h += Draw_ShopSection(x0, y + h, gw, "STATIC", F_Static, QWL_KIND_COVER, &slot, 0, dt);
				break;
			case 2:
				h += Draw_ShopSection(x0, y + h, gw, "SIGNATURE", F_Signature, QWL_KIND_FRAME, &slot, 0, dt);
				h += Draw_ShopSection(x0, y + h, gw, "STANDARD", F_StdFrame, QWL_KIND_FRAME, &slot, 0, dt);
				h += Draw_ShopSection(x0, y + h, gw, "BASIC", F_Basic, QWL_KIND_FRAME, &slot, 0, dt);
				break;
			case 3:
				h += Draw_ShopSection(x0, y + h, gw, "PORTRAITS", F_Avatar, QWL_KIND_AVATAR, &slot, 0, dt);
				break;
			default:
				h += Draw_ShopSection(x0, y + h, gw, "LEGACY COVERS", F_Legacy, QWL_KIND_COVER, &slot, 0, dt);
				break;
		}
		if (h == 0) {
			qwl_text_t t = TLabel(10, COL_FG_DIM);
			t.track = 0.3f;
			UI_TextBox(Rect(x0, gy0 + 60, gw, 0), t, HA_CENTER, VA_TOP, "YOU OWN EVERYTHING HERE");
		}
		UI_ClipEnd();
		shop_scroll_max = max(0.0f, h - (CH - 37 - gy0) + 20);
		// the grid passes under the header: fade it out there and into the footer
		if (shop_scroll_max > 0) UI_Pic(Rect(0, CH - 37 - 48, x0 + gw + 14, 48), "shade-bottom", 0.85f);
	}

	// try-on panel (fixed) ---------------------------------------------------
	e = HeaderIn(2, 0.06f, 0.6f); old = PushAlpha(e);
	Draw_ShopPanel(Rect(x0 + w - panel_w + 20 * (1 - e), top + 154, panel_w, CH - 37 - 22 - (top + 154)));
	PopAlpha(old);
}

// ---------------------------------------------------------------------------
// the page

static qbool Shop_Click(int id)
{
	if (id >= HIT_SHTAB0 && id <= HIT_SHTAB4) Shop_Tab(id - HIT_SHTAB0);
	else if (id >= HIT_SHITEM0 && id <= HIT_SHITEM_LAST) Shop_Select(shop_hit_item[id - HIT_SHITEM0]);
	else if (id == HIT_SHHIDE) { shop_hide_owned = !shop_hide_owned; shop_scroll = shop_scroll_to = 0; S_LocalSound("misc/menu1.wav"); }
	else if (id == HIT_SHBUY) {
		if (shop_sel < 0 || QWL_API_Action(NULL, 0) == QWL_ACT_BUSY) return true;
		// press once to arm, again to spend
		if (!shop_confirm) { shop_confirm = true; QWL_API_ActionClear(); S_LocalSound("misc/menu1.wav"); }
		else { shop_confirm = false; QWL_API_Buy(qwl_catalog[shop_sel].id); S_LocalSound("misc/menu2.wav"); }
	}
	else if (id == HIT_SHEQUIP) {
		const qwl_item_t *it;
		if (shop_sel < 0 || !QWL_API_Owns(qwl_catalog[shop_sel].id) || ItemEquipped(&qwl_catalog[shop_sel])) return true;
		it = &qwl_catalog[shop_sel];
		QWL_API_Equip(it->kind == QWL_KIND_AVATAR ? it->id : NULL, it->kind == QWL_KIND_COVER ? it->id : NULL, it->kind == QWL_KIND_FRAME ? it->id : NULL);
		S_LocalSound("misc/menu2.wav");
	}
	else return false;
	return true;
}

static qbool Shop_Key(int key, wchar unichar)
{
	if (key == K_LEFTARROW || key == K_RIGHTARROW) { Shop_Tab(shop_tab + (key == K_RIGHTARROW ? 1 : -1)); return true; }
	return false;
}

static void Shop_Scroll(float units)
{
	shop_scroll_to = Scroll_By(shop_scroll_to, units, shop_scroll_max);
}

static void Shop_Persist(qwl_persist_t *p)
{
	PERSIST(p, shop_tab);
	PERSIST(p, shop_sel);
	PERSIST(p, shop_hide_owned);
}

const qwl_page_t page_shop = { .draw = Draw_Shop, .click = Shop_Click, .key = Shop_Key, .scroll = Shop_Scroll, .persist = Shop_Persist };

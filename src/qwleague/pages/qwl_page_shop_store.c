/*
QWLeague screen — SHOP's STORE, its landing page (qwl_page_shop.h): SHOP and
your Runes; the season's premium collection, its covers fanned beside its
words, the vault's facets moving on it; a tile for each kind showing it off
(covers side by side, frames and avatars a honeycomb at their art's pixels),
pressed to open it; the legacy covers in a slim band. A cover pressed opens
its kind's page with it picked.
*/

#include "qwl_page_shop.h"

#define HERO_H       250
#define HERO_CARDS   6
#define CAT_H        300
#define CAT_FOOT     86     // a kind's tile: its words under the stage
#define LEGACY_H     124
#define LAND_GAP     18

// A block of the landing page coming in, the i-th: faded and risen into place.
static float Land_In(int i, float *old)
{
	float e = HeaderIn(3 + i, 0.06f, 0.55f);
	*old = PushAlpha(e);
	return 18 * (1 - e);
}

// The page's head, level with your Runes: SHOP, and what's in it.
static void Draw_LandHead(float x, float y)
{
	qwl_text_t t = THead(30, COL_WHITE), sub = TBody(13, COL_FG_DIM);
	t.track = 0.02f;
	UI_TextAt(x, y + 4, t, "SHOP");
	UI_TextAt(x, y + 4 + UI_CapHeight(t) + 12, sub, "Covers, frames and avatars for your card. Bought with Runes, earned every match.");
}

// The premium covers fanned out on the hero's right: the middle one in front,
// each further out smaller and lower; the one under the pointer lifted and
// brought to the front.
static void Draw_HeroFan(qwl_rect_t area, int *slot)
{
	int ci[HERO_CARDS], n = Shop_Pick(ShopF_Premium, ci, HERO_CARDS), order[HERO_CARDS], slots[HERO_CARDS], i, j, top = -1;
	float ch = area.h, cw = ch * 308 / 416, step, mid = (n - 1) / 2.0f;

	if (n <= 0) return;
	step = n > 1 ? min(cw * 0.78f, (area.w - cw) / (n - 1)) : 0;
	for (i = 0; i < n; i++) {
		order[i] = i;
		slots[i] = Shop_Slot(slot, ci[i]);
		if (slots[i] >= 0 && UI_Hover() == HIT_SHITEM0 + slots[i]) top = i;
	}
	for (i = 1; i < n; i++) {   // the outermost first, so the middle lands in front
		for (j = i; j > 0 && fabsf(order[j] - mid) > fabsf(order[j - 1] - mid); j--) {
			int t = order[j];
			order[j] = order[j - 1];
			order[j - 1] = t;
		}
	}
	for (i = 0; i <= n; i++) {
		int c = i < n ? order[i] : top;
		float d, k, sc, w, h, cx, cy;
		if (c < 0 || (i < n && c == top)) continue;   // (the one under the pointer last, in front)
		d = fabsf(c - mid);
		k = slots[c] >= 0 ? UI_HoverK(HIT_SHITEM0 + slots[c]) : 0;
		sc = (1 - 0.08f * d) * (1 + 0.05f * k);
		w = cw * sc;
		h = ch * sc;
		cx = area.x + (area.w - (cw + step * (n - 1))) / 2 + cw / 2 + step * c;
		cy = area.y + area.h / 2 + 5 * d * d - 12 * k;
		Shop_CoverCard(Rect(cx - w / 2, cy - h / 2, w, h), ci[c], k > 0.5f);
		if (QWL_API_Owns(qwl_catalog[ci[c]].id)) Shop_OwnedTag(cx - w / 2 + 8, cy - h / 2 + 8, 0.8f, Item_Equipped(&qwl_catalog[ci[c]]));
		if (slots[c] >= 0) UI_Region(HIT_SHITEM0 + slots[c], Rect(cx - w / 2, cy - h / 2, w, h));
	}
}

// The season's premium collection, the landing page's hero: a warm plate
// edged in brass, the vault's facets moving on it, its words on the left, the covers fanned on the right.
static void Draw_LandHero(qwl_rect_t r, int *slot)
{
	qwl_text_t eye = TLabel(9, COL_BRASS), t = THead(36, COL_WHITE), body = TBody(14, COL_FG_DIM), pr = TS(F_DISPLAY, 18, 0.01f, COL_CREAM);
	float x = r.x + 40, tw = r.w * 0.38f, y = r.y + 40, rad = 16;
	qwl_rect_t btn = Rect(x, r.y + r.h - 36 - 42, 210, 42);
	int ci[HERO_CARDS], n = Shop_Pick(ShopF_Premium, ci, HERO_CARDS), i, from = 0;

	for (i = 0; i < n; i++) {
		int price = Shop_Price(&qwl_catalog[ci[i]]);
		if (!QWL_API_OnSale(qwl_catalog[ci[i]].id)) continue;
		if (!from || price < from) from = price;
	}
	UI_Drop(r, 26, 0.6f);
	UI_NineSliceTint(r, rad, "rr-white", COL_PCARD, 1.0f);
	Shop_Facets(r, rad);   // the covers page's vault's moving facets
	UI_ClipBegin(r);
	UI_PicTint(Rect(r.x + r.w * 0.35f, r.y - r.h * 0.6f, r.w * 0.75f, r.h * 2.2f), "glow-white", COL_BRASS, 0.12f);
	UI_PicTint(Rect(r.x - r.w * 0.2f, r.y - r.h * 0.5f, r.w * 0.6f, r.h * 2.0f), "glow-white", COL_EMBER_HALO, 0.05f);
	UI_ClipEnd();
	UI_NineSliceTint(r, rad, "rim-white", COL_BRASS, 0.5f);

	eye.track = 0.35f;
	t.track = 0.01f;
	UI_TextAt(x, y, eye, va("SEASON %d  -  LIMITED", QWL_CATALOG_SEASON));
	y += UI_CapHeight(eye) + 16;
	UI_TextFit(x, y, t, tw, "PREMIUM COLLECTION");
	y += UI_CapHeight(t) + 20;
	UI_Paragraph(x, y, body, tw, 20, va("%d hand-made covers. They leave the shop for good when Season %d ends.", n, QWL_CATALOG_SEASON));
	UI_Button(HIT_SHHERO, btn, BTN_PRIMARY, "VIEW COLLECTION", 0.2f);
	if (from > 0) {
		float fx = btn.x + btn.w + 24, fy = btn.y + btn.h / 2;
		qwl_text_t f = TLabel(8, COL_FG_DIM);
		f.track = 0.3f;
		fx += UI_TextAt(fx, fy - UI_CapHeight(f) / 2, f, "FROM") + 10;
		UI_Pic(Rect(fx, fy - 9, 18 * QWL_RUNE_ASPECT, 18), "rune", 1.0f);
		UI_TextAt(fx + 18 * QWL_RUNE_ASPECT + 8, fy - UI_CapHeight(pr) / 2, pr, FmtThousands(from));
	}

	Draw_HeroFan(Rect(r.x + r.w * 0.44f, r.y + 22, r.w * 0.56f - 30, r.h - 44), slot);
}

// A kind's showcase: its best side by side, the middle in front; hovered,
// they spread and the middle one plays.
static void Draw_CatCovers(qwl_rect_t st, float k)
{
	int ci[3], n = 0;
	float ch = st.h - 36, cw = ch * 308 / 416, spread = cw * 0.66f + 22 * k, sw = cw * 0.84f, sh = ch * 0.84f;
	n += Shop_Pick(ShopF_Static, ci, 2);
	n += Shop_Pick(ShopF_Living, ci + n, 1);
	if (n < 3) return;
	Shop_CoverCard(Rect(st.x + st.w / 2 - spread - sw / 2, st.y + (st.h - sh) / 2 + 8, sw, sh), ci[0], false);
	Shop_CoverCard(Rect(st.x + st.w / 2 + spread - sw / 2, st.y + (st.h - sh) / 2 + 8, sw, sh), ci[1], false);
	Shop_CoverCard(Rect(st.x + (st.w - cw) / 2, st.y + (st.h - ch) / 2 - 4 * k, cw, ch), ci[2], k > 0.5f);
}

// A stage filled with round art at its own pixels (side d at most): a
// honeycomb of as many as fit, rows staggered, drawn apart a touch as it's
// hovered; draw(i, r) draws the i-th of n in r.
typedef void (*shop_comb_t)(int i, qwl_rect_t r);
static void Draw_Comb(qwl_rect_t st, float d, int n, float k, shop_comb_t draw)
{
	float px = d * 1.04f + 6 * k, py = d * 0.9f + 4 * k;
	int cols = max(1, (int)((st.w - d) / px) + 1), rows = max(1, (int)((st.h - d) / py) + 1), r, c, i = 0;
	float x0 = st.x + (st.w - (d + px * (cols - 1) + px / 2)) / 2, y0 = st.y + (st.h - (d + py * (rows - 1))) / 2;

	for (r = 0; r < rows; r++) {
		for (c = 0; c < cols && i < n; c++, i++)
			draw(i, Rect(x0 + c * px + (r % 2) * px / 2, y0 + r * py, d, d));
	}
}

#define COMB_MAX 40
TRANSIENT static int comb_ci[COMB_MAX];   // the items a showcase's honeycomb draws, this frame

static void Comb_Frame(int i, qwl_rect_t r)
{
	Draw_ItemArt(r, &qwl_catalog[comb_ci[i]], 1.0f, false);
}

static void Comb_Avatar(int i, qwl_rect_t r)
{
	UI_Circle(r.x + r.w / 2, r.y + r.h / 2, r.w / 2 + 3, COL_BG);
	UI_Avatar(RInset(r, 1), qwl_catalog[comb_ci[i]].id, 1.0f);
}

static void Draw_CatFrames(qwl_rect_t st, float k)
{
	float d = min(st.h * 0.42f, Shop_Native(ART_FRAME));   // two rows of four
	Draw_Comb(st, d, Shop_Pick(ShopF_NewFrame, comb_ci, COMB_MAX), k, Comb_Frame);
}

static void Draw_CatAvatars(qwl_rect_t st, float k)
{
	float d = min(st.h * 0.4f, Shop_Native(ART_AVATAR));
	Draw_Comb(st, d, Shop_Pick(ShopF_Avatar, comb_ci, COMB_MAX), k, Comb_Avatar);
}

// One kind's tile on the landing page: its showcase on a stage, then its
// name, how many and how many you own, and BROWSE ALL, lit as it's hovered.
static void Draw_LandCat(qwl_rect_t r, int c)
{
	const shop_cat_t *cat = &shop_cats[c];
	float k = UI_HoverK(HIT_SHCAT0 + c), rad = 14;
	qwl_rect_t stage = Rect(r.x, r.y, r.w, r.h - CAT_FOOT);
	qwl_text_t t = THead(20, COL_WHITE), sub = TBody(12, COL_FG_DIM), go = TLabel(9, ColorMix(COL_FG_DIM, COL_ACCENT_HOT, k));
	int owned, n = Shop_Count(cat->want, &owned);
	float gw;

	UI_GrowBeginK(r, UI_HoverKQuick(HIT_SHCAT0 + c));
	UI_Drop(r, 20, 0.5f);
	UI_NineSliceTint(r, rad, "rr-white", COL_SURFACE, 1.0f);
	UI_ClipBegin(stage);
	UI_NineSliceTint(r, rad, "rr-white", COL_SURFACE_2, 0.5f);
	UI_PicTint(Rect(r.x - r.w * 0.1f, stage.y + stage.h * 0.05f, r.w * 1.2f, stage.h * 1.1f), "glow-white", COL_WHITE, 0.04f + 0.05f * k);
	UI_PicTint(Rect(r.x + r.w * 0.15f, stage.y + stage.h * 0.55f, r.w * 0.7f, stage.h * 0.9f), "glow-accent", COL_WHITE, 0.12f * k);
	switch (c) {
		case 0: Draw_CatCovers(RInsetXY(stage, 16, 14), k); break;
		case 1: Draw_CatFrames(RInsetXY(stage, 16, 14), k); break;
		default: Draw_CatAvatars(RInsetXY(stage, 16, 14), k); break;
	}
	UI_ClipEnd();
	UI_Fill(Rect(r.x, stage.y + stage.h, r.w, 1), QWL_RGB(QWL_HEX_BORDER, 128));

	t.track = 0.02f;
	go.track = 0.25f;
	UI_TextAt(r.x + 22, stage.y + stage.h + 22, t, cat->title);
	UI_TextAt(r.x + 22, stage.y + stage.h + 22 + UI_CapHeight(t) + 14, sub, va("%d %s  -  you own %d", n, cat->unit, owned));
	gw = UI_TextWidth(go, "BROWSE ALL");
	UI_TextAt(r.x + r.w - 22 - 14 - gw - 6 * k, stage.y + stage.h + 30, go, "BROWSE ALL");
	UI_PicTint(Rect(r.x + r.w - 22 - 12 + 4 * k, stage.y + stage.h + 27, 12, 12), "icon-chevron", ColorMix(COL_FG_DIM, COL_ACCENT_HOT, k),
	           1.0f);

	UI_NineSliceTint(r, rad, "rim-white", COL_BORDER, 0.6f);
	if (k > 0) UI_NineSlice(r, rad, "rim-accent", 0.9f * k);
	UI_Region(HIT_SHCAT0 + c, r);
	UI_GrowEnd();
}

// The beta-era covers: a slim band, its words on the left, its covers in a
// row on the right rising out of its foot.
static void Draw_LandLegacy(qwl_rect_t r)
{
	const shop_cat_t *cat = &shop_cats[3];
	float k = UI_HoverK(HIT_SHCAT0 + 3), rad = 14, ch = r.h * 1.15f, cw = ch * 308 / 416, x, gw;
	int ci[16], n = Shop_Pick(ShopF_Legacy, ci, 16), owned, total = Shop_Count(ShopF_Legacy, &owned), i;
	qwl_text_t t = THead(20, COL_WHITE), sub = TBody(12, COL_FG_DIM), go = TLabel(9, ColorMix(COL_FG_DIM, COL_ACCENT_HOT, k));

	UI_GrowBeginK(r, UI_HoverKQuick(HIT_SHCAT0 + 3));
	UI_Drop(r, 20, 0.5f);
	UI_NineSliceTint(r, rad, "rr-white", COL_SURFACE, 1.0f);
	UI_ClipBegin(RInsetXY(r, 0, 1));
	for (i = 0, x = r.x + r.w * 0.36f; i < n && x + cw < r.x + r.w - 24; i++, x += cw + 12)
		Shop_CoverCard(Rect(x, r.y + 22 - 10 * k * (i % 2 ? 0.6f : 1.0f), cw, ch), ci[i], false);
	UI_ClipEnd();

	t.track = 0.02f;
	go.track = 0.25f;
	UI_TextAt(r.x + 28, r.y + 34, t, cat->title);
	UI_TextAt(r.x + 28, r.y + 34 + UI_CapHeight(t) + 14, sub, va("%s  %d %s, you own %d.", cat->blurb, total, cat->unit, owned));
	gw = UI_TextWidth(go, "BROWSE ALL");
	UI_TextAt(r.x + 28 + 6 * k, r.y + r.h - 32, go, "BROWSE ALL");
	UI_PicTint(Rect(r.x + 28 + gw + 8 + 10 * k, r.y + r.h - 35, 12, 12), "icon-chevron", ColorMix(COL_FG_DIM, COL_ACCENT_HOT, k), 1.0f);

	UI_NineSliceTint(r, rad, "rim-white", COL_BORDER, 0.6f);
	if (k > 0) UI_NineSlice(r, rad, "rim-accent", 0.9f * k);
	UI_Region(HIT_SHCAT0 + 3, r);
	UI_GrowEnd();
}

float ShopStore_Draw(float x, float y, float w, int *slot)
{
	float y0 = y, old, dy, cw = (w - 2 * LAND_GAP) / 3;
	int c;

	dy = Land_In(0, &old);
	Draw_LandHead(x, y + dy);
	Shop_Wallet(x + w, y + dy);
	PopAlpha(old);
	y += 48 + 22;

	dy = Land_In(1, &old);
	Draw_LandHero(Rect(x, y + dy, w, HERO_H), slot);
	PopAlpha(old);
	y += HERO_H + LAND_GAP;

	for (c = 0; c < 3; c++) {
		dy = Land_In(2 + c, &old);
		Draw_LandCat(Rect(x + c * (cw + LAND_GAP), y + dy, cw, CAT_H), c);
		PopAlpha(old);
	}
	y += CAT_H + LAND_GAP;

	dy = Land_In(5, &old);
	Draw_LandLegacy(Rect(x, y + dy, w, LEGACY_H));
	PopAlpha(old);
	y += LEGACY_H + 30;
	return y - y0;
}


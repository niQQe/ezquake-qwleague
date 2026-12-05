/*
The SHOP page's insides, shared by its files and no one else (the screen
sees page_shop):

  qwl_page_shop.c        the page: its tabs, a kind's grid, the covers'
                         premium vault, the showroom, your Runes, the clicks
  qwl_page_shop_store.c  STORE, the landing page: the premium collection,
                         a showcase for each kind
*/
#ifndef QWL_PAGE_SHOP_H
#define QWL_PAGE_SHOP_H

#include "qwl_menu.h"

#define SHOP_HITS_MAX  120   // tiles on screen with regions
#define SHOP_CATS      4     // the landing page's kinds: covers, frames, avatars, legacy
#define SHOP_TIERS_MAX 3     // a kind's tiers, its page's chips (ALL besides)
#define SHOP_VAULT_MAX 8     // the covers page's premium vault: its covers at most

// regions: one id space for the page
enum {
	HIT_SHITEM0 = QWL_HITS_SHOP, HIT_SHITEM_LAST = HIT_SHITEM0 + SHOP_HITS_MAX - 1,   // tiles on screen
	HIT_SHBUY, HIT_SHEQUIP,
	HIT_SHCAT0, HIT_SHCAT_LAST = HIT_SHCAT0 + SHOP_CATS - 1,   // the landing page's kinds
	HIT_SHHERO,                                                // ...its premium collection's button
	HIT_SHTIER0, HIT_SHTIER_LAST = HIT_SHTIER0 + SHOP_TIERS_MAX,           // a kind's page's chips: ALL, its tiers
	HIT_SHVAULT0, HIT_SHVAULT_LAST = HIT_SHVAULT0 + SHOP_VAULT_MAX - 1,   // the vault's buttons
	HIT_SHOUT, HIT_SHCLOSE, HIT_SHPREV, HIT_SHNEXT                        // the showroom: outside it, its cross, its steps
};
typedef char shop_hits_fit[(int)HIT_SHNEXT < (int)QWL_HITS_PROFILE ? 1 : -1];   // its ids stay under the next page's

// Which items are in a set (the catalog's, qwl_catalog.h): a kind, a tier.
typedef qbool (*shop_filter_t)(const qwl_item_t *it);
qbool ShopF_Premium(const qwl_item_t *it);     // the season's premium covers
qbool ShopF_Living(const qwl_item_t *it);      // ...its living covers (legacy ones out)...
qbool ShopF_Static(const qwl_item_t *it);      // ...its still ones
qbool ShopF_Legacy(const qwl_item_t *it);      // the beta-era covers
qbool ShopF_Signature(const qwl_item_t *it);   // the frames by tier
qbool ShopF_StdFrame(const qwl_item_t *it);
qbool ShopF_Avatar(const qwl_item_t *it);      // every avatar

// A kind's tier: its chip's label, what's in it.
typedef struct {
	const char   *label;
	shop_filter_t want;
} shop_tier_t;

// The kinds, as the landing page shows them and their pages head themselves.
typedef struct {
	const char        *title, *blurb, *unit;   // unit: what one is called, counted ("covers")
	shop_filter_t      want;
	int                tab;
	const shop_tier_t *tiers;                  // its grid's tiers, in order (SHOP_TIERS_MAX at most)
	int                ntiers;
	shop_filter_t      band;                   // what's shown off in a band over the grid (NULL: none)
} shop_cat_t;
extern const shop_cat_t shop_cats[SHOP_CATS];   // covers, frames, avatars, legacy (qwl_page_shop.c)

#define ART_FRAME  256.0f   // the art's own pixels: a frame's side...
#define ART_AVATAR 128.0f   // ...an avatar's

// qwl_page_shop.c, main thread:
// - how many items pass want, and how many of those you own (owned may be NULL);
// - up to n catalog indices passing want into out (the featured first, in
//   their order, then the catalog's); how many;
// - a pressable tile's region slot for catalog item ci, the next of *slot
//   (-1 once they're all taken: drawn, not pressable, said once);
// - the canvas units px of art fill at most here (drawn larger, it blurs);
// - a cover as a card standing on its own (r: 308:416; playing while live);
// - the tag on an item you own, its top left at (x, y), at scale s (EQUIPPED: worn);
// - the vault's moving facets over r, rad its corners' round;
// - your Runes' chip, right-aligned at (right, y); its height and the gap under it.
int   Shop_Count(shop_filter_t want, int *owned);
int   Shop_Pick(shop_filter_t want, int *out, int n);
int   Shop_Slot(int *slot, int ci);
int   Shop_Price(const qwl_item_t *it);   // what it costs: the server's price once in (QWL_API_Price), else the catalog's
float Shop_Native(float px);
void  Shop_CoverCard(qwl_rect_t r, int ci, qbool live);
void  Shop_OwnedTag(float x, float y, float s, qbool worn);
void  Shop_Facets(qwl_rect_t r, float rad);
float Shop_Wallet(float right, float y);

// qwl_page_shop_store.c: STORE from (x, y), w wide, its tiles' regions from
// *slot on; its height. Main thread.
float ShopStore_Draw(float x, float y, float w, int *slot);

#endif

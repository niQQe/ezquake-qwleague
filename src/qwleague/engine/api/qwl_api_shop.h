/*
QWLeague API client: the public interface's part for the shop: Runes, what
you own, buying and wearing, a match's reward (qwl_api_shop.c). Part of
qwl_api.h, which includes it (after what it needs): include that, not this.
*/
#ifndef QWL_API_SHOP_H
#define QWL_API_SHOP_H

#ifndef QWL_API_H
#error "qwl_api_shop.h is a part of qwl_api.h: include that"
#endif

// Shop: GET /api/shop/balance (runes + what this account owns), refetched
// when stale or after a purchase (a purchase's answer in it at once).
// Runes < 0 while unknown.
int   QWL_API_Runes(void);
qbool QWL_API_Owns(const char *cosmetic_id);
int   QWL_API_OwnedGen(void);   // bumped whenever what's owned comes back: redo what's made from QWL_API_Owns only then
// An item's price as the server sells it (GET /api/shop/packs' catalog,
// fetched when due): mirror (the client's own, qwl_catalog.c's) till that's
// in, or when it doesn't name the item (NULL too). Main thread.
int   QWL_API_Price(const char *cosmetic_id, int mirror);
// Whether the server sells an item now, by the same list: false when it doesn't
// know the item, or its season or event isn't on. True till the list is in
// (NULL is never sold). Main thread.
qbool QWL_API_OnSale(const char *cosmetic_id);
// Buy (POST /api/shop/spend) / equip (POST /api/me/cosmetics, which takes all
// four ids: pass NULL to keep what's on). One action at a time; its outcome:
typedef enum { QWL_ACT_IDLE, QWL_ACT_BUSY, QWL_ACT_OK, QWL_ACT_FAILED } qwl_act_state_t;
void  QWL_API_Buy(const char *cosmetic_id);
void  QWL_API_Equip(const char *avatar_id, const char *cover_id, const char *frame_id);
qwl_act_state_t QWL_API_Action(char *msg, size_t n);   // message for OK / FAILED
void  QWL_API_ActionClear(void);
// What this account earned for a finished match: GET /api/shop/reward/<id>
// (id: the series' recorded match, its report's) — the ledger's own row, so
// the amount credited. runes 0: nothing (not paid — capped for the day, a
// forfeit, a test match, a fixture — or not landed yet: asked again every
// QWL_REWARD_POLL seconds while asked for). id <= 0, or no one signed in:
// nothing asked (*out zeroed: EMPTY). The account's (another account's
// answer dropped). Main thread.
#define QWL_REWARD_POLL 3
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;
	int   runes, balance;     // balance: the account's after it (-1: not said)
	char  event[40];          // the event that boosted it ("": none)...
	float multiplier;         // ...this many times (0: none)
	char  error[QWL_ERROR_LEN];
} qwl_reward_t;
void  QWL_API_MatchReward(int match_id, qwl_reward_t *out);

#endif

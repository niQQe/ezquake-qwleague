/*
QWLeague API client: runes, what the player owns, buying and equipping. The client's shape and
the shared machinery: qwl_api_internal.h.
*/

#include "quakedef.h"
#include "qwl_api.h"
#include "qwl_api_internal.h"
#include "qwl_host.h"

#include <limits.h>

// GET /api/shop/balance: the account's runes and what it owns, a snapshot
// fresh for 30 s, fetched again after a purchase.
#define SHOP_OWNED_MAX 512
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;
	int   runes, owned_n;
	char  owned[SHOP_OWNED_MAX][40];
	char  error[QWL_ERROR_LEN];
} shop_t;

static void Parse_Shop(json_t *root, void *out)
{
	shop_t *S = (shop_t *)out;
	json_t *v;
	size_t i;
	S->runes = QWLA_JInt(root, "runes");
	json_array_foreach(json_object_get(root, "owned"), i, v) {
		if (!json_is_string(v)) continue;
		if (S->owned_n >= SHOP_OWNED_MAX) {
			QWL_TableFull("owned cosmetics (SHOP_OWNED_MAX)", SHOP_OWNED_MAX);
			break;
		}
		strlcpy(S->owned[S->owned_n++], json_string_value(v), sizeof(S->owned[0]));
	}
}

static qwla_cache_t kc_shop = QWLA_CACHE_ME(shop_t, Parse_Shop, 30);
static shop_t       shop;   // the main thread's copy, refreshed when the snapshot changes

// The balance and what's owned (fetched when due); NULL while it isn't in, or
// no one's signed in. Main thread. Not mocked (qwl_mock_loading): nothing
// waits on it to draw.
static const shop_t *Shop(void)
{
	qbool in;
	SDL_LockMutex(qwla_mutex);
	if ((in = (qwla_session[0] != '\0'))) {
		const shop_t *s = (const shop_t *)QWLA_CacheWant(&kc_shop, "me", "/api/shop/balance")->data;
		if (s->gen != shop.gen) shop = *s;
	}
	SDL_UnlockMutex(qwla_mutex);
	return in && shop.state == QWL_LADDER_READY ? &shop : NULL;
}

// GET /api/shop/reward/<id>: a match's payout to this account. A count out of
// range isn't one (nothing paid, the balance not said); an event's boost is
// kept only with its name and a sane multiplier.
#define REWARD_MAX      1000000      // a match's runes: more than this isn't one
#define REWARD_MULT_MAX 100.0        // an event's boost: more than this isn't one

static void Parse_Reward(json_t *root, void *out)
{
	qwl_reward_t *R = (qwl_reward_t *)out;
	json_t *ev = json_object_get(root, "event"), *bal = json_object_get(root, "balance");
	json_int_t runes = json_integer_value(json_object_get(root, "runes")), b = json_integer_value(bal);
	double mult = json_number_value(json_object_get(ev, "multiplier"));   // (0 when it isn't a number)
	R->runes = runes > 0 && runes <= REWARD_MAX ? (int)runes : 0;
	R->balance = json_is_integer(bal) && b >= 0 && b <= INT_MAX ? (int)b : -1;
	QWLA_CopyStr(ev, "name", R->event, sizeof(R->event));
	R->multiplier = R->event[0] && isfinite(mult) && mult > 0 && mult <= REWARD_MULT_MAX ? (float)mult : 0;   // (in range: then narrowed)
	if (R->multiplier <= 0) R->event[0] = '\0';
}

static qwla_cache_t kc_reward = QWLA_CACHE_ME(qwl_reward_t, Parse_Reward, QWL_REWARD_POLL);

void QWL_API_MatchReward(int match_id, qwl_reward_t *out)
{
	char key[96], path[64];
	qbool in;
	SDL_LockMutex(qwla_mutex);
	in = qwla_session[0] != '\0';
	SDL_UnlockMutex(qwla_mutex);
	if (match_id <= 0 || !in) {   // nothing to ask (no slot's leftover handed back)
		memset(out, 0, sizeof(*out));
		return;
	}
	snprintf(key, sizeof(key), "reward|%d", match_id);
	snprintf(path, sizeof(path), "/api/shop/reward/%d", match_id);
	QWLA_CacheGet(&kc_reward, key, path, out);
}

int QWL_API_Runes(void)
{
	const shop_t *s = Shop();
	return s ? s->runes : -1;
}

qbool QWL_API_Owns(const char *id)
{
	const shop_t *s;
	int i;
	if (!id || !id[0]) return false;
	if (!strncmp(id, "default-", 8)) return true;   // the free starters
	if (!(s = Shop())) return false;                 // (fresh: the Shop isn't the only one asking)
	for (i = 0; i < s->owned_n; i++) if (!strcmp(s->owned[i], id)) return true;
	return false;
}

int QWL_API_OwnedGen(void)
{
	Shop();
	return shop.gen;
}

// A purchase's answer ({cosmetic_id, runes}) into the account's snapshot S,
// so it says at once what the refetch will: the item owned, the balance
// after. A snapshot not in, or an answer not saying, is left as it is. Under
// qwla_mutex (any thread).
static void Shop_Bought(shop_t *S, const char *body, size_t len)
{
	json_t *root = S->state == QWL_LADDER_READY ? json_loadb(body, len, 0, NULL) : NULL, *r;
	const char *id;
	json_int_t runes;
	int i;
	if (!root) return;
	r = json_object_get(root, "runes");
	runes = json_integer_value(r);
	if (json_is_integer(r) && runes >= 0 && runes <= INT_MAX) S->runes = (int)runes;
	id = json_string_value(json_object_get(root, "cosmetic_id"));
	for (i = 0; id && i < S->owned_n; i++) if (!strcmp(S->owned[i], id)) id = NULL;   // (owned already)
	if (id && id[0] && strlen(id) < sizeof(S->owned[0])) {
		if (S->owned_n < SHOP_OWNED_MAX) strlcpy(S->owned[S->owned_n++], id, sizeof(S->owned[0]));
		else QWL_TableFull("owned cosmetics (SHOP_OWNED_MAX)", SHOP_OWNED_MAX);
	}
	json_decref(root);
}

// GET /api/shop/packs' catalog.prices: every buyable item's price as the
// server sells it, over the client's mirror (qwl_catalog.c's, first paint),
// and catalog.retired: the ones it doesn't sell now (their season over, their
// event not on). Public, fresh for PRICES_FRESH; kept sorted by id (Price_Cmp) for bsearch.
#define PRICES_MAX   512           // items priced at most (the catalog's 365, and room)
#define PRICE_RUNES_MAX 10000000   // runes: more than this isn't a price
#define PRICES_FRESH 300
typedef struct { char id[40]; int price; qbool retired; } price_t;
typedef struct {
	qwl_ladder_state_t state;
	char    key[96];
	int     gen;
	int     n;
	price_t items[PRICES_MAX];
	char    error[QWL_ERROR_LEN];
} prices_t;

static int Price_Cmp(const void *a, const void *b)
{
	return strcmp(((const price_t *)a)->id, ((const price_t *)b)->id);
}

// The item `id` in P's list (sorted), or NULL.
static price_t *Price_Find(prices_t *P, const char *id)
{
	price_t want;
	if (!id || strlen(id) >= sizeof(want.id)) return NULL;
	strlcpy(want.id, id, sizeof(want.id));
	return (price_t *)bsearch(&want, P->items, (size_t)P->n, sizeof(P->items[0]), Price_Cmp);
}

// An id too long for any item, or a price not a whole number in range, isn't
// kept: that item shows its mirror's price.
static void Parse_Prices(json_t *root, void *out)
{
	prices_t *P = (prices_t *)out;
	const char *id;
	json_t *cat = json_object_get(root, "catalog"), *v;
	price_t *hit;
	size_t i;
	json_object_foreach(json_object_get(cat, "prices"), id, v) {
		json_int_t p = json_integer_value(v);
		if (!json_is_integer(v) || p < 0 || p > PRICE_RUNES_MAX || strlen(id) >= sizeof(P->items[0].id)) continue;
		if (P->n >= PRICES_MAX) {
			QWL_TableFull("shop prices (PRICES_MAX)", PRICES_MAX);
			break;
		}
		strlcpy(P->items[P->n].id, id, sizeof(P->items[0].id));
		P->items[P->n++].price = (int)p;   // (in range: then narrowed)
	}
	if (P->n) qsort(P->items, (size_t)P->n, sizeof(P->items[0]), Price_Cmp);
	json_array_foreach(json_object_get(cat, "retired"), i, v)
		if ((hit = Price_Find(P, json_string_value(v)))) hit->retired = true;
}

static qwla_cache_t kc_prices = QWLA_CACHE_LIVE(prices_t, Parse_Prices, PRICES_FRESH);
static prices_t     prices;   // the main thread's copy, refreshed when the snapshot changes

// The list, fetched when due, into `prices`; false while it isn't in. Main thread.
static qbool Prices_In(void)
{
	const prices_t *P;
	SDL_LockMutex(qwla_mutex);
	P = (const prices_t *)QWLA_CacheWant(&kc_prices, "catalog", "/api/shop/packs")->data;
	if (P->gen != prices.gen) prices = *P;
	SDL_UnlockMutex(qwla_mutex);
	return prices.state == QWL_LADDER_READY;
}

int QWL_API_Price(const char *id, int mirror)
{
	const price_t *hit = Prices_In() ? Price_Find(&prices, id) : NULL;
	return hit ? hit->price : mirror;
}

qbool QWL_API_OnSale(const char *id)
{
	const price_t *hit;
	if (!id) return false;
	if (!Prices_In()) return true;
	hit = Price_Find(&prices, id);
	return hit && !hit->retired;
}

// ---------------------------------------------------------------------------
// buying and equipping: one action at a time, its outcome kept for the
// account it was made by

typedef struct { int sess; char *body; } act_t;   // an action: the account's qwla_session_gen, its JSON (malloc'd)

static qwl_act_state_t act_state;   // qwla_mutex, as are the two below
static char            act_msg[128];
static int             act_sess;    // the account the outcome is for

// The action's outcome, unless the account it was for has gone since.
static void Act_Done(const act_t *a, qwl_act_state_t st, const char *msg)
{
	SDL_LockMutex(qwla_mutex);
	if (a->sess == qwla_session_gen) {
		act_state = st;
		strlcpy(act_msg, msg, sizeof(act_msg));
	}
	SDL_UnlockMutex(qwla_mutex);
}

// A request that failed, in words.
static void Act_Failed(const act_t *a, long status, const char *body, const char *err)
{
	char e[128];
	if (status > 0) QWLA_Error(status, body, e, sizeof(e));
	else strlcpy(e, err, sizeof(e));
	Act_Done(a, QWL_ACT_FAILED, e);
}

static void Act_Free(act_t *a)
{
	free(a->body);
	free(a);
}

// A job's answer buffer (a worker: malloc, c-standard §9); NULL: it said
// so and let a go.
static char *Act_Buf(act_t *a)
{
	char *buf = (char *)malloc(QWLA_RESP_MAX);
	if (!buf) {
		Act_Done(a, QWL_ACT_FAILED, "The client is out of memory. Try again.");
		Act_Free(a);
	}
	return buf;
}

static int Buy_Job(void *p)
{
	act_t *a = (act_t *)p;
	char *buf = Act_Buf(a), err[160];
	qwla_buf_t out = { buf, 0, QWLA_RESP_MAX };
	qwla_slot_t *s;
	long status;
	if (!buf) return 0;
	status = QWLA_Request("POST", "/api/shop/spend", a->body, true, &out, NULL, err, sizeof(err));
	if (status == 200) Act_Done(a, QWL_ACT_OK, "Purchased");
	else if (status == 402) Act_Done(a, QWL_ACT_FAILED, "Not enough Runes");
	else if (status == 409) Act_Done(a, QWL_ACT_FAILED, "You already own this");
	else Act_Failed(a, status, buf, err);
	SDL_LockMutex(qwla_mutex);   // the balance and what's owned, as they are now (bought: so at once, BUY not offered again)
	if ((s = QWLA_CacheFind(&kc_shop, "me")) != NULL) {
		if (status == 200 && a->sess == qwla_session_gen) Shop_Bought((shop_t *)s->data, buf, out.len);
		QWLA_CacheEdited(s, true);
	}
	SDL_UnlockMutex(qwla_mutex);
	free(buf);
	Act_Free(a);
	return 0;
}

static int Equip_Job(void *p)
{
	act_t *a = (act_t *)p;
	char *buf = Act_Buf(a), err[160];
	qwla_buf_t out = { buf, 0, QWLA_RESP_MAX };
	long status;
	qwl_me_t result;
	if (!buf) return 0;
	status = QWLA_Request("POST", "/api/me/cosmetics", a->body, true, &out, NULL, err, sizeof(err));
	memset(&result, 0, sizeof(result));
	if (status == 200 && QWLA_ParseMe(buf, &result)) {
		SDL_LockMutex(qwla_mutex);
		if (a->sess == qwla_session_gen) {   // (signed out, or in as someone else, meanwhile: not theirs)
			result.career_wins = qwla_me.career_wins;
			qwla_me = result;
		}
		SDL_UnlockMutex(qwla_mutex);
		Act_Done(a, QWL_ACT_OK, "Equipped");
	}
	else Act_Failed(a, status, buf, err);
	free(buf);
	Act_Free(a);
	return 0;
}

// An action begun with body (malloc'd JSON, taken over; NULL: none could be
// made), unless this account's last one is still on its way.
static void Act_Start(SDL_ThreadFunction fn, char *body)
{
	act_t *a = body ? (act_t *)malloc(sizeof(*a)) : NULL;
	SDL_LockMutex(qwla_mutex);
	if (act_state == QWL_ACT_BUSY && act_sess == qwla_session_gen) {
		SDL_UnlockMutex(qwla_mutex);
		free(a);
		free(body);
		return;
	}
	act_sess = qwla_session_gen;
	act_msg[0] = '\0';
	if (!a) {
		act_state = QWL_ACT_FAILED;
		strlcpy(act_msg, "the client is out of memory", sizeof(act_msg));
		SDL_UnlockMutex(qwla_mutex);
		free(body);
		return;
	}
	a->sess = act_sess;
	a->body = body;
	act_state = QWL_ACT_BUSY;
	SDL_UnlockMutex(qwla_mutex);
	if (QWLA_Submit(fn, a)) return;
	Act_Done(a, QWL_ACT_FAILED, "couldn't start a request");
	Act_Free(a);
}

// The JSON of o (taken over), malloc'd; NULL when o is.
static char *Act_Body(json_t *o)
{
	char *body = o ? json_dumps(o, JSON_COMPACT) : NULL;
	if (o) json_decref(o);
	return body;
}

void QWL_API_Buy(const char *id)
{
	Act_Start(Buy_Job, Act_Body(json_pack("{ss}", "cosmetic_id", id)));
}

void QWL_API_Equip(const char *avatar_id, const char *cover_id, const char *frame_id)
{
	qwl_me_t m;
	SDL_LockMutex(qwla_mutex);
	m = qwla_me;
	SDL_UnlockMutex(qwla_mutex);
	Act_Start(Equip_Job, Act_Body(json_pack("{ss ss ss ss}",
	                                        "avatar_id", avatar_id ? avatar_id : m.avatar_id,
	                                        "cover_id", cover_id ? cover_id : m.cover_id,
	                                        "frame_id", frame_id ? frame_id : m.frame_id,
	                                        "title_id", m.title_id)));
}

qwl_act_state_t QWL_API_Action(char *msg, size_t n)
{
	qwl_act_state_t s;
	qbool ours;
	SDL_LockMutex(qwla_mutex);
	ours = act_sess == qwla_session_gen;   // (the last account's: none)
	s = ours ? act_state : QWL_ACT_IDLE;
	if (msg) strlcpy(msg, ours ? act_msg : "", n);
	SDL_UnlockMutex(qwla_mutex);
	return s;
}

void QWL_API_ActionClear(void)
{
	SDL_LockMutex(qwla_mutex);
	if (act_state != QWL_ACT_BUSY) act_state = QWL_ACT_IDLE;
	SDL_UnlockMutex(qwla_mutex);
}

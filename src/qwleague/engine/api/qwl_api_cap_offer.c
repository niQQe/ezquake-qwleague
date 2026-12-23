/*
QWLeague API client: the raise of your max ping offered while you search, for
one match on one server (GET /api/queue/cap-offer; the stream's `cap_offer`
event brings the same, an empty one takes it back), and your yes or no to it.
Your saved max ping is never changed by it. The shape and the shared
machinery: qwl_api_internal.h.
*/

#include "quakedef.h"
#include "qwl_api.h"
#include "qwl_api_internal.h"
#include "qwl_host.h"

#define OFFER_PATH "/api/queue/cap-offer"
#define OFFER_KEY  "me"

// An answer's (or the event's) offer into out: none, or one whose cap isn't a
// ping, leaves it empty; a count of players that can't be, 0 of 0.
static void Parse_CapOffer(json_t *root, void *o)
{
	qwl_cap_offer_t *r = (qwl_cap_offer_t *)o;
	json_t *offer = json_object_get(root, "offer");
	int cap_ms = QWLA_JInt(offer, "cap_ms");
	if (!offer) { r->state = QWL_LADDER_FAILED; return; }
	if (cap_ms <= 0 || cap_ms > QWL_PING_MAX) return;
	r->cap_ms = cap_ms;
	QWLA_CopyStr(offer, "region", r->region, sizeof(r->region));
	if (!QWLA_Chars(r->region, "_-")) r->region[0] = '\0';
	QWLA_CopyStr(offer, "city", r->city, sizeof(r->city));
	QWLA_CopyStr(offer, "mode", r->mode, sizeof(r->mode));
	QWLA_CopyStr(offer, "text", r->text, sizeof(r->text));
	r->others = QWLA_JInt(offer, "others");
	r->lobby = QWLA_JInt(offer, "lobby");
	if (r->others <= 0 || r->lobby > QWL_MM_PLAYERS || r->others > r->lobby) r->others = r->lobby = 0;
}

static qwla_cache_t kc_offer = QWLA_CACHE_ME(qwl_cap_offer_t, Parse_CapOffer, 0);

void QWL_API_CapOffer(qwl_cap_offer_t *out)
{
	QWLA_CacheGet(&kc_offer, OFFER_KEY, OFFER_PATH, out);
}

// What's held, this account's; NULL when nothing is. Under qwla_mutex.
static qwla_slot_t *Offer_SlotLocked(void)
{
	qwla_slot_t *s = QWLA_CacheFind(&kc_offer, OFFER_KEY);
	return s && s->sess == qwla_session_gen ? s : NULL;
}

// What's held becomes `now` (NULL: no offer). Under qwla_mutex.
static void Offer_SetLocked(qwla_slot_t *s, const qwl_cap_offer_t *now)
{
	qwl_cap_offer_t *o = (qwl_cap_offer_t *)s->data;
	if (now) *o = *now;
	else memset(o, 0, sizeof(*o));
	strlcpy(o->key, OFFER_KEY, sizeof(o->key));
	o->state = QWL_LADDER_READY;
	o->gen = ++qwla_snap_gen;
}

void QWLA_CapOfferStale(void)
{
	qwla_slot_t *s;
	SDL_LockMutex(qwla_mutex);
	s = Offer_SlotLocked();
	if (s) QWLA_CacheEdited(s, true);
	SDL_UnlockMutex(qwla_mutex);
}

void QWL_API_CapOfferRenew(void)
{
	qwla_slot_t *s;
	SDL_LockMutex(qwla_mutex);
	s = Offer_SlotLocked();
	if (s) {
		Offer_SetLocked(s, NULL);
		QWLA_CacheEdited(s, true);
	}
	SDL_UnlockMutex(qwla_mutex);
}

void QWLA_CapOfferEvent(const char *data)
{
	qwl_cap_offer_t now;
	qwla_slot_t *s;
	json_t *root = json_loads(data, 0, NULL);
	memset(&now, 0, sizeof(now));
	Parse_CapOffer(root, &now);   // (read before the lock: nothing long held under it)
	if (root) json_decref(root);
	if (now.state == QWL_LADDER_FAILED) { QWLA_CapOfferStale(); return; }   // (not one: asked for instead)
	SDL_LockMutex(qwla_mutex);
	s = Offer_SlotLocked();
	if (s) {
		Offer_SetLocked(s, &now);
		QWLA_CacheEdited(s, false);
	}
	SDL_UnlockMutex(qwla_mutex);
}

// ---------------------------------------------------------------------------
// your answer

// After each: what's offered now asked for again. Under qwla_mutex.
static void Offer_Done(void)
{
	qwla_slot_t *s = Offer_SlotLocked();
	if (s) QWLA_CacheEdited(s, true);
}

static qwla_actq_t offer_q = QWLA_ACTQ(Offer_Done);

// Sent (body taken over), the offer gone at once: back if it's still on after
// the answer. Not sent, it stays.
static void Offer_Answer(const char *path, char *body)
{
	static const qwla_hold_t hold = { &kc_offer, OFFER_KEY };
	qwla_slot_t *s;
	if (!QWLA_ActHeld(&offer_q, "POST", path, body, &hold)) return;
	SDL_LockMutex(qwla_mutex);
	s = Offer_SlotLocked();
	if (s) {
		Offer_SetLocked(s, NULL);
		QWLA_CacheEdited(s, false);
	}
	SDL_UnlockMutex(qwla_mutex);
}

void QWL_API_CapOfferAccept(int cap_ms)
{
	char *body = QWLA_Body(json_pack("{s:i}", "cap_ms", cap_ms));
	if (!body) { QWLA_ActRefuse(&offer_q, "Your answer couldn't be sent. Try again."); return; }
	Offer_Answer(OFFER_PATH "/accept", body);
}

void QWL_API_CapOfferDecline(void)
{
	Offer_Answer(OFFER_PATH "/decline", NULL);
}

qwl_outcome_t QWL_API_CapOfferOutcome(void)
{
	return QWLA_ActOutcome(&offer_q);
}

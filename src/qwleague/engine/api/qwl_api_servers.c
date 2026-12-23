/*
QWLeague API client: the servers you can be put on — the ping the site has
measured from you to each (GET /api/pings/mine), as the matchmaker reads it,
the lowest it can use (GET /api/pings/fresh's best_ms), and your own choice
per server over your max ping: always, never, or left to it. The sweep that
measures them: qwl_api_pings.c; the choices saved: qwl_api_matchmaking.c. The
shape: qwl_api_internal.h.
*/

#include "quakedef.h"
#include "qwl_api.h"
#include "qwl_api_internal.h"
#include "qwl_host.h"

#define BEST_FRESH 300.0f   // seconds the lowest ping stays fresh (a sweep and a save ask for it again)

// ---------------------------------------------------------------------------
// your choices

// Where region is in the set, -1 when it isn't.
static int Set_Find(const qwl_region_set_t *set, const char *region)
{
	int i;
	for (i = 0; i < set->n; i++) if (!strcmp(set->id[i], region)) return i;
	return -1;
}

static void Set_Remove(qwl_region_set_t *set, const char *region)
{
	int i = Set_Find(set, region);
	if (i < 0) return;
	set->n--;
	memmove(set->id[i], set->id[i + 1], (size_t)(set->n - i) * sizeof(set->id[0]));
}

// region into the set, once; false when it's full, or isn't one that fits.
static qbool Set_Add(qwl_region_set_t *set, const char *region)
{
	if (strlen(region) >= sizeof(set->id[0]) || !QWLA_Chars(region, "_-")) return false;
	if (Set_Find(set, region) >= 0) return true;
	if (set->n >= QWL_REGION_SET) { QWL_TableFull("server choices (QWL_REGION_SET)", QWL_REGION_SET); return false; }
	strlcpy(set->id[set->n++], region, sizeof(set->id[0]));
	return true;
}

void QWLA_ParseRegionSet(json_t *a, qwl_region_set_t *out)
{
	json_t *v;
	size_t i;
	memset(out, 0, sizeof(*out));
	json_array_foreach(a, i, v) {
		if (json_is_string(v) && !Set_Add(out, json_string_value(v)) && out->n >= QWL_REGION_SET) break;
	}
}

json_t *QWLA_RegionSetJson(const qwl_region_set_t *set)
{
	json_t *a = json_array();
	int i;
	for (i = 0; a && i < set->n; i++) {
		if (json_array_append_new(a, json_string(set->id[i]))) {   // (out of memory: no list, never a short one)
			json_decref(a);
			return NULL;
		}
	}
	return a;
}

qwl_srv_choice_t QWL_API_ServerChoice(const qwl_mm_prefs_t *p, const char *region)
{
	if (Set_Find(&p->never, region) >= 0) return QWL_SRV_NEVER;
	return Set_Find(&p->always, region) >= 0 ? QWL_SRV_ALWAYS : QWL_SRV_AUTO;
}

qbool QWL_API_ServerChoose(qwl_mm_prefs_t *p, const char *region, qwl_srv_choice_t choice)
{
	Set_Remove(&p->always, region);
	Set_Remove(&p->never, region);
	switch (choice) {
		case QWL_SRV_AUTO: return true;
		case QWL_SRV_ALWAYS: return Set_Add(&p->always, region);
		case QWL_SRV_NEVER: return Set_Add(&p->never, region);
	}
	return false;
}

qbool QWL_API_ServerOpen(float ms, int cap, qwl_srv_choice_t choice)
{
	if (choice != QWL_SRV_AUTO) return choice == QWL_SRV_ALWAYS;
	return ms >= 0 && ms <= cap;
}

int QWL_API_PingShown(float ms)
{
	return (int)ceilf(ms);
}

// ---------------------------------------------------------------------------
// your ping to each

// Whether a goes after b: the lowest ping first, no reading last.
static qbool Ping_After(const qwl_srv_ping_t *a, const qwl_srv_ping_t *b)
{
	if (b->ms < 0) return false;
	return a->ms < 0 || a->ms > b->ms;
}

// GET /api/pings/mine's answer: its servers in Ping_After's order (as many as
// a sweep pings); a region that isn't one dropped, a ping out of range none.
static void Parse_MyPings(json_t *root, void *o)
{
	qwl_my_pings_t *r = (qwl_my_pings_t *)o;
	json_t *list = json_object_get(root, "servers"), *e;
	size_t i;
	int k;
	if (!json_is_array(list)) { r->state = QWL_LADDER_FAILED; return; }
	json_array_foreach(list, i, e) {
		const char *region = json_string_value(json_object_get(e, "region"));
		qwl_srv_ping_t s = { "" };
		if (!region || strlcpy(s.region, region, sizeof(s.region)) >= sizeof(s.region) || !QWLA_Chars(s.region, "_-")) continue;
		if (r->count >= QWL_PINGS) { QWL_TableFull("your pings (QWL_PINGS)", QWL_PINGS); break; }
		s.ms = QWLA_JNum(e, "ms", QWL_PING_NONE);
		if (s.ms < 0 || s.ms > QWL_PING_MAX) s.ms = QWL_PING_NONE;
		QWLA_CopyStr(e, "via", s.via, sizeof(s.via));
		for (k = r->count++; k > 0 && Ping_After(&r->items[k - 1], &s); k--) r->items[k] = r->items[k - 1];
		r->items[k] = s;
	}
}

// GET /api/pings/fresh's best_ms.
static void Parse_BestPing(json_t *root, void *o)
{
	qwl_best_ping_t *r = (qwl_best_ping_t *)o;
	if (!json_is_object(root)) { r->state = QWL_LADDER_FAILED; return; }
	r->ms = QWLA_JInt(root, "best_ms");
	if (r->ms < 0 || r->ms > QWL_PING_MAX) r->ms = 0;
}

static qwla_cache_t kc_mine = QWLA_CACHE_ME(qwl_my_pings_t, Parse_MyPings, 0);
static qwla_cache_t kc_best = QWLA_CACHE_ME(qwl_best_ping_t, Parse_BestPing, BEST_FRESH);

void QWL_API_MyPings(const char *continent, qwl_my_pings_t *out)
{
	const char *c = QWLA_Continent(continent);
	char path[64];
	if (!c) return;
	snprintf(path, sizeof(path), "/api/pings/mine?continent=%s", c);   // (QWLA_Continent: nothing to escape)
	QWLA_CacheGet(&kc_mine, c, path, out);
}

void QWL_API_BestPing(const char *continent, qwl_best_ping_t *out)
{
	const char *c = QWLA_Continent(continent);
	char path[64];
	if (!c) return;
	snprintf(path, sizeof(path), "/api/pings/fresh?continent=%s", c);   // (QWLA_Continent: nothing to escape)
	QWLA_CacheGet(&kc_best, c, path, out);
}

// Every snapshot of a kind held asked for again. Under qwla_mutex.
static void Stale(qwla_cache_t *kc)
{
	int i;
	for (i = 0; i < QWLA_CACHE_SLOTS; i++) if (kc->slot[i].data) QWLA_CacheEdited(&kc->slot[i], true);
}

void QWLA_BestPingStaleLocked(void)
{
	Stale(&kc_best);
}

void QWLA_MyPingsStaleLocked(void)
{
	Stale(&kc_mine);
	Stale(&kc_best);
}

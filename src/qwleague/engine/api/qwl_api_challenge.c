/*
QWLeague API client: playing in a tournament (qwl_api_tourn.h's second
half): your entry in one, the challenges waiting on your teams, and the
changes a fixture's challenge takes (made, answered, a scheduled match called
off), one after another in the order asked; the event stream's word on them.
The fixture's lobby, once kickoff opens it, is an arranged match's
(qwl_api_arranged.c). The client's shape and the shared machinery:
qwl_api_internal.h.
*/

#include "quakedef.h"
#include "qwl_api.h"
#include "qwl_api_internal.h"
#include "qwl_host.h"   // QWL_TableFull

#include <limits.h>

#define TC_INBOX_SEC 60   // the challenges to you, without the event stream's word (it says when they change)

static void Parse_TMine(json_t *r, void *out)
{
	qwl_tmine_t *o = (qwl_tmine_t *)out;
	json_t *team = json_object_get(r, "team");
	qwl_tside_t side;
	QWLA_CopyStr(r, "role", o->role, sizeof(o->role));
	if (!json_is_object(team)) return;   // (no entry: team_id 0)
	QWLA_ParseTSide(team, &side);
	o->team_id = max(0, side.id);
	strlcpy(o->team, side.name, sizeof(o->team));
}

static void Parse_TInbox(json_t *r, void *out)
{
	qwl_tinbox_t *o = (qwl_tinbox_t *)out;
	json_t *e;
	size_t i;
	json_array_foreach(json_object_get(r, "items"), i, e) {
		json_t *t = json_object_get(e, "tournament"), *from = json_object_get(e, "initiator");
		qwl_tinvite_t *v;
		qwl_tside_t side;
		if (o->count >= QWL_TINBOX_MAX) { QWL_TableFull("challenges to you (QWL_TINBOX_MAX)", QWL_TINBOX_MAX); break; }
		v = &o->items[o->count];
		memset(v, 0, sizeof(*v));
		v->id = max(0, QWLA_JInt(e, "id"));
		v->fixture_id = max(0, QWLA_JInt(e, "fixture_id"));
		v->round = max(0, QWLA_JInt(e, "round"));
		v->kickoff = QWLA_MMTime(e, "scheduled_at");
		QWLA_CopyStr(t, "slug", v->tslug, sizeof(v->tslug));
		QWLA_CopyStr(t, "name", v->tournament, sizeof(v->tournament));
		QWLA_ParseTSide(json_object_get(from, "team"), &side);
		strlcpy(v->from, side.name, sizeof(v->from));
		QWLA_CopyStr(from, "username", v->by, sizeof(v->by));
		if (v->id && v->fixture_id && v->tslug[0]) o->count++;   // (one that can't be answered isn't listed)
	}
}

static qwla_cache_t kc_tmine = QWLA_CACHE_ME(qwl_tmine_t, Parse_TMine, 0);
static qwla_cache_t kc_tinbox = QWLA_CACHE_ME(qwl_tinbox_t, Parse_TInbox, TC_INBOX_SEC);

void QWL_API_TMine(const char *slug, qwl_tmine_t *out)
{
	char path[200], en[3 * 48];
	snprintf(path, sizeof(path), "/api/tournaments/%s/mine", QWLA_UrlName(en, sizeof(en), slug));
	QWLA_CacheGet(&kc_tmine, slug, path, out);
}

void QWL_API_TChallenges(qwl_tinbox_t *out)
{
	QWLA_CacheGet(&kc_tinbox, "me", "/api/tournaments/challenges/mine", out);
}

// kc's held snapshots, every key's, asked for again. Under qwla_mutex.
static void TC_StaleAllLocked(qwla_cache_t *kc)
{
	int i;
	for (i = 0; i < QWLA_CACHE_SLOTS; i++) if (kc->slot[i].data) QWLA_CacheEdited(&kc->slot[i], true);
}

// ---------------------------------------------------------------------------
// the changes: one at a time, in order (qwla_actq_t)

// After each answer: the tournaments held (a fixture's challenge moved), the
// challenges to you, your entries. Under qwla_mutex.
static void TC_Done(void)
{
	QWLA_TournStaleLocked();
	TC_StaleAllLocked(&kc_tinbox);
	TC_StaleAllLocked(&kc_tmine);
}

static qwla_actq_t tc_q = QWLA_ACTQ(TC_Done);

// A fixture's challenges' path, `rest` after it ("" the fixture's own
// /challenge), into dst; false when it doesn't fit (never sent cut).
static qbool TC_Path(const char *slug, int fixture_id, const char *rest, char *dst, size_t n)
{
	char en[3 * 48];
	int w = snprintf(dst, n, "/api/tournaments/%s/fixtures/%d/%s", QWLA_UrlName(en, sizeof(en), slug), fixture_id, rest);
	return w > 0 && (size_t)w < n;
}

void QWL_API_TChallenge(const char *slug, int fixture_id, double kickoff)
{
	char path[256];
	if (fixture_id <= 0 || !isfinite(kickoff) || kickoff <= 0 || kickoff > (double)INT_MAX) {
		QWLA_ActRefuse(&tc_q, "Pick a kickoff time.");
		return;
	}
	if (!TC_Path(slug, fixture_id, "challenge", path, sizeof(path))) return;
	QWLA_Act(&tc_q, "POST", path, QWLA_Body(json_pack("{s:I}", "scheduled_at", (json_int_t)kickoff)));
}

void QWL_API_TChallengeAnswer(const char *slug, int fixture_id, int challenge_id, qbool accept)
{
	char path[256], rest[48];
	if (fixture_id <= 0 || challenge_id <= 0) return;
	snprintf(rest, sizeof(rest), "challenges/%d/%s", challenge_id, accept ? "accept" : "decline");
	if (!TC_Path(slug, fixture_id, rest, path, sizeof(path))) return;
	QWLA_Act(&tc_q, "POST", path, NULL);
}

void QWL_API_TChallengeCancel(const char *slug, int fixture_id, int challenge_id, const char *reason)
{
	char path[256], rest[48], why[QWL_TCANCEL_CHARS * 4 + 1];
	if (fixture_id <= 0 || challenge_id <= 0 || !QWLA_BodyText(reason, QWL_TCANCEL_CHARS, why, sizeof(why))) {
		QWLA_ActRefuse(&tc_q, "Say why the match is called off.");
		return;
	}
	snprintf(rest, sizeof(rest), "challenges/%d/cancel", challenge_id);
	if (!TC_Path(slug, fixture_id, rest, path, sizeof(path))) return;
	QWLA_Act(&tc_q, "POST", path, QWLA_Body(json_pack("{s:s}", "reason", why)));
}

qwl_outcome_t QWL_API_TOutcome(void)
{
	return QWLA_ActOutcome(&tc_q);
}

// ---------------------------------------------------------------------------
// the event stream's word (main thread)

void QWLA_TournamentEvent(const char *type)
{
	qbool changed = !strcmp(type, "tournament_updated");
	qbool mine = !strcmp(type, "tournament_challenge_received") || !strcmp(type, "tournament_challenge_resolved");
	if (!changed && !mine) return;
	SDL_LockMutex(qwla_mutex);
	QWLA_TournStaleLocked();   // (either way a fixture's challenge moved)
	if (mine) TC_StaleAllLocked(&kc_tinbox);
	SDL_UnlockMutex(qwla_mutex);
}

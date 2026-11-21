/*
QWLeague API client: an arranged match — a tournament fixture's or a clan
prac's (the backend's docs/adr/0006): what its answer carries beyond a queued
match's (its lobby, its tournament, the turn-based veto, the antilag vote,
server swaps) into the matchmaking snapshot, and the writes only it takes.
The match itself, its polling and its queue of writes: qwl_api_matchmaking.c
(QWL_API_LobbyJoin / Leave are there: they hold and let go of the match).
The client's shape: qwl_api_internal.h.
*/

#include "quakedef.h"
#include "qwl_api.h"
#include "qwl_api_internal.h"

// A player's side by their user id, as the match's list has them (0: not in
// it — the lobby's list is who's joined, and a picker may have left since).
static int Ar_TeamOf(const qwl_mm_t *mm, int user_id)
{
	int i;
	for (i = 0; i < mm->n_players; i++) if (mm->players[i].user_id == user_id) return mm->players[i].team;
	return 0;
}

// The veto's map named `map`, NULL when it isn't in the pool.
static qwl_mm_veto_t *Ar_VetoMap(qwl_mm_t *mm, const char *map)
{
	int i;
	for (i = 0; i < mm->n_veto; i++) if (!strcmp(mm->veto[i].map, map)) return &mm->veto[i];
	return NULL;
}

// The veto's pool (the tournament's own; a name that isn't a map's skipped),
// what each map has become — picked into the series by a side (-1 when its
// picker isn't in the lobby to tell it by), banned by one, the decider — and
// whose turn it is to do what, till when.
static void Ar_Veto(json_t *r, double got, qwl_mm_t *mm, qwla_full_t *full)
{
	json_t *v;
	size_t i;
	char phase[8];
	double from = QWLA_MMTime(r, "current_ban_started_at");
	mm->n_veto = 0;
	json_array_foreach(json_object_get(r, "tournament_map_pool"), i, v) {
		if (!json_is_string(v) || !QWLA_Chars(json_string_value(v), "_-") || json_string_length(v) >= QWL_MAP_NAME) continue;
		if (mm->n_veto >= QWL_POOL_MAPS) { full->what = "a veto's pool (QWL_POOL_MAPS)"; full->n = QWL_POOL_MAPS; break; }
		memset(&mm->veto[mm->n_veto], 0, sizeof(mm->veto[0]));
		strlcpy(mm->veto[mm->n_veto++].map, json_string_value(v), QWL_MAP_NAME);
	}
	json_array_foreach(json_object_get(r, "series_maps"), i, v) {
		char map[QWL_MAP_NAME];
		qwl_mm_veto_t *m;
		int side = Ar_TeamOf(mm, QWLA_JInt(v, "picked_by_id"));
		QWLA_CopyStr(v, "map", map, sizeof(map));
		if (!(m = Ar_VetoMap(mm, map))) continue;
		if (json_is_integer(json_object_get(v, "picked_by_id"))) m->picked = side ? side : -1;
		else m->decider = true;   // (picked by no one: the one left)
	}
	json_array_foreach(json_object_get(r, "map_bans"), i, v) {
		char map[QWL_MAP_NAME];
		qwl_mm_veto_t *m;
		QWLA_CopyStr(v, "map", map, sizeof(map));
		if ((m = Ar_VetoMap(mm, map))) m->banned = QWLA_JSide(v, "team");
	}
	QWLA_CopyStr(r, "veto_phase", phase, sizeof(phase));
	mm->veto_ban = !strcmp(phase, "ban");
	mm->banner_id = mm->status == QWL_SS_BANNING ? max(0, QWLA_JInt(r, "current_banner_id")) : 0;
	mm->veto_deadline = QWLA_MMLocal(r, "veto_deadline", got);
	if (!from) from = QWLA_MMTime(r, "created_at");
	mm->veto_window = from && QWLA_MMTime(r, "veto_deadline") > from ? (float)(QWLA_MMTime(r, "veto_deadline") - from) : 0;
}

// The antilag vote: offered, open, its count and who raised it, and each
// player's answer marked on them (a voter not in the list skipped).
static void Ar_Antilag(json_t *r, qwl_mm_t *mm)
{
	json_t *v;
	size_t i;
	int k;
	mm->antilag = QWLA_JFlag(r, "antilag");
	mm->al_offered = json_is_true(json_object_get(r, "antilag_vote_offered"));
	mm->al_open = json_is_true(json_object_get(r, "antilag_vote_open"));
	mm->al_yes = max(0, QWLA_JInt(r, "antilag_accepted"));
	mm->al_no = max(0, QWLA_JInt(r, "antilag_declined"));
	mm->al_total = max(0, QWLA_JInt(r, "antilag_total"));
	QWLA_CopyStr(r, "antilag_proposed_by", mm->al_by, sizeof(mm->al_by));
	mm->map_running = json_is_true(json_object_get(r, "map_running"));
	for (k = 0; k < mm->n_players; k++) mm->players[k].antilag = 0;
	json_array_foreach(json_object_get(r, "antilag_votes"), i, v) {
		json_t *say = json_object_get(v, "vote");
		int uid = QWLA_JInt(v, "user_id");
		if (!json_is_boolean(say)) continue;
		for (k = 0; k < mm->n_players; k++) if (mm->players[k].user_id == uid) mm->players[k].antilag = json_is_true(say) ? 1 : -1;
	}
}

// The server swaps proposed, newest first (the answer's oldest first: its
// last QWL_MM_SWAPS kept).
static void Ar_Swaps(json_t *r, qwl_mm_t *mm)
{
	json_t *a = json_object_get(r, "server_swaps");
	size_t n = json_array_size(a), i, from = n > QWL_MM_SWAPS ? n - QWL_MM_SWAPS : 0;
	mm->n_swaps = 0;
	for (i = n; i > from; i--) {
		json_t *e = json_array_get(a, i - 1);
		qwl_mm_swap_t *w = &mm->swaps[mm->n_swaps++];
		w->id = QWLA_JInt(e, "id");
		w->team = QWLA_JSide(e, "proposer_team");
		QWLA_CopyStr(e, "status", w->status, sizeof(w->status));
		QWLA_CopyStr(e, "from_region", w->from, sizeof(w->from));
		QWLA_CopyStr(e, "to_region", w->to, sizeof(w->to));
		QWLA_CopyStr(e, "proposer_username", w->by, sizeof(w->by));
	}
}

qbool QWLA_MMArranged(json_t *r, double got, qwl_mm_t *mm, qwla_full_t *full)
{
	char lobby[12];
	qwl_lobby_t was = mm->lobby;
	json_t *said = json_object_get(r, "my_lobby_state");   // (only the GET says it: a write's answer keeps what it was)
	memset(&mm->fixture_id, 0, sizeof(*mm) - offsetof(qwl_mm_t, fixture_id));   // (the struct's tail: all none, then what's sent)
	mm->fixture_id = max(0, QWLA_JInt(r, "tournament_fixture_id"));
	mm->prac_id = max(0, QWLA_JInt(r, "prac_id"));
	QWLA_CopyStr(r, "region", mm->region, sizeof(mm->region));
	if (!mm->fixture_id && !mm->prac_id) return false;
	QWLA_CopyStr(r, "tournament_name", mm->tournament, sizeof(mm->tournament));
	QWLA_CopyStr(r, "tournament_slug", mm->tslug, sizeof(mm->tslug));
	QWLA_CopyStr(r, "my_lobby_state", lobby, sizeof(lobby));
	mm->lobby = !said ? was
	          : !strcmp(lobby, "joined") ? QWL_LOBBY_JOINED : !strcmp(lobby, "can_join") ? QWL_LOBBY_CAN_JOIN : QWL_LOBBY_NONE;
	mm->series_score[0] = max(0, QWLA_JIntAt(json_object_get(r, "series_score"), 0));
	mm->series_score[1] = max(0, QWLA_JIntAt(json_object_get(r, "series_score"), 1));
	Ar_Veto(r, got, mm, full);
	Ar_Antilag(r, mm);
	Ar_Swaps(r, mm);
	return said != NULL;
}

// ---------------------------------------------------------------------------
// the writes only an arranged match takes (the match's queue: in order with
// its others, each answered with the match)

void QWL_API_MatchVeto(const char *map)
{
	if (!QWLA_Chars(map, "_-")) return;
	QWLA_MMSessionAct("veto", QWLA_Body(json_pack("{s:s}", "map", map)));
}

void QWL_API_AntilagVote(qbool accept)
{
	QWLA_MMSessionAct("antilag-vote", QWLA_Body(json_pack("{s:b}", "accept", accept)));
}

void QWL_API_SwapPropose(const char *region)
{
	if (!QWLA_Chars(region, "_-")) return;
	QWLA_MMSessionAct("swap/propose", QWLA_Body(json_pack("{s:s}", "to_region", region)));
}

void QWL_API_SwapAnswer(int swap_id, qbool accept)
{
	char what[48];
	if (swap_id <= 0) return;
	snprintf(what, sizeof(what), "swap/%d/%s", swap_id, accept ? "accept" : "decline");
	QWLA_MMSessionAct(what, NULL);
}

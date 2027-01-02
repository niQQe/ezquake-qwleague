/*
QWLeague match — a map's result, as the match's state keeps it for the views
after a map (qwl_match_after.c): from the game as the map ends (everyone on
its server, their side and frags), the server's word on the series around it
as it comes, or the mock's (qwl_mock score ...). Its siblings: the state
(qwl_match_state.c) that asks for it, the mocks (qwl_match_mock.c).
*/

#include "qwl_match_internal.h"

static qwl_result_t result;                 // the last map's result (after.c's views draw it)...
static char         result_map[MAX_QPATH];  // ...the map it's for (once a map)

int Result_Frags(const qwl_result_t *r, int team)
{
	int i, n = 0;
	for (i = 0; i < r->n; i++) if (r->p[i].team == team) n += r->p[i].stat[RC_FRAGS];   // (below 0 too: the side's score)
	return n;
}

// The map's winner: the server's word where it has it (r->winner), else the frags.
int Result_MapWinner(const qwl_result_t *r)
{
	int a = Result_Frags(r, 1), b = Result_Frags(r, 2);
	return r->winner ? r->winner : a > b ? 1 : b > a ? 2 : 0;
}

// Over: the server says so, a side has clinched it (a best of; a fixed
// series has none: all its maps are played), or its last map's had a
// winner. The last map level (KTX plays overtime, so hardly ever) leaves it
// on till the server's word: neither side's VICTORY till then.
qbool Result_SeriesOn(const qwl_result_t *r)
{
	int w = Result_MapWinner(r), total = max(r->maps, r->bestof), clinch = total / 2 + 1;
	if (r->over) return false;
	if (!r->fixed && (r->won_us + (w == 1) >= clinch || r->won_them + (w == 2) >= clinch)) return false;
	return !(r->map_no >= total && w);
}

qbool Result_SeriesWon(const qwl_result_t *r)
{
	int w = Result_MapWinner(r);
	return r->won_us + (w == 1) > r->won_them + (w == 2);
}

const qwl_result_t *Result_Last(void)
{
	return &result;
}

void Result_Watched(const qwl_result_t *r)
{
	result = *r;
}

void Result_SetReport(int id)
{
	if (id > 0) result.report = id;
}

static int Result_ByFrags(const void *a, const void *b)
{
	return ((const qwl_result_player_t *)b)->stat[RC_FRAGS] - ((const qwl_result_player_t *)a)->stat[RC_FRAGS];
}

// Each side's players by frags (yours first, then theirs, as they stand).
void Result_SortSides(qwl_result_t *r)
{
	qsort(r->p, r->n_us, sizeof(r->p[0]), Result_ByFrags);
	qsort(r->p + r->n_us, r->n - r->n_us, sizeof(r->p[0]), Result_ByFrags);
}

// The series as the server has it around this map: where it is in it, the
// maps each side had won before it (the series' maps played before it), and
// this one's winner once the server has it (by forfeit or not); over, how
// (the server's words, a forfeit's) and your rating's move; your rating, the
// session's (its mode's, moved with the series: the account's own is 1on1's).
// Our side is the session's my_team.
static void Result_Series(qwl_result_t *r, const qwl_mm_t *mt)
{
	int i, at = -1;
	r->maps = max(1, min(mt->n_series, QWL_MM_SERIES));
	r->bestof = mt->bestof;
	r->fixed = mt->fixed;
	for (i = 0; i < mt->n_series; i++) if (!strcmp(mt->series[i].map, r->map)) at = i;
	for (i = 0; i < r->maps && i < mt->n_series; i++) {   // each map and its winner, yours or theirs
		strlcpy(r->series_map[i], mt->series[i].map, sizeof(r->series_map[i]));
		r->series_won[i] = !mt->series[i].winner ? 0 : mt->series[i].winner == mt->my_team ? 1 : 2;
	}
	r->map_no = at >= 0 ? at + 1 : 1;
	r->report = mt->report_id;
	r->map_report = at >= 0 ? mt->series[at].match_id : 0;
	r->quick_play = mt->quick_play;
	r->won_us = r->won_them = r->winner = 0;
	for (i = 0; i < mt->n_series; i++) {
		int w = mt->series[i].winner;
		if (!w) continue;
		w = w == mt->my_team ? 1 : 2;
		if (i == at) r->winner = w;
		else if (at < 0 || i < at) { if (w == 1) r->won_us++; else r->won_them++; }
	}
	r->map_forfeit = at >= 0 && mt->series[at].forfeit;
	for (i = 0; i < mt->n_players; i++) if (mt->players[i].me && mt->players[i].elo > 0) r->elo = mt->players[i].elo;
	if (mt->status == QWL_SS_FINISHED) {   // over: how, if not played out, and what it did to your rating
		strlcpy(r->end_title, mt->end_title, sizeof(r->end_title));
		strlcpy(r->end_body, mt->end_body, sizeof(r->end_body));
		r->elo_delta = mt->elo_delta;
		r->elo_known = mt->elo_known;
	}
}

// Whether this is one of your placement games: a ladder series (not Quick
// Play, not an arranged match's) while the session still has you unplaced in
// its mode. Read as the map ends, before the series is recorded (that makes
// your last one count you placed); the report says it for sure (Rs_ReportMine).
static qbool Result_Placement(const qwl_mm_t *mt)
{
	int i;
	if (mt->quick_play || mt->custom_lobby || mt->fixture_id || mt->prac_id) return false;
	for (i = 0; i < mt->n_players; i++) if (mt->players[i].me) return !mt->players[i].ranked;
	return false;
}

// A map of your match just ended (its server's intermission): its result
// from the game — everyone on the server (bots too) with their side and
// frags, the roster's portraits for those it has; the stats the client isn't
// sent (KTX posts them to the brain) left out till a report brings them
// (Result_ApplyReport) — and where the series stands, the server's
// (Result_Series). Once a map: false when it's had its result already.
qbool Result_FromGame(const qwl_mm_t *mt)
{
	qwl_result_t *r = &result;
	char my_team[MAX_INFO_KEY];
	int i, k, c;
	if (!strcmp(result_map, host_mapname.string) && r->session == mt->session_id) return false;
	strlcpy(result_map, host_mapname.string, sizeof(result_map));
	memset(r, 0, sizeof(*r));
	r->qwlr = -1;   // (not known: the demos' analysis brings it)
	Match_KtxTeam(my_team, sizeof(my_team));
	for (k = 0; k < 2; k++) {   // yours, then theirs
		for (i = 0; i < MAX_CLIENTS && r->n < QWL_MM_PLAYERS; i++) {
			player_info_t *pi = &cl.players[i];
			qbool ours = Match_SideOurs(mt, i, my_team);
			const qwl_mm_player_t *sp;
			qwl_result_player_t *p;
			if (!pi->name[0] || pi->spectator || ours != (k == 0)) continue;
			p = &r->p[r->n++];
			p->team = ours ? 1 : 2;
			p->me = i == cl.playernum;
			strlcpy(p->name, pi->name, sizeof(p->name));
			if ((sp = Match_SlotPlayer(mt, i))) {
				strlcpy(p->username, sp->name, sizeof(p->username));
				strlcpy(p->avatar, sp->avatar, sizeof(p->avatar));
			}
			for (c = 0; c < RC_COUNT; c++) p->stat[c] = -1;   // not sent to the client
			p->stat[RC_FRAGS] = pi->frags;
			p->top = pi->topcolor;
			p->bottom = pi->bottomcolor;
		}
		if (k == 0) r->n_us = r->n;
	}
	Result_SortSides(r);
	for (k = 0; k < 2; k++) {   // each side's name: a team's (its players' team), a player's own (1on1)
		const qwl_result_player_t *p = k == 0 ? &r->p[0] : &r->p[r->n_us];
		if (k == 0 ? !r->n_us : r->n == r->n_us) continue;
		if (max(r->n_us, r->n - r->n_us) > 1) {
			for (i = 0; i < MAX_CLIENTS; i++) if (!strcmp(cl.players[i].name, p->name)) strlcpy(r->side[k], Info_ValueForKey(cl.players[i].userinfo, "team"), sizeof(r->side[k]));
		}
		if (!r->side[k][0]) strlcpy(r->side[k], p->name, sizeof(r->side[k]));
	}
	strlcpy(r->map, host_mapname.string, sizeof(r->map));
	strlcpy(r->mode, Match_ModeName(Match_SessionCode(mt)), sizeof(r->mode));   // (the session's: the queue's gone by the last map)
	Result_Series(r, mt);
	r->placement = Result_Placement(mt);
	r->session = mt->session_id;
	r->real = true;
	r->over = mt->status >= QWL_SS_FINISHED;
	return true;
}

// The series over by the server's word alone, no map's end seen here (a
// forfeit, its server gone): its last map played (else its first), the sides
// from the session — your side first, no one's frags (the client isn't sent
// them) — where the series stood, over. Its map's end, should it still come,
// isn't shown again.
void Result_FromSession(const qwl_mm_t *mt)
{
	qwl_result_t *r = &result;
	int i, k, last = 0;
	memset(r, 0, sizeof(*r));
	r->qwlr = -1;   // (not known: the demos' analysis brings it)
	for (k = 0; k < 2; k++) {   // yours, then theirs
		for (i = 0; i < mt->n_players && r->n < QWL_MM_PLAYERS; i++) {
			const qwl_mm_player_t *sp = &mt->players[i];
			qwl_result_player_t *p;
			int c;
			if ((sp->team != 1 && sp->team != 2) || (sp->team == mt->my_team) != (k == 0)) continue;
			p = &r->p[r->n++];
			p->team = k + 1;
			p->me = sp->me;
			strlcpy(p->name, sp->name, sizeof(p->name));
			strlcpy(p->username, sp->name, sizeof(p->username));
			strlcpy(p->avatar, sp->avatar, sizeof(p->avatar));
			for (c = 0; c < RC_COUNT; c++) p->stat[c] = -1;   // not sent to the client
			p->top = p->bottom = -1;
		}
		if (k == 0) r->n_us = r->n;
	}
	for (k = 0; k < 2; k++) {   // each side's name: a team's, a player's own (1on1)
		qwl_match_side_t sd = Match_Side(k == 1);
		const qwl_result_player_t *p = k == 0 ? &r->p[0] : &r->p[r->n_us];
		qbool any = k == 0 ? r->n_us > 0 : r->n > r->n_us;
		strlcpy(r->side[k], sd.name[0] ? sd.name : any ? p->name : "", sizeof(r->side[k]));
	}
	for (i = 0; i < mt->n_series; i++) if (mt->series[i].winner) last = i;
	strlcpy(r->map, mt->n_series ? mt->series[last].map : "", sizeof(r->map));
	strlcpy(r->mode, Match_ModeName(Match_SessionCode(mt)), sizeof(r->mode));
	Result_Series(r, mt);
	r->placement = Result_Placement(mt);
	r->session = mt->session_id;
	r->real = true;
	r->over = true;
	strlcpy(result_map, host_mapname.string, sizeof(result_map));
}

// The session moved on (a later fetch: the server's word on this map's
// winner, or the series over — KTX reports it as the last map ends): the
// result as it now stands, the views told. Called off with no result: gone.
void Result_Refresh(const qwl_mm_t *mt)
{
	qwl_result_t was;
	if ((!After_Up() && !After_EndUp()) || !result.real || result.session != mt->session_id) return;
	if (mt->status == QWL_SS_ABORTED) { After_Close(); return; }
	was = result;
	Result_Series(&result, mt);
	result.over = result.over || mt->status >= QWL_SS_FINISHED;
	if (result.over != was.over || result.winner != was.winner || result.won_us != was.won_us || result.won_them != was.won_them
	    || result.map_forfeit != was.map_forfeit || result.elo_known != was.elo_known || result.elo != was.elo
	    || strcmp(result.end_title, was.end_title)
	    || result.report != was.report || result.map_report != was.map_report || result.placement != was.placement)
		After_Update(&result);
}

static const char *const mock_maps[] = { "dm2", "dm3", "e1m2", "aerowalk", "ztndm3", "schloss" };   // the mock's maps
#define MOCK_MAPS ((int)(sizeof(mock_maps) / sizeof(mock_maps[0])))
typedef char mock_series_fits[MATCH_BEST_OF <= QWL_MM_SERIES ? 1 : -1];   // (its series in the result's)

// The mock's series round its map (r's map_no of r's maps, the counts
// filled): those before it won as the counts say, this one, the rest not
// played; the others' maps picked by seed.
static void Result_MockSeries(qwl_result_t *r, unsigned seed)
{
	int i;
	for (i = 0; i < r->maps; i++) {
		const char *m = i == r->map_no - 1 ? r->map : mock_maps[(seed + 1 + i) % MOCK_MAPS];
		strlcpy(r->series_map[i], m, sizeof(r->series_map[i]));
		r->series_won[i] = i < r->won_us ? 1 : i < r->map_no - 1 ? 2 : i == r->map_no - 1 ? Result_MapWinner(r) : 0;
	}
}

// The mock's map: the mode's sides — the lobby's faces (Match_RosterMock),
// you among yours — made-up stats a player of that kind could have, a map of
// the mode's pool; each side by frags. A map mid-series (1 or 2 of 3: on 2,
// the one before won by this one's loser), or the last (3 of 3, 1-1 before
// it: yours taking it, or for a defeat theirs). `code`: the mode's, with
// MATCH_QUICK a Quick Play game (its one map, no rating).
void Result_Mock(int code, qwl_after_mock_t kind)
{
	qwl_result_t *r = &result;
	int mode = code & ~MATCH_QUICK, side = max(1, qwl_modes[mode].team_size), i, k;
	const qwl_roster_t *ro = Match_RosterMock(2 * side);
	unsigned seed = (unsigned)(curtime * 1000);
	memset(r, 0, sizeof(*r));
	r->n = ro->n;
	r->n_us = ro->n_us;
	for (i = 0; i < r->n; i++) {
		qwl_result_player_t *p = &r->p[i];
		qbool beaten = kind == AFTER_DEFEAT ? i < r->n_us : kind != AFTER_MAP && i >= r->n_us;   // (the last: the side that loses it a little weaker)
		float skill = 0.5f + Hash01((int)seed + i * 7) * (beaten ? 0.6f : 1.0f);
		p->team = i < r->n_us ? 1 : 2;
		p->me = ro->p[i].me;
		strlcpy(p->name, ro->p[i].name, sizeof(p->name));
		strlcpy(p->avatar, ro->p[i].avatar, sizeof(p->avatar));
		p->top = p->bottom = -1;
		p->stat[RC_FRAGS] = (int)(skill * (side == 1 ? 30 : 22));
		p->stat[RC_DEATHS] = (int)((1.6f - min(skill, 1.5f)) * (side == 1 ? 24 : 18));
		p->stat[RC_DMG] = p->stat[RC_FRAGS] * 120 + (int)(1500 * Hash01((int)seed + i * 13));
		p->stat[RC_EWEP] = (int)(p->stat[RC_DMG] * (0.1f + 0.25f * Hash01((int)seed + i * 17)));
		for (k = RC_RA; k <= RC_MH; k++) p->stat[k] = (int)(skill * 6 * Hash01((int)seed + i * 19 + k));
		for (k = RC_QUAD; k <= RC_RING; k++) p->stat[k] = (int)(skill * 2.4f * Hash01((int)seed + i * 23 + k));
	}
	if (kind == AFTER_DEFEAT && r->n > r->n_us && Result_Frags(r, 2) <= Result_Frags(r, 1)) r->p[r->n_us].stat[RC_FRAGS] += Result_Frags(r, 1) - Result_Frags(r, 2) + 1;   // (theirs sure to take it)
	else if (kind != AFTER_MAP && kind != AFTER_DEFEAT && r->n_us && Result_Frags(r, 1) <= Result_Frags(r, 2)) r->p[0].stat[RC_FRAGS] += Result_Frags(r, 2) - Result_Frags(r, 1) + 1;   // (yours sure to take it)
	Result_SortSides(r);
	strlcpy(r->map, mock_maps[seed % MOCK_MAPS], sizeof(r->map));
	strlcpy(r->side[0], side == 1 && r->n_us ? r->p[0].name : Match_MockSideName(false), sizeof(r->side[0]));
	strlcpy(r->side[1], side == 1 && r->n > r->n_us ? r->p[r->n_us].name : Match_MockSideName(true), sizeof(r->side[1]));
	strlcpy(r->mode, Match_ModeName(mode), sizeof(r->mode));
	r->quick_play = (code & MATCH_QUICK) != 0;
	r->maps = r->quick_play ? 1 : MATCH_BEST_OF;
	if (kind == AFTER_MAP && !r->quick_play) {
		r->map_no = 1 + (int)(seed % 2);
		r->won_us = r->map_no == 2 && Result_Frags(r, 1) <= Result_Frags(r, 2);
	}
	else {
		r->map_no = r->maps;
		r->won_us = r->maps / 2;   // (level before the last)
	}
	r->won_them = r->map_no - 1 - r->won_us;
	Result_MockSeries(r, seed);
	if (kind == AFTER_FORFEIT) {   // the other side gone mid-series: the rest awarded, how said as the server says it
		strlcpy(r->end_title, "Won by forfeit", sizeof(r->end_title));
		strlcpy(r->end_body, "The other side left and didn't come back in time.", sizeof(r->end_body));
		r->map_forfeit = true;
	}
	r->elo = MatchMock_Elo();
	r->elo_delta = r->quick_play ? 0 : kind == AFTER_DEFEAT ? -14 : 18;   // (made up)
	r->elo_known = kind != AFTER_MAP && !r->quick_play;
	r->placement = !r->quick_play && MatchMock_Placement() != MOCK_PLACEMENT_NONE;
	r->placement_done = MatchMock_Placement() == MOCK_PLACEMENT_LAST;
	r->qwlr = kind == AFTER_MAP ? -1 : kind == AFTER_DEFEAT ? 0.7f + 0.4f * Hash01((int)seed) : 1.2f + 0.9f * Hash01((int)seed);
	result_map[0] = '\0';
}

// Two names the same player's: the same once plain (QwPlain: colour bytes
// off, the game's Quake bytes and the API's UTF-8 alike), case aside.
qbool Result_SameName(const char *a, const char *b)
{
	char pa[48];
	strlcpy(pa, QwPlain(a), sizeof(pa));
	return pa[0] && !strcasecmp(pa, QwPlain(b));
}

// A report player's numbers into a result row (the report has no green
// armour: that one stays as it was).
static void Rs_ReportStats(qwl_result_player_t *p, const qwl_mr_player_t *m)
{
	p->stat[RC_FRAGS] = m->frags;
	p->stat[RC_DEATHS] = m->deaths;
	p->stat[RC_DMG] = m->given;
	p->stat[RC_EWEP] = m->ew;
	p->stat[RC_RA] = m->ra;
	p->stat[RC_YA] = m->ya;
	p->stat[RC_MH] = m->mh;
	p->stat[RC_QUAD] = m->quad;
	p->stat[RC_PENT] = m->pent;
	p->stat[RC_RING] = m->ring;
}

// The report's map called `map`: its last (a series plays none twice); NULL none.
static const qwl_mr_map_t *Rs_ReportMap(const qwl_matchrep_t *mr, const char *map)
{
	int i;
	for (i = mr->map_count - 1; i >= 0; i--) if (!strcasecmp(mr->maps[i].map, map)) return &mr->maps[i];
	return NULL;
}

// Whether the report's player is the result row's: by their account, else (one
// of them without it) by their name in the game, the row's cut at 15.
static qbool Rs_ReportIs(const qwl_mr_player_t *m, const qwl_result_player_t *p)
{
	if (m->username[0] && p->username[0]) return !strcmp(m->username, p->username);
	return Result_SameName(m->name, p->name);
}

// What the report says of you (the result row `me`): your QWLR for
// the series, the server not having said it your rating's move, and (a
// rated series: its points on the report) your rating after it and whether
// it was a placement game.
static void Rs_ReportMine(qwl_result_t *r, const qwl_matchrep_t *mr, const qwl_result_player_t *me)
{
	int k;
	for (k = 0; k < mr->player_count; k++) {
		const qwl_mr_player_t *m = &mr->players[k];
		if (!Rs_ReportIs(m, me)) continue;
		if (m->rating >= 0 && isfinite(m->rating)) r->qwlr = m->rating;
		if (!mr->quick_play && m->elo_before > 0 && m->elo_after > 0) {
			r->placement = !m->ranked;
			r->placement_done = m->placement_done;
			r->elo = m->elo_after;
		}
		if (!r->elo_known && m->elo_before > 0 && m->elo_after > 0) {
			r->elo_delta = m->elo_after - m->elo_before;
			r->elo_known = true;
		}
		return;
	}
}

qbool Result_ReportStats(qwl_result_t *r, const qwl_matchrep_t *mr)
{
	const qwl_mr_map_t *m;
	int i, k;
	if (mr->state != QWL_LADDER_READY || !(m = Rs_ReportMap(mr, r->map))) return false;
	for (i = 0; i < r->n; i++) {
		for (k = 0; k < m->player_count; k++) {
			if (Rs_ReportIs(&m->players[k], &r->p[i])) Rs_ReportStats(&r->p[i], &m->players[k]);
		}
	}
	return true;
}

qbool Result_ApplyReport(const qwl_matchrep_t *mr)
{
	qwl_result_t *r = &result;
	int i;
	if (mr->state != QWL_LADDER_READY || mr->id <= 0 || (mr->id != r->report && mr->id != r->map_report)) return false;
	Result_ReportStats(r, mr);
	if (mr->id != r->report) return true;   // (a map's own: its numbers alone; the series' says what it did for you)
	for (i = 0; i < r->n; i++) if (r->p[i].me) Rs_ReportMine(r, mr, &r->p[i]);
	return true;
}

// A side of the mock's series off its report: its players on the report's
// last map (else the series'), team t of the report, each its numbers and face.
static void Rs_MockSide(qwl_result_t *r, const qwl_matchrep_t *mr, int t, int as)
{
	const qwl_mr_map_t *last = mr->map_count ? &mr->maps[mr->map_count - 1] : NULL;
	const qwl_mr_player_t *src = last && last->player_count ? last->players : mr->players;
	int n = last && last->player_count ? last->player_count : mr->player_count, k, j, c;
	for (k = 0; k < n && r->n < QWL_MM_PLAYERS; k++) {
		qwl_result_player_t *p;
		if (src[k].team != t) continue;
		p = &r->p[r->n++];
		p->team = as;
		p->top = p->bottom = -1;
		strlcpy(p->name, src[k].name, sizeof(p->name));
		strlcpy(p->username, src[k].username, sizeof(p->username));
		for (c = 0; c < RC_COUNT; c++) p->stat[c] = -1;
		Rs_ReportStats(p, &src[k]);
		for (j = 0; j < mr->player_count; j++)
			if (Rs_ReportIs(&mr->players[j], p)) strlcpy(p->avatar, mr->players[j].avatar, sizeof(p->avatar));
	}
}

void Result_MockReport(const qwl_matchrep_t *mr, qbool won)
{
	qwl_result_t *r = &result;
	const qwl_mr_map_t *last = mr->map_count ? &mr->maps[mr->map_count - 1] : NULL;
	int winner = mr->winner_team ? mr->winner_team : last && last->winner_team ? last->winner_team : 1;
	int us = won ? winner : 3 - winner, i, k;
	memset(r, 0, sizeof(*r));
	r->qwlr = -1;
	Rs_MockSide(r, mr, us, 1);
	r->n_us = r->n;
	Rs_MockSide(r, mr, 3 - us, 2);
	Result_SortSides(r);
	if (r->n_us) r->p[0].me = true;
	for (k = 0; k < 2; k++) {   // each side's name: its team's (a team game), else its player's
		const char *team = mr->team_mode ? mr->team_name[(k == 0 ? us : 3 - us) - 1] : "";
		const qwl_result_player_t *p = k == 0 ? &r->p[0] : &r->p[r->n_us];
		qbool any = k == 0 ? r->n_us > 0 : r->n > r->n_us;
		strlcpy(r->side[k], team[0] ? team : any ? p->name : "", sizeof(r->side[k]));
	}
	strlcpy(r->map, last ? last->map : "", sizeof(r->map));
	strlcpy(r->mode, Match_ModeName(max(0, Match_ModeIndex(mr->mode)) | (mr->quick_play ? MATCH_QUICK : 0)), sizeof(r->mode));
	r->maps = r->map_no = max(1, min(mr->map_count, QWL_MM_SERIES));
	for (i = 0; i < r->maps && i < mr->map_count; i++) {   // the series' maps in order, each one's winner as yours or theirs
		strlcpy(r->series_map[i], mr->maps[i].map, sizeof(r->series_map[i]));
		r->series_won[i] = !mr->maps[i].winner_team ? 0 : mr->maps[i].winner_team == us ? 1 : 2;
		if (i < r->map_no - 1) { r->won_us += r->series_won[i] == 1; r->won_them += r->series_won[i] == 2; }
	}
	r->winner = r->series_won[r->map_no - 1];
	r->over = true;
	r->session = mr->session_id;
	r->report = mr->id;
	r->quick_play = mr->quick_play;
	r->elo = MatchMock_Elo();   // (the report's, if it was a rated one)
	if (r->n_us) Rs_ReportMine(r, mr, &r->p[0]);
	result_map[0] = '\0';
}

void Result_Persist(qwl_persist_t *p)
{
	PERSIST(p, result);
	PERSIST(p, result_map);
}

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
	for (i = 0; i < r->n; i++) if (r->p[i].team == team) n += max(0, r->p[i].stat[RC_FRAGS]);
	return n;
}

// The map's winner: the server's word where it has it (r->winner), else the frags.
int Result_MapWinner(const qwl_result_t *r)
{
	int a = Result_Frags(r, 1), b = Result_Frags(r, 2);
	return r->winner ? r->winner : a > b ? 1 : b > a ? 2 : 0;
}

// Over: the server says so, a side has clinched it, or its last map's had a
// winner. The last map level (KTX plays overtime, so hardly ever) leaves it
// on till the server's word: neither side's VICTORY till then.
qbool Result_SeriesOn(const qwl_result_t *r)
{
	int w = Result_MapWinner(r), clinch = r->maps / 2 + 1;
	if (r->over || r->won_us + (w == 1) >= clinch || r->won_them + (w == 2) >= clinch) return false;
	return !(r->map_no >= r->maps && w);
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

static int Result_ByFrags(const void *a, const void *b)
{
	return ((const qwl_result_player_t *)b)->stat[RC_FRAGS] - ((const qwl_result_player_t *)a)->stat[RC_FRAGS];
}

// Each side's players by frags (yours first, then theirs, as they stand).
static void Result_Sort(qwl_result_t *r)
{
	qsort(r->p, r->n_us, sizeof(r->p[0]), Result_ByFrags);
	qsort(r->p + r->n_us, r->n - r->n_us, sizeof(r->p[0]), Result_ByFrags);
}

// The series as the server has it around this map: where it is in it, the
// maps each side had won before it (the series' maps played before it), and
// this one's winner once the server has it (by forfeit or not); over, how
// (the server's words, a forfeit's) and your rating's move. Our side is the
// session's my_team.
static void Result_Series(qwl_result_t *r, const qwl_mm_t *mt)
{
	int i, at = -1;
	r->maps = max(1, min(mt->n_series, QWL_MM_SERIES));
	for (i = 0; i < mt->n_series; i++) if (!strcmp(mt->series[i].map, r->map)) at = i;
	for (i = 0; i < r->maps && i < mt->n_series; i++) {   // each map and its winner, yours or theirs
		strlcpy(r->series_map[i], mt->series[i].map, sizeof(r->series_map[i]));
		r->series_won[i] = !mt->series[i].winner ? 0 : mt->series[i].winner == mt->my_team ? 1 : 2;
	}
	r->map_no = at >= 0 ? at + 1 : 1;
	r->won_us = r->won_them = r->winner = 0;
	for (i = 0; i < mt->n_series; i++) {
		int w = mt->series[i].winner;
		if (!w) continue;
		w = w == mt->my_team ? 1 : 2;
		if (i == at) r->winner = w;
		else if (at < 0 || i < at) { if (w == 1) r->won_us++; else r->won_them++; }
	}
	r->map_forfeit = at >= 0 && mt->series[at].forfeit;
	if (mt->status == QWL_SS_FINISHED) {   // over: how, if not played out, and what it did to your rating
		strlcpy(r->end_title, mt->end_title, sizeof(r->end_title));
		strlcpy(r->end_body, mt->end_body, sizeof(r->end_body));
		r->elo_delta = mt->elo_delta;
		r->elo_known = mt->elo_known;
	}
}

// A map of your match just ended (its server's intermission): its result
// from the game — everyone on the server (bots too) with their side and
// frags, the roster's portraits for those it has; the stats the client isn't
// sent (KTX posts them to the brain) left out for now — and where the series
// stands, the server's (Result_Series). Once a map: false when it's had its
// result already.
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
			if ((sp = Match_SessionPlayer(mt, pi->name))) strlcpy(p->avatar, sp->avatar, sizeof(p->avatar));
			for (c = 0; c < RC_COUNT; c++) p->stat[c] = -1;   // not sent to the client
			p->stat[RC_FRAGS] = pi->frags;
			p->top = pi->topcolor;
			p->bottom = pi->bottomcolor;
		}
		if (k == 0) r->n_us = r->n;
	}
	Result_Sort(r);
	for (k = 0; k < 2; k++) {   // each side's name: a team's (its players' team), a player's own (1on1)
		const qwl_result_player_t *p = k == 0 ? &r->p[0] : &r->p[r->n_us];
		if (k == 0 ? !r->n_us : r->n == r->n_us) continue;
		if (max(r->n_us, r->n - r->n_us) > 1) {
			for (i = 0; i < MAX_CLIENTS; i++) if (!strcmp(cl.players[i].name, p->name)) strlcpy(r->side[k], Info_ValueForKey(cl.players[i].userinfo, "team"), sizeof(r->side[k]));
		}
		if (!r->side[k][0]) strlcpy(r->side[k], p->name, sizeof(r->side[k]));
	}
	strlcpy(r->map, host_mapname.string, sizeof(r->map));
	strlcpy(r->mode, Match_ModeName(Match_ModeIndex(mt->mode)), sizeof(r->mode));   // (the session's: the queue's gone by the last map)
	Result_Series(r, mt);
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
	strlcpy(r->mode, Match_ModeName(Match_ModeIndex(mt->mode)), sizeof(r->mode));
	Result_Series(r, mt);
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
	if (!After_Up() || !result.real || result.session != mt->session_id) return;
	if (mt->status == QWL_SS_ABORTED) { After_Close(); return; }
	was = result;
	Result_Series(&result, mt);
	result.over = result.over || mt->status >= QWL_SS_FINISHED;
	if (result.over != was.over || result.winner != was.winner || result.won_us != was.won_us || result.won_them != was.won_them
	    || result.map_forfeit != was.map_forfeit || result.elo_known != was.elo_known || strcmp(result.end_title, was.end_title))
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
// it: yours taking it, or for a defeat theirs).
void Result_Mock(int mode, qwl_after_mock_t kind)
{
	qwl_result_t *r = &result;
	int side = max(1, qwl_modes[mode].team_size), i, k;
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
	Result_Sort(r);
	strlcpy(r->map, mock_maps[seed % MOCK_MAPS], sizeof(r->map));
	strlcpy(r->side[0], side == 1 && r->n_us ? r->p[0].name : "Clan 1", sizeof(r->side[0]));
	strlcpy(r->side[1], side == 1 && r->n > r->n_us ? r->p[r->n_us].name : "Clan 2", sizeof(r->side[1]));
	strlcpy(r->mode, Match_ModeName(mode), sizeof(r->mode));
	r->maps = MATCH_BEST_OF;
	if (kind == AFTER_MAP) {
		r->map_no = 1 + (int)(seed % 2);
		r->won_us = r->map_no == 2 && Result_Frags(r, 1) <= Result_Frags(r, 2);
	}
	else {
		r->map_no = MATCH_BEST_OF;
		r->won_us = 1;
	}
	r->won_them = r->map_no - 1 - r->won_us;
	Result_MockSeries(r, seed);
	if (kind == AFTER_FORFEIT) {   // the other side gone mid-series: the rest awarded, how said as the server says it
		strlcpy(r->end_title, "Won by forfeit", sizeof(r->end_title));
		strlcpy(r->end_body, "The other side left and didn't come back in time.", sizeof(r->end_body));
		r->map_forfeit = true;
	}
	r->elo_delta = kind == AFTER_DEFEAT ? -14 : 18;   // (made up)
	r->elo_known = kind != AFTER_MAP;
	r->qwlr = kind == AFTER_MAP ? -1 : kind == AFTER_DEFEAT ? 0.7f + 0.4f * Hash01((int)seed) : 1.2f + 0.9f * Hash01((int)seed);
	result_map[0] = '\0';
}

// The demo's players on its two sides (into side[], by slot: 0, 1, -1 on
// neither): two players each on their own, else by their team, the first two
// teams seen; each side's team (NULL: none), its frags and its size.
typedef struct { int side[MAX_CLIENTS], frags[2], size[2]; const char *team[2]; } rs_demo_t;
static void Rs_DemoSides(rs_demo_t *d)
{
	int i, n = 0, k = 0;
	memset(d, 0, sizeof(*d));
	for (i = 0; i < MAX_CLIENTS; i++) if (cl.players[i].name[0] && !cl.players[i].spectator) n++;
	for (i = 0; i < MAX_CLIENTS; i++) {
		const player_info_t *pi = &cl.players[i];
		int s = -1;
		if (pi->name[0] && !pi->spectator) {
			if (n == 2) s = k++;
			else if (!d->team[0] || !strcmp(pi->team, d->team[0])) s = 0;
			else if (!d->team[1] || !strcmp(pi->team, d->team[1])) s = 1;
		}
		d->side[i] = s;
		if (s < 0) continue;
		if (n != 2) d->team[s] = pi->team;
		d->frags[s] += pi->frags;
		d->size[s]++;
	}
}

// The mock's end over a demo (qwl_mock end), as its intermission has it:
// Result_Mock's series round its map and players — everyone in it with their
// colours and frags, the mock's faces and the rest of its stats on them (the
// demo's board has frags alone) — your side the one that took it when
// `won`, else the other, you its top player (your own face). mode < 0: the
// mode its sides' size plays.
void Result_MockDemo(int mode, qbool won)
{
	qwl_result_t *r = &result;
	rs_demo_t d;
	char face[QWL_MM_PLAYERS][sizeof(r->p[0].avatar)], mine[sizeof(r->p[0].avatar)] = "";
	int stat[QWL_MM_PLAYERS][RC_COUNT], us, i, k, c, nf = 0, ns;
	Rs_DemoSides(&d);
	us = (d.frags[1] > d.frags[0]) == won ? 1 : 0;   // (the side that took it, yours when won)
	if (mode < 0) mode = max(0, Match_ModeIndex(va("%don%d", max(d.size[0], d.size[1]), max(d.size[0], d.size[1]))));
	Result_Mock(mode, won ? AFTER_VICTORY : AFTER_DEFEAT);
	for (i = 0; i < r->n; i++) strlcpy(r->p[i].me ? mine : face[nf++], r->p[i].avatar, sizeof(mine));   // (the mock's faces, yours apart)
	for (ns = 0; ns < r->n; ns++) memcpy(stat[ns], r->p[ns].stat, sizeof(stat[ns]));
	r->n = r->n_us = 0;
	for (k = 0; k < 2; k++) {   // yours, then theirs
		for (i = 0; i < MAX_CLIENTS && r->n < QWL_MM_PLAYERS; i++) {
			const player_info_t *pi = &cl.players[i];
			qwl_result_player_t *p;
			if (d.side[i] != (k == 0 ? us : 1 - us)) continue;
			p = &r->p[r->n++];
			memset(p, 0, sizeof(*p));
			p->team = k + 1;
			strlcpy(p->name, pi->name, sizeof(p->name));
			for (c = 0; c < RC_COUNT; c++) p->stat[c] = ns ? stat[(r->n - 1) % ns][c] : -1;
			p->stat[RC_FRAGS] = pi->frags;
			p->top = pi->topcolor;
			p->bottom = pi->bottomcolor;
		}
		if (k == 0) r->n_us = r->n;
	}
	Result_Sort(r);
	if (r->n_us) r->p[0].me = true;
	for (i = 0, k = 0; i < r->n; i++) strlcpy(r->p[i].avatar, r->p[i].me ? mine : nf ? face[k++ % nf] : "", sizeof(r->p[i].avatar));
	for (k = 0; k < 2; k++) {   // each side's name: its team's, else its player's (1on1)
		const char *team = d.team[k == 0 ? us : 1 - us];
		const qwl_result_player_t *p = k == 0 ? &r->p[0] : &r->p[r->n_us];
		qbool any = k == 0 ? r->n_us > 0 : r->n > r->n_us;
		strlcpy(r->side[k], team && team[0] ? team : any ? p->name : "", sizeof(r->side[k]));
	}
	strlcpy(r->map, host_mapname.string, sizeof(r->map));
	strlcpy(r->series_map[r->map_no - 1], r->map, sizeof(r->series_map[0]));   // (this map the series' last)
	r->series_won[r->map_no - 1] = Result_MapWinner(r);
}

void Result_Persist(qwl_persist_t *p)
{
	PERSIST(p, result);
	PERSIST(p, result_map);
}

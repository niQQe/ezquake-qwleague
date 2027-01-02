/*
QWLeague API client: recent, active and scheduled games, the season and a
match report (matchmaking: qwl_api_matchmaking.c). The client's shape and
the shared machinery: qwl_api_internal.h.
*/

#include "quakedef.h"
#include "qwl_api.h"
#include "qwl_api_internal.h"
#include "qwl_host.h"

void QWLA_ParseKit(json_t *c, int *top, int *bottom)
{
	json_t *v;
	v = json_object_get(c, "topcolor");    *top = QWLA_JIntOr(v, -1);
	v = json_object_get(c, "bottomcolor"); *bottom = QWLA_JIntOr(v, -1);
}

const char *const qwl_gtype_ids[QWL_GAME_TYPES] = { "solo", "team", "qp", "tourney" };

// As the site's gameType(): its own `type` when it says; else a tournament
// fixture first (its mode may wear the team suffix), a Custom lobby's round,
// a practice, Quick Play, the team ladder's modes; the rest the solo ladder's.
qwl_gtype_t QWLA_GameType(json_t *e)
{
	const char *t = json_string_value(json_object_get(e, "type")), *mode = json_string_value(json_object_get(e, "mode"));
	int i;
	for (i = 0; t && i < QWL_GAME_TYPES; i++) if (!strcmp(t, qwl_gtype_ids[i])) return (qwl_gtype_t)i;
	if (QWLA_JInt(e, "tournament_fixture_id") > 0 || json_is_object(json_object_get(e, "tournament"))) return QWL_GT_TOURNEY;
	if ((t && !strcmp(t, "custom")) || QWLA_JInt(e, "custom_lobby_id") > 0) return QWL_GT_CUSTOM;
	if (QWLA_JInt(e, "prac_id") > 0 || json_is_object(json_object_get(e, "prac"))) return QWL_GT_PRAC;
	if (QWLA_JFlag(e, "quick_play")) return QWL_GT_QP;
	if (mode && (!strcmp(mode, "2on2at") || !strcmp(mode, "4on4at"))) return QWL_GT_TEAM;
	return QWL_GT_SOLO;
}

void QWLA_ParseClan(json_t *c, qwl_feed_clan_t *o)
{
	QWLA_CopyStr(c, "name", o->name, sizeof(o->name));
	QWLA_CopyBytes(c, "team", o->tag, sizeof(o->tag));
	QWLA_ParseKit(c, &o->topcolor, &o->bottomcolor);
}

// A series played as "GAME OF N" (every map, the score the sum), not best of.
static qbool SeriesFixed(json_t *o)
{
	char fmt[16] = "";
	QWLA_CopyStr(o, "series_format", fmt, sizeof(fmt));
	return !strcmp(fmt, "fixed");
}

// A double-elimination playoff match named by its note (the web's
// doubleRoundName, tournaments/bracketLabels.ts): the grand final (and its
// reset), the lower bracket's rounds (rounds: the upper bracket's depth, 0
// not known), into out; false for any other note.
static qbool NotedRoundText(const char *note, int round, int rounds, char *out, size_t n)
{
	if (!strcmp(note, "grand_final")) strlcpy(out, "GRAND FINAL", n);
	else if (!strcmp(note, "grand_final_reset")) strlcpy(out, "GRAND FINAL RESET", n);
	else if (strcmp(note, "lower")) return false;
	// the lower bracket's rounds: 2(k - 1) for k upper ones (tournament_playoffs.lower_rounds)
	else if (rounds > 0 && round == 2 * (rounds - 1)) strlcpy(out, "LOWER FINAL", n);
	else if (round > 0) snprintf(out, n, "LOWER ROUND %d", round);
	else strlcpy(out, "LOWER BRACKET", n);
	return true;
}

// ...its upper bracket's (no note): its top round the UPPER final, not the
// final (the grand final decides it); back: rounds from the last (-1 not
// known).
static void UpperRoundText(int back, int round, char *out, size_t n)
{
	if (back == 0) strlcpy(out, "UPPER FINAL", n);
	else if (back == 1) strlcpy(out, "UPPER SEMIFINAL", n);
	else if (round > 0) snprintf(out, n, "UPPER ROUND %d", round);
	else strlcpy(out, "UPPER BRACKET", n);
}

// A tournament game's stage, as the web's stageLabel reads it, from the
// object `o` carrying the fixture's stage ("playoff", "group"), round,
// bracket_note, playoff_rounds and bracket_type ("double"): THIRD PLACE; a
// double bracket's match by name; a playoff round counted back from the
// bracket's last (FINAL, SEMIFINAL, QUARTERFINAL, else by its number); a
// group's round. "" when it says none of these. True for the match that
// decides the winner (the final; a double bracket's grand final).
static qbool StageText(json_t *o, char *out, size_t n)
{
	char stage[16] = "", note[24] = "", type[16] = "";
	int round = QWLA_JInt(o, "round"), rounds = QWLA_JInt(o, "playoff_rounds"), back;
	qbool dbl;
	QWLA_CopyStr(o, "stage", stage, sizeof(stage));
	QWLA_CopyStr(o, "bracket_note", note, sizeof(note));
	QWLA_CopyStr(o, "bracket_type", type, sizeof(type));
	dbl = !strcmp(type, "double");
	back = rounds > 0 && round > 0 ? rounds - round : -1;
	out[0] = '\0';
	if (!strcmp(note, "third_place")) strlcpy(out, "THIRD PLACE", n);
	else if (NotedRoundText(note, round, rounds, out, n)) { /* named */ }
	else if (dbl && !note[0]) UpperRoundText(back, round, out, n);
	else if (!strcmp(stage, "playoff")) {
		if (back == 0) strlcpy(out, "FINAL", n);
		else if (back == 1) strlcpy(out, "SEMIFINAL", n);
		else if (back == 2) strlcpy(out, "QUARTERFINAL", n);
		else if (round > 0) snprintf(out, n, "PLAYOFFS - ROUND %d", round);
		else strlcpy(out, "PLAYOFFS", n);
	}
	else if (!strcmp(stage, "group")) {
		if (round > 0) snprintf(out, n, "GROUP - ROUND %d", round);
		else strlcpy(out, "GROUP STAGE", n);
	}
	if (!strcmp(note, "grand_final") || !strcmp(note, "grand_final_reset")) return true;
	return !strcmp(stage, "playoff") && !dbl && !note[0] && back == 0;
}

// A fixture's place in its event for a game (the feed's, a live one's): its
// division (sent only when the event has more than one) before its stage
// ("DIVISION 1 - SEMIFINAL"), either alone when the other's missing, into
// out; true for the final (StageText).
static qbool FixtureStage(json_t *link, char *out, size_t n)
{
	char div[32] = "", st[QWL_STAGE_LEN] = "";
	qbool final = StageText(link, st, sizeof(st));
	QWLA_CopyStr(link, "division", div, sizeof(div));
	if (div[0] && st[0]) snprintf(out, n, "%s - %s", div, st);
	else strlcpy(out, div[0] ? div : st, n);
	return final;
}

// A feed item's players (QWL_FEED_PLAYERS at most).
static void Feed_Players(json_t *e, qwl_feed_item_t *o)
{
	json_t *p;
	size_t j;
	json_array_foreach(json_object_get(e, "players"), j, p) {
		qwl_feed_player_t *q;
		if (o->player_count >= QWL_FEED_PLAYERS) {
			QWL_TableFull("a game's players in the feed (QWL_FEED_PLAYERS)", QWL_FEED_PLAYERS);
			break;
		}
		q = &o->players[o->player_count++];
		QWLA_CopyStr(p, "name", q->name, sizeof(q->name));
		QWLA_CopyStr(p, "username", q->username, sizeof(q->username));
		QWLA_CopyStr(p, "avatar_id", q->avatar, sizeof(q->avatar));
		q->team = QWLA_JSide(p, "team");
		q->frags = QWLA_JInt(p, "frags");
		q->deaths = QWLA_JInt(p, "deaths");
		q->elo_before = QWLA_JInt(p, "elo_before");
		q->elo_after = QWLA_JInt(p, "elo_after");
		q->rating = QWLA_JNum(p, "rating", -1);
	}
}

// One of a series' maps, played (else skipped), onto the item's columns
// (QWL_FEED_MAPS at most): its score and its lines.
static void Feed_SeriesMap(json_t *mp, qwl_feed_item_t *o)
{
	json_t *pl = json_object_get(mp, "players"), *pp;
	qwl_feed_map_t *m;
	size_t k;
	if (!json_array_size(pl)) return;   // (not played)
	if (o->map_count >= QWL_FEED_MAPS) {
		QWL_TableFull("a series' maps in the feed (QWL_FEED_MAPS)", QWL_FEED_MAPS);
		return;
	}
	m = &o->maps[o->map_count++];
	QWLA_CopyStr(mp, "map", m->map, sizeof(m->map));
	m->t1 = QWLA_JInt(mp, "result_t1_frags");
	m->t2 = QWLA_JInt(mp, "result_t2_frags");
	m->winner_team = QWLA_JSide(mp, "winner_team");
	json_array_foreach(pl, k, pp) {
		qwl_feed_line_t *q;
		if (m->player_count >= QWL_FEED_PLAYERS) {
			QWL_TableFull("a game's players in the feed (QWL_FEED_PLAYERS)", QWL_FEED_PLAYERS);
			break;
		}
		q = &m->players[m->player_count++];
		QWLA_CopyStr(pp, "name", q->name, sizeof(q->name));
		QWLA_CopyStr(pp, "username", q->username, sizeof(q->username));
		q->team = QWLA_JSide(pp, "team");
		q->frags = QWLA_JInt(pp, "frags");
	}
}

// A series' (s: the item's "series" object): the maps not played, the
// score, how it was won, its maps' columns.
static void Feed_Series(json_t *s, qwl_feed_item_t *o)
{
	json_t *um, *mp, *sc = json_object_get(s, "score");
	size_t j;
	json_array_foreach(json_object_get(s, "unplayed"), j, um) {
		if (o->unplayed_count >= QWL_FEED_MAPS) { QWL_TableFull("a series' maps in the feed (QWL_FEED_MAPS)", QWL_FEED_MAPS); break; }
		if (!json_is_string(um)) break;
		strlcpy(o->unplayed[o->unplayed_count++], json_string_value(um), sizeof(o->unplayed[0]));
	}
	o->bestof = QWLA_JInt(s, "bestof");
	o->score[0] = QWLA_JIntAt(sc, 0);
	o->score[1] = QWLA_JIntAt(sc, 1);
	o->winner_team = QWLA_JSide(s, "winner_team");
	o->forfeit = json_is_true(json_object_get(s, "forfeit"));
	o->fixed = SeriesFixed(s);
	json_array_foreach(json_object_get(s, "maps"), j, mp) {
		Feed_SeriesMap(mp, o);
	}
}

// A single map (an old match, no series): one column of its own players; the
// score is the frags per side.
static void Feed_OneMap(qwl_feed_item_t *o)
{
	qwl_feed_map_t *m = &o->maps[o->map_count++];
	int k;
	o->bestof = 0;
	o->score[0] = o->score[1] = 0;
	strlcpy(m->map, o->map, sizeof(m->map));
	for (k = 0; k < o->player_count; k++) {
		qwl_feed_line_t *q = &m->players[m->player_count++];
		strlcpy(q->name, o->players[k].name, sizeof(q->name));
		strlcpy(q->username, o->players[k].username, sizeof(q->username));
		q->team = o->players[k].team;
		q->frags = o->players[k].frags;
		if (q->team == 1) o->score[0] = QWLA_AddSat(o->score[0], q->frags);
		else if (q->team == 2) o->score[1] = QWLA_AddSat(o->score[1], q->frags);
	}
	o->winner_team = o->score[0] > o->score[1] ? 1 : o->score[1] > o->score[0] ? 2 : 0;
	m->t1 = o->score[0];
	m->t2 = o->score[1];
	m->winner_team = o->winner_team;
}

// The player of the match, when the series named one (team games).
static void Feed_Potm(json_t *e, qwl_feed_item_t *o)
{
	json_t *pm = json_object_get(e, "player_of_match");
	if (!json_is_object(pm)) return;
	o->potm = true;
	QWLA_CopyStr(pm, "name", o->potm_name, sizeof(o->potm_name));
	QWLA_CopyStr(pm, "username", o->potm_username, sizeof(o->potm_username));
	QWLA_CopyStr(pm, "avatar_id", o->potm_avatar, sizeof(o->potm_avatar));
	QWLA_CopyStr(pm, "cover_id", o->potm_cover, sizeof(o->potm_cover));
	QWLA_CopyStr(pm, "frame_id", o->potm_frame, sizeof(o->potm_frame));
	o->potm_team = QWLA_JSide(pm, "team");
	o->potm_frags = QWLA_JInt(pm, "frags");
	o->potm_deaths = QWLA_JInt(pm, "deaths");
	o->potm_damage = QWLA_JInt(pm, "damage");
	o->potm_maps = QWLA_JInt(pm, "maps");
	o->potm_rating = QWLA_JNum(pm, "rating", -1);
}

// What it was played as: a tournament fixture (its name, its stage, its
// division) or a clan practice, and the two clans either way.
static void Feed_Event(json_t *e, qwl_feed_item_t *o)
{
	json_t *link = json_object_get(e, "tournament"), *c1, *c2;
	o->tournament = json_is_object(link);
	if (!o->tournament) link = json_object_get(e, "prac");
	o->prac = !o->tournament && json_is_object(link);
	if (!json_is_object(link)) return;
	if (o->tournament) {
		QWLA_CopyStr(link, "name", o->event, sizeof(o->event));
		o->final = FixtureStage(link, o->stage, sizeof(o->stage));
	}
	c1 = json_object_get(link, "clan1");
	c2 = json_object_get(link, "clan2");
	if (json_is_object(c1) && json_is_object(c2)) {
		QWLA_ParseClan(c1, &o->clan[0]);
		QWLA_ParseClan(c2, &o->clan[1]);
		o->clans = true;
	}
}

static void Parse_Feed(json_t *r, void *out)
{
	qwl_feed_t *f = (qwl_feed_t *)out;
	json_t *e, *s;
	size_t i;
	f->total = QWLA_JInt(r, "total");
	json_array_foreach(json_object_get(r, "items"), i, e) {
		qwl_feed_item_t *o;
		if (f->count >= QWL_FEED_MAX) { QWL_TableFull("games in the feed (QWL_FEED_MAX)", QWL_FEED_MAX); break; }
		o = &f->items[f->count++];
		o->id = QWLA_JInt(e, "id");
		o->when = json_number_value(json_object_get(e, "received_at"));
		QWLA_CopyStr(e, "mode", o->mode, sizeof(o->mode));
		QWLA_CopyStr(e, "map", o->map, sizeof(o->map));
		o->duration = QWLA_JInt(e, "duration");
		o->type = QWLA_GameType(e);
		o->comments = max(0, QWLA_JInt(e, "comment_count"));
		Feed_Players(e, o);
		if ((s = json_object_get(e, "series")) && json_is_object(s)) Feed_Series(s, o);
		if (!o->map_count) Feed_OneMap(o);
		Feed_Potm(e, o);
		Feed_Event(e, o);
	}
}

static qwla_cache_t kc_feed = QWLA_CACHE(qwl_feed_t, Parse_Feed);

void QWL_API_Feed(const char *mode, const char *region, int type, int offset, qwl_feed_t *out)
{
	char key[96], path[256];
	const char *kind = type >= 0 && type < QWL_GAME_TYPES ? qwl_gtype_ids[type] : "";
	snprintf(key, sizeof(key), "%s|%s|%s|%d", mode, region, kind, offset);
	snprintf(path, sizeof(path), "/api/matches?limit=%d&offset=%d%s%s%s%s%s%s", QWL_FEED_MAX, offset,
	         mode[0] ? "&mode=" : "", mode, region[0] ? "&region=" : "", region, kind[0] ? "&kind=" : "", kind);
	QWLA_CacheGet(&kc_feed, key, path, out);
}

// ---- active games

// The broadcast: the proxy's stream for this game, as qtvplay takes it
// ("id@host:port"), "" when there's none or it isn't sane. The pages put it
// in a console command (qtvplay), so it's only ever made of a number, a
// plain host name (letters, digits, '.', '-') and a port: nothing a command
// line would read as more than the one argument.
static void Parse_Qtv(json_t *e, char *out, size_t n)
{
	const char *host = json_string_value(json_object_get(e, "qtv_host"));
	int id = QWLA_JIntOr(json_object_get(e, "qtv_stream_id"), -1), port = QWLA_JInt(e, "qtv_port");
	out[0] = '\0';
	if (id < 0 || !host || strlen(host) > 64 || !QWLA_Chars(host, ".-") || port < 1 || port > 65535) return;
	snprintf(out, n, "%d@%s:%d", id, host, port);
}

// A live game's maps so far (QWL_FEED_MAPS at most): each one's score and
// winner (a side, else not yet).
static void Live_Maps(json_t *e, qwl_live_t *o)
{
	json_t *mp;
	size_t j;
	json_array_foreach(json_object_get(e, "maps"), j, mp) {
		if (o->map_count >= QWL_FEED_MAPS) { QWL_TableFull("a series' maps in the feed (QWL_FEED_MAPS)", QWL_FEED_MAPS); break; }
		QWLA_CopyStr(mp, "map", o->maps[o->map_count], sizeof(o->maps[0]));
		o->map_score[o->map_count][0] = QWLA_JInt(mp, "result_t1_frags");
		o->map_score[o->map_count][1] = QWLA_JInt(mp, "result_t2_frags");
		o->map_match[o->map_count] = max(0, QWLA_JInt(mp, "match_id"));   // (null till its stats land)
		o->map_winner[o->map_count++] = QWLA_JSide(mp, "winner_team");   // indexes the sides: anything else is "not yet"
	}
}

// One of side t's players (p): who, their frags so far (-1 unknown), and each
// played map's, from that map's {user_id: frags}.
static void Live_Player(json_t *e, json_t *p, int t, qwl_live_player_t *q, int map_count)
{
	json_t *maps = json_object_get(e, "maps");
	char uid[16];
	int k;
	QWLA_CopyStr(p, "username", q->username, sizeof(q->username));
	QWLA_CopyStr(p, "avatar_id", q->avatar, sizeof(q->avatar));
	q->user_id = QWLA_JInt(p, "user_id");
	q->team = t;
	q->elo = json_is_false(json_object_get(p, "ranked")) ? 0 : QWLA_JInt(p, "elo");   // (in placement: provisional, never shown)
	q->frags = QWLA_JIntOr(json_object_get(p, "frags"), -1);
	snprintf(uid, sizeof(uid), "%d", q->user_id);
	for (k = 0; k < QWL_FEED_MAPS; k++) {
		json_t *f = json_object_get(json_object_get(json_array_get(maps, k), "player_frags"), uid);
		q->map_frags[k] = k < map_count ? QWLA_JIntOr(f, -1) : -1;
	}
}

// Its two sides' players, side 1's first (QWL_FEED_PLAYERS at most in all).
static void Live_Players(json_t *e, qwl_live_t *o)
{
	json_t *p;
	size_t j;
	int t;
	for (t = 1; t <= 2; t++) {
		json_array_foreach(json_object_get(e, t == 1 ? "team1" : "team2"), j, p) {
			if (o->player_count >= QWL_FEED_PLAYERS) {
				QWL_TableFull("a game's players in the feed (QWL_FEED_PLAYERS)", QWL_FEED_PLAYERS);
				break;
			}
			Live_Player(e, p, t, &o->players[o->player_count++], o->map_count);
		}
	}
}

// What it's played as: a tournament fixture (its name, its division and
// stage) or a clan practice, and the two clans either way.
static void Live_Event(json_t *e, qwl_live_t *o)
{
	json_t *link = json_object_get(e, "tournament"), *c1, *c2;
	o->tournament = json_is_object(link);
	if (!o->tournament) link = json_object_get(e, "prac");
	o->prac = !o->tournament && json_is_object(link);
	if (!json_is_object(link)) return;
	if (o->tournament) {
		QWLA_CopyStr(link, "name", o->event, sizeof(o->event));
		o->final = FixtureStage(link, o->stage, sizeof(o->stage));
	}
	c1 = json_object_get(link, "clan1");
	c2 = json_object_get(link, "clan2");
	if (json_is_object(c1) && json_is_object(c2)) {
		QWLA_ParseClan(c1, &o->clan[0]);
		QWLA_ParseClan(c2, &o->clan[1]);
		o->clans = true;
	}
}

static void Parse_Lives(json_t *r, void *out)
{
	qwl_lives_t *L = (qwl_lives_t *)out;
	json_t *e;
	size_t i;
	json_array_foreach(json_object_get(r, "items"), i, e) {
		qwl_live_t *o;
		json_t *sc = json_object_get(e, "series_score");
		if (L->count >= QWL_LIVE_MAX) { QWL_TableFull("active games (QWL_LIVE_MAX)", QWL_LIVE_MAX); break; }
		o = &L->items[L->count++];
		o->id = QWLA_JInt(e, "id");
		QWLA_CopyStr(e, "mode", o->mode, sizeof(o->mode));
		o->type = QWLA_GameType(e);
		QWLA_CopyStr(e, "region", o->region, sizeof(o->region));
		QWLA_CopyStr(e, "current_map", o->map, sizeof(o->map));
		QWLA_CopyStr(e, "live_status", o->status, sizeof(o->status));
		o->started = json_number_value(json_object_get(e, "started_at"));
		o->bestof = QWLA_JInt(e, "bestof");
		o->fixed = SeriesFixed(e);
		o->score[0] = QWLA_JIntAt(sc, 0);
		o->score[1] = QWLA_JIntAt(sc, 1);
		o->map_index = QWLA_JInt(e, "current_map_index");
		Live_Maps(e, o);
		Live_Players(e, o);
		Parse_Qtv(e, o->qtv, sizeof(o->qtv));
		Live_Event(e, o);
	}
}

static qwla_cache_t kc_lives = QWLA_CACHE_LIVE(qwl_lives_t, Parse_Lives, 5);

// ---- the season

#define SEASON_PLACEMENT_MAX 100   // a season's placement this many games long at most (the server's word kept sane)

static void Parse_Season(json_t *r, void *out)
{
	qwl_season_t *S = (qwl_season_t *)out;
	json_t *s = json_object_get(r, "season");
	S->placement_games = bound(0, QWLA_JInt(r, "placement_games"), SEASON_PLACEMENT_MAX);   // (said with no season on too)
	if (!json_is_object(s)) return;   // none on
	S->number = max(0, QWLA_JInt(s, "number"));
	QWLA_CopyStr(s, "name", S->name, sizeof(S->name));
	S->starts_at = QWLA_JNum(s, "starts_at", 0);
	S->ends_at = QWLA_JNum(s, "ends_at", 0);
	if (S->ends_at <= S->starts_at) S->ends_at = 0;   // unset, or makes no sense: no end to count down to
}

static qwla_cache_t kc_season = QWLA_CACHE_LIVE(qwl_season_t, Parse_Season, 600);

void QWL_API_Season(qwl_season_t *out)
{
	QWLA_CacheGet(&kc_season, "now", "/api/season", out);
}

// Every season, newest first; a number out of range can't be one.
static void Parse_Seasons(json_t *r, void *out)
{
	qwl_seasons_t *S = (qwl_seasons_t *)out;
	json_t *items = json_object_get(r, "items");
	size_t i;
	for (i = 0; json_is_array(items) && i < json_array_size(items) && S->count < QWL_SEASONS_MAX; i++) {
		json_t *e = json_array_get(items, i);
		qwl_season_item_t *it = &S->items[S->count];
		it->id = QWLA_JInt(e, "id");
		it->number = QWLA_JInt(e, "number");
		if (it->id <= 0 || it->number <= 0) continue;
		QWLA_CopyStr(e, "name", it->name, sizeof(it->name));
		it->active = json_is_true(json_object_get(e, "active"));
		S->count++;
	}
}

static qwla_cache_t kc_seasons = QWLA_CACHE_LIVE(qwl_seasons_t, Parse_Seasons, 600);

void QWL_API_Seasons(qwl_seasons_t *out)
{
	QWLA_CacheGet(&kc_seasons, "all", "/api/seasons", out);
}

// Each solo mode's maps this season; a mode or map past the table's room is
// left out, a map name that doesn't fit is too (it couldn't be the one played).
static void Parse_SeasonMaps(json_t *r, void *out)
{
	qwl_season_maps_t *S = (qwl_season_maps_t *)out;
	json_t *modes = json_object_get(r, "modes");
	size_t i, j;
	for (i = 0; json_is_array(modes) && i < json_array_size(modes) && S->count < QWL_POOL_MODES; i++) {
		json_t *e = json_array_get(modes, i), *maps = json_object_get(e, "maps");
		qwl_mode_pool_t *m = &S->modes[S->count];
		QWLA_CopyStr(e, "mode", m->mode, sizeof(m->mode));
		if (!m->mode[0] || !json_is_array(maps)) continue;
		m->count = 0;
		for (j = 0; j < json_array_size(maps) && m->count < QWL_POOL_MAPS; j++) {
			const char *name = json_string_value(json_array_get(maps, j));
			if (name && name[0] && strlen(name) < sizeof(m->maps[0])) strlcpy(m->maps[m->count++], name, sizeof(m->maps[0]));
		}
		if (m->count) S->count++;
	}
}

static qwla_cache_t kc_season_maps = QWLA_CACHE_LIVE(qwl_season_maps_t, Parse_SeasonMaps, 600);

void QWL_API_SeasonMaps(qwl_season_maps_t *out)
{
	QWLA_CacheGet(&kc_season_maps, "maps", "/api/season/maps", out);
}

void QWL_API_ActiveGames(qwl_lives_t *out)
{
	QWLA_CacheGet(&kc_lives, "live", "/api/active-games", out);
}

// ---- scheduled games

static void Parse_UpSide(json_t *s, qwl_up_side_t *o)
{
	json_t *c = json_object_get(s, "clan"), *p = json_object_get(s, "player"), *v;
	QWLA_ParseKit(c, &o->topcolor, &o->bottomcolor);   // (a player: none)
	if (json_is_object(c)) {
		QWLA_CopyStr(c, "name", o->name, sizeof(o->name));
		QWLA_CopyBytes(c, "team", o->tag, sizeof(o->tag));
		o->clan_id = QWLA_JIntOr(json_object_get(c, "id"), 0);
	}
	else if (json_is_object(p)) {
		QWLA_CopyStr(p, "username", o->name, sizeof(o->name));
		o->user_id = QWLA_JIntOr(json_object_get(p, "user_id"), 0);
	}
	v = json_object_get(s, "seed");
	o->seed = QWLA_JIntOr(v, 0);
}

// A draft ceremony's sides: its two captains stand in for them.
static void Up_Captains(json_t *e, qwl_up_t *o)
{
	json_t *c;
	size_t j;
	json_array_foreach(json_object_get(e, "captains"), j, c) {
		if (j >= 2) break;
		QWLA_CopyStr(c, "username", o->side[j].name, sizeof(o->side[j].name));
		o->side[j].topcolor = -1;
	}
}

// Who casts it, comma separated, and the first caster's Twitch channel: a
// handle that becomes a URL, so letters, digits and '_' only (else none).
static void Up_Casters(json_t *e, qwl_up_t *o)
{
	json_t *c;
	size_t j;
	json_array_foreach(json_object_get(e, "casters"), j, c) {
		const char *nm = json_string_value(json_object_get(c, "username"));
		if (!nm) continue;
		if (o->casters[0]) strlcat(o->casters, ", ", sizeof(o->casters));
		strlcat(o->casters, nm, sizeof(o->casters));
		if (o->twitch[0]) continue;
		QWLA_CopyStr(c, "twitch", o->twitch, sizeof(o->twitch));
		if (o->twitch[0] && !QWLA_Chars(o->twitch, "_")) o->twitch[0] = '\0';
		if (o->twitch[0]) strlcpy(o->twitch_by, nm, sizeof(o->twitch_by));
	}
}

// A tournament's game (official or a draft): its event, division and stage,
// and its casters.
static void Up_Event(json_t *e, qwl_up_t *o)
{
	QWLA_CopyStr(json_object_get(e, "tournament"), "name", o->event, sizeof(o->event));
	QWLA_CopyStr(e, "division", o->division, sizeof(o->division));
	if (o->kind == QWL_UP_DRAFT) strlcpy(o->stage, "DRAFT CEREMONY", sizeof(o->stage));
	else StageText(e, o->stage, sizeof(o->stage));
	Up_Casters(e, o);
}

static void Parse_Upcoming(json_t *r, void *out)
{
	qwl_upcoming_t *U = (qwl_upcoming_t *)out;
	json_t *e;
	size_t i;
	json_array_foreach(json_object_get(r, "items"), i, e) {
		qwl_up_t *o;
		char kind[16] = "", st[16] = "";
		if (U->count >= QWL_UP_MAX) { QWL_TableFull("scheduled games (QWL_UP_MAX)", QWL_UP_MAX); break; }
		o = &U->items[U->count++];
		QWLA_CopyStr(e, "type", kind, sizeof(kind));
		QWLA_CopyStr(e, "status", st, sizeof(st));
		o->kind = !strcmp(kind, "official") ? QWL_UP_OFFICIAL : !strcmp(kind, "draft") ? QWL_UP_DRAFT : QWL_UP_PRAC;
		o->status = !strcmp(st, "live") ? QWL_UP_LIVE : !strcmp(st, "finished") ? QWL_UP_PLAYED : QWL_UP_AHEAD;
		o->when = json_number_value(json_object_get(e, "scheduled_at"));
		QWLA_CopyStr(e, "mode", o->mode, sizeof(o->mode));
		QWLA_CopyStr(e, "region", o->region, sizeof(o->region));
		o->bestof = QWLA_JInt(e, "bestof");
		o->fixed = SeriesFixed(e);
		if (o->kind == QWL_UP_DRAFT) Up_Captains(e, o);
		else {
			Parse_UpSide(json_object_get(e, "side1"), &o->side[0]);
			Parse_UpSide(json_object_get(e, "side2"), &o->side[1]);
		}
		if (o->kind != QWL_UP_PRAC) Up_Event(e, o);
		if (o->kind == QWL_UP_OFFICIAL) o->id = QWLA_JIntOr(json_object_get(e, "fixture_id"), 0);
	}
}

static qwla_cache_t kc_upcoming = QWLA_CACHE_LIVE(qwl_upcoming_t, Parse_Upcoming, 30);

void QWL_API_Upcoming(qwl_upcoming_t *out)
{
	QWLA_CacheGet(&kc_upcoming, "all", "/api/upcoming", out);
}

// ---- match report

static int ItemTook(json_t *items, const char *a, const char *b)
{
	json_t *v = json_object_get(items, a);
	if (!v && b) v = json_object_get(items, b);
	if (json_is_integer(v)) return QWLA_JIntOr(v, 0);
	return QWLA_JInt(v, "took");
}

static int WeaponKills(json_t *w)
{
	json_t *k = json_object_get(w, "kills");
	if (json_is_integer(k)) return QWLA_JIntOr(k, 0);
	if (json_object_get(k, "total")) return QWLA_JInt(k, "total");
	return QWLA_JInt(k, "enemy");
}

// One scoreboard line: the brain's row (names, rating, points) and the KTX
// report's (raw) figures.
static void ParseMrPlayer(json_t *p, json_t *raw, qwl_mr_player_t *o)
{
	json_t *st, *dmg, *items, *w;
	int k;
	memset(o, 0, sizeof(*o));
	QWLA_CopyStr(p, "name", o->name, sizeof(o->name));
	QWLA_CopyStr(p, "username", o->username, sizeof(o->username));
	QWLA_CopyStr(p, "avatar_id", o->avatar, sizeof(o->avatar));
	QWLA_CopyStr(p, "frame_id", o->frame, sizeof(o->frame));
	QWLA_CopyStr(p, "cover_id", o->cover, sizeof(o->cover));
	o->team = QWLA_JSide(p, "team");
	o->frags = QWLA_JInt(p, "frags");
	o->deaths = QWLA_JInt(p, "deaths");
	o->rating = QWLA_JNum(p, "rating", -1);
	o->elo_before = QWLA_JInt(p, "elo_before");
	o->elo_after = QWLA_JInt(p, "elo_after");
	o->ranked = !json_is_false(json_object_get(p, "ranked"));
	o->placement_done = json_is_true(json_object_get(p, "placement_complete"));
	if (!raw) raw = json_object_get(p, "raw");
	if (!raw) return;
	st = json_object_get(raw, "stats"); dmg = json_object_get(raw, "dmg");
	items = json_object_get(raw, "items"); w = json_object_get(raw, "weapons");
	o->frags = QWLA_JIntOr(json_object_get(st, "frags"), o->frags);
	o->deaths = QWLA_JIntOr(json_object_get(st, "deaths"), o->deaths);
	o->suicides = QWLA_JInt(st, "suicides");
	o->tk = QWLA_JInt(st, "tk");
	o->given = QWLA_JInt(dmg, "given");
	o->taken = QWLA_JInt(dmg, "taken");
	o->ew = QWLA_JInt(dmg, "enemy-weapons");
	o->ya = ItemTook(items, "ya", NULL);
	o->ra = ItemTook(items, "ra", NULL);
	o->mh = ItemTook(items, "mh", "health_100");
	o->quad = ItemTook(items, "q", "quad");
	o->pent = ItemTook(items, "p", "pent");
	o->ring = ItemTook(items, "r", "ring");
	o->sg_h = QWLA_JInt(json_object_get(json_object_get(w, "sg"), "acc"), "hits");
	o->sg_a = QWLA_JInt(json_object_get(json_object_get(w, "sg"), "acc"), "attacks");
	o->lg_h = QWLA_JInt(json_object_get(json_object_get(w, "lg"), "acc"), "hits");
	o->lg_a = QWLA_JInt(json_object_get(json_object_get(w, "lg"), "acc"), "attacks");
	o->rl_t = QWLA_JInt(json_object_get(json_object_get(w, "rl"), "pickups"), "taken");
	for (k = 0; k < QWL_WEAPONS; k++) o->kills[k] = WeaponKills(json_object_get(w, qwl_weapon_ids[k]));
	o->rl_d = QWLA_JInt(json_object_get(w, "rl"), "deaths");
}

// A prac's or tournament fixture's sides are clans, wearing their kits.
static void Mr_Clans(json_t *r, qwl_matchrep_t *m)
{
	json_t *link = json_object_get(r, "tournament"), *c1, *c2;
	if (!json_is_object(link)) link = json_object_get(r, "prac");
	c1 = json_object_get(link, "clan1");
	c2 = json_object_get(link, "clan2");
	if (!json_is_object(c1) || !json_is_object(c2)) return;
	QWLA_ParseClan(c1, &m->clan[0]);
	QWLA_ParseClan(c2, &m->clan[1]);
	m->clans = true;
}

// The scoreboard (QWL_MR_PLAYERS at most, each with its KTX row), the sides'
// names (the KTX colours', "red", "blue", when it has them), and whether it's
// a team game.
static void Mr_Players(json_t *r, qwl_matchrep_t *m)
{
	json_t *raw = json_object_get(json_object_get(r, "raw"), "players"), *e;
	size_t i;
	int k, t1 = 0, t2 = 0;
	json_array_foreach(json_object_get(r, "players"), i, e) {
		if (m->player_count >= QWL_MR_PLAYERS) { QWL_TableFull("a match report's players (QWL_MR_PLAYERS)", QWL_MR_PLAYERS); break; }
		ParseMrPlayer(e, json_array_get(raw, i), &m->players[m->player_count++]);
	}
	json_array_foreach(raw, i, e) {
		const char *tn = json_string_value(json_object_get(e, "team"));
		int t = i < (size_t)m->player_count ? m->players[i].team : 0;
		if (tn && t >= 1 && t <= 2 && !m->team_name[t - 1][0]) strlcpy(m->team_name[t - 1], tn, sizeof(m->team_name[0]));
	}
	for (k = 0; k < m->player_count; k++) {
		t1 += m->players[k].team == 1;
		t2 += m->players[k].team == 2;
	}
	m->team_mode = t1 > 1 || t2 > 1;
}

// One of a series' maps (QWL_MR_MAPS at most): its score, its demo, its
// board, its MVP.
static void Mr_SeriesMap(json_t *mp, qwl_matchrep_t *m)
{
	qwl_mr_map_t *o;
	json_t *pp, *mv;
	size_t j;
	if (m->map_count >= QWL_MR_MAPS) { QWL_TableFull("a match report's maps (QWL_MR_MAPS)", QWL_MR_MAPS); return; }
	o = &m->maps[m->map_count++];
	QWLA_CopyStr(mp, "map", o->map, sizeof(o->map));
	o->has_demo = json_is_string(json_object_get(mp, "hub_demo_download_url"));
	o->match_id = QWLA_JInt(mp, "match_id");
	o->winner_team = QWLA_JSide(mp, "winner_team");
	o->t1 = QWLA_JInt(mp, "result_t1_frags");
	o->t2 = QWLA_JInt(mp, "result_t2_frags");
	o->duration = QWLA_JInt(mp, "duration");
	json_array_foreach(json_object_get(mp, "players"), j, pp) {
		if (o->player_count >= QWL_MR_PLAYERS) { QWL_TableFull("a match report's players (QWL_MR_PLAYERS)", QWL_MR_PLAYERS); break; }
		ParseMrPlayer(pp, NULL, &o->players[o->player_count++]);
	}
	mv = json_array_get(json_object_get(mp, "mvp"), 0);
	if (!mv) return;
	QWLA_CopyStr(mv, "username", o->mvp, sizeof(o->mvp));
	if (!o->mvp[0]) QWLA_CopyStr(mv, "name", o->mvp, sizeof(o->mvp));
}

// A player of the match (as many as the table holds): who, their figures,
// and which of them led the match (a bit each, in keys' order).
static void Mr_Potm(json_t *e, qwl_matchrep_t *m)
{
	static const char *const keys[] = { "frags", "kd", "efficiency", "damage_given", "lg_accuracy", "rl_kills", "ra" };
	json_t *l;
	size_t li, bt;
	int q;
	if (m->potm_count >= (int)(sizeof(m->potm) / sizeof(m->potm[0]))) return;
	q = m->potm_count++;
	QWLA_CopyStr(e, "name", m->potm[q].name, sizeof(m->potm[q].name));
	QWLA_CopyStr(e, "username", m->potm[q].username, sizeof(m->potm[q].username));
	QWLA_CopyStr(e, "avatar_id", m->potm[q].avatar, sizeof(m->potm[q].avatar));
	QWLA_CopyStr(e, "cover_id", m->potm[q].cover, sizeof(m->potm[q].cover));
	QWLA_CopyStr(e, "frame_id", m->potm[q].frame, sizeof(m->potm[q].frame));
	m->potm[q].ra = QWLA_JInt(e, "ra");
	m->potm[q].team = QWLA_JSide(e, "team");
	m->potm[q].frags = QWLA_JInt(e, "frags");
	m->potm[q].deaths = QWLA_JInt(e, "deaths");
	m->potm[q].maps = QWLA_JInt(e, "maps");
	m->potm[q].damage = QWLA_JInt(e, "damage_given");
	m->potm[q].rl_kills = QWLA_JInt(e, "rl_kills");
	m->potm[q].rating = QWLA_JNum(e, "rating", -1);
	m->potm[q].eff = QWLA_JNum(e, "efficiency", 0);
	m->potm[q].lg = QWLA_JNum(e, "lg_accuracy", -1);
	json_array_foreach(json_object_get(e, "leads"), li, l) {
		if (!json_is_string(l)) continue;
		for (bt = 0; bt < sizeof(keys) / sizeof(keys[0]); bt++) if (!strcmp(json_string_value(l), keys[bt])) m->potm[q].leads |= 1u << bt;
	}
}

// A series' report: its length, score and result, its maps, the maps it
// didn't need, its players of the match.
static void Mr_Series(json_t *series, qwl_matchrep_t *m)
{
	json_t *e;
	size_t i;
	m->bestof = QWLA_JInt(series, "bestof");
	m->score[0] = QWLA_JIntAt(json_object_get(series, "score"), 0);
	m->score[1] = QWLA_JIntAt(json_object_get(series, "score"), 1);
	m->winner_team = QWLA_JSide(series, "winner_team");
	m->forfeit = json_is_true(json_object_get(series, "forfeit"));
	m->fixed = SeriesFixed(series);
	json_array_foreach(json_object_get(series, "maps"), i, e) {
		Mr_SeriesMap(e, m);
	}
	json_array_foreach(json_object_get(series, "unplayed"), i, e) {
		if (m->unplayed_count >= QWL_MR_MAPS) { QWL_TableFull("a match report's maps (QWL_MR_MAPS)", QWL_MR_MAPS); break; }
		if (!json_is_string(e)) break;
		strlcpy(m->unplayed[m->unplayed_count++], json_string_value(e), sizeof(m->unplayed[0]));
	}
	json_array_foreach(json_object_get(series, "player_of_match"), i, e) {
		Mr_Potm(e, m);
	}
}

// A single map's report (Quick Play's one map, a legacy match): the report is
// the map, its score the frags per side.
static void Mr_OneMap(json_t *r, qwl_matchrep_t *m)
{
	qwl_mr_map_t *o = &m->maps[0];
	int a = 0, b = 0, k;
	m->map_count = 1;
	m->bestof = 1;
	QWLA_CopyStr(r, "map", o->map, sizeof(o->map));
	o->has_demo = json_is_string(json_object_get(r, "hub_demo_download_url"));
	o->match_id = m->id;
	o->duration = QWLA_JInt(r, "duration");
	o->player_count = m->player_count;
	memcpy(o->players, m->players, sizeof(o->players));
	for (k = 0; k < m->player_count; k++) {
		if (m->players[k].team == 1) a = QWLA_AddSat(a, m->players[k].frags);
		else if (m->players[k].team == 2) b = QWLA_AddSat(b, m->players[k].frags);
	}
	o->t1 = a;
	o->t2 = b;
	o->winner_team = a > b ? 1 : b > a ? 2 : 0;
	m->score[0] = a;
	m->score[1] = b;
	m->winner_team = o->winner_team;
}

static void Parse_MatchRep(json_t *r, void *out)
{
	qwl_matchrep_t *m = (qwl_matchrep_t *)out;
	json_t *series = json_object_get(r, "series");
	m->id = QWLA_JInt(r, "id");
	m->quick_play = QWLA_JFlag(r, "quick_play");
	m->prac = json_is_object(json_object_get(r, "prac"));
	m->session_id = QWLA_JInt(r, "session_id");
	m->test_match = QWLA_JInt(r, "test_match") != 0;
	m->received_at = (double)json_integer_value(json_object_get(r, "received_at"));
	QWLA_CopyStr(r, "mode", m->mode, sizeof(m->mode));
	Mr_Clans(r, m);
	Mr_Players(r, m);
	if (json_is_object(series)) Mr_Series(series, m);
	else Mr_OneMap(r, m);   // (a single map's series is null)
}

static qwla_cache_t kc_match = QWLA_CACHE(qwl_matchrep_t, Parse_MatchRep);

void QWL_API_MatchReport(int id, qwl_matchrep_t *out)
{
	char key[96], path[64];
	snprintf(key, sizeof(key), "match|%d", id);
	snprintf(path, sizeof(path), "/api/matches/%d", id);
	QWLA_CacheGet(&kc_match, id > 0 ? key : "", path, out);
}

#define HL_OFFSET_MAX 3600.0   // a demo's match clock starts within this many seconds of it...
#define HL_TIME_MAX   7200.0   // ...a moment comes within this many of the match's start

// The session's pick: final, its report (its last map recorded's match), and the moment (potg) if there is one with
// everything it takes to play — its map's match, a demo the API serves itself
// (a hub-only one isn't fetched), numbers that are numbers, a window of a
// sane length. Anything less: no Play of the Game (potg false), not a broken one.
static void Parse_Highlights(json_t *r, void *out)
{
	qwl_highlights_t *h = (qwl_highlights_t *)out;
	json_t *p = json_object_get(r, "potg"), *hl = json_object_get(p, "highlight"), *m;
	size_t i;
	double off = json_number_value(json_object_get(p, "demo_offset_seconds"));
	double from = json_number_value(json_object_get(hl, "start_seconds")), to = json_number_value(json_object_get(hl, "end_seconds"));
	h->final = json_is_true(json_object_get(r, "final"));
	json_array_foreach(json_object_get(r, "maps"), i, m) {   // (the series' maps, recorded, in order: its report is the last's)
		int id = QWLA_JInt(m, "match_id");
		if (id > 0) h->report_id = id;
	}
	if (!json_is_object(p) || !json_is_object(hl)) return;
	h->match_id = QWLA_JInt(p, "match_id");
	QWLA_CopyStr(p, "demo_url", h->demo_url, sizeof(h->demo_url));
	QWLA_CopyStr(hl, "player", h->player, sizeof(h->player));
	h->user_id = QWLA_JInt(p, "user_id");
	if (!json_is_number(json_object_get(p, "demo_offset_seconds")) || !json_is_number(json_object_get(hl, "start_seconds"))
	    || !json_is_number(json_object_get(hl, "end_seconds")))
		return;
	if (!isfinite(off) || !isfinite(from) || !isfinite(to)) return;
	if (off < 0 || off > HL_OFFSET_MAX || from < 0 || from > HL_TIME_MAX || to <= from || to - from > QWL_HL_SPAN) return;
	if (h->match_id <= 0 || h->demo_url[0] != '/' || !h->player[0]) return;
	h->demo_offset = (float)off;
	h->start = (float)from;
	h->end = (float)to;
	h->potg = true;
}

static qwla_cache_t kc_highlights = QWLA_CACHE_LIVE(qwl_highlights_t, Parse_Highlights, QWL_HL_POLL);

void QWL_API_SessionHighlights(int session_id, qwl_highlights_t *out)
{
	char key[96], path[64];
	snprintf(key, sizeof(key), "highlights|%d", session_id);
	snprintf(path, sizeof(path), "/api/sessions/%d/highlights", session_id);
	QWLA_CacheGet(&kc_highlights, session_id > 0 ? key : "", path, out);   // empty key = fetch nothing
}

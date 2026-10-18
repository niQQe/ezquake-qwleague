/*
QWLeague API client: recent, active and scheduled games, the season and a
match report. The client's shape and
the shared machinery: qwl_api_internal.h.
*/

#include "quakedef.h"
#include "qwl_api.h"
#include "qwl_api_internal.h"

static void Parse_FeedClan(json_t *c, qwl_feed_clan_t *o)
{
	json_t *v;
	QWLA_CopyStr(c, "name", o->name, sizeof(o->name));
	QWLA_CopyStr(c, "team", o->tag, sizeof(o->tag));
	v = json_object_get(c, "topcolor");    o->topcolor = json_is_integer(v) ? (int)json_integer_value(v) : -1;
	v = json_object_get(c, "bottomcolor"); o->bottomcolor = json_is_integer(v) ? (int)json_integer_value(v) : -1;
}

static void Parse_Feed(json_t *r, void *out)
{
	qwl_feed_t *f = (qwl_feed_t *)out;
	json_t *e, *p, *s, *mp, *link;
	size_t i, j;
	f->total = QWLA_JInt(r, "total");
	json_array_foreach(json_object_get(r, "items"), i, e) {
		qwl_feed_item_t *o;
		if (f->count >= QWL_FEED_MAX) break;
		o = &f->items[f->count++];
		o->id = QWLA_JInt(e, "id");
		o->when = json_number_value(json_object_get(e, "received_at"));
		QWLA_CopyStr(e, "mode", o->mode, sizeof(o->mode));
		QWLA_CopyStr(e, "map", o->map, sizeof(o->map));
		o->duration = QWLA_JInt(e, "duration");
		json_array_foreach(json_object_get(e, "players"), j, p) {
			qwl_feed_player_t *q;
			if (o->player_count >= QWL_FEED_PLAYERS) break;
			q = &o->players[o->player_count++];
			QWLA_CopyStr(p, "name", q->name, sizeof(q->name));
			QWLA_CopyStr(p, "username", q->username, sizeof(q->username));
			QWLA_CopyStr(p, "avatar_id", q->avatar, sizeof(q->avatar));
			q->team = QWLA_JInt(p, "team");
			q->frags = QWLA_JInt(p, "frags");
			q->deaths = QWLA_JInt(p, "deaths");
			q->elo_before = QWLA_JInt(p, "elo_before");
			q->elo_after = QWLA_JInt(p, "elo_after");
		}
		if ((s = json_object_get(e, "series")) && json_is_object(s)) {
			json_t *sc = json_object_get(s, "score");
			o->bestof = QWLA_JInt(s, "bestof");
			o->score[0] = (int)json_integer_value(json_array_get(sc, 0));
			o->score[1] = (int)json_integer_value(json_array_get(sc, 1));
			o->winner_team = QWLA_JInt(s, "winner_team");
			o->forfeit = json_is_true(json_object_get(s, "forfeit"));
			{
				char fmt[16] = "";
				QWLA_CopyStr(s, "series_format", fmt, sizeof(fmt));
				o->fixed = !strcmp(fmt, "fixed");
			}
			json_array_foreach(json_object_get(s, "maps"), j, mp) {
				qwl_feed_map_t *m;
				json_t *pl = json_object_get(mp, "players"), *pp;
				size_t k;
				if (!json_array_size(pl)) continue;   // not played
				if (o->map_count >= QWL_FEED_MAPS) break;
				m = &o->maps[o->map_count++];
				QWLA_CopyStr(mp, "map", m->map, sizeof(m->map));
				m->t1 = QWLA_JInt(mp, "result_t1_frags");
				m->t2 = QWLA_JInt(mp, "result_t2_frags");
				m->winner_team = QWLA_JInt(mp, "winner_team");
				json_array_foreach(pl, k, pp) {
					qwl_feed_line_t *q;
					if (m->player_count >= QWL_FEED_PLAYERS) break;
					q = &m->players[m->player_count++];
					QWLA_CopyStr(pp, "name", q->name, sizeof(q->name));
					QWLA_CopyStr(pp, "username", q->username, sizeof(q->username));
					q->team = QWLA_JInt(pp, "team");
					q->frags = QWLA_JInt(pp, "frags");
				}
			}
		}
		if (!o->map_count) {
			// a single map (an old match, no series): one column of its own
			// players; the score is the frags per side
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
				if (q->team == 1) o->score[0] += q->frags;
				else if (q->team == 2) o->score[1] += q->frags;
			}
			o->winner_team = o->score[0] > o->score[1] ? 1 : o->score[1] > o->score[0] ? 2 : 0;
			m->t1 = o->score[0];
			m->t2 = o->score[1];
			m->winner_team = o->winner_team;
		}
		// the player of the match, when the series named one (team games)
		{
			json_t *pm = json_object_get(e, "player_of_match"), *rt;
			if (json_is_object(pm)) {
				o->potm = true;
				QWLA_CopyStr(pm, "name", o->potm_name, sizeof(o->potm_name));
				QWLA_CopyStr(pm, "username", o->potm_username, sizeof(o->potm_username));
				QWLA_CopyStr(pm, "avatar_id", o->potm_avatar, sizeof(o->potm_avatar));
				QWLA_CopyStr(pm, "cover_id", o->potm_cover, sizeof(o->potm_cover));
				QWLA_CopyStr(pm, "frame_id", o->potm_frame, sizeof(o->potm_frame));
				o->potm_team = QWLA_JInt(pm, "team");
				o->potm_frags = QWLA_JInt(pm, "frags");
				o->potm_deaths = QWLA_JInt(pm, "deaths");
				o->potm_damage = QWLA_JInt(pm, "damage");
				o->potm_maps = QWLA_JInt(pm, "maps");
				rt = json_object_get(pm, "rating");
				o->potm_rating = json_is_number(rt) ? (float)json_number_value(rt) : -1;
			}
		}
		link = json_object_get(e, "tournament");
		o->tournament = json_is_object(link);
		if (!o->tournament) link = json_object_get(e, "prac");
		o->prac = !o->tournament && json_is_object(link);
		if (json_is_object(link)) {
			json_t *c1 = json_object_get(link, "clan1"), *c2 = json_object_get(link, "clan2");
			if (o->tournament) {
				// the stage, as the web reads it: Final / Semifinal / Quarterfinal
				// counted back from the bracket's rounds, else the group round
				char st[16] = "", note[24] = "", div[32] = "";
				int round = QWLA_JInt(link, "round"), rounds = QWLA_JInt(link, "playoff_rounds");
				QWLA_CopyStr(link, "name", o->event, sizeof(o->event));
				QWLA_CopyStr(link, "stage", st, sizeof(st));
				QWLA_CopyStr(link, "bracket_note", note, sizeof(note));
				QWLA_CopyStr(link, "division", div, sizeof(div));
				if (!strcmp(note, "third_place")) strlcpy(o->stage, "THIRD PLACE", sizeof(o->stage));
				else if (!strcmp(st, "playoff")) {
					int back = rounds - round;
					o->final = back == 0;
					if (back == 0) strlcpy(o->stage, "FINAL", sizeof(o->stage));
					else if (back == 1) strlcpy(o->stage, "SEMIFINAL", sizeof(o->stage));
					else if (back == 2) strlcpy(o->stage, "QUARTERFINAL", sizeof(o->stage));
					else snprintf(o->stage, sizeof(o->stage), "PLAYOFFS - ROUND %d", round);
				}
				else if (round > 0) snprintf(o->stage, sizeof(o->stage), "GROUP - ROUND %d", round);
				else if (st[0]) strlcpy(o->stage, "GROUP STAGE", sizeof(o->stage));
				if (div[0] && o->stage[0]) {
					char tmp[48];
					snprintf(tmp, sizeof(tmp), "%s - %s", div, o->stage);
					strlcpy(o->stage, tmp, sizeof(o->stage));
				}
			}
			if (json_is_object(c1) && json_is_object(c2)) {
				Parse_FeedClan(c1, &o->clan[0]);
				Parse_FeedClan(c2, &o->clan[1]);
				o->clans = true;
			}
		}
	}
}

static qwla_cache_t kc_feed = QWLA_CACHE(qwl_feed_t, Parse_Feed);

void QWL_API_Feed(const char *mode, const char *region, int offset, qwl_feed_t *out)
{
	char key[96], path[256];
	snprintf(key, sizeof(key), "%s|%s|%d", mode, region, offset);
	snprintf(path, sizeof(path), "/api/matches?limit=%d&offset=%d%s%s%s%s", QWL_FEED_MAX, offset,
	         mode[0] ? "&mode=" : "", mode, region[0] ? "&region=" : "", region);
	QWLA_CacheGet(&kc_feed, key, path, out);
}

// ---- active games

static void Parse_Lives(json_t *r, void *out)
{
	qwl_lives_t *L = (qwl_lives_t *)out;
	json_t *e, *p, *mp, *link;
	size_t i, j;
	json_array_foreach(json_object_get(r, "items"), i, e) {
		qwl_live_t *o;
		json_t *sc = json_object_get(e, "series_score"), *v;
		char fmt[16] = "";
		int t;
		if (L->count >= QWL_LIVE_MAX) break;
		o = &L->items[L->count++];
		o->id = QWLA_JInt(e, "id");
		QWLA_CopyStr(e, "mode", o->mode, sizeof(o->mode));
		QWLA_CopyStr(e, "region", o->region, sizeof(o->region));
		QWLA_CopyStr(e, "current_map", o->map, sizeof(o->map));
		QWLA_CopyStr(e, "live_status", o->status, sizeof(o->status));
		o->started = json_number_value(json_object_get(e, "started_at"));
		o->live_at = json_number_value(json_object_get(e, "live_at"));
		o->bestof = QWLA_JInt(e, "bestof");
		QWLA_CopyStr(e, "series_format", fmt, sizeof(fmt));
		o->fixed = !strcmp(fmt, "fixed");
		o->score[0] = (int)json_integer_value(json_array_get(sc, 0));
		o->score[1] = (int)json_integer_value(json_array_get(sc, 1));
		o->map_index = QWLA_JInt(e, "current_map_index");
		json_array_foreach(json_object_get(e, "maps"), j, mp) {
			if (o->map_count >= QWL_FEED_MAPS) break;
			QWLA_CopyStr(mp, "map", o->maps[o->map_count], sizeof(o->maps[0]));
			t = QWLA_JInt(mp, "winner_team");
			o->map_winner[o->map_count++] = t == 1 || t == 2 ? t : 0;   // indexes the sides: anything else is "not yet"
		}
		for (t = 1; t <= 2; t++) {
			json_array_foreach(json_object_get(e, t == 1 ? "team1" : "team2"), j, p) {
				qwl_live_player_t *q;
				if (o->player_count >= QWL_FEED_PLAYERS) break;
				q = &o->players[o->player_count++];
				QWLA_CopyStr(p, "username", q->username, sizeof(q->username));
				QWLA_CopyStr(p, "avatar_id", q->avatar, sizeof(q->avatar));
				q->team = t;
				q->elo = QWLA_JInt(p, "elo");
				v = json_object_get(p, "frags");
				q->frags = json_is_integer(v) ? (int)json_integer_value(v) : -1;
			}
		}
		// the broadcast: the proxy's stream for this game, as qtvplay takes it
		if (json_is_integer(json_object_get(e, "qtv_stream_id")) && json_is_string(json_object_get(e, "qtv_host")))
			snprintf(o->qtv, sizeof(o->qtv), "%d@%s:%d", QWLA_JInt(e, "qtv_stream_id"),
			         json_string_value(json_object_get(e, "qtv_host")), QWLA_JInt(e, "qtv_port"));
		link = json_object_get(e, "tournament");
		o->tournament = json_is_object(link);
		if (!o->tournament) link = json_object_get(e, "prac");
		o->prac = !o->tournament && json_is_object(link);
		if (json_is_object(link)) {
			json_t *c1 = json_object_get(link, "clan1"), *c2 = json_object_get(link, "clan2");
			if (o->tournament) QWLA_CopyStr(link, "name", o->event, sizeof(o->event));
			if (json_is_object(c1) && json_is_object(c2)) {
				Parse_FeedClan(c1, &o->clan[0]);
				Parse_FeedClan(c2, &o->clan[1]);
				o->clans = true;
			}
		}
	}
}

static qwla_cache_t kc_lives = QWLA_CACHE_LIVE(qwl_lives_t, Parse_Lives, 5);

// ---- the season

static void Parse_Season(json_t *r, void *out)
{
	qwl_season_t *S = (qwl_season_t *)out;
	json_t *s = json_object_get(r, "season");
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
	o->topcolor = o->bottomcolor = -1;
	if (json_is_object(c)) {
		QWLA_CopyStr(c, "name", o->name, sizeof(o->name));
		QWLA_CopyStr(c, "team", o->tag, sizeof(o->tag));
		v = json_object_get(c, "topcolor");
		o->topcolor = json_is_integer(v) ? (int)json_integer_value(v) : -1;
		v = json_object_get(c, "bottomcolor");
		o->bottomcolor = json_is_integer(v) ? (int)json_integer_value(v) : -1;
	}
	else if (json_is_object(p)) QWLA_CopyStr(p, "username", o->name, sizeof(o->name));
	v = json_object_get(s, "seed");
	o->seed = json_is_integer(v) ? (int)json_integer_value(v) : 0;
}

static void Parse_Upcoming(json_t *r, void *out)
{
	qwl_upcoming_t *U = (qwl_upcoming_t *)out;
	json_t *e, *c;
	size_t i, j;
	json_array_foreach(json_object_get(r, "items"), i, e) {
		qwl_up_t *o;
		char kind[16] = "", st[16] = "", fmt[16] = "";
		if (U->count >= QWL_UP_MAX) break;
		o = &U->items[U->count++];
		QWLA_CopyStr(e, "type", kind, sizeof(kind));
		QWLA_CopyStr(e, "status", st, sizeof(st));
		QWLA_CopyStr(e, "series_format", fmt, sizeof(fmt));
		o->kind = !strcmp(kind, "official") ? QWL_UP_OFFICIAL : !strcmp(kind, "draft") ? QWL_UP_DRAFT : QWL_UP_PRAC;
		o->status = !strcmp(st, "live") ? QWL_UP_LIVE : !strcmp(st, "finished") ? QWL_UP_PLAYED : QWL_UP_AHEAD;
		o->when = json_number_value(json_object_get(e, "scheduled_at"));
		QWLA_CopyStr(e, "mode", o->mode, sizeof(o->mode));
		QWLA_CopyStr(e, "region", o->region, sizeof(o->region));
		o->bestof = QWLA_JInt(e, "bestof");
		o->fixed = !strcmp(fmt, "fixed");
		if (o->kind == QWL_UP_DRAFT) {
			// a draft ceremony: its captains stand in for the sides
			json_array_foreach(json_object_get(e, "captains"), j, c) {
				if (j >= 2) break;
				QWLA_CopyStr(c, "username", o->side[j].name, sizeof(o->side[j].name));
				o->side[j].topcolor = -1;
			}
		}
		else {
			Parse_UpSide(json_object_get(e, "side1"), &o->side[0]);
			Parse_UpSide(json_object_get(e, "side2"), &o->side[1]);
		}
		if (o->kind != QWL_UP_PRAC) {
			json_t *tn = json_object_get(e, "tournament");
			char stage[16] = "";
			int round = QWLA_JInt(e, "round");
			QWLA_CopyStr(tn, "name", o->event, sizeof(o->event));
			QWLA_CopyStr(e, "stage", stage, sizeof(stage));
			QWLA_CopyStr(e, "division", o->division, sizeof(o->division));
			if (o->kind == QWL_UP_DRAFT) strlcpy(o->stage, "DRAFT CEREMONY", sizeof(o->stage));
			else if (!strcmp(stage, "playoff")) snprintf(o->stage, sizeof(o->stage), round > 0 ? "PLAYOFFS - ROUND %d" : "PLAYOFFS", round);
			else if (stage[0]) snprintf(o->stage, sizeof(o->stage), round > 0 ? "GROUP - ROUND %d" : "GROUP STAGE", round);
			json_array_foreach(json_object_get(e, "casters"), j, c) {
				const char *nm = json_string_value(json_object_get(c, "username"));
				if (!nm) continue;
				if (o->casters[0]) strlcat(o->casters, ", ", sizeof(o->casters));
				strlcat(o->casters, nm, sizeof(o->casters));
				if (!o->twitch[0]) {
					QWLA_CopyStr(c, "twitch", o->twitch, sizeof(o->twitch));
					if (o->twitch[0]) strlcpy(o->twitch_by, nm, sizeof(o->twitch_by));
				}
			}
		}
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
	if (json_is_integer(v)) return (int)json_integer_value(v);
	return QWLA_JInt(v, "took");
}

static int WeaponKills(json_t *w)
{
	json_t *k = json_object_get(w, "kills");
	if (json_is_integer(k)) return (int)json_integer_value(k);
	if (json_object_get(k, "total")) return QWLA_JInt(k, "total");
	return QWLA_JInt(k, "enemy");
}

// One scoreboard line: the brain's row (names, rating, points) and the KTX
// report's (raw) figures.
static void ParseMrPlayer(json_t *p, json_t *raw, qwl_mr_player_t *o)
{
	json_t *st, *dmg, *items, *w, *v;
	memset(o, 0, sizeof(*o));
	QWLA_CopyStr(p, "name", o->name, sizeof(o->name));
	QWLA_CopyStr(p, "username", o->username, sizeof(o->username));
	QWLA_CopyStr(p, "avatar_id", o->avatar, sizeof(o->avatar));
	QWLA_CopyStr(p, "frame_id", o->frame, sizeof(o->frame));
	QWLA_CopyStr(p, "cover_id", o->cover, sizeof(o->cover));
	o->team = QWLA_JInt(p, "team");
	o->frags = QWLA_JInt(p, "frags");
	o->deaths = QWLA_JInt(p, "deaths");
	o->rating = QWLA_JNum(p, "rating", -1);
	o->elo_before = QWLA_JInt(p, "elo_before");
	o->elo_after = QWLA_JInt(p, "elo_after");
	if (!raw) raw = json_object_get(p, "raw");
	if (!raw) return;
	st = json_object_get(raw, "stats"); dmg = json_object_get(raw, "dmg");
	items = json_object_get(raw, "items"); w = json_object_get(raw, "weapons");
	if ((v = json_object_get(st, "frags"))) o->frags = (int)json_integer_value(v);
	if ((v = json_object_get(st, "deaths"))) o->deaths = (int)json_integer_value(v);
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
	o->rl_k = WeaponKills(json_object_get(w, "rl"));
	o->rl_d = QWLA_JInt(json_object_get(w, "rl"), "deaths");
}

static void Parse_MatchRep(json_t *r, void *out)
{
	qwl_matchrep_t *m = (qwl_matchrep_t *)out;
	json_t *series = json_object_get(r, "series"), *players = json_object_get(r, "players"), *raw = json_object_get(r, "raw"), *e;
	size_t i;
	int k;
	m->id = QWLA_JInt(r, "id");
	m->session_id = QWLA_JInt(r, "session_id");
	m->official = QWLA_JInt(r, "official") != 0;
	m->test_match = QWLA_JInt(r, "test_match") != 0;
	m->received_at = (double)json_integer_value(json_object_get(r, "received_at"));
	QWLA_CopyStr(r, "mode", m->mode, sizeof(m->mode));
	json_array_foreach(players, i, e) {
		if (m->player_count >= QWL_MR_PLAYERS) break;
		ParseMrPlayer(e, json_array_get(json_object_get(raw, "players"), i), &m->players[m->player_count++]);
	}
	// team names: the KTX colours' names ("red", "blue") when it has them
	json_array_foreach(json_object_get(raw, "players"), i, e) {
		const char *tn = json_string_value(json_object_get(e, "team"));
		int t = i < (size_t)m->player_count ? m->players[i].team : 0;
		if (tn && t >= 1 && t <= 2 && !m->team_name[t - 1][0]) strlcpy(m->team_name[t - 1], tn, sizeof(m->team_name[0]));
	}
	{
		int t1 = 0, t2 = 0;
		for (k = 0; k < m->player_count; k++) { t1 += m->players[k].team == 1; t2 += m->players[k].team == 2; }
		m->team_mode = t1 > 1 || t2 > 1;
	}
	if (series) {
		json_t *mp;
		m->bestof = QWLA_JInt(series, "bestof");
		m->score[0] = (int)json_integer_value(json_array_get(json_object_get(series, "score"), 0));
		m->score[1] = (int)json_integer_value(json_array_get(json_object_get(series, "score"), 1));
		m->winner_team = QWLA_JInt(series, "winner_team");
		m->forfeit = json_is_true(json_object_get(series, "forfeit"));
		json_array_foreach(json_object_get(series, "maps"), i, mp) {
			qwl_mr_map_t *o;
			json_t *pp, *mv;
			size_t j;
			if (m->map_count >= QWL_MR_MAPS) break;
			o = &m->maps[m->map_count++];
			QWLA_CopyStr(mp, "map", o->map, sizeof(o->map));
			QWLA_CopyStr(mp, "hub_demo_url", o->hub_url, sizeof(o->hub_url));
			o->has_demo = json_is_string(json_object_get(mp, "hub_demo_download_url"));
			o->match_id = QWLA_JInt(mp, "match_id");
			o->winner_team = QWLA_JInt(mp, "winner_team");
			o->t1 = QWLA_JInt(mp, "result_t1_frags");
			o->t2 = QWLA_JInt(mp, "result_t2_frags");
			o->duration = QWLA_JInt(mp, "duration");
			json_array_foreach(json_object_get(mp, "players"), j, pp) {
				if (o->player_count >= QWL_MR_PLAYERS) break;
				ParseMrPlayer(pp, NULL, &o->players[o->player_count++]);
			}
			mv = json_array_get(json_object_get(mp, "mvp"), 0);
			if (mv) {
				QWLA_CopyStr(mv, "username", o->mvp, sizeof(o->mvp));
				if (!o->mvp[0]) QWLA_CopyStr(mv, "name", o->mvp, sizeof(o->mvp));
			}
		}
		json_array_foreach(json_object_get(series, "player_of_match"), i, e) {
			int q;
			if (m->potm_count >= 4) break;
			q = m->potm_count++;
			QWLA_CopyStr(e, "name", m->potm[q].name, sizeof(m->potm[q].name));
			QWLA_CopyStr(e, "username", m->potm[q].username, sizeof(m->potm[q].username));
			QWLA_CopyStr(e, "avatar_id", m->potm[q].avatar, sizeof(m->potm[q].avatar));
			QWLA_CopyStr(e, "cover_id", m->potm[q].cover, sizeof(m->potm[q].cover));
			QWLA_CopyStr(e, "frame_id", m->potm[q].frame, sizeof(m->potm[q].frame));
			m->potm[q].ra = QWLA_JInt(e, "ra");
			m->potm[q].team = QWLA_JInt(e, "team");
			m->potm[q].frags = QWLA_JInt(e, "frags");
			m->potm[q].deaths = QWLA_JInt(e, "deaths");
			m->potm[q].maps = QWLA_JInt(e, "maps");
			m->potm[q].damage = QWLA_JInt(e, "damage_given");
			m->potm[q].rl_kills = QWLA_JInt(e, "rl_kills");
			m->potm[q].rating = QWLA_JNum(e, "rating", -1);
			m->potm[q].eff = QWLA_JNum(e, "efficiency", -1);
			m->potm[q].lg = QWLA_JNum(e, "lg_accuracy", -1);
			{
				static const char *keys[7] = { "frags", "kd", "efficiency", "damage_given", "lg_accuracy", "rl_kills", "ra" };
				json_t *l;
				size_t li;
				int bt;
				json_array_foreach(json_object_get(e, "leads"), li, l) {
					for (bt = 0; bt < 7; bt++) if (json_is_string(l) && !strcmp(json_string_value(l), keys[bt])) m->potm[q].leads |= 1 << bt;
				}
			}
		}
	}
	else {
		// a single map: the report is the map
		qwl_mr_map_t *o = &m->maps[0];
		int a = 0, b = 0;
		m->map_count = 1;
		m->bestof = 1;
		QWLA_CopyStr(r, "map", o->map, sizeof(o->map));
		QWLA_CopyStr(r, "hub_demo_url", o->hub_url, sizeof(o->hub_url));
		o->has_demo = json_is_string(json_object_get(r, "hub_demo_download_url"));
		o->match_id = m->id;
		o->duration = QWLA_JInt(r, "duration");
		o->player_count = m->player_count;
		memcpy(o->players, m->players, sizeof(o->players));
		for (k = 0; k < m->player_count; k++) { if (m->players[k].team == 1) a += m->players[k].frags; else b += m->players[k].frags; }
		o->t1 = a; o->t2 = b;
		o->winner_team = a > b ? 1 : b > a ? 2 : 0;
		m->score[0] = a; m->score[1] = b;
		m->winner_team = o->winner_team;
	}
}

static qwla_cache_t kc_match = QWLA_CACHE(qwl_matchrep_t, Parse_MatchRep);

void QWL_API_MatchReport(int id, qwl_matchrep_t *out)
{
	char key[96], path[64];
	snprintf(key, sizeof(key), "match|%d", id);
	snprintf(path, sizeof(path), "/api/matches/%d", id);
	QWLA_CacheGet(&kc_match, id > 0 ? key : "", path, out);
}

// ---------------------------------------------------------------------------
// matchmaking: the queue and the match it finds (qwl_api.h's qwl_mm_t)
//
// Polled as the website does (frontend matchmaking.svelte.ts): the heartbeat
// keeps a search alive (the server drops one unheard for 90 s) and says when
// it's matched; the match itself is fetched every second while it forms. A
// write answers with what it changed and the snapshot takes that at once; a
// fetch begun before a write is dropped (mm_edits), so it can't put back the
// old.

#define MM_BEAT_SEARCHING 3.0   // the heartbeat while searching or in a match...
#define MM_BEAT_IDLE      8.0   // ...and idle (it finds a search begun on the website)
#define MM_SESSION_FORMING 1.0  // the match while it forms...
#define MM_SESSION_ACTIVE  3.0  // ...and once it's on

static qwl_mm_t mm;                       // qwla_mutex
static double   mm_beat_at = -1000, mm_session_at = -1000;
static qbool    mm_beat_busy, mm_session_busy;
static int      mm_edits;                 // writes made: a fetch begun before one is stale
static int      mm_my_id;                 // who you are, as the match's GET says (qwla_mutex)

// Unix seconds as Sys_DoubleTime's clock (0 stays 0).
static double MM_Local(json_t *o, const char *k)
{
	json_t *v = json_object_get(o, k);
	return json_is_number(v) ? Sys_DoubleTime() + (json_number_value(v) - (double)time(NULL)) : 0;
}

static qwl_ss_t MM_Status(const char *s)
{
	static const char *names[] = { "", "ready_check", "banning", "spawning", "active", "finished", "aborted" };
	int i;
	for (i = 1; i < (int)(sizeof(names) / sizeof(names[0])); i++) if (!strcmp(s, names[i])) return (qwl_ss_t)i;
	return QWL_SS_NONE;
}

// GET /api/session/<id> (and what /ready and /vote answer) into mm. Under qwla_mutex.
static void MM_ParseSession(json_t *r)
{
	json_t *v, *e, *counts = json_object_get(r, "vote_counts");
	size_t i;
	char st[24];
	int me;
	if (json_is_integer(json_object_get(r, "my_user_id"))) mm_my_id = QWLA_JInt(r, "my_user_id");   // only the GET says who you are: kept for /ready's and /vote's answers
	me = mm_my_id;
	QWLA_CopyStr(r, "status", st, sizeof(st));
	mm.session_id = QWLA_JInt(r, "id");
	mm.status = MM_Status(st);
	QWLA_CopyStr(r, "mode", mm.mode, sizeof(mm.mode));
	mm.ready_deadline = MM_Local(r, "ready_deadline");
	mm.vote_deadline = MM_Local(r, "vote_deadline");
	mm.connect_deadline = MM_Local(r, "connect_deadline");
	if (json_is_integer(json_object_get(r, "my_team"))) mm.my_team = QWLA_JInt(r, "my_team");
	mm.n_players = 0;
	json_array_foreach(json_object_get(r, "players"), i, e) {
		qwl_mm_player_t *p;
		if (mm.n_players >= QWL_MM_PLAYERS) break;
		p = &mm.players[mm.n_players++];
		memset(p, 0, sizeof(*p));
		p->user_id = QWLA_JInt(e, "user_id");
		QWLA_CopyStr(e, "username", p->name, sizeof(p->name));
		QWLA_CopyStr(e, "avatar_id", p->avatar, sizeof(p->avatar));
		QWLA_CopyStr(e, "cover_id", p->cover, sizeof(p->cover));
		QWLA_CopyStr(e, "country", p->country, sizeof(p->country));
		p->elo = QWLA_JInt(e, "elo");
		p->team = QWLA_JInt(e, "team");
		p->ready = json_is_true(json_object_get(e, "ready"));
		p->connected = json_is_number(json_object_get(e, "connected_at"));
		p->masked = json_is_true(json_object_get(e, "masked"));
		p->me = me && p->user_id == me;
	}
	mm.n_pool = 0;
	json_array_foreach(json_object_get(r, "pool"), i, v) {
		qwl_mm_map_t *m;
		if (!json_is_string(v) || mm.n_pool >= QWL_POOL_MAPS) continue;
		m = &mm.pool[mm.n_pool++];
		memset(m, 0, sizeof(*m));
		strlcpy(m->map, json_string_value(v), sizeof(m->map));
		e = json_object_get(counts, m->map);
		m->picks = QWLA_JInt(e, "picks");
		m->bans = QWLA_JInt(e, "bans");
	}
	if ((v = json_object_get(r, "my_votes")) && json_is_array(v)) {   // only on the GET and /vote's answer
		int k;
		for (k = 0; k < mm.n_pool; k++) mm.pool[k].mine = 0;
		json_array_foreach(v, i, e) {
			char map[24], kind[8];
			QWLA_CopyStr(e, "map", map, sizeof(map));
			QWLA_CopyStr(e, "kind", kind, sizeof(kind));
			for (k = 0; k < mm.n_pool; k++) if (!strcmp(mm.pool[k].map, map)) mm.pool[k].mine = strcmp(kind, "ban") ? 1 : -1;
		}
	}
	mm.picks_per_player = QWLA_JInt(r, "picks_per_player");
	mm.bans_per_player = QWLA_JInt(r, "bans_per_player");
	mm.votes_cast = QWLA_JInt(r, "votes_cast");
	mm.votes_expected = QWLA_JInt(r, "votes_expected");
	mm.n_series = 0;
	json_array_foreach(json_object_get(r, "series_maps"), i, e) {
		int at = QWLA_JInt(e, "map_index");
		if (at < 0 || at >= QWL_MM_SERIES) continue;
		QWLA_CopyStr(e, "map", mm.series[at], sizeof(mm.series[0]));
		mm.n_series = max(mm.n_series, at + 1);
	}
	if (json_is_string(json_object_get(r, "server_host")) && json_is_integer(json_object_get(r, "server_port")))
		snprintf(mm.server, sizeof(mm.server), "%s:%d", json_string_value(json_object_get(r, "server_host")), QWLA_JInt(r, "server_port"));
	else mm.server[0] = '\0';
	if (json_is_string(json_object_get(r, "my_match_token"))) QWLA_CopyStr(r, "my_match_token", mm.token, sizeof(mm.token));
	if (mm.status == QWL_SS_FINISHED || mm.status == QWL_SS_ABORTED) mm.phase = QWL_MM_OFF;   // over (the heartbeat says if you're searching again)
	mm.gen++;
}

static int MM_Beat_Job(void *p)
{
	static char buf[QWLA_RESP_MAX];
	qwla_buf_t out = { buf, 0, sizeof(buf) };
	char err[160], st[16];
	json_error_t jerr;
	json_t *root = NULL, *v;
	int edits = (int)(intptr_t)p;
	size_t i;
	long status = QWLA_Request("POST", "/api/queue/heartbeat", "{}", true, &out, NULL, err, sizeof(err));
	if (status == 200) root = json_loads(buf, 0, &jerr);
	SDL_LockMutex(qwla_mutex);
	if (root && edits == mm_edits) {
		int sid = QWLA_JInt(root, "session_id");
		qbool over = sid == mm.session_id && (mm.status == QWL_SS_FINISHED || mm.status == QWL_SS_ABORTED);   // that one's done (the heartbeat may lag)
		QWLA_CopyStr(root, "status", st, sizeof(st));
		mm.queue_size = QWLA_JInt(root, "queue_size");
		mm.n_modes = 0;
		json_array_foreach(json_object_get(root, "modes"), i, v) {
			if (json_is_string(v) && mm.n_modes < QWL_MM_MODES) strlcpy(mm.modes[mm.n_modes++], json_string_value(v), sizeof(mm.modes[0]));
		}
		if (!strcmp(st, "matched") && sid > 0 && !over) {
			if (mm.phase != QWL_MM_MATCH || mm.session_id != sid) {   // found: fetch it now
				mm.phase = QWL_MM_MATCH;
				mm.session_id = sid;
				mm.status = QWL_SS_NONE;
				mm.server[0] = mm.token[0] = '\0';   // the last one's: never joined by mistake
				mm.n_series = mm.n_players = mm.n_pool = 0;
				mm_session_at = -1000;
			}
		}
		else if (!strcmp(st, "waiting")) {
			mm.phase = QWL_MM_QUEUED;
			mm.searching_since = MM_Local(root, "joined_at");
		}
		else mm.phase = QWL_MM_OFF;
		mm.gen++;
	}
	mm_beat_at = Sys_DoubleTime();
	mm_beat_busy = false;
	SDL_UnlockMutex(qwla_mutex);
	if (root) json_decref(root);
	return 0;
}

static int MM_Session_Job(void *p)
{
	static char buf[QWLA_RESP_MAX * 2];
	qwla_buf_t out = { buf, 0, sizeof(buf) };
	char err[160], path[64];
	json_error_t jerr;
	json_t *root = NULL;
	int id, edits;
	long status;
	SDL_LockMutex(qwla_mutex);
	id = mm.session_id;
	edits = mm_edits;
	SDL_UnlockMutex(qwla_mutex);
	(void)p;
	snprintf(path, sizeof(path), "/api/session/%d", id);
	status = QWLA_Request("GET", path, NULL, true, &out, NULL, err, sizeof(err));
	if (status == 200) root = json_loads(buf, 0, &jerr);
	SDL_LockMutex(qwla_mutex);
	if (root && edits == mm_edits && id == mm.session_id) MM_ParseSession(root);
	else if (status == 404 && id == mm.session_id) mm.phase = QWL_MM_OFF;   // not ours (any more)
	mm_session_at = Sys_DoubleTime();
	mm_session_busy = false;
	SDL_UnlockMutex(qwla_mutex);
	if (root) json_decref(root);
	return 0;
}

// The writes (join, leave, ready, decline, vote): queued and sent one at a
// time, in the order made — a leave right after a join must reach the server
// after it — by one job at a time (mm_act_running), so the one response
// buffer is only ever its. A full queue drops the newest (the click is lost,
// the snapshot set right by the next fetch).
#define MM_ACTS 8
typedef struct { char path[64]; char *body; } mm_act_t;
static mm_act_t mm_acts[MM_ACTS];   // qwla_mutex
static int      mm_act_head, mm_act_n;
static qbool    mm_act_running;

static int MM_Act_Job(void *p)
{
	static char buf[QWLA_RESP_MAX * 2];
	(void)p;
	for (;;) {
		qwla_buf_t out = { buf, 0, sizeof(buf) };
		mm_act_t a;
		char err[160];
		json_error_t jerr;
		json_t *root = NULL;
		long status;
		SDL_LockMutex(qwla_mutex);
		if (!mm_act_n) { mm_act_running = false; SDL_UnlockMutex(qwla_mutex); return 0; }
		a = mm_acts[mm_act_head];
		mm_act_head = (mm_act_head + 1) % MM_ACTS;
		mm_act_n--;
		SDL_UnlockMutex(qwla_mutex);
		status = QWLA_Request("POST", a.path, a.body ? a.body : "{}", true, &out, NULL, err, sizeof(err));
		if (status == 200) root = json_loads(buf, 0, &jerr);
		SDL_LockMutex(qwla_mutex);
		mm_edits++;   // what was being fetched is from before this
		if (status != 200) {
			if (status > 0) QWLA_Error(status, buf, mm.error, sizeof(mm.error)); else strlcpy(mm.error, err, sizeof(mm.error));
		}
		else if (root && json_object_get(root, "players")) MM_ParseSession(root);   // /ready, /vote, /decline: the match as it now is
		mm_beat_at = mm_session_at = -1000;   // and everything again, now
		mm.gen++;
		SDL_UnlockMutex(qwla_mutex);
		if (root) json_decref(root);
		free(a.body);
	}
}

static void MM_Act(const char *path, char *body)
{
	SDL_LockMutex(qwla_mutex);
	mm.error[0] = '\0';
	if (mm_act_n == MM_ACTS) {
		SDL_UnlockMutex(qwla_mutex);
		free(body);
		return;
	}
	strlcpy(mm_acts[(mm_act_head + mm_act_n) % MM_ACTS].path, path, sizeof(mm_acts[0].path));
	mm_acts[(mm_act_head + mm_act_n) % MM_ACTS].body = body;
	mm_act_n++;
	if (!mm_act_running) {
		if (QWLA_Submit(MM_Act_Job, NULL)) mm_act_running = true;
		else {   // no worker free: this one's dropped (the snapshot's own guesses are set right by the next fetch)
			mm_act_n--;
			free(body);
		}
	}
	SDL_UnlockMutex(qwla_mutex);
}

void QWL_API_Matchmaking(qwl_mm_t *out)
{
	double now = Sys_DoubleTime();
	qbool live;
	SDL_LockMutex(qwla_mutex);
	live = qwla_session[0] && qwla_me.state == QWL_ME_READY;
	if (live && !mm_beat_busy && now - mm_beat_at > (mm.phase == QWL_MM_OFF ? MM_BEAT_IDLE : MM_BEAT_SEARCHING)) {
		if (QWLA_Submit(MM_Beat_Job, (void *)(intptr_t)mm_edits)) mm_beat_busy = true;
	}
	if (live && mm.phase == QWL_MM_MATCH && !mm_session_busy
	    && now - mm_session_at > (mm.status == QWL_SS_ACTIVE ? MM_SESSION_ACTIVE : MM_SESSION_FORMING)) {
		if (QWLA_Submit(MM_Session_Job, NULL)) mm_session_busy = true;
	}
	if (!live && mm.phase != QWL_MM_OFF) { memset(&mm, 0, sizeof(mm)); mm.gen = 1; mm_my_id = 0; }   // signed out
	if (out) *out = mm;
	SDL_UnlockMutex(qwla_mutex);
}

void QWL_API_QueueJoin(const char *const *modes, int n)
{
	json_t *o = json_object(), *a = json_array();
	char *body;
	int i;
	for (i = 0; i < n; i++) json_array_append_new(a, json_string(modes[i]));
	json_object_set_new(o, "modes", a);
	body = json_dumps(o, JSON_COMPACT);
	json_decref(o);
	SDL_LockMutex(qwla_mutex);   // searching at once (the server agrees, or the next heartbeat says not)
	if (mm.phase == QWL_MM_OFF) { mm.phase = QWL_MM_QUEUED; mm.searching_since = Sys_DoubleTime(); }
	for (mm.n_modes = 0; mm.n_modes < n && mm.n_modes < QWL_MM_MODES; mm.n_modes++) strlcpy(mm.modes[mm.n_modes], modes[mm.n_modes], sizeof(mm.modes[0]));
	mm_edits++;
	mm.gen++;
	SDL_UnlockMutex(qwla_mutex);
	MM_Act("/api/queue/join", body);
}

void QWL_API_QueueLeave(void)
{
	SDL_LockMutex(qwla_mutex);
	if (mm.phase == QWL_MM_QUEUED) { mm.phase = QWL_MM_OFF; mm.n_modes = 0; }
	mm_edits++;
	mm.gen++;
	SDL_UnlockMutex(qwla_mutex);
	MM_Act("/api/queue/leave", NULL);
}

static void MM_SessionAct(const char *what, char *body)
{
	char path[64];
	int id;
	SDL_LockMutex(qwla_mutex);
	id = mm.session_id;
	SDL_UnlockMutex(qwla_mutex);
	if (id <= 0) { free(body); return; }
	snprintf(path, sizeof(path), "/api/session/%d/%s", id, what);
	MM_Act(path, body);
}

void QWL_API_MatchReady(void)
{
	int i;
	SDL_LockMutex(qwla_mutex);   // ready at once
	for (i = 0; i < mm.n_players; i++) if (mm.players[i].me) mm.players[i].ready = true;
	mm_edits++;
	mm.gen++;
	SDL_UnlockMutex(qwla_mutex);
	MM_SessionAct("ready", NULL);
}

void QWL_API_MatchDecline(void)
{
	MM_SessionAct("decline", NULL);
}

void QWL_API_MatchVote(const char *map, qbool pick)
{
	json_t *o = json_pack("{ss ss}", "map", map, "kind", pick ? "pick" : "ban");
	char *body = o ? json_dumps(o, JSON_COMPACT) : NULL;
	int k;
	if (o) json_decref(o);
	if (!body) return;
	SDL_LockMutex(qwla_mutex);   // cast (or taken back) at once
	for (k = 0; k < mm.n_pool; k++) {
		qwl_mm_map_t *m = &mm.pool[k];
		if (strcmp(m->map, map)) continue;
		if (m->mine == (pick ? 1 : -1)) { m->mine = 0; if (pick) m->picks--; else m->bans--; }
		else if (!m->mine) { m->mine = pick ? 1 : -1; if (pick) m->picks++; else m->bans++; }
	}
	mm_edits++;
	mm.gen++;
	SDL_UnlockMutex(qwla_mutex);
	MM_SessionAct("vote", body);
}

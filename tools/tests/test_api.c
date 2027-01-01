/*
The API client's real cache, workers and parsers against the real answers
in fixtures/api/ (fake_api.c stands in for the network): each read comes
back READY with what its fixture holds (counts and first values compared to
the JSON itself, so a recapture doesn't break them), plus the rules the
parsers enforce (a broadcast host that isn't one dropped, a side out of range
read as none, a cut answer refused).

  test_api            every read, one at a time (jobs run where submitted)
  test_api threads    the cache with four workers fetching while the main
                      thread reads and edits (build it with -fsanitize=thread)
*/

#include "quakedef.h"
#include "qwl_api.h"
#include "qwl_api_internal.h"
#include "qwl_test.h"
#include "fake_api.h"
#include "../../src/qwleague/engine/api/qwl_api_pings.c"   // (its parser is static: reached from here; run.sh's APISRC leaves it out)

#include <SDL_timer.h>
#include <limits.h>

static json_t *Fixture(const char *name)
{
	char path[512];
	snprintf(path, sizeof(path), "%s/%s.json", getenv("QWL_FIXTURES") ? getenv("QWL_FIXTURES") : "fixtures/api", name);
	return json_load_file(path, 0, NULL);
}

// The length of fixture[key] (an array), at most cap.
static int Len(const char *name, const char *key, int cap)
{
	json_t *r = Fixture(name);
	int n = r ? (int)json_array_size(json_object_get(r, key)) : -1;
	json_decref(r);
	return n < cap ? n : cap;
}

static const char *First(const char *name, const char *key, const char *field)
{
	static char out[128];
	json_t *r = Fixture(name);
	strlcpy(out, r ? json_string_value(json_object_get(json_array_get(json_object_get(r, key), 0), field)) ? json_string_value(json_object_get(json_array_get(json_object_get(r, key), 0), field)) : "" : "", sizeof(out));
	json_decref(r);
	return out;
}

#define READY(s) CHECK((s).state == QWL_LADDER_READY)

// Whether `bytes` are the raw QW text the API sent as `wire` (a team tag: each
// byte a code point 0-255, so UTF-8), read off the wire here on its own.
static qbool QwBytesAre(const char *bytes, const char *wire)
{
	const unsigned char *b = (const unsigned char *)bytes, *w = (const unsigned char *)(wire ? wire : "");
	while (*w) {
		unsigned int cp = *w < 0x80 ? *w++ : ((w[0] & 0x1fu) << 6) | (w[1] & 0x3fu);
		if (cp >= 0x80) w += 2;
		if (*b++ != cp) return false;
	}
	return *b == '\0';
}

// A read as a page makes it over two frames: asked for (its job queued),
// the job run, then read again with what came back.
#define GET(call) do { call; Fake_Drain(); call; } while (0)

static void Lists(void)
{
	static qwl_ladder_t ladder;
	static qwl_feed_t feed;
	static qwl_seasons_t seasons;
	static qwl_clans_t clans;
	static qwl_clips_t clips;
	static qwl_tourns_t tourns;
	static qwl_upcoming_t up;
	static qwl_changes_t changes;
	static qwl_regions_t regions;
	static qwl_find_t find;

	GET(QWL_API_Ladder("1on1", "eu", 0, &ladder));
	READY(ladder);
	CHECK(ladder.count == Len("leaderboard", "items", QWL_LADDER_MAX) && ladder.count > 0);
	CHECK_STR(ladder.rows[0].name, First("leaderboard", "items", "username"));

	GET(QWL_API_Feed("", "", -1, 0, &feed));
	READY(feed);
	CHECK(feed.count == Len("matches", "items", QWL_FEED_MAX) && feed.count > 0);

	GET(QWL_API_Seasons(&seasons));
	READY(seasons);
	CHECK(seasons.count == Len("seasons", "items", QWL_SEASONS_MAX) && seasons.count > 0);
	CHECK_STR(seasons.items[0].name, First("seasons", "items", "name"));   // ("Season 1", its number 5)

	GET(QWL_API_Clans("4on4", &clans));
	READY(clans);
	CHECK(clans.count == Len("clans", "items", QWL_CLANS_MAX) && clans.count > 0);
	{   // its tags their raw QW bytes (the fixture's have the coloured charset in them)
		json_t *r = Fixture("clans");
		int i, high = 0;
		for (i = 0; i < clans.count; i++) {
			const char *wire = json_string_value(json_object_get(json_array_get(json_object_get(r, "items"), i), "team"));
			CHECK(QwBytesAre(clans.clans[i].team, wire));
			high += wire && strpbrk(wire, "\xc2\xc3") != NULL;
		}
		CHECK(high > 0);   // (one at least: else this proves nothing)
		json_decref(r);
	}

	GET(QWL_API_Clips(NULL, "new", "", &clips));   // (NULL: the site's, not a player's)
	READY(clips);
	CHECK(clips.count == Len("clips", "items", QWL_CLIPS_MAX));

	GET(QWL_API_Tournaments(&tourns));
	READY(tourns);
	CHECK(tourns.count == Len("tournaments", "items", QWL_TOURN_MAX));

	GET(QWL_API_Upcoming(&up));
	READY(up);
	CHECK(up.count == Len("upcoming", "items", QWL_UP_MAX));
	CHECK(up.items[0].kind == QWL_UP_OFFICIAL && up.items[0].id == 127);   // (an official's fixture, its clans by id: the overlap's yours)
	CHECK(up.items[0].side[0].clan_id == 19 && up.items[0].side[0].user_id == 0);

	GET(QWL_API_Changes(&changes));
	READY(changes);
	CHECK(changes.count == Len("changelog_all", "entries", QWL_CHANGES_MAX));

	GET(QWL_API_Regions(&regions));
	READY(regions);
	CHECK(regions.count == Len("regions", "regions", QWL_REGIONS));

	GET(QWL_API_FindPlayers("be", &find));
	READY(find);
	CHECK(find.count == Len("find", "items", QWL_FIND_MAX));
}

// Relic it against its row e of the fixture: its name, rarity and light as
// sent, and its trophy (a model's, else a flat one's, else none) with its id,
// key and every file's size and hash.
static void Trophy(json_t *e, const qwl_relic_t *it)
{
	static const char *const rarity_names[] = { "", "rare", "epic", "legendary" };   // qwl_relic_rarity_t's order
	const char *name = json_string_value(json_object_get(e, "name")), *rarity = json_string_value(json_object_get(e, "rarity"));
	const char *light = json_string_value(json_object_get(e, "light"));
	json_t *model = json_object_get(e, "model"), *pic = json_object_get(e, "picture"), *o = model ? model : pic;
	int i;
	CHECK_STR(it->name, name ? name : "");
	CHECK(!strcmp(rarity_names[it->rarity], rarity ? rarity : ""));
	CHECK(it->light == (light ? (int)strtol(light + 1, NULL, 16) : -1));
	CHECK(it->trophy.kind == (model ? QWL_TROPHY_MODEL : pic ? QWL_TROPHY_PICTURE : QWL_TROPHY_NONE));
	if (!o) return;
	CHECK(it->trophy.id == QWLA_JInt(o, "id"));
	CHECK_STR(it->trophy.key, json_string_value(json_object_get(o, "key")));
	CHECK(it->trophy.count == (model ? QWL_TROPHY_FILES : 1));
	for (i = 0; i < it->trophy.count; i++) {
		json_t *f = json_object_get(json_object_get(o, "files"), it->trophy.files[i].name);
		CHECK(f && it->trophy.files[i].bytes == QWLA_JInt(f, "bytes"));
		CHECK_STR(it->trophy.files[i].sha256, json_string_value(json_object_get(f, "sha256")));
	}
}

// The fixture's relics against the JSON itself, each with its trophy.
static void Trophies(const qwl_relics_t *r)
{
	json_t *f = Fixture("relics"), *e;
	size_t i;
	json_array_foreach(json_object_get(f, "items"), i, e) {
		if ((int)i < r->count) Trophy(e, &r->items[i]);
	}
	json_decref(f);
}

static void Player(void)
{
	static qwl_profile_t prof;
	static qwl_career_t career;
	static qwl_achs_t achs;
	static qwl_relics_t relics;
	static qwl_pmatches_t pm;
	const char *who = First("leaderboard", "items", "username");

	GET(QWL_API_Profile(who, &prof));
	READY(prof);
	CHECK_STR(prof.username, who);
	GET(QWL_API_Career(who, "1on1", 0, QWL_GT_SOLO, &career));
	READY(career);
	GET(QWL_API_Achievements(who, &achs));
	READY(achs);
	CHECK(achs.count == Len("achievements", "items", QWL_ACH_MAX));
	GET(QWL_API_Relics(who, &relics));
	READY(relics);
	CHECK(relics.count == Len("relics", "items", QWL_RELICS_MAX));
	Trophies(&relics);
	GET(QWL_API_ProfileSeasonMatches(who, 5, &pm));
	READY(pm);
	CHECK(pm.count == Len("user_matches", "items", QWL_SEASON_MATCHES));
}

// Every request answered with s.
static void Answer(const char *s)
{
	Fake_Answer(s, strlen(s));
}

#define SHA64 "9b130392ca16dc8f212d673f6d25c8dcf7bce684743411a44733943b8b8a6d18"
// A relic whose flat trophy has this id, key, size and hash.
#define RELIC(id, key, bytes, sha) "{\"items\":[{\"relic_id\":\"gold-medal\",\"light\":\"#12345g\",\"rarity\":\"mythic\"," \
	"\"picture\":{\"id\":" id ",\"key\":\"" key "\",\"files\":{\"still.png\":{\"bytes\":" bytes ",\"sha256\":\"" sha "\"}}}}]}"

// A trophy is fetched by its id, key, sizes and hashes, and kept in a folder
// its key names: any of them not what it should be and there's no trophy, the
// relic hanging as its medal; nor a light or a rarity that isn't one.
static void TrophyHostile(void)
{
	static const struct { const char *answer; qbool taken; } cases[] = {
		{ RELIC("7", "0123456789abcdef", "100", SHA64), true },
		{ RELIC("0", "0123456789abcdef", "100", SHA64), false },
		{ RELIC("\"7\"", "0123456789abcdef", "100", SHA64), false },
		{ RELIC("7", "../../../qwl.cfg", "100", SHA64), false },
		{ RELIC("7", "0123456789ABCDEF", "100", SHA64), false },
		{ RELIC("7", "0123456789abcde", "100", SHA64), false },
		{ RELIC("7", "0123456789abcdef", "0", SHA64), false },
		{ RELIC("7", "0123456789abcdef", "3145729", SHA64), false },
		{ RELIC("7", "0123456789abcdef", "-1", SHA64), false },
		{ RELIC("7", "0123456789abcdef", "100", "9b13"), false },
		{ "{\"items\":[{\"relic_id\":\"gold-medal\",\"model\":{\"id\":7,\"key\":\"0123456789abcdef\",\"files\":"
		  "{\"trophy.md3\":{\"bytes\":100,\"sha256\":\"" SHA64 "\"}}}}]}", false },   // (its maps missing)
	};
	static const char whole_model[] = "{\"items\":[{\"relic_id\":\"gold-medal\",\"model\":{\"id\":7,\"key\":\"0123456789abcdef\","
		"\"files\":{\"trophy.md3\":{\"bytes\":100,\"sha256\":\"" SHA64 "\"},\"trophy.jpg\":{\"bytes\":100,\"sha256\":\"" SHA64 "\"},"
		"\"trophy_norm.png\":{\"bytes\":25165824,\"sha256\":\"" SHA64 "\"},\"trophy_spec.jpg\":{\"bytes\":100,\"sha256\":\"" SHA64 "\"}}}}]}";
	static qwl_relics_t relics;
	char who[32];
	int i;
	for (i = 0; i < (int)(sizeof(cases) / sizeof(cases[0])); i++) {
		snprintf(who, sizeof(who), "trophy%d", i);
		Answer(cases[i].answer);
		GET(QWL_API_Relics(who, &relics));
		READY(relics);
		CHECK(relics.count == 1 && relics.items[0].light == -1 && relics.items[0].rarity == QWL_RELIC_UNSET);
		CHECK((relics.items[0].trophy.kind == QWL_TROPHY_PICTURE) == cases[i].taken);
		CHECK((relics.items[0].trophy.kind == QWL_TROPHY_NONE) != cases[i].taken);
	}
	Answer(whole_model);   // a model's four files, its normal map at its cap: taken whole
	GET(QWL_API_Relics("trophy-model", &relics));
	READY(relics);
	CHECK(relics.items[0].trophy.kind == QWL_TROPHY_MODEL && relics.items[0].trophy.count == QWL_TROPHY_FILES);
	CHECK_STR(relics.items[0].trophy.files[2].name, "trophy_norm.png");
	CHECK(relics.items[0].trophy.files[2].bytes == 25165824);
}

// A career's counts as the stats tab divides by them: one below zero held at
// 0 (INT_MIN / -1 traps), a damage per death that isn't a number an int can
// hold none said; sane ones as sent.
static void CareerHostile(void)
{
	static qwl_career_t career;
	Answer("{\"deaths\":-1,\"dmg_taken\":-2147483648,\"avg_taken_to_die\":1e30}");
	GET(QWL_API_Career("hostile", "1on1", 0, QWL_GT_SOLO, &career));
	READY(career);
	CHECK(career.deaths == 0 && career.dmg_taken == 0 && career.avg_taken_to_die < 0);
	Answer("{\"deaths\":7,\"dmg_taken\":700,\"avg_taken_to_die\":123.5}");
	GET(QWL_API_Career("sane", "1on1", 0, QWL_GT_SOLO, &career));
	READY(career);
	CHECK(career.deaths == 7 && career.dmg_taken == 700 && career.avg_taken_to_die > 123 && career.avg_taken_to_die < 124);
	Fake_Answer(NULL, 0);
}

// A tournament fixture's round held to 0..64 (the event page walks its group
// rounds up to the highest, every frame).
static void TFixRounds(void)
{
	static qwl_tfixes_t fx;
	Answer("{\"items\":[{\"id\":1,\"stage\":\"group\",\"round\":2147483647},{\"id\":2,\"stage\":\"group\",\"round\":-5},"
	       "{\"id\":3,\"stage\":\"group\",\"round\":3}]}");
	GET(QWL_API_TFixtures("rounds", &fx));
	READY(fx);
	CHECK(fx.count == 3 && fx.items[0].round == 64 && fx.items[1].round == 0 && fx.items[2].round == 3);
	Fake_Answer(NULL, 0);
}

// A tournament's slug as long as the tournament list holds (63 characters):
// whole wherever another answer names it (a cut one 404s).
static void LongSlug(void)
{
	static qwl_cupcoming_t up;
	static const char slug[] = "the-quakeworld-winter-championship-twenty-twenty-seven-division";
	char body[256];
	CHECK(sizeof(slug) == sizeof(((qwl_tourn_t *)0)->slug) && sizeof(up.items[0].tslug) == sizeof(slug));
	CHECK(snprintf(body, sizeof(body), "{\"items\":[{\"type\":\"official\",\"fixture_id\":5,\"tournament\":{\"slug\":\"%s\"}}]}", slug)
	      < (int)sizeof(body));
	Answer(body);
	GET(QWL_API_ClanUpcoming(9901, &up));
	READY(up);
	CHECK(up.count == 1);
	CHECK_STR(up.items[0].tslug, slug);
	Fake_Answer(NULL, 0);
}

// A player still in placement, as each read says it: a ladder row unranked
// (its points unsent: none), a mode played but unplaced (no points: not
// placed), a report's player whose series was their last placement game.
static void Placement(void)
{
	static const char ladder[] = "{\"total\":2,\"items\":[{\"username\":\"a\",\"ranked\":true,\"elo\":1500},"
	                             "{\"username\":\"b\",\"ranked\":false,\"elo\":null}]}";
	static const char stats[] = "{\"modes\":{\"1on1\":{\"elo\":null,\"played\":true,\"wins\":2,\"losses\":0},"
	                            "\"aim\":{\"elo\":1600,\"played\":true,\"wins\":6,\"losses\":1},\"2on2\":{\"elo\":1500,\"played\":false}}}";
	static const char report[] = "{\"id\":9101,\"mode\":\"1on1\",\"players\":["
	                             "{\"name\":\"a\",\"ranked\":false,\"placement_complete\":true,\"elo_before\":1500,\"elo_after\":1620},"
	                             "{\"name\":\"b\",\"ranked\":true,\"elo_before\":1400,\"elo_after\":1380}]}";
	static qwl_ladder_t lad;
	static qwl_pseason_t ps;
	static qwl_matchrep_t rep;

	Fake_Answer(ladder, sizeof(ladder) - 1);
	GET(QWL_API_Ladder("aim", "eu", 9101, &lad));
	Fake_Answer(stats, sizeof(stats) - 1);
	GET(QWL_API_ProfileSeason("placement", 9101, &ps));
	Fake_Answer(report, sizeof(report) - 1);
	GET(QWL_API_MatchReport(9101, &rep));
	Fake_Answer(NULL, 0);

	READY(lad);
	CHECK(lad.count == 2 && lad.rows[0].ranked && lad.rows[0].elo == 1500 && !lad.rows[1].ranked && lad.rows[1].elo == 0);
	READY(ps);
	CHECK(ps.modes[0].played && !ps.modes[0].placed && ps.modes[0].wins == 2);   // 1on1: in placement
	CHECK(ps.modes[1].played && ps.modes[1].placed && ps.modes[1].elo == 1600);   // aim: placed
	CHECK(!ps.modes[2].played && !ps.modes[2].placed);                            // 2on2: not played (its default elo no rank)
	READY(rep);
	CHECK(rep.player_count == 2 && !rep.players[0].ranked && rep.players[0].placement_done);
	CHECK(rep.players[1].ranked && !rep.players[1].placement_done);
}

// A pick that can't be played (json, served for session id) parsed as none:
// final, no Play of the Game.
static void Highlights_Refused(int id, const char *json)
{
	static qwl_highlights_t hl;
	Fake_Answer(json, strlen(json));
	GET(QWL_API_SessionHighlights(id, &hl));
	Fake_Answer(NULL, 0);
	READY(hl);
	CHECK(hl.final && !hl.potg);
}

// A session's Play of the Game against its fixture: the pick parsed whole
// (its map, its demo, its window, its player), final as the fixture says.
static void Highlights(void)
{
	static qwl_highlights_t hl;
	json_t *r = Fixture("highlights"), *p = json_object_get(r, "potg"), *h = json_object_get(p, "highlight");
	GET(QWL_API_SessionHighlights(3111, &hl));
	READY(hl);
	CHECK(hl.final == json_is_true(json_object_get(r, "final")));
	CHECK(hl.potg == json_is_object(p));
	CHECK(hl.report_id == 5562);   // (its last map's match)
	if (hl.potg) {
		CHECK(hl.user_id == QWLA_JInt(p, "user_id"));
		CHECK(hl.match_id == (int)json_integer_value(json_object_get(p, "match_id")));
		CHECK(!strcmp(hl.demo_url, json_string_value(json_object_get(p, "demo_url"))));
		CHECK(!strcmp(hl.player, json_string_value(json_object_get(h, "player"))));
		CHECK(fabs(hl.start - json_number_value(json_object_get(h, "start_seconds"))) < 0.01);
		CHECK(hl.end > hl.start && hl.end - hl.start <= QWL_HL_SPAN);
	}
	json_decref(r);
	Highlights_Refused(9001, "{\"final\":true,\"potg\":{\"match_id\":7,\"demo_url\":\"/api/matches/7/demo\",\"demo_offset_seconds\":10,"
	                         "\"highlight\":{\"player\":\"x\",\"start_seconds\":50,\"end_seconds\":40}}}");   // a window ending before it starts
	Highlights_Refused(9002, "{\"final\":true,\"potg\":{\"match_id\":7,\"demo_url\":null,\"demo_offset_seconds\":10,"
	                         "\"highlight\":{\"player\":\"x\",\"start_seconds\":40,\"end_seconds\":45}}}");   // a demo only the hub has
}

// A Quick Play game's report against its fixture (dev's, as it came): one
// map, its series null — the map read from the report itself, both players'
// numbers from its KTX report, the score theirs.
static void MatchQuick(void)
{
	static qwl_matchrep_t m;
	json_t *r = Fixture("match_quick");
	char *s = json_dumps(r, JSON_COMPACT);
	if (!s) { CHECK(false); json_decref(r); return; }
	Fake_Answer(s, strlen(s));
	GET(QWL_API_MatchReport((int)json_integer_value(json_object_get(r, "id")), &m));
	Fake_Answer(NULL, 0);
	free(s);
	READY(m);
	CHECK(m.quick_play && m.bestof == 1 && m.map_count == 1 && m.player_count == 2);
	CHECK(!strcmp(m.maps[0].map, json_string_value(json_object_get(r, "map"))));
	CHECK(m.maps[0].t1 == 73 && m.maps[0].t2 == 9 && m.winner_team == 1);
	CHECK(m.players[0].given > 0 && m.maps[0].players[1].frags == 9);
	json_decref(r);
}

// A game's type, as the site's gameType() tells it: its own `type` first, a
// fixture over everything, then a practice, Quick Play (true or 1), the team
// ladder's modes; the rest the solo ladder's.
static void GameTypes(void)
{
	static qwl_feed_t f;
	static const char json[] = "{\"total\":7,\"items\":["
		"{\"id\":1,\"mode\":\"1on1\",\"type\":\"qp\"},{\"id\":2,\"mode\":\"1on1\",\"quick_play\":1},"
		"{\"id\":3,\"mode\":\"2on2\",\"quick_play\":true},{\"id\":4,\"mode\":\"4on4at\"},"
		"{\"id\":5,\"mode\":\"4on4at\",\"tournament_fixture_id\":9,\"quick_play\":0},{\"id\":6,\"mode\":\"4on4\",\"prac_id\":3},"
		"{\"id\":7,\"mode\":\"aim\",\"quick_play\":false}]}";
	Fake_Answer(json, strlen(json));
	GET(QWL_API_Feed("", "", QWL_GT_QP, 0, &f));
	Fake_Answer(NULL, 0);
	READY(f);
	CHECK(f.count == 7);
	CHECK(f.items[0].type == QWL_GT_QP && f.items[1].type == QWL_GT_QP && f.items[2].type == QWL_GT_QP);
	CHECK(f.items[3].type == QWL_GT_TEAM && f.items[4].type == QWL_GT_TOURNEY && f.items[5].type == QWL_GT_PRAC);
	CHECK(f.items[6].type == QWL_GT_SOLO);
}

// A tournament game's stage, as the web's stageLabel names it (MatchCard /
// ActiveGameCard): a single bracket's rounds counted back from its last, a
// double bracket's by name (bracketLabels.ts), the division before it, the
// final told (a live game's: Events, its fixture's).
static void TourneyStages(void)
{
	static qwl_feed_t f;
	static const char feed[] = "{\"total\":9,\"items\":["
		"{\"id\":1,\"tournament\":{\"name\":\"Cup\",\"stage\":\"playoff\",\"round\":3,\"playoff_rounds\":3}},"
		"{\"id\":2,\"tournament\":{\"name\":\"Cup\",\"stage\":\"playoff\",\"round\":2,\"playoff_rounds\":3,\"division\":\"Division 1\"}},"
		"{\"id\":3,\"tournament\":{\"name\":\"Cup\",\"stage\":\"group\",\"round\":4,\"division\":\"Division 2\"}},"
		"{\"id\":4,\"tournament\":{\"name\":\"Cup\",\"stage\":\"playoff\",\"round\":3,\"playoff_rounds\":3,\"bracket_note\":\"third_place\"}},"
		"{\"id\":5,\"tournament\":{\"stage\":\"playoff\",\"round\":4,\"playoff_rounds\":3,\"bracket_type\":\"double\",\"bracket_note\":\"grand_final\"}},"
		"{\"id\":6,\"tournament\":{\"stage\":\"playoff\",\"round\":4,\"playoff_rounds\":3,\"bracket_type\":\"double\",\"bracket_note\":\"lower\"}},"
		"{\"id\":7,\"tournament\":{\"stage\":\"playoff\",\"round\":2,\"playoff_rounds\":3,\"bracket_type\":\"double\",\"bracket_note\":\"lower\"}},"
		"{\"id\":8,\"tournament\":{\"stage\":\"playoff\",\"round\":3,\"playoff_rounds\":3,\"bracket_type\":\"double\"}},"
		"{\"id\":9,\"tournament\":{\"stage\":\"group\",\"division\":\"Division 1\",\"bracket_note\":\"grand_final_reset\"}}]}";
	Fake_Answer(feed, strlen(feed));
	GET(QWL_API_Feed("", "", QWL_GT_TOURNEY, 0, &f));
	READY(f);
	CHECK(f.count == 9);
	CHECK_STR(f.items[0].stage, "FINAL");
	CHECK(f.items[0].final);
	CHECK_STR(f.items[1].stage, "Division 1 - SEMIFINAL");
	CHECK(!f.items[1].final);
	CHECK_STR(f.items[2].stage, "Division 2 - GROUP - ROUND 4");
	CHECK_STR(f.items[3].stage, "THIRD PLACE");
	CHECK(!f.items[3].final);                                        // (the last round, but not the title)
	CHECK_STR(f.items[4].stage, "GRAND FINAL");
	CHECK(f.items[4].final);
	CHECK_STR(f.items[5].stage, "LOWER FINAL");                     // (2(k - 1) lower rounds: 4 for 3 upper)
	CHECK_STR(f.items[6].stage, "LOWER ROUND 2");
	CHECK_STR(f.items[7].stage, "UPPER FINAL");
	CHECK(!f.items[7].final);                                        // (a double bracket's: the grand final decides it)
	CHECK_STR(f.items[8].stage, "Division 1 - GRAND FINAL RESET");
	CHECK(f.items[8].final);
	Fake_Answer(NULL, 0);
}

// Who's searching: each pool's own — the ladder's 4on4 (5 on its continent),
// Quick Play's 1on1 (2, on the two servers it'd take) — the same mode id in
// either kept apart.
static void QueueStats(const qwl_qstats_t *q)
{
	int i, ladder4 = -1, quick1 = -1, ladder1 = -1;
	for (i = 0; i < q->count; i++) {
		if (!strcmp(q->modes[i].mode, "4on4") && !q->modes[i].quick_play) ladder4 = i;
		if (!strcmp(q->modes[i].mode, "1on1")) { if (q->modes[i].quick_play) quick1 = i; else ladder1 = i; }
	}
	CHECK(q->count == 10);   // (seven ladder modes, Quick Play's three)
	CHECK(ladder4 >= 0 && q->modes[ladder4].n_continents == 1 && q->modes[ladder4].continents[0].waiting == 5);
	CHECK(ladder1 >= 0 && q->modes[ladder1].n_continents == 0);
	CHECK(quick1 >= 0 && q->modes[quick1].n_continents == 1 && !strcmp(q->modes[quick1].continents[0].id, "eu")
	      && q->modes[quick1].continents[0].waiting == 2 && q->modes[quick1].n_regions == 2);
}

static void Events(void)
{
	static qwl_matchrep_t rep;
	static qwl_sachs_t sachs;
	static qwl_tdetail_t td;
	static qwl_tstand_t st;
	static qwl_tfixes_t fx;
	static qwl_tbracket_t br;
	static qwl_tteams_t tt;
	static qwl_clan_detail_t clan;
	static qwl_season_t season;
	static qwl_season_maps_t smaps;
	static qwl_qstats_t qs;
	static qwl_sysmsg_t sys;

	GET(QWL_API_MatchReport(5562, &rep));
	READY(rep);
	CHECK(rep.winner_team >= 0 && rep.winner_team <= 2);
	{   // a map's line: each weapon's kills, its total (the server's sum)
		json_t *r = Fixture("match");
		json_t *map0 = json_array_get(json_object_get(json_object_get(r, "series"), "maps"), 0);
		json_t *w = json_object_get(json_object_get(json_array_get(json_object_get(map0, "players"), 0), "raw"), "weapons");
		int k;
		CHECK(rep.map_count > 0 && rep.maps[0].player_count > 0);
		for (k = 0; k < QWL_WEAPONS; k++) {
			json_t *kills = json_object_get(json_object_get(w, qwl_weapon_ids[k]), "kills");
			CHECK(rep.maps[0].players[0].kills[k] == (int)json_integer_value(json_object_get(kills, "total")));
		}
		CHECK(!rep.prac);
		json_decref(r);
	}
	GET(QWL_API_SessionAchievements(823, &sachs));
	READY(sachs);
	CHECK(sachs.count == Len("session_achievements", "items", QWL_SACH_MAX));
	CHECK(sachs.pending);
	CHECK_STR(sachs.items[0].id, First("session_achievements", "items", "achievement_id"));
	MatchQuick();
	GameTypes();
	TourneyStages();
	Highlights();
	GET(QWL_API_Tournament("t", &td));
	READY(td);
	CHECK(td.div_count == Len("tournament", "divisions", QWL_TDIV_MAX));
	{   // a pool past the table: kept to it, and said (QWL_TableFull)
		int full = qwl_test_table_full;
		Answer("{\"map_pool\":[\"m1\",\"m2\",\"m3\",\"m4\",\"m5\",\"m6\",\"m7\",\"m8\",\"m9\"]}");
		GET(QWL_API_Tournament("pool9", &td));
		CHECK(td.map_count == QWL_TPOOL_MAX && qwl_test_table_full > full);
		Fake_Answer(NULL, 0);
	}
	GET(QWL_API_TStandings("t", td.div_count ? td.divs[0].id : 0, &st));
	READY(st);
	CHECK(st.count == Len("standings", "standings", QWL_TTEAM_MAX));
	GET(QWL_API_TFixtures("t", &fx));
	READY(fx);
	CHECK(fx.count == Len("fixtures", "items", QWL_TFIX_MAX));
	GET(QWL_API_TBracket("t", td.div_count ? td.divs[0].id : 0, &br));
	READY(br);
	GET(QWL_API_TTeams("t", &tt));
	READY(tt);
	CHECK(tt.count == Len("teams", "items", QWL_TTEAM_MAX));
	{   // each team's captain is the one its clan names
		json_t *r = Fixture("teams"), *t;
		size_t i;
		json_array_foreach(json_object_get(r, "items"), i, t) {
			int who = QWLA_JInt(json_object_get(t, "clan"), "captain_id"), c = tt.teams[i].captain;
			CHECK(c >= 0 && c < tt.teams[i].roster_n && QWLA_JInt(json_array_get(json_object_get(t, "roster"), c), "user_id") == who);
		}
		json_decref(r);
		Answer("{\"items\":[{\"clan\":null,\"player\":{\"username\":\"a\"},\"roster\":[{\"user_id\":0,\"username\":\"a\"}]}]}");
		GET(QWL_API_TTeams("solo", &tt));
		CHECK(tt.count == 1 && tt.teams[0].roster_n == 1 && tt.teams[0].captain == -1);   // (1on1: none)
		Fake_Answer(NULL, 0);
	}
	GET(QWL_API_ClanDetail("4on4", "c", &clan));
	READY(clan);
	GET(QWL_API_Season(&season));
	READY(season);
	{   // how many games a season's placement is: the fixture's (said beside the season, not in it)
		json_t *r = Fixture("season");
		CHECK(season.placement_games == (int)json_integer_value(json_object_get(r, "placement_games")) && season.placement_games > 0);
		json_decref(r);
	}
	GET(QWL_API_SeasonMaps(&smaps));
	READY(smaps);
	GET(QWL_API_QueueStats(&qs));
	READY(qs);
	QueueStats(&qs);
	GET(QWL_API_SystemMessage(&sys));
	READY(sys);
	CHECK(sys.text[0] == '\0');   // (none up: the fixture's message is null)
}

// The shop's prices (GET /api/shop/packs' catalog) over the mirror's: the
// mirror's till the list is in, and for an item it doesn't price (or prices
// with something that isn't a whole number in range).
static void ShopPrices(void)
{
	CHECK(QWL_API_Price("cover-7", 1) == 1 && QWL_API_OnSale("cover-7"));
	GET(QWL_API_Price("cover-7", 1));
	CHECK(QWL_API_Price("cover-7", 1) == 3500 && QWL_API_Price("frame-volt", 1) == 12000 && QWL_API_Price("avatar-12", 1) == 2000);
	CHECK(QWL_API_Price("cover-8", 1) == 1 && QWL_API_Price("cover-bad", 1) == 1 && QWL_API_Price("cover-neg", 1) == 1);
	CHECK(QWL_API_Price("cover-huge", 1) == 1 && QWL_API_Price("cover-an-id-far-too-long-for-any-item-there-is", 1) == 1);
	CHECK(QWL_API_Price(NULL, 7) == 7);
	CHECK(QWL_API_OnSale("cover-7") && QWL_API_OnSale("avatar-12"));
	CHECK(!QWL_API_OnSale("frame-volt") && !QWL_API_OnSale("cover-8") && !QWL_API_OnSale(NULL));   // retired; not on the list
}

// A purchase's answer is in the account's snapshot at once (owned, the
// balance after), before the refetch it asks for lands: BUY isn't offered
// again meanwhile. A failed one changes nothing.
static void ShopBought(void)
{
	static const char bought[] = "{\"ok\":true,\"cosmetic_id\":\"cover-8\",\"kind\":\"cover\",\"price\":3500,\"runes\":120}";
	Answer(bought);
	Fake_AnswerStatus(402);
	QWL_API_Buy("cover-8");
	Fake_Drain();
	CHECK(!QWL_API_Owns("cover-8") && QWL_API_Runes() == 350);
	QWL_API_ActionClear();
	Fake_Answer(NULL, 0);
	Fake_Drain();   // (the refetch it asked for: the fixture's again)
	Answer(bought);
	QWL_API_Buy("cover-8");
	Fake_Drain();
	CHECK(QWL_API_Action(NULL, 0) == QWL_ACT_OK);
	CHECK(QWL_API_Owns("cover-8") && QWL_API_Owns("cover-7") && QWL_API_Runes() == 120);
	QWL_API_ActionClear();
	Fake_Answer(NULL, 0);
	Fake_Drain();   // (the refetch asked for: the fixture's again)
}

// A match's payout (GET /api/shop/reward/<id>) against its fixture; what isn't
// one refused: nothing paid (null, out of range), a boost without its name or
// with a multiplier that isn't one dropped, a balance that isn't one unsaid.
static void Reward_Is(int id, const char *json, int runes, int balance, qbool event)
{
	static qwl_reward_t rw;
	Fake_Answer(json, strlen(json));
	GET(QWL_API_MatchReward(id, &rw));
	Fake_Answer(NULL, 0);
	READY(rw);
	CHECK(rw.runes == runes && rw.balance == balance && (rw.event[0] != '\0') == event && (rw.multiplier > 0) == event);
}

static void Reward(void)
{
	static qwl_reward_t rw, none;
	json_t *r = Fixture("reward"), *ev = json_object_get(r, "event");
	GET(QWL_API_MatchReward(5562, &rw));
	READY(rw);
	CHECK(rw.runes == (int)json_integer_value(json_object_get(r, "runes")));
	CHECK(rw.balance == (int)json_integer_value(json_object_get(r, "balance")));
	CHECK_STR(rw.event, json_string_value(json_object_get(ev, "name")));
	CHECK(fabs(rw.multiplier - json_number_value(json_object_get(ev, "multiplier"))) < 0.01);
	json_decref(r);
	GET(QWL_API_MatchReward(0, &none));
	CHECK(none.state == QWL_LADDER_EMPTY);
	Reward_Is(9101, "{\"runes\":null,\"won\":null,\"balance\":40,\"event\":null}", 0, 40, false);
	Reward_Is(9102, "{\"runes\":-5,\"balance\":-1,\"event\":{\"name\":\"X\",\"multiplier\":1e9}}", 0, -1, false);
	Reward_Is(9103, "{\"runes\":25,\"balance\":\"lots\",\"event\":{\"multiplier\":2}}", 25, -1, false);
	Reward_Is(9104, "{\"runes\":2000000,\"balance\":10,\"event\":{\"name\":\"Double\",\"multiplier\":2}}", 0, 10, true);
}

// The hand-written answers (fixtures a session would get) and the rules the
// parsers enforce on what they read.
// The JSON readers' own rules: an integer past int's range is none (never
// wrapped), so is a number past a float's; a string cut to fit its buffer is
// cut where a character starts.
static void JsonRules(void)
{
	json_t *o = json_loads("{\"big\": 4294967297, \"neg\": -2147483648, \"ok\": 7, \"huge\": 1e39, \"f\": 2.5,"
	                       " \"s\": \"ab\\u00e5\\u00e5\"}", 0, NULL);
	char out[5];
	CHECK(o != NULL);
	if (!o) return;
	CHECK(QWLA_JInt(o, "big") == 0);
	CHECK(QWLA_JSide(o, "big") == 0);
	CHECK(QWLA_JInt(o, "neg") == -2147483647 - 1);
	CHECK(QWLA_JInt(o, "ok") == 7);
	CHECK(QWLA_JNum(o, "huge", -1) == -1);
	CHECK(QWLA_JNum(o, "f", -1) == 2.5f);
	QWLA_CopyStr(o, "s", out, sizeof(out));   // "ab" + two 2-byte characters: the second doesn't fit, the first whole
	CHECK_STR(out, "ab\xc3\xa5");
	QWLA_CopyStr(o, "s", out, 4);             // ...nor does the first: never half of it
	CHECK_STR(out, "ab");
	json_decref(o);
}

static void Rules(void)
{
	static qwl_lives_t lives;
	static qwl_friends_t fr;
	static qwl_freqs_t frq;
	static qwl_notifs_t nt;
	static qwl_changes_seen_t seen;
	static qwl_feed_t feed;

	GET(QWL_API_ActiveGames(&lives));
	READY(lives);
	CHECK(lives.count == 2);
	CHECK_STR(lives.items[0].qtv, "3@qtv.qwleague.com:28000");
	CHECK_STR(lives.items[1].qtv, "");                              // "evil;quit": no broadcast, never a command
	CHECK(lives.items[0].map_winner[0] == 1 && lives.items[0].map_winner[1] == 0);   // 7: none
	CHECK(lives.items[0].map_match[0] == 4752 && lives.items[0].map_match[1] == 0);   // (null: its stats not in yet)
	CHECK(lives.items[1].fixed && lives.items[1].tournament);
	CHECK_STR(lives.items[1].clan[0].name, "One");
	CHECK_STR(lives.items[1].stage, "Division 1 - FINAL");          // (a fixture's place in its event, as the feed's)
	CHECK(lives.items[1].final);

	GET(QWL_API_Friends(&fr));
	READY(fr);
	CHECK(fr.count == 2 && fr.items[0].online && fr.items[0].in_game);
	GET(QWL_API_FriendRequests(&frq));
	READY(frq);
	CHECK(frq.count == 1);
	CHECK_STR(frq.items[0].username, "Echo");
	GET(QWL_API_Notifs(&nt));
	READY(nt);
	CHECK(nt.count == 2 && nt.items[0].match_id == 5562 && !nt.items[0].read);
	GET(QWL_API_ChangesSeen(&seen));
	READY(seen);
	CHECK(seen.version == 42 && seen.seen == 41);
	GET(QWL_API_Runes());
	CHECK(QWL_API_Runes() == 350);
	CHECK(QWL_API_Owns("cover-7") && !QWL_API_Owns("cover-8"));
	ShopPrices();
	ShopBought();
	Reward();

	// a cut answer: refused (FAILED), never half a snapshot
	{
		static const char cut[] = "{\"items\":[{\"id\":1,\"mode\":\"1o";
		Fake_Answer(cut, sizeof(cut) - 1);
	}
	GET(QWL_API_Feed("1on1", "", -1, 0, &feed));
	CHECK(feed.state == QWL_LADDER_FAILED);
	Fake_Answer(NULL, 0);
}

// The servers to ping (GET /api/pings/targets): what the API lists, and what
// can't be dropped before it reaches a socket — a host, a region or a port
// that isn't one, or wouldn't fit whole; a list too long for the table
// said, the rest left. And
// the continents a query and the prefs take.
static void PingTargets(void)
{
	static const char bad[] = "{\"targets\":[{\"region\":\"se\",\"host\":\"a;b\",\"port\":30000},"
		"{\"region\":\"se x\",\"host\":\"ok.example\",\"port\":1},{\"region\":\"nl\",\"host\":\"ok.example\",\"port\":0},"
		"{\"region\":\"nl\",\"host\":\"ok.example\",\"port\":65536},{\"region\":\"nl\",\"host\":\"\",\"port\":5},"
		"{\"region\":\"uk\",\"host\":\"london.qwleague.com\",\"port\":\"30000\"},{\"region\":\"pt\",\"host\":\"1.2.3.4\",\"port\":30000},"
		"{\"region\":\"pl\",\"host\":\"warsaw.qwleague.com:30000\",\"port\":30000},"
		"{\"region\":\"fi\",\"host\":\"a-host-name-far-too-long-for-the-table-that-cut-would-be-another-host.example\",\"port\":30000},"
		"{\"region\":\"a-region-too-long-to-fit\",\"host\":\"ok.example\",\"port\":30000}]}";
	static const char prox[] = "{\"targets\":[{\"region\":\"se\",\"host\":\"se.example\",\"port\":30000}],"
		"\"proxies\":[{\"proxy_id\":3,\"host\":\"lomma.example\",\"port\":30000,\"label\":\"Lomma\"},"
		"{\"proxy_id\":0,\"host\":\"x.example\",\"port\":1},{\"proxy_id\":\"4\",\"host\":\"y.example\",\"port\":1},"
		"{\"proxy_id\":5,\"host\":\"a;b\",\"port\":1}]}";
	static qwla_ping_target_t t[QWL_PINGS];
	json_t *r = Fixture("ping_targets"), *many;
	int n, i, full = qwl_test_table_full;
	n = Parse_Targets(r, t, QWL_PINGS);
	CHECK(n > 0 && n == Len("ping_targets", "targets", QWL_PINGS));
	CHECK_STR(t[0].region, First("ping_targets", "targets", "region"));
	CHECK_STR(t[0].to.host, First("ping_targets", "targets", "host"));
	CHECK(t[0].to.port == 30000);
	json_decref(r);

	r = json_loads(bad, 0, NULL);
	n = Parse_Targets(r, t, QWL_PINGS);
	CHECK(n == 1);
	CHECK_STR(t[0].region, "pt");
	CHECK_STR(t[0].to.host, "1.2.3.4");
	json_decref(r);

	r = json_loads(prox, 0, NULL);   // the servers, then the proxies (an id 1.., an address that's one)
	n = Parse_Targets(r, t, QWL_PINGS);
	CHECK(n == 2 && !t[0].proxy_id && t[1].proxy_id == 3 && !t[1].region[0]);
	CHECK_STR(t[1].to.host, "lomma.example");
	json_decref(r);

	many = json_pack("{s:[]}", "targets");
	for (i = 0; i < QWL_PINGS + 3; i++) json_array_append_new(json_object_get(many, "targets"), json_pack("{s:s, s:s, s:i}", "region", "r", "host", "h.example", "port", 30000));
	CHECK(Parse_Targets(many, t, QWL_PINGS) == QWL_PINGS && qwl_test_table_full == full + 1);
	json_decref(many);

	CHECK_STR(QWLA_Continent("oce"), "oce");
	CHECK(!QWLA_Continent("EU") && !QWLA_Continent("") && !QWLA_Continent("eu&x=1"));
}

// Who you are (the UserSession payload): its fields, where you're matched,
// and the rules — a continent the client doesn't know is none, a cap out of
// range the default, a count that doesn't fit an int 0, an answer that isn't
// a session refused (out untouched).
static void Me(void)
{
	static const char odd[] = "{\"username\":\"p\",\"pref_continent\":\"mars\",\"suggested_continent\":\"na\","
		"\"ping_cap_ms\":9999,\"elo\":99999999999,\"career_wins\":-3}";
	static qwl_me_t me;
	json_t *r = Fixture("me");
	char *body = json_dumps(r, 0);
	CHECK(body && QWLA_ParseMe(body, &me));
	CHECK(me.state == QWL_ME_READY);
	CHECK_STR(me.username, json_string_value(json_object_get(r, "username")));
	CHECK_STR(me.continent, json_string_value(json_object_get(r, "pref_continent")));
	CHECK(me.ping_cap_ms == json_integer_value(json_object_get(r, "ping_cap_ms")));
	CHECK(me.elo == json_integer_value(json_object_get(r, "elo")));
	CHECK(me.id == json_integer_value(json_object_get(r, "id")) && me.id > 0);
	CHECK((unsigned char)me.nick[6] == 0xa0);   // (a Quake byte past 127, one code point on the wire)
	free(body);
	json_decref(r);

	CHECK(QWLA_ParseMe(odd, &me));
	CHECK_STR(me.continent, "");
	CHECK_STR(me.suggested_continent, "na");
	CHECK(me.ping_cap_ms == QWL_PING_CAP_DEFAULT && me.elo == 0 && me.career_wins == -3);
	CHECK(!QWLA_ParseMe("{\"detail\":\"Not authenticated\"}", &me) && me.career_wins == -3);
	CHECK(!QWLA_ParseMe("{\"username\":", &me));
}

// A `dm` event's data as the stream brings it.
static void Dm(int from, const char *name, int to, const char *text, const char *client_id)
{
	json_t *o = json_pack("{s:s, s:{s:i, s:s}, s:i, s:s, s:f, s:s}", "id", "m", "from", "id", from, "name", name,
	                      "to", to, "text", text, "ts", 1.0, "client_id", client_id);
	char *data = o ? json_dumps(o, JSON_COMPACT) : NULL;
	CHECK(data != NULL);
	if (data) QWLA_ChatEvent(data);
	free(data);
	json_decref(o);
}

// Direct messages: theirs into a conversation (unread, the list's order),
// yours shown at once and settled by the answer or the stream's echo (once,
// never twice), a retry, the length rule as the server counts it, what a
// hostile event can't do, and a new account starting over.
static void Chat(void)
{
	static qwl_chat_list_t list;
	static qwl_chat_thread_t th;
	static char text[QWL_CHAT_TEXT + 8];
	static const char *const hostile[] = {
		"", "{", "[]", "{\"from\":{\"id\":2},\"to\":1}",                                   // no text
		"{\"from\":{\"id\":2,\"name\":\"x\"},\"to\":1,\"text\":\"\"}",                  // empty
		"{\"from\":{\"id\":-2,\"name\":\"x\"},\"to\":1,\"text\":\"t\"}",                // ids not positive
		"{\"from\":{\"id\":2,\"name\":\"x\"},\"to\":0,\"text\":\"t\"}",
		"{\"from\":{\"id\":2,\"name\":\"x\"},\"to\":2,\"text\":\"t\"}",                 // to themselves
		"{\"from\":{\"id\":2,\"name\":\"x\"},\"to\":7,\"text\":\"t\"}",                 // not to you
		"{\"from\":{\"id\":99999999999,\"name\":\"x\"},\"to\":1,\"text\":\"t\"}",       // an id that isn't an int
		"{\"from\":2,\"to\":1,\"text\":\"t\"}",
	};
	char id[QWL_CHAT_ID];
	size_t i;
	int requests;

	qwla_me.id = 1;
	QWL_API_ChatList(&list);
	CHECK(list.count == 0 && list.unread == 0);

	for (i = 0; i < sizeof(hostile) / sizeof(hostile[0]); i++) QWLA_ChatEvent(hostile[i]);
	QWL_API_ChatList(&list);
	CHECK(list.count == 0);

	Dm(2, "Player 2", 1, "hi there", "");
	Dm(3, "Player 3", 1, "gg", "");
	Dm(2, "Player 2", 1, "again", "");
	QWL_API_ChatList(&list);
	CHECK(list.count == 2 && list.unread == 3);
	CHECK(list.items[0].peer_id == 2 && list.items[0].unread == 2 && list.items[0].received == 2);
	CHECK_STR(list.items[0].peer, "Player 2");
	CHECK_STR(list.items[0].last, "again");
	CHECK(!list.items[0].last_mine);
	QWL_API_ChatThread(2, &th);
	CHECK(th.peer_id == 2 && th.count == 2 && th.msgs[0].status == QWL_CHAT_IN);
	CHECK_STR(th.msgs[0].text, "hi there");
	QWL_API_ChatRead(2);
	QWL_API_ChatList(&list);
	CHECK(list.unread == 1 && list.items[0].unread == 0 && list.items[0].received == 2);

	// yours: SENDING at once, then the answer's word
	Answer("{\"status\":\"delivered\",\"id\":\"m1\",\"ts\":1}");
	CHECK(QWL_API_ChatSend(3, "Player 3", "  hello  "));
	QWL_API_ChatThread(3, &th);
	CHECK(th.count == 2 && th.msgs[1].status == QWL_CHAT_SENDING);
	CHECK_STR(th.msgs[1].text, "hello");
	CHECK(strlen(th.msgs[1].client_id) == 32);
	strlcpy(id, th.msgs[1].client_id, sizeof(id));
	Fake_Drain();
	QWL_API_ChatThread(3, &th);
	CHECK(th.msgs[1].status == QWL_CHAT_SENT);
	Dm(1, "me", 3, "hello", id);   // the stream's echo of it: the same message, not a second
	QWL_API_ChatThread(3, &th);
	CHECK(th.count == 2);
	Dm(1, "me", 3, "from the website", "abc-123");   // yours from elsewhere: added as sent
	QWL_API_ChatThread(3, &th);
	CHECK(th.count == 3 && th.msgs[2].status == QWL_CHAT_SENT);
	QWL_API_ChatList(&list);
	CHECK(list.items[0].peer_id == 3 && list.items[0].last_mine);

	// not delivered: OFFLINE, and its retry goes as a new message id
	Answer("{\"status\":\"offline\",\"id\":null,\"ts\":null}");
	CHECK(QWL_API_ChatSend(2, "Player 2", "you there?"));
	Fake_Drain();
	QWL_API_ChatThread(2, &th);
	CHECK(th.msgs[th.count - 1].status == QWL_CHAT_OFFLINE);
	strlcpy(id, th.msgs[th.count - 1].client_id, sizeof(id));
	Answer("{\"status\":\"delivered\",\"id\":\"m2\",\"ts\":2}");
	QWL_API_ChatRetry(2, id);
	QWL_API_ChatThread(2, &th);
	CHECK(th.msgs[th.count - 1].status == QWL_CHAT_SENDING && strcmp(th.msgs[th.count - 1].client_id, id));
	Fake_Drain();
	QWL_API_ChatThread(2, &th);
	CHECK(th.msgs[th.count - 1].status == QWL_CHAT_SENT);
	// what goes out is UTF-8: a byte that isn't (pasted ANSI) a '?'; UTF-8 kept
	Answer("{\"status\":\"delivered\",\"id\":\"m3\",\"ts\":3}");
	CHECK(QWL_API_ChatSend(2, "Player 2", "caf\xE9 \xC3\xA9t\xC3\xA9 \xE0\x80\xAF \xED\xA0\x80 \xF0\x9F\x8E\xAE \xC3"));
	QWL_API_ChatThread(2, &th);
	CHECK_STR(th.msgs[th.count - 1].text, "caf? \xC3\xA9t\xC3\xA9 ??? ??? \xF0\x9F\x8E\xAE ?");
	Fake_Drain();
	QWL_API_ChatThread(2, &th);
	CHECK(th.msgs[th.count - 1].status == QWL_CHAT_SENT);

	requests = Fake_Requests();
	QWL_API_ChatRetry(2, th.msgs[th.count - 1].client_id);   // (a sent one isn't sent again)
	Fake_Drain();
	CHECK(Fake_Requests() == requests);
	QWL_API_ChatThread(2, &th);
	CHECK(th.msgs[th.count - 1].status == QWL_CHAT_SENT);

	// you're appearing offline (409): GHOST, and it can go again once you aren't
	Answer("{\"detail\":\"you're appearing offline; go online to message your friends\"}");
	Fake_AnswerStatus(409);
	CHECK(QWL_API_ChatSend(2, "Player 2", "boo"));
	Fake_Drain();
	QWL_API_ChatThread(2, &th);
	CHECK(th.msgs[th.count - 1].status == QWL_CHAT_GHOST);
	strlcpy(id, th.msgs[th.count - 1].client_id, sizeof(id));
	Answer("{\"status\":\"delivered\",\"id\":\"m4\",\"ts\":4}");
	QWL_API_ChatRetry(2, id);
	Fake_Drain();
	QWL_API_ChatThread(2, &th);
	CHECK(th.msgs[th.count - 1].status == QWL_CHAT_SENT);

	// an answer that isn't one: FAILED
	Answer("nope");
	CHECK(QWL_API_ChatSend(2, "Player 2", "x"));
	Fake_Drain();
	QWL_API_ChatThread(2, &th);
	CHECK(th.msgs[th.count - 1].status == QWL_CHAT_FAILED);
	Fake_Answer(NULL, 0);

	// the length, in characters as the server counts them
	memset(text, 'a', QWL_CHAT_LEN);
	text[QWL_CHAT_LEN] = '\0';
	CHECK(QWL_API_ChatSend(2, "Player 2", text));
	text[QWL_CHAT_LEN] = 'a';
	text[QWL_CHAT_LEN + 1] = '\0';
	CHECK(!QWL_API_ChatSend(2, "Player 2", text));
	for (i = 0; i < QWL_CHAT_LEN; i++) memcpy(text + 2 * i, "\xc3\xa9", 2);   // 300 two-byte characters: fits
	text[2 * QWL_CHAT_LEN] = '\0';
	CHECK(QWL_API_ChatSend(2, "Player 2", text));
	CHECK(!QWL_API_ChatSend(2, "Player 2", "   "));
	CHECK(!QWL_API_ChatSend(0, "", "x"));
	Fake_Drain();

	// the window: a conversation holds its last QWL_CHAT_MSGS
	for (i = 0; i < QWL_CHAT_MSGS + 5; i++) Dm(4, "Player 4", 1, "spam", "");
	QWL_API_ChatThread(4, &th);
	CHECK(th.count == QWL_CHAT_MSGS);

	// another account: nothing of the last one's
	SDL_LockMutex(qwla_mutex);
	QWLA_SessionChanged();
	SDL_UnlockMutex(qwla_mutex);
	QWL_API_ChatList(&list);
	CHECK(list.count == 0 && list.unread == 0);
	QWL_API_ChatThread(2, &th);
	CHECK(th.peer_id == 0 && th.count == 0);
	qwla_me.id = 0;
}

// A `lobby_chat` event's data as the stream brings it.
static void Said(int session_id, int from, int side, qbool team, const char *text, const char *client_id)
{
	json_t *o = json_pack("{s:s, s:i, s:{s:i, s:s}, s:i, s:b, s:s, s:f, s:s}", "id", "m", "session_id", session_id,
	                      "from", "id", from, "name", "Player", "side", side, "team", team, "text", text, "ts", 1.0, "client_id", client_id);
	char *data = o ? json_dumps(o, JSON_COMPACT) : NULL;
	CHECK(data != NULL);
	if (data) QWLA_RoomEvent(data);
	free(data);
	json_decref(o);
}

// A lobby's room: theirs in (unread), what a hostile event can't do, yours
// shown at once and settled (the echo once, never twice, as the server has
// it), its body, the rate kept here (over it: TOO FAST, no request), an older
// session's ignored (said into, refused) and a newer one's starting it
// afresh.
static void Room(void)
{
	static qwl_room_chat_t r;
	static char longtext[QWL_CHAT_TEXT + 1];
	static const char *const hostile[] = {
		"", "{", "[]",
		"{\"session_id\":5,\"from\":{\"id\":2},\"side\":1,\"text\":\"\"}",              // empty
		"{\"session_id\":0,\"from\":{\"id\":2},\"side\":1,\"text\":\"t\"}",             // no session
		"{\"session_id\":5,\"from\":{\"id\":0},\"side\":1,\"text\":\"t\"}",             // no sayer
		"{\"session_id\":5,\"from\":{\"id\":2},\"side\":3,\"text\":\"t\"}",             // no such side
		"{\"session_id\":5,\"from\":2,\"side\":1,\"text\":\"t\"}",
	};
	char id[QWL_CHAT_ID];
	json_t *b;
	size_t i;
	int requests, gen;

	qwla_me.id = 1;
	strlcpy(qwla_me.username, "me", sizeof(qwla_me.username));
	for (i = 0; i < sizeof(hostile) / sizeof(hostile[0]); i++) QWLA_RoomEvent(hostile[i]);
	QWL_API_RoomChat(5, &r);
	CHECK(r.count == 0 && r.session_id == 5);

	Said(5, 2, 2, false, "gl hf", "");
	Said(5, 3, 1, true, "I'll take quad", "");
	QWL_API_RoomChat(5, &r);
	CHECK(r.count == 2 && r.unread[0] == 1 && r.unread[1] == 1 && r.msgs[0].status == QWL_CHAT_IN && r.msgs[0].side == 2 && !r.msgs[0].team);
	CHECK(r.received == 2);
	CHECK(r.msgs[1].team && r.msgs[1].side == 1);
	CHECK_STR(r.msgs[1].text, "I'll take quad");
	QWL_API_RoomRead(5, true);   // (the team's read: all's still unread)
	QWL_API_RoomChat(5, &r);
	CHECK(r.unread[1] == 0 && r.unread[0] == 1);
	QWL_API_RoomRead(5, false);
	QWL_API_RoomChat(5, &r);
	CHECK(r.unread[0] == 0);
	CHECK(r.received == 2);   // (read: still received)
	QWL_API_RoomChat(6, &r);   // (another session's: none held for it)
	CHECK(r.count == 0 && r.session_id == 6);

	// yours: SENDING at once, SENT by the answer; the echo isn't a second
	Answer("{\"status\":\"delivered\",\"id\":\"m1\",\"ts\":1}");
	CHECK(QWL_API_RoomSay(5, 1, true, "  ok  "));
	QWL_API_RoomChat(5, &r);
	CHECK(r.count == 3 && r.msgs[2].status == QWL_CHAT_SENDING && r.msgs[2].team && r.msgs[2].from_id == 1);
	CHECK_STR(r.msgs[2].text, "ok");
	strlcpy(id, r.msgs[2].client_id, sizeof(id));
	Fake_Drain();
	b = json_loads(Fake_LastBody(), 0, NULL);
	CHECK(json_integer_value(json_object_get(b, "session_id")) == 5 && json_is_true(json_object_get(b, "team")));
	CHECK_STR(json_string_value(json_object_get(b, "client_id")), id);
	CHECK_STR(json_string_value(json_object_get(b, "text")), "ok");
	json_decref(b);
	QWL_API_RoomChat(5, &r);
	CHECK(r.msgs[2].status == QWL_CHAT_SENT);
	Said(5, 1, 2, true, "ok!", id);   // (the echo: the side and the cleaned text the server has)
	QWL_API_RoomChat(5, &r);
	CHECK(r.count == 3 && r.unread[0] == 0 && r.unread[1] == 0 && r.msgs[2].side == 2);
	CHECK_STR(r.msgs[2].text, "ok!");

	// the rate: a burst of 5 then one a second; one over it is never sent
	requests = Fake_Requests();
	for (i = 0; i < 4; i++) CHECK(QWL_API_RoomSay(5, 1, false, "spam"));
	CHECK(QWL_API_RoomSay(5, 1, false, "one too many"));
	Fake_Drain();
	CHECK(Fake_Requests() == requests + 4);
	QWL_API_RoomChat(5, &r);
	CHECK(r.msgs[r.count - 1].status == QWL_CHAT_SLOW);
	qwl_test_clock += 2;   // (two seconds on: two more)
	Answer("{\"detail\":\"you're sending messages too fast; wait a moment\"}");
	Fake_AnswerStatus(429);   // (the server's own: TOO FAST as well)
	CHECK(QWL_API_RoomSay(5, 1, false, "x"));
	Fake_Drain();
	QWL_API_RoomChat(5, &r);
	CHECK(r.msgs[r.count - 1].status == QWL_CHAT_SLOW);
	Fake_Answer(NULL, 0);
	CHECK(!QWL_API_RoomSay(5, 1, false, "   "));
	CHECK(!QWL_API_RoomSay(0, 1, false, "x"));

	// an older session's word is dropped; a newer one's starts it afresh
	Said(4, 2, 2, false, "stale", "");
	QWL_API_RoomChat(5, &r);
	CHECK(strcmp(r.msgs[r.count - 1].text, "stale"));
	Said(7, 2, 2, false, "next lobby", "");
	QWL_API_RoomChat(5, &r);
	CHECK(r.count == 0);
	QWL_API_RoomChat(7, &r);
	CHECK(r.count == 1 && r.unread[0] == 1);
	CHECK(!QWL_API_RoomSay(5, 1, false, "late"));   // (the room's moved on: not said into the last)
	QWL_API_RoomChat(7, &r);
	CHECK(r.count == 1);

	// the window: the last QWL_ROOM_MSGS
	for (i = 0; i < QWL_ROOM_MSGS + 5; i++) Said(7, 2, 2, false, "spam", "");
	QWL_API_RoomChat(7, &r);
	CHECK(r.count == QWL_ROOM_MSGS);

	// hostile: a text too long to keep whole dropped; a client id that isn't a string settles none of yours
	memset(longtext, 'a', QWL_CHAT_TEXT);
	gen = r.gen;
	Said(7, 2, 2, false, longtext, "");
	QWL_API_RoomChat(7, &r);
	CHECK(r.gen == gen);
	Answer("{\"status\":\"delivered\",\"id\":\"m2\",\"ts\":2}");
	qwl_test_clock += 10;
	CHECK(QWL_API_RoomSay(7, 1, false, "mine"));
	QWLA_RoomEvent("{\"session_id\":7,\"from\":{\"id\":1,\"name\":\"me\"},\"side\":1,\"text\":\"mine\",\"client_id\":7}");
	QWL_API_RoomChat(7, &r);
	CHECK(r.msgs[r.count - 2].status == QWL_CHAT_SENDING && r.msgs[r.count - 1].status == QWL_CHAT_SENT);
	CHECK(!r.msgs[r.count - 1].client_id[0]);
	Fake_Drain();
	Fake_Answer(NULL, 0);

	// another account: none of it
	SDL_LockMutex(qwla_mutex);
	QWLA_SessionChanged();
	SDL_UnlockMutex(qwla_mutex);
	QWL_API_RoomChat(7, &r);
	CHECK(r.count == 0);
	qwla_me.id = 0;
	qwla_me.username[0] = '\0';
}

// A match's comments: the thread parsed (closed, a gone author, one that
// isn't a comment dropped, a deleted placeholder kept for its replies, the
// replies, scores and votes), the latest QWL_COMMENTS_MAX kept (said), your
// reactions and votes shown at once with the thread's refetch held till
// they land, each change's body, what never goes, and a post's refusal said
// in the outcome.
static void Comments(void)
{
	static qwl_comments_t c;
	static char big[QWL_COMMENTS_MAX * 64 + 4096];
	qwl_outcome_t out;
	json_t *b;
	size_t n;
	int i, requests, full;
	Answer("{\"comments\":[{\"id\":1,\"created_at\":100,\"body\":\"gg\",\"author\":{\"user_id\":2,\"username\":\"Player 2\","
	       "\"avatar_id\":\"avatar-3\"},\"can_delete\":true,\"reactions\":{\"\xF0\x9F\x94\xA5\":4,\"peppe\":2,\"nope\":9,"
	       "\"\xE2\x9D\xA4\xEF\xB8\x8F\":-3},\"my_reaction\":\"\xF0\x9F\x94\xA5\",\"parent_id\":null,\"score\":4,\"my_vote\":1},"
	       "{\"id\":2,\"created_at\":101,\"body\":\"wp\",\"author\":null,\"parent_id\":1,\"my_vote\":5},"
	       "{\"id\":0,\"body\":\"no id\"},{\"id\":3,\"body\":\"\"},{\"id\":4,\"body\":7},"
	       "{\"id\":5,\"deleted\":true,\"body\":\"\",\"author\":null,\"score\":-3},"
	       "{\"id\":6,\"parent_id\":5,\"body\":\"still here\",\"author\":{\"user_id\":3,\"username\":\"Player 3\"},"
	       "\"score\":2147483647,\"my_vote\":-1},"
	       "{\"id\":7,\"deleted\":true,\"body\":\"gone\",\"author\":{\"user_id\":9,\"username\":\"Player 9\"},\"parent_id\":-4}],"
	       "\"closed\":true}");
	GET(QWL_API_MatchComments(41, &c));
	CHECK(c.state == QWL_LADDER_READY && c.closed && c.total == 8 && c.count == 5);
	CHECK(c.items[0].id == 1 && c.items[0].user_id == 2 && c.items[0].can_delete && c.items[0].at == 100);
	CHECK_STR(c.items[0].who, "Player 2");
	CHECK_STR(c.items[0].avatar, "avatar-3");
	CHECK(c.items[0].parent_id == 0 && !c.items[0].deleted && c.items[0].score == 4 && c.items[0].my_vote == 1);
	CHECK(c.items[1].id == 2 && c.items[1].user_id == 0 && !c.items[1].can_delete);
	CHECK(c.items[1].parent_id == 1 && c.items[1].score == 0 && c.items[1].my_vote == 1);   // (a vote past 1 held at 1)
	// a deleted placeholder: kept (its reply stands under it), no body, no author
	CHECK(c.items[2].id == 5 && c.items[2].deleted && c.items[2].user_id == 0 && c.items[2].score == -3 && !c.items[2].body[0]);
	CHECK(c.items[3].id == 6 && c.items[3].parent_id == 5 && !c.items[3].deleted && c.items[3].user_id == 3);
	CHECK(c.items[3].score == INT_MAX && c.items[3].my_vote == -1);
	CHECK_STR(c.items[3].body, "still here");
	CHECK(c.items[4].id == 7 && c.items[4].deleted && c.items[4].user_id == 0 && !c.items[4].who[0] && !c.items[4].body[0]);
	CHECK(c.items[4].parent_id == 0);   // (one below 1: none)
	// its reactions: by the table's glyph (U+FE0F kept as the server has it) or a face's code; one unknown dropped, a count held >= 0
	CHECK(c.items[0].rx[24] == 4 && c.items[0].rx[QWL_EMOJI_FACES] == 2 && c.items[0].rx[43] == 0 && c.items[0].my_rx == 24);
	CHECK_STR(qwl_emoji[24].code, "fire");
	CHECK(c.items[1].my_rx == -1);
	// yours made another: shown at once, the counts moved with it
	QWL_API_CommentReact(41, 1, QWL_EMOJI_FACES);
	QWL_API_MatchComments(41, &c);
	CHECK(c.items[0].rx[24] == 3 && c.items[0].rx[QWL_EMOJI_FACES] == 3 && c.items[0].my_rx == QWL_EMOJI_FACES);
	QWL_API_CommentReact(41, 1, -1);
	QWL_API_MatchComments(41, &c);
	CHECK(c.items[0].rx[QWL_EMOJI_FACES] == 2 && c.items[0].my_rx == -1);
	Fake_Drain();
	requests = Fake_Requests();
	QWL_API_CommentReact(41, 1, QWL_EMOJI);   // (out of the table: nothing, not even a request)
	QWL_API_CommentReact(41, 1, -2);
	QWL_API_CommentVote(41, 1, 2);
	QWL_API_CommentReact(41, 0, 1);
	Fake_Drain();
	CHECK(Fake_Requests() == requests);

	// the glyph as the server keeps it (U+FE0F and all); the thread, due meanwhile, not fetched till the change is in
	CHECK_STR(qwl_emoji[43].code, "heart");
	CHECK_STR(qwl_emoji[37].code, "shield");
	qwl_test_clock += 120;
	QWL_API_CommentReact(41, 1, 43);
	QWL_API_MatchComments(41, &c);
	CHECK(c.items[0].my_rx == 43);
	Fake_Drain();
	CHECK(Fake_Requests() == requests + 1);   // (the reaction alone)
	b = json_loads(Fake_LastBody(), 0, NULL);
	CHECK_STR(json_string_value(json_object_get(b, "emoji")), "\xE2\x9D\xA4\xEF\xB8\x8F");
	json_decref(b);
	GET(QWL_API_MatchComments(41, &c));   // (then fetched: the server's word again)
	CHECK(Fake_Requests() == requests + 2 && c.items[0].my_rx == 24);
	QWL_API_CommentReact(41, 1, 37);
	Fake_Drain();
	b = json_loads(Fake_LastBody(), 0, NULL);
	CHECK_STR(json_string_value(json_object_get(b, "emoji")), "\xF0\x9F\x9B\xA1\xEF\xB8\x8F");
	json_decref(b);

	// a vote: shown at once (a score at INT_MAX held there), its body the value
	QWL_API_CommentVote(41, 1, -1);
	QWL_API_MatchComments(41, &c);
	CHECK(c.items[0].score == 2 && c.items[0].my_vote == -1);
	Fake_Drain();
	b = json_loads(Fake_LastBody(), 0, NULL);
	CHECK(json_is_integer(json_object_get(b, "value")) && json_integer_value(json_object_get(b, "value")) == -1);
	json_decref(b);
	QWL_API_CommentVote(41, 6, 1);
	QWL_API_MatchComments(41, &c);
	CHECK(c.items[3].score == INT_MAX && c.items[3].my_vote == 1);
	Fake_Drain();

	n = (size_t)snprintf(big, sizeof(big), "{\"comments\":[");
	for (i = 1; i <= QWL_COMMENTS_MAX + 3; i++)
		n += (size_t)snprintf(big + n, sizeof(big) - n, "%s{\"id\":%d,\"body\":\"c%d\"}", i > 1 ? "," : "", i, i);
	snprintf(big + n, sizeof(big) - n, "],\"closed\":false}");
	Answer(big);
	full = qwl_test_table_full;
	GET(QWL_API_MatchComments(42, &c));
	CHECK(c.count == QWL_COMMENTS_MAX && c.total == QWL_COMMENTS_MAX + 3 && c.items[0].id == 4 && !c.closed);
	CHECK(qwl_test_table_full > full);

	// a thread that would walk forever (the page walks replies by id): a second
	// comment with an id held, and one its own parent, dropped; the first kept
	Answer("{\"comments\":[{\"id\":1,\"body\":\"a\"},{\"id\":1,\"parent_id\":1,\"body\":\"b\",\"author\":{\"user_id\":5}},"
	       "{\"id\":2,\"parent_id\":2,\"body\":\"c\"},{\"id\":3,\"parent_id\":1,\"body\":\"d\"}]}");
	GET(QWL_API_MatchComments(44, &c));
	CHECK(c.state == QWL_LADDER_READY && c.count == 2 && c.total == 4);
	CHECK(c.items[0].id == 1 && c.items[1].id == 3 && c.items[1].parent_id == 1 && c.items[1].user_id == 0);
	CHECK_STR(c.items[0].body, "a");

	Answer("{\"comments\":42}");
	GET(QWL_API_MatchComments(43, &c));
	CHECK(c.state == QWL_LADDER_FAILED);

	// a post: a reply carries its parent_id, a comment of its own none
	CHECK(!QWL_API_CommentPost(41, 0, "   "));
	CHECK(!QWL_API_CommentPost(0, 0, "x"));
	Answer("{\"detail\":\"you're commenting too fast; wait a moment\"}");
	Fake_AnswerStatus(429);
	CHECK(QWL_API_CommentPost(41, 7, "nice"));
	Fake_Drain();
	b = json_loads(Fake_LastBody(), 0, NULL);
	CHECK(json_integer_value(json_object_get(b, "parent_id")) == 7);
	CHECK_STR(json_string_value(json_object_get(b, "body")), "nice");
	json_decref(b);
	out = QWL_API_CommentsOutcome();
	CHECK(out.error_gen > 0 && strstr(out.error, "429") != NULL);   // (the fake's QWLA_Error: its status; the real one says the detail)
	Answer("{\"id\":9}");
	CHECK(QWL_API_CommentPost(41, -1, "top"));
	Fake_Drain();
	b = json_loads(Fake_LastBody(), 0, NULL);
	CHECK(b && !json_object_get(b, "parent_id"));
	json_decref(b);
	Fake_Answer(NULL, 0);
}

// A voice ticket's answer (POST /api/voice/join) for session_id, the input
// answered with `body` (status 200), its result read once the job's run.
static qwl_voice_ticket_t Ticket(int session_id, const char *body)
{
	Answer(body);
	QWL_API_VoiceTicket(session_id);
	Fake_Drain();
	return QWL_API_VoiceTicketResult();
}

// The voice ticket: a good one taken whole; what a hostile answer can't get
// past (a host that isn't one, a key that isn't 16 bytes, a ticket that would
// be cut, no port); a request overtaken, an account gone.
static void VoiceTicket(void)
{
	static const char *const bad[] = {
		"{\"host\":\"voice.example.com; x\",\"port\":27960,\"ticket\":\"t.1\",\"key\":\"AAECAwQFBgcICQoLDA0ODw==\"}",   // not a host
		"{\"host\":\"voice.example.com\",\"port\":27960,\"ticket\":\"t.1\",\"key\":\"AAECAwQFBgcICQoLDA0O\"}",        // 15 bytes of key
		"{\"host\":\"voice.example.com\",\"port\":27960,\"ticket\":\"t.1\",\"key\":\"AAECAwQFBgcICQoLDA0ODxAR\"}",    // 18
		"{\"host\":\"voice.example.com\",\"port\":27960,\"ticket\":\"t.1\",\"key\":\"AAEC*wQFBgcICQoLDA0ODw==\"}",   // not base64
		"{\"host\":\"voice.example.com\",\"port\":0,\"ticket\":\"t.1\",\"key\":\"AAECAwQFBgcICQoLDA0ODw==\"}",       // no port
		"{\"host\":\"voice.example.com\",\"port\":70000,\"ticket\":\"t.1\",\"key\":\"AAECAwQFBgcICQoLDA0ODw==\"}",
		"{\"host\":\"\",\"port\":27960,\"ticket\":\"t.1\",\"key\":\"AAECAwQFBgcICQoLDA0ODw==\"}",
		"{\"host\":\"voice.example.com\",\"port\":27960,\"ticket\":\"\",\"key\":\"AAECAwQFBgcICQoLDA0ODw==\"}",
		"[]", "", "{",
	};
	static char longer[2048];
	qwl_voice_ticket_t t;
	size_t i;

	t = Ticket(0, "{\"host\":\"voice.example.com\",\"port\":27960,\"ticket\":\"t.1\",\"key\":\"AAECAwQFBgcICQoLDA0ODw==\","
	              "\"room\":\"lab\",\"channel\":\"*\",\"expires_at\":1}");
	CHECK(t.state == QWL_VTICKET_READY && t.session_id == 0 && t.port == 27960);
	CHECK_STR(t.host, "voice.example.com");
	CHECK_STR(t.ticket, "t.1");
	CHECK(t.key[0] == 0 && t.key[15] == 15);
	for (i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
		t = Ticket(1, bad[i]);
		CHECK(t.state == QWL_VTICKET_FAILED && t.error[0]);
	}
	// a ticket longer than its buffer: refused, not cut (the relay would take it for a forgery)
	snprintf(longer, sizeof(longer),
	         "{\"host\":\"v.example.com\",\"port\":1,\"key\":\"AAECAwQFBgcICQoLDA0ODw==\",\"ticket\":\"%01100d\"}", 0);
	CHECK(Ticket(1, longer).state == QWL_VTICKET_FAILED);
	// refused by the server: its word
	Answer("{\"detail\":\"you're not in that match\"}");
	Fake_AnswerStatus(403);
	QWL_API_VoiceTicket(7);
	Fake_Drain();
	t = QWL_API_VoiceTicketResult();
	CHECK(t.state == QWL_VTICKET_FAILED && t.session_id == 7);
	// asked again before the first answered: only the latest's answer lands
	Answer("{\"host\":\"voice.example.com\",\"port\":27960,\"ticket\":\"t.2\",\"key\":\"AAECAwQFBgcICQoLDA0ODw==\"}");
	QWL_API_VoiceTicket(8);
	QWL_API_VoiceTicket(9);
	CHECK(QWL_API_VoiceTicketResult().state == QWL_VTICKET_BUSY);
	Fake_Drain();
	t = QWL_API_VoiceTicketResult();
	CHECK(t.state == QWL_VTICKET_READY && t.session_id == 9);
	// asked, then signed out before it answered: not this account's to join with
	QWL_API_VoiceTicket(10);
	SDL_LockMutex(qwla_mutex);
	QWLA_SessionChanged();
	SDL_UnlockMutex(qwla_mutex);
	Fake_Drain();
	t = QWL_API_VoiceTicketResult();
	CHECK(t.state == QWL_VTICKET_FAILED && t.session_id == 10);
	Fake_Answer(NULL, 0);
}

// A match's answer (GET /api/session/<id>) as the matchmaking snapshot: read
// at `got` = 1000 on the PC's clock.
static void Session_Parse(json_t *r, qwl_mm_t *out)
{
	SDL_LockMutex(qwla_mutex);
	QWLA_MMSession(r, 1000.0);
	SDL_UnlockMutex(qwla_mutex);
	QWL_API_Matchmaking(out);
}

// A number of o's as a double (a Unix time: more than a float holds).
static double Num(json_t *o, const char *k)
{
	return json_number_value(json_object_get(o, k));
}

static json_t *Session_Fixture(void)
{
	char path[512];
	snprintf(path, sizeof(path), "%s/session.json", getenv("QWL_FIXTURES") ? getenv("QWL_FIXTURES") : "fixtures/api");
	return json_load_file(path, 0, NULL);
}

// The match session's parser: the fixture as it reads (expectations from the
// fixture itself), then what a hostile answer can't get past it.
static void Session(void)
{
	static qwl_mm_t m;
	json_t *r = Session_Fixture(), *players, *series, *p;
	int i;
	CHECK(r != NULL);
	if (!r) return;
	Session_Parse(r, &m);
	players = json_object_get(r, "players");
	series = json_object_get(r, "series_maps");
	CHECK(m.session_id == QWLA_JInt(r, "id") && m.status == QWL_SS_ACTIVE && m.bestof == QWLA_JInt(r, "bestof"));
	CHECK(m.fixed == !strcmp(json_string_value(json_object_get(r, "series_format")), "fixed"));
	CHECK(m.n_players == (int)json_array_size(players) && m.n_pool == (int)json_array_size(json_object_get(r, "pool")));
	for (i = 0; i < m.n_players; i++) {
		p = json_array_get(players, i);
		CHECK(m.players[i].user_id == QWLA_JInt(p, "user_id") && m.players[i].team == QWLA_JInt(p, "team"));
		CHECK(m.players[i].me == (QWLA_JInt(p, "user_id") == QWLA_JInt(r, "my_user_id")));
		CHECK(m.players[i].connected == json_is_number(json_object_get(p, "connected_at")));
		CHECK(m.players[i].masked == json_is_true(json_object_get(p, "masked")));
	}
	for (i = 0; i < m.n_pool; i++) {
		json_t *c = json_object_get(json_object_get(r, "vote_counts"), m.pool[i].map);
		CHECK(m.pool[i].picks == QWLA_JInt(c, "picks") && m.pool[i].bans == QWLA_JInt(c, "bans"));
		if (!strcmp(m.pool[i].map, "dm3")) CHECK(m.pool[i].mine == 1);   // (the fixture's my_votes: dm3 picked, dm4 banned)
		if (!strcmp(m.pool[i].map, "dm4")) CHECK(m.pool[i].mine == -1);
	}
	CHECK(m.n_series == (int)json_array_size(series));
	CHECK_STR(m.series[0].map, json_string_value(json_object_get(json_array_get(series, 0), "map")));
	CHECK(m.series[0].winner == QWLA_JInt(json_array_get(series, 0), "winner_team") && m.series[1].winner == 0);
	CHECK(m.series[0].match_id == QWLA_JInt(json_array_get(series, 0), "match_id") && m.series[0].match_id > 0);
	CHECK(m.series[1].match_id == 0);   // (null: not played)
	CHECK(strstr(m.server, json_string_value(json_object_get(r, "server_host"))) == m.server);
	CHECK_STR(m.token, json_string_value(json_object_get(r, "my_match_token")));
	// deadlines on the PC's clock: as far from 1000 as they are from the server's "now"
	CHECK(fabs(m.vote_deadline - (1000 + Num(r, "vote_deadline") - Num(r, "now"))) < 0.5);
	CHECK(fabs(m.vote_window - (Num(r, "vote_deadline") - Num(r, "current_ban_started_at"))) < 0.5);
	CHECK(!m.elo_known && m.end_fault == 0);
	CHECK(m.n_routes == 0 && !m.route[0]);   // (the fixture's from before routes: direct, no choice)

	// how you connect: direct, then the proxies; one that would break the
	// connect command (its key or host past the allowlist) dropped; the
	// choice kept when it's one of them, else direct
	json_object_set_new(r, "my_routes", json_pack("[{ss ss sn sn si} {ss ss ss si si} {ss ss ss si sn} {ss ss ss si si} {ss ss ss si si}]",
		"key", "", "label", "Direct", "host", "port", "ms", 24,
		"key", "x:1", "label", "Lomma", "host", "lomma.example", "port", 30000, "ms", 19,
		"key", "r:se", "label", "Stockholm", "host", "se.example", "port", 30000, "ms",
		"key", "x:2;", "label", "Bad key", "host", "b.example", "port", 30000, "ms", 5,
		"key", "x:3", "label", "Bad host", "host", "a b", "port", 30000, "ms", 5));
	json_object_set_new(r, "my_route", json_string("x:1"));
	Session_Parse(r, &m);
	CHECK(m.n_routes == 3 && !m.routes[0].addr[0] && m.routes[0].ms == 24 && m.routes[2].ms == -1);
	CHECK_STR(m.routes[1].addr, "lomma.example:30000");
	CHECK_STR(m.route, "x:1");
	json_object_set_new(r, "my_route", json_string("x:3"));   // (dropped above: not one of them)
	Session_Parse(r, &m);
	CHECK(!m.route[0]);

	// your team's Discord channel: an answer without it leaves it, null or a link that isn't one clears it
	CHECK(!m.discord[0]);   // (the fixture's: null)
	json_object_set_new(r, "my_voice_link", json_string("discord://discord.com/channels/12/34"));
	Session_Parse(r, &m);
	CHECK_STR(m.discord, "12/34");
	json_object_del(r, "my_voice_link");
	Session_Parse(r, &m);
	CHECK_STR(m.discord, "12/34");
	json_object_set_new(r, "my_voice_link", json_string("file:///C:/Windows/System32/calc.exe"));
	Session_Parse(r, &m);
	CHECK(!m.discord[0]);
	json_object_set_new(r, "my_voice_link", json_string("discord://discord.com/channels/12/34"));
	Session_Parse(r, &m);
	json_object_set_new(r, "my_voice_link", json_null());
	Session_Parse(r, &m);
	CHECK(!m.discord[0]);

	// hostile: a server and a token that would break the connect command,
	// counts past the tables, a series' index out of range, values far out
	json_object_set_new(r, "server_host", json_string("evil.host; quit"));
	json_object_set_new(r, "my_match_token", json_string("tok\"; rcon"));
	json_object_set_new(r, "status", json_string("weird"));
	json_object_set_new(r, "bestof", json_integer(99));
	json_object_set_new(r, "my_elo_delta", json_integer(99999));
	json_object_set_new(r, "my_end_fault", json_string("opponent"));
	json_object_set_new(r, "series_format", json_string("fixed"));
	for (i = 0; i < QWL_MM_PLAYERS + 3; i++) json_array_append(players, json_array_get(players, 0));
	json_array_append_new(series, json_pack("{si ss}", "map_index", QWL_MM_SERIES + 5, "map", "far"));
	json_array_append_new(series, json_pack("{si ss}", "map_index", -1, "map", "before"));
	Session_Parse(r, &m);
	CHECK(m.server[0] == '\0' && m.token[0] == '\0');
	CHECK(m.status == QWL_SS_NONE && m.bestof == QWL_MM_SERIES && m.fixed);   // (a Game of N: played to its last map)
	json_object_set_new(r, "series_format", json_integer(1));   // (not the word: a best of)
	Session_Parse(r, &m);
	CHECK(!m.fixed);
	CHECK(m.elo_known && m.elo_delta == 1000 && m.end_fault == 3);
	CHECK(m.n_players == QWL_MM_PLAYERS && m.n_series == 2);
	json_object_set_new(r, "server_host", json_string("se1.qwleague.com"));
	json_object_set_new(r, "server_port", json_integer(70000));   // (no port past 65535)
	Session_Parse(r, &m);
	CHECK(m.server[0] == '\0');
	json_decref(r);

	// nothing it expects: every field its "none"
	r = json_object();
	Session_Parse(r, &m);
	CHECK(m.session_id == 0 && m.n_players == 0 && m.n_pool == 0 && m.n_series == 0 && m.server[0] == '\0' && !m.fixed);
	json_decref(r);
}

// READY lost to the network or a 5xx: sent again while its check is open,
// MM_READY_TRIES (3) in all; refused (a 4xx): sent once. The match is read
// at the clock's now, so its ready deadline is an hour off.
static void ReadyAgain(void)
{
	static qwl_mm_t m;
	json_t *r = Session_Fixture();
	int before;
	CHECK(r != NULL);
	if (!r) return;
	json_object_set_new(r, "id", json_integer(777001));   // (one no earlier test declined)
	json_object_set_new(r, "status", json_string("ready_check"));
	json_object_set_new(r, "ready_deadline", json_real(Num(r, "now") + 3600));
	SDL_LockMutex(qwla_mutex);
	QWLA_MMSession(r, Sys_DoubleTime());
	SDL_UnlockMutex(qwla_mutex);
	json_decref(r);
	QWL_API_Matchmaking(&m);
	CHECK(m.session_id == 777001 && m.status == QWL_SS_READY_CHECK);
	Answer("{}");
	Fake_AnswerStatus(503);
	before = Fake_Requests();
	QWL_API_MatchReady();
	Fake_Drain();
	CHECK(Fake_Requests() == before + 3);
	Fake_AnswerStatus(409);
	before = Fake_Requests();
	QWL_API_MatchReady();
	Fake_Drain();
	CHECK(Fake_Requests() == before + 1);
	Fake_Answer(NULL, 0);
}

// A heartbeat's answer (r's JSON text) as the matchmaking snapshot, at
// `got` = 1000 on the PC's clock.
static void Beat(const char *text, qwl_mm_t *out)
{
	json_t *r = json_loads(text, 0, NULL);
	CHECK(r != NULL);
	if (!r) return;
	SDL_LockMutex(qwla_mutex);
	QWLA_MMBeat(r, 1000.0);
	SDL_UnlockMutex(qwla_mutex);
	json_decref(r);
	QWL_API_Matchmaking(out);
}

// The heartbeat: a match that's over isn't held again, a search is, a new
// match is held with nothing of the last one's, the modes kept to their table.
static void Heartbeat(void)
{
	static qwl_mm_t m;
	static char many[1024];
	json_t *r = Session_Fixture();
	int i, n;
	CHECK(r != NULL);
	if (!r) return;
	json_object_set_new(r, "status", json_string("finished"));   // the fixture's match, over: off
	Session_Parse(r, &m);
	json_decref(r);
	CHECK(m.phase == QWL_MM_OFF && m.server[0]);

	Beat("{\"status\":\"matched\",\"session_id\":4242,\"modes\":[\"2on2\"]}", &m);   // (the heartbeat lagging: it's over)
	CHECK(m.phase != QWL_MM_MATCH && m.heard);
	Beat("{\"status\":\"waiting\",\"modes\":[\"1on1\",\"2on2\"],\"joined_at\":1763560090,\"now\":1763560100}", &m);
	CHECK(m.phase == QWL_MM_QUEUED && m.n_modes == 2 && fabs(m.searching_since - 990) < 0.5);
	CHECK_STR(m.modes[1], "2on2");
	Beat("{\"status\":\"matched\",\"session_id\":4343,\"modes\":[\"1on1\"]}", &m);
	CHECK(m.phase == QWL_MM_MATCH && m.session_id == 4343 && m.status == QWL_SS_NONE);
	CHECK(m.server[0] == '\0' && m.token[0] == '\0' && m.n_players == 0 && m.n_series == 0 && !m.clans);   // the last one's gone

	// more modes than the table: kept to it; a session id that isn't one: no match
	n = snprintf(many, sizeof(many), "{\"status\":\"waiting\",\"session_id\":\"4344\",\"modes\":[");
	for (i = 0; i < QWL_MM_MODES + 4; i++) n += snprintf(many + n, sizeof(many) - n, "%s\"m%d\"", i ? "," : "", i);
	snprintf(many + n, sizeof(many) - n, "]}");
	Beat(many, &m);
	CHECK(m.n_modes == QWL_MM_MODES && m.session_id == 4343);
}

// A frame run and its jobs: whether it asked to leave the queue.
static qbool FrameLeaves(void)
{
	int before = Fake_Requests();
	QWL_API_Frame();
	Fake_Drain();
	return Fake_Requests() > before && !strcmp(Fake_LastPath(), "/api/queue/leave");
}

// A finished match the heartbeat is still on: its queue row let go of, a
// refusal not said and asked again only at the idle pace; a match called off,
// or a search begun since, left alone.
static void LetGo(void)
{
	static const char *const over = "{\"status\":\"matched\",\"session_id\":4242,\"modes\":[\"2on2\"]}", *const mode = "1on1";
	static qwl_mm_t m;
	char said[sizeof(m.error)];
	json_t *r = Session_Fixture();
	qwl_queue_join_t j = { &mode, 1, "", false };
	CHECK(r != NULL);
	if (!r) return;
	Answer("{\"status\":\"idle\",\"session_id\":null}");
	QWL_API_Frame();   // (this account's from here: the last one's snapshot gone)
	Fake_Drain();
	qwl_test_clock += 60;

	json_object_set_new(r, "status", json_string("aborted"));   // called off: its row may be your search again
	Session_Parse(r, &m);
	Beat(over, &m);
	CHECK(!FrameLeaves());

	json_object_set_new(r, "status", json_string("finished"));
	Session_Parse(r, &m);
	Beat(over, &m);
	QWL_API_QueueJoin(&j);   // a search begun after that word: the row's its now
	Fake_Drain();
	CHECK(!FrameLeaves());

	Session_Parse(r, &m);
	json_decref(r);
	Beat(over, &m);
	strlcpy(said, m.error, sizeof(said));   // (that search's refusal: on no continent)
	Fake_AnswerStatus(500);
	CHECK(FrameLeaves());
	QWL_API_Matchmaking(&m);
	CHECK(m.phase == QWL_MM_OFF);
	CHECK_STR(m.error, said);
	Beat(over, &m);
	CHECK(!FrameLeaves());   // still heard: not at once again...
	Beat("{\"status\":\"idle\"}", &m);
	qwl_test_clock += 60;
	CHECK(!FrameLeaves());   // (not heard any more; and the frame's other polls, due by now, out of the way)
	Beat(over, &m);
	CHECK(FrameLeaves());    // ...later
	Fake_Answer(NULL, 0);
}

// Your profile's change as the whole of it: the rest as it stands, none of it
// cleared; not made when any of it isn't known.
static void ProfileBody(void)
{
	static const char *me = "{\"username\":\"p\",\"country\":\"SE\",\"bio\":\"hall\\u00e5 \\\"du\\\"\",\"twitch\":null,"
	                        "\"qw_wiki\":\"https://www.quakeworld.nu/wiki/P\",\"ingame_nick\":\"old\",\"email\":\"x\"}";
	char *body = QWLA_ProfileBody(me, "{\"ingame_nick\":\"new\"}");
	json_t *o = body ? json_loads(body, 0, NULL) : NULL;
	CHECK(o != NULL);
	if (o) {
		CHECK(json_object_size(o) == 5);
		CHECK_STR(json_string_value(json_object_get(o, "ingame_nick")), "new");
		CHECK_STR(json_string_value(json_object_get(o, "country")), "SE");
		CHECK_STR(json_string_value(json_object_get(o, "bio")), "hall\xc3\xa5 \"du\"");
		CHECK(json_is_null(json_object_get(o, "twitch")));
		CHECK_STR(json_string_value(json_object_get(o, "qw_wiki")), "https://www.quakeworld.nu/wiki/P");
		json_decref(o);
	}
	free(body);
	body = QWLA_ProfileBody(me, "{\"ingame_nick\":null}");   // (the name cleared: sent as null)
	CHECK(body && strstr(body, "\"ingame_nick\":null"));
	free(body);
	CHECK(!QWLA_ProfileBody("{\"username\":\"p\",\"country\":\"SE\"}", "{\"ingame_nick\":\"new\"}"));
	CHECK(!QWLA_ProfileBody("[]", "{}") && !QWLA_ProfileBody("nope", "{}") && !QWLA_ProfileBody(me, "nope"));
}

static void Ready_Done(void) {}

// A change's `ready`: its body replaced, or why it isn't sent.
static long Ready_Test(qwla_act_t *a, qwla_buf_t *buf, char *err, size_t errn)
{
	long status = QWLA_Request("GET", "/api/me", NULL, true, buf, NULL, err, errn);
	if (status != 200) return status;
	free(a->body);
	a->body = strdup(buf->buf);
	return a->body ? 200 : -1;
}

// A queue whose changes are made ready first: sent with what was read; what
// was read refused, never sent, and said.
static void ActReady(void)
{
	static qwla_actq_t q = { .done = Ready_Done, .ready = Ready_Test };
	int requests = Fake_Requests();
	Answer("{\"read\":1}");
	CHECK(QWLA_Act(&q, "POST", "/api/me/profile", strdup("{}")));
	Fake_Drain();
	CHECK(Fake_Requests() == requests + 2);
	CHECK_STR(Fake_LastPath(), "/api/me/profile");
	CHECK_STR(Fake_LastBody(), "{\"read\":1}");
	CHECK(!QWLA_ActOutcome(&q).busy && !QWLA_ActOutcome(&q).error_gen);
	Fake_AnswerStatus(503);
	CHECK(QWLA_Act(&q, "POST", "/api/me/profile", strdup("{}")));
	Fake_Drain();
	CHECK(Fake_Requests() == requests + 3);
	CHECK_STR(Fake_LastPath(), "/api/me");
	CHECK(!QWLA_ActOutcome(&q).busy && QWLA_ActOutcome(&q).error_gen == 1);
	Fake_Answer(NULL, 0);
}

// Saving a clip: refused before it's sent when it can't be, one at a time,
// the server's word kept (its own on a 404), the clips fetched again once saved.
static void ClipSave(void)
{
	static qwl_clips_t clips;
	static char longer[QWL_CLIP_TITLE + 8];
	qwl_clip_new_t c = { 9, 30, 42, "Player 1", "  dm3 - Player 1  ", true, false };
	qwl_clip_new_t bad;
	qwl_clipsave_t s;
	json_t *body;
	int requests = Fake_Requests();

	bad = c; bad.title = "   ";
	CHECK(!QWL_API_ClipSave(&bad));
	memset(longer, 'x', QWL_CLIP_TITLE + 1);
	bad = c; bad.title = longer;
	CHECK(!QWL_API_ClipSave(&bad));
	bad = c; bad.perspective = "";
	CHECK(!QWL_API_ClipSave(&bad));
	bad = c; bad.end_s = bad.start_s;
	CHECK(!QWL_API_ClipSave(&bad));
	bad = c; bad.match_id = 0;
	CHECK(!QWL_API_ClipSave(&bad));
	Fake_Drain();
	CHECK(Fake_Requests() == requests);
	CHECK(QWL_API_ClipSaved().state == QWL_CLIPSAVE_IDLE);

	// saved: BUSY till the answer (a second one refused meanwhile), then SAVED, its id
	GET(QWL_API_Clips(NULL, "new", "", &clips));
	Answer("{\"id\":42,\"title\":\"dm3 - Player 1\",\"created_at\":1,\"is_public\":true,\"show_overlay\":false}");
	Fake_AnswerStatus(201);
	CHECK(QWL_API_ClipSave(&c));
	CHECK(QWL_API_ClipSaved().state == QWL_CLIPSAVE_BUSY);
	CHECK(!QWL_API_ClipSave(&c));
	requests = Fake_Requests();
	Fake_Drain();
	s = QWL_API_ClipSaved();
	CHECK(s.state == QWL_CLIPSAVE_SAVED && s.clip_id == 42);
	body = json_loads(Fake_LastBody(), 0, NULL);
	CHECK(body && QWLA_JInt(body, "match_id") == 9 && QWLA_JInt(body, "start_seconds") == 30 && QWLA_JInt(body, "end_seconds") == 42);
	CHECK(body && json_is_true(json_object_get(body, "is_public")) && json_is_false(json_object_get(body, "show_overlay")));
	CHECK_STR(body ? json_string_value(json_object_get(body, "title")) : "", "dm3 - Player 1");
	CHECK_STR(body ? json_string_value(json_object_get(body, "perspective")) : "", "Player 1");
	if (body) json_decref(body);
	Fake_Answer(NULL, 0);
	QWL_API_Clips(NULL, "new", "", &clips);   // (the feed: fetched again, not yet: its last fetch was just now, QWLA_FLOOR)
	Fake_Drain();
	CHECK(Fake_Requests() == requests + 1);
	{
		double until = Sys_DoubleTime() + 2;
		while (Fake_Requests() <= requests + 1 && Sys_DoubleTime() < until) {   // (...once it's past)
			QWL_API_Clips(NULL, "new", "", &clips);
			Fake_Drain();
			SDL_Delay(5);
		}
	}
	CHECK(Fake_Requests() > requests + 1);

	// the server's word on a duplicate, ours on a 404, an answer without an id a failure
	Answer("{\"detail\":\"clip already saved as \\\"x\\\" (id 3)\"}");
	Fake_AnswerStatus(409);
	CHECK(QWL_API_ClipSave(&c));
	Fake_Drain();
	s = QWL_API_ClipSaved();
	CHECK(s.state == QWL_CLIPSAVE_FAILED && s.msg[0]);   // (QWLA_Error's words: the fake's are the status)
	Answer("{\"detail\":\"match not found\"}");
	Fake_AnswerStatus(404);
	CHECK(QWL_API_ClipSave(&c));
	Fake_Drain();
	s = QWL_API_ClipSaved();
	CHECK(s.state == QWL_CLIPSAVE_FAILED && strstr(s.msg, "ranked and series") != NULL);
	Answer("{}");
	Fake_AnswerStatus(201);   // (no id: not taken as saved)
	CHECK(QWL_API_ClipSave(&c));
	Fake_Drain();
	CHECK(QWL_API_ClipSaved().state == QWL_CLIPSAVE_FAILED);
	QWL_API_ClipSaveClear();
	CHECK(QWL_API_ClipSaved().state == QWL_CLIPSAVE_IDLE);

	// another account: nothing of the last one's
	Answer("{\"id\":43}");
	Fake_AnswerStatus(201);
	CHECK(QWL_API_ClipSave(&c));
	SDL_LockMutex(qwla_mutex);
	QWLA_SessionChanged();
	SDL_UnlockMutex(qwla_mutex);
	CHECK(QWL_API_ClipSaved().state == QWL_CLIPSAVE_IDLE);
	Fake_Drain();
	CHECK(QWL_API_ClipSaved().state == QWL_CLIPSAVE_IDLE);
	Fake_Answer(NULL, 0);
}

// Four workers fetching while the main thread reads every snapshot over
// and over, and edits one, as the screen does a frame at a time.
static void Threads(void)
{
	static qwl_ladder_t a;
	static qwl_feed_t b;
	static qwl_notifs_t c;
	static qwl_tourns_t d;
	double until = Sys_DoubleTime() + 3;
	int frames = 0;
	while (Sys_DoubleTime() < until) {
		QWL_API_Ladder(frames & 1 ? "1on1" : "2on2", "eu", 0, &a);
		QWL_API_Feed("", "", -1, 0, &b);
		QWL_API_Notifs(&c);
		QWL_API_Tournaments(&d);
		if (frames % 50 == 0) QWL_API_NotifRead(c.count ? c.items[0].id : 1);
		if (frames % 200 == 0) QWL_API_RetryNow();
		frames++;
		SDL_Delay(1);
	}
	CHECK(Fake_Requests() > 4);
	CHECK(a.state == QWL_LADDER_READY && b.state == QWL_LADDER_READY);
	printf("threads: %d frames, %d requests\n", frames, Fake_Requests());
}

// A custom game's reads (fixtures written by hand: a lobby is a session's):
// the lobby whole, and what its parser drops — a map or a server whose name
// isn't [A-Za-z0-9_-] or doesn't fit, ban bits other than GL / LG, a seat it
// doesn't know (the bench); the pool, who to invite, the invites to you; an
// event's word.
static void Custom(void)
{
	static qwl_custom_t L;
	static qwl_cl_pool_t pool;
	static qwl_cl_cands_t cands;
	static qwl_cl_pends_t pends;
	qwl_cl_outcome_t o;
	int gen0;

	GET(QWL_API_Custom(&L));
	READY(L);
	CHECK(L.id == 7 && L.status == QWL_CL_OPEN && L.is_captain && L.captain_id == 11);
	CHECK_STR(L.mode, "aim");
	CHECK(L.team_size == 1 && L.playall && L.antilag && L.antilag_available && L.orb && L.session_id == 0);
	CHECK(L.map_n == 3);                                            // "../../evil" and the 36-letter name dropped
	CHECK_STR(L.maps[0], "end2");
	CHECK_STR(L.maps[1], "dmm4_3");
	CHECK_STR(L.maps[2], "end2");
	CHECK(L.bans[0] == (QWL_CL_BAN_GL | QWL_CL_BAN_LG) && L.bans[2] == L.bans[0]);   // a map listed twice: its bans both times
	CHECK(L.bans[1] == (QWL_CL_BAN_GL | QWL_CL_BAN_LG));           // 255: only GL and LG kept
	CHECK(L.server_n == 2);                                         // "se;quit" dropped
	CHECK(L.servers[0].ping == 18 && L.servers[0].antilag && L.servers[0].available);
	CHECK_STR(L.servers[1].region, "de");
	CHECK(L.servers[1].ping == -1 && !L.servers[1].available);     // null: not measured
	CHECK(L.member_n == 2 && L.members[0].seat == QWL_SEAT_TEAM1 && L.members[1].seat == QWL_SEAT_BENCH);   // "team9": the bench
	CHECK(L.invite_n == 1 && L.invites[0].id == 31);
	CHECK_STR(L.start_blocker, "Both teams need 1 player.");

	GET(QWL_API_CustomPool("aim", &pool));
	READY(pool);
	CHECK(pool.count == 4);                                         // "evil map" dropped
	CHECK_STR(pool.maps[3], "povdmm4b");
	GET(QWL_API_CustomCandidates(7, "", &cands));
	READY(cands);
	CHECK(cands.count == 2 && cands.items[0].friend_ && !cands.items[0].available && cands.items[1].available);
	CHECK_STR(cands.items[0].reason, "member");
	GET(QWL_API_CustomInvites(&pends));
	READY(pends);
	CHECK(pends.count == 2 && pends.items[0].id == 41);
	CHECK_STR(pends.items[0].from, "Echo");

	// the event stream's word: a removal kept to be said; data that isn't JSON, nothing kept
	o = QWL_API_CustomOutcome();
	gen0 = o.removed_gen;
	QWLA_CustomEvent("custom_removed", "{\"reason\":\"kicked\"}");
	o = QWL_API_CustomOutcome();
	CHECK(o.removed_gen == gen0 + 1);
	CHECK_STR(o.removed, "kicked");
	QWLA_CustomEvent("custom_removed", "not json");
	o = QWL_API_CustomOutcome();
	CHECK_STR(o.removed, "");
	QWLA_CustomEvent("custom_lobby_updated", "{}");   // (asked for again: no crash, nothing said)
	CHECK(QWL_API_CustomOutcome().removed_gen == gen0 + 2);
}

// A fixture's answer read whole from fixtures/api/<name>.json and served
// to every request from now on (Fake_Answer(NULL, 0) ends it).
static void AnswerFixture(const char *name)
{
	static char buf[65536];
	char path[512];
	FILE *f;
	size_t n = 0;
	snprintf(path, sizeof(path), "%s/%s.json", getenv("QWL_FIXTURES") ? getenv("QWL_FIXTURES") : "fixtures/api", name);
	if ((f = fopen(path, "rb"))) {
		n = fread(buf, 1, sizeof(buf) - 1, f);
		fclose(f);
	}
	CHECK(n > 0);
	Fake_Answer(buf, n);
}

// An arranged match's answer (a fixture's lobby mid-veto, as the backend's
// serializer writes it): its tournament, your place in its lobby, the veto,
// the antilag vote, the swaps — expectations read from the fixture; then a
// lobby you're not in let go, and a queued match's answer with none of it.
static void Arranged(void)
{
	static qwl_mm_t m;
	json_t *r = Fixture("session_arranged"), *swaps, *votes, *v;
	size_t i;
	int k, side_of_picker = 0;
	CHECK(r != NULL);
	if (!r) return;
	Beat("{\"status\":\"matched\",\"session_id\":1,\"modes\":[]}", &m);   // (held: the beat's match)
	Session_Parse(r, &m);
	CHECK(m.phase == QWL_MM_MATCH && m.fixture_id == QWLA_JInt(r, "tournament_fixture_id") && m.prac_id == 0);
	CHECK_STR(m.tournament, json_string_value(json_object_get(r, "tournament_name")));
	CHECK_STR(m.tslug, json_string_value(json_object_get(r, "tournament_slug")));
	CHECK_STR(m.region, json_string_value(json_object_get(r, "region")));
	CHECK(m.lobby == QWL_LOBBY_JOINED && m.status == QWL_SS_BANNING);
	CHECK(m.n_veto == (int)json_array_size(json_object_get(r, "tournament_map_pool")));
	CHECK(m.banner_id == QWLA_JInt(r, "current_banner_id") && !m.veto_ban && m.veto_deadline > 0 && m.veto_window > 0);
	v = json_array_get(json_object_get(r, "series_maps"), 0);   // the fixture's one pick: by a player of team 2
	for (k = 0; k < m.n_players; k++) if (m.players[k].user_id == QWLA_JInt(v, "picked_by_id")) side_of_picker = m.players[k].team;
	CHECK(side_of_picker == 2);
	for (k = 0; k < m.n_veto; k++) {
		qbool picked = !strcmp(m.veto[k].map, json_string_value(json_object_get(v, "map")));
		CHECK(m.veto[k].picked == (picked ? side_of_picker : 0) && !m.veto[k].banned && !m.veto[k].decider);
	}
	votes = json_object_get(r, "antilag_votes");
	CHECK(m.al_offered && m.al_open && m.al_yes == QWLA_JInt(r, "antilag_accepted") && m.al_no == QWLA_JInt(r, "antilag_declined"));
	CHECK(m.al_total == (int)json_array_size(votes));
	CHECK_STR(m.al_by, json_string_value(json_object_get(r, "antilag_proposed_by")));
	json_array_foreach(votes, i, v) {
		json_t *say = json_object_get(v, "vote");
		for (k = 0; k < m.n_players; k++)
			if (m.players[k].user_id == QWLA_JInt(v, "user_id")) CHECK(m.players[k].antilag == (json_is_null(say) ? 0 : json_is_true(say) ? 1 : -1));
	}
	json_array_foreach(json_object_get(r, "players"), i, v) CHECK(m.players[i].captain == json_is_true(json_object_get(v, "is_captain")));
	swaps = json_object_get(r, "server_swaps");   // (oldest first: the snapshot's newest first)
	CHECK(m.n_swaps == (int)json_array_size(swaps));
	v = json_array_get(swaps, json_array_size(swaps) - 1);
	CHECK(m.swaps[0].id == QWLA_JInt(v, "id") && m.swaps[0].team == QWLA_JInt(v, "proposer_team"));
	CHECK_STR(m.swaps[0].status, json_string_value(json_object_get(v, "status")));
	CHECK_STR(m.swaps[0].to, json_string_value(json_object_get(v, "to_region")));
	CHECK_STR(m.swaps[0].by, json_string_value(json_object_get(v, "proposer_username")));

	// a write's answer (/veto, /antilag-vote ...: the GET alone says your place in the lobby): still in it
	json_object_del(r, "my_lobby_state");
	Session_Parse(r, &m);
	CHECK(m.phase == QWL_MM_MATCH && m.lobby == QWL_LOBBY_JOINED);

	// its lobby left (or never joined), as the GET says: not held
	json_object_set_new(r, "my_lobby_state", json_string("can_join"));
	Session_Parse(r, &m);
	CHECK(m.phase == QWL_MM_OFF && m.lobby == QWL_LOBBY_CAN_JOIN);
	json_decref(r);

	// a queued match's answer: nothing of an arranged one's
	r = Session_Fixture();
	if (r) {
		Session_Parse(r, &m);
		CHECK(!m.fixture_id && !m.prac_id && !m.tournament[0] && !m.n_veto && !m.n_swaps && m.lobby == QWL_LOBBY_NONE);
		json_decref(r);
	}
}

// An arranged match's writes: each one's body, and what never goes (a map or
// a region that isn't one).
static void ArrangedWrites(void)
{
	json_t *b;
	int n;
	QWL_API_MatchVeto("dm3");
	Fake_Drain();
	b = json_loads(Fake_LastBody(), 0, NULL);
	CHECK_STR(b ? json_string_value(json_object_get(b, "map")) : "", "dm3");
	if (b) json_decref(b);
	QWL_API_AntilagVote(true);
	Fake_Drain();
	b = json_loads(Fake_LastBody(), 0, NULL);
	CHECK(b && json_is_true(json_object_get(b, "accept")));
	if (b) json_decref(b);
	QWL_API_SwapPropose("nl");
	Fake_Drain();
	b = json_loads(Fake_LastBody(), 0, NULL);
	CHECK_STR(b ? json_string_value(json_object_get(b, "to_region")) : "", "nl");
	if (b) json_decref(b);
	n = Fake_Requests();
	QWL_API_MatchVeto("../dm3");
	QWL_API_SwapPropose("nl\r\nX: y");
	QWL_API_SwapAnswer(0, true);
	Fake_Drain();
	CHECK(Fake_Requests() == n);
}

// Playing in a tournament: the fixtures' challenges (one to answer, one
// scheduled), your entry, the challenges to you; the changes' bodies, what
// never goes, and a refusal kept.
static void Play(void)
{
	static qwl_tfixes_t fx;
	static qwl_tmine_t mine;
	static qwl_tinbox_t inbox;
	json_t *r = Fixture("fixtures_play"), *items, *b;
	qwl_outcome_t o;
	int i, n;
	CHECK(r != NULL);
	if (!r) return;
	items = json_object_get(r, "items");
	AnswerFixture("fixtures_play");
	GET(QWL_API_TFixtures("play", &fx));
	Fake_Answer(NULL, 0);
	READY(fx);
	CHECK(fx.count == (int)json_array_size(items));
	for (i = 0; i < fx.count; i++) {
		json_t *f = json_array_get(items, i), *c = json_object_get(f, "challenge");
		CHECK(fx.items[i].challenge.id == (json_is_object(c) ? QWLA_JInt(c, "id") : 0));
		if (!json_is_object(c)) continue;
		CHECK(fx.items[i].challenge.team == QWLA_JInt(c, "initiator_team_id"));
		CHECK(fx.items[i].challenge.accepted == !strcmp(json_string_value(json_object_get(c, "status")), "accepted"));
		CHECK(fx.items[i].challenge.kickoff == json_number_value(json_object_get(c, "scheduled_at")));
	}
	CHECK_STR(fx.items[0].session_status, json_string_value(json_object_get(json_array_get(items, 0), "session_status")));
	json_decref(r);

	GET(QWL_API_TMine("play", &mine));
	READY(mine);
	r = Fixture("tourn_mine");
	CHECK(r && mine.team_id == QWLA_JInt(json_object_get(r, "team"), "id") && mine.team_id > 0);
	CHECK_STR(mine.role, r ? json_string_value(json_object_get(r, "role")) : "");
	if (r) json_decref(r);

	GET(QWL_API_TChallenges(&inbox));
	READY(inbox);
	CHECK(inbox.count == Len("challenges_mine", "items", QWL_TINBOX_MAX) && inbox.count > 0);
	r = Fixture("challenges_mine");
	if (r) {
		json_t *e = json_array_get(json_object_get(r, "items"), 0), *clan;
		CHECK(inbox.items[0].id == QWLA_JInt(e, "id") && inbox.items[0].fixture_id == QWLA_JInt(e, "fixture_id"));
		CHECK_STR(inbox.items[0].tslug, json_string_value(json_object_get(json_object_get(e, "tournament"), "slug")));
		CHECK_STR(inbox.items[0].by, json_string_value(json_object_get(json_object_get(e, "initiator"), "username")));
		clan = json_object_get(json_object_get(json_object_get(e, "initiator"), "team"), "clan");
		CHECK_STR(inbox.items[0].from, json_string_value(json_object_get(clan, "name")));
		json_decref(r);
	}

	// the changes: their bodies; what never goes
	Answer("{\"ok\":true}");
	QWL_API_TChallenge("play", 4, 1800000000.0);
	Fake_Drain();
	b = json_loads(Fake_LastBody(), 0, NULL);
	CHECK(b && QWLA_JInt(b, "scheduled_at") == 1800000000);
	if (b) json_decref(b);
	QWL_API_TChallengeCancel("play", 3, 2, "  can't make it  ");
	Fake_Drain();
	b = json_loads(Fake_LastBody(), 0, NULL);
	CHECK_STR(b ? json_string_value(json_object_get(b, "reason")) : "", "can't make it");
	if (b) json_decref(b);
	n = Fake_Requests();
	o = QWL_API_TOutcome();
	QWL_API_TChallenge("play", 4, NAN);
	QWL_API_TChallenge("play", 0, 1800000000.0);
	QWL_API_TChallengeCancel("play", 3, 2, "   ");
	QWL_API_TChallengeAnswer("play", 3, 0, true);
	Fake_Drain();
	CHECK(Fake_Requests() == n);
	{   // (a bad kickoff or fixture, a reason with no words: refused, said; a challenge id that isn't one: nothing)
		int was = o.error_gen;
		o = QWL_API_TOutcome();
		CHECK(o.busy == 0 && o.error[0] && o.error_gen == was + 3);
	}

	// refused: why kept, its count moved
	Answer("{\"detail\":\"This fixture already has an open challenge.\"}");
	Fake_AnswerStatus(409);
	QWL_API_TChallengeAnswer("play", 2, 1, true);
	Fake_Drain();
	{
		qwl_outcome_t now = QWL_API_TOutcome();
		CHECK(now.error_gen == o.error_gen + 1 && now.busy == 0);
		CHECK(now.error[0] != '\0');   // (QWLA_Error's words: the fake's are the status)
	}
	Fake_Answer(NULL, 0);
}

// A clan's page: its games (official, pracs: told from its side), what it
// has coming, its invites out, your clans, the prac between two and its map
// options, each against the fixture; the changes' bodies, and what never goes.
static void ClanTabs(void)
{
	static qwl_cgames_t g, pr;
	static qwl_cupcoming_t up;
	static qwl_cinvites_t inv;
	static qwl_myclans_t mine;
	static qwl_pracstate_t ps;
	static qwl_pracmaps_t pm;
	qwl_prac_ask_t ask;
	json_t *r, *e, *b;
	int i, n;

	GET(QWL_API_ClanGames(21, QWL_CGAMES_OFFICIAL, 20, &g));
	READY(g);
	r = Fixture("clan_games");
	CHECK(r && g.count == (int)json_array_size(json_object_get(r, "items")) && g.count > 0 && g.total == QWLA_JInt(r, "total"));
	for (i = 0; r && i < g.count; i++) {
		const char *res;
		e = json_array_get(json_object_get(r, "items"), i);
		res = json_string_value(json_object_get(e, "result"));
		CHECK(g.items[i].fixture_id == QWLA_JInt(e, "fixture_id") && g.items[i].map_wins == QWLA_JInt(e, "map_wins"));
		CHECK(g.items[i].result == (!res ? 0 : !strcmp(res, "win") ? 1 : -1));
		CHECK(QwBytesAre(g.items[i].foe.team, json_string_value(json_object_get(json_object_get(e, "opponent"), "team"))));
	}
	if (r) json_decref(r);

	GET(QWL_API_ClanGames(5, QWL_CGAMES_PRAC, 20, &pr));
	READY(pr);
	r = Fixture("clan_pracs");
	e = r ? json_array_get(json_object_get(r, "items"), 0) : NULL;
	CHECK(e && pr.count > 0 && pr.items[0].prac_id == QWLA_JInt(e, "prac_id") && pr.items[0].when == json_number_value(json_object_get(e, "scheduled_at")));
	if (r) json_decref(r);

	GET(QWL_API_ClanUpcoming(21, &up));
	READY(up);
	r = Fixture("clan_upcoming");
	e = r ? json_array_get(json_object_get(r, "items"), 0) : NULL;
	CHECK(e && up.count == (int)json_array_size(json_object_get(r, "items")) && up.count > 0);
	CHECK(e && up.items[0].prac == !strcmp(json_string_value(json_object_get(e, "type")), "prac"));
	CHECK(e && up.items[0].challenge_id == QWLA_JInt(e, "challenge_id") && up.items[0].kickoff == json_number_value(json_object_get(e, "scheduled_at")));
	if (r) json_decref(r);

	GET(QWL_API_ClanInvites(21, &inv));
	READY(inv);
	CHECK(inv.count == 3 && inv.items[0].status == QWL_CINV_PENDING && inv.items[1].status == QWL_CINV_APPROVAL && inv.items[2].status == QWL_CINV_REFUSED);
	CHECK(inv.items[1].avatar[0] == '\0');   // (null: none)

	GET(QWL_API_MyClans(&mine));
	READY(mine);
	r = Fixture("clans_mine");
	CHECK(r && mine.mode[0].id == QWLA_JInt(json_object_get(json_array_get(json_object_get(r, "memberships"), 0), "clan"), "id"));
	CHECK(mine.mode[0].captain && mine.mode[1].id == 77 && !mine.mode[1].captain);
	if (r) json_decref(r);

	GET(QWL_API_PracState(21, &ps));
	READY(ps);
	CHECK(ps.status == QWL_PRAC_PENDING && ps.id == 88 && ps.from == 77 && ps.fixed && ps.bestof == 3 && ps.n_pool == 5 && !ps.can_challenge);
	CHECK_STR(ps.region, "eu");

	GET(QWL_API_PracMaps(21, &pm));
	READY(pm);
	CHECK(pm.n_maps == 10 && pm.n_presets == 2 && pm.n_default == 5 && pm.presets[1].n == 3);
	CHECK_STR(pm.presets[1].label, "4on4 X");

	// the changes: their bodies; what never goes
	Answer("{\"ok\":true}");
	QWL_API_ClanInvite(21, "  Player 4  ");
	Fake_Drain();
	b = json_loads(Fake_LastBody(), 0, NULL);
	CHECK_STR(b ? json_string_value(json_object_get(b, "username")) : "", "Player 4");
	if (b) json_decref(b);
	QWL_API_ClanKick(21, 412);
	Fake_Drain();
	b = json_loads(Fake_LastBody(), 0, NULL);
	CHECK(b && QWLA_JInt(b, "user_id") == 412);
	if (b) json_decref(b);
	memset(&ask, 0, sizeof(ask));
	ask.bestof = 3;
	ask.fixed = true;
	strlcpy(ask.region, "eu", sizeof(ask.region));
	ask.kickoff = 1800000000.0;
	ask.n_pool = 3;
	strlcpy(ask.pool[0], "dm2", QWL_MAP_NAME);
	strlcpy(ask.pool[1], "dm3", QWL_MAP_NAME);
	strlcpy(ask.pool[2], "e1m2", QWL_MAP_NAME);
	QWL_API_PracChallenge(21, &ask);
	Fake_Drain();
	b = json_loads(Fake_LastBody(), 0, NULL);
	CHECK(b && QWLA_JInt(b, "bestof") == 3 && QWLA_JInt(b, "scheduled_at") == 1800000000 && json_array_size(json_object_get(b, "map_pool")) == 3);
	CHECK_STR(b ? json_string_value(json_object_get(b, "series_format")) : "", "fixed");
	if (b) json_decref(b);
	QWL_API_PracCancel(88, " both short ");
	Fake_Drain();
	b = json_loads(Fake_LastBody(), 0, NULL);
	CHECK_STR(b ? json_string_value(json_object_get(b, "reason")) : "", "both short");
	if (b) json_decref(b);

	n = Fake_Requests();
	QWL_API_ClanInvite(21, "   ");
	QWL_API_ClanKick(0, 412);
	QWL_API_ClanKick(21, 0);
	QWL_API_PracCancel(88, "");
	ask.bestof = 4;
	QWL_API_PracChallenge(21, &ask);
	ask.bestof = 5;   // (three maps: fewer than the series plays)
	QWL_API_PracChallenge(21, &ask);
	ask.bestof = 3;
	strlcpy(ask.pool[1], "../dm3", QWL_MAP_NAME);
	QWL_API_PracChallenge(21, &ask);
	strlcpy(ask.pool[1], "dm3", QWL_MAP_NAME);
	ask.kickoff = NAN;
	QWL_API_PracChallenge(21, &ask);
	strlcpy(ask.region, "eu\r\nX", sizeof(ask.region));
	ask.kickoff = 1800000000.0;
	QWL_API_PracChallenge(21, &ask);
	Fake_Drain();
	CHECK(Fake_Requests() == n);
	Fake_Answer(NULL, 0);
}

// Statistics: a ladder's board and a tournament's, read as their answers
// hold them; what's asked of the server (the sort, the page, the season, the
// division); a figure there's none of told from a nought; who leads.
static void PlayerStats(void)
{
	static const qwl_stats_of_t ladder = { "4on4", "na", 0, NULL, 0 }, past = { "4on4", "na", 3, NULL, 0 };
	static const qwl_stats_of_t tourn = { NULL, NULL, 0, "cup", 7 };
	static const qwl_stat_sort_t eff = { QWL_ST_EFF, false }, rank = { QWL_ST_RANK, true };
	static const char none[] = "{\"items\":[],\"total\":0,\"min_maps\":5}";
	static const char odd[] = "{\"items\":[{\"username\":\"a\",\"kd\":\"x\",\"control\":[],\"items\":{\"ra\":0.0,\"ya\":null}},7],\"total\":-4}";
	static const char other[] = "{\"detail\":\"no\"}";
	static qwl_pstats_t s;
	static qwl_pleader_t lead;
	json_t *r = Fixture("stats_players"), *e = json_array_get(json_object_get(r, "items"), 0);
	GET(QWL_API_PlayerStats(&ladder, eff, 0, &s));
	READY(s);
	CHECK_STR(Fake_LastPath(), "/api/stats/players?mode=4on4&region=na&sort=efficiency&order=desc&limit=50&offset=0");
	CHECK(s.count == Len("stats_players", "items", QWL_PSTATS_PAGE) && s.count > 0);
	CHECK(s.total == QWLA_JInt(r, "total") && s.min_maps == QWLA_JInt(r, "min_maps"));
	CHECK_STR(s.rows[0].name, json_string_value(json_object_get(e, "username")));
	CHECK(s.rows[0].v[QWL_ST_EFF] == QWLA_JNum(e, "efficiency", -1) && s.rows[0].v[QWL_ST_KD] == QWLA_JNum(e, "kd", -1));
	CHECK(s.rows[0].v[QWL_ST_LG_KILLS] == QWLA_JNum(json_object_get(json_object_get(e, "control"), "lg"), "enemy_kills", -1));
	CHECK(s.rows[0].v[QWL_ST_RING] == QWLA_JNum(json_object_get(e, "items"), "ring", -1));
	CHECK(s.rows[0].v[QWL_ST_RANK] == QWL_STAT_NONE && !s.rows[0].team[0]);   // (the fixture's first: unranked)
	json_decref(r);

	GET(QWL_API_PlayerStats(&past, rank, 2, &s));
	CHECK_STR(Fake_LastPath(), "/api/stats/players?mode=4on4&region=na&season_id=3&sort=rank&order=asc&limit=50&offset=100");
	GET(QWL_API_PlayerStats(&tourn, rank, 0, &s));   // (no ranks in one: by efficiency)
	READY(s);
	CHECK_STR(Fake_LastPath(), "/api/tournaments/cup/leaderboard?division_id=7&sort=efficiency&order=asc&limit=50&offset=0");
	CHECK_STR(s.rows[0].team, First("tourn_stats", "items", "team_name"));
	GET(QWL_API_StatLeader(&tourn, QWL_ST_QUAD, &lead));
	READY(lead);
	CHECK_STR(Fake_LastPath(), "/api/tournaments/cup/leaderboard?division_id=7&sort=item_quad&order=desc&limit=1&offset=0");
	CHECK(lead.count == 1);
	CHECK_STR(lead.who.name, First("tourn_stats", "items", "username"));

	Answer(none);
	GET(QWL_API_PlayerStats(&ladder, eff, 1, &s));
	READY(s);
	CHECK(!s.count && !s.total && s.min_maps == 5);
	GET(QWL_API_StatLeader(&ladder, QWL_ST_KD, &lead));
	READY(lead);
	CHECK(!lead.count);
	Answer(odd);
	GET(QWL_API_PlayerStats(&ladder, eff, 2, &s));
	READY(s);
	CHECK(s.count == 2 && s.total == 2);   // (a row that isn't one: nameless, no figures)
	CHECK(s.rows[0].v[QWL_ST_RA] == 0 && s.rows[0].v[QWL_ST_YA] == QWL_STAT_NONE);
	CHECK(s.rows[0].v[QWL_ST_KD] == QWL_STAT_NONE && s.rows[0].v[QWL_ST_RL_TAKEN] == QWL_STAT_NONE);
	Answer(other);
	GET(QWL_API_PlayerStats(&ladder, eff, 3, &s));
	CHECK(s.state == QWL_LADDER_FAILED);
	GET(QWL_API_StatLeader(&ladder, QWL_ST_FRAGS, &lead));
	CHECK(lead.state == QWL_LADDER_FAILED);
	{   // a slug escaped long: its path asked for whole; past what the cache holds, refused, never cut short
		char slug[64], *at;
		int asked;
		qwl_stats_of_t big = { NULL, NULL, 0, NULL, 99999 };
		memset(slug, '!', 40);
		slug[40] = '\0';
		big.slug = slug;
		GET(QWL_API_PlayerStats(&big, eff, 9999, &s));
		at = strstr(Fake_LastPath(), "/leaderboard?");
		CHECK(at && !strcmp(at, "/leaderboard?division_id=99999&sort=efficiency&order=desc&limit=50&offset=499950"));
		memset(slug, '!', sizeof(slug) - 1);
		slug[sizeof(slug) - 1] = '\0';
		asked = Fake_Requests();
		GET(QWL_API_PlayerStats(&big, eff, 9999, &s));
		CHECK(s.state == QWL_LADDER_FAILED && s.error[0]);
		GET(QWL_API_StatLeader(&big, QWL_ST_KD, &lead));
		CHECK(lead.state == QWL_LADDER_FAILED && Fake_Requests() == asked);   // (nothing asked)
	}
	Fake_Answer(NULL, 0);
}

int main(int argc, char **argv)
{
	qbool threads = argc > 1 && !strcmp(argv[1], "threads");
	Fake_Start(threads ? 4 : 0);
	if (threads) Threads();
	else {
		Lists();
		Player();
		CareerHostile();
		TrophyHostile();
		TFixRounds();
		LongSlug();
		Placement();
		Events();
		Rules();
		JsonRules();
		PingTargets();
		Me();
		Chat();
		Room();
		Comments();
		Custom();
		ClipSave();
		Session();
		Arranged();
		ArrangedWrites();
		Play();
		ClanTabs();
		PlayerStats();
		Heartbeat();
		LetGo();
		ProfileBody();
		ActReady();
		ReadyAgain();
		VoiceTicket();
	}
	return QWL_TEST_END();
}

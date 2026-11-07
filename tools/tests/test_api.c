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

#include <SDL_timer.h>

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

	GET(QWL_API_Feed("", "", 0, &feed));
	READY(feed);
	CHECK(feed.count == Len("matches", "items", QWL_FEED_MAX) && feed.count > 0);

	GET(QWL_API_Seasons(&seasons));
	READY(seasons);
	CHECK(seasons.count == Len("seasons", "items", QWL_SEASONS_MAX));

	GET(QWL_API_Clans("4on4", &clans));
	READY(clans);
	CHECK(clans.count == Len("clans", "items", QWL_CLANS_MAX) && clans.count > 0);

	GET(QWL_API_Clips(NULL, "new", "", &clips));   // (NULL: the site's, not a player's)
	READY(clips);
	CHECK(clips.count == Len("clips", "items", QWL_CLIPS_MAX));

	GET(QWL_API_Tournaments(&tourns));
	READY(tourns);
	CHECK(tourns.count == Len("tournaments", "items", QWL_TOURN_MAX));

	GET(QWL_API_Upcoming(&up));
	READY(up);
	CHECK(up.count == Len("upcoming", "items", QWL_UP_MAX));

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
	GET(QWL_API_Career(who, "1on1", 0, &career));
	READY(career);
	GET(QWL_API_Achievements(who, &achs));
	READY(achs);
	CHECK(achs.count == Len("achievements", "items", QWL_ACH_MAX));
	GET(QWL_API_Relics(who, &relics));
	READY(relics);
	CHECK(relics.count == Len("relics", "items", QWL_RELICS_MAX));
	GET(QWL_API_ProfileSeasonMatches(who, 5, &pm));
	READY(pm);
	CHECK(pm.count == Len("user_matches", "items", QWL_SEASON_MATCHES));
}

static void Events(void)
{
	static qwl_matchrep_t rep;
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
	GET(QWL_API_Tournament("t", &td));
	READY(td);
	CHECK(td.div_count == Len("tournament", "divisions", QWL_TDIV_MAX));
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
	GET(QWL_API_ClanDetail("4on4", "c", &clan));
	READY(clan);
	GET(QWL_API_Season(&season));
	READY(season);
	GET(QWL_API_SeasonMaps(&smaps));
	READY(smaps);
	GET(QWL_API_QueueStats(&qs));
	READY(qs);
	GET(QWL_API_SystemMessage(&sys));
	READY(sys);
	CHECK(sys.text[0] == '\0');   // (none up: the fixture's message is null)
}

// The hand-written answers (fixtures a session would get) and the rules the
// parsers enforce on what they read.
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
	CHECK(lives.items[1].fixed && lives.items[1].tournament);
	CHECK_STR(lives.items[1].clan[0].name, "One");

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

	// a cut answer: refused (FAILED), never half a snapshot
	{
		static const char cut[] = "{\"items\":[{\"id\":1,\"mode\":\"1o";
		Fake_Answer(cut, sizeof(cut) - 1);
	}
	GET(QWL_API_Feed("1on1", "", 0, &feed));
	CHECK(feed.state == QWL_LADDER_FAILED);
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
		QWL_API_Feed("", "", 0, &b);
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

int main(int argc, char **argv)
{
	qbool threads = argc > 1 && !strcmp(argv[1], "threads");
	Fake_Start(threads ? 4 : 0);
	if (threads) Threads();
	else {
		Lists();
		Player();
		Events();
		Rules();
	}
	return QWL_TEST_END();
}

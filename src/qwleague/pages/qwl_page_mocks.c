/*
QWLeague screen — the pages' examples (dev; qwl_page_mocks.h): made-up games
on now, matches and scheduled games, each page putting them in behind its own
switch (qwl_mock_live, qwl_mock_feed, qwl_mock_schedule).
*/

#include "qwl_page_mocks.h"

// ---------------------------------------------------------------------------
// ACTIVE GAMES (qwl_mock_live)

// A side of an example: its players, their frags on the live map drifting,
// on each map already played a figure (the map's winners ahead); then each
// played map's totals (the maps' winners set first).
static void Ac_MockTeam(qwl_live_t *g, int team, const char *const *names, int n, int base_frags)
{
	static const char *avatars[] = { "avatar-113", "avatar-7", "", "avatar-42" };
	int i, k;
	for (i = 0; i < n && g->player_count < QWL_FEED_PLAYERS; i++) {
		qwl_live_player_t *p = &g->players[g->player_count++];
		strlcpy(p->username, names[i], sizeof(p->username));
		strlcpy(p->avatar, avatars[i % 4], sizeof(p->avatar));
		p->team = team;
		p->elo = 1520 + (i * 173 + team * 61) % 380;
		p->frags = base_frags - i * 3 + (int)(4 * sin(UI_AnimTime() * 0.3 + i + team));
		for (k = 0; k < QWL_FEED_MAPS; k++) {
			p->map_frags[k] = k < g->map_count && g->map_winner[k] ? base_frags - i * 3 + k * 2 + (g->map_winner[k] == team ? 6 : 0) : -1;
			if (p->map_frags[k] >= 0) g->map_score[k][team - 1] += p->map_frags[k];
		}
	}
}

int Mock_Live(qwl_live_t *out, int cap)
{
	static const char *a4[] = { "Javve", "Milton", "wimpeeh", "sae" }, *b4[] = { "razor", "ParadokS", "Grisling", "Zero" };
	static const char *a1[] = { "eQu" }, *b1[] = { "bernkaoch" }, *a2[] = { "Splash", "Kream" }, *b2[] = { "Ake", "Dirtbox" };
	double now = (double)time(NULL);
	static const char *seven[] = { "dm4", "dm6", "ztndm3", "aerowalk", "bravado", "dm2", "schloss" };
	qwl_live_t *g;
	int k;
	if (cap < 4) return 0;
	g = &out[0];
	memset(g, 0, sizeof(*g));
	g->id = -1; strlcpy(g->mode, "4ON4", sizeof(g->mode)); strlcpy(g->region, "eu", sizeof(g->region));
	g->started = now - 31 * 60; g->bestof = 3; g->score[0] = 1; g->score[1] = 0; g->map_index = 1;
	g->map_count = 3; strlcpy(g->maps[0], "dm3", sizeof(g->maps[0])); strlcpy(g->maps[1], "dm2", sizeof(g->maps[0])); strlcpy(g->maps[2], "e1m2", sizeof(g->maps[0]));
	g->map_winner[0] = 1; strlcpy(g->map, "dm2", sizeof(g->map)); strlcpy(g->status, "7 MIN LEFT", sizeof(g->status));
	g->tournament = g->clans = true; strlcpy(g->event, "QWLEAGUE SEASON 2", sizeof(g->event));
	strlcpy(g->stage, "DIVISION 1 - SEMIFINAL", sizeof(g->stage));
	strlcpy(g->clan[0].name, "Black Book", 40); strlcpy(g->clan[0].tag, "\x10" "BOOK" "\x11", 16);   // (QW tags, two-tone kits: RECENT's)
	g->clan[0].topcolor = 4; g->clan[0].bottomcolor = 12;
	strlcpy(g->clan[1].name, "Slackers", 40); strlcpy(g->clan[1].tag, "\xd3\xd2" ".", 16);
	g->clan[1].topcolor = 13; g->clan[1].bottomcolor = 3;
	strlcpy(g->qtv, "1@se.qwleague.com:28000", sizeof(g->qtv));
	Ac_MockTeam(g, 1, a4, 4, 31);
	Ac_MockTeam(g, 2, b4, 4, 27);

	g = &out[1];
	memset(g, 0, sizeof(*g));
	g->id = -2; strlcpy(g->mode, "1ON1", sizeof(g->mode)); strlcpy(g->region, "eu", sizeof(g->region));
	g->started = now - 4 * 60; g->bestof = 3; g->map_index = 0; g->map_count = 1;
	strlcpy(g->maps[0], "aerowalk", sizeof(g->maps[0])); strlcpy(g->map, "aerowalk", sizeof(g->map)); strlcpy(g->status, "4 MIN LEFT", sizeof(g->status));
	Ac_MockTeam(g, 1, a1, 1, 14);
	Ac_MockTeam(g, 2, b1, 1, 11);

	g = &out[2];
	memset(g, 0, sizeof(*g));
	g->id = -3; strlcpy(g->mode, "2ON2", sizeof(g->mode)); strlcpy(g->region, "eu", sizeof(g->region));
	g->started = now - 17 * 60; g->bestof = 3; g->score[0] = 1; g->score[1] = 1; g->map_index = 2; g->map_count = 3;
	strlcpy(g->maps[0], "dm4", sizeof(g->maps[0])); strlcpy(g->maps[1], "dm6", sizeof(g->maps[0])); strlcpy(g->maps[2], "ztndm3", sizeof(g->maps[0]));
	g->map_winner[0] = 2; g->map_winner[1] = 1; strlcpy(g->map, "ztndm3", sizeof(g->map)); strlcpy(g->status, "2 MIN LEFT", sizeof(g->status));
	Ac_MockTeam(g, 1, a2, 2, 22);
	Ac_MockTeam(g, 2, b2, 2, 24);

	// a best of 7 on its sixth map: more maps than a row shows (its reel)
	g = &out[3];
	memset(g, 0, sizeof(*g));
	g->id = -4; strlcpy(g->mode, "2ON2", sizeof(g->mode)); strlcpy(g->region, "eu", sizeof(g->region));
	g->started = now - 71 * 60; g->bestof = 7; g->score[0] = 3; g->score[1] = 2; g->map_index = 5; g->map_count = 7;
	for (k = 0; k < g->map_count; k++) {
		strlcpy(g->maps[k], seven[k], sizeof(g->maps[0]));
		if (k < g->map_index) g->map_winner[k] = k % 2 ? 2 : 1;   // (3 - 2 to the first side)
	}
	strlcpy(g->map, seven[5], sizeof(g->map)); strlcpy(g->status, "9 MIN LEFT", sizeof(g->status));
	Ac_MockTeam(g, 1, b2, 2, 19);
	Ac_MockTeam(g, 2, a2, 2, 17);
	return 4;
}

// ---------------------------------------------------------------------------
// RECENT GAMES (qwl_mock_feed): one of every format, so each can be seen

static void Rc_MockSide(qwl_feed_item_t *m, int k, const char *map, int t1, int t2, const char *const *names, int per_side)
{
	qwl_feed_map_t *mp = &m->maps[k];
	int i;
	strlcpy(mp->map, map, sizeof(mp->map));
	mp->t1 = t1;
	mp->t2 = t2;
	mp->winner_team = t1 > t2 ? 1 : 2;
	mp->player_count = 0;
	for (i = 0; i < 2 * per_side; i++) {
		qwl_feed_line_t *p = &mp->players[mp->player_count++];
		strlcpy(p->name, names[i], sizeof(p->name));
		strlcpy(p->username, names[i], sizeof(p->username));
		p->team = i < per_side ? 1 : 2;
		p->frags = (i < per_side ? t1 : t2) / per_side + (i % per_side == 0 ? 3 : -1);
	}
}

// The series' players: their portraits, their points moved by the result,
// how they played (QWL ratings, spread as real ones are).
static void Rc_MockPlayers(qwl_feed_item_t *m, const char *const *names, int per_side)
{
	static const char *avatars[] = { "avatar-113", "avatar-7", "avatar-42", "", "avatar-88", "avatar-21", "", "avatar-64" };
	static const float ratings[] = { 1.42f, 0.96f, 1.18f, 0.81f, 1.31f, 1.07f, 0.88f, 0.74f };
	int i;
	m->player_count = 0;
	for (i = 0; i < 2 * per_side && i < QWL_FEED_PLAYERS; i++) {
		qwl_feed_player_t *p = &m->players[m->player_count++];
		int team = i < per_side ? 1 : 2, won = m->winner_team == team;
		strlcpy(p->name, names[i], sizeof(p->name));
		strlcpy(p->username, names[i], sizeof(p->username));
		strlcpy(p->avatar, avatars[i % 8], sizeof(p->avatar));
		p->team = team;
		p->frags = 20 + (i * 37) % 60;
		p->rating = ratings[i % 8] + (won ? 0.06f : -0.04f);
		p->elo_before = 1480 + (i * 137) % 420;
		p->elo_after = p->elo_before + (won ? 14 + i % 9 : -(12 + i % 7));
	}
}

// One example match: its mode, how long ago, the format (0: a single map),
// who won and the score, its players.
static qwl_feed_item_t *Rc_MockMatch(qwl_feed_item_t *m, int id, double when, const char *mode, int bestof, int a, int b)
{
	memset(m, 0, sizeof(*m));
	m->id = id; m->when = when; strlcpy(m->mode, mode, sizeof(m->mode));
	m->bestof = bestof; m->score[0] = a; m->score[1] = b; m->winner_team = a > b ? 1 : 2;
	return m;
}

// Examples of what the feed shows, as matches come: duels on a single map, a
// sweep with its decider unplayed, a series to the decider, an Aim duel, a
// tournament final between two clans, a solo tournament's group game, a
// best of 7 that went the distance.
int Mock_Feed(qwl_feed_item_t *out, int cap)
{
	static const char *duel[] = { "Milton", "ParadokS" }, *duel2[] = { "Javve", "sae" };
	static const char *four[] = { "Javve", "Milton", "wimpeeh", "sae", "razor", "ParadokS", "Grisling", "Zero" };
	static const char *two[] = { "Peppe", "rusti", "bps", "reppie" };
	double now = (double)time(NULL);
	static const char *seven[] = { "dm3", "e1m2", "dm2", "schloss", "phantombase", "dm4", "ztndm3" };
	qwl_feed_item_t *m;
	int n = 0, k;
	if (cap < 7) return 0;

	// a duel, a single map
	m = Rc_MockMatch(&out[n++], -1, now - 600, "1on1", 0, 1, 0);
	Rc_MockSide(m, m->map_count++, "aerowalk", 23, 17, duel, 1);
	Rc_MockPlayers(m, duel, 1);

	// a 2on2 swept 2 - 0, its decider never needed
	m = Rc_MockMatch(&out[n++], -2, now - 1800, "2on2", 3, 2, 0);
	Rc_MockSide(m, m->map_count++, "dm6", 96, 71, two, 2);
	Rc_MockSide(m, m->map_count++, "bravado", 88, 80, two, 2);
	strlcpy(m->unplayed[m->unplayed_count++], "aerowalk", sizeof(m->unplayed[0]));
	Rc_MockPlayers(m, two, 2);
	m->potm = true; strlcpy(m->potm_username, "Peppe", sizeof(m->potm_username));
	m->comments = 3;

	// a 4on4 to the decider
	m = Rc_MockMatch(&out[n++], -3, now - 4200, "4on4", 3, 2, 1);
	Rc_MockSide(m, m->map_count++, "dm3", 187, 142, four, 4);
	Rc_MockSide(m, m->map_count++, "e1m2", 121, 166, four, 4);
	Rc_MockSide(m, m->map_count++, "schloss", 203, 155, four, 4);
	Rc_MockPlayers(m, four, 4);
	m->potm = true; strlcpy(m->potm_username, "Javve", sizeof(m->potm_username));
	m->comments = 12;

	// an Aim duel, a single map
	m = Rc_MockMatch(&out[n++], -4, now - 7200, "aim", 0, 0, 1);
	Rc_MockSide(m, m->map_count++, "ztndm3", 14, 20, duel2, 1);
	Rc_MockPlayers(m, duel2, 1);

	// a tournament final between two clans, swept
	m = Rc_MockMatch(&out[n++], -5, now - 10800, "4on4", 3, 2, 0);
	m->tournament = m->clans = m->final = true;
	strlcpy(m->event, "QWLEAGUE SEASON 2", sizeof(m->event)); strlcpy(m->stage, "FINAL", sizeof(m->stage));
	strlcpy(m->clan[0].name, "Black Book", sizeof(m->clan[0].name));
	strlcpy(m->clan[0].tag, "\x10" "BOOK" "\x11", sizeof(m->clan[0].tag));   // (QW text: gold brackets round it)
	m->clan[0].topcolor = 4; m->clan[0].bottomcolor = 12;   // (two-tone kits: shirt and pants apart)
	strlcpy(m->clan[1].name, "Slackers", sizeof(m->clan[1].name));
	strlcpy(m->clan[1].tag, "\xd3\xd2" ".", sizeof(m->clan[1].tag));   // (...the red half's SR, a plain dot after)
	m->clan[1].topcolor = 13; m->clan[1].bottomcolor = 3;
	Rc_MockSide(m, m->map_count++, "dm3", 212, 188, four, 4);
	Rc_MockSide(m, m->map_count++, "dm2", 240, 174, four, 4);
	strlcpy(m->unplayed[m->unplayed_count++], "e1m2", sizeof(m->unplayed[0]));
	Rc_MockPlayers(m, four, 4);
	m->potm = true; strlcpy(m->potm_username, "razor", sizeof(m->potm_username));

	// a solo tournament's group game (no clans: its players name the sides)
	m = Rc_MockMatch(&out[n++], -6, now - 14400, "1on1", 3, 2, 1);
	m->tournament = true;
	strlcpy(m->event, "DUEL MASTERS WEEKLY", sizeof(m->event)); strlcpy(m->stage, "DIVISION 2 - GROUP - ROUND 3", sizeof(m->stage));
	Rc_MockSide(m, m->map_count++, "dm6", 18, 11, duel, 1);
	Rc_MockSide(m, m->map_count++, "aerowalk", 9, 14, duel, 1);
	Rc_MockSide(m, m->map_count++, "ztndm3", 21, 16, duel, 1);
	Rc_MockPlayers(m, duel, 1);

	// a 4on4 best of 7 to its last map: more maps than a row shows (its reel)
	m = Rc_MockMatch(&out[n++], -7, now - 21600, "4on4", 7, 4, 3);
	for (k = 0; k < 7; k++) Rc_MockSide(m, m->map_count++, seven[k], k % 2 ? 150 : 190 + k, k % 2 ? 181 - k : 162, four, 4);
	Rc_MockPlayers(m, four, 4);
	return n;
}

// ---------------------------------------------------------------------------
// SCHEDULED GAMES (qwl_mock_schedule): every kind and state at once, after the web's mock

static void Sc_MockSide(qwl_up_side_t *s, const char *name, const char *tag, int top, int bottom, int seed)
{
	strlcpy(s->name, name, sizeof(s->name));
	strlcpy(s->tag, tag, sizeof(s->tag));
	s->topcolor = top;
	s->bottomcolor = bottom;
	s->seed = seed;
}

#define SC_MOCK_N 8

// An example's clans wear their real kits where the directory has them
// (dev only, and only as often as the examples are rebuilt).
TRANSIENT static qwl_clans_t mock_dir[2];   // the clans' directory: 4on4, 2on2

static void Sc_MockKits(qwl_up_t *out, int n)
{
	int i, s, j;
	QWL_API_Clans("4on4", &mock_dir[0]);
	QWL_API_Clans("2on2", &mock_dir[1]);
	for (i = 0; i < n; i++) {
		const qwl_clans_t *D = &mock_dir[!strcasecmp(out[i].mode, "2on2")];
		for (s = 0; s < 2; s++) {
			qwl_up_side_t *d = &out[i].side[s];
			if (!d->tag[0]) continue;   // a player
			for (j = 0; j < D->count; j++)
				if (!strcasecmp(QwPlain(D->clans[j].name), d->name)) { d->topcolor = D->clans[j].topcolor; d->bottomcolor = D->clans[j].bottomcolor; break; }
		}
	}
}

int Mock_Upcoming(qwl_up_t *out, int cap)
{
	double now = (double)time(NULL);
	qwl_up_t *m;
	if (cap < SC_MOCK_N) return 0;
	memset(out, 0, SC_MOCK_N * sizeof(*out));
	m = &out[0];   // on now
	m->kind = QWL_UP_OFFICIAL; m->status = QWL_UP_LIVE; m->when = now - 1200; strlcpy(m->mode, "4on4", 16); strlcpy(m->region, "eu", 8);
	strlcpy(m->event, "QWLEAGUE SEASON 2", 64); strlcpy(m->division, "DIVISION 1", 32); strlcpy(m->stage, "GROUP - ROUND 3", 48); strlcpy(m->casters, "Milton", 64); strlcpy(m->twitch, "milton_qw", 48); strlcpy(m->twitch_by, "Milton", 40);
	Sc_MockSide(&m->side[0], "Black Book", "Book", 4, 0, 1); Sc_MockSide(&m->side[1], "Slackers", "sr", 13, 12, 3);   // ACTIVE GAMES' example
	m = &out[1];   // a practice this evening
	m->kind = QWL_UP_PRAC; m->when = now + 2 * 3600 + 14 * 60; strlcpy(m->mode, "4on4", 16); strlcpy(m->region, "eu", 8); m->bestof = 3;
	Sc_MockSide(&m->side[0], "KOFF", "koff", 12, 4, 0); Sc_MockSide(&m->side[1], "Suddendeath", "sd", 3, 3, 0);
	m = &out[2];   // a semifinal tomorrow
	m->kind = QWL_UP_OFFICIAL; m->when = now + 26 * 3600; strlcpy(m->mode, "4on4", 16); strlcpy(m->region, "eu", 8);
	strlcpy(m->event, "QWLEAGUE SEASON 2", 64); strlcpy(m->stage, "PLAYOFFS - SEMIFINAL", 48); strlcpy(m->casters, "Reppie, bps", 64); strlcpy(m->twitch, "reppie", 48); strlcpy(m->twitch_by, "Reppie", 40);
	Sc_MockSide(&m->side[0], "Hell Xpress", "HX", 12, 4, 2); Sc_MockSide(&m->side[1], "Ving", "ving", 11, 2, 6);
	m = &out[3];   // a practice the same night
	m->kind = QWL_UP_PRAC; m->when = now + 28 * 3600; strlcpy(m->mode, "2on2", 16); strlcpy(m->region, "eu", 8); m->bestof = 3;
	Sc_MockSide(&m->side[0], "Deathbound", "db", 0, 13, 0); Sc_MockSide(&m->side[1], "The Cleaners", "tc", 7, 7, 0);
	m = &out[4];   // a duel later in the week
	m->kind = QWL_UP_OFFICIAL; m->when = now + 3 * 86400 + 5 * 3600; strlcpy(m->mode, "1on1", 16); strlcpy(m->region, "eu", 8);
	strlcpy(m->event, "DUEL MASTERS WEEKLY", 64); strlcpy(m->stage, "PLAYOFFS - ROUND 2", 48);
	Sc_MockSide(&m->side[0], "Milton", "", -1, -1, 4); Sc_MockSide(&m->side[1], "ParadokS", "", -1, -1, 5);
	m = &out[5];   // the final at the weekend
	m->kind = QWL_UP_OFFICIAL; m->when = now + 5 * 86400 + 2 * 3600; strlcpy(m->mode, "4on4", 16); strlcpy(m->region, "eu", 8);
	strlcpy(m->event, "QWLEAGUE SEASON 2", 64); strlcpy(m->stage, "PLAYOFFS - GRAND FINAL", 48); strlcpy(m->casters, "Reppie, Milton", 64);
	Sc_MockSide(&m->side[0], "Black Book", "Book", 4, 0, 1); Sc_MockSide(&m->side[1], "Slackers", "sr", 13, 12, 3);
	m = &out[6];   // booked further out
	m->kind = QWL_UP_PRAC; m->when = now + 10 * 86400; strlcpy(m->mode, "4on4", 16); strlcpy(m->region, "na", 8); m->bestof = 5;
	Sc_MockSide(&m->side[0], "Fragomatic", "fm", 2, 12, 0); Sc_MockSide(&m->side[1], "Rage", "rage", 13, 4, 0);
	m = &out[7];   // played earlier today
	m->kind = QWL_UP_PRAC; m->status = QWL_UP_PLAYED; m->when = now - 3 * 3600; strlcpy(m->mode, "2on2", 16); strlcpy(m->region, "eu", 8); m->bestof = 3;
	Sc_MockSide(&m->side[0], "Gubbgrottan", "gg", 2, 2, 0); Sc_MockSide(&m->side[1], "Zero Day", "0day", 0, 4, 0);
	Sc_MockKits(out, SC_MOCK_N);
	return SC_MOCK_N;
}

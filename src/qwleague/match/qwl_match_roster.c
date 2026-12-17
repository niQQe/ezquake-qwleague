/*
QWLeague match — who's in the match: the server's session's players (its
names, portraits, covers, ratings), yours first, then your side, then theirs;
without a match the mock's, as many as the match found has (Match_FoundPlayers),
the others made up — their faces the match's own (Match_Id: a new match, new
faces). Made again only when what it's made from changes (the server's
snapshot, the mock's size or match). Its two sides, as the views paint them
(Match_Side), and who's on which on the match's server.
*/

#include "qwl_match_internal.h"

#define RO_KIT_RED      4         // a ladder team's kit in the game (KTX: team 1 "red", team 2 "blue")
#define RO_KIT_BLUE     13
#define RO_KIT_BLACK    16        // QW's black (ezQuake's 16): no light of its own (QwLight: a lit grey), told apart where black shows
#define RO_MOCK_KIT_US   12       // qwl_mock ... clan: your clan's shirt and pants (QW colours: yellow over blue)...
#define RO_MOCK_PANTS_US 13
#define RO_MOCK_KIT_THEM 0        // ...theirs (white over red): two colours each, well apart, to see both in what's lit by them
#define RO_MOCK_PANTS_THEM 4

static const char *const ro_names[] = { "bps", "Milton", "ParadokS", "Peppe", "reppie", "LocKtar", "Blaze", "Xantom",
                                        "Gnosis", "Trick", "Rikoll", "Sniffen", "Dirtbox", "Ake", "Nigve" };   // the others (mock)
#define RO_NAMES ((int)(sizeof(ro_names) / sizeof(ro_names[0])))

TRANSIENT static qwl_roster_t ro;
TRANSIENT static int ro_kind = -2;   // made as the server's (-1, from its snapshot ro_gen), or the mock's of this many...
TRANSIENT static int ro_gen;
TRANSIENT static int ro_for;         // ...for this match
TRANSIENT static qwl_match_side_t ro_side[2];   // the sides, yours then theirs (Match_Side), made...
TRANSIENT static double ro_side_at;             // ...this frame (UI_Now)

// The server's: yours (you first), then theirs.
static void Roster_Live(const qwl_mm_t *mt)
{
	int side, k, p;
	ro.n = ro.n_us = 0;
	for (side = 0; side < 2; side++) {
		for (k = 0; k < 2; k++) {   // (your side: you, then the rest)
			for (p = 0; p < mt->n_players && ro.n < QWL_MM_PLAYERS; p++) {
				const qwl_mm_player_t *pl = &mt->players[p];
				qwl_match_player_t *w = &ro.p[ro.n];
				if ((pl->team == mt->my_team) != (side == 0) || (side == 0 && pl->me != (k == 0)) || (side == 1 && k)) continue;
				strlcpy(w->name, pl->name, sizeof(w->name));
				strlcpy(w->avatar, pl->avatar, sizeof(w->avatar));
				strlcpy(w->cover, pl->cover, sizeof(w->cover));
				w->elo = pl->elo;
				w->ranked = pl->ranked;
				w->uid = pl->user_id > 0 ? pl->user_id : 0;
				w->me = pl->me;
				w->captain = pl->captain;
				ro.n++;
				ro.n_us += side == 0;
			}
		}
	}
}

// The mock's: you, then made-up others — a portrait of the atlas's each, a
// cover, a rating somewhere 900..2400.
static void Roster_Mock(int n)
{
	qwl_me_t me = QWL_API_Me();
	int p, seed = Match_Id() * 7919;   // (its faces: this match's)
	ro.n = bound(0, n, QWL_MM_PLAYERS);
	ro.n_us = ro.n ? max(1, ro.n / 2) : 0;
	for (p = 0; p < ro.n; p++) {
		qwl_match_player_t *w = &ro.p[p];
		w->me = p == 0;
		strlcpy(w->name, w->me ? me.username : ro_names[(p - 1) % RO_NAMES], sizeof(w->name));
		strlcpy(w->avatar, w->me ? me.avatar_id : va("avatar-%d", 1 + (int)(Hash01(seed + p * 53) * 60)), sizeof(w->avatar));
		strlcpy(w->cover, w->me ? me.cover_id : va("cover-%d", 1 + (int)(Hash01(seed + p * 31) * 40)), sizeof(w->cover));
		w->elo = w->me ? me.elo : 900 + (int)(Hash01(seed + p * 97) * 1500);
		w->ranked = true;
		w->uid = -(p + 1);   // (made up: in voice only as qwl_mock voice has them)
		w->captain = false;
	}
}

const qwl_roster_t *Match_RosterMock(int n)
{
	if (ro_kind != n || ro_for != Match_Id()) Roster_Mock(n);
	ro_kind = n;
	ro_for = Match_Id();
	return &ro;
}

const qwl_roster_t *Match_Roster(void)
{
	const qwl_mm_t *mt = Match_Session() ? Match_Session() : Arranged_Session();   // (qwl_mock veto's: its own lobby)
	int ready;
	if (!mt) return Match_RosterMock(Match_FoundPlayers(&ready));
	if (ro_kind != -1 || ro_gen != mt->gen || ro_for != Match_Id()) Roster_Live(mt);
	ro_kind = -1;
	ro_gen = mt->gen;
	ro_for = Match_Id();
	return &ro;
}

// ---------------------------------------------------------------------------
// its sides

static const char *const mock_clan[2] = { "Black Book", "Slackers" };   // qwl_mock ... clan: the two clans made up

// A ladder team's name, as KTX names its teams: 1 red, 2 blue.
static const char *Ladder_Name(int team)
{
	return team == 1 ? "RED" : "BLUE";
}

// A mocked team game's side by name (the mock's sides: you blue, team 2).
const char *Match_MockSideName(qbool them)
{
	return MatchMock_Kits() ? mock_clan[them ? 1 : 0] : Ladder_Name(them ? 1 : 2);
}

// A clan by name: its name, else its tag.
static const char *Clan_Name(const qwl_feed_clan_t *c)
{
	return c->name[0] ? c->name : c->tag;
}

// A watched game's side by name: its clan's (the clans named), a team
// game's KTX team's (more than two players); a duel's none.
const char *Match_WatchedSideName(const qwl_live_t *w, int team)
{
	const qwl_feed_clan_t *c = &w->clan[team == 2 ? 1 : 0];
	if (w->clans && (c->name[0] || c->tag[0])) return Clan_Name(c);
	return w->player_count > 2 ? Ladder_Name(team) : "";
}

// A side as the match screens show it: its name and the kit it wears in the
// game. A clan match (a prac, a fixture): the clan's name and its shirt over
// its pants, when both clans have a shirt and they differ (SideKits). A
// ladder team game: RED or BLUE, as KTX names and dresses its teams.
// A duel: no name, yours blue and theirs red (the web's matchmaking sides).
// The mock's: a team game's sides red and blue (you blue), with `clan` among
// its words two clans in made-up kits.
static void Side_Make(qbool them, qwl_match_side_t *s)
{
	const qwl_roster_t *r = Match_Roster();
	const qwl_result_t *res = Result_Last();
	const qwl_mm_t *mt = Match_SideMatch();
	int team = 0, top = -1, pants = -1;
	qbool teams = r->n_us > 1 || r->n - r->n_us > 1;
	qbool ladder = false;
	// (qwl_mock score's views too, a match of your own on or not: a mocked result's sides are its own)
	qbool mock = Match_Previewing() || Match_Mocking() || (After_Up() && !res->real);
	const qwl_live_t *w = Watch_Game();   // (a match watched: its sides, the feed's; side 1 the left)
	memset(s, 0, sizeof(*s));
	if (mock && res->n && !res->real) teams = res->n_us > 1 || res->n - res->n_us > 1;
	if (w) {
		team = them ? 2 : 1;
		teams = w->player_count > 2;   // (a duel: no team, its sides named by their players)
		strlcpy(s->name, Match_WatchedSideName(w, team), sizeof(s->name));
		if (w->clans && SideKits(w->clan[0].topcolor, w->clan[1].topcolor)) {
			top = w->clan[team - 1].topcolor;
			pants = w->clan[team - 1].bottomcolor;
		}
		ladder = teams && !w->clans;
	}
	else if (mock) {
		if (MatchMock_Kits()) {
			strlcpy(s->name, mock_clan[them ? 1 : 0], sizeof(s->name));
			top = them ? RO_MOCK_KIT_THEM : RO_MOCK_KIT_US;
			pants = them ? RO_MOCK_PANTS_THEM : RO_MOCK_PANTS_US;
			if (MatchMock_KitsBlack() && them) top = pants = RO_KIT_BLACK;   // `black` too: theirs all in black
		}
		else if (teams) team = them ? 1 : 2;
	}
	else if (mt->my_team == 1 || mt->my_team == 2) {   // (the sides index the clans)
		team = them ? 3 - mt->my_team : mt->my_team;
		if (mt->clans || mt->team_name[team - 1][0]) {
			const qwl_feed_clan_t *clan = &mt->clan[team - 1];
			if (mt->team_name[team - 1][0] && (teams || mt->clans)) strlcpy(s->name, mt->team_name[team - 1], sizeof(s->name));
			else if (mt->clans) strlcpy(s->name, Clan_Name(clan), sizeof(s->name));
			if (mt->clans && SideKits(mt->clan[0].topcolor, mt->clan[1].topcolor)) { top = clan->topcolor; pants = clan->bottomcolor; }
		}
		else if (teams) ladder = true;
	}
	if (top < 0 && team && teams) top = pants = team == 1 ? RO_KIT_RED : RO_KIT_BLUE;   // a ladder team's (and a clan match's without kits)
	if (top >= 0) {
		s->top = QwLight(top, 255);
		s->pants = QwLight(pants >= 0 ? pants : top, 255);
	}
	else s->top = s->pants = QWL_RGB(them ? QWL_HEX_SIDE1 : QWL_HEX_SIDE2, 255);
	s->top_black = top == RO_KIT_BLACK;
	s->pants_black = (pants >= 0 ? pants : top) == RO_KIT_BLACK;
	if (!s->name[0] && teams && mock) ladder = true;
	if (ladder) {   // a ladder's team: KTX's red or blue
		strlcpy(s->name, Ladder_Name(team), sizeof(s->name));
		s->ladder = true;
	}
}

// Yours or theirs, made once a frame (every view asks, many times).
qwl_match_side_t Match_Side(qbool them)
{
	if (ro_side_at != UI_Now()) {
		Side_Make(false, &ro_side[0]);
		Side_Make(true, &ro_side[1]);
		ro_side_at = UI_Now();
	}
	return ro_side[them ? 1 : 0];
}

color_t Match_SideColor(qbool them)
{
	return Match_Side(them).top;
}

// Whether player slot i (a match's server, a stream, a demo) is account
// user_id: KTX says whose it is ("*qwl_id", off the match token they came
// with). Either not known (a server or demo from before it did, user_id 0):
// by name, as the account's or the report's has it.
qbool Match_SlotIs(int i, int user_id, const char *name)
{
	player_info_t *pi = &cl.players[i];   // (Info_ValueForKey takes no const)
	int id;
	if (!pi->name[0] || pi->spectator) return false;
	if (user_id > 0 && QWL_ParseInt(Info_ValueForKey(pi->userinfo, "*qwl_id"), 1, INT_MAX, &id)) return id == user_id;
	return Result_SameName(name, Info_ValueForKey(pi->userinfo, "name"));   // (whole: pi->name is cut at 15)
}

// The session's player in slot i on the match's server, you in your own.
const qwl_mm_player_t *Match_SlotPlayer(const qwl_mm_t *mt, int i)
{
	int j;
	if (!cl.players[i].name[0] || cl.players[i].spectator) return NULL;
	for (j = 0; j < mt->n_players; j++) {
		const qwl_mm_player_t *p = &mt->players[j];
		if (p->me != (i == cl.playernum)) continue;
		if (p->me || Match_SlotIs(i, p->user_id, p->name)) return p;
	}
	return NULL;
}

// Your team's name on the server (KTX's), into out.
void Match_KtxTeam(char *out, size_t n)
{
	strlcpy(out, Info_ValueForKey(cl.players[cl.playernum].userinfo, "team"), n);   // (a copy: Info_ValueForKey hands back a few rotating buffers)
}

// Whether player slot i on the server is on your side: the session's roster
// says (its team against yours); someone not on it (a bot) by KTX's team, in a
// team game only — a duel's sides aren't teams, a clanmate opposite you may
// wear your team's name.
qbool Match_SideOurs(const qwl_mm_t *mt, int i, const char *my_team)
{
	player_info_t *pi = &cl.players[i];   // (Info_ValueForKey takes no const)
	const qwl_mm_player_t *sp;
	int teamplay;
	if (i == cl.playernum) return true;
	if ((sp = Match_SlotPlayer(mt, i))) return sp->team == mt->my_team;
	if (!QWL_ParseInt(Info_ValueForKey(cl.serverinfo, "teamplay"), INT_MIN, INT_MAX, &teamplay)) teamplay = 0;
	return teamplay != 0 && my_team[0] && !strcmp(Info_ValueForKey(pi->userinfo, "team"), my_team);
}

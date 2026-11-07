/*
QWLeague match — who's in the match: the server's session's players (its
names, portraits, covers, ratings), yours first, then your side, then theirs;
without a match the mock's, as many as the match found has (Match_FoundPlayers),
the others made up — their faces the match's own (Match_Id: a new match, new
faces). Made again only when what it's made from changes (the server's
snapshot, the mock's size or match).
*/

#include "qwl_match_internal.h"

static const char *const ro_names[] = { "bps", "Milton", "ParadokS", "Peppe", "reppie", "LocKtar", "Blaze", "Xantom",
                                        "Gnosis", "Trick", "Rikoll", "Sniffen", "Dirtbox", "Ake", "Nigve" };   // the others (mock)
#define RO_NAMES ((int)(sizeof(ro_names) / sizeof(ro_names[0])))

TRANSIENT static qwl_roster_t ro;
TRANSIENT static int ro_kind = -2;   // made as the server's (-1, from its snapshot ro_gen), or the mock's of this many...
TRANSIENT static int ro_gen;
TRANSIENT static int ro_for;         // ...for this match

// The server's: yours (you first), then theirs.
static void Roster_Live(const qwl_mm_t *mt)
{
	int side, k, p;
	ro.n = ro.n_us = 0;
	for (side = 0; side < 2; side++) {
		for (k = 0; k < 2; k++) {   // (your side: you, then the rest)
			for (p = 0; p < mt->n_players && ro.n < MATCH_PLAYERS; p++) {
				const qwl_mm_player_t *pl = &mt->players[p];
				qwl_match_player_t *w = &ro.p[ro.n];
				if ((pl->team == mt->my_team) != (side == 0) || (side == 0 && pl->me != (k == 0)) || (side == 1 && k)) continue;
				strlcpy(w->name, pl->name, sizeof(w->name));
				strlcpy(w->avatar, pl->avatar, sizeof(w->avatar));
				strlcpy(w->cover, pl->cover, sizeof(w->cover));
				w->elo = pl->elo;
				w->uid = pl->user_id > 0 ? pl->user_id : 0;
				w->me = pl->me;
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
	ro.n = bound(0, n, MATCH_PLAYERS);
	ro.n_us = ro.n ? max(1, ro.n / 2) : 0;
	for (p = 0; p < ro.n; p++) {
		qwl_match_player_t *w = &ro.p[p];
		w->me = p == 0;
		strlcpy(w->name, w->me ? me.username : ro_names[(p - 1) % RO_NAMES], sizeof(w->name));
		strlcpy(w->avatar, w->me ? me.avatar_id : va("avatar-%d", 1 + (int)(Hash01(seed + p * 53) * 60)), sizeof(w->avatar));
		strlcpy(w->cover, w->me ? me.cover_id : va("cover-%d", 1 + (int)(Hash01(seed + p * 31) * 40)), sizeof(w->cover));
		w->elo = w->me ? me.elo : 900 + (int)(Hash01(seed + p * 97) * 1500);
		w->uid = -(p + 1);   // (made up: in voice only as qwl_mock voice has them)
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
	const qwl_mm_t *mt = Match_Session();
	int ready;
	if (!mt) return Match_RosterMock(Match_FoundPlayers(&ready));
	if (ro_kind != -1 || ro_gen != mt->gen || ro_for != Match_Id()) Roster_Live(mt);
	ro_kind = -1;
	ro_gen = mt->gen;
	ro_for = Match_Id();
	return &ro;
}

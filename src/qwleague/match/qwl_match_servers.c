/*
QWLeague match — where you're matched (the website's ping-based server
selection): your home continent (matchmaking never pairs across them, the
ladders are per continent; the continents are those the API has servers on,
/api/regions) and the most ping you'll play on. You don't pick servers, and
none are shown: the matchmaker puts the lobby on the server with the lowest
average ping that's within every player's cap. Your pings are measured as
PLAY shows, and before a search when they're stale (QWL_API_PingSweep,
QWL_API_QueueJoin), and stored on the server. The continent and the cap are
the account's (QWL_API_SetMatchmaking), the website's too; while a search
is on they can't change.
*/

#include "qwl_match_internal.h"

#define SV_CONTINENT "eu"   // the continent in use when the account has none, nor a suggested one

// The continents' names as the bar along PLAY's foot shows them (short
// enough for its left), in qwl_continents' order (the web's).
static const char *const sv_continent_names[QWL_CONTINENTS] = { "EUROPE", "N. AMERICA", "OCEANIA", "S. AMERICA" };

TRANSIENT static qwl_regions_t regions;   // the servers (QWL_API_Regions; qwl_mock servers: production's, made up)
TRANSIENT static qbool mock;              // qwl_mock servers: production's servers, and who's on them, made up

TRANSIENT static qwl_regions_t sv_cities;   // the servers as the API has them, for their cities (Match_ServerCity; never the mock's)

const char *Match_ServerCountry(const char *region)
{
	static char cc[3];   // (main thread) a code read off the id
	int i;
	QWL_API_Regions(&sv_cities);
	for (i = 0; i < sv_cities.count; i++) if (!strcmp(sv_cities.items[i].id, region)) return sv_cities.items[i].country;
	// not on the API's list (yet): the id's own letters when they're a code's ("de2": "de"), as the ids are named
	if (!isalpha((unsigned char)region[0]) || !isalpha((unsigned char)region[1]) || isalpha((unsigned char)region[2])) return "";
	cc[0] = region[0];
	cc[1] = region[1];
	cc[2] = '\0';
	return cc;
}

const char *Match_ServerCity(const char *region)
{
	int i;
	QWL_API_Regions(&sv_cities);
	for (i = 0; i < sv_cities.count; i++)
		if (!strcmp(sv_cities.items[i].id, region) && sv_cities.items[i].city[0]) return UI_Upper(sv_cities.items[i].city);
	return UI_Upper(region);
}

// (mock) production's servers, one of them down, and who's searching on each
static const struct { const char *id, *continent; int waiting; qbool offline; } sv_mock[] = {
	{ "se", "eu", 3 }, { "de", "eu", 1 }, { "de2", "eu", 0 }, { "copenhagen", "eu", 2 }, { "ru", "eu", 0 }, { "hamina", "eu", 1 },
	{ "pt", "eu", 0 }, { "fr", "eu", 1 }, { "nl", "eu", 3 }, { "pl", "eu", 0 }, { "uk", "eu", 1 }, { "vilnius", "eu", 0, true },
	{ "us", "na", 1 }, { "us2", "na", 0 }, { "us3", "na", 2 }, { "us4", "na", 0 }, { "au", "oce", 0 }, { "br", "sa", 1 }, { "br2", "sa", 0 },
};
TRANSIENT static qwl_pings_t pings;          // how measuring your pings is going (QWL_API_Pings)...
TRANSIENT static char sv_said[QWL_ERROR_LEN];  // ...why measuring them failed, as last said in the console (once a reason, till one works)
TRANSIENT static char sv_mock_cont[8] = "eu";  // (mock) the continent in use, and your cap: made up, never the account's
TRANSIENT static int  sv_mock_cap = QWL_PING_CAP_DEFAULT;

// ---------------------------------------------------------------------------
// the continent and the cap

// The continent in use: your home one, else the one the server suggests (a
// search on it makes it your home: Queue_Send), else Europe.
const char *Match_ServerContinent(void)
{
	const qwl_me_t *me = Me_Now();
	if (mock) return sv_mock_cont;
	return me->continent[0] ? me->continent : me->suggested_continent[0] ? me->suggested_continent : SV_CONTINENT;
}

// Whether the account has a home continent yet (none: the search's join sets
// it). Who you are not known yet: as though it had (no home set from a guess).
qbool Match_HomeSet(void)
{
	const qwl_me_t *me = Me_Now();
	return mock || me->state != QWL_ME_READY || me->continent[0];
}

int Match_PingCap(void)
{
	const qwl_me_t *me = Me_Now();
	if (mock) return sv_mock_cap;
	return me->ping_cap_ms >= QWL_PING_CAP_MIN ? me->ping_cap_ms : QWL_PING_CAP_DEFAULT;
}

// Your cap changed (idle only; kept within the API's range).
void Match_SetPingCap(int ms)
{
	ms = bound(QWL_PING_CAP_MIN, ms, QWL_PING_CAP_MAX);
	if (Match_QueueState() != Q_IDLE || ms == Match_PingCap()) return;
	if (mock) sv_mock_cap = ms;
	else QWL_API_SetMatchmaking(Match_ServerContinent(), ms);
}

// Another continent your home (idle only).
void Match_PickContinent(const char *id)
{
	if (Match_QueueState() != Q_IDLE || !strcmp(id, Match_ServerContinent())) return;
	if (mock) strlcpy(sv_mock_cont, id, sizeof(sv_mock_cont));
	else QWL_API_SetMatchmaking(id, Match_PingCap());
}

// Your pings being measured (*k: how far, 0 to 1).
qbool Match_Pinging(float *k)
{
	*k = pings.total > 0 ? Clamp01((float)pings.done / pings.total) : 0;
	return !mock && pings.state == QWL_LADDER_LOADING;
}

// Why the last sweep failed ("": it didn't), while nothing's newer.
const char *Match_PingError(void)
{
	return !mock && pings.state == QWL_LADDER_FAILED && !strcmp(pings.continent, Match_ServerContinent()) ? pings.error : "";
}

// ---------------------------------------------------------------------------
// the servers

static const char *SV_ContinentName(const char *id)
{
	int i;
	for (i = 0; i < QWL_CONTINENTS; i++) if (!strcmp(qwl_continents[i].id, id)) return sv_continent_names[i];
	return UI_Upper(id);
}

// Who's searching the picked queue on a continent (its pool's: the ladder's
// or Quick Play's, the server's; the mock's its own).
static int SV_Waiting(const char *continent)
{
	int i, n = 0;
	if (!mock) return Match_ContinentWaiting(Match_Picked(), continent);
	for (i = 0; i < (int)(sizeof(sv_mock) / sizeof(sv_mock[0])); i++) if (!strcmp(sv_mock[i].continent, continent)) n += sv_mock[i].waiting;
	return n;
}

// Fetched while something shows them, each frame: the servers (their
// continents), your pings to them (measured again, idle, once they're stale
// or of another continent; a failure said in the console once a reason).
void Match_WatchServers(void)
{
	int i;
	if (!mock) {
		QWL_API_Regions(&regions);
		QWL_API_Pings(&pings);
		if (pings.state == QWL_LADDER_READY) sv_said[0] = '\0';
		else if (pings.state == QWL_LADDER_FAILED && strcmp(sv_said, pings.error)) {
			strlcpy(sv_said, pings.error, sizeof(sv_said));
			Com_Printf("&cf00qwl&r: couldn't measure your ping to the servers: %s\n", QwPlain(pings.error));
		}
		if (Match_QueueState() == Q_IDLE && QWL_API_HasSession()) QWL_API_PingSweep(Match_ServerContinent());
		return;
	}
	regions.state = QWL_LADDER_READY;
	regions.count = min(QWL_REGIONS, (int)(sizeof(sv_mock) / sizeof(sv_mock[0])));
	for (i = 0; i < regions.count; i++) {
		strlcpy(regions.items[i].id, sv_mock[i].id, sizeof(regions.items[0].id));
		strlcpy(regions.items[i].continent, sv_mock[i].continent, sizeof(regions.items[0].continent));
		regions.items[i].available = !sv_mock[i].offline;
		regions.items[i].offline = sv_mock[i].offline;
	}
}

// qwl_mock servers: production's servers in place of the API's, and who's
// on them, made up (dev: the bar with every continent on it).
void Match_MockServers(void)
{
	mock = !mock;
	regions.count = 0;
	regions.state = QWL_LADDER_EMPTY;
	Com_Printf("qwl_mock servers: %s\n", mock ? "production's servers, made up" : "the API's");
}

qbool Match_ServersFailed(void)
{
	return regions.state == QWL_LADDER_FAILED && !regions.count;
}

static const char *SV_ContinentOf(int i)
{
	return regions.items[i].continent[0] ? regions.items[i].continent : "eu";
}

// Continent `id` into the list (once), its state off its servers.
static int SV_AddContinent(match_continent_t *out, int n, int max, const char *id)
{
	int i, k;
	for (k = 0; k < n; k++) if (!strcmp(out[k].id, id)) return n;
	if (n >= max) return n;
	strlcpy(out[n].id, id, sizeof(out[0].id));
	strlcpy(out[n].name, SV_ContinentName(id), sizeof(out[0].name));   // (a copy: UI_Upper's a ring of buffers)
	out[n].available = out[n].offline = false;
	for (i = 0; i < regions.count; i++) {
		if (strcmp(SV_ContinentOf(i), id)) continue;
		out[n].available |= regions.items[i].available;
		out[n].offline |= regions.items[i].offline;
	}
	out[n].offline &= !out[n].available;
	out[n].waiting = SV_Waiting(id);
	return n + 1;
}

// The continents with servers (down ones too: an outage shows): the web's
// four in its order, then any other as the API lists it.
int Match_ServerContinents(match_continent_t *out, int max)
{
	int n = 0, i, k;
	for (k = 0; k < QWL_CONTINENTS; k++)
		for (i = 0; i < regions.count; i++) {
			if (strcmp(SV_ContinentOf(i), qwl_continents[k].id)) continue;
			n = SV_AddContinent(out, n, max, qwl_continents[k].id);
			break;
		}
	for (i = 0; i < regions.count; i++) n = SV_AddContinent(out, n, max, SV_ContinentOf(i));
	return n;
}

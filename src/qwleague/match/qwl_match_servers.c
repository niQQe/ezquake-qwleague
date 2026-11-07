/*
QWLeague match — the servers you queue on (the website's PLAY picker): every
game server the API lists (/api/regions), grouped by its ladder continent —
one continent at a time (matchmaking never pairs across them, the ladders
are per continent), any number of its servers, never none — each with how
many are searching the picked mode on it. Each continent keeps its own picks,
across runs (qwleague_prefs.json "regions": "<continent>|<continent>:<id>,<id>|...",
the first the one in use); the search sends the picks (Queue_Send), and while
it's on they can't change.
*/

#include "qwl_match_internal.h"

#define SV_PREF      "regions"
#define SV_SPEC      512           // the kept picks, as text
#define SV_DEFAULT   "eu|eu:se"    // (nothing kept: Stockholm)

// The player-facing name and flag of each server we know (the web's
// $lib/regions REGION_CITY / REGION_FLAG): its id means nothing to a player.
// No name here: the API's (the ids the web doesn't name either). One we don't
// know at all gets the API's city and country, else its id.
static const struct { const char *id, *city, *flag; } sv_known[] = {
	{ "se", "Stockholm", "se" }, { "copenhagen", "Copenhagen", "dk" }, { "de2", "Berlin", "de" }, { "de", NULL, "de" },
	{ "nl", "Amsterdam", "nl" }, { "pl", "Warsaw", "pl" }, { "uk", "London", "gb" }, { "vilnius", "Vilnius", "lt" },
	{ "hamina", "Hamina", "fi" }, { "pt", "Lisbon", "pt" }, { "fr", NULL, "fr" }, { "ru", NULL, "ru" },
	{ "us", "Iowa", "us" }, { "us2", "Miami", "us" }, { "us3", "Atlanta", "us" }, { "us4", "Denver", "us" },
	{ "au", "Melbourne", "au" }, { "br", "Sao Paulo", "br" }, { "br2", "Fortaleza", "br" },
};
// The continents, in the web's order (an editorial choice), and their names
// as PLAY's servers' bar shows them (short enough for its left).
static const struct { const char *id, *name; } sv_continents[] = {
	{ "eu", "EUROPE" }, { "na", "N. AMERICA" }, { "oce", "OCEANIA" }, { "sa", "S. AMERICA" },
};

TRANSIENT static qwl_regions_t regions;   // the servers (QWL_API_Regions; qwl_mock servers: production's, made up)
TRANSIENT static qbool mock;              // qwl_mock servers: production's servers, and who's on them, made up

// (mock) production's servers, one of them down, and who's searching on each
static const struct { const char *id, *continent, *city, *country; int waiting; qbool offline; } sv_mock[] = {
	{ "se", "eu", "Stockholm", "se", 3 }, { "de", "eu", "Hamburg", "de", 1 }, { "de2", "eu", "Berlin", "de", 0 },
	{ "copenhagen", "eu", "Copenhagen", "dk", 2 }, { "ru", "eu", "Moscow", "ru", 0 }, { "hamina", "eu", "Hamina", "fi", 1 },
	{ "pt", "eu", "Lisbon", "pt", 0 }, { "fr", "eu", "Paris", "fr", 1 }, { "nl", "eu", "Amsterdam", "nl", 3 },
	{ "pl", "eu", "Warsaw", "pl", 0 }, { "uk", "eu", "London", "gb", 1 }, { "vilnius", "eu", "Vilnius", "lt", 0, true },
	{ "us", "na", "Iowa", "us", 1 }, { "us2", "na", "Miami", "us", 0 }, { "us3", "na", "Atlanta", "us", 2 }, { "us4", "na", "Denver", "us", 0 },
	{ "au", "oce", "Melbourne", "au", 0 }, { "br", "sa", "Sao Paulo", "br", 1 }, { "br2", "sa", "Fortaleza", "br", 0 },
};
TRANSIENT static char spec[SV_SPEC];      // the kept picks ("" till read)
TRANSIENT static char sv_cont[8];         // the continent in use (Match_ServerContinent)
TRANSIENT static char sv_kept[SV_SPEC];   // a continent's kept picks (SV_Kept)
TRANSIENT static char sv_send[SV_SPEC];   // the picks a search goes out on, split (Match_QueueRegions: its ids point in here)

// ---------------------------------------------------------------------------
// the kept picks

static const char *SV_Spec(void)
{
	if (!spec[0]) {
		strlcpy(spec, QWL_API_PrefGet(SV_PREF), sizeof(spec));
		if (!spec[0] || !strchr(spec, '|')) strlcpy(spec, SV_DEFAULT, sizeof(spec));
	}
	return spec;
}

// The continent in use.
const char *Match_ServerContinent(void)
{
	const char *s = SV_Spec(), *bar = strchr(s, '|');
	size_t n = bar ? (size_t)(bar - s) : strlen(s);
	strlcpy(sv_cont, s, min(sizeof(sv_cont), n + 1));
	return sv_cont;
}

// Continent `cont`'s kept picks, comma separated ("" none).
static const char *SV_Kept(const char *cont)
{
	char key[16];
	const char *s = SV_Spec(), *at, *end;
	snprintf(key, sizeof(key), "|%s:", cont);
	sv_kept[0] = '\0';
	if (!(at = strstr(s, key))) return sv_kept;
	at += strlen(key);
	end = strchr(at, '|');
	strlcpy(sv_kept, at, min(sizeof(sv_kept), (size_t)(end ? end - at : (ptrdiff_t)strlen(at)) + 1));
	return sv_kept;
}

static qbool SV_InList(const char *list, const char *id)
{
	size_t n = strlen(id);
	const char *p = list;
	while ((p = strstr(p, id))) {
		if ((p == list || p[-1] == ',') && (p[n] == ',' || p[n] == '\0')) return true;
		p += n;
	}
	return false;
}

// The picks kept again: `cont` in use, its picks `list`, the others' as they were.
static void SV_Keep(const char *cont, const char *list)
{
	char out[SV_SPEC], key[16];
	const char *s = SV_Spec(), *p = strchr(s, '|');
	snprintf(out, sizeof(out), "%s|%s:%s", cont, cont, list);
	snprintf(key, sizeof(key), "%s:", cont);
	while (p && *p == '|') {   // each other continent's, as it was
		const char *end = strchr(p + 1, '|');
		size_t n = end ? (size_t)(end - p) : strlen(p);
		if (strncmp(p + 1, key, strlen(key)) && n > 1 && strlen(out) + n < sizeof(out)) strncat(out, p, n);
		p = end;
	}
	strlcpy(spec, out, sizeof(spec));
	QWL_API_PrefSet(SV_PREF, spec);
}

// ---------------------------------------------------------------------------
// the servers

static int SV_Find(const char *id)
{
	int i;
	for (i = 0; i < regions.count; i++) if (!strcmp(regions.items[i].id, id)) return i;
	return -1;
}

static int SV_Known(const char *id)
{
	int i;
	for (i = 0; i < (int)(sizeof(sv_known) / sizeof(sv_known[0])); i++) if (!strcmp(sv_known[i].id, id)) return i;
	return -1;
}

// A server's city (as a player knows it) and flag country.
static const char *SV_City(int i)
{
	int k = SV_Known(regions.items[i].id);
	return k >= 0 && sv_known[k].city ? sv_known[k].city : regions.items[i].city[0] && !isdigit((unsigned char)regions.items[i].city[0]) ? regions.items[i].city : UI_Upper(regions.items[i].id);
}

static const char *SV_Flag(int i)
{
	int k = SV_Known(regions.items[i].id);
	return k >= 0 ? sv_known[k].flag : regions.items[i].country[0] ? regions.items[i].country : regions.items[i].id;
}

static const char *SV_ContinentName(const char *id)
{
	int i;
	for (i = 0; i < (int)(sizeof(sv_continents) / sizeof(sv_continents[0])); i++) if (!strcmp(sv_continents[i].id, id)) return sv_continents[i].name;
	return UI_Upper(id);
}

// Who's searching the picked mode on a server / a continent (its ranked queue:
// the server's; the mock's its own).
static int SV_Waiting(const char *place, qbool continent)
{
	int i, n = 0;
	if (!mock) return Match_PlaceWaiting(Match_Picked() & ~MATCH_UNRANKED, place, continent);
	for (i = 0; i < (int)(sizeof(sv_mock) / sizeof(sv_mock[0])); i++) if (!strcmp(continent ? sv_mock[i].continent : sv_mock[i].id, place)) n += sv_mock[i].waiting;
	return n;
}

void Match_WatchServers(void)
{
	int i;
	if (!mock) {
		QWL_API_Regions(&regions);
		return;
	}
	regions.state = QWL_LADDER_READY;
	regions.count = min(QWL_REGIONS, (int)(sizeof(sv_mock) / sizeof(sv_mock[0])));
	for (i = 0; i < regions.count; i++) {
		strlcpy(regions.items[i].id, sv_mock[i].id, sizeof(regions.items[0].id));
		strlcpy(regions.items[i].continent, sv_mock[i].continent, sizeof(regions.items[0].continent));
		strlcpy(regions.items[i].city, sv_mock[i].city, sizeof(regions.items[0].city));
		strlcpy(regions.items[i].country, sv_mock[i].country, sizeof(regions.items[0].country));
		regions.items[i].available = !sv_mock[i].offline;
		regions.items[i].offline = sv_mock[i].offline;
	}
}

// qwl_mock servers: production's servers in place of the API's, and who's
// on them, made up (dev: the bar with a world of servers on it).
void Match_MockServers(void)
{
	mock = !mock;
	regions.count = 0;
	regions.state = QWL_LADDER_EMPTY;
	Com_Printf("qwl_mock servers: %s\n", mock ? "production's servers, made up" : "the API's");
}

qbool Match_ServersKnown(void)
{
	return regions.state == QWL_LADDER_READY && regions.count > 0;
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
	out[n].waiting = SV_Waiting(id, true);
	return n + 1;
}

// The continents with servers (down ones too: an outage shows): the web's
// four in its order, then any other as the API lists it.
int Match_ServerContinents(match_continent_t *out, int max)
{
	int n = 0, i, k;
	for (k = 0; k < (int)(sizeof(sv_continents) / sizeof(sv_continents[0])); k++)
		for (i = 0; i < regions.count; i++) if (!strcmp(SV_ContinentOf(i), sv_continents[k].id)) { n = SV_AddContinent(out, n, max, sv_continents[k].id); break; }
	for (i = 0; i < regions.count; i++) n = SV_AddContinent(out, n, max, SV_ContinentOf(i));
	return n;
}

// The continent in use's servers (available or down), the busiest first,
// then by name, the down ones last: the top is where a match is closest.
int Match_Servers(match_server_t *out, int max)
{
	const char *cont = Match_ServerContinent(), *kept = SV_Kept(cont);
	int n = 0, i, j;
	for (i = 0; i < regions.count && n < max; i++) {
		match_server_t s;
		if (strcmp(SV_ContinentOf(i), cont)) continue;
		if (!regions.items[i].available && !regions.items[i].offline) continue;
		strlcpy(s.id, regions.items[i].id, sizeof(s.id));
		strlcpy(s.city, SV_City(i), sizeof(s.city));   // (a copy: UI_Upper's a ring of buffers)
		s.flag = SV_Flag(i);
		s.available = regions.items[i].available;
		s.offline = !s.available;
		s.on = s.available && SV_InList(kept, s.id);
		s.waiting = SV_Waiting(s.id, false);
		for (j = n; j > 0; j--) {   // (insertion: down last, busiest first, then by name)
			const match_server_t *a = &out[j - 1];
			if (a->offline < s.offline || (a->offline == s.offline && (a->waiting > s.waiting || (a->waiting == s.waiting && strcasecmp(a->city, s.city) <= 0)))) break;
			out[j] = out[j - 1];
		}
		out[j] = s;
		n++;
	}
	return n;
}

// The servers the search goes out on: the continent in use's picks that can
// host now (none known yet: as kept; none at all: 0, the server's default).
int Match_QueueRegions(const char **ids, int max)
{
	char *p, *tok;
	int n = 0;
	strlcpy(sv_send, SV_Kept(Match_ServerContinent()), sizeof(sv_send));
	for (p = sv_send; (tok = strtok(p, ",")) && n < max; p = NULL) {
		int i = SV_Find(tok);
		if (regions.count && (i < 0 || !regions.items[i].available)) continue;
		ids[n++] = tok;
	}
	return n;
}

// A server's id added to a list of them ("eu,de2,...").
static void SV_Append(char *list, size_t n, const char *id)
{
	if (list[0]) strlcat(list, ",", n);
	strlcat(list, id, n);
}

// Another continent: its own picks back (what can host of them), or, never
// picked there, all its servers that can.
void Match_PickContinent(const char *id)
{
	char list[SV_SPEC] = "";
	const char *kept = SV_Kept(id);
	int i;
	if (Match_QueueState() != Q_IDLE || !strcmp(id, Match_ServerContinent())) return;
	for (i = 0; i < regions.count; i++) {
		if (!regions.items[i].available || strcmp(SV_ContinentOf(i), id) || !SV_InList(kept, regions.items[i].id)) continue;
		SV_Append(list, sizeof(list), regions.items[i].id);
	}
	if (!list[0]) {
		for (i = 0; i < regions.count; i++) {
			if (!regions.items[i].available || strcmp(SV_ContinentOf(i), id)) continue;
			SV_Append(list, sizeof(list), regions.items[i].id);
		}
	}
	if (!list[0]) return;   // (none of its servers up: it stays shown, not picked)
	SV_Keep(id, list);
}

// A server of the continent in use taken in or out of the picks (never the last).
void Match_ToggleServer(const char *id)
{
	const char *cont = Match_ServerContinent(), *kept = SV_Kept(cont);
	char list[SV_SPEC] = "";
	int i, n = 0;
	qbool on = SV_InList(kept, id);
	if (Match_QueueState() != Q_IDLE || (i = SV_Find(id)) < 0 || !regions.items[i].available) return;
	for (i = 0; i < regions.count; i++) {
		const char *r = regions.items[i].id;
		qbool keep = !strcmp(r, id) ? !on : SV_InList(kept, r) && regions.items[i].available;
		if (!keep || strcmp(SV_ContinentOf(i), cont)) continue;
		SV_Append(list, sizeof(list), r);
		n++;
	}
	if (n) SV_Keep(cont, list);
}

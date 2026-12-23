/*
The API client's network and session for the tests (fake_api.h): what
qwl_api.c (the session) and qwl_api_http.c (requests, workers, failure text)
give the rest of the client, with fixtures in place of the server. The cache,
the JSON helpers, URL text and every area's parsers are the real ones.
*/

#include "quakedef.h"
#include "qwl_api.h"
#include "qwl_api_internal.h"
#include "qwl_pool.h"
#include "fake_api.h"

char       qwla_base[256] = "https://qwleague.test";
char       qwla_host[256] = "qwleague.test";
char       qwla_session[256] = "test-session";
char       qwla_csrf[256] = "test-csrf";
qwl_me_t   qwla_me;
qwl_auth_t qwla_auth;
qbool      qwla_fetching;
SDL_mutex *qwla_mutex;
int        qwla_snap_gen;
int        qwla_session_gen;

static int threads;
static qwl_pool_t pool;
static struct { SDL_ThreadFunction fn; void *arg; } queued[256];
static int queued_n;
static const char *answer;
static size_t answer_len;
static long answer_status = 200;
static SDL_atomic_t requests;

// Where each request's fixture is: the first prefix its path starts with.
static const struct { const char *prefix, *file; } fixtures[] = {
	{ "/api/leaderboard", "leaderboard" },        { "/api/stats/players?", "stats_players" },
	{ "/api/matches/", "match" },
	{ "/api/matches", "matches" },                { "/api/season/maps", "season_maps" },
	{ "/api/seasons", "seasons" },                { "/api/season", "season" },
	{ "/api/active-games", "active" },            { "/api/upcoming", "upcoming" },
	{ "/api/queue/stats", "queue_stats" },        { "/api/regions", "regions" },
	{ "/api/system-message", "sysmsg" },          { "/api/changelog/all", "changelog_all" },
	{ "/api/changelog", "changelog_seen" },       { "/api/clips", "clips" },
	{ "/api/clans/", "clan" },                    { "/api/clans", "clans" },
	{ "/api/players/search", "find" },            { "/api/friends/requests", "friend_requests" },
	{ "/api/friends", "friends" },                { "/api/notifications", "notifications" },
	{ "/api/shop/balance", "shop" },             { "/api/shop/reward/", "reward" },
	{ "/api/shop/packs", "shop_packs" },
	{ "/api/tournaments/", "tournament" },        { "/api/tournaments", "tournaments" },
	{ "/api/sessions/", "highlights" },
	{ "/api/pings/mine", "pings_mine" },         { "/api/pings/fresh", "pings_fresh" },
	{ "/api/queue/cap-offer", "cap_offer" },
	{ "/api/custom/mine", "custom_mine" },        { "/api/custom/map-options", "custom_maps" },
	{ "/api/custom/invites/pending", "custom_pending" },
};

// A tournament's, a clan's and a player's answers by what follows their name.
static const char *Fixture(const char *path)
{
	size_t i;
	if (!strncmp(path, "/api/clans/", 11)) {
		if (!strcmp(path, "/api/clans/mine")) return "clans_mine";
		if (strstr(path, "/games?type=prac")) return "clan_pracs";
		if (strstr(path, "/games")) return "clan_games";
		if (strstr(path, "/upcoming")) return "clan_upcoming";
		if (strstr(path, "/invites")) return "clan_invites";
		if (strstr(path, "/prac-state")) return "prac_state";
		if (strstr(path, "/prac-map-options")) return "prac_maps";
	}
	if (!strncmp(path, "/api/tournaments/", 17)) {
		if (!strcmp(path, "/api/tournaments/challenges/mine")) return "challenges_mine";
		if (strstr(path, "/mine")) return "tourn_mine";
		if (strstr(path, "/standings")) return "standings";
		if (strstr(path, "/leaderboard?")) return "tourn_stats";
		if (strstr(path, "/bracket")) return "bracket";
		if (strstr(path, "/fixtures")) return "fixtures";
		if (strstr(path, "/teams")) return "teams";
	}
	if (!strncmp(path, "/api/session/", 13) && strstr(path, "/achievements")) return "session_achievements";
	if (!strncmp(path, "/api/custom/", 12) && strstr(path, "/invite-candidates")) return "custom_cands";
	if (!strncmp(path, "/api/user/", 10)) {
		if (strstr(path, "/career")) return "career";
		if (strstr(path, "/matches")) return "user_matches";
		if (strstr(path, "/achievements")) return "achievements";
		if (strstr(path, "/relics")) return "relics";
		if (strstr(path, "/clips")) return "user_clips";
		if (strstr(path, "/stats")) return "user_stats";
	}
	for (i = 0; i < sizeof(fixtures) / sizeof(fixtures[0]); i++) {
		if (!strncmp(path, fixtures[i].prefix, strlen(fixtures[i].prefix))) return fixtures[i].file;
	}
	return NULL;
}

void Fake_Start(int n)
{
	threads = n;
	qwla_mutex = SDL_CreateMutex();
	if (threads) QWL_Pool_Start(&pool, "test", threads);
}

void Fake_Answer(const char *body, size_t len)
{
	answer = body;
	answer_len = len;
	answer_status = 200;
}

void Fake_AnswerStatus(long status)
{
	answer_status = status;
}

int Fake_Requests(void)
{
	return SDL_AtomicGet(&requests);
}

static char last_body[2048];   // (threads 0 only: one job at a time)

static char last_path[512];    // (the same)

const char *Fake_LastBody(void)
{
	return last_body;
}

const char *Fake_LastPath(void)
{
	return last_path;
}

// The real one's (qwl_api_http.c): a request refused for its session. The fake
// answers what the test sets, and none of it asks who you are again.
qbool QWLA_TakeRefused(void)
{
	return false;
}

long QWLA_Request(const char *method, const char *path, const char *json_body, qbool with_session,
                  qwla_buf_t *out, qwla_cookies_t *set, char *err, size_t errn)
{
	char file[512];
	const char *name;
	FILE *f;
	size_t n;
	SDL_AtomicIncRef(&requests);
	if (!threads) {
		strlcpy(last_body, json_body ? json_body : "", sizeof(last_body));
		strlcpy(last_path, path, sizeof(last_path));
	}
	out->len = 0;
	if (answer) {
		if (answer_len > out->cap - 1) {
			strlcpy(err, "The server's answer was too big to read.", errn);
			return -1;
		}
		memcpy(out->buf, answer, answer_len);
		out->len = answer_len;
		out->buf[out->len] = '\0';
		return answer_status;
	}
	if (!(name = Fixture(path))) {
		snprintf(err, errn, "no fixture for %s", path);
		return 404;
	}
	snprintf(file, sizeof(file), "%s/%s.json", getenv("QWL_FIXTURES") ? getenv("QWL_FIXTURES") : "fixtures/api", name);
	if (!(f = fopen(file, "rb"))) {
		snprintf(err, errn, "no fixture file %s", file);
		return 404;
	}
	n = fread(out->buf, 1, out->cap - 1, f);
	if (!feof(f)) n = 0;   // (bigger than the buffer: as the real one, too big to read)
	fclose(f);
	if (!n) {
		strlcpy(err, "The server's answer was too big to read.", errn);
		return -1;
	}
	out->len = n;
	out->buf[n] = '\0';
	return 200;
}

qbool QWLA_Submit(SDL_ThreadFunction fn, void *arg)
{
	if (threads) return QWL_Pool_Submit(&pool, fn, arg);
	if (queued_n >= (int)(sizeof(queued) / sizeof(queued[0]))) return false;   // (as a full pool: the caller retries)
	queued[queued_n].fn = fn;
	queued[queued_n++].arg = arg;
	return true;
}

void Fake_Drain(void)
{
	int i;
	for (i = 0; i < queued_n; i++) queued[i].fn(queued[i].arg);   // (a job queues more: queued_n grows, they run too)
	queued_n = 0;
}

void QWLA_Error(long status, const char *body, char *err, size_t errn)
{
	QWL_API_FailText(status, body, err, errn);
}

void QWL_API_FailText(long status, const char *err, char *out, size_t n)
{
	if (status < 0) strlcpy(out, err && err[0] ? err : "no answer", n);
	else snprintf(out, n, "error %ld", status);
}

const char *QWLA_Va(char *buf, size_t n, const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(buf, n, fmt, ap);
	va_end(ap);
	return buf;
}

void QWLA_AuthFrame(void) {}
void QWLA_EventsFrame(void) {}   // (the stream: qwl_api_events.c, the network's; its wire is test_sse's)
void QWL_API_Refresh(void) {}

void QWLA_SessionChanged(void)
{
	qwla_session_gen++;
}

// Not random: distinct (a counter's bytes), which is all the tests need of it.
qbool QWLA_RandomBytes(unsigned char *out, size_t n)
{
	static unsigned counter;
	size_t i;
	counter++;
	for (i = 0; i < n; i++) out[i] = (unsigned char)(counter >> (8 * (i % 4)));
	return true;
}

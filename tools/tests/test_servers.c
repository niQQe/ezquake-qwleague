/*
The servers you can be put on (qwl_api_servers.c) and what's done about
them: your pings as the site has them, sorted, and what a hostile answer
can't get past the parser; your choice per server and who it lets in;
SETTINGS' save against the quick max ping (which lists each sends, where a
refusal is said); the ping measured again by hand, failed and stored; a raise
of your max ping offered, taken back, answered. Beside
test_api.c, on the same fake network (fake_api.c), one job at a time.
*/

#include "quakedef.h"
#include "qwl_api.h"
#include "qwl_api_internal.h"
#include "qwl_test.h"
#include "fake_api.h"
#include "../../src/qwleague/engine/api/qwl_api_pings.c"   // (a sweep's end is static: reached from here)

#define GET(call) do { call; Fake_Drain(); call; } while (0)

static void Answer(const char *body)
{
	Fake_Answer(body, body ? strlen(body) : 0);
}

// Everything held is due again: past every kind's freshness.
static void Later(void)
{
	qwl_test_clock += 3700;
}

static void MyPings(void)
{
	static qwl_my_pings_t p;
	static const char odd[] = "{\"servers\":[{\"region\":\"b\",\"ms\":-4},{\"region\":\"a;b\",\"ms\":1},{\"region\":7,\"ms\":1},"
		"{\"region\":\"a-region-too-long-to-fit\",\"ms\":1},{\"ms\":1},4,null,{\"region\":\"c\",\"ms\":1e300},{\"region\":\"\",\"ms\":1},"
		"{\"region\":\"d\",\"ms\":\"12\"},{\"region\":\"e\",\"ms\":0,\"via\":9}]}";
	json_t *many = json_pack("{s:[]}", "servers");
	char *body;
	int i, full = qwl_test_table_full;
	GET(QWL_API_MyPings("eu", &p));
	CHECK_STR(Fake_LastPath(), "/api/pings/mine?continent=eu");
	CHECK(p.state == QWL_LADDER_READY && p.count == 6);
	for (i = 1; i < p.count; i++) CHECK(p.items[i].ms < 0 || (p.items[i - 1].ms >= 0 && p.items[i - 1].ms <= p.items[i].ms));
	CHECK_STR(p.items[0].region, "se");
	CHECK(p.items[0].ms > 12.2f && p.items[0].ms < 12.4f);   // (exact, never rounded)
	CHECK_STR(p.items[0].via, "");
	CHECK_STR(p.items[1].via, "Lomma");
	CHECK(p.items[4].ms == QWL_PING_NONE && p.items[5].ms == QWL_PING_NONE);
	CHECK_STR(p.items[4].region, "pt");   // (no reading: in the API's order)

	Later();
	Answer(odd);   // b, c, d: no ping that's one; e: 0 ms
	GET(QWL_API_MyPings("eu", &p));
	CHECK(p.state == QWL_LADDER_READY && p.count == 4);
	CHECK_STR(p.items[0].region, "e");
	CHECK(p.items[0].ms == 0 && !p.items[0].via[0]);
	for (i = 1; i < p.count; i++) CHECK(p.items[i].ms == QWL_PING_NONE);

	Later();
	Answer("{\"detail\":\"x\"}");   // not a list: what was held stays
	GET(QWL_API_MyPings("eu", &p));
	CHECK(p.count == 4);

	for (i = 0; i < QWL_PINGS + 3; i++) json_array_append_new(json_object_get(many, "servers"), json_pack("{s:s, s:i}", "region", "r", "ms", i));
	body = json_dumps(many, 0);
	Later();
	Answer(body);
	GET(QWL_API_MyPings("eu", &p));
	CHECK(p.count == QWL_PINGS && qwl_test_table_full == full + 1);
	Fake_Answer(NULL, 0);
	free(body);
	json_decref(many);

	i = Fake_Requests();
	GET(QWL_API_MyPings("mars", &p));   // (no such continent: nothing asked)
	CHECK(Fake_Requests() == i);
}

static void BestPing(void)
{
	static qwl_best_ping_t b;
	GET(QWL_API_BestPing("eu", &b));
	CHECK_STR(Fake_LastPath(), "/api/pings/fresh?continent=eu");
	CHECK(b.state == QWL_LADDER_READY && b.ms == 13);
	Later();
	Answer("{\"fresh\":true,\"best_ms\":null}");   // (a server always taken)
	GET(QWL_API_BestPing("eu", &b));
	CHECK(b.state == QWL_LADDER_READY && b.ms == 0);
	Later();
	Answer("{\"fresh\":true,\"best_ms\":-5}");
	GET(QWL_API_BestPing("eu", &b));
	CHECK(b.ms == 0);
	Fake_Answer(NULL, 0);
}

static void Choices(void)
{
	static qwl_mm_prefs_t p;
	int i, full;
	char id[QWL_REGION_ID];
	memset(&p, 0, sizeof(p));
	CHECK(QWL_API_ServerChoice(&p, "se") == QWL_SRV_AUTO);
	CHECK(QWL_API_ServerChoose(&p, "se", QWL_SRV_ALWAYS) && QWL_API_ServerChoice(&p, "se") == QWL_SRV_ALWAYS);
	CHECK(QWL_API_ServerChoose(&p, "se", QWL_SRV_ALWAYS) && p.always.n == 1);   // (once)
	CHECK(QWL_API_ServerChoose(&p, "de", QWL_SRV_NEVER) && QWL_API_ServerChoose(&p, "se", QWL_SRV_NEVER));
	CHECK(p.always.n == 0 && p.never.n == 2 && QWL_API_ServerChoice(&p, "se") == QWL_SRV_NEVER);   // (off the one, on the other)
	CHECK(QWL_API_ServerChoose(&p, "de", QWL_SRV_AUTO) && p.never.n == 1);
	CHECK_STR(p.never.id[0], "se");
	strlcpy(p.always.id[p.always.n++], "se", QWL_REGION_ID);
	CHECK(QWL_API_ServerChoice(&p, "se") == QWL_SRV_NEVER);   // on both: never
	CHECK(!QWL_API_ServerChoose(&p, "a;b", QWL_SRV_ALWAYS) && !QWL_API_ServerChoose(&p, "a-region-too-long-to-fit", QWL_SRV_NEVER));

	memset(&p, 0, sizeof(p));
	full = qwl_test_table_full;
	for (i = 0; i < QWL_REGION_SET; i++) {
		snprintf(id, sizeof(id), "r%d", i);
		CHECK(QWL_API_ServerChoose(&p, id, QWL_SRV_NEVER));
	}
	CHECK(!QWL_API_ServerChoose(&p, "more", QWL_SRV_NEVER) && qwl_test_table_full == full + 1);
	CHECK(QWL_API_ServerChoice(&p, "more") == QWL_SRV_AUTO);

	CHECK(QWL_API_ServerOpen(38.0f, 38, QWL_SRV_AUTO) && !QWL_API_ServerOpen(38.2f, 38, QWL_SRV_AUTO));
	CHECK(!QWL_API_ServerOpen(QWL_PING_NONE, 250, QWL_SRV_AUTO) && QWL_API_ServerOpen(QWL_PING_NONE, 10, QWL_SRV_ALWAYS));
	CHECK(QWL_API_ServerOpen(200, 10, QWL_SRV_ALWAYS) && !QWL_API_ServerOpen(5, 38, QWL_SRV_NEVER));
	CHECK(QWL_API_PingShown(38.2f) == 39 && QWL_API_PingShown(38.0f) == 38 && QWL_API_PingShown(0) == 0);
}

// The choices who you are comes with: the ids that are ones, once each.
static void MyChoices(void)
{
	static qwl_me_t me;
	json_t *r = json_load_file("fixtures/api/me.json", 0, NULL);
	char *body = r ? json_dumps(r, 0) : NULL;
	CHECK(body && QWLA_ParseMe(body, &me));
	CHECK(me.always.n == 1 && me.never.n == 2);
	CHECK_STR(me.always.id[0], "se");
	CHECK_STR(me.never.id[1], "ny");
	free(body);
	json_decref(r);
	CHECK(QWLA_ParseMe("{\"username\":\"p\",\"allowed_regions\":[\"se\",\"se\",4,null,\"a b\",\"\",\"a-region-too-long-to-fit\",\"de\"],"
	                   "\"blocked_regions\":\"se\"}", &me));
	CHECK(me.always.n == 2 && me.never.n == 0);
	CHECK_STR(me.always.id[1], "de");
	CHECK(QWLA_ParseMe("{\"username\":\"p\"}", &me) && me.always.n == 0);   // (an API without them)
}

static void Saves(void)
{
	static qwl_mm_prefs_t p;
	static qwl_mm_t mm;
	qwl_outcome_t o;
	json_t *b;
	qwla_me.always.n = 0;
	QWL_API_SetMatchmaking("eu", 44);   // the quick one: the lists aren't its to send
	Answer("{\"username\":\"p\",\"pref_continent\":\"eu\",\"ping_cap_ms\":44,\"allowed_regions\":[\"se\"],\"blocked_regions\":[]}");
	Fake_Drain();
	CHECK_STR(Fake_LastPath(), "/api/me/matchmaking");
	b = json_loads(Fake_LastBody(), 0, NULL);
	CHECK(json_object_size(b) == 2 && json_integer_value(json_object_get(b, "ping_cap_ms")) == 44 && json_object_get(b, "continent"));
	json_decref(b);
	CHECK(qwla_me.always.n == 1);   // (the answer's)

	memset(&p, 0, sizeof(p));
	strlcpy(p.continent, "eu", sizeof(p.continent));
	p.ping_cap_ms = 38;
	QWL_API_ServerChoose(&p, "de", QWL_SRV_NEVER);
	QWL_API_ServerChoose(&p, "ny", QWL_SRV_NEVER);   // (another continent's: sent all the same)
	CHECK(QWL_API_SaveMatchmaking(&p));
	o = QWL_API_SaveOutcome();
	CHECK(o.busy == 1 && qwla_me.ping_cap_ms == 38 && qwla_me.never.n == 2 && qwla_me.always.n == 0);   // (yours at once)
	Answer("{\"username\":\"p\",\"pref_continent\":\"eu\",\"ping_cap_ms\":38,\"allowed_regions\":[],\"blocked_regions\":[\"de\",\"ny\"]}");
	Fake_Drain();
	b = json_loads(Fake_LastBody(), 0, NULL);
	CHECK(json_is_array(json_object_get(b, "allowed_regions")) && json_array_size(json_object_get(b, "allowed_regions")) == 0);   // (empty, not left out)
	CHECK(json_array_size(json_object_get(b, "blocked_regions")) == 2);
	json_decref(b);
	o = QWL_API_SaveOutcome();
	CHECK(o.busy == 0 && !o.error[0] && qwla_me.never.n == 2);

	CHECK(QWL_API_SaveMatchmaking(&p));   // refused: the save's to say, not the queue's
	Answer("{\"detail\":\"no server left\"}");
	Fake_AnswerStatus(400);
	Fake_Drain();
	o = QWL_API_SaveOutcome();
	QWL_API_Matchmaking(&mm);
	CHECK(o.busy == 0 && !mm.error[0]);
	CHECK_STR(o.error, "error 400");
	Fake_Answer(NULL, 0);

	p.ping_cap_ms = QWL_PING_CAP_MAX + 1;
	CHECK(!QWL_API_SaveMatchmaking(&p));
	p.ping_cap_ms = 38;
	p.continent[0] = '\0';
	CHECK(!QWL_API_SaveMatchmaking(&p));
}

// Measured again by hand: always asked for, fresh or not; failed, what was
// measured before stands; stored, the site's list is asked for again.
static void Remeasure(void)
{
	static qwl_pings_t p;
	static qwl_my_pings_t mine;
	int before;
	SDL_LockMutex(qwla_mutex);
	Pings_OwnLocked();
	strlcpy(pings.continent, "eu", sizeof(pings.continent));
	SDL_UnlockMutex(qwla_mutex);
	Pings_Done(qwla_session_gen);
	before = Fake_Requests();
	QWL_API_PingSweep("eu");   // (PLAY's: fresh, nothing asked)
	Fake_Drain();
	CHECK(Fake_Requests() == before);

	Answer("{\"targets\":[]}");
	QWL_API_PingRemeasure("na");
	QWL_API_PingRemeasure("eu");   // (one's on: nothing)
	QWL_API_Pings(&p);
	CHECK(p.again == QWL_REMEASURE_ON);
	CHECK_STR(p.again_continent, "na");
	Fake_Drain();
	CHECK(Fake_Requests() == before + 1);
	QWL_API_Pings(&p);
	CHECK(p.again == QWL_REMEASURE_FAILED && p.again_error[0]);
	CHECK(p.state == QWL_LADDER_READY && !p.error[0]);
	CHECK_STR(p.continent, "eu");
	Fake_Answer(NULL, 0);

	Later();
	GET(QWL_API_MyPings("eu", &mine));
	before = Fake_Requests();
	qwl_test_clock += 1;   // (past the floor between two fetches)
	GET(QWL_API_MyPings("eu", &mine));
	CHECK(Fake_Requests() == before);
	Pings_Done(qwla_session_gen);
	GET(QWL_API_MyPings("eu", &mine));
	CHECK(Fake_Requests() == before + 1);

	QWL_API_PingRemeasure("eu");   // another account before it ran: not asked, not said
	QWLA_SessionChanged();
	before = Fake_Requests();
	Fake_Drain();
	QWL_API_Pings(&p);
	CHECK(Fake_Requests() == before && p.again == QWL_REMEASURE_NONE);
}

#define OFFER_JSON "{\"offer\":{\"cap_ms\":51,\"region\":\"nl\",\"city\":\"Amsterdam\",\"mode\":\"2on2\",\"others\":3,\"lobby\":4,\"text\":\"x\"}}"

// The offer as a search finds it, as the stream changes and withdraws it, and
// what isn't one.
static void CapOffer(void)
{
	static qwl_cap_offer_t o;
	int before;
	QWLA_CapOfferEvent(OFFER_JSON);   // (nothing held yet: nothing to put it in)
	GET(QWL_API_CapOffer(&o));
	CHECK_STR(Fake_LastPath(), "/api/queue/cap-offer");
	CHECK(o.state == QWL_LADDER_READY && o.cap_ms == 44 && o.others == 7 && o.lobby == 8);
	CHECK_STR(o.region, "de");
	CHECK_STR(o.city, "Hamburg");
	CHECK_STR(o.mode, "4on4");
	CHECK_STR(o.text, "7 players are waiting for 4on4. Allow Hamburg (44 ms) for your next match?");

	before = Fake_Requests();
	QWLA_CapOfferEvent(OFFER_JSON);
	GET(QWL_API_CapOffer(&o));
	CHECK(o.cap_ms == 51 && o.others == 3 && o.lobby == 4);
	CHECK_STR(o.city, "Amsterdam");
	QWLA_CapOfferEvent("{\"offer\":null}");
	GET(QWL_API_CapOffer(&o));
	CHECK(o.state == QWL_LADDER_READY && !o.cap_ms && !o.text[0]);
	QWLA_CapOfferEvent("{\"offer\":{\"cap_ms\":-4,\"text\":\"x\"}}");
	GET(QWL_API_CapOffer(&o));
	CHECK(!o.cap_ms);
	QWLA_CapOfferEvent("{\"offer\":{\"cap_ms\":44,\"region\":\"a;b\",\"others\":9,\"lobby\":8,\"text\":7}}");
	GET(QWL_API_CapOffer(&o));
	CHECK(o.cap_ms == 44 && !o.region[0] && !o.others && !o.lobby && !o.text[0]);
	CHECK(Fake_Requests() == before);   // (the stream's: nothing asked)

	qwl_test_clock += 1;   // (past the floor between two fetches)
	QWLA_CapOfferEvent("not json");   // asked for instead
	GET(QWL_API_CapOffer(&o));
	CHECK(Fake_Requests() == before + 1 && o.cap_ms == 44 && o.others == 7);

	qwl_test_clock += 1;
	QWL_API_CapOfferRenew();   // another search: the last one's never shown
	QWL_API_CapOffer(&o);
	CHECK(!o.cap_ms);
	Fake_Drain();
	QWL_API_CapOffer(&o);
	CHECK(Fake_Requests() == before + 2 && o.cap_ms == 44);
}

// Your answer: what's sent, the offer gone at once, a refusal said.
static void CapOfferAnswer(void)
{
	static qwl_cap_offer_t o;
	int gen = QWL_API_CapOfferOutcome().error_gen;
	GET(QWL_API_CapOffer(&o));
	Answer("{\"ok\":true}");
	QWL_API_CapOfferAccept(44);
	QWL_API_CapOffer(&o);
	CHECK(!o.cap_ms && QWL_API_CapOfferOutcome().busy == 1);
	Fake_Drain();
	CHECK_STR(Fake_LastPath(), "/api/queue/cap-offer/accept");
	CHECK_STR(Fake_LastBody(), "{\"cap_ms\":44}");
	CHECK(!QWL_API_CapOfferOutcome().busy && QWL_API_CapOfferOutcome().error_gen == gen);

	QWLA_CapOfferEvent(OFFER_JSON);
	QWL_API_CapOfferDecline();
	QWL_API_CapOffer(&o);
	CHECK(!o.cap_ms);
	Fake_Drain();
	CHECK_STR(Fake_LastPath(), "/api/queue/cap-offer/decline");
	CHECK(QWL_API_CapOfferOutcome().error_gen == gen);

	QWLA_CapOfferEvent(OFFER_JSON);
	Fake_AnswerStatus(409);   // withdrawn before the yes got there
	QWL_API_CapOfferAccept(51);
	Fake_Drain();
	CHECK(QWL_API_CapOfferOutcome().error_gen == gen + 1 && QWL_API_CapOfferOutcome().error[0]);
	Fake_AnswerStatus(200);
	Answer("{\"offer\":null}");
	qwl_test_clock += 1;
	GET(QWL_API_CapOffer(&o));   // (asked again after the answer)
	CHECK_STR(Fake_LastPath(), "/api/queue/cap-offer");
	CHECK(!o.cap_ms);
	Fake_Answer(NULL, 0);
}

int main(void)
{
	Fake_Start(0);
	QWLA_PingsInit();
	qwla_me.id = 1;
	MyPings();
	BestPing();
	Choices();
	MyChoices();
	Saves();
	CapOffer();
	CapOfferAnswer();
	Remeasure();
	return QWL_TEST_END();
}

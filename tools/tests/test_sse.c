/*
qwl_api_sse.c: the event stream's wire. Events read whole from any split of
the bytes (every one tried), each line end the spec allows, comments, fields
we don't use; and the hostile cases — a NUL, a line or an event longer than
what's kept, a name we don't keep — each dropped whole while the events
around them still come through (fuzz_sse.c fuzzes the lot).
*/

#include "quakedef.h"
#include "qwl_api.h"
#include "qwl_api_internal.h"
#include "qwl_test.h"

#define GOT_MAX 8

static struct { int n; char type[GOT_MAX][QWLA_SSE_TYPE]; char data[GOT_MAX][QWLA_SSE_DATA]; } got;
static qwla_sse_t sse;

static void Emit(const char *type, const char *data, void *ctx)
{
	(void)ctx;
	if (got.n >= GOT_MAX) return;
	strlcpy(got.type[got.n], type, sizeof(got.type[0]));
	strlcpy(got.data[got.n], data, sizeof(got.data[0]));
	got.n++;
}

// s fed in pieces of `step` bytes (0: all at once), from a fresh parser.
static void Feed(const char *s, size_t len, size_t step)
{
	size_t i;
	memset(&got, 0, sizeof(got));
	QWLA_SseReset(&sse);
	if (!step) step = len ? len : 1;
	for (i = 0; i < len; i += step) QWLA_SseFeed(&sse, s + i, min(step, len - i), Emit, NULL);
}

// s gives exactly one event, type / data, however it's split.
static void One(const char *s, const char *type, const char *data)
{
	size_t step, len = strlen(s);
	for (step = 0; step <= len; step++) {
		Feed(s, len, step);
		CHECK(got.n == 1);
		CHECK_STR(got.type[0], type);
		CHECK_STR(got.data[0], data);
	}
}

static void None(const char *s, size_t len)
{
	Feed(s, len, 0);
	CHECK(got.n == 0);
}

static void Plain(void)
{
	One("event: dm\ndata: {\"a\":1}\n\n", "dm", "{\"a\":1}");
	One("event: dm\r\ndata: x\r\n\r\n", "dm", "x");                 // CR LF
	One("event: dm\rdata: x\r\r", "dm", "x");                       // CR alone
	One(": connected\n\nevent: dm\ndata: x\n\n", "dm", "x");        // the server's first comment, its keepalive
	One("data: x\n\n", "message", "x");                             // no name: the spec's default
	One("event:dm\ndata:x\n\n", "dm", "x");                         // no space after the colon
	One("event: dm\ndata:  x\n\n", "dm", " x");                     // only one space is the separator's
	One("event: dm\ndata: a\ndata: b\n\n", "dm", "a\nb");           // lines of data joined
	One("event: dm\ndata\n\n", "dm", "");                           // a field with no colon: an empty value
	One("id: 7\nretry: 100\nevent: dm\nfoo: bar\ndata: x\n\n", "dm", "x");   // fields we don't use
	One("event: a\nevent: dm\ndata: x\n\n", "dm", "x");             // the last name stands
	None("event: dm\n\n", 11);                                      // no data: nothing
	None("event: dm\ndata: x\n", 18);                               // not finished
	None(":keepalive\n\n", 12);
}

static void Several(void)
{
	static const char s[] = "event: a\ndata: 1\n\nevent: b\ndata: 2\n\ndata: 3\n\n";
	Feed(s, sizeof(s) - 1, 1);
	CHECK(got.n == 3);
	CHECK_STR(got.type[0], "a");
	CHECK_STR(got.data[1], "2");
	CHECK_STR(got.type[2], "message");   // (a name doesn't carry over to the next event)
	CHECK_STR(got.data[2], "3");
}

// Each case dropped whole, and the event after it read as ever.
static void Hostile(void)
{
	static char big[QWLA_SSE_DATA * 2 + 64];
	static const char after[] = "event: ok\ndata: y\n\n";
	static const char nul[] = "event: dm\ndata: a\0b\n\nevent: ok\ndata: y\n\n";
	static const char crlf_nul[] = "event: dm\r\0\ndata: x\n\nevent: ok\ndata: y\n\n";
	const char *bad_names[] = { "event: d m\n", "event: dm!\n", "event: \n", "event: aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\n", "event: d\xc3\xa9\n" };
	size_t i, n;

	Feed(nul, sizeof(nul) - 1, 0);
	CHECK(got.n == 1);
	CHECK_STR(got.type[0], "ok");
	Feed(crlf_nul, sizeof(crlf_nul) - 1, 0);
	CHECK(got.n == 1);
	CHECK_STR(got.type[0], "ok");

	for (i = 0; i < sizeof(bad_names) / sizeof(bad_names[0]); i++) {
		n = (size_t)snprintf(big, sizeof(big), "%sdata: x\n\n%s", bad_names[i], after);
		Feed(big, n, 0);
		CHECK(got.n == 1);
		CHECK_STR(got.type[0], "ok");
	}

	// one line longer than what's kept
	n = (size_t)snprintf(big, sizeof(big), "event: dm\ndata: ");
	memset(big + n, 'x', QWLA_SSE_DATA + 32);
	n += QWLA_SSE_DATA + 32;
	n += (size_t)snprintf(big + n, sizeof(big) - n, "\n\n%s", after);
	Feed(big, n, 7);
	CHECK(got.n == 1);
	CHECK_STR(got.type[0], "ok");

	// lines that fit, adding up to more than an event keeps
	n = (size_t)snprintf(big, sizeof(big), "event: dm\n");
	while (n + 1100 < QWLA_SSE_DATA + 1200) {
		n += (size_t)snprintf(big + n, sizeof(big) - n, "data: ");
		memset(big + n, 'x', 1000);
		n += 1000;
		big[n++] = '\n';
	}
	n += (size_t)snprintf(big + n, sizeof(big) - n, "\n%s", after);
	Feed(big, n, 0);
	CHECK(got.n == 1);
	CHECK_STR(got.type[0], "ok");

	// the most an event keeps, exactly: whole
	n = (size_t)snprintf(big, sizeof(big), "event: dm\ndata: ");
	memset(big + n, 'x', QWLA_SSE_DATA - 2);   // (its '\n' and NUL take the rest)
	n += QWLA_SSE_DATA - 2;
	n += (size_t)snprintf(big + n, sizeof(big) - n, "\n\n");
	Feed(big, n, 0);
	CHECK(got.n == 1);
	CHECK(strlen(got.data[0]) == QWLA_SSE_DATA - 2);
}

int main(void)
{
	Plain();
	Several();
	Hostile();
	return QWL_TEST_END();
}

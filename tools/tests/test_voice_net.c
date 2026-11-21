/*
Voice's wire, the part with nothing of the OS's (qwl_voice_net.c, included
here so its replay window can be reached): the 64-packet replay window, which
WELCOME a session takes, and the body writers and readers every message goes
through. The AES-GCM sealing and the session key's HMAC are Windows'
(bcrypt) and are exercised there, against a relay (tools/voice/qwl_voice_probe.c).
*/

#define QWLV_STANDALONE
#include "../../src/qwleague/engine/qwl_voice_net.c"
#include "qwl_test.h"

static void Window(void)
{
	qwlv_net_t n;
	memset(&n, 0, sizeof(n));
	CHECK(Accept(&n, 100));            // the first, whatever it is
	CHECK(!Accept(&n, 100));           // replayed
	CHECK(Accept(&n, 101));
	CHECK(Accept(&n, 99));             // late, inside the window
	CHECK(!Accept(&n, 99));            // ...once
	CHECK(Accept(&n, 101 - 63));       // the oldest the window holds
	CHECK(!Accept(&n, 101 - 64));      // just out of it
	CHECK(Accept(&n, 101 + 1000));     // far ahead: the window jumps
	CHECK(!Accept(&n, 101));           // and what was in it is now too old
	CHECK(Accept(&n, 101 + 1000 - 1));
	CHECK(Accept(&n, 0xffffffffffffffffull));   // the counter's end
	CHECK(!Accept(&n, 0xffffffffffffffffull));
}

// A WELCOME's echoed HELLO counter: only one newer than the session's own
// WELCOME answered, and never one not sent yet (a replayed old WELCOME, or a
// made-up one, can't swap the session back).
static void WelcomeFresh(void)
{
	qwlv_net_t n;
	memset(&n, 0, sizeof(n));
	n.hello_ctr = 1000;                // our HELLOs so far
	CHECK(Welcome_Fresh(&n, 1000));    // the newest HELLO's answer
	CHECK(Welcome_Fresh(&n, 990));     // an earlier one's, nothing taken yet
	CHECK(!Welcome_Fresh(&n, 1001));   // a HELLO we never sent
	CHECK(!Welcome_Fresh(&n, 0));
	n.welcomed = 995;                  // the session's WELCOME answered 995
	CHECK(!Welcome_Fresh(&n, 995));    // ...that one again
	CHECK(!Welcome_Fresh(&n, 990));    // ...an older one, replayed
	CHECK(Welcome_Fresh(&n, 996));     // a resent HELLO's answer
}

// A new session: its counters start over, the replay window too.
static void SessionStart(void)
{
	qwlv_net_t n;
	unsigned char sn[QWLV_RAND];
	memset(&n, 0, sizeof(n));
	memset(sn, 7, sizeof(sn));
	n.ctr = 50;
	CHECK(Accept(&n, 40));
	Session_Start(&n, sn);
	CHECK(n.session && n.ctr == 0 && !memcmp(n.sn, sn, QWLV_RAND));
	CHECK(Accept(&n, 1));              // the new session's first: a fresh window
	CHECK(!Accept(&n, 1));
}

static void RoundTrip(void)
{
	unsigned char buf[64];
	char s[8];
	qwlv_w_t w = { buf, 0, sizeof(buf), 0 };
	qwlv_r_t r;
	QWLV_W8(&w, 0xab);
	QWLV_W16(&w, 0x1234);
	QWLV_W64(&w, 0x0102030405060708ull);
	QWLV_WStr(&w, "hello world");
	CHECK(!w.bad);
	r.b = buf; r.len = w.len; r.pos = 0; r.bad = 0;
	CHECK(QWLV_R8(&r) == 0xab);
	CHECK(QWLV_R16(&r) == 0x1234);
	CHECK(QWLV_R64(&r) == 0x0102030405060708ull);
	QWLV_RStr(&r, s, sizeof(s));        // cut to fit, read past whole
	CHECK_STR(s, "hello w");
	CHECK(!r.bad && r.pos == r.len);
	CHECK(QWLV_R8(&r) == 0 && r.bad);   // past the end: 0, marked bad
}

static void Overflow(void)
{
	unsigned char buf[4], big[300];
	qwlv_w_t w = { buf, 0, sizeof(buf), 0 };
	qwlv_r_t r;
	char s[4];
	QWLV_W64(&w, 1);
	CHECK(w.bad && w.len == 4);         // never past cap
	w.len = 0; w.bad = 0;
	QWLV_WBytes(&w, buf, -1);
	CHECK(w.bad && w.len == 0);
	memset(big, 'x', sizeof(big));
	big[0] = 200;                       // a string longer than what's left
	r.b = big; r.len = 10; r.pos = 0; r.bad = 0;
	QWLV_RStr(&r, s, sizeof(s));
	CHECK(r.bad && strlen(s) == 3);
	r.b = big; r.len = 0; r.pos = 0; r.bad = 0;
	CHECK(QWLV_R64(&r) == 0 && r.bad);
}

int main(void)
{
	Window();
	WelcomeFresh();
	SessionStart();
	RoundTrip();
	Overflow();
	return QWL_TEST_END();
}

/*
Voice's wire, the part with nothing of the OS's (qwl_voice_net.c, included
here so its replay window can be reached): the 64-packet replay window, and
the body writers and readers every message goes through. The AES-GCM sealing
is Windows' (bcrypt) and is exercised there, against a relay.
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
	RoundTrip();
	Overflow();
	return QWL_TEST_END();
}

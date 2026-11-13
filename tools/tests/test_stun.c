/*
The STUN ping (qwl_stun.c): the Binding request's bytes, what passes for an
answer (outside data: anything short, of another type, without the cookie,
or with a body longer than the packet is refused), the median, and a whole
sweep over loopback against a responder that answers as qwfwd does (and one
target that can't be pinged at all), its progress said each round.
*/

#include <string.h>
#include <SDL_atomic.h>
#include <SDL_thread.h>
#include "../../src/qwleague/engine/qwl_stun.c"   // (its protocol's helpers are static: reached from here)
#include "qwl_test.h"

#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#include <poll.h>

static void Request(void)
{
	static const unsigned char want[QWL_STUN_LEN] = { 0x00, 0x01, 0x00, 0x00, 0x21, 0x12, 0xa4, 0x42, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12 };
	unsigned char req[QWL_STUN_LEN], id[12] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12 }, got[12];
	Stun_Request(req, id);
	CHECK(!memcmp(req, want, sizeof(want)));
	CHECK(!Stun_Reply(req, sizeof(req), got));   // a request isn't an answer
}

static void Reply(void)
{
	unsigned char pkt[32] = { 0x01, 0x01, 0x00, 0x0c, 0x21, 0x12, 0xa4, 0x42, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 7 }, id[12];
	CHECK(Stun_Reply(pkt, 32, id) && id[0] == 9 && id[11] == 7);   // a success with a 12-byte attribute
	CHECK(!Stun_Reply(pkt, 31, id));          // its body longer than what came
	CHECK(!Stun_Reply(pkt, QWL_STUN_LEN - 1, id));
	pkt[3] = 0x0a;
	CHECK(!Stun_Reply(pkt, 32, id));          // a body not in 4-byte words
	pkt[3] = 0;
	CHECK(Stun_Reply(pkt, QWL_STUN_LEN, id));
	pkt[1] = 0x11;
	CHECK(!Stun_Reply(pkt, QWL_STUN_LEN, id));   // an error answer
	pkt[1] = 0x01;
	pkt[5] = 0;
	CHECK(!Stun_Reply(pkt, QWL_STUN_LEN, id));   // no magic cookie
}

static void Median(void)
{
	float a[] = { 30, 10, 20 }, b[] = { 4, 1, 3, 2 }, one[] = { 7 };
	CHECK(Stun_Median(a, 3) == 20);
	CHECK(Stun_Median(b, 4) == 2.5f);
	CHECK(Stun_Median(one, 1) == 7);
	CHECK(Stun_Median(a, 0) == -1);
}

// qwfwd's part: every Binding request on its socket answered, till told to stop.
static SDL_atomic_t responder_stop;
static int Responder(void *p)
{
	int s = *(int *)p;
	unsigned char b[64];
	while (!SDL_AtomicGet(&responder_stop)) {
		struct sockaddr_in from;
		socklen_t fl = sizeof(from);
		struct pollfd pf = { s, POLLIN, 0 };
		ssize_t n;
		if (poll(&pf, 1, 20) <= 0) continue;
		n = recvfrom(s, b, sizeof(b), 0, (struct sockaddr *)&from, &fl);
		if (n != QWL_STUN_LEN || b[0] != 0 || b[1] != 1) continue;
		b[1] = 0x01;
		b[0] = 0x01;
		sendto(s, b, QWL_STUN_LEN, 0, (struct sockaddr *)&from, fl);
	}
	return 0;
}

static int progress_calls, progress_last;
static void Progress(void *ctx, int done, int total)
{
	(void)ctx;
	progress_calls++;
	progress_last = done == total ? done : -1;
}

static void Loopback(void)
{
	struct sockaddr_in a;
	socklen_t al = sizeof(a);
	int s = socket(AF_INET, SOCK_DGRAM, 0), answered;
	qwl_stun_target_t t[2];
	qwl_stun_result_t r[2];
	qwl_stun_sweep_t sw;
	SDL_Thread *th;
	char err[96] = "";
	memset(&a, 0, sizeof(a));
	a.sin_family = AF_INET;
	a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	CHECK(s >= 0 && !bind(s, (struct sockaddr *)&a, sizeof(a)) && !getsockname(s, (struct sockaddr *)&a, &al));
	th = SDL_CreateThread(Responder, "stun responder", &s);
	CHECK(th != NULL);
	strcpy(t[0].host, "127.0.0.1");
	t[0].port = ntohs(a.sin_port);
	strcpy(t[1].host, "127.0.0.1");
	t[1].port = 0;   // can't be pinged: no answer, and no wait on it
	sw.targets = t;
	sw.n = 2;
	sw.progress = Progress;
	sw.ctx = NULL;
	answered = QWL_Stun_Measure(&sw, r, err, sizeof(err));
	CHECK(answered == 1);
	CHECK(r[0].replies == QWL_STUN_PROBES - 1 && r[0].probes == QWL_STUN_PROBES - 1);
	CHECK(r[0].median_ms >= 0 && r[0].median_ms < 50);
	CHECK(r[1].median_ms < 0 && r[1].replies == 0);
	CHECK(progress_calls == QWL_STUN_PROBES && progress_last == QWL_STUN_PROBES);
	sw.n = 33;
	CHECK(QWL_Stun_Measure(&sw, r, err, sizeof(err)) == -1 && err[0]);   // more than it takes: refused, said why
	SDL_AtomicSet(&responder_stop, 1);
	SDL_WaitThread(th, NULL);
	close(s);
}

int main(void)
{
	Request();
	Reply();
	Median();
	Loopback();
	return QWL_TEST_END();
}

/*
QWLeague: the STUN ping to qwfwd on each game server (qwl_stun.h).

A round sends one Binding request to every target from the one socket, then
reads the answers until each has one or the round's time is up; a round late
answer is the last round's and isn't counted. The transaction id says which
round and which target a request was (with this sweep's nonce round them),
and an answer counts only from that target's address.
*/

#include "qwl_stun.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
typedef SOCKET stun_sock_t;
#else
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>
typedef int stun_sock_t;
#define INVALID_SOCKET (-1)
#define closesocket    close
#endif

#define STUN_RESOLVE_MS 3000.0   // the hosts resolved for at most this long all told (one that hangs can't hold the sweep)
#define STUN_TIMEOUT_MS 1000.0   // a round's answers waited for this long (the website's TIMEOUT_MS)
#define STUN_GAP_MS     50       // ...and this long between rounds (its GAP_MS)
#define STUN_BINDING    0x0001   // the message types: a Binding request...
#define STUN_SUCCESS    0x0101   // ...and its success answer
#define STUN_PKT_MAX    548      // an answer read at most this long (STUN's own floor for what fits a path)
#define STUN_SEND_TRIES 3        // a request interrupted on its way out sent again this many times at most

static const unsigned char stun_cookie[4] = { 0x21, 0x12, 0xa4, 0x42 };   // RFC 5389's magic cookie

// The protocol (RFC 5389): a Binding request with transaction id `id` into
// req; whether pkt[0..len) is a Binding success answering one, its
// transaction id into id (outside data: anything else is false); the
// median of xs[0..n) (sorted in place; -1 when n is 0). The tests reach them
// by including this file.
static void Stun_Request(unsigned char req[QWL_STUN_LEN], const unsigned char id[12])
{
	req[0] = STUN_BINDING >> 8;
	req[1] = STUN_BINDING & 0xff;
	req[2] = req[3] = 0;   // no attributes
	memcpy(req + 4, stun_cookie, 4);
	memcpy(req + 8, id, 12);
}

static int Stun_Reply(const unsigned char *pkt, int len, unsigned char id[12])
{
	int body;
	if (len < QWL_STUN_LEN) return 0;
	body = pkt[2] << 8 | pkt[3];
	if ((pkt[0] << 8 | pkt[1]) != STUN_SUCCESS || body % 4 || body > len - QWL_STUN_LEN || memcmp(pkt + 4, stun_cookie, 4)) return 0;
	memcpy(id, pkt + 8, 12);
	return 1;
}

static float Stun_Median(float *xs, int n)
{
	int i, j;
	if (n <= 0) return -1;
	for (i = 1; i < n; i++) {   // (insertion: a handful of samples)
		float v = xs[i];
		for (j = i; j > 0 && xs[j - 1] > v; j--) xs[j] = xs[j - 1];
		xs[j] = v;
	}
	return n % 2 ? xs[n / 2] : (xs[n / 2 - 1] + xs[n / 2]) / 2;
}

// ---------------------------------------------------------------------------
// the platform

static double Stun_Ms(void)   // a monotonic clock, in ms
{
#ifdef _WIN32
	LARGE_INTEGER f, c;
	QueryPerformanceFrequency(&f);
	QueryPerformanceCounter(&c);
	return f.QuadPart ? (double)c.QuadPart * 1000.0 / (double)f.QuadPart : 0;
#else
	struct timespec ts;
	if (clock_gettime(CLOCK_MONOTONIC, &ts)) return 0;   // (never on Linux for this clock; a zero clock only spoils the times)
	return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
#endif
}

static void Stun_Sleep(int ms)
{
#ifdef _WIN32
	Sleep(ms);
#else
	struct timespec ts = { ms / 1000, (ms % 1000) * 1000000L };
	while (nanosleep(&ts, &ts) && errno == EINTR) {}
#endif
}

// Whether the socket has something to read within ms: 1 yes, 0 not in
// time, -1 the wait itself failed.
static int Stun_Wait(stun_sock_t s, double ms)
{
#ifdef _WIN32
	fd_set rd;
	struct timeval tv;
	FD_ZERO(&rd);
	FD_SET(s, &rd);
	tv.tv_sec = (long)(ms / 1000);
	tv.tv_usec = (long)((ms - tv.tv_sec * 1000.0) * 1000);
	return select(0, &rd, NULL, NULL, &tv) == SOCKET_ERROR ? -1 : FD_ISSET(s, &rd) ? 1 : 0;
#else
	struct pollfd p;
	int r;
	p.fd = s;
	p.events = POLLIN;
	r = poll(&p, 1, (int)(ms + 0.999));
	return r < 0 ? (errno == EINTR ? 0 : -1) : r > 0;
#endif
}

static int Stun_NonBlocking(stun_sock_t s)
{
#ifdef _WIN32
	u_long on = 1;
	return ioctlsocket(s, FIONBIO, &on) == 0;
#else
	int fl = fcntl(s, F_GETFL, 0);
	return fl >= 0 && fcntl(s, F_SETFL, fl | O_NONBLOCK) == 0;
#endif
}

// A host's IPv4 address and port into a (false: it doesn't resolve).
static int Stun_Resolve(const qwl_stun_target_t *t, struct sockaddr_in *a)
{
	struct addrinfo hints, *res = NULL;
	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_INET;
	hints.ai_socktype = SOCK_DGRAM;
	if (t->port <= 0 || t->port > 65535 || getaddrinfo(t->host, NULL, &hints, &res) || !res) return 0;
	if (res->ai_addrlen < sizeof(*a)) { freeaddrinfo(res); return 0; }
	memcpy(a, res->ai_addr, sizeof(*a));
	a->sin_port = htons((unsigned short)t->port);
	freeaddrinfo(res);
	return 1;
}

// ---------------------------------------------------------------------------
// the sweep

typedef struct {
	stun_sock_t sock;
	unsigned char nonce[10];
	int n;
	struct sockaddr_in addr[QWL_STUN_MAX];
	int ok[QWL_STUN_MAX];            // resolved
	int answered[QWL_STUN_MAX];      // this round
	int any[QWL_STUN_MAX];           // ever (the warm-up's too)
	double sent[QWL_STUN_MAX];       // this round's request (Stun_Ms)
	float samples[QWL_STUN_MAX][QWL_STUN_PROBES - 1];
	int nsamples[QWL_STUN_MAX];
} stun_run_t;

static void Stun_Id(const stun_run_t *r, int round, int i, unsigned char id[12])
{
	memcpy(id, r->nonce, 4);
	id[4] = (unsigned char)round;
	id[5] = (unsigned char)i;
	memcpy(id + 6, r->nonce + 4, 6);
}

// Whether the socket's last call failed for a reason worth trying again
// (interrupted, nothing there yet; on Windows an ICMP "unreachable" an
// earlier send drew, said as WSAECONNRESET).
static int Stun_Again(void)
{
#ifdef _WIN32
	int e = WSAGetLastError();
	return e == WSAEINTR || e == WSAEWOULDBLOCK || e == WSAECONNRESET;
#else
	return errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK || errno == ECONNREFUSED;
#endif
}

// Round `round`'s requests, one to every target that resolved: how many went.
static int Stun_SendOne(const stun_run_t *r, int i, const unsigned char req[QWL_STUN_LEN])
{
	int tries;
	for (tries = 0; tries < STUN_SEND_TRIES; tries++) {   // (one datagram: whole or not at all; interrupted, again)
		const struct sockaddr *to = (const struct sockaddr *)&r->addr[i];
		if (sendto(r->sock, (const char *)req, QWL_STUN_LEN, 0, to, sizeof(r->addr[i])) == QWL_STUN_LEN) return 1;
		if (!Stun_Again()) return 0;
	}
	return 0;
}

static int Stun_Send(stun_run_t *r, int round)
{
	unsigned char req[QWL_STUN_LEN], id[12];
	int i, sent = 0;
	for (i = 0; i < r->n; i++) {
		r->answered[i] = 0;
		if (!r->ok[i]) continue;
		Stun_Id(r, round, i, id);
		Stun_Request(req, id);
		r->sent[i] = Stun_Ms();
		if (Stun_SendOne(r, i, req)) sent++;
		else r->answered[i] = 1;   // (not sent: nothing to wait for)
	}
	return sent;
}

// Which target an answer of round `round` from `from` is (-1: none of this round's).
static int Stun_Match(const stun_run_t *r, const unsigned char *pkt, int len, const struct sockaddr_in *from, int round)
{
	unsigned char id[12], want[12];
	int i;
	if (!Stun_Reply(pkt, len, id) || id[4] != round || id[5] >= r->n) return -1;
	i = id[5];
	Stun_Id(r, round, i, want);
	if (memcmp(id, want, 12) || r->answered[i]) return -1;
	if (from->sin_addr.s_addr != r->addr[i].sin_addr.s_addr || from->sin_port != r->addr[i].sin_port) return -1;   // (only from where it went)
	return i;
}

// Round `round`'s answers read till each target has one or the time's up.
static void Stun_Collect(stun_run_t *r, int round, int pending)
{
	double deadline = Stun_Ms() + STUN_TIMEOUT_MS, left;
	unsigned char pkt[STUN_PKT_MAX];
	while (pending > 0 && (left = deadline - Stun_Ms()) > 0) {
		struct sockaddr_in from;
		socklen_t fl = sizeof(from);
		int len, i, w = Stun_Wait(r->sock, left);
		double at;
		if (w < 0) return;
		if (w == 0) continue;   // (the time's up, or a signal: the loop's test says which)
		len = (int)recvfrom(r->sock, (char *)pkt, sizeof(pkt), 0, (struct sockaddr *)&from, &fl);
		at = Stun_Ms();
		if (len < 0) {
			if (Stun_Again()) continue;
			return;   // (the socket itself broken: what came is what there is)
		}
		if ((i = Stun_Match(r, pkt, len, &from, round)) < 0) continue;
		r->answered[i] = r->any[i] = 1;
		pending--;
		if (round > 0) r->samples[i][r->nsamples[i]++] = (float)(at - r->sent[i]);
	}
}

static void Stun_Results(stun_run_t *r, qwl_stun_result_t *out)
{
	int i;
	for (i = 0; i < r->n; i++) {
		float med = r->nsamples[i] >= QWL_STUN_MIN_REPLIES ? Stun_Median(r->samples[i], r->nsamples[i]) : -1;
		out[i].replies = r->nsamples[i];
		out[i].probes = QWL_STUN_PROBES - 1;
		out[i].median_ms = med >= 0 ? (float)((int)(med * 10 + 0.5f)) / 10 : -1;   // (to a tenth of a ms, as the website rounds)
	}
}

static void Stun_Nonce(stun_run_t *r)   // (matching answers to requests, not a secret: the clock and an address do)
{
	unsigned long long v = (unsigned long long)(Stun_Ms() * 1000.0) ^ (unsigned long long)(size_t)r;
	int i;
	for (i = 0; i < (int)sizeof(r->nonce); i++) {
		v = v * 6364136223846793005ull + 1442695040888963407ull;
		r->nonce[i] = (unsigned char)(v >> 56);
	}
}

// The sweep itself, the network up.
static int Stun_Run(const qwl_stun_sweep_t *s, qwl_stun_result_t *out, char *err, size_t errn)
{
	stun_run_t *r;
	int i, round, answered = 0;
	if (s->n < 0 || s->n > QWL_STUN_MAX) { snprintf(err, errn, "Too many servers to ping (%d)", s->n); return -1; }
	if (!(r = calloc(1, sizeof(*r)))) { snprintf(err, errn, "Out of memory"); return -1; }
	r->n = s->n;
	r->sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	if (r->sock == INVALID_SOCKET || !Stun_NonBlocking(r->sock)) {
		snprintf(err, errn, "No UDP socket for the ping");
		if (r->sock != INVALID_SOCKET) closesocket(r->sock);
		free(r);
		return -1;
	}
	Stun_Nonce(r);
	{
		double until = Stun_Ms() + STUN_RESOLVE_MS;
		for (i = 0; i < r->n; i++) r->ok[i] = Stun_Ms() < until && Stun_Resolve(&s->targets[i], &r->addr[i]);
	}
	for (round = 0; round < QWL_STUN_PROBES; round++) {
		Stun_Collect(r, round, Stun_Send(r, round));
		if (s->progress) s->progress(s->ctx, round + 1, QWL_STUN_PROBES);
		if (round + 1 < QWL_STUN_PROBES) Stun_Sleep(STUN_GAP_MS);
	}
	Stun_Results(r, out);
	for (i = 0; i < r->n; i++) answered += r->any[i];
	closesocket(r->sock);
	free(r);
	return answered;
}

int QWL_Stun_Measure(const qwl_stun_sweep_t *s, qwl_stun_result_t *out, char *err, size_t errn)
{
#ifdef _WIN32
	WSADATA wsa;
	int n;
	if (WSAStartup(MAKEWORD(2, 2), &wsa)) { snprintf(err, errn, "No network (WSAStartup)"); return -1; }
	n = Stun_Run(s, out, err, errn);
	WSACleanup();   // (the engine's own WSAStartup keeps it up: these count)
	return n;
#else
	return Stun_Run(s, out, err, errn);
#endif
}

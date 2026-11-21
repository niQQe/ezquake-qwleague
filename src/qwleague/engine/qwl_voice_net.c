/*
In-client voice: the wire — one UDP socket to the relay, AES-128-GCM over
every packet, the replay window, the body encoding. Siblings and the unit's
shape: qwl_voice_internal.h.

Packets (all integers little-endian; docs/voice.md in the backend is the
spec). HELLO, sealed under the ticket's key (the API's), carries the ticket
in the clear and this connection's random bytes (cn):

  u8 1 | u8 version | u16 len | ticket | cn[16] | u64 counter | AES-GCM(u8 flags) | tag

WELCOME answers with the relay's (sn); from then on everything is sealed
under the session's own key, HMAC-SHA256(ticket key, "qwl-voice-session." cn
sn)[:16], new for every connection, so its counters start at 1 and no nonce
repeats however often a ticket comes back:

  u8 2 | u16 sid | sn[16] | u64 counter | AES-GCM(u64 HELLO counter echoed, body) | tag
  u8 type | u16 sid | u64 counter | AES-GCM(body) | tag            (the rest)

The header is the associated data; the nonce 'Q' 'W' dir 0 | u64 counter
with dir 'C' up and 'S' down, so the two directions never reuse a nonce
under one key. The relay lets a session in only once a packet sealed under
its key proves it; a WELCOME is taken only if it answers a HELLO newer than
the session's own.

Windows only for now (the crypto is the OS's, bcrypt); elsewhere QWLV_Open
says so and voice stays off.
*/

#define QWLV_STANDALONE
#include "qwl_voice_internal.h"

#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <bcrypt.h>
#ifndef STATUS_SUCCESS
#define STATUS_SUCCESS ((NTSTATUS)0x00000000L)
#endif
#else
typedef void *BCRYPT_KEY_HANDLE;   // (no crypto here: the calls below refuse)
#endif

struct qwlv_net_s {
#ifdef _WIN32
	SOCKET sock;
	BCRYPT_ALG_HANDLE alg, hmac;     // AES-GCM; HMAC-SHA256 (the session's key)
#endif
	BCRYPT_KEY_HANDLE tkey, key;     // the ticket's (HELLO); the session's (NULL till a WELCOME)
	unsigned char traw[16];          // the ticket's key, the session key's root (wiped at close)
	unsigned char cn[QWLV_RAND], sn[QWLV_RAND];   // ours, the relay's: the session's key
	int sid, session;                // ...and whether there is one
	unsigned long long hello_ctr;    // ours under the ticket's key: from random, climbing
	unsigned long long welcomed;     // the HELLO counter the session's WELCOME answered
	unsigned long long ctr;          // ours under the session's key: from 1
	unsigned long long hi, bits;     // the replay window over theirs
	int any;
};

static void Put16(unsigned char *p, unsigned v) { p[0] = v & 255; p[1] = (v >> 8) & 255; }
static void Put64(unsigned char *p, unsigned long long v)
{
	int i;
	for (i = 0; i < 8; i++) p[i] = (unsigned char)(v >> (8 * i));
}
static unsigned long long Get64(const unsigned char *p)
{
	unsigned long long v = 0;
	int i;
	for (i = 7; i >= 0; i--) v = v << 8 | p[i];
	return v;
}

// a 64-packet sliding window over the relay's counters
static int Accept(qwlv_net_t *n, unsigned long long c)
{
	unsigned long long d;
	if (!n->any) {
		n->any = 1;
		n->hi = c;
		n->bits = 1;
		return 1;
	}
	if (c > n->hi) {
		d = c - n->hi;
		n->bits = d >= 64 ? 1 : (n->bits << d | 1);
		n->hi = c;
		return 1;
	}
	d = n->hi - c;
	if (d >= 64 || (n->bits >> d) & 1) return 0;
	n->bits |= 1ull << d;
	return 1;
}

// A WELCOME's echoed HELLO counter: newer than the session's own WELCOME
// answered, and not one we haven't sent (a replayed old WELCOME is neither).
static int Welcome_Fresh(const qwlv_net_t *n, unsigned long long echo)
{
	return echo > n->welcomed && echo <= n->hello_ctr;
}

// A new session's key: the replay window and our counter start over (the
// relay's counter under it starts at 1).
static void Session_Start(qwlv_net_t *n, const unsigned char sn[QWLV_RAND])
{
	memcpy(n->sn, sn, QWLV_RAND);
	n->session = 1;
	n->ctr = 0;
	n->any = 0;
	n->hi = n->bits = 0;
}

#ifdef _WIN32

static void Nonce(unsigned char n[12], char dir, unsigned long long ctr)
{
	memset(n, 0, 12);
	n[0] = 'Q';
	n[1] = 'W';
	n[2] = (unsigned char)dir;
	Put64(n + 4, ctr);
}

static int Seal(BCRYPT_KEY_HANDLE key, const unsigned char *aad, int aadn, char dir, unsigned long long ctr,
                const unsigned char *pt, int ptn, unsigned char *out)
{
	BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info;
	unsigned char nonce[12], dummy[1] = { 0 };
	ULONG got = 0;
	Nonce(nonce, dir, ctr);
	BCRYPT_INIT_AUTH_MODE_INFO(info);
	info.pbNonce = nonce;
	info.cbNonce = 12;
	info.pbAuthData = (PUCHAR)aad;
	info.cbAuthData = aadn;
	info.pbTag = out + ptn;
	info.cbTag = QWLV_TAG;
	// bcrypt wants a non-NULL buffer even for an empty body
	if (BCryptEncrypt(key, ptn ? (PUCHAR)pt : dummy, ptn, &info, NULL, 0, ptn ? out : dummy, ptn, &got, 0) != STATUS_SUCCESS) return -1;
	return ptn + QWLV_TAG;
}

static int OpenSealed(BCRYPT_KEY_HANDLE key, const unsigned char *aad, int aadn, char dir, unsigned long long ctr,
                      const unsigned char *ct, int ctn, unsigned char *out)
{
	BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info;
	unsigned char nonce[12], tag[QWLV_TAG], dummy[1] = { 0 };
	ULONG got = 0;
	int len = ctn - QWLV_TAG;
	// cppcheck-suppress knownConditionTrueFalse ; the callers check today, this guards the next one
	if (len < 0) return -1;
	Nonce(nonce, dir, ctr);
	memcpy(tag, ct + len, QWLV_TAG);
	BCRYPT_INIT_AUTH_MODE_INFO(info);
	info.pbNonce = nonce;
	info.cbNonce = 12;
	info.pbAuthData = (PUCHAR)aad;
	info.cbAuthData = aadn;
	info.pbTag = tag;
	info.cbTag = QWLV_TAG;
	if (BCryptDecrypt(key, len ? (PUCHAR)ct : dummy, len, &info, NULL, 0, len ? out : dummy, len, &got, 0) != STATUS_SUCCESS) return -1;
	return len;
}

static void Key_Free(BCRYPT_KEY_HANDLE k)
{
	if (k) BCryptDestroyKey(k);
}

// The session's key from the ticket's and both sides' random bytes, as an
// AES-GCM key into *out (the caller's: Key_Free); 0 when bcrypt refused.
static int Session_Key(qwlv_net_t *n, const unsigned char sn[QWLV_RAND], BCRYPT_KEY_HANDLE *out)
{
	static const char label[] = "qwl-voice-session.";
	BCRYPT_HASH_HANDLE h = NULL;
	unsigned char mac[32];
	// (the casts: bcrypt's inputs aren't const; the key: the MAC's first 16 bytes, AES-128's)
	int ok =BCryptCreateHash(n->hmac, &h, NULL, 0, n->traw, sizeof(n->traw), 0) == STATUS_SUCCESS
	         && BCryptHashData(h, (PUCHAR)label, sizeof(label) - 1, 0) == STATUS_SUCCESS
	         && BCryptHashData(h, n->cn, QWLV_RAND, 0) == STATUS_SUCCESS
	         && BCryptHashData(h, (PUCHAR)sn, QWLV_RAND, 0) == STATUS_SUCCESS
	         && BCryptFinishHash(h, mac, sizeof(mac), 0) == STATUS_SUCCESS
	         && BCryptGenerateSymmetricKey(n->alg, out, NULL, 0, mac, 16, 0) == STATUS_SUCCESS;
	if (h) BCryptDestroyHash(h);
	SecureZeroMemory(mac, sizeof(mac));
	return ok;
}

qwlv_net_t *QWLV_Open(const char *host, int port, const unsigned char key[16], char *err, size_t errn)
{
	static int wsa = 0;
	struct addrinfo hints, *res = NULL;
	char portstr[16];
	u_long nb = 1;
	int buf = 1 << 18;
	qwlv_net_t *n;

	if (!wsa) {
		WSADATA d;
		if (WSAStartup(MAKEWORD(2, 2), &d) != 0) {
			snprintf(err, errn, "Networking didn't start.");
			return NULL;
		}
		wsa = 1;
	}
	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_INET;   // IPv4: what the relay is reached on
	hints.ai_socktype = SOCK_DGRAM;
	snprintf(portstr, sizeof(portstr), "%d", port);
	if (getaddrinfo(host, portstr, &hints, &res) != 0 || !res) {
		snprintf(err, errn, "Couldn't find the voice server (%s).", host);
		return NULL;
	}
	if (!(n = (qwlv_net_t *)calloc(1, sizeof(*n)))) {
		snprintf(err, errn, "Out of memory.");
		freeaddrinfo(res);
		return NULL;
	}
	// HELLO's counter starts at random in the low 2^63: every connection of a
	// ticket shares its key, and a start from the clock could repeat (set
	// back, or the same tick); climbing from there it never wraps. cn: this
	// connection's half of its session's key.
	if (BCryptGenRandom(NULL, (PUCHAR)&n->hello_ctr, sizeof(n->hello_ctr), BCRYPT_USE_SYSTEM_PREFERRED_RNG) != STATUS_SUCCESS
	    || BCryptGenRandom(NULL, n->cn, QWLV_RAND, BCRYPT_USE_SYSTEM_PREFERRED_RNG) != STATUS_SUCCESS) {
		snprintf(err, errn, "Voice encryption isn't available on this system.");
		freeaddrinfo(res);
		free(n);
		return NULL;
	}
	n->hello_ctr >>= 1;
	n->sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	if (n->sock == INVALID_SOCKET || connect(n->sock, res->ai_addr, (int)res->ai_addrlen) != 0) {
		snprintf(err, errn, "Couldn't open a connection to the voice server.");
		freeaddrinfo(res);
		if (n->sock != INVALID_SOCKET) closesocket(n->sock);
		free(n);
		return NULL;
	}
	freeaddrinfo(res);
	ioctlsocket(n->sock, FIONBIO, &nb);
	setsockopt(n->sock, SOL_SOCKET, SO_RCVBUF, (const char *)&buf, sizeof(buf));
	memcpy(n->traw, key, sizeof(n->traw));   // (QWLV_Close wipes it, on every path from here)
	if (BCryptOpenAlgorithmProvider(&n->alg, BCRYPT_AES_ALGORITHM, NULL, 0) != STATUS_SUCCESS
	    || BCryptSetProperty(n->alg, BCRYPT_CHAINING_MODE, (PUCHAR)BCRYPT_CHAIN_MODE_GCM, sizeof(BCRYPT_CHAIN_MODE_GCM), 0) != STATUS_SUCCESS
	    || BCryptGenerateSymmetricKey(n->alg, &n->tkey, NULL, 0, (PUCHAR)key, 16, 0) != STATUS_SUCCESS
	    || BCryptOpenAlgorithmProvider(&n->hmac, BCRYPT_SHA256_ALGORITHM, NULL, BCRYPT_ALG_HANDLE_HMAC_FLAG) != STATUS_SUCCESS) {
		snprintf(err, errn, "Voice encryption isn't available on this system.");
		QWLV_Close(n);
		return NULL;
	}
	return n;
}

void QWLV_Close(qwlv_net_t *n)
{
	if (!n) return;
	Key_Free(n->key);
	Key_Free(n->tkey);
	if (n->hmac) BCryptCloseAlgorithmProvider(n->hmac, 0);
	if (n->alg) BCryptCloseAlgorithmProvider(n->alg, 0);
	SecureZeroMemory(n->traw, sizeof(n->traw));
	if (n->sock != INVALID_SOCKET) closesocket(n->sock);
	free(n);
}

static int Raw(qwlv_net_t *n, const unsigned char *p, int len)
{
	return send(n->sock, (const char *)p, len, 0) == len;
}

static int RawRecv(qwlv_net_t *n, unsigned char *p, int cap)
{
	int got = recv(n->sock, (char *)p, cap, 0);
	return got > 0 ? got : 0;   // WSAEWOULDBLOCK, and ICMP-unreachable resets: nothing to read
}

#else

qwlv_net_t *QWLV_Open(const char *host, int port, const unsigned char key[16], char *err, size_t errn)
{
	snprintf(err, errn, "Voice chat is Windows-only for now.");
	return NULL;
}
void QWLV_Close(qwlv_net_t *n) { free(n); }
static void Key_Free(BCRYPT_KEY_HANDLE k) { }
static int Seal(BCRYPT_KEY_HANDLE key, const unsigned char *aad, int aadn, char dir, unsigned long long ctr,
                const unsigned char *pt, int ptn, unsigned char *out) { return -1; }
static int OpenSealed(BCRYPT_KEY_HANDLE key, const unsigned char *aad, int aadn, char dir, unsigned long long ctr,
                      const unsigned char *ct, int ctn, unsigned char *out) { return -1; }
static int Session_Key(qwlv_net_t *n, const unsigned char sn[QWLV_RAND], BCRYPT_KEY_HANDLE *out) { return 0; }
static int Raw(qwlv_net_t *n, const unsigned char *p, int len) { return 0; }
static int RawRecv(qwlv_net_t *n, unsigned char *p, int cap) { return 0; }

#endif

void QWLV_SetSid(qwlv_net_t *n, int sid)
{
	n->sid = sid;
}

int QWLV_SendHello(qwlv_net_t *n, const char *ticket, unsigned flags)
{
	unsigned char pkt[QWLV_MAXPKT], f = (unsigned char)flags;
	int tl = (int)strlen(ticket), off, s;
	if (tl > QWLV_TICKET_MAX) return 0;
	pkt[0] = QWLV_HELLO;
	pkt[1] = QWLV_PROTO;
	Put16(pkt + 2, tl);
	memcpy(pkt + 4, ticket, tl);
	memcpy(pkt + 4 + tl, n->cn, QWLV_RAND);
	off = 4 + tl + QWLV_RAND;
	Put64(pkt + off, ++n->hello_ctr);
	s = Seal(n->tkey, pkt, off + 8, 'C', n->hello_ctr, &f, 1, pkt + off + 8);
	return s > 0 && Raw(n, pkt, off + 8 + s);
}

int QWLV_Send(qwlv_net_t *n, int type, const qwlv_w_t *body)
{
	unsigned char pkt[QWLV_MAXPKT];
	int s;
	if (!n->session || body->bad || QWLV_HDR + body->len + QWLV_TAG > QWLV_MAXPKT) return 0;
	pkt[0] = (unsigned char)type;
	Put16(pkt + 1, n->sid);
	Put64(pkt + 3, ++n->ctr);
	s = Seal(n->key, pkt, QWLV_HDR, 'C', n->ctr, body->b, body->len, pkt + QWLV_HDR);
	return s > 0 && Raw(n, pkt, QWLV_HDR + s);
}

// A WELCOME (got bytes at pkt) opened into body, without its echoed counter:
// its length, or -1 when it's forged, stale or replayed. Its sn is the
// session's (a resent WELCOME) or starts a new one, under a key made from it.
static int Recv_Welcome(qwlv_net_t *n, const unsigned char *pkt, int got, unsigned char *body)
{
	const unsigned char *sn = pkt + 3;
	unsigned long long ctr, echo;
	BCRYPT_KEY_HANDLE k = NULL;
	int same, out;
	if (got < QWLV_WHDR + 8 + QWLV_TAG) return -1;
	same = n->session && !memcmp(sn, n->sn, QWLV_RAND);
	if (!same && !Session_Key(n, sn, &k)) return -1;
	ctr = Get64(pkt + 3 + QWLV_RAND);
	out = OpenSealed(same ? n->key : k, pkt, QWLV_WHDR, 'S', ctr, pkt + QWLV_WHDR, got - QWLV_WHDR, body);
	echo = out >= 8 ? Get64(body) : 0;
	if (out < 8 || !Welcome_Fresh(n, echo)) {
		Key_Free(k);
		return -1;
	}
	if (!same) {
		Key_Free(n->key);
		n->key = k;
		Session_Start(n, sn);
	}
	if (!Accept(n, ctr)) return -1;   // (a new session's window is empty: only a resent one's can refuse)
	n->welcomed = echo;
	memmove(body, body + 8, out - 8);
	return out - 8;
}

int QWLV_Recv(qwlv_net_t *n, unsigned char *body, int *len)
{
	unsigned char pkt[QWLV_MAXPKT + 1];
	unsigned long long ctr;
	int got, out;
	for (;;) {
		got = RawRecv(n, pkt, sizeof(pkt));
		if (got <= 0) return 0;
		if (got >= 5 && pkt[0] == QWLV_BYE && pkt[1] == 0 && pkt[2] == 0 && pkt[3] == QWLV_BYE_REJECTED) {
			int sl = pkt[4] < got - 5 ? pkt[4] : got - 5;   // refused in the clear: sid 0, unsealed
			memcpy(body, pkt + 5, sl);
			body[sl] = 0;
			*len = sl;
			return -1;
		}
		if (pkt[0] == QWLV_WELCOME) {
			if ((out = Recv_Welcome(n, pkt, got, body)) < 0) continue;
			*len = out;
			return QWLV_WELCOME;
		}
		if (!n->session || got < QWLV_HDR + QWLV_TAG) continue;
		ctr = Get64(pkt + 3);
		out = OpenSealed(n->key, pkt, QWLV_HDR, 'S', ctr, pkt + QWLV_HDR, got - QWLV_HDR, body);
		if (out < 0 || !Accept(n, ctr)) continue;   // forged, stale or replayed: as if never sent
		*len = out;
		return pkt[0];
	}
}

void QWLV_W8(qwlv_w_t *w, unsigned v)
{
	if (w->len < w->cap) w->b[w->len++] = (unsigned char)v;
	else w->bad = 1;
}
void QWLV_W16(qwlv_w_t *w, unsigned v)
{
	QWLV_W8(w, v);
	QWLV_W8(w, v >> 8);
}
void QWLV_W64(qwlv_w_t *w, unsigned long long v)
{
	int i;
	for (i = 0; i < 8; i++) QWLV_W8(w, (unsigned)(v >> (8 * i)) & 255);
}
void QWLV_WStr(qwlv_w_t *w, const char *s)
{
	int l = (int)strlen(s);
	if (l > 255) l = 255;
	QWLV_W8(w, l);
	QWLV_WBytes(w, (const unsigned char *)s, l);
}
void QWLV_WBytes(qwlv_w_t *w, const unsigned char *p, int n)
{
	if (n < 0 || w->len + n > w->cap) {
		w->bad = 1;
		return;
	}
	memcpy(w->b + w->len, p, n);
	w->len += n;
}

unsigned QWLV_R8(qwlv_r_t *r)
{
	if (r->pos >= r->len) {
		r->bad = 1;
		return 0;
	}
	return r->b[r->pos++];
}
unsigned QWLV_R16(qwlv_r_t *r)
{
	unsigned lo = QWLV_R8(r);
	return lo | QWLV_R8(r) << 8;
}
unsigned QWLV_R32(qwlv_r_t *r)
{
	unsigned lo = QWLV_R16(r);
	return lo | QWLV_R16(r) << 16;
}
unsigned long long QWLV_R64(qwlv_r_t *r)
{
	unsigned long long lo = QWLV_R32(r);
	return lo | (unsigned long long)QWLV_R32(r) << 32;
}
// A string into out (cap > 0), cut to fit; the reader moves past all of it.
void QWLV_RStr(qwlv_r_t *r, char *out, size_t cap)
{
	size_t l = QWLV_R8(r), i, keep = l < cap ? l : cap - 1;
	for (i = 0; i < l; i++) {
		unsigned c = QWLV_R8(r);
		if (i < keep) out[i] = (char)c;
	}
	out[keep] = 0;
}

/*
qwl_voice_probe — the client's voice wire (src/qwleague/engine/qwl_voice_net.c)
on its own, against a running relay: join with a ticket, switch to a channel,
send a fake talk spurt and report what comes back (the echo bot replays it).
Proves the C and Go sides agree on the protocol and the crypto without a game.

  x86_64-w64-mingw32-gcc -O2 -I../../src/qwleague/engine qwl_voice_probe.c \
      ../../src/qwleague/engine/qwl_voice_net.c -lws2_32 -lbcrypt -o qwl_voice_probe.exe
  qwl_voice_probe.exe <host> <port> <ticket> <base64 key> [channel]

A ticket and key: `qwl-voice ticket` on the relay's host (backend/voice-go).
*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#define QWLV_STANDALONE
#include "qwl_voice_internal.h"

// Standard base64 into out (cap bytes); its length, or -1 when it isn't base64 or doesn't fit.
static int B64(const char *s, unsigned char *out, int cap)
{
	static const char a[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	int n = 0, bits = 0;
	unsigned acc = 0;
	for (; *s && *s != '='; s++) {
		const char *p = strchr(a, *s);
		if (!p) return -1;
		acc = (acc << 6 | (unsigned)(p - a)) & 0xffffff;
		bits += 6;
		if (bits >= 8) {
			bits -= 8;
			if (n == cap) return -1;
			out[n++] = (unsigned char)(acc >> bits);
		}
	}
	return n;
}

int main(int argc, char **argv)
{
	unsigned char key[16], body[QWLV_MAXPKT + 1], wb[256];
	char err[128], name[64], ch[32];
	qwlv_net_t *n;
	int t, len, i, sid = 0, voices = 0, rosters = 0;
	DWORD start;
	if (argc < 5 || B64(argv[4], key, sizeof(key)) != 16) {
		fprintf(stderr, "usage: qwl_voice_probe host port ticket key [channel]\n");
		return 2;
	}
	n = QWLV_Open(argv[1], atoi(argv[2]), key, err, sizeof(err));
	if (!n) { fprintf(stderr, "open: %s\n", err); return 1; }
	QWLV_SendHello(n, argv[3], 0);
	for (start = GetTickCount(); GetTickCount() - start < 2000 && !sid; Sleep(5)) {
		while ((t = QWLV_Recv(n, body, &len)) != 0) {
			qwlv_r_t r = { body, len, 0, 0 };
			if (t < 0) { fprintf(stderr, "rejected: %s\n", body); return 1; }
			if (t == QWLV_WELCOME) {
				sid = QWLV_R16(&r);
				QWLV_RStr(&r, name, sizeof(name));
				QWLV_RStr(&r, ch, sizeof(ch));
				printf("WELCOME sid=%d room=%s channel=%s caps=%u\n", sid, name, ch, QWLV_R8(&r));
				QWLV_SetSid(n, sid);
			}
		}
	}
	if (!sid) { fprintf(stderr, "no WELCOME\n"); return 1; }
	if (argc > 5) {
		qwlv_w_t w = { wb, 0, sizeof(wb), 0 };
		QWLV_WStr(&w, argv[5]);
		QWLV_Send(n, QWLV_CHANNEL, &w);
		Sleep(200);
	}
	for (i = 0; i < 25; i++) {   // half a second of "speech"
		qwlv_w_t w = { wb, 0, sizeof(wb), 0 };
		QWLV_W16(&w, i + 1);
		QWLV_W8(&w, i == 24 ? QWLV_V_END : 0);
		QWLV_WStr(&w, "fake-opus-frame");
		QWLV_Send(n, QWLV_VOICE, &w);
		Sleep(20);
	}
	{ qwlv_w_t w = { wb, 0, sizeof(wb), 0 }; QWLV_W64(&w, 1234567); QWLV_Send(n, QWLV_PING, &w); }
	for (start = GetTickCount(); GetTickCount() - start < 3500; Sleep(5)) {
		while ((t = QWLV_Recv(n, body, &len)) > 0) {
			qwlv_r_t r = { body, len, 0, 0 };
			if (t == QWLV_ROSTER) {
				int c = QWLV_R8(&r), k;
				rosters++;
				printf("ROSTER %d:", c);
				for (k = 0; k < c; k++) {
					unsigned s = QWLV_R16(&r), u = QWLV_R32(&r), f = QWLV_R8(&r);
					QWLV_RStr(&r, ch, sizeof(ch));
					QWLV_RStr(&r, name, sizeof(name));
					printf(" [%u uid%u f%u %s %s]", s, u, f, ch, name);
				}
				printf("\n");
			} else if (t == QWLV_PONG) {
				unsigned long long v = QWLV_R64(&r);
				printf("PONG %lu rx=%u\n", (unsigned long)v, QWLV_R32(&r));
			} else if (t == QWLV_VOICE) {
				voices++;
			}
		}
	}
	printf("voice frames back: %d, rosters: %d\n", voices, rosters);
	{ qwlv_w_t w = { wb, 0, sizeof(wb), 0 }; QWLV_W8(&w, QWLV_BYE_LEFT); QWLV_WStr(&w, ""); QWLV_Send(n, QWLV_BYE, &w); }
	QWLV_Close(n);
	return voices > 0 ? 0 : 3;
}

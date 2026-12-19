/*
qwl_host_io.c: the host's helpers with nothing of the engine's — numbers
from outside text (a server's info keys, a map's entities, our files, KTX's
countdown), and files written whole. The numbers' edges (past the range, past
what the type holds, not numbers at all, NaN and infinity), the countdown's
(KTX's own text, either charset, the gold digits, every truncation, every
byte after the word) and the replace's (over a file there, from one that isn't).
*/

#include "quakedef.h"
#include "qwl_host.h"
#include "qwl_test.h"

#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void Ints(void)
{
	int v = 7;
	CHECK(QWL_ParseInt("15 min left", 0, 100, &v) && v == 15);   // what follows the number ignored
	CHECK(QWL_ParseInt("  -3", -5, 5, &v) && v == -3);
	v = 7;
	CHECK(!QWL_ParseInt("", 0, 100, &v) && v == 7);              // none: untouched
	CHECK(!QWL_ParseInt("abc", 0, 100, &v) && v == 7);
	CHECK(!QWL_ParseInt("101", 0, 100, &v) && v == 7);           // out of lo..hi
	CHECK(!QWL_ParseInt("-1", 0, 100, &v) && v == 7);
	CHECK(!QWL_ParseInt("99999999999999999999", 0, 2147483647, &v) && v == 7);   // past a long
	CHECK(QWL_ParseInt("2147483647", 0, 2147483647, &v) && v == 2147483647);
}

static void Floats(void)
{
	float f[3] = { 9, 9, 9 };
	CHECK(QWL_ParseFloats("1 -2.5 3", f, 3) == 3 && f[0] == 1 && f[1] == -2.5f && f[2] == 3);
	CHECK(QWL_ParseFloats("4 5", f, 3) == 2 && f[0] == 4 && f[1] == 5 && f[2] == 3);   // (the rest untouched)
	CHECK(QWL_ParseFloats("6 x 7", f, 3) == 1 && f[0] == 6);                           // the first that isn't one ends it
	CHECK(QWL_ParseFloats("1e39", f, 3) == 0);                                         // past what a float holds
	CHECK(QWL_ParseFloats("nan", f, 3) == 0 && QWL_ParseFloats("inf", f, 3) == 0);
	CHECK(QWL_ParseFloats("", f, 3) == 0);
	CHECK(QWL_ParseFloats("1 2 3 4", f, 2) == 2);                                      // at most n
}

// KTX's countdown as it prints it (PrintCountdown: "%s: %2s\n\n\n", then the
// match's settings): the word in the red charset (each byte's high bit
// set), a plain colon, the number in gold digits (the digit + 146), a single
// one padded to two.
static void Countdown(void)
{
	static const char ktx[] = "\xc3\xef\xf5\xee\xf4\xe4\xef\xf7\xee:  \x93\n\n\nDeathmatch  3\n";   // "Countdown:  1" and what's under it
	char buf[32];
	size_t n;
	int c;
	CHECK(QWL_ParseCountdown(ktx) == 1);
	CHECK(QWL_ParseCountdown("\xc3\xef\xf5\xee\xf4\xe4\xef\xf7\xee: \x93\x97\n\n\n") == 15);   // two digits: no padding
	CHECK(QWL_ParseCountdown("Countdown: 10") == 10);                    // plain text, plain digits
	CHECK(QWL_ParseCountdown("COUNTDOWN:3") == 3);                       // any case, no space
	CHECK(QWL_ParseCountdown("countdown: \x94\x92") == 20);              // the gold digits
	CHECK(QWL_ParseCountdown("Countdown: 999") == 999);
	CHECK(QWL_ParseCountdown("Countdown: 1234") == 0);                   // a digit too many: no countdown's
	CHECK(QWL_ParseCountdown("Countdown: 0") == 0);                      // no second
	CHECK(QWL_ParseCountdown("Countdown:") == 0 && QWL_ParseCountdown("Countdown: x") == 0);
	CHECK(QWL_ParseCountdown("") == 0 && QWL_ParseCountdown("The countdown: 5") == 0);   // only at its start
	for (n = 0; n <= strlen("Countdown:  "); n++) {                      // every truncation short of its number: none, nothing read past it
		char *cut = (char *)malloc(n + 1);
		if (!cut) { CHECK(!"memory"); return; }
		memcpy(cut, ktx, n);
		cut[n] = '\0';
		CHECK(QWL_ParseCountdown(cut) == 0);
		free(cut);
	}
	for (c = 1; c < 256; c++) {                                          // every byte after the word: a digit of either kind, or none
		int plain = c & 0x7f, digit = plain >= '0' && plain <= '9' ? plain - '0' : plain >= 18 && plain <= 27 ? plain - 18 : 0;
		snprintf(buf, sizeof(buf), "Countdown:%c", c);
		CHECK(QWL_ParseCountdown(buf) == digit);
	}
}

// KTX's warmup on a matchmade server as it prints it (mm_prewar_think:
// G_cp2all, plain text, once a second).
static void Warmup(void)
{
	static const char ktx[] = "WARMUP - type \"ready\"\n\n2 / 4 ready\n\nstarts in 4:59";
	qwl_warmup_t w = { -1, -1, -1 }, was;
	size_t n;
	CHECK(QWL_ParseWarmup(ktx, &w) && w.ready == 2 && w.total == 4 && w.secs == 4 * 60 + 59);
	CHECK(QWL_ParseWarmup("warmup - TYPE \"READY\" 0 / 2 ready starts in 0:05", &w) && w.ready == 0 && w.secs == 5);   // any case, any gaps
	CHECK(QWL_ParseWarmup("\xd7\xc1\xd2\xcd\xd5\xd0 - type \"ready\"\n\n8 / 8 ready\n\nstarts in 10:00", &w) && w.secs == 600);   // the red charset
	CHECK(QWL_ParseWarmup("WARMUP - type \"ready\"\n\n1 / 2 ready\n\nstarts in 999:59", &w) && w.secs == 999 * 60 + 59);
	was = w;
	CHECK(!QWL_ParseWarmup("WARMUP - type \"ready\"\n\n3 / 2 ready\n\nstarts in 1:00", &w));    // more ready than there are
	CHECK(!QWL_ParseWarmup("WARMUP - type \"ready\"\n\n0 / 0 ready\n\nstarts in 1:00", &w));    // no one
	CHECK(!QWL_ParseWarmup("WARMUP - type \"ready\"\n\n1 / 2 ready\n\nstarts in 1:60", &w));    // no 60th second
	CHECK(!QWL_ParseWarmup("WARMUP - type \"ready\"\n\n1 / 2 ready\n\nstarts in 1:5", &w));     // one digit
	CHECK(!QWL_ParseWarmup("WARMUP - type \"ready\"\n\n1 / 2 ready\n\nstarts in 1:055", &w));   // three
	CHECK(!QWL_ParseWarmup("WARMUP - type \"ready\"\n\n1 / 2 ready\n\nstarts in 1000:00", &w)); // a digit too many
	CHECK(!QWL_ParseWarmup("WARMUP - type \"ready\"\n\n1/2 ready\n\nstarts in 1:00", &w));      // no gaps round the slash
	CHECK(!QWL_ParseWarmup("Countdown: 5", &w) && !QWL_ParseWarmup("", &w));
	CHECK(w.ready == was.ready && w.total == was.total && w.secs == was.secs);                   // refused: untouched
	for (n = 0; n < strlen(ktx); n++) {                                  // every truncation: none, nothing read past it
		char *cut = (char *)malloc(n + 1);
		if (!cut) { CHECK(!"memory"); return; }
		memcpy(cut, ktx, n);
		cut[n] = '\0';
		CHECK(!QWL_ParseWarmup(cut, &w));                                 // (cut after the seconds' first digit too: one short)
		free(cut);
	}
}

// KTX's word on readiness (PlayerReady / PlayerBreak: "%s %s\n", the name,
// then redtext("is ready") — its letters' high bit set, its spaces plain;
// off a matchmade server, a team and a tag after it).
static void Ready(void)
{
	static const char ready[] = "Locust \xe9\xf3 \xf2\xe5\xe1\xe4\xf9\n";               // "Locust is ready"
	static const char unready[] = "Javve \xe9\xf3 \xee\xef\xf4 \xf2\xe5\xe1\xe4\xf9\n";  // "Javve is not ready"
	char name[32], tiny[4], buf[64];
	size_t n;
	CHECK(QWL_ParseReady(ready, name, sizeof(name)) == 1 && !strcmp(name, "Locust"));
	CHECK(QWL_ParseReady(unready, name, sizeof(name)) == 0 && !strcmp(name, "Javve"));
	CHECK(QWL_ParseReady("Locust \xe9\xf3 \xf2\xe5\xe1\xe4\xf9 \x90red\x91 - qwl\n", name, sizeof(name)) == 1);   // a team and tag after it
	CHECK(QWL_ParseReady("\xcc\xef\xe3 is a b \xe9\xf3 \xf2\xe5\xe1\xe4\xf9\n", name, sizeof(name)) == 1
	      && !strcmp(name, "\xcc\xef\xe3 is a b"));                                    // a coloured name with spaces in it
	CHECK(QWL_ParseReady("Bob \xe9\xf3 \xf2\xe5\xe1\xe4\xf9 \xe9\xf3 \xee\xef\xf4 \xf2\xe5\xe1\xe4\xf9\n", name, sizeof(name)) == 0
	      && !strcmp(name, "Bob \xe9\xf3 \xf2\xe5\xe1\xe4\xf9"));                     // a name with the words in it: all name
	strlcpy(name, "untouched", sizeof(name));
	CHECK(QWL_ParseReady("Locust is ready\n", name, sizeof(name)) == -1);              // plain words: a player's say, not KTX's
	CHECK(QWL_ParseReady("\xe9\xf3 \xf2\xe5\xe1\xe4\xf9\n", name, sizeof(name)) == -1); // no name
	CHECK(QWL_ParseReady(" \xe9\xf3 \xf2\xe5\xe1\xe4\xf9\n", name, sizeof(name)) == -1);
	CHECK(QWL_ParseReady("Locust \xe9\xf3 \xf2\xe5\xe1\xe4\xf9x\n", name, sizeof(name)) == -1);   // more of a word after it
	CHECK(QWL_ParseReady("", name, sizeof(name)) == -1 && !strcmp(name, "untouched"));
	CHECK(QWL_ParseReady(ready, tiny, sizeof(tiny)) == -1);                            // a name that doesn't fit: refused
	for (n = 0; n < sizeof(ready) - 2; n++) {                                          // every truncation short of its last letter: none, nothing read past it
		char *cut = (char *)malloc(n + 1);
		if (!cut) { CHECK(!"memory"); return; }
		memcpy(cut, ready, n);
		cut[n] = '\0';
		CHECK(QWL_ParseReady(cut, name, sizeof(name)) == -1);
		free(cut);
	}
	snprintf(buf, sizeof(buf), "%s", ready);
	buf[strlen(buf) - 1] = '\0';                                                       // no newline: still one
	CHECK(QWL_ParseReady(buf, name, sizeof(name)) == 1);
}

// path's contents into buf ("" none).
static void Read(const char *path, char *buf, size_t n)
{
	FILE *f = fopen(path, "rb");
	size_t got = f ? fread(buf, 1, n - 1, f) : 0;
	buf[got] = '\0';
	if (f) fclose(f);
}

static qbool Write(const char *path, const char *text)
{
	FILE *f = fopen(path, "wb");
	qbool ok;
	if (!f) return false;
	ok = fwrite(text, 1, strlen(text), f) == strlen(text) && QWL_Host_FlushFile(f);
	return fclose(f) == 0 && ok;
}

static void Replace(void)
{
	char dir[] = "/tmp/qwl_host_XXXXXX", tmp[64], to[64], buf[32];
	if (!mkdtemp(dir)) { CHECK(!"a folder to work in"); return; }
	snprintf(tmp, sizeof(tmp), "%s/f.tmp", dir);
	snprintf(to, sizeof(to), "%s/f", dir);
	CHECK(Write(tmp, "one") && QWL_Host_ReplaceFile(tmp, to));
	Read(to, buf, sizeof(buf));
	CHECK_STR(buf, "one");
	CHECK(access(tmp, F_OK) != 0);                                 // moved, not copied
	CHECK(Write(tmp, "two") && QWL_Host_ReplaceFile(tmp, to));     // over the one there
	Read(to, buf, sizeof(buf));
	CHECK_STR(buf, "two");
	CHECK(!QWL_Host_ReplaceFile(tmp, to));                         // from one that isn't: false, `to` as it was
	Read(to, buf, sizeof(buf));
	CHECK_STR(buf, "two");
	remove(to);
	rmdir(dir);
}

int main(void)
{
	Ints();
	Floats();
	Countdown();
	Warmup();
	Ready();
	Replace();
	return QWL_TEST_END();
}

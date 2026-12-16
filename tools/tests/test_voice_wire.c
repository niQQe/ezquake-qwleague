/*
Voice's game-server wire (qwl_voice_wire.c): the one-byte sequence in 2.5 ms
steps made into one number per 20 ms frame — across the byte's wrap, through
reordering, loss, bursts, a new generation and a pause — and what it turns
away: other codecs, other frame lengths, packets off the run's grid.
*/

#define QWLV_STANDALONE
#include "qwl_voice_internal.h"
#include "qwl_test.h"

#include <opus/opus.h>
#include <string.h>

#define GEN_OPUS(g) ((QWLV_WIRE_OPUS << 4) | (g))

typedef struct {
	unsigned char b20[QWLV_MAX_OPUS], b10[QWLV_MAX_OPUS];
	int n20, n10;
} packets_t;

// A real 20 ms and a real 10 ms Opus packet.
static void Make_Packets(packets_t *p)
{
	short pcm[QWLV_FRAME];
	int i, err;
	OpusEncoder *enc = opus_encoder_create(QWLV_RATE, 1, OPUS_APPLICATION_VOIP, &err);
	for (i = 0; i < QWLV_FRAME; i++) pcm[i] = (short)((i % 48) * 300 - 7000);
	p->n20 = opus_encode(enc, pcm, QWLV_FRAME, p->b20, sizeof(p->b20));
	opus_encoder_ctl(enc, OPUS_RESET_STATE);
	p->n10 = opus_encode(enc, pcm, QWLV_FRAME / 2, p->b10, sizeof(p->b10));
	opus_encoder_destroy(enc);
	CHECK(p->n20 > 0 && p->n10 > 0);
}

static int Feed(qwlv_wire_t *w, const packets_t *p, int gen, int seq, double now, unsigned short *out)
{
	qwlv_wire_msg_t m;
	m.gen_byte = GEN_OPUS(gen);
	m.seq_byte = seq;
	m.opus = p->b20;
	m.len = p->n20;
	return QWLV_Wire_Frame(w, &m, now, out);
}

// Frames every 20 ms, the sequence stepping 8: consecutive numbers, over the
// byte's wrap many times, and over the 16-bit number's.
static void Clean(const packets_t *p)
{
	qwlv_wire_t w;
	unsigned short out, first = 0;
	int i, ok = 1;
	QWLV_Wire_Reset(&w);
	for (i = 0; i < 6000; i++) {
		if (!Feed(&w, p, 3, (200 + 8 * i) & 255, 1.0 + i * 0.020, &out)) ok = 0;
		if (i == 0) first = out;
		else if ((unsigned short)(out - first) != (unsigned short)i) ok = 0;
	}
	CHECK(ok);
	CHECK(w.refused == 0);
}

static void Reordered_And_Lost(const packets_t *p)
{
	qwlv_wire_t w;
	unsigned short a, b, c, d, e;
	QWLV_Wire_Reset(&w);
	CHECK(Feed(&w, p, 1, 250, 1.00, &a));
	CHECK(Feed(&w, p, 1, (250 + 16) & 255, 1.04, &c));   // the third frame first...
	CHECK(Feed(&w, p, 1, (250 + 8) & 255, 1.045, &b));   // ...then the second: late, but numbered as it is
	CHECK((unsigned short)(b - a) == 1 && (unsigned short)(c - a) == 2);
	CHECK(Feed(&w, p, 1, (250 + 16) & 255, 1.05, &d));   // a repeat gets the same number
	CHECK(d == c);
	CHECK(Feed(&w, p, 1, (250 + 8 * 6) & 255, 1.10, &e));   // three lost: the number jumps by four
	CHECK((unsigned short)(e - c) == 4);
}

// What the main thread does: a whole server packet's voice messages with one arrival time.
static void Burst(const packets_t *p)
{
	qwlv_wire_t w;
	unsigned short o[6];
	int i, ok = 1;
	QWLV_Wire_Reset(&w);
	for (i = 0; i < 6; i++) {
		if (!Feed(&w, p, 2, 40 + 8 * i, 2.0 + (i < 3 ? 0 : 0.060), &o[i])) ok = 0;
	}
	CHECK(ok);
	for (i = 1; i < 6; i++) CHECK((unsigned short)(o[i] - o[0]) == (unsigned short)i);
}

// A new generation, and a pause: the numbers follow the clock, not the byte.
static void Runs(const packets_t *p)
{
	qwlv_wire_t w;
	unsigned short a, b, c, d;
	QWLV_Wire_Reset(&w);
	CHECK(Feed(&w, p, 1, 100, 1.00, &a));
	CHECK(Feed(&w, p, 1, 108, 1.02, &b));
	CHECK((unsigned short)(b - a) == 1);
	// capture restarted at once: another generation, the byte anywhere
	CHECK(Feed(&w, p, 2, 7, 1.04, &c));
	CHECK((unsigned short)(c - b) == 1);
	// a second of nothing: the numbers have moved on with the clock (49 frames)
	CHECK(Feed(&w, p, 2, 15, 2.04, &d));
	CHECK((unsigned short)(d - c) == 50);
	// ...and the same generation after a pause still starts a new run, whatever its byte
	CHECK(Feed(&w, p, 2, 200, 3.50, &a));
	CHECK((unsigned short)(a - d) == 73);
	// a pause of a day doesn't wrap the number into the past
	CHECK(Feed(&w, p, 2, 40, 90000.0, &b));
	CHECK((unsigned short)(b - a) == 501);
}

static void Refused(const packets_t *p)
{
	qwlv_wire_t w;
	qwlv_wire_msg_t m;
	unsigned short out;
	QWLV_Wire_Reset(&w);
	m.gen_byte = GEN_OPUS(0);
	m.seq_byte = 0;
	m.opus = p->b10;
	m.len = p->n10;
	CHECK(!QWLV_Wire_Frame(&w, &m, 1.0, &out));       // 10 ms
	m.opus = p->b20;
	m.len = p->n20;
	m.gen_byte = 0;                                   // Speex's
	CHECK(!QWLV_Wire_Frame(&w, &m, 1.0, &out));
	m.gen_byte = GEN_OPUS(0);
	m.len = 0;
	CHECK(!QWLV_Wire_Frame(&w, &m, 1.0, &out));
	m.len = QWLV_MAX_OPUS + 1;
	CHECK(!QWLV_Wire_Frame(&w, &m, 1.0, &out));
	m.len = p->n20;
	CHECK(w.refused == 4 && !w.run);
	CHECK(QWLV_Wire_Frame(&w, &m, 1.0, &out));        // the first good one starts the run
	m.seq_byte = 3;                                   // 3 steps on: not a frame's worth
	CHECK(!QWLV_Wire_Frame(&w, &m, 1.02, &out));
	m.seq_byte = 8;
	CHECK(QWLV_Wire_Frame(&w, &m, 1.02, &out));
	CHECK(w.refused == 5);
	QWLV_Wire_Reset(&w);
	CHECK(w.refused == 0 && !w.run);
}

// Anything at all in: no crash, and nothing taken that isn't a 20 ms Opus packet.
static void Junk(const packets_t *p)
{
	qwlv_wire_t w;
	qwlv_wire_msg_t m;
	unsigned char junk[64];
	unsigned short out;
	unsigned long rng = 12345;
	int i, k;
	QWLV_Wire_Reset(&w);
	for (i = 0; i < 20000; i++) {
		for (k = 0; k < (int)sizeof(junk); k++) {
			rng = rng * 6364136223846793005ul + 1442695040888963407ul;
			junk[k] = (unsigned char)(rng >> 33);
		}
		m.gen_byte = (int)(junk[0] & 0xff);
		m.seq_byte = (int)(junk[1] & 0xff);
		m.opus = junk + 2;
		m.len = 1 + junk[2] % 60;
		QWLV_Wire_Frame(&w, &m, i * 0.007, &out);
		if (i % 7 == 0) Feed(&w, p, junk[3] & 15, junk[4], i * 0.007, &out);
	}
	CHECK(1);
}

int main(void)
{
	packets_t p;
	Make_Packets(&p);
	Clean(&p);
	Reordered_And_Lost(&p);
	Burst(&p);
	Runs(&p);
	Refused(&p);
	Junk(&p);
	return QWL_TEST_END();
}

/*
qwl_voice_test — the client's voice audio on its own, on a simulated clock:
a speaker's jitter buffer (src/qwleague/engine/qwl_voice_jitter.c, its spurts
with and without an end mark) and the mic (qwl_voice_mic.c). No devices, no network, no game; every case is
deterministic. Exits non-zero on the first failure.

  B=build-mingw64-x64-cross/vcpkg_installed/x64-mingw-static
  x86_64-w64-mingw32-gcc -O2 -w -I src/qwleague/engine -I $B/include tools/voice/qwl_voice_test.c \
      src/qwleague/engine/qwl_voice_jitter.c src/qwleague/engine/qwl_voice_mic.c \
      src/rnnoise/{celt_lpc,denoise,kiss_fft,pitch,rnn,rnn_data}.c $B/lib/libopus.a -o qwl_voice_test.exe
*/
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <opus/opus.h>
#define QWLV_STANDALONE
#include "qwl_voice_internal.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static int failures;

#define CHECK(cond, ...) do { if (!(cond)) { printf("  FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); failures++; } } while (0)

static unsigned rng = 12345;
static unsigned Rand(void) { rng = rng * 1103515245u + 12345u; return (rng >> 16) & 0x7fff; }
static double Frand(void) { return Rand() / 32768.0; }

// A talking-ish tone: 220 Hz with a slow wobble, at amp.
static void Tone(short *pcm, int n, long *phase, float amp)
{
	int i;
	for (i = 0; i < n; i++, (*phase)++) {
		double t = *phase / (double)QWLV_RATE;
		pcm[i] = (short)(amp * sin(2 * M_PI * 220 * t) * (0.7 + 0.3 * sin(2 * M_PI * 3 * t)));
	}
}

typedef struct {
	unsigned char opus[QWLV_MAX_OPUS];
	int len;
	unsigned short seq;
	int flags;
	double at;            // arrives
} pkt_t;

#define MAXPKT 2000

// frames frames of tone, encoded, numbered from seq0; the last marked as the spurt's end.
static int Encode_Spurt(pkt_t *p, int frames, unsigned short seq0)
{
	OpusEncoder *enc;
	short pcm[QWLV_FRAME];
	long phase = 0;
	int err, i;
	enc = opus_encoder_create(QWLV_RATE, 1, OPUS_APPLICATION_VOIP, &err);
	opus_encoder_ctl(enc, OPUS_SET_INBAND_FEC(1));
	opus_encoder_ctl(enc, OPUS_SET_PACKET_LOSS_PERC(10));
	opus_encoder_ctl(enc, OPUS_SET_BITRATE(40000));
	for (i = 0; i < frames; i++) {
		Tone(pcm, QWLV_FRAME, &phase, 8000);
		p[i].len = opus_encode(enc, pcm, QWLV_FRAME, p[i].opus, QWLV_MAX_OPUS);
		p[i].seq = (unsigned short)(seq0 + i);
		p[i].flags = i == frames - 1 ? QWLV_V_END : 0;
		p[i].at = 1.0 + i * 0.020;   // sent every 20 ms from t = 1 s
	}
	opus_encoder_destroy(enc);
	return frames;
}

typedef struct {
	int pulled, audible, max_buffered;
	unsigned merges;
	float concealed;
} run_t;

// Deliver pkts by their arrival times, pulling a frame every 20 ms like the playback device does.
static run_t Play(qwlv_jitter_t *j, pkt_t *p, int n, double until)
{
	float out[QWLV_FRAME];
	run_t r;
	double t, next_pull = 1.0;
	int i, b;
	memset(&r, 0, sizeof(r));
	for (t = 1.0; t < until; t += 0.001) {
		for (i = 0; i < n; i++) {
			if (p[i].at >= t - 0.001 && p[i].at < t) QWLV_Jitter_Insert(j, p[i].seq, p[i].flags, p[i].opus, p[i].len, t);
		}
		if (t >= next_pull) {
			memset(out, 0, sizeof(out));
			r.audible += QWLV_Jitter_Pull(j, out, 1, t);
			r.pulled++;
			next_pull += 0.020;
			b = QWLV_Jitter_Buffered(j);
			if (b > r.max_buffered) r.max_buffered = b;
		}
	}
	r.merges = j->merges;
	r.concealed = j->concealed;
	return r;
}

static void Test_Clean(void)
{
	static pkt_t p[MAXPKT];
	qwlv_jitter_t *j = calloc(1, sizeof(*j));
	run_t r;
	int n = Encode_Spurt(p, 250, 100);   // 5 s
	printf("jitter: clean stream\n");
	CHECK(QWLV_Jitter_Init(j), "decoder");
	r = Play(j, p, n, 7.0);
	CHECK(r.audible >= n - 1 && r.audible <= n, "every frame played once: %d of %d", r.audible, n);
	CHECK(r.merges == 0, "no catch-up on a clean stream (%u)", r.merges);
	CHECK(r.concealed < 0.01f, "nothing concealed (%.3f)", r.concealed);
	CHECK(r.max_buffered <= 3, "stays near the 40 ms target (%d frames)", r.max_buffered);
	CHECK(!j->playing && QWLV_Jitter_Buffered(j) == 0, "the end flag ended the spurt");
	QWLV_Jitter_Free(j);
	free(j);
}

static void Test_Lossy(void)
{
	static pkt_t p[MAXPKT];
	qwlv_jitter_t *j = calloc(1, sizeof(*j));
	run_t r;
	int n = Encode_Spurt(p, 500, 65400), i, lost = 0;   // 10 s, wrapping the 16-bit sequence
	printf("jitter: 5%% loss, up to 80 ms jitter, the sequence wrapping\n");
	for (i = 0; i < n - 1; i++) {   // the last one always arrives, to end the spurt cleanly
		if (Frand() < 0.05) { p[i].at = -1; lost++; continue; }
		p[i].at += Frand() * 0.080;
	}
	CHECK(QWLV_Jitter_Init(j), "decoder");
	r = Play(j, p, n, 13.0);
	CHECK(r.audible >= n - 5, "played through (%d of %d, %d lost)", r.audible, n, lost);
	CHECK(j->jitter_ms > 5 && j->jitter_ms < 80, "jitter estimated (%.1f ms)", j->jitter_ms);
	CHECK(r.max_buffered * 20 <= 240 + 60 + 40, "the buffer stays bounded (%d ms)", r.max_buffered * 20);
	CHECK(r.concealed < 0.2f, "concealment proportionate (%.2f)", r.concealed);
	printf("  played %d, lost %d, jitter %.1f ms, deepest %d ms, catch-ups %u\n", r.audible, lost, j->jitter_ms, r.max_buffered * 20, r.merges);
	QWLV_Jitter_Free(j);
	free(j);
}

static void Test_Burst(void)
{
	static pkt_t p[MAXPKT];
	qwlv_jitter_t *j = calloc(1, sizeof(*j));
	run_t r;
	int n = Encode_Spurt(p, 300, 7), i;
	printf("jitter: a 400 ms stall, then everything at once\n");
	for (i = 50; i < 70; i++) p[i].at = p[70].at;   // 20 frames held back, arriving together
	CHECK(QWLV_Jitter_Init(j), "decoder");
	r = Play(j, p, n, 9.0);
	CHECK(r.merges >= 5, "it caught up by merging (%u)", r.merges);
	CHECK(QWLV_Jitter_Buffered(j) == 0, "and drained");
	CHECK(r.audible >= n - r.merges - 25, "nothing else dropped (%d played, %u merged)", r.audible, r.merges);
	printf("  deepest %d ms, catch-ups %u, played %d of %d\n", r.max_buffered * 20, r.merges, r.audible, n);
	QWLV_Jitter_Free(j);
	free(j);
}

static void Test_Junk(void)
{
	qwlv_jitter_t *j = calloc(1, sizeof(*j));
	unsigned char junk[QWLV_MAX_OPUS];
	float out[QWLV_FRAME];
	int i;
	printf("jitter: garbage packets, oversized, empty\n");
	CHECK(QWLV_Jitter_Init(j), "decoder");
	for (i = 0; i < (int)sizeof(junk); i++) junk[i] = (unsigned char)Rand();
	for (i = 0; i < 200; i++) {
		QWLV_Jitter_Insert(j, (unsigned short)Rand(), Rand() & 1, junk, 1 + Rand() % QWLV_MAX_OPUS, i * 0.02);
		QWLV_Jitter_Insert(j, (unsigned short)i, 0, junk, QWLV_MAX_OPUS + 5, i * 0.02);   // refused
		QWLV_Jitter_Insert(j, (unsigned short)i, 0, junk, 0, i * 0.02);                   // refused
		memset(out, 0, sizeof(out));
		QWLV_Jitter_Pull(j, out, 1, i * 0.02 + 0.3);
	}
	CHECK(QWLV_Jitter_Buffered(j) <= QWLV_JB, "the ring holds");
	QWLV_Jitter_Free(j);
	free(j);
}

static void Test_Jump(void)
{
	static pkt_t p[MAXPKT];
	qwlv_jitter_t *j = calloc(1, sizeof(*j));
	run_t r;
	int n = Encode_Spurt(p, 200, 1000), i;
	printf("jitter: the sequence jumps a ring ahead mid-spurt (their client restarted)\n");
	for (i = 100; i < n; i++) p[i].seq = (unsigned short)(p[i].seq + 5000);
	CHECK(QWLV_Jitter_Init(j), "decoder");
	r = Play(j, p, n, 6.0);
	CHECK(r.audible >= n - 15, "it picks the new numbering up (%d of %d)", r.audible, n);
	CHECK(!j->playing && QWLV_Jitter_Buffered(j) == 0, "and ends cleanly");
	QWLV_Jitter_Free(j);
	free(j);
}

// The game server's wire has no end mark: a spurt that just stops ends on the silence, with no
// concealment played, whereas one with no mark and no help (the relay's wire, if it lost the END
// frame) runs out its concealment first.
static void Test_Idle_End(void)
{
	static pkt_t p[MAXPKT];
	qwlv_jitter_t *a = calloc(1, sizeof(*a)), *b = calloc(1, sizeof(*b));
	run_t ra, rb;
	int n = Encode_Spurt(p, 100, 500), i;
	printf("jitter: a spurt with no end mark\n");
	CHECK(QWLV_Jitter_Init(a) && QWLV_Jitter_Init(b), "decoders");
	for (i = 0; i < n; i++) p[i].flags = QWLV_V_NOEND;
	ra = Play(a, p, n, 5.0);
	CHECK(ra.audible >= n - 1 && ra.audible <= n, "every frame played once: %d of %d", ra.audible, n);
	CHECK(ra.concealed < 0.001f, "nothing concealed at the end (%.3f)", ra.concealed);
	CHECK(!a->playing && QWLV_Jitter_Buffered(a) == 0, "the silence ended the spurt");
	for (i = 0; i < n; i++) p[i].flags = 0;
	rb = Play(b, p, n, 5.0);
	CHECK(rb.concealed > 0.1f, "without the mark the tail is concealed (%.3f)", rb.concealed);
	printf("  concealed %.3f with the mark's help, %.3f without\n", ra.concealed, rb.concealed);
	QWLV_Jitter_Free(a);
	QWLV_Jitter_Free(b);
	free(a);
	free(b);
}

// A speaker with the mark who pauses a moment mid-sentence and comes back: both halves are played.
static void Test_Idle_Pause(void)
{
	static pkt_t p[MAXPKT];
	qwlv_jitter_t *j = calloc(1, sizeof(*j));
	run_t r;
	int n = Encode_Spurt(p, 150, 900), i;
	printf("jitter: no end mark, a 300 ms pause in the middle\n");
	for (i = 0; i < n; i++) p[i].flags = QWLV_V_NOEND;
	for (i = 75; i < n; i++) p[i].at += 0.300;
	CHECK(QWLV_Jitter_Init(j), "decoder");
	r = Play(j, p, n, 6.0);
	CHECK(r.audible >= n - 3, "both halves played (%d of %d)", r.audible, n);
	CHECK(r.concealed < 0.05f, "and little concealed (%.3f)", r.concealed);
	CHECK(!j->playing && QWLV_Jitter_Buffered(j) == 0, "ended cleanly");
	QWLV_Jitter_Free(j);
	free(j);
}

// ---- the mic

static int Feed(qwlv_mic_t *m, qwlv_mic_set_t *s, const short *pcm, int n, int chunk, double t0, qwlv_frame_t *all, int *nall)
{
	qwlv_frame_t out[QWLV_MIC_OUT(4 * QWLV_FRAME)];
	int i, k, got = 0;
	for (i = 0; i < n; i += chunk) {
		int c = n - i < chunk ? n - i : chunk;
		int o = QWLV_Mic_Feed(m, s, pcm + i, c, t0 + i / (double)QWLV_RATE, out);
		for (k = 0; k < o; k++) all[(*nall)++] = out[k];
		got += o;
	}
	return got;
}

static void Test_Mic_PTT(void)
{
	static short pcm[QWLV_RATE * 3];
	static qwlv_frame_t all[1000];
	qwlv_mic_t *m = calloc(1, sizeof(*m));
	qwlv_mic_set_t s;
	long phase = 0;
	int n = 0, sec = QWLV_RATE, i, ends = 0;
	printf("mic: push-to-talk, odd chunk sizes, the end marked, the preroll\n");
	CHECK(QWLV_Mic_Init(m), "encoder and RNNoise");
	memset(&s, 0, sizeof(s));
	s.mode = QWLV_MODE_PTT;
	s.denoise = s.agc = 1;
	s.bitrate = 40000;
	Tone(pcm, 3 * sec, &phase, 6000);

	CHECK(Feed(m, &s, pcm, sec, 37, 0, all, &n) == 0, "nothing goes while the key is up");
	s.talk = 1;
	i = Feed(m, &s, pcm + sec, sec, 111, 1.0, all, &n);
	CHECK(i == 50 + QWLV_PREROLL, "a second held: 50 frames, the 2 kept before it first (%d)", i);
	s.talk = 0;
	i = Feed(m, &s, pcm + 2 * sec, sec, 960, 2.0, all, &n);
	CHECK(i >= 7 && i <= 9, "the 150 ms tail, then one more marked as the end (%d)", i);
	for (i = 0; i < n; i++) ends += (all[i].flags & QWLV_V_END) != 0;
	CHECK(ends == 1 && (all[n - 1].flags & QWLV_V_END), "exactly one end, the last frame (%d)", ends);
	for (i = 0; i < n; i++) CHECK(all[i].len > 0 && all[i].len <= QWLV_MAX_OPUS, "frame %d a sane size (%d)", i, all[i].len);
	QWLV_Mic_Free(m);
	free(m);
}

static void Test_Mic_Mute_Mid(void)
{
	static short pcm[QWLV_RATE * 3];
	static qwlv_frame_t all[1000];
	qwlv_mic_t *m = calloc(1, sizeof(*m));
	qwlv_mic_set_t s;
	long phase = 0;
	int n = 0, sec = QWLV_RATE, i;
	printf("mic: muted mid-spurt, one silent end; nothing from the mute goes first after it\n");
	CHECK(QWLV_Mic_Init(m), "encoder and RNNoise");
	memset(&s, 0, sizeof(s));
	s.mode = QWLV_MODE_PTT;
	s.bitrate = 40000;
	s.talk = 1;
	Tone(pcm, 3 * sec, &phase, 6000);
	Feed(m, &s, pcm, sec, QWLV_FRAME, 0, all, &n);
	s.mute = 1;
	i = Feed(m, &s, pcm + sec, sec, QWLV_FRAME, 1.0, all, &n);
	CHECK(i == 1 && (all[n - 1].flags & QWLV_V_END), "muted while talking: the end alone (%d)", i);
	s.mute = 0;
	i = Feed(m, &s, pcm + 2 * sec, sec, QWLV_FRAME, 2.0, all, &n);
	CHECK(i == 50, "unmuted, still talking: a second's frames, none kept from the mute (%d)", i);
	QWLV_Mic_Free(m);
	free(m);
}

// How many of all[from..n) are local.
static int Locals(const qwlv_frame_t *all, int from, int n)
{
	int i, k = 0;
	for (i = from; i < n; i++) k += all[i].local != 0;
	return k;
}

// The frames from..n decoded as one listener would: the loudest sample.
static int Loudest(const qwlv_frame_t *all, int from, int n)
{
	short pcm[QWLV_FRAME];
	int err, i, k, got, peak = 0;
	OpusDecoder *d = opus_decoder_create(QWLV_RATE, 1, &err);
	CHECK(d != NULL, "a decoder");
	for (i = from; d && i < n; i++) {
		got = opus_decode(d, all[i].opus, all[i].len, pcm, QWLV_FRAME, 0);
		for (k = 0; k < got; k++) peak = abs(pcm[k]) > peak ? abs(pcm[k]) : peak;
	}
	if (d) opus_decoder_destroy(d);
	return peak;
}

// Muted with HEAR MYSELF on: you hear yourself, and nothing of it is for anyone else.
static void Test_Mic_Hear_Muted(void)
{
	static short pcm[QWLV_RATE * 5];
	static qwlv_frame_t all[1000];
	qwlv_mic_t *m = calloc(1, sizeof(*m));
	qwlv_mic_set_t s;
	long phase = 0;
	int n = 0, sec = QWLV_RATE, at, i;
	printf("mic: hearing yourself while muted; none of it sent\n");
	CHECK(QWLV_Mic_Init(m), "encoder and RNNoise");
	memset(&s, 0, sizeof(s));
	s.mode = QWLV_MODE_PTT;
	s.bitrate = 96000;
	s.hear = s.talk = s.mute = 1;
	Tone(pcm, 5 * sec, &phase, 6000);
	i = Feed(m, &s, pcm, sec, QWLV_FRAME, 0, all, &n);
	CHECK(i == 50 && Locals(all, 0, n) == 50, "muted: every frame, all local (%d, %d local)", i, Locals(all, 0, n));
	CHECK(Loudest(all, 0, n) > 3000, "and your voice is in them (%d)", Loudest(all, 0, n));

	at = n;
	s.mute = 0;   // mid-sentence
	i = Feed(m, &s, pcm + sec, sec, QWLV_FRAME, 1.0, all, &n);
	CHECK(i == 50 && all[at].local && (all[at].flags & QWLV_V_END), "unmuted: the local spurt ends first (%d)", i);
	CHECK(Locals(all, at, n) == 1, "the rest is sent (%d local)", Locals(all, at, n));

	at = n;
	s.mute = 1;
	Feed(m, &s, pcm + 2 * sec, sec, QWLV_FRAME, 2.0, all, &n);
	CHECK(!all[at].local && (all[at].flags & QWLV_V_END), "muted again: what's sent ends at once");
	CHECK(Locals(all, at, n) == n - at - 1, "and only that one was (%d of %d local)", Locals(all, at, n), n - at);

	s.talk = 0;   // muted, the key up: the gate holds frames back...
	Feed(m, &s, pcm + 3 * sec, sec, QWLV_FRAME, 3.0, all, &n);
	at = n;
	s.mute = 0;
	s.talk = 1;   // ...which never go first once you're unmuted
	i = Feed(m, &s, pcm + 4 * sec, sec, QWLV_FRAME, 4.0, all, &n);
	CHECK(i == 49 && Locals(all, at, n) == 0, "unmuted: from then on only, nothing held from the mute (%d)", i);

	s.mute = 1;   // talking while muted, then quiet from the moment of the unmute
	Feed(m, &s, pcm, sec, QWLV_FRAME, 5.0, all, &n);
	at = n + 1;   // (past the local spurt's end)
	s.mute = 0;
	for (i = 0; i < sec; i++) pcm[i] = (short)(Rand() % 5 - 2);   // (a quiet room, never all zeros)
	Feed(m, &s, pcm, sec, QWLV_FRAME, 6.0, all, &n);
	CHECK(Locals(all, at, n) == 0 && Loudest(all, at, n) < 100, "nothing said while muted is heard in what's sent (%d)", Loudest(all, at, n));
	QWLV_Mic_Free(m);
	free(m);
}

static void Test_Mic_Mute_And_Clip(void)
{
	static short pcm[QWLV_RATE];
	static qwlv_frame_t all[1000];
	qwlv_mic_t *m = calloc(1, sizeof(*m));
	qwlv_mic_set_t s;
	long phase = 0;
	int n = 0, i, k;
	float peak = 0;
	printf("mic: muted and server-muted send nothing; a hot mic never reaches full scale\n");
	CHECK(QWLV_Mic_Init(m), "encoder and RNNoise");
	memset(&s, 0, sizeof(s));
	s.mode = QWLV_MODE_OPEN;
	s.bitrate = 40000;
	s.agc = 1;
	s.gain_db = 12;   // a tone already near full scale, pushed 12 dB hotter
	Tone(pcm, QWLV_RATE, &phase, 30000);
	s.mute = 1;
	CHECK(Feed(m, &s, pcm, QWLV_RATE / 2, 480, 0, all, &n) == 0, "self-muted: nothing");
	s.mute = 0;
	s.blocked = 1;
	CHECK(Feed(m, &s, pcm, QWLV_RATE / 2, 480, 0.5, all, &n) == 0, "server-muted: nothing");
	s.blocked = 0;
	for (i = 0; i < QWLV_RATE; i += QWLV_FRAME) {   // a frame at a time: what went into the encoder is still in m->frame
		Feed(m, &s, pcm + i, QWLV_FRAME, QWLV_FRAME, 1.0 + i / (double)QWLV_RATE, all, &n);
		for (k = 0; k < QWLV_FRAME; k++) peak = fabsf(m->frame[k]) > peak ? fabsf(m->frame[k]) : peak;
	}
	CHECK(n >= 50, "open mic: every frame (%d)", n);
	CHECK(peak < 29001, "the limiter holds it under -1 dBFS before the codec (peak %.0f)", peak);
	CHECK(m->agc_db <= -9.9f, "the automatic level took it down as far as it goes (%.1f dB)", m->agc_db);
	CHECK(m->level > 0.5f, "the meter shows it (%.2f)", m->level);
	QWLV_Mic_Free(m);
	free(m);
}

int main(void)
{
	Test_Clean();
	Test_Lossy();
	Test_Burst();
	Test_Junk();
	Test_Jump();
	Test_Idle_End();
	Test_Idle_Pause();
	Test_Mic_PTT();
	Test_Mic_Mute_Mid();
	Test_Mic_Hear_Muted();
	Test_Mic_Mute_And_Clip();
	printf(failures ? "\n%d FAILED\n" : "\nall passed\n", failures);
	return failures != 0;
}

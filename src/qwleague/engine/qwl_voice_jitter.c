/*
In-client voice: a speaker — their jitter buffer, decoding, concealment,
catching up. Siblings and the unit's shape: qwl_voice_internal.h.

Frames sit in a ring by sequence (16-bit, compared as a signed difference so
it wraps cleanly). A spurt starts once its first frame has waited the target
(40 ms, plus 2.5 times their RFC 3550 jitter, up to 240 ms) and then plays
one frame per pull. A frame that isn't there is filled from the next one's
FEC copy if that's in, else by Opus's concealment; nine of those in a row (or
a frame marked as the spurt's last) end the spurt. A speaker whose wire marks
no end (QWLV_V_NOEND on their frames) has it end when nothing has come for
IDLE_END and nothing is waiting, before any concealment is played.

Catching up: a buffer that has drifted deep (a burst after their stall, or a
queue that grew while the network was bad) loses time by playing two frames
as one, crossfaded over its length. A quiet frame goes at once, as a pause
shortened is inaudible; through speech, one in CATCHUP_EVERY at most, so a
sentence speeds up by a fifth for a moment instead of losing a syllable.

No engine, no SDL: tools/voice/qwl_voice_test.c runs it on its own.
*/

#define QWLV_STANDALONE
#include "qwl_voice_internal.h"

#include <math.h>
#include <string.h>
#include <opus/opus.h>

#define TARGET_MIN     40.0f   // ms waited before a spurt plays
#define TARGET_MAX     240.0f
#define TARGET_JITTER  2.5f    // ...plus this many times their jitter
#define END_AFTER      8       // concealed frames in a row that end a spurt
#define IDLE_END       0.050   // seconds without a frame, with none waiting, that end a spurt that has no end mark
#define CATCHUP_SLACK  60      // ms deeper than the target before catching up
#define CATCHUP_EVERY  5       // frames between catch-ups through speech
#define CATCHUP_QUIET  -42.0f  // dBFS under which a frame counts as a pause
#define TALK_HOLD      0.25    // seconds a speaker stays "talking" after a real frame
#define CONCEAL_EMA    50.0f   // frames the concealed share averages over

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static float Frame_Db(const short *pcm, int n)
{
	float sum = 0;
	int i;
	for (i = 0; i < n; i++) sum += (float)pcm[i] * pcm[i];
	return QWLV_Db(sum, n);
}

// a after b, in 16-bit sequence space
static int Seq_After(unsigned short a, unsigned short b)
{
	return (short)(a - b) > 0;
}

static int Slot_Holds(const qwlv_jitter_t *j, unsigned short seq)
{
	int s = seq % QWLV_JB;
	return j->have[s] && j->seq[s] == seq;
}

static float Target_Ms(const qwlv_jitter_t *j)
{
	return QWLV_CLAMP(TARGET_MIN + TARGET_JITTER * j->jitter_ms, TARGET_MIN, TARGET_MAX);
}

int QWLV_Jitter_Init(qwlv_jitter_t *j)
{
	int err;
	memset(j, 0, sizeof(*j));
	j->dec = opus_decoder_create(QWLV_RATE, 1, &err);
	return j->dec != NULL;
}

void QWLV_Jitter_Free(qwlv_jitter_t *j)
{
	if (j->dec) opus_decoder_destroy(j->dec);
	j->dec = NULL;
}

// Nothing buffered, nothing playing; the stats and the decoder kept.
static void Empty(qwlv_jitter_t *j)
{
	memset(j->have, 0, sizeof(j->have));
	j->playing = 0;
	j->arrived = 0;
	j->concealed_run = 0;
	opus_decoder_ctl(j->dec, OPUS_RESET_STATE);
}

void QWLV_Jitter_Reset(qwlv_jitter_t *j)
{
	Empty(j);
	j->jitter_ms = 0;
	j->concealed = 0;
	j->merges = 0;
	j->since_merge = 0;
	j->level = 0;
	j->talk_until = 0;
}

int QWLV_Jitter_Buffered(const qwlv_jitter_t *j)
{
	int i, n = 0;
	for (i = 0; i < QWLV_JB; i++) {
		if (j->have[i] && !Seq_After(j->next, j->seq[i])) n++;
	}
	return n;
}

void QWLV_Jitter_Insert(qwlv_jitter_t *j, unsigned short seq, int flags, const unsigned char *opus, int len, double now)
{
	int s = seq % QWLV_JB;
	if (len <= 0 || len > QWLV_MAX_OPUS) return;
	j->idle_end = (flags & QWLV_V_NOEND) != 0;
	if (!j->arrived || Seq_After(seq, j->last_seq)) {
		if (j->arrived) {   // how far off its 20 ms slot this one came, folded into the jitter
			float d = (float)((now - j->last_arrival) * 1000.0 - (short)(seq - j->last_seq) * QWLV_FRAME_MS);
			j->jitter_ms += (fabsf(d) - j->jitter_ms) / 16.0f;
		}
		j->arrived = 1;
		j->last_arrival = now;
		j->last_seq = seq;
	}
	if ((short)(seq - j->next) >= QWLV_JB) Empty(j);   // a ring's worth ahead (they jumped): start over from it
	if (j->playing) {
		if (Seq_After(j->next, seq)) return;   // too late: already concealed
	}
	else if (!QWLV_Jitter_Buffered(j)) {
		j->next = seq;                        // a spurt's first: wait the target from now
		j->start_at = now + Target_Ms(j) / 1000.0;
	}
	else if (Seq_After(j->next, seq)) {
		j->next = seq;                        // an earlier one, arrived late but before the start
	}
	memcpy(j->data[s], opus, len);
	j->len[s] = (short)len;
	j->seq[s] = seq;
	j->flags[s] = (unsigned char)flags;
	j->have[s] = 1;
}

// The frame due next, decoded into pcm: the packet itself, else the next
// one's FEC copy of it, else concealment. QWLV_FRAME samples, or 0.
static int Decode(qwlv_jitter_t *j, short *pcm, int *real, int *end)
{
	int s = j->next % QWLV_JB, n;
	unsigned short after = (unsigned short)(j->next + 1);
	if (Slot_Holds(j, j->next)) {
		n = opus_decode(j->dec, j->data[s], j->len[s], pcm, QWLV_FRAME, 0);
		*end |= (j->flags[s] & QWLV_V_END) != 0;
		j->have[s] = 0;
		*real = 1;
		j->concealed_run = 0;
		j->concealed += (0.0f - j->concealed) / CONCEAL_EMA;
	}
	else {
		if (Slot_Holds(j, after)) {
			int a = after % QWLV_JB;
			n = opus_decode(j->dec, j->data[a], j->len[a], pcm, QWLV_FRAME, 1);
		}
		else {
			n = opus_decode(j->dec, NULL, 0, pcm, QWLV_FRAME, 0);
		}
		j->concealed_run++;
		j->concealed += (1.0f - j->concealed) / CONCEAL_EMA;
	}
	j->next++;
	return n == QWLV_FRAME ? n : 0;
}

// The spurt is over: the next one (if any of it is in already) starts fresh,
// once what's in plus the wait makes up the target.
static void End_Spurt(qwlv_jitter_t *j, double now)
{
	int i, best = -1;
	j->playing = 0;
	j->concealed_run = 0;
	for (i = 0; i < QWLV_JB; i++) {
		if (j->have[i] && !Seq_After(j->next, j->seq[i]) && (best < 0 || Seq_After(j->seq[best], j->seq[i]))) best = i;
	}
	if (best >= 0) {
		float short_ms = Target_Ms(j) - QWLV_Jitter_Buffered(j) * QWLV_FRAME_MS;
		j->next = j->seq[best];
		j->start_at = now + (short_ms > 0 ? short_ms / 1000.0 : 0);
	}
	else {
		Empty(j);
	}
}

int QWLV_Jitter_Pull(qwlv_jitter_t *j, float *out, float gain, double now)
{
	short pcm[QWLV_FRAME], b[QWLV_FRAME];
	int n, i, real = 0, end = 0;

	if (!j->playing) {
		if (!QWLV_Jitter_Buffered(j) || now < j->start_at) return 0;
		j->playing = 1;
	}
	if (j->idle_end && !QWLV_Jitter_Buffered(j) && now - j->last_arrival > IDLE_END) {   // they've stopped: no tail of concealment
		End_Spurt(j, now);
		return 0;
	}
	n = Decode(j, pcm, &real, &end);
	j->since_merge++;
	if (n && !end && Slot_Holds(j, j->next)
	    && QWLV_Jitter_Buffered(j) * QWLV_FRAME_MS > Target_Ms(j) + CATCHUP_SLACK
	    && (Frame_Db(pcm, n) < CATCHUP_QUIET || j->since_merge >= CATCHUP_EVERY)
	    && Decode(j, b, &real, &end)) {
		for (i = 0; i < QWLV_FRAME; i++) {   // raised cosine: this frame into the next
			float w = 0.5f - 0.5f * cosf((float)M_PI * (i + 0.5f) / QWLV_FRAME);
			pcm[i] = (short)(pcm[i] * (1 - w) + b[i] * w);
		}
		j->since_merge = 0;
		j->merges++;
	}
	for (i = 0; i < n; i++) out[i] += pcm[i] * gain;
	if (real && n) {
		j->level = QWLV_Level(Frame_Db(pcm, n));
		j->talk_until = now + TALK_HOLD;
	}
	if (end || j->concealed_run > END_AFTER) End_Spurt(j, now);
	return n > 0;
}

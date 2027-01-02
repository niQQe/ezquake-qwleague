/*
In-client voice: the mic — clean, level, gate, encode. Siblings and the
unit's shape: qwl_voice_internal.h.

Every 10 ms: the manual gain, RNNoise (noise out, and how likely this is
speech), the automatic level, a soft limiter that stays under -1 dBFS; every 20 ms an Opus frame,
and the gate decides whether it goes:

  push-to-talk    while the key is held, and 150 ms after (the last word's end)
  voice activity  while the level is over the threshold AND RNNoise thinks it's
                  speech (a level alone opens on a keyboard), and 400 ms after
  open mic        always

A frame the gate kept back is kept (the last two), and sent first when it
opens: the syllable that tripped it. The frame after it shuts goes too,
marked as the spurt's last, so the far side ends it at once.

Muted, nothing goes to anyone; hearing yourself, the same gate makes frames
marked local instead. Between the two a frame of silence is encoded, so
nothing said while muted is in a frame that's sent (nor in its FEC copy of
the one before).

No engine, no SDL: tools/voice/qwl_voice_test.c runs it on its own.
*/

#define QWLV_STANDALONE
#include "qwl_voice_internal.h"

#include <math.h>
#include <string.h>
#include <opus/opus.h>

// RNNoise (src/rnnoise, vendored unchanged): its header declares functions
// without prototypes (f()), which our build refuses. By relative path: the
// standalone test builds this with only src/qwleague/engine on the path.
#ifdef __GNUC__
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wstrict-prototypes"
#endif
#include "../../rnnoise/rnnoise.h"
#ifdef __GNUC__
#pragma GCC diagnostic pop
#endif

#define PTT_TAIL     0.15    // seconds the gate stays open after the key
#define VAD_HOLD     0.4     // ...after voice activity last said speech
#define VAD_SPEECH   0.35f   // RNNoise's probability that counts as speech, for the gate
#define KNEE         22000.0f   // the soft limiter: over this, eased toward CEIL
#define CEIL         29000.0f   // ~-1 dBFS: headroom for the codec's own overshoot
#define METER_FLOOR  -60.0f  // dBFS at the meter's bottom (0 dBFS its top)
#define METER_FALL   0.88f   // the meter's fall per 10 ms

// The automatic level: everyone arrives about as loud, a quiet mic lifted and
// a hot one taken down. It learns the level of your speech only (RNNoise says
// it is), never the room between words, so a pause doesn't pump the noise
// floor up; it rises slowly and falls fast, and at once when a frame would clip.
#define AGC_TARGET   -20.0f  // dBFS: speech's RMS aimed for
#define AGC_MIN      -10.0f
#define AGC_MAX      24.0f
#define AGC_UP       0.05f   // dB per 10 ms: 5 dB a second
#define AGC_DOWN     0.5f    // dB per 10 ms: 50 dB a second
#define AGC_SPEECH   0.6f    // RNNoise's probability it learns from
#define AGC_QUIET    -55.0f  // ...and the level under which it doesn't
#define AGC_CEILING  30000.0f   // a frame's peak it never pushes past

static float Maxf(float a, float b)
{
	return a > b ? a : b;
}

static float Minf(float a, float b)
{
	return a < b ? a : b;
}

static float Lin(float db)
{
	return powf(10.0f, db / 20.0f);
}

float QWLV_Db(float sumsq, int n)
{
	return 10.0f * log10f(sumsq / (n > 0 ? n : 1) / (32768.0f * 32768.0f) + 1e-10f);
}

float QWLV_Level(float db)
{
	return QWLV_CLAMP((db - METER_FLOOR) / -METER_FLOOR, 0.0f, 1.0f);
}

int QWLV_Mic_Init(qwlv_mic_t *m)
{
	int err;
	memset(m, 0, sizeof(*m));
	m->agc_lin = 1;
	m->dn = rnnoise_create(NULL);
	m->enc = opus_encoder_create(QWLV_RATE, 1, OPUS_APPLICATION_VOIP, &err);
	if (!m->dn || !m->enc) {
		QWLV_Mic_Free(m);
		return 0;
	}
	opus_encoder_ctl(m->enc, OPUS_SET_SIGNAL(OPUS_SIGNAL_VOICE));
	opus_encoder_ctl(m->enc, OPUS_SET_COMPLEXITY(10));
	opus_encoder_ctl(m->enc, OPUS_SET_INBAND_FEC(1));
	opus_encoder_ctl(m->enc, OPUS_SET_PACKET_LOSS_PERC(10));
	return 1;
}

void QWLV_Mic_Free(qwlv_mic_t *m)
{
	if (m->enc) opus_encoder_destroy(m->enc);
	if (m->dn) rnnoise_destroy(m->dn);
	m->enc = NULL;
	m->dn = NULL;
}

void QWLV_Mic_Drop(qwlv_mic_t *m)
{
	m->halfn = m->framen = 0;
	m->preroll_n = 0;   // speech from before the gap: late now
}

void QWLV_Mic_Reset(qwlv_mic_t *m)
{
	QWLV_Mic_Drop(m);
	m->sending = 0;
	m->level = m->speech = 0;
	m->agc_db = m->agc_speech_db = 0;
	m->agc_lin = 1;
	m->agc_frames = 0;
}

// The automatic level's gain for these 10 ms (linear), learning from them.
static float Agc(qwlv_mic_t *m, const qwlv_mic_set_t *s, const float *v, float prob)
{
	float sum = 0, peak = 0, db;
	int i;
	if (!s->agc) {
		m->agc_db *= 0.9f;   // off: back to unity, not with a jump
		return Lin(m->agc_db);
	}
	for (i = 0; i < QWLV_HALF; i++) {
		sum += v[i] * v[i];
		peak = fabsf(v[i]) > peak ? fabsf(v[i]) : peak;
	}
	db = QWLV_Db(sum, QWLV_HALF);
	if (prob > AGC_SPEECH && db > AGC_QUIET) {
		// quick at first (a second of speech sets it), then a slow average
		float k = m->agc_frames < 100 ? 0.1f : 0.015f;
		m->agc_speech_db = m->agc_frames ? m->agc_speech_db + (db - m->agc_speech_db) * k : db;
		m->agc_frames++;
	}
	if (m->agc_frames) {
		float want = QWLV_CLAMP(AGC_TARGET - m->agc_speech_db, AGC_MIN, AGC_MAX);
		m->agc_db = want > m->agc_db ? Minf(want, m->agc_db + AGC_UP) : Maxf(want, m->agc_db - AGC_DOWN);
	}
	if (peak > 0) m->agc_db = Maxf(AGC_MIN, Minf(m->agc_db, 20.0f * log10f(AGC_CEILING / peak)));
	return Lin(m->agc_db);
}

// 10 ms in m->half, cleaned into the frame filling up; the meter and the gate's inputs.
static void Clean(qwlv_mic_t *m, const qwlv_mic_set_t *s)
{
	float y[QWLV_HALF], g0, g1, sum = 0, lv;
	float prob = rnnoise_process_frame(m->dn, y, m->half);
	int i;
	if (!s->denoise) memcpy(y, m->half, sizeof(y));
	g0 = m->agc_lin;
	g1 = m->agc_lin = Agc(m, s, y, prob);
	for (i = 0; i < QWLV_HALF; i++) {
		float v = y[i] * (g0 + (g1 - g0) * (i + 1) / QWLV_HALF), a = fabsf(v);   // the gain glides across the 10 ms: no zipper
		if (a > KNEE) v = (v < 0 ? -1 : 1) * (KNEE + (CEIL - KNEE) * tanhf((a - KNEE) / (CEIL - KNEE)));   // eases toward the ceiling, never past it
		m->frame[m->framen + i] = v;
		sum += v * v;
	}
	lv = QWLV_Level(QWLV_Db(sum, QWLV_HALF));
	m->level = Maxf(lv, m->level * METER_FALL);
	m->speech = Maxf(prob, m->speech * 0.9f);
	m->level_frame = m->framen ? Maxf(m->level_frame, lv) : lv;
	m->speech_frame = m->framen ? Maxf(m->speech_frame, prob) : prob;
	m->framen += QWLV_HALF;
}

static int Gate(qwlv_mic_t *m, const qwlv_mic_set_t *s, double now)
{
	switch (s->mode) {
	case QWLV_MODE_OPEN:
		return 1;
	case QWLV_MODE_PTT:
		if (s->talk) m->hang_until = now + PTT_TAIL;
		break;
	default:
		if (m->level_frame >= s->vad && m->speech_frame > VAD_SPEECH) m->hang_until = now + VAD_HOLD;
		break;
	}
	return now < m->hang_until;
}

// f added to the *n in out (only its packet's own bytes copied: the array is far bigger).
static void Put(qwlv_frame_t *out, int *n, const qwlv_frame_t *f)
{
	qwlv_frame_t *o = &out[(*n)++];
	memcpy(o->opus, f->opus, f->len);
	o->len = f->len;
	o->flags = f->flags;
	o->local = f->local;
}

// The full 20 ms frame: encoded, and out if the gate says so. For no one
// (muted by yourself or the server), or on the turn from one listener to
// another, it's encoded as silence: a spurt it cuts ends, for who was hearing
// it, on a frame with none of you in it, and none is kept to go first later.
static void Frame(qwlv_mic_t *m, const qwlv_mic_set_t *s, double now, qwlv_frame_t *out, int *n)
{
	short pcm[QWLV_FRAME];
	qwlv_frame_t f;
	int to = !s->mute && !s->blocked ? QWLV_TO_ALL : s->hear ? QWLV_TO_SELF : QWLV_TO_NONE;
	int was = m->to, turning = was != QWLV_TO_NONE && was != to;
	int i, go, quiet = to == QWLV_TO_NONE || turning;

	m->framen = 0;
	for (i = 0; i < QWLV_FRAME; i++) pcm[i] = quiet ? 0 : (short)QWLV_CLAMP(m->frame[i], -32767.0f, 32767.0f);
	if (m->bitrate != s->bitrate) {
		m->bitrate = s->bitrate;
		opus_encoder_ctl(m->enc, OPUS_SET_BITRATE(s->bitrate));
	}
	f.len = opus_encode(m->enc, pcm, QWLV_FRAME, f.opus, sizeof(f.opus));
	if (f.len <= 0) return;   // (a turn not encoded is still to be made: the next frame's)
	m->to = to;

	go = Gate(m, s, now) && !quiet;
	f.flags = !go && m->sending ? QWLV_V_END : 0;
	f.local = (turning ? was : to) != QWLV_TO_ALL;
	if (go && !m->sending) {
		for (i = 0; i < m->preroll_n; i++) Put(out, n, &m->preroll[i]);
	}
	if (go || m->sending) {
		Put(out, n, &f);
		m->preroll_n = 0;
	}
	else if (quiet) m->preroll_n = 0;
	else {
		if (m->preroll_n == QWLV_PREROLL) {   // the oldest goes
			memmove(m->preroll, m->preroll + 1, sizeof(m->preroll[0]) * (QWLV_PREROLL - 1));
			m->preroll_n--;
		}
		Put(m->preroll, &m->preroll_n, &f);
	}
	m->sending = go;
}

int QWLV_Mic_Feed(qwlv_mic_t *m, const qwlv_mic_set_t *s, const short *pcm, int n, double now, qwlv_frame_t *out)
{
	float gain = Lin(s->gain_db);
	int i, nout = 0;
	for (i = 0; i < n; i++) {
		m->half[m->halfn++] = pcm[i] * gain;
		if (m->halfn < QWLV_HALF) continue;
		m->halfn = 0;
		Clean(m, s);
		if (m->framen == QWLV_FRAME) Frame(m, s, now, out, &nout);
	}
	return nout;
}

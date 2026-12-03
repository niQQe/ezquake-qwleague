/*
In-client voice: a speaker on the game server's wire. Siblings and the unit's
shape: qwl_voice_internal.h.

The wire's sequence byte counts 2.5 ms steps and wraps every 640 ms, and
says nothing of a talk spurt's end; the jitter buffer wants a 16-bit number
per 20 ms frame. So:

  a run        frames of one speaker that follow one another: the same
               generation, each within RUN_GAP of the last. The next frame
               after a pause (or in another generation) starts a run from
               the clock: its numbers carry on from where the last run's
               stopped, as far on as the time that passed, so a late packet
               of the old run and a new run's first never share a number
               and the jitter buffer sees the gap as it was.
  unwrapping   in a run the byte's lap is the one nearest where the clock
               says the run has got to; RUN_GAP keeps that under half a lap
               (320 ms) from the newest frame, so it's never in doubt.
  the grid     a run's frames are 20 ms apart in steps: a packet off that
               grid, or not 20 ms of Opus at all, is refused.

No engine, no SDL: tools/tests/test_voice_wire.c runs it on its own.
*/

#define QWLV_STANDALONE
#include "qwl_voice_internal.h"

#include <string.h>
#include <opus/opus.h>

#define RUN_GAP     0.3     // seconds of nothing from the speaker: the next frame starts a run
#define STEPS_PER_S 400.0   // the wire's 2.5 ms steps in a second
#define MAX_SKIP    500     // frames a run may start after the last one's end, at most
#define LAP         256     // the sequence byte's range

void QWLV_Wire_Reset(qwlv_wire_t *w)
{
	memset(w, 0, sizeof(*w));
}

// The value equal to seq modulo a lap that is nearest to want.
static long long Nearest_Lap(long long want, int seq)
{
	long long d = want - seq + LAP / 2;
	long long laps = d / LAP;
	if (d % LAP < 0) laps--;
	return seq + LAP * laps;
}

// A run begins at this message. Its numbers follow the last run's by the
// frames that passed between, less the one this message is.
static void Start_Run(qwlv_wire_t *w, const qwlv_wire_msg_t *m, double now)
{
	long long skip = 0;
	if (w->started) {
		double frames = (now - w->at_last) * 1000.0 / QWLV_FRAME_MS;
		skip = (long long)QWLV_CLAMP(frames + 0.5, 1.0, (double)MAX_SKIP + 1.0) - 1;
	}
	w->out0 = (unsigned short)(w->out_last + 1 + skip);
	w->out_last = w->out0;
	w->t0 = w->t_last = m->seq_byte;
	w->gen = m->gen_byte & 0x0f;
	w->at_last = now;
	w->run = 1;
	w->started = 1;
}

int QWLV_Wire_Frame(qwlv_wire_t *w, const qwlv_wire_msg_t *m, double now, unsigned short *seq)
{
	long long t, n;
	double since;

	if (m->len <= 0 || m->len > QWLV_MAX_OPUS || ((m->gen_byte >> 4) & 0x0f) != QWLV_WIRE_OPUS
	    || opus_packet_get_nb_samples(m->opus, m->len, QWLV_RATE) != QWLV_FRAME) {
		w->refused++;
		return 0;
	}
	since = now - w->at_last;
	if (!w->run || (m->gen_byte & 0x0f) != w->gen || since > RUN_GAP || since < 0) {
		Start_Run(w, m, now);
		*seq = w->out0;
		return 1;
	}
	t = Nearest_Lap(w->t_last + (long long)(since * STEPS_PER_S), m->seq_byte & (LAP - 1));
	n = t - w->t0;
	if (n % QWLV_WIRE_FRAME_STEPS != 0) {   // off the run's 20 ms grid
		w->refused++;
		return 0;
	}
	if (t > w->t_last) {   // the newest: a late or repeated one doesn't move the clock
		w->t_last = t;
		w->at_last = now;
		w->out_last = (unsigned short)(w->out0 + n / QWLV_WIRE_FRAME_STEPS);
	}
	*seq = (unsigned short)(w->out0 + n / QWLV_WIRE_FRAME_STEPS);
	return 1;
}

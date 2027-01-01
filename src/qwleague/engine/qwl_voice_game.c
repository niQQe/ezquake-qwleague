/*
In-client voice on the game server's wire (ezQuake's, FTE's): the queues
between the main thread, which alone talks to the server, and the worker,
which alone has the mic, the codec and the speakers. Siblings and the unit's
shape: qwl_voice_internal.h.

  in    S_Voip_Parse (main thread) hands each voice message to
        QWL_VoiceGame_Receive, which stamps it and queues it; the worker pops
        them, numbers them (qwl_voice_wire.c) and plays them.
  out   the worker queues each frame the mic makes; the next packet to the
        server (QWL_VoiceGame_Transmit, from S_Voip_Transmit) takes what
        fits, a message each, with the generation and sequence the wire has:
        a new generation for each talk spurt, the sequence stepping 8
        (20 ms in 2.5 ms steps) for each frame.

One lock, game_lock, guards both queues and their counters; the sender's
numbering (tx) is the main thread's alone. Nothing waits on the other side:
a full in-queue drops the new frame, a full out-queue the oldest.
*/

#include "quakedef.h"
#include "qwl_voice.h"
#include "qwl_voice_internal.h"
#include "qwl_voice_game.h"

#include <SDL.h>

#define IN_MAX     64     // frames waiting for the worker: a team's burst after a stall
#define OUT_MAX    16     // ours waiting for a packet (320 ms): an older one is worth less than a newer
#define SPURT_GAP  0.25   // seconds without a frame of ours that make the next one a new talk spurt
#define MSG_EXTRA  5      // a voice message's bytes besides the packet: clc, generation, sequence, length (2)

static SDL_mutex *game_lock;
static SDL_atomic_t game_on;
static qbool game_hush;           // main thread only: QWLV_Game_Hush

static struct {
	qwlv_game_in_t q[IN_MAX];
	unsigned head, tail;          // counted up, used modulo IN_MAX: head - tail frames waiting
} in_q;

static struct {
	qwlv_game_out_t q[OUT_MAX];
	unsigned head, tail;
} out_q;

static struct {                   // main thread only: how our frames are numbered on the wire
	int gen, seq;
	qbool fresh;                  // the last frame sent ended its spurt (or none yet)
	double last_at;               // the last frame sent, QWLV_Now
	qbool took_over;              // upstream's own capture shut down for us
} tx;

void QWLV_Game_Init(void)
{
	game_lock = SDL_CreateMutex();
	SDL_AtomicSet(&game_on, 0);
}

qbool QWLV_Game_On(void)
{
	return SDL_AtomicGet(&game_on) != 0;
}

void QWLV_Game_Set(qbool on)
{
	if (!game_lock || (SDL_AtomicGet(&game_on) != 0) == (on != 0)) return;
	SDL_LockMutex(game_lock);
	in_q.head = in_q.tail = 0;
	out_q.head = out_q.tail = 0;
	SDL_UnlockMutex(game_lock);
	SDL_AtomicSet(&game_on, on != 0);
}

void QWLV_Game_Hush(qbool on)
{
	game_hush = on;
}

int QWLV_Game_Pop(qwlv_game_in_t *out)
{
	int got = 0;
	if (!game_lock) return 0;
	SDL_LockMutex(game_lock);
	if (in_q.head != in_q.tail) {
		*out = in_q.q[in_q.tail % IN_MAX];
		in_q.tail++;
		got = 1;
	}
	SDL_UnlockMutex(game_lock);
	return got;
}

void QWLV_Game_Push(const qwlv_frame_t *f, double at)
{
	if (!game_lock) return;
	SDL_LockMutex(game_lock);
	if (out_q.head - out_q.tail >= OUT_MAX) out_q.tail++;
	out_q.q[out_q.head % OUT_MAX].f = *f;
	out_q.q[out_q.head % OUT_MAX].at = at;
	out_q.head++;
	SDL_UnlockMutex(game_lock);
}

// Whether a voice message from slot is a teammate's to play. The server routes
// team voice itself, but a routing bug in older mvdsv builds (1 << (j & 3))
// lets it reach slots four apart, opponents among them, and a server may echo
// us back: so not our own slot, not a spectator, not another team. Judged by
// the game's own team strings, which need no roster and no wait after spawn.
static qbool Teammate(unsigned int slot)
{
	player_info_t *p;   // (not const: Info_ValueForKey takes a plain string)
	if (slot >= MAX_CLIENTS || (int)slot == cl.playernum || cl.playernum < 0 || cl.playernum >= MAX_CLIENTS) return false;
	p = &cl.players[slot];
	if (!p->name[0] || p->spectator) return false;
	return !strcmp(Info_ValueForKey(p->userinfo, "team"), Info_ValueForKey(cl.players[cl.playernum].userinfo, "team"));
}

qbool QWL_VoiceGame_Receive(unsigned int sender, int gen_byte, int seq_byte, const unsigned char *data, int bytes)
{
	qwlv_game_in_t *e;
	if (cls.demoplayback) return false;
	if (game_hush) return true;   // left: whatever its codec, not upstream's to play either
	if (!game_lock || !QWLV_Game_On()) return false;
	if (((gen_byte >> 4) & 15) != QWLV_WIRE_OPUS) return false;   // Speex is upstream's to play
	if (bytes <= 0 || bytes > QWLV_MAX_OPUS || !Teammate(sender)) return true;   // not for us to play: taken, and dropped
	SDL_LockMutex(game_lock);
	if (in_q.head - in_q.tail < IN_MAX) {
		e = &in_q.q[in_q.head % IN_MAX];
		e->slot = (int)(sender & (MAX_CLIENTS - 1));
		e->gen_byte = gen_byte & 255;
		e->seq_byte = seq_byte & 255;
		e->len = bytes;
		e->at = QWLV_Now();
		memcpy(e->opus, data, (size_t)bytes);
		in_q.head++;
	}
	SDL_UnlockMutex(game_lock);
	return true;
}

// The next frame of ours, copied out (it stays queued: Out_Done takes it once it's written); 0 when none.
static int Out_Peek(qwlv_game_out_t *f)
{
	int got = 0;
	SDL_LockMutex(game_lock);
	if (out_q.head != out_q.tail) {
		*f = out_q.q[out_q.tail % OUT_MAX];
		got = 1;
	}
	SDL_UnlockMutex(game_lock);
	return got;
}

static void Out_Done(void)
{
	SDL_LockMutex(game_lock);
	if (out_q.head != out_q.tail) out_q.tail++;
	SDL_UnlockMutex(game_lock);
}

static void Out_Clear(void)
{
	SDL_LockMutex(game_lock);
	out_q.tail = out_q.head;
	SDL_UnlockMutex(game_lock);
}

// The generation and sequence for a frame, then the next ones'.
static void Number(const qwlv_game_out_t *f, int *gen, int *seq)
{
	if (tx.fresh || f->at - tx.last_at > SPURT_GAP) tx.gen = (tx.gen + 1) & 15;
	*gen = tx.gen;
	*seq = tx.seq;
	tx.seq = (tx.seq + QWLV_WIRE_FRAME_STEPS) & 255;
	tx.fresh = (f->f.flags & QWLV_V_END) != 0;
	tx.last_at = f->at;
}

qbool QWL_VoiceGame_Transmit(unsigned char clc, sizebuf_t *buf)
{
	qwlv_game_out_t f;
	int gen, seq;

	if (!game_lock || (!QWLV_Game_On() && !game_hush)) {
		tx.took_over = false;
		tx.fresh = true;
		return false;
	}
	if (!tx.took_over) {   // its mic, if it had one open, is ours to use now: no second capture
#ifdef FTE_PEXT2_VOICECHAT
		S_Capture_Shutdown();
#endif
		tx.took_over = true;
	}
	if (!buf || game_hush) {   // may not send now (voice is off or left, or no server): what's waiting would be stale
		Out_Clear();
		return true;
	}
	while (Out_Peek(&f)) {
		if (buf->maxsize - buf->cursize < f.f.len + MSG_EXTRA) break;   // the next packet takes it
		Number(&f, &gen, &seq);
		MSG_WriteByte(buf, clc);
		MSG_WriteByte(buf, (QWLV_WIRE_OPUS << 4) | gen);
		MSG_WriteByte(buf, seq);
		MSG_WriteShort(buf, f.f.len);
		SZ_Write(buf, f.f.opus, f.f.len);
		Out_Done();
	}
	return true;
}

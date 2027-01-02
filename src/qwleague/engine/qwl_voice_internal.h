/*
In-client voice, what its files share. The public calls are in qwl_voice.h.

  qwl_voice.c          the main thread's side: requests, the ticket, auto-join, cues, status
  qwl_voice_worker.c   the worker: the connection, the devices, mixing, the status it reports
  qwl_voice_mic.c      the mic: clean, level, gate, encode
  qwl_voice_jitter.c   a speaker: their jitter buffer, decoding, catching up
  qwl_voice_net.c      the wire: the socket, its crypto, the body encoding

The mic, a speaker and the wire depend on nothing of the engine's (no
quakedef.h, no SDL), so each builds and runs on its own: the protocol against
a relay (tools/voice/qwl_voice_probe.c), the audio under test
(tools/voice/qwl_voice_test.c). Those define QWLV_STANDALONE before including
this; everything else gets the engine half too (SDL with it), and must include
quakedef.h and qwl_voice.h first. The protocol itself: docs/voice.md in the
qwleague repo; the relay: backend/voice-go there.
*/
#ifndef QWL_VOICE_INTERNAL_H
#define QWL_VOICE_INTERNAL_H

#include <stddef.h>

// ---- the wire (qwl_voice_net.c)

#define QWLV_PROTO 2   // the relay refuses another (qwl-voice, backend/voice-go)

enum {   // packet types
	QWLV_HELLO = 0x01, QWLV_WELCOME, QWLV_ROSTER, QWLV_VOICE, QWLV_STATE,
	QWLV_PING, QWLV_PONG, QWLV_BYE, QWLV_CHANNEL, QWLV_ADMIN
};
enum {   // a member's flags (ROSTER), yours (HELLO, STATE: the first two)
	QWLV_F_SELF_MUTE = 1, QWLV_F_SELF_DEAF = 2, QWLV_F_SRV_MUTE = 4, QWLV_F_ADMIN = 8
};
enum { QWLV_CAP_ADMIN = 1, QWLV_CAP_ANYCHAN = 2 };   // WELCOME caps
enum {   // VOICE flags
	QWLV_V_END = 1,     // the last frame of a talk spurt
	QWLV_V_NOEND = 2    // a frame of a speaker whose wire has no such mark (the game server's): their spurt ends on silence
};
enum {   // BYE reasons
	QWLV_BYE_LEFT, QWLV_BYE_REPLACED, QWLV_BYE_KICKED, QWLV_BYE_TIMEOUT, QWLV_BYE_REJECTED, QWLV_BYE_SHUTDOWN,
	QWLV_BYE_ENDED   // the match is over: the API closed its room
};

#define QWLV_HDR        11     // type, sid, counter
#define QWLV_RAND       16     // each side's random bytes for a session's key (HELLO's, WELCOME's)
#define QWLV_WHDR       (3 + QWLV_RAND + 8)   // WELCOME's header: type, sid, the relay's random bytes, counter
#define QWLV_TAG        16     // AES-GCM's
#define QWLV_IPUDP      28     // what IPv4 and UDP add to every packet (the rates shown count it)
#define QWLV_MAXPKT     1400
#define QWLV_TICKET_MAX 1024

typedef struct qwlv_net_s qwlv_net_t;

// The socket and the ticket's key (key: the API's, 16 bytes; copied, and wiped
// at QWLV_Close); NULL with a reason in err when the host doesn't resolve or
// the platform has no crypto for it. Each open is a connection of its own:
// its own random bytes, so its own session key once a WELCOME comes.
qwlv_net_t *QWLV_Open(const char *host, int port, const unsigned char key[16], char *err, size_t errn);
void QWLV_Close(qwlv_net_t *n);

// The little-endian body encoding (str = u8 length + bytes). A writer that
// runs out of room, or a reader past the end, sets bad and stops.
typedef struct { unsigned char *b; int len, cap, bad; } qwlv_w_t;
typedef struct { const unsigned char *b; int len, pos, bad; } qwlv_r_t;
void QWLV_W8(qwlv_w_t *w, unsigned v);
void QWLV_W16(qwlv_w_t *w, unsigned v);
void QWLV_W64(qwlv_w_t *w, unsigned long long v);
void QWLV_WStr(qwlv_w_t *w, const char *s);
void QWLV_WBytes(qwlv_w_t *w, const unsigned char *p, int n);
unsigned QWLV_R8(qwlv_r_t *r);
unsigned QWLV_R16(qwlv_r_t *r);
unsigned QWLV_R32(qwlv_r_t *r);
unsigned long long QWLV_R64(qwlv_r_t *r);
void QWLV_RStr(qwlv_r_t *r, char *out, size_t cap);

// Sends: HELLO carries the ticket in the clear, sealed under the ticket's key;
// everything after it under the session's key (from the WELCOME), with the
// sid it gave. True when it went (a bad body, or no session yet, never goes).
int  QWLV_SendHello(qwlv_net_t *n, const char *ticket, unsigned flags);
int  QWLV_Send(qwlv_net_t *n, int type, const qwlv_w_t *body);
void QWLV_SetSid(qwlv_net_t *n, int sid);

// The next authenticated packet, without waiting: its type, the opened body in
// body (QWLV_MAXPKT + 1 bytes) and its length. 0 nothing waiting; -1 the relay
// refused us in the clear, its reason in body as a C string. A WELCOME starts
// the session (its key from both sides' random bytes) and comes back without
// the HELLO counter it echoed; one older than the session's own is dropped.
int QWLV_Recv(qwlv_net_t *n, unsigned char *body, int *len);

// ---- audio, both ways: 48 kHz mono, 20 ms Opus frames

#define QWLV_RATE     48000
#define QWLV_FRAME    960      // 20 ms: one Opus frame
#define QWLV_FRAME_MS 20
#define QWLV_MAX_OPUS 1000     // the relay forwards nothing bigger

#define QWLV_CLAMP(v, lo, hi) ((v) < (lo) ? (lo) : (v) > (hi) ? (hi) : (v))

// The level of n samples (summed squares of int16-scale values), in dBFS;
// and on the meter's scale, 0..1 for -60..0 dBFS (yours and a speaker's alike).
// Both in qwl_voice_mic.c.
float QWLV_Db(float sumsq, int n);
float QWLV_Level(float db);

// ---- a speaker (qwl_voice_jitter.c)
//
// What arrives goes in by sequence and waits a little (40 ms, more as their
// arrivals wobble); a lost frame is filled from the next one's FEC copy, else
// by Opus's concealment; a buffer that has drifted deep catches up by playing
// two frames as one, crossfaded.

#define QWLV_JB 32   // frames held: 640 ms

typedef struct {
	struct OpusDecoder *dec;
	unsigned char data[QWLV_JB][QWLV_MAX_OPUS];
	short len[QWLV_JB];
	unsigned short seq[QWLV_JB];
	unsigned char flags[QWLV_JB];
	unsigned char have[QWLV_JB];
	int playing;                    // a spurt under way
	int idle_end;                   // their wire marks no spurt's end: silence ends it (QWLV_V_NOEND, as of the last frame)
	unsigned short next;            // the sequence due out next
	double start_at;                // a spurt's first frame, not before
	int arrived;
	double last_arrival;
	unsigned short last_seq;
	float jitter_ms;                // RFC 3550 interarrival jitter
	int concealed_run;              // frames in a row with nothing real
	int since_merge;                // frames since the last catch-up
	float concealed;                // share of recent frames concealed (EMA)
	unsigned merges;                // catch-ups, all told
	float level;                    // 0..1, how loud their last real frame was
	double talk_until;              // talking while now is before it
} qwlv_jitter_t;

int   QWLV_Jitter_Init(qwlv_jitter_t *j);    // its decoder; 0 when Opus refused
void  QWLV_Jitter_Free(qwlv_jitter_t *j);
void  QWLV_Jitter_Reset(qwlv_jitter_t *j);   // another speaker: empty, the decoder and the stats fresh
void  QWLV_Jitter_Insert(qwlv_jitter_t *j, unsigned short seq, int flags, const unsigned char *opus, int len, double now);
// One 20 ms frame added into out at gain; 0 when they're silent.
int   QWLV_Jitter_Pull(qwlv_jitter_t *j, float *out, float gain, double now);
int   QWLV_Jitter_Buffered(const qwlv_jitter_t *j);   // frames waiting

// ---- the game server's wire, one speaker's (qwl_voice_wire.c)
//
// Voice in the game's own messages (ezQuake's, FTE's): one Opus packet each,
// with a generation byte (the codec in its high four bits, the sender's
// capture restarts in the low) and a one-byte sequence in 2.5 ms steps, which
// wraps every 640 ms. The jitter buffer wants one 16-bit number per 20 ms
// frame; this makes them. Only 20 ms Opus is taken: ezQuake sends nothing
// else, and what isn't that is refused and counted.

#define QWLV_WIRE_OPUS        2                        // the codec number in the generation byte
#define QWLV_WIRE_FRAME_STEPS (QWLV_FRAME / (QWLV_RATE / 400))   // 2.5 ms steps in a frame: 8

typedef struct {
	int gen_byte, seq_byte;          // as they came, 0..255
	const unsigned char *opus;       // the packet, not kept
	int len;
} qwlv_wire_msg_t;

typedef struct {
	int run;                         // a run under way: frames that follow one another in one generation
	int started;                     // there has been a run
	int gen;
	long long t0, t_last;            // the run's first frame's step, the newest's, unwrapped past 255
	unsigned short out0;             // the number the run's first frame goes out as
	unsigned short out_last;         // ...and the newest's, where the next run carries on from
	double at_last;                  // when the newest came
	unsigned refused;                // messages turned away, all told
} qwlv_wire_t;

void QWLV_Wire_Reset(qwlv_wire_t *w);   // another speaker: no run, the count of refusals too

// One message from the speaker, at time now (seconds, monotonic, taken when the
// message arrived: not when it's handled). 1 with the frame's number in
// *seq for the jitter buffer; 0 when refused (not 20 ms of Opus, a packet
// the size limit or the grid of the run's frames doesn't allow). A late or
// repeated packet still gets its number; the jitter buffer sorts it out.
// Not thread-safe: one speaker's state is one thread's. Any bytes are safe.
int QWLV_Wire_Frame(qwlv_wire_t *w, const qwlv_wire_msg_t *m, double now, unsigned short *seq);

// ---- the mic (qwl_voice_mic.c)
//
// Captured samples in; 10 ms at a time: gain, RNNoise (noise out, and how
// likely this is speech), the automatic level, a soft limiter; every 20 ms an
// Opus frame, and the gate (push-to-talk, voice activity, open) decides
// whether it goes. The last two that didn't are kept, so voice activity opens
// with the syllable that tripped it. While you're muted nothing is made for
// anyone else; hearing yourself (hear) still gets yours, each marked local.

#define QWLV_HALF    480   // 10 ms: one RNNoise frame
#define QWLV_PREROLL 2

enum { QWLV_MODE_PTT, QWLV_MODE_VAD, QWLV_MODE_OPEN };   // qwl_voice_mode_t's values

typedef struct {
	int mode;
	float vad;          // the activity threshold, 0..1 of the meter
	float gain_db;      // manual gain, before everything
	int denoise, agc;
	int mute;           // self-muted
	int blocked;        // server-muted: encoded, never sent
	int hear;           // muted either way, your frames still come out, local: for your own ears
	int talk;           // push-to-talk held
	int bitrate;        // bit/s
} qwlv_mic_set_t;

typedef struct {
	unsigned char opus[QWLV_MAX_OPUS];
	int len, flags;
	int local;          // made while you're muted, for hearing yourself: never sent to anyone
} qwlv_frame_t;

enum { QWLV_TO_NONE, QWLV_TO_SELF, QWLV_TO_ALL };   // who the mic's frames are for

typedef struct {
	struct OpusEncoder *enc;
	struct DenoiseState *dn;
	int bitrate;
	float half[QWLV_HALF];          // the 10 ms filling up
	int halfn;
	float frame[QWLV_FRAME];        // the 20 ms filling up, cleaned
	int framen;
	float level_frame, speech_frame;   // this frame's loudest 10 ms, its most speech-like
	float level, speech;            // the meter: 0..1 (-60..0 dBFS), RNNoise's speech probability; both fall back slowly
	float agc_db, agc_lin, agc_speech_db;   // the automatic level: its gain now (dB, linear), your speech's level as heard
	int agc_frames;                 // speech heard by it (0: no idea yet)
	qwlv_frame_t preroll[QWLV_PREROLL];
	int preroll_n;
	int to;                         // who the last frame was for (QWLV_TO_*)
	int sending;                    // the gate was open on the last frame
	double hang_until;              // ...and stays open till
} qwlv_mic_t;

// Out-frames one Feed of n samples can produce at most.
#define QWLV_MIC_OUT(n) (((n) / QWLV_FRAME + 1) * (QWLV_PREROLL + 1))

int  QWLV_Mic_Init(qwlv_mic_t *m);    // its encoder and RNNoise; 0 when either refused
void QWLV_Mic_Free(qwlv_mic_t *m);
void QWLV_Mic_Drop(qwlv_mic_t *m);    // a backlog thrown away: nothing half-filled or held back (what it's learnt kept)
void QWLV_Mic_Reset(qwlv_mic_t *m);   // another device: that, and its level learnt afresh
// n captured samples in; the frames out, in order (out holds QWLV_MIC_OUT(n)):
// to send, but for the local ones, which the caller must keep to itself; how many.
int  QWLV_Mic_Feed(qwlv_mic_t *m, const qwlv_mic_set_t *s, const short *pcm, int n, double now, qwlv_frame_t *out);

// ---- the controls and the worker (qwl_voice.c, qwl_voice_worker.c): engine side only
#ifndef QWLV_STANDALONE
#ifndef QWL_VOICE_H
#error "qwl_voice_internal.h: include quakedef.h and qwl_voice.h first (or define QWLV_STANDALONE)"
#endif
#include <SDL.h>

double QWLV_Now(void);   // seconds, monotonic: the worker's clock, which the game's hooks stamp what they hand it with

// ---- voice on the game server (qwl_voice_game.c)
//
// The game's own messages carry voice (snd_voip.c's hooks): what arrives is
// queued with its time for the worker, which numbers it (qwl_voice_wire.c) and
// plays it; our frames the worker queues go out in the next packets the main
// thread sends. The main thread's calls to it are in qwl_voice_game.h.

enum { QWLV_VIA_RELAY, QWLV_VIA_GAME };   // how a speaker's frames reach us
#define QWLV_GAME_KBPS_MAX 32             // our bitrate's ceiling on the game server (kbit/s): a team's voice rides every player's packets
#define QWLV_GAME_CHANNEL "team"         // the one channel the status shows on the game server

typedef struct {
	int slot, gen_byte, seq_byte, len;   // the speaker's slot, the wire's two bytes, the packet's length
	double at;                           // QWLV_Now when it came
	unsigned char opus[QWLV_MAX_OPUS];
} qwlv_game_in_t;

typedef struct {
	qwlv_frame_t f;
	double at;                           // QWLV_Now when the mic made it
} qwlv_game_out_t;

void QWLV_Game_Init(void);          // the queues' lock; once, before the worker starts
qbool QWLV_Game_On(void);           // the game server carries our voice now (any thread)
void QWLV_Game_Set(qbool on);       // the main thread says so; on a change what's queued is dropped
// You left your match's voice: the game server's is dropped and nothing sent,
// by us or by ezQuake's own. Main thread.
void QWLV_Game_Hush(qbool on);
// The next frame that came, into *out; 0 when none is waiting. Worker only.
int  QWLV_Game_Pop(qwlv_game_in_t *out);
// A frame of ours to go out; the oldest is dropped when sixteen wait (the main thread isn't sending). Worker only.
void QWLV_Game_Push(const qwlv_frame_t *f, double at);

#define QWLV_PREFS 64   // speakers' volume / mute remembered, by user id

typedef struct {
	int uid;
	float volume;
	qbool mute;
} qwlv_pref_t;

// What the worker is to join: handed over whole when a ticket comes in.
typedef struct {
	int gen;                        // bumped per join and per leave: never repeats
	char host[128];                 // "" = out of voice
	int port;
	char ticket[QWLV_TICKET_MAX + 1];
	unsigned char key[16];
} qwlv_join_t;

// Everything else the main thread wants, copied by the worker every turn.
typedef struct {
	qwlv_mic_set_t mic;
	float volume;
	qbool deafen, hearself;
	char input[64], output[64];
	Uint32 monitor_until;           // SDL ticks: the mic stays open for the lab's meter till then
	char channel[16];
	int channel_gen;
	int admin_sid, admin_op, admin_gen;
	qwlv_pref_t prefs[QWLV_PREFS];
	int nprefs;
	qwl_voice_gpeer_t game[QWL_VOICE_PEERS];   // who's who on the game server (QWL_Voice_SetGameRoster)
	int ngame;
	qbool quit;
} qwlv_want_t;

// What the worker reports. It never prints (the console is the main
// thread's): what's worth a line it leaves here for QWL_Voice_Frame.
typedef struct {
	qwl_voice_status_t st;
	int gen;                        // the join (qwlv_join.gen) st is about
	int need_ticket;                // the join whose ticket the relay refused as expired (0 none)
	qbool final;                    // kicked, or replaced by another join: don't try again by ourselves
	qbool mic_broken;               // the mic's codec didn't start: listening only
	qbool room_full;                // a roster with more than QWL_VOICE_PEERS
	int ndevs[2];                   // [0] playback, [1] capture
	char devs[2][QWL_VOICE_DEVICES][64];
} qwlv_got_t;

// All under qwlv_lock.
extern SDL_mutex *qwlv_lock;
extern qwlv_join_t qwlv_join;
extern qwlv_want_t qwlv_want;
extern qwlv_got_t qwlv_got;

int QWLV_Worker(void *unused);   // the worker's loop, till qwlv_want.quit

#endif

#endif

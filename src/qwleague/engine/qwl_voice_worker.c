/*
In-client voice: the worker. Siblings and the unit's shape:
qwl_voice_internal.h.

One thread of its own (a pool of one, started with the others at
QWL_Host_Init) runs every few milliseconds, and alone touches the devices,
the codec and the socket:

  connection   HELLO with the ticket till the relay welcomes us; a ping a
               second; quiet for 4 s and it asks again; mute / deafen,
               channel and admin requests passed on as they change
  mic          SDL capture drained into the mic (qwl_voice_mic.c); what
               comes out is sent, and kept for hearing yourself
  speakers     what arrives into each speaker's buffer (qwl_voice_jitter.c)
  playback     a device of its own, kept ~40 ms ahead, every speaker mixed
               at their own volume
  status       what the main thread shows, under qwlv_lock

It reads what the main thread wants (qwlv_want, and qwlv_join when a new one
is handed over) once a turn, under qwlv_lock.
*/

#include "quakedef.h"
#include "qwl_voice.h"
#include "qwl_voice_internal.h"

#include <SDL.h>

#define OUT_AHEAD     (2 * QWLV_FRAME)   // samples kept queued on the playback device
#define OUT_BEHIND    (QWLV_RATE / 5)    // ...past this it fell behind (a stall): start over, not late
#define CAP_BEHIND    (QWLV_RATE / 5)    // a capture backlog past this is dropped: the newest speech, not late speech
#define CAP_CHUNK     (2 * QWLV_FRAME)   // capture drained this much at a time
#define HELLO_EVERY   1.0                // seconds between HELLOs while not in
#define STATE_EVERY   0.5                // seconds between STATEs while the relay's flags disagree with ours
#define HELLO_TRIES   8                  // ...before a first join gives up
#define REFUSALS      3                  // the relay's refusals in a row (one a HELLO) before one is believed
#define QUIET_LOST    4.0                // seconds of nothing from the relay before asking again
#define PING_EVERY    1.0
#define DEVICE_RETRY  2.0                // seconds before a device that wouldn't open is tried again
#define DEVICE_LIST   2.0                // seconds between device listings
#define TICK_BUSY     4                  // ms between turns while in voice or the mic is open
#define TICK_IDLE     50

typedef struct {
	qbool used;
	int via;                         // QWLV_VIA_*: the transport that brings them...
	int key;                         // ...and who they are to it: the relay's sid, the game's slot
	qwlv_wire_t wire;                // the game's: their sequence made frame numbers
	qwlv_jitter_t jb;
} vspeaker_t;

// One frame of a speaker's, as a transport hands it in: the relay's own numbering and flags,
// or the game's two wire bytes, which the speaker's wire turns into numbers.
typedef struct {
	int via, key;
	unsigned short seq;
	int flags;
	int gen_byte, seq_byte;
	const unsigned char *opus;
	int len;
} vframe_in_t;

typedef struct {
	// the connection
	qwlv_net_t *net;
	int gen;                         // qwlv_join.gen this is for
	qwl_voice_state_t state;
	char error[128];
	int sid;
	double hello_at, rx_at, ping_at, state_at;
	int hellos;
	int refusals, refused_hello;     // refusals in a row, and the HELLO the last answered
	int channel_gen, admin_gen;
	int relay_flags;                 // ours as the relay last told us (our roster entry): self mute / deafen, server mute
	char channel[16];
	qbool admin, any_channel;
	unsigned short seq;              // our voice's
	int rtt_ms, up_loss;
	unsigned voice_sent, sent_at_ping, sent_at_pong, rx_at_pong;
	int bytes_up, bytes_down, kbps_up, kbps_down;
	double rate_at;
	int nroster;
	qwl_voice_peer_t roster[QWL_VOICE_PEERS];

	// the devices
	SDL_AudioDeviceID cap, out;
	char cap_name[64], out_name[64];        // what was asked for ("" the system's)...
	qbool cap_fallback, out_fallback;       // ...and the system's taken instead, that one being gone
	double dev_retry_at, devs_at;
	int ndevs[2];
	char devs[2][QWL_VOICE_DEVICES][64];    // the last listing: [0] playback, [1] capture

	qbool game;                      // the game server carries our voice (QWLV_Game_On, as of this turn)
	qwlv_game_in_t game_in;          // the frame being taken off its queue (large: not on the stack)

	// the audio
	qbool mic_ok, self_ok;
	qwlv_mic_t mic;
	vspeaker_t speakers[QWL_VOICE_PEERS];
	qwlv_jitter_t self;              // hearing yourself, through the codec...
	unsigned short self_seq;         // ...numbered apart from what's sent: it has the local frames too
} vwork_t;

double QWLV_Now(void)
{
	return (double)SDL_GetPerformanceCounter() / (double)SDL_GetPerformanceFrequency();
}

// Whether a transport has us in voice, so the devices are wanted.
static qbool In_Voice(const vwork_t *w)
{
	return w->net != NULL || w->game;
}

// Whether a page with the mic's meter is up (QWL_Voice_Monitor).
static qbool Monitored(const qwlv_want_t *c)
{
	return !SDL_TICKS_PASSED(SDL_GetTicks(), c->monitor_until);
}

static int Self_Flags(const qwlv_want_t *c)
{
	return (c->mic.mute ? QWLV_F_SELF_MUTE : 0) | (c->deafen ? QWLV_F_SELF_DEAF : 0);
}

// ---- sending

static void Send(vwork_t *w, int type, const qwlv_w_t *body)
{
	if (QWLV_Send(w->net, type, body)) w->bytes_up += body->len + QWLV_HDR + QWLV_TAG + QWLV_IPUDP;
}

static void Send_Str(vwork_t *w, int type, const char *s)
{
	unsigned char b[260];
	qwlv_w_t wr = { b, 0, sizeof(b), 0 };
	QWLV_WStr(&wr, s);
	Send(w, type, &wr);
}

static void Send_Bye(vwork_t *w)
{
	unsigned char b[2];
	qwlv_w_t wr = { b, 0, sizeof(b), 0 };
	QWLV_W8(&wr, QWLV_BYE_LEFT);
	QWLV_WStr(&wr, "");
	Send(w, QWLV_BYE, &wr);
}

// The frame, numbered by Out_Frame, to the relay while we're in its room.
static void Send_Voice(vwork_t *w, const qwlv_frame_t *f)
{
	unsigned char b[QWLV_MAX_OPUS + 3];
	qwlv_w_t wr = { b, 0, sizeof(b), 0 };
	if (!w->net || w->state != QWL_VOICE_ON) return;
	QWLV_W16(&wr, w->seq);
	QWLV_W8(&wr, f->flags);
	QWLV_WBytes(&wr, f->opus, f->len);
	Send(w, QWLV_VOICE, &wr);
	w->voice_sent++;
}

// A frame of ours: heard by ourselves if asked, and, unless it's only for that
// (local: we're muted), numbered and sent by the transport that has us in.
static void Out_Frame(vwork_t *w, const qwlv_want_t *c, const qwlv_frame_t *f, double now)
{
	if (c->hearself && w->self_ok) QWLV_Jitter_Insert(&w->self, ++w->self_seq, f->flags, f->opus, f->len, now);
	if (f->local) return;
	w->seq++;
	Send_Voice(w, f);
	if (w->game) QWLV_Game_Push(f, now);
}

// ---- the speakers

static void Report(qbool *flag);   // (below, with the connection)

static qbool In_Roster(const vwork_t *w, int sid)
{
	int i;
	for (i = 0; i < w->nroster; i++) {
		if (w->roster[i].sid == sid) return true;
	}
	return false;
}

// Their buffer; made when make: for someone in the room only on the relay (a
// late packet from someone who left doesn't take a slot); anyone's on the game
// (a full table is reported).
static vspeaker_t *Speaker(vwork_t *w, int via, int key, qbool make)
{
	vspeaker_t *free_slot = NULL;
	int i;
	for (i = 0; i < QWL_VOICE_PEERS; i++) {
		vspeaker_t *s = &w->speakers[i];
		if (s->used && s->via == via && s->key == key) return s;
		if (!s->used && s->jb.dec && !free_slot) free_slot = s;
	}
	if (!make || (via == QWLV_VIA_RELAY && !In_Roster(w, key))) return NULL;
	if (!free_slot) {
		if (via == QWLV_VIA_GAME) Report(&qwlv_got.room_full);
		return NULL;
	}
	QWLV_Jitter_Reset(&free_slot->jb);
	QWLV_Wire_Reset(&free_slot->wire);
	free_slot->used = true;
	free_slot->via = via;
	free_slot->key = key;
	return free_slot;
}

// A frame in from a speaker, at time now: into their buffer, unless we're
// deafened. The game's wire has no mark for a spurt's end: the buffer is told so.
static void Speaker_Frame(vwork_t *w, const qwlv_want_t *c, const vframe_in_t *in, double now)
{
	vspeaker_t *s;
	unsigned short seq = in->seq;
	int flags = in->flags;
	if (c->deafen) return;
	if ((s = Speaker(w, in->via, in->key, true)) == NULL) return;
	if (in->via == QWLV_VIA_GAME) {
		qwlv_wire_msg_t m;
		m.gen_byte = in->gen_byte;
		m.seq_byte = in->seq_byte;
		m.opus = in->opus;
		m.len = in->len;
		if (!QWLV_Wire_Frame(&s->wire, &m, now, &seq)) return;
		flags = QWLV_V_NOEND;
	}
	QWLV_Jitter_Insert(&s->jb, seq, flags, in->opus, in->len, now);
}

// A user's volume and mute as we set them (1, not muted: none set).
static void Pref_Of(const qwlv_want_t *c, int uid, float *volume, qbool *mute)
{
	int j;
	*volume = 1;
	*mute = false;
	for (j = 0; j < c->nprefs; j++) {
		if (c->prefs[j].uid != uid) continue;
		*volume = c->prefs[j].volume;
		*mute = c->prefs[j].mute;
	}
}

// The user id of a relay speaker (their sid), of a game speaker (their slot); -1 not known.
static int Speaker_Uid(const vwork_t *w, const qwlv_want_t *c, const vspeaker_t *s)
{
	int i;
	if (s->via == QWLV_VIA_RELAY) {
		for (i = 0; i < w->nroster; i++) if (w->roster[i].sid == s->key) return w->roster[i].uid;
	}
	else {
		for (i = 0; i < c->ngame; i++) if (c->game[i].slot == s->key) return c->game[i].uid;
	}
	return -1;
}

// How loud a speaker plays: everyone's volume, and theirs by user id; nothing while deafened or muted by us.
static float Play_Gain(const vwork_t *w, const qwlv_want_t *c, const vspeaker_t *s)
{
	float volume;
	qbool mute;
	if (c->deafen) return 0;
	Pref_Of(c, Speaker_Uid(w, c, s), &volume, &mute);
	return mute ? 0 : c->volume * volume;
}

// ---- the devices

// The named device ("" the system's); the system's when that one is gone (fallback set).
static SDL_AudioDeviceID Open_Device(const char *name, qbool capture, qbool *fallback)
{
	SDL_AudioSpec want, have;
	SDL_AudioDeviceID id;
	memset(&want, 0, sizeof(want));
	want.freq = QWLV_RATE;
	want.format = AUDIO_S16SYS;
	want.channels = 1;
	want.samples = QWLV_HALF;   // 10 ms either way: RNNoise's frame in, half an Opus frame out
	QWL_Voice_AudioLock();
	id = SDL_OpenAudioDevice(name[0] ? name : NULL, capture, &want, &have, 0);
	*fallback = !id && name[0];
	if (*fallback) id = SDL_OpenAudioDevice(NULL, capture, &want, &have, 0);
	QWL_Voice_AudioUnlock();
	if (id) SDL_PauseAudioDevice(id, 0);
	return id;
}

static void Close_Device(SDL_AudioDeviceID *id)
{
	if (!*id) return;
	QWL_Voice_AudioLock();
	SDL_CloseAudioDevice(*id);
	QWL_Voice_AudioUnlock();
	*id = 0;
}

// Under the audio lock: SDL's names last only till the next listing, and the
// game's sound looks one up to open it on the main thread.
static void List_Devices(vwork_t *w)
{
	int c, i, n;
	QWL_Voice_AudioLock();
	for (c = 0; c < 2; c++) {
		n = SDL_GetNumAudioDevices(c);
		n = QWLV_CLAMP(n, 0, QWL_VOICE_DEVICES);
		for (i = 0; i < n; i++) {
			const char *s = SDL_GetAudioDeviceName(i, c);
			strlcpy(w->devs[c][i], s ? s : "?", sizeof(w->devs[c][i]));
		}
		w->ndevs[c] = n;
	}
	QWL_Voice_AudioUnlock();
	SDL_LockMutex(qwlv_lock);
	memcpy(qwlv_got.ndevs, w->ndevs, sizeof(w->ndevs));
	memcpy(qwlv_got.devs, w->devs, sizeof(w->devs));
	SDL_UnlockMutex(qwlv_lock);
}

static qbool Listed(const vwork_t *w, qbool capture, const char *name)
{
	int i;
	for (i = 0; i < w->ndevs[capture]; i++) {
		if (!strcmp(w->devs[capture][i], name)) return true;
	}
	return false;
}

// Whether an open device has to go: not needed, another picked, unplugged,
// or the system's stood in for one that's back.
static qbool Stale(const vwork_t *w, SDL_AudioDeviceID id, qbool need, const char *open_name, qbool fallback, const char *pick, qbool capture)
{
	return !need || strcmp(open_name, pick) || SDL_GetAudioDeviceStatus(id) == SDL_AUDIO_STOPPED
	    || (fallback && Listed(w, capture, pick));
}

// Open what's needed (the mic while in voice or the lab's meter is up; the
// speakers while in voice or hearing yourself there), close what isn't.
static void Devices(vwork_t *w, const qwlv_want_t *c, double now)
{
	qbool monitor = Monitored(c);
	qbool need_mic = w->mic_ok && (In_Voice(w) || monitor), need_out = In_Voice(w) || (monitor && c->hearself);

	if ((In_Voice(w) || monitor) && now >= w->devs_at) {   // listed only while someone could pick one
		w->devs_at = now + DEVICE_LIST;
		List_Devices(w);
	}
	if (w->cap && Stale(w, w->cap, need_mic, w->cap_name, w->cap_fallback, c->input, true)) {
		Close_Device(&w->cap);
		QWLV_Mic_Drop(&w->mic);   // what it's learnt kept: the same mic may come back
	}
	if (w->out && Stale(w, w->out, need_out, w->out_name, w->out_fallback, c->output, false)) Close_Device(&w->out);
	if (now < w->dev_retry_at) return;
	if (need_mic && !w->cap) {
		qbool fallback;
		if ((w->cap = Open_Device(c->input, true, &fallback)) != 0) {
			if (strcmp(w->cap_name, c->input) || fallback != w->cap_fallback) QWLV_Mic_Reset(&w->mic);   // another mic than the last: learn its level afresh
			strlcpy(w->cap_name, c->input, sizeof(w->cap_name));
			w->cap_fallback = fallback;
		}
	}
	if (need_out && !w->out) {
		w->out = Open_Device(c->output, false, &w->out_fallback);
		strlcpy(w->out_name, c->output, sizeof(w->out_name));
	}
	if ((need_mic && !w->cap) || (need_out && !w->out)) w->dev_retry_at = now + DEVICE_RETRY;
}

// ---- the audio

static void Mic(vwork_t *w, const qwlv_want_t *c, double now)
{
	short pcm[CAP_CHUNK];
	qwlv_frame_t out[QWLV_MIC_OUT(CAP_CHUNK)];
	qwlv_mic_set_t s = c->mic;
	int got, n, i;

	s.blocked = w->state == QWL_VOICE_ON && (w->relay_flags & QWLV_F_SRV_MUTE);
	s.hear = c->hearself && Monitored(c);   // muted, you hear yourself on the page you try it on, not all through a match
	if (SDL_GetQueuedAudioSize(w->cap) / 2 > CAP_BEHIND) {   // we stalled: the newest only
		SDL_ClearQueuedAudio(w->cap);
		QWLV_Mic_Drop(&w->mic);
	}
	while ((got = (int)SDL_DequeueAudio(w->cap, pcm, sizeof(pcm)) / 2) > 0) {
		n = QWLV_Mic_Feed(&w->mic, &s, pcm, got, now, out);
		for (i = 0; i < n; i++) Out_Frame(w, c, &out[i], now);
	}
}

static void Play(vwork_t *w, const qwlv_want_t *c, double now)
{
	float mix[QWLV_FRAME];
	short pcm[QWLV_FRAME];
	int i;
	Uint32 queued = SDL_GetQueuedAudioSize(w->out) / 2;
	if (queued > OUT_BEHIND) {
		SDL_ClearQueuedAudio(w->out);
		queued = 0;
	}
	for (; queued < OUT_AHEAD; queued += QWLV_FRAME) {
		memset(mix, 0, sizeof(mix));
		for (i = 0; i < QWL_VOICE_PEERS; i++) {
			vspeaker_t *s = &w->speakers[i];
			if (s->used) QWLV_Jitter_Pull(&s->jb, mix, Play_Gain(w, c, s), now);
		}
		if (w->self_ok) QWLV_Jitter_Pull(&w->self, mix, c->hearself ? c->volume : 0, now);
		for (i = 0; i < QWLV_FRAME; i++) pcm[i] = (short)bound(-32767, mix[i], 32767);
		SDL_QueueAudio(w->out, pcm, sizeof(pcm));
	}
}

// ---- the connection

static void Fail(vwork_t *w, const char *why)
{
	QWLV_Close(w->net);
	w->net = NULL;
	w->state = QWL_VOICE_FAILED;
	w->nroster = 0;
	strlcpy(w->error, why, sizeof(w->error));
}

// Set something for the main thread to act on (qwlv_got's flags).
static void Report(qbool *flag)
{
	SDL_LockMutex(qwlv_lock);
	*flag = true;
	SDL_UnlockMutex(qwlv_lock);
}

static void Ask_Again(vwork_t *w, qwl_voice_state_t state)
{
	w->state = state;
	w->hello_at = 0;
	w->hellos = 0;
	w->refusals = 0;
	w->refused_hello = -1;
}

static void Roster(vwork_t *w, qwlv_r_t *r)
{
	int n = QWLV_R8(r), i, j;
	w->nroster = 0;
	for (i = 0; i < n && !r->bad; i++) {
		qwl_voice_peer_t p;
		int f;
		memset(&p, 0, sizeof(p));
		p.sid = QWLV_R16(r);
		p.uid = (int)QWLV_R32(r);
		f = QWLV_R8(r);
		QWLV_RStr(r, p.channel, sizeof(p.channel));
		QWLV_RStr(r, p.name, sizeof(p.name));
		if (r->bad) break;
		p.self_mute = (f & QWLV_F_SELF_MUTE) != 0;
		p.self_deaf = (f & QWLV_F_SELF_DEAF) != 0;
		p.srv_mute = (f & QWLV_F_SRV_MUTE) != 0;
		p.admin = (f & QWLV_F_ADMIN) != 0;
		p.me = p.sid == w->sid;
		if (p.me) {
			strlcpy(w->channel, p.channel, sizeof(w->channel));
			w->relay_flags = f;
		}
		if (w->nroster < QWL_VOICE_PEERS) w->roster[w->nroster++] = p;
		else Report(&qwlv_got.room_full);
	}
	for (i = 0; i < QWL_VOICE_PEERS; i++) {   // speakers who left: their buffers go
		vspeaker_t *s = &w->speakers[i];
		if (!s->used || s->via != QWLV_VIA_RELAY) continue;
		for (j = 0; j < w->nroster && w->roster[j].sid != s->key; j++) ;
		if (j == w->nroster) s->used = false;
	}
}

static void Packet(vwork_t *w, const qwlv_want_t *c, int type, const unsigned char *body, int len, double now)
{
	qwlv_r_t r = { body, len, 0, 0 };
	switch (type) {
	case QWLV_WELCOME: {
		char room[64];
		int caps;
		int sid = QWLV_R16(&r);
		char channel[16];
		QWLV_RStr(&r, room, sizeof(room));
		QWLV_RStr(&r, channel, sizeof(channel));
		caps = QWLV_R8(&r);
		if (r.bad) break;
		w->sid = sid;
		strlcpy(w->channel, channel, sizeof(w->channel));
		w->admin = (caps & QWLV_CAP_ADMIN) != 0;
		w->any_channel = (caps & QWLV_CAP_ANYCHAN) != 0;
		QWLV_SetSid(w->net, w->sid);
		w->state = QWL_VOICE_ON;
		w->ping_at = 0;
		w->relay_flags = Self_Flags(c);
		if (w->any_channel && c->channel[0] && strcmp(c->channel, w->channel)) Send_Str(w, QWLV_CHANNEL, c->channel);   // back to the one picked before a rejoin
		break;
	}
	case QWLV_ROSTER:
		Roster(w, &r);
		break;
	case QWLV_VOICE: {
		vframe_in_t in;
		memset(&in, 0, sizeof(in));
		in.via = QWLV_VIA_RELAY;
		in.key = QWLV_R16(&r);
		in.seq = (unsigned short)QWLV_R16(&r);
		in.flags = QWLV_R8(&r) & QWLV_V_END;   // the relay's only mark; the others are ours to set
		if (r.bad) break;
		in.opus = body + r.pos;
		in.len = len - r.pos;
		Speaker_Frame(w, c, &in, now);
		break;
	}
	case QWLV_PONG: {
		unsigned long long t = QWLV_R64(&r);
		unsigned rx = QWLV_R32(&r);
		double rtt;
		if (r.bad) break;
		rtt = now * 1000.0 - (double)t / 1000.0;   // our own clock, echoed
		w->rtt_ms = (int)QWLV_CLAMP(rtt, 0.0, 60000.0);
		if (w->sent_at_ping > w->sent_at_pong) {   // our voice the relay got, of what we sent since the last pong
			unsigned sent = w->sent_at_ping - w->sent_at_pong, got = rx - w->rx_at_pong;
			w->up_loss = got >= sent ? 0 : (int)(100 * (sent - got) / sent);
		}
		w->rx_at_pong = rx;
		w->sent_at_pong = w->sent_at_ping;
		break;
	}
	case QWLV_BYE: {
		int reason = QWLV_R8(&r);
		char msg[128];
		QWLV_RStr(&r, msg, sizeof(msg));
		if (reason == QWLV_BYE_SHUTDOWN) {
			Ask_Again(w, QWL_VOICE_LOST);   // it's coming back: keep asking
			break;
		}
		if (reason == QWLV_BYE_KICKED || reason == QWLV_BYE_REPLACED || reason == QWLV_BYE_ENDED) Report(&qwlv_got.final);   // not by ourselves again
		Fail(w, msg[0] ? msg : "You were taken out of voice.");
		break;
	}
	}
}

// A new join (or none): out of the old one, into the new.
static void Rejoin(vwork_t *w, const qwlv_join_t *j, const qwlv_want_t *c, double now)
{
	int i;
	if (w->net) {
		if (w->state == QWL_VOICE_ON) Send_Bye(w);
		QWLV_Close(w->net);
		w->net = NULL;
	}
	w->gen = j->gen;
	w->state = QWL_VOICE_OFF;
	w->error[0] = w->channel[0] = 0;
	w->sid = 0;
	w->admin = w->any_channel = false;
	w->relay_flags = 0;
	w->nroster = 0;
	w->rtt_ms = w->up_loss = 0;
	w->voice_sent = w->sent_at_ping = w->sent_at_pong = w->rx_at_pong = 0;
	w->channel_gen = c->channel_gen;
	w->admin_gen = c->admin_gen;
	for (i = 0; i < QWL_VOICE_PEERS; i++) {
		if (w->speakers[i].via == QWLV_VIA_RELAY) w->speakers[i].used = false;
	}
	if (!j->host[0]) return;   // out
	if (!(w->net = QWLV_Open(j->host, j->port, j->key, w->error, sizeof(w->error)))) {
		w->state = QWL_VOICE_FAILED;
		return;
	}
	Ask_Again(w, QWL_VOICE_CONNECTING);
	w->rx_at = now;
}

static void Net(vwork_t *w, const qwlv_join_t *j, const qwlv_want_t *c, double now)
{
	unsigned char body[QWLV_MAXPKT + 1];
	int type, len;

	if (j->gen != w->gen) Rejoin(w, j, c, now);
	if (!w->net) return;

	while ((type = QWLV_Recv(w->net, body, &len)) != 0) {
		if (type < 0) {   // refused, in the clear: only heard while asking (once in, anyone could forge one)...
			if (w->state == QWL_VOICE_ON) continue;
			// ...and as anyone could forge one in the way of a join, believed once
			// it's said again: counted once a HELLO, asked again till then
			if (w->refused_hello == w->hellos) continue;
			w->refused_hello = w->hellos;
			if (++w->refusals < REFUSALS) continue;
			// keyed off the relay's own words (backend/voice-go ticket.go: "ticket
			// expired"): its refusal carries no code, so that text is the protocol
			if (strstr((char *)body, "expired")) {
				SDL_LockMutex(qwlv_lock);
				qwlv_got.need_ticket = w->gen;   // a new one comes (qwl_voice.c)
				SDL_UnlockMutex(qwlv_lock);
			}
			Fail(w, (char *)body);
			return;
		}
		w->rx_at = now;
		w->refusals = 0;   // a sealed answer: a refusal before it wasn't the relay's
		w->bytes_down += len + QWLV_HDR + QWLV_TAG + QWLV_IPUDP;
		Packet(w, c, type, body, len, now);
		if (!w->net) return;
	}

	if (w->state == QWL_VOICE_ON && now - w->rx_at > QUIET_LOST) Ask_Again(w, QWL_VOICE_LOST);
	if (w->state != QWL_VOICE_ON) {
		if (now - w->hello_at < HELLO_EVERY) return;
		if (w->state == QWL_VOICE_CONNECTING && w->hellos >= HELLO_TRIES) {
			Fail(w, "The voice server didn't answer.");
			return;
		}
		QWLV_SendHello(w->net, j->ticket, Self_Flags(c));
		w->hello_at = now;
		w->hellos++;
		return;
	}

	if (now - w->ping_at >= PING_EVERY) {
		unsigned char b[8];
		qwlv_w_t wr = { b, 0, sizeof(b), 0 };
		QWLV_W64(&wr, (unsigned long long)(now * 1000000.0));
		Send(w, QWLV_PING, &wr);
		w->ping_at = now;
		w->sent_at_ping = w->voice_sent;
	}
	if (Self_Flags(c) != (w->relay_flags & (QWLV_F_SELF_MUTE | QWLV_F_SELF_DEAF)) && now - w->state_at >= STATE_EVERY) {
		// till our roster entry says the relay has it (a lost STATE goes again)
		unsigned char b[1];
		qwlv_w_t wr = { b, 0, sizeof(b), 0 };
		QWLV_W8(&wr, Self_Flags(c));
		Send(w, QWLV_STATE, &wr);
		w->state_at = now;
	}
	if (c->channel_gen != w->channel_gen) {
		w->channel_gen = c->channel_gen;
		Send_Str(w, QWLV_CHANNEL, c->channel);
	}
	if (c->admin_gen != w->admin_gen) {
		unsigned char b[3];
		qwlv_w_t wr = { b, 0, sizeof(b), 0 };
		w->admin_gen = c->admin_gen;
		QWLV_W8(&wr, c->admin_op);
		QWLV_W16(&wr, c->admin_sid);
		Send(w, QWLV_ADMIN, &wr);
	}
}

// ---- the game server

#define GAME_SPEAKER_IDLE 10.0   // seconds a game speaker's buffer is kept after they last came and went quiet

// A speaker's buffer with nothing playing, nothing waiting, and nothing come for a good while.
static qbool Gone_Quiet(const qwlv_jitter_t *j, double now)
{
	return !j->playing && !QWLV_Jitter_Buffered(j) && now - j->last_arrival > GAME_SPEAKER_IDLE;
}

// The game's frames in; and when it's no longer carrying our voice, its speakers go.
static void Game_Frames(vwork_t *w, const qwlv_want_t *c, double now)
{
	qwlv_game_in_t *e = &w->game_in;
	vframe_in_t in;
	int i;

	for (i = 0; i < QWL_VOICE_PEERS; i++) {
		vspeaker_t *s = &w->speakers[i];
		if (!s->used || s->via != QWLV_VIA_GAME) continue;
		if (!w->game || Gone_Quiet(&s->jb, now)) s->used = false;
	}
	if (!w->game) return;
	while (QWLV_Game_Pop(e)) {
		memset(&in, 0, sizeof(in));
		in.via = QWLV_VIA_GAME;
		in.key = e->slot;
		in.gen_byte = e->gen_byte;
		in.seq_byte = e->seq_byte;
		in.opus = e->opus;
		in.len = e->len;
		Speaker_Frame(w, c, &in, e->at);
	}
}

// ---- the status

// The talk state of a speaker, into the peer o.
static void Peer_Talk(qwl_voice_peer_t *o, const vspeaker_t *s, double now)
{
	o->talking = now < s->jb.talk_until;
	o->level = o->talking ? s->jb.level : 0;
	o->buffer_ms = QWLV_Jitter_Buffered(&s->jb) * 20;
	o->lost_pct = (int)(s->jb.concealed * 100);
	o->catchups = (int)s->jb.merges;
}

// On the game server the roster is the main thread's (who's who by slot), the
// room is the team, and there is nothing else to tell: not muted, not deaf.
static void Publish_Game(vwork_t *w, const qwlv_want_t *c, qwl_voice_status_t *st, double now)
{
	int i;
	st->state = QWL_VOICE_ON;
	st->error[0] = 0;
	st->admin = false;         // no server mute or kick, no channel to pick: the buttons for them stay away
	st->any_channel = false;
	strlcpy(st->channel, QWLV_GAME_CHANNEL, sizeof(st->channel));
	st->npeers = 0;
	for (i = 0; i < c->ngame && st->npeers < QWL_VOICE_PEERS; i++) {
		const qwl_voice_gpeer_t *g = &c->game[i];
		qwl_voice_peer_t *o = &st->peers[st->npeers++];
		const vspeaker_t *s;
		memset(o, 0, sizeof(*o));
		o->sid = g->slot + 1;
		o->uid = g->uid;
		o->me = g->me;
		strlcpy(o->name, g->name, sizeof(o->name));
		strlcpy(o->channel, st->channel, sizeof(o->channel));
		Pref_Of(c, o->uid, &o->volume, &o->local_mute);
		if (o->me) {
			o->talking = st->transmitting;
			o->level = o->talking ? w->mic.level : 0;
		}
		else if ((s = Speaker(w, QWLV_VIA_GAME, g->slot, false)) != NULL) {
			Peer_Talk(o, s, now);
		}
	}
}

static void Publish(vwork_t *w, const qwlv_want_t *c, double now)
{
	qwl_voice_status_t *st = &qwlv_got.st;
	int i;
	SDL_LockMutex(qwlv_lock);
	qwlv_got.gen = w->gen;
	st->state = w->state;
	strlcpy(st->error, w->error, sizeof(st->error));
	strlcpy(st->channel, w->channel, sizeof(st->channel));
	st->admin = w->admin;
	st->any_channel = w->any_channel;
	st->transmitting = w->mic.sending && w->mic.to == QWLV_TO_ALL && w->cap;
	st->mic_open = w->cap != 0;
	st->mic_level = w->cap ? w->mic.level : 0;
	st->speech = w->cap ? w->mic.speech : 0;
	st->agc_db = w->mic.agc_db;
	st->rtt_ms = w->rtt_ms;
	st->up_loss_pct = w->up_loss;
	st->kbps_up = w->kbps_up;
	st->kbps_down = w->kbps_down;
	st->npeers = w->nroster;
	for (i = 0; i < w->nroster; i++) {
		qwl_voice_peer_t *o = &st->peers[i];
		vspeaker_t *s;
		*o = w->roster[i];
		Pref_Of(c, o->uid, &o->volume, &o->local_mute);
		if (o->me) {
			o->talking = st->transmitting;
			o->level = o->talking ? w->mic.level : 0;
		}
		else if ((s = Speaker(w, QWLV_VIA_RELAY, o->sid, false)) != NULL) {
			Peer_Talk(o, s, now);
		}
	}
	if (w->game) Publish_Game(w, c, st, now);
	SDL_UnlockMutex(qwlv_lock);
}

static void Rates(vwork_t *w, double now)
{
	double dt = now - w->rate_at;
	if (dt < 1) return;
	w->kbps_up = (int)(w->bytes_up * 8 / 1000 / dt);
	w->kbps_down = (int)(w->bytes_down * 8 / 1000 / dt);
	w->bytes_up = w->bytes_down = 0;
	w->rate_at = now;
}

// ---- the loop

static vwork_t vw;   // large (the speakers' buffers): not on the worker's stack

int QWLV_Worker(void *unused)
{
	static qwlv_join_t j;
	static qwlv_want_t c;
	vwork_t *w = &vw;
	double now;
	int i;

	w->mic_ok = QWLV_Mic_Init(&w->mic);
	w->self_ok = QWLV_Jitter_Init(&w->self);
	for (i = 0; i < QWL_VOICE_PEERS; i++) QWLV_Jitter_Init(&w->speakers[i].jb);   // a slot whose decoder failed is never used
	if (!w->mic_ok) Report(&qwlv_got.mic_broken);

	for (;;) {
		now = QWLV_Now();
		SDL_LockMutex(qwlv_lock);
		if (qwlv_join.gen != j.gen) j = qwlv_join;   // the ticket only when it's a new one
		c = qwlv_want;
		SDL_UnlockMutex(qwlv_lock);
		if (c.quit) break;
		w->game = QWLV_Game_On();

		Net(w, &j, &c, now);
		Game_Frames(w, &c, now);
		Devices(w, &c, now);
		if (w->cap) Mic(w, &c, now);
		if (w->out) Play(w, &c, now);
		Rates(w, now);
		Publish(w, &c, now);
		SDL_Delay(In_Voice(w) || w->cap ? TICK_BUSY : TICK_IDLE);
	}

	if (w->net) {
		if (w->state == QWL_VOICE_ON) Send_Bye(w);
		QWLV_Close(w->net);
		w->net = NULL;
	}
	Close_Device(&w->cap);
	Close_Device(&w->out);
	QWLV_Mic_Free(&w->mic);
	QWLV_Jitter_Free(&w->self);
	for (i = 0; i < QWL_VOICE_PEERS; i++) QWLV_Jitter_Free(&w->speakers[i].jb);
	return 0;
}

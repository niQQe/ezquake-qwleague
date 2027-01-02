/*
In-client voice chat: a team's own voice, in the game, with no Discord.

The API hands out a ticket for a room (POST /api/voice/join): the Voice Lab
sandbox, or your match, your team's channel only. A worker captures the mic,
cleans it (RNNoise), encodes it (Opus) and talks to the relay that runs
beside the API (the qwleague repo's backend/voice-go); what comes back goes
through a jitter buffer per speaker, is decoded, mixed and played on a device
of its own. How it's built: qwl_voice_internal.h.

Settings are cvars (saved with the config); the UI reads them directly and
sets them with Cvar_SetValue / Cvar_Set. Push-to-talk is +qwl_voice.
*/
#ifndef QWL_VOICE_H
#define QWL_VOICE_H

#define QWL_VOICE_PEERS 16
#define QWL_VOICE_DEVICES 16

typedef enum {
	QWL_VOICE_OFF,          // not in voice
	QWL_VOICE_TICKET,       // asking the API for a ticket
	QWL_VOICE_CONNECTING,   // HELLO sent, waiting for the relay
	QWL_VOICE_ON,
	QWL_VOICE_LOST,         // was on; the relay went quiet, rejoining
	QWL_VOICE_FAILED        // error says why
} qwl_voice_state_t;

typedef enum { QWL_VOICE_PTT, QWL_VOICE_VAD, QWL_VOICE_OPEN } qwl_voice_mode_t;   // qwl_voice_mode

typedef enum { QWL_VOICE_ADMIN_MUTE = 1, QWL_VOICE_ADMIN_KICK = 2 } qwl_voice_admin_t;   // the relay's ADMIN ops

typedef struct {
	int sid, uid;
	char name[33];
	char channel[16];
	qbool me, admin, self_mute, self_deaf, srv_mute;
	qbool talking;       // heard in the last quarter second
	float level;         // 0..1, how loud right now
	float volume;        // ours, 0..2 (by uid, kept across rejoins)
	qbool local_mute;    // ours
	int buffer_ms;       // the jitter buffer's depth for them
	int lost_pct;        // frames concealed, recent
	int catchups;        // times their buffer caught up (two frames crossfaded into one)
} qwl_voice_peer_t;

typedef struct {
	qwl_voice_state_t state;
	char error[128];
	char channel[16];        // the one you're in
	int session_id;          // the match whose voice this is; 0 = the lab
	qbool admin;             // may server-mute and kick
	qbool any_channel;       // may pick the channel (the lab)
	qbool transmitting;      // your mic is going out right now
	qbool mic_open;          // the capture device is running
	float mic_level;         // 0..1 (-60..0 dBFS), after the gains
	float speech;            // 0..1, RNNoise's speech probability
	float agc_db;            // the automatic level's gain now, dB
	int rtt_ms;
	int up_loss_pct;         // of your voice, what didn't reach the relay
	int kbps_up, kbps_down;  // on the wire, headers and all
	int npeers;
	qwl_voice_peer_t peers[QWL_VOICE_PEERS];
} qwl_voice_status_t;

// One of your team on the game server: their slot, their user id (negative: not known,
// one of its own for each slot),
// their name as the status shows it (UTF-8), whether it's you.
typedef struct {
	int slot, uid;
	qbool me;
	char name[33];
} qwl_voice_gpeer_t;

extern cvar_t qwl_voice_mode;       // qwl_voice_mode_t
extern cvar_t qwl_voice_vad;        // voice activity threshold, 0..1 of the meter
extern cvar_t qwl_voice_gain;       // mic gain, dB
extern cvar_t qwl_voice_volume;     // everyone's volume, 0..2
extern cvar_t qwl_voice_denoise;    // RNNoise on the mic
extern cvar_t qwl_voice_agc;        // automatic mic level
extern cvar_t qwl_voice_bitrate;    // kbit/s, 16..96
extern cvar_t qwl_voice_input;      // capture device name; "" = the system's
extern cvar_t qwl_voice_output;     // playback device name; "" = the system's
extern cvar_t qwl_voice_mute;
extern cvar_t qwl_voice_deafen;
extern cvar_t qwl_voice_hearself;   // your own voice back through the codec, locally (muted too, while a page with the meter is up)
extern cvar_t qwl_voice_auto;       // join your match's voice by itself: 0 never, 1 a team mode's, 2 any match's
extern cvar_t qwl_voice_hud;        // who's talking, over the game

void QWL_Voice_Init(void);      // QWL_Host_Init: cvars, commands, the worker
void QWL_Voice_Frame(void);     // every frame: settings to the worker, the API, auto-join
void QWL_Voice_Shutdown(void);

void QWL_Voice_JoinLab(void);
void QWL_Voice_JoinSession(int session_id);
// The match you're in whose voice is open (the map vote on, and the minute
// after its series), 0 none; team: a team mode...
int  QWL_Voice_Match(qbool *team);
float QWL_Voice_GraceLeft(void);   // ...its series over: seconds left of that minute (-1: still on, or none)
// Out of the voice you're in. Your match's (in it, or not in any yet): left for
// the whole match, on the game server too (ezQuake's own voice with it), till
// QWL_Voice_JoinSession asks for it again. Main thread.
void QWL_Voice_Leave(void);
void QWL_Voice_SetChannel(const char *channel);   // lab only
// Who your team is on the game server, whose voice it carries (QWL_Voice_Status
// lists them as its peers, in one channel: the team): n of p, at most
// QWL_VOICE_PEERS (more are dropped), a copy. Main thread, every so often; the
// layers above know who's who (the engine can't say a slot's user id).
void QWL_Voice_SetGameRoster(const qwl_voice_gpeer_t *p, int n);
void QWL_Voice_Admin(int sid, qwl_voice_admin_t op);
// A speaker's volume (0..2) and mute, yours to set, by user id: kept across runs.
void QWL_Voice_PeerVolume(int uid, float volume);
void QWL_Voice_PeerMute(int uid, qbool mute);
// The lab's hold-to-talk button, each frame it's held (the key is +qwl_voice);
// it lets go by itself a moment after the last call.
void QWL_Voice_Talk(qbool down);
// Keeps the mic open for the meter while not in voice (the lab calls it each
// frame it's up; it lapses half a second after the last call).
void QWL_Voice_Monitor(void);

void QWL_Voice_Status(qwl_voice_status_t *out);
qbool QWL_Voice_Active(void);   // in a room, or trying to be: the HUD's cue

// Who's talking, over the game (screen/qwl_voice_hud.c draws it): where it
// goes is the HUD's "voice" element, placed as any other is (hud_voice_*, the
// HUD editor), its show qwl_voice_hud itself. Main thread.
typedef struct {
	float x, y, w, h;   // of the screen, 0..1 each way from its top left
	float alpha;        // hud_voice_item_opacity, 0..1
} qwl_voice_spot_t;

void QWL_Voice_HudInit(void);   // registers the element; once, from HUD_Init
// Its spot now, at w x h (of the screen, 0..1; kept, the element's size from
// here on); false (*out untouched): not to be drawn. In any state, off a server too.
qbool QWL_Voice_HudSpot(float w, float h, qwl_voice_spot_t *out);
// Its top left moved to (x, y), kept on the screen; at the size QWL_Voice_HudSpot was last given.
void QWL_Voice_HudMove(float x, float y);
qbool QWL_Voice_HudPlacing(void);   // the HUD editor's up: drawn made up, nobody in voice

// Around opening or closing an SDL audio device, anywhere in the client: SDL2
// isn't safe opening two at once, and the game's sound (snd_main.c) opens its
// device on the main thread while voice opens its own on its worker. Does
// nothing before QWL_Voice_Init.
void QWL_Voice_AudioLock(void);
void QWL_Voice_AudioUnlock(void);
// The devices SDL sees (listed every couple of seconds); their names into names, how many.
int QWL_Voice_Devices(qbool capture, char names[QWL_VOICE_DEVICES][64]);

#endif

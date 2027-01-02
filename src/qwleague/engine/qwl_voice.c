/*
In-client voice: the main thread's side — the cvars and commands, what the
UI asks for, the ticket from the API handed to the worker, following the
match (auto-join), the speakers' volumes kept across runs, the join / leave
cues, the status the UI reads.

Following the match: from the matchmaking snapshot (the match the client is
in, QWL_API_Matchmaking). Once the ready check has passed (the map vote) your
team's voice is joined by itself — a team mode's (qwl_voice_auto 1), or any
match's (2) — and kept through the series; when it's over (finished), a
minute more for the GGs, then out; called off (aborted), or signed out, out
at once. Leave by hand, or be put out (kicked, replaced), and it leaves that
match be. The mic starts muted (qwl_voice_mute 1): heard only once you
unmute it (the match's mic button, its key, SETTINGS' VOICE), an opt-in.

At the end, the HUD's "voice" element: where who's talking goes over the game.
Siblings and the unit's shape: qwl_voice_internal.h; the public
calls: qwl_voice.h.

The main thread never touches the devices, the codec or the socket: it writes
what it wants under qwlv_lock (QWL_Voice_Frame copies the cvars once a frame)
and reads back the worker's status. vmain below is the main thread's own.
*/

#include "quakedef.h"
#include "qwl_voice.h"
#include "hud.h"
#include "keys.h"
#include "hud_editor.h"   // (after keys.h: its mouse_state_t)
#include "qsound.h"
#include "qwl_api.h"
#include "qwl_host.h"
#include "qwl_pool.h"
#include "qwl_voice_internal.h"

#include <SDL.h>

extern qbool ActiveApp;   // (vid_sdl2.c: the window has the focus)

#define MATCH_GRACE        60.0   // seconds in voice after the series is over
#define PREFS_SAVE_AFTER   1.0    // speakers' volumes saved this long after the last change (a slider dragged: once)
#define PREFS_KEY          "voice_speakers"   // qwleague_prefs.json: "uid:volume:mute;..."
#define RETRY_TICKET       5.0    // a new ticket for an expired one, not more often
#define RETRY_MATCH        10.0   // your match's voice, after it failed: tried again this long after, doubling each time...
#define RETRY_MATCH_TRIES  5      // ...this many times, then left be (joined by hand, it's tried again)
#define MONITOR_MS         500    // the mic kept open after the lab's last call
#define TALK_BUTTON_MS     250    // the lab's talk button held after its last call
#define SHUTDOWN_MS        2000   // the worker's time to say goodbye and close its devices (a slow USB headset)

// the mic's modes are the cvar's values
typedef char qwlv_modes_match[((int)QWLV_MODE_PTT == (int)QWL_VOICE_PTT && (int)QWLV_MODE_VAD == (int)QWL_VOICE_VAD && (int)QWLV_MODE_OPEN == (int)QWL_VOICE_OPEN) ? 1 : -1];
// the API's ticket is handed to the worker whole (Hand_Over_Ticket)
typedef char qwlv_ticket_match[(sizeof(((qwl_voice_ticket_t *)0)->ticket) == sizeof(((qwlv_join_t *)0)->ticket)
                               && sizeof(((qwl_voice_ticket_t *)0)->host) == sizeof(((qwlv_join_t *)0)->host)
                               && sizeof(((qwl_voice_ticket_t *)0)->key) == sizeof(((qwlv_join_t *)0)->key)) ? 1 : -1];

cvar_t qwl_voice_mode     = { "qwl_voice_mode", "1" };
cvar_t qwl_voice_vad      = { "qwl_voice_vad", "0.45" };
cvar_t qwl_voice_gain     = { "qwl_voice_gain", "0" };
cvar_t qwl_voice_volume   = { "qwl_voice_volume", "1" };
cvar_t qwl_voice_denoise  = { "qwl_voice_denoise", "1" };
cvar_t qwl_voice_agc      = { "qwl_voice_agc", "1" };
cvar_t qwl_voice_bitrate  = { "qwl_voice_bitrate", "96" };
cvar_t qwl_voice_input    = { "qwl_voice_input", "" };
cvar_t qwl_voice_output   = { "qwl_voice_output", "" };
cvar_t qwl_voice_mute     = { "qwl_voice_mute", "1" };   // (you hear your team from the first match; you're heard once you unmute)
cvar_t qwl_voice_deafen   = { "qwl_voice_deafen", "0" };
cvar_t qwl_voice_hearself = { "qwl_voice_hearself", "0" };
cvar_t qwl_voice_auto     = { "qwl_voice_auto", "1" };
cvar_t qwl_voice_hud      = { "qwl_voice_hud", "1" };
static cvar_t qwl_voice_anyserver = { "qwl_voice_anyserver", "0" };   // game-server voice in any team game, not a league match's only

SDL_mutex *qwlv_lock;
qwlv_join_t qwlv_join;
qwlv_want_t qwlv_want;
qwlv_got_t qwlv_got;

static qwl_pool_t vpool;
static SDL_mutex *audio_lock;          // QWL_Voice_AudioLock's...
static SDL_atomic_t audio_abandoned;   // ...given up at quit: a worker wedged in a driver may hold it for good

static hud_t *voice_hud;               // the HUD's "voice" element (NULL: not registered yet, or shut down)...
static float voice_hud_w, voice_hud_h; // ...its size, of the screen (QWL_Voice_HudSpot's last)

static struct {
	qbool started;                  // the worker runs (QWL_Voice_Init): a ticket has somewhere to go
	qbool audio_ref;                // our reference on SDL's audio subsystem taken
	int session_id;                 // what we're in (or trying for): 0 the lab, -1 nothing
	qbool ticketing;                // a ticket asked for, not yet handed on
	int ticket_gen;                 // QWL_API_VoiceTicketResult's gen when we asked
	qbool auto_joined;              // auto-join put us here (and may take us out)
	int declined;                   // a match's voice you left, or were put out of: auto-join leaves it be
	char error[128];
	int match;                      // the match the client is in, voice open for it (0 none)...
	qbool match_team;               // ...a team mode
	double match_over_at;           // ...over since (curtime; 0: on)
	qbool prefs_dirty;
	double prefs_at;                // changed at (curtime)
	double retry_at;
	int auto_tries;                 // auto-join's tries since it last got in (RETRY_MATCH_TRIES: left be)
	qbool talk_key;                 // +qwl_voice
	Uint32 talk_button_until;       // the lab's button (SDL ticks)
	int heard[QWL_VOICE_PEERS], nheard;   // last frame's channel, for the join / leave cues
	qbool cues_primed;
	int last_mute, last_deaf;
} vmain;

static void Request(int session_id, qbool automatic)
{
	if (!automatic && session_id == vmain.declined) vmain.declined = 0;   // asked for by hand: welcome again
	if (!automatic || session_id != vmain.session_id) vmain.auto_tries = 0;   // (by hand, or another voice: its tries from none)
	vmain.session_id = session_id;
	vmain.auto_joined = automatic;
	vmain.cues_primed = false;
	if (!vmain.started) {
		vmain.ticketing = false;
		strlcpy(vmain.error, "Voice chat couldn't start.", sizeof(vmain.error));
		return;
	}
	if (!QWL_API_HasSession()) {   // signed out: no ticket to be had (and nothing to stay in: Follow_Match leaves)
		vmain.ticketing = false;
		vmain.session_id = -1;
		strlcpy(vmain.error, "Sign in to use voice chat.", sizeof(vmain.error));
		return;
	}
	vmain.ticketing = true;
	vmain.error[0] = 0;
	vmain.ticket_gen = QWL_API_VoiceTicketResult().gen;
	SDL_LockMutex(qwlv_lock);
	qwlv_got.need_ticket = 0;   // asked for: answered
	SDL_UnlockMutex(qwlv_lock);
	QWL_API_VoiceTicket(session_id);
}

void QWL_Voice_JoinLab(void)
{
	Request(0, false);
}

void QWL_Voice_JoinSession(int session_id)
{
	Request(session_id, false);
}

static void Leave(void)
{
	vmain.session_id = -1;
	vmain.ticketing = false;
	vmain.auto_joined = false;
	vmain.error[0] = 0;
	SDL_LockMutex(qwlv_lock);
	qwlv_join.gen++;
	qwlv_join.host[0] = 0;   // out
	SDL_UnlockMutex(qwlv_lock);
}

void QWL_Voice_Leave(void)
{
	if (vmain.session_id > 0) vmain.declined = vmain.session_id;   // by hand: auto-join leaves this match be
	else if (vmain.match && vmain.session_id < 0) vmain.declined = vmain.match;   // (on the game server, or not in yet: it stays off)
	Leave();
}

void QWL_Voice_SetChannel(const char *channel)
{
	SDL_LockMutex(qwlv_lock);
	strlcpy(qwlv_want.channel, channel, sizeof(qwlv_want.channel));
	qwlv_want.channel_gen++;
	SDL_UnlockMutex(qwlv_lock);
}

void QWL_Voice_Admin(int sid, qwl_voice_admin_t op)
{
	SDL_LockMutex(qwlv_lock);
	qwlv_want.admin_sid = sid;
	qwlv_want.admin_op = op;
	qwlv_want.admin_gen++;
	SDL_UnlockMutex(qwlv_lock);
}

// Their remembered volume / mute, made on first use; under qwlv_lock.
static qwlv_pref_t *Pref(int uid)
{
	qwlv_pref_t *p;
	int i;
	for (i = 0; i < qwlv_want.nprefs; i++) {
		if (qwlv_want.prefs[i].uid == uid) return &qwlv_want.prefs[i];
	}
	if (qwlv_want.nprefs == QWLV_PREFS) {
		QWL_TableFull("voice speaker settings (QWLV_PREFS)", QWLV_PREFS);
		return NULL;
	}
	p = &qwlv_want.prefs[qwlv_want.nprefs++];
	p->uid = uid;
	p->volume = 1;
	p->mute = false;
	return p;
}

void QWL_Voice_PeerVolume(int uid, float volume)
{
	qwlv_pref_t *p;
	SDL_LockMutex(qwlv_lock);
	if ((p = Pref(uid)) != NULL) p->volume = bound(0, volume, 2);
	SDL_UnlockMutex(qwlv_lock);
	vmain.prefs_dirty = true;
	vmain.prefs_at = curtime;
}

void QWL_Voice_PeerMute(int uid, qbool mute)
{
	qwlv_pref_t *p;
	SDL_LockMutex(qwlv_lock);
	if ((p = Pref(uid)) != NULL) p->mute = mute;
	SDL_UnlockMutex(qwlv_lock);
	vmain.prefs_dirty = true;
	vmain.prefs_at = curtime;
}

// The speakers' volumes and mutes, kept across runs (qwleague_prefs.json):
// only those set off the default, the most recently made first to go when full.
static void Prefs_Save(void)
{
	char buf[QWLV_PREFS * 24] = "";
	int i;
	vmain.prefs_dirty = false;
	SDL_LockMutex(qwlv_lock);
	for (i = 0; i < qwlv_want.nprefs; i++) {
		const qwlv_pref_t *p = &qwlv_want.prefs[i];
		if (p->volume != 1 || p->mute) strlcat(buf, va("%d:%.2f:%d;", p->uid, p->volume, p->mute ? 1 : 0), sizeof(buf));
	}
	SDL_UnlockMutex(qwlv_lock);
	QWL_API_PrefSet(PREFS_KEY, buf);
}

static void Prefs_Load(void)
{
	const char *s = QWL_API_PrefGet(PREFS_KEY);
	while (*s && qwlv_want.nprefs < QWLV_PREFS) {   // "uid:volume:mute;" each
		char *end;
		long uid, mute;
		double vol;
		qwlv_pref_t *p;
		errno = 0;
		uid = strtol(s, &end, 10);
		if (end == s || *end != ':' || errno == ERANGE || uid <= 0 || uid > INT_MAX) break;
		vol = strtod(s = end + 1, &end);
		if (end == s || *end != ':' || !isfinite(vol)) break;
		mute = strtol(s = end + 1, &end, 10);
		if (end == s || *end != ';') break;
		s = end + 1;
		p = &qwlv_want.prefs[qwlv_want.nprefs++];
		p->uid = (int)uid;
		p->volume = (float)bound(0, vol, 2);
		p->mute = mute != 0;
	}
}

void QWL_Voice_Talk(qbool down)
{
	vmain.talk_button_until = down ? SDL_GetTicks() + TALK_BUTTON_MS : 0;
}

void QWL_Voice_Monitor(void)
{
	SDL_LockMutex(qwlv_lock);
	qwlv_want.monitor_until = SDL_GetTicks() + MONITOR_MS;
	SDL_UnlockMutex(qwlv_lock);
}

void QWL_Voice_SetGameRoster(const qwl_voice_gpeer_t *p, int n)
{
	if (!qwlv_lock) return;
	n = n < 0 ? 0 : n > QWL_VOICE_PEERS ? QWL_VOICE_PEERS : n;
	SDL_LockMutex(qwlv_lock);
	memcpy(qwlv_want.game, p, sizeof(p[0]) * (size_t)n);
	qwlv_want.ngame = n;
	SDL_UnlockMutex(qwlv_lock);
}

void QWL_Voice_Status(qwl_voice_status_t *out)
{
	qbool current;
	SDL_LockMutex(qwlv_lock);
	*out = qwlv_got.st;
	if (QWLV_Game_On()) {   // the worker told it all: the team on the game server
		SDL_UnlockMutex(qwlv_lock);
		out->state = QWL_VOICE_ON;
		out->session_id = vmain.match;
		return;
	}
	current = qwlv_got.gen == qwlv_join.gen;
	SDL_UnlockMutex(qwlv_lock);
	if (vmain.session_id < 0 || vmain.ticketing || !current) {
		// out of voice, or the worker still on the join before this one: only
		// the mic is its to tell (the lab's meter, hearing yourself)
		qwl_voice_status_t mic = *out;
		memset(out, 0, sizeof(*out));
		out->mic_open = mic.mic_open;
		out->mic_level = mic.mic_level;
		out->speech = mic.speech;
		out->agc_db = mic.agc_db;
		out->transmitting = mic.transmitting;
	}
	if (vmain.session_id < 0) {
		out->state = vmain.error[0] ? QWL_VOICE_FAILED : QWL_VOICE_OFF;
		strlcpy(out->error, vmain.error, sizeof(out->error));
		return;
	}
	out->session_id = vmain.session_id;
	if (vmain.error[0]) {
		out->state = QWL_VOICE_FAILED;
		strlcpy(out->error, vmain.error, sizeof(out->error));
	}
	else if (vmain.ticketing) {
		out->state = QWL_VOICE_TICKET;
	}
	else if (out->state == QWL_VOICE_OFF) {
		out->state = QWL_VOICE_CONNECTING;   // handed over; the worker hasn't picked it up yet
	}
}

qbool QWL_Voice_Active(void)
{
	return vmain.session_id >= 0 || QWLV_Game_On();
}

int QWL_Voice_Devices(qbool capture, char names[QWL_VOICE_DEVICES][64])
{
	int n;
	SDL_LockMutex(qwlv_lock);
	n = qwlv_got.ndevs[capture ? 1 : 0];
	memcpy(names, qwlv_got.devs[capture ? 1 : 0], sizeof(qwlv_got.devs[0][0]) * n);
	SDL_UnlockMutex(qwlv_lock);
	return n;
}

// ---- every frame

// ezQuake's own push-to-talk, +voip, held: it sets bit 2 of cl_voip_send, which is how ezQuake players' binds keep working.
static qbool Voip_Key_Down(void)
{
	const cvar_t *v = Cvar_Find("cl_voip_send");
	return v && (v->integer & 2);
}

// The settings to the worker; game: the game server carries our voice (its bitrate is capped).
static void Copy_Settings(qbool game)
{
	qwlv_mic_set_t *m = &qwlv_want.mic;
	m->mode = (int)bound(QWLV_MODE_PTT, qwl_voice_mode.integer, QWLV_MODE_OPEN);
	m->vad = bound(0, qwl_voice_vad.value, 1);
	m->gain_db = bound(-20, qwl_voice_gain.value, 30);
	m->denoise = qwl_voice_denoise.integer != 0;
	m->agc = qwl_voice_agc.integer != 0;
	m->mute = qwl_voice_mute.integer || qwl_voice_deafen.integer;   // (deafened: the mic off too, as every voice app has it)
	if (!ActiveApp) vmain.talk_key = false;   // (the window left: a mouse button's release never comes back to it)
	m->talk = vmain.talk_key || (game && Voip_Key_Down())
	       || (vmain.talk_button_until && !SDL_TICKS_PASSED(SDL_GetTicks(), vmain.talk_button_until));
	m->bitrate = (int)bound(16, qwl_voice_bitrate.value, game ? QWLV_GAME_KBPS_MAX : 96) * 1000;
	qwlv_want.volume = bound(0, qwl_voice_volume.value, 2);
	qwlv_want.deafen = qwl_voice_deafen.integer != 0;
	qwlv_want.hearself = qwl_voice_hearself.integer != 0;
	strlcpy(qwlv_want.input, qwl_voice_input.string, sizeof(qwlv_want.input));
	strlcpy(qwlv_want.output, qwl_voice_output.string, sizeof(qwlv_want.output));
}

// The ticket in: handed to the worker, which joins with it.
static void Hand_Over_Ticket(void)
{
	qwl_voice_ticket_t t;
	if (!vmain.ticketing) return;
	t = QWL_API_VoiceTicketResult();
	if (t.gen == vmain.ticket_gen || t.state == QWL_VTICKET_BUSY || t.session_id != vmain.session_id) return;
	vmain.ticketing = false;
	if (t.state != QWL_VTICKET_READY) {
		strlcpy(vmain.error, t.error[0] ? t.error : "Couldn't get into voice.", sizeof(vmain.error));
		return;
	}
	SDL_LockMutex(qwlv_lock);
	strlcpy(qwlv_join.host, t.host, sizeof(qwlv_join.host));
	qwlv_join.port = t.port;
	strlcpy(qwlv_join.ticket, t.ticket, sizeof(qwlv_join.ticket));
	memcpy(qwlv_join.key, t.key, sizeof(qwlv_join.key));
	qwlv_join.gen++;
	SDL_UnlockMutex(qwlv_lock);
}

// Whether the match's voice is ours to take by itself, relay or game server:
// not one we left or were put out of, and as qwl_voice_auto has it (0 never, 1
// a team mode's, 2 any match's). The one rule for Follow_Match and Game_Wanted.
static qbool Match_Voice_Wanted(int session_id, qbool team)
{
	return session_id != vmain.declined && (qwl_voice_auto.integer >= 2 || (qwl_voice_auto.integer == 1 && team));
}

// Your match, from the matchmaking snapshot: its voice joined by itself once
// the ready check has passed, and left a minute after the series (at once
// when it's called off). While the game server carries our voice (in_game) it
// doesn't join the relay.
static void Follow_Match(qbool in_game)
{
	static qwl_mm_t mm;   // (large: not on the stack)
	qbool live, team = false;
	int i, on_mine = 0;

	if (!QWL_API_HasSession()) {   // signed out: any voice was the account's (the match's, the lab's, one joined by hand), out now
		if (vmain.session_id >= 0) Leave();
		vmain.match = 0;
		vmain.match_over_at = 0;
		return;
	}
	QWL_API_Matchmaking(&mm);
	live = mm.phase == QWL_MM_MATCH && mm.session_id > 0
	    && (mm.status == QWL_SS_BANNING || mm.status == QWL_SS_SPAWNING || mm.status == QWL_SS_ACTIVE);
	for (i = 0; i < mm.n_players; i++) on_mine += mm.players[i].team == mm.my_team;
	team = on_mine > 1;
	if (live) {
		vmain.match = mm.session_id;
		vmain.match_team = team;
		vmain.match_over_at = 0;
	}
	else if (vmain.match && !vmain.match_over_at) {
		vmain.match_over_at = mm.status == QWL_SS_ABORTED ? curtime - MATCH_GRACE : curtime;
	}

	if (live && !in_game && !vmain.ticketing && vmain.session_id != mm.session_id && QWL_API_SignedIn()
	    && Match_Voice_Wanted(mm.session_id, team)) {
		Request(mm.session_id, true);
	}
	if (vmain.match_over_at && curtime - vmain.match_over_at >= MATCH_GRACE) {
		if (vmain.session_id == vmain.match) Leave();   // the series over: out (not declined: it's gone)
		vmain.match = 0;
		vmain.match_over_at = 0;
	}
}

int QWL_Voice_Match(qbool *team)
{
	if (team) *team = vmain.match_team;
	return vmain.match;
}

float QWL_Voice_GraceLeft(void)
{
	return vmain.match && vmain.match_over_at ? (float)max(0.0, MATCH_GRACE - (curtime - vmain.match_over_at)) : -1;
}

// Someone joining or leaving the channel you hear, you arriving, a mute toggled: a sound.
static void Cues(const qwl_voice_status_t *st)
{
	int i, j, n = 0, sids[QWL_VOICE_PEERS];
	qbool joined = !vmain.cues_primed, left = false;

	if (vmain.last_mute != qwl_voice_mute.integer || vmain.last_deaf != qwl_voice_deafen.integer) {
		S_LocalSound("qwl/tick.wav");
		vmain.last_mute = qwl_voice_mute.integer;
		vmain.last_deaf = qwl_voice_deafen.integer;
	}
	if (st->state != QWL_VOICE_ON) {
		vmain.nheard = 0;
		vmain.cues_primed = false;
		return;
	}
	for (i = 0; i < st->npeers; i++) {
		if (!strcmp(st->peers[i].channel, st->channel)) sids[n++] = st->peers[i].sid;
	}
	for (i = 0; vmain.cues_primed && i < n; i++) {
		for (j = 0; j < vmain.nheard && vmain.heard[j] != sids[i]; j++) ;
		joined |= j == vmain.nheard;
	}
	for (j = 0; vmain.cues_primed && j < vmain.nheard; j++) {
		for (i = 0; i < n && sids[i] != vmain.heard[j]; i++) ;
		left |= i == n;
	}
	if (joined) S_LocalSound("qwl/enter.wav");
	else if (left) S_LocalSound("qwl/back.wav");
	memcpy(vmain.heard, sids, sizeof(sids[0]) * n);
	vmain.nheard = n;
	vmain.cues_primed = true;
}

// Whether the game server carries our voice now: in a team game of your
// league match (qwl_voice_anyserver: any team game) on a server that takes
// voice, as a player (a spectator's voice goes to spectators), the worker
// running. It follows our own spawn, whatever the others' clients do, and holds
// through a map change (the client is off "active" for a moment, and the relay
// must not be joined and left again for it).
static qbool Game_Wanted(void)
{
#ifdef FTE_PEXT2_VOICECHAT
	static qbool was;
	qbool in_game = cls.state == ca_active, between = was && (cls.state == ca_connected || cls.state == ca_onserver);
	qbool ok = vmain.started && !cls.demoplayback && (cls.fteprotocolextensions2 & FTE_PEXT2_VOICECHAT) != 0
	        && (qwl_voice_anyserver.integer || (vmain.match && vmain.match_team && Match_Voice_Wanted(vmain.match, true)));
	if (between) return ok;
	was = ok && in_game && !cl.spectator && cl.teamplay;
	return was;
#else
	return false;
#endif
}

// Whether you left your match's voice (LEAVE, Discord instead), or were put out
// of it: the game server's is off for you too then, ezQuake's own with it.
static qbool Left_Match(void)
{
	return vmain.match && vmain.match == vmain.declined;
}

void QWL_Voice_Frame(void)
{
	qwl_voice_status_t st;
	qbool need_ticket, final, mic_broken, room_full, game;

	if (!qwlv_lock) return;
	game = Game_Wanted();
	SDL_LockMutex(qwlv_lock);
	Copy_Settings(game);
	need_ticket = qwlv_join.gen && qwlv_got.need_ticket == qwlv_join.gen;   // kept till a new ticket is asked for (an older join's is moot)
	final = qwlv_got.final;
	mic_broken = qwlv_got.mic_broken;
	room_full = qwlv_got.room_full;
	qwlv_got.final = qwlv_got.mic_broken = qwlv_got.room_full = false;
	SDL_UnlockMutex(qwlv_lock);
	QWLV_Game_Set(game);
	QWLV_Game_Hush(!game && Left_Match());

	// what the worker reported (it never prints itself)
	if (mic_broken) Com_Printf("&cf00qwl&r: voice: the mic's codec didn't start; listening only\n");
	if (room_full) QWL_TableFull("voice room (QWL_VOICE_PEERS)", QWL_VOICE_PEERS);
	if (final && vmain.session_id > 0) {   // kicked, or this account joined from elsewhere: not by ourselves again
		vmain.declined = vmain.session_id;
		vmain.auto_joined = false;
	}

	if (game && vmain.session_id >= 0) Leave();   // the game server carries the team now: the relay room is left (not declined)
	Hand_Over_Ticket();
	Follow_Match(game);
	if (vmain.prefs_dirty && curtime - vmain.prefs_at >= PREFS_SAVE_AFTER) Prefs_Save();
	QWL_Voice_Status(&st);
	if (st.state == QWL_VOICE_ON) vmain.auto_tries = 0;
	if (vmain.session_id >= 0 && !vmain.ticketing && curtime >= vmain.retry_at) {
		if (need_ticket) {                                                 // expired: a fresh one
			vmain.retry_at = curtime + RETRY_TICKET;
			Request(vmain.session_id, vmain.auto_joined);
		}
		else if (st.state == QWL_VOICE_FAILED && vmain.auto_joined) {   // your match's voice: tried again, less often each time
			if (vmain.auto_tries >= RETRY_MATCH_TRIES) vmain.auto_joined = false;   // (then left be, its failure still said)
			else {
				vmain.retry_at = curtime + RETRY_MATCH * (1u << vmain.auto_tries);
				vmain.auto_tries++;
				Request(vmain.session_id, true);
			}
		}
	}
	Cues(&st);
}

// ---- commands, start, end

static void Talk_Down_f(void) { vmain.talk_key = true; }
static void Talk_Up_f(void) { vmain.talk_key = false; }
static void Mute_f(void) { Cvar_SetValue(&qwl_voice_mute, !qwl_voice_mute.integer); }
static void Deafen_f(void) { Cvar_SetValue(&qwl_voice_deafen, !qwl_voice_deafen.integer); }

static void Join_f(void)
{
	const char *a = Cmd_Argc() > 1 ? Cmd_Argv(1) : "lab";
	if (!strcmp(a, "lab")) QWL_Voice_JoinLab();
	else if (atoi(a) > 0) QWL_Voice_JoinSession(atoi(a));
	else Com_Printf("usage: qwl_voice_join [lab | <match session id>]\n");
}

void QWL_Voice_AudioLock(void)
{
	if (audio_lock && !SDL_AtomicGet(&audio_abandoned)) SDL_LockMutex(audio_lock);
}

// Given up: a lock taken before stays taken, never needed again.
void QWL_Voice_AudioUnlock(void)
{
	if (audio_lock && !SDL_AtomicGet(&audio_abandoned)) SDL_UnlockMutex(audio_lock);
}

void QWL_Voice_Init(void)
{
	cvar_t *vars[] = { &qwl_voice_mode, &qwl_voice_vad, &qwl_voice_gain, &qwl_voice_volume, &qwl_voice_denoise, &qwl_voice_agc,
	                   &qwl_voice_bitrate, &qwl_voice_input, &qwl_voice_output, &qwl_voice_mute, &qwl_voice_deafen,
	                   &qwl_voice_hearself, &qwl_voice_auto, &qwl_voice_hud, &qwl_voice_anyserver };
	int i;

	Cvar_SetCurrentGroup(CVAR_GROUP_SOUND);
	for (i = 0; i < (int)(sizeof(vars) / sizeof(vars[0])); i++) {
		Cvar_Register(vars[i]);
	}
	Cvar_ResetCurrentGroup();
	Cmd_AddCommand("+qwl_voice", Talk_Down_f);
	Cmd_AddCommand("-qwl_voice", Talk_Up_f);
	Cmd_AddCommand("qwl_voice_mutetoggle", Mute_f);
	Cmd_AddCommand("qwl_voice_deafentoggle", Deafen_f);
	Cmd_AddCommand("qwl_voice_join", Join_f);
	Cmd_AddCommand("qwl_voice_leave", QWL_Voice_Leave);

	vmain.session_id = -1;
	Prefs_Load();
	vmain.last_mute = qwl_voice_mute.integer;
	vmain.last_deaf = qwl_voice_deafen.integer;

	// a reference of our own on the audio subsystem: the game's sound can be
	// off (-nosound) or restarting (snd_restart) while voice keeps going
	vmain.audio_ref = SDL_InitSubSystem(SDL_INIT_AUDIO) == 0;
	audio_lock = SDL_CreateMutex();
	qwlv_lock = SDL_CreateMutex();
	QWLV_Game_Init();
	vmain.started = vmain.audio_ref && audio_lock && qwlv_lock
	    && QWL_Pool_Start(&vpool, "QWLeague voice", 1) && QWL_Pool_Submit(&vpool, QWLV_Worker, NULL);
	if (!vmain.started) Com_Printf("&cf00qwl&r: voice chat didn't start\n");   // a join says so (Request)
}

void QWL_Voice_Shutdown(void)
{
	Uint32 until = SDL_GetTicks() + SHUTDOWN_MS;
	if (voice_hud) voice_hud->show = NULL;   // ours, and static: HUD_Shutdown (later) frees an element's cvars
	voice_hud = NULL;
	if (!qwlv_lock) return;
	if (vmain.prefs_dirty) Prefs_Save();
	SDL_LockMutex(qwlv_lock);
	qwlv_want.quit = true;
	SDL_UnlockMutex(qwlv_lock);
	while (!QWL_Pool_Idle(&vpool) && !SDL_TICKS_PASSED(SDL_GetTicks(), until)) SDL_Delay(5);   // its BYE out, the devices closed
	if (!QWL_Pool_Idle(&vpool)) {
		// wedged in a driver, maybe holding the audio lock: the game's sound
		// closes without it rather than hang the quit; the worker keeps our
		// reference on the audio subsystem
		SDL_AtomicSet(&audio_abandoned, 1);
		return;
	}
	if (vmain.audio_ref) SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

// ---------------------------------------------------------------------------
// where who's talking goes: the HUD's "voice" element

// The element's size in the HUD's units.
static void Hud_Size(int *w, int *h)
{
	*w = (int)ceilf(voice_hud_w * vid.width);
	*h = (int)ceilf(voice_hud_h * vid.height);
}

// The HUD's turn to draw it: placed only (for the editor, and what's placed by
// it), and its frame, while there's something to go in it; the overlay draws
// the rest, after the HUD.
static void Hud_Place(hud_t *hud)
{
	int w, h, x, y;
	Hud_Size(&w, &h);
	hud->frame_hide = !QWL_Voice_Active() && !QWL_Voice_HudPlacing();
	HUD_PrepareDraw(hud, w, h, &x, &y);
}

// It starts down the left, a little above the middle.
void QWL_Voice_HudInit(void)
{
	voice_hud = HUD_Register(
		"voice", NULL, "Who's talking in QWLeague's voice chat, and your mic muted or voice reconnecting.",
		HUD_ON_INTERMISSION | HUD_ON_FINALE | HUD_ON_SCORES, ca_disconnected, 9, Hud_Place,
		NULL, "screen", "left", "center", "8", "-30", "0", "0 0 0", NULL,
		NULL
	);
	voice_hud->show = &qwl_voice_hud;   // one switch, whichever way it's turned (SETTINGS', the HUD's)
}

qbool QWL_Voice_HudSpot(float w, float h, qwl_voice_spot_t *out)
{
	int uw, uh, x, y;
	qbool draw;

	voice_hud_w = bound(0, w, 1);
	voice_hud_h = bound(0, h, 1);
	if (!voice_hud || !vid.width || !vid.height) return false;
	Hud_Size(&uw, &uh);
	voice_hud->frame_hide = true;   // (its frame is Hud_Place's to draw: this may be in the UI's frame)
	draw = HUD_PrepareDraw(voice_hud, uw, uh, &x, &y);
	if (!draw) return false;
	out->x = (float)x / vid.width;
	out->y = (float)y / vid.height;
	out->w = voice_hud_w;
	out->h = voice_hud_h;
	out->alpha = isfinite(voice_hud->opacity->value) ? bound(0, voice_hud->opacity->value, 1) : 1;   // (the console's: any number)
	return true;
}

// Where a side `size` long goes, `at` of the way along a screen `screen` long:
// by the edge (or the middle) it's nearest, so it holds there on another
// resolution. Which it holds to (0 the near edge, 1 the middle, 2 the far
// edge); *off, how far from there.
static int Hud_Align(float at, int size, int screen, int *off)
{
	int room = max(0, screen - size), pos = (int)floorf(bound(0, at, 1) * screen + 0.5f), third;
	pos = min(pos, room);
	third = bound(0, (pos + size / 2) * 3 / screen, 2);
	*off = pos - (third == 0 ? 0 : third == 1 ? room / 2 : room);
	return third;
}

void QWL_Voice_HudMove(float x, float y)
{
	static char *const across[3] = { "left", "center", "right" };   // (not const char: upstream's Cvar_Set takes a char *)
	static char *const down[3] = { "top", "center", "bottom" };
	int w, h, ox, oy;

	if (!voice_hud || !vid.width || !vid.height || !isfinite(x) || !isfinite(y)) return;
	Hud_Size(&w, &h);
	Cvar_Set(voice_hud->place, "screen");
	Cvar_Set(voice_hud->align_x, across[Hud_Align(x, w, vid.width, &ox)]);
	Cvar_Set(voice_hud->align_y, down[Hud_Align(y, h, vid.height, &oy)]);
	Cvar_SetValue(voice_hud->pos_x, ox);
	Cvar_SetValue(voice_hud->pos_y, oy);
	HUD_Recalculate();   // (the place and the alignment are read from the cvars only then)
}

qbool QWL_Voice_HudPlacing(void)
{
	return hud_editor_mode != hud_editmode_off;
}

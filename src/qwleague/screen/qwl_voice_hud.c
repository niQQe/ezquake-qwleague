/*
QWLeague screen — over the game: who's talking in voice.

Over the game, the screen down (the engine's overlay hook: qwl_screen.c's
Menu_QWLeague_DrawOverlay), with voice on (and qwl_voice_hud): down the left,
a pill for everyone in your channel who's talking right now — you among them
while you're going out — and a standing line when you're muted, deafened or
voice is reconnecting, so a silent mic is never a mystery mid-fight. On the
screen or over the game, someone coming into your channel or going sounds a
cue, as does your own coming in or leaving (who's there as you come in,
or your coming back after a drop, doesn't); qwl_mock voice's too (its bar's
LEAVE / JOIN, 5's teammate coming and going).

The voice itself: engine/qwl_voice.c; everything about it: the Voice Lab
(pages/qwl_page_settings_voicelab.c).
*/

#include "qwl_menu.h"
#include "qwl_match.h"
#include "qwl_voice.h"

#define VH_PILL_H  34
#define VH_LINE_H  26
#define VH_GAP     6
#define VH_W       240
#define VH_CUE_GAP 0.25   // a join's or leave's cue: one at most this often (a burst of them: one cue)

TRANSIENT static int    vh_uids[QWL_VOICE_PEERS];   // who else was in your channel last frame (their user ids)...
TRANSIENT static int    vh_n = -1;                  // ...how many (-1: you weren't in it: who's there as you come in is no news)
TRANSIENT static double vh_cue_at = -10;            // the last cue (curtime)
TRANSIENT static int    vh_self = -1;               // you in voice: 1 in, 0 out (-1: not looked yet)

static void VoiceHud_Pill(float x, float y, const char *name, float level, qbool me)
{
	qwl_rect_t r = Rect(x, y, VH_W, VH_PILL_H);
	qwl_text_t t = TS(F_DISPLAY, 14, 0.02f, COL_WHITE);
	float cx = x + VH_PILL_H / 2, cy = y + VH_PILL_H / 2;
	UI_Card(r, COL_BG);
	UI_Circle(cx, cy, VH_PILL_H / 2 - 4 + 3 * level, COL_WIN);
	UI_Circle(cx, cy, VH_PILL_H / 2 - 7, me ? COL_ACCENT : COL_SURFACE_3);
	UI_TextFit(x + VH_PILL_H + 8, cy - UI_CapHeight(t) / 2, t, VH_W - VH_PILL_H - 16, name);
}

// A standing line (connecting, muted ...); where the next thing goes.
static float VoiceHud_Line(float x, float y, const char *text, color_t c)
{
	qwl_text_t t = TLabel(10, c);
	qwl_rect_t r = Rect(x, y, UI_TextWidth(t, text) + 28, VH_LINE_H);
	UI_Card(r, COL_BG);
	UI_TextBox(r, t, HA_CENTER, VA_MIDDLE, text);
	return y + VH_LINE_H + VH_GAP;
}

qbool VoiceHud_Up(void)
{
	return QWL_Voice_Active() && qwl_voice_hud.integer;
}

void VoiceHud_Draw(void)
{
	qwl_voice_status_t st;
	float x, y;
	int i;

	QWL_Voice_Status(&st);
	x = 24;
	y = CH * 0.34f;
	if (st.state == QWL_VOICE_LOST || st.state == QWL_VOICE_CONNECTING || st.state == QWL_VOICE_TICKET) y = VoiceHud_Line(x, y, "VOICE  -  CONNECTING", COL_GOLD);
	else if (st.state == QWL_VOICE_FAILED) y = VoiceHud_Line(x, y, "VOICE  -  OFFLINE", COL_LOSS);
	if (qwl_voice_deafen.integer) y = VoiceHud_Line(x, y, "DEAFENED", COL_LOSS);
	else if (qwl_voice_mute.integer) y = VoiceHud_Line(x, y, "MIC MUTED", COL_LOSS);
	for (i = 0; i < st.npeers; i++) {
		const qwl_voice_peer_t *p = &st.peers[i];
		if (!p->talking || strcmp(p->channel, st.channel)) continue;
		VoiceHud_Pill(x, y, p->name, p->level, p->me);
		y += VH_PILL_H + VH_GAP;
	}
}

// Whether uid is among n of ids.
static qbool VoiceHud_Has(const int *ids, int n, int uid)
{
	int i;
	for (i = 0; i < n; i++) if (ids[i] == uid) return true;
	return false;
}

// Your own way in or out: a cue as you come in (not back after a drop) or
// leave. Whether it sounded one.
static qbool VoiceHud_Self(qwl_voice_state_t state)
{
	qbool on = state == QWL_VOICE_ON, out = state == QWL_VOICE_OFF || state == QWL_VOICE_FAILED;
	qwl_snd_t cue = on && vh_self == 0 ? QWL_SND_VOICE_JOIN : QWL_SND_VOICE_LEAVE;
	qbool sound = (on && vh_self == 0) || (out && vh_self == 1 && state == QWL_VOICE_OFF);
	if (vh_self < 0) vh_self = on ? 1 : 0;   // (first look: where you stand isn't news)
	else if (on) vh_self = 1;
	else if (out) vh_self = 0;
	if (!sound) return false;
	Sound_Play(cue);
	vh_cue_at = curtime;
	return true;
}

void VoiceHud_Think(void)
{
	qwl_voice_status_t st;
	int now[QWL_VOICE_PEERS], n = 0, i, came = 0, went = 0;
	if (!MatchVoice_MockPeers(&st)) {   // (qwl_mock voice's, while it's on)
		if (QWL_Voice_Active()) QWL_Voice_Status(&st);
		else st.state = QWL_VOICE_OFF;
	}
	if (VoiceHud_Self(st.state) || st.state != QWL_VOICE_ON) {   // (connecting, or dropped: who's there when it's back isn't news)
		vh_n = -1;
		return;
	}
	for (i = 0; i < st.npeers && n < QWL_VOICE_PEERS; i++) {
		if (!st.peers[i].me && !strcmp(st.peers[i].channel, st.channel)) now[n++] = st.peers[i].uid;
	}
	if (vh_n >= 0) {
		for (i = 0; i < n; i++) came += !VoiceHud_Has(vh_uids, vh_n, now[i]);
		for (i = 0; i < vh_n; i++) went += !VoiceHud_Has(now, n, vh_uids[i]);
	}
	memcpy(vh_uids, now, n * sizeof(now[0]));
	vh_n = n;
	if ((!came && !went) || curtime - vh_cue_at < VH_CUE_GAP) return;
	Sound_Play(came ? QWL_SND_VOICE_JOIN : QWL_SND_VOICE_LEAVE);
	vh_cue_at = curtime;
}

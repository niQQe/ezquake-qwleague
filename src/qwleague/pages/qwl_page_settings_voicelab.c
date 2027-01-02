/*
QWLeague screen — SETTINGS' VOICE, and DEV's Voice Lab.

VOICE is voice for everyone, in three cards: YOUR MIC (how you talk, its
meter with the activity threshold on it, a try of it, the clean-up and the
quality), DEVICES (what you talk into and hear on, each with its level) and
IN A MATCH (auto join, who's talking over the game and where on the screen,
dragged on a small one, the keys, bound right there); muting and deafening by
the page's name. The Voice Lab, below, is the bench, for us:

Everything the in-client voice chat does, on one page, to try it before it
goes anywhere near a match: join the lab room (anyone signed in, the channel
yours to pick — LOBBY, TEAM 1, TEAM 2, or ECHO, where a bot plays every spurt
back), how you talk (push-to-talk, voice activity, open mic), the mic's meter
with the activity threshold on it, gain, volume, quality, noise suppression,
hearing yourself through the codec, the devices; and everyone in the room —
who's talking, their own volume and mute, an admin's server mute and kick,
how deep their jitter buffer runs and how much of them was concealed.

The voice itself: engine/qwl_voice.c. Over the game, who's talking:
screen/qwl_voice_hud.c.
*/

#include "qwl_match.h"
#include "qwl_voice.h"

#define VC_CHANNELS 4
#define VC_DEVS     (QWL_VOICE_DEVICES + 1)   // the system's, then each one
#define VC_ROW      44
#define VC_ROW_IN   6          // a row's switch (a key's chip) this far in from its edges
#define VC_SWITCH_W 104        // ...the switch
#define VC_SWITCH_H (VC_ROW - 2 * VC_ROW_IN)
#define VC_TILE_H   150
#define VC_DEV_EVERY 1.0       // the devices' lists read this often (they change as one's plugged in or out)
#define VS_KEYS     3          // VOICE's keys (vs_key_cmds)

enum { VC_S_VAD, VC_S_GAIN, VC_S_VOL, VC_S_RATE, VC_SLIDERS };   // the sliders (VoiceLab_Slider)
enum { VC_T_DENOISE, VC_T_AGC, VC_T_HEARSELF, VC_T_MUTE, VC_T_DEAFEN, VC_T_AUTO, VC_T_HUD, VC_TOGGLES };   // the switches (VoiceLab_Toggle)

enum {
	HIT_VC_JOIN = QWL_HITS_VOICE,
	HIT_VC_CH0, HIT_VC_CH_LAST = HIT_VC_CH0 + VC_CHANNELS - 1,
	HIT_VC_MODE0, HIT_VC_MODE_LAST = HIT_VC_MODE0 + 2,
	HIT_VC_TALK,
	HIT_VC_SLIDE0, HIT_VC_SLIDE_LAST = HIT_VC_SLIDE0 + VC_SLIDERS - 1,
	HIT_VC_TOG0, HIT_VC_TOG_LAST = HIT_VC_TOG0 + VC_TOGGLES - 1,
	HIT_VC_IN, HIT_VC_IN_LAST = HIT_VC_IN + VC_DEVS + 1,     // the dropdown, its items, outside it
	HIT_VC_OUT, HIT_VC_OUT_LAST = HIT_VC_OUT + VC_DEVS + 1,
	HIT_VC_PVOL0, HIT_VC_PVOL_LAST = HIT_VC_PVOL0 + QWL_VOICE_PEERS - 1,
	HIT_VC_PMUTE0, HIT_VC_PMUTE_LAST = HIT_VC_PMUTE0 + QWL_VOICE_PEERS - 1,
	HIT_VC_SMUTE0, HIT_VC_SMUTE_LAST = HIT_VC_SMUTE0 + QWL_VOICE_PEERS - 1,
	HIT_VC_KICK0, HIT_VC_KICK_LAST = HIT_VC_KICK0 + QWL_VOICE_PEERS - 1,
	HIT_VS_KEY0, HIT_VS_KEY_LAST = HIT_VS_KEY0 + VS_KEYS - 1,             // VOICE: a key's chip
	HIT_VS_UNBIND0, HIT_VS_UNBIND_LAST = HIT_VS_UNBIND0 + VS_KEYS - 1,    // ...and its bin
	HIT_VS_SPOT                                                           // the small screen who's talking is placed on
};
typedef char vc_hits_fit[(int)HIT_VS_SPOT < (int)QWL_HITS_VOICE + 1000 ? 1 : -1];   // its ids stay in its thousand

static const char *const vc_channels[VC_CHANNELS] = { "lobby", "team1", "team2", "echo" };
static const char *const vc_channel_labels[VC_CHANNELS] = { "LOBBY", "TEAM 1", "TEAM 2", "ECHO" };
static const char *const vc_mode_labels[3] = { "PUSH TO TALK", "VOICE ACTIVITY", "OPEN MIC" };

typedef struct {
	const char *label;
	cvar_t *cvar;
	float lo, hi;
} vc_slider_t;

TRANSIENT static qwl_voice_status_t vc;            // this frame's
TRANSIENT static qwl_rect_t vc_track[VC_SLIDERS];
TRANSIENT static qwl_rect_t vs_screen;              // VOICE: the small screen, as drawn
TRANSIENT static qwl_rect_t vc_ptrack[QWL_VOICE_PEERS];
TRANSIENT static int vc_puid[QWL_VOICE_PEERS];          // whose volume each peer track sets
TRANSIENT static qwl_glide_t vc_ch_glide, vc_mode_glide;
TRANSIENT static qbool vc_in_open, vc_out_open;
TRANSIENT static qbool vc_held;                    // the mouse button, as the last event left it
TRANSIENT static char vc_dev_names[2][VC_DEVS][64];
TRANSIENT static int vc_ndevs[2];
TRANSIENT static double vc_dev_at;                  // ...read then (UI_Now; 0: not yet)
TRANSIENT static int vs_binding = -1;               // VOICE: the key row waiting for a key (-1: none)
TRANSIENT static char vs_note[128];                 // ...what the last bind took a key from ("" none)

static const vc_slider_t *VoiceLab_Slider(int i)
{
	static const vc_slider_t s[VC_SLIDERS] = {
		[VC_S_VAD]  = { "ACTIVITY THRESHOLD", &qwl_voice_vad, 0, 1 },
		[VC_S_GAIN] = { "MIC GAIN", &qwl_voice_gain, -20, 30 },
		[VC_S_VOL]  = { "VOLUME", &qwl_voice_volume, 0, 2 },
		[VC_S_RATE] = { "QUALITY", &qwl_voice_bitrate, 16, 96 },
	};
	return &s[i];
}

typedef struct {
	const char *label;
	cvar_t *cvar;
} vc_toggle_t;

static const vc_toggle_t *VoiceLab_Toggle(int i)
{
	static const vc_toggle_t t[VC_TOGGLES] = {
		[VC_T_DENOISE]  = { "NOISE SUPPRESSION", &qwl_voice_denoise },
		[VC_T_AGC]      = { "AUTOMATIC MIC LEVEL", &qwl_voice_agc },
		[VC_T_HEARSELF] = { "HEAR MYSELF", &qwl_voice_hearself },
		[VC_T_MUTE]     = { "MUTE MY MIC", &qwl_voice_mute },
		[VC_T_DEAFEN]   = { "DEAFEN", &qwl_voice_deafen },
		[VC_T_AUTO]     = { "AUTO JOIN", &qwl_voice_auto },   // (on: team games; 2, every match, is left to the console)
		[VC_T_HUD]      = { "WHO'S TALKING, IN GAME", &qwl_voice_hud },
	};
	return &t[i];
}

void VoiceLab_Enter(void)
{
	vc_in_open = vc_out_open = false;
	vs_binding = -1;
	vs_note[0] = '\0';
}

static color_t VoiceLab_StateColor(qwl_voice_state_t s)
{
	switch (s) {
		case QWL_VOICE_ON: return COL_WIN;
		case QWL_VOICE_FAILED: return COL_LOSS;
		case QWL_VOICE_OFF: return COL_FG_FAINT;
		default: return COL_GOLD;
	}
}

static const char *VoiceLab_StateText(const qwl_voice_status_t *s)
{
	switch (s->state) {
		case QWL_VOICE_TICKET: return "ASKING FOR A SEAT";
		case QWL_VOICE_CONNECTING: return "CONNECTING";
		case QWL_VOICE_ON: return s->session_id ? va("IN MATCH %d VOICE", s->session_id) : "IN THE LAB";
		case QWL_VOICE_LOST: return "RECONNECTING";
		case QWL_VOICE_FAILED: return "COULDN'T CONNECT";
		default: return "NOT IN VOICE";
	}
}

// A slider: its label over a track, the value at its right.
static void VoiceLab_DrawSlider(qwl_rect_t r, int i)
{
	const vc_slider_t *s = VoiceLab_Slider(i);
	float v = s->cvar->value;
	qwl_rect_t tr = Rect(r.x, r.y + 26, r.w - 84, 6);
	const char *txt = i == VC_S_GAIN ? va("%+.0f DB", v) : i == VC_S_RATE ? va("%.0f KBPS", v) : va("%.0f%%", v * 100);
	UI_TextAt(r.x, r.y + 10, TLabel(9, COL_FG_2), s->label);
	UI_SliderTrack(tr, (v - s->lo) / (s->hi - s->lo), UI_Hover() == HIT_VC_SLIDE0 + i, false);
	UI_TextBox(Rect(r.x, r.y + 14, r.w, 30), TS(F_DISPLAY, 14, 0.02f, COL_WHITE), HA_RIGHT, VA_MIDDLE, txt);
	vc_track[i] = tr;
	UI_Region(HIT_VC_SLIDE0 + i, Rect(tr.x - 10, r.y + 14, tr.w + 20, 30));
}

// Switch i's OFF | ON at the right of its row r, centred down it, the whole
// row its region; where the switch starts.
static float VoiceLab_DrawSwitch(qwl_rect_t r, int i)
{
	qwl_rect_t sw = Rect(r.x + r.w - VC_ROW_IN - VC_SWITCH_W, r.y + (r.h - VC_SWITCH_H) / 2, VC_SWITCH_W, VC_SWITCH_H);
	UI_OnOff(sw, VoiceLab_Toggle(i)->cvar->integer != 0);
	UI_Region(HIT_VC_TOG0 + i, r);
	return sw.x;
}

// A switch's row's inside: its name, the switch at its right.
static void VoiceLab_DrawToggleIn(qwl_rect_t r, int i)
{
	const vc_toggle_t *tg = VoiceLab_Toggle(i);
	qbool alarm = tg->cvar->integer && (i == VC_T_MUTE || i == VC_T_DEAFEN);
	qwl_text_t t = TBody(13, alarm ? COL_LOSS : COL_FG);
	float sx = VoiceLab_DrawSwitch(r, i);

	UI_TextFit(r.x + 16, r.y + r.h / 2 - UI_CapHeight(t) / 2, t, sx - r.x - 28, tg->label);
}

// ...on the page: a row of its own
static void VoiceLab_DrawToggle(qwl_rect_t r, int i)
{
	UI_NineSlice(r, 8, UI_Hover() == HIT_VC_TOG0 + i ? "rr-surface-row-hot" : "rr-surface-row", 1.0f);
	VoiceLab_DrawToggleIn(r, i);
}

// The mic: its level as it is now, the activity threshold over it (in voice
// activity, drag it there), how sure RNNoise is this is speech.
static void VoiceLab_DrawMeter(qwl_rect_t r)
{
	qwl_rect_t bar = Rect(r.x, r.y + 22, r.w, 22);
	float lv = vc.mic_level, thr = qwl_voice_vad.value;
	qbool vad = qwl_voice_mode.integer == QWL_VOICE_VAD;
	color_t fill = vc.transmitting ? COL_WIN : COL_FG_DIM;

	UI_TextAt(r.x, r.y + 10, TLabel(9, COL_FG_2), vc.mic_open ? "YOUR MIC" : "YOUR MIC  -  NOT OPEN");
	if (vc.transmitting) UI_TextBox(Rect(r.x, r.y, r.w, 14), TLabel(9, COL_WIN), HA_RIGHT, VA_MIDDLE, "GOING OUT");
	UI_NineSlice(bar, 4, "rr-surface-3", 1.0f);
	if (lv > 0.01f) UI_BarPart(bar, 4, 0, lv, fill, 1.0f);
	if (vad) {
		float x = bar.x + bar.w * thr;
		UI_Fill(Rect(x - 1.5f, bar.y - 5, 3, bar.h + 10), COL_WHITE);
		UI_Circle(x, bar.y - 6, 5, COL_WHITE);
		vc_track[VC_S_VAD] = bar;
		UI_Region(HIT_VC_SLIDE0 + VC_S_VAD, Rect(bar.x, bar.y - 12, bar.w, bar.h + 16));
	}
	{   // under it: how sure RNNoise is this is speech, the automatic level, how to set the threshold
		qwl_rect_t sp = Rect(r.x, bar.y + bar.h + 10, r.w, 4);
		qwl_text_t ht = TLabel(8, COL_FG_FAINT);
		UI_Fill(sp, COL_RULE);
		UI_Fill(Rect(sp.x, sp.y, sp.w * vc.speech, sp.h), vc.speech > 0.5f ? COL_ACCENT : COL_FG_FAINT);
		UI_TextFit(r.x, sp.y + 16, ht, r.w, qwl_voice_agc.integer ? va("SPEECH %d%%   -   AUTO LEVEL %+.0f DB", (int)(vc.speech * 100), vc.agc_db)
		                                                          : va("SPEECH %d%%", (int)(vc.speech * 100)));
		if (vad) UI_TextFit(r.x, sp.y + 32, ht, r.w, "DRAG THE LINE: UNDER IT STAYS QUIET");
	}
}

static const char *VoiceLab_TalkKey(void)
{
	int keys[2];
	M_FindKeysForCommand("+qwl_voice", keys);
	return keys[0] >= 0 ? UI_Upper(Key_KeynumToString(keys[0])) : NULL;
}

// HOLD TO TALK's plate in b: talks while the pointer holds it (VoiceLab_Mouse),
// glowing with the mic while it's going out. Its words are the caller's.
static void VoiceLab_DrawTalkPlate(qwl_rect_t b)
{
	qbool tx = vc.transmitting;
	UI_NineSlice(b, 8, tx ? "rr-accent" : UI_Hover() == HIT_VC_TALK ? "rr-surface-row-hot" : "rr-surface-row", 1.0f);
	if (tx) {
		UI_BlendAdd();
		UI_PicTint(RCentered(b, b.w * 1.2f, b.h * 2.4f), "glow-white", COL_ACCENT_HOT, 0.25f + 0.5f * vc.mic_level);
		UI_BlendNormal();
	}
	UI_Region(HIT_VC_TALK, b);
}

// How you talk (push-to-talk, voice activity, open mic), your mic's meter, a
// button to talk on (and the key); from y down col.
static void VoiceLab_DrawTalk(qwl_rect_t col, float y, float dt)
{
	const char *key = VoiceLab_TalkKey();
	qwl_rect_t b;
	qbool tx = vc.transmitting;

	UI_TextAt(col.x, y + 9, TLabel(9, COL_FG_2), "HOW YOU TALK");
	UI_Chips(col.x, y + 18, 32, 10, vc_mode_labels, 3, (int)bound(0, qwl_voice_mode.integer, 2), HIT_VC_MODE0, 0, &vc_mode_glide, dt);
	y += 68;
	VoiceLab_DrawMeter(Rect(col.x, y, col.w, 96));
	y += 112;

	b = Rect(col.x, y, col.w, 64);
	VoiceLab_DrawTalkPlate(b);
	UI_TextBox(Rect(b.x, b.y + 4, b.w, b.h / 2), TS(F_DISPLAY, 16, 0.06f, COL_WHITE), HA_CENTER, VA_MIDDLE, tx ? "TALKING" : "HOLD TO TALK");
	UI_TextBox(Rect(b.x, b.y + b.h / 2, b.w, b.h / 2 - 6), TLabel(9, tx ? COL_WHITE : COL_FG_DIM), HA_CENTER, VA_MIDDLE,
	           key ? va("OR HOLD %s, IN GAME TOO", key) : "NO KEY BOUND FOR IT YET");
}

// A page's head: its name, what it is; y under it.
static float VoiceLab_DrawHead(qwl_rect_t col, const char *title, const char *about)
{
	float y = col.y;
	UI_TextAt(col.x, y + 26, THead(26, COL_WHITE), title);
	y += 44;
	return y + UI_Paragraph(col.x, y + 12, TBody(13, COL_FG_DIM), col.w, 19, about) + 20;
}

// the lab's left: getting in, the channel, how you talk
static void VoiceLab_DrawLeft(qwl_rect_t col, float dt)
{
	qbool in = vc.state != QWL_VOICE_OFF && vc.state != QWL_VOICE_FAILED;
	float y = VoiceLab_DrawHead(col, "VOICE LAB", "Our own voice chat, tried out before a match ever uses it. Join the lab with anyone else in it; ECHO plays you back a moment later.");
	int i, sel = 0;

	{   // where you are
		qwl_rect_t card = Rect(col.x, y, col.w, 74);
		UI_Box(card, COL_ROW);
		UI_Circle(card.x + 22, card.y + 26, 6, VoiceLab_StateColor(vc.state));
		UI_TextAt(card.x + 38, card.y + 31, TS(F_DISPLAY, 15, 0.04f, COL_WHITE), VoiceLab_StateText(&vc));
		if (vc.state == QWL_VOICE_ON) {
			UI_TextAt(card.x + 22, card.y + 58, TLabel(9, COL_FG_DIM),
			          va("PING %d MS   -   UP LOSS %d%%   -   %d / %d KBPS", vc.rtt_ms, vc.up_loss_pct, vc.kbps_up, vc.kbps_down));
		}
		else if (vc.state == QWL_VOICE_FAILED) {
			UI_TextFit(card.x + 22, card.y + 52, TBody(12, COL_LOSS), card.w - 44, vc.error);
		}
		else {
			UI_TextAt(card.x + 22, card.y + 58, TLabel(9, COL_FG_FAINT), "VOICE GOES THROUGH QWLEAGUE'S OWN SERVER");
		}
		y += 84;
	}
	UI_Button(HIT_VC_JOIN, Rect(col.x, y, col.w, 46), in ? BTN_MUTED : BTN_PRIMARY, in ? "LEAVE VOICE" : "JOIN THE LAB", in ? 0 : 0.2f);
	y += 62;

	if (vc.state == QWL_VOICE_ON && vc.any_channel) {
		for (i = 0; i < VC_CHANNELS; i++) {
			if (!strcmp(vc.channel, vc_channels[i])) sel = i;
		}
		UI_TextAt(col.x, y + 9, TLabel(9, COL_FG_2), "CHANNEL");
		UI_Chips(col.x, y + 18, 32, 11, vc_channel_labels, VC_CHANNELS, sel, HIT_VC_CH0, 0, &vc_ch_glide, dt);
		y += 66;
	}
	VoiceLab_DrawTalk(col, y, dt);
}

// The devices' dropdowns in box[0] (the microphone) and box[1] (what it plays
// through), each list read again every VC_DEV_EVERY; drawn after what's under
// them, the open one last.
static void VoiceLab_DrawDevices(const qwl_rect_t box[2])
{
	const char *labels[2][VC_DEVS];
	int sel[2] = { 0, 0 }, i, c;

	if (!vc_dev_at || UI_Now() - vc_dev_at >= VC_DEV_EVERY) {
		vc_ndevs[0] = QWL_Voice_Devices(true, vc_dev_names[0] + 1);
		vc_ndevs[1] = QWL_Voice_Devices(false, vc_dev_names[1] + 1);
		vc_dev_at = UI_Now();
	}
	for (c = 0; c < 2; c++) {
		const char *want = c == 0 ? qwl_voice_input.string : qwl_voice_output.string;
		labels[c][0] = "SYSTEM DEFAULT";
		for (i = 0; i < vc_ndevs[c]; i++) {
			labels[c][i + 1] = vc_dev_names[c][i + 1];
			if (want[0] && !strcmp(want, vc_dev_names[c][i + 1])) sel[c] = i + 1;
		}
	}
	c = vc_in_open ? 1 : 0;   // the open one last: its list over what's under it
	UI_Dropdown(box[c], c ? HIT_VC_OUT : HIT_VC_IN, labels[c], vc_ndevs[c] + 1, sel[c], c ? vc_out_open : vc_in_open);
	c = !c;
	UI_Dropdown(box[c], c ? HIT_VC_OUT : HIT_VC_IN, labels[c], vc_ndevs[c] + 1, sel[c], c ? vc_out_open : vc_in_open);
}

// middle: the sound itself, the devices
static void VoiceLab_DrawMiddle(qwl_rect_t col)
{
	float y = col.y + 4;
	int i, c;
	qwl_rect_t box[2];

	UI_TextAt(col.x, y + 22, THead(18, COL_WHITE), "SOUND");
	y += 44;
	for (i = VC_S_GAIN; i < VC_SLIDERS; i++) {
		VoiceLab_DrawSlider(Rect(col.x, y, col.w, 50), i);
		y += 58;
	}
	if (qwl_voice_mode.integer != QWL_VOICE_VAD) {
		y += 4;   // the threshold is on the meter in voice activity; elsewhere it waits here
		VoiceLab_DrawSlider(Rect(col.x, y, col.w, 50), VC_S_VAD);
		y += 58;
	}
	y += 6;
	for (i = 0; i < VC_TOGGLES; i++) {
		VoiceLab_DrawToggle(Rect(col.x, y, col.w, VC_ROW), i);
		y += VC_ROW + 6;
	}
	y += 14;
	for (c = 0; c < 2; c++) {
		UI_TextAt(col.x, y + 9, TLabel(9, COL_FG_2), c == 0 ? "MICROPHONE" : "PLAYS THROUGH");
		box[c] = Rect(col.x, y + 24, col.w, 38);
		y += 76;
	}
	VoiceLab_DrawDevices(box);
}

static int VoiceLab_ChannelRank(const char *ch)
{
	int i;
	for (i = 0; i < VC_CHANNELS; i++) {
		if (!strcmp(ch, vc_channels[i])) return i;
	}
	return VC_CHANNELS;
}

// One person in the room: who, whether they're talking, what you've done to them.
static void VoiceLab_DrawPeer(qwl_rect_t r, int slot, const qwl_voice_peer_t *p, qbool hear)
{
	float cx = r.x + 52, cy = r.y + 52, rad = 30;
	char initial[2] = { 0, 0 };
	qwl_rect_t tr, mb;
	float tx = r.x + 100;
	const char *tags;

	UI_Box(r, p->talking ? COL_ROW_HOT : COL_ROW);
	if (p->talking) {   // the ring swells with their voice, its light round it
		UI_BlendAdd();
		UI_PicTint(RCentered(Rect(cx, cy, 0, 0), rad * 4.4f, rad * 4.4f), "glow-white", COL_WIN, 0.35f + 0.5f * p->level);
		UI_BlendNormal();
		UI_Circle(cx, cy, rad + 4 + 6 * p->level, COL_WIN);
	}
	UI_Circle(cx, cy, rad + 2, COL_BG);
	UI_Circle(cx, cy, rad, p->me ? COL_ACCENT : hear ? COL_SURFACE_3 : COL_ROW);
	initial[0] = (char)toupper((unsigned char)p->name[0]);
	UI_TextBox(Rect(cx - rad, cy - rad, rad * 2, rad * 2), TS(F_DISPLAY, 24, 0, COL_WHITE), HA_CENTER, VA_MIDDLE, initial);

	UI_TextFit(tx, r.y + 34, TS(F_DISPLAY, 18, 0.02f, hear || p->me ? COL_WHITE : COL_FG_DIM), r.x + r.w - tx - 16, p->name);
	tags = va("%s%s%s%s%s", p->me ? "YOU   " : "", p->admin ? "ADMIN   " : "", p->srv_mute ? "SERVER MUTED   " : "",
	          p->self_mute ? "MUTED   " : "", p->self_deaf ? "DEAFENED" : "");
	UI_TextAt(tx, r.y + 56, TLabel(9, p->srv_mute || p->self_mute || p->self_deaf ? COL_LOSS : COL_FG_DIM), tags[0] ? tags : (hear ? "CAN HEAR YOU" : "IN ANOTHER CHANNEL"));
	if (!p->me && p->buffer_ms + p->lost_pct + p->catchups > 0) {
		UI_TextBox(Rect(r.x, r.y + 14, r.w - 16, 14), TLabel(8, COL_FG_FAINT), HA_RIGHT, VA_MIDDLE,
		           va("BUFFER %d MS  -  CONCEALED %d%%  -  CAUGHT UP %d", p->buffer_ms, p->lost_pct, p->catchups));
	}
	if (p->me) return;

	// yours to set: their volume, muting them for you
	tr = Rect(tx, r.y + 88, r.w - (tx - r.x) - 16 - 96, 6);
	mb = Rect(tr.x + tr.w + 16, r.y + 74, 80, 32);
	UI_SliderTrack(tr, p->volume / 2, UI_Hover() == HIT_VC_PVOL0 + slot, p->local_mute);
	UI_TextAt(tr.x, tr.y - 8, TLabel(8, COL_FG_FAINT), va("THEIR VOLUME  %d%%", (int)(p->volume * 100 + 0.5f)));
	UI_Region(HIT_VC_PVOL0 + slot, Rect(tr.x - 10, tr.y - 14, tr.w + 20, 34));
	vc_ptrack[slot] = tr;
	vc_puid[slot] = p->uid;
	UI_Button(HIT_VC_PMUTE0 + slot, mb, p->local_mute ? BTN_PRIMARY : BTN_DANGER, p->local_mute ? "UNMUTE" : "MUTE", 0);   // (as the match's panel: cutting off red, undoing it primary)
	if (vc.admin) {
		qwl_rect_t a = Rect(tx, r.y + r.h - 40, 132, 28);
		UI_Button(HIT_VC_SMUTE0 + slot, a, p->srv_mute ? BTN_PRIMARY : BTN_DANGER, p->srv_mute ? "SERVER UNMUTE" : "SERVER MUTE", 0);
		UI_Button(HIT_VC_KICK0 + slot, Rect(a.x + a.w + 8, a.y, 80, a.h), BTN_DANGER, "KICK", 0);
	}
}

// right: the room
static void VoiceLab_DrawRoom(qwl_rect_t col)
{
	int order[QWL_VOICE_PEERS], n = 0, i, j, slot = 0, cols;
	float y = col.y + 4, tw;
	const char *last = "";

	UI_TextAt(col.x, y + 22, THead(18, COL_WHITE), vc.state == QWL_VOICE_ON ? va("IN THE ROOM  %d", vc.npeers) : "IN THE ROOM");
	y += 44;
	if (vc.state != QWL_VOICE_ON) {
		qwl_rect_t e = Rect(col.x, y, col.w, 220);
		UI_Box(e, COL_ROW);
		UI_TextBox(Rect(e.x, e.y + 40, e.w, 40), TS(F_DISPLAY, 20, 0.04f, COL_FG_DIM), HA_CENTER, VA_MIDDLE, "NOBODY YET");
		UI_Paragraph(e.x + 40, e.y + 100, TBody(13, COL_FG_FAINT), e.w - 80, 19,
		             "Join the lab: whoever else is in it shows up here, lit while they talk. Your own mic works without joining - turn HEAR MYSELF on to listen to it through the codec.");
		return;
	}
	for (i = 0; i < vc.npeers; i++) order[n++] = i;
	for (i = 1; i < n; i++) {   // by channel, then as they came
		for (j = i; j > 0 && VoiceLab_ChannelRank(vc.peers[order[j - 1]].channel) > VoiceLab_ChannelRank(vc.peers[order[j]].channel); j--) {
			int t = order[j];
			order[j] = order[j - 1];
			order[j - 1] = t;
		}
	}
	cols = col.w > 900 ? 2 : 1;
	tw = (col.w - (cols - 1) * 14) / cols;
	for (i = 0; i < n; i++) {
		const qwl_voice_peer_t *p = &vc.peers[order[i]];
		if (strcmp(p->channel, last)) {   // a channel's heading
			if (i) y += VC_TILE_H + 14;
			slot = 0;
			last = p->channel;
			UI_TextAt(col.x, y + 10, TLabel(10, !strcmp(p->channel, vc.channel) ? COL_ACCENT_HOT : COL_FG_2),
			          va("%s%s", UI_Upper(p->channel), !strcmp(p->channel, vc.channel) ? "   -   YOU'RE HERE" : ""));
			y += 22;
		}
		else if (slot % cols == 0) {
			y += VC_TILE_H + 14;
		}
		if (y > col.y + col.h - VC_TILE_H) break;   // more than fit: the rest wait for room
		VoiceLab_DrawPeer(Rect(col.x + (slot % cols) * (tw + 14), y, tw, VC_TILE_H), order[i], p, !strcmp(p->channel, vc.channel));
		slot++;
	}
}

// Either page's start: the voice as it stands this frame, the mic open for
// the meter while the page is up, the talk button held or not.
static void VoiceLab_Live(void)
{
	QWL_Voice_Status(&vc);
	QWL_Voice_Monitor();
	QWL_Voice_Talk(vc_held && UI_Hover() == HIT_VC_TALK);
}

void VoiceLab_Draw(qwl_rect_t page, float dt)
{
	float old, lw = min(440.0f, page.w * 0.34f), mw = min(400.0f, page.w * 0.3f);   // (both off the whole page, before either is cut)
	qwl_rect_t left = RCutLeft(&page, lw, 36), middle = RCutLeft(&page, mw, 36), right = page;

	VoiceLab_Live();

	old = PushAlpha(HeaderIn(0, 0, 0.6f));
	VoiceLab_DrawLeft(left, dt);
	PopAlpha(old);
	old = PushAlpha(HeaderIn(1, 0.05f, 0.6f));
	VoiceLab_DrawRoom(right);
	PopAlpha(old);
	old = PushAlpha(HeaderIn(2, 0.05f, 0.6f));
	VoiceLab_DrawMiddle(middle);
	PopAlpha(old);
}

// ---- SETTINGS' VOICE: three cards under the page's name — YOUR MIC (left),
// DEVICES and IN A MATCH (right) — with muting and deafening by the name.

#define VS_HEAD_H   76     // the page's name, its line, the status and the quick switches
#define VS_PAD      24     // a card's inside, in from its edge...
#define VS_TITLE_H  60     // ...under its name
#define VS_GAP      20     // between cards
#define VS_LABEL_H  20     // a section's label over what it names
#define VS_ROW_H    44     // a switch's row, a key's
#define VS_ABOUT_H  76     // ...a switch's with what it does under its name
#define VS_TILE_H   122    // a way of talking's tile
#define VS_METER_H  54     // the mic's meter...
#define VS_METER_IN 6      // ...its segments this far in
#define VS_SEGS     44     // ...how many
#define VS_SEG_GAP  3
#define VS_DEVS_H   200    // DEVICES' card
#define VS_CHIP_W   150    // a key's chip
#define VS_BIN_W    34     // ...the bin by it
#define VS_NBINDS   QWL_HOST_KEYS   // keys a bind can be on
#define VS_PICKS    3      // a pick's cells (the ways of talking)
#define VS_SPOT_W   210    // the small screen who's talking is placed on...
#define VS_SPOT_K   0.36f  // ...at most this much of the card
#define VS_SPOT_AIM 5      // ...the crosshair's arms

static const char *const vs_key_cmds[VS_KEYS] = { "+qwl_voice", "qwl_voice_mutetoggle", "qwl_voice_deafentoggle" };
static const char *const vs_key_labels[VS_KEYS] = { "PUSH TO TALK", "MUTE / UNMUTE MY MIC", "DEAFEN / UNDEAFEN" };

TRANSIENT static qbool vs_eat_click;   // a mouse button just bound: its release isn't a click

// A card in r, its name at its top; where its inside goes, under the name.
static qwl_rect_t VoiceSettings_Card(qwl_rect_t r, const char *title)
{
	UI_Box(r, COL_ROW);
	UI_TextAt(r.x + VS_PAD, r.y + VS_PAD, THead(18, COL_WHITE), title);
	return Rect(r.x + VS_PAD, r.y + VS_TITLE_H, r.w - 2 * VS_PAD, r.h - VS_TITLE_H - VS_PAD);
}

static void VoiceSettings_Label(float x, float y, const char *label)
{
	UI_TextAt(x, y, TLabel(9, COL_FG_2), label);
}

// A row on a card: a well, lighter under the pointer (hot: its region's id).
static void VoiceSettings_Well(qwl_rect_t r, int hot)
{
	UI_Card(r, hot >= 0 && UI_Hover() == hot ? COL_ROW_HOT : COL_WELL);
}

// ...a switch's
static void VoiceSettings_DrawToggle(qwl_rect_t r, int i)
{
	VoiceSettings_Well(r, HIT_VC_TOG0 + i);
	VoiceLab_DrawToggleIn(r, i);
}

// ...a switch's with what it does under its name (two lines at most)
static void VoiceSettings_DrawToggleAbout(qwl_rect_t r, int i, const char *about)
{
	float sx;
	VoiceSettings_Well(r, HIT_VC_TOG0 + i);
	sx = VoiceLab_DrawSwitch(r, i);
	UI_TextAt(r.x + 16, r.y + 18, TS(F_DISPLAY, 15, 0.04f, COL_WHITE), VoiceLab_Toggle(i)->label);
	UI_Paragraph(r.x + 16, r.y + 40, TBody(12, COL_FG_DIM), sx - r.x - 40, 17, about);
}

// A way of talking's tile: its icon over its name, its line under it.
typedef struct {
	const char *label, *sub, *icon;
} vs_cell_t;

// A tile: the icon at its top left, the name, the line; lit when picked.
static void VoiceSettings_DrawTile(qwl_rect_t c, const vs_cell_t *cell, qbool on)
{
	UI_PicTint(Rect(c.x + 18, c.y + 18, 34, 34), cell->icon, on ? COL_WHITE : COL_ACCENT_HOT, 1.0f);
	UI_TextAt(c.x + 20, c.y + 70, TS(F_DISPLAY, 18, 0.04f, COL_WHITE), cell->label);
	UI_TextFit(c.x + 20, c.y + 96, TBody(13, on ? COL_WHITE : COL_FG_DIM), c.w - 40, cell->sub);
}

// VS_PICKS cells across r, the picked one lit; ids id0 on.
static void VoiceSettings_DrawPick(qwl_rect_t r, const vs_cell_t *cells, int sel, int id0)
{
	float cw = (r.w - (VS_PICKS - 1) * 10) / VS_PICKS;
	int i;

	for (i = 0; i < VS_PICKS; i++) {
		qwl_rect_t c = Rect(r.x + i * (cw + 10), r.y, cw, r.h);
		qbool on = i == sel;
		if (on) UI_NineSlice(c, 8, "rr-accent", 1.0f);
		else VoiceSettings_Well(c, id0 + i);
		VoiceSettings_DrawTile(c, &cells[i], on);
		UI_Region(id0 + i, c);
	}
}

// Muting or deafening (VC_T_MUTE / VC_T_DEAFEN) in b: what pressing it does,
// or, while it's on, that it is, in red.
static void VoiceSettings_DrawQuick(qwl_rect_t b, int tog)
{
	qbool on = VoiceLab_Toggle(tog)->cvar->integer != 0, mute = tog == VC_T_MUTE;
	color_t ink = on ? COL_WHITE : COL_FG;
	const char *icon = mute ? (on ? "icon-mic-off" : "icon-mic") : (on ? "icon-headset-off" : "icon-headset");
	const char *label = mute ? (on ? "MIC MUTED" : "MUTE MIC") : (on ? "DEAFENED" : "DEAFEN");

	UI_NineSlice(b, 8, on ? "rr-loss-dim" : UI_Hover() == HIT_VC_TOG0 + tog ? "rr-surface-3" : "rr-surface-2", 1.0f);
	UI_PicTint(Rect(b.x + 16, b.y + (b.h - 18) / 2, 18, 18), icon, ink, 1.0f);
	UI_TextBox(Rect(b.x + 46, b.y, b.w - 56, b.h), TLabel(10, ink), HA_LEFT, VA_MIDDLE, label);
	UI_Region(HIT_VC_TOG0 + tog, b);
}

// The page's name and line; at its right, mute and deafen, the voice's state before them.
static void VoiceSettings_DrawHead(qwl_rect_t r)
{
	qwl_text_t st = TLabel(10, COL_FG_2);
	const char *state = VoiceLab_StateText(&vc);
	qwl_rect_t deaf = Rect(r.x + r.w - 156, r.y + 6, 156, 44), mute = Rect(deaf.x - 10 - 156, deaf.y, 156, deaf.h);
	float sx = mute.x - 28 - UI_TextWidth(st, state);

	UI_TextAt(r.x, r.y + 10, THead(28, COL_WHITE), "VOICE");
	UI_TextAt(r.x, r.y + 52, TBody(14, COL_FG_DIM), "Talk to your team without leaving the game.");
	UI_Circle(sx - 14, mute.y + mute.h / 2, 5, VoiceLab_StateColor(vc.state));
	UI_TextBox(Rect(sx, mute.y, mute.x - sx, mute.h), st, HA_LEFT, VA_MIDDLE, state);
	VoiceSettings_DrawQuick(mute, VC_T_MUTE);
	VoiceSettings_DrawQuick(deaf, VC_T_DEAFEN);
}

// How you talk: a tile for each way across r, the one picked lit.
static void VoiceSettings_DrawModes(qwl_rect_t r, const char *key)
{
	const vs_cell_t modes[VS_PICKS] = {
		{ vc_mode_labels[QWL_VOICE_PTT], key ? va("Heard while you hold %s.", key) : "Heard while you hold a key.", "icon-push-to-talk" },
		{ vc_mode_labels[QWL_VOICE_VAD], "Heard when you speak.", "icon-wave" },
		{ vc_mode_labels[QWL_VOICE_OPEN], "Heard all the time.", "icon-open-mic" },
	};
	VoiceSettings_DrawPick(r, modes, (int)bound(QWL_VOICE_PTT, qwl_voice_mode.integer, QWL_VOICE_OPEN), HIT_VC_MODE0);
}

// The mic's meter in bar: its level in segments, green while it's going out.
// In voice activity the threshold's line is on it (dragged: VC_S_VAD's
// slider), what's under it darker: the quiet.
static void VoiceSettings_DrawMeter(qwl_rect_t bar)
{
	qbool vad = qwl_voice_mode.integer == QWL_VOICE_VAD;
	qwl_rect_t in = Rect(bar.x + VS_METER_IN, bar.y + VS_METER_IN, bar.w - 2 * VS_METER_IN, bar.h - 2 * VS_METER_IN);
	float thr = qwl_voice_vad.value, sw = (in.w - (VS_SEGS - 1) * VS_SEG_GAP) / VS_SEGS;
	color_t lit = vc.transmitting ? COL_WIN : COL_FG_2;
	int i;

	UI_Card(bar, COL_WELL);
	for (i = 0; i < VS_SEGS; i++) {
		float u = (i + 0.5f) / VS_SEGS;
		qbool quiet = vad && u < thr;
		color_t c = u <= vc.mic_level ? (quiet ? COL_FG_FAINT : lit) : quiet ? COL_PILL : COL_GROOVE;
		UI_Fill(Rect(in.x + i * (sw + VS_SEG_GAP), in.y, sw, in.h), c);
	}
	if (vad) {
		qbool hot = UI_Hover() == HIT_VC_SLIDE0 + VC_S_VAD;
		float x = in.x + in.w * thr;
		UI_Fill(Rect(x - 1.5f, bar.y - 6, 3, bar.h + 12), COL_WHITE);
		UI_Circle(x, bar.y - 6, hot ? 9 : 7, COL_WHITE);
		vc_track[VC_S_VAD] = in;
		UI_Region(HIT_VC_SLIDE0 + VC_S_VAD, Rect(bar.x, bar.y - 16, bar.w, bar.h + 24));
	}
}

// What the meter says over its right end: whether you're heard, and if not, why.
static void VoiceSettings_DrawMeterState(qwl_rect_t r, const char *key)
{
	const char *txt = "QUIET";
	color_t c = COL_FG_DIM;

	if (!vc.mic_open) { txt = "WAITING FOR THE MIC"; c = COL_GOLD; }
	else if (vc.transmitting) { txt = "YOU'RE HEARD"; c = COL_WIN; }
	else if (qwl_voice_mute.integer || qwl_voice_deafen.integer) { txt = "MIC MUTED"; c = COL_LOSS; }
	else if (qwl_voice_mode.integer == QWL_VOICE_PTT) txt = key ? va("HOLD %s TO BE HEARD", key) : "NO PUSH-TO-TALK KEY YET";
	UI_TextBox(r, TLabel(9, c), HA_RIGHT, VA_MIDDLE, txt);
}

// YOUR MIC: how you talk, the meter and what it means, trying it, the clean-up, the quality.
static void VoiceSettings_DrawMic(qwl_rect_t card)
{
	static const char *const hint[3] = {
		"Only what you say while you hold your push-to-talk key goes out. Bind the key under IN A MATCH; hold the button below to try it.",
		"Drag the white line: anything under it stays quiet. Set it just above your room's noise, then talk - the bar turns green while you're heard.",
		"Everything your mic picks up goes out while you're in voice. Keep noise suppression on.",
	};
	qwl_rect_t in = VoiceSettings_Card(card, "YOUR MIC"), test;
	const char *key = VoiceLab_TalkKey();
	int mode = (int)bound(QWL_VOICE_PTT, qwl_voice_mode.integer, QWL_VOICE_OPEN);
	float y = in.y, half = (in.w - 12) / 2;

	VoiceSettings_Label(in.x, y, "HOW YOU TALK");
	VoiceSettings_DrawModes(Rect(in.x, y + VS_LABEL_H, in.w, VS_TILE_H), key);
	y += VS_LABEL_H + VS_TILE_H + 36;

	VoiceSettings_Label(in.x, y, "MIC LEVEL");
	VoiceSettings_DrawMeterState(Rect(in.x, y - 4, in.w, 15), key);
	VoiceSettings_DrawMeter(Rect(in.x, y + VS_LABEL_H + 4, in.w, VS_METER_H));
	y += VS_LABEL_H + 4 + VS_METER_H + 24;
	UI_Paragraph(in.x, y, TBody(13, COL_FG_DIM), in.w, 19, hint[mode]);
	y += 2 * 19 + 24;   // two lines' room whichever it is: what's under it stays put

	VoiceSettings_Label(in.x, y, "TRY IT");
	test = Rect(in.x, y + VS_LABEL_H, in.w, VS_ROW_H);
	if (mode == QWL_VOICE_PTT) {   // in push-to-talk the mic's only heard (and HEAR MYSELF only plays it) while held
		qwl_rect_t b = RCutRight(&test, 210, 12);
		VoiceLab_DrawTalkPlate(b);
		UI_TextBox(b, TS(F_DISPLAY, 15, 0.06f, COL_WHITE), HA_CENTER, VA_MIDDLE, vc.transmitting ? "TALKING" : "HOLD TO TALK");
	}
	VoiceSettings_DrawToggle(test, VC_T_HEARSELF);
	y += VS_LABEL_H + VS_ROW_H + 36;

	VoiceSettings_Label(in.x, y, "CLEAN-UP");
	VoiceSettings_DrawToggle(Rect(in.x, y + VS_LABEL_H, half, VS_ROW_H), VC_T_DENOISE);
	VoiceSettings_DrawToggle(Rect(in.x + half + 12, y + VS_LABEL_H, half, VS_ROW_H), VC_T_AGC);
	y += VS_LABEL_H + VS_ROW_H + 30;
	VoiceLab_DrawSlider(Rect(in.x, y, in.w, 50), VC_S_RATE);
	UI_Paragraph(in.x, y + 60, TBody(13, COL_FG_DIM), in.w, 19, "Higher sounds clearer and uses more of your upload.");
}

// Where who's talking goes: a small screen w wide at (x, y), the crosshair at
// its middle, the rows where they'd be; dragged there (VoiceLab_Mouse).
static void VoiceSettings_DrawSpot(float x, float y, float w)
{
	qwl_rect_t sc = Rect(x, y, w, w * CH / CW);
	color_t ink = UI_Hover() == HIT_VS_SPOT ? COL_ACCENT_HOT : COL_ACCENT;
	float cx = sc.x + sc.w / 2, cy = sc.y + sc.h / 2, rh;
	qwl_voice_spot_t at;
	int i;

	vs_screen = sc;
	UI_Card(sc, COL_WELL);
	if (!VoiceHud_Spot(&at)) {
		UI_TextBox(sc, TLabel(9, COL_FG_FAINT), HA_CENTER, VA_MIDDLE, "NOT SHOWN");
		return;
	}
	UI_Fill(Rect(cx - VS_SPOT_AIM, cy - 0.5f, 2 * VS_SPOT_AIM, 1), COL_FG_FAINT);
	UI_Fill(Rect(cx - 0.5f, cy - VS_SPOT_AIM, 1, 2 * VS_SPOT_AIM), COL_FG_FAINT);
	rh = at.h * sc.h / VOICE_HUD_ROWS;
	for (i = 0; i < VOICE_HUD_ROWS; i++)
		UI_Fill(Rect(sc.x + at.x * sc.w, sc.y + at.y * sc.h + i * rh, at.w * sc.w, rh - 1), ink);
	UI_Region(HIT_VS_SPOT, sc);
	UI_TextFit(sc.x, sc.y + sc.h + 8, TBody(12, COL_FG_DIM), sc.w, "Drag it where you want it.");
}

// ...its middle put under the pointer.
static void VoiceSettings_SpotTo(void)
{
	qwl_voice_spot_t at;
	if (vs_screen.w <= 0 || vs_screen.h <= 0 || !VoiceHud_Spot(&at)) return;
	QWL_Voice_HudMove((qwl_ui.mx - vs_screen.x) / vs_screen.w - at.w / 2, (qwl_ui.my - vs_screen.y) / vs_screen.h - at.h / 2);
}

// IN A MATCH: joining your team's by itself, who's talking over the game and where, the keys.
static void VoiceSettings_DrawMatch(qwl_rect_t card)
{
	qwl_rect_t in = VoiceSettings_Card(card, "IN A MATCH"), spot;
	float y = in.y;
	int i;

	VoiceSettings_DrawToggleAbout(Rect(in.x, y, in.w, VS_ABOUT_H), VC_T_AUTO,
	                              "Join your team's voice once everyone's ready in a team game. It stays through every map, and a minute after for the GGs.");
	y += VS_ABOUT_H + 10;
	VoiceSettings_DrawToggleAbout(Rect(in.x, y, in.w, VS_ABOUT_H), VC_T_HUD, "Show who's talking over the game while you play.");
	y += VS_ABOUT_H + 30;

	spot = RCutRight(&in, min(VS_SPOT_W, in.w * VS_SPOT_K), 20);
	VoiceSettings_Label(spot.x, y, "WHERE IT SHOWS");
	VoiceSettings_DrawSpot(spot.x, y + VS_LABEL_H, spot.w);
	VoiceSettings_Label(in.x, y, "KEYS");
	y += VS_LABEL_H;
	for (i = 0; i < VS_KEYS; i++, y += VS_ROW_H + 8) {
		qwl_rect_t row = Rect(in.x, y, in.w, VS_ROW_H);
		qwl_rect_t chip = Rect(row.x + row.w - VC_ROW_IN - VS_CHIP_W, row.y + VC_ROW_IN, VS_CHIP_W, row.h - 2 * VC_ROW_IN);
		qwl_text_t t = TBody(13, COL_FG);
		int k[2];
		M_FindKeysForCommand(vs_key_cmds[i], k);
		VoiceSettings_Well(row, -1);
		UI_TextFit(row.x + 16, row.y + row.h / 2 - UI_CapHeight(t) / 2, t, chip.x - row.x - 32 - VS_BIN_W, vs_key_labels[i]);
		UI_KeyChip(chip, HIT_VS_KEY0 + i, k[0], vs_binding == i);
		if (k[0] >= 0) UI_UnbindButton(Rect(chip.x - 4 - VS_BIN_W, chip.y, VS_BIN_W, chip.h), HIT_VS_UNBIND0 + i);   // the bin before it
	}
	if (vs_note[0]) UI_TextFit(in.x, y + 8, TBody(12, COL_GOLD), spot.x + spot.w - in.x, vs_note);   // (the card's whole width)
}

// DEVICES: what you talk into and its gain, what you hear on and its volume.
// Last on the page: the lists open over the rest.
static void VoiceSettings_DrawDevices(qwl_rect_t card)
{
	qwl_rect_t in = VoiceSettings_Card(card, "DEVICES"), box[2];
	float half = (in.w - 24) / 2;
	int c;

	for (c = 0; c < 2; c++) {
		float x = in.x + c * (half + 24);
		VoiceSettings_Label(x, in.y, c == 0 ? "MICROPHONE" : "PLAYS THROUGH");
		box[c] = Rect(x, in.y + VS_LABEL_H - 4, half, 38);
		VoiceLab_DrawSlider(Rect(x, in.y + VS_LABEL_H + 52, half, 50), c == 0 ? VC_S_GAIN : VC_S_VOL);
	}
	VoiceLab_DrawDevices(box);
}

void VoiceSettings_Draw(qwl_rect_t page)
{
	qwl_rect_t head = RCutTop(&page, VS_HEAD_H, 12), left = RCutLeft(&page, (page.w - VS_GAP) * 0.54f, VS_GAP), right = page;
	qwl_rect_t devs = RCutTop(&right, VS_DEVS_H, VS_GAP);
	float old;

	VoiceLab_Live();
	old = PushAlpha(HeaderIn(0, 0, 0.6f));
	VoiceSettings_DrawHead(head);
	VoiceSettings_DrawMic(left);
	PopAlpha(old);
	old = PushAlpha(HeaderIn(1, 0.05f, 0.6f));
	VoiceSettings_DrawMatch(right);
	VoiceSettings_DrawDevices(devs);   // last: its lists over the rest
	PopAlpha(old);
}

// What key is bound to ("" nothing, or not a key).
static const char *VoiceSettings_BoundTo(int key)
{
	return QWL_Host_Binding(key);
}

// The key row `row`'s command moved onto key (from the key it had), what the
// key held before said in the note.
static void VoiceSettings_Bind(int row, int key)
{
	const char *cmd = vs_key_cmds[row], *was = VoiceSettings_BoundTo(key);
	int k[2];

	vs_binding = -1;
	vs_note[0] = '\0';
	if (key < 0) return;   // (not a key: nothing to bind)
	if (was[0] && strcasecmp(was, cmd))
		snprintf(vs_note, sizeof(vs_note), "%s was \"%s\": now %s.", UI_Upper(Key_KeynumToString(key)), was, vs_key_labels[row]);
	M_FindKeysForCommand(cmd, k);
	if (k[0] >= 0 && k[0] != key) Key_Unbind(k[0]);
	Key_SetBinding(key, cmd);
}

static void VoiceSettings_Unbind(int row)
{
	int k[2];
	M_FindKeysForCommand(vs_key_cmds[row], k);
	if (k[0] >= 0) Key_Unbind(k[0]);
	vs_note[0] = '\0';
}

static void VoiceLab_SlideTo(int i)
{
	const vc_slider_t *s = VoiceLab_Slider(i);
	qwl_rect_t t = vc_track[i];
	float v = s->lo + (s->hi - s->lo) * Clamp01((qwl_ui.mx - t.x) / t.w);
	if (i == VC_S_GAIN || i == VC_S_RATE) v = floorf(v + 0.5f);
	else v = floorf(v * 100 + 0.5f) / 100;
	Cvar_SetValue(s->cvar, v);
}

static void VoiceLab_PeerVolumeAt(int slot)
{
	qwl_rect_t t = vc_ptrack[slot];
	QWL_Voice_PeerVolume(vc_puid[slot], MatchVoice_Volume((qwl_ui.mx - t.x) / t.w));
}

static const qwl_voice_peer_t *VoiceLab_Peer(int slot)
{
	return slot >= 0 && slot < vc.npeers ? &vc.peers[slot] : NULL;
}

static void VoiceLab_PickDevice(qbool capture, int i)
{
	cvar_t *cv = capture ? &qwl_voice_input : &qwl_voice_output;
	char *name = i <= 0 ? "" : vc_dev_names[capture ? 0 : 1][i];   // (not const: upstream's Cvar_Set takes a char *)
	if (QWL_Host_CvarSafe(name)) Cvar_Set(cv, name);   // (a device whose name would break the saved config: not kept)
}

qbool VoiceLab_Click(int id)
{
	const qwl_voice_peer_t *p;
	if (vs_eat_click) {   // the mouse button just taken as a key
		vs_eat_click = false;
		return true;
	}
	if (vs_binding >= 0) {   // a click while a key's wanted: never mind it (on its chip, that's all it does)
		qbool own = id == HIT_VS_KEY0 + vs_binding;
		vs_binding = -1;
		if (own) { Sound_Play(QWL_SND_TICK); return true; }
	}
	if (vc_in_open || vc_out_open) {   // an open list takes the click, wherever it lands
		qbool in = vc_in_open;
		int base = in ? HIT_VC_IN : HIT_VC_OUT, pick = id - base - 1;
		vc_in_open = vc_out_open = false;
		if (pick >= 0 && pick <= vc_ndevs[in ? 0 : 1]) VoiceLab_PickDevice(in, pick);   // past the last: the click outside
		Sound_Play(QWL_SND_TICK);
		return true;
	}
	if (id == HIT_VC_JOIN) {
		if (vc.state == QWL_VOICE_OFF || vc.state == QWL_VOICE_FAILED) QWL_Voice_JoinLab();
		else QWL_Voice_Leave();
	}
	else if (id >= HIT_VC_CH0 && id <= HIT_VC_CH_LAST) QWL_Voice_SetChannel(vc_channels[id - HIT_VC_CH0]);
	else if (id >= HIT_VC_MODE0 && id <= HIT_VC_MODE_LAST) Cvar_SetValue(&qwl_voice_mode, id - HIT_VC_MODE0);
	else if (id >= HIT_VC_SLIDE0 && id <= HIT_VC_SLIDE_LAST) { VoiceLab_SlideTo(id - HIT_VC_SLIDE0); return true; }
	else if (id >= HIT_VC_TOG0 && id <= HIT_VC_TOG_LAST) {
		int t = id - HIT_VC_TOG0;
		cvar_t *cv = VoiceLab_Toggle(t)->cvar;
		Cvar_SetValue(cv, !cv->integer);
		if (t == VC_T_MUTE || t == VC_T_DEAFEN) return true;   // those tick by themselves, from anywhere (qwl_voice.c)
	}
	else if (id == HIT_VC_IN) vc_in_open = true;
	else if (id == HIT_VC_OUT) vc_out_open = true;
	else if (id >= HIT_VC_PVOL0 && id <= HIT_VC_PVOL_LAST) { VoiceLab_PeerVolumeAt(id - HIT_VC_PVOL0); return true; }
	else if (id >= HIT_VC_PMUTE0 && id <= HIT_VC_PMUTE_LAST) {
		if ((p = VoiceLab_Peer(id - HIT_VC_PMUTE0)) != NULL) QWL_Voice_PeerMute(p->uid, !p->local_mute);
	}
	else if (id >= HIT_VC_SMUTE0 && id <= HIT_VC_SMUTE_LAST) {
		if ((p = VoiceLab_Peer(id - HIT_VC_SMUTE0)) != NULL) QWL_Voice_Admin(p->sid, QWL_VOICE_ADMIN_MUTE);
	}
	else if (id >= HIT_VC_KICK0 && id <= HIT_VC_KICK_LAST) {
		if ((p = VoiceLab_Peer(id - HIT_VC_KICK0)) != NULL) QWL_Voice_Admin(p->sid, QWL_VOICE_ADMIN_KICK);
	}
	else if (id >= HIT_VS_KEY0 && id <= HIT_VS_KEY_LAST) { vs_binding = id - HIT_VS_KEY0; vs_note[0] = '\0'; }
	else if (id >= HIT_VS_UNBIND0 && id <= HIT_VS_UNBIND_LAST) VoiceSettings_Unbind(id - HIT_VS_UNBIND0);
	else if (id == HIT_VC_TALK || id == HIT_VS_SPOT) return true;   // held, not clicked: VoiceLab_Mouse
	else return false;
	Sound_Play(QWL_SND_TICK);
	return true;
}

// sliders and who's talking's spot follow the pointer while the button's down; HOLD TO TALK talks while it
// is; a key's chip waiting takes the button pressed on it as its key
void VoiceLab_Mouse(const mouse_state_t *ms)
{
	int h = UI_Hover();
	if (ms->button_down >= 1) vs_eat_click = false;   // a new press: an older one's release is past
	if (vs_binding >= 0 && ms->button_down >= 1 && ms->button_down <= 8 && h == HIT_VS_KEY0 + vs_binding) {
		VoiceSettings_Bind(vs_binding, K_MOUSE1 + ms->button_down - 1);
		vs_eat_click = ms->button_down == 1;   // only the left one's release would be a click
		Sound_Play(QWL_SND_TICK);
	}
	vc_held = ms->buttons[1];
	if (!vc_held) return;
	if (h >= HIT_VC_SLIDE0 && h <= HIT_VC_SLIDE_LAST) VoiceLab_SlideTo(h - HIT_VC_SLIDE0);
	else if (h >= HIT_VC_PVOL0 && h <= HIT_VC_PVOL_LAST) VoiceLab_PeerVolumeAt(h - HIT_VC_PVOL0);
	else if (h == HIT_VS_SPOT) VoiceSettings_SpotTo();
}

qbool VoiceLab_Key(int key)
{
	if (vs_binding >= 0) {   // a key's wanted: this one (ESC: never mind)
		if (key != K_ESCAPE) VoiceSettings_Bind(vs_binding, key);
		vs_binding = -1;
		Sound_Play(QWL_SND_TICK);
		return true;
	}
	if (key == K_ESCAPE && (vc_in_open || vc_out_open)) {
		vc_in_open = vc_out_open = false;
		return true;
	}
	return false;
}

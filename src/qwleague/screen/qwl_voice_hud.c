/*
QWLeague screen — over the game: who's talking in voice; KTX's countdown.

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

KTX's countdown to a game drawn in place of its centre print (the engine
drops that: QWL_Host_CenterPrint), at the end. It lives here till a
CMakeLists.txt change is batched (known-debt: qwl_count_hud.c).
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

// ---------------------------------------------------------------------------
// KTX's countdown, over the crosshair, coming in in turn as it begins (the
// phase bands' move): ALL PLAYERS READY sliding in from the left, its check
// popping in, then MATCH STARTS IN after it, then the seconds dropping in
// from large in the accent; then holding still, each second as KTX says it
// landing with a small settle; the last three (the announcer's) each born at
// that size and swelling in place as it fades, room left over it for that,
// the words staying; the words go with the last. Over the game its colours
// are pre-darkened for the player's gamma, which the frame goes through
// after (as a replay's controls), so they come out as meant. qwl_mock
// countdown [seconds] runs a made-up one (dev), its sounds with it, over the
// game or the screen.

#define CH_TOP      0.25f    // the words' top: this far down the screen (the crosshair's at half)...
#define CH_READY_PX WP(13)   // ...ALL PLAYERS READY this size, its check as tall as its words and a half...
#define CH_CHECK    1.5f
#define CH_HEAD_PX  WP(28)   // ...MATCH STARTS IN this size, this far under it...
#define CH_LINE_GAP WP(16)
#define CH_NUM_GAP  WP(48)   // ...the seconds this far under that (room for the last three's swell)...
#define CH_PX       WP(96)   // ...this size
#define CH_IN_T     0.45f    // as it begins: each line of words in over this, from this far left...
#define CH_IN_SLIDE WP(120)
#define CH_HEAD_AT  0.14f    // ...MATCH STARTS IN this long after ALL PLAYERS READY...
#define CH_CHECK_AT 0.12f    // ...the check popping in this long in, over this...
#define CH_CHECK_T  0.3f
#define CH_NUM_AT   0.42f    // ...the seconds this long in, over this, from this much bigger
#define CH_NUM_T    0.4f
#define CH_NUM_FROM 0.7f
#define CH_LAND_T   0.18f    // a second lands over this, from this much bigger, from this opaque...
#define CH_LAND_X   0.08f
#define CH_LAND_A   0.6f
#define CH_SHOW     1.25     // a second shown at most this long after KTX said it (the next comes 1 s on: a countdown stopped, gone)
#define CH_LAST     3        // the last this many seconds swell (the announcer's)...
#define CH_PULSE_T  0.85f    // ...over this...
#define CH_PULSE_X  0.8f     // ...to this much bigger than they're born
#define CH_MOCK_FROM 15      // qwl_mock countdown: from this many seconds (as KTX counts ours)...
#define CH_MOCK_MAX 60       // ...at most this many

TRANSIENT static int    ch_left;        // the second showing (0: none), as CountHud_Think last found it...
TRANSIENT static double ch_heard;       // ...KTX's when it said it (QWL_Host_Countdown)...
TRANSIENT static double ch_t0;          // ...since when it shows (UI_Now)...
TRANSIENT static double ch_begun_t0;    // ...since when the countdown has (UI_Now: its entrance)
TRANSIENT static int    ch_mock_from;   // qwl_mock countdown: from this many seconds (0: none)...
TRANSIENT static double ch_mock_t0;     // ...since when (UI_Now)

// The made-up countdown's second now (0: none, or it's run out: it ends).
static int CountHud_MockNow(void)
{
	int n = ch_mock_from - (int)floor(UI_Now() - ch_mock_t0);
	if (n <= 0) ch_mock_from = 0;
	return max(n, 0);
}

void CountHud_Think(void)
{
	double at;
	int n, was = ch_left;
	if (ch_mock_from) {   // the made-up one: its seconds on its own clock, sounded as KTX's are
		n = CountHud_MockNow();
		if (n && n != ch_left) {
			ch_t0 = ch_mock_t0 + (ch_mock_from - n);
			Sound_CountdownSecond(n);
		}
	}
	else {
		n = QWL_Host_Countdown(&at);
		if (!n || curtime - at > CH_SHOW || cls.state != ca_active) n = 0;
		else if (at != ch_heard) {   // a second newly said: its clock from now
			ch_heard = at;
			ch_t0 = UI_Now();
		}
	}
	if (n && !was) ch_begun_t0 = UI_Now();
	ch_left = n;
}

qbool CountHud_Up(void)
{
	return ch_left > 0;
}

qbool CountHud_Mocked(void)
{
	return ch_mock_from && ch_left > 0;
}

qbool CountHud_Command(const char *name)
{
	int n = CH_MOCK_FROM;
	if (strcmp(name, "qwl_mock") || Cmd_Argc() < 2 || strcmp(Cmd_Argv(1), "countdown")) return false;
	if (Cmd_Argc() > 2) n = bound(1, atoi(Cmd_Argv(2)), CH_MOCK_MAX);   // (the player's console: clamped)
	ch_mock_from = n;
	ch_mock_t0 = UI_Now();
	ch_left = 0;
	Sound_CountdownStart();
	return true;
}

// Where the seconds go (their top), the words' top at y.
static float CountHud_NumberTop(float y)
{
	return y + UI_CapHeight(TLabel(CH_READY_PX, COL_WIN)) + CH_LINE_GAP + UI_CapHeight(TLabel(CH_HEAD_PX, COL_WHITE)) + CH_NUM_GAP;
}

// The words, their top at y, centred on cx, t seconds into the countdown:
// the check and ALL PLAYERS READY, MATCH STARTS IN under them, each line
// sliding in from the left in turn, the check popping in.
static void CountHud_Words(float cx, float y, float t)
{
	static const char ready[] = "ALL PLAYERS READY", head[] = "MATCH STARTS IN";
	qwl_text_t r = TLabel(CH_READY_PX, COL_WIN), h = TLabel(CH_HEAD_PX, COL_WHITE);
	float e1 = ArriveIn(t, 0, CH_IN_T), e2 = ArriveIn(t, CH_HEAD_AT, CH_IN_T), pop = EaseOutBack(Clamp01((t - CH_CHECK_AT) / CH_CHECK_T));
	float c, rw, hw, x, old;
	r.track = 0.34f;
	h.track = 0.22f;
	c = UI_CapHeight(r) * CH_CHECK;
	rw = c + UI_CapHeight(r) + UI_TextWidth(r, ready);   // (the check, a gap its words' height, the words)
	x = cx - rw / 2 - CH_IN_SLIDE * (1 - e1);
	old = PushAlpha(e1);
	if (pop > 0) UI_PicTint(RCentered(Rect(x + c / 2, y + UI_CapHeight(r) / 2, 0, 0), c * pop, c * pop), "icon-check", COL_WIN, 1.0f);
	Draw_ShadowText(x + c + UI_CapHeight(r), y, r, rw, ready);
	PopAlpha(old);
	y += UI_CapHeight(r) + CH_LINE_GAP;
	hw = UI_TextWidth(h, head);
	old = PushAlpha(e2);
	Draw_ShadowText(cx - hw / 2 - CH_IN_SLIDE * (1 - e2), y, h, hw + CH_HEAD_PX, head);
	PopAlpha(old);
}

void CountHud_Draw(void)
{
	int n = ch_left;
	qbool last = n <= CH_LAST;
	float t = (float)(UI_Now() - ch_begun_t0), k = Clamp01((float)(UI_Now() - ch_t0) / CH_PULSE_T);
	float land = Clamp01((float)(UI_Now() - ch_t0) / CH_LAND_T), in = Clamp01((t - CH_NUM_AT) / CH_NUM_T);
	float a = last ? 1 - k * k : 1, grow = last ? CH_PULSE_X * EaseOutCubic(k) : CH_LAND_X * (1 - EaseOutCubic(land));
	float cx = CW / 2, top, old, w, mid;
	qwl_text_t t0 = TS(F_DISPLAY, CH_PX, 0.0f, COL_ACCENT), num_t;
	const char *num;

	if (!n) return;
	num = va("%d", n);
	if (key_dest != key_menu) {   // over the game: its gamma comes after
		float g, c;
		QWL_Host_PlayerGamma(&g, &c);
		UI_SetGammaComp(g, c);
	}
	top = CountHud_NumberTop(CH * CH_TOP);
	if (in < 1) grow = CH_NUM_FROM * (1 - EaseOutBack(in));   // (the first: dropping in from large, settling)
	num_t = TS(F_DISPLAY, CH_PX * (1 + grow), 0.0f, COL_ACCENT);
	old = PushAlpha(in < 1 ? EaseOutCubic(in) : a * (last ? 1 : CH_LAND_A + (1 - CH_LAND_A) * land));
	mid = top + UI_CapHeight(t0) / 2;   // (its middle held as it grows)
	w = UI_TextWidth(num_t, num);
	if (in > 0 && a > 0) Draw_ShadowText(cx - w / 2, mid - UI_CapHeight(num_t) / 2, num_t, w + CH_PX, num);   // (faded: the words stay)
	PopAlpha(old);
	old = PushAlpha(n == 1 ? a : 1);   // (the words still till the last second goes with them)
	CountHud_Words(cx, CH * CH_TOP, t);
	PopAlpha(old);
	UI_SetGammaComp(0, 1);
}

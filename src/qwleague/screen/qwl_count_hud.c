/*
QWLeague screen — over the game: KTX's warmup and its countdown to a game,
each drawn in place of its centre print (the engine drops both on our
match's server only: QWL_Host_CenterPrint).

The warmup, up top (clear of the crosshair: it's played in): WARMUP, the
way to ready up (PRESS <the key bound to ready> TO READY UP, the console's
way small under it; no key bound, TYPE READY IN THE CONSOLE; YOU'RE READY
once you are; nothing for a spectator), then a pip a player, filled for
the ready, the count and the time left. qwl_mock warmup [ready] runs a
made-up one (dev).

The countdown, over the crosshair, coming in in turn as it begins (the
phase bands' move): ALL PLAYERS READY sliding in from the left, its check
popping in, then MATCH STARTS IN after it, then the seconds dropping in from
large in the accent; then holding still, each second as KTX says it landing
with a small settle; the last three (the announcer's) each born at that size
and swelling in place as it fades, room left over it for that, the words
staying; the words go with the last.
Over the game their colours are pre-darkened for the player's gamma, which the
frame goes through after (as a replay's controls), so they come out as meant.
qwl_mock countdown [seconds] runs a made-up one (dev), its sounds with it,
over the game or the screen. Drawn from qwl_screen.c's overlay hook (and over
the screen while mocked).
*/

#include "qwl_menu.h"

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

#define WH_TOP      0.11f    // the warmup's top: this far down the screen...
#define WH_KICK_PX  WP(13)   // ...WARMUP this size...
#define WH_SAY_GAP  WP(14)   // ...the way to ready up this far under it, this size...
#define WH_SAY_PX   WP(30)
#define WH_WORD_GAP 0.45f    // ...its words this far from the key's cap (of their height), the cap this much taller...
#define WH_KEY_K    1.35f
#define WH_OR_GAP   WP(12)   // ...the console's way this far under, this size...
#define WH_OR_PX    WP(13)
#define WH_ROW_GAP  WP(18)   // ...the count and the clock this far under the rest, this size, the clock's figure this size...
#define WH_ROW_PX   WP(15)
#define WH_CLOCK_PX WP(24)
#define WH_PIP      WP(13)   // ...a pip a player, this big, this far apart...
#define WH_PIP_GAP  WP(6)
#define WH_PIPS_MAX 16       // ...this many at most (more: the count alone)
#define WH_SHOW     1.5      // a warmup shown at most this long after KTX said it (it says it each second)
#define WH_IN_T     0.45f    // coming in over this
#define WH_MOCK_SECS 300     // qwl_mock warmup: from this many seconds...
#define WH_MOCK_OF  4        // ...of this many players, half ready (and you, said `ready`)

typedef enum { YOU_WATCHING, YOU_NOT_READY, YOU_READY } warm_you_t;   // you, in the warmup

TRANSIENT static int    ch_left;        // the second showing (0: none), as CountHud_Think last found it...
TRANSIENT static double ch_heard;       // ...KTX's when it said it (QWL_Host_Countdown)...
TRANSIENT static double ch_t0;          // ...since when it shows (UI_Now)...
TRANSIENT static double ch_begun_t0;    // ...since when the countdown has (UI_Now: its entrance)
TRANSIENT static int    ch_mock_from;   // qwl_mock countdown: from this many seconds (0: none)...
TRANSIENT static double ch_mock_t0;     // ...since when (UI_Now)
TRANSIENT static qwl_warmup_t wh;       // the warmup showing (total 0: none), as CountHud_Think last found it...
TRANSIENT static double wh_t0;          // ...since when it shows (UI_Now: its entrance)
TRANSIENT static qbool  wh_mock;        // qwl_mock warmup: runs...
TRANSIENT static qbool  wh_mock_ready;  // ...you in it ready...
TRANSIENT static double wh_mock_t0;     // ...since when (UI_Now)

// The made-up countdown's second now (0: none, or it's run out: it ends).
static int CountHud_MockNow(void)
{
	int n = ch_mock_from - (int)floor(UI_Now() - ch_mock_t0);
	if (n <= 0) ch_mock_from = 0;
	return max(n, 0);
}

// The warmup showing now: the made-up one, else KTX's as last said (not
// for long: it says it each second), and none once the countdown's begun.
static void WarmHud_Think(void)
{
	qwl_warmup_t w = { 0, 0, 0 };
	double at;
	qbool was = wh.total > 0;
	if (wh_mock) {
		w.total = WH_MOCK_OF;
		w.ready = WH_MOCK_OF / 2 + wh_mock_ready;
		w.secs = WH_MOCK_SECS - (int)(UI_Now() - wh_mock_t0);
		if (w.secs <= 0) {   // (run out: gone)
			wh_mock = false;
			w.total = 0;
		}
	}
	else if (!QWL_Host_Warmup(&w, &at) || curtime - at > WH_SHOW || cls.state != ca_active) w.total = 0;
	if (ch_left) w.total = 0;   // (the countdown in its place)
	if (w.total && !was) wh_t0 = UI_Now();
	wh = w;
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
	WarmHud_Think();
}

qbool CountHud_Up(void)
{
	return ch_left > 0 || wh.total > 0;
}

qbool CountHud_Mocked(void)
{
	return (ch_mock_from && ch_left > 0) || (wh_mock && wh.total > 0);
}

qbool CountHud_Command(const char *name)
{
	int n = CH_MOCK_FROM;
	if (strcmp(name, "qwl_mock") || Cmd_Argc() < 2) return false;
	if (!strcmp(Cmd_Argv(1), "warmup")) {
		wh_mock = true;
		wh_mock_ready = Cmd_Argc() > 2 && !strcmp(Cmd_Argv(2), "ready");
		wh_mock_t0 = UI_Now();
		ch_mock_from = ch_left = 0;
		return true;
	}
	if (strcmp(Cmd_Argv(1), "countdown")) return false;
	wh_mock = false;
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

// The countdown's seconds and its words.
static void CountHud_Seconds(void)
{
	int n = ch_left;
	qbool last = n <= CH_LAST;
	float t = (float)(UI_Now() - ch_begun_t0), k = Clamp01((float)(UI_Now() - ch_t0) / CH_PULSE_T);
	float land = Clamp01((float)(UI_Now() - ch_t0) / CH_LAND_T), in = Clamp01((t - CH_NUM_AT) / CH_NUM_T);
	float a = last ? 1 - k * k : 1, grow = last ? CH_PULSE_X * EaseOutCubic(k) : CH_LAND_X * (1 - EaseOutCubic(land));
	float cx = CW / 2, top, old, w, mid;
	qwl_text_t t0 = TS(F_DISPLAY, CH_PX, 0.0f, COL_ACCENT), num_t;
	const char *num;

	num = va("%d", n);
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
}

// ---------------------------------------------------------------------------
// the warmup

static warm_you_t WarmHud_You(void)
{
	if (wh_mock) return wh_mock_ready ? YOU_READY : YOU_NOT_READY;
	if (cl.spectator) return YOU_WATCHING;
	return QWL_Host_Ready(cl.playernum) ? YOU_READY : YOU_NOT_READY;
}

// YOU'RE READY, its check before it, centred on cx, its top at y.
static void WarmHud_Ready(float cx, float y)
{
	static const char said[] = "YOU'RE READY";
	qwl_text_t t = TLabel(WH_SAY_PX, COL_WIN);
	float cap = UI_CapHeight(t), c = cap * CH_CHECK, w, x;
	w = c + cap * WH_WORD_GAP + UI_TextWidth(t, said);
	x = cx - w / 2;
	UI_PicTint(Rect(x, y + cap / 2 - c / 2, c, c), "icon-check", COL_WIN, 1.0f);
	Draw_ShadowText(x + c + cap * WH_WORD_GAP, y, t, w + WH_SAY_PX, said);
}

// "or type ready in the console", small, centred on cx, its top at y: the
// command itself white.
static void WarmHud_Or(float cx, float y)
{
	static const char *const part[3] = { "or type ", "ready", " in the console" };
	qwl_text_t t = TBody(WH_OR_PX, COL_FG_2), cmd = TBody(WH_OR_PX, COL_WHITE);
	float w = UI_TextWidth(t, part[0]) + UI_TextWidth(cmd, part[1]) + UI_TextWidth(t, part[2]), x = cx - w / 2;
	x += Draw_ShadowText(x, y, t, w, part[0]);
	x += Draw_ShadowText(x, y, cmd, w, part[1]);
	Draw_ShadowText(x, y, t, w, part[2]);
}

// The way to ready up, centred on cx, its top at y: PRESS <key> TO READY UP,
// the console's way small under it; no key bound to ready, TYPE READY IN THE
// CONSOLE; once you are, YOU'RE READY. Where what's under it goes.
static float WarmHud_Say(float cx, float y, warm_you_t you)
{
	qwl_text_t t = TLabel(WH_SAY_PX, COL_WHITE);
	int key = QWL_Host_KeyFor("ready", NULL);
	float cap = UI_CapHeight(t), kh = cap * WH_KEY_K, gap = cap * WH_WORD_GAP, w, x;
	const char *before = key >= 0 ? "PRESS" : "TYPE", *after = key >= 0 ? "TO READY UP" : "IN THE CONSOLE";
	char name[32];
	if (you == YOU_READY) {
		WarmHud_Ready(cx, y);
		return y + cap;
	}
	strlcpy(name, key >= 0 ? UI_Upper(Key_KeynumToString(key)) : "READY", sizeof(name));
	w = UI_TextWidth(t, before) + gap + UI_KeycapWidth(kh, name, NULL) + gap + UI_TextWidth(t, after);
	x = cx - w / 2;
	x += Draw_ShadowText(x, y, t, w, before) + gap;
	x += UI_Keycap(x, y + cap / 2, kh, name, NULL) + gap;
	Draw_ShadowText(x, y, t, w, after);
	y += cap + (kh - cap) / 2;   // (the cap reaches under the words)
	if (key < 0) return y;
	WarmHud_Or(cx, y + WH_OR_GAP);
	return y + WH_OR_GAP + UI_CapHeight(TBody(WH_OR_PX, COL_FG_2));
}

// A pip a player (filled for the ready), the count, STARTS IN and the time
// left in the accent, in a row centred on cx, its top at y.
static void WarmHud_Row(float cx, float y)
{
	qwl_text_t t = TLabel(WH_ROW_PX, COL_FG_2), fig = TS(F_DISPLAY, WH_CLOCK_PX, 0.0f, COL_ACCENT);
	int pips = wh.total <= WH_PIPS_MAX ? wh.total : 0, i;
	float mid = y + UI_CapHeight(fig) / 2, ty, pw, w, x;
	char count[32], clock[16];
	t.track = 0.2f;
	ty = mid - UI_CapHeight(t) / 2;
	snprintf(count, sizeof(count), "%d / %d READY", wh.ready, wh.total);
	snprintf(clock, sizeof(clock), "%d:%02d", wh.secs / 60, wh.secs % 60);
	pw = pips ? pips * WH_PIP + (pips - 1) * WH_PIP_GAP + WH_ROW_GAP : 0;
	w = pw + UI_TextWidth(t, count) + 2 * WH_ROW_GAP + UI_TextWidth(t, "STARTS IN") + WH_PIP_GAP + UI_TextWidth(fig, clock);
	x = cx - w / 2;
	for (i = 0; i < pips; i++, x += WH_PIP + WH_PIP_GAP) {
		qbool on = i < wh.ready;
		UI_PicTint(Rect(x, mid - WH_PIP / 2, WH_PIP, WH_PIP), on ? "diamond" : "diamond-ring", on ? COL_WIN : COL_FG_2, 1.0f);
	}
	if (pips) x += WH_ROW_GAP - WH_PIP_GAP;
	x += Draw_ShadowText(x, ty, t, w, count) + 2 * WH_ROW_GAP;
	x += Draw_ShadowText(x, ty, t, w, "STARTS IN") + WH_PIP_GAP;
	Draw_ShadowText(x, mid - UI_CapHeight(fig) / 2, fig, w, clock);
}

static void WarmHud_Draw(void)
{
	qwl_text_t k = TLabel(WH_KICK_PX, COL_ACCENT);
	float y = CH * WH_TOP, cx = CW / 2, w, old;
	warm_you_t you = WarmHud_You();
	k.track = 0.34f;
	old = PushAlpha(ArriveIn((float)(UI_Now() - wh_t0), 0, WH_IN_T));
	w = UI_TextWidth(k, "WARMUP");
	Draw_ShadowText(cx - w / 2, y, k, w + WH_KICK_PX, "WARMUP");
	y += UI_CapHeight(k) + WH_SAY_GAP;
	if (you != YOU_WATCHING) y = WarmHud_Say(cx, y, you) + WH_ROW_GAP;
	WarmHud_Row(cx, y);
	PopAlpha(old);
}

void CountHud_Draw(void)
{
	if (!ch_left && !wh.total) return;
	if (key_dest != key_menu) {   // over the game: its gamma comes after
		float g, c;
		QWL_Host_PlayerGamma(&g, &c);
		UI_SetGammaComp(g, c);
	}
	if (ch_left) CountHud_Seconds();
	else WarmHud_Draw();
	UI_SetGammaComp(0, 1);
}

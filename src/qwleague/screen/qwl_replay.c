/*
QWLeague screen — REPLAY: the controls over a clip / map replay, and CLIP:
a range of a map's replay marked on its timeline and saved as a clip.
*/

#include "qwl_menu.h"
#include "qwl_clip.h"

static const float rp_speeds[] = { 0.25f, 0.5f, 1, 2, 4 };
static const char *const rp_speed_labels[] = { ".25X", ".5X", "1X", "2X", "4X" };
#define RP_SPEEDS  ((int)(sizeof(rp_speeds) / sizeof(rp_speeds[0])))   // the speeds offered...
#define RP_NORMAL  2                                                   // ...the one at its own pace (1X)
#define RP_KEY_H     20      // a keycap this tall; the keys along the foot this far apart, this strong
#define RP_KEYS_GAP  22
#define RP_KEYS_A    0.75f
#define RP_CUT_BACK  10      // a clip marked at the playhead starts this many seconds back from it
#define RP_CUT_MIN   1       // ...lasts this long at least (the server's)
#define RP_CUT_GUARD 0.5f    // ...and ends this far before the replay does at most (the demo pauses there)
#define RP_CARD_W    440     // the save card's size
#define RP_CARD_H    318
#define RP_CARD_IN   0.18f   // ...its entrance, seconds
typedef char rp_speeds_said[sizeof(rp_speed_labels) / sizeof(rp_speed_labels[0]) == sizeof(rp_speeds) / sizeof(rp_speeds[0]) ? 1 : -1];   // a label each

enum {
	HIT_RP_TRACK = QWL_HITS_REPLAY, HIT_RP_BACK, HIT_RP_PLAY, HIT_RP_FWD, HIT_RP_POV, HIT_RP_PREV, HIT_RP_NEXT,
	HIT_RP_PLAYER0, HIT_RP_PLAYER_LAST = HIT_RP_PLAYER0 + MAX_CLIENTS - 1,
	HIT_RP_SPEED0, HIT_RP_SPEED_LAST = HIT_RP_SPEED0 + RP_SPEEDS - 1, HIT_RP_AGAIN, HIT_RP_LEAVE, HIT_RP_HIDE, HIT_RP_SHOW,
	HIT_RP_CLIP, HIT_RP_IN, HIT_RP_OUT, HIT_RP_CUTSAVE, HIT_RP_CUTX,   // CLIP: its button, the range's handles, its bar...
	HIT_RP_CARD, HIT_RP_TITLE, HIT_RP_PUBLIC, HIT_RP_OVERLAY, HIT_RP_PREVIEW, HIT_RP_CANCEL, HIT_RP_SAVE, HIT_RP_DONE   // ...the save card
};

// ---------------------------------------------------------------------------
// The demo plays under the screen; the screen is its controls: a title up
// top, and along the foot a scrubbable timeline, play / pause, skips, the
// speed, and whose eyes we watch through. They fade out while it plays and
// the pointer rests, and come back on any move. The end holds the last frame
// and offers it again.

TRANSIENT static double rp_input_t = 0;     // last pointer move / key (UI_Now): the controls show
TRANSIENT float  rp_vis = 1;         // their eased opacity
TRANSIENT static float  rp_last_mx = -1, rp_last_my = -1;
TRANSIENT static qbool  rp_hidden = false;  // H: the viewer hid them
TRANSIENT static qbool  rp_pick = false;    // the player list is open
TRANSIENT static float  rp_scrub = -1;      // seconds under the pointer on the timeline (-1 = not over it)
TRANSIENT static qwl_rect_t rp_track;       // where the timeline was drawn (clicks map onto it)
TRANSIENT static double rp_hidden_t = -10;  // when they were hidden (UI_Now; the show tab is bright a while after)
TRANSIENT static float  rp_resume = 1;      // the speed paused from (play goes back to it)
TRANSIENT static qbool  rp_held = false;    // the left button is down (the screen takes its events before keydown has it)

// CLIP: a range of the replay marked (a map's: seconds on its clock), and the
// card that saves it — titled, public or not, the scoreboard over it or not —
// to the account's clips, through whoever is watched as it's saved.
TRANSIENT static qbool    rp_cut = false;       // a range is being marked...
TRANSIENT static int      rp_cut_match;         // ...on this match's replay
TRANSIENT static float    rp_in, rp_out;        // ...from, to: seconds into the replay
TRANSIENT static int      rp_grip;              // a handle held (HIT_RP_IN / HIT_RP_OUT), 0 none
TRANSIENT static qbool    rp_card = false;      // the save card is up...
TRANSIENT static double   rp_card_t;            // ...since (UI_Now: its entrance)
TRANSIENT static qbool    rp_public = true, rp_overlay = true;   // ...its switches
TRANSIENT static qbool    rp_preview = false;   // ...its PREVIEW is playing the range: paused at its end
TRANSIENT static const char *rp_card_err;       // ...what's wrong with it before it's sent (NULL: nothing)
TRANSIENT static CEditBox rp_title;             // ...its title

static void Replay_Wake(void) { rp_input_t = UI_Now(); }

// A replay's length in seconds.
static float Replay_Len(const qwl_clip_play_t *ps)
{
	return ps->length > 0 ? ps->length : (float)max(1, ps->clip.end_s - ps->clip.start_s);
}

// ---------------------------------------------------------------------------
// CLIP

// A replay a clip can be cut from: a whole map's, signed in (a saved clip is
// one already; it's saved against its match).
static qbool Cut_Can(const qwl_clip_play_t *ps)
{
	return ps->clip.id == 0 && ps->clip.match_id > 0 && QWL_API_SignedIn();
}

// The range set to [in, out], kept in the replay and at least RP_CUT_MIN long
// (the out first: the in gives way).
static void Cut_Set(float in, float out, float len)
{
	float end = max((float)RP_CUT_MIN, len - RP_CUT_GUARD);
	rp_out = bound((float)RP_CUT_MIN, out, end);
	rp_in = bound(0.0f, in, rp_out - RP_CUT_MIN);
}

// The range's in / out at t: the other end kept unless that would turn it
// inside out (then RP_CUT_BACK from it).
static void Cut_MarkIn(float t, float len)
{
	Cut_Set(t, t > rp_out - RP_CUT_MIN ? t + RP_CUT_BACK : rp_out, len);
	Sound_Play(QWL_SND_TICK);
}

static void Cut_MarkOut(float t, float len)
{
	Cut_Set(t < rp_in + RP_CUT_MIN ? t - RP_CUT_BACK : rp_in, t, len);
	Sound_Play(QWL_SND_TICK);
}

// Marking begun at t: the RP_CUT_BACK seconds up to it (the moment just seen),
// or the first ones at the very start.
static void Cut_Open(const qwl_clip_play_t *ps, float t)
{
	float len = Replay_Len(ps);
	rp_cut = true;
	rp_cut_match = ps->clip.match_id;
	rp_card = rp_preview = false;
	rp_grip = 0;
	if (t >= RP_CUT_MIN) Cut_Set(t - RP_CUT_BACK, t, len);
	else Cut_Set(0, RP_CUT_BACK, len);
	Sound_Play(QWL_SND_CONFIRM);
}

static void Cut_Close(void)
{
	rp_cut = rp_card = rp_preview = false;
	rp_grip = 0;
	QWL_API_ClipSaveClear();
}

// ...the viewer stopping it.
static void Cut_Stop(void)
{
	Cut_Close();
	Sound_Play(QWL_SND_BACK);
}

// Whose eyes the clip is seen through, as the server knows them: the name the
// demo spells, folded to plain ASCII (Q_normalizetext, the server's table).
static void Cut_Pov(const qwl_clip_play_t *ps, char *dst, size_t n)
{
	int cur = QWL_Clip_Following();
	strlcpy(dst, cur >= 0 && cl.players[cur].name[0] ? cl.players[cur].name : ps->clip.perspective, n);
	Q_normalizetext(dst);
}

// The save card up, its title made from the map and whose eyes ("dm3 - Player").
static void Card_Open(const qwl_clip_play_t *ps)
{
	char pov[MAX_SCOREBOARDNAME];
	Cut_Pov(ps, pov, sizeof(pov));
	CEditBox_Init(&rp_title, QWL_CLIP_TITLE, QWL_CLIP_TITLE);
	strlcpy(rp_title.text, va("%s - %s", ps->clip.map, pov), QWL_CLIP_TITLE + 1);
	rp_title.pos = (unsigned int)strlen(rp_title.text);
	rp_card = true;
	rp_card_t = UI_Now();
	rp_card_err = NULL;
	QWL_API_ClipSaveClear();
	Sound_Play(QWL_SND_CONFIRM);
}

static void Card_Close(void)
{
	rp_card = rp_preview = false;
	QWL_API_ClipSaveClear();
	Sound_Play(QWL_SND_BACK);
}

// The range sent, in whole seconds on the match's clock (as the web's are).
static void Card_Save(const qwl_clip_play_t *ps)
{
	qwl_clip_new_t c;
	char pov[MAX_SCOREBOARDNAME];
	if (QWL_API_ClipSaved().state == QWL_CLIPSAVE_BUSY) return;
	Cut_Pov(ps, pov, sizeof(pov));
	memset(&c, 0, sizeof(c));
	c.match_id = ps->clip.match_id;
	c.start_s = ps->clip.start_s + (int)floorf(rp_in);
	c.end_s = min(ps->clip.start_s + (int)ceilf(rp_out), ps->clip.end_s);
	c.perspective = pov;
	c.title = rp_title.text;
	c.is_public = rp_public;
	c.overlay = rp_overlay;
	rp_card_err = NULL;
	if (QWL_API_ClipSave(&c)) Sound_Play(QWL_SND_CONFIRM);
	else {
		rp_card_err = pov[0] ? "Give the clip a title, 80 characters at most." : "Pick whose eyes to watch it through.";
		Sound_Play(QWL_SND_BACK);
	}
}

// PREVIEW: the range from its start, paused at its end (Draw_Replay).
static void Card_Preview(void)
{
	QWL_Clip_Seek(rp_in);
	QWL_Clip_SetSpeed(1);
	rp_preview = true;
}

// Keys while the save card is up: the title has them, ENTER saves (saved:
// closes it, and the marking with it), ESC puts it away (the range kept).
static void Card_Key(const qwl_clip_play_t *ps, int key, wchar unichar)
{
	qwl_clipsave_state_t st = QWL_API_ClipSaved().state;
	if (key == K_ESCAPE) Card_Close();
	else if (key == K_ENTER || key == KP_ENTER) {
		if (st == QWL_CLIPSAVE_SAVED) Cut_Close();
		else Card_Save(ps);
	}
	else if (st != QWL_CLIPSAVE_SAVED && st != QWL_CLIPSAVE_BUSY) {   // (on its way: as it was sent)
		CEditBox_Key(&rp_title, key, unichar);
		rp_card_err = NULL;
	}
}

// Keys while a range is marked: I / O set its ends at the playhead, ENTER
// opens the card, C or ESC stop marking. True when used.
static qbool Cut_Key(const qwl_clip_play_t *ps, int key)
{
	float t = ps->clip_time;
	switch (key) {
		case 'i': Cut_MarkIn(t, Replay_Len(ps)); return true;
		case 'o': Cut_MarkOut(t, Replay_Len(ps)); return true;
		case K_ENTER: case KP_ENTER: Card_Open(ps); return true;
		case 'c': case K_ESCAPE: Cut_Stop(); return true;
		default: return false;
	}
}

// ---------------------------------------------------------------------------
// the controls

static void Replay_Hide(qbool hide)
{
	rp_hidden = hide;
	rp_pick = false;
	rp_hidden_t = UI_Now();
	Replay_Wake();
	Sound_Play(QWL_SND_TICK);
}

static int Replay_Players(int *slots)
{
	int i, n = 0;
	for (i = 0; i < MAX_CLIENTS; i++) if (cl.players[i].name[0] && !cl.players[i].spectator) slots[n++] = i;
	return n;
}

static void Replay_Cycle(int dir)
{
	int slots[MAX_CLIENTS], n = Replay_Players(slots), cur = QWL_Clip_Following(), i, k = 0;
	if (!n) return;
	for (i = 0; i < n; i++) if (slots[i] == cur) k = i;
	QWL_Clip_Follow(slots[(k + dir + n) % n]);
	Sound_Play(QWL_SND_TICK);
}

static void Replay_SpeedStep(int dir)
{
	qwl_clip_play_t ps = QWL_Clip_Status();
	int i, k = RP_NORMAL;
	float cur = ps.speed > 0 ? ps.speed : 1;
	for (i = 0; i < RP_SPEEDS; i++) if (fabs(rp_speeds[i] - cur) < 0.01f) k = i;
	QWL_Clip_SetSpeed(rp_speeds[bound(0, k + dir, RP_SPEEDS - 1)]);
}

static void Replay_Leave(void)
{
	QWL_Host_ShowScores(false);
	rp_pick = false;
	Cut_Close();
	QWL_Clip_Cancel();
	Sound_Play(QWL_SND_BACK);
}

static void Replay_Toggle(void)
{
	qwl_clip_play_t ps = QWL_Clip_Status();
	if (ps.speed > 0 && !ps.ended) { rp_resume = ps.speed; QWL_Clip_SetSpeed(0); }
	else QWL_Clip_SetSpeed(ps.ended ? 1 : rp_resume);
}

// Keys over a replay. True when used.
qbool Replay_Key(int key, wchar unichar)
{
	qwl_clip_play_t ps = QWL_Clip_Status();
	Replay_Wake();
	if (rp_card) {
		Card_Key(&ps, key, unichar);
		return true;
	}
	rp_preview = false;
	if (rp_cut && Cut_Key(&ps, key)) return true;
	if (key == 'c' && Cut_Can(&ps)) {
		Cut_Open(&ps, ps.clip_time);
		return true;
	}
	switch (key) {
		case K_ESCAPE:
			if (rp_pick) rp_pick = false;
			else Replay_Leave();
			return true;
		case K_SPACE: Replay_Cycle(keydown[K_SHIFT] ? -1 : 1); return true;   // the next player's eyes (pause is the play button)
		case K_LEFTARROW: case 'j':  QWL_Clip_Seek(ps.clip_time - (key == 'j' ? 10 : 5)); return true;
		case K_RIGHTARROW: case 'l': QWL_Clip_Seek(ps.clip_time + (key == 'l' ? 10 : 5)); return true;
		case K_UPARROW: Replay_SpeedStep(1); return true;
		case K_DOWNARROW: Replay_SpeedStep(-1); return true;
		case K_TAB: return true;   // held: the scoreboard (Draw_Replay)
		case 'r': QWL_Clip_Seek(0); if (ps.speed == 0) QWL_Clip_SetSpeed(1); return true;
		case 'h': Replay_Hide(!rp_hidden); return true;
		case K_HOME: QWL_Clip_Seek(0); return true;
		default:
			if (key >= '1' && key <= '8') {
				int slots[MAX_CLIENTS], n = Replay_Players(slots);
				if (key - '1' < n) QWL_Clip_Follow(slots[key - '1']);
				return true;
			}
			return false;
	}
}

// A round control: disc on hover, the icon in the middle.
static void Draw_RpButton(int id, float cx, float cy, float r, const char *icon, qbool big)
{
	float k = UI_HoverK(id);
	if (big) {
		UI_Pic(Rect(cx - r * 2.4f, cy - r * 1.6f, r * 4.8f, r * 3.2f), "glow-accent", 0.25f + 0.3f * k);
		UI_Circle(cx, cy, r * (1 + 0.06f * k), COL_ACCENT);
	}
	else UI_Circle(cx, cy, r, QWL_RGB(HEX_WHITE, (int)(18 + 30 * k)));
	UI_PicTint(Rect(cx - r * 0.5f, cy - r * 0.5f, r, r), icon, big || k > 0.5f ? COL_WHITE : COL_FG, 1.0f);
	UI_Region(id, Rect(cx - r - 4, cy - r - 4, 2 * r + 8, 2 * r + 8));
}

// A round cross on cx, cy (r its disc's radius): a disc under the pointer
// (Draw_Cross's plate is baked: the gamma compensation can't shade it).
static void Draw_RpCross(int id, float cx, float cy, float r)
{
	float k = UI_HoverK(id), d = r * 0.36f;
	color_t c = k > 0.5f ? COL_WHITE : COL_FG;
	UI_Circle(cx, cy, r, QWL_RGB(HEX_WHITE, (int)(30 * k)));
	UI_Line(cx - d, cy - d, cx + d, cy + d, 1.6f, c);
	UI_Line(cx - d, cy + d, cx + d, cy - d, 1.6f, c);
	UI_Region(id, Rect(cx - r - 3, cy - r - 3, 2 * r + 6, 2 * r + 6));
}

// A replay button: tinted white glass (dark, or the accent), so the gamma
// compensation can shade it like everything else over a replay (UI_Button's
// baked plates can't be).
static void Draw_RpPill(int id, qwl_rect_t r, const char *label, qbool primary)
{
	float k = UI_HoverK(id);
	qwl_text_t t = TLabel(r.h * 0.3f, COL_WHITE);
	t.track = 0.2f;
	UI_NineSliceTint(r, r.h * 0.25f, "rr-white", primary ? (k > 0.5f ? COL_ACCENT_HOT : COL_ACCENT) : COL_KEY, 0.95f);
	if (!primary) {
		UI_NineSliceTint(r, r.h * 0.25f, "rr-white", COL_KEY_HOT, 0.95f * k);   // lighter under the pointer
		UI_NineSliceTint(r, r.h * 0.25f, "rim-white", COL_WHITE, 0.10f + 0.12f * k);
	}
	UI_TextBox(r, t, HA_CENTER, VA_MIDDLE, label);
	UI_Region(id, r);
}

// Loading: a quiet card over whatever the engine shows while the demo opens.
static void Draw_RpLoading(const qwl_clip_play_t *ps)
{
	qwl_rect_t c = RCentered(Rect(0, 0, CW, CH), 380, 120), bar = Rect(c.x + 28, c.y + 84, c.w - 56, 4);
	qwl_text_t k = TLabel(9, COL_ACCENT);
	UI_Fill(Rect(0, 0, CW, CH), QWL_RGB(QWL_HEX_SHADE, 235));
	UI_NineSlice(c, 14, "rr-surface-grad", 1.0f);
	UI_NineSlice(c, 14, "rim-accent", 0.5f);
	k.track = 0.35f;
	UI_TextAt(c.x + 28, c.y + 24, k, cls.demoseeking ? "SEEKING" : "LOADING REPLAY");
	UI_TextFit(c.x + 28, c.y + 44, THead(18, COL_WHITE), c.w - 56, ps->clip.title);
	UI_NineSlice(bar, 2, "rr-bg", 1.0f);
	UI_ProgressSweep(bar, 2);
}

// Hidden by the viewer (v: how much of the controls still shows): a tab at
// the foot says how to bring them back — bright for a moment after hiding or
// a move, then a quiet ghost.
static void Draw_RpShowTab(float v)
{
	qwl_text_t tt = TLabel(8.5f, COL_WHITE);
	float k = UI_HoverK(HIT_RP_SHOW), fresh = (float)max(0.0, 1 - (UI_Now() - max(rp_hidden_t, rp_input_t) - 2.5) / 0.8);
	float a = (1 - v) * max(0.3f + 0.7f * Clamp01(fresh), k), w, x, o;
	qwl_rect_t pill;
	tt.track = 0.3f;
	w = 18 + 14 + UI_TextWidth(tt, "CONTROLS") + 12 + 22 + 12;
	pill = Rect(CW / 2 - w / 2, CH - 46 + 4 * (1 - a), w, 32);
	o = PushAlpha(a);
	UI_PicTint(Rect(pill.x - 30, pill.y - 18, pill.w + 60, pill.h + 36), "glow-white", COL_ACCENT, 0.18f * k);
	UI_NineSliceTint(pill, 16, "rr-white", COL_BG, 0.88f);
	UI_NineSliceTint(pill, 16, "rim-white", k > 0.5f ? COL_ACCENT : COL_RIM_LIFT, 0.9f);
	x = pill.x + 14;
	UI_PicTint(Rect(x, pill.y + 9 - 2 * k, 14, 14), "icon-chevron-up", COL_WHITE, 1.0f);
	x += 20;
	UI_TextAt(x, pill.y + 16 - UI_CapHeight(tt) / 2, tt, "CONTROLS");
	x += UI_TextWidth(tt, "CONTROLS") + 12;
	UI_Keycap(x, pill.y + 15, RP_KEY_H, "H", NULL);
	PopAlpha(o);
	UI_Region(HIT_RP_SHOW, pill);
}

// Top: what this is — REPLAY on the accent (its dot breathing), the title,
// the mode and map under it; the mark at the right.
static void Draw_RpTitle(const qwl_clip_play_t *ps, float x0, float x1)
{
	qwl_text_t bt = TLabel(9, COL_WHITE);
	float x = x0, y = 26, bw;
	UI_Pic(Rect(0, 0, CW, 110), "shade-top", 0.9f);
	bt.track = 0.2f;
	bw = UI_TextWidth(bt, "REPLAY") + 30;
	UI_NineSliceTint(Rect(x, y, bw, 20), 5, "rr-white", COL_ACCENT, 1.0f);
	UI_TextBox(Rect(x + 12, y, bw - 12, 20), bt, HA_CENTER, VA_MIDDLE, "REPLAY");
	x += bw + 12;
	UI_Circle(x0 + 9, y + 10, 3, UI_Pulse(QWL_HEX_ACCENT, 140));
	UI_TextFit(x, y + 2, THead(17, COL_WHITE), CW * 0.5f, ps->clip.title);
	UI_TextAt(x0, y + 32, TBody(11, COL_FG_DIM), va("%s  -  %s", ClipModeLabel(ps->clip.mode), UI_Upper(ps->clip.map)));
	UI_Pic(Rect(x1 - 22, 28, 22, 22), "logo-mark", 0.9f);
}

// A time on the timeline: its clock in a chip over the line at x (kept
// between x0 and x1), ty the line.
static void Draw_RpTimeAt(float x0, float x1, float ty, float x, float secs)
{
	const char *s = FmtClock(secs);
	qwl_text_t tt = TS(F_DISPLAY, 11, 0.02f, COL_WHITE);
	float w = UI_TextWidth(tt, s) + 16, sx = bound(x0, x - w / 2, x1 - w);
	UI_NineSliceTint(Rect(sx, ty - 36, w, 20), 5, "rr-white", COL_BG, 0.9f);
	UI_NineSliceTint(Rect(sx, ty - 36, w, 20), 5, "rim-white", COL_BORDER_STRONG, 1.0f);
	UI_TextBox(Rect(sx, ty - 36, w, 20), tt, HA_CENTER, VA_MIDDLE, s);
}

// The marked range over the timeline: a lit band from its in to its out, the
// line's own thickness th; its ends' handles are Draw_RpGrips'.
static void Draw_RpRange(float x0, float x1, float ty, float th, float len)
{
	float xi = x0 + (x1 - x0) * rp_in / len, xo = x0 + (x1 - x0) * rp_out / len;
	UI_Fill(Rect(xi, ty - th / 2 - 3, xo - xi, th + 6), QWL_RGB(HEX_WHITE, 46));
	UI_Fill(Rect(xi, ty - th / 2, xo - xi, th), QWL_RGB(QWL_HEX_ACCENT_HOT, 255));
}

// ...and its handles, to drag (rp_grip): the time on the one held or under
// the pointer.
static void Draw_RpGrips(float x0, float x1, float ty, float len)
{
	int k;
	for (k = 0; k < 2; k++) {
		int id = k ? HIT_RP_OUT : HIT_RP_IN;
		float secs = k ? rp_out : rp_in, x = x0 + (x1 - x0) * secs / len;
		qbool hot = rp_grip == id || (!rp_grip && UI_Hover() == id);
		qwl_rect_t g = Rect(x - (hot ? 4 : 3), ty - (hot ? 14 : 12), hot ? 8 : 6, hot ? 28 : 24);
		UI_NineSliceTint(Rect(g.x - 2, g.y - 2, g.w + 4, g.h + 4), 5, "rr-white", COL_BG, 1.0f);
		UI_NineSliceTint(g, 3, "rr-white", hot ? COL_ACCENT_HOT : COL_WHITE, 1.0f);
		UI_Region(id, Rect(x - 10, ty - 18, 20, 36));
		if (hot) Draw_RpTimeAt(x0, x1, ty, x, secs);
	}
}

// The timeline over the dock, ty its line, t of len played: the pointer on it
// thickens it and shows the time under it (rp_scrub); marking a clip, its
// range lit on it.
static void Draw_RpTimeline(float x0, float x1, float ty, float t, float len)
{
	qbool hot = UI_Hover() == HIT_RP_TRACK, held = hot && rp_held;
	float th = hot ? 6 : 4, fill = t / len;
	qwl_rect_t tr = Rect(x0, ty - th / 2, x1 - x0, th);
	rp_track = Rect(x0, ty - 12, x1 - x0, 24);
	UI_Region(HIT_RP_TRACK, rp_track);
	rp_scrub = hot ? bound(0.0f, (qwl_ui.mx - x0) / (x1 - x0), 1.0f) * len : -1;
	UI_Fill(tr, QWL_RGB(HEX_WHITE, 40));
	if (rp_scrub >= 0) UI_Fill(Rect(x0, tr.y, (x1 - x0) * rp_scrub / len, th), QWL_RGB(HEX_WHITE, 50));
	UI_Fill(Rect(x0, tr.y, (x1 - x0) * fill, th), COL_ACCENT);
	if (rp_cut) Draw_RpRange(x0, x1, ty, th, len);
	UI_PicTint(Rect(x0 + (x1 - x0) * fill - 60, ty - 14, 120, 28), "glow-white", COL_ACCENT, 0.5f);
	UI_Circle(x0 + (x1 - x0) * fill, ty, hot || held ? 8 : 6, COL_WHITE);
	UI_Circle(x0 + (x1 - x0) * fill, ty, hot || held ? 4 : 3, COL_ACCENT);
	if (rp_cut) Draw_RpGrips(x0, x1, ty, len);
	if (rp_scrub >= 0) Draw_RpTimeAt(x0, x1, ty, x0 + (x1 - x0) * rp_scrub / len, rp_scrub);
}

// The marked range's bar, over the timeline's middle of it (kept between x0
// and x1, its foot at foot): CLIP, from - to, how long, SAVE CLIP, and a cross
// that stops marking.
static void Draw_RpCutBar(float x0, float x1, float foot, float len)
{
	qwl_text_t tag = TLabel(8.5f, COL_WHITE), tm = TS(F_DISPLAY, 14, 0.02f, COL_WHITE), dur = TLabel(9, COL_FG_DIM);
	const char *span = va("%s  -  %s", FmtClock(rp_in), FmtClock(rp_out)), *secs = va("%d S", (int)ceilf(rp_out) - (int)floorf(rp_in));
	float tw, sw, w, bx, x, mid = x0 + (x1 - x0) * (rp_in + rp_out) / 2 / len;
	qwl_rect_t bar;
	tag.track = 0.3f;
	dur.track = 0.2f;
	tw = UI_TextWidth(tag, "CLIP") + 20;
	sw = UI_TextWidth(tm, span);
	w = 6 + tw + 14 + sw + 12 + UI_TextWidth(dur, secs) + 16 + 112 + 8 + 30 + 6;
	bx = bound(x0, mid - w / 2, x1 - w);
	bar = Rect(bx, foot - 40, w, 40);
	UI_NineSliceTint(bar, 12, "rr-white", COL_BG, 1.0f);
	UI_NineSliceTint(bar, 12, "rim-white", COL_ACCENT, 0.7f);
	UI_Backdrop(HIT_RP_CARD, bar);
	x = bar.x + 6;
	UI_NineSliceTint(Rect(x, bar.y + 8, tw, 24), 6, "rr-white", COL_ACCENT, 1.0f);
	UI_TextBox(Rect(x, bar.y + 8, tw, 24), tag, HA_CENTER, VA_MIDDLE, "CLIP");
	x += tw + 14;
	x += UI_TextAt(x, bar.y + 20 - UI_CapHeight(tm) / 2, tm, span) + 12;
	UI_TextAt(x, bar.y + 20 - UI_CapHeight(dur) / 2, dur, secs);
	Draw_RpPill(HIT_RP_CUTSAVE, Rect(bar.x + bar.w - 6 - 30 - 8 - 112, bar.y + 5, 112, 30), "SAVE CLIP", true);
	Draw_RpCross(HIT_RP_CUTX, bar.x + bar.w - 6 - 15, bar.y + 20, 13);
}

// The dock's middle, on cy: whose eyes — the name between chevrons; it opens
// the list of every player (their team's colour, the one watched marked).
static void Draw_RpPov(const qwl_clip_play_t *ps, float cy)
{
	int slots[MAX_CLIENTS], n = Replay_Players(slots), cur = QWL_Clip_Following(), i;
	const char *who = cur >= 0 && cl.players[cur].name[0] ? cl.players[cur].name : ps->clip.perspective;
	qwl_text_t k = TLabel(7.5f, COL_FG_DIM), nt = THead(16, UI_Hover() == HIT_RP_POV ? COL_ACCENT_HOT : COL_WHITE);
	float cx = CW / 2, w = UI_TextWidth(nt, UI_Upper(who)) + 70;
	qwl_rect_t box;
	w = max(170.0f, w);
	box = Rect(cx - w / 2, cy - 20, w, 40);
	k.track = 0.35f;
	UI_NineSliceTint(box, 20, "rr-white", COL_BG, 0.7f);
	UI_NineSliceTint(box, 20, "rim-white", rp_pick || UI_Hover() == HIT_RP_POV ? COL_ACCENT : COL_BORDER_STRONG, 1.0f);
	UI_Region(HIT_RP_POV, box);
	UI_ChevronButton(HIT_RP_PREV, Rect(box.x + 6, box.y + 8, 24, 24), -1);
	UI_ChevronButton(HIT_RP_NEXT, Rect(box.x + box.w - 30, box.y + 8, 24, 24), 1);
	UI_TextBox(Rect(box.x, box.y + 7, box.w, 0), k, HA_CENTER, VA_TOP, "WATCHING");
	UI_TextBox(Rect(box.x + 30, box.y + 18, box.w - 60, 0), nt, HA_CENTER, VA_TOP, UI_Upper(QwPlain(who)));
	if (rp_pick && n) {
		float lw = 240, lh = n * 30 + 16;
		qwl_rect_t lst = Rect(cx - lw / 2, box.y - 10 - lh, lw, lh);
		UI_NineSliceTint(lst, 10, "rr-white", COL_BG, 0.95f);
		UI_NineSliceTint(lst, 10, "rim-white", COL_BORDER_STRONG, 1.0f);
		UI_Backdrop(HIT_MODAL, lst);
		for (i = 0; i < n; i++) {
			player_info_t *pl = &cl.players[slots[i]];
			qwl_rect_t row = Rect(lst.x + 8, lst.y + 8 + i * 30, lst.w - 16, 30);
			qbool on = slots[i] == cur, hot = UI_Hover() == HIT_RP_PLAYER0 + i;
			if (hot || on) UI_NineSliceTint(row, 6, "rr-white", on ? COL_ACCENT_SHADE : COL_SURFACE_2, 1.0f);
			UI_Fill(Rect(row.x + 10, row.y + 9, 4, 12), QwBright(pl->topcolor, 255));
			UI_TextAt(row.x + 24, row.y + 15 - UI_CapHeight(TBody(12, 0)) / 2, TBody(12, on ? COL_ACCENT_HOT : COL_WHITE), QwPlain(pl->name));
			UI_TextBox(Rect(row.x, row.y, row.w - 10, row.h), TS(F_DISPLAY, 12, 0.02f, COL_FG_DIM), HA_RIGHT, VA_MIDDLE, va("%d", pl->frags));
			UI_Region(HIT_RP_PLAYER0 + i, row);
		}
	}
}

// The dock's right, from x1 on cy: LEAVE, hide (a round chevron-down, its
// key shown on hover), the speeds.
static void Draw_RpRight(const qwl_clip_play_t *ps, float x1, float cy)
{
	qwl_text_t st = TLabel(9, COL_FG_DIM);
	float x = x1 - 132 - 14, bw = 40, sx;
	int k;
	Draw_RpPill(HIT_RP_LEAVE, Rect(x1 - 132, cy - 17, 132, 34), "LEAVE REPLAY", false);
	Draw_RpButton(HIT_RP_HIDE, x - 16, cy, 16, "icon-chevron-down", false);
	if (UI_Hover() == HIT_RP_HIDE) {
		qwl_text_t ht = TLabel(7.5f, COL_WHITE);
		ht.track = 0.25f;
		UI_NineSliceTint(Rect(x - 76, cy - 54, 120, 24), 6, "rr-white", COL_HOLE, 0.92f);
		UI_TextAt(x - 68, cy - 42 - UI_CapHeight(ht) / 2, ht, "HIDE CONTROLS");
		UI_Keycap(x + 14, cy - 42, RP_KEY_H, "H", NULL);
	}
	x -= 32 + 14;
	sx = x - RP_SPEEDS * bw - 8;
	UI_NineSliceTint(Rect(sx, cy - 17, RP_SPEEDS * bw + 8, 34), 8, "rr-white", COL_BG, 0.7f);
	UI_NineSliceTint(Rect(sx, cy - 17, RP_SPEEDS * bw + 8, 34), 8, "rim-white", COL_BORDER_STRONG, 1.0f);
	st.track = 0.05f;
	for (k = 0; k < RP_SPEEDS; k++) {
		qwl_rect_t b = Rect(sx + 4 + k * bw, cy - 13, bw, 26);
		qbool on = ps->speed > 0 && fabs(ps->speed - rp_speeds[k]) < 0.01f;
		if (on) UI_NineSliceTint(b, 6, "rr-white", COL_ACCENT_SHADE, 1.0f);
		st.color = on ? COL_ACCENT_HOT : UI_Hover() == HIT_RP_SPEED0 + k ? COL_WHITE : COL_FG_DIM;
		UI_TextBox(b, st, HA_CENTER, VA_MIDDLE, rp_speed_labels[k]);
		UI_Region(HIT_RP_SPEED0 + k, b);
	}
}

// The keys, as keycaps along the very foot: a replay's (C: CLIP when one can
// be cut from it), or a range's while one is marked.
static void Draw_RpKeys(qbool can_clip)
{
	static const char *watch[7][2] = { { "SPACE", "NEXT PLAYER" }, { "TAB", "SCORES" }, { "< >", "SEEK" }, { "^ v", "SPEED" },
	                                   { "H", "HIDE" }, { "ESC", "LEAVE" }, { "C", "CLIP" } };
	static const char *cut[6][2] = { { "I", "SET START" }, { "O", "SET END" }, { "< >", "SEEK" }, { "SPACE", "NEXT PLAYER" },
	                                 { "ENTER", "SAVE" }, { "ESC", "STOP CLIPPING" } };
	const char *(*keys)[2] = rp_cut ? cut : watch;
	int n = rp_cut ? 6 : can_clip ? 7 : 6, i;
	float total = 0, kx, o;
	for (i = 0; i < n; i++) total += UI_KeycapWidth(RP_KEY_H, keys[i][0], keys[i][1]) + (i < n - 1 ? RP_KEYS_GAP : 0);
	kx = CW / 2 - total / 2;
	o = PushAlpha(RP_KEYS_A);
	for (i = 0; i < n; i++) kx += UI_Keycap(kx, CH - 16, RP_KEY_H, keys[i][0], keys[i][1]) + RP_KEYS_GAP;
	PopAlpha(o);
}

// The dock's CLIP, its left at x on cy: lit while a range is marked.
static void Draw_RpClipButton(float x, float cy)
{
	qwl_text_t t = TLabel(9, COL_WHITE);
	float k = UI_HoverK(HIT_RP_CLIP), w;
	qwl_rect_t b;
	t.track = 0.25f;
	w = 14 + 16 + 8 + UI_TextWidth(t, "CLIP") + 16;
	b = Rect(x, cy - 15, w, 30);
	UI_NineSliceTint(b, 8, "rr-white", rp_cut ? COL_ACCENT : COL_KEY, 0.95f);
	if (!rp_cut) {
		UI_NineSliceTint(b, 8, "rr-white", COL_KEY_HOT, 0.95f * k);
		UI_NineSliceTint(b, 8, "rim-white", COL_WHITE, 0.10f + 0.12f * k);
	}
	UI_PicTint(Rect(b.x + 14, cy - 8, 16, 16), "icon-clips", COL_WHITE, 1.0f);
	UI_TextAt(b.x + 14 + 16 + 8, cy - UI_CapHeight(t) / 2, t, "CLIP");
	UI_Region(HIT_RP_CLIP, b);
}

// A switch on the save card: its label and what it means at the left of r,
// the switch at its right; r presses it. Tinted white glass, as Draw_RpPill
// (UI_OnOff's plates are baked: the gamma compensation can't shade them).
static void Draw_RpSwitch(int id, qwl_rect_t r, const char *label, const char *says, qbool on)
{
	qwl_text_t lt = TLabel(9, COL_WHITE), st = TBody(11, COL_FG_DIM);
	float k = UI_HoverK(id), cy = r.y + r.h / 2;
	qwl_rect_t sw = Rect(r.x + r.w - 40, cy - 11, 40, 22);
	lt.track = 0.25f;
	UI_TextAt(r.x, cy - 9 - UI_CapHeight(lt) / 2, lt, label);
	UI_TextAt(r.x, cy + 9 - UI_CapHeight(st) / 2, st, says);
	UI_NineSliceTint(sw, 11, "rr-white", on ? COL_ACCENT : k > 0.5f ? COL_KEY_HOT : COL_KEY, 1.0f);
	if (!on) UI_NineSliceTint(sw, 11, "rim-white", COL_WHITE, 0.12f + 0.12f * k);
	UI_Circle(on ? sw.x + sw.w - 11 : sw.x + 11, cy, 8, COL_WHITE);
	UI_Region(id, r);
}

// The save card's head: what's being saved (from - to, how long), and
// through whose eyes on which map.
static void Draw_RpCardHead(const qwl_clip_play_t *ps, qwl_rect_t c, const char *kicker)
{
	char pov[MAX_SCOREBOARDNAME];
	qwl_text_t k = TLabel(9, COL_ACCENT), h = THead(18, COL_WHITE), d = TBody(12, COL_FG_DIM);
	float x = c.x + 28;
	k.track = 0.4f;
	Cut_Pov(ps, pov, sizeof(pov));
	UI_TextAt(x, c.y + 26, k, kicker);
	x += UI_TextAt(x, c.y + 46, h, va("%s  -  %s", FmtClock(rp_in), FmtClock(rp_out))) + 12;
	UI_TextAt(x, c.y + 50, d, va("%d seconds", (int)ceilf(rp_out) - (int)floorf(rp_in)));
	UI_TextFit(c.x + 28, c.y + 74, d, c.w - 56, va("Through %s's eyes  -  %s", pov[0] ? pov : "nobody", ps->clip.map));
}

// ...saved: said so, and DONE.
static void Draw_RpCardSaved(qwl_rect_t c)
{
	qwl_text_t k = TLabel(9, COL_WIN), h = THead(18, COL_WHITE), d = TBody(12, COL_FG_DIM);
	float cx = c.x + c.w / 2;
	k.track = 0.4f;
	UI_Circle(cx, c.y + 78, 28, COL_WIN_DEEP);
	UI_PicTint(Rect(cx - 14, c.y + 64, 28, 28), "icon-check", COL_WHITE, 1.0f);
	UI_TextBox(Rect(c.x, c.y + 124, c.w, 0), k, HA_CENTER, VA_TOP, "CLIP SAVED");
	UI_TextBox(Rect(c.x + 28, c.y + 144, c.w - 56, 0), h, HA_CENTER, VA_TOP, rp_title.text);
	UI_TextBox(Rect(c.x + 28, c.y + 172, c.w - 56, 0), d, HA_CENTER, VA_TOP,
	           rp_public ? "It's on your profile and in the Clips feed." : "It's on your profile, for you only.");
	Draw_RpPill(HIT_RP_DONE, Rect(cx - 75, c.y + c.h - 58, 150, 36), "DONE", true);
}

// The save card, over the middle of the replay (the timeline still to hand
// under it): the range, a title, PUBLIC and SCOREBOARD, then PREVIEW, CANCEL,
// SAVE CLIP — or, saved, said so.
static void Draw_RpCard(const qwl_clip_play_t *ps)
{
	qwl_clipsave_t sv = QWL_API_ClipSaved();
	float in = Clamp01((float)(UI_Now() - rp_card_t) / RP_CARD_IN), e = 1 - (1 - in) * (1 - in);
	qwl_rect_t c = RCentered(Rect(0, 0, CW, CH - 150), RP_CARD_W, RP_CARD_H);
	qwl_text_t ft = TLabel(8, COL_FG_DIM), et = TBody(11, COL_LOSS);
	const char *err = sv.state == QWL_CLIPSAVE_FAILED ? sv.msg : rp_card_err;
	float o = PushAlpha(e), by = c.y + c.h - 58;
	c.y += 10 * (1 - e);
	UI_Pic(Rect(c.x - 120, c.y - 80, c.w + 240, c.h + 160), "glow-accent", 0.16f);
	UI_NineSliceTint(c, 14, "rr-white", COL_BG, 1.0f);
	UI_NineSliceTint(c, 14, "rim-white", COL_ACCENT, 0.55f);
	UI_Backdrop(HIT_RP_CARD, c);
	if (sv.state == QWL_CLIPSAVE_SAVED) {
		Draw_RpCardSaved(c);
		PopAlpha(o);
		return;
	}
	Draw_RpCardHead(ps, c, "SAVE CLIP");
	ft.track = 0.3f;
	UI_TextAt(c.x + 28, c.y + 108, ft, "TITLE");
	UI_TextLine(HIT_RP_TITLE, Rect(c.x + 28, c.y + 116, c.w - 56, 32), &rp_title, sv.state != QWL_CLIPSAVE_BUSY, FIELD_PLAIN);
	Draw_RpSwitch(HIT_RP_PUBLIC, Rect(c.x + 28, c.y + 160, c.w - 56, 38), "PUBLIC", "Anyone can find it in the Clips feed", rp_public);
	Draw_RpSwitch(HIT_RP_OVERLAY, Rect(c.x + 28, c.y + 204, c.w - 56, 38), "SCOREBOARD", "The scores over the picture as it plays",
	              rp_overlay);
	if (err && err[0]) UI_TextFit(c.x + 28, by - 18, et, c.w - 56, err);
	Draw_RpPill(HIT_RP_PREVIEW, Rect(c.x + 28, by, 104, 36), "PREVIEW", false);
	Draw_RpPill(HIT_RP_CANCEL, Rect(c.x + c.w - 28 - 140 - 10 - 96, by, 96, 36), "CANCEL", false);
	Draw_RpPill(HIT_RP_SAVE, Rect(c.x + c.w - 28 - 140, by, 140, 36), sv.state == QWL_CLIPSAVE_BUSY ? "SAVING..." : "SAVE CLIP", true);
	PopAlpha(o);
}

// The end: hold the frame, offer it again.
static void Draw_RpEnd(const qwl_clip_play_t *ps)
{
	qwl_rect_t c = RCentered(Rect(0, 0, CW, CH - 120), 360, 150);
	qwl_text_t k = TLabel(9, COL_ACCENT);
	k.track = 0.4f;
	UI_Pic(Rect(c.x - 120, c.y - 80, c.w + 240, c.h + 160), "glow-accent", 0.18f);
	UI_NineSliceTint(c, 14, "rr-white", COL_BG, 0.9f);
	UI_NineSliceTint(c, 14, "rim-white", COL_ACCENT, 0.55f);
	UI_TextBox(Rect(c.x, c.y + 26, c.w, 0), k, HA_CENTER, VA_TOP, "END OF REPLAY");
	UI_TextBox(Rect(c.x + 20, c.y + 46, c.w - 40, 0), THead(18, COL_WHITE), HA_CENTER, VA_TOP, ps->clip.title);
	Draw_RpPill(HIT_RP_AGAIN, Rect(c.x + 24, c.y + c.h - 54, 150, 36), "WATCH AGAIN", true);
	Draw_RpPill(HIT_RP_LEAVE, Rect(c.x + c.w - 24 - 150, c.y + c.h - 54, 150, 36), "LEAVE", false);
}

// A frame's CLIP, before anything's drawn (loading: the demo not on screen):
// the marking dropped when it's another replay's or you've signed out, and
// PREVIEW held at the range's end.
static void Cut_Frame(const qwl_clip_play_t *ps, qbool loading)
{
	float t = bound(0.0f, ps->clip_time, Replay_Len(ps));
	if (rp_cut && (!Cut_Can(ps) || rp_cut_match != ps->clip.match_id)) Cut_Close();
	if (rp_preview && !loading && t >= rp_out) {
		rp_preview = false;
		QWL_Clip_SetSpeed(0);
	}
}

// The dock's left, from x0 on cy: skip back, play / pause, skip forward, the
// clock, CLIP (when one can be cut from it).
static void Draw_RpLeft(const qwl_clip_play_t *ps, float x0, float cy)
{
	qwl_text_t a = TS(F_DISPLAY, 15, 0.02f, COL_WHITE), b = TS(F_DISPLAY, 15, 0.02f, COL_FG_DIM);
	float len = Replay_Len(ps), x = x0 + 142;
	Draw_RpButton(HIT_RP_BACK, x0 + 16, cy, 16, "icon-skip-back", false);
	Draw_RpButton(HIT_RP_PLAY, x0 + 62, cy, 22, ps->ended ? "icon-restart" : ps->speed > 0 ? "icon-pause" : "icon-play", true);
	Draw_RpButton(HIT_RP_FWD, x0 + 108, cy, 16, "icon-skip-fwd", false);
	x += UI_TextAt(x, cy - UI_CapHeight(a) / 2, a, FmtClock(bound(0.0f, ps->clip_time, len)));
	x += 6 + UI_TextAt(x + 6, cy - UI_CapHeight(b) / 2, b, va("/ %s", FmtClock(len)));
	if (Cut_Can(ps)) Draw_RpClipButton(x + 20, cy);
}

void Draw_Replay(float dt)
{
	qwl_clip_play_t ps = QWL_Clip_Status();
	float len = Replay_Len(&ps), t = bound(0.0f, ps.clip_time, len);
	qbool loading = ps.state == QWL_CLIP_STARTING || !ps.live || !cls.demoplayback || cls.state < ca_active;
	qbool idle = ps.speed > 0 && !ps.ended && !rp_pick && !rp_cut && UI_Now() - rp_input_t > 2.6 && rp_scrub < 0;
	qbool can_clip = Cut_Can(&ps);
	float v, x0 = 40, x1 = CW - 40, by = CH - 64, old;

	Cut_Frame(&ps, loading);
	rp_vis = UI_Ease(rp_vis, (rp_hidden || (idle && !loading)) ? 0.0f : 1.0f, dt, idle ? 4.0f : 14.0f);
	v = rp_vis;
	QWL_Host_ShowScores(keydown[K_TAB] && !loading);   // TAB held shows the scoreboard, as in a game
	// the game keeps the player's own look under the controls; the controls'
	// colours are pre-darkened for it instead (loading: nothing to see, neutral)
	QWL_Host_SetReplayNeutral(loading ? 1 : 0);
	{
		float g, k;
		QWL_Host_PlayerGamma(&g, &k);
		UI_SetGammaComp(loading ? 0 : g, loading ? 1 : k);
	}
	if (loading) {
		Draw_RpLoading(&ps);
		return;
	}

	// even hidden, a hairline of progress along the very foot
	UI_Fill(Rect(0, CH - 2, CW, 2), QWL_RGB(HEX_WHITE, (int)(26 * (1 - v))));
	UI_Fill(Rect(0, CH - 2, CW * t / len, 2), QWL_RGB(QWL_HEX_ACCENT, (int)(200 * (1 - v))));
	if (rp_hidden) {
		Draw_RpShowTab(v);
		return;
	}
	if (v < 0.01f) return;
	old = PushAlpha(v);
	Draw_RpTitle(&ps, x0, x1);

	// foot: shade, timeline, and the controls on a dark glass dock
	UI_Pic(Rect(0, CH - 190, CW, 190), "shade-bottom", 1.0f);
	UI_NineSliceTint(Rect(x0 - 18, by - 30, x1 - x0 + 36, 60), 14, "rr-white", COL_BG, 0.78f);
	UI_NineSliceTint(Rect(x0 - 18, by - 30, x1 - x0 + 36, 60), 14, "rim-white", COL_BORDER_STRONG, 1.0f);
	Draw_RpTimeline(x0, x1, by - 40, t, len);

	Draw_RpLeft(&ps, x0, by);
	Draw_RpPov(&ps, by);
	Draw_RpRight(&ps, x1, by);
	Draw_RpKeys(can_clip);
	if (rp_cut && !rp_card) Draw_RpCutBar(x0, x1, by - 84, len);   // (over the timeline's time chips)
	if (rp_card) Draw_RpCard(&ps);
	else if (ps.ended) Draw_RpEnd(&ps);
	PopAlpha(old);
}

// CLIP's controls, pressed.
static void Cut_Activate(const qwl_clip_play_t *ps, int id)
{
	if (id == HIT_RP_CLIP) {
		if (rp_cut) Cut_Stop();
		else Cut_Open(ps, ps->clip_time);
	}
	else if (id == HIT_RP_CUTSAVE) Card_Open(ps);
	else if (id == HIT_RP_CUTX) Cut_Stop();
	else if (id == HIT_RP_PUBLIC) { rp_public = !rp_public; Sound_Play(QWL_SND_TICK); }
	else if (id == HIT_RP_OVERLAY) { rp_overlay = !rp_overlay; Sound_Play(QWL_SND_TICK); }
	else if (id == HIT_RP_PREVIEW) Card_Preview();
	else if (id == HIT_RP_CANCEL) Card_Close();
	else if (id == HIT_RP_SAVE) Card_Save(ps);
	else if (id == HIT_RP_DONE) { Cut_Close(); Sound_Play(QWL_SND_CONFIRM); }
}

static void Replay_Activate(int id)
{
	qwl_clip_play_t ps = QWL_Clip_Status();
	Replay_Wake();
	if (id == HIT_RP_PLAY) {
		if (ps.ended) {   // over: from the start, at normal speed
			QWL_Clip_Seek(0);
			QWL_Clip_SetSpeed(1);
		}
		else Replay_Toggle();
	}
	else if (id == HIT_RP_BACK) QWL_Clip_Seek(ps.clip_time - 10);
	else if (id == HIT_RP_FWD) QWL_Clip_Seek(ps.clip_time + 10);
	else if (id == HIT_RP_TRACK) { if (rp_scrub >= 0) QWL_Clip_Seek(rp_scrub); }
	else if (id == HIT_RP_POV) rp_pick = !rp_pick;
	else if (id == HIT_RP_PREV) Replay_Cycle(-1);
	else if (id == HIT_RP_NEXT) Replay_Cycle(1);
	else if (id >= HIT_RP_PLAYER0 && id <= HIT_RP_PLAYER_LAST) {
		int slots[MAX_CLIENTS], n = Replay_Players(slots);
		if (id - HIT_RP_PLAYER0 < n) QWL_Clip_Follow(slots[id - HIT_RP_PLAYER0]);
		rp_pick = false;
	}
	else if (id >= HIT_RP_SPEED0 && id <= HIT_RP_SPEED_LAST) QWL_Clip_SetSpeed(rp_speeds[id - HIT_RP_SPEED0]);
	else if (id == HIT_RP_AGAIN) { QWL_Clip_Seek(0); QWL_Clip_SetSpeed(1); }
	else if (id == HIT_RP_LEAVE) Replay_Leave();
	else if (id == HIT_RP_HIDE) Replay_Hide(true);
	else if (id == HIT_RP_SHOW) Replay_Hide(false);
	else Cut_Activate(&ps, id);
	if (id != HIT_RP_PREVIEW) rp_preview = false;
	if (id != HIT_RP_POV && id != HIT_MODAL && !(id >= HIT_RP_PLAYER0 && id <= HIT_RP_PLAYER_LAST)) rp_pick = false;
}

// The handle held (rp_grip) where the pointer is on the timeline, the
// range's other end kept.
static void Cut_Drag(void)
{
	qwl_clip_play_t ps = QWL_Clip_Status();
	float len = Replay_Len(&ps), at;
	if (rp_track.w <= 0) return;
	at = bound(0.0f, (qwl_ui.mx - rp_track.x) / rp_track.w, 1.0f) * len;
	if (rp_grip == HIT_RP_IN) Cut_Set(min(at, rp_out - RP_CUT_MIN), rp_out, len);
	else Cut_Set(rp_in, max(at, rp_in + RP_CUT_MIN), len);
}

// Pointer events over a replay: any move shows the controls, a click acts, a
// range's handle drags (the button read here: rp_held).
qbool Replay_Mouse(const mouse_state_t *ms)
{
	if (fabs(ms->x - rp_last_mx) > 1 || fabs(ms->y - rp_last_my) > 1) {
		Replay_Wake();
		rp_last_mx = (float)ms->x;
		rp_last_my = (float)ms->y;
	}
	rp_held = ms->buttons[1] != 0;
	if (ms->button_down == 1 && (UI_Hover() == HIT_RP_IN || UI_Hover() == HIT_RP_OUT)) rp_grip = UI_Hover();   // a range's end taken...
	if (rp_grip && ms->buttons[1]) Cut_Drag();
	if (ms->button_up == 1) {
		if (rp_grip) rp_grip = 0;   // ...let go where it is (not a click on what's under it)
		else if (UI_Hover() != HIT_NONE) Replay_Activate(UI_Hover());
		else rp_pick = false;
	}
	else if (!ms->buttons[1]) rp_grip = 0;
	return true;
}

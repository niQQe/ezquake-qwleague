/*
QWLeague screen — PLAY: THE ORB, 1on1's intro (the page's overlay, over SEASON
MAPS' place). Up by itself once a session when PLAY shows 1on1 at rest (no
search, no lobby) unless the player ticked DON'T SHOW THIS AGAIN
(qwleague_prefs.json), and again from THE ORB under 1on1's queues. Its stage
on the left (qwl_page_play_orb_stage.c) acts the orb out; beside it what it is
and its five steps (THROW ... BURST), the one the stage is at lit, a step
pressed: its scene; under them its numbers (the cooldown is the server's
config.MODE_ORB_COOLDOWN for 1on1's queue games, the rest KTX's orb.c);
your orb key (CHANGE KEY: the next key or mouse button pressed is it, bound
to "cmd orb" and the config saved); along its foot DON'T SHOW THIS AGAIN and
GOT IT. (The rest of PLAY: qwl_page_play.c, qwl_page_play.h.)
*/

#include "qwl_page_play.h"
#include "qwl_orb_stage.h"

#define PO_W          WP(1180)   // the dialog across
#define PO_STAGE_W    WP(600)    // its stage: this wide (as tall as its picture is for it)...
#define PO_COL_GAP    WP(36)     // ...the words this far right of it
#define PO_ROW_GAP    WP(18)     // the rows under it: this far apart
#define PO_STEP_H     WP(58)     // a step: this tall, this far apart
#define PO_STEP_GAP   WP(6)
#define PO_CHIP_H     WP(78)     // a number's chip, this tall
#define PO_KEY_H      WP(84)     // your key's row...
#define PO_KEYCAP_H   WP(44)     // ...its keycap
#define PO_KEY_BTN_W  WP(170)    // ...CHANGE KEY
#define PO_FOOT_H     WP(44)     // the foot: GOT IT this tall, this wide; the box ticked
#define PO_OK_W       WP(170)
#define PO_CHECK      WP(20)
#define PO_OFFER_AT   0.6f       // PLAY's own arrival: up this long after it (it lands first)
#define PO_PREF       "orb_intro"   // qwleague_prefs.json: "hidden" once DON'T SHOW THIS AGAIN goes with GOT IT
#define PO_CMD        "cmd orb"     // the orb's bind (KTX's: throw it, or teleport to it)
#define PO_STAT_N     3

static const char *const po_step_name[ORB_STEPS] = { "THROW", "TELEPORT", "MID-FLIGHT", "TELEFRAG", "BURST" };
static const char *const po_step_line[ORB_STEPS] = {
	"Straight, through players. It sticks to the map.",
	"Press again and you're there. Up a level in one move.",
	"Don't wait for it to land: jump the gap.",
	"Land where they stand and they're gone.",
	"Left stuck 2.5 seconds, it goes off: up to 100 damage.",
};
static const char *const po_stat_value[PO_STAT_N] = { "8 S", "900 U/S", "2.5 S" };
static const char *const po_stat_name[PO_STAT_N] = { "COOLDOWN", "FLIGHT SPEED", "TO TELEPORT ONCE STUCK" };

TRANSIENT static qbool po_open;       // up (it eases in and out: po_k)
TRANSIENT static float po_k;
TRANSIENT static qbool po_never;      // DON'T SHOW THIS AGAIN ticked
TRANSIENT static qbool po_waiting;    // CHANGE KEY pressed: the next key is the orb's
TRANSIENT static char  po_note[96];   // what the key was bound to before, said once it's rebound
static qbool           po_offered;    // up by itself already this session (PlayOrb_Persist)

static void Po_Open(void)
{
	po_open = true;
	po_never = false;
	po_waiting = false;
	po_note[0] = '\0';
	OrbStage_Play(0);
	Sound_Play(QWL_SND_CONFIRM);
}

static void Po_Close(void)
{
	if (po_never) QWL_API_PrefSet(PO_PREF, "hidden");
	po_open = false;
	po_waiting = false;
	Sound_Play(QWL_SND_BACK);
}

// THE ORB under 1on1's queues: the orb's badge (the HUD's) and its name, lit under the pointer.
void PlayOrb_Button(qwl_rect_t r)
{
	qwl_text_t lt = TLabel(WP(11), COL_WHITE);
	float ic = r.h - WP(14);
	lt.track = 0.24f;
	UI_GrowBegin(HIT_PL_ORB, r);
	UI_Box(r, UI_Hover() == HIT_PL_ORB ? COL_ROW_HOT : COL_ROW);
	UI_Sprite(Rect(r.x + WP(8), r.y + (r.h - ic) / 2, ic, ic), "orb-hud", 0, 2, 2, 1.0f);
	UI_TextAt(r.x + WP(14) + ic, r.y + (r.h - UI_CapHeight(lt)) / 2, lt, "THE ORB");
	UI_Region(HIT_PL_ORB, r);
	UI_GrowEnd();
}

qbool PlayOrb_Up(void)
{
	return po_open;
}

void PlayOrb_Forget(void)
{
	po_open = false;
	po_waiting = false;
	po_k = 0;
}

void PlayOrb_Persist(qwl_persist_t *p)
{
	PERSIST(p, po_offered);
}

// Up by itself: once a session, PLAY on 1on1 with nothing on (no search, no lobby), its arrival done; never in a shot pass.
static void Po_Offer(void)
{
	if (po_offered || po_open || qwl_autoshot.integer || PageClock() < PO_OFFER_AT) return;
	if (Match_BaseOf(Play_Picked()) != Match_ModeIndex("1on1") || Match_QueueState() != Q_IDLE || PlayCustom_Up()) return;
	po_offered = true;
	if (!strcmp(QWL_API_PrefGet(PO_PREF), "hidden")) return;
	Po_Open();
}

// ---------------------------------------------------------------------------
// the key

// Key k the orb's now: off the key it was on, the bind it takes the place of said; the config saved.
static void Po_Bind(int k)
{
	const char *was = QWL_Host_Binding(k);
	int old = QWL_Host_KeyFor(PO_CMD, NULL);
	po_waiting = false;
	po_note[0] = '\0';
	if (was[0] && strcasecmp(was, PO_CMD))
		snprintf(po_note, sizeof(po_note), "%s was \"%s\": now it's the orb.", UI_Upper(Key_KeynumToString(k)), was);
	if (old >= 0 && old != k) Key_Unbind(old);
	Key_SetBinding(k, PO_CMD);
	Cbuf_AddText("cfg_save\n");
	Sound_Play(QWL_SND_TICK);
}

// Your orb key: its keycap, what it is and the two ways to set it otherwise (any note on what it took the place of), CHANGE KEY.
static void Po_KeyRow(qwl_rect_t r)
{
	int key = QWL_Host_KeyFor(PO_CMD, NULL);
	const char *name = po_waiting ? "?" : key >= 0 ? UI_Upper(Key_KeynumToString(key)) : "UNBOUND";
	qwl_text_t hd = THead(WP(17), COL_WHITE), ln = TBody(WP(13), COL_FG_DIM), cmd = TBody(WP(13), COL_FG);
	float cy = r.y + r.h / 2, x = r.x + WP(20), tx, y;
	UI_Box(r, COL_ROW);
	tx = x + UI_Keycap(x, cy, PO_KEYCAP_H, name, NULL) + WP(20);
	y = r.y + (r.h - (UI_CapHeight(hd) + WP(12) + UI_CapHeight(ln))) / 2;
	UI_TextAt(tx, y, hd, po_waiting ? "PRESS THE KEY YOU WANT" : key >= 0 ? "YOUR ORB KEY" : "YOUR ORB HAS NO KEY YET");
	y += UI_CapHeight(hd) + WP(12);
	if (po_note[0]) UI_TextAt(tx, y, TBody(WP(13), COL_ACCENT_HOT), po_note);
	else {
		tx += UI_TextAt(tx, y, ln, "Console: ");
		tx += UI_TextAt(tx, y, cmd, "bind e \"cmd orb\"");
		UI_TextAt(tx, y, ln, "   or Settings > Set up your Quake > Controls");
	}
	UI_Button(HIT_PO_KEY, Rect(r.x + r.w - WP(20) - PO_KEY_BTN_W, cy - PO_FOOT_H / 2, PO_KEY_BTN_W, PO_FOOT_H),
	          po_waiting ? BTN_PRIMARY : BTN_MUTED, po_waiting ? "PRESS A KEY" : "CHANGE KEY", 0);
	if (po_waiting && UI_Hover() == HIT_PO_KEY) UI_Tooltip("Press a key, or a mouse button here. ESC: never mind.");
}

// ---------------------------------------------------------------------------
// the rest of it

// The words beside the stage: NEW THIS SEASON, THE ORB, what it does, its steps (the one the stage is at lit).
static void Po_Words(qwl_rect_t c)
{
	qwl_text_t kt = TLabel(WP(11), COL_ACCENT), tt = THead(WP(64), COL_WHITE), dt = TBody(WP(16), COL_FG_2);
	int on = OrbStage_Step(), i;
	float y = c.y;
	kt.track = 0.32f;
	UI_TextAt(c.x, y, kt, "NEW THIS SEASON  -  RANKED 1ON1");
	y += UI_CapHeight(kt) + WP(16);
	UI_TextAt(c.x, y, tt, "THE ORB");
	y += UI_CapHeight(tt) + WP(20);
	UI_TextAt(c.x, y, dt, "Throw the Orb, then press again to teleport to it.");
	y += UI_CapHeight(dt) + WP(28);
	for (i = 0; i < ORB_STEPS; i++, y += PO_STEP_H + PO_STEP_GAP) {
		qwl_rect_t s = Rect(c.x, y, c.w, PO_STEP_H);
		qbool lit = i == on, hot = UI_Hover() == HIT_PO_STEP0 + i;
		qwl_text_t nt = THead(WP(15), lit ? COL_ACCENT : COL_FG_DIM), st = THead(WP(18), COL_WHITE);
		qwl_text_t lt = TBody(WP(13), COL_FG_2);
		float cy = s.y + s.h / 2;
		UI_Box(s, lit ? COL_ACCENT_DEEP : hot ? COL_ROW_HOT : COL_ROW);
		UI_TextAt(s.x + WP(16), cy - UI_CapHeight(nt) / 2, nt, va("%02d", i + 1));
		UI_TextAt(s.x + WP(56), cy - (UI_CapHeight(st) + WP(9) + UI_CapHeight(lt)) / 2, st, po_step_name[i]);
		UI_TextFit(s.x + WP(56), cy + (UI_CapHeight(st) + WP(9) - UI_CapHeight(lt)) / 2 + WP(1), lt, s.w - WP(72), po_step_line[i]);
		UI_Region(HIT_PO_STEP0 + i, s);
	}
}

// Its numbers, in chips across.
static void Po_Stats(qwl_rect_t r)
{
	qwl_text_t vt = THead(WP(28), COL_WHITE), lt = TLabel(WP(10), COL_FG_DIM);
	int i;
	lt.track = 0.24f;
	for (i = 0; i < PO_STAT_N; i++) {
		qwl_rect_t c = RCol(r, PO_STAT_N, WP(10), i);
		UI_Box(c, COL_ROW);
		UI_TextAt(c.x + WP(18), c.y + WP(18), vt, po_stat_value[i]);
		UI_TextAt(c.x + WP(18), c.y + c.h - WP(18) - UI_CapHeight(lt), lt, po_stat_name[i]);
	}
}

// Along its foot: DON'T SHOW THIS AGAIN (the box and its words: one press), GOT IT.
static void Po_Foot(qwl_rect_t r)
{
	qwl_text_t ct = TBody(WP(14), po_never ? COL_WHITE : COL_FG_2);
	float cy = r.y + r.h / 2, w = PO_CHECK + WP(12) + UI_TextWidth(ct, "Don't show this again");
	UI_Check(Rect(r.x, cy - PO_CHECK / 2, PO_CHECK, PO_CHECK), po_never);
	UI_TextAt(r.x + PO_CHECK + WP(12), cy - UI_CapHeight(ct) / 2, ct, "Don't show this again");
	UI_Region(HIT_PO_NEVER, Rect(r.x - WP(6), r.y, w + WP(12), r.h));
	UI_Button(HIT_PO_OK, Rect(r.x + r.w - PO_OK_W, r.y, PO_OK_W, r.h), BTN_PRIMARY, "GOT IT", 0.15f);
}

void PlayOrb_Draw(float dt)
{
	float stage_h = PO_STAGE_W * OS_H / OS_W, y;   // (the stage as its picture is)
	qwl_dialog_t d;
	qwl_rect_t room;
	Po_Offer();
	po_k = UI_Ease(po_k, po_open ? 1.0f : 0.0f, dt, 12.0f);
	if (po_k < 0.01f) return;
	memset(&d, 0, sizeof(d));
	d.w = PO_W;
	d.h = stage_h + PO_ROW_GAP + PO_CHIP_H + PO_ROW_GAP + PO_KEY_H + PO_ROW_GAP + PO_FOOT_H;
	d.tone = COL_ACCENT;
	d.shade = HIT_PO_OUT;
	room = Dialog_Begin(&d, EaseOutCubic(po_k));
	OrbStage_Draw(Rect(room.x, room.y, PO_STAGE_W, stage_h));
	Po_Words(Rect(room.x + PO_STAGE_W + PO_COL_GAP, room.y + WP(6), room.w - PO_STAGE_W - PO_COL_GAP, stage_h));
	y = room.y + stage_h + PO_ROW_GAP;
	Po_Stats(Rect(room.x, y, room.w, PO_CHIP_H));
	y += PO_CHIP_H + PO_ROW_GAP;
	Po_KeyRow(Rect(room.x, y, room.w, PO_KEY_H));
	y += PO_KEY_H + PO_ROW_GAP;
	Po_Foot(Rect(room.x, y, room.w, PO_FOOT_H));
	Dialog_End();
}

qbool PlayOrb_Click(int id)
{
	if (!po_open) {
		if (id != HIT_PL_ORB) return false;
		Po_Open();
		return true;
	}
	if (id == HIT_PO_KEY) { po_waiting = !po_waiting; Sound_Play(QWL_SND_TICK); }
	else if (id == HIT_PO_NEVER) { po_never = !po_never; Sound_Play(QWL_SND_TICK); }
	else if (id >= HIT_PO_STEP0 && id <= HIT_PO_STEP_LAST) { OrbStage_Play(id - HIT_PO_STEP0); Sound_Play(QWL_SND_TICK); }
	else if (id == HIT_PO_OK || id == HIT_PO_OUT) Po_Close();
	return true;   // (up: every press is its, the page under it shaded)
}

qbool PlayOrb_Key(int key)
{
	if (po_waiting) {   // the key wanted: any but ESC, which lets it go (a mouse button: PlayOrb_Mouse's, pressed on CHANGE KEY)
		if (key == K_ESCAPE) po_waiting = false;
		else if (key < K_MOUSE1 || key > K_MOUSE8) Po_Bind(key);
		return true;
	}
	if (key == K_ESCAPE || key == K_ENTER || key == KP_ENTER || key == K_SPACE) Po_Close();
	return true;
}

void PlayOrb_Mouse(const mouse_state_t *ms)
{
	if (!po_waiting || ms->button_down < 1 || ms->button_down > 8) return;
	if (ms->button_down > 1 && UI_Hover() == HIT_PO_KEY) Po_Bind(K_MOUSE1 + ms->button_down - 1);   // pressed on it: that button
	else if (UI_Hover() != HIT_PO_KEY) po_waiting = false;   // pressed anywhere else: never mind
}

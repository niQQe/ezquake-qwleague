/*
QWLeague match — 9. a match that didn't end as a series played out, told:
the server's words for it (its title and why: a match called off, the API's
end_notice), never a guess, in one of two weights by what it meant for you:

  the verdict    the client's dialog (Dialog_Begin), lit in the loss red:
                 its mode (and map) over MATCH CALLED OFF; why, then a line
                 saying you're back in the queue (if you are),
                 and only if it cost you, your penalty in a row of its own
                 (a cooldown or a queue ban, counting down) — and OK. Not
                 the flow's bands: the flow's stopped, not moving on. It
                 stays till pressed (ENTER, SPACE, ESC too);
                 in a game, the screen comes up for it. For an end once the
                 game was on, or one that cost you (your doing, a penalty),
                 or a match that's gone.
  the notice     a card pinned over the queue box: why, and DISMISS. For a
                 match that fell through before it started at no cost to you
                 (someone else declined, didn't ready); it stays till
                 dismissed or the next match is found.

A forfeit is a series' end, told by VICTORY / DEFEAT (qwl_match_victory.c).
Each is shown once a match; a newer match found takes their place (the bell
has the verdict's: the API puts it there). The state shows them
(Outcome_Show); what survives a reload with them: Outcome_Persist.
*/

#include "qwl_match_internal.h"

#define OC_W           WP(600)   // the verdict: this wide
#define OC_LINE_GAP    WP(14)    // its lines this far apart...
#define OC_PEN_GAP     WP(22)    // ...the penalty's row this far under them, this tall
#define OC_PEN_H       WP(54)
#define OC_PEN_ICON    WP(20)
#define OC_IN_T        0.25f     // it comes in over this...
#define OC_OUT_T       0.2f      // ...pressed, goes over this
#define OC_NOTE_W      400     // the notice: as wide as the queue box...
#define OC_NOTE_H      64
#define OC_NOTE_GAP    10      // ...this far over it
#define OC_NOTE_BTN_W  96
#define OC_NOTE_IN_T   0.3f    // ...rising in over this

typedef enum { OC_NONE, OC_VERDICT, OC_NOTICE } oc_kind_t;

static struct {
	oc_kind_t kind;
	int    for_id;             // the match it's about (shown once: a newer one found, it goes)
	char   kick[64];           // the mode (and, in its game, which map)
	char   title[48], body[128];
	qbool  gone;               // the match isn't there any more
	qbool  yours;              // your doing (the verdict, not the notice, even at no cost)
	double cooldown_until, ban_until;   // your penalty (Sys_DoubleTime; 0 none)
	double at;                 // up since (UI_Now)
	double going;              // pressed (UI_Now; 0: not)
	int    shown_for;          // the last match told (never twice)
} oc;

// What's said about match mt (the server's word: a match called off, gone),
// at the weight it calls for. in_game: its game was on when it ended.
void Outcome_Show(const qwl_mm_t *mt, qbool in_game)
{
	int i, map_no = 0;
	if (oc.shown_for == mt->session_id) return;
	memset(&oc, 0, sizeof(oc));
	oc.shown_for = oc.for_id = mt->session_id;
	strlcpy(oc.title, mt->gone ? "Match no longer available" : mt->end_title[0] ? mt->end_title : "Match called off", sizeof(oc.title));
	strlcpy(oc.body, mt->gone ? "It isn't there any more, or it isn't yours." : mt->end_body[0] ? mt->end_body : "It couldn't go ahead.",
	        sizeof(oc.body));
	oc.yours = mt->end_fault == 1;
	oc.gone = mt->gone;
	oc.cooldown_until = mt->cooldown_until;
	oc.ban_until = mt->queue_ban_until;
	for (i = 0; in_game && i < mt->n_series; i++) if (!mt->series[i].winner) { map_no = i + 1; break; }
	strlcpy(oc.kick, map_no ? va("%s  -  MAP %d OF %d", Match_ModeName(Match_ModeIndex(mt->mode)), map_no, mt->n_series)
	                        : Match_ModeName(Match_ModeIndex(mt->mode)), sizeof(oc.kick));
	oc.kind = in_game || mt->gone || oc.yours || oc.cooldown_until || oc.ban_until ? OC_VERDICT : OC_NOTICE;
	oc.at = UI_Now();
	if (oc.kind == OC_VERDICT) Match_Want(MATCH_WANT_SCREEN);   // (in a game: the screen up for it)
	UI_Sound(QWL_SND_BACK);
}

// A newer match found: what was said about the last one goes (the bell keeps the verdict's).
void Outcome_Yield(int match_id)
{
	if (oc.kind != OC_NONE && oc.for_id != match_id) oc.kind = OC_NONE;
}

qbool Outcome_Up(void)
{
	return oc.kind == OC_VERDICT;
}

static void Outcome_Done(void)
{
	if (oc.kind == OC_VERDICT && !oc.going) oc.going = UI_Now();
	else if (oc.kind == OC_NOTICE) oc.kind = OC_NONE;
	UI_Sound(QWL_SND_TICK);
}

// Seconds of your queue penalty left (0: none).
static double Oc_PenaltyLeft(double until)
{
	return until ? max(0.0, until - Sys_DoubleTime()) : 0;
}

// Hours and minutes past an hour, else the clock ("2H 05M", "4:07").
static const char *Oc_Span(double secs)
{
	int s = (int)secs;
	return s >= 3600 ? va("%dH %02dM", s / 3600, s / 60 % 60) : FmtClock(secs);
}

// Your penalty, if this cost you one: what it is ("" none), and how long it has to run.
static const char *Oc_Penalty(float *left)
{
	float ban = (float)Oc_PenaltyLeft(oc.ban_until), cool = (float)Oc_PenaltyLeft(oc.cooldown_until);
	*left = ban > 0 ? ban : cool;
	return ban > 0 ? "QUEUE BAN" : cool > 0 ? "QUEUE COOLDOWN" : "";
}

// The penalty's row: its icon and name on the left, the time left on the right, in the loss red.
static void Oc_PenaltyRow(qwl_rect_t r, const char *what, float left)
{
	qwl_text_t k = TLabel(WP(10), COL_FG_2), v = THead(WP(22), COL_LOSS);
	k.track = 0.3f;
	UI_Box(r, COL_ROW);
	UI_PicTint(RCentered(Rect(r.x + WP(16) + OC_PEN_ICON / 2, r.y + r.h / 2, 0, 0), OC_PEN_ICON, OC_PEN_ICON), "icon-schedule", COL_LOSS, 1.0f);
	UI_TextBox(Rect(r.x + WP(24) + OC_PEN_ICON, r.y, r.w, r.h), k, HA_LEFT, VA_MIDDLE, va("%s  -  YOU CAN QUEUE AGAIN IN", what));
	UI_TextBox(Rect(r.x, r.y, r.w - WP(18), r.h), v, HA_RIGHT, VA_MIDDLE, Oc_Span(left));
}

// The verdict: the client's dialog in the loss red — its mode (and map),
// the title, why, back in the queue (if you are), your penalty if it cost you one, OK; pressed, it goes.
static void Outcome_DrawVerdict(void)
{
	static const qwl_dialog_btn_t ok[] = { { HIT_OUTCOME_OK, "OK", BTN_PRIMARY } };
	float t = (float)(UI_Now() - oc.at), out = oc.going ? 1 - Clamp01((float)(UI_Now() - oc.going) / OC_OUT_T) : 1, left, y;
	qwl_text_t bt = TBody(WP(15), COL_FG), lt = TBody(WP(13), COL_FG_2);
	const char *pen = Oc_Penalty(&left);
	qbool queued = Match_QueueState() == Q_SEARCHING;
	qwl_dialog_t d;
	qwl_rect_t room;
	if (out <= 0) { oc.kind = OC_NONE; return; }
	memset(&d, 0, sizeof(d));
	d.w = OC_W;
	d.h = UI_CapHeight(bt) + (queued ? OC_LINE_GAP + UI_CapHeight(lt) : 0) + (pen[0] ? OC_PEN_GAP + OC_PEN_H : 0);
	d.kicker = oc.kick;   // (the mode's name and MAP n OF m: caps already)
	d.title = UI_Upper(oc.title);
	d.tone = COL_LOSS;
	d.shade = HIT_MODAL_BACK;   // read before it goes: OK, or the keys
	d.btn = ok;
	d.n_btn = 1;
	room = Dialog_Begin(&d, EaseOutCubic(Clamp01(t / OC_IN_T)) * out);
	UI_TextFit(room.x, room.y, bt, room.w, oc.body);   // why
	y = room.y + UI_CapHeight(bt);
	if (queued) {   // where it leaves you: searching again
		y += OC_LINE_GAP;
		UI_TextFit(room.x, y, lt, room.w, va("You're back in the queue (%s).", FmtClock(Match_QueueClock())));
		y += UI_CapHeight(lt);
	}
	if (pen[0]) Oc_PenaltyRow(Rect(room.x, y + OC_PEN_GAP, room.w, OC_PEN_H), pen, left);
	Dialog_End();
}

void Outcome_Draw(void)
{
	if (oc.kind == OC_VERDICT) Outcome_DrawVerdict();
}

// The notice, pinned `over` (the queue box as it stands, or where it would):
// an alert, what happened and why, DISMISS; rising in.
void Outcome_DrawNotice(qwl_rect_t over)
{
	float e = EaseOutCubic(Clamp01((float)(UI_Now() - oc.at) / OC_NOTE_IN_T)), old;
	qwl_rect_t r, row;
	qwl_text_t h = THead(15, COL_WHITE), b = TBody(12, COL_FG_2);
	if (oc.kind != OC_NOTICE) return;
	r = Rect(over.x + over.w / 2 - OC_NOTE_W / 2, over.y - OC_NOTE_GAP - OC_NOTE_H + 12 * (1 - e), OC_NOTE_W, OC_NOTE_H);
	old = PushAlpha(e);
	UI_Drop(r, 18, 0.7f);
	UI_Box(r, COL_ROW);
	row = RInsetXY(r, 16, 0);
	UI_PicTint(RCentered(Rect(row.x + 11, row.y + row.h / 2, 0, 0), 22, 22), "icon-alert", COL_GOLD, 1.0f);
	UI_Button(HIT_OUTCOME_DISMISS, RInsetXY(RCutRight(&row, OC_NOTE_BTN_W, 0), 0, 14), BTN_MUTED, "DISMISS", 0);
	row = RInsetXY(row, 34, 0);
	UI_TextFit(row.x, row.y + 14, h, row.w - 12, UI_Upper(oc.title));
	UI_TextFit(row.x, row.y + row.h - 14 - UI_CapHeight(b), b, row.w - 12, oc.body);
	PopAlpha(old);
}

// Its keys while the verdict's up: ENTER, SPACE or ESC — it's read — and
// none of the page's under it.
qbool Outcome_Key(int key)
{
	if (oc.kind != OC_VERDICT || key == K_MOUSE1 || key == K_MOUSE2) return false;
	if (UI_Now() - oc.at < OC_IN_T) return true;   // (just up: a key meant for the game isn't its answer)
	if (key == K_ENTER || key == KP_ENTER || key == K_SPACE || key == K_ESCAPE) Outcome_Done();
	return true;
}

qbool Outcome_Click(int id)
{
	if (id != HIT_OUTCOME_OK && id != HIT_OUTCOME_DISMISS) return false;
	Outcome_Done();
	return true;
}

void Outcome_Persist(qwl_persist_t *p)
{
	PERSIST(p, oc);
}

/*
QWLeague screen — TOURNAMENTS: playing in one (the web's
TournamentChallengeAction). What a fixture offers you, as a strip along its
card's foot: your team's, CHALLENGE (its kickoff picked in a dialog), the
challenge you sent (WITHDRAW), one sent to you (ACCEPT / DECLINE); anyone's,
the match scheduled (your team's: CANCEL MATCH, why typed in a dialog); the
lobby open, JOIN LOBBY (then it's the match flow's: qwl_match_*). YOUR
MATCHES on INFORMATION gathers your team's. A refusal is a toast. Its
siblings: qwl_page_tourn.h.
*/

#include "qwl_page_tourn.h"

#define TP_STEP     (15 * 60)    // a kickoff's steps: a quarter of an hour (every zone's offset is a whole number of them)...
#define TP_LEAD     3600         // ...the first offered this far ahead, rounded up to a step (the web's)...
#define TP_DAYS_MAX 30           // ...and none more than this many days out
#define TP_BTN_W    WP(132)      // a strip's buttons...
#define TP_BTN_H    WP(28)
#define TP_BTN_GAP  WP(8)
#define TP_DLG_W    WP(560)      // the dialogs: this wide...
#define TP_PICK_H   WP(46)       // ...the kickoff's two rows this tall each
#define TP_REASON_W 60           // the reason's edit box: its visible width, in characters

typedef enum { TD_NONE, TD_CHALLENGE, TD_CANCEL } qwl_tdlg_t;

TRANSIENT static qwl_tmine_t tp_mine;          // your entry in the tournament open...
TRANSIENT static qbool       tp_active;        // ...and whether it's on (nothing can be challenged otherwise)
TRANSIENT static char        tp_slug[64];      // ...its slug, as the strips were drawn for
TRANSIENT static qwl_mm_t    tp_mm;            // the match you're held in (the lobby you're in)
TRANSIENT static int         tp_error_gen = -1;   // the changes' last refusal, as toasted
// a card's fixture, by its index this frame (its strip's buttons' ids)
TRANSIENT static struct { int fixture, challenge, session; qwl_taction_t act; char vs[48]; double kickoff; } tp_card[QWL_TFIX_MAX];
// the dialog up (TD_NONE: none): its fixture, the challenge it's about, the
// other side, the kickoff picked; how far in; the reason being typed
TRANSIENT static struct { qwl_tdlg_t kind; int fixture, challenge; char vs[48]; double kickoff, at; float k; } tp_dlg;
TRANSIENT static qwl_tdlg_t tp_dlg_shown;      // the one drawn as it eases out (kind's gone already)
TRANSIENT static CEditBox   tp_reason;

// Your team's side of a fixture: 1 or 2, 0 not yours.
static int TP_MySide(const qwl_tfix_t *f)
{
	if (!tp_mine.team_id) return 0;
	return f->t1.id == tp_mine.team_id ? 1 : f->t2.id == tp_mine.team_id ? 2 : 0;
}

qwl_taction_t TourActionFor(const qwl_tfix_t *f)
{
	int mine = TP_MySide(f);
	if (!tp_active || f->id <= 0) return TA_NONE;
	if (!strcmp(f->status, "live")) {   // kickoff's made its lobby: anyone on the fixture's two rosters joins it till it's over
		if (!mine || f->session_id <= 0 || !strcmp(f->session_status, "finished") || !strcmp(f->session_status, "aborted")) return TA_NONE;
		return tp_mm.phase == QWL_MM_MATCH && tp_mm.session_id == f->session_id ? TA_IN : TA_JOIN;
	}
	if (strcmp(f->status, "pending")) return TA_NONE;   // decided, or a bracket's placeholder
	if (f->challenge.id && f->challenge.accepted) return TA_SCHEDULED;
	if (!mine) return TA_NONE;
	if (!f->challenge.id) return TA_START;
	return f->challenge.team == tp_mine.team_id ? TA_SENT : TA_RESPOND;
}

void TourPlay_Begin(const qwl_tdetail_t *D)
{
	qwl_outcome_t o = QWL_API_TOutcome();
	QWL_API_TMine(tour_slug, &tp_mine);
	if (strcmp(tp_mine.key, tour_slug)) tp_mine.team_id = 0;   // (another tournament's, till this one's is in)
	tp_active = !strcmp(D->t.status, "active");
	strlcpy(tp_slug, tour_slug, sizeof(tp_slug));
	QWL_API_Matchmaking(&tp_mm);
	if (tp_error_gen >= 0 && o.error_gen != tp_error_gen && o.error[0]) Notify_Problem("Tournament", o.error);
	tp_error_gen = o.error_gen;
}

// ---------------------------------------------------------------------------
// the strip along a card's foot

// A kickoff in your own time ("SAT 23 NOV  21:15"; FmtDate's ring).
static const char *TP_When(double t)
{
	return FmtDate(t, "%a %d %b  %H:%M");
}

// What the strip says, left of its buttons.
static const char *TP_Say(qwl_taction_t a, const qwl_tfix_t *f)
{
	switch (a) {
		case TA_START:     return "YOUR FIXTURE  -  NOT SCHEDULED";
		case TA_SENT:      return va("CHALLENGE SENT FOR %s  -  WAITING ON THEM", TP_When(f->challenge.kickoff));
		case TA_RESPOND:   return va("CHALLENGED FOR %s", TP_When(f->challenge.kickoff));
		case TA_SCHEDULED: return va("SCHEDULED %s  -  %s", TP_When(f->challenge.kickoff), Up_Until(f->challenge.kickoff));
		case TA_JOIN:      return "THE LOBBY IS OPEN";
		case TA_IN:        return "YOU'RE IN THE LOBBY";
		case TA_NONE:      break;
	}
	return "";
}

// A strip's button ending at `right` (centred on cy): where its left edge is.
static float TP_Button(int id, float right, float cy, qwl_button_t kind, const char *label)
{
	UI_Button(id, Rect(right - TP_BTN_W, cy - TP_BTN_H / 2, TP_BTN_W, TP_BTN_H), kind, label, 0);
	return right - TP_BTN_W;
}

void Draw_TAction(qwl_rect_t r, const qwl_tfix_t *f, int idx)
{
	qwl_taction_t a = TourActionFor(f);
	qwl_text_t st = TLabel(WP(7.5f), a == TA_RESPOND || a == TA_JOIN ? COL_ACCENT_HOT : COL_FG_2);
	int slot = idx % QWL_TFIX_MAX, mine = TP_MySide(f);
	qbool busy = QWL_API_TOutcome().busy > 0;
	float bx = r.x + r.w - WP(16), cy = r.y + r.h / 2, tx = r.x + WP(18);
	const qwl_tside_t *them = mine == 1 ? &f->t2 : &f->t1;
	tp_card[slot].fixture = f->id;
	tp_card[slot].challenge = f->challenge.id;
	tp_card[slot].session = f->session_id;
	tp_card[slot].kickoff = f->challenge.kickoff;
	tp_card[slot].act = a;
	strlcpy(tp_card[slot].vs, them->name[0] ? them->name : "THEM", sizeof(tp_card[slot].vs));
	if (a == TA_NONE) return;
	UI_Line(r.x + WP(12), r.y, r.x + r.w - WP(12), r.y, 1, COL_RULE_FAINT);
	st.track = 0.25f;
	if (a == TA_JOIN) {   // open: its light pulsing, as LIVE's is
		UI_Circle(tx + WP(4), r.y + r.h / 2, WP(3.5f), UI_LivePulse());
		tx += WP(16);
	}
	// its buttons from the right: the primary one outermost
	switch (a) {
		case TA_START:   bx = TP_Button(HIT_TO_ACT0 + slot, bx, cy, BTN_PRIMARY, "CHALLENGE"); break;
		case TA_SENT:    bx = TP_Button(HIT_TO_ACTB0 + slot, bx, cy, BTN_MUTED, "WITHDRAW"); break;
		case TA_JOIN:    bx = TP_Button(HIT_TO_ACT0 + slot, bx, cy, BTN_PRIMARY, "JOIN LOBBY"); break;
		case TA_RESPOND:
			bx = TP_Button(HIT_TO_ACT0 + slot, bx, cy, BTN_PRIMARY, "ACCEPT");
			bx = TP_Button(HIT_TO_ACTB0 + slot, bx - TP_BTN_GAP, cy, BTN_MUTED, "DECLINE");
			break;
		case TA_SCHEDULED:
			if (mine) bx = TP_Button(HIT_TO_ACTB0 + slot, bx, cy, BTN_MUTED, "CANCEL MATCH");
			break;
		case TA_IN: case TA_NONE: break;
	}
	if (busy) UI_TextBox(Rect(tx, r.y, bx - tx - WP(12), r.h), st, HA_LEFT, VA_MIDDLE, "SENDING...");
	else UI_TextFit(tx, r.y + (r.h - UI_CapHeight(st)) / 2, st, bx - tx - WP(12), TP_Say(a, f));
}

// ---------------------------------------------------------------------------
// YOUR MATCHES (INFORMATION): your team's fixtures that offer something

float Draw_TYours(float x0, float y, float w, const qwl_tfixes_t *F)
{
	int i, k = 0, n = 0;
	float gap = WP(14), cw = (w - gap) / 2, ch = TOUR_CARD_H + TOUR_ACTION_H;
	for (i = 0; i < F->count; i++) if (TP_MySide(&F->items[i]) && TourActionFor(&F->items[i]) != TA_NONE) n++;
	if (!n) return y;
	Draw_GroupHead(x0, y, w, "YOUR MATCHES", COL_ACCENT, tp_mine.team[0] ? UI_Upper(tp_mine.team) : "");
	y += WP(30);
	for (i = 0; i < F->count && k < QWL_TFIX_MAX; i++) {
		const qwl_tfix_t *f = &F->items[i];
		if (!TP_MySide(f) || TourActionFor(f) == TA_NONE) continue;
		Draw_TMatchCard(Rect(x0 + (k % 2) * (cw + gap), y + (k / 2) * (ch + gap), cw, ch), f, k, TourIn(1 + min(k, 10), 0.04f, 0.55f));
		k++;
	}
	return y + ((k + 1) / 2) * (ch + gap) + WP(18);
}

// ---------------------------------------------------------------------------
// the dialogs: the kickoff picked, the reason a match is called off

// The first kickoff to offer: TP_LEAD from now, up to the next step.
static double TP_FirstKickoff(void)
{
	double t = (double)time(NULL) + TP_LEAD;
	return ceil(t / TP_STEP) * TP_STEP;
}

// The picked kickoff set to `to`, held between the next step and
// TP_DAYS_MAX days out.
static void TP_Kickoff(double to)
{
	double lo = ceil((double)time(NULL) / TP_STEP) * TP_STEP + TP_STEP;
	double hi = floor(((double)time(NULL) + TP_DAYS_MAX * 86400.0) / TP_STEP) * TP_STEP;
	tp_dlg.kickoff = bound(lo, to, hi);
}

// ...moved a day (the calendar's: through mktime, so a clock change keeps its hour).
static void TP_KickoffDay(int dir)
{
	struct tm tm;
	time_t t;
	if (!LocalTmAt(tp_dlg.kickoff, &tm)) return;
	tm.tm_mday += dir;
	tm.tm_isdst = -1;
	if ((t = mktime(&tm)) == (time_t)-1) return;
	TP_Kickoff((double)t);
}

static void TP_Open(qwl_tdlg_t kind, int slot)
{
	memset(&tp_dlg, 0, sizeof(tp_dlg));
	tp_dlg.kind = tp_dlg_shown = kind;
	tp_dlg.fixture = tp_card[slot].fixture;
	tp_dlg.challenge = tp_card[slot].challenge;
	tp_dlg.at = tp_card[slot].kickoff;
	strlcpy(tp_dlg.vs, tp_card[slot].vs, sizeof(tp_dlg.vs));
	tp_dlg.kickoff = TP_FirstKickoff();
	CEditBox_Init(&tp_reason, TP_REASON_W, QWL_TCANCEL_CHARS < MAX_EDITTEXT ? QWL_TCANCEL_CHARS : MAX_EDITTEXT);
	Sound_Play(QWL_SND_CONFIRM);
}

static void TP_Close(void)
{
	tp_dlg.kind = TD_NONE;
	Sound_Play(QWL_SND_BACK);
}

// A stepper: its value between two chevrons, pressing either moves it.
static void TP_Stepper(qwl_rect_t r, int prev, int next, const char *value)
{
	qwl_text_t v = THead(WP(20), COL_WHITE);
	UI_NineSlice(r, WP(8), "rr-bg", 1.0f);
	UI_ChevronButton(prev, Rect(r.x + WP(6), r.y + WP(6), r.h - WP(12), r.h - WP(12)), -1);
	UI_ChevronButton(next, Rect(r.x + r.w - r.h + WP(6), r.y + WP(6), r.h - WP(12), r.h - WP(12)), 1);
	UI_TextBox(r, v, HA_CENTER, VA_MIDDLE, value);
}

static void TP_DrawChallenge(qwl_rect_t room)
{
	qwl_text_t lab = TLabel(WP(8), COL_FG_DIM), body = TBody(WP(12), COL_FG_2);
	float y = room.y;
	lab.track = 0.3f;
	UI_TextAt(room.x, y, lab, "KICKOFF");
	y += WP(18);
	TP_Stepper(Rect(room.x, y, room.w, TP_PICK_H), HIT_TO_DAY_PREV, HIT_TO_DAY_NEXT, FmtDate(tp_dlg.kickoff, "%A %d %B"));
	y += TP_PICK_H + WP(10);
	TP_Stepper(Rect(room.x, y, room.w, TP_PICK_H), HIT_TO_TIME_PREV, HIT_TO_TIME_NEXT, FmtDate(tp_dlg.kickoff, "%H:%M"));
	y += TP_PICK_H + WP(14);
	UI_TextAt(room.x, y, lab, va("YOUR LOCAL TIME  -  %s", Up_Until(tp_dlg.kickoff)));
	y += WP(26);
	UI_Paragraph(room.x, y, body, room.w, WP(17),
	             va("%s has to accept this time. The lobby opens 15 minutes before kickoff.", tp_dlg.vs));
}

static void TP_DrawCancel(qwl_rect_t room)
{
	qwl_text_t body = TBody(WP(12), COL_FG_2);
	UI_Paragraph(room.x, room.y, body, room.w, WP(17),
	             va("Scheduled for %s. Both teams are told, with your reason; a new challenge is needed to play it.", TP_When(tp_dlg.at)));
	UI_TextField(HIT_TO_REASON, Rect(room.x, room.y + WP(48), room.w, WP(40)), &tp_reason, "WHY? (BOTH TEAMS SEE THIS)", true, FIELD_PLAIN);
}

void Draw_TPlayModal(float dt)
{
	qwl_dialog_btn_t btn[2];
	qwl_dialog_t d;
	qwl_rect_t room;
	qbool cancel = tp_dlg_shown == TD_CANCEL;
	tp_dlg.k = UI_Ease(tp_dlg.k, tp_dlg.kind != TD_NONE ? 1.0f : 0.0f, dt, 12.0f);
	if (tp_dlg.k < 0.01f) return;
	btn[0].id = HIT_TO_DLG_OK;
	btn[0].label = cancel ? "CANCEL MATCH" : "SEND CHALLENGE";
	btn[0].kind = cancel ? BTN_DANGER : BTN_PRIMARY;
	btn[1].id = HIT_TO_DLG_NO;
	btn[1].label = cancel ? "NEVER MIND" : "CANCEL";
	btn[1].kind = BTN_MUTED;
	memset(&d, 0, sizeof(d));
	d.w = TP_DLG_W;
	d.h = cancel ? WP(96) : WP(18) + 2 * TP_PICK_H + WP(94);
	d.kicker = cancel ? "CANCEL THE MATCH" : "CHALLENGE";
	d.title = va("VS %s", UI_Upper(tp_dlg.vs));
	d.tone = cancel ? COL_LOSS : COL_ACCENT;
	d.shade = HIT_TO_DLG_NO;
	d.close = HIT_TO_DLG_NO;
	d.btn = btn;
	d.n_btn = 2;
	room = Dialog_Begin(&d, tp_dlg.k);
	if (cancel) TP_DrawCancel(room);
	else TP_DrawChallenge(room);
	Dialog_End();
}

// ---------------------------------------------------------------------------
// clicks and keys

static void TP_Send(void)
{
	if (tp_dlg.kind == TD_CHALLENGE) QWL_API_TChallenge(tp_slug, tp_dlg.fixture, tp_dlg.kickoff);
	else if (tp_dlg.kind == TD_CANCEL) {
		const char *c = tp_reason.text;
		while (*c == ' ') c++;
		if (!*c) { Sound_Play(QWL_SND_BACK); return; }   // (a reason's a must, the server's too: the dialog stays)
		QWL_API_TChallengeCancel(tp_slug, tp_dlg.fixture, tp_dlg.challenge, tp_reason.text);
	}
	tp_dlg.kind = TD_NONE;
	Sound_Play(QWL_SND_CONFIRM);
}

// A strip's button: its fixture's action (primary: the outermost; else the other one).
static void TP_Act(int slot, qbool primary)
{
	const qwl_taction_t a = tp_card[slot].act;
	if (QWL_API_TOutcome().busy > 0) return;   // (one at a time: the strip says SENDING)
	if (a == TA_START && primary) TP_Open(TD_CHALLENGE, slot);
	else if (a == TA_SCHEDULED && !primary) TP_Open(TD_CANCEL, slot);
	else if (a == TA_JOIN && primary) { QWL_API_LobbyJoin(tp_card[slot].session); Sound_Play(QWL_SND_CONFIRM); }
	else if (a == TA_RESPOND || a == TA_SENT) {   // accepted, declined, or (your own) withdrawn
		QWL_API_TChallengeAnswer(tp_slug, tp_card[slot].fixture, tp_card[slot].challenge, primary && a == TA_RESPOND);
		Sound_Play(primary ? QWL_SND_CONFIRM : QWL_SND_BACK);
	}
}

qbool TourPlay_Click(int id)
{
	if (id >= HIT_TO_ACT0 && id <= HIT_TO_ACT_LAST) TP_Act(id - HIT_TO_ACT0, true);
	else if (id >= HIT_TO_ACTB0 && id <= HIT_TO_ACTB_LAST) TP_Act(id - HIT_TO_ACTB0, false);
	else if (id == HIT_TO_DLG_OK) TP_Send();
	else if (id == HIT_TO_DLG_NO) TP_Close();
	else if (id == HIT_TO_DAY_PREV || id == HIT_TO_DAY_NEXT) { TP_KickoffDay(id == HIT_TO_DAY_NEXT ? 1 : -1); Sound_Play(QWL_SND_TICK); }
	else if (id == HIT_TO_TIME_PREV || id == HIT_TO_TIME_NEXT) {
		TP_Kickoff(tp_dlg.kickoff + (id == HIT_TO_TIME_NEXT ? TP_STEP : -TP_STEP));
		Sound_Play(QWL_SND_TICK);
	}
	else if (id == HIT_TO_REASON) return true;   // (the field has the keys while the dialog's up)
	else return false;
	return true;
}

qbool TourPlay_Key(int key, wchar unichar)
{
	if (tp_dlg.kind == TD_NONE) return false;
	if (key == K_ESCAPE) TP_Close();
	else if (key == K_ENTER || key == KP_ENTER) TP_Send();
	else if (tp_dlg.kind == TD_CANCEL) CEditBox_Key(&tp_reason, key, unichar);
	else if (key == K_LEFTARROW || key == K_RIGHTARROW) TP_Kickoff(tp_dlg.kickoff + (key == K_RIGHTARROW ? TP_STEP : -TP_STEP));
	else if (key == K_UPARROW || key == K_DOWNARROW) TP_KickoffDay(key == K_UPARROW ? 1 : -1);
	return true;   // (a dialog up has the keys)
}

/*
QWLeague screen — TOURNAMENTS: playing in one (the web's
TournamentChallengeAction). What a fixture offers you, in the cell at its
row's end: your team's, CHALLENGE (its kickoff picked in a dialog), the
challenge you sent (WITHDRAW), one sent to you (ACCEPT / DECLINE); anyone's,
the match scheduled (your team's: CANCEL MATCH, why typed in a dialog); the
lobby open, JOIN LOBBY (then it's the match flow's: qwl_match_*). YOUR
MATCHES on INFORMATION gathers your team's. A refusal is a toast. Its
siblings: qwl_page_tourn.h.
*/

#include "qwl_page_tourn.h"

#define TP_CELL_PX  WP(19)       // a cell's button: its label...
#define TP_CELL_LIT 0.82f        // ...the one to press, its colour this strong till the pointer's on it...
#define TP_CELL_DIM 0.12f        // ...and the way out of it
#define TP_DLG_W    WP(560)      // the dialogs: this wide...
#define TP_REASON_W 60           // the reason's edit box: its visible width, in characters

typedef enum { TD_NONE, TD_CHALLENGE, TD_CANCEL } qwl_tdlg_t;

TRANSIENT static qwl_tmine_t tp_mine;          // your entry in the tournament open...
TRANSIENT static qbool       tp_active;        // ...and whether it's on (nothing can be challenged otherwise)
TRANSIENT static char        tp_slug[64];      // ...its slug, as the cells were drawn for
TRANSIENT static qwl_mm_t    tp_mm;            // the match you're held in (the lobby you're in)
TRANSIENT static int         tp_error_gen = -1;   // the changes' last refusal, as toasted
// a row's fixture, by its index this frame (its cell's buttons' ids)
TRANSIENT static struct { int fixture, challenge, session; qwl_taction_t act; char vs[48]; double kickoff; } tp_card[QWL_TFIX_MAX];
// the dialog up (TD_NONE: none): its fixture, the challenge it's about, the
// other side, the kickoff picked; how far in; the reason being typed
TRANSIENT static struct { qwl_tdlg_t kind; int fixture, challenge; char vs[48]; double kickoff, at; float k; } tp_dlg;
TRANSIENT static qwl_tdlg_t tp_dlg_shown;      // the one drawn as it eases out (kind's gone already)
TRANSIENT static CEditBox   tp_reason;

qbool TourMine(const qwl_tside_t *s)
{
	return tp_mine.team_id && s->id == tp_mine.team_id;
}

int TourMySide(const qwl_tfix_t *f)
{
	return TourMine(&f->t1) ? 1 : TourMine(&f->t2) ? 2 : 0;
}

qwl_taction_t TourActionFor(const qwl_tfix_t *f)
{
	int mine = TourMySide(f);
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
// the cell at a row's end

// A kickoff in your own time ("SAT 23 NOV  21:15"; FmtDate's ring).
static const char *TP_When(double t)
{
	return FmtDate(t, "%a %d %b  %H:%M");
}

// What this frame's row in `slot` is about, for its buttons' clicks.
static void TP_Keep(int slot, const qwl_tfix_t *f, qwl_taction_t a)
{
	const qwl_tside_t *them = TourMySide(f) == 1 ? &f->t2 : &f->t1;
	tp_card[slot].fixture = f->id;
	tp_card[slot].challenge = f->challenge.id;
	tp_card[slot].session = f->session_id;
	tp_card[slot].kickoff = f->challenge.kickoff;
	tp_card[slot].act = a;
	strlcpy(tp_card[slot].vs, them->name[0] ? them->name : "THEM", sizeof(tp_card[slot].vs));
}

// A button in `b` of the cell: the one to press lit, the other (the way out of it) dark.
static void TP_Button(int id, qwl_rect_t b, qwl_rect_t cell, qbool lit, const char *label)
{
	qwl_cellbtn_t L = { COL_SURFACE_3, COL_FG_2, TP_CELL_DIM, TP_CELL_PX, NULL, NULL, NULL };
	L.label = label;
	if (lit) { L.fill = COL_ACCENT; L.ink = COL_WHITE; L.rest = TP_CELL_LIT; }
	UI_CellButton(id, b, cell, &L);
}

// A word where the buttons would be.
static void TP_Word(qwl_rect_t cell, const char *s)
{
	qwl_text_t t = THead(WP(17), COL_FG_2);
	t.track = 0.06f;
	UI_CellShade(cell, cell, COL_BLACK, 0.3f);
	UI_TextBox(cell, t, HA_CENTER, VA_MIDDLE, s);
}

qbool Draw_TActCell(qwl_rect_t cell, const qwl_tfix_t *f, int idx)
{
	qwl_taction_t a = TourActionFor(f);
	int slot = idx % QWL_TFIX_MAX, act = HIT_TO_ACT0 + slot, other = HIT_TO_ACTB0 + slot;
	qwl_rect_t foot = cell, top = RCutTop(&foot, cell.h / 2, 1);
	if (a == TA_NONE || (a == TA_SCHEDULED && !TourMySide(f))) return false;
	TP_Keep(slot, f, a);
	if (QWL_API_TOutcome().busy > 0) { TP_Word(cell, "SENDING..."); return true; }
	switch (a) {
		case TA_START:     TP_Button(act, cell, cell, true, "CHALLENGE"); break;
		case TA_SENT:      TP_Button(other, cell, cell, false, "WITHDRAW"); break;
		case TA_JOIN:      TP_Button(act, cell, cell, true, "JOIN LOBBY"); break;
		case TA_SCHEDULED: TP_Button(other, cell, cell, false, "CANCEL MATCH"); break;
		case TA_IN:        TP_Word(cell, "IN THE LOBBY"); break;
		case TA_RESPOND:
			TP_Button(act, top, cell, true, "ACCEPT");
			TP_Button(other, foot, cell, false, "DECLINE");
			break;
		case TA_NONE: break;
	}
	return true;
}

// ---------------------------------------------------------------------------
// YOUR MATCHES (INFORMATION): your team's fixtures that offer something

float Draw_TYours(float x0, float y, float w, const qwl_tfixes_t *F)
{
	int i, k = 0, n = 0;
	for (i = 0; i < F->count; i++) if (TourMySide(&F->items[i]) && TourActionFor(&F->items[i]) != TA_NONE) n++;
	if (!n) return y;
	Draw_GroupHead(x0, y, w, "YOUR MATCHES", COL_ACCENT, tp_mine.team[0] ? UI_Upper(tp_mine.team) : "");
	y += WP(30);
	for (i = 0; i < F->count; i++) {
		float e = TourIn(1 + min(k, 10), 0.04f, 0.55f), old;
		if (!TourMySide(&F->items[i]) || TourActionFor(&F->items[i]) == TA_NONE) continue;
		old = PushAlpha(e);
		Draw_TFixRow(Rect(x0, y + WP(10) * (1 - e), w, TOUR_FIX_H), &F->items[i], k++);
		PopAlpha(old);
		y += TOUR_FIX_H + TOUR_FIX_GAP;
	}
	return y + WP(10);
}

// ---------------------------------------------------------------------------
// the dialogs: the kickoff picked, the reason a match is called off

static void TP_Open(qwl_tdlg_t kind, int slot)
{
	memset(&tp_dlg, 0, sizeof(tp_dlg));
	tp_dlg.kind = tp_dlg_shown = kind;
	tp_dlg.fixture = tp_card[slot].fixture;
	tp_dlg.challenge = tp_card[slot].challenge;
	tp_dlg.at = tp_card[slot].kickoff;
	strlcpy(tp_dlg.vs, tp_card[slot].vs, sizeof(tp_dlg.vs));
	tp_dlg.kickoff = Kickoff_First();
	CEditBox_Init(&tp_reason, TP_REASON_W, QWL_TCANCEL_CHARS < MAX_EDITTEXT ? QWL_TCANCEL_CHARS : MAX_EDITTEXT);
	Sound_Play(QWL_SND_CONFIRM);
}

static void TP_Close(void)
{
	tp_dlg.kind = TD_NONE;
	Sound_Play(QWL_SND_BACK);
}

static void TP_DrawChallenge(qwl_rect_t room)
{
	qwl_text_t lab = TLabel(WP(8), COL_FG_DIM), body = TBody(WP(12), COL_FG_2);
	float y = room.y;
	lab.track = 0.3f;
	UI_TextAt(room.x, y, lab, "KICKOFF");
	y += WP(18);
	y += Draw_KickoffPicker(Rect(room.x, y, room.w, 0), tp_dlg.kickoff, HIT_TO_DAY_PREV) + WP(14);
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
	d.h = cancel ? WP(96) : WP(18) + KICKOFF_PICKER_H + WP(84);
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

// A cell's button: its fixture's action (primary: the lit one; else the other).
static void TP_Act(int slot, qbool primary)
{
	const qwl_taction_t a = tp_card[slot].act;
	if (QWL_API_TOutcome().busy > 0) return;   // (one at a time: the cell says SENDING)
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
	else if (id >= HIT_TO_DAY_PREV && id <= HIT_TO_TIME_NEXT) {
		tp_dlg.kickoff = Kickoff_Click(tp_dlg.kickoff, id, HIT_TO_DAY_PREV);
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
	else tp_dlg.kickoff = Kickoff_Key(tp_dlg.kickoff, key);
	return true;   // (a dialog up has the keys)
}

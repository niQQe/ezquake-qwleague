/*
QWLeague match — an official game of yours near, told before a match takes
you away from it: a tournament game you play in (a 1on1's you, a team
mode's one of your clans) kicking off within OV_AHEAD, or due and not
started, or on now. Starting a search (any mode) asks first: QUEUE ANYWAY or
CANCEL, and queued anyway, not asked again for that game. In the ready check
a line under its strip says it again (Overlap_Line). The schedule is
GET /api/upcoming's, asked for while it matters (Overlap_Watch: PLAY up, a
search, a match found). qwl_mock overlap puts a made-up one in (dev).
*/

#include "qwl_match_internal.h"

#define OV_AHEAD  (90 * 60.0)    // a game kicking off within this (a series or so)...
#define OV_LATE   (2 * 3600.0)   // ...or due and not started, this long past its kickoff at most (the schedule's linger)
#define OV_W      WP(520)
#define OV_PX     WP(15)         // its words this big, their lines this tall
#define OV_LINE   WP(22)
#define OV_IN_T   0.25f          // it comes in over this...
#define OV_OUT_T  0.2f           // ...goes over this
#define OV_ARM_T  0.4f           // just up: a click meant for what was under it isn't its answer
#define OV_MOCK_IN (40 * 60.0)   // qwl_mock overlap's game: kicking off this far ahead

static struct {
	qbool  up;
	double at, gone;     // up since; gone since (UI_Now)
	int    code;         // the queue it was asked for: started on QUEUE ANYWAY
	int    passed;       // the game queued anyway (its fixture id): not asked again
	qwl_up_t game;       // what's asked about, kept as it goes (the mock's: the made-up one)
	qbool  mock;         // qwl_mock overlap: game is made up, till the mock's left
} ov;

TRANSIENT static qwl_upcoming_t ov_up;      // the schedule (QWL_API_Upcoming)
TRANSIENT static qwl_myclans_t  ov_clans;   // your clans (QWL_API_MyClans)

void Overlap_Watch(void)
{
	if (ov.mock || !QWL_API_SignedIn()) return;
	QWL_API_Upcoming(&ov_up);
	QWL_API_MyClans(&ov_clans);
}

// Whether side s is you (a 1on1's) or one of your clans (a team mode's).
static qbool Ov_Yours(const qwl_up_side_t *s, int me)
{
	int i;
	if (s->user_id > 0) return s->user_id == me;
	if (s->clan_id <= 0 || ov_clans.state != QWL_LADDER_READY) return false;
	for (i = 0; i < (int)(sizeof(ov_clans.mode) / sizeof(ov_clans.mode[0])); i++) if (ov_clans.mode[i].id == s->clan_id) return true;
	return false;
}

// Whether game g is near: on now, or kicking off within OV_AHEAD (due and
// not started: at most OV_LATE past it).
static qbool Ov_Near(const qwl_up_t *g, double now)
{
	if (g->kind != QWL_UP_OFFICIAL || g->status == QWL_UP_PLAYED) return false;
	return g->status == QWL_UP_LIVE || (isfinite(g->when) && g->when - now <= OV_AHEAD && now - g->when <= OV_LATE);
}

// Your official game near, the soonest (the schedule's soonest first); NULL:
// none, or the schedule or your clans not in yet.
static const qwl_up_t *Ov_Find(void)
{
	double now = (double)time(NULL);
	int me, i;
	if (ov.mock && !Match_Mocking()) ov.mock = false;   // (the mock left: its game with it)
	if (ov.mock) return &ov.game;
	if (ov_up.state != QWL_LADDER_READY || !QWL_API_SignedIn()) return NULL;
	me = Me_Now()->id;
	for (i = 0; i < ov_up.count; i++) {
		const qwl_up_t *g = &ov_up.items[i];
		if (Ov_Near(g, now) && (Ov_Yours(&g->side[0], me) || Ov_Yours(&g->side[1], me))) return g;
	}
	return NULL;
}

// When game g is (one Ov_Near passed: its kickoff, unless it's on, within
// OV_AHEAD of now), said after its sides: "kicks off at 20:00, in 45 minutes".
static void Ov_When(const qwl_up_t *g, char *dst, size_t n)
{
	int mins;
	const char *at;
	if (g->status == QWL_UP_LIVE) {
		strlcpy(dst, "is being played now", n);
		return;
	}
	mins = (int)ceil((g->when - (double)time(NULL)) / 60);
	at = FmtDate(g->when, "%H:%M");
	if (mins <= 0) snprintf(dst, n, "was due at %s and hasn't started yet", at);
	else snprintf(dst, n, "kicks off at %s, in %d minute%s", at, mins, mins == 1 ? "" : "s");
}

qbool Overlap_Line(char *dst, size_t n)
{
	const qwl_up_t *g = Ov_Find();
	char when[96];
	if (!g) return false;
	Ov_When(g, when, sizeof(when));
	snprintf(dst, n, "Your official game, %s vs %s, %s. This match may overlap it.", g->side[0].name, g->side[1].name, when);
	return true;
}

qbool Overlap_Ask(int code)
{
	const qwl_up_t *g = Ov_Find();
	if (!g || (g->id && g->id == ov.passed)) return false;
	ov.game = *g;
	ov.code = code;
	ov.up = true;
	ov.at = UI_Now();
	Sound_Play(QWL_SND_NOTIFY);
	return true;
}

// What it says: the game (its sides, its tournament), when, and why it's asking.
static void Ov_Says(char *dst, size_t n)
{
	const qwl_up_t *g = &ov.game;
	char when[96];
	Ov_When(g, when, sizeof(when));
	snprintf(dst, n, "%s vs %s%s%s%s %s. A match now may overlap it.", g->side[0].name, g->side[1].name,
	         g->event[0] ? " (" : "", g->event, g->event[0] ? ")" : "", when);
}

void Overlap_Draw(void)
{
	static const qwl_dialog_btn_t btn[] = { { HIT_OV_QUEUE, "QUEUE ANYWAY", BTN_PRIMARY }, { HIT_OV_CANCEL, "CANCEL", BTN_MUTED } };
	qwl_text_t t = TBody(OV_PX, COL_FG_2);
	char say[256];
	float k;
	qwl_dialog_t d;
	qwl_rect_t room;
	qwl_qstate_t s = Match_QueueState();
	if (s == Q_SEARCHING || s == Q_FOUND || s == Q_READY) Overlap_Watch();   // (the ready check's line: kept current)
	if (ov.up && s != Q_IDLE) {   // a search begun meanwhile (the queue box's, the server's): not asked any more
		ov.up = false;
		ov.gone = UI_Now();
	}
	k = ov.up ? EaseOutCubic(Clamp01((float)(UI_Now() - ov.at) / OV_IN_T)) : 1 - Clamp01((float)(UI_Now() - ov.gone) / OV_OUT_T);
	if (k <= 0 || !ov.game.side[0].name[0]) return;
	Ov_Says(say, sizeof(say));
	memset(&d, 0, sizeof(d));
	d.w = OV_W;
	d.h = UI_ParagraphHeight(t, OV_W - 2 * DIALOG_PAD, OV_LINE, say);
	d.kicker = "OFFICIAL GAME";
	d.title = "YOU HAVE A GAME COMING UP";
	d.tone = COL_GOLD;
	d.shade = d.close = HIT_OV_CANCEL;
	d.btn = btn;
	d.n_btn = (int)(sizeof(btn) / sizeof(btn[0]));
	room = Dialog_Begin(&d, k);
	UI_Paragraph(room.x, room.y, t, room.w, OV_LINE, say);
	Dialog_End();
}

qbool Overlap_Click(int id)
{
	if (id != HIT_OV_QUEUE && id != HIT_OV_CANCEL) return false;
	if (!ov.up || UI_Now() - ov.at < OV_ARM_T) return true;
	ov.up = false;
	ov.gone = UI_Now();
	if (id == HIT_OV_CANCEL) {
		Sound_Play(QWL_SND_BACK);
		return true;
	}
	ov.passed = ov.game.id;
	if (Match_QueueState() == Q_IDLE) Match_QueueStart(ov.code);
	return true;
}

// While it's up it has the keys: ESC no, ENTER queues anyway (you'd just
// asked to); the mouse's stay the screen's.
qbool Overlap_Key(int key)
{
	if (!ov.up || key == K_MOUSE1 || key == K_MOUSE2) return false;
	if (key == K_ESCAPE || key == K_BACKSPACE) Overlap_Click(HIT_OV_CANCEL);
	else if (key == K_ENTER || key == KP_ENTER) Overlap_Click(HIT_OV_QUEUE);
	return true;
}

void Overlap_Mock(void)
{
	memset(&ov.game, 0, sizeof(ov.game));
	ov.game.kind = QWL_UP_OFFICIAL;
	ov.game.id = -1;
	ov.game.when = (double)time(NULL) + OV_MOCK_IN;
	strlcpy(ov.game.side[0].name, "Clan 1", sizeof(ov.game.side[0].name));
	strlcpy(ov.game.side[1].name, "Clan 2", sizeof(ov.game.side[1].name));
	strlcpy(ov.game.event, "Tournament 1", sizeof(ov.game.event));
	ov.passed = 0;
	ov.mock = true;
}

void Overlap_Persist(qwl_persist_t *p)
{
	PERSIST(p, ov);
}

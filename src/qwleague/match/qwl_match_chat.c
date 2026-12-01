/*
QWLeague match — the lobby's chat (the vote's, an arranged match's veto's):
a room for everyone in the lobby, or your own team (qwl_api_chat.c's: held
for the session, nothing stored). Always open, moving nothing: a panel in
the bottom row's middle (the queue box's place, between your voice and HOW
YOU CONNECT, as far off each), standing up from the row's foot over the
room, no higher than the line under the maps lets it. Two tabs along its
head, TEAM and ALL (a duel's ALL alone), each its own conversation, never
mixed: a red dot on the one you're not on when something's said there. A message is a line: when, who (in their side's
colour), what they said (its emoji drawn, qwl_emoji.c), wrapping under. The
field at its foot, SEND beside it, says it to the tab you're on.

The field takes the keys once it's pressed, or ENTER (but where ENTER
tries its server again): ENTER says it (on an empty field lets go), TAB
swaps the tabs, ESC lets go.

A message goes only when said: none is retried, and one over the rate is
marked SLOW without a request (the API keeps the server's bucket).
qwl_mock's lobby has its own: example lines come in as the vote runs, and
yours stay here.
*/

#include "qwl_match_internal.h"

#define LC_PANEL_H   230     // the panel this tall at most, its foot the bottom row's (no higher than the line under the maps lets it)...
#define LC_PANEL_MIN 140     // ...this tall at least (its head, its foot, a few lines between)...
#define LC_CLEAR     12      // ...its top this far under that line
#define LC_PAD       14
#define LC_HEAD_H    30      // its head (the tabs) this tall...
#define LC_FOOT_H    44      // ...its foot (the field, SEND)
#define LC_FIELD_H   32
#define LC_SEND_W    40      // SEND this wide, this far after the field, its chevron this big
#define LC_SEND_GAP  6
#define LC_SEND_ICON 16
#define LC_GLYPH_W   18      // the chat's glyph at the head's left: this big, the tabs this far after it
#define LC_GLYPH_H   16
#define LC_GLYPH_GAP 10
#define LC_TAB_PX    13      // TEAM, ALL: this big...
#define LC_TAB_GAP   22      // ...this far apart, an underline this thick under the one you're on...
#define LC_TAB_LINE  2
#define LC_TAB_HIT   8       // ...each pressable this far round it
#define LC_DOT_GAP   8       // a tab's red dot this far after its name, this big
#define LC_DOT_R     3.5f
#define LC_LINE_H    16      // a message's lines...
#define LC_TEXT_PX   11.5f   // ...its text this big, its time this big
#define LC_TIME_PX   7.5f
#define LC_MSG_GAP   5       // ...the gap after it...
#define LC_TIME_W    40      // ...its time this wide, its sayer after it
#define LC_NAME_GAP  7       // ...its words this far after the sayer's name
#define LC_LIST_PAD  4       // the list's lines this far in from its top and foot...
#define LC_AT_FOOT   4       // ...scrolled to within this of its foot: at it (it follows what comes in)...
#define LC_SHADE_H   28      // ...more below: a shade this tall over its foot...
#define LC_WHEEL     60      // ...a notch of the wheel this far
#define LC_EMPTY_PX  12.5f   // nothing said yet: what it's for, this big, its lines this far apart, in this far
#define LC_EMPTY_LINE 18
#define LC_EMPTY_IN  30
#define LC_EMPTY_LINES 3
#define LC_RECENT    0.25    // drawn this recently: the lobby's up (its keys are the chat's)
#define LC_MOCK_EVERY 5.0    // qwl_mock's lobby: an example line this often

TRANSIENT static struct {
	qbool  focus;          // the field has the keys
	qbool  all;            // the tab you're on: ALL (else TEAM)
	double drawn;          // UI_Now() when last drawn (LC_RECENT)
	int    heard;          // the others' messages when last drawn (more: its sound)
	int    session_id;     // the lobby it's for (another: afresh, on TEAM)
	qbool  fresh;          // the list afresh: at its foot at once
	int    box_gen;        // the tab's messages and heights as of this gen, tab and width
	qbool  box_all;
	float  box_w, total;
	int    n;              // ...how many
	int    mock_for;       // qwl_mock's: the mock match its room's for (Match_Id: another, afresh)...
	int    mock_n;         // ...example lines so far...
	double mock_at;        // ...the last one's time
} lc;
TRANSIENT static qwl_room_chat_t lc_room;   // the API's copy (~65 KB: here, not on the stack)
TRANSIENT static qwl_room_chat_t lc_mock;   // qwl_mock's lobby's
TRANSIENT static int             lc_idx[QWL_ROOM_MSGS];   // the tab's messages (the room's index)...
TRANSIENT static float           lc_h[QWL_ROOM_MSGS];     // ...each one's height
TRANSIENT static CEditBox        lc_edit;
TRANSIENT static qwl_scroll_t    lc_scroll;

// ---------------------------------------------------------------------------
// the room

// Your side and whether you have a team to talk to (a duel's: ALL only).
static int Lc_Side(void)
{
	const qwl_mm_t *mt = Match_Session();
	return mt && mt->my_team ? mt->my_team : 1;
}

static qbool Lc_HasTeam(void)
{
	return Match_Roster()->n_us > 1;
}

static qbool Lc_ToAll(void)
{
	return lc.all || !Lc_HasTeam();
}

// An example line into the mock's room (qwl_mock's lobby: nothing is sent).
static void Lc_MockPush(qwl_chat_status_t status, const char *who, int side, qbool team, const char *text)
{
	qwl_room_msg_t *m;
	if (lc_mock.count == QWL_ROOM_MSGS) {
		memmove(&lc_mock.msgs[0], &lc_mock.msgs[1], (QWL_ROOM_MSGS - 1) * sizeof(lc_mock.msgs[0]));
		lc_mock.count--;
	}
	m = &lc_mock.msgs[lc_mock.count++];
	memset(m, 0, sizeof(*m));
	m->status = status;
	m->side = side;
	m->team = team;
	m->at = (double)time(NULL);
	strlcpy(m->from, who, sizeof(m->from));
	strlcpy(m->text, text, sizeof(m->text));
	if (status == QWL_CHAT_IN) {
		lc_mock.unread[team != 0]++;
		lc_mock.received++;
	}
	lc_mock.gen--;   // (never a gen the API's could be: those count up from 0)
}

// qwl_mock's lobby: its lines coming in as the vote runs, said by its
// roster (a teammate to the team, the other side to all; a duel's, with no
// teammate, the other side's alone). A new mock match: its room afresh.
static void Lc_MockThink(void)
{
	static const struct { int who; qbool team; const char *text; } ex[] = {   // who: 0 a teammate, 1 and 2 the other side's
		{ 1, false, "gl hf!" },
		{ 0, true,  "I'll take quad, you hold ra" },
		{ 2, false, "vote dm2 pls" },
		{ 0, true,  "ban e1m2, their best map :skull:" },
		{ 1, false, "aerowalk?" },
		{ 0, false, "sure" },
		{ 2, false, "locked :fire:" },
	};
	const int n_ex = (int)(sizeof(ex) / sizeof(ex[0]));
	const qwl_roster_t *ro = Match_Roster();
	int who, k;
	if (lc.mock_for != Match_Id()) {
		memset(&lc_mock, 0, offsetof(qwl_room_chat_t, msgs));
		lc.mock_for = Match_Id();
		lc.mock_n = 0;
		lc.mock_at = UI_Now();
	}
	while (lc.mock_n < n_ex && ex[lc.mock_n].who == 0 && !Lc_HasTeam()) lc.mock_n++;   // (a teammate's: none to say it)
	if (lc.mock_n >= n_ex || UI_Now() - lc.mock_at < LC_MOCK_EVERY || ro->n < 2) return;
	who = ex[lc.mock_n].who;
	k = who == 0 ? 1 : min(ro->n - 1, ro->n_us + who - 1);
	Lc_MockPush(QWL_CHAT_IN, ro->p[k].name, k < ro->n_us ? 1 : 2, ex[lc.mock_n].team && k < ro->n_us, ex[lc.mock_n].text);
	lc.mock_n++;
	lc.mock_at = UI_Now();
}

// The room shown: the session's (the API's), else the mock's.
static const qwl_room_chat_t *Lc_Room(void)
{
	const qwl_mm_t *mt = Match_Session();
	if (!mt) return &lc_mock;
	QWL_API_RoomChat(mt->session_id, &lc_room);
	return &lc_room;
}

// The tab you're on, read (it's in front of you).
static void Lc_Read(const qwl_room_chat_t *r)
{
	const qwl_mm_t *mt = Match_Session();
	qbool team = !Lc_ToAll();
	if (!r->unread[team]) return;
	if (mt) QWL_API_RoomRead(mt->session_id, team);
	else lc_mock.unread[team] = 0;
}

static void Lc_Say(void)
{
	const qwl_mm_t *mt = Match_Session();
	if (!lc_edit.text[0]) {   // (nothing typed: ENTER lets go)
		lc.focus = false;
		return;
	}
	if (!mt) Lc_MockPush(QWL_CHAT_SENT, Me_Now()->username, 1, !Lc_ToAll(), lc_edit.text);
	else if (!QWL_API_RoomSay(mt->session_id, Lc_Side(), !Lc_ToAll(), lc_edit.text)) return;   // (only blanks: the field keeps it)
	CEditBox_Init(&lc_edit, QWL_CHAT_INPUT_MAX, QWL_CHAT_INPUT_MAX);
	lc_scroll.to = 1e9f;   // (yours: the view follows it down)
	Sound_Play(QWL_SND_TICK);
}

// The list drawn afresh: measured again, at its foot at once.
static void Lc_Fresh(void)
{
	lc.fresh = true;
	lc.box_gen = 0x7fffffff;
}

static void Lc_Tab(qbool all)
{
	if (!Lc_HasTeam() || all == lc.all) return;
	lc.all = all;
	Lc_Fresh();
	Sound_Play(QWL_SND_TICK);
}

// ---------------------------------------------------------------------------
// the lines

static qwl_text_t Lc_NameStyle(color_t c)
{
	qwl_text_t t = TBody(LC_TEXT_PX, c);
	t.track = 0.02f;
	return t;
}

// A message's words, after its sayer's name: the line's rest, wrapping
// under the name, w from its start.
static qwl_emtext_t Lc_Words(const qwl_room_msg_t *m, float w)
{
	qwl_emtext_t k;
	k.t = TBody(LC_TEXT_PX, m->status == QWL_CHAT_IN ? COL_WHITE : m->status == QWL_CHAT_SENT ? COL_FG : COL_FG_DIM);
	k.max_w = w;
	k.line_h = LC_LINE_H;
	k.first = UI_TextWidth(Lc_NameStyle(COL_WHITE), va("%s:", QwPlain(m->from))) + LC_NAME_GAP;
	return k;
}

// The tab's messages and each one's height for lines w wide (the time's
// column off): only when the room, the tab or the width changed (true: it
// was measured again).
static qbool Lc_Measure(const qwl_room_chat_t *r, float w)
{
	qbool all = Lc_ToAll();
	int i;
	if (lc.box_gen == r->gen && lc.box_all == all && lc.box_w == w) return false;
	lc.box_gen = r->gen;
	lc.box_all = all;
	lc.box_w = w;
	lc.total = 0;
	lc.n = 0;
	for (i = 0; i < r->count; i++) {
		qwl_emtext_t k;
		if (r->msgs[i].team == all) continue;   // (the other tab's)
		k = Lc_Words(&r->msgs[i], w - LC_TIME_W);
		lc_h[lc.n] = Emoji_ParagraphHeight(&k, r->msgs[i].text) + LC_MSG_GAP;
		lc_idx[lc.n++] = i;
		lc.total += lc_h[lc.n - 1];
	}
	return true;
}

// One message, its top at y: when (yours that didn't go: SLOW or FAIL in
// red), who in their side's colour, what they said after it.
static void Lc_Message(float x, float y, float w, const qwl_room_msg_t *m)
{
	qwl_text_t tt = TLabel(LC_TIME_PX, COL_FG_FAINT), nt = Lc_NameStyle(Match_SideColor(m->side != Lc_Side()));
	qwl_emtext_t k = Lc_Words(m, w - LC_TIME_W);
	const char *when = FmtDate(m->at, "%H:%M");
	float cy = y + LC_LINE_H / 2, nx = x + LC_TIME_W;
	tt.track = 0.1f;
	if (m->status == QWL_CHAT_SENDING) when = "...";
	else if (m->status == QWL_CHAT_SLOW || m->status == QWL_CHAT_FAILED) {
		tt.color = COL_LOSS;
		when = m->status == QWL_CHAT_SLOW ? "SLOW" : "FAIL";
	}
	UI_TextAt(x, cy - UI_CapHeight(tt) / 2, tt, when);
	UI_TextAt(nx, cy - UI_CapHeight(nt) / 2, nt, va("%s:", QwPlain(m->from)));
	Emoji_Paragraph(nx, cy - UI_CapHeight(k.t) / 2, &k, m->text);
}

// The tab's lines, the latest at the foot: kept there as they come (or as
// they change, the room full) while you're there, and when it's yours (Lc_Say
// takes you down); scrolled up to read, the rest wait below.
static void Lc_List(qwl_rect_t list, const qwl_room_chat_t *r, float dt)
{
	float x = list.x + LC_PAD, w = list.w - 2 * LC_PAD, y, was = lc_scroll.max;
	qbool at_foot = lc_scroll.to >= was - LC_AT_FOOT;   // (as it stood, before what's come in)
	qbool moved = Lc_Measure(r, w);
	int i;
	lc_scroll.max = max(0.0f, lc.total + 2 * LC_LIST_PAD - list.h);
	if ((moved || lc_scroll.max != was) && (at_foot || lc.fresh)) lc_scroll.to = lc_scroll.max;
	if (lc.fresh) lc_scroll.pos = lc_scroll.to;
	lc.fresh = false;
	lc_scroll.to = bound(0, lc_scroll.to, lc_scroll.max);
	UI_ScrollStep(&lc_scroll, dt);
	UI_Backdrop(HIT_LC_LIST, list);
	if (!lc.n) {
		UI_ParagraphCentred(list.x + list.w / 2, list.y + (list.h - LC_EMPTY_LINE) / 2, TBody(LC_EMPTY_PX, COL_FG_DIM),
		                    list.w - 2 * LC_EMPTY_IN, LC_EMPTY_LINE, LC_EMPTY_LINES,
		                    Lc_ToAll() ? "Say hi to everyone in the lobby." : "Only your team sees this.");
		return;
	}
	UI_ClipBegin(list);
	y = list.y + max(0.0f, list.h - lc.total - 2 * LC_LIST_PAD) - lc_scroll.pos + LC_LIST_PAD;   // (a short one sits at the foot)
	for (i = 0; i < lc.n; i++) {
		if (y + lc_h[i] > list.y && y < list.y + list.h) Lc_Message(x, y, w, &r->msgs[lc_idx[i]]);
		y += lc_h[i];
	}
	UI_ClipEnd();
	if (lc_scroll.pos < lc_scroll.max - 1) UI_Pic(Rect(list.x, list.y + list.h - LC_SHADE_H, list.w, LC_SHADE_H), "shade-bottom", 0.8f);
}

// ---------------------------------------------------------------------------
// the panel

// A tab: its region (0: none), its name, whether you're on it, whether something's unread there (the other tab's).
typedef struct { int id; const char *name; qbool on, dot; } lc_tab_t;

// One tab at x on the head: its name (white, underlined in the accent, the
// one you're on), a red dot after it while something's unread there to say; its right.
static float Lc_TabAt(qwl_rect_t head, float x, const lc_tab_t *tb)
{
	qwl_text_t t = THead(LC_TAB_PX, tb->on || UI_Hover() == tb->id ? COL_WHITE : COL_FG_DIM);
	float w, cy = head.y + head.h / 2;
	qbool dot = tb->dot;
	t.track = 0.06f;
	w = UI_TextWidth(t, tb->name);
	UI_TextAt(x, cy - UI_CapHeight(t) / 2, t, tb->name);
	if (tb->on) UI_Fill(Rect(x, head.y + head.h - LC_TAB_LINE, w, LC_TAB_LINE), COL_ACCENT);
	if (dot) UI_Circle(x + w + LC_DOT_GAP, cy - UI_CapHeight(t) / 2, LC_DOT_R, COL_LOSS);
	if (tb->id) UI_Region(tb->id, Rect(x - LC_TAB_HIT, head.y, w + LC_DOT_GAP + 2 * LC_TAB_HIT, head.h));   // (its dot's room in it)
	return x + w + (dot ? LC_DOT_GAP + LC_DOT_R : 0);
}

// The chat's glyph, then TEAM and ALL along the head (a duel's: ALL CHAT alone).
static void Lc_Tabs(qwl_rect_t head, const qwl_room_chat_t *r)
{
	lc_tab_t team = { HIT_LC_TEAM, "TEAM", false, false }, all = { HIT_LC_ALL, "ALL", false, false };
	lc_tab_t duel = { 0, "ALL CHAT", true, false };
	float x = head.x + LC_PAD + LC_GLYPH_W + LC_GLYPH_GAP;
	UI_PicTint(Rect(head.x + LC_PAD, head.y + (head.h - LC_GLYPH_H) / 2, LC_GLYPH_W, LC_GLYPH_H), "icon-feedback", COL_FG_2, 1.0f);
	if (!Lc_HasTeam()) {
		Lc_TabAt(head, x, &duel);
		return;
	}
	team.on = !lc.all;
	team.dot = r->unread[1] > 0 && lc.all;
	all.on = lc.all;
	all.dot = r->unread[0] > 0 && !lc.all;
	x = Lc_TabAt(head, x, &team) + LC_TAB_GAP;
	Lc_TabAt(head, x, &all);
	if (UI_Hover() == HIT_LC_TEAM || UI_Hover() == HIT_LC_ALL) UI_Tooltip("Your team's chat, or everyone's (TAB)");
}

// The field and SEND at the foot.
static void Lc_Foot(qwl_rect_t foot)
{
	qwl_rect_t field = Rect(foot.x + LC_PAD, foot.y + (foot.h - LC_FIELD_H) / 2, foot.w - 2 * LC_PAD, LC_FIELD_H), send;
	int len = (int)strlen(lc_edit.text);
	qbool hot;
	send = RCutRight(&field, LC_SEND_W, LC_SEND_GAP);
	UI_TextFieldPx(LC_TEXT_PX);
	UI_TextField(HIT_LC_FIELD, field, &lc_edit, Lc_ToAll() ? "Say something to everyone..." : "Say something to your team...",
	             lc.focus, FIELD_PLAIN);
	hot = UI_Hover() == HIT_LC_SEND;
	UI_NineSliceTint(send, 8, "rr-white", len ? (hot ? COL_ACCENT_HOT : COL_ACCENT) : COL_SURFACE_3, 1.0f);
	UI_PicTint(RCentered(send, LC_SEND_ICON, LC_SEND_ICON), "icon-chevron", len ? COL_WHITE : COL_FG_FAINT, 1.0f);
	if (len) UI_Region(HIT_LC_SEND, send);
}

void LobbyChat_Draw(float clear_y, float e)
{
	const qwl_match_frame_t *mf = Match_Frame();
	const qwl_mm_t *mt = Match_Session();
	const qwl_room_chat_t *r;
	float dt = (float)bound(0, UI_Now() - lc.drawn, 0.1), o, h;
	float foot_y = Room_LobbyRowY() + ROOM_VOICE_H;   // (the lobby's bottom row's foot; the panel in the queue box's place)
	qwl_rect_t p, head, foot;
	int sid = mt ? mt->session_id : -1;
	if (e <= 0) return;   // (not in yet: nothing to press, nothing read)
	if (!mt) Lc_MockThink();
	r = Lc_Room();
	h = bound((float)LC_PANEL_MIN, foot_y - clear_y - LC_CLEAR, (float)LC_PANEL_H);   // (as tall as there's room for under that line)
	p = Rect(mf->queue_box.x, foot_y - h + ROOM_SIDE_SLIDE * (1 - e), mf->queue_box.w, h);
	head = Rect(p.x, p.y, p.w, LC_HEAD_H);
	foot = Rect(p.x, p.y + p.h - LC_FOOT_H, p.w, LC_FOOT_H);
	if (sid != lc.session_id) {   // another lobby: afresh, on TEAM, what's been said in it already heard
		lc.session_id = sid;
		lc.all = lc.focus = false;
		lc.heard = r->received;
		CEditBox_Init(&lc_edit, QWL_CHAT_INPUT_MAX, QWL_CHAT_INPUT_MAX);
		Lc_Fresh();
	}
	if (r->received > lc.heard) Sound_Play(QWL_SND_DM);   // something new said
	lc.heard = r->received;
	lc.drawn = UI_Now();
	o = PushAlpha(e);
	UI_Drop(p, 18, 0.8f);
	UI_Box(p, COL_ROW);
	UI_Backdrop(HIT_LC_PANEL, p);
	Lc_Tabs(head, r);
	UI_Fill(Rect(head.x + LC_PAD, head.y + head.h, head.w - 2 * LC_PAD, 1), COL_RULE_FAINT);
	Lc_List(Rect(p.x, head.y + head.h + 1, p.w, p.h - LC_HEAD_H - LC_FOOT_H - 1), r, dt);
	Lc_Foot(foot);
	Lc_Read(r);
	PopAlpha(o);
}

// ---------------------------------------------------------------------------
// input

static qbool Lc_Up(void)
{
	return UI_Now() - lc.drawn < LC_RECENT;
}

qbool LobbyChat_Click(int id)
{
	lc.focus = id == HIT_LC_FIELD || id == HIT_LC_SEND;
	if (id == HIT_LC_SEND) Lc_Say();
	else if (id == HIT_LC_TEAM || id == HIT_LC_ALL) Lc_Tab(id == HIT_LC_ALL);
	else if (id != HIT_LC_PANEL && id != HIT_LC_LIST && id != HIT_LC_FIELD) return false;
	return true;
}

// While the lobby's up: ENTER gives the field the keys (but where ENTER
// tries its server again); then ENTER says it, TAB swaps the tabs, ESC lets
// go. The wheel over the list scrolls it. The lobby gone, or an arranged
// match's dialog over it (its keys its own): none of them, the field let go.
qbool LobbyChat_Key(int key, wchar unichar)
{
	if (!Lc_Up() || Arranged_DialogUp()) {
		lc.focus = false;
		return false;
	}
	if ((key == K_MWHEELUP || key == K_MWHEELDOWN) && UI_Hover() == HIT_LC_LIST) {
		UI_ScrollBy(&lc_scroll, key == K_MWHEELUP ? -LC_WHEEL : LC_WHEEL);
		return true;
	}
	if (!lc.focus) {
		if ((key != K_ENTER && key != KP_ENTER) || Match_JoinError()[0]) return false;
		lc.focus = true;
		return true;
	}
	if (key == K_MOUSE1 || key == K_MOUSE2) return false;   // (clicks: the regions')
	if (key == K_ENTER || key == KP_ENTER) Lc_Say();
	else if (key == K_ESCAPE) lc.focus = false;
	else if (key == K_TAB) Lc_Tab(!lc.all);
	else CEditBox_Key(&lc_edit, key, unichar);
	return true;
}

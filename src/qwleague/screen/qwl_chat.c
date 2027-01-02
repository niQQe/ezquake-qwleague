/*
QWLeague screen — direct messages: a conversation with a friend, in the
friends' side panel in place of its list (qwl_friends.c steps in and out of
it, and draws the panel's head and frame round it).

Under the head, BACK to the list; then the messages, theirs on the left and
yours on the right, the latest at the foot (it stays there as they come,
unless you've scrolled up to read); a run of one side's begun by its name
over it and its portrait beside it (theirs at the left, yours at the right);
under each, its time, and under yours
how it went: SENDING, SENT, or NOT DELIVERED (they weren't connected; too
fast; you're appearing offline; no answer) with RETRY. At the foot the field: ENTER sends, its count
coming up as it nears the cap. A friend who's offline, or the event stream
not up, says so over the field: what you send may not arrive, or theirs may
not reach you.

The conversations are the API's (qwl_api_chat.c): this session's only, in
memory, gone with the client. A friend's message you can't see toasts
(Chat_Watch: one a conversation every few seconds at most), its REPLY
opening it here. Out of the panel, the conversations sit down the
screen's right as chat heads (qwl_friends.c's, from Chat_List).

qwl_mock_chat puts example conversations in (their chat heads, and one
with each state a message can be in), for the examples' friends
(qwl_mock_friends); nothing in them is sent.
*/

#include "qwl_menu.h"

#define CH_COUNT_FROM (QWL_CHAT_INPUT_MAX - 60)   // the field's count shows from here (it takes QWL_CHAT_INPUT_MAX)
#define CH_AVATAR_LEN 64                    // their portrait's avatar id, its NUL (the friends list's fits)

enum {
	HIT_CH_BACK = QWL_HITS_CHAT, HIT_CH_FIELD, HIT_CH_SEND, HIT_CH_LIST,
	HIT_CH_RETRY0, HIT_CH_RETRY_LAST = HIT_CH_RETRY0 + QWL_CHAT_MSGS - 1,   // a message of yours that didn't go: again
	HIT_CH_END
};
typedef char ch_hits_fit[HIT_CH_END <= QWL_HITS_CHAT + 1000 ? 1 : -1];   // its ids stay in its own thousand

#define CH_TOP_H     WP(46)    // BACK, and the gap under it
#define CH_FOOT_H    WP(92)    // the note, the field, the gap under it
#define CH_FIELD_H   WP(42)
#define CH_SEND_W    WP(42)
#define CH_PAD_X     WP(14)    // a bubble's text in from its sides...
#define CH_PAD_Y     WP(11)    // ...its top and foot
#define CH_LINE_H    WP(19)    // a line of a message
#define CH_META_H    WP(20)    // the time (and how it went) under a bubble
#define CH_GAP       WP(8)     // between one message and the next
#define CH_SIDE      WP(24)    // the messages in from the panel's sides
#define CH_WIDE      0.78f     // a bubble's widest, of the column (its portraits' gutter off)
#define CH_AV        WP(30)    // a run's portrait, beside its first bubble...
#define CH_AV_GAP    WP(10)    // ...this far off it (the gutter every bubble keeps)
#define CH_NAME_H    WP(22)    // ...its name over it
#define CH_TOAST_GAP 6.0       // seconds between a conversation's toasts

// The conversation as drawn: the API's copy, each message's bubble measured
// (for the column's width), rebuilt when either changes. head: the name's
// line over a run's first message (0: not one).
typedef struct { float w, h, head; } ch_box_t;

static int  ch_peer;              // whose conversation is open (0: none): kept over a live reload, with...
static char ch_name[QWL_CHAT_NAME]; // ...their name as the list had it, and their portrait (its avatar id: "" none)
static char ch_avatar[CH_AVATAR_LEN];
TRANSIENT static CEditBox          ch_edit;
TRANSIENT static qwl_chat_thread_t ch_thread;       // the API's copy (~125 KB: here, not on the stack)
TRANSIENT static ch_box_t          ch_box[QWL_CHAT_MSGS];
TRANSIENT static int               ch_box_gen = -1; // ...as of this thread gen and column width
TRANSIENT static float             ch_box_w;
TRANSIENT static float             ch_box_total;    // the column's height, every message
TRANSIENT static int               ch_box_peer;
TRANSIENT static int               ch_count;        // messages when last drawn (-1: just opened)
TRANSIENT static qwl_chat_list_t   ch_api;          // the API's copy (rebuilt only when newer)...
TRANSIENT static qwl_chat_list_t   ch_list;         // ...the conversations from it (the unread, the toasts), the examples after...
TRANSIENT static int               ch_list_gen = -1, ch_list_mock_gen;   // ...as of this copy's gen and the examples' (ch_mock_gen)
TRANSIENT static struct { int peer_id, received; double toast_at; } ch_seen[QWL_CHAT_PEERS];   // what's been toasted
TRANSIENT static qbool             ch_watching;     // ch_seen filled once (a live reload doesn't toast what was there)
TRANSIENT static qbool             ch_mock;         // qwl_mock_chat
TRANSIENT static int               ch_mock_gen;

// ---------------------------------------------------------------------------
// the conversation

// An example conversation (qwl_mock_chat), for one of the examples' friends:
// every state a message can be in.
static void Ch_MockFill(qwl_chat_thread_t *th, int peer_id, const char *name)
{
	static const struct { qwl_chat_status_t status; int ago; const char *text; } ex[] = {
		{ QWL_CHAT_IN,      600, "gg, that last map was close" },
		{ QWL_CHAT_SENT,    560, "it was! your rl on the stairs though..." },
		{ QWL_CHAT_IN,      540, "practice 4on4 tonight? we need a fourth for the dm3 runs, starting around nine if everyone shows" },
		{ QWL_CHAT_OFFLINE, 300, "sure, ping me" },
		{ QWL_CHAT_FAILED,  120, "you around?" },
		{ QWL_CHAT_SENDING,   0, "on my way to queue" },
	};
	int i, n = (int)(sizeof(ex) / sizeof(ex[0]));
	double now = (double)time(NULL);
	if (th->peer_id == peer_id && th->gen == ch_mock_gen) return;
	memset(th, 0, sizeof(*th));
	th->gen = ch_mock_gen;
	th->peer_id = peer_id;
	strlcpy(th->peer, name, sizeof(th->peer));
	for (i = 0; i < n && i < QWL_CHAT_MSGS; i++) {
		th->msgs[i].status = ex[i].status;
		th->msgs[i].at = now - ex[i].ago;
		snprintf(th->msgs[i].client_id, sizeof(th->msgs[i].client_id), "mock-%d", i);
		strlcpy(th->msgs[i].text, ex[i].text, sizeof(th->msgs[i].text));
	}
	th->count = i;
}

static const qwl_chat_thread_t *Ch_Thread(void)
{
	if (ch_peer < 0 && ch_mock) Ch_MockFill(&ch_thread, ch_peer, ch_name);
	else QWL_API_ChatThread(ch_peer, &ch_thread);
	return &ch_thread;
}

static qwl_text_t Ch_TextStyle(void)
{
	return TBody(WP(13), COL_FG);
}

static qbool Ch_Mine(const qwl_chat_msg_t *m)
{
	return m->status != QWL_CHAT_IN;
}

// Each message's bubble measured for a column w wide (its portraits' gutter
// off), a run's first with its name's line over it, and their heights added
// up: only when the conversation or the width changed.
static void Ch_Measure(const qwl_chat_thread_t *th, float w)
{
	qwl_text_t t = Ch_TextStyle();
	float most = (w - CH_AV - CH_AV_GAP) * CH_WIDE - 2 * CH_PAD_X;
	int i;
	if (ch_box_gen == th->gen && ch_box_peer == th->peer_id && ch_box_w == w) return;
	ch_box_gen = th->gen;
	ch_box_peer = th->peer_id;
	ch_box_w = w;
	ch_box_total = 0;
	for (i = 0; i < th->count; i++) {
		const char *s = th->msgs[i].text;
		float tw = UI_TextWidth(t, s);
		ch_box[i].w = (tw <= most ? tw : most) + 2 * CH_PAD_X;
		ch_box[i].h = (tw <= most ? CH_LINE_H : UI_ParagraphHeight(t, most, CH_LINE_H, s)) + 2 * CH_PAD_Y;
		ch_box[i].head = !i || Ch_Mine(&th->msgs[i]) != Ch_Mine(&th->msgs[i - 1]) ? CH_NAME_H : 0;
		ch_box_total += ch_box[i].head + ch_box[i].h + CH_META_H + CH_GAP;
	}
}

// What's said under one of yours: how it went; and whether it can be sent again.
static const char *Ch_StatusWords(qwl_chat_status_t s, color_t *c, qbool *retry)
{
	*retry = s == QWL_CHAT_OFFLINE || s == QWL_CHAT_SLOW || s == QWL_CHAT_GHOST || s == QWL_CHAT_FAILED;
	*c = *retry ? COL_LOSS : COL_FG_FAINT;
	switch (s) {
	case QWL_CHAT_IN:      return "";
	case QWL_CHAT_SENDING: return "SENDING...";
	case QWL_CHAT_SENT:    return "SENT";
	case QWL_CHAT_OFFLINE: return "NOT DELIVERED  -  OFFLINE";
	case QWL_CHAT_SLOW:    return "NOT SENT  -  TOO FAST";
	case QWL_CHAT_GHOST:   return "NOT SENT  -  YOU APPEAR OFFLINE";
	case QWL_CHAT_FAILED:  return "NOT SENT";
	}
	return "";
}

// A run of one side's messages begun, its top at y: the name over its first
// (theirs at the left, yours at the right), the portrait beside it, level
// with its top.
static void Ch_Who(qwl_rect_t col, float y, qbool mine)
{
	const qwl_me_t *me = Me_Now();
	qwl_text_t nt = TName(WP(10), mine ? COL_FG_2 : COL_WHITE);
	const char *name = QwPlain(mine ? me->username : ch_name), *avatar = mine ? me->avatar_id : ch_avatar;
	float in = CH_AV + CH_AV_GAP, nw;
	nt.track = 0.25f;
	nw = UI_TextWidth(nt, name);
	nw = min(nw, col.w - 2 * in);
	UI_TextFit(mine ? col.x + col.w - in - nw : col.x + in, y + (CH_NAME_H - UI_CapHeight(nt)) / 2 - WP(2), nt, nw, name);
	UI_Avatar(Rect(mine ? col.x + col.w - CH_AV : col.x, y + CH_NAME_H, CH_AV, CH_AV), avatar[0] ? avatar : NULL, 1.0f);
}

// One message, its top at y: a run's first, who's saying it (Ch_Who); its
// bubble (theirs on the left, yours on the right, in the accent, both in
// from the portraits' gutter), its words wrapped in it; under it its time,
// and yours how it went.
static void Ch_Message(qwl_rect_t col, float y, const qwl_chat_msg_t *m, const ch_box_t *b, int i)
{
	qbool mine = Ch_Mine(m), retry;
	float in = CH_AV + CH_AV_GAP;
	qwl_rect_t r = Rect(mine ? col.x + col.w - in - b->w : col.x + in, y + b->head, b->w, b->h);
	qwl_text_t t = Ch_TextStyle(), mt = TLabel(WP(8), COL_FG_FAINT);
	color_t sc;
	const char *said = Ch_StatusWords(m->status, &sc, &retry), *when = FmtDate(m->at, "%H:%M");
	char meta[96];
	float mw;

	if (b->head > 0) Ch_Who(col, y, mine);
	if (mine) UI_NineSliceTint(r, WP(12), "rr-white", m->status == QWL_CHAT_SENT ? COL_ACCENT_DEEP : COL_SURFACE_3, 1.0f);
	else UI_NineSlice(r, WP(12), "rr-surface-row", 1.0f);
	if (!mine) t.color = COL_WHITE;
	UI_Paragraph(r.x + CH_PAD_X, r.y + CH_PAD_Y + (CH_LINE_H - UI_CapHeight(t)) / 2, t, r.w - 2 * CH_PAD_X + 1, CH_LINE_H, m->text);

	mt.track = 0.22f;
	if (!mine || !said[0]) strlcpy(meta, when, sizeof(meta));
	else snprintf(meta, sizeof(meta), "%s  -  %s", when, said);
	mw = UI_TextWidth(mt, meta);
	y = r.y + r.h + WP(10) - UI_CapHeight(mt) / 2;
	if (!mine) {
		UI_TextAt(r.x + WP(4), y, mt, meta);
		return;
	}
	mt.color = sc;
	if (retry) {   // RETRY after it, pressable
		qwl_text_t rt = TLabel(WP(8), UI_Hover() == HIT_CH_RETRY0 + i ? COL_WHITE : COL_ACCENT_HOT);
		float rw;
		rt.track = 0.22f;
		rw = UI_TextWidth(rt, "RETRY");
		UI_TextAt(r.x + r.w - WP(4) - rw, y, rt, "RETRY");
		UI_Region(HIT_CH_RETRY0 + i, Rect(r.x + r.w - WP(10) - rw, r.y + r.h + WP(2), rw + WP(12), CH_META_H - WP(2)));
		UI_TextAt(r.x + r.w - WP(4) - rw - WP(14) - mw, y, mt, meta);
	}
	else UI_TextAt(r.x + r.w - WP(4) - mw, y, mt, meta);
}

// Nothing said yet: who it's with, and what lasts how long.
static void Ch_Empty(qwl_rect_t r)
{
	qwl_text_t h = THead(WP(16), COL_FG_2), b = TBody(WP(12.5f), COL_FG_DIM);
	h.upper = false;   // (its words in caps as written: the nickname in them as it is)
	UI_PicTint(RCentered(Rect(r.x, r.y + WP(40), r.w, WP(48)), WP(30), WP(30)), "icon-feedback", COL_FG_FAINT, 1.0f);
	UI_TextBox(Rect(r.x, r.y + WP(108), r.w, 0), h, HA_CENTER, VA_TOP, va("SAY HI TO %s", QwPlain(ch_name)));
	UI_ParagraphCentred(r.x + r.w / 2, r.y + WP(108) + UI_CapHeight(h) + WP(18), b, r.w - WP(80), WP(18), 3,
	                    "Messages reach them while they're online, and last until you close the client.");
}

// The messages in the panel's scroll, the latest at the foot: kept there as
// they come while you're there, or when it's yours; scrolled up to read,
// theirs wait below.
static void Ch_Messages(qwl_rect_t list, const qwl_chat_thread_t *th, qwl_scroll_t *scroll, float dt, float e)
{
	qwl_rect_t col = Rect(list.x + CH_SIDE, list.y, list.w - 2 * CH_SIDE, list.h);
	qbool at_foot = scroll->to >= scroll->max - WP(4);
	float y, o;
	int i;

	Ch_Measure(th, col.w);
	scroll->max = max(0.0f, ch_box_total + WP(12) - list.h);
	if (th->count != ch_count) {
		qbool mine = th->count > 0 && Ch_Mine(&th->msgs[th->count - 1]);
		if (ch_count < 0 || at_foot || mine) scroll->to = scroll->max;
		if (ch_count < 0) scroll->pos = scroll->to;   // (just opened: there at once)
		ch_count = th->count;
	}
	UI_ScrollStep(scroll, dt);
	UI_Backdrop(HIT_CH_LIST, list);
	if (!th->count) {
		Ch_Empty(list);
		return;
	}
	o = PushAlpha(e);
	UI_ClipBegin(list);
	y = list.y + max(0.0f, list.h - ch_box_total - WP(12)) - scroll->pos + WP(6);   // (a short one sits at the foot)
	for (i = 0; i < th->count; i++) {
		float h = ch_box[i].head + ch_box[i].h + CH_META_H + CH_GAP;
		if (y + h > list.y && y < list.y + list.h) Ch_Message(col, y, &th->msgs[i], &ch_box[i], i);
		y += h;
	}
	UI_ClipEnd();
	PopAlpha(o);
	// (by where it's headed, not where it is: a new message glides it down to
	// the foot, and that glide isn't scrolled up)
	if (scroll->to < scroll->max - 1) UI_Pic(Rect(list.x, list.y + list.h - WP(48), list.w, WP(48)), "shade-bottom", 0.9f);
}

// The foot: a note when what's sent or said may not arrive, the field, SEND,
// and the count as the field nears its cap.
static void Ch_Foot(qwl_rect_t foot, qbool online)
{
	qwl_text_t nt = TLabel(WP(8.5f), COL_FG_DIM), ct = TLabel(WP(8), COL_FG_FAINT);
	qwl_events_state_t ev = QWL_API_EventsState();
	qwl_rect_t row = Rect(foot.x + CH_SIDE, foot.y + WP(30), foot.w - 2 * CH_SIDE, CH_FIELD_H), field, send;
	int len = (int)strlen(ch_edit.text);
	const char *note = "";
	qbool hot;

	nt.track = ct.track = 0.25f;
	nt.upper = false;   // (the notes written in caps: a nickname in one as it is)
	if (ch_peer > 0 && ev != QWL_EVENTS_LIVE) {
		nt.color = COL_LOSS;
		note = ev == QWL_EVENTS_REFUSED ? "SIGN IN AGAIN TO GET MESSAGES" : "RECONNECTING  -  MESSAGES TO YOU MAY NOT ARRIVE";
	}
	else if (!online) note = va("%s IS OFFLINE  -  MESSAGES WON'T ARRIVE", QwPlain(ch_name));
	UI_TextFit(row.x + WP(4), foot.y + WP(15) - UI_CapHeight(nt) / 2, nt, row.w - WP(8), note);

	field = row;
	send = RCutRight(&field, CH_SEND_W, WP(8));
	UI_TextField(HIT_CH_FIELD, field, &ch_edit, va("Message %s", QwPlain(ch_name)), true, FIELD_PLAIN);
	hot = UI_Hover() == HIT_CH_SEND;
	UI_NineSliceTint(send, WP(10), "rr-white", len ? (hot ? COL_ACCENT_HOT : COL_ACCENT) : COL_SURFACE_3, 1.0f);
	UI_PicTint(RCentered(send, WP(18), WP(18)), "icon-chevron", len ? COL_WHITE : COL_FG_FAINT, 1.0f);
	if (len) UI_Region(HIT_CH_SEND, send);
	if (len >= CH_COUNT_FROM) {
		const char *count = va("%d / %d", len, QWL_CHAT_INPUT_MAX);
		ct.color = len >= QWL_CHAT_INPUT_MAX ? COL_LOSS : COL_FG_DIM;
		UI_TextAt(field.x + field.w - WP(4) - UI_TextWidth(ct, count), row.y + row.h + WP(10) - UI_CapHeight(ct) / 2, ct, count);
	}
}

void Chat_Draw(qwl_rect_t body, float t, float dt, qbool online, qwl_scroll_t *scroll)
{
	const qwl_chat_thread_t *th = Ch_Thread();
	qwl_rect_t rest = body, top, list, foot;
	qwl_text_t bt = TLabel(WP(9), UI_Hover() == HIT_CH_BACK ? COL_WHITE : COL_FG_DIM);
	float e = Stagger(t, 1, 0.04f, 0.4f), bw;

	top = RCutTop(&rest, CH_TOP_H, 0);
	foot = Rect(rest.x, rest.y + rest.h - CH_FOOT_H, rest.w, CH_FOOT_H);
	list = Rect(rest.x, rest.y, rest.w, rest.h - CH_FOOT_H);

	bt.track = 0.3f;
	bw = UI_TextWidth(bt, "FRIENDS");
	UI_PicTint(Rect(top.x + CH_SIDE, top.y + WP(18), WP(12), WP(12)), "icon-chevron-left", bt.color, 1.0f);
	UI_TextAt(top.x + CH_SIDE + WP(18), top.y + WP(24) - UI_CapHeight(bt) / 2, bt, "FRIENDS");
	UI_Region(HIT_CH_BACK, Rect(top.x + CH_SIDE - WP(6), top.y + WP(10), bw + WP(30), WP(28)));
	UI_Fill(Rect(top.x + CH_SIDE, top.y + top.h - 1, top.w - 2 * CH_SIDE, 1), COL_RULE_FAINT);

	Ch_Messages(list, th, scroll, dt, e);
	UI_Fill(Rect(foot.x + CH_SIDE, foot.y, foot.w - 2 * CH_SIDE, 1), COL_RULE_FAINT);
	Ch_Foot(foot, online || ch_peer < 0);
	if (ch_peer > 0 && Chat_Unread(ch_peer) > 0) QWL_API_ChatRead(ch_peer);   // (it's in front of you: read)
}

// ---------------------------------------------------------------------------
// the conversations: unread, toasts

// qwl_mock_chat: example conversations after the API's, with the examples'
// friends (qwl_mock_friends: their portraits).
static void Ch_MockList(qwl_chat_list_t *L)
{
	static const struct { int id, unread; qbool mine; const char *name, *last; } ex[] = {
		{ -1, 2, false, "Milton",   "practice 4on4 tonight?" },
		{ -2, 0, true,  "ParadokS", "gg, that last map was close" },
		{ -3, 1, false, "Grisling", "you around?" },
	};
	int i;
	for (i = 0; i < (int)(sizeof(ex) / sizeof(ex[0])) && L->count < QWL_CHAT_PEERS; i++) {
		qwl_chat_peer_t *p = &L->items[L->count++];
		memset(p, 0, sizeof(*p));
		p->peer_id = ex[i].id;
		strlcpy(p->peer, ex[i].name, sizeof(p->peer));
		p->unread = ex[i].unread;
		p->received = ex[i].unread + 1;
		p->last_mine = ex[i].mine;
		strlcpy(p->last, ex[i].last, sizeof(p->last));
		L->unread += p->unread;
	}
}

const qwl_chat_list_t *Chat_List(void)
{
	QWL_API_ChatList(&ch_api);
	if (ch_list_gen == ch_api.gen && ch_list_mock_gen == ch_mock_gen) return &ch_list;   // (unchanged: no copy)
	ch_list_gen = ch_api.gen;
	ch_list_mock_gen = ch_mock_gen;
	ch_list = ch_api;
	if (ch_mock) Ch_MockList(&ch_list);
	return &ch_list;
}

int Chat_Unread(int peer_id)
{
	const qwl_chat_list_t *L = Chat_List();
	int i;
	for (i = 0; i < L->count; i++) {
		if (L->items[i].peer_id == peer_id) return L->items[i].unread;
	}
	return 0;
}

int Chat_UnreadAll(void)
{
	return Chat_List()->unread;
}

static qbool Ch_Listed(const qwl_chat_list_t *L, int peer_id)
{
	int i;
	for (i = 0; i < L->count; i++) {
		if (L->items[i].peer_id == peer_id) return true;
	}
	return false;
}

qbool Chat_Has(int peer_id)
{
	return Ch_Listed(Chat_List(), peer_id);
}

// A friend's message you can't see (its conversation isn't the one open in
// a panel that shows): a toast, a conversation's at most every CH_TOAST_GAP.
void Chat_Watch(qbool shown)
{
	const qwl_chat_list_t *L = Chat_List();
	int i, j;
	for (i = 0; i < L->count; i++) {
		const qwl_chat_peer_t *p = &L->items[i];
		for (j = 0; j < QWL_CHAT_PEERS && ch_seen[j].peer_id != p->peer_id; j++) {}
		if (j == QWL_CHAT_PEERS) {   // new here: the slot of one no longer listed
			for (j = 0; j < QWL_CHAT_PEERS && ch_seen[j].peer_id && Ch_Listed(L, ch_seen[j].peer_id); j++) {}
			if (j == QWL_CHAT_PEERS) continue;   // (can't be: the list holds at most as many)
			ch_seen[j].peer_id = p->peer_id;
			ch_seen[j].received = ch_watching ? 0 : p->received;
			ch_seen[j].toast_at = -100;
		}
		if (p->received <= ch_seen[j].received) {
			ch_seen[j].received = p->received;   // (fewer: another account's)
			continue;
		}
		if ((shown && ch_peer == p->peer_id) || curtime - ch_seen[j].toast_at < CH_TOAST_GAP) {
			if (shown && ch_peer == p->peer_id) ch_seen[j].received = p->received;
			continue;
		}
		Notify_Message(p->peer_id, p->peer, p->last);
		ch_seen[j].received = p->received;
		ch_seen[j].toast_at = curtime;
	}
	ch_watching = true;
}

// ---------------------------------------------------------------------------
// opening, input

void Chat_Open(int peer_id, const char *name, const char *avatar)
{
	ch_peer = peer_id;
	strlcpy(ch_name, name, sizeof(ch_name));
	strlcpy(ch_avatar, avatar, sizeof(ch_avatar));
	CEditBox_Init(&ch_edit, QWL_CHAT_INPUT_MAX, QWL_CHAT_INPUT_MAX);
	ch_count = -1;   // (drawn first: at the foot at once)
	ch_box_gen = -1;
}

void Chat_Close(void)
{
	ch_peer = 0;
}

qbool Chat_IsOpen(void)
{
	return ch_peer != 0;
}

int Chat_Peer(void)
{
	return ch_peer;
}

const char *Chat_Name(void)
{
	return ch_name;
}

static void Ch_Send(void)
{
	if (!ch_edit.text[0]) return;
	if (ch_peer < 0) {   // an example's: nothing goes anywhere
		CEditBox_Init(&ch_edit, QWL_CHAT_INPUT_MAX, QWL_CHAT_INPUT_MAX);
		Sound_Play(QWL_SND_TICK);
		return;
	}
	if (!QWL_API_ChatSend(ch_peer, ch_name, ch_edit.text)) return;   // (only blanks, or signed out: the field keeps it)
	CEditBox_Init(&ch_edit, QWL_CHAT_INPUT_MAX, QWL_CHAT_INPUT_MAX);   // (it shows next frame, and the view follows it down)
	Sound_Play(QWL_SND_TICK);
}

qbool Chat_Click(int id)
{
	if (!ch_peer) return false;
	if (id == HIT_CH_BACK) {
		Chat_Close();
		Sound_Play(QWL_SND_BACK);
	}
	else if (id == HIT_CH_SEND) Ch_Send();
	else if (id >= HIT_CH_RETRY0 && id <= HIT_CH_RETRY_LAST) {
		int i = id - HIT_CH_RETRY0;
		if (i < ch_thread.count && ch_peer > 0) QWL_API_ChatRetry(ch_peer, ch_thread.msgs[i].client_id);
		Sound_Play(QWL_SND_TICK);
	}
	else if (id != HIT_CH_FIELD && id != HIT_CH_LIST) return false;
	return true;
}

// The field always has the keys while it's open (the panel scrolls first:
// the wheel, up and down): ENTER sends, ESC goes back to the list.
qbool Chat_Key(int key, wchar unichar)
{
	if (!ch_peer) return false;
	if (key == K_ENTER || key == KP_ENTER) Ch_Send();
	else if (key == K_ESCAPE) {
		Chat_Close();
		Sound_Play(QWL_SND_BACK);
	}
	else CEditBox_Key(&ch_edit, key, unichar);
	return true;
}

void Chat_Persist(qwl_persist_t *p)
{
	PERSIST(p, ch_peer);
	PERSIST(p, ch_name);
	PERSIST(p, ch_avatar);
}

// qwl_mock_chat [0|1]: the example conversation (for the examples' friends)
qbool Chat_Command(const char *name)
{
	if (strcmp(name, "qwl_mock_chat")) return false;
	ch_mock = Cmd_Argc() > 1 ? atoi(Cmd_Argv(1)) != 0 : !ch_mock;
	ch_mock_gen--;   // (made afresh; never a gen the API's could be: those count up from 0)
	return true;
}

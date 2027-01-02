/*
QWLeague screen — friends, the web's drawer as a side panel (Draw_SidePanel):
the button right of the bell opens it, over whatever page is up.

At the top a search: a name (two letters or more) finds players, each with a
way to their profile and a + to ask them (a tick when they're a friend
already); how the asking went shows under it a few seconds. Under it, in the
scroll: who asks to be your friend (REQUESTS: accept, decline), then your
friends, ONLINE then OFFLINE in the server's order (in a game, queueing, on,
then by name) — each one's portrait with their presence on its corner, their
name, what they're doing. A row opens their profile; its cross, under the
pointer, asks to remove them (pressed again: gone).

A request that arrives while you're elsewhere toasts (qwl_notify.c), its
button opening this. A row's speech bubble opens your conversation with
them here, in place of the list (qwl_chat.c), its count their messages
you haven't read; a message's toast opens it too. It shows while they're
online, or when you've a conversation with them to read: a message to one
who's offline couldn't arrive.

With the panel shut, your conversations sit down the screen's right as
chat heads, a friend's portrait each (the latest at the foot, the lowest
over the queue box's level so what sits level with it stays clear; ringed
in the accent with their unread counted while there's some): pressed, the
panel opens on it; its cross (under the pointer, at its top right) puts it
away till they say something new.

qwl_friends [0|1] opens it; qwl_mock_friends puts examples in (off by
default, the dev client too). Examples are only ever changed here: none of
them is sent to the server.
*/

#include "qwl_menu.h"
#include "qwl_match.h"

#define FR_ROWS    (QWL_FRIENDS_MAX + FR_MOCK_N)
#define FR_REQS    (QWL_FREQ_MAX + FR_MOCK_REQ_N)
#define FR_FIND_N  6       // results shown
#define FR_MOCK_N  6
#define FR_MOCK_REQ_N 1
#define FR_HEADS   5       // chat heads down the screen's right at most (the latest)

enum {
	HIT_FR_SCRIM = QWL_HITS_FRIENDS, HIT_FR_PANEL, HIT_FR_CLOSE, HIT_FR_SEARCH,
	HIT_FR_FIND0, HIT_FR_FIND_LAST = HIT_FR_FIND0 + FR_FIND_N - 1,         // a result: its profile
	HIT_FR_ADD0, HIT_FR_ADD_LAST = HIT_FR_ADD0 + FR_FIND_N - 1,            // ...asking them
	HIT_FR_OK0, HIT_FR_OK_LAST = HIT_FR_OK0 + FR_REQS - 1,                 // a request: accept...
	HIT_FR_NO0, HIT_FR_NO_LAST = HIT_FR_NO0 + FR_REQS - 1,                 // ...decline
	HIT_FR_ROW0, HIT_FR_ROW_LAST = HIT_FR_ROW0 + FR_ROWS - 1,              // a friend: their profile...
	HIT_FR_X0, HIT_FR_X_LAST = HIT_FR_X0 + FR_ROWS - 1,                    // ...removing them...
	HIT_FR_MSG0, HIT_FR_MSG_LAST = HIT_FR_MSG0 + FR_ROWS - 1,              // ...your conversation with them
	HIT_FR_HEAD0, HIT_FR_HEAD_LAST = HIT_FR_HEAD0 + FR_HEADS - 1,          // a chat head: its conversation...
	HIT_FR_HEADX0, HIT_FR_HEADX_LAST = HIT_FR_HEADX0 + FR_HEADS - 1,       // ...its cross: put away
	HIT_FR_END
};
typedef char fr_hits_fit[HIT_FR_END <= QWL_HITS_FRIENDS + 1000 ? 1 : -1];   // its ids stay in its own thousand

#define FR_FIELD_H  WP(42)
#define FR_TOP_H    (FR_FIELD_H + WP(34))   // the search, the line under it
#define FR_SEC_H    WP(34)
#define FR_ROW_H    WP(64)
#define FR_FIND_H   WP(44)
#define FR_AV       WP(44)
#define FR_HEAD_D    WP(58)   // a chat head: a portrait this round...
#define FR_HEAD_NAME WP(16)   // ...their name under it in this much...
#define FR_HEAD_GAP  WP(10)   // ...this far from the next...
#define FR_HEAD_EDGE WP(28)   // ...this far in from the screen's right, the lowest this far over the queue box's level...
#define FR_HEAD_X    WP(24)   // ...its cross this big, on its top right...
#define FR_HEAD_RATE 12.0f    // ...the column easing in and out at this rate (UI_Ease's)
#define FR_BTN      WP(30)
#define FR_EMPTY_H  WP(250)
#define FR_DEBOUNCE 0.25    // seconds the search waits for the typing to stop
#define FR_SAID_S   3.5     // ...how long what came of asking someone stays

static qwl_sidepanel_t        fr_side = { false, 0, -10 };   // the panel: open, its slide, its content's entrance, its scroll (where you are: kept over a live reload)
TRANSIENT static CEditBox     fr_search;
TRANSIENT static qbool        fr_typing;            // the search has the keys
TRANSIENT static char         fr_query[40];         // what it asks for (the typing settled)
TRANSIENT static char         fr_typed[40];         // ...what was typed, and when it last changed
TRANSIENT static double       fr_typed_at;
TRANSIENT static int          fr_arm;               // a friend whose cross was pressed once (0: none): pressed again, they go
TRANSIENT static int          fr_said_gen = -1;     // the asking's answer shown (its gen), and since when
TRANSIENT static double       fr_said_at = -100;
TRANSIENT static int          fr_req_known = -1;    // the newest request seen (-1: not in yet): newer ones toast
TRANSIENT static const qwl_friend_t *fr_row[FR_ROWS];   // row slot -> its friend as drawn (in the list: rebuilt only as a frame draws, after the click)
TRANSIENT static const qwl_freq_t   *fr_req[FR_REQS];   // ...its request
TRANSIENT static char         fr_find[FR_FIND_N][40];
TRANSIENT static qbool        fr_mock;              // qwl_mock_friends: examples in (dev: off, the account's real ones show)
TRANSIENT static struct { int peer_id, received; } fr_away[QWL_CHAT_PEERS];   // a chat head put away: its received then (more: back)...
TRANSIENT static int          fr_away_for;          // ...the account's (its id: another signed in, none are)
TRANSIENT static int          fr_head[FR_HEADS];    // a head's conversation, by its hit, this frame
TRANSIENT static float        fr_heads_k;           // the heads in (out while the panel's up)
TRANSIENT static qwl_friend_t fr_mocks[FR_MOCK_N];
TRANSIENT static int          fr_mock_n = -1;       // -1: not made yet
TRANSIENT static qwl_freq_t   fr_mock_reqs[FR_MOCK_REQ_N];
TRANSIENT static int          fr_mock_req_n;
TRANSIENT static int          fr_mock_gen;

// Your friends as the panel shows them: the server's, the examples after
// (when they're in), each side's online first; and the requests to you.
typedef struct { qwl_ladder_state_t state; char error[QWL_ERROR_LEN]; int count, online; qwl_friend_t items[FR_ROWS]; } fr_list_t;
typedef struct { int count; qwl_freq_t items[FR_REQS]; } fr_reqs_t;
TRANSIENT static qwl_friends_t fr_snap;              // the API's lists (copied only when newer)...
TRANSIENT static qwl_freqs_t   fr_req_snap;
TRANSIENT static fr_list_t     fr_list;              // ...the panel's, built from them...
TRANSIENT static fr_reqs_t     fr_reqs;
TRANSIENT static int           fr_list_seen[2] = { -1, -1 }, fr_reqs_seen[2] = { -1, -1 };   // ...as of these (Side_Changed)
TRANSIENT static qwl_find_t    fr_find_snap;         // the search's answer

// ---------------------------------------------------------------------------
// the lists

static void Fr_MockMake(void)
{
	static const struct { const char *name, *avatar, *mode, *kind, *queue; qbool online, away; } ex[FR_MOCK_N] = {
		{ "Milton",    "avatar-14", "4on4at", "tournament", "",          true,  false },
		{ "ParadokS",  "avatar-3",  "1on1",   "queue",      "",          true,  false },
		{ "Grisling",  "avatar-22", "",       "",           "1on1,2on2", true,  false },
		{ "wimpeeh",   "avatar-9",  "",       "",           "",          true,  true  },
		{ "bernkaoch", "avatar-31", "",       "",           "",          false, false },
		{ "Zero",      "default-2", "",       "",           "",          false, false },
	};
	int i;
	for (i = 0; i < FR_MOCK_N; i++) {
		qwl_friend_t *f = &fr_mocks[i];
		memset(f, 0, sizeof(*f));
		f->user_id = -1 - i;   // examples: negative ids, never sent to the server
		strlcpy(f->username, ex[i].name, sizeof(f->username));
		strlcpy(f->avatar, ex[i].avatar, sizeof(f->avatar));
		f->in_game = ex[i].mode[0] != 0;
		f->queueing = ex[i].queue[0] != 0;
		f->online = ex[i].online;
		f->away = ex[i].away;
		strlcpy(f->game_mode, ex[i].mode, sizeof(f->game_mode));
		strlcpy(f->game_kind, ex[i].kind, sizeof(f->game_kind));
		strlcpy(f->queue_modes, ex[i].queue, sizeof(f->queue_modes));
	}
	fr_mock_n = FR_MOCK_N;
	memset(fr_mock_reqs, 0, sizeof(fr_mock_reqs));
	fr_mock_reqs[0].id = -1;
	fr_mock_reqs[0].created_at = (double)time(NULL) - 40 * 60;
	strlcpy(fr_mock_reqs[0].username, "Javve", sizeof(fr_mock_reqs[0].username));
	strlcpy(fr_mock_reqs[0].avatar, "avatar-7", sizeof(fr_mock_reqs[0].avatar));
	fr_mock_req_n = FR_MOCK_REQ_N;
	fr_mock_gen++;
}

// Your friends, rebuilt only when the server's or the examples change.
static const fr_list_t *Fr_List(void)
{
	fr_list_t *all = &fr_list;
	int i, pass;
	QWL_API_Friends(&fr_snap);
	if (fr_mock && fr_mock_n < 0) Fr_MockMake();
	if (!Side_Changed(fr_list_seen, fr_snap.gen, fr_mock, fr_mock_gen)) return all;
	all->state = fr_snap.state;
	strlcpy(all->error, fr_snap.error, sizeof(all->error));
	all->count = all->online = 0;
	for (pass = 0; pass < 2; pass++) {   // online, then not
		for (i = 0; i < fr_snap.count; i++) if (fr_snap.items[i].online == !pass) all->items[all->count++] = fr_snap.items[i];
		if (fr_mock) for (i = 0; i < fr_mock_n; i++) if (fr_mocks[i].online == !pass) all->items[all->count++] = fr_mocks[i];
		if (!pass) all->online = all->count;
	}
	return all;
}

// The requests to you: the examples first, then the server's, newest first.
// One newer than any seen before toasts (not while this is open).
static const fr_reqs_t *Fr_Reqs(void)
{
	fr_reqs_t *all = &fr_reqs;
	const qwl_freqs_t *snap = &fr_req_snap;
	int i, top = 0;
	QWL_API_FriendRequests(&fr_req_snap);
	if (fr_mock && fr_mock_n < 0) Fr_MockMake();
	if (!Side_Changed(fr_reqs_seen, snap->gen, fr_mock, fr_mock_gen)) return all;
	if (snap->state == QWL_LADDER_READY) {
		for (i = 0; i < snap->count; i++) {
			const qwl_freq_t *r = &snap->items[i];
			top = max(top, r->id);
			if (fr_req_known >= 0 && r->id > fr_req_known && !fr_side.open) Notify_FriendRequest(r->username);
		}
		fr_req_known = max(fr_req_known, top);
	}
	all->count = 0;
	if (fr_mock) for (i = 0; i < fr_mock_req_n; i++) all->items[all->count++] = fr_mock_reqs[i];
	for (i = 0; i < snap->count; i++) all->items[all->count++] = snap->items[i];
	return all;
}

int Friends_Online(void)
{
	return Fr_List()->online;
}

int Friends_Asking(void)
{
	return Fr_Reqs()->count;
}

static qbool Fr_IsFriend(const char *name)
{
	const fr_list_t *L = Fr_List();
	int i;
	for (i = 0; i < L->count; i++) if (!strcasecmp(L->items[i].username, name)) return true;
	return false;
}

// What the search found: the settled query's (two letters or more), you left
// out; FR_LOOKING while it's on its way, FR_FIND_FAILED when it failed (it's
// asked again at the retry pace).
#define FR_LOOKING     -1
#define FR_FIND_FAILED -2
static int Fr_Found(char out[FR_FIND_N][40])
{
	const qwl_find_t *snap = &fr_find_snap;
	int i, n = 0;
	if (strlen(fr_query) < 2) return 0;
	QWL_API_FindPlayers(fr_query, &fr_find_snap);
	if (strcasecmp(snap->key, fr_query)) return FR_LOOKING;   // (another query's)
	if (snap->state == QWL_LADDER_FAILED) return FR_FIND_FAILED;
	if (snap->state != QWL_LADDER_READY) return FR_LOOKING;
	for (i = 0; i < snap->count && n < FR_FIND_N; i++) if (strcasecmp(snap->names[i], Me_Now()->username)) strlcpy(out[n++], snap->names[i], sizeof(out[0]));
	return n;
}

// ---------------------------------------------------------------------------
// what they're doing

// A mode as a status names it: its label (PLAY's), a practice's or a
// tournament's by its size ("4on4 Practice"), Quick Play's ("1on1 Quick Play").
// A ring of two: main thread.
static const char *Fr_Mode(const char *id, const char *kind)
{
	static char buf[2][48];
	static int which;
	char base[16];
	char *o = buf[which ^= 1];
	int i;
	qbool event = !strcmp(kind, "prac") || !strcmp(kind, "tournament");
	strlcpy(base, id, sizeof(base));
	if (event && strlen(base) > 2 && !strcasecmp(base + strlen(base) - 2, "at")) base[strlen(base) - 2] = '\0';
	i = Match_ModeIndex(base);
	strlcpy(o, i >= 0 ? qwl_modes[i].label : base, sizeof(buf[0]));
	if (event) strlcat(o, !strcmp(kind, "prac") ? " Practice" : " Tournament", sizeof(buf[0]));
	else if (!strcmp(kind, "quick")) strlcat(o, " Quick Play", sizeof(buf[0]));   // (not the ladder: friends mustn't read it as one)
	return o;
}

// The line under a friend's name, and its colour: in a game (its mode),
// queueing (each mode), else on, away, off. One static buffer (till the next
// call): main thread.
static const char *Fr_Status(const qwl_friend_t *f, color_t *c)
{
	static char buf[96];
	if (f->in_game) {
		*c = COL_ACCENT_HOT;
		snprintf(buf, sizeof(buf), "IN GAME  -  %s", UI_Upper(Fr_Mode(f->game_mode, f->game_kind)));
		return buf;
	}
	if (f->queueing) {   // each mode of the list ("1on1,2on2")
		char mode[16];
		const char *m = f->queue_modes, *end;
		*c = COL_ACCENT_HOT;
		strlcpy(buf, "IN QUEUE", sizeof(buf));
		for (; *m; m = *end ? end + 1 : end) {
			size_t len;
			end = strchr(m, ',');
			if (!end) end = m + strlen(m);
			len = (size_t)(end - m);
			if (!len) continue;   // (an empty one, as strtok skipped)
			strlcpy(mode, m, min(len + 1, sizeof(mode)));
			strlcat(buf, "  -  ", sizeof(buf));
			strlcat(buf, UI_Upper(Fr_Mode(mode, "queue")), sizeof(buf));
		}
		return buf;
	}
	*c = !f->online ? COL_FG_FAINT : f->away ? QWL_RGB(QWL_HEX_WARN, 255) : COL_WIN;
	return !f->online ? "OFFLINE" : f->away ? "AWAY" : "ONLINE";
}

// A portrait, presence on its corner: a dot ringed in the panel's ground.
static void Fr_Avatar(qwl_rect_t r, const char *avatar, int presence)   // presence: -1 none, 0 off, 1 on, 2 away
{
	float d = WP(13);
	qwl_rect_t dot = Rect(r.x + r.w - d + WP(3), r.y + r.h - d + WP(3), d, d);
	UI_Avatar(r, avatar[0] ? avatar : NULL, presence == 0 ? 0.55f : 1.0f);
	if (presence < 0) return;
	UI_NineSliceTint(RInset(dot, -WP(2.5f)), d / 2 + WP(2.5f), "rr-white", COL_SURFACE, 1.0f);
	UI_NineSliceTint(dot, d / 2, "rr-white", presence == 1 ? COL_WIN : presence == 2 ? QWL_RGB(QWL_HEX_WARN, 255) : COL_FG_FAINT, 1.0f);
}

// A round button with a glyph (NULL: a cross, drawn), in a tone (hex): its
// wash, brighter under the pointer; id -1: shown, not pressed. a: its glyph's
// presence (dim: not to be pressed now).
static void Fr_Button(qwl_rect_t b, int id, const char *icon, unsigned tone, float a)
{
	qbool hot = id >= 0 && UI_Hover() == id;
	unsigned ink = hot ? HEX_WHITE : tone;
	UI_NineSliceTint(b, b.w / 2, "rr-white", QWL_RGB(tone, 255), hot ? 0.32f : 0.14f);
	UI_NineSliceTint(b, b.w / 2, "rim-white", QWL_RGB(tone, 255), hot ? 0.7f : 0.35f);
	if (icon) UI_PicTint(RCentered(b, b.w * 0.5f, b.w * 0.5f), icon, QWL_RGB(ink, 255), a);
	else {
		float cx = b.x + b.w / 2, cy = b.y + b.h / 2, d = b.w * 0.17f;
		UI_Line(cx - d, cy - d, cx + d, cy + d, WP(1.8f), QWL_RGB(ink, (int)(255 * a)));
		UI_Line(cx - d, cy + d, cx + d, cy - d, WP(1.8f), QWL_RGB(ink, (int)(255 * a)));
	}
	if (id >= 0) UI_Region(id, b);
}

// ---------------------------------------------------------------------------
// drawing

static float Fr_Section(float x, float y, const char *label, int n, color_t c, float e)
{
	qwl_text_t t = TLabel(WP(9), c), k = TLabel(WP(9), COL_FG_FAINT);
	float o = PushAlpha(e), w;
	t.track = k.track = 0.32f;
	w = UI_TextAt(x + WP(24) * (1 - e), y + WP(14), t, label);
	UI_TextAt(x + WP(24) * (1 - e) + w + WP(8), y + WP(14), k, va("%d", n));
	PopAlpha(o);
	return y + FR_SEC_H;
}

// A request: their portrait, their name, when they asked; accept, decline.
static void Fr_ReqRow(qwl_rect_t r, const qwl_freq_t *q, int slot)
{
	qwl_text_t nt = TName(WP(16), COL_WHITE), mt = TLabel(WP(8.5f), COL_ACCENT_HOT);
	float tx = r.x + WP(16) + FR_AV + WP(16), cy = r.y + r.h / 2, bw = 2 * FR_BTN + WP(10);
	fr_req[slot] = q;
	mt.track = 0.25f;
	UI_NineSlice(r, WP(10), "rr-surface-row", 0.9f);
	Fr_Avatar(Rect(r.x + WP(16), cy - FR_AV / 2, FR_AV, FR_AV), q->avatar, -1);
	UI_TextFit(tx, cy - WP(12) - UI_CapHeight(nt) / 2, nt, r.x + r.w - WP(20) - bw - WP(12) - tx, QwPlain(q->username));
	UI_TextFit(tx, cy + WP(10) - UI_CapHeight(mt) / 2, mt, r.x + r.w - WP(20) - bw - WP(12) - tx,
	           q->created_at > 0 ? va("WANTS TO BE FRIENDS  -  %s", FmtAgo(q->created_at)) : "WANTS TO BE FRIENDS");
	Fr_Button(Rect(r.x + r.w - WP(20) - bw, cy - FR_BTN / 2, FR_BTN, FR_BTN), HIT_FR_OK0 + slot, "icon-check", QWL_HEX_WIN, 1.0f);
	Fr_Button(Rect(r.x + r.w - WP(20) - FR_BTN, cy - FR_BTN / 2, FR_BTN, FR_BTN), HIT_FR_NO0 + slot, NULL, QWL_HEX_LOSS, 1.0f);
}

// A friend's speech bubble: your conversation with them; their messages
// you haven't read counted on its corner.
static void Fr_MsgButton(qwl_rect_t b, const qwl_friend_t *f, int slot)
{
	int unread = f->user_id > 0 ? Chat_Unread(f->user_id) : 0;
	Fr_Button(b, HIT_FR_MSG0 + slot, "icon-feedback", unread ? QWL_HEX_ACCENT : QWL_HEX_FG_DIM, 1.0f);
	if (unread) {
		qwl_text_t t = TLabel(WP(8), COL_WHITE);
		const char *n = unread > 9 ? "9+" : va("%d", unread);
		float d = WP(15), w = UI_TextWidth(t, n) + WP(8);
		qwl_rect_t pill;
		w = max(d, w);
		pill = Rect(b.x + b.w - w + WP(5), b.y - WP(4), w, d);
		UI_NineSliceTint(pill, d / 2, "rr-white", COL_ACCENT, 1.0f);
		UI_TextBox(pill, t, HA_CENTER, VA_MIDDLE, n);
	}
}

// A friend: their portrait and presence, their name, what they're doing;
// pressed, their profile. Under the pointer the row lifts and its cross
// comes in; pressed once it asks (REMOVE, in red), pressed again they go.
static void Fr_Row(qwl_rect_t r, const qwl_friend_t *f, int slot)
{
	int id = HIT_FR_ROW0 + slot, xid = HIT_FR_X0 + slot;
	qbool on = UI_Hover() == id || UI_Hover() == xid, armed = fr_arm == f->user_id;
	qbool talk = f->online || Chat_Has(f->user_id);   // the speech bubble: someone to reach, or something to read
	float k = UI_EaseK(id, on), tx = r.x + WP(16) + FR_AV + WP(16), cy = r.y + r.h / 2, tw, right;
	color_t sc;
	const char *status = Fr_Status(f, &sc);
	qwl_text_t nt = TName(WP(16), f->online ? COL_WHITE : COL_FG_2), st = TLabel(WP(8.5f), sc);
	st.track = 0.25f;
	if (armed && UI_Hover() != xid) {   // the pointer left REMOVE: it asks again next time
		armed = false;
		fr_arm = 0;
	}
	fr_row[slot] = f;
	UI_GrowBeginK(r, on ? 1.0f : 0.0f);
	UI_Region(id, r);
	UI_NineSlice(r, WP(10), "rr-surface-row-hot", 0.85f * k);
	Fr_Avatar(Rect(r.x + WP(16), cy - FR_AV / 2, FR_AV, FR_AV), f->avatar, !f->online ? 0 : f->away ? 2 : 1);
	right = r.x + r.w - WP(20) - (armed ? WP(96) : FR_BTN);   // where the cross (or REMOVE) begins
	tw = right - (talk ? WP(8) + FR_BTN : 0) - WP(12) - tx;
	UI_TextFit(tx, cy - WP(11) - UI_CapHeight(nt) / 2, nt, tw, QwPlain(f->username));
	UI_TextFit(tx, cy + WP(11) - UI_CapHeight(st) / 2, st, tw, status);
	if (armed) {   // asking: the cross became REMOVE
		qwl_rect_t b = Rect(r.x + r.w - WP(20) - WP(96), cy - FR_BTN / 2, WP(96), FR_BTN);
		qwl_text_t bt = TLabel(WP(9), COL_WHITE);
		bt.track = 0.28f;
		UI_NineSliceTint(b, WP(6), "rr-white", COL_LOSS, UI_Hover() == xid ? 1.0f : 0.8f);
		UI_TextBox(b, bt, HA_CENTER, VA_MIDDLE, "REMOVE");
		UI_Region(xid, b);
	}
	else Draw_Cross(Rect(r.x + r.w - WP(20) - FR_BTN, cy - FR_BTN / 2, FR_BTN, FR_BTN), xid, k);
	if (talk) Fr_MsgButton(Rect(right - WP(8) - FR_BTN, cy - FR_BTN / 2, FR_BTN, FR_BTN), f, slot);
	UI_GrowEnd();
}

// A player the search found: their name; their profile, then a + to ask
// them (a tick: a friend already; the asking under way: dim).
static void Fr_FindRow(qwl_rect_t r, const char *name, int slot)
{
	qbool friend_ = Fr_IsFriend(name), hot = UI_Hover() == HIT_FR_FIND0 + slot;
	qwl_fadd_t A = QWL_API_FriendAddResult();
	qbool busy = A.state == QWL_FADD_BUSY && !strcasecmp(A.username, name);
	qwl_text_t nt = TName(WP(15), hot ? COL_ACCENT_HOT : COL_WHITE);
	float cy = r.y + r.h / 2, bx = r.x + r.w - WP(12) - FR_BTN;
	strlcpy(fr_find[slot], name, sizeof(fr_find[0]));
	UI_NineSlice(r, WP(8), "rr-surface-row", 0.7f);
	if (hot) UI_NineSlice(r, WP(8), "rr-surface-row-hot", 0.8f);
	UI_TextFit(r.x + WP(16), cy - UI_CapHeight(nt) / 2, nt, bx - 2 * FR_BTN - r.x - WP(16), QwPlain(name));
	if (friend_) Fr_Button(Rect(bx, cy - FR_BTN / 2, FR_BTN, FR_BTN), -1, "icon-check", QWL_HEX_WIN, 1.0f);
	else Fr_Button(Rect(bx, cy - FR_BTN / 2, FR_BTN, FR_BTN), busy ? -1 : HIT_FR_ADD0 + slot, "icon-plus", QWL_HEX_ACCENT, busy ? 0.4f : 1.0f);
	Fr_Button(Rect(bx - FR_BTN - WP(8), cy - FR_BTN / 2, FR_BTN, FR_BTN), -1, "icon-profile", QWL_HEX_FG_DIM, 1.0f);
	UI_Region(HIT_FR_FIND0 + slot, Rect(r.x, r.y, bx - WP(8) - r.x, r.h));   // the name and the profile button: their profile
}

// The search, fixed under the head: the field, then the line under it —
// what came of asking someone (a few seconds), or what the search is doing.
static void Fr_SearchBar(qwl_rect_t b, int found)
{
	qwl_fadd_t A = QWL_API_FriendAddResult();
	qwl_text_t lt = TLabel(WP(8.5f), COL_FG_DIM);
	const char *line = "";
	lt.track = 0.25f;
	lt.upper = false;   // (its words in caps as written; a nickname as they wrote it)
	UI_TextField(HIT_FR_SEARCH, Rect(b.x, b.y, b.w, FR_FIELD_H), &fr_search, "FIND A PLAYER", fr_typing, FIELD_PLAIN);
	if (A.gen != fr_said_gen && A.state != QWL_FADD_BUSY && A.state != QWL_FADD_IDLE) { fr_said_gen = A.gen; fr_said_at = curtime; }
	if (A.state == QWL_FADD_BUSY) line = va("ASKING %s...", A.username);
	else if (curtime - fr_said_at < FR_SAID_S && A.state == QWL_FADD_SENT) {
		lt.color = COL_WIN;
		line = A.befriended ? va("YOU'RE NOW FRIENDS WITH %s", A.username) : va("REQUEST SENT TO %s", A.username);
	}
	else if (curtime - fr_said_at < FR_SAID_S && A.state == QWL_FADD_FAILED) { lt.color = COL_LOSS; line = UI_Upper(A.error); }
	else if (strlen(fr_typed) == 1) line = "ONE MORE LETTER";
	else if (strlen(fr_typed) >= 2 && !strcmp(fr_typed, fr_query) && found == FR_FIND_FAILED) { lt.color = COL_LOSS; line = "COULDN'T SEARCH  -  TRYING AGAIN SHORTLY"; }
	else if (strlen(fr_typed) >= 2 && (found < 0 || strcmp(fr_typed, fr_query))) line = "LOOKING...";
	else if (strlen(fr_typed) >= 2 && found == 0) line = "NO ONE BY THAT NAME";
	UI_TextFit(b.x + WP(4), b.y + FR_FIELD_H + WP(17) - UI_CapHeight(lt) / 2, lt, b.w - WP(8), line);
}

static void Fr_Empty(qwl_rect_t r, const fr_list_t *L)
{
	qwl_text_t h = THead(WP(18), COL_FG_2), b = TBody(WP(12.5f), COL_FG_DIM);
	if (L->state != QWL_LADDER_READY) {
		Draw_Fetch(r, L->state, "FRIENDS", L->error);
		return;
	}
	UI_PicTint(RCentered(Rect(r.x, r.y + WP(24), r.w, WP(56)), WP(34), WP(34)), "icon-friends", COL_FG_FAINT, 1.0f);
	UI_TextBox(Rect(r.x, r.y + WP(98), r.w, 0), h, HA_CENTER, VA_TOP, "NO FRIENDS YET");
	UI_TextBox(Rect(r.x + WP(50), r.y + WP(98) + UI_CapHeight(h) + WP(16), r.w - WP(100), 0), b, HA_CENTER, VA_TOP,
	           "Find a player above and add them: they'll show up here, with what they're playing.");
}

// A friend in the list by id, NULL when they aren't (any more).
static const qwl_friend_t *Fr_Friend(int user_id)
{
	const fr_list_t *L = Fr_List();
	int i;
	for (i = 0; i < L->count; i++) if (L->items[i].user_id == user_id) return &L->items[i];
	return NULL;
}

// A friend's portrait: its avatar id ("": none, or not a friend).
static const char *Fr_AvatarOf(int user_id)
{
	const qwl_friend_t *f = Fr_Friend(user_id);
	return f ? f->avatar : "";
}

// A conversation open: the panel's head is theirs (name, how they are), its
// body the conversation's (qwl_chat.c).
static void Fr_ChatPanel(float dt)
{
	const qwl_friend_t *f = Fr_Friend(Chat_Peer());
	color_t c;
	qwl_side_t side = { "MESSAGE", NULL, NULL, HIT_FR_SCRIM, HIT_FR_PANEL, HIT_FR_CLOSE };
	side.title = QwPlain(Chat_Name());
	side.sub = f ? Fr_Status(f, &c) : "NOT IN YOUR FRIENDS";
	Chat_Draw(Draw_SidePanel(fr_side.k, fr_side.t0, &side), SideClock(fr_side.t0), dt, f && f->online, &fr_side.scroll);
}

static void Fr_Panel(float dt)
{
	const fr_list_t *L = Fr_List();
	const fr_reqs_t *R = Fr_Reqs();
	char found[FR_FIND_N][40];
	int nf = Fr_Found(found), i, slot = 0, sec;
	qwl_side_t side = { "SOCIAL", "FRIENDS", NULL, HIT_FR_SCRIM, HIT_FR_PANEL, HIT_FR_CLOSE };
	qwl_rect_t body, list;
	float t = SideClock(fr_side.t0), fade = min(1.0f, fr_side.k * 2), y, content, e, o, x, w;

	if (Chat_IsOpen()) {
		Fr_ChatPanel(dt);
		return;
	}
	side.sub = va("%d ONLINE  -  %d IN ALL", L->online, L->count);
	body = Draw_SidePanel(fr_side.k, fr_side.t0, &side);
	x = body.x + WP(12);
	w = body.w - WP(24);

	e = Stagger(t, 1, 0.04f, 0.4f);
	o = PushAlpha(e);
	Fr_SearchBar(Rect(body.x + WP(24) + WP(24) * (1 - e), body.y + WP(18), body.w - WP(48), FR_FIELD_H), nf);
	PopAlpha(o);

	list = Rect(body.x, body.y + WP(18) + FR_TOP_H, body.w, body.h - WP(18) - FR_TOP_H);
	content = (nf > 0 ? nf * (FR_FIND_H + WP(6)) + WP(18) : 0) + (R->count ? FR_SEC_H + R->count * (FR_ROW_H + WP(6)) : 0)
	        + (L->count ? (L->online ? FR_SEC_H : 0) + (L->count > L->online ? FR_SEC_H : 0) + L->count * FR_ROW_H : FR_EMPTY_H) + WP(24);
	fr_side.scroll.max = max(0.0f, content - list.h);
	UI_ScrollStep(&fr_side.scroll, dt);
	UI_ClipBegin(list);
	y = list.y - fr_side.scroll.pos;

	// what the search found
	for (i = 0; i < nf; i++) {
		e = Stagger(ViewClock(fr_typed_at) - (float)FR_DEBOUNCE, i, 0.03f, 0.3f);
		o = PushAlpha(e * fade);
		Fr_FindRow(Rect(body.x + WP(24), y + WP(8) * (1 - e), body.w - WP(48), FR_FIND_H), found[i], i);
		PopAlpha(o);
		y += FR_FIND_H + WP(6);
	}
	if (nf > 0) {
		UI_Fill(Rect(body.x + WP(24), y + WP(6), body.w - WP(48), 1), COL_RULE_FAINT);
		y += WP(18);
	}

	// who asks
	if (R->count) {
		y = Fr_Section(body.x + WP(26), y, "REQUESTS", R->count, COL_ACCENT_HOT, Stagger(t, 2, 0.04f, 0.4f));
		for (i = 0; i < R->count; i++) {
			e = Stagger(t, min(slot, 10) + 3, 0.04f, 0.4f);
			o = PushAlpha(e);
			Fr_ReqRow(Rect(x + WP(24) * (1 - e), y, w, FR_ROW_H), &R->items[i], i);
			PopAlpha(o);
			slot++;
			y += FR_ROW_H + WP(6);
		}
	}

	// your friends: on, then off
	if (!L->count) Fr_Empty(Rect(list.x, y, list.w, FR_EMPTY_H), L);
	for (sec = 0, i = 0; sec < 2; sec++) {
		int n = sec == 0 ? L->online : L->count - L->online, end = i + n;
		if (!n) continue;
		y = Fr_Section(body.x + WP(26), y, sec == 0 ? "ONLINE" : "OFFLINE", n, sec == 0 ? COL_WIN : COL_FG_DIM, Stagger(t, min(slot, 10) + 3, 0.04f, 0.4f));
		for (; i < end; i++) {
			if (y + FR_ROW_H > list.y && y < list.y + list.h) {
				e = Stagger(t, min(slot, 10) + 4, 0.04f, 0.4f);
				o = PushAlpha(e);
				Fr_Row(Rect(x + WP(24) * (1 - e), y, w, FR_ROW_H - WP(4)), &L->items[i], i);
				PopAlpha(o);
			}
			slot++;
			y += FR_ROW_H;
		}
	}
	UI_ClipEnd();
	Side_Shade(&fr_side, list);
}

// ---------------------------------------------------------------------------
// opening, closing

static void Fr_Open(void)
{
	Notify_Close();   // one side panel at a time
	Side_Open(&fr_side);
	Chat_Close();
	fr_typing = false;
	fr_arm = 0;
	fr_query[0] = fr_typed[0] = '\0';
	CEditBox_Init(&fr_search, 40, 32);   // a fresh search each time
}

// Into a conversation, or back out of it to the list: each at its top (the
// conversation's at its foot, once drawn), the content in afresh.
static void Fr_StepChat(int user_id, const char *name)
{
	if (user_id) Chat_Open(user_id, name, Fr_AvatarOf(user_id));
	else Chat_Close();
	UI_ScrollReset(&fr_side.scroll);
	fr_side.t0 = UI_Now();
}

qbool Friends_IsOpen(void)
{
	return fr_side.open;
}

void Friends_Close(void)
{
	fr_side.open = fr_typing = false;
}

void Friends_OpenChat(int user_id, const char *name)
{
	if (!fr_side.open) Fr_Open();
	fr_typing = false;
	Fr_StepChat(user_id, name);
}

void Friends_Toggle(void)
{
	if (fr_side.open) Friends_Close();
	else Fr_Open();
	Sound_Play(QWL_SND_TICK);
}

void Friends_Draw(float dt)
{
	// what was typed becomes the search once the typing settles
	if (strcmp(fr_search.text, fr_typed)) {
		strlcpy(fr_typed, fr_search.text, sizeof(fr_typed));
		fr_typed_at = UI_Now();
	}
	if (strcmp(fr_typed, fr_query) && ViewClock(fr_typed_at) >= FR_DEBOUNCE) {
		strlcpy(fr_query, fr_typed, sizeof(fr_query));
		if (!Chat_IsOpen()) UI_ScrollReset(&fr_side.scroll);
	}
	Chat_Watch(fr_side.open);
	Side_Draw(&fr_side, dt, Fr_Panel);
}

// ---------------------------------------------------------------------------
// the chat heads: your conversations down the screen's right

// A conversation put away (its head's cross) and nothing new from them since.
static qbool Fr_HeadAway(const qwl_chat_peer_t *p)
{
	int j;
	for (j = 0; j < QWL_CHAT_PEERS; j++)
		if (fr_away[j].peer_id == p->peer_id) return p->received <= fr_away[j].received;
	return false;
}

// ...put away now: in its own slot, else a free one, else the slot of one
// no longer listed.
static void Fr_PutAway(const qwl_chat_list_t *L, const qwl_chat_peer_t *p)
{
	int i, j, free_at = -1;
	for (j = 0; j < QWL_CHAT_PEERS && fr_away[j].peer_id != p->peer_id; j++) {
		for (i = 0; i < L->count && L->items[i].peer_id != fr_away[j].peer_id; i++) {}
		if (free_at < 0 && (!fr_away[j].peer_id || i == L->count)) free_at = j;
	}
	if (j == QWL_CHAT_PEERS) j = free_at;
	if (j < 0) return;   // (can't be: the list holds at most as many)
	fr_away[j].peer_id = p->peer_id;
	fr_away[j].received = p->received;
}

// ...its unread counted on its foot right.
static void Fr_HeadUnread(qwl_rect_t r, int unread)
{
	qwl_text_t t = TLabel(WP(9), COL_WHITE);
	const char *n = unread > 9 ? "9+" : va("%d", unread);
	float d = WP(20), w = UI_TextWidth(t, n) + WP(10);
	qwl_rect_t pill;
	w = max(d, w);
	pill = Rect(r.x + r.w - w + WP(4), r.y + r.h - d + WP(2), w, d);
	UI_NineSliceTint(pill, d / 2, "rr-white", COL_ACCENT, 1.0f);
	UI_TextBox(pill, t, HA_CENTER, VA_MIDDLE, n);
}

// One head: their portrait, ringed (in the accent while they've said
// something you haven't read, counted on its corner), their name small under
// it; under the pointer lifting a little, its cross on its top right.
static void Fr_Head(qwl_rect_t r, const qwl_chat_peer_t *p, int i)
{
	int id = HIT_FR_HEAD0 + i, xid = HIT_FR_HEADX0 + i;
	qbool hot = UI_Hover() == id || UI_Hover() == xid;
	const char *avatar = Fr_AvatarOf(p->peer_id);
	qwl_rect_t x = Rect(r.x + r.w - FR_HEAD_X * 0.75f, r.y - FR_HEAD_X * 0.25f, FR_HEAD_X, FR_HEAD_X);
	qwl_text_t nt = TName(WP(10), hot ? COL_WHITE : COL_FG_2);
	const char *name = QwPlain(p->peer);
	float nw = UI_TextWidth(nt, name);
	nw = min(nw, r.w + FR_HEAD_EDGE);   // (wider than the head, still on the screen)
	fr_head[i] = p->peer_id;
	UI_GrowBeginK(r, UI_EaseK(id, hot));
	UI_Avatar(RInset(r, r.w * 0.06f), avatar[0] ? avatar : NULL, 1.0f);
	UI_PicTint(r, "avatar-ring-thick", p->unread ? COL_ACCENT : hot ? COL_WHITE : COL_SURFACE_3, 1.0f);
	UI_Region(id, r);
	if (p->unread) Fr_HeadUnread(r, p->unread);
	UI_GrowEnd();
	UI_TextFit(r.x + (r.w - nw) / 2, r.y + r.h + (FR_HEAD_NAME - UI_CapHeight(nt)) / 2, nt, nw, name);
	if (!hot) return;
	UI_Circle(x.x + x.w / 2, x.y + x.h / 2, x.w / 2, COL_SURFACE);
	Draw_Cross(x, xid, 1.0f);
	if (UI_Hover() == id) UI_Tooltip("Open your conversation");
	else UI_Tooltip("Put it away (it comes back with their next message)");
}

void Friends_DrawHeads(float dt)
{
	const qwl_chat_list_t *L = Chat_List();
	int i, n = 0, me = Me_Now()->id;
	float o, x, y;
	if (me > 0 && me != fr_away_for) {   // (another account's: none of its heads put away)
		memset(fr_away, 0, sizeof(fr_away));
		fr_away_for = me;
	}
	fr_heads_k = UI_Ease(fr_heads_k, fr_side.open ? 0.0f : 1.0f, dt, FR_HEAD_RATE);
	memset(fr_head, 0, sizeof(fr_head));
	if (fr_heads_k < 0.01f) return;
	o = PushAlpha(fr_heads_k);
	x = CW - FR_HEAD_EDGE - FR_HEAD_D + FR_HEAD_EDGE * 2 * (1 - EaseOutCubic(fr_heads_k));   // (in from the right)
	y = QueueBox_RestTop() - FR_HEAD_EDGE;   // (the lowest over the queue box's level: the controls level with it stay clear)
	for (i = 0; i < L->count && n < FR_HEADS; i++) {   // the latest first: at the foot
		if (Fr_HeadAway(&L->items[i])) continue;
		y -= FR_HEAD_NAME + FR_HEAD_D;
		Fr_Head(Rect(x, y, FR_HEAD_D, FR_HEAD_D), &L->items[i], n++);
		y -= FR_HEAD_GAP;
	}
	PopAlpha(o);
}

// A head's click, or its cross's (false: neither).
static qbool Fr_HeadsClick(int id)
{
	const qwl_chat_list_t *L = Chat_List();
	qbool cross = id >= HIT_FR_HEADX0 && id <= HIT_FR_HEADX_LAST;
	int i, peer;
	if (!cross && (id < HIT_FR_HEAD0 || id > HIT_FR_HEAD_LAST)) return false;
	peer = fr_head[id - (cross ? HIT_FR_HEADX0 : HIT_FR_HEAD0)];
	for (i = 0; i < L->count && L->items[i].peer_id != peer; i++) {}
	if (!peer || i == L->count) return true;   // (gone meanwhile)
	if (cross) {
		Fr_PutAway(L, &L->items[i]);
		Sound_Play(QWL_SND_BACK);
		return true;
	}
	Friends_OpenChat(peer, L->items[i].peer);
	Sound_Play(QWL_SND_TICK);
	return true;
}

void Friends_Persist(qwl_persist_t *p)
{
	PERSIST(p, fr_side);
	Chat_Persist(p);
}

// ---------------------------------------------------------------------------
// input

// An example changed here (a request answered, a friend removed): out of its list.
static void Fr_MockDropReq(int id)
{
	int i;
	for (i = 0; i < fr_mock_req_n && fr_mock_reqs[i].id != id; i++) {}
	Side_MockDrop(fr_mock_reqs, &fr_mock_req_n, sizeof(fr_mock_reqs[0]), i, &fr_mock_gen);
}

static void Fr_MockDropFriend(int user_id)
{
	int i;
	for (i = 0; i < fr_mock_n && fr_mocks[i].user_id != user_id; i++) {}
	Side_MockDrop(fr_mocks, &fr_mock_n, sizeof(fr_mocks[0]), i, &fr_mock_gen);
}

static void Fr_Profile(const char *name)
{
	Friends_Close();
	Page_Open(TAB_PROFILE, name);
	Sound_Play(QWL_SND_TICK);
}

// The panel open, it takes every click (outside it: shut); shut, the chat
// heads' are its.
qbool Friends_Click(int id)
{
	if (!fr_side.open) return Fr_HeadsClick(id);
	if (Chat_Click(id)) {   // (a conversation's own; the panel's frame is still this file's)
		if (!Chat_IsOpen()) Fr_StepChat(0, "");   // BACK: the list, at its top
		return true;
	}
	if (id != HIT_FR_SEARCH && !(id >= HIT_FR_ADD0 && id <= HIT_FR_ADD_LAST)) fr_typing = false;   // asking someone keeps the keys in the search
	if (id == HIT_FR_SEARCH) fr_typing = true;
	else if (id >= HIT_FR_FIND0 && id <= HIT_FR_FIND_LAST) Fr_Profile(fr_find[id - HIT_FR_FIND0]);
	else if (id >= HIT_FR_ADD0 && id <= HIT_FR_ADD_LAST) {
		QWL_API_FriendAdd(fr_find[id - HIT_FR_ADD0]);
		Sound_Play(QWL_SND_CONFIRM);
	}
	else if (id >= HIT_FR_OK0 && id <= HIT_FR_OK_LAST) {
		const qwl_freq_t *q = fr_req[id - HIT_FR_OK0];
		if (!q) return true;
		if (q->id > 0) QWL_API_FriendAccept(q->id);
		else Fr_MockDropReq(q->id);
		Sound_Play(QWL_SND_CONFIRM);
	}
	else if (id >= HIT_FR_NO0 && id <= HIT_FR_NO_LAST) {
		const qwl_freq_t *q = fr_req[id - HIT_FR_NO0];
		if (!q) return true;
		if (q->id > 0) QWL_API_FriendDecline(q->id);
		else Fr_MockDropReq(q->id);
		Sound_Play(QWL_SND_BACK);
	}
	else if (id >= HIT_FR_X0 && id <= HIT_FR_X_LAST) {
		const qwl_friend_t *f = fr_row[id - HIT_FR_X0];
		if (!f) return true;
		if (fr_arm != f->user_id) {   // first press: it asks
			fr_arm = f->user_id;
			Sound_Play(QWL_SND_TICK);
		}
		else {
			if (f->user_id > 0) QWL_API_FriendRemove(f->user_id);
			else Fr_MockDropFriend(f->user_id);
			fr_arm = 0;
			Sound_Play(QWL_SND_BACK);
		}
	}
	else if (id >= HIT_FR_MSG0 && id <= HIT_FR_MSG_LAST) {
		const qwl_friend_t *f = fr_row[id - HIT_FR_MSG0];
		if (f) Fr_StepChat(f->user_id, f->username);
		Sound_Play(QWL_SND_TICK);
	}
	else if (id >= HIT_FR_ROW0 && id <= HIT_FR_ROW_LAST) { if (fr_row[id - HIT_FR_ROW0]) Fr_Profile(fr_row[id - HIT_FR_ROW0]->username); }
	else if (id == HIT_FR_CLOSE) Friends_Toggle();
	else if (id != HIT_FR_PANEL) Friends_Close();   // the scrim, or anything under it
	return true;
}

// The panel open, it owns the keyboard: the search (typing anywhere starts
// it; ESC / ENTER give the keys back), the wheel and arrows scroll, ESC shuts.
qbool Friends_Key(int key, wchar unichar)
{
	if (!fr_side.open) return false;
	switch (Side_Key(&fr_side, key)) {
		case SIDE_KEY_PASS: return false;
		case SIDE_KEY_USED: return true;
		default:            break;
	}
	if (Chat_IsOpen()) {
		Chat_Key(key, unichar);
		if (!Chat_IsOpen()) Fr_StepChat(0, "");   // (ESC: back to the list)
		return true;
	}
	if (fr_typing) {
		if (key == K_ESCAPE || key == K_ENTER || key == KP_ENTER) fr_typing = false;
		else CEditBox_Key(&fr_search, key, unichar);
	}
	else if (key == K_ESCAPE) Friends_Close();
	else if (key == K_BACKSPACE && !fr_search.text[0]) Friends_Close();
	else if (key == K_BACKSPACE || unichar > 32) {   // typing: into the search
		fr_typing = true;
		CEditBox_Key(&fr_search, key, unichar);
	}
	return true;
}

// qwl_friends [0|1]: the panel; qwl_mock_friends [0|1]: examples in (dev:
// screenshots); qwl_mock_chat: qwl_chat.c's
qbool Friends_Command(const char *name)
{
	if (Chat_Command(name)) return true;
	if (!strcmp(name, "qwl_friends")) {
		qbool on = Cmd_Argc() > 1 ? atoi(Cmd_Argv(1)) != 0 : !fr_side.open;
		if (on && !fr_side.open) Fr_Open();
		else if (!on) Friends_Close();
	}
	else if (!strcmp(name, "qwl_mock_friends")) {
		fr_mock = Cmd_Argc() > 1 ? atoi(Cmd_Argv(1)) != 0 : !fr_mock;
		fr_mock_n = -1;   // made afresh when next shown
	}
	else return false;
	return true;
}

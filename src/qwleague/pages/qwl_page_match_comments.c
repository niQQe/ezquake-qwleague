/*
QWLeague screen — MATCH REPORT's COMMENTS: the website's thread on the match
(qwl_api_comments.c), Reddit's way: comments and the replies under them,
each level a step in, the best first (its votes, then the newest).

The box you write in is open, not a plate: an outline round your portrait,
a line to write on (the accent's while it has the keys), and under it the
smile (the emoji picker: each one goes in as its :code:, and out to the
server as the website has it, Emoji_Glyphs), how much is left, and POST.

A comment is a row on the ground: who (pressed: their profile) and when, a
trashcan at the right on yours (pressed twice), what they said (its emoji
drawn, qwl_emoji.c), and under it the votes (up, the score, down: yours lit),
REPLY (a box like the first one opens under it), its reactions as chips (one
pressed: yours made it, or taken back) and a smile to add yours. A line
runs down from its portrait through its replies, each hooked onto it by a
rounded elbow into its own portrait; a button on the line folds them away
(N REPLIES under it brings them back). One taken down that still has
replies stays as Deleted, for their sake. A test or invalidated match takes
none: the box says so, and nothing but reading is offered; signed out, it
says to sign in.

A field has the keys once it's pressed (ENTER posts, ESC lets go); a press
on anything else of the page's lets go of it, and so does its box going
(the thread closed or not in, another account). The picker goes with ESC or
a press outside, and with its anchor (scrolled out of sight, its box shut).

qwl_mock_comments [0|1] puts a made-up thread in (replies three deep, one
taken down under its reply, votes and reactions, one of yours): what you do
to it stays here, nothing is sent.
*/

#include "qwl_page_match.h"

#define MC_INPUT_MAX  (MAX_EDITTEXT < QWL_COMMENT_LEN ? MAX_EDITTEXT : QWL_COMMENT_LEN)   // what a field takes
#define MC_COUNT_FROM (MC_INPUT_MAX - 60)   // how much is left: said in a warmer grey from here
#define MC_PAD        WP(18)    // a box you write in: its things this far in...
#define MC_AV         WP(40)    // ...a portrait this big (a comment's too)...
#define MC_LINE_TO    WP(16)    // ...the line this far right of it...
#define MC_FIELD_H    WP(36)    // ...this tall...
#define MC_TOOL_H     WP(34)    // ...the row under it (the smile, POST) this tall...
#define MC_TOOL_GAP   WP(12)
#define MC_POST_W     WP(104)
#define MC_BOX_H      (2 * MC_PAD + MC_FIELD_H + MC_TOOL_GAP + MC_TOOL_H)
#define MC_INDENT     (MC_AV + WP(14))   // a reply this far in from what it answers
#define MC_ROW_PAD    WP(14)    // a comment: this much over and under it...
#define MC_HEAD_H     WP(24)    // ...who and when...
#define MC_TEXT_TO    WP(14)    // ...this far right of its portrait...
#define MC_BODY_GAP   WP(4)     // ...its words under that...
#define MC_LINE_H     WP(23)
#define MC_ACT_GAP    WP(8)     // ...its actions under them...
#define MC_ACT_H      WP(30)
#define MC_CHIP_H     WP(28)    // ...a reaction chip this tall...
#define MC_CHIP_GAP   WP(6)
#define MC_MORE_H     WP(30)    // ...its replies folded: N REPLIES under it
#define MC_THREAD_R   WP(14)    // a reply's elbow off the line: rounded this much...
#define MC_THREAD_W   (MC_THREAD_R / 8)   // ...the line this thick (the rim art's, at that radius)
#define MC_FOLD_R     WP(8)     // the fold button on the line
#define MC_PICK_CELL  WP(38)    // the picker: an emoji's cell...
#define MC_PICK_COLS  8         // ...this many to a row
#define MC_PICK_PAD   WP(10)
#define MC_ARM_SECS   3.0       // a trashcan pressed once: pressed again within this (seconds, curtime), it goes
#define MC_TAKEN_DOWN "This comment was taken down."   // a deleted one's words

enum { MC_MAIN = -1, MC_REPLY = -2 };   // the picker's for a box: the first one, a reply's (else a comment's id: a reaction)
enum { MC_FIELD_NONE, MC_FIELD_MAIN, MC_FIELD_REPLY };   // which field has the keys

// A box you write in: its field and what's under it, by their regions (cancel 0: none).
typedef struct {
	CEditBox   *e;
	int         field, smile, send, cancel, focus;   // focus: the MC_FIELD_* it is
	qwl_rect_t *smile_r;
	const char *hint, *send_label;
} mc_box_t;

TRANSIENT static qwl_comments_t mc_snap;   // the thread (~130 KB: here, not on the stack)
TRANSIENT static CEditBox       mc_edit, mc_redit;   // the first box's, a reply's
TRANSIENT static int            mc_focus;      // MC_FIELD_*
TRANSIENT static int            mc_reply;      // the comment a reply's box is open under (0: none)
TRANSIENT static int            mc_for;        // the report they're for (another: afresh)...
TRANSIENT static int            mc_me;         // ...and the account (its id: another signed in, afresh)
TRANSIENT static int            mc_err_seen;   // the outcome's error_gen as of your last post (a newer: what it met, said)
TRANSIENT static int            mc_armed;      // a trashcan pressed once: its comment's id...
TRANSIENT static double         mc_armed_at;   // ...when
TRANSIENT static int            mc_shut[QWL_COMMENTS_MAX], mc_shut_n, mc_shut_gen;   // comments whose replies are folded away
TRANSIENT static qbool          mc_mock;       // qwl_mock_comments: the made-up thread, nothing sent
TRANSIENT static struct {
	int        open;        // the picker: 0 shut, MC_MAIN, MC_REPLY, else a comment's id (a reaction)
	qwl_rect_t at;          // ...under (or over) this, its anchor as drawn this frame...
	qbool      seen;        // ...which was (not: shut)
	double     t0;
} mc_pick;
TRANSIENT static struct {   // the thread laid out (Mc_Layout): its comments in the order shown...
	int   n, item[QWL_COMMENTS_MAX], depth[QWL_COMMENTS_MAX], replies[QWL_COMMENTS_MAX];   // replies: all under it
	float top[QWL_COMMENTS_MAX], h[QWL_COMMENTS_MAX], body[QWL_COMMENTS_MAX], total;     // top: from the first's
	int   gen, shut_gen, reply;   // ...as of this thread, folding and reply box...
	float w, s;                   // ...width and scale (text has a floor in pixels: QWL_MIN_TEXT_PX)
} mc_lay;
TRANSIENT static qwl_rect_t mc_smile_r, mc_rsmile_r;                 // this frame: the smiles' places...
TRANSIENT static int        mc_drawn[QWL_COMMENTS_MAX];              // ...by a comment's slot (its regions'), its id as drawn (0: none)...
TRANSIENT static qwl_rect_t mc_add_r[QWL_COMMENTS_MAX];              // ...its add-a-reaction's place...
TRANSIENT static signed char mc_chip[QWL_COMMENTS_MAX][MC_RX_SLOTS];   // ...and its chips' emoji (-1: none)

// A comment's words, tw wide.
static qwl_emtext_t Mc_Body(float tw)
{
	qwl_emtext_t k;
	k.t = TBody(WP(15), COL_FG);
	k.max_w = tw;
	k.line_h = MC_LINE_H;
	k.first = 0;
	return k;
}

static qbool Mc_Open(void)
{
	return mc_mock || (!mc_snap.closed && QWL_API_SignedIn());
}

static int Mc_Find(int id)
{
	int i;
	for (i = 0; i < mc_snap.count; i++) if (mc_snap.items[i].id == id) return i;
	return -1;
}

static qbool Mc_Shut(int id)
{
	int k;
	for (k = 0; k < mc_shut_n; k++) if (mc_shut[k] == id) return true;
	return false;
}

static void Mc_Fold(int id)
{
	int k;
	for (k = 0; k < mc_shut_n && mc_shut[k] != id; k++) {}
	if (k < mc_shut_n) mc_shut[k] = mc_shut[--mc_shut_n];
	else if (mc_shut_n < QWL_COMMENTS_MAX) mc_shut[mc_shut_n++] = id;
	mc_shut_gen++;
}

// Nothing held: no field with the keys, no reply's box, no picker, no
// trashcan armed, nothing folded.
static void Mc_Reset(void)
{
	mc_focus = MC_FIELD_NONE;
	mc_reply = mc_armed = mc_shut_n = 0;
	mc_shut_gen++;
	mc_pick.open = 0;
}

// The reply's box shut: its field lets go, its picker goes.
static void Mc_ReplyShut(void)
{
	mc_reply = 0;
	if (mc_focus == MC_FIELD_REPLY) mc_focus = MC_FIELD_NONE;
	if (mc_pick.open == MC_REPLY) mc_pick.open = 0;
}

// Its reactions' chips, in qwl_emoji's order (MC_RX_SLOTS - 1 at most: the
// last slot is the add's): their emoji into chips; how many.
static int Mc_Chips(const qwl_comment_t *c, signed char *chips)
{
	int e, n = 0;
	for (e = 0; e < QWL_EMOJI && n < MC_RX_SLOTS - 1; e++) if (c->rx[e] > 0) chips[n++] = (signed char)e;
	return n;
}

static int Mc_Act(int i, int a)
{
	return HIT_MRC_ACT0 + i * MC_ACTS + a;
}

// ---------------------------------------------------------------------------
// the thread laid out

// Which shows first of two answering the same: the higher score, then the newer.
static qbool Mc_Before(const qwl_comment_t *a, const qwl_comment_t *b)
{
	return a->score != b->score ? a->score > b->score : a->id > b->id;
}

// The comments answering parent's (0: the thread's own; one whose parent
// isn't held is the thread's too), best first, into kids; how many.
static int Mc_Kids(int parent, int *kids)
{
	int i, j, n = 0;
	for (i = 0; i < mc_snap.count; i++) {
		int p = mc_snap.items[i].parent_id;
		if (p != parent && !(parent == 0 && p && Mc_Find(p) < 0)) continue;
		for (j = n; j > 0 && Mc_Before(&mc_snap.items[i], &mc_snap.items[kids[j - 1]]); j--) kids[j] = kids[j - 1];
		kids[j] = i;
		n++;
	}
	return n;
}

// A comment this deep is shown (past the server's deepest, none: a cycle
// can't run on).
static qbool Mc_Shown(int depth)
{
	return depth <= QWL_COMMENT_DEPTH;
}

// All the replies under item that are shown, however deep (depth: its own).
static int Mc_Count(int item, int depth)
{
	int kids[QWL_COMMENTS_MAX], n, k, all = 0;
	if (!Mc_Shown(depth + 1)) return 0;
	n = Mc_Kids(mc_snap.items[item].id, kids);
	for (k = 0; k < n; k++) all += 1 + Mc_Count(kids[k], depth + 1);
	return all;
}

// item in the order shown at depth, then (not folded) its replies after it.
static void Mc_Walk(int item, int depth)
{
	int kids[QWL_COMMENTS_MAX], n, k, at = mc_lay.n;
	if (at >= QWL_COMMENTS_MAX || !Mc_Shown(depth)) return;
	mc_lay.item[at] = item;
	mc_lay.depth[at] = depth;
	mc_lay.replies[at] = Mc_Count(item, depth);
	mc_lay.n++;
	if (Mc_Shut(mc_snap.items[item].id)) return;
	n = Mc_Kids(mc_snap.items[item].id, kids);
	for (k = 0; k < n; k++) Mc_Walk(kids[k], depth + 1);
}

// Entry k's height, its words' in mc_lay.body: who, the words, its actions,
// a reply's box under it, its folded replies said.
static float Mc_EntryH(int k, float w)
{
	const qwl_comment_t *c = &mc_snap.items[mc_lay.item[k]];
	float tw = w - mc_lay.depth[k] * MC_INDENT - MC_AV - MC_TEXT_TO, h;
	qwl_emtext_t b = Mc_Body(tw);
	mc_lay.body[k] = Emoji_ParagraphHeight(&b, c->deleted ? MC_TAKEN_DOWN : c->body);
	h = 2 * MC_ROW_PAD + MC_HEAD_H + MC_BODY_GAP + mc_lay.body[k];
	if (!c->deleted) h += MC_ACT_GAP + MC_ACT_H;
	if (mc_reply && c->id == mc_reply) h += MC_TOOL_GAP + MC_BOX_H;
	if (mc_lay.replies[k] && Mc_Shut(c->id)) h += MC_MORE_H;
	return max(h, 2 * MC_ROW_PAD + MC_AV);
}

// The order shown and each one's place: only when the thread, the folding,
// the reply's box, the width or the scale changed.
static void Mc_Layout(float w)
{
	int kids[QWL_COMMENTS_MAX], n, k;
	if (mc_lay.gen == mc_snap.gen && mc_lay.shut_gen == mc_shut_gen && mc_lay.reply == mc_reply && mc_lay.w == w
	    && mc_lay.s == qwl_ui.s) return;
	mc_lay.gen = mc_snap.gen;
	mc_lay.shut_gen = mc_shut_gen;
	mc_lay.reply = mc_reply;
	mc_lay.w = w;
	mc_lay.s = qwl_ui.s;
	mc_lay.n = 0;
	n = Mc_Kids(0, kids);
	for (k = 0; k < n; k++) Mc_Walk(kids[k], 0);
	mc_lay.total = 0;
	for (k = 0; k < mc_lay.n; k++) {
		mc_lay.top[k] = mc_lay.total;
		mc_lay.h[k] = Mc_EntryH(k, w);
		mc_lay.total += mc_lay.h[k];
	}
}

// ---------------------------------------------------------------------------
// the thread's lines

static float Mc_LineX(float x0, int depth)
{
	return x0 + depth * MC_INDENT + MC_AV / 2;
}

// A reply's elbow: down the line at lx, round into its portrait (its middle
// at cy, its left at ax): the rim art's bottom-left corner, cut to it.
static void Mc_Elbow(float lx, float cy, float ax)
{
	float t = MC_THREAD_W, rx = lx - t / 2;
	qwl_rect_t r = Rect(rx, cy + t / 2 - 2 * MC_THREAD_R, ax - rx + MC_THREAD_R, 2 * MC_THREAD_R);
	UI_ClipBegin(Rect(rx - 1, cy - MC_THREAD_R, ax - rx - WP(2), MC_THREAD_R + t));
	UI_NineSliceTint(r, MC_THREAD_R, "rim-white", COL_BOX_RIM, 1.0f);
	UI_ClipEnd();
}

// The line from entry k's portrait down to its last reply's elbow, the
// elbows off it into each reply's portrait.
static void Mc_Thread(float x0, float y0, int k)
{
	float lx = Mc_LineX(x0, mc_lay.depth[k]), t = MC_THREAD_W, top = y0 + mc_lay.top[k] + MC_ROW_PAD + MC_AV + WP(4), end = top;
	int j;
	for (j = k + 1; j < mc_lay.n && mc_lay.depth[j] > mc_lay.depth[k]; j++) {
		float cy = y0 + mc_lay.top[j] + MC_ROW_PAD + MC_AV / 2;
		if (mc_lay.depth[j] != mc_lay.depth[k] + 1) continue;
		Mc_Elbow(lx, cy, x0 + mc_lay.depth[j] * MC_INDENT);
		end = cy - MC_THREAD_R;
	}
	if (end > top) UI_Fill(Rect(lx - t / 2, top, t, end - top), COL_BOX_RIM);
}

// The fold button on entry k's line (its actions' middle at cy): a minus,
// folded a plus.
static void Mc_FoldButton(float lx, float cy, int i, qbool shut)
{
	int id = Mc_Act(i, MC_A_FOLD);
	qbool hot = UI_Hover() == id;
	float r = MC_FOLD_R, t = MC_THREAD_W, bar = r * 0.9f;
	color_t ink = hot ? COL_WHITE : COL_FG_2;
	UI_Circle(lx, cy, r + t, hot ? COL_FG_DIM : COL_BOX_RIM);
	UI_Circle(lx, cy, r, COL_SURFACE);
	UI_Fill(Rect(lx - bar / 2, cy - t / 2, bar, t), ink);
	if (shut) UI_Fill(Rect(lx - t / 2, cy - bar / 2, t, bar), ink);
	UI_Region(id, Rect(lx - r - WP(4), cy - r - WP(4), 2 * r + WP(8), 2 * r + WP(8)));
	if (hot) UI_Tooltip(shut ? "Show the replies" : "Fold the replies away");
}

// ---------------------------------------------------------------------------
// a comment

// A reaction chip, c's emoji e: it and its count (yours: lit in the accent).
static float Mc_Chip(float x, float y, int id, const qwl_comment_t *c, int e)
{
	qbool mine = c->my_rx == e, hot = UI_Hover() == id;
	qwl_text_t t = TLabel(WP(10), mine ? COL_WHITE : COL_FG_2);
	const char *count = va("%d", c->rx[e]);
	float d = WP(17), w = WP(10) + d + WP(6) + UI_TextWidth(t, count) + WP(10);
	qwl_rect_t r = Rect(x, y, w, MC_CHIP_H);
	if (mine) UI_NineSlice(r, MC_CHIP_H / 2, "rr-accent-dim", 1.0f);
	UI_NineSlice(r, MC_CHIP_H / 2, mine ? "rim-accent" : hot ? "rim-dim" : "rim-border", 1.0f);
	UI_Pic(Rect(r.x + WP(10), r.y + (r.h - d) / 2, d, d), Emoji_Pic(e), 1.0f);
	UI_TextAt(r.x + WP(10) + d + WP(6), r.y + (r.h - UI_CapHeight(t)) / 2, t, count);
	UI_Region(id, r);
	if (hot) UI_Tooltip(mine ? va(":%s:  -  yours (press to take it back)", qwl_emoji[e].code) : va(":%s:", qwl_emoji[e].code));
	return w;
}

// The votes at x on the actions' row (its middle cy): up, the score, down;
// yours lit (up the accent, down blue). Its right.
static float Mc_Votes(float x, float cy, const qwl_comment_t *c, int i)
{
	int up = Mc_Act(i, MC_A_UP), down = Mc_Act(i, MC_A_DOWN);
	qwl_text_t st = THead(WP(14), c->my_vote > 0 ? COL_ACCENT : c->my_vote < 0 ? COL_TEAM2 : COL_FG);
	const char *score = va("%d", c->score);
	float d = WP(18), cell = WP(28), sw = UI_TextWidth(st, score);
	qwl_rect_t u = Rect(x, cy - cell / 2, cell, cell), dn;
	UI_PicTint(RCentered(u, d, d), "icon-chevron-up", c->my_vote > 0 ? COL_ACCENT : UI_Hover() == up ? COL_WHITE : COL_FG_DIM, 1.0f);
	UI_TextAt(u.x + u.w + WP(2), cy - UI_CapHeight(st) / 2, st, score);
	dn = Rect(u.x + u.w + WP(4) + sw, u.y, cell, cell);
	UI_PicSpin(RCentered(dn, d, d), "icon-chevron-up", (float)M_PI,   // (the up chevron turned round)
	           c->my_vote < 0 ? COL_TEAM2 : UI_Hover() == down ? COL_WHITE : COL_FG_DIM, 1.0f);
	if (Mc_Open()) {
		UI_Region(up, u);
		UI_Region(down, dn);
		if (UI_Hover() == up) UI_Tooltip(c->my_vote > 0 ? "Take your upvote back" : "Upvote");
		if (UI_Hover() == down) UI_Tooltip(c->my_vote < 0 ? "Take your downvote back" : "Downvote");
	}
	return dn.x + dn.w;
}

// REPLY at x (the box opens under it; at the deepest level, none): its right.
static float Mc_ReplyAct(float x, float cy, const qwl_comment_t *c, int i, int depth)
{
	int id = Mc_Act(i, MC_A_REPLY);
	qbool on = mc_reply == c->id, hot = UI_Hover() == id;
	qwl_text_t t = TLabel(WP(10), on || hot ? COL_WHITE : COL_FG_DIM);
	float d = WP(17), w;
	if (!Mc_Open() || depth >= QWL_COMMENT_DEPTH) return x;
	t.track = 0.22f;
	w = d + WP(7) + UI_TextWidth(t, "REPLY");
	UI_PicTint(Rect(x, cy - d / 2, d, d), "icon-feedback", t.color, 1.0f);
	UI_TextAt(x + d + WP(7), cy - UI_CapHeight(t) / 2, t, "REPLY");
	UI_Region(id, Rect(x - WP(6), cy - MC_ACT_H / 2, w + WP(12), MC_ACT_H));
	return x + w;
}

// The actions' row at y: the votes, REPLY, the reactions' chips, the add.
static void Mc_Actions(float x, float y, const qwl_comment_t *c, int i, int depth)
{
	float cy = y + MC_ACT_H / 2;
	int k, n = Mc_Chips(c, mc_chip[i]), add = Mc_Act(i, MC_A_RX0 + MC_RX_SLOTS - 1);
	for (k = n; k < MC_RX_SLOTS; k++) mc_chip[i][k] = -1;
	x = Mc_Votes(x - WP(6), cy, c, i) + WP(18);
	x = Mc_ReplyAct(x, cy, c, i, depth) + WP(20);
	for (k = 0; k < n; k++) x += Mc_Chip(x, cy - MC_CHIP_H / 2, Mc_Act(i, MC_A_RX0 + k), c, mc_chip[i][k]) + MC_CHIP_GAP;
	mc_add_r[i] = Rect(x, cy - MC_CHIP_H / 2, MC_CHIP_H + WP(14), MC_CHIP_H);
	if (!Mc_Open()) return;
	if (mc_pick.open == c->id) {   // (the picker on it: it follows)
		mc_pick.at = mc_add_r[i];
		mc_pick.seen = true;
	}
	{
		qbool hot = UI_Hover() == add || mc_pick.open == c->id;
		UI_NineSlice(mc_add_r[i], MC_CHIP_H / 2, hot ? "rim-dim" : "rim-border", 1.0f);
		UI_PicTint(RCentered(mc_add_r[i], WP(16), WP(16)), "icon-smile", hot ? COL_WHITE : COL_FG_DIM, 1.0f);
		UI_Region(add, mc_add_r[i]);
		if (UI_Hover() == add) UI_Tooltip("React");
	}
}

// The trashcan at right on yours (once pressed: red, pressed again it goes).
static void Mc_Trash(float right, float cy, const qwl_comment_t *c, int i)
{
	int id = Mc_Act(i, MC_A_DEL);
	qbool armed = mc_armed == c->id && curtime - mc_armed_at < MC_ARM_SECS, hot = UI_Hover() == id;
	float d = WP(20);
	qwl_rect_t r = Rect(right - d - WP(6), cy - d / 2 - WP(6), d + WP(12), d + WP(12));
	UI_PicTint(RCentered(r, d, d), "icon-trash", armed ? COL_LOSS : hot ? COL_WHITE : COL_FG_DIM, 1.0f);
	UI_Region(id, r);
	if (hot) UI_Tooltip(armed ? "Press again to take it down" : "Take this comment down");
}

// Who said it and when (a removed one: Deleted), the trashcan on yours.
static void Mc_Head(float tx, float right, float y, const qwl_comment_t *c, int i)
{
	qwl_text_t nt = TName(WP(15), COL_WHITE), wt = TLabel(WP(9.5f), COL_FG_FAINT);
	float cy = y + MC_HEAD_H / 2, nw;
	nt.track = 0.04f;
	wt.track = 0.2f;
	if (c->deleted || !c->user_id) {
		nt.color = COL_FG_DIM;
		nw = UI_TextAt(tx, cy - UI_CapHeight(nt) / 2, nt, c->deleted ? "Deleted" : "Deleted account");
	}
	else nw = Draw_MrName(tx, cy - UI_CapHeight(nt) / 2, nt, c->who, c->who, (right - tx) / 2);
	UI_TextAt(tx + nw + WP(12), cy - UI_CapHeight(wt) / 2, wt, FmtAgo(c->at));
	if (c->can_delete && !c->deleted) Mc_Trash(right, cy, c, i);
}

static void Mc_Box(qwl_rect_t b, const mc_box_t *bx);

// Entry k at its top y: its portrait, who, its words, its actions, a reply's
// box, its folded replies said.
static void Mc_Comment(float x0, float y, float w, int k)
{
	int i = mc_lay.item[k], depth = mc_lay.depth[k];
	const qwl_comment_t *c = &mc_snap.items[i];
	float x = x0 + depth * MC_INDENT, tx = x + MC_AV + MC_TEXT_TO, right = x0 + w, ty = y + MC_ROW_PAD;
	qwl_emtext_t b = Mc_Body(right - tx);
	qbool shut = mc_lay.replies[k] && Mc_Shut(c->id);
	mc_drawn[i] = c->id;   // (a press on its regions is this one's, whatever the thread holds by then)
	if (c->deleted) UI_Circle(x + MC_AV / 2, ty + MC_AV / 2, MC_AV / 2, COL_SURFACE_3);
	else UI_Avatar(Rect(x, ty, MC_AV, MC_AV), c->user_id && c->avatar[0] ? c->avatar : NULL, 1.0f);
	Mc_Head(tx, right, ty, c, i);
	ty += MC_HEAD_H + MC_BODY_GAP;
	if (c->deleted) b.t.color = COL_FG_FAINT;
	Emoji_Paragraph(tx, ty + (MC_LINE_H - UI_CapHeight(b.t)) / 2, &b, c->deleted ? MC_TAKEN_DOWN : c->body);
	ty += mc_lay.body[k];
	if (!c->deleted) {
		ty += MC_ACT_GAP;
		Mc_Actions(tx, ty, c, i, depth);
		if (mc_lay.replies[k]) Mc_FoldButton(x + MC_AV / 2, ty + MC_ACT_H / 2, i, shut);
		ty += MC_ACT_H;
	}
	else if (mc_lay.replies[k]) Mc_FoldButton(x + MC_AV / 2, ty - mc_lay.body[k] / 2, i, shut);
	if (mc_reply == c->id) {
		mc_box_t bx = { &mc_redit, HIT_MRC_RFIELD, HIT_MRC_RSMILE, HIT_MRC_RSEND, HIT_MRC_RCANCEL, MC_FIELD_REPLY,
		                &mc_rsmile_r, NULL, "REPLY" };
		bx.hint = va("Reply to %s...", c->user_id ? c->who : "them");
		Mc_Box(Rect(tx, ty + MC_TOOL_GAP, right - tx, MC_BOX_H), &bx);
		ty += MC_TOOL_GAP + MC_BOX_H;
	}
	if (shut) {   // N REPLIES, pressable (the fold button's own)
		int id = Mc_Act(i, MC_A_FOLD);
		qwl_text_t mt = TLabel(WP(10), UI_Hover() == id ? COL_WHITE : COL_ACCENT_HOT);
		const char *more = mc_lay.replies[k] == 1 ? "1 REPLY" : va("%d REPLIES", mc_lay.replies[k]);
		float mw;
		mt.track = 0.22f;
		mw = UI_TextWidth(mt, more);
		UI_TextAt(tx, ty + (MC_MORE_H - UI_CapHeight(mt)) / 2, mt, more);
		UI_Region(id, Rect(tx - WP(6), ty, mw + WP(12), MC_MORE_H));
	}
}

// ---------------------------------------------------------------------------
// the boxes you write in

// Under the line: the smile (the picker), how much is left, CANCEL (a
// reply's), POST / REPLY.
static void Mc_Tools(float x, float y, float right, const mc_box_t *bx)
{
	qwl_outcome_t out = QWL_API_CommentsOutcome();
	int len = (int)strlen(bx->e->text);
	qwl_text_t ct = TLabel(WP(9), len >= MC_INPUT_MAX ? COL_LOSS : len >= MC_COUNT_FROM ? COL_FG_DIM : COL_FG_FAINT);
	qbool hot = UI_Hover() == bx->smile, open = mc_pick.open == (bx->focus == MC_FIELD_MAIN ? MC_MAIN : MC_REPLY);
	qwl_rect_t send = Rect(right - MC_POST_W, y, MC_POST_W, MC_TOOL_H);
	ct.track = 0.22f;
	*bx->smile_r = Rect(x - WP(6), y, MC_TOOL_H, MC_TOOL_H);
	if (open) {   // (the picker on it: it follows)
		mc_pick.at = *bx->smile_r;
		mc_pick.seen = true;
	}
	UI_PicTint(RCentered(*bx->smile_r, WP(20), WP(20)), "icon-smile", open ? COL_ACCENT : hot ? COL_WHITE : COL_FG_DIM, 1.0f);
	UI_Region(bx->smile, *bx->smile_r);
	if (hot) UI_Tooltip("Emoji");
	UI_TextAt(bx->smile_r->x + bx->smile_r->w + WP(10), y + (MC_TOOL_H - UI_CapHeight(ct)) / 2, ct, va("%d / %d", len, MC_INPUT_MAX));
	UI_Button(bx->send, send, len ? BTN_PRIMARY : BTN_MUTED, out.busy ? "POSTING..." : bx->send_label, 0);
	if (bx->cancel) UI_Button(bx->cancel, ROffset(send, -(MC_POST_W + WP(8)), 0), BTN_MUTED, "CANCEL", 0);
}

// A box at b: an outline, the line to write on (its hint while it's empty), the tools under it.
static void Mc_Box(qwl_rect_t b, const mc_box_t *bx)
{
	qbool focus = mc_focus == bx->focus;
	float right = b.x + b.w - MC_PAD;
	qwl_rect_t line = Rect(b.x + MC_PAD, b.y + MC_PAD, right - b.x - MC_PAD, MC_FIELD_H), hint = Rect(line.x, line.y, line.w, line.h - 2);
	UI_NineSlice(b, QWL_RADIUS_SOFT, focus ? "rim-dim" : "rim-border", 1.0f);
	if (!bx->e->text[0]) UI_TextBox(hint, TBody(14, COL_FG_DIM), HA_LEFT, VA_MIDDLE, bx->hint);   // (over the line: the field draws none)
	UI_TextLine(bx->field, line, bx->e, focus, FIELD_PLAIN);
	Mc_Tools(line.x, line.y + line.h + MC_TOOL_GAP, right, bx);
}

// The first box, your portrait beside it (closed, or signed out: that it
// is, nothing to type into), what was refused under it; its foot.
static float Mc_Compose(float x, float y, float w)
{
	qwl_outcome_t out = QWL_API_CommentsOutcome();
	qwl_text_t et = TLabel(WP(9), COL_LOSS);
	const char *me = Me_Now()->avatar_id;
	mc_box_t bx = { &mc_edit, HIT_MRC_FIELD, HIT_MRC_SMILE, HIT_MRC_POST, 0, MC_FIELD_MAIN, &mc_smile_r,
	                "Say something about the match...", "POST" };
	et.track = 0.25f;
	if (!Mc_Open()) {
		qwl_rect_t b = Rect(x, y, w, MC_FIELD_H + 2 * MC_PAD);
		UI_NineSlice(b, QWL_RADIUS_SOFT, "rim-border", 1.0f);
		UI_TextBox(b, TLabel(WP(10), COL_FG_DIM), HA_CENTER, VA_MIDDLE,
		           mc_snap.closed ? "COMMENTS ARE CLOSED ON THIS MATCH" : "SIGN IN TO COMMENT ON THIS MATCH");
		return y + b.h;
	}
	UI_Avatar(Rect(x, y + MC_PAD, MC_AV, MC_AV), me[0] ? me : NULL, 1.0f);   // (yours, beside the box: a comment's place)
	Mc_Box(Rect(x + MC_AV + MC_LINE_TO, y, w - MC_AV - MC_LINE_TO, MC_BOX_H), &bx);
	y += MC_BOX_H;
	if (out.error_gen != mc_err_seen && out.error[0]) {
		UI_TextFit(x + WP(4), y + WP(12), et, w, UI_Upper(out.error));
		y += WP(24);
	}
	return y;
}

// ---------------------------------------------------------------------------
// the picker

// Every emoji, a cell each, in a card under its anchor (over it when there's
// no room below, never under the top bar); a press outside shuts it.
static void Mc_Picker(void)
{
	int rows = (QWL_EMOJI + MC_PICK_COLS - 1) / MC_PICK_COLS, e, i;
	float w = MC_PICK_COLS * MC_PICK_CELL + 2 * MC_PICK_PAD, h = rows * MC_PICK_CELL + 2 * MC_PICK_PAD;
	float k = EaseOutCubic(Clamp01((float)(UI_Now() - mc_pick.t0) / 0.15f)), o;
	qwl_rect_t p = Rect(mc_pick.at.x, mc_pick.at.y + mc_pick.at.h + WP(8), w, h);
	signed char mine = -1;
	if (p.y + h > PAGE_BOTTOM) p.y = mc_pick.at.y - WP(8) - h;
	p.y = max(p.y, BAR_H + WP(8));
	p.x = bound(WP(16), p.x, CW - WP(16) - w);
	if (mc_pick.open > 0 && (i = Mc_Find(mc_pick.open)) >= 0) mine = mc_snap.items[i].my_rx;   // (a comment's: yours on it lit)
	UI_Backdrop(HIT_MRC_PICKBACK, Rect(0, 0, CW, CH));
	o = PushAlpha(k);
	UI_Drop(p, 18, 0.8f);
	UI_Box(p, COL_ROW);
	UI_Backdrop(HIT_MRC_PICKBACK, p);   // (between its cells: nothing)
	for (e = 0; e < QWL_EMOJI; e++) {
		qwl_rect_t c = Rect(p.x + MC_PICK_PAD + (e % MC_PICK_COLS) * MC_PICK_CELL, p.y + MC_PICK_PAD + (e / MC_PICK_COLS) * MC_PICK_CELL,
		                    MC_PICK_CELL, MC_PICK_CELL);
		qbool hot = UI_Hover() == HIT_MRC_PICK0 + e;
		float d = WP(24) * (hot ? 1.12f : 1.0f);
		if (hot || e == mine) UI_NineSlice(RInset(c, WP(2)), WP(8), e == mine ? "rr-accent-dim" : "rr-surface-row-hot", 1.0f);
		UI_Pic(RCentered(c, d, d), Emoji_Pic(e), 1.0f);
		UI_Region(HIT_MRC_PICK0 + e, c);
		if (hot) UI_Tooltip(va(":%s:", qwl_emoji[e].code));
	}
	PopAlpha(o);
}

static void Mc_PickOpen(int what, qwl_rect_t at)
{
	if (mc_pick.open == what) {
		mc_pick.open = 0;
		return;
	}
	mc_pick.open = what;
	mc_pick.at = at;
	mc_pick.t0 = UI_Now();
}

// ---------------------------------------------------------------------------
// qwl_mock_comments: a made-up thread, changed here

// One of its comments: what it answers (its id, 0 none), who ("": taken
// down; NULL: you), their portrait, how long ago, its score, its words.
typedef struct { int parent; const char *who, *avatar; double ago; int score; const char *body; } mc_mock_t;

static void Mc_MockAdd(const mc_mock_t *m)
{
	const qwl_me_t *me = Me_Now();
	qwl_comment_t *c;
	if (mc_snap.count >= QWL_COMMENTS_MAX) {
		QWL_TableFull("the made-up thread's comments (QWL_COMMENTS_MAX)", QWL_COMMENTS_MAX);
		return;
	}
	c = &mc_snap.items[mc_snap.count++];
	memset(c, 0, sizeof(*c));
	c->id = mc_snap.count;
	c->parent_id = m->parent;
	c->at = (double)time(NULL) - m->ago;
	c->score = m->score;
	c->my_rx = -1;
	c->deleted = m->who && !m->who[0];
	c->can_delete = !m->who;
	if (!c->deleted) {
		c->user_id = c->id;
		strlcpy(c->who, m->who ? m->who : me->username[0] ? me->username : "You", sizeof(c->who));
		strlcpy(c->avatar, m->who ? m->avatar : me->avatar_id, sizeof(c->avatar));
		strlcpy(c->body, m->body, sizeof(c->body));
	}
	mc_snap.total = mc_snap.count;
	mc_snap.gen--;   // (never a gen the API's could be: those count up from 0)
}

static void Mc_MockFill(void)
{
	static const mc_mock_t ex[] = {
		{ 0, "Milton", "avatar-14", 3600, 12, "that rl on the stairs in the last round was unreal :fire:" },
		{ 1, "ParadokS", "avatar-3", 3300, 3, "we had it until quad respawned, gg though" },
		{ 2, "Milton", "avatar-14", 3000, 1, "quad timing was 100% on purpose :cool:" },
		{ 3, "ParadokS", "avatar-3", 2800, 0, "sure it was :joy:" },
		{ 1, "Grisling", "avatar-22", 3100, 2, "the e1m2 decider was the best map of the night" },
		{ 0, "", "", 2500, 0, "" },
		{ 6, "wimpeeh", "avatar-9", 2400, 1, "reply under a comment that was taken down" },
		{ 0, NULL, NULL, 1500, 1, "rematch tonight?" },
		{ 8, "bernkaoch", "avatar-31", 1200, 4, "count me in, 21:00 on the eu server :handshake:" },
		{ 0, "Zero", "default-2", 600, -2, "Another top-level comment with a longer body that wraps over a couple of "
		                                   "lines, to see how the actions and the thread's lines sit under it." },
	};
	int k, len, fire = Emoji_At(":fire:", &len), goat = Emoji_At(":goat:", &len);
	memset(&mc_snap, 0, offsetof(qwl_comments_t, items));
	mc_snap.state = QWL_LADDER_READY;
	strlcpy(mc_snap.key, "mock", sizeof(mc_snap.key));
	for (k = 0; k < (int)(sizeof(ex) / sizeof(ex[0])); k++) Mc_MockAdd(&ex[k]);
	if (fire >= 0) {   // :fire:, yours...
		mc_snap.items[0].rx[fire] = 4;
		mc_snap.items[0].my_rx = (signed char)fire;
	}
	if (goat >= 0) mc_snap.items[0].rx[goat] = 2;   // ...and :goat:
	mc_snap.items[0].my_vote = 1;
	mc_snap.items[7].my_vote = -1;
}

// The thread: the server's, else (qwl_mock_comments) the made-up one, filled once.
static void Mc_Fetch(int match_id)
{
	if (!mc_mock) QWL_API_MatchComments(match_id, &mc_snap);
	else if (strcmp(mc_snap.key, "mock")) Mc_MockFill();
}

static void Mc_Vote(int i, int vote)
{
	qwl_comment_t *c = &mc_snap.items[i];
	if (!mc_mock) {
		QWL_API_CommentVote(mc_for, c->id, vote);
		return;
	}
	c->score += vote - c->my_vote;
	c->my_vote = (signed char)vote;
	mc_snap.gen--;
}

static void Mc_React(int i, int emoji)
{
	qwl_comment_t *c = &mc_snap.items[i];
	if (!mc_mock) {
		QWL_API_CommentReact(mc_for, c->id, emoji);
		return;
	}
	if (c->my_rx >= 0 && c->rx[c->my_rx] > 0) c->rx[c->my_rx]--;
	c->my_rx = (signed char)emoji;
	if (emoji >= 0 && emoji < QWL_EMOJI) c->rx[emoji]++;
	mc_snap.gen--;
}

static qbool Mc_Post(int parent, const char *body)
{
	mc_mock_t m = { 0, NULL, NULL, 0, 0, NULL };
	if (!mc_mock) return QWL_API_CommentPost(mc_for, parent, body);
	m.parent = parent;
	m.body = body;
	Mc_MockAdd(&m);
	return true;
}

static void Mc_Delete(int i)
{
	qwl_comment_t *c = &mc_snap.items[i];
	if (!c->can_delete || c->deleted) return;
	if (!mc_mock) {
		QWL_API_CommentDelete(c->id);
		return;
	}
	c->deleted = true;
	c->can_delete = false;
	c->user_id = 0;
	mc_snap.gen--;
}

qbool MrComments_Command(const char *name)
{
	if (strcmp(name, "qwl_mock_comments")) return false;
	mc_mock = Cmd_Argc() > 1 ? atoi(Cmd_Argv(1)) != 0 : !mc_mock;
	mc_snap.key[0] = '\0';   // (filled afresh, or the server's again)
	mc_snap.gen = -1000000;
	Mc_Reset();
	return true;
}

// ---------------------------------------------------------------------------
// the tab

// Another report's, or another account's (me: its id): afresh.
static void Mc_Afresh(int match_id, int me)
{
	mc_for = match_id;
	mc_me = me;
	Mc_Reset();
	mc_err_seen = QWL_API_CommentsOutcome().error_gen;
	CEditBox_Init(&mc_edit, MC_INPUT_MAX, MC_INPUT_MAX);
	CEditBox_Init(&mc_redit, MC_INPUT_MAX, MC_INPUT_MAX);
}

float Draw_MrComments(float x0, float y, float w, int match_id)
{
	const qwl_comments_t *T = &mc_snap;
	int k, i, me = Me_Now()->id;
	if (match_id != mc_for || (me > 0 && me != mc_me)) Mc_Afresh(match_id, me);
	Mc_Fetch(match_id);
	memset(mc_drawn, 0, sizeof(mc_drawn));
	mc_pick.seen = false;
	if (mc_reply && ((i = Mc_Find(mc_reply)) < 0 || mc_snap.items[i].deleted)) Mc_ReplyShut();   // (its comment gone or taken down)
	if (T->state != QWL_LADDER_READY || !Mc_Open()) {   // (no box to write in, nothing to react with: nothing held)
		Mc_ReplyShut();
		mc_focus = MC_FIELD_NONE;
		mc_pick.open = 0;
	}
	y = MrHeading(x0, y, w, "COMMENTS", T->state == QWL_LADDER_READY && T->total ? va("%d", T->total) : "");
	if (T->state != QWL_LADDER_READY) {
		qwl_rect_t r = Rect(x0, y, w, FETCH_PANEL_H);
		UI_Box(r, COL_ROW);
		Draw_Fetch(r, T->state, "THE COMMENTS", T->error);
		return y + FETCH_PANEL_H;
	}
	y = Mc_Compose(x0, y, w) + WP(18);
	if (!T->count) {
		UI_TextBox(Rect(x0, y + WP(30), w, 0), TBody(WP(13), COL_FG_DIM), HA_CENTER, VA_TOP,
		           T->closed ? "No comments." : "No comments yet. Be the first to say something about the match.");
		y += WP(80);
	}
	Mc_Layout(w);
	for (k = 0; k < mc_lay.n; k++) Mc_Thread(x0, y, k);   // the lines first, under it all (a few dozen at most)
	for (k = 0; k < mc_lay.n; k++) {
		float top = y + mc_lay.top[k];
		if (top + mc_lay.h[k] > 0 && top < CH) Mc_Comment(x0, top, w, k);
	}
	if (mc_pick.open && mc_pick.seen) Mc_Picker();
	else mc_pick.open = 0;   // (its anchor not drawn: scrolled out of sight, or its box gone)
	return y + mc_lay.total;
}

int MrComments_Count(int match_id)
{
	Mc_Fetch(match_id);   // (fetched with the report: the count's there before the tab is)
	return mc_snap.state == QWL_LADDER_READY ? mc_snap.total : 0;   // (another report's copy is replaced at once: QWLA_CacheGet)
}

// ---------------------------------------------------------------------------
// input

// A box's text posted (parent: the comment it answers, 0 none): emptied, let go.
static void Mc_Send(CEditBox *e, int parent)
{
	char body[QWL_COMMENT_TEXT];
	if (!e->text[0]) return;
	Emoji_Glyphs(e->text, body, sizeof(body));
	if (!Mc_Post(parent, body)) return;   // (only blanks: the field keeps it)
	mc_err_seen = QWL_API_CommentsOutcome().error_gen;   // (what this one meets is said afresh)
	CEditBox_Init(e, MC_INPUT_MAX, MC_INPUT_MAX);
	mc_focus = MC_FIELD_NONE;
	mc_pick.open = 0;
	if (parent) Mc_ReplyShut();
	Sound_Play(QWL_SND_CONFIRM);
}

// The reply's box posted (shut: nothing).
static void Mc_SendReply(void)
{
	if (mc_reply) Mc_Send(&mc_redit, mc_reply);
}

// An emoji picked: into its box's field at the caret as its :code: (spaced
// off a word before it; none of it when the field hasn't room for it whole),
// or your reaction on the comment (the same one again: taken back).
static void Mc_Picked(int e)
{
	if (mc_pick.open == MC_MAIN || mc_pick.open == MC_REPLY) {
		CEditBox *box = mc_pick.open == MC_MAIN ? &mc_edit : &mc_redit;
		size_t len = strlen(box->text), pos = box->pos < len ? box->pos : len;
		char code[32];
		int k, n = snprintf(code, sizeof(code), "%s:%s: ", pos && box->text[pos - 1] != ' ' ? " " : "", qwl_emoji[e].code);
		if (n > 0 && (size_t)n < sizeof(code) && len + (size_t)n <= box->max) {
			for (k = 0; code[k]; k++) CEditBox_Key(box, (unsigned char)code[k], (wchar)(unsigned char)code[k]);
		}
		mc_focus = mc_pick.open == MC_MAIN ? MC_FIELD_MAIN : MC_FIELD_REPLY;
	}
	else {
		int i = Mc_Find(mc_pick.open);
		if (i >= 0 && Mc_Open() && !mc_snap.items[i].deleted) Mc_React(i, mc_snap.items[i].my_rx == e ? -1 : e);
	}
	mc_pick.open = 0;
	Sound_Play(QWL_SND_TICK);
}

// Comment i's trashcan (yours, not taken down yet): armed, or armed and
// pressed again in time, taken down.
static void Mc_TrashPressed(int i)
{
	const qwl_comment_t *c = &mc_snap.items[i];
	if (!c->can_delete || c->deleted) return;
	if (mc_armed == c->id && curtime - mc_armed_at < MC_ARM_SECS) {
		Mc_Delete(i);
		mc_armed = 0;
		Sound_Play(QWL_SND_BACK);
		return;
	}
	mc_armed = c->id;
	mc_armed_at = curtime;
	Sound_Play(QWL_SND_TICK);
}

// One of the regions of the comment drawn in slot (found by the id it was
// drawn with; gone since: nothing): a vote (yours again: taken back), REPLY
// (its box, or shut), the fold, a chip (that reaction yours, or taken back),
// the add.
static void Mc_ActPressed(int slot, int a)
{
	const qwl_comment_t *c;
	int i = mc_drawn[slot] ? Mc_Find(mc_drawn[slot]) : -1, e;
	if (i < 0) return;
	c = &mc_snap.items[i];
	if (a == MC_A_DEL) {
		Mc_TrashPressed(i);
		return;
	}
	if (a == MC_A_UP || a == MC_A_DOWN) {
		int v = a == MC_A_UP ? 1 : -1;
		if (Mc_Open()) Mc_Vote(i, c->my_vote == v ? 0 : v);
	}
	else if (a == MC_A_REPLY) {
		CEditBox_Init(&mc_redit, MC_INPUT_MAX, MC_INPUT_MAX);
		if (mc_reply == c->id) Mc_ReplyShut();
		else {
			mc_reply = c->id;
			mc_focus = MC_FIELD_REPLY;
		}
	}
	else if (a == MC_A_FOLD) Mc_Fold(c->id);
	else if (a == MC_A_RX0 + MC_RX_SLOTS - 1) Mc_PickOpen(c->id, mc_add_r[slot]);
	else if ((e = mc_chip[slot][a - MC_A_RX0]) >= 0 && Mc_Open()) Mc_React(i, c->my_rx == e ? -1 : e);
	Sound_Play(QWL_SND_TICK);
}

// Which field a press leaves with the keys (an emoji picked into a box: that box's).
static int Mc_FocusAfter(int id)
{
	if (id == HIT_MRC_FIELD) return MC_FIELD_MAIN;
	if (id == HIT_MRC_RFIELD) return mc_reply ? MC_FIELD_REPLY : MC_FIELD_NONE;
	if (id >= HIT_MRC_PICK0 && id <= HIT_MRC_PICK_LAST) return mc_focus;
	return MC_FIELD_NONE;
}

qbool MrComments_Click(int id)
{
	qbool picker = id == HIT_MRC_SMILE || id == HIT_MRC_RSMILE || id == HIT_MRC_PICKBACK || (id >= HIT_MRC_PICK0 && id <= HIT_MRC_PICK_LAST)
	            || (id >= HIT_MRC_ACT0 && id <= HIT_MRC_ACT_LAST && (id - HIT_MRC_ACT0) % MC_ACTS == MC_A_RX0 + MC_RX_SLOTS - 1);
	mc_focus = Mc_FocusAfter(id);
	if (!picker) mc_pick.open = 0;   // (a press elsewhere shuts it)
	if (id == HIT_MRC_POST) Mc_Send(&mc_edit, 0);
	else if (id == HIT_MRC_RSEND) Mc_SendReply();
	else if (id == HIT_MRC_RCANCEL) {
		Mc_ReplyShut();
		Sound_Play(QWL_SND_BACK);
	}
	else if (id == HIT_MRC_SMILE || id == HIT_MRC_RSMILE) {
		Mc_PickOpen(id == HIT_MRC_SMILE ? MC_MAIN : MC_REPLY, id == HIT_MRC_SMILE ? mc_smile_r : mc_rsmile_r);
		Sound_Play(QWL_SND_TICK);
	}
	else if (id == HIT_MRC_PICKBACK) mc_pick.open = 0;
	else if (id >= HIT_MRC_PICK0 && id <= HIT_MRC_PICK_LAST) Mc_Picked(id - HIT_MRC_PICK0);
	else if (id >= HIT_MRC_ACT0 && id <= HIT_MRC_ACT_LAST) Mc_ActPressed((id - HIT_MRC_ACT0) / MC_ACTS, (id - HIT_MRC_ACT0) % MC_ACTS);
	else if (id != HIT_MRC_FIELD && id != HIT_MRC_RFIELD) return false;
	return true;
}

// ESC shuts the picker first; a field held: its keys (ENTER posts, ESC lets
// go). A reply's field with its box shut has none.
qbool MrComments_Key(int key, wchar unichar)
{
	CEditBox *e = mc_focus == MC_FIELD_MAIN ? &mc_edit : &mc_redit;
	if (key == K_ESCAPE && mc_pick.open) {
		mc_pick.open = 0;
		return true;
	}
	if (mc_focus == MC_FIELD_REPLY && !mc_reply) mc_focus = MC_FIELD_NONE;
	if (mc_focus == MC_FIELD_NONE || key == K_MOUSE1 || key == K_MOUSE2) return false;
	if (key == K_ENTER || key == KP_ENTER) {
		if (mc_focus == MC_FIELD_REPLY) Mc_SendReply();
		else Mc_Send(e, 0);
	}
	else if (key == K_ESCAPE) mc_focus = MC_FIELD_NONE;
	else if (key == K_MWHEELUP || key == K_MWHEELDOWN || key == K_PGUP || key == K_PGDN) return false;   // (the page scrolls)
	else CEditBox_Key(e, key, unichar);
	return true;
}

void MrComments_Leave(void)
{
	mc_focus = MC_FIELD_NONE;
	mc_pick.open = 0;
}

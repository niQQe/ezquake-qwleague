/*
QWLeague screen — HOME's news: the changelog. Under the season's copy, a
card with the newest update (NEW on it while this player hasn't read it);
pressed (or the top bar's PATCH NOTES, on any page), the patch notes open
over the page, centred on the screen: every update, newest first,
each laid out as the web writes it ("## " headings, "- " bullets, blank-line
paragraphs; a paragraph that is a short line alone, or all bold, reads as a
heading). Opening them marks them read (POST /api/changelog/seen).
*/

#include "qwl_menu.h"

enum {
	HIT_NEWS_CARD = QWL_HITS_HOME + 500,   // the card: the notes open
	HIT_NEWS_SHADE,                        // the shade around them: closed
	HIT_NEWS_X
};

#define NW_BLOCKS     384      // the notes' blocks, all the entries' together
#define NW_POOL       (QWL_CHANGES_MAX * QWL_CHANGE_BODY)
#define NW_HEAD_LEN   48       // a paragraph a lone line this short, no full stop, reads as a heading
#define NW_CARD_H     150      // the card on HOME this tall (its width: the copy's)...
#define NW_CARD_R     14       // ...its corners this round
#define NW_W          WP(860)  // the notes this wide at most...
#define NW_PAD        WP(40)   // ...their text this far in
#define NW_HEAD_H     WP(104)  // ...their head this tall
#define NW_TEXT_W     WP(680)  // ...a line this long at most (reading measure)
#define NW_RADIUS     WP(24)   // ...their corners this round (the text stops short of the bottom ones)...
#define NW_MARGIN     WP(24)   // ...this far off the top bar, and as far off the screen's foot

typedef enum { NB_HEAD, NB_PARA, NB_BULLET } nw_kind_t;
typedef struct { nw_kind_t kind; int entry; const char *text; } nw_block_t;

TRANSIENT static qwl_changes_t      nw;               // the entries, as last fetched
TRANSIENT static qwl_changes_seen_t nw_seen;          // ...what this player has read of them
TRANSIENT static nw_block_t         nw_blocks[NW_BLOCKS];
TRANSIENT static int                nw_block_n, nw_first[QWL_CHANGES_MAX + 1];   // entry e: blocks [first[e], first[e+1])
TRANSIENT static char               nw_pool[NW_POOL];
TRANSIENT static int                nw_laid = -1;     // the snapshot's gen the blocks were laid out from
TRANSIENT static float              nw_h[QWL_CHANGES_MAX], nw_h_w = -1, nw_h_s;   // entry e's height, measured at nw_h_w wide, nw_h_s scale (-1: again)
static qbool        nw_open;                          // the notes are up
static int          nw_seen_at_open;                  // ...NEW on what was unread as they opened
static qwl_scroll_t nw_scroll;
TRANSIENT static float nw_k;                          // ...how far in

// ---------------------------------------------------------------------------
// the text, as written

// Inline marks dropped (the screen's text has no bold): ** __ ~~ ` and a
// lone * (an _ stays: it's in names like scr_allowsnap).
static void Nw_Plain(char *s)
{
	char *w = s;
	for (; *s; s++) {
		if ((s[0] == '_' && s[1] == '_') || (s[0] == '~' && s[1] == '~')) { s++; continue; }
		if (*s == '*' || *s == '`') continue;
		*w++ = *s;
	}
	*w = '\0';
}

static qbool Nw_Bullet(const char *l)
{
	while (*l == ' ' || *l == '\t') l++;
	return (l[0] == '-' || (l[0] == '*' && l[1] != '*')) && (l[1] == ' ' || l[1] == '\t');
}

static const char *Nw_Strip(const char *l)
{
	while (*l == ' ' || *l == '\t') l++;
	return l;
}

// The entries' bodies into blocks, the hard-wrapped lines joined back into
// paragraphs (a bullet's indented lines are its own). Once a snapshot.
static void Nw_Layout(void)
{
	char *pool = nw_pool, *end = nw_pool + sizeof(nw_pool);
	int e;
	nw_block_n = 0;
	nw_laid = nw.gen;
	nw_h_w = -1;
	for (e = 0; e < nw.count; e++) {
		const char *p = nw.items[e].body;
		nw_block_t *cur = NULL;
		int lines = 0;   // the source lines in cur
		nw_first[e] = nw_block_n;
		while (*p) {
			const char *nl = strchr(p, '\n'), *l;
			size_t len = nl ? (size_t)(nl - p) : strlen(p);
			char line[QWL_CHANGE_BODY];
			size_t got;
			strlcpy(line, p, min(len + 1, sizeof(line)));
			got = strlen(line);   // (what fitted)
			if (got && line[got - 1] == '\r') line[got - 1] = '\0';
			p += len + (nl ? 1 : 0);
			l = Nw_Strip(line);
			if (!*l) { cur = NULL; continue; }                                    // a blank line ends the block
			if (nw_block_n >= NW_BLOCKS || end - pool < (ptrdiff_t)strlen(line) + 2) break;
			if (l[0] == '#' && l[1] == '#') {                                      // "## " a heading, a line alone
				l += 2;
				cur = &nw_blocks[nw_block_n++];
				*cur = (nw_block_t){ NB_HEAD, e, pool };
				pool += strlcpy(pool, Nw_Strip(l), end - pool) + 1;
				cur = NULL;
				continue;
			}
			if (Nw_Bullet(line) || !cur || (cur->kind == NB_BULLET && line[0] != ' ' && line[0] != '\t')) {
				qbool bullet = Nw_Bullet(line);
				cur = &nw_blocks[nw_block_n++];
				*cur = (nw_block_t){ bullet ? NB_BULLET : NB_PARA, e, pool };
				pool += strlcpy(pool, bullet ? Nw_Strip(l + 1) : l, end - pool) + 1;
				lines = 1;
			}
			else {                                                                  // the line before's, carried on
				pool[-1] = ' ';
				pool += strlcpy(pool, l, end - pool) + 1;
				lines++;
			}
			// a short line alone, or one all bold, a heading (as the notes are written)
			if (cur->kind == NB_PARA && lines == 1) {
				size_t n = strlen(cur->text);
				qbool bold = n > 4 && !strncmp(cur->text, "**", 2) && strstr(cur->text + 2, "**") == cur->text + n - 2;
				if (bold || (n <= NW_HEAD_LEN && !strchr(".,:;!?", cur->text[n - 1]))) cur->kind = NB_HEAD;
			}
			else if (cur->kind == NB_HEAD) cur->kind = NB_PARA;                     // a second line: a paragraph after all
		}
		nw_first[e + 1] = nw_block_n;
	}
	for (e = 0; e < nw_block_n; e++) Nw_Plain((char *)nw_blocks[e].text);
	for (e = nw.count; e < QWL_CHANGES_MAX; e++) nw_first[e + 1] = nw_block_n;
}

static void Nw_Fetch(void)
{
	QWL_API_Changes(&nw);
	QWL_API_ChangesSeen(&nw_seen);
	if (nw.gen != nw_laid) Nw_Layout();
}

// Entry e unread (its version past what this player has read; the notes up:
// as they were when opened).
static qbool Nw_Unread(int e)
{
	int seen = nw_open ? nw_seen_at_open : nw_seen.seen;
	return nw_seen.state == QWL_LADDER_READY && nw.items[e].version > seen;
}

static void Nw_Pill(float x, float cy, const char *label)
{
	qwl_text_t t = TLabel(WP(8.5f), COL_INK);
	qwl_rect_t pill = Rect(x, cy - WP(9), UI_TextWidth(t, label) + WP(14), WP(18));
	t.track = 0.3f;
	UI_PicTint(RInsetXY(pill, -WP(18), -WP(10)), "glow-white", COL_ACCENT, 0.25f + 0.15f * (float)sin(UI_AnimTime() * 3));
	UI_Card(pill, COL_ACCENT);
	UI_TextBox(pill, t, HA_CENTER, VA_MIDDLE, label);
}

static const char *Nw_When(double at)
{
	return at > 0 ? UI_Upper(FmtDate(at, "%d %b %Y")) : "";
}

// ---------------------------------------------------------------------------
// the card on HOME

// The newest update under the season's copy, at (x, y) w wide; nothing
// while there's none (yet, or the fetch failed: the copy above stands alone).
void Draw_NewsCard(float x, float y, float w, float e)
{
	const qwl_change_t *c;
	qwl_rect_t r = Rect(x, y, w, NW_CARD_H);
	float hk = UI_HoverK(HIT_NEWS_CARD), o, ty;
	qwl_text_t k = TLabel(11, COL_ACCENT), t = THead(22, COL_WHITE), b = TBody(13, COL_FG_2), go = TLabel(10, hk > 0.5f ? COL_WHITE : COL_ACCENT);
	const char *excerpt = NULL;
	int i;
	Nw_Fetch();
	if (nw.state != QWL_LADDER_READY || !nw.count || e <= 0) return;
	c = &nw.items[0];
	for (i = nw_first[0]; i < nw_first[1] && !excerpt; i++) if (nw_blocks[i].kind != NB_HEAD) excerpt = nw_blocks[i].text;
	o = PushAlpha(e);
	k.track = 0.35f;
	go.track = 0.3f;
	UI_GrowBegin(HIT_NEWS_CARD, r);   // under the pointer it grows a little (as every press-able)
	UI_Region(HIT_NEWS_CARD, r);
	UI_NineSliceTint(r, NW_CARD_R, "rr-white", ColorMix(COL_SURFACE_2, COL_SURFACE, hk), 1.0f);
	ty = r.y + 20;
	{
		float kw = UI_TextAt(r.x + 20, ty, k, "WHAT'S NEW");
		if (Nw_Unread(0)) Nw_Pill(r.x + 20 + kw + 12, ty + UI_CapHeight(k) / 2, "NEW");
		UI_TextBox(Rect(r.x, ty, r.w - 20, 0), TLabel(10, COL_FG_DIM), HA_RIGHT, VA_TOP, Nw_When(c->published_at));
	}
	UI_TextFit(r.x + 20, ty + 24, t, r.w - 40, UI_Upper(c->title));
	if (excerpt) {
		UI_ClipBegin(Rect(r.x + 20, ty + 52, r.w - 40, 38));
		UI_Paragraph(r.x + 20, ty + 58, b, r.w - 40, 18, excerpt);
		UI_ClipEnd();
	}
	UI_TextAt(r.x + 20 + 4 * hk, r.y + r.h - 28, go, "READ THE PATCH NOTES  >");
	UI_GrowEnd();
	PopAlpha(o);
}

// ---------------------------------------------------------------------------
// the notes

static void Nw_Open(qbool open)
{
	if (open == nw_open) return;
	nw_open = open;
	if (open) {
		Nw_Fetch();
		nw_seen_at_open = nw_seen.state == QWL_LADDER_READY ? nw_seen.seen : INT_MAX;
		if (nw_seen.state == QWL_LADDER_READY && nw_seen.seen < nw_seen.version) QWL_API_ChangesRead();
		UI_ScrollReset(&nw_scroll);
	}
	UI_Sound(open ? QWL_SND_CONFIRM : QWL_SND_BACK);
}

// An entry's blocks from (x, y), w wide; drawn only when `draw` (else just
// measured: the height they take).
static float Nw_Entry(int e, float x, float y, float w, qbool draw)
{
	const qwl_change_t *c = &nw.items[e];
	qwl_text_t k = TLabel(WP(10), COL_FG_DIM), t = THead(WP(28), COL_WHITE), h = THead(WP(16), COL_WHITE), b = TBody(WP(14), COL_FG);
	float y0 = y, lh = WP(22);
	int i;
	k.track = 0.3f;
	if (draw) {
		float kw = UI_TextAt(x, y, k, va("%s  -  UPDATE %d", Nw_When(c->published_at), c->version));
		if (Nw_Unread(e)) Nw_Pill(x + kw + WP(12), y + UI_CapHeight(k) / 2, "NEW");
	}
	y += UI_CapHeight(k) + WP(16);
	if (draw) UI_Paragraph(x, y, t, w, WP(34), UI_Upper(c->title));
	y += UI_ParagraphHeight(t, w, WP(34), UI_Upper(c->title)) + WP(18);
	for (i = nw_first[e]; i < nw_first[e + 1]; i++) {
		const nw_block_t *bl = &nw_blocks[i];
		if (bl->kind == NB_HEAD) {
			y += i > nw_first[e] ? WP(14) : 0;
			if (draw) UI_Paragraph(x, y, h, w, WP(24), UI_Upper(bl->text));
			y += UI_ParagraphHeight(h, w, WP(24), UI_Upper(bl->text)) + WP(12);
		}
		else if (bl->kind == NB_BULLET) {
			if (draw) {
				UI_Fill(Rect(x + WP(4), y + UI_CapHeight(b) / 2 - WP(2), WP(5), WP(5)), COL_ACCENT);
				UI_Paragraph(x + WP(20), y, b, w - WP(20), lh, bl->text);
			}
			y += UI_ParagraphHeight(b, w - WP(20), lh, bl->text) + WP(8);
		}
		else {
			if (draw) UI_Paragraph(x, y, b, w, lh, bl->text);
			y += UI_ParagraphHeight(b, w, lh, bl->text) + WP(14);
		}
	}
	return y - y0;
}

// The notes over the page (the screen's overlay, over any page): every update, newest first.
void Draw_NewsReader(float dt)
{
	qwl_rect_t card, view;
	float a, x, y, w, top;
	int e;
	nw_k = UI_Ease(nw_k, nw_open ? 1.0f : 0.0f, dt, 12.0f);
	if (nw_k < 0.01f) return;
	Nw_Fetch();
	UI_ScrollStep(&nw_scroll, dt);
	a = PushAlpha(nw_k);
	UI_Fill(Rect(0, 0, CW, CH), QWL_RGB(QWL_HEX_SHADE, 210));
	UI_Backdrop(HIT_NEWS_SHADE, Rect(0, 0, CW, CH));
	card = RCentered(Rect(0, 0, CW, CH), min(NW_W, CW - WP(64)), CH - 2 * (BAR_H + NW_MARGIN));   // the screen's middle, clear of the bar
	card = ROffset(card, 0, WP(16) * (1 - nw_k));
	UI_Pic(Rect(card.x - card.w * 0.2f, card.y - WP(120), card.w * 1.4f, WP(420)), "glow-accent", 0.18f);
	UI_NineSliceTint(card, NW_RADIUS, "rr-white", COL_SURFACE, 1.0f);
	UI_Backdrop(HIT_MODAL, card);   // the card itself: no click through to the shade

	// head: what it is, the way out
	{
		qwl_text_t k = TLabel(WP(10), COL_ACCENT), t = THead(WP(34), COL_WHITE);
		k.track = 0.4f;
		UI_TextAt(card.x + NW_PAD, card.y + WP(30), k, "PATCH NOTES");
		UI_TextAt(card.x + NW_PAD, card.y + WP(52), t, "WHAT'S NEW");
		Draw_Cross(Rect(card.x + card.w - NW_PAD - WP(32), card.y + WP(40), WP(32), WP(32)), HIT_NEWS_X, 1);
		UI_Fill(Rect(card.x + NW_PAD, card.y + NW_HEAD_H, card.w - 2 * NW_PAD, 1), COL_RULE);
	}

	view = Rect(card.x, card.y + NW_HEAD_H + 1, card.w, card.h - NW_HEAD_H - 1 - NW_RADIUS);
	w = min(NW_TEXT_W, view.w - 2 * NW_PAD);
	x = card.x + NW_PAD;
	if (nw.state != QWL_LADDER_READY && !nw.count) {
		Draw_Fetch(RInset(view, NW_PAD), nw.state, "PATCH NOTES", nw.error);
		nw_scroll.max = 0;
		PopAlpha(a);
		return;
	}
	if (w != nw_h_w || qwl_ui.s != nw_h_s) {   // the entries measured: once a layout, a width, a scale
		for (e = 0; e < nw.count; e++) nw_h[e] = Nw_Entry(e, x, 0, w, false);
		nw_h_w = w; nw_h_s = qwl_ui.s;
	}
	UI_ClipBegin(view);
	top = y = view.y + WP(34) - nw_scroll.pos;
	for (e = 0; e < nw.count; e++) {
		float h = nw_h[e];
		if (y + h > view.y && y < view.y + view.h) Nw_Entry(e, x, y, w, true);   // only what shows drawn
		y += h + WP(26);
		if (e < nw.count - 1) UI_Fill(Rect(x, y - WP(4), view.w - 2 * NW_PAD, 1), COL_RULE);
		y += WP(30);
	}
	UI_ClipEnd();
	nw_scroll.max = max(0.0f, y + nw_scroll.pos - top - view.h + WP(34) + WP(20));
	if (nw_scroll.max - nw_scroll.pos > 1)   // more under it: its foot fading into the card
		UI_PicTint(Rect(view.x, view.y + view.h - WP(70), view.w, WP(70)), "ramp", COL_SURFACE, 1.0f);
	PopAlpha(a);
}

qbool News_Click(int id)
{
	if (id == HIT_NEWS_CARD) Nw_Open(true);
	else if (id == HIT_NEWS_SHADE || id == HIT_NEWS_X) Nw_Open(false);
	else return false;
	return true;
}

// The notes up: they own ESC and the scroll keys.
qbool News_Key(int key)
{
	if (!nw_open) return false;
	switch (key) {
		case K_ESCAPE: case K_BACKSPACE: Nw_Open(false); break;
		case K_UPARROW:    UI_ScrollBy(&nw_scroll, -60);  break;
		case K_DOWNARROW:  UI_ScrollBy(&nw_scroll, 60);   break;
		case K_MWHEELUP:   UI_ScrollBy(&nw_scroll, -120); break;
		case K_MWHEELDOWN: UI_ScrollBy(&nw_scroll, 120);  break;
		case K_PGUP:       UI_ScrollBy(&nw_scroll, -400); break;
		case K_PGDN:       UI_ScrollBy(&nw_scroll, 400);  break;
		case K_HOME:       UI_ScrollReset(&nw_scroll);    break;
		default: return key != K_MOUSE1 && key != K_MOUSE2 && key != '`' && key != '~';   // the rest stays here, but the pointer and the console
	}
	return true;
}

// qwl_news [0|1]: the notes up / down (scripting, screenshots)
qbool News_Command(const char *name)
{
	if (strcmp(name, "qwl_news")) return false;
	if (Cmd_Argc() < 2 || atoi(Cmd_Argv(1))) Page_Go(TAB_HOME);   // they're HOME's
	Nw_Open(Cmd_Argc() > 1 ? atoi(Cmd_Argv(1)) != 0 : !nw_open);
	return true;
}

void News_Toggle(void)
{
	Nw_Open(!nw_open);
}

qbool News_IsOpen(void)
{
	return nw_open;
}

// What's read is fetched fresh (small); the entries counted are as HOME last
// fetched them (not copied a frame for this): none in yet, one.
int News_Unread(void)
{
	int e, n = 0;
	QWL_API_ChangesSeen(&nw_seen);
	if (nw_seen.state != QWL_LADDER_READY || nw_seen.seen >= nw_seen.version) return 0;
	for (e = 0; e < nw.count; e++) n += nw.items[e].version > nw_seen.seen;
	return max(n, 1);
}

void News_Persist(qwl_persist_t *p)
{
	PERSIST(p, nw_open);
	PERSIST(p, nw_seen_at_open);
	PERSIST(p, nw_scroll);
}

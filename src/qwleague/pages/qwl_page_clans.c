/*
QWLeague screen — CLANS: the directory (its modes on the sub-bar, a search,
a card a clan) and the page's hooks. A clan stepped into (its tabs holding
the top bar, a way back) is qwl_page_clan.c's; what the page's files share,
qwl_page_clans.h.
*/

#include "qwl_page_clans.h"

static int    clan_mode = 0;             // 0 4on4, 1 2on2
static qwl_scroll_t clan_scroll;         // the directory's, and a clan's
TRANSIENT static double clan_list_t0 = -10;
TRANSIENT static int    clan_hit[CLAN_HITS];       // region slot -> index into the directory
TRANSIENT static float  clan_hover_k[QWL_CLANS_MAX];   // each clan's hover, eased (by the clan, not its card's region: those move as it scrolls)
TRANSIENT static qwl_clans_t clan_list_cache;      // last directory snapshot (for clicks; the prefetch's too)
TRANSIENT static CEditBox clan_search;               // the directory's search: clans whose name or tag holds it...
TRANSIENT static qbool    clan_search_on;            // ...has the keys

static const char *ClanModeId(void) { return clan_mode ? "2on2" : "4on4"; }

qwl_scroll_t *Clans_Scroll(void) { return &clan_scroll; }

static void Clans_Mode(int m)
{
	m = m ? 1 : 0;
	if (m == clan_mode) return;
	clan_mode = m;
	UI_ScrollReset(&clan_scroll);
	clan_list_t0 = UI_Now();
	Sound_Play(QWL_SND_TICK);
}

static void Clans_Open(int idx)
{
	if (idx >= 0 && idx < clan_list_cache.count && idx < QWL_CLANS_MAX) Clan_Open(&clan_list_cache.clans[idx]);
}

// Out of a clan, to the directory (arriving again, from its top).
static void Clans_ToDirectory(void)
{
	Clan_Close();
	clan_list_t0 = UI_Now();
	UI_ScrollReset(&clan_scroll);
}

static void Clans_Back(void)
{
	Clans_ToDirectory();
	Sound_Play(QWL_SND_BACK);
}

static qbool ClanHasMe(const qwl_clan_t *c, const char *me)
{
	int i;
	for (i = 0; i < c->brief_count; i++) if (!strcasecmp(c->brief[i].username, me)) return true;
	return false;
}

// Kit: shirt over pants, as a small two-tone pill.
static void Draw_Kit(float x, float cy, const qwl_clan_t *c)
{
	UI_NineSliceTint(Rect(x, cy - 5, 22, 10), 5, "rr-white", QwSwatch(c->topcolor, 255), 1.0f);
	UI_NineSliceTint(Rect(x + 11, cy - 5, 11, 10), 5, "rr-white", QwSwatch(c->bottomcolor, 255), 1.0f);
	UI_Fill(Rect(x + 11, cy - 5, 5, 10), QwSwatch(c->bottomcolor, 255));
}

// A kit colour as the card's fill: the scoreboard's swatch lifted toward its
// bright (all the way when lit, k); black (16, no bright of its own) black.
static color_t Clan_KitFill(int c, float k)
{
	return c >= 16 ? QwSwatch(16, 255) : ColorMix(QwSwatch(c, 255), QwBright(c, 255), 0.6f + 0.4f * k);
}

#define CC_RADIUS    12      // a card in the directory: its corners...
#define CC_HEAD      0.5f    // ...its top half the clan's kit: the shirt, cut on a slant into the pants...
#define CC_HEAD_DEEPEN 0.30f // ...darkening this much down to its foot...
#define CC_SLANT     0.24f   // ...the cut leaning this much of the width across the band...
#define CC_TAG_W     0.78f   // ...its tag across it, at most this much of the width wide, this much of the band tall
#define CC_TAG_H     0.36f
#define CC_TEXT_LINES 2      // its tagline at most this many lines, centred
#define CC_TALL      1.62f   // it this many times as tall as wide, about this wide (as many a row as fit)
#define CC_W         170

// A clan in the directory (after Overwatch's clan cards): its top half the
// clan's kit — the shirt, cut on a slant into the pants — its tag across it;
// under it its kit as a pill, its name large and centred, its tagline in small
// capitals (as many lines as there's room for), and along its foot how many
// and how many online. Under the pointer it grows, its kit lit, its edge in
// its colour; yours edged in the accent.
static void Draw_ClanCard(qwl_rect_t r, int idx, const qwl_clan_t *c, qbool mine, int slot, float dt)
{
	qbool hot = slot >= 0 && UI_Hover() == HIT_CLAN0 + slot;
	float k, y;
	qwl_rect_t head = Rect(r.x, r.y, r.w, (float)(int)(r.h * CC_HEAD));
	clan_hover_k[idx] = UI_Ease(clan_hover_k[idx], hot ? 1.0f : 0.0f, dt, 14.0f);
	k = clan_hover_k[idx];
	UI_GrowBeginK(r, slot >= 0 ? UI_HoverKQuick(HIT_CLAN0 + slot) : 0);   // under the pointer all of it grows a little

	// the card, its top half the clan's kit: the shirt, the pants beyond a
	// slant through the middle, lifted when lit, deepening towards its foot;
	// its tag across them in white. (The panel only under it: beneath, its
	// corners' soft edges would show it.)
	UI_ClipBegin(Rect(r.x, head.y + head.h, r.w, r.h - head.h));
	UI_NineSliceTint(r, CC_RADIUS, "rr-white", COL_ROW, 1.0f);
	UI_ClipEnd();
	{
		color_t shirt = Clan_KitFill(c->topcolor, k), pants = Clan_KitFill(c->bottomcolor, k);
		float sl = head.w * CC_SLANT, cut = head.x + (head.w - sl) / 2;
		qwl_rect_t band = Rect(head.x, head.y, head.w, head.h + CC_RADIUS * 2);   // (its foot's corners under the clip)
		qwl_text_t tg = THead((float)(int)(head.h * CC_TAG_H), COL_WHITE);
		char tag[sizeof(c->team)];
		float tw;
		UI_ClipBegin(head);
		UI_NineSliceTint(band, CC_RADIUS, "rr-white", shirt, 1.0f);
		UI_ClipEnd();
		UI_ClipBegin(Rect(cut + sl, head.y, head.x + head.w - cut - sl, head.h));
		UI_NineSliceTint(band, CC_RADIUS, "rr-white", pants, 1.0f);
		UI_ClipEnd();
		UI_PicTint(Rect(cut, head.y, sl, head.h), "slant-cap-r", pants, 1.0f);
		UI_PicTint(head, "ramp", COL_BLACK, CC_HEAD_DEEPEN);   // (deeper towards its foot: it stands off the card under it)
		tg.track = 0.04f;
		strlcpy(tag, QwPlain(c->team), sizeof(tag));   // (raw QW text: its colour chars plain)
		tw = UI_TextWidth(tg, tag);
		tw = min(tw, head.w * CC_TAG_W);
		Draw_ShadowText(head.x + (head.w - tw) / 2, head.y + (head.h - UI_CapHeight(tg)) / 2, tg, head.w * CC_TAG_W, tag);
	}

	// under it: its kit, its name, its tagline
	y = head.y + head.h + 4;
	Draw_Kit(r.x + r.w / 2 - 11, y + 5, c);
	{
		qwl_text_t nm = THead(24, COL_WHITE), tl = TLabel(9, COL_FG_2);
		float nw = UI_TextWidth(nm, c->name);
		int lines;
		nm.track = 0.01f;
		tl.track = 0.12f;
		y += 22;
		UI_TextFit(r.x + (r.w - min(nw, r.w - 36)) / 2, y, nm, r.w - 36, c->name);
		y += UI_CapHeight(nm) + 14;
		lines = min(CC_TEXT_LINES, (int)((r.y + r.h - 32 - 6 - y) / 15));   // (no further than the foot)
		if (lines > 0) UI_ParagraphCentred(r.x + r.w / 2, y, tl, r.w - 40, 15, lines, UI_Upper(c->tagline[0] ? c->tagline : "No description yet."));
	}

	// along its foot: how many, how many online, where from
	{
		qwl_text_t f = TLabel(9, COL_FG_DIM), o = TLabel(9, COL_WIN);
		float fy = r.y + r.h - 32;
		f.track = o.track = 0.2f;
		UI_Fill(Rect(r.x + 14, fy, r.w - 28, 1), COL_RULE);
		UI_TextBox(Rect(r.x + 18, fy, r.w, 32), f, HA_LEFT, VA_MIDDLE, va("%d MEMBERS", c->member_count));
		if (c->online_count) UI_TextBox(Rect(r.x, fy, r.w - 44, 32), o, HA_RIGHT, VA_MIDDLE, va("%d ONLINE", c->online_count));
		Draw_Flag(r.x + r.w - 34, fy + 16, c->country);
	}
	UI_NineSliceTint(r, CC_RADIUS, "rim-white", COL_BOX_RIM, 1.0f);   // (a box's edge, as UI_Card's)
	if (mine) UI_NineSlice(r, CC_RADIUS, "rim-accent", 0.55f);
	if (slot >= 0 && slot < CLAN_HITS) {
		clan_hit[slot] = idx;
		UI_Region(HIT_CLAN0 + slot, r);
	}
	UI_GrowEnd();
}

#define CLANS_TOP (SUBNAV_BOTTOM + 22)   // where the directory starts, under the sub-bar (the modes)...
#define CLANS_SEARCH_W 340                // ...its search this wide, this tall (the ladder's), the grid this far under it
#define CLANS_SEARCH_H 40
#define CLANS_GRID_GAP 18

// The search's edit box, ready (it's TRANSIENT: zeroed by a live reload).
static CEditBox *Clans_Search(void)
{
	if (!clan_search.max) CEditBox_Init(&clan_search, 40, 32);
	return &clan_search;
}

// A clan the search lets through: its name or its tag (plain) holds what's
// typed, any case.
static qbool Clans_SearchShows(const qwl_clan_t *c)
{
	char q[MAX_EDITTEXT + 1], name[sizeof(c->name)], tag[sizeof(c->team)];
	if (!Clans_Search()->text[0]) return true;
	strlcpy(q, Clans_Search()->text, sizeof(q));
	strlcpy(name, c->name, sizeof(name));
	strlcpy(tag, QwPlain(c->team), sizeof(tag));   // (raw QW text: its colour chars plain)
	Q_strlwr(q);
	Q_strlwr(name);
	Q_strlwr(tag);
	return strstr(name, q) || strstr(tag, q);
}

// The directory: no page title (the top bar says CLANS, the sub-bar the
// mode); a search, then the grid of clans it lets through, as many a row as
// fit (yours edged in the accent).
static void Draw_ClanDirectory(float dt)
{
	float w = PageContentW(CL_CONTENT_W), x0 = (CW - w) / 2, top = CLANS_TOP, e, old;
	const qwl_me_t *me = Me_Now();
	qwl_clans_t *L = &clan_list_cache;
	int i, mine = -1, slot = 0;
	float lt = ViewClock(clan_list_t0);

	QWL_API_Clans(ClanModeId(), L);
	for (i = 0; i < L->count; i++) if (mine < 0 && ClanHasMe(&L->clans[i], me->username)) mine = i;

	// the search
	e = HeaderIn(0, 0, 0.6f); old = PushAlpha(e);
	UI_TextField(HIT_CSEARCH, Rect(x0, top, CLANS_SEARCH_W, CLANS_SEARCH_H), Clans_Search(), "SEARCH A CLAN", clan_search_on, FIELD_PLAIN);
	PopAlpha(old);

	// the grid (scrolls under the tabs)
	{
		float gx = x0, gw = w, gy0 = top + CLANS_SEARCH_H + CLANS_GRID_GAP, cw, ch, gap = 18, h;
		int cols = max(3, (int)((gw + gap) / (CC_W + gap))), n = 0;
		cw = (gw - gap * (cols - 1)) / cols;
		ch = cw * CC_TALL;   // (tall: the art, then the words)
		UI_ScrollStep(&clan_scroll, dt);
		UI_ClipBegin(Rect(gx - 12, gy0 - 8, gw + 24, PAGE_BOTTOM - (gy0 - 8)));
		if (L->state == QWL_LADDER_FAILED && !L->count) Draw_Fetch(Rect(gx, gy0, gw, FETCH_PANEL_H), L->state, "CLANS", L->error);
		else if (L->state != QWL_LADDER_READY) {
			for (i = 0; i < 6; i++) {
				qwl_rect_t r = Rect(gx + (i % cols) * (cw + gap), gy0 + (i / cols) * (ch + gap), cw, ch);
				UI_NineSlice(r, 12, "rr-surface-grad", 0.5f * (1 - i / 8.0f));
			}
		}
		for (i = 0; i < L->count; i++) {
			const qwl_clan_t *c = &L->clans[i];
			qwl_rect_t r;
			float ce, o2;
			if (!Clans_SearchShows(c)) continue;
			r = Rect(gx + (n % cols) * (cw + gap), gy0 - clan_scroll.pos + (n / cols) * (ch + gap), cw, ch);
			n++;
			if (r.y + r.h < gy0 - 8 || r.y > PAGE_BOTTOM) continue;
			if (slot >= CLAN_HITS) QWL_TableFull("clan cards (CLAN_HITS)", CLAN_HITS);   // (shown, not pressable)
			ce = Cl_In(lt, 0.05f + 0.04f * min(n, 12), 0.55f);
			o2 = PushAlpha(ce);
			Draw_ClanCard(ROffset(r, 0, 26 * (1 - ce)), i, c, i == mine, slot < CLAN_HITS ? slot++ : -1, dt);
			PopAlpha(o2);
		}
		UI_ClipEnd();
		h = ((n + cols - 1) / cols) * (ch + gap);
		clan_scroll.max = max(0.0f, h - (PAGE_BOTTOM - gy0) + 20);
		Draw_ScrollShade(&clan_scroll, gx - 12, gw + 24);
		if (L->state == QWL_LADDER_READY && !n && Clans_Search()->text[0])
			Draw_EmptyPanel(Rect(gx, gy0, gw, EMPTY_NOTE_H), "NO CLAN BY THAT NAME",
			                va("No %s clan's name or tag holds \"%s\".", ClanModeId(), Clans_Search()->text), 0, NULL);
		else if (L->state == QWL_LADDER_READY && !n)
			Draw_EmptyPanel(Rect(gx, gy0, gw, EMPTY_NOTE_H), "NO CLANS HERE YET", va("No %s clan has been made yet.", ClanModeId()), 0, NULL);
	}
}

static void Draw_Clans(float dt)
{
	if (Clan_Shown()) Clan_Draw(dt);
	else Draw_ClanDirectory(dt);
}

// ---------------------------------------------------------------------------
// the page

static void Clans_Enter(void)
{
	Clan_Close();
	UI_ScrollReset(&clan_scroll);
	clan_search_on = false;
	CEditBox_Init(&clan_search, 40, 32);   // a fresh search: what was typed last time doesn't filter this visit
}

// CLANS in the nav while on a clan: back to the directory.
static qbool Clans_Nav(void)
{
	if (tab != TAB_CLANS || !Clan_Shown()) return false;
	Clans_Back();
	return true;
}

static qbool Clans_Click(int id)
{
	if (Clan_Shown()) return Clan_Click(id);
	clan_search_on = id == HIT_CSEARCH;   // the search takes the keys; any other click gives them back
	if (id == HIT_CSEARCH) return true;
	if (id < HIT_CLAN0 || id > HIT_CLAN_LAST) return false;
	Clans_Open(clan_hit[id - HIT_CLAN0]);
	return true;
}

static qbool Clans_Key(int key, wchar unichar)
{
	if (key == K_MWHEELUP || key == K_MWHEELDOWN || key == K_UPARROW || key == K_DOWNARROW || key == K_PGUP || key == K_PGDN) {
		return Clan_Shown() && Clan_Key(key, unichar);   // the grid scrolls, whatever has the keys (but a clan's dialog)
	}
	if (Clan_Shown()) return Clan_Key(key, unichar);
	if (key == K_BACKSPACE && !clan_search_on && Clans_Search()->text[0]) clan_search_on = true;   // (fixing it: not BACK)
	if (clan_search_on) {   // the search has the keys: ESC / ENTER give them back
		char before[sizeof(clan_search.text)];
		if (key == K_ESCAPE || key == K_ENTER || key == KP_ENTER) {
			clan_search_on = false;
			return true;
		}
		strlcpy(before, Clans_Search()->text, sizeof(before));
		CEditBox_Key(Clans_Search(), key, unichar);
		if (strcmp(before, Clans_Search()->text)) UI_ScrollReset(&clan_scroll);   // another filter: from the top
		return true;
	}
	if (key == K_LEFTARROW || key == K_RIGHTARROW) { Clans_Mode(key == K_RIGHTARROW ? 1 : 0); return true; }
	return false;
}

static void Clans_Hover(int id)
{
	if (Clan_Shown()) Clan_Hover(id);
}

static void Clans_Prefetch(void)
{
	QWL_API_Clans(ClanModeId(), &clan_list_cache);
}

// qwl_clan <n>: the directory's n-th clan
static qbool Clans_Command(const char *name)
{
	if (strcmp(name, "qwl_clan")) return false;
	if (tab != TAB_CLANS) Page_Go(TAB_CLANS);
	if (Cmd_Argc() > 1 && clan_list_cache.count) Clans_Open(atoi(Cmd_Argv(1)));
	return true;
}

static void Clans_Persist(qwl_persist_t *p)
{
	PERSIST(p, clan_mode);
	PERSIST(p, clan_scroll);
	Clan_Persist(p);
}

// Its modes, on the sub-bar. On a clan, its own mode is the one lit, and
// picking one goes back to that mode's directory.
static const char *const clan_mode_labels[2] = { "4ON4", "2ON2" };

static const char *Clans_ModeLabel(int i)
{
	return Clan_Shown() ? NULL : clan_mode_labels[i];   // (on a clan: its own tabs in the top bar, no sub-bar)
}

static int Clans_ModeNow(void)
{
	return Clan_Shown() ? !strcasecmp(Clan_Mode(), "2on2") : clan_mode;
}

static void Clans_Pick(int i)
{
	if (Clan_Shown()) {
		Clans_ToDirectory();
		if (i == clan_mode) Sound_Play(QWL_SND_TICK);   // (another mode: Clans_Mode sounds it)
	}
	Clans_Mode(i);
}

static const qwl_navtabs_t clans_subnav = { .label = Clans_ModeLabel, .count = 2, .selected = Clans_ModeNow, .pick = Clans_Pick };

// The ground's colour: a clan open, its own (its kit's shirt); the directory, greys.
static color_t Clans_Ground(void)
{
	return Clan_Shown() ? Clan_Ground() : 0;
}

// On a clan: its tabs, in the top bar (none on the directory: the nav).
static const char *Clans_TabLabel(int i)
{
	return Clan_Shown() ? Clan_TabLabel(i) : NULL;
}

// Its way back (BACK in the top bar, ESC): a clan to the directory; the
// directory, home.
static void Clans_BackOut(void)
{
	if (Clan_Shown()) Clans_Back();
	else Page_Go(TAB_HOME);
}

static const qwl_navtabs_t clans_topnav = { .label = Clans_TabLabel, .count = CLAN_TABS, .selected = Clan_TabNow, .pick = Clan_TabPick };

// Its keys along the footer: a clan's, or the directory's.
static const char *Clans_Hint(void)
{
	return Clan_Shown() ? "ESC  all clans      WHEEL  scroll" : "LEFT / RIGHT  4on4 / 2on2      WHEEL  scroll      ESC  back";
}

const qwl_page_t page_clans = { .draw = Draw_Clans, .enter = Clans_Enter, .nav = Clans_Nav, .click = Clans_Click, .key = Clans_Key,
                                .scroll = &clan_scroll, .hover = Clans_Hover, .prefetch = Clans_Prefetch, .command = Clans_Command,
                                .persist = Clans_Persist, .subnav = &clans_subnav, .topnav = &clans_topnav, .back = Clans_BackOut,
                                .ground = Clans_Ground, .hint = Clans_Hint };

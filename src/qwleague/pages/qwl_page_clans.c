/*
QWLeague screen — CLANS: the directory (its modes on the sub-bar), and a
clan: a place stepped into, its tabs holding the top bar with a way back
(ROSTER, SKINS, SCHEDULED GAMES, PAST GAMES, ACHIEVEMENTS; the client is sent
the roster only for now — the rest are on the website, a tab saying so).
*/

#include "qwl_menu.h"

enum {
	HIT_CLAN0 = QWL_HITS_CLANS, HIT_CLAN_LAST = HIT_CLAN0 + CLAN_HITS - 1,   // clan cards on screen
	HIT_CWEB,
	HIT_CMEMBER0, HIT_CMEMBER_LAST = HIT_CMEMBER0 + QWL_CLAN_MEMBERS - 1
};

typedef enum { CLAN_ROSTER, CLAN_SKINS, CLAN_SCHEDULED, CLAN_PAST, CLAN_ACHIEVEMENTS, CLAN_TABS } qwl_clan_tab_t;
static const char *const clan_tab_names[CLAN_TABS] = { "ROSTER", "SKINS", "SCHEDULED GAMES", "PAST GAMES", "ACHIEVEMENTS" };

static int    clan_mode = 0;             // 0 4on4, 1 2on2
int    clan_view = 0;             // 0 directory, 1 a clan...
static int    clan_tab = 0;              // ...its tab (clan_tab_names)
static qwl_clan_t clan_open;             // the clan shown (from the directory, until its detail lands)
TRANSIENT double clan_open_t0 = -10, clan_list_t0 = -10;
static qwl_scroll_t clan_scroll;
TRANSIENT static int    clan_hit[CLAN_HITS];       // region slot -> index into the directory
TRANSIENT static char   clan_member_hit[QWL_CLAN_MEMBERS][40];
TRANSIENT static float  clan_hover_k[QWL_CLANS_MAX];   // each clan's hover, eased (by the clan, not its card's region: those move as it scrolls)
TRANSIENT static qwl_clans_t clan_list_cache;      // last directory snapshot (for clicks)

static const char *ClanModeId(void) { return clan_mode ? "2on2" : "4on4"; }

// An element's entrance, `at` seconds into the view's clock `t` (ViewClock),
// over `dur`: quint out.
static float Cl_In(float t, float at, float dur)
{
	return EaseOutQuint(Clamp01((t - at) / dur));
}

// A clan's lineup: four a side in 4on4, two in 2on2.
static int ClanLineup(const qwl_clan_t *c)
{
	return strcmp(c->mode, "2on2") ? 4 : 2;
}

static void Clans_Mode(int m)
{
	m = m ? 1 : 0;
	if (m == clan_mode) return;
	clan_mode = m;
	UI_ScrollReset(&clan_scroll);
	clan_list_t0 = UI_Now();
	UI_Sound(QWL_SND_TICK);
}

static void Clans_Open(int idx)
{
	if (idx < 0 || idx >= clan_list_cache.count) return;
	clan_open = clan_list_cache.clans[idx];
	clan_view = 1;
	clan_tab = CLAN_ROSTER;
	clan_open_t0 = UI_Now();
	UI_ScrollReset(&clan_scroll);
	UI_Sound(QWL_SND_CONFIRM);
}

// Out of a clan, to the directory (arriving again, from its top).
static void Clans_ToDirectory(void)
{
	clan_view = 0;
	clan_list_t0 = UI_Now();
	UI_ScrollReset(&clan_scroll);
}

static void Clans_Back(void)
{
	Clans_ToDirectory();
	UI_Sound(QWL_SND_BACK);
}

static qbool ClanHasMe(const qwl_clan_t *c, const char *me)
{
	int i;
	for (i = 0; i < c->brief_count; i++) if (!strcasecmp(c->brief[i].username, me)) return true;
	return false;
}

// The clan's mark: its banner in its colours, a glow behind when lit.
static void Draw_ClanBanner(qwl_rect_t r, const qwl_clan_t *c, float glow)
{
	Draw_Banner(r, c->name, c->team, c->topcolor, c->bottomcolor, 0.3f * glow);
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
#define CC_W         220

// A clan in the directory (after Overwatch's clan cards): its top half the
// clan's kit — the shirt, cut on a slant into the pants — its tag across it;
// a ribbon at its corner (YOUR CLAN; else RECRUITING, its lineup short); under
// it its kit as a pill, its name large and centred, its tagline in small
// capitals (as many lines as there's room for), and along its foot how many
// and how many online. Under the pointer it grows, its kit lit, its edge in
// its colour.
static void Draw_ClanCard(qwl_rect_t r, int idx, const qwl_clan_t *c, qbool mine, int slot, float dt)
{
	qbool hot = slot >= 0 && UI_Hover() == HIT_CLAN0 + slot;
	float k, y;
	qwl_rect_t head = Rect(r.x, r.y, r.w, (float)(int)(r.h * CC_HEAD));
	int need = ClanLineup(c);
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
		tw = UI_TextWidth(tg, c->team);
		tw = min(tw, head.w * CC_TAG_W);
		Draw_ShadowText(head.x + (head.w - tw) / 2, head.y + (head.h - UI_CapHeight(tg)) / 2, tg, head.w * CC_TAG_W, c->team);
	}
	{   // the ribbon at its corner
		const char *rib = mine ? "YOUR CLAN" : c->member_count < need ? "RECRUITING" : NULL;
		if (rib) {
			qwl_text_t rt = TLabel(9, COL_WHITE);
			float rw;
			rt.track = 0.2f;
			rw = UI_TextWidth(rt, rib) + 22;
			UI_NineSliceTint(Rect(r.x - 6, r.y + 18, rw, 24), 4, "rr-white", mine ? COL_ACCENT : COL_GOLD, 1.0f);
			UI_TextBox(Rect(r.x - 6, r.y + 18, rw, 24), rt, HA_CENTER, VA_MIDDLE, rib);
		}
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
	if (slot >= 0) {
		clan_hit[slot] = idx;
		UI_Region(HIT_CLAN0 + slot, r);
	}
	UI_GrowEnd();
}

#define CLANS_TOP (SUBNAV_BOTTOM + 22)   // where the directory starts, under the sub-bar (the modes)...
#define CLAN_TOP  (BAR_H + 28)           // ...a clan, under the bar (its tabs in it, no sub-bar)
#define CL_HERO_AT   0.0f    // a clan opening: its band coming in from here, over...
#define CL_HERO_T    0.5f
#define CL_EMBLEM_AT 0.18f   // the emblem landing from here, over...
#define CL_EMBLEM_T  0.5f
#define CL_EMBLEM_GROW 0.12f // ...from this much larger...
#define CL_EMBLEM_DROP 16    // ...and this far higher
#define CL_BAND_H    210     // the band: this tall...
#define CL_HEX_BAND  0x14151c
#define CL_WASH_W    0.6f    // ...the clan's colour washed in from its left over this much of it, this strong...
#define CL_WASH_A    0.32f
#define CL_EMBLEM_W  118     // ...the emblem this wide, this far down it (inside it)...
#define CL_EMBLEM_Y  14
#define CL_NAME_Y    112     // ...the name's foot this far down, this big...
#define CL_NAME_PX   54
#define CL_SEGS      24      // ...under it the online share in this many segments, each this wide
#define CL_SEG_W     11
#define CL_HEX_SEG   0x3a3d48
#define CL_STAT_W    150     // ...on the right a 2 x 2 of figures, a cell this wide, this tall
#define CL_STAT_H    68
#define CL_BODY_GAP  20      // under the band, this far down: the members (this much of the width) and the clan in words beside them
#define CL_LEFT_SHARE 0.58f
#define CL_COL_GAP   28
#define CL_ROW_H     46      // a member's row: this tall, this far apart...
#define CL_ROW_GAP   5
#define CL_FAILED_H  WP(260)   // the members not in: why, in this much of the column
#define CL_BAR_W     5       // ...its status a bar this wide
#define CL_NOTE_BAR  40      // a card on the right: its title bar this tall, the next this far under it
#define CL_NOTE_GAP  14
#define CL_MEMBERS_AT 0.55f  // (the members coming in from here, the clan in words from here)
#define CL_ABOUT_AT  0.65f
#define CL_HEX_ROW   QWL_HEX_BOX
#define CL_HEX_ROW_OFF 0x101116
#define CL_HEX_ROW_HOT 0x262a34
#define CL_HEX_PLATE 0x1e2129
#define CL_HEX_PLATE_OFF 0x16181e
#define CL_HEX_BAR_OFF 0x2a2d36
#define CL_CONTENT_W 1500    // the page's content this wide at most

// The directory: no page title (the top bar says CLANS, the sub-bar the
// mode); a line with the totals, then the grid of clans, as many a row as
// fit (yours with its ribbon).
static void Draw_ClanDirectory(float dt)
{
	float w = PageContentW(CL_CONTENT_W), x0 = (CW - w) / 2, top = CLANS_TOP, e, old;
	qwl_me_t me = QWL_API_Me();
	qwl_clans_t *L = &clan_list_cache;
	int i, mine = -1, slot = 0;
	float lt = ViewClock(clan_list_t0);

	QWL_API_Clans(ClanModeId(), L);
	for (i = 0; i < L->count; i++) if (mine < 0 && ClanHasMe(&L->clans[i], me.username)) mine = i;

	// the totals
	e = HeaderIn(0, 0, 0.6f); old = PushAlpha(e);
	{
		qwl_text_t k = TLabel(9, COL_FG_DIM);
		k.track = 0.3f;
		UI_TextBox(Rect(x0, top, w, 28), k, HA_LEFT, VA_MIDDLE, L->state != QWL_LADDER_READY ? UI_Upper(ClanModeId())
		           : va("%s  -  %d CLANS  -  %d PLAYERS  -  %d ONLINE", UI_Upper(ClanModeId()), L->total_clans, L->total_members, L->total_online));
	}
	PopAlpha(old);

	// the grid (scrolls under the tabs)
	{
		float gx = x0, gw = w, gy0 = top + 44, cw, ch, gap = 18, h;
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
			r = Rect(gx + (n % cols) * (cw + gap), gy0 - clan_scroll.pos + (n / cols) * (ch + gap), cw, ch);
			n++;
			if (r.y + r.h < gy0 - 8 || r.y > PAGE_BOTTOM) continue;
			ce = Cl_In(lt, 0.05f + 0.04f * min(n, 12), 0.55f);
			o2 = PushAlpha(ce);
			Draw_ClanCard(ROffset(r, 0, 26 * (1 - ce)), i, c, i == mine, slot < CLAN_HITS ? slot++ : -1, dt);
			PopAlpha(o2);
		}
		UI_ClipEnd();
		h = ((n + cols - 1) / cols) * (ch + gap);
		clan_scroll.max = max(0.0f, h - (PAGE_BOTTOM - gy0) + 20);
		Draw_ScrollShade(&clan_scroll, gx - 12, gw + 24);
		if (L->state == QWL_LADDER_READY && !n) {
			qwl_text_t t = TLabel(10, COL_FG_DIM);
			t.track = 0.3f;
			UI_TextBox(Rect(gx, gy0 + 60, gw, 0), t, HA_CENTER, VA_TOP, "NO CLANS HERE YET");
		}
	}
}

// A column's head under the band: its name, a line beside it, a rule under
// both; in from the left at `at`. Returns where what's under it starts.
static float Draw_ClanHead(qwl_rect_t r, const char *label, const char *aside, float t, float at)
{
	float e = Cl_In(t, at, 0.5f), o = PushAlpha(e);
	qwl_text_t h = THead(20, COL_WHITE), a = TLabel(10, COL_FG_2);
	h.track = 0.04f;
	a.track = 0.25f;
	UI_TextAt(r.x - 20 * (1 - e), r.y, h, label);
	UI_TextBox(Rect(r.x, r.y, r.w, UI_CapHeight(h)), a, HA_RIGHT, VA_MIDDLE, aside);
	UI_Fill(Rect(r.x, r.y + UI_CapHeight(h) + 10, r.w, 2), COL_RULE_STRONG);
	PopAlpha(o);
	return r.y + UI_CapHeight(h) + 22;
}

// A member's row (after Overwatch's guild page): their status as a bar along
// its left (online green, else dark), their portrait and their cover, their
// name on a plate, CAPTAIN / MEMBER and how long they've been in, their flag;
// offline, the whole row toned down. Under the pointer it lights; a click
// opens their profile.
static void Draw_ClanMember(qwl_rect_t r, const qwl_member_t *m, qbool cap, int i, float t, float at)
{
	float e = Cl_In(t, at, 0.45f), o, k = UI_HoverK(HIT_CMEMBER0 + i);
	qbool on = m->online;
	unsigned plate = on ? CL_HEX_ROW : CL_HEX_ROW_OFF;
	qwl_rect_t row = ROffset(r, -24 * (1 - e), 0), face, cov, name;
	qwl_text_t nt = THead(15, on ? COL_WHITE : COL_FG_DIM), st = TLabel(9, on ? COL_WIN : COL_FG_DIM), rt = TLabel(9, cap ? COL_GOLD : COL_FG_2);
	if (e <= 0.001f) return;
	o = PushAlpha(e);
	UI_GrowBegin(HIT_CMEMBER0 + i, row);
	UI_Region(HIT_CMEMBER0 + i, row);
	UI_Box(row, HexMix(plate, CL_HEX_ROW_HOT, k));
	UI_Fill(Rect(row.x, row.y, CL_BAR_W, row.h), on ? COL_WIN : QWL_RGB(CL_HEX_BAR_OFF, 255));
	face = Rect(row.x + CL_BAR_W + 6, row.y + 4, row.h - 8, row.h - 8);
	cov = Rect(face.x + face.w + 4, face.y, face.w * 1.6f, face.h);
	UI_AvatarSquare(face, m->avatar, on ? 1.0f : 0.45f);
	UI_PicRoundedTintAt(cov, Rect(cov.x, cov.y - cov.w * 0.3f, cov.w, cov.w * 4 / 3.0f), va("covers/%s", m->cover[0] ? m->cover : "cover-2"),
	                    on ? COL_WHITE : COL_SUBDUED, QWL_RADIUS_SOFT, 1.0f);
	name = Rect(cov.x + cov.w + 8, row.y + 4, row.w * 0.42f, row.h - 8);
	UI_Card(name, HexMix(on ? CL_HEX_PLATE : CL_HEX_PLATE_OFF, CL_HEX_ROW_HOT, k));
	nt.track = 0.02f;
	st.track = rt.track = 0.25f;
	UI_TextFit(name.x + 12, name.y + (name.h - UI_CapHeight(nt)) / 2, nt, name.w - 24, UI_Upper(m->username));
	{
		float sx = name.x + name.w + 16, sw = row.x + row.w - 44 - sx;
		UI_TextBox(Rect(sx, row.y + 4, sw, row.h / 2 - 2), rt, HA_CENTER, VA_MIDDLE, cap ? "CAPTAIN" : "MEMBER");
		UI_TextBox(Rect(sx, row.y + row.h / 2, sw, row.h / 2 - 4), st, HA_CENTER, VA_MIDDLE,
		           on ? "ONLINE" : m->joined_at ? va("JOINED %s", UI_Upper(FmtDate(m->joined_at, "%b %Y"))) : "OFFLINE");
	}
	Draw_Flag(row.x + row.w - 34, row.y + row.h / 2, m->country);
	strlcpy(clan_member_hit[i], m->username, sizeof(clan_member_hit[i]));
	Seed_Player(m->username, m->avatar, m->cover, m->frame);
	UI_GrowEnd();
	PopAlpha(o);
}

// A card in the right column (after the guild page's announcements): its
// title on a bar with a date at its end, its words under it. Returns where it ends.
static float Draw_ClanNote(qwl_rect_t r, const char *title, const char *date, const char *text, float t, float at)
{
	float e = Cl_In(t, at, 0.5f), o = PushAlpha(e), th, x = r.x + 20 * (1 - e);
	qwl_text_t ht = THead(15, COL_WHITE), dt = TLabel(9, COL_FG_DIM), bt = TBody(12, COL_FG_2);
	qwl_rect_t bar = Rect(x, r.y, r.w, CL_NOTE_BAR), body;
	ht.track = 0.03f;
	dt.track = 0.2f;
	th = UI_ParagraphHeight(bt, r.w - 40, 19, text);
	body = Rect(x, bar.y + bar.h + 4, r.w, th + 32);
	UI_Card(bar, QWL_RGB(CL_HEX_PLATE, 255));
	UI_Fill(Rect(bar.x, bar.y, CL_BAR_W, bar.h), COL_ACCENT);
	UI_TextBox(Rect(bar.x + 20, bar.y, bar.w - 40, bar.h), ht, HA_LEFT, VA_MIDDLE, title);
	UI_TextBox(Rect(bar.x + 20, bar.y, bar.w - 40, bar.h), dt, HA_RIGHT, VA_MIDDLE, UI_Upper(date));
	UI_Box(body, COL_ROW);
	UI_Paragraph(body.x + 20, body.y + 16, bt, r.w - 40, 19, text);
	PopAlpha(o);
	return body.y + body.h;
}

static void Draw_ClanPage(float dt)
{
	float w = PageContentW(CL_CONTENT_W), x0 = (CW - w) / 2, top = CLAN_TOP - clan_scroll.pos;
	float t = ViewClock(clan_open_t0), e, old;
	qwl_clan_detail_t D;
	const qwl_clan_t *c;
	qwl_rect_t hero = Rect(0, top - (CLAN_TOP - BAR_H), CW, CL_BAND_H);   // the band: the screen's width, from under the bar
	int i, n, roster, need;

	QWL_API_ClanDetail(clan_open.mode, clan_open.slug, &D);
	c = D.state == QWL_LADDER_READY ? &D.clan : &clan_open;
	n = D.state == QWL_LADDER_READY ? D.member_count : 0;   // the members to list (none till the detail's in)...
	roster = n ? n : c->member_count;                         // ...how many it has (the directory's count meanwhile)
	need = ClanLineup(c);

	UI_ScrollStep(&clan_scroll, dt);

	// the band (after Overwatch's guild page): the screen's width, still and
	// plain — dark, the clan's colour washed in from the left, a rule of it
	// along its foot — rising in as the clan opens
	{
		float he = Cl_In(t, CL_HERO_AT, CL_HERO_T);
		color_t cc = QwBright(c->topcolor, 255);
		old = PushAlpha(he);
		UI_Fill(hero, QWL_RGB(CL_HEX_BAND, 255));
		UI_PicTint(Rect(hero.x, hero.y, hero.w * CL_WASH_W, hero.h), "hwash", cc, CL_WASH_A);
		UI_PicTint(Rect(hero.x, hero.y + hero.h * 0.4f, hero.w, hero.h * 0.6f), "ramp", COL_BLACK, 0.35f);   // a touch darker toward its foot
		UI_Fill(Rect(hero.x, hero.y + hero.h - 3, hero.w, 3), cc);
		PopAlpha(old);
	}

	// the emblem: in the band's left, landing a touch larger and higher, settling
	{
		float ee = Clamp01((t - CL_EMBLEM_AT) / CL_EMBLEM_T), k = EaseOutBack(ee), sc = 1 + CL_EMBLEM_GROW * (1 - k);
		qwl_rect_t to = Rect(x0, hero.y + CL_EMBLEM_Y - CL_EMBLEM_DROP * (1 - k), CL_EMBLEM_W, CL_EMBLEM_W * 1.5f);
		Draw_ClanBanner(RCentered(to, to.w * sc, to.h * sc), c, EaseOutCubic(ee));
	}

	// beside it: the name, its tag after it, smaller and quieter; under them
	// how many of it are online, a bar of segments and the count
	e = Cl_In(t, 0.35f, 0.6f); old = PushAlpha(e);
	{
		float x = x0 + CL_EMBLEM_W + 28 + 30 * (1 - e), base = hero.y + CL_NAME_Y;
		qwl_text_t nm = THead(CL_NAME_PX, COL_WHITE), tg = THead(CL_NAME_PX * 0.55f, QwBright(c->topcolor, 255)), cnt = TLabel(10, COL_FG_2);
		const char *tag = QwPlain(c->team);
		int seg;
		float nw;
		nm.track = 0.0f;
		tg.track = 0.02f;
		cnt.track = 0.2f;
		nw = min(UI_TextWidth(nm, c->name), w * 0.45f);
		UI_TextFit(x, base - UI_CapHeight(nm), nm, w * 0.45f, c->name);
		if (tag[0]) {
			float o2 = PushAlpha(0.7f);
			UI_TextAt(x + nw + 14, base - UI_CapHeight(tg), tg, tag);
			PopAlpha(o2);
		}
		for (seg = 0; seg < CL_SEGS; seg++) {   // the online share, in segments
			qbool lit = roster > 0 && seg < (int)((float)c->online_count / roster * CL_SEGS + 0.5f);
			UI_Fill(Rect(x + seg * (CL_SEG_W + 3), base + 14, CL_SEG_W, 4), lit ? COL_GOLD : QWL_RGB(CL_HEX_SEG, 255));
		}
		UI_TextAt(x, base + 28, cnt, va("%d  /  %d  MEMBERS ONLINE", c->online_count, roster));
	}
	PopAlpha(old);

	// on the right, two by two: a figure over its name, thin rules between them
	{
		char v[4][24], l[4][24];   // own copies: va / FmtDate buffers rotate
		float cw = CL_STAT_W, chh = CL_STAT_H, sx = x0 + w - 2 * cw, sy = hero.y + (hero.h - 2 * chh) / 2;
		snprintf(v[0], sizeof(v[0]), "%d", roster);                 strlcpy(l[0], "MEMBERS", sizeof(l[0]));
		snprintf(v[1], sizeof(v[1]), "%d", c->online_count);        strlcpy(l[1], "ONLINE", sizeof(l[1]));
		strlcpy(v[2], c->created_at ? FmtDate(c->created_at, "%b %Y") : "-", sizeof(v[2]));   strlcpy(l[2], "FOUNDED", sizeof(l[2]));
		snprintf(v[3], sizeof(v[3]), roster >= need ? "READY" : "%d / %d", roster, need);
		snprintf(l[3], sizeof(l[3]), "%s LINEUP", UI_Upper(c->mode));
		for (i = 0; i < 4; i++) {
			float se = Cl_In(t, 0.5f + 0.07f * i, 0.55f), o2 = PushAlpha(se);
			qwl_rect_t cell = Rect(sx + (i % 2) * cw, sy + (i / 2) * chh + 10 * (1 - se), cw, chh);
			qwl_text_t vt = THead(26, i == 1 && c->online_count ? COL_WIN : i == 3 && roster >= need ? COL_ACCENT_HOT : COL_WHITE), lt = TLabel(9, COL_FG);
			lt.track = 0.3f;
			UI_TextBox(Rect(cell.x, cell.y + 8, cell.w, chh * 0.55f), vt, HA_CENTER, VA_MIDDLE, UI_Upper(v[i]));
			UI_TextBox(Rect(cell.x, cell.y + chh * 0.55f + 4, cell.w, chh * 0.3f), lt, HA_CENTER, VA_MIDDLE, l[i]);
			if (i < 2) UI_Fill(Rect(cell.x + 12, cell.y + chh - 1, cell.w - 24, 1), COL_RULE_STRONG);   // under the top row
			if (i % 2 == 0) UI_Fill(Rect(cell.x + cell.w, cell.y + 12, 1, chh - 24), COL_RULE_STRONG);   // between the columns
			PopAlpha(o2);
		}
	}

	if (clan_tab != CLAN_ROSTER) {   // a tab the client isn't sent yet: where it is
		float te = Cl_In(t, 0.6f, 0.5f), to = PushAlpha(te);
		qwl_rect_t box = Rect(x0, hero.y + hero.h + 30 + 14 * (1 - te), w, 150);
		qwl_text_t h = THead(22, COL_WHITE), b = TBody(13, COL_FG_2);
		h.track = 0.04f;
		UI_Panel(box, PANEL_RAISED);
		UI_TextAt(box.x + 28, box.y + 30, h, clan_tab_names[clan_tab]);
		UI_TextAt(box.x + 28, box.y + 30 + UI_CapHeight(h) + 14, b, "On qwleague.com for now: the client isn't sent these yet.");
		UI_Button(HIT_CWEB, Rect(box.x + 28, box.y + box.h - 28 - 40, 230, 40), BTN_PRIMARY, "OPEN ON QWLEAGUE.COM", 0.1f);
		clan_scroll.max = 0;
		PopAlpha(to);
		return;
	}

	// under the band (after Overwatch's guild page): the members down the
	// left, a row each; the clan in words down the right
	{
		float gy = hero.y + hero.h + CL_BODY_GAP, lw = w * CL_LEFT_SHARE, rx = x0 + lw + CL_COL_GAP, rw = w - lw - CL_COL_GAP;
		float y = Draw_ClanHead(Rect(x0, gy, lw, 0), "MEMBERS", va("%d  -  %d ONLINE", roster, c->online_count), t, CL_MEMBERS_AT);
		float bottom;
		int online = 0;
		if (D.state == QWL_LADDER_FAILED) Draw_Fetch(Rect(x0, y, lw, CL_FAILED_H), D.state, "THE MEMBERS", D.error);
		else if (D.state != QWL_LADDER_READY) {   // on its way: the rows' places
			for (i = 0; i < min(6, c->member_count ? c->member_count : 4); i++) UI_Box(Rect(x0, y + i * (CL_ROW_H + CL_ROW_GAP), lw, CL_ROW_H), COL_ROW);
		}
		for (i = 0; i < n; i++) online += D.members[i].online;
		for (i = 0; i < n; i++) {   // online first, then the rest, each in after the last
			const qwl_member_t *m = &D.members[i];
			int place = m->online ? 0 : online;
			int k;
			for (k = 0; k < i; k++) place += D.members[k].online == m->online;
			Draw_ClanMember(Rect(x0, y + place * (CL_ROW_H + CL_ROW_GAP), lw, CL_ROW_H), m, m->user_id == D.captain_id, i, t, CL_MEMBERS_AT + 0.1f + 0.05f * place);
		}
		bottom = D.state == QWL_LADDER_FAILED ? y + CL_FAILED_H : y + max(n, 1) * (CL_ROW_H + CL_ROW_GAP);

		y = Draw_ClanHead(Rect(rx, gy, rw, 0), "ABOUT", "", t, CL_ABOUT_AT);
		y = Draw_ClanNote(Rect(rx, y, rw, 0), "THE CLAN", c->created_at ? FmtDate(c->created_at, "%b %d %Y") : "",
		                  D.state == QWL_LADDER_READY ? (D.info[0] ? D.info : "No description yet.") : c->tagline, t, CL_ABOUT_AT + 0.1f);
		{
			char facts[256];
			const char *cap = "";
			for (i = 0; i < n; i++) if (D.members[i].user_id == D.captain_id) cap = D.members[i].username;
			snprintf(facts, sizeof(facts), "%s clan from %s, captained by %s. %d members, %d online now; the %s lineup is %s.",
			         UI_Upper(c->mode), CountryName(c->country), cap[0] ? cap : "-", roster, c->online_count,
			         UI_Upper(c->mode), roster >= need ? "ready" : "not full yet");
			y = Draw_ClanNote(Rect(rx, y + CL_NOTE_GAP, rw, 0), "AT A GLANCE", "", facts, t, CL_ABOUT_AT + 0.2f);
		}
		clan_scroll.max = max(0.0f, max(bottom, y) + clan_scroll.pos + 20 - PAGE_BOTTOM);
		Draw_ScrollShade(&clan_scroll, 0, CW);
	}
}

static void Draw_Clans(float dt)
{
	if (clan_view) Draw_ClanPage(dt);
	else Draw_ClanDirectory(dt);
}

// ---------------------------------------------------------------------------
// the page

static void Clans_Enter(void)
{
	clan_view = 0;
	UI_ScrollReset(&clan_scroll);
}

// CLANS in the nav while on a clan: back to the directory.
static qbool Clans_Nav(void)
{
	if (tab != TAB_CLANS || !clan_view) return false;
	Clans_Back();
	return true;
}

static qbool Clans_Click(int id)
{
	if (id >= HIT_CLAN0 && id <= HIT_CLAN_LAST) Clans_Open(clan_hit[id - HIT_CLAN0]);
	else if (id == HIT_CWEB) { QWL_API_OpenSite(va("/clans/%s/%s", clan_open.mode, clan_open.slug)); UI_Sound(QWL_SND_CONFIRM); }
	else if (id >= HIT_CMEMBER0 && id <= HIT_CMEMBER_LAST) Profile_Open(clan_member_hit[id - HIT_CMEMBER0]);
	else return false;
	return true;
}

static qbool Clans_Key(int key, wchar unichar)
{
	if ((key == K_LEFTARROW || key == K_RIGHTARROW) && !clan_view) { Clans_Mode(key == K_RIGHTARROW ? 1 : 0); return true; }
	return false;
}

static void Clans_Hover(int id)
{
	if (id >= HIT_CMEMBER0 && id <= HIT_CMEMBER_LAST) Prefetch_Player(clan_member_hit[id - HIT_CMEMBER0]);
}

static void Clans_Prefetch(void)
{
	static qwl_clans_t c;
	QWL_API_Clans(ClanModeId(), &c);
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
	PERSIST(p, clan_view);
	PERSIST(p, clan_open);
	PERSIST(p, clan_tab);
	PERSIST(p, clan_scroll);
}

// Its modes, on the sub-bar. On a clan, its own mode is the one lit, and
// picking one goes back to that mode's directory.
static const char *const clan_mode_labels[2] = { "4ON4", "2ON2" };

static const char *Clans_ModeLabel(int i)
{
	return clan_view ? NULL : clan_mode_labels[i];   // (on a clan: its own tabs in the top bar, no sub-bar)
}

static int Clans_ModeNow(void)
{
	return clan_view ? !strcasecmp(clan_open.mode, "2on2") : clan_mode;
}

static void Clans_Pick(int i)
{
	if (clan_view) {
		Clans_ToDirectory();
		if (i == clan_mode) UI_Sound(QWL_SND_TICK);   // (another mode: Clans_Mode sounds it)
	}
	Clans_Mode(i);
}

static const qwl_navtabs_t clans_subnav = { Clans_ModeLabel, 2, Clans_ModeNow, Clans_Pick };

// The ground's colour: a clan open, its own (its kit's shirt); the directory, greys.
static color_t Clans_Ground(void)
{
	return clan_view ? QwBright(clan_open.topcolor, 255) : 0;
}

// On a clan: its tabs, in the top bar (none on the directory: the nav).
static const char *Clans_TabLabel(int i)
{
	return clan_view ? clan_tab_names[i] : NULL;
}

static int Clans_TabNow(void)
{
	return clan_tab;
}

static void Clans_Tab(int i)
{
	if (i == clan_tab) return;
	clan_tab = i;
	UI_ScrollReset(&clan_scroll);
	UI_Sound(QWL_SND_TICK);
}

// Its way back (BACK in the top bar, ESC): a clan to the directory; the
// directory, home.
static void Clans_BackOut(void)
{
	if (clan_view) Clans_Back();
	else Page_Go(TAB_HOME);
}

static const qwl_navtabs_t clans_topnav = { Clans_TabLabel, CLAN_TABS, Clans_TabNow, Clans_Tab };

const qwl_page_t page_clans = { .draw = Draw_Clans, .enter = Clans_Enter, .nav = Clans_Nav, .click = Clans_Click, .key = Clans_Key,
                                .scroll = &clan_scroll, .hover = Clans_Hover, .prefetch = Clans_Prefetch, .command = Clans_Command,
                                .persist = Clans_Persist, .subnav = &clans_subnav, .topnav = &clans_topnav, .back = Clans_BackOut,
                                .ground = Clans_Ground };

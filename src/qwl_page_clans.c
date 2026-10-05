/*
QWLeague screen — CLANS: directory and clan page.
*/

#include "qwl_menu.h"

enum {
	HIT_CLAN0 = QWL_HITS_CLANS, HIT_CLAN_LAST = HIT_CLAN0 + 39,   // clan cards on screen
	HIT_CMODE0, HIT_CMODE1, HIT_CMINE, HIT_CBACK,
	HIT_CREGION0, HIT_CREGION_LAST = HIT_CREGION0 + 16,
	HIT_CTAB0, HIT_CTAB4 = HIT_CTAB0 + 4,
	HIT_CMEMBER0, HIT_CMEMBER_LAST = HIT_CMEMBER0 + 11
};

static int    clan_mode = 0;             // 0 4on4, 1 2on2
static char   clan_region[4] = "";       // country filter, "" = all
int    clan_view = 0;             // 0 directory, 1 a clan
static qwl_clan_t clan_open;             // the clan shown (from the directory, until its detail lands)
double clan_open_t0 = -10, clan_list_t0 = -10;
static qwl_rect_t clan_from;             // the opened card's tag tile, for the flight
static float  clan_scroll = 0, clan_scroll_to = 0, clan_scroll_max = 0;
static float  ctab_x = -1, ctab_w = 0;
static int    clan_hit[CLAN_HITS];       // region slot -> index into the directory
static char   clan_member_hit[QWL_CLAN_MEMBERS][40];
static float  clan_hover_k[QWL_CLANS_MAX];
static qwl_rect_t clan_hit_tag[CLAN_HITS]; // where each card's tag tile was drawn (the flight starts there)
static qwl_rect_t clan_mine_tag;
static qwl_clans_t clan_list_cache;      // last directory snapshot (for clicks)

static const char *ClanModeId(void) { return clan_mode ? "2on2" : "4on4"; }

static float ClanClock(double t0)
{
	if (qwl_page_time.value >= 0) return qwl_page_time.value;   // dev: freeze a reveal for a screenshot
	return qwl_autoshot.integer ? 10.0f : (float)(curtime - t0);
}

static void Clans_Mode(int m)
{
	m = m ? 1 : 0;
	if (m == clan_mode) return;
	clan_mode = m;
	clan_region[0] = '\0';
	clan_scroll = clan_scroll_to = 0;
	clan_list_t0 = curtime;
	S_LocalSound("misc/menu1.wav");
}

static void Clans_Open(int idx, qwl_rect_t from)
{
	if (idx < 0 || idx >= clan_list_cache.count) return;
	clan_open = clan_list_cache.clans[idx];
	clan_from = from;
	clan_view = 1;
	clan_open_t0 = curtime;
	clan_scroll = clan_scroll_to = 0;
	S_LocalSound("misc/menu2.wav");
}

static void Clans_Back(void)
{
	clan_view = 0;
	clan_list_t0 = curtime;
	clan_scroll = clan_scroll_to = 0;
	S_LocalSound("misc/menu3.wav");
}

static qbool ClanHasMe(const qwl_clan_t *c, const char *me)
{
	int i;
	for (i = 0; i < c->brief_count; i++) if (!strcasecmp(c->brief[i].username, me)) return true;
	return false;
}

// The clan's mark: its tag on a tile in its colours, a glow behind when lit.
static void Draw_ClanTag(qwl_rect_t r, const qwl_clan_t *c, float glow)
{
	const char *tag = QwPlain(c->team[0] ? c->team : c->name);
	qwl_text_t t = THead(r.h * 0.38f, QwBright(c->topcolor, 255));
	float rad = r.w * 0.18f;
	t.track = 0.01f;
	if (glow > 0) UI_PicTint(RCentered(r, r.w * 2.6f, r.h * 2.6f), "bloom-white", QwBright(c->topcolor, 255), 0.35f * glow);
	UI_NineSlice(r, rad, "rr-ink", 1.0f);
	UI_NineSliceTint(r, rad, "rr-white", QwSwatch(c->topcolor, 255), 0.22f);
	UI_PicTint(r, "tile-wash", QwSwatch(c->bottomcolor, 255), 0.55f);     // rounded like the tile
	UI_NineSliceTint(r, rad, "rim-white", QwBright(c->topcolor, 255), 0.45f);
	if (UI_TextWidth(t, tag) > r.w * 0.82f) t.px *= r.w * 0.82f / UI_TextWidth(t, tag);
	UI_TextBox(r, t, HA_CENTER, VA_MIDDLE, tag);
}

// Kit: shirt over pants, as a small two-tone pill.
static void Draw_Kit(float x, float cy, const qwl_clan_t *c)
{
	UI_NineSliceTint(Rect(x, cy - 5, 22, 10), 5, "rr-white", QwSwatch(c->topcolor, 255), 1.0f);
	UI_NineSliceTint(Rect(x + 11, cy - 5, 11, 10), 5, "rr-white", QwSwatch(c->bottomcolor, 255), 1.0f);
	UI_Fill(Rect(x + 11, cy - 5, 5, 10), QwSwatch(c->bottomcolor, 255));
}

static void Draw_ClanCard(qwl_rect_t r, int idx, const qwl_clan_t *c, qbool mine, int slot, float dt)
{
	qbool hot = slot >= 0 && UI_Hover() == HIT_CLAN0 + slot;
	float k, x;
	qwl_rect_t tagr;
	int i;
	clan_hover_k[idx] = UI_Ease(clan_hover_k[idx], hot ? 1.0f : 0.0f, dt, 14.0f);
	k = clan_hover_k[idx];
	r.y -= 4 * k;

	UI_NineSlice(r, 12, "rr-surface-grad", 1.0f);
	UI_PicTint(r, "card-wash", QwSwatch(c->topcolor, 255), 0.18f + 0.22f * k);   // card-shaped: no corners poke out
	if (mine) UI_NineSlice(r, 12, "rim-accent", 0.55f);
	if (k > 0.01f) UI_NineSliceTint(r, 12, "rim-white", QwBright(c->topcolor, 255), 0.7f * k);

	tagr = Rect(r.x + 18, r.y + 18, 54, 54);
	Draw_ClanTag(tagr, c, 0.4f + 0.6f * k);
	x = tagr.x + tagr.w + 14;
	{
		qwl_text_t nm = TS(F_DISPLAY, 21, 0.01f, COL_WHITE);
		float w = UI_TextWidth(nm, c->name);
		UI_TextFit(x, r.y + 26, nm, r.x + r.w - 18 - x - 60, c->name);
		w = min(w, r.x + r.w - 18 - x - 60) + 8;
		w += Draw_Flag(x + w, r.y + 26 + UI_CapHeight(nm) / 2, c->country) + 6;
		if (mine) {
			qwl_text_t y = TLabel(7, COL_WHITE);
			float yw = UI_TextWidth(y, "YOURS") + 10;
			UI_NineSlice(Rect(x + w, r.y + 26 + UI_CapHeight(nm) / 2 - 7, yw, 14), 3, "rr-accent", 1.0f);
			UI_TextBox(Rect(x + w, r.y + 26 + UI_CapHeight(nm) / 2 - 7, yw, 14), y, HA_CENTER, VA_MIDDLE, "YOURS");
		}
		Draw_Kit(x, r.y + 56, c);
		UI_TextAt(x + 30, r.y + 52, TS(F_BODY, 11, 0.04f, COL_FG_DIM), QwPlain(c->team));
	}
	UI_Paragraph(r.x + 18, r.y + 92, TBody(11.5f, COL_FG_2), r.w - 36, 17, c->tagline[0] ? c->tagline : "No description yet.");
	// roster faces, captain first
	for (i = 0; i < min(4, c->brief_count); i++) {
		float cx = r.x + 18 + (i % 2) * (r.w - 36) / 2, cy = r.y + 150 + (i / 2) * 36;
		qwl_text_t n = TS(F_DISPLAY, 13.5f, 0.01f, COL_FG);
		UI_Avatar(Rect(cx, cy, 28, 28), c->brief[i].avatar, 1.0f);
		if (c->brief[i].online) UI_Circle(cx + 24, cy + 24, 4, COL_WIN);
		UI_TextFit(cx + 36, i == 0 ? cy + 4 : cy + 10, n, (r.w - 36) / 2 - 44, c->brief[i].username);
		if (i == 0) {
			qwl_text_t cp = TLabel(7, COL_ACCENT);
			cp.track = 0.25f;
			UI_TextAt(cx + 36, cy + 19, cp, "CAPTAIN");
		}
	}
	UI_Fill(Rect(r.x + 12, r.y + r.h - 34, r.w - 24, 1), QWL_RGB(0xffffff, 14));
	{
		qwl_text_t f = TS(F_BODY, 11, 0.02f, COL_FG_DIM), o = TS(F_BODY, 11, 0.02f, COL_WIN);
		UI_TextBox(Rect(r.x + 18, r.y + r.h - 34, 0, 34), f, HA_LEFT, VA_MIDDLE, va("%d players", c->member_count));
		if (c->online_count) {
			const char *ot = va("%d online", c->online_count);
			UI_TextBox(Rect(r.x, r.y + r.h - 34, r.w - 18, 34), o, HA_RIGHT, VA_MIDDLE, ot);
			UI_Circle(r.x + r.w - 18 - UI_TextWidth(o, ot) - 8, r.y + r.h - 17, 3, COL_WIN);
		}
	}
	if (slot >= 0) {
		clan_hit[slot] = idx;
		clan_hit_tag[slot] = ROffset(tagr, qwl_ui.ox, qwl_ui.oy);
		UI_Region(HIT_CLAN0 + slot, r);
	}
}

static void Draw_ClanDirectory(float dt)
{
	float w = min(CW - 2 * max(48.0f, CW * 0.05f), 1500.0f), x0 = (CW - w) / 2, top = BAR_H + 30, e, old;
	qwl_me_t me = QWL_API_Me();
	qwl_clans_t *L = &clan_list_cache;
	int i, mine = -1, slot = 0;
	float lt = ClanClock(clan_list_t0);

	QWL_API_Clans(ClanModeId(), L);
	for (i = 0; i < L->count; i++) if (mine < 0 && ClanHasMe(&L->clans[i], me.username)) mine = i;

	// header
	e = HeaderIn(0, 0, 0.6f); old = PushAlpha(e);
	{
		qwl_text_t k = TLabel(9, COL_ACCENT), t = THead(42, COL_WHITE), b = TBody(13, COL_FG_2);
		k.track = 0.45f; t.track = 0.01f;
		UI_TextAt(x0 + 30 * (1 - e), top, k, "COMMUNITY");
		UI_TextAt(x0 + 30 * (1 - e), top + 20, t, "CLANS");
		UI_TextAt(x0 + 30 * (1 - e), top + 20 + UI_CapHeight(t) + 16, b, "Assemble a roster, claim a team tag, and sign up for tournaments as a clan.");
	}
	{
		static const char *labels[3] = { "CLANS", "PLAYERS", "ONLINE" };
		int vals[3];
		float sx = x0 + w;
		vals[0] = L->total_clans; vals[1] = L->total_members; vals[2] = L->total_online;
		for (i = 2; i >= 0; i--) {
			qwl_text_t v = THead(30, i == 2 && vals[2] ? COL_WIN : COL_WHITE), l = TLabel(8, COL_FG_DIM);
			const char *vs = va("%d", (int)(vals[i] * e));
			float cw = max(UI_TextWidth(v, va("%d", vals[i])), UI_TextWidth(l, labels[i])) + 36;
			l.track = 0.3f;
			sx -= cw;
			UI_TextBox(Rect(sx, top + 10, cw, 0), v, HA_CENTER, VA_TOP, vs);
			UI_TextBox(Rect(sx, top + 10 + UI_CapHeight(v) + 10, cw, 0), l, HA_CENTER, VA_TOP, labels[i]);
			if (i) UI_Fill(Rect(sx, top + 6, 1, 52), QWL_RGB(0xffffff, 22));
		}
	}
	PopAlpha(old);

	// 4ON4 / 2ON2
	e = HeaderIn(1, 0.06f, 0.6f); old = PushAlpha(e);
	{
		static const char *modes[2] = { "4ON4", "2ON2" };
		qwl_rect_t bar = Rect(x0, top + 96, w, 34);
		qwl_text_t t = THead(15, COL_FG_DIM);
		float x = bar.x, tx = 0, tw = 0;
		t.track = 0.08f;
		for (i = 0; i < 2; i++) {
			float mw = UI_TextWidth(t, modes[i]);
			t.color = i == clan_mode ? COL_WHITE : UI_Hover() == HIT_CMODE0 + i ? COL_FG : COL_FG_DIM;
			UI_TextBox(Rect(x, bar.y, mw, bar.h - 4), t, HA_LEFT, VA_MIDDLE, modes[i]);
			UI_Region(HIT_CMODE0 + i, Rect(x - 12, bar.y, mw + 24, bar.h));
			if (i == clan_mode) { tx = x; tw = mw; }
			x += mw + 34;
		}
		if (ctab_x < 0) { ctab_x = tx; ctab_w = tw; }
		ctab_x = UI_Ease(ctab_x, tx, dt, 16.0f);
		ctab_w = UI_Ease(ctab_w, tw, dt, 16.0f);
		UI_Pic(Rect(bar.x, bar.y + bar.h - 1, bar.w, 1), "line-fade", 0.5f);
		UI_Pic(Rect(ctab_x + ctab_w / 2 - 50, bar.y + bar.h - 14, 100, 20), "glow-line", 0.9f);
		UI_Fill(Rect(ctab_x, bar.y + bar.h - 3, ctab_w, 3), COL_ACCENT);
	}
	PopAlpha(old);

	// sidebar: your clan, regions
	{
		qwl_rect_t side = Rect(x0, top + 154, 300, 0);
		float y = side.y;
		e = HeaderIn(2, 0.06f, 0.6f); old = PushAlpha(e);
		if (mine >= 0) {
			const qwl_clan_t *c = &L->clans[mine];
			qwl_rect_t box = Rect(side.x, y, side.w, 120 + 26 * min(4, c->brief_count) + 56);
			qwl_text_t k = TLabel(8, COL_FG_DIM), nm = TS(F_DISPLAY, 20, 0.01f, COL_WHITE);
			k.track = 0.3f;
			UI_NineSlice(box, 14, "rr-surface-grad", 1.0f);
			UI_TextAt(box.x + 18, box.y + 18, k, va("YOUR %s CLAN", UI_Upper(ClanModeId())));
			Draw_ClanTag(Rect(box.x + 18, box.y + 38, 48, 48), c, 0.6f);
			clan_mine_tag = Rect(box.x + 18 + qwl_ui.ox, box.y + 38 + qwl_ui.oy, 48, 48);
			UI_TextFit(box.x + 78, box.y + 46, nm, box.w - 96, c->name);
			Draw_Kit(box.x + 78, box.y + 74, c);
			UI_TextAt(box.x + 108, box.y + 70, TS(F_BODY, 11, 0.04f, COL_FG_DIM), QwPlain(c->team));
			UI_TextAt(box.x + 18, box.y + 106, k, va("ROSTER  -  %d", c->member_count));
			for (i = 0; i < min(4, c->brief_count); i++) {
				float ry = box.y + 124 + i * 26;
				UI_Avatar(Rect(box.x + 18, ry, 20, 20), c->brief[i].avatar, 1.0f);
				if (c->brief[i].online) UI_Circle(box.x + 35, ry + 17, 3, COL_WIN);
				UI_TextAt(box.x + 46, ry + 6, TS(F_BODY, 12, 0.01f, COL_FG), c->brief[i].username);
			}
			UI_Button(HIT_CMINE, Rect(box.x + 18, box.y + box.h - 52, box.w - 36, 36), BTN_PRIMARY, "OPEN CLAN", 0.15f);
			y += box.h + 18;
		}
		{
			qwl_rect_t box = Rect(side.x, y, side.w, 56 + 34 * (L->country_count + 1));
			qwl_text_t k = TLabel(9, COL_FG_DIM);
			k.track = 0.3f;
			UI_NineSlice(box, 14, "rr-surface-grad", 1.0f);
			UI_TextAt(box.x + 18, box.y + 20, k, "REGION");
			for (i = -1; i < L->country_count; i++) {
				qwl_rect_t row = Rect(box.x + 12, box.y + 44 + (i + 1) * 34, box.w - 24, 30);
				const char *cc = i < 0 ? "" : L->country[i];
				qbool sel = !strcasecmp(clan_region, cc), hot = UI_Hover() == HIT_CREGION0 + i + 1;
				qwl_text_t n = TBody(12.5f, sel ? COL_WHITE : COL_FG_2), cnt = TBody(11.5f, sel ? COL_ACCENT_HOT : COL_FG_DIM);
				if (sel || hot) UI_NineSlice(row, 8, sel ? "rr-surface-3" : "rr-surface-2", sel ? 0.9f : 0.7f);
				if (i >= 0) Draw_Flag(row.x + 10, row.y + row.h / 2, cc);
				UI_TextBox(Rect(row.x + (i >= 0 ? 36 : 10), row.y, 0, row.h), n, HA_LEFT, VA_MIDDLE, i < 0 ? "All regions" : CountryName(cc));
				UI_TextBox(Rect(row.x, row.y, row.w - 10, row.h), cnt, HA_RIGHT, VA_MIDDLE, va("%d", i < 0 ? L->count : L->country_n[i]));
				if (i + 1 < 17) UI_Region(HIT_CREGION0 + i + 1, row);
			}
		}
		PopAlpha(old);
	}

	// the grid (scrolls under the tabs)
	{
		float gx = x0 + 324, gw = w - 324, gy0 = top + 154, cw, ch = 252, gap = 16, h;
		int cols = 3, n = 0;
		cw = (gw - gap * (cols - 1)) / cols;
		clan_scroll_to = bound(0, clan_scroll_to, clan_scroll_max);
		clan_scroll = UI_Ease(clan_scroll, clan_scroll_to, dt, 14.0f);
		UI_ClipBegin(Rect(gx - 12, gy0 - 8, gw + 24, CH - 37 - (gy0 - 8)));
		if (L->state != QWL_LADDER_READY) {
			for (i = 0; i < 6; i++) {
				qwl_rect_t r = Rect(gx + (i % cols) * (cw + gap), gy0 + (i / cols) * (ch + gap), cw, ch);
				UI_NineSlice(r, 12, "rr-surface-grad", 0.5f * (1 - i / 8.0f));
			}
		}
		for (i = 0; i < L->count; i++) {
			const qwl_clan_t *c = &L->clans[i];
			qwl_rect_t r;
			float ce, o2;
			if (clan_region[0] && strcasecmp(c->country, clan_region)) continue;
			r = Rect(gx + (n % cols) * (cw + gap), gy0 - clan_scroll + (n / cols) * (ch + gap), cw, ch);
			n++;
			if (r.y + r.h < gy0 - 8 || r.y > CH - 37) continue;
			ce = EaseOutQuint(Clamp01((min(lt, PageClock()) - 0.05f - 0.04f * min(n, 12)) / 0.55f));
			o2 = PushAlpha(ce);
			qwl_ui.inert = r.y < gy0 - 8 || r.y + r.h > CH - 37;
			Draw_ClanCard(ROffset(r, 0, 26 * (1 - ce)), i, c, i == mine, slot < CLAN_HITS ? slot++ : -1, dt);
			qwl_ui.inert = false;
			PopAlpha(o2);
		}
		UI_ClipEnd();
		h = ((n + cols - 1) / cols) * (ch + gap);
		clan_scroll_max = max(0.0f, h - (CH - 37 - gy0) + 20);
		if (clan_scroll_max > 0) UI_Pic(Rect(gx - 12, CH - 37 - 48, gw + 24, 48), "shade-bottom", 0.85f);
		if (L->state == QWL_LADDER_READY && !n) {
			qwl_text_t t = TLabel(10, COL_FG_DIM);
			t.track = 0.3f;
			UI_TextBox(Rect(gx, gy0 + 60, gw, 0), t, HA_CENTER, VA_TOP, "NO CLANS HERE YET");
		}
	}
}

static void Draw_ClanPage(float dt)
{
	float w = min(CW - 2 * max(48.0f, CW * 0.05f), 1500.0f), x0 = (CW - w) / 2, top = BAR_H + 30 - clan_scroll;
	float t = ClanClock(clan_open_t0), fly = EaseInOutCubic(Clamp01(t / 0.55f)), e, old;
	qwl_clan_detail_t D;
	const qwl_clan_t *c;
	qwl_rect_t hero = Rect(x0, top + 46, w, 236), emb;   // emblem 150 + 2 x 43: snug, no dead floor
	int i, n;

	QWL_API_ClanDetail(clan_open.mode, clan_open.slug, &D);
	c = D.state == QWL_LADDER_READY ? &D.clan : &clan_open;
	n = D.state == QWL_LADDER_READY ? D.member_count : 0;

	clan_scroll_to = bound(0, clan_scroll_to, clan_scroll_max);
	clan_scroll = UI_Ease(clan_scroll, clan_scroll_to, dt, 14.0f);

	// back
	e = EaseOutQuint(Clamp01((t - 0.2f) / 0.5f)); old = PushAlpha(e);
	{
	}
	PopAlpha(old);

	// hero: wipes open from the emblem outward
	{
		float wipe = EaseOutQuint(Clamp01((t - 0.25f) / 0.7f));
		qwl_rect_t hr = Rect(hero.x, hero.y, hero.w * (0.18f + 0.82f * wipe), hero.h);
		old = PushAlpha(min(1.0f, wipe * 1.6f));
		UI_NineSlice(hr, 16, "rr-surface-grad", 1.0f);
		// the clan's own banner: abstract layers baked white with the hero's
		// rounded corners, tinted in its shirt / pants colours (tools/qwl_assets.py
		// "clan art"); the light breathes and the streaks drift
		UI_ClipBegin(hr);
		UI_PicTint(hero, "hero-glow", QwBright(c->topcolor, 255), 0.65f + 0.12f * (float)sin(curtime * 1.1));
		UI_PicTint(hero, "hero-grid", QwBright(c->bottomcolor, 255), 0.30f);
		UI_PicTint(hero, "hero-shards", QwBright(c->topcolor, 255), 0.55f);
		UI_PicTint(ROffset(hero, 22 * (float)sin(curtime * 0.23), 0), "hero-streaks", QwBright(c->bottomcolor, 255), 0.75f);
		{
			// the tag, huge and faint, behind the stats
			qwl_text_t wm = THead(hero.h * 1.15f, QwBright(c->topcolor, 255));
			float old_wm = PushAlpha(0.07f);
			wm.track = -0.02f;
			UI_TextBox(Rect(hero.x + hero.w * 0.44f, hero.y, hero.w * 0.5f, hero.h), wm, HA_CENTER, VA_MIDDLE, QwPlain(c->team[0] ? c->team : c->name));
			PopAlpha(old_wm);
		}
		UI_ClipEnd();
		UI_NineSliceTint(hr, 16, "rim-white", QwBright(c->topcolor, 255), 0.25f);
		PopAlpha(old);
	}

	// the emblem flies from the card that was clicked
	{
		qwl_rect_t to = Rect(hero.x + 40, hero.y + 40, 150, 150);
		emb = Rect(clan_from.x + (to.x - clan_from.x) * fly, clan_from.y + (to.y - clan_from.y) * fly,
		           clan_from.w + (to.w - clan_from.w) * fly, clan_from.h + (to.h - clan_from.h) * fly);
		if (clan_from.w <= 0) emb = to;
		Draw_ClanTag(emb, c, 0.5f + 0.5f * fly);
	}

	// name, meta, info
	e = EaseOutQuint(Clamp01((t - 0.45f) / 0.6f)); old = PushAlpha(e);
	{
		float x = hero.x + 220 + 30 * (1 - e), y = hero.y + 52;
		qwl_text_t nm = THead(58, COL_WHITE), k = TLabel(9, QwBright(c->topcolor, 255));
		k.track = 0.4f; nm.track = 0.0f;
		UI_TextAt(x, y - 22, k, va("%s CLAN", UI_Upper(c->mode)));
		UI_TextFit(x, y, nm, hero.w - 220 - 330, c->name);
		y += UI_CapHeight(nm) + 22;
		{
			qwl_text_t tg = TS(F_BODY, 12, 0.04f, COL_FG_2), cn = TLabel(9, COL_FG_2);
			const char *tag = QwPlain(c->team);
			float tw = UI_TextWidth(tg, tag) + 18, xx = x;
			cn.track = 0.25f;
			UI_NineSlice(Rect(xx, y - 4, tw, 22), 5, "rr-surface-3", 0.9f);
			UI_TextBox(Rect(xx, y - 4, tw, 22), tg, HA_CENTER, VA_MIDDLE, tag);
			xx += tw + 14;
			xx += Draw_Flag(xx, y + 7, c->country) + 8;
			xx += UI_TextAt(xx, y + 3, cn, UI_Upper(CountryName(c->country))) + 18;
			Draw_Kit(xx, y + 7, c);
			UI_TextAt(xx + 30, y + 3, TLabel(8, COL_FG_DIM), "KIT");
		}
		y += 38;
		// at most three lines: the banner keeps its height, the rest is on the web
		UI_ClipBegin(Rect(x - 4, y - 6, hero.w - 220 - 330, 3 * 20 + 2));
		UI_Paragraph(x, y, TBody(13, COL_FG_2), hero.w - 220 - 360, 20,
		             D.state == QWL_LADDER_READY ? (D.info[0] ? D.info : "No description yet.") : c->tagline);
		UI_ClipEnd();
	}
	PopAlpha(old);

	// stats, right
	{
		int roster = D.state == QWL_LADDER_READY ? D.member_count : c->member_count, need = strcmp(c->mode, "2on2") ? 4 : 2;
		struct { const char *label, *value; color_t col; } st[4];
		char v0[16], v1[16], v2[24], v3[24], l3[24];   // own copies: va / FmtDate buffers rotate
		snprintf(v0, sizeof(v0), "%d", roster);
		snprintf(v1, sizeof(v1), "%d", c->online_count);
		strlcpy(v2, c->created_at ? FmtDate(c->created_at, "%b %Y") : "-", sizeof(v2));
		snprintf(v3, sizeof(v3), roster >= need ? "READY" : "%d / %d", roster, need);
		snprintf(l3, sizeof(l3), "%s LINEUP", UI_Upper(c->mode));
		st[0].label = "ROSTER";  st[0].value = v0; st[0].col = COL_WHITE;
		st[1].label = "ONLINE";  st[1].value = v1; st[1].col = c->online_count ? COL_WIN : COL_FG_DIM;
		st[2].label = "FOUNDED"; st[2].value = v2; st[2].col = COL_WHITE;
		st[3].label = l3;
		st[3].value = v3;
		st[3].col = roster >= need ? COL_ACCENT_HOT : COL_FG_DIM;
		// a 2 x 2 block of glass tiles, vertically centred in the banner
		{
			const float bw = 150, bh = 82, gap = 10;
			float bx = hero.x + hero.w - 26 - (2 * bw + gap), by = hero.y + (hero.h - (2 * bh + gap)) / 2;
			for (i = 0; i < 4; i++) {
				float se = EaseOutQuint(Clamp01((t - 0.55f - 0.07f * i) / 0.55f)), o2 = PushAlpha(se);
				qwl_rect_t cell = Rect(bx + (i % 2) * (bw + gap), by + (i / 2) * (bh + gap) + 12 * (1 - se), bw, bh);
				qwl_text_t v = THead(26, st[i].col), l = TLabel(8, COL_FG_DIM);
				l.track = 0.3f;
				UI_NineSlice(cell, 10, "rr-ink", 0.62f);
				UI_NineSliceTint(cell, 10, "rim-white", QwBright(c->topcolor, 255), 0.16f);
				UI_Fill(Rect(cell.x + 14, cell.y + 14, 3, 14), i == 3 ? st[3].col : QwBright(c->topcolor, 255));
				UI_TextAt(cell.x + 24, cell.y + 14, v, st[i].value);
				UI_TextAt(cell.x + 16, cell.y + bh - 22, l, st[i].label);
				PopAlpha(o2);
			}
		}
	}

	// tabs
	{
		static const char *tabs[] = { "ROSTER", "SKINS", "SCHEDULED GAMES", "PAST GAMES", "ACHIEVEMENTS" };
		float tx = x0, ty = hero.y + hero.h + 26;
		qwl_text_t tt = TS(F_DISPLAY, 15, 0.04f, COL_FG_DIM);
		e = EaseOutQuint(Clamp01((t - 0.7f) / 0.5f)); old = PushAlpha(e);
		tt.upper = true;
		for (i = 0; i < 5; i++) {
			float tw = UI_TextWidth(tt, tabs[i]);
			tt.color = i == 0 ? COL_WHITE : UI_Hover() == HIT_CTAB0 + i ? COL_FG : COL_FG_DIM;
			UI_TextBox(Rect(tx, ty, tw, 30), tt, HA_LEFT, VA_MIDDLE, tabs[i]);
			if (i == 0) UI_Fill(Rect(tx, ty + 32, tw, 3), COL_ACCENT);
			else UI_Region(HIT_CTAB0 + i, Rect(tx - 8, ty - 4, tw + 16, 40));
			tx += tw + 26;
		}
		UI_Fill(Rect(x0, ty + 35, w, 1), QWL_RGB(0xffffff, 18));
		PopAlpha(old);
	}

	// roster: dealt in as the members' own cards
	{
		float cw = 200, ch = cw * 4 / 3, gap = 22, ry = hero.y + hero.h + 90;
		int cols = max(1, (int)((w + gap) / (cw + gap)));
		cw = min(cw, (w - gap * (cols - 1)) / cols);
		if (D.state != QWL_LADDER_READY) {
			for (i = 0; i < min(4, clan_open.member_count ? clan_open.member_count : 4); i++) {
				qwl_rect_t r = Rect(x0 + i * (cw + gap), ry, cw, ch);
				UI_NineSlice(r, cw * 16 / 300, "rr-surface-grad", 0.5f);
			}
		}
		for (i = 0; i < n; i++) {
			const qwl_member_t *m = &D.members[i];
			float de = EaseOutQuint(Clamp01((t - 0.8f - 0.1f * i) / 0.65f)), o2;
			qwl_rect_t card = Rect(x0 + (i % cols) * (cw + gap), ry + (i / cols) * (ch + 100) + 70 * (1 - de), cw, ch);
			qwl_rect_t plate = Rect(card.x, card.y + card.h + 10, cw, 62);
			qbool cap = m->user_id == D.captain_id, hot = UI_Hover() == HIT_CMEMBER0 + i;
			qwl_card_t pc;
			if (de <= 0.001f) continue;
			o2 = PushAlpha(de);
			pc.name = m->username; pc.avatar = m->avatar; pc.cover = m->cover; pc.frame = m->frame; pc.online = m->online;
			UI_PicTint(RCentered(Rect(card.x, card.y + card.h * 0.6f, card.w, card.h), card.w * 2, card.h * 1.3f), "bloom-white",
			           QwBright(c->topcolor, 255), 0.12f + (hot ? 0.12f : 0));
			UI_ProfileCard(card, &pc);
			if (hot) UI_NineSliceTint(card, cw * 16 / 300, "rim-white", QwBright(c->topcolor, 255), 0.7f);
			UI_NineSlice(plate, 10, hot ? "rr-surface-row-hot" : "rr-surface-grad", 1.0f);
			{
				qwl_text_t role = TLabel(7.5f, cap ? COL_GOLD : COL_FG_2), st = TS(F_BODY, 11, 0.02f, m->online ? COL_WIN : COL_FG_DIM);
				qwl_text_t jd = TLabel(7, COL_FG_DIM);
				float rw;
				role.track = jd.track = 0.25f;
				rw = UI_TextWidth(role, cap ? "CAPTAIN" : "MEMBER") + 14;
				UI_NineSlice(Rect(plate.x + 12, plate.y + 12, rw, 18), 4, cap ? "rr-r-legendary" : "rr-surface-3", cap ? 0.25f : 0.9f);
				UI_TextBox(Rect(plate.x + 12, plate.y + 12, rw, 18), role, HA_CENTER, VA_MIDDLE, cap ? "CAPTAIN" : "MEMBER");
				if (m->online) UI_Circle(plate.x + 12 + rw + 12, plate.y + 21, 3, COL_WIN);
				UI_TextAt(plate.x + 12 + rw + (m->online ? 20 : 10), plate.y + 16, st, m->online ? "Online" : "Offline");
				Draw_Flag(plate.x + plate.w - 30, plate.y + 21, m->country);
				UI_TextAt(plate.x + 12, plate.y + 42, jd, m->joined_at ? va("JOINED %s", FmtDate(m->joined_at, "%b %Y")) : "");
			}
			strlcpy(clan_member_hit[i], m->username, sizeof(clan_member_hit[i]));
			Seed_Player(m->username, m->avatar, m->cover, m->frame);
			UI_Region(HIT_CMEMBER0 + i, Rect(card.x, card.y, card.w, plate.y + plate.h - card.y));
			PopAlpha(o2);
		}
		{
			int rows = max(1, (n + cols - 1) / cols);
			float bottom = ry + rows * (ch + 100) + clan_scroll;
			clan_scroll_max = max(0.0f, bottom + 20 - (CH - 37));
			if (clan_scroll_max > 0) UI_Pic(Rect(0, CH - 37 - 48, CW, 48), "shade-bottom", 0.85f);
		}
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
	clan_scroll = clan_scroll_to = 0;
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
	if (id >= HIT_CLAN0 && id <= HIT_CLAN_LAST) Clans_Open(clan_hit[id - HIT_CLAN0], clan_hit_tag[id - HIT_CLAN0]);
	else if (id == HIT_CMODE0 || id == HIT_CMODE1) Clans_Mode(id - HIT_CMODE0);
	else if (id == HIT_CMINE) {
		qwl_me_t me = QWL_API_Me();
		int i;
		for (i = 0; i < clan_list_cache.count; i++) {
			if (ClanHasMe(&clan_list_cache.clans[i], me.username)) { Clans_Open(i, clan_mine_tag); break; }
		}
	}
	else if (id == HIT_CBACK) Clans_Back();
	else if (id >= HIT_CREGION0 && id <= HIT_CREGION_LAST) {
		int k = id - HIT_CREGION0 - 1;
		strlcpy(clan_region, k < 0 ? "" : clan_list_cache.country[k], sizeof(clan_region));
		clan_scroll = clan_scroll_to = 0;
		clan_list_t0 = curtime;
		S_LocalSound("misc/menu1.wav");
	}
	else if (id >= HIT_CTAB0 && id <= HIT_CTAB4) { QWL_API_OpenSite(va("/clans/%s/%s", clan_open.mode, clan_open.slug)); S_LocalSound("misc/menu1.wav"); }
	else if (id >= HIT_CMEMBER0 && id <= HIT_CMEMBER_LAST) Profile_Open(clan_member_hit[id - HIT_CMEMBER0]);
	else return false;
	return true;
}

static qbool Clans_Key(int key, wchar unichar)
{
	if ((key == K_ESCAPE || key == K_BACKSPACE) && clan_view) { Clans_Back(); return true; }   // a clan backs out to the directory first
	if ((key == K_LEFTARROW || key == K_RIGHTARROW) && !clan_view) { Clans_Mode(key == K_RIGHTARROW ? 1 : 0); return true; }
	return false;
}

static void Clans_Scroll(float units)
{
	clan_scroll_to = Scroll_By(clan_scroll_to, units, clan_scroll_max);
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
	if (Cmd_Argc() > 1 && clan_list_cache.count) Clans_Open(atoi(Cmd_Argv(1)), Rect(0, 0, 0, 0));
	return true;
}

static void Clans_Persist(qwl_persist_t *p)
{
	PERSIST(p, clan_mode);
}

const qwl_page_t page_clans = { .draw = Draw_Clans, .enter = Clans_Enter, .nav = Clans_Nav, .click = Clans_Click, .key = Clans_Key,
                                .scroll = Clans_Scroll, .hover = Clans_Hover, .prefetch = Clans_Prefetch, .command = Clans_Command,
                                .persist = Clans_Persist };

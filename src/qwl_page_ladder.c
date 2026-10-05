/*
QWLeague screen — LADDER: podium and table.
*/

#include "qwl_menu.h"

enum {
	HIT_LMODE0 = QWL_HITS_LADDER, HIT_LMODE6 = HIT_LMODE0 + 6,   // mode tabs
	HIT_LROW0, HIT_LROW_LAST = HIT_LROW0 + 23,                // rows on screen
	HIT_LPOD0, HIT_LPOD2 = HIT_LPOD0 + 2, HIT_LSTATS, HIT_LPLAY
};

// ---------------------------------------------------------------------------
// drawing — LADDER (frontend /ladder): header, mode tabs, a podium for the
// top three with your standing under it, and the table from #4 down.

static int    ladder_mode = 0;          // index into qwl_mock_modes
static double ladder_t0 = 0;            // rows' entrance clock: page enter or mode change
static float ladder_scroll = 0, ladder_scroll_to = 0;   // rows scrolled off the top
static int    ladder_scroll_max = 0;
static float  lmode_x = -1, lmode_w = 0;  // mode tab underline, eased
static char   lrow_names[24][40];       // who the row regions point at
static char   lpod_names[3][40];

static void Ladder_Restart(void)
{
	ladder_t0 = curtime;
	ladder_scroll = ladder_scroll_to = 0;
}

static void Ladder_Enter(void)
{
	Ladder_Restart();
	ladder_t0 = curtime + PG_IN_AT;     // in step with the page's own arrival
}

static void Ladder_Mode(int m)
{
	m = (m + QWL_MODES) % QWL_MODES;
	if (m != ladder_mode) {
		ladder_mode = m;
		Ladder_Restart();
		S_LocalSound("misc/menu1.wav");
	}
}

static float LadderClock(void)
{
	return (qwl_page_time.value >= 0 || qwl_autoshot.integer) ? PageClock() : (float)(curtime - ladder_t0);
}

// Element i's entrance: 0..1, staggered `step` seconds apart.
static float LadderIn(int i, float step, float dur)
{
	return EaseOutQuint(Clamp01((LadderClock() - i * step) / dur));
}





// Last results, oldest first, as tinted W / L chips.
static void Draw_FormPips(float x, float cy, float sz, const char *form)
{
	int i;
	for (i = 0; i < 5; i++) {
		qwl_rect_t p = Rect(x + i * (sz + 4), cy - sz / 2, sz, sz);
		char f = form[i];
		qwl_text_t t = TLabel(sz * 0.42f, f == 'W' ? COL_WIN : COL_LOSS);
		t.track = 0;
		if (f != 'W' && f != 'L') {
			UI_NineSlice(p, 4, "rr-surface-3", 0.5f);
			continue;
		}
		UI_NineSlice(p, 4, f == 'W' ? "rr-win-dim" : "rr-loss-dim", 1.0f);
		UI_NineSlice(p, 4, f == 'W' ? "rim-win-soft" : "rim-loss-soft", 0.8f);
		UI_TextBox(p, t, HA_CENTER, VA_MIDDLE, f == 'W' ? "W" : "L");
	}
}

static int WinRate(const qwl_lrow_t *r)
{
	int g = r->wins + r->losses;
	return g ? (int)(100.0f * r->wins / g + 0.5f) : 0;
}

static color_t RankColor(int rank)
{
	return rank == 1 ? COL_GOLD : rank == 2 ? QWL_RGB(0xd4d8de, 255) : rank == 3 ? QWL_RGB(0xd08a52, 255) : COL_FG;
}

// "YOU" tag after a name.
static void Draw_YouTag(float x, float cy)
{
	qwl_text_t t = TLabel(7, COL_WHITE);
	t.track = 0.12f;
	UI_NineSlice(Rect(x, cy - 6.5f, UI_TextWidth(t, "YOU") + 10, 13), 3, "rr-accent", 1.0f);
	UI_TextBox(Rect(x, cy - 6.5f, UI_TextWidth(t, "YOU") + 10, 13), t, HA_CENTER, VA_MIDDLE, "YOU");
}

// Name, flag and YOU tag on one line, cap line at y; returns the width.
static float Draw_NameLine(float x, float y, qwl_text_t t, const char *name, const char *cc, qbool me)
{
	float w = UI_TextAt(x, y, t, name), cy = y + UI_CapHeight(t) / 2;
	w += 7;
	w += Draw_Flag(x + w, cy, cc);
	if (me) {
		w += 6;
		Draw_YouTag(x + w, cy);
	}
	return w;
}

// One of the top three: the player's own profile card (cover, frame,
// portrait, name) standing on a plate with rank, points, tier and record.
static void Draw_PodiumSlot(int id, qwl_rect_t card, const qwl_lrow_t *p, int rank, qbool me, float e)
{
	static const char *glow[] = { "bloom-gold", "bloom-silver", "bloom-bronze" };
	qwl_rect_t plate = Rect(card.x, card.y + card.h + 10, card.w, 74);
	Seed_Player(p->name, p->avatar, p->cover, p->frame);
	int ti = TierByElo(p->elo), games = p->wins + p->losses;
	qbool hot = UI_Hover() == id;
	qwl_card_t c;

	// the place's own light pooled under the card
	UI_Pic(RCentered(Rect(card.x, card.y + card.h * 0.55f, card.w, card.h), card.w * 2.2f, card.h * 1.5f), glow[rank - 1], (rank == 1 ? 0.32f : 0.2f) * e);
	c.name = p->name; c.avatar = p->avatar; c.cover = p->cover; c.frame = p->frame; c.online = false;
	UI_ProfileCard(card, &c);
	if (hot) UI_NineSlice(card, card.w * 16 / 300, "rim-accent-light", 0.5f);

	UI_NineSlice(plate, 10, me ? "rr-me-row" : hot ? "rr-surface-row-hot" : "rr-surface-grad", 1.0f);
	if (me) UI_NineSlice(plate, 10, "rim-accent", 0.75f);
	{
		qwl_text_t rk = THead(28, RankColor(rank)), pv = TS(F_DISPLAY, 22, 0.02f, COL_WHITE), pl = TLabel(7, COL_FG_DIM);
		qwl_text_t tl = TLabel(8, QWL_RGB(tiers[ti].hex, 255)), rec = TS(F_DISPLAY, 12, 0.02f, COL_FG_2);
		float x = plate.x + 14, y = plate.y + 14;
		pl.track = 0.3f; tl.track = 0.3f;
		UI_TextAt(x, y + 2, rk, va("#%d", rank));
		UI_TextBox(Rect(plate.x, y, plate.w - 14, 0), pv, HA_RIGHT, VA_TOP, FmtThousands((int)(p->elo * (0.6f + 0.4f * e))));
		UI_TextBox(Rect(plate.x, y + UI_CapHeight(pv) + 6, plate.w - 14, 0), pl, HA_RIGHT, VA_TOP,
		           p->has_delta && p->delta ? FmtDelta(p->delta) : "POINTS");
		y = plate.y + plate.h - 22;
		UI_Pic(Rect(x, y - 2, 15, 15), va("tier-%s", tiers[ti].name), 1.0f);
		UI_TextAt(x + 20, y + 2, tl, tiers[ti].label);
		UI_TextBox(Rect(plate.x, y + 1, plate.w - 14, 0), rec, HA_RIGHT, VA_TOP,
		           games ? va("%d-%d   %d%%", p->wins, p->losses, (int)(100.0f * p->wins / games + 0.5f)) : "-");
	}
	UI_Region(id, Rect(card.x, card.y, card.w, plate.y + plate.h - card.y));
}


// Column layout of the table, right to left.
typedef struct { float rank, avatar, name, form, wl, rate, pts, right; } qwl_lcols_t;

static qwl_lcols_t LadderCols(qwl_rect_t r)
{
	qwl_lcols_t c;
	c.right = r.x + r.w - 20;
	c.pts = c.right;                    // right-aligned
	c.rate = c.pts - 118;                 // right edges
	c.wl = c.rate - 92;
	c.form = c.wl - 70 - (5 * 16 + 4 * 4);   // left edge
	c.rank = r.x + 18;
	c.avatar = r.x + 66;
	c.name = c.avatar + 52;
	return c;
}

static void Draw_LadderRow(int id, qwl_rect_t row, const qwl_lrow_t *p, int rank, qbool me)
{
	qwl_lcols_t c = LadderCols(row);
	qbool hot = UI_Hover() == id;
	Seed_Player(p->name, p->avatar, p->cover, p->frame);
	int ti = TierByElo(p->elo);
	float cy = row.y + row.h / 2, av = row.h - 16;

	UI_NineSlice(row, 10, me ? "rr-me-row" : hot ? "rr-surface-row-hot" : "rr-surface-row", 1.0f);
	if (me) UI_NineSlice(row, 10, "rim-accent", 0.75f);
	else if (hot) UI_Fill(Rect(row.x, row.y + 10, 3, row.h - 20), COL_ACCENT);

	{
		qwl_text_t h = THead(12, COL_FG_DIM), n = THead(19, rank <= 3 ? RankColor(rank) : COL_WHITE);
		float w = UI_TextWidth(h, "#") + 1;
		UI_TextBox(Rect(c.rank, row.y, 0, row.h), h, HA_LEFT, VA_MIDDLE, "#");
		UI_TextBox(Rect(c.rank + w, row.y, 0, row.h), n, HA_LEFT, VA_MIDDLE, va("%d", rank));
	}
	UI_Avatar(Rect(c.avatar, cy - av / 2, av, av), p->avatar, 1.0f);
	{
		qwl_text_t nm = TS(F_DISPLAY, 15, 0.02f, COL_WHITE), tl = TLabel(8, QWL_RGB(tiers[ti].hex, 255));
		tl.track = 0.3f;
		Draw_NameLine(c.name, cy - 13, nm, p->name, p->country, me);
		UI_Pic(Rect(c.name, cy + 3, 13, 13), va("tier-%s", tiers[ti].name), 1.0f);
		UI_TextAt(c.name + 18, cy + 6, tl, tiers[ti].label);
	}
	Draw_FormPips(c.form, cy, 16, p->form);
	{
		qwl_text_t w = TS(F_DISPLAY, 14, 0.02f, COL_WIN), d = TS(F_DISPLAY, 14, 0, COL_FG_DIM), l = TS(F_DISPLAY, 14, 0.02f, COL_LOSS);
		const char *ws = va("%d", p->wins);
		char ls[12];
		float lw, dw = UI_TextWidth(d, "-") + 4, ww = UI_TextWidth(w, ws);
		snprintf(ls, sizeof(ls), "%d", p->losses);
		lw = UI_TextWidth(l, ls);
		UI_TextBox(Rect(c.wl - lw - dw - ww, row.y, ww, row.h), w, HA_LEFT, VA_MIDDLE, va("%d", p->wins));
		UI_TextBox(Rect(c.wl - lw - dw + 2, row.y, dw, row.h), d, HA_LEFT, VA_MIDDLE, "-");
		UI_TextBox(Rect(c.wl - lw, row.y, lw, row.h), l, HA_LEFT, VA_MIDDLE, ls);
	}
	UI_TextBox(Rect(c.rate - 80, row.y, 80, row.h), TS(F_DISPLAY, 14, 0.02f, COL_FG), HA_RIGHT, VA_MIDDLE, va("%d%%", WinRate(p)));
	{
		qwl_text_t pv = THead(18, COL_WHITE), pl = TLabel(7, COL_FG_DIM);
		pl.track = 0.3f;
		UI_TextBox(Rect(c.pts - 120, cy - 13, 120, 0), pv, HA_RIGHT, VA_TOP, FmtThousands(p->elo));
		if (p->has_delta && p->delta) {
			pl = TS(F_DISPLAY, 11, 0.04f, p->delta > 0 ? COL_WIN : COL_LOSS);
			UI_TextBox(Rect(c.pts - 120, cy + 7, 120, 0), pl, HA_RIGHT, VA_TOP, FmtDelta(p->delta));
		}
		else {
			UI_TextBox(Rect(c.pts - 120, cy + 7, 120, 0), pl, HA_RIGHT, VA_TOP, "POINTS");
		}
	}
	UI_Region(id, row);
}

// Placeholder row while the ladder loads: a sheen passes along it.
static void Draw_LadderSkeleton(qwl_rect_t row, int i)
{
	float ph = (float)fmod(curtime * 0.8 - i * 0.08, 1.4);
	UI_NineSlice(row, 10, "rr-surface-row", 1.0f);
	UI_Circle(row.x + 66 + (row.h - 16) / 2, row.y + row.h / 2, (row.h - 16) / 2, QWL_RGB(0x2e3040, 255));
	UI_NineSlice(Rect(row.x + 118, row.y + row.h / 2 - 11, 130, 9), 4, "rr-surface-3", 0.6f);
	UI_NineSlice(Rect(row.x + 118, row.y + row.h / 2 + 4, 80, 7), 3, "rr-surface-3", 0.4f);
	if (ph < 1.0f) {
		UI_Pic(Rect(row.x - 200 + (row.w + 400) * ph, row.y, 200, row.h), "glow-line", 0.12f);
	}
}

// The ranked table from #4 down, laid out on the page (the page scrolls);
// returns its height.
static float Draw_LadderTable(qwl_rect_t r, const qwl_ladder_t *L, const char *me_name)
{
	qwl_lcols_t c = LadderCols(r);
	const float row_h = 56, gap = 6, head_h = 24;
	int first = 3, n = L->state == QWL_LADDER_READY ? max(0, L->count - first) : 0, i, slot = 0;

	{
		qwl_text_t h = TLabel(8, COL_FG_DIM);
		h.track = 0.3f;
		UI_TextBox(Rect(c.rank, r.y, 0, 14), h, HA_LEFT, VA_MIDDLE, "#");
		UI_TextBox(Rect(c.avatar, r.y, 0, 14), h, HA_LEFT, VA_MIDDLE, "PLAYER");
		UI_TextBox(Rect(c.form, r.y, 0, 14), h, HA_LEFT, VA_MIDDLE, "LAST 5");
		UI_TextBox(Rect(c.wl - 80, r.y, 80, 14), h, HA_RIGHT, VA_MIDDLE, "W-L");
		UI_TextBox(Rect(c.rate - 80, r.y, 80, 14), h, HA_RIGHT, VA_MIDDLE, "WINRATE");
		UI_TextBox(Rect(c.pts - 80, r.y, 80, 14), h, HA_RIGHT, VA_MIDDLE, "POINTS");
	}
	r.y += head_h;

	if (L->state == QWL_LADDER_LOADING || L->state == QWL_LADDER_EMPTY) {
		for (i = 0; i < 6; i++) {
			float e = LadderIn(i, 0.045f, 0.5f), old = PushAlpha(e * (1 - i / 8.0f));
			Draw_LadderSkeleton(Rect(r.x + 40 * (1 - e), r.y + i * (row_h + gap), r.w, row_h), i);
			PopAlpha(old);
		}
		return head_h + 6 * (row_h + gap);
	}
	if (L->state == QWL_LADDER_FAILED) {
		UI_NineSlice(Rect(r.x, r.y, r.w, 90), 12, "rr-surface-row", 1.0f);
		UI_TextBox(Rect(r.x, r.y + 26, r.w, 0), THead(15, COL_FG), HA_CENTER, VA_TOP, "COULDN'T LOAD THE LADDER");
		UI_TextBox(Rect(r.x, r.y + 52, r.w, 0), TBody(11, COL_FG_DIM), HA_CENTER, VA_TOP, va("%s  -  retrying shortly", L->error));
		return head_h + 90;
	}
	if (n == 0) {
		float e = LadderIn(0, 0, 0.6f), old = PushAlpha(e);
		qwl_rect_t box = Rect(r.x, r.y + 20 * (1 - e), r.w, 120);
		UI_NineSlice(box, 12, "rr-surface-row", 1.0f);
		UI_TextBox(Rect(box.x, box.y + 36, box.w, 0), THead(16, COL_FG), HA_CENTER, VA_TOP,
		           L->count ? "THAT'S EVERYONE SO FAR" : "NO ONE ON THIS LADDER YET");
		UI_TextBox(Rect(box.x, box.y + 64, box.w, 0), TBody(11, COL_FG_DIM), HA_CENTER, VA_TOP,
		           va("Play %s to claim a spot.", qwl_mock_modes[ladder_mode].label));
		PopAlpha(old);
		return head_h + 120;
	}
	for (i = 0; i < n; i++) {
		float y = r.y + i * (row_h + gap), e, old;
		if (y + row_h < BAR_H || y > CH - 37) continue;                  // off screen
		e = LadderIn(min(i, 12), 0.04f, 0.55f);
		old = PushAlpha(e);
		if (slot < 23) {   // 23 is your pinned row
			strlcpy(lrow_names[slot], L->rows[first + i].name, sizeof(lrow_names[slot]));
			qwl_ui.inert = (y < BAR_H + 4 || y + row_h > CH - 37);       // half under the bars: not clickable
			Draw_LadderRow(HIT_LROW0 + slot, Rect(r.x + 48 * (1 - e), y, r.w, row_h), &L->rows[first + i], first + i + 1,
			               !strcasecmp(L->rows[first + i].name, me_name));
			qwl_ui.inert = false;
			slot++;
		}
		PopAlpha(old);
	}
	return head_h + n * (row_h + gap);
}

/*
Header after the web's /ladder (kicker, title, blurb, RANKINGS / STATISTICS,
mode tabs). Below it the top three stand on a podium as their profile cards,
#2 #1 #3 with #1 raised; your own standing under it; then the table from #4
down. The page scrolls like the profile. Everything arrives staggered:
header, then podium, then rows top to bottom.
*/
static void Draw_Ladder(float dt)
{
	float m = max(48.0f, CW * 0.05f), top;
	qwl_rect_t page;
	qwl_ladder_t L;
	qwl_me_t me = QWL_API_Me();
	const qwl_mode_t *mode = &qwl_mock_modes[ladder_mode];
	int i, me_i = -1;
	float e, old;

	QWL_API_Ladder(mode->id, &L);
	for (i = 0; i < L.count; i++) {
		if (!strcasecmp(L.rows[i].name, me.username)) me_i = i;
	}
	ladder_scroll_to = bound(0, ladder_scroll_to, (float)ladder_scroll_max);
	ladder_scroll = UI_Ease(ladder_scroll, ladder_scroll_to, dt, 14.0f);
	page = Rect(m, BAR_H + 34 - ladder_scroll, CW - 2 * m, 4000);
	top = page.y;

	// header
	{
		qwl_rect_t h = RCutTop(&page, 92, 18);
		qwl_text_t k = TLabel(9, COL_ACCENT), t = THead(42, COL_WHITE), b = TBody(13, COL_FG_2);
		k.track = 0.45f;
		t.track = 0.01f;
		e = HeaderIn(0, 0, 0.6f); old = PushAlpha(e);
		UI_TextAt(h.x + 30 * (1 - e), h.y, k, "SEASON 1  -  EUROPE");
		PopAlpha(old);
		e = HeaderIn(1, 0.06f, 0.6f); old = PushAlpha(e);
		UI_TextAt(h.x + 30 * (1 - e), h.y + 20, t, "THE LADDER");
		PopAlpha(old);
		e = HeaderIn(2, 0.06f, 0.6f); old = PushAlpha(e);
		UI_TextAt(h.x + 30 * (1 - e), h.y + 20 + UI_CapHeight(t) + 16, b,
		          va("Live ranks by points, updated as matches are played.  %d ranked in %s.", L.total, mode->label));
		PopAlpha(old);

		// RANKINGS / STATISTICS (statistics lives on the web for now)
		{
			qwl_text_t s = TLabel(10, COL_WHITE);
			float rw, sw, x, y = h.y + 26;
			s.track = 0.25f;
			rw = UI_TextWidth(s, "RANKINGS") + 32;
			sw = UI_TextWidth(s, "STATISTICS") + 32;
			x = h.x + h.w - rw - sw - 4;
			e = HeaderIn(2, 0.06f, 0.6f); old = PushAlpha(e);
			UI_NineSlice(Rect(x, y, rw, 32), 8, "rr-accent-dim", 1.0f);
			s.color = COL_ACCENT_HOT;
			UI_TextBox(Rect(x, y, rw, 32), s, HA_CENTER, VA_MIDDLE, "RANKINGS");
			s.color = UI_Hover() == HIT_LSTATS ? COL_WHITE : COL_FG_2;
			UI_TextBox(Rect(x + rw + 4, y, sw, 32), s, HA_CENTER, VA_MIDDLE, "STATISTICS");
			UI_Region(HIT_LSTATS, Rect(x + rw + 4, y, sw, 32));
			PopAlpha(old);
		}
	}

	// mode tabs with a sliding underline
	{
		qwl_rect_t bar = RCutTop(&page, 34, 22);
		qwl_text_t t = THead(14, COL_FG_2);
		float x = bar.x, tx = 0, tw = 0;
		t.track = 0.08f;
		e = HeaderIn(3, 0.06f, 0.6f); old = PushAlpha(e);
		for (i = 0; i < QWL_MODES; i++) {
			const char *lab = UI_Upper(qwl_mock_modes[i].label);
			float w = UI_TextWidth(t, lab);
			qbool sel = (i == ladder_mode), hot = (UI_Hover() == HIT_LMODE0 + i);
			t.color = sel ? COL_WHITE : hot ? COL_FG : COL_FG_DIM;
			UI_TextBox(Rect(x, bar.y, w, bar.h - 4), t, HA_LEFT, VA_MIDDLE, lab);
			UI_Region(HIT_LMODE0 + i, Rect(x - 12, bar.y, w + 24, bar.h));
			if (sel) { tx = x; tw = w; }
			x += w + 34;
		}
		if (lmode_x < 0) { lmode_x = tx; lmode_w = tw; }
		lmode_x = UI_Ease(lmode_x, tx, dt, 16.0f);
		lmode_w = UI_Ease(lmode_w, tw, dt, 16.0f);
		UI_Pic(Rect(bar.x, bar.y + bar.h - 1, bar.w, 1), "line-fade", 0.5f);
		UI_Pic(Rect(lmode_x + lmode_w / 2 - 50, bar.y + bar.h - 14, 100, 20), "glow-line", 0.9f);
		UI_Fill(Rect(lmode_x, bar.y + bar.h - 3, lmode_w, 3), COL_ACCENT);
		{
			qwl_text_t r = TLabel(8, COL_FG_DIM);
			r.track = 0.3f;
			UI_TextBox(Rect(bar.x, bar.y, bar.w, bar.h - 4), r, HA_RIGHT, VA_MIDDLE,
			           L.state == QWL_LADDER_LOADING ? "LOADING..." : "LEFT / RIGHT  MODE      WHEEL  SCROLL");
		}
		PopAlpha(old);
	}

	// podium: #2 #1 #3, cards bottom-aligned so #1 stands taller
	{
		const float w1 = 232, w2 = 200, gap = 36;
		float px = page.x + (page.w - (w1 + 2 * w2 + 2 * gap)) / 2, base = page.y + w1 * 4 / 3;
		qwl_rect_t slots[3];
		slots[1] = Rect(px, base - w2 * 4 / 3, w2, w2 * 4 / 3);
		slots[0] = Rect(px + w2 + gap, page.y, w1, w1 * 4 / 3);
		slots[2] = Rect(px + w2 + gap + w1 + gap, base - w2 * 4 / 3, w2, w2 * 4 / 3);
		for (i = 0; i < 3; i++) {
			float pe = LadderIn(i == 0 ? 0 : i == 1 ? 1 : 2, 0.09f, 0.7f);
			qwl_rect_t sr = ROffset(slots[i], 0, 40 * (1 - pe));
			old = PushAlpha(pe);
			if (L.state == QWL_LADDER_READY && i < L.count) {
				strlcpy(lpod_names[i], L.rows[i].name, sizeof(lpod_names[i]));
				Draw_PodiumSlot(HIT_LPOD0 + i, sr, &L.rows[i], i + 1, i == me_i, pe);
			}
			else {
				UI_NineSlice(sr, sr.w * 16 / 300, "rr-surface-grad", 0.6f);
				UI_TextBox(sr, THead(i ? 26 : 34, QWL_RGB(0x3a3c4c, 255)), HA_CENTER, VA_MIDDLE, va("#%d", i + 1));
			}
			PopAlpha(old);
		}
		RCutTop(&page, w1 * 4 / 3 + 10 + 74, 30);
	}

	// your standing: your own row, pinned above the table
	{
		qwl_rect_t you = RCutTop(&page, 56 + 22, 26);
		qwl_text_t k = TLabel(8, COL_ACCENT);
		k.track = 0.3f;
		e = LadderIn(3, 0.09f, 0.7f); old = PushAlpha(e);
		UI_TextAt(you.x, you.y, k, va("YOUR STANDING  -  %s", UI_Upper(mode->label)));
		if (L.state == QWL_LADDER_READY && me_i >= 0) {
			Draw_LadderRow(HIT_LROW0 + 23, Rect(you.x, you.y + 22, you.w, 56), &L.rows[me_i], me_i + 1, true);
			strlcpy(lrow_names[23], L.rows[me_i].name, sizeof(lrow_names[23]));
		}
		else {
			qwl_rect_t row = Rect(you.x, you.y + 22, you.w, 56);
			UI_NineSlice(row, 10, "rr-surface-row", 1.0f);
			UI_TextBox(Rect(row.x + 20, row.y, 0, row.h), TS(F_DISPLAY, 14, 0.02f, COL_WHITE), HA_LEFT, VA_MIDDLE,
			           L.state == QWL_LADDER_READY ? "UNRANKED IN THIS MODE" : "...");
			UI_TextBox(Rect(row.x, row.y, row.w - 150, row.h), TBody(11, COL_FG_DIM), HA_RIGHT, VA_MIDDLE, "Play ranked matches in this mode to claim a spot.");
			UI_Button(HIT_LPLAY, Rect(row.x + row.w - 132, row.y + 10, 118, 36), BTN_PRIMARY, "PLAY", 0.2f);
		}
		PopAlpha(old);
	}

	// the table, then how far the page can scroll
	{
		float h = Draw_LadderTable(page, &L, me.username);
		ladder_scroll_max = (int)max(0.0f, page.y + h + 30 - (CH - 37) - (top - (BAR_H + 34)));
	}
	// rows fade out into the footer rather than being cut by it
	if (ladder_scroll_max > 0) UI_Pic(Rect(0, CH - 37 - 48, CW, 48), "shade-bottom", 0.85f);
}

// ---------------------------------------------------------------------------
// the page

static qbool Ladder_Click(int id)
{
	if (id >= HIT_LMODE0 && id <= HIT_LMODE6) Ladder_Mode(id - HIT_LMODE0);
	else if (id >= HIT_LROW0 && id <= HIT_LROW_LAST) Profile_Open(lrow_names[id - HIT_LROW0]);
	else if (id >= HIT_LPOD0 && id <= HIT_LPOD2) Profile_Open(lpod_names[id - HIT_LPOD0]);
	else if (id == HIT_LSTATS) { QWL_API_OpenSite(va("/ladder/statistics?mode=%s", qwl_mock_modes[ladder_mode].id)); S_LocalSound("misc/menu1.wav"); }
	else if (id == HIT_LPLAY) { Page_Go(TAB_PLAY); S_LocalSound("misc/menu2.wav"); }
	else return false;
	return true;
}

static qbool Ladder_Key(int key, wchar unichar)
{
	if (key == K_LEFTARROW || key == K_RIGHTARROW) { Ladder_Mode(ladder_mode + (key == K_RIGHTARROW ? 1 : -1)); return true; }
	if (key >= '1' && key <= '7') { Ladder_Mode(key - '1'); return true; }
	return false;
}

static void Ladder_Scroll(float units)
{
	ladder_scroll_to = Scroll_By(ladder_scroll_to, units, (float)ladder_scroll_max);
}

static void Ladder_Hover(int id)
{
	if (id >= HIT_LROW0 && id <= HIT_LROW_LAST) Prefetch_Player(lrow_names[id - HIT_LROW0]);
	else if (id >= HIT_LPOD0 && id <= HIT_LPOD2) Prefetch_Player(lpod_names[id - HIT_LPOD0]);
}

static void Ladder_Prefetch(void)
{
	static qwl_ladder_t l;
	QWL_API_Ladder(qwl_mock_modes[ladder_mode].id, &l);
}

static void Ladder_Persist(qwl_persist_t *p)
{
	PERSIST(p, ladder_mode);
	PERSIST(p, ladder_t0);
}

const qwl_page_t page_ladder = { .draw = Draw_Ladder, .enter = Ladder_Enter, .click = Ladder_Click, .key = Ladder_Key,
                                 .scroll = Ladder_Scroll, .hover = Ladder_Hover, .prefetch = Ladder_Prefetch, .persist = Ladder_Persist };

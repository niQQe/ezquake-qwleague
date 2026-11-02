/*
QWLeague screen — PROFILE: ACHIEVEMENTS (qwl_page_profile.h).
*/

#include "qwl_page_profile.h"

static int ach_cat;      // 0 all, else 1 + a rarity
static int ach_filter;   // 0 all, 1 earned, 2 locked

// After Overwatch's: what's earned and the rarities down the left (the one
// picked filled), a filter (a dropdown), and the feats two across, each a
// card: its emblem in a dark block, its name and what it takes, earned or
// not along its foot, its rarity on the right.

static const char *const ach_cats[6] = { "ALL", "COMMON", "RARE", "EPIC", "LEGENDARY", "MYTHIC" };
static const char *const ach_filters[3] = { "ALL", "EARNED", "LOCKED" };

static void Draw_FeatCard(qwl_rect_t r, const char *id, const char *name, const char *desc, int rarity, qbool earned, int idx)
{
	color_t c = RarityColor(rarity, 255);
	float e = TabIn(2 + min(idx, 20), 0.03f, 0.55f), old = PushAlpha(e);
	qwl_rect_t em;
	r = ROffset(r, 0, WP(8) * (1 - e));
	em = Rect(r.x, r.y, r.h, r.h);
	UI_Box(r, COL_ROW);
	UI_Card(em, COL_BAND);
	UI_Fill(Rect(em.x + em.w - 2 * QWL_RADIUS_SOFT, em.y, 2 * QWL_RADIUS_SOFT, em.h), COL_BAND);   // square where it meets the text
	if (UI_PicExists(va("ach/%s", id))) UI_Pic(RInset(em, r.h * 0.14f), va("ach/%s", id), earned ? 1.0f : 0.3f);
	else UI_PicTint(RCentered(em, r.h * 0.3f, r.h * 0.3f), earned ? "icon-check" : "icon-lock", earned ? c : COL_FG_FAINT, 1.0f);
	{
		float x = em.x + em.w + WP(18), tw = r.x + r.w - x - WP(18);
		qwl_text_t nt = THead(WP(15), earned ? COL_WHITE : COL_FG_2), rt = TLabel(WP(9), c), st = TLabel(WP(10), earned ? COL_WIN : COL_FG_FAINT);
		rt.track = 0.25f; st.track = 0.2f;
		UI_TextFit(x, r.y + WP(16), nt, tw - WP(110), name);
		UI_TextBox(Rect(x, r.y + WP(17), tw, 0), rt, HA_RIGHT, VA_TOP, UI_Upper(ach_cats[1 + bound(0, rarity, 4)]));
		if (desc && desc[0]) {
			qwl_rect_t clip = Rect(x, r.y + WP(36), tw, r.h - WP(36) - WP(30));
			UI_ClipBegin(clip);
			UI_Paragraph(x, r.y + WP(40), TBody(WP(12), earned ? COL_FG_2 : COL_FG_DIM), tw, WP(17), desc);
			UI_ClipEnd();
		}
		UI_TextAt(x, r.y + r.h - WP(24), st, earned ? "EARNED" : "LOCKED");
	}
	PopAlpha(old);
}

float ProfAch_Draw(float x0, float y0, float w, const char *who)
{
	static qwl_achs_t snap;   // kept between frames: refreshed only when it changes
	qwl_achs_t *A = &snap;
	float lw = w * 0.2f, gap = WP(36), gx = x0 + lw + gap, gw = w - lw - gap, y = y0, e, old;
	int i, k = 0, idx = 0, got[6] = { 0 }, all[6] = { 0 };
	QWL_API_Achievements(who, A);
	if (A->state != QWL_LADDER_READY) {
		qwl_text_t t = TLabel(WP(11), A->state == QWL_LADDER_FAILED ? COL_LOSS : COL_FG_DIM);
		t.track = 0.3f;
		UI_TextAt(x0 + WP(4), y + WP(10), t, A->state == QWL_LADDER_FAILED ? "ACHIEVEMENTS UNAVAILABLE" : "LOADING ACHIEVEMENTS...");
		return y + WP(60);
	}
	for (i = 0; i < A->count; i++) {
		int rr = 1 + bound(0, A->items[i].rarity, 4);
		all[0]++; all[rr]++;
		got[0] += A->items[i].earned; got[rr] += A->items[i].earned;
	}

	// what's earned, the rarities
	e = TabIn(0, 0, 0.6f); old = PushAlpha(e);
	UI_TextAt(x0, y0 + WP(8), THead(WP(26), COL_WHITE), va("%d / %d EARNED", A->earned, A->count));
	for (i = 0; i < 6; i++) {
		qwl_rect_t row = Rect(x0, y0 + WP(52) + i * WP(60), lw, WP(52));
		qbool sel = i == ach_cat, hot = UI_Hover() == HIT_ACAT0 + i;
		UI_GrowBegin(HIT_ACAT0 + i, row);   // under the pointer all of it grows a little
		if (sel) UI_Card(row, COL_ACCENT);
		else UI_Box(row, hot ? COL_ROW_HOT : COL_ROW);
		if (i && !sel) UI_Fill(Rect(row.x, row.y + WP(14), WP(3), row.h - WP(28)), RarityColor(i - 1, 255));
		UI_TextBox(Rect(row.x + WP(18), row.y, row.w, row.h), THead(WP(17), COL_WHITE), HA_LEFT, VA_MIDDLE, ach_cats[i]);
		UI_TextBox(Rect(row.x, row.y, row.w - WP(18), row.h), TS(F_DISPLAY, WP(14), 0.02f, sel ? COL_WHITE : COL_FG_2), HA_RIGHT, VA_MIDDLE, va("%d/%d", got[i], all[i]));
		UI_Region(HIT_ACAT0 + i, row);
		UI_GrowEnd();
	}
	PopAlpha(old);

	// the feats, two across: earned first, as the web lists them
	y += WP(42) + WP(18);
	{
		float cw = (gw - WP(14)) / 2, ch = WP(118);
		int pass;
		for (pass = 0; pass < 2; pass++) {
			if ((pass == 0 && ach_filter == 2) || (pass == 1 && ach_filter == 1)) continue;
			for (i = 0; i < A->count; i++) {
				if (A->items[i].earned != (pass == 0)) continue;
				if (ach_cat && A->items[i].rarity != ach_cat - 1) continue;
				Draw_FeatCard(Rect(gx + (k % 2) * (cw + WP(14)), y + (k / 2) * (ch + WP(12)), cw, ch), A->items[i].id, A->items[i].name, A->items[i].desc, A->items[i].rarity, A->items[i].earned, idx++);
				k++;
			}
		}
		if (!k) {
			qwl_text_t t = TLabel(WP(10), COL_FG_DIM);
			t.track = 0.25f;
			UI_Box(Rect(gx, y, gw, WP(90)), COL_ROW);
			UI_TextBox(Rect(gx, y, gw, WP(90)), t, HA_CENTER, VA_MIDDLE, ach_filter == 1 ? "NONE EARNED HERE YET" : "NOTHING HERE");
			k = 2;
			ch = WP(90) - WP(12);
		}
		y += ((k + 1) / 2) * (ch + WP(12));
	}
	// the filter last: open, it lies over the cards
	e = TabIn(0, 0, 0.6f); old = PushAlpha(e);
	UI_Dropdown(Rect(gx, y0, WP(240), WP(42)), HIT_AFILT, ach_filters, 3, ach_filter, prof_drop == PDROP_ACH_FILTER);
	PopAlpha(old);
	return max(y, y0 + WP(52) + 6 * WP(60));
}

// Whose profile is up: the pressed player's, else the signed-in one's.

// A rarity's chip, the filter.
qbool ProfAch_Click(int id, int was_open)
{
	if (id >= HIT_ACAT0 && id <= HIT_ACAT5) {
		if (ach_cat != id - HIT_ACAT0) { ach_cat = id - HIT_ACAT0; prof_tab_t0 = UI_Now(); }
		UI_Sound(QWL_SND_TICK);
	}
	else if (id == HIT_AFILT) { prof_drop = was_open == PDROP_ACH_FILTER ? PDROP_NONE : PDROP_ACH_FILTER; UI_Sound(QWL_SND_TICK); }
	else if (id > HIT_AFILT && id < HIT_AFILT_LAST) {
		if (ach_filter != id - HIT_AFILT - 1) { ach_filter = id - HIT_AFILT - 1; prof_tab_t0 = UI_Now(); }
		UI_Sound(QWL_SND_TICK);
	}
	else if (id == HIT_AFILT_LAST) { /* outside it: the page closed it */ }
	else return false;
	return true;
}

void ProfAch_Persist(qwl_persist_t *p)
{
	PERSIST(p, ach_cat);
	PERSIST(p, ach_filter);
}

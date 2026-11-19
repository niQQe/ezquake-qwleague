/*
QWLeague screen — PROFILE: ACHIEVEMENTS (qwl_page_profile.h).
*/

#include "qwl_page_profile.h"

static int ach_cat;      // 0 all, else 1 + a rarity
static int ach_filter;   // 0 all, 1 earned, 2 locked
TRANSIENT static qwl_glide_t ach_glide;   // the picked rarity's highlight, easing to it
TRANSIENT static double ach_t0 = -10;     // the feats' entrance: the tab's, or a rarity / filter picked (only they come in again)
TRANSIENT static qwl_achs_t ach_snap;   // theirs, a snapshot: kept between frames, refreshed only when it changes

// After Overwatch's: what's earned and the rarities down the left (each with
// its gem, the one picked filled), a filter (a dropdown, on the right), and the
// feats three across (under ALL, in their rarities, each section titled in its
// colour), each a card: its badge at its own size on the left, its name and
// what it takes centred on it, EARNED (a green pill) or LOCKED in its top
// right; an earned one washed in its rarity from behind the badge.

#define AC_COLS 3          // the feats this many across...
#define AC_GAP_X WP(14)    // ...this far apart, side by side...
#define AC_GAP_Y WP(12)    // ...and row to row
#define AC_WASH_A     0.09f   // an earned feat: its rarity's colour washing across the card from behind its emblem this strongly...
#define AC_WASH_LEN   0.7f    // ...fading out over this much of its width
#define AC_ART_PX     128.0f  // a feat's art: its pixels (the web's), never drawn bigger on screen...
#define AC_ART_FILL   0.78f   // ...else this much of the card's left square...
#define AC_ART_GLOW   0.3f    // ...earned: its rarity's light behind it this strong
#define AC_DESC_LINE  WP(17)  // what it takes: its lines this far apart...
#define AC_DESC_LINES 3       // ...this many at most...
#define AC_DESC_GAP   WP(14)  // ...this far under the name
#define AC_PILL_H     WP(22)  // EARNED: a green pill, this tall, in the card's top right corner...
#define AC_PILL_TOP   WP(12)  // ...this far under its top

#define AC_RARITIES 6   // the rail's rows: ALL, then the five rarities
static const char *const ach_cats[AC_RARITIES] = { "ALL", "COMMON", "RARE", "EPIC", "LEGENDARY", "MYTHIC" };
static const char *const ach_filters[3] = { "ALL", "EARNED", "LOCKED" };

// The i-th feat's (or rarity title's) entrance: with the tab, and again on its own when the list changes.
static float AchIn(int i)
{
	return Stagger(ViewClock(max(prof_tab_t0, ach_t0)), 2 + min(i, 20), 0.03f, 0.55f);
}

static void Draw_FeatCard(qwl_rect_t r, const char *id, const char *name, const char *desc, int rarity, qbool earned, int idx)
{
	color_t c = RarityColor(rarity, 255);
	float e = AchIn(idx), old = PushAlpha(e);
	qwl_rect_t em;
	r = ROffset(r, 0, WP(8) * (1 - e));
	UI_Box(r, COL_ROW);
	// earned: its rarity's colour, quietly, washed across the card from behind its emblem, fading out
	if (earned) UI_WashLeft(r, QWL_RADIUS_SOFT, c, AC_WASH_A, r.w * AC_WASH_LEN);
	em = Rect(r.x, r.y, r.h, r.h);   // its emblem's place: the card's left square
	if (UI_PicExists(va("ach/%s", id))) {
		// its art on the card itself, never past its own pixels (AC_ART_PX: it'd blur), earned with
		// its rarity's light behind it
		float sz = min(em.h * AC_ART_FILL, AC_ART_PX / qwl_ui.s);
		if (earned) UI_PicTint(RCentered(em, sz * 1.7f, sz * 1.7f), "glow-white", c, AC_ART_GLOW);
		UI_Pic(RCentered(em, sz, sz), va("ach/%s", id), 1.0f);
	}
	else UI_PicTint(RCentered(em, r.h * 0.3f, r.h * 0.3f), earned ? "icon-check" : "icon-lock", earned ? c : COL_FG_DIM, 1.0f);   // none drawn: a check or a lock
	{   // EARNED on a green pill in its top right corner (the card's mark), or a quiet LOCKED; its
		// name and what it takes, together centred on the emblem
		float x = em.x + em.w + WP(18), tw = r.x + r.w - x - WP(16), ic = AC_PILL_H * 0.5f, py, mw, ty, dh;
		qwl_text_t nt = THead(WP(15), COL_WHITE), st = TLabel(WP(9.5f), earned ? COL_WHITE : COL_FG_DIM), dt = TBody(WP(12), COL_FG_2);
		st.track = 0.2f;
		dh = desc && desc[0] ? UI_ParagraphHeight(dt, tw, AC_DESC_LINE, desc) : 0;
		dh = min(dh, AC_DESC_LINES * AC_DESC_LINE);
		ty = em.y + (em.h - (UI_CapHeight(nt) + (dh > 0 ? AC_DESC_GAP + dh - (AC_DESC_LINE - UI_CapHeight(dt)) : 0))) / 2;   // the name's cap line
		py = r.y + AC_PILL_TOP;
		mw = earned ? WP(10) + ic + WP(7) + UI_TextWidth(st, "EARNED") + WP(12) : ic + WP(7) + UI_TextWidth(st, "LOCKED");
		if (earned) {
			qwl_rect_t pill = Rect(x + tw - mw, py, mw, AC_PILL_H);
			UI_NineSliceTint(pill, AC_PILL_H / 2, "rr-white", COL_WIN_DEEP, 1.0f);
			UI_PicTint(Rect(pill.x + WP(10), pill.y + (pill.h - ic) / 2, ic, ic), "icon-check", COL_WHITE, 1.0f);
			UI_TextBox(Rect(pill.x + WP(10) + ic + WP(7), pill.y, mw, pill.h), st, HA_LEFT, VA_MIDDLE, "EARNED");
		}
		else {
			UI_PicTint(Rect(x + tw - mw, py + (AC_PILL_H - ic) / 2, ic, ic), "icon-lock", COL_FG_DIM, 1.0f);
			UI_TextBox(Rect(x + tw - mw + ic + WP(7), py, mw, AC_PILL_H), st, HA_LEFT, VA_MIDDLE, "LOCKED");
		}
		UI_TextFit(x, ty, nt, tw - mw - WP(12), name);
		if (dh > 0) {   // AC_DESC_LINES at most
			UI_ClipBegin(Rect(x, ty + UI_CapHeight(nt), tw, AC_DESC_GAP + dh));
			UI_Paragraph(x, ty + UI_CapHeight(nt) + AC_DESC_GAP, dt, tw, AC_DESC_LINE, desc);
			UI_ClipEnd();
		}
	}
	PopAlpha(old);
}

// What's earned of all there are: ALL's ([0]), then each rarity's.
typedef struct { int got[AC_RARITIES], all[AC_RARITIES]; } ach_counts_t;

// The feats' grid as it's laid down: its left and width, a card's size, the
// next row's top, the cards drawn so far (their entrances' order).
typedef struct { float gx, gw, cw, ch, y; int idx; } ach_grid_t;

static void Ach_Count(const qwl_achs_t *A, ach_counts_t *c)
{
	int i;
	memset(c, 0, sizeof(*c));
	for (i = 0; i < A->count; i++) {
		int rr = 1 + bound(0, A->items[i].rarity, 4);
		c->all[0]++;
		c->all[rr]++;
		c->got[0] += A->items[i].earned;
		c->got[rr] += A->items[i].earned;
	}
}

// The rail at rail's left (its width, from its top): the rows' grounds, the
// picked one's highlight easing over them, then what's on them.
static void Ach_Rail(qwl_rect_t rail, const ach_counts_t *c, float dt)
{
	int i;
	for (i = 0; i < AC_RARITIES; i++) {
		qwl_rect_t row = Rect(rail.x, rail.y + i * WP(60), rail.w, WP(52));
		UI_GrowBegin(HIT_ACAT0 + i, row);   // under the pointer all of it grows a little
		UI_Box(row, UI_Hover() == HIT_ACAT0 + i ? COL_ROW_HOT : COL_ROW);
		UI_GrowEnd();
	}
	Draw_PickedRow(&ach_glide, rail.x, rail.w, rail.y, ach_cat * WP(60), WP(52), HIT_ACAT0 + ach_cat, dt);
	for (i = 0; i < AC_RARITIES; i++) {
		qwl_rect_t row = Rect(rail.x, rail.y + i * WP(60), rail.w, WP(52));
		qbool sel = i == ach_cat;
		UI_GrowBegin(HIT_ACAT0 + i, row);
		// a rarity's gem before its name (ALL: every one's, faint); on the picked one, white
		UI_PicTint(Rect(row.x + WP(14), row.y + row.h / 2 - WP(9), WP(18), WP(18)), "diamond",
		           sel ? COL_WHITE : i ? RarityColor(i - 1, 255) : COL_FG_DIM, 1.0f);
		UI_TextBox(Rect(row.x + WP(42), row.y, row.w, row.h), THead(WP(17), COL_WHITE), HA_LEFT, VA_MIDDLE, ach_cats[i]);
		UI_TextBox(Rect(row.x, row.y, row.w - WP(18), row.h), TS(F_DISPLAY, WP(14), 0.02f, sel ? COL_WHITE : COL_FG_2), HA_RIGHT, VA_MIDDLE,
		           va("%d/%d", c->got[i], c->all[i]));
		UI_Region(HIT_ACAT0 + i, row);
		UI_GrowEnd();
	}
}

// Rarity g's feats on the grid, earned first, as the web lists them (the
// filter's half left out); under ALL, its title over its first. How many.
static int Ach_Tier(ach_grid_t *gr, const qwl_achs_t *A, const ach_counts_t *c, int g)
{
	int pass, i, k = 0;
	float old;
	for (pass = 0; pass < 2; pass++) {
		if ((pass == 0 && ach_filter == 2) || (pass == 1 && ach_filter == 1)) continue;
		for (i = 0; i < A->count; i++) {
			qwl_rect_t r;
			if (A->items[i].earned != (pass == 0) || bound(0, A->items[i].rarity, 4) != g) continue;
			if (!ach_cat && !k) {   // the rarity's title, in its colour, over its first
				old = PushAlpha(AchIn(gr->idx));
				Draw_SectionTitleTint(gr->gx, gr->y, gr->gw, SECTION_TITLE_H, ach_cats[1 + g], va("%d / %d", c->got[1 + g], c->all[1 + g]),
				                      RarityColor(g, 255));
				PopAlpha(old);
				gr->y += SECTION_TITLE_H + WP(6);
			}
			r = Rect(gr->gx + (k % AC_COLS) * (gr->cw + AC_GAP_X), gr->y + (k / AC_COLS) * (gr->ch + AC_GAP_Y), gr->cw, gr->ch);
			Draw_FeatCard(r, A->items[i].id, A->items[i].name, A->items[i].desc, A->items[i].rarity, A->items[i].earned, gr->idx++);
			k++;
		}
	}
	if (k) gr->y += ((k + AC_COLS - 1) / AC_COLS) * (gr->ch + AC_GAP_Y) + (ach_cat ? 0 : WP(22));
	return k;
}

// The feats, AC_COLS across from gr's top: under ALL in their rarities,
// common up to mythic, each under its title; else the picked one's. None:
// said so.
static void Ach_Grid(ach_grid_t *gr, const qwl_achs_t *A, const ach_counts_t *c)
{
	int g, g0 = ach_cat ? ach_cat - 1 : 0, g1 = ach_cat ? ach_cat - 1 : 4, shown = 0;
	for (g = g0; g <= g1; g++) shown += Ach_Tier(gr, A, c, g);
	if (!shown) {
		qwl_text_t t = TLabel(WP(10), COL_FG_DIM);
		t.track = 0.25f;
		UI_Box(Rect(gr->gx, gr->y, gr->gw, WP(90)), COL_ROW);
		UI_TextBox(Rect(gr->gx, gr->y, gr->gw, WP(90)), t, HA_CENTER, VA_MIDDLE, ach_filter == 1 ? "NONE EARNED HERE YET" : "NOTHING HERE");
		gr->y += WP(90) + WP(12);
	}
}

float ProfAch_Draw(float x0, float y0, float w, const char *who, float dt)
{
	qwl_achs_t *A = &ach_snap;
	float lw = w * 0.2f, gap = WP(36), old;
	ach_counts_t c;
	ach_grid_t gr;
	QWL_API_Achievements(who, A);
	if (A->state != QWL_LADDER_READY) {
		Draw_Fetch(Rect(x0, y0, w, FETCH_PANEL_H), A->state, "ACHIEVEMENTS", A->error);
		return y0 + FETCH_PANEL_H;
	}
	Ach_Count(A, &c);

	// what's earned, the rarities
	old = PushAlpha(TabIn(0, 0, 0.6f));
	UI_TextAt(x0, y0 + WP(8), THead(WP(26), COL_WHITE), va("%d / %d EARNED", A->earned, A->count));
	Ach_Rail(Rect(x0, y0 + WP(52), lw, 0), &c, dt);
	PopAlpha(old);

	gr.gx = x0 + lw + gap;
	gr.gw = w - lw - gap;
	gr.cw = (gr.gw - (AC_COLS - 1) * AC_GAP_X) / AC_COLS;
	gr.ch = WP(118);
	gr.y = y0 + WP(42) + WP(18);
	gr.idx = 0;
	Ach_Grid(&gr, A, &c);

	// the filter last: open, it lies over the cards
	old = PushAlpha(TabIn(0, 0, 0.6f));
	UI_Dropdown(Rect(gr.gx + gr.gw - WP(240), y0, WP(240), WP(42)), HIT_AFILT, ach_filters, 3, ach_filter, prof_drop == PDROP_ACH_FILTER);
	PopAlpha(old);
	return max(gr.y, y0 + WP(52) + AC_RARITIES * WP(60));
}

// A rarity's chip, the filter.
qbool ProfAch_Click(int id, int was_open)
{
	if (id >= HIT_ACAT0 && id <= HIT_ACAT5) {
		if (ach_cat != id - HIT_ACAT0) { ach_cat = id - HIT_ACAT0; ach_t0 = UI_Now(); }
		Sound_Play(QWL_SND_TICK);
	}
	else if (id == HIT_AFILT) { prof_drop = was_open == PDROP_ACH_FILTER ? PDROP_NONE : PDROP_ACH_FILTER; Sound_Play(QWL_SND_TICK); }
	else if (id > HIT_AFILT && id < HIT_AFILT_LAST) {
		if (ach_filter != id - HIT_AFILT - 1) { ach_filter = id - HIT_AFILT - 1; ach_t0 = UI_Now(); }
		Sound_Play(QWL_SND_TICK);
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

/*
QWLeague match — 7. the series over, after the victory: the progression (the
web's MatchMasteryScreen, MatchResultModal's "this match"). This match: your
tier's badge, your rating and how it moved, the way to the next tier; the
feats it unlocked (achievements, each a card in its rarity's colour); your
career's counts climbing by what it added.

Placeholders for now: the client isn't sent the match's rating change, its
feats (GET /session/:id/achievements) or its counts (the mastery families),
so a live match shows your rating as it stands and empty slots where the
rest goes; the mock's are made up.
*/

#include "qwl_match_internal.h"

#define PR_FADE_T    0.4f    // it coming in over the victory
#define PR_IN_T      0.35f   // each thing arriving takes this...
#define PR_TITLE_AT  0.1f    // ...the title from here...
#define PR_MATCH_AT  0.25f   // ...this match from here...
#define PR_FEATS_AT  0.45f   // ...the feats from here, one after another...
#define PR_FEAT_STEP 0.12f
#define PR_CAREER_AT 0.8f    // ...the career's counts from here, one after another...
#define PR_TILE_STEP 0.08f
#define PR_COUNT_T   1.0f    // ...counting up over this
#define PR_SLIDE     24      // (from this far down)
#define PR_W         980     // it all this wide
#define PR_TOP       0.16f   // its title this far down (of the height)
#define PR_PANEL_H   220     // this match's panel and the feats': this tall
#define PR_MATCH_W   360     // ...this match's this wide
#define PR_GAP       16
#define PR_TILE_H    92      // the career's tiles: this tall
#define PR_FEATS     3       // feat slots
#define PR_BAR_H     8       // the way to the next tier: a bar this thick
#define PR_HEX_SLOT  0x1d1f28
#define PR_RARE      1          // the feats' rarities (RarityHex: the web's FeatCard's)
#define PR_EPIC      2
#define PR_LEGEND    3

// A panel, its label over it.
static void Draw_PrPanel(qwl_rect_t r, const char *label)
{
	qwl_text_t k = TLabel(12, COL_FG_2);
	k.track = 0.3f;
	UI_Card(r, QWL_RGB(MATCH_HEX_PANEL, 255));
	UI_TextBox(Rect(r.x + 18, r.y + 12, r.w - 36, 16), k, HA_LEFT, VA_MIDDLE, label);
}

// This match: your tier's badge, your rating (the mock's: how it moved,
// counting up), the way to the next tier.
static void Draw_PrMatch(qwl_rect_t r, qbool mock, float t)
{
	qwl_me_t me = QWL_API_Me();
	int ti = TierFor(me.elo), next = ti - 1, delta = mock ? 18 : 0;   // (tiers[]: the highest first, Eternal's never reached)
	float count = ArriveIn(t, PR_MATCH_AT + 0.2f, PR_COUNT_T), k;
	int shown = me.elo - delta + (int)(delta * count + 0.5f);
	qwl_text_t nt = THead(40, COL_WHITE), lt = THead(16, QWL_RGB(tiers[ti].hex, 255)), dt = THead(22, COL_WIN), st = TLabel(11, COL_FG_2);
	qwl_rect_t badge = Rect(r.x + 18, r.y + 44, 96, 96), bar;
	float tx = badge.x + badge.w + 18;
	Draw_PrPanel(r, "THIS MATCH");
	Draw_TierBadge(badge, ti, false);
	UI_TextBox(Rect(tx, badge.y + 4, r.w, 20), lt, HA_LEFT, VA_MIDDLE, tiers[ti].label);
	UI_TextBox(Rect(tx, badge.y + 26, r.w, 44), nt, HA_LEFT, VA_MIDDLE, FmtThousands(shown));
	if (mock) UI_TextBox(Rect(tx, badge.y + 72, r.w, 24), dt, HA_LEFT, VA_MIDDLE, va("+%d", (int)(delta * count + 0.5f)));
	else {
		st.color = COL_FG_DIM;
		UI_TextBox(Rect(tx, badge.y + 72, r.w - tx + r.x - 18, 24), st, HA_LEFT, VA_MIDDLE, "RATING CHANGE: SOON");
	}
	bar = Rect(r.x + 18, r.y + r.h - 40, r.w - 36, PR_BAR_H);   // the way to the next tier
	k = next >= 1 ? Clamp01((float)(shown - tiers[ti].min) / (tiers[next].min - tiers[ti].min)) : 1;
	UI_Fill(bar, QWL_RGB(PR_HEX_SLOT, 255));
	UI_Fill(Rect(bar.x, bar.y, bar.w * k, bar.h), QWL_RGB(tiers[ti].hex, 255));
	st.color = COL_FG_2;
	UI_TextBox(Rect(bar.x, bar.y + 12, bar.w, 16), st, HA_LEFT, VA_MIDDLE,
	           next >= 1 ? va("%d TO %s", max(0, tiers[next].min - shown), tiers[next].label) : "THE TOP TIER");
}

// A feat (the web's FeatCard): its emblem in its rarity's colour, its name,
// what it took. Empty (a live match: they're not sent yet), a slot waiting.
static void Draw_PrFeat(qwl_rect_t r, int i, qbool mock, float e)
{
	static const struct { const char *name, *desc; int rarity; } feats[PR_FEATS] = {
		{ "QUAD RUNNER", "Three quads in one map", PR_RARE },
		{ "UNBROKEN", "Won a map without a death streak", PR_EPIC },
		{ "THE CLOSER", "Took the deciding map", PR_LEGEND },
	};
	qwl_text_t nt = THead(17, COL_WHITE), dt = TBody(12, COL_FG_2), qt = THead(34, COL_FG_DIM);
	qwl_rect_t em = Rect(r.x + (r.w - 64) / 2, r.y + 18, 64, 64);
	float o = PushAlpha(e);
	UI_Card(r, QWL_RGB(PR_HEX_SLOT, 255));
	if (mock) {
		color_t c = RarityColor(feats[i].rarity, 255);
		UI_BlendAdd();
		MatchFx_Light(em.x + em.w / 2, em.y + em.h / 2, em.w * 2.2f, em.h * 2.2f, "glow-white", RarityHex(feats[i].rarity), 0.35f * e);
		UI_BlendNormal();
		UI_PicTint(em, "diamond", c, 1.0f);
		UI_Fill(Rect(r.x, r.y + r.h - 3, r.w, 3), c);   // its rarity along its foot
		UI_TextBox(Rect(r.x + 8, em.y + em.h + 10, r.w - 16, 20), nt, HA_CENTER, VA_MIDDLE, feats[i].name);
		UI_TextBox(Rect(r.x + 8, em.y + em.h + 32, r.w - 16, 16), dt, HA_CENTER, VA_MIDDLE, feats[i].desc);
	}
	else {
		UI_PicTint(em, "diamond-ring", COL_FG_DIM, 0.6f);
		UI_TextBox(em, qt, HA_CENTER, VA_MIDDLE, "?");
		nt.color = COL_FG_DIM;
		UI_TextBox(Rect(r.x + 8, em.y + em.h + 10, r.w - 16, 20), nt, HA_CENTER, VA_MIDDLE, "FEATS: SOON");
	}
	PopAlpha(o);
}

// The career's counts, climbing by what this match added (the mock's; a live
// match: not sent yet).
static void Draw_PrTile(qwl_rect_t r, const char *label, int now, int added, qbool mock, float t, float at)
{
	float e = ArriveIn(t, at, PR_IN_T), count = ArriveIn(t, at + 0.15f, PR_COUNT_T), o = PushAlpha(e);
	qwl_text_t k = TLabel(11, COL_FG_2), n = THead(30, COL_WHITE), a = THead(15, COL_WIN);
	k.track = 0.3f;
	r.y += PR_SLIDE * (1 - e);
	UI_Card(r, QWL_RGB(MATCH_HEX_PANEL, 255));
	UI_TextBox(Rect(r.x + 16, r.y + 12, r.w - 32, 14), k, HA_LEFT, VA_MIDDLE, label);
	if (mock) {
		UI_TextBox(Rect(r.x + 16, r.y + 32, r.w - 32, 40), n, HA_LEFT, VA_MIDDLE, FmtThousands(now - added + (int)(added * count + 0.5f)));
		UI_TextBox(Rect(r.x + 16, r.y + 32, r.w - 32, 40), a, HA_RIGHT, VA_MIDDLE, va("+%s", FmtThousands((int)(added * count + 0.5f))));
	}
	else {
		n.color = COL_FG_DIM;
		UI_TextBox(Rect(r.x + 16, r.y + 32, r.w - 32, 40), n, HA_LEFT, VA_MIDDLE, "-");
	}
	PopAlpha(o);
}

void Progress_Draw(const qwl_result_t *r, float t)
{
	qbool mock = !r->real;
	float w = min((float)PR_W, CW - 80), x = (CW - w) / 2, y = CH * PR_TOP, o = PushAlpha(Clamp01(t / PR_FADE_T));
	float fw = (w - PR_MATCH_W - PR_GAP - (PR_FEATS - 1) * PR_GAP) / PR_FEATS, tw = (w - 3 * PR_GAP) / 4;
	int i, frags = 0, dmg = 0;
	for (i = 0; i < r->n_us; i++) if (r->p[i].me) { frags = max(0, r->p[i].stat[RC_FRAGS]); dmg = max(0, r->p[i].stat[RC_DMG]); }
	UI_Fill(Rect(0, 0, CW, CH), QWL_RGB(HEX_BLACK, 90));   // a shade more over the ground
	{   // the title
		float e = ArriveIn(t, PR_TITLE_AT, PR_IN_T), to = PushAlpha(e);
		qwl_text_t k = TLabel(13, COL_ACCENT), tt = THead(44, COL_WHITE);
		k.track = 0.35f;
		UI_TextBox(Rect(x, y - 36 + 10 * (1 - e), w, 18), k, HA_LEFT, VA_MIDDLE, va("%s  -  SERIES COMPLETE", r->mode));
		UI_TextBox(Rect(x, y - 16 + 10 * (1 - e), w, 52), tt, HA_LEFT, VA_MIDDLE, "PROGRESSION");
		PopAlpha(to);
	}
	y += 52;
	{   // this match
		float e = ArriveIn(t, PR_MATCH_AT, PR_IN_T), mo = PushAlpha(e);
		Draw_PrMatch(Rect(x, y + PR_SLIDE * (1 - e), PR_MATCH_W, PR_PANEL_H), mock, t);
		PopAlpha(mo);
	}
	for (i = 0; i < PR_FEATS; i++) {   // the feats
		float e = ArriveIn(t, PR_FEATS_AT + i * PR_FEAT_STEP, PR_IN_T);
		Draw_PrFeat(Rect(x + PR_MATCH_W + PR_GAP + i * (fw + PR_GAP), y + PR_SLIDE * (1 - e), fw, PR_PANEL_H), i, mock, e);
	}
	y += PR_PANEL_H + PR_GAP;
	Draw_PrTile(Rect(x, y, tw, PR_TILE_H), "MATCHES", 412, 1, mock, t, PR_CAREER_AT);   // the career's (the mock's numbers)
	Draw_PrTile(Rect(x + (tw + PR_GAP), y, tw, PR_TILE_H), "WINS", 238, Result_SeriesWon(r) ? 1 : 0, mock, t, PR_CAREER_AT + PR_TILE_STEP);
	Draw_PrTile(Rect(x + 2 * (tw + PR_GAP), y, tw, PR_TILE_H), "FRAGS", 18240 + frags, frags, mock, t, PR_CAREER_AT + 2 * PR_TILE_STEP);
	Draw_PrTile(Rect(x + 3 * (tw + PR_GAP), y, tw, PR_TILE_H), "DAMAGE", 2604100 + dmg, dmg, mock, t, PR_CAREER_AT + 3 * PR_TILE_STEP);
	{   // how to go on
		qwl_text_t h = TLabel(11, COL_FG_DIM);
		h.track = 0.3f;
		UI_TextBox(Rect(x, y + PR_TILE_H + 26, w, 16), h, HA_RIGHT, VA_MIDDLE, "ESC  -  CONTINUE");
	}
	PopAlpha(o);
}

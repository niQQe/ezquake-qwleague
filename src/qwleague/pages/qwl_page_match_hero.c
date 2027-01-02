/*
QWLeague screen — MATCH REPORT: the head, every tab's — the verdict, the
score and its play of the game's button (qwl_page_match.h).
*/

#include "qwl_page_match.h"
#include "qwl_match.h"

#define MR_HERO_H   WP(150)   // one band, scrolling away with the report
#define MR_SIDE_W   WP(220)   // a side's name beside the score, at most
#define MR_VERDICT_MIN 0.6f   // the verdict shrunk to fit beside the score this far at most (a long clan's WINS), then cut
#define MR_POTG_W   WP(200)   // PLAY OF THE GAME, at its right edge (over the mode's art)
#define MR_POTG_H   WP(38)
#define MR_HERO_ART_A 0.35f   // the mode's art on its right (PLAY's tile's, grey and still): this faint...
#define MR_HERO_ART_K 2.6f    // ...its box this many bands tall (the band shows a slice of it)
#define MR_HERO_POLY_W 0.45f  // each side's facets: from its edge this much of the band across...
#define MR_HERO_POLY_A 0.06f  // ...this strong at the edge (grey: subtle)...
#define MR_HERO_POLY_TILE WP(220)   // ...the pattern this wide, repeated (small facets)

// A side's series score: its colour, dimmed when the other side won — the
// red / blue pair's own tokens, a clan kit's light taken toward the ground.
static color_t Mr_ScoreColor(const qwl_matchrep_t *M, int t)
{
	qbool lost = M->winner_team == 3 - t;
	if (SideKitOf(M->clans, M->clan[0].topcolor, M->clan[1].topcolor, t) < 0) return t == 1 ? (lost ? COL_TEAM1_DIM : COL_TEAM1) : (lost ? COL_TEAM2_DIM : COL_TEAM2);
	return lost ? ColorMix(MrLight(M, t, 255), COL_BG, 0.45f) : MrLight(M, t, 255);
}

// The head: one band, full bleed (faint grey
// facets coming in from each edge; the mode's art from PLAY's tile on its
// right, large, grey, still and faint, as an empty ladder's) — the verdict
// big on the left over a line of what it was (yours: VICTORY or DEFEAT;
// someone else's: who won it); the sides and the series score in its middle.
// At its right its play of the game to watch, when it has one. Every tab's; it
// scrolls away with the report. Returns its foot.
float Draw_MrHero(float x0, float w, const qwl_matchrep_t *M, float y)
{
	int my_team = 0, i, tot = 0;
	float e = HeaderIn(0, 0, 0.8f), old = PushAlpha(e), mid = y + MR_HERO_H / 2;
	qwl_rect_t band = Rect(-qwl_ui.ox, y, CW, MR_HERO_H);
	qwl_text_t vt = TS(F_DISPLAY, WP(60), 0.02f, COL_WHITE), mt = TLabel(WP(10), COL_FG_2);
	const char *v, *what, *len = FmtSeriesLen(M->bestof, M->fixed);
	for (i = 0; i < M->player_count; i++) if (MrIsMe(&M->players[i])) my_team = M->players[i].team;
	for (i = 0; i < M->map_count; i++) tot += M->maps[i].duration;
	if (!M->winner_team) { v = "DRAW"; vt.color = COL_FG_2; }
	else if (my_team) { v = M->winner_team == my_team ? "VICTORY" : "DEFEAT"; vt.color = M->winner_team == my_team ? COL_WIN : COL_LOSS; }
	else { v = va("%s WINS", MrSideLabel(M, M->winner_team)); vt.color = MrLight(M, M->winner_team, 255); vt.px = WP(46); }
	what = va("%s%s%s%s   -   %s   -   %s%s", M->quick_play ? "QUICK PLAY " : "", UI_Upper(M->mode), len[0] ? "   -   " : "", len,
	          FmtClock(tot), FmtDate(M->received_at, "%b %d  %H:%M"), M->test_match ? "   -   TEST MATCH" : M->forfeit ? "   -   FORFEIT" : "");
	mt.track = 0.25f;

	// the ground: the sides' colours at the edges, the mode's art on the right
	UI_Fill(band, COL_BAND);
	UI_ClipBegin(band);
	for (i = 1; i <= 2; i++) {   // facets from each edge, grey and faint, fading out toward the middle
		float fw = CW * MR_HERO_POLY_W;
		Draw_FacetBand(Rect(i == 1 ? band.x : band.x + CW - fw, y, fw, MR_HERO_H), COL_FG_2, MR_HERO_POLY_A, i == 1 ? 1 : -1, MR_HERO_POLY_TILE);
	}
	{
		int mode = Match_ModeIndex(M->mode);
		float a = PushAlpha(MR_HERO_ART_A);
		if (mode >= 0) Match_DrawModeArt(Match_BaseOf(mode), band, Rect(x0 + w * 0.5f, y - MR_HERO_H * 0.55f, w * 0.5f, MR_HERO_H * MR_HERO_ART_K), 99, true);   // large: a slice of it
		PopAlpha(a);
	}
	UI_PicTint(Rect(band.x, y + MR_HERO_H - WP(50), CW, WP(50)), "ramp", COL_BG, 0.85f);   // its foot into the page
	UI_ClipEnd();

	// the sides and the series score in the middle (measured first: the verdict stops short of it)
	{
		qwl_score_look_t sl = { TS(F_DISPLAY, WP(54), 0, COL_WHITE), THead(WP(26), COL_FG_DIM), ":", 0, 0 };
		qwl_text_t tn = TName(WP(18), COL_WHITE);   // (a side's label: a duel's player as written)
		const char *n1, *n2;   // (MrSideLabel's buffers rotate: each side's taken once)
		float gap = WP(20), cap = UI_CapHeight(sl.fig), wa, wb, wc, w1, w2, tw, x, se = EaseOutQuint(HeaderIn(2, 0, 0.7f)), o;
		wa = UI_TextWidth(sl.fig, va("%d", M->score[0]));
		wb = UI_TextWidth(sl.fig, va("%d", M->score[1]));
		wc = UI_TextWidth(sl.sep, sl.mark);
		tn.track = 0.15f;
		n1 = MrSideLabel(M, 1);
		w1 = QwTextWidth(tn, n1);
		w1 = min(w1, MR_SIDE_W);
		n2 = MrSideLabel(M, 2);
		w2 = QwTextWidth(tn, n2);
		w2 = min(w2, MR_SIDE_W);
		tw = w1 + WP(22) + wa + gap + wc + gap + wb + WP(22) + w2;
		x = x0 + w / 2 - tw / 2;

		{   // the verdict on the left up to the score; what it was under it, on under the score (clear of its foot)
			float room = x - WP(40) - x0, vw = QwTextWidth(vt, v), vh, top, my, slide = WP(24) * (1 - EaseOutQuint(HeaderIn(1, 0, 0.8f)));
			if (vw > room) vt.px *= max(MR_VERDICT_MIN, room / vw);
			vh = UI_CapHeight(vt);
			top = mid - (vh + WP(16) + UI_CapHeight(mt)) / 2;
			my = max(top + vh + WP(16), mid + cap / 2 + WP(6));
			Draw_QwText(x0 - slide, top, vt, room, v);   // (X WINS: a clan's tag, QW text)
			UI_TextFit(x0 - slide, my, mt, w, what);
		}

		o = PushAlpha(se);
		tn.color = MrLight(M, 1, 255);
		Draw_QwText(x, mid - UI_CapHeight(tn) / 2, tn, MR_SIDE_W, n1);
		x += w1 + WP(22);
		sl.gap = gap + wc / 2;   // the score about the colon's middle, each figure gap clear of it
		Draw_SeriesScore(Rect(x + wa + gap + wc / 2, mid, 0, 0), M->score[0], M->score[1], Mr_ScoreColor(M, 1), Mr_ScoreColor(M, 2), &sl);
		x += wa + gap + wc + gap + wb + WP(22);
		tn.color = MrLight(M, 2, 255);
		Draw_QwText(x, mid - UI_CapHeight(tn) / 2, tn, MR_SIDE_W, n2);
		PopAlpha(o);
	}
	if (MrPotgThere()) {
		qwl_rect_t b = Rect(x0 + w - MR_POTG_W, mid - MR_POTG_H / 2, MR_POTG_W, MR_POTG_H);
		UI_Button(HIT_MRPOTG, b, BTN_PRIMARY, "PLAY OF THE GAME", 0);
	}
	PopAlpha(old);
	return y + MR_HERO_H;
}

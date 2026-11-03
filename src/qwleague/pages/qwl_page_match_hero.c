/*
QWLeague screen — MATCH REPORT: the head, every tab's — the verdict and the
score (qwl_page_match.h).
*/

#include "qwl_page_match.h"

#define MR_HERO_H   WP(150)   // one band, scrolling away with the report
#define MR_SIDE_W   WP(220)   // a side's name beside the score, at most

// A side's series score: its colour, dimmed when the other side won — the
// red / blue pair's own tokens, a clan kit's light taken toward the ground.
static color_t Mr_ScoreColor(const qwl_matchrep_t *M, int t)
{
	qbool lost = M->winner_team == 3 - t;
	if (MrKit(M, t) < 0) return t == 1 ? (lost ? COL_TEAM1_DIM : COL_TEAM1) : (lost ? COL_TEAM2_DIM : COL_TEAM2);
	return lost ? ColorMix(MrLight(M, t, 255), COL_BG, 0.45f) : MrLight(M, t, 255);
}

// The head, Overwatch's end-of-match way: one band, full bleed, on the first
// map's art (darkened, each side's colour coming in from its edge) — the
// verdict big on the left over a line of what it was (yours: VICTORY or
// DEFEAT; someone else's: who won it); the sides and the series score on the
// right. Every tab's; it scrolls away with the report. Returns its foot.
float Draw_MrHero(float x0, float w, const qwl_matchrep_t *M, float y)
{
	int my_team = 0, i, tot = 0;
	float e = HeaderIn(0, 0, 0.8f), old = PushAlpha(e), mid = y + MR_HERO_H / 2;
	qwl_rect_t band = Rect(-qwl_ui.ox, y, CW, MR_HERO_H);
	qwl_text_t vt = TS(F_DISPLAY, WP(60), 0.02f, COL_WHITE), mt = TLabel(WP(10), COL_FG_2);
	const char *v, *what;
	for (i = 0; i < M->player_count; i++) if (MrIsMe(&M->players[i])) my_team = M->players[i].team;
	for (i = 0; i < M->map_count; i++) tot += M->maps[i].duration;
	if (!M->winner_team) { v = "DRAW"; vt.color = COL_FG_2; }
	else if (my_team) { v = M->winner_team == my_team ? "VICTORY" : "DEFEAT"; vt.color = M->winner_team == my_team ? COL_WIN : COL_LOSS; }
	else { v = va("%s WINS", MrSideLabel(M, M->winner_team)); vt.color = MrLight(M, M->winner_team, 255); vt.px = WP(46); }
	what = va("%s%s   -   %s   -   %s%s", UI_Upper(M->mode), M->bestof > 1 ? va("   -   BEST OF %d", M->bestof) : "",
	          FmtClock(tot), FmtDate(M->received_at, "%b %d  %H:%M"), M->test_match ? "   -   TEST MATCH" : M->forfeit ? "   -   FORFEIT" : "");
	mt.track = 0.25f;

	// the ground: the first map's art, dark, the sides' colours at the edges
	UI_Fill(band, COL_BAND);
	UI_ClipBegin(band);
	if (M->map_count) {
		const char *pic = va("mapshot/%s", M->maps[0].map);   // (no art: the plain band, not the blank shot)
		float ah = CW / SHOT_ASPECT;
		if (UI_PicExists(pic)) UI_PicRoundedAt(band, Rect(band.x, mid - ah / 2, CW, ah), pic, 0, 0.45f);
	}
	UI_Fill(band, QWL_RGB(QWL_HEX_BAND, 140));   // ...dark enough to read on
	for (i = 1; i <= 2; i++) {
		float fw = CW * 0.42f;
		UI_PicTint(Rect(i == 1 ? band.x : band.x + CW - fw, y, fw, MR_HERO_H), i == 1 ? "flank-plate" : "flank-plate-r",
		           MrLight(M, i, 255), M->winner_team == i ? 0.42f : 0.28f);
	}
	UI_PicTint(Rect(band.x, y + MR_HERO_H - WP(50), CW, WP(50)), "ramp", COL_BG, 0.85f);   // its foot into the page
	UI_ClipEnd();

	// the verdict, and what it was under it
	{
		float vh = UI_CapHeight(vt), top = mid - (vh + WP(16) + UI_CapHeight(mt)) / 2, slide = WP(24) * (1 - EaseOutQuint(HeaderIn(1, 0, 0.8f)));
		UI_TextFit(x0 - slide, top, vt, w * 0.5f, v);
		UI_TextAt(x0 - slide, top + vh + WP(16), mt, what);
	}

	// the sides and the series score, on the right; the web over them
	{
		qwl_text_t st = TS(F_DISPLAY, WP(54), 0, COL_WHITE), tn = THead(WP(18), COL_WHITE), dash = THead(WP(26), COL_FG_DIM);
		char a[12], b[12];
		float gap = WP(20), cap = UI_CapHeight(st), wa, wb, wn, x = x0 + w, se = EaseOutQuint(HeaderIn(2, 0, 0.7f)), o = PushAlpha(se);
		snprintf(a, sizeof(a), "%d", M->score[0]);
		snprintf(b, sizeof(b), "%d", M->score[1]);
		wa = UI_TextWidth(st, a); wb = UI_TextWidth(st, b);
		tn.track = 0.15f;
		tn.color = MrLight(M, 2, 255);
		wn = UI_TextWidth(tn, MrSideLabel(M, 2));
		x -= min(wn, MR_SIDE_W);
		UI_TextFit(x, mid - UI_CapHeight(tn) / 2, tn, MR_SIDE_W, MrSideLabel(M, 2));
		x -= WP(22) + wb;
		st.color = Mr_ScoreColor(M, 2);
		UI_TextAt(x, mid - cap / 2, st, b);
		x -= gap;
		UI_TextAt(x - UI_TextWidth(dash, ":") / 2, mid - UI_CapHeight(dash) / 2, dash, ":");
		x -= gap + wa;
		st.color = Mr_ScoreColor(M, 1);
		UI_TextAt(x, mid - cap / 2, st, a);
		x -= WP(22);
		tn.color = MrLight(M, 1, 255);
		UI_TextBox(Rect(x - MR_SIDE_W, mid - WP(20), MR_SIDE_W, WP(40)), tn, HA_RIGHT, VA_MIDDLE, MrSideLabel(M, 1));
		PopAlpha(o);
		Draw_PanelLink(x0 + w, y + WP(20), "OPEN ON THE WEB", HIT_MRWEB);
	}
	PopAlpha(old);
	return y + MR_HERO_H;
}

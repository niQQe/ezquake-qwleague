/*
QWLeague screen — MATCH REPORT: the hero — the two lineups facing off, the scorebug strip,
the awards (qwl_page_match.h).
*/

#include "qwl_page_match.h"

static void Draw_MrLineup(qwl_rect_t r, const qwl_matchrep_t *M, int team, int dir, float e)
{
	const qwl_mr_player_t *pl[QWL_MR_PLAYERS];
	int n = 0, i;
	qbool won = M->winner_team == team;
	color_t light = QWL_RGB(mr_team_glow[team], 255);
	float cw, ch, gap, total, x, cy, slide = WP(70) * (1 - e) * dir;
	for (i = 0; i < M->player_count; i++) if (M->players[i].team == team) pl[n++] = &M->players[i];
	if (!n) return;
	cw = n == 1 ? WP(206) : n == 2 ? WP(164) : WP(118);
	ch = cw * 415.0f / 310.0f;
	gap = n > 2 ? WP(10) : WP(18);
	total = n * cw + (n - 1) * gap;
	x = r.x + r.w / 2 - total / 2 + slide;
	// the block (team name, cards, points) centred on the hero's middle
	cy = r.y + (r.h - ((M->team_mode ? WP(38) : 0) + ch + WP(12) + WP(20))) / 2 + (M->team_mode ? WP(38) : 0);
	{
		// the team's name (a duel: nothing, the card says it) and WINNER
		qwl_text_t tl = THead(WP(20), light);
		float o = PushAlpha(e);
		tl.track = 0.3f;
		if (M->team_mode) UI_TextBox(Rect(r.x + slide, cy - WP(38), r.w, 0), tl, HA_CENTER, VA_TOP, MrTeamLabel(M, team));
		if (won) {
			float bw = UI_TextWidth(TLabel(WP(9), 0), "WINNER") + WP(20) * 0.8f;
			UI_Badge(r.x + r.w / 2 - bw / 2 + slide, cy - (M->team_mode ? WP(66) : WP(34)), WP(20), "WINNER", COL_WIN, "rim-win-soft");
		}
		PopAlpha(o);
	}
	for (i = 0; i < n; i++) {
		const qwl_mr_player_t *p = pl[i];
		float ce = EaseOutQuint(Clamp01((HeaderIn(1, 0, 1.0f) - 0.08f * i) / 0.92f)), o = PushAlpha(ce);
		qwl_rect_t card = Rect(x + i * (cw + gap), cy + WP(16) * (1 - ce), cw, ch);
		qwl_card_t c = { p->username[0] ? p->username : p->name, p->avatar, p->cover, p->frame, false };
		if (p->username[0]) Seed_Player(p->username, p->avatar, p->cover, p->frame);
		UI_PicTint(RInset(card, -cw * 0.25f), "glow-white", light, won ? 0.22f : 0.10f);
		UI_ProfileCard(card, &c);
		if (won) UI_NineSliceTint(card, WP(12), "rim-white", COL_GOLD, 0.65f);
		else UI_NineSliceTint(card, WP(12), "rr-white", COL_BLACK, 0.28f);
		UI_Fill(Rect(card.x + WP(14), card.y + card.h - WP(3), card.w - WP(28), WP(3)), light);   // the team's colour along its foot
		if (MrIsMe(p)) {
			float bw = UI_TextWidth(TLabel(WP(8), 0), "YOU") + WP(18) * 0.8f;
			UI_Badge(card.x + card.w / 2 - bw / 2, card.y - WP(10), WP(18), "YOU", COL_ACCENT_HOT, "rim-accent");
		}
		if (p->elo_before && p->elo_after) UI_DeltaPill(card.x + card.w / 2, card.y + card.h + WP(12), p->elo_after - p->elo_before, WP(12));
		if (p->username[0]) {
			int slot = MrName(p->username);
			if (UI_Hover() == HIT_MRNAME0 + slot) UI_NineSlice(card, WP(12), "rim-accent", 0.9f);
			UI_Region(HIT_MRNAME0 + slot, card);
		}
		PopAlpha(o);
	}
}

// A few cells of a flank's honeycomb lighting up and dying away, each on its
// own slow beat. The grid is the baked one's (qwl_assets.py flank_hex: flat-top
// hexes of radius 30 in a 1024 picture), scaled into fr; `left` false = mirrored.
static void Draw_MrHexLights(qwl_rect_t fr, qbool left, color_t c, int seed)
{
	const float img = 1024, r = 30, dx = 1.5f * r, dy = 1.7320508f * r, cell = 128 * (r * 0.9f) / (128 * 0.30f);
	float sx = fr.w / img, sy = fr.h / img;
	int k;
	for (k = 0; k < 14; k++) {
		int col = (int)(Hash01(seed * 97 + k * 3) * 12), row = 2 + (int)(Hash01(seed * 97 + k * 3 + 1) * 15);
		float phase = Hash01(seed * 97 + k * 3 + 2) * 6.2832f, beat = 0.5f + 0.5f * Hash01(seed * 31 + k);
		float s = (float)sin(curtime * beat + phase), a = s > 0 ? s * s * s * s : 0;
		float x = col * dx, y = row * dy + (col % 2 ? dy / 2 : 0);
		if (a < 0.02f) continue;
		if (!left) x = img - x;
		UI_PicTint(Rect(fr.x + (x - cell / 2) * sx, fr.y + (y - cell / 2) * sy, cell * sx, cell * sy), "hex-cell", c, 0.55f * a);
	}
}

// The versus screen, pinned at the top: the key art full bleed, each half
// washed in its team's colour, a blade of light between them; the lineups
// facing off; the verdict and the score in the middle. `pos` is how far the
// page is scrolled: the band gives up that much height down to the
// scorebug, the lineups and verdict drift up and fade, the score shrinks
// into the bug between the team names, the back link rides along.
void Draw_MrHero(float x0, float w, const qwl_matchrep_t *M, float pos)
{
	int my_team = 0, i;
	float hf = MR_HERO_H, h = bound(MR_BUG_H, hf - pos, hf), c = (hf - h) / (hf - MR_BUG_H), cs = c * c * (3 - 2 * c);
	float e = HeaderIn(0, 0, 0.8f), old = PushAlpha(e), cx = x0 + w / 2, top = BAR_H, drift = (hf - h) * 0.8f;
	float stage = Clamp01(1 - c * 1.4f);   // the lineups, leaving
	qwl_rect_t band = Rect(-qwl_ui.ox, top, CW, h), r = Rect(x0, top + WP(48) - drift, w, WP(450));
	for (i = 0; i < M->player_count; i++) if (MrIsMe(&M->players[i])) my_team = M->players[i].team;

	UI_Region(HIT_MRBAND, band);   // first: everything drawn on the band wins over it

	// the stage: graphite, and each team's flank behind its lineup: its colour
	// strongest at the screen's edge and fading out toward the score, under a
	// honeycomb that thins and breaks up as it goes, a few cells lighting up
	// and dying away. The middle stays dark for the score. Laid out for the full band and
	// cropped as it closes: the stage stays, the window shuts.
	{
		float fw = (cx + qwl_ui.ox - WP(120)) / 0.96f, fy = top - drift * 0.3f;   // faded out 0.96 across (qwl_assets.py flank_edge): short of the score
		UI_Fill(band, COL_BAND);
		UI_ClipBegin(band);
		UI_PicTint(Rect(cx - CW * 0.5f, top - hf * 0.35f - drift * 0.4f, CW, hf * 1.4f), "glow-white", COL_BORDER_STRONG, 0.75f);
		for (i = 1; i <= 2; i++) {
			qbool won = M->winner_team == i;
			color_t glow = QWL_RGB(mr_team_glow[i], 255);
			qwl_rect_t fr = Rect(i == 1 ? -qwl_ui.ox : CW - qwl_ui.ox - fw, fy, fw, hf);
			UI_PicTint(fr, i == 1 ? "flank-plate" : "flank-plate-r", glow, won ? 0.62f : 0.48f);
			UI_PicTint(fr, i == 1 ? "flank-hex" : "flank-hex-r", glow, won ? 0.80f : 0.62f);
			Draw_MrHexLights(fr, i == 1, glow, i);
		}
		// open, the foot melts into the page; docked, it's a hard edge
		UI_PicTint(Rect(-qwl_ui.ox, top + h - WP(120), CW, WP(120)), "ramp", COL_BG, 1.0f - cs * 0.85f);
		UI_ClipEnd();
		UI_Fill(Rect(-qwl_ui.ox, top, CW, 1), COL_RULE);
		if (cs > 0) {
			UI_Fill(Rect(-qwl_ui.ox, top + h - 1, CW, 1), QWL_RGB(0xffffff, (int)(22 * cs)));
			UI_Pic(Rect(-qwl_ui.ox, top + h, CW, WP(36)), "shade-top", 0.9f * cs);   // the report passes under it
		}
	}

	// the lineups, each from its own edge, leaving upward
	if (stage > 0) {
		float o = PushAlpha(stage);
		qwl_ui.inert = stage < 0.35f;   // fading out: not to be pressed through
		Draw_MrLineup(Rect(r.x, r.y, r.w / 2 - WP(170), r.h), M, 1, -1, HeaderIn(1, 0, 0.9f));
		Draw_MrLineup(Rect(cx + WP(170), r.y, r.w / 2 - WP(170), r.h), M, 2, 1, HeaderIn(1, 0, 0.9f));
		qwl_ui.inert = false;
		PopAlpha(o);
	}

	// the middle: verdict, badges, the score in the two colours
	{
		qwl_text_t vt = THead(WP(30), COL_WHITE), sub = TLabel(WP(9), COL_FG_DIM);
		float block = WP(54) + WP(42) + UI_CapHeight(TS(F_DISPLAY, WP(112), 0, 0)) + WP(26) + UI_CapHeight(sub);
		float y = r.y + (r.h - block) / 2, stamp = EaseOutQuint(Clamp01((HeaderIn(2, 0, 1.0f)) / 1.0f));
		float verdict = Clamp01(1 - c * 2.2f), o;
		vt.track = 0.5f;
		sub.track = 0.3f;
		o = PushAlpha(verdict);
		if (my_team) {
			qbool won = M->winner_team == my_team;
			color_t vc = won ? COL_WIN : M->winner_team ? COL_LOSS : COL_FG_2;
			float o2 = PushAlpha(stamp);
			vt.color = vc;
			UI_PicTint(Rect(cx - WP(220), y - WP(40), WP(440), WP(110)), "glow-white", vc, 0.22f + 0.3f * (1 - stamp));
			UI_TextBox(Rect(cx - WP(200), y - WP(12) * (1 - stamp), WP(400), 0), vt, HA_CENTER, VA_TOP, won ? "VICTORY" : M->winner_team ? "DEFEAT" : "DRAW");
			PopAlpha(o2);
		}
		else UI_TextBox(Rect(cx - WP(200), y, WP(400), 0), TLabel(WP(10), COL_FG_2), HA_CENTER, VA_TOP, "FINAL");
		y += WP(54);
		{
			const char *b[3];
			int nb = 0;
			float tw = 0, x;
			qwl_text_t bt = TLabel(WP(9), 0);
			b[nb++] = M->mode;
			if (M->bestof > 1) b[nb++] = va("BEST OF %d", M->bestof);
			if (M->test_match) b[nb++] = "TEST MATCH";
			else if (M->forfeit) b[nb++] = "FORFEIT";
			bt.track = 0.2f;
			for (i = 0; i < nb; i++) tw += UI_TextWidth(bt, b[i]) + WP(20) * 0.8f + (i ? WP(6) : 0);
			x = cx - tw / 2;
			for (i = 0; i < nb; i++) x += UI_Badge(x, y, WP(20), b[i], i == 1 ? COL_ACCENT : COL_FG_2, i == 1 ? "rim-accent" : "rim-dim") + WP(6);
			y += WP(42);
		}
		PopAlpha(o);
		{
			// the score: stamped big in the middle, then shrinking into the
			// scorebug between the two team names as the band closes
			float full = WP(112), px = full + (WP(40) - full) * c;
			qwl_text_t st = TS(F_DISPLAY, px, 0.0f, COL_WHITE);
			char a[12], bb[12];
			float cap = UI_CapHeight(st), gapc = WP(30) * px / full, se = HeaderIn(3, 0, 0.7f), o3 = PushAlpha(se);
			// its middle goes with the band, from where it's stamped open to the
			// bug's middle docked: in step with the height, so it never runs ahead
			float capf = UI_CapHeight(TS(F_DISPLAY, full, 0, 0)), open = y + capf / 2;
			float sy = open + (MR_DOCK_CY - open) * c - cap / 2, dz = WP(18) * px / full;
			snprintf(a, sizeof(a), "%d", M->score[0]);
			snprintf(bb, sizeof(bb), "%d", M->score[1]);
			// each figure in its team's light; the loser's dimmer
			st.color = M->winner_team == 2 ? COL_TEAM1_DIM : COL_TEAM1;
			UI_PicTint(Rect(cx - gapc - UI_TextWidth(st, a) - WP(40), sy - WP(30) * px / full, UI_TextWidth(st, a) + WP(80), cap + WP(60) * px / full), "glow-white", QWL_RGB(mr_team_glow[1], 255), 0.25f);
			UI_TextAt(cx - gapc - UI_TextWidth(st, a), sy, st, a);
			st.color = M->winner_team == 1 ? COL_TEAM2_DIM : COL_TEAM2;
			UI_PicTint(Rect(cx + gapc - WP(40), sy - WP(30) * px / full, UI_TextWidth(st, bb) + WP(80), cap + WP(60) * px / full), "glow-white", QWL_RGB(mr_team_glow[2], 255), 0.25f);
			UI_TextAt(cx + gapc, sy, st, bb);
			UI_PicTint(Rect(cx - dz / 2, sy + cap * 0.30f - dz / 2, dz, dz), "diamond", COL_WHITE, 1.0f);
			UI_PicTint(Rect(cx - dz / 2, sy + cap * 0.70f - dz / 2, dz, dz), "diamond", COL_WHITE, 1.0f);
			// docked: the sides named either side of it
			if (c > 0.7f) {
				float k = (c - 0.7f) / 0.3f, o4 = PushAlpha(k), span = WP(26) + WP(10) * (1 - k);
				qwl_text_t tn = THead(WP(17), QWL_RGB(mr_team_glow[1], 255));
				tn.track = 0.2f;
				UI_TextBox(Rect(cx - gapc - UI_TextWidth(st, a) - span - WP(300), MR_DOCK_CY - WP(20), WP(300), WP(40)), tn, HA_RIGHT, VA_MIDDLE, MrTeamLabel(M, 1));
				tn.color = QWL_RGB(mr_team_glow[2], 255);
				UI_TextBox(Rect(cx + gapc + UI_TextWidth(st, bb) + span, MR_DOCK_CY - WP(20), WP(300), WP(40)), tn, HA_LEFT, VA_MIDDLE, MrTeamLabel(M, 2));
				PopAlpha(o4);
			}
			PopAlpha(o3);
			y += UI_CapHeight(TS(F_DISPLAY, full, 0, 0)) + WP(26);
		}
		o = PushAlpha(verdict);
		{
			int tot = 0;
			for (i = 0; i < M->map_count; i++) tot += M->maps[i].duration;
			UI_TextBox(Rect(cx - WP(200), y, WP(400), 0), sub, HA_CENTER, VA_TOP, va("%d %s  -  %s PLAYED", M->map_count, M->map_count == 1 ? "MAP" : "MAPS", FmtClock(tot)));
		}
		PopAlpha(o);
	}

	// back, and what this is: across the top of the band, centred in the bug once docked
	{
		float by = top + WP(16) + (MR_DOCK_CY - WP(15) - top - WP(16)) * cs;
		qwl_text_t mt = TLabel(WP(9), COL_FG_DIM);
		const char *meta = va("MATCH #%d   -   %s", M->id, FmtDate(M->received_at, "%b %d, %Y  %H:%M"));
		float lw = UI_TextWidth(TLabel(WP(10), 0), "OPEN ON THE WEB") + WP(44);
		mt.track = 0.3f;
		UI_BackLink(HIT_MRBACK, x0, by, WP(30), va("BACK TO %s", mr_return == TAB_PROFILE && prof_user[0] ? prof_user : qwl_tab_name[mr_return]));
		Draw_PanelLink(x0 + w, by + WP(11), "OPEN ON THE WEB", HIT_MRWEB);
		{
			float o5 = PushAlpha(Clamp01(1 - c * 2.5f));   // gone before the score rises into its row
			UI_TextBox(Rect(x0, by + WP(11), w - lw - WP(16), 0), mt, HA_RIGHT, VA_TOP, meta);
			PopAlpha(o5);
		}
	}
	PopAlpha(old);
}

// Series figures, and the player of the match on a gold card.
float Draw_MrStrip(float x0, float y, float w, const qwl_matchrep_t *M)
{
	qwl_rect_t r = Rect(x0, y, w, WP(104));
	float e = HeaderIn(2, 0.0f, 0.7f), old = PushAlpha(e), x = r.x + WP(28);
	int i, frags = 0, dur = 0;
	struct { const char *l; char v[16]; } f[4];
	for (i = 0; i < M->map_count; i++) { frags += M->maps[i].t1 + M->maps[i].t2; dur += M->maps[i].duration; }
	f[0].l = "SERIES"; snprintf(f[0].v, 16, M->bestof > 1 ? "BO%d" : "SINGLE", M->bestof);
	f[1].l = "TOTAL FRAGS"; snprintf(f[1].v, 16, "%d", frags);
	f[2].l = "MAPS"; snprintf(f[2].v, 16, "%d", M->map_count);
	f[3].l = "PLAYED"; snprintf(f[3].v, 16, "%s", FmtClock(dur));
	r = ROffset(r, 0, WP(12) * (1 - e));
	UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
	UI_NineSlice(r, WP(12), "rim-border", 0.8f);
	for (i = 0; i < 4; i++) {
		qwl_text_t l = TLabel(WP(8.5f), COL_FG_DIM), v = THead(WP(30), COL_WHITE);
		l.track = 0.35f;
		if (i) { UI_Fill(Rect(x - WP(24), r.y + WP(28), 1, WP(48)), COL_RULE_STRONG); }
		UI_TextAt(x, r.y + WP(28), l, f[i].l);
		UI_TextAt(x, r.y + WP(48), v, f[i].v);
		x += max(WP(90), UI_TextWidth(v, f[i].v)) + WP(48);
	}
	PopAlpha(old);
	return r.y + r.h;
}


// The player of the match (the web's AwardPanel): their profile card, the
// award as a gold headline over their name, their rating and its tier, and the
// case for them in eight figures — the ones they led the lobby in, in gold.
// The runners-up stand beside it (AwardMentions).
float Draw_MrAward(float x0, float y, float w, const qwl_matchrep_t *M)
{
	const float mw = M->potm_count > 1 ? WP(288) : 0, gap = mw ? WP(14) : 0;
	qwl_rect_t r = Rect(x0, y, w - mw - gap, WP(296)), card;
	float e = HeaderIn(3, 0, 0.7f), old = PushAlpha(e), x, rx;
	color_t gold = COL_GOLD;
	int i;
	struct { const char *l; char v[16]; int lead; } f[8];
	const char *who = M->potm[0].username[0] ? M->potm[0].username : M->potm[0].name;
	r = ROffset(r, 0, WP(12) * (1 - e));

	// the plate: warm dark, a gold edge, MVP written large and faint
	UI_NineSlice(r, WP(14), "rr-surface-grad", 1.0f);
	UI_ClipBegin(RInset(r, 1));
	UI_PicTint(Rect(r.x - r.w * 0.15f, r.y - r.h * 0.9f, r.w * 0.7f, r.h * 2.6f), "glow-white", gold, 0.10f);
	UI_PicTint(Rect(r.x + r.w * 0.5f, r.y + r.h * 0.2f, r.w * 0.7f, r.h * 1.4f), "glow-white", gold, 0.07f);
	UI_TextBox(Rect(r.x, r.y + r.h - WP(118), r.w - WP(6), 0), THead(WP(150), QWL_RGB(QWL_HEX_GOLD_WEB, 16)), HA_RIGHT, VA_TOP, "MVP");
	UI_ClipEnd();
	UI_NineSliceTint(r, WP(14), "rim-white", gold, 0.55f);

	// their card
	card = Rect(r.x + WP(32), r.y + (r.h - WP(214)) / 2, WP(160), WP(214));
	{
		qwl_card_t c = { who, M->potm[0].avatar, M->potm[0].cover, M->potm[0].frame, false };
		UI_ProfileCard(card, &c);
		if (M->potm[0].username[0]) {
			int slot = MrName(M->potm[0].username);
			if (UI_Hover() == HIT_MRNAME0 + slot) UI_NineSlice(card, WP(12), "rim-accent", 0.9f);
			UI_Region(HIT_MRNAME0 + slot, card);
		}
	}
	x = card.x + card.w + WP(28);
	rx = r.x + r.w - WP(32);

	// the award, the name; the rating on the right
	{
		qwl_text_t h = THead(WP(14), gold), n = THead(WP(54), COL_WHITE);
		float hw;
		h.track = 0.42f;
		hw = UI_TextAt(x, r.y + WP(30), h, "PLAYER OF THE MATCH");
		UI_Ring(x + hw + WP(14), r.y + WP(30) + UI_CapHeight(h) / 2, WP(6.5f), 1, COL_FG_FAINT);
		UI_TextBox(Rect(x + hw + WP(8), r.y + WP(30) + UI_CapHeight(h) / 2 - WP(6), WP(12), WP(12)), TS(F_DISPLAY, WP(8), 0, COL_FG_FAINT), HA_CENTER, VA_MIDDLE, "i");
		Draw_MrName(x, r.y + WP(66), n, UI_Upper(who), M->potm[0].username, rx - x - WP(150), false);
	}
	if (M->potm[0].rating >= 0) {
		color_t qc = UI_QwlrColor(M->potm[0].rating);
		qwl_text_t k = TLabel(WP(7), COL_FG_FAINT), v = TS(F_DISPLAY, WP(38), 0.02f, qc), t = TLabel(WP(8.5f), qc);
		k.track = 0.25f; t.track = 0.22f;
		UI_TextBox(Rect(x, r.y + WP(46), rx - x, 0), k, HA_RIGHT, VA_TOP, "QWL RATING");
		UI_TextBox(Rect(x, r.y + WP(62), rx - x, 0), v, HA_RIGHT, VA_TOP, va("%.2f", M->potm[0].rating));
		UI_TextBox(Rect(x, r.y + WP(62) + UI_CapHeight(v) + WP(9), rx - x, 0), t, HA_RIGHT, VA_TOP, UI_QwlrTier(M->potm[0].rating));
	}

	// the case for them: two rows of four
	f[0].l = "FRAGS";        snprintf(f[0].v, 16, "%d", M->potm[0].frags); f[0].lead = M->potm[0].leads & QWL_LEAD_FRAGS;
	f[1].l = "DEATHS";       snprintf(f[1].v, 16, "%d", M->potm[0].deaths); f[1].lead = 0;
	f[2].l = "K/D";          snprintf(f[2].v, 16, "%.2f", M->potm[0].deaths ? M->potm[0].frags / (float)M->potm[0].deaths : (float)M->potm[0].frags); f[2].lead = M->potm[0].leads & QWL_LEAD_KD;
	f[3].l = "EFFICIENCY";   snprintf(f[3].v, 16, "%d%%", (int)(M->potm[0].eff * 100 + 0.5f)); f[3].lead = M->potm[0].leads & QWL_LEAD_EFF;
	f[4].l = "DAMAGE";       snprintf(f[4].v, 16, "%s", M->potm[0].damage >= 1000 ? va("%.1fk", M->potm[0].damage / 1000.0f) : va("%d", M->potm[0].damage)); f[4].lead = M->potm[0].leads & QWL_LEAD_DMG;
	f[5].l = "LG ACCURACY";  snprintf(f[5].v, 16, "%d%%", (int)(max(0, M->potm[0].lg) * 100 + 0.5f)); f[5].lead = M->potm[0].leads & QWL_LEAD_LG;
	f[6].l = "ROCKET KILLS"; snprintf(f[6].v, 16, "%d", M->potm[0].rl_kills); f[6].lead = M->potm[0].leads & QWL_LEAD_RL;
	f[7].l = "RED ARMORS";   snprintf(f[7].v, 16, "%d", M->potm[0].ra); f[7].lead = M->potm[0].leads & QWL_LEAD_RA;
	for (i = 0; i < 8; i++) {
		qwl_rect_t t = RCell(Rect(x, r.y + WP(146), rx - x, 2 * WP(56) + WP(8)), 4, 2, WP(8), i);
		float te = HeaderIn(4 + i, 0.04f, 0.5f), o2 = PushAlpha(te);
		qwl_text_t l = TLabel(WP(7), f[i].lead ? gold : COL_FG_FAINT), v = THead(WP(21), COL_WHITE);
		l.track = 0.2f;
		t = ROffset(t, 0, WP(6) * (1 - te));
		UI_NineSlice(t, WP(6), "rr-surface-2", 0.95f);
		if (f[i].lead) UI_NineSliceTint(t, WP(6), "rim-white", gold, 0.55f);
		else UI_NineSlice(t, WP(6), "rim-border", 0.7f);
		UI_TextAt(t.x + WP(10), t.y + WP(11), l, f[i].l);
		if (f[i].lead) UI_PicTint(Rect(t.x + t.w - WP(19), t.y + WP(8), WP(10), WP(10)), "icon-star", gold, 1.0f);
		UI_TextAt(t.x + WP(10), t.y + WP(27), v, f[i].v);
		PopAlpha(o2);
	}
	if (M->potm[0].leads) {
		qwl_text_t l = TLabel(WP(6.5f), COL_FG_FAINT);
		l.track = 0.22f;
		UI_PicTint(Rect(x, r.y + WP(270), WP(9), WP(9)), "icon-star", gold, 1.0f);
		UI_TextAt(x + WP(13), r.y + WP(272), l, "BEST IN THE LOBBY");
	}

	// honourable mentions
	if (mw) {
		float mx = r.x + r.w + gap, my = r.y, ch = (r.h - WP(22) - (M->potm_count - 2) * WP(8)) / max(1, M->potm_count - 1);
		qwl_text_t k = TLabel(WP(7.5f), COL_FG_DIM);
		k.track = 0.3f;
		ch = min(ch, WP(86));
		UI_TextAt(mx, my, k, "HONOURABLE MENTIONS");
		my += WP(22);
		for (i = 1; i < M->potm_count; i++) {
			qwl_rect_t c = Rect(mx, my + (i - 1) * (ch + WP(8)), mw, ch);
			const char *nm = M->potm[i].username[0] ? M->potm[i].username : M->potm[i].name;
			float ce = HeaderIn(5 + i, 0.06f, 0.6f), o2 = PushAlpha(ce), cy = c.y + c.h / 2;
			qwl_text_t rk = THead(WP(14), COL_ACCENT), nt = THead(WP(14), COL_WHITE), sub = TS(F_BODY, WP(10), 0, COL_FG_DIM);
			float nx;
			c = ROffset(c, WP(10) * (1 - ce), 0);
			UI_NineSlice(c, WP(10), "rr-surface-grad", 1.0f);
			UI_NineSlice(c, WP(10), "rim-border", 0.9f);
			UI_Portrait(Rect(c.x + WP(14), cy - WP(20), WP(40), WP(40)), M->potm[i].avatar, M->potm[i].frame, COL_BORDER_STRONG, 0);
			nx = c.x + WP(66);
			nx += UI_TextAt(nx, cy - WP(14), rk, va("#%d", i + 1)) + WP(7);
			Draw_MrName(nx, cy - WP(14), nt, nm, M->potm[i].username, c.x + c.w - nx - WP(64), false);
			UI_TextAt(c.x + WP(66), cy + WP(6), sub, va("%d frags  -  %d%%  -  %s dmg", M->potm[i].frags, (int)(M->potm[i].eff * 100 + 0.5f),
			                                         M->potm[i].damage >= 1000 ? va("%.1fk", M->potm[i].damage / 1000.0f) : va("%d", M->potm[i].damage)));
			if (M->potm[i].rating >= 0) {
				qwl_text_t v = TS(F_DISPLAY, WP(18), 0.02f, UI_QwlrColor(M->potm[i].rating));
				UI_TextBox(Rect(c.x, cy - UI_CapHeight(v) / 2, c.w - WP(16), 0), v, HA_RIGHT, VA_TOP, va("%.2f", M->potm[i].rating));
			}
			PopAlpha(o2);
		}
	}
	PopAlpha(old);
	return r.y + r.h;
}

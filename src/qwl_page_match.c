/*
QWLeague screen — MATCH REPORT: versus hero, awards, maps and scoreboards.
*/

#include "qwl_menu.h"

enum {
	HIT_MRNAME0 = QWL_HITS_MATCH, HIT_MRNAME_LAST = HIT_MRNAME0 + 63,   // pressable names
	HIT_MRROW0, HIT_MRROW_LAST = HIT_MRROW0 + 63,                     // scoreboard rows (hover)
	HIT_MRWATCH0, HIT_MRWATCH4 = HIT_MRWATCH0 + 4, HIT_MRHUB0, HIT_MRHUB4 = HIT_MRHUB0 + 4,
	HIT_MRBACK, HIT_MRWEB,
	HIT_MRBAND                                                        // the pinned hero: swallows what's under it
};

// The hero is a stage pinned under the top bar: full height at the top of
// the report, it gives up height as the page scrolls until only the
// scorebug is left, docked, and the report slides on under it.
#define MR_HERO_H   WP(500)
#define MR_BUG_H    WP(86)
#define MR_DOCK_CY  ((PLAY_FOOT + BAR_H + MR_BUG_H) / 2)   // docked: the middle of what shows under the PLAY tab

static int        mr_id = 0;
static qwl_tab_t  mr_return = TAB_PROFILE;
static qwl_scroll_t mr_scroll;
static char       mr_names[MR_NAMES][40];     // pressable names -> who
static qwl_clip_t mr_watch[QWL_MR_MAPS];      // a map's demo, as a clip
static char       mr_hub[QWL_MR_MAPS][200];

static const unsigned team_glow[3] = { 0x8a8f9a, 0xe0342a, 0x4b5cff };   // light per team (1 red, 2 blue)
static const unsigned team_chip[3] = { 0x45454f, 0x600000, 0x363692 };   // the scoreboard's swatches

void MatchReport_Open(int id)
{
	if (id <= 0) return;
	mr_id = id;
	UI_ScrollReset(&mr_scroll);
	if (tab != TAB_MATCH) mr_return = tab;
	if (tab == TAB_MATCH) { page_prev = TAB_MATCH; page_t0 = curtime; }
	else Page_Go(TAB_MATCH);
	S_LocalSound("misc/menu1.wav");
}

static void MatchReport_Back(void)
{
	Page_Go(mr_return == TAB_MATCH ? TAB_PROFILE : mr_return);
	S_LocalSound("misc/menu1.wav");
}

static int mr_name_n;   // reset each frame: the same name gets the same slot
static int mr_row_n;    // scoreboard rows, numbered across every table

static int MrName(const char *who)
{
	int n = mr_name_n;
	mr_name_n = (mr_name_n + 1) % MR_NAMES;
	strlcpy(mr_names[n], who, sizeof(mr_names[0]));
	return n;
}

// A name that opens its player's profile (when it belongs to an account).
static float Draw_MrName(float x, float y, qwl_text_t t, const char *label, const char *username, float max_w, qbool center)
{
	float w = min(UI_TextWidth(t, label), max_w);
	if (center) x -= w / 2;
	if (username && username[0]) {
		int slot = MrName(username);
		qbool hot = UI_Hover() == HIT_MRNAME0 + slot;
		if (hot) t.color = COL_ACCENT_HOT;
		UI_Region(HIT_MRNAME0 + slot, Rect(x - 4, y - 4, w + 8, UI_CapHeight(t) + 8));
		if (hot) UI_Fill(Rect(x, y + UI_CapHeight(t) + 3, w, 1), COL_ACCENT_HOT);
	}
	UI_TextFit(x, y, t, max_w, label);
	return w;
}

static void Draw_DeltaPill(float cx, float y, int d, float px) { UI_DeltaPill(cx, y, d, px); }

static qbool MrIsMe(const qwl_mr_player_t *p)
{
	qwl_me_t me = QWL_API_Me();
	return p->username[0] && !strcasecmp(p->username, me.username);
}

static const char *MrTeamLabel(const qwl_matchrep_t *M, int t)
{
	static char buf[2][24];
	char *o = buf[t == 2];
	if (M->team_name[t - 1][0]) strlcpy(o, UI_Upper(M->team_name[t - 1]), sizeof(buf[0]));
	else snprintf(o, sizeof(buf[0]), "TEAM %d", t);
	return o;
}

// One side's lineup, Overwatch's end-of-match way: the players as tall cards
// (cover, frame, portrait, name) in a row facing the middle, their team's
// name and light over them, each card's points moved under it; the winners'
// cards edged in gold, the losers' a little dimmed. It slides in from its edge.
static void Draw_MrLineup(qwl_rect_t r, const qwl_matchrep_t *M, int team, int dir, float e)
{
	const qwl_mr_player_t *pl[QWL_MR_PLAYERS];
	int n = 0, i;
	qbool won = M->winner_team == team;
	color_t light = QWL_RGB(team_glow[team], 255);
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
		else UI_NineSliceTint(card, WP(12), "rr-white", RGBA_TO_COLOR(0, 0, 0, 255), 0.28f);
		UI_Fill(Rect(card.x + WP(14), card.y + card.h - WP(3), card.w - WP(28), WP(3)), light);   // the team's colour along its foot
		if (MrIsMe(p)) {
			float bw = UI_TextWidth(TLabel(WP(8), 0), "YOU") + WP(18) * 0.8f;
			UI_Badge(card.x + card.w / 2 - bw / 2, card.y - WP(10), WP(18), "YOU", COL_ACCENT_HOT, "rim-accent");
		}
		if (p->elo_before && p->elo_after) Draw_DeltaPill(card.x + card.w / 2, card.y + card.h + WP(12), p->elo_after - p->elo_before, WP(12));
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
static void Draw_MrHero(float x0, float w, const qwl_matchrep_t *M, float pos)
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
		UI_Fill(band, RGBA_TO_COLOR(11, 11, 14, 255));
		UI_ClipBegin(band);
		UI_PicTint(Rect(cx - CW * 0.5f, top - hf * 0.35f - drift * 0.4f, CW, hf * 1.4f), "glow-white", QWL_RGB(0x3a3d4a, 255), 0.75f);
		for (i = 1; i <= 2; i++) {
			qbool won = M->winner_team == i;
			color_t glow = QWL_RGB(team_glow[i], 255);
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
			st.color = M->winner_team == 2 ? QWL_RGB(0xa04040, 255) : QWL_RGB(0xff6a5c, 255);
			UI_PicTint(Rect(cx - gapc - UI_TextWidth(st, a) - WP(40), sy - WP(30) * px / full, UI_TextWidth(st, a) + WP(80), cap + WP(60) * px / full), "glow-white", QWL_RGB(team_glow[1], 255), 0.25f);
			UI_TextAt(cx - gapc - UI_TextWidth(st, a), sy, st, a);
			st.color = M->winner_team == 1 ? QWL_RGB(0x4a56a0, 255) : QWL_RGB(0x7d8cff, 255);
			UI_PicTint(Rect(cx + gapc - WP(40), sy - WP(30) * px / full, UI_TextWidth(st, bb) + WP(80), cap + WP(60) * px / full), "glow-white", QWL_RGB(team_glow[2], 255), 0.25f);
			UI_TextAt(cx + gapc, sy, st, bb);
			UI_PicTint(Rect(cx - dz / 2, sy + cap * 0.30f - dz / 2, dz, dz), "diamond", COL_WHITE, 1.0f);
			UI_PicTint(Rect(cx - dz / 2, sy + cap * 0.70f - dz / 2, dz, dz), "diamond", COL_WHITE, 1.0f);
			// docked: the sides named either side of it
			if (c > 0.7f) {
				float k = (c - 0.7f) / 0.3f, o4 = PushAlpha(k), span = WP(26) + WP(10) * (1 - k);
				qwl_text_t tn = THead(WP(17), QWL_RGB(team_glow[1], 255));
				tn.track = 0.2f;
				UI_TextBox(Rect(cx - gapc - UI_TextWidth(st, a) - span - WP(300), MR_DOCK_CY - WP(20), WP(300), WP(40)), tn, HA_RIGHT, VA_MIDDLE, MrTeamLabel(M, 1));
				tn.color = QWL_RGB(team_glow[2], 255);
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
static float Draw_MrStrip(float x0, float y, float w, const qwl_matchrep_t *M)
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
static float Draw_MrAward(float x0, float y, float w, const qwl_matchrep_t *M)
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
	UI_TextBox(Rect(r.x, r.y + r.h - WP(118), r.w - WP(6), 0), THead(WP(150), RGBA_TO_COLOR(0xf2, 0xc1, 0x4e, 16)), HA_RIGHT, VA_TOP, "MVP");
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
			UI_Portrait(Rect(c.x + WP(14), cy - WP(20), WP(40), WP(40)), M->potm[i].avatar, M->potm[i].frame, QWL_RGB(0x3a3c46, 255), 0);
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

// ---- the scoreboard ---------------------------------------------------------

enum { MC_QWLR, MC_EFF, MC_F, MC_D, MC_S, MC_TK, MC_GVN, MC_TKN, MC_EW, MC_YA, MC_RA, MC_MH,
       MC_SG, MC_LG, MC_RLT, MC_RLK, MC_RLD, MC_Q, MC_P, MC_R, MC_COLS };
typedef struct { const char *label; unsigned color; int group; qbool star; } qwl_mr_col_t;
static const qwl_mr_col_t mr_cols[MC_COLS] = {
	{ "QWLR", 0xff5a3c, 0, false },
	{ "EFF", 0, 1, true }, { "F", 0, 1, true }, { "D", 0, 1, false }, { "S", 0, 1, false }, { "TK", 0, 1, false },
	{ "GVN", 0, 2, true }, { "TKN", 0, 2, false }, { "EW", 0, 2, true },
	{ "YA", 0xf5c542, 3, true }, { "RA", 0xff4d4d, 3, true }, { "MH", 0x6aa8ff, 3, true },
	{ "SG", 0, 4, true }, { "LG", 0, 4, true }, { "RL-T", 0x37d6e6, 4, true }, { "RL-K", 0xe879f9, 4, true }, { "RL-D", 0xa78bfa, 4, false },
	{ "Q", 0x4aa3ff, 5, true }, { "P", 0xff2e43, 5, true }, { "R", 0xe6b44d, 5, true },
};
static const char *mr_groups[6] = { "RATING", "COMBAT", "DAMAGE", "ARMOR & HEALTH", "WEAPONS", "POWERUPS" };

static float MrStat(const qwl_mr_player_t *p, int c)
{
	switch (c) {
		case MC_QWLR: return p->rating;
		case MC_EFF:  return p->frags + p->deaths > 0 ? 100.0f * p->frags / (p->frags + p->deaths) : 0;
		case MC_F:    return (float)p->frags;
		case MC_D:    return (float)p->deaths;
		case MC_S:    return (float)p->suicides;
		case MC_TK:   return (float)p->tk;
		case MC_GVN:  return (float)p->given;
		case MC_TKN:  return (float)p->taken;
		case MC_EW:   return (float)p->ew;
		case MC_YA:   return (float)p->ya;
		case MC_RA:   return (float)p->ra;
		case MC_MH:   return (float)p->mh;
		case MC_SG:   return p->sg_a ? 100.0f * p->sg_h / p->sg_a : 0;
		case MC_LG:   return p->lg_a ? 100.0f * p->lg_h / p->lg_a : 0;
		case MC_RLT:  return (float)p->rl_t;
		case MC_RLK:  return (float)p->rl_k;
		case MC_RLD:  return (float)p->rl_d;
		case MC_Q:    return (float)p->quad;
		case MC_P:    return (float)p->pent;
		default:      return (float)p->ring;
	}
}

static const char *MrFmt(const qwl_mr_player_t *p, int c)
{
	float v = MrStat(p, c);
	switch (c) {
		case MC_EFF: return va("%.1f%%", v);
		case MC_GVN: case MC_TKN: case MC_EW: return v >= 1000 ? va("%.1fk", v / 1000) : va("%d", (int)v);
		case MC_SG: return p->sg_a ? va("%d%%", (int)(v + 0.5f)) : "-";
		case MC_LG: return p->lg_a ? va("%d%%", (int)(v + 0.5f)) : "-";
		default: return va("%d", (int)v);
	}
}

// Sums a team's line (rating: their mean).
static void MrTeamLine(const qwl_mr_map_t *m, int team, qwl_mr_player_t *o)
{
	int i, n = 0, rn = 0;
	float rs = 0;
	memset(o, 0, sizeof(*o));
	o->team = team;
	for (i = 0; i < m->player_count; i++) {
		const qwl_mr_player_t *p = &m->players[i];
		if (p->team != team) continue;
		n++;
		o->frags += p->frags; o->deaths += p->deaths; o->suicides += p->suicides; o->tk += p->tk;
		o->given += p->given; o->taken += p->taken; o->ew += p->ew;
		o->ya += p->ya; o->ra += p->ra; o->mh += p->mh;
		o->sg_h += p->sg_h; o->sg_a += p->sg_a; o->lg_h += p->lg_h; o->lg_a += p->lg_a;
		o->rl_t += p->rl_t; o->rl_k += p->rl_k; o->rl_d += p->rl_d;
		o->quad += p->quad; o->pent += p->pent; o->ring += p->ring;
		if (p->rating >= 0) { rs += p->rating; rn++; }
	}
	o->rating = rn ? rs / rn : -1;
}

static float Draw_MrTable(float x0, float y0, float w, const qwl_mr_map_t *m, qbool team_mode, const qwl_matchrep_t *M, float e)
{
	int order[QWL_MR_PLAYERS], n = m->player_count, i, j, c, rows = n + (team_mode ? 2 : 0), row = 0;
	float name_w = WP(200), cw = (w - name_w - WP(16)) / MC_COLS, rh = WP(36), head = WP(52), y, best[MC_COLS];
	qbool any_rating = false, tie_all[MC_COLS];
	qwl_rect_t r = Rect(x0, y0, w, head + rows * rh + WP(6));
	float old = PushAlpha(e);

	for (i = 0; i < n; i++) { order[i] = i; any_rating |= m->players[i].rating >= 0; }
	for (i = 1; i < n; i++) for (j = i; j > 0; j--) {           // frags, then fewer deaths
		const qwl_mr_player_t *a = &m->players[order[j - 1]], *b = &m->players[order[j]];
		if (b->frags > a->frags || (b->frags == a->frags && b->deaths < a->deaths)) { int t = order[j]; order[j] = order[j - 1]; order[j - 1] = t; }
	}
	// leaders: the best figure of each column that counts in a player's favour
	for (c = 0; c < MC_COLS; c++) {
		float lo = 1e9f;
		best[c] = -1e9f;
		for (i = 0; i < n; i++) { float v = MrStat(&m->players[i], c); best[c] = max(best[c], v); lo = min(lo, v); }
		tie_all[c] = lo == best[c] || best[c] <= 0;
	}

	r = ROffset(r, 0, WP(10) * (1 - e));
	UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
	UI_NineSlice(r, WP(12), "rim-border", 0.7f);

	// group headers over their columns, with dividers
	{
		qwl_text_t g = TLabel(WP(7.5f), COL_FG_DIM), h = TLabel(WP(8), COL_FG_DIM);
		int g0 = 0;
		g.track = 0.3f; h.track = 0.12f;
		UI_TextAt(r.x + WP(18), r.y + WP(30), h, team_mode ? "TEAM / PLAYER" : "PLAYER");
		for (c = 0; c <= MC_COLS; c++) {
			if (c == MC_COLS || mr_cols[c].group != mr_cols[g0].group) {
				float gx = r.x + name_w + g0 * cw, gw = (c - g0) * cw;
				UI_TextBox(Rect(gx, r.y + WP(10), gw, 0), g, HA_CENTER, VA_TOP, mr_groups[mr_cols[g0].group]);
				UI_Fill(Rect(gx, r.y + WP(8), 1, r.h - WP(16)), COL_RULE_FAINT);
				g0 = c;
			}
		}
		for (c = 0; c < MC_COLS; c++) {
			h.color = mr_cols[c].color ? QWL_RGB(mr_cols[c].color, 255) : COL_FG_DIM;
			if (c == MC_QWLR && !any_rating) h.color = COL_FG_FAINT;
			UI_TextBox(Rect(r.x + name_w + c * cw, r.y + WP(30), cw, 0), h, HA_CENTER, VA_TOP, mr_cols[c].label);
		}
		UI_Fill(Rect(r.x, r.y + head - 1, r.w, 1), COL_RULE);
	}

	y = r.y + head;
	for (j = 0; j < (team_mode ? 2 : 1); j++) {
		if (team_mode) {
			qwl_mr_player_t tl;
			int t = j + 1;
			MrTeamLine(m, t, &tl);
			{
				qwl_rect_t rr = Rect(r.x + 1, y, r.w - 2, rh);
				float re = HeaderIn(8 + row, 0.03f, 0.5f), o2 = PushAlpha(re);
				UI_Fill(rr, QWL_RGB(team_chip[t], 70));
				UI_Fill(Rect(rr.x, rr.y, WP(3), rr.h), QWL_RGB(team_glow[t], 255));
				UI_Fill(Rect(r.x + WP(18), y + rh / 2 - WP(5), WP(10), WP(10)), QWL_RGB(team_glow[t], 255));
				UI_TextAt(r.x + WP(36), y + rh / 2 - UI_CapHeight(THead(WP(13), 0)) / 2, THead(WP(13), COL_WHITE), MrTeamLabel(M, t));
				for (c = 0; c < MC_COLS; c++) {
					qwl_rect_t cell = Rect(r.x + name_w + c * cw, y, cw, rh);
					qwl_text_t vt = TS(F_DISPLAY, WP(12), 0.02f, COL_FG);
					if (c == MC_QWLR) { if (tl.rating >= 0) UI_TextBox(cell, TS(F_DISPLAY, WP(12), 0.02f, QwlrColor(tl.rating)), HA_CENTER, VA_MIDDLE, va("%.2f", tl.rating)); continue; }
					UI_TextBox(cell, vt, HA_CENTER, VA_MIDDLE, MrFmt(&tl, c));
				}
				PopAlpha(o2);
			}
			y += rh;
			row++;
		}
		for (i = 0; i < n; i++) {
			const qwl_mr_player_t *p = &m->players[order[i]];
			qwl_rect_t rr;
			float re, o2;
			if (team_mode && p->team != j + 1) continue;
			rr = Rect(r.x + 1, y, r.w - 2, rh);
			re = HeaderIn(8 + row, 0.03f, 0.5f); o2 = PushAlpha(re);
			{
				int rid = HIT_MRROW0 + (mr_row_n++ % 64);
				if (UI_Hover() == rid) UI_Fill(rr, COL_RULE_FAINT);
				UI_Region(rid, rr);
			}
			UI_Fill(Rect(r.x + WP(14), y, r.w - WP(28), 1), COL_RULE_FAINT);
			if (MrIsMe(p)) UI_Fill(Rect(rr.x, rr.y, WP(3), rr.h), COL_ACCENT);
			Draw_MrName(r.x + (team_mode ? WP(36) : WP(18)), y + rh / 2 - UI_CapHeight(TBody(WP(13), 0)) / 2,
			            TBody(WP(13), MrIsMe(p) ? COL_ACCENT : COL_WHITE), p->username[0] ? p->username : p->name, p->username, name_w - WP(44), false);
			for (c = 0; c < MC_COLS; c++) {
				qwl_rect_t cell = Rect(r.x + name_w + c * cw, y, cw, rh);
				float v = MrStat(p, c);
				qbool lead = mr_cols[c].star && !tie_all[c] && v == best[c] && n > 1;
				float cxm = cell.x + cell.w / 2;
				if (c == MC_QWLR) {
					if (p->rating >= 0) {
						qwl_rect_t chip = Rect(cxm - WP(24), y + rh / 2 - WP(11), WP(48), WP(22));
						UI_QwlrChip(chip, p->rating, WP(11.5f));
						if (any_rating && p->rating == best[MC_QWLR] && n > 1) UI_PicTint(Rect(chip.x + chip.w + WP(3), y + rh / 2 - WP(5), WP(10), WP(10)), "icon-star", COL_GOLD, 1.0f);
					}
					else UI_TextBox(cell, TS(F_BODY, WP(12), 0, COL_FG_FAINT), HA_CENTER, VA_MIDDLE, "-");
					continue;
				}
				if (c == MC_F) {
					qwl_rect_t chip = Rect(cxm - WP(15), y + rh / 2 - WP(11), WP(30), WP(22));
					UI_NineSliceTint(chip, WP(3), "rr-white", QWL_RGB(team_chip[bound(0, p->team, 2)], 255), 1.0f);
					UI_TextBox(chip, TS(F_DISPLAY, WP(12.5f), 0.02f, COL_WHITE), HA_CENTER, VA_MIDDLE, va("%d", p->frags));
					if (lead) UI_PicTint(Rect(chip.x + chip.w + WP(3), y + rh / 2 - WP(5), WP(10), WP(10)), "icon-star", COL_GOLD, 1.0f);
					continue;
				}
				{
					color_t col = lead ? (mr_cols[c].color ? QWL_RGB(mr_cols[c].color, 255) : COL_ACCENT_HOT)
					            : mr_cols[c].color && v > 0 ? QWL_RGB(mr_cols[c].color, 200) : v > 0 ? COL_FG_2 : COL_FG_FAINT;
					qwl_text_t vt = TS(F_BODY, WP(12), 0, col);
					const char *s = MrFmt(p, c);
					float tw = UI_TextWidth(vt, s);
					UI_TextAt(cxm - tw / 2, y + rh / 2 - UI_CapHeight(vt) / 2, vt, s);
					if (lead) UI_PicTint(Rect(cxm + tw / 2 + WP(3), y + rh / 2 - WP(5), WP(10), WP(10)), "icon-star", COL_GOLD, 1.0f);
				}
			}
			PopAlpha(o2);
			y += rh;
			row++;
		}
	}
	PopAlpha(old);
	return r.y + r.h;
}

// A map's card: its art with the frags on it, the name large, the score, MVP,
// and the demo — watched here, or on the hub.
// The map's MVP among its players (a team game names one; a duel's winner is it).
static const qwl_mr_player_t *MrMapMvp(const qwl_matchrep_t *M, const qwl_mr_map_t *m)
{
	int k;
	if (!M->team_mode || !m->mvp[0]) return NULL;
	for (k = 0; k < m->player_count; k++) {
		const qwl_mr_player_t *p = &m->players[k];
		if (!strcasecmp(p->username[0] ? p->username : p->name, m->mvp)) return p;
	}
	return NULL;
}

#define MR_MAP_H     WP(156)   // a map's head
#define MR_MVP_H     WP(76)    // the MVP plate inside it, when there is one
#define MR_MVP_GAP   WP(10)

// A map's head, with its MVP plate when there is one.
static float MrMapHeadH(const qwl_matchrep_t *M, const qwl_mr_map_t *m)
{
	return MR_MAP_H + (MrMapMvp(M, m) ? MR_MVP_H + MR_MVP_GAP : 0);
}

// The map's MVP, after the web's: one plate, their portrait, MAP MVP in the
// award's gold over their name, then the figures in a strip divided by hairlines.
static void Draw_MrMapMvp(qwl_rect_t r, const qwl_mr_player_t *p)
{
	const char *who = p->username[0] ? p->username : p->name;
	int slot = p->username[0] ? MrName(p->username) : -1, n = 0, k;
	qbool hot = slot >= 0 && UI_Hover() == HIT_MRNAME0 + slot;
	qwl_text_t kick = TLabel(WP(8), COL_GOLD), name = THead(WP(19), hot ? COL_ACCENT_HOT : COL_WHITE);
	qwl_text_t val = TS(F_DISPLAY, WP(17), 0.02f, COL_WHITE), lab = TLabel(WP(7), COL_FG_FAINT);
	const char *v[7], *l[7];
	color_t vc[7];
	float x, cy = r.y + r.h / 2, av = WP(48);
	kick.track = 0.3f; lab.track = 0.2f;
	if (p->rating >= 0) { v[n] = va("%.2f", p->rating); l[n] = "QWLR"; vc[n++] = UI_QwlrColor(p->rating); }
	v[n] = va("%d", p->frags); l[n] = "FRAGS"; vc[n++] = COL_WHITE;
	v[n] = p->deaths ? va("%.2f", (float)p->frags / p->deaths) : va("%d", p->frags); l[n] = "K/D"; vc[n++] = COL_WHITE;
	v[n] = va("%d%%", p->frags + p->deaths ? (int)(100.0f * p->frags / (p->frags + p->deaths) + 0.5f) : 0); l[n] = "EFF"; vc[n++] = COL_WHITE;
	v[n] = FmtK(p->given); l[n] = "DMG"; vc[n++] = COL_WHITE;
	v[n] = va("%d%%", p->lg_a ? (int)(100.0f * p->lg_h / p->lg_a + 0.5f) : 0); l[n] = "LG"; vc[n++] = COL_WHITE;
	v[n] = va("%d", p->rl_k); l[n] = "RL KILLS"; vc[n++] = COL_WHITE;

	UI_NineSlice(r, WP(10), "rr-surface-2", 1.0f);
	UI_NineSlice(r, WP(10), hot ? "rim-accent" : "rim-border", hot ? 0.7f : 0.9f);
	UI_Portrait(Rect(r.x + WP(16), cy - av / 2, av, av), p->avatar[0] ? p->avatar : NULL, NULL, COL_GOLD, 0);
	x = r.x + WP(16) + av + WP(14);
	UI_TextAt(x, cy - WP(17), kick, "MAP MVP");
	UI_TextFit(x, cy - WP(3), name, WP(220), who);
	// the strip, right-aligned: each figure over its label, hairlines between
	{
		float colw[7], total = 0, rx;
		for (k = 0; k < n; k++) { colw[k] = max(UI_TextWidth(val, v[k]), UI_TextWidth(lab, l[k])) + WP(28); total += colw[k]; }
		rx = r.x + r.w - WP(16) - total + WP(14);
		for (k = 0; k < n; k++) {
			float cx = rx + colw[k] / 2 - WP(14);
			if (k) UI_Fill(Rect(rx - WP(14), cy - WP(14), 1, WP(28)), COL_RULE_FAINT);
			val.color = vc[k];
			UI_TextBox(Rect(cx - colw[k] / 2, cy - WP(16), colw[k], 0), val, HA_CENTER, VA_TOP, v[k]);
			UI_TextBox(Rect(cx - colw[k] / 2, cy + WP(6), colw[k], 0), lab, HA_CENTER, VA_TOP, l[k]);
			rx += colw[k];
		}
	}
	if (slot >= 0) UI_Region(HIT_MRNAME0 + slot, r);
}

static float Draw_MrMap(float x0, float y0, float w, const qwl_matchrep_t *M, int mi, float e)
{
	const qwl_mr_map_t *m = &M->maps[mi];
	const qwl_mr_player_t *mvp = MrMapMvp(M, m);
	float extra = mvp ? MR_MVP_H + MR_MVP_GAP : 0;
	qwl_rect_t r = Rect(x0, y0, w, MR_MAP_H + extra), art;
	float old = PushAlpha(e), ah;
	int i;
	const char *pic = va("clipround/%s", m->map);

	// the divider: GAME 1 OF 2 - AEROWALK
	{
		qwl_text_t dt = TLabel(WP(8.5f), COL_FG_2);
		const char *s = va("GAME %d OF %d  -  %s", mi + 1, M->map_count, UI_Upper(m->map));
		float tw = UI_TextWidth(dt, s) + WP(28), cx = x0 + w / 2;
		dt.track = 0.3f;
		tw = UI_TextWidth(dt, s) + WP(28);
		UI_Fill(Rect(x0 + WP(40), y0 + WP(11), w / 2 - tw / 2 - WP(52), 1), COL_RULE);
		UI_Fill(Rect(cx + tw / 2 + WP(12), y0 + WP(11), w / 2 - tw / 2 - WP(52), 1), COL_RULE);
		UI_NineSlice(Rect(cx - tw / 2, y0, tw, WP(22)), WP(11), "rr-surface", 1.0f);
		UI_NineSlice(Rect(cx - tw / 2, y0, tw, WP(22)), WP(11), "rim-accent", 0.45f);
		UI_TextBox(Rect(cx - tw / 2, y0, tw, WP(22)), dt, HA_CENTER, VA_MIDDLE, s);
	}
	r.y += WP(40);
	r = ROffset(r, 0, WP(14) * (1 - e));
	ah = MR_MAP_H - WP(16);   // the screen keeps its size; the MVP plate takes the extra height beside it
	art = Rect(r.x + WP(8), r.y + WP(8), ah * 16 / 9, ah);

	UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
	// the map's name, huge and faint, behind everything on the right
	UI_ClipBegin(RInset(r, 1));
	UI_PicTint(Rect(r.x + r.w * 0.55f, r.y - r.h * 0.6f, r.w * 0.6f, r.h * 2.2f), "glow-white", QWL_RGB(team_glow[m->winner_team > 0 ? m->winner_team : 0], 255), 0.10f);
	UI_TextBox(Rect(r.x, r.y + r.h - WP(96), r.w - WP(10), 0), THead(WP(110), COL_RULE_FAINT), HA_RIGHT, VA_TOP, m->map);
	UI_ClipEnd();
	UI_NineSlice(r, WP(12), "rim-border", 0.8f);
	UI_Pic(art, UI_PicExists(pic) ? pic : "clipround/_none", 1.0f);
	UI_NineSlice(art, WP(8), "rim-strong", 0.8f);

	// frags on the art, per side
	{
		float y = art.y + art.h - WP(14) - 2 * WP(22);
		for (i = 1; i <= 2; i++) {
			int f = i == 1 ? m->t1 : m->t2, k;
			const char *who = MrTeamLabel(M, i);
			if (!M->team_mode) for (k = 0; k < m->player_count; k++) if (m->players[k].team == i) who = m->players[k].username[0] ? m->players[k].username : m->players[k].name;
			UI_NineSliceTint(Rect(art.x + WP(12), y, WP(28), WP(18)), WP(3), "rr-white", QWL_RGB(team_chip[i], 255), 1.0f);
			UI_TextBox(Rect(art.x + WP(12), y, WP(28), WP(18)), TS(F_DISPLAY, WP(11), 0.02f, COL_WHITE), HA_CENTER, VA_MIDDLE, va("%d", f));
			UI_TextFit(art.x + WP(46), y + WP(9) - UI_CapHeight(TBody(WP(11.5f), 0)) / 2, TBody(WP(11.5f), COL_WHITE), art.w - WP(56), who);
			y += WP(22);
		}
	}

	{
		float x = art.x + art.w + WP(30), rx = r.x + r.w - WP(24);
		qwl_text_t sub = TLabel(WP(8.5f), COL_FG_DIM);
		sub.track = 0.3f;
		UI_TextAt(x, r.y + WP(28), THead(WP(34), COL_WHITE), m->map);
		if (mvp) Draw_MrMapMvp(Rect(x, r.y + WP(74), r.x + r.w - x - WP(24), MR_MVP_H), mvp);
		UI_Fill(Rect(x, r.y + WP(76) + extra, r.x + r.w - x - WP(24), 1), COL_RULE);
		UI_TextAt(x, r.y + WP(96) + extra, sub, va("GAME %d  -  %s", mi + 1, FmtClock(m->duration)));
		// the score between the two sides' names
		{
			qwl_text_t st = TS(F_DISPLAY, WP(24), 0.02f, COL_WHITE), nt = TBody(WP(12.5f), COL_FG_2);
			const char *n1 = MrTeamLabel(M, 1), *n2 = MrTeamLabel(M, 2);
			char s1[8], s2[8];
			float cw2, cy = r.y + WP(46), bx;
			int k;
			if (!M->team_mode) for (k = 0; k < m->player_count; k++) {
				if (m->players[k].team == 1) n1 = m->players[k].username[0] ? m->players[k].username : m->players[k].name;
				if (m->players[k].team == 2) n2 = m->players[k].username[0] ? m->players[k].username : m->players[k].name;
			}
			snprintf(s1, sizeof(s1), "%d", m->t1); snprintf(s2, sizeof(s2), "%d", m->t2);
			cw2 = UI_TextWidth(st, s1) + UI_TextWidth(st, s2) + WP(46);
			bx = rx - UI_TextWidth(nt, n2) - WP(14) - cw2;
			UI_TextAt(rx - UI_TextWidth(nt, n2), cy - UI_CapHeight(nt) / 2, nt, n2);
			UI_NineSlice(Rect(bx, cy - WP(20), cw2, WP(40)), WP(8), "rr-ink", 0.8f);
			UI_NineSlice(Rect(bx, cy - WP(20), cw2, WP(40)), WP(8), "rim-strong", 1.0f);
			st.color = m->winner_team == 1 ? COL_WIN : COL_FG_2;
			UI_TextAt(bx + WP(14), cy - UI_CapHeight(st) / 2, st, s1);
			UI_TextBox(Rect(bx, cy - WP(20), cw2, WP(40)), TS(F_DISPLAY, WP(16), 0, COL_FG_DIM), HA_CENTER, VA_MIDDLE, ":");
			st.color = m->winner_team == 2 ? COL_WIN : COL_FG_2;
			UI_TextAt(bx + cw2 - WP(14) - UI_TextWidth(st, s2), cy - UI_CapHeight(st) / 2, st, s2);
			UI_TextAt(bx - WP(14) - UI_TextWidth(nt, n1), cy - UI_CapHeight(nt) / 2, nt, n1);
		}
		// the demo
		{
			float bw = WP(150), bh = WP(32), by = r.y + r.h - WP(20) - bh, bx = rx - bw;
			if (m->hub_url[0]) {
				float hw = WP(70);
				qbool hot = UI_Hover() == HIT_MRHUB0 + mi;
				qwl_rect_t b = Rect(rx - hw, by, hw, bh);
				UI_NineSlice(b, WP(6), hot ? "rr-surface-hi" : "rr-ink", 0.85f);
				UI_NineSlice(b, WP(6), hot ? "rim-dim" : "rim-strong", 1.0f);
				UI_TextBox(b, TLabel(WP(9), hot ? COL_WHITE : COL_FG_2), HA_CENTER, VA_MIDDLE, "HUB");
				UI_Region(HIT_MRHUB0 + mi, b);
				strlcpy(mr_hub[mi], m->hub_url, sizeof(mr_hub[0]));
				bx -= hw + WP(8);
			}
			if (m->has_demo && mi < QWL_MR_MAPS) {
				qwl_clip_t *c = &mr_watch[mi];
				int k, pov = -1;
				memset(c, 0, sizeof(*c));
				c->id = 0;
				c->match_id = m->match_id;
				c->start_s = 0;
				c->end_s = m->duration > 0 ? m->duration : 600;
				c->has_demo = true;
				strlcpy(c->map, m->map, sizeof(c->map));
				strlcpy(c->mode, M->mode, sizeof(c->mode));
				snprintf(c->title, sizeof(c->title), "%s  -  game %d", m->map, mi + 1);
				// watch through your own eyes when you played, else the map's MVP's
				for (k = 0; k < m->player_count; k++) if (MrIsMe(&m->players[k])) pov = k;
				for (k = 0; pov < 0 && k < m->player_count; k++) if (m->mvp[0] && !strcasecmp(m->players[k].username, m->mvp)) pov = k;
				if (pov < 0) pov = 0;
				strlcpy(c->perspective, m->players[pov].name, sizeof(c->perspective));
				UI_Button(HIT_MRWATCH0 + mi, Rect(bx, by, bw, bh), BTN_PRIMARY, "WATCH REPLAY", 0);
			}
		}
	}
	PopAlpha(old);
	return r.y + r.h;
}

static void Draw_MatchReport(float dt)
{
	static qwl_matchrep_t snap;
	qwl_matchrep_t *M = &snap;
	float w = WP(PROF_W), x0 = (CW - w) / 2, y0, y;
	int i;

	mr_name_n = mr_row_n = 0;
	QWL_API_MatchReport(mr_id, M);
	UI_ScrollStep(&mr_scroll, dt);
	y0 = BAR_H + WP(22) - mr_scroll.pos;

	if (M->state != QWL_LADDER_READY) {
		qwl_text_t t = TLabel(WP(12), M->state == QWL_LADDER_FAILED ? COL_LOSS : COL_FG_DIM);
		t.track = 0.3f;
		UI_BackLink(HIT_MRBACK, x0, y0 - WP(6), WP(30), va("BACK TO %s", mr_return == TAB_PROFILE && prof_user[0] ? prof_user : qwl_tab_name[mr_return]));
		y = y0 + WP(40);
		UI_NineSlice(Rect(x0, y, w, WP(300)), WP(14), "rr-surface-grad", 1.0f);
		UI_TextBox(Rect(x0, y, w, WP(300)), t, HA_CENTER, VA_MIDDLE, M->state == QWL_LADDER_FAILED ? va("MATCH REPORT UNAVAILABLE  -  %s", M->error) : "LOADING MATCH REPORT...");
		mr_scroll.max = 0;
		return;
	}

	// the report scrolls on under the hero, which is drawn over it
	y = BAR_H + MR_HERO_H + WP(24) - mr_scroll.pos;
	y = Draw_MrStrip(x0, y, w, M) + WP(20);
	if (M->team_mode && M->potm_count) y = Draw_MrAward(x0, y, w, M) + WP(36);   // team games only: a duel's winner is its MVP
	else y += WP(16);
	for (i = 0; i < M->map_count; i++) {
		float e = HeaderIn(3 + i * 2, 0.08f, 0.7f);
		if (y > CH + WP(40)) { y += WP(40) + MrMapHeadH(M, &M->maps[i]) + WP(14) + WP(52) + (M->maps[i].player_count + (M->team_mode ? 2 : 0)) * WP(36) + WP(6) + WP(40); continue; }
		y = Draw_MrMap(x0, y, w, M, i, e) + WP(14);
		y = Draw_MrTable(x0, y, w, &M->maps[i], M->team_mode, M, HeaderIn(4 + i * 2, 0.08f, 0.7f)) + WP(40);
	}
	Draw_MrHero(x0, w, M, mr_scroll.pos);
	mr_scroll.max = max(0.0f, y + mr_scroll.pos + WP(10) - PAGE_BOTTOM);
	Draw_ScrollShade(&mr_scroll, 0, CW);
}

// ---------------------------------------------------------------------------
// the page

static qbool Match_Click(int id)
{
	if (id >= HIT_MRNAME0 && id <= HIT_MRNAME_LAST) Profile_Open(mr_names[id - HIT_MRNAME0]);
	else if (id >= HIT_MRWATCH0 && id <= HIT_MRWATCH4) { QWL_Clip_Play(&mr_watch[id - HIT_MRWATCH0]); S_LocalSound("misc/menu2.wav"); }
	else if (id >= HIT_MRHUB0 && id <= HIT_MRHUB4) { if (mr_hub[id - HIT_MRHUB0][0]) QWL_API_OpenURL(mr_hub[id - HIT_MRHUB0]); S_LocalSound("misc/menu1.wav"); }
	else if (id == HIT_MRBACK) MatchReport_Back();
	else if (id == HIT_MRWEB) { QWL_API_OpenSite(va("/matchreport/%d", mr_id)); S_LocalSound("misc/menu1.wav"); }
	else if (id == HIT_MRBAND) { /* the hero's ground: nothing under it */ }
	else return false;
	return true;
}

static qbool Match_Key(int key, wchar unichar)
{
	if (key == K_ESCAPE || key == K_BACKSPACE) { MatchReport_Back(); return true; }
	return false;
}

static void Match_Hover(int id)
{
	if (id >= HIT_MRNAME0 && id <= HIT_MRNAME_LAST) Prefetch_Player(mr_names[id - HIT_MRNAME0]);
}

// qwl_match <id>: a match report
static qbool Match_Command(const char *name)
{
	if (strcmp(name, "qwl_match")) return false;
	if (Cmd_Argc() > 1) MatchReport_Open(atoi(Cmd_Argv(1)));
	return true;
}

static void Match_Persist(qwl_persist_t *p)
{
	PERSIST(p, mr_id);
	PERSIST(p, mr_return);
}

const qwl_page_t page_match = { .draw = Draw_MatchReport, .click = Match_Click, .key = Match_Key, .scroll = &mr_scroll,
                                .hover = Match_Hover, .command = Match_Command, .persist = Match_Persist };

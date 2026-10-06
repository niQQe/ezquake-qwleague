/*
QWLeague screen — the shell: backdrop, top bar with PLAY, footer hints.
*/

#include "qwl_menu.h"

#define TB_CAP    34                      // slanted wing end (slant 19, parallel to the tab sides)
#define TB_GAP_X  25                      // tab edge -> wing slant, at the top

typedef struct { const char *label, *brief; int tab; } qwl_nav_t;
// The nav sits either side of PLAY, each group against it: the left one
// ends at the tab, the right one starts there. `brief` is what a label
// shortens to when its group runs out of room.
static const qwl_nav_t nav_left[] = {
	{ "PROFILE", "PROFILE", TAB_PROFILE }, { "LADDER", "LADDER", TAB_LADDER }, { "SHOP", "SHOP", TAB_SHOP },
	{ "CLANS", "CLANS", TAB_CLANS },
};
static const qwl_nav_t nav_right[] = {
	{ "TOURNAMENTS", "TOURNEYS", TAB_TOURN }, { "RECENT GAMES", "RECENT", TAB_RECENT }, { "CLIPS", "CLIPS", TAB_CLIPS },
	{ "ACTIVE GAMES", "ACTIVE", TAB_ACTIVE },
};

// Drifting embers: a little life in the scene, like the web's /play particles.
#define EMBERS 28
static void Draw_Embers(void)
{
	int i;
	for (i = 0; i < EMBERS; i++) {
		float seed = (float)i / EMBERS;
		float speed = 9.0f + 20.0f * (float)fmod(seed * 7.13, 1.0);
		float x = (float)fmod(seed * 13.7, 1.0) * CW + 16.0f * (float)sin(curtime * 0.45 + i);
		float y = CH + 50.0f - (float)fmod(curtime * speed + seed * 1600.0, CH + 110.0);
		float sz = 2.0f + 4.0f * (float)fmod(seed * 3.3, 1.0);
		float a = 0.22f + 0.33f * (0.5f + 0.5f * (float)sin(curtime * 1.7 + i * 1.3));
		if (y < BAR_H + 20) a *= max(0.0f, (y - 10) / (float)(BAR_H + 10)); // fade out under the bar
		UI_Pic(Rect(x, y, sz, sz), "ember", a);
	}
}

#define BG_DIM         0.24f   // darkening over the whole ground
#define BG_GLOW_DIM    0.50f   // extra darkening at the top, fading out...
#define BG_GLOW_REACH  0.55f   // ...by this fraction of the screen height

void Draw_Backdrop(void)
{
	qwl_rect_t all = Rect(0, 0, CW, CH);
	UI_Fill(Rect(0, 0, CW, CH), COL_BG);
	// abstract lit background (tools/qwl_assets.py bg_page): brighter than the
	// panels on purpose, so content boxes stand out by tone
	UI_Pic(all, "bg-page", 1.0f);
	// Settle the ground under the panels: a little darker everywhere, and much
	// less of the warm glow under the top bar, which outshone the panels there
	// (panels ~1.1% luminance; the glow was ~2%, the rest ~0.3%).
	UI_Fill(all, QWL_RGB(0x000000, (int)(255 * BG_DIM)));
	UI_Fill(Rect(0, 0, CW, BAR_H), QWL_RGB(0x000000, (int)(255 * BG_GLOW_DIM)));
	UI_Pic(Rect(0, BAR_H, CW, CH * BG_GLOW_REACH - BAR_H), "shade-top", BG_GLOW_DIM);   // smoothstep falloff
	Draw_Embers();
	UI_Pic(all, "vignette", 0.45f);
}

// The active page's underline glides between nav labels (and fades out for
// pages that aren't in the nav: home, play).
static qwl_glide_t nav_glide;
static float nav_ul_a, nav_ul_tx, nav_ul_tw;

// One nav label, left edge at x; returns its width.
static float Draw_NavLabel(const qwl_nav_t *it, const char *label, float x, qbool dot)
{
	qwl_text_t t = THead(15, COL_FG);
	qbool active = (it->tab >= 0 && (int)tab == it->tab);
	qbool hot = (it->tab >= 0 && UI_Hover() == HIT_TAB0 + it->tab);
	float w;

	t.track = 0.06f;
	t.color = it->tab < 0 ? COL_FG_FAINT : (active || hot) ? COL_WHITE : COL_FG;
	w = UI_TextWidth(t, label);
	UI_TextBox(Rect(x, TB_Y, w, TB_H), t, HA_LEFT, VA_MIDDLE, label);
	if (active) {
		nav_ul_tx = x;
		nav_ul_tw = w;
	}
	else if (hot) {
		UI_Fill(Rect(x, BAR_H - 2, w, 2), QWL_RGB(QWL_HEX_FG_2, 140));
	}
	if (dot) {
		UI_Circle(x + w + 4, TB_Y + 13, 3, COL_ACCENT);
	}
	if (it->tab >= 0) {
		UI_Region(HIT_TAB0 + it->tab, Rect(x - 12, TB_Y, w + 24, TB_H));
	}
	return w;
}

// The least room a group of nav labels can take: the brief labels, tight.
static float NavGroupMin(const qwl_nav_t *items, int n)
{
	qwl_text_t t = THead(15, COL_FG);
	float w = 14 * (n - 1);
	int i;
	t.track = 0.06f;
	for (i = 0; i < n; i++) w += UI_TextWidth(t, items[i].brief);
	return w;
}

// A group of nav labels within [x0, x1], pressed to x1 (`to_end`) or x0. Out
// of room it tightens, then takes the brief labels, then tightens more,
// then drops from its far end. Returns whether the open page is in it.
static qbool Draw_NavGroup(const qwl_nav_t *items, int n, float x0, float x1, qbool to_end)
{
	qwl_text_t t = THead(15, COL_FG);
	float room = x1 - x0, gap = 34, total = 0, x;
	qbool brief = false, in = false;
	int i;
	t.track = 0.06f;
	for (;;) {
		total = 0;
		for (i = 0; i < n; i++) total += UI_TextWidth(t, brief ? items[i].brief : items[i].label);
		if (total + gap * (n - 1) <= room || n <= 1) break;
		if (gap > 22) gap -= 2;
		else if (!brief) { brief = true; gap = 28; }
		else if (gap > 14) gap -= 2;
		else n--;
	}
	x = to_end ? x1 - total - gap * (n - 1) : x0;
	for (i = 0; i < n; i++) {
		const char *label = brief ? items[i].brief : items[i].label;
		in |= items[i].tab == (int)tab;
		x += Draw_NavLabel(&items[i], label, x, items[i].tab == TAB_SHOP) + gap;
	}
	return in;
}

/*
Top bar, after Overwatch's: a flat dark band whose two wings end in slants
running parallel to the PLAY tab, which hangs below the band. Home block at
the far left, nav in the left wing, account cluster in the right wing with
the avatar and settings in darker square cells flush to the edge. The slants
and the tab are baked (tools/qwl_assets.py "top bar"); their geometry —
band 52, slant 11, tab 250/220 x 72 — is mirrored by the TB_* constants.
*/
void Draw_TopBar(void)
{
	float cx = CW / 2;
	float pulse = 0.5f + 0.5f * (float)sin(curtime * 1.8);
	qwl_rect_t tabr = Rect(cx - TB_TAB_W / 2, 2, TB_TAB_W, TB_TAB_H);
	float wing_l = cx - TB_TAB_W / 2 - TB_GAP_X;            // left wing body ends here, cap follows
	float wing_r = cx + TB_TAB_W / 2 + TB_GAP_X;            // right wing body starts here, cap before
	qbool home_hot = (UI_Hover() == HIT_HOME) || tab == TAB_HOME;
	qbool play_hot = (UI_Hover() == HIT_TAB0 + TAB_PLAY);
	qwl_me_t me = QWL_API_Me();
	int ti = TierFor(me.elo);
	float cluster_x = CW, dt = (float)min(0.1, cls.trueframetime);   // cluster_x: where the account cluster begins
	qbool in_nav;

	// band: black top strip, two wings, soft shadow below
	UI_Fill(Rect(0, 0, CW, TB_Y), QWL_RGB(0x000000, 230));
	UI_Pic(Rect(0, TB_Y, wing_l, TB_H), "topbar-band", 1.0f);
	UI_Pic(Rect(wing_l, TB_Y, TB_CAP, TB_H), "topbar-cap-l", 1.0f);
	UI_Pic(Rect(wing_r - TB_CAP, TB_Y, TB_CAP, TB_H), "topbar-cap-r", 1.0f);
	UI_Pic(Rect(wing_r, TB_Y, CW - wing_r, TB_H), "topbar-band", 1.0f);
	UI_Pic(Rect(0, BAR_H, CW, 16), "topbar-shadow", 1.0f);

	// home block
	UI_Pic(Rect(0, TB_Y, 56, TB_H), home_hot ? "topbar-home-hot" : "topbar-home", 1.0f);
	UI_Pic(Rect(16, TB_Y + TB_H / 2 - 9, 18, 18), "icon-home", 1.0f);
	UI_Region(HIT_HOME, Rect(0, TB_Y, 56, TB_H));

	// the left nav, pressed against the PLAY tab's slant
	in_nav = Draw_NavGroup(nav_left, (int)(sizeof(nav_left) / sizeof(nav_left[0])), 80, wing_l - 6, true);

	// PLAY tab: its light radiates sideways along the band (like Overwatch's),
	// then the plate, then the white mark + word centred as a group
	// radiance: the tab emits light from its whole outline. Copies of its
	// blurred outline grow outward from the centre and fade; each is softer
	// than the spacing between them, so it reads as one continuous outflow.
	{
		const int copies = 6;
		const double period = 2.6;          // seconds for light to travel out
		const float aw = TB_TAB_W + 2 * 46, ah = TB_TAB_H + 2 * 46;   // sprite incl. margin
		float tcx = tabr.x + tabr.w / 2, tcy = tabr.y + tabr.h / 2;
		int k;
		for (k = 0; k < copies; k++) {
			float u = (float)fmod(curtime / period + (double)k / copies, 1.0);
			float sc = 1.0f + 0.6f * u;
			float a = 0.75f * (float)pow(1.0 - u, 1.5) * (float)min(1.0, u * 4.0);
			if (play_hot) a *= 1.35f;
			UI_Pic(Rect(tcx - aw * sc / 2, tcy - ah * sc / 2, aw * sc, ah * sc), "topbar-play-aura", a);
		}
		// a steady core so the edge never goes dark between copies
		UI_Pic(Rect(tcx - aw / 2, tcy - ah / 2, aw, ah), "topbar-play-aura", play_hot ? 0.7f : 0.5f);
	}
	UI_Pic(Rect(cx - 260, tabr.y + tabr.h / 2 - 120, 520, 240), "glow-accent",
	       (tab == TAB_PLAY ? 0.35f : 0.2f) + 0.15f * pulse + (play_hot ? 0.15f : 0.0f));
	UI_Plate(tabr, play_hot ? "topbar-play-hot" : "topbar-play", 1.0f);
	{
		qwl_text_t t = THead(32, COL_WHITE);
		float mh = 30, mw = mh * 396.0f / 416.0f, gap = 10;
		float w = mw + gap + UI_TextWidth(t, "PLAY"), x = cx - w / 2, mid = tabr.y + tabr.h / 2 - 1;
		t.track = 0.04f;
		w = mw + gap + UI_TextWidth(t, "PLAY"); x = cx - w / 2;
		UI_Pic(Rect(x, mid - mh / 2, mw, mh), "logo-mark-white", 1.0f);
		UI_TextBox(Rect(x + mw + gap, mid - 20, 0, 40), t, HA_LEFT, VA_MIDDLE, "PLAY");
	}
	UI_Region(HIT_TAB0 + TAB_PLAY, tabr);

	// right wing, laid right to left: settings cell, avatar cell, then the cluster
	{
		qwl_rect_t row = Rect(wing_r, TB_Y, CW - wing_r, TB_H);
		qwl_rect_t gear = RCutRight(&row, 52, 0), av = RCutRight(&row, 60, 0);
		qwl_text_t num = THead(14, COL_FG);
		qwl_rect_t r;
		char runes_txt[16];

		UI_Fill(gear, QWL_RGB(0x000000, 70));
		UI_VLine(gear.x, gear.y, gear.h, QWL_RGB(0x000000, 160));
		UI_Pic(RCentered(gear, 18, 18), "icon-gear", UI_Hover() == HIT_SETTINGS ? 1.0f : 0.75f);
		UI_Region(HIT_SETTINGS, gear);

		UI_Fill(av, QWL_RGB(QWL_HEX_BG, 150));
		UI_VLine(av.x, av.y, av.h, QWL_RGB(0x000000, 160));
		UI_Pic(RCentered(av, 40, 40), "avatar", 1.0f);
		UI_Pic(Rect(av.x + av.w - 25, av.y + av.h - 25, 22, 22), va("tier-%s", tiers[ti].name), 1.0f);
		if (UI_Hover() == HIT_TAB0 + TAB_PROFILE) UI_Fill(Rect(av.x, av.y + av.h - 2, av.w, 2), COL_ACCENT);
		UI_Region(HIT_TAB0 + TAB_PROFILE, av);

		{
			int rn = QWL_API_Runes();
			strlcpy(runes_txt, rn >= 0 ? FmtThousands(rn) : "-", sizeof(runes_txt));
		}
		// name over tier — given up when, with it, the right nav would lose a
		// page (the avatar carries the tier badge as it is). What the rest of
		// the cluster takes: friends, bell, runes, each with its gap.
		{
			qwl_text_t nm = TS(F_DISPLAY, 15, 0.02f, COL_WHITE), tl = TLabel(8, QWL_RGB(tiers[ti].hex, 255)), gold = THead(14, COL_GOLD);
			float w = max(UI_TextWidth(nm, me.username), UI_TextWidth(tl, tiers[ti].label));
			float rest = (18 + 6 + UI_TextWidth(num, "4") + 26) + (18 + 26) + (18 + 6 + UI_TextWidth(gold, runes_txt));
			float nav_room = row.x + row.w - (w + 16 + 22) - rest - 30 - (wing_r + 6);
			if (nav_room >= NavGroupMin(nav_right, (int)(sizeof(nav_right) / sizeof(nav_right[0])))) {
			r = RCutRight(&row, w + 16, 22);
			UI_TextBox(Rect(r.x, r.y + 13, r.w - 16, 0), nm, HA_RIGHT, VA_TOP, me.username);
			UI_TextBox(Rect(r.x, r.y + 32, r.w - 16, 0), tl, HA_RIGHT, VA_TOP, tiers[ti].label);
			UI_Region(HIT_TAB0 + TAB_PROFILE, r);
			}
			else RCutRight(&row, 0, 22);   // no name: the friends keep their distance from the avatar
		}

		// friends (mock count)
		r = RCutRight(&row, 18 + 6 + UI_TextWidth(num, "4"), 26);
		UI_Pic(Rect(r.x, r.y + r.h / 2 - 9, 18, 18), "icon-friends", UI_Hover() == HIT_FRIENDS ? 1.0f : 0.85f);
		UI_TextBox(Rect(r.x + 24, r.y, 0, r.h), num, HA_LEFT, VA_MIDDLE, "4");
		UI_Region(HIT_FRIENDS, r);

		// notifications (mock unread)
		r = RCutRight(&row, 18, 26);
		UI_Pic(Rect(r.x, r.y + r.h / 2 - 9, 18, 18), "icon-bell", UI_Hover() == HIT_BELL ? 1.0f : 0.85f);
		UI_Circle(r.x + 15, r.y + r.h / 2 - 7, 3.5f, COL_ACCENT); // unread dot on the bell's shoulder
		UI_Region(HIT_BELL, r);

		// runes (mock balance)
		num.color = COL_GOLD;
		r = RCutRight(&row, 18 + 6 + UI_TextWidth(num, runes_txt), 0);
		UI_Pic(Rect(r.x, r.y + r.h / 2 - 9, 18, 18), "coin", 1.0f);
		UI_TextBox(Rect(r.x + 24, r.y, 0, r.h), num, HA_LEFT, VA_MIDDLE, runes_txt);
		UI_Region(HIT_SHRUNES, r);
		cluster_x = r.x;
	}

	// the right nav, from the PLAY tab's slant to the account cluster
	in_nav |= Draw_NavGroup(nav_right, (int)(sizeof(nav_right) / sizeof(nav_right[0])), wing_r + 6, cluster_x - 30, false);

	// the open page's underline, gliding between the two groups (and fading
	// out for pages not in the nav: home, play)
	if (in_nav && nav_ul_a < 0.05f) nav_glide.live = false;   // appear in place
	UI_Glide(&nav_glide, nav_ul_tx, nav_ul_tw, dt, 15.0f);
	nav_ul_a = UI_Ease(nav_ul_a, in_nav ? 1.0f : 0.0f, dt, 12.0f);
	if (nav_ul_a > 0.01f) {
		UI_Pic(Rect(nav_glide.x + nav_glide.w / 2 - 50, BAR_H - 16, 100, 20), "glow-line", nav_ul_a);
		UI_Fill(Rect(nav_glide.x, BAR_H - 3, nav_glide.w, 3), QWL_RGB(QWL_HEX_ACCENT, (int)(255 * nav_ul_a)));
	}
}

void Draw_FooterHints(void)
{
	qwl_me_t me = QWL_API_Me();
	qwl_rect_t foot = Rect(40, PAGE_BOTTOM, CW - 80, FOOT_H);
	qwl_text_t t = TBody(11, COL_FG_DIM);
	// a ground of its own: scrolling pages pass under it
	UI_Fill(Rect(0, PAGE_BOTTOM, CW, FOOT_H), QWL_RGB(0x0b0b0e, 235));
	UI_Pic(Rect(0, PAGE_BOTTOM, CW, 2), "line-fade", 0.6f);
	UI_TextBox(foot, t, HA_LEFT, VA_MIDDLE, tab == TAB_PLAY
	           ? "ENTER  find match      1 - 6  mode      TAB  page      ESC  console"
	           : tab == TAB_HOME
	           ? "ENTER  view in shop      LEFT / RIGHT  promos      TAB  page      ESC  console"
	           : tab == TAB_CLANS
	           ? (clan_view ? "ESC  all clans      WHEEL  scroll      TAB  page" : "LEFT / RIGHT  4on4 / 2on2      WHEEL  scroll      TAB  page      ESC  console")
	           : tab == TAB_SETTINGS
	           ? "UP / DOWN  select      LEFT / RIGHT  change      ENTER  edit / bind      TAB  category      ESC  back"
	           : tab == TAB_PROFILE
	           ? "LEFT / RIGHT  mode      TAB  page      ESC  console"
	           : tab == TAB_LADDER
	           ? "LEFT / RIGHT  mode      UP / DOWN  scroll      TAB  page      ESC  console"
	           : "TAB  page      ESC  console");
	if (cls.state >= ca_connected) {
		// in a game: this screen is the in-game menu too — say where, offer the way back
		qwl_rect_t r = foot;
		qwl_text_t l = TLabel(8, COL_WIN), sv = TBody(11, COL_FG_2);
		qwl_rect_t dc = RCutRight(&r, 120, 8), rs = RCutRight(&r, 120, 18);
		l.track = 0.3f;
		dc = RInsetXY(dc, 0, 5); rs = RInsetXY(rs, 0, 5);
		UI_Button(HIT_DISCONNECT, dc, BTN_MUTED, "DISCONNECT", 0);
		UI_Button(HIT_RESUME, rs, BTN_PRIMARY, "RESUME", 0.15f);
		UI_TextBox(r, sv, HA_RIGHT, VA_MIDDLE, cls.servername);
		UI_TextBox(Rect(r.x, r.y, r.w - UI_TextWidth(sv, cls.servername) - 12, r.h), l, HA_RIGHT, VA_MIDDLE, "IN GAME");
		UI_Circle(r.x + r.w - UI_TextWidth(sv, cls.servername) - 12 - UI_TextWidth(l, "IN GAME") - 9, r.y + r.h / 2, 3, COL_WIN);
	}
	else {
		t.color = COL_FG_FAINT;
		UI_TextBox(foot, t, HA_RIGHT, VA_MIDDLE, va("%s  -  %s", me.username, QWL_API_Host()));
	}
}

/*
QWLeague screen — PROFILE, after Overwatch's career profile: a header (the
player's icon and banner) over the OVERVIEW / MATCHES / STATISTICS / MASTERY /
ACHIEVEMENTS / RELICS / CLIPS tabs, which hold the top bar. Here: whose
profile and which tab, the header, the page; each tab in a file of its own
(qwl_page_profile.h).
*/

#include "qwl_page_profile.h"


#define FX_PROFILE_HEX QWL_HITS_PROFILE   // FX emitter ids (qwl_fx.h) have their own space: two from here

TRANSIENT int          prof_drop;          // the dropdown open (PDROP_*): one across the page
qwl_scroll_t prof_scroll;

// ---- whose profile, which tab --------------------------------------------
//
// The profile shows the signed-in player unless a name elsewhere was pressed
// (ladder, roster, an opponent, a clip's maker or POV): then that player's,
// with BACK to wherever it was opened from.

// the tabs, in order (the last, CUSTOMIZATION, on your own profile only)
enum { PROF_OVERVIEW, PROF_MATCHES, PROF_STATS, PROF_MASTERY, PROF_ACHIEVEMENTS, PROF_RELICS, PROF_CLIPS, PROF_CUSTOM, PROF_TABS };
static const char *prof_tab_names[PROF_TABS] = { "OVERVIEW", "MATCHES", "STATISTICS", "MASTERY", "ACHIEVEMENTS", "RELICS", "CLIPS", "CUSTOMIZATION" };
char   prof_user[40];            // "" = the signed-in player
static int    prof_tab = 0;
TRANSIENT double prof_tab_t0 = -10;               // the tab's content enters from here
TRANSIENT static qwl_clips_t prof_clips;          // the player's clips: the CLIPS tab's count
static qwl_prof_back_t prof_hist[PROF_HIST];
static int    prof_hist_n = 0;

static void Profile_Tab(int t)
{
	t = bound(0, t, prof_user[0] ? PROF_CUSTOM - 1 : PROF_CUSTOM);   // CUSTOMIZATION is yours alone
	prof_drop = PDROP_NONE;
	if (t == prof_tab) return;
	prof_tab = t;
	if (t == PROF_CUSTOM) Customization_Enter();
	if (t == PROF_RELICS) Relics_Enter();
	prof_tab_t0 = UI_Now();
	UI_ScrollReset(&prof_scroll);
	UI_Sound(QWL_SND_TICK);
}

// ---- the season looked at, OVERVIEW's and STATISTICS' -----------------------
//
// The one on now unless another is picked: their standing in it, its matches
// (the chart of their points), its career.

int prof_season;                                                   // its id, 0 the one on now
TRANSIENT static qwl_season_opts_t prof_sopt = SEASON_OPTS_INIT;   // the seasons to pick from

void Prof_Season(void)
{
	static qwl_season_t S;   // a snapshot: QWLA_CacheGet copies only what's newer
	QWL_API_Season(&S);
	Season_Options(&prof_sopt, &S);
	Season_Keep(&prof_sopt, &prof_season);
}

void Draw_ProfSeasonDrop(qwl_rect_t box)
{
	UI_Dropdown(box, HIT_PSEASON, prof_sopt.shown, prof_sopt.n, Season_Index(&prof_sopt, prof_season), prof_drop == PDROP_SEASON);
}

const qwl_pmode_t *Prof_SeasonModes(const qwl_profile_t *P, const char *who)
{
	static qwl_pseason_t S;   // a past one's (the profile has the one on now's)
	if (!prof_season) return P->modes;
	QWL_API_ProfileSeason(who, prof_season, &S);
	return S.modes;
}

qwl_seasonm_t Prof_SeasonMatches(const qwl_profile_t *P, const char *who)
{
	static qwl_pmatches_t M;
	int id = prof_season ? prof_season : prof_sopt.live;
	qwl_seasonm_t out;
	if (!id) {   // no season known: the profile's latest, any season
		out.items = P->matches; out.n = P->match_count; out.state = P->state; out.error = P->error;
		return out;
	}
	QWL_API_ProfileSeasonMatches(who, id, &M);
	out.items = M.items; out.n = M.count; out.state = M.state; out.error = M.error;
	return out;
}

// The season's dropdown: its box toggles it; an option picks it (the tab's content in anew).
static qbool Season_Click(int id, int was_open)
{
	if (id == HIT_PSEASON) { prof_drop = was_open == PDROP_SEASON ? PDROP_NONE : PDROP_SEASON; UI_Sound(QWL_SND_TICK); }
	else if (id > HIT_PSEASON && id <= HIT_PSEASON_LAST) {
		int k = id - HIT_PSEASON - 1;
		if (k >= prof_sopt.n) return true;   // past its options: outside it (the page closed it)
		if (prof_season != prof_sopt.ids[k]) { prof_season = prof_sopt.ids[k]; prof_tab_t0 = UI_Now(); }
		UI_Sound(QWL_SND_TICK);
	}
	else return false;
	return true;
}

// Entrance of the i-th element of the current tab's content.
float TabIn(int i, float step, float dur)
{
	return Stagger(ViewClock(prof_tab_t0), i, step, dur);
}

static void Profile_Show(const char *who, int ptab)
{
	strlcpy(prof_user, who, sizeof(prof_user));
	prof_tab = ptab;
	prof_tab_t0 = UI_Now();
	UI_ScrollReset(&prof_scroll);
	if (tab == TAB_PROFILE) {   // in place: the page arrives again, on its new player
		page_t0 = UI_Now();
		UI_Sound(QWL_SND_TICK);
		UI_Sound(QWL_SND_WHOOSH);
	}
	else Page_Go(TAB_PROFILE);
}

// Open `name`'s profile (the signed-in player's own for NULL / their name).
void Profile_Open(const char *name)
{
	qwl_me_t me = QWL_API_Me();
	const char *who = (name && name[0] && strcasecmp(name, me.username)) ? name : "";
	if (tab == TAB_PROFILE && !strcasecmp(prof_user, who)) return;
	if (prof_hist_n == PROF_HIST) {
		memmove(prof_hist, prof_hist + 1, sizeof(prof_hist[0]) * (PROF_HIST - 1));
		prof_hist_n--;
	}
	prof_hist[prof_hist_n].tab = tab;
	prof_hist[prof_hist_n].ptab = prof_tab;
	strlcpy(prof_hist[prof_hist_n].user, prof_user, sizeof(prof_hist[0].user));
	prof_hist_n++;
	Profile_Show(who, 0);
}

// Back to where the profile was opened from (home when nothing opened it).
static void Profile_Back(void)
{
	if (!prof_hist_n) {
		if (prof_user[0]) Profile_Show("", 0);
		else Page_Go(TAB_HOME);
		return;
	}
	prof_hist_n--;
	if (prof_hist[prof_hist_n].tab == TAB_PROFILE) Profile_Show(prof_hist[prof_hist_n].user, prof_hist[prof_hist_n].ptab);
	else {
		strlcpy(prof_user, prof_hist[prof_hist_n].user, sizeof(prof_user));
		prof_tab = prof_hist[prof_hist_n].ptab;
		Page_Go(prof_hist[prof_hist_n].tab);
	}
}





const char *ProfileWho(void)
{
	static char who[64];
	qwl_me_t me = QWL_API_Me();
	strlcpy(who, prof_user[0] ? prof_user : me.username, sizeof(who));
	return who;
}
// A section's title (the overview's columns, mastery, statistics).
void Draw_OvTitle(float x, float y, float w, const char *title)
{
	Draw_SectionTitle(x, y, w, OV_TITLE, title, NULL);
}

// ---- the header, on every tab -----------------------------------------------
//
// Overwatch's layout, our own card: the player's profile card (their living
// cover, their portrait in its frame) stands on the left; across it, at its
// middle, a banner — cut on a slant at its end, large hexes in the accent
// fading out from behind the card. On it: the name big, the clans under it
// on their own banners; the main mode, said plainly, its tier's sigil
// living; and their whole record, all modes, said so.

#define PH_CARD WP(180)                // the card's width (3:4): the header's height is its
#define PH_BAN  WP(150)                // the banner's height, centred on the card
#define PH_SLANT (96.0f / 256.0f)       // the banner's end: across per down (slant-cap)

// The mode they've played most: the header speaks for it.
static int ProfileMainMode(const qwl_profile_t *P)
{
	int i, best = 0, most = -1;
	for (i = 0; i < QWL_PROFILE_MODES; i++) {
		int g = P->modes[i].wins + P->modes[i].losses;
		if (g > most) { most = g; best = i; }
	}
	return best;
}

// A clan's colours, for its banner: the profile names the clan, the clans'
// directory has its kit. Looked up once a clan (not every frame); one the
// directory doesn't hold keeps the default kit.
typedef struct { char slug[48]; int top, bottom; qbool known; } qwl_clan_look_t;
TRANSIENT static qwl_clan_look_t clan_looks[2];   // [0] their 4on4 clan, [1] their 2on2

static const qwl_clan_look_t *ClanLook(int k, const char *slug)
{
	qwl_clan_look_t *L = &clan_looks[k];
	if (strcmp(L->slug, slug)) {
		memset(L, 0, sizeof(*L));
		strlcpy(L->slug, slug, sizeof(L->slug));
		L->top = 4; L->bottom = 13;   // red over blue until it's found
	}
	if (!L->known && slug[0]) {
		static qwl_clans_t dir;
		int i;
		QWL_API_Clans(k ? "2on2" : "4on4", &dir);
		for (i = 0; i < dir.count; i++) {
			if (strcmp(dir.clans[i].slug, slug)) continue;
			L->top = dir.clans[i].topcolor;
			L->bottom = dir.clans[i].bottomcolor;
			break;
		}
		L->known = i < dir.count || dir.state == QWL_LADDER_READY || dir.state == QWL_LADDER_FAILED;
	}
	return L;
}

// A figure over its label, left at x, as wide as the wider; returns that width.
static float Draw_HeadFigure(float x, float top, const char *value, const char *label, color_t c)
{
	qwl_text_t v = THead(WP(24), c), l = TLabel(WP(8.5f), COL_FG_DIM);
	float w;
	l.track = 0.3f;
	w = max(UI_TextWidth(v, value), UI_TextWidth(l, label));
	UI_TextBox(Rect(x, top, w, 0), v, HA_CENTER, VA_TOP, value);
	UI_TextBox(Rect(x, top + UI_CapHeight(v) + WP(11), w, 0), l, HA_CENTER, VA_TOP, label);
	return w;
}

// Every mode they're ranked in, best first, as many as fit in r, under a
// COMPETITIVE head, as Overwatch's rank plates: a plate washed in the tier's
// colour from its left, its right end pointed (a pennant laid down); the emblem
// (living) larger than the plate, over its left end; the mode over the tier;
// its place on the ladder at its end.
static void Draw_RankedModes(qwl_rect_t r, const qwl_profile_t *P)
{
	int order[QWL_PROFILE_MODES], n = 0, i, j;
	qwl_text_t hd = TLabel(WP(9), COL_FG_DIM), md = TLabel(WP(8.5f), COL_WHITE), tn = THead(WP(14), COL_WHITE);
	float ph = WP(44), em = WP(70), tw = WP(236), tg = WP(10), slant = ph * 0.42f, x = r.x, top, cy;   // slant: the point's length
	hd.track = 0.3f; md.track = 0.25f; tn.track = 0.03f;
	for (i = 0; i < QWL_PROFILE_MODES; i++) {   // ranked, by points (insertion: seven at most)
		if (!P->modes[i].played) continue;
		for (j = n; j > 0 && P->modes[order[j - 1]].elo < P->modes[i].elo; j--) order[j] = order[j - 1];
		order[j] = i;
		n++;
	}
	top = r.y + (r.h - (UI_CapHeight(hd) + WP(8) + em)) / 2;
	UI_TextAt(x, top, hd, n ? "COMPETITIVE" : "NOT RANKED YET");
	cy = top + UI_CapHeight(hd) + WP(8) + em / 2;
	for (i = 0; i < n; i++) {
		int ti = TierByElo(P->modes[order[i]].elo);
		color_t tc = QWL_RGB(tiers[ti].hex, 255);
		qwl_rect_t pl = Rect(x + em * 0.4f, cy - ph / 2, tw - em * 0.4f - slant, ph);
		float tx = x + em + WP(8), ty = cy - (UI_CapHeight(md) + WP(8) + UI_CapHeight(tn)) / 2;
		if (x + tw > r.x + r.w) {   // no room for this one: how many more
			UI_TextBox(Rect(x, cy - ph / 2, 0, ph), THead(WP(18), COL_FG_2), HA_LEFT, VA_MIDDLE, va("+%d", n - i));
			break;
		}
		// the plate: its body and its point (two triangles, its upper and lower half), the tier's colour washed in from the left
		UI_Fill(pl, COL_ROW_HOT);
		{   // a pixel into the body: the triangles' soft edge would leave a seam
			float px = 1.0f / qwl_ui.s;
			UI_PicTint(Rect(pl.x + pl.w - px, pl.y, slant + px, ph / 2), "slant-cap-v", COL_ROW_HOT, 1.0f);
			UI_PicTint(Rect(pl.x + pl.w - px, pl.y + ph / 2, slant + px, ph / 2), "slant-cap", COL_ROW_HOT, 1.0f);
		}
		UI_PicTint(Rect(pl.x, pl.y, pl.w * 0.85f, ph), "hwash", tc, 0.32f);
		UI_Fill(Rect(pl.x, pl.y, WP(3), ph), tc);
		// the emblem over its left end, larger than it
		Draw_TierBadge(Rect(x, cy - em / 2, em, em), ti, true);
		{   // its place on the ladder at the plate's end, in the place's colour
			const qwl_pmode_t *pm = &P->modes[order[i]];
			qwl_text_t rk = THead(WP(22), RankColor(pm->rank, COL_WHITE));
			float rw = 0;
			if (pm->rank > 0) {
				const char *rs = va("#%d", pm->rank);
				rw = UI_TextWidth(rk, rs) + WP(10);
				UI_TextAt(pl.x + pl.w - UI_TextWidth(rk, rs), cy - UI_CapHeight(rk) / 2, rk, rs);
			}
			UI_TextAt(tx, ty, md, UI_Upper(qwl_modes[order[i]].label));
			tn.color = COL_WHITE;
			UI_TextFit(tx, ty + UI_CapHeight(md) + WP(8), tn, pl.x + pl.w - rw - tx, tiers[ti].label);
		}
		x += tw + tg;
	}
}

static void Draw_ProfileHeader(qwl_rect_t r, const qwl_profile_t *P, const qwl_card_t *wear, qbool own)
{
	qwl_rect_t card = Rect(r.x, r.y, PH_CARD, PH_CARD * 4 / 3);
	// with the hex frame the portrait leads, as Overwatch's does: a slimmer
	// band, the frame larger and breaking out over its top and foot
	qbool hexed = own && qwl_hexframe.integer;
	float banh = hexed ? WP(112) : PH_BAN;
	float slant = banh * PH_SLANT, by = card.y + (card.h - banh) / 2, x, ranked_x;
	qwl_rect_t ban = Rect(r.x + PH_CARD / 2, by, r.w - PH_CARD / 2 - slant, banh);   // from behind the card's middle; its slanted end after
	int mm = ProfileMainMode(P), ti = TierByElo(P->modes[mm].elo);
	color_t tier = QWL_RGB(tiers[ti].hex, 255);   // their main mode's: the card's light

	// the banner: its body and slanted end, the hexes out from behind the card, an accent line along its top and foot
	UI_Fill(ban, COL_ROW);
	UI_PicTint(Rect(ban.x + ban.w, ban.y, slant, ban.h), "slant-cap-v", COL_ROW, 1.0f);
	UI_PicTint(Rect(ban.x, ban.y, ban.w * 0.7f, WP(2)), "hwash", COL_ACCENT, 0.9f);
	UI_PicTint(Rect(ban.x, ban.y + ban.h - WP(2), ban.w * 0.4f, WP(2)), "hwash", COL_ACCENT, 0.5f);

	// the card: the tier's light behind it, a shadow under it, then the card itself (no name: it's on the banner);
	// qwl_hexframe 1 (dev, this machine only): your own shows the animated hex frame and its hero instead
	if (hexed) {
		Draw_HexFrame(RCentered(card, WP(206), WP(206)), HFRAME_OVERLOAD, wear->avatar, "hooded", FX_PROFILE_HEX);
	}
	else {
		qwl_card_t c = *wear;
		UI_PicTint(RInset(card, -card.w * 0.6f), "glow-white", tier, 0.3f);
		UI_Drop(card, 22, 1.0f);
		c.name = "";
		UI_ProfileCard(card, &c);
	}

	x = card.x + card.w + WP(36);
	// the name and flag; their clans under them, each on its banner
	{
		qwl_text_t nm = THead(WP(46), COL_WHITE), cn = TS(F_DISPLAY, WP(14), 0.02f, COL_WHITE), cm = TLabel(WP(8), COL_FG_DIM);
		qbool any = P->clans[0].name[0] || P->clans[1].name[0];
		float bw = WP(22), bh = WP(31), ny = by + (banh - UI_CapHeight(nm) - (any ? WP(18) + bh : 0)) / 2, nw, cx = x;
		int k;
		nm.track = 0.01f; cm.track = 0.3f;
		nm.upper = false;   // the name as they wrote it
		nw = UI_TextAt(x, ny, nm, P->username);
		nw += WP(14) + Draw_Flag(x + nw + WP(14), ny + UI_CapHeight(nm) / 2, P->country);
		for (k = 0; k < 2; k++) {
			const qwl_clan_look_t *L;
			float cy = ny + UI_CapHeight(nm) + WP(18), tw;
			if (!P->clans[k].name[0]) continue;
			L = ClanLook(k, P->clans[k].slug);
			Draw_Banner(Rect(cx, cy, bw, bh), P->clans[k].name, P->clans[k].team, L->top, L->bottom, 0.2f);
			tw = UI_TextAt(cx + bw + WP(10), cy + WP(3), cn, P->clans[k].name);
			UI_TextAt(cx + bw + WP(10), cy + WP(3) + UI_CapHeight(cn) + WP(7), cm, k ? "2ON2 CLAN" : "4ON4 CLAN");
			cx += bw + WP(10) + max(tw, UI_TextWidth(cm, "4ON4 CLAN")) + WP(26);
		}
		x += max(nw, cx - x) + WP(40);
	}
	UI_Fill(Rect(x, by + WP(30), 1, banh - WP(60)), COL_RULE_STRONG);
	x += WP(40);

	ranked_x = x;   // the modes they're ranked in go here, once the record's place on the right is known
	if (P->state != QWL_LADDER_READY) return;   // their record and ranks not in (or failed): none made up

	// their whole record, all modes (said so over it), right-aligned; their Twitch at the end
	{
		qwl_text_t hd = TLabel(WP(9), COL_FG_DIM);
		float right = ban.x + ban.w - WP(10), top, fx, gw = 0;
		int i, wins = 0, games = 0;
		char m[16], wr[16];
		hd.track = 0.3f;
		for (i = 0; i < QWL_PROFILE_MODES; i++) { wins += P->modes[i].wins; games += P->modes[i].wins + P->modes[i].losses; }
		strlcpy(m, FmtThousands(games), sizeof(m));
		snprintf(wr, sizeof(wr), games ? "%d%%" : "-", games ? (int)(100.0f * wins / games + 0.5f) : 0);
		if (P->twitch[0]) {
			qwl_text_t t = TLabel(WP(10), COL_WHITE);
			float bw = WP(34) + UI_TextWidth(t, "TWITCH") + WP(18);
			qwl_rect_t b = Rect(right - bw, by + (banh - WP(38)) / 2, bw, WP(38));
			t.track = 0.2f;
			UI_Card(b, UI_Hover() == HIT_PTWITCH ? COL_TWITCH_HOT : COL_TWITCH);
			UI_Pic(Rect(b.x + WP(12), b.y + b.h / 2 - WP(8), WP(16), WP(16)), "icon-twitch", 1.0f);
			UI_TextBox(Rect(b.x + WP(34), b.y, b.w, b.h), t, HA_LEFT, VA_MIDDLE, "TWITCH");
			UI_Region(HIT_PTWITCH, b);
			right = b.x - WP(36);
		}
		{   // their widths first, to right-align them as a group
			qwl_text_t v = THead(WP(24), 0), l = TLabel(WP(8.5f), 0);
			l.track = 0.3f;
			gw = max(UI_TextWidth(v, m), UI_TextWidth(l, "MATCHES")) + max(UI_TextWidth(v, wr), UI_TextWidth(l, "WIN RATE")) + WP(30);
			top = by + (banh - (UI_CapHeight(hd) + WP(16) + UI_CapHeight(v) + WP(11) + UI_CapHeight(l))) / 2;
		}
		fx = right - gw;
		if (fx < ranked_x + WP(200)) fx = right;   // no room for the record: the modes first
		else {
			UI_Fill(Rect(fx - WP(40), by + WP(30), 1, banh - WP(60)), COL_RULE_STRONG);
			UI_TextAt(fx, top, hd, "ALL MODES");
		top += UI_CapHeight(hd) + WP(16);
			fx += Draw_HeadFigure(fx, top, m, "MATCHES", COL_WHITE) + WP(30);
			Draw_HeadFigure(fx, top, wr, "WIN RATE", COL_WHITE);
			fx = right - gw - WP(56);
		}
		Draw_RankedModes(Rect(ranked_x, by, fx - ranked_x, banh), P);
	}
}

static void Draw_Profile(float dt)
{
	qwl_me_t me = QWL_API_Me();
	static qwl_profile_t snap;   // kept between frames: refreshed only when it changes
	qwl_profile_t *P = &snap;
	const char *who = ProfileWho();
	qbool own = !prof_user[0];
	float m = PageMargin(), x0 = m, w = CW - 2 * m, y0, cy, e, old, bottom;
	qwl_ov_drops_t drops;

	memset(&drops, 0, sizeof(drops));
	QWL_API_Profile(who, P);
	Prof_Season();
	if (!P->username[0]) strlcpy(P->username, who, sizeof(P->username));
	if (own && P->state != QWL_LADDER_READY) {
		strlcpy(P->avatar, me.avatar_id, sizeof(P->avatar));
		strlcpy(P->cover, me.cover_id, sizeof(P->cover));
		strlcpy(P->frame, me.frame_id, sizeof(P->frame));
	}
	else if (P->state != QWL_LADDER_READY) {
		int sd = Seed_Find(who);
		if (sd >= 0) {
			strlcpy(P->avatar, seeds[sd].avatar, sizeof(P->avatar));
			strlcpy(P->cover, seeds[sd].cover, sizeof(P->cover));
			strlcpy(P->frame, seeds[sd].frame, sizeof(P->frame));
		}
	}
	else Seed_Player(who, P->avatar, P->cover, P->frame);
	QWL_API_Clips(who, "new", "", &prof_clips);   // the CLIPS tab's count (the top bar's)

	// RELICS is a room of its own: the whole screen, no header, no scroll
	if (prof_tab == PROF_RELICS) {
		Relics_Draw(who, P->username);
		return;
	}

	// the page scrolls under the top bar, header and all
	UI_ScrollStep(&prof_scroll, dt);
	y0 = BAR_H + WP(30) - prof_scroll.pos;
	e = HeaderIn(0, 0, 0.7f); old = PushAlpha(e);
	{   // what they wear; on CUSTOMIZATION, the item picked tried on (the snapshot left as it is)
		const qwl_item_t *it = own && prof_tab == PROF_CUSTOM ? Customization_Preview() : NULL;
		qwl_card_t wear;
		wear.name = P->username; wear.avatar = P->avatar; wear.cover = P->cover; wear.frame = P->frame; wear.online = P->online;
		if (it && it->kind == QWL_KIND_AVATAR) wear.avatar = it->id;
		else if (it && it->kind == QWL_KIND_COVER) wear.cover = it->id;
		else if (it) wear.frame = it->id;
		Draw_ProfileHeader(Rect(x0, y0 + WP(18) * (1 - e), w, PH_CARD * 4 / 3), P, &wear, own);
	}
	PopAlpha(old);

	cy = y0 + PH_CARD * 4 / 3 + WP(40);
	switch (prof_tab) {
	case PROF_OVERVIEW:   // all of it the profile's: not in, nothing to show but why
		if (P->state != QWL_LADDER_READY) {
			Draw_Fetch(Rect(x0, cy, w, FETCH_PANEL_H), P->state, "THE PROFILE", P->error);
			bottom = cy + FETCH_PANEL_H;
		}
		else bottom = ProfOverview_Draw(x0, cy, w, P, who, &drops, dt);
		break;
	case PROF_MATCHES:
		bottom = cy + ProfMatches_Draw(x0, cy, w, P);
		break;
	case PROF_STATS:
		bottom = ProfStats_Draw(x0, cy, w, P, who, dt);
		break;
	case PROF_MASTERY:
		bottom = ProfMastery_Draw(x0, cy, w, who);
		break;
	case PROF_ACHIEVEMENTS:
		bottom = ProfAch_Draw(x0, cy, w, who, dt);
		break;
	case PROF_CLIPS:
		bottom = Draw_ClipsTab(x0, cy, w, who, dt);
		break;
	default:
		bottom = own ? Draw_Customization(x0, cy, w, dt) : cy;
		break;
	}

	// how far the page can scroll: its bottom, plus air, past the footer line
	prof_scroll.max = max(0.0f, bottom + prof_scroll.pos + WP(30) - PAGE_BOTTOM);
	// content fades out into the footer rather than being cut by it
	Draw_ScrollShade(&prof_scroll, 0, CW);
	if (P->state == QWL_LADDER_FAILED && prof_tab != PROF_OVERVIEW && prof_tab != PROF_MATCHES)   // (those two say it in full)
		Draw_Fetch(Rect(x0 + w / 2, BAR_H + WP(4), w / 2, WP(30)), P->state, "THE PROFILE", P->error);
	if (own && prof_tab == PROF_CUSTOM) Draw_CustomizationBar();
	// the tabs' dropdowns last: open, they lie over the rest
	if (prof_tab == PROF_MATCHES) ProfMatches_Dropdowns(x0, cy, w);
	if (prof_tab == PROF_STATS) ProfStats_Dropdowns(x0, cy);
	if (prof_tab == PROF_OVERVIEW) ProfOverview_Dropdowns(&drops);
}

// ---------------------------------------------------------------------------
// the page

// The avatar is always your own profile, back leading to where you were.
static qbool Profile_Nav(void)
{
	Profile_Open(NULL);
	return true;
}

static qbool Profile_Click(int id)
{
	int was = prof_drop;
	if (prof_tab == PROF_CUSTOM && Customization_Click(id)) return true;
	if (prof_tab == PROF_RELICS && Relics_Click(id)) return true;
	prof_drop = PDROP_NONE;   // any click closes an open dropdown (its box toggles it again)
	if (id == HIT_PTWITCH) {
		static qwl_profile_t p;   // a snapshot copy, to read the channel from
		QWL_API_Profile(ProfileWho(), &p);
		if (p.twitch[0]) { QWL_API_OpenURL(va("https://www.twitch.tv/%s", p.twitch)); UI_Sound(QWL_SND_TICK); }
		return true;
	}
	return Season_Click(id, was) || ProfOverview_Click(id, was) || ProfMatches_Click(id, was) || ProfStats_Click(id, was) || ProfAch_Click(id, was);
}

static qbool Profile_Key(int key, wchar unichar)
{
	if (key == K_ESCAPE && prof_drop) { prof_drop = PDROP_NONE; return true; }   // an open dropdown first
	if (prof_tab == PROF_OVERVIEW && ProfOverview_Key(key)) return true;
	return false;
}

static void Profile_Mouse(const mouse_state_t *ms)
{
	if (prof_tab == PROF_RELICS) Relics_Mouse(ms);
}

static void Profile_Hover(int id)
{
	ProfMatches_Hover(id);
}

// qwl_profile [name [tab]]: a player's profile (yours for ""), a tab of it
static qbool Profile_Command(const char *name)
{
	if (strcmp(name, "qwl_profile")) return false;
	if (Cmd_Argc() > 1) Profile_Open(Cmd_Argv(1));
	else Profile_Show("", 0);
	if (Cmd_Argc() > 2) Profile_Tab(atoi(Cmd_Argv(2)));
	return true;
}

static void Profile_Persist(qwl_persist_t *p)
{
	PERSIST(p, prof_user);
	PERSIST(p, prof_tab);
	PERSIST(p, prof_hist);
	PERSIST(p, prof_hist_n);
	PERSIST(p, prof_season);
	ProfOverview_Persist(p);
	ProfMatches_Persist(p);
	ProfStats_Persist(p);
	ProfAch_Persist(p);
	Customization_Persist(p);
	PERSIST(p, prof_scroll);
}

// Its tabs, in the top bar: a profile is a place stepped into (Overwatch's).
static const char *Profile_TabLabel(int i)
{
	static char clips[24];
	if (i == PROF_CUSTOM && prof_user[0]) return NULL;   // someone else's: no CUSTOMIZATION
	if (i != PROF_CLIPS || !prof_clips.total) return prof_tab_names[i];
	snprintf(clips, sizeof(clips), "CLIPS  %d", prof_clips.total);
	return clips;
}

static int Profile_TabNow(void)
{
	return prof_tab;
}

static void Profile_Prefetch(void)
{
	Relics_Prefetch();
	Customization_Prefetch();
}

static const qwl_navtabs_t profile_topnav = { Profile_TabLabel, PROF_TABS, Profile_TabNow, Profile_Tab };

const qwl_page_t page_profile = { .draw = Draw_Profile, .nav = Profile_Nav, .click = Profile_Click, .key = Profile_Key, .scroll = &prof_scroll,
                                  .hover = Profile_Hover, .command = Profile_Command, .mouse = Profile_Mouse, .prefetch = Profile_Prefetch, .persist = Profile_Persist,
                                  .topnav = &profile_topnav, .back = Profile_Back };

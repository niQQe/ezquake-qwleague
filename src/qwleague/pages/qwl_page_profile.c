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
static const char *const prof_tab_names[PROF_TABS] = { "OVERVIEW", "MATCHES", "STATISTICS", "MASTERY", "ACHIEVEMENTS", "RELICS", "CLIPS", "CUSTOMIZATION" };
static char   prof_user[PROF_USER_LEN];   // "" = the signed-in player
static int    prof_tab = 0;
TRANSIENT double prof_tab_t0 = -10;               // the tab's content enters from here
TRANSIENT static qwl_clips_t prof_clips;          // the player's clips: the CLIPS tab's count
TRANSIENT static qwl_profile_t prof_snap;         // the profile up, a snapshot: QWLA_CacheGet copies only what's newer
#define PROF_HIST 8   // the places a profile was opened from, kept for BACK
typedef struct { qwl_tab_t tab; char user[PROF_USER_LEN]; int ptab; } qwl_prof_back_t;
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
	Sound_Play(QWL_SND_TICK);
}

// ---- the season looked at, OVERVIEW's and STATISTICS' -----------------------
//
// The one on now unless another is picked: their standing in it, its matches
// (the chart of their points), its career.

int prof_season;                                                   // its id, 0 the one on now
qbool prof_season_all;                                             // STATISTICS': every season instead
int prof_hist_season = QWL_SEASON_ALL;                             // MATCHES' own
TRANSIENT static qwl_season_opts_t prof_sopt = SEASON_OPTS_INIT;   // the seasons to pick from
TRANSIENT static qwl_season_t     prof_season_now;   // snapshots (QWLA_CacheGet copies only what's newer): the season on now...
TRANSIENT static qwl_pseason_t    prof_season_past;  // ...their standing in a past one (the profile has the one on now's)...
TRANSIENT static qwl_pmatches_t   prof_season_m;     // ...and its matches

// The seasons to pick from kept current (one no longer listed: back to the one on now).
static void Prof_Season(void)
{
	QWL_API_Season(&prof_season_now);
	Season_Options(&prof_sopt, &prof_season_now);
	Season_Keep(&prof_sopt, &prof_season);
	if (prof_hist_season != QWL_SEASON_ALL) Season_Keep(&prof_sopt, &prof_hist_season);
}

// The tab's pick: a season's id (0 the one on now), or QWL_SEASON_ALL.
static int Prof_SeasonPick(void)
{
	if (prof_tab == PROF_MATCHES) return prof_hist_season;
	return prof_tab == PROF_STATS && prof_season_all ? QWL_SEASON_ALL : prof_season;
}

void Draw_ProfSeasonDrop(qwl_rect_t box)
{
	const char *opts[1 + SEASON_OPTS];
	int pick = Prof_SeasonPick(), at = Season_Index(&prof_sopt, pick);
	if (prof_tab == PROF_OVERVIEW) {   // one season at a time
		UI_Dropdown(box, HIT_PSEASON, prof_sopt.shown, prof_sopt.n, at, prof_drop == PDROP_SEASON);
		return;
	}
	opts[0] = prof_tab == PROF_MATCHES ? "ALL SEASONS" : "ALL TIME";
	memcpy(opts + 1, prof_sopt.shown, sizeof(prof_sopt.shown[0]) * prof_sopt.n);
	UI_Dropdown(box, HIT_PSEASON, opts, 1 + prof_sopt.n, pick == QWL_SEASON_ALL ? 0 : at < 0 ? -1 : 1 + at, prof_drop == PDROP_SEASON);
}

int Prof_PlacementGames(void)
{
	return prof_season_now.state == QWL_LADDER_READY ? prof_season_now.placement_games : 0;
}

qwl_seasonp_t Prof_SeasonModes(const qwl_profile_t *P, const char *who)
{
	qwl_seasonp_t out;
	if (!prof_season) {
		out.modes = P->modes; out.state = P->state; out.error = P->error;
		return out;
	}
	QWL_API_ProfileSeason(who, prof_season, &prof_season_past);
	out.modes = prof_season_past.modes; out.state = prof_season_past.state; out.error = prof_season_past.error;
	return out;
}

qwl_seasonm_t Prof_SeasonMatches(const qwl_profile_t *P, const char *who, int season)
{
	int id = season == QWL_SEASON_ALL ? 0 : season ? season : prof_sopt.live;
	qwl_seasonm_t out;
	if (!id) {   // every season, or none known: the profile's latest
		out.items = P->matches; out.n = P->match_count; out.state = P->state; out.error = P->error;
		return out;
	}
	QWL_API_ProfileSeasonMatches(who, id, &prof_season_m);
	out.items = prof_season_m.items; out.n = prof_season_m.count; out.state = prof_season_m.state; out.error = prof_season_m.error;
	return out;
}

// The season's dropdown: its box toggles it; an option picks it (the tab's
// content in anew). STATISTICS' and MATCHES' lead with every season.
static qbool Season_Click(int id, int was_open)
{
	if (id == HIT_PSEASON) { prof_drop = was_open == PDROP_SEASON ? PDROP_NONE : PDROP_SEASON; Sound_Play(QWL_SND_TICK); }
	else if (id > HIT_PSEASON && id <= HIT_PSEASON_LAST) {
		int k = id - HIT_PSEASON - 1;
		qbool all = prof_tab != PROF_OVERVIEW && k == 0;
		int pick;
		if (prof_tab != PROF_OVERVIEW) k--;   // (the seasons under it)
		if (!all && k >= prof_sopt.n) return true;   // past its options: outside it (the page closed it)
		pick = all ? QWL_SEASON_ALL : prof_sopt.ids[k];
		if (prof_tab == PROF_MATCHES) {
			if (pick != prof_hist_season) { prof_hist_season = pick; prof_tab_t0 = UI_Now(); UI_ScrollReset(&prof_scroll); }
		}
		else if (all != prof_season_all || (!all && prof_season != pick)) {
			prof_season_all = all;
			prof_season = all ? 0 : pick;
			prof_tab_t0 = UI_Now();
		}
		Sound_Play(QWL_SND_TICK);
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
		qwl_page_t0 = UI_Now();
		Sound_Play(QWL_SND_TICK);
		Sound_Play(QWL_SND_WHOOSH);
	}
	else Page_Go(TAB_PROFILE);
}

// Open `name`'s profile (the signed-in player's own for NULL / their name).
void Profile_Open(const char *name)
{
	const char *who = (name && name[0] && strcasecmp(name, Me_Now()->username)) ? name : "";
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

// Whose profile is up.
static const char *ProfileWho(void)
{
	return prof_user[0] ? prof_user : Me_Now()->username;
}

// Profile mode i (qwl_profile_mode_ids' order) as PLAY names it: by its id,
// not its place.
const char *ProfModeLabel(int i)
{
	int k;
	for (k = 0; k < QWL_MODES; k++) if (!strcmp(qwl_modes[k].id, qwl_profile_mode_ids[i])) return qwl_modes[k].label;
	return qwl_profile_mode_ids[i];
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
// middle, a banner — straight, its corners rounded, large hexes in the accent
// fading out from behind the card. On it: the name big, the clans under it
// on their own banners; then every mode they're ranked in, its tier's sigil
// living; their Twitch (when they have one) at its end.

#define PH_CARD WP(180)                // the card's width (3:4): the header's height is its
#define PH_BAN  WP(150)                // the banner's height, centred on the card
#define PH_HEAD_PX WP(11)              // the ranks' heading: this big...
#define PH_HEAD_Y  WP(18)              // ...this far down the banner; the ranks centred under it, to this far from its foot
#define PH_LABEL_PX WP(10.5f)          // the labels: the modes over their tiers, the clans'
#define PH_PLATE_WASH  0.4f            // a rank plate: its tier's colour washed in this strongly at its left...
#define PH_PLATE_POLY  0.3f            // ...the facets over it this strongly (both fading out right)
#define PH_PLATE_W     WP(268)         // a rank plate's width, its emblem's included
#define PH_BTN_H       WP(38)          // the banner's buttons (EDIT PROFILE, TWITCH): this tall...
#define PH_BTN_PAD     WP(18)          // ...their label this far in from their right edge (EDIT PROFILE's: both)

// A Twitch handle fit to put in a link: Twitch's own letters (A-Z, 0-9, _)
// and nothing else; else no link is offered.
static qbool TwitchHandle(const char *h)
{
	int n = 0;
	for (; *h; h++, n++) if (!isalnum((unsigned char)*h) && *h != '_') return false;
	return n > 0 && n <= 25;
}

// Your own header's EDIT PROFILE, its right edge at right, centred on the
// banner (by, banh): the website's settings, where a profile's edited. Where
// what's left of it ends.
static float Draw_EditProfile(float right, float by, float banh)
{
	qwl_text_t t = TLabel(WP(10), COL_WHITE);
	float bw;
	qwl_rect_t b;
	t.track = 0.2f;
	bw = UI_TextWidth(t, "EDIT PROFILE") + 2 * PH_BTN_PAD;
	b = Rect(right - bw, by + (banh - PH_BTN_H) / 2, bw, PH_BTN_H);
	UI_Card(b, UI_Hover() == HIT_PEDIT ? COL_SURFACE_3 : COL_SURFACE_2);
	UI_TextBox(b, t, HA_CENTER, VA_MIDDLE, "EDIT PROFILE");
	UI_Region(HIT_PEDIT, b);
	if (UI_Hover() == HIT_PEDIT) UI_Tooltip("Your bio, country, Twitch and account, on the website. Opens in your browser.");
	return b.x - WP(16);
}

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
TRANSIENT static qwl_clans_t     clan_dir;        // the directory they're looked up in (a snapshot)

static const qwl_clan_look_t *ClanLook(int k, const char *slug)
{
	qwl_clan_look_t *L = &clan_looks[k];
	if (strcmp(L->slug, slug)) {
		memset(L, 0, sizeof(*L));
		strlcpy(L->slug, slug, sizeof(L->slug));
		L->top = 4; L->bottom = 13;   // red over blue until it's found
	}
	if (!L->known && slug[0]) {
		int i;
		QWL_API_Clans(k ? "2on2" : "4on4", &clan_dir);
		for (i = 0; i < clan_dir.count; i++) {
			if (strcmp(clan_dir.clans[i].slug, slug)) continue;
			L->top = clan_dir.clans[i].topcolor;
			L->bottom = clan_dir.clans[i].bottomcolor;
			break;
		}
		L->known = i < clan_dir.count || clan_dir.state == QWL_LADDER_READY || clan_dir.state == QWL_LADDER_FAILED;
	}
	return L;
}

// A rank plate's band, pl: the colour washed in from its left, the overview's
// ranking tile's facets over it, as faint, fading out the same way (in thin
// strips, each fainter), lighting in waves.
static void Draw_PlateBand(qwl_rect_t pl, color_t c)
{
	UI_PicTint(pl, "hwash", c, PH_PLATE_WASH);
	Draw_FacetBand(pl, c, PH_PLATE_POLY, 1, 0);
}

// Ranked in nothing: one plate as a rank's, in grey (the unranked emblem,
// PLAY's, over its left end, UNRANKED on it) at r's left, its middle at cy,
// the emblem em across; beside it `says` (how a rank is earned, or that none
// has been yet), when there's room.
static void Draw_Unranked(qwl_rect_t r, float cy, float em, const char *says)
{
	qwl_text_t md = TLabel(PH_LABEL_PX, COL_FG_DIM), tn = THead(WP(19), COL_FG_2), hint = TBody(WP(15), COL_FG_2);
	float x = r.x, tw = PH_PLATE_W, hw, hh, lh = WP(22), ph = em * 0.66f, tx = x + em + WP(10), hx = x + tw + WP(24);
	float ty = cy - (UI_CapHeight(md) + WP(9) + UI_CapHeight(tn)) / 2;

	md.track = 0.25f;
	tn.track = 0.03f;
	Draw_PlateBand(Rect(x + em / 2, cy - ph / 2, tw - em / 2, ph), COL_UNRANKED);
	UI_Pic(Rect(x, cy - em / 2, em, em), "tier-unranked", 1.0f);
	UI_TextAt(tx, ty, md, "ALL MODES");
	UI_TextAt(tx, ty + UI_CapHeight(md) + WP(9), tn, "UNRANKED");
	if (hx + WP(160) > r.x + r.w) return;   // no room beside it: the plate says it
	hw = min(r.x + r.w - hx, WP(380));
	hh = UI_ParagraphHeight(hint, hw, lh, says) - lh + UI_CapHeight(hint);   // first cap line to last baseline
	UI_Paragraph(hx, cy - hh / 2, hint, hw, lh, says);   // centred on the plate
}

// A mode's place in the plates: ranked ones by points, best first, then
// those still in placement, most played first.
static qbool Ph_Before(const qwl_pmode_t *a, const qwl_pmode_t *b)
{
	if (a->placed != b->placed) return a->placed;
	return a->placed ? a->elo > b->elo : a->wins + a->losses > b->wins + b->losses;
}

// Every mode they've played, as many as fit in r, under a COMPETITIVE head,
// as rank plates: out from under the emblem (living, larger than the plate)
// a band in the tier's colour (Draw_PlateBand); the mode over the tier; its
// place on the ladder at its end. A mode still in placement (no tier yet,
// the web's): grey, the unranked emblem, IN PLACEMENT, its record at the end.
// Played in none: an UNRANKED plate (Draw_Unranked). own: the profile is yours.
static void Draw_RankedModes(qwl_rect_t r, const qwl_profile_t *P, qbool own)
{
	int order[QWL_PROFILE_MODES], n = 0, i, j;
	qwl_text_t hd = TLabel(PH_HEAD_PX, COL_FG_DIM), md = TLabel(PH_LABEL_PX, COL_FG_2), tn = THead(WP(19), COL_WHITE);
	float head = r.y + PH_HEAD_Y, cy = (head + UI_CapHeight(hd) + WP(10) + r.y + r.h - PH_HEAD_Y) / 2;   // the plates centred under the heading
	float em = min(WP(78), 2 * (cy - head - UI_CapHeight(hd)) - WP(4)), ph = em * 0.66f, tw = PH_PLATE_W, tg = WP(14), x = r.x;
	hd.track = 0.3f; md.track = 0.25f; tn.track = 0.03f;
	for (i = 0; i < QWL_PROFILE_MODES; i++) {   // played, in Ph_Before's order (insertion: five at most)
		if (!P->modes[i].played) continue;
		for (j = n; j > 0 && Ph_Before(&P->modes[i], &P->modes[order[j - 1]]); j--) order[j] = order[j - 1];
		order[j] = i;
		n++;
	}
	UI_TextAt(x, head, hd, "COMPETITIVE");
	if (!n) {
		Draw_Unranked(r, cy, em,
		              own ? "Win your placement games in any mode to earn your first rank." : "No ranked games played this season yet.");
		return;
	}
	for (i = 0; i < n; i++) {
		const qwl_pmode_t *pm = &P->modes[order[i]];
		int ti = TierByElo(pm->elo);
		color_t tc = pm->placed ? QWL_RGB(tiers[ti].hex, 255) : COL_UNRANKED;
		qwl_rect_t pl = Rect(x + em / 2, cy - ph / 2, tw - em / 2, ph);   // from the emblem's middle
		float tx = x + em + WP(10), ty = cy - (UI_CapHeight(md) + WP(9) + UI_CapHeight(tn)) / 2;
		if (x + tw > r.x + r.w) {   // no room for this one: how many more
			UI_TextBox(Rect(x, cy - ph / 2, 0, ph), THead(WP(22), COL_FG_2), HA_LEFT, VA_MIDDLE, va("+%d", n - i));
			break;
		}
		Draw_PlateBand(pl, tc);
		// the emblem over its left end, larger than it
		if (pm->placed) Draw_TierBadge(Rect(x, cy - em / 2, em, em), ti, true);
		else UI_Pic(Rect(x, cy - em / 2, em, em), "tier-unranked", 1.0f);
		{   // its place on the ladder at the plate's end, in the place's colour (in placement: its record)
			qwl_text_t rk = THead(WP(26), RankColor(pm->rank, COL_WHITE));
			float rw = 0;
			if (!pm->placed) rw = Draw_Record(pl.x + pl.w - WP(4), cy, WP(22), pm->wins, pm->losses) + WP(14);
			else if (pm->rank > 0) {
				const char *rs = va("#%d", pm->rank);
				rw = UI_TextWidth(rk, rs) + WP(14);
				UI_TextAt(pl.x + pl.w - WP(4) - UI_TextWidth(rk, rs), cy - UI_CapHeight(rk) / 2, rk, rs);
			}
			UI_TextAt(tx, ty, md, UI_Upper(ProfModeLabel(order[i])));
			tn.color = pm->placed ? COL_WHITE : COL_FG_2;
			UI_TextFit(tx, ty + UI_CapHeight(md) + WP(9), tn, pl.x + pl.w - rw - tx, pm->placed ? tiers[ti].label : "IN PLACEMENT");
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
	float by = card.y + (card.h - banh) / 2, x;
	qwl_rect_t ban = Rect(r.x + PH_CARD / 2, by, r.w - PH_CARD / 2, banh);   // from behind the card's middle to the right edge
	int mm = ProfileMainMode(P), ti = TierByElo(P->modes[mm].elo);
	color_t tier = P->modes[mm].placed ? QWL_RGB(tiers[ti].hex, 255) : COL_UNRANKED;   // their main mode's: the card's light

	// the banner: its body, rounded, out from behind the card
	UI_Card(ban, COL_ROW);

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
		qwl_text_t nm = THead(WP(46), COL_WHITE), cn = TS(F_DISPLAY, WP(15), 0.02f, COL_WHITE), cm = TLabel(PH_LABEL_PX, COL_FG_DIM);
		qbool any = P->clans[0].name[0] || P->clans[1].name[0];
		float bw = WP(22), bh = WP(31), ny = by + (banh - UI_CapHeight(nm) - (any ? WP(18) + bh : 0)) / 2, nw, cx = x;
		int k;
		nm.track = 0.01f; cm.track = 0.3f;
		nm.upper = false;   // the name as they wrote it
		nw = UI_TextAt(x, ny, nm, P->username);
		nw += WP(14) + Draw_Flag(x + nw + WP(14), ny + UI_CapHeight(nm) / 2, P->country);
		for (k = 0; k < 2; k++) {
			const qwl_clan_look_t *L;
			float cy = ny + UI_CapHeight(nm) + WP(18), tw, cw;
			if (!P->clans[k].name[0]) continue;
			L = ClanLook(k, P->clans[k].slug);
			Draw_Banner(Rect(cx, cy, bw, bh), P->clans[k].name, P->clans[k].team, L->top, L->bottom, 0.2f);
			tw = UI_TextAt(cx + bw + WP(10), cy + WP(3), cn, P->clans[k].name);
			UI_TextAt(cx + bw + WP(10), cy + WP(3) + UI_CapHeight(cn) + WP(7), cm, k ? "2ON2 CLAN" : "4ON4 CLAN");
			cw = UI_TextWidth(cm, "4ON4 CLAN");
			cx += bw + WP(10) + max(tw, cw) + WP(26);
		}
		x += max(nw, cx - x) + WP(40);
	}
	UI_Fill(Rect(x, by + WP(24), 1, banh - WP(48)), COL_RULE_STRONG);
	x += WP(40);

	// at the banner's right end: your own, EDIT PROFILE; their Twitch, when they have one; the modes they're ranked in up to them
	{
		float right = ban.x + ban.w - WP(36);
		if (own) right = Draw_EditProfile(right, by, banh);
		if (TwitchHandle(P->twitch)) {
			qwl_text_t t = TLabel(WP(10), COL_WHITE);
			float bw = WP(34) + UI_TextWidth(t, "TWITCH") + PH_BTN_PAD;
			qwl_rect_t b = Rect(right - bw, by + (banh - PH_BTN_H) / 2, bw, PH_BTN_H);
			t.track = 0.2f;
			UI_Card(b, UI_Hover() == HIT_PTWITCH ? COL_TWITCH_HOT : COL_TWITCH);
			UI_Pic(Rect(b.x + WP(12), b.y + b.h / 2 - WP(8), WP(16), WP(16)), "icon-twitch", 1.0f);
			UI_TextBox(Rect(b.x + WP(34), b.y, b.w, b.h), t, HA_LEFT, VA_MIDDLE, "TWITCH");
			UI_Region(HIT_PTWITCH, b);
			if (UI_Hover() == HIT_PTWITCH) UI_Tooltip(va("WATCH %s ON TWITCH", UI_Upper(P->twitch)));
			right = b.x - WP(36);
		}
		if (P->state != QWL_LADDER_READY) return;   // their ranks not in (or failed): none made up
		Draw_RankedModes(Rect(x, by, right - x, banh), P, own);
	}
}

static void Draw_Profile(float dt)
{
	const qwl_me_t *me = Me_Now();
	qwl_profile_t *P = &prof_snap;
	const char *who = ProfileWho();
	qbool own = !prof_user[0];
	float m = PageMargin(), x0 = m, w = CW - 2 * m, y0, cy, e, old, bottom;
	qwl_ov_drops_t drops;
	qwl_card_t wear;

	memset(&drops, 0, sizeof(drops));
	QWL_API_Profile(who, P);
	Prof_Season();
	if (!P->username[0]) strlcpy(P->username, who, sizeof(P->username));
	if (own) {   // yours as you wear them now (the profile's are as it was fetched: an EQUIP since isn't in them)
		strlcpy(P->avatar, me->avatar_id, sizeof(P->avatar));
		strlcpy(P->cover, me->cover_id, sizeof(P->cover));
		strlcpy(P->frame, me->frame_id, sizeof(P->frame));
	}
	else if (P->state != QWL_LADDER_READY) {
		const qwl_seed_t *sd = Seed_At(who);
		if (sd) {
			strlcpy(P->avatar, sd->avatar, sizeof(P->avatar));
			strlcpy(P->cover, sd->cover, sizeof(P->cover));
			strlcpy(P->frame, sd->frame, sizeof(P->frame));
		}
	}
	else Seed_Player(who, P->avatar, P->cover, P->frame);
	QWL_API_Clips(who, "new", "", &prof_clips);   // the CLIPS tab's count (the top bar's)

	// what they wear; on CUSTOMIZATION, the item picked tried on (the snapshot left as it is)
	wear.name = P->username; wear.avatar = P->avatar; wear.cover = P->cover; wear.frame = P->frame; wear.online = P->online;
	if (own && prof_tab == PROF_CUSTOM) {
		const qwl_item_t *it = Customization_Preview();
		if (it && it->kind == QWL_KIND_AVATAR) wear.avatar = it->id;
		else if (it && it->kind == QWL_KIND_COVER) wear.cover = it->id;
		else if (it) wear.frame = it->id;
	}

	// RELICS and CUSTOMIZATION are rooms of their own: the whole screen, no header
	if (prof_tab == PROF_RELICS) {
		Relics_Draw(who, P->username);
		return;
	}
	if (prof_tab == PROF_CUSTOM) {
		if (own) Draw_Customization(&wear, dt);
		return;
	}

	// the page scrolls under the top bar, header and all
	UI_ScrollStep(&prof_scroll, dt);
	y0 = BAR_H + WP(30) - prof_scroll.pos;
	e = HeaderIn(0, 0, 0.7f); old = PushAlpha(e);
	Draw_ProfileHeader(Rect(x0, y0 + WP(18) * (1 - e), w, PH_CARD * 4 / 3), P, &wear, own);
	PopAlpha(old);

	cy = y0 + PH_CARD * 4 / 3 + WP(40);
	switch (prof_tab) {
	case PROF_OVERVIEW:
		bottom = ProfOverview_Draw(x0, cy, w, P, who, &drops, dt);
		break;
	case PROF_MATCHES:
		bottom = cy + ProfMatches_Draw(x0, cy, w, P, who);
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
	default:   // (RELICS and CUSTOMIZATION draw the whole screen: above)
		bottom = cy;
		break;
	}

	// how far the page can scroll: its bottom, plus air, past the footer line
	prof_scroll.max = max(0.0f, bottom + prof_scroll.pos + WP(30) - PAGE_BOTTOM);
	// content fades out into the footer rather than being cut by it
	Draw_ScrollShade(&prof_scroll, 0, CW);
	if (P->state == QWL_LADDER_FAILED && prof_tab != PROF_OVERVIEW && prof_tab != PROF_MATCHES)   // (those two say it in full)
		Draw_Fetch(Rect(x0 + w / 2, BAR_H + WP(4), w / 2, WP(30)), P->state, "THE PROFILE", P->error);
	// the tabs' dropdowns last: open, they lie over the rest
	if (prof_tab == PROF_MATCHES) ProfMatches_Dropdowns(x0, cy, w);
	if (prof_tab == PROF_STATS) ProfStats_Dropdowns(x0, cy);
	if (prof_tab == PROF_OVERVIEW) ProfOverview_Dropdowns(&drops);
	ClipCards_Dialog();   // a card's rename, over all of it (whichever tab: its keys are taken on each)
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
	if (ClipCards_Click(id)) return true;   // (CLIPS: its cards)
	if (prof_tab == PROF_CUSTOM && Customization_Click(id)) return true;
	if (prof_tab == PROF_RELICS && Relics_Click(id)) return true;
	prof_drop = PDROP_NONE;   // any click closes an open dropdown (its box toggles it again)
	if (id == HIT_PEDIT) { QWL_API_OpenSite("/settings"); Sound_Play(QWL_SND_TICK); return true; }
	if (id == HIT_PTWITCH) {   // (the profile as drawn: the channel its button offered)
		if (TwitchHandle(prof_snap.twitch)) { QWL_API_OpenURL(va("https://www.twitch.tv/%s", prof_snap.twitch)); Sound_Play(QWL_SND_TICK); }
		return true;
	}
	return Season_Click(id, was) || ProfOverview_Click(id, was) || ProfMatches_Click(id, was) || ProfStats_Click(id, was) || ProfAch_Click(id, was);
}

static qbool Profile_Key(int key, wchar unichar)
{
	if (ClipCards_Key(key, unichar)) return true;   // a card's rename dialog or reaction picker first
	if (key == K_ESCAPE && prof_drop) { prof_drop = PDROP_NONE; return true; }   // ...then an open dropdown
	if (prof_tab == PROF_OVERVIEW && ProfOverview_Key(key)) return true;
	return false;
}

static void Profile_Mouse(const mouse_state_t *ms)
{
	if (prof_tab == PROF_RELICS) Relics_Mouse(ms);
	if (prof_tab == PROF_CUSTOM) Customization_Mouse(ms);
}

static void Profile_Hover(int id)
{
	ProfMatches_Hover(id);
	ClipCards_Hover(id);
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
	PERSIST(p, prof_season_all);
	PERSIST(p, prof_hist_season);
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
	if (i == PROF_CUSTOM && prof_user[0]) return NULL;   // someone else's: no CUSTOMIZATION
	return prof_tab_names[i];
}

// CLIPS' count, in a bubble after its name (the site's)
static int Profile_TabBadge(int i)
{
	return i == PROF_CLIPS ? prof_clips.total : 0;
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

static const qwl_navtabs_t profile_topnav = { .label = Profile_TabLabel, .count = PROF_TABS,
                                              .selected = Profile_TabNow, .pick = Profile_Tab, .badge = Profile_TabBadge };

// CUSTOMIZATION's views on the sub-bar (yours alone), and HERO's lit stage
static const char *Profile_SubLabel(int i)
{
	return prof_tab == PROF_CUSTOM && !prof_user[0] ? Customization_ViewLabel(i) : NULL;
}

static float Profile_Stage(void)
{
	return Customization_Stage(prof_tab == PROF_CUSTOM && !prof_user[0]);   // (easing off on the other tabs)
}

static const qwl_navtabs_t profile_subnav = { .label = Profile_SubLabel, .count = CU_VIEWS,
                                              .selected = Customization_View, .pick = Customization_SetView };

const qwl_page_t page_profile = { .draw = Draw_Profile, .nav = Profile_Nav, .open = Profile_Open, .click = Profile_Click,
                                  .key = Profile_Key, .scroll = &prof_scroll, .hover = Profile_Hover, .command = Profile_Command,
                                  .mouse = Profile_Mouse, .prefetch = Profile_Prefetch, .persist = Profile_Persist,
                                  .topnav = &profile_topnav, .subnav = &profile_subnav, .stage = Profile_Stage,
                                  .back = Profile_Back };

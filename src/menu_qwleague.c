/*
QWLeague start screen — entry points (menu_qwleague.h), page routing and
transitions, input, console commands, live-reload state, the screenshot pass.
The pages are qwl_page_*.c, the shell qwl_menu_shell.c, shared helpers
qwl_menu_common.c; qwl_menu.h is what they share.

Drawn on a virtual canvas 720 units tall (width follows the aspect ratio) on
the qwl_ui framework, in real pixels; art is baked by tools/qwl_assets.py.
*/

#include "qwl_menu.h"

const char *qwl_tab_name[TAB_COUNT] = { "PLAY", "LADDER", "SHOP", "PROFILE", "HOME", "CLANS", "CLIPS", "SETTINGS", "MATCH", "TOURNAMENTS" };


qwl_tab_t    tab = TAB_HOME;     // the client opens on the landing page
int          mode_sel = 0;
qbool        premade = false;        // solo grid vs arranged-team grid
float        mode_anim[QWL_MODES];   // 0..1, eased selection weight per card
float        hover_anim[QWL_MODES];  // 0..1, eased hover weight per card
qwl_qstate_t qstate = Q_IDLE;
double       qstamp = 0;             // when the current queue state began
static double       last_frame = 0;
static qbool        font_tried = false;






// ---------------------------------------------------------------------------
// drawing — LADDER / SHOP / PROFILE

// ---------------------------------------------------------------------------
// page transitions: the outgoing page eases out sideways and fades fast; the
// incoming one follows a beat later from the side of the bar it was picked
// on, decelerating into place. Pages can stagger their own parts off
// PageClock() (seconds since the incoming page started to arrive).

#define PG_OUT   0.20f
#define PG_IN    0.60f

qwl_tab_t page_prev = TAB_HOME;
double    page_t0 = -10;


// Left-to-right position in the top bar: pages slide in from where they sit.
static int PageOrder(qwl_tab_t t)
{
	switch (t) {
		case TAB_HOME:    return 0;
		case TAB_PROFILE: return 1;
		case TAB_LADDER:  return 2;
		case TAB_SHOP:    return 3;
		case TAB_CLANS:   return 4;
		case TAB_CLIPS:   return 6;
		case TAB_MATCH:   return 8;
		case TAB_TOURN:   return 5;
		case TAB_SETTINGS: return 7;   // the cog, far right
		default:          return 4;   // PLAY, centre of the bar
	}
}

static void Page_Reset(qwl_tab_t t);

void Page_Go(qwl_tab_t t)
{
	if (t == tab) {
		return;
	}
	page_prev = tab;
	tab = t;
	page_t0 = curtime;
	if (t == TAB_LADDER) Ladder_Enter();
	Page_Reset(t);
}

static float PageTime(void)
{
	if (qwl_page_time.value >= 0) return qwl_page_time.value;
	if (qwl_autoshot.integer) return 10;   // screenshots: settled pages, whatever the frame rate
	return (float)(curtime - page_t0);
}

float PageClock(void) { return PageTime() - PG_IN_AT; }

// Arriving at a page from another starts it over: its first sub-page (the
// list, the directory), scrolled to the top. (The page being left keeps its
// state while it slides away.)
static void Page_Reset(qwl_tab_t t)
{
	if (t == TAB_TOURN) {
		tour_view = tour_view_prev = 0;
		tour_tab = 0;
		tour_scroll = tour_scroll_to = 0;
		tour_t0 = tour_tab_t0 = curtime;
	}
	else if (t == TAB_CLANS) {
		clan_view = 0;
		clan_scroll = clan_scroll_to = 0;
	}
	else if (t == TAB_CLIPS) {
		clips_scroll = clips_scroll_to = 0;
	}
}
// Ahead of time: each page's data at sign-in (so a first visit finds it in),
// the heavy art in the background, and whatever is under the pointer.
static void Preload_Startup(void)
{
	static qbool done;
	static qwl_tourns_t tl;
	static qwl_clans_t cl;
	static qwl_ladder_t ld;
	static qwl_clips_t cf;
	static const char *art[] = { "tourn/stage-color", "tourn/stage-mono", "tourn/poster-mono", "tourn/hero", "tourn/head",
	                             "crest/shield", "crest/rim", "crest/gloss", "crest/shadow", "crest/pat0", "crest/pat1", "crest/pat2", "crest/pat3",
	                             "hero-glow", "hero-grid", "hero-shards", "hero-streaks", "mr-seam", "ring-arc", "relic-beam", "relic-plinth" };
	int i;
	if (done || !QWL_API_SignedIn()) return;
	done = true;
	QWL_API_Tournaments(&tl);
	QWL_API_Clans("4on4", &cl);
	QWL_API_Ladder(qwl_mock_modes[0].id, &ld);
	QWL_API_Clips(NULL, "new", "", &cf);
	for (i = 0; i < (int)(sizeof(art) / sizeof(art[0])); i++) UI_Preload(art[i]);
}
// A tournament about to be opened: its detail and fixtures; once open, every
// tab's data (standings, brackets per division, teams) so switching is instant.
static void Preload_Tournament(const char *slug, qbool all)
{
	static qwl_tdetail_t d;
	static qwl_tfixes_t f;
	static qwl_tstand_t st[QWL_TDIV_MAX];
	static qwl_tbracket_t br[QWL_TDIV_MAX];
	static qwl_tteams_t tm;
	int i;
	if (!slug || !slug[0]) return;
	QWL_API_Tournament(slug, &d);
	QWL_API_TFixtures(slug, &f);
	if (!all || d.state != QWL_LADDER_READY || strcmp(d.t.slug, slug)) return;
	for (i = 0; i < d.div_count && i < QWL_TDIV_MAX; i++) {
		QWL_API_TStandings(slug, d.divs[i].id, &st[i]);
		QWL_API_TBracket(slug, d.divs[i].id, &br[i]);
	}
	QWL_API_TTeams(slug, &tm);
}
// ---------------------------------------------------------------------------
// entry points

static void TryLoadFont(void)
{
	if (font_tried) {
		return;
	}
	font_tried = true;
	// the UI's fonts load into their own charset slots (qwl_ui.c); the
	// player's console font is theirs to choose
}

void Menu_QWLeague_Enter(void)
{
	TryLoadFont();
}

static float quiet = 0;   // dimming over the page ground, eased

static void Draw_Page(qwl_tab_t t, float dt)
{
	switch (t) {
		case TAB_HOME:    Draw_Home(dt); break;
		case TAB_PLAY:    Draw_Play(dt); break;
		case TAB_LADDER:  Draw_Ladder(dt); break;
		case TAB_SHOP:    Draw_Shop(dt); break;
		case TAB_PROFILE: Draw_Profile(dt); break;
		case TAB_SETTINGS: Draw_Settings(dt); break;
		case TAB_CLANS:   Draw_Clans(dt); break;
		case TAB_CLIPS:   Draw_Clips(dt); break;
		case TAB_MATCH:   Draw_MatchReport(dt); break;
		case TAB_TOURN:   Draw_Tournaments(dt); break;
		default: break;
	}
}

// A name under the pointer is a profile about to be opened: fetch it now, and
// once it's in, start its cover and frame (stills and streams) so the page
// opens with them already playing.
static void Prefetch_Hovered(void)
{
	int h = UI_Hover();
	const char *who = NULL;
	char cover[32], frame[32];
	if (h >= HIT_LROW0 && h <= HIT_LROW_LAST) who = lrow_names[h - HIT_LROW0];
	else if (h >= HIT_LPOD0 && h <= HIT_LPOD2) who = lpod_names[h - HIT_LPOD0];
	else if (h >= HIT_CMEMBER0 && h <= HIT_CMEMBER_LAST) who = clan_member_hit[h - HIT_CMEMBER0];
	else if (h >= HIT_POPP0 && h <= HIT_POPP_LAST) who = prof_opp[h - HIT_POPP0];
	else if (h >= HIT_CLIPOWN0 && h <= HIT_CLIPOWN_LAST) who = clip_hit[h - HIT_CLIPOWN0].owner;
	else if (h >= HIT_CLIPPOV0 && h <= HIT_CLIPPOV_LAST) who = clip_hit[h - HIT_CLIPPOV0].perspective_user;
	else if (h >= HIT_MRNAME0 && h <= HIT_MRNAME_LAST) who = mr_names[h - HIT_MRNAME0];
	// a page's nav item under the pointer: its data now
	if (h == HIT_TAB0 + TAB_TOURN) { static qwl_tourns_t t; QWL_API_Tournaments(&t); }
	else if (h == HIT_TAB0 + TAB_CLANS) { static qwl_clans_t c; QWL_API_Clans("4on4", &c); }
	else if (h == HIT_TAB0 + TAB_CLIPS) { static qwl_clips_t c; QWL_API_Clips(NULL, "new", "", &c); }
	else if (h == HIT_TAB0 + TAB_LADDER) { static qwl_ladder_t l; QWL_API_Ladder(qwl_mock_modes[ladder_mode].id, &l); }
	else if (h >= HIT_TO_CARD0 && h <= HIT_TO_CARD_LAST) Preload_Tournament(tour_card_slug[h - HIT_TO_CARD0], false);
	else if (h == HIT_TO_FEAT || h == HIT_TO_STAGE || h == HIT_TO_FEATSTAND) Preload_Tournament(tour_card_slug[QWL_TOURN_MAX - 1], false);
	if (!who || !who[0]) return;
	{
		int sd = Seed_Find(who);
		if (sd >= 0) {
			UI_Warm(va("covers/%s", seeds[sd].cover[0] ? seeds[sd].cover : "cover-2"), va("cover-%s", seeds[sd].cover[0] ? seeds[sd].cover : "cover-2"));
			if (!strncmp(seeds[sd].frame, "frame-", 6)) UI_Warm(va("frames/%s", seeds[sd].frame), seeds[sd].frame);
		}
	}
	if (QWL_API_ProfilePrefetch(who, cover, frame, sizeof(cover))) {
		const char *cv = cover[0] ? cover : "cover-2";
		UI_Warm(va("covers/%s", cv), va("cover-%s", cv));
		if (!strncmp(frame, "frame-", 6)) UI_Warm(va("frames/%s", frame), frame);
	}
}

// ---------------------------------------------------------------------------
// the screenshot pass (qwl_autoshot 1, tools/qwl_dev.sh shot): every screen,
// each shot taken once its page has settled and nothing is loading — data
// in, pictures decoded and uploaded — so before / after runs compare
// pixel for pixel. Ends by quitting.

typedef struct { const char *cmd, *shot; } qwl_shot_t;
static const qwl_shot_t autoshots[] = {
	{ "qwl_tab home",                      "qwl_home" },
	{ "qwl_tab play",                      "qwl_play" },
	{ "qwl_tab ladder",                    "qwl_ladder" },
	{ "qwl_tab shop",                      "qwl_shop" },
	{ "qwl_profile \"\" 0",                "qwl_profile" },
	{ "qwl_profile \"\" 1",                "qwl_profile_matches" },
	{ "qwl_profile \"\" 2",                "qwl_profile_stats" },
	{ "qwl_profile \"\" 3",                "qwl_profile_mastery" },
	{ "qwl_profile \"\" 4",                "qwl_profile_achievements" },
	{ "qwl_profile \"\" 5",                "qwl_profile_relics" },
	{ "qwl_profile \"\" 6",                "qwl_profile_clips" },
	{ "qwl_tab clans",                     "qwl_clans" },
	{ "qwl_clan 0",                        "qwl_clan" },
	{ "qwl_tab clips",                     "qwl_clips" },
	{ "qwl_tab tournaments",               "qwl_tournaments" },
	{ "qwl_tour qwleague-season-2 0",      "qwl_tour_info" },
	{ "qwl_tour qwleague-season-2 1",      "qwl_tour_standings" },
	{ "qwl_tour qwleague-season-2 2",      "qwl_tour_fixtures" },
	{ "qwl_tour qwleague-season-2 4",      "qwl_tour_teams" },
	{ "qwl_tour eql-season-22 3",          "qwl_tour_playoffs" },
	{ "qwl_match 784",                     "qwl_match_duel" },
	{ "qwl_match 464",                     "qwl_match_team" },
	{ "qwl_tab settings",                  "qwl_settings" },
};

static void Autoshot_Step(void)
{
	static int step = -1;
	static double since, quiet_since;
	int n = (int)(sizeof(autoshots) / sizeof(autoshots[0]));
	qbool quiet = QWL_API_Idle() && QWL_PicLoad_Idle();
	if (step < 0) {
		if (!QWL_API_SignedIn()) return;    // wait for /api/me
		step = 0;
		since = curtime;
		Cbuf_AddText(va("%s\n", autoshots[0].cmd));
		return;
	}
	if (step >= n) return;
	if (!quiet) quiet_since = curtime;
	// settled: the page in a while, everything idle half a second (or a ceiling)
	if (curtime - since > 1.6 && (curtime - quiet_since > 0.5 || curtime - since > 12)) {
		Cbuf_AddText(va("screenshot %s.png\n", autoshots[step].shot));
		if (++step < n) {
			Cbuf_AddText(va("%s\n", autoshots[step].cmd));
			since = curtime;
		}
		else Cbuf_AddText("wait\nwait\nwait\nscreenshot qwl_zz_end.png\nwait\nwait\nquit\n");
	}
}

void Menu_QWLeague_Draw(void)
{
	float dt;

	UI_BeginFrame();
	dt = (float)(last_frame ? min(0.1, curtime - last_frame) : 0.016);
	last_frame = curtime;

	// over a replay the screen is only its controls (and the pointer while they show)
	if (QWL_Clip_Active()) {
		qbool IN_QuakeMouseCursorRequired(void);
		Draw_Replay(dt);
		UI_SetGammaComp(0, 1);
		if (rp_vis > 0.05f && IN_QuakeMouseCursorRequired()) {
			float cx = scr_pointer_state.x / (float)vid.width * CW, cy = scr_pointer_state.y / (float)vid.height * CH;
			UI_Pic(Rect(cx - 22 * 0.06f, cy - 22 * 0.04f, 22, 22), "ui-cursor", rp_vis);
		}
		UI_EndFrame();
		UI_FinishFrame();
		return;
	}

	Queue_Think();

	Draw_Backdrop();

	if (!QWL_API_SignedIn()) {
		Draw_SignInScreen();
	}
	else {
		float pt = PageTime();
		int dir = PageOrder(tab) >= PageOrder(page_prev) ? 1 : -1;
		// the older list pages want a quieter ground; it cross-fades with them
		quiet = UI_Ease(quiet, 0.0f, dt, 10.0f);
		if (quiet > 0.01f) Fill(0, BAR_H, CW, CH - BAR_H, RGBA_TO_COLOR(8, 8, 10, (int)(170 * quiet)));
		if (pt < PG_OUT && page_prev != tab) {
			float p = Clamp01(pt / PG_OUT), old = PushAlpha(1 - EaseOutQuint(p));
			qwl_ui.inert = true;
			qwl_ui.ox = -dir * 56 * EaseInCubic(p);
			Draw_Page(page_prev, dt);
			qwl_ui.ox = 0;
			qwl_ui.inert = false;
			PopAlpha(old);
		}
		{
			float e = EaseOutQuint(Clamp01((pt - PG_IN_AT) / PG_IN));
			if (e > 0.003f) {
				float old = PushAlpha(e);
				qwl_ui.ox = dir * 72 * (1 - e);
				Draw_Page(tab, dt);
				qwl_ui.ox = 0;
				PopAlpha(old);
			}
			// a sweep of light along the bar's lower edge, in the direction of travel
			if (pt < 0.7f && page_prev != tab) {
				float u = EaseInOutCubic(Clamp01(pt / 0.7f)), w = CW * 0.45f;
				float x = dir > 0 ? -w + (CW + w) * u : CW - (CW + w) * u;
				UI_Pic(Rect(x, BAR_H - 10, w, 22), "glow-line", 0.55f * (float)sin(u * M_PI));
			}
		}
		Draw_TopBar();
		Draw_FooterHints();
		Draw_ClipModal();
	}

	// our own pointer, last and in real pixels (the engine's is hidden while
	// this screen is up: cl_screen.c SCR_DrawCursor)
	{
		qbool IN_QuakeMouseCursorRequired(void);
		if (IN_QuakeMouseCursorRequired()) {
			float cx = scr_pointer_state.x / (float)vid.width * CW, cy = scr_pointer_state.y / (float)vid.height * CH;
			float sz = 22;
			UI_Pic(Rect(cx - sz * 0.06f, cy - sz * 0.04f, sz, sz), "ui-cursor", 1.0f);
		}
	}

	UI_EndFrame(); // hover resolves against the regions this frame registered
	if (QWL_API_SignedIn()) {
		Preload_Startup();
		Prefetch_Hovered();
		if (tab == TAB_TOURN && tour_view) Preload_Tournament(tour_slug, true);
	}
	UI_FinishFrame();

	if (qwl_autoshot.integer) Autoshot_Step();
}

static void Activate(int id)
{
	if (id == HIT_TAB0 + TAB_PROFILE) {
		// the nav's PROFILE (and the avatar) is always your own
		prof_hist_n = 0;
		if (tab == TAB_PROFILE) { if (prof_user[0]) Profile_Show("", 0); }
		else { prof_user[0] = '\0'; prof_tab = 0; Page_Go(TAB_PROFILE); }
		S_LocalSound("misc/menu1.wav");
	}
	else if (id == HIT_TAB0 + TAB_CLANS && tab == TAB_CLANS && clan_view) { Clans_Back(); }
	else if (id == HIT_TAB0 + TAB_TOURN && tab == TAB_TOURN && tour_view) { Tour_Back(); }
	else if (id >= HIT_TAB0 && id <= HIT_TAB9) {
		Page_Go((qwl_tab_t)(id - HIT_TAB0));
		S_LocalSound("misc/menu1.wav");
	}
	else if (id >= HIT_MODE0 && id <= HIT_MODE5) {
		int grid[QWL_MODES], n = GridModes(grid);
		if (qstate == Q_IDLE && id - HIT_MODE0 < n) {
			mode_sel = grid[id - HIT_MODE0];
			S_LocalSound("misc/menu1.wav");
		}
	}
	else if (id == HIT_SOLO || id == HIT_PREMADE) {
		int grid[QWL_MODES];
		if (qstate == Q_IDLE && premade != (id == HIT_PREMADE)) {
			premade = (id == HIT_PREMADE);
			GridModes(grid);
			mode_sel = grid[0];
			S_LocalSound("misc/menu1.wav");
		}
	}
	else if (id == HIT_PRIMARY) {
		Queue_Primary();
	}
	else if (id == HIT_HOME)          { Page_Go(TAB_HOME); S_LocalSound("misc/menu1.wav"); }
	else if (id >= HIT_PROMO0 && id <= HIT_PROMO5) { Promo_Select(id - HIT_PROMO0); S_LocalSound("misc/menu1.wav"); }
	else if (id == HIT_CTA_SHOP) {
		// the slide's own call to action
		const qwl_promo_t *p = &promos[promo_sel];
		if (p->cta_kind == CTA_SITE) QWL_API_OpenSite(p->cta_path);
		else Page_Go((p->cta_kind == CTA_LADDER) ? TAB_LADDER : TAB_SHOP);
		S_LocalSound("misc/menu2.wav");
	}
	else if (id == HIT_CTA_PLAY)      { Page_Go(TAB_PLAY); S_LocalSound("misc/menu2.wav"); }
	else if (id == HIT_SHOP_ALL || (id >= HIT_SHOPTILE0 && id <= HIT_SHOPTILE3)) { Page_Go(TAB_SHOP); S_LocalSound("misc/menu1.wav"); }
	else if (id == HIT_UPC_T0 || id == HIT_UPC_T1)                     { QWL_API_OpenSite("/tournaments"); S_LocalSound("misc/menu1.wav"); }
	else if (id == HIT_UPC_ALL || (id >= HIT_UPC_M0 && id <= HIT_UPC_M6)) { QWL_API_OpenSite("/schedule"); S_LocalSound("misc/menu1.wav"); }
	else if (id >= HIT_LMODE0 && id <= HIT_LMODE6) { Ladder_Mode(id - HIT_LMODE0); }
	else if (id >= HIT_LROW0 && id <= HIT_LROW_LAST) { Profile_Open(lrow_names[id - HIT_LROW0]); }
	else if (id >= HIT_LPOD0 && id <= HIT_LPOD2)     { Profile_Open(lpod_names[id - HIT_LPOD0]); }
	else if (id == HIT_LSTATS)        { QWL_API_OpenSite(va("/ladder/statistics?mode=%s", qwl_mock_modes[ladder_mode].id)); S_LocalSound("misc/menu1.wav"); }
	else if (id >= HIT_PMODE0 && id <= HIT_PMODE6)   { Profile_Mode(id - HIT_PMODE0); }
	else if (id >= HIT_PTAB0 && id <= HIT_PTAB6)     { Profile_Tab(id - HIT_PTAB0); }
	else if (id == HIT_PSEEALL)       { Profile_Tab(1); }
	else if (id == HIT_PSTATS)        { stat_mode = prof_mode + 1; stat_t0 = curtime; Profile_Tab(2); }
	else if (id == HIT_PALL)          { QWL_API_OpenSite(va("/p/%s", ProfileWho())); S_LocalSound("misc/menu1.wav"); }
	else if (id == HIT_PBACK)         { Profile_Back(); }
	else if (id >= HIT_POPP0 && id <= HIT_POPP_LAST) { Profile_Open(prof_opp[id - HIT_POPP0]); }
	else if (id >= HIT_SMODE0 && id <= HIT_SMODE7) {
		qwl_profile_t *P = (qwl_profile_t *)Q_calloc(1, sizeof(qwl_profile_t));
		QWL_API_Profile(ProfileWho(), P);
		Stat_Mode(id - HIT_SMODE0, P);
		Q_free(P);
	}
	else if (id >= HIT_PMATCH0 && id <= HIT_PMATCH_LAST) { MatchReport_Open(prof_match_ids[id - HIT_PMATCH0]); }
	else if (id >= HIT_MRNAME0 && id <= HIT_MRNAME_LAST) { Profile_Open(mr_names[id - HIT_MRNAME0]); }
	else if (id >= HIT_MRWATCH0 && id <= HIT_MRWATCH4) { QWL_Clip_Play(&mr_watch[id - HIT_MRWATCH0]); S_LocalSound("misc/menu2.wav"); }
	else if (id >= HIT_MRHUB0 && id <= HIT_MRHUB4)     { if (mr_hub[id - HIT_MRHUB0][0]) QWL_API_OpenURL(mr_hub[id - HIT_MRHUB0]); S_LocalSound("misc/menu1.wav"); }
	else if (id == HIT_MRBACK)        { MatchReport_Back(); }
	else if (id == HIT_TO_FEAT || id == HIT_TO_STAGE) { Tour_Open(tour_card_slug[QWL_TOURN_MAX - 1]); }
	else if (id == HIT_TO_FEATSTAND)  { Tour_Open(tour_card_slug[QWL_TOURN_MAX - 1]); tour_tab = 1; }
	else if (id >= HIT_TO_CARD0 && id <= HIT_TO_CARD_LAST) { Tour_Open(tour_card_slug[id - HIT_TO_CARD0]); }
	else if (id == HIT_TO_LTAB0 || id == HIT_TO_LTAB1) { if (tour_list_tab != id - HIT_TO_LTAB0) { tour_list_tab = id - HIT_TO_LTAB0; tour_tab_t0 = curtime; S_LocalSound("misc/menu1.wav"); } }
	else if (id >= HIT_TO_REGION0 && id <= HIT_TO_REGION4) { if (tour_region != id - HIT_TO_REGION0) { tour_region = id - HIT_TO_REGION0; tour_tab_t0 = curtime; S_LocalSound("misc/menu1.wav"); } }
	else if (id >= HIT_TO_TAB0 && id <= HIT_TO_TAB4) { Tour_Tab(id - HIT_TO_TAB0); }
	else if (id >= HIT_TO_DIV0 && id <= HIT_TO_DIV3) { if (tour_div != id - HIT_TO_DIV0) { tour_div = id - HIT_TO_DIV0; tour_tab_t0 = curtime; S_LocalSound("misc/menu1.wav"); } }
	else if (id >= HIT_TO_DIVCARD0 && id <= HIT_TO_DIVCARD3) { tour_div = id - HIT_TO_DIVCARD0; Tour_Tab(1); }
	else if (id >= HIT_TO_FIX0 && id <= HIT_TO_FIX_LAST) { if (tour_fix_match[id - HIT_TO_FIX0] > 0) MatchReport_Open(tour_fix_match[id - HIT_TO_FIX0]); }
	else if (id >= HIT_TO_NAME0 && id <= HIT_TO_NAME_LAST) { Profile_Open(tour_names[id - HIT_TO_NAME0]); }
	else if (id == HIT_TO_CRUMB)      { Tour_Back(); }
	else if (id == HIT_MRWEB)         { QWL_API_OpenSite(va("/matchreport/%d", mr_id)); S_LocalSound("misc/menu1.wav"); }
	else if (id >= HIT_CLIP0 && id <= HIT_CLIP_LAST) {
		if (clip_hit[id - HIT_CLIP0].has_demo) { QWL_Clip_Play(&clip_hit[id - HIT_CLIP0]); S_LocalSound("misc/menu2.wav"); }
	}
	else if (id == HIT_CLPLAY)        { QWL_Clip_Play(&clip_hit[0]); S_LocalSound("misc/menu2.wav"); }
	else if (id >= HIT_CLIPOWN0 && id <= HIT_CLIPOWN_LAST) { Profile_Open(clip_hit[id - HIT_CLIPOWN0].owner); }
	else if (id >= HIT_CLIPPOV0 && id <= HIT_CLIPPOV_LAST) { Profile_Open(clip_hit[id - HIT_CLIPPOV0].perspective_user); }
	else if (id >= HIT_CLSORT0 && id <= HIT_CLSORT2) { Clips_Filter(id - HIT_CLSORT0, clips_mode); }
	else if (id >= HIT_CLMODE0 && id <= HIT_CLMODE7) { Clips_Filter(clips_sort, id - HIT_CLMODE0); }
	else if (id == HIT_CLFIND)        { QWL_API_OpenSite("/recent"); S_LocalSound("misc/menu1.wav"); }
	else if (id == HIT_CLIPCANCEL) {
		if (QWL_Clip_Status().state == QWL_CLIP_FAILED) QWL_Clip_Dismiss();
		else QWL_Clip_Cancel();
		S_LocalSound("misc/menu3.wav");
	}
	else if (id == HIT_PCUSTOM)       { QWL_API_OpenSite("/settings"); S_LocalSound("misc/menu1.wav"); }
	else if (id >= HIT_STAB0 && id <= HIT_STAB6)     { Settings_Tab(id - HIT_STAB0); }
	else if (id >= HIT_SROW0 && id <= HIT_SROW_LAST) {
		settings_page *p = SetPage(set_tab, NULL);
		int idx = set_row_idx[id - HIT_SROW0];
		if (set_editing >= 0 && set_editing != idx) Settings_EditCommit();
		if (p->settings[idx].type == stt_bind || p->settings[idx].type == stt_string) Settings_Activate(idx);
		else set_sel = idx;
	}
	else if ((id >= HIT_SDEC0 && id <= HIT_SDEC_LAST) || (id >= HIT_SINC0 && id <= HIT_SINC_LAST)) {
		qbool inc = id >= HIT_SINC0;
		int slot = id - (inc ? HIT_SINC0 : HIT_SDEC0);
		settings_page *p = SetPage(set_tab, NULL);
		set_sel = set_row_idx[slot];
		Settings_Step(&p->settings[set_sel], inc ? 1 : -1);
		S_LocalSound("misc/menu1.wav");
	}
	else if (id >= HIT_SSLIDE0 && id <= HIT_SSLIDE_LAST) { set_sel = set_row_idx[id - HIT_SSLIDE0]; Settings_SliderAt(id - HIT_SSLIDE0); }
	else if (id == HIT_SADV)          { Cvar_SetValue(&menu_advanced, menu_advanced.integer ? 0 : 1); S_LocalSound("misc/menu1.wav"); }
	else if (id == HIT_SBACK)         { Settings_Close(); }
	else if (id == HIT_SRESET)        { settings_page *p = SetPage(set_tab, NULL); if (set_sel >= 0) Settings_ResetValue(&p->settings[set_sel]); S_LocalSound("misc/menu1.wav"); }
	else if (id == HIT_SETTINGS)      { if (tab == TAB_SETTINGS) Settings_Close(); else { Settings_Open(); S_LocalSound("misc/menu1.wav"); } }
	else if (id >= HIT_SHTAB0 && id <= HIT_SHTAB4)   { Shop_Tab(id - HIT_SHTAB0); }
	else if (id >= HIT_SHITEM0 && id <= HIT_SHITEM_LAST) { Shop_Select(shop_hit_item[id - HIT_SHITEM0]); }
	else if (id == HIT_SHHIDE)        { shop_hide_owned = !shop_hide_owned; shop_scroll = shop_scroll_to = 0; S_LocalSound("misc/menu1.wav"); }
	else if (id == HIT_SHRUNES)       { QWL_API_OpenSite("/shop"); S_LocalSound("misc/menu1.wav"); }
	else if (id == HIT_SHBUY && shop_sel >= 0 && QWL_API_Action(NULL, 0) != QWL_ACT_BUSY) {
		if (!shop_confirm) { shop_confirm = true; QWL_API_ActionClear(); S_LocalSound("misc/menu1.wav"); }
		else { shop_confirm = false; QWL_API_Buy(qwl_catalog[shop_sel].id); S_LocalSound("misc/menu2.wav"); }
	}
	else if (id == HIT_SHEQUIP && shop_sel >= 0 && QWL_API_Owns(qwl_catalog[shop_sel].id) && !ItemEquipped(&qwl_catalog[shop_sel])) {
		const qwl_item_t *it = &qwl_catalog[shop_sel];
		QWL_API_Equip(it->kind == QWL_KIND_AVATAR ? it->id : NULL, it->kind == QWL_KIND_COVER ? it->id : NULL, it->kind == QWL_KIND_FRAME ? it->id : NULL);
		S_LocalSound("misc/menu2.wav");
	}
	else if (id == HIT_RESUME)        { key_dest = key_game; m_state = m_none; }
	else if (id == HIT_DISCONNECT)    { Cbuf_AddText("disconnect\n"); S_LocalSound("misc/menu3.wav"); }
	else if (id >= HIT_CLAN0 && id <= HIT_CLAN_LAST) { Clans_Open(clan_hit[id - HIT_CLAN0], clan_hit_tag[id - HIT_CLAN0]); }
	else if (id == HIT_CMODE0 || id == HIT_CMODE1) { Clans_Mode(id - HIT_CMODE0); }
	else if (id == HIT_CMINE) {
		qwl_me_t me = QWL_API_Me();
		int i;
		for (i = 0; i < clan_list_cache.count; i++) {
			if (ClanHasMe(&clan_list_cache.clans[i], me.username)) { Clans_Open(i, clan_mine_tag); break; }
		}
	}
	else if (id == HIT_CBACK)         { Clans_Back(); }
	else if (id >= HIT_CREGION0 && id <= HIT_CREGION_LAST) {
		int k = id - HIT_CREGION0 - 1;
		strlcpy(clan_region, k < 0 ? "" : clan_list_cache.country[k], sizeof(clan_region));
		clan_scroll = clan_scroll_to = 0;
		clan_list_t0 = curtime;
		S_LocalSound("misc/menu1.wav");
	}
	else if (id >= HIT_CTAB0 && id <= HIT_CTAB4) { QWL_API_OpenSite(va("/clans/%s/%s", clan_open.mode, clan_open.slug)); S_LocalSound("misc/menu1.wav"); }
	else if (id >= HIT_CMEMBER0 && id <= HIT_CMEMBER_LAST) { Profile_Open(clan_member_hit[id - HIT_CMEMBER0]); }
	else if (id == HIT_LPLAY)         { Page_Go(TAB_PLAY); S_LocalSound("misc/menu2.wav"); }
	else if (id == HIT_LOGIN_GOOGLE)  { QWL_API_OAuth("google");  S_LocalSound("misc/menu2.wav"); }
	else if (id == HIT_LOGIN_DISCORD) { QWL_API_OAuth("discord"); S_LocalSound("misc/menu2.wav"); }
	else if (id == HIT_LOGIN_EMAIL)   { login_focus = 0; }
	else if (id == HIT_LOGIN_PASS)    { login_focus = 1; }
	else if (id == HIT_LOGIN_SUBMIT)  { Login_Submit(); }
	else if (id == HIT_LOGIN_CANCEL)  { QWL_API_CancelOAuth(); }
	else if (id == HIT_LOGOUT)        { QWL_API_Logout(); S_LocalSound("misc/menu3.wav"); }
}

void Menu_QWLeague_Key(int key, wchar unichar)
{
	// ESC / ` / ~ leave the screen for the console (game, if connected) —
	// the same as the stock main menu (menu.c M_Main_Key). The console's own
	// ESC / togglemenu brings this screen back.
	if (QWL_Clip_Active() && key != '`' && key != '~') {
		if (key != K_MOUSE1 && key != K_MOUSE2) Replay_Key(key);
		return;
	}
	{
		// the replay hand-off owns the keyboard while it's up: ESC backs out
		qwl_clip_state_t cs = QWL_Clip_Status().state;
		if (cs == QWL_CLIP_RESOLVING || cs == QWL_CLIP_DOWNLOADING || cs == QWL_CLIP_STARTING || cs == QWL_CLIP_FAILED) {
			if (key == K_ESCAPE || key == K_BACKSPACE || (cs == QWL_CLIP_FAILED && key == K_ENTER)) Activate(HIT_CLIPCANCEL);
			return;
		}
	}
	if (tab == TAB_SETTINGS && QWL_API_SignedIn() && key != '`' && key != '~' && QSet_Key(key, unichar)) {
		return;
	}
	if (tab == TAB_TOURN && tour_view && (key == K_ESCAPE || key == K_BACKSPACE) && QWL_API_SignedIn()) {
		Tour_Back();
		return;
	}
	if (tab == TAB_MATCH && (key == K_ESCAPE || key == K_BACKSPACE) && QWL_API_SignedIn()) {
		MatchReport_Back();
		return;
	}
	if (tab == TAB_PROFILE && prof_user[0] && (key == K_ESCAPE || key == K_BACKSPACE) && QWL_API_SignedIn()) {
		Profile_Back();   // someone else's profile backs out to where it was opened from
		return;
	}
	if (tab == TAB_CLANS && clan_view && (key == K_ESCAPE || key == K_BACKSPACE) && QWL_API_SignedIn()) {
		Clans_Back();   // a clan page backs out to the directory first
		return;
	}
	if (key == K_ESCAPE || key == '`' || key == '~') {
		key_dest = (cls.state < ca_active || key != K_ESCAPE) ? key_console : key_game;
		m_state = m_none;
		return;
	}
	// signed out: the card owns the keyboard (typing, TAB between fields,
	// ENTER submits); ESC still falls through to the console
	if (!QWL_API_SignedIn() && Login_Key(key, unichar)) {
		return;
	}
	switch (key) {
		case K_TAB:
			Page_Go((qwl_tab_t)((tab + 1) % TAB_SETTINGS));
			S_LocalSound("misc/menu1.wav");
			break;
		case K_LEFTARROW:
		case K_RIGHTARROW:
			if (tab == TAB_HOME) {
				Promo_Select(promo_sel + (key == K_RIGHTARROW ? 1 : -1));
			}
			else if (tab == TAB_LADDER) {
				Ladder_Mode(ladder_mode + (key == K_RIGHTARROW ? 1 : -1));
			}
			else if (tab == TAB_PROFILE) {
				if (prof_tab == 0) Profile_Mode(prof_mode + (key == K_RIGHTARROW ? 1 : -1));
				else Profile_Tab(prof_tab + (key == K_RIGHTARROW ? 1 : -1));
			}
			else if (tab == TAB_CLIPS) {
				Clips_Filter(clips_sort, (clips_mode + (key == K_RIGHTARROW ? 1 : QWL_PROFILE_MODES)) % (QWL_PROFILE_MODES + 1));
			}
			else if (tab == TAB_SHOP) {
				Shop_Tab(shop_tab + (key == K_RIGHTARROW ? 1 : -1));
			}
			else if (tab == TAB_CLANS && !clan_view) {
				Clans_Mode(key == K_RIGHTARROW ? 1 : 0);
			}
			else if (tab == TAB_PLAY && qstate == Q_IDLE) {
				int grid[QWL_MODES], n = GridModes(grid), i, cur = 0;
				for (i = 0; i < n; i++) if (grid[i] == mode_sel) cur = i;
				cur = (cur + (key == K_RIGHTARROW ? 1 : n - 1)) % n;
				mode_sel = grid[cur];
			}
			else {
				Page_Go((qwl_tab_t)((tab + (key == K_RIGHTARROW ? 1 : TAB_SETTINGS - 1)) % TAB_SETTINGS));
			}
			break;
		case K_UPARROW:
		case K_DOWNARROW:
		case K_MWHEELUP:
		case K_MWHEELDOWN:
		case K_PGUP:
		case K_PGDN:
			if (tab == TAB_CLANS) {
				float step = (key == K_PGUP || key == K_PGDN) ? 400.0f : (key == K_MWHEELUP || key == K_MWHEELDOWN) ? 120.0f : 60.0f;
				qbool up = (key == K_UPARROW || key == K_MWHEELUP || key == K_PGUP);
				clan_scroll_to = bound(0, clan_scroll_to + (up ? -step : step), clan_scroll_max);
			}
			if (tab == TAB_SHOP) {
				float step = (key == K_PGUP || key == K_PGDN) ? 400.0f : (key == K_MWHEELUP || key == K_MWHEELDOWN) ? 120.0f : 60.0f;
				qbool up = (key == K_UPARROW || key == K_MWHEELUP || key == K_PGUP);
				shop_scroll_to = bound(0, shop_scroll_to + (up ? -step : step), shop_scroll_max);
			}
			if (tab == TAB_TOURN) {
				float step = (key == K_PGUP || key == K_PGDN) ? 400.0f : (key == K_MWHEELUP || key == K_MWHEELDOWN) ? 120.0f : 60.0f;
				qbool up = (key == K_UPARROW || key == K_MWHEELUP || key == K_PGUP);
				tour_scroll_to = bound(0, tour_scroll_to + (up ? -step : step), tour_scroll_max);
			}
			if (tab == TAB_MATCH) {
				float step = (key == K_PGUP || key == K_PGDN) ? 400.0f : (key == K_MWHEELUP || key == K_MWHEELDOWN) ? 120.0f : 60.0f;
				qbool up = (key == K_UPARROW || key == K_MWHEELUP || key == K_PGUP);
				mr_scroll_to = bound(0, mr_scroll_to + (up ? -step : step), mr_scroll_max);
			}
			if (tab == TAB_CLIPS) {
				float step = (key == K_PGUP || key == K_PGDN) ? 400.0f : (key == K_MWHEELUP || key == K_MWHEELDOWN) ? 120.0f : 60.0f;
				qbool up = (key == K_UPARROW || key == K_MWHEELUP || key == K_PGUP);
				clips_scroll_to = bound(0, clips_scroll_to + (up ? -step : step), clips_scroll_max);
			}
			if (tab == TAB_PROFILE) {
				float step = (key == K_PGUP || key == K_PGDN) ? 400.0f : (key == K_MWHEELUP || key == K_MWHEELDOWN) ? 110.0f : 60.0f;
				qbool up = (key == K_UPARROW || key == K_MWHEELUP || key == K_PGUP);
				prof_scroll_to = bound(0, prof_scroll_to + (up ? -step : step), prof_scroll_max);
			}
			if (tab == TAB_LADDER) {
				float step = (key == K_PGUP || key == K_PGDN) ? 400.0f : (key == K_MWHEELUP || key == K_MWHEELDOWN) ? 120.0f : 62.0f;
				qbool up = (key == K_UPARROW || key == K_MWHEELUP || key == K_PGUP);
				ladder_scroll_to = bound(0, ladder_scroll_to + (up ? -step : step), (float)ladder_scroll_max);
			}
			break;
		case '7':
			if (tab == TAB_LADDER) Ladder_Mode(6);
			break;
		case '1': case '2': case '3': case '4': case '5': case '6':
			if (tab == TAB_LADDER) { Ladder_Mode(key - '1'); break; }
			if (tab == TAB_PLAY && qstate == Q_IDLE) {
				int grid[QWL_MODES], n = GridModes(grid);
				if (key - '1' < n) mode_sel = grid[key - '1'];
			}
			break;
		case K_ENTER:
		case K_SPACE:
			if (tab == TAB_PLAY) Queue_Primary();
			else if (tab == TAB_HOME) Activate(HIT_CTA_SHOP);
			break;
		case K_BACKSPACE:
			if (qstate == Q_SEARCHING || qstate == Q_FOUND) Queue_Set(Q_IDLE);
			break;
		default:
			break;
	}
}

qbool Menu_QWLeague_Mouse_Event(const mouse_state_t *ms)
{
	UI_SetMouse((float)ms->x, (float)ms->y);
	if (QWL_Clip_Active()) {
		if (fabs(ms->x - rp_last_mx) > 1 || fabs(ms->y - rp_last_my) > 1) { Replay_Wake(); rp_last_mx = (float)ms->x; rp_last_my = (float)ms->y; }
		if (ms->button_up == 1 && hover != HIT_NONE) Replay_Activate(hover);
		else if (ms->button_up == 1 && rp_pick) rp_pick = false;
		return true;
	}
	// sliders follow the mouse while the button is held
	if (tab == TAB_SETTINGS && ms->buttons[1] && hover >= HIT_SSLIDE0 && hover <= HIT_SSLIDE_LAST) {
		set_sel = set_row_idx[hover - HIT_SSLIDE0];
		Settings_SliderAt(hover - HIT_SSLIDE0);
	}

	if (ms->button_up == 1 && hover != HIT_NONE) {
		Activate(hover);
	}
	return true;
}

// qwl_tab play|ladder|shop|profile — scripting / screenshots
static void Tab_f(void)
{
	int i;
	if (Cmd_Argc() < 2) {
		Com_Printf("qwl_tab <play|ladder|shop|profile>\n");
		return;
	}
	for (i = 0; i < TAB_COUNT; i++) {
		if (!strcasecmp(Cmd_Argv(1), qwl_tab_name[i])) {
			Page_Go((qwl_tab_t)i);
			return;
		}
	}
	Com_Printf("unknown tab %s\n", Cmd_Argv(1));
}

// qwl_mock idle|search|found|ready|connecting — force a queue state
static void Mock_f(void)
{
	const char *a = Cmd_Argc() > 1 ? Cmd_Argv(1) : "";
	if (!strcmp(a, "idle")) Queue_Set(Q_IDLE);
	else if (!strcmp(a, "search")) Queue_Set(Q_SEARCHING);
	else if (!strcmp(a, "found")) Queue_Set(Q_FOUND);
	else if (!strcmp(a, "ready")) Queue_Set(Q_READY);
	else if (!strcmp(a, "connecting")) Queue_Set(Q_CONNECTING);
	else Com_Printf("qwl_mock <idle|search|found|ready|connecting>\n");
}

// qwl_debug — dump the dimensions the layout is derived from
static void Debug_f(void)
{
	extern cvar_t scr_scaleMenu;
	Com_Printf("qwl: t=%.1f vid %dx%d menu %dx%d scaleMenu %s S %.3f canvas %.1fx%.1f font \"%s\" m_state %d key_dest %d\n",
	           cls.realtime, vid.width, vid.height, menuwidth, menuheight,
	           scr_scaleMenu.string, qwl_ui.s, CW, CH, qwl_font.string,
	           (int)m_state, (int)key_dest);
}

// Console commands, registered by the exe (qwl_host.c) and routed here.
void Menu_QWLeague_Command(const char *name)
{
	if (!strcmp(name, "menu_qwleague")) M_EnterMenu(m_qwleague);
	else if (!strcmp(name, "qwl_tab")) Tab_f();
	else if (!strcmp(name, "qwl_mock")) Mock_f();
	else if (!strcmp(name, "qwl_debug")) Debug_f();
	else if (!strcmp(name, "qwl_reload")) UI_ReloadPics();
	else if (!strcmp(name, "qwl_tour")) {
		// qwl_tour <slug> [tab]: a tournament, a tab of it
		if (Cmd_Argc() > 1) {
			if (tab != TAB_TOURN) Page_Go(TAB_TOURN);
			Tour_Open(Cmd_Argv(1));
			if (Cmd_Argc() > 2) Tour_Tab(atoi(Cmd_Argv(2)));
		}
	}
	else if (!strcmp(name, "qwl_clan")) {
		// qwl_clan <n>: the directory's n-th clan
		if (tab != TAB_CLANS) Page_Go(TAB_CLANS);
		if (Cmd_Argc() > 1 && clan_list_cache.count) Clans_Open(atoi(Cmd_Argv(1)), Rect(0, 0, 0, 0));
	}
	else if (!strcmp(name, "qwl_match")) { if (Cmd_Argc() > 1) MatchReport_Open(atoi(Cmd_Argv(1))); }
	else if (!strcmp(name, "qwl_profile")) { if (Cmd_Argc() > 1) Profile_Open(Cmd_Argv(1)); else Profile_Show("", 0); if (Cmd_Argc() > 2) Profile_Tab(atoi(Cmd_Argv(2))); }
}

/*
State that survives a live reload of this file (QWL_HOT, qwl_hot.c): the
old copy saves it into a buffer the exe keeps, the new copy reads it back —
only when the list is unchanged (the names and sizes form a signature).
*/
#define QWL_PERSIST(X) \
	X(tab) X(page_prev) X(page_t0) X(mode_sel) X(premade) X(qstate) X(qstamp) \
	X(promo_sel) X(promo_prev) X(promo_t0) X(ladder_mode) X(ladder_t0) \
	X(font_tried) X(login_focus) X(prof_mode) X(set_tab) X(set_return) X(shop_tab) X(shop_sel) X(shop_hide_owned) X(clan_mode) \
	X(prof_user) X(prof_tab) X(stat_mode) X(clips_sort) X(clips_mode) X(prof_hist) X(prof_hist_n) X(mr_id) X(mr_return) \
	X(tour_view) X(tour_slug) X(tour_tab) X(tour_list_tab) X(tour_region) X(tour_div)

size_t Menu_QWLeague_Persist(void *buf, size_t cap, qbool save)
{
	unsigned char *p = (unsigned char *)buf;
	unsigned int sig = 5381;
	size_t n = sizeof(sig);
	const char *names = "";
#define QWL_SIG(v) names = #v; while (*names) sig = sig * 33 + (unsigned char)*names++; sig = sig * 33 + (unsigned int)sizeof(v);
	QWL_PERSIST(QWL_SIG)
#undef QWL_SIG
	if (save) {
		memcpy(p, &sig, sizeof(sig));
	}
	else if (cap < sizeof(sig) || memcmp(p, &sig, sizeof(sig))) {
		return 0;   // saved by a different layout: start fresh
	}
#define QWL_IO(v) if (n + sizeof(v) <= cap) { if (save) memcpy(p + n, &v, sizeof(v)); else memcpy(&v, p + n, sizeof(v)); } n += sizeof(v);
	QWL_PERSIST(QWL_IO)
#undef QWL_IO
	return n;
}

void Menu_QWLeague_Init(void)
{
	QWL_Host_Init();  // cvars, commands, session (once, in the exe)
	CEditBox_Init(&login_email, 40, 200);
	CEditBox_Init(&login_pass, 40, 200);
}

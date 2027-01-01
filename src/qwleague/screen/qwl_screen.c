/*
QWLeague start screen — entry points (qwl_screen.h), page routing and
transitions, input, console commands, live-reload state, the screenshot pass.
The pages are qwl_page_*.c, the shell qwl_menu_shell.c, shared helpers
qwl_menu_common.c and its siblings; qwl_menu.h is what they share.

Drawn on a virtual canvas 720 units tall (width follows the aspect ratio) on
the qwl_ui framework, in real pixels; art is baked by tools/qwl_assets.py.
*/

#include "qwl_match.h"
#include "vid.h"

// The menu's scale (cl_screen.c's cvar; no header declares it): qwl_debug says it.
extern cvar_t scr_scaleMenu;

// The pages' names as qwl_tab takes them, by tab.
static const char *const qwl_tab_name[TAB_COUNT] = { "PLAY", "LADDER", "SHOP", "PROFILE", "HOME", "CLANS", "CLIPS", "SETTINGS", "MATCH",
                                                      "TOURNAMENTS", "RECENT", "ACTIVE", "SCHEDULE", "SETUP", "IMPORT" };

qwl_tab_t    tab = TAB_HOME;     // the client opens on the landing page
TRANSIENT static double       last_frame = 0;
static char         landed[MAX_QPATH + 16];   // the match and map the screen last landed on PLAY for (Land_OnMatch)
TRANSIENT static qbool        preloaded;          // the start's prefetch is out (Preload_Startup)
TRANSIENT static int          hover_last;         // the region the hover tick last sounded for, and when (Hover_Tick)
TRANSIENT static double       hover_at;

// ---------------------------------------------------------------------------
// page transitions: a cut — the old page is gone at once,
// the new one's ground already there — then its parts arrive on PageClock()
// (seconds since the cut, less PG_IN_AT), each fading up at its turn
// (Stagger). The page as a whole only fades in over PG_IN, so one that
// doesn't stagger doesn't pop. Page_Go sounds it: the click's tick, and the
// whoosh of the page arriving.

#define PG_IN    0.12f

// Every page, by tab. (HOME, PLAY ... in qwl_tab_t order; MATCH, the cog's
// SETTINGS and SETUP, and IMPORT sit outside the nav.)
static const qwl_page_t *const pages[TAB_COUNT] = {
	[TAB_PLAY] = &page_play, [TAB_LADDER] = &page_ladder, [TAB_SHOP] = &page_shop, [TAB_PROFILE] = &page_profile,
	[TAB_HOME] = &page_home, [TAB_CLANS] = &page_clans, [TAB_CLIPS] = &page_clips, [TAB_SETTINGS] = &page_settings,
	[TAB_MATCH] = &page_match, [TAB_TOURN] = &page_tourn, [TAB_RECENT] = &page_recent, [TAB_ACTIVE] = &page_active, [TAB_SCHEDULE] = &page_schedule,
	[TAB_SETUP] = &page_setup, [TAB_IMPORT] = &page_import,
};

static const qwl_page_t *Page(int t)
{
	static const qwl_page_t none;
	return t >= 0 && t < TAB_COUNT && pages[t] ? pages[t] : &none;
}

// To page t: the one left lets go, t starts over (its entrance from now).
static void Page_Switch(qwl_tab_t t)
{
	if (Page(tab)->leave) Page(tab)->leave();   // the page left: what it holds unsaved lets go
	tab = t;
	qwl_page_t0 = UI_Now();
	if (Page(t)->enter) Page(t)->enter();   // arriving from another page: it starts over
}

// Its nav item pressed (the top bar's, the cog): the page decides where that
// goes (back to its start, your own profile, closed again), else it's gone to.
static void Page_Nav(qwl_tab_t t)
{
	if (Page(t)->nav && Page(t)->nav()) return;
	Page_Go(t);
}

void Page_Open(qwl_tab_t t, const char *arg)
{
	if (Page(t)->open) Page(t)->open(arg ? arg : "");
	else Page_Go(t);
}

qbool Page_Live(int t)
{
	return Page(t)->live && Page(t)->live();
}

void Page_Go(qwl_tab_t t)
{
	if (t == tab) {
		return;
	}
	Sound_Play(QWL_SND_TICK);
	Sound_Play(QWL_SND_WHOOSH);
	Page_Switch(t);
}

// Ahead of time: each page's data at sign-in (so a first visit finds it in)
// and the heavy art, decoding in the background.
static void Preload_Startup(void)
{
	static const char *art[] = { "tourn/stage-color", "tourn/stage-mono", "tourn/poster-mono",
	                             "banner/cloth", "banner/trim", "banner/folds", "banner/sheen", "banner/shadow", "banner/bar", "banner/pat0", "banner/pat1", "banner/pat2", "banner/pat3",
	                             "ring-arc", "relic-beam", "relic-shaft" };
	int i;
	if (preloaded || !QWL_API_SignedIn()) return;
	preloaded = true;
	for (i = 0; i < TAB_COUNT; i++) if (Page(i)->prefetch) Page(i)->prefetch();
	for (i = 0; i < (int)(sizeof(art) / sizeof(art[0])); i++) UI_Preload(art[i]);
}
// ---------------------------------------------------------------------------
// entry points

// In your match, the screen up for the first time on one of its maps (ESC,
// the way into the game, the views after a map; or it on already as the
// client starts): PLAY, the match on it, with no sound over the game's. Up
// again on that map, it's where you left it.
static void Land_OnMatch(void)
{
	int mine;
	const qwl_live_t *g = Match_Series(&mine);
	const char *key;
	if (!g) return;
	key = va("%d %s", g->id, host_mapname.string);
	if (!strcmp(landed, key)) return;
	strlcpy(landed, key, sizeof(landed));
	if (tab != TAB_PLAY) Page_Switch(TAB_PLAY);
}

void Menu_QWLeague_Enter(void)
{
	Land_OnMatch();
}

static void Draw_Page(qwl_tab_t t, float dt)
{
	if (Page(t)->draw) Page(t)->draw(dt);
}

// What's under the pointer, fetched before it's pressed: a nav item's page
// data, a player's profile and art, a tournament's detail (the pages say).
static void Prefetch_Hovered(void)
{
	int h = UI_Hover();
	if (h >= HIT_TAB0 && h <= HIT_TAB_LAST) {
		if (Page(h - HIT_TAB0)->prefetch) Page(h - HIT_TAB0)->prefetch();
		return;
	}
	if (Page(tab)->hover) Page(tab)->hover(h);
}

// ---------------------------------------------------------------------------
// the screenshot pass (qwl_autoshot 1, tools/qwl_dev.sh shot): every screen,
// each shot taken once its page has settled and nothing is loading — data
// in, pictures decoded and uploaded, every animated cover on its first frame
// (streams hold it while qwl_autoshot is on) — so runs compare pixel for
// pixel (tools/qwl_shotcheck.py). Ends by quitting.

typedef struct { const char *cmd, *shot; } qwl_shot_t;
static const qwl_shot_t autoshots[] = {
	{ "qwl_tab home",                      "qwl_home" },
	{ "qwl_news 1",                        "qwl_home_news" },
	{ "qwl_news 0; qwl_tab play",          "qwl_play" },
	{ "qwl_tab ladder",                    "qwl_ladder" },
	{ "qwl_tab shop",                      "qwl_shop" },
	{ "qwl_profile \"\" 0",                "qwl_profile" },
	{ "qwl_profile \"\" 1",                "qwl_profile_matches" },
	{ "qwl_scroll 3000",                   "qwl_profile_matches_series" },
	{ "qwl_profile \"\" 2",                "qwl_profile_stats" },
	{ "qwl_scroll 560",                    "qwl_profile_stats_scrolled" },
	{ "qwl_profile \"\" 3",                "qwl_profile_mastery" },
	{ "qwl_profile \"\" 4",                "qwl_profile_achievements" },
	{ "qwl_profile \"\" 5",                "qwl_profile_relics" },
	{ "qwl_profile \"\" 6",                "qwl_profile_clips" },
	{ "qwl_profile \"\" 7",                "qwl_profile_custom" },
	{ "qwl_tab clans",                     "qwl_clans" },
	{ "qwl_clan 0",                        "qwl_clan" },
	{ "qwl_tab clips",                     "qwl_clips" },
	{ "qwl_tab tournaments",               "qwl_tournaments" },
	{ "qwl_mock_feed 1; qwl_tab recent",   "qwl_recent" },
	{ "qwl_scroll 600",                    "qwl_recent_scrolled" },
	{ "qwl_mock_live 1; qwl_tab active",   "qwl_active" },
	{ "qwl_mock_schedule 1; qwl_mock_live 1; qwl_tab schedule", "qwl_schedule" },
	{ "qwl_scroll 500",                    "qwl_schedule_scrolled" },
	{ "qwl_scroll -9999; qwl_schedule_day 1", "qwl_schedule_tomorrow" },
	{ "qwl_mock_notes 1; qwl_notify 1",    "qwl_notify" },
	{ "qwl_notify 0; qwl_toast 2; qwl_toast 0", "qwl_notify_toasts" },
	{ "qwl_tour test-duel-tourney 0",      "qwl_tour_info" },
	{ "qwl_tour test-duel-tourney 1",      "qwl_tour_standings" },
	{ "qwl_tour test-duel-tourney 2",      "qwl_tour_fixtures" },
	{ "qwl_tour test-duel-tourney 4",      "qwl_tour_stats" },
	{ "qwl_tour test-duel-tourney 5",      "qwl_tour_teams" },
	{ "qwl_tour eu-fall-2026 3",           "qwl_tour_playoffs" },
	{ "qwl_match 784",                     "qwl_match_duel" },
	{ "qwl_match 464",                     "qwl_match_team" },
	{ "qwl_scroll 220",                    "qwl_match_team_scrolled" },
	{ "qwl_scroll 400",                    "qwl_match_team_docked" },
	{ "qwl_tab settings",                  "qwl_settings" },
	{ "qwl_settings_tab 2",                "qwl_settings_view" },
	{ "qwl_settings_tab 7",                "qwl_settings_voice" },
	{ "qwl_mock lobby 4on4",               "qwl_lobby_voice" },   // the lobby (the room's vote) with your team's voice (made up)
	{ "qwl_tab setup",                     "qwl_setup" },           // SET UP YOUR QUAKE, on PLAYER
	{ "qwl_mock servers; qwl_tab setup matchmaking", "qwl_setup_matchmaking" },   // ...its MATCHMAKING, made up
	{ "qwl_mock servers off; qwl_tab import", "qwl_import" },          // IMPORT, finding this computer's ezQuakes
	{ "qwl_import_mock 2",                 "qwl_import_found" },    // ...its steps made up: three found
	{ "qwl_import_mock 3",                 "qwl_import_choose" },   // ...WHAT COMES ALONG, counted
	{ "qwl_import_mock 4",                 "qwl_import_bring" },    // ...BRING IT IN, part way
	{ "qwl_import_mock 5",                 "qwl_import_done" },     // ...and done
	{ "qwl_settings_tab 8",                "qwl_settings_vfxlab" },
	{ "qwl_fxlab 1",                       "qwl_fxlab" },
	{ "qwl_fxlab 1",                       "qwl_fxlab_later" },
	{ "qwl_fxlab 0; qwl_hexframe 1; qwl_profile \"\" 0", "qwl_profile_hexframe" },
	{ "qwl_tab ladder",                    "qwl_ladder_hexframe" },
	{ "qwl_hexframe 1; qwl_tab play",      "qwl_play_hexframe" },
	{ "qwl_hexframe 0; qwl_mock ingame 4on4; qwl_tab play", "qwl_inmatch" },   // PLAY in a match (made up)
	{ "qwl_mock ingame 4on4; qwl_tab play; qwl_mock voice", "qwl_inmatch_voice" },   // ...with your team's voice (made up: one talking, one muted, one deafened)
	{ "qwl_mock voice 2",                  "qwl_inmatch_voice_panel" },   // ...a teammate's volume
	{ "qwl_mock voice 3",                  "qwl_inmatch_voice_out" },     // ...left the room: JOIN VOICE
};

// The next screen from `i` on that the pass takes (qwl_autoshot_only: those
// whose name contains it; a scrolled shot follows the one it scrolls).
static int Autoshot_Next(int i)
{
	int n = (int)(sizeof(autoshots) / sizeof(autoshots[0]));
	while (i < n && qwl_autoshot_only.string[0] && !strstr(autoshots[i].shot, qwl_autoshot_only.string)) i++;
	return i;
}

TRANSIENT static int    shot_step = -1;            // the screen the pass is on (-1: not started)...
TRANSIENT static double shot_since, shot_quiet;    // ...since when, and since when nothing's loaded
TRANSIENT static qbool  shot_ended;                // ...the last shot asked for, and the quit

static void Autoshot_Step(void)
{
	int n = (int)(sizeof(autoshots) / sizeof(autoshots[0]));
	qbool idle = QWL_API_Idle() && QWL_PicLoad_Idle() && QWL_Stream_Idle();
	if (shot_step < 0) {
		if (!QWL_API_SignedIn()) return;    // wait for /api/me
		shot_step = Autoshot_Next(0);
		shot_since = curtime;
		if (shot_step < n) Cbuf_AddText(va("%s\n", autoshots[shot_step].cmd));
		return;
	}
	if (shot_step >= n) {
		if (!shot_ended) { shot_ended = true; Cbuf_AddText("wait\nwait\nwait\nscreenshot qwl_zz_end.png\nwait\nwait\nquit\n"); }
		return;
	}
	if (!idle) shot_quiet = curtime;
	// settled: the page in a while, everything idle half a second (or a ceiling)
	if (curtime - shot_since > 1.6 && (curtime - shot_quiet > 0.5 || curtime - shot_since > 12)) {
		Cbuf_AddText(va("screenshot %s.png\n", autoshots[shot_step].shot));
		if ((shot_step = Autoshot_Next(shot_step + 1)) < n) {
			Cbuf_AddText(va("%s\n", autoshots[shot_step].cmd));
			shot_since = curtime;
		}
	}
}

// A soft tick as the pointer comes onto something to press:
// not on a backdrop, not within a beat of the last, nor as a page
// arrives under a pointer that hasn't moved.
static void Hover_Tick(void)
{
	int h = UI_Hover();
	if (h == hover_last) return;
	hover_last = h;
	if (h == HIT_NONE || qwl_ui.hover_backdrop || UI_Now() - qwl_page_t0 < 0.25) return;
	if (curtime - hover_at < 0.045) return;
	hover_at = curtime;
	Sound_Play(QWL_SND_HOVER);
}

// Every client frame (the screen up or not): the match's state, and what it
// asks of the screen — up for a map's result, over everything for a match
// found (a replay stopped, what follows a map closed: the ready check can't
// wait), or gone for the game. What follows a map goes with the screen.
void Menu_QWLeague_Frame(void)
{
	qbool up = key_dest == key_menu && m_state == m_qwleague;
	Sound_Warm();
	QWL_Host_CountdownOurs(Match_OnServer());   // (KTX's countdown drawn as ours on our match's server only; elsewhere its own print)
	Sound_CountdownThink();   // (the game's countdown, the screen up or not: its start and last three seconds sounded)
	CountHud_Think();         // (...and the second it's at, for its overlay)
	VoiceHud_Think();   // (someone into your voice channel or out: its cue, the screen up or not)
	Update_Think();     // (a new release coming in: the screen up for it, out of the game's menus)
	// SET UP YOUR QUAKE left for the game (resume, a match starting): what it
	// changed stays on, unsaved; it's SETTINGS the screen comes back to (the
	// console over it is fine: a look at a bind isn't leaving)
	if (tab == TAB_SETUP && key_dest == key_game && !QWL_Host_PreviewWalking())   // (walking the preview: ESC brings it back)
		Page_Switch(TAB_SETTINGS);
	// The game with the keys and the screen not up, whatever m_state says (a
	// map loaded from the console opened over the screen, which keeps it): no
	// menu's state, or the engine draws no HUD and no crosshair (cl_screen.c).
	// Walking the preview keeps the screen up over the game on purpose.
	if (key_dest == key_game && m_state == m_qwleague && !QWL_Host_PreviewWalking()) m_state = m_none;
	switch (Match_Think()) {
		case MATCH_WANT_FOUND:   // (the ready check, a custom round: you're brought to it from whatever window you're in)
			QWL_Clip_Cancel();   // (a clip in any state: one still downloading or failed would sit over READY, with its keys)
			Notify_Close();      // (the side panels too: they draw over READY, and a click would only close them)
			Friends_Close();
			After_Close();
			QWL_Host_BringToFront();
			if (!up) M_EnterMenu(m_qwleague);
			break;
		case MATCH_WANT_SCREEN:
			if (!up) M_EnterMenu(m_qwleague);
			break;
		case MATCH_WANT_ROOM:   // (a match you left, on as the client starts: its room, REJOIN on it)
			if (!up) M_EnterMenu(m_qwleague);
			Land_OnMatch();
			break;
		case MATCH_WANT_GAME:
			if (up && !Outcome_Up()) M_LeaveMenus();   // (a match called off, told: the screen stays till it's read)
			break;
		default:
			if (m_state != m_qwleague) After_Close();   // (the console over it is fine: it keeps m_state)
			break;
	}
	{   // a watched series' end run through: its match report (not recorded yet: RECENT GAMES, where it'll be)
		int report;
		if (After_WatchDone(&report)) {
			if (report > 0) Page_Open(TAB_MATCH, va("%d", report));
			else Page_Go(TAB_RECENT);
		}
	}
}

// Our own pointer, last and in real pixels (the engine's is hidden while this
// screen is up: cl_screen.c SCR_DrawCursor), `a` of it; none for screenshots.
static void Draw_Pointer(float a)
{
	float cx, cy, sz = 22;
	if (!IN_QuakeMouseCursorRequired() || qwl_autoshot.integer) return;
	cx = (float)(scr_pointer_state.x / vid.width) * CW;
	cy = (float)(scr_pointer_state.y / vid.height) * CH;
	UI_Pic(Rect(cx - sz * 0.06f, cy - sz * 0.04f, sz, sz), "ui-cursor", a);
}

// What takes the whole screen, nothing else drawn: the splash still all there
// is; over a replay its controls (and the pointer while they show); qwl_mock
// end's run; after a map its scoreboard and what follows; the way into a
// game. True: it drew the frame.
static qbool Draw_WholeScreen(float splash, float dt)
{
	float it;
	if (Update_Up()) {   // a new release coming in: nothing else till it's in, the start's splash neither (an update at start is seen)
		Update_Draw();
		Draw_Pointer(1);   // (RESTART NOW to press)
		return true;
	}
	if (splash >= 1) {
		Splash_Draw(1);
		return true;
	}
	if (QWL_Clip_Active()) {
		Draw_Replay(dt);
		UI_SetGammaComp(0, 1);
		if (rp_vis > 0.05f) Draw_Pointer(rp_vis);   // (while its controls show)
		return true;
	}
	if (Match_EndDraw()) return true;
	if (Watch_Draw()) return true;   // (qwl_mock watch's views, over the screen)
	if (After_Draw()) {
		if (After_Pointer()) Draw_Pointer(1);   // (its button to press)
		return true;
	}
	if (Match_Intro(&it)) {
		Intro_Draw(it);
		return true;
	}
	return false;
}

// What the match's views draw with from up here, told them before any of
// them draws (they sit under the shell and the pages: qwl_match.h).
static void Tell_Match(void)
{
	qwl_match_frame_t f;
	f.queue_box = QueueBox_Rect();
	f.queue_rest_top = QueueBox_RestTop();
	f.page_bottom = PAGE_BOTTOM;
	Match_SetFrame(&f);
}

// An answer to a max ping raise that came too late, told in a toast.
static void Tell_OfferRefused(void)
{
	char why[QWL_ERROR_LEN];
	if (Offer_Refused(why, sizeof(why))) Notify_Problem("Ping cap offer", why);
}

// Over the game, the screen down (the engine's hook, cl_screen.c): qwl_mock
// end's and potg's views (the match's end, its play of the game), who's
// talking in voice and KTX's countdown (qwl_voice_hud.c). A frame of the
// UI's only when one of them draws.
void Menu_QWLeague_DrawOverlay(void)
{
	qbool end = Match_EndOverlayUp(), voice = VoiceHud_Up(), count = CountHud_Up(), watch = Watch_OverlayUp();
	if (!end && !voice && !count && !watch) return;
	UI_BeginFrame();
	if (end || watch) {
		Tell_Match();
		QWL_Host_EndOverlay();   // (its colours as the screen's, not washed by the player's gamma; its own board, not the game's)
	}
	if (end) Match_EndOverlay();
	if (watch) Watch_Overlay();   // (a match watched: its map's end, its series' sting)
	if (voice) VoiceHud_Draw();
	if (count) CountHud_Draw();
	UI_EndFrame();
	UI_FinishOverlay();
}

// qwl_frametime: the screen's frames timed (dev), in its top right corner:
// how many a second, and the slowest of the last FT_WINDOW seconds (over the
// sound's buffer, s_desiredsamples at s_khz, the mixer runs dry: it crackles).
#define FT_WINDOW 2.0
#define FT_PX     10      // its words this big, on a plate this dark (alpha)...
#define FT_SHADE  200
#define FT_EDGE   8       // ...this far in from the corner, this tall, the words this far in
#define FT_H      24
#define FT_PAD    10
TRANSIENT static struct {
	qbool  on;
	double last, since;   // the last frame (Sys_DoubleTime; 0: none yet); the window's start
	int    frames;
	float  fps, worst, worst_now;   // as said; the window's so far
} ft;

// Turned on or off: timed afresh from the next frame.
static void FrameTime_Set(qbool on)
{
	memset(&ft, 0, sizeof(ft));
	ft.on = on;
	ft.since = Sys_DoubleTime();
}

// A frame timed: every one the screen draws (a whole-screen view's too).
static void FrameTime_Tick(void)
{
	double now = Sys_DoubleTime(), dt = ft.last > 0 ? now - ft.last : 0;
	if (!ft.on) return;
	ft.last = now;
	ft.frames++;
	ft.worst_now = max(ft.worst_now, (float)(dt * 1000));
	if (now - ft.since < FT_WINDOW) return;
	ft.fps = (float)(ft.frames / (now - ft.since));
	ft.worst = ft.worst_now;
	ft.frames = 0;
	ft.worst_now = 0;
	ft.since = now;
}

static void Draw_FrameTime(void)
{
	qwl_text_t t = TLabel(FT_PX, COL_WHITE);
	const char *say;
	float w;
	if (!ft.on) return;
	say = va("%.0f FPS  -  SLOWEST %.1f MS", ft.fps, ft.worst);
	w = UI_TextWidth(t, say);
	UI_Fill(Rect(CW - FT_EDGE - w - 2 * FT_PAD, FT_EDGE, w + 2 * FT_PAD, FT_H), QWL_RGB(HEX_BLACK, FT_SHADE));
	UI_TextAt(CW - FT_EDGE - FT_PAD - w, FT_EDGE + FT_H / 2 - UI_CapHeight(t) / 2, t, say);
}

// The screen, each frame it's up — the console over it too (it runs on under
// the console: toasts, the ready check, what's live; the pointer the console's).
void Menu_QWLeague_Draw(void)
{
	float dt, splash;
	qbool splash_going, console = key_dest == key_console;

	UI_BeginFrame();
	Footer_Update();   // (where the pages end, for all of the frame)
	Tell_Match();
	dt = (float)(last_frame ? min(0.1, curtime - last_frame) : 0.016);
	last_frame = curtime;
	FrameTime_Tick();   // (qwl_frametime; its readout drawn last, over the rest)

	// the start's splash: all there is till it goes, then over the screen as it
	// goes (the page arriving under it)
	splash = Splash_Cover(&splash_going);
	if (splash_going) qwl_page_t0 = UI_Now();
	if (Draw_WholeScreen(splash, dt)) {
		if (QWL_API_SignedIn()) Preload_Startup();   // (the splash's wait: the heavy art decoding meanwhile)
		UI_EndFrame();
		UI_FinishFrame();
		return;
	}

	Ground_Update(tab, Page(tab)->ground ? Page(tab)->ground() : 0, Page(tab)->stage ? Page(tab)->stage() : 0);
	Draw_Backdrop();

	if (!QWL_API_SignedIn() || Signin_Mocked()) {
		Draw_SignInScreen();
	}
	else {
		float pt = PageTime();
		qbool foot = Footer_Needed();   // (no footer but while a broadcast's up)
		{
			float e = EaseOutCubic(Clamp01(pt / PG_IN));
			if (e > 0.003f) {
				float old = PushAlpha(e);
				Draw_Page(tab, dt);
				PopAlpha(old);
			}
			// the ground again in the bars' bands, over whatever scrolled under
			// them: the top bar's slants and the footer don't hide it themselves
			Draw_BackdropBand(Rect(0, 0, CW, BAR_H));
			if (foot) Draw_BackdropBand(Rect(0, PAGE_BOTTOM, CW, FOOT_H));
			// a page with a sub-bar scrolls under it: no band across the row,
			// the content fading out as it nears the bar (the pill keeps its fill)
			if (NavTabs_Shown(Page(tab)->subnav)) Draw_BackdropFade(BAR_H, SUBNAV_Y, SUBNAV_BOTTOM + 24);
		}
		Draw_SubNav(Page(tab)->subnav);
		Draw_TopBar(Page(tab)->topnav);
		if (foot) Draw_Footer();
		Draw_QueueBox();
		Outcome_DrawNotice(QueueBox_Rect());   // a match that fell through, told over the box
		Draw_OfflineStrip(dt);
		Friends_DrawHeads(dt);   // your conversations down the right, under every overlay and modal
		if (Page(tab)->overlay) Page(tab)->overlay(dt);
		Draw_NewsReader(dt);   // the patch notes, over any page
		Offer_Draw();   // a raise of your max ping, offered while you search
		Overlap_Draw();   // an official game of yours near: asked about before you queue
		Tell_OfferRefused();
		Quit_Draw(dt);   // (under the ready check: a match found while it asks is seen)
		Ready_Draw();
		Outcome_Draw();   // a match called off, told: over the pages and modals, till it's read
		Notify_Draw(dt);
		Friends_Draw(dt);
		Draw_Handoff(dt);
		if (qwl_fxlab.integer) Draw_FxLab();
	}
	Update_DrawLock();   // a new release found while the client runs: locked behind its dialog till it restarts, signed in or not

	if (splash > 0) Splash_Draw(splash);
	UI_DrawTooltip();   // what's under the pointer, named (a page's UI_Tooltip), over all of it
	if (key_dest == key_menu && CountHud_Mocked()) CountHud_Draw();   // (qwl_mock countdown over the screen; in the game: the overlay)

	Draw_FrameTime();
	if (!console) Draw_Pointer(1.0f);

	UI_EndFrame(); // hover resolves against the regions this frame registered
	if (console) qwl_ui.hover = 0;   // (nothing under the pointer: it's the console's)
	Hover_Tick();
	if (QWL_API_SignedIn()) {
		Preload_Startup();
		Prefetch_Hovered();
	}
	UI_FinishFrame();

	if (qwl_autoshot.integer) Autoshot_Step();
}

// A click: the screen's own regions (nav, top bar, footer), widgets shown on
// several pages (clip cards, the hand-off modal), else the page's.
static void Activate(int id)
{
	if (id == HIT_NONE || id == HIT_MODAL) return;
	UI_Flash(id);   // a nav cell it lands on flashes
	if (id >= HIT_RETRY0 && id <= HIT_RETRY_LAST) {   // TRY AGAIN, wherever it's drawn (a page, a panel, the sign-in, the offline strip)
		Fetch_Retry();
		Sound_Play(QWL_SND_TICK);
		return;
	}
	if (Update_Click(id)) return;   // the update's RESTART NOW, its lock's UPDATE AND RESTART, a failed one's QUIT, signed in or not
	if (SysMsg_Click(id)) return;   // the broadcast's cross, signed in or not
	{   // the series over's NEXT, REQUEUE, MATCH REPORT (its views take the whole screen)
		int report;
		if (After_Click(id, &report)) {
			if (report > 0) Page_Open(TAB_MATCH, va("%d", report));
			return;
		}
	}
	if (!QWL_API_SignedIn() || Signin_Mocked()) {
		Signin_Click(id);
		return;
	}
	if (Handoff_Click(id)) return;
	if (News_Click(id)) return;   // the patch notes (and HOME's card that opens them)
	if (Notify_Click(id)) return;
	if (Friends_Click(id)) return;
	if (id >= HIT_TAB0 && id <= HIT_TAB_LAST) Page_Nav((qwl_tab_t)(id - HIT_TAB0));
	else if (id == HIT_HOME)       Page_Go(TAB_HOME);
	else if (id >= HIT_SUBNAV0 && id <= HIT_SUBNAV_LAST) {   // the open page's sub-bar: the page hears which
		const qwl_navtabs_t *sn = Page(tab)->subnav;
		if (sn && id - HIT_SUBNAV0 < sn->count) sn->pick(id - HIT_SUBNAV0);
	}
	else if (id >= HIT_TOPNAV0 && id <= HIT_TOPNAV_LAST) {   // ...or its tabs in the top bar
		const qwl_navtabs_t *tn = Page(tab)->topnav;
		if (tn && tn->pick && id - HIT_TOPNAV0 < tn->count) tn->pick(id - HIT_TOPNAV0);
	}
	else if (id == HIT_BACK)       { if (Page(tab)->back) Page(tab)->back(); }
	else if (id == HIT_BELL)       Notify_Toggle();
	else if (id == HIT_FRIENDS)    Friends_Toggle();
	else if (id == HIT_PATCHNOTES) News_Toggle();
	else if (id == HIT_QUEUE_ACT || id == HIT_READY) Match_QueueAct();
	else if (id == HIT_DECLINE)    Match_QueueDecline();
	else if (id == HIT_RM_AWAY)    Ready_StepAway();
	else if (id == HIT_MODAL_BACK) { /* a modal's backdrop: nothing under it */ }
	else if (Outcome_Click(id)) { /* a match called off, told: OK, DISMISS */ }
	else if (Offer_Click(id)) { /* a raise of your max ping offered: yes, no */ }
	else if (Overlap_Click(id)) { /* an official game of yours near: queue anyway, cancel */ }
	else if (Lobby_Click(id)) { /* the match's views: the lobby's vote or veto, its chat, the room's controls */ }
	else if (MatchVoice_Click(id)) { /* your team's voice: the lobby's, the queue box's */ }
	else if (id == HIT_SETTINGS)   { if (tab == TAB_SETUP) Page(tab)->back(); else Page_Nav(TAB_SETTINGS); }   // (open, or closed)
	else if (Quit_Click(id)) { /* the top bar's quit, and what it asks */ }
	else if (id == HIT_SHRUNES)    { QWL_API_OpenSite("/shop"); Sound_Play(QWL_SND_TICK); }
	else if (id == HIT_LOGOUT)     { QWL_API_Logout(); Sound_Play(QWL_SND_BACK); }
	else if (Page(tab)->click) Page(tab)->click(id);
}

void Menu_QWLeague_Key(int key, wchar unichar)
{
	const qwl_page_t *pg = Page(tab);
	qbool console_key = key == '`' || key == '~';
	if (!console_key && (Update_Up() || Update_Locked())) return;   // the update: nothing under it till it's in (the splash's place too)
	if (!console_key && Splash_Up()) {   // the splash: nothing under it yet (ESC stops qwl_splash loop)
		Splash_Key(key);
		return;
	}
	if (!console_key && Signin_Mocked()) {   // qwl_mock signin: the sign-in owns the keyboard, as signed out (ESC ends it)
		Login_Key(key, unichar);
		return;
	}
	// a replay's controls, then the replay hand-off, own the keyboard
	if (QWL_Clip_Active() && !console_key) {
		if (key != K_MOUSE1 && key != K_MOUSE2) Replay_Key(key, unichar);
		return;
	}
	if (Handoff_Key(key)) return;
	if (!console_key && Match_EndKey(key)) return;       // the series' end's run: on past its board, ESC out while its replay loads
	if (!console_key && Watch_Key(key)) return;          // qwl_mock watch's views: ESC closes them
	if (!console_key && After_Key(key)) return;          // after a map: ESC moves on (mid-series: closes it); its buttons are Activate's
	if (!console_key && Match_IntroKey(key)) return;   // the way into the game: a key skips it (in the order they're drawn)
	if (!console_key && Outcome_Key(key)) return;   // a match called off, told: it's read before anything under it
	if (!console_key && LobbyChat_Key(key, unichar)) return;   // the lobby's chat (ENTER opens it; open, it types)
	if (!console_key && Ready_Key(key)) return;
	if (!console_key && Quit_Key(key)) return;   // quitting asked: ESC no, ENTER yes
	if (!console_key && Overlap_Key(key)) return;   // an official game of yours near, asked about: ESC no, ENTER queues
	if (!console_key && Offer_Key(key)) return;   // a raise of your max ping offered: answered by a click only
	if (QWL_API_SignedIn() && News_Key(key)) return;
	if (QWL_API_SignedIn() && Notify_Key(key)) return;
	if (QWL_API_SignedIn() && Friends_Key(key, unichar)) return;
	// the page first (its back, its arrows, the settings editor)
	if (!console_key && QWL_API_SignedIn() && pg->key && pg->key(key, unichar)) return;
	// a place stepped into (its tabs hold the top bar): ESC is its way back
	if ((key == K_ESCAPE || key == K_BACKSPACE) && QWL_API_SignedIn() && pg->back) {
		pg->back();
		return;
	}
	// ESC goes back, up to the landing page (a page's own views and places
	// stepped into went back above); there, in a game, back to the game, else
	// it asks whether to quit. It never opens the console: that's ` / ~, or the
	// key it's bound to (the switch's default; the console's own ESC / togglemenu
	// brings the screen back).
	if (key == K_ESCAPE) {
		if (QWL_API_SignedIn() && tab != TAB_HOME) Page_Go(TAB_HOME);
		else if (cls.state >= ca_active) { key_dest = key_game; m_state = m_none; }
		else if (QWL_API_SignedIn()) Quit_Ask();
		return;
	}
	if (console_key) {   // the console over the screen (after a map: over its views), which runs on under it; its toggle back to it
		Cbuf_AddText("toggleconsole\n");
		return;
	}
	// signed out: the sign-in owns the keyboard (typing, TAB between fields, ENTER)
	if (!QWL_API_SignedIn()) {
		Login_Key(key, unichar);
		return;
	}
	switch (key) {
		case K_UPARROW:   if (pg->scroll) UI_ScrollBy(pg->scroll, -60);  break;
		case K_DOWNARROW: if (pg->scroll) UI_ScrollBy(pg->scroll, 60);   break;
		case K_MWHEELUP:  if (pg->scroll) UI_ScrollBy(pg->scroll, -120); break;
		case K_MWHEELDOWN: if (pg->scroll) UI_ScrollBy(pg->scroll, 120); break;
		case K_PGUP:      if (pg->scroll) UI_ScrollBy(pg->scroll, -400); break;
		case K_PGDN:      if (pg->scroll) UI_ScrollBy(pg->scroll, 400);  break;
		default:   // the console on a key of the player's own: last, so never a key a page, a panel or typing takes
			if (!QWL_Host_WantsText() && !strcasecmp(QWL_Host_Binding(key), "toggleconsole")) Cbuf_AddText("toggleconsole\n");
			break;
	}
}

// The pointer over the screen: a replay's controls, else the page's.
static void Screen_Mouse(const mouse_state_t *ms)
{
	if (QWL_Clip_Active()) {
		Replay_Mouse(ms);
		return;
	}
	MatchVoice_Mouse(ms);   // a teammate's volume, dragged
	if (Page(tab)->mouse) Page(tab)->mouse(ms);
	if (ms->button_up == 1 && UI_Hover() != HIT_NONE) Activate(UI_Hover());
}

qbool Menu_QWLeague_Mouse_Event(const mouse_state_t *ms)
{
	UI_SetMouse((float)ms->x, (float)ms->y);
	Screen_Mouse(ms);
	return !ms->button_up;
}

// qwl_tab <page> — scripting / screenshots: any page by its name (qwl_tab_name)
static void Tab_f(void)
{
	int i;
	if (Cmd_Argc() < 2) {
		Com_Printf("qwl_tab <page> [where on it]:");
		for (i = 0; i < TAB_COUNT; i++) Com_Printf(" %s", qwl_tab_name[i]);
		Com_Printf("\n");
		return;
	}
	for (i = 0; i < TAB_COUNT; i++) {
		if (!strcasecmp(Cmd_Argv(1), qwl_tab_name[i])) {
			if (Cmd_Argc() > 2) Page_Open((qwl_tab_t)i, Cmd_Argv(2));
			else Page_Go((qwl_tab_t)i);
			return;
		}
	}
	Com_Printf("unknown tab %s\n", Cmd_Argv(1));
}

// qwl_debug — dump the dimensions the layout is derived from
static void Debug_f(void)
{
	int mw, mh;
	QWL_Host_MenuSize(&mw, &mh);
	Com_Printf("qwl: t=%.1f vid %dx%d menu %dx%d scaleMenu %s S %.3f canvas %.1fx%.1f font \"%s\" m_state %d key_dest %d\n",
	           cls.realtime, vid.width, vid.height, mw, mh,
	           scr_scaleMenu.string, qwl_ui.s, CW, CH, qwl_font.string,
	           (int)m_state, (int)key_dest);
}

// Console commands, registered by the exe (qwl_host.c) and routed here: the
// screen's own, else the page that knows the command.
// qwl_mock_loading [0|1|2|3] (dev): every fetch shown on its way (1), failed
// (2) or with the server unreachable (3), whatever page is up; 0 off. Alone,
// it flips between off and on its way.
static void MockLoading_f(void)
{
	static const char *const said[] = { "off", "every fetch on its way", "every fetch failed", "the server unreachable" };
	qwl_mock_fetch_t m = Cmd_Argc() > 1 ? (qwl_mock_fetch_t)atoi(Cmd_Argv(1))
	                   : QWL_API_MockFetching() == QWL_MOCK_OFF ? QWL_MOCK_LOADING : QWL_MOCK_OFF;
	QWL_API_MockFetch(m);
	Com_Printf("qwl_mock_loading: %s\n", said[QWL_API_MockFetching()]);
}

void Menu_QWLeague_Command(const char *name)
{
	int i;
	if (!strcmp(name, "menu_qwleague")) M_EnterMenu(m_qwleague);
	else if (!strcmp(name, "qwl_tab")) Tab_f();
	else if (!strcmp(name, "qwl_debug")) Debug_f();
	else if (!strcmp(name, "qwl_reload")) UI_ReloadPics();
	else if (!strcmp(name, "qwl_mock_loading")) MockLoading_f();
	else if (!strcmp(name, "qwl_frametime")) FrameTime_Set(Cmd_Argc() > 1 ? atoi(Cmd_Argv(1)) != 0 : !ft.on);
	else if (Notify_Command(name)) return;
	else if (Friends_Command(name)) return;
	else if (Signin_Command(name)) return;   // (qwl_mock signin: before the match's qwl_mock)
	else if (CountHud_Command(name)) return;   // (qwl_mock countdown: likewise)
	else if (Match_Command(name)) return;
	else if (Splash_Command(name)) return;
	else if (Update_Command(name)) return;
	else if (!strcmp(name, "qwl_scroll")) {
		// dev: jump (no easing) so a screenshot catches the page scrolled
		qwl_scroll_t *s = Page(tab)->scroll;
		if (s && Cmd_Argc() > 1) { UI_ScrollBy(s, (float)atof(Cmd_Argv(1))); s->pos = s->to; }
	}
	else {
		for (i = 0; i < TAB_COUNT; i++) if (Page(i)->command && Page(i)->command(name)) return;
	}
}

// State that survives a live reload (QWL_HOT, qwl_hot.c): the old copy saves
// it into a buffer the exe keeps, the new copy reads it back — only when the
// list is unchanged (a signature over the names and sizes says so).
static void Persist_All(qwl_persist_t *p)
{
	int i;
	PERSIST(p, tab);
	PERSIST(p, qwl_page_t0);
	PERSIST(p, qwl_ui.now);   // every entrance clock is on it
	PERSIST(p, landed);
	Signin_Persist(p);
	Splash_Persist(p);
	Hero_Persist(p);
	Friends_Persist(p);
	Match_Persist(p);
	for (i = 0; i < TAB_COUNT; i++) if (Page(i)->persist) Page(i)->persist(p);
}

size_t Menu_QWLeague_Persist(void *buf, size_t cap, qbool save)
{
	qwl_persist_t p;
	p.buf = (unsigned char *)buf;
	p.cap = cap;
	p.n = sizeof(p.sig);
	p.sig = 5381;
	p.pass = 0;
	p.save = save;
	Persist_All(&p);
	if (save) memcpy(p.buf, &p.sig, sizeof(p.sig));
	else if (cap < sizeof(p.sig) || memcmp(p.buf, &p.sig, sizeof(p.sig))) return 0;   // a different layout: start fresh
	p.pass = 1;
	Persist_All(&p);
	return p.n;
}

void Menu_QWLeague_Init(void)
{
	QWL_Host_Init();  // cvars, commands, session (once, in the exe)
	Signin_Init();
}

// Live reload (qwl_hot.c), just before this copy of the screen is unloaded:
// what it holds that would outlive it let go — every picture's texture and
// name (the new copy reads them again), the sign-in's fields wiped.
void Menu_QWLeague_Unload(void)
{
	UI_FreePics();
	Signin_Init();
}

/*
QWLeague screen — TOURNAMENTS: the circuit and one tournament (info, standings,
fixtures, playoffs, statistics, teams). Here: the page and what its files share; the
banner, the list and a tournament beside it (qwl_page_tourn.h).
*/

#include "qwl_page_tourn.h"
#include "qwl_page_stats.h"

// ---------------------------------------------------------------------------
// drawing — TOURNAMENTS (frontend /tournaments, /tournaments/<slug>/...)
//
// The list: the live (else the next) tournament on the banner the marine
// breaks out of, then every tournament as an art card, upcoming & live or
// completed, by region. A tournament: the banner with its countdown, and
// Information (phase, overview, map pool, divisions, rules; what's scheduled,
// what was just played), Standings, Fixtures by round, the Playoffs bracket
// to its champion, the players' Statistics, and the Teams.

// shared with the page's files (qwl_page_tourn.h)
char        tour_slug[64];
int         tour_tab = 0;                       // INFORMATION STANDINGS FIXTURES PLAYOFFS STATISTICS TEAMS
int         tour_list_tab = 0;                  // 0 upcoming & live, 1 completed
int         tour_region = 0;                    // 0 all, then each of qwl_continents
int         tour_div = 0;                       // division index on standings / fixtures / playoffs / teams
int         tour_stat_div = 0;                  // ...on statistics: 0 all, then each
int         tour_round = 0;                     // fixtures' round picked (0: the one on now)
TRANSIENT double      tour_t0 = -10;                      // the view arrived
TRANSIENT qbool       tour_has_po;                        // the one open has playoffs to show (its PLAYOFFS tab)
TRANSIENT char        tour_card_slug[TOUR_FEAT_SLOT + 1][64];  // a card's tournament (its region's slot), the featured one last
TRANSIENT int         tour_fix_match[QWL_TFIX_MAX];       // a fixture's match report
TRANSIENT qwl_tourns_t tour_list;                         // the list (its prefetch's too)
const char *const tour_list_labels[2] = { "UPCOMING & LIVE", "COMPLETED" };

typedef char tour_hits_fit[HIT_TO_END <= QWL_HITS_TOURN + 1000 ? 1 : -1];   // the page's region ids stay in its own thousand

static int    tour_view = 0;              // 0 the list, 1 a tournament
TRANSIENT static double tour_tab_t0 = -10;
static qwl_scroll_t tour_scroll;
TRANSIENT static char   tour_name_buf[TOUR_NAMES][QWL_NAME_LEN];
TRANSIENT static qwl_names_t tour_names = { "pressable names (TOUR_NAMES)", HIT_TO_NAME0, TOUR_NAMES, tour_name_buf, 0 };
static const char *const tour_tab_names[TOUR_TABS] = { "INFORMATION", "STANDINGS", "FIXTURES", "PLAYOFFS", "STATISTICS", "TEAMS" };
TRANSIENT static int    tour_view_prev = 0;         // the view being wiped away
TRANSIENT static double tour_switch_t0 = -10;       // when list <-> tournament last changed
TRANSIENT static int    tour_hovered = -1;          // the region the hover hook last preloaded for...
TRANSIENT static char   tour_preloaded[64];         // ...and the tournament open whose every tab's data is asked for

float TourIn(int i, float step, float dur)
{
	return Stagger(ViewClock(max(tour_t0, tour_tab_t0)), i, step, dur);
}

// The page's frame (stage, header, spotlight, tab bars): enters with the page
// or the tournament, never again on a tab change — only content does that.
float TourHeadIn(int i, float step, float dur)
{
	return Stagger(ViewClock(tour_t0), i, step, dur);
}

static void Tour_Open(const char *slug)
{
	tour_view_prev = tour_view;
	tour_switch_t0 = UI_Now();
	strlcpy(tour_slug, slug, sizeof(tour_slug));
	tour_view = 1;
	tour_tab = TOUR_TAB_INFO;
	tour_div = tour_stat_div = tour_round = 0;
	tour_t0 = tour_tab_t0 = UI_Now();
	UI_ScrollReset(&tour_scroll);
	Sound_Play(QWL_SND_TICK);
}

static void Tour_Back(void)
{
	tour_view_prev = tour_view;
	tour_switch_t0 = UI_Now();
	tour_view = 0;
	tour_t0 = tour_tab_t0 = UI_Now();
	UI_ScrollReset(&tour_scroll);
	Sound_Play(QWL_SND_TICK);
}

static void Tour_Tab(int t)
{
	if (t == tour_tab) return;
	tour_tab = t;
	if (t == TOUR_TAB_STATS) StatsPanel_Restart();
	tour_tab_t0 = UI_Now();
	UI_ScrollReset(&tour_scroll);
	Sound_Play(QWL_SND_TICK);
}

const char *TourRegionName(const char *r)
{
	int i;
	for (i = 0; i < QWL_CONTINENTS; i++) if (!strcmp(r, qwl_continents[i].id)) return qwl_continents[i].name;
	return UI_Upper(r);
}

// The status as a pill: SIGNUP OPEN green, IN PROGRESS accent (live dot), COMPLETED grey.
float Draw_TourStatus(float x, float y, float h, const char *status)
{
	qbool live = !strcmp(status, "active"), signup = !strcmp(status, "signup"), done = !strcmp(status, "completed");
	const char *lab = live ? "IN PROGRESS" : signup ? "SIGNUP OPEN" : done ? "COMPLETED" : UI_Upper(status);
	color_t c = live ? COL_WIN : signup ? COL_GOLD : COL_FG_DIM;
	qwl_text_t t = TLabel(h * 0.42f, c);
	float w;
	t.track = 0.25f;
	w = UI_TextWidth(t, lab) + h * 1.6f;
	UI_NineSlice(Rect(x, y, w, h), h / 2, "rr-ink", 0.75f);
	UI_NineSliceTint(Rect(x, y, w, h), h / 2, "rim-white", c, 0.45f);
	UI_Circle(x + h * 0.55f, y + h / 2, h * 0.14f, live ? UI_LivePulse() : c);
	UI_TextBox(Rect(x + h * 0.9f, y, w - h * 0.9f, h), t, HA_LEFT, VA_MIDDLE, lab);
	return w;
}

// A clan's tag tile in its colours (the clans page's), or a player's portrait.
void Draw_TSideTile(qwl_rect_t r, const qwl_tside_t *s)
{
	if (TourSolo(s)) { UI_Avatar(r, s->avatar, 1.0f); return; }
	Draw_Banner(Rect(r.x + r.w * 0.06f, r.y, r.w * 0.88f, r.h), s->name, s->team, s->topcolor, s->bottomcolor, 0);
}

qbool TourSolo(const qwl_tside_t *s)
{
	return s->username[0] && !s->team[0];
}

const char *TourDates(const qwl_tourn_t *T)
{
	if (T->starts_at <= 0) return "DATES TO BE SET";
	if (T->ends_at <= 0) return va("FROM %s", FmtDate(T->starts_at, "%b %d, %Y"));
	return va("%s - %s", FmtDate(T->starts_at, "%b %d"), FmtDate(T->ends_at, "%b %d, %Y"));
}

double TourCountsTo(const qwl_tourn_t *T, const char **says)
{
	double now = (double)time(NULL);
	if (!strcmp(T->status, "active")) {
		*says = "TOURNAMENT ENDS IN";
		return T->ends_at > now ? T->ends_at : 0;
	}
	if (strcmp(T->status, "signup")) return 0;
	*says = T->signup_closes_at > 0 ? "SIGNUP CLOSES IN" : "STARTS IN";
	if (T->signup_closes_at > 0) return T->signup_closes_at > now ? T->signup_closes_at : 0;
	return T->starts_at > now ? T->starts_at : 0;
}

#define TB_FACE 0.84f   // a portrait, of the height a clan's banner would be

float Draw_TBadgeW(float h, const qwl_tside_t *s)
{
	return TourSolo(s) ? h * TB_FACE : h * QWL_BANNER_ASPECT;
}

float Draw_TBadge(float x, float cy, float h, const qwl_tside_t *s)
{
	float w = Draw_TBadgeW(h, s);
	if (TourSolo(s)) UI_AvatarSquare(Rect(x, cy - w / 2, w, w), s->avatar, 1.0f);
	else Draw_Banner(Rect(x, cy - h / 2, w, h), s->name, s->team, s->topcolor, s->bottomcolor, 0);
	return w;
}

qwl_text_t TourFit(qwl_text_t t, const char *str, float room, float least)
{
	float w = UI_TextWidth(t, str);
	if (w > room && w > 0) t.px *= max(least, room / w);
	return t;
}

int TourName(const char *who)
{
	return Names_Hit(&tour_names, who);
}

static void Draw_Tournaments(float dt)
{
	float w = WP(PROF_W), x0 = (CW - w) / 2, y0, bottom;   // the list's width...
	float dx = PageMargin(), dw = CW - 2 * dx;             // ...a tournament's: the ladder's
	float u = EaseInOutCubic(Clamp01((float)(UI_Now() - tour_switch_t0) / 0.6f));
	int dir = tour_view > tour_view_prev ? 1 : -1;
	Names_Reset(&tour_names);
	UI_ScrollStep(&tour_scroll, dt);
	y0 = (tour_view ? BAR_H + WP(26) : SUBNAV_BOTTOM + WP(22)) - tour_scroll.pos;   // the list under its sub-bar, a tournament under the top bar
	// the view being left slides off under a sweep of light; the new one arrives
	if (u < 1 && tour_view_prev != tour_view) {
		// the view being left is shown as it was (its own entrance clocks held
		// at done, else it would re-enter from nothing and blink out) while it
		// fades and slides away
		double t0 = tour_t0, tt0 = tour_tab_t0;
		float old = PushAlpha(1 - u), ox = qwl_ui.ox;
		tour_t0 = tour_tab_t0 = UI_Now() - 10;
		qwl_ui.inert = true;
		qwl_ui.ox = ox - dir * WP(80) * u;
		if (tour_view_prev) Draw_TourDetail(dx, BAR_H + WP(26), dw, dt); else Draw_TourList(x0, SUBNAV_BOTTOM + WP(22), w, dt);
		qwl_ui.ox = ox;
		qwl_ui.inert = false;
		tour_t0 = t0; tour_tab_t0 = tt0;
		PopAlpha(old);
	}
	{
		// the new one plays its own entrance; it only slides in here
		float old = PushAlpha(1), ox = qwl_ui.ox;
		if (u < 1 && tour_view_prev != tour_view) qwl_ui.ox = ox + dir * WP(120) * (1 - u);
		bottom = tour_view ? Draw_TourDetail(dx, y0, dw, dt) : Draw_TourList(x0, y0, w, dt);
		qwl_ui.ox = ox;
		PopAlpha(old);
	}
	if (u < 1 && tour_view_prev != tour_view) {
		float sx = dir > 0 ? -CW * 0.3f + CW * 1.6f * u : CW * 1.3f - CW * 1.6f * u;
		UI_PicTint(Rect(sx - qwl_ui.ox, BAR_H - WP(6), CW * 0.3f, WP(16)), "glow-line", TourHue(tour_slug, 255), 0.8f * (float)sin(u * M_PI));
	}
	tour_scroll.max = max(0.0f, bottom + tour_scroll.pos + WP(40) - PAGE_BOTTOM);
	Draw_ScrollShade(&tour_scroll, 0, CW);
	Draw_TPlayModal(dt);   // a challenge's dialog, over it all
}

// ---------------------------------------------------------------------------
// the page

// A tournament about to be opened: its detail and fixtures; once open, every
// tab's data (standings, brackets per division, teams) so switching is instant
// (true: all of it asked for — its detail was in to say its divisions).
TRANSIENT static qwl_tdetail_t   pre_detail;
TRANSIENT static qwl_tfixes_t    pre_fixes;
TRANSIENT static qwl_tstand_t    pre_stand[QWL_TDIV_MAX];
TRANSIENT static qwl_tbracket_t  pre_bracket[QWL_TDIV_MAX];
TRANSIENT static qwl_tteams_t    pre_teams;

static qbool Preload_Tournament(const char *slug, qbool all)
{
	int i;
	if (!slug || !slug[0]) return false;
	QWL_API_Tournament(slug, &pre_detail);
	QWL_API_TFixtures(slug, &pre_fixes);
	if (!all || pre_detail.state != QWL_LADDER_READY || strcmp(pre_detail.t.slug, slug)) return false;
	for (i = 0; i < pre_detail.div_count && i < QWL_TDIV_MAX; i++) {
		QWL_API_TStandings(slug, pre_detail.divs[i].id, &pre_stand[i]);
		QWL_API_TBracket(slug, pre_detail.divs[i].id, &pre_bracket[i]);
	}
	QWL_API_TTeams(slug, &pre_teams);
	return true;
}

// Arriving from another page: the circuit, at the top.
static void Tour_Enter(void)
{
	tour_view = tour_view_prev = 0;
	tour_tab = TOUR_TAB_INFO;
	UI_ScrollReset(&tour_scroll);
	tour_t0 = tour_tab_t0 = UI_Now();
}

// TOURNAMENTS in the nav while in one: back to the circuit.
static qbool Tour_Nav(void)
{
	if (tab != TAB_TOURN || !tour_view) return false;
	Tour_Back();
	return true;
}

static void Tour_SetFilter(int *v, int to)
{
	if (*v == to) return;
	*v = to;
	tour_tab_t0 = UI_Now();
	Sound_Play(QWL_SND_TICK);
}

static qbool Tour_Click(int id)
{
	int stats = StatsPanel_Click(id);
	if (stats == STATS_TURNED) UI_ScrollReset(&tour_scroll);
	if (stats != STATS_NOT_MINE || TourPlay_Click(id) || TourRounds_Click(id)) return true;
	if (id == HIT_TO_FEAT || id == HIT_TO_STAGE) Tour_Open(tour_card_slug[TOUR_FEAT_SLOT]);
	else if (id == HIT_TO_FEATSTAND) { Tour_Open(tour_card_slug[TOUR_FEAT_SLOT]); tour_tab = TOUR_TAB_STANDINGS; }
	else if (id >= HIT_TO_CARD0 && id <= HIT_TO_CARD_LAST) Tour_Open(tour_card_slug[id - HIT_TO_CARD0]);
	else if (id >= HIT_TO_REGION0 && id <= HIT_TO_REGION_LAST) Tour_SetFilter(&tour_region, id - HIT_TO_REGION0);
	else if (id >= HIT_TO_DIV0 && id <= HIT_TO_DIV_LAST) {
		if (tour_div != id - HIT_TO_DIV0) tour_round = 0;
		Tour_SetFilter(&tour_div, id - HIT_TO_DIV0);
	}
	else if (id >= HIT_TO_SDIV0 && id <= HIT_TO_SDIV_LAST) Tour_SetFilter(&tour_stat_div, id - HIT_TO_SDIV0);
	else if (id >= HIT_TO_DIVCARD0 && id <= HIT_TO_DIVCARD_LAST) {
		tour_div = id - HIT_TO_DIVCARD0;
		tour_round = 0;
		Tour_Tab(TOUR_TAB_STANDINGS);
	}
	else if (id >= HIT_TO_FIX0 && id <= HIT_TO_FIX_LAST) { if (tour_fix_match[id - HIT_TO_FIX0] > 0) MatchReport_Open(tour_fix_match[id - HIT_TO_FIX0]); }
	else if (Names_Get(&tour_names, id)) Profile_Open(Names_Get(&tour_names, id));
	else return false;
	return true;
}

// A card under the pointer: its detail and fixtures, ahead (once, as the
// pointer comes onto it); a name, its profile. Open: every tab's data, till
// it's all been asked for.
static void Tour_Hover(int id)
{
	if (id != tour_hovered) {
		tour_hovered = id;
		if (id >= HIT_TO_CARD0 && id <= HIT_TO_CARD_LAST) Preload_Tournament(tour_card_slug[id - HIT_TO_CARD0], false);
		else if (id == HIT_TO_FEAT || id == HIT_TO_STAGE || id == HIT_TO_FEATSTAND)
			Preload_Tournament(tour_card_slug[TOUR_FEAT_SLOT], false);
		else if (Names_Get(&tour_names, id)) Prefetch_Player(Names_Get(&tour_names, id));
		else StatsPanel_Hover(id);
	}
	if (tour_view && strcmp(tour_preloaded, tour_slug) && Preload_Tournament(tour_slug, true))
		strlcpy(tour_preloaded, tour_slug, sizeof(tour_preloaded));
}

static void Tour_Prefetch(void)
{
	QWL_API_Tournaments(&tour_list);
}

// TOURNAMENTS, on one tournament and one of its tabs (TOUR_TAB_*).
void Tournament_Open(const char *slug, int t)
{
	if (tab != TAB_TOURN) Page_Go(TAB_TOURN);
	Tour_Open(slug);
	Tour_Tab(bound(0, t, TOUR_TABS - 1));   // (a console's tab: any number)
}

// Opened from elsewhere (Page_Open): `arg` the tournament's slug, then its
// tab by name ("fixtures"; none, or one it hasn't: INFORMATION).
static void Tournament_OpenAt(const char *arg)
{
	char slug[sizeof(tour_slug)];
	const char *sp = strchr(arg, ' ');
	int t = TOUR_TAB_INFO, i;
	size_t n = sp ? (size_t)(sp - arg) : strlen(arg);
	if (!n || n >= sizeof(slug)) return;
	memcpy(slug, arg, n);
	slug[n] = 0;
	for (i = 0; sp && i < TOUR_TABS; i++) if (!strcasecmp(sp + 1, tour_tab_names[i])) t = i;
	Tournament_Open(slug, t);
}

// qwl_tour <slug> [tab]: a tournament, a tab of it
static qbool Tour_Command(const char *name)
{
	if (strcmp(name, "qwl_tour")) return false;
	if (Cmd_Argc() > 1) Tournament_Open(Cmd_Argv(1), Cmd_Argc() > 2 ? atoi(Cmd_Argv(2)) : TOUR_TAB_INFO);
	return true;
}

static void Tour_Persist(qwl_persist_t *p)
{
	PERSIST(p, tour_view);
	PERSIST(p, tour_slug);
	PERSIST(p, tour_tab);
	PERSIST(p, tour_list_tab);
	PERSIST(p, tour_region);
	PERSIST(p, tour_div);
	PERSIST(p, tour_stat_div);
	PERSIST(p, tour_round);
	PERSIST(p, tour_scroll);
}

// Its tabs: on the list, upcoming / completed on the sub-bar; in a tournament,
// its sections in the top bar (a place stepped into), the way back out of it
// to the list. Each set is none (its first label NULL) in the other view.

static const char *Tour_ListLabel(int i)
{
	return tour_view ? NULL : tour_list_labels[i];
}

static int Tour_ListNow(void)
{
	return tour_list_tab;
}

static void Tour_ListPick(int i)
{
	Tour_SetFilter(&tour_list_tab, i);
}

static const char *Tour_TabLabel(int i)
{
	return tour_view ? tour_tab_names[i] : NULL;
}

static int Tour_TabNow(void)
{
	return tour_tab;
}

static void Tour_TabPick(int i)
{
	if (i == TOUR_TAB_PLAYOFFS && !tour_has_po) return;   // no bracket yet
	Tour_Tab(i);
}

// Back: out of a tournament to the list; from the list, home.
static void Tour_Leave(void)
{
	if (tour_view) Tour_Back();
	else Page_Go(TAB_HOME);
}

static const qwl_navtabs_t tour_subnav = { .label = Tour_ListLabel, .count = 2, .selected = Tour_ListNow, .pick = Tour_ListPick };
static const qwl_navtabs_t tour_topnav = { .label = Tour_TabLabel, .count = TOUR_TABS, .selected = Tour_TabNow, .pick = Tour_TabPick };

const qwl_page_t page_tourn = { .draw = Draw_Tournaments, .enter = Tour_Enter, .nav = Tour_Nav, .open = Tournament_OpenAt,
                                .click = Tour_Click, .key = TourPlay_Key, .scroll = &tour_scroll, .hover = Tour_Hover,
                                .prefetch = Tour_Prefetch,
                                .command = Tour_Command, .persist = Tour_Persist, .subnav = &tour_subnav, .topnav = &tour_topnav,
                                .back = Tour_Leave };

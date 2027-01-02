/*
The PROFILE page's insides, shared by its files and no one else (the screen
sees page_profile and Profile_Open, qwl_menu.h):

  qwl_page_profile.c               whose profile, which tab, the header, the page
  qwl_page_profile_overview.c      OVERVIEW: modes, the mode's season, its maps;
                                   the points chart (STATISTICS' too)
  qwl_page_profile_matches.c       MATCHES: the match history
  qwl_page_profile_stats.c         STATISTICS
  qwl_page_profile_mastery.c       MASTERY
  qwl_page_profile_achievements.c  ACHIEVEMENTS
  qwl_page_profile_relics.c        RELICS: the trophy room
  qwl_page_profile_custom.c        CUSTOMIZATION
  (CLIPS is the clips page's Draw_ClipsTab.)

Each tab owns its state and answers for its own regions (_Click), keys,
dropdowns (drawn after the rest, so they lie over it) and live-reload state.
*/
#ifndef QWL_PAGE_PROFILE_H
#define QWL_PAGE_PROFILE_H

#include "qwl_menu.h"

// The points chart's points at most: before the first match, then after each
// of the most matches any list it's drawn from holds.
#define OV_PTS_MAX ((QWL_PROFILE_MATCHES > QWL_SEASON_MATCHES ? QWL_PROFILE_MATCHES : QWL_SEASON_MATCHES) + 1)

// The match history's game types: every type, then each a game can be (the
// site's Matches list: Custom too, the team ladder's for its old games).
#define PROF_HIST_TYPES 6

// regions: one id space for the page, a range per tab
enum {
	HIT_PMATCH0 = QWL_HITS_PROFILE, HIT_PMATCH_LAST = HIT_PMATCH0 + QWL_PROFILE_MATCHES - 1,   // match rows
	HIT_POPP0, HIT_POPP_LAST = HIT_POPP0 + QWL_PROFILE_MATCHES - 1,   // their opponent's name
	HIT_PTWITCH,
	HIT_PEDIT,   // your own: EDIT PROFILE (the website's settings)
	HIT_HMODE, HIT_HMODE_LAST = HIT_HMODE + 2 + QWL_PROFILE_MODES,   // the history's mode filter (box, all + modes, outside)
	HIT_HTYPE, HIT_HTYPE_LAST = HIT_HTYPE + 1 + PROF_HIST_TYPES,     // ...its game type's (box, its options, outside)
	HIT_HRES, HIT_HRES_LAST = HIT_HRES + 4,                          // ...its result's (box, all + won + lost, outside)
	HIT_SMODE, HIT_SMODE_LAST = HIT_SMODE + 2 + QWL_PROFILE_MODES,   // statistics: the mode's dropdown (box, overall + modes, outside)
	HIT_STYPE, HIT_STYPE_LAST = HIT_STYPE + 2 + QWL_GAME_TYPES,      // ...the game type's (box, all + types, outside)
	HIT_POROW0, HIT_POROW_LAST = HIT_POROW0 + QWL_PROFILE_MODES - 1,   // overview: a mode's row
	HIT_POPT0, HIT_POPT_LAST = HIT_POPT0 + OV_PTS_MAX - 1,   // ...a match on its points chart (OVERVIEW's and STATISTICS')
	HIT_POMET, HIT_POMET_LAST = HIT_POMET + 3,                 // ...the maps' metric's (its box, 2 options, outside)
	HIT_PSEASON, HIT_PSEASON_LAST = HIT_PSEASON + 2 + SEASON_OPTS,   // the season's dropdown (its box, [ALL TIME,] its options, outside)
	HIT_ACAT0, HIT_ACAT5 = HIT_ACAT0 + 5,                      // achievements: all, then a rarity
	HIT_AFILT, HIT_AFILT_LAST = HIT_AFILT + 4,                 // ...the filter's dropdown (its box, 3 options, outside)
	HIT_AREP0, HIT_AREP_LAST = HIT_AREP0 + QWL_ACH_MAX - 1     // ...an earned one's MATCH REPORT (by its place in the list)
};
typedef char prof_hits_fit[(int)HIT_AREP_LAST < (int)QWL_HITS_CLIPS ? 1 : -1];   // its ids stay under the next range's

// The profile's modes (qwl_profile_mode_ids) are PLAY's (qwl_modes) first
// ones, in its order (after them PLAY keeps the retired team ladders, for
// their old games); looked up by id, never by place (ProfModeLabel).
typedef char prof_modes_match[QWL_PROFILE_MODES <= QWL_MODES ? 1 : -1];
const char *ProfModeLabel(int i);   // profile mode i as PLAY names it

// A username held (whose profile, an opponent's): as long as the account's.
#define PROF_USER_LEN ((int)sizeof(((qwl_me_t *)0)->username))


// the dropdown open (prof_drop): one at a time across the page
enum {
	PDROP_NONE, PDROP_OV_METRIC, PDROP_SEASON, PDROP_ACH_FILTER, PDROP_STAT_MODE, PDROP_HIST_MODE, PDROP_HIST_TYPE, PDROP_HIST_RES,
	PDROP_STAT_TYPE
};

#define OV_TITLE SECTION_TITLE_H   // a section's title row: the title, its figure or its dropdown
#define OV_DROP  WP(42)      // ...a dropdown's height on it
#define PROF_SEASON_W WP(200)   // the season's dropdown: its width

extern int          prof_drop;     // PDROP_*
extern double       prof_tab_t0;   // the tab's content enters from here (TabIn)
extern qwl_scroll_t prof_scroll;

// The season looked at, OVERVIEW's and STATISTICS' alike: its id, 0 the one on now;
// STATISTICS' may be every season instead (ALL TIME: prof_season_all, prof_season the one on now).
extern int   prof_season;
extern qbool prof_season_all;
extern int   prof_hist_season;   // MATCHES' own: its id, 0 the one on now, QWL_SEASON_ALL the latest of any (where it starts)
void  Draw_ProfSeasonDrop(qwl_rect_t box);   // the tab's season dropdown, every season first where it's offered (drawn last)
// Their standing in it, per mode, and whether it's in (why not, failed).
typedef struct { const qwl_pmode_t *modes; qwl_ladder_state_t state; const char *error; } qwl_seasonp_t;
qwl_seasonp_t Prof_SeasonModes(const qwl_profile_t *P, const char *who);
int   Prof_PlacementGames(void);   // a mode's first this many games of a season are placement (0: not known yet)
// A season's matches (its id, 0 the one on now, QWL_SEASON_ALL the latest of
// any), newest first, and whether they're in (why not, failed).
typedef struct { const qwl_pmatch_t *items; int n; qwl_ladder_state_t state; const char *error; } qwl_seasonm_t;
qwl_seasonm_t Prof_SeasonMatches(const qwl_profile_t *P, const char *who, int season);
// A mode's points over the season (m: its matches, newest first): how much
// they moved, in r (its right edge, v: its line; too few to chart, nothing),
// and the chart in r, its line drawn in so far (reveal); too few, why not
// (not in yet: Draw_Fetch's; only placement games: that its points come
// after). Its matches answer HIT_POPT0 + k.
void  Draw_PointsMoved(qwl_rect_t r, qwl_valign_t v, const qwl_pmatch_t *m, int n, const char *mode);
void  Draw_PointsChart(qwl_rect_t r, const qwl_seasonm_t *M, const char *mode, float reveal);
void  Draw_OvTitle(float x, float y, float w, const char *title);   // a section's title

// OVERVIEW; *drops: where its dropdowns go (the season's, the maps' metric's). Returns its bottom.
typedef struct { qwl_rect_t season, metric; } qwl_ov_drops_t;
float ProfOverview_Draw(float x0, float y0, float w, const qwl_profile_t *P, const char *who, qwl_ov_drops_t *drops, float dt);
void  ProfOverview_Dropdowns(const qwl_ov_drops_t *drops);
qbool ProfOverview_Click(int id, int was_open);
qbool ProfOverview_Key(int key);
void  ProfOverview_Persist(qwl_persist_t *p);

// MATCHES
float ProfMatches_Draw(float x0, float y0, float w, const qwl_profile_t *P, const char *who);   // its height
void  ProfMatches_Dropdowns(float x0, float y0, float w);
qbool ProfMatches_Click(int id, int was_open);
void  ProfMatches_Hover(int id);
void  ProfMatches_Persist(qwl_persist_t *p);

// STATISTICS
float ProfStats_Draw(float x0, float y0, float w, const qwl_profile_t *P, const char *who, float dt);
void  ProfStats_Dropdowns(float x0, float y0);
qbool ProfStats_Click(int id, int was_open);
void  ProfStats_Persist(qwl_persist_t *p);

// MASTERY
float ProfMastery_Draw(float x0, float y0, float w, const char *who);

// ACHIEVEMENTS
float ProfAch_Draw(float x0, float y0, float w, const char *who, float dt);
qbool ProfAch_Click(int id, int was_open);
void  ProfAch_Persist(qwl_persist_t *p);

// RELICS: a room filling the screen
void  Relics_Prefetch(void);
void  Relics_Enter(void);
void  Relics_Draw(const char *who, const char *display);
qbool Relics_Click(int id);
void  Relics_Mouse(const mouse_state_t *ms);

// CUSTOMIZATION: your own profile's tab, a gallery filling the screen; its
// views, on the sub-bar
enum { CU_VIEW_PROFILE, CU_VIEW_HERO, CU_VIEWS };
void  Draw_Customization(const qwl_card_t *wear, float dt);   // wear: the card, the item picked on it
const qwl_item_t *Customization_Preview(void);          // the item picked, tried on the card
void  Customization_Enter(void);
void  Customization_Mouse(const mouse_state_t *ms);     // dragging the warrior turns him
void  Customization_Prefetch(void);                     // the warrior and his helmets, read ahead
qbool Customization_Click(int id);
void  Customization_Persist(qwl_persist_t *p);
const char *Customization_ViewLabel(int i);             // its views, on the sub-bar: PROFILE, HERO (hidden for now: CU_VIEWS_ON)
int   Customization_View(void);
void  Customization_SetView(int v);
float Customization_Stage(qbool here);                  // how much of the ground is his lit stage, easing (once a frame; here: this tab is up)

#endif

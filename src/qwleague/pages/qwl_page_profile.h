/*
The PROFILE page's insides, shared by its files and no one else (the screen
sees page_profile and Profile_Open, qwl_menu.h):

  qwl_page_profile.c               whose profile, which tab, the header, the page
  qwl_page_profile_overview.c      OVERVIEW: modes, the mode's season, its maps
  qwl_page_profile_matches.c       MATCHES: the match history (and the match row
                                   the overview shows too)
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

// regions: one id space for the page, a range per tab
enum {
	HIT_PMATCH0 = QWL_HITS_PROFILE, HIT_PMATCH_LAST = HIT_PMATCH0 + 49,   // match rows
	HIT_POPP0, HIT_POPP_LAST = HIT_POPP0 + 49,                 // their opponent's name
	HIT_PTWITCH,
	HIT_HMODE, HIT_HMODE_LAST = HIT_HMODE + 2 + QWL_PROFILE_MODES,   // the history's mode filter (box, all + modes, outside)
	HIT_SMODE, HIT_SMODE_LAST = HIT_SMODE + 2 + QWL_PROFILE_MODES,   // statistics: the mode's dropdown (box, overall + modes, outside)
	HIT_POROW0, HIT_POROW6 = HIT_POROW0 + 6,                   // overview: a mode's row
	HIT_POMODE, HIT_POMODE_LAST = HIT_POMODE + 1 + QWL_MODES,  // ...the mode's dropdown (its box, options, outside)
	HIT_POMET, HIT_POMET_LAST = HIT_POMET + 3,                 // ...the maps' metric's (its box, 2 options, outside)
	HIT_ACAT0, HIT_ACAT5 = HIT_ACAT0 + 5,                      // achievements: all, then a rarity
	HIT_AFILT, HIT_AFILT_LAST = HIT_AFILT + 4                  // ...the filter's dropdown (its box, 3 options, outside)
};

// the dropdown open (prof_drop): one at a time across the page
enum { PDROP_NONE, PDROP_OV_MODE, PDROP_OV_METRIC, PDROP_ACH_FILTER, PDROP_STAT_MODE, PDROP_HIST_MODE };

#define OV_TITLE SECTION_TITLE_H   // a section's title row: the title, its figure or its dropdown
#define OV_DROP  WP(42)      // ...a dropdown's height on it

extern int          prof_drop;     // PDROP_*
extern double       prof_tab_t0;   // the tab's content enters from here (TabIn)
extern qwl_scroll_t prof_scroll;

const char *ProfileWho(void);                                   // whose profile is up
void  Draw_OvTitle(float x, float y, float w, const char *title);   // a section's title

// OVERVIEW; *mode_box / *metric_box: where its dropdowns go. Returns its bottom.
float ProfOverview_Draw(float x0, float y0, float w, const qwl_profile_t *P, const char *who, qwl_rect_t *mode_box, qwl_rect_t *metric_box, float dt);
void  ProfOverview_Dropdowns(qwl_rect_t mode_box, qwl_rect_t metric_box);
qbool ProfOverview_Click(int id, int was_open);
qbool ProfOverview_Key(int key);
void  ProfOverview_Persist(qwl_persist_t *p);

// MATCHES; a match as a row (the overview's last matches, the history).
void  Draw_MatchRow(qwl_rect_t r, const qwl_pmatch_t *m, int slot, qbool with_mode);
float ProfMatches_Draw(float x0, float y0, float w, const qwl_profile_t *P);   // its height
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

// CUSTOMIZATION: your own profile's tab
float Draw_Customization(float x0, float y0, float w, float dt);   // returns its bottom
void  Draw_CustomizationBar(void);                      // the bar along the foot, after the page
const qwl_item_t *Customization_Preview(void);          // the item picked, tried on in the header
void  Customization_Enter(void);
void  Customization_Prefetch(void);                     // the warrior and his helmets, read ahead
qbool Customization_Click(int id);
void  Customization_Persist(qwl_persist_t *p);

#endif

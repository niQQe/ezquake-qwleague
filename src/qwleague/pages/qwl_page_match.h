/*
The MATCH REPORT page's insides, shared by its files and no one else (the
screen sees page_match and MatchReport_Open, qwl_menu.h):

  qwl_page_match.c       the page: which report, names, teams, the hooks
  qwl_page_match_hero.c  the hero: lineups, the scorebug strip, the awards
  qwl_page_match_maps.c  each map: its head, its MVP, its scoreboard
*/
#ifndef QWL_PAGE_MATCH_H
#define QWL_PAGE_MATCH_H

#include "qwl_menu.h"

// regions: one id space for the page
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
#define MR_BUG_H    WP(86)
#define MR_DOCK_CY  ((PLAY_FOOT + BAR_H + MR_BUG_H) / 2)   // docked: the middle of what shows under the PLAY tab
#define MR_HERO_H   WP(500)

// the page's state (qwl_page_match.c)
extern char       mr_hub[QWL_MR_MAPS][200];
extern qwl_tab_t  mr_return;
extern int mr_row_n;
extern qwl_clip_t mr_watch[QWL_MR_MAPS];
extern const unsigned mr_team_chip[3];
extern const unsigned mr_team_glow[3];

// shared drawing
float Draw_MrName(float x, float y, qwl_text_t t, const char *label, const char *username, float max_w, qbool center);
qbool MrIsMe(const qwl_mr_player_t *p);
int MrName(const char *who);
const char *MrTeamLabel(const qwl_matchrep_t *M, int t);
float Draw_MrAward(float x0, float y, float w, const qwl_matchrep_t *M);
void Draw_MrHero(float x0, float w, const qwl_matchrep_t *M, float pos);
float Draw_MrStrip(float x0, float y, float w, const qwl_matchrep_t *M);
float Draw_MrMap(float x0, float y0, float w, const qwl_matchrep_t *M, int mi, float e);
float Draw_MrTable(float x0, float y0, float w, const qwl_mr_map_t *m, qbool team_mode, const qwl_matchrep_t *M, float e);
float MrMapHeadH(const qwl_matchrep_t *M, const qwl_mr_map_t *m);

#endif

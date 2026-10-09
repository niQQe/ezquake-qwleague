/*
The TOURNAMENTS page's insides, shared by its files and no one else (the
screen sees page_tourn and Tournament_Open, qwl_menu.h):

  qwl_page_tourn.c         the page: list or one tournament, its tabs, state,
                           what they share, clicks and the rest of the hooks
  qwl_page_tourn_banner.c  the banner: the band, the lockup, the hero art
  qwl_page_tourn_list.c    the circuit: the spotlight and every tournament's card
  qwl_page_tourn_event.c   one tournament: its frame (the head, the phase track),
                           STANDINGS, FIXTURES, PLAYOFFS, TEAMS
  qwl_page_tourn_info.c    ...its INFORMATION tab
*/
#ifndef QWL_PAGE_TOURN_H
#define QWL_PAGE_TOURN_H

#include "qwl_menu.h"

// regions: one id space for the page
enum {
	HIT_TO_FEAT = QWL_HITS_TOURN, HIT_TO_STAGE, HIT_TO_FEATSTAND,
	HIT_TO_CARD0, HIT_TO_CARD_LAST = HIT_TO_CARD0 + 23,
	HIT_TO_REGION0, HIT_TO_REGION4 = HIT_TO_REGION0 + 4,
	HIT_TO_DIV0, HIT_TO_DIV3 = HIT_TO_DIV0 + 3,
	HIT_TO_DIVCARD0, HIT_TO_DIVCARD3 = HIT_TO_DIVCARD0 + 3,
	HIT_TO_FIX0, HIT_TO_FIX_LAST = HIT_TO_FIX0 + 127, HIT_TO_NAME0, HIT_TO_NAME_LAST = HIT_TO_NAME0 + 63
};
extern char   tour_card_slug[QWL_TOURN_MAX][64];
extern int    tour_div;
extern int    tour_fix_match[QWL_TFIX_MAX];
extern qbool  tour_has_po;
extern int    tour_list_tab;
extern int    tour_region;
extern const char *tour_regions[5];
extern char   tour_slug[64];
extern double tour_t0;
extern int    tour_tab;

// shared drawing
void Draw_TSideTile(qwl_rect_t r, const qwl_tside_t *s);
float Draw_TourStatus(float x, float y, float h, const char *status);
float TourHeadIn(int i, float step, float dur);
const char *TourRegionName(const char *r);
color_t TourHue(const char *slug, int a);
float TourIn(int i, float step, float dur);
void TourLockup(const char *name, char *l1, char *l2, char *num, size_t n);
int TourName(const char *who);
void Draw_StageEmbers(qwl_rect_t r, int n, float a);
void Draw_TourBand(float top, float h, const char *slug, float e, const char *pic);
float Draw_TourHero(float x0, float y, float w, const qwl_tourn_t *T, int id, float e, qbool big);
float Draw_TourLockup(float x, float y, float w, const char *name, qbool center, float t, float big, const char *slug);
void Draw_TSide(float x, float cy, float maxw, const qwl_tside_t *s, qbool right, qbool won, float px);
float Draw_TourDetail(float x0, float y, float w, float dt);
float Draw_TInfo(float x0, float y, float w, const qwl_tdetail_t *D, const qwl_tfixes_t *F);
float Draw_TourList(float x0, float y, float w, float dt);

#endif

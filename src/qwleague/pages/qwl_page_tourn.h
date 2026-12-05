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
  qwl_page_tourn_play.c    ...playing in it: a fixture's challenge, its
                           lobby joined, YOUR MATCHES
*/
#ifndef QWL_PAGE_TOURN_H
#define QWL_PAGE_TOURN_H

#include "qwl_menu.h"

#define TOUR_TABS    (TOUR_TAB_TEAMS + 1)    // a tournament's tabs (TOUR_TAB_*)
#define TOUR_REGIONS (QWL_CONTINENTS + 1)    // the list's regions: all, then each continent
#define TOUR_NAMES   64                      // pressable player names on screen (TEAMS' rosters)
#define TOUR_CARD_H   WP(104)                // a fixture's card...
#define TOUR_ACTION_H WP(44)                 // ...and the strip along its foot when it offers you something (qwl_page_tourn_play.c)

// regions: one id space for the page (a card a tournament, the last slot the
// spotlight's; a fixture's card; a division's chip and its card)
enum {
	HIT_TO_FEAT = QWL_HITS_TOURN, HIT_TO_STAGE, HIT_TO_FEATSTAND,
	HIT_TO_CARD0, HIT_TO_CARD_LAST = HIT_TO_CARD0 + QWL_TOURN_MAX - 1,
	HIT_TO_REGION0, HIT_TO_REGION_LAST = HIT_TO_REGION0 + TOUR_REGIONS - 1,
	HIT_TO_DIV0, HIT_TO_DIV_LAST = HIT_TO_DIV0 + QWL_TDIV_MAX - 1,
	HIT_TO_DIVCARD0, HIT_TO_DIVCARD_LAST = HIT_TO_DIVCARD0 + QWL_TDIV_MAX - 1,
	HIT_TO_FIX0, HIT_TO_FIX_LAST = HIT_TO_FIX0 + QWL_TFIX_MAX - 1,
	HIT_TO_NAME0, HIT_TO_NAME_LAST = HIT_TO_NAME0 + TOUR_NAMES - 1,
	HIT_TO_ACT0, HIT_TO_ACT_LAST = HIT_TO_ACT0 + QWL_TFIX_MAX - 1,       // a card's strip: its primary button...
	HIT_TO_ACTB0, HIT_TO_ACTB_LAST = HIT_TO_ACTB0 + QWL_TFIX_MAX - 1,    // ...and its other one
	HIT_TO_DLG_OK, HIT_TO_DLG_NO,                                       // a dialog's: sent / closed...
	HIT_TO_DAY_PREV, HIT_TO_DAY_NEXT, HIT_TO_TIME_PREV, HIT_TO_TIME_NEXT,   // ...the kickoff's steppers (Draw_KickoffPicker's order)...
	HIT_TO_REASON,                                                      // ...the reason's field
	HIT_TO_END
};
#define TOUR_FEAT_SLOT QWL_TOURN_MAX   // tour_card_slug's for the featured tournament (the cards' before it)
extern char   tour_card_slug[TOUR_FEAT_SLOT + 1][64];
extern int    tour_div;
extern int    tour_fix_match[QWL_TFIX_MAX];
extern qbool  tour_has_po;
extern int    tour_list_tab;
extern const char *const tour_list_labels[2];   // its views: upcoming & live, completed
extern qwl_tourns_t tour_list;                 // the list's snapshot (QWL_API_Tournaments)
extern int    tour_region;                     // 0 all, else qwl_continents[tour_region - 1]
extern char   tour_slug[64];
extern double tour_t0;
extern int    tour_tab;

// shared drawing
void Draw_TSideTile(qwl_rect_t r, const qwl_tside_t *s);
float Draw_TourStatus(float x, float y, float h, const char *status);
float TourHeadIn(int i, float step, float dur);
const char *TourRegionName(const char *r);
float TourIn(int i, float step, float dur);
int TourName(const char *who);   // a pressable name's region this frame (its profile); -1: none
void Draw_TourBand(float top, float h, const char *slug, float e, const char *pic);
float Draw_TourHero(float x0, float y, float w, const qwl_tourn_t *T, int id, float e, qbool big);
void Draw_TSide(float x, float cy, float maxw, const qwl_tside_t *s, qbool right, qbool won, float px);
float Draw_TourDetail(float x0, float y, float w, float dt);
float Draw_TInfo(float x0, float y, float w, const qwl_tdetail_t *D, const qwl_tfixes_t *F);
float Draw_TourList(float x0, float y, float w, float dt);
// A fixture's card: r TOUR_CARD_H tall, plus TOUR_ACTION_H when it offers you something (its strip).
void Draw_TMatchCard(qwl_rect_t r, const qwl_tfix_t *f, int idx, float e);

// playing in it (qwl_page_tourn_play.c), the web's challengeActionFor: what
// a fixture offers you — your team's to challenge, your challenge waiting,
// one to answer; a match scheduled (anyone's, your team's to call off); its
// lobby to join, or the one you're in.
typedef enum { TA_NONE, TA_START, TA_SENT, TA_RESPOND, TA_SCHEDULED, TA_JOIN, TA_IN } qwl_taction_t;
void          TourPlay_Begin(const qwl_tdetail_t *D);   // each frame, the tournament open's: your entry in it, the lobby you're in
qwl_taction_t TourActionFor(const qwl_tfix_t *f);
void          Draw_TAction(qwl_rect_t r, const qwl_tfix_t *f, int idx);   // a card's strip (r: along its foot); its buttons idx's
float         Draw_TYours(float x0, float y, float w, const qwl_tfixes_t *F);   // YOUR MATCHES (none: nothing, y back)
void          Draw_TPlayModal(float dt);                // its dialogs, over the page
qbool         TourPlay_Click(int id);
qbool         TourPlay_Key(int key, wchar unichar);     // a dialog up has the keys

#endif

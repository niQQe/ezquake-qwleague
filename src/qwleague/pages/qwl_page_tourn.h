/*
The TOURNAMENTS page's insides, shared by its files and no one else (the
screen sees page_tourn and Tournament_Open, qwl_menu.h):

  qwl_page_tourn.c         the page: list or one tournament, its tabs, state,
                           what they share, clicks and the rest of the hooks
  qwl_page_tourn_banner.c  the banner: the band, the lockup, the hero art
  qwl_page_tourn_list.c    the circuit: the spotlight and every tournament's card
  qwl_page_tourn_event.c   one tournament: its frame (the head, the phase track),
                           STANDINGS, PLAYOFFS, STATISTICS, TEAMS
  qwl_page_tourn_rounds.c  ...FIXTURES: the rounds, a row a match
  qwl_page_tourn_info.c    ...its INFORMATION tab
  qwl_page_tourn_play.c    ...playing in it: a fixture's challenge, its
                           lobby joined, YOUR MATCHES
*/
#ifndef QWL_PAGE_TOURN_H
#define QWL_PAGE_TOURN_H

#include "qwl_menu.h"

#define TOUR_TABS    (TOUR_TAB_TEAMS + 1)    // a tournament's tabs (TOUR_TAB_*)
#define TOUR_REGIONS (QWL_CONTINENTS + 1)    // the list's regions: all, then each continent
#define TOUR_NAMES   128                     // pressable player names on screen (TEAMS' rosters)
#define TOUR_PICK_H  WP(44)                  // a row of choices over a tab's content (the divisions): its height...
#define TOUR_PICK_GAP WP(18)                 // ...and what follows it, this far under it
#define TOUR_FIX_H   WP(112)                 // a fixture's row...
#define TOUR_FIX_GAP WP(14)                  // ...and the next one, apart
#define TOUR_ROUNDS_MAX 64                   // a group stage's rounds at most (the API's parser holds them to it)

// regions: one id space for the page (a card a tournament, the last slot the
// spotlight's; a fixture's row; a division's choice and its card)
enum {
	HIT_TO_FEAT = QWL_HITS_TOURN, HIT_TO_STAGE, HIT_TO_FEATSTAND,
	HIT_TO_CARD0, HIT_TO_CARD_LAST = HIT_TO_CARD0 + QWL_TOURN_MAX - 1,
	HIT_TO_REGION0, HIT_TO_REGION_LAST = HIT_TO_REGION0 + TOUR_REGIONS - 1,
	HIT_TO_DIV0, HIT_TO_DIV_LAST = HIT_TO_DIV0 + QWL_TDIV_MAX - 1,
	HIT_TO_DIVCARD0, HIT_TO_DIVCARD_LAST = HIT_TO_DIVCARD0 + QWL_TDIV_MAX - 1,
	HIT_TO_FIX0, HIT_TO_FIX_LAST = HIT_TO_FIX0 + QWL_TFIX_MAX - 1,
	HIT_TO_NAME0, HIT_TO_NAME_LAST = HIT_TO_NAME0 + TOUR_NAMES - 1,
	HIT_TO_WATCH0, HIT_TO_WATCH_LAST = HIT_TO_WATCH0 + QWL_TFIX_MAX - 1,   // a fixture on now: its stream
	HIT_TO_ROUND0, HIT_TO_ROUND_LAST = HIT_TO_ROUND0 + TOUR_ROUNDS_MAX,    // FIXTURES' rounds, by number
	HIT_TO_SDIV0, HIT_TO_SDIV_LAST = HIT_TO_SDIV0 + QWL_TDIV_MAX,          // STATISTICS' divisions: all, then each
	HIT_TO_ACT0, HIT_TO_ACT_LAST = HIT_TO_ACT0 + QWL_TFIX_MAX - 1,       // a fixture's cell: its primary button...
	HIT_TO_ACTB0, HIT_TO_ACTB_LAST = HIT_TO_ACTB0 + QWL_TFIX_MAX - 1,    // ...and its other one
	HIT_TO_DLG_OK, HIT_TO_DLG_NO,                                       // a dialog's: sent / closed...
	HIT_TO_DAY_PREV, HIT_TO_DAY_NEXT, HIT_TO_TIME_PREV, HIT_TO_TIME_NEXT,   // ...the kickoff's steppers (Draw_KickoffPicker's order)...
	HIT_TO_REASON,                                                      // ...the reason's field
	HIT_TO_END
};
#define TOUR_FEAT_SLOT QWL_TOURN_MAX   // tour_card_slug's for the featured tournament (the cards' before it)
extern char   tour_card_slug[TOUR_FEAT_SLOT + 1][64];
extern int    tour_div;
extern int    tour_stat_div;                   // STATISTICS' division: 0 all, else tour_div's + 1
extern int    tour_round;                      // FIXTURES' round picked, 0: the one on now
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
// A side's emblem h tall — a clan's banner, a player's portrait — its left at
// x, centred on cy; its width, drawn or (Draw_TBadgeW) ahead.
float Draw_TBadge(float x, float cy, float h, const qwl_tside_t *s);
float Draw_TBadgeW(float h, const qwl_tside_t *s);
qbool TourSolo(const qwl_tside_t *s);      // the side's a player (1on1), not a clan
// t sized down till str fits `room`, to `least` of its size at most (past
// that the caller's UI_TextFit cuts it): a long clan's name kept whole.
qwl_text_t TourFit(qwl_text_t t, const char *str, float room, float least);
float Draw_TourStatus(float x, float y, float h, const char *status);
float TourHeadIn(int i, float step, float dur);
const char *TourDates(const qwl_tourn_t *T);   // "SEP 13 - NOV 02, 2026", "FROM SEP 13, 2026" with no end set (va's ring)
// What its countdown runs to (its end; before it, signup closing or its
// start) and the words over it; 0: nothing ahead to count to.
double TourCountsTo(const qwl_tourn_t *T, const char **says);
const char *TourRegionName(const char *r);
float TourIn(int i, float step, float dur);
int TourName(const char *who);   // a pressable name's region this frame (its profile); -1: none
void Draw_TourBand(float top, float h, const char *slug, float e, const char *pic);
float Draw_TourHero(float x0, float y, float w, const qwl_tourn_t *T, int id, float e, qbool big);
void Draw_TSide(float x, float cy, float maxw, const qwl_tside_t *s, qbool right, qbool won, float px);
float Draw_TourDetail(float x0, float y, float w, float dt);
float Draw_TInfo(float x0, float y, float w, const qwl_tdetail_t *D, const qwl_tfixes_t *F);
float Draw_TourList(float x0, float y, float w, float dt);

// its fixtures (qwl_page_tourn_rounds.c)
qbool TourPlayed(const qwl_tfix_t *f);     // decided: played out, or forfeited
float Draw_TDivs(float x, float y, const qwl_tdetail_t *D);   // the divisions to pick from (one: nothing); where what follows starts
void  Draw_TFixRow(qwl_rect_t r, const qwl_tfix_t *f, int idx);   // a fixture: r TOUR_FIX_H tall; its regions idx's
float Draw_TFixtures(qwl_rect_t at, const qwl_tdetail_t *D, const qwl_tfixes_t *F, float dt);   // from at.y down, at.w wide; where it ends
qbool TourRounds_Click(int id);

// playing in it (qwl_page_tourn_play.c), the web's challengeActionFor: what
// a fixture offers you — your team's to challenge, your challenge waiting,
// one to answer; a match scheduled (anyone's, your team's to call off); its
// lobby to join, or the one you're in.
typedef enum { TA_NONE, TA_START, TA_SENT, TA_RESPOND, TA_SCHEDULED, TA_JOIN, TA_IN } qwl_taction_t;
void          TourPlay_Begin(const qwl_tdetail_t *D);   // each frame, the tournament open's: your entry in it, the lobby you're in
qwl_taction_t TourActionFor(const qwl_tfix_t *f);
int           TourMySide(const qwl_tfix_t *f);          // your team's side of it: 1 or 2, 0 not yours
qbool         TourMine(const qwl_tside_t *s);           // the side's your team
// What it offers you as the cell at its row's end, its buttons idx's; false: nothing, the cell's left as it was.
qbool         Draw_TActCell(qwl_rect_t cell, const qwl_tfix_t *f, int idx);
float         Draw_TYours(float x0, float y, float w, const qwl_tfixes_t *F);   // YOUR MATCHES (none: nothing, y back)
void          Draw_TPlayModal(float dt);                // its dialogs, over the page
qbool         TourPlay_Click(int id);
qbool         TourPlay_Key(int key, wchar unichar);     // a dialog up has the keys

#endif

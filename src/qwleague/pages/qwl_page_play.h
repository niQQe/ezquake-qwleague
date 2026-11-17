/*
The PLAY page's insides, shared by its files and no one else (the screen
sees page_play):

  qwl_page_play.c       the modes, the queue picked's column, your showcase; the page
  qwl_page_play_dock.c  where you're matched: the bar along the foot (continent, max ping)
  qwl_page_play_maps.c  SEASON MAPS, the modal (the page's overlay)
*/
#ifndef QWL_PAGE_PLAY_H
#define QWL_PAGE_PLAY_H

#include "qwl_match.h"

#define PL_QUEUES     3          // a mode's queues at most: ranked solo, its premade team, Quick Play
#define PL_CONTINENTS 8          // where you're matched: the continents at most
#define SC_GAMES      5          // your showcase: the latest games listed

// regions: one id space for the page
enum {
	HIT_TILE0 = QWL_HITS_PLAY, HIT_TILE_LAST = HIT_TILE0 + MATCH_BASES - 1,   // the modes, across the top
	HIT_CARD0, HIT_CARD_LAST = HIT_CARD0 + PL_QUEUES - 1,                    // the picked mode's queues
	HIT_SV_CONT0, HIT_SV_CONT_LAST = HIT_SV_CONT0 + PL_CONTINENTS - 1,       // where you're matched (the foot's bar): the continents...
	HIT_SV_CAP, HIT_SV_CAP_INFO,                                              // ...your max ping (its slider), why measuring your ping failed
	HIT_PL_CARD,                                                              // your card: your profile...
	HIT_PL_GAME0, HIT_PL_GAME_LAST = HIT_PL_GAME0 + SC_GAMES - 1,             // ...your latest games: their reports
	HIT_PL_MAPS, HIT_PL_LADDER,                                               // the square buttons under the queues: the season's maps, the mode's ladder
	HIT_PM_OUT, HIT_PM_CLOSE,                                                 // SEASON MAPS (the modal): outside it, CLOSE...
	HIT_PM_TAB0, HIT_PM_TAB_LAST = HIT_PM_TAB0 + QWL_POOL_MODES - 1           // ...its queues' tabs
};
typedef char pl_hits_fit[(int)HIT_PM_TAB_LAST < (int)QWL_HITS_LADDER ? 1 : -1];   // its ids stay under the next page's

int   Play_Picked(void);   // the queue picked (the match's state keeps it), MATCH_QUICK off

// Where you're matched: `bar` all along the foot, edge to edge, PL_DOCK_H tall;
// x0, x1: the page's content, what's in it kept to them.
#define PL_DOCK_PAD   11         // this padding round what's in it...
#define PL_DOCK_ROW   34         // ...what's in it this tall
#define PL_DOCK_H     (PL_DOCK_ROW + 2 * PL_DOCK_PAD)   // (the bar: its row and its padding)
void  PlayDock_Draw(qwl_rect_t bar, float x0, float x1, float e, float dt);
qbool PlayDock_Click(int id);
void  PlayDock_Mouse(const mouse_state_t *ms);   // your max ping dragged (set as it's let go)

// SEASON MAPS: opened by the square button under the queues; while it's up
// it has the keys.
void  PlayMaps_Open(void);
void  PlayMaps_Draw(float dt);
qbool PlayMaps_Up(void);
qbool PlayMaps_Key(int key);
qbool PlayMaps_Click(int id);
void  PlayMaps_Prefetch(void);   // its pools there when it opens

#endif

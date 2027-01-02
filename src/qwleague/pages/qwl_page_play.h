/*
The PLAY page's insides, shared by its files and no one else (the screen
sees page_play):

  qwl_page_play.c       the modes, the queue picked's column, your showcase; the page
  qwl_page_play_dock.c  where you're matched: the bar along the foot (continent, max ping)
  qwl_page_play_maps.c  SEASON MAPS, the modal (the page's overlay)
  qwl_page_play_orb.c   THE ORB, 1on1's intro (a modal, the page's overlay too)...
  qwl_page_play_orb_stage.c  ...its stage: the arena the orb's acted out on
  qwl_page_play_custom.c  the custom game: the lobby (PLAY while you're in one), the way into it
  qwl_page_play_series.c  ...the lobby's series card: its maps in order, the pool they're added from
*/
#ifndef QWL_PAGE_PLAY_H
#define QWL_PAGE_PLAY_H

#include "qwl_match.h"

#define PL_QUEUES     2          // a mode's queues at most (ranked solo, Quick Play)...
#define PL_CARDS      (PL_QUEUES + 1)   // ...the cards in its column: them and the custom game's, the column laid out for all
#define PL_CU_HITS    320        // the custom lobby's regions
#define PL_CONTINENTS QWL_CONTINENTS_MAX   // where you're matched: the continents at most
#define SC_GAMES      5          // your showcase: the latest games listed
#define ORB_STEPS     5          // THE ORB's steps (throw, teleport, mid-flight, telefrag, burst)

// regions: one id space for the page
enum {
	HIT_TILE0 = QWL_HITS_PLAY, HIT_TILE_LAST = HIT_TILE0 + MATCH_BASES - 1,   // the modes, across the top
	HIT_CARD0, HIT_CARD_LAST = HIT_CARD0 + PL_QUEUES - 1,                    // the picked mode's queues
	HIT_SV_CONT0, HIT_SV_CONT_LAST = HIT_SV_CONT0 + PL_CONTINENTS - 1,       // where you're matched (the foot's bar): the continents...
	HIT_SV_CAP, HIT_SV_CAP_INFO,                                              // ...your max ping (its slider), why measuring your ping failed
	HIT_SV_SERVERS,                                                           // ...the way to your ping to each server
	HIT_PL_CARD,                                                              // your card: your profile...
	HIT_PL_GAME0, HIT_PL_GAME_LAST = HIT_PL_GAME0 + SC_GAMES - 1,             // ...your latest games: their reports
	HIT_PL_MAPS, HIT_PL_LADDER,                                               // the square buttons under the queues: the season's maps, the mode's ladder
	HIT_PL_CUSTOM,                                                            // the custom game's card, after the queues
	HIT_PM_OUT, HIT_PM_CLOSE,                                                 // SEASON MAPS (the modal): outside it, CLOSE...
	HIT_PM_TAB0, HIT_PM_TAB_LAST = HIT_PM_TAB0 + QWL_POOL_MODES - 1,          // ...its queues' tabs
	HIT_PL_ORB,                                                               // THE ORB under 1on1's queues...
	HIT_PO_OUT, HIT_PO_OK, HIT_PO_NEVER, HIT_PO_KEY,                          // ...the intro: outside it, GOT IT, NEVER AGAIN, ITS KEY...
	HIT_PO_STEP0, HIT_PO_STEP_LAST = HIT_PO_STEP0 + ORB_STEPS - 1,            // ...its steps
	HIT_CU0, HIT_CU_LAST = HIT_CU0 + PL_CU_HITS - 1                          // the custom lobby (qwl_page_play_custom.c numbers them)
};
typedef char pl_hits_fit[(int)HIT_CU_LAST < (int)QWL_HITS_LADDER ? 1 : -1];   // its ids stay under the next page's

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

// THE ORB, 1on1's intro: up by itself once a session when PLAY shows 1on1
// at rest, unless the player said never again, and from its button
// (PlayOrb_Button, HIT_PL_ORB: pressed, PlayOrb_Click opens it); while it's
// up it has the keys, the clicks and the mouse's buttons. PlayOrb_Forget as
// PLAY leaves (shut); PlayOrb_Persist keeps whether it's been up this session
// across a live reload. Main thread.
void  PlayOrb_Draw(float dt);
void  PlayOrb_Button(qwl_rect_t r);
qbool PlayOrb_Up(void);
qbool PlayOrb_Key(int key);
qbool PlayOrb_Click(int id);
void  PlayOrb_Mouse(const mouse_state_t *ms);
void  PlayOrb_Forget(void);
void  PlayOrb_Persist(qwl_persist_t *p);
// ...its stage, in r: the orb acted out on a loop, scene by scene; the step
// (0 .. ORB_STEPS - 1) it's at; a step's scene from its start (out of range:
// the nearest).
void  OrbStage_Draw(qwl_rect_t r);
int   OrbStage_Step(void);
void  OrbStage_Play(int step);

// The custom game: while you're in a lobby (PlayCustom_Up) PLAY is it — its
// draw, clicks (all of the page's) and keys; PlayCustom_Forget as PLAY
// leaves it (what was open in it shut). Its card after a mode's queues
// (HIT_PL_CUSTOM: the page draws it, in the custom game's colour,
// PlayCustom_Tone), pressed (PlayCustom_Enter): a lobby made, set to the
// mode `base` if a lobby takes it (PlayCustom_Takes), or yours shown.
// Main thread.
qbool PlayCustom_Up(void);
void  PlayCustom_Draw(float dt);
qbool PlayCustom_Click(int id);
qbool PlayCustom_Key(int key, wchar unichar);
void  PlayCustom_Forget(void);
color_t PlayCustom_Tone(void);
qbool PlayCustom_Takes(int base);
void  PlayCustom_Enter(int base);

// ---- the lobby's insides, shared by its two files

// its regions, from HIT_CU0
#define CU_MODES 4   // the modes a lobby takes (the server's CUSTOM_MODES)
#define CU_FMTS  2   // ...its series' formats: best of, play all
enum {
	CU_LEAVE, CU_CLOSE, CU_START, CU_ABORT,
	// a player's actions (the captain's)...
	CU_SWAP0, CU_BENCH0 = CU_SWAP0 + QWL_CL_MEMBERS, CU_CAPT0 = CU_BENCH0 + QWL_CL_MEMBERS,
	CU_KICK0 = CU_CAPT0 + QWL_CL_MEMBERS, CU_T1_0 = CU_KICK0 + QWL_CL_MEMBERS, CU_T2_0 = CU_T1_0 + QWL_CL_MEMBERS,
	CU_REVOKE0 = CU_T2_0 + QWL_CL_MEMBERS,   // ...an invite taken back
	// a map: out, earlier, later, its bans (aim); a map to add
	CU_MAPX0 = CU_REVOKE0 + QWL_CL_INVITES, CU_MAPL0 = CU_MAPX0 + QWL_CL_MAPS, CU_MAPR0 = CU_MAPL0 + QWL_CL_MAPS,
	CU_GL0 = CU_MAPR0 + QWL_CL_MAPS, CU_LG0 = CU_GL0 + QWL_CL_MAPS,
	CU_POOL0 = CU_LG0 + QWL_CL_MAPS,
	// the dropdowns (UI_Dropdown's ids): the mode's, the server's, the series'
	CU_MODE = CU_POOL0 + QWL_CL_POOL, CU_MODE_LAST = CU_MODE + CU_MODES + 1,
	CU_SERVER, CU_SERVER_LAST = CU_SERVER + QWL_CL_SERVERS + 1,
	CU_FMT, CU_FMT_LAST = CU_FMT + CU_FMTS + 1,
	CU_ANTILAG, CU_ORB, CU_SEARCH, CU_INVLIST,   // antilag, orb mode, the search, the invite list's ground (its wheel)
	CU_CONFIRM_YES, CU_CONFIRM_NO,       // ABORT ROUND's / CLOSE LOBBY's question: yes, and no (its shade, its cross)
	CU_INV0,                             // an invite
	// a player's slot, a map's card: their own ground (their actions show under the pointer)
	CU_SLOT0 = CU_INV0 + QWL_CL_FOUND, CU_CARD0 = CU_SLOT0 + QWL_CL_MEMBERS,
	CU_HITS = CU_CARD0 + QWL_CL_MAPS
};
typedef char cu_hits_fit[CU_HITS <= PL_CU_HITS ? 1 : -1];

#define CU_PAD      WP(24)    // inside a card
#define CU_RAD      WP(12)    // a slot's, a map's corners

// qwl_page_play_custom.c: whether the captain can change it now (it's
// theirs, no round on); a card's title (SERIES, SETTINGS...: its height);
// whether the pointer is on region `region` or on any of the n ids `also`
// (its own actions: under it, they show). Regions are from HIT_CU0.
qbool PlCu_Mine(const qwl_custom_t *L);
float PlCu_Title(float x, float y, const char *text);
qbool PlCu_On(int region, const int *also, int n);

// qwl_page_play_series.c: the maps as shown (the edit on its way, else the
// server's), how many; the series card's height in w (the pool's fetch
// asked, the captain's), and it drawn in r (its cards gliding at the frame's
// dt); a press of one of its regions (`at`, from HIT_CU0: false, not its);
// the edit dropped (the server's list again: a mode changed, the lobby gone).
int   PlCu_MapCount(const qwl_custom_t *L);
float PlCu_SeriesH(const qwl_custom_t *L, float w);
void  PlCu_SeriesDraw(qwl_rect_t r, const qwl_custom_t *L, float dt);
qbool PlCu_SeriesClick(const qwl_custom_t *L, int at);
void  PlCu_SeriesForget(void);

#endif

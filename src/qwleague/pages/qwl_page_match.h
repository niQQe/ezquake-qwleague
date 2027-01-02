/*
The MATCH REPORT page's insides, shared by its files and no one else (the
screen sees page_match and MatchReport_Open, qwl_menu.h):

  qwl_page_match.c          the page: which report, its tabs, names, the series added up, its replays, the hooks
  qwl_page_match_hero.c     the head: the verdict, the score, its play of the game's button, every tab's
  qwl_page_match_summary.c  SUMMARY: the players and their ranks, the maps
  qwl_page_match_maps.c     MAP BY MAP: each map's card, its top three, its table (the table OVERALL's too)
  qwl_page_match_stats.c    OVERALL: the player of the match, the sides compared, everyone's totals
  qwl_page_match_comments.c COMMENTS: the website's thread on the match, the box to write in
*/
#ifndef QWL_PAGE_MATCH_H
#define QWL_PAGE_MATCH_H

#include "qwl_menu.h"

#define MR_NAMES 128   // pressable names a frame (a best of five 4on4's MAP BY MAP shows ~95)
#define MR_ROWS  64    // scoreboard rows a frame (hover)
#define MC_RX_SLOTS 6  // COMMENTS: a comment's reaction chips (the last its add)...
enum { MC_A_DEL, MC_A_UP, MC_A_DOWN, MC_A_REPLY, MC_A_FOLD, MC_A_RX0, MC_ACTS = MC_A_RX0 + MC_RX_SLOTS };   // ...and its other regions

// regions: one id space for the page
enum {
	HIT_MRNAME0 = QWL_HITS_MATCH, HIT_MRNAME_LAST = HIT_MRNAME0 + MR_NAMES - 1,   // pressable names (MrNameHit)
	HIT_MRROW0, HIT_MRROW_LAST = HIT_MRROW0 + MR_ROWS - 1,                       // scoreboard rows (MrRowHit)
	HIT_MRWATCH0, HIT_MRWATCH_LAST = HIT_MRWATCH0 + QWL_MR_MAPS - 1,             // a map's replay...
	HIT_MRPOTG,                                                                  // the head's PLAY OF THE GAME
	HIT_MRMAP0, HIT_MRMAP_LAST = HIT_MRMAP0 + QWL_MR_MAPS - 1,                   // SUMMARY's maps: to MAP BY MAP
	HIT_MRC_FIELD, HIT_MRC_POST, HIT_MRC_SMILE, HIT_MRC_PICKBACK,               // COMMENTS: field, POST, the smile, outside the picker...
	HIT_MRC_RFIELD, HIT_MRC_RSEND, HIT_MRC_RCANCEL, HIT_MRC_RSMILE,             // ...a reply's box's...
	HIT_MRC_PICK0, HIT_MRC_PICK_LAST = HIT_MRC_PICK0 + QWL_EMOJI - 1,             // ...an emoji in the picker...
	HIT_MRC_ACT0, HIT_MRC_ACT_LAST = HIT_MRC_ACT0 + QWL_COMMENTS_MAX * MC_ACTS - 1,   // ...a comment's (its MC_A_*)
	HIT_MR_END
};
typedef char mr_hits_fit[HIT_MR_END <= QWL_HITS_MATCH + 1000 ? 1 : -1];   // its ids stay in its own thousand

enum { MR_SUMMARY, MR_BYMAP, MR_OVERALL, MR_COMMENTS, MR_TABS };   // its tabs (the top bar's)

// A player's figures: the table's columns (OVERALL's comparison reads them too).
enum { MC_QWLR, MC_EFF, MC_F, MC_D, MC_S, MC_TK, MC_GVN, MC_TKN, MC_EW, MC_YA, MC_RA, MC_MH,
       MC_SG, MC_LG, MC_RLT, MC_RLK, MC_RLD, MC_Q, MC_P, MC_R, MC_COLS };
float       MrStat(const qwl_mr_player_t *p, int c);   // as a number (percentages 0..100)
const char *MrFmt(const qwl_mr_player_t *p, int c);    // as shown

// the page (qwl_page_match.c)
float       MrIn(int i, float step, float dur);   // the open tab's i-th element's entrance
int         MrNameHit(const char *username);      // a pressable name's region this frame; -1: none (no account, or the frame's full)
qbool       MrPotgThere(void);                    // the open report has a play of the game to watch (HIT_MRPOTG)
int         MrRowHit(void);                       // a scoreboard row's region this frame; -1: the frame's full
qbool       MrIsMe(const qwl_mr_player_t *p);
const char *MrWho(const qwl_mr_player_t *p);      // their account's name, else their name in the game
// A side's label, in one buffer each side (till the next call for it); main
// thread. QW text (a clan's tag as typed, its coloured characters kept):
// drawn with Draw_QwText, measured with QwTextWidth.
const char *MrTeamLabel(const qwl_matchrep_t *M, int t);
const char *MrSideLabel(const qwl_matchrep_t *M, int t);   // a team game's team; a duel's player
color_t     MrLight(const qwl_matchrep_t *M, int t, int a);    // a side's colour on dark UI (SideLightOf: its clan's kit, else red / blue)
color_t     MrSwatch(const qwl_matchrep_t *M, int t, int a);   // ...its scoreboard box's (SideSwatchOf)
#define MR_TITLE_H WP(40)   // a section's title (the profile's), over what it heads
float       MrHeading(float x, float y, float w, const char *title, const char *hint);   // ...drawn; where what it heads starts
float       Draw_MrName(float x, float y, qwl_text_t t, const char *label, const char *username, float max_w);
void        MrAddLine(qwl_mr_player_t *o, const qwl_mr_player_t *p);
typedef struct { qwl_mr_map_t all; qwl_mr_player_t side[3]; } qwl_mr_series_t;   // the series added up: everyone, each side
const qwl_mr_series_t *MrSeries(const qwl_matchrep_t *M);
void        Draw_MrShot(qwl_rect_t c, const qwl_matchrep_t *M, const qwl_mr_map_t *m, qbool named);   // a map's shot, its board on it
float       MrShotH(const qwl_matchrep_t *M, const qwl_mr_map_t *m, float w);                      // ...how tall, w wide

float Draw_MrHero(float x0, float w, const qwl_matchrep_t *M, float y);   // qwl_page_match_hero.c
float Draw_MrSummary(float x0, float y, float w, const qwl_matchrep_t *M);   // qwl_page_match_summary.c
float MrMapH(const qwl_matchrep_t *M, int mi);                           // qwl_page_match_maps.c: a map's title, card and table...
float Draw_MrMap(float x0, float y, float w, const qwl_matchrep_t *M, int mi, float e);   // ...drawn; returns its foot
float MrUnplayedH(void);                                                  // ...a map the series never needed: its title and card...
float Draw_MrUnplayed(float x0, float y, float w, const qwl_matchrep_t *M, int k, float e);   // ...drawn (k: its place among them); where it ends
float Draw_MrTable(float x0, float y, float w, const qwl_mr_map_t *m, qbool team_mode, const qwl_matchrep_t *M, float e);   // a table in a box of its own
float Draw_MrStats(float x0, float y, float w, const qwl_matchrep_t *M);    // qwl_page_match_stats.c
float Draw_MrComments(float x0, float y, float w, int match_id);           // qwl_page_match_comments.c: the thread; its foot...
qbool MrComments_Click(int id);                                            // ...a press (false: not theirs; any lets go of its field)...
qbool MrComments_Key(int key, wchar unichar);                              // ...its field's keys while it's held...
void  MrComments_Leave(void);                                              // ...let go (the tab left)
int   MrComments_Count(int match_id);                                      // ...its count (asked for with the report; 0 till it comes)
qbool MrComments_Command(const char *name);                                // ...qwl_mock_comments (false: not its)

#endif

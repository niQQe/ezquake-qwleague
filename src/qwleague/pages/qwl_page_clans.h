/*
QWLeague screen — CLANS' private header: what its files share. The
directory and the page's hooks: qwl_page_clans.c; a clan's page (its band,
its tabs, ROSTER): qwl_page_clan.c; PAST GAMES, SCHEDULED, ACHIEVEMENTS:
qwl_page_clan_games.c; the prac between two clans: qwl_page_clan_prac.c.
*/
#ifndef QWL_PAGE_CLANS_H
#define QWL_PAGE_CLANS_H

#include "qwl_menu.h"

#define CLAN_HITS  40   // the directory's clan cards on screen with regions
#define CLAN_TABS  4    // a clan's tabs (clan_tab_t)
#define CL_CONTENT_W 1500   // the page's content this wide at most (the directory's, a clan's)

typedef enum { CT_ROSTER, CT_SCHEDULED, CT_GAMES, CT_ACHIEVEMENTS } clan_tab_t;

enum {
	HIT_CLAN0 = QWL_HITS_CLANS, HIT_CLAN_LAST = HIT_CLAN0 + CLAN_HITS - 1,      // the directory's clan cards on screen...
	HIT_CSEARCH,                                                                // ...its search
	HIT_CMEMBER0, HIT_CMEMBER_LAST = HIT_CMEMBER0 + QWL_CLAN_MEMBERS - 1,      // a clan's members' cards...
	HIT_CCAPT0, HIT_CCAPT_LAST = HIT_CCAPT0 + QWL_CLAN_MEMBERS - 1,            // ...MAKE CAPTAIN under one (its captain's to run)...
	HIT_CKICK0, HIT_CKICK_LAST = HIT_CKICK0 + QWL_CLAN_MEMBERS - 1,            // ...REMOVE under one
	HIT_CINV_FIELD, HIT_CINV_SEND,                                              // the invite: who, sent...
	HIT_CINVX0, HIT_CINVX_LAST = HIT_CINVX0 + QWL_CLAN_INVITES - 1,            // ...an invite out's CANCEL
	HIT_CLEAVE, HIT_CDISBAND,                                                   // the danger zone
	HIT_CCONFIRM_YES, HIT_CCONFIRM_NO,                                          // the confirm dialog's
	HIT_CGAMES_OFFICIAL, HIT_CGAMES_PRAC, HIT_CGAMES_MORE,                      // PAST GAMES: its two lists, more of one...
	HIT_CGAME0, HIT_CGAME_LAST = HIT_CGAME0 + QWL_CLAN_GAMES - 1,              // ...a game's row (its report)...
	HIT_CFOE0, HIT_CFOE_LAST = HIT_CFOE0 + QWL_CLAN_GAMES - 1,                 // ...its other side (their clan)
	HIT_CNEXT_X0, HIT_CNEXT_X_LAST = HIT_CNEXT_X0 + QWL_CLAN_UPCOMING - 1,     // SCHEDULED: a game's CANCEL...
	HIT_CNFOE0, HIT_CNFOE_LAST = HIT_CNFOE0 + QWL_CLAN_UPCOMING - 1,           // ...its other side
	HIT_CPRAC_GO, HIT_CPRAC_NO, HIT_CPRAC_JOIN, HIT_CPRAC_CANCEL,             // the prac: challenge / accept; no / withdraw; join; off
	HIT_CDLG_OK, HIT_CDLG_NO, HIT_CREASON,                                      // its dialogs: sent / closed; a call-off's reason...
	HIT_CBEST3, HIT_CBEST5, HIT_CFIXED, HIT_CCLINCH,                            // ...a challenge's length, all maps or to a clinch...
	HIT_CREGION0, HIT_CREGION_LAST = HIT_CREGION0 + QWL_CONTINENTS - 1,        // ...its continent...
	HIT_CKO_DAY_PREV, HIT_CKO_DAY_NEXT, HIT_CKO_TIME_PREV, HIT_CKO_TIME_NEXT,   // ...its kickoff (Draw_KickoffPicker's order)...
	HIT_CPRESET0, HIT_CPRESET_LAST = HIT_CPRESET0 + QWL_PRAC_PRESETS - 1,      // ...a season's pool, taken whole...
	HIT_CMAP0, HIT_CMAP_LAST = HIT_CMAP0 + QWL_PRAC_MAPS - 1,                  // ...a map, in or out
	HIT_CLANS_END
};
typedef char clans_hits_fit[HIT_CLANS_END <= QWL_HITS_CLANS + 1000 ? 1 : -1];

// An element's entrance, `at` seconds into the view's clock `t` (ViewClock), over `dur`: quint out.
static inline float Cl_In(float t, float at, float dur) { return EaseOutQuint(Clamp01((t - at) / dur)); }
// A clan's lineup: four a side in 4on4, two in 2on2.
static inline int ClanLineup(const qwl_clan_t *c) { return strcmp(c->mode, "2on2") ? 4 : 2; }

// The page's scroll (qwl_page_clans.c): the directory's and a clan's.
qwl_scroll_t *Clans_Scroll(void);

// A clan's page (qwl_page_clan.c): opened at a clan (from its card, or its
// name on a game's row: what's known of it till its detail lands), shown,
// left for the directory; drawn, its clicks, keys (false: not its), the
// pointer's word, its state across a live reload; its mode, its ground's
// colour (its shirt); its tabs on the top bar (CLAN_TABS of them). Main thread.
void        Clan_Open(const qwl_clan_t *c);
qbool       Clan_Shown(void);
void        Clan_Close(void);
void        Clan_Draw(float dt);
qbool       Clan_Click(int id);
qbool       Clan_Key(int key, wchar unichar);
void        Clan_Hover(int id);
void        Clan_Persist(qwl_persist_t *p);
const char *Clan_Mode(void);
color_t     Clan_Ground(void);
const char *Clan_TabLabel(int i);
int         Clan_TabNow(void);
void        Clan_TabPick(int i);

// Its other tabs (qwl_page_clan_games.c), across `body` from its top, t
// into the page's clock; each returns its bottom. Main thread.
void  ClanGames_Reset(void);   // a clan opened: OFFICIAL, a page of it
float ClanNext_Draw(qwl_rect_t body, const qwl_clan_t *c, float t);   // SCHEDULED
float ClanGames_Draw(qwl_rect_t body, const qwl_clan_t *c, float t, float dt);   // PAST GAMES
float ClanAch_Draw(qwl_rect_t body, float t);                         // ACHIEVEMENTS
qbool ClanGames_Click(int id);

// The prac between your clan and the one open (qwl_page_clan_prac.c): its
// strip (what it stands at, what you can do: CHALLENGE TO PRAC, ACCEPT ...)
// right-aligned in r, given your clan in its mode (0: none, or this one:
// nothing drawn); its dialogs over the page (a challenge, a call-off's
// reason: SCHEDULED's too, a fixture's or a prac's); their clicks and keys
// (a dialog up has them). Main thread.
void  ClanPrac_Strip(qwl_rect_t r, const qwl_clan_t *c, int my_clan);
void  ClanPrac_AskCancel(const qwl_cnext_t *n);
void  ClanPrac_Modal(void);
qbool ClanPrac_Up(void);
qbool ClanPrac_Click(int id);
qbool ClanPrac_Key(int key, wchar unichar);

#endif

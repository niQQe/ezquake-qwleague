/*
QWLeague screen internals — shared by menu_qwleague.c (entry points, routing,
input) and the page modules (qwl_page_*.c), the shell (qwl_menu_shell.c) and
the common helpers (qwl_menu_common.c). Not for the engine: its interface is
menu_qwleague.h.
*/
#ifndef QWL_MENU_H
#define QWL_MENU_H

#include "quakedef.h"
#include "menu.h"
#include "menu_qwleague.h"
#include "qsound.h"
#include "r_texture.h"
#include "menu_qwleague_font.h"
#include "qwl_api.h"
#include "qwl_picload.h"
#include "qwl_ui.h"
#include "qwl_host.h"
#include "Ctrl_EditBox.h"
#include "settings.h"
#include "settings_page.h"
#include "help.h"
#include "qwl_catalog.h"
#include <ctype.h>

extern int menuwidth, menuheight;

// ---- types and constants
//
// The screen's cvars and console commands live in the exe (qwl_host.c), so
// this code can be reloaded live (qwl_hot.c).

// ---------------------------------------------------------------------------
// palette — frontend/src/app.css

// Colours come from qwl_ui.h (generated from the web app's tokens); these are
// the few the older pages still name directly.
#define C(hex, a) QWL_RGB(hex, a)

#define COL_TIER_DIAMOND  QWL_RGB(QWL_HEX_TIER_DIAMOND, 255)

#define COL_TIER_MASTER   QWL_RGB(QWL_HEX_TIER_MASTER, 255)

// ---------------------------------------------------------------------------
// mock data

// Mirrors GAME_MODES in frontend/src/lib/tokens/modes.ts; art = gfx/qwl/tile-*.png
typedef struct {
	const char *id, *label, *desc, *art;
	int team_size;
	qbool arranged;
	int pts, rank, queued;
} qwl_mode_t;

#define QWL_MODES 7

typedef struct { int rank; const char *name; int pts; int delta; } qwl_mock_lrow_t;

// ---------------------------------------------------------------------------
// state

// TAB_SETTINGS is the cog's page, outside the TAB cycle.
typedef enum { TAB_PLAY, TAB_LADDER, TAB_SHOP, TAB_PROFILE, TAB_HOME, TAB_CLANS, TAB_CLIPS, TAB_SETTINGS, TAB_MATCH, TAB_TOURN, TAB_COUNT } qwl_tab_t;

typedef enum { Q_IDLE, Q_SEARCHING, Q_FOUND, Q_READY, Q_CONNECTING } qwl_qstate_t;

// Players' looks as the screen has met them (ladder rows, rosters, reports):
// a profile opens dressed in these while its own data is on the way, never
// in the defaults first.
#define SEEDS 128

typedef struct { char name[40], avatar[32], cover[32], frame[32]; } qwl_seed_t;

// Mock queue pacing (seconds)
#define MOCK_SEARCH_SECS   8.0

#define MOCK_READY_SECS   30.0

#define MOCK_OPP_WAIT      2.5

#define MOCK_CONNECT_SECS  3.0

// ---------------------------------------------------------------------------
// hit ids (qwl_ui regions)

typedef enum {
	HIT_NONE = 0,
	HIT_TAB0, HIT_TAB1, HIT_TAB2, HIT_TAB3, HIT_TAB4, HIT_TAB5, HIT_TAB6, HIT_TAB7, HIT_TAB8, HIT_TAB9,
	HIT_PROMO0, HIT_PROMO1, HIT_PROMO2, HIT_PROMO3, HIT_PROMO4, HIT_PROMO5,
	HIT_CTA_SHOP, HIT_CTA_PLAY, HIT_SHOP_ALL,
	HIT_SHOPTILE0, HIT_SHOPTILE1, HIT_SHOPTILE2, HIT_SHOPTILE3,
	HIT_UPC_ALL, HIT_UPC_T0, HIT_UPC_T1, HIT_UPC_M0, HIT_UPC_M1, HIT_UPC_M2, HIT_UPC_M3, HIT_UPC_M4, HIT_UPC_M5, HIT_UPC_M6,
	HIT_MODE0, HIT_MODE1, HIT_MODE2, HIT_MODE3, HIT_MODE4, HIT_MODE5, // grid slots
	HIT_PRIMARY,       // find match / cancel / ready
	HIT_SOLO, HIT_PREMADE, HIT_MAPS, HIT_SERVER,
	HIT_BELL, HIT_FRIENDS, HIT_SETTINGS, HIT_HOME,
	HIT_LOGIN_GOOGLE, HIT_LOGIN_DISCORD, HIT_LOGIN_EMAIL, HIT_LOGIN_PASS,
	HIT_LOGIN_SUBMIT, HIT_LOGIN_CANCEL,
	HIT_LOGOUT,        // profile page
	HIT_LMODE0, HIT_LMODE6 = HIT_LMODE0 + 6,   // ladder mode tabs
	HIT_LROW0, HIT_LROW_LAST = HIT_LROW0 + 23, // ladder rows on screen
	HIT_LPOD0, HIT_LPOD1, HIT_LPOD2, HIT_LSTATS, HIT_LPLAY,
	HIT_PMODE0, HIT_PMODE6 = HIT_PMODE0 + 6,     // profile mode chips
	HIT_PTAB0, HIT_PTAB6 = HIT_PTAB0 + 6,       // profile section tabs
	HIT_PMATCH0, HIT_PMATCH_LAST = HIT_PMATCH0 + 49, // match rows
	HIT_POPP0, HIT_POPP_LAST = HIT_POPP0 + 49,       // their opponent's name
	HIT_PCUSTOM, HIT_PALL, HIT_PSEEALL, HIT_PSTATS, HIT_PBACK,
	HIT_SMODE0, HIT_SMODE7 = HIT_SMODE0 + 7,          // statistics: overall + modes
	HIT_STAB0, HIT_STAB6 = HIT_STAB0 + 6,          // settings categories
	HIT_SROW0, HIT_SROW_LAST = HIT_SROW0 + 47,     // settings rows on screen
	HIT_SDEC0, HIT_SDEC_LAST = HIT_SDEC0 + 47,     // their "previous" arrows
	HIT_SINC0, HIT_SINC_LAST = HIT_SINC0 + 47,     // "next" arrows, switches, RUN
	HIT_SSLIDE0, HIT_SSLIDE_LAST = HIT_SSLIDE0 + 47, // slider tracks
	HIT_SADV, HIT_SBACK, HIT_SRESET,
	HIT_SHTAB0, HIT_SHTAB4 = HIT_SHTAB0 + 4,          // shop categories
	HIT_SHITEM0, HIT_SHITEM_LAST = HIT_SHITEM0 + 119, // shop tiles on screen
	HIT_SHBUY, HIT_SHEQUIP, HIT_SHRUNES, HIT_SHHIDE,
	HIT_RESUME, HIT_DISCONNECT,   // footer, while in a game
	HIT_CLAN0, HIT_CLAN_LAST = HIT_CLAN0 + 39,          // clan cards on screen
	HIT_CMODE0, HIT_CMODE1, HIT_CMINE, HIT_CBACK,
	HIT_CREGION0, HIT_CREGION_LAST = HIT_CREGION0 + 16,
	HIT_CTAB0, HIT_CTAB4 = HIT_CTAB0 + 4,
	HIT_CMEMBER0, HIT_CMEMBER_LAST = HIT_CMEMBER0 + 11,
	HIT_CLIP0, HIT_CLIP_LAST = HIT_CLIP0 + 23,          // clip cards (play)
	HIT_CLIPOWN0, HIT_CLIPOWN_LAST = HIT_CLIPOWN0 + 23, // ... who cut it
	HIT_CLIPPOV0, HIT_CLIPPOV_LAST = HIT_CLIPPOV0 + 23, // ... whose eyes
	HIT_CLPLAY, HIT_CLSORT0, HIT_CLSORT2 = HIT_CLSORT0 + 2,
	HIT_CLMODE0, HIT_CLMODE7 = HIT_CLMODE0 + 7, HIT_CLFIND,
	HIT_CLIPCANCEL, HIT_MODAL,
	HIT_MRNAME0, HIT_MRNAME_LAST = HIT_MRNAME0 + 63,   // match report: pressable names
	HIT_MRROW0, HIT_MRROW_LAST = HIT_MRROW0 + 63,
	HIT_MRWATCH0, HIT_MRWATCH4 = HIT_MRWATCH0 + 4, HIT_MRHUB0, HIT_MRHUB4 = HIT_MRHUB0 + 4,
	HIT_MRBACK, HIT_MRWEB,
	HIT_RP_TRACK, HIT_RP_BACK, HIT_RP_PLAY, HIT_RP_FWD, HIT_RP_POV, HIT_RP_PREV, HIT_RP_NEXT,   // replay controls
	HIT_RP_PLAYER0, HIT_RP_PLAYER_LAST = HIT_RP_PLAYER0 + 31,
	HIT_RP_SPEED0, HIT_RP_SPEED4 = HIT_RP_SPEED0 + 4, HIT_RP_AGAIN, HIT_RP_LEAVE, HIT_RP_HIDE, HIT_RP_SHOW,
	HIT_TO_FEAT, HIT_TO_STAGE, HIT_TO_FEATSTAND, HIT_TO_CARD0, HIT_TO_CARD_LAST = HIT_TO_CARD0 + 23,   // tournaments
	HIT_TO_LTAB0, HIT_TO_LTAB1, HIT_TO_REGION0, HIT_TO_REGION4 = HIT_TO_REGION0 + 4,
	HIT_TO_TAB0, HIT_TO_TAB4 = HIT_TO_TAB0 + 4, HIT_TO_DIV0, HIT_TO_DIV3 = HIT_TO_DIV0 + 3,
	HIT_TO_DIVCARD0, HIT_TO_DIVCARD3 = HIT_TO_DIVCARD0 + 3,
	HIT_TO_FIX0, HIT_TO_FIX_LAST = HIT_TO_FIX0 + 127, HIT_TO_NAME0, HIT_TO_NAME_LAST = HIT_TO_NAME0 + 63, HIT_TO_CRUMB,
	HIT_MAX
} qwl_hit_t;

// ---------------------------------------------------------------------------
// legacy draw API — the old call shapes (y = charset cell top, x/y/w/h args)
// on top of qwl_ui, for the screens not yet rebuilt on the framework:
// sign-in, ladder, shop, profile. New code uses UI_* directly.

#define hover (qwl_ui.hover)

// ---------------------------------------------------------------------------
// drawing — PLAY (frontend /play)

typedef enum { TIER_BRONZE, TIER_SILVER, TIER_GOLD, TIER_PLATINUM, TIER_DIAMOND, TIER_MASTER, TIER_GRANDMASTER } qwl_tier_t;

// colours as hex: RGBA_TO_COLOR is not a constant expression under gnu89.
// Challenger ("Eternal") is backend-assigned, never reached by elo here.
typedef struct { qwl_tier_t t; int min; const char *name, *label; unsigned hex; } qwl_tier_def_t;

// ---------------------------------------------------------------------------
// tier badge + aura — the web's RankBadgeAura (frontend/src/lib/fx/rankAura.ts)
// for Diamond and up: a breathing hollow halo, a slow ray fan, a sheen sweeping
// inside the medallion, rim glints and rising motes. Every aura tier has every
// part; they differ only in how loud each one is (LOOKS, same numbers as web).

typedef struct { const char *tier; int motes; float sheen_gap, sheen_alpha, rays, bloom, glint_gap; } qwl_look_t;

// ---------------------------------------------------------------------------
// shell — backdrop, top bar with PLAY at its centre, footer hints
// (built on qwl_ui: rects for layout, widgets for anything interactive)

// Top bar geometry (canvas units) — shared with the baked art, see
// tools/qwl_assets.py "top bar".
#define TB_Y      4                       // black strip above the band

#define TB_H      52                      // band height

#define BAR_H     (TB_Y + TB_H)           // where page content may start

// ---------------------------------------------------------------------------
// drawing — HOME: the start page. A promo carousel for the shop: per slide a
// full-screen backdrop, the QWLeague wordmark, a tag, headline, blurb, price
// and two calls to action on the left, the featured art on the right; one row
// of promo cards along the bottom picks the slide (and slides advance on
// their own). Art is baked by tools/qwl_assets.py "landing page".

typedef enum { FEAT_ANIM, FEAT_PIC, FEAT_LADDER, FEAT_TOURNEY } qwl_feat_kind_t;

typedef enum { CTA_SHOP, CTA_LADDER, CTA_SITE } qwl_cta_t;

typedef struct {
	const char *tag, *headline, *blurb;   // the hero copy
	const char *price;                    // "24,000" or NULL
	const char *feature;                  // gfx/qwl art for the right side (FEAT_ANIM / FEAT_PIC)
	qwl_feat_kind_t kind;
	float fw, fh;                         // feature size (canvas units)
	const char *cta;                      // primary button label
	qwl_cta_t cta_kind;
	const char *cta_path;                 // CTA_SITE: website path
} qwl_promo_t;

#define PG_IN_AT 0.10f

#define SHOP_HITS_MAX  120

// ---------------------------------------------------------------------------
// drawing — PROFILE: a port of the web's /p/<username> (ProfileSidebar,
// ProfileSummary, MatchList). Laid out in the web's own pixels, measured off
// a 1920x1080 capture, and scaled by WP() so it reads at the size the site
// does in a 1080p browser. Like the site, the page scrolls.
//
//   left  (310 wide): ProfileCard, CUSTOMIZE PROFILE, facts, Recent activity
//                     (13-week heatmap), Achievements
//   right (986 wide): section tabs + region / season pickers, mode chips, the
//                     season box (tier, record, QWLR gauge), Recent performance
//                     (avg skill, points-trend chart, six tiles), Last matches

#define WP(v)        ((v) * 0.855f)   // web px -> canvas units (1080p browser = default canvas)

#define PROF_W       1328             // content width, web px

#define PROF_RX      342              // right column x

#define PROF_RW      986              // right column width

#define PROF_RECENT  30               // ProfileSummary RECENT_N

#define PROF_HIST    8

typedef struct { qwl_tab_t tab; char user[40]; int ptab; } qwl_prof_back_t;

// ---------------------------------------------------------------------------
// clips: the card (profile CLIPS tab, the Clips page), the replay hand-off
//
// A clip is a cut of a match demo. Pressing one plays it here, in the engine
// (qwl_clip.c): the demo is fetched, the replay jumps to the cut and watches
// through the POV player's eyes, and the screen comes back at its end.

#define CLIP_HITS 24

// ---------------------------------------------------------------------------
// drawing — MATCH REPORT (frontend /matchreport/<id>)
//
// A banner over the map with the series score between the two sides (their
// portraits, points moved, the winner marked), a strip of series figures and
// the player of the match, then every map: its card (art, score, MVP, watch
// the demo here) and its full scoreboard, leaders starred.

#define MR_NAMES 64

#define CLAN_HITS 40

// ---------------------------------------------------------------------------
// drawing — SETTINGS (the cog): ezQuake's own option pages (menu_options.c —
// Player, Graphics, View, Controls, Misc, System, Config), read live and
// drawn our way: category tabs, a scrolling list of rows with real controls
// (switches, pickers, sliders, key chips, fields), and a help panel for the
// row under the cursor with its variable, default and a reset.

extern cvar_t menu_advanced;   // menu_options.c: show the advanced rows

#define SET_ROWS_MAX 48            // rows on screen with regions

// ---- core (menu_qwleague.c)
extern const char * qwl_tab_name[TAB_COUNT];
extern qwl_tab_t tab;
extern int mode_sel;
extern qbool premade;
extern float mode_anim[QWL_MODES];
extern float hover_anim[QWL_MODES];
extern qwl_qstate_t qstate;
extern double qstamp;
extern qwl_tab_t page_prev;
extern double page_t0;
void Page_Go(qwl_tab_t t);
float PageClock(void);

// ---- common (qwl_menu_common.c)
extern const qwl_mode_t qwl_mock_modes[];
extern const qwl_mock_lrow_t qwl_mock_ladder[];
extern qwl_seed_t seeds[SEEDS];
int Seed_Find(const char *name);
void Seed_Player(const char *name, const char *avatar, const char *cover, const char *frame);
void Region(int id, float x, float y, float w, float h);
void Fill(float x, float y, float w, float h, color_t c);
void HLine(float x, float y, float w, color_t c);
void DrawPic(float x, float y, float w, float h, const char *name, float alpha);
void NineSlice(float x, float y, float w, float h, float r, const char *name, float alpha);
void Text(float x, float y, float px, const char *str, color_t c, text_alignment_t align, float right_x);
float TextWidth(float px, const char *str);
void Display(float x, float y, float px, float track, const char *str, color_t c, text_alignment_t align, float right_x);
float DisplayWidth(float px, float track, const char *str);
const char *FmtDelta(int d);
const char *FmtClock(double secs);
extern const qwl_tier_def_t tiers[];
int TierFor(int elo);
const qwl_look_t *LookFor(const char *tier);
float Hash01(int n);
void Draw_TierBadge(qwl_rect_t r, int ti, qbool aura);
const char *FmtThousands(int n);
int TierByElo(int elo);
float Clamp01(float v);
float EaseInCubic(float t);
float EaseOutQuint(float t);
float EaseInOutCubic(float t);
float HeaderIn(int i, float step, float dur);
float PushAlpha(float a);
void PopAlpha(float old);
float Draw_Flag(float x, float cy, const char *cc);
const char *FmtDate(double when, const char *fmt);
void Draw_PanelTitle(float x, float y, const char *str);
void Draw_PanelLink(float right, float y, const char *str, int id);
color_t QwlrColor(float r);
color_t WinrateColor(int wr);
void Draw_PanelHead(qwl_rect_t r, const char *title, const char *hint);
void Draw_GroupHead(float x, float y, float w, const char *label, color_t c, const char *count);
void Draw_Well(qwl_rect_t r, const char *value, const char *label, color_t c, float vpx);
const char *FmtK(int n);
color_t QwBright(int c, int a);
color_t QwSwatch(int c, int a);
const char *QwPlain(const char *raw);
const char *CountryName(const char *cc);

// ---- shell (qwl_menu_shell.c)
void Draw_Backdrop(void);
void Draw_TopBar(void);
void Draw_FooterHints(void);

// ---- signin (qwl_page_signin.c)
extern CEditBox login_email;
extern CEditBox login_pass;
extern int login_focus;
void Login_Submit(void);
qbool Login_Key(int key, wchar unichar);
void Draw_SignInScreen(void);

// ---- home (qwl_page_home.c)
extern const qwl_promo_t promos[];
extern int promo_sel;
extern double promo_t0;
extern int promo_prev;
void Promo_Select(int i);
void Draw_Home(float dt);

// ---- play (qwl_page_play.c)
void Queue_Set(qwl_qstate_t s);
void Queue_Think(void);
void Queue_Primary(void);
int GridModes(int *out);
void Draw_Play(float dt);

// ---- ladder (qwl_page_ladder.c)
extern int ladder_mode;
extern double ladder_t0;
extern float ladder_scroll_to;
extern int ladder_scroll_max;
extern char lrow_names[24][40];
extern char lpod_names[3][40];
void Ladder_Enter(void);
void Ladder_Mode(int m);
void Draw_Ladder(float dt);

// ---- shop (qwl_page_shop.c)
extern int shop_tab;
extern int shop_sel;
extern qbool shop_hide_owned;
extern qbool shop_confirm;
extern float shop_scroll;
extern float shop_scroll_to;
extern float shop_scroll_max;
extern int shop_hit_item[SHOP_HITS_MAX];
qbool ItemEquipped(const qwl_item_t *it);
void Shop_Tab(int t);
void Shop_Select(int i);
void Draw_Shop(float dt);

// ---- profile (qwl_page_profile.c)
extern int prof_mode;
extern float prof_scroll_to;
extern float prof_scroll_max;
extern int prof_match_ids[QWL_PROFILE_MATCHES];
void Profile_Mode(int m);
extern char prof_user[40];
extern int prof_tab;
extern int stat_mode;
extern double stat_t0;
extern qwl_prof_back_t prof_hist[PROF_HIST];
extern int prof_hist_n;
extern char prof_opp[QWL_PROFILE_MATCHES][40];
void Profile_Tab(int t);
float TabIn(int i, float step, float dur);
void Profile_Show(const char *who, int ptab);
void Profile_Open(const char *name);
void Profile_Back(void);
void Stat_Mode(int m, const qwl_profile_t *P);
const char *ProfileWho(void);
void Draw_Profile(float dt);

// ---- clips (qwl_page_clips.c)
extern qwl_clip_t clip_hit[CLIP_HITS];
const char *ClipModeLabel(const char *id);
float Draw_ClipsTab(float x0, float y0, float w, const char *who, float dt);
extern int clips_sort;
extern int clips_mode;
extern float clips_scroll;
extern float clips_scroll_to;
extern float clips_scroll_max;
void Clips_Filter(int sort, int mode);
void Draw_Clips(float dt);
void Draw_ClipModal(void);

// ---- match (qwl_page_match.c)
extern int mr_id;
extern qwl_tab_t mr_return;
extern float mr_scroll_to;
extern float mr_scroll_max;
extern char mr_names[MR_NAMES][40];
extern qwl_clip_t mr_watch[QWL_MR_MAPS];
extern char mr_hub[QWL_MR_MAPS][200];
void MatchReport_Open(int id);
void MatchReport_Back(void);
void Draw_MatchReport(float dt);

// ---- clans (qwl_page_clans.c)
extern int clan_mode;
extern char clan_region[4];
extern int clan_view;
extern qwl_clan_t clan_open;
extern double clan_list_t0;
extern float clan_scroll;
extern float clan_scroll_to;
extern float clan_scroll_max;
extern int clan_hit[CLAN_HITS];
extern char clan_member_hit[QWL_CLAN_MEMBERS][40];
extern qwl_rect_t clan_hit_tag[CLAN_HITS];
extern qwl_rect_t clan_mine_tag;
extern qwl_clans_t clan_list_cache;
void Clans_Mode(int m);
void Clans_Open(int idx, qwl_rect_t from);
void Clans_Back(void);
qbool ClanHasMe(const qwl_clan_t *c, const char *me);
void Draw_Clans(float dt);

// ---- replay (qwl_page_replay.c)
extern float rp_vis;
extern float rp_last_mx;
extern float rp_last_my;
extern qbool rp_pick;
void Replay_Wake(void);
qbool Replay_Key(int key);
void Draw_Replay(float dt);
void Replay_Activate(int id);

// ---- tourn (qwl_page_tourn.c)
extern int tour_view;
extern char tour_slug[64];
extern int tour_tab;
extern int tour_list_tab;
extern int tour_region;
extern int tour_div;
extern double tour_t0;
extern double tour_tab_t0;
extern float tour_scroll;
extern float tour_scroll_to;
extern float tour_scroll_max;
extern char tour_card_slug[QWL_TOURN_MAX][64];
extern int tour_fix_match[QWL_TFIX_MAX];
extern char tour_names[64][40];
extern int tour_view_prev;
void Tour_Open(const char *slug);
void Tour_Back(void);
void Tour_Tab(int t);
void Draw_Tournaments(float dt);

// ---- settings (qwl_page_settings.c)
extern int set_tab;
extern int set_sel;
extern int set_editing;
extern qwl_tab_t set_return;
extern int set_row_idx[SET_ROWS_MAX];
settings_page *SetPage(int t, const char **name);
void Settings_Tab(int t);
void Settings_Open(void);
void Settings_Close(void);
void Settings_EditCommit(void);
void Settings_Activate(int idx);
qbool QSet_Key(int key, wchar unichar);
void Settings_SliderAt(int slot);
void Draw_Settings(float dt);

#endif

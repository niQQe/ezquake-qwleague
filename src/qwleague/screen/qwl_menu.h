/*
QWLeague screen internals — shared by qwl_screen.c (entry points, routing,
input) and the page modules (qwl_page_*.c), the shell (qwl_menu_shell.c) and
the common helpers (qwl_menu_common.c). Not for the engine: its interface is
qwl_screen.h.
*/
#ifndef QWL_MENU_H
#define QWL_MENU_H

#include "quakedef.h"
#include "menu.h"
#include "qwl_screen.h"
#include "qsound.h"
#include "r_texture.h"
#include "qwl_font.h"
#include "qwl_api.h"
#include "qwl_picload.h"
#include "qwl_stream.h"
#include "qwl_ui.h"
#include "qwl_fx.h"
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

// Mirrors GAME_MODES in frontend/src/lib/tokens/modes.ts.
typedef struct {
	const char *id, *label, *desc;
	int team_size;
	qbool arranged;
	int pts, rank, queued;
} qwl_mode_t;

#define QWL_MODES 7

typedef struct { int rank; const char *name; int pts; int delta; } qwl_mock_lrow_t;

// ---------------------------------------------------------------------------
// state

// TAB_SETTINGS is the cog's page, outside the TAB cycle.
typedef enum { TAB_PLAY, TAB_LADDER, TAB_SHOP, TAB_PROFILE, TAB_HOME, TAB_CLANS, TAB_CLIPS, TAB_SETTINGS, TAB_MATCH, TAB_TOURN, TAB_RECENT, TAB_ACTIVE, TAB_SCHEDULE, TAB_COUNT } qwl_tab_t;

typedef enum { Q_IDLE, Q_SEARCHING, Q_FOUND, Q_READY, Q_CONNECTING, Q_LOBBY, Q_INGAME } qwl_qstate_t;   // ...CONNECTING: entering the lobby; LOBBY: its map vote; INGAME: its server joined

// Players' looks as the screen has met them (ladder rows, rosters, reports):
// a profile opens dressed in these while its own data is on the way, never
// in the defaults first.
#define SEEDS 128

typedef struct { char name[40], avatar[32], cover[32], frame[32]; } qwl_seed_t;

// Mock queue pacing (seconds)
#define MOCK_SEARCH_SECS   8.0

#define MOCK_READY_SECS   30.0

#define MOCK_OPP_WAIT      2.5

#define MOCK_CONNECT_SECS  1.4                  // entering the lobby
#define MOCK_LOBBY_SECS    (LOBBY_VOTE_AT + LOBBY_VOTE_SECS + LOBBY_PICKED_SECS)   // the lobby: its vote, the map picked

// ---------------------------------------------------------------------------
// hit ids (qwl_ui regions)

// The screen's own click ids (top bar, footer, a modal's backdrop). Each page
// numbers its regions from its own base (QWL_HITS_*), in its own file: ids
// never clash and nothing outside a page needs to know them.
enum {
	HIT_NONE = 0,
	HIT_TAB0, HIT_TAB_LAST = HIT_TAB0 + TAB_COUNT - 1,   // HIT_TAB0 + a page: its nav item (PLAY, the avatar)
	HIT_BELL, HIT_SETTINGS, HIT_HOME, HIT_SHRUNES,
	HIT_QUEUE_ACT,                                      // the queue box's button (cancel the search)
	HIT_READY, HIT_READY_BACK,                          // the ready modal's button, and its backdrop (takes every other click)
	HIT_LOBBY_PICK0, HIT_LOBBY_PICK_LAST = HIT_LOBBY_PICK0 + 11,   // the lobby's map vote (qwl_lobby.c): a map's pick...
	HIT_LOBBY_BAN0, HIT_LOBBY_BAN_LAST = HIT_LOBBY_BAN0 + 11,      // ...its ban (QWL_POOL_MAPS of each)...
	HIT_LOBBY_CARD0, HIT_LOBBY_CARD_LAST = HIT_LOBBY_CARD0 + 11,   // ...and the card round them (lit under the pointer)
	HIT_SUBNAV0, HIT_SUBNAV_LAST = HIT_SUBNAV0 + 15,     // the open page's sub-bar tabs
	HIT_TOPNAV0, HIT_TOPNAV_LAST = HIT_TOPNAV0 + 15,     // ...or its tabs in the top bar
	HIT_BACK,                                           // ...and the way back out of it
	HIT_RESUME, HIT_DISCONNECT,                         // footer, while in a game
	HIT_LOGOUT,
	HIT_MODAL                                           // a modal's backdrop: swallows the click
};
enum {
	QWL_HITS_SIGNIN = 1000, QWL_HITS_HOME = 2000, QWL_HITS_PLAY = 3000, QWL_HITS_LADDER = 4000,
	QWL_HITS_SHOP = 5000, QWL_HITS_PROFILE = 6000, QWL_HITS_CLIPS = 7000, QWL_HITS_MATCH = 8000,
	QWL_HITS_CLANS = 9000, QWL_HITS_REPLAY = 10000, QWL_HITS_TOURN = 11000, QWL_HITS_SETTINGS = 12000,
	QWL_HITS_RECENT = 13000, QWL_HITS_ACTIVE = 14000, QWL_HITS_SCHEDULE = 15000,
	QWL_HITS_NOTIFY = 16000, QWL_HITS_CUSTOM = 17000, QWL_HITS_RELICS = 18000
};

// ---- pages
//
// A page is a table of hooks the core (qwl_screen.c) routes to; any may be
// NULL. A page owns its state, its click ids and its keys.
typedef struct qwl_persist_s qwl_persist_t;

// A page's own tabs, declared — the shell draws them and hands a pick back,
// in one of two places (Overwatch's two):
//   subnav  a main section's views (modes, kinds): on the sub-bar under the
//           top bar, the nav staying up. The page lays its content out from
//           SUBNAV_BOTTOM.
//   topnav  a place stepped into (a profile): its tabs take the top bar over,
//           the nav and PLAY giving way to a way back (the page's `back`).
typedef struct {
	const char *(*label)(int i);                // tab i's label, asked for as it's drawn
	int   count;                                // up to 16; label(i) NULL ends them early (tabs that vary)
	int  (*selected)(void);
	void (*pick)(int i);                        // a tab was picked (the page sounds it)
	const char *(*icon)(int i);                 // optional: tab i's glyph (art, white), before its label
} qwl_navtabs_t;

#define SUBNAV_Y      (BAR_H + 12)
#define SUBNAV_H      44
#define SUBNAV_BOTTOM (SUBNAV_Y + SUBNAV_H)     // a page with a sub-bar starts its content under this

typedef struct {
	void  (*draw)(float dt);
	void  (*enter)(void);                       // arriving from another page: start over (first view, at the top)
	qbool (*nav)(void);                         // its nav item was clicked: true = it handled where to go
	qbool (*click)(int id);                     // one of its regions was clicked: true = handled
	qbool (*key)(int key, wchar unichar);       // a key, before the screen's own: true = used
	qwl_scroll_t *scroll;                       // its scrolled view: wheel / arrows / page keys move it
	void  (*hover)(int id);                     // a region under the pointer: fetch what it opens
	void  (*prefetch)(void);                    // its nav item is under the pointer / sign-in: fetch its data, warm its models
	qbool (*command)(const char *name);         // a console command (Cmd_Argv has the args): true = handled
	void  (*mouse)(const mouse_state_t *ms);    // raw pointer events (drags)
	void  (*persist)(qwl_persist_t *p);         // what survives a live reload (PERSIST each)
	const qwl_navtabs_t *subnav;                // its own tabs on the sub-bar, if it has any
	const qwl_navtabs_t *topnav;                // ...or in the top bar, in place of the nav (needs back)
	void  (*back)(void);                        // out of it: the top bar's back, ESC
} qwl_page_t;

extern const qwl_page_t page_home, page_play, page_ladder, page_shop, page_profile, page_clips,
                        page_match, page_clans, page_tourn, page_settings, page_recent, page_active, page_schedule;

// Live-reload state (qwl_hot.c): a signature pass over the names and sizes,
// then the copy — so a changed list starts fresh instead of misreading.
struct qwl_persist_s { unsigned char *buf; size_t cap, n; unsigned sig; int pass; qbool save; };
void Persist_Var(qwl_persist_t *p, const char *name, void *v, size_t size);
#define PERSIST(p, v) Persist_Var((p), #v, &(v), sizeof(v))
// Every variable a page or the screen keeps at file scope is one or the
// other: listed in its persist hook (PERSIST), or marked TRANSIENT — rebuilt
// by drawing (hit tables, caches, entrance clocks, hover weights) or not worth
// keeping across a live reload. qwl_check fails on one that's neither.
#define TRANSIENT

// Widgets that appear on several pages handle their own clicks and hovers.
qbool Clips_Click(int id);          // clip cards, the replay hand-off modal
qbool Clips_ModalKey(int key);      // the hand-off modal owns the keyboard while it's up
void  Clips_Hover(int id);
void  Prefetch_Player(const char *who);   // a name under the pointer: their profile and its art, ahead
void  Draw_ScrollShade(const qwl_scroll_t *s, float x, float w);   // more below: fade the edge out above the footer
qbool Signin_Click(int id);
// Notifications (qwl_notify.c): the bell's side panel and the toasts, over
// every page; the shell draws the bell.
void  Notify_Draw(float dt);
void  Notify_Toggle(void);
qbool Notify_Click(int id);         // open, it takes every click
qbool Notify_Key(int key);          // open, it owns the keyboard
qbool Notify_Command(const char *name);
int   Notify_Unread(void);
void  Signin_Persist(qwl_persist_t *p);
qbool Replay_Mouse(const mouse_state_t *ms);
// The schedule (qwl_page_schedule.c), for HOME's column too.
int   Up_Ahead(qwl_up_t *out, int cap);                  // games to come or on now, soonest first
color_t Up_Bright(const qwl_up_t *m, int side);          // a side's light: its kit, else red / blue
const char *Up_Until(double when);                       // "IN 2H 14M"
const qwl_lives_t *Live_Games(void);                     // the games on now (ACTIVE GAMES), examples and all
// The UI's sounds (sound/qwl/, made by tools/qwl_sounds.py): the pointer
// coming onto something to press, a click (a page change too), a confirm
// (play, buy, join, watch), a cancel or a way back, a notification
// arriving, a page arriving (with the click). UI_Sound plays one.
typedef enum { QWL_SND_HOVER, QWL_SND_TICK, QWL_SND_CONFIRM, QWL_SND_BACK, QWL_SND_NOTIFY, QWL_SND_WHOOSH, QWL_SND_COUNT } qwl_snd_t;
void UI_Sound(qwl_snd_t s);
// Clan banners and countdowns (CLANS, TOURNAMENTS, SCHEDULED GAMES).
enum { QWL_COUNT_STAGE, QWL_COUNT_HEAD, QWL_COUNT_SETS };   // countdowns that roll apart
#define QWL_BANNER_ASPECT (2.0f / 3.0f)   // a banner's width over its height (banner/*)
void  Draw_Banner(qwl_rect_t r, const char *name, const char *tag, int top, int bottom, float glow);   // fitted 2:3 into r
void  Draw_CountTiles(int set, float cx, float y, double when, float tw, float th);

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
#define TB_Y      14                      // the black strip above the band

#define TB_H      56                      // band height

#define BAR_H     (TB_Y + TB_H)           // where page content may start
#define TB_TAB_W    260                   // PLAY tab (tools/qwl_assets.py's TB_TAB_*; its corners a card's)...
#define TB_TAB_OVER 13                    // ...over the band and under it by this
#define TB_TAB_H    (TB_H + 2 * TB_TAB_OVER)
#define TB_TAB_Y    (TB_Y - TB_TAB_OVER)
#define PLAY_FOOT (TB_TAB_Y + TB_TAB_H)   // where the PLAY tab ends: centred content docked under the bar starts here
#define FOOT_H    37                      // the footer strip (key hints, resume)
#define PAGE_BOTTOM (CH - FOOT_H)         // where page content must end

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

#define PG_IN_AT 0.04f   // a page's parts start arriving this long after the cut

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

// ---- core (qwl_screen.c)
extern const char * qwl_tab_name[TAB_COUNT];
extern qwl_tab_t tab;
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
void Display(float x, float y, float px, float track, const char *str, color_t c, text_alignment_t align, float right_x);
float DisplayWidth(float px, float track, const char *str);
const char *FmtDelta(int d);
const char *FmtClock(double secs);
extern const qwl_tier_def_t tiers[];
int TierFor(int elo);
const qwl_look_t *LookFor(const char *tier);
float Hash01(int n);
void Draw_TierBadge(qwl_rect_t r, int ti, qbool aura);
// The warrior: PLAY's hero, his look picked in PROFILE > CUSTOMIZATION. Live
// in 3D, rigged (his .rig, a helmet a part of it on the head bone) and alive —
// breathing, now and then looking round, his eyes on the pointer (`look`,
// the caller's) — foot at (cx, foot), about h tall, in `light`, wearing the
// helmet part `wear`, standing on a polished floor (his reflection under
// him). False when he can't be drawn (yet).
#define QWL_HERO_MODEL "progs/characters/warrior.md3"
qbool Draw_Hero(float cx, float foot, float h, color_t light, qwl_gaze_t *look, const char *wear, float dt, float alpha);
void  Draw_HeroGlow(float cx, float foot, float h, color_t c, float alpha);   // the light he stands in: a pool round him, a brighter one at his feet
const char *Customization_HeroWear(void);   // the helmet part he wears (picked in CUSTOMIZATION)
// Animated hex portrait frames (qwl_frames.c): `r` is the frame's box, the
// portrait drawn inside; `id` the base of the two FX emitter ids it uses.
typedef enum { HFRAME_OVERLOAD, HFRAME_MOLTEN, HFRAME_COUNT } qwl_hexframe_t;
// `hero`, when given, is a cut-out figure (hexhero-<hero>-*) in place of the
// avatar: on black inside the frame, its head over the frame's top.
void Draw_HexFrame(qwl_rect_t r, qwl_hexframe_t style, const char *avatar, const char *hero, int id);
void Draw_FxLab(void);   // qwl_fxlab 1: the frames on show (dev)
color_t Play_Accent(void);   // PLAY's picked mode's colour (its room's facets take it)
qwl_qstate_t Play_QueueState(void);            // PLAY's queue (the box under the PLAY tab): where it stands
double       Play_QueueClock(void);           // ...the time its box shows: waited, or (a match found) left to ready up
int          Play_QueueCount(void);             // ...how many queues you're in (0 idle)
const char  *Play_QueueName(int i);             // ...each one's name ("RANKED 1ON1")
color_t      Play_QueueColor(int i);            // ...and its mode's colour
const char  *Play_FoundGlyph(void);             // the match found: its mode as a glyph ("1V1")...
const char  *Play_FoundSub(void);               // ...what it is ("SOLO  -  BEST OF 3")...
float        Play_ReadyLeft(void);              // ...seconds left to ready up, of...
float        Play_ReadyWindow(void);            // ...the window...
int          Play_FoundPlayers(int *ready);     // ...its players, both sides, and how many are ready
void         Play_DrawFoundArt(qwl_rect_t clip, qwl_rect_t box, float t);   // ...its mode's art, at moment t of its sequence
void         Draw_ReadyModal(void);             // the match found, to ready up for (on every page; qwl_menu_shell.c)
qbool        ReadyModal_Key(int key);           // ...its keys while it's up (ENTER: ready)
int          Play_FoundMode(void);              // the match found's mode (qwl_mock_modes)
const qwl_mm_t *Play_Match(void);              // the server's match, while the lobby's on (NULL: the mock's)
qbool        Play_InGame(void);                 // in the match and on its server now
float        Play_RejoinLeft(void);             // ...off it: seconds left before the map's forfeited (-1: on it)
typedef enum { KTX_NONE, KTX_WARMUP, KTX_COUNTDOWN, KTX_LIVE } qwl_ktx_t;
qwl_ktx_t    Play_GamePhase(int *mins_left, int *ours, int *theirs);   // ...on it: its game as KTX has it (warmup, countdown, live: minutes left, the frags)
#define INTRO_OUT_AT 6.0f   // the way into the game (Lobby_DrawIntro): it goes from here...
#define INTRO_SECS   7.0f   // ...and is gone by this
qbool        Play_GameIntro(float *t);          // the way into the game, while it runs (*t into it: the screen draws only it)
qbool        Play_GameIntroKey(int key);        // ...a key while it runs (skips it)
void         Lobby_DrawIntro(float t);          // ...drawn, t into it (over the game)

// The lobby (qwl_lobby.c), after the ready modal: the map vote, your side and
// theirs either side of it. Drawn by the modal (Draw_ReadyModal) over its
// ground, `t` seconds into Q_LOBBY.
#define LOBBY_VOTE_AT     0.45f   // the vote opens as the lobby's in...
#define LOBBY_VOTE_SECS   25.0f   // ...runs this long (the web's 45: shorter, mock)...
#define LOBBY_PICKED_SECS 30.0f   // ...then the maps drawn, one by one (qwl_lobby.c's Lb_Reveal), this long
void  Lobby_Draw(float t);
qbool Lobby_Click(int id);
void  Lobby_Close(void);   // the queue's over: the next lobby opens fresh
void  Draw_Spinner(float cx, float cy, float r);   // the queue's spinner, r its radius (qwl_menu_shell.c)
void  Draw_Entering(qwl_rect_t band, const char *what, float dx);   // ENTERING ..., the spinner beside it, centred in band
void         Play_QueueAct(void);                // ...its button: cancel the search, ready up, or (in the match) back to it
void         Play_QueueDecline(void);            // ...the match found, declined
void         Play_JoinServer(void);              // ...its server joined, with its token (the lobby, once it's up)
const char *FmtThousands(int n);
int TierByElo(int elo);
float Clamp01(float v);
float EaseInCubic(float t);
float EaseOutQuint(float t);
float EaseOutCubic(float t);
float EaseInOutCubic(float t);
float Stagger(float t, int i, float step, float dur);
float ViewClock(double t0);
float HeaderIn(int i, float step, float dur);
float PushAlpha(float a);
void PopAlpha(float old);
float Draw_Flag(float x, float cy, const char *cc);
const char *FmtDate(double when, const char *fmt);
const char *FmtAgo(double when);
void Draw_PanelTitle(float x, float y, const char *str);
void Draw_PanelLink(float right, float y, const char *str, int id);
color_t QwlrColor(float r);
void  Item_Equip(const qwl_item_t *it);                                        // wear it
qbool Item_Equipped(const qwl_item_t *it);                                     // the signed-in player wears it
void  Draw_ItemArt(qwl_rect_t r, const qwl_item_t *it, float alpha, qbool live);   // a cover, a frame round your portrait, a portrait
#define PANEL_TITLE_H WP(36)   // a panel's title row, above its card
#define PANEL_GAP     WP(8)    // between the title and the card
void Draw_SectionTitle(float x, float y, float w, float h, const char *title, const char *hint);
void Draw_Panel(qwl_rect_t r, const char *title, const char *hint);
color_t RankColor(int rank, color_t rest);
color_t RarityColor(int rarity, int a);
void Draw_GroupHead(float x, float y, float w, const char *label, color_t c, const char *count);
const char *FmtK(int n);
color_t QwBright(int c, int a);
color_t QwSwatch(int c, int a);
color_t QwLight(int c, int a);   // a side's light: QwBright, 16 lifted to a lit grey
const char *QwPlain(const char *raw);
const char *CountryName(const char *cc);

// ---- shell (qwl_menu_shell.c)
void Draw_Backdrop(void);
void Draw_BackdropBand(qwl_rect_t band);
void Draw_BackdropFade(float y0, float y1, float y2);   // the ground over content: solid y0..y1, fading out to y2
void Draw_SubNav(const qwl_navtabs_t *sn);   // the open page's sub-bar, if it declares one
void Draw_TopBar(const qwl_navtabs_t *own);
qbool NavTabs_Shown(const qwl_navtabs_t *tabs);   // a page's tabs show now (it may have none for the view it's on)   // the nav, or a page's own tabs in its place
void Draw_FooterHints(void);
void Draw_QueueBox(void);   // the queue you're in, at the foot of every page

// ---- signin (qwl_page_signin.c)
extern CEditBox login_email;
extern CEditBox login_pass;
qbool Login_Key(int key, wchar unichar);
void Draw_SignInScreen(void);

// ---- home (qwl_page_home.c)
extern const qwl_promo_t promos[];

// ---- play (qwl_page_play.c)
qbool Queue_Think(void);   // every frame: true the moment a match is found

// ---- profile (qwl_page_profile.c)
extern char prof_user[40];
float TabIn(int i, float step, float dur);
void Profile_Open(const char *name);

// ---- clips (qwl_page_clips.c)
const char *ClipModeLabel(const char *id);
float Draw_ClipsTab(float x0, float y0, float w, const char *who, float dt);
void Draw_ClipModal(void);

// ---- match (qwl_page_match.c)
void MatchReport_Open(int id);
enum { TOUR_TAB_INFO, TOUR_TAB_STANDINGS, TOUR_TAB_FIXTURES, TOUR_TAB_PLAYOFFS, TOUR_TAB_TEAMS };
void Tournament_Open(const char *slug, int tab);   // TOURNAMENTS, on one of them

// ---- clans (qwl_page_clans.c)
extern int clan_view;

// ---- replay (qwl_page_replay.c)
extern float rp_vis;
qbool Replay_Key(int key);
void Draw_Replay(float dt);

// ---- settings (qwl_page_settings.c)
void Settings_Open(void);
void Settings_Close(void);

#endif

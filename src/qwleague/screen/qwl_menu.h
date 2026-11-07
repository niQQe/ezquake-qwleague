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

// TAB_SETTINGS is the cog's page, outside the TAB cycle; TAB_SETUP, its
// SET UP MY QUAKE wizard, too.
typedef enum { TAB_PLAY, TAB_LADDER, TAB_SHOP, TAB_PROFILE, TAB_HOME, TAB_CLANS, TAB_CLIPS, TAB_SETTINGS, TAB_MATCH, TAB_TOURN, TAB_RECENT, TAB_ACTIVE, TAB_SCHEDULE, TAB_SETUP, TAB_COUNT } qwl_tab_t;

// Players' looks as the screen has met them (ladder rows, rosters, reports):
// a profile opens dressed in these while its own data is on the way, never
// in the defaults first.
#define SEEDS 128

typedef struct { char name[40], avatar[32], cover[32], frame[32]; } qwl_seed_t;

// ---------------------------------------------------------------------------
// hit ids (qwl_ui regions)

// The screen's own click ids (top bar, footer, a modal's backdrop). Each page
// numbers its regions from its own base (QWL_HITS_*), in its own file: ids
// never clash and nothing outside a page needs to know them.
enum {
	HIT_NONE = 0,
	HIT_TAB0, HIT_TAB_LAST = HIT_TAB0 + TAB_COUNT - 1,   // HIT_TAB0 + a page: its nav item (PLAY, the avatar)
	HIT_BELL, HIT_FRIENDS, HIT_PATCHNOTES, HIT_SETTINGS, HIT_HOME, HIT_SHRUNES,
	HIT_QUEUE_ACT,                                      // the queue box's button (cancel the search)
	HIT_READY,                                          // the ready modal's button
	HIT_MODAL_BACK,                                     // a modal's backdrop (the ready check's, the join's, the splash): takes every click under it
	HIT_LOBBY_PICK0, HIT_LOBBY_PICK_LAST = HIT_LOBBY_PICK0 + QWL_POOL_MAPS - 1,   // the lobby's map vote (qwl_match_lobby.c): a map's pick...
	HIT_LOBBY_BAN0, HIT_LOBBY_BAN_LAST = HIT_LOBBY_BAN0 + QWL_POOL_MAPS - 1,      // ...its ban...
	HIT_LOBBY_CARD0, HIT_LOBBY_CARD_LAST = HIT_LOBBY_CARD0 + QWL_POOL_MAPS - 1,   // ...and the card round them (lit under the pointer)
	HIT_MV_JOIN, HIT_MV_MIC, HIT_MV_EARS,               // the match's voice (qwl_match_voice.c): in / out, your mic, your ears...
	HIT_MV_FACE0, HIT_MV_FACE_LAST = HIT_MV_FACE0 + QWL_MM_PLAYERS - 1,   // ...a teammate's portrait: their volume...
	HIT_MV_VOL, HIT_MV_PMUTE, HIT_MV_SMUTE, HIT_MV_POPUP, HIT_MV_BACK,  // ...its slider, mute, server mute, the panel, outside it
	HIT_SUBNAV0, HIT_SUBNAV_LAST = HIT_SUBNAV0 + 15,     // the open page's sub-bar tabs
	HIT_TOPNAV0, HIT_TOPNAV_LAST = HIT_TOPNAV0 + 15,     // ...or its tabs in the top bar
	HIT_BACK,                                           // ...and the way back out of it
	HIT_RESUME, HIT_DISCONNECT,                         // footer, while in a game
	HIT_LOGOUT,
	HIT_RETRY0, HIT_RETRY_LAST = HIT_RETRY0 + 7,         // TRY AGAIN: a failed fetch's (Draw_Fetch), the offline strip's, the sign-in's (Fetch_RetryId)
	HIT_MODAL                                           // a modal's backdrop: swallows the click
};
enum {
	QWL_HITS_SIGNIN = 1000, QWL_HITS_HOME = 2000, QWL_HITS_PLAY = 3000, QWL_HITS_LADDER = 4000,
	QWL_HITS_SHOP = 5000, QWL_HITS_PROFILE = 6000, QWL_HITS_CLIPS = 7000, QWL_HITS_MATCH = 8000,
	QWL_HITS_CLANS = 9000, QWL_HITS_REPLAY = 10000, QWL_HITS_TOURN = 11000, QWL_HITS_SETTINGS = 12000,
	QWL_HITS_RECENT = 13000, QWL_HITS_ACTIVE = 14000, QWL_HITS_SCHEDULE = 15000,
	QWL_HITS_NOTIFY = 16000, QWL_HITS_CUSTOM = 17000, QWL_HITS_RELICS = 18000, QWL_HITS_VFXLAB = 19000,
	QWL_HITS_FRIENDS = 20000, QWL_HITS_SETUP = 21000, QWL_HITS_VOICE = 22000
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

#define SUBNAV_X      68                       // the sub-bar's left edge: the top bar's HOME block's (a page full width lines up on it)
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
	void  (*leave)(void);                       // left another way (another page; the game, for SETUP): what it holds unsaved lets go
	color_t (*ground)(void);                    // its ground's own colour (qwl_ground.c: PLAY the picked mode's, a clan its kit's); NULL / 0: none, the greys
	float (*stage)(void);                       // how much of its ground is a lit stage, 0..1 (qwl_ground.c: PLAY's, as the warrior arrives); NULL: none
	void  (*overlay)(float dt);                 // over the bars and the queue box (its modal), under the screen's own (the ready check...)
} qwl_page_t;

extern const qwl_page_t page_home, page_play, page_ladder, page_shop, page_profile, page_clips,
                        page_match, page_clans, page_tourn, page_settings, page_recent, page_active, page_schedule, page_setup;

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
qbool Notify_IsOpen(void);         // its panel's open (the bell lit)
void  Notify_Close(void);
void  Notify_FriendRequest(const char *username);   // a toast: someone asks to be your friend
void  Notify_Problem(const char *title, const char *why);   // a toast: something the client tried failed out of sight
// The site's broadcast (an admin's banner): the footer `band` becomes it,
// its words from x to right, while one's up and not dismissed (true: drawn,
// the footer's own hints give way); a new one toasts once. SysMsg_Click: its cross.
qbool Draw_SystemMessage(qwl_rect_t band, float x, float right);
qbool SysMsg_Click(int id);
// Friends (qwl_friends.c): their side panel (who's on, requests to you,
// finding a player), over every page; the shell draws its button.
void  Friends_Draw(float dt);
void  Friends_Toggle(void);
qbool Friends_Click(int id);        // open, it takes every click
qbool Friends_Key(int key, wchar unichar);   // open, it owns the keyboard
qbool Friends_Command(const char *name);
qbool Friends_IsOpen(void);
void  Friends_Close(void);
int   Friends_Online(void);         // how many are on (the button's count)...
int   Friends_Asking(void);         // ...and how many ask to be (its dot)

// A side panel (qwl_menu_common.c), Overwatch's: in from the right edge over
// everything, the window's full height, the rest dimmed behind it; its head
// (a kicker over a title, a line under it, its close) and what it holds
// follow it in. k: how far in (0..1, linear: eased here); its content's
// entrance runs from t0. Returns the body, under the head.
#define SIDE_W          WP(500)
#define SIDE_HEAD_H     WP(104)
#define SIDE_OPEN_S     0.34f   // its slide in: eased in and out, unhurried
#define SIDE_SHUT_S     0.24f   // ...and out, a little quicker
#define SIDE_CONTENT_AT 0.12f   // its content follows the panel in this late, row by row
typedef struct { const char *kicker, *title, *sub; int scrim, panel, close; } qwl_side_t;
qwl_rect_t Draw_SidePanel(float k, double t0, const qwl_side_t *S);
float      SideClock(double t0);                      // the content's clock (Stagger it)
void       Draw_Cross(qwl_rect_t x, int id, float k);   // a cross to close or dismiss with, k how present; lit under the pointer
void  Signin_Persist(qwl_persist_t *p);
qbool Replay_Mouse(const mouse_state_t *ms);
// The schedule (qwl_page_schedule.c), for HOME's column too.
int   Up_Ahead(qwl_up_t *out, int cap);                  // games to come or on now, soonest first
const qwl_upcoming_t *Up_Feed(void);                    // ...the whole schedule as SCHEDULE shows it (its state: whether it's in)
color_t Up_Bright(const qwl_up_t *m, int side);          // a side's light: its kit, else red / blue
const char *Up_Until(double when);                       // "IN 2H 14M"
const qwl_lives_t *Live_Games(void);                     // the games on now (ACTIVE GAMES), examples and all
// The UI's sounds (sound/qwl/, made by tools/qwl_sounds.py): the pointer
// coming onto something to press, a click (a page change too), a confirm
// (play, buy, join, watch), a cancel or a way back, a notification
// arriving, a page arriving (with the click). UI_Sound plays one.
typedef enum { QWL_SND_HOVER, QWL_SND_TICK, QWL_SND_CONFIRM, QWL_SND_BACK, QWL_SND_NOTIFY, QWL_SND_WHOOSH,
               QWL_SND_CLOCK, QWL_SND_RISE,                                                           // the match flow's: the vote's last seconds, the draw's swell...
               QWL_SND_REVEAL, QWL_SND_REVEAL_LAST, QWL_SND_VS, QWL_SND_VS_SIDES,                    // ...a map drawn landing (each over the one before), the last, VS...
               QWL_SND_QUEUE, QWL_SND_VOICE_VOTE, QWL_SND_VOTE_HIT,                                  // ...the search started; the announcer: VOTE FOR YOUR MAPS, a cinematic hit under it
               QWL_SND_READY, QWL_SND_ENTER,                                                          // ...the ready check up (the web's: Quad), ENTERING GAME up after the draw
               QWL_SND_COUNT } qwl_snd_t;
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
// drawing — HOME / SHOP

// The shop's tabs (qwl_page_shop.c), in its order: HOME's boxes open it on one.
typedef enum { SHOP_FEATURED, SHOP_COVERS, SHOP_FRAMES, SHOP_AVATARS, SHOP_LEGACY } qwl_shop_tab_t;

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
extern const qwl_mode_t qwl_modes[];   // the modes (QWL_MODES): ids as the server's, labels, team sizes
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
// the caller's) — foot at (cx, foot), about h tall, turned yaw degrees from
// facing you, in `light`, wearing the parts `wear` (comma separated), standing
// on a polished floor (his reflection under him). False when he can't be
// drawn (yet).
#define QWL_HERO_MODEL "progs/characters/warrior.md3"
qbool Draw_Hero(float cx, float foot, float h, float yaw, color_t light, qwl_gaze_t *look, unsigned seed, const char *wear, float dt, float alpha);
void  Draw_HeroGlow(float cx, float foot, float h, color_t c, float alpha);   // the light he stands in: a pool round him, a brighter one at his feet
const char *Customization_HeroWear(void);   // the parts he wears, comma separated (picked in CUSTOMIZATION)
// Animated hex portrait frames (qwl_frames.c): `r` is the frame's box, the
// portrait drawn inside; `id` the base of the two FX emitter ids it uses.
typedef enum { HFRAME_OVERLOAD, HFRAME_MOLTEN, HFRAME_COUNT } qwl_hexframe_t;
// `hero`, when given, is a cut-out figure (hexhero-<hero>-*) in place of the
// avatar: on black inside the frame, its head over the frame's top.
void Draw_HexFrame(qwl_rect_t r, qwl_hexframe_t style, const char *avatar, const char *hero, int id);
void Draw_FxLab(void);   // qwl_fxlab 1: the frames on show (dev)

#define QWL_SPIN_R 17         // the spinner's radius (the queue's, ENTERING ...'s)
#define QWL_ENTER_SLIDE 23    // ENTERING ... sliding in from this far left
void  Draw_Spinner(float cx, float cy, float r);   // the queue's spinner, r its radius (qwl_menu_shell.c)
void  Draw_Entering(qwl_rect_t band, const char *what, float dx);   // ENTERING ..., the spinner beside it, centred in band (cut to it), dx off its middle
// A fetch that isn't READY, in place of what it would show, centred in r
// (qwl_menu_common.c). On its way (once it's taken a moment: a quick answer
// never flashes it): the spinner and LOADING <what>, and that the server's
// slow once it is. Failed: what couldn't load and why (or that the server
// can't be reached), and TRY AGAIN (Fetch_RetryId). A tall box gets the full
// panel, a short one a line. `what` in caps ("MATCHES"); READY draws nothing.
void  Draw_Fetch(qwl_rect_t r, qwl_ladder_state_t state, const char *what, const char *error);
#define FETCH_PANEL_H WP(340)   // the box a page gives Draw_Fetch where its whole content would be
// A page with nothing to show (fetched, empty), in place of what it would:
// a panel, what's missing big (title, caps), a line on why, and the button
// (id, its label) to the way out of it (qwl_menu_common.c).
void  Draw_EmptyPanel(qwl_rect_t r, const char *title, const char *line, int button, const char *label);
// A mode's living art on a tile's or a panel's right, as PLAY's tile has it
// (the words on its left), cut to clip: t into its sequence (idle: still and grey).
void  Draw_ModeArtRight(int base, qwl_rect_t r, qwl_rect_t clip, float t, qbool idle);
#define EMPTY_PANEL_H WP(260)   // its height
int   Fetch_RetryId(void);   // a TRY AGAIN's own id this frame (each lights alone under the pointer)
void  Fetch_Retry(void);     // TRY AGAIN pressed: what failed is asked for now, the spinner up meanwhile
const char *FmtThousands(int n);
int TierByElo(int elo);
float Clamp01(float v);
float EaseInCubic(float t);
float EaseOutQuint(float t);
float EaseOutCubic(float t);
float EaseOutBack(float u);   // past its end and back: an overshoot that settles
color_t HexMix(unsigned a, unsigned b, float k);   // hex a toward hex b by k, opaque
color_t ColorMix(color_t a, color_t b, float k);   // ...colour a toward colour b
float EaseInOutCubic(float t);
float Stagger(float t, int i, float step, float dur);
float ViewClock(double t0);
float HeaderIn(int i, float step, float dur);
float ArriveIn(float t, float at, float dur);   // an element arriving `at` into clock t, over dur as timed (not QWL_ENTER_PACE's): 0..1, cubic out
float PageMargin(void);             // a page's content this far in from the screen's sides
float PageContentW(float most);     // ...its width between them, `most` at most
float PushAlpha(float a);
void PopAlpha(float old);
float Draw_Flag(float x, float cy, const char *cc);
float Draw_FlagH(float x, float cy, float h, const char *cc);   // ...h tall
const char *FmtDate(double when, const char *fmt);
const char *FmtAgo(double when);
void Draw_PanelTitle(float x, float y, const char *str);
void Draw_PanelLink(float right, float y, const char *str, int id);
// The facets (stage-poly, low-poly): the pattern's place laid from (x, y), w
// wide; its facets lighting in waves in c over it, cut to clip (fade: out to
// the right 1, the left -1, or not 0); and a band of them in r (its top
// strip), alpha strong at one end, fading out to the other (fade), lighting
// in waves when strong enough to show them; the pattern tile wide, repeated
// across r (0: once, as wide as r).
qwl_rect_t FacetArt(float x, float y, float w);
void Draw_FacetWaves(qwl_rect_t clip, qwl_rect_t art, color_t c, int fade);
void Draw_FacetBand(qwl_rect_t r, color_t c, float alpha, int fade, float tile);
color_t QwlrColor(float r);
void  Item_Equip(const qwl_item_t *it);                                        // wear it
qbool Item_Equipped(const qwl_item_t *it);                                     // the signed-in player wears it...
qbool Item_WornBy(const qwl_me_t *me, const qwl_item_t *it);                   // ...as of a snapshot of them (many items a frame: one QWL_API_Me)
void  Draw_ItemArt(qwl_rect_t r, const qwl_item_t *it, float alpha, qbool live);   // a cover, a frame round your portrait, a portrait
#define PANEL_TITLE_H WP(36)   // a panel's title row, above its card
#define PANEL_GAP     WP(8)    // between the title and the card
#define SECTION_TITLE_H WP(42)   // a section's title row (Draw_SectionTitle), over what it heads: the profile's, the shop's
void Draw_SectionTitle(float x, float y, float w, float h, const char *title, const char *hint);
void Draw_SectionTitleTint(float x, float y, float w, float h, const char *title, const char *hint, color_t c);   // ...its title in c
// A day's heading over its matches (the profile's history, RECENT): its weekday and date at x, in
// a row DAY_H tall from y. Returns the cap line the row's figures share (on its right: the caller's).
#define DAY_H WP(54)
float Draw_DayHeading(float x, float y, double when);
// A list's picked row (rows h tall, the list from top, the picked one at below it): the accent
// card, easing from row to row along the list (g: scrolling carries it with the rows, never easing),
// grown with the row (grow_id: its region). Drawn between the rows' grounds and their contents.
void Draw_PickedRow(qwl_glide_t *g, float x, float w, float top, float at, float h, int grow_id, float dt);

// A season picker's options (the ladder's, the profile's), newest first: the
// one on now is the live one (id 0); between seasons, with none on, CURRENT
// leads them. Before the list's in: the one on now alone.
#define SEASON_OPTS 10   // the newest this many at most: what fits under the box
typedef struct {
	int  gen, now;                      // what they were built from: the list's gen, the number of the one on now
	int  n, ids[SEASON_OPTS];           // ...their ids (0: the live one)...
	char labels[SEASON_OPTS][24];       // ...and names
	const char *shown[SEASON_OPTS];     // the names, as a dropdown takes them
	qbool listed;                       // the list is in (else one option: the season on now)
	int  live;                          // the id of the one on now (0: none, or not known yet)
} qwl_season_opts_t;
#define SEASON_OPTS_INIT { -1, -1 }
void Season_Options(qwl_season_opts_t *o, const qwl_season_t *now);   // rebuilt only when what they come from changed
int  Season_Index(const qwl_season_opts_t *o, int id);                 // the option showing season id, -1 none
void Season_Keep(const qwl_season_opts_t *o, int *id);                 // *id back to the live one (0) once the list's in without it
void Draw_Panel(qwl_rect_t r, const char *title, const char *hint);
color_t RankColor(int rank, color_t rest);
unsigned RarityHex(int rarity);   // (0 common .. 4 mythic)
color_t RarityColor(int rarity, int a);
const char *RarityName(int rarity);   // "COMMON" .. "MYTHIC"
const char *RarityTint(int rarity);   // its light from below a tile (a nine-slice)
void Draw_GroupHead(float x, float y, float w, const char *label, color_t c, const char *count);
const char *FmtK(int n);
color_t QwBright(int c, int a);
color_t QwSwatch(int c, int a);
color_t QwLight(int c, int a);   // a side's light: QwBright, 16 lifted to a lit grey
const char *QwPlain(const char *raw);

// ---- a match's sides (qwl_menu_common.c): their light (text, dots, bars) and
// swatch (a scoreboard's frag box) — a clan's kit when the side has one (`kit`:
// its top colour; -1: none, red / blue), 0 for no side
qbool   SideKits(int top1, int top2);          // both sides have a kit, and they differ: wear them
color_t SideLight(int team, int kit, int a);
color_t SideSwatch(int team, int kit, int a);

// ---- the map shot (qwl_menu_common.c): a map's screenshot with its scoreboard
// on it, as the web draws it (RECENT GAMES, the MATCH REPORT)
#define SHOT_ASPECT (16.0f / 9.0f)
#define SHOT_TOP    WP(36)   // its name along the top, the board under it
#define SHOT_ROW    WP(20)   // a line of the board
#define SHOT_LINES  16       // ...the most it has (team indexes: 0..2, as the parsers give them)
typedef struct { const char *who, *username; int frags, team; } qwl_shotline_t;   // a player on the board (`who` raw: the board reads QW names plain)
typedef struct {
	const qwl_shotline_t *lines; int n;   // its players, in any order
	int frags[2], winner;                 // the sides' frags; who won it (0: no one yet)
	qbool sides;                          // a team game: the sides' totals over the players
	const char *side_name[2];             // ...their names (NULL: none)
	color_t swatch[3], light[3];          // each side's (SideSwatch / SideLight, 0: none)
	int (*hit)(const char *username);     // a name's region (its profile), -1: none
} qwl_shotboard_t;
const char *MapShot(const char *map);                                   // its screenshot's art, or the blank one
float Draw_ShadowText(float x, float y, qwl_text_t t, float room, const char *s);   // on art: a dark copy a pixel under; its width
void  Draw_FragBox(qwl_rect_t b, int frags, color_t swatch, float a);  // the scoreboard's swatch, the frags on it
void  Draw_MapShot(qwl_rect_t c, const char *map, const char *name);   // the screenshot darkened for a board; `name` along its top (NULL: none)
float ShotBoardH(const qwl_shotboard_t *b);                             // the board's height
void  Draw_ShotBoard(qwl_rect_t c, const qwl_shotboard_t *b, qbool centred);   // on a map shot: its winner's dot, the board under the name — from the left, or centred

const char *CountryName(const char *cc);

// ---- splash (qwl_splash.c): the start's, over everything till it's gone
float Splash_Cover(qbool *going);   // the frame's: how much of the screen it covers (1 all, 0 gone), going once it's ready; *going: true the frame it starts to go
qbool Splash_Up(void);              // it's still over the screen (asks only)
void  Splash_Draw(float cover);
void  Splash_Persist(qwl_persist_t *p);
qbool Splash_Command(const char *name);   // qwl_splash: it again

// ---- ground (qwl_ground.c): the triangles every page stands on
#define TRI_H 0.8660254f   // an equilateral triangle's height, of its side (the ground's cells, the queue's facets)
void Ground_Update(int scene, color_t hue, float stage);   // once a frame: the page it's under (its tab), its own colour (0: none), how much of it is a lit stage; a change, and it arrives again
void Ground_Draw(qbool over);                    // all of it (Draw_Backdrop); over: laid faded over content, nothing under its cells
void Ground_DrawDim(float k, float t);           // the greys alone, dimmed (under the ready modal as everyone's in), k of it, t into it

// ---- shell (qwl_menu_shell.c)
void Draw_Backdrop(void);
void Backdrop_Hole(qwl_rect_t r);   // no backdrop in r next frame (asked each frame): the game under the screen shows there
void Draw_BackdropBand(qwl_rect_t band);
void Draw_BackdropFade(float y0, float y1, float y2);   // the ground over content: solid y0..y1, fading out to y2
void Draw_SubNav(const qwl_navtabs_t *sn);   // the open page's sub-bar, if it declares one
void Draw_TopBar(const qwl_navtabs_t *own);
qbool NavTabs_Shown(const qwl_navtabs_t *tabs);   // a page's tabs show now (it may have none for the view it's on)   // the nav, or a page's own tabs in its place
void Draw_FooterHints(void);
void  Draw_OfflineStrip(float dt);   // the server can't be reached: says so over the footer, TRY NOW (qwl_menu_shell.c)
void Draw_QueueBox(void);   // the queue you're in, at the foot of every page
qwl_rect_t QueueBox_Rect(void);   // ...as last drawn: a page ends above it (not up: none tall, at PAGE_BOTTOM)
float QueueBox_RestTop(void);   // ...its top at rest, without the voice row: what a page centres against

// ---- signin (qwl_page_signin.c)
extern CEditBox login_email;
extern CEditBox login_pass;
qbool Login_Key(int key, wchar unichar);
void Draw_SignInScreen(void);

// ---- home's news (qwl_page_home_news.c)
void  Draw_NewsCard(float x, float y, float w, float e);   // the newest update under the season's copy, e of it in
void  Draw_NewsReader(float dt);                           // the patch notes over any page, while they're up
qbool News_Click(int id);
qbool News_Key(int key);                                   // the notes up: theirs (ESC, the scroll keys)
qbool News_Command(const char *name);                      // qwl_news [0|1]
void  News_Toggle(void);                                   // the top bar's PATCH NOTES: the notes up over the page (up: down)...
qbool News_IsOpen(void);                                   // ...whether they're up...
int   News_Unread(void);                                   // ...how many updates you haven't read
void  News_Persist(qwl_persist_t *p);

// ---- profile (qwl_page_profile.c)
extern char prof_user[40];
float TabIn(int i, float step, float dur);
void Profile_Open(const char *name);

// ---- ladder (qwl_page_ladder.c)
void Ladder_Open(int mode);   // LADDER, on mode `mode` (an index into qwl_modes)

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
// ...its SET UP MY QUAKE wizard (qwl_page_setup.c)
void Setup_Open(void);
// ...its DEV tab, the VFX Lab (qwl_page_settings_vfxlab.c)
void  VfxLab_Enter(void);
void  VfxLab_Draw(qwl_rect_t page, float dt);
qbool VfxLab_Click(int id);
qbool VfxLab_Key(int key);
void  VfxLab_Persist(qwl_persist_t *p);
// ...its VOICE tab, and the DEV tab's Voice Lab (qwl_page_settings_voicelab.c;
// the two share their clicks, keys and drags)
void  VoiceSettings_Draw(qwl_rect_t page, float dt);
void  VoiceLab_Enter(void);
void  VoiceLab_Draw(qwl_rect_t page, float dt);
qbool VoiceLab_Click(int id);
qbool VoiceLab_Key(int key);
void  VoiceLab_Mouse(const mouse_state_t *ms);

#endif

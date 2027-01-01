/*
QWLeague screen internals — shared by qwl_screen.c (entry points, routing,
input) and the page modules (qwl_page_*.c), the shell (qwl_menu_shell.c), the
match flow (match/) and the shared helpers (qwl_menu_common.c and its
siblings: qwl_anim.c, qwl_fmt.c, qwl_tier.c, qwl_mapshot.c, qwl_fetch.c,
qwl_side.c), sectioned below by the file each part is in. Two parts are
headers of their own, included where they stand: the helpers
(qwl_menu_helpers.h) and what the pages offer each other
(qwl_menu_pages.h); include this, never a part. Not for the engine: its
interface is qwl_screen.h.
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
#include "qwl_voice.h"
#include "Ctrl_EditBox.h"
#include "settings.h"
#include "settings_page.h"
#include "help.h"
#include "qwl_catalog.h"
#include <ctype.h>

// ---- types and constants
//
// The screen's cvars and console commands live in the exe (qwl_host.c), so
// this code can be reloaded live (qwl_hot.c).

// The modes (qwl_menu_common.c's qwl_modes): ids as the server's, labels as
// PLAY's tiles, team sizes; arranged: a premade team's queue; quick_play: it
// has a Quick Play queue too (the server's QUICK_PLAY_MODES).
typedef struct {
	const char *id, *label;
	int team_size;
	qbool arranged, quick_play;
} qwl_mode_t;

#define QWL_MODES 7

// TAB_SETTINGS is the cog's page, outside the TAB cycle; TAB_SETUP, its
// SET UP MY QUAKE wizard, too; and TAB_IMPORT, the import of an old ezQuake.
typedef enum { TAB_PLAY, TAB_LADDER, TAB_SHOP, TAB_PROFILE, TAB_HOME, TAB_CLANS, TAB_CLIPS, TAB_SETTINGS, TAB_MATCH, TAB_TOURN,
               TAB_RECENT, TAB_ACTIVE, TAB_SCHEDULE, TAB_SETUP, TAB_IMPORT, TAB_COUNT } qwl_tab_t;

// ---------------------------------------------------------------------------
// hit ids (qwl_ui regions)

// The screen's own click ids (top bar, footer, a modal's backdrop). Each page
// numbers its regions from its own base (QWL_HITS_*), in its own file: ids
// never clash and nothing outside a page needs to know them.
enum {
	HIT_NONE = 0,
	HIT_TAB0, HIT_TAB_LAST = HIT_TAB0 + TAB_COUNT - 1,   // HIT_TAB0 + a page: its nav item (PLAY, the avatar)
	HIT_BELL, HIT_FRIENDS, HIT_PATCHNOTES, HIT_SETTINGS, HIT_HOME, HIT_SHRUNES,
	HIT_QUIT, HIT_QUIT_YES, HIT_QUIT_NO,                // the top bar's quit; what it asks: QUIT, CANCEL
	HIT_QUEUE_ACT,                                      // the queue box's button (cancel the search)
	HIT_READY,                                          // the ready modal's button
	HIT_DECLINE,                                        // ...and its DECLINE
	HIT_RM_AWAY,                                        // ...and, once you're ready, its BACK TO GAME / MINIMIZE
	HIT_MODAL_BACK,                                     // a modal's backdrop (the ready check's, the join's, the splash): takes every click under it
	HIT_SUBNAV0, HIT_SUBNAV_LAST = HIT_SUBNAV0 + 15,     // the open page's sub-bar tabs
	HIT_TOPNAV0, HIT_TOPNAV_LAST = HIT_TOPNAV0 + 15,     // ...or its tabs in the top bar
	HIT_BACK,                                           // ...and the way back out of it
	HIT_LOGOUT,
	HIT_UPDATE_RESTART, HIT_UPDATE_GO, HIT_UPDATE_QUIT, // the update's RESTART NOW, its lock's UPDATE AND RESTART, a failed one's QUIT
	HIT_RETRY0, HIT_RETRY_LAST = HIT_RETRY0 + 7,         // TRY AGAIN: a failed fetch's (Draw_Fetch), the offline strip's, the sign-in's (Fetch_RetryId)
	HIT_MODAL                                           // a modal's backdrop: swallows the click
};
enum {
	QWL_HITS_SIGNIN = 1000, QWL_HITS_HOME = 2000, QWL_HITS_PLAY = 3000, QWL_HITS_LADDER = 4000,
	QWL_HITS_SHOP = 5000, QWL_HITS_PROFILE = 6000, QWL_HITS_CLIPS = 7000, QWL_HITS_MATCH = 8000,
	QWL_HITS_CLANS = 9000, QWL_HITS_REPLAY = 10000, QWL_HITS_TOURN = 11000, QWL_HITS_SETTINGS = 12000,
	QWL_HITS_RECENT = 13000, QWL_HITS_ACTIVE = 14000, QWL_HITS_SCHEDULE = 15000,
	QWL_HITS_NOTIFY = 16000, QWL_HITS_CUSTOM = 17000, QWL_HITS_RELICS = 18000, QWL_HITS_VFXLAB = 19000,
	QWL_HITS_FRIENDS = 20000, QWL_HITS_SETUP = 21000, QWL_HITS_VOICE = 22000,
	QWL_HITS_FLOW = 23000,  // the matchmaking flow's views (qwl_match_internal.h)
	QWL_HITS_CHAT = 24000,  // a conversation, in the friends panel (qwl_chat.c)
	QWL_HITS_NEWS = 25000,  // the patch notes (qwl_news.c)
	QWL_HITS_HANDOFF = 26000,  // the replay hand-off (qwl_handoff.c)
	QWL_HITS_IMPORT = 27000,   // the import of an old ezQuake (qwl_page_import.c)
	QWL_HITS_STATS = 28000,    // the statistics panel, the ladder's and a tournament's (qwl_page_stats.c)
	QWL_HITS_MATCHSET = 29000  // SET UP YOUR QUAKE's MATCHMAKING (qwl_page_setup_servers.c)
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
	int  (*selected)(void);                     // NULL: the first (a single tab)
	void (*pick)(int i);                        // a tab was picked (the page sounds it); NULL: nothing to pick
	const char *(*icon)(int i);                 // optional: tab i's glyph (art, white), before its label
	int  (*badge)(int i);                       // optional (a topnav's): a count on tab i in a bubble after its label (0: none)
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
	void  (*open)(const char *arg);             // opened at something from elsewhere (Page_Open): what it is, the page's to read
	void  (*leave)(void);                       // left another way (another page; the game, for SETUP): what it holds unsaved lets go
	color_t (*ground)(void);                    // its ground's own colour (qwl_ground.c: PLAY the picked mode's, a clan its kit's); NULL / 0: none, the greys
	float (*stage)(void);                       // how much of its ground is a lit stage, 0..1 (qwl_ground.c: PLAY's, as the warrior arrives); NULL: none
	void  (*overlay)(float dt);                 // over the bars and the queue box (its modal), under the screen's own (the ready check...)
	qbool (*live)(void);                        // something of its own is on now: a live dot after its nav label (asked every frame)
} qwl_page_t;

extern const qwl_page_t page_home, page_play, page_ladder, page_shop, page_profile, page_clips,
                        page_match, page_clans, page_tourn, page_settings, page_recent, page_active, page_schedule, page_setup,
                        page_import;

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
void  Notify_Message(int peer_id, const char *name, const char *text);   // a toast: a friend's message (REPLY opens it)
void  Notify_Problem(const char *title, const char *why);   // a toast: something the client tried failed out of sight
// The site's broadcast (an admin's banner): the footer `band` becomes it,
// its words from x to right, while one's up and not dismissed; a new one
// toasts once. SysMsg_Click: its cross.
void  Draw_SystemMessage(qwl_rect_t band, float x, float right);
qbool SysMsg_Click(int id);
qbool SysMsg_Check(void);   // the broadcast fetched (a new one toasting, as drawing it does); whether one's up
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
void  Friends_Persist(qwl_persist_t *p);   // open or not, where it's scrolled (and the conversation open in it)
void  Friends_OpenChat(int user_id, const char *name);   // the panel, opened on your conversation with them (a message's toast)
// The chat heads: your conversations (but those put away) as their friends'
// portraits down the screen's right, over the page, out while the panel's
// up; each frame, under every overlay and modal. Their clicks are
// Friends_Click's (the panel shut): a head opens its conversation, its cross
// puts it away till their next message.
void  Friends_DrawHeads(float dt);
// What a chat's field takes (a friend's, qwl_chat.c; the lobby's, qwl_match_chat.c): the edit box's most, within the server's cap.
#define QWL_CHAT_INPUT_MAX (MAX_EDITTEXT < QWL_CHAT_LEN ? MAX_EDITTEXT : QWL_CHAT_LEN)
// Direct messages (qwl_chat.c): a conversation, drawn in the friends panel
// in place of its list (qwl_friends.c steps in and out, and draws the
// panel's head round it). Main thread, all of it.
void  Chat_Open(int peer_id, const char *name, const char *avatar);   // avatar: their portrait's id ("" none), cut to fit
void  Chat_Close(void);
qbool Chat_IsOpen(void);
int   Chat_Peer(void);              // whose (0: none)...
const char *Chat_Name(void);        // ...their name as it was opened with
// In the panel's body (t: its content's clock); online: they are (else it
// says what's sent won't arrive); scroll: the panel's, the conversation's
// while it's open.
void  Chat_Draw(qwl_rect_t body, float t, float dt, qbool online, qwl_scroll_t *scroll);
qbool Chat_Click(int id);           // open: its own clicks (false: the panel's)
qbool Chat_Key(int key, wchar unichar);   // open: it has the keyboard
qbool Chat_Command(const char *name);
// Every conversation, the latest first (the API's, fetched: valid till the
// next call).
const qwl_chat_list_t *Chat_List(void);
void  Chat_Persist(qwl_persist_t *p);
// Each frame (shown: the friends panel is up): a toast for a friend's message
// you can't see, a conversation's every few seconds at most.
void  Chat_Watch(qbool shown);
qbool Chat_Has(int peer_id);       // a conversation with them is held (this session's)
int   Chat_Unread(int peer_id);     // theirs you haven't read...
int   Chat_UnreadAll(void);         // ...over every conversation (the friends button's count)
// The schedule (qwl_page_schedule.c), for HOME's column too.
int   Up_Ahead(qwl_up_t *out, int cap);                  // games to come or on now, soonest first
const qwl_upcoming_t *Up_Feed(void);                    // ...the whole schedule as SCHEDULE shows it (its state: whether it's in)
const char *Up_Until(double when);                       // "IN 2H 14M"
const qwl_lives_t *Live_Games(void);                     // the games on now (ACTIVE GAMES), examples and all
// ...the one between these two (clans' names, or its two players'), either
// way round (*swap: its sides run the other way); NULL none is, *swap untouched
const qwl_live_t *Live_GameOf(const char *a, const char *b, qbool *swap);
// The UI's sounds (sound/qwl/, made by tools/qwl_sounds.py): the pointer
// coming onto something to press, a click (a page change too), a confirm
// (play, buy, join, watch), a cancel or a way back, a notification
// arriving, a page arriving (with the click). Then the match flow's: the
// vote's last seconds, the draw's swell; a map drawn landing (each over the
// one before), the last, VS; the search started; the announcer's VOTE FOR
// YOUR MAPS, a cinematic hit under it; the ready check up (the web's: Quad),
// ENTERING GAME up after the draw; VS born of the blast (the way into the
// game), a sub-bass hit under it; the series over: VICTORY's hit, DEFEAT's,
// the sub-bass hit under either (louder); the announcer saying "play of the
// game" as its title comes in (VS's sub-bass under it); a promotion's wind-up
// and its blast (the web's); the splash's riser as its pieces drift in, and
// its slam as they lock; a friend's message (its toast); someone coming
// into your voice channel, someone going; a series' score going up after a
// map (its wind-up and its boom, one take); the announcer counting the last
// three seconds to a game ("three", "two", "one").
// Sound_Play plays one (qwl_menu_common.c); while one of its kind is still
// sounding, that one plays on instead (cut short, it would pop).
typedef enum { QWL_SND_HOVER, QWL_SND_TICK, QWL_SND_CONFIRM, QWL_SND_BACK, QWL_SND_NOTIFY, QWL_SND_WHOOSH,
               QWL_SND_CLOCK, QWL_SND_RISE,
               QWL_SND_REVEAL, QWL_SND_REVEAL_LAST, QWL_SND_VS,
               QWL_SND_QUEUE, QWL_SND_VOICE_VOTE, QWL_SND_VOTE_HIT,
               QWL_SND_READY, QWL_SND_ENTER,
               QWL_SND_INTRO, QWL_SND_VS_BASS,
               QWL_SND_VICTORY, QWL_SND_DEFEAT, QWL_SND_STING_BASS,
               QWL_SND_POTG, QWL_SND_RANKUP_RISE, QWL_SND_RANKUP,
               QWL_SND_SPLASH_RISE, QWL_SND_SPLASH_HIT, QWL_SND_DM,
               QWL_SND_VOICE_JOIN, QWL_SND_VOICE_LEAVE, QWL_SND_SERIES_UP,
               QWL_SND_START_1, QWL_SND_START_2, QWL_SND_START_3,   // (in this order: Sound_CountdownThink counts on it)
               QWL_SND_BRAAM,
               QWL_SND_COUNT } qwl_snd_t;
void Sound_Play(qwl_snd_t s);
void Sound_PlayLayered(qwl_snd_t s);   // ...on a free channel: one of its kind still ringing goes on under it (a run of them, quick)
void Sound_Preload(qwl_snd_t s);       // ...its file loaded now, not as it first plays (a view about to play a run of them)
void Sound_CountdownThink(void);       // every frame: KTX's countdown sounded as KTX says it (its start, its seconds: below)
void Sound_CountdownStart(void);       // a countdown begun (everyone ready): the braam
void Sound_CountdownSecond(int n);     // a countdown's second n: the last three said by the announcer (any other: nothing)
void Sound_Warm(void);                 // every frame: one more kind loaded ahead, till all are (none loads as it first plays)
// The announcer saying map's name (sound/qwl/map/<map>.wav); none for it, or
// not a plain name: which map of the series it is, `no` (1..QWL_MAP_NO_LINES:
// sound/qwl/mapno/map<no>.wav), else silent. ...its line loaded now, not as
// it first plays.
#define QWL_MAP_NO_LINES 9
void Sound_Map(const char *map, int no);
void Sound_MapPreload(const char *map, int no);
// Clan banners and countdowns (CLANS, TOURNAMENTS, SCHEDULED GAMES; qwl_menu_common.c).
enum { QWL_COUNT_STAGE, QWL_COUNT_HEAD, QWL_COUNT_SETS };   // countdowns that roll apart
#define QWL_BANNER_ASPECT (2.0f / 3.0f)   // a banner's width over its height (banner/*)
void  Draw_Banner(qwl_rect_t r, const char *name, const char *tag, int top, int bottom, float glow);   // fitted 2:3 into r
void  Draw_CountTiles(int set, float cx, float y, double when, float tw, float th);

// ---------------------------------------------------------------------------
// layout: the bars every page sits between (qwl_menu_shell.c draws them), the
// web's pixels

// Top bar geometry (canvas units) — shared with the baked art, see
// tools/qwl_assets.py "top bar" (the PLAY tab's own: qwl_menu_shell.c).
#define TB_Y      14                      // the black strip above the band
#define TB_H      56                      // band height
#define BAR_H     (TB_Y + TB_H)           // where page content may start
#define FOOT_H    37                      // the footer strip, while it's up (Footer_Needed: the site's broadcast)
#define PAGE_BOTTOM (CH - Footer_H())     // where page content must end: the screen's foot, or the footer's top while it's up

#define PG_IN_AT 0.04f   // a page's parts start arriving this long after the cut

// Pages laid out in the web's own pixels (the profile's, measured off a
// 1920x1080 capture), scaled by WP() so they read at the size the site does
// in a 1080p browser.
#define WP(v)        ((v) * 0.855f)   // web px -> canvas units (1080p browser = default canvas)
#define PROF_W       1328             // a page's content width (the profile's), web px

// ---- core (qwl_screen.c)
extern qwl_tab_t tab;          // the page up
void Page_Go(qwl_tab_t t);
// Page t opened at something (its `open` hook: a player's name, a report's
// id, a tournament's slug and tab); a page without one is just gone to. `arg`
// may be NULL (none); the page checks what it reads. Main thread.
void Page_Open(qwl_tab_t t, const char *arg);
qbool Page_Live(int t);   // page t has something on now (its `live`; false: no such page)

// ---- the shared helpers (qwl_menu_helpers.h)
#include "qwl_menu_helpers.h"

// ---- hex frames (qwl_frames.c): animated portrait frames; `r` is the frame's
// box, the portrait drawn inside; `id` the base of the two FX emitter ids it
// uses. `hero`, when given, is a cut-out figure (hexhero-<hero>-*) in place of
// the avatar: on black inside the frame, its head over the frame's top.
typedef enum { HFRAME_OVERLOAD, HFRAME_MOLTEN } qwl_hexframe_t;
void Draw_HexFrame(qwl_rect_t r, qwl_hexframe_t style, const char *avatar, const char *hero, int id);
void Draw_FxLab(void);   // qwl_fxlab 1: the frames on show (dev)

// ---- splash (qwl_splash.c): the start's, over everything till it's gone
float Splash_Cover(qbool *going);   // the frame's: how much of the screen it covers (1 all, 0 gone), going once it's ready; *going: true the frame it starts to go
qbool Splash_Up(void);              // it's still over the screen (asks only)
void  Splash_Draw(float cover);
void  Splash_Persist(qwl_persist_t *p);
// Signed out, the logo rests over the sign-in form: its shapes' box there; the
// logo there (3D, else flat), swaying in from `since` (UI_Now: when the
// splash's glide left it); or arriving there on its own from `since` (slammed
// in, white-hot, cooling, then resting). Main thread, as every draw.
qwl_rect_t Splash_RestRect(void);
void  Draw_RestingLogo(double since);
void  Draw_ArrivingLogo(double since);
void  Draw_SplashEmbers(float a);          // the splash's embers rising, a of them (the sign-in's too: they carry on from it)
void  Splash_ReplayToSignin(void);         // the splash again, gliding into the sign-in screen whoever's signed in (qwl_mock signin intro)
void  Splash_Key(int key);                 // a key while it's up: ESC stops qwl_splash loop
// The update (qwl_splash.c's, on its ground). At start, over everything while
// a new release comes in, a step at a time (found, downloading, installing),
// then UPDATE READY and RESTART NOW (by itself after a countdown); it takes
// every key and click. Later on, a dialog that locks the client and says a
// newer one's out (Update_DrawLock), never over a game or a match; its
// UPDATE AND RESTART brings the steps on.
qbool Update_Up(void);
void  Update_Draw(void);
void  Update_Think(void);                  // every frame: out of a game, the screen up for it
qbool Update_Command(const char *name);   // qwl_update_mock 0-5 (dev)
qbool Update_Click(int id);               // RESTART NOW, UPDATE AND RESTART
qbool Update_Locked(void);                // while the client runs: a new release found, the client locked behind its dialog
void  Update_DrawLock(void);              // ...that dialog: UPDATE REQUIRED and UPDATE AND RESTART; last, over everything

qbool Splash_Command(const char *name);   // qwl_splash: it again (loop: again and again)

// ---- shell (qwl_menu_shell.c)
void Draw_Backdrop(void);
void Backdrop_Hole(qwl_rect_t r);   // no backdrop in r next frame (asked each frame): the game under the screen shows there
void Draw_BackdropBand(qwl_rect_t band);
void Draw_BackdropFade(float y0, float y1, float y2);   // the ground over content: solid y0..y1, fading out to y2
void Draw_SubNav(const qwl_navtabs_t *sn);   // the open page's sub-bar, if it declares one
void Draw_TopBar(const qwl_navtabs_t *own);   // the nav, or a page's own tabs in its place
qbool NavTabs_Shown(const qwl_navtabs_t *tabs);   // a page's tabs show now (it may have none for the view it's on)
void  Draw_Footer(void);   // the footer: the site's broadcast
// The footer's only up while there's a broadcast: Footer_Update settles that once
// a frame, before anything's drawn; Footer_Needed says it, Footer_H its height
// (0: none, the pages to the screen's foot).
void  Footer_Update(void);
qbool Footer_Needed(void);
float Footer_H(void);
void  Draw_OfflineStrip(float dt);   // the server can't be reached: says so over the footer, TRY NOW
void Draw_QueueBox(void);   // the queue you're in, at the foot of every page
qwl_rect_t QueueBox_Rect(void);   // ...as last drawn: a page ends above it (not up: none tall, at PAGE_BOTTOM)
float QueueBox_RestTop(void);   // ...its top at rest, without the voice row: what a page centres against

// ---- sign-in (qwl_signin.c): the screen shown while signed out
void  Signin_Init(void);   // its fields, empty
qbool Login_Key(int key, wchar unichar);
void  Draw_SignInScreen(void);
qbool Signin_Click(int id);
qbool Signin_Mocked(void);                 // qwl_mock signin is up: the sign-in shown, signed in or not
qbool Signin_Command(const char *name);    // qwl_mock signin [intro|error|browser|busy|reconnect]
void  Signin_Persist(qwl_persist_t *p);

// ---- the patch notes (qwl_news.c): HOME's card for them, and the notes over any page
void  Draw_NewsCard(float x, float y, float w, float e);   // the newest update under the season's copy, e of it in
void  Draw_NewsReader(float dt);                           // the patch notes over any page, while they're up
qbool News_Click(int id);
qbool News_Key(int key);                                   // the notes up: theirs (ESC, the scroll keys)
qbool News_Command(const char *name);                      // qwl_news [0|1]
void  News_Toggle(void);                                   // the top bar's PATCH NOTES: the notes up over the page (up: down)...
qbool News_IsOpen(void);                                   // ...whether they're up...
int   News_Unread(void);                                   // ...how many updates you haven't read
void  News_Persist(qwl_persist_t *p);

// ---- a replay's controls (qwl_replay.c): the whole screen over a clip / map replay
extern float rp_vis;   // how much of its controls show (the pointer drawn with them)
void Replay_Mouse(const mouse_state_t *ms);
qbool Replay_Key(int key, wchar unichar);
void Draw_Replay(float dt);

// ---- quitting (qwl_menu_shell.c): asked first, over any page, with what it
// does to the search or match you're in
void  Quit_Ask(void);         // the question up
void  Quit_Draw(float dt);
qbool Quit_Click(int id);     // the top bar's button, the question's
qbool Quit_Key(int key);      // up: it owns the keyboard (ESC cancels, ENTER quits)

// ---- the replay hand-off (qwl_handoff.c): a clip or map pressed, the modal
// while its demo's fetched (or why it can't play), over any page
void  Draw_Handoff(float dt);
qbool Handoff_Click(int id);
qbool Handoff_Key(int key);   // up: it owns the keyboard (ESC cancels, ENTER tries again)
// ---- voice over the game (qwl_voice_hud.c)
// and that, inside the caller's UI frame.
qbool VoiceHud_Up(void);
void  VoiceHud_Draw(void);
#define VOICE_HUD_ROWS 4   // the rows it has room for: a team's
qbool VoiceHud_Spot(qwl_voice_spot_t *spot);   // where it goes on the screen, room for a team (false, untouched: it's off); main thread
void  VoiceHud_Think(void);   // each frame: someone coming into your voice channel or going, a cue (main thread)
// KTX's warmup and countdown over the game, in place of their centre
// prints: each frame, the warmup or second showing found (a new second's
// clock started; a made-up one's sounded); whether either shows (a made-up
// one's too); drawn (a UI frame begun); whether a made-up one runs
// (qwl_mock countdown / warmup: over the screen too); the console's
// qwl_mock countdown [seconds] and qwl_mock warmup [ready] (true: it was
// one). Main thread.
void  CountHud_Think(void);
qbool CountHud_Up(void);
void  CountHud_Draw(void);
qbool CountHud_Mocked(void);
qbool CountHud_Command(const char *name);

// ---- what pages offer the rest of the screen (qwl_menu_pages.h)
#include "qwl_menu_pages.h"

#endif

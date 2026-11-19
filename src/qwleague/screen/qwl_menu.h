/*
QWLeague screen internals — shared by qwl_screen.c (entry points, routing,
input) and the page modules (qwl_page_*.c), the shell (qwl_menu_shell.c), the
match flow (match/) and the shared helpers (qwl_menu_common.c and its
siblings: qwl_anim.c, qwl_fmt.c, qwl_tier.c, qwl_mapshot.c, qwl_fetch.c,
qwl_side.c), sectioned below by the file each part is in. Not for the
engine: its interface is qwl_screen.h.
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
// SET UP MY QUAKE wizard, too.
typedef enum { TAB_PLAY, TAB_LADDER, TAB_SHOP, TAB_PROFILE, TAB_HOME, TAB_CLANS, TAB_CLIPS, TAB_SETTINGS, TAB_MATCH, TAB_TOURN, TAB_RECENT, TAB_ACTIVE, TAB_SCHEDULE, TAB_SETUP, TAB_COUNT } qwl_tab_t;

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
	QWL_HITS_FRIENDS = 20000, QWL_HITS_SETUP = 21000, QWL_HITS_VOICE = 22000,
	QWL_HITS_FLOW = 23000,  // the matchmaking flow's views (qwl_match_internal.h)
	QWL_HITS_CHAT = 24000   // a conversation, in the friends panel (qwl_chat.c)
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
	const char *(*hint)(void);                  // its key hints along the footer, while there is one ("ESC  back" when NULL, or it gives NULL)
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
// its words from x to right, while one's up and not dismissed (true: drawn,
// the footer's own hints give way); a new one toasts once. SysMsg_Click: its cross.
qbool Draw_SystemMessage(qwl_rect_t band, float x, float right);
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
// Direct messages (qwl_chat.c): a conversation, drawn in the friends panel
// in place of its list (qwl_friends.c steps in and out, and draws the
// panel's head round it). Main thread, all of it.
void  Chat_Open(int peer_id, const char *name);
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
void  Chat_Persist(qwl_persist_t *p);
// Each frame (shown: the friends panel is up): a toast for a friend's message
// you can't see, a conversation's every few seconds at most.
void  Chat_Watch(qbool shown);
qbool Chat_Has(int peer_id);       // a conversation with them is held (this session's)
int   Chat_Unread(int peer_id);     // theirs you haven't read...
int   Chat_UnreadAll(void);         // ...over every conversation (the friends button's count)
qbool Replay_Mouse(const mouse_state_t *ms);
// The schedule (qwl_page_schedule.c), for HOME's column too.
int   Up_Ahead(qwl_up_t *out, int cap);                  // games to come or on now, soonest first
const qwl_upcoming_t *Up_Feed(void);                    // ...the whole schedule as SCHEDULE shows it (its state: whether it's in)
const char *Up_Until(double when);                       // "IN 2H 14M"
const qwl_lives_t *Live_Games(void);                     // the games on now (ACTIVE GAMES), examples and all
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
// its slam as they lock.
// UI_Sound plays one (qwl_menu_common.c); while one of its kind is still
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
               QWL_SND_COUNT } qwl_snd_t;
void UI_Sound(qwl_snd_t s);
void UI_SoundLayered(qwl_snd_t s);   // ...on a free channel: one of its kind still ringing goes on under it (a run of them, quick)
void UI_SoundPreload(qwl_snd_t s);   // ...its file loaded now, not as it first plays (a view about to play a run of them)
void UI_SoundsWarm(void);            // every frame: one more kind loaded ahead, till all are (none loads as it first plays)
// The announcer saying map's name (sound/qwl/map/<map>.wav); none for it, or
// not a plain name: silent.
void UI_SoundMap(const char *map);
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
#define FOOT_H    37                      // the footer strip, while it's up (Footer_Needed: in a game's resume, a broadcast)
#define PAGE_BOTTOM (CH - Footer_H())     // where page content must end: the screen's foot, or the footer's top while it's up

#define PG_IN_AT 0.04f   // a page's parts start arriving this long after the cut

// Pages laid out in the web's own pixels (the profile's, measured off a
// 1920x1080 capture), scaled by WP() so they read at the size the site does
// in a 1080p browser.
#define WP(v)        ((v) * 0.855f)   // web px -> canvas units (1080p browser = default canvas)
#define PROF_W       1328             // a page's content width (the profile's), web px

// ---- core (qwl_screen.c)
extern qwl_tab_t tab;          // the page up
extern double qwl_page_t0;     // when it arrived (UI_Now): its entrance runs from it; a page arriving again in place sets it
void Page_Go(qwl_tab_t t);
float PageClock(void);

// ---- motion (qwl_anim.c)
float Clamp01(float v);   // v into 0..1; NaN (a cvar's "nan") 0
float EaseInCubic(float t);
float EaseOutQuint(float t);
float EaseOutCubic(float t);
float EaseInOutCubic(float t);
float EaseOutBack(float u);   // past its end and back: an overshoot that settles
color_t HexMix(unsigned a, unsigned b, float k);   // hex a toward hex b by k, opaque
color_t ColorMix(color_t a, color_t b, float k);   // ...colour a toward colour b
float Hash01(int n);          // a cheap stable hash of n, 0..1
float Stagger(float t, int i, float step, float dur);   // the i-th part's entrance on clock t, 0..1 eased
float ViewClock(double t0);   // seconds since a view opened at t0 (UI_Now), never more than the page's own
float HeaderIn(int i, float step, float dur);   // ...the page's frame's, on the page's clock
float ArriveIn(float t, float at, float dur);   // an element arriving `at` into clock t, over dur as timed (not QWL_ENTER_PACE's): 0..1, cubic out
float PushAlpha(float a);     // what's drawn till PopAlpha a times as opaque...
void  PopAlpha(float old);
void  Draw_Embers(qwl_rect_t r, int n, float a);   // n embers rising through r from its foot, a of them (HOME, the tournament stage)
#define QWL_RUNE_ASPECT (99.0f / 128.0f)   // the Runes' art ("rune", the web's /rune.png): its width over its height

// ---- words and figures (qwl_fmt.c). The text ones return a ring buffer (theirs,
// or va's): for immediate use, never kept; main thread.
const char *FmtDelta(int d);           // "+12", "-4", "0"
const char *FmtClock(double secs);     // "4:07"
const char *FmtThousands(int n);       // "1,234,567"
const char *FmtK(int n);               // "12.3k", "1.2M"
const char *FmtDate(double when, const char *fmt);   // strftime in your own time, caps; "" when it can't be
const char *FmtAgo(double when);       // "3 DAYS AGO"; older, its date
// A series' length as the pages say it: "BEST OF 3", "GAME OF 2" (fixed: every
// map played), "" for a single map (bestof 1 or less).
const char *FmtSeriesLen(int bestof, qbool fixed);
// localtime, guarded: *out the time t in your own zone; false (and *out
// zeroed) when it can't be said.
qbool LocalTm(time_t t, struct tm *out);
// ...the same for a time from outside (a JSON number): one that isn't finite,
// is before 1970 or past the year 9999 can't be said either.
qbool LocalTmAt(double when, struct tm *out);
// Its calendar day in your own time, as a number (20261107): rows grouped by
// day compare these (0: not known).
int   DayKey(double when);
float KdRatio(int frags, int deaths);  // frags over deaths (none: the frags)
const char *QwPlain(const char *raw);  // QW text (colour brackets, the red charset) as plain ASCII
const char *CountryName(const char *cc);
// The continents a ladder (and a tournament, a feed) is kept on, as the API
// names them; brief ("EU") and in full ("EUROPE"). A page's "all" is its own.
#define QWL_CONTINENTS 4
typedef struct { const char *id, *brief, *name; } qwl_continent_t;
extern const qwl_continent_t qwl_continents[QWL_CONTINENTS];

// ---- tiers, placings, rarities (qwl_tier.c)
// colours as hex: RGBA_TO_COLOR is not a constant expression under gnu89.
typedef struct { int min; const char *name, *label; unsigned hex; } qwl_tier_def_t;
extern const qwl_tier_def_t tiers[];   // highest first: ETERNAL (backend-assigned) down to BRONZE
int  TierFor(int elo);                 // the signed-in player's tier (qwl_tier_preview may show another)
int  TierByElo(int elo);               // ...anyone's, by points alone
void Draw_TierBadge(qwl_rect_t r, int ti, qbool aura);   // the medallion; aura: Diamond and up, alive round it
color_t RankColor(int rank, color_t rest);   // 1st gold, 2nd silver, 3rd bronze, the rest `rest`
color_t RarityColor(int rarity, int a);   // (0 common .. 4 mythic)
const char *RarityName(int rarity);   // "COMMON" .. "MYTHIC"
const char *RarityTint(int rarity);   // its light from below a tile (a nine-slice)
// A game's type (qwl_gtype_t), as the site labels and colours it: Quick Play
// in rare blue, the solo and team ladders in epic purple, tournaments in gold.
const char *GameTypeName(qwl_gtype_t t);   // "SOLO", "TEAM", "QUICK PLAY", "TOURNAMENT", "PRACTICE"
color_t     GameTypeColor(qwl_gtype_t t, int a);

// ---- a match's sides, its score, its maps (qwl_mapshot.c)
// QW's shirt / pants colours (0-16): a scoreboard's box, the hue lifted for
// accents, a side's light (16 lifted to a lit grey).
color_t QwBright(int c, int a);
color_t QwSwatch(int c, int a);
color_t QwLight(int c, int a);
qbool   SideKits(int top1, int top2);          // both sides have a kit, and they differ: wear them
// A game's side's kit (team 1 or 2): its clan's top colour when it's a game
// between clans (`clans`) whose tops (top1, top2) differ, else -1 (red /
// blue); and its light (text, dots, bars) and swatch (a scoreboard's frag
// box) so, 0 for no side.
int     SideKitOf(qbool clans, int top1, int top2, int team);
color_t SideLightOf(qbool clans, int top1, int top2, int team, int a);
color_t SideSwatchOf(qbool clans, int top1, int top2, int team, int a);
// A score, a : b, its caps centred on r's middle line: centred on r.x (r.w 0)
// with each figure `gap` off it, or (r.w > 0) each `gap` in from r's ends,
// the separator in the middle; each figure in its own colour (SeriesLead:
// white leading or level, else dimmer; or each side's).
typedef struct {
	qwl_text_t fig, sep;   // the figures' type (their colours: ca, cb) and the separator's
	const char *mark;      // the separator: ":" or "-"
	float gap;             // see above
	float sep_dy;          // the separator this much lower than centred (-: higher)
} qwl_score_look_t;
color_t SeriesLead(int mine, int theirs);
void    Draw_SeriesScore(qwl_rect_t r, int a, int b, color_t ca, color_t cb, const qwl_score_look_t *L);
// The map shot: a map's screenshot with its scoreboard on it, as the web
// draws it (RECENT GAMES, ACTIVE GAMES, the MATCH REPORT).
#define SHOT_ASPECT (16.0f / 9.0f)
#define SHOT_TOP    WP(36)   // its name along the top, the board under it
typedef struct { const char *who, *username; int frags, team; } qwl_shotline_t;   // a player on the board (`who` raw: the board reads QW names plain; team 0..2)
typedef struct {
	const qwl_shotline_t *lines; int n;   // its players, in any order
	int frags[2], winner;                 // the sides' frags; who won it (0: no one yet)
	qbool sides;                          // a team game: the sides' totals over the players
	const char *side_name[2];             // ...their names (NULL: none)
	color_t swatch[3], light[3];          // each side's (SideSwatchOf / SideLightOf, 0: none)
	int (*hit)(const char *username);     // a name's region (its profile), -1: none
} qwl_shotboard_t;
// A board from a game: its lines (the caller's, n of them), the sides' frags,
// who won, a team game or not, the names' regions; then its sides — their
// names (NULL: none) and their kits (SideKitOf's clans, top1, top2).
void  ShotBoard_Init(qwl_shotboard_t *b, const qwl_shotline_t *lines, int n, int f1, int f2, int winner, qbool sides, int (*hit)(const char *username));
void  ShotBoard_Sides(qwl_shotboard_t *b, const char *name1, const char *name2, qbool clans, int top1, int top2);
const char *MapShot(const char *map);                                   // its screenshot's art, or the blank one
float Draw_ShadowText(float x, float y, qwl_text_t t, float room, const char *s);   // on art: a dark copy a pixel under; its width
void  Draw_FragBox(qwl_rect_t b, int frags, color_t swatch);  // the scoreboard's swatch, the frags on it
void  Draw_MapShot(qwl_rect_t c, const char *map, const char *name);   // the screenshot darkened for a board; `name` along its top (NULL: none)
float ShotBoardH(const qwl_shotboard_t *b);                             // the board's height
void  Draw_ShotBoard(qwl_rect_t c, const qwl_shotboard_t *b, qbool centred);   // on a map shot: its winner's dot, the board under the name — from the left, or centred

// ---- a fetch not in yet; a page with nothing to show (qwl_fetch.c)
// A fetch that isn't READY, in place of what it would show, centred in r. On
// its way (once it's taken a moment: a quick answer never flashes it): the
// spinner and LOADING <what>, and that the server's slow once it is. Failed:
// what couldn't load and why (or that the server can't be reached), and TRY
// AGAIN (Fetch_RetryId). A tall box gets the full panel, a short one a line.
// `what` in caps ("MATCHES"); READY draws nothing.
void  Draw_Fetch(qwl_rect_t r, qwl_ladder_state_t state, const char *what, const char *error);
#define FETCH_PANEL_H WP(340)   // the box a page gives Draw_Fetch where its whole content would be
int   Fetch_RetryId(void);   // a TRY AGAIN's own id this frame (each lights alone under the pointer)
void  Fetch_Retry(void);     // TRY AGAIN pressed: what failed is asked for now, the spinner up meanwhile
// A page with nothing to show (fetched, empty), in place of what it would:
// a panel, what's missing big (title, caps), a line on why, and the button
// (id, its label) to the way out of it (label NULL: none).
void  Draw_EmptyPanel(qwl_rect_t r, const char *title, const char *line, int button, const char *label);
#define EMPTY_PANEL_H WP(260)   // its height...
#define EMPTY_NOTE_H  WP(180)   // ...with no button

// ---- the side panel (qwl_side.c), Overwatch's: in from the right edge over
// everything, the window's full height, the rest dimmed behind it; its head
// (a kicker over a title, a line under it, its close) and what it holds
// follow it in. k: how far in (0..1, linear: eased here); its content's
// entrance runs from t0. Returns the body, under the head.
#define SIDE_W          WP(500)
#define SIDE_OPEN_S     0.34f   // its slide in: eased in and out, unhurried
#define SIDE_SHUT_S     0.24f   // ...and out, a little quicker
typedef struct { const char *kicker, *title, *sub; int scrim, panel, close; } qwl_side_t;
qwl_rect_t Draw_SidePanel(float k, double t0, const qwl_side_t *S);
float      SideClock(double t0);                      // the content's clock (Stagger it)
void       Draw_Cross(qwl_rect_t x, int id, float k);   // a cross to close or dismiss with, k how present (the overall alpha aside); lit under the pointer
// The dialog (qwl_side.c): every modal the client has, over the page — the
// page shaded (a click on the shade: `shade`'s, HIT_MODAL to take none), a
// card on the screen's middle rising a little as it comes (k: how far in, the
// caller's ease), the side panel's head (`kicker` in `tone` over `title`, a
// line under them; no title: no head, the card the caller's from its top) and
// its cross (`close`, 0 none), its buttons along its foot from the right (the
// first the rightmost; the primary one lit). Between head and foot the caller
// draws its content, `w` wide (the card, padding and all) and `h` tall (the
// content alone): Dialog_Begin returns where, Dialog_End closes it. The keys
// (ESC ...) stay the caller's. Not the matchmaking flow's bands.
#define DIALOG_PAD    WP(30)   // its content in from the card's edges (a card sized to its content: twice this wider)...
#define DIALOG_RADIUS WP(14)   // ...its corners (art across its top: cut to them)
typedef struct { int id; const char *label; qwl_button_t kind; } qwl_dialog_btn_t;
typedef struct {
	float w, h;                   // the card's width; its content's height
	const char *kicker, *title;   // its head (title NULL: none)
	color_t tone;                 // the kicker's colour, the card's light (COL_ACCENT; COL_LOSS: something's gone wrong)
	int shade, close;             // a click on the shade's id; the cross's (0: none)
	const qwl_dialog_btn_t *btn;  // its buttons (NULL, 0: none)
	int n_btn;
} qwl_dialog_t;
qwl_rect_t Dialog_Begin(const qwl_dialog_t *d, float k);
void       Dialog_End(void);
qwl_rect_t Dialog_Card(void);                       // the card Dialog_Begin drew (a head of the caller's own: its art)
float      Dialog_Chrome(const qwl_dialog_t *d);    // the card's height but its content's (a dialog sized to the screen)
// ...what its two users (notifications, friends) share: a panel's state —
// open, how far in (k), its content's entrance clock, its list's scroll.
typedef struct { qbool open; float k; double t0; qwl_scroll_t scroll; } qwl_sidepanel_t;
void  Side_Open(qwl_sidepanel_t *s);   // open: its content in from now, at the top (the caller shuts the other one)
// Once a frame: its slide stepped (SIDE_OPEN_S in, SIDE_SHUT_S out); while any
// of it shows, `panel` drawn, fading in over the first half. False: shut.
qbool Side_Draw(qwl_sidepanel_t *s, float dt, void (*panel)(float dt));
// A key while it's open: not its (SIDE_KEY_PASS: a click, the console), its
// list scrolled (SIDE_KEY_USED: the wheel, the arrows), or the panel's own to
// handle (SIDE_KEY_OTHER: ESC...).
enum { SIDE_KEY_PASS, SIDE_KEY_USED, SIDE_KEY_OTHER };
int   Side_Key(qwl_sidepanel_t *s, int key);
void  Side_Shade(const qwl_sidepanel_t *s, qwl_rect_t list);   // more of its list below: its foot fades out
// Its list rebuilt only when what it's made from changed: the API snapshot's
// gen, the examples' (mock: whether they're in). seen: the last two seen ({ -1, -1 } at first).
qbool Side_Changed(int seen[2], int gen, qbool mock, int mock_gen);
void  Side_MockDrop(void *items, int *n, size_t size, int i, int *gen);   // example i out of its list (n of size each), gen bumped

// ---- the rest (qwl_menu_common.c)
extern const qwl_mode_t qwl_modes[QWL_MODES];   // the modes: ids as the server's, labels, team sizes
float PageMargin(void);             // a page's content this far in from the screen's sides
float PageContentW(float most);     // ...its width between them, `most` at most
// Players' looks as the screen has met them (ladder rows, rosters, reports):
// a profile opens dressed in these while its own data is on the way, never
// in the defaults first.
typedef struct { char name[40], avatar[32], cover[32], frame[32]; } qwl_seed_t;
void  Seed_Player(const char *name, const char *avatar, const char *cover, const char *frame);   // NULL: keep what's known
const qwl_seed_t *Seed_At(const char *name);   // what's known of them, NULL: nothing
void  Prefetch_Player(const char *who);   // a name under the pointer: their profile and its art, ahead
// Names to press (a player's: their profile), numbered afresh each frame: the
// page resets its table as it starts drawing; each name drawn takes the next
// region id (from id0; -1: none — no name, or the table full, said once);
// a click or a hover gives the name back. A row lit while the pointer's on any
// of its names marks where they start and end (Names_Mark before and after)
// and asks Names_Under(from, to) — last frame's numbering, which holds.
#define QWL_NAME_LEN 40
typedef struct {
	const char *what;                 // its QWL_TableFull name: "pressable names (AC_NAMES)"
	int id0, cap;                     // its first region id; how many it holds
	char (*names)[QWL_NAME_LEN];      // ...the page's table of them, cap long
	int n;                            // taken this frame
} qwl_names_t;
void        Names_Reset(qwl_names_t *T);
int         Names_Hit(qwl_names_t *T, const char *username);
const char *Names_Get(const qwl_names_t *T, int id);   // the name region id stands for; NULL: not one of these
int         Names_Mark(const qwl_names_t *T);
qbool       Names_Under(const qwl_names_t *T, int from, int to);
const qwl_me_t *Me_Now(void);   // the signed-in player, as of this frame (one copy of QWL_API_Me a frame)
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
float Draw_Flag(float x, float cy, const char *cc);   // a small flag (or the code, no art); its width
void Draw_PanelTitle(float x, float y, const char *str);
void Draw_PanelLink(float right, float y, const char *str, int id);
#define SECTION_TITLE_H WP(42)   // a section's title row (Draw_SectionTitle), over what it heads: the profile's, the shop's
void Draw_SectionTitle(float x, float y, float w, float h, const char *title, const char *hint);
void Draw_SectionTitleTint(float x, float y, float w, float h, const char *title, const char *hint, color_t c);   // ...its title in c
void Draw_Panel(qwl_rect_t r, const char *title, const char *hint);
void Draw_GroupHead(float x, float y, float w, const char *label, color_t c, const char *count);
// A day's heading over its matches (the profile's history, RECENT): its weekday and date at x, in
// a row DAY_H tall from y. Returns the cap line the row's figures share (on its right: the caller's).
#define DAY_H WP(54)
float Draw_DayHeading(float x, float y, double when);
float Draw_DayHeadingText(float x, float y, const char *text);   // ...a heading of its own words in its place (SCHEDULED GAMES' LATER)
// A list's picked row (rows h tall, the list from top, the picked one at below it): the accent
// card, easing from row to row along the list (g: scrolling carries it with the rows, never easing),
// grown with the row (grow_id: its region). Drawn between the rows' grounds and their contents.
void Draw_PickedRow(qwl_glide_t *g, float x, float w, float top, float at, float h, int grow_id, float dt);
void  Item_Equip(const qwl_item_t *it);                                        // wear it
qbool Item_Equipped(const qwl_item_t *it);                                     // the signed-in player wears it...
qbool Item_WornBy(const qwl_me_t *me, const qwl_item_t *it);                   // ...as of a snapshot of them
void  Draw_ItemArt(qwl_rect_t r, const qwl_item_t *it, float alpha, qbool live);   // a cover, a frame round your portrait, a portrait
void  Draw_ScrollShade(const qwl_scroll_t *s, float x, float w);   // more of a page below: its edge fades out above the footer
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
// A mode's living art on a tile's or a panel's right, as PLAY's tile has it
// (the words on its left), cut to clip: t into its sequence (idle: still and grey).
void  Draw_ModeArtRight(int base, qwl_rect_t r, qwl_rect_t clip, float t, qbool idle);
// The facets (stage-poly, low-poly): the pattern's place laid from (x, y), w
// wide; its facets lighting in waves in c over it, cut to clip (fade: out to
// the right 1, the left -1, or not 0); and a band of them in r (its top
// strip), alpha strong at one end, fading out to the other (fade), lighting
// in waves however faint; the pattern tile wide, repeated
// across r (0: once, as wide as r).
qwl_rect_t FacetArt(float x, float y, float w);
void Draw_FacetWaves(qwl_rect_t clip, qwl_rect_t art, color_t c, int fade);
void Draw_FacetBand(qwl_rect_t r, color_t c, float alpha, int fade, float tile);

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
qbool Splash_Command(const char *name);   // qwl_splash: it again (loop: again and again)

// ---- ground (qwl_ground.c): the triangles every page stands on
#define TRI_H 0.8660254f   // an equilateral triangle's height, of its side (the ground's cells, the queue's facets)
void Ground_Update(int scene, color_t hue, float stage);   // once a frame: the page it's under (its tab), its own colour (0: none), how much of it is a lit stage; a change, and it arrives again
void Ground_Draw(qbool over);                    // all of it (Draw_Backdrop); over: laid faded over content, nothing under its cells
// The ground's greys alone, as a page's ground has them, under no page
// (VICTORY / DEFEAT): k of it, t into its arrival.
void Ground_DrawGreys(float k, float t);

// ---- shell (qwl_menu_shell.c)
void Draw_Backdrop(void);
void Backdrop_Hole(qwl_rect_t r);   // no backdrop in r next frame (asked each frame): the game under the screen shows there
void Backdrop_Match(void);           // the match's backdrop in place of the ground next frame (asked each frame: the lobby, a match's room)
void Draw_MatchBackdrop(float k);    // ...it, k of it (its mark settling in as k comes up): the series over's summary draws it itself
void Draw_BackdropBand(qwl_rect_t band);
void Draw_BackdropFade(float y0, float y1, float y2);   // the ground over content: solid y0..y1, fading out to y2
void Draw_SubNav(const qwl_navtabs_t *sn);   // the open page's sub-bar, if it declares one
void Draw_TopBar(const qwl_navtabs_t *own);   // the nav, or a page's own tabs in its place
qbool NavTabs_Shown(const qwl_navtabs_t *tabs);   // a page's tabs show now (it may have none for the view it's on)
void Draw_FooterHints(const char *hint);   // the footer: the page's key hints (NULL: ESC back), or the game's way back
// The footer's only up while it has more than a page's hints to show (in a
// game: its way back; the site's broadcast): Footer_Update settles that once a
// frame, before anything's drawn; Footer_Needed says it, Footer_H its height
// (0: none, the pages to the screen's foot).
void  Footer_Update(void);
qbool Footer_Needed(void);
float Footer_H(void);
qbool Footer_Disconnect(void);   // its DISCONNECT pressed: true, leave now; false, asked first (on your match's server)
void  Draw_OfflineStrip(float dt);   // the server can't be reached: says so over the footer, TRY NOW
void Draw_QueueBox(void);   // the queue you're in, at the foot of every page
qwl_rect_t QueueBox_Rect(void);   // ...as last drawn: a page ends above it (not up: none tall, at PAGE_BOTTOM)
float QueueBox_RestTop(void);   // ...its top at rest, without the voice row: what a page centres against
#define QWL_ENTER_SLIDE 23    // ENTERING ... sliding in from this far left...
#define QWL_ENTER_PX    30    // ...its words this big (THead), tracked QWL_ENTER_TRACK (em) (the splash's SIGNING IN too)
#define QWL_ENTER_TRACK 0.06f
#define QWL_SPIN_R      17    // the spinner's radius (the queue's, ENTERING ...'s, the splash's)
void  Draw_Spinner(float cx, float cy, float r);   // the queue's spinner, r its radius
void  Draw_SpinnerTint(float cx, float cy, float r, color_t tint);   // ...in another colour
void  Draw_Entering(qwl_rect_t band, const char *what, float dx);   // ENTERING ..., the spinner beside it, centred in band (cut to it), dx off its middle

// ---- signin (qwl_page_signin.c): the card shown while signed out
void  Signin_Init(void);   // its fields, empty
qbool Login_Key(int key, wchar unichar);
void  Draw_SignInScreen(void);
qbool Signin_Click(int id);
qbool Signin_Mocked(void);                 // qwl_mock signin is up: the sign-in shown, signed in or not
qbool Signin_Command(const char *name);    // qwl_mock signin [intro|error|browser|busy|reconnect]
void  Signin_Persist(qwl_persist_t *p);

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
float TabIn(int i, float step, float dur);
void Profile_Open(const char *name);

// ---- ladder (qwl_page_ladder.c)
void Ladder_Open(int mode);   // LADDER, on mode `mode` (an index into qwl_modes)

// ---- clips (qwl_page_clips.c): the card (profile CLIPS tab, the Clips page),
// the replay hand-off. A clip is a cut of a match demo. Pressing one plays it
// here, in the engine (qwl_clip.c): the demo is fetched, the replay jumps to
// the cut and watches through the POV player's eyes, and the screen comes back
// at its end.
const char *ClipModeLabel(const char *id);
float Draw_ClipsTab(float x0, float y0, float w, const char *who, float dt);
void Draw_ClipModal(float dt);

// ---- match report (qwl_page_match.c)
void MatchReport_Open(int id);

// ---- tournaments (qwl_page_tourn.c)
enum { TOUR_TAB_INFO, TOUR_TAB_STANDINGS, TOUR_TAB_FIXTURES, TOUR_TAB_PLAYOFFS, TOUR_TAB_TEAMS };   // a tournament's tabs, in order
void Tournament_Open(const char *slug, int tab);   // TOURNAMENTS, on one of them

// ---- replay (qwl_page_replay.c)
extern float rp_vis;
qbool Replay_Key(int key, wchar unichar);
void Draw_Replay(float dt);

// ---- settings (qwl_page_settings.c): ezQuake's own option pages
// (menu_options.c), read live and drawn our way
extern cvar_t menu_advanced;   // menu_options.c: show the advanced rows
void Settings_Open(void);
void Settings_Close(void);
// ...its SET UP YOUR QUAKE, QWLeague style (qwl_page_setup.c)
void Setup_Open(void);
// ...its DEV tab, the VFX Lab (qwl_page_settings_vfxlab.c)
void  VfxLab_Enter(void);
void  VfxLab_Draw(qwl_rect_t page, float dt);
qbool VfxLab_Click(int id);
qbool VfxLab_Key(int key);
void  VfxLab_Persist(qwl_persist_t *p);
// ...its VOICE tab, and the DEV tab's Voice Lab (qwl_page_settings_voicelab.c;
// the two share their clicks, keys and drags)
void  VoiceSettings_Draw(qwl_rect_t page);
void  VoiceLab_Enter(void);
void  VoiceLab_Draw(qwl_rect_t page, float dt);
qbool VoiceLab_Click(int id);
qbool VoiceLab_Key(int key);
void  VoiceLab_Mouse(const mouse_state_t *ms);
// Over the game (qwl_voice_hud.c): whether it draws (voice on, qwl_voice_hud),
// and that, inside the caller's UI frame.
qbool VoiceHud_Up(void);
void  VoiceHud_Draw(void);

#endif

/*
QWLeague match — the matchmaking flow's views: everything a player sees from
a match found to the series over, while they play. One file a view, in the
order they come:

	0. qwl_match_state.c       where you stand: the queue, the match, its game (draws nothing)
	   qwl_match_state_intro.c   when the way into the game runs (and qwl_intro's)
	   qwl_match_offer.c         a raise of your max ping, offered while you search
	   qwl_match_servers.c       where you're matched: your continent, your ping to its servers
	   qwl_match_result.c        a map's result, as the state keeps it
	   qwl_match_mock.c          the mocks and the console's commands
	1. qwl_match_ready.c       the ready check (the match found, on any page)
	2. qwl_match_lobby.c       the map vote, then the draw
	   qwl_match_veto.c          an arranged match's (a fixture's, a prac's): its turn-based veto
	   qwl_match_arranged.c      ...what it is in the mode's place, its lobby's controls and dialogs
	3. qwl_match_join.c        ENTERING GAME (and, between maps, SWITCHING MAP)
	4. qwl_match_intro.c       VS: the sides, the map, then the game
	   ... the map played ...
	5. qwl_match_after.c       a map ended: what comes after it —
	   qwl_match_scoreboard.c    a. the scoreboard
	   qwl_match_series.c        b. the series going on: its score, then 3 again
	6. qwl_match_victory.c     the series over: VICTORY / DEFEAT, your side's characters, the summary
	   qwl_match_rankup.c        a. a promotion on the summary
	7. qwl_match_progress.c    progression: career, mastery, achievements
	8. qwl_match_room.c        your match while its game's on: PLAY shows it, the lobby's look
	9. qwl_match_outcome.c     a match called off (or gone), told: the verdict, or a notice

The match's state (0) is what the views draw: fed by the
API's matchmaking (engine/api/qwl_api_matchmaking.c), it decides where you
stand and asks the screen to come up or go. The data goes one way: the API
fetches, the state decides, the views and PLAY draw it. Shared by the views:
who's in the match and its sides (qwl_match_roster.c), the modes' names,
colours and art (qwl_match_modes.c), the light they're lit with
(qwl_match_fx.c), the room the lobby and the game on stand in
(qwl_match_room.c) — declared in qwl_match_internal.h; this header is what
the rest of the client calls. Each view has a mock (qwl_mock ..., qwl_intro:
qwl_match_mock.c) so it can be seen without a match.
*/

#ifndef QWL_MATCH_H
#define QWL_MATCH_H

#include "qwl_menu.h"
#include "qwl_voice.h"

// What the screen above knows that the match's views draw with, handed in
// each frame before any of them draws (qwl_screen.c): the flow sits under
// the shell and the pages, so it's told rather than asking them.
typedef struct {
	qwl_rect_t queue_box;    // the shell's queue box as last drawn (not up: none tall, at the page's foot)...
	float queue_rest_top;    // ...its top at rest with the queues you're in, without the voice row
	float page_bottom;       // where the pages end: the screen's foot, or the footer's top while it's up
} qwl_match_frame_t;
void Match_SetFrame(const qwl_match_frame_t *f);   // copied; main thread

// 0. The match's state (qwl_match_state.c): where you stand, the server's
// (signed in) or the mock's. Every frame, whatever page is up.
typedef enum { Q_IDLE, Q_SEARCHING, Q_FOUND, Q_READY, Q_CONNECTING, Q_LOBBY, Q_INGAME } qwl_qstate_t;   // CONNECTING: entering the lobby; LOBBY: its map vote; INGAME: its server joined
typedef enum { KTX_NONE, KTX_WARMUP, KTX_COUNTDOWN, KTX_LIVE } qwl_ktx_t;                           // a game as KTX has it
#define MATCH_BASES    5       // the modes PLAY shows across the top: the solo ones (qwl_modes 0..4)
#define MATCH_QUICK 0x100   // a queue code: its mode (qwl_modes), this set for the mode's Quick Play queue (qwl_mode_t.quick_play's)
#define MATCH_MODE_AIM 1       // (qwl_modes: AIM, its glyph its name)
// What the screen's asked to do: go (to the game), come up, come up on PLAY
// with the match on it, come up over everything (a match found).
typedef enum { MATCH_WANT_NONE, MATCH_WANT_GAME, MATCH_WANT_SCREEN, MATCH_WANT_ROOM, MATCH_WANT_FOUND } qwl_match_want_t;
qwl_match_want_t Match_Think(void);              // every frame: what the screen should do
qbool        Match_Command(const char *name);    // qwl_mock, qwl_intro, qwl_abort (qwl_match_mock.c)
void         Match_Persist(qwl_persist_t *p);
// the queue: where it stands, the time to show (waited; a match found: left
// to ready up), the queues you're in, why the server said no
qwl_qstate_t Match_QueueState(void);
double       Match_QueueClock(void);
float        Match_FoundAge(void);             // seconds since a match was found, while it waits on your ready (-1: none)
int          Match_QueueCount(void);             // (0 idle)
const char  *Match_QueueName(int i);             // ...its name ("RANKED 1ON1")
const char  *Match_Error(void);                  // idle: why the server said no to the last search, ready or vote ("": nothing)
void         Match_Pick(int code);               // the queue PLAY has picked: a search from nothing starts there...
int          Match_Picked(void);                 // ...(1on1, ranked, till one is)
void         Match_QueueToggle(int code);        // start a search in it, add it to yours, or leave it
void         Match_QueuePrimary(void);           // idle: search the picked one; searching: out of all; found: ready
void         Match_QueueAct(void);               // the box's button: cancel the search, ready up, or (in the match) back to it
qbool        Match_SteppedAway(void);            // stepped out of the way into the match, its modal down: the box's button brings it back
void         Match_QueueDecline(void);           // the match found, declined
int          Match_QueueIndex(int code);         // where queue `code` is among yours (-1: not)
qbool        Match_QueueFits(int code);          // ...whether it can join them (solo with solo, premade with premade)
// the modes and their queues
int          Match_BaseOf(int mode);             // the mode across the top a queue belongs to (a premade team to its own)
void         Match_PoolOf(int mode, char *out, size_t size);   // the season's map pool mode `mode` plays: its solo mode's id ("2on2at" -> "2on2")
const char  *Match_ModeName(int code);           // a queue's name, by its code ("QUICK PLAY 2ON2"; -1: "")...
const char  *Match_QueueGlyph(int code);         // ...its mode as a glyph ("1V1", "AIM")...
const char  *Match_QueueSub(int code);           // ...and what it is ("BEST OF 3")
void         Match_WatchWaiting(void);           // who's searching: fetched while something shows it, each frame...
int          Match_Waiting(int code);            // ...for a queue (the server's)...
int          Match_ModeWaiting(int base);        // ...a mode across the top all told...
qbool        Match_WaitingKnown(void);           // ...whether there's a count to show
qbool        Match_Paused(void);                 // an admin has paused matchmaking (qwl_mock paused: made up)...
void         Match_WatchPaused(void);            // ...fetched while something shows it on every page, each frame
// where you're matched (qwl_match_servers.c): your home continent, your ping cap, your choice per server (the matchmaker picks)
#define QWL_CONTINENTS_MAX 8   // the continents with servers at most
typedef struct { char id[8], name[24]; qbool available, offline; int waiting; } match_continent_t;
qbool        Match_ServersFailed(void);   // the servers' list couldn't be fetched (asked again at the retry pace)
const char  *Match_ServerContinent(void);        // the continent in use ("eu"): your home one...
qbool        Match_HomeSet(void);                // ...whether the account has one yet (none: the search makes this it)
int          Match_ServerContinents(match_continent_t *out, int max);   // ...those with servers, in order
void         Match_PickContinent(const char *id);                       // (idle only) another continent your home
const char  *Match_ServerCity(const char *region);   // a server's city as the API names it ("STOCKHOLM"; unknown: its id), caps; va's ring
// ...its flag's country ("se"; the API not saying: read off the id, "de2" "de"; else ""); read it at once
const char  *Match_ServerCountry(const char *region);
int          Match_PingCap(void);                // the most ping you'll play on (ms)...
void         Match_SetPingCap(int ms);           // ...(idle only) changed, kept within the API's range
qbool        Match_Pinging(float *k);            // your pings being measured (*k: how far, 0 to 1)...
const char  *Match_PingError(void);              // ...why the last time failed ("": it didn't)
void         Match_WatchServers(void);           // fetched while something shows them, each frame (and your pings measured)
int          Match_BestPing(void);               // the lowest max ping you'd be matched at (ms; 0: not known, or a server you always take)
// ...each server of a continent (SET UP YOUR QUAKE's MATCHMAKING). Main thread, all of them.
// its city as the API has it ("Stockholm"; not known: that said, never its id); read it at once
const char  *Match_ServerName(const char *region);
const qwl_my_pings_t *Match_ServerPings(const char *continent);   // your ping to each, the lowest first; the same table each call
void         Match_Prefs(qwl_mm_prefs_t *out);        // the continent in use, your cap, your choices for each
qbool        Match_PrefsOpen(void);                   // whether they can change: signed in, no search or match on
qbool        Match_SavePrefs(const qwl_mm_prefs_t *p);   // all of it saved: false when it's not on its way...
qwl_outcome_t Match_SaveOutcome(void);                // ...what came of it (QWL_API_SaveOutcome)
void         Match_Remeasure(const char *continent);  // your pings there measured again, fresh or not...
// ...how that went (ON whichever continent it's for); *error why it failed ("": it didn't)
qwl_remeasure_t Match_Remeasured(const char *continent, const char **error);
// the modes as the flow shows them (qwl_match_modes.c)
unsigned     Match_ModeHex(int base);            // a mode across the top, its colour...
color_t      Match_ModeColor(int base, int a);
int          Match_ModeIndex(const char *id);    // a mode by its server id (any case): its place in qwl_modes, -1 unknown...
int          Match_SessionCode(const qwl_mm_t *mt);   // ...a match's queue by its session (MATCH_QUICK on Quick Play's; -1 unknown)
color_t      Match_ModeColorOf(const char *id);  // ...its colour (a premade team its base mode's)
color_t      Match_PickedColor(void);            // ...the picked queue's mode's (PLAY's ground takes it)...
color_t      Match_QueueColor(int i);            // ...queue i you're in's (none: the picked one's)
void         Match_DrawModeArt(int base, qwl_rect_t clip, qwl_rect_t box, float t, qbool idle);   // its living art, t into its sequence, cut to clip (idle: still and grey)
// ...on a tile's or a panel's right, as PLAY's tile has it (the words on its left)
void         Match_DrawModeArtRight(int base, qwl_rect_t r, qwl_rect_t clip, float t, qbool idle);
// ...playing while the pointer's on it (PLAY's tiles, HOME's, the profile's mode rows): the
// moment of its sequence for `key` of a list (hot: the pointer on it now; 99, its end, while it
// isn't). c: the list's clock, the one playing and since when.
typedef struct { int key; double t0; } qwl_art_clock_t;
#define ART_CLOCK_INIT { -1, 0 }
float        Match_ModeArtTime(qwl_art_clock_t *c, int key, qbool hot);
void         Match_PrefetchModeArt(void);
// in the game
qbool        Match_OnServer(void);               // in the match and on its server now...
qbool        Match_Left(void);                   // ...or off it, left...
float        Match_RejoinLeft(void);             // ...seconds left then before KTX calls it (-1: on it, or not known)...
qwl_ktx_t    Match_GamePhase(int *mins_left, int *ours, int *theirs);   // ...on it: its game (live: minutes left), the frags
const qwl_mm_player_t *Match_SlotPlayer(const qwl_mm_t *mt, int i);   // ...who of mt's is in player slot i there (NULL: none, a bot)
const qwl_live_t *Match_Series(int *mine);       // ...the match as a series being played (ACTIVE GAMES'), *mine your side's team (NULL: not in one)
qbool        Match_Intro(float *t);              // the way into the game, while it runs (*t into it: the screen draws only it; Intro_Draw)
qbool        Match_IntroKey(int key);            // ...a key while it runs (skips it)
// The series' end, run (qwl_match_after.c: the match's, or qwl_mock end /
// potg's): VICTORY / DEFEAT over its game, its final board over its map, its
// play of the game over its demo, then the summary. While it runs, what it
// draws with the screen up (true: all of it), a key then (true: taken); and
// over the game, the screen down: whether it draws there, and that.
qbool        Match_EndDraw(void);
qbool        Match_EndKey(int key);
qbool        Match_EndOverlayUp(void);
void         Match_EndOverlay(void);

// 1. The ready check: a match found, the modal over any page.
void  Ready_Draw(void);
qbool Ready_Key(int key);   // ...its keys while it's up (ENTER: ready; ESC once you are: Ready_StepAway)
void  Ready_StepAway(void);   // ready, waiting on the others: back to your game, or the menu (nothing if it can't be left now)

// 2. The lobby's map vote (an arranged match's veto, its controls, wherever
// they're up): a click on it (the screen routes every click of the flow's).
qbool Lobby_Click(int id);
qbool LobbyChat_Key(int key, wchar unichar);   // the lobby's chat (qwl_match_chat.c): its keys while the lobby's up (false: not theirs)

// 8. Your match while its game's on (qwl_match_room.c): PLAY in its place,
// the lobby's look.
void  Room_Draw(void);

// 4. VS, the way into the game: t seconds into it, over the game.
void  Intro_Draw(float t);

// 5-7. After a map: the board, then the series' score (going on) or the
// victory and progression (over), while it's up all the screen draws.
qbool After_Draw(void);
qbool After_Key(int key);
// ...a press on one, true: taken. The series over's NEXT: the progression;
// REQUEUE: out, searching again; MATCH REPORT: out, *report its match to open
// (MatchReport_Open; else 0).
qbool After_Click(int id, int *report);
qbool After_Up(void);   // ...up (drawn or not: the console over them keeps them)
qbool After_Pointer(void);   // ...one with buttons on it up (the series over's): the pointer drawn over it
// ...a watched series' end run through (its play of the game seen): once,
// true, *report its report to open (MatchReport_Open; 0: not recorded yet).
qbool After_WatchDone(int *report);
void  After_Close(void);

// 9. A match called off (or gone), told: the verdict over every page till
// it's read (OK, ENTER / SPACE / ESC), or a notice pinned over the queue
// box (DISMISS).
void  Outcome_Draw(void);
void  Outcome_DrawNotice(qwl_rect_t over);   // ...pinned over `over` (the queue box, or where it rests)
qbool Outcome_Up(void);                      // ...the verdict up (the screen stays up for it)
qbool Outcome_Key(int key);
qbool Outcome_Click(int id);

// A raise of your max ping offered while you search (qwl_match_offer.c), over
// every page: each frame, its keys while it's up (none answers it), its buttons.
void  Offer_Draw(void);
qbool Offer_Key(int key);
qbool Offer_Click(int id);
qbool Offer_Refused(char *why, size_t n);   // ...your answer turned down (it was gone by then): once each, why; else why untouched

// An official game of yours near, asked about before a search starts
// (qwl_match_overlap.c), over every page: each frame, its keys while it's up
// (ESC no, ENTER queues anyway), its buttons. Overlap_Watch: the schedule
// and your clans asked for, while they matter (PLAY up). Main thread.
void  Overlap_Draw(void);
qbool Overlap_Key(int key);
qbool Overlap_Click(int id);
void  Overlap_Watch(void);

// 10. A match watched on its QTV stream (qwl_match_watch.c): qtv, what
// qtvplay takes (the feed's, its host checked), played and followed. A map
// over mid-series: its views over the game (the screen down: up and drawn by
// the overlay); the series over: the players' end run (Match_EndDraw ...),
// then its report (After_WatchDone). qwl_mock watch's views over the screen:
// drawn while they're up, their keys. Main thread.
qbool Match_Watch(const char *qtv);   // false: refused, you on your own match's server (watching would take you off it)
qbool Watch_OverlayUp(void);
void  Watch_Overlay(void);
qbool Watch_Draw(void);
qbool Watch_Key(int key);

// Your team's voice in the match (qwl_match_voice.c; the voice itself:
// engine/qwl_voice.c): the bar (in / out, your mic, your ears, your team's
// Discord channel instead), the room's
// at the foot and the queue box's on other pages; the room's portraits and
// a teammate's volume panel (qwl_match_internal.h).
qbool MatchVoice_Shown(void);         // the bar's to show: a team match on (a duel has no voice), or its minute after while you're in it
float MatchVoice_Grace(void);         // ...that minute: seconds of it left while you're in it (-1: none)
void  MatchVoice_Bar(qwl_rect_t r);
qbool MatchVoice_Click(int id);
void  MatchVoice_Mouse(const mouse_state_t *ms);
void  MatchVoice_Open(int slot);      // a teammate's volume panel up, by their roster slot (-1: none)
float MatchVoice_Volume(float u);     // a player's volume off a slider at u (0..1): 0..2, a notch at their own, to 1%
qbool MatchVoice_MockPeers(qwl_voice_status_t *out);   // qwl_mock voice's status, as the voice's would read (false: no mock, out untouched)

#endif

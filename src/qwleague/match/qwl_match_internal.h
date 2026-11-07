/*
QWLeague match — what the flow's views share among themselves (qwl_match.h
is what the rest of the client sees): the side colours and sizes, who's in
the match, a map's result, the views after a map, the join modal, the light.
*/

#ifndef QWL_MATCH_INTERNAL_H
#define QWL_MATCH_INTERNAL_H

#include "qwl_match.h"

#define MATCH_HEX_US    0x4aa8ff   // your side's colour...
#define MATCH_HEX_THEM  0xff5a4a   // ...theirs (qwl_assets.py's EDGELIVE)
#define MATCH_HEX_PANEL QWL_HEX_BOX   // a card, a tile, a plate on the dark
#define MATCH_HEX_BAND  0x20222c   // a modal's band (Overwatch's), lighter than what's on it...
#define MATCH_HEX_STRIP 0x16171e   // ...the strip under it, a step darker
#define MATCH_FACE_LINE 0.025f     // a portrait's frame, in its side's colour (the lobby's, VS's): this thin (of its slot)...
#define MATCH_FACE_GAP  0.05f      // ...this far off the portrait
#define MATCH_PLAYERS   QWL_MM_PLAYERS
#define MATCH_BEST_OF   3          // (mock) a series' maps (the server's: Match_SeriesMaps)
int   Match_SeriesMaps(void);      // the series' maps: the server's best-of, else the mock's

// The match's state, as the views read it (qwl_match_state.c).
const qwl_mm_t *Match_Session(void);           // the server's match, while it's on (NULL: the mock's)
int          Match_Id(void);                   // the match shown: its session, else the mock's (a new one: new faces, a fresh lobby)
float        Match_StateAge(void);             // seconds in where you stand, as drawn (UI_Now)
int          Match_QueueCode(int i);           // queue i you're in (-1: none)
void         Match_MockIdle(void);             // the mock's lobby left: back to the server's queue
int          Match_PlaceWaiting(int code, const char *place, qbool continent);   // a queue's searching on a server (region id) or a continent
// the match found: its mode, what it is, the ready check's time, the vote's, its players
int          Match_FoundMode(void);
const char  *Match_FoundGlyph(void);
const char  *Match_FoundSub(void);
float        Match_ReadyLeft(void);            // seconds left to ready up, of...
float        Match_ReadyWindow(void);          // ...the window
float        Match_VoteLeft(void);             // the lobby's vote: how much of its window is left (0..1), of...
float        Match_VoteWindow(void);           // ...the window (seconds)
double       Match_DrawnAt(void);              // ...the draw in (UI_Now; 0: not yet, or the mock's): the reveal runs from here
int          Match_FoundPlayers(int *ready);   // both sides, and how many are ready
void         Match_DrawFoundArt(qwl_rect_t clip, qwl_rect_t box, float t);   // the match found's art, as the ready modal's card shows it (qwl_match_modes.c)
// the servers you queue on (qwl_match_servers.c)
void         Match_WatchServers(void);         // fetched while something shows them, each frame
int          Match_QueueRegions(const char **ids, int max);   // the ones picked that can host: what the search sends
void         Match_MockServers(void);          // qwl_mock servers: production's servers, made up (dev), or back

// 2. The lobby, after the ready modal: the map vote, your side and theirs
// either side of it. Drawn by the modal over its ground, `t` seconds into
// Q_LOBBY. It opens fresh for each match (Match_Id).
#define LOBBY_BAND_AT     0.3f    // VOTE FOR YOUR MAPS across it (the ready modal's ENTERING LOBBY faded: RM_FADE_T)...
#define LOBBY_VOTE_AT     LOBBY_BAND_AT   // ...the lobby coming in under it as it lands (dimmed till it goes), the vote opening...
#define LOBBY_VOTE_SECS   25.0f   // ...runs this long (the mock's: the server's is its own)...
#define LOBBY_PICKED_SECS 30.0f   // ...then the maps drawn, one by one, this long
void  Lobby_Draw(float t);
float Lobby_JoinAt(void);   // seconds from the draw to joining its server: its reveal shown, a moment of ENTERING GAME

// 4. VS: how long it runs.
#define INTRO_OUT_AT 6.0f   // it goes from here...
#define INTRO_SECS   7.0f   // ...and is gone by this

// Who's in the match: you first, your side, then theirs.
typedef struct {
	char  name[40], avatar[64], cover[48];
	int   elo;
	int   uid;    // their account (0: hidden; the mock's made up, < 0: in voice only as qwl_mock voice has them)
	qbool me;
} qwl_match_player_t;
typedef struct {
	qwl_match_player_t p[MATCH_PLAYERS];
	int n, n_us;
} qwl_roster_t;

// Your team's voice on the room's portraits (qwl_match_voice.c): a teammate's
// badge and ring (slot: their place in the roster, your side first), their
// volume panel over it all; the mock's (qwl_mock voice: no relay).
void  MatchVoice_Face(qwl_rect_t face, int slot);
void  MatchVoice_Popup(void);
void  MatchVoice_Mock(qbool on);
void  MatchVoice_MockJoining(void);   // ...held joining (its spinner)
void  MatchVoice_Persist(qwl_persist_t *p);

// The lobby's pieces, the in-match view's too (qwl_match_room.c): the mode at the top left (its foot),
// the sides either side of the band gy..gy + gh, the maps' width between them, a map card's frame, the title's frame
#define LOBBY_SIDE_X     110      // a side this far in from the screen's edge
#define LOBBY_HEX_BEZEL  0x3a3f52   // a map card's frame's band, as it is (picked, white; drawn, green)
#define LOBBY_SHOT_DIM   0.55f   // a card's shot under what's on it: dimmed in the card's colour this much...
#define LOBBY_SHOT_CLEAR 0.12f   // ...hardly at all, under the pointer or the one being played
qwl_rect_t Lobby_Mode(float e, float dy);   // dy: lower than the lobby has it (PLAY's, under its nav); where it is
void  Lobby_Sides(const qwl_roster_t *ro, float gy, float gh, float e);
float Lobby_SideH(int n);   // a side of n players: its height
float Lobby_GridW(const qwl_roster_t *ro);
qwl_rect_t Lobby_CardFrame(qwl_rect_t r, const char *map, color_t bezel, float dim);   // the shot's rect: what goes on it
void  Lobby_CardSink(qwl_rect_t r);
void  Lobby_Frame(float cx, float by, float gap, qbool below, float k, color_t left, color_t right);   // about by, open over gap either side of cx (below: upside down), each half in its colour
float Lobby_BendX(float gap);   // ...how far in from the left its bend reaches
#define LOBBY_FRAME_UP   17      // ...its run over the title this far above by (qwl_match_lobby.c: measured off Overwatch's)...
#define LOBBY_FRAME_DOWN 41      // ...out at the screen's edges this far below it, stepping between at 45 degrees

// The room (qwl_match_room.c), both the match's views' between the ready
// check and its end (the lobby's vote, the game on): the sides' light at the
// edges; the band (the maps, the sides either side of it) centred under the
// mode, between its title's frame and the frame mirrored under it, each half
// in its side's colour; your team's voice a box at the foot, at the left.
typedef struct {
	float by, byb;   // the title's frame, the one under the band (Lobby_Frame's by)...
	float gy, band;  // ...the band: its top, its height
	qbool said;      // ...room for a line under it all (Room_SayY)
} qwl_room_t;
void  Room_Ground(float e);
float Room_BandMax(qwl_rect_t mode, float gap);                // the tallest band there's room for (the mode where it is, the title's frame open gap either side)
void  Room_Layout(float band, qwl_rect_t mode, float gap, qwl_room_t *L);   // a band this tall: where it all goes
void  Room_Frames(const qwl_room_t *L, float gap, float e);    // both frames, open gap either side of the middle (the title's)
float Room_TitleY(const qwl_room_t *L, float e);               // the title's middle, on its frame's middle run...
float Room_SayY(const qwl_room_t *L, float e);                 // ...and the line under it all's, on the mirror's
void  Room_Sides(const qwl_roster_t *ro, const qwl_room_t *L, float e);   // the sides on the band, your team's voice at the foot
typedef struct { char name[40]; color_t top, pants; } qwl_match_side_t;   // a side's name ("" none) and kit: shirt over pants
qwl_match_side_t Match_Side(qbool them);        // yours / theirs: a clan's name and kit, a ladder team's TEAM RED / BLUE
void MatchFx_KitFrame(qwl_rect_t slot, float radius, const qwl_match_side_t *sd);   // a portrait's frame: the side's shirt over its pants
float MatchFx_KitRadius(qwl_rect_t slot);   // ...its corners' radius (a talker's ring follows it)
color_t Match_SideColor(qbool them);            // ...its colour (the shirt's)
const qwl_roster_t *Match_Roster(void);         // the server's (Match_Session), else the mock's (the match found's size)
const qwl_roster_t *Match_RosterMock(int n);    // ...the mock's, n of them (its faces the match's: Match_Id)
const char *Lobby_FirstMap(void);               // the series' first map (drawn, else the pool's first)

// A map's result (qwl_match_after.c): who played it, how it went, where the series stands.
typedef enum { RC_FRAGS, RC_DEATHS, RC_DMG, RC_EWEP, RC_RA, RC_YA, RC_GA, RC_MH, RC_QUAD, RC_PENT, RC_RING, RC_COUNT } qwl_result_col_t;
typedef struct {
	char  name[40], avatar[64];
	int   team, stat[RC_COUNT];   // team: 1 yours, 2 theirs; a stat -1: not known (the client isn't sent it)
	qbool me;
} qwl_result_player_t;
typedef struct {
	int   n, n_us;                // players; yours (first, then theirs)
	qwl_result_player_t p[MATCH_PLAYERS];
	char  map[MAX_QPATH], side[2][40];   // the map; each side's name (1on1: the player's)
	int   map_no, maps;           // its place in the series, of...
	int   won_us, won_them;       // ...the maps each side had won before it
	char  mode[32];               // ("RANKED 1ON1")
	int   session;                // (the game's) its match
	qbool real;                   // from the game (else the mock's)
	int   winner;                 // the map's winner (1 yours, 2 theirs) as the server has it; 0: not yet (the frags say)
	qbool over;                   // the series is over after it (the server's word, else the count's)
} qwl_result_t;
int   Result_Frags(const qwl_result_t *r, int team);
qbool Result_SeriesOn(const qwl_result_t *r);   // the series goes on after this map
qbool Result_SeriesWon(const qwl_result_t *r);  // ...over: your side took it
int   Result_MapWinner(const qwl_result_t *r);  // the map's winner: 1 yours, 2 theirs, 0 a draw

// The views after a map (qwl_match_after.c), as the state runs them: it
// shows them (After_Show), keeps them told (After_Update); they tell it when
// they're done (Match_AfterDone).
typedef enum { AFTER_MAP, AFTER_FINAL, AFTER_VICTORY, AFTER_DEFEAT } qwl_after_mock_t;   // (qwl_mock) a map mid-series; the last; straight to its end, won or lost
qbool After_Up(void);
void  After_Show(const qwl_result_t *r, qbool at_victory);   // a map's result: its views from the board (or, the mock's, the victory)
void  After_Update(const qwl_result_t *r);                   // ...the server's newer word on it
void  After_Persist(qwl_persist_t *p);
void  Lobby_Persist(qwl_persist_t *p);
void  Match_AfterDone(qbool to_game);                        // (after.c) done with: mid-series, back to the game
qbool Match_NextMapUp(const char *played);                   // (after.c) the map after `played` is up

// The views after a map, t seconds into each.
void  Scoreboard_Draw(const qwl_result_t *r, float t);
void  Series_Draw(const qwl_result_t *r, float t);
void  Victory_Draw(const qwl_result_t *r, float t);
void  Progress_Draw(const qwl_result_t *r, float t);

// The flow's modals (Overwatch's): a band across the screen, the strip under
// it, opening from their middle — the ready check's, the join's.
#define MODAL_GROW_T  0.16f   // the band growing from its middle over this...
#define MODAL_IN_AT   0.20f   // ...what's in it coming in from this, over this (sliding in: QWL_ENTER_SLIDE)
#define MODAL_IN_T    0.13f
#define MODAL_STRIP_H 84      // the strip under the band
#define MODAL_SLIM_H  140     // a modal saying where you're going (ENTERING LOBBY, ENTERING GAME): its band this tall...
#define MODAL_SLIM_STRIP 28   // ...the strip under it this
void  Match_ModalBand(float cy, float h, float strip_h, qwl_rect_t *band, qwl_rect_t *strip);   // the band and its strip, h in all about cy (qwl_match_join.c; the band's middle: cy - strip_h / 2)

// 3. The modal on the way into a game: over black, t seconds up.
#define JOIN_BLACK_T 0.45f   // all under it black by then
void  Join_Draw(float t, const char *what);

// A phase's band (Overwatch's VOTE FOR A MAP, VOTE TO BAN HEROES): across the
// screen in the phase's colour, what's under it dimmed, t seconds up (what
// it sounds of: the caller's, MatchFx_Cue). Gone by secs (PHASE_SECS, as Overwatch's).
#define MATCH_HEX_PHASE 0x1584c4   // a phase you play (the vote): a deep cyan; the stakes' (the vote closed): QWL_HEX_ACCENT_DEEP
#define PHASE_SECS      2.4f
void  Match_PhaseBand(float t, float secs, const char *what, unsigned hex);

// 2b. The draw revealed (Overwatch's BAN RESULTS): the series' maps landing in
// a row one after another, quickening, the last after a beat; `was`: u as the
// frame before had it (its sounds play as u passes their moments).
void  Reveal_Draw(float u, float was, const char maps[][QWL_MAP_NAME], int n);
float Reveal_JoinAt(int n);   // seconds into it the modal comes up (all landed, a hold)

// Sounds on a view's clock: one played as the clock passes `at` (from `was`,
// where the frame before had it: MatchFx_Heard)...
#define MATCH_CUE_NONE  -1e9f   // ...a clock not heard yet...
#define MATCH_CUE_FRESH 0.3f    // ...first heard this soon after its start: from just before it (what's at 0 plays)
void  MatchFx_Cue(float was, float t, float at, qwl_snd_t s);
float MatchFx_Heard(float heard, float t);   // where it was: as last heard; not yet (or gone back: a new run), from now (or its start)

// The flow's light (qwl_match_fx.c).
void  MatchFx_Light(float x, float y, float w, float h, const char *pic, unsigned hex, float a);   // added over the screen, this strong
void  MatchFx_Blast(float x, float y, float m, float size);     // the intro's blast, m seconds in, sized by size (the intro's: the screen's height)
void  MatchFx_SideEdge(qbool right, float e);                   // a side's light along its edge of the screen (yours: the left)...
void  MatchFx_EdgeLight(qbool right, float reach, float k);     // ...the hex frames' column laid along it, reaching in this far (of the width)
void  MatchFx_MapGround(const char *map, float zoom, float e, float dim);   // a map's shot filling the screen (zoom times), a shade over it
#define MATCH_VS_ASPECT (420 / 640.0f)   // the VS mark's height over its width (vs-mark)

#endif

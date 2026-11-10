/*
QWLeague match — what the flow's views share among themselves (qwl_match.h
is what the rest of the client sees): their click ids, the sizes, who's in
the match and its sides, a map's result, the views after a map, the join
modal, the room, the light, the mocks.
*/

#ifndef QWL_MATCH_INTERNAL_H
#define QWL_MATCH_INTERNAL_H

#include "qwl_match.h"

// The flow's click ids, from its own base (QWL_HITS_FLOW, among the
// screen's in qwl_menu.h). The screen hands every click to
// Lobby_Click and MatchVoice_Click, which take theirs.
enum {
	HIT_LOBBY_PICK0 = QWL_HITS_FLOW, HIT_LOBBY_PICK_LAST = HIT_LOBBY_PICK0 + QWL_POOL_MAPS - 1,   // the lobby's map vote (qwl_match_lobby.c): a map's pick...
	HIT_LOBBY_BAN0, HIT_LOBBY_BAN_LAST = HIT_LOBBY_BAN0 + QWL_POOL_MAPS - 1,      // ...its ban...
	HIT_LOBBY_CARD0, HIT_LOBBY_CARD_LAST = HIT_LOBBY_CARD0 + QWL_POOL_MAPS - 1,   // ...and the card round them (lit under the pointer)
	HIT_MV_JOIN, HIT_MV_MIC, HIT_MV_EARS,               // your team's voice (qwl_match_voice.c): in / out, your mic, your ears...
	HIT_MV_FACE0, HIT_MV_FACE_LAST = HIT_MV_FACE0 + QWL_MM_PLAYERS - 1,   // ...a teammate's portrait: their volume...
	HIT_MV_VOL, HIT_MV_PMUTE, HIT_MV_SMUTE, HIT_MV_POPUP, HIT_MV_BACK,   // ...its slider, mute, server mute, the panel, outside it
	HIT_OUTCOME_OK, HIT_OUTCOME_DISMISS,                // a match called off, told (qwl_match_outcome.c): its OK, its DISMISS
	HIT_AFTER_NEXT, HIT_AFTER_REQUEUE                   // the series over: its summary's NEXT (the progression), REQUEUE (qwl_match_after.c)
};

#define MATCH_FACE_LINE 0.025f     // a portrait's frame, in its side's colour (the lobby's, VS's): this thin (of its slot)...
#define MATCH_FACE_GAP  0.05f      // ...this far off the portrait
#define MATCH_BEST_OF   3          // a series' maps, the server not saying (the mock's; a queue's before its match)
int   Match_SeriesMaps(void);      // the series' maps: the server's best-of, else MATCH_BEST_OF

// The match's state, as the views read it (qwl_match_state.c).
#define MATCH_FOUND_HOLD 0.7f   // a match found: PLAY lit green this long before the ready modal comes up
const qwl_mm_t *Match_Session(void);           // the server's match, while it's on (NULL: the mock's)
const qwl_mm_t *Match_SideMatch(void);         // the server's match the sides are painted from: the one on, else (its views after its last map) the one played
int          Match_Id(void);                   // the match shown: its session, else the mock's (a new one: new faces, a fresh lobby)
float        Match_StateAge(void);             // seconds in where you stand, as drawn (UI_Now)
int          Match_QueueCode(int i);           // queue i you're in (-1: none)
void         Match_Want(qwl_match_want_t w);   // the screen asked to do w on the next frame (the highest asked wins)
int          Match_PlaceWaiting(int code, const char *place, qbool continent);   // a queue's searching on a server (region id) or a continent
const char  *Match_RejoinSay(float left);      // off the match's server, `left` seconds to get back (Match_RejoinLeft): what's at stake
const char  *Match_JoinError(void);            // why the match's server couldn't be joined ("": nothing wrong)
const char  *Match_Stalled(void);              // the way in stalled: why, ESC stepping out of it ("": going as it should)...
void         Match_StepAway(void);             // ...out of it, its modal down (the queue box's RETURN: Match_QueueAct)
const char  *Match_Refused(void);              // why the server said no to something done in the match shown ("": nothing)
void         Match_AfterDone(void);            // the views after a map done with mid-series: back to the game
qbool        Match_NextMapUp(const char *played);   // the map after `played` is up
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
// the mock's (qwl_match_mock.c sets them): its queue, the way into a game on its own
qbool        Match_Mocking(void);              // a qwl_mock queue state on show (till `qwl_mock idle`)...
qbool        Match_Previewing(void);           // ...qwl_intro's way into a game on show
void         Match_MockQueue(qwl_qstate_t s, int mode, float into);   // the queue forced to s (the lobby held there) in mode's queue (-1: as it is, else the picked one), `into` seconds in already
void         Match_MockIdle(void);             // the mock's left: back to the server's queue
void         Match_IntroPreview(int mode, qbool shots, qbool hold);   // qwl_intro: as a match of mode (-1: the picked one's), screenshots through it, held once it's all in
// the servers you queue on (qwl_match_servers.c)
void         Match_WatchServers(void);         // fetched while something shows them, each frame
int          Match_QueueRegions(const char **ids, int max);   // the ones picked that can host: what the search sends
void         Match_MockServers(void);          // qwl_mock servers: production's servers, made up (dev), or back

// The mocks (qwl_match_mock.c): the sides in made-up clan kits (qwl_mock ...
// clan), what survives a reload; the progression's made-up numbers.
qbool MatchMock_Kits(void);
void  MatchMock_Persist(qwl_persist_t *p);
void  MatchMock_EndThink(void);   // every frame: qwl_mock slowmo's and end's runs (the screen asked up or down)
#define PROGRESS_FEATS 3   // the progression's feat slots
typedef struct {
	int delta;   // the match's rating's move
	struct { const char *name, *desc; int rarity; } feat[PROGRESS_FEATS];   // the feats it unlocked (rarity: RarityHex's)
	int matches, wins, frags, damage;   // the career's counts before it
	int elo;                            // your Elo after it (the series over's summary, the progression: in place of your account's)
} qwl_progress_mock_t;
extern const qwl_progress_mock_t progress_mock;

// 1. The ready modal: what survives a reload (where it stood, its entrance played).
void  Ready_Persist(qwl_persist_t *p);

// 9. A match that didn't end as a series played out, told (qwl_match_outcome.c):
// shown by the state, once a match; a newer match found, gone.
void  Outcome_Show(const qwl_mm_t *mt, qbool in_game);   // mt ended (called off, gone); in_game: its game was on
void  Outcome_Yield(int match_id);                         // match match_id found: what was said of another goes
void  Outcome_Persist(qwl_persist_t *p);

// 2. The lobby, after the ready modal: the map vote, your side and theirs
// either side of it. Drawn by the modal over its ground, `t` seconds into
// Q_LOBBY. It opens fresh for each match (Match_Id).
#define LOBBY_BAND_AT     0.3f    // VOTE FOR YOUR MAPS across it (the ready modal's ENTERING LOBBY faded: RM_FADE_T), the lobby coming in under it as it lands (dimmed till it goes), the vote opening...
#define LOBBY_VOTE_SECS   25.0f   // ...runs this long (the mock's: the server's is its own)...
#define LOBBY_PICKED_SECS 30.0f   // ...then the maps drawn, one by one, this long
#define LOBBY_BAR_W       160     // the title's bars (fuses), each, at the start (its frame runs over them: Room_Frames)
void  Lobby_Draw(float t);
float Lobby_JoinAt(void);           // seconds from the draw to joining its server: its reveal shown, a moment of ENTERING GAME
const char *Lobby_FirstMap(void);   // the series' first map (drawn, else the pool's first)
void  Lobby_Persist(qwl_persist_t *p);

// 4. VS: how long it runs.
#define INTRO_OUT_AT 6.0f   // it goes from here...
#define INTRO_SECS   7.0f   // ...and is gone by this

// Who's in the match: you first, your side, then theirs (qwl_match_roster.c).
typedef struct {
	char  name[40], avatar[64], cover[48];
	int   elo;
	int   uid;    // their account (0: hidden; the mock's made up, < 0: in voice only as qwl_mock voice has them)
	qbool me;
} qwl_match_player_t;
typedef struct {
	qwl_match_player_t p[QWL_MM_PLAYERS];
	int n, n_us;
} qwl_roster_t;
const qwl_roster_t *Match_Roster(void);         // the server's (Match_Session), else the mock's (the match found's size)
const qwl_roster_t *Match_RosterMock(int n);    // ...the mock's, n of them (its faces the match's: Match_Id)
// ...its sides: a side's name ("" none) and kit, shirt over pants
typedef struct { char name[40]; color_t top, pants; } qwl_match_side_t;
qwl_match_side_t Match_Side(qbool them);        // yours / theirs: a clan's name and kit, a ladder team's TEAM RED / BLUE
color_t Match_SideColor(qbool them);            // ...its colour (the shirt's)
// ...on the match's server: a player of the session's by their name in the
// game, your team's name there (KTX's), whether player slot i is on your side
const qwl_mm_player_t *Match_SessionPlayer(const qwl_mm_t *mt, const char *name);
void  Match_KtxTeam(char *out, size_t n);
qbool Match_SideOurs(const qwl_mm_t *mt, int i, const char *my_team);

// Your team's voice on the room's portraits (qwl_match_voice.c): a teammate's
// badge and ring (slot: their place in the roster, your side first), their
// volume panel over it all; the mock's (qwl_mock voice: no relay).
void  MatchVoice_Face(qwl_rect_t face, int slot);
void  MatchVoice_Popup(void);
void  MatchVoice_Mock(qbool on);
void  MatchVoice_MockJoining(void);   // ...held joining (its spinner)
void  MatchVoice_Persist(qwl_persist_t *p);

// The room (qwl_match_room.c), both the match's views' between the ready
// check and its end (the lobby's vote, the game on): the sides' light at the
// edges; the mode at the top left; the band (the maps, the sides either side
// of it) centred under the mode, between its title's frame and the frame
// mirrored under it, each half in its side's colour; your team's voice a box
// at the foot, at the left. A map's card in its frame.
#define ROOM_SHOT_DIM   0.55f   // a card's shot under what's on it: dimmed in the card's colour this much...
#define ROOM_SHOT_CLEAR 0.12f   // ...hardly at all, under the pointer or the one being played
#define ROOM_CARD_SLIDE 26      // a card coming in from this far down
typedef struct {
	float by, byb;   // the title's frame, the one under the band (its middle run's y)...
	float gy, band;  // ...the band: its top, its height
	qbool said;      // ...room for a line under it all (Room_SayY)
} qwl_room_t;
void  Room_Ground(float e);
qwl_rect_t Room_Mode(float e, float dy);                      // the mode at the top left, dy lower than the lobby has it (PLAY's, under its nav): where it is
float Room_SideH(int n);                                       // a side of n players: its height
float Room_GridW(const qwl_roster_t *ro);                      // the maps' width at most, between the sides' names
float Room_BandMax(qwl_rect_t mode, float gap);                // the tallest band there's room for (the mode where it is, the title's frame open gap either side)
void  Room_Layout(float band, qwl_rect_t mode, float gap, qwl_room_t *L);   // a band this tall: where it all goes
void  Room_Frames(const qwl_room_t *L, float gap, float e);    // both frames, open gap either side of the middle (the title's)
float Room_TitleY(const qwl_room_t *L, float e);               // the title's middle, on its frame's middle run...
float Room_SayY(const qwl_room_t *L, float e);                 // ...and the line under it all's, on the mirror's
void  Room_Sides(const qwl_roster_t *ro, const qwl_room_t *L, float e);   // the sides on the band, your team's voice at the foot
qwl_rect_t Room_CardFrame(qwl_rect_t r, const char *map, color_t bezel, float dim);   // a map's card: its frame, the shot in it (returned: what goes on it)...
void  Room_CardSink(qwl_rect_t r);                             // ...sunk (the vote closed, a map to come)
void  MatchFx_KitFrame(qwl_rect_t slot, float radius, const qwl_match_side_t *sd);   // a portrait's frame: the side's shirt over its pants
float MatchFx_KitRadius(qwl_rect_t slot);   // ...its corners' radius (a talker's ring follows it)

// A map's result (qwl_match_result.c): who played it, how it went, where the
// series stands — the game's (its intermission), the server's word on it, or
// the mock's — kept by the state for the views after a map.
typedef enum { RC_FRAGS, RC_DEATHS, RC_DMG, RC_EWEP, RC_RA, RC_YA, RC_GA, RC_MH, RC_QUAD, RC_PENT, RC_RING, RC_COUNT } qwl_result_col_t;
typedef struct {
	char  name[40], avatar[64];
	int   team, stat[RC_COUNT];   // team: 1 yours, 2 theirs; a stat -1: not known (the client isn't sent it)
	int   top, bottom;            // their shirt and pants as the game has them (0-13; -1: not known)
	qbool me;
} qwl_result_player_t;
typedef struct {
	int   n, n_us;                // players; yours (first, then theirs)
	qwl_result_player_t p[QWL_MM_PLAYERS];
	char  map[MAX_QPATH], side[2][40];   // the map; each side's name (1on1: the player's)
	int   map_no, maps;           // its place in the series, of...
	int   won_us, won_them;       // ...the maps each side had won before it
	char  series_map[QWL_MM_SERIES][QWL_MAP_NAME];   // the series' maps in order (`maps` of them)...
	int   series_won[QWL_MM_SERIES];                  // ...each one's winner (1 yours, 2 theirs; 0 not played)
	char  mode[32];               // ("RANKED 1ON1")
	int   session;                // (the game's) its match
	qbool real;                   // from the game (else the mock's)
	int   winner;                 // the map's winner (1 yours, 2 theirs) as the server has it; 0: not yet (the frags say)
	qbool map_forfeit;            // ...won by forfeit, not played out
	qbool over;                   // the series is over after it (the server's word, else the count's)
	char  end_title[48], end_body[128];   // the series over not played out (a forfeit): the server's words for it ("" none)
	int   elo_delta;              // the series over: your rating's move...
	qbool elo_known;              // ...if the server's said it
	float qwlr;                   // the series over: your QWLR over it (< 0: not known; the demos' analysis brings it)
} qwl_result_t;
// (qwl_mock) a map mid-series; the series over, won, lost, or won by forfeit
typedef enum { AFTER_MAP, AFTER_VICTORY, AFTER_DEFEAT, AFTER_FORFEIT } qwl_after_mock_t;
int   Result_Frags(const qwl_result_t *r, int team);
qbool Result_SeriesOn(const qwl_result_t *r);   // the series goes on after this map
qbool Result_SeriesWon(const qwl_result_t *r);  // ...over: your side took it
int   Result_MapWinner(const qwl_result_t *r);  // the map's winner: 1 yours, 2 theirs, 0 a draw
const qwl_result_t *Result_Last(void);          // the last map's
qbool Result_FromGame(const qwl_mm_t *mt);      // a map of match mt just ended (its server's intermission): its result (false: it's had it)
void  Result_FromSession(const qwl_mm_t *mt);   // ...its series over by the server's word alone (no map's end seen): its result
void  Result_Refresh(const qwl_mm_t *mt);       // ...the session moved on: the views told
void  Result_Mock(int mode, qwl_after_mock_t kind);   // ...made up (qwl_mock score ...)
void  Result_MockDemo(int mode, qbool won);    // ...made up around a demo at its intermission (qwl_mock end; mode -1: its sides' size's)
void  Result_Persist(qwl_persist_t *p);

// The views after a map (qwl_match_after.c), as the state runs them: it
// shows them (After_Show), keeps them told (After_Update); they tell it when
// they're done (Match_AfterDone).
// A map's result: its views from the first (the series over: VICTORY /
// DEFEAT held till its NEXT, then the progression).
void  After_Show(const qwl_result_t *r);
void  After_ShowSummary(const qwl_result_t *r);   // ...the series over, its sting seen already: from its summary
void  After_Update(const qwl_result_t *r);        // ...the server's newer word on it
void  After_Persist(qwl_persist_t *p);

// The views after a map, t seconds into each.
void  Scoreboard_Draw(const qwl_result_t *r, float t);
void  Series_Draw(const qwl_result_t *r, float t);
void  Victory_Draw(const qwl_result_t *r, float t);   // the series over: VICTORY / DEFEAT, then its summary (all of the screen)
void  Victory_Summary(const qwl_result_t *r, float t);   // ...its summary on its own, out of black (its sting seen already)
// ...before it (for now only the mocks': qwl_mock slowmo, end): the sting
// over the game's end, the game going on under it (the screen down); both
// sides lined up (all of the screen); the play of the game over its replay
// through p's eyes (the screen down), LINEUP_SECS / POTG_SECS long.
#define POTG_SECS   12.0f
#define LINEUP_SECS 9.0f
void  Victory_Overlay(qbool won, float t);
void  Potg_Draw(const qwl_result_player_t *p, float t);
void  Lineup_Draw(const qwl_result_t *r, float t);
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

// 3. The modal on the way into a game: over black, t seconds up; `why`, on
// its strip, what's gone wrong (NULL or "": nothing).
#define JOIN_BLACK_T 0.45f   // all under it black by then
void  Join_Draw(float t, const char *what, const char *why);

// A phase's band (Overwatch's VOTE FOR A MAP, VOTE TO BAN HEROES): across the
// screen in the phase's colour (one you play, the vote: QWL_HEX_PHASE; the
// stakes', the vote closed: QWL_HEX_ACCENT_DEEP), what's under it dimmed, t
// seconds up (what it sounds of: the caller's, MatchFx_Cue). Gone by secs
// (PHASE_SECS, as Overwatch's).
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
void  MatchFx_CueMap(float was, float t, float at, const char *map);   // ...the announcer saying map's name (UI_SoundMap)
float MatchFx_Heard(float heard, float t);   // where it was: as last heard; not yet (or gone back: a new run), from now (or its start)

// The flow's light (qwl_match_fx.c).
void  MatchFx_Light(float x, float y, float w, float h, const char *pic, color_t c, float a);   // added over the screen, this strong
void  MatchFx_Blast(float x, float y, float m, float size);     // the intro's blast, m seconds in, sized by size (the intro's: the screen's height)
void  MatchFx_SideEdge(qbool right, float e);                   // a side's light along its edge of the screen (yours: the left)...
void  MatchFx_EdgeLight(qbool right, float reach, float k);     // ...the hex frames' column laid along it, reaching in this far (of the width)
void  MatchFx_MapGround(const char *map, float zoom, float e, float dim);   // a map's shot filling the screen (zoom times), a shade over it
#define MATCH_VS_ASPECT (420 / 640.0f)   // the VS mark's height over its width (vs-mark)

#endif

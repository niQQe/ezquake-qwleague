/*
QWLeague match — what the flow's views share among themselves (qwl_match.h
is what the rest of the client sees): their click ids, the sizes, who's in
the match and its sides, a map's result, the views after a map, the join
modal, the room, the light, the mocks.
*/

#ifndef QWL_MATCH_INTERNAL_H
#define QWL_MATCH_INTERNAL_H

#include "qwl_match.h"

#define ROOM_CTL_MAX 4   // the game's controls at most (qwl_match_room.c)

// The flow's click ids, from its own base (QWL_HITS_FLOW, among the
// screen's in qwl_menu.h). The screen hands every click to
// Lobby_Click and MatchVoice_Click, which take theirs.
enum {
	HIT_LOBBY_PICK0 = QWL_HITS_FLOW, HIT_LOBBY_PICK_LAST = HIT_LOBBY_PICK0 + QWL_POOL_MAPS - 1,   // the lobby's map vote (qwl_match_lobby.c): a map's pick...
	HIT_LOBBY_BAN0, HIT_LOBBY_BAN_LAST = HIT_LOBBY_BAN0 + QWL_POOL_MAPS - 1,      // ...its ban...
	HIT_LOBBY_CARD0, HIT_LOBBY_CARD_LAST = HIT_LOBBY_CARD0 + QWL_POOL_MAPS - 1,   // ...and the card round them (lit under the pointer)
	HIT_MV_JOIN, HIT_MV_MIC, HIT_MV_EARS,               // your team's voice (qwl_match_voice.c): in / out, your mic, your ears...
	HIT_MV_DISCORD,                                     // ...its Discord channel...
	HIT_MV_FACE0, HIT_MV_FACE_LAST = HIT_MV_FACE0 + QWL_MM_PLAYERS - 1,   // ...a teammate's portrait: their volume...
	HIT_MV_VOL, HIT_MV_PMUTE, HIT_MV_SMUTE, HIT_MV_POPUP, HIT_MV_BACK,   // ...its slider, mute, server mute, the panel, outside it
	HIT_OUTCOME_OK, HIT_OUTCOME_DISMISS,                // a match called off, told (qwl_match_outcome.c): its OK, its DISMISS
	HIT_OFFER_ALLOW, HIT_OFFER_DECLINE,                 // a raise of your max ping offered (qwl_match_offer.c): yes, no
	HIT_OV_QUEUE, HIT_OV_CANCEL,                        // an official game of yours near (qwl_match_overlap.c): QUEUE ANYWAY, CANCEL
	HIT_AFTER_NEXT, HIT_AFTER_REQUEUE, HIT_AFTER_REPORT, HIT_AFTER_POTG,  // the series over's buttons (qwl_match_after.c)
	HIT_VETO0, HIT_VETO_LAST = HIT_VETO0 + QWL_POOL_MAPS - 1,   // an arranged match's veto (qwl_match_veto.c): a map's PICK / BAN
	HIT_AR_ANTILAG, HIT_AR_SERVER, HIT_AR_LEAVE,               // ...its lobby's controls (qwl_match_arranged.c)...
	HIT_AR_SHUT, HIT_AR_YES, HIT_AR_NO,                        // ...their dialog's: shut, its answers...
	HIT_AR_ASK_SWAP_YES, HIT_AR_ASK_SWAP_NO, HIT_AR_ASK_AL_YES, HIT_AR_ASK_AL_NO,   // ...a question to you's card: its answers...
	HIT_AR_REGION0, HIT_AR_REGION_LAST = HIT_AR_REGION0 + QWL_REGIONS - 1,   // ...a server to swap to
	HIT_RM_LEAVE,                                              // ...LEAVE LOBBY on its ready check (qwl_match_ready.c)
	HIT_RT_CHANGE, HIT_RT_BACK,                                // how you connect (qwl_match_room.c): CHANGE, outside its list...
	HIT_RT0, HIT_RT_LAST = HIT_RT0 + QWL_MM_ROUTES - 1,        // ...a route in it
	HIT_RC0, HIT_RC_LAST = HIT_RC0 + ROOM_CTL_MAX - 1,         // the game's controls (qwl_match_room.c): one of KTX's...
	HIT_RC_LOBBY, HIT_RC_YES, HIT_RC_NO,                       // ...a Custom round's BACK TO LOBBY, its question's answers
	HIT_LC_PANEL, HIT_LC_LIST, HIT_LC_FIELD, HIT_LC_SEND,      // the lobby's chat (qwl_match_chat.c): its panel, list, field, send...
	HIT_LC_TEAM, HIT_LC_ALL,                                   // ...its tabs
	HIT_FLOW_END
};
typedef char flow_hits_fit[HIT_FLOW_END <= QWL_HITS_FLOW + 1000 ? 1 : -1];   // the flow's ids stay in its own thousand

#define MATCH_FACE_LINE 0.025f     // a portrait's frame, in its side's colour (the lobby's, VS's): this thin (of its slot)...
#define MATCH_FACE_GAP  0.05f      // ...this far off the portrait
#define MATCH_BEST_OF   3          // a series' maps, the server not saying (the mock's; a queue's before its match)
int   Match_SeriesMaps(void);      // the series' maps: the server's best-of, else MATCH_BEST_OF

// An arranged match (a tournament fixture's, a clan prac's; its lobby joined,
// not queued for: qwl_match_arranged.c). Its name in the mode's place (the
// tournament's, else PRACTICE <mode>) and its sides' ("A  VS  B"), "" when
// the match on isn't one; its lobby's controls along the room's top right
// (dy: lower than the lobby has them, as Room_Mode's), and their dialogs over
// the view (each a view's last). The veto in its lobby (qwl_match_veto.c):
// its body, t seconds into Q_LOBBY.
const qwl_mm_t *Arranged_Session(void);   // the match on, an arranged one (NULL: not one); qwl_mock veto's made-up one
qbool       Match_Arranged(void);
const char *Arranged_Title(void);
const char *Arranged_Versus(void);
qbool       Arranged_Tournament(void);   // ...the match on a fixture's, its tournament named (the mock's too)
// ...its tournament's name as its title at (x, y) (MatchFx_TourTitle): its bottom; its width in *w
float       Arranged_Lockup(float x, float y, float *w);
// ...its controls drawn: their left edge (none: the room's right, CW - ROOM_SIDE_X)
float       Arranged_Controls(float dy, float e);
// ...where it's played under them, the questions waiting on you a card each under that (a view's last but its dialogs)
void        Arranged_Asks(float dy, float e);
void        Arranged_Leave(qwl_rect_t r, float e);   // ...LEAVE LOBBY, red, at r's right, centred down it
void        Arranged_DrawDialogs(void);
qbool       Arranged_Click(int id);
qbool       Arranged_Key(int key);   // a dialog up: it has the keys (ESC shuts it)
qbool       Arranged_DialogUp(void); // ...one's up (what else takes keys gives way to it)
void        Arranged_Mock(void);          // qwl_mock veto: its made-up fixture's lobby, for the mock's match (Match_MockQueue first)
void        Arranged_Persist(qwl_persist_t *p);   // ...kept across a live reload
qbool       Arranged_MockVeto(int i);     // ...map i picked or banned on your turn there (false: not the mock's, nothing done)
void        Arranged_MockThink(void);     // ...each frame: the other captain's turn taken
void        Veto_Draw(float t);
qbool       Veto_Click(int id);

// The match's state, as the views read it (qwl_match_state.c).
#define MATCH_FOUND_HOLD 0.7f   // a match found: PLAY lit green this long before the ready modal comes up
const qwl_mm_t *Match_Session(void);           // the server's match, while it's on (NULL: the mock's)
const qwl_mm_t *Match_SideMatch(void);         // the server's match the sides are painted from: the one on, else (its views after its last map) the one played
int          Match_Id(void);                   // the match shown: its session, else the mock's (a new one: new faces, a fresh lobby)
float        Match_StateAge(void);             // seconds in where you stand, as drawn (UI_Now)
int          Match_QueueCode(int i);           // queue i you're in (-1: none)
void         Match_Want(qwl_match_want_t w);   // the screen asked to do w on the next frame (the highest asked wins)
int          Match_ContinentWaiting(int code, const char *continent);   // a queue's searching on a continent
const char  *Match_RejoinSay(float left);      // off the match's server: what's at stake (left: Match_RejoinLeft's; -1 not known)
const char  *Match_JoinError(void);            // why the match's server couldn't be joined ("": nothing wrong)
const char  *Match_Stalled(void);              // the way in stalled: why, ESC stepping out of it ("": going as it should)...
qbool        Match_StepAway(void);             // ...out of it, or of the ready check once you're ready: its modal down, back in
                                              // your game, else the menu (false: not now; the queue box's RETURN: Match_QueueAct)
const char  *Match_Refused(void);              // why the server said no to something done in the match shown ("": nothing)
void         Match_AfterDone(void);            // the views after a map done with mid-series: back to the game
void         Match_AfterSwitched(void);        // ...run to their end, the next map up: it's presented, then the game
qbool        Match_NextMapUp(const char *played);   // the map after `played` is up
// KTX's epilogue on, in your game or the one watched: the series over, its
// game going on a few seconds more, slowed, before the intermission, for the
// players on this client (serverinfo qwl_epilogue: its seconds; those on any
// other are in KTX's intermission at once).
qbool        Match_Epilogue(void);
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
qbool        Match_Previewing(void);           // ...qwl_intro's way into a game on show (qwl_match_state_intro.c)...
int          Match_IntroMode(void);            // ...as a match of this mode (-1: not on, or the picked one's)
void         Match_MockQueue(qwl_qstate_t s, int mode, float into);   // the queue forced to s (the lobby held there) in mode's queue (-1: as it is, else the picked one), `into` seconds in already
void         Match_MockIdle(void);             // the mock's left: back to the server's queue
void         Match_IntroPreview(int mode, qbool shots, qbool hold);   // qwl_intro: as a match of mode (-1: the picked one's), screenshots through it, held once it's all in
void         Match_IntroPreviewMap(int mode, qbool hold);             // qwl_intro map: a further map of a series presented instead
void         Match_NewMockMatch(void);         // (mock) a match of its own: new faces, a fresh lobby
void         Match_MockPaused(qbool on);       // qwl_mock paused [off]: matchmaking paused, made up, or no longer
// The way into a match's game (qwl_match_state_intro.c), as the state drives
// it: its game loaded for `session` (seen: the screen wasn't up, so none to
// show); a further map of its series up after the switch (that map presented:
// no VS, no sides, Match_IntroSwitched says the one running is such a one);
// each frame; what survives a reload.
void         Match_IntroBegin(int session, qbool seen);
void         Match_IntroNextMap(void);
qbool        Match_IntroSwitched(void);
void         Match_IntroThink(void);
void         Match_IntroPersist(qwl_persist_t *p);
// where you're matched (qwl_match_servers.c)
void         Match_MockServers(qbool on);      // qwl_mock servers [off]: production's servers, made up (dev), or back

// The mocks (qwl_match_mock.c): the sides in made-up clan kits (qwl_mock ...
// clan), what survives a reload; the progression's made-up numbers.
qbool MatchMock_Kits(void);
qbool MatchMock_KitsBlack(void);   // ...with black in them (qwl_mock ... clan black)
void  MatchMock_Persist(qwl_persist_t *p);
// every frame: a queue state asked for later (qwl_mock found 5) forced once it's time; qwl_mock score's game up: its views
void  MatchMock_LaterThink(void);
void  MatchMock_EndThink(void);   // every frame: qwl_mock end's game and potg's report, till the end's run takes over
typedef struct {
	int delta;   // the match's rating's move
	int elo;     // your Elo after it (the series over's summary)
} qwl_progress_mock_t;
extern const qwl_progress_mock_t progress_mock;
int MatchMock_Elo(void);   // the mock's Elo after the match (progress_mock's; qwl_mock victory rankup: over a tier's line)
// qwl_mock victory placement / placed: the mock's series one of your placement games, your last one
typedef enum { MOCK_PLACEMENT_NONE, MOCK_PLACEMENT_GAME, MOCK_PLACEMENT_LAST } qwl_mock_placement_t;
qwl_mock_placement_t MatchMock_Placement(void);
// The progression's numbers (qwl_match_progress.c draws them): your mastery
// families — the career's, then the arsenal's (a weapon's kills) — as each
// stood before the match and what it added, and the achievements it unlocked
// (achs_pending: its demos still being read, more may come); error: why what
// it's read from didn't come ("" it did, or is still coming).
#define PROGRESS_ACHS 3
typedef struct {
	char id[24], name[32];
	int  before, gained, tier_count;
	struct { int threshold, rarity; } tiers[QWL_FAM_TIERS];   // (rarity: RarityColor's)
} qwl_progress_fam_t;
typedef struct {
	int   n_fams;
	qwl_progress_fam_t fam[QWL_FAM_MAX];
	int   n_achs;
	struct { char id[32], name[40], desc[112]; int rarity; } ach[PROGRESS_ACHS];
	qbool achs_pending;
	char  error[QWL_ERROR_LEN];
} qwl_progress_t;
void  MatchMock_Progress(qwl_progress_t *p, qbool won);   // the mock's: made up (qwl_mock progress's achievements, as many as it asked)

// 1. The ready modal: what survives a reload (where it stood, its entrance played).
void  Ready_Persist(qwl_persist_t *p);

// 9. A match that didn't end as a series played out, told (qwl_match_outcome.c):
// shown by the state, once a match; a newer match found, gone.
void  Outcome_Show(const qwl_mm_t *mt, qbool in_game);   // mt ended (called off, gone); in_game: its game was on
void  Outcome_Yield(int match_id);                         // match match_id found: what was said of another goes
void  Outcome_Persist(qwl_persist_t *p);

// A raise of your max ping offered (qwl_match_offer.c).
void  Offer_Mock(void);   // qwl_mock capoffer: a made-up one, while the mock searches (Match_MockQueue first)
void  Offer_Persist(qwl_persist_t *p);

// An official game of yours near (qwl_match_overlap.c): a search's start
// asked about first, the ready check's line. Main thread.
void  Match_QueueStart(int code);           // a search begun in queue code, not asked (Match_QueueToggle's idle press)
// Queue code pressed idle: true, asked (QUEUE ANYWAY starts it); false,
// nothing near (or queued anyway for it already).
qbool Overlap_Ask(int code);
qbool Overlap_Line(char *dst, size_t n);    // the ready check's line to dst: false, nothing near (dst untouched)
void  Overlap_Mock(void);                   // qwl_mock overlap: a made-up game near, till the mock's left (Match_MockQueue first)
void  Overlap_Persist(qwl_persist_t *p);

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
// The lobby's chat (qwl_match_chat.c), drawn in the lobby (the vote's, the
// veto's) `e` of the way in (none: not drawn), over it all, moving nothing: a
// panel in the bottom row's middle (the queue box's place, between your
// voice and HOW YOU CONNECT), standing up from the row's foot
// (Room_LobbyRowY) no higher than clear_y lets it (Room_FootY: what's over it
// ends there), a little room for its lines at the least; its clicks (false:
// not theirs).
void  LobbyChat_Draw(float clear_y, float e);
qbool LobbyChat_Click(int id);

// 4. VS: how long it runs.
#define INTRO_OUT_AT 6.0f   // it goes from here...
#define INTRO_SECS   7.0f   // ...and is gone by this
#define INTRO_MAP_OUT_AT 4.0f   // a further map of the series presented (no VS, no sides: shorter): it goes from here...
#define INTRO_MAP_SECS   5.0f   // ...and is gone by this

// Who's in the match: you first, your side, then theirs (qwl_match_roster.c).
typedef struct {
	char  name[40], avatar[64], cover[48];
	int   elo;
	qbool ranked;   // past placement in the mode (else its elo is provisional: never shown)
	int   uid;    // their account (0: hidden; the mock's made up, < 0: in voice only as qwl_mock voice has them)
	qbool me;
	qbool captain;   // an arranged match's: their side's match captain (who holds its veto)
} qwl_match_player_t;
typedef struct {
	qwl_match_player_t p[QWL_MM_PLAYERS];
	int n, n_us;
} qwl_roster_t;
const qwl_match_frame_t *Match_Frame(void);     // what the screen last handed in (Match_SetFrame)
const qwl_roster_t *Match_Roster(void);         // the server's (Match_Session), else the mock's (the match found's size)
const qwl_roster_t *Match_RosterMock(int n);    // ...the mock's, n of them (its faces the match's: Match_Id)
// ...its sides: a side's name ("" none) and kit, shirt over pants, as lights;
// QW's black (16) is no light: `top_black` / `pants_black` say it is one, its
// colour here a lit grey for what can only be lit (a frame, a dot), while a
// view that can show black does (MatchFx_KitText, the series' glow);
// `ladder`: a ladder's team, named by its colour (RED / BLUE)
typedef struct { char name[40]; color_t top, pants; qbool top_black, pants_black, ladder; } qwl_match_side_t;
qwl_match_side_t Match_Side(qbool them);        // yours / theirs: a clan's name and kit, a ladder team's RED / BLUE
const char *Match_MockSideName(qbool them);     // ...a mocked team game's, by name (qwl_mock's result)
const char *Match_WatchedSideName(const qwl_live_t *w, int team);   // ...a watched game's side 1 / 2: its clan's, RED / BLUE ("": a duel's)
color_t Match_SideColor(qbool them);            // ...its colour (the shirt's)
// ...on the match's server: your team's name there (KTX's), whether player
// slot i is on your side (who's in it: Match_SlotPlayer, qwl_match.h); on a
// stream or in a demo too: whether slot i is account user_id (0: not known),
// by name when that can't be told
qbool Match_SlotIs(int i, int user_id, const char *name);
void  Match_KtxTeam(char *out, size_t n);
qbool Match_SideOurs(const qwl_mm_t *mt, int i, const char *my_team);

// Your team's voice on the room's portraits (qwl_match_voice.c): a teammate's
// badge and ring (slot: their place in the roster, your side first), their
// volume panel over it all; the mock's (qwl_mock voice: no relay).
void  MatchVoice_Face(qwl_rect_t face, int slot);
void  MatchVoice_Popup(void);
void  MatchVoice_Mock(qbool on);
void  MatchVoice_MockJoining(void);   // ...held joining (its spinner)
void  MatchVoice_MockChurn(void);     // ...in, your last teammate dropping out and back (the join / leave cues)
void  MatchVoice_Persist(qwl_persist_t *p);

// The room (qwl_match_room.c), both the match's views' between the ready
// check and its end (the lobby's vote, the game on): the sides' light at the
// edges; the mode at the top left; the band (the maps, the sides either side
// of it) centred under the mode, between its title's frame and the frame
// mirrored under it, each half in its side's colour; your team's voice a box
// in the bottom row, left of the queue box's place. A map's card in its frame.
// the room's: a side this far in from the screen's edge (the mode over yours; an arranged match's controls in from the right)...
#define ROOM_SIDE_X     110
#define ROOM_SIDE_SLIDE 40      // ...sliding in from this far out
#define ROOM_VOICE_H    74      // the bottom row (your team's voice, under your side; HOW YOU CONNECT): this tall...
#define ROOM_MODE_Y    16      // ...the mode this far under the bar (qwl_match_room.c's ROOM_MODE_*)
#define ROOM_SHOT_DIM   0.55f   // a card's shot under what's on it: dimmed in the card's colour this much...
#define ROOM_SHOT_CLEAR 0.12f   // ...hardly at all, under the pointer or the one being played
#define ROOM_CARD_SLIDE 26      // a card coming in from this far down
typedef struct {
	float by, byb;   // the title's frame, the one under the band (its middle run's y)...
	float gy, band;  // ...the band: its top, its height
	qbool said;      // ...room for a line under it all (Room_SayY)
	float row_y;     // the bottom row's top (your voice, HOW YOU CONNECT, LEAVE LOBBY): the queue box's level, the lobby's lower
} qwl_room_t;
void  Room_Ground(float e);
qwl_rect_t Room_Mode(float e, float dy);                      // the mode at the top left, dy lower than the lobby has it (PLAY's, under its nav): where it is
float Room_SideH(int n);                                       // a side of n players: its height
float Room_GridW(const qwl_roster_t *ro);                      // the maps' width at most, between the sides' names
float Room_BandMax(qwl_rect_t mode, float gap);                // the tallest band there's room for (the mode where it is, the title's frame open gap either side)
void  Room_Layout(float band, qwl_rect_t mode, float gap, qwl_room_t *L);   // a band this tall: where it all goes
float Room_LobbyRowY(void);   // the lobby's bottom row's top (its chat in the queue box's place): down by the page's foot
void  Room_Frames(const qwl_room_t *L, float gap, float e);    // both frames, open gap either side of the middle (the title's)
float Room_TitleY(const qwl_room_t *L, float e);               // the title's middle, on its frame's middle run...
float Room_SayY(const qwl_room_t *L, float e);                 // ...and the line under it all's, on the mirror's...
float Room_FootY(const qwl_room_t *L);                         // ...its foot at rest (none: the band's), kept clear from under
void  Room_Sides(const qwl_roster_t *ro, const qwl_room_t *L, float e);   // the sides on the band, your team's voice in the bottom row
// The game's controls (the room's, the game on, qwl_match_room.c): what KTX
// lets you do in it, and a Custom round's captain's BACK TO LOBBY (asked
// first); their clicks and the question's keys (false: not theirs). The
// mock's game (qwl_mock ingame's words): its phase, paused, a player gone,
// you ready, a Custom round of yours (BACK TO LOBBY); nothing is sent.
typedef struct { qbool on; qwl_ktx_t phase; qbool paused, timeout, ready, custom; } room_mock_t;
void  Room_MockControls(const room_mock_t *g);
qbool Room_ControlsClick(int id);
qbool Room_ControlsKey(int key);
void  Room_Route(const qwl_room_t *L, float e);   // how you connect (the lobby's: a choice of routes), right of the queue box's place...
void  Room_RoutePicker(void);      // ...its list of routes, over it all, while it's open...
qbool Room_RouteClick(int id);     // ...their clicks (false: not theirs)
qwl_rect_t Room_CardFrame(qwl_rect_t r, const char *map, color_t bezel, float dim);   // a map's card: its frame, the shot in it (returned: what goes on it)...
void  Room_CardSink(qwl_rect_t r);                             // ...sunk (the vote closed, a map to come)
void  MatchFx_KitFrame(qwl_rect_t slot, float radius, const qwl_match_side_t *sd);   // a portrait's frame: the side's shirt over its pants
// A side's name in its kit, in r's middle row: the shirt's colour, the same
// text again under it (a little down and right, solid) in the pants'. Black
// is black: a black shirt's name black, white under it (whatever its pants:
// so it reads); black pants' copy black. A kit of one colour that isn't black
// (a ladder team's, a duel's side): as t is, no more.
void  MatchFx_KitText(qwl_rect_t r, qwl_text_t t, qwl_halign_t ha, const qwl_match_side_t *sd, const char *s);
float MatchFx_KitRadius(qwl_rect_t slot);   // ...its corners' radius (a talker's ring follows it)

// A map's result (qwl_match_result.c): who played it, how it went, where the
// series stands — the game's (its intermission), the server's word on it, or
// the mock's — kept by the state for the views after a map.
typedef enum { RC_FRAGS, RC_DEATHS, RC_DMG, RC_EWEP, RC_RA, RC_YA, RC_GA, RC_MH, RC_QUAD, RC_PENT, RC_RING, RC_COUNT } qwl_result_col_t;
typedef struct {
	char  name[40], avatar[64];
	char  username[40];           // their account's ("": not one of the session's, a bot)
	int   team, stat[RC_COUNT];   // team: 1 yours, 2 theirs; a stat -1: not known (not sent; frags always are, below 0 too)
	int   top, bottom;            // their shirt and pants as the game has them (0-13; -1: not known)
	qbool me;
} qwl_result_player_t;
typedef struct {
	int   n, n_us;                // players; yours (first, then theirs)
	qwl_result_player_t p[QWL_MM_PLAYERS];
	char  map[MAX_QPATH], side[2][40];   // the map; each side's name (1on1: the player's)
	int   map_no, maps;           // its place in the series, of...
	int   bestof;                 // (the series' maps as the server has it, 0 not said: `maps` is what's drawn)
	qbool fixed;                  // all its maps played (a Game of N), not to a clinch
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
	int   elo;                    // your Elo in the series' own mode as last said (over: after it; 0: not said)
	int   elo_delta;              // the series over: your rating's move...
	qbool elo_known;              // ...if the server's said it
	qbool quick_play;             // a Quick Play game: no rating at stake (none to wait for)
	qbool placement;              // one of your placement games: your points hidden, no tier, no rank-up (the web's)...
	qbool placement_done;         // ...your last one: where your rank is decided
	float qwlr;                   // the series over: your QWLR over it (< 0: not known; the demos' analysis brings it)
	int   report;                 // ...its match report (MatchReport_Open; 0: none: not in yet, or a mock's without one)
	int   map_report;             // this map's own (a series' map: its stats while the series goes on; 0: not in yet)
	qbool watch;                  // a match watched on its stream (qwl_match_watch.c): neither side yours, side 1 the left
} qwl_result_t;
// (qwl_mock) a map mid-series; the series over, won, lost, or won by forfeit
typedef enum { AFTER_MAP, AFTER_VICTORY, AFTER_DEFEAT, AFTER_FORFEIT } qwl_after_mock_t;
int   Result_Frags(const qwl_result_t *r, int team);
qbool Result_SeriesOn(const qwl_result_t *r);   // the series goes on after this map
qbool Result_SeriesWon(const qwl_result_t *r);  // ...over: your side took it
int   Result_MapWinner(const qwl_result_t *r);  // the map's winner: 1 yours, 2 theirs, 0 a draw
const qwl_result_t *Result_Last(void);          // the last map's
void  Result_Watched(const qwl_result_t *r);    // ...a watched series' last (qwl_match_watch.c: its end's run, the players')
void  Result_SetReport(int id);                 // ...its report found since (its highlights': id > 0), its board's stats to come from
qbool Result_FromGame(const qwl_mm_t *mt);      // a map of match mt just ended (its server's intermission): its result (false: it's had it)
void  Result_FromSession(const qwl_mm_t *mt);   // ...its series over by the server's word alone (no map's end seen): its result
void  Result_Refresh(const qwl_mm_t *mt);       // ...the session moved on: the views told
void  Result_Mock(int code, qwl_after_mock_t kind);   // ...made up (qwl_mock score ...)
void  Result_MockReport(const qwl_matchrep_t *mr, qbool won);   // ...a past series as its report has it (the mocks; won: yours its winners)
qbool Result_SameName(const char *a, const char *b);   // two players' names the same, colours and case aside
void  Result_SortSides(qwl_result_t *r);          // each side's players by frags (side 1's first, then side 2's, as they stand)
// ...its series' report onto it: the map's numbers, your QWLR; or its map's
// own (map_report: the numbers alone). False: neither's, or not in.
qbool Result_ApplyReport(const qwl_matchrep_t *mr);
// A report's numbers for r's map onto r's rows (a watched one's: its own
// result); false when the report isn't in or hasn't that map.
qbool Result_ReportStats(qwl_result_t *r, const qwl_matchrep_t *mr);
void  Result_Persist(qwl_persist_t *p);

// The views after a map (qwl_match_after.c), as the state runs them: it
// shows them (After_Show), keeps them told (After_Update); they tell it when
// they're done (Match_AfterDone).
// A map's result: its views from the first (the series over: VICTORY /
// DEFEAT held till its NEXT, then the progression).
void  After_Show(const qwl_result_t *r);
void  After_Update(const qwl_result_t *r);        // ...the server's newer word on it
void  After_ShowProgress(const qwl_result_t *r);  // ...the series over, straight to its progression (its summary seen)
// The series over, from its end on (the end's run): the sting over its game
// (in_game: its end seen there; slow: the game slowed under it — the mock's
// local one by the client, a real one by KTX's epilogue — the mouse too), its
// final board on a screen of its own, the line-up (lineup), its play of the
// game, then its views (from its summary, the sting seen). session: its
// match (its play of the game's).
typedef struct { int session; qbool in_game, slow, lineup; } after_end_t;
void  After_End(const after_end_t *how);
void  After_EndThink(void);   // every frame
void  After_EndStop(void);    // out of it, wherever it's got to (the mocks' next command)
qbool After_EndUp(void);
qbool After_PotgLate(void);   // its play of the game in after the run went on without it: the progression's button for it
void  After_Persist(qwl_persist_t *p);

// The views after a map, t seconds into each.
void  Scoreboard_Draw(const qwl_result_t *r, float t);
void  Scoreboard_DrawStill(const qwl_result_t *r);   // ...all of it there at once (TAB over the game's end)
void  Series_Draw(const qwl_result_t *r, float t);
void  Victory_Draw(const qwl_result_t *r, float t);   // the series over: VICTORY / DEFEAT, then its summary (all of the screen)
void  Victory_Summary(const qwl_result_t *r, float t);   // ...its summary on its own, out of black (its sting seen already)
// ...its top left's mode and word (not its series), in by e: the progression
// keeps them. A promotion on its summary still to land, t into Victory_Draw /
// Victory_Summary: its way on held back till then.
void  Victory_Word(const qwl_result_t *r, float e);
qbool Victory_Holds(const qwl_result_t *r, float t);
qbool Victory_SummaryHolds(const qwl_result_t *r, float t);
// Its summary and a promotion on it (qwl_match_victory.c, qwl_match_rankup.c):
// where the emblem stands, when the count runs; your Elo as it moves — where
// it was, what it moved by (the server not having said: nothing), where it's
// got to k (0..1) of the way, its end the result's (its mode's).
#define SU_EMBLEM     210     // your tier's emblem this big, its middle this far down (of the height)...
#define SU_EMBLEM_Y   0.39f
#define SU_TIER_PX    40      // ...its name under it this big
#define SU_COUNT_AT   0.7f    // this series' part of your Elo counting in from here (the summary's seconds), over this
#define SU_COUNT_T    1.3f
typedef struct {
	int before, delta, shown;
	float pos;                 // ...where it's got to, between points (the bar glides on it: the count ticks)
	qbool known;
} victory_elo_t;
victory_elo_t Victory_Elo(const qwl_result_t *r, float k);
typedef struct {
	qbool on;           // the count crosses into a higher tier
	int   from, to;     // the tiers (tiers[]' indexes: the higher, the lower)
	int   line;         // the new tier's first point
	float at, blast;    // the count reaching the line (the wind-up from there), the blast (the summary's seconds)
} rankup_t;
// The promotion's look on the summary, s into it: the emblem's size (landing),
// its tremble (px aside), how much its light's drawn off; the bar's flash;
// when the way on comes; whether the tier's name is the promotion's to slam
// in (the summary's own not drawn).
typedef struct { float scale, dx, dim, flash, way_on; qbool slams_name; } rankup_look_t;
victory_elo_t Rankup_Count(const qwl_result_t *r, float s, rankup_t *ru);   // your Elo s in, *ru its promotion (on: false when none)
void  Rankup_Look(const rankup_t *ru, float s, rankup_look_t *out);
void  Rankup_Under(const rankup_t *ru, float s);   // under the emblem: its cues, the room's tint
void  Rankup_Over(const rankup_t *ru, float s);    // over it: the wind-up, the blast, RANK UP and the tier's name
qbool Rankup_Holds(const qwl_result_t *r, float s);   // a promotion still to land, s in
// ...before it (the end's run, After_End): the sting over the game's end,
// the game going on under it (the screen down); both sides lined up (all of
// the screen, LINEUP_SECS long); the play of the game over its replay through
// the eyes of the player so named (the screen down), secs long.
#define LINEUP_SECS 9.0f
void  Victory_Overlay(qbool won, float t);
// ...the sting for one watching (qwl_match_watch.c): the winner named (word,
// "RED WINS", its first `lead` characters, the name, in white), the rest in
// c, a win's light; its hit `hit` (QWL_SND_VICTORY; a draw's
// QWL_SND_STING_BASS: the sub-bass alone).
void  Victory_OverlayNamed(const char *word, int lead, color_t c, qwl_snd_t hit, float t);
void  Potg_Draw(const char *name, float t, float secs);
void  Lineup_Draw(const qwl_result_t *r, float t);
// The progression, t seconds in; all of it played out by PROGRESS_SHOW_T
// (ENTER / SPACE: there at once).
#define PROGRESS_SHOW_T 7.5f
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
// The series over's buttons along the screen's foot, centred, e of the way in
// (rising in): n of them (at most MATCH_BUTTONS; one without a label isn't drawn;
// one off shown faint, solid, not pressable: what it opens isn't there yet).
#define MATCH_BUTTONS 3
typedef struct { int id; qwl_button_t kind; const char *label; qbool off; } match_button_t;
void  MatchFx_FootButtons(const match_button_t *b, int n, float e);
void  MatchFx_CueMap(float was, float t, float at, const char *map, int no);   // ...the announcer saying map's name (Sound_Map)
float MatchFx_Heard(float heard, float t);   // where it was: as last heard; not yet (or gone back: a new run), from now (or its start)

// The flow's light (qwl_match_fx.c).
void  MatchFx_Light(float x, float y, float w, float h, const char *pic, color_t c, float a);   // added over the screen, this strong
void  MatchFx_Blast(float x, float y, float m, float size);     // the intro's blast, m seconds in, sized by size (the intro's: the screen's height)
void  MatchFx_SideEdge(qbool right, float e);                   // a side's light along its edge of the screen (yours: the left)...
void  MatchFx_MapGround(const char *map, float zoom, float e, float dim);   // a map's shot filling the screen (zoom times), a shade over it
// A tournament's name as a match's title, L->t seconds since it came up (L's
// x, y, big, name, slug, top): the hex frames' light strobing off the
// screen's left edge behind its last words, in the tournament's colour; a
// blade of light drawn across where they stand opening into them, white-hot,
// cooling to a face paling to that colour, glowing in it; a shine through
// them now and then. Its bottom; its width in *w.
float MatchFx_TourTitle(const qwl_lockup_t *L, float *w);
#define MATCH_VS_ASPECT (420 / 640.0f)   // the VS mark's height over its width (vs-mark)

// A match watched on its stream (qwl_match_watch.c; its views: qwl_match.h):
// each frame, the stream followed and its views moved on (Match_Think; a
// match of your own found: over); the game watched, the feed's, while its
// views are up (NULL: none; the roster dresses its sides from it); qwl_mock
// watch's made-up one (over: its series' end; clans: two clans in their
// kits; report > 0, over: that recorded series' end instead, its play of
// the game and its report too); what's kept across a live reload.
void  Watch_Think(void);
const qwl_live_t *Watch_Game(void);
void  Watch_Mock(qbool over, qbool clans, int report);
void  Watch_MockNext(void);   // ...a map's end's: from just before its switch to the next map
void  Watch_Persist(qwl_persist_t *p);
// A watched series' next map presented (qwl_match_intro.c: as a further map
// of the players' is), t seconds into it (INTRO_MAP_SECS long): map, the
// stream's (or the mock's), its place after r's in the series, r's score.
void  Intro_DrawWatched(float t, const qwl_result_t *r, const char *map);
// ...the series over's sting, t seconds in: its winner named in their colours
// (level: the score), over what's there (the end run's EN_OVER, the mock's).
void  Watch_Sting(float t);

#endif

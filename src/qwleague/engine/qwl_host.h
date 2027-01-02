/*
QWLeague UI host — what the engine keeps hold of on the UI's behalf.

The engine stores pointers to registered cvars and only accepts console
commands during startup, so the UI's cvars and commands live here, in the
exe, while the UI itself (qwl_screen.c + qwl_ui.c) may live in a DLL that
is swapped while the client runs (QWL_HOT, see qwl_hot.c). Commands are
registered once and dispatched by name to Menu_QWLeague_Command().
*/
#ifndef QWL_HOST_H
#define QWL_HOST_H

extern cvar_t qwl_startui;      // open on the QWLeague screen instead of the stock menu
extern cvar_t qwl_font;         // our screens' body charset (never the player's gl_consolefont)
extern cvar_t qwl_autoshot;     // dev: walk every screen, screenshot each, quit
extern cvar_t qwl_autoshot_only;   // dev: only the screens whose shot name contains this
extern cvar_t qwl_tier_preview; // dev: show another tier than the account's
extern cvar_t qwl_fxlab;        // dev: the animated frames on show (qwl_frames.c)
extern cvar_t qwl_hexframe;     // dev: your own profile shows the Overload hex frame and its hero
extern cvar_t qwl_page_time;    // dev: freeze the page transition (secs)
extern cvar_t qwl_ui_scale;     // UI size; smaller = more room
extern cvar_t qwl_mouse_dpi;    // the mouse's DPI as the player gave it (nothing can read it): the cm/360's
extern cvar_t qwl_ambience;     // the screen's ambience: 0 off .. 1 full (never louder than at game volume 0.15)

// True while the QWLeague screen is up. The player's in-game look settings —
// gamma / contrast (often pushed bright for dark maps), r_smoothtext /
// r_smoothimages 0 — are for the 3D world and HUD; the menu shows at neutral
// gamma and with filtered art and type, and their values come back with the game.
qbool QWL_UI_NeutralGamma(void);
// v (a gamma / contrast) eased towards neutral (1) as far as it goes now: all
// the way on the screen's pages; over a replay, as far as its controls show
// (SetReplayNeutral, said each frame) — the game dims to neutral under them
// like a video player's, and comes back to the player's look as they fade.
float QWL_UI_Neutralize(float v);
void  QWL_Host_SetReplayNeutral(float n);
// The player's own gamma and contrast (v_gamma, v_contrast), bounded as the
// engine applies them.
void  QWL_Host_PlayerGamma(float *gamma, float *contrast);

// The game's scoreboard up or down (sbar.c's sb_showscores): a replay's TAB;
// whether it's up (the player's TAB too, either board).
void  QWL_Host_ShowScores(qbool show);
qbool QWL_Host_ScoresUp(void);

// The game's window brought to the front (a match found while you're in
// another window or it's minimised), as KTX's standby ending brings it up
// (match_tools.c's match_auto_unminimize): restored and raised, and, when
// Windows keeps it from the front anyway, its taskbar button flashing
// (vid_flashonactivity). Nothing when it has the focus already. Main thread.
void  QWL_Host_BringToFront(void);

// What the UI reads of the engine beyond c-standard §3's list, each through
// here. The 2D projection M_Draw sets up (menu.c's menuwidth x menuheight);
// key k's bind, "" for none or a k outside [0, QWL_HOST_KEYS) (keys.c's
// keybindings: valid till the bind changes). Main thread.
#define QWL_HOST_KEYS (UNKNOWN + 256)   // keys a bind can be on (keybindings' size)
void        QWL_Host_MenuSize(int *w, int *h);
const char *QWL_Host_Binding(int k);

// A text field of the screen has the focus: the UI says so each frame it
// draws one (UI_TextField). While it does, what's typed reaches the screen
// from SDL's text input, in the player's own keyboard layout (AltGr+2 is @
// on a Swedish one), the way the console's does, not from the engine's
// built-in US map (keys.c; in_builtinkeymap 1 keeps that).
void  QWL_Host_TextFocus(void);
qbool QWL_Host_WantsText(void);
// ...and one that takes Latin-1 too (the sign-in's: Login_Utf8 sends it as
// UTF-8, as it does a pasted one) says so each frame it draws: while it does,
// a character typed past ASCII that Latin-1 has (U+00A0-U+00FF) reaches the
// screen as its unichar (keys.c), to be kept as that byte. Elsewhere none is
// typed: the screen's fonts are ASCII. Main thread.
void  QWL_Host_TextLatin1(void);
qbool QWL_Host_WantsLatin1(void);

// The match's end in slow motion, faked: the mouse turning k times as fast
// (clamped to 0.05-1) while the UI asks for it each frame (in_sdl2.c takes
// MouseScale; 1 once it's not asked for); the local game's players (none: nothing) moving at
// this top speed, the server's and this client's prediction alike (0: the
// game's own again). The screen's views over the game at its end, while they
// ask for it each frame: the frame in neutral gamma, the 3D view under them
// still in the player's (as the flyover's); the game's own scoreboard not
// drawn (sbar.c: theirs over it). EndOverlayUp: asked for this frame or the last.
void  QWL_Host_SlowMouse(float k);
float QWL_Host_MouseScale(void);
void  QWL_Host_LocalSpeed(float maxspeed);
void  QWL_Host_EndOverlay(void);
qbool QWL_Host_EndOverlayUp(void);

// A camera over the game in the player's place: the UI asks for it each frame
// it wants it (VS, the way into a match: the map flown over behind it), t
// seconds in; the view code takes its place and angles from it, no gun drawn.
void  QWL_Host_Flyover(float t);
qbool QWL_Host_Flying(void);                      // ...asked for (the menu's fade kept off the game under it)
qbool QWL_Host_Camera(vec3_t org, vec3_t ang);   // the view's, when asked, and the way into the player's eyes after (else false)
qbool QWL_Host_ShowSelf(void);                    // ...the camera's away from the player: their own model drawn
void  QWL_Host_DrawLandFade(void);                // ...over everything 2D: the black it comes out of
qbool QWL_Host_Landing(void);                     // ...it's on its way in: no HUD, no crosshair till it's there
void  QWL_Host_WorldGamma(void);                  // after the 3D view: the flyover / the game under the end's views in the player's gamma

// Whether s can be a saved cvar's value: no '"' and no control byte (the
// config writes it quoted; either would end the quote, the rest run as
// commands when it's next loaded). Any thread.
qbool QWL_Host_CvarSafe(const char *s);
// The player skins there are (<gamedir>/skins: .png, .tga, .jpg, .pcx), by
// name, each once, in order; how many (max at most); a name that couldn't be
// a cvar's (QWL_Host_CvarSafe) is left out. SET UP MY QUAKE's skins.
#define QWL_SKIN_NAME 32
int QWL_Host_Skins(char names[][QWL_SKIN_NAME], int max);
// Skin `name` is a 32-bit picture (.png, .tga, .jpg): the game wears it as it
// is, forced colours don't show on it (they do on a classic .pcx).
qbool QWL_Host_SkinIs32(const char *name);
// The game server you're on or headed for (cls.servername), its own address
// also when the connection goes through a qwfwd proxy (cl_proxyaddr: then
// cls.servername is the proxy's), into (dst, n). Main thread.
void  QWL_Host_GameServer(char *dst, size_t n);

// Your match's server and the qwfwd proxy it's joined through (host:port, as
// they're connected to; copied; "" none), told by the match as it joins and as
// it lets the server go. On it or headed for it (through that proxy or your
// own too), the client offers the server CSQC whatever cl_pext_csqc says
// (cl_main.c's CL_SupportedFTEExtensions): an antilag match's weapon
// prediction is a csprogs.dat the server sends. It's code the client runs, so
// no other server or local game is offered it by this; a demo only as below.
// SayNoPrediction: the server has one and cl_download_csprogs 0 keeps it from
// being fetched, said to the player on their match's server (csqc_client.c).
// Main thread.
void  QWL_Host_SetMatchServer(const char *server, const char *proxy);
qbool QWL_Host_OnMatchServer(void);
void  QWL_Host_SayNoPrediction(void);

// A demo recorded in your match holds data only its csprogs.dat can read.
// KeepMatchModule: the server's module has loaded from `loaded` (a path in the
// game's folder); on your match's server, when that's the engine's own copy of
// the one it names, it's marked as a match's (an empty file beside it).
// DemoModuleOurs: the demo playing (one you recorded: not an MVD, not QTV)
// names a module marked so, and may run that copy, and no other, without
// cl_pext_csqc. Both go by the serverinfo's *csprogs and *csprogssize
// (csqc_client.c calls them). Main thread.
void  QWL_Host_KeepMatchModule(const char *loaded);
qbool QWL_Host_DemoModuleOurs(void);

// The crosshair pictures there are, by name (what `crosshairimage` takes),
// sorted, each once: crosshairs/ .png, .tga, .jpg anywhere the game finds
// one (ezquake/, the game's folder, paks and pk3s). At most max, a console
// line once when there are more; a name that couldn't be a cvar's
// (QWL_Host_CvarSafe) is left out. Main thread (it walks the search path:
// asked for once on arriving, not each frame).
int QWL_Host_Crosshairs(char names[][QWL_SKIN_NAME], int max);

// A crosshair where SET UP MY QUAKE asks (r_draw.c): style (`crosshair`) or
// image (`crosshairimage`, "" none), in the player's colour, centred on
// (cx, cy) (2D, the menus' coordinates); box > 0 fills a box that wide, else
// as big as on a screen screen_w wide at crosshairsize `size`; clip (x, y, w, h
// there, NULL none): only what's inside it is drawn.
void QWL_Draw_CrosshairPreview(int style, const char *image, float cx, float cy, float box, float screen_w, float size, const float *clip);

// Cvars, commands and the API session; safe to call more than once.
void QWL_Host_Init(void);

// One of our fixed-size tables ran out of room (`table` names it and its
// limit, `size` its size): said once per table, so a limit to raise shows in
// the console instead of things quietly not appearing. Any thread (a worker's
// is said on the main thread's next frame); the name is copied.
void QWL_TableFull(const char *table, int size);

// Files written whole (c-standard §14). QWL_Host_FlushFile: what f has
// written, flushed and on the disk (before it's closed and moved into
// place); false when it couldn't be. QWL_Host_ReplaceFile: `from` (a .tmp
// beside it, written and closed) moved over `to`, atomically, never leaving
// half of either: on Windows written through, retried a moment while
// something has `to` open; on POSIX its folder synced after. False when it
// couldn't be (`from` is left: the caller removes it). Any thread.
qbool QWL_Host_FlushFile(FILE *f);
qbool QWL_Host_ReplaceFile(const char *from, const char *to);

// Numbers from outside text (a server's info keys, a map's entities, our
// files: c-standard §13), with strtol / strtod, never atoi / sscanf. Any
// thread. QWL_ParseInt: the integer s starts with (after spaces; what
// follows it ignored, "15 min left" reads 15) into *out, when there is one
// within lo..hi; else false, *out untouched.
qbool QWL_ParseInt(const char *s, int lo, int hi, int *out);
// QWL_ParseFloats: up to n finite numbers from s, one after another ("1 -2.5
// 3"), into out: how many it read (the first that isn't one ends it).
int   QWL_ParseFloats(const char *s, float *out, int n);
// QWL_ParseCountdown: the seconds left in KTX's countdown as a centre print
// says them ("Countdown: N" at its start: Quake bytes, the word in either
// charset, any case, spaces, the number plain or in the gold digits; what
// follows the number ignored, KTX's settings are under it), 1-999; 0 when
// str isn't one (anything else, no number, 0, more than three digits). Read
// as far as its NUL and no further.
int   QWL_ParseCountdown(const char *str);
// QWL_ParseReady: KTX's line on a player readying or unreadying ("<name> is
// ready", "<name> is not ready": Quake bytes, the words in KTX's redtext,
// anything after them a space on, or a newline; their last place, so a name
// with them in it is all name): 1 ready, 0 not, the name into name (n its
// room, NUL-ended); -1 when str isn't one (anything else, no name, a name
// that doesn't fit), name untouched. Read as far as its NUL and no further.
int   QWL_ParseReady(const char *str, char *name, size_t n);
// QWL_ParseWarmup: KTX's warmup on a matchmade server as its centre print
// says it once a second ("WARMUP - type \"ready\"", "<r> / <t> ready",
// "starts in <m>:<ss>", a blank line between: Quake bytes, the words in
// either charset, any case, each gap any run of spaces and line ends; plain
// digits, the counts and the minutes 3 at most, the seconds 2 exactly):
// how many are ready, of how many, and the seconds till it starts, into
// *out; true. False when str isn't one (anything else, a total of 0, more
// ready than that, seconds past 59), *out untouched. Read as far as its NUL
// and no further.
typedef struct { int ready, total, secs; } qwl_warmup_t;
qbool QWL_ParseWarmup(const char *str, qwl_warmup_t *out);

// The UI's sounds play on the local player's channels from QWL_SND_CHAN up,
// above the game's (0-7): Sound_Play's kinds one each from it, the ambience at
// QWL_SND_CHAN_AMBIENCE. The engine's local sounds (S_LocalSound: a chat
// line's beep, a menu's click) take "any channel" of the local player, and
// would cut whichever was sounding there: snd_main.c's SND_PickChannel passes
// over these, so they play on together.
#define QWL_SND_CHAN          64
#define QWL_SND_CHAN_AMBIENCE 160   // (clear of Sound_Play's kinds: qwl_menu_common.c checks they fit under it)
// KTX's countdown to a game, as its centre print says it once a second
// ("Countdown: N", the word in the red charset, the number in the gold, the
// game's settings under it): the engine hands every centre print in
// (hud_centerprint.c: the server's text, read by QWL_ParseCountdown; may be
// NULL), true when it's a countdown's or the warmup's (below), which the
// engine then doesn't print (the screen draws it instead: CountHud_Draw); anything else is
// left alone (false). The seconds left as it last said them (0: it hasn't)
// and when (curtime, into *said_at), for the announcer (Sound_CountdownThink)
// and the screen. Only while QWL_Host_CountdownOurs says the server's a
// QWLeague match's (each frame, from the screen): anywhere else, a demo and
// QTV too, KTX's print is left as it is, its settings with it. Main thread.
qbool QWL_Host_CenterPrint(const char *str);
int   QWL_Host_Countdown(double *said_at);
// ...and the warmup before it, its centre print dropped the same way (read
// by QWL_ParseWarmup; the screen draws it instead: CountHud_Draw): as KTX
// last said it into *out, and when (curtime) into *said_at; false when it
// hasn't, or the countdown's begun since (both untouched). Main thread.
qbool QWL_Host_Warmup(qwl_warmup_t *out, double *said_at);
void  QWL_Host_CountdownOurs(qbool ours);
// ...and KTX's own tick on its last five seconds (`play buttons/switch04.wav`,
// stuffed to each client as it says the second): whether the server's
// command `s` is that, during a countdown taken as ours (our match's server
// only: elsewhere KTX's ticks play, its print being shown). The engine drops
// it (cl_parse.c), all five: the announcer counts the last three instead.
// Main thread.
qbool QWL_Host_CountdownTick(const char *s);
// A recorded demo playing (not a live QTV stream, which is watched as the
// game is). Main thread.
qbool QWL_Host_Recorded(void);
// Whether the local player's channel `entchannel` is still sounding (as the
// mixer last left it); a channel nothing plays on, or no sound: false. Main
// thread.
qbool QWL_Host_LocalSoundPlaying(int entchannel);

// The first key bound to cmd (exactly, any case), -1 none; *more (NULL: not
// wanted): how many other keys are. Main thread.
int QWL_Host_KeyFor(const char *cmd, int *more);
// Whether key's press is the keyboard's auto-repeat of one held down (not
// its first); a key outside the engine's table: false. Main thread.
qbool QWL_Host_KeyRepeating(int key);

// Every frame (cl_main.c): the screen's ambience (sound/qwl/ambience.wav, a
// loop) faded in while the QWLeague screen is up (the console over it too),
// out when it's left; and the tables workers found full (QWL_TableFull)
// said in the console.
void QWL_Ambience_Frame(void);
// Each frame the lobby's vote is up: the vote's bed (sound/qwl/vote_bed.wav,
// its own loop) in place of the ambience; once it stops asking, the bed
// faded out over `out` seconds from then (0.1-10; nonsense: the ambience's
// own), then the ambience back in. Main thread.
void QWL_Host_AmbienceVote(float out);
// KTX's warmup, for the scoreboard and the match's controls: every print the
// server sends (cl_parse.c; may be NULL), a player's readying or unreadying
// read off it (QWL_ParseReady; anything else left alone); whether slot's
// player is ready (false: not, not heard, a bad slot, or no warmup). The
// scoreboard's READY column (sbar.c), only in KTX's warmup: its width (0: no
// warmup, no column), its heading at y with its right edge `right` (the
// board's), and, drawing a player's row at y, a tick in the win colour under
// it for slot's player ready (a spectator, a bad slot: nothing), at alpha
// (0..1, the row's). Main thread.
void  QWL_Host_Print(const char *s);
qbool QWL_Host_Ready(int slot);
int   QWL_Host_ScoreboardReadyW(void);
void  QWL_Host_ScoreboardReadyHead(int right, int y, float scale, float alpha, qbool proportional);
void  QWL_Host_ScoreboardReady(int slot, int right, int y, float alpha);

// SET UP MY QUAKE's live preview (qwl_host.c): the player's own view in a frame
// on the page. Preview: asked each frame it's drawn, the frame's rect in the
// UI's pixels. PreviewMap: asked each frame it's shown (with no game, a private
// local dm2 starts; it lasts while asked for); PreviewEnd: the wizard's left (that game ends).
void  QWL_Host_Preview(float x, float y, float w, float h);
qbool QWL_Host_Previewing(void);                  // it's on (the menu's fade kept off it)
qbool QWL_Host_PreviewRect(vrect_t *r);           // ...the 3D view's rect for it (SCR_CalcRefdef)
void  QWL_Host_PreviewMap(void);
void  QWL_Host_PreviewEnd(void);
const char *QWL_Host_PreviewMapName(void);      // the preview's own game's map (NULL: the game up isn't its own)
void  QWL_Host_PreviewSetMap(const char *map);    // ...another (its own game only: loaded at once)
void  QWL_Host_PreviewWalk(void);                 // the player walks it in its frame: the keys the game's, ESC back
qbool QWL_Host_PreviewWalking(void);              // ...walking it (leaving the menu isn't leaving the wizard)
void  QWL_Host_PreviewFrame(void);                // every frame (cl_main.c)

// Implemented by the UI: run console command `name` (Cmd_Argv has its args).
void Menu_QWLeague_Command(const char *name);

// Bumped by every vid_restart, which frees every texture (vid_sdl2.c; no
// upstream header declares it): what we've uploaded is made again when it moves.
extern int vid_restart_count;

#endif

/*
QWLeague Setup: what its files share. One window (qwl_setup.c, drawn by
qwl_setup_draw.c) that installs the client per user, or uninstalls it; the
work on one worker thread (qwl_setup_install.c); its downloads over
WinHTTP (qwl_setup_net.c).
The release it installs is the API's manifest, read by the client's own
parser (qwl_update_parse.c) and checked file by file with the client's
SHA-256 (qwl_sha256.c): the install it leaves is one the client's updater
keeps up to date (its index, qwleague_install.json, written last).

Built on its own, outside the client's cmake (tools/setup/build.sh); its
quakedef.h is a shim with only what the client's two files need.
*/

#ifndef QWL_SETUP_H
#define QWL_SETUP_H

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>

#include "quakedef.h"

#ifndef SETUP_API
#define SETUP_API "https://qwleague.com"   // the API whose release it installs (build.sh's --api)
#endif
#define SETUP_EXE       L"ezquake-qwleague.exe"   // the client, in a release's top folder
#define SETUP_EXE_REL   "ezquake-qwleague.exe"    // ...as the release names it
#define SETUP_UNINSTALL L"uninstall.exe"          // this program, kept in the install to uninstall it
#define SETUP_PATH      1024                      // a path, in characters (long paths: \\?\ isn't used)
#define SETUP_WHY       256
#define SETUP_SLIDES    5     // the carousel's slides (qwl_setup_show.c), a bar each
#define BYTES_MB        1048576.0      // (as the screens count them)
#define BYTES_GB        1073741824.0

// What the window shows, in turn.
typedef enum {
	SP_WELCOME,      // INSTALL, where to, the shortcut
	SP_CHECKING,     // the newest release asked for, the files there already checked
	SP_DOWNLOADING,  // its files coming (done / total)
	SP_FINISHING,    // the index, the shortcuts, the uninstall entry
	SP_DONE,         // in: the client started, the window closes
	SP_FAILED,       // why says why; TRY AGAIN
	SP_UNINSTALL,    // uninstall.exe's: UNINSTALL, and whether the player's own files go too
	SP_REMOVING,
	SP_REMOVED       // gone; CLOSE
} setup_phase_t;

// What the worker tells the window (under setup_lock).
typedef struct {
	setup_phase_t phase;
	int64_t       done, total;      // CHECKING / DOWNLOADING: bytes so far, of all
	int64_t       release;          // the newest release's size, asked for at start (Setup_StartProbe; 0 not known)
	char          version[48];      // the release being installed ("" not known yet)
	char          why[SETUP_WHY];   // FAILED's reason, UTF-8
} setup_status_t;

// What the window hands the worker (copied: the worker's own).
typedef struct {
	wchar_t dir[SETUP_PATH];   // the install folder
	qbool   desktop;           // a desktop shortcut too...
	qbool   startmenu;         // ...and the start menu's
	qbool   wipe;              // uninstalling: the player's own files (configs, demos ...) too
	HWND    notify;            // told WM_SETUP_TICK as it moves on
} setup_job_t;

#define WM_SETUP_TICK (WM_APP + 1)

// ---- qwl_setup_install.c (its status any thread; the rest the window's thread)

// Its lock and the net's session (once, before anything): false when there's no net.
qbool Setup_Init(void);
// The worker's status now, into out. Any thread.
void Setup_Status(setup_status_t *out);
// The status moved on by the window (a new phase, why cleared). Window's thread.
void Setup_SetPhase(setup_phase_t phase);
// It failed, why (UTF-8) says why: FAILED (uninstalling: back at UNINSTALL),
// the window told. Returns false, for a step to return. Any thread.
qbool Setup_Fail(const char *why);
// The install (or the uninstall) started on the worker; false when it
// couldn't start (the status says why). The job is copied.
qbool Setup_StartInstall(const setup_job_t *job);
// The newest release asked for at start, for its size (status.release):
// nothing said when it can't be. On a thread of its own: the install's worker stays free.
qbool Setup_StartProbe(const setup_job_t *job);
qbool Setup_StartUninstall(const setup_job_t *job);
// A screen made up (/preview <phase>: the shots): its status as if the
// worker were there, nothing run.
void Setup_Preview(setup_phase_t phase);
// The worker asked to stop (closing the window mid-install), and waited for.
void Setup_Stop(void);
// Where it installs by default (%LOCALAPPDATA%\QWLeague; a drive's
// \QWLeague when that's on a share or the game couldn't open it; or where
// it's installed already: its uninstall entry's) into (dst, n).
void Setup_DefaultDir(wchar_t *dst, size_t n);
// Whether dir is one it won't install into (Program Files: the client
// writes beside itself; a name the game can't open files under), the reason
// into (why, whyn).
qbool Setup_DirRefused(const wchar_t *dir, char *why, size_t whyn);
// The installed client started (in dir). False when it couldn't be.
qbool Setup_Launch(const wchar_t *dir);

// ---- qwl_setup_net.c (any thread)

// Each piece of an answer, as it comes: false stops it.
typedef qbool (*net_piece_fn)(void *ctx, const void *data, size_t n);

// The net's session (once, before the worker): false when there's none.
qbool Net_Init(void);
// url (ASCII, https) fetched, each piece of a 200's body to piece(ctx): its
// HTTP status, or -1 when it didn't come (why in err), or a piece said stop.
long Net_Get(const char *url, net_piece_fn piece, void *ctx, char *err, size_t errn);

// ---- qwl_setup_draw.c (the window's thread)

// What can be pressed: the window's buttons, the screen's button (and
// CLOSE beside PLAY), the folder's CHANGE, the checkboxes, the carousel's bars.
typedef enum {
	HIT_NONE, HIT_CLOSE, HIT_MIN, HIT_MAIN, HIT_SECOND, HIT_CHANGE, HIT_CHECK, HIT_CHECK2,
	HIT_DOT0, HIT_LAST = HIT_DOT0 + SETUP_SLIDES - 1
} hit_t;

// What the window shows besides the worker's status: the player's choices,
// what's under the pointer, its scale.
typedef struct {
	float   scale;                  // px per px at 96 DPI: the monitor's DPI, smaller when the card wouldn't fit
	hit_t   hot;
	qbool   uninstall;              // an uninstaller (/uninstall <dir>)
	qbool   desktop, startmenu;     // the install's checkboxes...
	qbool   wipe;                   // ...the uninstaller's
	wchar_t dir[SETUP_PATH];
	char    refused[SETUP_WHY];     // the folder picked isn't one it installs into ("" fine)
	char    note[SETUP_WHY];        // the done screen's: why PLAY couldn't start ("" none)
	char    room[48];               // the room on its drive ("48.2 GB free on C:"; "" unknown)
	double  rate;                   // the download's bytes a second (0 unknown)
} setup_view_t;

// Its fonts loaded from the program's resources (once).
void Draw_Init(HINSTANCE inst);
// Everything sized for v's scale made (again): fonts, pictures, the
// carousel, the window's shape and its canvas. Then Draw_Free.
void Draw_Art(const setup_view_t *v);
void Draw_Free(void);
// The window's size at a scale, its shadow round the card included; the
// largest scale up to dpi's that fits in a work area w x h.
SIZE  Draw_WindowSize(float scale);
float Draw_FitScale(UINT dpi, int w, int h);
// Where hit is in the window (in this phase); empty when it isn't on screen.
RECT Draw_Hit(const setup_view_t *v, hit_t hit, setup_phase_t phase);
// Whether (x, y) in the window is on the card (not its shadow).
qbool Draw_OnCard(const setup_view_t *v, int x, int y);
// The window drawn for st and v, and put on screen (it's layered: its own
// rounded corners and shadow); the carousel moves on with the time.
void Draw_Show(HWND wnd, const setup_view_t *v, const setup_status_t *st);
// A carousel's bar pressed: its slide on.
void Draw_Slide(int i);

// ---- qwl_setup_util.c (any thread)

// A Windows DLL (name, e.g. L"winhttp.dll") loaded from System32 only, never
// from Setup's own folder; NULL when it can't be. Kept loaded till the exit.
HMODULE Setup_SystemDll(const wchar_t *name);
// UTF-8 into wide (dst, n): false when it doesn't fit.
qbool Setup_Wide(const char *s, wchar_t *dst, size_t n);
// Wide into UTF-8 (dst, n), cut short if it must (for showing only).
void Setup_Utf8(const wchar_t *s, char *dst, size_t n);
// dir\rel (rel '/'-separated) into (dst, n), with '\'s: false when it won't fit.
qbool Setup_Join(const wchar_t *dir, const char *rel, wchar_t *dst, size_t n);
// dir\name into (dst, n): false when it won't fit.
qbool Setup_JoinW(const wchar_t *dir, const wchar_t *name, wchar_t *dst, size_t n);
// Every folder above path made: false when one can't be.
qbool Setup_MakeParents(const wchar_t *path);

#endif // QWL_SETUP_H

/*
The client keeping itself up to date — see qwl_update.c. Its parser and
what its files share: qwl_update_internal.h.
*/

#ifndef QWL_UPDATE_H
#define QWL_UPDATE_H

#include <stdint.h>

// In the game folder: the release an install is (the manifest it came from).
// A game folder holding one is an install that updates itself; its art is
// the art (qwl_pack.c), whatever an AppImage carries.
#define QWL_UPDATE_INDEX "qwleague_install.json"

// This build's platform, as the API's releases name it.
#ifdef _WIN32
#define QWL_UPDATE_PLATFORM "win64"
#elif defined(__APPLE__)
#define QWL_UPDATE_PLATFORM "macos"
#else
#define QWL_UPDATE_PLATFORM "linux-x86_64"
#endif

typedef enum {
	QWL_UPDATE_OFF,        // not checked: not an install (a dev folder), qwl_update 0, a shot pass, a dev build
	QWL_UPDATE_CHECKING,
	QWL_UPDATE_CURRENT,    // it's the newest release
	QWL_UPDATE_AVAILABLE,  // a newer one's out, found while the client runs: nothing fetched till the player says (QWL_Update_Go)
	QWL_UPDATE_FETCHING,   // a newer one's files on their way
	QWL_UPDATE_READY,      // ...all in: the next start is the new release
	QWL_UPDATE_FAILED      // why says why (the next start tries again)
} qwl_update_state_t;

// Plain data: a copy for the UI (the DLL) to read.
typedef struct {
	qwl_update_state_t state;
	char    version[41];     // the release it's fetching or has ready ("" none)
	int64_t done, total;     // FETCHING: its bytes so far, of all
	char    why[128];        // FAILED's reason
	char    other[41];       // OFF, a build that doesn't update itself: the newest release, when it's not this one ("" else)
	qbool   required;        // the server said this client is old (a 426, a release published): tried till it's in
	qbool   at_start;        // the check is the one at start (QWL_Update_Check): nothing to lose, the screen shows each step
	qbool   go;              // ...or the player said update (QWL_Update_Go): the screen shows each step too, then it restarts
} qwl_update_status_t;

// Its lock and cvar (once, QWL_Host_Init). Main thread.
void QWL_Update_Init(void);

// What a finished update left staged (each file as <file>.new, its release's
// index as qwleague_install.json.new) put in place, before any archive of the
// game folder is mounted; the files the old release had and the new one
// hasn't, removed. Nothing staged, or no index staged (an update that didn't
// finish): nothing changes. Main thread, from fs.c, at start (com_basedir
// set); what it did is said by QWL_Update_Report.
void QWL_Update_Apply(void);

// What Apply did, into the console (it ran before there was one). Main
// thread, once the console is up (QWL_Host_Init).
void QWL_Update_Report(void);

// The newest release asked for (a job) and, newer than this install's, its
// changed files fetched and staged. Only for an install (its game folder holds
// qwleague_install.json, or an AppImage's first start: AppRun's
// QWL_UPDATE_BOOTSTRAP), never a dev folder or build. Main thread, at start.
// Whenever the server says this client is old later on (QWL_Update_Required)
// it's asked again, but a newer one found then is only AVAILABLE: the player
// is told, and it's fetched when they say (QWL_Update_Go). A dev folder or
// build only looks which release is the newest, then and at each release's
// event: one of another commit than its own is said (the status' other).
void QWL_Update_Check(void);

// The player said update (the lock's UPDATE AND RESTART): the newest release
// fetched and staged, the screen showing each step, then the client
// restarted on it. Nothing when nothing's AVAILABLE (or a failed try to
// retry). Main thread.
void QWL_Update_Go(void);

// This build named into the console: QWLeague (the release, or a dev build)
// on ezQuake's version, its licence (the GPL, no warranty) and, a release's,
// where its source is. Main thread (the version command, the banner at start).
void QWL_Update_About(void);

// The release this install is (its index's version, read at start: Apply);
// "" when it's no install (a dev folder). Sent with every request to the API
// (X-QWL-Client), which refuses an old one a change (426). Any thread.
const char *QWL_Update_Version(void);

// The server says this client is old: a request refused 426, or a release
// published (the `client_release` event). Every release is required: it's
// checked for and fetched, then the client restarts on it. Any thread.
void QWL_Update_Required(void);

// A `client_release` event (its data, JSON): this platform's, the check
// put off a moment (up to 10 s, at random: not every client at once), then
// as QWL_Update_Required. Another platform's: nothing. Main thread.
void QWL_Update_Released(const char *data);

// Every frame (cl_main.c): a check the server asked for started (again 30 s
// after one failed). Main thread.
void QWL_Update_Frame(void);

// The update that's in (READY): the client quits (its config saved, as a
// quit does) and starts itself again on it; nothing otherwise. The screen
// calls it once the player is out of a game and of any match under way
// (Update_Think). Main thread.
void QWL_Update_Restart(void);

// What it's doing, a copy. Main thread.
void QWL_Update_Status(qwl_update_status_t *out);

#endif // QWL_UPDATE_H

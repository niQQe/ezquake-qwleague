/*
The import of a player's old ezQuake (skins, textures, models, configs ...)
into the client's game folder, so the game looks as theirs did — see
qwl_import.c. Its page is IMPORT (pages/qwl_page_import.c).
*/

#ifndef QWL_IMPORT_H
#define QWL_IMPORT_H

#include <stdint.h>

#define QWL_IMPORT_INSTALLS 12   // installs found at most
#define QWL_IMPORT_HOW   24   // where one was found, as said on its card
#define QWL_IMPORT_WHY   128  // why a step failed, as said on the page
#define QWL_IMPORT_DIRS  256  // folders a browse lists at most

typedef enum {
	QWL_IMPORT_GAME,       // id1's paks (pak0, pak1): always brought
	QWL_IMPORT_CONFIGS,    // ezquake/configs (their config.cfg the client's own, or imported.cfg beside one), the .cfg files an exec finds
	QWL_IMPORT_SKINS,
	QWL_IMPORT_TEXTURES,
	QWL_IMPORT_MODELS,
	QWL_IMPORT_SOUNDS,
	QWL_IMPORT_HUD,        // gfx, gfx.wad (the original charset), particles, locs
	QWL_IMPORT_MAPS,
	QWL_IMPORT_PACKS,      // .pk3 packs, and qw's and ezquake's .pak
	QWL_IMPORT_DEMOS,      // demos and screenshots: off unless picked
	QWL_IMPORT_KINDS
} qwl_import_kind_t;

typedef enum {
	QWL_IMPORT_IDLE,
	QWL_IMPORT_FINDING,    // looking for installs (found fills in as it goes)
	QWL_IMPORT_FOUND,      // ...done
	QWL_IMPORT_SCANNING,   // the picked one's files counted
	QWL_IMPORT_SCANNED,
	QWL_IMPORT_COPYING,
	QWL_IMPORT_DONE,       // copied: the filesystem reloaded, the config loaded
	QWL_IMPORT_FAILED      // why says why; the step before it can be asked again
} qwl_import_state_t;

typedef struct {
	char  path[MAX_OSPATH];        // its folder, '/' separated
	char  how[QWL_IMPORT_HOW];     // where it was found: "QW:// LINKS", "STEAM" ...
	qbool registered;              // pak1.pak there (dm2, dm3, dm4, dm6 are in it)
} qwl_import_found_t;

// Plain data: a copy for the UI (the DLL) to read.
typedef struct {
	qwl_import_state_t state;
	int     gen;                                  // bumped by every Find, Pick and Copy
	int     found_n;
	qwl_import_found_t found[QWL_IMPORT_INSTALLS];
	char    picked[MAX_OSPATH];                   // the install scanned (copied from)
	int     files[QWL_IMPORT_KINDS];              // what's there to bring, each kind
	int64_t bytes[QWL_IMPORT_KINDS];
	int64_t room;                                 // free in the game folder (-1: unknown)
	int64_t done, total;                          // bytes copied so far, of all
	int     copied, linked, kept, skipped, failed;   // files: copied, shared (a link or a clone), there already, ours, not copied
	int     aside;                                // files here that were in theirs' way, moved to...
	char    aside_dir[MAX_QPATH];                 // ...this, under the game folder
	char    why[QWL_IMPORT_WHY];                  // FAILED's reason
	qbool   config_on;                            // their config.cfg came in as the client's own: on with the reload
} qwl_import_status_t;

typedef struct {
	char  name[64];               // a folder's name ("C:" a drive's), as listed
	char  path[MAX_OSPATH];       // ...its whole path, to list it in turn or pick it
	qbool quake;                  // a Quake folder (id1's pak0, or qw/ and ezquake/)
} qwl_import_dir_t;

// Its lock (once, QWL_Host_Init). Without it nothing imports, and the
// status says so. Main thread.
void  QWL_Import_Init(void);

// Installs looked for (a job), what was found before forgotten. Main thread.
void  QWL_Import_Find(void);

// The install at path counted, each kind (a job). False when it isn't a
// Quake folder, or is the client's own: nothing started. Main thread.
qbool QWL_Import_Pick(const char *path);

// The picked install's kinds in want copied into the game folder (a job):
// its paks always; never one of ours. A file there already is kept, unless
// replace: then theirs win, and what's in their way (another file of the name;
// in the looks they bring, what they haven't got; packs too) is moved to
// aside_dir, nothing deleted (the packs with the reload). When it's done the
// filesystem is reloaded and the video restarted (QWL_Import_Frame: what's
// drawn from the new files loaded again). Their config.cfg becomes the client's own when there's none here, put on with
// the reload (config_on); beside one, it comes as imported.cfg and waits for
// the player (cfg_load resets every setting). Never their autoexec.cfg: the
// configs it runs (teamsays ...), and their cl_onload's, are run at the end of
// the config brought instead.
// False when nothing's picked or a job is running.
// Main thread.
qbool QWL_Import_Copy(const qbool want[QWL_IMPORT_KINDS], qbool replace);

// The job running asked to stop: a copy keeps what it finished (each file
// whole or not at all). Any thread.
void  QWL_Import_Cancel(void);

// What it's doing, a copy. Main thread.
void  QWL_Import_Status(qwl_import_status_t *out);

// A copy done (or cancelled part way): the paks and packs loaded again,
// once, so what came is in; held while the player's in a game (a reload
// reconnects it). Main thread, every frame (cl_main.c).
void  QWL_Import_Frame(void);

// The folders in dir (dir "": the top, the drives on Windows, "/"
// elsewhere), for the browse: up to max, by name, each with its whole path;
// how many. Main thread.
int   QWL_Import_List(const char *dir, qwl_import_dir_t *out, int max);

#endif // QWL_IMPORT_H

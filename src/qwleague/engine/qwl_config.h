/*
QWLeague config history — the safety net under SET UP YOUR QUAKE, and the
setups a player names. Nothing here asks the player for a file name.

- Before config.cfg is written (cfg_save rewrites all of it), the one there
  is kept in configs/backups/ (config-<date>.cfg): the history. The newest
  QWL_CFG_HISTORY are kept.
- The configs in configs/: every whole one there (cfg_save's, its banner on
  top: not the partial ones, tp_binds.cfg and such, that would wipe the rest
  if loaded as a config), and the ones SAVE AS NEW makes (a name given: LAN
  is configs/lan.cfg, so `cfg_load lan` works too, its first line saying it's
  one of ours and its name as typed). Never pruned; any renamed (RENAME: its
  file too). The first time it saves, the setup found is kept
  this way, as "Before QWLeague".
- Loading any of them is ezQuake's cfg_load: on at once, in memory, config.cfg
  untouched (SAVE is what makes it config.cfg). Loading config.cfg itself gets
  it back, whatever was loaded or changed since.
*/
#ifndef QWL_CONFIG_H
#define QWL_CONFIG_H

#include <time.h>

#define QWL_CFG_HISTORY  10   // the backups kept
#define QWL_CFG_CONFIGS  50   // configs listed at most (config.cfg among them)...
#define QWL_CFG_LIST     (QWL_CFG_CONFIGS + QWL_CFG_HISTORY)   // ...and the backups, room kept for all of them: entries listed at most
#define QWL_CFG_FILE     48   // an entry's file name (config-2026-11-03_211843.cfg, lan.cfg)
#define QWL_CFG_LABEL    32   // a setup's name, as the player types it, at most

typedef enum { QWL_CFG_MAIN, QWL_CFG_NAMED, QWL_CFG_OLD } qwl_cfg_kind_t;   // config.cfg, a config in configs/ (named here, or there already), a backup

typedef struct {
	qwl_cfg_kind_t kind;
	char   file[QWL_CFG_FILE];        // its file: in configs/ (named) or configs/backups/
	char   name[QWL_CFG_LABEL + 1];   // a config's name: as typed here, else its file's ("" a backup)
	time_t t;                         // when it was made (its file's time)
} qwl_cfg_entry_t;

// config.cfg kept in the history now (unless it's there already, or there's
// none yet: nothing to lose). False when it couldn't be: then don't write
// config.cfg.
qbool QWL_Config_Backup(void);

// What there is to load: config.cfg, the configs (newest first), then the
// history (newest first); how many (max at most, the last QWL_CFG_HISTORY of
// it kept for the history whatever the configs).
int QWL_Config_List(qwl_cfg_entry_t *out, int max);

// Its console command (qwl_cfg_load), once (QWL_Host_Init). Main thread.
void QWL_Config_Init(void);

// Entry e's load queued (qwl_cfg_load: QWL_Config_LoadNow with the frame's
// commands; safe from a draw): on in memory, config.cfg untouched. False when
// it couldn't be. Main thread.
qbool QWL_Config_Load(const qwl_cfg_entry_t *e);

// configs/file loaded: cfg_load run now (every setting reset, the config's
// lines queued), then a vid_restart queued after those lines, so all of it
// takes (the picture's settings, textures). A restart queued before cfg_load
// would run ahead of the config. False when file isn't a plain name there.
// Main thread, outside drawing (it resets every setting at once).
qbool QWL_Config_LoadNow(const char *file);

// What's on now kept as the config `name` in configs/ (cfg_save, run now),
// for good, its file made from the name (letters, digits, - and _; never one
// there already); config.cfg untouched. False when it couldn't be.
qbool QWL_Config_SaveAs(const char *name);

// Config e (one in configs/) renamed `name`: its file too, made from the
// name as SAVE AS NEW makes it (it may keep its own). False when it couldn't be.
qbool QWL_Config_Rename(const qwl_cfg_entry_t *e, const char *name);

#endif

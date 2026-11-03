/*
QWLeague config backups — the safety net under SET UP MY QUAKE. Before the
wizard writes config.cfg (cfg_save rewrites all of it), the one there is
copied aside into configs/backups/ as config-<date>.cfg; the newest
QWL_CFG_BACKUPS are kept, and SETTINGS can put any of them back.
*/
#ifndef QWL_CONFIG_H
#define QWL_CONFIG_H

#define QWL_CFG_BACKUPS 10
#define QWL_CFG_NAME    48   // a backup's file name: config-2026-11-03_211843.cfg

// config.cfg copied aside now, unless a backup holds it already (none there
// yet is fine too: nothing to lose). False when it couldn't be: then don't
// write config.cfg.
qbool QWL_Config_Backup(void);

// The backups' file names, newest first; how many (max at most).
int QWL_Config_Backups(char names[][QWL_CFG_NAME], int max);

// Backup `name` put back: the config there now backed up first (so this can
// be undone too), that one copied over config.cfg and loaded. False when it
// couldn't be (config.cfg as it was).
qbool QWL_Config_Restore(const char *name);

#endif

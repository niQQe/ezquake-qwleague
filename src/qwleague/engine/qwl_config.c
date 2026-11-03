/*
QWLeague config backups — config.cfg copied aside before SET UP MY QUAKE
writes it, the newest kept, any put back. See qwl_config.h.
*/

#include <time.h>
#include "quakedef.h"
#include "config_manager.h"
#include "qwl_config.h"

#define BACKUP_DIR   "backups"
#define BACKUP_MATCH "^config-.*\\.cfg$"

static qbool QWLC_Copy(const char *from, const char *to)
{
	FILE *in = fopen(from, "rb"), *out;
	char buf[8192];
	size_t n;
	qbool ok = true;
	if (!in) return false;
	if (!(out = fopen(to, "wb"))) {
		fclose(in);
		return false;
	}
	while ((n = fread(buf, 1, sizeof(buf), in)) > 0) {
		if (fwrite(buf, 1, n, out) != n) {
			ok = false;
			break;
		}
	}
	fclose(in);
	if (fclose(out)) ok = false;
	return ok;
}

static qbool QWLC_Exists(const char *path)
{
	FILE *f = fopen(path, "rb");
	if (f) fclose(f);
	return f != NULL;
}

// The two files hold the same bytes.
static qbool QWLC_Same(const char *a, const char *b)
{
	FILE *fa = fopen(a, "rb"), *fb = fopen(b, "rb");
	char ba[8192], bb[8192];
	size_t na, nb;
	qbool same = fa && fb;
	while (same) {
		na = fread(ba, 1, sizeof(ba), fa);
		nb = fread(bb, 1, sizeof(bb), fb);
		if (na != nb || memcmp(ba, bb, na)) same = false;
		else if (!na) break;
	}
	if (fa) fclose(fa);
	if (fb) fclose(fb);
	return same;
}

// config.cfg is one of the backups already (one just put back, say).
static qbool QWLC_BackedUp(const char *cfg, const char *dir)
{
	dir_t d = Sys_listdir(dir, BACKUP_MATCH, SORT_BY_NAME);
	int i;
	for (i = 0; i < d.numfiles; i++) {
		if (!d.files[i].isdir && QWLC_Same(cfg, va("%s/%s", dir, d.files[i].name))) return true;
	}
	return false;
}

// The newest QWL_CFG_BACKUPS kept, the rest deleted. Names sort as their dates.
static void QWLC_Prune(void)
{
	char dir[MAX_OSPATH];
	dir_t d;
	int i, kept = 0;
	Cfg_GetConfigPath(dir, sizeof(dir), BACKUP_DIR);
	d = Sys_listdir(dir, BACKUP_MATCH, SORT_BY_NAME);
	for (i = d.numfiles - 1; i >= 0; i--) {
		if (d.files[i].isdir) continue;
		if (++kept > QWL_CFG_BACKUPS) remove(va("%s/%s", dir, d.files[i].name));
	}
}

// config.cfg copied aside; prune: drop the oldest past the limit after.
static qbool QWLC_Backup(qbool prune)
{
	char cfg[MAX_OSPATH], dir[MAX_OSPATH], to[MAX_OSPATH], stamp[32];
	time_t now = time(NULL);
	int n;

	Cfg_GetConfigPath(cfg, sizeof(cfg), MAIN_CONFIG_FILENAME);
	if (!QWLC_Exists(cfg)) return true;   // none yet: nothing to lose
	Cfg_GetConfigPath(dir, sizeof(dir), BACKUP_DIR);
	Sys_mkdir(dir);
	if (QWLC_BackedUp(cfg, dir)) return true;   // kept already: going back and forth between backups adds none
	strftime(stamp, sizeof(stamp), "%Y-%m-%d_%H%M%S", localtime(&now));
	snprintf(to, sizeof(to), "%s/config-%s.cfg", dir, stamp);
	// twice in a second: _2 sorts after the first's ".cfg" ('_' after '.'), so newest still sorts last
	for (n = 2; QWLC_Exists(to) && n < 10; n++) snprintf(to, sizeof(to), "%s/config-%s_%d.cfg", dir, stamp, n);
	if (!QWLC_Copy(cfg, to)) {
		Con_Printf("Couldn't back up %s to %s\n", cfg, to);
		return false;
	}
	if (prune) QWLC_Prune();
	return true;
}

qbool QWL_Config_Backup(void)
{
	return QWLC_Backup(true);
}

int QWL_Config_Backups(char names[][QWL_CFG_NAME], int max)
{
	char dir[MAX_OSPATH];
	dir_t d;
	int i, n = 0;
	Cfg_GetConfigPath(dir, sizeof(dir), BACKUP_DIR);
	d = Sys_listdir(dir, BACKUP_MATCH, SORT_BY_NAME);
	for (i = d.numfiles - 1; i >= 0 && n < max; i--) {
		if (!d.files[i].isdir) strlcpy(names[n++], d.files[i].name, QWL_CFG_NAME);
	}
	return n;
}

qbool QWL_Config_Restore(const char *name)
{
	char cfg[MAX_OSPATH], from[MAX_OSPATH];
	if (!name[0] || strncmp(name, "config-", 7) || strchr(name, '/') || strchr(name, '\\') || strstr(name, "..")) return false;
	Cfg_GetConfigPath(cfg, sizeof(cfg), MAIN_CONFIG_FILENAME);
	Cfg_GetConfigPath(from, sizeof(from), va(BACKUP_DIR "/%s", name));
	if (!QWLC_Exists(from)) return false;
	// the one there now aside first, unpruned: pruning could take the very one being put back
	if (!QWLC_Backup(false) || !QWLC_Copy(from, cfg)) return false;
	QWLC_Prune();
	Cbuf_AddText("cfg_load\n");
	return true;
}

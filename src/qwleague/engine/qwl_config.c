/*
QWLeague config history — config.cfg kept aside before SET UP YOUR QUAKE
writes it (the newest kept), the whole configs in configs/ (the setups a
player names here among them), any of them loaded. See qwl_config.h.
*/

#include "quakedef.h"
#include "qwl_config.h"
#include "config_manager.h"
#include "qwl_host.h"

#include <time.h>
#include <sys/stat.h>

#define BACKUP_DIR   "backups"
#define BACKUP_MATCH "^config-.*\\.cfg$"
#define NAMED_MATCH  "\\.cfg$"
#define HEAD         "// QWLeague setup: "   // a named setup's first line, its name after
#define BANNER       "E Z Q U A K E   C O N F I G U R A T I O N"   // in cfg_save's banner, on top of a whole config
#define OLD_ORIGINAL "config-before-qwleague.cfg"   // where an earlier build kept the setup found first (moved to a config)
#define PIN_MARK     BACKUP_DIR "/qwleague-first.kept"   // there: the setup found first is kept already (as PIN_NAME)
#define PIN_NAME     "Before QWLeague"
#define LOADING      "qwleague-loading.cfg"   // a backup being loaded: copied here, cfg_load reading configs/ only (not listed)
#define SAVING       "qwleague-saving.cfg"    // SAVE AS NEW: cfg_save writes here first, then it's named (not listed)
#define SCAN         64   // files looked at at most, each kind (the rest: neither listed nor pruned)

static qbool QWLC_Exists(const char *path)
{
	FILE *f = fopen(path, "rb");
	if (f) fclose(f);
	return f != NULL;
}

static time_t QWLC_Time(const char *path)
{
	struct stat st;
	return stat(path, &st) ? 0 : st.st_mtime;
}

// A config opened past its first line when that says it's a named setup
// (its name into name, n bytes; "" when it's not one). NULL: couldn't be.
static FILE *QWLC_Open(const char *path, char *name, size_t n)
{
	FILE *f = fopen(path, "rb");
	char line[160];
	size_t k = strlen(HEAD);
	if (name && n) name[0] = '\0';
	if (!f) return NULL;
	if (fgets(line, sizeof(line), f) && !strncmp(line, HEAD, k)) {
		line[strcspn(line, "\r\n")] = '\0';
		if (name && n) strlcpy(name, line + k, n);
	}
	else fseek(f, 0, SEEK_SET);
	return f;
}

// The two configs hold the same settings (a named one's first line aside).
static qbool QWLC_Same(const char *a, const char *b)
{
	FILE *fa = QWLC_Open(a, NULL, 0), *fb = QWLC_Open(b, NULL, 0);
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

// from's settings into to (a named setup's first line left behind); with
// name, to's first line says it's the named setup `name`.
static qbool QWLC_Copy(const char *from, const char *to, const char *name)
{
	FILE *in = QWLC_Open(from, NULL, 0), *out;
	char buf[8192];
	size_t n;
	qbool ok = true;
	if (!in) return false;
	if (!(out = fopen(to, "wb"))) {
		fclose(in);
		return false;
	}
	if (name && fprintf(out, "%s%s\n", HEAD, name) < 0) ok = false;
	while (ok && (n = fread(buf, 1, sizeof(buf), in)) > 0) {
		if (fwrite(buf, 1, n, out) != n) ok = false;
	}
	fclose(in);
	if (fclose(out)) ok = false;
	return ok;
}

static int QWLC_Newer(const void *a, const void *b)
{
	const qwl_cfg_entry_t *x = a, *y = b;
	if (x->t != y->t) return x->t > y->t ? -1 : 1;
	return -strcmp(x->file, y->file);
}

// Where entry e's file is.
static void QWLC_Path(const qwl_cfg_entry_t *e, char *path, size_t n)
{
	Cfg_GetConfigPath(path, n, e->kind == QWL_CFG_OLD ? va(BACKUP_DIR "/%s", e->file) : e->file);
}

// The history (the original aside), newest first, into out; how many.
static int QWLC_History(qwl_cfg_entry_t *out, int max)
{
	char dir[MAX_OSPATH], path[MAX_OSPATH];
	dir_t d;
	int i, n = 0;
	Cfg_GetConfigPath(dir, sizeof(dir), BACKUP_DIR);
	d = Sys_listdir(dir, BACKUP_MATCH, SORT_NO);
	for (i = 0; i < d.numfiles && n < max; i++) {
		if (d.files[i].isdir || !strcmp(d.files[i].name, OLD_ORIGINAL) || strlen(d.files[i].name) >= QWL_CFG_FILE) continue;
		memset(&out[n], 0, sizeof(out[n]));
		out[n].kind = QWL_CFG_OLD;
		strlcpy(out[n].file, d.files[i].name, sizeof(out[n].file));
		QWLC_Path(&out[n], path, sizeof(path));
		out[n].t = QWLC_Time(path);
		n++;
	}
	qsort(out, n, sizeof(*out), QWLC_Newer);
	return n;
}

// A config whole: cfg_save's banner within its first lines (past a named
// setup's own line).
static qbool QWLC_Whole(FILE *f)
{
	char line[160];
	int i;
	for (i = 0; i < 12 && fgets(line, sizeof(line), f); i++) {
		if (strstr(line, BANNER)) return true;
	}
	return false;
}

// The configs in configs/ (not config.cfg): the named setups, and every
// whole one there (its name its file's, .cfg off), newest first, into out;
// how many.
static int QWLC_Named(qwl_cfg_entry_t *out, int max)
{
	char dir[MAX_OSPATH], path[MAX_OSPATH];
	dir_t d;
	int i, n = 0;
	Cfg_GetConfigPath(dir, sizeof(dir), "");
	d = Sys_listdir(dir, NAMED_MATCH, SORT_NO);
	for (i = 0; i < d.numfiles && n < max; i++) {
		FILE *f;
		if (d.files[i].isdir || !strcasecmp(d.files[i].name, MAIN_CONFIG_FILENAME) || !strcasecmp(d.files[i].name, LOADING) || !strcasecmp(d.files[i].name, SAVING)
		    || strlen(d.files[i].name) >= QWL_CFG_FILE) continue;
		memset(&out[n], 0, sizeof(out[n]));
		out[n].kind = QWL_CFG_NAMED;
		strlcpy(out[n].file, d.files[i].name, sizeof(out[n].file));
		QWLC_Path(&out[n], path, sizeof(path));
		if (!(f = QWLC_Open(path, out[n].name, sizeof(out[n].name)))) continue;
		if (!QWLC_Whole(f)) {   // part of a setup (tp_binds.cfg...): loaded as a config it'd wipe the rest
			fclose(f);
			continue;
		}
		fclose(f);
		if (!out[n].name[0]) {   // there already: its file's name
			strlcpy(out[n].name, d.files[i].name, sizeof(out[n].name));
			if (strlen(out[n].name) > 4) out[n].name[strlen(out[n].name) - 4] = '\0';
		}
		out[n].t = QWLC_Time(path);
		n++;
	}
	qsort(out, n, sizeof(*out), QWLC_Newer);
	return n;
}

// config.cfg holds what a backup or a named setup does already (one just
// loaded, say): keeping it again would add nothing.
static qbool QWLC_Kept(const char *cfg)
{
	qwl_cfg_entry_t list[SCAN];
	char path[MAX_OSPATH];
	int i, n = QWLC_History(list, SCAN);
	n += QWLC_Named(list + n, SCAN - n);
	for (i = 0; i < n; i++) {
		QWLC_Path(&list[i], path, sizeof(path));
		if (QWLC_Same(cfg, path)) return true;
	}
	return false;
}

// The newest QWL_CFG_HISTORY kept, the older ones deleted.
static void QWLC_Prune(void)
{
	qwl_cfg_entry_t list[SCAN];
	char path[MAX_OSPATH];
	int i, n = QWLC_History(list, SCAN);
	for (i = QWL_CFG_HISTORY; i < n; i++) {
		QWLC_Path(&list[i], path, sizeof(path));
		remove(path);
	}
}

// The file in configs/ for the setup named label, into file / to: lower case
// letters and digits, - and _ (a space _), .cfg; never one there already but
// `own` (a config renamed may keep its file).
static qbool QWLC_Target(const char *label, const char *own, char *file, size_t fn, char *to, size_t tn)
{
	char base[24];
	size_t i, b = 0;
	int k;
	for (i = 0; label[i] && b < sizeof(base) - 1; i++) {
		char c = label[i] == ' ' ? '_' : (char)tolower((unsigned char)label[i]);
		if (isalnum((unsigned char)c) || c == '-' || c == '_') base[b++] = c;
	}
	base[b] = '\0';
	if (!b) strlcpy(base, "setup", sizeof(base));
	if (!strcmp(base, "config")) strlcpy(base, "config-setup", sizeof(base));   // never config.cfg itself
	for (k = 1; k < 100; k++) {
		snprintf(file, fn, k == 1 ? "%s.cfg" : "%s_%d.cfg", base, k);
		Cfg_GetConfigPath(to, tn, file);
		if ((own && !strcasecmp(file, own)) || !QWLC_Exists(to)) return true;
	}
	return false;
}

// from's settings kept as the setup named label (already as shown), in a new
// file in configs/.
static qbool QWLC_NameAs(const char *from, const char *label)
{
	char file[QWL_CFG_FILE], to[MAX_OSPATH];
	return QWLC_Target(label, NULL, file, sizeof(file), to, sizeof(to)) && QWLC_Copy(from, to, label);
}

// A name as shown: what can be typed and printed, trimmed, into label
// (QWL_CFG_LABEL + 1 bytes); false: nothing left.
static qbool QWLC_Label(const char *name, char *label)
{
	size_t i, n = 0;
	for (; *name == ' '; name++) {}
	for (i = 0; name[i] && n < QWL_CFG_LABEL; i++) {
		if (name[i] >= 32 && name[i] < 127) label[n++] = name[i];
	}
	while (n && label[n - 1] == ' ') n--;
	label[n] = '\0';
	return n > 0;
}

// The setup found first, kept as the config PIN_NAME, once: an earlier
// build's kept one, else the oldest backup (made before: the furthest back
// is the config QWLeague found), else config.cfg itself (*done: then it's
// kept already).
static qbool QWLC_Pin(const char *cfg, qbool *done)
{
	char mark[MAX_OSPATH], from[MAX_OSPATH];
	qwl_cfg_entry_t list[SCAN];
	FILE *f;
	int n;
	*done = false;
	Cfg_GetConfigPath(mark, sizeof(mark), PIN_MARK);
	if (QWLC_Exists(mark)) return true;
	Cfg_GetConfigPath(from, sizeof(from), BACKUP_DIR "/" OLD_ORIGINAL);
	if (!QWLC_Exists(from)) {
		if ((n = QWLC_History(list, SCAN)) > 0) QWLC_Path(&list[n - 1], from, sizeof(from));
		else {
			strlcpy(from, cfg, sizeof(from));
			*done = true;
		}
	}
	if (!QWLC_NameAs(from, PIN_NAME)) return false;
	if (!*done) remove(from);   // a config now: out of the history
	if ((f = fopen(mark, "wb"))) {
		fputs("SET UP YOUR QUAKE kept the setup it found first as the config \"" PIN_NAME "\".\n", f);
		fclose(f);
	}
	return true;
}

// config.cfg kept in the history as config-<date>.cfg; prune: the oldest past
// the limit dropped after.
static qbool QWLC_Backup(qbool prune)
{
	char cfg[MAX_OSPATH], dir[MAX_OSPATH], to[MAX_OSPATH], stamp[32];
	time_t now = time(NULL);
	struct tm *tm;
	qbool done;
	int n;

	Cfg_GetConfigPath(cfg, sizeof(cfg), MAIN_CONFIG_FILENAME);
	if (!QWLC_Exists(cfg)) return true;   // none yet: nothing to lose
	Cfg_GetConfigPath(dir, sizeof(dir), BACKUP_DIR);
	Sys_mkdir(dir);
	if (QWLC_Kept(cfg)) return true;
	if (!QWLC_Pin(cfg, &done)) {
		Con_Printf("Couldn't keep the first backup in %s\n", dir);
		return false;
	}
	if (done) return true;
	// qwl-check: allow localtime ; the engine's side (LocalTm is the screen's): main thread, NULL checked
	if (!(tm = localtime(&now)) || !strftime(stamp, sizeof(stamp), "%Y-%m-%d_%H%M%S", tm)) {
		Con_Printf("Couldn't name a backup for this time\n");
		return false;
	}
	snprintf(to, sizeof(to), "%s/config-%s.cfg", dir, stamp);
	for (n = 2; QWLC_Exists(to) && n < 10; n++) snprintf(to, sizeof(to), "%s/config-%s_%d.cfg", dir, stamp, n);   // twice in a second
	if (QWLC_Exists(to) || !QWLC_Copy(cfg, to, NULL)) {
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

int QWL_Config_List(qwl_cfg_entry_t *out, int max)
{
	qwl_cfg_entry_t list[SCAN];
	char cfg[MAX_OSPATH];
	int i, k, n = 0, configs = max - QWL_CFG_HISTORY;   // the backups' room kept: many configs never push them out
	Cfg_GetConfigPath(cfg, sizeof(cfg), MAIN_CONFIG_FILENAME);
	if (n < configs && QWLC_Exists(cfg)) {   // config.cfg first: what the game starts with
		memset(&out[n], 0, sizeof(out[n]));
		out[n].kind = QWL_CFG_MAIN;
		strlcpy(out[n].file, MAIN_CONFIG_FILENAME, sizeof(out[n].file));
		strlcpy(out[n].name, "config", sizeof(out[n].name));
		out[n].t = QWLC_Time(cfg);
		n++;
	}
	k = QWLC_Named(list, SCAN);
	for (i = 0; i < k && n < configs; i++) out[n++] = list[i];
	k = QWLC_History(list, SCAN);
	for (i = 0; i < k && n < max; i++) out[n++] = list[i];
	return n;
}

// An entry's file name is one of its folder's (nothing that leads elsewhere),
// with no control byte (a newline would end the command it's put in).
static qbool QWLC_Plain(const char *file)
{
	const unsigned char *c;
	for (c = (const unsigned char *)file; *c; c++) {
		if (*c < 0x20 || *c == 0x7F) return false;
	}
	return file[0] && !strchr(file, '/') && !strchr(file, '\\') && !strstr(file, "..") && !strchr(file, ':');
}

// A configs/ file's name that can be put in a command: plain, no quote.
static qbool QWLC_Loadable(const char *file)
{
	return QWLC_Plain(file) && !strchr(file, '"');
}

qbool QWL_Config_LoadNow(const char *file)
{
	char cmd[MAX_OSPATH];
	if (!QWLC_Loadable(file)) return false;
	if (snprintf(cmd, sizeof(cmd), "cfg_load \"%s\"", file) >= (int)sizeof(cmd)) return false;   // (quoted: "config - Copy.cfg")
	Cmd_ExecuteString(cmd);          // its lines queued (cfg_load runs nothing itself)...
	Cbuf_AddText("vid_restart\n");   // ...the restart after them: what only takes at one (the picture's settings, textures)
	return true;
}

// qwl_cfg_load <file>: QWL_Config_LoadNow from the command buffer, so a load
// asked for mid-frame (SET UP YOUR QUAKE's, from its draw) runs with the
// frame's commands, not inside the drawing.
static void QWLC_Load_f(void)
{
	if (Cmd_Argc() != 2 || !QWL_Config_LoadNow(Cmd_Argv(1))) Com_Printf("usage: qwl_cfg_load <a config in configs/>\n");
}

void QWL_Config_Init(void)
{
	Cmd_AddCommand("qwl_cfg_load", QWLC_Load_f);
}

// The load queued (qwl_cfg_load): false when file can't be put in a command.
static qbool QWLC_Queue(const char *file)
{
	if (!QWLC_Loadable(file)) return false;
	Cbuf_AddText(va("qwl_cfg_load \"%s\"\n", file));
	return true;
}

qbool QWL_Config_Load(const qwl_cfg_entry_t *e)
{
	char from[MAX_OSPATH], to[MAX_OSPATH];
	if (!e || !QWLC_Plain(e->file) || strchr(e->file, '"')) return false;
	QWLC_Path(e, from, sizeof(from));
	if (!QWLC_Exists(from)) return false;
	if (e->kind == QWL_CFG_OLD) {   // a backup: cfg_load reads configs/ only, so it's copied there first
		Cfg_GetConfigPath(to, sizeof(to), LOADING);
		if (!QWLC_Copy(from, to, NULL)) return false;
		return QWLC_Queue(LOADING);
	}
	return QWLC_Queue(e->file);
}

qbool QWL_Config_SaveAs(const char *name)
{
	char label[QWL_CFG_LABEL + 1], from[MAX_OSPATH];
	qbool ok;
	if (!QWLC_Label(name, label)) return false;
	Cfg_GetConfigPath(from, sizeof(from), SAVING);
	remove(from);
	Cmd_ExecuteString("cfg_save " SAVING);   // what's on, as cfg_save writes it, there now (that alone: not the buffer)...
	ok = QWLC_Exists(from) && QWLC_NameAs(from, label);   // ...then kept under its name
	remove(from);
	remove(va("%s.bak", from));   // (cfg_backup's of an earlier one)
	return ok;
}

qbool QWL_Config_Rename(const qwl_cfg_entry_t *e, const char *name)
{
	char label[QWL_CFG_LABEL + 1], from[MAX_OSPATH], file[QWL_CFG_FILE], to[MAX_OSPATH], tmp[MAX_OSPATH];
	if (!e || e->kind != QWL_CFG_NAMED || !QWLC_Plain(e->file) || !QWLC_Label(name, label)) return false;
	QWLC_Path(e, from, sizeof(from));
	if (!QWLC_Target(label, e->file, file, sizeof(file), to, sizeof(to))) return false;
	if (strcasecmp(file, e->file)) {   // a file of its own: written, then the old one gone
		if (!QWLC_Copy(from, to, label)) return false;
		remove(from);
		return true;
	}
	// its own file kept: written beside it, then in its place (a copy can't read and write one file)
	snprintf(tmp, sizeof(tmp), "%s.tmp", from);
	if (!QWLC_Copy(from, tmp, label)) return false;
	if (!QWL_Host_ReplaceFile(tmp, from)) {
		remove(tmp);
		Con_Printf("Couldn't rename %s\n", from);
		return false;
	}
	return true;
}

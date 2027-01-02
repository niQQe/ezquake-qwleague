/*
The import's operating-system part — see qwl_import_internal.h: folders
walked and listed, files shared (a clone, else a hard link), the room left,
and where a player's old ezQuake may be. Each platform's half sits under its
#ifdef; the rest of the import (qwl_import.c) is the same everywhere.

Where an ezQuake may be (each place only a candidate: qwl_import.c keeps the
folders that hold a Quake):
  Windows   the qw:// handler's program (ezQuake registers itself), an
            ezQuake running now, Steam's libraries, GOG's games, an
            installed program named Quake (its InstallLocation), the usual
            folders on each fixed drive
  Linux/BSD the qw:// handler (mimeapps.list -> its .desktop -> Exec=), an
            ezQuake running now (/proc, Linux), Steam's libraries, the usual
            folders
  macOS     Steam's libraries, the usual folders
*/

#include "quakedef.h"
#include "qwl_import.h"
#include "qwl_host.h"
#include "qwl_install.h"
#include "qwl_import_internal.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>
// kernel32's (Vista and up), which the build's windows.h leaves undeclared:
// its _WIN32_WINNT, set before quakedef.h includes it, is older.
WINBASEAPI BOOL WINAPI QueryFullProcessImageNameA(HANDLE process, DWORD flags, LPSTR name, PDWORD size);
#else
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>
#ifdef __linux__
#include <sys/ioctl.h>
#include <linux/fs.h>        // FICLONE
#endif
#ifdef __APPLE__
#include <sys/clonefile.h>
#endif
#endif

#define OS_TEXT_MAX    ((size_t)1 << 20)   // another program's file read whole at most (a .vdf, a .desktop)
#define OS_DIR_MODE    0755                // a folder made in the game folder (POSIX)
#define OS_STEAM_GAME  "steamapps/common/Quake"
#define OS_STEAM_VDF   "steamapps/libraryfolders.vdf"
#define OS_STEAM_LIBS  16                  // Steam libraries looked in at most
#define OS_KEYS_MAX    4096                // registry subkeys looked through at most (the uninstall list)
#define OS_PART_MAX    256                 // a path's part (a folder's name) at most
#define OS_EZQUAKE     "ezquake"           // a running program is one when its file starts so (any case)

// ---------------------------------------------------------------------------
// files and folders

// A walk: what's called for each file, its context, and whether folders are
// walked into.
typedef struct {
	qwli_file_fn fn;
	void        *ctx;
	qbool        deep;
} walk_t;

#ifdef _WIN32
qbool QWLI_IsDir(const char *path)
{
	DWORD a = GetFileAttributesA(path);
	return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

qbool QWLI_Resolve(const char *root, const char *rel, char *dst, size_t n)
{
	if (snprintf(dst, n, "%s/%s", root, rel) < (int)n && GetFileAttributesA(dst) != INVALID_FILE_ATTRIBUTES) return true;   // (any case)
	dst[0] = '\0';
	return false;
}

// One folder's files (its folders' too when deep, depth levels down so
// far): false when fn stopped the walk.
static qbool WalkIn(const walk_t *w, const char *dir, const char *rel, int depth)
{
	char pattern[MAX_OSPATH], path[MAX_OSPATH], sub[MAX_OSPATH];
	WIN32_FIND_DATAA fd;
	qbool go = true;
	HANDLE h;
	if (snprintf(pattern, sizeof(pattern), "%s/*", dir) >= (int)sizeof(pattern)) return true;
	if ((h = FindFirstFileA(pattern, &fd)) == INVALID_HANDLE_VALUE) return true;
	do {
		if (fd.cFileName[0] == '.' || (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) continue;   // (dot names, links)
		if (snprintf(path, sizeof(path), "%s/%s", dir, fd.cFileName) >= (int)sizeof(path)
		    || snprintf(sub, sizeof(sub), "%s%s%s", rel, rel[0] ? "/" : "", fd.cFileName) >= (int)sizeof(sub)) continue;
		if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
			go = w->fn(w->ctx, path, sub, (int64_t)fd.nFileSizeHigh << 32 | fd.nFileSizeLow);
		}
		else if (w->deep && depth < QWLI_DEPTH) go = WalkIn(w, path, sub, depth + 1);
	} while (go && FindNextFileA(h, &fd));
	FindClose(h);
	return go;
}

// One folder made (there already is fine).
static qbool MakeDir(const char *path)
{
	return CreateDirectoryA(path, NULL) || GetLastError() == ERROR_ALREADY_EXISTS;
}

qbool QWLI_Share(const char *src, const char *dst)
{
	return CreateHardLinkA(dst, src, NULL) != 0;   // (NTFS has no clone: a link, on the same volume)
}

qbool QWLI_Exists(const char *path)
{
	DWORD why;
	if (GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES) return true;
	why = GetLastError();
	return why != ERROR_FILE_NOT_FOUND && why != ERROR_PATH_NOT_FOUND;   // (its folder not there: nor is it; one it can't look at: there)
}

qbool QWLI_MoveNew(const char *tmp, const char *dst)
{
	return MoveFileExA(tmp, dst, MOVEFILE_WRITE_THROUGH) != 0;   // (no MOVEFILE_REPLACE_EXISTING: one there, it fails)
}

int64_t QWLI_Room(const char *path)
{
	ULARGE_INTEGER avail;
	if (!GetDiskFreeSpaceExA(path, &avail, NULL, NULL) || avail.QuadPart > (ULONGLONG)INT64_MAX) return -1;
	return (int64_t)avail.QuadPart;
}
#else
qbool QWLI_IsDir(const char *path)
{
	struct stat st;
	return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

// part appended to the folder in dst as it's spelled there: exactly, else in
// any case. False when it isn't there, or won't fit.
static qbool Component(char *dst, const char *part, size_t n)
{
	size_t at = strlen(dst), len = strlen(part);
	struct dirent *e;
	struct stat st;
	DIR *d;
	if (at + 1 + len >= n) return false;
	dst[at] = '/';
	memcpy(dst + at + 1, part, len + 1);
	if (lstat(dst, &st) == 0) return true;
	dst[at] = '\0';
	if (!(d = opendir(at ? dst : "/"))) return false;
	while ((e = readdir(d)) != NULL && strcasecmp(e->d_name, part)) {
	}
	if (e && strlen(e->d_name) == len) {
		dst[at] = '/';
		memcpy(dst + at + 1, e->d_name, len + 1);
	}
	closedir(d);
	return dst[at] == '/';
}

qbool QWLI_Resolve(const char *root, const char *rel, char *dst, size_t n)
{
	char part[OS_PART_MAX];
	const char *p = rel;
	size_t len;
	if (strlcpy(dst, root, n) >= n) goto none;
	while (*p) {
		len = strcspn(p, "/");
		if (!len || len >= sizeof(part)) goto none;
		memcpy(part, p, len);
		part[len] = '\0';
		if (!Component(dst, part, n)) goto none;
		p += len + (p[len] == '/');
	}
	return true;
none:
	dst[0] = '\0';
	return false;
}

static qbool WalkIn(const walk_t *w, const char *dir, const char *rel, int depth)
{
	char path[MAX_OSPATH], sub[MAX_OSPATH];
	struct dirent *e;
	struct stat st;
	qbool go = true;
	DIR *d = opendir(dir);
	if (!d) return true;
	while (go && (e = readdir(d)) != NULL) {
		if (e->d_name[0] == '.') continue;
		if (snprintf(path, sizeof(path), "%s/%s", dir, e->d_name) >= (int)sizeof(path)
		    || snprintf(sub, sizeof(sub), "%s%s%s", rel, rel[0] ? "/" : "", e->d_name) >= (int)sizeof(sub)) continue;
		if (lstat(path, &st) != 0 || S_ISLNK(st.st_mode)) continue;
		if (S_ISREG(st.st_mode)) go = w->fn(w->ctx, path, sub, (int64_t)st.st_size);
		else if (S_ISDIR(st.st_mode) && w->deep && depth < QWLI_DEPTH) go = WalkIn(w, path, sub, depth + 1);
	}
	closedir(d);
	return go;
}

static qbool MakeDir(const char *path)
{
	return mkdir(path, OS_DIR_MODE) == 0 || errno == EEXIST;
}

#ifdef __linux__
// dst made a clone of src (btrfs, XFS: the two share their blocks till one
// is written). False, nothing left, when the filesystem can't.
static qbool Clone(const char *src, const char *dst)
{
	int in = open(src, O_RDONLY | O_CLOEXEC), out;
	qbool ok;
	if (in < 0) return false;
	if ((out = open(dst, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0644)) < 0) {
		close(in);   // (only read)
		return false;
	}
	ok = ioctl(out, FICLONE, in) == 0;
	close(in);   // (only read)
	ok = close(out) == 0 && ok;
	if (!ok) unlink(dst);   // (an empty file made for it: gone)
	return ok;
}
#endif

qbool QWLI_Share(const char *src, const char *dst)
{
#ifdef __linux__
	if (Clone(src, dst)) return true;
#elif defined(__APPLE__)
	if (clonefile(src, dst, 0) == 0) return true;
#endif
	return link(src, dst) == 0;
}

qbool QWLI_Exists(const char *path)
{
	struct stat st;
	return lstat(path, &st) == 0 || errno != ENOENT;   // (one it can't look at: there)
}

qbool QWLI_MoveNew(const char *tmp, const char *dst)
{
	if (link(tmp, dst) != 0) return false;   // (link never replaces: one there, it fails)
	unlink(tmp);   // (dst has it: a tmp left over would only be a stray name)
	return true;
}

int64_t QWLI_Room(const char *path)
{
	struct statvfs s;
	if (statvfs(path, &s) != 0 || !s.f_frsize || (uint64_t)s.f_bavail > (uint64_t)INT64_MAX / s.f_frsize) return -1;
	return (int64_t)s.f_bavail * (int64_t)s.f_frsize;
}
#endif

qbool QWLI_Walk(const char *dir, qbool deep, qwli_file_fn fn, void *ctx)
{
	walk_t w;
	w.fn = fn;
	w.ctx = ctx;
	w.deep = deep;
	return WalkIn(&w, dir, "", 0);
}

qbool QWLI_MakeParents(const char *path)
{
	char dir[MAX_OSPATH];
	char *c;
	if (strlcpy(dir, path, sizeof(dir)) >= sizeof(dir)) return false;
	c = dir + (dir[0] && dir[1] == ':' ? 3 : 1);   // past "X:/" or "/": those are there
	for (; *c; c++) {
		if (*c != '/') continue;
		*c = '\0';
		if (!MakeDir(dir)) return false;
		*c = '/';
	}
	return true;
}

// ---------------------------------------------------------------------------
// the folders a browse lists

static int ByName(const void *a, const void *b)
{
	return strcasecmp(((const qwl_import_dir_t *)a)->name, ((const qwl_import_dir_t *)b)->name);
}

// Folder name in dir onto the list (n so far, max at most), its path dir/name
// (dir "": name alone, a drive; dir "/": no slash doubled): the new count.
// One whose path won't fit is left out.
static int ListOne(qwl_import_dir_t *out, int n, int max, const char *dir, const char *name)
{
	const char *sep = dir[0] && dir[strlen(dir) - 1] != '/' ? "/" : "";
	qwl_import_dir_t *e = &out[n];
	if (n >= max) {
		QWL_TableFull("folders in a browse (QWL_IMPORT_DIRS)", max);
		return n;
	}
	memset(e, 0, sizeof(*e));
	if (snprintf(e->path, sizeof(e->path), "%s%s%s", dir, sep, name) >= (int)sizeof(e->path)) return n;
	strlcpy(e->name, name, sizeof(e->name));
	return n + 1;
}

#ifdef _WIN32
int QWLI_ListDirs(const char *dir, qwl_import_dir_t *out, int max)
{
	char pattern[MAX_OSPATH], drive[3] = "A:";
	WIN32_FIND_DATAA fd;
	DWORD drives;
	HANDLE h;
	int n = 0, d;
	if (!dir[0]) {   // the fixed drives (a network or an empty one could hold the frame)
		char root[4] = "A:/";
		drives = GetLogicalDrives();
		for (d = 0; d < 26; d++) {
			drive[0] = root[0] = (char)('A' + d);
			if ((drives & (1u << d)) && GetDriveTypeA(root) == DRIVE_FIXED) n = ListOne(out, n, max, "", drive);
		}
		return n;
	}
	if (snprintf(pattern, sizeof(pattern), "%s/*", dir) >= (int)sizeof(pattern)) return 0;
	if ((h = FindFirstFileA(pattern, &fd)) == INVALID_HANDLE_VALUE) return 0;
	do {
		if (fd.cFileName[0] != '.' && (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && !(fd.dwFileAttributes & FILE_ATTRIBUTE_HIDDEN)) {
			n = ListOne(out, n, max, dir, fd.cFileName);
		}
	} while (FindNextFileA(h, &fd));   // (past max: ListOne says the table's full)
	FindClose(h);
	if (n) qsort(out, (size_t)n, sizeof(out[0]), ByName);
	return n;
}
#else
int QWLI_ListDirs(const char *dir, qwl_import_dir_t *out, int max)
{
	const char *top = dir[0] ? dir : "/";
	char path[MAX_OSPATH];
	struct dirent *e;
	int n = 0;
	DIR *d = opendir(top);
	if (!d) return 0;
	while ((e = readdir(d)) != NULL) {   // (past max: ListOne says the table's full)
		if (e->d_name[0] == '.') continue;
		if (snprintf(path, sizeof(path), "%s%s%s", top, strcmp(top, "/") ? "/" : "", e->d_name) >= (int)sizeof(path)) continue;
		if (QWLI_IsDir(path)) n = ListOne(out, n, max, top, e->d_name);
	}
	closedir(d);
	if (n) qsort(out, (size_t)n, sizeof(out[0]), ByName);
	return n;
}
#endif

// ---------------------------------------------------------------------------
// candidates: where an ezQuake may be

typedef struct {
	qwli_candidate_t *out;
	int max, n;
} list_t;

// path (a folder) onto the list: '/' separated, no slash at its end. Counted
// past max (only max kept: the caller says the table's full).
static void Add(list_t *l, const char *path, const char *how)
{
	qwli_candidate_t *e;
	size_t len;
	char *c;
	if (l->n++ >= l->max) return;
	e = &l->out[l->n - 1];
	strlcpy(e->path, path, sizeof(e->path));
	strlcpy(e->how, how, sizeof(e->how));
	for (c = e->path; *c; c++) {
		if (*c == '\\') *c = '/';
	}
	len = strlen(e->path);
	while (len > 1 && e->path[len - 1] == '/' && !(len == 3 && e->path[1] == ':')) e->path[--len] = '\0';
}

// A program's folder (its file cut off, after its last slash either way)
// onto the list (Add makes its slashes '/').
static void AddProgram(list_t *l, const char *program, const char *how)
{
	char dir[MAX_OSPATH], *fwd, *back;
	strlcpy(dir, program, sizeof(dir));
	fwd = strrchr(dir, '/');
	back = strrchr(dir, '\\');
	if (back > fwd) fwd = back;
	if (!fwd) return;
	*fwd = '\0';
	Add(l, dir, how);
}

// base/sub onto the list when it's a folder there.
static void AddIfThere(list_t *l, const char *base, const char *sub, const char *how)
{
	char path[MAX_OSPATH];
	if (snprintf(path, sizeof(path), "%s/%s", base, sub) < (int)sizeof(path) && QWLI_IsDir(path)) Add(l, path, how);
}

// Another program's small file read whole (owned: free it), *len its length;
// NULL when there's none, it's past OS_TEXT_MAX, or there's no memory.
static char *ReadText(const char *path, size_t *len)
{
	FILE *f = fopen(path, "rb");
	char *text;
	if (!f) return NULL;
	if (!(text = (char *)malloc(OS_TEXT_MAX))) {
		fclose(f);   // (only read)
		return NULL;
	}
	*len = fread(text, 1, OS_TEXT_MAX, f);
	if (ferror(f) || *len == OS_TEXT_MAX) {   // (unread, or too big to be what it says)
		free(text);
		text = NULL;
	}
	fclose(f);   // (only read)
	return text;
}

// Steam at root: its own library's Quake, and every other library's.
static void AddSteam(list_t *l, const char *root)
{
	char vdf[MAX_OSPATH], (*libs)[MAX_OSPATH];
	size_t len;
	char *text;
	int n, i;
	AddIfThere(l, root, OS_STEAM_GAME, "STEAM");
	if (snprintf(vdf, sizeof(vdf), "%s/" OS_STEAM_VDF, root) >= (int)sizeof(vdf) || !(text = ReadText(vdf, &len))) return;
	if ((libs = calloc(OS_STEAM_LIBS, sizeof(*libs))) != NULL) {
		n = QWLI_SteamLibraries(text, len, libs, OS_STEAM_LIBS);
		if (n > OS_STEAM_LIBS) QWL_TableFull("Steam libraries (OS_STEAM_LIBS)", OS_STEAM_LIBS);
		for (i = 0; i < n && i < OS_STEAM_LIBS; i++) AddIfThere(l, libs[i], OS_STEAM_GAME, "STEAM");
		free(libs);
	}
	free(text);
}

// The usual folders an ezQuake is put in, under base.
static const char *const usual[] = {
#ifdef _WIN32
	"nQuake", "Quake", "ezQuake", "Games/Quake", "Games/nQuake", "Games/ezQuake",
	"Program Files (x86)/Quake", "Program Files/Quake",
#elif defined(__APPLE__)
	"nQuake", "Quake", "ezQuake", "Games/Quake", "Library/Application Support/ezQuake",
#else
	".ezquake", "nquake", "nQuake", "quake", "Quake", "ezquake", "games/quake", "Games/Quake",
	".var/app/io.github.ezQuake/.ezquake",
#endif
};

static void AddUsual(list_t *l, const char *base)
{
	size_t i;
	for (i = 0; i < sizeof(usual) / sizeof(usual[0]); i++) AddIfThere(l, base, usual[i], "USUAL PLACE");
}

#ifdef _WIN32
// A string value from the registry into (dst, n): false when there's none,
// it isn't a string, or won't fit.
static qbool RegString(HKEY root, const char *key, const char *value, char *dst, size_t n)
{
	DWORD size = (DWORD)n;
	if (RegGetValueA(root, key, value, RRF_RT_REG_SZ, NULL, dst, &size) == ERROR_SUCCESS) return true;
	dst[0] = '\0';
	return false;
}

static void AddHandler(list_t *l, HKEY root)
{
	char cmd[MAX_OSPATH * 2], program[MAX_OSPATH];
	if (RegString(root, "Software\\Classes\\qw\\shell\\open\\command", NULL, cmd, sizeof(cmd))
	    && QWLI_CommandProgram(cmd, strlen(cmd), program, sizeof(program))) {
		AddProgram(l, program, "QW:// LINKS");
	}
}

// Whether s holds "quake", any case.
static qbool SaysQuake(const char *s)
{
	char low[OS_PART_MAX];
	size_t i;
	for (i = 0; i < sizeof(low) - 1 && s[i]; i++) low[i] = (char)tolower((unsigned char)s[i]);
	low[i] = '\0';
	return strstr(low, "quake") != NULL;
}

// Where a registry list keeps installed things: its key, the value naming
// each, the value with its folder, and what a card says it was.
typedef struct {
	HKEY        root;
	const char *key, *name_value, *path_value, *how;
} reg_list_t;

#define UNINSTALL "Microsoft\\Windows\\CurrentVersion\\Uninstall"
static const reg_list_t reg_lists[] = {   // GOG's games; any installed program named Quake: root, key, name value, path value, how
	{ HKEY_LOCAL_MACHINE, "Software\\WOW6432Node\\GOG.com\\Games", "gameName", "path", "GOG" },
	{ HKEY_LOCAL_MACHINE, "Software\\GOG.com\\Games", "gameName", "path", "GOG" },
	{ HKEY_CURRENT_USER, "Software\\" UNINSTALL, "DisplayName", "InstallLocation", "INSTALLED" },
	{ HKEY_LOCAL_MACHINE, "Software\\" UNINSTALL, "DisplayName", "InstallLocation", "INSTALLED" },
	{ HKEY_LOCAL_MACHINE, "Software\\WOW6432Node\\" UNINSTALL, "DisplayName", "InstallLocation", "INSTALLED" },
};
#undef UNINSTALL

// The subkeys of r's key whose name value says Quake: their folders.
static void AddRegistered(list_t *l, const reg_list_t *r)
{
	char sub[OS_PART_MAX], name[OS_PART_MAX], value[MAX_OSPATH], path[MAX_OSPATH];
	DWORD i, len;
	HKEY k;
	if (RegOpenKeyExA(r->root, r->key, 0, KEY_READ, &k) != ERROR_SUCCESS) return;
	for (i = 0; i < OS_KEYS_MAX; i++) {
		len = (DWORD)sizeof(sub);
		if (RegEnumKeyExA(k, i, sub, &len, NULL, NULL, NULL, NULL) != ERROR_SUCCESS) break;
		if (!RegString(k, sub, r->name_value, name, sizeof(name)) || !SaysQuake(name)) continue;
		if (!RegString(k, sub, r->path_value, value, sizeof(value))) continue;
		if (QWLI_AbsolutePath(value, strlen(value), path, sizeof(path))) Add(l, path, r->how);
	}
	RegCloseKey(k);
}

// Every ezQuake running now: its exe's folder.
static void AddRunning(list_t *l)
{
	char program[MAX_OSPATH];
	PROCESSENTRY32 pe;
	DWORD size;
	HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0), p;
	BOOL more;
	if (snap == INVALID_HANDLE_VALUE) return;
	pe.dwSize = sizeof(pe);
	for (more = Process32First(snap, &pe); more; more = Process32Next(snap, &pe)) {
		if (strncasecmp(pe.szExeFile, OS_EZQUAKE, sizeof(OS_EZQUAKE) - 1)) continue;
		if (!(p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pe.th32ProcessID))) continue;
		size = (DWORD)sizeof(program);
		if (QueryFullProcessImageNameA(p, 0, program, &size)) AddProgram(l, program, "RUNNING NOW");
		CloseHandle(p);
	}
	CloseHandle(snap);
}

static void AddFixedDrives(list_t *l)
{
	DWORD drives = GetLogicalDrives();
	char root[4] = "A:/";
	int d;
	for (d = 0; d < 26; d++) {
		root[0] = (char)('A' + d);
		root[2] = '/';
		if (!(drives & (1u << d)) || GetDriveTypeA(root) != DRIVE_FIXED) continue;
		root[2] = '\0';
		AddUsual(l, root);
	}
}

int QWLI_Candidates(qwli_candidate_t *out, int max)
{
	list_t l = { out, max, 0 };
	char steam[MAX_OSPATH];
	size_t i;
	AddHandler(&l, HKEY_CURRENT_USER);
	AddHandler(&l, HKEY_LOCAL_MACHINE);
	AddRunning(&l);
	if (RegString(HKEY_CURRENT_USER, "Software\\Valve\\Steam", "SteamPath", steam, sizeof(steam))) AddSteam(&l, steam);
	for (i = 0; i < sizeof(reg_lists) / sizeof(reg_lists[0]); i++) AddRegistered(&l, &reg_lists[i]);
	AddFixedDrives(&l);
	return l.n;
}
#else
#ifndef __APPLE__
// The qw:// handler: mimeapps.list's .desktop, its Exec='s program.
static void AddHandler(list_t *l, const char *home)
{
	char path[MAX_OSPATH], name[OS_PART_MAX], program[MAX_OSPATH], apps[3][MAX_OSPATH], config[MAX_OSPATH];
	qbool named;
	size_t len;
	char *text;
	int i, fit;
	if (QWL_Install_EnvDir("XDG_CONFIG_HOME", config, sizeof(config))) fit = snprintf(path, sizeof(path), "%s/mimeapps.list", config);
	else fit = snprintf(path, sizeof(path), "%s/.config/mimeapps.list", home);
	if (fit >= (int)sizeof(path) || !(text = ReadText(path, &len))) return;
	named = QWLI_QwHandler(text, len, name, sizeof(name));
	free(text);
	if (!named || snprintf(apps[0], sizeof(apps[0]), "%s/.local/share/applications", home) >= (int)sizeof(apps[0])) return;
	strlcpy(apps[1], "/usr/local/share/applications", sizeof(apps[1]));
	strlcpy(apps[2], "/usr/share/applications", sizeof(apps[2]));
	for (i = 0; i < 3; i++) {
		if (snprintf(path, sizeof(path), "%s/%s", apps[i], name) >= (int)sizeof(path) || !(text = ReadText(path, &len))) continue;
		if (QWLI_DesktopProgram(text, len, program, sizeof(program))) AddProgram(l, program, "QW:// LINKS");
		free(text);
		return;
	}
}
#endif

#ifdef __linux__
// Every ezQuake running now (its /proc/<pid>/exe): its folder.
static void AddRunning(list_t *l)
{
	char link_path[64], program[MAX_OSPATH];
	const char *file;
	struct dirent *e;
	ssize_t got;
	DIR *d = opendir("/proc");
	if (!d) return;
	while ((e = readdir(d)) != NULL) {
		if (e->d_name[0] < '0' || e->d_name[0] > '9') continue;
		if (snprintf(link_path, sizeof(link_path), "/proc/%s/exe", e->d_name) >= (int)sizeof(link_path)) continue;
		if ((got = readlink(link_path, program, sizeof(program) - 1)) <= 0) continue;   // (another user's, gone)
		program[got] = '\0';
		file = strrchr(program, '/');
		if (file && !strncasecmp(file + 1, OS_EZQUAKE, sizeof(OS_EZQUAKE) - 1)) AddProgram(l, program, "RUNNING NOW");
	}
	closedir(d);
}
#endif

int QWLI_Candidates(qwli_candidate_t *out, int max)
{
	list_t l = { out, max, 0 };
	char home[MAX_OSPATH], steam[MAX_OSPATH];
	if (!QWL_Install_EnvDir("HOME", home, sizeof(home))) return 0;
#ifdef __APPLE__
	if (snprintf(steam, sizeof(steam), "%s/Library/Application Support/Steam", home) < (int)sizeof(steam)) AddSteam(&l, steam);
	AddUsual(&l, home);
	AddIfThere(&l, "/Applications", "ezQuake", "USUAL PLACE");
	AddIfThere(&l, "/Applications", "nQuake", "USUAL PLACE");
#else
	AddHandler(&l, home);
#ifdef __linux__
	AddRunning(&l);
#endif
	if (snprintf(steam, sizeof(steam), "%s/.steam/steam", home) < (int)sizeof(steam)) AddSteam(&l, steam);
	if (snprintf(steam, sizeof(steam), "%s/.local/share/Steam", home) < (int)sizeof(steam)) AddSteam(&l, steam);
	AddUsual(&l, home);
	AddIfThere(&l, "/usr/share", "quake", "USUAL PLACE");
	AddIfThere(&l, "/usr/local/games", "quake", "USUAL PLACE");
	AddIfThere(&l, "/opt", "quake", "USUAL PLACE");
	AddIfThere(&l, "/opt", "ezquake", "USUAL PLACE");
#endif
	return l.n;
}
#endif

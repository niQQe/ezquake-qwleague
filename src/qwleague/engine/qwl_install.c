/*
QWLeague's install: where the client ships, where the player's game is, and
the OS's folder for temporary files — see qwl_install.h.

An install of the client is read-only on two platforms: an AppImage is a
sealed image, and writing inside a signed macOS .app breaks its signature.
So what we ship (the exe, our art in qwleague/, the shareware Quake in id1/)
stays where it's installed, and what's the player's (their paks, qw/,
ezquake/, the configs, the session) goes in a game folder of their own.
Windows keeps both in one: the install is per-user and writable
(%LOCALAPPDATA%), and ezQuake writes beside itself. -basedir still names
the game folder (a dev folder, a portable install).

Temporary files: the engine unpacks an archive's entry into one to seek in
it (vfs_zip.c, a map in a .pk3). Our Windows build's C runtime is msvcrt,
whose tmpfile() makes its file in the root of C:\, refused without admin
rights, which left vfs_zip.c on its slow way (reading up to the position
again). So the engine takes them from here (vfs_os.c's FS_OpenTemp), in
%TEMP%.

The client's home is inside that folder too. ezQuake's is the old ezQuake's
(Documents\ezQuake, ~/.ezquake): at start it reads its config from there
before the game folder's, and with cfg_use_home writes there, so a player
moving to this client would find the two sharing one config.
*/

#include "quakedef.h"
#include "qwl_install.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <errno.h>
#include <sys/stat.h>
#include <SDL_filesystem.h>
#include <SDL_stdinc.h>
#endif

#define INSTALL_HOME  "home"       // the client's home, in the game folder
#define INSTALL_QUAKE "id1"        // the Quake we ship, in the install
#ifdef __APPLE__
#define DATA_UNDER    "Library/Application Support/QWLeague"   // the game folder, under $HOME
#else
#define DATA_UNDER    "qwleague"                               // ...under $XDG_DATA_HOME
#define DATA_SHARE    ".local/share"                           // ...its default, under $HOME
#endif
#define DATA_MODE     0700         // a game folder made here: the player's alone (the session is in it)
#ifdef _WIN32
#define TEMP_PREFIX   L"qwl"       // a temporary file's name's start (GetTempFileNameW takes three)
#endif

qbool QWL_Install_Dir(char *dst, size_t n)
{
#ifdef _WIN32
	DWORD len = GetModuleFileNameA(NULL, dst, (DWORD)n);   // (the ANSI code page, as the engine's own paths: fopen takes them)
	char *c, *file = NULL;
	if (len && len < n) {
		for (c = dst; *c; c++) {
			if (*c == '\\') *c = '/';
			if (*c == '/') file = c;
		}
	}
	if (!file) {   // (none, cut short, or no folder in it)
		dst[0] = '\0';
		return false;
	}
	*file = '\0';
	return true;
#else
	char *base = SDL_GetBasePath();   // (the exe's folder, a bundle's Resources: with a slash at the end)
	size_t len = base ? strlen(base) : 0;
	if (len < 2 || len >= n) {
		SDL_free(base);
		dst[0] = '\0';
		return false;
	}
	memcpy(dst, base, len + 1);
	SDL_free(base);
	if (dst[len - 1] == '/') dst[len - 1] = '\0';
	return true;
#endif
}

#ifdef _WIN32
qbool QWL_Install_DataDir(char *dst, size_t n)
{
	return QWL_Install_Dir(dst, n);
}
#else
// Whether v is a path from the environment as it may be used: absolute, no
// "..", no control bytes, room for what goes under it.
static qbool EnvPath(const char *v)
{
	size_t i;
	if (!v || v[0] != '/' || strstr(v, "/../") || (strlen(v) >= 3 && !strcmp(v + strlen(v) - 3, "/.."))) return false;
	for (i = 0; v[i]; i++) {
		if ((unsigned char)v[i] < 0x20 || v[i] == 0x7f) return false;
	}
	return i < MAX_OSPATH / 2;
}

qbool QWL_Install_EnvDir(const char *var, char *dst, size_t n)
{
	const char *v = getenv(var);
	if (EnvPath(v) && strlcpy(dst, v, n) < n) return true;
	dst[0] = '\0';
	return false;
}

// path and every folder above it made (owner-only for the ones made here):
// false when one can't be, or it isn't a folder.
static qbool MakeDirs(char *path)
{
	struct stat st;
	char *c;
	for (c = path + 1; *c; c++) {
		if (*c != '/') continue;
		*c = '\0';
		if (mkdir(path, DATA_MODE) != 0 && errno != EEXIST) {
			*c = '/';
			return false;
		}
		*c = '/';
	}
	if (mkdir(path, DATA_MODE) != 0 && errno != EEXIST) return false;
	return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

qbool QWL_Install_DataDir(char *dst, size_t n)
{
	char home[MAX_OSPATH];
#ifndef __APPLE__
	char xdg[MAX_OSPATH];
#endif
	qbool has_home = QWL_Install_EnvDir("HOME", home, sizeof(home));
	int len;
#ifdef __APPLE__
	len = has_home ? snprintf(dst, n, "%s/" DATA_UNDER, home) : -1;
#else
	if (QWL_Install_EnvDir("XDG_DATA_HOME", xdg, sizeof(xdg))) len = snprintf(dst, n, "%s/" DATA_UNDER, xdg);
	else len = has_home ? snprintf(dst, n, "%s/" DATA_SHARE "/" DATA_UNDER, home) : -1;
#endif
	if (len < 0 || len >= (int)n || !MakeDirs(dst)) {
		dst[0] = '\0';
		return false;
	}
	return true;
}
#endif

const char *QWL_Install_Home(void)
{
	static char home[MAX_OSPATH];
	if (snprintf(home, sizeof(home), "%s/" INSTALL_HOME, com_basedir) >= (int)sizeof(home)) home[0] = '\0';
	return home;
}

const char *QWL_Install_ShippedQuake(void)
{
	static char quake[MAX_OSPATH];
	char install[MAX_OSPATH];
	if (!QWL_Install_Dir(install, sizeof(install))) return NULL;
#ifdef _WIN32
	if (!strcasecmp(install, com_basedir)) return NULL;   // (Windows' paths: any case)
#else
	if (!strcmp(install, com_basedir)) return NULL;
#endif
	if (snprintf(quake, sizeof(quake), "%s/" INSTALL_QUAKE, install) >= (int)sizeof(quake)) return NULL;
	return quake;
}

FILE *QWL_Install_TempFile(void)
{
#ifdef _WIN32
	// wide: %TEMP% is under the player's profile, whose name the ANSI code page may not hold
	wchar_t dir[MAX_PATH + 1], name[MAX_PATH];
	DWORD len = GetTempPathW(sizeof(dir) / sizeof(*dir), dir);
	FILE *f;
	if (!len || len >= sizeof(dir) / sizeof(*dir)) return NULL;
	if (!GetTempFileNameW(dir, TEMP_PREFIX, 0, name)) return NULL;   // (made, empty, a name of its own)
	f = _wfopen(name, L"w+bD");   // D: deleted when it's closed, or when the process ends
	if (!f) DeleteFileW(name);   // (its result ignored: failing, it leaves an empty file in %TEMP%, nothing more)
	return f;
#else
	return tmpfile();
#endif
}

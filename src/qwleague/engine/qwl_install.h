/*
QWLeague's install: where the client ships (read-only), where the
player's game is (writable), and the OS's folder for temporary files —
see qwl_install.c.
*/

#ifndef QWL_INSTALL_H
#define QWL_INSTALL_H

// The folder the client ships in (read-only: an AppImage, a signed .app):
// its exe's, the bundle's Resources on macOS, '/' separated, no slash at the
// end. Into (dst, n): false, dst "", when it can't be found or won't fit.
// Any thread.
qbool QWL_Install_Dir(char *dst, size_t n);

// The player's game folder when -basedir names none: the exe's on Windows
// (its install is per-user and writable), $XDG_DATA_HOME/qwleague on Linux
// and BSD (~/.local/share/qwleague without it), ~/Library/Application
// Support/QWLeague on macOS; made if it's missing. Into (dst, n): false, dst
// "", when it can't be named or made (fs.c then takes the current folder, as
// upstream does). Main thread, at start (fs.c).
qbool QWL_Install_DataDir(char *dst, size_t n);

#ifndef _WIN32
// The environment variable var as a folder to use: absolute, no "..", no
// control bytes, room left under it. Into (dst, n): false, dst "", when it's
// unset or isn't that. Any thread (the environment isn't changed after start).
qbool QWL_Install_EnvDir(const char *var, char *dst, size_t n);
#endif

// The client's home (ezQuake's, before it adds its /ezQuake): <game
// folder>/home, never the old ezQuake's (Documents\ezQuake, ~/.ezquake),
// whose config this client would read at start and write to with
// cfg_use_home. Borrowed: static, till the next call; "" (no home, as
// -nohome) when it won't fit. Main thread, at start (fs.c, com_basedir set).
const char *QWL_Install_Home(void);

// <install>/id1, the Quake the client ships (shareware), searched under the
// player's own id1; NULL when the install is the game folder (its id1 is
// both) or can't be found. Borrowed as QWL_Install_Home. Main thread, at
// start (fs.c, com_basedir set).
const char *QWL_Install_ShippedQuake(void);

// A new, empty temporary file, opened "w+b", in the OS's folder for them
// (%TEMP% on Windows, where msvcrt's tmpfile() makes its file in C:\ and is
// refused without admin rights; tmpfile() elsewhere). Returns owned: fclose
// it, which deletes it (as does the process ending). NULL when it can't be
// made. Any thread.
FILE *QWL_Install_TempFile(void);

#endif // QWL_INSTALL_H

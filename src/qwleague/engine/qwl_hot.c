/*
QWLeague UI live reload — dev client only (QWL_HOT; target ezquake-hot).

In the dev client the UI (qwl_screen.c + qwl_ui.c) is built as
qwl_ui.dll next to the exe instead of being linked in. This file stands in
for the Menu_QWLeague_* entry points menu.c calls and forwards them to the
DLL. Twice a second it looks at the DLL's timestamp; when a new build lands
it saves the screen's state, unloads the old copy, loads the new one and
restores the state — the client never restarts.

Windows locks a loaded DLL, so what gets loaded is a copy in %TEMP%; the
build is free to replace qwl_ui.dll at any time (tools/qwl_dev.sh watch
renames it into place, so a half-written file is never seen).

Cvars and commands are owned by the exe (qwl_host.c) — the engine keeps
pointers to them, which must outlive any one copy of the DLL. What the DLL
made itself (its pictures' textures) it frees in Menu_QWLeague_Unload, called
before it goes.
*/

#include "quakedef.h"
#include "menu.h"
#include "qwl_screen.h"
#include "qwl_host.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <limits.h>

typedef void   (*init_fn)(void);
typedef void   (*draw_fn)(void);
typedef void   (*key_fn)(int key, wchar unichar);
typedef qbool  (*mouse_fn)(const mouse_state_t *ms);
typedef void   (*command_fn)(const char *name);
typedef size_t (*persist_fn)(void *buf, size_t cap, qbool save);

static struct {
	HMODULE    dll;
	init_fn    init, enter, unload;
	draw_fn    draw, overlay, frame;
	key_fn     key;
	mouse_fn   mouse;
	command_fn command;
	persist_fn persist;
} ui;

static char      src_path[MAX_PATH];   // <exe dir>\qwl_ui.dll
static char      art_path[MAX_PATH];   // <exe dir>\qwleague\gfx\qwl\baked.stamp (tools/qwl_assets.py)
static FILETIME  art_time;
static char      live_path[MAX_PATH];  // the copy currently loaded
static FILETIME  src_time;
static double    next_check;
static int       generation;
static unsigned char saved[64 * 1024]; // screen state across a reload
static size_t    saved_len;

// Also written to qwl_hot.log next to the exe: Com_Printf output before the
// console is up is lost, and a load that crashes leaves nothing else behind.
static void Log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void Log(const char *fmt, ...)
{
	char msg[512], path[MAX_PATH], *slash;
	va_list ap;
	FILE *f;
	va_start(ap, fmt);
	vsnprintf(msg, sizeof(msg), fmt, ap);
	va_end(ap);
	Com_Printf("qwl hot: %s\n", msg);
	GetModuleFileNameA(NULL, path, sizeof(path));
	slash = strrchr(path, '\\');
	if (slash) strlcpy(slash + 1, "qwl_hot.log", sizeof(path) - (slash + 1 - path));
	if ((f = fopen(path, "ab"))) {   // (a dev log: a line that couldn't be written has nowhere else to be said)
		fprintf(f, "%.3f %s\n", Sys_DoubleTime(), msg);
		fclose(f);
	}
}

static qbool FileTime(const char *path, FILETIME *out)
{
	WIN32_FILE_ATTRIBUTE_DATA a;
	if (!GetFileAttributesExA(path, GetFileExInfoStandard, &a)) return false;
	*out = a.ftLastWriteTime;
	return true;
}

static qbool SourceTime(FILETIME *out) { return FileTime(src_path, out); }

static void Unload(void)
{
	if (!ui.dll) return;
	if (ui.persist) saved_len = ui.persist(saved, sizeof(saved), true);
	if (saved_len > sizeof(saved)) {   // (persist says what it needed: past the buffer, the state's cut short)
		Log("the screen's state is %u bytes, more than the %u kept: not restored",
		    saved_len > UINT_MAX ? UINT_MAX : (unsigned)saved_len, (unsigned)sizeof(saved));
		saved_len = 0;
	}
	if (ui.unload) ui.unload();   // its textures freed while its code's still there
	FreeLibrary(ui.dll);
	DeleteFileA(live_path);
	memset(&ui, 0, sizeof(ui));
}

static qbool Load(void)
{
	char tmp[MAX_PATH];
	DWORD n;
	HMODULE dll;

	if (!SourceTime(&src_time)) {
		Log("%s not found", src_path);
		return false;
	}
	n = GetTempPathA(sizeof(tmp), tmp);
	if (!n || n >= sizeof(tmp)) {
		Log("no temp folder to load the UI from (%lu)", (unsigned long)GetLastError());
		return false;
	}
	snprintf(live_path, sizeof(live_path), "%sqwl_ui_live_%lu_%d.dll", tmp, (unsigned long)GetCurrentProcessId(), ++generation);
	if (!CopyFileA(src_path, live_path, FALSE)) {
		Log("can't copy %s (%lu)", src_path, (unsigned long)GetLastError());
		return false;
	}
	dll = LoadLibraryA(live_path);
	if (!dll) {
		Log("can't load %s (%lu)", live_path, (unsigned long)GetLastError());
		DeleteFileA(live_path);
		return false;
	}
	ui.dll     = dll;
	ui.init    = (init_fn)(void (*)(void))GetProcAddress(dll, "Menu_QWLeague_Init");
	ui.enter   = (init_fn)(void (*)(void))GetProcAddress(dll, "Menu_QWLeague_Enter");
	ui.draw    = (draw_fn)(void (*)(void))GetProcAddress(dll, "Menu_QWLeague_Draw");
	ui.overlay = (draw_fn)(void (*)(void))GetProcAddress(dll, "Menu_QWLeague_DrawOverlay");
	ui.frame   = (draw_fn)(void (*)(void))GetProcAddress(dll, "Menu_QWLeague_Frame");
	ui.key     = (key_fn)(void (*)(void))GetProcAddress(dll, "Menu_QWLeague_Key");
	ui.mouse   = (mouse_fn)(void (*)(void))GetProcAddress(dll, "Menu_QWLeague_Mouse_Event");
	ui.command = (command_fn)(void (*)(void))GetProcAddress(dll, "Menu_QWLeague_Command");
	ui.persist = (persist_fn)(void (*)(void))GetProcAddress(dll, "Menu_QWLeague_Persist");
	ui.unload  = (init_fn)(void (*)(void))GetProcAddress(dll, "Menu_QWLeague_Unload");
	if (!ui.init || !ui.enter || !ui.draw || !ui.key || !ui.mouse || !ui.command) {
		Log("%s is missing entry points", src_path);
		FreeLibrary(dll);
		DeleteFileA(live_path);
		memset(&ui, 0, sizeof(ui));
		return false;
	}
	Log("loaded %s", live_path);
	ui.init();
	if (saved_len && ui.persist) ui.persist(saved, saved_len, false);
	return true;
}

static void CheckReload(void)
{
	FILETIME t;
	if (curtime < next_check) return;
	next_check = curtime + 0.5;
	// a fresh asset bake: drop the cached pictures so they're read again
	if (FileTime(art_path, &t) && CompareFileTime(&t, &art_time)) {
		qbool first = !art_time.dwLowDateTime && !art_time.dwHighDateTime;
		art_time = t;
		if (!first && ui.command) {
			ui.command("qwl_reload");
			Log("art re-read");
		}
	}
	if (!SourceTime(&t) || (ui.dll && !CompareFileTime(&t, &src_time))) return;
	Unload();
	if (Load()) {
		Log("UI reloaded (#%d)", generation);
		ui.enter();
	}
}

void Menu_QWLeague_Init(void)
{
	char *slash;
	QWL_Host_Init();
	GetModuleFileNameA(NULL, src_path, sizeof(src_path));
	slash = strrchr(src_path, '\\');
	strlcpy(art_path, src_path, sizeof(art_path));
	strlcpy(slash ? slash + 1 : src_path, "qwl_ui.dll", sizeof(src_path) - (slash ? slash + 1 - src_path : 0));
	slash = strrchr(art_path, '\\');
	strlcpy(slash ? slash + 1 : art_path, "qwleague\\gfx\\qwl\\baked.stamp", sizeof(art_path) - (slash ? slash + 1 - art_path : 0));
	if (Load()) Log("live UI from %s", src_path);
}

void Menu_QWLeague_Enter(void)
{
	if (ui.enter) ui.enter();
}

void Menu_QWLeague_Draw(void)
{
	if (ui.draw) ui.draw();
}

// Every frame, screen up or not, before anything's drawn: the one place a new
// build swaps in (never between two draws of one frame, whose batch would
// still hold the old one's textures).
void Menu_QWLeague_Frame(void)
{
	CheckReload();
	if (ui.frame) ui.frame();
}

void Menu_QWLeague_DrawOverlay(void)
{
	if (ui.overlay) ui.overlay();
}

void Menu_QWLeague_Key(int key, wchar unichar)
{
	if (ui.key) {
		ui.key(key, unichar);
	}
	else if (key == K_ESCAPE || key == '`' || key == '~') {
		// no UI loaded: never trap the player on a blank screen
		key_dest = key_console;
		m_state = m_none;
	}
}

qbool Menu_QWLeague_Mouse_Event(const mouse_state_t *ms)
{
	return ui.mouse ? ui.mouse(ms) : false;
}

void Menu_QWLeague_Command(const char *name)
{
	if (ui.command) ui.command(name);
	else Log("no UI loaded");
}

size_t Menu_QWLeague_Persist(void *buf, size_t cap, qbool save)
{
	return ui.persist ? ui.persist(buf, cap, save) : 0;
}

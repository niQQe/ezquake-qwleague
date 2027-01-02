/*
QWLeague Setup: its one window, and starting. INSTALL (with where to and
the shortcuts), then each step with its bar (the release asked for, the
files there checked, the rest downloading, installing), then QWLeague
installed: PLAY starts it, CLOSE doesn't. Failed: why, and TRY AGAIN. Run as
uninstall.exe (the uninstall entry's) it copies itself out of the install
and runs from there (/uninstall <dir>): UNINSTALL, and whether the player's
own files go too. Borderless and layered (its rounded card, shadow and
carousel are qwl_setup_draw.c's), redrawn every frame, dragged by the card,
sized for the monitor (its DPI, smaller when it wouldn't fit). The work is
qwl_setup_install.c's, on its worker. See qwl_setup.h.
*/

#include "qwl_setup.h"

#define COBJMACROS
#include <objbase.h>
#include <shellapi.h>
#include <shobjidl.h>

#include "qwl_setup_res.h"

#define FRAME_MS 16    // redrawn this often (the carousel, the bars)
#define RATE_S   0.5   // the download's speed measured over this long...
#define RATE_K   0.3   // ...each measure this much of the shown speed

static struct {
	HWND         wnd;
	HINSTANCE    inst;
	setup_view_t v;
	hit_t        down;           // pressed on (released on it too: a click)
	double       rate_t;         // the speed's last measure: when, the bytes in then
	int64_t      rate_done;
} win;
static int preview = -1;   // /preview's phase (-1: none)

// The download's speed from what's in now (st), smoothed.
static void Measure(const setup_status_t *st)
{
	double now = (double)GetTickCount64() / 1000.0, r;
	if (st->phase != SP_DOWNLOADING || st->done < win.rate_done || !win.rate_t) {
		win.rate_t = now;
		win.rate_done = st->done;
		win.v.rate = 0;
		return;
	}
	if (now - win.rate_t < RATE_S) return;
	r = (double)(st->done - win.rate_done) / (now - win.rate_t);
	win.v.rate = win.v.rate > 0 ? win.v.rate + (r - win.v.rate) * RATE_K : r;
	win.rate_t = now;
	win.rate_done = st->done;
}

static void Redraw(void)
{
	setup_status_t st;
	if (IsIconic(win.wnd)) return;
	Setup_Status(&st);
	Measure(&st);
	Draw_Show(win.wnd, &win.v, &st);
}

// The room on the install folder's drive, for the first screen.
static void Room(void)
{
	wchar_t root[4];
	ULARGE_INTEGER free_bytes;
	win.v.room[0] = '\0';
	if (wcslen(win.v.dir) < 3 || win.v.dir[1] != L':') return;
	root[0] = win.v.dir[0];
	root[1] = L':';
	root[2] = L'\\';
	root[3] = L'\0';
	if (GetDiskFreeSpaceExW(root, &free_bytes, NULL, NULL)) {
		snprintf(win.v.room, sizeof(win.v.room), "%.1f GB free on %c:", (double)free_bytes.QuadPart / BYTES_GB, (char)root[0]);
	}
}

static hit_t HitAt(int x, int y)
{
	setup_status_t st;
	POINT p;
	hit_t h;
	Setup_Status(&st);
	p.x = x;
	p.y = y;
	for (h = HIT_CLOSE; h <= HIT_LAST; h++) {
		RECT r = Draw_Hit(&win.v, h, st.phase);
		if (PtInRect(&r, p)) return h;
	}
	return HIT_NONE;
}

// ---------------------------------------------------------------------------
// what the player does

// The folder picker: a folder of its own under what they pick (unless it's
// empty, or an install already).
static void PickDir(void)
{
	IFileOpenDialog *dlg = NULL;
	IShellItem *item = NULL;
	wchar_t *picked = NULL, probe[SETUP_PATH], dir[SETUP_PATH];
	WIN32_FIND_DATAW fd;
	HANDLE h;
	DWORD opts;
	int k;
	if (FAILED(CoCreateInstance(&CLSID_FileOpenDialog, NULL, CLSCTX_INPROC_SERVER, &IID_IFileOpenDialog, (void **)&dlg))) return;
	if (SUCCEEDED(IFileOpenDialog_GetOptions(dlg, &opts)) && SUCCEEDED(IFileOpenDialog_SetOptions(dlg, opts | FOS_PICKFOLDERS))
	    && SUCCEEDED(IFileOpenDialog_Show(dlg, win.wnd)) && SUCCEEDED(IFileOpenDialog_GetResult(dlg, &item))
	    && SUCCEEDED(IShellItem_GetDisplayName(item, SIGDN_FILESYSPATH, &picked)) && picked[0]
	    && Setup_JoinW(picked, L"*", probe, SETUP_PATH)) {
		h = FindFirstFileW(probe, &fd);
		while (h != INVALID_HANDLE_VALUE && (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) && FindNextFileW(h, &fd)) {
		}
		if (h == INVALID_HANDLE_VALUE || !wcscmp(fd.cFileName, L"..")
		    || (Setup_JoinW(picked, L"qwleague_install.json", probe, SETUP_PATH) && GetFileAttributesW(probe) != INVALID_FILE_ATTRIBUTES)) {
			k = _snwprintf(dir, SETUP_PATH, L"%ls", picked);   // (empty, or an install: there)
		}
		else k = _snwprintf(dir, SETUP_PATH, L"%ls%lsQWLeague", picked, picked[wcslen(picked) - 1] == L'\\' ? L"" : L"\\");
		if (k >= 0 && k < SETUP_PATH) memcpy(win.v.dir, dir, sizeof(win.v.dir));   // (too long: the folder kept as it was)
		if (h != INVALID_HANDLE_VALUE) FindClose(h);
	}
	CoTaskMemFree(picked);
	if (item) IShellItem_Release(item);
	IFileOpenDialog_Release(dlg);
	win.v.refused[0] = '\0';
	Setup_DirRefused(win.v.dir, win.v.refused, sizeof(win.v.refused));
	Room();
}

static void Go(void)
{
	setup_job_t job;
	memset(&job, 0, sizeof(job));
	memcpy(job.dir, win.v.dir, sizeof(job.dir));
	job.desktop = win.v.desktop;
	job.startmenu = win.v.startmenu;
	job.wipe = win.v.wipe;
	job.notify = win.wnd;
	if (win.v.uninstall) Setup_StartUninstall(&job);
	else Setup_StartInstall(&job);
}

// The installed client started, the window gone; or why it couldn't, on the
// done screen (it's installed: not a failed install).
static void Play(void)
{
	if (!Setup_Launch(win.v.dir)) {
		strlcpy(win.v.note, "It couldn't start from here: open QWLeague from the Start menu.", sizeof(win.v.note));
		return;
	}
	PostMessageW(win.wnd, WM_CLOSE, 0, 0);
}

static void Press(hit_t hit)
{
	setup_status_t st;
	RECT at;
	Setup_Status(&st);
	at = Draw_Hit(&win.v, hit, st.phase);
	if (IsRectEmpty(&at)) return;   // (not on screen now: Enter while it's working)
	if (hit == HIT_CLOSE || hit == HIT_SECOND || (hit == HIT_MAIN && st.phase == SP_REMOVED)) {
		PostMessageW(win.wnd, WM_CLOSE, 0, 0);
	}
	else if (hit == HIT_MIN) ShowWindow(win.wnd, SW_MINIMIZE);
	else if (hit >= HIT_DOT0 && hit <= HIT_LAST) Draw_Slide(hit - HIT_DOT0);
	else if (hit == HIT_CHANGE) PickDir();
	else if (hit == HIT_CHECK && win.v.uninstall) win.v.wipe = !win.v.wipe;
	else if (hit == HIT_CHECK) win.v.desktop = !win.v.desktop;
	else if (hit == HIT_CHECK2) win.v.startmenu = !win.v.startmenu;
	else if (hit == HIT_MAIN && st.phase == SP_DONE) Play();
	else if (hit == HIT_MAIN && st.phase == SP_FAILED) Setup_SetPhase(SP_WELCOME);   // (TRY AGAIN: the folder can change)
	else if (hit == HIT_MAIN && !win.v.refused[0]) Go();
	Redraw();
}

static void Hover(int x, int y)
{
	hit_t h = HitAt(x, y);
	TRACKMOUSEEVENT tme;
	if (h == win.v.hot) return;
	win.v.hot = h;
	memset(&tme, 0, sizeof(tme));
	tme.cbSize = sizeof(tme);
	tme.dwFlags = TME_LEAVE;
	tme.hwndTrack = win.wnd;
	TrackMouseEvent(&tme);
	Redraw();
}

// The scale for a monitor's DPI and its work area (smaller when the card wouldn't fit).
static float ScaleFor(HMONITOR mon, UINT dpi)
{
	MONITORINFO mi;
	mi.cbSize = sizeof(mi);
	if (!GetMonitorInfoW(mon, &mi)) return dpi / 96.0f;
	return Draw_FitScale(dpi, mi.rcWork.right - mi.rcWork.left, mi.rcWork.bottom - mi.rcWork.top);
}

static void Resized(UINT dpi, const RECT *at)
{
	SIZE size;
	win.v.scale = ScaleFor(MonitorFromRect(at, MONITOR_DEFAULTTONEAREST), dpi);
	Draw_Art(&win.v);
	size = Draw_WindowSize(win.v.scale);
	SetWindowPos(win.wnd, NULL, at->left, at->top, size.cx, size.cy, SWP_NOZORDER | SWP_NOACTIVATE);
	Redraw();
}

// Where the pointer is: a control's (a click), the card's (dragged by it), or the shadow (nothing).
static LRESULT HitTest(HWND w, LPARAM lp)
{
	POINT p;
	p.x = (short)LOWORD(lp);
	p.y = (short)HIWORD(lp);
	ScreenToClient(w, &p);
	if (!Draw_OnCard(&win.v, p.x, p.y)) return HTNOWHERE;
	return HitAt(p.x, p.y) == HIT_NONE ? HTCAPTION : HTCLIENT;
}

static LRESULT CALLBACK WndProc(HWND w, UINT msg, WPARAM wp, LPARAM lp)
{
	switch (msg) {
	case WM_NCHITTEST:   return HitTest(w, lp);
	case WM_SETCURSOR:
		if (LOWORD(lp) != HTCLIENT) break;
		SetCursor(LoadCursorW(NULL, (LPCWSTR)(win.v.hot != HIT_NONE ? IDC_HAND : IDC_ARROW)));
		return TRUE;
	case WM_MOUSEMOVE:   Hover((short)LOWORD(lp), (short)HIWORD(lp)); return 0;
	case WM_MOUSELEAVE:  win.v.hot = HIT_NONE; Redraw(); return 0;
	case WM_LBUTTONDOWN: win.down = HitAt((short)LOWORD(lp), (short)HIWORD(lp)); return 0;
	case WM_LBUTTONUP:
		if (win.down != HIT_NONE && win.down == HitAt((short)LOWORD(lp), (short)HIWORD(lp))) Press(win.down);
		win.down = HIT_NONE;
		return 0;
	case WM_KEYDOWN:
		if (wp == VK_RETURN) Press(HIT_MAIN);
		else if (wp == VK_ESCAPE) Press(HIT_CLOSE);
		return 0;
	case WM_SETUP_TICK:  // falls through
	case WM_TIMER:       Redraw(); return 0;
	case WM_DPICHANGED:  Resized(HIWORD(wp), (const RECT *)lp); return 0;
	case WM_CLOSE:       Setup_Stop(); DestroyWindow(w); return 0;
	case WM_DESTROY:     PostQuitMessage(0); return 0;
	}
	return DefWindowProcW(w, msg, wp, lp);
}

// ---------------------------------------------------------------------------
// starting

typedef enum { HAND_NONE, HAND_OFF, HAND_FAILED } hand_t;

// Run as uninstall.exe (in the install): copied out to the temp folder and
// started from there (/uninstall <dir>), so the install's folder can go.
// HAND_NONE when it isn't that; HAND_FAILED when the copy couldn't start
// (another uninstaller still running, say).
static hand_t HandOff(void)
{
	wchar_t self[SETUP_PATH], tmp[SETUP_PATH], cmd[SETUP_PATH * 3], *name;
	STARTUPINFOW si;
	PROCESS_INFORMATION pi;
	DWORD len = GetModuleFileNameW(NULL, self, SETUP_PATH), t;
	int k;
	if (!len || len >= SETUP_PATH || !(name = wcsrchr(self, L'\\')) || _wcsicmp(name + 1, SETUP_UNINSTALL)) return HAND_NONE;
	t = GetTempPathW(SETUP_PATH - 32, tmp);
	if (!t || t >= SETUP_PATH - 32 || _snwprintf(tmp + t, 32, L"qwleague-uninstall.exe") < 0) return HAND_FAILED;   // (fits: 22 < 32)
	if (!CopyFileW(self, tmp, FALSE)) return HAND_FAILED;
	*name = L'\0';   // (self: the install's folder now)
	k = _snwprintf(cmd, SETUP_PATH * 3, L"\"%ls\" /uninstall \"%ls\"", tmp, self);
	if (k < 0 || k >= SETUP_PATH * 3) return HAND_FAILED;
	memset(&si, 0, sizeof(si));
	si.cb = sizeof(si);
	if (!CreateProcessW(tmp, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) return HAND_FAILED;
	CloseHandle(pi.hThread);
	CloseHandle(pi.hProcess);
	return HAND_OFF;
}

// The command line read: /uninstall <dir> makes the window an uninstaller;
// /preview <phase> shows that screen made up (the shots), nothing run.
static void ReadArgs(void)
{
	int n;
	wchar_t **argv = CommandLineToArgvW(GetCommandLineW(), &n);
	if (argv && n == 3 && !_wcsicmp(argv[1], L"/uninstall") && wcslen(argv[2]) < SETUP_PATH) {
		win.v.uninstall = true;
		memcpy(win.v.dir, argv[2], (wcslen(argv[2]) + 1) * sizeof(wchar_t));
	}
	else if (argv && n == 3 && !_wcsicmp(argv[1], L"/preview")) preview = (int)wcstol(argv[2], NULL, 10);
	LocalFree(argv);
}

static qbool MakeWindow(int show)
{
	WNDCLASSEXW wc;
	POINT at = { 0, 0 };
	HMONITOR mon = MonitorFromPoint(at, MONITOR_DEFAULTTOPRIMARY);
	MONITORINFO mi;
	SIZE size;
	memset(&wc, 0, sizeof(wc));
	wc.cbSize = sizeof(wc);
	wc.lpfnWndProc = WndProc;
	wc.hInstance = win.inst;
	wc.hIcon = LoadIconW(win.inst, MAKEINTRESOURCEW(RES_ICON));
	wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
	wc.lpszClassName = L"QWLeagueSetup";
	if (!RegisterClassExW(&wc)) return false;
	mi.cbSize = sizeof(mi);
	if (!GetMonitorInfoW(mon, &mi)) SetRect(&mi.rcWork, 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN));
	win.v.scale = ScaleFor(mon, GetDpiForSystem());
	size = Draw_WindowSize(win.v.scale);
	win.wnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_APPWINDOW, wc.lpszClassName,
	                          win.v.uninstall ? L"Uninstall QWLeague" : L"QWLeague Setup", WS_POPUP | WS_MINIMIZEBOX | WS_SYSMENU,
	                          (mi.rcWork.left + mi.rcWork.right - size.cx) / 2, (mi.rcWork.top + mi.rcWork.bottom - size.cy) / 2,
	                          size.cx, size.cy, NULL, NULL, win.inst, NULL);
	if (!win.wnd) return false;
	win.v.scale = ScaleFor(mon, GetDpiForWindow(win.wnd));
	Draw_Art(&win.v);
	size = Draw_WindowSize(win.v.scale);
	SetWindowPos(win.wnd, NULL, (mi.rcWork.left + mi.rcWork.right - size.cx) / 2, (mi.rcWork.top + mi.rcWork.bottom - size.cy) / 2, size.cx,
	             size.cy, SWP_NOZORDER | SWP_NOACTIVATE);
	Redraw();
	ShowWindow(win.wnd, show);
	SetTimer(win.wnd, 1, FRAME_MS, NULL);
	return true;
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, PWSTR cmdline, int show)
{
	MSG msg;
	hand_t hand;
	// a DLL loaded from now on (COM's, the shell's) from System32, never Setup's own folder: Downloads is anyone's
	// (its failure ignored: it's in every Windows we run on, and WinHTTP is loaded from System32 regardless)
	SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32);
	win.inst = inst;
	hand = HandOff();
	if (hand == HAND_OFF) return 0;
	if (hand == HAND_FAILED) {
		MessageBoxW(NULL, L"The uninstaller couldn't start. Close any other QWLeague uninstaller, then try again.", L"Uninstall QWLeague",
		            MB_ICONERROR);
		return 1;
	}
	if (FAILED(CoInitializeEx(NULL, COINIT_APARTMENTTHREADED))) return 1;
	ReadArgs();
	if (!Setup_Init()) {
		MessageBoxW(NULL, L"Windows' internet access couldn't start.", L"QWLeague Setup", MB_ICONERROR);
		return 1;
	}
	Draw_Init(inst);
	win.v.desktop = win.v.startmenu = true;
	if (win.v.uninstall) Setup_SetPhase(SP_UNINSTALL);
	else {
		Setup_DefaultDir(win.v.dir, SETUP_PATH);
		Setup_DirRefused(win.v.dir, win.v.refused, sizeof(win.v.refused));
		Room();
	}
	if (preview >= SP_WELCOME && preview <= SP_REMOVED) Setup_Preview((setup_phase_t)preview);
	if (!MakeWindow(show)) return 1;
	if (!win.v.uninstall && preview < 0) {
		setup_job_t probe;
		memset(&probe, 0, sizeof(probe));
		probe.notify = win.wnd;
		Setup_StartProbe(&probe);   // (failed: the first screen just doesn't say the size)
	}
	while (GetMessageW(&msg, NULL, 0, 0) > 0) {
		TranslateMessage(&msg);
		DispatchMessageW(&msg);
	}
	Draw_Free();
	CoUninitialize();
	return 0;
}

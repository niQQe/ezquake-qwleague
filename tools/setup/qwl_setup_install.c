/*
QWLeague Setup: the work, on its one worker thread. Installing: the API's
newest release asked for and read (the client's parser: paths that stay in
the install, real hashes, an https files_base), the files there already
checked by hash, the rest fetched (each through <file>.part, hashed as it
comes, refused unless it's the release's, then moved in), the index written
last (qwleague_install.json: the release, as the client's updater keeps
it), then this program kept as uninstall.exe, the shortcuts and the
uninstall entry. Uninstalling: what the index names removed, the shortcuts
and the entry, and the player's own files (configs, demos ...) only when
they say. The window reads its status (Setup_Status). See qwl_setup.h.
*/

#include "qwl_setup.h"
#include "qwl_sha256.h"
#include "qwl_update.h"
#include "qwl_update_internal.h"

#define COBJMACROS
#include <objbase.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <knownfolders.h>
#include <aclapi.h>
#include <sddl.h>

#define MANIFEST_MAX  ((size_t)1 << 20)    // the API's manifest at most (the client's UPDATE_MANIFEST)
#define HASH_PIECE    (1024 * 1024)        // a file there already read this much at a time to hash it
#define BUSY_TRIES    20                   // the client still letting go of its exe (uninstall): tried this often...
#define BUSY_MS       250                  // ...this far apart
#define UNINSTALL_KEY L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\QWLeague"
#define LINK_NAME     L"QWLeague.lnk"

static CRITICAL_SECTION setup_lock;   // guards st (Setup_Init)
static setup_status_t   st;           // ...what the window reads
static HANDLE           worker;       // the window's thread's: the one worker (NULL: none)
static LONG             stopping;     // set by Setup_Stop (Interlocked*): the worker gives up
static setup_job_t      job;          // the worker's copy of what it was asked (set before it starts)

// ---------------------------------------------------------------------------
// status

qbool Setup_Init(void)
{
	InitializeCriticalSection(&setup_lock);   // (can't fail since Vista)
	return Net_Init();
}

void Setup_Status(setup_status_t *out)
{
	EnterCriticalSection(&setup_lock);
	*out = st;
	LeaveCriticalSection(&setup_lock);
}

// The window told it's moved on.
static void Notify(void)
{
	PostMessageW(job.notify, WM_SETUP_TICK, 0, 0);
}

void Setup_SetPhase(setup_phase_t phase)
{
	EnterCriticalSection(&setup_lock);
	st.phase = phase;
	st.done = st.total = 0;
	st.why[0] = '\0';
	LeaveCriticalSection(&setup_lock);
}

void Setup_Preview(setup_phase_t phase)
{
	EnterCriticalSection(&setup_lock);
	st.phase = phase;
	st.total = (int64_t)412 << 20;
	st.done = st.total * 37 / 100;
	strlcpy(st.version, "2026.12.01-4f2a9c1e", sizeof(st.version));
	st.release = st.total;
	if (phase == SP_FAILED) strlcpy(st.why, "qwleague/qwl-ui.pk3 didn't come: no connection.", sizeof(st.why));
	LeaveCriticalSection(&setup_lock);
}

// A new phase from the worker, its bytes counted from 0 of total.
static void Tell(setup_phase_t phase, int64_t total)
{
	EnterCriticalSection(&setup_lock);
	st.phase = phase;
	st.done = 0;
	st.total = total;
	LeaveCriticalSection(&setup_lock);
	Notify();
}

// Bytes done of the phase's (no notice: the window's frame timer shows it;
// one per network piece flooded its queue, the window frozen behind it).
static void Progress(int64_t done)
{
	EnterCriticalSection(&setup_lock);
	st.done = done;
	LeaveCriticalSection(&setup_lock);
}

qbool Setup_Fail(const char *why)
{
	EnterCriticalSection(&setup_lock);
	st.phase = st.phase >= SP_UNINSTALL ? SP_UNINSTALL : SP_FAILED;
	strlcpy(st.why, why, sizeof(st.why));
	LeaveCriticalSection(&setup_lock);
	Notify();
	return false;
}

static qbool Stopping(void)
{
	return InterlockedCompareExchange(&stopping, 0, 0) != 0;
}

// ---------------------------------------------------------------------------
// files

static qbool Exists(const wchar_t *path)
{
	return GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES;
}

// path's size, -1 when there's no file there.
static int64_t FileSize(const wchar_t *path)
{
	WIN32_FILE_ATTRIBUTE_DATA a;
	if (!GetFileAttributesExW(path, GetFileExInfoStandard, &a) || (a.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) return -1;
	return ((int64_t)a.nFileSizeHigh << 32) | a.nFileSizeLow;
}

// A file read whole into a malloc'd buffer, NUL after it (owned: free it);
// NULL when there's none, it's past max, or there's no memory.
static char *ReadWhole(const wchar_t *path, size_t max)
{
	int64_t size = FileSize(path);
	HANDLE f;
	DWORD got = 0;
	char *text;
	if (size < 0 || (uint64_t)size > max || !(text = (char *)malloc((size_t)size + 1))) return NULL;
	f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
	if (f == INVALID_HANDLE_VALUE || !ReadFile(f, text, (DWORD)size, &got, NULL) || got != (DWORD)size) {
		if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
		free(text);
		return NULL;
	}
	CloseHandle(f);
	text[size] = '\0';
	return text;
}

// len bytes of text written to path whole (path.tmp, flushed, then moved in).
static qbool WriteWhole(const wchar_t *path, const char *text, size_t len)
{
	wchar_t tmp[SETUP_PATH];
	HANDLE f;
	DWORD put = 0;
	qbool ok;
	int k = _snwprintf(tmp, SETUP_PATH, L"%ls.tmp", path);
	if (k < 0 || k >= SETUP_PATH) return false;
	f = CreateFileW(tmp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
	if (f == INVALID_HANDLE_VALUE) return false;
	ok = len <= MAXDWORD && WriteFile(f, text, (DWORD)len, &put, NULL) && put == len && FlushFileBuffers(f);
	ok = CloseHandle(f) && ok;
	if (ok && MoveFileExW(tmp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
	DeleteFileW(tmp);
	return false;
}

// Whether the client's exe in dir is in use (it's running): opening it to
// write is refused then.
static qbool ClientRunning(const wchar_t *exe)
{
	HANDLE f = CreateFileW(exe, GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
	if (f != INVALID_HANDLE_VALUE) {
		CloseHandle(f);
		return false;
	}
	return GetLastError() == ERROR_SHARING_VIOLATION;
}

// ---------------------------------------------------------------------------
// the release

typedef struct {
	char  *text;
	size_t n, cap;
} grow_t;

static qbool Grow(void *ctx, const void *data, size_t n)
{
	grow_t *g = (grow_t *)ctx;
	if (n > g->cap - g->n) return false;   // (past the cap: refused)
	memcpy(g->text + g->n, data, n);
	g->n += n;
	g->text[g->n] = '\0';
	return true;
}

// The API's newest release into r, its text into text (MANIFEST_MAX + 1).
static qbool FetchRelease(char *text, qwlu_release_t *r)
{
	char err[160], why[SETUP_WHY];
	grow_t g;
	long status;
	int i;

	g.text = text;
	g.n = 0;
	g.cap = MANIFEST_MAX;
	text[0] = '\0';
	status = Net_Get(SETUP_API "/api/client/manifest?platform=" QWL_UPDATE_PLATFORM, Grow, &g, err, sizeof(err));
	if (status == 404) return Setup_Fail("There's no release to install yet.");
	if (status != 200) {
		snprintf(why, sizeof(why), "QWLeague's server couldn't be reached (%s). Check your connection and try again.",
		         status < 0 ? (err[0] ? err : "the answer was too big") : "it's having trouble");
		return Setup_Fail(why);
	}
	if (!QWLU_Parse(text, g.n, r, err, sizeof(err)) || strcmp(r->platform, QWL_UPDATE_PLATFORM) || !r->files_base[0]) {
		return Setup_Fail("The server's release isn't one this setup can install.");
	}
	for (i = 0; i < r->n && strcasecmp(r->files[i].path, SETUP_EXE_REL); i++) {
	}
	if (i == r->n) return Setup_Fail("The server's release has no client in it.");
	EnterCriticalSection(&setup_lock);
	strlcpy(st.version, r->version, sizeof(st.version));
	LeaveCriticalSection(&setup_lock);
	return true;
}

// ---------------------------------------------------------------------------
// the files

// One file on its way to disk: its hash and size as it comes.
typedef struct {
	HANDLE       f;
	qwl_sha256_t sha;
	int64_t      got, size;      // bytes so far, of the release's size
	int64_t      before;         // the bytes of the files before it (the progress)
	const char  *refused;        // why a piece was refused (a literal; NULL: none)
} fetch_t;

static qbool Piece(void *ctx, const void *data, size_t n)
{
	fetch_t *f = (fetch_t *)ctx;
	DWORD put = 0;
	if (Stopping()) return false;
	if ((int64_t)n > f->size - f->got) {
		f->refused = "more than the release's size came";
		return false;
	}
	if (!WriteFile(f->f, data, (DWORD)n, &put, NULL) || put != n) {
		f->refused = "it couldn't be written: is the drive full?";
		return false;
	}
	QWL_Sha256_Update(&f->sha, data, n);
	f->got += (int64_t)n;
	Progress(f->before + f->got);
	return true;
}

// Whether f's hash is want's (hex).
static qbool HashIs(qwl_sha256_t *sha, const char *want)
{
	unsigned char digest[32];
	char got[65];
	QWL_Sha256_Final(sha, digest);
	QWL_Hex(digest, sizeof(digest), got);
	return !strcmp(got, want);
}

// Release file wf fetched into path (through path.part), checked against
// its hash and size; why into (why, whyn) when it isn't.
static qbool FetchFile(const char *files_base, const qwlu_file_t *wf, const wchar_t *path, int64_t before, char *why, size_t whyn)
{
	char url[QWLU_BASE + 80], err[160];
	wchar_t part[SETUP_PATH];
	fetch_t f;
	long status;
	qbool ok;
	int k;

	if (snprintf(url, sizeof(url), "%s/%s", files_base, wf->sha256) >= (int)sizeof(url)
	    || (k = _snwprintf(part, SETUP_PATH, L"%ls.part", path)) < 0 || k >= SETUP_PATH || !Setup_MakeParents(path)) {
		snprintf(why, whyn, "%s couldn't be saved here (its path is too long).", wf->path);
		return false;
	}
	memset(&f, 0, sizeof(f));
	f.size = wf->size;
	f.before = before;
	QWL_Sha256_Init(&f.sha);
	if ((f.f = CreateFileW(part, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL)) == INVALID_HANDLE_VALUE) {
		snprintf(why, whyn, "%s couldn't be saved: is the drive full, or the folder read-only?", wf->path);
		return false;
	}
	status = Net_Get(url, Piece, &f, err, sizeof(err));
	ok = CloseHandle(f.f) && status == 200 && f.got == f.size && HashIs(&f.sha, wf->sha256)
	     && MoveFileExW(part, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
	if (!ok) {
		DeleteFileW(part);
		if (f.refused) snprintf(why, whyn, "%s didn't come: %s.", wf->path, f.refused);
		else if (status == 200 && !Stopping()) snprintf(why, whyn, "%s came wrong (not the release's file).", wf->path);
		else snprintf(why, whyn, "%s didn't come: %s.", wf->path, status < 0 ? err : "the file host hasn't got it");
	}
	return ok;
}

// Whether the file at path is wf as the release has it (its size, its
// hash), the bytes read added to *done.
static qbool Holds(const wchar_t *path, const qwlu_file_t *wf, int64_t *done)
{
	static char buf[HASH_PIECE];   // (the one worker's)
	qwl_sha256_t sha;
	HANDLE f;
	DWORD got;
	if (FileSize(path) != wf->size) return false;
	f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
	if (f == INVALID_HANDLE_VALUE) return false;
	QWL_Sha256_Init(&sha);
	while (!Stopping() && ReadFile(f, buf, sizeof(buf), &got, NULL) && got) {
		QWL_Sha256_Update(&sha, buf, got);
		*done += got;
		Progress(*done);
	}
	CloseHandle(f);
	return HashIs(&sha, wf->sha256);
}

// The release's files there already checked (a reinstall keeps what's
// right): the ones still to fetch into need, how many.
static int Needed(const qwlu_release_t *r, int *need)
{
	wchar_t path[SETUP_PATH];
	int64_t there = 0, done = 0;
	int i, n = 0;
	for (i = 0; i < r->n; i++) {
		if (Setup_Join(job.dir, r->files[i].path, path, SETUP_PATH) && FileSize(path) == r->files[i].size) there += r->files[i].size;
	}
	Tell(SP_CHECKING, there);
	for (i = 0; i < r->n && !Stopping(); i++) {
		if (!Setup_Join(job.dir, r->files[i].path, path, SETUP_PATH) || !Holds(path, &r->files[i], &done)) need[n++] = i;
	}
	return n;
}

// The files of r the install hasn't got fetched.
static qbool FetchFiles(const qwlu_release_t *r)
{
	wchar_t path[SETUP_PATH];
	char why[SETUP_WHY];
	int *need = (int *)malloc(QWLU_FILES * sizeof(int)), n, i;
	int64_t total = 0, before = 0;
	qbool ok = true;

	if (!need) return Setup_Fail("Out of memory.");
	n = Needed(r, need);
	for (i = 0; i < n; i++) total += r->files[need[i]].size;
	Tell(SP_DOWNLOADING, total);
	for (i = 0; i < n && ok; i++) {
		const qwlu_file_t *wf = &r->files[need[i]];
		if (!Setup_Join(job.dir, wf->path, path, SETUP_PATH)) {
			snprintf(why, sizeof(why), "%s couldn't be saved here (its path is too long).", wf->path);
			ok = false;
		}
		else ok = FetchFile(r->files_base, wf, path, before, why, sizeof(why));
		before += wf->size;
	}
	free(need);
	if (Stopping()) return false;
	return ok || Setup_Fail(why);
}

// ---------------------------------------------------------------------------
// shortcuts and the uninstall entry

// A shortcut to the client in dir, at folder\LINK_NAME.
static qbool MakeLink(REFKNOWNFOLDERID folder, const wchar_t *dir)
{
	wchar_t exe[SETUP_PATH], at[SETUP_PATH], *base = NULL;
	IShellLinkW *link = NULL;
	IPersistFile *file = NULL;
	qbool ok = false;
	if (!Setup_Join(dir, SETUP_EXE_REL, exe, SETUP_PATH) || FAILED(SHGetKnownFolderPath(folder, 0, NULL, &base))) {
		CoTaskMemFree(base);
		return false;
	}
	if (Setup_JoinW(base, LINK_NAME, at, SETUP_PATH)
	    && SUCCEEDED(CoCreateInstance(&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, &IID_IShellLinkW, (void **)&link))) {
		IShellLinkW_SetPath(link, exe);
		IShellLinkW_SetWorkingDirectory(link, dir);
		IShellLinkW_SetDescription(link, L"QWLeague");
		if (SUCCEEDED(IShellLinkW_QueryInterface(link, &IID_IPersistFile, (void **)&file))) {
			ok = SUCCEEDED(IPersistFile_Save(file, at, TRUE));
			IPersistFile_Release(file);
		}
		IShellLinkW_Release(link);
	}
	CoTaskMemFree(base);
	return ok;
}

static void RemoveLink(REFKNOWNFOLDERID folder)
{
	wchar_t at[SETUP_PATH], *base = NULL;
	if (SUCCEEDED(SHGetKnownFolderPath(folder, 0, NULL, &base)) && Setup_JoinW(base, LINK_NAME, at, SETUP_PATH)) {
		DeleteFileW(at);   // (none there: fine)
	}
	CoTaskMemFree(base);
}

static qbool SetString(HKEY key, const wchar_t *name, const wchar_t *value)
{
	return RegSetValueExW(key, name, 0, REG_SZ, (const BYTE *)value, (DWORD)((wcslen(value) + 1) * sizeof(wchar_t))) == ERROR_SUCCESS;
}

static qbool SetNumber(HKEY key, const wchar_t *name, DWORD value)
{
	return RegSetValueExW(key, name, 0, REG_DWORD, (const BYTE *)&value, sizeof(value)) == ERROR_SUCCESS;
}

// The uninstall entry (Settings › Apps) for the install of r in dir: false
// when one of what it needs (its name, place, uninstaller) couldn't be set.
static qbool Register(const qwlu_release_t *r)
{
	wchar_t text[SETUP_PATH + 32], version[64];
	int64_t bytes = 0;
	HKEY key;
	qbool ok;
	int i, k;
	if (RegCreateKeyExW(HKEY_CURRENT_USER, UNINSTALL_KEY, 0, NULL, 0, KEY_WRITE, NULL, &key, NULL) != ERROR_SUCCESS) return false;
	for (i = 0; i < r->n; i++) bytes += r->files[i].size;
	k = _snwprintf(text, SETUP_PATH + 32, L"\"%ls\\%ls\"", job.dir, SETUP_UNINSTALL);
	ok = SetString(key, L"DisplayName", L"QWLeague") && SetString(key, L"InstallLocation", job.dir)
	     && k >= 0 && k < SETUP_PATH + 32 && SetString(key, L"UninstallString", text);
	SetString(key, L"Publisher", L"QWLeague");   // (the rest: what Settings shows beside it, best effort)
	SetString(key, L"URLInfoAbout", L"https://qwleague.com");
	if (Setup_Wide(r->version, version, 64)) SetString(key, L"DisplayVersion", version);
	if (Setup_Join(job.dir, SETUP_EXE_REL, text, SETUP_PATH + 32)) SetString(key, L"DisplayIcon", text);
	SetNumber(key, L"EstimatedSize", bytes / 1024 > MAXDWORD ? MAXDWORD : (DWORD)(bytes / 1024));   // (KB)
	SetNumber(key, L"NoModify", 1);
	SetNumber(key, L"NoRepair", 1);
	RegCloseKey(key);
	return ok;
}

// This program kept in the install as its uninstaller (not a file of the
// release: the client's updater never touches it).
static qbool KeepUninstaller(void)
{
	wchar_t self[SETUP_PATH], dst[SETUP_PATH];
	DWORD len = GetModuleFileNameW(NULL, self, SETUP_PATH);
	if (!len || len >= SETUP_PATH || !Setup_JoinW(job.dir, SETUP_UNINSTALL, dst, SETUP_PATH)) return false;
	return !_wcsicmp(self, dst) || CopyFileW(self, dst, FALSE);
}

// The install finished: its index (text, r) written, the uninstaller, the
// shortcuts, the entry.
static qbool Finish(const char *text, const qwlu_release_t *r)
{
	wchar_t index[SETUP_PATH];
	Tell(SP_FINISHING, 0);
	if (!Setup_Join(job.dir, QWL_UPDATE_INDEX, index, SETUP_PATH) || !WriteWhole(index, text, strlen(text))) {
		return Setup_Fail("The install's index couldn't be saved: is the drive full?");
	}
	if (!KeepUninstaller() || !Register(r)) return Setup_Fail("Windows wouldn't take the uninstall entry.");
	if (job.startmenu) MakeLink(&FOLDERID_Programs, job.dir);   // (failed: it's still installed; a shortcut's a convenience)
	if (job.desktop) MakeLink(&FOLDERID_Desktop, job.dir);
	return true;
}

// ---------------------------------------------------------------------------
// installing

// The player's account (Setup's own token's), its SID at sid.
typedef struct {
	union { TOKEN_USER user; BYTE raw[sizeof(TOKEN_USER) + SECURITY_MAX_SID_SIZE]; } info;
	PSID sid;
} player_t;

// Who the player is into *me: false when Windows won't say.
static qbool Player(player_t *me)
{
	HANDLE token;
	DWORD n;
	qbool ok;
	if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return false;
	ok = GetTokenInformation(token, TokenUser, &me->info, sizeof(me->info), &n) != 0;
	CloseHandle(token);
	me->sid = ok ? me->info.user.User.Sid : NULL;
	return ok;
}

// TrustedInstaller's SID (Windows' own files' owner: C:\Program Files and the
// like), which has no WELL_KNOWN_SID_TYPE
#define TRUSTED_INSTALLER L"S-1-5-80-956008885-3418522649-1831038044-1853292631-2271478464"

// Whether owner is the player, or Windows (SYSTEM, Administrators, TrustedInstaller).
static qbool TrustedOwner(PSID owner, const player_t *me)
{
	PSID installer = NULL;
	qbool ok;
	if (EqualSid(owner, me->sid) || IsWellKnownSid(owner, WinLocalSystemSid) || IsWellKnownSid(owner, WinBuiltinAdministratorsSid)) {
		return true;
	}
	ok = ConvertStringSidToSidW(TRUSTED_INSTALLER, &installer) && EqualSid(owner, installer);
	LocalFree(installer);
	return ok;
}

// Whether the folder at dir belongs to the player or Windows (TrustedOwner):
// another account's (one that made the predictable C:\QWLeague first) could
// change what's put in it whatever its ACL says. False too when it can't be read.
static qbool OursToUse(const wchar_t *dir, const player_t *me)
{
	PSECURITY_DESCRIPTOR sd = NULL;
	PSID owner = NULL;
	qbool ok;
	if (GetNamedSecurityInfoW(dir, SE_FILE_OBJECT, OWNER_SECURITY_INFORMATION, &owner, NULL, NULL, NULL, &sd) != ERROR_SUCCESS) {
		return false;
	}
	ok = !owner || TrustedOwner(owner, me);   // (none: a drive that keeps no owners, FAT's)
	LocalFree(sd);
	return ok;
}

// The folders of dir that aren't there made, the topmost of them open to the
// player, SYSTEM and Administrators alone and inheriting nothing from above
// (those under it inherit that): on a drive's root they would take its ACL,
// which lets any account on the PC change what's in them, the exe among it.
// Those there already (below the drive's root) keep their own, but must be
// OursToUse: another account owning one could swap what's below it, whatever
// that's ACL says. False (Setup_Fail) when it can't be made so.
static qbool MakeOwnDir(const wchar_t *dir, const player_t *me)
{
	wchar_t at[SETUP_PATH], sddl[SETUP_PATH], *sid = NULL, c;
	PSECURITY_DESCRIPTOR sd = NULL;
	SECURITY_ATTRIBUTES sa, *first = &sa;
	size_t i, len = wcslen(dir);
	int k = -1;
	qbool ok = len < SETUP_PATH && ConvertSidToStringSidW(me->sid, &sid), theirs = false;
	if (ok) k = _snwprintf(sddl, SETUP_PATH, L"D:P(A;OICI;FA;;;%ls)(A;OICI;FA;;;SY)(A;OICI;FA;;;BA)", sid);   // (P: protected)
	ok = ok && k > 0 && k < SETUP_PATH && ConvertStringSecurityDescriptorToSecurityDescriptorW(sddl, SDDL_REVISION_1, &sd, NULL);
	sa.nLength = sizeof(sa);
	sa.lpSecurityDescriptor = sd;
	sa.bInheritHandle = FALSE;
	if (ok) memcpy(at, dir, (len + 1) * sizeof(wchar_t));
	for (i = 4; ok && i <= len; i++) {   // (past the drive's root, "C:\")
		if (at[i] != L'\\' && at[i] != L'\0') continue;
		c = at[i];
		at[i] = L'\0';
		if (!Exists(at)) {
			ok = CreateDirectoryW(at, first) != 0;
			first = NULL;   // (below the first made: it inherits that one's)
		}
		else if (!OursToUse(at, me)) {
			theirs = true;
			ok = false;
		}
		at[i] = c;
	}
	LocalFree(sd);
	LocalFree(sid);
	if (theirs) return Setup_Fail("Another account on this PC owns this folder, or one it's in: pick another.");
	if (!ok) return Setup_Fail("The folder couldn't be made: pick another.");
	return true;
}

// The folder ready to install into: made, or there already, and no other
// account's (MakeOwnDir); the client in it not running.
static qbool DirReady(void)
{
	wchar_t exe[SETUP_PATH];
	player_t me;
	if (!Player(&me)) return Setup_Fail("Windows wouldn't say which account this is.");
	if (!MakeOwnDir(job.dir, &me)) return false;   // (it said why)
	if (!Setup_Join(job.dir, SETUP_EXE_REL, exe, SETUP_PATH) || !Setup_MakeParents(exe)) {
		return Setup_Fail("The folder couldn't be made: pick another.");
	}
	if (ClientRunning(exe)) return Setup_Fail("QWLeague is running: close it, then try again.");
	return true;
}

static DWORD WINAPI Install_Job(void *unused)
{
	qwlu_release_t *r = (qwlu_release_t *)malloc(sizeof(*r));
	char *text = (char *)malloc(MANIFEST_MAX + 1);
	HRESULT com = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
	if (FAILED(com)) Setup_Fail("Windows' shell couldn't start.");
	else if (!r || !text) Setup_Fail("Out of memory.");
	else if (DirReady() && FetchRelease(text, r) && FetchFiles(r) && Finish(text, r)) Tell(SP_DONE, 0);
	if (SUCCEEDED(com)) CoUninitialize();
	free(r);
	free(text);
	return 0;
}

// The worker started on fn with a copy of j: false (the status says why) when it couldn't be.
static qbool Start(LPTHREAD_START_ROUTINE fn, const setup_job_t *j, setup_phase_t phase)
{
	if (worker) {
		WaitForSingleObject(worker, INFINITE);   // (the last one's over: it said so before it ended)
		CloseHandle(worker);
	}
	job = *j;
	InterlockedExchange(&stopping, 0);
	Setup_SetPhase(phase);
	if (!(worker = CreateThread(NULL, 0, fn, NULL, 0, NULL))) return Setup_Fail("The install couldn't start.");
	return true;
}

qbool Setup_StartInstall(const setup_job_t *j)
{
	return Start(Install_Job, j, SP_CHECKING);
}

// The newest release's size, for the first screen (Setup_StartProbe): on
// its own thread, saying nothing when it can't tell. The window to tell is p.
static DWORD WINAPI Probe_Job(void *p)
{
	qwlu_release_t *r = (qwlu_release_t *)malloc(sizeof(*r));
	char *text = (char *)malloc(MANIFEST_MAX + 1), err[160];
	int64_t bytes = 0;
	grow_t g;
	int i;
	g.text = text;
	g.n = 0;
	g.cap = MANIFEST_MAX;
	if (r && text && Net_Get(SETUP_API "/api/client/manifest?platform=" QWL_UPDATE_PLATFORM, Grow, &g, err, sizeof(err)) == 200
	    && QWLU_Parse(text, g.n, r, err, sizeof(err))) {
		for (i = 0; i < r->n; i++) bytes += r->files[i].size;
		EnterCriticalSection(&setup_lock);
		st.release = bytes;
		LeaveCriticalSection(&setup_lock);
		PostMessageW((HWND)p, WM_SETUP_TICK, 0, 0);
	}
	free(r);
	free(text);
	return 0;
}

qbool Setup_StartProbe(const setup_job_t *j)
{
	HANDLE h = CreateThread(NULL, 0, Probe_Job, (void *)j->notify, 0, NULL);
	if (!h) return false;
	CloseHandle(h);   // (it ends by itself; nothing waits for it)
	return true;
}

void Setup_Stop(void)
{
	if (!worker) return;
	InterlockedExchange(&stopping, 1);
	WaitForSingleObject(worker, 10000);   // (a stuck connection's timeouts end it; past this the process ends it)
}

// Whether dir is folder or inside it.
static qbool Inside(const wchar_t *dir, REFKNOWNFOLDERID folder)
{
	wchar_t *base = NULL;
	size_t len;
	qbool in = false;
	if (SUCCEEDED(SHGetKnownFolderPath(folder, 0, NULL, &base))) {
		len = wcslen(base);
		in = !_wcsnicmp(dir, base, len) && (dir[len] == L'\0' || dir[len] == L'\\');
	}
	CoTaskMemFree(base);
	return in;
}

// Whether dir is one of the player's own folders (an install made right
// in one: nothing of it wiped, its qw/ or configs maybe the player's own).
static qbool Precious(const wchar_t *dir)
{
	static const KNOWNFOLDERID *const own[] = { &FOLDERID_Profile, &FOLDERID_Desktop, &FOLDERID_Documents, &FOLDERID_Downloads,
	                                            &FOLDERID_LocalAppData, &FOLDERID_RoamingAppData };
	wchar_t *base;
	int i;
	qbool same = false;
	for (i = 0; i < (int)(sizeof(own) / sizeof(own[0])) && !same; i++) {
		base = NULL;
		if (SUCCEEDED(SHGetKnownFolderPath(own[i], 0, NULL, &base))) same = !_wcsicmp(dir, base);
		CoTaskMemFree(base);
	}
	return same || wcslen(dir) < 4;
}

// ---------------------------------------------------------------------------
// uninstalling

// Every file and folder under dir removed, dir too; a link (a junction),
// dir itself or under it, removed itself, never followed.
static void RemoveTree(const wchar_t *dir)
{
	wchar_t pat[SETUP_PATH], at[SETUP_PATH];
	WIN32_FIND_DATAW fd;
	DWORD attrs = GetFileAttributesW(dir);
	HANDLE h;
	if (attrs == INVALID_FILE_ATTRIBUTES) return;
	if (attrs & FILE_ATTRIBUTE_REPARSE_POINT) {
		RemoveDirectoryW(dir);
		return;
	}
	if (!Setup_JoinW(dir, L"*", pat, SETUP_PATH) || (h = FindFirstFileW(pat, &fd)) == INVALID_HANDLE_VALUE) return;
	do {
		qbool folder = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
		if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..") || !Setup_JoinW(dir, fd.cFileName, at, SETUP_PATH)) {
			continue;
		}
		SetFileAttributesW(at, FILE_ATTRIBUTE_NORMAL);   // (a read-only file: removable)
		if (folder && !(fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) RemoveTree(at);
		else if (folder) RemoveDirectoryW(at);
		else DeleteFileW(at);
	} while (FindNextFileW(h, &fd));
	FindClose(h);
	RemoveDirectoryW(dir);
}

// The folders above path, up to dir, removed where they're empty now.
static void RemoveEmptyParents(const wchar_t *path)
{
	wchar_t at[SETUP_PATH], *slash;
	size_t root = wcslen(job.dir);
	if (wcslen(path) >= SETUP_PATH) return;
	memcpy(at, path, (wcslen(path) + 1) * sizeof(wchar_t));
	while ((slash = wcsrchr(at, L'\\')) && (size_t)(slash - at) > root) {
		*slash = L'\0';
		if (!RemoveDirectoryW(at)) return;   // (not empty: the player's files in it)
	}
}

// path and its staged leftovers (.new, an exe's .old) removed.
static void RemoveFile(const wchar_t *path)
{
	static const wchar_t *const leftovers[] = { L".new", L".old", L".part" };
	wchar_t at[SETUP_PATH];
	int i, k;
	DeleteFileW(path);
	for (i = 0; i < (int)(sizeof(leftovers) / sizeof(leftovers[0])); i++) {
		k = _snwprintf(at, SETUP_PATH, L"%ls%ls", path, leftovers[i]);
		if (k >= 0 && k < SETUP_PATH) DeleteFileW(at);
	}
	RemoveEmptyParents(path);
}

// What the index r names, removed (the client's exe waited for, in case it
// still runs); the index and the uninstaller last.
static qbool RemoveInstall(const qwlu_release_t *r)
{
	wchar_t path[SETUP_PATH];
	int i, tries;
	if (!Setup_Join(job.dir, SETUP_EXE_REL, path, SETUP_PATH)) return Setup_Fail("The install's path is too long.");
	for (tries = 0; ClientRunning(path) && tries < BUSY_TRIES; tries++) Sleep(BUSY_MS);
	if (tries == BUSY_TRIES) return Setup_Fail("QWLeague is running: close it, then try again.");
	Tell(SP_REMOVING, r->n);
	for (i = 0; i < r->n; i++) {
		if (Setup_Join(job.dir, r->files[i].path, path, SETUP_PATH)) RemoveFile(path);
		Progress(i + 1);
	}
	if (Setup_Join(job.dir, QWL_UPDATE_INDEX, path, SETUP_PATH)) RemoveFile(path);
	if (Setup_JoinW(job.dir, SETUP_UNINSTALL, path, SETUP_PATH)) DeleteFileW(path);
	return true;
}

// The player's own in the install (the uninstall's wipe): what the client
// and its import write there, by name; never anything else in the folder
// (one the player picked may hold other things).
static void RemoveData(void)
{
	static const wchar_t *const folders[] = { L"qw", L"ezquake", L"id1", L"qwleague" };
	static const wchar_t *const files[] = { L"qwleague_prefs.json", L"qwleague_session.bin", L"qwleague_session.json" };
	wchar_t at[SETUP_PATH];
	int i;
	for (i = 0; i < (int)(sizeof(folders) / sizeof(folders[0])); i++) {
		if (Setup_JoinW(job.dir, folders[i], at, SETUP_PATH)) RemoveTree(at);
	}
	for (i = 0; i < (int)(sizeof(files) / sizeof(files[0])); i++) {
		if (Setup_JoinW(job.dir, files[i], at, SETUP_PATH)) DeleteFileW(at);
	}
}

static DWORD WINAPI Uninstall_Job(void *unused)
{
	qwlu_release_t *r = (qwlu_release_t *)calloc(1, sizeof(*r));
	wchar_t index[SETUP_PATH];
	char err[160], *text = NULL;
	HRESULT com = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
	if (FAILED(com)) Setup_Fail("Windows' shell couldn't start.");
	else if (!r) Setup_Fail("Out of memory.");
	else if (!Setup_Join(job.dir, QWL_UPDATE_INDEX, index, SETUP_PATH) || !(text = ReadWhole(index, MANIFEST_MAX))
	         || !QWLU_Parse(text, strlen(text), r, err, sizeof(err))) {
		Setup_Fail("There's no QWLeague install here to remove.");   // (and nothing is removed: never a folder that isn't one)
	}
	else if (RemoveInstall(r)) {
		RemoveLink(&FOLDERID_Programs);
		RemoveLink(&FOLDERID_Desktop);
		RegDeleteKeyW(HKEY_CURRENT_USER, UNINSTALL_KEY);
		if (job.wipe && !Precious(job.dir)) RemoveData();
		RemoveDirectoryW(job.dir);   // (empty now, unless the player's files are in it)
		Tell(SP_REMOVED, 0);
	}
	if (SUCCEEDED(com)) CoUninitialize();
	free(text);
	free(r);
	return 0;
}

qbool Setup_StartUninstall(const setup_job_t *j)
{
	return Start(Uninstall_Job, j, SP_REMOVING);
}

// ---------------------------------------------------------------------------
// the folder

// Whether the game can open files in dir: it names its paths in the ANSI code
// page (fopen), so a folder with a letter that page lacks (a name in another
// script than Windows is set to) is one it couldn't use. With UTF-8 as the
// code page, every name works.
static qbool AnsiNames(const wchar_t *dir)
{
	BOOL lost = FALSE;
	if (GetACP() == CP_UTF8) return true;
	return WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, dir, -1, NULL, 0, NULL, &lost) > 0 && !lost;
}

void Setup_DefaultDir(wchar_t *dst, size_t n)
{
	wchar_t *base = NULL, index[SETUP_PATH];
	DWORD size = (DWORD)(n * sizeof(wchar_t));
	if (RegGetValueW(HKEY_CURRENT_USER, UNINSTALL_KEY, L"InstallLocation", RRF_RT_REG_SZ, NULL, dst, &size) == ERROR_SUCCESS
	    && Setup_Join(dst, QWL_UPDATE_INDEX, index, SETUP_PATH) && Exists(index)) {
		return;   // (installed already: there again)
	}
	if (FAILED(SHGetKnownFolderPath(&FOLDERID_LocalAppData, 0, NULL, &base)) || !Setup_JoinW(base, L"QWLeague", dst, n)) {
		_snwprintf(dst, n, L"C:\\QWLeague");
	}
	else if (!base[0] || base[1] != L':' || !AnsiNames(dst)) {   // (a profile on a share, or named in letters the game can't open: a drive's root)
		_snwprintf(dst, n, L"%c:\\QWLeague", base[0] && base[1] == L':' ? base[0] : L'C');
	}
	dst[n - 1] = L'\0';
	CoTaskMemFree(base);
}

// Whether dir is a Quake of the player's own: the game's folders in it and no
// QWLeague install (the uninstall's wipe would take that Quake's qw/ and id1/).
static qbool OwnQuake(const wchar_t *dir)
{
	static const wchar_t *const game[] = { L"id1", L"qw", L"ezquake" };
	wchar_t at[SETUP_PATH];
	int i;
	if (Setup_Join(dir, QWL_UPDATE_INDEX, at, SETUP_PATH) && Exists(at)) return false;   // (ours: installed over)
	for (i = 0; i < (int)(sizeof(game) / sizeof(game[0])); i++) {
		if (Setup_JoinW(dir, game[i], at, SETUP_PATH) && Exists(at)) return true;
	}
	return false;
}

qbool Setup_DirRefused(const wchar_t *dir, char *why, size_t whyn)
{
	if (wcslen(dir) < 4 || dir[1] != L':' || dir[2] != L'\\') {   // (a drive's root, or not a drive's folder)
		strlcpy(why, "Pick a folder of its own on a drive.", whyn);
		return true;
	}
	if (!AnsiNames(dir)) {
		strlcpy(why, "The game can't open a folder with these letters in its name: pick another.", whyn);
		return true;
	}
	if (Inside(dir, &FOLDERID_ProgramFiles) || Inside(dir, &FOLDERID_ProgramFilesX86) || Inside(dir, &FOLDERID_Windows)) {
		strlcpy(why, "Not in Program Files or Windows: QWLeague saves its files beside itself.", whyn);
		return true;
	}
	if (OwnQuake(dir)) {
		strlcpy(why, "That's a Quake folder: pick a new one. QWLeague copies what it needs from it.", whyn);
		return true;
	}
	return false;
}

qbool Setup_Launch(const wchar_t *dir)
{
	wchar_t exe[SETUP_PATH];
	STARTUPINFOW si;
	PROCESS_INFORMATION pi;
	memset(&si, 0, sizeof(si));
	si.cb = sizeof(si);
	if (!Setup_Join(dir, SETUP_EXE_REL, exe, SETUP_PATH) || !CreateProcessW(exe, NULL, NULL, NULL, FALSE, 0, NULL, dir, &si, &pi)) {
		return false;
	}
	CloseHandle(pi.hThread);
	CloseHandle(pi.hProcess);
	return true;
}

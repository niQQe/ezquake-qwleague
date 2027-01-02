/*
QWLeague Setup: an https GET over WinHTTP (the OS's TLS, its certificate
checks never off), each piece of the answer handed on as it comes. See
qwl_setup.h.
*/

#include "qwl_setup.h"

#include <winhttp.h>

#define NET_AGENT       L"QWLeague-Setup/1"
#define NET_PIECE       (64 * 1024)   // read this much at a time
#define NET_RESOLVE_MS  15000         // timeouts: the name's lookup...
#define NET_CONNECT_MS  15000         // ...the connection...
#define NET_IO_MS       30000         // ...a send or a receive (a stall)

static HINTERNET net_session;   // made once (Net_Init), before the worker; WinHTTP's own is thread-safe

// WinHTTP from System32 only, never a winhttp.dll beside Setup (the folder
// it's run from, Downloads as often as not, is anyone's): loaded by Net_Init,
// not imported. Its calls as winhttp.h declares them (__typeof__ names each,
// importing nothing). Made once, before the worker; read-only after.
static struct {
	__typeof__(WinHttpOpen)            *Open;
	__typeof__(WinHttpSetTimeouts)     *SetTimeouts;
	__typeof__(WinHttpCrackUrl)        *CrackUrl;
	__typeof__(WinHttpConnect)         *Connect;
	__typeof__(WinHttpOpenRequest)     *OpenRequest;
	__typeof__(WinHttpSendRequest)     *SendRequest;
	__typeof__(WinHttpReceiveResponse) *ReceiveResponse;
	__typeof__(WinHttpQueryHeaders)    *QueryHeaders;
	__typeof__(WinHttpReadData)        *ReadData;
	__typeof__(WinHttpCloseHandle)     *CloseHandle;
} wh;

// dll's function name, as no type in particular (cast to its own by WH_LOAD);
// NULL when it hasn't one.
typedef void (*proc_t)(void);
static proc_t Proc(HMODULE dll, const char *name)
{
	return (proc_t)GetProcAddress(dll, name);   // (FARPROC to the generic function type: allowed, unlike to another)
}

// wh's call WinHttp<fn> from dll; whether there is one. (A macro: it names
// the field and the function both.)
#define WH_LOAD(dll, fn) ((wh.fn = (__typeof__(wh.fn))Proc((dll), "WinHttp" #fn)) != NULL)

// Every call of wh found; false when one isn't (wh then unused).
static qbool Net_Load(void)
{
	HMODULE dll = Setup_SystemDll(L"winhttp.dll");
	return dll && WH_LOAD(dll, Open) && WH_LOAD(dll, SetTimeouts) && WH_LOAD(dll, CrackUrl) && WH_LOAD(dll, Connect)
	    && WH_LOAD(dll, OpenRequest) && WH_LOAD(dll, SendRequest) && WH_LOAD(dll, ReceiveResponse) && WH_LOAD(dll, QueryHeaders)
	    && WH_LOAD(dll, ReadData) && WH_LOAD(dll, CloseHandle);
}

qbool Net_Init(void)
{
	if (!Net_Load()) return false;
	net_session = wh.Open(NET_AGENT, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
	if (!net_session) return false;
	wh.SetTimeouts(net_session, NET_RESOLVE_MS, NET_CONNECT_MS, NET_IO_MS, NET_IO_MS);   // (failed: WinHTTP's own, longer)
	return true;
}

// Why the last WinHTTP call failed, into (err, errn).
static void Why(const char *what, char *err, size_t errn)
{
	DWORD e = GetLastError();
	if (e == ERROR_WINHTTP_TIMEOUT) snprintf(err, errn, "%s: the server didn't answer in time", what);
	else if (e == ERROR_WINHTTP_NAME_NOT_RESOLVED || e == ERROR_WINHTTP_CANNOT_CONNECT) snprintf(err, errn, "%s: no connection", what);
	else if (e == ERROR_WINHTTP_SECURE_FAILURE) snprintf(err, errn, "%s: the connection isn't secure", what);
	else snprintf(err, errn, "%s failed (error %lu)", what, (unsigned long)e);
}

// The request's answer read, each piece to piece(ctx): false when it
// couldn't be read (why in err) or piece said stop (err "").
static qbool ReadBody(HINTERNET req, net_piece_fn piece, void *ctx, char *err, size_t errn)
{
	char *buf = (char *)malloc(NET_PIECE);   // (each call its own: the size check and the install may overlap)
	DWORD got;
	qbool ok = false;
	if (!buf) {
		snprintf(err, errn, "Out of memory.");
		return false;
	}
	for (;;) {
		if (!wh.ReadData(req, buf, NET_PIECE, &got)) {
			Why("The download", err, errn);
			break;
		}
		if (!got) {
			ok = true;
			break;
		}
		if (!piece(ctx, buf, got)) {
			err[0] = '\0';
			break;
		}
	}
	free(buf);
	return ok;
}

// The request sent and its head read: its status, -1 (why in err).
static long Ask(HINTERNET req, char *err, size_t errn)
{
	DWORD status = 0, len = sizeof(status);
	if (!wh.SendRequest(req, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0)
	    || !wh.ReceiveResponse(req, NULL)) {
		Why("The request", err, errn);
		return -1;
	}
	if (!wh.QueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &len,
	                         WINHTTP_NO_HEADER_INDEX)) {
		Why("The answer", err, errn);
		return -1;
	}
	return (long)status;
}

long Net_Get(const char *url, net_piece_fn piece, void *ctx, char *err, size_t errn)
{
	wchar_t wurl[2048], host[256], path[1792];
	URL_COMPONENTSW at;
	HINTERNET con = NULL, req = NULL;
	long status = -1;

	memset(&at, 0, sizeof(at));
	at.dwStructSize = sizeof(at);
	at.lpszHostName = host;
	at.dwHostNameLength = sizeof(host) / sizeof(host[0]);
	at.lpszUrlPath = path;
	at.dwUrlPathLength = sizeof(path) / sizeof(path[0]);
	if (strncmp(url, "https://", 8) || !Setup_Wide(url, wurl, sizeof(wurl) / sizeof(wurl[0])) || !wh.CrackUrl(wurl, 0, 0, &at)) {
		snprintf(err, errn, "Not an https address.");
		return -1;
	}
	if (!(con = wh.Connect(net_session, host, at.nPort, 0))
	    || !(req = wh.OpenRequest(con, L"GET", path, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE))) {
		Why("The connection", err, errn);
	}
	else if ((status = Ask(req, err, errn)) == 200 && !ReadBody(req, piece, ctx, err, errn)) {
		status = -1;
	}
	if (req) wh.CloseHandle(req);
	if (con) wh.CloseHandle(con);
	return status;
}

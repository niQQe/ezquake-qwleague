/*
QWLeague Setup: small helpers its files share — text between UTF-8 and
wide, paths in the install, the folders above one. See qwl_setup.h.
*/

#include "qwl_setup.h"

#include <limits.h>

size_t strlcpy(char *dst, const char *src, size_t size)
{
	size_t n = strlen(src);
	if (size) {
		size_t c = n < size - 1 ? n : size - 1;
		memcpy(dst, src, c);
		dst[c] = '\0';
	}
	return n;
}

size_t strlcat(char *dst, const char *src, size_t size)
{
	size_t have = strnlen(dst, size);
	if (have == size) return size + strlen(src);
	return have + strlcpy(dst + have, src, size - have);
}

HMODULE Setup_SystemDll(const wchar_t *name)
{
	return LoadLibraryExW(name, NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
}

qbool Setup_Wide(const char *s, wchar_t *dst, size_t n)
{
	int len = n > INT_MAX ? INT_MAX : (int)n;
	return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s, -1, dst, len) > 0;
}

void Setup_Utf8(const wchar_t *s, char *dst, size_t n)
{
	char all[SETUP_PATH * 4];
	size_t len;
	if (!n) return;
	if (WideCharToMultiByte(CP_UTF8, 0, s, -1, all, sizeof(all), NULL, NULL) <= 0) all[0] = '\0';
	len = strlen(all);
	if (len >= n) {
		len = n - 1;
		while (len && ((unsigned char)all[len] & 0xC0) == 0x80) len--;   // (never cut mid-character)
	}
	memcpy(dst, all, len);
	dst[len] = '\0';
}

qbool Setup_JoinW(const wchar_t *dir, const wchar_t *name, wchar_t *dst, size_t n)
{
	int k = _snwprintf(dst, n, L"%ls\\%ls", dir, name);
	return k >= 0 && (size_t)k < n;   // (an exact fit leaves no NUL: refused too)
}

qbool Setup_Join(const wchar_t *dir, const char *rel, wchar_t *dst, size_t n)
{
	wchar_t wrel[SETUP_PATH], *c;
	if (!Setup_Wide(rel, wrel, SETUP_PATH)) return false;
	for (c = wrel; *c; c++) {
		if (*c == L'/') *c = L'\\';
	}
	return Setup_JoinW(dir, wrel, dst, n);
}

qbool Setup_MakeParents(const wchar_t *path)
{
	wchar_t at[SETUP_PATH];
	size_t i, len = wcslen(path);
	if (len >= SETUP_PATH) return false;
	memcpy(at, path, (len + 1) * sizeof(wchar_t));
	for (i = 3; i < len; i++) {   // (past "C:\")
		if (at[i] != L'\\') continue;
		at[i] = L'\0';
		if (!CreateDirectoryW(at, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) return false;
		at[i] = L'\\';
	}
	return true;
}

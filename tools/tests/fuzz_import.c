/*
Fuzz target: the import's parsers (qwl_import_parse.c). The bytes as a
command line, a libraryfolders.vdf, a .desktop file, a mimeapps.list and a
Quake script; every path they give back must be absolute and free of control
bytes, a script's config one that can go in a command (else a lie got
through: the run aborts).
*/

#include "quakedef.h"
#include "qwl_import_internal.h"
#include "qwl_test.h"

#define FUZZ_LIBS  8
#define FUZZ_EXECS 4

static void Clean(const char *p)
{
	size_t i;
	if (!(p[0] == '/' || (p[0] && p[1] == ':'))) abort();
	for (i = 0; p[i]; i++) {
		if ((unsigned char)p[i] < 0x20 || p[i] == 0x7f) abort();
	}
}

// Configs a script runs: inside the game's folders, nothing that ends the command.
static void Runnable(char (*files)[MAX_QPATH], int n)
{
	int i;
	for (i = 0; i < n && i < FUZZ_EXECS; i++) {
		size_t len = strlen(files[i]);
		if (len < 5 || strcasecmp(files[i] + len - 4, ".cfg") || files[i][0] == '/') abort();
		if (strpbrk(files[i], "\"\r\n;$:\\") || strstr(files[i], "..")) abort();
	}
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	static char libs[FUZZ_LIBS][MAX_OSPATH];
	char out[MAX_OSPATH], files[FUZZ_EXECS][MAX_QPATH];
	const char *text = (const char *)data;
	int n, i;

	if (QWLI_CommandProgram(text, size, out, sizeof(out))) Clean(out);
	if (QWLI_DesktopProgram(text, size, out, sizeof(out))) Clean(out);
	if (QWLI_QwHandler(text, size, out, sizeof(out)) && (strchr(out, '/') || strchr(out, '\\'))) abort();
	n = QWLI_SteamLibraries(text, size, libs, FUZZ_LIBS);
	for (i = 0; i < n && i < FUZZ_LIBS; i++) Clean(libs[i]);
	Runnable(files, QWLI_ScriptExecs(text, size, files, FUZZ_EXECS));
	Runnable(files, QWLI_OnloadExecs(text, size, files, FUZZ_EXECS));
	QWLI_ScriptStartsOver(text, size);
	return 0;
}

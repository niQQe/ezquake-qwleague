/*
The stub engine the tests link against (stub/quakedef.h, config_manager.h): enough of
common.c, sys, cmd and qwl_host.c's QWL_TableFull for our engine-side units
to run on their own, quietly. Not thread-safe where the engine's isn't
either (va's ring is the main thread's).
*/

#include "quakedef.h"
#include "qwl_test.h"
#include "qwl_host.h"   // (QWL_TableFull's declaration, so this definition is checked against it)
#include "config_manager.h"

char com_basedir[MAX_OSPATH] = ".";
char com_gamedir[MAX_OSPATH] = ".";
int  qwl_test_table_full;   // QWL_TableFull calls seen (tests read it)
double qwl_test_clock;      // added to the clock (qwl_test.h)
int qwl_test_reloads;       // FS_ReloadPackFiles calls seen
int qwl_test_unloads;       // FS_UnloadPackFiles calls seen
char qwl_test_cbuf[256];    // what Cbuf_AddText was given, in turn (cut at its size)

// The vertex normals an .mdl indexes, as r_aliasmodel.c defines them.
float r_avertexnormals[162][3] = {
#include "../../../src/anorms.h"
};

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
	size_t d = strnlen(dst, size);
	if (d == size) return size + strlen(src);
	return d + strlcpy(dst + d, src, size - d);
}

void Com_Printf(const char *fmt, ...)
{
	va_list ap;
	if (!getenv("QWL_TEST_VERBOSE")) return;
	va_start(ap, fmt);
	vprintf(fmt, ap);
	va_end(ap);
}

void Com_DPrintf(const char *fmt, ...)
{
	(void)fmt;
}

char *va(const char *fmt, ...)
{
	static char ring[8][1024];
	static int slot;
	char *out = ring[slot = (slot + 1) & 7];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(out, sizeof(ring[0]), fmt, ap);
	va_end(ap);
	return out;
}

double Sys_DoubleTime(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ts.tv_sec + ts.tv_nsec / 1e9 + qwl_test_clock;
}

void COM_StripExtension(const char *in, char *out, int out_size)
{
	const char *dot = strrchr(in, '.'), *slash = strrchr(in, '/');
	size_t n = dot && (!slash || dot > slash) ? (size_t)(dot - in) : strlen(in);
	if (out_size <= 0) return;
	if (n >= (size_t)out_size) n = (size_t)out_size - 1;
	memmove(out, in, n);
	out[n] = '\0';
}

void Cmd_AddCommand(char *name, void (*fn)(void)) { (void)name; (void)fn; }
client_static_t cls;   // (disconnected unless a test says)
void FS_ReloadPackFiles(void) { qwl_test_reloads++; }
void FS_UnloadPackFiles(void) { qwl_test_unloads++; }
void Cbuf_AddText(const char *text) { strlcat(qwl_test_cbuf, text, sizeof(qwl_test_cbuf)); }
int Cmd_Argc(void) { return 0; }
char *Cmd_Argv(int i) { (void)i; return ""; }

void QWL_TableFull(const char *table, int size)
{
	(void)table;
	(void)size;
	qwl_test_table_full++;
}

// The engine's allocators: never NULL (the engine's Sys_Error, here an abort).
static void *Have(void *p)
{
	if (!p) {
		fprintf(stderr, "stub: out of memory\n");
		abort();
	}
	return p;
}

void *Q_malloc(size_t n) { return Have(malloc(n)); }
void *Q_calloc(size_t n, size_t size) { return Have(calloc(n, size)); }
void *Q_realloc(void *p, size_t n) { return Have(realloc(p, n)); }
char *Q_strdup(const char *s) { return (char *)Have(strdup(s)); }

void Cfg_GetConfigPath(char *path, size_t max_length, const char *name)
{
	snprintf(path, max_length, "%s/ezquake/configs/%s", com_basedir, name);
}

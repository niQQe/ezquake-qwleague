/*
The engine, as little of it as our engine-side units need to build and run
on their own in the tests (tools/tests/): its basic types and macros, copied
from q_shared.h and mathlib.h (keep them in step), and the functions declared
here are the stub engine's (stub.c). It stands in for the real quakedef.h:
run.sh puts this folder first on the include path.
*/

#ifndef QWL_TEST_QUAKEDEF_H
#define QWL_TEST_QUAKEDEF_H

#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

// q_shared.h
typedef unsigned char byte;
typedef enum { false, true } qbool;
#define MAX_QPATH  64
#define MAX_OSPATH 260
#define min(a, b) ((a) < (b) ? (a) : (b))
#define max(a, b) ((a) > (b) ? (a) : (b))
#define bound(a, b, c) ((a) >= (c) ? (a) : (b) < (a) ? (a) : (b) > (c) ? (c) : (b))
#define LittleLong(x)  (x)   // (the tests run little-endian, as the client does)
#define LittleShort(x) (x)
#define LittleFloat(x) (x)
// The engine's allocators end the game rather than return NULL (Sys_Error):
// these abort the test the same way, and say so to the analyzer.
void *Q_malloc(size_t n) __attribute__((returns_nonnull, malloc));
void *Q_calloc(size_t n, size_t size) __attribute__((returns_nonnull, malloc));
void *Q_realloc(void *p, size_t n) __attribute__((returns_nonnull));
char *Q_strdup(const char *s) __attribute__((returns_nonnull, malloc));
#define Q_free(p)       do { free(p); (p) = NULL; } while (0)
size_t strlcpy(char *dst, const char *src, size_t size);
size_t strlcat(char *dst, const char *src, size_t size);

// mathlib.h
typedef float vec_t;
typedef vec_t vec3_t[3];
#define VectorSet(v, x, y, z) ((v)[0] = (x), (v)[1] = (y), (v)[2] = (z))
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

// the rest, as our headers name them (declared only)
typedef struct cvar_s cvar_t;
typedef struct vrect_s vrect_t;
typedef int wchar;

// common.h, sys.h, cmd.h: the stub engine's (stub.c)
extern char com_basedir[MAX_OSPATH];
extern char com_gamedir[MAX_OSPATH];
void   Com_Printf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void   Com_DPrintf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
char  *va(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
double Sys_DoubleTime(void);
void   COM_StripExtension(const char *in, char *out, int out_size);
void   Cmd_AddCommand(char *name, void (*fn)(void));
// client.h, fs.h: what the import's frame reads and calls (QWL_Import_Frame)
typedef enum { ca_disconnected, ca_demostart, ca_connected, ca_onserver, ca_active } cactive_t;
typedef struct { cactive_t state; qbool demoplayback; } client_static_t;
extern client_static_t cls;
void   FS_ReloadPackFiles(void);
void   FS_UnloadPackFiles(void);
void   Cbuf_AddText(const char *text);
int    Cmd_Argc(void);
char  *Cmd_Argv(int i);
// client.h, common.h: what voice on the game server's wire reads and calls
// (qwl_voice_game.c; test_voice_game.c has them, not the stub engine)
#define MAX_CLIENTS 32
#define FTE_PEXT2_VOICECHAT 0x00000002
typedef struct { char userinfo[64]; char name[32]; qbool spectator; } player_info_t;
typedef struct { int playernum; player_info_t players[MAX_CLIENTS]; } clientState_t;
typedef struct { byte *data; int maxsize, cursize; } sizebuf_t;
extern clientState_t cl;
char  *Info_ValueForKey(char *s, char *key);
void   MSG_WriteByte(sizebuf_t *sb, int c);
void   MSG_WriteShort(sizebuf_t *sb, int c);
void   SZ_Write(sizebuf_t *buf, const void *data, int length);
void   S_Capture_Shutdown(void);

#endif // QWL_TEST_QUAKEDEF_H

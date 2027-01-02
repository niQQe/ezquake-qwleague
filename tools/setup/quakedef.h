/*
QWLeague Setup's stand-in for the engine's quakedef.h: only what the
client's files it builds (qwl_update_parse.c, qwl_sha256.c) need, the types
as q_shared.h has them (keep them in step). strlcpy and strlcat are
qwl_setup_util.c's (mingw has none).
*/

#ifndef QWL_SETUP_QUAKEDEF_H
#define QWL_SETUP_QUAKEDEF_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef enum { false, true } qbool;

size_t strlcpy(char *dst, const char *src, size_t size);
size_t strlcat(char *dst, const char *src, size_t size);

#endif // QWL_SETUP_QUAKEDEF_H

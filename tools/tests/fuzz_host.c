/*
Fuzz target: what the server prints that the host reads (qwl_host_io.c):
the bytes as a centre print, read for KTX's countdown and its warmup, and as
a print, read for a player readying (into a name buffer just big enough, and one too
small); and as numbers from outside text.
*/

#include "quakedef.h"
#include "qwl_host.h"
#include "qwl_test.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	char text[1024], name[32], tiny[2];
	float f[4];
	qwl_warmup_t warm;
	int v;
	size_t n = size < sizeof(text) - 1 ? size : sizeof(text) - 1;
	memcpy(text, data, n);
	text[n] = '\0';
	QWL_ParseCountdown(text);
	QWL_ParseWarmup(text, &warm);
	QWL_ParseReady(text, name, sizeof(name));
	QWL_ParseReady(text, tiny, sizeof(tiny));
	QWL_ParseInt(text, -1000, 1000, &v);
	QWL_ParseFloats(text, f, 4);
	return 0;
}

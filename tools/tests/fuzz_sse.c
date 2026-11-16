/*
Fuzz target: the event stream's wire (qwl_api_sse.c). The bytes as a stream
read in one go, then again in pieces whose sizes the bytes themselves pick;
every event that comes out is checked to be what the parser promises (a
name we keep, data that fits).
*/

#include "quakedef.h"
#include "qwl_api.h"
#include "qwl_api_internal.h"
#include "qwl_test.h"

static void Emit(const char *type, const char *data, void *ctx)
{
	size_t i, n = strlen(type);
	(void)ctx;
	if (n == 0 || n >= QWLA_SSE_TYPE || strlen(data) >= QWLA_SSE_DATA) abort();
	for (i = 0; i < n; i++) {
		if (!isalnum((unsigned char)type[i]) && type[i] != '_' && type[i] != '-') abort();
	}
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	static qwla_sse_t p;
	size_t i, step;
	QWLA_SseReset(&p);
	QWLA_SseFeed(&p, (const char *)data, size, Emit, NULL);
	QWLA_SseReset(&p);
	for (i = 0; i < size; i += step) {
		step = 1 + data[i] % 17;
		if (step > size - i) step = size - i;
		QWLA_SseFeed(&p, (const char *)data + i, step, Emit, NULL);
	}
	return 0;
}

/*
Fuzz target: a datagram on the ping's socket, as the STUN answer reader
takes it (qwl_stun.c's Stun_Reply): it may only ever say yes to a whole
Binding success, and read nothing past what came. The rest of the bytes as
round-trip samples for the median.
*/

#include <string.h>
#include "../../src/qwleague/engine/qwl_stun.c"   // (its protocol's helpers are static: reached from here)
#include "qwl_test.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	unsigned char id[12];
	float xs[16];
	int n = 0;
	size_t i;
	if (size <= 0x7fffffff && Stun_Reply(data, (int)size, id)) {
		if (size < QWL_STUN_LEN || data[0] != 0x01 || data[1] != 0x01) __builtin_trap();   // (a yes it shouldn't have said)
	}
	for (i = 0; i + 1 < size && n < 16; i += 2) xs[n++] = (float)(data[i] << 8 | data[i + 1]);
	Stun_Median(xs, n);
	return 0;
}

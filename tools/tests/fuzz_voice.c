/*
Fuzz target: a voice body, as the readers take one apart. The first bytes
choose a run of reads (8, 16, 32, 64 bits, a string into a buffer of 1 to
64), the rest is the body; and the same bytes as replay-window counters.
*/

#define QWLV_STANDALONE
#include "../../src/qwleague/engine/qwl_voice_net.c"
#include "qwl_test.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	qwlv_r_t r;
	qwlv_net_t n;
	char s[64];
	size_t plan = size < 16 ? size : 16, i;
	r.b = data + plan;
	r.len = (int)(size - plan);
	r.pos = 0;
	r.bad = 0;
	for (i = 0; i < plan; i++) {
		switch (data[i] & 7) {
		case 0: QWLV_R8(&r); break;
		case 1: QWLV_R16(&r); break;
		case 2: QWLV_R32(&r); break;
		case 3: QWLV_R64(&r); break;
		default: QWLV_RStr(&r, s, 1 + (data[i] >> 3) % sizeof(s)); break;
		}
	}
	memset(&n, 0, sizeof(n));
	for (i = 0; i + 8 <= size; i += 8) Accept(&n, Get64(data + i));
	return 0;
}

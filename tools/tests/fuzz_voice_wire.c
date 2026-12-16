/*
Fuzz target: a stream of voice messages from one speaker, as the game server
wire's adapter takes them. Each record is a generation byte, a sequence byte,
a gap in milliseconds (two bytes), a length and that many bytes of "Opus";
the speaker's state carries across the records, as it does in play.
*/

#define QWLV_STANDALONE
#include "../../src/qwleague/engine/qwl_voice_wire.c"
#include "qwl_test.h"

#define REC_HEAD 5

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	qwlv_wire_t w;
	qwlv_wire_msg_t m;
	unsigned short out;
	double now = 1.0;
	size_t pos = 0, len;

	QWLV_Wire_Reset(&w);
	while (size - pos >= REC_HEAD) {
		m.gen_byte = data[pos];
		m.seq_byte = data[pos + 1];
		now += (data[pos + 2] | (data[pos + 3] << 8)) / 1000.0;
		len = data[pos + 4];
		pos += REC_HEAD;
		if (len > size - pos) len = size - pos;
		m.opus = data + pos;
		m.len = (int)len;
		QWLV_Wire_Frame(&w, &m, now, &out);
		pos += len;
	}
	return 0;
}

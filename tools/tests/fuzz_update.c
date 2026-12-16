/*
Fuzz target: a release's JSON (qwl_update_parse.c). The bytes as a manifest;
a release it takes must hold to the API's rules (else a lie got through: the
run aborts): every path QWLU_PathOk, every hash 64 hex, every size >= 0 and
within the cap, its version against a build's (QWLU_OtherCommit). The bytes as
a release event's data too (QWLU_ReleaseFor).
*/

#include "quakedef.h"
#include "qwl_update_internal.h"
#include "qwl_test.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	static qwlu_release_t r;
	static char text[4096];
	char err[64];
	int i, out[4];
	if (size < sizeof(text)) {   // (an event's data: NUL-ended, as the stream hands it on)
		memcpy(text, data, size);
		text[size] = '\0';
		QWLU_ReleaseFor(text, "win64");
	}
	if (!QWLU_Parse((const char *)data, size, &r, err, sizeof(err))) return 0;
	for (i = 0; i < r.n; i++) {
		if (!QWLU_PathOk(r.files[i].path) || strlen(r.files[i].sha256) != 64 || r.files[i].size < 0 || r.files[i].size > ((int64_t)1 << 31)) abort();
	}
	QWLU_OtherCommit(r.version, "9383~e223dd84b");
	QWLU_Changed(&r, &r, out, 4);
	return 0;
}

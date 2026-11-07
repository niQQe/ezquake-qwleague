/*
qwl_sha256.c against its standards' vectors: SHA-256 from FIPS 180-4's
examples (one block, empty, two blocks, a million 'a's), base64url from
RFC 4648's, and the PKCE challenge from RFC 7636's appendix B.
*/

#include <string.h>
#include <stdlib.h>
#include "qwl_test.h"
#include "qwl_sha256.h"

static const char *Hex(const unsigned char d[32])
{
	static char out[65];
	int i;
	for (i = 0; i < 32; i++) snprintf(out + 2 * i, 3, "%02x", d[i]);
	return out;
}

static const char *Sha(const char *msg, size_t len)
{
	unsigned char d[32];
	QWL_Sha256((const unsigned char *)msg, len, d);
	return Hex(d);
}

static const char *B64(const char *in, size_t n)
{
	static char out[64];
	QWL_B64Url((const unsigned char *)in, n, out);
	return out;
}

int main(void)
{
	char *million = (char *)malloc(1000000);
	unsigned char d[32];
	char challenge[64];
	const char *two = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";

	CHECK_STR(Sha("abc", 3), "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
	CHECK_STR(Sha("", 0), "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
	CHECK_STR(Sha(two, strlen(two)), "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
	if (million) {
		memset(million, 'a', 1000000);
		CHECK_STR(Sha(million, 1000000), "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
		free(million);
	}
	// lengths either side of a block's padding boundary (55, 56, 64 bytes)
	CHECK_STR(Sha("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", 55), "9f4390f8d30c2dd92ec9f095b65e2b9ae9b0a925a5258e241c9f1e910f734318");
	CHECK_STR(Sha("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", 56), "b35439a4ac6f0948b6d6f9e3c6af0f5f590ce20f1bde7090ef7970686ec6738a");
	CHECK_STR(Sha("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", 64), "ffe054fe7ae0cb6dc65c3af9b61d5209f439851db43d0ba5997337df154668eb");

	CHECK_STR(B64("", 0), "");
	CHECK_STR(B64("f", 1), "Zg");
	CHECK_STR(B64("fo", 2), "Zm8");
	CHECK_STR(B64("foo", 3), "Zm9v");
	CHECK_STR(B64("foob", 4), "Zm9vYg");
	CHECK_STR(B64("fooba", 5), "Zm9vYmE");
	CHECK_STR(B64("foobar", 6), "Zm9vYmFy");
	CHECK_STR(B64("\xfb\xff\xbf", 3), "-_-_");   // the URL alphabet's two

	QWL_Sha256((const unsigned char *)"dBjftJeZ4CVP-mB92K27uhbUJU1p1r_wW1gFWFOEjXk", 43, d);
	QWL_B64Url(d, 32, challenge);
	CHECK_STR(challenge, "E9Melhoa2OwvFrEMTJguCHaoeK1t8URWbuGJSstw-cM");

	return QWL_TEST_END();
}

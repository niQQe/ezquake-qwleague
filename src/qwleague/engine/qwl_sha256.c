/*
SHA-256 (FIPS 180-4), unpadded base64url (RFC 4648 §5) and hex: what the sign-in's
PKCE challenge needs (qwl_api_auth.c) and the updater's and trophies' files
are checked with (qwl_update.c, qwl_trophy.c: as they download, or a file
already here), where the OS's crypto isn't on
every platform we build for. Plain C with nothing of the engine's; its known-answer
tests (FIPS's vectors, RFC 7636's appendix B) are tools/tests/test_sha256.c.
*/

#include "qwl_sha256.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SHA_FILE_PIECE ((size_t)1 << 16)   // a file hashed this much at a time

static const uint32_t sha_k[64] = {
	0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
	0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
	0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
	0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
	0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
	0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
	0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
	0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
};
#define SHA_ROR(x, n) (((x) >> (n)) | ((x) << (32 - (n))))

// One 64-byte block into the state h.
static void Block(uint32_t h[8], const unsigned char blk[64])
{
	uint32_t w[64], v[8], t1, t2;
	size_t i;
	for (i = 0; i < 16; i++) {
		w[i] = (uint32_t)blk[4 * i] << 24 | (uint32_t)blk[4 * i + 1] << 16 | (uint32_t)blk[4 * i + 2] << 8 | blk[4 * i + 3];
	}
	for (i = 16; i < 64; i++) {
		uint32_t s0 = SHA_ROR(w[i - 15], 7) ^ SHA_ROR(w[i - 15], 18) ^ (w[i - 15] >> 3);
		uint32_t s1 = SHA_ROR(w[i - 2], 17) ^ SHA_ROR(w[i - 2], 19) ^ (w[i - 2] >> 10);
		w[i] = w[i - 16] + s0 + w[i - 7] + s1;
	}
	memcpy(v, h, sizeof(v));
	for (i = 0; i < 64; i++) {
		t1 = v[7] + (SHA_ROR(v[4], 6) ^ SHA_ROR(v[4], 11) ^ SHA_ROR(v[4], 25)) + ((v[4] & v[5]) ^ (~v[4] & v[6])) + sha_k[i] + w[i];
		t2 = (SHA_ROR(v[0], 2) ^ SHA_ROR(v[0], 13) ^ SHA_ROR(v[0], 22)) + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
		memmove(v + 1, v, 7 * sizeof(v[0]));
		v[4] += t1;
		v[0] = t1 + t2;
	}
	for (i = 0; i < 8; i++) h[i] += v[i];
}

void QWL_Sha256_Init(qwl_sha256_t *s)
{
	static const uint32_t h0[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
	memcpy(s->h, h0, sizeof(h0));
	s->len = 0;
	s->n = 0;
}

void QWL_Sha256_Update(qwl_sha256_t *s, const void *data, size_t len)
{
	const unsigned char *p = (const unsigned char *)data;
	s->len += len;
	while (len) {
		size_t take = 64 - s->n < len ? 64 - s->n : len;
		memcpy(s->buf + s->n, p, take);
		s->n += take;
		p += take;
		len -= take;
		if (s->n == 64) {
			Block(s->h, s->buf);
			s->n = 0;
		}
	}
}

void QWL_Sha256_Final(qwl_sha256_t *s, unsigned char out[32])
{
	uint64_t bits = s->len * 8;
	size_t i;
	s->buf[s->n++] = 0x80;   // the message's 0x80, zeros, its length in bits last
	if (s->n > 56) {
		memset(s->buf + s->n, 0, 64 - s->n);
		Block(s->h, s->buf);
		s->n = 0;
	}
	memset(s->buf + s->n, 0, 56 - s->n);
	for (i = 0; i < 8; i++) s->buf[56 + i] = (unsigned char)(bits >> (56 - 8 * i));
	Block(s->h, s->buf);
	for (i = 0; i < 8; i++) {
		out[4 * i] = (unsigned char)(s->h[i] >> 24);
		out[4 * i + 1] = (unsigned char)(s->h[i] >> 16);
		out[4 * i + 2] = (unsigned char)(s->h[i] >> 8);
		out[4 * i + 3] = (unsigned char)s->h[i];
	}
}

void QWL_Sha256(const unsigned char *msg, size_t len, unsigned char out[32])
{
	qwl_sha256_t s;
	QWL_Sha256_Init(&s);
	QWL_Sha256_Update(&s, msg, len);
	QWL_Sha256_Final(&s, out);
}

int64_t QWL_Sha256_File(const char *path, int64_t max, char hex[65])
{
	unsigned char digest[32], *buf;
	qwl_sha256_t s;
	int64_t total = 0;
	size_t n;
	int bad;
	FILE *f;

	hex[0] = '\0';
	if (!(f = fopen(path, "rb"))) return -1;
	if (!(buf = (unsigned char *)malloc(SHA_FILE_PIECE))) {
		fclose(f);
		return -1;
	}
	QWL_Sha256_Init(&s);
	while (total <= max && (n = fread(buf, 1, SHA_FILE_PIECE, f)) > 0) {
		QWL_Sha256_Update(&s, buf, n);
		total += (int64_t)n;
	}
	bad = ferror(f);
	fclose(f);   // (only read: nothing to lose)
	free(buf);
	if (bad) return -1;
	QWL_Sha256_Final(&s, digest);
	QWL_Hex(digest, sizeof(digest), hex);
	return total;
}

void QWL_B64Url(const unsigned char *in, size_t n, char *out)
{
	static const char abc[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
	size_t i;
	uint32_t acc = 0;
	int have = 0;
	for (i = 0; i < n; i++) {
		acc = acc << 8 | in[i];
		have += 8;
		while (have >= 6) *out++ = abc[(acc >> (have -= 6)) & 63];
	}
	if (have) *out++ = abc[(acc << (6 - have)) & 63];
	*out = '\0';
}

void QWL_Hex(const unsigned char *in, size_t n, char *out)
{
	static const char digits[] = "0123456789abcdef";
	size_t i;
	for (i = 0; i < n; i++) {
		out[2 * i] = digits[in[i] >> 4];
		out[2 * i + 1] = digits[in[i] & 15];
	}
	out[2 * n] = '\0';
}

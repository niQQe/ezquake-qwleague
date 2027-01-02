/*
SHA-256, unpadded base64url and hex: qwl_sha256.c.
*/

#ifndef QWL_SHA256_H
#define QWL_SHA256_H

#include <stddef.h>
#include <stdint.h>

// A SHA-256 taken a piece at a time (a download's, as it comes): Init, Update
// with each piece, Final into out. Its own state: any thread.
typedef struct {
	uint32_t      h[8];
	uint64_t      len;       // bytes so far
	unsigned char buf[64];   // ...the last block's, not full yet
	size_t        n;
} qwl_sha256_t;
void QWL_Sha256_Init(qwl_sha256_t *s);
void QWL_Sha256_Update(qwl_sha256_t *s, const void *data, size_t len);
void QWL_Sha256_Final(qwl_sha256_t *s, unsigned char out[32]);

// The SHA-256 of len bytes at msg into out. Any thread.
void QWL_Sha256(const unsigned char *msg, size_t len, unsigned char out[32]);

// The file at path hashed a piece at a time, its SHA-256 as lower-case hex
// into hex (65 bytes): returns how many bytes it read, at most a piece past
// max (a longer file's hash is of its start), so a size and hash compared
// with what's wanted say whether it's that file. -1, hex "", when it can't
// be opened or read, or no memory. Any thread.
int64_t QWL_Sha256_File(const char *path, int64_t max, char hex[65]);

// n bytes as unpadded base64url (RFC 4648 §5) into out, NUL-terminated: out
// holds at least (4 * n + 2) / 3 + 1 bytes. Any thread.
void QWL_B64Url(const unsigned char *in, size_t n, char *out);

// n bytes as lower-case hex into out, NUL-terminated: out holds at least
// 2 * n + 1 bytes. Any thread.
void QWL_Hex(const unsigned char *in, size_t n, char *out);

#endif // QWL_SHA256_H

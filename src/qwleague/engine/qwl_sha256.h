/*
SHA-256 and unpadded base64url: qwl_sha256.c.
*/

#ifndef QWL_SHA256_H
#define QWL_SHA256_H

#include <stddef.h>

// The SHA-256 of len bytes at msg into out. Any thread.
void QWL_Sha256(const unsigned char *msg, size_t len, unsigned char out[32]);

// n bytes as unpadded base64url (RFC 4648 §5) into out, NUL-terminated: out
// holds at least (4 * n + 2) / 3 + 1 bytes. Any thread.
void QWL_B64Url(const unsigned char *in, size_t n, char *out);

#endif // QWL_SHA256_H

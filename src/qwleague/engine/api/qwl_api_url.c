/*
QWLeague API client: text in URLs. A name as a path segment, a query
string's values, and the target of an HTTP request line: what the sign-in's
loopback listener reads (qwl_api_auth.c) from whatever the browser, or any
page in it, sends to our port. Nothing here touches the network or the
engine; tools/tests/test_url.c tests it, and fuzzes it.
*/

#include "quakedef.h"
#include "qwl_api.h"
#include "qwl_api_internal.h"

// A player's name as a URL path segment (spaces, '#', '?', '/' and the rest
// percent-encoded).
const char *QWLA_UrlName(char *buf, size_t n, const char *name)
{
	static const char *hex = "0123456789ABCDEF";
	size_t o = 0;
	for (; *name && o + 4 < n; name++) {
		unsigned char c = (unsigned char)*name;
		if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') buf[o++] = c;
		else { buf[o++] = '%'; buf[o++] = hex[c >> 4]; buf[o++] = hex[c & 15]; }
	}
	buf[o] = '\0';
	return buf;
}

// s, decoded in place: %XX as its byte, '+' as a space. A malformed escape
// is kept as it is.
static void PercentDecode(char *s)
{
	char *r = s, *w = s;
	while (*r) {
		if (*r == '+') { *w++ = ' '; r++; }
		else if (*r == '%' && isxdigit((unsigned char)r[1]) && isxdigit((unsigned char)r[2])) {
			char hex[3];
			hex[0] = r[1];
			hex[1] = r[2];
			hex[2] = '\0';
			*w++ = (char)strtol(hex, NULL, 16);
			r += 3;
		}
		else *w++ = *r++;
	}
	*w = '\0';
}

qbool QWLA_QueryGet(const char *query, const char *key, char *out, size_t n)
{
	size_t kl = strlen(key);
	const char *p = query;
	if (!n) return false;
	while (p && *p) {
		const char *amp = strchr(p, '&');
		size_t seg = amp ? (size_t)(amp - p) : strlen(p);
		if (seg > kl && !strncmp(p, key, kl) && p[kl] == '=') {
			size_t vl = seg - kl - 1;
			if (vl >= n) return false;   // (cut, a code or a state would be another one)
			memcpy(out, p + kl + 1, vl);
			out[vl] = '\0';
			PercentDecode(out);
			return true;
		}
		p = amp ? amp + 1 : NULL;
	}
	return false;
}

void QWLA_RequestTarget(char *req, char **path, char **query)
{
	char *sp, *p = strchr(req, ' ');
	p = p ? p + 1 : req;
	if ((sp = strpbrk(p, " \r\n")) != NULL) *sp = '\0';
	*query = strchr(p, '?');
	if (*query) *(*query)++ = '\0';
	*path = p;
}

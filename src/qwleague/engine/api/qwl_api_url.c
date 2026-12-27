/*
QWLeague API client: text in URLs and headers. A name as a path segment, a
query string's values, and the target of an HTTP request line: what the
sign-in's loopback listener reads (qwl_api_auth.c) from whatever the
browser, or any page in it, sends to our port. And the allowlists for what
the session reaches: a value a header may carry, an API base it may be sent
to, a name the server sends that becomes a path or a host (a map, a region),
a Discord channel's link the system opens.
Nothing here touches the network or the engine; tools/tests/test_url.c
tests it, and fuzzes it.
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

qbool QWLA_Chars(const char *s, const char *allowed)
{
	if (!*s) return false;
	for (; *s; s++) if (!isalnum((unsigned char)*s) && !strchr(allowed, *s)) return false;
	return true;
}

qbool QWLA_DiscordChannel(const char *link, char *dst, size_t n)
{
	const char *ids = link + strlen(QWLA_DISCORD_LINK);
	size_t server, channel;
	if (strncmp(link, QWLA_DISCORD_LINK, strlen(QWLA_DISCORD_LINK))) return false;
	server = strspn(ids, "0123456789");
	if (!server || ids[server] != '/') return false;
	channel = strspn(ids + server + 1, "0123456789");
	if (!channel || ids[server + 1 + channel] || server + 1 + channel >= n) return false;
	strlcpy(dst, ids, n);
	return true;
}

// A value that may go into a Cookie or X-CSRF-Token header: 1..n-1 bytes of
// [A-Za-z0-9._~-] (c-standard §12): no CR, LF, ';' or space to break a
// header with, and never cut short to fit.
qbool QWLA_TokenOk(const char *s, size_t n)
{
	size_t i;
	for (i = 0; s[i]; i++) {
		char c = s[i];
		if (i + 1 >= n) return false;
		if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '~' || c == '-'))
			return false;
	}
	return i > 0;
}

// An API base the session may be sent to (c-standard §12): https:// and a
// host of [A-Za-z0-9.-], or http:// to exactly localhost or 127.0.0.1 (a dev
// box); then at most a port and a closing '/'. No userinfo ('@'), no path.
qbool QWLA_BaseOk(const char *b)
{
	qbool tls = !strncmp(b, "https://", 8);
	const char *h, *p, *port;
	size_t n;
	if (!tls && strncmp(b, "http://", 7)) return false;
	h = b + (tls ? 8 : 7);
	for (p = h; (*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') || *p == '.' || *p == '-'; p++) ;
	n = (size_t)(p - h);
	if (!n) return false;
	if (*p == ':') {
		for (port = ++p; *p >= '0' && *p <= '9'; p++) ;
		if (p == port || p - port > 5) return false;
	}
	if (*p == '/') p++;
	if (*p) return false;
	return tls || (n == 9 && (!strncmp(h, "localhost", 9) || !strncmp(h, "127.0.0.1", 9)));
}

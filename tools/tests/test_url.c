/*
qwl_api_url.c: a query's values (percent-decoded), an HTTP request line's
target, a name as a path segment. What the sign-in's loopback listener reads
from whatever reaches its port, so the hostile cases matter as much as the
plain ones (and fuzz_url.c fuzzes the lot).
*/

#include "quakedef.h"
#include "qwl_api.h"
#include "qwl_api_internal.h"
#include "qwl_test.h"

// s as a query's value, decoded as the listener reads one.
static const char *Decoded(const char *s)
{
	static char query[256], buf[256];
	snprintf(query, sizeof(query), "v=%s", s);
	if (!QWLA_QueryGet(query, "v", buf, sizeof(buf))) return "(absent)";
	return buf;
}

static void Target(const char *line, const char *want_path, const char *want_query)
{
	char buf[256], *path, *query;
	strlcpy(buf, line, sizeof(buf));
	QWLA_RequestTarget(buf, &path, &query);
	CHECK_STR(path, want_path);
	if (want_query) CHECK_STR(query, want_query);
	else CHECK(query == NULL);
}

int main(void)
{
	char out[16], seg[64];

	CHECK_STR(Decoded("a%20b+c"), "a b c");
	CHECK_STR(Decoded("%41%42%43"), "ABC");
	CHECK_STR(Decoded("100%"), "100%");          // a malformed escape kept as it is
	CHECK_STR(Decoded("%4"), "%4");
	CHECK_STR(Decoded("%zz"), "%zz");
	CHECK_STR(Decoded(""), "");

	CHECK(QWLA_QueryGet("code=abc&state=xyz", "code", out, sizeof(out)));
	CHECK_STR(out, "abc");
	CHECK(QWLA_QueryGet("code=abc&state=xyz", "state", out, sizeof(out)));
	CHECK_STR(out, "xyz");
	CHECK(!QWLA_QueryGet("code=abc", "state", out, sizeof(out)));
	CHECK(!QWLA_QueryGet("xcode=abc", "code", out, sizeof(out)));      // a longer key isn't it
	CHECK(!QWLA_QueryGet("code", "code", out, sizeof(out)));            // no '='
	CHECK(QWLA_QueryGet("code=", "code", out, sizeof(out)));            // present, empty (the listener refuses an empty code)
	CHECK_STR(out, "");
	CHECK(QWLA_QueryGet("e=a%2Bb", "e", out, sizeof(out)));
	CHECK_STR(out, "a+b");
	CHECK(!QWLA_QueryGet("code=0123456789abcdef", "code", out, sizeof(out)));   // too long: refused, never cut
	CHECK(QWLA_QueryGet("code=0123456789abcde", "code", out, sizeof(out)));     // exactly fits
	CHECK(!QWLA_QueryGet("code=a", "code", out, 0));
	CHECK(!QWLA_QueryGet("", "code", out, sizeof(out)));

	Target("GET /callback?code=1&state=2 HTTP/1.1\r\nHost: x\r\n\r\n", "/callback", "code=1&state=2");
	Target("GET /callback HTTP/1.1\r\n", "/callback", NULL);
	Target("GET /favicon.ico HTTP/1.1", "/favicon.ico", NULL);
	Target("GET /callback?x\r\n", "/callback", "x");
	Target("", "", NULL);
	Target("nospace", "nospace", NULL);

	CHECK_STR(QWLA_UrlName(seg, sizeof(seg), "Abc-_.~"), "Abc-_.~");
	CHECK_STR(QWLA_UrlName(seg, sizeof(seg), "a b/c?#"), "a%20b%2Fc%3F%23");
	CHECK_STR(QWLA_UrlName(seg, sizeof(seg), "\xe5"), "%E5");
	CHECK(strlen(QWLA_UrlName(seg, 5, "abcdefgh")) < 5);   // never past its buffer

	return QWL_TEST_END();
}

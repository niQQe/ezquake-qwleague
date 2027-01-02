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

	CHECK(QWLA_Chars("dm2dmm4", "_-") && QWLA_Chars("end_2-b", "_-"));   // a map name
	CHECK(!QWLA_Chars("", "_-"));                                    // none isn't one
	CHECK(!QWLA_Chars("../evil", "_-") && !QWLA_Chars("a b", "_-") && !QWLA_Chars("se;quit", "_-"));
	CHECK(QWLA_Chars("se.qwleague.com", ".-") && !QWLA_Chars("se_x", ".-"));   // a host: dots, no underscore
	CHECK(!QWLA_Chars("caf\xc3\xa9", "_-"));                          // letters past ASCII aren't
	// a Discord channel's link: its two ids, and nothing that isn't one
	CHECK(QWLA_DiscordChannel("discord://discord.com/channels/123456789012345678/987654321098765432", seg, sizeof(seg)));
	CHECK_STR(seg, "123456789012345678/987654321098765432");
	CHECK(QWLA_DiscordChannel("discord://discord.com/channels/12/34", seg, 6) && !strcmp(seg, "12/34"));   // fits, its NUL too
	CHECK(!QWLA_DiscordChannel("discord://discord.com/channels/12/345", seg, 6));   // too long: refused, never cut...
	CHECK_STR(seg, "12/34");                                                        // ...dst as it was
	CHECK(!QWLA_DiscordChannel("", seg, sizeof(seg)));
	CHECK(!QWLA_DiscordChannel("discord://discord.com/channels/", seg, sizeof(seg)));
	CHECK(!QWLA_DiscordChannel("discord://discord.com/channels/12", seg, sizeof(seg)));
	CHECK(!QWLA_DiscordChannel("discord://discord.com/channels//34", seg, sizeof(seg)));
	CHECK(!QWLA_DiscordChannel("discord://discord.com/channels/12/", seg, sizeof(seg)));
	CHECK(!QWLA_DiscordChannel("discord://discord.com/channels/12/34/56", seg, sizeof(seg)));
	CHECK(!QWLA_DiscordChannel("discord://discord.com/channels/12/34?x=1", seg, sizeof(seg)));
	CHECK(!QWLA_DiscordChannel("discord://discord.com/channels/12/34 & calc", seg, sizeof(seg)));
	CHECK(!QWLA_DiscordChannel("discord://discord.com/channels/../34", seg, sizeof(seg)));
	CHECK(!QWLA_DiscordChannel("https://discord.com/channels/12/34", seg, sizeof(seg)));
	CHECK(!QWLA_DiscordChannel("file:///C:/12/34", seg, sizeof(seg)));

	CHECK(QWLA_TokenOk("aB3_-.~x", 16));
	CHECK(!QWLA_TokenOk("", 16));                       // none isn't a session
	CHECK(!QWLA_TokenOk("abc\r\nX-Evil: 1", 64));      // a header split
	CHECK(!QWLA_TokenOk("a;b", 16));
	CHECK(!QWLA_TokenOk("a b", 16));
	CHECK(!QWLA_TokenOk("\xe5", 16));
	CHECK(QWLA_TokenOk("abcdefg", 8));                  // fits, its NUL too
	CHECK(!QWLA_TokenOk("abcdefgh", 8));                // too long: refused, never cut

	CHECK(QWLA_BaseOk("https://qwleague.com"));
	CHECK(QWLA_BaseOk("https://dev.qwleague.com/"));
	CHECK(QWLA_BaseOk("https://qwleague.com:8443"));
	CHECK(QWLA_BaseOk("http://localhost:8000"));
	CHECK(QWLA_BaseOk("http://127.0.0.1"));
	CHECK(!QWLA_BaseOk("http://qwleague.com"));          // plain http off the dev box
	CHECK(!QWLA_BaseOk("http://localhost.evil.example"));
	CHECK(!QWLA_BaseOk("http://127.0.0.1@evil.example"));
	CHECK(!QWLA_BaseOk("https://user@qwleague.com"));
	CHECK(!QWLA_BaseOk("https://qwleague.com/api"));     // no path
	CHECK(!QWLA_BaseOk("https://"));
	CHECK(!QWLA_BaseOk("https://qwleague.com:"));
	CHECK(!QWLA_BaseOk("https://qwleague.com:123456"));
	CHECK(!QWLA_BaseOk("ftp://qwleague.com"));
	CHECK(!QWLA_BaseOk(""));

	return QWL_TEST_END();
}

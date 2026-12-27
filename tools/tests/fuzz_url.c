/*
Fuzz target: what reaches the sign-in's loopback port. The bytes as an HTTP
request: its target split, then its query's code, state and error read, as
the listener does (qwl_api_auth.c's ServeCallback); and as a name made a path
segment, into a buffer just big enough or too small; and as a session value
and an API base, and a Discord channel's link, through their allowlists.
*/

#include "quakedef.h"
#include "qwl_api.h"
#include "qwl_api_internal.h"
#include "qwl_test.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	char req[8192], value[128], seg[64], *path, *query;
	size_t n = size < sizeof(req) - 1 ? size : sizeof(req) - 1;
	memcpy(req, data, n);
	req[n] = '\0';
	QWLA_UrlName(seg, sizeof(seg), req);
	QWLA_UrlName(seg, 4, req);
	QWLA_RequestTarget(req, &path, &query);
	if (query) {
		QWLA_QueryGet(query, "code", value, sizeof(value));
		QWLA_QueryGet(query, "state", value, sizeof(value));
		QWLA_QueryGet(query, "error", value, 1);
	}
	QWLA_QueryGet(path, "x", value, sizeof(value));   // (the path as a query, too)
	QWLA_TokenOk(path, sizeof(value));
	QWLA_BaseOk(path);
	QWLA_Chars(path, "_-");
	QWLA_DiscordChannel(path, seg, 8);
	return 0;
}

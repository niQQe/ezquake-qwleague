/*
QWLeague API client: the event stream's wire. Server-sent events
(text/event-stream, the WHATWG spec's "event stream interpretation") read
from whatever chunks the network hands over, each finished event handed on
whole. Nothing of the network's or the engine's, so it's tested and fuzzed
on its own (tools/tests/test_sse.c, fuzz_sse.c); the connection that feeds
it is qwl_api_events.c's.
*/

#include "quakedef.h"
#include "qwl_api.h"
#include "qwl_api_internal.h"

void QWLA_SseReset(qwla_sse_t *p)
{
	memset(p, 0, sizeof(*p));
}

// An event's name we keep: 1..QWLA_SSE_TYPE-1 of [A-Za-z0-9_-] (the server's
// are snake_case); anything else names no event we'd act on.
static qbool TypeOk(const char *s, size_t n)
{
	size_t i;
	if (n == 0 || n >= QWLA_SSE_TYPE) return false;
	for (i = 0; i < n; i++) {
		unsigned char c = (unsigned char)s[i];
		if (!isalnum(c) && c != '_' && c != '-') return false;
	}
	return true;
}

// The blank line: the event read so far handed on (when it has data, all of
// it kept, and a name we keep), then started over.
static void Dispatch(qwla_sse_t *p, qwla_sse_fn emit, void *ctx)
{
	if (p->data_len > 0 && !p->data_long && !p->type_bad) {
		p->data[--p->data_len] = '\0';   // (each data line added a '\n'; the last one isn't the event's)
		emit(p->type[0] ? p->type : "message", p->data, ctx);
	}
	p->type[0] = '\0';
	p->type_bad = false;
	p->data[0] = '\0';
	p->data_len = 0;
	p->data_long = false;
}

// One whole line (no line end, no NUL in it): a field, a comment, or the end
// of an event.
static void Line(qwla_sse_t *p, qwla_sse_fn emit, void *ctx)
{
	const char *name = p->line, *value;
	size_t name_len, value_len;
	const char *colon = memchr(p->line, ':', p->line_len);

	if (p->line_len == 0) {
		Dispatch(p, emit, ctx);
		return;
	}
	if (colon == p->line) return;   // a comment (the server's keepalive)
	if (colon) {
		name_len = (size_t)(colon - p->line);
		value = colon + 1;
		if (value < p->line + p->line_len && *value == ' ') value++;
		value_len = p->line_len - (size_t)(value - p->line);
	}
	else {
		name_len = p->line_len;
		value = p->line + p->line_len;
		value_len = 0;
	}
	if (name_len == 5 && !memcmp(name, "event", 5)) {
		p->type_bad = !TypeOk(value, value_len);
		if (p->type_bad) p->type[0] = '\0';
		else {
			memcpy(p->type, value, value_len);
			p->type[value_len] = '\0';
		}
	}
	else if (name_len == 4 && !memcmp(name, "data", 4)) {
		if (p->data_long || value_len + 1 >= sizeof(p->data) - p->data_len) {   // (its '\n', and the NUL after)
			p->data_long = true;
			return;
		}
		memcpy(p->data + p->data_len, value, value_len);
		p->data_len += value_len;
		p->data[p->data_len++] = '\n';
		p->data[p->data_len] = '\0';
	}
	// id, retry and any other field: nothing we use
}

void QWLA_SseFeed(qwla_sse_t *p, const char *bytes, size_t n, qwla_sse_fn emit, void *ctx)
{
	size_t i;
	for (i = 0; i < n; i++) {
		char c = bytes[i];
		if (c == '\n' && p->after_cr) {   // CR LF: one line end, the CR's
			p->after_cr = false;
			continue;
		}
		p->after_cr = c == '\r';
		if (c == '\r' || c == '\n') {
			if (!p->line_bad) Line(p, emit, ctx);
			p->line_len = 0;
			p->line_bad = false;
			continue;
		}
		if (p->line_bad) continue;
		if (c == '\0' || p->line_len + 1 >= sizeof(p->line)) {   // a NUL, or a line longer than any event we keep: skipped to its end...
			p->line_bad = true;
			p->data_long = true;                                  // ...and the event it's in dropped (never cut)
			continue;
		}
		p->line[p->line_len++] = c;
	}
}

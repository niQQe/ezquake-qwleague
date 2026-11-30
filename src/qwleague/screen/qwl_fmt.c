/*
QWLeague screen — words and figures as the pages print them: deltas, clocks,
thousands, dates and days, how long ago, a series' length, K/D, QW text made
plain, countries and continents. Siblings: qwl_menu_common.c and the rest
qwl_menu.h lists.
*/

#include "qwl_menu.h"

#define FMT_TIME_MAX 253402300799.0   // 9999-12-31 23:59:59 UTC: the last time a 4-digit year says (and far inside time_t)

const char *FmtDelta(int d)
{
	return d > 0 ? va("+%d", d) : d < 0 ? va("%d", d) : "0";
}

const char *FmtClock(double secs)
{
	int t = (int)secs;
	if (t < 0) t = 0;
	return va("%d:%02d", t / 60, t % 60);
}

// 1234567 as "1,234,567" (a rotating buffer: good for the next three calls).
const char *FmtThousands(int n)
{
	// cppcheck-suppress constVariable ; written through out
	static char buf[4][24];
	static int slot;
	char digits[16], *out = buf[slot = (slot + 1) & 3];
	int len, i, k = 0;
	unsigned u = n < 0 ? 0u - (unsigned)n : (unsigned)n;
	snprintf(digits, sizeof(digits), "%u", u);
	len = (int)strlen(digits);
	if (n < 0) out[k++] = '-';
	for (i = 0; i < len; i++) {
		if (i && (len - i) % 3 == 0) out[k++] = ',';
		out[k++] = digits[i];
	}
	out[k] = '\0';
	return out;
}

const char *FmtK(int n)
{
	return n >= 1000000 ? va("%.1fM", n / 1e6) : n >= 10000 ? va("%.1fk", n / 1e3) : FmtThousands(n);
}

const char *FmtBytes(int64_t n)
{
	if (n < 0) return "?";
	if (n < (int64_t)1 << 20) return va("%d KB", (int)((n + 1023) >> 10));
	if (n < (int64_t)1 << 30) return va("%.1f MB", (double)n / (1 << 20));
	return va("%.1f GB", (double)n / (1 << 30));
}

qbool LocalTm(time_t t, struct tm *out)
{
	// qwl-check: allow localtime ; this is the one guarded caller
	struct tm *tm = localtime(&t);
	if (!tm) {
		memset(out, 0, sizeof(*out));
		return false;
	}
	*out = *tm;
	return true;
}

qbool LocalTmAt(double when, struct tm *out)
{
	if (!isfinite(when) || when < 0 || when > FMT_TIME_MAX) {
		memset(out, 0, sizeof(*out));
		return false;
	}
	return LocalTm((time_t)when, out);
}

const char *FmtDate(double when, const char *fmt)
{
	static char buf[4][32];
	static int slot;
	struct tm tm;
	char *out = buf[slot = (slot + 1) & 3];
	if (!LocalTmAt(when, &tm) || !strftime(out, sizeof(buf[0]), fmt, &tm)) out[0] = '\0';
	return UI_Upper(out);
}

int DayKey(double when)
{
	struct tm tm;
	if (!LocalTmAt(when, &tm)) return 0;
	return (tm.tm_year + 1900) * 10000 + (tm.tm_mon + 1) * 100 + tm.tm_mday;
}

// "3 DAYS AGO": how long since `when`, to the day; older, its date.
const char *FmtAgo(double when)
{
	double s = (double)time(NULL) - when;
	if (s < 3600) return va("%d MIN AGO", max(1, (int)(s / 60)));
	if (s < 86400) return va("%d H AGO", (int)(s / 3600));
	if (s < 7 * 86400) return (int)(s / 86400) == 1 ? "YESTERDAY" : va("%d DAYS AGO", (int)(s / 86400));
	return FmtDate(when, "%b %d");
}

const char *FmtSeriesLen(int bestof, qbool fixed)
{
	if (bestof <= 1) return "";
	return fixed ? va("GAME OF %d", bestof) : va("BEST OF %d", bestof);
}

const char *FmtPlacement(int games, int of)
{
	if (of <= 0) return "Placement games under way";
	return va("%d of %d placement games played", bound(0, games, of), of);
}

float KdRatio(int frags, int deaths)
{
	return deaths ? (float)frags / deaths : (float)frags;
}

#define QW_TEXT_MAX 46   // QW text read: this many characters at most (a tag's 10, a name's 40)

// The next character of QW text at *s (a byte, or a UTF-8 escape of one),
// *s moved past it, folded to plain ASCII (the web's decodeQuakeByte): the
// red half to its plain one, the gold brackets and numbers to theirs; 0 for
// one with no plain form. *colored: it was the coloured kind (the red half,
// the gold brackets and numbers), as the web tints it.
static unsigned QwFold(const unsigned char **s, qbool *colored)
{
	unsigned c = *(*s)++;
	if ((c == 0xC2 || c == 0xC3) && (**s & 0xC0) == 0x80) c = ((c & 0x1F) << 6) | (*(*s)++ & 0x3F);
	*colored = c >= 128;
	if (c >= 128 && c < 256) c -= 128;
	if (c >= 16 && c <= 27) *colored = true;
	if (c == 16) c = '[';
	else if (c == 17) c = ']';
	else if (c >= 18 && c <= 27) c = '0' + (c - 18);
	return c >= 32 && c < 127 ? c : 0;
}

// A team tag in QW text (colour brackets, numbers, the red half of the
// charset, UTF-8 escapes of it) as plain ASCII for our fonts.
const char *QwPlain(const char *raw)
{
	// cppcheck-suppress constVariable ; written through o
	static char out[4][48];
	static int slot;
	char *o = out[slot = (slot + 1) & 3];
	const unsigned char *s = (const unsigned char *)raw;
	int n = 0;
	qbool colored;
	while (*s && n < QW_TEXT_MAX) {
		unsigned c = QwFold(&s, &colored);
		if (c) o[n++] = (char)c;
	}
	o[n] = '\0';
	return o;
}

// QW text as runs of the plain and the coloured, each drawn in t from `at`
// (x, y; NULL: only measured) — the coloured in gold, the web's QuakeText —
// at most max_w across (a run past it cut short); its width. Main thread
// (UI_TextFit's).
static float QwRuns(const char *raw, qwl_text_t t, float max_w, const float *at)
{
	char run[QW_TEXT_MAX + 1];
	const unsigned char *s = (const unsigned char *)raw;
	color_t plain = t.color;
	float w = 0, rw;
	int n = 0, chars = 0;
	qbool colored = false, was = false;
	for (;;) {
		qbool end = !*s || chars >= QW_TEXT_MAX;
		unsigned c = end ? 0 : QwFold(&s, &colored);
		if (n && (end || (c && colored != was))) {   // a run ends: drawn, measured
			run[n] = '\0';
			t.color = was ? COL_GOLD : plain;
			rw = UI_TextWidth(t, run);
			rw = min(rw, max_w - w);
			if (at && rw > 0) UI_TextFit(at[0] + w, at[1], t, rw, run);
			w += max(0.0f, rw);
			n = 0;
		}
		if (end) break;
		if (c) { run[n++] = (char)c; was = colored; chars++; }
	}
	return w;
}

float Draw_QwText(float x, float y, qwl_text_t t, float max_w, const char *raw)
{
	const float at[2] = { x, y };
	return QwRuns(raw, t, max_w, at);
}

float QwTextWidth(qwl_text_t t, const char *raw)
{
	return QwRuns(raw, t, FLT_MAX, NULL);
}

const char *CountryName(const char *cc)
{
	static const char *map[][2] = { { "SE", "Sweden" }, { "FI", "Finland" }, { "NO", "Norway" }, { "DK", "Denmark" }, { "PL", "Poland" },
	                                { "RU", "Russia" }, { "NL", "Netherlands" }, { "DE", "Germany" }, { "EU", "Europe" }, { "FR", "France" },
	                                { "GB", "United Kingdom" }, { "UA", "Ukraine" }, { "BE", "Belgium" }, { "IS", "Iceland" }, { "EE", "Estonia" } };
	int i;
	for (i = 0; i < (int)(sizeof(map) / sizeof(map[0])); i++) if (!strcasecmp(map[i][0], cc)) return map[i][1];
	return cc;
}

const qwl_continent_t qwl_continents[QWL_CONTINENTS] = {
	{ "eu",  "EU",  "EUROPE" },
	{ "na",  "NA",  "NORTH AMERICA" },
	{ "oce", "OCE", "OCEANIA" },
	{ "sa",  "SA",  "SOUTH AMERICA" },
};

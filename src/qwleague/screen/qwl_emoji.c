/*
QWLeague screen — emoji in text (the comments'): the font draws none, so
each one in qwl_emoji (the website's set, qwl_api_comments.c) is a picture,
"emoji/<code>", drawn a line high where it stands. A Unicode one is found by
its glyph (its U+FE0F after it or not), a face by :code:; a :code: typed for
a Unicode one is one too, and goes to the server as its glyph (the website's
way: Emoji_Glyphs).
*/

#include "qwl_menu.h"

#define EM_VS16     "\xEF\xB8\x8F"   // U+FE0F (an emoji's presentation), after a glyph or not
#define EM_SIZE     0.92f            // a picture this much of the line
#define EM_GAP      0.12f            // ...this much of it either side
#define EM_CODE_MAX 24               // a :code:'s name at most
#define EM_CHAR_MAX 4                // a UTF-8 character's bytes at most

// A glyph's bytes without its trailing U+FE0F.
static size_t Em_Base(const char *glyph)
{
	size_t n = strlen(glyph);
	return n > 3 && !strcmp(glyph + n - 3, EM_VS16) ? n - 3 : n;
}

int Emoji_At(const char *s, int *len)
{
	int i;
	*len = 0;
	if (s[0] == ':') {   // :code:
		const char *end = strchr(s + 1, ':');
		size_t n = end ? (size_t)(end - s - 1) : 0;
		if (!n || n > EM_CODE_MAX) return -1;
		for (i = 0; i < QWL_EMOJI; i++) {
			if (strlen(qwl_emoji[i].code) == n && !strncmp(s + 1, qwl_emoji[i].code, n)) {
				*len = (int)n + 2;
				return i;
			}
		}
		return -1;
	}
	if ((unsigned char)s[0] < 0xE0) return -1;   // (every glyph's first byte is a 3- or 4-byte sequence's)
	for (i = 0; i < QWL_EMOJI_FACES; i++) {
		size_t n = Em_Base(qwl_emoji[i].glyph);
		if (!strncmp(s, qwl_emoji[i].glyph, n)) {
			*len = (int)n + (strncmp(s + n, EM_VS16, 3) ? 0 : 3);
			return i;
		}
	}
	return -1;
}

const char *Emoji_Pic(int i)
{
	return i >= 0 && i < QWL_EMOJI ? va("emoji/%s", qwl_emoji[i].code) : "";
}

void Emoji_Glyphs(const char *in, char *out, size_t n)
{
	size_t o = 0;
	int len, i;
	if (!n) return;
	while (*in && o + 1 < n) {
		const char *put;
		size_t k;
		i = in[0] == ':' ? Emoji_At(in, &len) : -1;
		if (i < 0) len = 1;   // (a byte as it is)
		// a Unicode one's :code: as its glyph; a face's :code: whole, as typed
		// (its closing ':' never opens another)
		put = i >= 0 && i < QWL_EMOJI_FACES ? qwl_emoji[i].glyph : in;
		k = put == in ? (size_t)len : strlen(put);
		if (o + k >= n) break;   // (a glyph or code that doesn't fit whole: none of it)
		memcpy(out + o, put, k);
		o += k;
		in += len;
	}
	out[o] = '\0';
}

// ---------------------------------------------------------------------------
// a paragraph with them in

typedef struct {
	qwl_text_t t;
	float x0, x, y, max_w, line_h, em;
	int   lines;
	qbool draw;
	char  run[QWL_COMMENT_TEXT];   // the text since the last emoji or break, waiting to be drawn
	int   run_n;
	float run_x;
} em_pen_t;

// A character's width (n: its bytes, Em_CharLen's).
static float Em_Width(const em_pen_t *p, const char *s, int n)
{
	char buf[EM_CHAR_MAX + 1];
	n = min(n, EM_CHAR_MAX);
	memcpy(buf, s, n);
	buf[n] = '\0';
	return UI_TextWidth(p->t, buf);
}

static void Em_Flush(em_pen_t *p)
{
	if (p->run_n && p->draw) {
		p->run[p->run_n] = '\0';
		UI_TextAt(p->run_x, p->y, p->t, p->run);
	}
	p->run_n = 0;
	p->run_x = p->x;
}

static void Em_Break(em_pen_t *p)
{
	Em_Flush(p);
	p->x = p->run_x = p->x0;
	p->y += p->line_h;
	p->lines++;
}

// w more after the pen overflows the line (one that has something: what's
// first on a line stays on it). Widths from the line's start, so drawn at
// any x0 it breaks where it was measured at 0.
static qbool Em_Over(const em_pen_t *p, float w)
{
	return p->x > p->x0 && (p->x - p->x0) + w > p->max_w;
}

// One piece (a character, or an emoji: em), w wide, after the pen: on the
// next line when it doesn't fit on this one.
static void Em_Piece(em_pen_t *p, const char *s, int n, float w, int em)
{
	if (Em_Over(p, w)) Em_Break(p);
	if (em >= 0) {
		float d = p->line_h * EM_SIZE;
		Em_Flush(p);
		if (p->draw) UI_Pic(Rect(p->x + p->em * EM_GAP, p->y + UI_CapHeight(p->t) / 2 - d / 2, d, d), Emoji_Pic(em), 1.0f);
		p->x += w;
		p->run_x = p->x;
		return;
	}
	if (p->run_n + n < (int)sizeof(p->run)) {
		memcpy(p->run + p->run_n, s, n);
		p->run_n += n;
	}
	p->x += w;
}

// A UTF-8 character's bytes at s (a broken one: 1).
static int Em_CharLen(const char *s)
{
	unsigned char c = (unsigned char)s[0];
	int n = c >= 0xF0 ? EM_CHAR_MAX : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1, i;
	for (i = 1; i < n; i++) if (((unsigned char)s[i] & 0xC0) != 0x80) return 1;
	return n;
}

// A word (no blanks) at s, n bytes: measured, then drawn (onto the next
// line first when it doesn't fit on this one; past a whole line, cut where
// it fills one).
static void Em_Word(em_pen_t *p, const char *s, int n)
{
	float w = 0, ew = p->em * (1 + 2 * EM_GAP);
	int i, len, em;
	for (i = 0; i < n; i += len) {
		em = Emoji_At(s + i, &len);
		if (em >= 0 && i + len <= n) w += ew;
		else w += Em_Width(p, s + i, len = Em_CharLen(s + i));
	}
	if (Em_Over(p, w)) Em_Break(p);
	for (i = 0; i < n; i += len) {
		em = Emoji_At(s + i, &len);
		if (em >= 0 && i + len <= n) Em_Piece(p, s + i, len, ew, em);
		else {
			len = Em_CharLen(s + i);
			Em_Piece(p, s + i, len, Em_Width(p, s + i, len), -1);
		}
	}
}

#define EM_BLANKS " \t\r\n"   // what ends a word
#define EM_BREAKS_MAX 2         // newlines in a row that break the line (one blank line between words, however many are sent)

// The paragraph laid out from (x, y), drawn or only measured: its height.
// A '\n' breaks the line (EM_BREAKS_MAX in a row at most), a '\t' is a
// space, a '\r' nothing; a space that doesn't fit ends the line and goes
// (the next starts at its word). Main thread (p: scratch, static for its
// run's size, a comment's).
static float Em_Paragraph(float x, float y, const qwl_emtext_t *k, const char *s, qbool draw)
{
	static em_pen_t p;
	float space = UI_TextWidth(k->t, " ");
	int n, breaks = 0;   // newlines since the last word
	memset(&p, 0, offsetof(em_pen_t, run));
	p.t = k->t;
	p.x0 = x;
	p.x = p.run_x = x + k->first;
	p.y = y;
	p.max_w = k->max_w;
	p.line_h = k->line_h;
	p.em = k->line_h * EM_SIZE;
	p.lines = 1;
	p.draw = draw;
	p.run_n = 0;
	while (*s) {
		if (*s == '\n') { if (++breaks <= EM_BREAKS_MAX) Em_Break(&p); }
		else if ((*s == ' ' || *s == '\t') && Em_Over(&p, space)) Em_Break(&p);
		else if ((*s == ' ' || *s == '\t') && p.x > p.x0) Em_Piece(&p, " ", 1, space, -1);
		if (strchr(EM_BLANKS, *s)) {
			s++;
			continue;
		}
		n = (int)strcspn(s, EM_BLANKS);
		Em_Word(&p, s, n);
		breaks = 0;
		s += n;
	}
	Em_Flush(&p);
	return p.lines * k->line_h;
}

float Emoji_Paragraph(float x, float y, const qwl_emtext_t *k, const char *s)
{
	return Em_Paragraph(x, y, k, s, true);
}

float Emoji_ParagraphHeight(const qwl_emtext_t *k, const char *s)
{
	return Em_Paragraph(0, 0, k, s, false);
}

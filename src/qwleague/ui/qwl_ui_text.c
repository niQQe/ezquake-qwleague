/*
QWLeague UI framework: text — the two baked fonts (qwl_font.h) and FreeType
glyphs (qwl_text.c), measured, wrapped and placed exactly. See qwl_ui.c.
*/

#include "quakedef.h"
#include "r_texture.h"
#include "common_draw.h"
#include "qwl_ui.h"
#include "qwl_ui_internal.h"
#include "qwl_host.h"
#include "qwl_font.h"
#include "qwl_text.h"
#include "r_draw.h"
#include <ctype.h>

// The UI's two fonts, each baked at five sizes (tools/qwl_charset.py) and
// loaded into charset slots of their own — a player's gl_consolefont (their
// config) can't touch the UI's text, and the UI never changes theirs. Text
// is drawn from the smallest size at least as big as it is on screen: small
// text from small, FreeType-hinted letters instead of the 64px set shrunk.
#define QWL_FONT_SIZES 5
static const int font_cells[QWL_FONT_SIZES] = { 64, 48, 32, 24, 16 };
static const int font_slots[2][QWL_FONT_SIZES] = {
	{ 0xE2, 0xE3, 0xE4, 0xE5, 0xE6 },                   // F_BODY
	{ QWL_DISPLAY_CHARSET, 0xE7, 0xE8, 0xE9, 0xEA },    // F_DISPLAY
};

static qbool FontLoaded(int f, int i)
{
	return R_TextureReferenceIsValid(char_textures[font_slots[f][i]].master);
}

// Loads (lazily; a vid_restart drops them) and returns the slot to draw
// with, or -1 when no size of this font is available.
static int FontSlot(qwl_font_t font, float cell_px)
{
	static double last_try[2][QWL_FONT_SIZES];
	int f = font == F_DISPLAY ? 1 : 0, want = 0, i;
	for (i = 0; i < QWL_FONT_SIZES; i++) {
		if (font_cells[i] >= cell_px * 0.97f) want = i;      // cells shrink along the list
	}
	if (!FontLoaded(f, want) && (last_try[f][want] == 0 || curtime - last_try[f][want] > 2.0)) {
		const char *base = f ? "qwleague-display" : (qwl_font.string[0] ? qwl_font.string : "qwleague");
		last_try[f][want] = curtime;
		R_LoadCharsetImage(font_cells[want] == 64 ? va("textures/charsets/%s", base) : va("textures/charsets/%s-%d", base, font_cells[want]),
		                   va("pic:charset-qwl-%d-%d", f, font_cells[want]),
		                   TEX_ALPHA | TEX_NOCOMPRESS | TEX_NOSCALE | TEX_NO_TEXTUREMODE | TEX_MIPMAP, &char_textures[font_slots[f][want]]);
	}
	if (FontLoaded(f, want)) return font_slots[f][want];
	for (i = 0; i < QWL_FONT_SIZES; i++) {                  // meanwhile, any size that is in
		if (FontLoaded(f, i)) return font_slots[f][i];
	}
	return -1;
}

qwl_text_t TS(qwl_font_t f, float px, float track, color_t c)
{
	qwl_text_t t;
	t.font = f; t.px = px; t.track = track; t.color = c; t.upper = false;
	return t;
}
qwl_text_t TBody(float px, color_t c)  { return TS(F_BODY, px, 0, c); }
qwl_text_t TLabel(float px, color_t c) { qwl_text_t t = TS(F_DISPLAY, px, 0.3f, c); t.upper = true; return t; }
qwl_text_t THead(float px, color_t c)  { qwl_text_t t = TS(F_DISPLAY, px, 0.03f, c); t.upper = true; return t; }
qwl_text_t TName(float px, color_t c)  { return TS(F_DISPLAY, px, 0.03f, c); }

// Text is never set smaller than this many real pixels per em: sizes are in
// canvas units, tuned at 4K, and an 8-unit label at 1080p would be a 9px font
// with 6px capitals. Measuring and drawing both go through Px(), so layout
// widths follow and nothing overlaps.
#define QWL_MIN_TEXT_PX 11.0f
static float Px(qwl_text_t t) { return max(t.px, QWL_MIN_TEXT_PX / qwl_ui.s); }

static float CapTop(qwl_text_t t)   { return (t.font == F_DISPLAY ? QWL_DISPLAY_CAP_TOP : QWL_FONT_CAP_TOP) * Px(t); }
static float Baseline(qwl_text_t t) { return (t.font == F_DISPLAY ? QWL_DISPLAY_BASELINE : QWL_FONT_BASELINE) * Px(t); }
float UI_CapHeight(qwl_text_t t)    { return Baseline(t) - CapTop(t); }

// Latin Extended-A (U+0100-U+017F: Polish, Czech, Turkish, the Baltic and
// Nordic letters ...) as its base letters, one each.
static const char latin_ext_a[] =
	"AaAaAaCcCcCcCcDd" "DdEeEeEeEeEeGgGg" "GgGgHhHhIiIiIiIi" "IiIiJjKkkLlLlLlL"
	"lLlNnNnNnnNnOoOo" "OoOoRrRrRrSsSsSs" "SsTtTtTtUuUuUuUu" "UuUuWwYyYZzZzZzs";
typedef char latin_ext_a_fits[sizeof(latin_ext_a) == 0x80 + 1 ? 1 : -1];

// Cyrillic's А-я (U+0410-U+044F) spelt in Latin letters (Ъ and Ь: none).
static const char *const cyrillic[0x40] = {
	"A", "B", "V", "G", "D", "E", "Zh", "Z", "I", "Y", "K", "L", "M", "N", "O", "P",
	"R", "S", "T", "U", "F", "Kh", "Ts", "Ch", "Sh", "Shch", "", "Y", "", "E", "Yu", "Ya",
	"a", "b", "v", "g", "d", "e", "zh", "z", "i", "y", "k", "l", "m", "n", "o", "p",
	"r", "s", "t", "u", "f", "kh", "ts", "ch", "sh", "shch", "", "y", "", "e", "yu", "ya"
};

// Code point c's ASCII stand-in: typographic characters' (ellipsis, quotes,
// dashes; a dot or bullet between words a dash), a Latin letter's without its accent, a Cyrillic one spelt out;
// "?" for anything else.
static const char *PlainOf(unsigned c)
{
	static char one[2];   // (main thread: Plain's)
	if (c == 0x2026) return "...";
	if (c == 0x2018 || c == 0x2019 || c == 0x00B4) return "'";
	if (c == 0x201C || c == 0x201D) return "\"";
	if (c == 0x2013 || c == 0x2014 || c == 0x2212 || c == 0x00B7 || c == 0x2022) return "-";
	if (c == 0x00A0) return " ";
	if (c == 0x00DF) return "ss";
	if (c == 0x0401) return "Yo";
	if (c == 0x0451) return "yo";
	if (c >= 0x0410 && c <= 0x044F) return cyrillic[c - 0x0410];
	one[0] = c >= 0xC0 && c <= 0xFF ? "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty"[c - 0xC0]
	       : c >= 0x100 && c <= 0x17F ? latin_ext_a[c - 0x100] : '?';
	return one;
}

// The web's text is UTF-8; our fonts are ASCII. Every character gets its
// ASCII stand-in (PlainOf), so a tagline reads "tourn..." rather than
// "tourn???" and Łukasz reads Lukasz. A ring of four: main thread.
static const char *Plain(const char *str)
{
	// cppcheck-suppress constVariable ; written through o
	static char buf[4][512];
	static int slot;
	const unsigned char *s = (const unsigned char *)str;
	char *o;
	int n = 0;
	for (; *s; s++) if (*s >= 128) break;
	if (!*s) return str;                                    // ASCII already: the common case
	o = buf[slot = (slot + 1) & 3];
	s = (const unsigned char *)str;
	while (*s && n < 508) {
		unsigned c = *s;
		if (c < 128) { o[n++] = (char)c; s++; continue; }
		if ((c & 0xE0) == 0xC0 && (s[1] & 0xC0) == 0x80) { c = ((c & 0x1F) << 6) | (s[1] & 0x3F); s += 2; }
		else if ((c & 0xF0) == 0xE0 && (s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80) { c = ((c & 0x0F) << 12) | ((s[1] & 0x3F) << 6) | (s[2] & 0x3F); s += 3; }
		else { s++; while ((*s & 0xC0) == 0x80) s++; o[n++] = '?'; continue; }
		n += (int)strlcpy(o + n, PlainOf(c), sizeof(buf[0]) - n);   // (4 bytes at most, n under 508: it fits whole)
	}
	o[n] = '\0';
	return o;
}

const char *UI_Upper(const char *str)
{
	// cppcheck-suppress constVariable ; written through out
	static char buf[16][256];   // rotating: a result stays good for the next 15 calls
	static int slot;
	char *out = buf[slot = (slot + 1) & 15];
	int i;
	for (i = 0; i < 255 && str[i]; i++) out[i] = (char)toupper((unsigned char)str[i]);
	out[i] = '\0';
	return out;
}

static float Advance(qwl_text_t t, unsigned char ch)
{
	if (ch < 32 || ch > 126) ch = '?';
	return (t.font == F_DISPLAY ? qwl_display_adv : qwl_font_adv)[ch - 32] * Px(t) + t.track * Px(t);
}

float UI_TextWidth(qwl_text_t t, const char *str)
{
	float w = 0;
	str = Plain(str);
	if (t.upper) str = UI_Upper(str);
	for (; *str; str++) w += Advance(t, (unsigned char)*str);
	return w > 0 ? w - t.track * Px(t) : 0;
}

// A FreeType glyph (the borrowed rung's bitmap, gs its scale to this size)
// with its top left at (gx, gy) in pixels, in white (its colour's), trimmed to
// the clip rather than dropped; wholly outside it, nothing.
static void DrawGlyph(const qwl_glyph_t *g, float gx, float gy, float gs, byte *white)
{
	float gw = g->w * gs, gh = g->h * gs, l = gx, tp = gy, r = gx + gw, b = gy + gh, s0 = g->s, t0 = g->t, sw = g->sw, th = g->th;
	if (g->w <= 0) return;
	if (qwlui_clip_on) {
		l = max(l, qwlui_clip_x0);
		tp = max(tp, qwlui_clip_y0);
		r = min(r, qwlui_clip_x1);
		b = min(b, qwlui_clip_y1);
		if (r <= l || b <= tp) return;
		s0 = g->s + g->sw * (l - gx) / gw;
		sw = g->sw * (r - l) / gw;
		t0 = g->t + g->th * (tp - gy) / gh;
		th = g->th * (b - tp) / gh;
	}
	R_DrawImage(l, tp, r - l, b - tp, s0, t0, sw, th, white, false, g->tex, false, false);
}

// Raw draw with the charset cell's top at y. Text is rasterised at its exact
// pixel size (qwl_text.c, FreeType) and every glyph placed 1:1 on whole pixels
// from the font's own baseline and bearings — the way a browser draws text.
// The baked charsets are the fallback when FreeType / the font files aren't
// there.
static void DrawCells(float x, float y, qwl_text_t t, const char *str)
{
	clrinfo_t clr;
	float cell = Px(t) * QWL_FONT_CELL / QWL_FONT_EM;
	float scale = cell * qwl_ui.s / 8.0f;      // the engine draws a cell as 8 * scale
	float pad = QWL_FONT_PAD / QWL_FONT_CELL * cell;
	char one[2] = { 0, 0 };
	wchar wone[2] = { 0, 0 };
	int slot = -2, font = t.font == F_DISPLAY ? 1 : 0, em_px = (int)floor(Px(t) * qwl_ui.s + 0.5f);
	byte rgba[4], white[4];
	float old_alpha, py, base_px, gs;
	int rung_px;

	// a line wholly off the screen (or the clip) costs nothing
	if (SY(y + cell) <= 0 || SY(y) >= qwl_ui.px_h || (qwlui_clip_on && (SY(y + cell) <= qwlui_clip_y0 || SY(y) >= qwlui_clip_y1))) {
		return;
	}

	// The engine's text drawers replace a colour's alpha with their own (1.0),
	// but every 2D quad is multiplied by the global "overall alpha" — so text
	// opacity goes through that, restored after this string.
	COLOR_TO_RGBA(QWLUI_Comp(t.color), rgba);
	if (rgba[3] < 3) {
		return;
	}
	old_alpha = Draw_MultiplyOverallAlpha(rgba[3] / 255.0f);
	str = Plain(str);
	white[0] = rgba[0]; white[1] = rgba[1]; white[2] = rgba[2]; white[3] = 255;
	clr.c = t.color;
	clr.i = 0;
	py = (float)floor(SY(y) + 0.5f);              // whole pixels: no texel straddling, no blur
	base_px = (float)floor(SY(y + Baseline(t)) + 0.5f);
	// Large text borrows the glyphs of the next size up a 10% ladder and draws
	// its glyphs scaled down to fit: a size that animates (a score shrinking
	// into a bar) would otherwise rasterise new glyphs nearly every frame,
	// and every headline shares the few rungs. Down, never up: it stays sharp.
	// Text up to 40px keeps its own exact size.
	rung_px = em_px;
	if (em_px > 40) {
		float rung = 40;
		while (rung < em_px) rung *= 1.1f;
		rung_px = (int)ceil(rung);
	}
	gs = (float)em_px / rung_px;
	for (; *str; str++) {
		unsigned char ch = (unsigned char)*str;
		qwl_glyph_t g;
		if (ch < 32 || ch > 126) ch = '?';
		if (ch != ' ' && QWL_Text_Glyph(font, rung_px, ch, &g)) {
			DrawGlyph(&g, (float)floor(SX(x) + 0.5f) + g.left * gs, base_px - g.top * gs, gs, white);
		}
		else if (ch != ' ' && !(qwlui_clip_on && (SY(y) < qwlui_clip_y0 || SY(y + cell) > qwlui_clip_y1 || SX(x) < qwlui_clip_x0 || SX(x) > qwlui_clip_x1))) {
			float px = (float)floor(SX(x - pad) + 0.5f);
			if (slot == -2) slot = FontSlot(t.font, cell * qwl_ui.s);
			if (slot >= 0) {
				wone[0] = (wchar)((slot << 8) | ch);
				Draw_ConsoleString(px, py, wone, &clr, 1, 0, scale, false);
			}
			else {
				one[0] = (char)ch;
				Draw_SColoredAlphaString(px, py, one, &clr, 1, 0, scale, 1.0f, false);
			}
		}
		x += Advance(t, ch);
	}
	Draw_SetOverallAlpha(old_alpha);
}

float UI_QuakeText(float x, float y, float h, float max_w, const char *bytes)
{
	float scale = h * qwl_ui.s / 8, w = 0;   // the engine's cell: 8 * scale pixels
	for (; *bytes && w + h <= max_w + 0.01f; bytes++, w += h) {
		float px = (float)floor(SX(x + w) + 0.5f), py = (float)floor(SY(y) + 0.5f);
		if (qwlui_clip_on && (px + 8 * scale <= qwlui_clip_x0 || px >= qwlui_clip_x1 || py + 8 * scale <= qwlui_clip_y0 || py >= qwlui_clip_y1)) continue;
		Draw_SCharacter(px, py, (unsigned char)*bytes, scale);   // slot 0: the player's charset
	}
	return w;
}

float UI_TextAt(float x, float y, qwl_text_t t, const char *str)
{
	if (t.upper) { str = UI_Upper(str); t.upper = false; }   // (once: the width below takes it as it is)
	DrawCells(x, y - CapTop(t), t, str);
	return UI_TextWidth(t, str);
}

void UI_TextBox(qwl_rect_t r, qwl_text_t t, qwl_halign_t ha, qwl_valign_t va, const char *str)
{
	float w, x, cap_y;
	if (t.upper) { str = UI_Upper(str); t.upper = false; }
	w = UI_TextWidth(t, str);
	x = ha == HA_CENTER ? r.x + (r.w - w) / 2 : ha == HA_RIGHT ? r.x + r.w - w : r.x;
	cap_y = va == VA_MIDDLE ? r.y + (r.h - UI_CapHeight(t)) / 2
	      : va == VA_BOTTOM ? r.y + r.h - UI_CapHeight(t)
	      : r.y;
	DrawCells(x, cap_y - CapTop(t), t, str);
}

// Whether the first n characters of buf, "..." after them, fit max_w (buf
// cut there, the "..." left on when they do).
static qbool FitsCut(qwl_text_t t, char *buf, size_t size, int n, float max_w)
{
	buf[n] = '\0';
	strlcpy(buf + n, "...", size - n);
	return UI_TextWidth(t, buf) <= max_w;
}

// The longest start of it that fits with "..." after it (the width only
// grows with it: found by halves, a few measures rather than one a
// character); none does: its first character alone.
void UI_TextFit(float x, float y, qwl_text_t t, float max_w, const char *str)
{
	char buf[256];
	int lo = 0, hi, mid;
	if (t.upper) { str = UI_Upper(str); t.upper = false; }
	if (UI_TextWidth(t, str) <= max_w) {
		UI_TextAt(x, y, t, str);
		return;
	}
	strlcpy(buf, str, sizeof(buf) - 3);   // (room for the "..." after any start of it)
	hi = (int)strlen(buf) - 1;            // the longest start to try: a character short
	while (lo < hi) {                     // lo: the longest known to fit (0: none yet)
		mid = (lo + hi + 1) / 2;
		strlcpy(buf, str, sizeof(buf) - 3);
		if (FitsCut(t, buf, sizeof(buf), mid, max_w)) lo = mid;
		else hi = mid - 1;
	}
	strlcpy(buf, str, sizeof(buf) - 3);
	if (lo >= 1) FitsCut(t, buf, sizeof(buf), lo, max_w);
	else buf[1] = '\0';
	UI_TextAt(x, y, t, buf);
}

// One of a paragraph's lines, at (x, y) across max_w: left-aligned, or centred
// in a row line_h tall.
static void ParagraphLine(float x, float y, qwl_text_t t, float max_w, float line_h, qbool centred, const char *line)
{
	if (centred) UI_TextBox(Rect(x, y, max_w, line_h), t, HA_CENTER, VA_MIDDLE, line);
	else UI_TextAt(x, y, t, line);
}

#define UTF8_MORE(c) (((unsigned char)(c) & 0xC0) == 0x80)   // a character's continuing byte

// How much of `word` (wl bytes, UTF-8) fits max_w: all of it, else the
// longest head that does, cut between characters, one character at least.
// word is cut and mended while it's measured.
static int WordFits(qwl_text_t t, char *word, int wl, float max_w)
{
	int lo = 1, hi = wl - 1, cut;
	if (UI_TextWidth(t, word) <= max_w) return wl;
	while (lo < hi) {   // the longest head that fits, by bytes...
		int mid = (lo + hi + 1) / 2;
		char keep = word[mid];
		word[mid] = '\0';
		if (UI_TextWidth(t, word) <= max_w) lo = mid;
		else hi = mid - 1;
		word[mid] = keep;
	}
	for (cut = lo; cut > 0 && UTF8_MORE(word[cut]); cut--) {}   // ...not inside a character
	if (!cut) for (cut = 1; cut < wl && UTF8_MORE(word[cut]); cut++) {}
	return cut;
}

// Word-wrapped text from (x, y) across max_w, drawn when `draw` (else only
// measured): each line left-aligned or centred; at most `lines` of them (0:
// all), the last ending in "..." when the text goes on. A word wider than a
// line (a link) is broken where it reaches the edge. Returns its height.
static float Paragraph(float x, float y, qwl_text_t t, float max_w, float line_h, const char *str, qbool centred, int lines, qbool draw)
{
	char line[512], word[128], test[512];
	float y0 = y;
	int n = 0;
	const char *p = str;
	line[0] = '\0';
	while (*p) {
		int wl = 0, fit;
		while (*p == ' ') p++;
		while (*p && *p != ' ' && wl < (int)sizeof(word) - 1) word[wl++] = *p++;
		word[wl] = '\0';
		if (!wl) break;
		fit = WordFits(t, word, wl, max_w);
		p -= wl - fit;   // (too wide for a line alone: its head here, the rest the next word)
		word[fit] = '\0';
		if (!line[0]) { strlcpy(line, word, sizeof(line)); continue; }
		snprintf(test, sizeof(test), "%s %s", line, word);
		if (UI_TextWidth(t, test) <= max_w) { strlcpy(line, test, sizeof(line)); continue; }
		if (lines && n == lines - 1) {   // the last there's room for, and more to come: cut, "..." and all inside max_w
			int k = (int)strlen(line);
			strlcat(line, "...", sizeof(line));
			while (k > 1 && UI_TextWidth(t, line) > max_w) {
				line[--k] = '\0';
				strlcat(line, "...", sizeof(line));
			}
			break;
		}
		if (draw) ParagraphLine(x, y, t, max_w, line_h, centred, line);
		y += line_h;
		n++;
		strlcpy(line, word, sizeof(line));
	}
	if (line[0]) {
		if (draw) ParagraphLine(x, y, t, max_w, line_h, centred, line);
		y += line_h;
	}
	return y - y0;
}

float UI_Paragraph(float x, float y, qwl_text_t t, float max_w, float line_h, const char *str)
{
	return Paragraph(x, y, t, max_w, line_h, str, false, 0, true);
}

float UI_ParagraphHeight(qwl_text_t t, float max_w, float line_h, const char *str)
{
	return Paragraph(0, 0, t, max_w, line_h, str, false, 0, false);
}

float UI_ParagraphCentred(float cx, float y, qwl_text_t t, float max_w, float line_h, int lines, const char *str)
{
	return Paragraph(cx - max_w / 2, y, t, max_w, line_h, str, true, lines, true);
}

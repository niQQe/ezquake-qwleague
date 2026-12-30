/*
QWLeague UI framework: components every page draws the same way — buttons,
the profile card, rounded and slanted pictures, chevrons, badges, portraits,
the play disc, the QWLR chip. See qwl_ui.c.
*/

#include "quakedef.h"
#include "r_texture.h"
#include "common_draw.h"
#include "qwl_ui.h"
#include "qwl_ui_internal.h"
#include "qwl_host.h"
#include "qwl_stream.h"
#include "qwl_catalog.h"

/*
Buttons are flat and borderless: a solid fill, drawn as a nine-slice so it
stays sharp at any size. No gradients, no gloss, no outline. Primary: accent
fill; hover brightens it and adds a soft halo. Muted: a dark fill that lifts
a tone on hover, label turning white. Danger: a deep red fill, white label,
lighter on hover (it reads on a lit box, where muted's dark fill doesn't).
`glow` > 0 adds a halo regardless of hover (searching / ready pulses).
*/
qbool UI_Button(int id, qwl_rect_t r, qwl_button_t kind, const char *label, float glow)
{
	qbool hot = (qwl_ui.hover == id);
	float rad = min(10.0f, r.h * 0.22f);
	qwl_text_t t = TLabel(r.h * 0.32f, kind == BTN_MUTED ? COL_FG : COL_WHITE);
	t.track = 0.2f;
	UI_GrowBegin(id, r);   // under the pointer all of it grows a little
	if (kind == BTN_PRIMARY) {
		float g = (hot ? 0.22f : 0.0f) + (glow > 0.35f ? (glow - 0.35f) : 0.0f);
		if (g > 0) {
			UI_Pic(Rect(r.x + r.w / 2 - r.w * 0.8f, r.y + r.h / 2 - r.w * 0.36f, r.w * 1.6f, r.w * 0.72f), "glow-accent", g);
		}
		UI_NineSlice(r, rad, hot ? "rr-accent-hot" : "rr-accent", 1.0f);
	}
	else if (kind == BTN_DANGER) UI_NineSliceTint(r, rad, "rr-white", QWL_RGB(hot ? QWL_HEX_DANGER_HOT : QWL_HEX_DANGER, 255), 1.0f);
	else {
		UI_NineSlice(r, rad, hot ? "rr-button-dark-hot" : "rr-button-dark", 1.0f);
		if (hot) t.color = COL_WHITE;
	}
	UI_TextBox(r, t, HA_CENTER, VA_MIDDLE, label);
	UI_Region(id, r);
	UI_GrowEnd();
	return hot;
}

// A button that can't be pressed yet: solid (a muted one's fill), its label
// faint, no region and no growing under the pointer.
void UI_ButtonOff(qwl_rect_t r, const char *label)
{
	qwl_text_t t = TLabel(r.h * 0.32f, COL_FG_FAINT);
	t.track = 0.2f;
	UI_NineSlice(r, min(10.0f, r.h * 0.22f), "rr-button-dark", 1.0f);
	UI_TextBox(r, t, HA_CENTER, VA_MIDDLE, label);
}

// ---------------------------------------------------------------------------
// components

// A card's cover: the still, and the living cover (anim-cover-<id>) streamed
// over it once its first frame is in. NULL: the default cover-2.
static void Card_Cover(qwl_rect_t r, const char *cover)
{
	const char *cv = cover && cover[0] ? cover : "cover-2";
	UI_Pic(r, va("covers/%s", cv), 1.0f);
	UI_Stream(r, va("cover-%s", cv), 1.0f);
}

// The box a frame's picture fills round the portrait pr: its ring's inner edge
// on the portrait's (each ring sits at its own `inner` of its picture).
#define FRAME_INNER 0.6f   // the web's, for a frame the catalog doesn't have
static qwl_rect_t Frame_Box(qwl_rect_t pr, const char *frame)
{
	float inner = FRAME_INNER;
	int i;
	for (i = 0; i < QWL_CATALOG_COUNT; i++) {
		if (qwl_catalog[i].kind != QWL_KIND_FRAME || strcmp(qwl_catalog[i].id, frame)) continue;
		if (qwl_catalog[i].inner > 0) inner = (float)qwl_catalog[i].inner;
		break;
	}
	return RCentered(pr, pr.w / inner, pr.h / inner);
}

// A frame round the portrait pr: animated when streamed, else its still.
// False: none baked.
static qbool Card_Frame(qwl_rect_t pr, const char *frame)
{
	qwl_rect_t fr;
	if (!frame || strncmp(frame, "frame-", 6)) return false;
	fr = Frame_Box(pr, frame);
	if (UI_Stream(fr, frame, 1.0f)) return true;
	if (!UI_PicExists(va("frames/%s", frame))) return false;   // not streamed (or still decoding): its still
	UI_Pic(fr, va("frames/%s", frame), 1.0f);
	return true;
}

void UI_ProfileCard(qwl_rect_t r, const qwl_card_t *c)
{
	float k = r.w / 270.0f;                                         // designed at 270 wide
	qbool named = c->name && c->name[0];
	// the portrait over the name; with no name (a card shown small, its name
	// said beside it) larger and centred
	float cx = r.x + r.w / 2, av = r.w * (named ? 0.42f : 0.6f), ay = named ? r.y + r.h * 0.43f - av / 2 : r.y + (r.h - av) / 2;
	qwl_rect_t pr = Rect(cx - av / 2, ay, av, av);
	qbool framed = false;

	float rad = r.w * 16 / 300;                                     // the covers' baked corner
	UI_NineSlice(r, rad, "rr-surface-grad", 1.0f);                  // under the art while it loads
	Card_Cover(r, c->cover);
	UI_NineSlice(r, rad, "rim-dim", 0.35f);                         // the card's faint edge

	// the portrait, its frame over it (none: the avatar as it is, no ring)
	UI_Avatar(pr, c->avatar, 1.0f);
	framed = Card_Frame(pr, c->frame);
	if (c->online) UI_Circle(cx + av * 0.36f, ay + av * 0.86f, 6 * k, COL_WIN);

	if (named) UI_TextBox(Rect(r.x, ay + av + (framed ? 40 : 22) * k, r.w, 0), TS(F_DISPLAY, 34 * k, 0.01f, COL_WHITE), HA_CENTER, VA_TOP, c->name);
}

// A keycap h tall: its label and caption sized to it (KC_KEY_PX and
// KC_CAP_PX at KC_H, the replay's), its key at least as wide as tall, its
// label KC_PAD (of h) in either side, the caption KC_GAP (of h) after it.
#define KC_H       20.0f
#define KC_KEY_PX  8.0f
#define KC_CAP_PX  7.5f
#define KC_PAD     0.3f
#define KC_GAP     0.35f
#define KC_R       0.25f   // (its corners, of h; its side under it KC_SIDE of h)
#define KC_SIDE    0.1f
static void Kc_Styles(float h, qwl_text_t *kt, qwl_text_t *ct)
{
	*kt = TLabel(KC_KEY_PX * h / KC_H, COL_WHITE);
	*ct = TLabel(KC_CAP_PX * h / KC_H, COL_FG_DIM);
	kt->track = 0.1f;
	ct->track = 0.25f;
}

static float Kc_KeyW(float h, qwl_text_t kt, const char *key)
{
	float w = UI_TextWidth(kt, key) + 2 * KC_PAD * h;
	return max(h, w);
}

float UI_KeycapWidth(float h, const char *key, const char *caption)
{
	qwl_text_t kt, ct;
	Kc_Styles(h, &kt, &ct);
	return Kc_KeyW(h, kt, key) + (caption ? KC_GAP * h + UI_TextWidth(ct, caption) : 0);
}

float UI_Keycap(float x, float cy, float h, const char *key, const char *caption)
{
	qwl_text_t kt, ct;
	float kw, cw = 0;
	qwl_rect_t k;
	Kc_Styles(h, &kt, &ct);
	kw = Kc_KeyW(h, kt, key);
	k = Rect(x, cy - h / 2, kw, h);
	UI_NineSliceTint(ROffset(k, 0, KC_SIDE * h), KC_R * h, "rr-white", QWL_RGB(QWL_HEX_SHADE, 255), 0.9f);   // the key's side
	UI_NineSliceTint(k, KC_R * h, "rr-white", COL_BORDER, 1.0f);
	UI_NineSliceTint(k, KC_R * h, "rim-white", COL_WHITE, 0.16f);
	UI_TextBox(k, kt, HA_CENTER, VA_MIDDLE, key);
	if (caption) cw = UI_TextAt(x + kw + KC_GAP * h, cy - UI_CapHeight(ct) / 2, ct, caption);
	return kw + (caption ? KC_GAP * h + cw : 0);
}

// Laid out as the web's card is, at its true 308 x 416: a 128 portrait over
// the (invisible) name, the pair centred in the card above its 24 foot, so
// the portrait's centre sits 170 down. Unframed, the portrait cuts itself out
// of the art with a 2 pale edge, then 3 more of the page's own black.
void UI_CardThumb(qwl_rect_t r, const char *cover, const char *frame, const char *avatar)
{
	float k = r.w / 308.0f, rad = r.w * 16 / 300, av = 128 * k;
	float cx = r.x + r.w / 2, cy = r.y + 170 * k;
	qwl_rect_t pr = Rect(cx - av / 2, cy - av / 2, av, av);
	qbool framed = frame && !strncmp(frame, "frame-", 6);

	UI_Drop(r, 22 * k, 0.7f);                                       // cast downward, off the stage
	if (cover) {
		UI_NineSlice(r, rad, "rr-surface-grad", 1.0f);              // under the art while it loads
		Card_Cover(r, cover);
	}
	else UI_NineSliceTint(r, rad, "rr-white", COL_PLATE, 1.0f);
	// the scrim: the foot darkens, from a third of the way down
	UI_NineSlice(Rect(r.x + 1, r.y + r.h * 0.34f, r.w - 2, r.h * 0.66f - 1), rad, "rr-shade-bottom", 0.88f);

	if (!framed) {
		UI_Circle(cx, cy, av / 2 + 5 * k, COL_BG);
		UI_Circle(cx, cy, av / 2 + 2 * k, QWL_RGB(HEX_WHITE, 56));
	}
	if (avatar) UI_Avatar(pr, avatar, 1.0f);
	else {
		UI_Circle(cx, cy, av / 2, cover ? QWL_RGB(QWL_HEX_BG, 204) : COL_SURFACE);
		UI_PicTint(RCentered(pr, av / 2, av / 2), "icon-profile", COL_FG_FAINT, 0.7f);
	}
	if (framed) Card_Frame(pr, frame);
	UI_NineSlice(r, rad, "rim-dim", 0.35f);                         // the card's faint edge
}


// ---------------------------------------------------------------------------
// components shared by every page: chevrons, badges, points, portraits,
// the play disc, the QWLR chip. Sizes are canvas units (pages pass theirs).

// A picture of the given aspect (w / h) covering r, cropped to r with its
// corners rounded by `radius`. A clip can only cut square, so the rows
// where the corners curve are drawn as strips a screen pixel tall, each cut
// to the curve at its height; the rest is one piece. Nothing behind it has
// to be matched (as a corner mask would have to be).
void UI_PicRounded(qwl_rect_t r, const char *name, float aspect, float radius, float alpha)
{
	if (r.w <= 0 || r.h <= 0) return;
	UI_PicRoundedAt(r, r.w / r.h > aspect ? Rect(r.x, r.y + (r.h - r.w / aspect) / 2, r.w, r.w / aspect)
	                                      : Rect(r.x + (r.w - r.h * aspect) / 2, r.y, r.h * aspect, r.h), name, radius, alpha);
}

// The same with the picture wherever `art` puts it (moving, growing), cut to
// r with its corners rounded; tint: its colour times that (NULL: as it is).
// The strips go through QWLUI_Strip: the picture found once, not a row.
static void PicRoundedAt(qwl_rect_t r, qwl_rect_t art, const char *name, const color_t *tint, float radius, float alpha)
{
	float px = 1.0f / qwl_ui.s, edge;   // a screen pixel, in canvas units
	int k, n, pass;
	if (r.w <= 0 || r.h <= 0) return;
	if (!QWLUI_StripsBegin(art, name, tint)) return;
	radius = min(radius, min(r.w, r.h) / 2);
	// the corners' rows, a screen pixel each, edge to edge with the middle: a row
	// drawn twice (a strip overlapping the next) would show as a line through a
	// faint picture
	n = (int)ceilf(radius / px);
	for (k = 0; k < n; k++) {
		float dy = radius - (k + 0.5f) * px, dx = radius - (float)sqrt(max(0.0f, radius * radius - dy * dy));
		for (pass = 0; pass < 2; pass++)   // the top row's strip, then the bottom's
			QWLUI_Strip(Rect(r.x + dx, pass ? r.y + r.h - (k + 1) * px : r.y + k * px, r.w - 2 * dx, px), alpha);
	}
	edge = n * px;
	QWLUI_Strip(Rect(r.x, r.y + edge, r.w, r.h - 2 * edge), alpha);
	QWLUI_StripsEnd();
}

void UI_PicRoundedAt(qwl_rect_t r, qwl_rect_t art, const char *name, float radius, float alpha)
{
	PicRoundedAt(r, art, name, NULL, radius, alpha);
}

void UI_PicRoundedTintAt(qwl_rect_t r, qwl_rect_t art, const char *name, color_t tint, float radius, float alpha)
{
	PicRoundedAt(r, art, name, &tint, radius, alpha);
}

// A picture of the given aspect covering r, cut to a slanted shape: its left
// and right edges each `sl` / `sr` further right at the top than at the foot
// (0: straight), its left corners rounded by `rl` (a straight left edge's). A
// clip can only cut square, so it's drawn as strips a screen pixel tall, each
// cut to the edges at its height (QWLUI_Strip: the picture found once).
void UI_PicSlanted(qwl_rect_t r, const char *name, float aspect, float sl, float sr, float rl, float alpha)
{
	qwl_rect_t art;
	float px = 1.0f / qwl_ui.s, y, span = r.w + max(sl, sr);
	if (r.w <= 0 || r.h <= 0) return;
	art = span / r.h > aspect ? Rect(r.x, r.y + (r.h - span / aspect) / 2, span, span / aspect)
	                          : Rect(r.x + (span - r.h * aspect) / 2, r.y, r.h * aspect, r.h);
	if (!QWLUI_StripsBegin(art, name, NULL)) return;
	for (y = 0; y < r.h; y += px) {
		float u = 1 - (y + px / 2) / r.h, x0 = r.x + sl * u, x1 = r.x + r.w + sr * u, cy = y + px / 2;
		float dy = cy < rl ? rl - cy : cy > r.h - rl ? cy - (r.h - rl) : 0;   // into a left corner's curve
		if (dy > 0) x0 += rl - (float)sqrt(max(0.0f, rl * rl - dy * dy));
		QWLUI_Strip(Rect(x0, r.y + y, x1 - x0, px + 0.01f), alpha);
	}
	QWLUI_StripsEnd();
}

// A round chevron button (dir -1 left, +1 right).
void UI_ChevronButton(int id, qwl_rect_t r, int dir)
{
	float k = UI_HoverK(id), cx = r.x + r.w / 2, cy = r.y + r.h / 2, rad = min(r.w, r.h) / 2;
	UI_Circle(cx, cy, rad, QWL_RGB(HEX_WHITE, (int)(10 + 24 * k)));
	UI_PicTint(Rect(cx - rad * 0.62f + dir * rad * 0.1f * k, cy - rad * 0.62f, rad * 1.24f, rad * 1.24f),
	           dir < 0 ? "icon-chevron-left" : "icon-chevron", k > 0.5f ? COL_ACCENT_HOT : COL_FG_2, 1.0f);
	UI_Region(id, r);
}

// A small caps badge on dark glass with a rim.
float UI_Badge(float x, float y, float h, const char *str, color_t fg, const char *rim)
{
	qwl_text_t t = TLabel(h * 0.45f, fg);
	float w;
	t.track = 0.2f;
	w = UI_TextWidth(t, str) + h * 0.8f;
	UI_NineSlice(Rect(x, y, w, h), h * 0.22f, "rr-ink", 0.7f);
	UI_NineSlice(Rect(x, y, w, h), h * 0.22f, rim, 0.8f);
	UI_TextBox(Rect(x, y, w, h), t, HA_CENTER, VA_MIDDLE, str);
	return w;
}

// A portrait: the avatar in its frame (streamed, else its still); no frame,
// the avatar alone (no ring round it).
void UI_Portrait(qwl_rect_t r, const char *avatar, const char *frame)
{
	UI_Avatar(r, avatar, 1.0f);
	Card_Frame(r, frame);
}

// The round accent play button, swelling with hover weight k.
void UI_PlayDisc(float cx, float cy, float r, float k, qbool busy)
{
	float s = r * (1 + 0.12f * k), a = busy ? 0.55f + 0.45f * (float)sin(UI_AnimTime() * 6) : 1.0f;
	UI_Pic(Rect(cx - s * 2.6f, cy - s * 1.6f, s * 5.2f, s * 3.2f), "glow-accent", 0.25f + 0.35f * k);
	UI_Circle(cx, cy, s, QWL_RGB(QWL_HEX_ACCENT, (int)(235 * a)));
	UI_Pic(Rect(cx - s * 0.36f, cy - s * 0.42f, s * 0.84f, s * 0.84f), "icon-play", 1.0f);
}

// The web's QWLR tiers (utils/qwlRating.ts).
color_t UI_QwlrColor(float r)
{
	return r >= 2 ? COL_GOLD_WEB : r >= 1.7f ? COL_WIN_BRIGHT
	     : r >= 1.3f ? COL_WIN_SOFT : r >= 0.9f ? COL_FG_2 : COL_LOSS;
}

const char *UI_QwlrTier(float r)
{
	return r >= 2 ? "EXCEPTIONAL" : r >= 1.7f ? "GREAT" : r >= 1.3f ? "GOOD" : r >= 0.9f ? "AVERAGE" : "POOR";
}

// LIVE on the accent, its dot breathing: from (x, y), h tall. Returns its width.
float UI_LiveBadge(float x, float y, float h)
{
	float pulse = 0.5f + 0.5f * (float)sin(UI_AnimTime() * 4.0);
	qwl_text_t t = TLabel(h * 0.48f, COL_WHITE);
	qwl_rect_t b;
	t.track = 0.25f;
	b = Rect(x, y, UI_TextWidth(t, "LIVE") + h * 1.45f, h);
	UI_NineSlice(b, h * 0.25f, "rr-accent", 1.0f);
	UI_Circle(b.x + h * 0.5f, y + h / 2, h * 0.16f, QWL_RGB(HEX_WHITE, (int)(140 + 115 * pulse)));
	UI_TextBox(Rect(b.x + h * 0.9f, y, b.w - h * 0.9f, h), t, HA_LEFT, VA_MIDDLE, "LIVE");
	return b.w;
}

// The player of the match's badge, h tall: a gold plate, a star and MVP in
// ink, from x, centred on cy. Returns its width.
static qwl_text_t MvpText(float h)
{
	qwl_text_t t = TLabel(h * 0.45f, COL_INK);
	t.track = 0.2f;
	return t;
}

float UI_MvpBadgeW(float h)
{
	return h * 1.6f + UI_TextWidth(MvpText(h), "MVP");
}

float UI_MvpBadge(float x, float cy, float h)
{
	qwl_text_t t = MvpText(h);
	float star = h * 0.6f;
	qwl_rect_t b = Rect(x, cy - h / 2, UI_MvpBadgeW(h), h);
	UI_Card(b, COL_GOLD);
	UI_PicTint(Rect(b.x + h * 0.35f, cy - star / 2, star, star), "icon-star-fill", COL_INK, 1.0f);
	UI_TextAt(b.x + h * 1.2f, cy - UI_CapHeight(t) / 2, t, "MVP");
	return b.w;
}

// A player's slip: a dark well in a box; the player of the match's lit gold
// from its left, edged gold.
void UI_PlayerSlip(qwl_rect_t r, qbool mvp)
{
	UI_Card(r, COL_WELL);
	if (!mvp) return;
	UI_WashLeft(r, QWL_RADIUS_SOFT, COL_GOLD, 0.18f, r.w * 0.6f);
	UI_NineSliceTint(r, QWL_RADIUS_SOFT, "rim-white", COL_GOLD, 0.6f);
}

// A rating on a tinted chip with a bar along its foot; 2.00 and up gold all
// over (the web's gold pill: a warm gold wash, the figure and bar gold).
void UI_QwlrChip(qwl_rect_t chip, float rating, float px)
{
	color_t c = UI_QwlrColor(rating);
	if (rating >= 2) {
		UI_NineSlice(chip, chip.h * 0.25f, "rr-surface-3", 1.0f);
		UI_NineSliceTint(chip, chip.h * 0.25f, "rr-white", COL_QWLR_GOLD, 0.16f);
		UI_NineSliceTint(chip, chip.h * 0.25f, "rr-white", COL_QWLR_GOLD_HI, 0.10f);
	}
	else UI_NineSlice(chip, chip.h * 0.25f, rating >= 1.3f ? "rr-win-dim" : rating >= 0.9f ? "rr-surface-3" : "rr-loss-dim", 1.0f);
	UI_TextBox(Rect(chip.x, chip.y - chip.h * 0.08f, chip.w, chip.h), TS(F_DISPLAY, px, 0.02f, c), HA_CENTER, VA_MIDDLE, va("%.2f", rating));
	UI_Fill(Rect(chip.x + chip.h * 0.22f, chip.y + chip.h - chip.h * 0.18f, (chip.w - chip.h * 0.44f) * min(1.0f, rating / 2.5f), max(1.0f, chip.h * 0.09f)), c);
}

// QWLR's emblem sized to sit beside text t: QWLR_ICON_K of t's cap height
// square, then a gap of QWLR_ICON_GAP of that. Left at x, centred on cy;
// unrated (rating < 0): in grey, faint. Returns the width taken, gap and all.
#define QWLR_ICON_K   1.5f
#define QWLR_ICON_GAP 0.3f
float UI_QwlrIcon(float x, float cy, qwl_text_t t, float rating)
{
	float h = UI_CapHeight(t) * QWLR_ICON_K;
	UI_Pic(Rect(x, cy - h / 2, h, h), rating >= 0 ? "icon-qwlr" : "icon-qwlr-mono", rating >= 0 ? 1.0f : 0.35f);
	return h * (1 + QWLR_ICON_GAP);
}

float UI_QwlrIconW(qwl_text_t t)
{
	return UI_CapHeight(t) * QWLR_ICON_K * (1 + QWLR_ICON_GAP);
}

// A rating as a badge: QWLR's emblem (icon-qwlr, full colour) and the figure in
// its tier's colour, QWLR under the figure; left at x, centred on cy, the
// emblem h tall. No rating (< 0): the emblem dim, a dash.
// Returns its width.
float UI_QwlrBadge(float x, float cy, float h, float rating)
{
	color_t c = rating >= 0 ? UI_QwlrColor(rating) : COL_FG_FAINT;
	qwl_text_t v = THead(h * 0.62f, c), l = TLabel(h * 0.26f, COL_FG_DIM);
	const char *s = rating >= 0 ? va("%.2f", rating) : "-";
	float tx = x + h + h * 0.22f, top, vw, lw;
	l.track = 0.3f;
	UI_Pic(Rect(x, cy - h / 2, h, h), "icon-qwlr", rating >= 0 ? 1.0f : 0.3f);
	top = cy - (UI_CapHeight(v) + h * 0.2f + UI_CapHeight(l)) / 2;
	UI_TextAt(tx, top, v, s);
	UI_TextAt(tx, top + UI_CapHeight(v) + h * 0.2f, l, "QWLR");
	vw = UI_TextWidth(v, s);
	lw = UI_TextWidth(l, "QWLR");
	return tx - x + max(vw, lw);
}

// Start loading a picture and a stream now, so they're in when drawn (a
// profile about to be opened, a cover about to be shown).
void UI_Warm(const char *pic, const char *stream)
{
	if (pic && pic[0]) UI_PicExists(pic);
	if (stream && stream[0]) QWL_Stream_Frame(stream);
}

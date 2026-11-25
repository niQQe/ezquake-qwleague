/*
QWLeague Setup: the feature carousel, the window's left side. Five slides,
6 s each, one fading into the next: matchmaking, the ladder (a rank-up:
diamond charging, a flash and a shockwave, master landing, RANK UP), play of
the game, party up, tournaments (a bracket lighting up round by round into
the trophy). A picture pushes slowly in; a figure slides in; the caption
rises in line by line; the bars under it fill with the time, and take a
click to jump. The QWLeague mark over all of it. Sizes are px at 96 DPI
(S()); times are seconds into the slide. See qwl_setup_gfx.h.
*/

#include "qwl_setup_gfx.h"
#include "qwl_setup_res.h"

#include <math.h>

#define SLIDES     SETUP_SLIDES
#define MID        (SHOW_W / 2)   // the panel's middle (its units)
#define RANK_Y     230            // CLIMB THE LADDER's badge's middle
#define SLIDE_S    6.0          // each slide's time
#define FADE_S     1.1          // ...the next fading in over it
#define PUSH_S     7.5          // a picture pushing in...
#define PUSH       0.12f        // ...from this much bigger
#define CAP_AT     0.35         // the caption rising in from here, a line at a time
#define CAP_STEP   0.08
#define CAP_RISE   18           // ...from this far down
#define CAP_X      36
#define CAP_BOTTOM 74
#define DOT_W      48
#define DOT_GAP    8
#define DOT_Y      600
#define DOT_H      4
#define MARK_X     30
#define MARK_Y     26
#define MARK_H     34

typedef enum { KIND_ART, KIND_FIGURE, KIND_RANKUP, KIND_BRACKET } kind_t;

static const struct {
	const char *kick, *title, *text;
	kind_t      kind;
	int         res;
} slides[SLIDES] = {
	{ "01 \xC2\xB7 RANKED", "MATCHMAKING", "Queue up and get matched on Elo against players at your level, on a fresh server near you.",
	  KIND_ART, RES_ART_MATCH },
	{ "02 \xC2\xB7 THE LADDER", "CLIMB THE LADDER", "Every series moves your rating. Rank up tier by tier, season by season.",
	  KIND_RANKUP, 0 },
	{ "03 \xC2\xB7 HIGHLIGHTS", "PLAY OF THE GAME", "Every series ends on its best moment, replayed for everyone in it.",
	  KIND_ART, RES_ART_POTG },
	{ "04 \xC2\xB7 YOUR TEAM", "PARTY UP", "Friends, parties and voice chat, built into the client.", KIND_FIGURE, RES_ART_SQUAD },
	{ "05 \xC2\xB7 TOURNAMENTS", "TOURNAMENTS", "Sign up your clan, fight through the bracket, lift the trophy.",
	  KIND_BRACKET, RES_ART_TROPHY },
};

static struct {
	float   s;                         // the DPI's scale
	int     pw, ph;                    // the panel, px
	img_t   art[SLIDES];               // each slide's picture (a cover a PUSH bigger; the squad; the trophy's)
	img_t   kick[SLIDES], title[SLIDES], text[SLIDES];
	img_t   ember, logo, diamond, master, ring, wave, glow_blue, glow_purple, glow_white, flare, spark, champ, word, tier;
	img_t   team_num[8], team_dim[8], team_lit[8];
	uint8_t *shade;                    // the panel darkened toward its foot and right edge (Gfx_Darken)
	HFONT   mark;
	int     cur, prev;                 // the slide on, the one fading out under it (-1 none)
	double  cur_t0, prev_t0;           // when each came on (Gfx_Now; 0: not yet)
} sh = { 1, 0, 0 };

static int S(float px)
{
	return (int)(px * sh.s + 0.5f);
}

static float Sf(float px)
{
	return px * sh.s;
}

// ---------------------------------------------------------------------------
// its art, made for a scale

void Show_Free(void)
{
	img_t *all[] = { &sh.ember, &sh.logo, &sh.diamond, &sh.master, &sh.ring, &sh.wave, &sh.glow_blue, &sh.glow_purple, &sh.glow_white,
	                 &sh.flare, &sh.spark, &sh.champ, &sh.word, &sh.tier };
	int i;
	for (i = 0; i < (int)(sizeof(all) / sizeof(all[0])); i++) Img_Free(all[i]);
	for (i = 0; i < SLIDES; i++) {
		Img_Free(&sh.art[i]);
		Img_Free(&sh.kick[i]);
		Img_Free(&sh.title[i]);
		Img_Free(&sh.text[i]);
	}
	for (i = 0; i < 8; i++) {
		Img_Free(&sh.team_num[i]);
		Img_Free(&sh.team_dim[i]);
		Img_Free(&sh.team_lit[i]);
	}
	free(sh.shade);
	sh.shade = NULL;
	if (sh.mark) DeleteObject((HGDIOBJ)sh.mark);
	sh.mark = NULL;
}

static uint32_t Mix(int a, int b, float k)
{
	int r = (int)(((a >> 16) & 0xff) + ((((b >> 16) & 0xff) - ((a >> 16) & 0xff)) * k));
	int g = (int)(((a >> 8) & 0xff) + ((((b >> 8) & 0xff) - ((a >> 8) & 0xff)) * k));
	int bl = (int)((a & 0xff) + (((b & 0xff) - (a & 0xff)) * k));
	return (uint32_t)((r << 16) | (g << 8) | bl);
}

// The ember ground (the figure's and the rank-up's): a dark red rising from
// the low left, the accent glowing right of the middle.
static void MakeEmber(void)
{
	float far_dark = Sf(478), far_glow = Sf(262), gx = sh.pw * 0.7f, gy = sh.ph * 0.45f, dx_, dy_;
	int x, y;
	if (!Img_Make(&sh.ember, sh.pw, sh.ph)) return;
	for (y = 0; y < sh.ph; y++) {
		for (x = 0; x < sh.pw; x++) {
			float d = sqrtf((x - sh.pw * 0.2f) * (x - sh.pw * 0.2f) + (y - sh.ph * 0.9f) * (y - sh.ph * 0.9f)) / far_dark;
			uint32_t c = Mix(0x2a0d08, HEX_BG, Clamp01(d));
			dx_ = x - gx;
			dy_ = y - gy;
			d = 0.45f * Clamp01(1 - sqrtf(dx_ * dx_ + dy_ * dy_) / far_glow);
			c = Mix((int)c, HEX_ACCENT, d);
			sh.ember.px[y * sh.pw + x] = 0xff000000u | c;
		}
	}
}

// The shade: dark at the top a little, clear in the middle, dark toward the
// foot (under the caption) and the right edge (into the install side).
static void MakeShade(void)
{
	int x, y;
	if (!(sh.shade = (uint8_t *)malloc((size_t)sh.pw * sh.ph))) return;
	for (y = 0; y < sh.ph; y++) {
		float v = (float)y / sh.ph, a;
		if (v < 0.22f) a = 0.55f * (1 - v / 0.22f);
		else if (v < 0.40f) a = 0;
		else if (v < 0.74f) a = 0.92f * (v - 0.40f) / 0.34f;   // (dark enough under the caption on the brightest art)
		else a = 0.92f + 0.08f * (v - 0.74f) / 0.26f;
		for (x = 0; x < sh.pw; x++) {
			float hx = (float)x / sh.pw, b = hx > 0.75f ? 0.85f * (hx - 0.75f) / 0.25f : 0;
			sh.shade[y * sh.pw + x] = (uint8_t)(255 * (1 - (1 - a) * (1 - b)));
		}
	}
}

static void MakeText(img_t *img, const wchar_t *face, int px, int hex, const char *text)
{
	text_style_t st;
	memset(&st, 0, sizeof(st));
	st.face = face;
	st.px = S((float)px);
	st.hex = hex;
	Img_Text(img, &st, text);
}

static void MakeTracked(img_t *img, int px, int hex, float track, const char *text)
{
	text_style_t st;
	memset(&st, 0, sizeof(st));
	st.face = FACE_BODY;
	st.px = S((float)px);
	st.hex = hex;
	st.track = S(track);
	Img_Text(img, &st, text);
}

static void MakeCaptions(void)
{
	text_style_t body;
	int i;
	memset(&body, 0, sizeof(body));
	body.face = FACE_BODY;
	body.px = S(16);
	body.hex = HEX_FG_2;
	body.wrap = sh.pw - 2 * S(CAP_X);
	for (i = 0; i < SLIDES; i++) {
		MakeTracked(&sh.kick[i], 12, HEX_ACCENT, 2.6f, slides[i].kick);
		MakeText(&sh.title[i], FACE_DISPLAY, 46, HEX_WHITE, slides[i].title);
		Img_Text(&sh.text[i], &body, slides[i].text);
	}
}

static void MakeTeams(void)
{
	static const char *const names[8] = { "Clan 1", "Clan 8", "Clan 4", "Clan 5", "Clan 2", "Clan 7", "Clan 3", "Clan 6" };
	char num[2];
	int i;
	for (i = 0; i < 8; i++) {
		num[0] = names[i][5];
		num[1] = '\0';
		MakeText(&sh.team_num[i], FACE_BODY, 11, 0x55555f, num);
		MakeText(&sh.team_dim[i], FACE_BODY, 13, HEX_FG_3, names[i]);
		MakeText(&sh.team_lit[i], FACE_BODY, 13, HEX_WHITE, names[i]);
	}
}

void Show_Art(float scale, int pw, int ph)
{
	int i;
	Show_Free();
	sh.s = scale;
	sh.pw = pw;
	sh.ph = ph;
	for (i = 0; i < SLIDES; i++) {
		if (slides[i].kind == KIND_ART) Img_Cover(&sh.art[i], slides[i].res, (int)(pw * (1 + PUSH)), (int)(ph * (1 + PUSH)));
		else if (slides[i].kind == KIND_FIGURE) Img_Resource(&sh.art[i], slides[i].res, S(420), 0);
		else if (slides[i].kind == KIND_BRACKET) Img_Resource(&sh.art[i], slides[i].res, S(1386), S(780));
	}
	MakeEmber();
	MakeShade();
	MakeCaptions();
	MakeTeams();
	Img_Resource(&sh.logo, RES_LOGO, S(31), 0);
	Img_Resource(&sh.diamond, RES_TIER_DIAMOND, S(200), S(200));
	Img_Resource(&sh.master, RES_TIER_MASTER, S(200), S(200));
	Img_Sweep(&sh.ring, S(250), 0.58f, 0.68f, 0x78beff);
	Img_Ring(&sh.wave, S(220), 0.96f, 1.0f, 0xc896ff);
	Img_Glow(&sh.glow_blue, S(300), 0x8cc8ff, 0.8f, 1.6f);
	Img_Glow(&sh.glow_purple, S(620), HEX_PURPLE, 0.55f, 1.4f);
	Img_Glow(&sh.glow_white, S(520), HEX_WHITE, 1.0f, 1.2f);
	Img_Glow(&sh.flare, S(300), 0xff7850, 0.75f, 1.5f);
	Img_Glow(&sh.spark, S(14), 0xe9d6ff, 1.0f, 1.0f);
	MakeText(&sh.word, FACE_DISPLAY, 44, HEX_WHITE, "RANK UP");
	MakeTracked(&sh.tier, 13, 0xc9a4ff, 4.4f, "MASTER");
	MakeTracked(&sh.champ, 12, HEX_ACCENT, 2.9f, "CHAMPIONS");
	sh.mark = Gfx_Font(FACE_DISPLAY, S(30), CLEARTYPE_QUALITY);
}

// ---------------------------------------------------------------------------
// drawing a slide

// img placed with its middle at (x, y) on the panel (px at 96 DPI from its corner), at its own size times k.
static void Put(RECT p, const img_t *img, float x, float y, float k, float alpha)
{
	place_t at;
	at.x = p.left + Sf(x);
	at.y = p.top + Sf(y);
	at.w = img->w * k;
	at.h = img->h * k;
	at.alpha = alpha;
	at.angle = 0;
	Gfx_Blit(img, &at);
}

// The ember ground over the whole panel.
static void DrawEmber(RECT p, float a)
{
	place_t at;
	at.x = (p.left + p.right) / 2.0f;
	at.y = (p.top + p.bottom) / 2.0f;
	at.w = (float)sh.ember.w;
	at.h = (float)sh.ember.h;
	at.alpha = a;
	at.angle = 0;
	Gfx_Blit(&sh.ember, &at);
}

// A picture covering the panel, pushing slowly in (from PUSH bigger).
static void DrawArt(RECT p, const img_t *img, double t, float a)
{
	place_t at;
	float k = 1.0f / (1 + PUSH) * (1 + PUSH * (1 - Ease_Out(Part(t, 0, PUSH_S))));
	at.x = (p.left + p.right) / 2.0f;
	at.y = (p.top + p.bottom) / 2.0f;
	at.w = img->w * k;
	at.h = img->h * k;
	at.alpha = a;
	at.angle = 0;
	Gfx_Blit(img, &at);
}

// The squad on the ember, sliding in from the right as it settles.
static void DrawFigure(RECT p, const img_t *img, double t, float a)
{
	float k = Ease_Expo(Part(t, 0.15, 1.4)), fade = Part(t, 0.15, 0.9);
	place_t at;
	DrawEmber(p, a);
	at.w = img->w * (1.04f - 0.04f * k);
	at.h = img->h * (1.04f - 0.04f * k);
	at.x = p.right - Sf(20) - img->w / 2.0f + Sf(40) * (1 - k);
	at.y = p.bottom - Sf(190) - img->h / 2.0f;
	at.alpha = a * fade;
	at.angle = 0;
	Gfx_Blit(img, &at);
}

// The rank-up's sparks: flying out from the middle, fading.
static void DrawSparks(RECT p, double t, float a)
{
	float k = Part(t, 1.22, 0.9), e = Ease_Expo(k);
	int i;
	if (k <= 0 || k >= 1) return;
	for (i = 0; i < 16; i++) {
		float ang = (float)((i * 22.5 + (i % 3) * 7) * 3.14159265 / 180), d = 20 + (120 + (i * 37) % 90 - 20) * e;
		Put(p, &sh.spark, MID + sinf(ang) * d, RANK_Y - cosf(ang) * d, 1, a * (1 - k));
		Put(p, &sh.spark, MID + sinf(ang) * d * 0.85f, RANK_Y - cosf(ang) * d * 0.85f, 0.7f, a * (1 - k) * 0.6f);
	}
}

// The ladder's: the old tier charging (a ring spinning in, a shake), a
// flash, two shockwaves and sparks, the new tier landing, RANK UP slammed in.
static void DrawRankUp(RECT p, double t, float a)
{
	float charge = Part(t, 0, 1.2), land = Part(t, 1.25, 0.7), shake = 0;
	place_t ring, old;
	int w;
	DrawEmber(p, a);
	Put(p, &sh.glow_purple, MID, RANK_Y, 1, a * Ease_Out(Part(t, 1.2, 1.2)));
	if (t < 1.3) {
		ring.x = p.left + Sf(MID);
		ring.y = p.top + Sf(RANK_Y);
		ring.w = ring.h = sh.ring.w * (1.3f - 0.6f * charge * charge);
		ring.alpha = a * Clamp01(charge / 0.4f) * (1 - Part(t, 1.2, 0.1));
		ring.angle = 3 * 3.14159265f * charge * charge;
		Gfx_Blit(&sh.ring, &ring);
	}
	if (charge > 0.7f && charge < 0.85f) shake = 0.026f * sinf((charge - 0.7f) * 140);
	if (t < 1.2) {
		Put(p, &sh.glow_blue, MID, RANK_Y, 0.8f + 0.5f * charge, a * (0.3f + 0.6f * charge));
		old.x = p.left + Sf(MID);
		old.y = p.top + Sf(RANK_Y);
		old.w = sh.diamond.w * (1 + 0.25f * Part(t, 1.02, 0.18));
		old.h = sh.diamond.h * (1 + 0.25f * Part(t, 1.02, 0.18));
		old.alpha = a * (1 - Part(t, 1.02, 0.18));
		old.angle = shake;
		Gfx_Blit(&sh.diamond, &old);
	}
	if (land > 0) {
		Put(p, &sh.glow_purple, MID, RANK_Y, 0.45f, a * 0.8f * land);
		Put(p, &sh.master, MID, RANK_Y, 1.9f - 0.9f * Ease_Back(land), a * Ease_Out(land * 1.6f));
	}
	for (w = 0; w < 2; w++) {
		float k = Part(t, 1.22 + 0.2 * w, 1.0);
		if (k > 0 && k < 1) Put(p, &sh.wave, MID, RANK_Y, 0.4f + 2.0f * Ease_Out(k), a * (1 - k));
	}
	DrawSparks(p, t, a);
	if (t > 1.2 && t < 2.0) Put(p, &sh.glow_white, MID, RANK_Y, 1, a * (t < 1.3 ? (float)(t - 1.2) / 0.1f : 1 - Part(t, 1.3, 0.7)));
	if (t > 1.55) Put(p, &sh.word, MID, 360, 2.2f - 1.2f * Ease_Back(Part(t, 1.55, 0.5)), a * Ease_Out(Part(t, 1.55, 0.25)));
	Put(p, &sh.tier, MID, 395, 1, a * Part(t, 1.9, 0.6));
}

// A bracket's path (points px at 96 DPI) drawn as far as k of its length: lines w wide in hex.
static void DrawPath(RECT p, const POINT *pts, int n, float k, int w, int hex, float a)
{
	float len = 0, left;
	int i;
	for (i = 1; i < n; i++) len += (float)(abs(pts[i].x - pts[i - 1].x) + abs(pts[i].y - pts[i - 1].y));
	left = len * k;
	for (i = 1; i < n && left > 0; i++) {
		float seg = (float)(abs(pts[i].x - pts[i - 1].x) + abs(pts[i].y - pts[i - 1].y)), f = seg > 0 ? min(1.0f, left / seg) : 1;
		float x0 = (float)pts[i - 1].x, y0 = (float)pts[i - 1].y, x1 = x0 + (pts[i].x - x0) * f, y1 = y0 + (pts[i].y - y0) * f;
		RECT r;
		SetRect(&r, p.left + S(min(x0, x1)) - w / 2, p.top + S(min(y0, y1)) - w / 2, p.left + S(max(x0, x1)) + (w + 1) / 2,
		        p.top + S(max(y0, y1)) + (w + 1) / 2);
		Gfx_Fill(r, 0, hex, a);
		left -= seg;
	}
}

// The left side's wires, px at 96 DPI: each team into its pair, the pairs
// into the semi, the semi into the middle (the right's mirrored).
static const POINT wires[7][3] = {
	{ { 122, 115 }, { 140, 115 }, { 140, 135 } }, { { 122, 155 }, { 140, 155 }, { 140, 135 } },
	{ { 122, 205 }, { 140, 205 }, { 140, 225 } }, { { 122, 245 }, { 140, 245 }, { 140, 225 } },
	{ { 140, 135 }, { 176, 135 }, { 176, 180 } }, { { 140, 225 }, { 176, 225 }, { 176, 180 } },
	{ { 176, 180 }, { 230, 180 }, { 230, 180 } },
};

// One side's wires (m: mirrored, the right) and its winner's way lit, from team win.
static void DrawSide(RECT p, qbool m, int win, double t, float a)
{
	static const float times[3] = { 0.4f, 1.2f, 2.0f };
	POINT seg[7][3];
	int i, k, lit[3];
	for (i = 0; i < 7; i++) {
		for (k = 0; k < 3; k++) {
			seg[i][k] = wires[i][k];
			if (m) seg[i][k].x = SHOW_W - seg[i][k].x;
		}
		DrawPath(p, seg[i], 3, 1, S(2), HEX_WHITE, a * 0.14f);
	}
	lit[0] = win;
	lit[1] = win < 2 ? 4 : 5;
	lit[2] = 6;
	for (k = 0; k < 3; k++) {
		float e = Ease_Out(Part(t, times[k], 0.7));
		DrawPath(p, seg[lit[k]], 3, e, S(8), HEX_ACCENT, a * 0.22f);
		DrawPath(p, seg[lit[k]], 3, e, S(3), HEX_ACCENT, a);
	}
}

// A team's box: dim, or lighting up as the winner from 0.4 s.
static void DrawTeam(RECT p, int i, qbool m, float lit, float a)
{
	static const int L[4] = { 100, 140, 190, 230 };
	int x = m ? SHOW_W - 18 - 104 : 18, y = L[i % 4];
	RECT box;
	SetRect(&box, p.left + S(x), p.top + S(y), p.left + S(x + 104), p.top + S(y + 30));
	Gfx_Fill(box, S(7), (int)Mix(0x2a2a34, HEX_ACCENT, lit), a);
	InflateRect(&box, -1, -1);
	Gfx_Fill(box, S(7) - 1, (int)Mix(0x101014, 0x3c100a, lit), a * 0.92f);
	Put(p, &sh.team_num[i], x + 14.0f, y + 15.0f, 1, a);
	Put(p, &sh.team_dim[i], x + 24.0f + sh.team_dim[i].w / 2.0f / sh.s, y + 15.0f, 1, a * (1 - lit));
	Put(p, &sh.team_lit[i], x + 24.0f + sh.team_lit[i].w / 2.0f / sh.s, y + 15.0f, 1, a * lit);
}

// Tournaments: the trophy on its peak, the bracket's ways lighting up round
// by round into it, a beam down, the trophy flaring, CHAMPIONS.
static void DrawBracket(RECT p, const img_t *img, double t, float a)
{
	float k = 1 + PUSH * (1 - Ease_Out(Part(t, 0, PUSH_S))), flare = Part(t, 3.0, 1.6);
	POINT beam[2];
	place_t at;
	int i;
	at.x = p.left + Sf(MID);
	at.y = (p.top + p.bottom) / 2.0f + (Sf(128) - sh.ph / 2.0f) * k;   // (its middle 128 px down, the push about the panel's)
	at.w = img->w * k;
	at.h = img->h * k;
	at.alpha = a;
	at.angle = 0;
	Gfx_Blit(img, &at);
	if (flare > 0) {   // (in fast to its brightest, then settling a little dimmer)
		Put(p, &sh.flare, MID, 330, 0.2f + 0.8f * Ease_Out(flare), a * (flare < 0.3f ? flare / 0.3f : 1 - 0.45f * (flare - 0.3f) / 0.7f));
	}
	DrawSide(p, false, 0, t, a);
	DrawSide(p, true, 3, t, a);
	beam[0].x = beam[1].x = MID;
	beam[0].y = 180;
	beam[1].y = 300;
	DrawPath(p, beam, 2, Ease_Out(Part(t, 2.6, 0.7)), S(8), HEX_ACCENT, a * 0.22f);
	DrawPath(p, beam, 2, Ease_Out(Part(t, 2.6, 0.7)), S(3), HEX_ACCENT, a);
	for (i = 0; i < 8; i++) DrawTeam(p, i, i >= 4, (i == 0 || i == 7) ? Part(t, 0.4, 0.4) : 0, a);
	Put(p, &sh.champ, MID, 156, 1, a * Part(t, 3.2, 0.6));
}

static void DrawSlide(RECT p, int i, double t, float a)
{
	switch (slides[i].kind) {
	case KIND_ART:     DrawArt(p, &sh.art[i], t, a); break;
	case KIND_FIGURE:  DrawFigure(p, &sh.art[i], t, a); break;
	case KIND_RANKUP:  DrawRankUp(p, t, a); break;
	case KIND_BRACKET: DrawBracket(p, &sh.art[i], t, a); break;
	}
}

// ---------------------------------------------------------------------------
// the carousel

// The caption of slide i rising in, a line at a time, its foot CAP_BOTTOM up.
static void DrawCaptionLines(RECT p, int i, double t)
{
	const img_t *lines[3];
	float y = (float)(p.bottom - S(CAP_BOTTOM)), gaps[3] = { 0, 12, 10 };
	int k;
	lines[0] = &sh.text[i];
	lines[1] = &sh.title[i];
	lines[2] = &sh.kick[i];
	for (k = 0; k < 3; k++) {
		double from = CAP_AT + CAP_STEP * (2 - k);
		float rise = Sf(CAP_RISE) * (1 - Ease_Expo(Part(t, from, 0.9)));
		place_t at;
		y -= Sf(gaps[k]) + lines[k]->h;
		at.x = p.left + Sf(CAP_X) + lines[k]->w / 2.0f;
		at.y = y + lines[k]->h / 2.0f + rise;
		at.w = (float)lines[k]->w;
		at.h = (float)lines[k]->h;
		at.alpha = Ease_Out(Part(t, from, 0.7));
		at.angle = 0;
		Gfx_Blit(lines[k], &at);
	}
}

RECT Show_Dot(RECT p, int i)
{
	RECT r;
	int x = CAP_X + i * (DOT_W + DOT_GAP);
	SetRect(&r, p.left + S((float)x), p.top + S(DOT_Y), p.left + S((float)(x + DOT_W)), p.top + S(DOT_Y + DOT_H));
	return r;
}

static void DrawDots(RECT p, double t)
{
	int i;
	for (i = 0; i < SLIDES; i++) {
		RECT r = Show_Dot(p, i), fill = r;
		Gfx_Fill(r, S(2), HEX_WHITE, 0.18f);
		if (i < sh.cur) Gfx_Fill(r, S(2), HEX_WHITE, 0.45f);
		if (i != sh.cur) continue;
		fill.right = fill.left + (int)((r.right - r.left) * Part(t, 0, SLIDE_S));
		if (fill.right - fill.left >= S(DOT_H)) Gfx_Fill(fill, S(2), HEX_ACCENT, 1);
	}
}

// The QWLeague mark, top left: the logo and QWL (accent) EAGUE.
static void DrawMark(RECT p)
{
	int qwl;
	RECT r;
	Put(p, &sh.logo, MARK_X + sh.logo.w / 2.0f / sh.s, MARK_Y + MARK_H / 2.0f, 1, 1);
	if (!Gfx_TextWidth(sh.mark, "QWL", &qwl)) return;
	SetRect(&r, p.left + S(MARK_X + 12) + sh.logo.w, p.top + S(MARK_Y), p.right, p.top + S(MARK_Y + MARK_H));
	Gfx_Text(r, sh.mark, HEX_ACCENT, DT_LEFT | DT_SINGLELINE | DT_VCENTER, "QWL");
	r.left += qwl;
	Gfx_Text(r, sh.mark, HEX_FG, DT_LEFT | DT_SINGLELINE | DT_VCENTER, "EAGUE");
}

void Show_Jump(int i)
{
	if (i < 0 || i >= SLIDES || i == sh.cur) return;
	sh.prev = sh.cur;
	sh.prev_t0 = sh.cur_t0;
	sh.cur = i;
	sh.cur_t0 = Gfx_Now();
}

void Show_Draw(RECT p, double now)
{
	double t;
	if (!sh.cur_t0) {
		sh.cur_t0 = now;
		sh.prev = -1;
	}
	if (now - sh.cur_t0 >= SLIDE_S) Show_Jump((sh.cur + 1) % SLIDES);
	t = now - sh.cur_t0;
	Gfx_Clip(p);
	Gfx_Fill(p, 0, 0x050506, 1);
	if (sh.prev >= 0 && t < FADE_S) DrawSlide(p, sh.prev, now - sh.prev_t0, 1);
	DrawSlide(p, sh.cur, t, sh.prev >= 0 ? Ease_Out((float)(t / FADE_S)) : 1);
	if (sh.shade) Gfx_Darken(p, sh.shade);
	DrawCaptionLines(p, sh.cur, t);
	DrawDots(p, t);
	DrawMark(p);
	Gfx_NoClip();
}

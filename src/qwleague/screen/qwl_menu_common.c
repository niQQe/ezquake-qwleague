/*
QWLeague screen — shared helpers: easing, alpha, formatting, tiers, flags, panel titles, QW colours, player looks.
*/

#include "qwl_menu.h"
#include "qwl_match.h"
#include "qwl_facets.h"

const qwl_mode_t qwl_modes[] = {
	{ "1on1",   "1on1",      "The classic duel - Bo3",                 1, false, 1834, 12, 0 },
	{ "aim",    "Aim",       "dmm4 duel - 3-minute maps - Bo3",        1, false, 1790, 21, 0 },
	{ "2on2",   "2on2",      "Auto-filled duos - Bo3",                 2, false, 1710, 40, 0 },
	{ "4on4",   "4on4",      "Auto-filled teams - Bo3",                4, false, 1655, 77, 0 },
	{ "4on4x",  "4on4 X",    "Auto-filled teams - custom maps - Bo3",  4, false, 1640, 80, 0 },
	{ "2on2at", "2on2 Team", "Arranged team duos - Bo3",               2, true,  1690, 31, 0 },
	{ "4on4at", "4on4 Team", "Arranged team warfare - Bo3",            4, true,  1702, 18, 0 },
};

const qwl_mock_lrow_t qwl_mock_ladder[] = {
	{  1, "vortex",   2104, +12 }, {  2, "raket",    2071,  -4 }, {  3, "nyx",      2038,  +8 },
	{  4, "zeal",     1990,   0 }, {  5, "tempest",  1962, +15 }, {  6, "bogo",     1941,  -9 },
	{  7, "milton",   1917,  +3 }, {  8, "grim",     1902,  -6 }, {  9, "sassa",    1880, +11 },
	{ 10, "dev",      1871,  +2 }, { 11, "kaos",     1851,  -1 }, { 12, "niQQe",    1834, +17 },
	{ 13, "pyre",     1829,  -3 }, { 14, "lurker",   1811,  +6 }, { 15, "hazard",   1798,  -8 },
	{ 16, "gizmo",    1790,  +4 }, { 17, "quark",    1777,   0 }, { 18, "slide",    1765,  +9 },
	{ 19, "ember",    1750,  -2 }, { 20, "rook",     1742,  +1 }, { 21, "wisp",     1730,  -5 },
	{ 22, "tango",    1721,  +7 }, { 23, "orbit",    1708,  -3 }, { 24, "flux",     1699,  +2 },
	{ 25, "tarn",     1688,  -6 },
};



TRANSIENT qwl_seed_t seeds[SEEDS];
TRANSIENT static int seed_next;
int Seed_Find(const char *name)
{
	int i;
	for (i = 0; i < SEEDS; i++) if (seeds[i].name[0] && !strcasecmp(seeds[i].name, name)) return i;
	return -1;
}
// NULL keeps what's known (a report knows avatar and frame, not the cover).
void Seed_Player(const char *name, const char *avatar, const char *cover, const char *frame)
{
	int i;
	if (!name || !name[0]) return;
	if ((i = Seed_Find(name)) < 0) {
		i = seed_next;
		seed_next = (seed_next + 1) % SEEDS;
		memset(&seeds[i], 0, sizeof(seeds[i]));
		strlcpy(seeds[i].name, name, sizeof(seeds[i].name));
	}
	if (avatar) strlcpy(seeds[i].avatar, avatar, sizeof(seeds[i].avatar));
	if (cover) strlcpy(seeds[i].cover, cover, sizeof(seeds[i].cover));
	if (frame) strlcpy(seeds[i].frame, frame, sizeof(seeds[i].frame));
}

void Region(int id, float x, float y, float w, float h) { UI_Region(id, Rect(x, y, w, h)); }
void Fill(float x, float y, float w, float h, color_t c) { UI_Fill(Rect(x, y, w, h), c); }
void HLine(float x, float y, float w, color_t c) { UI_HLine(x, y, w, c); }
void DrawPic(float x, float y, float w, float h, const char *name, float alpha) { UI_Pic(Rect(x, y, w, h), name, alpha); }
void NineSlice(float x, float y, float w, float h, float r, const char *name, float alpha) { UI_NineSlice(Rect(x, y, w, h), r, name, alpha); }

static void TextF(qwl_font_t f, float x, float y, float px, float track, const char *str, color_t c,
                  text_alignment_t align, float right_x)
{
	qwl_text_t t = TS(f, px, track, c);
	float w = UI_TextWidth(t, str);
	if (align == text_align_center) x += ((right_x - x) - w) / 2;
	else if (align == text_align_right) x = right_x - w;
	UI_TextAt(x, y + (f == F_DISPLAY ? QWL_DISPLAY_CAP_TOP : QWL_FONT_CAP_TOP) * px, t, str);
}
void Text(float x, float y, float px, const char *str, color_t c, text_alignment_t align, float right_x)
{
	TextF(F_BODY, x, y, px, 0, str, c, align, right_x);
}
void Display(float x, float y, float px, float track, const char *str, color_t c, text_alignment_t align, float right_x)
{
	TextF(F_DISPLAY, x, y, px, track, str, c, align, right_x);
}
float DisplayWidth(float px, float track, const char *str) { return UI_TextWidth(TS(F_DISPLAY, px, track, 0), str); }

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

const qwl_tier_def_t tiers[] = {
	{ TIER_GRANDMASTER, 0x7fffffff, "challenger", "ETERNAL",  0x7ef0ff },
	{ TIER_GRANDMASTER, 1850, "grandmaster", "GRANDMASTER", 0xee1133 },
	{ TIER_MASTER,      1750, "master",      "MASTER",      0xa855f7 },
	{ TIER_DIAMOND,     1650, "diamond",     "DIAMOND",     0x5c8cff },
	{ TIER_PLATINUM,    1550, "platinum",    "PLATINUM",    0x58e5d4 },
	{ TIER_GOLD,        1400, "gold",        "GOLD",        0xf5b400 },
	{ TIER_SILVER,      1250, "silver",      "SILVER",      0xc8cbd0 },
	{ TIER_BRONZE,         0, "bronze",      "BRONZE",      0xc1763d },
};
// qwl_tier_preview (dev / showcase): a tier other than the account's
// ("diamond", "master", "grandmaster", "challenger", ...). Empty = the real one.

int TierFor(int elo)
{
	int i;
	if (qwl_tier_preview.string[0]) {
		for (i = 0; i < (int)(sizeof(tiers) / sizeof(tiers[0])); i++) {
			if (!strcasecmp(qwl_tier_preview.string, tiers[i].name)) return i;
		}
	}
	for (i = 0; i < (int)(sizeof(tiers) / sizeof(tiers[0])); i++) {
		if (elo >= tiers[i].min) return i;
	}
	return (int)(sizeof(tiers) / sizeof(tiers[0])) - 1;
}


static const qwl_look_t looks[] = {
	{ "diamond",     14, 4.4f, 0.62f, 0.055f, 0.18f, 3.0f },
	{ "master",      17, 4.0f, 0.70f, 0.070f, 0.21f, 2.6f },
	{ "grandmaster", 20, 3.5f, 0.78f, 0.085f, 0.24f, 2.2f },
	{ "challenger",  24, 3.0f, 0.88f, 0.100f, 0.28f, 1.8f },
};

const qwl_look_t *LookFor(const char *tier)
{
	int i;
	for (i = 0; i < (int)(sizeof(looks) / sizeof(looks[0])); i++) {
		if (!strcmp(looks[i].tier, tier)) return &looks[i];
	}
	return NULL; // Platinum and below: plain medallion
}

// cheap stable hash -> [0, 1)
float Hash01(int n)
{
	unsigned int x = (unsigned int)n * 2654435761u;
	x ^= x >> 15; x *= 2246822519u; x ^= x >> 13;
	return (x & 0xffffff) / (float)0x1000000;
}

void Draw_TierBadge(qwl_rect_t r, int ti, qbool aura)
{
	const char *name = tiers[ti].name;
	const qwl_look_t *L = aura ? LookFor(name) : NULL;
	float cx = r.x + r.w / 2, cy = r.y + r.h / 2, sz = r.w;
	double t = curtime;
	int i;

	if (L) {
		float breathe = 0.75f + 0.25f * (float)sin(t * 1.6);
		// toned down: a soft breathing halo and a slow ray fan, both quiet
		UI_BlendAdd();   // the aura is light: it brightens what's behind the medallion
		UI_Pic(RCentered(r, sz * 1.7f, sz * 1.7f), va("aura-halo-%s", name), min(1.0f, L->bloom * 1.6f * breathe));
		UI_AnimBlend(RCentered(r, sz * 1.65f, sz * 1.65f), va("aura-rays-%s", name), min(1.0f, L->rays * 3.2f));
		UI_BlendNormal();
	}
	UI_Pic(r, va("tier-%s", name), 1.0f);
	if (!L) {
		return;
	}
	UI_BlendAdd();
	// sheen: one sweep every sheen_gap seconds, masked to the medallion
	{
		double cycle = floor(t / L->sheen_gap);
		UI_Anim(r, va("aura-sheen-%s", name), cycle * L->sheen_gap + 0.4, false, L->sheen_alpha * 0.45f);
	}
	// glints: a 4-point flare pops somewhere on the rim every glint_gap seconds
	{
		int n = (int)floor(t / L->glint_gap);
		float ph = (float)((t - n * L->glint_gap) / 0.45);
		if (ph < 1.0f) {
			float ang = Hash01(n) * 6.2832f, rad = sz * 0.40f;
			float g = sz * 0.55f * (float)sin(ph * M_PI);
			UI_Pic(Rect(cx + cos(ang) * rad - g / 2, cy + sin(ang) * rad - g / 2, g, g), "glint", 0.95f);
		}
	}
	// motes: sparks drifting up and out of the medallion
	for (i = 0; i < L->motes / 2; i++) {
		float life = 2.2f + 1.2f * Hash01(i * 7 + 1);
		float u = (float)fmod(t / life + Hash01(i * 13 + 5), 1.0);
		float ang = Hash01(i * 31 + 3) * 6.2832f;
		float rad = sz * (0.28f + 0.55f * u);
		float x = cx + (float)cos(ang) * rad, y = cy + (float)sin(ang) * rad * 0.6f - u * sz * 0.7f;
		float m = sz * (0.11f - 0.05f * u);
		UI_Pic(Rect(x - m / 2, y - m / 2, m, m), va("mote-%s", name), 0.6f * (float)sin(u * M_PI));
	}
	UI_BlendNormal();
}

#define HERO_ARMS 14.0f   // degrees his arms come down from the A-pose he was made in

qbool Draw_Hero(float cx, float foot, float h, float yaw, color_t light, qwl_gaze_t *look, unsigned seed, const char *wear, float dt, float alpha)
{
	qwl_model_pose_t idle;
	UI_CharacterLookAt(look, cx, foot - h * 0.82f, h * 0.9f, dt);
	UI_CharacterIdle(UI_AnimTime(), seed, HERO_ARMS, look, &idle);   // breathing, looking round (seed: its own moments), following the pointer
	idle.wear = wear;
	UI_ModelReflect(0.45f);
	return UI_Model(cx, foot, h, QWL_HERO_MODEL, yaw, 4, 1, light, 1, &idle, alpha);
}

void Draw_HeroGlow(float cx, float foot, float h, color_t c, float alpha)
{
	UI_BlendAdd();
	UI_PicTint(RCentered(Rect(cx, foot - h * 0.45f, 0, 0), h * 1.3f, h * 1.2f), "glow-white", c, 0.14f * alpha);
	UI_PicTint(RCentered(Rect(cx, foot, 0, 0), h * 0.7f, WP(60)), "glow-white", c, 0.35f * alpha);
	UI_BlendNormal();
}

const char *FmtThousands(int n)
{
	static char buf[16];
	if (n >= 1000) snprintf(buf, sizeof(buf), "%d,%03d", n / 1000, n % 1000);
	else snprintf(buf, sizeof(buf), "%d", n);
	return buf;
}

// Tier by points, ignoring qwl_tier_preview (other players' rows).
int TierByElo(int elo)
{
	int i;
	for (i = 1; i < (int)(sizeof(tiers) / sizeof(tiers[0])); i++) {
		if (elo >= tiers[i].min) return i;
	}
	return (int)(sizeof(tiers) / sizeof(tiers[0])) - 1;
}
float Clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
float EaseInCubic(float t) { return t * t * t; }
float EaseOutQuint(float t) { float u = 1 - t; return 1 - u * u * u * u * u; }
float EaseOutCubic(float t) { float u = 1 - t; return 1 - u * u * u; }
float EaseInOutCubic(float t) { return t < 0.5f ? 4 * t * t * t : 1 - (float)pow(-2 * t + 2, 3) / 2; }
// Eased out past its end and back: an overshoot that settles.
float EaseOutBack(float u)
{
	float c = 1.70158f;
	return 1 + (c + 1) * (u - 1) * (u - 1) * (u - 1) + c * (u - 1) * (u - 1);
}
// Colour a toward colour b by k (0..1), channel by channel, opaque.
color_t ColorMix(color_t a, color_t b, float k)
{
	byte x[4], y[4];
	COLOR_TO_RGBA(a, x);
	COLOR_TO_RGBA(b, y);
	return RGBA_TO_COLOR((byte)(x[0] + (y[0] - x[0]) * k), (byte)(x[1] + (y[1] - x[1]) * k), (byte)(x[2] + (y[2] - x[2]) * k), 255);
}
// Hex a toward hex b by k (0..1), channel by channel, opaque.
color_t HexMix(unsigned a, unsigned b, float k)
{
	return ColorMix(QWL_RGB(a, 255), QWL_RGB(b, 255), k);
}
// The same for the page's frame (header, mode tabs): it runs off the page's
// arrival only, so switching modes leaves it standing still.
// "3 DAYS AGO": how long since `when`, to the day; older, its date.
const char *FmtAgo(double when)
{
	double s = (double)time(NULL) - when;
	if (s < 3600) return va("%d MIN AGO", max(1, (int)(s / 60)));
	if (s < 86400) return va("%d H AGO", (int)(s / 3600));
	if (s < 7 * 86400) return (int)(s / 86400) == 1 ? "YESTERDAY" : va("%d DAYS AGO", (int)(s / 86400));
	return FmtDate(when, "%b %d");
}

// The i-th item's entrance, 0..1 eased, on clock `t`: it starts i * step in
// and fades up over dur — at the Overwatch tempo: every entrance in the
// client runs QWL_ENTER_PACE of the dur it's given, eased out (a part pops
// in quick and settles, rather than drifting in).
#define QWL_ENTER_PACE 0.35f

float Stagger(float t, int i, float step, float dur)
{
	return EaseOutCubic(Clamp01((t - i * step) / (dur * QWL_ENTER_PACE)));
}

// Seconds since a view inside the page opened at t0, never more than the
// page's own (a view that opens with the page enters with it); frozen like
// the page clock for qwl_page_time and the screenshot pass.
float ViewClock(double t0)
{
	if (qwl_page_time.value >= 0 || qwl_autoshot.integer) return PageClock();
	return (float)min(UI_Now() - t0, (double)PageClock());
}

float ArriveIn(float t, float at, float dur)
{
	return EaseOutCubic(Clamp01((t - at) / dur));
}

float PageMargin(void)
{
	return max(48.0f, CW * 0.05f);
}

float PageContentW(float most)
{
	float w = CW - 2 * PageMargin();
	return min(w, most);
}

float HeaderIn(int i, float step, float dur)
{
	return Stagger(PageClock(), i, step, dur);
}
float PushAlpha(float a) { return Draw_MultiplyOverallAlpha(a); }
void  PopAlpha(float old) { Draw_SetOverallAlpha(old); }
static const char *known_flags[] = { "se", "fi", "dk", "no", "is", "nl", "de", "ru", "ee", "lt", "hu", "at", "pl", "ua", "fr", "it", "be", "ie", "gb", "us", "au", "br", "pt" };
// A small flag (or the country code when we have no art); returns its width.
float Draw_Flag(float x, float cy, const char *cc)
{
	return Draw_FlagH(x, cy, 11, cc);
}

// ...`h` tall (8:5).
float Draw_FlagH(float x, float cy, float h, const char *cc)
{
	char lc[4] = { 0 };
	int i;
	if (!cc || !cc[0]) return 0;
	for (i = 0; i < 2 && cc[i]; i++) lc[i] = (char)tolower((unsigned char)cc[i]);
	for (i = 0; i < (int)(sizeof(known_flags) / sizeof(known_flags[0])); i++) {
		if (!strcmp(lc, known_flags[i])) {
			UI_Pic(Rect(x, cy - h / 2, h * 1.6f, h), va("flag-%s", lc), 1.0f);
			return h * 1.6f;
		}
	}
	{
		qwl_text_t t = TLabel(h * 0.64f, COL_FG_DIM);
		float w = UI_TextWidth(t, UI_Upper(cc)) + h * 0.73f;
		UI_NineSlice(Rect(x, cy - h * 0.55f, w, h * 1.1f), 3, "rr-surface-3", 1.0f);
		UI_TextBox(Rect(x, cy - h * 0.55f, w, h * 1.1f), t, HA_CENTER, VA_MIDDLE, UI_Upper(cc));
		return w;
	}
}
const char *FmtDate(double when, const char *fmt)
{
	static char buf[4][32];
	static int slot;
	time_t t = (time_t)when;
	struct tm *tm = localtime(&t);
	char *out = buf[slot = (slot + 1) & 3];
	if (!tm || !strftime(out, sizeof(buf[0]), fmt, tm)) out[0] = '\0';
	return UI_Upper(out);
}
// A heading with the accent tick before it (the web's Panel / SectionTitle).
void Draw_PanelTitle(float x, float y, const char *str)
{
	qwl_text_t t = TLabel(WP(14), COL_WHITE);
	t.track = 0.25f;
	UI_Fill(Rect(x, y - 1, WP(3), UI_CapHeight(t) + 2), COL_ACCENT);
	UI_TextAt(x + WP(13), y, t, str);
}
// "SEE MORE STATS ->" style link, right-aligned at (right, cap y).
void Draw_PanelLink(float right, float y, const char *str, int id)
{
	qwl_text_t t = TLabel(WP(10), UI_Hover() == id ? COL_ACCENT_HOT : COL_ACCENT);
	float w;
	t.track = 0.25f;
	w = UI_TextWidth(t, str);
	UI_TextAt(right - w - WP(16), y, t, str);
	UI_Pic(Rect(right - WP(10), y + UI_CapHeight(t) / 2 - WP(5), WP(10), WP(10)), "icon-chevron", 0.9f);
	UI_Region(id, Rect(right - w - WP(24), y - WP(8), w + WP(24), UI_CapHeight(t) + WP(16)));
}
// ---- cosmetics (the Shop's, the profile's Customization)

// Wear it (POST /api/me/cosmetics: its slot, the others kept).
void Item_Equip(const qwl_item_t *it)
{
	QWL_API_Equip(it->kind == QWL_KIND_AVATAR ? it->id : NULL, it->kind == QWL_KIND_COVER ? it->id : NULL, it->kind == QWL_KIND_FRAME ? it->id : NULL);
}

// Whether the player in a snapshot of them (QWL_API_Me) wears the item.
qbool Item_WornBy(const qwl_me_t *me, const qwl_item_t *it)
{
	const char *cur = it->kind == QWL_KIND_COVER ? me->cover_id : it->kind == QWL_KIND_FRAME ? me->frame_id : me->avatar_id;
	return cur[0] && !strcmp(cur, it->id);
}

// ...the signed-in player, now.
qbool Item_Equipped(const qwl_item_t *it)
{
	qwl_me_t me = QWL_API_Me();
	return Item_WornBy(&me, it);
}

// The art of one item in r: a cover full-bleed, a frame round your own
// portrait, a portrait on its own.
// Tiles show the crisp still and play the item only while `live` (hovered):
// a screenful of streams would decode a dozen videos at once.
void Draw_ItemArt(qwl_rect_t r, const qwl_item_t *it, float alpha, qbool live)
{
	if (it->kind == QWL_KIND_COVER) {
		UI_Pic(r, va("covers/%s", it->id), alpha);
		if (live && it->animated) UI_Stream(r, va("cover-%s", it->id), alpha);
	}
	else if (it->kind == QWL_KIND_FRAME) {
		qwl_me_t me = QWL_API_Me();
		qwl_rect_t f = RCentered(r, min(r.w, r.h) * 0.92f, min(r.w, r.h) * 0.92f);
		qwl_rect_t pr = RCentered(f, f.w * 0.6f, f.w * 0.6f);
		UI_Avatar(pr, me.avatar_id, alpha);
		if (!(live && it->animated && UI_Stream(f, it->id, alpha))) UI_Pic(f, va("frames/%s", it->id), alpha);
	}
	else {
		float d = min(r.w, r.h) * 0.78f;
		UI_Avatar(RCentered(r, d, d), it->id, alpha);
	}
}

// The web's ratingTier colours for a QWLR figure.
color_t QwlrColor(float r) { return UI_QwlrColor(r); }
// A heading set inside a panel: accent tick, title, a hint on the right, a rule.
// A section's title, free above its card (the profile's, Overwatch's): the
// title on the left, a hint on the right, in a row `h` tall.
float SideClock(double t0)
{
	return ViewClock(t0) - SIDE_CONTENT_AT;
}

void Draw_Cross(qwl_rect_t x, int id, float k)
{
	float cx = x.x + x.w / 2, cy = x.y + x.h / 2, d = x.w * 0.2f;
	color_t c = QWL_RGB(UI_Hover() == id ? 0xffffff : QWL_HEX_FG_DIM, (int)(255 * k));
	if (UI_Hover() == id) UI_NineSlice(x, WP(6), "rr-surface-hi", 1.0f);
	UI_Line(cx - d, cy - d, cx + d, cy + d, WP(1.6f), c);   // (UI_Line ignores the overall alpha: k carries it)
	UI_Line(cx - d, cy + d, cx + d, cy - d, WP(1.6f), c);
	UI_Region(id, x);
}

qwl_rect_t Draw_SidePanel(float k, double t0, const qwl_side_t *S)
{
	qwl_rect_t p = Rect(CW - SIDE_W * EaseInOutCubic(k), 0, SIDE_W, CH);
	float fade = min(1.0f, k * 2), e = Stagger(SideClock(t0), 0, 0.04f, 0.4f), o;

	// everything behind it dims, the bars too; anywhere on it shuts the panel
	UI_Fill(Rect(0, 0, CW, CH), QWL_RGB(QWL_HEX_BG, (int)(170 * k)));   // (linear: the dim just fades)
	UI_Backdrop(S->scrim, Rect(0, 0, CW, CH));

	UI_Drop(p, WP(40), 0.9f);
	UI_Backdrop(S->panel, p);
	UI_Fill(p, COL_SURFACE);
	UI_ClipBegin(p);
	UI_PicTint(Rect(p.x - WP(160), p.y - WP(200), WP(520), WP(400)), "glow-white", COL_ACCENT, 0.12f);
	UI_ClipEnd();
	UI_Fill(Rect(p.x, p.y, 1, p.h), COL_BORDER_STRONG);

	// its head: the kicker, the title, the line under it; its close
	o = PushAlpha(e);
	{
		qwl_text_t kt = TLabel(WP(9), COL_ACCENT_HOT), tt = THead(WP(28), COL_WHITE), st = TLabel(WP(9), COL_FG_DIM);
		float x = p.x + WP(26) + WP(24) * (1 - e);
		kt.track = 0.45f; tt.track = 0.04f; st.track = 0.28f;
		UI_TextAt(x, p.y + WP(20), kt, S->kicker);
		UI_TextAt(x, p.y + WP(42), tt, S->title);
		if (S->sub && S->sub[0]) UI_TextAt(x, p.y + WP(42) + UI_CapHeight(tt) + WP(12), st, S->sub);
		Draw_Cross(Rect(x - WP(26) + p.w - WP(52), p.y + WP(26), WP(30), WP(30)), S->close, e * fade);
		UI_Fill(Rect(x - WP(26) + WP(20), p.y + SIDE_HEAD_H - 1, p.w - WP(40), 1), COL_RULE);
	}
	PopAlpha(o);
	return Rect(p.x, p.y + SIDE_HEAD_H, p.w, p.h - SIDE_HEAD_H);
}

void Draw_SectionTitle(float x, float y, float w, float h, const char *title, const char *hint)
{
	Draw_SectionTitleTint(x, y, w, h, title, hint, COL_WHITE);
}

void Draw_SectionTitleTint(float x, float y, float w, float h, const char *title, const char *hint, color_t c)
{
	qwl_text_t t = THead(WP(24), c);
	t.track = 0.02f;
	UI_TextBox(Rect(x, y, w, h), t, HA_LEFT, VA_MIDDLE, title);
	if (hint && hint[0]) {
		qwl_text_t k = TLabel(WP(10), COL_FG_DIM);
		k.track = 0.25f;
		UI_TextBox(Rect(x, y, w, h), k, HA_RIGHT, VA_MIDDLE, hint);
	}
}
float Draw_DayHeading(float x, float y, double when)
{
	qwl_text_t t = THead(WP(20), COL_WHITE);
	float ty;
	t.track = 0.08f;
	ty = y + (DAY_H - UI_CapHeight(t)) / 2;
	UI_TextAt(x + WP(2), ty, t, FmtDate(when, "%A, %B %d"));
	return ty;
}

void Draw_PickedRow(qwl_glide_t *g, float x, float w, float top, float at, float h, int grow_id, float dt)
{
	qwl_rect_t hl;
	UI_Glide(g, at, h, dt, 18.0f);   // along the list, not the screen: scrolling moves it with the list
	hl = Rect(x, top + g->x, w, h);
	UI_GrowBegin(grow_id, hl);
	UI_Card(hl, COL_ACCENT);
	UI_GrowEnd();
}

// Placings: gold, silver, bronze; everyone else `rest`.
color_t RankColor(int rank, color_t rest)
{
	return rank == 1 ? COL_GOLD : rank == 2 ? COL_SILVER : rank == 3 ? COL_BRONZE : rest;
}

// Item rarity (common, rare, epic, legendary, mythic), as the web's palette.
unsigned RarityHex(int rarity)
{
	static const unsigned hex[5] = { 0x8b929c, 0x3b9dff, 0xb06bff, 0xf5b21a, 0xff4133 };
	return hex[bound(0, rarity, 4)];
}

color_t RarityColor(int rarity, int a)
{
	return QWL_RGB(RarityHex(rarity), a);
}
const char *RarityName(int rarity)
{
	static const char *const names[5] = { "COMMON", "RARE", "EPIC", "LEGENDARY", "MYTHIC" };
	return names[bound(0, rarity, 4)];
}
// Its light from below a tile or a panel (a nine-slice: UI_NineSlice).
const char *RarityTint(int rarity)
{
	static const char *const art[5] = { "shop-tint-r-common", "shop-tint-r-rare", "shop-tint-r-epic", "shop-tint-r-legendary", "shop-tint-r-mythic" };
	return art[bound(0, rarity, 4)];
}

// A panel: the surface and its head.
// A titled panel in `r`: the title free along its top (PANEL_TITLE_H), the
// card under it; what goes in the card starts PANEL_BODY down from r.y.
void Draw_Panel(qwl_rect_t r, const char *title, const char *hint)
{
	Draw_SectionTitle(r.x, r.y, r.w, PANEL_TITLE_H, title, hint);
	UI_Box(Rect(r.x, r.y + PANEL_TITLE_H + PANEL_GAP, r.w, r.h - PANEL_TITLE_H - PANEL_GAP), COL_ROW);
}
// A group heading between card grids: diamond, label, a rule fading out.
void Draw_GroupHead(float x, float y, float w, const char *label, color_t c, const char *count)
{
	qwl_text_t t = TLabel(WP(11), c);
	float tx;
	t.track = 0.25f;
	UI_PicTint(Rect(x - WP(5), y + UI_CapHeight(t) / 2 - WP(8), WP(16), WP(16)), "diamond", c, 1.0f);
	tx = x + WP(16) + UI_TextAt(x + WP(16), y, t, label);
	if (count) tx += WP(10) + UI_TextAt(tx + WP(10), y, TS(F_BODY, WP(11), 0, COL_FG_DIM), count);
	UI_Fill(Rect(tx + WP(14), y + UI_CapHeight(t) / 2, (x + w - tx - WP(14)) * 0.5f, 1), COL_RULE_STRONG);
	UI_Fill(Rect(tx + WP(14) + (x + w - tx - WP(14)) * 0.5f, y + UI_CapHeight(t) / 2, (x + w - tx - WP(14)) * 0.5f, 1), COL_RULE_FAINT);
}
const char *FmtK(int n)
{
	return n >= 1000000 ? va("%.1fM", n / 1e6) : n >= 10000 ? va("%.1fk", n / 1e3) : FmtThousands(n);
}
// ---------------------------------------------------------------------------
// drawing — CLANS (frontend /clans, /clans/<mode>/<slug>)
//
// The directory: header with live counts, 4ON4 / 2ON2, a sidebar (your clan,
// regions) and a grid of clan cards in each clan's own colours. Opening one
// flies its tag tile into the emblem of a hero banner washed in the clan's
// kit colours; the name, stats and info follow, and the roster is dealt in as
// the members' own profile cards (cover, frame, portrait) on plates.

// ezQuake's shirt / pants palette (frontend tokens/qwColors.ts): `swatch` is
// the scoreboard box, `bright` the same hue lifted for accents (16 = black).
static const unsigned qw_swatch[17] = { 0x7b7b7b, 0x533b1b, 0x4f4f73, 0x373707, 0x470000, 0x5f4707, 0x8f4333, 0x7f533f,
                                        0x573743, 0x5f333f, 0x6b5747, 0x2f4337, 0x7b6307, 0x2f2f7f, 0xb7330f, 0x8b0000, 0x000000 };
static const unsigned qw_bright[17] = { 0xb8b8b8, 0xb8833c, 0x7e7eb8, 0xb8b817, 0xb80000, 0xb88a0e, 0xb85642, 0xb8785b,
                                        0xb8748e, 0xb8637a, 0xb8967a, 0x81b897, 0xb8940a, 0x4444b8, 0xb8330f, 0xb80000, 0x6a6a74 };
color_t QwBright(int c, int a) { return QWL_RGB(qw_bright[bound(0, c, 16)], a); }
color_t QwSwatch(int c, int a) { return QWL_RGB(qw_swatch[bound(0, c, 16)], a); }
// A kit colour as a side's light: QwBright, but 16 (no colour) a grey that
// still reads as lit.
color_t QwLight(int c, int a) { return c == 16 ? QWL_RGB(QWL_HEX_KIT_NONE, a) : QwBright(c, a); }
// ---------------------------------------------------------------------------
// a match's sides

qbool SideKits(int top1, int top2)
{
	return top1 >= 0 && top2 >= 0 && top1 != top2;
}

color_t SideLight(int team, int kit, int a)
{
	static const unsigned hex[3] = { QWL_HEX_SIDE_NONE, QWL_HEX_SIDE1, QWL_HEX_SIDE2 };
	if (team < 1 || team > 2) return QWL_RGB(hex[0], a);
	return kit >= 0 ? QwLight(kit, a) : QWL_RGB(hex[team], a);
}

color_t SideSwatch(int team, int kit, int a)
{
	static const unsigned hex[3] = { QWL_HEX_SWATCH_NONE, QWL_HEX_SWATCH1, QWL_HEX_SWATCH2 };
	if (team < 1 || team > 2) return QWL_RGB(hex[0], a);
	return kit >= 0 ? QwSwatch(kit, a) : QWL_RGB(hex[team], a);
}

// ---------------------------------------------------------------------------
// the map shot: a map's screenshot with its scoreboard on it, the web's look

#define SHOT_DARK  (90 / 255.0f)   // the darkening over the art: the board reads over any map
#define SHOT_LOST  0.65f           // a side that lost the map: its swatches this strong

const char *MapShot(const char *map)
{
	const char *pic = va("mapshot/%s", map);
	return UI_PicExists(pic) ? pic : "mapshot/_none";
}

float Draw_ShadowText(float x, float y, qwl_text_t t, float room, const char *s)
{
	qwl_text_t sh = t;
	sh.color = QWL_RGB(HEX_BLACK, 200);
	UI_TextFit(x + 1, y + 1, sh, room, s);
	UI_TextFit(x, y, t, room, s);
	return min(UI_TextWidth(t, s), room);
}

void Draw_FragBox(qwl_rect_t b, int frags, color_t swatch, float a)
{
	float o = PushAlpha(a);
	UI_NineSliceTint(b, WP(3), "rr-white", swatch, 1.0f);
	UI_TextBox(b, TS(F_DISPLAY, b.h * 0.7f, 0.02f, COL_WHITE), HA_CENTER, VA_MIDDLE, va("%d", frags));
	PopAlpha(o);
}

static qwl_text_t ShotName(void)
{
	qwl_text_t t = TLabel(WP(10), QWL_RGB(HEX_WHITE, 230));
	t.track = 0.3f;
	return t;
}

void Draw_MapShot(qwl_rect_t c, const char *map, const char *name)
{
	UI_PicRounded(c, MapShot(map), SHOT_ASPECT, WP(8), 1.0f);
	UI_NineSliceTint(c, WP(8), "rr-white", COL_BLACK, SHOT_DARK);
	if (name) Draw_ShadowText(c.x + WP(14), c.y + WP(12), ShotName(), c.w - WP(44), name);
}

float ShotBoardH(const qwl_shotboard_t *b)
{
	return (b->sides ? 2 * SHOT_ROW + WP(14) : 0) + b->n * SHOT_ROW;
}

// The board: the sides' totals in their swatches (the bigger first) and a
// rule, a team game; then every player by frags, a side that lost the map
// dimmed; names open profiles. Under the shot's name, in the middle of what's
// left of it; from the left, or centred as wide as its longest line.
void Draw_ShotBoard(qwl_rect_t c, const qwl_shotboard_t *b, qbool centred)
{
	qwl_text_t nt = TBody(WP(11.5f), COL_WHITE), st = TLabel(WP(9), QWL_RGB(HEX_WHITE, 215));
	int order[SHOT_LINES], n = min(b->n, SHOT_LINES), k, j;
	float room = c.w - WP(70), bw = c.w - WP(28), x, y, w;
	if (b->winner) UI_Circle(c.x + c.w - WP(16), c.y + WP(12) + UI_CapHeight(ShotName()) / 2, WP(3.5f), b->light[b->winner]);
	if (centred) {   // as wide as its longest line
		bw = 0;
		for (k = 0; k < n; k++) { w = UI_TextWidth(nt, QwPlain(b->lines[k].who)); bw = max(bw, WP(38) + min(w, room)); }
		if (b->sides) for (k = 0; k < 2; k++) if (b->side_name[k]) { w = UI_TextWidth(st, QwPlain(b->side_name[k])); bw = max(bw, WP(42) + min(w, room)); }
	}
	x = centred ? c.x + (c.w - bw) / 2 : c.x + WP(14);
	y = c.y + SHOT_TOP + max(0.0f, (c.h - SHOT_TOP - WP(12) - ShotBoardH(b)) / 2);
	if (b->sides) {
		int first = b->frags[1] > b->frags[0] ? 2 : 1;
		for (k = 0; k < 2; k++) {
			int t = k ? 3 - first : first;
			Draw_FragBox(Rect(x, y + WP(2), WP(34), WP(17)), b->frags[t - 1], b->swatch[t], b->winner && b->winner != t ? SHOT_LOST : 1.0f);
			if (b->side_name[t - 1]) Draw_ShadowText(x + WP(42), y + WP(10) - UI_CapHeight(st) / 2, st, room, QwPlain(b->side_name[t - 1]));
			y += SHOT_ROW;
		}
		UI_Pic(Rect(x, y + WP(6), bw, 1), "line-fade", 0.7f);
		y += WP(14);
	}
	for (k = 0; k < n; k++) {   // by frags
		for (j = k; j > 0 && b->lines[order[j - 1]].frags < b->lines[k].frags; j--) order[j] = order[j - 1];
		order[j] = k;
	}
	for (k = 0; k < n; k++) {
		const qwl_shotline_t *p = &b->lines[order[k]];
		int hit = b->hit && p->username[0] ? b->hit(p->username) : -1;
		nt.color = hit >= 0 && UI_Hover() == hit ? COL_ACCENT_HOT : COL_WHITE;
		Draw_FragBox(Rect(x, y + WP(2), WP(30), WP(17)), p->frags, b->swatch[p->team], b->winner && b->winner != p->team ? SHOT_LOST : 1.0f);
		w = Draw_ShadowText(x + WP(38), y + WP(10) - UI_CapHeight(nt) / 2, nt, room, QwPlain(p->who));
		if (hit >= 0) UI_Region(hit, Rect(x + WP(34), y, w + WP(8), SHOT_ROW));
		y += SHOT_ROW;
	}
}

// A team tag in QW text (colour brackets, numbers, the red half of the
// charset, UTF-8 escapes of it) as plain ASCII for our fonts.
const char *QwPlain(const char *raw)
{
	static char out[4][48];
	static int slot;
	char *o = out[slot = (slot + 1) & 3];
	const unsigned char *s = (const unsigned char *)raw;
	int n = 0;
	while (*s && n < 46) {
		unsigned c = *s++;
		if ((c == 0xC2 || c == 0xC3) && (*s & 0xC0) == 0x80) c = ((c & 0x1F) << 6) | (*s++ & 0x3F);
		if (c >= 128 && c < 256) c -= 128;
		if (c == 16) c = '[';
		else if (c == 17) c = ']';
		else if (c >= 18 && c <= 27) c = '0' + (c - 18);
		if (c >= 32 && c < 127) o[n++] = (char)c;
	}
	o[n] = '\0';
	return o;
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

// ---------------------------------------------------------------------------
// sounds

// Each kind of UI sound on its own channel of the local player (from
// QWL_SND_CHAN, above the game's), so one only ever cuts itself short: S_LocalSound puts every
// sound on the one channel, and the whoosh of a page arriving silenced the
// click that brought it. A map drawn landing rings on under the next: on a
// free channel (0: one that never cuts another).
#define SND_QUEUE_GAIN    4.0f   // the search's sound played this much louder than its file (+12 dB: it's at full scale already; the mixer's 16-bit path takes it unclamped)...
#define SND_VOTE_HIT_GAIN 2.0f   // ...the vote's hit (+6 dB)...
#define SND_REVEAL_GAIN   2.6f   // ...a map drawn landing (+8 dB: its sub takes the file's peak)...
#define SND_REVEAL_LAST_GAIN 3.6f   // ...the last (+11 dB)...
#define SND_ENTER_GAIN    2.0f   // ...ENTERING GAME's hit (+6 dB: an ambient one, its body well under its peak)...
#define SND_HEADROOM      0.9f   // ...at most what keeps its own peak this far under full scale at the player's volume (never under its file's)

void UI_Sound(qwl_snd_t s)
{
	static const char *const names[QWL_SND_COUNT] = {
		[QWL_SND_HOVER] = "qwl/hover.wav", [QWL_SND_TICK] = "qwl/tick.wav", [QWL_SND_CONFIRM] = "qwl/confirm.wav",
		[QWL_SND_BACK] = "qwl/back.wav", [QWL_SND_NOTIFY] = "qwl/notify.wav", [QWL_SND_WHOOSH] = "qwl/whoosh.wav",
		[QWL_SND_CLOCK] = "qwl/clock.wav", [QWL_SND_RISE] = "qwl/rise.wav", [QWL_SND_REVEAL] = "qwl/reveal.wav",
		[QWL_SND_REVEAL_LAST] = "qwl/reveal_last.wav", [QWL_SND_VS] = "qwl/vs.wav",
		[QWL_SND_VS_SIDES] = "qwl/vs_sides.wav", [QWL_SND_QUEUE] = "qwl/queue.wav",
		[QWL_SND_VOICE_VOTE] = "qwl/voice_vote.wav", [QWL_SND_VOTE_HIT] = "qwl/vote_hit.wav",
		[QWL_SND_READY] = "qwl/ready.wav", [QWL_SND_ENTER] = "qwl/enter.wav",
	};
	static const float gain[QWL_SND_COUNT] = {   // (0: as its file)
		[QWL_SND_QUEUE] = SND_QUEUE_GAIN, [QWL_SND_VOTE_HIT] = SND_VOTE_HIT_GAIN, [QWL_SND_REVEAL] = SND_REVEAL_GAIN,
		[QWL_SND_REVEAL_LAST] = SND_REVEAL_LAST_GAIN, [QWL_SND_ENTER] = SND_ENTER_GAIN,
	};
	sfx_t *sfx;
	float vol = 1;
	if (!snd_initialized || !snd_started || s < 0 || s >= QWL_SND_COUNT) return;
	if (gain[s] > 0)   // louder than their files can be, never past full scale
		vol = max(1.0f, min(gain[s], SND_HEADROOM / max(Cvar_Value("volume"), 0.01f)));
	if ((sfx = S_PrecacheSound((char *)names[s])) != NULL) S_StartSound(cl.playernum + 1, s == QWL_SND_REVEAL ? 0 : QWL_SND_CHAN + s, sfx, vec3_origin, vol, 0);
}

// ---------------------------------------------------------------------------
// banners and countdowns (CLANS, TOURNAMENTS, SCHEDULED GAMES)

// A clan's banner, fitted into r (2:3, centred): a gonfalon on a gilt bar,
// the cloth in its shirt colour, its pants colour laid over it in one of four
// heraldic charges (picked by its name), folds and sheen, gilt trim, the tag
// across it.
void Draw_Banner(qwl_rect_t r, const char *name, const char *tag, int top, int bottom, float glow)
{
	unsigned h = 7;
	const char *n;
	qwl_text_t t;
	char tg[8];
	int i, k = 0;
	float bw = min(r.w, r.h * QWL_BANNER_ASPECT);
	r = Rect(r.x + (r.w - bw) / 2, r.y + (r.h - bw * 1.5f) / 2, bw, bw * 1.5f);
	for (n = name; *n; n++) h = h * 31 + (unsigned char)*n;
	if (glow > 0) UI_PicTint(RInset(r, -r.w * 0.6f), "glow-white", QwBright(top, 255), glow);
	UI_Pic(ROffset(r, r.w * 0.04f, r.w * 0.06f), "banner/shadow", 1.0f);
	UI_Pic(r, "banner/bar", 1.0f);
	UI_PicTint(r, "banner/cloth", QwSwatch(top, 255), 1.0f);
	UI_PicTint(r, va("banner/pat%u", h % 4), QwBright(bottom, 255), 0.75f);
	UI_Pic(r, "banner/folds", 0.9f);
	UI_PicTint(r, "banner/sheen", COL_WHITE, 0.22f);
	UI_PicTint(r, "banner/trim", COL_GILT, 0.95f);
	// the tag: the clan's own (colour codes stripped), else its initials
	tag = QwPlain(tag && tag[0] ? tag : name);
	for (i = 0; tag[i] && k < 4; i++) if (isalnum((unsigned char)tag[i])) tg[k++] = toupper((unsigned char)tag[i]);
	tg[k] = '\0';
	t = TS(F_DISPLAY, r.w * (k > 2 ? 0.32f : 0.4f), 0.02f, COL_WHITE);
	if (UI_TextWidth(t, tg) > r.w * 0.66f) t.px *= r.w * 0.66f / UI_TextWidth(t, tg);   // inside the trim
	if (t.px < 9) return;   // too small to read (the font has a floor): the banner alone, its name is beside it
	UI_TextBox(Rect(r.x, r.y + r.h * 0.2f + 1, r.w, r.h * 0.4f), TS(F_DISPLAY, t.px, 0.02f, QWL_RGB(HEX_BLACK, 170)), HA_CENTER, VA_MIDDLE, tg);
	UI_TextBox(Rect(r.x, r.y + r.h * 0.2f, r.w, r.h * 0.4f), t, HA_CENTER, VA_MIDDLE, tg);
}

// Big countdown tiles: DD HH MM SS, each on dark glass, a label under it, the
// new figure rolling in. Each `set` (QWL_COUNT_*) keeps its own roll.
void Draw_CountTiles(int set, float cx, float y, double when, float tw, float th)
{
	static int last[QWL_COUNT_SETS][4], prev[QWL_COUNT_SETS][4];
	static qbool armed[QWL_COUNT_SETS];
	static double changed[QWL_COUNT_SETS][4];
	double left = when - (double)time(NULL);
	int v[4], i;
	static const char *labs[4] = { "DAYS", "HOURS", "MINUTES", "SECONDS" }, *shorts[4] = { "DAYS", "HRS", "MIN", "SEC" };
	const char *lab;
	float gap = tw * 0.16f, x = cx - (4 * tw + 3 * gap) / 2;
	if (!armed[set]) { memset(last[set], -1, sizeof(last[set])); armed[set] = true; }
	if (left < 0) left = 0;
	v[0] = (int)(left / 86400); left -= v[0] * 86400.0;
	v[1] = (int)(left / 3600); left -= v[1] * 3600.0;
	v[2] = (int)(left / 60); v[3] = (int)left - v[2] * 60;
	for (i = 0; i < 4; i++) {
		qwl_rect_t t = Rect(x + i * (tw + gap), y, tw, th), face = Rect(t.x, t.y + th * 0.06f, t.w, t.h * 0.7f);
		qwl_text_t d = TS(F_DISPLAY, th * 0.5f, 0.02f, i == 3 ? COL_ACCENT_HOT : COL_WHITE), l = TLabel(th * 0.12f, COL_FG_DIM);
		float u;
		if (v[i] != last[set][i]) { prev[set][i] = last[set][i] < 0 ? v[i] : last[set][i]; last[set][i] = v[i]; changed[set][i] = curtime; }
		u = EaseOutQuint(Clamp01((float)(curtime - changed[set][i]) / 0.35f));
		l.track = 0.3f;
		// the label fits its tile (text has a floor size): tighter, then short
		if (UI_TextWidth(l, labs[i]) > tw * 0.92f) l.track = 0.12f;
		lab = UI_TextWidth(l, labs[i]) > tw * 0.92f ? shorts[i] : labs[i];
		UI_NineSlice(t, th * 0.14f, "rr-ink", 0.78f);
		UI_NineSlice(t, th * 0.14f, i == 3 ? "rim-accent" : "rim-strong", i == 3 ? 0.6f : 1.0f);
		// the new figure rolls down into place, the old one rolls out below
		UI_ClipBegin(face);
		if (u < 1) UI_TextBox(ROffset(face, 0, face.h * u), d, HA_CENTER, VA_MIDDLE, va("%02d", prev[set][i]));
		UI_TextBox(ROffset(face, 0, -face.h * (1 - u)), d, HA_CENTER, VA_MIDDLE, va("%02d", v[i]));
		UI_ClipEnd();
		UI_Fill(Rect(t.x + th * 0.14f, t.y + t.h * 0.42f, t.w - th * 0.28f, 1), QWL_RGB(HEX_BLACK, 110));   // the flap's seam
		UI_TextBox(Rect(t.x, t.y + t.h - th * 0.27f, t.w, 0), l, HA_CENTER, VA_TOP, lab);
		if (i < 3) UI_TextBox(Rect(t.x + t.w, t.y + th * 0.06f, gap, t.h * 0.7f), TS(F_DISPLAY, th * 0.34f, 0, COL_FG_FAINT), HA_CENTER, VA_MIDDLE, ":");
	}
}

// ---------------------------------------------------------------------------
// prefetch, live-reload state

// More of a scrolled page below: its bottom edge fades out above the footer.
void Draw_ScrollShade(const qwl_scroll_t *s, float x, float w)
{
	if (s->max > 0) UI_Pic(Rect(x, PAGE_BOTTOM - 48, w, 48), "shade-bottom", 0.85f);
}

// A name under the pointer is a profile about to be opened: fetch it now, and
// start its cover and frame (stills and streams) from what the screen already
// knows of them — then from the profile once it's in — so the page opens
// with them already playing.
void Prefetch_Player(const char *who)
{
	char cover[32], frame[32];
	int sd;
	if (!who || !who[0]) return;
	if ((sd = Seed_Find(who)) >= 0) {
		const char *cv = seeds[sd].cover[0] ? seeds[sd].cover : "cover-2";
		UI_Warm(va("covers/%s", cv), va("cover-%s", cv));
		if (!strncmp(seeds[sd].frame, "frame-", 6)) UI_Warm(va("frames/%s", seeds[sd].frame), seeds[sd].frame);
	}
	if (QWL_API_ProfilePrefetch(who, cover, frame, sizeof(cover))) {
		const char *cv = cover[0] ? cover : "cover-2";
		UI_Warm(va("covers/%s", cv), va("cover-%s", cv));
		if (!strncmp(frame, "frame-", 6)) UI_Warm(va("frames/%s", frame), frame);
	}
}

void Persist_Var(qwl_persist_t *p, const char *name, void *v, size_t size)
{
	if (p->pass == 0) {
		while (*name) p->sig = p->sig * 33 + (unsigned char)*name++;
		p->sig = p->sig * 33 + (unsigned)size;
		return;
	}
	if (p->n + size <= p->cap) {
		if (p->save) memcpy(p->buf + p->n, v, size);
		else memcpy(v, p->buf + p->n, size);
	}
	p->n += size;
}

// ---------------------------------------------------------------------------
// a season picker's options

void Season_Options(qwl_season_opts_t *o, const qwl_season_t *now)
{
	static qwl_seasons_t all;   // a snapshot: QWLA_CacheGet copies only what's newer
	int i, n = 0;
	qbool any_on = false;
	QWL_API_Seasons(&all);
	if (all.gen == o->gen && now->number == o->now && o->n) return;
	o->gen = all.gen;
	o->now = now->number;
	o->live = 0;
	for (i = 0; i < all.count; i++) {
		any_on |= all.items[i].active;
		if (all.items[i].active && !o->live) o->live = all.items[i].id;
	}
	if (all.count && !any_on) {
		o->ids[n] = 0;
		strlcpy(o->labels[n++], "CURRENT", sizeof(o->labels[0]));
	}
	for (i = 0; i < all.count && n < SEASON_OPTS; i++, n++) {
		o->ids[n] = all.items[i].active ? 0 : all.items[i].id;
		snprintf(o->labels[n], sizeof(o->labels[n]), "SEASON %d", all.items[i].number);
	}
	o->listed = n > 0;
	if (!n) {
		o->ids[0] = 0;
		snprintf(o->labels[0], sizeof(o->labels[0]), now->number > 0 ? "SEASON %d" : "SEASON", now->number);
		n = 1;
	}
	for (i = 0; i < n; i++) o->shown[i] = o->labels[i];
	o->n = n;
}

int Season_Index(const qwl_season_opts_t *o, int id)
{
	int i;
	for (i = 0; i < o->n; i++) if (o->ids[i] == id) return i;
	return -1;
}

void Season_Keep(const qwl_season_opts_t *o, int *id)
{
	if (o->listed && Season_Index(o, *id) < 0) *id = 0;
}

// ---------------------------------------------------------------------------
// a fetch not in yet: on its way, or failed

#define FETCH_SHOW   0.15   // a loader shows only once a fetch has taken this long (a quick answer never flashes one)...
#define FETCH_IN     0.25   // ...fading in over this...
#define FETCH_SLOW   5.0    // ...and says the server's slow once it's taken this long
#define FETCH_GAP    0.5    // not drawn for this long: a wait drawn again is a new one
#define FETCH_CLOCKS 8
#define FETCH_FULL   WP(240)   // the full failed panel's height (emblem to its note): a box this tall takes it; a smaller one, a line or two
#define FETCH_ICON   WP(36)    // the full panel's emblem: its disc's radius
#define FETCH_RETRIED 0.9      // TRY AGAIN pressed: the spinner this long, whatever comes back meanwhile

TRANSIENT static struct { char what[40]; double since, seen; } fetch_clock[FETCH_CLOCKS];
TRANSIENT static double fetch_retried = -1000;   // when TRY AGAIN was last pressed
TRANSIENT static double fetch_ids_at;             // the frame Fetch_RetryId last handed ids out in...
TRANSIENT static int    fetch_ids_n;              // ...and how many

int Fetch_RetryId(void)
{
	if (UI_Now() != fetch_ids_at) { fetch_ids_at = UI_Now(); fetch_ids_n = 0; }
	return HIT_RETRY0 + (fetch_ids_n < HIT_RETRY_LAST - HIT_RETRY0 ? fetch_ids_n++ : HIT_RETRY_LAST - HIT_RETRY0);
}

void Fetch_Retry(void)
{
	fetch_retried = UI_Now();
	QWL_API_RetryNow();
}

// How long what's been on its way, as drawn: since it was first drawn
// loading without a break.
static double Fetch_Waited(const char *what)
{
	double now = UI_Now();
	int i, pick = 0;
	for (i = 0; i < FETCH_CLOCKS; i++) {
		if (!strcmp(fetch_clock[i].what, what)) { pick = i; break; }
		if (fetch_clock[i].seen < fetch_clock[pick].seen) pick = i;
	}
	if (i == FETCH_CLOCKS || now - fetch_clock[pick].seen > FETCH_GAP) {
		strlcpy(fetch_clock[pick].what, what, sizeof(fetch_clock[0].what));
		fetch_clock[pick].since = now;
	}
	fetch_clock[pick].seen = now;
	return now - fetch_clock[pick].since;
}

static void Fetch_Loading(qwl_rect_t r, const char *what)
{
	double waited = Fetch_Waited(what), shown = UI_Now() - fetch_retried < FETCH_RETRIED ? max(waited, FETCH_SHOW + FETCH_IN) : waited;   // asked for: shown at once
	float a = Clamp01((float)((shown - FETCH_SHOW) / FETCH_IN)), old, cx = r.x + r.w / 2, cy = r.y + r.h / 2;
	qbool slow = waited > FETCH_SLOW;
	qwl_text_t t = TLabel(WP(11), COL_FG_DIM), s = TBody(WP(12.5f), COL_FG_DIM);
	if (a <= 0) return;
	old = PushAlpha(a);
	t.track = 0.3f;
	if (r.h >= FETCH_FULL / 2) {   // the spinner over what's coming; slow, that the server is
		float top = cy - WP(slow ? 44 : 32);
		Draw_Spinner(cx, top + WP(16), WP(16));
		UI_TextBox(Rect(r.x, top + WP(46), r.w, 0), t, HA_CENTER, VA_TOP, va("LOADING %s", what));
		if (slow) UI_TextBox(Rect(r.x, top + WP(68), r.w, 0), s, HA_CENTER, VA_TOP, "The server is slow to answer. Still trying...");
	}
	else {   // a line: the spinner beside it
		const char *say = slow ? "STILL LOADING  -  THE SERVER IS SLOW" : va("LOADING %s", what);
		float tw = UI_TextWidth(t, say), x = cx - (tw + WP(30)) / 2;
		Draw_Spinner(x + WP(10), cy, WP(10));
		UI_TextBox(Rect(x + WP(30), r.y, tw, r.h), t, HA_LEFT, VA_MIDDLE, say);
	}
	PopAlpha(old);
}

static void Fetch_Failed(qwl_rect_t r, const char *what, const char *error)
{
	qbool off = QWL_API_Offline();
	const char *title = off ? "CAN'T REACH QWLEAGUE" : va("COULDN'T LOAD %s", what), *icon = off ? "icon-offline" : "icon-alert";
	float cx = r.x + r.w / 2, cy = r.y + r.h / 2;
	qwl_text_t k = TLabel(WP(11), COL_LOSS);
	int retry = Fetch_RetryId();
	k.track = 0.25f;
	if (r.h >= FETCH_FULL) {   // the emblem, what failed, why, and the way to try again
		qwl_text_t h = THead(WP(24), COL_WHITE), b = TBody(WP(14), COL_FG_2), n = TLabel(WP(9), COL_FG_DIM);
		float y = cy - FETCH_FULL / 2, ic = y + FETCH_ICON;
		h.track = 0.06f;
		n.track = 0.3f;
		UI_PicTint(RCentered(Rect(cx, ic, 0, 0), FETCH_ICON * 5, FETCH_ICON * 5), "glow-white", COL_LOSS, 0.18f);
		UI_Circle(cx, ic, FETCH_ICON, HexMix(QWL_HEX_LOSS, QWL_HEX_BG, 0.82f));
		UI_PicTint(RCentered(Rect(cx, ic, 0, 0), FETCH_ICON, FETCH_ICON), icon, COL_LOSS, 1.0f);
		y = ic + FETCH_ICON + WP(18);
		UI_TextBox(Rect(r.x, y, r.w, 0), h, HA_CENTER, VA_TOP, title);
		y += WP(36);
		y += UI_ParagraphCentred(cx, y, b, min(r.w - WP(40), WP(460)), WP(19), 2, error[0] ? error : "Something went wrong on the way.");
		UI_Button(retry, Rect(cx - WP(80), y + WP(14), WP(160), WP(38)), BTN_MUTED, "TRY AGAIN", 0);
		UI_TextBox(Rect(r.x, y + WP(62), r.w, 0), n, HA_CENTER, VA_TOP, "OR WAIT: IT TRIES AGAIN BY ITSELF");
	}
	else {   // a line (a second for why, when there's room): the emblem, what failed, TRY AGAIN beside it
		qwl_text_t link = TLabel(WP(11), UI_Hover() == retry ? COL_WHITE : COL_ACCENT);
		const char *again = "TRY AGAIN";
		qbool two = r.h >= WP(64) && error[0];
		float tw = UI_TextWidth(k, title), lw, x, ly = two ? cy - WP(12) : cy;
		link.track = 0.25f;
		lw = UI_TextWidth(link, again);
		x = cx - (WP(24) + tw + WP(18) + lw) / 2;
		UI_PicTint(RCentered(Rect(x + WP(8), ly, 0, 0), WP(16), WP(16)), icon, COL_LOSS, 1.0f);
		UI_TextBox(Rect(x + WP(24), ly - WP(10), tw, WP(20)), k, HA_LEFT, VA_MIDDLE, title);
		UI_TextBox(Rect(x + WP(24) + tw + WP(18), ly - WP(10), lw, WP(20)), link, HA_LEFT, VA_MIDDLE, again);
		UI_Region(retry, Rect(x + WP(24) + tw + WP(10), ly - WP(14), lw + WP(16), WP(28)));
		if (two) UI_ParagraphCentred(cx, ly + WP(16), TBody(WP(12), COL_FG_DIM), r.w - WP(24), WP(16), 1, error);
	}
}

void Draw_Fetch(qwl_rect_t r, qwl_ladder_state_t state, const char *what, const char *error)
{
	if (state == QWL_LADDER_FAILED && UI_Now() - fetch_retried < FETCH_RETRIED) Fetch_Loading(r, what);   // just asked again: it's on its way
	else if (state == QWL_LADDER_FAILED) Fetch_Failed(r, what, error);
	else if (state != QWL_LADDER_READY) Fetch_Loading(r, what);
}

void Draw_EmptyPanel(qwl_rect_t r, const char *title, const char *line, int button, const char *label)
{
	qwl_text_t h = THead(WP(30), COL_WHITE), b = TBody(WP(13), COL_FG_DIM);
	UI_NineSlice(r, WP(14), "rr-surface-grad", 1.0f);
	UI_PicTint(Rect(r.x + r.w * 0.2f, r.y - WP(60), r.w * 0.6f, WP(300)), "glow-white", COL_ACCENT, 0.08f);
	UI_NineSlice(r, WP(14), "rim-border", 0.8f);
	UI_TextBox(Rect(r.x, r.y + WP(64), r.w, 0), h, HA_CENTER, VA_TOP, title);
	UI_TextBox(Rect(r.x, r.y + WP(64) + UI_CapHeight(h) + WP(16), r.w, 0), b, HA_CENTER, VA_TOP, line);
	UI_Button(button, Rect(r.x + r.w / 2 - WP(100), r.y + WP(160), WP(200), WP(48)), BTN_PRIMARY, label, 0);
}

#define MODE_ART_X 0.42f   // a mode's art on a tile: from this far across it to its right edge

void Draw_ModeArtRight(int base, qwl_rect_t r, qwl_rect_t clip, float t, qbool idle)
{
	Match_DrawModeArt(base, clip, Rect(r.x + r.w * MODE_ART_X, r.y, r.w * (1 - MODE_ART_X), r.h), t, idle);
}

// ---------------------------------------------------------------------------
// the facets: the low-poly pattern (stage-poly) the profile's ranking tile and
// rank plates and the match report's head lie on, its facets lighting in waves

#define FACET_WAVE_A      0.4f   // a facet lit: added in its colour this strongly at most...
#define FACET_WAVE_EVERY  2.5f   // ...a wave setting off this often (seconds)...
#define FACET_WAVE_CROSS  4.0f   // ...taking this long across it...
#define FACET_UP          0.8f   // ...a facet it reaches easing up over this...
#define FACET_DOWN        1.6f   // ...and down over this...
#define FACET_ODDS        0.5f   // ...about this many of them (each wave its own pick)

qwl_rect_t FacetArt(float x, float y, float w)
{
	return Rect(x, y, w, w / QWL_FACETS_ASPECT);
}

// The ranking tile's facets lighting in waves, drawn live (never a loop):
// waves setting off from the top left every FACET_WAVE_EVERY, crossing to the
// bottom right; as one reaches a facet, the facet may light (each wave its
// own pick and strength), easing up, then slowly down; as the pattern, fading
// down the tile (fade: out to the right, 1, or the left, -1, as well). Added in
// its colour over the still pattern (art), cut to clip.
void Draw_FacetWaves(qwl_rect_t clip, qwl_rect_t art, color_t c, int fade)
{
	double now = UI_Now();
	int i, j, j0, back = (int)((FACET_UP + FACET_DOWN) / FACET_WAVE_EVERY) + 1;
	UI_ClipBegin(clip);
	UI_BlendAdd();
	for (i = 0; i < QWL_FACETS; i++) {
		const qwl_facet_t *f = &qwl_facets[i];
		double since = now - f->diag * FACET_WAVE_CROSS;   // the waves reach it this much later than they set off
		float v = 0;
		j0 = (int)floor(since / FACET_WAVE_EVERY);
		for (j = j0 - back; j <= j0; j++) {
			float s = (float)(since - j * FACET_WAVE_EVERY), e;   // since wave j reached it
			float lit;
			int k = 2 * j * QWL_FACETS + i;   // wave j's two picks for facet i: whether it lights, how bright
			if (s < 0 || s >= FACET_UP + FACET_DOWN || Hash01(k) >= FACET_ODDS) continue;
			e = s < FACET_UP ? s / FACET_UP : 1 - (s - FACET_UP) / FACET_DOWN;
			lit = e * e * (3 - 2 * e) * (0.45f + 0.55f * Hash01(k + QWL_FACETS));
			v = max(v, lit);
		}
		v *= f->fade;
		if (fade) {   // how far across the clip it sits: out toward the fading side
			float at = (art.x + (f->x + QWL_FACET_W / 2) * art.w - clip.x) / clip.w;
			v *= max(0.0f, fade > 0 ? 1 - at : at);
		}
		if (v > 0.01f)
			UI_SpriteTint(Rect(art.x + f->x * art.w, art.y + f->y * art.h, QWL_FACET_W * art.w, QWL_FACET_H * art.h),
			              "stage-poly-facets", i, QWL_FACET_COLS, QWL_FACETS, c, FACET_WAVE_A * v);
	}
	UI_BlendNormal();
	UI_ClipEnd();
}

#define FACET_BAND_STEP  0.01f     // a facet band fades out in strips, each this much fainter...
#define FACET_BAND_STRIPS 24       // ...this many at most...
#define FACET_BAND_WAVES 0.15f     // ...its waves only from this alpha (fainter, they'd hardly show for their cost)...
#define FACET_BAND_REF   0.3f      // ...and at full strength from this one

// (The pattern tile wide, side by side from the strong end; 0: as wide as r.)
static qwl_rect_t FacetTile(qwl_rect_t r, float tw, int fade, int k)
{
	return FacetArt(fade < 0 ? r.x + r.w - (k + 1) * tw : r.x + k * tw, r.y, tw);
}

// Each strip (counted from the strong end) draws only the tiles it crosses.
void Draw_FacetBand(qwl_rect_t r, color_t c, float alpha, int fade, float tile)
{
	float tw = tile > 0 ? tile : r.w, sw, o;
	int s, k, n = (int)ceil(r.w / tw - 0.001f), strips = fade ? bound(2, (int)ceil(alpha / FACET_BAND_STEP), FACET_BAND_STRIPS) : 1;
	sw = r.w / strips;
	for (s = 0; s < strips; s++) {
		float a = fade ? alpha * (1 - (s + 0.5f) / strips) : alpha;
		UI_ClipBegin(Rect(fade < 0 ? r.x + r.w - (s + 1) * sw : r.x + s * sw, r.y, sw, r.h));
		for (k = (int)(s * sw / tw); k < n && k * tw < (s + 1) * sw; k++) UI_PicTint(FacetTile(r, tw, fade, k), "stage-poly", c, a);
		UI_ClipEnd();
	}
	if (alpha < FACET_BAND_WAVES) return;
	o = PushAlpha(min(1.0f, alpha / FACET_BAND_REF));
	for (k = 0; k < n; k++) Draw_FacetWaves(r, FacetTile(r, tw, fade, k), c, fade);
	PopAlpha(o);
}

/*
QWLeague screen — shared helpers: easing, alpha, formatting, tiers, flags, panel titles, QW colours, player looks.
*/

#include "qwl_menu.h"

#define COL_SURFACE_HI    QWL_RGB(0x1b1b22, 255)
#define COL_TIER_SILVER   QWL_RGB(QWL_HEX_TIER_SILVER, 255)
#define COL_TIER_PLAT     QWL_RGB(QWL_HEX_TIER_PLATINUM, 255)

const qwl_mode_t qwl_mock_modes[] = {
	{ "1on1",   "1on1",      "The classic duel - Bo3",                 "tile-1on1",   1, false, 1834, 12, 0 },
	{ "aim",    "Aim",       "dmm4 duel - 3-minute maps - Bo3",        "tile-aim",    1, false, 1790, 21, 0 },
	{ "2on2",   "2on2",      "Auto-filled duos - Bo3",                 "tile-2on2",   2, false, 1710, 40, 0 },
	{ "4on4",   "4on4",      "Auto-filled teams - Bo3",                "tile-4on4",   4, false, 1655, 77, 0 },
	{ "4on4x",  "4on4 X",    "Auto-filled teams - custom maps - Bo3",  "tile-4on4x",  4, false, 1640, 80, 0 },
	{ "2on2at", "2on2 Team", "Arranged team duos - Bo3",               "tile-2on2at", 2, true,  1690, 31, 0 },
	{ "4on4at", "4on4 Team", "Arranged team warfare - Bo3",            "tile-4on4at", 4, true,  1702, 18, 0 },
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
#define QWL_LADDER 25
#define QWL_ME_RANK 12



qwl_seed_t seeds[SEEDS];
static int seed_next;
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
float TextWidth(float px, const char *str) { return UI_TextWidth(TBody(px, 0), str); }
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

// The tier FX recipes, white-to-tier ramps filled in per draw. Sizes are in
// badge widths, about the badge's centre.
static const qwl_fx_t tier_pulse = {
	"fx-ring", FX_POINT, 0, 0, 0.55f, 1, 1.8f, 0, 0, 0, 0, 0, 0, 0, 0.9f, 1.6f, 0, 0, 0, 0, 0, 0.5f, false
};
static const qwl_fx_t tier_embers = {
	"fx-dot", FX_HEX, 0.40f, 0.46f, 16, 6, 1.5f, 0.5f, 0.22f, 0.1f, 270, 30, -0.12f, 0.4f, 0.13f, 0.03f, 0, 40, 60, 0, 0, 0.95f, false
};
static const qwl_fx_t tier_sparks = {
	"fx-spark", FX_RING, 0.34f, 0.42f, 5, 0, 0.45f, 0.15f, 1.1f, 0.35f, FX_OUTWARD, 12, 0.6f, 2.8f, 0.05f, 0.02f, 0.11f, 0, 0, 0, 0, 1.0f, false
};
static const qwl_fx_t tier_shards = {
	"fx-shard", FX_HEX, 0.48f, 0.54f, 2.5f, 2, 1.8f, 0.4f, 0.12f, 0.05f, FX_OUTWARD, 20, 0, 0.5f, 0.11f, 0.05f, 0, 70, 50, 0, 0, 0.8f, false
};

void Draw_TierFX(qwl_rect_t r, int ti, int id, qbool front)
{
	const qwl_look_t *L = LookFor(tiers[ti].name);
	float cx = r.x + r.w / 2, cy = r.y + r.h / 2, sz = r.w;
	int hot = (int)tiers[ti].hex;
	qwl_fx_t fx;

	if (!L) return;
	if (!front) {
		fx = tier_pulse; fx.col0 = fx.col1 = hot;
		FX_Emit(id, &fx, cx, cy, sz, 1.0f);
		return;
	}
	fx = tier_embers; fx.col0 = 0xffd0a0; fx.col1 = hot;
	FX_Emit(id + 1, &fx, cx, cy, sz, 1.0f);
	fx = tier_sparks; fx.col0 = 0xffffff; fx.col1 = hot;
	FX_Emit(id + 2, &fx, cx, cy, sz, 1.0f);
	fx = tier_shards; fx.col0 = 0xffe8e0; fx.col1 = hot;   // crystal flakes shed by the rim
	FX_Emit(id + 3, &fx, cx, cy, sz, 1.0f);
	// lightning: now and then an arc crackles along the rim, corner to corner
	{
		double gap = 1.2 + L->glint_gap * 0.3, t = curtime;
		int n = (int)floor(t / gap);
		float ph = (float)(t - n * gap);
		if (ph < 0.28f) {
			int a = (int)(Hash01(n * 3 + 1) * 6), b = a + 2;
			float ra = sz * 0.47f, a0 = (a * 60 - 90) * (float)M_PI / 180, a1 = (b * 60 - 90) * (float)M_PI / 180;
			float flick = (ph < 0.04f || (ph > 0.12f && ph < 0.16f)) ? 1.0f : 0.55f;   // strike, dip, restrike
			FX_Bolt(cx + cosf(a0) * ra, cy + sinf(a0) * ra, cx + cosf(a1) * ra, cy + sinf(a1) * ra,
			        sz * 0.03f, hot, flick * (1 - ph / 0.28f * 0.6f), n);
		}
	}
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
	return (float)min(curtime - t0, (double)PageClock());
}

float HeaderIn(int i, float step, float dur)
{
	return Stagger(PageClock(), i, step, dur);
}
float PushAlpha(float a) { return Draw_MultiplyOverallAlpha(a); }
void  PopAlpha(float old) { Draw_SetOverallAlpha(old); }
static const char *known_flags[] = { "se", "fi", "dk", "no", "is", "nl", "de", "ru", "ee", "lt", "hu", "at", "pl", "ua", "fr", "it", "be", "ie" };
// A small flag (or the country code when we have no art); returns its width.
float Draw_Flag(float x, float cy, const char *cc)
{
	char lc[4] = { 0 };
	int i;
	if (!cc || !cc[0]) return 0;
	for (i = 0; i < 2 && cc[i]; i++) lc[i] = (char)tolower((unsigned char)cc[i]);
	for (i = 0; i < (int)(sizeof(known_flags) / sizeof(known_flags[0])); i++) {
		if (!strcmp(lc, known_flags[i])) {
			UI_Pic(Rect(x, cy - 5.5f, 17.6f, 11), va("flag-%s", lc), 1.0f);
			return 17.6f;
		}
	}
	{
		qwl_text_t t = TLabel(7, COL_FG_DIM);
		float w = UI_TextWidth(t, UI_Upper(cc)) + 8;
		UI_NineSlice(Rect(x, cy - 6, w, 12), 3, "rr-surface-3", 1.0f);
		UI_TextBox(Rect(x, cy - 6, w, 12), t, HA_CENTER, VA_MIDDLE, UI_Upper(cc));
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

// Whether the signed-in player wears the item now.
qbool Item_Equipped(const qwl_item_t *it)
{
	qwl_me_t me = QWL_API_Me();
	const char *cur = it->kind == QWL_KIND_COVER ? me.cover_id : it->kind == QWL_KIND_FRAME ? me.frame_id : me.avatar_id;
	return cur[0] && !strcmp(cur, it->id);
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
void Draw_PanelHead(qwl_rect_t r, const char *title, const char *hint)
{
	Draw_PanelTitle(r.x + WP(20), r.y + WP(20), title);
	if (hint && hint[0]) {
		qwl_text_t h = TLabel(WP(8.5f), COL_FG_FAINT);
		h.track = 0.3f;
		UI_TextBox(Rect(r.x, r.y + WP(22), r.w - WP(20), 0), h, HA_RIGHT, VA_TOP, hint);
	}
	UI_Fill(Rect(r.x + WP(20), r.y + WP(48), r.w - WP(40), 1), COL_RULE);
}
// Placings: gold, silver, bronze; everyone else `rest`.
color_t RankColor(int rank, color_t rest)
{
	return rank == 1 ? COL_GOLD : rank == 2 ? COL_SILVER : rank == 3 ? COL_BRONZE : rest;
}

// Item rarity (common, rare, epic, legendary, mythic), as the web's palette.
color_t RarityColor(int rarity, int a)
{
	static const unsigned hex[5] = { 0x8b929c, 0x3b9dff, 0xb06bff, 0xf5b21a, 0xff4133 };
	return QWL_RGB(hex[bound(0, rarity, 4)], a);
}

// A panel: the surface and its head.
void Draw_Panel(qwl_rect_t r, const char *title, const char *hint)
{
	UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
	Draw_PanelHead(r, title, hint);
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
// click that brought it.
void UI_Sound(qwl_snd_t s)
{
	static const char *const names[QWL_SND_COUNT] = {
		[QWL_SND_HOVER] = "qwl/hover.wav", [QWL_SND_TICK] = "qwl/tick.wav", [QWL_SND_CONFIRM] = "qwl/confirm.wav",
		[QWL_SND_BACK] = "qwl/back.wav", [QWL_SND_NOTIFY] = "qwl/notify.wav", [QWL_SND_WHOOSH] = "qwl/whoosh.wav",
	};
	sfx_t *sfx;
	if (!snd_initialized || !snd_started || s < 0 || s >= QWL_SND_COUNT) return;
	if ((sfx = S_PrecacheSound((char *)names[s])) != NULL) S_StartSound(cl.playernum + 1, QWL_SND_CHAN + s, sfx, vec3_origin, 1, 0);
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
	UI_TextBox(Rect(r.x, r.y + r.h * 0.2f + 1, r.w, r.h * 0.4f), TS(F_DISPLAY, t.px, 0.02f, QWL_RGB(0x000000, 170)), HA_CENTER, VA_MIDDLE, tg);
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
	static const char *labs[4] = { "DAYS", "HOURS", "MINUTES", "SECONDS" };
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
		UI_NineSlice(t, th * 0.14f, "rr-ink", 0.78f);
		UI_NineSlice(t, th * 0.14f, i == 3 ? "rim-accent" : "rim-strong", i == 3 ? 0.6f : 1.0f);
		// the new figure rolls down into place, the old one rolls out below
		UI_ClipBegin(face);
		if (u < 1) UI_TextBox(ROffset(face, 0, face.h * u), d, HA_CENTER, VA_MIDDLE, va("%02d", prev[set][i]));
		UI_TextBox(ROffset(face, 0, -face.h * (1 - u)), d, HA_CENTER, VA_MIDDLE, va("%02d", v[i]));
		UI_ClipEnd();
		UI_Fill(Rect(t.x + th * 0.14f, t.y + t.h * 0.42f, t.w - th * 0.28f, 1), QWL_RGB(0x000000, 110));   // the flap's seam
		UI_TextBox(Rect(t.x, t.y + t.h - th * 0.27f, t.w, 0), l, HA_CENTER, VA_TOP, labs[i]);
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

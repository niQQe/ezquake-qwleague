/*
QWLeague screen — ranks and rarities: the tiers by points and their badge
with its aura, placings' colours, an item's rarity. Siblings:
qwl_menu_common.c and the rest qwl_menu.h lists.
*/

#include "qwl_menu.h"

// Highest first. Challenger ("Eternal") is backend-assigned, never reached
// by points here.
const qwl_tier_def_t tiers[] = {
	{ 0x7fffffff, "challenger",  "ETERNAL",     QWL_HEX_TIER_CHALLENGER },
	{ 1850,       "grandmaster", "GRANDMASTER", QWL_HEX_TIER_GRANDMASTER },
	{ 1750,       "master",      "MASTER",      QWL_HEX_TIER_MASTER },
	{ 1650,       "diamond",     "DIAMOND",     QWL_HEX_TIER_DIAMOND },
	{ 1550,       "platinum",    "PLATINUM",    QWL_HEX_TIER_PLATINUM },
	{ 1400,       "gold",        "GOLD",        QWL_HEX_TIER_GOLD },
	{ 1250,       "silver",      "SILVER",      QWL_HEX_TIER_SILVER },
	{ 0,          "bronze",      "BRONZE",      QWL_HEX_TIER_BRONZE },
};
#define TIERS ((int)(sizeof(tiers) / sizeof(tiers[0])))

// The tier for points `elo`; qwl_tier_preview (dev / showcase) shows another
// ("diamond", "master", "grandmaster", "challenger", ...), empty the real one.
int TierFor(int elo)
{
	int i;
	if (qwl_tier_preview.string[0]) {
		for (i = 0; i < TIERS; i++) {
			if (!strcasecmp(qwl_tier_preview.string, tiers[i].name)) return i;
		}
	}
	for (i = 0; i < TIERS; i++) {
		if (elo >= tiers[i].min) return i;
	}
	return TIERS - 1;
}

// Tier by points, ignoring qwl_tier_preview (other players' rows).
int TierByElo(int elo)
{
	int i;
	for (i = 1; i < TIERS; i++) {
		if (elo >= tiers[i].min) return i;
	}
	return TIERS - 1;
}

// ---------------------------------------------------------------------------
// tier badge + aura — the web's RankBadgeAura (frontend/src/lib/fx/rankAura.ts)
// for Diamond and up: a breathing hollow halo, a slow ray fan, a sheen sweeping
// inside the medallion, rim glints and rising motes. Every aura tier has every
// part; they differ only in how loud each one is (LOOKS, same numbers as web).

typedef struct { const char *tier; int motes; float sheen_gap, sheen_alpha, rays, bloom, glint_gap; } qwl_look_t;

static const qwl_look_t looks[] = {
	{ "diamond",     14, 4.4f, 0.62f, 0.055f, 0.18f, 3.0f },
	{ "master",      17, 4.0f, 0.70f, 0.070f, 0.21f, 2.6f },
	{ "grandmaster", 20, 3.5f, 0.78f, 0.085f, 0.24f, 2.2f },
	{ "challenger",  24, 3.0f, 0.88f, 0.100f, 0.28f, 1.8f },
};

static const qwl_look_t *LookFor(const char *tier)
{
	int i;
	for (i = 0; i < (int)(sizeof(looks) / sizeof(looks[0])); i++) {
		if (!strcmp(looks[i].tier, tier)) return &looks[i];
	}
	return NULL; // Platinum and below: plain medallion
}

void Draw_TierBadge(qwl_rect_t r, int ti, qbool aura)
{
	const char *name = tiers[ti].name;
	const qwl_look_t *L = aura ? LookFor(name) : NULL;
	float cx = r.x + r.w / 2, cy = r.y + r.h / 2, sz = r.w;
	double t = UI_AnimTime();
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
			UI_Pic(Rect(cx + cosf(ang) * rad - g / 2, cy + sinf(ang) * rad - g / 2, g, g), "glint", 0.95f);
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

// ---------------------------------------------------------------------------
// placings, records and rarities

// Placings: gold, silver, bronze; everyone else `rest`.
color_t RankColor(int rank, color_t rest)
{
	return rank == 1 ? COL_GOLD : rank == 2 ? COL_SILVER : rank == 3 ? COL_BRONZE : rest;
}

#define REC_DASH_GAP 0.53f   // a record's dash: this much of its size more room than its own width...
#define REC_DASH_IN  0.27f   // ...set this much of it in from the losses

// A record's dash, px big: the room it takes.
static float RecDashW(float px)
{
	return UI_TextWidth(THead(px, COL_FG_DIM), "-") + px * REC_DASH_GAP;
}

float Draw_Record(float right, float cy, float px, int wins, int losses)
{
	qwl_text_t w = THead(px, COL_WIN), d = THead(px, COL_FG_DIM), l = THead(px, COL_LOSS);
	char ws[12], ls[12];
	float lw, dw, ww;
	snprintf(ws, sizeof(ws), "%d", wins);
	snprintf(ls, sizeof(ls), "%d", losses);
	lw = UI_TextWidth(l, ls);
	dw = RecDashW(px);
	ww = UI_TextWidth(w, ws);
	UI_TextAt(right - lw, cy - UI_CapHeight(l) / 2, l, ls);
	UI_TextAt(right - lw - dw + px * REC_DASH_IN, cy - UI_CapHeight(d) / 2, d, "-");
	UI_TextAt(right - lw - dw - ww, cy - UI_CapHeight(w) / 2, w, ws);
	return lw + dw + ww;
}

void Draw_RecordMid(float cx, float cy, float px, int wins, int losses)
{
	float w = UI_TextWidth(THead(px, 0), va("%d", losses)) + RecDashW(px) + UI_TextWidth(THead(px, 0), va("%d", wins));
	Draw_Record(cx + w / 2, cy, px, wins, losses);
}

#define FORM_GAP 0.2f   // a form's chips apart, of their size

float FormWidth(float sz)
{
	return (QWL_FORM_LEN + (QWL_FORM_LEN - 1) * FORM_GAP) * sz;
}

void Draw_Form(float x, float cy, float sz, const char *form)
{
	qbool ended = false;   // (a shorter form: the rest empty)
	int i;
	for (i = 0; i < QWL_FORM_LEN; i++) {
		qwl_rect_t p = Rect(x + i * sz * (1 + FORM_GAP), cy - sz / 2, sz, sz);
		char f = ended ? '\0' : form[i];
		qwl_text_t t = TLabel(sz * 0.42f, f == 'W' ? COL_WIN : COL_LOSS);
		t.track = 0;
		ended |= !f;
		if (f != 'W' && f != 'L') {
			UI_NineSlice(p, 4, "rr-surface-3", 1.0f);
			continue;
		}
		UI_NineSlice(p, 4, f == 'W' ? "rr-win-dim" : "rr-loss-dim", 1.0f);
		UI_NineSlice(p, 4, f == 'W' ? "rim-win-soft" : "rim-loss-soft", 0.8f);
		UI_TextBox(p, t, HA_CENTER, VA_MIDDLE, f == 'W' ? "W" : "L");
	}
}

// Item rarity (common, rare, epic, legendary, mythic), as the web's palette.
static unsigned RarityHex(int rarity)
{
	static const unsigned hex[5] = { 0x8b929c, 0x3b9dff, 0xb06bff, 0xf5b21a, 0xff4133 };
	return hex[bound(0, rarity, 4)];
}

color_t RarityColor(int rarity, int a)
{
	return QWL_RGB(RarityHex(rarity), a);
}

const char *GameTypeName(qwl_gtype_t t)
{
	switch (t) {
		case QWL_GT_SOLO:    return "SOLO";
		case QWL_GT_TEAM:    return "TEAM";
		case QWL_GT_QP:      return "QUICK PLAY";
		case QWL_GT_TOURNEY: return "TOURNAMENT";
		case QWL_GT_PRAC:    return "PRACTICE";
		case QWL_GT_CUSTOM:  return "CUSTOM";
	}
	return "";
}

color_t GameTypeColor(qwl_gtype_t t, int a)
{
	switch (t) {
		case QWL_GT_QP:      return RarityColor(1, a);   // (rare's)
		case QWL_GT_TOURNEY: return QWL_RGB(QWL_HEX_WARN, a);   // (COL_GOLD's: the fixtures' rows wear it)
		case QWL_GT_PRAC:    return QWL_RGB(QWL_HEX_FG_DIM, a);
		case QWL_GT_CUSTOM:  return RarityColor(0, a);   // (common's, as the site's)
		case QWL_GT_SOLO: case QWL_GT_TEAM: return RarityColor(2, a);   // (epic's)
	}
	return RarityColor(2, a);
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

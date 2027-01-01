/*
QWLeague screen — shared helpers the pages draw with: the modes, the players
met (their looks, their names to press, their profiles ahead), the warrior and
his wardrobe (every part, what you wear), flags, panels and section titles,
cosmetics, the UI's sounds, clan banners and countdowns, season pickers, the
facets; live-reload state's copy. Its siblings (qwl_menu_helpers.h is all
their header, sectioned per file):
  qwl_anim.c     the page's clock, easing, entrances and clocks, alpha, colour mixes
  qwl_fmt.c      words and figures: dates, thousands, series, QW text
  qwl_tier.c     tiers and their badge, placings, rarities
  qwl_mapshot.c  a match's sides, scores and map shots, a clip's map art
  qwl_fetch.c    a fetch on its way or failed; an empty page
  qwl_side.c     the side panel (notifications, friends)
  qwl_ground.c   the ground every page stands on, the match's backdrop
*/

#include "qwl_menu.h"
#include "qwl_match.h"
#include "qwl_facets.h"
#include "vfs.h"

// Mirrors GAME_MODES in frontend/src/lib/tokens/modes.ts.
const qwl_mode_t qwl_modes[QWL_MODES] = {
	{ "1on1",   "1on1",      1, false, true  },
	{ "aim",    "Aim",       1, false, false },
	{ "2on2",   "2on2",      2, false, true  },
	{ "4on4",   "4on4",      4, false, true  },
	{ "4on4x",  "4on4 X",    4, false, false },
	{ "2on2at", "2on2 Team", 2, true,  false },
	{ "4on4at", "4on4 Team", 4, true,  false },
};

const char *ClipModeLabel(const char *id)
{
	int i;
	for (i = 0; i < QWL_MODES; i++) if (!strcmp(qwl_modes[i].id, id)) return UI_Upper(qwl_modes[i].label);
	return UI_Upper(id);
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

// ---------------------------------------------------------------------------
// players: their looks as the screen has met them, their names to press, the
// signed-in one's account

// Players' looks as the screen has met them (ladder rows, rosters, reports):
// a profile opens dressed in these while its own data is on the way, never
// in the defaults first. The oldest goes when it's full.
#define SEEDS 128
TRANSIENT static qwl_seed_t seeds[SEEDS];
TRANSIENT static int seed_next;

static qwl_seed_t *SeedFind(const char *name)
{
	int i;
	for (i = 0; i < SEEDS; i++) if (seeds[i].name[0] && !strcasecmp(seeds[i].name, name)) return &seeds[i];
	return NULL;
}

const qwl_seed_t *Seed_At(const char *name)
{
	return SeedFind(name);
}

// NULL keeps what's known (a report knows avatar and frame, not the cover).
void Seed_Player(const char *name, const char *avatar, const char *cover, const char *frame)
{
	qwl_seed_t *sd;
	if (!name || !name[0]) return;
	if ((sd = SeedFind(name)) == NULL) {
		sd = &seeds[seed_next];
		seed_next = (seed_next + 1) % SEEDS;
		memset(sd, 0, sizeof(*sd));
		strlcpy(sd->name, name, sizeof(sd->name));
	}
	if (avatar) strlcpy(sd->avatar, avatar, sizeof(sd->avatar));
	if (cover) strlcpy(sd->cover, cover, sizeof(sd->cover));
	if (frame) strlcpy(sd->frame, frame, sizeof(sd->frame));
}

void Names_Reset(qwl_names_t *T)
{
	T->n = 0;
}

int Names_Hit(qwl_names_t *T, const char *username)
{
	if (!username || !username[0]) return -1;
	if (T->n >= T->cap) {
		QWL_TableFull(T->what, T->cap);
		return -1;
	}
	strlcpy(T->names[T->n], username, sizeof(T->names[0]));
	return T->id0 + T->n++;
}

const char *Names_Get(const qwl_names_t *T, int id)
{
	return id >= T->id0 && id < T->id0 + T->n ? T->names[id - T->id0] : NULL;
}

int Names_Mark(const qwl_names_t *T)
{
	return T->n;
}

qbool Names_Under(const qwl_names_t *T, int from, int to)
{
	int h = UI_Hover();
	return h >= T->id0 + from && h < T->id0 + to;
}

// A name under the pointer is a profile about to be opened: fetch it now, and
// start its cover and frame (stills and streams) from what the screen already
// knows of them — then from the profile once it's in — so the page opens
// with them already playing.
void Prefetch_Player(const char *who)
{
	char cover[32], frame[32];
	const qwl_seed_t *sd;
	if (!who || !who[0]) return;
	if ((sd = Seed_At(who)) != NULL) {
		const char *cv = sd->cover[0] ? sd->cover : "cover-2";
		UI_Warm(va("covers/%s", cv), va("cover-%s", cv));
		if (!strncmp(sd->frame, "frame-", 6)) UI_Warm(va("frames/%s", sd->frame), sd->frame);
	}
	if (QWL_API_ProfilePrefetch(who, cover, frame, sizeof(cover))) {
		const char *cv = cover[0] ? cover : "cover-2";
		UI_Warm(va("covers/%s", cv), va("cover-%s", cv));
		if (!strncmp(frame, "frame-", 6)) UI_Warm(va("frames/%s", frame), frame);
	}
}

// The signed-in player as of this frame: one copy of the API's snapshot a
// frame, however many ask.
TRANSIENT static qwl_me_t me_now;
TRANSIENT static int      me_frame = -1;

const qwl_me_t *Me_Now(void)
{
	if (me_frame != cls.framecount) {
		me_now = QWL_API_Me();
		me_frame = cls.framecount;
	}
	return &me_now;
}

// ---------------------------------------------------------------------------
// his wardrobe: every part, and what you wear (CUSTOMIZATION picks it)

const qwl_hero_part_t hero_parts[HERO_PARTS] = {
	{ HERO_HELMET, "helmet-combat", "progs/characters/warrior_part-helmet-combat.md3", "COMBAT" },
	{ HERO_HELMET, "helmet-viking", "progs/characters/warrior_part-helmet-viking.md3", "VIKING" },
	{ HERO_HELMET, "helmet-hairpiece", "progs/characters/warrior_part-helmet-hairpiece.md3", "HAIRPIECE" },
	{ HERO_HELMET, NULL, NULL, "HORNED SKULL", true },
	{ HERO_HELMET, NULL, NULL, "GLADIATOR", true },
	{ HERO_SHOULDERS, NULL, NULL, "STANDARD" },
	{ HERO_SHOULDERS, NULL, NULL, "SPIKED PAULDRONS", true },
	{ HERO_SHOULDERS, NULL, NULL, "BONE MANTLE", true },
	{ HERO_SHOULDERS, NULL, NULL, "IRON PLATES", true },
	{ HERO_CLOAK, NULL, NULL, "NONE" },
	{ HERO_CLOAK, NULL, NULL, "TATTERED CLOAK", true },
	{ HERO_CLOAK, NULL, NULL, "WAR BANNER", true },
	{ HERO_CLOAK, NULL, NULL, "SLIPGATE ROBE", true },
	{ HERO_ARMOR, NULL, NULL, "STANDARD" },
	{ HERO_ARMOR, NULL, NULL, "CHAINMAIL", true },
	{ HERO_ARMOR, NULL, NULL, "PLATE CUIRASS", true },
	{ HERO_ARMOR, NULL, NULL, "RUNE VEST", true },
	{ HERO_BRACERS, NULL, NULL, "STANDARD" },
	{ HERO_BRACERS, NULL, NULL, "LEATHER WRAPS", true },
	{ HERO_BRACERS, NULL, NULL, "STEEL VAMBRACES", true },
	{ HERO_GLOVES, NULL, NULL, "STANDARD" },
	{ HERO_GLOVES, NULL, NULL, "GAUNTLETS", true },
	{ HERO_GLOVES, NULL, NULL, "CLAWED GRIPS", true },
	{ HERO_BELT, NULL, NULL, "STANDARD" },
	{ HERO_BELT, NULL, NULL, "AMMO BELT", true },
	{ HERO_BELT, NULL, NULL, "CHAMPION'S GIRDLE", true },
	{ HERO_PANTS, NULL, NULL, "STANDARD" },
	{ HERO_PANTS, NULL, NULL, "CHAIN LEGGINGS", true },
	{ HERO_PANTS, NULL, NULL, "WAR KILT", true },
	{ HERO_BOOTS, NULL, NULL, "STANDARD" },
	{ HERO_BOOTS, NULL, NULL, "IRON GREAVES", true },
	{ HERO_BOOTS, NULL, NULL, "JUMP BOOTS", true },
	{ HERO_TRINKET, NULL, NULL, "NONE" },
	{ HERO_TRINKET, NULL, NULL, "QUAD CHARM", true },
	{ HERO_TRINKET, NULL, NULL, "RING OF SHADOWS", true },
	{ HERO_TRINKET, NULL, NULL, "ELDER SIGIL", true },
};
typedef char hero_parts_counted[HERO_PARTS == (int)(sizeof(hero_parts) / sizeof(hero_parts[0])) ? 1 : -1];

static int hero_worn[HERO_SLOTS];   // a slot's part you wear: its nth in hero_parts (0: the slot's first)

// Slot's nth part (an index into hero_parts), -1 none.
static int Hero_PartOf(int slot, int nth)
{
	int i;
	for (i = 0; i < HERO_PARTS; i++) if (hero_parts[i].slot == slot && !nth--) return i;
	return -1;
}

int Hero_Shown(int slot, int tried)
{
	int w = Hero_PartOf(slot, hero_worn[slot]);
	if (w >= 0 && hero_parts[w].soon) w = -1;   // (kept from before it was a placeholder)
	if (tried >= 0 && tried < HERO_PARTS && hero_parts[tried].slot == slot) return tried;
	return w >= 0 ? w : Hero_PartOf(slot, 0);
}

void Hero_Equip(int slot, int nth)
{
	if (slot >= 0 && slot < HERO_SLOTS) hero_worn[slot] = nth;
}

const char *Hero_WearList(int tried)
{
	static char buf[256];
	int s;
	buf[0] = 0;
	for (s = 0; s < HERO_SLOTS; s++) {
		int p = Hero_Shown(s, tried);
		if (p < 0 || !hero_parts[p].part) continue;
		if (buf[0]) strlcat(buf, ",", sizeof(buf));
		strlcat(buf, hero_parts[p].part, sizeof(buf));
	}
	return buf;
}

void Hero_Persist(qwl_persist_t *p)
{
	PERSIST(p, hero_worn);
}

// ---------------------------------------------------------------------------
// the warrior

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

// ---------------------------------------------------------------------------
// flags, titles, panels

// Each event's own light: a hue picked from its slug, so no two read alike
// (ember, frost, venom, royal, gold, crimson) — the key art is lit in it.
static const unsigned tour_hues[] = {
	QWL_HEX_TOUR_EMBER, QWL_HEX_TOUR_FROST, QWL_HEX_TOUR_VENOM, QWL_HEX_TOUR_ROYAL, QWL_HEX_TOUR_GOLD, QWL_HEX_TOUR_CRIMSON,
};
color_t TourHue(const char *slug, int a)
{
	unsigned h = 5381;
	while (*slug) h = h * 33 + (unsigned char)*slug++;
	return QWL_RGB(tour_hues[h % (sizeof(tour_hues) / sizeof(tour_hues[0]))], a);
}

#define TOUR_LOCKUP_WORDS   12    // a name's words at most (past them: dropped)
#define TOUR_LOCKUP_NUM_MAX 999   // a trailing number shown at most this big

// A word that's only a mark between two others: a dash, a dot, a bar (UTF-8).
static qbool Lockup_Mark(const char *w)
{
	return !strcmp(w, "-") || !strcmp(w, "|") || !strcmp(w, "\xe2\x80\x93") || !strcmp(w, "\xe2\x80\x94")
	       || !strcmp(w, "\xc2\xb7") || !strcmp(w, "\xe2\x80\xa2");
}

// A name split for a lockup: everything but the last two words small above,
// the last two large ("QWLEAGUE" / "SEASON 2"); `num` gets a trailing number.
void TourLockup(const char *name, char *l1, char *l2, char *num, size_t n)
{
	const char *w[TOUR_LOCKUP_WORDS];
	int nw = 0, i, cut, v;
	char buf[96], *p;
	strlcpy(buf, UI_Upper(name), sizeof(buf));
	for (p = buf; *p && nw < TOUR_LOCKUP_WORDS; ) {   // its words, split in place at the spaces
		while (*p == ' ') *p++ = '\0';
		if (!*p) break;
		w[nw++] = p;
		while (*p && *p != ' ') p++;
	}
	l1[0] = l2[0] = num[0] = '\0';
	cut = nw >= 3 ? nw - 2 : nw == 2 ? 1 : 0;
	for (i = 0; i < nw; i++) {
		char *dst = i < cut ? l1 : l2;
		if ((i == cut - 1 || i == cut) && Lockup_Mark(w[i])) continue;   // (where it's split: the line break says it)
		if (dst[0]) strlcat(dst, " ", n);
		strlcat(dst, w[i], n);
	}
	if (nw && isdigit((unsigned char)w[nw - 1][0]) && QWL_ParseInt(w[nw - 1], 0, TOUR_LOCKUP_NUM_MAX, &v)) snprintf(num, n, "%02d", v);
}

// The event's name as a lockup: the first words tracked small, the last two
// huge — stamped in (from a little larger, a flash as it lands), a giant
// faint numeral behind.
float Draw_TourLockup(const qwl_lockup_t *L)
{
	float x = L->x, y = L->y, w = L->w, t = L->t, big = L->big;
	qbool center = L->center;
	const char *slug = L->slug;
	char l1[64], l2[64], num[8];
	float stamp = EaseOutQuint(Clamp01((t - 0.25f) / 0.45f)), kick = Clamp01((t - 0.15f) / 0.4f);
	qwl_text_t a = TLabel(big * 0.3f, L->top ? L->top : COL_FG_2), b = THead(big, COL_WHITE);   // (fixed sizes: a new one, a new atlas)
	qwl_halign_t ha = center ? HA_CENTER : HA_LEFT;
	color_t hue = TourHue(slug, 255);
	float cap;
	TourLockup(L->name, l1, l2, num, sizeof(l1));
	a.track = 0.55f;
	if (num[0]) {
		qwl_text_t nt = THead(big * 3.2f, TourHue(slug, (int)(18 * stamp)));
		UI_TextBox(Rect(center ? x : x - big * 0.2f, y - big * 0.9f, w, 0), nt, center ? HA_CENTER : HA_LEFT, VA_TOP, num);
	}
	if (l1[0]) {
		float o = PushAlpha(kick);
		UI_TextBox(Rect(x, y, w, 0), a, ha, VA_TOP, l1);
		PopAlpha(o);
		y += UI_CapHeight(a) + big * 0.32f;
	}
	{
		float o = PushAlpha(stamp), flash = stamp > 0 && stamp < 1 ? (1 - stamp) : 0;
		qwl_rect_t glow;
		cap = UI_CapHeight(THead(big, 0));
		glow = Rect(center ? x + w / 2 - big * 6 : x - big, y - big * 0.8f, big * (center ? 12 : 9), cap + big * 1.6f);
		UI_PicTint(glow, "glow-white", hue, 0.10f + 0.35f * flash);
		UI_TextBox(Rect(x, y - WP(14) * (1 - stamp), w, 0), b, ha, VA_TOP, l2);   // it settles down into place
		PopAlpha(o);
	}
	return y + cap;
}

#define FLAG_ASPECT 1.6f    // a flag's width over its height (8:5)...
#define FLAG_CODE_K 0.64f   // ...no art: its code on a chip, the code this much the height, the chip this much wider than it
#define FLAG_CODE_PAD 0.73f

// The flags we have art for.
static const char *known_flags[] = { "se", "fi", "dk", "no", "is", "nl", "de", "ru", "ee", "lt", "hu", "at", "pl", "ua", "fr", "it", "be", "ie", "gb", "us", "au", "br", "pt" };

// cc's first two letters lower-cased into lc (4 bytes: its art's name);
// whether we have art for it.
static qbool Flag_Art(const char *cc, char *lc)
{
	int i;
	memset(lc, 0, 4);
	for (i = 0; i < 2 && cc[i]; i++) lc[i] = (char)tolower((unsigned char)cc[i]);
	for (i = 0; i < (int)(sizeof(known_flags) / sizeof(known_flags[0])); i++) if (!strcmp(lc, known_flags[i])) return true;
	return false;
}

float FlagWidth(float h, const char *cc)
{
	char lc[4];
	if (!cc || !cc[0]) return 0;
	if (Flag_Art(cc, lc)) return h * FLAG_ASPECT;
	return UI_TextWidth(TLabel(h * FLAG_CODE_K, COL_FG_DIM), UI_Upper(cc)) + h * FLAG_CODE_PAD;
}

float Draw_FlagSized(float x, float cy, float h, const char *cc)
{
	char lc[4];
	float w = FlagWidth(h, cc);
	qwl_rect_t chip = Rect(x, cy - h * 0.55f, w, h * 1.1f);
	if (w <= 0) return 0;
	if (Flag_Art(cc, lc)) UI_Pic(Rect(x, cy - h / 2, w, h), va("flag-%s", lc), 1.0f);
	else {
		UI_NineSlice(chip, 3, "rr-surface-3", 1.0f);
		UI_TextBox(chip, TLabel(h * FLAG_CODE_K, COL_FG_DIM), HA_CENTER, VA_MIDDLE, UI_Upper(cc));
	}
	return w;
}

// A small one.
float Draw_Flag(float x, float cy, const char *cc)
{
	return Draw_FlagSized(x, cy, 11, cc);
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

// A section's title, free above its card (the profile's, Overwatch's): the
// title on the left, a hint on the right, in a row `h` tall.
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
float Draw_DayHeadingText(float x, float y, const char *text)
{
	qwl_text_t t = THead(WP(20), COL_WHITE);
	float ty;
	t.track = 0.08f;
	ty = y + (DAY_H - UI_CapHeight(t)) / 2;
	UI_TextAt(x + WP(2), ty, t, text);
	return ty;
}

float Draw_DayHeading(float x, float y, double when)
{
	return Draw_DayHeadingText(x, y, FmtDate(when, "%A, %B %d"));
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

// A titled panel in `r`: the title free along its top (PANEL_TITLE_H), the
// card under it, PANEL_GAP lower.
#define PANEL_TITLE_H WP(36)   // a panel's title row, above its card
#define PANEL_GAP     WP(8)    // between the title and the card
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

// ---------------------------------------------------------------------------
// cosmetics (the Shop's, the profile's Customization)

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
	return Item_WornBy(Me_Now(), it);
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
		qwl_rect_t f = RCentered(r, min(r.w, r.h) * 0.92f, min(r.w, r.h) * 0.92f);
		qwl_rect_t pr = RCentered(f, f.w * 0.6f, f.w * 0.6f);
		UI_Avatar(pr, Me_Now()->avatar_id, alpha);
		if (!(live && it->animated && UI_Stream(f, it->id, alpha))) UI_Pic(f, va("frames/%s", it->id), alpha);
	}
	else {
		float d = min(r.w, r.h) * 0.78f;
		UI_Avatar(RCentered(r, d, d), it->id, alpha);
	}
}

// ---------------------------------------------------------------------------
// sounds

// Each kind of UI sound on its own channel of the local player (from
// QWL_SND_CHAN, above the game's), so no kind cuts another short:
// S_LocalSound puts every sound on the one channel, and the whoosh of a page
// arriving silenced the click that brought it. Nor does a kind cut itself:
// the engine stops a sound dead, and a whoosh stopped at its swell pops (tabs
// pressed quickly, a pop on every tick); one still sounding plays on, the
// new one let go. A map drawn landing rings on under the next: on a free
// channel (0: one that never cuts another).
#define SND_QUEUE_GAIN    4.0f   // the search's sound played this much louder than its file (+12 dB: it's at full scale already; the mixer's 16-bit path takes it unclamped)...
#define SND_VOTE_HIT_GAIN 2.0f   // ...the vote's hit (+6 dB)...
#define SND_REVEAL_GAIN   2.6f   // ...a map drawn landing (+8 dB: its sub takes the file's peak)...
#define SND_REVEAL_LAST_GAIN 3.6f   // ...the last (+11 dB)...
#define SND_ENTER_GAIN    2.0f   // ...ENTERING GAME's hit (+6 dB: an ambient one, its body well under its peak)...
#define SND_INTRO_GAIN    2.0f   // ...VS's hit (+6 dB), the announcers, VICTORY's and DEFEAT's hits and their bass, the rank-up's...
#define SND_HEADROOM      0.9f   // ...at most what keeps its own peak this far under full scale at the player's volume (never under its file's)

// A sound's volume played `gain` times its file (0: as its file): louder
// than a file can be, never past full scale at the player's volume.
static float Snd_Volume(float gain)
{
	if (gain <= 0) return 1;
	return max(1.0f, min(gain, SND_HEADROOM / max(Cvar_Value("volume"), 0.01f)));
}

static const char *const snd_names[QWL_SND_COUNT] = {
	[QWL_SND_HOVER] = "qwl/hover.wav", [QWL_SND_TICK] = "qwl/tick.wav", [QWL_SND_CONFIRM] = "qwl/confirm.wav",
	[QWL_SND_BACK] = "qwl/back.wav", [QWL_SND_NOTIFY] = "qwl/notify.wav", [QWL_SND_WHOOSH] = "qwl/whoosh.wav",
	[QWL_SND_CLOCK] = "qwl/clock.wav", [QWL_SND_RISE] = "qwl/rise.wav", [QWL_SND_REVEAL] = "qwl/reveal.wav",
	[QWL_SND_REVEAL_LAST] = "qwl/reveal_last.wav", [QWL_SND_VS] = "qwl/vs.wav",
	[QWL_SND_QUEUE] = "qwl/queue.wav",
	[QWL_SND_VOICE_VOTE] = "qwl/voice_vote.wav", [QWL_SND_VOTE_HIT] = "qwl/vote_hit.wav",
	[QWL_SND_READY] = "qwl/ready.wav", [QWL_SND_ENTER] = "qwl/enter.wav", [QWL_SND_INTRO] = "qwl/intro.wav",
	[QWL_SND_VS_BASS] = "qwl/vs_bass.wav", [QWL_SND_VICTORY] = "qwl/victory.wav", [QWL_SND_DEFEAT] = "qwl/defeat.wav",
	[QWL_SND_STING_BASS] = "qwl/sting_bass.wav", [QWL_SND_POTG] = "qwl/potg.wav",
	[QWL_SND_RANKUP_RISE] = "qwl/rankup_rise.wav", [QWL_SND_RANKUP] = "qwl/rankup.wav",
	[QWL_SND_SPLASH_RISE] = "qwl/splash_rise.wav", [QWL_SND_SPLASH_HIT] = "qwl/splash_hit.wav",
	[QWL_SND_DM] = "qwl/dm.wav", [QWL_SND_VOICE_JOIN] = "qwl/voice_join.wav", [QWL_SND_VOICE_LEAVE] = "qwl/voice_leave.wav",
	[QWL_SND_SERIES_UP] = "qwl/series_up.wav",
	[QWL_SND_START_1] = "qwl/start_1.wav", [QWL_SND_START_2] = "qwl/start_2.wav", [QWL_SND_START_3] = "qwl/start_3.wav",
	[QWL_SND_BRAAM] = "qwl/braam.wav",
};
// each kind its channel (the map's announcer the next), under the ambience's
typedef char snd_chans_fit[QWL_SND_CHAN + QWL_SND_COUNT < QWL_SND_CHAN_AMBIENCE ? 1 : -1];
static const float snd_gain[QWL_SND_COUNT] = {   // (0: as its file)
	[QWL_SND_QUEUE] = SND_QUEUE_GAIN, [QWL_SND_VOTE_HIT] = SND_VOTE_HIT_GAIN, [QWL_SND_REVEAL] = SND_REVEAL_GAIN,
	[QWL_SND_REVEAL_LAST] = SND_REVEAL_LAST_GAIN, [QWL_SND_ENTER] = SND_ENTER_GAIN, [QWL_SND_INTRO] = SND_INTRO_GAIN,
	[QWL_SND_VICTORY] = SND_INTRO_GAIN, [QWL_SND_DEFEAT] = SND_INTRO_GAIN, [QWL_SND_STING_BASS] = SND_INTRO_GAIN,
	[QWL_SND_POTG] = SND_INTRO_GAIN, [QWL_SND_RANKUP_RISE] = SND_INTRO_GAIN, [QWL_SND_RANKUP] = SND_INTRO_GAIN,
	[QWL_SND_SPLASH_RISE] = SND_INTRO_GAIN, [QWL_SND_SPLASH_HIT] = SND_INTRO_GAIN,
	[QWL_SND_SERIES_UP] = SND_REVEAL_GAIN,   // (a boom as the reveal's: its sub takes the file's peak)
	[QWL_SND_START_1] = SND_INTRO_GAIN, [QWL_SND_START_2] = SND_INTRO_GAIN, [QWL_SND_START_3] = SND_INTRO_GAIN,
	[QWL_SND_BRAAM] = SND_INTRO_GAIN,
};

// Its file, loaded (NULL: none, no sound: a kind added without its file is silent).
static sfx_t *Snd_Of(qwl_snd_t s)
{
	if (!snd_initialized || !snd_started || s < 0 || s >= QWL_SND_COUNT || !snd_names[s]) return NULL;
	return S_PrecacheSound((char *)snd_names[s]);
}

static void Snd_Play(qwl_snd_t s, int chan)
{
	sfx_t *sfx = Snd_Of(s);
	if (sfx) S_StartSound(cl.playernum + 1, chan, sfx, vec3_origin, Snd_Volume(snd_gain[s]), 0);
}

void Sound_Play(qwl_snd_t s)
{
	if (s == QWL_SND_REVEAL) {
		Snd_Play(s, 0);
		return;
	}
	if (QWL_Host_LocalSoundPlaying(QWL_SND_CHAN + s)) return;   // (its kind still sounding: on, uncut)
	Snd_Play(s, QWL_SND_CHAN + s);
}

void Sound_PlayLayered(qwl_snd_t s)
{
	Snd_Play(s, 0);
}

void Sound_Preload(qwl_snd_t s)
{
	Snd_Of(s);
}

#define SND_COUNT_FRESH 0.5   // a second KTX said this long ago or more is no longer said (a reload, a stall): none of it late
#define SND_COUNT_GAP   1.5   // a second said this long after the last one heard (or a count higher than it): a new countdown

TRANSIENT static double snd_count_heard;   // the countdown's second last acted on: when KTX said it (QWL_Host_Countdown)...
TRANSIENT static int    snd_count_last;    // ...which second it was

void Sound_CountdownStart(void)
{
	Sound_Play(QWL_SND_BRAAM);
}

void Sound_CountdownSecond(int n)
{
	if (n >= 1 && n <= 3) Sound_Play((qwl_snd_t)(QWL_SND_START_1 + n - 1));
}

void Sound_CountdownThink(void)
{
	double at;
	int n = QWL_Host_Countdown(&at);
	qbool begun;
	if (!n || at == snd_count_heard) return;
	begun = !snd_count_heard || at - snd_count_heard > SND_COUNT_GAP || n > snd_count_last;
	snd_count_heard = at;
	snd_count_last = n;
	if (curtime - at > SND_COUNT_FRESH || cls.state != ca_active || QWL_Host_Recorded()) return;   // (a live QTV stream's: as played)
	if (begun) Sound_CountdownStart();
	Sound_CountdownSecond(n);
}

TRANSIENT static int snd_warmed;   // the kinds loaded ahead so far (Sound_Warm), in order

void Sound_Warm(void)
{
	if (!snd_initialized || !snd_started || snd_warmed >= QWL_SND_COUNT) return;
	Snd_Of((qwl_snd_t)snd_warmed++);
}

// A sound of the game folder's, loaded; one it hasn't is none (looked for
// first: the engine keeps a slot for every sound it's asked for, and
// complains). NULL: none.
static sfx_t *Snd_IfThere(char *path)
{
	if (!FS_FLocateFile(va("sound/%s", path), FSLFRT_IFFOUND, NULL)) return NULL;
	return S_PrecacheSound(path);
}

// The announcer's line for a map, loaded: its name's, else (no file for it,
// or not a plain name) the map's number's, no-th of its series. The name
// reaches a path: letters, digits and _ only (the server's map, the API's).
// NULL: none.
static sfx_t *Snd_MapOf(const char *map, int no)
{
	char path[MAX_QPATH];
	const char *c;
	sfx_t *sfx = NULL;
	if (!snd_initialized || !snd_started) return NULL;
	for (c = map; *c && (isalnum((unsigned char)*c) || *c == '_'); c++) {}
	if (map[0] && !*c && snprintf(path, sizeof(path), "qwl/map/%s.wav", map) < (int)sizeof(path)) sfx = Snd_IfThere(path);
	if (!sfx && no >= 1 && no <= QWL_MAP_NO_LINES) sfx = Snd_IfThere(va("qwl/mapno/map%d.wav", no));
	return sfx;
}

// ...said, on a channel of its own past the UI's.
void Sound_Map(const char *map, int no)
{
	sfx_t *sfx = Snd_MapOf(map, no);
	if (sfx) S_StartSound(cl.playernum + 1, QWL_SND_CHAN + QWL_SND_COUNT, sfx, vec3_origin, Snd_Volume(SND_INTRO_GAIN), 0);
}

void Sound_MapPreload(const char *map, int no)
{
	Snd_MapOf(map, no);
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
// new figure rolling in. Each `set` (QWL_COUNT_*) keeps its own roll: each
// tile's figure, the one before it, and when it changed.
TRANSIENT static struct { int last[4], prev[4]; qbool armed; double changed[4]; } count_roll[QWL_COUNT_SETS];

void Draw_CountTiles(int set, float cx, float y, double when, float tw, float th)
{
	int *last = count_roll[set].last, *prev = count_roll[set].prev;
	double *changed = count_roll[set].changed;
	double left = when - (double)time(NULL);
	int v[4], i;
	static const char *labs[4] = { "DAYS", "HOURS", "MINUTES", "SECONDS" }, *shorts[4] = { "DAYS", "HRS", "MIN", "SEC" };
	const char *lab;
	float gap = tw * 0.16f, x = cx - (4 * tw + 3 * gap) / 2;
	if (!count_roll[set].armed) { memset(count_roll[set].last, -1, sizeof(count_roll[set].last)); count_roll[set].armed = true; }
	if (left < 0) left = 0;
	v[0] = (int)(left / 86400); left -= v[0] * 86400.0;
	v[1] = (int)(left / 3600); left -= v[1] * 3600.0;
	v[2] = (int)(left / 60); v[3] = (int)left - v[2] * 60;
	for (i = 0; i < 4; i++) {
		qwl_rect_t t = Rect(x + i * (tw + gap), y, tw, th), face = Rect(t.x, t.y + th * 0.06f, t.w, t.h * 0.7f);
		qwl_text_t d = TS(F_DISPLAY, th * 0.5f, 0.02f, i == 3 ? COL_ACCENT_HOT : COL_WHITE), l = TLabel(th * 0.12f, COL_FG_DIM);
		float u;
		if (v[i] != last[i]) { prev[i] = last[i] < 0 ? v[i] : last[i]; last[i] = v[i]; changed[i] = UI_Now(); }
		u = EaseOutQuint(Clamp01((float)(UI_Now() - changed[i]) / 0.35f));
		l.track = 0.3f;
		// the label fits its tile (text has a floor size): tighter, then short
		if (UI_TextWidth(l, labs[i]) > tw * 0.92f) l.track = 0.12f;
		lab = UI_TextWidth(l, labs[i]) > tw * 0.92f ? shorts[i] : labs[i];
		UI_NineSlice(t, th * 0.14f, "rr-ink", 0.78f);
		UI_NineSlice(t, th * 0.14f, i == 3 ? "rim-accent" : "rim-strong", i == 3 ? 0.6f : 1.0f);
		// the new figure rolls down into place, the old one rolls out below
		UI_ClipBegin(face);
		if (u < 1) UI_TextBox(ROffset(face, 0, face.h * u), d, HA_CENTER, VA_MIDDLE, va("%02d", prev[i]));
		UI_TextBox(ROffset(face, 0, -face.h * (1 - u)), d, HA_CENTER, VA_MIDDLE, va("%02d", v[i]));
		UI_ClipEnd();
		UI_Fill(Rect(t.x + th * 0.14f, t.y + t.h * 0.42f, t.w - th * 0.28f, 1), QWL_RGB(HEX_BLACK, 110));   // the flap's seam
		UI_TextBox(Rect(t.x, t.y + t.h - th * 0.27f, t.w, 0), l, HA_CENTER, VA_TOP, lab);
		if (i < 3) UI_TextBox(Rect(t.x + t.w, t.y + th * 0.06f, gap, t.h * 0.7f), TS(F_DISPLAY, th * 0.34f, 0, COL_FG_FAINT), HA_CENTER, VA_MIDDLE, ":");
	}
}

// ---------------------------------------------------------------------------
// scrolling, live-reload state

// More of a scrolled page below: its bottom edge fades out above the footer.
void Draw_ScrollShade(const qwl_scroll_t *s, float x, float w)
{
	if (s->max > 0) UI_Pic(Rect(x, PAGE_BOTTOM - 48, w, 48), "shade-bottom", 0.85f);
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

TRANSIENT static qwl_seasons_t seasons_all;   // the seasons' list (QWL_API_Seasons copies only what's newer)

const char *Season_Name(const char *name, int number)
{
	return name[0] ? UI_Upper(name) : va("SEASON %d", number);
}

void Season_Options(qwl_season_opts_t *o, const qwl_season_t *now)
{
	const qwl_seasons_t *all = &seasons_all;
	int i, n = 0;
	qbool any_on = false;
	QWL_API_Seasons(&seasons_all);
	if (all->gen == o->gen && now->number == o->now && o->n) return;
	o->gen = all->gen;
	o->now = now->number;
	o->live = 0;
	for (i = 0; i < all->count; i++) {
		any_on |= all->items[i].active;
		if (all->items[i].active && !o->live) o->live = all->items[i].id;
	}
	if (all->count && !any_on) {
		o->ids[n] = 0;
		strlcpy(o->labels[n++], "CURRENT", sizeof(o->labels[0]));
	}
	for (i = 0; i < all->count && n < SEASON_OPTS; i++, n++) {
		o->ids[n] = all->items[i].active ? 0 : all->items[i].id;
		strlcpy(o->labels[n], Season_Name(all->items[i].name, all->items[i].number), sizeof(o->labels[n]));
	}
	o->listed = n > 0;
	if (!n) {
		o->ids[0] = 0;
		strlcpy(o->labels[0], now->number > 0 ? Season_Name(now->name, now->number) : "SEASON", sizeof(o->labels[0]));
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
#define FACET_BAND_REF   0.3f      // ...its waves at full strength from this alpha (fainter, as faint)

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
	o = PushAlpha(min(1.0f, alpha / FACET_BAND_REF));
	for (k = 0; k < n; k++) Draw_FacetWaves(r, FacetTile(r, tw, fade, k), c, fade);
	PopAlpha(o);
}

// ---------------------------------------------------------------------------
// a kickoff being picked (a challenge's: a tournament fixture's, a prac's)

#define KICKOFF_STEP     (15 * 60)   // its steps: a quarter of an hour (every zone's offset is a whole number of them)...
#define KICKOFF_LEAD     3600        // ...the first offered this far ahead, rounded up to a step (the web's)...
#define KICKOFF_DAYS_MAX 30          // ...and none more than this many days out
#define KICKOFF_ROW_GAP  WP(10)      // the picker (KICKOFF_PICKER_H tall): its two rows this far apart, each the rest's half
#define KICKOFF_ROW_H    ((KICKOFF_PICKER_H - KICKOFF_ROW_GAP) / 2)

double Kickoff_First(void)
{
	double t = (double)time(NULL) + KICKOFF_LEAD;
	return ceil(t / KICKOFF_STEP) * KICKOFF_STEP;
}

// `to` held between the next quarter and KICKOFF_DAYS_MAX days out.
static double Kickoff_Clamp(double to)
{
	double lo = ceil((double)time(NULL) / KICKOFF_STEP) * KICKOFF_STEP + KICKOFF_STEP;
	double hi = floor(((double)time(NULL) + KICKOFF_DAYS_MAX * 86400.0) / KICKOFF_STEP) * KICKOFF_STEP;
	return bound(lo, to, hi);
}

// `at` moved dir days (the calendar's: through mktime, so a clock change keeps its hour).
static double Kickoff_Day(double at, int dir)
{
	struct tm tm;
	time_t t;
	if (!LocalTmAt(at, &tm)) return at;
	tm.tm_mday += dir;
	tm.tm_isdst = -1;
	if ((t = mktime(&tm)) == (time_t)-1) return at;
	return Kickoff_Clamp((double)t);
}

// A stepper: its value between two chevrons, pressing either moves it.
static void Kickoff_Stepper(qwl_rect_t r, int prev, int next, const char *value)
{
	qwl_text_t v = THead(WP(20), COL_WHITE);
	UI_NineSlice(r, WP(8), "rr-bg", 1.0f);
	UI_ChevronButton(prev, Rect(r.x + WP(6), r.y + WP(6), r.h - WP(12), r.h - WP(12)), -1);
	UI_ChevronButton(next, Rect(r.x + r.w - r.h + WP(6), r.y + WP(6), r.h - WP(12), r.h - WP(12)), 1);
	UI_TextBox(r, v, HA_CENTER, VA_MIDDLE, value);
}

float Draw_KickoffPicker(qwl_rect_t r, double at, int base)
{
	Kickoff_Stepper(Rect(r.x, r.y, r.w, KICKOFF_ROW_H), base, base + 1, FmtDate(at, "%A %d %B"));
	Kickoff_Stepper(Rect(r.x, r.y + KICKOFF_ROW_H + KICKOFF_ROW_GAP, r.w, KICKOFF_ROW_H), base + 2, base + 3, FmtDate(at, "%H:%M"));
	return KICKOFF_PICKER_H;
}

double Kickoff_Click(double at, int id, int base)
{
	if (id == base || id == base + 1) return Kickoff_Day(at, id == base ? -1 : 1);
	if (id == base + 2 || id == base + 3) return Kickoff_Clamp(at + (id == base + 2 ? -KICKOFF_STEP : KICKOFF_STEP));
	return at;
}

double Kickoff_Key(double at, int key)
{
	if (key == K_LEFTARROW || key == K_RIGHTARROW) return Kickoff_Clamp(at + (key == K_RIGHTARROW ? KICKOFF_STEP : -KICKOFF_STEP));
	if (key == K_UPARROW || key == K_DOWNARROW) return Kickoff_Day(at, key == K_UPARROW ? 1 : -1);
	return at;
}

/*
QWLeague screen — PROFILE: CUSTOMIZATION, your own profile's last tab. Like
RELICS, the profile's header steps aside and the tab fills the screen. Two
views on the sub-bar (Overwatch's two: the profile's CUSTOMIZATION, a hero's
loadout):

  PROFILE  your card: the kinds down the left (PORTRAITS, COVERS, FRAMES,
           how many you own), your card under them as it'd look, the item on
           show named under it with EQUIP; on the right the open kind's tiles
           in its groups (the Shop's button over them for the rest).
  HERO     the warrior, standing in the room lit for him (the ground's
           stage): his name over his slots down the left, a box a slot (the
           part worn in it), and the open slot's parts listed beside them;
           him in the middle (drag him round; a double-click faces him back)
           with EQUIP at his feet; the part on show named on the right.

The item on show is the one picked, else the one worn. One picked is only
tried on until EQUIP keeps it.

His gear is data (cu_slots[], cu_parts[]): a part is a surface of his model
named part-<slot>-<item> (placed on him in Blender), worn while the pose's
wear list names <slot>-<item>, with a model of its own for its picture
(warrior_part-<slot>-<item>.md3). A slot's STANDARD item is no part: what
his model wears without one — its picture is that part of him; NONE, a slot
he has nothing in yet (a cloak, a trinket).
*/

#include "qwl_page_profile.h"

// ---- his gear --------------------------------------------------------------

// His slots, as a character sheet lists them: one column down the screen's
// left of him.
enum {
	CU_HELMET, CU_SHOULDERS, CU_CLOAK, CU_ARMOR, CU_BRACERS,
	CU_GLOVES, CU_BELT, CU_PANTS, CU_BOOTS, CU_TRINKET, CU_SLOTS
};
// A slot: its name, and where on him its STANDARD picture looks (from his
// foot, 0, to the top of his head, 1); none (lo = hi): he has nothing there
// until a part is made for it.
static const struct { const char *name; float lo, hi; } cu_slots[CU_SLOTS] = {
	{ "HELMET", 0.78f, 1.02f }, { "SHOULDERS", 0.66f, 0.92f }, { "CLOAK", 0, 0 }, { "ARMOR", 0.5f, 0.86f }, { "BRACERS", 0.4f, 0.62f },
	{ "GLOVES", 0.34f, 0.56f }, { "BELT", 0.5f, 0.64f }, { "PANTS", 0.16f, 0.56f }, { "BOOTS", -0.02f, 0.28f }, { "TRINKET", 0, 0 },
};
// A part: its slot, the <slot>-<item> it's worn by (NULL: STANDARD), its
// picture's model, its name; soon: a placeholder for one still to be made
// (listed locked, its picture his shape in shadow, never worn). A slot's
// placeholders after its parts: cu_worn counts into them.
typedef struct { int slot; const char *part, *preview, *label; qbool soon; } qwl_cu_part_t;
static const qwl_cu_part_t cu_parts[] = {
	{ CU_HELMET, "helmet-combat", "progs/characters/warrior_part-helmet-combat.md3", "COMBAT" },
	{ CU_HELMET, "helmet-viking", "progs/characters/warrior_part-helmet-viking.md3", "VIKING" },
	{ CU_HELMET, "helmet-hairpiece", "progs/characters/warrior_part-helmet-hairpiece.md3", "HAIRPIECE" },
	{ CU_HELMET, NULL, NULL, "HORNED SKULL", true },
	{ CU_HELMET, NULL, NULL, "GLADIATOR", true },
	{ CU_SHOULDERS, NULL, NULL, "STANDARD" },
	{ CU_SHOULDERS, NULL, NULL, "SPIKED PAULDRONS", true },
	{ CU_SHOULDERS, NULL, NULL, "BONE MANTLE", true },
	{ CU_SHOULDERS, NULL, NULL, "IRON PLATES", true },
	{ CU_CLOAK, NULL, NULL, "NONE" },
	{ CU_CLOAK, NULL, NULL, "TATTERED CLOAK", true },
	{ CU_CLOAK, NULL, NULL, "WAR BANNER", true },
	{ CU_CLOAK, NULL, NULL, "SLIPGATE ROBE", true },
	{ CU_ARMOR, NULL, NULL, "STANDARD" },
	{ CU_ARMOR, NULL, NULL, "CHAINMAIL", true },
	{ CU_ARMOR, NULL, NULL, "PLATE CUIRASS", true },
	{ CU_ARMOR, NULL, NULL, "RUNE VEST", true },
	{ CU_BRACERS, NULL, NULL, "STANDARD" },
	{ CU_BRACERS, NULL, NULL, "LEATHER WRAPS", true },
	{ CU_BRACERS, NULL, NULL, "STEEL VAMBRACES", true },
	{ CU_GLOVES, NULL, NULL, "STANDARD" },
	{ CU_GLOVES, NULL, NULL, "GAUNTLETS", true },
	{ CU_GLOVES, NULL, NULL, "CLAWED GRIPS", true },
	{ CU_BELT, NULL, NULL, "STANDARD" },
	{ CU_BELT, NULL, NULL, "AMMO BELT", true },
	{ CU_BELT, NULL, NULL, "CHAMPION'S GIRDLE", true },
	{ CU_PANTS, NULL, NULL, "STANDARD" },
	{ CU_PANTS, NULL, NULL, "CHAIN LEGGINGS", true },
	{ CU_PANTS, NULL, NULL, "WAR KILT", true },
	{ CU_BOOTS, NULL, NULL, "STANDARD" },
	{ CU_BOOTS, NULL, NULL, "IRON GREAVES", true },
	{ CU_BOOTS, NULL, NULL, "JUMP BOOTS", true },
	{ CU_TRINKET, NULL, NULL, "NONE" },
	{ CU_TRINKET, NULL, NULL, "QUAD CHARM", true },
	{ CU_TRINKET, NULL, NULL, "RING OF SHADOWS", true },
	{ CU_TRINKET, NULL, NULL, "ELDER SIGIL", true },
};
#define CU_PARTS ((int)(sizeof(cu_parts) / sizeof(cu_parts[0])))

// ---- the card --------------------------------------------------------------

enum { CU_PORTRAIT, CU_COVER, CU_FRAME, CU_KINDS };
static const qwl_kind_t cu_kinds[CU_KINDS] = { [CU_PORTRAIT] = QWL_KIND_AVATAR, [CU_COVER] = QWL_KIND_COVER, [CU_FRAME] = QWL_KIND_FRAME };
static const char *const cu_kind_names[CU_KINDS] = { "PORTRAITS", "COVERS", "FRAMES" };
static const char *const cu_kind_none[CU_KINDS] = { "DEFAULT PORTRAIT", "DEFAULT COVER", "NO FRAME" };   // nothing of it worn

// The starter portraits: everyone's, and not in the catalog (the web's
// AVATARS' first five). Item index i (CuItem): these first, then the catalog.
#define CU_STARTERS 5
static const qwl_item_t cu_starters[CU_STARTERS] = {
	{ "default-1", "Recruit 1", QWL_KIND_AVATAR, "", 0, 0, -1, 0, 0 },
	{ "default-2", "Recruit 2", QWL_KIND_AVATAR, "", 0, 0, -1, 0, 0 },
	{ "default-3", "Recruit 3", QWL_KIND_AVATAR, "", 0, 0, -1, 0, 0 },
	{ "default-4", "Recruit 4", QWL_KIND_AVATAR, "", 0, 0, -1, 0, 0 },
	{ "default-5", "Recruit 5", QWL_KIND_AVATAR, "", 0, 0, -1, 0, 0 },
};
#define CU_ITEMS (CU_STARTERS + QWL_CATALOG_COUNT)

// A kind's groups, as the Shop sorts them (a tier, or the beta-era covers:
// starter, the free ones, or not); its list ends at the first without a label.
#define CU_GROUPS 5   // a kind's groups at most
typedef struct { const char *label, *tier; int legacy, starter; } qwl_cu_group_t;
static const qwl_cu_group_t cu_groups[CU_KINDS][CU_GROUPS + 1] = {
	{ { "STARTER", NULL, -1, 1 }, { "SEASON 1", NULL, -1, 0 } },
	{ { "DEFAULT", NULL, 1, 1 }, { "PREMIUM", "premium", 0, -1 }, { "LIVING", "living", 0, -1 }, { "STATIC", "static", 0, -1 }, { "LEGACY", NULL, 1, 0 } },
	{ { "SIGNATURE", "signature", -1, -1 }, { "STANDARD", "standard", -1, -1 }, { "BASIC", "basic", -1, -1 } },
};

#define CU_TILES 128

static const char *const cu_view_names[CU_VIEWS] = { [CU_VIEW_PROFILE] = "PROFILE", [CU_VIEW_HERO] = "HERO" };

enum {
	HIT_CUSLOT0 = QWL_HITS_CUSTOM, HIT_CUSLOT_LAST = HIT_CUSLOT0 + CU_SLOTS - 1,   // HERO: his slots down the left
	HIT_CUKIND0, HIT_CUKIND_LAST = HIT_CUKIND0 + CU_KINDS - 1,       // PROFILE: the kinds down the left
	HIT_CUPART0, HIT_CUPART_LAST = HIT_CUPART0 + CU_PARTS - 1,       // the open slot's parts (index into cu_parts)
	HIT_CUTILE0, HIT_CUTILE_LAST = HIT_CUTILE0 + CU_TILES - 1,       // the open kind's tiles on screen
	HIT_CUEQUIP_GEAR, HIT_CUEQUIP_CARD, HIT_CUSHOP
};
typedef char cu_hits_fit[(int)HIT_CUSHOP < (int)QWL_HITS_RELICS ? 1 : -1];   // its ids stay under the next range's

#define CU_EDGE      WP(22)    // under the sub-bar, over the footer
#define CU_COL_GAP   WP(30)    // between a view's columns
#define CU_KIND_W    WP(290)   // PROFILE: the kinds' list
#define CU_KIND_H    WP(48)    // ...a kind's row
#define CU_ROW_GAP   WP(6)     // between a list's rows
#define CU_CARD_W    WP(240)   // ...your card under them, at most
#define CU_TILE      WP(112)   // ...the tiles (a cover's 3:4, the rest square)
#define CU_TILE_GAP  WP(10)
#define CU_GROUP_H   WP(30)    // ...a group's name over its tiles (only when the kind has more than one)
#define CU_NAME_PX   WP(58)    // HERO: his name, top left
#define CU_SLOT      WP(46)    // ...a slot's box down the left, at most
#define CU_SLOT_GAP  WP(5)
#define CU_RAIL_PAD  WP(6)     // ...the boxes inside their column
#define CU_LIST_W    WP(330)   // ...the open slot's parts beside them
#define CU_PART_H    WP(54)    // ...a part's row
#define CU_LIST_PAD  WP(8)
#define CU_EQUIP_W   WP(200)
#define CU_EQUIP_H   WP(42)
#define CU_ART_SAMPLE 1.25f   // the parts' pictures: drawn this sharp (the frame's model atlas is shared with him: room for all)
#define CU_HERO_SAMPLE 1.5f   // ...and him

static int cu_view;                      // PROFILE / HERO
static int cu_slot;                      // HERO's slot open
static int cu_worn[CU_SLOTS];            // a slot's part he wears: its nth in cu_parts (0: the slot's first)
static int cu_try = -1;                  // the part picked, tried on (index into cu_parts), -1 none
static int cu_kind = CU_COVER;           // PROFILE's kind open
static int cu_sel = -1;                  // the tile picked, tried on (a catalog index), -1 none
TRANSIENT static int    cu_tile[CU_TILES];         // region slot -> catalog index
TRANSIENT static double cu_t0 = -10;               // the view's entrance
TRANSIENT static double cu_list_t0 = -10;          // the list's / tiles' entrance: a slot or a kind picked
TRANSIENT static qwl_glide_t cu_kind_line;         // the open kind's row, easing to it
TRANSIENT static float  cu_stage;                  // the ground's lit stage, easing toward HERO's...
TRANSIENT static double cu_stage_at = -10;         // ...as of then
TRANSIENT static qwl_gaze_t cu_look;               // his eyes on the pointer, here
TRANSIENT static qwl_turn_t cu_turn = { 0, false, -100, 0, { 0, 0, 0, 0 } };   // him, as the pointer turned him (over: where he stands, as last drawn)
TRANSIENT static qwl_me_t cu_me;                   // the signed-in player as what's below was made (CuRefresh)
TRANSIENT static int    cu_own_gen = -1;           // what's owned as of (QWL_API_OwnedGen), what's below made from...
TRANSIENT static qbool  cu_own[CU_ITEMS];          // ...each item yours...
TRANSIENT static int    cu_own_n[CU_KINDS];        // ...how many of each kind...
TRANSIENT static int    cu_worn_i[CU_KINDS];       // ...the one of each you wear (-1 none)...
TRANSIENT static int    cu_grp_n[CU_KINDS][CU_GROUPS];     // ...how many in each of its groups...
TRANSIENT static int    cu_order[CU_KINDS][CU_ITEMS];      // ...and each kind's, group after group (cu_grp_n of each)

// The part of slot s that's its nth, -1 none.
static int CuPartOf(int s, int nth)
{
	int i;
	for (i = 0; i < CU_PARTS; i++) if (cu_parts[i].slot == s && !nth--) return i;
	return -1;
}

// How many slot s lists; ready: only the ones made (not the placeholders).
static int CuSlotCount(int s, qbool ready)
{
	int i, n = 0;
	for (i = 0; i < CU_PARTS; i++) n += cu_parts[i].slot == s && (!ready || !cu_parts[i].soon);
	return n;
}

// The part slot s is worn with: the one picked if it's this slot's, else the one he wears.
static int CuShown(int s, qbool trying)
{
	int w = CuPartOf(s, cu_worn[s]);
	if (w >= 0 && cu_parts[w].soon) w = -1;   // (kept from before it was a placeholder)
	if (trying && cu_try >= 0 && cu_parts[cu_try].slot == s) return cu_try;
	return w >= 0 ? w : CuPartOf(s, 0);
}

// His wear list: each slot's part (STANDARD: none), comma separated. One
// static buffer (till the next call): main thread.
static const char *CuWear(qbool trying)
{
	static char buf[256];
	int s;
	buf[0] = 0;
	for (s = 0; s < CU_SLOTS; s++) {
		int p = CuShown(s, trying);
		if (p < 0 || !cu_parts[p].part) continue;
		if (buf[0]) strlcat(buf, ",", sizeof(buf));
		strlcat(buf, cu_parts[p].part, sizeof(buf));
	}
	return buf;
}

const char *Customization_HeroWear(void)
{
	return CuWear(false);
}

void Customization_Prefetch(void)
{
	int i;
	UI_PreloadModel(QWL_HERO_MODEL);
	for (i = 0; i < CU_PARTS; i++) if (cu_parts[i].preview) UI_PreloadModel(cu_parts[i].preview);
}

static const qwl_item_t *CuItem(int i)
{
	return i < CU_STARTERS ? &cu_starters[i] : &qwl_catalog[i - CU_STARTERS];
}

// The career wins a beta-era cover is yours at (cover-N): 0 the free
// starters, -1 not one. Must match the server's _cover_required_wins
// (backend/api/app/config.py), which grants them.
static int CuCoverWins(const qwl_item_t *it)
{
	static const int ordinary[4] = { 15, 40, 85, 150 };
	int n;
	if (it->kind != QWL_KIND_COVER || !it->legacy || strncmp(it->id, "cover-", 6)) return -1;
	n = atoi(it->id + 6);
	if (n >= 1 && n <= 12) return 0;
	if (n >= 29 && n <= 36) return ordinary[(n - 29) / 2];
	if (n >= 13 && n <= 28) return n <= 15 ? 190 : n <= 18 ? 235 : n <= 22 ? 285 : n <= 25 ? 340 : 400;
	if (n >= 37 && n <= 52) return 500;
	return -1;
}

static qbool CuInGroup(const qwl_item_t *it, const qwl_cu_group_t *g)
{
	if (g->legacy >= 0 && it->legacy != g->legacy) return false;
	if (g->starter >= 0 && (it->kind == QWL_KIND_COVER ? CuCoverWins(it) == 0 : !strncmp(it->id, "default-", 8)) != g->starter) return false;
	return !g->tier || !strcmp(it->tier, g->tier);
}

// What's theirs, made again only when who's signed in changes (what they
// wear, their wins) or what they own comes back: an item's yours bought, a
// starter, a beta-era cover your wins have earned, or worn (whatever the rest
// says).
static void CuRefresh(void)
{
	const qwl_me_t *me = Me_Now();
	int gen = QWL_API_OwnedGen(), i, k, g;
	qbool same = me->career_wins == cu_me.career_wins && !strcmp(me->avatar_id, cu_me.avatar_id)
	             && !strcmp(me->cover_id, cu_me.cover_id) && !strcmp(me->frame_id, cu_me.frame_id);
	if (same && gen == cu_own_gen) return;
	cu_me = *me;
	cu_own_gen = gen;
	memset(cu_own_n, 0, sizeof(cu_own_n));
	memset(cu_grp_n, 0, sizeof(cu_grp_n));
	for (k = 0; k < CU_KINDS; k++) cu_worn_i[k] = -1;
	for (i = 0; i < CU_ITEMS; i++) {
		const qwl_item_t *it = CuItem(i);
		int need = CuCoverWins(it);
		qbool worn = Item_WornBy(&cu_me, it);
		cu_own[i] = (need >= 0 && cu_me.career_wins >= need) || worn || QWL_API_Owns(it->id);
		for (k = 0; k < CU_KINDS; k++) {
			if (it->kind != cu_kinds[k]) continue;
			cu_own_n[k] += cu_own[i];
			if (worn && cu_worn_i[k] < 0) cu_worn_i[k] = i;
		}
	}
	for (k = 0; k < CU_KINDS; k++) {
		int n = 0;
		for (g = 0; cu_groups[k][g].label; g++) {
			for (i = 0; i < CU_ITEMS; i++) {
				if (n == CU_ITEMS || !cu_own[i] || CuItem(i)->kind != cu_kinds[k] || !CuInGroup(CuItem(i), &cu_groups[k][g])) continue;
				cu_order[k][n++] = i;
				cu_grp_n[k][g]++;
			}
		}
	}
}

// Item i is yours, and of the kind behind tab `kind`.
static qbool CuOwned(int i, int kind)
{
	return cu_own[i] && CuItem(i)->kind == cu_kinds[kind];
}

// The card's item tried on: the one picked, while this tab is up.
const qwl_item_t *Customization_Preview(void)
{
	return cu_sel >= 0 && cu_sel < CU_ITEMS ? CuItem(cu_sel) : NULL;
}

void Customization_Enter(void)
{
	cu_t0 = cu_list_t0 = UI_Now();
	cu_sel = cu_try = -1;
	UI_TurnReset(&cu_turn);
	QWL_API_ActionClear();
}

const char *Customization_ViewLabel(int i)
{
	return i >= 0 && i < CU_VIEWS ? cu_view_names[i] : NULL;
}

int Customization_View(void)
{
	return cu_view;
}

void Customization_SetView(int v)
{
	v = bound(0, v, CU_VIEWS - 1);
	if (v != cu_view) {
		cu_view = v;
		cu_t0 = cu_list_t0 = UI_Now();
		UI_ScrollReset(&prof_scroll);
		UI_TurnReset(&cu_turn);
	}
	Sound_Play(QWL_SND_TICK);
}

// Once a frame the page is up: the stage eases toward HERO's while it's
// showing (`here`: this tab is up), else back to the greys; away from the
// page a while, it starts from the greys.
float Customization_Stage(qbool here)
{
	double now = UI_Now(), dt = now - cu_stage_at;
	cu_stage_at = now;
	if (dt > 2 * UI_STALL) cu_stage = 0;   // (not asked last frame: the page wasn't up)
	else cu_stage += ((here && cu_view == CU_VIEW_HERO ? 1.0f : 0.0f) - cu_stage) * (float)min(1.0, dt * 5);
	return cu_stage;
}

// Dragging him left / right turns him (HERO's alone: he's not on PROFILE).
void Customization_Mouse(const mouse_state_t *ms)
{
	if (cu_view == CU_VIEW_HERO) UI_TurnMouse(&cu_turn, ms);
}

// Element i of an entrance from t0 (0..1).
static float CuIn(double t0, int i)
{
	return Stagger(ViewClock(t0), min(i, 24), 0.03f, 0.5f);
}

// ---------------------------------------------------------------------------
// shared

// Worn: a check on the accent, a disc of radius rad round (cx, cy).
static void Draw_CuCheck(float cx, float cy, float rad)
{
	UI_Circle(cx, cy, rad, COL_ACCENT);
	UI_PicTint(RCentered(Rect(cx, cy, 0, 0), rad * 1.3f, rad * 1.3f), "icon-check", COL_WHITE, 1.0f);
}

// A tile's marks: worn, a check in its corner; picked, the accent round it.
static void Draw_CuMarks(qwl_rect_t r, qbool worn, qbool picked, qbool hot)
{
	if (worn) {
		float cs = min(r.w, WP(150)) * 0.2f;
		Draw_CuCheck(r.x + r.w - cs * 0.8f, r.y + cs * 0.8f, cs * 0.55f);
	}
	if (picked) UI_NineSlice(r, QWL_RADIUS_SOFT, "rim-accent", 1.0f);
	else if (hot) UI_NineSlice(r, QWL_RADIUS_SOFT, "rim-dim", 1.0f);
}

static qwl_text_t CuPillText(color_t c)
{
	qwl_text_t t = TLabel(WP(10), c);
	t.track = 0.3f;
	return t;
}

// A pill's height, its text's caps padded.
static float CuPillH(void)
{
	return UI_CapHeight(CuPillText(COL_WHITE)) + WP(16);
}

// A pill: its text in c on the dark, centred on cx (HA_CENTER) or ending at x
// (HA_RIGHT). Returns its height.
static float Draw_CuPill(float x, float y, qwl_halign_t ha, const char *s, color_t c)
{
	qwl_text_t t = CuPillText(c);
	float w = UI_TextWidth(t, s) + WP(28), h = CuPillH();
	x = ha == HA_RIGHT ? x - w : ha == HA_CENTER ? x - w / 2 : x;
	UI_Card(Rect(x, y, w, h), COL_SURFACE);
	UI_TextAt(x + WP(14), y + WP(8), t, s);
	return h;
}

// ---------------------------------------------------------------------------
// HERO

// A part's picture in a (cut to its box t): its own model, turning slowly;
// STANDARD, that part of him (his model, cut to the slot's stretch of him).
static void Draw_CuPartArt(qwl_rect_t t, qwl_rect_t a, int p, float lit)
{
	const qwl_cu_part_t *pt = &cu_parts[p];
	UI_ClipBegin(RInset(t, 1));
	if (cu_slots[pt->slot].hi <= cu_slots[pt->slot].lo && !pt->preview) {   // nothing of him there: a placeholder's lock, else nothing
		if (pt->soon) UI_PicTint(RCentered(a, a.h * 0.42f, a.h * 0.42f), "icon-lock", COL_FG_FAINT, 1.0f);
		UI_ClipEnd();
		return;
	}
	UI_ModelSample(CU_ART_SAMPLE);
	if (pt->preview && !pt->soon) UI_Model(a.x + a.w / 2, a.y + a.h * 0.96f, a.h * 0.7f, pt->preview, (float)UI_AnimTime() * 25 + p * 90, 8, 1.45f, COL_ACCENT, lit, NULL, 1);
	else {   // the slot's stretch of him (a placeholder: in shadow)
		float h = a.h / (cu_slots[pt->slot].hi - cu_slots[pt->slot].lo);
		UI_Model(a.x + a.w / 2, a.y + a.h + cu_slots[pt->slot].lo * h, h, QWL_HERO_MODEL, 20, 4, 1, pt->soon ? COL_FG_FAINT : COL_ACCENT, pt->soon ? 0 : lit, NULL, 1);
	}
	UI_ClipEnd();
}

// Slot s's box down the left: the part in it (the one tried on, if it's this
// slot's); the open one sunk in the accent and edged in it.
static void Draw_CuSlot(qwl_rect_t r, int s, float e)
{
	int id = HIT_CUSLOT0 + s;
	qbool hot = UI_Hover() == id, open = s == cu_slot;
	float old = PushAlpha(e);
	UI_GrowBegin(id, r);
	UI_Box(r, open ? COL_ACCENT_SHADE : hot ? COL_ROW_HOT : COL_ROW_TOP);
	Draw_CuPartArt(r, RInset(r, WP(4)), CuShown(s, true), open || hot ? 1.0f : 0.55f);
	if (open) UI_NineSlice(r, QWL_RADIUS_SOFT, "rim-accent", 1.0f);
	else if (hot) UI_NineSlice(r, QWL_RADIUS_SOFT, "rim-dim", 1.0f);
	UI_Region(id, r);
	UI_GrowEnd();
	PopAlpha(old);
}

// Part p's row in the list: its picture, its name; worn, a check at its end;
// tried on, sunk in the accent and edged in it.
static void Draw_CuPartRow(qwl_rect_t r, int p, float e)
{
	int id = HIT_CUPART0 + p;
	qbool hot = UI_Hover() == id, picked = p == cu_try, worn = p == CuShown(cu_parts[p].slot, false), soon = cu_parts[p].soon;
	qwl_rect_t pic = Rect(r.x + WP(6), r.y + WP(6), r.h - WP(12), r.h - WP(12));
	qwl_text_t t = THead(WP(15), picked || worn ? COL_WHITE : hot ? COL_FG : soon ? COL_FG_DIM : COL_FG_2);
	float old = PushAlpha(e);
	t.track = 0.04f;
	UI_GrowBegin(id, r);   // under the pointer all of it grows a little
	if (picked || hot) UI_Box(r, picked ? COL_ACCENT_SHADE : COL_ROW_HOT);
	UI_Box(pic, COL_ROW_TOP);
	Draw_CuPartArt(pic, pic, p, picked || hot || worn ? 1.0f : 0.6f);
	UI_TextFit(pic.x + pic.w + WP(14), r.y + (r.h - UI_CapHeight(t)) / 2, t, r.w - pic.w - WP(100), cu_parts[p].label);
	if (soon) {   // locked: SOON and a lock at its end
		qwl_text_t k = TLabel(WP(9), COL_FG_FAINT);
		float ls = WP(14);
		k.track = 0.3f;
		UI_PicTint(Rect(r.x + r.w - WP(16) - ls, r.y + (r.h - ls) / 2, ls, ls), "icon-lock", COL_FG_DIM, 1.0f);
		UI_TextBox(Rect(r.x, r.y + (r.h - UI_CapHeight(k)) / 2, r.w - WP(26) - ls, 0), k, HA_RIGHT, VA_TOP, "SOON");
	}
	if (worn) Draw_CuCheck(r.x + r.w - WP(22), r.y + r.h / 2, WP(9));
	if (picked) UI_NineSlice(r, QWL_RADIUS_SOFT, "rim-accent", 1.0f);
	UI_Region(id, r);
	UI_GrowEnd();
	PopAlpha(old);
}

// His name, his slots down the left in their column, the open one's parts
// listed beside it.
static void Draw_CuLoadout(float x, float top, float bottom)
{
	qwl_text_t nm = THead(CU_NAME_PX, COL_WHITE), sub = TLabel(WP(12), COL_FG_2);
	qwl_rect_t rail, list;
	float y, bs;
	int s, i, n = 0;
	float old = PushAlpha(CuIn(cu_t0, 0));

	// his name, the slot open and how many it has
	nm.track = 0.02f; sub.track = 0.3f;
	UI_TextAt(x, top + WP(8) * (1 - CuIn(cu_t0, 0)), nm, "WARRIOR");
	y = top + UI_CapHeight(nm) + WP(14);
	UI_TextAt(x + WP(3), y, sub, va("%s  %d/%d", cu_slots[cu_slot].name, CuSlotCount(cu_slot, true), CuSlotCount(cu_slot, false)));
	PopAlpha(old);
	y += UI_CapHeight(sub) + WP(26);

	// the slots' column, the boxes as big as fits
	bs = min(CU_SLOT, (bottom - y - 2 * CU_RAIL_PAD - (CU_SLOTS - 1) * CU_SLOT_GAP) / CU_SLOTS);
	rail = Rect(x, y, bs + 2 * CU_RAIL_PAD, CU_SLOTS * bs + (CU_SLOTS - 1) * CU_SLOT_GAP + 2 * CU_RAIL_PAD);
	old = PushAlpha(CuIn(cu_t0, 1));
	UI_Box(rail, COL_SURFACE);
	PopAlpha(old);
	for (s = 0; s < CU_SLOTS; s++)
		Draw_CuSlot(Rect(rail.x + CU_RAIL_PAD, rail.y + CU_RAIL_PAD + s * (bs + CU_SLOT_GAP), bs, bs), s, CuIn(cu_t0, 2 + s));

	// the open slot's parts, as tall as the column
	list = Rect(rail.x + rail.w + WP(8), rail.y, CU_LIST_W, rail.h);
	old = PushAlpha(CuIn(cu_t0, 2));
	UI_Box(list, COL_SURFACE);
	PopAlpha(old);
	for (i = 0; i < CU_PARTS; i++) {
		if (cu_parts[i].slot != cu_slot) continue;
		Draw_CuPartRow(Rect(list.x + CU_LIST_PAD, list.y + CU_LIST_PAD + n * (CU_PART_H + CU_ROW_GAP), list.w - 2 * CU_LIST_PAD, CU_PART_H), i, CuIn(cu_list_t0, 1 + n));
		n++;
	}
}

// The open slot's part on show is one tried on, not the one he wears.
static qbool CuTrying(void)
{
	return cu_try >= 0 && cu_parts[cu_try].slot == cu_slot && cu_try != CuShown(cu_slot, false);
}

// The part on show, named on the right (ending at `right`, its middle at y):
// its name, its slot, whether he wears it.
static void Draw_CuPartInfo(float right, float y)
{
	int p = CuShown(cu_slot, true);
	qbool trying = CuTrying();
	qwl_text_t nm = THead(WP(42), COL_WHITE), note = TLabel(WP(10.5f), trying ? COL_FG_2 : COL_FG_DIM);
	float old = PushAlpha(CuIn(cu_list_t0, 2)), w = WP(420);
	nm.track = 0.02f; note.track = 0.25f;
	y -= UI_CapHeight(nm);
	UI_TextBox(Rect(right - w, y + WP(8) * (1 - CuIn(cu_list_t0, 2)), w, 0), nm, HA_RIGHT, VA_TOP, cu_parts[p].label);
	y += UI_CapHeight(nm) + WP(16);
	y += Draw_CuPill(right, y, HA_RIGHT, cu_slots[cu_slot].name, COL_ACCENT) + WP(22);
	UI_TextBox(Rect(right - w, y, w, 0), note, HA_RIGHT, VA_TOP,
	           cu_parts[p].soon ? "COMING SOON" : !cu_parts[p].part && !cu_parts[p].preview && cu_slots[cu_slot].hi <= cu_slots[cu_slot].lo ? "NOTHING WORN HERE YET"
	           : trying ? "TRYING ON  -  EQUIP TO KEEP IT" : "WORN");
	PopAlpha(old);
}

static void Draw_CuHero(float dt)
{
	float x0 = SUBNAV_X, right = CW - SUBNAV_X, top = SUBNAV_BOTTOM + CU_EDGE, bottom = PAGE_BOTTOM - CU_EDGE;
	float foot = bottom - CU_EQUIP_H - WP(30), hh = foot - SUBNAV_BOTTOM - WP(14);
	float list_r = x0 + CU_SLOT + 2 * CU_RAIL_PAD + WP(8) + CU_LIST_W, cx = (list_r + right - WP(300)) / 2;
	float e = CuIn(cu_t0, 1);

	// left alone, he eases back to facing you
	if (UI_TurnIdle(&cu_turn)) cu_turn.yaw -= cu_turn.yaw * min(1.0f, dt * 3);

	// him, in the room's light: a pool round him, the floor's line under him
	UI_BlendAdd();
	UI_PicTint(RCentered(Rect(cx, foot - hh * 0.45f, 0, 0), hh * 1.4f, hh * 1.3f), "glow-white", COL_ACCENT, 0.10f * e);
	UI_PicTint(RCentered(Rect(cx, foot, 0, 0), hh * 1.2f, WP(2)), "line-fade", COL_WHITE, 0.22f * e);
	UI_BlendNormal();
	// the loadout first: its pictures take their room in the frame's model atlas before him
	Draw_CuLoadout(x0, top, bottom);
	Draw_HeroGlow(cx, foot, hh, COL_ACCENT, e);
	cu_turn.over = Rect(cx - hh * 0.3f, foot - hh, hh * 0.6f, hh);
	UI_ModelSample(CU_HERO_SAMPLE);
	Draw_Hero(cx, foot, hh, cu_turn.yaw, COL_ACCENT, &cu_look, 1, CuWear(true), dt, e);
	Draw_CuPartInfo(right, foot - hh * 0.5f);

	// EQUIP at his feet, a hint how to turn him under it
	{
		int p = CuShown(cu_slot, true);
		qbool trying = CuTrying();
		qwl_text_t h = TLabel(WP(9), COL_FG_FAINT);
		qwl_rect_t b = Rect(cx - CU_EQUIP_W / 2, foot + WP(18), CU_EQUIP_W, CU_EQUIP_H);
		float old = PushAlpha(CuIn(cu_t0, 4));
		h.track = 0.3f;
		if (cu_parts[p].soon) UI_Button(HIT_CUEQUIP_GEAR, b, BTN_MUTED, "COMING SOON", 0);
		else UI_Button(HIT_CUEQUIP_GEAR, b, trying ? BTN_PRIMARY : BTN_MUTED, trying ? "EQUIP" : "EQUIPPED", trying ? 0.2f : 0);
		UI_TextBox(Rect(b.x - WP(100), b.y + b.h + WP(12), b.w + WP(200), 0), h, HA_CENTER, VA_TOP, "DRAG TO TURN HIM");
		PopAlpha(old);
	}
}

// ---------------------------------------------------------------------------
// PROFILE

// A tile: the item on its own ground, lit from below in its rarity.
static void Draw_CuTile(qwl_rect_t r, int ci, int slot, float e)
{
	const qwl_item_t *it = CuItem(ci);
	int id = slot >= 0 ? HIT_CUTILE0 + slot : -1;
	qbool hot = id >= 0 && UI_Hover() == id;
	float old = PushAlpha(e);
	UI_GrowBeginK(r, id >= 0 ? UI_HoverKQuick(id) : 0);   // under the pointer all of it grows a little
	UI_Box(r, hot ? COL_ROW_HOT : COL_ROW_TOP);
	if (it->kind != QWL_KIND_COVER) UI_NineSlice(r, QWL_RADIUS_SOFT, RarityTint(it->rarity), 0.3f);
	Draw_ItemArt(it->kind == QWL_KIND_COVER ? r : RInset(r, r.w * 0.08f), it, 1.0f, hot);
	if (it->kind == QWL_KIND_COVER) UI_NineSlice(r, QWL_RADIUS_SOFT, RarityTint(it->rarity), 0.45f);
	Draw_CuMarks(r, Item_WornBy(&cu_me, it), ci == cu_sel, hot);
	if (slot >= 0 && slot < CU_TILES) {
		cu_tile[slot] = ci;
		UI_Region(id, r);
	}
	UI_GrowEnd();
	PopAlpha(old);
}

// The open kind's tiles in `area`, scrolled by prof_scroll, its groups in
// order (each named over its tiles when there are more than one); only what
// you own (CuRefresh's). Returns how tall they run (0: none).
static float Draw_CuTiles(qwl_rect_t area)
{
	float tw = CU_TILE, th = cu_kind == CU_COVER ? tw * 4 / 3 : tw, top = area.y - prof_scroll.pos, y = top;
	int cols = max(1, (int)((area.w + CU_TILE_GAP) / (tw + CU_TILE_GAP))), g, end, slot = 0, n = 0;

	for (g = 0; cu_groups[cu_kind][g].label; g++) {
		const qwl_cu_group_t *grp = &cu_groups[cu_kind][g];
		int count = cu_grp_n[cu_kind][g], col = 0;
		if (!count) continue;
		if (n) y += WP(16);
		if (cu_groups[cu_kind][1].label) {   // its name, how many, a hairline under
			qwl_text_t t = TLabel(WP(10), COL_FG_2), c = TLabel(WP(10), COL_FG_DIM);
			t.track = 0.3f; c.track = 0.2f;
			UI_TextAt(area.x, y, t, grp->label);
			UI_TextBox(Rect(area.x, y, area.w, 0), c, HA_RIGHT, VA_TOP, va("%d", count));
			UI_Fill(Rect(area.x, y + UI_CapHeight(t) + WP(10), area.w, 1), COL_RULE);
			y += CU_GROUP_H;
		}
		for (end = n + count; n < end; n++) {   // (n: the kind's nth tile, cu_order's)
			qwl_rect_t r = Rect(area.x + col * (tw + CU_TILE_GAP), y, tw, th);
			if (r.y + r.h >= area.y - WP(20) && r.y <= area.y + area.h + WP(20)) {
				if (slot == CU_TILES) QWL_TableFull("customization tiles (CU_TILES)", CU_TILES);   // (drawn, not pressable)
				Draw_CuTile(r, cu_order[cu_kind][n], slot < CU_TILES ? slot++ : -1, CuIn(cu_list_t0, 1 + n));
			}
			if (++col == cols) { col = 0; y += th + CU_TILE_GAP; }
		}
		if (col) y += th + CU_TILE_GAP;
		y -= CU_TILE_GAP;
	}
	return y - top;
}

// The kinds down the left from top: a row each, its name and how many you
// own, the open one filled in the accent (easing to it). Returns their foot.
static float Draw_CuKinds(float x, float top, float dt)
{
	int i;
	float old;
	for (i = 0; i < CU_KINDS; i++) {
		qwl_rect_t r = Rect(x, top + i * (CU_KIND_H + CU_ROW_GAP), CU_KIND_W, CU_KIND_H);
		if (i == cu_kind) continue;
		old = PushAlpha(CuIn(cu_t0, 1 + i));
		UI_GrowBegin(HIT_CUKIND0 + i, r);   // under the pointer all of it grows a little (the open one's fill: Draw_PickedRow's)
		UI_Box(r, UI_Hover() == HIT_CUKIND0 + i ? COL_ROW_HOT : COL_ROW);
		UI_GrowEnd();
		PopAlpha(old);
	}
	Draw_PickedRow(&cu_kind_line, x, CU_KIND_W, top, cu_kind * (CU_KIND_H + CU_ROW_GAP), CU_KIND_H, HIT_CUKIND0 + cu_kind, dt);
	for (i = 0; i < CU_KINDS; i++) {
		qwl_rect_t r = Rect(x, top + i * (CU_KIND_H + CU_ROW_GAP), CU_KIND_W, CU_KIND_H);
		qbool on = i == cu_kind;
		qwl_text_t t = THead(WP(15), on ? COL_WHITE : COL_FG_2), c = TLabel(WP(10), on ? COL_WHITE : COL_FG_DIM);
		t.track = 0.05f; c.track = 0.2f;
		old = PushAlpha(CuIn(cu_t0, 1 + i));
		UI_GrowBegin(HIT_CUKIND0 + i, r);   // ...its words with it
		UI_TextAt(r.x + WP(18), r.y + (r.h - UI_CapHeight(t)) / 2, t, cu_kind_names[i]);
		UI_TextBox(Rect(r.x, r.y + (r.h - UI_CapHeight(c)) / 2, r.w - WP(18), 0), c, HA_RIGHT, VA_TOP, va("%d", cu_own_n[i]));
		UI_Region(HIT_CUKIND0 + i, r);
		UI_GrowEnd();
		PopAlpha(old);
	}
	return top + CU_KINDS * (CU_KIND_H + CU_ROW_GAP) - CU_ROW_GAP;
}

// Your card as it'd look, in the column under the kinds (x, top..bottom, as
// wide as they are): PREVIEW over it, it in the light of the item on show;
// under it that item's name and rarity, EQUIP at the column's foot (EQUIPPED
// while it's the one you wear; what came of the last, under it).
static void Draw_CuPreview(float x, float top, float bottom, const qwl_card_t *wear, const qwl_item_t *it, const qwl_item_t *show, color_t light)
{
	char msg[128];
	qwl_act_state_t ast = QWL_API_Action(msg, sizeof(msg));
	qbool worn = !it || Item_WornBy(&cu_me, it);
	qwl_text_t lab = TLabel(WP(10), COL_FG_DIM), nm = THead(WP(19), COL_WHITE), res = TLabel(WP(9), ast == QWL_ACT_FAILED ? COL_LOSS : COL_WIN);
	qwl_rect_t b = Rect(x, bottom - CU_EQUIP_H, CU_KIND_W, CU_EQUIP_H), card;
	float e = CuIn(cu_t0, 1 + CU_KINDS), pill = CuPillH(), info, ch, cw, y, old = PushAlpha(e);
	lab.track = 0.35f; nm.track = 0.03f; res.track = 0.25f;

	UI_TextAt(x, top, lab, "PREVIEW");
	UI_Fill(Rect(x + UI_TextWidth(lab, "PREVIEW") + WP(12), top + UI_CapHeight(lab) / 2, CU_KIND_W - UI_TextWidth(lab, "PREVIEW") - WP(12), 1), COL_RULE);
	top += UI_CapHeight(lab) + WP(20);

	// the card, as big as leaves room under it for the name, the rarity, EQUIP
	info = WP(20) + UI_CapHeight(nm) + WP(14) + pill + WP(22) + CU_EQUIP_H;
	cw = min(CU_CARD_W, (bottom - top - info) * 3 / 4);
	ch = cw * 4 / 3;
	card = Rect(x + (CU_KIND_W - cw) / 2, top + WP(10) * (1 - e), cw, ch);
	UI_BlendAdd();
	UI_PicTint(RCentered(card, cw * 1.8f, ch * 1.3f), "glow-white", light, 0.16f * e);
	UI_BlendNormal();
	UI_Drop(card, 18, 1.0f);
	UI_ProfileCard(card, wear);

	y = top + ch + WP(20);
	UI_TextBox(Rect(x - WP(10), y, CU_KIND_W + WP(20), 0), nm, HA_CENTER, VA_TOP, UI_Upper(show ? show->name : cu_kind_none[cu_kind]));
	y += UI_CapHeight(nm) + WP(14);
	if (show) Draw_CuPill(x + CU_KIND_W / 2, y, HA_CENTER, RarityName(show->rarity), light);
	UI_Button(HIT_CUEQUIP_CARD, b, worn ? BTN_MUTED : BTN_PRIMARY, ast == QWL_ACT_BUSY ? "ONE MOMENT..." : worn ? "EQUIPPED" : "EQUIP", worn ? 0 : 0.2f);
	if (ast == QWL_ACT_OK || ast == QWL_ACT_FAILED) UI_TextBox(Rect(x - WP(10), b.y + b.h + WP(10), CU_KIND_W + WP(20), 0), res, HA_CENTER, VA_TOP, msg);
	PopAlpha(old);
}

// Down the left the kinds, your card under them (the item on show named
// under it, EQUIP); on the right the open kind's name, how many you own, the
// Shop's button, its tiles.
static void Draw_CuProfile(const qwl_card_t *wear, float dt)
{
	float x0 = SUBNAV_X, right = CW - SUBNAV_X, top = SUBNAV_BOTTOM + CU_EDGE, bottom = PAGE_BOTTOM - CU_EDGE;
	qwl_rect_t grid = Rect(x0 + CU_KIND_W + CU_COL_GAP, top, right - (x0 + CU_KIND_W + CU_COL_GAP), bottom - top);
	qwl_rect_t area;
	qwl_text_t hd = THead(WP(22), COL_WHITE), sub = TLabel(WP(10), COL_FG_DIM);
	const qwl_item_t *it = Customization_Preview();
	int wi = cu_worn_i[cu_kind];
	const qwl_item_t *show = it ? it : wi >= 0 ? CuItem(wi) : NULL;
	color_t light = show ? RarityColor(show->rarity, 255) : COL_ACCENT;
	float run, old, head, sb = WP(36);

	Draw_CuPreview(x0, Draw_CuKinds(x0, top, dt) + WP(30), bottom, wear, it, show, light);

	// the open kind: its name, how many you own, the Shop's on the right, a hairline
	hd.track = 0.05f; sub.track = 0.25f;
	old = PushAlpha(CuIn(cu_list_t0, 0));
	head = (sb - UI_CapHeight(hd)) / 2;
	UI_TextAt(grid.x + UI_TextAt(grid.x, grid.y + head, hd, cu_kind_names[cu_kind]) + WP(14), grid.y + head + UI_CapHeight(hd) - UI_CapHeight(sub), sub, va("%d OWNED", cu_own_n[cu_kind]));
	UI_Button(HIT_CUSHOP, Rect(grid.x + grid.w - WP(220), grid.y, WP(220), sb), BTN_MUTED, "GET MORE IN THE SHOP", 0);
	UI_Fill(Rect(grid.x, grid.y + sb + WP(14), grid.w, 1), COL_RULE);
	PopAlpha(old);
	head = sb + WP(30);
	area = Rect(grid.x, grid.y + head, grid.w, grid.h - head);

	UI_ScrollStep(&prof_scroll, dt);
	UI_ClipBegin(Rect(area.x - WP(10), area.y - WP(6), area.w + WP(20), area.h + WP(6)));
	run = Draw_CuTiles(area);
	if (run <= 0) {   // none of these: say so
		qwl_text_t t = THead(WP(16), COL_FG_2), b = TBody(WP(12.5f), COL_FG_DIM);
		float my = area.y + WP(30);
		old = PushAlpha(CuIn(cu_list_t0, 1));
		UI_TextAt(area.x, my, t, va("NO %s YET", cu_kind_names[cu_kind]));
		UI_TextAt(area.x, my + UI_CapHeight(t) + WP(12), b, "Every one you buy in the Shop lands here.");
		PopAlpha(old);
	}
	prof_scroll.max = max(0.0f, run - area.h);
	if (prof_scroll.max > 0) UI_Pic(Rect(area.x - WP(10), area.y + area.h - WP(40), area.w + WP(20), WP(40)), "shade-bottom", 0.85f);   // more below
	UI_ClipEnd();
}

// ---------------------------------------------------------------------------
// the tab

// The whole screen under the sub-bar, the view open. `wear`: what the card
// shows (the picked item already on it: Draw_Profile).
void Draw_Customization(const qwl_card_t *wear, float dt)
{
	cu_view = bound(0, cu_view, CU_VIEWS - 1);   // (values kept from before a live reload may be past them)
	cu_kind = bound(0, cu_kind, CU_KINDS - 1);
	cu_slot = bound(0, cu_slot, CU_SLOTS - 1);
	if (cu_sel >= CU_ITEMS) cu_sel = -1;
	if (cu_try >= CU_PARTS) cu_try = -1;
	CuRefresh();
	if (cu_view == CU_VIEW_HERO) Draw_CuHero(dt);
	else Draw_CuProfile(wear, dt);
}

qbool Customization_Click(int id)
{
	if (id >= HIT_CUSLOT0 && id <= HIT_CUSLOT_LAST) {
		int s = id - HIT_CUSLOT0;
		if (cu_slot != s) { cu_slot = s; cu_try = -1; cu_list_t0 = UI_Now(); }   // another slot: back to what he wears
		Sound_Play(QWL_SND_TICK);
	}
	else if (id >= HIT_CUKIND0 && id <= HIT_CUKIND_LAST) {
		if (cu_kind != id - HIT_CUKIND0) {
			cu_kind = id - HIT_CUKIND0;
			cu_sel = -1;
			cu_list_t0 = UI_Now();
			UI_ScrollReset(&prof_scroll);
			QWL_API_ActionClear();
		}
		Sound_Play(QWL_SND_TICK);
	}
	else if (id >= HIT_CUPART0 && id <= HIT_CUPART_LAST) {
		int p = id - HIT_CUPART0;
		cu_try = cu_try == p ? -1 : p;   // again: back to what he wears
		Sound_Play(QWL_SND_TICK);
	}
	else if (id >= HIT_CUTILE0 && id <= HIT_CUTILE_LAST) {
		int ci = cu_tile[id - HIT_CUTILE0];
		cu_sel = cu_sel == ci ? -1 : ci;   // again: back to what you wear
		QWL_API_ActionClear();
		Sound_Play(QWL_SND_TICK);
	}
	else if (id == HIT_CUEQUIP_GEAR) {
		int s, nth = 0, i;
		if (cu_try < 0 || cu_parts[cu_try].soon) return true;
		s = cu_parts[cu_try].slot;
		for (i = 0; i < cu_try; i++) nth += cu_parts[i].slot == s;
		cu_worn[s] = nth;
		cu_try = -1;
		Sound_Play(QWL_SND_CONFIRM);
	}
	else if (id == HIT_CUEQUIP_CARD) {
		const qwl_item_t *it = Customization_Preview();   // (owned as of the frame drawn)
		if (!it || !CuOwned(cu_sel, cu_kind) || Item_Equipped(it) || QWL_API_Action(NULL, 0) == QWL_ACT_BUSY) return true;
		Item_Equip(it);
		Sound_Play(QWL_SND_CONFIRM);
	}
	else if (id == HIT_CUSHOP) Page_Go(TAB_SHOP);
	else return false;
	return true;
}

void Customization_Persist(qwl_persist_t *p)
{
	PERSIST(p, cu_view);
	PERSIST(p, cu_slot);
	PERSIST(p, cu_worn);
	PERSIST(p, cu_try);
	PERSIST(p, cu_kind);
	PERSIST(p, cu_sel);
}

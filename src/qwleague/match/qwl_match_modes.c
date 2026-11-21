/*
QWLeague match — the modes, as the flow shows them: their queues' names and
what they are, each one's colour, and its living art (PLAY's tiles, the ready
modal's card). The modes themselves are the screen's table (qwl_modes,
qwl_menu.h); their queues, the match's state's.
*/

#include "qwl_match_internal.h"

// ---------------------------------------------------------------------------
// their names

// The mode across the top a queue belongs to (the premade teams to theirs).
int Match_BaseOf(int mi)
{
	int i;
	if (!qwl_modes[mi].arranged) return mi;
	for (i = 0; i < MATCH_BASES; i++) if (qwl_modes[i].team_size == qwl_modes[mi].team_size) return i;
	return 0;
}

// A premade team plays its solo mode's pool: "2on2at" -> "2on2".
void Match_PoolOf(int mode, char *out, size_t size)
{
	strlcpy(out, qwl_modes[Match_BaseOf(mode)].id, size);
}

// A queue's name: "RANKED 1ON1", "QUICK PLAY 2ON2", "PREMADE 4ON4".
const char *Match_ModeName(int code)
{
	const qwl_mode_t *m;
	if (code < 0) return "";
	m = &qwl_modes[code & ~MATCH_QUICK];
	if (code & MATCH_QUICK) return va("QUICK PLAY %s", UI_Upper(m->label));
	return va("%s %s", m->arranged ? "PREMADE" : "RANKED", UI_Upper(m->label));
}

// A match's queue, by its session: its mode, Quick Play's or the ladder's.
int Match_SessionCode(const qwl_mm_t *mt)
{
	int i = Match_ModeIndex(mt->mode);
	return i >= 0 && mt->quick_play ? i | MATCH_QUICK : i;
}

// A queue's mode as a glyph ("1V1", "AIM"), and what it is ("BEST OF 3",
// "SOLO  -  AUTO-FILLED  -  BEST OF 3": the series' maps the server's once it's
// your match's, else a series' as a rule; an arranged match's "4ON4  -  BEST
// OF 3", what it is in its title). A one-a-side mode is never said to
// be solo: it can't be anything else.
const char *Match_QueueGlyph(int code)
{
	const qwl_mode_t *m = &qwl_modes[code & ~MATCH_QUICK];
	return Match_BaseOf(code & ~MATCH_QUICK) == MATCH_MODE_AIM ? "AIM" : va("%dV%d", m->team_size, m->team_size);
}

const char *Match_QueueSub(int code)
{
	const qwl_mm_t *mt = Match_Session();
	const qwl_mode_t *m = &qwl_modes[code & ~MATCH_QUICK];
	int bo = mt && Match_ModeIndex(mt->mode) == (code & ~MATCH_QUICK) ? Match_SeriesMaps() : MATCH_BEST_OF;
	const char *series = bo > 1 ? va("BEST OF %d", bo) : "ONE MAP";
	const qwl_mm_t *am = Arranged_Session();
	// an arranged match's (qwl_mock veto's too): what it is, its mode under its name
	if (am && Match_ModeIndex(am->mode) == (code & ~MATCH_QUICK))
		return va("%s  -  %s", UI_Upper(m->label), am->bestof > 1 ? va("BEST OF %d", am->bestof) : "ONE MAP");   // (its title, its eyebrow)
	if (code & MATCH_QUICK) return m->team_size > 1 ? "AUTO-FILLED  -  ONE MAP  -  NO POINTS" : "ONE MAP  -  NO POINTS";
	if (m->arranged) return va("YOUR TEAM  -  %s", series);
	return m->team_size > 1 ? va("SOLO  -  AUTO-FILLED  -  %s", series) : series;
}

// ---------------------------------------------------------------------------
// their colours

unsigned Match_ModeHex(int base)
{
	static const unsigned hex[MATCH_BASES] = { QWL_HEX_ACCENT, QWL_HEX_MODE_AIM, QWL_HEX_MODE_2ON2, QWL_HEX_MODE_4ON4, QWL_HEX_MODE_4ON4X };   // (1on1's: the accent)
	return hex[bound(0, base, MATCH_BASES - 1)];
}

color_t Match_ModeColor(int base, int a)
{
	return QWL_RGB(Match_ModeHex(base), a);
}

// A mode by its id as the server names it ("2on2at", any case): its place in
// qwl_modes, -1 one we don't know...
int Match_ModeIndex(const char *id)
{
	int i;
	for (i = 0; i < QWL_MODES; i++) if (!strcasecmp(qwl_modes[i].id, id)) return i;
	return -1;
}

// ...and its colour, PLAY's (a premade team its base mode's; one we don't
// know the accent).
color_t Match_ModeColorOf(const char *id)
{
	int i = Match_ModeIndex(id);
	return i >= 0 ? Match_ModeColor(Match_BaseOf(i), 255) : COL_ACCENT;
}

// The picked queue's mode's colour: PLAY's ground's coloured facets take it
// (qwl_ground.c, through PLAY's ground hook).
color_t Match_PickedColor(void)
{
	return Match_ModeColor(Match_BaseOf(Match_Picked() & ~MATCH_QUICK), 255);
}

// Queue i you're in, its mode's colour (none: the picked one's).
color_t Match_QueueColor(int i)
{
	int code = Match_QueueCode(i);
	return code >= 0 ? Match_ModeColor(Match_BaseOf(code & ~MATCH_QUICK), 255) : Match_PickedColor();
}

// ---------------------------------------------------------------------------
// their art

// A mode's living art (the warrior, tools/art, cut out of its black, over
// paint in the mode's colour): two poses. Played (PLAY's tile under the
// pointer, the ready modal's card) the first glides in, then the second takes
// its place where it ended, growing and coming down at you. Otherwise the
// second, still and grey.
#define MO_ART_GLIDE  0.34f   // the first gliding in (eased in and out)...
#define MO_ART_HOLD   0.10f   // ...held this long
#define MO_ART_SWAP   0.28f   // ...the second taking over, growing
#define MO_ART_TALL   1.9f    // the figure this many times the tile's height (its upper body shows)
#define MO_ART_FLASH  0.42f   // the second's red flash as it lands, fading this fast
#define MO_RISE         0.30f // behind it as it plays: bands in the mode's colour rising into its box from below as the first glides in, this long...
#define MO_RISE_OVER    (92 / 208.0f)   // ...their tips this much of the box's height above it once risen (tools/qwl_assets.py's paint_rise)
#define MO_PAINT_FRAMES 14    // ...then a broad white strip painted back down its right (tools/qwl_assets.py's PAINT_FRAMES)...
#define MO_PAINT_WHITE  0.22f // ...with the punch (the second taking over), this long
typedef struct {
	const char *first, *then, *then_mask, *then_mono;   // the second, its silhouette, and in grey (not picked, still)
	float aspect;             // the pictures' width over height
	float at_x;               // the figure centred this far across the box
	float first_k;            // the first this much bigger than the figure...
	float first_y;            // ...ending this far lower (tile heights)...
	float from_x, from_y;     // ...gliding in from this far right and down of there
	float then_k0, then_k1;   // the second growing from this size to this...
	float then_y;             // ...ending this far lower (tile heights)...
	float then_drop;          // ...having come down this far
	qbool cut;                // the second replacing the first at once, where it ends (none of that)
	float modal_k;            // in the ready modal's card (Match_DrawFoundArt), this size of the tile's
} mo_art_t;
#define MO_PORTRAIT (1024 / 1536.0f)
static const mo_art_t art_punch = {   // leaping in from the bottom right, then the punch coming at you
	"play/warrior-leap", "play/warrior-punch", "play/warrior-punch-mask", "play/warrior-punch-mono", MO_PORTRAIT, 0.62f, 1.3f, 0.0f, 0.6f, 0.6f, 0.85f, 1.10f, 0.3f, 0.3f, false, 1.0f
};
static const mo_art_t art_aim = {     // AIM: standing, sliding in from the right, then aiming down the launcher at you
	"play/warrior-stand", "play/warrior-aim", "play/warrior-aim-mask", "play/warrior-aim-mono", MO_PORTRAIT, 0.62f, 1.15f, 0.22f, 1.6f, 0.0f, 1.0f, 1.18f, 0.2f, 0.2f, false, 1.0f
};
static const mo_art_t art_duo = {     // 2ON2: the two of them from behind, rising from below, then turned to you, arm in arm
	"play/buddies-back", "play/buddies-front", "play/buddies-front-mask", "play/buddies-front-mono", MO_PORTRAIT, 0.62f, 1.0f, 0.08f, 0.0f, 0.9f, 1.0f, 1.18f, 0.2f, 0.2f, false, 0.9f
};
static const mo_art_t art_squad = {   // 4ON4 and 4ON4 X: the four of them in a line, rising from below, then cut to them saluting you
	"play/squad-line", "play/squad-salute", "play/squad-salute-mask", "play/squad-salute-mono", 4 / 3.0f, 0.52f, 1.15f, 0.15f, 0.0f, 0.9f, 1.35f, 1.35f, 0.55f, 0.0f, true, 0.62f
};
static const mo_art_t *const arts[] = { &art_punch, &art_aim, &art_duo, &art_squad };   // by mode; 4ON4 X has the last (4ON4's)

// The white stroke `p` (0..1) of the way laid down, in `box` (cut to the
// tile's rounded corners): the frame it's on, and the next coming in over it
// (each lays down more than the last).
static void Draw_WhiteStroke(qwl_rect_t tile, qwl_rect_t box, float p)
{
	float f = Clamp01(p) * (MO_PAINT_FRAMES - 1);
	int i = (int)f;
	if (p <= 0) return;
	UI_PicRoundedTintAt(tile, box, va("play/paint-white-%02d", i), COL_WHITE, QWL_RADIUS_SOFT, 1.0f);
	if (i + 1 < MO_PAINT_FRAMES && f > i) UI_PicRoundedTintAt(tile, box, va("play/paint-white-%02d", i + 1), COL_WHITE, QWL_RADIUS_SOFT, f - i);
}

// Mode `base`'s two poses (4ON4 X has 4ON4's: the last).
static const mo_art_t *ArtOf(int base)
{
	return arts[bound(0, base, (int)(sizeof(arts) / sizeof(arts[0])) - 1)];
}

// Mode `base`'s art at moment `t` of its sequence (seconds since it set off),
// laid out in `box` and cut to `clip`'s rounded corners, `k` the size of a
// tile's (its offsets too, so it's the tile's composition, smaller): the first pose gliding in, the second taking over (or cutting in)
// with a flash, over its paint; idle, the second still and grey, no paint.
static void Draw_Art(const mo_art_t *art, int base, qwl_rect_t clip, qwl_rect_t box, float t, qbool idle, float k)
{
	float glide, swap, h = box.h * MO_ART_TALL * k, w = h * art->aspect, x = box.x + box.w * art->at_x - w / 2, y = box.y - h * 0.06f;
	if (idle) t = 99;   // its end, still
	glide = EaseInOutCubic(Clamp01(t / MO_ART_GLIDE));
	swap = art->cut ? (t >= MO_ART_GLIDE + MO_ART_HOLD ? 1.0f : 0.0f) : ArriveIn(t, MO_ART_GLIDE + MO_ART_HOLD, MO_ART_SWAP);
	if (!idle) {   // the paint behind it
		float hh = box.h * (1 + MO_RISE_OVER);   // the bands, from below its foot to its top
		UI_PicRoundedTintAt(clip, Rect(box.x, box.y + box.h - hh * EaseOutCubic(Clamp01(t / MO_RISE)), box.w, hh), "play/paint-rise", Match_ModeColor(base, 255), QWL_RADIUS_SOFT, 1.0f);
		Draw_WhiteStroke(clip, box, ArriveIn(t, MO_ART_GLIDE + MO_ART_HOLD, MO_PAINT_WHITE));
	}
	if (!idle && swap < 1) {
		float dx = box.h * k * art->from_x * (1 - glide), dy = box.h * k * (art->first_y + art->from_y * (1 - glide)), w1 = w * art->first_k, h1 = h * art->first_k;
		UI_PicRoundedAt(clip, Rect(x + w / 2 - w1 / 2 + dx, y + dy, w1, h1), art->first, QWL_RADIUS_SOFT, Clamp01(t / (MO_ART_GLIDE * 0.5f)) * (1 - swap));
	}
	if (swap > 0) {
		float sc = art->then_k0 + (art->then_k1 - art->then_k0) * swap, down = box.h * k * (art->then_y - art->then_drop * (1 - swap));
		qwl_rect_t at = RCentered(Rect(x + w / 2, y + h / 2 + down, 0, 0), w * sc, h * sc);
		float flash = 1 - Clamp01((t - MO_ART_GLIDE - MO_ART_HOLD) / MO_ART_FLASH);
		if (idle) UI_PicRoundedTintAt(clip, at, art->then_mono, COL_MODE_IDLE, QWL_RADIUS_SOFT, 1.0f);
		else UI_PicRoundedAt(clip, at, art->then, QWL_RADIUS_SOFT, swap);
		if (flash > 0) UI_PicRoundedTintAt(clip, at, art->then_mask, COL_IMPACT, QWL_RADIUS_SOFT, flash * flash);   // landing: filled red, fading fast
	}
}

// Mode `base`'s art at moment `t` of its sequence (seconds since it set off),
// in `box`, cut to `clip`'s rounded corners; `idle`: still and grey.
void Match_DrawModeArt(int base, qwl_rect_t clip, qwl_rect_t box, float t, qbool idle)
{
	Draw_Art(ArtOf(base), base, clip, box, t, idle, 1.0f);
}

#define MO_ART_X 0.42f   // a mode's art on a tile: from this far across it to its right edge

void Match_DrawModeArtRight(int base, qwl_rect_t r, qwl_rect_t clip, float t, qbool idle)
{
	Match_DrawModeArt(base, clip, Rect(r.x + r.w * MO_ART_X, r.y, r.w * (1 - MO_ART_X), r.h), t, idle);
}

#define MO_ART_AT 0.06f   // a mode's art plays this long after the pointer's on it

float Match_ModeArtTime(qwl_art_clock_t *c, int key, qbool hot)
{
	if (hot && c->key != key) { c->key = key; c->t0 = UI_Now(); }
	else if (!hot && c->key == key) c->key = -1;
	return hot ? (float)(UI_Now() - c->t0) - MO_ART_AT : 99;
}

// The match found's mode art (the ready modal's), at moment `t` of its sequence.
void Match_DrawFoundArt(qwl_rect_t clip, qwl_rect_t box, float t)
{
	int base = Match_BaseOf(Match_FoundMode());
	const mo_art_t *art = ArtOf(base);
	if (Match_QueueCode(0) >= 0) Draw_Art(art, base, clip, box, t, false, art->modal_k);
}

// The art read and loading ahead of its first showing (PLAY's prefetch).
void Match_PrefetchModeArt(void)
{
	int i;
	for (i = 0; i < (int)(sizeof(arts) / sizeof(arts[0])); i++) {   // the modes' art, and the paint behind it
		UI_Preload(arts[i]->first);
		UI_Preload(arts[i]->then);
		UI_Preload(arts[i]->then_mask);
		UI_Preload(arts[i]->then_mono);
	}
	UI_Preload("play/paint-rise");
	for (i = 0; i < MO_PAINT_FRAMES; i++) UI_Preload(va("play/paint-white-%02d", i));
}

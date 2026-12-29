/*
QWLeague screen — PROFILE: RELICS, a room of its own. The profile's header
steps aside and the tab fills the screen: the greys of the ground under it,
the relic picked suspended in a column of its light,
floating; the rest of the collection hanging in fainter columns to either
side (locked ones a silhouette of what could hang there); what it is and
when it was won under it.

A relic with a model (progs/relics/<id>.md3) is drawn live: the one in the
middle turns by itself until it's dragged (left / right turns it), a
double-click puts it back. Without the model (or on the classic
renderer) it's its picture, turning flat.

A tournament's relic is named for its tournament, and hangs as the trophy an
admin picked for its place (the site's library: qwl_trophy.c fetches it, its
column of light empty meanwhile), else as its medal.

Art: relic-shaft, relics/<id>
(tools/qwl_assets.py). Models: progs/relics/<id>.md3 and its maps, made from a
Meshy export by tools/qwl_model3d.py (QWLEAGUE.md, "3D models").
*/

#include "qwl_page_profile.h"
#include "qwl_trophy.h"

enum {
	HIT_RLSIDE0 = QWL_HITS_RELICS, HIT_RLSIDE3 = HIT_RLSIDE0 + 3,   // the side plinths, left to right
	HIT_RLPREV, HIT_RLNEXT
};
typedef char rl_hits_fit[(int)HIT_RLNEXT < (int)QWL_HITS_VFXLAB ? 1 : -1];   // its ids stay under the next range's

#define TR_SIDES   4       // side columns, two each side

// The relic catalog (frontend tokens/relics.ts): name, kind, rarity, its
// picture (relics/<art>) and that one's shape. One the server has and this
// build doesn't know isn't hung.
typedef struct { const char *id, *name, *kind, *blurb, *art; qwl_relic_rarity_t rarity; float aspect; qbool model; } qwl_relic_def_t;
static const qwl_relic_def_t relic_defs[] = {
	{ "beta-tester", "Beta Tester", "EVENT", "Played 10+ games during the QWLeague beta.", "beta-tester",
	  QWL_RELIC_RARE, 471 / 720.0f, true },
	{ "tournament-trophy", "Tournament Trophy", "TOURNAMENT", "Won a QWLeague tournament.", "gold-medal",
	  QWL_RELIC_LEGENDARY, 348 / 720.0f, false },
	{ "gold-medal", "Gold Medal", "TOURNAMENT", "Won a division of a QWLeague tournament.", "gold-medal",
	  QWL_RELIC_LEGENDARY, 348 / 720.0f, false },
	{ "silver-medal", "Silver Medal", "TOURNAMENT", "Finished 2nd in a QWLeague tournament.", "silver-medal",
	  QWL_RELIC_EPIC, 339 / 720.0f, false },
	{ "bronze-medal", "Bronze Medal", "TOURNAMENT", "Finished 3rd in a QWLeague tournament.", "bronze-medal",
	  QWL_RELIC_RARE, 369 / 720.0f, false },
};

// What hangs: a catalog entry, the player's own relic's name, rarity, light
// and trophy over it. Its pointers are the entry's, or the relic's it was
// made from: for the frame.
typedef struct {
	const char *name, *kind, *blurb;
	qwl_relic_rarity_t rarity;
	color_t light;              // each relic's own colour: content, as its art is, not a UI token
	char    model[MAX_QPATH];   // its 3D model ("": none)
	char    pic[MAX_QPATH];     // its picture, without a model or till it's in ("": its trophy's on its way, nothing yet)
	float   aspect;             // the picture's width by its height
} relic_look_t;

// Where a relic is drawn: its foot on (x, base), h tall; lit 0 a locked
// silhouette; seed its own rhythm (RL_MIDDLE: the one the pointer turns).
typedef struct { float x, base, h, lit, alpha; int seed; } relic_spot_t;
#define RL_MIDDLE    3

#define RL_PLATE_W   WP(460)  // what the relic is: centred under it, this wide
#define RL_NAME_W    WP(900)  // ...its name, wider at most
#define RL_CY        0.44f    // the relics hang this far down the screen (their middles)
#define RL_NOTE_W    WP(560)  // the relics not in: why, on a card this wide
#define RL_TURN_ROOM 0.68f   // the relic you turn: drawn with this much room round it (UI_Model's zoom)
#define RL_PITCH     8.0f    // every relic seen this far from above
TRANSIENT static qwl_turn_t rl_turn = { 0, false, -100, 0, { 0, 0, 0, 0 } };   // the middle relic, as the pointer turned it (over: where it hangs, as last drawn)

TRANSIENT static int    rl_sel;          // the relic on the dais (index into the player's relics)
TRANSIENT static double rl_t0 = -10;     // the room's lights coming up: the tab, a relic picked
TRANSIENT static int    rl_side[TR_SIDES];   // side column -> relic index, -1 locked
TRANSIENT static int    rl_count;        // the player's relics, as last drawn
TRANSIENT static double rl_idle_at;      // the middle relic's own turning: as of then (UI_AnimTime)
TRANSIENT static qwl_relics_t rl_snap;   // a snapshot: QWLA_CacheGet copies only what's newer

static const qwl_relic_def_t *RelicDef(const char *id)
{
	int i;
	for (i = 0; i < (int)(sizeof(relic_defs) / sizeof(relic_defs[0])); i++) if (!strcmp(relic_defs[i].id, id)) return &relic_defs[i];
	return NULL;
}

// A rarity's name, and the light it hangs in without one of its own, as the
// site has it (tokens/relics.ts RARITY_LIGHT): by qwl_relic_rarity_t, UNSET as
// the plainest.
static const struct { const char *label; unsigned light; } rarities[] = {
	{ "RARE", 0x60a5fa }, { "RARE", 0x60a5fa }, { "EPIC", 0xa78bfa }, { "LEGENDARY", 0xf2c14e }
};
typedef char rl_rarities_fit[sizeof(rarities) / sizeof(rarities[0]) == QWL_RELIC_LEGENDARY + 1 ? 1 : -1];

// Catalog entry d as it hangs, into l.
static void DefLook(const qwl_relic_def_t *d, relic_look_t *l)
{
	memset(l, 0, sizeof(*l));
	l->name = d->name;
	l->kind = d->kind;
	l->blurb = d->blurb;
	l->rarity = d->rarity;
	l->light = QWL_RGB(rarities[d->rarity].light, 255);
	l->aspect = d->aspect;
	snprintf(l->pic, sizeof(l->pic), "relics/%s", d->art);
	if (d->model) snprintf(l->model, sizeof(l->model), "progs/relics/%s.md3", d->id);
}

// The player's relic r as it hangs, its trophy asked for: false when this
// build doesn't know it. A trophy that can't be had leaves the medal.
static qbool Look(const qwl_relic_t *r, relic_look_t *l)
{
	const qwl_relic_def_t *d = RelicDef(r->id);
	if (!d) return false;
	DefLook(d, l);
	if (r->name[0]) l->name = r->name;
	if (r->rarity != QWL_RELIC_UNSET) l->rarity = r->rarity;
	l->light = r->light >= 0 ? QWL_RGB((unsigned)r->light, 255) : QWL_RGB(rarities[l->rarity].light, 255);
	if (r->trophy.kind == QWL_TROPHY_NONE) return true;
	switch (QWL_Trophy_Ask(&r->trophy)) {
	case QWL_TROPHY_FAILED:   break;
	case QWL_TROPHY_FETCHING:
		l->model[0] = l->pic[0] = '\0';
		break;
	case QWL_TROPHY_READY:
		if (r->trophy.kind == QWL_TROPHY_PICTURE) {
			QWL_Trophy_Art(&r->trophy, l->pic, sizeof(l->pic));
			l->aspect = UI_PicAspect(l->pic);
		}
		else QWL_Trophy_Art(&r->trophy, l->model, sizeof(l->model));   // (the medal where no model can be drawn)
		break;
	}
	return true;
}

// How far the room's entrance is, element i of it (0..1).
static float RoomIn(float delay, float dur)
{
	return EaseOutCubic(Clamp01((float)((UI_Now() - rl_t0 - delay) / dur)));
}

// The relic as its picture, turning flat: a little either way, light glancing
// off it as it does.
static void Draw_RelicPic(const relic_look_t *l, const relic_spot_t *at, float base)
{
	float turn = 0.5f * (float)sin(UI_AnimTime() * 0.45 + at->seed);   // radians either way: a slow turntable
	float w = at->h * l->aspect * (float)fabs(cos(turn));
	qwl_rect_t art = Rect(at->x - w / 2, base - at->h, w, at->h);

	if (!l->pic[0]) return;
	if (at->lit <= 0) {
		UI_PicTint(art, l->pic, COL_BG, 0.85f * at->alpha);
		return;
	}
	UI_Pic(art, l->pic, at->alpha);
	UI_BlendAdd();
	UI_PicTint(art, l->pic, COL_WHITE, 0.12f * (float)(0.5 + 0.5 * sin(turn * 3)) * at->lit * at->alpha);
	UI_BlendNormal();
}

// The relic itself, floating: its model where it has one and it can be drawn,
// else its picture. The one place a relic is drawn.
static void Draw_RelicObject(const relic_look_t *l, const relic_spot_t *at)
{
	float base = at->base + (float)sin(UI_AnimTime() * 0.9 + at->seed) * at->h * 0.03f;
	qbool mid = at->seed == RL_MIDDLE, lit = at->lit > 0;
	float yaw = mid ? rl_turn.yaw : (float)(UI_AnimTime() * 22 + at->seed * 40);   // the rest turn by themselves

	if (mid) rl_turn.over = Rect(at->x - at->h / 2, at->base - at->h, at->h, at->h);
	if (l->model[0] && UI_Model(at->x, base, at->h, l->model, yaw, RL_PITCH, mid ? RL_TURN_ROOM : 1,
	                            lit ? l->light : COL_BG, at->lit, NULL, lit ? at->alpha : 0.85f * at->alpha))
		return;
	Draw_RelicPic(l, at, base);
}

// A column of light centred on (cx, cy), `h` tall — what a relic hangs in.
static void Draw_Suspension(float cx, float cy, float h, color_t c, float k)
{
	UI_BlendAdd();
	UI_PicTint(RCentered(Rect(cx, cy, 0, 0), h * 0.5f, h * 2.6f), "relic-shaft", c, 0.8f * k);
	UI_PicTint(RCentered(Rect(cx, cy, 0, 0), h * 1.1f, h * 1.1f), "glow-white", c, 0.16f * k);
	UI_BlendNormal();
}

// What relic r is (l: as it hangs), centred on cx under it from y down, e of
// it in (rising into place).
static void Draw_Plate(float cx, float y, const relic_look_t *l, const qwl_relic_t *r, float e)
{
	const char *name = UI_Upper(l->name);
	qwl_text_t kt = TLabel(WP(10), l->light), nt = THead(WP(40), COL_WHITE), bt = TBody(WP(14), COL_FG_2), et = TLabel(WP(9), COL_FG_DIM);
	float old = PushAlpha(e), w = RL_PLATE_W, x = cx - w / 2;
	kt.track = 0.35f; et.track = 0.35f;
	y += WP(16) * (1 - e);
	UI_TextBox(Rect(x, y, w, 0), kt, HA_CENTER, VA_TOP, va("%s  -  %s", rarities[l->rarity].label, l->kind));
	w = UI_TextWidth(nt, name);
	w = min(w, RL_NAME_W);   // (a tournament's can be long: cut there)
	UI_TextFit(cx - w / 2, y + WP(20), nt, RL_NAME_W, name);
	w = RL_PLATE_W;
	UI_TextBox(Rect(x, y + WP(72), w, 0), bt, HA_CENTER, VA_TOP, r->context[0] ? r->context : l->blurb);
	UI_TextBox(Rect(x, y + WP(124), w, 0), et, HA_CENTER, VA_TOP, va("EARNED  %s", FmtDate(r->earned_at, "%b %Y")));
	PopAlpha(old);
}

// The relics with a model, read and their textures loading ahead of the room.
void Relics_Prefetch(void)
{
	int i;
	for (i = 0; i < (int)(sizeof(relic_defs) / sizeof(relic_defs[0])); i++) {
		if (relic_defs[i].model) UI_PreloadModel(va("progs/relics/%s.md3", relic_defs[i].id));
	}
}

void Relics_Enter(void)
{
	rl_sel = 0;
	rl_t0 = UI_Now();
	UI_TurnReset(&rl_turn);
}

// Dragging the middle relic left / right turns it.
void Relics_Mouse(const mouse_state_t *ms)
{
	UI_TurnMouse(&rl_turn, ms);
}

// The rest of the collection, in fainter columns to either side; locked ones
// hold a silhouette. lights: how far up the room's are.
static void Draw_Sides(const qwl_relics_t *R, float lights)
{
	static const float sx[TR_SIDES] = { -0.3f, -0.17f, 0.17f, 0.3f }, sk[TR_SIDES] = { 0.6f, 0.75f, 0.75f, 0.6f };
	static const int order[TR_SIDES] = { 1, 2, 0, 3 };   // nearest the middle first
	float fw = max(CW, CH * 16 / 9.0f), py = CH * (RL_CY - 0.02f);
	relic_look_t looks[TR_SIDES];
	int i, n = 0;

	for (i = 0; i < TR_SIDES; i++) {
		rl_side[i] = -1;
		DefLook(&relic_defs[0], &looks[i]);   // (locked: its silhouette)
	}
	for (i = 0; i < rl_count && n < TR_SIDES; i++) {
		if (i != rl_sel && Look(&R->items[i], &looks[order[n]])) rl_side[order[n++]] = i;   // (one we don't know: no art to hang)
	}
	for (i = 0; i < TR_SIDES; i++) {
		float px = CW / 2 + sx[i] * fw, ph = CH * 0.2f * sk[i];
		float old = PushAlpha(RoomIn(0.3f + 0.8f * (float)fabs(sx[i]), 0.9f));
		qbool has = rl_side[i] >= 0;
		float hk = has ? UI_HoverK(HIT_RLSIDE0 + i) : 0;
		relic_spot_t at;
		at.x = px;
		at.base = py + ph / 2;
		at.h = ph * (1 + 0.06f * hk);
		at.lit = has ? 0.55f + 0.45f * hk : 0;
		at.alpha = 0.75f + 0.25f * hk;
		at.seed = 11 + i * 5;
		Draw_Suspension(px, py, ph, has ? looks[i].light : COL_BORDER_STRONG, (has ? 0.45f + 0.35f * hk : 0.25f) * lights);
		Draw_RelicObject(&looks[i], &at);
		if (has) UI_Region(HIT_RLSIDE0 + i, Rect(px - ph * 0.45f, py - ph * 0.6f, ph * 0.9f, ph * 1.2f));
		PopAlpha(old);
	}
}

// The relic picked, suspended in its column in the middle, and what it is.
static void Draw_Middle(const qwl_relic_t *r, const relic_look_t *l, float lights)
{
	float e = RoomIn(0.5f, 1.0f), h = CH * 0.36f, cx = CW / 2, cy = CH * RL_CY;
	relic_spot_t at;
	at.x = cx;
	at.base = cy + h / 2 + CH * 0.04f * (1 - e);
	at.h = h;
	at.lit = 1;
	at.alpha = e;
	at.seed = RL_MIDDLE;
	Draw_Suspension(cx, cy, h, l->light, lights);
	Draw_RelicObject(l, &at);
	Draw_Plate(cx, cy + h * 0.62f + WP(28), l, r, RoomIn(0.8f, 0.7f));
}

// The room's name, whose it is, how many.
static void Draw_RoomTitle(const qwl_relics_t *R, const char *display)
{
	qwl_text_t k = TLabel(WP(10), COL_FG_DIM), t = THead(WP(34), COL_WHITE), p = TLabel(WP(10), COL_FG_2);
	qwl_text_t nm = TName(WP(34), COL_WHITE);   // the name as written (never forced to caps), RELICS after it
	float y = SUBNAV_BOTTOM + WP(14), old = PushAlpha(RoomIn(0.2f, 0.6f)), nx;
	k.track = 0.45f; p.track = 0.3f;
	UI_TextAt(WP(70), y, k, "TROPHY ROOM");
	nx = WP(70) + UI_TextAt(WP(70), y + WP(20), nm, display);
	UI_TextAt(nx, y + WP(20), t, "'S RELICS");
	if (R->state == QWL_LADDER_READY)
		UI_TextAt(WP(70), y + WP(64), p, va("%d RELIC%s  -  %d OF %d", R->count, R->count == 1 ? "" : "S",
		                                   R->count ? rl_sel + 1 : 0, R->count));
	PopAlpha(old);
}

void Relics_Draw(const char *who, const char *display)
{
	const qwl_relics_t *R = &rl_snap;
	float fw = max(CW, CH * 16 / 9.0f), lights = RoomIn(0, 1.2f);
	color_t glow = COL_ACCENT;
	relic_look_t mid;
	qbool known = false;

	QWL_API_Relics(who, &rl_snap);
	// left alone, the middle relic turns by itself
	if (UI_TurnIdle(&rl_turn)) rl_turn.yaw += 18 * (float)bound(0, UI_AnimTime() - rl_idle_at, 0.1);
	rl_idle_at = UI_AnimTime();
	rl_count = R->state == QWL_LADDER_READY ? R->count : 0;
	if (rl_count) {
		rl_sel = bound(0, rl_sel, R->count - 1);
		known = Look(&R->items[rl_sel], &mid);
		if (known) glow = mid.light;
	}

	UI_BlendAdd();
	UI_PicTint(RCentered(Rect(CW / 2, CH * RL_CY, 0, 0), fw * 0.55f, CH * 0.8f), "glow-white", glow, 0.1f * lights);
	UI_BlendNormal();
	Draw_Sides(R, lights);
	if (known) Draw_Middle(&R->items[rl_sel], &mid, lights);
	Draw_RoomTitle(R, display);
	if (R->state != QWL_LADDER_READY) {   // failed, on a card of its own (the room's lights run behind it); on its way, the spinner alone
		qwl_rect_t box = RCentered(Rect(0, 0, CW, CH), RL_NOTE_W, FETCH_PANEL_H);
		if (R->state == QWL_LADDER_FAILED) UI_Box(box, COL_ROW);
		Draw_Fetch(box, R->state, "RELICS", R->error);
	}
	else if (!R->count) {
		UI_TextBox(Rect(0, CH * 0.42f, CW, 0), THead(WP(22), COL_FG_2), HA_CENTER, VA_TOP, "AN EMPTY ROOM");
		UI_TextBox(Rect(0, CH * 0.42f + WP(34), CW, 0), TBody(WP(13), COL_FG_DIM), HA_CENTER, VA_TOP, "Relics are won: tournaments, season finishes, special awards and events.");
	}
	else if (R->count > 1) {   // stepping through them
		UI_ChevronButton(HIT_RLPREV, Rect(CW / 2 - WP(150), PAGE_BOTTOM - WP(64), WP(44), WP(44)), -1);
		UI_ChevronButton(HIT_RLNEXT, Rect(CW / 2 + WP(106), PAGE_BOTTOM - WP(64), WP(44), WP(44)), 1);
	}
}

qbool Relics_Click(int id)
{
	int n = max(1, rl_count);
	if (id < HIT_RLSIDE0 || id > HIT_RLNEXT) return false;
	if (id <= HIT_RLSIDE3) {
		if (rl_side[id - HIT_RLSIDE0] < 0) return true;
		rl_sel = rl_side[id - HIT_RLSIDE0];
	}
	else rl_sel = (rl_sel + (id == HIT_RLNEXT ? 1 : n - 1)) % n;
	rl_t0 = UI_Now() - 0.45;   // the new one rises onto the dais, the room stays lit
	UI_TurnReset(&rl_turn);
	Sound_Play(QWL_SND_TICK);
	return true;
}

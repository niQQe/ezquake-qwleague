/*
QWLeague screen — PROFILE: RELICS, a room of its own. The profile's header
steps aside and the tab fills the screen: a quiet sci-fi chamber, the relic
picked suspended in a column of its light between two emitter rings,
floating; the rest of the collection hanging in fainter columns to either
side (locked ones a silhouette of what could hang there); what it is and
when it was won to the left.

A relic with a model (progs/relics/<id>.md3) is drawn live: the one in the
middle turns by itself until it's dragged (left / right turns it, up / down
tilts it), a double-click puts it back. Without the model (or on the classic
renderer) it's its picture, turning flat.

Art: trophy-chamber, relic-shaft, trophy-dais-rim, relics/<id>
(tools/qwl_assets.py). Models: progs/relics/<id>.md3 and its maps, made from a
Meshy export by tools/qwl_model3d.py (QWLEAGUE.md, "3D models").
*/

#include "qwl_page_profile.h"

enum {
	HIT_RLSIDE0 = QWL_HITS_RELICS, HIT_RLSIDE3 = HIT_RLSIDE0 + 3,   // the side plinths, left to right
	HIT_RLPREV, HIT_RLNEXT
};

#define TR_SIDES   4       // side columns, two each side

// The relic catalog (frontend tokens/relics.ts): art, name, kind, rarity.
typedef struct { const char *id, *name, *kind, *rarity, *blurb; unsigned light; float aspect; qbool model; } qwl_relic_def_t;
static const qwl_relic_def_t relic_defs[] = {
	{ "beta-tester", "Beta Tester", "EVENT", "RARE", "Played 10+ games during the QWLeague beta.", 0x60a5fa, 471 / 720.0f, true },
};

#define RL_IDLE_TURN 4.0       // seconds after a drag before it turns by itself again

#define RL_SHADE_W 0.5f    // the room shaded from the left edge this far across (the name plate's side)...
#define RL_SHADE_DEEP_W 0.3f   // ...twice as far as its words reach...
#define RL_SHADE_A 0.85f   // ...each this dark at the edge
#define RL_NOTE_W    WP(560)  // the relics not in: why, on a card this wide
#define RL_TURN_ROOM 0.68f   // the relic you turn: drawn with this much room round it (UI_Model's zoom), so tipped up or down it isn't cut
TRANSIENT static float  rl_yaw, rl_pitch = 8;   // the middle relic, as the pointer left it
TRANSIENT static qbool  rl_drag;
TRANSIENT static double rl_touched = -100, rl_click_t;       // last drag; last press (double-click)
TRANSIENT static qwl_rect_t rl_dais;                         // where the middle relic hangs, as last drawn

TRANSIENT static int    rl_sel;          // the relic on the dais (index into the player's relics)
TRANSIENT static double rl_t0 = -10;     // the room's lights coming up: the tab, a relic picked
TRANSIENT static int    rl_side[TR_SIDES];   // side column -> relic index, -1 locked
TRANSIENT static int    rl_count;        // the player's relics, as last drawn

static const qwl_relic_def_t *RelicDef(const char *id)
{
	int i;
	for (i = 0; i < (int)(sizeof(relic_defs) / sizeof(relic_defs[0])); i++) if (!strcmp(relic_defs[i].id, id)) return &relic_defs[i];
	return NULL;
}

// How far the room's entrance is, element i of it (0..1).
static float RoomIn(float delay, float dur)
{
	return EaseOutCubic(Clamp01((float)((UI_Now() - rl_t0 - delay) / dur)));
}

// The relic itself, its foot at `base`, `h` tall: floating, turning a little
// either way; `lit` 0 is a locked silhouette. The one place a relic is drawn.
static void Draw_RelicObject(const qwl_relic_def_t *d, float bx, float base, float h, float lit, float alpha, int seed)
{
	float turn = 0.5f * (float)sin(UI_AnimTime() * 0.45 + seed);   // radians either way: a slow turntable
	float w = h * d->aspect, sw = w * (float)fabs(cos(turn)), bob = (float)sin(UI_AnimTime() * 0.9 + seed) * h * 0.03f;
	qwl_rect_t art = Rect(bx - sw / 2, base - h + bob, sw, h);

	if (d->model) {
		// the middle relic (seed 3) as the pointer turned it; the rest turn by themselves
		qbool mid = seed == 3;
		float yaw = (float)(UI_AnimTime() * 22 + seed * 40), pitch = 8;
		if (mid) {
			yaw = rl_yaw; pitch = rl_pitch;
			rl_dais = Rect(bx - h / 2, base - h, h, h);
		}
		if (UI_Model(bx, base + bob, h, va("progs/relics/%s.md3", d->id), yaw, pitch, mid ? RL_TURN_ROOM : 1,   // the one you turn: room to tip it up and down
		             lit > 0 ? QWL_RGB(d->light, 255) : COL_BG, lit, NULL, lit > 0 ? alpha : 0.85f * alpha))
			return;
	}
	if (lit <= 0) {
		UI_PicTint(art, va("relics/%s", d->id), COL_BG, 0.85f * alpha);
		return;
	}
	// the relic; light glancing off it as it turns
	UI_Pic(art, va("relics/%s", d->id), alpha);
	UI_BlendAdd();
	UI_PicTint(art, va("relics/%s", d->id), COL_WHITE, 0.12f * (float)(0.5 + 0.5 * sin(turn * 3)) * lit * alpha);
	UI_BlendNormal();
}

// A column of light and the two emitter rings that hold it, centred on
// (cx, cy), `h` tall — what a relic hangs in.
static void Draw_Suspension(float cx, float cy, float h, color_t c, float k)
{
	float rw = h * 0.62f, pulse = 0.85f + 0.15f * (float)sin(curtime * 1.6);
	UI_BlendAdd();
	UI_PicTint(RCentered(Rect(cx, cy, 0, 0), h * 0.5f, h * 2.6f), "relic-shaft", c, 0.8f * k);
	UI_PicTint(RCentered(Rect(cx, cy, 0, 0), h * 1.1f, h * 1.1f), "glow-white", c, 0.16f * k);
	UI_PicTint(RCentered(Rect(cx, cy + h * 0.62f, 0, 0), rw / 0.42f * 0.5f, rw * 0.2f / 0.42f * 0.5f), "trophy-dais-rim", c, 0.7f * pulse * k);
	UI_PicTint(RCentered(Rect(cx, cy - h * 0.62f, 0, 0), rw / 0.42f * 0.4f, rw * 0.16f / 0.42f * 0.5f), "trophy-dais-rim", c, 0.45f * pulse * k);
	UI_BlendNormal();
}

static void Draw_Plate(float x, float y, const qwl_relic_def_t *d, const char *context, double earned, float e)
{
	color_t c = QWL_RGB(d->light, 255);
	qwl_text_t kt = TLabel(WP(10), c), nt = THead(WP(44), COL_WHITE), bt = TBody(WP(14), COL_FG_2), et = TLabel(WP(9), COL_FG_DIM);
	float old = PushAlpha(e), w = WP(380);
	kt.track = 0.35f; et.track = 0.35f;
	x += WP(24) * (1 - e);
	UI_Fill(Rect(x, y, WP(3), WP(150)), c);
	UI_TextAt(x + WP(22), y + WP(4), kt, va("%s  -  %s", d->rarity, d->kind));
	UI_TextAt(x + WP(22), y + WP(26), nt, UI_Upper(d->name));
	UI_TextBox(Rect(x + WP(22), y + WP(82), w, 0), bt, HA_LEFT, VA_TOP, context && context[0] ? context : d->blurb);
	UI_TextAt(x + WP(22), y + WP(136), et, va("EARNED  %s", FmtDate(earned, "%b %Y")));
	PopAlpha(old);
}

// The middle relic back as it was: facing you, turning by itself.
static void Relics_ViewReset(void)
{
	rl_yaw = 0; rl_pitch = 8;
	rl_touched = -100;
	rl_drag = false;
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
	Relics_ViewReset();
}

// Dragging the middle relic turns (left / right) and tilts (up / down) it.
void Relics_Mouse(const mouse_state_t *ms)
{
	qbool over = qwl_ui.mx >= rl_dais.x && qwl_ui.mx <= rl_dais.x + rl_dais.w && qwl_ui.my >= rl_dais.y && qwl_ui.my <= rl_dais.y + rl_dais.h;
	if (ms->button_down == 1 && over) {
		if (curtime - rl_click_t < 0.35) Relics_ViewReset();
		else rl_drag = true;
		rl_click_t = curtime;
	}
	if (ms->button_up == 1 || !ms->buttons[1]) rl_drag = false;
	if (rl_drag) {
		rl_yaw += (float)(ms->x - ms->x_old) * 0.45f;
		rl_pitch = bound(-35, rl_pitch + (float)(ms->y - ms->y_old) * 0.3f, 70);
		rl_touched = curtime;
	}
}

void Relics_Draw(const char *who, const char *display)
{
	static qwl_relics_t R;
	float fw = max(CW, CH * 16 / 9.0f), fx = (CW - fw) / 2;
	float par = qwl_ui.mx >= 0 ? (qwl_ui.mx / CW - 0.5f) : 0;   // the pointer leans the room a little
	float lights = RoomIn(0, 1.2f), cx = CW / 2 - par * WP(10), cy = CH * 0.52f;
	const qwl_relic_def_t *d = NULL;
	color_t c = COL_ACCENT;
	int i;

	QWL_API_Relics(who, &R);
	// left alone, the middle relic turns by itself
	{
		static double last;
		if (!rl_drag && curtime - rl_touched > RL_IDLE_TURN) rl_yaw += 18 * (float)bound(0, UI_AnimTime() - last, 0.1);
		last = UI_AnimTime();
	}
	rl_count = R.state == QWL_LADDER_READY ? R.count : 0;
	if (rl_count) {
		rl_sel = bound(0, rl_sel, R.count - 1);
		d = RelicDef(R.items[rl_sel].id);
		if (d) c = QWL_RGB(d->light, 255);
	}

	// the chamber, its middle lit faintly in the relic's colour
	UI_Fill(Rect(0, 0, CW, CH), COL_BG);
	UI_Pic(Rect(fx + par * WP(6), 0, fw, CH), "trophy-chamber", 0.4f + 0.6f * lights);
	// the room darker toward the left, deepest under its words (the name plate's): a long shade, a short one over it
	UI_PicTint(Rect(0, 0, CW * RL_SHADE_W, CH), "ramp-x-r", COL_BLACK, RL_SHADE_A);
	UI_PicTint(Rect(0, 0, CW * RL_SHADE_DEEP_W, CH), "ramp-x-r", COL_BLACK, RL_SHADE_A);
	UI_BlendAdd();
	UI_PicTint(RCentered(Rect(cx, cy, 0, 0), fw * 0.55f, CH * 0.8f), "glow-white", c, 0.1f * lights);
	UI_BlendNormal();

	// the rest of the collection, in fainter columns to either side; locked
	// columns hold a silhouette
	{
		static const float sx[TR_SIDES] = { -0.3f, -0.17f, 0.17f, 0.3f }, sk[TR_SIDES] = { 0.6f, 0.75f, 0.75f, 0.6f };
		int n = 0;
		for (i = 0; i < TR_SIDES; i++) rl_side[i] = -1;
		for (i = 0; i < (R.state == QWL_LADDER_READY ? R.count : 0) && n < TR_SIDES; i++) {
			static const int order[TR_SIDES] = { 1, 2, 0, 3 };   // nearest the middle first
			if (i != rl_sel) rl_side[order[n++]] = i;
		}
		for (i = 0; i < TR_SIDES; i++) {
			float k = sk[i], px = cx + sx[i] * fw, ph = CH * 0.2f * k, py = cy - CH * 0.02f;
			float e = RoomIn(0.3f + 0.08f * (float)fabs(sx[i]) * 10, 0.9f), old = PushAlpha(e);
			const qwl_relic_def_t *sdf = rl_side[i] >= 0 ? RelicDef(R.items[rl_side[i]].id) : &relic_defs[0];
			qbool has = rl_side[i] >= 0;
			float hk = has ? UI_HoverK(HIT_RLSIDE0 + i) : 0;
			Draw_Suspension(px, py, ph, has ? QWL_RGB(sdf->light, 255) : COL_BORDER_STRONG, (has ? 0.45f + 0.35f * hk : 0.25f) * lights);
			if (sdf) Draw_RelicObject(sdf, px, py + ph / 2, ph * (1 + 0.06f * hk), has ? 0.55f + 0.45f * hk : 0, 0.75f + 0.25f * hk, 11 + i * 5);
			if (has) UI_Region(HIT_RLSIDE0 + i, Rect(px - ph * 0.45f, py - ph * 0.6f, ph * 0.9f, ph * 1.2f));
			PopAlpha(old);
		}
	}

	// the relic picked, suspended in its column in the middle
	if (d) {
		float e = RoomIn(0.5f, 1.0f), h = CH * 0.36f;
		Draw_Suspension(cx, cy, h, c, lights);
		Draw_RelicObject(d, cx, cy + h / 2 + CH * 0.04f * (1 - e), h, 1, e, 3);
		Draw_Plate(WP(70), CH * 0.34f, d, R.items[rl_sel].context, R.items[rl_sel].earned_at, RoomIn(0.8f, 0.7f));
	}

	// the room's name, whose it is, how many
	{
		qwl_text_t k = TLabel(WP(10), COL_FG_DIM), t = THead(WP(34), COL_WHITE), p = TLabel(WP(10), COL_FG_2);
		float y = SUBNAV_BOTTOM + WP(14), old = PushAlpha(RoomIn(0.2f, 0.6f));
		k.track = 0.45f; p.track = 0.3f;
		UI_TextAt(WP(70), y, k, "TROPHY ROOM");
		UI_TextAt(WP(70), y + WP(20), t, va("%s'S RELICS", UI_Upper(display)));
		if (R.state == QWL_LADDER_READY)
			UI_TextAt(WP(70), y + WP(64), p, va("%d RELIC%s  -  %d OF %d", R.count, R.count == 1 ? "" : "S", R.count ? rl_sel + 1 : 0, R.count));
		PopAlpha(old);
	}
	if (R.state != QWL_LADDER_READY) {   // failed, on a card of its own (the room's lights run behind it); on its way, the spinner alone
		qwl_rect_t box = RCentered(Rect(0, 0, CW, CH), RL_NOTE_W, FETCH_PANEL_H);
		if (R.state == QWL_LADDER_FAILED) UI_Box(box, COL_ROW);
		Draw_Fetch(box, R.state, "RELICS", R.error);
	}
	else if (!R.count) {
		UI_TextBox(Rect(0, CH * 0.42f, CW, 0), THead(WP(22), COL_FG_2), HA_CENTER, VA_TOP, "AN EMPTY ROOM");
		UI_TextBox(Rect(0, CH * 0.42f + WP(34), CW, 0), TBody(WP(13), COL_FG_DIM), HA_CENTER, VA_TOP, "Relics are won: tournaments, season finishes, special awards and events.");
	}
	else if (R.count > 1) {   // stepping through them
		UI_Button(HIT_RLPREV, Rect(CW / 2 - WP(150), PAGE_BOTTOM - WP(64), WP(44), WP(44)), BTN_MUTED, "<", 0);
		UI_Button(HIT_RLNEXT, Rect(CW / 2 + WP(106), PAGE_BOTTOM - WP(64), WP(44), WP(44)), BTN_MUTED, ">", 0);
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
	Relics_ViewReset();
	UI_Sound(QWL_SND_TICK);
	return true;
}

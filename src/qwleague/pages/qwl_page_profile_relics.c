/*
QWLeague screen — PROFILE: RELICS, a room of its own. The profile's header
steps aside and the tab fills the screen: a dark hall seen from the floor,
the relic picked turning slowly on a lit dais under a column of its light,
reflected in the glossy floor; the rest of the collection on smaller plinths
to either side (locked plinths hold the silhouette of what could stand
there); what it is and when it was won to the left.

A relic with a model (progs/relics/<id>.md3) is drawn live: the one on the
dais turns by itself until it's dragged (left / right turns it, up / down
tilts it), the wheel brings it closer, a double-click puts it back. Without
the model (or on the classic renderer) it's its picture, turning flat.

Art: trophy-wall, trophy-floor, trophy-dais-rim, relics/<id>[-reflect]
(tools/qwl_assets.py). Models: progs/relics/<id>.md3 and its maps, made from a
Meshy export by tools/qwl_model3d.py (QWLEAGUE.md, "3D models").
*/

#include "qwl_page_profile.h"

enum {
	HIT_RLSIDE0 = QWL_HITS_RELICS, HIT_RLSIDE3 = HIT_RLSIDE0 + 3,   // the side plinths, left to right
	HIT_RLPREV, HIT_RLNEXT
};

#define TR_HORIZON 0.6f    // the floor meets the wall this far down the screen (qwl_assets.py TR_HORIZON)
#define TR_SIDES   4       // side plinths, two each side

// The relic catalog (frontend tokens/relics.ts): art, name, kind, rarity.
typedef struct { const char *id, *name, *kind, *rarity, *blurb; unsigned light; float aspect; qbool model; } qwl_relic_def_t;
static const qwl_relic_def_t relic_defs[] = {
	{ "beta-tester", "Beta Tester", "EVENT", "RARE", "Played 10+ games during the QWLeague beta.", 0x60a5fa, 471 / 720.0f, true },
};

#define RL_ZOOM_MAX  3.0f
#define RL_IDLE_TURN 4.0       // seconds after a drag before it turns by itself again

static float  rl_yaw, rl_pitch = 8, rl_zoom = 1;   // the dais relic, as the pointer left it
static qbool  rl_drag;
static double rl_touched = -100, rl_click_t;       // last drag / zoom; last press (double-click)
static qwl_rect_t rl_dais;                         // where the dais relic stands, as last drawn

static int    rl_sel;          // the relic on the dais (index into the player's relics)
static double rl_t0 = -10;     // the room's lights coming up: the tab, a relic picked
static int    rl_side[TR_SIDES];   // side plinth -> relic index, -1 locked
static int    rl_count;        // the player's relics, as last drawn

static const qwl_relic_def_t *RelicDef(const char *id)
{
	int i;
	for (i = 0; i < (int)(sizeof(relic_defs) / sizeof(relic_defs[0])); i++) if (!strcmp(relic_defs[i].id, id)) return &relic_defs[i];
	return NULL;
}

// How far the room's entrance is, element i of it (0..1).
static float RoomIn(float delay, float dur)
{
	return EaseOutCubic(Clamp01((float)((curtime - rl_t0 - delay) / dur)));
}

// The relic itself, standing on `base` (its foot's centre), `h` tall: it
// turns a little either way and floats; `lit` 0 is a locked silhouette.
// The one place a relic is drawn: a model would take its place here.
static void Draw_RelicObject(const qwl_relic_def_t *d, float bx, float base, float h, float lit, float alpha, int seed)
{
	float turn = 0.5f * (float)sin(curtime * 0.45 + seed);   // radians either way: a slow turntable
	float w = h * d->aspect, sw = w * (float)fabs(cos(turn)), bob = (float)sin(curtime * 1.1 + seed) * h * 0.012f;
	qwl_rect_t art = Rect(bx - sw / 2, base - h + bob, sw, h);

	if (d->model) {
		// the dais relic (seed 3) as the pointer turned it, zoomed about its middle; the rest turn by themselves
		qbool dais = seed == 3;
		float z = dais ? rl_zoom : 1, mid = base - h / 2, yaw = (float)(curtime * 22 + seed * 40), pitch = 8;
		if (dais) {
			yaw = rl_yaw; pitch = rl_pitch;
			rl_dais = Rect(bx - h / 2, base - h, h, h);
		}
		if (UI_Model(bx, mid + (base + bob - mid) * z, h * 1.25f, va("progs/relics/%s.md3", d->id), yaw, pitch, z,
		             lit > 0 ? QWL_RGB(d->light, 255) : COL_BG, lit, lit > 0 ? alpha : 0.85f * alpha))
			return;
	}
	if (lit <= 0) {
		UI_PicTint(art, va("relics/%s", d->id), COL_BG, 0.85f * alpha);
		return;
	}
	// its reflection in the floor, then the relic; light glancing off it as it turns
	UI_Pic(Rect(art.x, base + bob, sw, h), va("relics/%s-reflect", d->id), 0.3f * lit * alpha);
	UI_Pic(art, va("relics/%s", d->id), alpha);
	UI_BlendAdd();
	UI_PicTint(art, va("relics/%s", d->id), COL_WHITE, 0.12f * (float)(0.5 + 0.5 * sin(turn * 3)) * lit * alpha);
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

// The dais relic back as it was: facing you, whole, turning by itself.
static void Relics_ViewReset(void)
{
	rl_yaw = 0; rl_pitch = 8; rl_zoom = 1;
	rl_touched = -100;
	rl_drag = false;
}

void Relics_Enter(void)
{
	rl_sel = 0;
	rl_t0 = curtime;
	Relics_ViewReset();
}

// Dragging the dais relic turns (left / right) and tilts (up / down) it.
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

// The wheel brings the dais relic closer / back.
qbool Relics_Key(int key)
{
	if (key != K_MWHEELUP && key != K_MWHEELDOWN) return false;
	rl_zoom = bound(1, rl_zoom * (key == K_MWHEELUP ? 1.15f : 1 / 1.15f), RL_ZOOM_MAX);
	rl_touched = curtime;
	return true;
}

void Relics_Draw(const char *who, const char *display)
{
	static qwl_relics_t R;
	float horizon = CH * TR_HORIZON, fw = max(CW, CH * 16 / 9.0f), fx = (CW - fw) / 2;
	float par = qwl_ui.mx >= 0 ? (qwl_ui.mx / CW - 0.5f) : 0;   // the pointer leans the room a little
	float lights = RoomIn(0, 1.2f), cx = CW / 2 - par * WP(14);
	float dy = horizon + 0.42f * (CH - horizon), drx = 0.21f * fw, dry = 0.13f * (CH - horizon);
	const qwl_relic_def_t *d = NULL;
	color_t c = COL_ACCENT;
	int i;

	QWL_API_Relics(who, &R);
	// left alone, the dais relic turns by itself
	{
		static double last;
		if (!rl_drag && curtime - rl_touched > RL_IDLE_TURN) rl_yaw += 18 * (float)bound(0, curtime - last, 0.1);
		last = curtime;
	}
	rl_count = R.state == QWL_LADDER_READY ? R.count : 0;
	if (rl_count) {
		rl_sel = bound(0, rl_sel, R.count - 1);
		d = RelicDef(R.items[rl_sel].id);
		if (d) c = QWL_RGB(d->light, 255);
	}

	// the hall: wall and floor, fixed to the screen's height, its middle the screen's
	UI_Fill(Rect(0, 0, CW, CH), COL_BG);
	UI_Pic(Rect(fx + par * WP(8), 0, fw, horizon + WP(4)), "trophy-wall", 0.35f + 0.65f * lights);
	UI_Pic(Rect(fx - par * WP(14), horizon, fw, CH - horizon), "trophy-floor", 0.4f + 0.6f * lights);

	// its light: a glow on the wall behind the dais, a column from above, a pool round the dais
	UI_BlendAdd();
	UI_PicTint(RCentered(Rect(cx, horizon - CH * 0.12f, 0, 0), fw * 0.7f, CH * 0.9f), "glow-white", c, 0.22f * lights);
	UI_PicTint(Rect(cx - drx * 0.9f, dy - CH * 1.05f * lights, drx * 1.8f, CH * 1.05f * lights), "relic-beam", c, 0.35f);
	UI_PicTint(RCentered(Rect(cx, dy, 0, 0), drx * 3.2f, dry * 4.0f), "glow-white", c, 0.3f * lights);
	UI_PicTint(RCentered(Rect(cx, dy, 0, 0), drx / 0.42f, dry / 0.42f), "trophy-dais-rim", c, (0.55f + 0.2f * (float)sin(curtime * 1.6)) * lights);
	UI_BlendNormal();

	// the side plinths: the rest of the collection, nearer the wall, smaller;
	// locked ones hold a silhouette
	{
		static const float sx[TR_SIDES] = { -0.36f, -0.2f, 0.2f, 0.36f }, sd[TR_SIDES] = { 0.55f, 0.75f, 0.75f, 0.55f };
		int n = 0;
		for (i = 0; i < TR_SIDES; i++) rl_side[i] = -1;
		for (i = 0; i < (R.state == QWL_LADDER_READY ? R.count : 0) && n < TR_SIDES; i++) {
			static const int order[TR_SIDES] = { 1, 2, 0, 3 };   // nearest the middle first
			if (i != rl_sel) rl_side[order[n++]] = i;
		}
		for (i = 0; i < TR_SIDES; i++) {
			float k = sd[i], px = cx + sx[i] * fw * (0.9f + 0.1f * k), pb = horizon + (dy - horizon) * k * 0.62f, ph = CH * 0.26f * k;
			float e = RoomIn(0.3f + 0.08f * (float)fabs(sx[i]) * 10, 0.9f), old = PushAlpha(e);
			const qwl_relic_def_t *sdf = rl_side[i] >= 0 ? RelicDef(R.items[rl_side[i]].id) : &relic_defs[0];
			qwl_rect_t hit = Rect(px - ph * 0.45f, pb - ph, ph * 0.9f, ph * 1.1f);
			float hk = rl_side[i] >= 0 ? UI_HoverK(HIT_RLSIDE0 + i) : 0;
			UI_PicTint(RCentered(Rect(px, pb, 0, 0), ph * 1.2f, ph * 0.22f), "trophy-dais-rim", rl_side[i] >= 0 ? QWL_RGB(sdf->light, 255) : COL_BORDER_STRONG, 0.5f + 0.4f * hk);
			if (sdf) Draw_RelicObject(sdf, px, pb, ph * (1 + 0.06f * hk), rl_side[i] >= 0 ? 0.55f + 0.45f * hk : 0, 0.75f + 0.25f * hk, 11 + i * 5);
			if (rl_side[i] >= 0) UI_Region(HIT_RLSIDE0 + i, hit);
			PopAlpha(old);
		}
	}

	// the relic on the dais
	if (d) {
		float e = RoomIn(0.5f, 1.0f), h = CH * 0.46f;
		Draw_RelicObject(d, cx, dy - dry * 0.15f + CH * 0.05f * (1 - e), h, 1, e, 3);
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
	if (R.state != QWL_LADDER_READY || !R.count) {
		const char *say = R.state == QWL_LADDER_FAILED ? "RELICS UNAVAILABLE" : R.state != QWL_LADDER_READY ? "LOADING..." : "AN EMPTY ROOM";
		UI_TextBox(Rect(0, CH * 0.42f, CW, 0), THead(WP(22), COL_FG_2), HA_CENTER, VA_TOP, say);
		if (R.state == QWL_LADDER_READY)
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
	rl_t0 = curtime - 0.45;   // the new one rises onto the dais, the room stays lit
	Relics_ViewReset();
	UI_Sound(QWL_SND_TICK);
	return true;
}

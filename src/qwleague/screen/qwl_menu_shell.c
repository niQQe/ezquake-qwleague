/*
QWLeague screen — the shell: backdrop, top bar with PLAY, footer hints.
*/

#include "qwl_menu.h"

#define TB_GAP_X  10                      // tab edge -> wing end (black between)
#define TB_HOME_W 68                      // the home block
#define NAV_PX    19                      // the nav's type

typedef struct { const char *label, *brief; int tab; } qwl_nav_t;
// Your profile isn't in it: the avatar opens it (Draw_Account).
// The nav runs left to right from the home block across the left wing;
// whatever the wing can't hold carries on in the right wing, after PLAY,
// in the same order. `brief` is what a label shortens to when the right
// wing runs out of room too.
static const qwl_nav_t nav_items[] = {
	{ "LADDER", "LADDER", TAB_LADDER }, { "SHOP", "SHOP", TAB_SHOP },
	{ "CLANS", "CLANS", TAB_CLANS }, { "TOURNAMENTS", "TOURNEYS", TAB_TOURN }, { "ACTIVE GAMES", "ACTIVE", TAB_ACTIVE },
	{ "RECENT GAMES", "RECENT", TAB_RECENT }, { "SCHEDULED GAMES", "SCHEDULE", TAB_SCHEDULE }, { "CLIPS", "CLIPS", TAB_CLIPS },
};
#define NAV_GAP 40

// How many of the nav's first items the left wing holds within `room`.
static int NavLeftCount(float room)
{
	qwl_text_t t = THead(NAV_PX, COL_FG);
	float x = 0;
	int i, n = (int)(sizeof(nav_items) / sizeof(nav_items[0]));
	t.track = 0.06f;
	for (i = 0; i < n; i++) {
		x += (i ? NAV_GAP : 0) + UI_TextWidth(t, nav_items[i].label);
		if (x > room) return i;
	}
	return n;
}

// Drifting embers: a little life in the scene, like the web's /play particles.
#define EMBERS 28
static void Draw_Embers(void)
{
	int i;
	for (i = 0; i < EMBERS; i++) {
		float seed = (float)i / EMBERS;
		float speed = 9.0f + 20.0f * (float)fmod(seed * 7.13, 1.0);
		float x = (float)fmod(seed * 13.7, 1.0) * CW + 16.0f * (float)sin(curtime * 0.45 + i);
		float y = CH + 50.0f - (float)fmod(curtime * speed + seed * 1600.0, CH + 110.0);
		float sz = 2.0f + 4.0f * (float)fmod(seed * 3.3, 1.0);
		float a = 0.22f + 0.33f * (0.5f + 0.5f * (float)sin(curtime * 1.7 + i * 1.3));
		if (y < BAR_H + 20) a *= max(0.0f, (y - 10) / (float)(BAR_H + 10)); // fade out under the bar
		UI_Pic(Rect(x, y, sz, sz), "ember", a);
	}
}

// A room of facets (Overwatch's), built as you arrive: a ground of flat
// triangles, sharp-edged and borderless, each one of a few tones picked at
// random, landing one by one from the middle outward. PLAY's is mostly black
// and dark greys, some the mode's colour and a deeper shade of it, all quiet;
// LADDER's slate greys only, lighter than its rows so they stand off it. A
// facet is a picture (facet-*, white, tinted; tools/qwl_assets.py), shrunk
// about its centre as it flies in.
#define PG_SIDE    0.34f   // a facet's side, in screen heights
#define PG_START   0.06f   // seconds before the first lands
#define PG_SWEEP   0.42f   // ...for the landing to reach the far corners
#define PG_LAND    0.28f   // ...for a facet to land
#define PG_HEX_DARK   0x17181d   // the greys...
#define PG_HEX_DARKER 0x0e0f12
#define PG_HEX_BLACK  0x060607   // ...and the black
#define PG_ACCENT     0.14f      // the share of facets in the mode's colour...
#define PG_DEEP       0.36f      // ...or in a deeper shade of it (up to here)
#define PG_GREY       0.56f      // ...the dark grey (up to here), the darker, then black
#define PG_GREYER     0.80f
#define PG_CLEAR      0.14f      // no colour this near the middle (behind the hero)
#define PG_HEX_SLATE   0x3b3e4a  // LADDER's greys: lighter than its rows (COL_ROW), so they stand off the ground...
#define PG_HEX_SLATER  0x30333d
#define PG_HEX_SLATEST 0x262830  // ...the darkest still over them

// A room's look. tinted: some facets in the mode's colour (Play_Accent); its
// three greys, lightest first, and how far from the black a grey facet goes.
typedef struct { qbool tinted; unsigned grey[3]; float greys_k; } pg_look_t;
static const pg_look_t pg_play = { true, { PG_HEX_DARK, PG_HEX_DARKER, PG_HEX_BLACK }, 0.45f };
static const pg_look_t pg_ladder = { false, { PG_HEX_SLATE, PG_HEX_SLATER, PG_HEX_SLATEST }, 1.0f };
static const pg_look_t pg_lobby = { false, { PG_HEX_DARK, PG_HEX_DARKER, PG_HEX_BLACK }, 0.55f };   // entering a lobby: under the ready modal, very dark

static float PG_Hash(int i, int j, int k)
{
	unsigned h = (unsigned)i * 73856093u ^ (unsigned)j * 19349663u ^ (unsigned)k * 83492791u;
	h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
	return (h & 0xffff) / 65535.0f;
}

// A facet's tone, from its own random number and how near the middle it is
// (`d`, 0 there): mostly black and dark greys; tinted, some the mode's colour
// or a deeper shade of it (Play_Accent), never right behind the hero. Each is
// laid quietly over the black — mixed with it here and drawn opaque, so where
// neighbours overlap a hair at their seams it can't show.
static color_t PG_Tone(float r, float d, const pg_look_t *look, color_t accent)
{
	byte b[4], m[4], o[4];
	color_t c;
	float shade = 1, k;
	int i;
	if (r < PG_DEEP && (d < PG_CLEAR || !look->tinted)) r = 0.5f + r * 0.5f;   // right behind the hero (or untinted): a grey instead
	if (r < PG_ACCENT)    { c = accent; k = 0.14f; }
	else if (r < PG_DEEP) { c = accent; shade = 0.6f; k = 0.17f; }
	else                  { c = QWL_RGB(look->grey[r < PG_GREY ? 0 : r < PG_GREYER ? 1 : 2], 255); k = look->greys_k; }
	COLOR_TO_RGBA(QWL_RGB(PG_HEX_BLACK, 255), b);
	COLOR_TO_RGBA(c, m);
	for (i = 0; i < 3; i++) o[i] = (byte)(b[i] + (m[i] * shade - b[i]) * k);   // k of the way from the black to it
	return RGBA_TO_COLOR(o[0], o[1], o[2], 255);
}

// t: seconds since its page opened; k: how much of the room shows (it fades
// with the page).
static void Draw_FacetGround(const pg_look_t *look, float k, float t)
{
	float side = CH * PG_SIDE, h = side * 0.866f, cx = CW / 2, cy = CH * 0.45f;
	float reach = (float)sqrt(CW * CW / 4 + CH * CH / 4);
	color_t accent = Play_Accent();
	int rows = (int)(CH / h / 2) + 2, cols = (int)(CW / side / 2) + rows + 2, i, j, up;

	UI_Fill(Rect(0, 0, CW, CH), QWL_RGB(PG_HEX_BLACK, (int)(255 * k)));
	for (j = -rows; j <= rows; j++) {
		float y0 = cy + j * h, x0 = cx - j * side * 0.5f;   // rows step half a side across: the triangle lattice
		for (i = -cols; i <= cols; i++) {
			for (up = 0; up < 2; up++) {
				qwl_rect_t r = Rect(x0 + i * side + (up ? 0 : side * 0.5f), y0, side, h), at;
				float gx = r.x + side / 2, gy = y0 + h * (up ? 0.667f : 0.333f);   // its centre
				float d = (float)sqrt((gx - cx) * (gx - cx) + (gy - cy) * (gy - cy) * 1.6f) / reach;
				float p = Clamp01((t - PG_START - PG_SWEEP * d - 0.07f * PG_Hash(i, j, up)) / PG_LAND), sc;
				if (p <= 0 || r.x > CW || r.x + r.w < 0 || r.y > CH || r.y + r.h < 0) continue;
				// flies in, overshooting a touch; landed, a hair over its size so neighbours meet without a seam
				sc = 0.55f + 0.457f * EaseOutCubic(p) + 0.06f * (float)sin(p * M_PI);
				at = Rect(gx - (gx - r.x) * sc, gy - (gy - r.y) * sc, r.w * sc, r.h * sc);
				UI_PicTint(at, up ? "facet-up" : "facet-down", PG_Tone(PG_Hash(i, j, up + 5), d, look, accent), k);
			}
		}
	}
}

// A page's room: how much of it shows (k, eased in as its page opens, out as
// it's left) and since when it's been building.
typedef struct { qwl_tab_t tab; const pg_look_t *look; float k; double last, opened; qbool in; } pg_room_t;
TRANSIENT static pg_room_t play_room = { TAB_PLAY, &pg_play }, ladder_room = { TAB_LADDER, &pg_ladder };

static void Draw_Room(pg_room_t *room)
{
	if (curtime != room->last) {
		float dt = (float)bound(0, curtime - room->last, 0.1);
		if (tab == room->tab && !room->in) room->opened = UI_Now();
		room->in = tab == room->tab;
		room->k += ((room->in ? 1.0f : 0.0f) - room->k) * min(1.0f, dt * (room->in ? 12 : 5));
		room->last = curtime;
	}
	if (room->k > 0.005f) Draw_FacetGround(room->look, EaseOutCubic(room->k), (float)(UI_Now() - room->opened));
}

#define BG_DIM         0.24f   // darkening over the whole ground
#define BG_GLOW_DIM    0.50f   // extra darkening at the top, fading out...
#define BG_GLOW_REACH  0.55f   // ...by this fraction of the screen height

void Draw_Backdrop(void)
{
	qwl_rect_t all = Rect(0, 0, CW, CH);
	UI_Fill(Rect(0, 0, CW, CH), COL_BG);
	// abstract lit background (tools/qwl_assets.py bg_page): brighter than the
	// panels on purpose, so content boxes stand out by tone
	UI_Pic(all, "bg-page", 1.0f);
	// Settle the ground under the panels: a little darker everywhere, and much
	// less of the warm glow under the top bar, which outshone the panels there
	// (panels ~1.1% luminance; the glow was ~2%, the rest ~0.3%).
	UI_Fill(all, QWL_RGB(0x000000, (int)(255 * BG_DIM)));
	UI_Fill(Rect(0, 0, CW, BAR_H), QWL_RGB(0x000000, (int)(255 * BG_GLOW_DIM)));
	UI_Pic(Rect(0, BAR_H, CW, CH * BG_GLOW_REACH - BAR_H), "shade-top", BG_GLOW_DIM);   // smoothstep falloff
	Draw_Embers();
	UI_Pic(all, "vignette", 0.45f);
	// PLAY and LADDER have rooms of their own (Overwatch's): built as you
	// arrive, fading out as you leave
	Draw_Room(&play_room);
	Draw_Room(&ladder_room);
}

// The backdrop again within `band` only (the ground under the top bar and the
// footer, over page content that scrolled beneath them).
void Draw_BackdropBand(qwl_rect_t band)
{
	UI_ClipBegin(band);
	Draw_Backdrop();
	UI_ClipEnd();
}

// The backdrop again over content scrolled up under a floating bar: solid
// from y0 to y1, then less and less of it down to y2 — the content fading
// out as it nears the bar rather than cut at an edge (a gradient mask, drawn
// as strips of the ground at rising alpha, eased).
#define FADE_STRIPS 16
void Draw_BackdropFade(float y0, float y1, float y2)
{
	float step = (y2 - y1) / FADE_STRIPS, old;
	int i;
	Draw_BackdropBand(Rect(0, y0, CW, y1 - y0));
	for (i = 0; i < FADE_STRIPS; i++) {
		float u = 1 - (i + 0.5f) / FADE_STRIPS;
		old = PushAlpha(u * u * (3 - 2 * u));
		Draw_BackdropBand(Rect(0, y1 + i * step, CW, step));
		PopAlpha(old);
	}
}

// One nav label, left edge at x, its cell reaching `pad` either side (so the
// cells of a group meet); returns its width. Under the pointer its cell
// fills with a soft wash of the accent; the open page's, stronger, an accent
// border along its foot.
static float Draw_NavLabel(const qwl_nav_t *it, const char *label, float x, float pad, qbool dot)
{
	qwl_text_t t = THead(NAV_PX, COL_FG);
	qbool active = (it->tab >= 0 && (int)tab == it->tab);
	float k = it->tab >= 0 ? UI_HoverK(HIT_TAB0 + it->tab) : 0, w, cx, cw;

	t.track = 0.06f;
	t.color = it->tab < 0 ? COL_FG_FAINT : (active || k > 0.5f) ? COL_WHITE : COL_FG;
	w = UI_TextWidth(t, label);
	cx = x - pad;   // its cell: the band's height, after Overwatch's
	cw = w + 2 * pad;
	UI_NavCell(Rect(cx, TB_Y, cw, TB_H), HIT_TAB0 + it->tab, active, k);
	UI_TextBox(Rect(x, TB_Y, w, TB_H), t, HA_LEFT, VA_MIDDLE, label);
	if (dot) {
		UI_Circle(x + w + 4, TB_Y + 13, 3, COL_ACCENT);
	}
	if (it->tab >= 0) {
		UI_Region(HIT_TAB0 + it->tab, Rect(cx, TB_Y, cw, TB_H));
	}
	return w;
}

// A group of nav labels within [x0, x1], pressed to x1 (`to_end`) or x0. Out
// of room it tightens, then takes the brief labels, then tightens more,
// then drops from its far end.
static void Draw_NavGroup(const qwl_nav_t *items, int n, float x0, float x1, qbool to_end)
{
	qwl_text_t t = THead(NAV_PX, COL_FG);
	float room = x1 - x0, gap = NAV_GAP, total = 0, x;
	qbool brief = false;
	int i;
	t.track = 0.06f;
	for (;;) {
		total = 0;
		for (i = 0; i < n; i++) total += UI_TextWidth(t, brief ? items[i].brief : items[i].label);
		if (total + gap * (n - 1) <= room || n <= 1) break;
		if (gap > 22) gap -= 2;
		else if (!brief) { brief = true; gap = 28; }
		else if (gap > 14) gap -= 2;
		else n--;
	}
	x = to_end ? x1 - total - gap * (n - 1) : x0;
	for (i = 0; i < n; i++) {
		const char *label = brief ? items[i].brief : items[i].label;
		x += Draw_NavLabel(&items[i], label, x, gap / 2, items[i].tab == TAB_SHOP) + gap;
	}
}

// The account cluster, laid right to left from the bar's right edge:
// settings and avatar in darker square cells flush to it, then the bell.
// Returns where it begins.
static float Draw_Account(void)
{
	qwl_rect_t row = Rect(0, TB_Y, CW, TB_H);
	qwl_rect_t gear = RCutRight(&row, 62, 0), av = RCutRight(&row, 72, 0);
	qwl_rect_t r;
	qwl_me_t me = QWL_API_Me();
	int unread;

	UI_Fill(gear, QWL_RGB(0x000000, 70));
	UI_VLine(gear.x, gear.y, gear.h, QWL_RGB(0x000000, 160));
	UI_Pic(RCentered(gear, 22, 22), "icon-gear", UI_Hover() == HIT_SETTINGS || tab == TAB_SETTINGS ? 1.0f : 0.75f);
	if (UI_Hover() == HIT_SETTINGS || tab == TAB_SETTINGS) UI_Fill(Rect(gear.x, gear.y + gear.h - 3, gear.w, 3), COL_ACCENT);
	UI_Region(HIT_SETTINGS, gear);

	// the avatar: your profile (it has no place in the nav)
	UI_Fill(av, QWL_RGB(QWL_HEX_BG, 150));
	UI_VLine(av.x, av.y, av.h, QWL_RGB(0x000000, 160));
	UI_Pic(RCentered(av, 48, 48), "avatar", 1.0f);
	UI_Pic(Rect(av.x + av.w - 28, av.y + av.h - 28, 25, 25), va("tier-%s", tiers[TierFor(me.elo)].name), 1.0f);
	if (UI_Hover() == HIT_TAB0 + TAB_PROFILE || tab == TAB_PROFILE) UI_Fill(Rect(av.x, av.y + av.h - 3, av.w, 3), COL_ACCENT);
	UI_Region(HIT_TAB0 + TAB_PROFILE, av);

	RCutRight(&row, 0, 26);   // the bell keeps its distance from the avatar

	// notifications: the bell, how many are unread on its shoulder
	r = RCutRight(&row, 22, 0);
	UI_Pic(Rect(r.x, r.y + r.h / 2 - 11, 22, 22), "icon-bell", UI_Hover() == HIT_BELL ? 1.0f : 0.85f);
	if ((unread = Notify_Unread()) > 0) {
		qwl_text_t n = TLabel(8, COL_WHITE);
		const char *s = unread > 9 ? "9+" : va("%d", unread);
		qwl_rect_t b = Rect(r.x + 11, r.y + r.h / 2 - 19, max(15.0f, UI_TextWidth(n, s) + 8), 15);
		UI_NineSlice(b, 7.5f, "rr-accent", 1.0f);
		UI_TextBox(b, n, HA_CENTER, VA_MIDDLE, s);
	}
	UI_Region(HIT_BELL, r);
	return r.x;
}

// PLAY while you're in a queue: a spinner in its middle (three blades round a
// triangle turning the other way, breathing), its light going out across the
// tab in soft rings, one after another, cut to the tab. Over its drifting
// facets. (How long you've waited is the queue box's to say.)
#define SPIN_R       17      // the spinner's radius
#define SPIN_TURN    1.1     // seconds the blades take round...
#define SPIN_TRI     2.6     // ...the triangle, the other way
#define SPIN_RINGS   3       // its light: rings going out at once...
#define SPIN_RING_T  1.8     // ...each taking this long to cross the tab...
#define SPIN_RING_A  0.22f   // ...this bright as it sets off
// The spinner (three blades round a triangle turning the other way,
// breathing), r its radius, centred at (cx, cy).
void Draw_Spinner(float cx, float cy, float r)
{
	float breathe = 0.86f + 0.14f * (float)sin(curtime * 3.1);
	UI_PicSpin(RCentered(Rect(cx, cy, 0, 0), 2 * r, 2 * r), "spin-blades", (float)(fmod(curtime / SPIN_TURN, 1.0) * 2 * M_PI), COL_WHITE, 1.0f);
	UI_PicSpin(RCentered(Rect(cx, cy, 0, 0), r * breathe, r * breathe), "spin-tri", (float)(-fmod(curtime / SPIN_TRI, 1.0) * 2 * M_PI), COL_WHITE, 0.9f);
}

// What's being entered (ENTERING LOBBY, ENTERING GAME), the spinner beside
// it, centred in band (cut to it), dx off its middle: the ready modal's and
// the lobby's.
void Draw_Entering(qwl_rect_t band, const char *what, float dx)
{
	qwl_text_t m = THead(30, COL_WHITE);
	float tw, x;
	m.track = 0.06f;
	tw = UI_TextWidth(m, what);
	x = CW / 2 - (tw + 22 + 2 * SPIN_R) / 2 + dx;
	UI_ClipBegin(band);
	UI_TextBox(Rect(x, band.y, tw, band.h), m, HA_LEFT, VA_MIDDLE, what);
	Draw_Spinner(x + tw + 22 + SPIN_R, band.y + band.h / 2, SPIN_R);
	UI_ClipEnd();
}

static void Draw_PlayQueueing(qwl_rect_t plate)
{
	float cx = plate.x + plate.w / 2, cy = plate.y + plate.h / 2, reach = plate.w * 1.1f;
	int i;

	// the light going out
	UI_ClipBegin(plate);
	UI_BlendAdd();
	for (i = 0; i < SPIN_RINGS; i++) {
		float u = (float)fmod(curtime / SPIN_RING_T + (double)i / SPIN_RINGS, 1.0), d = SPIN_R * 2 + reach * EaseOutCubic(u);
		float a = Clamp01(u / 0.2f) * (1 - u) * (1 - u);   // in from nothing, out to nothing: no ring starts or ends with a blink
		UI_Pic(RCentered(Rect(cx, cy, 0, 0), d, d), "ring-soft", SPIN_RING_A * a);
	}
	UI_BlendNormal();
	UI_ClipEnd();

	Draw_Spinner(cx, cy, SPIN_R);
}

// The band's rows, on the screen's pixels: the black strip over it, the black
// between its wings and the wings themselves meet it exactly (a fill is
// pixel-snapped, a picture drawn where it falls: laid at a fraction they leave
// a row of the ground between them).
static qwl_rect_t BarBand(void)
{
	return UI_SnapRect(Rect(0, TB_Y, CW, TB_H));
}

// The room's facets drifting up through `r` (cut to it): a lattice of
// triangles `rows` to its height, rising `rise` units a second without end,
// each faintly lit (`base`) and now and then flaring (to `flare`) and fading
// on its own time (shuffled: none in step, nothing travelling round it).
// White light, added over what's there: PLAY's while you're in a queue.
static void Draw_FacetDrift(qwl_rect_t r, float rows, float rise_v, float base, float flare)
{
	float rh = r.h / rows, side = rh / 0.866f;   // a row's height, a triangle's side
	float rise = (float)fmod(curtime * rise_v, (double)rh);
	int row0 = (int)floor(curtime * rise_v / rh);   // rows risen so far: a row's own number is j - row0, kept as it goes up
	int cols = (int)(r.w / side) + 3, j, i, up;
	UI_ClipBegin(r);
	UI_BlendAdd();
	for (j = -1; j <= (int)rows + 1; j++) {
		float y = r.y + r.h - (j + 1) * rh - rise;   // from the foot up
		int jw = j - row0;
		for (i = -1; i < cols; i++) {
			for (up = 0; up < 2; up++) {
				float x = r.x + i * side + (up ? 0 : side * 0.5f) - ((jw & 1) ? side * 0.5f : 0);
				float ph = Hash01(jw * 977 + i * 31 + up), period = 2.0f + 2.5f * Hash01(jw * 131 + i * 7 + up + 5000);
				float wave = (float)sin(2 * M_PI * (curtime / period + ph));
				float k = base + flare * (float)pow(max(0.0f, wave), 6.0);   // a brief flare, then nothing a while
				UI_PicTint(Rect(x, y, side, rh), up ? "facet-up" : "facet-down", COL_WHITE, k);
			}
		}
	}
	UI_BlendNormal();
	UI_ClipEnd();
}

#define SEARCH_ROWS   2.4f    // PLAY's while you're in a queue: the triangles' rows to its height...
#define SEARCH_RISE   9.0f    // ...drifting up this many units a second...
#define SEARCH_BASE   0.04f   // ...every triangle this faint...
#define SEARCH_FLARE  0.30f   // ...and at its flare this bright


/*
Top bar, after Overwatch's: a black strip, then a flat dark band in two
wings, ending square and sharp either side of the black the PLAY tab stands
in, the tab over and under the band (its corners a card's). Home block at the
far left, nav in the left wing, account cluster in the right wing with the
avatar and settings in darker square cells flush to the edge. The tab is
baked (tools/qwl_assets.py "top bar"); its size is mirrored by the TB_*
constants. `in`: seconds since the nav came (back) up; it fades in.
*/
static void Draw_MainBar(float in)
{
	float cx = CW / 2;
	float pulse = 0.5f + 0.5f * (float)sin(curtime * 1.8);
	qwl_rect_t tabr = Rect(cx - TB_TAB_W / 2, TB_TAB_Y, TB_TAB_W, TB_TAB_H);
	float wing_l = UI_SnapX(cx - TB_TAB_W / 2 - TB_GAP_X);   // the left wing ends here...
	float wing_r = UI_SnapX(cx + TB_TAB_W / 2 + TB_GAP_X);   // ...the right one starts here (on pixels: they meet the black exactly)
	qbool home_hot = (UI_Hover() == HIT_HOME) || tab == TAB_HOME;
	qbool play_hot = (UI_Hover() == HIT_TAB0 + TAB_PLAY);
	qbool queued = Play_QueueState() != Q_IDLE;   // in a queue: PLAY works, on every page
	float cluster_x, old;
	int nav_split;   // the nav items the left wing holds; the rest go right

	// band: two flat wings, ending square and sharp either side of the black the
	// tab stands in (that black under the wings' ends: nothing shows between)
	{
		qwl_rect_t band = BarBand();
		UI_Fill(Rect(wing_l - 1, band.y, wing_r - wing_l + 2, band.h), COL_BLACK);
		UI_Pic(Rect(0, band.y, wing_l, band.h), "topbar-band", 1.0f);
		UI_Pic(Rect(wing_r, band.y, CW - wing_r, band.h), "topbar-band", 1.0f);
	}

	// home block
	UI_Pic(Rect(0, TB_Y, TB_HOME_W, TB_H), home_hot ? "topbar-home-hot" : "topbar-home", 1.0f);
	{   // the QWL mark, as the way home
		float mh = 32, mw = mh * 396.0f / 416.0f;
		UI_Pic(Rect(TB_HOME_W / 2 - mw / 2, TB_Y + TB_H / 2 - mh / 2, mw, mh), "logo-mark-white", 1.0f);
	}
	UI_Region(HIT_HOME, Rect(0, TB_Y, TB_HOME_W, TB_H));

	cluster_x = Draw_Account();
	old = PushAlpha(EaseOutCubic(Clamp01(in / 0.3f)));

	// the nav from the home block across the left wing, as far as it goes
	nav_split = NavLeftCount(wing_l - 30 - (TB_HOME_W + NAV_GAP / 2));
	Draw_NavGroup(nav_items, nav_split, TB_HOME_W + NAV_GAP / 2, wing_l - 30, false);   // the first cell starts where the home block ends

	// PLAY tab: its light radiates sideways along the band (like Overwatch's),
	// then the plate, then the word centred on it (the QWL mark lives in the
	// home block now)
	// radiance: the tab emits light from its whole outline. Copies of its
	// blurred outline grow outward from the centre and fade; each is softer
	// than the spacing between them, so it reads as one continuous outflow.
	if (tab != TAB_PLAY && !queued) {   // the call to come: not on PLAY (where you are), nor while it's searching
		const int copies = 6;
		const double period = 2.6;          // seconds for light to travel out
		const float aw = TB_TAB_W + 2 * 46, ah = TB_TAB_H + 2 * 46;   // sprite incl. margin
		float tcx = tabr.x + tabr.w / 2, tcy = tabr.y + tabr.h / 2;
		int k;
		for (k = 0; k < copies; k++) {
			float u = (float)fmod(curtime / period + (double)k / copies, 1.0);
			float sc = 1.0f + 0.6f * u;
			float a = 0.75f * (float)pow(1.0 - u, 1.5) * (float)min(1.0, u * 4.0);
			if (play_hot) a *= 1.35f;
			UI_Pic(Rect(tcx - aw * sc / 2, tcy - ah * sc / 2, aw * sc, ah * sc), "topbar-play-aura", a);
		}
		// a steady core so the edge never goes dark between copies
		UI_Pic(Rect(tcx - aw / 2, tcy - ah / 2, aw, ah), "topbar-play-aura", play_hot ? 0.7f : 0.5f);
	}
	if (tab != TAB_PLAY && !queued) UI_Pic(Rect(cx - 260, tabr.y + tabr.h / 2 - 120, 520, 240), "glow-accent", 0.2f + 0.15f * pulse + (play_hot ? 0.15f : 0.0f));
	if (queued) {   // searching: lit, the room's facets drifting up inside it (nothing leaves it)
		UI_Plate(tabr, "topbar-play-hot", 1.0f);
		Draw_FacetDrift(tabr, SEARCH_ROWS, SEARCH_RISE, SEARCH_BASE, SEARCH_FLARE);
	}
	else if (tab == TAB_PLAY) UI_PlateTint(tabr, "topbar-play", COL_SUBDUED, 1.0f);   // where you are: its colour quieter, still solid
	else UI_Plate(tabr, play_hot ? "topbar-play-hot" : "topbar-play", 1.0f);
	if (tab == TAB_PLAY) {
		// arriving: a flare runs out along the band from the tab, both ways, and fades
		float u = Clamp01(PageClock() / 0.7f), w = CW * (0.15f + 0.85f * EaseOutCubic(u)), a = (1 - u) * (1 - u);
		if (a > 0.01f) {
			UI_BlendAdd();
			UI_PicTint(Rect(cx - w / 2, TB_Y + TB_H - 14, w, 28), "glow-white", COL_ACCENT_HOT, 0.9f * a);
			UI_PicTint(Rect(cx - w * 0.35f, TB_Y - 6, w * 0.7f, TB_H + 12), "glow-white", COL_ACCENT, 0.35f * a);
			UI_BlendNormal();
		}
	}
	if (queued) Draw_PlayQueueing(tabr);   // searching: what's happening and the time, in PLAY's place
	else {
		qwl_text_t t = THead(46, COL_WHITE);
		t.track = 0.04f;
		UI_TextBox(Rect(tabr.x, tabr.y, tabr.w, tabr.h - 4), t, HA_CENTER, VA_MIDDLE, "PLAY");
	}
	UI_Region(HIT_TAB0 + TAB_PLAY, tabr);

	// the rest of it after the PLAY tab, up to the account cluster
	if (nav_split < (int)(sizeof(nav_items) / sizeof(nav_items[0])))
		Draw_NavGroup(nav_items + nav_split, (int)(sizeof(nav_items) / sizeof(nav_items[0])) - nav_split, wing_r + 30, cluster_x - 30, false);
	PopAlpha(old);
}

// Whether a page's tabs show now: a page may have none for the view it's on
// (its first label NULL).
qbool NavTabs_Shown(const qwl_navtabs_t *tabs)
{
	return tabs && tabs->count > 0 && tabs->label(0);
}

// A page's tabs as they are now: their labels and glyphs; returns how many
// (up to 16, ending early at a NULL label).
static int NavTabsGather(const qwl_navtabs_t *tabs, const char **labels, const char **icons)
{
	int n = 0, most = min(tabs->count, 16);
	while (n < most && (labels[n] = tabs->label(n)) != NULL) {
		icons[n] = tabs->icon ? tabs->icon(n) : NULL;
		n++;
	}
	return n;
}

// A place stepped into (a page's topnav): its tabs hold the bar, one flat
// band, the nav and PLAY gone; the home block is the way back out. `in`:
// seconds since they arrived (they come in one after another).
static void Draw_OwnBar(const qwl_navtabs_t *own, float in)
{
	const char *labels[16], *icons[16];
	qbool back_hot = UI_Hover() == HIT_BACK;
	qwl_rect_t home = Rect(0, TB_Y, TB_HOME_W, TB_H);
	int n = NavTabsGather(own, labels, icons);

	UI_Pic(BarBand(), "topbar-band", 1.0f);
	UI_Pic(home, back_hot ? "topbar-home-hot" : "topbar-home", 1.0f);
	UI_PicTint(RCentered(ROffset(home, back_hot ? -2 : 0, 0), 22, 22), "icon-chevron-left", COL_WHITE, 1.0f);
	UI_Region(HIT_BACK, home);
	Draw_Account();
	UI_NavTabs(Rect(TB_HOME_W, TB_Y, 0, TB_H), NAV_PX, NAV_GAP / 2, labels, icons, n, own->selected(), HIT_TOPNAV0, in);
}

// The queue, while you're in one, on every page: a box at the foot of the
// screen, in the middle (on PLAY where its hint sat). On top how long you've
// waited and what's happening, and while searching its button: CANCEL (a
// match found is the ready modal's, Draw_ReadyModal). Under that every queue you're in, a
// row each, in its mode's colour: the box grows up as you add one. It rises
// in as you queue and sinks away as you leave.
#define QB_W     400
#define QB_HEAD  60    // the time, the state, the button
#define QB_ROW   30    // a queue
#define QB_GAP   22    // above the footer
TRANSIENT static struct {
	float k;               // how far in
	double last;           // drawn then (UI_Now)
	qwl_qstate_t shown;    // what it says (kept while it sinks away)...
	double clock;          // ...the time it shows...
	int rows;              // ...and how many queues it lists
} qbox = { 0, 0, Q_IDLE };

// In the match, what the box says: off its server, to rejoin; on it, its game as KTX has it.
static const char *Qb_InGame(void)
{
	int mn, a, b;
	qwl_ktx_t ph = Play_GamePhase(&mn, &a, &b);
	if (Play_RejoinLeft() >= 0) return "LEFT  -  REJOIN";
	return ph == KTX_WARMUP ? "WARMUP" : ph == KTX_COUNTDOWN ? "COUNTDOWN" : ph == KTX_LIVE ? va("LIVE  -  %d MIN LEFT  -  %d : %d", mn, a, b) : "IN MATCH";
}

void Draw_QueueBox(void)
{
	double now = UI_Now();
	qwl_qstate_t s = Play_QueueState();
	int n = Play_QueueCount(), i;
	float e, old, cap, h;
	qwl_rect_t r;
	color_t accent = Play_QueueColor(0);
	qwl_text_t tt = THead(30, COL_WHITE), kt = TLabel(10, accent), nt = TLabel(11, COL_WHITE);

	qbox.k = UI_Ease(qbox.k, s != Q_IDLE ? 1.0f : 0.0f, (float)bound(0, now - qbox.last, 0.1), 12.0f);
	qbox.last = now;
	if (s != Q_IDLE) { qbox.shown = s; qbox.clock = Play_RejoinLeft() >= 0 ? Play_RejoinLeft() : Play_QueueClock(); qbox.rows = n; }
	if (qbox.k < 0.01f || qbox.shown == Q_IDLE) return;
	e = EaseOutCubic(qbox.k);
	h = QB_HEAD + qbox.rows * QB_ROW + (qbox.rows ? 10 : 0);
	r = Rect(CW / 2 - QB_W / 2, PAGE_BOTTOM - QB_GAP - h + 14 * (1 - e), QB_W, h);
	old = PushAlpha(e);
	UI_Drop(r, 18, 0.7f);
	UI_Card(r, COL_ROW);

	// the head: the time (found: left to ready up), what's happening, the button
	kt.track = 0.3f;
	nt.track = 0.25f;
	if (s == Q_INGAME && Play_RejoinLeft() >= 0) tt.color = COL_LOSS;   // left the match: the time to rejoin it, in red
	UI_TextBox(Rect(r.x + 20, r.y, 0, QB_HEAD), tt, HA_LEFT, VA_MIDDLE, FmtClock(qbox.clock));
	{
		float x = r.x + 20 + UI_TextWidth(tt, "00:00") + 16, o;
		cap = UI_CapHeight(kt);
		o = PushAlpha(qbox.shown == Q_SEARCHING ? 0.45f + 0.55f * (0.5f + 0.5f * (float)sin(curtime * 4.2)) : 1.0f);
		UI_Circle(x + 3, r.y + QB_HEAD / 2 - cap / 2, 3.5f, accent);   // live
		PopAlpha(o);
		UI_TextAt(x + 13, r.y + QB_HEAD / 2 - cap, kt, qbox.shown == Q_SEARCHING ? "SEARCHING" : qbox.shown == Q_FOUND ? "MATCH FOUND"
		          : qbox.shown == Q_READY ? "WAITING FOR OPPONENT" : qbox.shown == Q_INGAME ? Qb_InGame() : "CONNECTING");
	}
	if (s == Q_SEARCHING) UI_Button(HIT_QUEUE_ACT, Rect(r.x + r.w - 112, r.y + (QB_HEAD - 36) / 2, 96, 36), BTN_MUTED, "CANCEL", 0);   // found: the ready modal's
	if (s == Q_INGAME) {   // back to it: rejoin; in its warmup, ready; else resume
		int mn, a, b;
		qwl_ktx_t ph = Play_GamePhase(&mn, &a, &b);
		UI_Button(HIT_QUEUE_ACT, Rect(r.x + r.w - 112, r.y + (QB_HEAD - 36) / 2, 96, 36), BTN_PRIMARY, !Play_InGame() ? "REJOIN" : ph == KTX_WARMUP ? "READY" : "RESUME", 0);
	}

	// the queues, a row each: its mode's colour, its whole name
	if (qbox.rows) UI_HLine(r.x + 20, r.y + QB_HEAD, r.w - 40, COL_RULE_FAINT);
	for (i = 0; i < qbox.rows && i < n; i++) {
		float y = r.y + QB_HEAD + 5 + i * QB_ROW;
		UI_Card(Rect(r.x + 20, y + QB_ROW / 2 - 7, 4, 14), Play_QueueColor(i));
		UI_TextBox(Rect(r.x + 34, y, r.w - 54, QB_ROW), nt, HA_LEFT, VA_MIDDLE, Play_QueueName(i));
	}
	PopAlpha(old);
}

// The top bar: the nav, or the open page's own tabs in its place (topnav).
void Draw_TopBar(const qwl_navtabs_t *own)
{
	static const qwl_navtabs_t *shown;   // whose tabs hold the bar (NULL: the nav)
	static double since;                 // since when
	if (!NavTabs_Shown(own)) own = NULL;   // none for the view it's on: the nav
	if (own != shown || since == 0) { shown = own; since = curtime; }
	UI_Fill(Rect(0, 0, CW, BarBand().y), COL_BLACK);   // the black strip over it, to the band's top exactly
	UI_Pic(Rect(0, BAR_H, CW, 16), "topbar-shadow", 1.0f);    // under PLAY, which hangs past the band
	if (own) Draw_OwnBar(own, (float)(curtime - since));
	else Draw_MainBar((float)(curtime - since));
}

// The open page's own tabs (qwl_page_t.subnav) on the sub-bar: under the top
// bar, its left with the first nav cell's, the same for every page. When
// they change (another page's, or this one's), the band eases from the width it had to
// theirs (growing out from its left if there was none) and they arrive one
// after another.
#define SUBNAV_MORPH_S 0.32f
void Draw_SubNav(const qwl_navtabs_t *sn)
{
	static const qwl_navtabs_t *shown;   // whose tabs the band holds
	static const char *shown_first;      // ...the first of them, and how many (a page's own can change)
	static int shown_n;
	static double since;                // when they arrived
	static float from_w, band_w;        // the band's width then, and as last drawn
	const char *labels[16], *icons[16];
	int n;
	float u, px = 17, pad = 26, room = CW - 2 * TB_HOME_W;
	n = sn ? NavTabsGather(sn, labels, icons) : 0;
	if (sn != shown || n != shown_n || (n && labels[0] != shown_first)) {   // another page's tabs, or this page's changed
		from_w = shown_n ? band_w : 0;
		shown = sn;
		shown_n = n;
		shown_first = n ? labels[0] : NULL;
		since = curtime;
	}
	if (!n) { band_w = 0; return; }
	// many tabs: tighter, then smaller, until they fit (the nav does the same)
	while (UI_SubNavWidth(px, pad, labels, icons, n) > room && (pad > 12 || px > 13)) {
		if (pad > 12) pad -= 2;
		else px -= 1;
	}
	u = EaseOutCubic(Clamp01((float)(curtime - since) / SUBNAV_MORPH_S));
	band_w = from_w + (UI_SubNavWidth(px, pad, labels, icons, n) - from_w) * u;
	UI_SubNav(Rect(TB_HOME_W, SUBNAV_Y, band_w, SUBNAV_H), px, pad, labels, icons, n, sn->selected(), HIT_SUBNAV0, (float)(curtime - since));
}

void Draw_FooterHints(void)
{
	qwl_me_t me = QWL_API_Me();
	qwl_rect_t foot = Rect(40, PAGE_BOTTOM, CW - 80, FOOT_H);
	qwl_text_t t = TBody(11, COL_FG_DIM);
	// a ground of its own: scrolling pages pass under it
	UI_Fill(Rect(0, PAGE_BOTTOM, CW, FOOT_H), QWL_RGB(QWL_HEX_BAND, 235));
	UI_Pic(Rect(0, PAGE_BOTTOM, CW, 2), "line-fade", 0.6f);
	UI_TextBox(foot, t, HA_LEFT, VA_MIDDLE, tab == TAB_PLAY
	           ? "ENTER  find match      1 - 5  mode      ESC  back"
	           : tab == TAB_HOME
	           ? "ENTER  view in shop      LEFT / RIGHT  promos      ~  console"
	           : tab == TAB_CLANS
	           ? (clan_view ? "ESC  all clans      WHEEL  scroll" : "LEFT / RIGHT  4on4 / 2on2      WHEEL  scroll      ESC  back")
	           : tab == TAB_SETTINGS
	           ? "UP / DOWN  select      LEFT / RIGHT  change      ENTER  edit / bind      ESC  back"
	           : tab == TAB_PROFILE
	           ? "LEFT / RIGHT  mode      ESC  back"
	           : tab == TAB_LADDER
	           ? "LEFT / RIGHT  mode      UP / DOWN  scroll      ESC  back"
	           : "ESC  back");
	if (cls.state >= ca_connected) {
		// in a game: this screen is the in-game menu too — say where, offer the way back
		qwl_rect_t r = foot;
		qwl_text_t l = TLabel(8, COL_WIN), sv = TBody(11, COL_FG_2);
		qwl_rect_t dc = RCutRight(&r, 120, 8), rs = RCutRight(&r, 120, 18);
		l.track = 0.3f;
		dc = RInsetXY(dc, 0, 5); rs = RInsetXY(rs, 0, 5);
		UI_Button(HIT_DISCONNECT, dc, BTN_MUTED, "DISCONNECT", 0);
		UI_Button(HIT_RESUME, rs, BTN_PRIMARY, "RESUME", 0.15f);
		UI_TextBox(r, sv, HA_RIGHT, VA_MIDDLE, cls.servername);
		UI_TextBox(Rect(r.x, r.y, r.w - UI_TextWidth(sv, cls.servername) - 12, r.h), l, HA_RIGHT, VA_MIDDLE, "IN GAME");
		UI_Circle(r.x + r.w - UI_TextWidth(sv, cls.servername) - 12 - UI_TextWidth(l, "IN GAME") - 9, r.y + r.h / 2, 3, COL_WIN);
	}
	else {
		t.color = COL_FG_FAINT;
		UI_TextBox(foot, t, HA_RIGHT, VA_MIDDLE, va("%s  -  %s", me.username, QWL_API_Host()));
	}
}

// ---------------------------------------------------------------------------
// The ready modal (Overwatch's dialog, timed off a recording of it): a match
// found, on every page. The page darkens behind it; a band the screen's width,
// already in place, grows to its height from nothing (quick, then easing);
// once it's there what's in it comes in, sliding a little left to right, the
// button last. On the band (flat, dark) the queue in
// its mode's colour over MATCH FOUND; three cards, alive: the mode, its art
// playing over its paint (the mode tile's); the seconds left in big figures
// in a ring of dots going dark as the time runs (ticking each second, red
// and harder at the end); the players, a slot each (yours your portrait),
// popping in the mode's colour as each readies up. The time running out
// along the band's foot. Under it a darker strip with the one button, READY,
// white and plain (ENTER too). Readied: YOU'RE READY, waiting for the rest.
// Everyone in: the menu behind it gives way to a ground of polygons, very
// dark (landing from the middle out), what's in it goes, the band slims, and
// ENTERING LOBBY with the spinner beside it slides in from the left; then it
// goes.
#define RM_HEX_BAND   0x20222c   // the band, lighter than what's on it (Overwatch's)...
#define RM_GROUND_T   0.40f      // everyone in: the polygons' ground coming in under it over this
#define RM_HEX_STRIP  0x16171e   // ...the strip under it, a step darker
#define RM_HEX_CARD   0x101117   // ...a card on the band, sunk into it
#define RM_DIM        0.90f      // the page under it darkened this much (near black: the band stands out)...
#define RM_DIM_T      0.45f      // ...over this
#define RM_GROW_T     0.16f      // the band grows to its height from nothing over this...
#define RM_IN_AT      0.20f      // ...what's in it coming in from this, over...
#define RM_IN_T       0.13f
#define RM_SLIDE      23         // ...from this far left
#define RM_BTN_AT     0.32f      // ...the button last
#define RM_BTN_SLIDE  8
#define RM_ART_AT     0.35f      // the mode's art sets off this long after it opens
#define RM_BAND_H     400
#define RM_STRIP_H    84
#define RM_CARD_W     320
#define RM_CLOCK_W    230
#define RM_CARD_H     190
#define RM_DOTS       40         // the clock's ring: dots round it...
#define RM_DOTS_R     64         // ...this far out
#define RM_LAST       5          // the last seconds: red, ticking harder
#define RM_SLOTS      16         // players at most (4v4: 8)
#define RM_OUT_T      0.15f      // everyone in: what's in it goes over this...
#define RM_SLIM_AT    0.10f      // ...the band slimming from this...
#define RM_SLIM_T     0.28f      // ...over this...
#define RM_SLIM_H     180        // ...to this...
#define RM_MSG_AT     0.30f      // ...and ENTERING LOBBY coming in from this, over...
#define RM_MSG_T      0.30f
#define RM_MSG_SLIDE  40         // ...from this far left
#define RM_OPEN_T     0.45f      // in the lobby: the band opening to the screen over this (the words going on to the right)...
#define RM_FADE_T     0.30f      // ...then fading, the lobby under it
#define RM_POP        0.35f      // a slot readying up pops over this

TRANSIENT static struct {
	float k;             // how far in (out as it goes)
	double last;         // drawn then (UI_Now)
	double opened;       // when it opened
	double entering;     // when everyone was in (0: not yet)
	qbool open;
	double ready_at[RM_SLOTS];   // when each slot readied up (0: not yet)
} rmod;

static qbool ReadyModal_Up(qwl_qstate_t s)
{
	return s == Q_FOUND || s == Q_READY || s == Q_CONNECTING || s == Q_LOBBY;
}

// A card on the band, its middle at (cx, y), w wide.
static qwl_rect_t Rm_Card(float cx, float y, float w)
{
	qwl_rect_t r = Rect(cx - w / 2, y, w, RM_CARD_H);
	UI_Card(r, QWL_RGB(RM_HEX_CARD, 255));
	return r;
}

// A player's slot: a round portrait (yours; the others anonymous) in a thick
// ring, quiet grey until they ready up, then the mode's colour with a tick,
// popping as it happens (bigger, a round flash).
#define RM_RING 0.06f   // the ring's width, of the slot (avatar-ring-thick's)
static void Draw_RmSlot(qwl_rect_t r, int slot, qbool you, qbool ready, color_t c)
{
	double now = UI_Now();
	qwl_me_t me = QWL_API_Me();
	float pop, sc;
	qwl_rect_t face;
	if (ready && !rmod.ready_at[slot]) rmod.ready_at[slot] = now;
	pop = ready ? 1 - Clamp01((float)(now - rmod.ready_at[slot]) / RM_POP) : 0;
	sc = 1 + 0.18f * pop * pop;
	r = RCentered(r, r.w * sc, r.h * sc);
	face = RInset(r, r.w * RM_RING * 0.8f);   // the portrait inside the ring, a hair under it
	if (you) UI_Avatar(face, me.avatar_id, 1.0f);
	else UI_Pic(face, "avatar-anon", 1.0f);
	if (pop > 0) UI_Circle(r.x + r.w / 2, r.y + r.h / 2, r.w / 2, QWL_RGB(HEX_WHITE, (int)(200 * pop * pop)));   // the flash as it readies
	UI_PicTint(r, "avatar-ring-thick", ready ? c : COL_SURFACE_3, 1.0f);
	if (ready) {
		float cs = r.w * 0.36f;
		UI_Circle(r.x + r.w - cs * 0.35f, r.y + r.h - cs * 0.35f, cs / 2, c);
		UI_PicTint(RCentered(Rect(r.x + r.w - cs * 0.35f, r.y + r.h - cs * 0.35f, 0, 0), cs * 0.6f, cs * 0.6f), "icon-check", COL_WHITE, 1.0f);
	}
}

// The players: your side over theirs (1v1: you and them side by side, VS
// between), a slot each, how many are ready under them.
static void Draw_RmPlayers(qwl_rect_t r, color_t c)
{
	int ready, total = min(Play_FoundPlayers(&ready), RM_SLOTS), side = total / 2, i;
	qbool you_ready = Play_QueueState() != Q_FOUND;
	int others = ready - you_ready;   // the others ready, in order after you
	qwl_text_t l = TLabel(10, COL_FG_DIM), n = THead(18, COL_WHITE);
	float sz = side <= 1 ? 66 : side == 2 ? 50 : 38, gap = side <= 1 ? 52 : 10, mid = r.y + r.h / 2 - 2;
	l.track = 0.3f;
	UI_TextBox(Rect(r.x, r.y + 20, r.w, 0), l, HA_CENTER, VA_TOP, "PLAYERS READY");
	for (i = 0; i < total; i++) {
		int row = side <= 1 ? 0 : i / side, col = side <= 1 ? i : i % side, per = side <= 1 ? total : side;
		float rw = per * sz + (per - 1) * gap, y = side <= 1 ? mid - sz / 2 : mid - sz - 4 + row * (sz + 8);
		qbool on = i == 0 ? you_ready : i <= others;
		Draw_RmSlot(Rect(r.x + (r.w - rw) / 2 + col * (sz + gap), y, sz, sz), i, i == 0, on, c);
	}
	if (side <= 1) {   // 1v1: VS between you
		qwl_text_t vs = THead(16, COL_FG_DIM);
		UI_TextBox(Rect(r.x, mid - 10, r.w, 20), vs, HA_CENTER, VA_MIDDLE, "VS");
	}
	UI_TextBox(Rect(r.x, r.y + r.h - 36, r.w, 0), n, HA_CENTER, VA_TOP, va("%d / %d", ready, total));
}

// The clock: the seconds left in big figures, a ring of dots round them
// going dark as the time runs, the figures ticking each second (in the last
// ones red, harder).
static void Draw_RmClock(qwl_rect_t r, qwl_qstate_t s, color_t c)
{
	qwl_text_t l = TLabel(10, COL_FG_DIM);
	float cx = r.x + r.w / 2, cy = r.y + r.h / 2 - 10, left = Play_ReadyLeft(), frac = Clamp01(left / Play_ReadyWindow());
	int i, lit = (int)ceil(frac * RM_DOTS);
	qbool last = left <= RM_LAST;
	l.track = 0.3f;
	for (i = 0; i < RM_DOTS; i++) {   // from 12 o'clock round: the first to go dark the last lit
		float a = (float)(2 * M_PI * i / RM_DOTS - M_PI / 2);
		UI_Circle(cx + RM_DOTS_R * (float)cos(a), cy + RM_DOTS_R * (float)sin(a), 2.6f, i < lit ? (last ? COL_ACCENT : c) : COL_SURFACE_3);
	}
	{   // the figures, ticking: a bump at each new second, fading through it
		float ph = left - (float)floor(left), bump = (last ? 0.22f : 0.08f) * (float)pow(ph, 8.0);
		qwl_text_t big = THead(58 * (1 + bump), last ? COL_ACCENT : COL_WHITE);
		UI_TextBox(Rect(r.x, cy - UI_CapHeight(big) / 2, r.w, 0), big, HA_CENTER, VA_TOP, va("%d", (int)ceil(left)));
	}
	UI_TextBox(Rect(r.x, r.y + r.h - 30, r.w, 0), l, HA_CENTER, VA_TOP, s == Q_READY ? "WAITING FOR PLAYERS" : "SECONDS TO READY UP");
}

// The mode: its art playing over its paint, filling the card (the mode tile's,
// from RM_ART_AT after it opens); its glyph at the top, its name at the foot
// on a flat scrim.
static void Draw_RmMode(qwl_rect_t r, float t)
{
	qwl_text_t n = THead(18, COL_WHITE), sub = TLabel(9, COL_FG_2);
	sub.track = 0.25f;
	Play_DrawFoundArt(r, Rect(r.x + r.w * 0.25f, r.y, r.w * 0.75f, r.h), t - RM_ART_AT);
	UI_PicRoundedTintAt(r, Rect(r.x, r.y + r.h - 62, r.w, 62), "solid-white", QWL_RGB(RM_HEX_CARD, 255), QWL_RADIUS_SOFT, 0.88f);   // a flat scrim under the words
	UI_TextAt(r.x + 18, r.y + r.h - 42, n, Play_QueueName(0));
	UI_TextAt(r.x + 18, r.y + r.h - 20, sub, Play_FoundSub());
	UI_TextAt(r.x + 18, r.y + 18, THead(30, COL_WHITE), Play_FoundGlyph());
}

// The strip's button: READY (white, plain, growing a little under the pointer);
// readied, YOU'RE READY, quiet.
static void Draw_RmButton(qwl_rect_t strip, qwl_qstate_t s, float in)
{
	qwl_rect_t b = ROffset(RCentered(strip, 260, 52), -RM_BTN_SLIDE * (1 - in), 0);   // in from a little to the left
	float old;
	if (in <= 0) return;
	old = PushAlpha(in);
	if (s == Q_FOUND) {
		UI_GrowBegin(HIT_READY, b);
		UI_Card(b, UI_Hover() == HIT_READY ? COL_WHITE : COL_FG);
		UI_TextBox(b, THead(22, COL_INK), HA_CENTER, VA_MIDDLE, "READY");
		UI_Region(HIT_READY, b);
		UI_GrowEnd();
	}
	else {
		qwl_text_t t = THead(18, COL_FG_2);
		float tw = UI_TextWidth(t, "YOU'RE READY"), ic = 16;
		UI_Card(b, COL_SURFACE_3);
		UI_PicTint(Rect(b.x + (b.w - tw - ic - 10) / 2, b.y + (b.h - ic) / 2, ic, ic), "icon-check", COL_WIN, 1.0f);
		UI_TextBox(Rect(b.x + (b.w - tw - ic - 10) / 2 + ic + 10, b.y, tw, b.h), t, HA_LEFT, VA_MIDDLE, "YOU'RE READY");
	}
	PopAlpha(old);
}

// Keys while it's up: ENTER readies you; the rest are its (the page under it
// takes none). Clicks go on to its regions.
qbool ReadyModal_Key(int key)
{
	qwl_qstate_t s = Play_QueueState();
	if (!ReadyModal_Up(s) || key == K_MOUSE1 || key == K_MOUSE2) return false;
	if ((key == K_ENTER || key == KP_ENTER) && s == Q_FOUND) Play_QueueAct();
	if (key == K_BACKSPACE && s == Q_FOUND) Play_QueueDecline();
	if (key == K_ESCAPE && s == Q_LOBBY && !Play_Match()) Cbuf_AddText("qwl_mock idle\n");   // the mock's lobby: out of it (a real one runs its course)
	return true;
}

void Draw_ReadyModal(void)
{
	qwl_qstate_t s = Play_QueueState(), shown;
	double now = UI_Now();
	float t, ec, dim, grow, in, btn, out, slim, h, strip_h, old, cy = CH * 0.46f;
	qwl_rect_t band, strip;
	color_t c = Play_QueueColor(0);

	if (ReadyModal_Up(s) && !rmod.open) {   // opening: no one ready yet
		rmod.opened = now;
		rmod.entering = 0;
		memset(rmod.ready_at, 0, sizeof(rmod.ready_at));
	}
	if ((s == Q_CONNECTING || s == Q_LOBBY) && !rmod.entering) rmod.entering = now;
	if (s != Q_LOBBY) Lobby_Close();
	rmod.open = ReadyModal_Up(s);
	rmod.k = UI_Ease(rmod.k, rmod.open ? 1.0f : 0.0f, (float)bound(0, now - rmod.last, 0.1), rmod.open ? 30.0f : 9.0f);
	rmod.last = now;
	if (rmod.k < 0.01f) return;
	t = (float)(now - rmod.opened);
	ec = rmod.entering ? (float)(now - rmod.entering) : -1;   // since everyone was in
	shown = rmod.entering ? Q_READY : s;   // what's in it, going, as it was
	dim = RM_DIM * EaseOutCubic(Clamp01(t / RM_DIM_T));
	grow = EaseOutCubic(Clamp01(t / RM_GROW_T));
	out = ec >= 0 ? 1 - Clamp01(ec / RM_OUT_T) : 1;
	slim = ec >= 0 ? EaseInOutCubic(Clamp01((ec - RM_SLIM_AT) / RM_SLIM_T)) : 0;
	in = EaseOutCubic(Clamp01((t - RM_IN_AT) / RM_IN_T)) * out;
	btn = EaseOutCubic(Clamp01((t - RM_BTN_AT) / RM_IN_T)) * out;
	old = PushAlpha(rmod.k);

	UI_Backdrop(HIT_READY_BACK, Rect(0, 0, CW, CH));   // nothing under it takes a click
	UI_Fill(Rect(0, 0, CW, CH), QWL_RGB(QWL_HEX_BG, (int)(255 * dim)));
	if (ec >= 0) Draw_FacetGround(&pg_lobby, EaseOutCubic(Clamp01(ec / RM_GROUND_T)), ec);   // everyone in: the menu goes, a ground of polygons in its place
	if (s == Q_LOBBY) {   // the lobby, under the band opening to the screen and fading
		float lt = (float)Play_QueueClock(), open = EaseInOutCubic(Clamp01(lt / RM_OPEN_T)), fade = 1 - Clamp01((lt - RM_OPEN_T) / RM_FADE_T);
		Lobby_Draw(lt);
		if (fade > 0) {
			float o = PushAlpha(fade), bh = RM_SLIM_H + (CH - RM_SLIM_H) * open, gone = Clamp01(lt / 0.25f);
			qwl_rect_t b = UI_SnapRect(Rect(0, cy - RM_SLIM_H / 2 - (cy - RM_SLIM_H / 2) * open, CW, bh));
			UI_Fill(b, QWL_RGB(RM_HEX_BAND, 255));
			if (gone < 1) {   // ENTERING LOBBY going on to the right
				float o2 = PushAlpha(1 - gone);
				Draw_Entering(Rect(0, cy - 30, CW, 60), "ENTERING LOBBY", RM_MSG_SLIDE * EaseInOutCubic(gone));
				PopAlpha(o2);
			}
			PopAlpha(o);
		}
		PopAlpha(old);
		return;
	}
	// the band and the strip under it as one, growing from their middle; everyone
	// in, slimming to a line, the strip folding into it
	h = (RM_BAND_H + RM_STRIP_H) * grow;
	h += (RM_SLIM_H - h) * slim;
	strip_h = RM_STRIP_H * grow * (1 - slim);
	if (h < 1) { PopAlpha(old); return; }
	band = UI_SnapRect(Rect(0, cy - h / 2, CW, h - strip_h));
	strip = UI_SnapRect(Rect(0, band.y + band.h, CW, strip_h));
	if (strip.h > 0) UI_Fill(Rect(strip.x, strip.y - 2, strip.w, strip.h + 2), QWL_RGB(RM_HEX_STRIP, 255));   // the strip first, on up under the band: no row between them
	UI_Fill(band, QWL_RGB(RM_HEX_BAND, 255));
	if (out > 0) {   // the time running out, from both ends to the middle, along the band's foot
		float left = Play_ReadyLeft() / Play_ReadyWindow(), w = CW * Clamp01(left);
		float o = PushAlpha(out);
		UI_Fill(Rect(CW / 2 - w / 2, band.y + band.h - 4, w, 4), c);
		PopAlpha(o);
	}

	if (in > 0) {
		float o = PushAlpha(in), top = cy - (RM_BAND_H + RM_STRIP_H) / 2, dx = -RM_SLIDE * (1 - EaseOutCubic(Clamp01((t - RM_IN_AT) / RM_IN_T))), x0 = CW / 2 + dx;
		qwl_text_t k = TLabel(12, c), title = THead(48, COL_WHITE);
		k.track = 0.35f; title.track = 0.02f;
		UI_ClipBegin(band);   // as it grows (or slims), what's in it shows only inside it
		UI_TextBox(Rect(dx, top + 36, CW, 0), k, HA_CENTER, VA_TOP, Play_QueueName(0));
		UI_TextBox(Rect(dx, top + 60, CW, 0), title, HA_CENTER, VA_TOP, "MATCH FOUND");
		{
			float y = top + 60 + UI_CapHeight(title) + 34;
			Draw_RmMode(Rm_Card(x0 - RM_CLOCK_W / 2 - 14 - RM_CARD_W / 2, y, RM_CARD_W), t);
			Draw_RmClock(Rm_Card(x0, y, RM_CLOCK_W), shown, c);
			Draw_RmPlayers(Rm_Card(x0 + RM_CLOCK_W / 2 + 14 + RM_CARD_W / 2, y, RM_CARD_W), c);
		}
		UI_ClipEnd();
		PopAlpha(o);
	}
	if (strip.h > 0) Draw_RmButton(strip, shown, btn);

	if (ec >= 0) {   // everyone in: ENTERING LOBBY, the spinner beside it, sliding in from the left
		float e = EaseOutCubic(Clamp01((ec - RM_MSG_AT) / RM_MSG_T));
		if (e > 0) {
			float o = PushAlpha(e);
			Draw_Entering(band, "ENTERING LOBBY", -RM_MSG_SLIDE * (1 - e));
			PopAlpha(o);
		}
	}
	PopAlpha(old);
}

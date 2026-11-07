/*
QWLeague screen — PLAY: the servers' bar along the foot (the website's
queue dock: Match_Servers). Where you're matched is the whole search's, not
a mode's, so it's the page's own, fixed under everything. Its left the world's regions, one at a
time (the others say who's searching the picked mode there); the rest the
region's servers, every one in a row, to take in or out — the busiest
first, the down ones last (a server's city and how it stands in its
tooltip). Searching, it shows but can't change.
(The rest of PLAY: qwl_page_play.c, qwl_page_play.h.)
*/

#include "qwl_page_play.h"

#define PL_DOCK_REGION 320       // the continents the bar's left this wide, the region's servers the rest, one row
#define PL_SV_CHIP_MAX 200       // a server's chip (flag, city, count): at most this wide (as wide as its name needs, what's left shared)...
#define PL_SV_ON      0.40f      // ...yours the accent as though this opaque over the bar (mixed: solid, as every card)
TRANSIENT static char  pl_cont_drawn[PL_CONTINENTS][8], pl_sv_drawn[QWL_REGIONS][16];   // what the bar's regions were drawn as (a click takes that, not a list re-sorted since)

// A chip's count: how many accept it, of the `need` a match of the picked
// mode takes ("2/4"); returns its width (drawn at `x` from the right when `draw`).
static float ServerChip_Count(float rx, float y, float h, const match_server_t *sv, int need, float px, qbool draw)
{
	qwl_text_t k = THead(px + WP(1), sv->waiting ? COL_WIN : COL_FG_DIM), kn = THead(px, COL_FG_2);
	const char *a = va("%d", sv->waiting), *b = va("/%d", need);
	float aw = UI_TextWidth(k, a), bw = UI_TextWidth(kn, b);
	if (draw) {
		float ky = y + (h - UI_CapHeight(k)) / 2;
		UI_TextAt(rx - bw, ky + UI_CapHeight(k) - UI_CapHeight(kn), kn, b);
		UI_TextAt(rx - bw - aw, ky, k, a);
	}
	return aw + bw;
}

// A chip's own width for its city at `px` (its flag, the name, its count).
static float ServerChip_Width(const match_server_t *sv, int need, float px)
{
	float right = sv->offline ? WP(16) : ServerChip_Count(0, 0, 0, sv, need, px, false) + WP(8);
	qwl_text_t t = THead(px, COL_FG);
	t.track = 0.06f;
	return WP(39) + UI_TextWidth(t, UI_Upper(sv->city)) + right + WP(10);
}

// A server's chip: its flag, its city (smaller should the row be full; whole
// in its tooltip), how many of those a match needs already accept it (a meter
// along its foot: "2/4", the picked mode's), or a red mark when it's down
// (faded). Yours the accent, softened into the bar (PL_SV_ON), its city
// white; the rest a step off it. `id` its region (none: locked); `tip`, its hover's.
static void Draw_ServerChip(qwl_rect_t c, const match_server_t *sv, int need, int id, int tip, float px)
{
	qwl_text_t t = THead(px, sv->offline ? COL_FG_FAINT : sv->on ? COL_WHITE : COL_FG);
	float hk = UI_HoverK(tip), right_x = c.x + c.w - WP(8), nx = c.x + WP(39);
	t.track = 0.06f;
	UI_NineSliceTint(c, QWL_RADIUS_SOFT, "rr-white", sv->on ? ColorMix(COL_ROW, COL_ACCENT, PL_SV_ON + 0.1f * hk) : ColorMix(COL_ROW_TOP, COL_ROW_HOT, hk), 1.0f);
	{
		float old = PushAlpha(sv->offline ? 0.3f : 1.0f);   // (down: faded)
		Draw_FlagH(c.x + WP(9), c.y + c.h / 2, WP(12), sv->flag);
		PopAlpha(old);
	}
	if (sv->offline) {   // down: a red mark where the count goes
		UI_Fill(Rect(right_x - WP(10), c.y + c.h / 2 - WP(1), WP(10), WP(2)), COL_LOSS);
		right_x -= WP(16);
	}
	else {
		right_x -= ServerChip_Count(right_x, c.y, c.h, sv, need, px, true) + WP(8);
		if (sv->waiting) UI_Fill(Rect(c.x + WP(4), c.y + c.h - WP(2), (c.w - WP(8)) * Clamp01((float)sv->waiting / max(1, need)), WP(2)), sv->waiting >= need ? COL_WIN : COL_ACCENT);   // how close a game is there
	}
	UI_TextFit(nx, c.y + (c.h - UI_CapHeight(t)) / 2, t, right_x - nx, UI_Upper(sv->city));
	if (UI_Hover() == tip)   // its city, and how it stands
		UI_Tooltip(va("%s  -  %s", UI_Upper(sv->city), sv->offline ? "DOWN" : sv->waiting ? va("%d OF %d SEARCHING%s", sv->waiting, need, sv->on ? "" : "  -  NOT PICKED") : sv->on ? "NOBODY SEARCHING YET" : "NOT PICKED"));
	if (id) UI_Region(id, c);
	else UI_Backdrop(tip, c);   // (locked, or down: not to press, still named on hover)
}

// `bar`: all along the foot, edge to edge; `x0`, `x1`: the page's content,
// what's in it kept to them.
void PlayDock_Draw(qwl_rect_t bar, float x0, float x1, float e)
{
	match_continent_t cs[PL_CONTINENTS];
	match_server_t sv[QWL_REGIONS];
	int nc = Match_ServerContinents(cs, PL_CONTINENTS), n = Match_Servers(sv, QWL_REGIONS), i, need = 2 * qwl_modes[Play_Base()].team_size;
	qbool locked = Match_QueueState() != Q_IDLE;
	qwl_rect_t left = Rect(x0, bar.y, WP(PL_DOCK_REGION), bar.h), mid = Rect(left.x + left.w, bar.y, x1 - left.x - left.w, bar.h);
	float old = PushAlpha(e), x, cw = 0;

	UI_Fill(bar, COL_ROW);
	UI_Fill(Rect(bar.x, bar.y, bar.w, 1), COL_BOX_RIM);   // its top edge, crisp on the ground
	UI_Fill(Rect(mid.x, bar.y + WP(PL_DOCK_PAD), 1, bar.h - 2 * WP(PL_DOCK_PAD)), COL_BOX_RIM);

	// the regions
	for (i = 0, x = left.x; i < nc; i++) {
		qbool on = !strcmp(cs[i].id, Match_ServerContinent());
		qwl_text_t t = THead(WP(14), on ? COL_WHITE : !cs[i].available ? COL_FG_FAINT : UI_HoverK(HIT_SV_CONT0 + i) > 0.5f ? COL_FG : COL_FG_DIM);
		const char *name = cs[i].name;
		float w = UI_TextWidth(t, name), ty = bar.y + (bar.h - UI_CapHeight(t)) / 2, extra = cs[i].waiting && !on ? WP(18) : 0;
		t.track = 0.04f;
		UI_TextAt(x, ty, t, name);
		if (cs[i].waiting && !on) UI_TextAt(x + w + WP(5), ty, THead(WP(13), COL_WIN), va("%d", cs[i].waiting));
		if (on) UI_Fill(Rect(x, ty + UI_CapHeight(t) + WP(5), w, WP(2)), COL_ACCENT);
		if (cs[i].available && !on && !locked) UI_Region(HIT_SV_CONT0 + i, Rect(x - WP(6), bar.y, w + extra + WP(12), bar.h));
		strlcpy(pl_cont_drawn[i], cs[i].id, sizeof(pl_cont_drawn[0]));
		x += w + extra + WP(16);
	}

	// its servers, all of them in a row, the busiest first: each as wide as
	// its name needs, what's left shared out (to PL_SV_CHIP_MAX); too many to
	// fit, the names a size smaller till they do (never cut)
	{
		float room = mid.w - 2 * WP(PL_DOCK_PAD) - (n - 1) * WP(6), px = WP(12), need_w = 0, share;
		for (; px >= WP(9); px -= WP(0.5f)) {
			for (need_w = 0, i = 0; i < n; i++) need_w += ServerChip_Width(&sv[i], need, px);
			if (need_w <= room) break;
		}
		px = max(px, WP(9));
		share = n ? max(0, room - need_w) / n : 0;
		for (i = 0, x = mid.x + WP(PL_DOCK_PAD); i < n; i++, x += cw + WP(6)) {
			cw = ServerChip_Width(&sv[i], need, px) + share;
			cw = min(WP(PL_SV_CHIP_MAX), cw);
			strlcpy(pl_sv_drawn[i], sv[i].id, sizeof(pl_sv_drawn[0]));
			Draw_ServerChip(Rect(x, bar.y + WP(PL_DOCK_PAD), cw, WP(PL_SV_CHIP_H)), &sv[i], need, sv[i].offline || locked ? 0 : HIT_SV_ROW0 + i, HIT_SV_ROW0 + i, px);
		}
	}
	if (!n && Match_ServersFailed()) UI_TextBox(mid, TLabel(WP(10), COL_LOSS), HA_CENTER, VA_MIDDLE, "COULDN'T GET THE SERVER LIST  -  TRYING AGAIN SHORTLY");
	else if (!n) UI_TextBox(mid, TLabel(WP(10), COL_FG_FAINT), HA_CENTER, VA_MIDDLE, Match_ServersKnown() ? "NO SERVERS IN THIS REGION RIGHT NOW" : "FINDING THE SERVERS...");
	PopAlpha(old);
}

// A continent picked, a server taken in or out.
qbool PlayDock_Click(int id)
{
	if (id >= HIT_SV_CONT0 && id <= HIT_SV_CONT_LAST) Match_PickContinent(pl_cont_drawn[id - HIT_SV_CONT0]);
	else if (id >= HIT_SV_ROW0 && id <= HIT_SV_ROW_LAST) Match_ToggleServer(pl_sv_drawn[id - HIT_SV_ROW0]);
	else return false;
	UI_Sound(QWL_SND_TICK);
	return true;
}

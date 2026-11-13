/*
QWLeague screen — PLAY: where you're matched, the bar along the foot, as
the website has it (its Play line and its settings' matchmaking: a
continent and a max ping; no servers, the matchmaker picks the one). Where
you're matched is the whole search's, not a mode's, so it's the page's own,
fixed under everything. Its left the world's continents, yours lit (the
others say who's searching the picked mode there): pick one and it's your
home. Its right your max ping, a slider (set as it's let go). Between them
what the cap means, or how measuring your ping is going. Searching, it
shows but can't change.
(The rest of PLAY: qwl_page_play.c, qwl_page_play.h.)
*/

#include "qwl_page_play.h"

#define PL_DOCK_REGION 320       // the continents the bar's left this wide...
#define PL_CAP_W       420       // ...the max ping its right: this wide all told, its slider this wide, this thick
#define PL_CAP_TRACK   220
#define PL_CAP_TRACK_H 6
#define PL_CAP_MIN     10        // the slider's range (ms): the website's (the API takes up to QWL_PING_CAP_MAX)
#define PL_CAP_MAX     150
TRANSIENT static char pl_cont_drawn[PL_CONTINENTS][8];   // the continents as drawn (a click takes that, not a list re-sorted since)
TRANSIENT static qwl_rect_t pl_cap_track;                // the slider as drawn (the drag reads it)...
TRANSIENT static int pl_cap_drag;                        // ...the cap it's being dragged to (0: not dragged)

// The continents, from x along the bar's left (none known yet: why).
static void PlayDock_Continents(qwl_rect_t bar, float x, qbool locked)
{
	match_continent_t cs[PL_CONTINENTS];
	int nc = Match_ServerContinents(cs, PL_CONTINENTS), i;
	if (!nc) {
		qwl_text_t t = TLabel(WP(10), Match_ServersFailed() ? COL_LOSS : COL_FG_FAINT);
		UI_TextBox(Rect(x, bar.y, WP(PL_DOCK_REGION), bar.h), t, HA_LEFT, VA_MIDDLE,
		           Match_ServersFailed() ? "COULDN'T GET THE SERVERS" : "FINDING THE SERVERS...");
		return;
	}
	for (i = 0; i < nc; i++) {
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
}

// Between them, in mid: what the cap means (the website's words); while your
// ping's being measured, that and how far; failed, that (why on hover).
static void PlayDock_Note(qwl_rect_t mid)
{
	const char *err = Match_PingError();
	float k, x = mid.x + WP(PL_DOCK_PAD), w = mid.w - 2 * WP(PL_DOCK_PAD);
	qwl_text_t lt = TLabel(WP(10), COL_ACCENT_HOT), bt = TBody(WP(12), COL_FG_DIM);
	lt.track = 0.2f;
	if (Match_Pinging(&k)) {
		float y = mid.y + (mid.h - UI_CapHeight(lt)) / 2;
		UI_TextAt(x, y, lt, "MEASURING YOUR PING...");
		UI_Fill(Rect(x, y + UI_CapHeight(lt) + WP(5), UI_TextWidth(lt, "MEASURING YOUR PING...") * k, WP(2)), COL_ACCENT);   // how far
		return;
	}
	if (err[0]) {
		qwl_rect_t r = Rect(x, mid.y, w, mid.h);
		lt.color = COL_LOSS;
		UI_TextBox(r, lt, HA_LEFT, VA_MIDDLE, "COULDN'T MEASURE YOUR PING  -  YOU CAN'T QUEUE TILL IT WORKS");
		if (UI_Hover() == HIT_SV_CAP_INFO) UI_Tooltip(UI_Upper(err));
		UI_Backdrop(HIT_SV_CAP_INFO, r);
		return;
	}
	UI_TextFit(x, mid.y + (mid.h - UI_CapHeight(bt)) / 2, bt, w, "You're only matched on servers you ping at or below your max. Higher finds matches faster.");
}

// Your max ping in r (from its right): MAX PING, the slider, the figure
// (dragged: where it's going; searching: shown, not to move).
static void PlayDock_Cap(qwl_rect_t r, qbool locked)
{
	qwl_text_t lt = TLabel(WP(10), COL_FG_DIM), vt = THead(WP(16), COL_WHITE), ut = THead(WP(11), COL_FG_2);
	int cap = pl_cap_drag ? pl_cap_drag : Match_PingCap();
	const char *num = va("%d", cap);
	float cy = r.y + r.h / 2, vw = UI_TextWidth(vt, "150") + UI_TextWidth(ut, "MS") + WP(4), x1 = r.x + r.w, vx = x1 - vw;
	float u = (float)(min(cap, PL_CAP_MAX) - PL_CAP_MIN) / (PL_CAP_MAX - PL_CAP_MIN);
	qwl_rect_t tr = Rect(vx - WP(14) - WP(PL_CAP_TRACK), cy - WP(PL_CAP_TRACK_H) / 2, WP(PL_CAP_TRACK), WP(PL_CAP_TRACK_H));
	lt.track = 0.25f;
	UI_TextAt(vx, cy - UI_CapHeight(vt) / 2, vt, num);
	UI_TextAt(vx + UI_TextWidth(vt, num) + WP(4), cy + UI_CapHeight(vt) / 2 - UI_CapHeight(ut), ut, "MS");
	UI_SliderTrack(tr, u, !locked && (pl_cap_drag || UI_Hover() == HIT_SV_CAP), locked);
	UI_TextBox(Rect(r.x, r.y, tr.x - WP(14) - r.x, r.h), lt, HA_RIGHT, VA_MIDDLE, "MAX PING");
	pl_cap_track = tr;
	if (!locked) UI_Region(HIT_SV_CAP, Rect(tr.x - WP(10), r.y, tr.w + WP(20), r.h));
	else pl_cap_drag = 0;
}

// `bar`: all along the foot, edge to edge; `x0`, `x1`: the page's content,
// what's in it kept to them.
void PlayDock_Draw(qwl_rect_t bar, float x0, float x1, float e)
{
	qbool locked = Match_QueueState() != Q_IDLE;
	qwl_rect_t left = Rect(x0, bar.y, WP(PL_DOCK_REGION), bar.h), cap = Rect(x1 - WP(PL_CAP_W), bar.y, WP(PL_CAP_W), bar.h);
	qwl_rect_t mid = Rect(left.x + left.w, bar.y, cap.x - left.x - left.w, bar.h);
	float old = PushAlpha(e);

	UI_Fill(bar, COL_ROW);
	UI_Fill(Rect(bar.x, bar.y, bar.w, 1), COL_BOX_RIM);   // its top edge, crisp on the ground
	UI_Fill(Rect(mid.x, bar.y + WP(PL_DOCK_PAD), 1, bar.h - 2 * WP(PL_DOCK_PAD)), COL_BOX_RIM);
	PlayDock_Continents(bar, left.x, locked);
	PlayDock_Note(mid);
	PlayDock_Cap(cap, locked);
	PopAlpha(old);
}

// The cap the pointer's at on the slider.
static int PlayDock_CapAt(float mx)
{
	float u = pl_cap_track.w > 0 ? Clamp01((mx - pl_cap_track.x) / pl_cap_track.w) : 0;
	return PL_CAP_MIN + (int)(u * (PL_CAP_MAX - PL_CAP_MIN) + 0.5f);
}

void PlayDock_Mouse(const mouse_state_t *ms)
{
	if (ms->buttons[1] && (pl_cap_drag || UI_Hover() == HIT_SV_CAP)) pl_cap_drag = PlayDock_CapAt(qwl_ui.mx);
	if (ms->button_up == 1 && pl_cap_drag) {   // let go: set (one write, not one a pixel)
		Match_SetPingCap(pl_cap_drag);
		pl_cap_drag = 0;
		UI_Sound(QWL_SND_TICK);
	}
}

// A continent picked (the slider's press is the drag's: PlayDock_Mouse).
qbool PlayDock_Click(int id)
{
	if (id == HIT_SV_CAP) return true;
	if (id < HIT_SV_CONT0 || id > HIT_SV_CONT_LAST) return false;
	Match_PickContinent(pl_cont_drawn[id - HIT_SV_CONT0]);
	UI_Sound(QWL_SND_TICK);
	return true;
}

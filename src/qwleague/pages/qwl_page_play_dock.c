/*
QWLeague screen — PLAY: where you're matched, the bar along the foot, as
the website has it (its Play line and its settings' matchmaking: a
continent and a max ping; no servers here, the matchmaker picks the one). Where
you're matched is the whole search's, not a mode's, so it's the page's own,
fixed under everything. From its left: REGION, the world's continents as
chips, yours lit (the others' pills say who's searching the picked mode
there): pick one and it's your home; then MAX PING, a slider (set as it's
let go) and the figure; then, in what's left, what the cap means, that
it's too low for any server, or how measuring your ping is going; at its
right end, the way to your ping to each server (SET UP YOUR QUAKE's MATCHMAKING). Searching, it shows but can't change.
(The rest of PLAY: qwl_page_play.c, qwl_page_play.h.)
*/

#include "qwl_page_play.h"

#define PL_DOCK_LABEL  10        // a group's label (REGION, MAX PING) this size, this far before what it names
#define PL_LABEL_GAP   14
#define PL_GROUP_GAP   26        // the groups this far either side of the rule between them
#define PL_CHIP_H      30        // the continents' chips this tall, their names this size
#define PL_CHIP_PX     12
#define PL_PILL_H      15        // a continent's searching count: a pill this tall over its chip's top right corner
#define PL_CAP_TRACK   190       // the max ping's slider this wide, this thick
#define PL_CAP_TRACK_H 6
#define PL_CAP_MIN     QWL_PING_CAP_MIN   // the slider's range (ms): all the API takes, as the website's
#define PL_CAP_MAX     QWL_PING_CAP_MAX
#define PL_CAP_STEP    2         // ...in steps of this (both ends on a step)
TRANSIENT static char pl_cont_drawn[PL_CONTINENTS][8];   // the continents as drawn (a click takes that, not a list re-sorted since)
TRANSIENT static qwl_glide_t pl_cont_glide;              // the picked continent's wash
TRANSIENT static qwl_rect_t pl_cap_track;                // the slider as drawn (the drag reads it)...
TRANSIENT static int pl_cap_drag;                        // ...the cap it's being dragged to (0: not dragged)

// A group's label at x, on the bar's middle; where what it names starts.
static float PlayDock_Label(qwl_rect_t bar, float x, const char *label)
{
	qwl_text_t t = TLabel(WP(PL_DOCK_LABEL), COL_FG_DIM);
	t.track = 0.25f;
	UI_TextAt(x, bar.y + (bar.h - UI_CapHeight(t)) / 2, t, label);
	return x + UI_TextWidth(t, label) + WP(PL_LABEL_GAP);
}

// How many search the picked mode on the continent whose chip ends at right,
// a pill over its top right corner (y: the chips' top).
static void PlayDock_Waiting(float right, float y, int n)
{
	qwl_text_t t = THead(WP(10), COL_WHITE);
	const char *num = va("%d", n);
	float h = WP(PL_PILL_H), tw = UI_TextWidth(t, num), w = max(h, tw + WP(9));
	qwl_rect_t r = Rect(right - w * 0.6f, y - h * 0.4f, w, h);
	UI_Card(r, COL_WIN_DEEP);
	UI_TextBox(r, t, HA_CENTER, VA_MIDDLE, num);
}

// REGION and the continents as chips from x (none known yet: why); where the
// group ends.
static float PlayDock_Continents(qwl_rect_t bar, float x, qbool locked, float dt)
{
	match_continent_t cs[PL_CONTINENTS];
	const char *names[PL_CONTINENTS];
	int nc = Match_ServerContinents(cs, PL_CONTINENTS), i, sel = -1;
	unsigned inert = 0;
	float h = WP(PL_CHIP_H), y = bar.y + (bar.h - h) / 2, w;
	x = PlayDock_Label(bar, x, "REGION");
	if (!nc) {
		qwl_text_t t = TLabel(WP(10), Match_ServersFailed() ? COL_LOSS : COL_FG_FAINT);
		const char *why = Match_ServersFailed() ? "COULDN'T GET THE SERVERS" : "FINDING THE SERVERS...";
		UI_TextBox(Rect(x, bar.y, 0, bar.h), t, HA_LEFT, VA_MIDDLE, why);
		return x + UI_TextWidth(t, why);
	}
	for (i = 0; i < nc; i++) {
		names[i] = cs[i].name;
		if (!strcmp(cs[i].id, Match_ServerContinent())) sel = i;
		else if (!cs[i].available || locked) inert |= 1u << i;
		strlcpy(pl_cont_drawn[i], cs[i].id, sizeof(pl_cont_drawn[0]));
	}
	w = UI_Chips(x, y, h, WP(PL_CHIP_PX), names, nc, sel, HIT_SV_CONT0, inert, &pl_cont_glide, dt);
	for (i = 0; i < nc; i++) {   // (chip i ends where a row of the first i + 1 does)
		if (i != sel && cs[i].waiting > 0) PlayDock_Waiting(x + UI_ChipsWidth(h, WP(PL_CHIP_PX), names, i + 1), y, cs[i].waiting);
	}
	return x + w;
}

// At the bar's right end (x1), the way to your ping to each server; where it starts.
static float PlayDock_Servers(qwl_rect_t bar, float x1)
{
	static const char label[] = "YOUR PING TO EACH SERVER";
	qwl_text_t t = TLabel(WP(10), UI_Hover() == HIT_SV_SERVERS ? COL_WHITE : COL_FG_2);
	float w;
	t.track = 0.15f;
	w = UI_TextWidth(t, label);
	UI_TextAt(x1 - w, bar.y + (bar.h - UI_CapHeight(t)) / 2, t, label);
	UI_Region(HIT_SV_SERVERS, Rect(x1 - w - WP(8), bar.y, w + WP(16), bar.h));
	return x1 - w;
}

// What the cap (dragged: where it's going) means, the website's words: too
// low for any server here, that and what'd do.
static void PlayDock_Means(qwl_rect_t bar, float x, float w)
{
	int cap = pl_cap_drag ? pl_cap_drag : Match_PingCap(), best = Match_BestPing();
	qwl_text_t t = TBody(WP(12), cap < best ? COL_GOLD : COL_FG_DIM);
	float lh = WP(17);
	const char *say = "You're only matched on servers you ping at or below your max. Higher finds matches faster.";
	if (cap < best) {
		say = va("Your lowest ping to a server here is %d ms, so you can't be matched at %d ms. %s your max ping to at least %d ms.",
		         best, cap, Match_QueueState() == Q_IDLE ? "Raise" : "Cancel your search and raise", best);
	}
	UI_Paragraph(x, bar.y + (bar.h - UI_ParagraphHeight(t, w, lh, say)) / 2 + (lh - UI_CapHeight(t)) / 2, t, w, lh, say);
}

// After the cap, in what's left (x to x1): what the cap means; while your ping's being measured, that and how far; failed, that
// (why on hover).
static void PlayDock_Note(qwl_rect_t bar, float x, float x1)
{
	const char *err = Match_PingError();
	float k, w = x1 - x;
	qwl_text_t lt = TLabel(WP(10), COL_ACCENT_HOT);
	lt.track = 0.2f;
	if (w <= 0) return;
	if (Match_Pinging(&k)) {
		static const char measuring[] = "MEASURING YOUR PING...";
		float y = bar.y + (bar.h - UI_CapHeight(lt)) / 2, tw = UI_TextWidth(lt, measuring);
		UI_TextFit(x, y, lt, w, measuring);
		UI_Fill(Rect(x, y + UI_CapHeight(lt) + WP(5), min(w, tw) * k, WP(2)), COL_ACCENT);   // how far
		return;
	}
	if (err[0]) {
		qwl_rect_t r = Rect(x, bar.y, w, bar.h);
		lt.color = COL_LOSS;
		UI_TextFit(x, bar.y + (bar.h - UI_CapHeight(lt)) / 2, lt, w, "COULDN'T MEASURE YOUR PING  -  YOU CAN'T QUEUE TILL IT WORKS");
		if (UI_Hover() == HIT_SV_CAP_INFO) UI_Tooltip(UI_Upper(err));
		UI_Backdrop(HIT_SV_CAP_INFO, r);
		return;
	}
	PlayDock_Means(bar, x, w);
}

// MAX PING, its slider and the figure from x (dragged: where it's going;
// searching: shown, not to move); where the group ends (the figure's room
// kept whatever it says, so nothing after it moves).
static float PlayDock_Cap(qwl_rect_t bar, float x, qbool locked)
{
	qwl_text_t vt = THead(WP(16), COL_WHITE), ut = THead(WP(11), COL_FG_2);
	int cap = pl_cap_drag ? pl_cap_drag : Match_PingCap();
	const char *num = va("%d", cap);
	float cy = bar.y + bar.h / 2, u = (float)(min(cap, PL_CAP_MAX) - PL_CAP_MIN) / (PL_CAP_MAX - PL_CAP_MIN);
	float vw = UI_TextWidth(vt, "250") + WP(4) + UI_TextWidth(ut, "MS");
	qwl_rect_t tr;
	x = PlayDock_Label(bar, x, "MAX PING");
	tr = Rect(x, cy - WP(PL_CAP_TRACK_H) / 2, WP(PL_CAP_TRACK), WP(PL_CAP_TRACK_H));
	UI_SliderTrack(tr, u, !locked && (pl_cap_drag || UI_Hover() == HIT_SV_CAP), locked);
	pl_cap_track = tr;
	if (!locked) UI_Region(HIT_SV_CAP, Rect(tr.x - WP(10), bar.y, tr.w + WP(20), bar.h));
	else pl_cap_drag = 0;
	x = tr.x + tr.w + WP(PL_LABEL_GAP);
	UI_TextAt(x, cy - UI_CapHeight(vt) / 2, vt, num);
	UI_TextAt(x + UI_TextWidth(vt, num) + WP(4), cy + UI_CapHeight(vt) / 2 - UI_CapHeight(ut), ut, "MS");
	return x + vw;
}

// A rule between two groups, at x.
static void PlayDock_Rule(qwl_rect_t bar, float x)
{
	UI_Fill(Rect(x, bar.y + WP(PL_DOCK_PAD), 1, bar.h - 2 * WP(PL_DOCK_PAD)), COL_BOX_RIM);
}

// `bar`: all along the foot, edge to edge; `x0`, `x1`: the page's content,
// what's in it kept to them.
void PlayDock_Draw(qwl_rect_t bar, float x0, float x1, float e, float dt)
{
	qbool locked = Match_QueueState() != Q_IDLE;
	float x, old = PushAlpha(e);

	UI_Fill(bar, COL_ROW);
	UI_Fill(Rect(bar.x, bar.y, bar.w, 1), COL_BOX_RIM);   // its top edge, crisp on the ground
	x = PlayDock_Continents(bar, x0, locked, dt) + WP(PL_GROUP_GAP);
	PlayDock_Rule(bar, x);
	x = PlayDock_Cap(bar, x + WP(PL_GROUP_GAP), locked) + WP(PL_GROUP_GAP);
	PlayDock_Rule(bar, x);
	PlayDock_Note(bar, x + WP(PL_GROUP_GAP), PlayDock_Servers(bar, x1) - WP(PL_GROUP_GAP));
	PopAlpha(old);
}

// The cap the pointer's at on the slider, to the nearest step.
static int PlayDock_CapAt(float mx)
{
	float u = pl_cap_track.w > 0 ? Clamp01((mx - pl_cap_track.x) / pl_cap_track.w) : 0;
	return PL_CAP_MIN + PL_CAP_STEP * (int)(u * (PL_CAP_MAX - PL_CAP_MIN) / PL_CAP_STEP + 0.5f);
}

void PlayDock_Mouse(const mouse_state_t *ms)
{
	if (ms->buttons[1] && (pl_cap_drag || UI_Hover() == HIT_SV_CAP)) pl_cap_drag = PlayDock_CapAt(qwl_ui.mx);
	if (ms->button_up == 1 && pl_cap_drag) {   // let go: set (one write, not one a pixel)
		Match_SetPingCap(pl_cap_drag);
		pl_cap_drag = 0;
		Sound_Play(QWL_SND_TICK);
	}
}

// A continent picked, the way to the servers (the slider's press is the drag's: PlayDock_Mouse).
qbool PlayDock_Click(int id)
{
	if (id == HIT_SV_CAP) return true;
	if (id == HIT_SV_SERVERS) { Page_Open(TAB_SETUP, SETUP_AT_MATCHMAKING); return true; }
	if (id < HIT_SV_CONT0 || id > HIT_SV_CONT_LAST) return false;
	Match_PickContinent(pl_cont_drawn[id - HIT_SV_CONT0]);
	Sound_Play(QWL_SND_TICK);
	return true;
}

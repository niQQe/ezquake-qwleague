/*
QWLeague match — 1. the ready check: a match found, the ready modal over
whatever page is up, until everyone's in (then ENTERING LOBBY, and the lobby).
*/

#include "qwl_match_internal.h"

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
// along the band's foot. Under it a darker strip with READY, white and plain
// (ENTER too), DECLINE beside it (a click only: no key, one typed for a chat
// mustn't decline; an arranged match's LEAVE LOBBY). Readied: YOU'RE READY,
// waiting for the rest, BACK TO GAME beside it (MINIMIZE in none; ESC too):
// the modal down, up again once everyone's in.
// Everyone in: the menu behind it gives way to the match's backdrop (the
// series over's summary's: its gradient, the QWL mark), what's in it goes,
// the band slims, and ENTERING LOBBY with the spinner beside it slides in
// from the left; then it goes.
#define RM_GROUND_T   0.40f      // everyone in: the match's backdrop coming in under it over this (Draw_MatchBackdrop: the lobby's)
#define RM_DIM        0.95f      // the page under it darkened this much (near black: the band stands out)...
#define RM_DIM_T      0.45f      // ...over this
#define RM_BTN_AT     0.32f      // the band opening (MODAL_*): the button last in
#define RM_BTN_SLIDE  8
#define RM_ART_AT     0.35f      // the mode's art sets off this long after it opens
#define RM_BAND_H     400
#define RM_CARD_W     320
#define RM_CLOCK_W    230
#define RM_CARD_H     190
#define RM_TITLE_Y    24         // in it: the queue's name, MATCH FOUND this far under it...
#define RM_CARDS_GAP  34         // ...the cards this far under that
#define RM_DOTS       40         // the clock's ring: dots round it...
#define RM_DOTS_R     64         // ...this far out
#define RM_LAST       5          // the last seconds: red, ticking harder
#define RM_OUT_T      0.15f      // everyone in: what's in it goes over this...
#define RM_SLIM_AT    0.10f      // ...the band slimming from this...
#define RM_SLIM_T     0.28f      // ...over this, to MODAL_SLIM_H (the strip to MODAL_SLIM_STRIP)...
#define RM_MSG_AT     0.30f      // ...and ENTERING LOBBY coming in from this, over...
#define RM_MSG_T      0.30f
#define RM_MSG_SLIDE  40         // ...from this far left
#define RM_FADE_T     0.30f      // in the lobby: it all fading out over this, the lobby coming in after (LOBBY_BAND_AT)
#define RM_POP        0.35f      // a slot readying up pops over this
#define RM_UP_AGAIN   10.0f      // up again mid-way: as if this long open (its opening's played out)
// a match found: ENTER readies once READY's in (one meant for a chat line doesn't)
#define RM_KEYS_AT    (MATCH_FOUND_HOLD + RM_BTN_AT + MODAL_IN_T)
#define RM_STALL_Y    22         // the way in stalled: why, this far under the strip
#define RM_OVERLAP_PX 15         // ...in its place, an official game of yours near (Draw_RmOverlap): this big
#define RM_SIDE_GAP   20         // DECLINE (an arranged match's LEAVE LOBBY): this far right of READY...
#define RM_SIDE_W     170        // ...this big
#define RM_SIDE_H     38
#define RM_VERSUS_PX  36         // ...and its sides over the cards in place of MATCH FOUND, this big (two names: longer)

static struct {
	float k;             // how far in (out as it goes)
	double last;         // drawn then (UI_Now)
	double opened;       // when it opened
	double entering;     // when everyone was in (0: not yet)
	qbool open;
	qwl_qstate_t shown;  // what's in it: the state while it's up, kept as it goes
	int for_id;          // the match it opened for (another found: it opens afresh)
	double ready_at[QWL_MM_PLAYERS];   // when each slot readied up (0: not yet)
} rmod;   // (kept over a reload: its entrance isn't played again, nor its sound)

// Up once a match found has had its moment (MATCH_FOUND_HOLD: PLAY lit
// green), till the lobby's done.
// Stepped out of (Match_StepAway), down till the box's RETURN, or everyone's in.
static qbool ReadyModal_Up(qwl_qstate_t s)
{
	return (s == Q_FOUND && Match_FoundAge() >= MATCH_FOUND_HOLD) || ((s == Q_READY || s == Q_CONNECTING || s == Q_LOBBY) && !Match_SteppedAway());
}

// A card on the band, its middle at (cx, y), w wide.
static qwl_rect_t Rm_Card(float cx, float y, float w)
{
	qwl_rect_t r = Rect(cx - w / 2, y, w, RM_CARD_H);
	UI_Card(r, COL_MODAL_CARD);   // sunk into the band
	return r;
}

// A player's slot: a round portrait (`avatar`, yours; NULL the others,
// anonymous) in a thick ring, quiet grey until they ready up, then the mode's
// colour with a tick, popping as it happens (bigger, a round flash).
#define RM_RING 0.06f   // the ring's width, of the slot (avatar-ring-thick's)
static void Draw_RmSlot(qwl_rect_t r, int slot, const char *avatar, qbool ready, color_t c)
{
	double now = UI_Now();
	float pop, sc;
	qwl_rect_t face;
	if (ready && !rmod.ready_at[slot]) rmod.ready_at[slot] = now;
	pop = ready ? 1 - Clamp01((float)(now - rmod.ready_at[slot]) / RM_POP) : 0;
	sc = 1 + 0.18f * pop * pop;
	r = RCentered(r, r.w * sc, r.h * sc);
	face = RInset(r, r.w * RM_RING * 0.8f);   // the portrait inside the ring, a hair under it
	if (avatar) UI_Avatar(face, avatar, 1.0f);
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
	qwl_me_t me = QWL_API_Me();
	int ready, total = Match_FoundPlayers(&ready), side, i, others;
	qbool you_ready = Match_QueueState() != Q_FOUND;
	qwl_text_t l = TLabel(10, COL_FG_DIM), n = THead(18, COL_WHITE);
	float sz, gap, mid = r.y + r.h / 2 - 2;
	total = min(total, QWL_MM_PLAYERS);
	side = total / 2;
	others = ready - you_ready;   // the others ready, in order after you
	sz = side <= 1 ? 66 : side == 2 ? 50 : 38;
	gap = side <= 1 ? 52 : 10;
	l.track = 0.3f;
	UI_TextBox(Rect(r.x, r.y + 20, r.w, 0), l, HA_CENTER, VA_TOP, "PLAYERS READY");
	for (i = 0; i < total; i++) {
		int row = side <= 1 ? 0 : i / side, col = side <= 1 ? i : i % side, per = side <= 1 ? total : side;
		float rw = per * sz + (per - 1) * gap, y = side <= 1 ? mid - sz / 2 : mid - sz - 4 + row * (sz + 8);
		qbool on = i == 0 ? you_ready : i <= others;
		Draw_RmSlot(Rect(r.x + (r.w - rw) / 2 + col * (sz + gap), y, sz, sz), i, i == 0 ? me.avatar_id : NULL, on, c);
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
	float cx = r.x + r.w / 2, cy = r.y + r.h / 2 - 10, left = Match_ReadyLeft(), frac = Clamp01(left / Match_ReadyWindow());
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
	Match_DrawFoundArt(r, Rect(r.x + r.w * 0.25f, r.y, r.w * 0.75f, r.h), t - RM_ART_AT);
	UI_PicRoundedTintAt(r, Rect(r.x, r.y + r.h - 62, r.w, 62), "solid-white", COL_MODAL_CARD, QWL_RADIUS_SOFT, 0.88f);   // a flat scrim under the words
	UI_TextFit(r.x + 18, r.y + r.h - 42, n, r.w - 36, Match_QueueName(0));   // (a tournament's name: cut to the card)
	UI_TextAt(r.x + 18, r.y + r.h - 20, sub, Match_FoundSub());
	UI_TextAt(r.x + 18, r.y + 18, THead(30, COL_WHITE), Match_FoundGlyph());
}

// The strip's button: READY (white, plain, growing a little under the pointer);
// readied, YOU'RE READY, quiet. Beside it, till you're ready, DECLINE (the
// web's: the match off, your search with it; a click only); ready, BACK TO
// GAME (MINIMIZE in none) in its place. An arranged match's LEAVE LOBBY is
// there throughout, the way back to the game on the other side.
static void Draw_RmButton(qwl_rect_t strip, qwl_qstate_t s, float in)
{
	qwl_rect_t b = ROffset(RCentered(strip, 260, 52), -RM_BTN_SLIDE * (1 - in), 0);   // in from a little to the left
	qwl_rect_t side = Rect(b.x + b.w + RM_SIDE_GAP, b.y + (b.h - RM_SIDE_H) / 2, RM_SIDE_W, RM_SIDE_H);
	qwl_rect_t away = Match_Arranged() ? Rect(b.x - RM_SIDE_GAP - RM_SIDE_W, side.y, RM_SIDE_W, RM_SIDE_H) : side;
	float old;
	if (in <= 0) return;
	old = PushAlpha(in);
	if (Match_Arranged()) UI_Button(HIT_RM_LEAVE, side, BTN_DANGER, "LEAVE LOBBY", 0);   // its lobby: left (and come back to) any time
	else if (s == Q_FOUND) UI_Button(HIT_DECLINE, side, BTN_MUTED, "DECLINE", 0);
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
		UI_Button(HIT_RM_AWAY, away, BTN_MUTED, cls.state >= ca_active ? "BACK TO GAME" : "MINIMIZE", 0);
	}
	PopAlpha(old);
}

// An official game of yours near (Overlap_Line): said in its place under the
// strip, in with the button. A tournament's own match isn't told of itself.
static void Draw_RmOverlap(float y, float in)
{
	qwl_text_t t = TBody(RM_OVERLAP_PX, COL_GOLD);
	char say[256];
	float o;
	if (in <= 0 || Match_Arranged() || !Overlap_Line(say, sizeof(say))) return;
	o = PushAlpha(in);
	UI_TextBox(Rect(0, y, CW, 0), t, HA_CENTER, VA_MIDDLE, say);
	PopAlpha(o);
}

void Ready_StepAway(void)
{
	if (!Match_StepAway()) return;
	if (cls.state >= ca_active) rmod.k = 0;   // (the screen's gone for the game: it isn't to fade out as the menu's next opened)
	Sound_Play(QWL_SND_BACK);
}

// Keys while it's up: ENTER readies you (in the lobby, its server not
// joined and given up on: tries again), ESC steps out of it where it can be
// (Match_StepAway); the rest are its (the page under it takes none). Clicks go
// on to its regions.
qbool Ready_Key(int key)
{
	qwl_qstate_t s = Match_QueueState();
	if (Arranged_Key(key)) return true;   // (an arranged match's dialog up, wherever: it has them)
	if (Room_ControlsKey(key)) return true;   // (BACK TO LOBBY's question, the same)
	if (s == Q_FOUND && Match_FoundAge() < RM_KEYS_AT)   // just found: its keys held back till READY's in
		return key == K_ENTER || key == KP_ENTER || key == K_SPACE;
	if (!ReadyModal_Up(s) || key == K_MOUSE1 || key == K_MOUSE2) return false;
	if ((key == K_ENTER || key == KP_ENTER) && (s == Q_FOUND || (s == Q_LOBBY && Match_JoinError()[0]))) Match_QueueAct();
	if (key == K_ESCAPE && s == Q_LOBBY && !Match_Session()) Match_MockIdle();   // the mock's lobby: out of it (a real one runs its course...)
	else if (key == K_ESCAPE) Ready_StepAway();   // (...unless it's stalled)
	return true;
}

// The hand-over to the lobby: the band as it was (slimmed, ENTERING LOBBY on
// it, the strip under it) fading out over the lobby's ground; the lobby coming in once it's gone
// (LOBBY_BAND_AT). cy: the band's middle.
static void Draw_RmHandover(float cy)
{
	float lt = Match_StateAge(), fade = 1 - EaseOutCubic(Clamp01(lt / RM_FADE_T));
	Lobby_Draw(lt);
	if (fade > 0) {
		float o = PushAlpha(fade);
		qwl_rect_t b, strip;
		Match_ModalBand(cy + MODAL_SLIM_STRIP / 2, MODAL_SLIM_H + MODAL_SLIM_STRIP, MODAL_SLIM_STRIP, &b, &strip);
		Draw_Entering(b, "ENTERING LOBBY", 0);
		PopAlpha(o);
	}
}

// Where it stands, as the state moves: opened on a match found, no one ready
// yet (the web's ready-check sound); up again mid-way (a restart, a reload),
// as it stood; everyone in, from when; gone with the lobby (into the game,
// or the mock's let go); easing in and out.
static void ReadyModal_Track(qwl_qstate_t s, double now)
{
	if (rmod.open && rmod.for_id != Match_Id() && s == Q_FOUND) rmod.open = false;   // another match found straight after: afresh
	if (ReadyModal_Up(s) && !rmod.open) {
		qbool fresh = s == Q_FOUND;
		rmod.for_id = Match_Id();
		rmod.opened = fresh ? now : now - RM_UP_AGAIN;
		rmod.entering = !fresh && (s == Q_CONNECTING || s == Q_LOBBY) ? now - RM_UP_AGAIN : 0;
		rmod.k = fresh ? rmod.k : 1;
		memset(rmod.ready_at, 0, sizeof(rmod.ready_at));
		if (fresh) Sound_Play(QWL_SND_READY);
	}
	if ((s == Q_CONNECTING || s == Q_LOBBY) && !rmod.entering) rmod.entering = now;
	if (!ReadyModal_Up(s) && rmod.entering) rmod.k = 0;   // the lobby left: it went with it
	rmod.open = ReadyModal_Up(s);
	if (rmod.open) rmod.shown = s;
	rmod.k = UI_Ease(rmod.k, rmod.open ? 1.0f : 0.0f, (float)bound(0, now - rmod.last, 0.1), rmod.open ? 30.0f : 9.0f);
	rmod.last = now;
}

// What's on the band, `in` of the way in (t seconds open): the queue in its
// mode's colour c (an arranged match's: its tournament) over MATCH FOUND (its sides), the three cards under them — as a block
// on the band's middle cy, shown only inside it as it grows (or slims).
static void Draw_RmBand(qwl_rect_t band, float cy, float t, float in, qwl_qstate_t shown, color_t c)
{
	const char *what = Arranged_Versus()[0] ? Arranged_Versus() : "MATCH FOUND";   // (an arranged match's: its sides)
	qwl_text_t k = TLabel(12, c), title = THead(Arranged_Versus()[0] ? RM_VERSUS_PX : 48, COL_WHITE);
	float o = PushAlpha(in), dx = -QWL_ENTER_SLIDE * (1 - ArriveIn(t, MODAL_IN_AT, MODAL_IN_T)), x0 = CW / 2 + dx;
	float top = cy - (RM_TITLE_Y + UI_CapHeight(title) + RM_CARDS_GAP + RM_CARD_H) / 2, y;
	k.track = 0.35f; title.track = 0.02f;
	UI_ClipBegin(band);
	UI_TextBox(Rect(dx, top, CW, 0), k, HA_CENTER, VA_TOP, Match_QueueName(0));
	UI_TextBox(Rect(dx, top + RM_TITLE_Y, CW, 0), title, HA_CENTER, VA_TOP, what);
	y = top + RM_TITLE_Y + UI_CapHeight(title) + RM_CARDS_GAP;
	Draw_RmMode(Rm_Card(x0 - RM_CLOCK_W / 2 - 14 - RM_CARD_W / 2, y, RM_CARD_W), t);
	Draw_RmClock(Rm_Card(x0, y, RM_CLOCK_W), shown, c);
	Draw_RmPlayers(Rm_Card(x0 + RM_CLOCK_W / 2 + 14 + RM_CARD_W / 2, y, RM_CARD_W), c);
	UI_ClipEnd();
	PopAlpha(o);
}

void Ready_Draw(void)
{
	qwl_qstate_t s = Match_QueueState(), shown;
	double now = UI_Now();
	float t, ec, dim, grow, in, btn, out, slim, h, strip_h, old, cy = CH / 2;   // the band's middle: the screen's (the strip hangs under it)
	qwl_rect_t band, strip;
	color_t c = Match_QueueColor(0);

	ReadyModal_Track(s, now);
	if (rmod.k < 0.01f) return;
	t = (float)(now - rmod.opened);
	ec = rmod.entering ? (float)(now - rmod.entering) : -1;   // since everyone was in
	shown = rmod.entering ? Q_READY : rmod.shown;   // what's in it (going: as it was)
	dim = RM_DIM * EaseOutCubic(Clamp01(t / RM_DIM_T));
	grow = EaseOutCubic(Clamp01(t / MODAL_GROW_T));
	out = ec >= 0 ? 1 - Clamp01(ec / RM_OUT_T) : 1;
	slim = ec >= 0 ? EaseInOutCubic(Clamp01((ec - RM_SLIM_AT) / RM_SLIM_T)) : 0;
	in = ArriveIn(t, MODAL_IN_AT, MODAL_IN_T) * out;
	btn = ArriveIn(t, RM_BTN_AT, MODAL_IN_T) * out;
	old = PushAlpha(rmod.k);

	UI_Backdrop(HIT_MODAL_BACK, Rect(0, 0, CW, CH));   // nothing under it takes a click
	UI_Fill(Rect(0, 0, CW, CH), QWL_RGB(QWL_HEX_BG, (int)(255 * dim)));
	if (ec >= 0) Draw_MatchBackdrop(EaseOutCubic(Clamp01(ec / RM_GROUND_T)));   // everyone in: the match's backdrop, the menu gone
	if (s == Q_LOBBY) {
		Draw_RmHandover(cy);
		PopAlpha(old);
		return;
	}
	// the band and the strip under it as one, growing from the band's middle; everyone
	// in, the band slimming, the strip under it thinning to a sliver
	strip_h = MODAL_STRIP_H * grow;
	strip_h += (MODAL_SLIM_STRIP - strip_h) * slim;
	h = RM_BAND_H * grow;
	h += (MODAL_SLIM_H - h) * slim;
	h += strip_h;
	if (h < 1) { PopAlpha(old); return; }
	Match_ModalBand(cy + strip_h / 2, h, strip_h, &band, &strip);
	if (out > 0) {   // the time running out, from both ends to the middle, along the band's foot
		float left = Match_ReadyLeft() / Match_ReadyWindow(), w = CW * Clamp01(left);
		float o = PushAlpha(out);
		UI_Fill(Rect(CW / 2 - w / 2, band.y + band.h - 4, w, 4), c);
		PopAlpha(o);
	}
	if (in > 0) Draw_RmBand(band, cy, t, in, shown, c);
	if (strip.h > 0) Draw_RmButton(strip, shown, btn);
	if (ec >= 0) {   // everyone in: ENTERING LOBBY, the spinner beside it, sliding in from the left
		float e = EaseOutCubic(Clamp01((ec - RM_MSG_AT) / RM_MSG_T));
		if (e > 0) {
			float o = PushAlpha(e);
			Draw_Entering(band, "ENTERING LOBBY", -RM_MSG_SLIDE * (1 - e));
			PopAlpha(o);
		}
	}
	if (s == Q_READY && Match_Stalled()[0] && strip.h > 0) {   // waited out and still on: why, and ESC
		qwl_text_t wt = TLabel(11, COL_LOSS);
		wt.track = 0.3f;
		UI_TextBox(Rect(0, strip.y + strip.h + RM_STALL_Y, CW, 0), wt, HA_CENTER, VA_MIDDLE, Match_Stalled());
	}
	else if (strip.h > 0 && ec < 0) Draw_RmOverlap(strip.y + strip.h + RM_STALL_Y, btn);
	PopAlpha(old);
}

void Ready_Persist(qwl_persist_t *p)
{
	PERSIST(p, rmod);
}

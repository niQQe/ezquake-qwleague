/*
QWLeague screen — CLIPS: clip cards (the Clips page's, the profile's CLIPS
tab's) and the Clips page. Pressing a card plays its clip: the hand-off
while its demo's fetched is the screen's (qwl_handoff.c). Your own cards
carry RENAME, its dialog over the page.
*/

#include "qwl_menu.h"
#include "qwl_clip.h"

#define CLIP_HITS     24                    // clip cards on screen with regions
#define CLIP_SORTS    3                     // the sort's options (clips_sort_ids)
#define CLIP_RX_ADD   QWL_REACTIONS         // a card's reaction bar: a reaction's index, then its add button...
#define CLIP_RX_SLOTS (QWL_REACTIONS + 1)   // ...its regions, each card's

enum {
	HIT_CLIP0 = QWL_HITS_CLIPS, HIT_CLIP_LAST = HIT_CLIP0 + CLIP_HITS - 1,   // clip cards (play)
	HIT_CLIPOWN0, HIT_CLIPOWN_LAST = HIT_CLIPOWN0 + CLIP_HITS - 1,          // ... who cut it
	HIT_CLIPPOV0, HIT_CLIPPOV_LAST = HIT_CLIPPOV0 + CLIP_HITS - 1,          // ... whose eyes
	HIT_CLPLAY, HIT_CLSORT, HIT_CLSORT_LAST = HIT_CLSORT + CLIP_SORTS + 1,  // the sort's dropdown (box, each, outside)
	HIT_CLIPRX0, HIT_CLIPRX_LAST = HIT_CLIPRX0 + CLIP_HITS * CLIP_RX_SLOTS - 1,   // a card's reaction bar: slot * CLIP_RX_SLOTS + a reaction (CLIP_RX_ADD: its add button)
	HIT_RXPICK0, HIT_RXPICK_LAST = HIT_RXPICK0 + QWL_REACTIONS - 1,         // the picker's reactions
	HIT_RXOUT,                                                              // ...outside it: closes it
	HIT_CLEMPTY,                                                            // no clips for a mode: every mode's
	HIT_CLIPREN0, HIT_CLIPREN_LAST = HIT_CLIPREN0 + CLIP_HITS - 1,          // your own card's RENAME
	HIT_RENFIELD, HIT_RENOK, HIT_RENNO,                                     // ...its dialog: its field, RENAME, CANCEL (the shade's too)
	HIT_CLIPS_END
};
typedef char clip_hits_fit[HIT_CLIPS_END <= QWL_HITS_CLIPS + 1000 ? 1 : -1];   // the page's region ids stay in its own thousand

// The picker, open on one card's add button: which clip, where its button was.
TRANSIENT static int        rx_open;                  // the clip's id, 0 closed
TRANSIENT static qwl_rect_t rx_anchor;

TRANSIENT static qwl_clip_t clip_hit[CLIP_HITS];      // region slot -> the clip drawn there

// The rename dialog: its clip (0: closed), how far in; the title as typed;
// the renames' last refusal, as toasted.
#define REN_DLG_W WP(560)
#define REN_VIS   48   // the title's field: its visible width, in characters
TRANSIENT static struct { int clip_id; float k; double last; } ren;
TRANSIENT static CEditBox ren_title;
TRANSIENT static int      ren_error_gen = -1;


// "by OWNER · POV PLAYER · 1ON1 · map · date": the names are pressable.
static void Draw_ClipByline(float x, float y, float max_w, const qwl_clip_t *c, int slot, qbool show_owner, float px)
{
	qwl_text_t t = TBody(px, COL_FG_DIM), a = TBody(px, COL_ACCENT);
	float h = UI_CapHeight(t);
	char tail[96];
	qbool same = !strcasecmp(c->owner, c->perspective);
	UI_ClipBegin(Rect(x, y - WP(6), max_w, h + WP(12)));
	if (show_owner) {
		x += UI_TextAt(x, y, t, "by ");
		a.color = UI_Hover() == HIT_CLIPOWN0 + slot ? COL_ACCENT_HOT : COL_ACCENT;
		UI_Region(HIT_CLIPOWN0 + slot, Rect(x - WP(2), y - WP(5), UI_TextWidth(a, c->owner) + WP(4), h + WP(10)));
		x += UI_TextAt(x, y, a, c->owner);
	}
	if (!show_owner || !same) {
		x += UI_TextAt(x, y, t, show_owner ? "  -  POV " : "POV ");
		a.color = c->perspective_user[0] && UI_Hover() == HIT_CLIPPOV0 + slot ? COL_ACCENT_HOT : COL_ACCENT;
		if (c->perspective_user[0]) UI_Region(HIT_CLIPPOV0 + slot, Rect(x - WP(2), y - WP(5), UI_TextWidth(a, c->perspective) + WP(4), h + WP(10)));
		x += UI_TextAt(x, y, a, c->perspective);
	}
	snprintf(tail, sizeof(tail), "  -  %s  -  %s  -  %s", c->mode[0] ? ClipModeLabel(c->mode) : "?", c->map[0] ? c->map : "?", FmtDate(c->received_at, "%b %d, %Y"));
	UI_TextAt(x, y, t, tail);
	UI_ClipEnd();
}

// A card's reaction bar (the web's ClipReactions): a chip for each reaction
// somebody picked, its glyph and count, yours lit; then the add button (signed
// in), which opens the picker. From x along y, at most maxw wide.
static void Draw_ReactBar(float x, float y, float maxw, const qwl_clip_t *c, int slot)
{
	const float h = WP(26), g = WP(6);
	float x1 = x + maxw;
	int r;
	for (r = 0; r < QWL_REACTIONS; r++) {
		qwl_text_t t;
		const char *n;
		float w;
		int id = HIT_CLIPRX0 + slot * CLIP_RX_SLOTS + r;
		qbool mine = c->mine == r, hot = UI_Hover() == id;
		if (c->rx[r] <= 0) continue;
		t = TS(F_BODY, WP(11), 0, mine ? COL_ACCENT_HOT : hot ? COL_WHITE : COL_FG_2);
		n = va("%d", c->rx[r]);
		w = WP(8) + WP(16) + WP(5) + UI_TextWidth(t, n) + WP(9);
		if (x + w > x1 - h - g) break;   // no room: the add button keeps its place
		UI_NineSlice(Rect(x, y, w, h), h / 2, mine ? "rr-accent-dim" : hot ? "rr-surface-3" : "rr-surface-2", 1.0f);
		if (mine) UI_NineSlice(Rect(x, y, w, h), h / 2, "rim-accent", 0.6f);
		UI_Pic(Rect(x + WP(8), y + (h - WP(16)) / 2, WP(16), WP(16)), va("react/%s", qwl_reaction_ids[r]), 1.0f);
		UI_TextAt(x + WP(8) + WP(16) + WP(5), y + h / 2 - UI_CapHeight(t) / 2, t, n);
		if (QWL_API_SignedIn()) UI_Region(id, Rect(x, y, w, h));
		x += w + g;
	}
	if (QWL_API_SignedIn()) {   // add a reaction: the smile and a plus
		int id = HIT_CLIPRX0 + slot * CLIP_RX_SLOTS + CLIP_RX_ADD;
		qbool open = rx_open == c->id, hot = UI_Hover() == id || open;
		qwl_rect_t b = Rect(x, y, h + WP(14), h);
		UI_NineSlice(b, h / 2, hot ? "rr-surface-3" : "rr-surface-2", 1.0f);
		UI_NineSlice(b, h / 2, hot ? "rim-accent" : "rim-border", hot ? 0.6f : 0.8f);
		UI_PicTint(Rect(b.x + WP(7), y + (h - WP(15)) / 2, WP(15), WP(15)), "icon-smile", hot ? COL_ACCENT_HOT : COL_FG_DIM, 1.0f);
		UI_PicTint(Rect(b.x + WP(23), y + h / 2 - WP(5), WP(10), WP(10)), "icon-plus", hot ? COL_ACCENT_HOT : COL_FG_DIM, 1.0f);
		UI_Region(id, b);
		if (open) rx_anchor = UI_ToBase(b);
	}
}

// The picker, over everything (drawn after the cards): every reaction in a
// tray by the add button it opened from, the one under the pointer growing,
// yours lit; a backdrop over the rest so a click outside closes it.
static void Draw_ReactPicker(void)
{
	const float s = WP(34), pad = WP(8);
	qwl_rect_t t;
	int r, mine = -1, i;
	if (!rx_open) return;
	for (i = 0; i < CLIP_HITS; i++) if (clip_hit[i].id == rx_open) mine = clip_hit[i].mine;
	t = Rect(rx_anchor.x, rx_anchor.y + rx_anchor.h + WP(8), QWL_REACTIONS * s + 2 * pad, s + 2 * pad);
	if (t.x + t.w > CW - WP(16)) t.x = CW - WP(16) - t.w;
	if (t.y + t.h > PAGE_BOTTOM) t.y = rx_anchor.y - WP(8) - t.h;   // no room under it: over it
	UI_Backdrop(HIT_RXOUT, Rect(0, 0, CW, CH));
	UI_Drop(t, 18, 0.9f);
	UI_Card(t, COL_DROP_MENU);
	for (r = 0; r < QWL_REACTIONS; r++) {
		qwl_rect_t cell = Rect(t.x + pad + r * s, t.y + pad, s, s);
		float k = UI_HoverKQuick(HIT_RXPICK0 + r), d = s * (0.7f + 0.2f * k);
		if (r == mine) UI_Box(RInset(cell, WP(2)), COL_ROW_ME);
		UI_Pic(RCentered(cell, d, d), va("react/%s", qwl_reaction_ids[r]), 1.0f);
		UI_Region(HIT_RXPICK0 + r, cell);
	}
}


// ---- renaming your own -------------------------------------------------------

static qbool Clip_Mine(const qwl_clip_t *c)
{
	const qwl_me_t *me = Me_Now();
	return me->username[0] && !strcasecmp(c->owner, me->username);
}

// RENAME at the right of a card's title row (y: its top, ch its cap height). Its width.
static float Draw_RenameLink(float right, float y, float ch, int slot)
{
	qwl_text_t t = TLabel(WP(8.5f), UI_Hover() == HIT_CLIPREN0 + slot ? COL_ACCENT_HOT : COL_ACCENT);
	float w, ty;
	t.track = 0.2f;
	w = UI_TextWidth(t, "RENAME");
	ty = y + (ch - UI_CapHeight(t)) / 2;
	UI_TextAt(right - w, ty, t, "RENAME");
	UI_Region(HIT_CLIPREN0 + slot, Rect(right - w - WP(6), ty - WP(7), w + WP(12), UI_CapHeight(t) + WP(14)));
	return w;
}

static void Rename_Open(const qwl_clip_t *c)
{
	size_t n = strlen(c->title);
	if (n > QWL_CLIP_TITLE) {   // too long for the field: cut between characters
		for (n = QWL_CLIP_TITLE; n > 0 && ((unsigned char)c->title[n] & 0xC0) == 0x80; n--) {}
	}
	ren.clip_id = c->id;
	CEditBox_Init(&ren_title, REN_VIS, QWL_CLIP_TITLE);
	snprintf(ren_title.text, sizeof(ren_title.text), "%.*s", (int)n, c->title);
	ren_title.pos = (unsigned int)n;
	Sound_Play(QWL_SND_TICK);
}

// RENAME in it (ENTER): sent, the dialog gone (a refusal's toasted, the old title back).
static void Rename_Send(void)
{
	QWL_API_ClipRename(ren.clip_id, ren_title.text);
	ren.clip_id = 0;
	Sound_Play(QWL_SND_CONFIRM);
}

void ClipCards_Dialog(void)
{
	qwl_dialog_btn_t btn[2] = { { HIT_RENOK, "RENAME", BTN_PRIMARY }, { HIT_RENNO, "CANCEL", BTN_MUTED } };
	qwl_dialog_t d;
	qwl_rect_t room;
	double now = UI_Now();
	qwl_outcome_t o = QWL_API_ClipOutcome();
	if (ren_error_gen >= 0 && o.error_gen != ren_error_gen && o.error[0]) Notify_Problem("Clip", o.error);
	ren_error_gen = o.error_gen;
	ren.k = UI_Ease(ren.k, ren.clip_id ? 1.0f : 0.0f, (float)bound(0, now - ren.last, 0.1), 12.0f);
	ren.last = now;
	if (ren.k < 0.01f) return;
	memset(&d, 0, sizeof(d));
	d.w = REN_DLG_W;
	d.h = WP(40);
	d.kicker = "CLIP";
	d.title = "RENAME";
	d.tone = COL_ACCENT;
	d.shade = d.close = HIT_RENNO;
	d.btn = btn;
	d.n_btn = 2;
	room = Dialog_Begin(&d, ren.k);
	UI_TextField(HIT_RENFIELD, Rect(room.x, room.y, room.w, WP(40)), &ren_title, "CLIP TITLE", ren.clip_id != 0, FIELD_PLAIN);
	Dialog_End();
}


// One clip (the web's ProfileClips card): the map art with what and how long,
// the play disc, then its title (yours: RENAME beside it), who cut it / whose
// eyes, and reactions.
static void Draw_ClipCard(qwl_rect_t r, const qwl_clip_t *c, int slot, qbool show_owner, float e, float dt)
{
	qbool hot = UI_Hover() == HIT_CLIP0 + slot;
	qwl_clip_play_t ps = QWL_Clip_Status();
	qbool busy = (ps.state == QWL_CLIP_RESOLVING || ps.state == QWL_CLIP_DOWNLOADING) && ps.clip.id == c->id;
	float k, th = r.w * 9 / 16, old = PushAlpha(e);
	qwl_rect_t art;
	if (slot >= CLIP_HITS) { QWL_TableFull("clip cards (CLIP_HITS)", CLIP_HITS); PopAlpha(old); return; }
	clip_hit[slot] = *c;
	k = UI_HoverKQuick(HIT_CLIP0 + slot);
	r = ROffset(r, 0, WP(12) * (1 - e));
	art = Rect(r.x, r.y, r.w, th);
	UI_GrowBeginK(r, k);   // under the pointer all of it grows a little

	// a flat card, its corners soft; the map's shot fills its top to the corners (rounded with them,
	// square where it meets the text below)
	UI_Box(r, hot ? COL_ROW_HOT : COL_ROW);
	{   // baked with its top corners rounded, anti-aliased (mapcard: a clip can't round a corner this small)
		const char *pic = va("mapcard/%s", c->map[0] ? c->map : "_none");
		UI_Pic(art, UI_PicExists(pic) ? pic : "mapcard/_none", 1.0f);
	}
	UI_Region(HIT_CLIP0 + slot, r);

	// what and how long
	{
		float x = art.x + WP(10);
		x += UI_Badge(x, art.y + WP(10), WP(18), UI_Upper(c->map[0] ? c->map : "unknown"), COL_FG_2, "rim-dim") + WP(5);
		if (c->mode[0]) UI_Badge(x, art.y + WP(10), WP(18), ClipModeLabel(c->mode), COL_ACCENT, "rim-accent");
		{
			const char *d = FmtClock(c->end_s - c->start_s);
			qwl_text_t t = TS(F_BODY, WP(10.5f), 0, COL_FG_2);
			float w = UI_TextWidth(t, d) + WP(12);
			UI_NineSlice(Rect(art.x + art.w - WP(10) - w, art.y + WP(10), w, WP(18)), WP(4), "rr-ink", 0.62f);
			UI_TextBox(Rect(art.x + art.w - WP(10) - w, art.y + WP(10), w, WP(18)), t, HA_CENTER, VA_MIDDLE, d);
		}
	}
	if (c->has_demo) UI_PlayDisc(art.x + art.w / 2, art.y + th / 2 + WP(4), WP(21), k, busy);
	else UI_TextBox(art, TLabel(WP(9), COL_FG_DIM), HA_CENTER, VA_MIDDLE, "DEMO UNAVAILABLE");
	// views
	{
		const char *v = va("%d", c->views);
		qwl_text_t t = TS(F_BODY, WP(10.5f), 0, COL_FG_2);
		float w = UI_TextWidth(t, v) + WP(30);
		qwl_rect_t b = Rect(art.x + art.w - WP(10) - w, art.y + th - WP(28), w, WP(18));
		UI_NineSlice(b, WP(4), "rr-ink", 0.55f);
		UI_PicTint(Rect(b.x + WP(6), b.y + WP(3), WP(12), WP(12)), "icon-eye", COL_FG_2, 1.0f);
		UI_TextAt(b.x + WP(22), b.y + b.h / 2 - UI_CapHeight(t) / 2, t, v);
	}

	// title, byline, reactions
	{
		float x = r.x + WP(14), y = art.y + th + WP(14), tw = r.w - WP(28);
		qwl_text_t tt = THead(WP(14), hot ? COL_WHITE : COL_FG);
		if (Clip_Mine(c)) tw -= Draw_RenameLink(x + tw, y, UI_CapHeight(tt), slot) + WP(12);
		UI_TextFit(x, y, tt, tw, c->title);
		Draw_ClipByline(x, y + WP(24), tw, c, slot, show_owner, WP(10.5f));
		Draw_ReactBar(x, r.y + r.h - WP(40), tw - (c->is_public ? 0 : WP(84)), c, slot);
		if (!c->is_public) {
			qwl_text_t pt = TLabel(WP(8), COL_FG_DIM);
			pt.track = 0.2f;
			UI_PicTint(Rect(r.x + r.w - WP(74), r.y + r.h - WP(33), WP(12), WP(12)), "icon-lock", COL_FG_DIM, 1.0f);
			UI_TextAt(r.x + r.w - WP(58), r.y + r.h - WP(27) - UI_CapHeight(pt) / 2 + WP(1), pt, "PRIVATE");
		}
	}
	UI_GrowEnd();
	PopAlpha(old);
}

#define CLIP_CARD_BODY 118   // web px under the art

static float Draw_ClipGrid(float x0, float y0, float w, int cols, const qwl_clips_t *L, int first, int slot0, qbool show_owner, float (*in)(int), float dt)
{
	float gap = WP(14), cw = (w - (cols - 1) * gap) / cols, ch = cw * 9 / 16 + WP(CLIP_CARD_BODY);
	int i, n = 0;
	for (i = first; i < L->count; i++, n++) {
		qwl_rect_t r = Rect(x0 + (n % cols) * (cw + gap), y0 + (n / cols) * (ch + gap), cw, ch);
		if (r.y > CH || r.y + r.h < BAR_H - 40) continue;
		Draw_ClipCard(r, &L->items[i], slot0 + n, show_owner, in(n), dt);
	}
	return y0 + ((n + cols - 1) / cols) * (ch + gap) - (n ? gap : 0);
}

static float ClipTabIn(int i) { return TabIn(1 + min(i, 12), 0.05f, 0.6f); }

float Draw_ClipsTab(float x0, float y0, float w, const char *who, float dt)
{
	static qwl_clips_t snap;
	qwl_clips_t *L = &snap;
	float y = y0;
	QWL_API_Clips(who, "new", "", L);
	if (L->state != QWL_LADDER_READY && !L->count) {
		Draw_Fetch(Rect(x0, y, w, FETCH_PANEL_H), L->state, "CLIPS", L->error);
		y += FETCH_PANEL_H;
	}
	else if (!L->count) {
		float old = PushAlpha(TabIn(1, 0, 0.6f));
		Draw_EmptyPanel(Rect(x0, y, w, EMPTY_NOTE_H), "NO SAVED CLIPS YET", "Clips cut from your matches show up here.", 0, NULL);
		PopAlpha(old);
		y += EMPTY_NOTE_H;
	}
	else y = Draw_ClipGrid(x0, y, w, 4, L, 0, 0, false, ClipTabIn, dt);   // four across: the profile is wide
	Draw_ReactPicker();   // over the cards
	return y;
}

// ---- the Clips page (frontend /clips) ---------------------------------------

static int    clips_sort = 0;           // newest, most watched, most reactions
static int    clips_mode = 0;           // 0 all, else 1 + qwl_profile_mode_ids index
TRANSIENT static double clips_t0 = -10;           // the list re-enters from here
static qwl_scroll_t clips_scroll;
TRANSIENT static qbool clips_drop;       // the sort's dropdown open
TRANSIENT static qwl_clips_t clips_snap;  // the clips shown (the prefetch's too)
static const char *clips_sort_ids[CLIP_SORTS] = { "new", "top", "reactions" };
static const char *clips_sort_labels[CLIP_SORTS] = { "NEWEST", "MOST WATCHED", "MOST REACTIONS" };

static void Clips_Filter(int sort, int mode)
{
	if (sort == clips_sort && mode == clips_mode) return;
	clips_sort = sort;
	clips_mode = mode;
	clips_t0 = UI_Now();
	UI_ScrollReset(&clips_scroll);
	Sound_Play(QWL_SND_TICK);
}

// A mode's label, as the sub-bar shows it: 0 all, else 1 + qwl_profile_mode_ids index.
static const char *Clips_ModeLabel(int i)
{
	return i ? qwl_modes[i - 1].label : "ALL MODES";
}

static float ClipsIn(int i)
{
	return Stagger(ViewClock(clips_t0) - 0.12f, min(i, 12), 0.05f, 0.6f);
}

#define CL_HERO_ART_R WP(8)    // the first clip's art: its corners inside its card's (WP(14), the art WP(14) in)
#define CL_DROP_W     WP(240)  // the sort's dropdown (the profile's)

// ...its right: what it is (the kicker, the title), who cut it and whose
// eyes, its length, views and reactions, then WATCH REPLAY and the reaction
// bar; art the art's rect, busy its replay loading.
static void Draw_ClipHeroSide(qwl_rect_t r, qwl_rect_t art, const qwl_clip_t *c, qbool busy)
{
	float x = art.x + art.w + WP(32), w = r.x + r.w - x - WP(28), y = r.y + WP(40);
	qwl_text_t kk = TLabel(WP(9), COL_ACCENT), t = THead(WP(30), COL_WHITE), lab = TLabel(WP(8), COL_FG_DIM);
	kk.track = 0.45f; lab.track = 0.3f;
	UI_TextAt(x, y, kk, clips_sort == 1 ? "MOST WATCHED" : clips_sort == 2 ? "MOST REACTED" : "LATEST CLIP");
	y += WP(22);
	UI_ClipBegin(Rect(x, y - WP(4), w, WP(84)));
	UI_Paragraph(x, y, t, w, WP(36), UI_Upper(c->title));
	UI_ClipEnd();
	y = r.y + r.h - WP(156);
	Draw_ClipByline(x, y, w, c, 0, true, WP(12));
	y += WP(36);
	{
		struct { const char *v, *l; } f[3];
		char a[16], b[16], d[16];
		int i;
		snprintf(a, sizeof(a), "%s", FmtClock(c->end_s - c->start_s));
		snprintf(b, sizeof(b), "%d", c->views);
		snprintf(d, sizeof(d), "%d", c->reactions);
		f[0].v = a; f[0].l = "LENGTH"; f[1].v = b; f[1].l = "VIEWS"; f[2].v = d; f[2].l = "REACTIONS";
		for (i = 0; i < 3; i++) {
			qwl_text_t v = TS(F_DISPLAY, WP(20), 0.02f, COL_WHITE);
			float fx = x + i * WP(110);
			if (i) UI_Fill(Rect(fx - WP(16), y, 1, WP(36)), COL_RULE_STRONG);
			UI_TextAt(fx, y, v, f[i].v);
			UI_TextAt(fx, y + UI_CapHeight(v) + WP(9), lab, f[i].l);
		}
	}
	{   // WATCH REPLAY, and the reactions beside it
		qwl_rect_t b = Rect(x, r.y + r.h - WP(72), WP(190), WP(42));
		float rx = c->has_demo ? b.x + b.w + WP(18) : x;
		if (c->has_demo) UI_Button(HIT_CLPLAY, b, BTN_PRIMARY, busy ? "LOADING..." : "WATCH REPLAY", 0);
		Draw_ReactBar(rx, b.y + (b.h - WP(26)) / 2, x + w - rx, c, 0);
	}
}

// The first clip, large: art on the left, what it is on the right, WATCH
// REPLAY and its reactions along the foot.
static void Draw_ClipHero(qwl_rect_t r, const qwl_clip_t *c, float e, float dt)
{
	qbool hot = UI_Hover() == HIT_CLIP0 || UI_Hover() == HIT_CLPLAY;
	qwl_clip_play_t ps = QWL_Clip_Status();
	qbool busy = (ps.state == QWL_CLIP_RESOLVING || ps.state == QWL_CLIP_DOWNLOADING) && ps.clip.id == c->id;
	float k, old = PushAlpha(e), aw;
	qwl_rect_t art;
	clip_hit[0] = *c;
	k = (hot ? 1.0f : 0.0f);
	r = ROffset(r, 0, WP(14) * (1 - e));
	UI_GrowBeginK(r, k);   // hot under either of its regions: all of it grows a little
	aw = (r.h - WP(28)) * 16 / 9;
	art = Rect(r.x + WP(14), r.y + WP(14), aw, r.h - WP(28));
	UI_NineSlice(r, WP(14), "rr-surface-grad", 1.0f);
	UI_Pic(Rect(r.x + aw * 0.6f, r.y - r.h * 0.6f, r.w - aw * 0.4f, r.h * 2.0f), "glow-accent", 0.16f + 0.12f * k);
	UI_PicRounded(art, ClipThumb(c->map, true), 16.0f / 9, CL_HERO_ART_R, 1.0f);
	UI_NineSlice(art, CL_HERO_ART_R, "rim-strong", 0.8f);
	UI_NineSlice(r, WP(14), "rim-border", 1.0f);
	UI_Region(HIT_CLIP0, art);
	if (c->has_demo) UI_PlayDisc(art.x + art.w / 2, art.y + art.h / 2, WP(34), k, busy);
	{
		float x = art.x + WP(14);
		x += UI_Badge(x, art.y + WP(14), WP(18), UI_Upper(c->map[0] ? c->map : "unknown"), COL_FG_2, "rim-dim") + WP(5);
		if (c->mode[0]) UI_Badge(x, art.y + WP(14), WP(18), ClipModeLabel(c->mode), COL_ACCENT, "rim-accent");
	}
	Draw_ClipHeroSide(r, art, c, busy);
	UI_GrowEnd();
	PopAlpha(old);
}

// The Clips page's clips: its sort, its mode (the prefetch asks for the same).
static void Clips_Fetch(void)
{
	QWL_API_Clips(NULL, clips_sort_ids[clips_sort], clips_mode ? qwl_profile_mode_ids[clips_mode - 1] : "", &clips_snap);
}

static void Draw_Clips(float dt)
{
	const qwl_clips_t *L = &clips_snap;
	float w = PageContentW(CW), x0 = (CW - w) / 2, y0, y, e, old;   // the page's whole width
	qwl_rect_t sort_box;

	UI_ScrollStep(&clips_scroll, dt);
	y0 = SUBNAV_BOTTOM + WP(22) - clips_scroll.pos;   // the modes are the sub-bar's; no page title (the top bar says CLIPS)
	Clips_Fetch();

	// what's shown, as every section's title, and the sort's dropdown on its
	// right (drawn last, its list over the page)
	sort_box = Rect(x0 + w - CL_DROP_W, y0, CL_DROP_W, SECTION_TITLE_H);
	e = HeaderIn(0, 0, 0.6f); old = PushAlpha(e);
	Draw_SectionTitle(x0, y0, w - CL_DROP_W - WP(24), SECTION_TITLE_H,
	                  clips_mode ? va("%s CLIPS", UI_Upper(Clips_ModeLabel(clips_mode))) : "ALL CLIPS",
	                  L->state != QWL_LADDER_READY ? "" : va("%d  -  CUT FROM MATCH DEMOS", L->total));
	PopAlpha(old);

	y = y0 + SECTION_TITLE_H + WP(20);
	if (!L->count) {
		// nothing yet: why, and with a mode picked the way out of it (every mode's)
		e = ClipsIn(0); old = PushAlpha(e);
		if (L->state != QWL_LADDER_READY) Draw_Fetch(Rect(x0, y, w, WP(280)), L->state, "CLIPS", L->error);
		else Draw_EmptyPanel(Rect(x0, y, w, clips_mode ? EMPTY_PANEL_H : EMPTY_NOTE_H),
		                     clips_mode ? va("NO %s CLIPS YET", UI_Upper(qwl_modes[clips_mode - 1].label)) : "NO CLIPS YET",
		                     "Clips cut from match demos show up here.", HIT_CLEMPTY, clips_mode ? "ALL CLIPS" : NULL);
		PopAlpha(old);
		y += WP(300);
	}
	else {
		Draw_ClipHero(Rect(x0, y, w, WP(330)), &L->items[0], ClipsIn(0), dt);
		y += WP(330) + WP(34);
		if (L->count > 1) {
			e = ClipsIn(1); old = PushAlpha(e);
			Draw_SectionTitle(x0, y, w, SECTION_TITLE_H, "MORE CLIPS", va("%d", L->total - 1));
			PopAlpha(old);
			y = Draw_ClipGrid(x0, y + SECTION_TITLE_H + WP(10), w, 4, L, 1, 1, true, ClipsIn, dt);
		}
		Draw_ReactPicker();   // over the cards, the first's too
	}
	clips_scroll.max = max(0.0f, y + clips_scroll.pos + WP(40) - PAGE_BOTTOM);
	Draw_ScrollShade(&clips_scroll, 0, CW);

	e = HeaderIn(0, 0, 0.6f); old = PushAlpha(e);
	UI_Dropdown(sort_box, HIT_CLSORT, clips_sort_labels, CLIP_SORTS, clips_sort, clips_drop);
	PopAlpha(old);
	ClipCards_Dialog();
}

// ---------------------------------------------------------------------------
// clip cards' own regions, on whichever page shows them (it routes them here)

qbool ClipCards_Click(int id)
{
	if (id >= HIT_CLIP0 && id <= HIT_CLIP_LAST) {
		if (clip_hit[id - HIT_CLIP0].has_demo) { QWL_Clip_Play(&clip_hit[id - HIT_CLIP0]); Sound_Play(QWL_SND_CONFIRM); }
	}
	else if (id == HIT_CLPLAY) { QWL_Clip_Play(&clip_hit[0]); Sound_Play(QWL_SND_CONFIRM); }
	else if (id >= HIT_CLIPOWN0 && id <= HIT_CLIPOWN_LAST) Profile_Open(clip_hit[id - HIT_CLIPOWN0].owner);
	else if (id >= HIT_CLIPPOV0 && id <= HIT_CLIPPOV_LAST) Profile_Open(clip_hit[id - HIT_CLIPPOV0].perspective_user);
	else if (id >= HIT_CLIPRX0 && id <= HIT_CLIPRX_LAST) {
		const qwl_clip_t *c = &clip_hit[(id - HIT_CLIPRX0) / CLIP_RX_SLOTS];
		int r = (id - HIT_CLIPRX0) % CLIP_RX_SLOTS;
		if (r == CLIP_RX_ADD) rx_open = rx_open == c->id ? 0 : c->id;           // the add button: the picker, toggled
		else { rx_open = 0; QWL_API_ClipReact(c->id, c->mine == r ? -1 : r); }   // a chip: yours back, or this one
		Sound_Play(QWL_SND_TICK);
	}
	else if (id >= HIT_RXPICK0 && id <= HIT_RXPICK_LAST) {
		int r = id - HIT_RXPICK0, i, mine = -1;
		for (i = 0; i < CLIP_HITS; i++) if (clip_hit[i].id == rx_open) mine = clip_hit[i].mine;
		QWL_API_ClipReact(rx_open, mine == r ? -1 : r);   // the one you hold: taken back
		rx_open = 0;
		Sound_Play(QWL_SND_CONFIRM);
	}
	else if (id == HIT_RXOUT) rx_open = 0;
	else if (id >= HIT_CLIPREN0 && id <= HIT_CLIPREN_LAST) Rename_Open(&clip_hit[id - HIT_CLIPREN0]);
	else if (id == HIT_RENOK) Rename_Send();
	else if (id == HIT_RENNO) { ren.clip_id = 0; Sound_Play(QWL_SND_BACK); }
	else if (id == HIT_RENFIELD) { /* (the field's own: it has the keys) */ }
	else return false;
	return true;
}

qbool ClipCards_Key(int key, wchar unichar)
{
	if (ren.clip_id) {   // the rename dialog up has the keys: ESC cancels, ENTER renames
		if (key == K_ESCAPE) { ren.clip_id = 0; Sound_Play(QWL_SND_BACK); }
		else if (key == K_ENTER || key == KP_ENTER) Rename_Send();
		else CEditBox_Key(&ren_title, key, unichar);
		return true;
	}
	if (!rx_open || key != K_ESCAPE) return false;
	rx_open = 0;   // the reaction picker
	return true;
}

void ClipCards_Hover(int id)
{
	if (id >= HIT_CLIPOWN0 && id <= HIT_CLIPOWN_LAST) Prefetch_Player(clip_hit[id - HIT_CLIPOWN0].owner);
	else if (id >= HIT_CLIPPOV0 && id <= HIT_CLIPPOV_LAST) Prefetch_Player(clip_hit[id - HIT_CLIPPOV0].perspective_user);
}

// ---------------------------------------------------------------------------
// the page

static void Clips_Enter(void)
{
	UI_ScrollReset(&clips_scroll);
}

static qbool Clips_PageClick(int id)
{
	if (ClipCards_Click(id)) return true;
	if (id == HIT_CLSORT) { clips_drop = !clips_drop; Sound_Play(QWL_SND_TICK); }
	else if (id > HIT_CLSORT && id < HIT_CLSORT_LAST) { clips_drop = false; Clips_Filter(id - HIT_CLSORT - 1, clips_mode); }
	else if (id == HIT_CLSORT_LAST) clips_drop = false;   // outside it
	else if (id == HIT_CLEMPTY) Clips_Filter(clips_sort, 0);
	else return false;
	return true;
}

static qbool Clips_Key(int key, wchar unichar)
{
	if (ClipCards_Key(key, unichar)) return true;   // a card's rename dialog or reaction picker first
	if (clips_drop && key == K_ESCAPE) { clips_drop = false; return true; }
	if (key == K_LEFTARROW || key == K_RIGHTARROW) {
		Clips_Filter(clips_sort, (clips_mode + (key == K_RIGHTARROW ? 1 : QWL_PROFILE_MODES)) % (QWL_PROFILE_MODES + 1));
		return true;
	}
	return false;
}

static void Clips_Prefetch(void)
{
	Clips_Fetch();
}

static void Clips_Persist(qwl_persist_t *p)
{
	PERSIST(p, clips_sort);
	PERSIST(p, clips_mode);
	PERSIST(p, clips_scroll);
}

// Its modes, on the sub-bar.
static int Clips_ModeNow(void)
{
	return clips_mode;
}

static void Clips_Mode(int i)
{
	Clips_Filter(clips_sort, i);
}

static const qwl_navtabs_t clips_subnav = { .label = Clips_ModeLabel, .count = QWL_PROFILE_MODES + 1,
                                            .selected = Clips_ModeNow, .pick = Clips_Mode };

const qwl_page_t page_clips = { .draw = Draw_Clips, .enter = Clips_Enter, .click = Clips_PageClick, .key = Clips_Key,
                                .hover = ClipCards_Hover, .scroll = &clips_scroll, .prefetch = Clips_Prefetch,
                                .persist = Clips_Persist, .subnav = &clips_subnav };

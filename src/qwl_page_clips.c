/*
QWLeague screen — CLIPS: clip cards, the Clips page, the replay hand-off modal.
*/

#include "qwl_menu.h"

enum {
	HIT_CLIP0 = QWL_HITS_CLIPS, HIT_CLIP_LAST = HIT_CLIP0 + 23,   // clip cards (play)
	HIT_CLIPOWN0, HIT_CLIPOWN_LAST = HIT_CLIPOWN0 + 23,           // ... who cut it
	HIT_CLIPPOV0, HIT_CLIPPOV_LAST = HIT_CLIPPOV0 + 23,           // ... whose eyes
	HIT_CLPLAY, HIT_CLSORT0, HIT_CLSORT2 = HIT_CLSORT0 + 2,
	HIT_CLMODE0, HIT_CLMODE7 = HIT_CLMODE0 + 7, HIT_CLFIND,
	HIT_CLIPCANCEL
};

static qwl_clip_t clip_hit[CLIP_HITS];      // region slot -> the clip drawn there
static float      clip_hover_k[CLIP_HITS];

// The map's art for a clip; round = every corner rounded (else the top two).
static const char *ClipThumb(const char *map, qbool round)
{
	const char *n = va("%s/%s", round ? "clipround" : "clipthumb", map[0] ? map : "_none");
	return map[0] && UI_PicExists(n) ? n : round ? "clipround/_none" : "clipthumb/_none";
}

const char *ClipModeLabel(const char *id)
{
	int i;
	for (i = 0; i < QWL_PROFILE_MODES; i++) if (!strcmp(qwl_profile_mode_ids[i], id)) return UI_Upper(qwl_mock_modes[i].label);
	return UI_Upper(id);
}

static float Draw_ClipBadge(float x, float y, const char *str, color_t fg, const char *rim) { return UI_Badge(x, y, WP(18), str, fg, rim); }
static void Draw_PlayDisc(float cx, float cy, float r, float k, qbool busy) { UI_PlayDisc(cx, cy, r, k, busy); }

// "by OWNER · POV PLAYER · 1ON1 · map · date": the names are pressable.
static void Draw_ClipByline(float x, float y, float max_w, const qwl_clip_t *c, int slot, qbool show_owner, float px)
{
	qwl_text_t t = TBody(px, COL_FG_DIM), a = TBody(px, COL_ACCENT);
	float x1 = x + max_w, h = UI_CapHeight(t);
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
	(void)x1;
}

static void Draw_ReactPill(float x, float y, const qwl_clip_t *c)
{
	qwl_text_t t = TS(F_BODY, WP(11), 0, c->reactions ? COL_ACCENT_HOT : COL_FG_DIM);
	const char *n = c->reactions ? va("%d", c->reactions) : "";
	float w = WP(30) + (c->reactions ? UI_TextWidth(t, n) + WP(6) : 0);
	UI_NineSlice(Rect(x, y, w, WP(26)), WP(13), c->reactions ? "rr-accent-dim" : "rr-surface-2", 1.0f);
	UI_NineSlice(Rect(x, y, w, WP(26)), WP(13), c->reactions ? "rim-accent" : "rim-border", c->reactions ? 0.5f : 0.8f);
	UI_PicTint(Rect(x + WP(8), y + WP(5), WP(16), WP(16)), "icon-smile", c->reactions ? COL_ACCENT_HOT : COL_FG_DIM, 1.0f);
	if (c->reactions) UI_TextAt(x + WP(28), y + WP(13) - UI_CapHeight(t) / 2, t, n);
}

// One clip (the web's ProfileClips card): the map art with what and how long,
// the play disc, then its title, who cut it / whose eyes, and reactions.
static void Draw_ClipCard(qwl_rect_t r, const qwl_clip_t *c, int slot, qbool show_owner, float e, float dt)
{
	qbool hot = UI_Hover() == HIT_CLIP0 + slot;
	qwl_clip_play_t ps = QWL_Clip_Status();
	qbool busy = (ps.state == QWL_CLIP_RESOLVING || ps.state == QWL_CLIP_DOWNLOADING) && ps.clip.id == c->id;
	float k, th = r.w * 9 / 16, old = PushAlpha(e);
	qwl_rect_t art;
	if (slot >= CLIP_HITS) { PopAlpha(old); return; }
	clip_hit[slot] = *c;
	k = clip_hover_k[slot] = UI_Ease(clip_hover_k[slot], hot ? 1.0f : 0.0f, dt, 14.0f);
	r = ROffset(r, 0, WP(12) * (1 - e) - WP(3) * k);
	art = Rect(r.x, r.y, r.w, th);

	UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
	UI_Pic(art, ClipThumb(c->map, false), 1.0f);
	UI_NineSlice(r, WP(12), "rim-border", 1.0f - k);
	UI_NineSlice(r, WP(12), "rim-accent", 0.7f * k);
	UI_Region(HIT_CLIP0 + slot, r);

	// what and how long
	{
		float x = art.x + WP(10);
		x += Draw_ClipBadge(x, art.y + WP(10), UI_Upper(c->map[0] ? c->map : "unknown"), COL_FG_2, "rim-dim") + WP(5);
		if (c->mode[0]) Draw_ClipBadge(x, art.y + WP(10), ClipModeLabel(c->mode), COL_ACCENT, "rim-accent");
		{
			const char *d = FmtClock(c->end_s - c->start_s);
			qwl_text_t t = TS(F_BODY, WP(10.5f), 0, COL_FG_2);
			float w = UI_TextWidth(t, d) + WP(12);
			UI_NineSlice(Rect(art.x + art.w - WP(10) - w, art.y + WP(10), w, WP(18)), WP(4), "rr-ink", 0.62f);
			UI_TextBox(Rect(art.x + art.w - WP(10) - w, art.y + WP(10), w, WP(18)), t, HA_CENTER, VA_MIDDLE, d);
		}
	}
	if (c->has_demo) Draw_PlayDisc(art.x + art.w / 2, art.y + th / 2 + WP(4), WP(21), k, busy);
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
		UI_TextFit(x, y, THead(WP(14), hot ? COL_WHITE : COL_FG), tw, UI_Upper(c->title));
		Draw_ClipByline(x, y + WP(24), tw, c, slot, show_owner, WP(10.5f));
		Draw_ReactPill(x, r.y + r.h - WP(40), c);
		if (!c->is_public) {
			qwl_text_t pt = TLabel(WP(8), COL_FG_DIM);
			pt.track = 0.2f;
			UI_PicTint(Rect(r.x + r.w - WP(74), r.y + r.h - WP(33), WP(12), WP(12)), "icon-lock", COL_FG_DIM, 1.0f);
			UI_TextAt(r.x + r.w - WP(58), r.y + r.h - WP(27) - UI_CapHeight(pt) / 2 + WP(1), pt, "PRIVATE");
		}
	}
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
		qwl_text_t t = TLabel(WP(11), L->state == QWL_LADDER_FAILED ? COL_LOSS : COL_FG_DIM);
		t.track = 0.3f;
		UI_TextAt(x0 + WP(4), y + WP(10), t, L->state == QWL_LADDER_FAILED ? va("CLIPS UNAVAILABLE  -  %s", L->error) : "LOADING CLIPS...");
		y += WP(60);
	}
	else if (!L->count) {
		qwl_rect_t r = Rect(x0, y, w, WP(170));
		float e = TabIn(1, 0, 0.6f), old = PushAlpha(e);
		UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
		UI_PicTint(Rect(r.x + r.w / 2 - WP(16), r.y + WP(34), WP(32), WP(32)), "icon-film", COL_FG_FAINT, 1.0f);
		UI_TextBox(Rect(r.x, r.y + WP(84), r.w, 0), THead(WP(16), COL_FG_2), HA_CENTER, VA_TOP, "NO SAVED CLIPS YET");
		UI_TextBox(Rect(r.x, r.y + WP(112), r.w, 0), TBody(WP(12), COL_FG_DIM), HA_CENTER, VA_TOP, "Clips are cut from match demos on the website: open a match and hit Make a clip.");
		PopAlpha(old);
		y += r.h;
	}
	else y = Draw_ClipGrid(x0, y, w, 3, L, 0, 0, false, ClipTabIn, dt);
	return y;
}

// ---- the Clips page (frontend /clips) ---------------------------------------

static int    clips_sort = 0;           // newest, most watched, most reactions
static int    clips_mode = 0;           // 0 all, else 1 + qwl_profile_mode_ids index
static double clips_t0 = -10;           // the list re-enters from here
static float  clips_scroll = 0, clips_scroll_to = 0, clips_scroll_max = 0;
static float  csort_x = -1, csort_w = 0;
static const char *clips_sort_ids[3] = { "new", "top", "reactions" };
static const char *clips_sort_labels[3] = { "NEWEST", "MOST WATCHED", "MOST REACTIONS" };

static void Clips_Filter(int sort, int mode)
{
	if (sort == clips_sort && mode == clips_mode) return;
	clips_sort = sort;
	clips_mode = mode;
	clips_t0 = curtime;
	clips_scroll = clips_scroll_to = 0;
	S_LocalSound("misc/menu1.wav");
}

static float ClipsIn(int i)
{
	float t = (qwl_page_time.value >= 0 || qwl_autoshot.integer) ? PageClock() : (float)min(curtime - clips_t0, (double)PageClock());
	return EaseOutQuint(Clamp01((t - 0.12f - min(i, 12) * 0.05f) / 0.6f));
}

// The first clip, large: art on the left, what it is on the right.
static void Draw_ClipHero(qwl_rect_t r, const qwl_clip_t *c, float e, float dt)
{
	qbool hot = UI_Hover() == HIT_CLIP0 || UI_Hover() == HIT_CLPLAY;
	qwl_clip_play_t ps = QWL_Clip_Status();
	qbool busy = (ps.state == QWL_CLIP_RESOLVING || ps.state == QWL_CLIP_DOWNLOADING) && ps.clip.id == c->id;
	float k, old = PushAlpha(e), aw;
	qwl_rect_t art;
	clip_hit[0] = *c;
	k = clip_hover_k[0] = UI_Ease(clip_hover_k[0], hot ? 1.0f : 0.0f, dt, 14.0f);
	r = ROffset(r, 0, WP(14) * (1 - e));
	aw = (r.h - WP(28)) * 16 / 9;
	art = Rect(r.x + WP(14), r.y + WP(14), aw, r.h - WP(28));
	UI_NineSlice(r, WP(14), "rr-surface-grad", 1.0f);
	UI_Pic(Rect(r.x + aw * 0.6f, r.y - r.h * 0.6f, r.w - aw * 0.4f, r.h * 2.0f), "glow-accent", 0.16f + 0.12f * k);
	UI_Pic(art, ClipThumb(c->map, true), 1.0f);
	UI_NineSlice(art, WP(10), "rim-strong", 0.8f);
	UI_NineSlice(r, WP(14), "rim-border", 1.0f - k);
	UI_NineSlice(r, WP(14), "rim-accent", 0.7f * k);
	UI_Region(HIT_CLIP0, art);
	if (c->has_demo) Draw_PlayDisc(art.x + art.w / 2, art.y + art.h / 2, WP(34), k, busy);
	{
		float x = art.x + WP(14);
		x += Draw_ClipBadge(x, art.y + WP(14), UI_Upper(c->map[0] ? c->map : "unknown"), COL_FG_2, "rim-dim") + WP(5);
		if (c->mode[0]) Draw_ClipBadge(x, art.y + WP(14), ClipModeLabel(c->mode), COL_ACCENT, "rim-accent");
	}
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
				if (i) UI_Fill(Rect(fx - WP(16), y, 1, WP(36)), QWL_RGB(0xffffff, 20));
				UI_TextAt(fx, y, v, f[i].v);
				UI_TextAt(fx, y + UI_CapHeight(v) + WP(9), lab, f[i].l);
			}
		}
		if (c->has_demo) {
			qwl_rect_t b = Rect(x, r.y + r.h - WP(72), WP(190), WP(42));
			UI_Button(HIT_CLPLAY, b, BTN_PRIMARY, busy ? "LOADING..." : "WATCH REPLAY", 0);
		}
	}
	PopAlpha(old);
}

static void Draw_Clips(float dt)
{
	static qwl_clips_t snap;
	qwl_clips_t *L = &snap;
	float w = WP(PROF_W), x0 = (CW - w) / 2, y0, y, e, old;
	int i;

	clips_scroll_to = bound(0, clips_scroll_to, clips_scroll_max);
	clips_scroll = UI_Ease(clips_scroll, clips_scroll_to, dt, 14.0f);
	y0 = BAR_H + WP(30) - clips_scroll;


	// header
	e = HeaderIn(0, 0, 0.6f); old = PushAlpha(e);
	{
		qwl_text_t k = TLabel(WP(9), COL_ACCENT), t = THead(WP(40), COL_WHITE);
		k.track = 0.45f;
		UI_TextAt(x0, y0 + WP(8), k, "HIGHLIGHTS");
		UI_TextAt(x0, y0 + WP(26) + WP(10) * (1 - e), t, "CLIPS");
		UI_TextAt(x0, y0 + WP(78), TBody(WP(13), COL_FG_DIM), "Moments cut from match demos, replayed right here in the client. Press one to watch it.");
	}
	// sort: a segmented control with a gliding wash
	{
		qwl_text_t st = TLabel(WP(11), COL_FG_DIM);
		float bw[3], total = WP(8), x, tx = 0, tw = 0;
		qwl_rect_t box;
		st.track = 0.15f;
		for (i = 0; i < 3; i++) { bw[i] = UI_TextWidth(st, clips_sort_labels[i]) + WP(28); total += bw[i]; }
		box = Rect(x0 + w - total, y0 + WP(28), total, WP(44));
		UI_NineSlice(box, WP(8), "rr-surface", 0.9f);
		UI_NineSlice(box, WP(8), "rim-strong", 1.0f);
		x = box.x + WP(4);
		for (i = 0; i < 3; i++) { if (i == clips_sort) { tx = x; tw = bw[i]; } x += bw[i]; }
		if (csort_x < 0) { csort_x = tx; csort_w = tw; }
		csort_x = UI_Ease(csort_x, tx, dt, 16.0f);
		csort_w = UI_Ease(csort_w, tw, dt, 16.0f);
		UI_NineSlice(Rect(csort_x, box.y + WP(4), csort_w, box.h - WP(8)), WP(6), "rr-accent-dim", 1.0f);
		x = box.x + WP(4);
		for (i = 0; i < 3; i++) {
			st.color = i == clips_sort ? COL_ACCENT_HOT : UI_Hover() == HIT_CLSORT0 + i ? COL_WHITE : COL_FG_DIM;
			UI_TextBox(Rect(x, box.y, bw[i], box.h), st, HA_CENTER, VA_MIDDLE, clips_sort_labels[i]);
			UI_Region(HIT_CLSORT0 + i, Rect(x, box.y, bw[i], box.h));
			x += bw[i];
		}
	}
	PopAlpha(old);

	// modes: round chips, every mode offered whether or not it has clips
	e = HeaderIn(1, 0.06f, 0.6f); old = PushAlpha(e);
	{
		qwl_text_t ct = TLabel(WP(9.5f), COL_FG_DIM);
		float x = x0, cy = y0 + WP(120);
		ct.track = 0.15f;
		for (i = 0; i <= QWL_PROFILE_MODES; i++) {
			const char *lab = i ? UI_Upper(qwl_mock_modes[i - 1].label) : "ALL MODES";
			float bw = UI_TextWidth(ct, lab) + WP(26);
			qbool sel = i == clips_mode, hot = UI_Hover() == HIT_CLMODE0 + i;
			qwl_rect_t b = Rect(x, cy, bw, WP(32));
			ct.color = sel ? COL_ACCENT_HOT : hot ? COL_WHITE : COL_FG_DIM;
			UI_NineSlice(b, WP(16), sel ? "rr-accent-dim" : "rr-surface", sel ? 1.0f : 0.7f);
			UI_NineSlice(b, WP(16), sel ? "rim-accent" : hot ? "rim-dim" : "rim-strong", sel ? 0.9f : 1.0f);
			UI_TextBox(b, ct, HA_CENTER, VA_MIDDLE, lab);
			UI_Region(HIT_CLMODE0 + i, b);
			x += bw + WP(8);
		}
	}
	PopAlpha(old);

	y = y0 + WP(176);
	QWL_API_Clips(NULL, clips_sort_ids[clips_sort], clips_mode ? qwl_profile_mode_ids[clips_mode - 1] : "", L);
	if (!L->count) {
		// nothing yet: three empty frames and how a clip gets made
		qwl_text_t t = THead(WP(24), COL_FG);
		e = ClipsIn(0); old = PushAlpha(e);
		if (L->state == QWL_LADDER_LOADING || L->state == QWL_LADDER_EMPTY) {
			qwl_text_t lt = TLabel(WP(11), COL_FG_DIM);
			lt.track = 0.3f;
			UI_TextBox(Rect(x0, y + WP(60), w, 0), lt, HA_CENTER, VA_TOP, "LOADING CLIPS...");
		}
		else {
			for (i = 0; i < 3; i++) {
				float fw = i == 1 ? WP(128) : WP(96), fh = i == 1 ? WP(72) : WP(56);
				qwl_rect_t f = Rect(x0 + w / 2 + (i - 1) * WP(124) - fw / 2, y + WP(40) + (WP(72) - fh), fw, fh);
				float o2 = PushAlpha(i == 1 ? 1.0f : 0.6f);
				UI_NineSlice(f, WP(8), "rr-surface", 1.0f);
				UI_NineSlice(f, WP(8), "rim-strong", 1.0f);
				UI_PicTint(RCentered(f, WP(18), WP(18)), "icon-play", COL_FG_FAINT, 1.0f);
				PopAlpha(o2);
			}
			UI_TextBox(Rect(x0, y + WP(150), w, 0), t, HA_CENTER, VA_TOP,
			           L->state == QWL_LADDER_FAILED ? "CLIPS UNAVAILABLE" : clips_mode ? va("NO %s CLIPS YET", UI_Upper(qwl_mock_modes[clips_mode - 1].label)) : "NO CLIPS YET");
			UI_TextBox(Rect(x0, y + WP(186), w, 0), TBody(WP(12.5f), COL_FG_DIM), HA_CENTER, VA_TOP,
			           L->state == QWL_LADDER_FAILED ? L->error : "Clips are cut from match demos. Open any finished match on the website and hit Make a clip.");
			if (L->state != QWL_LADDER_FAILED) UI_Button(HIT_CLFIND, Rect(x0 + w / 2 - WP(110), y + WP(226), WP(220), WP(42)), BTN_PRIMARY, "FIND A MATCH TO CLIP", 0);
		}
		PopAlpha(old);
		y += WP(300);
	}
	else {
		Draw_ClipHero(Rect(x0, y, w, WP(330)), &L->items[0], ClipsIn(0), dt);
		y += WP(330) + WP(34);
		if (L->count > 1) {
			e = ClipsIn(1); old = PushAlpha(e);
			Draw_GroupHead(x0, y, w, "MORE CLIPS", COL_ACCENT, va("%d", L->total - 1));
			PopAlpha(old);
			y = Draw_ClipGrid(x0, y + WP(30), w, 4, L, 1, 1, true, ClipsIn, dt);
		}
	}
	clips_scroll_max = max(0.0f, y + clips_scroll + WP(40) - (CH - 37));
	if (clips_scroll_max > 0) UI_Pic(Rect(0, CH - 37 - 48, CW, 48), "shade-bottom", 0.85f);
}

// ---- the hand-off: fetching the demo, or why it can't play ------------------

void Draw_ClipModal(void)
{
	qwl_clip_play_t ps = QWL_Clip_Status();
	static float k = 0;
	qwl_rect_t card, art;
	float a;
	qbool failed = ps.state == QWL_CLIP_FAILED;
	qbool show = ps.state == QWL_CLIP_RESOLVING || ps.state == QWL_CLIP_DOWNLOADING || (ps.state == QWL_CLIP_STARTING) || failed;
	k = UI_Ease(k, show ? 1.0f : 0.0f, 0.016f, 12.0f);
	if (k < 0.01f) return;
	a = PushAlpha(k);
	UI_Fill(Rect(0, 0, CW, CH), RGBA_TO_COLOR(4, 4, 6, 200));
	UI_Region(HIT_MODAL, Rect(0, 0, CW, CH));
	card = RCentered(Rect(0, 0, CW, CH), WP(520), WP(470));
	card = ROffset(card, 0, WP(16) * (1 - k));
	art = Rect(card.x, card.y, card.w, card.w * 9 / 16);
	UI_Pic(Rect(card.x - card.w * 0.3f, card.y - card.h * 0.4f, card.w * 1.6f, card.h * 1.2f), "glow-accent", 0.25f);
	UI_NineSlice(card, WP(14), "rr-surface-grad", 1.0f);
	UI_Pic(art, ClipThumb(ps.clip.map, false), 1.0f);
	UI_NineSlice(card, WP(14), failed ? "rim-loss-soft" : "rim-accent", 0.6f);
	{
		float x = card.x + WP(24), y = art.y + art.h + WP(22), bw = card.w - WP(48);
		qwl_text_t kk = TLabel(WP(9), failed ? COL_LOSS : COL_ACCENT), t = THead(WP(18), COL_WHITE);
		const char *what = failed ? "COULDN'T PLAY THIS CLIP"
		                 : ps.state == QWL_CLIP_RESOLVING ? "FINDING THE DEMO"
		                 : ps.state == QWL_CLIP_DOWNLOADING ? va(ps.assets ? "FETCHING GAME ASSETS  %d%%" : "DOWNLOADING DEMO  %d%%", (int)(ps.progress * 100))
		                 : "STARTING REPLAY";
		kk.track = 0.35f;
		UI_TextAt(x, y, kk, what);
		UI_TextFit(x, y + WP(20), t, bw, UI_Upper(ps.clip.title));
		if (failed) {
			UI_ClipBegin(Rect(x, y + WP(48), bw, WP(40)));
			UI_Paragraph(x, y + WP(52), TBody(WP(12), COL_FG_2), bw, WP(17), ps.error);
			UI_ClipEnd();
		}
		else {
			qwl_rect_t bar = Rect(x, y + WP(56), bw, WP(6));
			UI_NineSlice(bar, WP(3), "rr-bg", 1.0f);
			if (ps.state == QWL_CLIP_DOWNLOADING && ps.progress > 0) {
				UI_NineSlice(Rect(bar.x, bar.y, max(WP(6), bar.w * ps.progress), bar.h), WP(3), "rr-accent", 1.0f);
			}
			else {
				// not measurable yet: a light travelling the track
				float u = (float)fmod(curtime * 0.8, 1.0);
				UI_ClipBegin(bar);
				UI_NineSlice(Rect(bar.x - bar.w * 0.3f + u * bar.w * 1.3f, bar.y, bar.w * 0.3f, bar.h), WP(3), "rr-accent", 1.0f);
				UI_ClipEnd();
			}
			UI_TextAt(x, y + WP(76), TBody(WP(11), COL_FG_DIM),
			          va("POV %s  -  %s  -  %s", ps.clip.perspective, ps.clip.map, FmtClock(ps.clip.end_s - ps.clip.start_s)));
		}
		UI_Button(HIT_CLIPCANCEL, Rect(card.x + card.w - WP(24) - WP(120), card.y + card.h - WP(58), WP(120), WP(38)), BTN_MUTED, failed ? "CLOSE" : "CANCEL", 0);
	}
	PopAlpha(a);
}

// The replay's controls are the screen itself now (Draw_Replay); kept for the
// engine's hook (cl_screen.c), which only calls it with the screen down.
void Menu_QWLeague_DrawOverlay(void)
{
}

// ---------------------------------------------------------------------------
// clip cards and the hand-off modal, on whichever page shows them

qbool Clips_Click(int id)
{
	if (id >= HIT_CLIP0 && id <= HIT_CLIP_LAST) {
		if (clip_hit[id - HIT_CLIP0].has_demo) { QWL_Clip_Play(&clip_hit[id - HIT_CLIP0]); S_LocalSound("misc/menu2.wav"); }
	}
	else if (id == HIT_CLPLAY) { QWL_Clip_Play(&clip_hit[0]); S_LocalSound("misc/menu2.wav"); }
	else if (id >= HIT_CLIPOWN0 && id <= HIT_CLIPOWN_LAST) Profile_Open(clip_hit[id - HIT_CLIPOWN0].owner);
	else if (id >= HIT_CLIPPOV0 && id <= HIT_CLIPPOV_LAST) Profile_Open(clip_hit[id - HIT_CLIPPOV0].perspective_user);
	else if (id == HIT_CLIPCANCEL) {
		if (QWL_Clip_Status().state == QWL_CLIP_FAILED) QWL_Clip_Dismiss();
		else QWL_Clip_Cancel();
		S_LocalSound("misc/menu3.wav");
	}
	else return false;
	return true;
}

qbool Clips_ModalKey(int key)
{
	qwl_clip_state_t cs = QWL_Clip_Status().state;
	if (cs != QWL_CLIP_RESOLVING && cs != QWL_CLIP_DOWNLOADING && cs != QWL_CLIP_STARTING && cs != QWL_CLIP_FAILED) return false;
	if (key == K_ESCAPE || key == K_BACKSPACE || (cs == QWL_CLIP_FAILED && key == K_ENTER)) Clips_Click(HIT_CLIPCANCEL);
	return true;
}

void Clips_Hover(int id)
{
	if (id >= HIT_CLIPOWN0 && id <= HIT_CLIPOWN_LAST) Prefetch_Player(clip_hit[id - HIT_CLIPOWN0].owner);
	else if (id >= HIT_CLIPPOV0 && id <= HIT_CLIPPOV_LAST) Prefetch_Player(clip_hit[id - HIT_CLIPPOV0].perspective_user);
}

// ---------------------------------------------------------------------------
// the page

static void Clips_Enter(void)
{
	clips_scroll = clips_scroll_to = 0;
}

static qbool Clips_PageClick(int id)
{
	if (id >= HIT_CLSORT0 && id <= HIT_CLSORT2) Clips_Filter(id - HIT_CLSORT0, clips_mode);
	else if (id >= HIT_CLMODE0 && id <= HIT_CLMODE7) Clips_Filter(clips_sort, id - HIT_CLMODE0);
	else if (id == HIT_CLFIND) { QWL_API_OpenSite("/recent"); S_LocalSound("misc/menu1.wav"); }
	else return false;
	return true;
}

static qbool Clips_Key(int key, wchar unichar)
{
	if (key == K_LEFTARROW || key == K_RIGHTARROW) {
		Clips_Filter(clips_sort, (clips_mode + (key == K_RIGHTARROW ? 1 : QWL_PROFILE_MODES)) % (QWL_PROFILE_MODES + 1));
		return true;
	}
	return false;
}

static void Clips_Scroll(float units)
{
	clips_scroll_to = Scroll_By(clips_scroll_to, units, clips_scroll_max);
}

static void Clips_Prefetch(void)
{
	static qwl_clips_t c;
	QWL_API_Clips(NULL, "new", "", &c);
}

static void Clips_Persist(qwl_persist_t *p)
{
	PERSIST(p, clips_sort);
	PERSIST(p, clips_mode);
}

const qwl_page_t page_clips = { .draw = Draw_Clips, .enter = Clips_Enter, .click = Clips_PageClick, .key = Clips_Key,
                                .scroll = Clips_Scroll, .prefetch = Clips_Prefetch, .persist = Clips_Persist };

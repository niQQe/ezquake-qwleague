/*
QWLeague screen — the bell's flyout: the notification feed (the web's bell
drawer), dropping from the top bar over whatever page is up. What asks
something of you comes first (NEEDS YOU), then the rest (ACTIVITY), newest
first: a tile in the kind's tone, the title, a line of detail, when and what
it's about. Opening it marks everything read (the rows that were new stay
lit while it's open); a row opens what it's about, its cross dismisses it.
Outside it, or ESC, closes it. qwl_mock_notes puts examples in (the dev
client shows them from the start).
*/

#include "qwl_menu.h"

#define NT_MOCK_N 7
#define NT_ROWS   (QWL_NOTIF_MAX + NT_MOCK_N)

enum {
	HIT_NT_SCRIM = QWL_HITS_NOTIFY, HIT_NT_PANEL,
	HIT_NT_ROW0, HIT_NT_ROW_LAST = HIT_NT_ROW0 + NT_ROWS - 1,
	HIT_NT_X0, HIT_NT_X_LAST = HIT_NT_X0 + NT_ROWS - 1
};

#define NT_W      WP(460)
#define NT_HEAD_H WP(62)
#define NT_SEC_H  WP(32)
#define NT_ROW_H  WP(80)
#define NT_ASK_H  WP(118)   // ...one that asks something: its button under it
#define NT_EMPTY_H WP(180)

enum { TONE_ACCENT, TONE_WIN, TONE_LOSS, TONE_GOLD, TONE_NEUTRAL };

// What each kind looks like (the web's NotificationsPanel FACE): its icon
// (NULL: a cross, drawn) and tone; `asks` when it wants something of you.
static const struct { const char *kind, *icon; int tone; qbool asks; } nt_faces[] = {
	{ "tournament_match_ready",        "icon-play",     TONE_ACCENT,  true  },
	{ "prac_match_ready",              "icon-play",     TONE_ACCENT,  true  },
	{ "clan_invite_needs_approval",    "icon-clans",    TONE_ACCENT,  true  },
	{ "tournament_sub_request",        "icon-clans",    TONE_ACCENT,  true  },
	{ "tournament_roster_change",      "icon-clans",    TONE_ACCENT,  false },
	{ "tournament_sub_decided",        "icon-clans",    TONE_WIN,     false },
	{ "tournament_match_scheduled",    "icon-schedule", TONE_WIN,     false },
	{ "prac_match_scheduled",          "icon-schedule", TONE_WIN,     false },
	{ "tournament_match_cancelled",    NULL,            TONE_LOSS,    false },
	{ "prac_cancelled",                NULL,            TONE_LOSS,    false },
	{ "tournament_challenge_declined", NULL,            TONE_LOSS,    false },
	{ "prac_challenge_declined",       NULL,            TONE_LOSS,    false },
	{ "tournament_challenge_expired",  "icon-schedule", TONE_NEUTRAL, false },
	{ "prac_challenge_expired",        "icon-schedule", TONE_NEUTRAL, false },
	{ "prac_aborted",                  NULL,            TONE_LOSS,    false },
	{ "match_invalidated",             "icon-restart",  TONE_GOLD,    false },
	{ "achievement_granted",           "icon-star",     TONE_GOLD,    false },
	{ "feedback",                      "icon-feedback", TONE_NEUTRAL, false },
	{ "socd_warning",                  "icon-flame",    TONE_LOSS,    false },
	{ "socd_flagged",                  "icon-flame",    TONE_LOSS,    false },
	{ "signup_needs_mapping",          "icon-profile",  TONE_NEUTRAL, false },
};

// The feed as the flyout shows it: the API's, the examples among it.
typedef struct {
	qwl_ladder_state_t state;
	char       error[96];
	int        count;
	qwl_notif_t items[NT_ROWS];
} nt_feed_t;

static qbool        nt_open;
static float        nt_k;                  // the drop: 0 shut .. 1 open
static qwl_scroll_t nt_scroll;
static int          nt_fresh[NT_ROWS];     // what was unread when it opened (lit while it's open)
static int          nt_fresh_n;
static qwl_notif_t   nt_row[NT_ROWS];       // row slot -> its notification (for clicks)
#ifdef QWL_HOT
static qbool        nt_mock = true;        // qwl_mock_notes: example notifications in (the dev client shows them)
#else
static qbool        nt_mock;               // qwl_mock_notes: example notifications in (dev)
#endif
static qwl_notif_t   nt_mocks[NT_MOCK_N];
static int          nt_mock_n = -1;        // -1: not made yet
static int          nt_mock_gen;           // bumped when an example changes

// ---------------------------------------------------------------------------
// the feed

static int Nt_Face(const char *kind)
{
	int i;
	for (i = 0; i < (int)(sizeof(nt_faces) / sizeof(nt_faces[0])); i++) if (!strcmp(nt_faces[i].kind, kind)) return i;
	return -1;
}

static color_t Nt_Tone(int face, int a)
{
	switch (face >= 0 ? nt_faces[face].tone : TONE_NEUTRAL) {
		case TONE_ACCENT: return QWL_RGB(QWL_HEX_ACCENT_HOT, a);
		case TONE_WIN:    return QWL_RGB(QWL_HEX_WIN, a);
		case TONE_LOSS:   return QWL_RGB(QWL_HEX_LOSS, a);
		case TONE_GOLD:   return QWL_RGB(QWL_HEX_WARN, a);
		default:          return QWL_RGB(QWL_HEX_FG_DIM, a);
	}
}

static qbool Nt_Asks(const qwl_notif_t *n)
{
	int f = Nt_Face(n->kind);
	return f >= 0 && nt_faces[f].asks;
}

// Examples of each look (qwl_mock_notes), timed from when they're made.
static void Nt_MockMake(void)
{
	static const struct { const char *kind, *title, *body, *tour; int ago, ahead; qbool read; } ex[NT_MOCK_N] = {
		{ "prac_match_ready", "Your practice lobby is open", "KOFF vs Suddendeath - 4on4, best of 3. Join before kickoff.", "", 120, 0, false },
		{ "tournament_match_scheduled", "Semifinal scheduled", "", "QWLeague Season 2", 1500, 26 * 3600, false },
		{ "achievement_granted", "Achievement unlocked: Ringpin", "", "", 3000, 0, false },
		{ "match_invalidated", "A match you played was invalidated", "An admin voided Black Book vs Hell Xpress on dm3: the server crashed mid-map. Your rating is restored.", "", 3 * 3600, 0, true },
		{ "prac_cancelled", "Practice cancelled", "Deathbound called off tonight's 2on2.", "", 7 * 3600, 0, true },
		{ "tournament_challenge_declined", "Challenge declined", "Ving can't make Thursday - propose another time.", "Duel Masters Weekly", 26 * 3600, 0, true },
		{ "feedback", "Your feedback was resolved", "Thanks - the scoreboard overlap at 4K is fixed.", "", 3 * 86400, 0, true },
	};
	double now = (double)time(NULL);
	int i;
	for (i = 0; i < NT_MOCK_N; i++) {
		qwl_notif_t *n = &nt_mocks[i];
		memset(n, 0, sizeof(*n));
		n->id = -1 - i;   // examples: negative ids, never sent to the server
		strlcpy(n->kind, ex[i].kind, sizeof(n->kind));
		strlcpy(n->title, ex[i].title, sizeof(n->title));
		strlcpy(n->body, ex[i].body, sizeof(n->body));
		strlcpy(n->tournament, ex[i].tour, sizeof(n->tournament));
		n->read = ex[i].read;
		n->created_at = now - ex[i].ago;
		n->scheduled_at = ex[i].ahead ? now + ex[i].ahead : 0;
	}
	nt_mock_n = NT_MOCK_N;
	nt_mock_gen++;
}

// The feed: what came back with the examples (when they're in), newest
// first. Rebuilt only when either changes.
static const nt_feed_t *Nt_Feed(void)
{
	static qwl_notifs_t snap;
	static nt_feed_t all;
	static int gen = -1, mock_gen = -1;
	int i, j;
	QWL_API_Notifs(&snap);
	if (nt_mock && nt_mock_n < 0) Nt_MockMake();
	if (snap.gen == gen && (nt_mock ? nt_mock_gen : -1) == mock_gen) return &all;
	gen = snap.gen;
	mock_gen = nt_mock ? nt_mock_gen : -1;
	all.state = snap.state;
	strlcpy(all.error, snap.error, sizeof(all.error));
	all.count = 0;
	if (nt_mock) for (i = 0; i < nt_mock_n; i++) all.items[all.count++] = nt_mocks[i];
	for (i = 0; i < snap.count; i++) all.items[all.count++] = snap.items[i];
	for (i = 1; i < all.count; i++) {
		qwl_notif_t t = all.items[i];
		for (j = i; j > 0 && all.items[j - 1].created_at < t.created_at; j--) all.items[j] = all.items[j - 1];
		all.items[j] = t;
	}
	return &all;
}

int Notify_Unread(void)
{
	const nt_feed_t *F = Nt_Feed();
	int i, n = 0;
	for (i = 0; i < F->count; i++) n += !F->items[i].read;
	return n;
}

static qbool Nt_Fresh(int id)
{
	int i;
	for (i = 0; i < nt_fresh_n; i++) if (nt_fresh[i] == id) return true;
	return false;
}

// Where a notification leads: in here, else on the web; `go` follows it.
// False when it leads nowhere.
static qbool Nt_Go(const qwl_notif_t *n, qbool go)
{
	const char *site = NULL;
	if (!strcmp(n->kind, "match_invalidated")) {
		if (n->match_id <= 0) return false;
		if (go) MatchReport_Open(n->match_id);
		return true;
	}
	if (!strcmp(n->kind, "achievement_granted")) {
		if (go) Page_Go(TAB_PROFILE);
		return true;
	}
	if (!strcmp(n->kind, "tournament_match_ready") || !strcmp(n->kind, "prac_match_ready"))
		site = n->session_id > 0 ? va("/match/%d", n->session_id) : "/play";   // the lobby: joining happens on the web
	else if (!strcmp(n->kind, "clan_invite_needs_approval") || !strcmp(n->kind, "tournament_sub_request") || !strcmp(n->kind, "tournament_roster_change"))
		site = n->tslug[0] ? va("/tournaments/%s/manage", n->tslug) : NULL;
	else if (!strncmp(n->kind, "tournament_", 11) && n->tslug[0]) {
		if (go) Tournament_Open(n->tslug, TOUR_TAB_FIXTURES);
		return true;
	}
	else if (!strncmp(n->kind, "prac_", 5)) {
		if (go) Page_Go(TAB_SCHEDULE);
		return true;
	}
	if (!site) return false;
	if (go) QWL_API_OpenSite(site);
	return true;
}

static float Nt_RowH(const qwl_notif_t *n)
{
	return Nt_Asks(n) && Nt_Go(n, false) ? NT_ASK_H : NT_ROW_H;
}

// What a row says under its title: a kickoff in your own time, else the body.
static const char *Nt_Body(const qwl_notif_t *n)
{
	if (n->scheduled_at > 0) return va("%s  -  your local time", FmtDate(n->scheduled_at, "%A %b %d, %H:%M"));
	if (!strcmp(n->kind, "achievement_granted") && !n->body[0]) return "Added to your profile.";
	if (strstr(n->kind, "_challenge_expired")) return "";   // the title says it all
	return n->body;
}

// Its meta line: when, and what it's about.
static const char *Nt_Meta(const qwl_notif_t *n)
{
	const char *about = n->tournament[0] ? UI_Upper(n->tournament) : !strncmp(n->kind, "prac_", 5) ? "PRACTICE" : "";
	return va("%s%s%s", FmtAgo(n->created_at), about[0] ? "  -  " : "", about);
}

// ---------------------------------------------------------------------------
// opening, closing

static void Nt_Open(void)
{
	const nt_feed_t *F = Nt_Feed();
	int i;
	qbool server = false;
	nt_fresh_n = 0;
	for (i = 0; i < F->count; i++) {
		if (F->items[i].read) continue;
		nt_fresh[nt_fresh_n++] = F->items[i].id;
		server |= F->items[i].id > 0;
	}
	if (server) QWL_API_NotifsRead();   // opening it is reading it (the web's drawer does the same)
	for (i = 0; i < nt_mock_n; i++) nt_mocks[i].read = true;
	nt_mock_gen++;
	nt_open = true;
	UI_ScrollReset(&nt_scroll);
}

void Notify_Toggle(void)
{
	if (nt_open) nt_open = false;
	else Nt_Open();
	S_LocalSound("misc/menu1.wav");
}

static void Nt_Dismiss(int id)
{
	int i;
	if (id > 0) {
		QWL_API_NotifDismiss(id);
		return;
	}
	for (i = 0; i < nt_mock_n && nt_mocks[i].id != id; i++) {}
	if (i == nt_mock_n) return;
	memmove(&nt_mocks[i], &nt_mocks[i + 1], (nt_mock_n - i - 1) * sizeof(nt_mocks[0]));
	nt_mock_n--;
	nt_mock_gen++;
}

// ---------------------------------------------------------------------------
// drawing

// A row: the tile in the kind's tone, the title, a line of detail, the meta
// line (and, for one that asks something, its button); the cross to dismiss
// it fades in under the pointer. (UI_Line ignores the overall alpha: the
// crosses carry theirs in their colour.)
static void Nt_Row(qwl_rect_t r, const qwl_notif_t *n, int slot)
{
	int f = Nt_Face(n->kind), id = HIT_NT_ROW0 + slot, xid = HIT_NT_X0 + slot;
	qbool fresh = Nt_Fresh(n->id), leads = Nt_Go(n, false);
	color_t tone = Nt_Tone(f, 255);
	float k = UI_EaseK(id, UI_Hover() == id || UI_Hover() == xid);
	qwl_rect_t tile = Rect(r.x + WP(12), r.y + WP(14), WP(40), WP(40)), x = Rect(r.x + r.w - WP(30), r.y + WP(8), WP(22), WP(22));
	float tx = tile.x + tile.w + WP(14), tw = x.x - WP(6) - tx;
	qwl_text_t tt = TS(F_DISPLAY, WP(14.5f), 0.01f, fresh ? COL_WHITE : COL_FG), bt = TBody(WP(12), COL_FG_2), mt = TLabel(WP(8.5f), COL_FG_DIM);
	const char *body = Nt_Body(n);
	mt.track = 0.25f;
	nt_row[slot] = *n;
	UI_Region(id, r);

	if (fresh) UI_NineSlice(r, WP(10), "rr-surface-row", 0.9f);
	UI_NineSlice(r, WP(10), "rr-surface-row-hot", (leads ? 0.85f : 0.4f) * k);
	if (fresh) UI_NineSliceTint(Rect(r.x, r.y + WP(16), WP(3), r.h - WP(32)), WP(1.5f), "rr-white", COL_ACCENT, 1.0f);

	UI_NineSliceTint(tile, WP(9), "rr-white", tone, 0.14f);
	UI_NineSliceTint(tile, WP(9), "rim-white", tone, 0.3f);
	if (f >= 0 && nt_faces[f].icon) UI_PicTint(RCentered(tile, WP(18), WP(18)), nt_faces[f].icon, tone, 1.0f);
	else {
		float cx = tile.x + tile.w / 2, cy = tile.y + tile.h / 2, d = WP(6);
		color_t c = Nt_Tone(f, (int)(255 * nt_k));
		UI_Line(cx - d, cy - d, cx + d, cy + d, WP(2), c);
		UI_Line(cx - d, cy + d, cx + d, cy - d, WP(2), c);
	}

	UI_TextFit(tx, r.y + WP(14), tt, tw, n->title);
	if (body[0]) UI_TextFit(tx, r.y + WP(35), bt, r.x + r.w - WP(14) - tx, body);
	UI_TextFit(tx, r.y + WP(56), mt, r.x + r.w - WP(14) - tx, Nt_Meta(n));
	if (Nt_Asks(n) && leads) {   // what it asks: a button (the row is the click), where it happens
		qwl_text_t bt2 = TLabel(WP(9), COL_WHITE), ht = TLabel(WP(8), COL_FG_DIM);
		const char *lab = strstr(n->kind, "_match_ready") ? "JOIN LOBBY" : "REVIEW";
		qwl_rect_t b = Rect(tx, r.y + WP(76), UI_TextWidth(bt2, lab) + WP(36), WP(28));
		bt2.track = 0.28f; ht.track = 0.25f;
		UI_NineSlice(b, WP(6), "rr-accent", 1.0f);
		UI_NineSlice(b, WP(6), "rr-accent-hot", k);
		UI_TextBox(b, bt2, HA_CENTER, VA_MIDDLE, lab);
		UI_TextAt(b.x + b.w + WP(12), b.y + b.h / 2 - UI_CapHeight(ht) / 2, ht, "OPENS ON THE WEB");
	}

	// dismiss: a cross, there all along but only seen under the pointer
	{
		float cx = x.x + x.w / 2, cy = x.y + x.h / 2, d = WP(4.5f);
		color_t c = QWL_RGB(UI_Hover() == xid ? 0xffffff : QWL_HEX_FG_DIM, (int)(255 * k * nt_k));
		if (UI_Hover() == xid) UI_NineSlice(x, WP(6), "rr-surface-hi", 1.0f);
		UI_Line(cx - d, cy - d, cx + d, cy + d, WP(1.6f), c);
		UI_Line(cx - d, cy + d, cx + d, cy - d, WP(1.6f), c);
		UI_Region(xid, x);
	}
}

// The panel's height for a feed: its head, each section's label and rows.
static float Nt_ContentH(const nt_feed_t *F, int *asks)
{
	int i;
	*asks = 0;
	for (i = 0; i < F->count; i++) *asks += Nt_Asks(&F->items[i]);
	if (!F->count) return NT_EMPTY_H;
	{
		float h = (*asks ? NT_SEC_H : 0) + (F->count > *asks ? NT_SEC_H : 0) + WP(8);
		for (i = 0; i < F->count; i++) h += Nt_RowH(&F->items[i]);
		return h;
	}
}

static void Nt_Empty(qwl_rect_t r, const nt_feed_t *F)
{
	qwl_text_t h = THead(WP(16), COL_FG_2), b = TBody(WP(12), COL_FG_DIM);
	qbool failed = F->state == QWL_LADDER_FAILED, loading = F->state != QWL_LADDER_READY && !failed;
	UI_PicTint(RCentered(Rect(r.x, r.y + WP(20), r.w, WP(50)), WP(30), WP(30)), "icon-bell", COL_FG_FAINT, 1.0f);
	UI_TextBox(Rect(r.x, r.y + WP(86), r.w, 0), h, HA_CENTER, VA_TOP, failed ? "COULDN'T LOAD THEM" : loading ? "LOADING..." : "ALL CAUGHT UP");
	UI_TextBox(Rect(r.x + WP(30), r.y + WP(86) + UI_CapHeight(h) + WP(14), r.w - WP(60), 0), b, HA_CENTER, VA_TOP,
	           failed ? F->error : "Lobbies opening, matches booked, unlocks and news from your tournaments land here.");
}

void Notify_Draw(float dt)
{
	const nt_feed_t *F;
	qwl_rect_t bell = Shell_Bell(), p, list;
	float o, content, y;
	int asks, sec, i, slot = 0;
	nt_k = UI_Ease(nt_k, nt_open ? 1.0f : 0.0f, dt, 16.0f);
	if (nt_k < 0.01f) return;
	F = Nt_Feed();
	content = Nt_ContentH(F, &asks);
	o = PushAlpha(nt_k);

	// everything outside it closes it; the page dims a little behind
	UI_Fill(Rect(0, BAR_H, CW, CH - BAR_H), QWL_RGB(QWL_HEX_BG, 110));
	UI_Region(HIT_NT_SCRIM, Rect(0, 0, CW, CH));

	// the panel, hanging under the bell, dropping into place
	p.w = NT_W;
	p.x = min(CW - WP(16) - NT_W, bell.x + bell.w / 2 - NT_W + WP(64));
	p.y = BAR_H + WP(8) - WP(12) * (1 - nt_k);
	p.h = min(NT_HEAD_H + content + WP(6), PAGE_BOTTOM - WP(16) - p.y);
	UI_Drop(p, WP(28), 0.85f);
	UI_Region(HIT_NT_PANEL, p);
	UI_NineSlice(p, WP(14), "rr-surface-grad", 1.0f);
	UI_NineSlice(p, WP(14), "rim-strong", 1.0f);
	UI_Fill(Rect(p.x + WP(14), p.y, p.w - WP(28), 2), COL_ACCENT);
	UI_Pic(Rect(p.x + p.w / 2 - WP(120), p.y - WP(8), WP(240), WP(16)), "glow-line", 0.8f);

	// its head: the title, how many are new
	{
		qwl_text_t t = THead(WP(17), COL_WHITE), nl = TLabel(WP(8.5f), COL_ACCENT_HOT);
		float tw;
		t.track = 0.06f; nl.track = 0.25f;
		tw = UI_TextAt(p.x + WP(20), p.y + WP(22), t, "NOTIFICATIONS");
		if (nt_fresh_n) {
			const char *s = va("%d NEW", nt_fresh_n);
			qwl_rect_t pill = Rect(p.x + WP(20) + tw + WP(12), p.y + WP(19), UI_TextWidth(nl, s) + WP(16), WP(19));
			UI_NineSlice(pill, WP(5), "rr-accent-dim", 1.0f);
			UI_TextBox(pill, nl, HA_CENTER, VA_MIDDLE, s);
		}
		UI_Fill(Rect(p.x + WP(14), p.y + NT_HEAD_H - 1, p.w - WP(28), 1), COL_RULE);
	}

	// the list: what asks something of you, then the rest
	list = Rect(p.x, p.y + NT_HEAD_H, p.w, p.h - NT_HEAD_H - WP(6));
	nt_scroll.max = max(0.0f, content - list.h);
	UI_ScrollStep(&nt_scroll, dt);
	UI_ClipBegin(list);
	y = list.y + WP(4) - nt_scroll.pos;
	if (!F->count) Nt_Empty(list, F);
	for (sec = 0; sec < 2; sec++) {
		int n = sec == 0 ? asks : F->count - asks;
		if (!n) continue;
		{
			qwl_text_t sl = TLabel(WP(8.5f), sec == 0 ? COL_ACCENT_HOT : COL_FG_DIM);
			sl.track = 0.32f;
			UI_TextAt(p.x + WP(20), y + WP(12), sl, va("%s  -  %d", sec == 0 ? "NEEDS YOU" : "ACTIVITY", n));
			y += NT_SEC_H;
		}
		for (i = 0; i < F->count; i++) {
			float rh = Nt_RowH(&F->items[i]);
			if (Nt_Asks(&F->items[i]) != (sec == 0)) continue;
			if (y + rh > list.y && y < list.y + list.h) Nt_Row(Rect(p.x + WP(8), y, p.w - WP(16), rh - WP(4)), &F->items[i], slot);
			slot++;
			y += rh;
		}
	}
	UI_ClipEnd();
	if (nt_scroll.pos < nt_scroll.max - 1) UI_Pic(Rect(p.x + WP(14), list.y + list.h - WP(36), p.w - WP(28), WP(36)), "shade-bottom", 0.9f);
	PopAlpha(o);
}

// ---------------------------------------------------------------------------
// input

// Open, it takes every click: outside it closes it.
qbool Notify_Click(int id)
{
	if (!nt_open) return false;
	if (id >= HIT_NT_X0 && id <= HIT_NT_X_LAST) {
		Nt_Dismiss(nt_row[id - HIT_NT_X0].id);
		S_LocalSound("misc/menu3.wav");
	}
	else if (id >= HIT_NT_ROW0 && id <= HIT_NT_ROW_LAST) {
		const qwl_notif_t *n = &nt_row[id - HIT_NT_ROW0];
		if (Nt_Go(n, false)) {
			nt_open = false;
			Nt_Go(n, true);
			S_LocalSound("misc/menu1.wav");
		}
	}
	else if (id != HIT_NT_PANEL) nt_open = false;   // the scrim, or anything under it
	return true;
}

// Open, it owns the keyboard: ESC closes it, the wheel and arrows scroll it.
qbool Notify_Key(int key)
{
	if (!nt_open) return false;
	switch (key) {
		case K_ESCAPE:
		case K_BACKSPACE:   nt_open = false; break;
		case K_MWHEELUP:    UI_ScrollBy(&nt_scroll, -120); break;
		case K_MWHEELDOWN:  UI_ScrollBy(&nt_scroll, 120); break;
		case K_UPARROW:     UI_ScrollBy(&nt_scroll, -60); break;
		case K_DOWNARROW:   UI_ScrollBy(&nt_scroll, 60); break;
		case K_MOUSE1:
		case K_MOUSE2:
		case '`':
		case '~':           return false;   // clicks come through Notify_Click; the console stays reachable
		default:            break;
	}
	return true;
}

// qwl_notify [0|1]: the flyout (dev: screenshots); qwl_mock_notes [0|1]: example notifications
qbool Notify_Command(const char *name)
{
	qbool on;
	if (!strcmp(name, "qwl_notify")) {
		on = Cmd_Argc() > 1 ? atoi(Cmd_Argv(1)) != 0 : !nt_open;
		if (on && !nt_open) Nt_Open();
		else if (!on) nt_open = false;
	}
	else if (!strcmp(name, "qwl_mock_notes")) {
		nt_mock = Cmd_Argc() > 1 ? atoi(Cmd_Argv(1)) != 0 : !nt_mock;
		nt_mock_n = -1;   // made afresh when next shown
	}
	else return false;
	return true;
}

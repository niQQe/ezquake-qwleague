/*
QWLeague screen — notifications, after Overwatch's: a panel that slides in
from the right edge over whatever page is up (the bell opens it), and toasts
for what arrives while you're elsewhere.

The panel is the feed (the web's bell drawer): what asks something of you
first (NEEDS YOU), then the rest (ACTIVITY), newest first — a tile in the
kind's tone, the title, its detail in full, when and what it's about.
Opening it marks everything read (the rows that were new stay lit while
it's open); a row opens what it's about, its cross dismisses it; outside
it, its close or ESC shuts it.

A toast drops in at the top right for each new one: its tile, title and
detail, its button when it asks something; it goes after a few seconds
(the pointer on it holds it), a line along its foot running down the time.

The site's broadcast (an admin's banner) lives here too: the footer becomes
it while it's up, and a new one toasts (Draw_SystemMessage, at the end).

qwl_mock_notes puts examples in (off by default, the dev client too);
qwl_toast <n> toasts the n-th example.
*/

#include "qwl_menu.h"

#define NT_MOCK_N 7
#define NT_ROWS   (QWL_NOTIF_MAX + NT_MOCK_N)

#define NT_TOASTS 3

enum {
	HIT_NT_SCRIM = QWL_HITS_NOTIFY, HIT_NT_PANEL, HIT_NT_CLOSE,
	HIT_NT_ROW0, HIT_NT_ROW_LAST = HIT_NT_ROW0 + NT_ROWS - 1,
	HIT_NT_X0, HIT_NT_X_LAST = HIT_NT_X0 + NT_ROWS - 1,
	HIT_NT_TOAST0, HIT_NT_TOAST_LAST = HIT_NT_TOAST0 + NT_TOASTS - 1,
	HIT_NT_TX0, HIT_NT_TX_LAST = HIT_NT_TX0 + NT_TOASTS - 1,
	HIT_NT_SMX, HIT_NT_SMTEXT                                  // the site's broadcast in the footer: its cross, its words (hover: all of them)
};

#define NT_SEC_H   WP(34)
#define NT_EMPTY_H WP(200)
#define NT_TEXT_W  (SIDE_W - WP(24) - WP(76) - WP(40))   // a row's text column: the panel less its margins, the tile, the cross
#define NT_BODY_LH WP(17)
#define NT_TOAST_W WP(390)
#define NT_TOAST_S 7.0                                 // a toast's seconds on screen (one that asks: twice)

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
	{ "friend_request",                "icon-friends",  TONE_ACCENT,  true  },   // (the client's own: a toast, never in the feed)
	{ "client_problem",                "icon-alert",    TONE_LOSS,    false },   // (the client's own: something it tried failed)
	{ "system_info",                   "icon-bell",     TONE_ACCENT,  false },   // (the site's broadcast, a new one: SysMsg_Watch)
	{ "system_warning",                "icon-alert",    TONE_GOLD,    false },
	{ "system_critical",               "icon-alert",    TONE_LOSS,    false },
};

// The feed as the panel shows it: the API's, the examples among it.
typedef struct {
	qwl_ladder_state_t state;
	char        error[QWL_ERROR_LEN];
	int         count;
	qwl_notif_t items[NT_ROWS];
	float       h[NT_ROWS];                // each row's height in the panel (its detail wraps)
} nt_feed_t;

TRANSIENT static qbool        nt_open;
TRANSIENT static float        nt_k;                  // the slide's timeline: 0 shut .. 1 open, linear (eased where it's drawn)
TRANSIENT static double       nt_t0 = -10;           // when it last opened (its content's entrance runs from it)
TRANSIENT static qwl_scroll_t nt_scroll;
TRANSIENT static int          nt_fresh[NT_ROWS];     // what was unread when it opened (lit while it's open)
TRANSIENT static int          nt_fresh_n;
TRANSIENT static qwl_notif_t  nt_row[NT_ROWS];       // row slot -> its notification, as drawn (the feed may rebuild before the click)
TRANSIENT static qbool        nt_mock;               // qwl_mock_notes: example notifications in (dev: off, the account's real ones show)
TRANSIENT static qwl_notif_t  nt_mocks[NT_MOCK_N];
TRANSIENT static int          nt_mock_n = -1;        // -1: not made yet
TRANSIENT static int          nt_mock_gen;           // bumped when an example changes
TRANSIENT static int          nt_known = -1;         // the newest id seen (-1: the feed's not in yet): newer ones toast

// A toast: the notification, when it came, how far in it is.
static struct { qwl_notif_t n; double t0; float k; qbool live; } nt_toasts[NT_TOASTS];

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

static qbool Nt_Fresh(int id)
{
	int i;
	for (i = 0; i < nt_fresh_n; i++) if (nt_fresh[i] == id) return true;
	return false;
}

// Where a notification leads: a page in here, else the web (NT_WEB), else nowhere.
typedef enum { NT_NOWHERE, NT_REPORT, NT_PROFILE, NT_TOURNAMENT, NT_SCHEDULE, NT_FRIENDS, NT_WEB } nt_dest_t;

static nt_dest_t Nt_Dest(const qwl_notif_t *n)
{
	if (!strcmp(n->kind, "match_invalidated")) return n->match_id > 0 ? NT_REPORT : NT_NOWHERE;
	if (!strcmp(n->kind, "achievement_granted")) return NT_PROFILE;
	if (!strcmp(n->kind, "friend_request")) return NT_FRIENDS;
	if (strstr(n->kind, "_match_ready")) return NT_WEB;   // the lobby: joining happens on the web
	if (!strcmp(n->kind, "clan_invite_needs_approval") || !strcmp(n->kind, "tournament_sub_request") || !strcmp(n->kind, "tournament_roster_change"))
		return n->tslug[0] ? NT_WEB : NT_NOWHERE;   // decided in the tournament's Manage
	if (!strncmp(n->kind, "tournament_", 11)) return n->tslug[0] ? NT_TOURNAMENT : NT_NOWHERE;
	if (!strncmp(n->kind, "prac_", 5)) return NT_SCHEDULE;
	return NT_NOWHERE;
}

static void Nt_Follow(const qwl_notif_t *n)
{
	switch (Nt_Dest(n)) {
		case NT_REPORT:     MatchReport_Open(n->match_id); break;
		case NT_PROFILE:    Page_Go(TAB_PROFILE); break;
		case NT_TOURNAMENT: Tournament_Open(n->tslug, TOUR_TAB_FIXTURES); break;
		case NT_SCHEDULE:   Page_Go(TAB_SCHEDULE); break;
		case NT_FRIENDS:    if (!Friends_IsOpen()) Friends_Toggle(); break;
		case NT_WEB:
			if (strstr(n->kind, "_match_ready")) QWL_API_OpenSite(n->session_id > 0 ? va("/match/%d", n->session_id) : "/play");
			else QWL_API_OpenSite(va("/tournaments/%s/manage", n->tslug));
			break;
		default: break;
	}
}

// One that asks something and can be acted on: it carries a button.
static qbool Nt_HasButton(const qwl_notif_t *n)
{
	return Nt_Asks(n) && Nt_Dest(n) != NT_NOWHERE;
}

static const char *Nt_ButtonLabel(const qwl_notif_t *n)
{
	return strstr(n->kind, "_match_ready") ? "JOIN LOBBY" : "REVIEW";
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

static qwl_text_t Nt_BodyText(void)
{
	return TBody(WP(12.5f), COL_FG_2);
}

// A row's height in the panel: the title, its detail wrapped, the meta
// line, its button.
static float Nt_RowH(const qwl_notif_t *n)
{
	const char *body = Nt_Body(n);
	float h = WP(16) + WP(22) + WP(20) + WP(16);   // padding, title, meta, padding
	if (body[0]) h += UI_ParagraphHeight(Nt_BodyText(), NT_TEXT_W, NT_BODY_LH, body) + WP(4);
	if (Nt_HasButton(n)) h += WP(42);
	return h;
}

// ---------------------------------------------------------------------------
// toasts

static void Nt_Toast(const qwl_notif_t *n)
{
	int i;
	for (i = NT_TOASTS - 1; i > 0; i--) nt_toasts[i] = nt_toasts[i - 1];   // the oldest goes
	nt_toasts[0].n = *n;
	nt_toasts[0].t0 = curtime;
	nt_toasts[0].k = 0;
	nt_toasts[0].live = true;
	UI_Sound(QWL_SND_NOTIFY);
}

// Someone asks to be your friend (qwl_friends.c sees it): a toast of its
// own, its button opening the friends.
void Notify_FriendRequest(const char *username)
{
	qwl_notif_t n;
	memset(&n, 0, sizeof(n));   // id 0: not the server's, never read or dismissed there
	strlcpy(n.kind, "friend_request", sizeof(n.kind));
	strlcpy(n.title, "Friend request", sizeof(n.title));
	snprintf(n.body, sizeof(n.body), "%s wants to be your friend.", username);
	n.created_at = (double)time(NULL);
	Nt_Toast(&n);
}

// Something the client tried failed out of sight (a search the server turned
// down while you're elsewhere): a toast saying what and why.
void Notify_Problem(const char *title, const char *why)
{
	qwl_notif_t n;
	memset(&n, 0, sizeof(n));   // id 0: the client's own, as a friend request's
	strlcpy(n.kind, "client_problem", sizeof(n.kind));
	strlcpy(n.title, title, sizeof(n.title));
	strlcpy(n.body, why, sizeof(n.body));
	n.created_at = (double)time(NULL);
	Nt_Toast(&n);
}

static double Nt_ToastLife(const qwl_notif_t *n)
{
	return Nt_HasButton(n) ? NT_TOAST_S * 2 : NT_TOAST_S;
}

// The feed: what came back with the examples (when they're in), newest
// first, each row measured. Rebuilt only when either changes; what's new
// since the last look (and unread) toasts, unless the panel's open.
static const nt_feed_t *Nt_Feed(void)
{
	static qwl_notifs_t snap;
	static nt_feed_t all;
	static int gen = -1, mock_gen = -1;
	int i, j, top = 0;
	QWL_API_Notifs(&snap);
	if (nt_mock && nt_mock_n < 0) Nt_MockMake();
	if (snap.gen == gen && (nt_mock ? nt_mock_gen : -1) == mock_gen) return &all;
	gen = snap.gen;
	mock_gen = nt_mock ? nt_mock_gen : -1;
	if (snap.state == QWL_LADDER_READY) {
		for (i = snap.count - 1; i >= 0; i--) {   // oldest first, so the newest ends on top
			const qwl_notif_t *n = &snap.items[i];
			top = max(top, n->id);
			if (nt_known >= 0 && n->id > nt_known && !n->read && !nt_open) Nt_Toast(n);
		}
		nt_known = max(nt_known, top);
	}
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
	for (i = 0; i < all.count; i++) all.h[i] = Nt_RowH(&all.items[i]);
	return &all;
}

int Notify_Unread(void)
{
	const nt_feed_t *F = Nt_Feed();
	int i, n = 0;
	for (i = 0; i < F->count; i++) n += !F->items[i].read;
	return n;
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
	for (i = 0; i < NT_TOASTS; i++) nt_toasts[i].live = false;   // they're all in here now
	nt_open = true;
	nt_t0 = UI_Now();
	UI_ScrollReset(&nt_scroll);
}

qbool Notify_IsOpen(void)
{
	return nt_open;
}

void Notify_Close(void)
{
	nt_open = false;
}

void Notify_Toggle(void)
{
	if (nt_open) nt_open = false;
	else {
		Friends_Close();   // one side panel at a time
		Nt_Open();
	}
	UI_Sound(QWL_SND_TICK);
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

// Read one (a toast followed), here and on the server.
static void Nt_Read(int id)
{
	int i;
	if (id > 0) {
		QWL_API_NotifRead(id);
		return;
	}
	if (!id) return;   // the client's own (a friend request's toast)
	for (i = 0; i < nt_mock_n; i++) if (nt_mocks[i].id == id) nt_mocks[i].read = true;
	nt_mock_gen++;
}

// ---------------------------------------------------------------------------
// drawing

// A notification's tile: rounded, washed in the kind's tone, its icon (or a
// cross, drawn: UI_Line ignores the overall alpha, so it carries `a` itself).
static void Nt_Tile(qwl_rect_t tile, const qwl_notif_t *n, float a)
{
	int f = Nt_Face(n->kind);
	color_t tone = Nt_Tone(f, 255);
	UI_NineSliceTint(tile, tile.w * 0.22f, "rr-white", tone, 0.14f);
	UI_NineSliceTint(tile, tile.w * 0.22f, "rim-white", tone, 0.3f);
	if (f >= 0 && nt_faces[f].icon) UI_PicTint(RCentered(tile, tile.w * 0.45f, tile.w * 0.45f), nt_faces[f].icon, tone, 1.0f);
	else {
		float cx = tile.x + tile.w / 2, cy = tile.y + tile.h / 2, d = tile.w * 0.15f;
		color_t c = Nt_Tone(f, (int)(255 * a));
		UI_Line(cx - d, cy - d, cx + d, cy + d, WP(2), c);
		UI_Line(cx - d, cy + d, cx + d, cy - d, WP(2), c);
	}
}

// A button that asks: the accent (and, with `hint`, where it happens).
static void Nt_Button(float x, float y, const qwl_notif_t *n, float k, qbool hint)
{
	qwl_text_t bt = TLabel(WP(9.5f), COL_WHITE), ht = TLabel(WP(8), COL_FG_DIM);
	const char *lab = Nt_ButtonLabel(n);
	qwl_rect_t b;
	bt.track = 0.28f; ht.track = 0.25f;
	b = Rect(x, y, UI_TextWidth(bt, lab) + WP(40), WP(30));
	UI_NineSlice(b, WP(6), "rr-accent", 1.0f);
	UI_NineSlice(b, WP(6), "rr-accent-hot", k);
	UI_TextBox(b, bt, HA_CENTER, VA_MIDDLE, lab);
	if (hint) UI_TextAt(b.x + b.w + WP(12), b.y + b.h / 2 - UI_CapHeight(ht) / 2, ht, "OPENS ON THE WEB");
}

// A row in the panel: the tile, the title, its detail in full, the meta
// line, its button; the cross to dismiss it fades in under the pointer.
// `a`: how far in it is (the entrance, the panel's fade).
static void Nt_Row(qwl_rect_t r, const qwl_notif_t *n, int slot, float a)
{
	int id = HIT_NT_ROW0 + slot, xid = HIT_NT_X0 + slot;
	qbool fresh = Nt_Fresh(n->id), leads = Nt_Dest(n) != NT_NOWHERE;
	float k = UI_EaseK(id, UI_Hover() == id || UI_Hover() == xid), tx = r.x + WP(76), y = r.y + WP(16);
	qwl_text_t tt = TS(F_DISPLAY, WP(15.5f), 0.01f, fresh ? COL_WHITE : COL_FG), mt = TLabel(WP(8.5f), COL_FG_DIM);
	const char *body = Nt_Body(n);
	UI_GrowBeginK(r, UI_Hover() == id || UI_Hover() == xid ? 1.0f : 0.0f);   // under the pointer all of it grows a little
	mt.track = 0.25f;
	nt_row[slot] = *n;
	UI_Region(id, r);

	if (fresh) UI_NineSlice(r, WP(10), "rr-surface-row", 0.9f);
	UI_NineSlice(r, WP(10), "rr-surface-row-hot", (leads ? 0.85f : 0.4f) * k);
	Nt_Tile(Rect(r.x + WP(16), r.y + WP(16), WP(44), WP(44)), n, a);

	UI_TextFit(tx, y, tt, NT_TEXT_W, n->title);
	y += WP(22);
	if (body[0]) y += UI_Paragraph(tx, y, Nt_BodyText(), NT_TEXT_W, NT_BODY_LH, body) + WP(4);
	UI_TextFit(tx, y + WP(4), mt, NT_TEXT_W, Nt_Meta(n));
	if (Nt_HasButton(n)) Nt_Button(tx, y + WP(26), n, k, true);
	Draw_Cross(Rect(r.x + r.w - WP(32), r.y + WP(10), WP(24), WP(24)), xid, k * a);
	UI_GrowEnd();
}

static void Nt_Empty(qwl_rect_t r, const nt_feed_t *F)
{
	qwl_text_t h = THead(WP(18), COL_FG_2), b = TBody(WP(12.5f), COL_FG_DIM);
	if (F->state != QWL_LADDER_READY) {
		Draw_Fetch(r, F->state, "NOTIFICATIONS", F->error);
		return;
	}
	UI_PicTint(RCentered(Rect(r.x, r.y + WP(30), r.w, WP(56)), WP(34), WP(34)), "icon-bell", COL_FG_FAINT, 1.0f);
	UI_TextBox(Rect(r.x, r.y + WP(104), r.w, 0), h, HA_CENTER, VA_TOP, "ALL CAUGHT UP");
	UI_TextBox(Rect(r.x + WP(50), r.y + WP(104) + UI_CapHeight(h) + WP(16), r.w - WP(100), 0), b, HA_CENTER, VA_TOP,
	           "Lobbies opening, matches booked, unlocks and news from your tournaments land here.");
}

// The panel (Draw_SidePanel): how many are new in its head; its rows follow
// it in, one after another.
static void Nt_Panel(const nt_feed_t *F, float dt)
{
	qwl_side_t side = { "INBOX", "NOTIFICATIONS", NULL, HIT_NT_SCRIM, HIT_NT_PANEL, HIT_NT_CLOSE };
	qwl_rect_t list;
	float content, y, t = SideClock(nt_t0), fade = min(1.0f, nt_k * 2), e, o;
	int asks = 0, sec, i, slot = 0;
	for (i = 0; i < F->count; i++) asks += Nt_Asks(&F->items[i]);
	content = F->count ? (asks ? NT_SEC_H : 0) + (F->count > asks ? NT_SEC_H : 0) + WP(12) : NT_EMPTY_H;
	for (i = 0; i < F->count; i++) content += F->h[i];

	side.sub = nt_fresh_n ? va("%d NEW  -  %d IN ALL", nt_fresh_n, F->count) : va("%d IN ALL", F->count);
	list = Draw_SidePanel(nt_k, nt_t0, &side);

	// the list: what asks something of you, then the rest
	nt_scroll.max = max(0.0f, content - list.h);
	UI_ScrollStep(&nt_scroll, dt);
	UI_ClipBegin(list);
	y = list.y + WP(6) - nt_scroll.pos;
	if (!F->count) Nt_Empty(list, F);
	for (sec = 0; sec < 2; sec++) {
		int n = sec == 0 ? asks : F->count - asks;
		qwl_text_t sl = TLabel(WP(9), sec == 0 ? COL_ACCENT_HOT : COL_FG_DIM);
		if (!n) continue;
		sl.track = 0.32f;
		e = Stagger(t, min(slot, 10) + 1, 0.04f, 0.4f);
		o = PushAlpha(e);
		UI_TextAt(list.x + WP(26) + WP(24) * (1 - e), y + WP(14), sl, va("%s  -  %d", sec == 0 ? "NEEDS YOU" : "ACTIVITY", n));
		PopAlpha(o);
		y += NT_SEC_H;
		for (i = 0; i < F->count; i++) {
			if (Nt_Asks(&F->items[i]) != (sec == 0)) continue;
			if (y + F->h[i] > list.y && y < list.y + list.h) {
				e = Stagger(t, min(slot, 10) + 2, 0.04f, 0.4f);
				o = PushAlpha(e);
				Nt_Row(Rect(list.x + WP(12) + WP(24) * (1 - e), y, list.w - WP(24), F->h[i] - WP(6)), &F->items[i], slot, e * fade);
				PopAlpha(o);
			}
			slot++;
			y += F->h[i];
		}
	}
	UI_ClipEnd();
	if (nt_scroll.pos < nt_scroll.max - 1) UI_Pic(Rect(list.x, list.y + list.h - WP(48), list.w, WP(48)), "shade-bottom", 0.9f);
}

// The toasts: at the top right under the bar, newest on top, each sliding
// in from the edge and out again, a line along its foot running down its time.
static void Nt_Toasts(float dt)
{
	float y = BAR_H + WP(16);
	int i;
	for (i = 0; i < NT_TOASTS; i++) {
		const qwl_notif_t *n = &nt_toasts[i].n;
		int id = HIT_NT_TOAST0 + i, xid = HIT_NT_TX0 + i;
		qbool hot = UI_Hover() == id || UI_Hover() == xid;
		const char *body;
		qwl_rect_t r;
		float k, e, life, left, o;
		if (!nt_toasts[i].live && nt_toasts[i].k < 0.01f) continue;
		life = (float)Nt_ToastLife(n);
		if (hot) nt_toasts[i].t0 += dt;   // the pointer on it stops its clock
		left = 1.0f - Clamp01((float)(curtime - nt_toasts[i].t0) / life);
		if (left <= 0) nt_toasts[i].live = false;
		nt_toasts[i].k = UI_Ease(nt_toasts[i].k, nt_toasts[i].live ? 1.0f : 0.0f, dt, 12.0f);
		e = EaseOutQuint(nt_toasts[i].k);
		body = Nt_Body(n);
		r = Rect(CW - WP(20) - NT_TOAST_W + (NT_TOAST_W + WP(40)) * (1 - e), y, NT_TOAST_W, Nt_HasButton(n) ? WP(134) : WP(94));
		k = UI_EaseK(id, hot);
		o = PushAlpha(e);
		UI_Drop(r, WP(24), 0.85f);
		UI_Region(id, r);
		UI_NineSlice(r, WP(12), "rr-surface-grad", 1.0f);
		UI_NineSlice(r, WP(12), "rr-surface-row-hot", 0.6f * k);
		UI_NineSliceTint(r, WP(12), "rim-white", Nt_Tone(Nt_Face(n->kind), 255), 0.35f + 0.3f * k);
		Nt_Tile(Rect(r.x + WP(16), r.y + WP(16), WP(42), WP(42)), n, e);
		{
			qwl_text_t tt = TS(F_DISPLAY, WP(15), 0.01f, COL_WHITE), kt = TLabel(WP(8), Nt_Tone(Nt_Face(n->kind), 255));
			float tx = r.x + WP(72), tw = r.x + r.w - WP(40) - tx;
			kt.track = 0.35f;
			UI_TextAt(tx, r.y + WP(15), kt, Nt_Asks(n) ? "NEEDS YOU" : !strcmp(n->kind, "client_problem") ? "PROBLEM" : !strncmp(n->kind, "system_", 7) ? "FROM QWLEAGUE" : "NEW");
			UI_TextFit(tx, r.y + WP(35), tt, tw, n->title);
			if (body[0]) UI_TextFit(tx, r.y + WP(58), Nt_BodyText(), tw + WP(24), body);
			if (Nt_HasButton(n)) Nt_Button(tx, r.y + WP(86), n, k, false);
		}
		// its time, running down along its foot
		UI_Fill(Rect(r.x + WP(12), r.y + r.h - 2, (r.w - WP(24)) * left, 2), Nt_Tone(Nt_Face(n->kind), 200));
		Draw_Cross(Rect(r.x + r.w - WP(32), r.y + WP(10), WP(22), WP(22)), xid, (0.4f + 0.6f * k) * e);
		PopAlpha(o);
		y += (r.h + WP(10)) * e;
	}
}

void Notify_Draw(float dt)
{
	const nt_feed_t *F = Nt_Feed();   // kept fresh on every page: the toasts come from it
	// the slide's timeline runs at a steady rate either way (a reversal
	// mid-slide carries on from where it is); the easing is in the drawing
	nt_k = nt_open ? min(1.0f, nt_k + dt / SIDE_OPEN_S) : max(0.0f, nt_k - dt / SIDE_SHUT_S);
	if (nt_k > 0) {
		float o = PushAlpha(min(1.0f, nt_k * 2));
		Nt_Panel(F, dt);
		PopAlpha(o);
	}
	else Nt_Toasts(dt);
}

// ---------------------------------------------------------------------------
// input

// The panel open, it takes every click (outside it: shut); else a toast's.
qbool Notify_Click(int id)
{
	if (id >= HIT_NT_TX0 && id <= HIT_NT_TX_LAST) {
		nt_toasts[id - HIT_NT_TX0].live = false;
		return true;
	}
	if (id >= HIT_NT_TOAST0 && id <= HIT_NT_TOAST_LAST) {
		const qwl_notif_t *n = &nt_toasts[id - HIT_NT_TOAST0].n;
		nt_toasts[id - HIT_NT_TOAST0].live = false;
		Nt_Read(n->id);
		if (Nt_Dest(n) != NT_NOWHERE) Nt_Follow(n);
		else if (n->id) Nt_Open();   // nowhere of its own: the panel, where it is (the client's own aren't there: just gone)
		UI_Sound(QWL_SND_TICK);
		return true;
	}
	if (!nt_open) return false;
	if (id >= HIT_NT_X0 && id <= HIT_NT_X_LAST) {
		Nt_Dismiss(nt_row[id - HIT_NT_X0].id);
		UI_Sound(QWL_SND_BACK);
	}
	else if (id >= HIT_NT_ROW0 && id <= HIT_NT_ROW_LAST) {
		const qwl_notif_t *n = &nt_row[id - HIT_NT_ROW0];
		if (Nt_Dest(n) != NT_NOWHERE) {
			nt_open = false;
			Nt_Follow(n);
			UI_Sound(QWL_SND_TICK);
		}
	}
	else if (id == HIT_NT_CLOSE) {
		nt_open = false;
		UI_Sound(QWL_SND_TICK);
	}
	else if (id != HIT_NT_PANEL) nt_open = false;   // the scrim, or anything under it
	return true;
}

// The panel open, it owns the keyboard: ESC shuts it, the wheel and arrows scroll it.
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

// qwl_notify [0|1]: the panel; qwl_toast <n>: toast the n-th example;
// qwl_mock_notes [0|1]: examples in the feed (dev: screenshots)
qbool Notify_Command(const char *name)
{
	if (!strcmp(name, "qwl_notify")) {
		qbool on = Cmd_Argc() > 1 ? atoi(Cmd_Argv(1)) != 0 : !nt_open;
		if (on && !nt_open) Nt_Open();
		else if (!on) nt_open = false;
	}
	else if (!strcmp(name, "qwl_toast")) {
		int i = Cmd_Argc() > 1 ? atoi(Cmd_Argv(1)) : 0;
		if (nt_mock_n < 0) Nt_MockMake();
		if (i >= 0 && i < nt_mock_n) Nt_Toast(&nt_mocks[i]);
	}
	else if (!strcmp(name, "qwl_mock_notes")) {
		nt_mock = Cmd_Argc() > 1 ? atoi(Cmd_Argv(1)) != 0 : !nt_mock;
		nt_mock_n = -1;   // made afresh when next shown
	}
	else return false;
	return true;
}

// ---------------------------------------------------------------------------
// the site's broadcast (an admin's banner: the web's SystemBanner)
//
// The web lays it along the top; here that would cover the nav, so the footer
// becomes it while it's up: the band in its level's colour, the level, the
// words (all of them under the pointer), a cross. A new one toasts too, once.
// Dismissed per message, as the web does: its id kept in the prefs, so an
// edited one (a new id) shows again.

#define SM_PREF  "sysmsg_dismissed"
#define SM_PULSE 2.4   // a critical one's light breathing this fast (radians a second)
#define SM_PILL_H 21   // the level on a pill of its colour this tall...
#define SM_PILL_X 9    // ...its words this far in

static const float sm_wash[] = { 0.86f, 0.82f, 0.72f };   // the band: the level's colour mixed into the ground this far off it (critical, loudest)

TRANSIENT static qwl_sysmsg_t sm;        // the snapshot (refreshed only when it changes)
TRANSIENT static int          sm_toasted;   // the message last toasted (once a run)

static const char *const sm_levels[] = { "NOTICE", "WARNING", "CRITICAL" };

static color_t SysMsg_Tone(qwl_sysmsg_level_t l)
{
	return l == QWL_SYSMSG_CRITICAL ? COL_LOSS : l == QWL_SYSMSG_WARNING ? QWL_RGB(QWL_HEX_WARN, 255) : COL_ACCENT;
}

static qbool SysMsg_Up(void)
{
	return sm.id > 0 && atoi(QWL_API_PrefGet(SM_PREF)) != sm.id;
}

// Each frame: the broadcast fetched; a new one (not dismissed, not yet said
// this run) toasts, signed in (the toasts are the signed-in screen's).
static void SysMsg_Watch(void)
{
	static const char *const kinds[] = { "system_info", "system_warning", "system_critical" };
	qwl_notif_t n;
	QWL_API_SystemMessage(&sm);
	if (!SysMsg_Up() || sm.id == sm_toasted || !QWL_API_SignedIn()) return;
	sm_toasted = sm.id;
	memset(&n, 0, sizeof(n));   // id 0: the client's own, never read or dismissed on the server
	strlcpy(n.kind, kinds[sm.level], sizeof(n.kind));
	strlcpy(n.title, sm.level == QWL_SYSMSG_CRITICAL ? "Critical notice" : sm.level == QWL_SYSMSG_WARNING ? "Warning" : "Announcement", sizeof(n.title));
	strlcpy(n.body, sm.text, sizeof(n.body));
	n.created_at = (double)time(NULL);
	Nt_Toast(&n);
}

qbool Draw_SystemMessage(qwl_rect_t band, float x, float right)
{
	color_t tone;
	qwl_text_t lt, mt = TBody(13, COL_WHITE);
	qwl_rect_t cross, pill;
	float cy = band.y + band.h / 2, pulse, tx;
	SysMsg_Watch();
	if (!SysMsg_Up()) return false;
	tone = SysMsg_Tone(sm.level);
	lt = TLabel(10, sm.level == QWL_SYSMSG_WARNING ? COL_INK : COL_WHITE);
	lt.track = 0.25f;
	pulse = sm.level == QWL_SYSMSG_CRITICAL ? 0.5f + 0.5f * (float)sin(curtime * SM_PULSE) : 0.5f;
	UI_Fill(band, ColorMix(tone, COL_BG, sm_wash[sm.level]));   // the band in its colour, solid
	pill = Rect(x, cy - SM_PILL_H / 2, UI_TextWidth(lt, sm_levels[sm.level]) + 2 * SM_PILL_X, SM_PILL_H);
	UI_BlendAdd();
	UI_PicTint(RInsetXY(pill, -24, -14), "glow-white", tone, 0.3f * pulse);   // its light (a critical one's breathing)
	UI_BlendNormal();
	UI_Card(pill, tone);
	UI_TextBox(pill, lt, HA_CENTER, VA_MIDDLE, sm_levels[sm.level]);
	tx = pill.x + pill.w + 14;
	cross = RCentered(Rect(right - 14, cy, 0, 0), 26, 26);
	UI_TextFit(tx, cy - UI_CapHeight(mt) / 2, mt, cross.x - 12 - tx, sm.text);
	UI_Region(HIT_NT_SMTEXT, Rect(tx, band.y, cross.x - 12 - tx, band.h));
	if (UI_Hover() == HIT_NT_SMTEXT) UI_Tooltip(sm.text);
	Draw_Cross(cross, HIT_NT_SMX, 1.0f);
	return true;
}

qbool SysMsg_Click(int id)
{
	if (id != HIT_NT_SMX) return false;
	if (sm.id > 0) QWL_API_PrefSet(SM_PREF, va("%d", sm.id));
	UI_Sound(QWL_SND_BACK);
	return true;
}

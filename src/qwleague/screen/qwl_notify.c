/*
QWLeague screen — notifications, after Overwatch's: a panel that slides in
from the right edge over whatever page is up (the bell opens it), and toasts
for what arrives while you're elsewhere.

The panel is the feed (the web's bell drawer): what asks something of you
first (NEEDS YOU), then the rest by day (TODAY, YESTERDAY, EARLIER), newest
first. Each is a card: a round badge in the kind's tone, what it's about
over the title, its detail in full; one that asks or is new is lit (its
badge solid in its tone) and a new one tagged. Nothing in a card moves.
Opening it marks everything read (the rows that were new stay lit while
it's open); a row opens what it's about, its cross dismisses it; outside
it, its close or ESC shuts it.

A toast drops in at the top right for each new one: the same card, lit,
its button when it asks something; it goes after a few seconds
(the pointer on it holds it), a line along its foot running down the time.

The site's broadcast (an admin's banner) lives here too: the footer becomes
it while it's up, and a new one toasts (Draw_SystemMessage, at the end).
And a custom game's word (the web's popups): an invite to you toasts (ACCEPT
joins the lobby, its cross declines), and a change of yours refused or your
removal from a lobby is said (Nt_WatchCustom).

qwl_mock_notes puts examples in (off by default, the dev client too);
qwl_toast <n> toasts the n-th example.
*/

#include "qwl_menu.h"
#include "qwl_update.h"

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

#define NT_SECS     4                                    // the panel's sections: what needs you, then today, yesterday, earlier
#define NT_SEC_H    WP(44)
#define NT_EMPTY_H  WP(220)
#define NT_GAP      WP(8)                                // between a section's cards
#define NT_PAD      WP(16)                               // a card's padding
#define NT_BADGE    WP(44)                               // ...its icon's round badge
#define NT_TEXT_X   (NT_PAD + NT_BADGE + WP(16))          // ...its text, this far in...
#define NT_TEXT_W   (SIDE_W - WP(24) - NT_TEXT_X - NT_PAD)   // ...this wide in the panel (its margins off)
#define NT_KICK_H   WP(19)                               // ...the kicker's line (the time, the cross at its end)
#define NT_TITLE_H  WP(25)                               // ...the title's
#define NT_BODY_LH  WP(17)                               // ...the detail's lines
#define NT_BTN_H    WP(30)                               // ...the button, under it all
#define NT_TOAST_W  WP(410)
#define NT_TOAST_S  7.0                                  // a toast's seconds on screen (one that asks: twice)
#define NT_INVITE_S 45.0                                 // ...an invite to a custom game
#define NT_WASH_A   0.12f                                // a lit card: its tone washed in from the right this strongly...
#define NT_WASH_W   0.5f                                 // ...across this much of it

enum { TONE_ACCENT, TONE_WIN, TONE_LOSS, TONE_GOLD, TONE_NEUTRAL };

// What each kind looks like (the web's NotificationsPanel FACE): what it's
// about (a card's kicker when no tournament names it), its icon (NULL: a
// cross, drawn) and tone; `asks` when it wants something of you.
static const struct { const char *kind, *label, *icon; int tone; qbool asks; } nt_faces[] = {
	{ "tournament_match_ready",        "TOURNAMENT",    "icon-play",     TONE_ACCENT,  true  },
	{ "tournament_challenge",          "TOURNAMENT",    "icon-schedule", TONE_ACCENT,  true  },   // (the client's own: yours to answer)
	{ "prac_match_ready",              "PRACTICE",      "icon-play",     TONE_ACCENT,  true  },
	{ "clan_invite_needs_approval",    "CLAN",          "icon-clans",    TONE_ACCENT,  true  },
	{ "tournament_sub_request",        "TOURNAMENT",    "icon-clans",    TONE_ACCENT,  true  },
	{ "tournament_roster_change",      "TOURNAMENT",    "icon-clans",    TONE_ACCENT,  false },
	{ "tournament_sub_decided",        "TOURNAMENT",    "icon-clans",    TONE_WIN,     false },
	{ "tournament_match_scheduled",    "TOURNAMENT",    "icon-schedule", TONE_WIN,     false },
	{ "prac_match_scheduled",          "PRACTICE",      "icon-schedule", TONE_WIN,     false },
	{ "tournament_match_cancelled",    "TOURNAMENT",    NULL,            TONE_LOSS,    false },
	{ "prac_cancelled",                "PRACTICE",      NULL,            TONE_LOSS,    false },
	{ "tournament_challenge_declined", "TOURNAMENT",    NULL,            TONE_LOSS,    false },
	{ "prac_challenge_declined",       "PRACTICE",      NULL,            TONE_LOSS,    false },
	{ "tournament_challenge_expired",  "TOURNAMENT",    "icon-schedule", TONE_NEUTRAL, false },
	{ "prac_challenge_expired",        "PRACTICE",      "icon-schedule", TONE_NEUTRAL, false },
	{ "prac_aborted",                  "PRACTICE",      NULL,            TONE_LOSS,    false },
	{ "match_invalidated",             "MATCH",         "icon-restart",  TONE_GOLD,    false },
	{ "match_comment",                 "MATCH",         "icon-feedback", TONE_NEUTRAL, false },
	{ "match_called_off",              "MATCH",         "icon-alert",    TONE_LOSS,    false },   // (told as it happens: no toast, Nt_Told)
	{ "match_forfeit",                 "MATCH",         "icon-alert",    TONE_GOLD,    false },
	{ "achievement_granted",           "ACHIEVEMENT",   "icon-star",     TONE_GOLD,    false },
	{ "feedback",                      "FEEDBACK",      "icon-feedback", TONE_NEUTRAL, false },
	{ "socd_warning",                  "FAIR PLAY",     "icon-flame",    TONE_LOSS,    false },
	{ "socd_flagged",                  "FAIR PLAY",     "icon-flame",    TONE_LOSS,    false },
	{ "signup_needs_mapping",          "ADMIN",         "icon-profile",  TONE_NEUTRAL, false },
	{ "friend_request",                "FRIENDS",       "icon-friends",  TONE_ACCENT,  true  },   // (the client's own: a toast, never in the feed)
	{ "dm",                            "MESSAGE",       "icon-feedback", TONE_ACCENT,  true  },   // (the client's own: a message)
	{ "custom_invite",                 "CUSTOM GAME",   "icon-users",    TONE_ACCENT,  true  },   // (the client's own: invited to a lobby)
	{ "client_problem",                "PROBLEM",       "icon-alert",    TONE_LOSS,    false },   // (the client's own: something it tried failed)
	{ "system_info",                   "FROM QWLEAGUE", "icon-bell",     TONE_ACCENT,  false },   // (the site's broadcast, a new one: SysMsg_Watch)
	{ "system_warning",                "FROM QWLEAGUE", "icon-alert",    TONE_GOLD,    false },
	{ "system_critical",               "FROM QWLEAGUE", "icon-alert",    TONE_LOSS,    false },
};

// The feed as the panel shows it: the API's, the examples among it.
typedef struct {
	qwl_ladder_state_t state;
	char        error[QWL_ERROR_LEN];
	int         count;
	qwl_notif_t items[NT_ROWS];
	float       h[NT_ROWS];                // each row's height in the panel (its detail wraps; the gap under it in)
	int         sec[NT_ROWS];              // ...its section (Nt_Section)
	int         per[NT_SECS];              // how many in each
	double      today, tomorrow;           // the day they're sorted by: its midnight, and the next (sorted again then)
} nt_feed_t;

TRANSIENT static qwl_sidepanel_t nt_side = { false, 0, -10 };   // the panel: open, its slide, its content's entrance, its scroll
TRANSIENT static int          nt_fresh[NT_ROWS];     // what was unread when it opened (lit while it's open)
TRANSIENT static int          nt_fresh_n;
TRANSIENT static const qwl_notif_t *nt_row[NT_ROWS]; // row slot -> its notification as drawn (in the feed: rebuilt only as a frame draws, after the click)
TRANSIENT static qbool        nt_mock;               // qwl_mock_notes: example notifications in (dev: off, the account's real ones show)
TRANSIENT static qwl_notif_t  nt_mocks[NT_MOCK_N];
TRANSIENT static int          nt_mock_n = -1;        // -1: not made yet
TRANSIENT static int          nt_mock_gen;           // bumped when an example changes
TRANSIENT static int          nt_known = -1;         // the newest id seen (-1: the feed's not in yet): newer ones toast
TRANSIENT static qwl_notifs_t nt_snap;               // the API's feed (QWL_API_Notifs copies only what's newer)...
TRANSIENT static nt_feed_t    nt_feed;               // ...and the panel's, built from it
TRANSIENT static int          nt_seen[2] = { -1, -1 };   // ...as of these (Side_Changed)

// A toast: the notification, when it came, how far in it is.
TRANSIENT static struct { qwl_notif_t n; double t0; float k; qbool live; } nt_toasts[NT_TOASTS];

// ---------------------------------------------------------------------------
// the feed

static int Nt_Face(const char *kind)
{
	int i;
	for (i = 0; i < (int)(sizeof(nt_faces) / sizeof(nt_faces[0])); i++) if (!strcmp(nt_faces[i].kind, kind)) return i;
	return -1;
}

static unsigned Nt_ToneHex(int face)
{
	switch (face >= 0 ? nt_faces[face].tone : TONE_NEUTRAL) {
		case TONE_ACCENT: return QWL_HEX_ACCENT_HOT;
		case TONE_WIN:    return QWL_HEX_WIN;
		case TONE_LOSS:   return QWL_HEX_LOSS;
		case TONE_GOLD:   return QWL_HEX_WARN;
		default:          return QWL_HEX_FG_DIM;
	}
}

static color_t Nt_Tone(int face, int a)
{
	return QWL_RGB(Nt_ToneHex(face), a);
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
typedef enum {
	NT_NOWHERE, NT_REPORT, NT_COMMENTS, NT_PROFILE, NT_TOURNAMENT, NT_SCHEDULE, NT_FRIENDS, NT_CHAT, NT_CUSTOM, NT_LOBBY, NT_WEB
} nt_dest_t;

static nt_dest_t Nt_Dest(const qwl_notif_t *n)
{
	if (!strcmp(n->kind, "match_invalidated")) return n->match_id > 0 ? NT_REPORT : NT_NOWHERE;
	if (!strcmp(n->kind, "match_comment")) return n->match_id > 0 ? NT_COMMENTS : NT_NOWHERE;
	if (!strcmp(n->kind, "achievement_granted")) return NT_PROFILE;
	if (!strcmp(n->kind, "friend_request")) return NT_FRIENDS;
	if (!strcmp(n->kind, "dm")) return n->peer_id ? NT_CHAT : NT_NOWHERE;
	if (!strcmp(n->kind, "custom_invite")) return n->invite_id ? NT_CUSTOM : NT_NOWHERE;
	if (strstr(n->kind, "_match_ready")) return n->session_id > 0 ? NT_LOBBY : NT_NOWHERE;   // the lobby, joined here
	if (!strcmp(n->kind, "clan_invite_needs_approval") || !strcmp(n->kind, "tournament_sub_request") || !strcmp(n->kind, "tournament_roster_change"))
		return n->tslug[0] ? NT_WEB : NT_NOWHERE;   // decided in the tournament's Manage
	if (!strncmp(n->kind, "tournament_", 11)) return n->tslug[0] ? NT_TOURNAMENT : NT_NOWHERE;
	if (!strncmp(n->kind, "prac_", 5)) return NT_SCHEDULE;
	return NT_NOWHERE;
}

static void Nt_Follow(const qwl_notif_t *n)
{
	switch (Nt_Dest(n)) {
		case NT_REPORT:     Page_Open(TAB_MATCH, va("%d", n->match_id)); break;
		case NT_COMMENTS:   Page_Open(TAB_MATCH, va("%d comments", n->match_id)); break;
		case NT_PROFILE:    Page_Go(TAB_PROFILE); break;
		case NT_TOURNAMENT:   // (a challenge to you: INFORMATION, where YOUR MATCHES answers it)
			if (!strcmp(n->kind, "tournament_challenge")) Page_Open(TAB_TOURN, va("%s information", n->tslug));
			else Page_Open(TAB_TOURN, va("%s fixtures", n->tslug));
			break;
		case NT_LOBBY:      QWL_API_LobbyJoin(n->session_id); break;   // (the match flow comes up once you're in)
		case NT_SCHEDULE:   Page_Go(TAB_SCHEDULE); break;
		case NT_FRIENDS:    if (!Friends_IsOpen()) Friends_Toggle(); break;
		case NT_CHAT:       Friends_OpenChat(n->peer_id, n->title); break;
		case NT_CUSTOM:     QWL_API_CustomAccept(n->invite_id); Page_Go(TAB_PLAY); break;   // in: PLAY is the lobby once it's yours
		case NT_WEB:        QWL_API_OpenSite(va("/tournaments/%s/manage", n->tslug)); break;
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
	if (!strcmp(n->kind, "dm")) return "REPLY";
	if (!strcmp(n->kind, "custom_invite")) return "ACCEPT";
	if (!strcmp(n->kind, "tournament_challenge")) return "RESPOND";
	return strstr(n->kind, "_match_ready") ? "JOIN LOBBY" : "REVIEW";
}

// What a card says under its title: a kickoff in your own time, else the body.
static const char *Nt_Body(const qwl_notif_t *n)
{
	if (n->scheduled_at > 0) return va("%s  -  your local time", FmtDate(n->scheduled_at, "%A %b %d, %H:%M"));
	if (!strcmp(n->kind, "achievement_granted") && !n->body[0]) return "Added to your profile.";
	if (strstr(n->kind, "_challenge_expired")) return "";   // the title says it all
	return n->body;
}

// Its kicker, over the title: the tournament it's from, else what it's about.
static const char *Nt_About(const qwl_notif_t *n)
{
	int f = Nt_Face(n->kind);
	return n->tournament[0] ? n->tournament : f >= 0 ? nt_faces[f].label : "";
}

static qwl_text_t Nt_BodyText(void)
{
	return TBody(WP(12.5f), COL_FG_2);
}

// A card's height: the kicker, the title, its detail (wrapped in the panel,
// one line on a toast), its button; never shorter than its badge.
static float Nt_CardH(const qwl_notif_t *n, qbool wrap)
{
	const char *body = Nt_Body(n);
	float h = NT_KICK_H + NT_TITLE_H;
	if (body[0]) h += wrap ? UI_ParagraphHeight(Nt_BodyText(), NT_TEXT_W, NT_BODY_LH, body) : NT_BODY_LH;
	if (Nt_HasButton(n)) h += WP(12) + NT_BTN_H;
	return max(h, NT_BADGE) + 2 * NT_PAD;
}

#define NT_DAYS_MAX 3650   // (a date further back, or none a number: this many days, an int whatever the server sent)

// How many days before `today` (its midnight) `when` was, by your calendar:
// 0 today, 1 yesterday... (NT_DAYS_MAX at most)
static int Nt_DaysAgo(double when, double today)
{
	double days;
	if (when >= today) return 0;
	days = ceil((today - when) / 86400);
	return days <= NT_DAYS_MAX ? (int)days : NT_DAYS_MAX;   // (NaN too: the comparison's false)
}

// Its section: what asks something of you, else when it came (today,
// yesterday, earlier).
static int Nt_Section(const qwl_notif_t *n, double today)
{
	int days = Nt_DaysAgo(n->created_at, today);
	if (Nt_Asks(n)) return 0;
	return 1 + min(days, 2);
}

// When it came, by the same calendar: today's how long ago, then YESTERDAY,
// the days, after a week the date.
static const char *Nt_When(double when, double today)
{
	int days = Nt_DaysAgo(when, today);
	if (!days) return FmtAgo(when);
	if (days == 1) return "YESTERDAY";
	return days < 7 ? va("%d DAYS AGO", days) : FmtDate(when, "%b %d");
}

// The midnight `ahead` days from today's, by your calendar.
static double Nt_Midnight(int ahead)
{
	struct tm t;
	LocalTm(time(NULL), &t);
	t.tm_mday += ahead;
	t.tm_hour = t.tm_min = t.tm_sec = 0;
	t.tm_isdst = -1;
	return (double)mktime(&t);
}

// ---------------------------------------------------------------------------
// toasts

// A notification the client tells as it happens on a screen of its own (a
// match called off, a forfeit: qwl_match_outcome.c, VICTORY / DEFEAT): in
// the bell, never toasted over it.
static qbool Nt_Told(const qwl_notif_t *n)
{
	return !strcmp(n->kind, "match_called_off") || !strcmp(n->kind, "match_forfeit");
}

static void Nt_Toast(const qwl_notif_t *n)
{
	int i;
	for (i = NT_TOASTS - 1; i > 0; i--) nt_toasts[i] = nt_toasts[i - 1];   // the oldest goes
	nt_toasts[0].n = *n;
	nt_toasts[0].t0 = curtime;
	nt_toasts[0].k = 0;
	nt_toasts[0].live = true;
	Sound_Play(!strcmp(n->kind, "dm") ? QWL_SND_DM : QWL_SND_NOTIFY);   // a friend's message: its own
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

// A friend's message you can't see: a toast with their words, REPLY opening
// the conversation.
void Notify_Message(int peer_id, const char *name, const char *text)
{
	qwl_notif_t n;
	memset(&n, 0, sizeof(n));   // id 0: the client's own, as a friend request's
	strlcpy(n.kind, "dm", sizeof(n.kind));
	strlcpy(n.title, name, sizeof(n.title));
	strlcpy(n.body, text, sizeof(n.body));   // (the list's last words: cut on a character already, and shorter)
	n.peer_id = peer_id;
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
	if (!strcmp(n->kind, "custom_invite")) return NT_INVITE_S;
	return Nt_HasButton(n) ? NT_TOAST_S * 2 : NT_TOAST_S;
}

// Invited to someone's custom game: a toast that says who and to what, its
// button joining the lobby, its cross declining (the invite's still open
// when it just runs out, as the web's).
static void Nt_CustomInvite(int invite_id, const char *from, const char *mode)
{
	qwl_notif_t n;
	memset(&n, 0, sizeof(n));   // id 0: the client's own, as a friend request's
	strlcpy(n.kind, "custom_invite", sizeof(n.kind));
	snprintf(n.title, sizeof(n.title), "%s invited you", from);   // (cut: a long name, for a title)
	snprintf(n.body, sizeof(n.body), "A Custom game - %s. Private, unranked.", UI_Upper(mode));
	n.invite_id = invite_id;
	n.created_at = (double)time(NULL);
	Nt_Toast(&n);
}

// A custom game's word, whatever page is up (the web's popups): an invite to
// you toasted once (each new one, while you're in no lobby of your own: the
// oldest first, so the newest lands on top); a change of yours refused, and
// your being taken out of a lobby, said. A tournament challenge waiting on
// your team, toasted once the same way.
#define NT_SEEN (QWL_CL_PENDING * 2)
typedef struct { int id[NT_SEEN]; int n; } nt_seen_t;   // ids toasted already, oldest first
TRANSIENT static nt_seen_t nt_seen_invites, nt_seen_challenges;
TRANSIENT static int nt_cl_error_gen = -1, nt_cl_removed_gen = -1;   // the outcome's, as last said (-1: not yet read)
TRANSIENT static qwl_cl_pends_t nt_pends;
TRANSIENT static qwl_custom_t   nt_lobby;
TRANSIENT static qwl_tinbox_t   nt_tinbox;

// Whether id was toasted already; it's noted as toasted now (the oldest
// forgotten when the list is full).
static qbool Nt_Seen(nt_seen_t *s, int id)
{
	int i;
	for (i = 0; i < s->n; i++) if (s->id[i] == id) return true;
	if (s->n == NT_SEEN) {
		memmove(s->id, s->id + 1, (NT_SEEN - 1) * sizeof(s->id[0]));
		s->n--;
	}
	s->id[s->n++] = id;
	return false;
}

// Challenged in a tournament: a toast that says by whom and for when, its
// button opening the tournament, where YOUR MATCHES answers it.
static void Nt_Challenge(const qwl_tinvite_t *v)
{
	qwl_notif_t n;
	memset(&n, 0, sizeof(n));   // id 0: the client's own
	strlcpy(n.kind, "tournament_challenge", sizeof(n.kind));
	snprintf(n.title, sizeof(n.title), "%s challenged you", v->from[0] ? v->from : v->by);
	strlcpy(n.tournament, v->tournament, sizeof(n.tournament));
	strlcpy(n.tslug, v->tslug, sizeof(n.tslug));
	n.scheduled_at = v->kickoff;
	n.created_at = (double)time(NULL);
	Nt_Toast(&n);
}

// A match's lobby you asked to join and were refused (it's let go at once,
// so nothing of the match's says it): why, toasted once.
TRANSIENT static qwl_mm_t nt_mm;                  // the matchmaking snapshot's copy...
TRANSIENT static char     nt_lobby_said[QWL_ERROR_LEN];   // ...and the refusal last toasted
static void Nt_WatchLobby(void)
{
	QWL_API_Matchmaking(&nt_mm);
	if (nt_mm.phase == QWL_MM_MATCH || !nt_mm.error_join || !nt_mm.error[0]) { nt_lobby_said[0] = '\0'; return; }
	if (!strcmp(nt_lobby_said, nt_mm.error)) return;
	strlcpy(nt_lobby_said, nt_mm.error, sizeof(nt_lobby_said));
	Notify_Problem("Lobby", nt_mm.error);
}

static void Nt_WatchChallenges(void)
{
	int i;
	QWL_API_TChallenges(&nt_tinbox);
	for (i = nt_tinbox.count - 1; i >= 0; i--) if (!Nt_Seen(&nt_seen_challenges, nt_tinbox.items[i].id)) Nt_Challenge(&nt_tinbox.items[i]);
}

static void Nt_WatchCustom(void)
{
	qwl_cl_outcome_t o = QWL_API_CustomOutcome();
	int i;
	QWL_API_Custom(&nt_lobby);
	QWL_API_CustomInvites(&nt_pends);
	for (i = nt_pends.count - 1; i >= 0; i--) {
		const qwl_cl_pend_t *v = &nt_pends.items[i];
		if (!Nt_Seen(&nt_seen_invites, v->id) && nt_lobby.status == QWL_CL_NONE) Nt_CustomInvite(v->id, v->from, v->mode);
	}
	if (nt_cl_error_gen >= 0 && o.act.error_gen != nt_cl_error_gen && o.act.error[0]) Notify_Problem("Custom game", o.act.error);
	nt_cl_error_gen = o.act.error_gen;
	if (nt_cl_removed_gen >= 0 && o.removed_gen != nt_cl_removed_gen)
		Notify_Problem("Custom game",
		               !strcmp(o.removed, "closed") ? "The captain closed the Custom game." : "You were removed from the Custom game.");
	nt_cl_removed_gen = o.removed_gen;
}

// A build that doesn't update itself and isn't the newest release: said when
// that's known, and again each time you come into a lobby or a match, where
// the others may be on another version. (After Nt_WatchLobby and
// Nt_WatchCustom: their snapshots.)
TRANSIENT static char  nt_build_said[41];   // the release last warned about...
TRANSIENT static qbool nt_build_in;         // ...whether you were in a lobby or a match
static void Nt_WatchBuild(void)
{
	qwl_update_status_t st;
	qbool in = nt_lobby.status != QWL_CL_NONE || nt_mm.phase == QWL_MM_MATCH, came = in && !nt_build_in;
	QWL_Update_Status(&st);
	nt_build_in = in;
	if (st.other[0] && (came || strcmp(st.other, nt_build_said))) {
		Notify_Problem("This build isn't the newest release",
		               va("%s is out, and this build doesn't update itself. The others may be on another version.", st.other));
	}
	strlcpy(nt_build_said, st.other, sizeof(nt_build_said));
}

// The feed: what came back with the examples (when they're in), newest
// first, each row measured. Rebuilt only when either changes or the day
// does (its sections are by day); what's new since the last look (and
// unread) toasts, unless the panel's open.
static const nt_feed_t *Nt_Feed(void)
{
	nt_feed_t *all = &nt_feed;
	const qwl_notifs_t *snap = &nt_snap;
	int i, j, top = 0;
	QWL_API_Notifs(&nt_snap);
	if (nt_mock && nt_mock_n < 0) Nt_MockMake();
	if (!Side_Changed(nt_seen, snap->gen, nt_mock, nt_mock_gen) && (double)time(NULL) < all->tomorrow) return all;
	if (snap->state == QWL_LADDER_READY) {
		for (i = snap->count - 1; i >= 0; i--) {   // oldest first, so the newest ends on top
			const qwl_notif_t *n = &snap->items[i];
			top = max(top, n->id);
			if (nt_known >= 0 && n->id > nt_known && !n->read && !nt_side.open && !Nt_Told(n)) Nt_Toast(n);
		}
		nt_known = max(nt_known, top);
	}
	all->state = snap->state;
	strlcpy(all->error, snap->error, sizeof(all->error));
	all->count = 0;
	if (nt_mock) for (i = 0; i < nt_mock_n; i++) all->items[all->count++] = nt_mocks[i];
	for (i = 0; i < snap->count; i++) all->items[all->count++] = snap->items[i];
	for (i = 1; i < all->count; i++) {
		qwl_notif_t t = all->items[i];
		for (j = i; j > 0 && all->items[j - 1].created_at < t.created_at; j--) all->items[j] = all->items[j - 1];
		all->items[j] = t;
	}
	memset(all->per, 0, sizeof(all->per));
	all->today = Nt_Midnight(0);
	all->tomorrow = Nt_Midnight(1);
	for (i = 0; i < all->count; i++) {
		all->h[i] = Nt_CardH(&all->items[i], true) + NT_GAP;
		all->sec[i] = Nt_Section(&all->items[i], all->today);
		all->per[all->sec[i]]++;
	}
	return all;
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
	Side_Open(&nt_side);
}

qbool Notify_IsOpen(void)
{
	return nt_side.open;
}

void Notify_Close(void)
{
	nt_side.open = false;
}

void Notify_Toggle(void)
{
	if (nt_side.open) nt_side.open = false;
	else {
		Friends_Close();   // one side panel at a time
		Nt_Open();
	}
	Sound_Play(QWL_SND_TICK);
}

static void Nt_Dismiss(int id)
{
	int i;
	if (id > 0) {
		QWL_API_NotifDismiss(id);
		return;
	}
	for (i = 0; i < nt_mock_n && nt_mocks[i].id != id; i++) {}
	Side_MockDrop(nt_mocks, &nt_mock_n, sizeof(nt_mocks[0]), i, &nt_mock_gen);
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

// The kind's mark at `m`: its icon, or (none) a cross, drawn, in `hex`.
static void Nt_Icon(qwl_rect_t m, int f, unsigned hex)
{
	if (f >= 0 && f < (int)(sizeof(nt_faces) / sizeof(nt_faces[0])) && nt_faces[f].icon) UI_PicTint(m, nt_faces[f].icon, QWL_RGB(hex, 255), 1.0f);
	else {
		float cx = m.x + m.w / 2, cy = m.y + m.h / 2, d = m.w * 0.3f;
		color_t lc = QWL_RGB(hex, 255);
		UI_Line(cx - d, cy - d, cx + d, cy + d, WP(2.2f), lc);
		UI_Line(cx - d, cy + d, cx + d, cy - d, WP(2.2f), lc);
	}
}

// A card, the panel's rows' and the toasts': a solid box in `fill`; its
// round badge at the top left (lit: solid in the kind's tone, its icon
// white; else deep, the icon in the tone); lit, the tone washed in from its
// right end. Nothing in it moves.
static void Nt_Card(qwl_rect_t r, color_t fill, const qwl_notif_t *n, qbool lit)
{
	int f = Nt_Face(n->kind);
	color_t tone = Nt_Tone(f, 255);
	float cx = r.x + NT_PAD + NT_BADGE / 2, cy = r.y + NT_PAD + NT_BADGE / 2;
	UI_Box(r, fill);
	if (lit) UI_WashRight(RInset(r, 1), QWL_RADIUS_SOFT, tone, NT_WASH_A, r.w * NT_WASH_W);
	UI_Circle(cx, cy, NT_BADGE / 2, lit ? tone : ColorMix(tone, COL_ROW, 0.8f));
	Nt_Icon(RCentered(Rect(cx, cy, 0, 0), NT_BADGE * 0.44f, NT_BADGE * 0.44f), f, lit ? HEX_WHITE : Nt_ToneHex(f));
}

// A card's words right of its badge: what it's about in its tone, and when
// (`when`, or none) after it, short of `end` (what's at its right); the title
// (`bright`: white); its detail (wrapped in the panel, one line on a toast).
// Returns where its button goes.
static float Nt_Words(qwl_rect_t r, const qwl_notif_t *n, const char *kick, const char *when, float end, qbool wrap, qbool bright)
{
	qwl_text_t kt = TLabel(WP(8.5f), Nt_Tone(Nt_Face(n->kind), 255)), wt = TLabel(WP(8.5f), COL_FG_DIM);
	qwl_text_t tt = TS(F_DISPLAY, WP(17), 0.01f, bright ? COL_WHITE : COL_FG);
	float x = r.x + NT_TEXT_X, w = r.x + r.w - NT_PAD - x, y = r.y + NT_PAD, kw;
	const char *body = Nt_Body(n);
	kt.track = 0.3f; wt.track = 0.25f;
	if (when) {
		float room;
		when = va("  -  %s", when);
		room = end - WP(12) - x - UI_TextWidth(wt, when);   // (the kicker's, left of when)
		kw = UI_TextWidth(kt, kick);
		kw = min(kw, room);
		UI_TextFit(x, y + WP(2), kt, kw, kick);
		UI_TextAt(x + kw, y + WP(2), wt, when);
	}
	else UI_TextFit(x, y + WP(2), kt, end - WP(12) - x, kick);
	y += NT_KICK_H;
	UI_TextFit(x, y, tt, w, n->title);
	y += NT_TITLE_H;
	if (body[0] && wrap) y += UI_Paragraph(x, y, Nt_BodyText(), w, NT_BODY_LH, body);
	else if (body[0]) {
		UI_TextFit(x, y, Nt_BodyText(), w, body);
		y += NT_BODY_LH;
	}
	return y + WP(12);
}

// A button that asks: the accent (and, with `hint`, where it happens).
static void Nt_Button(float x, float y, const qwl_notif_t *n, float k, qbool hint)
{
	qwl_text_t bt = TLabel(WP(9.5f), COL_WHITE), ht = TLabel(WP(8), COL_FG_DIM);
	const char *lab = Nt_ButtonLabel(n);
	qwl_rect_t b;
	bt.track = 0.28f; ht.track = 0.25f;
	b = Rect(x, y, UI_TextWidth(bt, lab) + WP(40), NT_BTN_H);
	UI_NineSlice(b, WP(6), "rr-accent", 1.0f);
	UI_NineSlice(b, WP(6), "rr-accent-hot", k);
	UI_TextBox(b, bt, HA_CENTER, VA_MIDDLE, lab);
	if (hint) UI_TextAt(b.x + b.w + WP(12), b.y + b.h / 2 - UI_CapHeight(ht) / 2, ht, "OPENS ON THE WEB");
}

// A card in the panel: lit while it asks something of you or is new; a new
// one tagged NEW at its top right, where under the pointer the cross to
// dismiss it shows instead. `today`: the day its section is by.
static void Nt_Row(qwl_rect_t r, const qwl_notif_t *n, int slot, double today)
{
	int id = HIT_NT_ROW0 + slot, xid = HIT_NT_X0 + slot;
	qbool fresh = Nt_Fresh(n->id), asks = Nt_Asks(n), hot = UI_Hover() == id || UI_Hover() == xid;
	float k = UI_EaseK(id, hot), end = r.x + r.w - NT_PAD, y, o;
	UI_GrowBeginK(r, hot ? 1.0f : 0.0f);   // under the pointer all of it grows a little
	nt_row[slot] = n;
	UI_Region(id, r);

	Nt_Card(r, ColorMix(COL_ROW, COL_ROW_HOT, Nt_Dest(n) != NT_NOWHERE ? k : k * 0.5f), n, fresh || asks);
	if (fresh) {
		qwl_text_t nt = TLabel(WP(8), COL_WHITE);
		qwl_rect_t tag;
		nt.track = 0.25f;
		tag = Rect(0, r.y + NT_PAD - WP(3), UI_TextWidth(nt, "NEW") + WP(14), WP(18));
		tag.x = end - tag.w;
		end = tag.x;
		o = PushAlpha(1 - k);
		UI_Card(tag, COL_ACCENT);
		UI_TextBox(tag, nt, HA_CENTER, VA_MIDDLE, "NEW");
		PopAlpha(o);
	}
	y = Nt_Words(r, n, Nt_About(n), Nt_When(n->created_at, today), min(end, r.x + r.w - WP(38)), true, fresh || asks);
	if (Nt_HasButton(n)) Nt_Button(r.x + NT_TEXT_X, y, n, k, true);
	Draw_Cross(Rect(r.x + r.w - WP(38), r.y + WP(8), WP(26), WP(26)), xid, k);
	UI_GrowEnd();
}

// A section's head: its name, how many.
static void Nt_SectionHead(qwl_rect_t r, int sec, int n)
{
	static const char *const names[NT_SECS] = { "NEEDS YOU", "TODAY", "YESTERDAY", "EARLIER" };
	qwl_text_t ht = THead(WP(15), sec == 0 ? COL_ACCENT_HOT : COL_WHITE), ct = THead(WP(15), COL_FG_FAINT);
	const char *count = va("%d", n);
	float cy = r.y + r.h / 2 + WP(2), x = r.x + WP(2);
	ht.track = ct.track = 0.08f;
	UI_TextAt(x, cy - UI_CapHeight(ht) / 2, ht, names[sec]);
	x += UI_TextWidth(ht, names[sec]) + WP(10);
	UI_TextAt(x, cy - UI_CapHeight(ct) / 2, ct, count);
}

static void Nt_Empty(qwl_rect_t r, const nt_feed_t *F)
{
	qwl_text_t h = THead(WP(22), COL_WHITE), b = TBody(WP(12.5f), COL_FG_DIM);
	qwl_rect_t tile = RCentered(Rect(r.x, r.y + WP(40), r.w, WP(72)), WP(72), WP(72));
	if (F->state != QWL_LADDER_READY) {
		Draw_Fetch(r, F->state, "NOTIFICATIONS", F->error);
		return;
	}
	UI_Box(tile, COL_ROW);
	UI_PicTint(RCentered(tile, WP(30), WP(30)), "icon-bell", COL_FG_DIM, 1.0f);
	h.track = 0.06f;
	UI_TextBox(Rect(r.x, tile.y + tile.h + WP(28), r.w, 0), h, HA_CENTER, VA_TOP, "ALL CAUGHT UP");
	UI_TextBox(Rect(r.x + WP(50), tile.y + tile.h + WP(28) + UI_CapHeight(h) + WP(16), r.w - WP(100), 0), b, HA_CENTER, VA_TOP,
	           "Lobbies opening, matches booked, unlocks and news from your tournaments land here.");
}

// The panel (Draw_SidePanel): how many are new in its head; its sections
// (what needs you, then by day), their cards following them in, one after
// another.
static void Nt_Panel(float dt)
{
	const nt_feed_t *F = Nt_Feed();
	qwl_side_t side = { "INBOX", "NOTIFICATIONS", NULL, HIT_NT_SCRIM, HIT_NT_PANEL, HIT_NT_CLOSE };
	qwl_rect_t list;
	float content = F->count ? WP(16) : NT_EMPTY_H, y, t = SideClock(nt_side.t0), e, o;
	int sec, i, slot = 0, step = 0;
	for (sec = 0; sec < NT_SECS; sec++) content += F->per[sec] ? NT_SEC_H : 0;
	for (i = 0; i < F->count; i++) content += F->h[i];

	side.sub = nt_fresh_n ? va("%d NEW  -  %d IN ALL", nt_fresh_n, F->count) : va("%d IN ALL", F->count);
	list = Draw_SidePanel(nt_side.k, nt_side.t0, &side);

	nt_side.scroll.max = max(0.0f, content - list.h);
	UI_ScrollStep(&nt_side.scroll, dt);
	UI_ClipBegin(list);
	y = list.y + WP(4) - nt_side.scroll.pos;
	if (!F->count) Nt_Empty(list, F);
	for (sec = 0; sec < NT_SECS; sec++) {
		if (!F->per[sec]) continue;
		e = Stagger(t, min(step, 10) + 1, 0.04f, 0.4f);
		o = PushAlpha(e);
		Nt_SectionHead(Rect(list.x + WP(12) + WP(24) * (1 - e), y, list.w - WP(24), NT_SEC_H), sec, F->per[sec]);
		PopAlpha(o);
		step++;
		y += NT_SEC_H;
		for (i = 0; i < F->count; i++) {
			if (F->sec[i] != sec) continue;
			if (y + F->h[i] > list.y && y < list.y + list.h) {
				e = Stagger(t, min(step, 10) + 1, 0.04f, 0.4f);
				o = PushAlpha(e);
				Nt_Row(Rect(list.x + WP(12) + WP(24) * (1 - e), y, list.w - WP(24), F->h[i] - NT_GAP), &F->items[i], slot, F->today);
				PopAlpha(o);
			}
			slot++;
			step++;
			y += F->h[i];
		}
	}
	UI_ClipEnd();
	Side_Shade(&nt_side, list);
}

// The toasts: at the top right under the bar, newest on top, each sliding
// in from the edge and out again: the panel's card, lit, edged in its tone,
// a line along its foot running down its time.
static void Nt_Toasts(float dt)
{
	float y = BAR_H + WP(16);
	int i;
	for (i = 0; i < NT_TOASTS; i++) {
		const qwl_notif_t *n = &nt_toasts[i].n;
		int id = HIT_NT_TOAST0 + i, xid = HIT_NT_TX0 + i;
		qbool hot = UI_Hover() == id || UI_Hover() == xid, button;
		color_t tone;
		qwl_rect_t r, cross;
		float k, e, life, left, o, h, by;
		if (!nt_toasts[i].live && nt_toasts[i].k < 0.01f) continue;
		life = (float)Nt_ToastLife(n);
		if (hot) nt_toasts[i].t0 += dt;   // the pointer on it stops its clock
		left = 1.0f - Clamp01((float)(curtime - nt_toasts[i].t0) / life);
		if (left <= 0) nt_toasts[i].live = false;
		nt_toasts[i].k = UI_Ease(nt_toasts[i].k, nt_toasts[i].live ? 1.0f : 0.0f, dt, 12.0f);
		e = EaseOutQuint(nt_toasts[i].k);
		button = Nt_HasButton(n);
		tone = Nt_Tone(Nt_Face(n->kind), 255);
		h = Nt_CardH(n, false);
		r = Rect(CW - WP(20) - NT_TOAST_W + (NT_TOAST_W + WP(40)) * (1 - e), y, NT_TOAST_W, h);
		cross = Rect(r.x + r.w - WP(38), r.y + WP(8), WP(26), WP(26));
		k = UI_EaseK(id, hot);
		o = PushAlpha(e);
		UI_Drop(r, WP(24), 0.85f);
		UI_Region(id, r);
		Nt_Card(r, ColorMix(COL_ROW, COL_ROW_HOT, k), n, true);
		UI_NineSliceTint(r, QWL_RADIUS_SOFT, "rim-white", tone, 0.3f + 0.3f * k);
		by = Nt_Words(r, n, Nt_Asks(n) ? "NEEDS YOU" : Nt_About(n), NULL, cross.x, false, true);
		if (button) Nt_Button(r.x + NT_TEXT_X, by, n, k, false);
		UI_Fill(Rect(r.x + WP(12), r.y + r.h - 3, (r.w - WP(24)) * left, 2), Nt_Tone(Nt_Face(n->kind), 200));   // its time, running down
		Draw_Cross(cross, xid, 0.4f + 0.6f * k);
		if (UI_Hover() == xid && !strcmp(n->kind, "custom_invite")) UI_Tooltip("DECLINE");
		PopAlpha(o);
		y += (r.h + WP(10)) * e;
	}
}

void Notify_Draw(float dt)
{
	Nt_Feed();   // kept fresh on every page: the toasts come from it
	Nt_WatchCustom();   // ...and a custom game's word...
	Nt_WatchChallenges();   // ...and a tournament's challenges to you...
	Nt_WatchLobby();        // ...and a lobby that wouldn't have you
	Nt_WatchBuild();        // ...and a build that isn't the newest release
	if (!Side_Draw(&nt_side, dt, Nt_Panel)) Nt_Toasts(dt);   // (the toasts while it's shut)
}

// ---------------------------------------------------------------------------
// input

// The panel open, it takes every click (outside it: shut); else a toast's.
qbool Notify_Click(int id)
{
	if (id >= HIT_NT_TX0 && id <= HIT_NT_TX_LAST) {
		const qwl_notif_t *n = &nt_toasts[id - HIT_NT_TX0].n;
		if (!strcmp(n->kind, "custom_invite") && n->invite_id) QWL_API_CustomDecline(n->invite_id);   // (the web's cross declines it)
		nt_toasts[id - HIT_NT_TX0].live = false;
		return true;
	}
	if (id >= HIT_NT_TOAST0 && id <= HIT_NT_TOAST_LAST) {
		const qwl_notif_t *n = &nt_toasts[id - HIT_NT_TOAST0].n;
		nt_toasts[id - HIT_NT_TOAST0].live = false;
		Nt_Read(n->id);
		if (Nt_Dest(n) != NT_NOWHERE) Nt_Follow(n);
		else if (n->id) Nt_Open();   // nowhere of its own: the panel, where it is (the client's own aren't there: just gone)
		Sound_Play(QWL_SND_TICK);
		return true;
	}
	if (!nt_side.open) return false;
	if (id >= HIT_NT_X0 && id <= HIT_NT_X_LAST) {
		if (nt_row[id - HIT_NT_X0]) Nt_Dismiss(nt_row[id - HIT_NT_X0]->id);
		Sound_Play(QWL_SND_BACK);
	}
	else if (id >= HIT_NT_ROW0 && id <= HIT_NT_ROW_LAST) {
		const qwl_notif_t *n = nt_row[id - HIT_NT_ROW0];
		if (n && Nt_Dest(n) != NT_NOWHERE) {
			nt_side.open = false;
			Nt_Follow(n);
			Sound_Play(QWL_SND_TICK);
		}
	}
	else if (id == HIT_NT_CLOSE) {
		nt_side.open = false;
		Sound_Play(QWL_SND_TICK);
	}
	else if (id != HIT_NT_PANEL) nt_side.open = false;   // the scrim, or anything under it
	return true;
}

// The panel open, it owns the keyboard: ESC shuts it, the wheel and arrows scroll it.
qbool Notify_Key(int key)
{
	if (!nt_side.open) return false;
	switch (Side_Key(&nt_side, key)) {
		case SIDE_KEY_PASS: return false;
		case SIDE_KEY_USED: return true;
		default:            break;
	}
	if (key == K_ESCAPE || key == K_BACKSPACE) nt_side.open = false;
	return true;
}

// qwl_notify [0|1]: the panel; qwl_toast <n>: toast the n-th example;
// qwl_mock_notes [0|1]: examples in the feed (dev: screenshots)
qbool Notify_Command(const char *name)
{
	if (!strcmp(name, "qwl_notify")) {
		qbool on = Cmd_Argc() > 1 ? atoi(Cmd_Argv(1)) != 0 : !nt_side.open;
		if (on && !nt_side.open) Nt_Open();
		else if (!on) nt_side.open = false;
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

qbool SysMsg_Check(void)
{
	SysMsg_Watch();
	return SysMsg_Up();
}

void Draw_SystemMessage(qwl_rect_t band, float x, float right)
{
	color_t tone;
	qwl_text_t lt, mt = TBody(13, COL_WHITE);
	qwl_rect_t cross, pill;
	float cy = band.y + band.h / 2, pulse, tx;
	SysMsg_Watch();
	if (!SysMsg_Up()) return;
	tone = SysMsg_Tone(sm.level);
	lt = TLabel(10, sm.level == QWL_SYSMSG_WARNING ? COL_INK : COL_WHITE);
	lt.track = 0.25f;
	pulse = sm.level == QWL_SYSMSG_CRITICAL ? 0.5f + 0.5f * (float)sin(UI_AnimTime() * SM_PULSE) : 0.5f;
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
}

qbool SysMsg_Click(int id)
{
	if (id != HIT_NT_SMX) return false;
	if (sm.id > 0) QWL_API_PrefSet(SM_PREF, va("%d", sm.id));
	Sound_Play(QWL_SND_BACK);
	return true;
}

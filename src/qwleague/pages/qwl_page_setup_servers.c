/*
QWLeague screen — SET UP YOUR QUAKE's MATCHMAKING: where you're matched, all
of it, as the website's settings have it: your account's, nothing of it in the
config (its own SAVE, not the page's). On the left your continent and your max ping;
on the right your ping to each server there, as the matchmaker reads it,
and your choice for each: AUTO (your max ping decides), ALWAYS or NEVER. It's
a form: what's changed shows at once in the list (a server you couldn't be
put on dims) and is saved with SAVE, choices for other continents' servers
kept. RE-MEASURE measures your ping again and saves it. PLAY never needs any of it.
The rules, the pings and the save: match/qwl_match_servers.c.
*/

#include "qwl_page_setup.h"
#include "qwl_match.h"

#define MS_GAP        WP(22)     // between the two cards
#define MS_PAD        WP(28)     // a card's inside, in from its edge...
#define MS_TITLE_H    WP(64)     // ...under its name
#define MS_LEFT_K     0.4f       // WHERE YOU'RE MATCHED, this much of the page
#define MS_LABEL_H    WP(26)     // a section's label over what it names
#define MS_SECTION    WP(34)     // ...a section this far under the last
#define MS_LINE_H     WP(20)     // a paragraph's lines
#define MS_CHIP_H     WP(34)     // the continents' chips, their names this size
#define MS_CHIP_PX    WP(12)
#define MS_TRACK_H    WP(6)      // the max ping's slider, its room top to bottom, the figure's room beside it
#define MS_SLIDE_H    WP(34)
#define MS_FIGURE_W   WP(86)
#define MS_BUTTON_H   WP(42)     // SAVE, RE-MEASURE
#define MS_SAVE_W     WP(180)
#define MS_AGAIN_W    WP(170)
#define MS_ROW_H      WP(54)     // a server's row, the gap under it
#define MS_ROW_GAP    WP(6)
#define MS_PICK_H     WP(34)     // ...its AUTO, ALWAYS, NEVER
#define MS_MS_W       WP(120)    // ...its ping's column
#define MS_FLAG_H     WP(15)
#define MS_CITY_X     WP(50)     // ...its city this far in
#define MS_THUMB_W    WP(16)     // the scrollbar's room
#define MS_DIM        0.45f      // a server you can't be put on, this faint
#define MS_WHEEL      120        // a wheel's notch (canvas units)

enum {
	HIT_MS_CONT0 = QWL_HITS_MATCHSET, HIT_MS_CONT_LAST = HIT_MS_CONT0 + QWL_CONTINENTS_MAX - 1,   // the continents
	HIT_MS_CAP, HIT_MS_SAVE, HIT_MS_AGAIN, HIT_MS_WHY,   // the max ping's slider, SAVE, RE-MEASURE, why the last one failed
	HIT_MS_PICK0, HIT_MS_PICK_LAST = HIT_MS_PICK0 + QWL_PINGS * QWL_SRV_CHOICES - 1   // each server's choices
};
typedef char ms_hits_fit[(int)HIT_MS_PICK_LAST < (int)QWL_HITS_MATCHSET + 1000 ? 1 : -1];   // its ids stay in its thousand

typedef enum { MS_IDLE, MS_SAVING, MS_SAVED, MS_FAILED } ms_save_t;

static qwl_mm_prefs_t ms_draft;           // the form
static qbool     ms_touched;              // changed since it was the account's (not: it follows it)
static int       ms_owner;                // ...the account it's of
static ms_save_t ms_save;                 // how the last SAVE went...
static char      ms_error[QWL_ERROR_LEN]; // ...why it failed
static qbool     ms_again;                // RE-MEASURE pressed on this visit (one from before says nothing)
static qwl_scroll_t ms_scroll;
TRANSIENT static qbool ms_cap_drag;                         // the slider's held
TRANSIENT static qwl_rect_t ms_track;                       // ...as drawn (the drag reads it)
TRANSIENT static qwl_glide_t ms_cont_glide;                 // the picked continent's wash
// the continents, the servers as drawn (a click takes that, not a list re-sorted since)
TRANSIENT static char ms_cont_drawn[QWL_CONTINENTS_MAX][8];
TRANSIENT static char ms_drawn[QWL_PINGS][QWL_REGION_ID];
TRANSIENT static int  ms_drawn_n;

void MatchSet_Enter(void)
{
	ms_touched = ms_again = ms_cap_drag = false;
	ms_save = MS_IDLE;
	ms_error[0] = '\0';
	UI_ScrollReset(&ms_scroll);
}

// The form can't change now: a search is on (its settings are the search's),
// a save on its way, or nobody's signed in.
static qbool MatchSet_Locked(void)
{
	return ms_save == MS_SAVING || !Match_PrefsOpen();
}

// Each frame: the account's own till it's touched; a save's end; another
// account's form dropped.
static void MatchSet_Sync(void)
{
	qwl_outcome_t o = Match_SaveOutcome();
	if (ms_owner != Me_Now()->id) {
		MatchSet_Enter();
		ms_owner = Me_Now()->id;
	}
	if (ms_save == MS_SAVING && !o.busy) {
		ms_save = o.error[0] ? MS_FAILED : MS_SAVED;
		strlcpy(ms_error, o.error, sizeof(ms_error));
		if (ms_save == MS_SAVED) ms_touched = false;
	}
	if (!ms_touched) Match_Prefs(&ms_draft);
}

static void MatchSet_Touch(void)
{
	ms_touched = true;
	ms_save = MS_IDLE;
}

// ---------------------------------------------------------------------------
// WHERE YOU'RE MATCHED

// A card in r, its name at its top; where its inside goes, under the name.
static qwl_rect_t MatchSet_Card(qwl_rect_t r, const char *title)
{
	UI_Box(r, COL_ROW);
	UI_TextAt(r.x + MS_PAD, r.y + MS_PAD, THead(WP(20), COL_WHITE), title);
	return Rect(r.x + MS_PAD, r.y + MS_TITLE_H, r.w - 2 * MS_PAD, r.h - MS_TITLE_H - MS_PAD);
}

// h off r's foot, gap over it; r the rest.
static qwl_rect_t MatchSet_Foot(qwl_rect_t *r, float h, float gap)
{
	r->h -= h + gap;
	return Rect(r->x, r->y + r->h + gap, r->w, h);
}

static float MatchSet_Label(float x, float y, const char *label)
{
	UI_TextAt(x, y, TLabel(WP(11), COL_FG_2), label);
	return y + MS_LABEL_H;
}

// The continents with servers from (in.x, y), yours lit; where it ends.
static float MatchSet_Continents(qwl_rect_t in, float y, qbool locked, float dt)
{
	match_continent_t cs[QWL_CONTINENTS_MAX];
	const char *names[QWL_CONTINENTS_MAX];
	int n = Match_ServerContinents(cs, QWL_CONTINENTS_MAX), i, sel = -1;
	unsigned inert = 0;
	y = MatchSet_Label(in.x, y, "REGION");
	for (i = 0; i < n; i++) {
		names[i] = cs[i].name;
		if (!strcmp(cs[i].id, ms_draft.continent)) sel = i;
		else if (!cs[i].available || locked) inert |= 1u << i;
		strlcpy(ms_cont_drawn[i], cs[i].id, sizeof(ms_cont_drawn[0]));
	}
	if (n) UI_Chips(in.x, y, MS_CHIP_H, MS_CHIP_PX, names, n, sel, HIT_MS_CONT0, inert, &ms_cont_glide, dt);
	else UI_TextBox(Rect(in.x, y, in.w, MS_CHIP_H), TBody(WP(13), COL_FG_DIM), HA_LEFT, VA_MIDDLE,
	                Match_ServersFailed() ? "Couldn't get the servers." : "Finding the servers...");
	y += MS_CHIP_H + WP(14);
	return y + UI_Paragraph(in.x, y, TBody(WP(13), COL_FG_DIM), in.w, MS_LINE_H, "You're only matched with players in the same region.");
}

// The max ping, its slider and figure from y; where it ends.
static float MatchSet_Cap(qwl_rect_t in, float y, qbool locked)
{
	qwl_text_t vt = THead(WP(20), COL_WHITE);
	float u = (float)(ms_draft.ping_cap_ms - QWL_PING_CAP_MIN) / (QWL_PING_CAP_MAX - QWL_PING_CAP_MIN);
	qwl_rect_t row;
	y = MatchSet_Label(in.x, y, "MAX PING");
	row = Rect(in.x, y, in.w, MS_SLIDE_H);
	UI_TextBox(RCutRight(&row, MS_FIGURE_W, 0), vt, HA_RIGHT, VA_MIDDLE, va("%d MS", ms_draft.ping_cap_ms));
	ms_track = Rect(row.x, row.y + (row.h - MS_TRACK_H) / 2, row.w, MS_TRACK_H);
	UI_SliderTrack(ms_track, u, !locked && (ms_cap_drag || UI_Hover() == HIT_MS_CAP), locked);
	if (locked) ms_cap_drag = false;
	else UI_Region(HIT_MS_CAP, row);
	y += MS_SLIDE_H + WP(10);
	return y + UI_Paragraph(in.x, y, TBody(WP(13), COL_FG_DIM), in.w, MS_LINE_H,
	                        "You're matched on servers you ping at or below your max. Higher finds matches faster.");
}

// No server you could be put on, though there's something to go by (none
// measured yet, and none ruled out: nothing said).
static qbool MatchSet_NoneOpen(const qwl_my_pings_t *p)
{
	int i;
	qbool known = false;
	for (i = 0; i < p->count; i++) {
		qwl_srv_choice_t c = QWL_API_ServerChoice(&ms_draft, p->items[i].region);
		if (QWL_API_ServerOpen(p->items[i].ms, ms_draft.ping_cap_ms, c)) return false;
		known |= p->items[i].ms >= 0 || c == QWL_SRV_NEVER;
	}
	return known;
}

// SAVE along the card's foot, what came of it beside it.
static void MatchSet_Save(qwl_rect_t foot, qbool locked)
{
	qwl_rect_t b = RCutLeft(&foot, MS_SAVE_W, WP(18));
	const char *say = "";
	color_t c = COL_FG_DIM;
	if (locked || !ms_touched) UI_ButtonOff(b, ms_save == MS_SAVING ? "SAVING..." : "SAVE");
	else UI_Button(HIT_MS_SAVE, b, BTN_PRIMARY, "SAVE", 0);
	if (ms_save == MS_FAILED) { say = ms_error; c = COL_LOSS; }
	else if (ms_save == MS_SAVED) { say = "Matchmaking settings saved."; c = COL_WIN; }
	else if (Match_QueueState() != Q_IDLE) say = "You can't change these while you're searching or in a match.";
	else if (ms_touched && ms_save == MS_IDLE) say = "Not saved yet.";
	UI_Paragraph(foot.x, foot.y + (foot.h - UI_ParagraphHeight(TBody(WP(13), c), foot.w, MS_LINE_H, say)) / 2 + WP(4),
	             TBody(WP(13), c), foot.w, MS_LINE_H, say);
}

static void MatchSet_DrawWhere(qwl_rect_t card, const qwl_my_pings_t *p, float dt)
{
	qwl_rect_t in = MatchSet_Card(card, "WHERE YOU'RE MATCHED"), foot = MatchSet_Foot(&in, MS_BUTTON_H, WP(16));
	qbool locked = MatchSet_Locked();
	float y = MatchSet_Continents(in, in.y, locked, dt) + MS_SECTION;
	y = MatchSet_Cap(in, y, locked) + MS_SECTION;
	if (MatchSet_NoneOpen(p)) {
		UI_Paragraph(in.x, y, TBody(WP(14), COL_GOLD), in.w, MS_LINE_H,
		             "No server is open to you with these settings, so you can't be matched. "
		             "Raise your max ping or set a server to Always.");
	}
	MatchSet_Save(foot, locked);
}

// ---------------------------------------------------------------------------
// YOUR PING TO EACH SERVER

// RE-MEASURE at the card's top right, how it went before it.
static void MatchSet_Again(qwl_rect_t head)
{
	qwl_rect_t b = RCutRight(&head, MS_AGAIN_W, WP(16));
	qwl_text_t t = TLabel(WP(11), COL_WIN);
	const char *err;
	qwl_remeasure_t state = Match_Remeasured(ms_draft.continent, &err);
	float k, w;
	if (state == QWL_REMEASURE_ON || Match_Pinging(&k)) UI_ButtonOff(b, "MEASURING...");
	else if (!Match_PrefsOpen()) UI_ButtonOff(b, "RE-MEASURE");
	else UI_Button(HIT_MS_AGAIN, b, BTN_MUTED, "RE-MEASURE", 0);
	if (!ms_again) return;
	if (state == QWL_REMEASURE_DONE) UI_TextBox(head, t, HA_RIGHT, VA_MIDDLE, "UPDATED");
	if (state != QWL_REMEASURE_FAILED) return;
	t = TBody(WP(12), COL_LOSS);
	w = UI_TextWidth(t, err);
	UI_TextFit(head.x + max(0.0f, head.w - w), head.y + (head.h - UI_CapHeight(t)) / 2, t, head.w, err);
	UI_Backdrop(HIT_MS_WHY, head);
	if (UI_Hover() == HIT_MS_WHY) UI_Tooltip(err);   // (all of it, when it's cut)
}

// What's said under a server's name: how it's reached, or why you wouldn't
// be put on it ("": nothing).
static const char *MatchSet_About(const qwl_srv_ping_t *s, qwl_srv_choice_t choice)
{
	if (choice == QWL_SRV_AUTO && s->ms > ms_draft.ping_cap_ms) {
		return s->via[0] ? va("over your max, via %s", s->via) : "over your max";
	}
	return s->via[0] ? va("via %s", s->via) : "";
}

static void MatchSet_Row(qwl_rect_t row, int i, const qwl_srv_ping_t *s, qbool locked)
{
	static const char *const labels[QWL_SRV_CHOICES] = { "AUTO", "ALWAYS", "NEVER" };
	static const char *const tips[QWL_SRV_CHOICES] = {
		"Your max ping decides", "Play here whatever ping we measured", "Never play here"
	};
	qwl_srv_choice_t choice = QWL_API_ServerChoice(&ms_draft, s->region);
	qwl_pickrow_t p = { labels, QWL_SRV_CHOICES, (int)choice, HIT_MS_PICK0 + i * QWL_SRV_CHOICES, true };
	const char *about = MatchSet_About(s, choice);
	float cy = row.y + row.h / 2, w = UI_PickRowWidth(MS_PICK_H, &p), old, city_w;
	qwl_rect_t in = Rect(row.x + WP(18), row.y, row.w - WP(18) - WP(10), row.h), pick = RCutRight(&in, w, WP(20));
	qwl_rect_t ms = RCutRight(&in, MS_MS_W, WP(12));
	qwl_text_t nt = TBody(WP(15), COL_WHITE), at = TBody(WP(12), COL_FG_2);
	int hot = UI_Hover() - p.id0;

	UI_Card(row, COL_WELL);
	old = PushAlpha(QWL_API_ServerOpen(s->ms, ms_draft.ping_cap_ms, choice) ? 1.0f : MS_DIM);
	Draw_FlagSized(in.x, cy, MS_FLAG_H, Match_ServerCountry(s->region));
	city_w = in.w - (MS_CITY_X - WP(18));
	in.x += MS_CITY_X - WP(18);
	UI_TextFit(in.x, about[0] ? cy - WP(3) - UI_CapHeight(nt) : cy - UI_CapHeight(nt) / 2, nt, city_w, Match_ServerName(s->region));
	if (about[0]) UI_TextFit(in.x, cy + WP(6), at, city_w, about);
	if (s->ms >= 0) UI_TextBox(ms, THead(WP(16), COL_WHITE), HA_RIGHT, VA_MIDDLE, va("%d MS", QWL_API_PingShown(s->ms)));
	else UI_TextBox(ms, TBody(WP(13), COL_FG_DIM), HA_RIGHT, VA_MIDDLE, "no reading");
	PopAlpha(old);
	qwl_ui.inert = locked;
	UI_PickRow(pick.x, cy - MS_PICK_H / 2, MS_PICK_H, &p);
	qwl_ui.inert = false;
	if (hot >= 0 && hot < QWL_SRV_CHOICES) UI_Tooltip(tips[hot]);
}

// Why there are no rows to show.
static const char *MatchSet_NoRows(const qwl_my_pings_t *p)
{
	if (p->state == QWL_LADDER_FAILED) return "Couldn't load your pings.";
	return p->state == QWL_LADDER_READY ? "No servers are up here right now." : "Loading your pings...";
}

static void MatchSet_DrawServers(qwl_rect_t card, const qwl_my_pings_t *p, float dt)
{
	static const char note[] = "The measured ping can be off. Auto follows your max ping. "
	                           "Set a server to Always if you know you ping fine there, "
	                           "or to Never if you don't want to play on it.";
	qwl_rect_t in = MatchSet_Card(card, "YOUR PING TO EACH SERVER"), foot, list;
	qwl_text_t t = TBody(WP(13), COL_FG_DIM);
	qbool locked = MatchSet_Locked();
	float y;
	int i;
	MatchSet_Again(Rect(in.x + in.w * 0.45f, card.y + (MS_TITLE_H - MS_BUTTON_H) / 2 + WP(4), in.w * 0.55f, MS_BUTTON_H - WP(6)));
	foot = MatchSet_Foot(&in, UI_ParagraphHeight(t, in.w, MS_LINE_H, note), WP(16));
	UI_Paragraph(foot.x, foot.y, t, foot.w, MS_LINE_H, note);
	list = in;
	ms_scroll.max = max(0.0f, p->count * (MS_ROW_H + MS_ROW_GAP) - MS_ROW_GAP - list.h);
	UI_ScrollStep(&ms_scroll, dt);
	UI_ClipBegin(list);
	UI_HitBounds(list);
	for (i = 0, y = list.y - ms_scroll.pos; i < p->count; i++, y += MS_ROW_H + MS_ROW_GAP) {
		strlcpy(ms_drawn[i], p->items[i].region, sizeof(ms_drawn[0]));
		if (y + MS_ROW_H < list.y || y > list.y + list.h) continue;
		MatchSet_Row(Rect(list.x, y, list.w - (ms_scroll.max > 0 ? MS_THUMB_W : 0), MS_ROW_H), i, &p->items[i], locked);
	}
	ms_drawn_n = p->count;
	UI_HitBoundsEnd();
	UI_ClipEnd();
	if (!p->count) UI_TextAt(list.x, list.y + WP(10), t, MatchSet_NoRows(p));
	UI_ScrollThumb(Rect(list.x + list.w - WP(6), list.y, WP(4), list.h), &ms_scroll);
}

void MatchSet_Draw(qwl_rect_t page, float dt)
{
	qwl_rect_t left = RCutLeft(&page, (page.w - MS_GAP) * MS_LEFT_K, MS_GAP);
	const qwl_my_pings_t *p;
	float old;
	Match_WatchServers();
	MatchSet_Sync();
	p = Match_ServerPings(ms_draft.continent);
	old = PushAlpha(HeaderIn(0, 0, 0.6f));
	MatchSet_DrawWhere(left, p, dt);
	PopAlpha(old);
	old = PushAlpha(HeaderIn(1, 0.05f, 0.6f));
	MatchSet_DrawServers(page, p, dt);
	PopAlpha(old);
}

// ---------------------------------------------------------------------------
// input

static void MatchSet_Pick(int slot, qwl_srv_choice_t choice)
{
	if (slot >= ms_drawn_n || QWL_API_ServerChoice(&ms_draft, ms_drawn[slot]) == choice) return;
	MatchSet_Touch();
	if (QWL_API_ServerChoose(&ms_draft, ms_drawn[slot], choice)) return;
	ms_save = MS_FAILED;
	strlcpy(ms_error, "That's as many servers as you can choose for. Set another one to Auto first.", sizeof(ms_error));
}

static void MatchSet_SaveNow(void)
{
	qwl_outcome_t o;
	if (Match_SavePrefs(&ms_draft)) {
		ms_save = MS_SAVING;
		return;
	}
	o = Match_SaveOutcome();
	ms_save = MS_FAILED;
	strlcpy(ms_error, o.error, sizeof(ms_error));
	if (!ms_error[0]) strlcpy(ms_error, "Couldn't save your settings - try again", sizeof(ms_error));
}

qbool MatchSet_Click(int id)
{
	if (id < HIT_MS_CONT0 || id > HIT_MS_PICK_LAST) return false;
	if (id == HIT_MS_AGAIN) {
		ms_again = true;
		Match_Remeasure(ms_draft.continent);
	}
	else if (id == HIT_MS_CAP || id == HIT_MS_WHY || MatchSet_Locked()) return true;   // (the slider's press is the drag's: MatchSet_Mouse)
	else if (id <= HIT_MS_CONT_LAST) {
		if (!strcmp(ms_draft.continent, ms_cont_drawn[id - HIT_MS_CONT0])) return true;
		strlcpy(ms_draft.continent, ms_cont_drawn[id - HIT_MS_CONT0], sizeof(ms_draft.continent));
		UI_ScrollReset(&ms_scroll);
		MatchSet_Touch();
	}
	else if (id == HIT_MS_SAVE) MatchSet_SaveNow();
	else MatchSet_Pick((id - HIT_MS_PICK0) / QWL_SRV_CHOICES, (qwl_srv_choice_t)((id - HIT_MS_PICK0) % QWL_SRV_CHOICES));
	Sound_Play(QWL_SND_TICK);
	return true;
}

qbool MatchSet_Key(int key)
{
	switch (key) {
		case K_MWHEELUP: case K_UPARROW: UI_ScrollBy(&ms_scroll, -MS_WHEEL); return true;
		case K_MWHEELDOWN: case K_DOWNARROW: UI_ScrollBy(&ms_scroll, MS_WHEEL); return true;
		default: return false;
	}
}

// The max ping follows the pointer while it's held; saved with the rest.
void MatchSet_Mouse(const mouse_state_t *ms)
{
	int cap;
	if (!ms->buttons[1]) ms_cap_drag = false;
	else if (UI_Hover() == HIT_MS_CAP) ms_cap_drag = true;
	if (!ms_cap_drag || ms_track.w <= 0 || MatchSet_Locked()) return;
	cap = QWL_PING_CAP_MIN + (int)(Clamp01((qwl_ui.mx - ms_track.x) / ms_track.w) * (QWL_PING_CAP_MAX - QWL_PING_CAP_MIN) + 0.5f);
	if (cap == ms_draft.ping_cap_ms) return;
	ms_draft.ping_cap_ms = cap;
	MatchSet_Touch();
}

void MatchSet_Persist(qwl_persist_t *p)
{
	PERSIST(p, ms_draft);
	PERSIST(p, ms_touched);
	PERSIST(p, ms_owner);
	PERSIST(p, ms_save);
	PERSIST(p, ms_error);
	PERSIST(p, ms_again);
	PERSIST(p, ms_scroll);
}

/*
QWLeague match — an arranged match (a tournament fixture's, a clan prac's;
the web's LobbyStage, AntilagPanel and ServerSwapPanel): what it is in the
mode's place (the tournament's name, the sides' names under the ready
check's), and its lobby's controls along the room's top right — ANTILAG (the
antilag vote: anyone in the lobby raises it, it carries only if everyone
accepts) and SERVER (a server swap: one side proposes, the other accepts),
each in the client's dialog — with where they stand under them; LEAVE
LOBBY in red at the bottom right, across from your team's voice (out of the
lobby: no longer a voter, free to queue; back any time till it's over).
Its veto is the lobby's (qwl_match_veto.c); the rest of its way, a queued
match's. qwl_mock veto: a made-up fixture's lobby, played out here.
*/

#include "qwl_match_internal.h"

#define AR_BTN_H      44          // the controls (buttons, in as far from the right as the mode from the left, level with it): this tall...
#define AR_BTN_PAD    48          // ...each its label's width and this...
#define AR_BTN_MIN    170         // ...this wide at least...
#define AR_BTN_GAP    12          // ...this far apart
#define AR_FLAG_K     1.25f       // a server's flag beside its name: this much the name's height, this much of that before it
#define AR_FLAG_GAP   0.5f
#define AR_LOCKUP_PX  64          // a tournament's name as its title: its last words this big
#define AR_WHERE_TOP  22          // what the match stands on: plates under the controls this far,
                                  // a label this big, its value this big under it
#define AR_WHERE_LAB_PX 12
#define AR_WHERE_PX   30
#define AR_WHERE_GAP  10
#define AR_PLATE_GAP  56          // ...the plates (SERVER, ANTILAG) this far apart
#define AR_ASK_W      520         // a question waiting on you: a card under them this wide (clear of the title), its corners this round...
#define AR_ASK_R      12
#define AR_ASK_PAD    20          // ...its words this far in...
#define AR_ASK_PX     19          // ...this big, its lines this far apart; what it's about over them...
#define AR_ASK_LINE   25
#define AR_ASK_KICK_PX 12
#define AR_ASK_TO_PX  26          // ...a server it's about, named under it
#define AR_ASK_BTN_W  132         // ...its two buttons under its words, at its right...
#define AR_ASK_BTN_H  42
#define AR_ASK_GAP    12          // ...this far apart (and the cards, and they off the controls)
#define AR_DLG_W      WP(860)     // the dialogs: this wide...
#define AR_BODY_PX    WP(16)      // ...their words this big: a paragraph's...
#define AR_LABEL_PX   WP(11)      // ...a label's (spaced caps)...
#define AR_NAME_PX    WP(18)      // ...a voter's name...
#define AR_HEAD_PX    WP(20)      // ...a side's name over its panel, a server's on SERVER
#define AR_ROW_H      WP(42)      // ...a voter's row this tall
#define AR_CHIP_H     WP(40)      // ...a server's chip, its text this much narrower, the chips this far apart
#define AR_CHIP_PAD   WP(34)
#define AR_CHIP_GAP   WP(8)
#define AR_LINE_H     WP(23)      // ...a paragraph's lines, the gap after one
#define AR_NOTE_GAP   WP(10)
#define AR_HEAD_H     WP(24)      // ...a column's or a list's head over it
#define AR_COL_GAP    WP(20)      // ...between ANTILAG's two sides' panels...
#define AR_TALLY_PX   WP(64)      // ...its tally's figures this big...
#define AR_METER_H    WP(12)      // ...its meter this tall, a segment a voter, this far apart...
#define AR_SEG_GAP    WP(4)
#define AR_PANEL_PAD  WP(18)      // ...a side's panel: its rows this far in, under its head...
#define AR_PANEL_HEAD WP(52)
#define AR_DOT        WP(28)      // ...a voter's answer a disc this big
#define AR_HISTORY    3           // ...the swaps proposed before, at most this many listed
#define AR_UNSEEN     0.25        // a dialog not drawn for this long (its view left): gone, its keys let go

typedef enum { AD_NONE, AD_ANTILAG, AD_SERVER } ar_dlg_t;

// the dialog up (AD_NONE: none), the one drawn as it eases out, how far in, drawn when
TRANSIENT static struct { ar_dlg_t up, shown; float k; double last; } ar;
TRANSIENT static char ar_regions[QWL_REGIONS][16];   // the servers the SERVER dialog offers this frame, by its chips' ids
TRANSIENT static int  ar_n_regions;
TRANSIENT static qwl_regions_t ar_servers;           // (QWL_API_Regions: the match's continent's servers)

// (mock) qwl_mock veto: a made-up fixture's lobby, held while the mock's is
// (its match, for_id): what the views read in the server's place, what's
// done in it played out here (Ar_Mock*), never sent. Plain data: it survives
// a live reload (Arranged_Persist), as the mock's lobby does.
static struct { qbool on; int for_id; double turn_at; qwl_mm_t mm; } ar_mock;

const qwl_mm_t *Arranged_Session(void)
{
	const qwl_mm_t *mt = Match_Session();
	if (mt && (mt->fixture_id || mt->prac_id)) return mt;
	return ar_mock.on && ar_mock.for_id == Match_Id() && Match_Mocking() ? &ar_mock.mm : NULL;
}

qbool Match_Arranged(void)
{
	return Arranged_Session() != NULL;
}

static qbool Ar_IsMock(const qwl_mm_t *mt)
{
	return mt == &ar_mock.mm;
}

const char *Arranged_Title(void)
{
	const qwl_mm_t *mt = Arranged_Session();
	if (!Match_Arranged()) return "";
	return mt->tournament[0] ? UI_Upper(mt->tournament) : va("PRACTICE %s", UI_Upper(mt->mode));
}

qbool Arranged_Tournament(void)
{
	const qwl_mm_t *mt = Arranged_Session();
	return mt && mt->fixture_id && mt->tournament[0];
}

float Arranged_Lockup(float x, float y, float *w)
{
	const qwl_mm_t *mt = Arranged_Session();
	qwl_lockup_t L = { 0 };
	L.x = x;
	L.y = y;
	L.big = AR_LOCKUP_PX;
	L.t = Match_StateAge();
	L.name = mt->tournament;
	L.slug = mt->tslug;
	L.top = TourHue(mt->tslug, 255);   // its first words in its colour
	return MatchFx_TourTitle(&L, w);
}

const char *Arranged_Versus(void)
{
	const qwl_mm_t *mt = Arranged_Session();
	if (!Match_Arranged() || !mt->team_name[0][0] || !mt->team_name[1][0]) return "";
	return va("%s  VS  %s", UI_Upper(mt->team_name[0]), UI_Upper(mt->team_name[1]));
}

// Your side (1, 2; 0 not said).
static int Ar_Mine(const qwl_mm_t *mt)
{
	return mt->my_team == 1 || mt->my_team == 2 ? mt->my_team : 0;
}

// Your own answer to the antilag vote (1 yes, -1 no, 0 none).
static int Ar_MyVote(const qwl_mm_t *mt)
{
	int i;
	for (i = 0; i < mt->n_players; i++) if (mt->players[i].me) return mt->players[i].antilag;
	return 0;
}

// The swap proposed and not yet answered (NULL: none).
static const qwl_mm_swap_t *Ar_Pending(const qwl_mm_t *mt)
{
	int i;
	for (i = 0; i < mt->n_swaps; i++) if (!strcmp(mt->swaps[i].status, "pending")) return &mt->swaps[i];
	return NULL;
}

// Whether a swap can be proposed or answered now (the server's own window:
// before its server's up, or between maps while it's on).
static qbool Ar_SwapOpen(const qwl_mm_t *mt)
{
	return mt->status == QWL_SS_READY_CHECK || mt->status == QWL_SS_BANNING || mt->status == QWL_SS_ACTIVE;
}

// ---------------------------------------------------------------------------
// the controls along the room's top right

// A control: a button of `kind` its label wide, ending at `right`; where its left edge is.
static float Ar_Control(float right, float y, int id, qwl_button_t kind, const char *label)
{
	qwl_text_t t = TLabel(AR_BTN_H * 0.32f, COL_FG);   // (UI_Button's label)
	float tw, w;
	t.track = 0.2f;
	tw = UI_TextWidth(t, label) + AR_BTN_PAD;
	w = max(tw, (float)AR_BTN_MIN);
	UI_Button(id, Rect(right - w, y, w, AR_BTN_H), kind, label, 0);
	return right - w;
}

// Where the antilag vote stands: carried (everyone accepted), declined (by
// anyone: it runs standard), raised and waiting on answers, or not raised.
typedef enum { AR_AL_NONE, AR_AL_WAITING, AR_AL_DECLINED, AR_AL_ON } ar_al_t;
static ar_al_t Ar_AlState(const qwl_mm_t *mt)
{
	if (mt->antilag || (mt->al_total && mt->al_yes == mt->al_total)) return AR_AL_ON;
	if (mt->al_no) return AR_AL_DECLINED;
	return mt->al_by[0] ? AR_AL_WAITING : AR_AL_NONE;
}

// ...as its plate says it, in its colour.
static const char *Ar_AntilagState(const qwl_mm_t *mt, color_t *c)
{
	switch (Ar_AlState(mt)) {
	case AR_AL_ON: *c = COL_WIN; return "ON";
	case AR_AL_DECLINED: *c = COL_LOSS; return "DECLINED";
	case AR_AL_WAITING: *c = COL_WHITE; return va("%d / %d", mt->al_yes, mt->al_total);
	case AR_AL_NONE: break;
	}
	*c = COL_FG_DIM;
	return "NOT PROPOSED";
}

// A server named, h its flag's height: its flag (none known: none) and its
// city in t; its width.
static float Ar_ServerW(float h, qwl_text_t t, const char *region)
{
	float f = FlagWidth(h, Match_ServerCountry(region));
	return (f > 0 ? f + h * AR_FLAG_GAP : 0) + UI_TextWidth(t, Match_ServerCity(region));
}

// ...drawn from (x, cy: the words' middle); its width.
static float Ar_Server(float x, float cy, float h, qwl_text_t t, const char *region)
{
	float w = Draw_FlagSized(x, cy, h, Match_ServerCountry(region));
	if (w > 0) w += h * AR_FLAG_GAP;
	return w + UI_TextAt(x + w, cy - UI_CapHeight(t) / 2, t, Match_ServerCity(region));
}

// A question waiting on you: what it's about, what it asks, its answers'
// ids (yes off: it can't be taken yet, why in `yes_off`).
// `to`: a server it's about, named big under the question with its flag (NULL none).
typedef struct { const char *kicker, *say, *yes_off, *to; int yes, no; } ar_ask_t;

// ...as a card under the controls, its right edge `right`, its top y: what
// it's about, the question, then DECLINE and ACCEPT along its foot (why
// ACCEPT can't be taken yet beside them). Its bottom.
static float Ar_AskCard(float right, float y, const ar_ask_t *a)
{
	qwl_text_t k = TLabel(AR_ASK_KICK_PX, COL_ACCENT_HOT), t = TBody(AR_ASK_PX, COL_WHITE), off = TLabel(AR_ASK_KICK_PX, COL_FG_DIM);
	float tw = AR_ASK_W - 2 * AR_ASK_PAD, th, h, bx, by, nx;
	qwl_rect_t r;
	k.track = off.track = 0.3f;
	th = UI_CapHeight(k) + AR_ASK_GAP + UI_ParagraphHeight(t, tw, AR_ASK_LINE, a->say);
	if (a->to) th += AR_ASK_GAP + UI_CapHeight(THead(AR_ASK_TO_PX, COL_WHITE));
	h = 2 * AR_ASK_PAD + th + AR_ASK_GAP + AR_ASK_BTN_H;
	r = Rect(right - AR_ASK_W, y, AR_ASK_W, h);
	UI_Drop(r, 18, 0.7f);
	UI_NineSliceTint(r, AR_ASK_R, "rr-white", COL_SURFACE_2, 1.0f);
	UI_NineSlice(r, AR_ASK_R, "rim-accent", 0.55f + 0.45f * UI_PulseK());   // (waiting on you: alive)
	UI_TextAt(r.x + AR_ASK_PAD, r.y + AR_ASK_PAD, k, a->kicker);
	UI_Paragraph(r.x + AR_ASK_PAD, r.y + AR_ASK_PAD + UI_CapHeight(k) + AR_ASK_GAP, t, tw, AR_ASK_LINE, a->say);
	if (a->to) {   // the server: its flag, its city, big
		qwl_text_t big = THead(AR_ASK_TO_PX, COL_WHITE);
		float ty = r.y + AR_ASK_PAD + th - UI_CapHeight(big) / 2;
		Ar_Server(r.x + AR_ASK_PAD, ty, UI_CapHeight(big) * AR_FLAG_K, big, a->to);
	}
	bx = r.x + r.w - AR_ASK_PAD - AR_ASK_BTN_W;   // ACCEPT; DECLINE before it; why ACCEPT waits, before them
	by = r.y + h - AR_ASK_PAD - AR_ASK_BTN_H;
	nx = bx - AR_ASK_GAP - AR_ASK_BTN_W;
	if (a->yes_off) {
		UI_TextFit(r.x + AR_ASK_PAD, by + (AR_ASK_BTN_H - UI_CapHeight(off)) / 2, off, nx - AR_ASK_GAP - r.x - AR_ASK_PAD, a->yes_off);
		UI_ButtonOff(Rect(bx, by, AR_ASK_BTN_W, AR_ASK_BTN_H), "ACCEPT");
	}
	else UI_Button(a->yes, Rect(bx, by, AR_ASK_BTN_W, AR_ASK_BTN_H), BTN_PRIMARY, "ACCEPT", 0);
	UI_Button(a->no, Rect(nx, by, AR_ASK_BTN_W, AR_ASK_BTN_H), BTN_MUTED, "DECLINE", 0);
	return r.y + h;
}

// The questions waiting on you, a card each under the controls: the other
// side's server swap; an antilag vote raised that you haven't answered.
static void Ar_Asks(const qwl_mm_t *mt, float right, float y)
{
	const qwl_mm_swap_t *p = Ar_Pending(mt);
	ar_ask_t a;
	if (p && p->team != Ar_Mine(mt) && Ar_SwapOpen(mt)) {
		memset(&a, 0, sizeof(a));
		a.kicker = "SERVER SWAP";
		a.say = va("%s wants to move the match to", p->by);
		a.to = p->to;
		a.yes_off = mt->map_running ? "ONCE THIS MAP ENDS" : NULL;
		a.yes = HIT_AR_ASK_SWAP_YES;
		a.no = HIT_AR_ASK_SWAP_NO;
		y = Ar_AskCard(right, y, &a) + AR_ASK_GAP;
	}
	if (mt->al_open && mt->al_by[0] && !Ar_MyVote(mt)) {
		memset(&a, 0, sizeof(a));
		a.kicker = "ANTILAG BUILD";
		a.say = va("%s proposed playing on the antilag build. Everyone has to accept.", mt->al_by);
		a.yes = HIT_AR_ASK_AL_YES;
		a.no = HIT_AR_ASK_AL_NO;
		Ar_AskCard(right, y, &a);
	}
}

float Arranged_Controls(float dy, float e)
{
	const qwl_mm_t *mt = Arranged_Session();
	float old, right = CW - ROOM_SIDE_X, x = right, y = BAR_H + ROOM_MODE_Y + dy;
	if (!Match_Arranged() || e <= 0) return right;
	old = PushAlpha(e);
	if (Ar_SwapOpen(mt)) x = Ar_Control(x, y, HIT_AR_SERVER, BTN_MUTED, "CHANGE SERVER") - AR_BTN_GAP;   // (its plate: Ar_Plates)
	if (mt->al_offered) x = Ar_Control(x, y, HIT_AR_ANTILAG, BTN_MUTED, "ANTILAG VOTE") - AR_BTN_GAP;   // (its plate: Ar_Plates)
	PopAlpha(old);
	return Ar_SwapOpen(mt) || mt->al_offered ? x + AR_BTN_GAP : right;   // (none drawn: the room's right)
}

// A plate of words under the controls, its right edge `right`, its top y:
// `label` over its value, big (drawn by `value`, which says its width,
// ending at the plate's right). Its width.
typedef float (*ar_plate_fn)(const qwl_mm_t *mt, float right, float cy, qwl_text_t t);
static float Ar_Plate(const qwl_mm_t *mt, float right, float y, const char *label, ar_plate_fn value)
{
	qwl_text_t lab = TLabel(AR_WHERE_LAB_PX, COL_FG_DIM), big = THead(AR_WHERE_PX, COL_WHITE);
	float vw, lw;
	lab.track = 0.3f;
	lw = UI_TextWidth(lab, label);
	UI_TextAt(right - lw, y, lab, label);
	vw = value(mt, right, y + UI_CapHeight(lab) + AR_WHERE_GAP + UI_CapHeight(big) / 2, big);
	return max(lw, vw);
}

// ...SERVER's: its flag and city.
static float Ar_PlateServer(const qwl_mm_t *mt, float right, float cy, qwl_text_t t)
{
	float fh = UI_CapHeight(t) * AR_FLAG_K, w = Ar_ServerW(fh, t, mt->region);
	Ar_Server(right - w, cy, fh, t, mt->region);
	return w;
}

// ...ANTILAG's: where its vote stands, in its colour.
static float Ar_PlateAntilag(const qwl_mm_t *mt, float right, float cy, qwl_text_t t)
{
	const char *say = Ar_AntilagState(mt, &t.color);
	float w = UI_TextWidth(t, say);
	UI_TextAt(right - w, cy - UI_CapHeight(t) / 2, t, say);
	return w;
}

// What the match stands on, plates under the controls from y, right-aligned
// at `right`: SERVER, and ANTILAG left of it while its vote's offered. Their bottom.
static float Ar_Plates(const qwl_mm_t *mt, float right, float y)
{
	float x = right;
	if (mt->region[0]) x -= Ar_Plate(mt, x, y, "SERVER", Ar_PlateServer) + AR_PLATE_GAP;
	if (mt->al_offered) Ar_Plate(mt, x, y, "ANTILAG", Ar_PlateAntilag);
	return y + UI_CapHeight(TLabel(AR_WHERE_LAB_PX, COL_FG_DIM)) + AR_WHERE_GAP + UI_CapHeight(THead(AR_WHERE_PX, COL_WHITE));
}

void Arranged_Asks(float dy, float e)
{
	const qwl_mm_t *mt = Arranged_Session();
	float old, right = CW - ROOM_SIDE_X, y = BAR_H + ROOM_MODE_Y + dy + AR_BTN_H + AR_WHERE_TOP;
	if (!Match_Arranged() || e <= 0) return;
	old = PushAlpha(e);
	y = Ar_Plates(mt, right, y);
	Ar_Asks(mt, right, y + AR_ASK_GAP * 2);
	PopAlpha(old);
}

void Arranged_Leave(qwl_rect_t r, float e)
{
	float old;
	if (!Match_Arranged() || e <= 0) return;
	old = PushAlpha(e);
	Ar_Control(r.x + r.w, r.y + (r.h - AR_BTN_H) / 2, HIT_AR_LEAVE, BTN_DANGER, "LEAVE LOBBY");
	PopAlpha(old);
}

// ---------------------------------------------------------------------------
// ANTILAG: a tally over a meter (a segment a voter, yours first), each side's
// voters in a panel of its own, an answer a disc each; what it is under them

// A dialog's paragraphs, n of them: their height with the gaps after them
// at w wide; drawn from (x, y), the same.
#define AR_LINES 3
static float Ar_LinesH(const char *const *l, int n, float w)
{
	float h = 0;
	int i;
	for (i = 0; i < n; i++) h += UI_ParagraphHeight(TBody(AR_BODY_PX, COL_FG_2), w, AR_LINE_H, l[i]) + AR_NOTE_GAP;
	return h;
}

static float Ar_DrawLines(float x, float y, float w, const char *const *l, int n)
{
	float y0 = y;
	int i;
	for (i = 0; i < n; i++) y += UI_Paragraph(x, y, TBody(AR_BODY_PX, COL_FG_2), w, AR_LINE_H, l[i]) + AR_NOTE_GAP;
	return y - y0;
}

// ANTILAG's words into l (AR_LINES at most): what it is, and where it
// stands when the first map's on (or the server's up already); how many.
static int Ar_AntilagLines(const qwl_mm_t *mt, const char **l)
{
	int n = 0;
	l[n++] = "Play this match on the antilag build. Everyone in the lobby has to accept: if anyone declines or doesn't answer, "
	         "it runs standard.";
	if (!mt->al_open) l[n++] = "The first map has started: this is settled for the rest of the series.";
	else if (mt->status == QWL_SS_ACTIVE)
		l[n++] = "The server is already up: if everyone accepts it restarts on the antilag build and you all reconnect. "
		         "Open until the first map starts.";
	return n;
}

// ANTILAG's title: where its vote stands.
static const char *Ar_AntilagHead(const qwl_mm_t *mt)
{
	int waiting = mt->al_total - mt->al_yes - mt->al_no;
	switch (Ar_AlState(mt)) {
	case AR_AL_ON: return "ACCEPTED BY EVERYONE";
	case AR_AL_DECLINED: return "DECLINED: IT RUNS STANDARD";
	case AR_AL_WAITING: return va("WAITING ON %d %s", waiting, waiting == 1 ? "PLAYER" : "PLAYERS");
	case AR_AL_NONE: break;
	}
	return "NOT PROPOSED YET";
}

// An answer's colour: yes the win's, no the loss's, none faint.
static color_t Ar_AnswerColor(int vote)
{
	return vote > 0 ? COL_WIN : vote < 0 ? COL_LOSS : COL_SURFACE_3;
}

// An answer as a disc centred on (cx, cy): yes ticked, no crossed, none an
// empty ring.
static void Ar_AnswerDot(float cx, float cy, int vote)
{
	float r = AR_DOT / 2, k = r * 0.42f;
	if (!vote) {
		UI_Circle(cx, cy, r, COL_SURFACE_3);
		UI_Circle(cx, cy, r - WP(3), COL_SURFACE);
		return;
	}
	UI_Circle(cx, cy, r, Ar_AnswerColor(vote));
	if (vote > 0) UI_PicTint(Rect(cx - k * 1.2f, cy - k * 1.2f, k * 2.4f, k * 2.4f), "icon-check", COL_BG, 1.0f);
	else {
		UI_Line(cx - k, cy - k, cx + k, cy + k, WP(2.5f), COL_BG);
		UI_Line(cx - k, cy + k, cx + k, cy - k, WP(2.5f), COL_BG);
	}
}

// The tally's height: its figures' caps, the labels under them.
static float Ar_TallyH(void)
{
	return UI_CapHeight(THead(AR_TALLY_PX, COL_WHITE)) + AR_NOTE_GAP + WP(4) + UI_CapHeight(TLabel(AR_LABEL_PX, COL_FG_DIM));
}

// The tally: how many have accepted of everyone in the lobby, big, and the
// meter beside it (a segment a voter: yours first, then theirs, each in its
// answer's colour), who raised it under it. Its height.
static float Ar_Tally(qwl_rect_t room, const qwl_mm_t *mt)
{
	qwl_text_t big = THead(AR_TALLY_PX, COL_WHITE), of = THead(AR_TALLY_PX, COL_FG_DIM), lab = TLabel(AR_LABEL_PX, COL_FG_DIM);
	const char *yes = va("%d", mt->al_yes), *all = va(" / %d", mt->al_total);
	float x = room.x, ch = UI_CapHeight(big), mx, mw, sw;
	int i, k = 0, side;
	lab.track = 0.3f;
	x += UI_TextAt(x, room.y, big, yes);
	x += UI_TextAt(x, room.y, of, all);
	UI_TextAt(room.x, room.y + ch + AR_NOTE_GAP + WP(4), lab, "ACCEPTED");
	mx = x + WP(28);
	mw = room.x + room.w - mx;
	sw = mt->al_total > 0 ? (mw - (mt->al_total - 1) * AR_SEG_GAP) / mt->al_total : mw;
	for (side = 0; side < 2; side++) {   // (yours first, then theirs)
		for (i = 0; i < mt->n_players && k < mt->al_total; i++) {
			const qwl_mm_player_t *p = &mt->players[i];
			qwl_rect_t seg = Rect(mx + k * (sw + AR_SEG_GAP), room.y + ch / 2 - AR_METER_H / 2, sw, AR_METER_H);
			if ((p->team == Ar_Mine(mt)) != (side == 0)) continue;
			UI_NineSliceTint(seg, AR_METER_H / 2, "rr-white", Ar_AnswerColor(p->antilag), 1.0f);
			k++;
		}
	}
	if (mt->al_by[0]) UI_TextAt(mx, room.y + ch + AR_NOTE_GAP + WP(4), lab, va("RAISED BY %s", UI_Upper(mt->al_by)));
	UI_TextBox(Rect(mx, room.y + ch + AR_NOTE_GAP + WP(4), mw, 0), lab, HA_RIGHT, VA_TOP, "EVERYONE HAS TO ACCEPT");
	return Ar_TallyH();
}

// A side's panel (r): its name in its colour, whose side it is, then a
// voter a row, their answer's disc at the row's end.
static void Ar_SidePanel(qwl_rect_t r, const qwl_mm_t *mt, int side)
{
	qbool ours = side == (Ar_Mine(mt) ? Ar_Mine(mt) : 1);
	qwl_text_t head = THead(AR_HEAD_PX, Match_SideColor(!ours)), who = TLabel(AR_LABEL_PX, COL_FG_DIM), n = TBody(AR_NAME_PX, COL_FG);
	const char *name = mt->team_name[side - 1][0] ? UI_Upper(mt->team_name[side - 1]) : side == 1 ? "TEAM 1" : "TEAM 2";
	float x = r.x + AR_PANEL_PAD, w = r.w - 2 * AR_PANEL_PAD, y = r.y + AR_PANEL_HEAD;
	int i;
	who.track = 0.3f;
	UI_NineSliceTint(r, WP(10), "rr-white", COL_SURFACE, 1.0f);
	UI_TextFit(x, r.y + (AR_PANEL_HEAD - UI_CapHeight(head)) / 2, head, w - WP(90), name);
	UI_TextBox(Rect(x, r.y, w, AR_PANEL_HEAD), who, HA_RIGHT, VA_MIDDLE, ours ? "YOUR SIDE" : "THEIR SIDE");
	UI_Line(r.x, y, r.x + r.w, y, 1, COL_RULE_FAINT);
	for (i = 0; i < mt->n_players; i++) {
		const qwl_mm_player_t *p = &mt->players[i];
		if (p->team != side) continue;
		n.color = p->antilag ? COL_FG : COL_FG_2;
		UI_TextFit(x, y + (AR_ROW_H - UI_CapHeight(n)) / 2, n, w - AR_DOT - WP(12), p->me ? va("%s (YOU)", p->name) : p->name);
		Ar_AnswerDot(x + w - AR_DOT / 2, y + AR_ROW_H / 2, p->antilag);
		y += AR_ROW_H;
	}
}

// Each side's voters (the most either has: the panels as tall).
static int Ar_SideRows(const qwl_mm_t *mt)
{
	int side[3] = { 0, 0, 0 }, i;
	for (i = 0; i < mt->n_players; i++) side[bound(0, mt->players[i].team, 2)]++;   // (0..2: the parser's)
	return max(side[1], side[2]);
}

static float Ar_AntilagH(const qwl_mm_t *mt)
{
	const char *l[AR_LINES];
	int n = Ar_AntilagLines(mt, l);
	float panels = AR_PANEL_HEAD + Ar_SideRows(mt) * AR_ROW_H + AR_PANEL_PAD;
	return Ar_TallyH() + WP(24) + panels + WP(18) + Ar_LinesH(l, n, AR_DLG_W - 2 * DIALOG_PAD);
}

static void Ar_DrawAntilag(qwl_rect_t room, const qwl_mm_t *mt)
{
	const char *l[AR_LINES];
	int mine = Ar_Mine(mt), n = Ar_AntilagLines(mt, l);
	float y = room.y + Ar_Tally(room, mt) + WP(24), cw = (room.w - AR_COL_GAP) / 2;
	float ph = AR_PANEL_HEAD + Ar_SideRows(mt) * AR_ROW_H + AR_PANEL_PAD;
	Ar_SidePanel(Rect(room.x, y, cw, ph), mt, mine ? mine : 1);
	Ar_SidePanel(Rect(room.x + cw + AR_COL_GAP, y, cw, ph), mt, mine == 2 ? 1 : 2);
	Ar_DrawLines(room.x, y + ph + WP(18), room.w, l, n);
}

// ---------------------------------------------------------------------------
// SERVER

// The servers a swap can go to: the match's continent's, up, not the one it's on.
static void Ar_Targets(const qwl_mm_t *mt)
{
	const char *cont = "";
	int i;
	QWL_API_Regions(&ar_servers);
	for (i = 0; i < ar_servers.count; i++) if (!strcmp(ar_servers.items[i].id, mt->region)) cont = ar_servers.items[i].continent;
	ar_n_regions = 0;
	for (i = 0; i < ar_servers.count && ar_n_regions < QWL_REGIONS; i++) {
		const char *id = ar_servers.items[i].id;
		if (!ar_servers.items[i].available || strcmp(ar_servers.items[i].continent, cont) || !strcmp(id, mt->region)) continue;
		strlcpy(ar_regions[ar_n_regions++], id, sizeof(ar_regions[0]));
	}
}

// The swaps proposed before (answered or let go) listed, AR_HISTORY at most:
// how many; their height under BEFORE; drawn at (x, y), newest first.
static int Ar_HistoryN(const qwl_mm_t *mt)
{
	int i, n = 0;
	for (i = 0; i < mt->n_swaps && n < AR_HISTORY; i++) n += strcmp(mt->swaps[i].status, "pending") != 0;
	return n;
}

static float Ar_HistoryH(const qwl_mm_t *mt)
{
	int n = Ar_HistoryN(mt);
	return n ? AR_NOTE_GAP + AR_HEAD_H + n * AR_ROW_H : 0;
}

static void Ar_DrawHistory(float x, float y, float w, const qwl_mm_t *mt)
{
	qwl_text_t h = TLabel(AR_LABEL_PX, COL_FG_DIM), r = TBody(AR_BODY_PX, COL_FG_2);
	int i, n = 0;
	if (!Ar_HistoryN(mt)) return;
	h.track = 0.3f;
	UI_TextAt(x, y + AR_NOTE_GAP, h, "BEFORE");
	y += AR_NOTE_GAP + AR_HEAD_H;
	for (i = 0; i < mt->n_swaps && n < AR_HISTORY; i++) {
		const qwl_mm_swap_t *sw = &mt->swaps[i];
		if (!strcmp(sw->status, "pending")) continue;
		UI_TextFit(x, y, r, w, va("%s to %s  -  %s by %s", Match_ServerCity(sw->from), Match_ServerCity(sw->to),
		                          !strcmp(sw->status, "failed") ? "couldn't move" : sw->status, sw->by));
		y += AR_ROW_H;
		n++;
	}
}

// What SERVER says under PLAYING ON (for immediate use: va's ring): the swap
// waiting, yours or theirs; else whether there's a server to suggest (the
// frame's, Ar_Targets).
static const char *Ar_ServerLine(const qwl_mm_t *mt)
{
	const qwl_mm_swap_t *p = Ar_Pending(mt);
	if (p && p->team == Ar_Mine(mt)) return va("Move to %s: suggested by your side, waiting on the other team.", Match_ServerCity(p->to));
	if (p && mt->map_running)
		return va("%s suggests %s. A map is being played: you can accept once it ends.", p->by, Match_ServerCity(p->to));
	if (p) return va("%s suggests %s. Accepting moves the match as soon as the new server is up.", p->by, Match_ServerCity(p->to));
	return ar_n_regions ? "Suggest a server. The other team has to accept before anything moves."
	                    : "No other server on this continent is up right now.";
}

// A server's chip: its flag and city (`chip`), its width.
static float Ar_ChipW(qwl_text_t chip, const char *region)
{
	return Ar_ServerW(UI_CapHeight(chip) * AR_FLAG_K, chip, region) + AR_CHIP_PAD;
}

// The servers to suggest (the frame's, Ar_Targets), a chip each, wrapping at
// w (none while a swap's waiting): their rows' height; drawn from (x, y), the same.
static float Ar_ChipsH(const qwl_mm_t *mt, float w)
{
	qwl_text_t chip = TLabel(AR_LABEL_PX, COL_FG);
	float cx = 0, h = AR_CHIP_H;
	int i;
	if (Ar_Pending(mt) || !ar_n_regions) return 0;
	for (i = 0; i < ar_n_regions; i++) {
		float cw = Ar_ChipW(chip, ar_regions[i]);
		if (cx + cw > w) { cx = 0; h += AR_CHIP_H + AR_CHIP_GAP; }
		cx += cw + AR_CHIP_GAP;
	}
	return h + AR_NOTE_GAP;
}

static void Ar_DrawChips(float x, float y, float w, const qwl_mm_t *mt)
{
	qwl_text_t chip = TLabel(AR_LABEL_PX, COL_FG);
	float cx = x;
	int i;
	if (Ar_Pending(mt)) return;
	for (i = 0; i < ar_n_regions; i++) {
		float cw = Ar_ChipW(chip, ar_regions[i]);
		if (cx + cw > x + w) { cx = x; y += AR_CHIP_H + AR_CHIP_GAP; }
		UI_Button(HIT_AR_REGION0 + i, Rect(cx, y, cw, AR_CHIP_H), BTN_MUTED, "", 0);   // (its flag and city over it)
		Ar_Server(cx + AR_CHIP_PAD / 2, y + AR_CHIP_H / 2, UI_CapHeight(chip) * AR_FLAG_K, chip, ar_regions[i]);
		cx += cw + AR_CHIP_GAP;
	}
}

static float Ar_ServerH(const qwl_mm_t *mt)
{
	const char *line = Ar_ServerLine(mt);
	float w = AR_DLG_W - 2 * DIALOG_PAD;
	float top = AR_HEAD_H + UI_CapHeight(THead(AR_HEAD_PX, COL_WHITE)) + AR_NOTE_GAP * 2;
	return top + Ar_LinesH(&line, 1, w) + Ar_ChipsH(mt, w) + Ar_HistoryH(mt);
}

static void Ar_DrawServer(qwl_rect_t room, const qwl_mm_t *mt)
{
	qwl_text_t big = THead(AR_HEAD_PX, COL_WHITE);
	const char *line = Ar_ServerLine(mt);
	float y = room.y;
	UI_TextAt(room.x, y, TLabel(AR_LABEL_PX, COL_FG_DIM), "PLAYING ON");
	Ar_Server(room.x, y + AR_HEAD_H + UI_CapHeight(big) / 2, UI_CapHeight(big) * AR_FLAG_K, big, mt->region);
	y += AR_HEAD_H + UI_CapHeight(big) + AR_NOTE_GAP * 2;
	y += Ar_DrawLines(room.x, y, room.w, &line, 1);
	Ar_DrawChips(room.x, y, room.w, mt);
	Ar_DrawHistory(room.x, y + Ar_ChipsH(mt, room.w), room.w, mt);
}

// ---------------------------------------------------------------------------
// (mock) qwl_mock veto

#define AR_MOCK_TURN  30.0   // a turn's clock
#define AR_MOCK_THEIR 3.0    // the other captain's pick or ban, this long into theirs
#define AR_MOCK_SIDE  6      // players a side (a roster's worth: more than a queue's four)
#define AR_MOCK_ME    1      // your user id (your side's captain); theirs (the other side's first):
#define AR_MOCK_THEM  (AR_MOCK_SIDE + 1)

// The mock's next turn: the other captain's after yours, yours after theirs;
// picks till the series but one is picked, then bans till one map's left
// (the decider, the veto done).
static void Ar_MockNext(void)
{
	qwl_mm_t *m = &ar_mock.mm;
	int i, picked = 0, free_n = 0, last = -1;
	for (i = 0; i < m->n_veto; i++) {
		picked += m->veto[i].picked != 0;
		if (!m->veto[i].picked && !m->veto[i].banned) { free_n++; last = i; }
	}
	m->veto_ban = picked >= m->bestof - 1;
	if (m->veto_ban && free_n == 1) {   // the one left decides
		m->veto[last].decider = true;
		strlcpy(m->series[m->n_series++].map, m->veto[last].map, sizeof(m->series[0].map));
		m->status = QWL_SS_SPAWNING;
		m->banner_id = 0;
		return;
	}
	m->banner_id = m->banner_id == AR_MOCK_ME ? AR_MOCK_THEM : AR_MOCK_ME;
	m->veto_deadline = Sys_DoubleTime() + AR_MOCK_TURN;
	ar_mock.turn_at = Sys_DoubleTime();
}

// The mock's turn taken on map i (picked or banned by whose turn it is).
static void Ar_MockVeto(int i)
{
	qwl_mm_t *m = &ar_mock.mm;
	int side = m->banner_id == AR_MOCK_ME ? 1 : 2;
	if (i < 0 || i >= m->n_veto || m->veto[i].picked || m->veto[i].banned || m->status != QWL_SS_BANNING) return;
	if (m->veto_ban) m->veto[i].banned = side;
	else {
		m->veto[i].picked = side;
		if (m->n_series < QWL_MM_SERIES) strlcpy(m->series[m->n_series++].map, m->veto[i].map, sizeof(m->series[0].map));
	}
	Ar_MockNext();
}

// Each frame the mock's up: the other captain takes their turn a moment in.
static void Ar_MockThink(void)
{
	qwl_mm_t *m = &ar_mock.mm;
	int i;
	if (m->status != QWL_SS_BANNING || m->banner_id != AR_MOCK_THEM || Sys_DoubleTime() - ar_mock.turn_at < AR_MOCK_THEIR) return;
	for (i = m->n_veto - 1; i >= 0 && (m->veto[i].picked || m->veto[i].banned); i--) {}   // (theirs: from the pool's end)
	Ar_MockVeto(i);
}

// The mock's antilag vote recounted, your answer in it.
static void Ar_MockVote(qbool yes)
{
	qwl_mm_t *m = &ar_mock.mm;
	int i;
	m->players[0].antilag = yes ? 1 : -1;
	m->al_yes = m->al_no = 0;
	m->al_by[0] = '\0';
	for (i = 0; i < m->n_players; i++) {
		m->al_yes += m->players[i].antilag > 0;
		m->al_no += m->players[i].antilag < 0;
		if (m->players[i].antilag > 0 && !m->al_by[0]) strlcpy(m->al_by, m->players[i].name, sizeof(m->al_by));
	}
}

void Arranged_Mock(void)
{
	static const char *const pool[] = { "dm2", "dm3", "e1m2", "schloss", "phantombase", "qube", "steam" };
	qwl_mm_t *m = &ar_mock.mm;
	int i;
	memset(&ar_mock, 0, sizeof(ar_mock));
	ar_mock.on = true;
	ar_mock.for_id = Match_Id();
	m->phase = QWL_MM_MATCH;
	m->status = QWL_SS_BANNING;
	m->fixture_id = 1;
	m->lobby = QWL_LOBBY_JOINED;
	m->bestof = 3;
	m->my_team = 1;
	strlcpy(m->mode, "4on4", sizeof(m->mode));
	strlcpy(m->tournament, "QWLeague Spring Cup", sizeof(m->tournament));
	strlcpy(m->tslug, "qwleague-spring-cup", sizeof(m->tslug));
	strlcpy(m->region, "se", sizeof(m->region));
	strlcpy(m->team_name[0], "Clan 1", sizeof(m->team_name[0]));
	strlcpy(m->team_name[1], "Clan 2", sizeof(m->team_name[1]));
	m->n_players = 2 * AR_MOCK_SIDE;
	for (i = 0; i < m->n_players; i++) {
		qwl_mm_player_t *p = &m->players[i];
		p->user_id = i + 1;
		p->team = i < AR_MOCK_SIDE ? 1 : 2;
		p->me = i == 0;
		p->captain = p->user_id == AR_MOCK_ME || p->user_id == AR_MOCK_THEM;
		p->ready = true;
		snprintf(p->name, sizeof(p->name), "Player %d", i + 1);
		snprintf(p->avatar, sizeof(p->avatar), "avatar-%d", 3 + i * 5);
	}
	m->players[2].antilag = m->players[AR_MOCK_SIDE].antilag = m->players[AR_MOCK_SIDE + 3].antilag = 1;
	m->players[AR_MOCK_SIDE + 1].antilag = -1;
	m->n_veto = (int)(sizeof(pool) / sizeof(pool[0]));
	for (i = 0; i < m->n_veto; i++) strlcpy(m->veto[i].map, pool[i], sizeof(m->veto[0].map));
	m->al_offered = m->al_open = true;
	m->al_total = m->n_players;
	Ar_MockVote(true);   // (you raised it)
	m->n_swaps = 1;
	m->swaps[0].id = 1;
	m->swaps[0].team = 2;
	strlcpy(m->swaps[0].status, "pending", sizeof(m->swaps[0].status));
	strlcpy(m->swaps[0].from, "se", sizeof(m->swaps[0].from));
	strlcpy(m->swaps[0].to, "de", sizeof(m->swaps[0].to));
	QWL_API_Regions(&ar_servers);   // (a server the API has, on the mock's continent, if it's said: its city on the card)
	for (i = 0; i < ar_servers.count; i++) {
		const char *id = ar_servers.items[i].id;
		if (!ar_servers.items[i].available || strcmp(ar_servers.items[i].continent, "eu") || !strcmp(id, m->region)) continue;
		strlcpy(m->swaps[0].to, id, sizeof(m->swaps[0].to));
		break;
	}
	strlcpy(m->swaps[0].by, m->players[AR_MOCK_SIDE].name, sizeof(m->swaps[0].by));
	m->banner_id = AR_MOCK_THEM;   // the coin toss: yours to start
	Ar_MockNext();
}

// The mock's swap answered (yours: withdrawn), or one proposed by your side.
static void Ar_MockSwap(const char *to, qbool yes)
{
	qwl_mm_t *m = &ar_mock.mm;
	qwl_mm_swap_t *p = NULL;
	int i;
	for (i = 0; i < m->n_swaps; i++) if (!strcmp(m->swaps[i].status, "pending")) p = &m->swaps[i];
	if (p) {
		strlcpy(p->status, yes ? "accepted" : p->team == 1 ? "cancelled" : "declined", sizeof(p->status));
		if (yes) strlcpy(m->region, p->to, sizeof(m->region));
		return;
	}
	if (!to || m->n_swaps >= QWL_MM_SWAPS) return;
	memmove(&m->swaps[1], &m->swaps[0], m->n_swaps * sizeof(m->swaps[0]));   // (newest first)
	m->n_swaps++;
	memset(&m->swaps[0], 0, sizeof(m->swaps[0]));
	m->swaps[0].id = m->n_swaps;
	m->swaps[0].team = 1;
	strlcpy(m->swaps[0].status, "pending", sizeof(m->swaps[0].status));
	strlcpy(m->swaps[0].from, m->region, sizeof(m->swaps[0].from));
	strlcpy(m->swaps[0].to, to, sizeof(m->swaps[0].to));
	strlcpy(m->swaps[0].by, m->players[0].name, sizeof(m->swaps[0].by));
}

void Arranged_Persist(qwl_persist_t *p)
{
	PERSIST(p, ar_mock);
}

qbool Arranged_MockVeto(int i)
{
	const qwl_mm_t *mt = Arranged_Session();
	if (!mt || !Ar_IsMock(mt)) return false;
	if (mt->banner_id == AR_MOCK_ME) Ar_MockVeto(i);
	return true;
}

void Arranged_MockThink(void)
{
	if (Ar_IsMock(Arranged_Session())) Ar_MockThink();
}

// ---------------------------------------------------------------------------
// the dialogs

// Its buttons, as the dialog and the match stand (n: how many).
static int Ar_Buttons(const qwl_mm_t *mt, qwl_dialog_btn_t *btn)
{
	const qwl_mm_swap_t *p = Ar_Pending(mt);
	int n = 0;
	if (ar.shown == AD_ANTILAG && mt->al_open) {   // (yours as it stands said on them: pressed again, it's the same)
		int my = Ar_MyVote(mt);
		btn[n].id = HIT_AR_YES; btn[n].label = my > 0 ? "ACCEPTED" : mt->al_by[0] ? "ACCEPT" : "PROPOSE"; btn[n++].kind = BTN_PRIMARY;
		btn[n].id = HIT_AR_NO;  btn[n].label = my < 0 ? "DECLINED" : "DECLINE"; btn[n++].kind = BTN_MUTED;
	}
	else if (ar.shown == AD_SERVER && p && p->team != Ar_Mine(mt)) {
		if (!mt->map_running) { btn[n].id = HIT_AR_YES; btn[n].label = "ACCEPT"; btn[n++].kind = BTN_PRIMARY; }
		btn[n].id = HIT_AR_NO; btn[n].label = "DECLINE"; btn[n++].kind = BTN_MUTED;
	}
	else if (ar.shown == AD_SERVER && p) { btn[n].id = HIT_AR_NO; btn[n].label = "WITHDRAW"; btn[n++].kind = BTN_MUTED; }
	return n;
}

void Arranged_DrawDialogs(void)
{
	const qwl_mm_t *mt = Arranged_Session();
	double now = UI_Now();
	qwl_dialog_btn_t btn[2];
	qwl_dialog_t d;
	qwl_rect_t room;
	if (!Match_Arranged()) ar.up = AD_NONE;
	ar.k = UI_Ease(ar.k, ar.up != AD_NONE ? 1.0f : 0.0f, (float)bound(0, now - ar.last, 0.1), 12.0f);
	ar.last = now;
	if (ar.k < 0.01f || !mt) return;
	if (ar.shown == AD_SERVER) Ar_Targets(mt);   // (what it offers, this frame's)
	memset(&d, 0, sizeof(d));
	d.w = AR_DLG_W;
	d.h = ar.shown == AD_ANTILAG ? Ar_AntilagH(mt) : Ar_ServerH(mt);
	d.kicker = ar.shown == AD_ANTILAG ? "ANTILAG BUILD" : "SERVER";
	d.title = ar.shown == AD_ANTILAG ? Ar_AntilagHead(mt) : "SWAP THE SERVER";
	d.tone = COL_ACCENT;
	d.shade = d.close = HIT_AR_SHUT;
	d.btn = btn;
	d.n_btn = Ar_Buttons(mt, btn);
	room = Dialog_Begin(&d, ar.k);
	if (ar.shown == AD_ANTILAG) Ar_DrawAntilag(room, mt);
	else Ar_DrawServer(room, mt);
	Dialog_End();
}

static void Ar_Open(ar_dlg_t which)
{
	ar.up = ar.shown = which;
	Sound_Play(QWL_SND_TICK);
}

// A question answered (which: the antilag vote, or the server swap waiting):
// the mock's played out here, else sent (your own side's swap: withdrawn).
static void Ar_Answer(ar_dlg_t which, qbool yes)
{
	const qwl_mm_t *mt = Arranged_Session();
	const qwl_mm_swap_t *p = mt ? Ar_Pending(mt) : NULL;
	if (!mt) return;
	if (which == AD_ANTILAG && Ar_IsMock(mt)) Ar_MockVote(yes);
	else if (which == AD_SERVER && Ar_IsMock(mt)) Ar_MockSwap(NULL, yes && p && p->team != Ar_Mine(mt));
	else if (which == AD_ANTILAG && mt->al_open) QWL_API_AntilagVote(yes);
	else if (which == AD_SERVER && p) QWL_API_SwapAnswer(p->id, yes && p->team != Ar_Mine(mt));
	Sound_Play(yes ? QWL_SND_CONFIRM : QWL_SND_BACK);
}

qbool Arranged_Click(int id)
{
	if (id == HIT_AR_LEAVE || id == HIT_RM_LEAVE) {   // (its ready check's too: declining it is leaving)
		ar.up = AD_NONE;
		if (Ar_IsMock(Arranged_Session())) Match_MockIdle();
		else QWL_API_LobbyLeave();
		Sound_Play(QWL_SND_BACK);
	}
	else if (id == HIT_AR_ANTILAG) Ar_Open(AD_ANTILAG);
	else if (id == HIT_AR_SERVER) Ar_Open(AD_SERVER);
	else if (id == HIT_AR_SHUT) { ar.up = AD_NONE; Sound_Play(QWL_SND_BACK); }
	else if (id == HIT_AR_YES || id == HIT_AR_NO) {   // the dialog's
		Ar_Answer(ar.shown, id == HIT_AR_YES);
		ar.up = AD_NONE;
	}
	else if (id == HIT_AR_ASK_SWAP_YES || id == HIT_AR_ASK_SWAP_NO) Ar_Answer(AD_SERVER, id == HIT_AR_ASK_SWAP_YES);   // a card's
	else if (id == HIT_AR_ASK_AL_YES || id == HIT_AR_ASK_AL_NO) Ar_Answer(AD_ANTILAG, id == HIT_AR_ASK_AL_YES);
	else if (id >= HIT_AR_REGION0 && id <= HIT_AR_REGION_LAST) {
		int i = id - HIT_AR_REGION0;
		if (i < ar_n_regions && Ar_IsMock(Arranged_Session())) Ar_MockSwap(ar_regions[i], false);
		else if (i < ar_n_regions) QWL_API_SwapPropose(ar_regions[i]);   // (past them: gone since drawn)
		ar.up = AD_NONE;
		Sound_Play(QWL_SND_CONFIRM);
	}
	else return false;
	return true;
}

// A dialog up and still drawn (its view left, or the match no longer an
// arranged one: it went with it).
qbool Arranged_DialogUp(void)
{
	return ar.up != AD_NONE && Match_Arranged() && UI_Now() - ar.last <= AR_UNSEEN;
}

qbool Arranged_Key(int key)
{
	if (!Arranged_DialogUp()) ar.up = AD_NONE;   // (its view gone: it went with it)
	if (ar.up == AD_NONE || key == K_MOUSE1 || key == K_MOUSE2) return false;
	if (key == K_ESCAPE || key == K_BACKSPACE) { ar.up = AD_NONE; Sound_Play(QWL_SND_BACK); }
	return true;   // (a dialog up has the keys)
}

/*
QWLeague match — a raise of your max ping, offered while you search: a lobby
close to full that only your own max ping keeps you out of (the server's
words for it), over whatever page is up. The client's dialog: how many wait,
what's asked, the server with your max ping and the one it'd take, and that
neither it nor your saved one is promised or changed. ALLOW FOR THIS MATCH or
NO, KEEP SEARCHING, by a click only: it comes up unasked, and a key meant for
something else isn't an answer. Taken back by the server, or a match found,
it goes. The offer itself: qwl_api_cap_offer.c.
*/

#include "qwl_match_internal.h"

#define OF_W         WP(560)
#define OF_GAP       WP(20)    // between its parts...
#define OF_NOTE_GAP  WP(14)    // ...the small print under the server's row
#define OF_LINE      WP(22)    // its words' lines, the small print's
#define OF_NOTE_LINE WP(18)
#define OF_DOT_R     WP(6)     // the lobby's players: a dot each this big, this far apart
#define OF_DOT_STEP  WP(19)
#define OF_DOT_RING  WP(2)     // an empty place's ring
#define OF_ROW_H     WP(52)
#define OF_ROW_PAD   WP(16)
#define OF_FLAG_H    WP(15)
#define OF_ARROW_GAP WP(12)    // round the arrow between the two pings
#define OF_IN_T      0.25f     // it comes in over this...
#define OF_OUT_T     0.2f      // ...goes over this
#define OF_ARM_T     0.4f      // just up: a click meant for what was under it isn't its answer

static struct {
	qbool  up;
	double at, gone;        // up since; gone since (UI_Now)
	qwl_cap_offer_t o;      // what's shown, kept as it goes
	int    saved_ms;        // ...your max ping then
	qbool  searching;       // you were, the last frame
	int    error_gen;       // the last refusal told
	qbool  mock;            // qwl_mock capoffer: a made-up one, answered here
} of;

TRANSIENT static qwl_cap_offer_t offered;   // the server's (QWL_API_CapOffer)

qbool Offer_Refused(char *why, size_t n)
{
	qwl_outcome_t out = QWL_API_CapOfferOutcome();
	qbool refused = out.error_gen > of.error_gen;   // (another account's start again from 0)
	of.error_gen = out.error_gen;
	if (refused) strlcpy(why, out.error, n);
	return refused;
}

// What's offered now (cap_ms 0: nothing), asked for while you search.
static const qwl_cap_offer_t *Offer_Now(void)
{
	static const qwl_cap_offer_t none;
	qbool searching = Match_QueueState() == Q_SEARCHING, began = searching && !of.searching;
	of.searching = searching;
	if (!searching) of.mock = false;
	if (of.mock) return &of.o;
	if (!searching || Match_Mocking() || !QWL_API_HasSession()) return &none;
	if (began) QWL_API_CapOfferRenew();   // (the last search's isn't this one's)
	QWL_API_CapOffer(&offered);
	return &offered;
}

static void Offer_Think(void)
{
	const qwl_cap_offer_t *now = Offer_Now();
	qbool up = now->cap_ms > 0 && !Outcome_Up();
	if (up) {
		of.o = *now;
		of.saved_ms = Match_PingCap();
	}
	if (up == of.up) return;
	of.up = up;
	if (up) {
		of.at = UI_Now();
		Sound_Play(QWL_SND_NOTIFY);
	}
	else of.gone = UI_Now();
}

static const char *Offer_City(void)
{
	return of.o.city[0] ? of.o.city : Match_ServerName(of.o.region);
}

// The lobby at (x, y): a dot a player, those waiting lit, and "7/8 waiting".
static void Offer_Lobby(float x, float y)
{
	qwl_text_t t = TBody(WP(13), COL_FG_2);
	int i;
	for (i = 0; i < of.o.lobby; i++) {
		float cx = x + OF_DOT_R + i * OF_DOT_STEP;
		UI_Circle(cx, y + OF_DOT_R, OF_DOT_R, i < of.o.others ? COL_WIN : COL_FG_2);
		if (i >= of.o.others) UI_Circle(cx, y + OF_DOT_R, OF_DOT_R - OF_DOT_RING, COL_ROW);
	}
	UI_TextAt(x + of.o.lobby * OF_DOT_STEP + OF_DOT_R, y + OF_DOT_R - UI_CapHeight(t) / 2, t, va("%d/%d waiting", of.o.others, of.o.lobby));
}

// The server on the left; on the right your max ping and what it'd take.
static void Offer_Server(qwl_rect_t r)
{
	qwl_text_t name = TBody(WP(15), COL_FG), was = TBody(WP(15), COL_FG_2), now = THead(WP(18), COL_FG);
	const char *to = va("%d ms", of.o.cap_ms), *from = va("%d ms", of.saved_ms);
	float x = r.x + OF_ROW_PAD, right = r.x + r.w - OF_ROW_PAD, cy = r.y + r.h / 2;
	UI_Box(r, COL_ROW);
	right -= UI_TextWidth(now, to);
	UI_TextAt(right, cy - UI_CapHeight(now) / 2, now, to);
	right -= OF_ARROW_GAP + UI_TextWidth(was, ">");
	UI_TextAt(right, cy - UI_CapHeight(was) / 2, was, ">");
	right -= OF_ARROW_GAP + UI_TextWidth(was, from);
	UI_TextAt(right, cy - UI_CapHeight(was) / 2, was, from);
	if (of.o.region[0]) {
		float flag = Draw_FlagSized(x, cy, OF_FLAG_H, Match_ServerCountry(of.o.region));
		if (flag > 0) x += flag + OF_ARROW_GAP;
	}
	UI_TextFit(x, cy - UI_CapHeight(name) / 2, name, right - OF_ARROW_GAP - x, of.o.region[0] ? Offer_City() : "Ping cap");
}

void Offer_Draw(void)
{
	static const qwl_dialog_btn_t btn[] = {
		{ HIT_OFFER_ALLOW, "ALLOW FOR THIS MATCH", BTN_PRIMARY }, { HIT_OFFER_DECLINE, "NO, KEEP SEARCHING", BTN_MUTED },
	};
	qwl_text_t t = TBody(WP(15), COL_FG), nt = TBody(WP(12), COL_FG_2);
	char kick[48], title[96], note[128];
	float k, y, text_h, note_h, lobby_h, w = OF_W - 2 * DIALOG_PAD;
	qwl_dialog_t d;
	qwl_rect_t room;
	Offer_Think();
	k = of.up ? EaseOutCubic(Clamp01((float)(UI_Now() - of.at) / OF_IN_T)) : 1 - Clamp01((float)(UI_Now() - of.gone) / OF_OUT_T);
	if (!of.o.cap_ms || k <= 0) return;
	snprintf(kick, sizeof(kick), "%s%sPING CAP", UI_Upper(of.o.mode), of.o.mode[0] ? "  -  " : "");
	if (of.o.region[0]) snprintf(title, sizeof(title), "ALLOW %s?", UI_Upper(Offer_City()));
	else strlcpy(title, "RAISE YOUR PING CAP?", sizeof(title));
	snprintf(note, sizeof(note), "You could still get one of your usual servers instead. Your saved cap stays %d ms.", of.saved_ms);
	text_h = UI_ParagraphHeight(t, w, OF_LINE, of.o.text);
	note_h = UI_ParagraphHeight(nt, w, OF_NOTE_LINE, note);
	lobby_h = of.o.lobby ? 2 * OF_DOT_R + OF_GAP : 0;
	memset(&d, 0, sizeof(d));
	d.w = OF_W;
	d.h = lobby_h + text_h + OF_GAP + OF_ROW_H + OF_NOTE_GAP + note_h;
	d.kicker = kick;
	d.title = title;
	d.tone = COL_ACCENT;
	d.shade = HIT_MODAL_BACK;   // answered by its buttons only
	d.btn = btn;
	d.n_btn = (int)(sizeof(btn) / sizeof(btn[0]));
	room = Dialog_Begin(&d, k);
	y = room.y;
	if (of.o.lobby) Offer_Lobby(room.x, y);
	y += lobby_h;
	UI_Paragraph(room.x, y, t, room.w, OF_LINE, of.o.text);
	y += text_h + OF_GAP;
	Offer_Server(Rect(room.x, y, room.w, OF_ROW_H));
	UI_Paragraph(room.x, y + OF_ROW_H + OF_NOTE_GAP, nt, room.w, OF_NOTE_LINE, note);
	Dialog_End();
}

// While it's up the keys are nobody's (the mouse's stay the screen's).
qbool Offer_Key(int key)
{
	return of.up && key != K_MOUSE1 && key != K_MOUSE2;
}

qbool Offer_Click(int id)
{
	if (id != HIT_OFFER_ALLOW && id != HIT_OFFER_DECLINE) return false;
	if (!of.up || UI_Now() - of.at < OF_ARM_T) return true;
	Sound_Play(id == HIT_OFFER_ALLOW ? QWL_SND_CONFIRM : QWL_SND_BACK);
	if (of.mock) {   // (nothing sent: it goes)
		of.mock = of.up = false;
		of.gone = UI_Now();
	}
	else if (id == HIT_OFFER_ALLOW) QWL_API_CapOfferAccept(of.o.cap_ms);
	else QWL_API_CapOfferDecline();
	return true;
}

void Offer_Mock(void)
{
	static const qwl_cap_offer_t made_up = {
		.cap_ms = 44, .region = "de", .city = "Hamburg", .mode = "4on4", .others = 7, .lobby = 8,
		.text = "7 players are waiting for 4on4. Allow Hamburg (44 ms) for your next match?",
	};
	of.o = made_up;
	of.mock = of.searching = true;
}

void Offer_Persist(qwl_persist_t *p)
{
	PERSIST(p, of);
}

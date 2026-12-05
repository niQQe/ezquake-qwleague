/*
QWLeague screen — SIGN-IN, shown in place of the app while signed out: the
logo over a form standing on the ground.

qwl_mock signin [intro|error|browser|busy|reconnect] (dev) shows it while
signed in, in each of its states: the form, the splash gliding into it, the
form with a failed sign-in, waiting on the browser, signing in, a saved
session being retried. Nothing on it signs in or out: LOG IN plays out a
made-up answer (signing in, then turned down), GOOGLE / DISCORD the wait on
the browser (CANCEL back); ESC ends it.
*/

#include "qwl_menu.h"

enum {
	HIT_LOGIN_GOOGLE = QWL_HITS_SIGNIN, HIT_LOGIN_DISCORD, HIT_LOGIN_EMAIL, HIT_LOGIN_PASS,
	HIT_LOGIN_SUBMIT, HIT_LOGIN_CANCEL, HIT_LOGIN_SIGNOUT
};

// ---------------------------------------------------------------------------
// the sign-in — shown in place of the app while signed out (qwl_api_auth.c does the work)

TRANSIENT static CEditBox login_email, login_pass;   // (never persisted: a password)
static int      login_focus = 0;      // 0 email, 1 password
TRANSIENT static char     login_hint[128];      // local validation message

typedef enum { SI_MOCK_OFF, SI_MOCK_FORM, SI_MOCK_ERROR, SI_MOCK_BROWSER, SI_MOCK_BUSY, SI_MOCK_RECONNECT, SI_MOCKS } si_mock_t;
static si_mock_t si_mock;         // qwl_mock signin: the state it shows (off: the real one)...
static double    si_mock_answer;  // ...a made-up sign-in answered (turned down) at this (UI_Now; 0: none on its way)
static qbool     si_mock_google;  // ...the browser it's waiting on Google's (else Discord's)
#define SI_MOCK_WAIT 1.2f         // a made-up sign-in this long on its way

// The password wiped: never kept once it's been handed over (or the form goes).
static void Login_WipePass(void)
{
	memset(login_pass.text, 0, sizeof(login_pass.text));
	login_pass.pos = login_pass.disp = 0;
}

void Signin_Init(void)
{
	memset(&login_email, 0, sizeof(login_email));
	Login_WipePass();
	CEditBox_Init(&login_email, 40, 200);
	CEditBox_Init(&login_pass, 40, 200);
}

// Whether the form holds an email and a password; else it says so, the focus
// where one's missing.
static qbool Login_Filled(void)
{
	if (login_email.text[0] && login_pass.text[0]) return true;
	strlcpy(login_hint, "enter your email and password", sizeof(login_hint));
	login_focus = login_email.text[0] ? 1 : 0;
	return false;
}

static void Login_Submit(void)
{
	if (QWL_API_Auth().state != QWL_AUTH_IDLE || !Login_Filled()) return;
	login_hint[0] = '\0';
	QWL_API_Login(login_email.text, login_pass.text);   // (it keeps its own copy)
	Login_WipePass();
}

// The mock's LOG IN: as the real one, but nothing sent: signing in a moment,
// then turned down (Si_MockState).
static void Si_MockSubmit(void)
{
	if (!Login_Filled()) return;
	login_hint[0] = '\0';
	Login_WipePass();
	si_mock = SI_MOCK_BUSY;
	si_mock_answer = UI_Now() + SI_MOCK_WAIT;
}

// Whether qwl_mock signin is up (the screen shows the sign-in, signed in or not).
qbool Signin_Mocked(void)
{
	return si_mock != SI_MOCK_OFF;
}

// qwl_mock signin [state]: the sign-in in that state (none: the form); true when
// it was this (any other qwl_mock is the match's).
qbool Signin_Command(const char *name)
{
	static const char *const states[SI_MOCKS] = { "", "", "error", "browser", "busy", "reconnect" };
	const char *want = Cmd_Argc() > 2 ? Cmd_Argv(2) : "";
	int i;
	if (strcmp(name, "qwl_mock") || Cmd_Argc() < 2 || strcmp(Cmd_Argv(1), "signin")) return false;
	si_mock = SI_MOCK_FORM;
	si_mock_answer = 0;
	if (!strcmp(want, "intro")) {   // the splash first, gliding into it
		Splash_ReplayToSignin();
		return true;
	}
	for (i = SI_MOCK_ERROR; i < SI_MOCKS; i++) {
		if (!strcmp(want, states[i])) si_mock = (si_mock_t)i;
	}
	if (want[0] && si_mock == SI_MOCK_FORM) Com_Printf("qwl_mock signin: intro, error, browser, busy or reconnect (none: the form)\n");
	M_EnterMenu(m_qwleague);
	return true;
}

// The mock's made-up state over the real one (*a, *me; mine: where the made-up
// account lives).
static void Si_MockState(qwl_auth_t *a, const qwl_me_t **me, qwl_me_t *mine)
{
	if (si_mock == SI_MOCK_BUSY && si_mock_answer && UI_Now() >= si_mock_answer) {   // its made-up sign-in answered: turned down
		si_mock = SI_MOCK_ERROR;
		si_mock_answer = 0;
	}
	*mine = **me;
	a->state = si_mock == SI_MOCK_BROWSER ? QWL_AUTH_BROWSER : si_mock == SI_MOCK_BUSY ? QWL_AUTH_BUSY : QWL_AUTH_IDLE;
	strlcpy(a->provider, si_mock_google ? "google" : "discord", sizeof(a->provider));
	strlcpy(a->error, si_mock == SI_MOCK_ERROR ? "That email and password don't match an account." : "", sizeof(a->error));
	mine->state = si_mock == SI_MOCK_RECONNECT ? QWL_ME_FAILED : QWL_ME_READY;
	mine->retrying = si_mock == SI_MOCK_RECONNECT;
	strlcpy(mine->error, si_mock == SI_MOCK_RECONNECT ? "The server didn't answer in time." : "", sizeof(mine->error));
	*me = mine;
}

// A key into field e: a Latin-1 character (U+00A0-U+00FF, the fields take
// them: Si_Field) kept at the caret as its byte, as a pasted one is (Login_Utf8
// sends both as UTF-8; the email's drawn as '?', a byte a glyph, the caret
// where it was); anything else as the edit box takes it.
static void Login_Type(CEditBox *e, int key, wchar unichar)
{
	size_t len = strlen(e->text);
	if (unichar < 0xA0 || unichar > 0xFF) {
		CEditBox_Key(e, key, unichar);
		return;
	}
	if (len >= e->max || e->pos > len) return;
	memmove(e->text + e->pos + 1, e->text + e->pos, len - e->pos + 1);
	e->text[e->pos++] = (char)unichar;
}

// Keys while the sign-in is up. True = consumed.
qbool Login_Key(int key, wchar unichar)
{
	qwl_auth_t a = QWL_API_Auth();

	if (si_mock) {   // the mock: ESC ends it; the rest as the real one, nothing sent
		if (key == K_ESCAPE) si_mock = SI_MOCK_OFF;
		else if (si_mock == SI_MOCK_BROWSER && (key == K_BACKSPACE || key == K_ENTER)) si_mock = SI_MOCK_FORM;
		else if (si_mock == SI_MOCK_FORM || si_mock == SI_MOCK_ERROR) {
			if (key == K_TAB || key == K_UPARROW || key == K_DOWNARROW) login_focus ^= 1;
			else if (key == K_ENTER || key == KP_ENTER) Si_MockSubmit();
			else {
				Login_Type(login_focus ? &login_pass : &login_email, key, unichar);
				login_hint[0] = '\0';
			}
		}
		return true;
	}

	if (a.state == QWL_AUTH_BROWSER) {
		if (key == K_BACKSPACE || key == K_ENTER) QWL_API_CancelOAuth();
		return true;
	}
	if (a.state != QWL_AUTH_IDLE) {
		return true;
	}
	if (Me_Now()->state == QWL_ME_FAILED && Me_Now()->retrying && QWL_API_HasSession()) {   // reconnecting (no form up): ENTER tries now
		if (key == K_ENTER || key == KP_ENTER) { Fetch_Retry(); Sound_Play(QWL_SND_TICK); }
		return true;
	}
	switch (key) {
		case K_TAB:
		case K_UPARROW:
		case K_DOWNARROW:
			login_focus ^= 1;
			return true;
		case K_ENTER:
		case KP_ENTER:
			Login_Submit();
			return true;
		default:
			Login_Type(login_focus ? &login_pass : &login_email, key, unichar);
			login_hint[0] = '\0';
			return true;
	}
}

// Text as the sign-in is laid out: its charset cell's top at y (the cap line a
// font's cap top under it), from x — or centred between x and right, or
// ending at right (ha).
static void Si_Text(float x, float y, qwl_text_t t, qwl_halign_t ha, float right, const char *str)
{
	float cap = (t.font == F_DISPLAY ? QWL_DISPLAY_CAP_TOP : QWL_FONT_CAP_TOP) * t.px;
	UI_TextBox(Rect(x, y + cap, right - x, 0), t, ha, VA_TOP, str);
}

// ...in the display face, tracked; and in the body face.
static qwl_text_t Si_Display(float px, float track, color_t c) { return TS(F_DISPLAY, px, track, c); }
static qwl_text_t Si_Body(float px, color_t c) { return TS(F_BODY, px, 0, c); }

#define SI_W        360     // the form: this wide, this tall...
#define SI_H        392
#define SI_GAP      30      // ...this far under the logo
#define SI_FIELD_H  32
#define SI_BTN_H    44
#define SI_CARD_AT  0.3f    // in this long after the screen, over SI_CARD_T, rising SI_RISE
#define SI_CARD_T   0.6f
#define SI_RISE     22
#define SI_GONE     0.25f   // undrawn this long: shown afresh next time (its entrance again)
#define SI_VEIL     75      // the splash's dark over the pages' ground this thick (of 255): its cells
                            // (dark already) a little fainter than on the pages

static double si_seen;        // the screen last drawn (UI_Now)...
static double si_shown;       // ...shown since (its entrance)
static qbool  si_from_splash; // ...the splash brought the logo (it's there at once)
static double si_logo_at;     // the logo ours since (the splash gone)

// The form's field `which` (0 email, 1 password: login_focus's), an
// underline on the ground at r, its label over it.
static void Si_Field(int id, qwl_rect_t r, const char *label, int which)
{
	qbool focused = login_focus == which;
	if (focused) QWL_Host_TextLatin1();   // (typed accents: kept as Latin-1, sent as UTF-8)
	Si_Text(r.x, r.y - 14, Si_Display(10, 0.3f, focused ? COL_FG_2 : COL_FG_DIM), HA_LEFT, r.x, label);
	UI_TextLine(id, r, which ? &login_pass : &login_email, focused, which ? FIELD_SECRET : FIELD_PLAIN);
}

// In place of the form (x, y, w, h), while it waits on the browser.
static void Si_Browser(float x, float y, float w, float h, const qwl_auth_t *a)
{
	const char *p = !strcmp(a->provider, "discord") ? "DISCORD" : "GOOGLE";
	Si_Text(x, y + 80, Si_Display(11, 0.3f, COL_ACCENT), HA_CENTER, x + w, "OVER TO YOUR BROWSER");
	Si_Text(x, y + 98, Si_Display(32, 0.02f, COL_FG), HA_CENTER, x + w, va("FINISH WITH %s.", p));
	Si_Text(x, y + 150, Si_Body(13, COL_FG_DIM), HA_CENTER, x + w, "Sign in in the browser tab that just opened.");
	Si_Text(x, y + 170, Si_Body(13, COL_FG_DIM), HA_CENTER, x + w, "You'll land back here automatically.");
	UI_Button(HIT_LOGIN_CANCEL, Rect(x, y + h - SI_BTN_H, w, SI_BTN_H), BTN_MUTED, "CANCEL", 0);
}

// ...a saved session the server couldn't check (down, unreachable, a fault on
// its side): still signed in, checked again by itself; why, and TRY NOW, or
// out of it.
static void Si_Reconnect(float x, float y, float w, float h, const qwl_me_t *me)
{
	const char *why = QWL_API_Offline() ? "CAN'T REACH QWLEAGUE" : "COULDN'T CHECK YOUR SIGN-IN";
	color_t out = UI_Hover() == HIT_LOGIN_SIGNOUT ? COL_ACCENT : COL_FG_DIM;
	Si_Text(x, y + 44, Si_Display(11, 0.3f, COL_LOSS), HA_CENTER, x + w, why);
	Draw_Spinner(x + w / 2, y + 106, 18);
	Si_Text(x, y + 142, Si_Display(26, 0.04f, COL_FG), HA_CENTER, x + w, "RECONNECTING");
	UI_ParagraphCentred(x + w / 2, y + 186, TBody(13, COL_FG_2), w, 18, 2, me->error);
	Si_Text(x, y + 222, Si_Body(12, COL_FG_DIM), HA_CENTER, x + w, "You're still signed in. This tries again by itself.");
	UI_Button(Fetch_RetryId(), Rect(x, y + h - 100, w, SI_BTN_H), BTN_PRIMARY, "TRY NOW", 0.15f);
	Si_Text(x, y + h - 46, Si_Display(12, 0.2f, out), HA_CENTER, x + w, "SIGN OUT");
	UI_Region(HIT_LOGIN_SIGNOUT, Rect(x, y + h - 56, w, 32));
}

#define SI_MARK     18      // a provider's mark this big, this far in from the button's left
#define SI_MARK_IN  18

// A sign-in provider's button: its id, its plate (a nine-slice) in the
// provider's colours, its mark (drawn in its own), its name in ink.
typedef struct {
	int         id;
	const char *plate, *mark, *name;
	color_t     ink;
} si_provider_t;

// Provider p's button at r: its mark at its left, CONTINUE WITH <name> across it.
static void Si_Provider(const si_provider_t *p, qwl_rect_t r)
{
	UI_NineSlice(r, 10, p->plate, UI_Hover() == p->id ? 0.88f : 1.0f);
	UI_Pic(Rect(r.x + SI_MARK_IN, r.y + (r.h - SI_MARK) / 2, SI_MARK, SI_MARK), p->mark, 1);
	UI_TextBox(r, Si_Display(13, 0.14f, p->ink), HA_CENTER, VA_MIDDLE, va("CONTINUE WITH %s", p->name));
	UI_Region(p->id, r);
}

// The form at (x, y), w wide, h tall, standing on the ground: SIGN IN; Google
// and Discord; or email and password; err (NULL or empty: none) over LOG IN.
static void Si_Form(float x, float y, float w, float h, const char *err)
{
	si_provider_t google = { HIT_LOGIN_GOOGLE, "rr-white", "icon-google", "GOOGLE", COL_INK };   // (the colours aren't constants)
	si_provider_t discord = { HIT_LOGIN_DISCORD, "rr-discord", "icon-discord", "DISCORD", COL_WHITE };
	Si_Text(x, y, Si_Display(28, 0.06f, COL_FG), HA_CENTER, x + w, "SIGN IN");
	Si_Provider(&google, Rect(x, y + 50, w, SI_BTN_H));
	Si_Provider(&discord, Rect(x, y + 104, w, SI_BTN_H));
	{   // or
		qwl_text_t or_t = Si_Display(9, 0.3f, COL_FG_FAINT);
		float seg = (w - UI_TextWidth(or_t, "OR WITH EMAIL") - 28) / 2;
		UI_HLine(x, y + 178, seg, COL_BORDER_STRONG);
		Si_Text(x, y + 172, or_t, HA_CENTER, x + w, "OR WITH EMAIL");
		UI_HLine(x + w - seg, y + 178, seg, COL_BORDER_STRONG);
	}
	Si_Field(HIT_LOGIN_EMAIL, Rect(x, y + 218, w, SI_FIELD_H), "EMAIL", 0);
	Si_Field(HIT_LOGIN_PASS, Rect(x, y + 282, w, SI_FIELD_H), "PASSWORD", 1);
	if (err && err[0]) Si_Text(x, y + 324, Si_Body(12, COL_LOSS), HA_LEFT, x, err);
	UI_Button(HIT_LOGIN_SUBMIT, Rect(x, y + h - SI_BTN_H, w, SI_BTN_H), BTN_PRIMARY, "LOG IN", 0);
}

// The form at (x, y), in whatever state signing in is (the mock's, while it's up).
static void Draw_LoginForm(float x, float y)
{
	qwl_auth_t a = QWL_API_Auth();
	const qwl_me_t *me = Me_Now();
	qwl_me_t mock_me;
	const char *err;

	if (si_mock) Si_MockState(&a, &me, &mock_me);
	err = login_hint[0] ? login_hint : a.error;
	if (!err[0] && me->state == QWL_ME_FAILED) err = me->error;   // a session that could not be checked and is gone: say why

	if (a.state == QWL_AUTH_BROWSER) Si_Browser(x, y, SI_W, SI_H, &a);
	else if (a.state == QWL_AUTH_BUSY || me->state == QWL_ME_LOADING) {
		Si_Text(x, y + SI_H / 2 - 22, Si_Display(20, 0.1f, COL_FG_DIM), HA_CENTER, x + SI_W, "SIGNING IN...");
		Draw_Spinner(x + SI_W / 2, y + SI_H / 2 + 36, 14);
	}
	else if (me->state == QWL_ME_FAILED && me->retrying && QWL_API_HasSession()) Si_Reconnect(x, y, SI_W, SI_H, me);
	else Si_Form(x, y, SI_W, SI_H, err);
}

// The ground it stands on: the pages' own (their cells, under it) faint under
// the splash's dark, a warm light low behind the form, the splash's embers
// (they carry on from it).
static void Si_Ground(void)
{
	float pulse = 0.5f + 0.5f * (float)sin(UI_AnimTime() * 1.1);
	UI_Fill(Rect(0, 0, CW, CH), QWL_RGB(QWL_HEX_SHADE, SI_VEIL));
	UI_BlendAdd();
	UI_PicTint(RCentered(Rect(CW / 2, CH * 0.72f, 0, 0), CW * 0.9f, CH * 0.8f), "glow-white", COL_ACCENT, 0.05f + 0.02f * pulse);
	UI_BlendNormal();
	Draw_SplashEmbers(1);
}

/*
Signed out (or still checking a saved session): the whole screen is the
sign-in — the logo over the form, both standing on the splash's ground (no
card), how to get an account under it; the site's broadcast along the foot
while one's up. Nothing of the app shows
until /api/me has said who we are. The splash glides its logo into place and
hands it over; signed out here (no splash), the logo slams in white-hot and
cools, and the form rises in under it.
*/
void Draw_SignInScreen(void)
{
	double now = UI_Now();
	qwl_rect_t logo = Splash_RestRect();
	float ce, o, x = (CW - SI_W) / 2, y = logo.y + logo.h + SI_GAP;

	if (now - si_seen > SI_GONE) {   // shown afresh: its entrance
		si_shown = now;
		si_from_splash = Splash_Up();
		si_logo_at = 0;
	}
	si_seen = now;
	Si_Ground();
	if (!Splash_Up()) {   // the logo's ours once the splash is gone (till then it's gliding here in it)
		if (!si_logo_at) si_logo_at = now;
		if (si_from_splash) Draw_RestingLogo(si_logo_at);
		else Draw_ArrivingLogo(si_logo_at);   // (no splash brought it: its own way in)
	}

	ce = EaseOutCubic(Clamp01((float)(now - si_shown - SI_CARD_AT) / SI_CARD_T));
	o = PushAlpha(ce);
	y += SI_RISE * (1 - ce);
	Draw_LoginForm(x, y);
	Si_Text(0, y + SI_H + 24, Si_Body(12, COL_FG_DIM), HA_CENTER, CW, va("New to QWLeague? Make your account at %s", QWL_API_Host()));

	Draw_SystemMessage(Rect(0, CH - FOOT_H, CW, FOOT_H), 40, CW - 40);   // the site's broadcast along the foot while one's up (an outage said before you sign in)
	PopAlpha(o);
}

// ---------------------------------------------------------------------------
// input (the screen shows the sign-in instead of the pages while signed out)

// A click on the mock: as the real ones play out, nothing sent. True when it
// was one of the sign-in's.
static qbool Si_MockClick(int id)
{
	if (id == HIT_LOGIN_GOOGLE || id == HIT_LOGIN_DISCORD) {
		si_mock_google = id == HIT_LOGIN_GOOGLE;
		si_mock = SI_MOCK_BROWSER;
		Sound_Play(QWL_SND_CONFIRM);
	}
	else if (id == HIT_LOGIN_EMAIL) login_focus = 0;
	else if (id == HIT_LOGIN_PASS) login_focus = 1;
	else if (id == HIT_LOGIN_SUBMIT) Si_MockSubmit();
	else if (id == HIT_LOGIN_CANCEL || id == HIT_LOGIN_SIGNOUT) { si_mock = SI_MOCK_FORM; Sound_Play(QWL_SND_BACK); }
	else return false;
	return true;
}

qbool Signin_Click(int id)
{
	if (si_mock) return Si_MockClick(id);
	if (id == HIT_LOGIN_GOOGLE) { QWL_API_OAuth("google"); Sound_Play(QWL_SND_CONFIRM); }
	else if (id == HIT_LOGIN_DISCORD) { QWL_API_OAuth("discord"); Sound_Play(QWL_SND_CONFIRM); }
	else if (id == HIT_LOGIN_EMAIL) login_focus = 0;
	else if (id == HIT_LOGIN_PASS) login_focus = 1;
	else if (id == HIT_LOGIN_SUBMIT) Login_Submit();
	else if (id == HIT_LOGIN_CANCEL) QWL_API_CancelOAuth();
	else if (id == HIT_LOGIN_SIGNOUT) { QWL_API_Logout(); Sound_Play(QWL_SND_BACK); }
	else return false;
	return true;
}

void Signin_Persist(qwl_persist_t *p)
{
	PERSIST(p, login_focus);
	PERSIST(p, si_mock);
	PERSIST(p, si_mock_answer);
	PERSIST(p, si_mock_google);
	PERSIST(p, si_seen);
	PERSIST(p, si_shown);
	PERSIST(p, si_from_splash);
	PERSIST(p, si_logo_at);
}

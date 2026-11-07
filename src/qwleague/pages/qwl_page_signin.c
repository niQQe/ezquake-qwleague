/*
QWLeague screen — SIGN-IN: the login card shown while signed out.
*/

#include "qwl_menu.h"

enum {
	HIT_LOGIN_GOOGLE = QWL_HITS_SIGNIN, HIT_LOGIN_DISCORD, HIT_LOGIN_EMAIL, HIT_LOGIN_PASS,
	HIT_LOGIN_SUBMIT, HIT_LOGIN_CANCEL, HIT_LOGIN_SIGNOUT
};

// ---------------------------------------------------------------------------
// sign-in card — shown on PLAY while signed out (qwl_api_auth.c does the work)

TRANSIENT static CEditBox login_email, login_pass;   // (never persisted: a password)
static int      login_focus = 0;      // 0 email, 1 password
TRANSIENT static char     login_hint[128];      // local validation message

// The password wiped: never kept once it's been handed over (or the card goes).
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

static void Login_Submit(void)
{
	if (QWL_API_Auth().state != QWL_AUTH_IDLE) {
		return;
	}
	if (!login_email.text[0] || !login_pass.text[0]) {
		strlcpy(login_hint, "enter your email and password", sizeof(login_hint));
		login_focus = login_email.text[0] ? 1 : 0;
		return;
	}
	login_hint[0] = '\0';
	QWL_API_Login(login_email.text, login_pass.text);   // (it keeps its own copy)
	Login_WipePass();
}

// Keys while the card is up. True = consumed.
qbool Login_Key(int key, wchar unichar)
{
	qwl_auth_t a = QWL_API_Auth();

	if (a.state == QWL_AUTH_BROWSER) {
		if (key == K_BACKSPACE || key == K_ENTER) QWL_API_CancelOAuth();
		return true;
	}
	if (a.state != QWL_AUTH_IDLE) {
		return true;
	}
	if (Me_Now()->state == QWL_ME_FAILED && Me_Now()->retrying && QWL_API_HasSession()) {   // reconnecting (no form up): ENTER tries now
		if (key == K_ENTER || key == KP_ENTER) { Fetch_Retry(); UI_Sound(QWL_SND_TICK); }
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
			CEditBox_Key(login_focus ? &login_pass : &login_email, key, unichar);
			login_hint[0] = '\0';
			return true;
	}
}

// Text as the card is laid out: its charset cell's top at y (the cap line a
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

// A field with its label over it.
static void Draw_Field(int id, float x, float y, float w, const char *label, CEditBox *e, qbool focused, qbool secret)
{
	Si_Text(x, y - 15, Si_Display(10, 0.3f, COL_FG_DIM), HA_LEFT, x, label);
	UI_TextField(id, Rect(x, y, w, 36), e, NULL, focused, secret);
}

#define LOGIN_W 420
#define LOGIN_H 322

static void Draw_LoginCard(float x, float y)
{
	float w = LOGIN_W, h = LOGIN_H;
	float ix = x + 28, iw = w - 56;
	qwl_auth_t a = QWL_API_Auth();
	const qwl_me_t *me = Me_Now();
	const char *err = login_hint[0] ? login_hint : a.error;

	// a session that could not be checked and is gone: say why
	if (!err[0] && me->state == QWL_ME_FAILED) {
		err = me->error;
	}

	UI_NineSlice(Rect(x, y, w, h), 16, "rr-surface", 1.0f);

	if (a.state == QWL_AUTH_BROWSER) {
		const char *p = !strcmp(a.provider, "discord") ? "DISCORD" : "GOOGLE";
		Si_Text(x, y + 76, Si_Display(11, 0.3f, COL_ACCENT), HA_CENTER, x + w, "OVER TO YOUR BROWSER");
		Si_Text(x, y + 94, Si_Display(32, 0.02f, COL_FG), HA_CENTER, x + w, va("FINISH WITH %s.", p));
		Si_Text(x, y + 146, Si_Body(13, COL_FG_DIM), HA_CENTER, x + w, "Sign in in the browser tab that just opened.");
		Si_Text(x, y + 166, Si_Body(13, COL_FG_DIM), HA_CENTER, x + w, "You'll land back here automatically.");
		Si_Text(ix, y + h - 59, Si_Display(14, 0.1f, UI_Hover() == HIT_LOGIN_CANCEL ? COL_ACCENT : COL_FG), HA_CENTER, ix + iw, "CANCEL");
		UI_Region(HIT_LOGIN_CANCEL, Rect(ix, y + h - 70, iw, 40));
		return;
	}
	if (a.state == QWL_AUTH_BUSY || me->state == QWL_ME_LOADING) {
		Si_Text(x, y + h / 2 - 12, Si_Display(20, 0.1f, COL_FG_DIM), HA_CENTER, x + w, "SIGNING IN...");
		Draw_Spinner(x + w / 2, y + h / 2 + 46, 14);
		return;
	}
	// a saved session the server couldn't check (down, unreachable, a fault on
	// its side): still signed in, checked again by itself; why, and TRY NOW
	if (me->state == QWL_ME_FAILED && me->retrying && QWL_API_HasSession()) {
		Si_Text(x, y + 40, Si_Display(11, 0.3f, COL_LOSS), HA_CENTER, x + w, QWL_API_Offline() ? "CAN'T REACH QWLEAGUE" : "COULDN'T CHECK YOUR SIGN-IN");
		Draw_Spinner(x + w / 2, y + 96, 18);
		Si_Text(x, y + 130, Si_Display(26, 0.04f, COL_FG), HA_CENTER, x + w, "RECONNECTING");
		UI_ParagraphCentred(x + w / 2, y + 172, TBody(13, COL_FG_2), iw, 18, 2, me->error);
		Si_Text(x, y + 206, Si_Body(12, COL_FG_DIM), HA_CENTER, x + w, "You're still signed in. This tries again by itself.");
		UI_Button(Fetch_RetryId(), Rect(ix, y + h - 96, iw, 40), BTN_PRIMARY, "TRY NOW", 0.15f);
		// ...or out of it: another account, or none
		Si_Text(ix, y + h - 41, Si_Display(12, 0.2f, UI_Hover() == HIT_LOGIN_SIGNOUT ? COL_ACCENT : COL_FG_DIM), HA_CENTER, ix + iw, "SIGN OUT");
		UI_Region(HIT_LOGIN_SIGNOUT, Rect(ix, y + h - 50, iw, 32));
		return;
	}

	Si_Text(ix, y + 18, Si_Display(10, 0.4f, COL_ACCENT), HA_LEFT, ix, "WELCOME BACK");
	Si_Text(ix, y + 30, Si_Display(34, 0.02f, COL_FG), HA_LEFT, ix, "LOG");
	{
		float lx = ix + UI_TextWidth(Si_Display(34, 0.02f, 0), "LOG") + 8;
		Si_Text(lx, y + 30, Si_Display(34, 0.02f, COL_ACCENT), HA_LEFT, lx, "IN.");
	}

	// Google / Discord — brand buttons, as on the web
	{
		float bw = (iw - 12) / 2, by = y + 70, bh = 38, dx = ix + bw + 12;
		UI_NineSlice(Rect(ix, by, bw, bh), 10, "rr-white", UI_Hover() == HIT_LOGIN_GOOGLE ? 0.88f : 1.0f);
		Si_Text(ix, by + 11, Si_Display(13, 0.12f, COL_INK), HA_CENTER, ix + bw, "GOOGLE");
		UI_Region(HIT_LOGIN_GOOGLE, Rect(ix, by, bw, bh));
		UI_NineSlice(Rect(dx, by, bw, bh), 10, "rr-discord", UI_Hover() == HIT_LOGIN_DISCORD ? 0.88f : 1.0f);
		Si_Text(dx, by + 11, Si_Display(13, 0.12f, COL_WHITE), HA_CENTER, dx + bw, "DISCORD");
		UI_Region(HIT_LOGIN_DISCORD, Rect(dx, by, bw, bh));
	}
	// divider
	{
		float seg = (iw - 40) / 2;
		UI_HLine(ix, y + 124, seg, COL_BORDER_STRONG);
		Si_Text(x, y + 118, Si_Display(9, 0.3f, COL_FG_FAINT), HA_CENTER, x + w, "OR");
		UI_HLine(ix + iw - seg, y + 124, seg, COL_BORDER_STRONG);
	}

	Draw_Field(HIT_LOGIN_EMAIL, ix, y + 146, iw, "EMAIL", &login_email, login_focus == 0, false);
	Draw_Field(HIT_LOGIN_PASS,  ix, y + 204, iw, "PASSWORD", &login_pass, login_focus == 1, true);

	if (err && err[0]) {
		Si_Text(ix, y + 246, Si_Body(12, COL_LOSS), HA_LEFT, ix, err);
	}
	{
		float by = y + h - 54, bh = 40;
		UI_NineSlice(Rect(ix, by, iw, bh), 10, UI_Hover() == HIT_LOGIN_SUBMIT ? "rr-accent-hot" : "rr-accent", 1.0f);
		Si_Text(ix, by + 11, Si_Display(15, 0.12f, COL_WHITE), HA_CENTER, ix + iw, "LOG IN");
		UI_Region(HIT_LOGIN_SUBMIT, Rect(ix, by, iw, bh));
	}
}

/*
Signed out (or still checking a saved session): the whole screen is the
sign-in — dimmed backdrop, the brand, the card, a footer. Nothing of the app
shows until /api/me has said who we are.
*/
void Draw_SignInScreen(void)
{
	float cx = CW / 2;
	float top = (CH - (LOGIN_H + 158)) / 2 - 20; // brand block + card, centred
	float cy = top + 158;
	float pulse = 0.5f + 0.5f * (float)sin(UI_AnimTime() * 1.4);

	UI_Fill(Rect(0, 0, CW, CH), QWL_RGB(QWL_HEX_BG, 200));
	// accent halo behind the card, as behind the web's login modal
	UI_Pic(Rect(cx - 520, cy + LOGIN_H / 2 - 260, 1040, 520), "glow-accent", 0.28f + 0.1f * pulse);

	// brand
	UI_Pic(Rect(cx - 30, top, 60, 54), "logo-symbol", 1.0f);
	{
		qwl_text_t brand = Si_Display(36, 0.03f, COL_ACCENT);
		float qw = UI_TextWidth(brand, "QW"), lw = UI_TextWidth(brand, "LEAGUE");
		float bx = cx - (qw + 3 + lw) / 2;
		Si_Text(bx, top + 64, brand, HA_LEFT, bx, "QW");
		brand.color = COL_FG;
		Si_Text(bx + qw + 3, top + 64, brand, HA_LEFT, bx + qw + 3, "LEAGUE");
	}
	Si_Text(0, top + 108, Si_Display(10, 0.5f, COL_FG_DIM), HA_CENTER, CW, "CLIENT");

	Draw_LoginCard(cx - LOGIN_W / 2, cy);

	// footer: the site's broadcast while one's up (an outage said before you sign in), else the console and the host
	if (!Draw_SystemMessage(Rect(0, CH - 36, CW, 36), 40, CW - 40)) {
		UI_HLine(0, CH - 36, CW, QWL_RGB(QWL_HEX_BORDER, 120));
		Si_Text(40, CH - 24, Si_Body(12, COL_FG_DIM), HA_LEFT, 40, "~  console");
		Si_Text(0, CH - 24, Si_Body(12, COL_FG_FAINT), HA_RIGHT, CW - 40, va("QWLeague client  -  %s", QWL_API_Host()));
	}
}

// ---------------------------------------------------------------------------
// input (the screen shows this card instead of the pages while signed out)

qbool Signin_Click(int id)
{
	if (id == HIT_LOGIN_GOOGLE) { QWL_API_OAuth("google"); UI_Sound(QWL_SND_CONFIRM); }
	else if (id == HIT_LOGIN_DISCORD) { QWL_API_OAuth("discord"); UI_Sound(QWL_SND_CONFIRM); }
	else if (id == HIT_LOGIN_EMAIL) login_focus = 0;
	else if (id == HIT_LOGIN_PASS) login_focus = 1;
	else if (id == HIT_LOGIN_SUBMIT) Login_Submit();
	else if (id == HIT_LOGIN_CANCEL) QWL_API_CancelOAuth();
	else if (id == HIT_LOGIN_SIGNOUT) { QWL_API_Logout(); UI_Sound(QWL_SND_BACK); }
	else return false;
	return true;
}

void Signin_Persist(qwl_persist_t *p)
{
	PERSIST(p, login_focus);
}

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

TRANSIENT CEditBox login_email, login_pass;
static int      login_focus = 0;      // 0 email, 1 password
TRANSIENT static char     login_hint[128];      // local validation message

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
	QWL_API_Login(login_email.text, login_pass.text);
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
	if (QWL_API_Me().state == QWL_ME_FAILED && QWL_API_Me().retrying && QWL_API_HasSession()) {   // reconnecting (no form up): ENTER tries now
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

// A field with its label over it.
static void Draw_Field(int id, float x, float y, float w, const char *label, CEditBox *e, qbool focused, qbool secret)
{
	Display(x, y - 15, 10, 0.3f, label, COL_FG_DIM, text_align_left, 0);
	UI_TextField(id, Rect(x, y, w, 36), e, NULL, focused, secret);
}

#define LOGIN_W 420
#define LOGIN_H 322

static void Draw_LoginCard(float x, float y)
{
	float w = LOGIN_W, h = LOGIN_H;
	float ix = x + 28, iw = w - 56;
	qwl_auth_t a = QWL_API_Auth();
	qwl_me_t me = QWL_API_Me();
	const char *err = login_hint[0] ? login_hint : a.error;

	// a session that could not be checked and is gone: say why
	if (!err[0] && me.state == QWL_ME_FAILED) {
		err = me.error;
	}

	NineSlice(x, y, w, h, 16, "rr-surface", 1.0f);

	if (a.state == QWL_AUTH_BROWSER) {
		const char *p = !strcmp(a.provider, "discord") ? "DISCORD" : "GOOGLE";
		Display(x, y + 76, 11, 0.3f, "OVER TO YOUR BROWSER", COL_ACCENT, text_align_center, x + w);
		Display(x, y + 94, 32, 0.02f, va("FINISH WITH %s.", p), COL_FG, text_align_center, x + w);
		Text(x, y + 146, 13, "Sign in in the browser tab that just opened.", COL_FG_DIM, text_align_center, x + w);
		Text(x, y + 166, 13, "You'll land back here automatically.", COL_FG_DIM, text_align_center, x + w);
		Display(ix, y + h - 59, 14, 0.1f, "CANCEL", UI_Hover() == HIT_LOGIN_CANCEL ? COL_ACCENT : COL_FG, text_align_center, ix + iw);
		Region(HIT_LOGIN_CANCEL, ix, y + h - 70, iw, 40);
		return;
	}
	if (a.state == QWL_AUTH_BUSY || me.state == QWL_ME_LOADING) {
		Display(x, y + h / 2 - 12, 20, 0.1f, "SIGNING IN...", COL_FG_DIM, text_align_center, x + w);
		Draw_Spinner(x + w / 2, y + h / 2 + 46, 14);
		return;
	}
	// a saved session the server couldn't check (down, unreachable, a fault on
	// its side): still signed in, checked again by itself; why, and TRY NOW
	if (me.state == QWL_ME_FAILED && me.retrying && QWL_API_HasSession()) {
		Display(x, y + 40, 11, 0.3f, QWL_API_Offline() ? "CAN'T REACH QWLEAGUE" : "COULDN'T CHECK YOUR SIGN-IN", COL_LOSS, text_align_center, x + w);
		Draw_Spinner(x + w / 2, y + 96, 18);
		Display(x, y + 130, 26, 0.04f, "RECONNECTING", COL_FG, text_align_center, x + w);
		UI_ParagraphCentred(x + w / 2, y + 172, TBody(13, COL_FG_2), iw, 18, 2, me.error);
		Text(x, y + 206, 12, "You're still signed in. This tries again by itself.", COL_FG_DIM, text_align_center, x + w);
		UI_Button(Fetch_RetryId(), Rect(ix, y + h - 96, iw, 40), BTN_PRIMARY, "TRY NOW", 0.15f);
		// ...or out of it: another account, or none
		Display(ix, y + h - 41, 12, 0.2f, "SIGN OUT", UI_Hover() == HIT_LOGIN_SIGNOUT ? COL_ACCENT : COL_FG_DIM, text_align_center, ix + iw);
		Region(HIT_LOGIN_SIGNOUT, ix, y + h - 50, iw, 32);
		return;
	}

	Display(ix, y + 18, 10, 0.4f, "WELCOME BACK", COL_ACCENT, text_align_left, 0);
	Display(ix, y + 30, 34, 0.02f, "LOG", COL_FG, text_align_left, 0);
	Display(ix + DisplayWidth(34, 0.02f, "LOG") + 8, y + 30, 34, 0.02f, "IN.", COL_ACCENT, text_align_left, 0);

	// Google / Discord — brand buttons, as on the web
	{
		float bw = (iw - 12) / 2, by = y + 70, bh = 38, dx = ix + bw + 12;
		NineSlice(ix, by, bw, bh, 10, "rr-white", UI_Hover() == HIT_LOGIN_GOOGLE ? 0.88f : 1.0f);
		Display(ix, by + 11, 13, 0.12f, "GOOGLE", COL_INK, text_align_center, ix + bw);
		Region(HIT_LOGIN_GOOGLE, ix, by, bw, bh);
		NineSlice(dx, by, bw, bh, 10, "rr-discord", UI_Hover() == HIT_LOGIN_DISCORD ? 0.88f : 1.0f);
		Display(dx, by + 11, 13, 0.12f, "DISCORD", COL_WHITE, text_align_center, dx + bw);
		Region(HIT_LOGIN_DISCORD, dx, by, bw, bh);
	}
	// divider
	{
		float seg = (iw - 40) / 2;
		HLine(ix, y + 124, seg, COL_BORDER_STRONG);
		Display(x, y + 118, 9, 0.3f, "OR", COL_FG_FAINT, text_align_center, x + w);
		HLine(ix + iw - seg, y + 124, seg, COL_BORDER_STRONG);
	}

	Draw_Field(HIT_LOGIN_EMAIL, ix, y + 146, iw, "EMAIL", &login_email, login_focus == 0, false);
	Draw_Field(HIT_LOGIN_PASS,  ix, y + 204, iw, "PASSWORD", &login_pass, login_focus == 1, true);

	if (err && err[0]) {
		Text(ix, y + 246, 12, err, COL_LOSS, text_align_left, 0);
	}
	{
		float by = y + h - 54, bh = 40;
		NineSlice(ix, by, iw, bh, 10, UI_Hover() == HIT_LOGIN_SUBMIT ? "rr-accent-hot" : "rr-accent", 1.0f);
		Display(ix, by + 11, 15, 0.12f, "LOG IN", COL_WHITE, text_align_center, ix + iw);
		Region(HIT_LOGIN_SUBMIT, ix, by, iw, bh);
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
	float pulse = 0.5f + 0.5f * (float)sin(curtime * 1.4);

	Fill(0, 0, CW, CH, QWL_RGB(QWL_HEX_BG, 200));
	// accent halo behind the card, as behind the web's login modal
	DrawPic(cx - 520, cy + LOGIN_H / 2 - 260, 1040, 520, "glow-accent", 0.28f + 0.1f * pulse);

	// brand
	DrawPic(cx - 30, top, 60, 54, "logo-symbol", 1.0f);
	{
		float qw = DisplayWidth(36, 0.03f, "QW"), lw = DisplayWidth(36, 0.03f, "LEAGUE");
		float bx = cx - (qw + 3 + lw) / 2;
		Display(bx, top + 64, 36, 0.03f, "QW", COL_ACCENT, text_align_left, 0);
		Display(bx + qw + 3, top + 64, 36, 0.03f, "LEAGUE", COL_FG, text_align_left, 0);
	}
	Display(0, top + 108, 10, 0.5f, "CLIENT", COL_FG_DIM, text_align_center, CW);

	Draw_LoginCard(cx - LOGIN_W / 2, cy);

	// footer: the site's broadcast while one's up (an outage said before you sign in), else the console and the host
	if (!Draw_SystemMessage(Rect(0, CH - 36, CW, 36), 40, CW - 40)) {
		HLine(0, CH - 36, CW, QWL_RGB(QWL_HEX_BORDER, 120));
		Text(40, CH - 24, 12, "~  console", COL_FG_DIM, text_align_left, 0);
		Text(0, CH - 24, 12, va("QWLeague client  -  %s", QWL_API_Host()), COL_FG_FAINT, text_align_right, CW - 40);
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

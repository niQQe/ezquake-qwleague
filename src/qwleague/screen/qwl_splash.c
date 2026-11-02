/*
QWLeague screen — the splash the client opens on, after Overwatch's: on black,
the site's nav logo (logo-splash: its vector drawn large) coming up out of a
bloom of the accent, a light breathing behind it; signed in, ENTERING GAME and
the spinner beside it while your account loads. Every start (not a live
reload). It holds a moment at least, then goes over the screen under it.
*/

#include "qwl_menu.h"

#define SP_IN_AT     0.25f   // black a moment, then the logo up from here...
#define SP_IN_T      0.7f    // ...over this, drawing in from SP_GROW larger...
#define SP_GROW      0.06f
#define SP_BLOOM_AT  0.35f   // ...a bloom of the accent peaking here, going over SP_BLOOM_T
#define SP_BLOOM_T   0.9f
#define SP_TEXT_AT   0.9f    // ENTERING GAME in from here, over...
#define SP_TEXT_T    0.35f   // ...sliding in (QWL_ENTER_SLIDE)
#define SP_MIN       2.8f    // up this long at least...
#define SP_MAX       10.0f   // ...and at most (an account that won't load)
#define SP_OUT_T     0.7f    // ...then going over this
#define SP_LOGO_H    0.38f   // the logo this tall (of the screen's height), its middle this far down...
#define SP_LOGO_Y    0.44f
#define SP_TEXT_Y    0.8f    // ...ENTERING GAME's this far
#define SP_BREATHE_W 1.7f    // the light behind it breathing at this (radians a second)

static double sp_at;    // up since (UI_Now; 0: not yet)...
static double sp_out;   // ...going since (0: not yet)...
static qbool  sp_done;  // ...gone (once a start: a live reload keeps it gone)

// Whether it's waited long enough: its moment, and (signed in) your account in.
static qbool Splash_Ready(float t)
{
	qwl_me_state_t me = QWL_API_Me().state;
	if (t < SP_MIN) return false;
	return t >= SP_MAX || !QWL_API_HasSession() || me != QWL_ME_LOADING;
}

// Whether it's still over the screen (the keys': nothing under it yet).
qbool Splash_Up(void)
{
	return !sp_done && !qwl_autoshot.integer;
}

// The frame's (the draw's alone): how much of the screen it covers (1: it's
// all there is; 0: gone), going over once it's ready; *going true the frame it
// starts to go (the screen under it arrives from then).
float Splash_Cover(qbool *going)
{
	double now = UI_Now();
	*going = false;
	if (!Splash_Up()) return 0;   // (the screenshot pass: straight to the screens)
	if (!sp_at) sp_at = now;
	if (!sp_out && Splash_Ready((float)(now - sp_at))) { sp_out = now; *going = true; }
	if (sp_out && now - sp_out >= SP_OUT_T) { sp_done = true; return 0; }
	return sp_out ? 1 - EaseInOutCubic(Clamp01((float)(now - sp_out) / SP_OUT_T)) : 1;
}

void Splash_Draw(float cover)
{
	float t = (float)(UI_Now() - sp_at), e = EaseOutCubic(Clamp01((t - SP_IN_AT) / SP_IN_T)), o = PushAlpha(cover);
	float h = CH * SP_LOGO_H * (1 + SP_GROW * (1 - e)), cx = CW / 2, cy = CH * SP_LOGO_Y;   // (logo-splash: square, the logo centred in it)
	float bloom = Clamp01((t - SP_IN_AT) / (SP_BLOOM_AT - SP_IN_AT)) * (1 - EaseOutCubic(Clamp01((t - SP_BLOOM_AT) / SP_BLOOM_T)));
	float breathe = 0.5f + 0.5f * (float)sin(t * SP_BREATHE_W);
	UI_Backdrop(HIT_MODAL_BACK, Rect(0, 0, CW, CH));   // nothing under it takes a click
	UI_Fill(Rect(0, 0, CW, CH), QWL_RGB(QWL_HEX_SHADE, 255));
	UI_BlendAdd();   // the light behind it: breathing, a bloom as it comes up
	UI_PicTint(RCentered(Rect(cx, cy, 0, 0), h * 3.2f, h * 2.4f), "glow-white", COL_ACCENT, (0.06f + 0.03f * breathe) * e);
	UI_PicTint(RCentered(Rect(cx, cy, 0, 0), h * 2.2f, h * 1.8f), "glow-white", COL_ACCENT_HOT, 0.45f * bloom);
	UI_PicTint(RCentered(Rect(cx, cy, 0, 0), h * 1.1f, h * 0.9f), "glow-white", COL_WHITE, 0.25f * bloom);
	UI_BlendNormal();
	UI_Pic(RCentered(Rect(cx, cy, 0, 0), h, h), "logo-splash", e);
	if (QWL_API_HasSession()) {   // signed in: ENTERING GAME, the spinner beside it
		float te = EaseOutCubic(Clamp01((t - SP_TEXT_AT) / SP_TEXT_T)), to = PushAlpha(te);
		Draw_Entering(Rect(0, CH * SP_TEXT_Y - 30, CW, 60), "ENTERING GAME", -QWL_ENTER_SLIDE * (1 - te));
		PopAlpha(to);
	}
	PopAlpha(o);
}

// qwl_splash: it again, from the start (to record it: the capture hooked
// once the client's up).
qbool Splash_Command(const char *name)
{
	if (strcmp(name, "qwl_splash")) return false;
	sp_at = sp_out = 0;
	sp_done = false;
	M_EnterMenu(m_qwleague);
	return true;
}

void Splash_Persist(qwl_persist_t *p)
{
	PERSIST(p, sp_at);
	PERSIST(p, sp_out);
	PERSIST(p, sp_done);
}

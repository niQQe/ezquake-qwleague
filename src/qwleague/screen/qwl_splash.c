/*
QWLeague screen — the splash the client opens on. On black, the logo's
pieces in 3D (progs/intro/qwl-logo.md3, made by tools/blender/qwl_logo3d.py)
hang far apart in pale steel, turned, drifting in, the camera pushing in and
coming round; then they slam together all at once. The impact: a flash, the
screen shaken, sparks struck where they meet and flung wide, and the logo
white-hot, cooling to its colours. Then it sways while embers rise; signed
in, ENTERING GAME and the spinner while your account loads. Every start (not
a live reload). It holds a moment at least, then goes over the screen under
it, the logo pushing on in; or, with no one signed in (no session, or one the
server turned down), the logo glides up to where the sign-in screen has it
(Draw_RestingLogo) and the screen comes in round it. Without the model (the
classic renderer, or it won't load) the flat logo comes up at the lock
instead.

qwl_splash plays it again; qwl_splash loop keeps playing it (ESC stops);
qwl_mock signin intro plays it into the sign-in (Splash_ReplayToSignin).
*/

#include "qwl_menu.h"

// the model, as qwl_logo3d.py baked it (it prints the SP_LOGO_* figures)
#define SP_MODEL       "progs/intro/qwl-logo.md3"
#define SP_LOGO_FRAMES 79        // its frames...
#define SP_LOGO_FPS    60.0f     // ...this many a second
#define SP_LOGO_FIT    0.3899f   // the logo's height, of the picture its bounds fill at zoom 1...
#define SP_LOGO_CENTRE (-0.0590f)   // ...their middle above the logo's, and their foot, in logo heights
#define SP_LOGO_FOOT   (-1.0766f)
#define SP_LOGO_UNITS  58.0f     // the logo this many model units tall (the SVG's)
#define SP_LOCK        1.1f      // the pieces slammed home (seconds into the model)
#define SP_PALE        "_pale"   // its skin before then: pale steel (qwl-logo_pale.png)
#define SP_SAMPLE      1.5f      // drawn at this many times the screen's pixels; 1 while it's drawn three times over (cooling)

#define SP_WAIT       0.2f    // black a moment, then the model...
#define SP_MODEL_WAIT 1.5f    // ...given this long to load, else the flat logo
#define SP_LOGO_H     0.34f   // the logo this tall (of the screen's height), its middle this far down...
#define SP_LOGO_Y     0.5f
#define SP_LOGO_LOW   0.0517f // ...its shapes' middle this far under the SVG's (of its height: they run 6..58 of its 58)
#define SP_LOGO_SHAPE 0.8966f // ...the shapes this tall and wide (of its height: 52 of its 58)
#define SP_REST_H     0.19f   // signed out: the logo resting this tall over the sign-in form, its shapes' middle this far down...
#define SP_REST_Y     0.2f
#define SP_GLIDE_T    1.1f    // ...gliding there from the splash over this
#define SP_ARRIVE_T   0.42f   // ...or, no splash bringing it, slamming in over this from SP_ARRIVE_GROW bigger, pale steel...
#define SP_ARRIVE_GROW 0.4f
#define SP_ARRIVE_COOL 1.4f   // ...white-hot as it lands, cooling over this
#define SP_PUSH_FROM  0.8f    // the camera pushing in: the logo from this of its size to 1 at the lock...
#define SP_DRIFT      0.035f  // ...then this much more, over SP_DRIFT_T
#define SP_DRIFT_T    5.0f
#define SP_OUT_PUSH   0.14f   // ...and this much more as it goes
#define SP_YAW_FROM   (-38.0f)   // degrees: turned this far as it comes together...
#define SP_PITCH_FROM 9.0f
#define SP_SWAY_YAW   6.0f    // ...then swaying this much, at SP_SWAY_W (radians a second), easing in over SP_SWAY_IN
#define SP_SWAY_PITCH 1.5f
#define SP_SWAY_W     0.6f
#define SP_SWAY_IN    1.2f

#define SP_FLASH_T    0.3f    // the lock: the screen flashing for this...
#define SP_COOL_T     1.8f    // ...the logo white-hot, cooling over this, a bloom round it going with it...
#define SP_SHAKE_T    0.38f   // ...the logo shaken this long, SP_SHAKE (of its height) at most...
#define SP_SHAKE      0.024f
#define SP_PUNCH_T    0.3f    // ...and punched in, SP_PUNCH bigger, settling over this
#define SP_PUNCH      0.06f
#define SP_STRIKE_T   0.4f    // where they meet, a flash going over this...
#define SP_SPARKS_T   1.3f    // ...the sparks flying this long

#define SP_TEXT_AT     0.7f   // ENTERING GAME from this after the lock, over...
#define SP_TEXT_T      0.35f  // ...sliding in (QWL_ENTER_SLIDE)
#define SP_TEXT_Y      0.82f  // ...this far down the screen
#define SP_EMBERS      22     // embers rising after the lock (the sign-in's too), up from this far down...
#define SP_EMBERS_Y    0.45f
#define SP_EMBERS_IN   1.5f   // ...coming up over this

#define SP_HOLD       1.9f    // up this long after the lock at least...
#define SP_MAX        10.0f   // ...and at most this long (an account that won't load)
#define SP_OUT_T      0.7f    // ...then going over this
#define SP_LOOP_GAP   0.9f    // qwl_splash loop: again this long after it's gone

#define FX_SPLASH     0x7e000   // FX emitter ids (qwl_fx.h): one a strike, then the burst

// Where the pieces strike as they slam home: the spot in model units from the
// logo's middle (x across, z up), how big a strike.
typedef struct {
	float x, z, size;
} sp_strike_t;

static const sp_strike_t sp_strikes[] = {
	{ 0, -5, 0.8f },        // the blade, its top
	{ -6.6f, 4, 1 },        // the pillars, their inner edges
	{ 6.6f, 4, 1 },
	{ 0, 17, 0.8f },        // the cap, its foot
	{ -20, -2, 0.7f },      // the arrows, their inner edges
	{ 20, -2, 0.7f },
};
#define SP_STRIKES ((int)(sizeof(sp_strikes) / sizeof(sp_strikes[0])))

typedef struct {
	float cx, cy, h;     // the logo's middle (the SVG's), its height
	float yaw, pitch;    // the camera's turn (degrees)
} sp_place_t;

static const qwl_fx_t sp_strike = {   // a strike's sparks: thrown out, falling, cooling
	"ember", UI_FX_HEX, 0, 0.03f, 0, 16, 0.55f, 0.25f, 1.3f, 0.7f, UI_FX_OUTWARD, 0, 1.1f, 2.4f,
	0.03f, 0.006f, 0, 0, 0xfff1c8, 0xff4a14, 1, false,
};
static const qwl_fx_t sp_burst = {    // the lock's: a ring of them flung wide
	"ember", UI_FX_HEX, 0.3f, 0.42f, 0, 56, 0.9f, 0.4f, 1.9f, 0.9f, UI_FX_OUTWARD, 0, 0.45f, 1.8f,
	0.026f, 0.004f, 0, 0, 0xffffff, 0xff5a1f, 1, false,
};

static double sp_at;       // up since (UI_Now; 0: not yet)...
static double sp_logo_at;  // ...the model playing since (0: not yet)...
static double sp_out;      // ...going since (0: not yet)...
static double sp_gone_at;  // ...gone since
static qbool  sp_done;     // gone (once a start: a live reload keeps it gone)
static qbool  sp_flat;     // no model: the flat logo
static qbool  sp_loop;     // qwl_splash loop: again once it's gone
static qbool  sp_to_signin;    // going into the sign-in screen: the logo gliding there
static qbool  sp_force_signin; // ...whoever's signed in (qwl_mock signin intro)

// Seconds since the model started (negative: not yet).
static float Sp_Clock(void)
{
	return sp_logo_at ? (float)(UI_Now() - sp_logo_at) : -1;
}

// Whether it's waited long enough (t: up this long): its moment, and (signed
// in) your account in.
static qbool Sp_Ready(float t)
{
	qwl_me_state_t me = Me_Now()->state;
	if (t >= SP_MAX) return true;
	if (Sp_Clock() < SP_LOCK + SP_HOLD) return false;
	return !QWL_API_HasSession() || me != QWL_ME_LOADING;
}

// Whether it's still over the screen (the keys': nothing under it yet).
qbool Splash_Up(void)
{
	return !sp_done && !qwl_autoshot.integer;
}

static void Sp_Restart(void)
{
	sp_at = sp_logo_at = sp_out = 0;
	sp_done = sp_flat = sp_to_signin = false;
}

// How long it takes to go: the glide into the sign-in, else the fade.
static float Sp_OutT(void)
{
	return sp_to_signin ? SP_GLIDE_T : SP_OUT_T;
}

// The frame's (the draw's alone): how much of the screen it covers (1: it's
// all there is; 0: gone), going over once it's ready; *going true the frame it
// starts to go (the screen under it arrives from then).
float Splash_Cover(qbool *going)
{
	double now = UI_Now();
	*going = false;
	if (sp_done && sp_loop && now - sp_gone_at >= SP_LOOP_GAP) Sp_Restart();
	if (!Splash_Up()) return 0;   // (the screenshot pass: straight to the screens)
	if (!sp_at) {
		sp_at = now;
		UI_PreloadModel(SP_MODEL);
	}
	if (!sp_out && Sp_Ready((float)(now - sp_at))) {
		sp_out = now;
		sp_to_signin = sp_force_signin || !QWL_API_SignedIn();
		*going = true;
	}
	if (sp_out && now - sp_out >= Sp_OutT()) {
		sp_done = true;
		sp_gone_at = now;
		return 0;
	}
	return sp_out ? 1 - EaseInOutCubic(Clamp01((float)(now - sp_out) / Sp_OutT())) : 1;
}

// The camera at t into the model: turned round and tilted as the pieces come
// in, facing the logo at the lock, then swaying.
static void Sp_Camera(float t, float *yaw, float *pitch)
{
	float in = EaseInOutCubic(Clamp01(t / SP_LOCK)), sway = EaseInOutCubic(Clamp01((t - SP_LOCK) / SP_SWAY_IN)), s = t - SP_LOCK;
	*yaw = SP_YAW_FROM * (1 - in) + sway * SP_SWAY_YAW * (float)sin(s * SP_SWAY_W);
	*pitch = SP_PITCH_FROM * (1 - in) + sway * SP_SWAY_PITCH * (float)sin(s * SP_SWAY_W * 0.7f + 1);
}

// The logo at `at`, t into the model, in skin `skin` (NULL: its colours),
// alpha of it, at the sample UI_ModelSample last set; false while the model
// can't be drawn (not loaded yet, or never).
static qbool Sp_Model(const sp_place_t *at, float t, const char *skin, float alpha)
{
	qwl_model_pose_t pose;
	float full = at->h / SP_LOGO_FIT, pic_cy = at->cy - SP_LOGO_CENTRE * at->h, foot_y;
	memset(&pose, 0, sizeof(pose));
	pose.frame = min(max(0, t) * SP_LOGO_FPS, SP_LOGO_FRAMES - 1);
	pose.skin = skin;
	// UI_Model stands the model's foot at the point given: the picture's middle
	// (its bounds' middle) where it should be, the foot under it as tilted
	foot_y = pic_cy + (SP_LOGO_CENTRE - SP_LOGO_FOOT) * at->h * (float)cos(DEG2RAD(at->pitch));
	return UI_Model(at->cx, foot_y, full, SP_MODEL, at->yaw, at->pitch, 1, COL_ACCENT_HOT, 1, &pose, alpha);
}

// The logo `heat` hot (1: just slammed home), over itself in its colours: in
// pale steel, then that added again (white-hot); the white going first.
static void Sp_Glowing(const sp_place_t *at, float t, float heat)
{
	UI_ModelSample(1);
	Sp_Model(at, t, SP_PALE, Clamp01(heat * 1.25f));
	UI_BlendAdd();
	UI_ModelSample(1);
	Sp_Model(at, t, SP_PALE, (float)pow(heat, 2.5));
	UI_BlendNormal();
}

// Where the sign-in screen has the logo, facing you.
static void Sp_RestPlace(sp_place_t *at)
{
	at->h = CH * SP_REST_H;
	at->cx = CW / 2;
	at->cy = CH * SP_REST_Y - SP_LOGO_LOW * at->h;
	at->yaw = at->pitch = 0;
}

qwl_rect_t Splash_RestRect(void)
{
	float side = CH * SP_REST_H * SP_LOGO_SHAPE;
	return RCentered(Rect(CW / 2, CH * SP_REST_Y, 0, 0), side, side);
}

// The resting logo's sway s seconds after it got there: from facing you (where
// the glide or its landing left it), easing in.
static void Sp_Sway(sp_place_t *at, float s)
{
	float sway = EaseInOutCubic(Clamp01(s / SP_SWAY_IN));
	at->yaw = sway * SP_SWAY_YAW * (float)sin(s * SP_SWAY_W);
	at->pitch = sway * SP_SWAY_PITCH * (float)sin(s * SP_SWAY_W * 0.7f);
}

// The logo at rest where `at` has it, in skin `skin` (NULL: its colours),
// alpha of it; the flat one if there's no model.
static void Sp_RestModel(const sp_place_t *at, const char *skin, float alpha)
{
	if (Sp_Model(at, SP_LOGO_FRAMES / SP_LOGO_FPS, skin, alpha)) return;
	UI_Pic(RCentered(Rect(at->cx, at->cy, 0, 0), at->h * 1.1f, at->h * 1.1f), "logo-splash", alpha);
}

void Draw_RestingLogo(double since)
{
	sp_place_t at;
	Sp_RestPlace(&at);
	Sp_Sway(&at, (float)(UI_Now() - since));
	UI_ModelSample(SP_SAMPLE);
	Sp_RestModel(&at, NULL, 1);
}

void Draw_ArrivingLogo(double since)
{
	sp_place_t at;
	float s = (float)(UI_Now() - since), heat;
	if (s >= SP_ARRIVE_T + SP_ARRIVE_COOL) {   // cooled: at rest, swaying from its landing
		Draw_RestingLogo(since + SP_ARRIVE_T);
		return;
	}
	Sp_RestPlace(&at);
	if (s < SP_ARRIVE_T) {   // slamming in: faster and faster, pale steel, out of nothing
		float e = EaseInCubic(Clamp01(s / SP_ARRIVE_T));
		at.h *= 1 + SP_ARRIVE_GROW * (1 - e);
		UI_ModelSample(SP_SAMPLE);
		Sp_RestModel(&at, SP_PALE, e);
		return;
	}
	Sp_Sway(&at, s - SP_ARRIVE_T);   // landed: white-hot, cooling, a bloom round it going with it
	heat = (float)pow(1 - Clamp01((s - SP_ARRIVE_T) / SP_ARRIVE_COOL), 1.5);
	UI_BlendAdd();
	UI_PicTint(RCentered(Rect(at.cx, at.cy, 0, 0), at.h * 2.6f, at.h * 2.4f), "glow-white", COL_ACCENT_HOT, 0.5f * heat);
	UI_BlendNormal();
	UI_ModelSample(1);
	Sp_RestModel(&at, NULL, 1);
	Sp_Glowing(&at, SP_LOGO_FRAMES / SP_LOGO_FPS, heat);
}

// The flat logo, h tall, its middle at (cx, cy), alpha of it: up just before
// the lock.
static void Sp_Flat(float t, float cx, float cy, float h, float alpha)
{
	float e = EaseOutCubic(Clamp01((t - SP_LOCK * 0.6f) / (SP_LOCK * 0.4f)));
	UI_Pic(RCentered(Rect(cx, cy, 0, 0), h * 1.1f, h * 1.1f), "logo-splash", e * alpha);   // (square, the logo centred in it, padded)
}

// Where the pieces struck, s seconds after: sparks and a flash at each.
static void Sp_Strikes(float s, float cx, float cy, float h)
{
	float u = h / SP_LOGO_UNITS, k = 1 - Clamp01(s / SP_STRIKE_T);
	int i;
	if (s < 0 || s > SP_SPARKS_T) return;
	for (i = 0; i < SP_STRIKES; i++) {
		const sp_strike_t *l = &sp_strikes[i];
		float x = cx + l->x * u, y = cy - l->z * u;
		UI_FxEmit(FX_SPLASH + i, &sp_strike, x, y, h * l->size, 1);
		if (k <= 0) continue;
		UI_BlendAdd();
		UI_PicTint(RCentered(Rect(x, y, 0, 0), h * 0.5f * l->size, h * 0.5f * l->size), "glow-white", COL_ACCENT_HOT, 0.8f * k * k);
		UI_PicTint(RCentered(Rect(x, y, 0, 0), h * 0.16f * l->size, h * 0.16f * l->size), "glow-white", COL_WHITE, 0.9f * k * k);
		UI_BlendNormal();
	}
}

// How hot the logo is at t into the model (0..1): white-hot the moment it
// slams home, cooling.
static float Sp_Heat(float t)
{
	float s = t - SP_LOCK;
	return s < 0 ? 0 : (float)pow(1 - Clamp01(s / SP_COOL_T), 1.5);
}

// The lock: the screen flashing, sparks struck where the pieces met and flung
// wide, a bloom round the logo as hot as it is.
static void Sp_Lock(float t, float cx, float cy, float h)
{
	float s = t - SP_LOCK, f = 1 - Clamp01(s / SP_FLASH_T), heat = Sp_Heat(t);
	if (s < 0) return;
	Sp_Strikes(s, cx, cy, h);
	if (s < SP_SPARKS_T) UI_FxEmit(FX_SPLASH + SP_STRIKES, &sp_burst, cx, cy, h, 1);
	UI_BlendAdd();
	if (f > 0) UI_Fill(Rect(0, 0, CW, CH), QWL_RGB(HEX_WHITE, (int)(90 * f * f)));
	UI_PicTint(RCentered(Rect(cx, cy, 0, 0), h * 2.6f, h * 2.4f), "glow-white", COL_ACCENT_HOT, 0.55f * heat);
	UI_PicTint(RCentered(Rect(cx, cy, 0, 0), h * 1.3f, h * 1.3f), "glow-white", COL_EMBER_CORE, 0.35f * heat * heat);
	UI_BlendNormal();
}

// The logo this tall at t into the model, the cover going (1: all there): the
// camera pushing in as it comes together, punched in by the impact, drifting
// on, pushing in as it goes.
static float Sp_Height(float t, float cover)
{
	float push = SP_PUSH_FROM + (1 - SP_PUSH_FROM) * EaseInOutCubic(Clamp01(max(0, t) / SP_LOCK));
	float drift = SP_DRIFT * EaseOutCubic(Clamp01((t - SP_LOCK) / SP_DRIFT_T));
	float punch = t >= SP_LOCK ? SP_PUNCH * (float)pow(1 - Clamp01((t - SP_LOCK) / SP_PUNCH_T), 2) : 0;
	return CH * SP_LOGO_H * (push + drift + punch) * (1 + SP_OUT_PUSH * EaseInCubic(1 - cover));
}

// Where the splash has the logo at t into the model, the cover going: its
// size, its shapes centred, shaken by the lock, the camera; going into the
// sign-in, on its way to where that has it.
static void Sp_Place(float t, float cover, sp_place_t *at)
{
	at->h = Sp_Height(t, sp_to_signin ? 1 : cover);   // (no push as it goes: it glides instead)
	at->cx = CW / 2;
	at->cy = CH * SP_LOGO_Y - SP_LOGO_LOW * at->h;
	if (t >= SP_LOCK && t < SP_LOCK + SP_SHAKE_T) {   // the lock's shake
		float k = 1 - (t - SP_LOCK) / SP_SHAKE_T;
		at->cx += at->h * SP_SHAKE * k * k * (float)sin(t * 97);
		at->cy += at->h * SP_SHAKE * k * k * (float)cos(t * 83);
	}
	Sp_Camera(t, &at->yaw, &at->pitch);
	if (sp_out && sp_to_signin) {
		sp_place_t rest;
		float g = EaseInOutCubic(Clamp01((float)(UI_Now() - sp_out) / SP_GLIDE_T));
		Sp_RestPlace(&rest);
		at->cx += (rest.cx - at->cx) * g;
		at->cy += (rest.cy - at->cy) * g;
		at->h += (rest.h - at->h) * g;
		at->yaw *= 1 - g;
		at->pitch *= 1 - g;
	}
}

// The logo where `at` has it, t into the model: pale steel, then white-hot
// and cooling (or the flat one, no model).
static void Sp_Logo(const sp_place_t *at, float t)
{
	float heat = Sp_Heat(t);
	if (sp_flat) {
		Sp_Flat(t, at->cx, at->cy, at->h, 1);
		UI_BlendAdd();   // (white-hot: itself added over itself)
		Sp_Flat(t, at->cx, at->cy, at->h, heat);
		UI_BlendNormal();
		return;
	}
	if (UI_Now() - sp_at < SP_WAIT) return;
	UI_ModelSample(heat > 0 ? 1 : SP_SAMPLE);
	// its clock starts once it's drawn: no piece missed
	if (Sp_Model(at, t, t < SP_LOCK ? SP_PALE : NULL, 1) && !sp_logo_at) sp_logo_at = UI_Now();
	if (heat > 0) Sp_Glowing(at, t, heat);
}

void Splash_Draw(float cover)
{
	float t, o;
	sp_place_t at;
	double now = UI_Now();
	qwl_me_state_t me = Me_Now()->state;
	UI_Backdrop(HIT_MODAL_BACK, Rect(0, 0, CW, CH));   // nothing under it takes a click
	if (!sp_logo_at && now - sp_at >= SP_WAIT + SP_MODEL_WAIT) {   // the model won't come: the flat logo
		sp_flat = true;
		sp_logo_at = now;
	}
	t = Sp_Clock();
	Sp_Place(t, cover, &at);
	o = PushAlpha(cover);
	UI_Fill(Rect(0, 0, CW, CH), QWL_RGB(QWL_HEX_SHADE, 255));
	if (t >= SP_LOCK) Draw_SplashEmbers(Clamp01((t - SP_LOCK) / SP_EMBERS_IN));
	PopAlpha(o);
	o = PushAlpha(sp_out && sp_to_signin ? 1 : cover);   // (into the sign-in, the logo stays: it's that screen's)
	Sp_Logo(&at, t);
	PopAlpha(o);
	o = PushAlpha(cover);
	if (t >= 0) Sp_Lock(t, at.cx, at.cy, at.h);
	// signed in (not a session the server turned down): ENTERING GAME, the spinner beside it
	if (QWL_API_HasSession() && !sp_force_signin && me != QWL_ME_FAILED && t >= SP_LOCK + SP_TEXT_AT) {
		float te = EaseOutCubic(Clamp01((t - SP_LOCK - SP_TEXT_AT) / SP_TEXT_T)), to = PushAlpha(te);
		Draw_Entering(Rect(0, CH * SP_TEXT_Y - 30, CW, 60), "ENTERING GAME", -QWL_ENTER_SLIDE * (1 - te));
		PopAlpha(to);
	}
	PopAlpha(o);
}

void Draw_SplashEmbers(float a)
{
	Draw_Embers(Rect(0, CH * SP_EMBERS_Y, CW, CH * (1 - SP_EMBERS_Y)), SP_EMBERS, a);
}

// A key while it's up (it takes them all): ESC stops qwl_splash loop (this
// run plays out).
void Splash_Key(int key)
{
	if (key == K_ESCAPE) sp_loop = false;
}

// qwl_splash: it again, from the start; qwl_splash loop: again and again till
// ESC (to look at it, or record it: the capture hooked once the client's up).
qbool Splash_Command(const char *name)
{
	if (strcmp(name, "qwl_splash")) return false;
	sp_loop = Cmd_Argc() > 1 && !strcmp(Cmd_Argv(1), "loop");
	sp_force_signin = false;
	Sp_Restart();
	M_EnterMenu(m_qwleague);
	return true;
}

void Splash_ReplayToSignin(void)
{
	sp_loop = false;
	sp_force_signin = true;
	Sp_Restart();
	M_EnterMenu(m_qwleague);
}

void Splash_Persist(qwl_persist_t *p)
{
	PERSIST(p, sp_at);
	PERSIST(p, sp_logo_at);
	PERSIST(p, sp_out);
	PERSIST(p, sp_gone_at);
	PERSIST(p, sp_done);
	PERSIST(p, sp_flat);
	PERSIST(p, sp_loop);
	PERSIST(p, sp_to_signin);
	PERSIST(p, sp_force_signin);
}

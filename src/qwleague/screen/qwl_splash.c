/*
QWLeague screen — the splash the client opens on. On black, the logo's
pieces in 3D (progs/intro/qwl-logo.md3, made by tools/blender/qwl_logo3d.py)
hang far apart in pale steel, turned, drifting in, the camera pushing in and
coming round; then they slam together all at once. The impact: a flash, the
screen shaken, sparks struck where they meet and flung wide, and the logo
white-hot, cooling to its colours, and QWLeague (QWL in the accent) rising in
under it. Its sounds on those beats (Sp_Beats): a riser as the pieces drift
in, its height on the lock, and the slam there. Then it sways while embers
rise. Every start (not a live reload). Signed in, the logo's view has its
moment alone, then goes (pushing on in, fading) for the sign-in's, alone and
centred: SIGNING IN under a spinner (a moment at least, and while your
account loads), then a check, held a moment before it goes over the screen
under it. With no one signed in (no session, or one the server turned down),
the logo glides up to where the sign-in screen has it (Draw_RestingLogo) and
the screen comes in round it. Without the model (the classic renderer, or it
won't load) the flat logo comes up at the lock instead.

qwl_splash plays it again; qwl_splash loop keeps playing it (ESC stops);
qwl_mock signin intro plays it into the sign-in (Splash_ReplayToSignin).

On the same ground, the update (qwl_update.c). At start, once the splash
has played, over everything while a new release comes in, a step at a time
(found, downloading, installing), then UPDATE READY and RESTART NOW (by
itself after a countdown). Found while the client runs, a dialog locks it
(UPDATE REQUIRED: every release is required) till the player presses UPDATE
AND RESTART; then the same steps, and RESTARTING. Never over a game or a
match. The logo resting, its embers, the bar under it; brought up out of
the game's menus (Update_Think). qwl_update_mock 1-5 makes it up (dev).
*/

#include "qwl_menu.h"
#include "qwl_match.h"
#include "qwl_update.h"

// the model, as qwl_logo3d.py baked it (it prints the SP_LOGO_* figures)
#define SP_MODEL       "progs/intro/qwl-logo.md3"
#define SP_LOGO_FRAMES 79        // its frames...
#define SP_LOGO_FPS    60.0f     // ...this many a second
#define SP_LOGO_FIT    0.3899f   // the logo's height, of the picture its bounds fill at zoom 1...
#define SP_LOGO_CENTRE (-0.0590f)   // ...their middle above the logo's, and their foot, in logo heights
#define SP_LOGO_FOOT   (-1.0766f)
#define SP_LOGO_UNITS  58.0f     // the logo this many model units tall (the SVG's)
#define SP_LOCK        1.1f      // the pieces slammed home (seconds into the model; tools/qwl_sounds.py's SPLASH_LOCK too)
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

#define SP_WORD_HEAD   "QWL"     // the name under the logo, its head in the accent...
#define SP_WORD_TAIL   "eague"   // ...the rest in white: QWLeague
#define SP_WORD_PX     0.2f   // ...set this big (of the logo's height), tracked SP_WORD_TRACK (em)...
#define SP_WORD_TRACK  0.02f
#define SP_WORD_AT     0.35f  // ...from this after the lock (its flash gone), over...
#define SP_WORD_T      0.6f   // ...fading in, rising SP_WORD_RISE of its height into place...
#define SP_WORD_RISE   0.6f
#define SP_WORD_GAP    0.1f   // ...its top this far (of the logo's height) under the logo's foot

#define SP_LOGO_HOLD   3.0f   // signed in: the logo, its name and its fire alone this long after the lock...
#define SP_SWAP_T      0.55f  // ...then going over this (fading, pushing on in SP_SWAP_PUSH more)...
#define SP_SWAP_PUSH   0.08f
#define SP_TEXT_AT     (SP_LOGO_HOLD + SP_SWAP_T * 2 / 3)   // ...SIGNING IN from this after the lock (the logo nearly gone)...
#define SP_TEXT_T      0.35f  // ...sliding in (QWL_ENTER_SLIDE) over this...
#define SP_TEXT_Y      0.5f   // ...centred, where the logo was:
#define SP_ICON_UP     30.0f  // the spinner (QWL_SPIN_R), its middle this far over the screen's...
#define SP_WORDS_GAP   18.0f  // ...the words this far under it, in a band SP_WORDS_H tall
#define SP_WORDS_H     40.0f
#define SP_SPIN_MIN    1.0f   // the spinner turning this long at least once the words are in (however fast the account)...
#define SP_CHECK_T     0.45f  // ...then, your account in, giving way to the check over this (shrinking SP_SPIN_SHRINK)...
#define SP_SPIN_SHRINK 0.4f
#define SP_CHECK_DISC  1.15f  // ...the check's disc this much the spinner's size, the mark SP_CHECK_MARK of the disc...
#define SP_CHECK_MARK  0.55f
#define SP_CHECK_HOLD  0.8f   // ...and up this long before the splash goes
#define SP_EMBERS      22     // embers rising after the lock (the sign-in's too), up from this far down...
#define SP_EMBERS_Y    0.45f
#define SP_EMBERS_IN   1.5f   // ...coming up over this

#define SP_HOLD       2.0f    // into the sign-in: up this long after the lock at least, then the logo glides up...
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
	"glow-white", UI_FX_HEX, 0, 0.03f, 0, 16, 0.55f, 0.25f, 1.3f, 0.7f, UI_FX_OUTWARD, 0, 1.1f, 2.4f,
	0.03f, 0.006f, 0, 0, 0xfff1c8, 0xff4a14, 1, false,
};
static const qwl_fx_t sp_burst = {    // the lock's: a ring of them flung wide
	"glow-white", UI_FX_HEX, 0.3f, 0.42f, 0, 56, 0.9f, 0.4f, 1.9f, 0.9f, UI_FX_OUTWARD, 0, 0.45f, 1.8f,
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
static double sp_in_at;    // into the game: your account in, the check from then (UI_Now; 0: not yet)
TRANSIENT static float sp_heard = -2;   // the model's clock last frame (-2: not since a live reload): its beats' sounds

// Seconds since the model started (negative: not yet).
static float Sp_Clock(void)
{
	return sp_logo_at ? (float)(UI_Now() - sp_logo_at) : -1;
}

// Whether this start goes into the game: signed in, with a session the
// server didn't turn down (else the logo glides up into the sign-in).
static qbool Sp_Entering(void)
{
	return QWL_API_HasSession() && !sp_force_signin && Me_Now()->state != QWL_ME_FAILED;
}

// Into the game, how far the logo's view has gone for the sign-in's (0..1),
// t into the model.
static float Sp_Swap(float t)
{
	return Sp_Entering() ? EaseInOutCubic(Clamp01((t - SP_LOCK - SP_LOGO_HOLD) / SP_SWAP_T)) : 0;
}

// Whether it's waited long enough (t: up this long): into the game, your
// account in and its check up a moment; into the sign-in, its moment.
static qbool Sp_Ready(float t)
{
	if (t >= SP_MAX) return true;
	if (Sp_Entering()) return sp_in_at && UI_Now() - sp_in_at >= SP_CHECK_HOLD;
	return Sp_Clock() >= SP_LOCK + SP_HOLD;
}

// Whether it's still over the screen (the keys': nothing under it yet).
qbool Splash_Up(void)
{
	return !sp_done && !qwl_autoshot.integer;
}

static void Sp_Restart(void)
{
	sp_at = sp_logo_at = sp_out = sp_in_at = 0;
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
		Sound_Preload(QWL_SND_SPLASH_RISE);   // (loaded as they first played, they'd stall the frame and slip off the beat)
		Sound_Preload(QWL_SND_SPLASH_HIT);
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
	at->h = Sp_Height(t, sp_to_signin ? 1 : cover) * (1 + SP_SWAP_PUSH * Sp_Swap(t));   // (no push as it goes: it glides instead)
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

// The splash's sounds, each the frame the model's clock crosses its beat: the
// riser as the model starts (its height cut to land on the lock), the slam at
// the lock. Not timed as one file from the start: a frame that stalls there
// would slip it off the slam. A live reload plays none of those it's past.
static void Sp_Beats(float t)
{
	if (sp_heard > -2) {
		if (sp_heard < 0 && t >= 0) Sound_Play(QWL_SND_SPLASH_RISE);
		if (sp_heard < SP_LOCK && t >= SP_LOCK) Sound_Play(QWL_SND_SPLASH_HIT);
	}
	sp_heard = t;
}

// QWLeague under the logo, once the lock's flash has gone: fading in and
// rising into place, keeping with the logo as it punches, drifts and goes.
static void Sp_Word(const sp_place_t *at, float t)
{
	float e = EaseOutCubic(Clamp01((t - SP_LOCK - SP_WORD_AT) / SP_WORD_T)), y, o, wh, gap, x;
	qwl_text_t head = TS(F_DISPLAY, at->h * SP_WORD_PX, SP_WORD_TRACK, COL_ACCENT), tail = head;
	if (e <= 0) return;
	tail.color = COL_WHITE;
	wh = UI_TextWidth(head, SP_WORD_HEAD);
	gap = head.track * head.px;   // (a width leaves out the spacing after its last letter)
	x = at->cx - (wh + gap + UI_TextWidth(tail, SP_WORD_TAIL)) / 2;
	y = at->cy + at->h / 2 + at->h * SP_WORD_GAP + UI_CapHeight(head) * SP_WORD_RISE * (1 - e);
	o = PushAlpha(e);
	UI_TextAt(x, y, head, SP_WORD_HEAD);
	UI_TextAt(x + wh + gap, y, tail, SP_WORD_TAIL);
	PopAlpha(o);
}

// Into the game, centred where the logo was (sliding in): SIGNING IN under
// the spinner (SP_SPIN_MIN at least, and while your account loads); once it's
// in, the spinner shrinking away for a check on the accent, popping in.
static void Sp_SignIn(float t, double now)
{
	float te = EaseOutCubic(Clamp01((t - SP_LOCK - SP_TEXT_AT) / SP_TEXT_T));
	float k = sp_in_at ? Clamp01((float)(now - sp_in_at) / SP_CHECK_T) : 0;
	float cx = CW / 2 - QWL_ENTER_SLIDE * (1 - te), cy = CH * SP_TEXT_Y - SP_ICON_UP, o, d;
	qwl_text_t m = THead(QWL_ENTER_PX, COL_WHITE);
	o = PushAlpha(te);
	if (k < 1) {
		float so = PushAlpha(1 - k);
		Draw_Spinner(cx, cy, QWL_SPIN_R * (1 - SP_SPIN_SHRINK * k));
		PopAlpha(so);
	}
	if (k > 0) {
		d = 2 * QWL_SPIN_R * SP_CHECK_DISC * EaseOutBack(k);
		UI_NineSliceTint(RCentered(Rect(cx, cy, 0, 0), d, d), d / 2, "rr-white", COL_ACCENT, 1.0f);
		UI_PicTint(RCentered(Rect(cx, cy, 0, 0), d * SP_CHECK_MARK, d * SP_CHECK_MARK), "icon-check", COL_WHITE, 1.0f);
	}
	m.track = QWL_ENTER_TRACK;
	UI_TextBox(Rect(cx - CW / 2, cy + QWL_SPIN_R + SP_WORDS_GAP, CW, SP_WORDS_H), m, HA_CENTER, VA_MIDDLE, "SIGNING IN");
	PopAlpha(o);
}

void Splash_Draw(float cover)
{
	float t, o, swap;
	sp_place_t at;
	double now = UI_Now();
	UI_Backdrop(HIT_MODAL_BACK, Rect(0, 0, CW, CH));   // nothing under it takes a click
	if (!sp_logo_at && now - sp_at >= SP_WAIT + SP_MODEL_WAIT) {   // the model won't come: the flat logo
		sp_flat = true;
		sp_logo_at = now;
	}
	t = Sp_Clock();
	swap = Sp_Swap(t);
	if (Sp_Entering() && !sp_in_at && t >= SP_LOCK + SP_TEXT_AT + SP_TEXT_T + SP_SPIN_MIN && Me_Now()->state == QWL_ME_READY) {
		sp_in_at = now;   // (the spinner seen its moment, your account in: the check from now)
	}
	Sp_Beats(t);
	Sp_Place(t, cover, &at);
	o = PushAlpha(cover);
	UI_Fill(Rect(0, 0, CW, CH), QWL_RGB(QWL_HEX_SHADE, 255));
	if (t >= SP_LOCK) Draw_SplashEmbers(Clamp01((t - SP_LOCK) / SP_EMBERS_IN));
	PopAlpha(o);
	if (swap < 1) {   // the logo's view (into the game, it goes for the sign-in's)
		o = PushAlpha((sp_out && sp_to_signin ? 1 : cover) * (1 - swap));   // (into the sign-in, the logo stays: it's that screen's)
		Sp_Logo(&at, t);
		PopAlpha(o);
		o = PushAlpha(cover * (1 - swap));
		if (t >= 0) Sp_Lock(t, at.cx, at.cy, at.h);
		Sp_Word(&at, t);
		PopAlpha(o);
	}
	o = PushAlpha(cover);
	if (Sp_Entering() && t >= SP_LOCK + SP_TEXT_AT) Sp_SignIn(t, now);   // into the game: SIGNING IN alone, centred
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
	PERSIST(p, sp_in_at);
}

// ---------------------------------------------------------------------------
// the update

#define UP_WORDS_Y  0.47f       // its words' top, of the screen's height...
#define UP_HEAD_PX  WP(44)
#define UP_SUB_PX   WP(14)
#define UP_PCT_PX   WP(26)      // the percentage under the bar
#define UP_BODY_PX  WP(18)      // ...UPDATE READY's words
#define UP_BAR_W    WP(620)     // ...the bar under them
#define UP_BAR_H    WP(10)
#define UP_GAP      WP(18)
#define UP_BTN_W    WP(260)     // RESTART NOW
#define UP_BTN_H    WP(56)
#define UP_STEP_MIN 1.0         // each step on screen at least this long (seconds): a fast update still reads as one
#define UP_AUTO_S   5           // at start: RESTART NOW pressed by itself after this many seconds
#define UP_LOCK_W   WP(640)     // the lock while the client runs: its dialog this wide...
#define UP_LOCK_PX  WP(19)      // ...its words this big, their lines this far apart...
#define UP_LOCK_LINE 1.5f
#define UP_LOCK_VER_GAP WP(14)  // ...under the version
#define UP_LOCK_IN  0.3f        // ...coming in over this (seconds)
#define UP_MOCKS    5           // qwl_update_mock: at start 1 fetching, 2 ready, 3 failed; running, the lock: 4 available, 5 failed

// The steps it shows, one after another, each at least UP_STEP_MIN: the
// release found, its files coming, put in place, then the restart it needs.
typedef enum { UPS_NONE, UPS_FOUND, UPS_FETCH, UPS_INSTALL, UPS_READY } up_stage_t;

TRANSIENT static double     up_since;      // up since (UI_Now; 0: not up)
TRANSIENT static int        up_mock;       // qwl_update_mock's (0: the update's own)
TRANSIENT static up_stage_t up_stage;      // the step on screen...
TRANSIENT static double     up_stage_at;   // ...since (UI_Now)
TRANSIENT static double     up_lock_at;    // the lock up since (UI_Now; 0: not up)

static void Up_Status(qwl_update_status_t *st)
{
	QWL_Update_Status(st);
	if (!up_mock) return;
	memset(st, 0, sizeof(*st));
	strlcpy(st->version, "2026.12.01-4f2a9c1e", sizeof(st->version));
	st->required = true;
	st->at_start = up_mock <= 3;
	st->total = 412 * 1024 * 1024;
	st->done = up_mock == 1 ? st->total * 37 / 100 : st->total;
	st->state = up_mock == 1   ? QWL_UPDATE_FETCHING
	            : up_mock == 2 ? QWL_UPDATE_READY
	            : up_mock == 4 ? QWL_UPDATE_AVAILABLE
	                           : QWL_UPDATE_FAILED;
	if (up_mock == 3 || up_mock == 5) {
		strlcpy(st->why, "qwleague/qwl-ui.pk3 didn't come: the file host couldn't be reached.", sizeof(st->why));
	}
}

// Whether no match is under way: idle, or only searching (a ready check, a
// lobby's vote, the game itself are never covered or restarted out of).
static qbool Up_MatchFree(void)
{
	qwl_qstate_t q = Match_QueueState();
	return q == Q_IDLE || q == Q_SEARCHING;
}

// Whether it may come up now: out of a game, a replay and any match (it
// comes in meanwhile, and shows once they're over: its keys are all its own,
// ESC too, so it never stands between you and a game); at start, once the
// splash has played: the moment it would go, the update takes its place,
// never the screen under it.
static qbool Up_Free(const qwl_update_status_t *st)
{
	if (up_mock) return true;
	if (cls.state != ca_disconnected || QWL_Clip_Active() || !Up_MatchFree()) return false;
	return !st->at_start || sp_out || !Splash_Up();
}

// The step the update's own state calls for; none when there's nothing to
// show (current, failed).
static up_stage_t Up_Want(const qwl_update_status_t *st)
{
	if (st->state == QWL_UPDATE_READY) return UPS_READY;
	if (st->state == QWL_UPDATE_FETCHING) return UPS_FETCH;
	return st->go && st->state == QWL_UPDATE_CHECKING ? UPS_FOUND : UPS_NONE;   // (the player's: up from the press)
}

// Whether it's up, over everything: for the check at start (nothing to lose
// then) and the update the player said go to (the lock's button): a step to
// show, or a check the server asked for that failed (tried again shortly).
// A newer one found otherwise: the lock (Update_Locked).
static qbool Up_Shown(const qwl_update_status_t *st)
{
	return (st->at_start || st->go) && (Up_Want(st) != UPS_NONE || (st->state == QWL_UPDATE_FAILED && st->required)) && Up_Free(st);
}

qbool Update_Up(void)
{
	qwl_update_status_t st;
	Up_Status(&st);
	return Up_Shown(&st);
}

// The step on screen moved on toward the one wanted (Up_Want), one at a
// time, each held UP_STEP_MIN; none when none is.
static void Up_Advance(const qwl_update_status_t *st)
{
	up_stage_t want = Up_Want(st);
	if (want == UPS_NONE) {
		up_stage = UPS_NONE;
		return;
	}
	if (up_stage == UPS_NONE) {
		up_stage = UPS_FOUND;
		up_stage_at = UI_Now();
	}
	else if (up_stage < want && UI_Now() - up_stage_at >= UP_STEP_MIN) {
		up_stage++;
		up_stage_at = UI_Now();
	}
}

// Every frame (the screen up or not): the steps moved on; up, the screen
// brought up for it; in, the client restarted: at start once UPDATE READY's
// countdown runs out (or RESTART NOW), the player's own update a moment after
// RESTARTING shows (they've said so already).
void Update_Think(void)
{
	qwl_update_status_t st;
	Up_Status(&st);
	if (!Up_Free(&st)) return;
	Up_Advance(&st);
	if (!Up_Shown(&st)) {
		up_since = 0;
		return;
	}
	if (m_state != m_qwleague) M_EnterMenu(m_qwleague);
	if (up_stage != UPS_READY || up_mock) return;
	if (UI_Now() - up_stage_at >= (st.go ? UP_STEP_MIN : UP_AUTO_S)) QWL_Update_Restart();
}

qbool Update_Click(int id)
{
	if (id == HIT_UPDATE_QUIT) {   // (a failed one: the way out without the console)
		if (!up_mock) Cbuf_AddText("quit\n");
		Sound_Play(QWL_SND_BACK);
		return true;
	}
	if (id != HIT_UPDATE_RESTART && id != HIT_UPDATE_GO) return false;
	if (!up_mock && id == HIT_UPDATE_RESTART) QWL_Update_Restart();
	if (!up_mock && id == HIT_UPDATE_GO) QWL_Update_Go();
	Sound_Play(QWL_SND_CONFIRM);
	return true;
}

// A step's bar: how full (k), its colour, a sweep while it's working.
static void Up_Bar(float y, float k, color_t c, qbool working)
{
	float x = (CW - UP_BAR_W) / 2;
	UI_Card(Rect(x, y, UP_BAR_W, UP_BAR_H), COL_SURFACE_3);
	UI_Card(Rect(x, y, UP_BAR_W * k, UP_BAR_H), c);
	if (working) UI_ProgressSweep(Rect(x, y, UP_BAR_W * (k > 0 ? k : 1), UP_BAR_H), UP_BAR_H / 2);
}

// UPDATE READY's foot: what it needs (a restart), RESTART NOW, and at start
// the countdown till it restarts by itself; the player's own update, just
// that it's restarting (they've said so).
static void Up_Ready(float y, qbool at_start)
{
	qwl_text_t body = TBody(UP_BODY_PX, COL_FG), note = TLabel(UP_SUB_PX, COL_FG_2);
	double left = UP_AUTO_S - (UI_Now() - up_stage_at);
	if (!at_start) {
		UI_TextBox(Rect(0, y, CW, UP_BODY_PX * 1.5f), body, HA_CENTER, VA_MIDDLE, "QWLeague restarts to apply the update.");
		return;
	}
	UI_TextBox(Rect(0, y, CW, UP_BODY_PX * 1.5f), body, HA_CENTER, VA_MIDDLE, "To apply the update, QWLeague needs to restart.");
	y += UP_BODY_PX * 1.5f + UP_GAP * 1.5f;
	UI_Button(HIT_UPDATE_RESTART, Rect((CW - UP_BTN_W) / 2, y, UP_BTN_W, UP_BTN_H), BTN_PRIMARY, "RESTART NOW", 1.0f);
	note.track = 0.25f;
	UI_TextBox(Rect(0, y + UP_BTN_H + UP_GAP, CW, UP_SUB_PX * 1.4f), note, HA_CENTER, VA_MIDDLE,
	           va("RESTARTING BY ITSELF IN %d", (int)ceil(max(0.0, left))));
}

void Update_Draw(void)
{
	// each step's head (the player's own update ready: RESTARTING)
	static const char *const heads[] = { "", "UPDATE FOUND", "DOWNLOADING UPDATE", "INSTALLING UPDATE", "UPDATE READY" };
	qwl_update_status_t st;
	float k, y;
	qbool failed;
	qwl_text_t sub = TLabel(UP_SUB_PX, COL_FG_2);

	Up_Status(&st);
	Up_Advance(&st);   // (the frame it comes up shows its first step: no frame of the screen under it)
	failed = up_stage == UPS_NONE;   // (shown with no step: a failed check the server asked for)
	k = st.state == QWL_UPDATE_READY ? 1.0f : st.total > 0 ? bound(0.0f, (float)((double)st.done / (double)st.total), 1.0f) : 0.0f;
	if (!up_since) up_since = UI_Now();
	UI_Backdrop(HIT_MODAL_BACK, Rect(0, 0, CW, CH));   // nothing under it takes a click
	UI_Fill(Rect(0, 0, CW, CH), QWL_RGB(QWL_HEX_SHADE, 255));
	Draw_SplashEmbers(1);
	Draw_ArrivingLogo(up_since);
	y = CH * UP_WORDS_Y;
	UI_TextBox(Rect(0, y, CW, UP_HEAD_PX), THead(UP_HEAD_PX, failed ? COL_LOSS : up_stage == UPS_READY ? COL_WIN : COL_WHITE),
	           HA_CENTER, VA_MIDDLE,
	           failed ? "THE UPDATE DIDN'T COME IN" : up_stage == UPS_READY && st.go ? "RESTARTING" : heads[up_stage]);
	y += UP_HEAD_PX + UP_GAP;
	sub.track = 0.25f;
	UI_TextBox(Rect(0, y, CW, UP_SUB_PX * 1.4f), sub, HA_CENTER, VA_MIDDLE,
	           failed                  ? "TRYING AGAIN IN A MOMENT"
	           : up_stage == UPS_FOUND && st.total > 0 ? va("VERSION %s  -  %s TO DOWNLOAD", UI_Upper(st.version), FmtBytes(st.total))
	           : up_stage == UPS_FETCH ? va("VERSION %s  -  %s OF %s", UI_Upper(st.version), FmtBytes(st.done), FmtBytes(st.total))
	                                   : va("VERSION %s", UI_Upper(st.version)));
	y += UP_SUB_PX * 1.4f + UP_GAP * 2;
	if (failed) {   // why, and QUIT under it (it tries again by itself meanwhile)
		Up_Bar(y, 1, COL_LOSS, false);
		y += UP_BAR_H + UP_GAP;
		UI_TextBox(Rect((CW - UP_BAR_W) / 2, y, UP_BAR_W, UP_SUB_PX * 3), TBody(UP_SUB_PX, COL_FG_2), HA_CENTER, VA_TOP, st.why);
		UI_Button(HIT_UPDATE_QUIT, Rect((CW - UP_BTN_W) / 2, y + UP_SUB_PX * 3 + UP_GAP, UP_BTN_W, UP_BTN_H), BTN_MUTED, "QUIT", 1.0f);
		return;
	}
	if (up_stage == UPS_READY) {
		Up_Ready(y, st.at_start);
		return;
	}
	Up_Bar(y, up_stage == UPS_FOUND ? 0 : up_stage == UPS_INSTALL ? 1 : k, COL_ACCENT, true);
	if (up_stage == UPS_FETCH) {
		UI_TextBox(Rect((CW - UP_BAR_W) / 2, y + UP_BAR_H + UP_GAP, UP_BAR_W, UP_HEAD_PX), THead(UP_PCT_PX, COL_WHITE), HA_RIGHT, VA_TOP,
		           va("%d%%", (int)(k * 100)));
	}
}

// While the client runs (a release published, a refusal as old): a newer
// release found, the client is locked behind a dialog — nothing under it
// takes a click or a key (an old client's requests are the server's to refuse
// anyway: its API may have moved on). It says so before anything is fetched:
// UPDATE REQUIRED and UPDATE AND RESTART, when is the player's, and then the
// update's own screen shows each step (Update_Draw). Never over a game, a
// replay or a match under way: it comes up once they're over.
qbool Update_Locked(void)
{
	qwl_update_status_t st;
	qbool waiting;
	Up_Status(&st);
	waiting = st.state == QWL_UPDATE_AVAILABLE || (st.state == QWL_UPDATE_FAILED && st.required);
	if (st.at_start || st.go || !waiting) return false;
	return up_mock || (cls.state == ca_disconnected && !QWL_Clip_Active() && Up_MatchFree());
}

// The lock's words, wrapped to the dialog: the version (none: a failure's),
// then what it means. Where (room: Dialog_Begin's) NULL: only measured.
// Returns their height.
static float Up_LockWords(const qwl_rect_t *room, const qwl_update_status_t *st)
{
	qwl_text_t body = TBody(UP_LOCK_PX, COL_FG), ver = TLabel(UP_SUB_PX, COL_FG_2);
	float w = UP_LOCK_W - 2 * DIALOG_PAD, line = UP_LOCK_PX * UP_LOCK_LINE, top = 0;
	qbool failed = st->state == QWL_UPDATE_FAILED;
	const char *lead = failed ? st->why : "A new version of QWLeague is available.";   // a row of its own
	const char *say = failed ? "Try again, or quit and start QWLeague later."
	                         : "Update to continue playing; QWLeague will download it and restart.";
	if (!failed) {
		top = UP_SUB_PX * 1.4f + UP_LOCK_VER_GAP;
		ver.track = 0.25f;
		if (room) UI_TextBox(Rect(room->x, room->y, w, UP_SUB_PX * 1.4f), ver, HA_LEFT, VA_MIDDLE, va("VERSION %s", UI_Upper(st->version)));
	}
	if (room) UI_Paragraph(room->x, room->y + top, body, w, line, lead);
	top += UI_ParagraphHeight(body, w, line, lead);
	if (room) UI_Paragraph(room->x, room->y + top, body, w, line, say);
	return top + UI_ParagraphHeight(body, w, line, say);
}

void Update_DrawLock(void)
{
	static const qwl_dialog_btn_t go[] = { { HIT_UPDATE_GO, "UPDATE AND RESTART", BTN_PRIMARY } };
	static const qwl_dialog_btn_t again[] = { { HIT_UPDATE_GO, "TRY AGAIN", BTN_PRIMARY }, { HIT_UPDATE_QUIT, "QUIT", BTN_MUTED } };
	qwl_update_status_t st;
	qwl_dialog_t d;
	qwl_rect_t room;
	qbool failed;
	if (!Update_Locked()) {
		up_lock_at = 0;
		return;
	}
	if (!up_lock_at) up_lock_at = UI_Now();
	Up_Status(&st);
	failed = st.state == QWL_UPDATE_FAILED;
	memset(&d, 0, sizeof(d));
	d.w = UP_LOCK_W;
	d.h = Up_LockWords(NULL, &st);
	d.kicker = "QWLEAGUE UPDATE";
	d.title = failed ? "THE UPDATE DIDN'T COME IN" : "UPDATE REQUIRED";
	d.tone = failed ? COL_LOSS : COL_ACCENT;
	d.shade = HIT_MODAL_BACK;   // (nothing under it: the client's locked till it's updated)
	d.btn = failed ? again : go;
	d.n_btn = failed ? (int)(sizeof(again) / sizeof(again[0])) : 1;
	room = Dialog_Begin(&d, EaseOutCubic(Clamp01((float)(UI_Now() - up_lock_at) / UP_LOCK_IN)));
	Up_LockWords(&room, &st);
	Dialog_End();
}

// qwl_update_mock 0-5: the update made up (at start, over everything: 1
// fetching, 2 ready, 3 failed; running, its lock: 4 available, 5 failed; 0
// the update's own). Nothing is fetched or restarted.
qbool Update_Command(const char *name)
{
	if (strcmp(name, "qwl_update_mock")) return false;
	up_mock = Cmd_Argc() > 1 ? bound(0, atoi(Cmd_Argv(1)), UP_MOCKS) : 0;
	up_since = 0;
	up_stage = UPS_NONE;
	if (up_mock) M_EnterMenu(m_qwleague);
	return true;
}

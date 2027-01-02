/*
QWLeague UI framework — see qwl_ui.c.

Everything is in canvas units: a virtual screen CH units tall (720 /
qwl_ui_scale) whose width follows the window's aspect. One frame:

	UI_BeginFrame();          // scale, canvas size, clears hit regions
	... draw with UI_* ...
	UI_EndFrame();            // resolves which region the mouse is over

Hit testing is retained-free: widgets register a region with an int id while
drawing; the screen's key/mouse handler asks UI_Hover() / reacts to the id.
Colours come from the web app's tokens (qwl_theme.h, generated from app.css).
Two parts are headers of their own, included where they stand: the tokens
(qwl_ui_tokens.h) and the widgets and components (qwl_ui_widgets.h); include
this, never a part.
*/
#ifndef QWL_UI_H
#define QWL_UI_H

#include "qwl_theme.h"
#include "qwl_model3d.h"   // UI_Model's pose

// ---- the tokens (qwl_ui_tokens.h)
#include "qwl_ui_tokens.h"

// ---------------------------------------------------------------------------
// canvas state

typedef struct {
	float s;           // canvas unit -> menu projection unit
	float cw, ch;      // canvas size
	float ox, oy;      // translation applied to everything drawn
	float k;           // the scale everything's drawn at, of the frame's own (UI_ScaleBegin; 1 outside)
	float xs;          // ...and along x, more than that (a stretch: positions and widths, not glyphs; 1 outside)
	int   hover;       // region id under the mouse (resolved at UI_EndFrame)
	qbool hover_backdrop;   // ...and it's a backdrop (UI_Backdrop), not something to press
	float mx, my;      // mouse in canvas units, -1 when unknown
	qbool inert;       // drawing something on its way out: register no regions
	int   px_w, px_h;  // the render size in pixels (the UI draws in real pixels)
	double now;        // the UI's clock (UI_Now)
	double real;       // ...and curtime when it last moved
} qwl_ui_t;

extern qwl_ui_t qwl_ui;
#define CW (qwl_ui.cw)
#define CH (qwl_ui.ch)

void  UI_BeginFrame(void);
void  UI_EndFrame(void);
// After drawing, the engine's 2D projection handed back: the menu's
// (menuwidth x menuheight, inside M_Draw), or, over the game, the game's
// canvas (vid.width x vid.height), which the console and the rest of the
// HUD draw in next. Main thread.
void  UI_FinishFrame(void);
void  UI_FinishOverlay(void);
void  UI_SetMouse(float vid_x, float vid_y); // window pixels -> canvas
int   UI_Hover(void);
float UI_Ease(float cur, float target, float dt, float speed);
// The UI's clock, in seconds: real time, except that a frame that stalled
// (a driver, the OS, a disk) counts as UI_STALL at most. Time every entrance
// on it (a page's, a tab's: t0 = UI_Now(), then UI_Now() - t0), never on
// curtime, and no hitch can eat one: the animation waits it out. Moved on by
// UI_BeginFrame.
#define UI_STALL 0.1
double UI_Now(void);
// What loops on its own (a model turning, a character breathing) runs on
// this: curtime, but one fixed moment while qwl_autoshot is on, so every
// screenshot pass catches it the same (tools/qwl_shotcheck.py).
double UI_AnimTime(void);

// ---------------------------------------------------------------------------
// rects + layout

typedef struct { float x, y, w, h; } qwl_rect_t;

qwl_rect_t Rect(float x, float y, float w, float h);
qwl_rect_t RInset(qwl_rect_t r, float d);
qwl_rect_t RInsetXY(qwl_rect_t r, float dx, float dy);
qwl_rect_t RCentered(qwl_rect_t in, float w, float h);
qwl_rect_t RCutLeft(qwl_rect_t *r, float w, float gap);   // take w off the left, leave the rest
qwl_rect_t RCutRight(qwl_rect_t *r, float w, float gap);
qwl_rect_t RCutTop(qwl_rect_t *r, float h, float gap);
qwl_rect_t RCol(qwl_rect_t r, int n, float gap, int i);   // i-th of n equal columns
qwl_rect_t RCell(qwl_rect_t r, int cols, int rows, float gap, int i);
qwl_rect_t ROffset(qwl_rect_t r, float dx, float dy);

void UI_Region(int id, qwl_rect_t r);
void UI_Backdrop(int id, qwl_rect_t r);   // takes clicks, gives no hover feedback
// Layout on the screen's pixels (in the transform now): an x / y / box moved
// to the nearest pixel edges, so fills and nine-slices laid on them meet
// exactly and straight edges stay sharp. Snap inside a grow, not before it.
float      UI_SnapX(float x);
float      UI_SnapY(float y);
qwl_rect_t UI_SnapRect(qwl_rect_t r);

#define WP_GROW 12.0f   // the most a press-able grows across under the pointer (UI_GrowBegin), canvas units: a clip round a row leaves it this

// Regions registered until UI_HitBoundsEnd are trimmed to r (UI_ClipBegin
// sets this too): a row half under a bar is pressable only where it shows.
void  UI_HitBounds(qwl_rect_t r);
void  UI_HitBoundsEnd(void);
// Hard clip to r (canvas units, translated) until UI_ClipEnd: what's drawn in
// between is cut at r's edges — in software, each picture, fill and glyph
// trimmed as it's queued (nothing is flushed). Clips nest.
void UI_ClipBegin(qwl_rect_t r);
void UI_ClipEnd(void);
// Light: what's drawn between UI_BlendAdd and UI_BlendNormal adds its colour
// to what's below instead of covering it (alpha scales how much) — glows,
// sparks, energy. Off again at the frame's start and end.
void UI_BlendAdd(void);
void UI_BlendNormal(void);

// ---------------------------------------------------------------------------
// primitives

void  UI_Fill(qwl_rect_t r, color_t c);
void  UI_HLine(float x, float y, float w, color_t c);
void  UI_Circle(float cx, float cy, float r, color_t c);
void  UI_Line(float x1, float y1, float x2, float y2, float thick, color_t c);
void  UI_Pic(qwl_rect_t r, const char *name, float alpha);          // gfx/qwl/<name>.png
qbool UI_PicExists(const char *name);
float UI_PicAspect(const char *name);   // its width by its height; 1 till it's in
// Tinted: the art's colour times `tint` (white art takes it exactly) — clan colours.
void  UI_PicTint(qwl_rect_t r, const char *name, color_t tint, float alpha);
qbool UI_Model(float fx, float fy, float h, const char *path, float yaw, float pitch, float zoom, color_t light, float lit, const qwl_model_pose_t *pose, float alpha);   // a live .md3, foot at (fx, fy)
void  UI_ModelReflect(float a);   // the next UI_Model is mirrored in a polished floor under its foot, at most a strong, fading down
void  UI_ModelSample(float k);    // ...drawn at k times the screen's pixels (2 else: several on a screen at 1, so they all fit the frame's atlas)
void  UI_ModelLit(float k);       // ...lit k times what it asks for (a caller that doesn't say how lit: dimmed)
// A character following the pointer with its eyes (UI_CharacterLookAt eases it there).
typedef struct { float yaw, pitch, weight; float mx, my; double moved; } qwl_gaze_t;
void  UI_CharacterLookAt(qwl_gaze_t *look, float head_x, float head_y, float depth, float dt);   // the pointer, seen from the head at (head_x, head_y), depth canvas units away
void  UI_CharacterIdle(double t, unsigned seed, float arms, const qwl_gaze_t *look, qwl_model_pose_t *pose);  // a standing character's idle at time t, its arms lowered arms degrees from the model's rest (an A-pose), looking where look says (NULL: its own glances)
// Tinted and turned `radians` about r's centre (particles, streaks); not
// trimmed to a clip: drawn whole while its centre is inside it.
void  UI_PicSpin(qwl_rect_t r, const char *name, float radians, color_t tint, float alpha);
void  UI_NineSliceTint(qwl_rect_t r, float radius, const char *name, color_t tint, float alpha);
void  UI_NineSlice(qwl_rect_t r, float radius, const char *name, float alpha);
// A baked plate whose PNG carries a shadow margin of 1/12 of its height on
// every side (see tools/qwl_assets.py `plate`): drawn so the plate fills r.
void  UI_Plate(qwl_rect_t r, const char *name, float alpha);
void  UI_PlateTint(qwl_rect_t r, const char *name, color_t tint, float alpha);   // ...its colour times tint
void  UI_ReloadPics(void);   // qwl_reload: every picture read again (a re-bake)
void  UI_FreePics(void);     // the UI going (a live reload unloads it): every picture's texture and name given back
// A web avatar id ("avatar-14", "default-2", NULL = default) from the round
// avatar atlas (gfx/qwl/avatar-atlas.png, src/qwleague/generated/qwl_avatars.h).
void  UI_Avatar(qwl_rect_t r, const char *avatar_id, float alpha);
void  UI_AvatarSquare(qwl_rect_t r, const char *avatar_id, float alpha);   // ...square, corners soft
#define QWL_AVATAR_SQ_R 0.07f   // ...this much of its side round (qwl_assets.py's AVATAR_SQ_R)
// Sprite sheets (tools/qwl_assets.py animations, listed in qwl_anims.h).
// UI_Sprite draws one frame of a sheet; UI_AnimFrame one of an animation's
// (its sheets, however many); UI_Anim plays it on the clock, starting at `t0`
// (pass 0 to loop forever from boot). False if `name` is not a known
// animation.
void  UI_Sprite(qwl_rect_t r, const char *name, int frame, int cols, int frames, float alpha);
void  UI_SpriteTint(qwl_rect_t r, const char *name, int frame, int cols, int frames, color_t tint, float alpha);   // ...tinted
qbool UI_AnimFrame(qwl_rect_t r, const char *name, int frame, float alpha);
qbool UI_Anim(qwl_rect_t r, const char *name, double t0, qbool loop, float alpha);
// Looping, with each frame cross-faded into the next: smooth motion from few
// frames (slow turns and drifts). Returns false if `name` is unknown.
qbool UI_AnimBlend(qwl_rect_t r, const char *name, float alpha);
qbool UI_AnimBlendTint(qwl_rect_t r, const char *name, color_t tint, float alpha);   // ...white art in any colour
// A streamed animation (qwl_stream.c: gfx/qwl/stream/<name>.avif) at its native
// rate and resolution. False while its first frame decodes or when it isn't
// streamed — draw the still then. Streams nobody draws close by themselves.
qbool UI_Stream(qwl_rect_t r, const char *name, float alpha);

// ---------------------------------------------------------------------------
// text

typedef enum { F_BODY, F_DISPLAY } qwl_font_t;
typedef enum { HA_LEFT, HA_CENTER, HA_RIGHT } qwl_halign_t;
typedef enum { VA_TOP, VA_MIDDLE, VA_BOTTOM } qwl_valign_t;

typedef struct {
	qwl_font_t font;
	float      px;     // em size
	float      track;  // letter spacing in em
	color_t    color;
	qbool      upper;  // upper-case before drawing (display labels)
} qwl_text_t;

// Ready-made styles; copy and tweak .color as needed.
qwl_text_t TS(qwl_font_t f, float px, float track, color_t c);  // generic
qwl_text_t TBody(float px, color_t c);
qwl_text_t TLabel(float px, color_t c);   // display, caps, wide tracking
qwl_text_t THead(float px, color_t c);    // display, caps, tight tracking
qwl_text_t TName(float px, color_t c);    // display, tight tracking, its case kept: a player's nickname, never forced to caps

float UI_TextWidth(qwl_text_t t, const char *str);
float UI_CapHeight(qwl_text_t t);
// Draw with the cap line at y (VA_TOP), caps centred in r (VA_MIDDLE), or
// the baseline at the bottom of r (VA_BOTTOM) — metric-exact, no nudging.
void  UI_TextBox(qwl_rect_t r, qwl_text_t t, qwl_halign_t ha, qwl_valign_t va, const char *str);
// Cap line at (x, y); returns the width drawn.
float UI_TextAt(float x, float y, qwl_text_t t, const char *str);
// Like UI_TextAt but ellipsised to max_w.
void  UI_TextFit(float x, float y, qwl_text_t t, float max_w, const char *str);
// Raw Quake charset bytes (a name, a team tag: 1-255 each) in the player's
// own charset (gl_consolefont: as their console and scoreboard draw them),
// each a square cell h across from (x, y), at most max_w wide; their width.
float UI_QuakeText(float x, float y, float h, float max_w, const char *bytes);
const char *UI_Upper(const char *str);   // upper-cased into a ring of 16 (for immediate use, never kept); main thread
// Word-wrapped text from (x, cap line y) within max_w; returns the height used.
float UI_Paragraph(float x, float y, qwl_text_t t, float max_w, float line_h, const char *str);
float UI_ParagraphHeight(qwl_text_t t, float max_w, float line_h, const char *str);   // what UI_Paragraph would take
float UI_ParagraphCentred(float cx, float y, qwl_text_t t, float max_w, float line_h, int lines, const char *str);   // ...each line centred on cx, `lines` at most (the last cut with ...); its height

// ---- widgets and components (qwl_ui_widgets.h)
#include "qwl_ui_widgets.h"

#endif

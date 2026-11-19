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
*/
#ifndef QWL_UI_H
#define QWL_UI_H

#include "qwl_theme.h"
#include "qwl_model3d.h"   // UI_Model's pose

// ---------------------------------------------------------------------------
// tokens

#define QWL_RGB(hex, a) RGBA_TO_COLOR(((hex) >> 16) & 0xff, ((hex) >> 8) & 0xff, (hex) & 0xff, (a))

#define COL_BG            QWL_RGB(QWL_HEX_BG, 255)
#define COL_SURFACE       QWL_RGB(QWL_HEX_SURFACE, 255)
#define COL_SURFACE_2     QWL_RGB(QWL_HEX_SURFACE_2, 255)
#define COL_SURFACE_3     QWL_RGB(QWL_HEX_SURFACE_3, 255)
#define COL_BORDER        QWL_RGB(QWL_HEX_BORDER, 255)
#define COL_BORDER_STRONG QWL_RGB(QWL_HEX_BORDER_STRONG, 255)
#define COL_FG            QWL_RGB(QWL_HEX_FG, 255)
#define COL_FG_2          QWL_RGB(QWL_HEX_FG_2, 255)
#define COL_FG_DIM        QWL_RGB(QWL_HEX_FG_DIM, 255)
#define COL_FG_FAINT      QWL_RGB(0x5a5a66, 255) // web's fg-faint is tuned for a lighter ground
#define COL_ACCENT        QWL_RGB(QWL_HEX_ACCENT, 255)
#define COL_ACCENT_HOT    QWL_RGB(QWL_HEX_ACCENT_HOT, 255)
#define COL_ACCENT_DEEP   QWL_RGB(QWL_HEX_ACCENT_DEEP, 255)
#define COL_WIN           QWL_RGB(QWL_HEX_WIN, 255)
#define COL_PLATE         QWL_RGB(0x202027, 255)  // a card with no cover: the plain plate a frame or a portrait is sold on
#define COL_BRASS         QWL_RGB(0xc9a227, 255)  // the shop's premium tiles: their brass edge and hairlines
#define COL_PCARD         QWL_RGB(0x1a1918, 255)  // ...their warm plate
#define COL_EMBER_CORE    QWL_RGB(0xffedd2, 255)  // the rune's embers (web runeReward: CORE...
#define COL_EMBER_AMBER   QWL_RGB(0xffbe73, 255)  // ...to AMBER)
#define COL_EMBER_HALO    QWL_RGB(0xe68c46, 255)  // ...and the halo they rise out of
#define COL_CREAM         QWL_RGB(0xf7f0dd, 255)  // a Rune balance
#define COL_PSTAGE        QWL_RGB(0x191820, 255)  // ...and the stage the card stands on
#define COL_WIN_DEEP      QWL_RGB(0x1f9e55, 255)  // the win green deep enough for white on it (a count's pill)
#define COL_LOSS          QWL_RGB(QWL_HEX_LOSS, 255)
#define COL_GOLD          QWL_RGB(QWL_HEX_WARN, 255)
#define HEX_WHITE         0xffffff
#define HEX_BLACK         0x000000
#define COL_WHITE         QWL_RGB(HEX_WHITE, 255)
#define COL_INK           QWL_RGB(0x1f1f1f, 255)  // text on white (Google button)
#define COL_BLACK         QWL_RGB(0x000000, 255)
#define COL_RIM_LIFT      QWL_RGB(0x464654, 255)  // a rim lifted a step off the strong border (glass controls)
#define COL_GILT          QWL_RGB(0xf2c87a, 255)  // gilt: a clan banner's bar and trim
#define COL_SCRIM         QWL_RGB(QWL_HEX_SCRIM, 255)  // laid over art (a map shot) to set text on it
#define COL_TWITCH        QWL_RGB(0x9146ff, 255)  // Twitch's purple: a game being cast
#define COL_TWITCH_HOT    QWL_RGB(0xbf94ff, 255)  // ...lighter, for text on the dark

// White rules over the dark surfaces, by weight: row separators, panel / table
// rules, the dividers between figures.
#define COL_RULE_FAINT    QWL_RGB(0xffffff, 8)
#define COL_RULE          QWL_RGB(0xffffff, 14)
#define COL_RULE_STRONG   QWL_RGB(0xffffff, 22)

// The client's own shades (not the web theme's): hexes for the ones drawn at
// several alphas, colours for the rest.
#define QWL_HEX_SHADE     0x040406   // the darkest: a modal's backdrop, a key cap's side
#define QWL_HEX_BAND      0x0b0b0e   // the dark band behind a header or the footer
#define QWL_HEX_NAVBAR    0x09090a   // the top bar's band and the sub-bar: near black (flat; topbar-* art matches it)
#define QWL_HEX_HOLE      0x0a0a0c   // a well behind a portrait or a card
#define QWL_HEX_SCRIM     0x06060a   // laid over art to set text on it
#define QWL_HEX_KIT_NONE  0x8a8a8a   // QW colour 16 (no colour) as a side's light
#define QWL_HEX_GOLD_WEB  0xf2c14e   // the web's gold: MVPs, top ratings
#define QWL_HEX_EMBER     0xff8a3c   // embers rising (Draw_Embers: HOME, the tournament stage): their glow...
#define QWL_HEX_EMBER_HOT 0xffd8a0   // ...their spark
// The ground every page stands on (qwl_ground.c): its cells' deepest, near
// black (the ground recedes; the boxes, edged, carry the contrast), their
// lightest, the grey of the light at the edges, what's under the cells (their
// seams, as they materialize), and the haze PLAY's lit stage fades into
#define QWL_HEX_GROUND_DEEP 0x060607
#define QWL_HEX_GROUND_MID  0x0f0f11
#define QWL_HEX_GROUND_GLOW 0x18181b
#define QWL_HEX_GROUND_SEAM 0x020202
#define QWL_HEX_GROUND_HAZE 0x0d0e10
#define COL_WIN_SOFT      QWL_RGB(0x86efac, 255)  // winning, less so: a winrate, a rating over 1.3
#define COL_WIN_BRIGHT    QWL_RGB(0x4ade80, 255)  // ...more so: a rating over 1.7
#define COL_GOLD_WEB      QWL_RGB(QWL_HEX_GOLD_WEB, 255)
#define COL_SILVER        QWL_RGB(0xd4d8de, 255)  // second place; unearned names
#define COL_BRONZE        QWL_RGB(0xd08a52, 255)  // third place
#define COL_TEAM1         QWL_RGB(0xff6a5c, 255)  // team 1's text (red), winning
#define COL_TEAM1_DIM     QWL_RGB(0xa04040, 255)  // ...losing
#define COL_TEAM2         QWL_RGB(0x7d8cff, 255)  // team 2's text (blue), winning
#define COL_TEAM2_DIM     QWL_RGB(0x4a56a0, 255)  // ...losing
#define COL_LOCKED        QWL_RGB(0x4a4f57, 255)  // a tier not reached yet
#define COL_LOCKED_LIT    QWL_RGB(0x5a616b, 255)  // ...its family's mark
#define COL_LOCKED_DEEP   QWL_RGB(0x2a2e35, 255)  // ...its gem, unlit
#define COL_KEY           QWL_RGB(0x22222a, 255)  // a replay control's key cap
#define COL_KEY_HOT       QWL_RGB(0x34343e, 255)  // ...under the pointer
#define COL_ACCENT_SHADE  QWL_RGB(0x2c1210, 255)  // a row picked, the accent deep in the dark
#define COL_BAND          QWL_RGB(QWL_HEX_BAND, 255)
// The box: every box's ground — a card, a panel, a list's rows, a tile — a
// step over the page's near-black ground (qwl_ground.c), edged in a lighter
// line so it reads crisp against it. The baked boxes
// (tools/qwl_assets.py's BOX: rr-surface-grad, rr-surface-row*) match it.
#define QWL_HEX_BOX       0x202127                 // over the near-black ground (~1.5x its brightest: the lit top, the light at the sides), its edge (QWL_HEX_BOX_RIM) crisp on it
#define QWL_HEX_BOX_RIM   0x36373e                 // ...its 1px edge (UI_Box; the baked boxes too)
#define QWL_HEX_BOX_HOT   0x2e2f36                 // ...under the pointer
#define QWL_HEX_BOX_TOP   0x27282e                 // ...a step lighter: a heading band, a raised card
#define COL_ROW           QWL_RGB(QWL_HEX_BOX, 255)
#define COL_ROW_HOT       QWL_RGB(QWL_HEX_BOX_HOT, 255)
#define COL_ROW_TOP       QWL_RGB(QWL_HEX_BOX_TOP, 255)
#define COL_ROW_ME        QWL_RGB(0x2e1a17, 255)   // ...yours (warm: the accent's)
#define COL_BOX_RIM       QWL_RGB(QWL_HEX_BOX_RIM, 255)
#define QWL_HEX_DANGER    0x5a1824                 // a danger button's fill (BTN_DANGER): the loss red deep in the dark, on any box...
#define QWL_HEX_DANGER_HOT 0x7c1f30                // ...lighter under the pointer
#define COL_LOSS_DEEP     QWL_RGB(QWL_HEX_DANGER_HOT, 255)   // the loss red deep enough for white on it (COL_WIN_DEEP's kin)
#define COL_WELL          QWL_RGB(0x141519, 255)   // a well in a box, darker than it: a player's slip, a bar's groove
#define COL_GROOVE        QWL_RGB(0x2a2b31, 255)   // a bar's groove on a well
#define COL_PILL          QWL_RGB(0x101117, 255)   // a count's dark pill on a tile or a card (PLAY: who's searching)
#define COL_QWLR_GOLD     QWL_RGB(0xf0a92c, 255)   // a 2.00+ rating's pill: its warm wash...
#define COL_QWLR_GOLD_HI  QWL_RGB(0xffd65c, 255)   // ...and the bright gold over it
// A match's two sides where no clan kit says otherwise (the web's matchmaking
// red / blue; 0: no side): their light — text, dots, bars — and their swatch,
// a scoreboard's frag box (qwl_mapshot.c's SideLightOf / SideSwatchOf).
#define QWL_HEX_SIDE_NONE   0x8a8a8a
#define QWL_HEX_SIDE1       0xff5a5a
#define QWL_HEX_SIDE2       0x6f6fff
#define QWL_HEX_SWATCH_NONE 0x45454f
#define QWL_HEX_SWATCH1     0x600000
#define QWL_HEX_SWATCH2     0x363692
// The matchmaking flow (match/). Its modals' band (Overwatch's), lighter than
// what's on it, the strip under it a step darker, a card on the band sunk
// into it; a phase you play's band (the vote): a deep cyan.
#define COL_MODAL_BAND      QWL_RGB(0x20222c, 255)
#define COL_MODAL_STRIP     QWL_RGB(0x16171e, 255)
#define COL_MODAL_CARD      QWL_RGB(0x101117, 255)
#define QWL_HEX_PHASE       0x1584c4
// ...a map card's frame (the lobby's, the room's): its band as it is, under
// the pointer, banned by you; a pick / ban button white, grey with none left
#define COL_BEZEL           QWL_RGB(0x3a3f52, 255)
#define COL_BEZEL_HOT       QWL_RGB(0x5c6380, 255)
#define COL_BEZEL_BANNED    QWL_RGB(0x7a2a32, 255)
#define COL_VOTE_BTN        QWL_RGB(0xdcdde3, 255)
#define COL_VOTE_BTN_OFF    QWL_RGB(0x6c6f7b, 255)
// ...the modes' colours (PLAY's tiles; 1on1's: the accent), a mode's art
// still and grey (its plate's slate)
#define QWL_HEX_MODE_AIM    0x2fb8e0
#define QWL_HEX_MODE_2ON2   0x3fbf6a
#define QWL_HEX_MODE_4ON4   0x8a6cf5
#define QWL_HEX_MODE_4ON4X  0xe8a530
#define COL_MODE_IDLE       QWL_RGB(0x50586e, 255)
// ...its light: the blast (VS's, a score's) — its jet, its flash, its flare,
// the ring going out, a spark cooling; a map drawn landing (the reveal) —
// its broad beams' warmth, its thin ones white-hot, an ember cooling
#define COL_BLAST_JET       QWL_RGB(0xffcf80, 255)
#define COL_BLAST_FLASH     QWL_RGB(0xfff1d0, 255)
#define COL_BLAST_FLARE     QWL_RGB(0xffd9a0, 255)
#define COL_BLAST_RING      QWL_RGB(0xffe0b0, 255)
#define COL_BLAST_SPARK     QWL_RGB(0xffc070, 255)
#define COL_DRAWN_WARM      QWL_RGB(0xffb050, 255)
#define COL_DRAWN_HOT       QWL_RGB(0xffe6b0, 255)
#define COL_DRAWN_EMBER     QWL_RGB(0xffa040, 255)
// ...a map's scoreboard: its header bar light, the columns' names dark; the
// pickups as Quake colours them (red armour and pent, yellow armour and ring
// the same)
#define COL_SB_HEAD         QWL_RGB(0xdfe3ea, 255)
#define QWL_HEX_SB_INK      0x2a2d36
#define QWL_HEX_ITEM_RED    0xff5a4a
#define QWL_HEX_ITEM_YELLOW 0xffd24a
#define QWL_HEX_ITEM_GREEN  0x5ed36b
#define QWL_HEX_ITEM_MEGA   0x7cc8ff
#define QWL_HEX_ITEM_QUAD   0x4aa8ff
// ...the pickups' light on PROFILE > STATISTICS' item tiles (red armour and
// pent the same; the mega's white)
#define QWL_HEX_ITEM_GLOW_RED    0xff2e43
#define QWL_HEX_ITEM_GLOW_YELLOW 0xf5c542
#define QWL_HEX_ITEM_GLOW_GREEN  0x34d977
#define QWL_HEX_ITEM_GLOW_QUAD   0x4aa3ff
#define QWL_HEX_ITEM_GLOW_RING   0xe6b44d
// ...the progression's empty feat slot, its bar's groove
#define COL_FEAT_SLOT       QWL_RGB(0x1d1f28, 255)
// art tints
#define COL_SUBDUED       QWL_RGB(0x8c8c8c, 255)  // multiplied over art: its colour toned down, still opaque
#define COL_UNRANKED      QWL_RGB(0x8c8c8c, 255)  // unranked in a mode: its tiles' plain grey
#define COL_IMPACT        QWL_RGB(0xe11d2a, 255)  // a hit landing: the red flash over a figure
#define QWL_RADIUS_SOFT   4.0f   // a card's corner (rows, dropdowns): soft, barely rounded
// a dropdown (UI_Dropdown): a dark box, its list a darker panel, the one
// picked or under the pointer a light pill with dark caps (Overwatch's)
#define HEX_DROP          0x272833
#define HEX_DROP_HOT      0x31323f
#define HEX_DROP_PILL     0xe9e9ef
#define HEX_DROP_INK      0x14151b
#define COL_DROP_MENU     QWL_RGB(0x18191f, 255)
#define COL_DROP_PILL     QWL_RGB(HEX_DROP_PILL, 255)
#define COL_DROP_INK      QWL_RGB(HEX_DROP_INK, 255)
#define COL_NAVBAR        QWL_RGB(QWL_HEX_NAVBAR, 255)
#define COL_HOLE          QWL_RGB(QWL_HEX_HOLE, 255)
// The animated hex frames' light (qwl_frames.c): OVERLOAD's red and the pale
// pink its shards are born in, MOLTEN's gold and its pale gold.
#define QWL_HEX_OVERLOAD      0xd01a28
#define QWL_HEX_OVERLOAD_PALE 0xff9aa2
#define QWL_HEX_MOLTEN        0xffa236
// HOME: a tile's ground under its art, the art dimmed to this till the
// pointer's on it.
#define QWL_HEX_TILE          0x15171d
#define QWL_HEX_TILE_DIM      0x9a9aa2
// A clan's page: its band; the online share's unlit segments; a member's row
// offline, under the pointer; their name's plate, offline; an offline bar.
#define QWL_HEX_CLAN_BAND     0x14151c
#define QWL_HEX_CLAN_SEG      0x3a3d48
#define QWL_HEX_CLAN_ROW_OFF  0x101116
#define QWL_HEX_CLAN_ROW_HOT  0x262a34
#define QWL_HEX_CLAN_PLATE    0x1e2129
#define QWL_HEX_CLAN_PLATE_OFF 0x16181e
#define QWL_HEX_CLAN_BAR_OFF  0x2a2d36
// The MATCH REPORT's table: a column's own colour (its head, a figure that led)
#define QWL_HEX_MR_YA         0xf5c542
#define QWL_HEX_MR_RA         0xff4d4d
#define QWL_HEX_MR_MH         0x6aa8ff
#define QWL_HEX_MR_RLT        0x37d6e6
#define QWL_HEX_MR_RLK        0xe879f9
#define QWL_HEX_MR_RLD        0xa78bfa
#define QWL_HEX_MR_QUAD       0x4aa3ff
#define QWL_HEX_MR_PENT       0xff2e43
#define QWL_HEX_MR_RING       0xe6b44d
// A tournament's own light, picked from its slug (TourHue): ember, frost,
// venom, royal, gold, crimson
#define QWL_HEX_TOUR_EMBER    0xff4a26
#define QWL_HEX_TOUR_FROST    0x3ba9ff
#define QWL_HEX_TOUR_VENOM    0x37d67a
#define QWL_HEX_TOUR_ROYAL    0xa855f7
#define QWL_HEX_TOUR_GOLD     0xf5b21a
#define QWL_HEX_TOUR_CRIMSON  0xe0245e
#define QWL_HEX_MOLTEN_PALE   0xffe0a8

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

// ---------------------------------------------------------------------------
// widgets

typedef enum { BTN_PRIMARY, BTN_MUTED, BTN_DANGER } qwl_button_t;   // DANGER: what cuts someone off (a mute, a kick), deep red

// Rounded gradient plate + glow, centred caps label; registers id. Returns
// true when hovered (for sounds / tooltips).
qbool UI_Button(int id, qwl_rect_t r, qwl_button_t kind, const char *label, float glow);
void  UI_ButtonOff(qwl_rect_t r, const char *label);   // ...one that can't be pressed yet: solid, its label faint, no region

// ---------------------------------------------------------------------------
// components — whole pieces of the web app's UI, drawn from data

// The player identity card (web ProfileCard.svelte): the cover art full-bleed
// (gfx/qwl/covers/<cover>, NULL = the default cover-2), a portrait in a thin
// ring (or the equipped frame, animated) with the online dot, the name under
// it. Made for a 3:4 rect of any size; everything scales with its width.
typedef struct {
	const char *name;
	const char *avatar;     // web avatar id, NULL = default
	const char *cover;      // web cover id, NULL = default
	const char *frame;      // web frame id ("frame-crimson"), NULL = none
	qbool       online;
} qwl_card_t;
void UI_ProfileCard(qwl_rect_t r, const qwl_card_t *c);
// The same card with no player on it (web ProfileCardThumb, nameless): the
// portrait slot where a named card has it, a stand-in figure in it unless
// `avatar` is given, no name. `cover` NULL: a plain plate, for a card selling
// a frame or a portrait (a cover behind it would compete). r: 308:416.
void UI_CardThumb(qwl_rect_t r, const char *cover, const char *frame, const char *avatar);
// A keycap: a little raised key h tall (20: the replay's) with its label, the
// caption after it (NULL: none), its left edge at x, its middle at cy; its
// width, the caption's with it. UI_KeycapWidth: that width, nothing drawn.
float UI_Keycap(float x, float cy, float h, const char *key, const char *caption);
float UI_KeycapWidth(float h, const char *key, const char *caption);

// ---- shared components (qwl_ui_components.c; the hover weights and scaling, qwl_ui.c)
// A picture (aspect w / h) covering r, cropped to it, its corners rounded.
void    UI_PicRounded(qwl_rect_t r, const char *name, float aspect, float radius, float alpha);
void    UI_PicRoundedAt(qwl_rect_t r, qwl_rect_t art, const char *name, float radius, float alpha);   // ...the picture at art, cut to r
void    UI_PicRoundedTintAt(qwl_rect_t r, qwl_rect_t art, const char *name, color_t tint, float radius, float alpha);   // ...and tinted
void    UI_PicSlanted(qwl_rect_t r, const char *name, float aspect, float sl, float sr, float rl, float alpha);   // ...cut on slants (each edge sl / sr further right at the top), left corners rl
float   UI_HoverK(int id);                                   // eased hover weight of a region
float   UI_HoverKQuick(int id);                              // ...instant: 0 or 1 (what grows under the pointer snaps)
void    UI_ScaleBegin(float cx, float cy, float fx, float fy);   // everything drawn till UI_ScaleEnd scaled about (cx, cy): fx across, fy down (text and art by fy)
void    UI_ScaleEnd(void);
qwl_rect_t UI_ToBase(qwl_rect_t r);                          // r as the frame's own canvas has it (under any offset and scale)
void    UI_GrowBegin(int id, qwl_rect_t r);                  // a press-able under the pointer: drawn grown a little about r's centre ...
void    UI_GrowBeginK(qwl_rect_t r, float k);                // ...by a hover weight of its own
void    UI_GrowEnd(void);                                    // ...till here
float   UI_EaseK(int key, qbool on);                      // eased 0..1 toward `on` (a card hot while anything on it is)
void    UI_ChevronButton(int id, qwl_rect_t r, int dir);     // dir -1 left, +1 right
float   UI_Badge(float x, float y, float h, const char *str, color_t fg, const char *rim);
void    UI_Portrait(qwl_rect_t r, const char *avatar, const char *frame);   // the avatar in its frame (none: alone)
void    UI_PlayDisc(float cx, float cy, float r, float k, qbool busy);
color_t UI_QwlrColor(float r);
const char *UI_QwlrTier(float r);
void    UI_QwlrChip(qwl_rect_t chip, float rating, float px);
float   UI_QwlrBadge(float x, float cy, float h, float rating);   // QWLR's emblem and the figure, QWLR under it; returns its width
void    UI_Warm(const char *pic, const char *stream);
void    UI_Preload(const char *name);                         // start loading a picture now (background, behind what's on screen)
void    UI_PreloadModel(const char *path);                    // a live .md3 (UI_Model) read and its textures loading, ahead of its first draw
// Colours pre-darkened for the player's gamma / contrast applied after (0 = off).
void    UI_SetGammaComp(float gamma, float contrast);          // preload: in before it's drawn

// ---- widgets (qwl_widgets.c): tabs, chips, scrolling — one look everywhere

// An indicator easing to the selection (x, w); snaps there the first time.
typedef struct { float x, w; qbool live; } qwl_glide_t;
void  UI_Glide(qwl_glide_t *g, float x, float w, float dt, float speed);
// Nav cells (the top bar's, a page's sub-bar): hover wash, the open one filled and bordered.
void  UI_NavCell(qwl_rect_t cell, int id, qbool on, float k);
void  UI_Flash(int id);   // a press: its nav cell flashes white...
#define UI_FLASH_S 0.45f    // ...going out over this long
float   UI_FlashSince(int id);     // seconds since id was pressed (long ago: 10)
color_t UI_FlashColor(float e);    // the flash's colour e (0..1, eased) into it
float UI_SubNavWidth(float px, float pad, const char *const *labels, const char *const *icons, int n);
void  UI_NavTabs(qwl_rect_t bar, float px, float pad, const char *const *labels, const char *const *icons, int n, int sel, int id0, float in);
void  UI_SubNav(qwl_rect_t bar, float px, float pad, const char *const *labels, const char *const *icons, int n, int sel, int id0, float in);
// Chips at (x, y), `h` tall, the selected one in a gliding accent wash; bit i
// of `inert` dims chip i and leaves it unclickable. Returns the row's width.
float UI_Chips(float x, float y, float h, float px, const char *const *labels, int n, int sel, int id0,
               unsigned inert, qwl_glide_t *g, float dt);
float UI_ChipsWidth(float h, float px, const char *const *labels, int n);   // ...the row's width, ahead (a row laid from its right)
// An OFF | ON switch in sw, the live side lit (no region: the row it sits in has one).
void  UI_OnOff(qwl_rect_t sw, qbool on);
// A square button with an icon on it, in fill (lighter under the pointer), the icon in ink.
void  UI_IconButton(int id, qwl_rect_t r, const char *icon, color_t fill, color_t ink);
// A key's chip (the controls' rows): its name, UNBOUND dim (key -1), or PRESS A KEY lit while it waits for one.
void  UI_KeyChip(qwl_rect_t r, int id, int key, qbool waiting);
// Unbind: a bin, not an X (an X reads as a key among keys), with no box round it.
void  UI_UnbindButton(qwl_rect_t r, int id);
// A slider's track: filled to u (0..1), the knob there, bigger while hot;
// dim fills it muted (a muted speaker's volume).
void  UI_SliderTrack(qwl_rect_t track, float u, qbool hot, qbool dim);

void    UI_Card(qwl_rect_t r, color_t c);                  // a flat card in its own colour, its corners soft
void    UI_Box(qwl_rect_t r, color_t c);                   // ...a box (c: COL_ROW and its kin), edged in COL_BOX_RIM
float   UI_LiveBadge(float x, float y, float h);            // LIVE on the accent, its dot breathing, h tall; its width
float   UI_MvpBadge(float x, float cy, float h);           // the player of the match's gold badge, h tall, from x, on cy; its width...
float   UI_MvpBadgeW(float h);                             // ...its width, to make room for it
void    UI_PlayerSlip(qwl_rect_t r, qbool mvp);            // a player's dark slip in a box; the player of the match's lit gold
void    UI_Tooltip(const char *text);                      // what's under the pointer, named while it is (each frame): shown by it after a moment...
void    UI_TooltipAt(const char *text, qwl_rect_t over);   // ...or shown just over `over` (centred), not by the pointer: a small thing named right where it is
void    UI_DrawTooltip(void);                              // ...over everything (the screen's, last)
void    UI_Dropdown(qwl_rect_t box, int id, const char *const *labels, int n, int sel, qbool open);   // ids id, id + 1 + i, id + 1 + n (outside)
// ...its box in a look of its own (the menu it opens is the same): the dark
// one is UI_Dropdown's; the light one stands off a bright ground (LADDER's).
typedef struct { unsigned box, box_hot, ink; } qwl_drop_look_t;   // hex (QWL_RGB isn't constant)
extern const qwl_drop_look_t ui_drop_light;
void    UI_DropdownLook(qwl_rect_t box, int id, const char *const *labels, int n, int sel, qbool open, const qwl_drop_look_t *look);
// A one-line text field (the ladder's search, a setting's value) on the edit
// box `e`: the text (FIELD_SECRET: as stars), or `placeholder` dim while it's
// empty; while it has the keys (focused) edged in the accent, its caret
// blinking.
struct CEditBox_s;
typedef enum { FIELD_PLAIN, FIELD_SECRET } qwl_field_t;   // what a field shows: what's typed, or stars (a password)
void    UI_TextField(int id, qwl_rect_t r, const struct CEditBox_s *e, const char *placeholder, qbool focused, qwl_field_t kind);
// The next UI_TextField on another plate: nine, a nine-slice's name, kept till
// then (a string literal); a darker one in a card. That one call's only.
void    UI_TextFieldFill(const char *nine);
// The same on no plate: just the text over a line, the line the accent while
// it's focused (a form standing on the ground, the sign-in's).
void    UI_TextLine(int id, qwl_rect_t r, const struct CEditBox_s *e, qbool focused, qwl_field_t kind);
// `c` fading in from the left edge of a box rounded by `radius`, over `len`.
void    UI_WashLeft(qwl_rect_t r, float radius, color_t c, float a, float len);
// A panel at a box's left end, w wide, inside its edge (UI_Box's rim showing round it): the
// box's round corners on its left, square where it meets the rest (an emblem's, a weapon's)
qwl_rect_t UI_PanelLeft(qwl_rect_t box, float w, color_t c);   // returns where it is
void    UI_WashRight(qwl_rect_t r, float radius, color_t c, float a, float len);   // ...from its right edge
void    UI_BarPart(qwl_rect_t bar, float radius, float f0, float f1, color_t c, float a);   // f0..f1 of a rounded bar: round only at its ends
void    UI_Drop(qwl_rect_t r, float spread, float a);         // a soft shadow under a box
void    UI_ProgressSweep(qwl_rect_t bar, float radius);   // indeterminate progress
color_t UI_LivePulse(void);                              // a live dot's colour, breathing
float   UI_PulseK(void);                                 // the accent's pulse (something on now calling for a look): 0..1, twice a second or so...
color_t UI_Pulse(unsigned hex, int lo);                  // ...hex on it, its alpha from lo up to opaque

// A scrolled view: input moves `to` (kept in [0, max]), `pos` eases after it.
typedef struct { float pos, to, max; } qwl_scroll_t;
void  UI_ScrollStep(qwl_scroll_t *s, float dt);     // once a frame, before drawing at -pos
void  UI_ScrollBy(qwl_scroll_t *s, float units);
void  UI_ScrollReset(qwl_scroll_t *s);
// Its scrollbar's thumb in `track` (the bar's x and width, the view's top and
// height): a faint rounded bar as long, of the track, as the view is of all of
// it, where pos has it; nothing when it all fits (max 0).
void  UI_ScrollThumb(qwl_rect_t track, const qwl_scroll_t *s);

// A turntable: a thing on show (a relic, the warrior) dragged left / right to
// turn it, a double-click putting it back facing you. The page draws it at
// `yaw` and keeps `over` where it's drawn.
typedef struct { float yaw; qbool drag; double touched, click_t; qwl_rect_t over; } qwl_turn_t;
struct mouse_state_s;
void  UI_TurnReset(qwl_turn_t *t);                                   // facing you, not dragged
void  UI_TurnMouse(qwl_turn_t *t, const struct mouse_state_s *ms);   // a press on it, a drag, a double-click
qbool UI_TurnIdle(const qwl_turn_t *t);                              // let go of a while (the page's own idle motion: easing back, turning by itself)

#endif

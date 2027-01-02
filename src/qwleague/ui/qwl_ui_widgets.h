/*
QWLeague UI framework: the widgets' and components' part of qwl_ui.h
(buttons, the shared components: qwl_ui_components.c; tabs, chips,
scrolling, turning a model: qwl_widgets.c). Included at qwl_ui.h's end,
after the primitives and text it draws with: include that, not this.
*/
#ifndef QWL_UI_WIDGETS_H
#define QWL_UI_WIDGETS_H

#ifndef QWL_UI_H
#error "qwl_ui_widgets.h is a part of qwl_ui.h: include that"
#endif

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
// ...cut on slants (each edge sl / sr further right at the top), left corners rl
void    UI_PicSlanted(qwl_rect_t r, const char *name, float aspect, float sl, float sr, float rl, float alpha);
float   UI_HoverK(int id);                                   // eased hover weight of a region
float   UI_HoverKQuick(int id);                              // ...instant: 0 or 1 (what grows under the pointer snaps)
// Everything drawn till UI_ScaleEnd scaled about (cx, cy): fx across, fy down (text and art by fy).
void    UI_ScaleBegin(float cx, float cy, float fx, float fy);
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
float   UI_QwlrIcon(float x, float cy, qwl_text_t t, float rating);   // QWLR's emblem by text t (unrated: grey); returns width + gap
float   UI_QwlrIconW(qwl_text_t t);                                  // ...that width, to place it before drawing
void    UI_Warm(const char *pic, const char *stream);
void    UI_Preload(const char *name);                         // start loading a picture now (background, behind what's on screen)
// A live .md3 (UI_Model) read and its textures loading, ahead of its first draw.
void    UI_PreloadModel(const char *path);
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
// The next UI_NavTabs call's counts, one a tab (0: none): each in a bubble
// after its label (the tab wider for it). Held only for that call (a
// UI_SubNav drawn first drops them), so counts may live on the stack.
void  UI_NavTabsBadges(const int *counts);
void  UI_NavTabs(qwl_rect_t bar, float px, float pad, const char *const *labels, const char *const *icons, int n, int sel,
                 int id0, float in);
void  UI_SubNav(qwl_rect_t bar, float px, float pad, const char *const *labels, const char *const *icons, int n, int sel,
                int id0, float in);
// Chips at (x, y), `h` tall, the selected one in a gliding accent wash; bit i
// of `inert` dims chip i and leaves it unclickable. Returns the row's width.
float UI_Chips(float x, float y, float h, float px, const char *const *labels, int n, int sel, int id0,
               unsigned inert, qwl_glide_t *g, float dt);
float UI_ChipsWidth(float h, float px, const char *const *labels, int n);   // ...the row's width, ahead (a row laid from its right)
// The same choice as boxes standing in the page, from (x, y), h tall: the one
// picked filled in the accent (soft: shaded in it, its edge lit: a choice
// beside another row of them). Regions id0 + i. Returns the row's width.
typedef struct { const char *const *labels; int n, sel, id0; qbool soft; } qwl_pickrow_t;
float UI_PickRow(float x, float y, float h, const qwl_pickrow_t *p);
float UI_PickRowWidth(float h, const qwl_pickrow_t *p);   // ...the row's width, ahead
// A row's cell — the part `cell` of its box, at its right end — as a button
// filling `b` of it (all of it, or a share): shaded in `fill` (by `rest`, 0..1,
// all of it under the pointer), its icon (NULL: none) and label `px` big in
// `ink`, white once lit, a kicker over them (NULL: none).
typedef struct { color_t fill, ink; float rest, px; const char *icon, *kicker, *label; } qwl_cellbtn_t;
void  UI_CellButton(int id, qwl_rect_t b, qwl_rect_t cell, const qwl_cellbtn_t *L);
void  UI_CellShade(qwl_rect_t b, qwl_rect_t cell, color_t c, float a);   // ...its shade alone: c, a strong, its round corners the box's
// An OFF | ON switch in sw, the live side lit (no region: the row it sits in has one).
void  UI_OnOff(qwl_rect_t sw, qbool on);
// A checkbox in box (square): ticked on the accent, else empty and edged (no region: the row it sits in has one).
void  UI_Check(qwl_rect_t box, qbool on);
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
// What's under the pointer, named while it is (each frame): shown by it after a moment...
void    UI_Tooltip(const char *text);
// ...or shown just over `over` (centred), not by the pointer: a small thing named right where it is.
void    UI_TooltipAt(const char *text, qwl_rect_t over);
void    UI_DrawTooltip(void);                              // ...over everything (the screen's, last)
// Its ids: id, id + 1 + i, id + 1 + n (outside).
void    UI_Dropdown(qwl_rect_t box, int id, const char *const *labels, int n, int sel, qbool open);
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
void    UI_TextFieldPx(float px);   // ...and its text this big (the placeholder's too), held only for the next field (a UI_TextLine's too)
// The same on no plate: just the text over a line, the line the accent while
// it's focused (a form standing on the ground, the sign-in's).
void    UI_TextLine(int id, qwl_rect_t r, const struct CEditBox_s *e, qbool focused, qwl_field_t kind);
// `c` fading in from the left edge of a box rounded by `radius`, over `len`.
void    UI_WashLeft(qwl_rect_t r, float radius, color_t c, float a, float len);
// A panel at a box's left end, w wide, inside its edge (UI_Box's rim showing round it): the
// box's round corners on its left, square where it meets the rest (an emblem's, a weapon's)
qwl_rect_t UI_PanelLeft(qwl_rect_t box, float w, color_t c);   // returns where it is
void    UI_WashRight(qwl_rect_t r, float radius, color_t c, float a, float len);   // ...from its right edge
// f0..f1 of a rounded bar: round only at its ends.
void    UI_BarPart(qwl_rect_t bar, float radius, float f0, float f1, color_t c, float a);
void    UI_Drop(qwl_rect_t r, float spread, float a);         // a soft shadow under a box
void    UI_ProgressSweep(qwl_rect_t bar, float radius);   // indeterminate progress
color_t UI_LivePulse(void);                              // a live dot's colour, breathing
// The accent's pulse (something on now calling for a look): 0..1, twice a second or so...
float   UI_PulseK(void);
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
// Let go of a while (the page's own idle motion: easing back, turning by itself).
qbool UI_TurnIdle(const qwl_turn_t *t);

#endif

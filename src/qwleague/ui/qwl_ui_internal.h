/*
The QWLeague UI framework's insides, shared by its files and no one else
(the public interface is qwl_ui.h):

  qwl_ui.c             the canvas (frame, scale, units), hit regions, rects,
                       easing and hover weights, scaling what's drawn
  qwl_ui_draw.c        pictures, nine-slices, plates, fills, glows, sprites,
                       streams, 3D models, clipping, colour compensation
  qwl_ui_text.c        text
  qwl_ui_components.c  the components every page draws alike
  qwl_ui_idle.c        a standing character's idle pose (breathing, looking round)
  qwl_widgets.c        the interactive widgets (tabs, chips, dropdowns, scroll)
  qwl_fx.c             particle effects (qwl_fx.h)
*/
#ifndef QWL_UI_INTERNAL_H
#define QWL_UI_INTERNAL_H

// canvas units -> screen pixels, under the current scale (UI_ScaleBegin)
#define SX(v) (((v) + qwl_ui.ox) * qwl_ui.s * qwl_ui.xs)
#define SW(v) ((v) * qwl_ui.s * qwl_ui.xs)   // a width, on the screen
#define SY(v) (((v) + qwl_ui.oy) * qwl_ui.s)

// Software clipping (UI_ClipBegin / UI_ClipEnd), in screen pixels: every image,
// fill and glyph is trimmed before it's queued (qwl_ui_draw.c).
extern qbool qwlui_clip_on;
extern float qwlui_clip_x0, qwlui_clip_y0, qwlui_clip_x1, qwlui_clip_y1;
void  QWLUI_ClipReset(void);   // a new frame: no clip (one left open last frame ends with it)

// A colour as it must be drawn so it shows as meant under the player's gamma /
// contrast (qwl_ui_draw.c).
color_t QWLUI_Comp(color_t c);

// A picture through a run of strips, each its own clip (qwl_ui_draw.c): found
// and placed once, then each strip cut as UI_ClipBegin would cut it — a shape
// a clip can't cut square (UI_PicRounded, UI_PicSlanted). Begin false: culled
// or not in yet (nothing to draw); tint NULL: as it is.
qbool QWLUI_StripsBegin(qwl_rect_t art, const char *name, const color_t *tint);
void  QWLUI_Strip(qwl_rect_t r, float alpha);
void  QWLUI_StripsEnd(void);

// The picture cache (qwl_ui_draw.c), run by the frame (qwl_ui.c).
void QWLUI_PumpPics(void);       // pictures decoded in the background, uploaded
void QWLUI_EvictIdlePics(void);  // pictures not drawn lately, dropped (big ones; the rest past a budget)
void QWLUI_ForgetPics(void);     // every picture dropped (after a vid_restart)

#endif

/*
QWLeague screen — SET UP MY QUAKE's private header: what its files share.
qwl_page_setup.c is the page; qwl_page_setup_glyphs.c the glyph picker.
*/
#ifndef QWL_PAGE_SETUP_H
#define QWL_PAGE_SETUP_H

#include "qwl_menu.h"

// The glyph picker: a name or team tag built from the player's own charset
// (the website's QuakeCharPicker, its rules too), over the page. A name is
// the account's in-game name (saved to it, QWL_API_SetNick, and to `name`); a
// tag is the `team` setting (the page's, put back when the wizard's left).
typedef enum { GLYPHS_NAME, GLYPHS_TEAM } glyphs_kind_t;
#define QWL_HITS_GLYPHS (QWL_HITS_SETUP + 800)   // its regions' ids, from here (the page's own and its steps' are under it)

void  Glyphs_Open(glyphs_kind_t kind, const char *bytes);   // to edit `bytes` (raw, as the setting holds them)
qbool Glyphs_IsOpen(void);
void  Glyphs_Leave(void);                 // the wizard left: closed (unless a name's save is on the way: its answer lands when it's back)
void  Glyphs_Draw(float dt);                // the page's overlay: over the bars
qbool Glyphs_Click(int id);                 // while open: every click is its (true)
qbool Glyphs_Key(int key, wchar unichar);   // ...and every key
void  Glyphs_Persist(qwl_persist_t *p);

// The CONTROLS step (qwl_page_setup_controls.c): movement and mouse, shooting,
// team messages, all of it binds made as they're picked.
#define QWL_HITS_CONTROLS (QWL_HITS_SETUP + 300)   // its regions' ids, from here
void  Controls_Snapshot(void);   // every bind as it is now, to put back...
void  Controls_Restore(void);    // ...put back (leaving without saving)
void  Controls_Forget(void);     // ...or let go (saved)
void  Controls_Blur(void);       // the step left (another step, out): a field typed in stands, a wait for a key lets go
void  Controls_Draw(qwl_rect_t r, float dt);
qbool Controls_Click(int id);    // true: its (a click elsewhere returns false, and lets go of a wait)
qbool Controls_Key(int key, wchar unichar);   // true: taken (a key being bound, a field typed into)
qbool Controls_Mouse(const mouse_state_t *ms);   // true: taken (a mouse button being bound, the slider)
void  Controls_Persist(qwl_persist_t *p);

// The HOW IT LOOKS step (qwl_page_setup_looks.c): field of view, the weapon
// model, the crosshair, over a preview; settings made as they're picked.
#define QWL_HITS_LOOKS (QWL_HITS_SETUP + 500)   // its regions' ids, from here (300 of them)
void  Looks_Enter(void);         // the wizard opened: what's set, read
void  Looks_Blur(void);          // the step left: a field typed in stands
void  Looks_Draw(qwl_rect_t r, float dt);
qbool Looks_Click(int id);       // true: its (a click elsewhere returns false)
qbool Looks_Key(int key, wchar unichar);        // true: taken (a field typed into)
qbool Looks_Mouse(const mouse_state_t *ms);     // true: taken (a slider, the colour)
void  Looks_Persist(qwl_persist_t *p);

// A colour picker (a saturation / value square in the hue, the hue bar under
// it) drawn for hsv; the regions are the caller's. HSV (0-1) to and from RGB.
void  Setup_DrawPicker(qwl_rect_t sq, qwl_rect_t hue, const float *hsv);
void  Setup_HSVToRGB(const float *hsv, byte *rgb);
void  Setup_RGBToHSV(const byte *rgb, float *hsv);

// Setting `cvar` kept as it is now when the wizard's left without saving (the
// name, once the account has it: the account's change isn't the wizard's to undo).
void  Setup_Keep(const char *cvar);

// Raw charset bytes from a string the API gives them as (each a code point
// 0-255, UTF-8): a clan's tag.
void  Glyphs_FromUTF8(const char *utf8, char *dst, size_t n);

#endif

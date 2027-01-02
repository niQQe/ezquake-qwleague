/*
QWLeague screen — SET UP YOUR QUAKE's private header: what its files share.
qwl_page_setup.c is the page (its CONFIGS tab, saving, the prompts);
qwl_page_setup_player.c its PLAYER tab; qwl_page_setup_controls.c and
qwl_page_setup_shoot.c CONTROLS; qwl_page_setup_looks.c VIEW, WORLD and
EFFECTS; qwl_page_setup_servers.c MATCHMAKING; qwl_page_setup_glyphs.c the
glyph picker.
*/
#ifndef QWL_PAGE_SETUP_H
#define QWL_PAGE_SETUP_H

#include "qwl_menu.h"

// The page's own (qwl_page_setup.c): a setting's value ("" none), and one
// set (unchanged: nothing done; cut to 127 bytes); whether the pointer is in
// r (an empty r: never). Main thread.
const char *Setup_Get(const char *name);
void        Setup_Set(const char *name, const char *value);
qbool       Setup_In(qwl_rect_t r);

// The PLAYER tab (qwl_page_setup_player.c): YOU, TEAMMATES and ENEMIES, each
// the game's own player on a stage. Its click ids from QWL_HITS_PLAYER (the
// page's own under it).
#define QWL_HITS_PLAYER (QWL_HITS_SETUP + 150)
void  Player_Enter(void);        // the page opened: each card on what's set, the players facing you
void  Player_Prefetch(void);     // its player's model, ahead
void  Player_Draw(qwl_rect_t r, float dt);
void  Player_Unpoint(void);      // each frame, before the tab up's drawn: where its dragged parts were, forgotten
void  Player_Mouse(const mouse_state_t *ms);   // a player turned, a tint picked, as the pointer goes
void  Player_Release(void);      // something over the page: nothing of it held under the pointer
qbool Player_Click(int id);      // true: its
qbool Player_Key(int key, wchar unichar);   // true: taken (the wheel over a card's skins)
void  Player_Persist(qwl_persist_t *p);

// The glyph picker: a name or team tag built from the player's own charset
// (the website's QuakeCharPicker, its rules too), over the page: into the
// `name` or `team` setting (servers outside QWLeague: its matches set both),
// or your league name, saved to your account (QWLeague's servers).
typedef enum { GLYPHS_NAME, GLYPHS_TEAM, GLYPHS_LEAGUE } glyphs_kind_t;
#define QWL_HITS_GLYPHS (QWL_HITS_SETUP + 900)   // its regions' ids, from here (the page's own and its steps' are under it)

void  Glyphs_Open(glyphs_kind_t kind, const char *bytes);   // to edit `bytes` (raw, as the setting holds them)
qbool Glyphs_IsOpen(void);
void  Glyphs_Leave(void);                 // the page left: closed
void  Glyphs_Draw(float dt);                // the page's overlay: over the bars
qbool Glyphs_Click(int id);                 // while open: every click is its (true)
qbool Glyphs_Key(int key, wchar unichar);   // ...and every key
void  Glyphs_Persist(qwl_persist_t *p);

// The CONTROLS tab (qwl_page_setup_controls.c): movement and mouse, shooting,
// team messages, all of it binds made as they're picked.
#define QWL_HITS_CONTROLS (QWL_HITS_SETUP + 400)   // its regions' ids, from here (200 of them)
void  Controls_Snapshot(void);   // every bind as it is now: as the config has them...
int   Controls_Changes(void);    // ...how many binds and aliases differ from it now
void  Controls_Blur(void);       // the tab left (another tab, out): a field typed in stands, a wait for a key lets go
void  Controls_Draw(qwl_rect_t r, float dt);
const char *Controls_TabLabel(int i);   // its own tabs, on the sub-bar: tab i's label (NULL past them)...
int   Controls_TabNow(void);     // ...the one open...
void  Controls_Tab(int i);       // ...picked (sounded)
qbool Controls_Click(int id);    // true: its (a click elsewhere returns false, and lets go of a wait)
qbool Controls_Key(int key, wchar unichar);   // true: taken (a key being bound, a field typed into)
qbool Controls_Mouse(const mouse_state_t *ms);   // true: taken (a mouse button being bound, the slider)
void  Controls_Persist(qwl_persist_t *p);

// The VIEW, WORLD and EFFECTS tabs (qwl_page_setup_looks.c): over a live
// preview; settings made as they're picked.
#define QWL_HITS_LOOKS (QWL_HITS_SETUP + 600)   // its regions' ids, from here (300 of them)
void  Looks_Enter(void);         // the page opened: what's set, read
void  Looks_Blur(void);          // the tab left: a field typed in stands
void  Looks_Draw(qwl_rect_t r, int t, float dt);   // t: 0 VIEW, 1 WORLD, 2 EFFECTS
qbool Looks_Click(int id);       // true: its (a click elsewhere returns false)
qbool Looks_Key(int key, wchar unichar);        // true: taken (a field typed into)
qbool Looks_Mouse(const mouse_state_t *ms);     // true: taken (a slider, the colour)
void  Looks_Persist(qwl_persist_t *p);

// The MATCHMAKING tab (qwl_page_setup_servers.c): a form, started over
// by MatchSet_Enter; its click and key, true when used. Its click ids from
// QWL_HITS_MATCHSET. Main thread.
void  MatchSet_Enter(void);
void  MatchSet_Draw(qwl_rect_t page, float dt);
qbool MatchSet_Click(int id);
qbool MatchSet_Key(int key);
void  MatchSet_Mouse(const mouse_state_t *ms);
void  MatchSet_Persist(qwl_persist_t *p);

// A colour picker (a saturation / value square in the hue, the hue bar under
// it) drawn for hsv, the regions the caller's (qwl_page_setup_player.c);
// HSV (0-1) to and from RGB (qwl_page_setup.c).
void  Setup_DrawPicker(qwl_rect_t sq, qwl_rect_t hue, const float *hsv);
void  Setup_HSVToRGB(const float *hsv, byte *rgb);
void  Setup_RGBToHSV(const byte *rgb, float *hsv);
// A colour cvar's "R G B" into rgb: as many parts as it holds (a part that
// isn't a number ends it), each bounded 0..255; how many. Those it doesn't
// hold are left as they were. Main thread.
int   Setup_ParseRGB(const char *s, byte *rgb);

#endif

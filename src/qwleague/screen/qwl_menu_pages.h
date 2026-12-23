/*
QWLeague screen internals: the part of qwl_menu.h with what a page offers
the rest of the screen (sign-in, home's news, profile, ladder, clips, a match
report, tournaments, the replay, settings, the voice HUD...). Included at
qwl_menu.h's end: include that, not this.
*/
#ifndef QWL_MENU_PAGES_H
#define QWL_MENU_PAGES_H

#ifndef QWL_MENU_H
#error "qwl_menu_pages.h is a part of qwl_menu.h: include that"
#endif

// ---- profile (qwl_page_profile.c)
float TabIn(int i, float step, float dur);
void Profile_Open(const char *name);

// ---- ladder (qwl_page_ladder.c)
void Ladder_Open(int mode);   // LADDER, on mode `mode` (an index into qwl_modes, a ranked one: below MATCH_BASES; else wrapped)

// ---- clips (qwl_page_clips.c): the card (profile CLIPS tab, the Clips page).
// A clip is a cut of a match demo. Pressing one plays it
// here, in the engine (qwl_clip.c): the demo is fetched, the replay jumps to
// the cut and watches through the POV player's eyes, and the screen comes back
// at its end.
float Draw_ClipsTab(float x0, float y0, float w, const char *who, float dt);
// The cards' own regions (a card's play, its names, its reactions, the
// picker, your own's RENAME and its dialog), routed by the pages that draw
// them: a click, true taken; under the pointer (what it opens, fetched); a
// key (the dialog has them all while it's up; ESC closes the picker), true
// taken.
qbool ClipCards_Click(int id);
void  ClipCards_Hover(int id);
qbool ClipCards_Key(int key, wchar unichar);
// ...the rename dialog, over the page (its last; and the renames' refusals toasted).
void  ClipCards_Dialog(void);

// ---- match report (qwl_page_match.c)
void MatchReport_Open(int id);

// ---- tournaments (qwl_page_tourn.c)
// a tournament's tabs, in order
enum { TOUR_TAB_INFO, TOUR_TAB_STANDINGS, TOUR_TAB_FIXTURES, TOUR_TAB_PLAYOFFS, TOUR_TAB_STATS, TOUR_TAB_TEAMS };
void Tournament_Open(const char *slug, int tab);   // TOURNAMENTS, on one of them

// ---- settings (qwl_page_settings.c): ezQuake's own option pages
// (menu_options.c), read live and drawn our way
extern cvar_t menu_advanced;   // menu_options.c: show the advanced rows
// ...its SET UP YOUR QUAKE, QWLeague style (qwl_page_setup.c)
void Setup_Open(void);

// ---- import (qwl_page_import.c): an old ezQuake brought in
void Import_Open(int from);   // IMPORT, back to page `from` (a qwl_tab_t) after
void Import_FirstRun(void);   // signed in, and never offered it yet: IMPORT, once (HOME's draw, each frame)
// ...its DEV tab, the VFX Lab (qwl_page_settings_vfxlab.c)
void  VfxLab_Enter(void);
void  VfxLab_Draw(qwl_rect_t page, float dt);
qbool VfxLab_Click(int id);
qbool VfxLab_Key(int key);
void  VfxLab_Persist(qwl_persist_t *p);
// ...its VOICE tab, and the DEV tab's Voice Lab (qwl_page_settings_voicelab.c;
// the two share their clicks, keys and drags)
void  VoiceSettings_Draw(qwl_rect_t page);
void  VoiceLab_Enter(void);
void  VoiceLab_Draw(qwl_rect_t page, float dt);
qbool VoiceLab_Click(int id);
qbool VoiceLab_Key(int key);
void  VoiceLab_Mouse(const mouse_state_t *ms);
// ...its MATCHMAKING tab (qwl_page_settings_servers.c): a form, started over
// by MatchSet_Enter; its click and key, true when used. Main thread.
void  MatchSet_Enter(void);
void  MatchSet_Draw(qwl_rect_t page, float dt);
qbool MatchSet_Click(int id);
qbool MatchSet_Key(int key);
void  MatchSet_Mouse(const mouse_state_t *ms);
void  MatchSet_Persist(qwl_persist_t *p);
#define SETTINGS_AT_MATCHMAKING "matchmaking"   // Page_Open(TAB_SETTINGS, this): SETTINGS, straight to it

#endif

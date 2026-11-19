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

// ---- signin (qwl_page_signin.c): the card shown while signed out
void  Signin_Init(void);   // its fields, empty
qbool Login_Key(int key, wchar unichar);
void  Draw_SignInScreen(void);
qbool Signin_Click(int id);
qbool Signin_Mocked(void);                 // qwl_mock signin is up: the sign-in shown, signed in or not
qbool Signin_Command(const char *name);    // qwl_mock signin [intro|error|browser|busy|reconnect]
void  Signin_Persist(qwl_persist_t *p);

// ---- home's news (qwl_page_home_news.c)
void  Draw_NewsCard(float x, float y, float w, float e);   // the newest update under the season's copy, e of it in
void  Draw_NewsReader(float dt);                           // the patch notes over any page, while they're up
qbool News_Click(int id);
qbool News_Key(int key);                                   // the notes up: theirs (ESC, the scroll keys)
qbool News_Command(const char *name);                      // qwl_news [0|1]
void  News_Toggle(void);                                   // the top bar's PATCH NOTES: the notes up over the page (up: down)...
qbool News_IsOpen(void);                                   // ...whether they're up...
int   News_Unread(void);                                   // ...how many updates you haven't read
void  News_Persist(qwl_persist_t *p);

// ---- profile (qwl_page_profile.c; CUSTOMIZATION's, qwl_page_profile_custom.c)
const char *Customization_HeroWear(void);   // the parts your hero wears, comma separated (picked in CUSTOMIZATION)
float TabIn(int i, float step, float dur);
void Profile_Open(const char *name);

// ---- ladder (qwl_page_ladder.c)
void Ladder_Open(int mode);   // LADDER, on mode `mode` (an index into qwl_modes)

// ---- clips (qwl_page_clips.c): the card (profile CLIPS tab, the Clips page),
// the replay hand-off. A clip is a cut of a match demo. Pressing one plays it
// here, in the engine (qwl_clip.c): the demo is fetched, the replay jumps to
// the cut and watches through the POV player's eyes, and the screen comes back
// at its end.
const char *ClipModeLabel(const char *id);
float Draw_ClipsTab(float x0, float y0, float w, const char *who, float dt);
void Draw_ClipModal(float dt);

// ---- match report (qwl_page_match.c)
void MatchReport_Open(int id);

// ---- tournaments (qwl_page_tourn.c)
enum { TOUR_TAB_INFO, TOUR_TAB_STANDINGS, TOUR_TAB_FIXTURES, TOUR_TAB_PLAYOFFS, TOUR_TAB_TEAMS };   // a tournament's tabs, in order
void Tournament_Open(const char *slug, int tab);   // TOURNAMENTS, on one of them

// ---- replay (qwl_page_replay.c)
extern float rp_vis;
qbool Replay_Key(int key, wchar unichar);
void Draw_Replay(float dt);

// ---- settings (qwl_page_settings.c): ezQuake's own option pages
// (menu_options.c), read live and drawn our way
extern cvar_t menu_advanced;   // menu_options.c: show the advanced rows
void Settings_Open(void);
void Settings_Close(void);
// ...its SET UP YOUR QUAKE, QWLeague style (qwl_page_setup.c)
void Setup_Open(void);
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
// Over the game (qwl_voice_hud.c): whether it draws (voice on, qwl_voice_hud),
// and that, inside the caller's UI frame.
qbool VoiceHud_Up(void);
void  VoiceHud_Draw(void);

#endif

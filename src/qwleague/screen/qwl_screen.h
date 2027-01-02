/*
The QWLeague screen's interface to the engine: a full-screen menu state
(m_qwleague) that replaces the stock main menu while qwl_startui is set
(menu.c), draws over the game while a clip replays (cl_screen.c), and takes
the keys and mouse while it's up. Its pages and their state live behind this,
in qwl_screen.c (QWLEAGUE.md, "Screen architecture").
*/

#ifndef QWL_SCREEN_H
#define QWL_SCREEN_H

#include "keys.h"
#include "qwl_host.h"

void Menu_QWLeague_Init(void);
void Menu_QWLeague_Enter(void);
void Menu_QWLeague_Draw(void);
// Every client frame, the screen up or not: what must not wait for it to be
// drawn (matchmaking: the queue's heartbeat, a match found popping it up).
void Menu_QWLeague_Frame(void);
// Over the game, the screen down, while in voice: who's talking (qwl_voice_hud.c).
void Menu_QWLeague_DrawOverlay(void);
void Menu_QWLeague_Key(int key, wchar unichar);
// The pointer or a button of it. A press is the screen's (true: no bind runs);
// a release goes on to the engine (false), or a +attack held since before the
// screen came up would never end: the board between maps comes up mid-fire.
qbool Menu_QWLeague_Mouse_Event(const mouse_state_t *ms);
// Live reload (qwl_hot.c): save (true) / restore the screen's state; returns bytes.
size_t Menu_QWLeague_Persist(void *buf, size_t cap, qbool save);
// ...and, just before a copy of it is unloaded, what it holds let go (its
// pictures' textures and names; the sign-in's fields wiped).
void Menu_QWLeague_Unload(void);

#endif // QWL_SCREEN_H

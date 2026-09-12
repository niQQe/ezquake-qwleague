/*
QWLeague start screen — the client-side face of the platform.

A full-screen menu state (m_qwleague) that replaces the stock main menu when
qwl_startui is set. Everything drawn here is MOCK DATA for now: the layout,
navigation and queue flow are real, the numbers are not wired to the brain.
*/

#ifndef EZQUAKE_MENU_QWLEAGUE_HEADER
#define EZQUAKE_MENU_QWLEAGUE_HEADER

#include "keys.h"

extern cvar_t qwl_startui;

void Menu_QWLeague_Init(void);
void Menu_QWLeague_Enter(void);
void Menu_QWLeague_Draw(void);
void Menu_QWLeague_Key(int key, wchar unichar);
qbool Menu_QWLeague_Mouse_Event(const mouse_state_t *ms);

#endif // EZQUAKE_MENU_QWLEAGUE_HEADER

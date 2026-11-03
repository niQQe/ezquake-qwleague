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
#define QWL_HITS_GLYPHS (QWL_HITS_SETUP + 600)   // its regions' ids, from here (the page's own are under it)

void  Glyphs_Open(glyphs_kind_t kind, const char *bytes);   // to edit `bytes` (raw, as the setting holds them)
qbool Glyphs_IsOpen(void);
void  Glyphs_Draw(float dt);                // the page's overlay: over the bars
qbool Glyphs_Click(int id);                 // while open: every click is its (true)
qbool Glyphs_Key(int key, wchar unichar);   // ...and every key
void  Glyphs_Persist(qwl_persist_t *p);

// Setting `cvar` kept as it is now when the wizard's left without saving (the
// name, once the account has it: the account's change isn't the wizard's to undo).
void  Setup_Keep(const char *cvar);

// Raw charset bytes from a string the API gives them as (each a code point
// 0-255, UTF-8): a clan's tag.
void  Glyphs_FromUTF8(const char *utf8, char *dst, size_t n);

#endif

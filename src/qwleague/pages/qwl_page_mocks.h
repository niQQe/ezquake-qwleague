/*
The pages' examples (dev), shared by the pages that show them and no one
else: qwl_page_mocks.c makes them, each page puts them in behind its own
switch — ACTIVE GAMES (qwl_mock_live), RECENT GAMES (qwl_mock_feed),
SCHEDULED GAMES (qwl_mock_schedule).
*/
#ifndef QWL_PAGE_MOCKS_H
#define QWL_PAGE_MOCKS_H

#include "qwl_menu.h"

// Each fills the head of out (cap long) and returns how many it made (0: no
// room for them all).
int Mock_Live(qwl_live_t *out, int cap);          // games on now, their frags drifting
int Mock_Feed(qwl_feed_item_t *out, int cap);     // a match of every format
int Mock_Upcoming(qwl_up_t *out, int cap);        // every kind and state, timed from now

#endif

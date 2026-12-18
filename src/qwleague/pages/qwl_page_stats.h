/*
QWLeague screen — the statistics panel (qwl_page_stats.c): a board's players
by their averages, the website's statistics view. LADDER's STATISTICS and a
tournament's share it: the page says whose (qwl_stats_of_t) and where, the
panel keeps its category, its sort and its page.
*/
#ifndef QWL_PAGE_STATS_H
#define QWL_PAGE_STATS_H

#include "qwl_menu.h"

// The categories (GENERAL, WEAPON CONTROL, ITEM CONTROL) as a row of boxes h
// tall from (x, y), soft beside another such row; its width.
float StatsPanel_Categories(float x, float y, float h, qbool soft);
float StatsPanel_CategoriesWidth(float h);
// The leaders and the table, w wide from (x, y) down; where it ends. `of`
// another board than last time: from its first page, arriving afresh.
float StatsPanel_Draw(float x, float y, float w, const qwl_stats_of_t *of);
// How many are on the board last drawn, and the maps it takes (false: not in yet).
qbool StatsPanel_Size(int *total, int *min_maps);
void  StatsPanel_Restart(void);       // arriving afresh, where it was (its page opened, its tab picked)
// A click on one of its own: 0 not its, 1 taken, 2 and what it shows changed
// from the top (another page, sort or category: the page scrolls back up).
enum { STATS_NOT_MINE, STATS_TAKEN, STATS_TURNED };
int   StatsPanel_Click(int id);
void  StatsPanel_Hover(int id);       // under the pointer: a player's profile, ahead
void  StatsPanel_Persist(qwl_persist_t *p);

#endif

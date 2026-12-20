/*
QWLeague screen — RECENT GAMES: every reported match, newest first, day by
day, a row a match across the whole width of the screen, in columns that
line up row to row (after Overwatch's match history): the mode and what it
came to (the series score, big, in its sides' colours); a screenshot a game
— the map, its score, a bar in its winner's colour — the ones a series
never needed there too, faint (the map the vote drew), NOT PLAYED; the
players by their QWL rating for it, the best first, the player of the match
in gold, the rest of the width theirs (the row opens the report).
Tournament fixtures wear gold: their event's bar across the top (as the web's
cards: the event, its division and stage, the final's filled, the two clans
named face to face).
Filtered by game type (SOLO, QUICK PLAY, TOURNAMENTS; the retired team
ladder's games only under all; each row says its own in its colour), by mode
(a format: 2on2 takes in the team ladder's, the type says which) and by
region, a page at a time. qwl_mock_feed puts examples on top (dev): a duel, a
sweep, a decider, an Aim duel, a final.
*/

#include "qwl_menu.h"
#include "qwl_match.h"
#include "qwl_page_mocks.h"

#define RC_NAMES 160   // pressable player names on screen
#define RC_REGIONS (QWL_CONTINENTS + 1)   // the regions' filter: all, then each continent, a dropdown
#define RC_DROP_W   220      // ...its box, the ladder's filters' size (LF_REGION_W x LF_H: its text scales with it)...
#define RC_DROP_H   40
#define RC_DROP_GAP 12       // ...the types' this far left of it
#define RC_MODES (MATCH_BASES + 1)   // the modes' filter (the sub-bar): all, then each format (PLAY's tiles)
// The types' filter, a dropdown beside the regions': all, then the types still
// played (the team ladder is retired: its old games show under all only).
static const qwl_gtype_t rc_types[] = { QWL_GT_SOLO, QWL_GT_QP, QWL_GT_TOURNEY };
#define RC_TYPES (1 + (int)(sizeof(rc_types) / sizeof(rc_types[0])))

enum {
	HIT_RC_CARD0 = QWL_HITS_RECENT, HIT_RC_CARD_LAST = HIT_RC_CARD0 + QWL_FEED_MAX - 1,
	HIT_RC_NAME0, HIT_RC_NAME_LAST = HIT_RC_NAME0 + RC_NAMES - 1,
	HIT_RC_REGION, HIT_RC_REGION_LAST = HIT_RC_REGION + RC_REGIONS + 1,   // the regions' dropdown (box, each, outside)
	HIT_RC_TYPE, HIT_RC_TYPE_LAST = HIT_RC_TYPE + RC_TYPES + 1,           // the types' (the same)
	HIT_RC_PREV, HIT_RC_NEXT,
	HIT_RC_EMPTY,  // nothing here: its way out (unfiltered, a match; filtered, every match)
	HIT_RC_BACK0, HIT_RC_BACK_LAST = HIT_RC_BACK0 + QWL_FEED_MAX - 1,   // a row's maps slid back (its reel's arrows)...
	HIT_RC_ON0, HIT_RC_ON_LAST = HIT_RC_ON0 + QWL_FEED_MAX - 1          // ...and on
};
typedef char rc_hits_fit[(int)HIT_RC_ON_LAST < (int)QWL_HITS_ACTIVE ? 1 : -1];   // its ids stay under the next range's

static int          rc_mode, rc_region, rc_offset;   // rc_mode: 0 all, else qwl_modes[rc_mode - 1]; rc_region: 0 all, else qwl_continents[rc_region - 1]
static int          rc_type;                     // 0 all, else rc_types[rc_type - 1]
TRANSIENT static double       rc_t0 = -10;                 // the feed's entrance clock: page enter, a filter, a page turn
static qwl_scroll_t rc_scroll;
typedef enum { RC_DROP_NONE, RC_DROP_REGION, RC_DROP_TYPE } rc_drop_t;
TRANSIENT static rc_drop_t    rc_drop;                    // the dropdown open
TRANSIENT static int          rc_card_id[QWL_FEED_MAX];    // card slot -> match id
TRANSIENT static int          rc_row_names[QWL_FEED_MAX][2];   // the name slots a row drew last frame [first, end)
TRANSIENT static qwl_reel_t   rc_reel[QWL_FEED_MAX];       // a row's maps, SHOT_REEL_SHOWN at a time (its series' own)
TRANSIENT static char         rc_name_buf[RC_NAMES][QWL_NAME_LEN];
TRANSIENT static qwl_names_t  rc_names = { "pressable names (RC_NAMES)", HIT_RC_NAME0, RC_NAMES, rc_name_buf, 0 };
static qbool        rc_mock;                     // qwl_mock_feed: example matches on top (dev)
TRANSIENT static int rc_mock_report;             // ...the report an example opens: the newest real match's
TRANSIENT static qwl_feed_t   rc_snap;           // the API's snapshot (the prefetch's too)...
TRANSIENT static qwl_feed_t   rc_shown;          // ...and the examples on top of it, a copy (made again only when it changes)
TRANSIENT static char         rc_mode_names[QWL_MODES][24];   // the modes' names, each its own (the sub-bar holds them all at once, past UI_Upper's rotation)

static const char *Rc_RegionId(int region)
{
	return region > 0 ? qwl_continents[region - 1].id : "";
}

static float RcIn(int i)
{
	return Stagger(ViewClock(rc_t0), min(i, 10), 0.05f, 0.55f);
}

// The type a types' filter entry asks the feed for (-1 any).
static int Rc_TypeOf(int f)
{
	return f > 0 && f < RC_TYPES ? (int)rc_types[f - 1] : -1;
}

// Whether a type's games are ever played in a mode (0: any): Quick Play's
// in its modes, tournaments' in the plain team sizes; the solo ladder in all
// of them.
static qbool Rc_TypeHas(int type, int mode)
{
	const qwl_mode_t *m = mode > 0 ? &qwl_modes[mode - 1] : NULL;
	int k = Rc_TypeOf(type);
	if (!m || k < 0) return true;
	switch ((qwl_gtype_t)k) {
		case QWL_GT_QP:      return m->quick_play;
		case QWL_GT_TOURNEY: return !strcmp(m->id, "1on1") || !strcmp(m->id, "2on2") || !strcmp(m->id, "4on4");
		case QWL_GT_SOLO: case QWL_GT_TEAM: case QWL_GT_PRAC: case QWL_GT_CUSTOM: return true;   // (team, custom: never offered)
	}
	return true;
}

// The feed filtered anew: a mode the type's never played in (or a type its
// mode isn't) drops out — the one not just picked going to all.
static void Rc_Filter(int type, int mode, int region, int offset)
{
	if (!Rc_TypeHas(type, mode)) { if (type != rc_type) mode = 0; else type = 0; }
	if (type == rc_type && mode == rc_mode && region == rc_region && offset == rc_offset) return;
	rc_type = type;
	rc_mode = mode;
	rc_region = region;
	rc_offset = max(0, offset);
	rc_t0 = UI_Now();
	UI_ScrollReset(&rc_scroll);
	Sound_Play(QWL_SND_TICK);
}

// ---------------------------------------------------------------------------
// a row

#define RC_PAD      WP(16)
#define RC_ROW_H    WP(176)  // a row (a match): this tall, every one
#define RC_SCORE_W  WP(180)  // its columns: the mode and the series score...
#define RC_MAP_W    WP(250)  // ...a game's screenshot this wide (never stretched)...
#define RC_MAP_GAP  WP(10)
#define RC_SLOTS    3        // ...room for this many games at least (the columns line up row to row)...
#define RC_PLAYER_H WP(52)   // a player's line in the summary, at most (fewer fit a row's height)
#define RC_UNPLAYED 0.35f    // a game the series never needed: its map this faint

// The modes' filter: 0 all, else a mode (its id to ask the feed for, its name).
static const char *Rc_FilterId(int f)
{
	return f > 0 && f < RC_MODES ? qwl_modes[f - 1].id : "";
}

// The types' filter's names (rc_types' order), and the type the feed's asked for (-1 any).
static const char *const rc_type_names[RC_TYPES] = { "ALL GAME TYPES", "SOLO LADDER", "QUICK PLAY", "TOURNAMENTS" };

static int Rc_Kind(void)
{
	return Rc_TypeOf(rc_type);
}

static const char *Rc_FilterName(int f)
{
	if (f <= 0) return "ALL MODES";
	if (!rc_mode_names[f - 1][0]) strlcpy(rc_mode_names[f - 1], UI_Upper(qwl_modes[f - 1].label), sizeof(rc_mode_names[0]));
	return rc_mode_names[f - 1];
}

// What a match came to: the series score, or a single map's as 1 - 0.
static void Rc_Score(const qwl_feed_item_t *m, int *a, int *b)
{
	if (m->bestof > 0) { *a = m->score[0]; *b = m->score[1]; return; }
	*a = m->maps[0].winner_team == 1;
	*b = m->maps[0].winner_team == 2;
}

static int Rc_NameHit(const char *username)
{
	return Names_Hit(&rc_names, username);
}

// A played map's board (Draw_ShotBoard): the sides' totals over the players
// past a duel, the clans' tags beside them, the sides in their kits.
static void Rc_Board(const qwl_feed_item_t *m, const qwl_feed_map_t *mp, qwl_shotboard_t *b, qwl_shotline_t *lines)
{
	int k, n = min(mp->player_count, QWL_FEED_PLAYERS);
	for (k = 0; k < n; k++) {
		const qwl_feed_line_t *p = &mp->players[k];
		lines[k].who = p->username[0] ? p->username : p->name;
		lines[k].username = p->username;
		lines[k].frags = p->frags;
		lines[k].team = p->team;
	}
	ShotBoard_Init(b, lines, n, mp->t1, mp->t2, mp->winner_team, mp->player_count > 2, Rc_NameHit);
	ShotBoard_Sides(b, m->clans ? m->clan[0].tag : NULL, m->clans ? m->clan[1].tag : NULL,   // raw: Draw_ShotBoard reads them as QW text
	                m->clans ? m->clan : NULL);
}

// A row's boards, built once a frame (its height and its shots read them):
// each played map's.
typedef struct {
	int n;
	qwl_shotboard_t b[QWL_FEED_MAPS];
	qwl_shotline_t lines[QWL_FEED_MAPS][QWL_FEED_PLAYERS];
} rc_boards_t;

static void Rc_Boards(const qwl_feed_item_t *m, rc_boards_t *B)
{
	int k;
	B->n = min(m->map_count, QWL_FEED_MAPS);
	for (k = 0; k < B->n; k++) Rc_Board(m, &m->maps[k], &B->b[k], B->lines[k]);
}

// Its report's comments, right-aligned to `right` on cy: a bubble and how many.
static void Rc_Comments(float right, float cy, int n)
{
	qwl_text_t t = TLabel(WP(10.5f), COL_FG_2);
	const char *count = n > 999 ? "999+" : va("%d", n);
	float w, d = WP(15);
	t.track = 0.1f;
	w = UI_TextWidth(t, count);
	UI_TextAt(right - w, cy - UI_CapHeight(t) / 2, t, count);
	UI_PicTint(Rect(right - w - WP(6) - d, cy - d / 2, d, d), "icon-feedback", COL_FG_2, 1.0f);
}

// One game of the format: a played map as a shot, its scoreboard on it
// (Draw_MapShot, Draw_ShotBoard); one the series never needed faint, NOT
// PLAYED over it — its map, the one the vote drew (a series from before the
// draw never knew it: MAP n on the blank art).
static void Rc_MapCard(qwl_rect_t c, const qwl_feed_item_t *m, int gi, const rc_boards_t *B)
{
	if (gi >= m->map_count) {
		const char *map = gi < m->map_count + m->unplayed_count ? m->unplayed[gi - m->map_count] : "";
		float old = PushAlpha(RC_UNPLAYED);
		Draw_MapShot(c, map, map[0] ? map : va("MAP %d", gi + 1));
		PopAlpha(old);
		UI_TextBox(c, TLabel(WP(8.5f), COL_FG_DIM), HA_CENTER, VA_MIDDLE, "NOT PLAYED");
		return;
	}
	Draw_MapShot(c, m->maps[gi].map, m->maps[gi].map);
	Draw_ShotBoard(c, &B->b[gi], false);
}

// A row's height: what its biggest map's board needs, RC_ROW_H at least.
static float Rc_RowH(const rc_boards_t *B)
{
	float shots = 0, h;
	int k;
	for (k = 0; k < B->n; k++) {
		h = ShotBoardH(&B->b[k]);
		shots = max(shots, h);
	}
	return max(RC_ROW_H, 2 * RC_PAD + SHOT_TOP + shots + WP(16));
}

// The match's players, its summary: each one's QWL rating for it, the best
// first (none last, by frags), each on a slip (UI_PlayerSlip) — their
// portrait, their name (to their profile; the player of the match gold, the
// MVP badge beside), the rating in its tier's colour. Two columns past four.
static void Rc_Players(qwl_rect_t r, const qwl_feed_item_t *m)
{
	const qwl_feed_player_t *by[QWL_FEED_PLAYERS];
	int n = m->player_count, i, j, cols = n > 4 ? 2 : 1, per = (n + cols - 1) / max(1, cols);
	qwl_text_t l = TLabel(WP(10), COL_FG_2);
	float cw = (r.w - (cols - 1) * WP(16)) / cols, top = WP(26), lh = min(RC_PLAYER_H, (r.h - top) / max(1, per));
	l.track = 0.3f;
	UI_TextAt(r.x, r.y, l, "QWL RATING");
	for (i = 0; i < n; i++) {   // the best first
		const qwl_feed_player_t *p = &m->players[i];
		for (j = i; j > 0; j--) {
			const qwl_feed_player_t *q = by[j - 1];
			if (q->rating > p->rating || (q->rating == p->rating && q->frags >= p->frags)) break;
			by[j] = by[j - 1];
		}
		by[j] = p;
	}
	for (i = 0; i < n; i++) {
		const qwl_feed_player_t *p = by[i];
		const char *who = p->username[0] ? p->username : p->name;
		qbool mvp = m->potm && m->potm_username[0] && !strcasecmp(m->potm_username, p->username);
		int hit = Names_Hit(&rc_names, p->username);
		qbool hot = hit >= 0 && UI_Hover() == hit;
		float x = r.x + (i / per) * (cw + WP(16)), y = r.y + top + (i % per) * lh, cy = y + lh / 2;
		qwl_rect_t slip = Rect(x, y + WP(3), cw, lh - WP(6));   // each on a dark slip of its own
		float av = slip.h - WP(8), nx = x + WP(4) + av + WP(14);   // the portrait, as big as the slip lets it
		qwl_text_t nt = THead(av * 0.5f, hot ? COL_ACCENT_HOT : mvp ? COL_GOLD : COL_WHITE), rt = THead(av * 0.56f, p->rating >= 0 ? UI_QwlrColor(p->rating) : COL_FG_FAINT);
		const char *rs = p->rating >= 0 ? va("%.2f", p->rating) : "-";
		float rw = UI_TextWidth(rt, rs), iw = UI_QwlrIconW(rt), nw;   // (iw: QWLR's emblem before the figure)
		UI_PlayerSlip(slip, mvp);
		UI_Avatar(Rect(x + WP(4), cy - av / 2, av, av), p->avatar[0] ? p->avatar : NULL, 1.0f);
		UI_TextAt(x + cw - WP(16) - rw, cy - UI_CapHeight(rt) / 2, rt, rs);
		UI_QwlrIcon(x + cw - WP(16) - rw - iw, cy, rt, p->rating);
		nw = UI_TextWidth(nt, who);
		nw = min(nw, x + cw - WP(16) - nx - rw - iw - (mvp ? UI_MvpBadgeW(WP(22)) + WP(24) : WP(16)));
		UI_TextFit(nx, cy - UI_CapHeight(nt) / 2, nt, nw, QwPlain(who));
		if (mvp) UI_MvpBadge(nx + nw + WP(12), cy, WP(22));
		if (hit >= 0) UI_Region(hit, Rect(nx - WP(4), cy - av / 2, nw + WP(8), av));
	}
}

// A match: its mode and what it came to; a screenshot a game (the ones the
// series never needed faint); its players by how they played. Every row's
// columns line up.
static void Rc_Row(qwl_rect_t r, const qwl_feed_item_t *m, int slot, const rc_boards_t *B, float dt)
{
	int id = HIT_RC_CARD0 + slot, k, sa, sb, mi = Match_ModeIndex(m->mode), games = m->map_count + m->unplayed_count;
	int n = min(max(games, m->bestof), max(RC_SLOTS, games)), shown, slots;   // (the format's games, the ones it never needed after them)
	// hot while the pointer is anywhere on it: itself, or one of its names
	// (numbered the same way every frame, so last frame's range holds)
	qbool on = UI_Hover() == id || Names_Under(&rc_names, rc_row_names[slot][0], rc_row_names[slot][1]);
	float kh = UI_EaseK(id, on), x, mh;
	qbool t = m->tournament;
	const char *mode = m->mode;
	UI_GrowBeginK(r, on ? 1.0f : 0.0f);   // ...and all of it grows a little
	rc_card_id[slot] = m->id;
	rc_row_names[slot][0] = Names_Mark(&rc_names);
	UI_Region(id, r);   // first: what's drawn on it (names) wins over it
	if (mi >= 0) mode = Rc_FilterName(Match_BaseOf(mi) + 1);   // (its format: a team ladder's 2on2 is 2on2, TEAM under it)

	UI_Box(r, COL_ROW);   // the box every page's rows are
	if (t) {   // a fixture: washed gold (more under the pointer), its event's bar across its top (the clans named in it)
		UI_WashLeft(r, QWL_RADIUS_SOFT, COL_GOLD, 0.05f + 0.05f * kh, r.w * 0.6f);
		Draw_EventBar(RCutTop(&r, EVENT_BAR_H, 0), m->event, m->stage, m->final, m->clans ? m->clan : NULL);
	}
	mh = r.h - 2 * RC_PAD;

	// the mode, what it was, and what it came to
	{
		qbool typed = m->type == QWL_GT_QP || m->type == QWL_GT_TEAM;   // (said in its colour: the solo ladder's is the rule)
		qwl_text_t md = THead(WP(20), Match_ModeColorOf(m->mode));
		qwl_text_t sub = TLabel(WP(8.5f), t ? COL_GOLD : typed ? GameTypeColor(m->type, 255) : COL_FG_DIM);
		qwl_score_look_t sl = { TS(F_DISPLAY, WP(58), 0.0f, COL_WHITE), THead(WP(30), COL_FG_DIM), "-", WP(16), 0 };
		float cx = r.x + RC_PAD + RC_SCORE_W / 2 - WP(8), cy = r.y + r.h / 2 + WP(20);
		int top1 = m->clan[0].topcolor, top2 = m->clan[1].topcolor;
		const char *len = FmtSeriesLen(m->bestof, m->fixed);
		const char *what = t ? len : m->prac ? "PRACTICE"
		                 : m->type == QWL_GT_QP ? "QUICK PLAY" : typed ? va("TEAM  -  %s", len) : len;
		md.track = 0.08f; sub.track = 0.25f;
		UI_TextAt(r.x + RC_PAD, r.y + RC_PAD + WP(6), md, mode);
		if (what[0]) UI_TextFit(r.x + RC_PAD, r.y + RC_PAD + WP(6) + UI_CapHeight(md) + WP(9), sub, RC_SCORE_W - WP(20), m->forfeit ? va("%s  -  FORFEIT", what) : what);
		Rc_Score(m, &sa, &sb);
		Draw_SeriesScore(Rect(cx, cy, 0, 0), sa, sb, SideLightOf(m->clans, top1, top2, 1, 255), SideLightOf(m->clans, top1, top2, 2, 255), &sl);
	}
	x = r.x + RC_PAD + RC_SCORE_W;
	UI_Fill(Rect(x, r.y + RC_PAD, 1, mh), COL_RULE_FAINT);

	// the games: a screenshot each (the ones never needed faint, by name),
	// SHOT_REEL_SHOWN at a time, the rest slid in by the arrows
	x += RC_PAD;
	n = min(n, QWL_FEED_MAPS);
	shown = ShotReel_Step(&rc_reel[slot], m->id, n, -1, dt);
	slots = max(RC_SLOTS, shown);
	{
		qwl_rect_t reel = Rect(x, r.y + RC_PAD, shown * (RC_MAP_W + RC_MAP_GAP) - RC_MAP_GAP, mh);
		UI_ClipBegin(reel);   // (inside the row's grow: the clip grows with it)
		for (k = 0; k < n; k++)
			if (ShotReel_Seen(&rc_reel[slot], k))
				Rc_MapCard(Rect(x + ShotReel_At(&rc_reel[slot], k) * (RC_MAP_W + RC_MAP_GAP), reel.y, RC_MAP_W, mh), m, k, B);
		UI_ClipEnd();
		Draw_ShotReelArrows(reel, &rc_reel[slot], HIT_RC_BACK0 + slot, HIT_RC_ON0 + slot);
	}
	x += slots * (RC_MAP_W + RC_MAP_GAP) - RC_MAP_GAP + RC_PAD;
	UI_Fill(Rect(x, r.y + RC_PAD, 1, mh), COL_RULE_FAINT);

	// its players, by how they played
	Rc_Players(Rect(x + RC_PAD + WP(4), r.y + RC_PAD + WP(2), r.x + r.w - x - 2 * RC_PAD - WP(4), mh), m);

	// when, in its top corner (on the players' heading line); its comments before it
	{
		qwl_text_t ag = TLabel(WP(10), COL_FG_DIM);
		const char *s = FmtAgo(m->when);
		float ax;
		ag.track = 0.2f;
		ax = r.x + r.w - RC_PAD - UI_TextWidth(ag, s);
		UI_TextAt(ax, r.y + RC_PAD + WP(2), ag, s);
		if (m->comments > 0) Rc_Comments(ax - WP(18), r.y + RC_PAD + WP(2) + UI_CapHeight(ag) / 2, m->comments);
	}

	rc_row_names[slot][1] = Names_Mark(&rc_names);

	UI_GrowEnd();
}

// ---------------------------------------------------------------------------
// the page

// The dropdowns, the regions' at box and the types' left of it, drawn last
// (an open one's list over the page; the open one after the other).
static void Rc_Drops(qwl_rect_t box)
{
	const char *rl[RC_REGIONS];
	qwl_rect_t tb = ROffset(box, -(RC_DROP_W + RC_DROP_GAP), 0);
	float old = PushAlpha(HeaderIn(0, 0, 0.6f));
	int i;
	rl[0] = "ALL REGIONS";
	for (i = 1; i < RC_REGIONS; i++) rl[i] = qwl_continents[i - 1].brief;
	if (rc_drop != RC_DROP_TYPE) UI_Dropdown(tb, HIT_RC_TYPE, rc_type_names, RC_TYPES, rc_type, false);
	UI_Dropdown(box, HIT_RC_REGION, rl, RC_REGIONS, rc_region, rc_drop == RC_DROP_REGION);
	if (rc_drop == RC_DROP_TYPE) UI_Dropdown(tb, HIT_RC_TYPE, rc_type_names, RC_TYPES, rc_type, true);
	PopAlpha(old);
}

// The feed as the page shows it: what came back, the examples on top when
// they're on (the first page; a copy, so the snapshot stays the API's, made
// again only when that changes).
static const qwl_feed_t *Rc_Feed(void)
{
	const qwl_feed_t *F = &rc_snap;
	QWL_API_Feed(Rc_FilterId(rc_mode), Rc_RegionId(rc_region), Rc_Kind(), rc_offset, &rc_snap);
	if (!rc_mock || F->state != QWL_LADDER_READY || rc_offset != 0) return F;
	if (rc_shown.gen != F->gen || strcmp(rc_shown.key, F->key)) {
		int n;
		rc_shown = *F;
		rc_mock_report = F->count > 0 ? F->items[0].id : 0;
		n = Mock_Feed(rc_shown.items, QWL_FEED_MAX);
		memcpy(rc_shown.items + n, F->items, (QWL_FEED_MAX - n) * sizeof(F->items[0]));
		rc_shown.count = min(QWL_FEED_MAX, F->count + n);
	}
	return &rc_shown;
}

// What's shown (the mode big, how many matches beside it: the count in the
// accent, MATCHES small on its foot), along y0.
static void Rc_Head(float x0, float y0, const qwl_feed_t *F)
{
	float old = PushAlpha(HeaderIn(0, 0, 0.6f));
	qwl_text_t md = THead(WP(24), COL_WHITE), nb = THead(WP(24), COL_ACCENT), k = TLabel(WP(10), COL_FG_DIM);
	float ty = y0 + (RC_DROP_H - UI_CapHeight(md)) / 2, foot = ty + UI_CapHeight(md) - UI_CapHeight(k), tx;
	md.track = nb.track = 0.06f; k.track = 0.3f;
	tx = x0;
	if (Rc_Kind() >= 0) {   // the type picked, in its colour, before the mode
		qwl_text_t tt = md;
		tt.color = GameTypeColor((qwl_gtype_t)Rc_Kind(), 255);
		tx += UI_TextAt(tx, ty, tt, GameTypeName((qwl_gtype_t)Rc_Kind())) + WP(12);
	}
	if (F->state != QWL_LADDER_READY) UI_TextAt(tx, ty, md, Rc_FilterName(rc_mode));
	else {
		tx += UI_TextAt(tx, ty, md, Rc_FilterName(rc_mode)) + WP(20);
		tx += UI_TextAt(tx, ty, nb, va("%d", F->total)) + WP(8);
		UI_TextAt(tx, foot, k, F->total == 1 ? "MATCH" : "MATCHES");
	}
	PopAlpha(old);
}

// A new day, as the profile's history has it, at y: its weekday and date,
// how many of the feed's games (from item i on) are its at the right.
static void Rc_DayHead(float x0, float w, float y, const qwl_feed_t *F, const int *days, int i)
{
	int n = 0, j;
	qwl_text_t dc = THead(WP(20), COL_FG_2);
	float ty;
	const char *cnt;
	for (j = i; j < F->count && days[j] == days[i]; j++) n++;
	dc.track = 0.04f;
	ty = Draw_DayHeading(x0, y, F->items[i].when);
	cnt = va("%d %s", n, n == 1 ? "GAME" : "GAMES");
	UI_TextAt(x0 + w - UI_TextWidth(dc, cnt), ty, dc, cnt);
}

// The pages, under the feed at y: where these are in it, PREV and NEXT (the
// ends shown, not pressable). Where it ends.
static float Rc_Pager(float x0, float w, float y, const qwl_feed_t *F)
{
	qwl_text_t pt = TLabel(WP(8.5f), COL_FG_DIM);
	qbool has_prev = rc_offset > 0, has_next = rc_offset + F->count < F->total;
	float bw = WP(110), old;
	if (F->total <= QWL_FEED_MAX && rc_offset <= 0) return y;
	pt.track = 0.3f;
	UI_TextAt(x0, y + WP(12), pt, va("SHOWING %d-%d OF %d MATCHES", rc_offset + 1, rc_offset + F->count, F->total));
	old = PushAlpha(has_prev ? 1.0f : 0.3f);
	qwl_ui.inert = !has_prev;
	UI_Button(HIT_RC_PREV, Rect(x0 + w - 2 * bw - WP(8), y, bw, WP(36)), BTN_MUTED, "PREV", 0);
	PopAlpha(old);
	old = PushAlpha(has_next ? 1.0f : 0.3f);
	qwl_ui.inert = !has_next;
	UI_Button(HIT_RC_NEXT, Rect(x0 + w - bw, y, bw, WP(36)), BTN_MUTED, "NEXT", 0);
	qwl_ui.inert = false;
	PopAlpha(old);
	return y + WP(56);
}

static void Draw_Recent(float dt)
{
	const qwl_feed_t *F = Rc_Feed();
	float x0 = SUBNAV_X, w = CW - 2 * x0, y0, y, e, old;   // (the whole width, lined up on the sub-bar)
	qwl_rect_t drop;
	int i, days[QWL_FEED_MAX];

	UI_ScrollStep(&rc_scroll, dt);
	y0 = SUBNAV_BOTTOM + WP(22) - rc_scroll.pos;   // the modes are the sub-bar's; no page title (the top bar says RECENT)
	Names_Reset(&rc_names);

	// what's shown, and the regions' dropdown on its right
	drop = Rect(x0 + w - RC_DROP_W, y0, RC_DROP_W, RC_DROP_H);
	Rc_Head(x0, y0, F);
	y = y0 + WP(66);

	if (F->state != QWL_LADDER_READY && !F->count) {
		Draw_Fetch(Rect(x0, y, w, FETCH_PANEL_H), F->state, "MATCHES", F->error);
		rc_scroll.max = 0;
		Rc_Drops(drop);
		return;
	}
	if (!F->count) {
		// nothing here: say so, big (as LIVE GAMES does), and the way out of it
		e = HeaderIn(1, 0, 0.6f); old = PushAlpha(e);
		if (rc_type || rc_mode || rc_region)
			Draw_EmptyPanel(Rect(x0, y, w, EMPTY_PANEL_H), "NO MATCHES HERE", "Nothing's been played for these filters yet.", HIT_RC_EMPTY, "SHOW ALL MATCHES");
		else
			Draw_EmptyPanel(Rect(x0, y, w, EMPTY_PANEL_H), "NO MATCHES YET", "Nobody's finished a match yet. Queue up and yours lands here first.", HIT_RC_EMPTY, "FIND A MATCH");
		PopAlpha(old);
		rc_scroll.max = 0;
		Rc_Drops(drop);
		return;
	}

	// day by day, a row a match
	for (i = 0; i < F->count; i++) days[i] = DayKey(F->items[i].when);
	for (i = 0; i < F->count; i++) {
		const qwl_feed_item_t *m = &F->items[i];
		rc_boards_t B;
		float ce = RcIn(i), rh;
		if (!i || days[i] != days[i - 1]) {
			if (i) y += WP(10);
			old = PushAlpha(ce);
			Rc_DayHead(x0, w, y, F, days, i);
			PopAlpha(old);
			y += DAY_H;
		}
		Rc_Boards(m, &B);
		rh = Rc_RowH(&B) + (m->tournament ? EVENT_BAR_H : 0);   // (a fixture's event bar over it)
		if (y + rh > BAR_H && y < CH) {
			old = PushAlpha(ce);
			Rc_Row(Rect(x0, y + WP(14) * (1 - ce), w, rh), m, i, &B, dt);
			PopAlpha(old);
		}
		y += rh + WP(12);
	}
	y = Rc_Pager(x0, w, y + WP(16), F);

	rc_scroll.max = max(0.0f, y + rc_scroll.pos - PAGE_BOTTOM);
	Draw_ScrollShade(&rc_scroll, 0, CW);
	Rc_Drops(drop);
}

static void Recent_Enter(void)
{
	if (rc_mode >= RC_MODES) rc_mode = 0;   // (a team ladder's mode, kept from when the bar listed them: the type says that now)
	if (rc_type >= RC_TYPES) rc_type = 0;   // (the team ladder's, kept from when the dropdown listed it)
	rc_t0 = UI_Now();
	UI_ScrollReset(&rc_scroll);
}

static qbool Recent_Click(int id)
{
	if (id >= HIT_RC_BACK0 && id <= HIT_RC_BACK_LAST) ShotReel_Move(&rc_reel[id - HIT_RC_BACK0], -1);   // a row's maps slid back...
	else if (id >= HIT_RC_ON0 && id <= HIT_RC_ON_LAST) ShotReel_Move(&rc_reel[id - HIT_RC_ON0], 1);       // ...and on
	else if (id >= HIT_RC_CARD0 && id <= HIT_RC_CARD_LAST)   // an example has none of its own: the newest real one
		MatchReport_Open(rc_card_id[id - HIT_RC_CARD0] > 0 ? rc_card_id[id - HIT_RC_CARD0] : rc_mock_report);
	else if (Names_Get(&rc_names, id)) Profile_Open(Names_Get(&rc_names, id));
	else if (id == HIT_RC_REGION) { rc_drop = rc_drop == RC_DROP_REGION ? RC_DROP_NONE : RC_DROP_REGION; Sound_Play(QWL_SND_TICK); }
	else if (id > HIT_RC_REGION && id < HIT_RC_REGION_LAST) {
		rc_drop = RC_DROP_NONE;
		Rc_Filter(rc_type, rc_mode, id - HIT_RC_REGION - 1, 0);
	}
	else if (id == HIT_RC_TYPE) { rc_drop = rc_drop == RC_DROP_TYPE ? RC_DROP_NONE : RC_DROP_TYPE; Sound_Play(QWL_SND_TICK); }
	else if (id > HIT_RC_TYPE && id < HIT_RC_TYPE_LAST) { rc_drop = RC_DROP_NONE; Rc_Filter(id - HIT_RC_TYPE - 1, rc_mode, rc_region, 0); }
	else if (id == HIT_RC_REGION_LAST || id == HIT_RC_TYPE_LAST) rc_drop = RC_DROP_NONE;   // outside it
	else if (id == HIT_RC_PREV) Rc_Filter(rc_type, rc_mode, rc_region, rc_offset - QWL_FEED_MAX);
	else if (id == HIT_RC_NEXT) Rc_Filter(rc_type, rc_mode, rc_region, rc_offset + QWL_FEED_MAX);
	else if (id == HIT_RC_EMPTY && (rc_type || rc_mode || rc_region)) Rc_Filter(0, 0, 0, 0);
	else if (id == HIT_RC_EMPTY) Page_Go(TAB_PLAY);
	else return false;
	return true;
}

static qbool Recent_Key(int key, wchar unichar)
{
	if (rc_drop && key == K_ESCAPE) { rc_drop = RC_DROP_NONE; return true; }
	if (key == K_LEFTARROW || key == K_RIGHTARROW) {
		Rc_Filter(rc_type, (rc_mode + (key == K_RIGHTARROW ? 1 : RC_MODES - 1)) % RC_MODES, rc_region, 0);
		return true;
	}
	return false;
}

static void Recent_Hover(int id)
{
	Prefetch_Player(Names_Get(&rc_names, id));   // (NULL, not a name: nothing)
}

static void Recent_Prefetch(void)
{
	QWL_API_Feed(Rc_FilterId(rc_mode), Rc_RegionId(rc_region), Rc_Kind(), rc_offset, &rc_snap);
}

// qwl_mock_feed [0|1]: example matches of every format atop the feed
static qbool Recent_Command(const char *name)
{
	if (strcmp(name, "qwl_mock_feed")) return false;
	rc_mock = Cmd_Argc() > 1 ? atoi(Cmd_Argv(1)) != 0 : !rc_mock;
	return true;
}

static void Recent_Persist(qwl_persist_t *p)
{
	PERSIST(p, rc_mode);
	PERSIST(p, rc_type);
	PERSIST(p, rc_region);
	PERSIST(p, rc_offset);
	PERSIST(p, rc_mock);
	PERSIST(p, rc_scroll);
}

// Its modes, on the sub-bar.
static const char *Recent_ModeLabel(int i)
{
	return Rc_FilterName(i);
}

static int Recent_ModeNow(void)
{
	return rc_mode;
}

static void Recent_Mode(int i)
{
	Rc_Filter(rc_type, i, rc_region, 0);
}

static const qwl_navtabs_t recent_subnav = { .label = Recent_ModeLabel, .count = RC_MODES,
                                             .selected = Recent_ModeNow, .pick = Recent_Mode };

const qwl_page_t page_recent = { .draw = Draw_Recent, .enter = Recent_Enter, .click = Recent_Click, .key = Recent_Key,
                                 .scroll = &rc_scroll, .hover = Recent_Hover, .prefetch = Recent_Prefetch, .command = Recent_Command,
                                 .persist = Recent_Persist, .subnav = &recent_subnav };

/*
QWLeague screen — RECENT GAMES: every reported match, newest first, day by
day, a row a match across the whole width of the screen, in columns that
line up row to row (after Overwatch's match history): the mode and what it
came to (the series score, big, in its sides' colours); a screenshot a game
— the map, its score, a bar in its winner's colour — the ones a series
never needed there too, faint (the map the vote drew), NOT PLAYED; the
players by their QWL rating for it, the best first, the player of the match
in gold, the rest of the width theirs (the row opens the report).
Tournament fixtures wear gold.
Filtered by mode and region, a page at a time. qwl_mock_feed puts examples
on top (dev): a duel, a sweep, a decider, an Aim duel, a final.
*/

#include "qwl_menu.h"
#include "qwl_match.h"

#define RC_NAMES 160   // pressable player names on screen
#define RC_REGIONS 5   // the regions' filter: all, then each (rc_regions), a dropdown
#define RC_DROP_W  WP(240)   // ...its box (the clips' sort's)
#define RC_MODES (QWL_MODES + 1)   // the modes' filter (the sub-bar): all, then each

enum {
	HIT_RC_CARD0 = QWL_HITS_RECENT, HIT_RC_CARD_LAST = HIT_RC_CARD0 + QWL_FEED_MAX - 1,
	HIT_RC_NAME0, HIT_RC_NAME_LAST = HIT_RC_NAME0 + RC_NAMES - 1,
	HIT_RC_REGION, HIT_RC_REGION_LAST = HIT_RC_REGION + RC_REGIONS + 1,   // the regions' dropdown (box, each, outside)
	HIT_RC_PREV, HIT_RC_NEXT
};

static const char *rc_regions[RC_REGIONS][2] = { { "", "ALL REGIONS" }, { "eu", "EU" }, { "na", "NA" }, { "oce", "OCE" }, { "sa", "SA" } };

static int          rc_mode, rc_region, rc_offset;   // rc_mode: 0 all, else qwl_modes[rc_mode - 1]
TRANSIENT static double       rc_t0 = -10;                 // the feed's entrance clock: page enter, a filter, a page turn
static qwl_scroll_t rc_scroll;
TRANSIENT static qbool        rc_drop;                    // the regions' dropdown open
TRANSIENT static int          rc_card_id[QWL_FEED_MAX];    // card slot -> match id
TRANSIENT static int          rc_row_names[QWL_FEED_MAX][2];   // the name slots a row drew last frame [first, end)
TRANSIENT static char         rc_names[RC_NAMES][40];
static qbool        rc_mock;                     // qwl_mock_feed: example matches on top (dev)
TRANSIENT static int rc_mock_report;             // ...the report an example opens: the newest real match's
TRANSIENT static int          rc_name_n;


static float RcIn(int i)
{
	return Stagger(ViewClock(rc_t0), min(i, 10), 0.05f, 0.55f);
}

static void Rc_Filter(int mode, int region, int offset)
{
	if (mode == rc_mode && region == rc_region && offset == rc_offset) return;
	rc_mode = mode;
	rc_region = region;
	rc_offset = max(0, offset);
	rc_t0 = UI_Now();
	UI_ScrollReset(&rc_scroll);
	UI_Sound(QWL_SND_TICK);
}

static int Rc_Name(const char *username)
{
	if (!username[0] || rc_name_n >= RC_NAMES) return -1;
	strlcpy(rc_names[rc_name_n], username, sizeof(rc_names[0]));
	return rc_name_n++;
}

// ---------------------------------------------------------------------------
// a row

// A side's kit: its clan's top colour when both clans have one and they
// differ (SideKits), else -1 (red / blue).
static int Rc_Kit(const qwl_feed_item_t *m, int team)
{
	return m->clans && team >= 1 && SideKits(m->clan[0].topcolor, m->clan[1].topcolor) ? m->clan[team - 1].topcolor : -1;
}

static color_t Rc_Bright(const qwl_feed_item_t *m, int team)
{
	return SideLight(team, Rc_Kit(m, team), 255);
}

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
	return f > 0 ? qwl_modes[f - 1].id : "";
}

static const char *Rc_FilterName(int f)
{
	static char names[QWL_MODES][24];   // (each its own: the sub-bar holds them all at once, past UI_Upper's rotation)
	if (f <= 0) return "ALL MODES";
	if (!names[f - 1][0]) strlcpy(names[f - 1], UI_Upper(qwl_modes[f - 1].label), sizeof(names[0]));
	return names[f - 1];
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
	int slot = Rc_Name(username);
	return slot >= 0 ? HIT_RC_NAME0 + slot : -1;
}

// A played map's board (Draw_ShotBoard): the sides' totals over the players
// past a duel, the clans' tags beside them, the sides in their kits.
static void Rc_Board(const qwl_feed_item_t *m, const qwl_feed_map_t *mp, qwl_shotboard_t *b, qwl_shotline_t *lines)
{
	int k;
	memset(b, 0, sizeof(*b));
	for (k = 0; k < mp->player_count; k++) {
		const qwl_feed_line_t *p = &mp->players[k];
		lines[k].who = p->username[0] ? p->username : p->name;
		lines[k].username = p->username;
		lines[k].frags = p->frags;
		lines[k].team = p->team;
	}
	b->lines = lines;
	b->n = mp->player_count;
	b->frags[0] = mp->t1;
	b->frags[1] = mp->t2;
	b->winner = mp->winner_team;
	b->sides = mp->player_count > 2;
	if (m->clans) for (k = 0; k < 2; k++) b->side_name[k] = m->clan[k].tag;   // raw: Draw_ShotBoard reads it plain
	for (k = 0; k < 3; k++) {
		b->swatch[k] = SideSwatch(k, Rc_Kit(m, k), 255);
		b->light[k] = Rc_Bright(m, k);
	}
	b->hit = Rc_NameHit;
}

// One game of the format: a played map as a shot, its scoreboard on it
// (Draw_MapShot, Draw_ShotBoard); one the series never needed faint, NOT
// PLAYED over it — its map, the one the vote drew (a series from before the
// draw never knew it: MAP n on the blank art).
static void Rc_MapCard(qwl_rect_t c, const qwl_feed_item_t *m, int gi)
{
	if (gi >= m->map_count) {
		const char *map = gi < m->map_count + m->unplayed_count ? m->unplayed[gi - m->map_count] : "";
		float old = PushAlpha(RC_UNPLAYED);
		Draw_MapShot(c, map, map[0] ? map : va("MAP %d", gi + 1));
		PopAlpha(old);
		UI_TextBox(c, TLabel(WP(8.5f), COL_FG_DIM), HA_CENTER, VA_MIDDLE, "NOT PLAYED");
		return;
	}
	{
		qwl_shotline_t lines[QWL_FEED_PLAYERS];
		qwl_shotboard_t b;
		Rc_Board(m, &m->maps[gi], &b, lines);
		Draw_MapShot(c, m->maps[gi].map, m->maps[gi].map);
		Draw_ShotBoard(c, &b, false);
	}
}

// A row's height: what its biggest map's board needs, RC_ROW_H at least.
static float Rc_RowH(const qwl_feed_item_t *m)
{
	qwl_shotline_t lines[QWL_FEED_PLAYERS];
	qwl_shotboard_t b;
	float shots = 0, h;
	int k;
	for (k = 0; k < m->map_count; k++) {
		Rc_Board(m, &m->maps[k], &b, lines);
		h = ShotBoardH(&b);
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
		int slot = Rc_Name(p->username);
		qbool hot = slot >= 0 && UI_Hover() == HIT_RC_NAME0 + slot;
		float x = r.x + (i / per) * (cw + WP(16)), y = r.y + top + (i % per) * lh, cy = y + lh / 2;
		qwl_rect_t slip = Rect(x, y + WP(3), cw, lh - WP(6));   // each on a dark slip of its own
		float av = slip.h - WP(8), nx = x + WP(4) + av + WP(14);   // the portrait, as big as the slip lets it
		qwl_text_t nt = THead(av * 0.5f, hot ? COL_ACCENT_HOT : mvp ? COL_GOLD : COL_WHITE), rt = THead(av * 0.56f, p->rating >= 0 ? UI_QwlrColor(p->rating) : COL_FG_FAINT);
		const char *rs = p->rating >= 0 ? va("%.2f", p->rating) : "-";
		float rw = UI_TextWidth(rt, rs), nw;
		UI_PlayerSlip(slip, mvp);
		UI_Avatar(Rect(x + WP(4), cy - av / 2, av, av), p->avatar[0] ? p->avatar : NULL, 1.0f);
		UI_TextAt(x + cw - WP(16) - rw, cy - UI_CapHeight(rt) / 2, rt, rs);
		nw = UI_TextWidth(nt, who);
		nw = min(nw, x + cw - WP(16) - nx - rw - (mvp ? UI_MvpBadgeW(WP(22)) + WP(24) : WP(16)));
		UI_TextFit(nx, cy - UI_CapHeight(nt) / 2, nt, nw, QwPlain(who));
		if (mvp) UI_MvpBadge(nx + nw + WP(12), cy, WP(22));
		if (slot >= 0) UI_Region(HIT_RC_NAME0 + slot, Rect(nx - WP(4), cy - av / 2, nw + WP(8), av));
	}
}

// A match: its mode and what it came to; a screenshot a game (the ones the
// series never needed faint); its players by how they played. Every row's
// columns line up.
static void Rc_Row(qwl_rect_t r, const qwl_feed_item_t *m, int slot)
{
	int id = HIT_RC_CARD0 + slot, k, hv = UI_Hover(), sa, sb, mi = Match_ModeIndex(m->mode), games = m->map_count + m->unplayed_count, slots = max(RC_SLOTS, games);
	// hot while the pointer is anywhere on it: itself, or one of its names
	// (numbered the same way every frame, so last frame's range holds)
	qbool on = hv == id || (hv >= HIT_RC_NAME0 + rc_row_names[slot][0] && hv < HIT_RC_NAME0 + rc_row_names[slot][1]);
	float kh = UI_EaseK(id, on), x, mh = r.h - 2 * RC_PAD;
	qbool t = m->tournament;
	const char *mode = m->mode;
	UI_GrowBeginK(r, on ? 1.0f : 0.0f);   // ...and all of it grows a little
	rc_card_id[slot] = m->id;
	rc_row_names[slot][0] = rc_name_n;
	UI_Region(id, r);   // first: what's drawn on it (names) wins over it
	if (mi >= 0) mode = Rc_FilterName(mi + 1);

	UI_Box(r, COL_ROW);   // the box every page's rows are
	if (t) UI_WashLeft(r, QWL_RADIUS_SOFT, COL_GOLD, 0.08f + 0.05f * kh, r.w * 0.5f);

	// the mode, what it was, and what it came to
	{
		qwl_text_t md = THead(WP(20), Match_ModeColorOf(m->mode)), sub = TLabel(WP(8.5f), t ? COL_GOLD : COL_FG_DIM);
		qwl_text_t a = TS(F_DISPLAY, WP(58), 0.0f, COL_WHITE), b = a, dash = THead(WP(30), COL_FG_DIM);
		float cx = r.x + RC_PAD + RC_SCORE_W / 2 - WP(8), cy = r.y + r.h / 2 + WP(20);
		const char *what = t ? (m->stage[0] ? m->stage : m->event[0] ? m->event : "TOURNAMENT") : m->prac ? "PRACTICE" : m->bestof > 0 ? (m->fixed ? va("GAME OF %d", m->bestof) : va("BEST OF %d", m->bestof)) : "";
		md.track = 0.08f; sub.track = 0.25f;
		UI_TextAt(r.x + RC_PAD, r.y + RC_PAD + WP(6), md, mode);
		if (what[0]) UI_TextFit(r.x + RC_PAD, r.y + RC_PAD + WP(6) + UI_CapHeight(md) + WP(9), sub, RC_SCORE_W - WP(20), m->forfeit ? va("%s  -  FORFEIT", what) : what);
		Rc_Score(m, &sa, &sb);
		a.color = Rc_Bright(m, 1);
		b.color = Rc_Bright(m, 2);
		UI_TextAt(cx - WP(16) - UI_TextWidth(a, va("%d", sa)), cy - UI_CapHeight(a) / 2, a, va("%d", sa));
		UI_TextAt(cx - UI_TextWidth(dash, "-") / 2, cy - UI_CapHeight(dash) / 2, dash, "-");
		UI_TextAt(cx + WP(16), cy - UI_CapHeight(b) / 2, b, va("%d", sb));
	}
	x = r.x + RC_PAD + RC_SCORE_W;
	UI_Fill(Rect(x, r.y + RC_PAD, 1, mh), COL_RULE_FAINT);

	// the games: a screenshot each (the ones never needed faint, by name)
	x += RC_PAD;
	for (k = 0; k < slots && k < QWL_FEED_MAPS; k++)
		if (k < max(games, m->bestof)) Rc_MapCard(Rect(x + k * (RC_MAP_W + RC_MAP_GAP), r.y + RC_PAD, RC_MAP_W, mh), m, k);
	x += slots * (RC_MAP_W + RC_MAP_GAP) - RC_MAP_GAP + RC_PAD;
	UI_Fill(Rect(x, r.y + RC_PAD, 1, mh), COL_RULE_FAINT);

	// its players, by how they played
	Rc_Players(Rect(x + RC_PAD + WP(4), r.y + RC_PAD + WP(2), r.x + r.w - x - 2 * RC_PAD - WP(4), mh), m);

	// when, in its top corner (on the players' heading line)
	{
		qwl_text_t ag = TLabel(WP(10), COL_FG_DIM);
		const char *s = FmtAgo(m->when);
		ag.track = 0.2f;
		UI_TextAt(r.x + r.w - RC_PAD - UI_TextWidth(ag, s), r.y + RC_PAD + WP(2), ag, s);
	}

	rc_row_names[slot][1] = rc_name_n;

	// a fixture: edged gold, brighter under the pointer
	if (t) UI_NineSliceTint(r, QWL_RADIUS_SOFT, "rim-white", COL_GOLD, 0.4f + 0.4f * kh);
	UI_GrowEnd();
}

// ---------------------------------------------------------------------------
// examples (qwl_mock_feed): one of every format, so each can be seen

static void Rc_MockSide(qwl_feed_item_t *m, int k, const char *map, int t1, int t2, const char *const *names, int per_side)
{
	qwl_feed_map_t *mp = &m->maps[k];
	int i;
	strlcpy(mp->map, map, sizeof(mp->map));
	mp->t1 = t1;
	mp->t2 = t2;
	mp->winner_team = t1 > t2 ? 1 : 2;
	mp->player_count = 0;
	for (i = 0; i < 2 * per_side; i++) {
		qwl_feed_line_t *p = &mp->players[mp->player_count++];
		strlcpy(p->name, names[i], sizeof(p->name));
		strlcpy(p->username, names[i], sizeof(p->username));
		p->team = i < per_side ? 1 : 2;
		p->frags = (i < per_side ? t1 : t2) / per_side + (i % per_side == 0 ? 3 : -1);
	}
}

// The series' players: their portraits, their points moved by the result,
// how they played (QWL ratings, spread as real ones are).
static void Rc_MockPlayers(qwl_feed_item_t *m, const char *const *names, int per_side)
{
	static const char *avatars[] = { "avatar-113", "avatar-7", "avatar-42", "", "avatar-88", "avatar-21", "", "avatar-64" };
	static const float ratings[] = { 1.42f, 0.96f, 1.18f, 0.81f, 1.31f, 1.07f, 0.88f, 0.74f };
	int i;
	m->player_count = 0;
	for (i = 0; i < 2 * per_side && i < QWL_FEED_PLAYERS; i++) {
		qwl_feed_player_t *p = &m->players[m->player_count++];
		int team = i < per_side ? 1 : 2, won = m->winner_team == team;
		strlcpy(p->name, names[i], sizeof(p->name));
		strlcpy(p->username, names[i], sizeof(p->username));
		strlcpy(p->avatar, avatars[i % 8], sizeof(p->avatar));
		p->team = team;
		p->frags = 20 + (i * 37) % 60;
		p->rating = ratings[i % 8] + (won ? 0.06f : -0.04f);
		p->elo_before = 1480 + (i * 137) % 420;
		p->elo_after = p->elo_before + (won ? 14 + i % 9 : -(12 + i % 7));
	}
}

// One example match: its mode, how long ago, the format (0: a single map),
// who won and the score, its players.
static qwl_feed_item_t *Rc_MockMatch(qwl_feed_item_t *m, int id, double when, const char *mode, int bestof, int a, int b)
{
	memset(m, 0, sizeof(*m));
	m->id = id; m->when = when; strlcpy(m->mode, mode, sizeof(m->mode));
	m->bestof = bestof; m->score[0] = a; m->score[1] = b; m->winner_team = a > b ? 1 : 2;
	return m;
}

// Examples of what the feed shows, as matches come: duels on a single map, a
// sweep with its decider unplayed, a series to the decider, an Aim duel, a
// tournament final between two clans.
static int Rc_Mock(qwl_feed_item_t *out, int cap)
{
	static const char *duel[] = { "Milton", "ParadokS" }, *duel2[] = { "Javve", "sae" };
	static const char *four[] = { "Javve", "Milton", "wimpeeh", "sae", "razor", "ParadokS", "Grisling", "Zero" };
	static const char *two[] = { "Peppe", "rusti", "bps", "reppie" };
	double now = (double)time(NULL);
	qwl_feed_item_t *m;
	int n = 0;
	if (cap < 5) return 0;

	// a duel, a single map
	m = Rc_MockMatch(&out[n++], -1, now - 600, "1on1", 0, 1, 0);
	Rc_MockSide(m, m->map_count++, "aerowalk", 23, 17, duel, 1);
	Rc_MockPlayers(m, duel, 1);

	// a 2on2 swept 2 - 0, its decider never needed
	m = Rc_MockMatch(&out[n++], -2, now - 1800, "2on2", 3, 2, 0);
	Rc_MockSide(m, m->map_count++, "dm6", 96, 71, two, 2);
	Rc_MockSide(m, m->map_count++, "bravado", 88, 80, two, 2);
	strlcpy(m->unplayed[m->unplayed_count++], "aerowalk", sizeof(m->unplayed[0]));
	Rc_MockPlayers(m, two, 2);
	m->potm = true; strlcpy(m->potm_username, "Peppe", sizeof(m->potm_username));

	// a 4on4 to the decider
	m = Rc_MockMatch(&out[n++], -3, now - 4200, "4on4", 3, 2, 1);
	Rc_MockSide(m, m->map_count++, "dm3", 187, 142, four, 4);
	Rc_MockSide(m, m->map_count++, "e1m2", 121, 166, four, 4);
	Rc_MockSide(m, m->map_count++, "schloss", 203, 155, four, 4);
	Rc_MockPlayers(m, four, 4);
	m->potm = true; strlcpy(m->potm_username, "Javve", sizeof(m->potm_username));

	// an Aim duel, a single map
	m = Rc_MockMatch(&out[n++], -4, now - 7200, "aim", 0, 0, 1);
	Rc_MockSide(m, m->map_count++, "ztndm3", 14, 20, duel2, 1);
	Rc_MockPlayers(m, duel2, 1);

	// a tournament final between two clans, swept
	m = Rc_MockMatch(&out[n++], -5, now - 10800, "4on4", 3, 2, 0);
	m->tournament = m->clans = m->final = true;
	strlcpy(m->event, "QWLEAGUE SEASON 2", sizeof(m->event)); strlcpy(m->stage, "FINAL", sizeof(m->stage));
	strlcpy(m->clan[0].name, "Black Book", sizeof(m->clan[0].name)); strlcpy(m->clan[0].tag, "BOOK", sizeof(m->clan[0].tag)); m->clan[0].topcolor = 4;
	strlcpy(m->clan[1].name, "Slackers", sizeof(m->clan[1].name)); strlcpy(m->clan[1].tag, "SR", sizeof(m->clan[1].tag)); m->clan[1].topcolor = 13;
	Rc_MockSide(m, m->map_count++, "dm3", 212, 188, four, 4);
	Rc_MockSide(m, m->map_count++, "dm2", 240, 174, four, 4);
	strlcpy(m->unplayed[m->unplayed_count++], "e1m2", sizeof(m->unplayed[0]));
	Rc_MockPlayers(m, four, 4);
	m->potm = true; strlcpy(m->potm_username, "razor", sizeof(m->potm_username));
	return n;
}

// ---------------------------------------------------------------------------
// the page

// "TODAY", "YESTERDAY", else the weekday.
static const char *Rc_DayLabel(double when)
{
	time_t now = time(NULL), yday_t = now - 86400;
	char today[16], yday[16];
	strftime(today, sizeof(today), "%Y%m%d", localtime(&now));
	strftime(yday, sizeof(yday), "%Y%m%d", localtime(&yday_t));
	if (!strcmp(FmtDate(when, "%Y%m%d"), today)) return "TODAY";
	if (!strcmp(FmtDate(when, "%Y%m%d"), yday)) return "YESTERDAY";
	return FmtDate(when, "%A");
}

// The regions' dropdown at box, drawn last (its list over the page).
static void Rc_RegionDrop(qwl_rect_t box)
{
	const char *rl[RC_REGIONS];
	float old = PushAlpha(HeaderIn(0, 0, 0.6f));
	int i;
	for (i = 0; i < RC_REGIONS; i++) rl[i] = rc_regions[i][1];
	UI_Dropdown(box, HIT_RC_REGION, rl, RC_REGIONS, rc_region, rc_drop);
	PopAlpha(old);
}

static void Draw_Recent(float dt)
{
	static qwl_feed_t snap;
	qwl_feed_t *F = &snap;
	float x0 = WP(70), w = CW - 2 * x0, y0, y, e, old;   // (the whole width)
	qwl_rect_t drop;
	int i;
	char day[16] = "";

	QWL_API_Feed(Rc_FilterId(rc_mode), rc_regions[rc_region][0], rc_offset, F);
	if (rc_mock && F->state == QWL_LADDER_READY && rc_offset == 0) {
		// examples on top of what came back: a copy, so the snapshot stays the
		// API's (made again only when that changes)
		static qwl_feed_t shown;
		if (shown.gen != F->gen || strcmp(shown.key, F->key)) {
			int n;
			shown = *F;
			rc_mock_report = F->count > 0 ? F->items[0].id : 0;
			n = Rc_Mock(shown.items, QWL_FEED_MAX);
			memcpy(shown.items + n, F->items, (QWL_FEED_MAX - n) * sizeof(F->items[0]));
			shown.count = min(QWL_FEED_MAX, F->count + n);
		}
		F = &shown;
	}
	UI_ScrollStep(&rc_scroll, dt);
	y0 = SUBNAV_BOTTOM + WP(22) - rc_scroll.pos;   // the modes are the sub-bar's; no page title (the top bar says RECENT)
	rc_name_n = 0;

	// what's shown, and the regions' dropdown on its right
	drop = Rect(x0 + w - RC_DROP_W, y0, RC_DROP_W, WP(34));
	e = HeaderIn(0, 0, 0.6f); old = PushAlpha(e);
	{
		qwl_text_t k = TLabel(WP(9), COL_FG_DIM);
		k.track = 0.3f;
		UI_TextBox(Rect(x0, y0, w - RC_DROP_W - WP(24), WP(34)), k, HA_LEFT, VA_MIDDLE, F->state != QWL_LADDER_READY ? "LOADING..."
		           : va("%s  -  %d MATCHES  -  NEWEST FIRST", Rc_FilterName(rc_mode), F->total));
	}
	PopAlpha(old);
	y = y0 + WP(66);

	if (F->state != QWL_LADDER_READY && !F->count) {
		qwl_text_t t = TLabel(WP(11), F->state == QWL_LADDER_FAILED ? COL_LOSS : COL_FG_DIM);
		t.track = 0.3f;
		UI_TextBox(Rect(x0, y + WP(60), w, 0), t, HA_CENTER, VA_TOP, F->state == QWL_LADDER_FAILED ? va("RECENT GAMES UNAVAILABLE  -  %s", F->error) : "LOADING MATCHES...");
		rc_scroll.max = 0;
		Rc_RegionDrop(drop);
		return;
	}
	if (!F->count) {
		UI_TextBox(Rect(x0, y + WP(40), w, 0), THead(WP(18), COL_FG_2), HA_CENTER, VA_TOP, "NO MATCHES HERE");
		UI_TextBox(Rect(x0, y + WP(70), w, 0), TBody(WP(12), COL_FG_DIM), HA_CENTER, VA_TOP,
		           rc_mode || rc_region ? "Nothing for these filters yet." : "No matches yet. Play one and it lands here.");
		rc_scroll.max = 0;
		Rc_RegionDrop(drop);
		return;
	}

	// day by day, a row a match
	for (i = 0; i < F->count; i++) {
		const qwl_feed_item_t *m = &F->items[i];
		float ce = RcIn(i);
		if (strcmp(day, FmtDate(m->when, "%Y%m%d"))) {
			// a new day: its name big, the date, a rule, how many games
			int n = 0, j;
			qwl_text_t dl = THead(WP(26), COL_WHITE), dd = TLabel(WP(9.5f), COL_FG_DIM);
			const char *label = Rc_DayLabel(m->when), *cnt;
			float tx, cw2;
			strlcpy(day, FmtDate(m->when, "%Y%m%d"), sizeof(day));
			for (j = i; j < F->count && !strcmp(day, FmtDate(F->items[j].when, "%Y%m%d")); j++) n++;
			if (i) y += WP(18);
			dl.track = 0.06f; dd.track = 0.25f;
			if (strcmp(label, "TODAY")) dl.color = COL_FG;
			old = PushAlpha(ce);
			tx = x0 + UI_TextAt(x0, y, dl, label) + WP(16);
			tx += UI_TextAt(tx, y + UI_CapHeight(dl) - UI_CapHeight(dd), dd, FmtDate(m->when, "%B %d")) + WP(20);
			cnt = va("%d %s", n, n == 1 ? "GAME" : "GAMES");
			cw2 = UI_TextWidth(dd, cnt);
			UI_Pic(Rect(tx, y + UI_CapHeight(dl) / 2, x0 + w - cw2 - WP(20) - tx, 1), "line-fade", 0.45f);
			UI_TextAt(x0 + w - cw2, y + UI_CapHeight(dl) - UI_CapHeight(dd), dd, cnt);
			PopAlpha(old);
			y += UI_CapHeight(dl) + WP(20);
		}
		{
			float rh = Rc_RowH(m);
			if (y + rh > BAR_H && y < CH) {
				old = PushAlpha(ce);
				Rc_Row(Rect(x0, y + WP(14) * (1 - ce), w, rh), m, i);
				PopAlpha(old);
			}
			y += rh + WP(12);
		}
	}
	y += WP(16);

	// pages
	if (F->total > QWL_FEED_MAX || rc_offset > 0) {
		qwl_text_t pt = TLabel(WP(8.5f), COL_FG_DIM);
		qbool has_prev = rc_offset > 0, has_next = rc_offset + F->count < F->total;
		float bw = WP(110);
		pt.track = 0.3f;
		UI_TextAt(x0, y + WP(12), pt, va("SHOWING %d-%d OF %d MATCHES", rc_offset + 1, rc_offset + F->count, F->total));
		old = PushAlpha(has_prev ? 1.0f : 0.3f);
		qwl_ui.inert = !has_prev;   // the end of the line: shown, not pressable
		UI_Button(HIT_RC_PREV, Rect(x0 + w - 2 * bw - WP(8), y, bw, WP(36)), BTN_MUTED, "PREV", 0);
		PopAlpha(old);
		old = PushAlpha(has_next ? 1.0f : 0.3f);
		qwl_ui.inert = !has_next;
		UI_Button(HIT_RC_NEXT, Rect(x0 + w - bw, y, bw, WP(36)), BTN_MUTED, "NEXT", 0);
		qwl_ui.inert = false;
		PopAlpha(old);
		y += WP(56);
	}

	rc_scroll.max = max(0.0f, y + rc_scroll.pos - PAGE_BOTTOM);
	Draw_ScrollShade(&rc_scroll, 0, CW);
	Rc_RegionDrop(drop);
}

static void Recent_Enter(void)
{
	rc_t0 = UI_Now();
	UI_ScrollReset(&rc_scroll);
}

static qbool Recent_Click(int id)
{
	if (id >= HIT_RC_CARD0 && id <= HIT_RC_CARD_LAST) MatchReport_Open(rc_card_id[id - HIT_RC_CARD0] > 0 ? rc_card_id[id - HIT_RC_CARD0] : rc_mock_report);   // an example has none of its own: the newest real one
	else if (id >= HIT_RC_NAME0 && id <= HIT_RC_NAME_LAST) Profile_Open(rc_names[id - HIT_RC_NAME0]);
	else if (id == HIT_RC_REGION) { rc_drop = !rc_drop; UI_Sound(QWL_SND_TICK); }
	else if (id > HIT_RC_REGION && id < HIT_RC_REGION_LAST) { rc_drop = false; Rc_Filter(rc_mode, id - HIT_RC_REGION - 1, 0); }
	else if (id == HIT_RC_REGION_LAST) rc_drop = false;   // outside it
	else if (id == HIT_RC_PREV) Rc_Filter(rc_mode, rc_region, rc_offset - QWL_FEED_MAX);
	else if (id == HIT_RC_NEXT) Rc_Filter(rc_mode, rc_region, rc_offset + QWL_FEED_MAX);
	else return false;
	return true;
}

static qbool Recent_Key(int key, wchar unichar)
{
	if (rc_drop && key == K_ESCAPE) { rc_drop = false; return true; }
	if (key == K_LEFTARROW || key == K_RIGHTARROW) {
		Rc_Filter((rc_mode + (key == K_RIGHTARROW ? 1 : 7)) % 8, rc_region, 0);
		return true;
	}
	return false;
}

static void Recent_Hover(int id)
{
	if (id >= HIT_RC_NAME0 && id <= HIT_RC_NAME_LAST) Prefetch_Player(rc_names[id - HIT_RC_NAME0]);
}

static void Recent_Prefetch(void)
{
	static qwl_feed_t f;
	QWL_API_Feed(Rc_FilterId(rc_mode), rc_regions[rc_region][0], rc_offset, &f);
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
	Rc_Filter(i, rc_region, 0);
}

static const qwl_navtabs_t recent_subnav = { Recent_ModeLabel, RC_MODES, Recent_ModeNow, Recent_Mode };

const qwl_page_t page_recent = { .draw = Draw_Recent, .enter = Recent_Enter, .click = Recent_Click, .key = Recent_Key,
                                 .scroll = &rc_scroll, .hover = Recent_Hover, .prefetch = Recent_Prefetch, .command = Recent_Command,
                                 .persist = Recent_Persist, .subnav = &recent_subnav };

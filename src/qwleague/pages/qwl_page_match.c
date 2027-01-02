/*
QWLeague screen — MATCH REPORT: a place stepped into, its tabs in the top bar
— SUMMARY (the players and their ranks as it left them,
the maps with their scoreboards), MAP BY MAP (each map's card and its table;
a single map has none), OVERALL (the whole game: the player of the match,
the sides set against each other, everyone's totals), COMMENTS (the
website's thread on it) — under one head: the verdict and the score. Here: the page and what its files share
(qwl_page_match.h).
*/

#include "qwl_page_match.h"
#include "qwl_clip.h"

#define MR_POTG_LIVE 900   // seconds after a match its play of the game may still change (its demos coming in)

static int          mr_id = 0;
static qwl_tab_t    mr_return = TAB_PROFILE;   // where back goes
static int          mr_tab = MR_SUMMARY;
static qwl_scroll_t mr_scroll;
TRANSIENT static qwl_matchrep_t mr_snap;       // the open report (QWL_API_MatchReport copies into it when it changes)
TRANSIENT static qwl_highlights_t mr_hl;       // its play of the game (MatchRep_Potg)...
TRANSIENT static int    mr_hl_for;             // ...the session it was asked of
TRANSIENT static double mr_tab_t0;             // the open tab's arrival
TRANSIENT static int    mr_maps = 2;           // the open report's maps (one: no MAP BY MAP)
TRANSIENT static int    mr_goto = -1;          // MAP BY MAP: the map to scroll to once it's laid out (SUMMARY's map pressed), -1 none
TRANSIENT static char   mr_me[40];             // who's signed in, this frame (MrIsMe)
TRANSIENT static char   mr_name_buf[MR_NAMES][QWL_NAME_LEN];
TRANSIENT static qwl_names_t mr_names = { "pressable names (MR_NAMES)", HIT_MRNAME0, MR_NAMES, mr_name_buf, 0 };   // pressable names -> who (numbered afresh each frame)
TRANSIENT static int    mr_row_n;                 // this frame's table rows
static const char *mr_tab_names[MR_TABS] = { "SUMMARY", "MAP BY MAP", "OVERALL", "COMMENTS" };

void MatchReport_Open(int id)
{
	if (id <= 0) return;
	mr_id = id;
	mr_tab = MR_SUMMARY;
	mr_tab_t0 = UI_Now();
	mr_goto = -1;
	UI_ScrollReset(&mr_scroll);
	if (tab != TAB_MATCH) mr_return = tab;
	if (tab == TAB_MATCH) {   // report to report: in place, arriving again
		qwl_page_t0 = UI_Now();
		Sound_Play(QWL_SND_TICK);
		Sound_Play(QWL_SND_WHOOSH);
	}
	else Page_Go(TAB_MATCH);
}

// Opened from elsewhere (Page_Open): `arg` the report's id, "<id> comments"
// on its thread.
static void MatchReport_OpenAt(const char *arg)
{
	const char *at = strchr(arg, ' ');
	int id;
	if (!QWL_ParseInt(arg, 1, INT_MAX, &id)) return;
	MatchReport_Open(id);
	if (at && !strcmp(at + 1, "comments")) mr_tab = MR_COMMENTS;
}

static void MatchRep_Back(void)
{
	Page_Go(mr_return == TAB_MATCH ? TAB_PROFILE : mr_return);
}

static void MatchRep_Tab(int t)
{
	t = bound(0, t, MR_TABS - 1);
	mr_goto = -1;   // (a map pressed sets it after)
	if (t == mr_tab) return;
	MrComments_Leave();
	mr_tab = t;
	mr_tab_t0 = UI_Now();
	UI_ScrollReset(&mr_scroll);
	Sound_Play(QWL_SND_TICK);
}

float MrIn(int i, float step, float dur)
{
	return Stagger(ViewClock(mr_tab_t0), i, step, dur);
}

// ---------------------------------------------------------------------------
// names and rows

int MrNameHit(const char *username)
{
	return Names_Hit(&mr_names, username);
}

int MrRowHit(void)
{
	if (mr_row_n >= MR_ROWS) {
		QWL_TableFull("scoreboard rows (MR_ROWS)", MR_ROWS);
		return -1;
	}
	return HIT_MRROW0 + mr_row_n++;
}

// A name that opens its player's profile (when it belongs to an account):
// the accent under the pointer, a line under it.
float Draw_MrName(float x, float y, qwl_text_t t, const char *label, const char *username, float max_w)
{
	int hit = MrNameHit(username);
	float w;
	t.upper = false;   // (a nickname: as they wrote it)
	label = QwPlain(label);   // a nick dressed in QW characters, readable in our font
	w = UI_TextWidth(t, label);
	w = min(w, max_w);
	if (hit >= 0) {
		qbool hot = UI_Hover() == hit;
		if (hot) t.color = COL_ACCENT_HOT;
		UI_Region(hit, Rect(x - 4, y - 4, w + 8, UI_CapHeight(t) + 8));
		if (hot) UI_Fill(Rect(x, y + UI_CapHeight(t) + 3, w, 1), COL_ACCENT_HOT);
	}
	UI_TextFit(x, y, t, max_w, label);
	return w;
}

qbool MrIsMe(const qwl_mr_player_t *p)
{
	return p->username[0] && !strcasecmp(p->username, mr_me);
}

const char *MrWho(const qwl_mr_player_t *p)
{
	return p->username[0] ? p->username : p->name;
}

const char *MrTeamLabel(const qwl_matchrep_t *M, int t)
{
	static char buf[2][24];
	char *o = buf[t == 2];
	if (M->clans && M->clan[t - 1].tag[0]) strlcpy(o, UI_Upper(M->clan[t - 1].tag), sizeof(buf[0]));   // (a-z up: its QW bytes kept)
	else if (M->team_name[t - 1][0]) strlcpy(o, UI_Upper(M->team_name[t - 1]), sizeof(buf[0]));
	else snprintf(o, sizeof(buf[0]), "TEAM %d", t);
	return o;
}

// A section's title (the profile's: Draw_SectionTitle), a hint at its right;
// returns where what it heads starts.
float MrHeading(float x, float y, float w, const char *title, const char *hint)
{
	Draw_SectionTitle(x, y, w, MR_TITLE_H - WP(10), title, hint);
	return y + MR_TITLE_H;
}

const char *MrSideLabel(const qwl_matchrep_t *M, int t)
{
	int i;
	if (!M->team_mode) for (i = 0; i < M->player_count; i++) if (M->players[i].team == t) return QwPlain(MrWho(&M->players[i]));
	return MrTeamLabel(M, t);
}

// A side's colours: its clan's kit when it's a prac's or a fixture's and both
// clans have one that differ, else red / blue (SideLightOf / SideSwatchOf, as
// RECENT GAMES reads them and the web's report does).
color_t MrLight(const qwl_matchrep_t *M, int t, int a)
{
	return SideLightOf(M->clans, M->clan[0].topcolor, M->clan[1].topcolor, t, a);
}

color_t MrSwatch(const qwl_matchrep_t *M, int t, int a)
{
	return SideSwatchOf(M->clans, M->clan[0].topcolor, M->clan[1].topcolor, t, a);
}

// ---------------------------------------------------------------------------
// figures

float MrStat(const qwl_mr_player_t *p, int c)
{
	switch (c) {
		case MC_QWLR: return p->rating;
		case MC_EFF:  return p->frags + p->deaths > 0 ? 100.0f * p->frags / (p->frags + p->deaths) : 0;
		case MC_F:    return (float)p->frags;
		case MC_D:    return (float)p->deaths;
		case MC_S:    return (float)p->suicides;
		case MC_TK:   return (float)p->tk;
		case MC_GVN:  return (float)p->given;
		case MC_TKN:  return (float)p->taken;
		case MC_EW:   return (float)p->ew;
		case MC_YA:   return (float)p->ya;
		case MC_RA:   return (float)p->ra;
		case MC_MH:   return (float)p->mh;
		case MC_SG:   return p->sg_a ? 100.0f * p->sg_h / p->sg_a : 0;
		case MC_LG:   return p->lg_a ? 100.0f * p->lg_h / p->lg_a : 0;
		case MC_RLT:  return (float)p->rl_t;
		case MC_RLK:  return (float)p->kills[QWL_WEAPON_RL];
		case MC_RLD:  return (float)p->rl_d;
		case MC_Q:    return (float)p->quad;
		case MC_P:    return (float)p->pent;
		default:      return (float)p->ring;
	}
}

const char *MrFmt(const qwl_mr_player_t *p, int c)
{
	float v = MrStat(p, c);
	switch (c) {
		case MC_QWLR: return p->rating >= 0 ? va("%.2f", v) : "-";
		case MC_EFF: return va("%.1f%%", v);
		case MC_GVN: case MC_TKN: case MC_EW: return FmtK((int)v);
		case MC_SG: return p->sg_a ? va("%d%%", (int)(v + 0.5f)) : "-";
		case MC_LG: return p->lg_a ? va("%d%%", (int)(v + 0.5f)) : "-";
		default: return va("%d", (int)v);
	}
}

void MrAddLine(qwl_mr_player_t *o, const qwl_mr_player_t *p)
{
	int k;
	o->frags += p->frags; o->deaths += p->deaths; o->suicides += p->suicides; o->tk += p->tk;
	o->given += p->given; o->taken += p->taken; o->ew += p->ew;
	o->ya += p->ya; o->ra += p->ra; o->mh += p->mh;
	o->sg_h += p->sg_h; o->sg_a += p->sg_a; o->lg_h += p->lg_h; o->lg_a += p->lg_a;
	o->rl_t += p->rl_t; o->rl_d += p->rl_d;
	for (k = 0; k < QWL_WEAPONS; k++) o->kills[k] += p->kills[k];
	o->quad += p->quad; o->pent += p->pent; o->ring += p->ring;
}

// Where p sits in the series' everyone (s): found by who they are, or first
// seen, added with who they are and their figures from nothing; -1 when the
// table's full.
static int MrSeriesSeat(qwl_mr_map_t *s, const qwl_mr_player_t *p)
{
	qwl_mr_player_t *q;
	int j;
	for (j = 0; j < s->player_count; j++) if (!strcasecmp(MrWho(&s->players[j]), MrWho(p))) return j;
	if (j >= QWL_MR_PLAYERS) {
		QWL_TableFull("a series' players (QWL_MR_PLAYERS)", QWL_MR_PLAYERS);
		return -1;
	}
	q = &s->players[s->player_count++];
	strlcpy(q->name, p->name, sizeof(q->name));
	strlcpy(q->username, p->username, sizeof(q->username));
	strlcpy(q->avatar, p->avatar, sizeof(q->avatar));
	strlcpy(q->frame, p->frame, sizeof(q->frame));
	strlcpy(q->cover, p->cover, sizeof(q->cover));
	q->team = p->team;
	return j;
}

// The series as one map: everyone who played any of it on the side they
// played (the report's own list is its last map's, a bot there sideless),
// their lines added up, their rating the mean of their maps' (the brain's rule
// for the series' awards), their points and placement from the report's list;
// and each side's lines added up. Built once a snapshot (its id and gen), not
// a frame.
const qwl_mr_series_t *MrSeries(const qwl_matchrep_t *M)
{
	TRANSIENT static qwl_mr_series_t cache;
	TRANSIENT static int cache_id = -1, cache_gen = -1;
	qwl_mr_map_t *s = &cache.all;
	float rs[QWL_MR_PLAYERS] = { 0 };
	int rn[QWL_MR_PLAYERS] = { 0 }, i, k, j;
	if (M->id == cache_id && M->gen == cache_gen) return &cache;
	cache_id = M->id;
	cache_gen = M->gen;
	memset(&cache, 0, sizeof(cache));
	for (i = 0; i < M->map_count; i++) {
		const qwl_mr_map_t *m = &M->maps[i];
		s->duration += m->duration;
		for (k = 0; k < m->player_count; k++) {
			const qwl_mr_player_t *p = &m->players[k];
			MrAddLine(&cache.side[p->team], p);   // (0..2: the parser's QWLA_JSide)
			j = MrSeriesSeat(s, p);
			if (j < 0) continue;
			MrAddLine(&s->players[j], p);
			if (p->rating >= 0) { rs[j] += p->rating; rn[j]++; }
		}
	}
	for (j = 0; j < s->player_count; j++) {
		qwl_mr_player_t *q = &s->players[j];
		q->rating = rn[j] ? rs[j] / rn[j] : -1;
		for (i = 0; i < M->player_count; i++) {
			const qwl_mr_player_t *p = &M->players[i];
			if (strcasecmp(MrWho(p), MrWho(q))) continue;
			q->elo_before = p->elo_before;
			q->elo_after = p->elo_after;
			q->ranked = p->ranked;
			q->placement_done = p->placement_done;
			if (!q->avatar[0]) strlcpy(q->avatar, p->avatar, sizeof(q->avatar));
		}
	}
	return &cache;
}

// A map's shot with its board on it (Draw_MapShot, Draw_ShotBoard): the sides'
// totals over the players in a team game, the board centred; its name along
// the top unless what it's on names the map.
static void MrBoard(const qwl_matchrep_t *M, const qwl_mr_map_t *m, qwl_shotboard_t *b, qwl_shotline_t *lines)
{
	int k, n = min(m->player_count, QWL_MR_PLAYERS);
	for (k = 0; k < n; k++) {
		lines[k].who = MrWho(&m->players[k]);
		lines[k].username = m->players[k].username;
		lines[k].frags = m->players[k].frags;
		lines[k].team = m->players[k].team;
	}
	ShotBoard_Init(b, lines, n, m->t1, m->t2, m->winner_team, M->team_mode, MrNameHit);
	ShotBoard_Sides(b, MrTeamLabel(M, 1), MrTeamLabel(M, 2), M->clans ? M->clan : NULL);
}

float MrShotH(const qwl_matchrep_t *M, const qwl_mr_map_t *m, float w)
{
	qwl_shotline_t lines[QWL_MR_PLAYERS];
	qwl_shotboard_t b;
	float board;
	MrBoard(M, m, &b, lines);
	board = SHOT_TOP + ShotBoardH(&b) + WP(24);
	return max(w / SHOT_ASPECT, board);
}

void Draw_MrShot(qwl_rect_t c, const qwl_matchrep_t *M, const qwl_mr_map_t *m, qbool named)
{
	qwl_shotline_t lines[QWL_MR_PLAYERS];
	qwl_shotboard_t b;
	MrBoard(M, m, &b, lines);
	Draw_MapShot(c, m->map, named ? UI_Upper(m->map) : NULL);
	Draw_ShotBoard(c, &b, true);
}

// ---------------------------------------------------------------------------
// its play of the game

static qbool MatchRep_JustPlayed(const qwl_matchrep_t *M)
{
	return (double)time(NULL) - M->received_at < MR_POTG_LIVE;
}

// The series' play of the game, asked after: till it's final when the match
// was just played, once for an older one (a map whose demo never came keeps
// that one from ever being final).
static void MatchRep_Potg(const qwl_matchrep_t *M)
{
	if (mr_hl_for == M->session_id && mr_hl.state == QWL_LADDER_READY && (mr_hl.final || !MatchRep_JustPlayed(M))) return;
	mr_hl_for = M->session_id;
	QWL_API_SessionHighlights(M->session_id, &mr_hl);
}

qbool MrPotgThere(void)
{
	if (mr_hl.state != QWL_LADDER_READY || !mr_hl.potg || mr_hl_for != mr_snap.session_id) return false;
	return mr_hl.final || !MatchRep_JustPlayed(&mr_snap);   // (one that may still change: not yet)
}

// Watched again, as a replay: the same stretch as at the match's end
// (QWL_HL_LEAD, QWL_HL_TAIL; to whole seconds), through its player's eyes.
static void MatchRep_WatchPotg(void)
{
	qwl_clip_t c;
	int i;
	if (!MrPotgThere()) return;
	memset(&c, 0, sizeof(c));
	c.match_id = mr_hl.match_id;
	c.start_s = (int)floorf(max(0.0f, mr_hl.start - QWL_HL_LEAD));   // (within hours: the parser's)
	c.end_s = (int)ceilf(mr_hl.end + QWL_HL_TAIL);
	c.has_demo = true;
	for (i = 0; i < mr_snap.map_count; i++) if (mr_snap.maps[i].match_id == c.match_id) strlcpy(c.map, mr_snap.maps[i].map, sizeof(c.map));
	strlcpy(c.mode, mr_snap.mode, sizeof(c.mode));
	strlcpy(c.title, "PLAY OF THE GAME", sizeof(c.title));
	strlcpy(c.perspective, mr_hl.player, sizeof(c.perspective));
	QWL_Clip_Play(&c);
	Sound_Play(QWL_SND_CONFIRM);
}

// ---------------------------------------------------------------------------
// the page

// The report: the head, then the open tab's content under it.
static void Draw_MatchReport(float dt)
{
	const qwl_matchrep_t *M = &mr_snap;
	float w = WP(PROF_W), x0 = (CW - w) / 2, y, goto_at = -1;
	int i;

	Names_Reset(&mr_names);
	mr_row_n = 0;
	strlcpy(mr_me, Me_Now()->username, sizeof(mr_me));   // (once a frame: MrIsMe reads it)
	QWL_API_MatchReport(mr_id, &mr_snap);
	UI_ScrollStep(&mr_scroll, dt);

	if (M->state != QWL_LADDER_READY) {
		qwl_rect_t r = Rect(x0, BAR_H + WP(42) - mr_scroll.pos, w, FETCH_PANEL_H);
		UI_Box(r, COL_ROW);
		Draw_Fetch(r, M->state, "THE MATCH REPORT", M->error);
		mr_scroll.max = 0;
		return;
	}
	mr_maps = M->map_count;
	MatchRep_Potg(M);

	y = Draw_MrHero(x0, w, M, BAR_H - mr_scroll.pos) + WP(28);
	if (mr_tab == MR_SUMMARY) y = Draw_MrSummary(x0, y, w, M);
	else if (mr_tab == MR_COMMENTS) y = Draw_MrComments(x0, y, w, mr_id);
	else if (mr_tab == MR_OVERALL || M->map_count < 2) y = Draw_MrStats(x0, y, w, M);
	else for (i = 0; i < M->map_count + M->unplayed_count; i++) {   // MAP BY MAP, the maps never needed after: below the screen, only measured
		qbool played = i < M->map_count;
		if (i == mr_goto) goto_at = mr_scroll.pos + y - (BAR_H + WP(16));   // where it's at the top, just under the bar
		if (y > CH + WP(40)) y += played ? MrMapH(M, i) : MrUnplayedH();
		else y = played ? Draw_MrMap(x0, y, w, M, i, MrIn(i * 2, 0.08f, 0.7f)) : Draw_MrUnplayed(x0, y, w, M, i - M->map_count, MrIn(i * 2, 0.08f, 0.7f));
		y += WP(40);
	}
	mr_scroll.max = max(0.0f, y + mr_scroll.pos + WP(10) - PAGE_BOTTOM);
	if (goto_at >= 0) { mr_scroll.to = bound(0, goto_at, mr_scroll.max); mr_goto = -1; }   // (eased there)
	Draw_ScrollShade(&mr_scroll, 0, CW);
}

// A map's replay, watched here: the whole map, through your own eyes when you
// played it, else its MVP's.
static void MatchRep_Watch(int mi)
{
	const qwl_mr_map_t *m = &mr_snap.maps[mi];
	qwl_clip_t c;
	int k, pov = -1;
	if (mi >= mr_snap.map_count || !m->has_demo) return;
	memset(&c, 0, sizeof(c));
	c.match_id = m->match_id;
	c.end_s = m->duration > 0 ? m->duration : 600;
	c.has_demo = true;
	strlcpy(c.map, m->map, sizeof(c.map));
	strlcpy(c.mode, mr_snap.mode, sizeof(c.mode));
	snprintf(c.title, sizeof(c.title), "%s  -  game %d", m->map, mi + 1);
	for (k = 0; k < m->player_count && pov < 0; k++) if (MrIsMe(&m->players[k])) pov = k;
	for (k = 0; k < m->player_count && pov < 0; k++) if (m->mvp[0] && !strcasecmp(MrWho(&m->players[k]), m->mvp)) pov = k;
	strlcpy(c.perspective, m->players[max(pov, 0)].name, sizeof(c.perspective));
	QWL_Clip_Play(&c);
	Sound_Play(QWL_SND_CONFIRM);
}

static qbool MatchRep_Click(int id)
{
	if (MrComments_Click(id)) return true;   // (any other press lets go of its field)
	if (Names_Get(&mr_names, id)) Profile_Open(Names_Get(&mr_names, id));
	else if (id >= HIT_MRWATCH0 && id <= HIT_MRWATCH_LAST) MatchRep_Watch(id - HIT_MRWATCH0);
	else if (id == HIT_MRPOTG) MatchRep_WatchPotg();
	else if (id >= HIT_MRMAP0 && id <= HIT_MRMAP_LAST) { MatchRep_Tab(MR_BYMAP); mr_goto = id - HIT_MRMAP0; }   // ...scrolled to it
	else return false;
	return true;
}

static qbool MatchRep_Key(int key, wchar unichar)
{
	return mr_tab == MR_COMMENTS && MrComments_Key(key, unichar);
}

static void MatchRep_Hover(int id)
{
	Prefetch_Player(Names_Get(&mr_names, id));   // (NULL, not a name: nothing)
}

// qwl_match <id>: a match report; qwl_mock_comments: its made-up thread
static qbool MatchRep_Command(const char *name)
{
	if (MrComments_Command(name)) return true;
	if (strcmp(name, "qwl_match")) return false;
	if (Cmd_Argc() > 1) MatchReport_Open(atoi(Cmd_Argv(1)));
	return true;
}

static void MatchRep_Persist(qwl_persist_t *p)
{
	PERSIST(p, mr_id);
	PERSIST(p, mr_return);
	PERSIST(p, mr_tab);
	PERSIST(p, mr_scroll);
}

// Its tabs, in the top bar. A single map has no MAP BY MAP: the ones after
// it move up a place.
static int MatchRep_TabAt(int i)
{
	return mr_maps < 2 && i >= MR_BYMAP ? i + 1 : i;
}

static const char *MatchRep_TabLabel(int i)
{
	return MatchRep_TabAt(i) < MR_TABS ? mr_tab_names[MatchRep_TabAt(i)] : NULL;
}

static int MatchRep_TabNow(void)
{
	return mr_maps < 2 && mr_tab >= MR_BYMAP ? max(MR_BYMAP, mr_tab - 1) : mr_tab;   // (MAP BY MAP itself, a single map: OVERALL drawn)
}

static void MatchRep_TabPick(int i)
{
	MatchRep_Tab(MatchRep_TabAt(i));
}

// COMMENTS' count, in a bubble after it.
static int MatchRep_TabBadge(int i)
{
	return MatchRep_TabAt(i) == MR_COMMENTS ? MrComments_Count(mr_id) : 0;
}

static const qwl_navtabs_t match_topnav = { .label = MatchRep_TabLabel, .count = MR_TABS,
                                            .selected = MatchRep_TabNow, .pick = MatchRep_TabPick, .badge = MatchRep_TabBadge };

const qwl_page_t page_match = { .draw = Draw_MatchReport, .open = MatchReport_OpenAt, .click = MatchRep_Click, .key = MatchRep_Key,
                                .scroll = &mr_scroll,
                                .hover = MatchRep_Hover, .command = MatchRep_Command, .persist = MatchRep_Persist,
                                .topnav = &match_topnav, .back = MatchRep_Back };

/*
QWLeague screen — MATCH REPORT: versus hero, awards, maps and scoreboards.
Here: the page and what its files share; the hero and the maps beside it
(qwl_page_match.h).
*/

#include "qwl_page_match.h"


// shared with the page's files (qwl_page_match.h)
qwl_tab_t  mr_return = TAB_PROFILE;          // where BACK goes
TRANSIENT qwl_clip_t mr_watch[QWL_MR_MAPS];            // a map's demo, as a clip
TRANSIENT char       mr_hub[QWL_MR_MAPS][200];         // a map's page on the demo hub

static int          mr_id = 0;
static qwl_scroll_t mr_scroll;
TRANSIENT static char         mr_names[MR_NAMES][40];   // pressable names -> who

const unsigned mr_team_glow[3] = { 0x8a8f9a, 0xe0342a, 0x4b5cff };   // light per team (1 red, 2 blue)
const unsigned mr_team_chip[3] = { 0x45454f, 0x600000, 0x363692 };   // the scoreboard's swatches

void MatchReport_Open(int id)
{
	if (id <= 0) return;
	mr_id = id;
	UI_ScrollReset(&mr_scroll);
	if (tab != TAB_MATCH) mr_return = tab;
	if (tab == TAB_MATCH) {   // report to report: in place, arriving again
		page_t0 = UI_Now();
		UI_Sound(QWL_SND_TICK);
		UI_Sound(QWL_SND_WHOOSH);
	}
	else Page_Go(TAB_MATCH);
}

static void MatchReport_Back(void)
{
	Page_Go(mr_return == TAB_MATCH ? TAB_PROFILE : mr_return);
}

TRANSIENT static int mr_name_n;   // reset each frame: the same name gets the same slot
TRANSIENT int mr_row_n;    // scoreboard rows, numbered across every table

int MrName(const char *who)
{
	int n = mr_name_n;
	mr_name_n = (mr_name_n + 1) % MR_NAMES;
	strlcpy(mr_names[n], who, sizeof(mr_names[0]));
	return n;
}

// A name that opens its player's profile (when it belongs to an account).
float Draw_MrName(float x, float y, qwl_text_t t, const char *label, const char *username, float max_w, qbool center)
{
	float w = min(UI_TextWidth(t, label), max_w);
	if (center) x -= w / 2;
	if (username && username[0]) {
		int slot = MrName(username);
		qbool hot = UI_Hover() == HIT_MRNAME0 + slot;
		if (hot) t.color = COL_ACCENT_HOT;
		UI_Region(HIT_MRNAME0 + slot, Rect(x - 4, y - 4, w + 8, UI_CapHeight(t) + 8));
		if (hot) UI_Fill(Rect(x, y + UI_CapHeight(t) + 3, w, 1), COL_ACCENT_HOT);
	}
	UI_TextFit(x, y, t, max_w, label);
	return w;
}


qbool MrIsMe(const qwl_mr_player_t *p)
{
	qwl_me_t me = QWL_API_Me();
	return p->username[0] && !strcasecmp(p->username, me.username);
}

const char *MrTeamLabel(const qwl_matchrep_t *M, int t)
{
	static char buf[2][24];
	char *o = buf[t == 2];
	if (M->team_name[t - 1][0]) strlcpy(o, UI_Upper(M->team_name[t - 1]), sizeof(buf[0]));
	else snprintf(o, sizeof(buf[0]), "TEAM %d", t);
	return o;
}

// One side's lineup, Overwatch's end-of-match way: the players as tall cards
// (cover, frame, portrait, name) in a row facing the middle, their team's
// name and light over them, each card's points moved under it; the winners'
// cards edged in gold, the losers' a little dimmed. It slides in from its edge.
static void Draw_MatchReport(float dt)
{
	static qwl_matchrep_t snap;
	qwl_matchrep_t *M = &snap;
	float w = WP(PROF_W), x0 = (CW - w) / 2, y0, y;
	int i;

	mr_name_n = mr_row_n = 0;
	QWL_API_MatchReport(mr_id, M);
	UI_ScrollStep(&mr_scroll, dt);
	y0 = BAR_H + WP(22) - mr_scroll.pos;

	if (M->state != QWL_LADDER_READY) {
		qwl_text_t t = TLabel(WP(12), M->state == QWL_LADDER_FAILED ? COL_LOSS : COL_FG_DIM);
		t.track = 0.3f;
		UI_BackLink(HIT_MRBACK, x0, y0 - WP(6), WP(30), va("BACK TO %s", mr_return == TAB_PROFILE && prof_user[0] ? prof_user : qwl_tab_name[mr_return]));
		y = y0 + WP(40);
		UI_NineSlice(Rect(x0, y, w, WP(300)), WP(14), "rr-surface-grad", 1.0f);
		UI_TextBox(Rect(x0, y, w, WP(300)), t, HA_CENTER, VA_MIDDLE, M->state == QWL_LADDER_FAILED ? va("MATCH REPORT UNAVAILABLE  -  %s", M->error) : "LOADING MATCH REPORT...");
		mr_scroll.max = 0;
		return;
	}

	// the report scrolls on under the hero, which is drawn over it
	y = BAR_H + MR_HERO_H + WP(24) - mr_scroll.pos;
	y = Draw_MrStrip(x0, y, w, M) + WP(20);
	if (M->team_mode && M->potm_count) y = Draw_MrAward(x0, y, w, M) + WP(36);   // team games only: a duel's winner is its MVP
	else y += WP(16);
	for (i = 0; i < M->map_count; i++) {
		float e = HeaderIn(3 + i * 2, 0.08f, 0.7f);
		if (y > CH + WP(40)) { y += WP(40) + MrMapHeadH(M, &M->maps[i]) + WP(14) + WP(52) + (M->maps[i].player_count + (M->team_mode ? 2 : 0)) * WP(36) + WP(6) + WP(40); continue; }
		y = Draw_MrMap(x0, y, w, M, i, e) + WP(14);
		y = Draw_MrTable(x0, y, w, &M->maps[i], M->team_mode, M, HeaderIn(4 + i * 2, 0.08f, 0.7f)) + WP(40);
	}
	Draw_MrHero(x0, w, M, mr_scroll.pos);
	mr_scroll.max = max(0.0f, y + mr_scroll.pos + WP(10) - PAGE_BOTTOM);
	Draw_ScrollShade(&mr_scroll, 0, CW);
}

// ---------------------------------------------------------------------------
// the page

static qbool Match_Click(int id)
{
	if (id >= HIT_MRNAME0 && id <= HIT_MRNAME_LAST) Profile_Open(mr_names[id - HIT_MRNAME0]);
	else if (id >= HIT_MRWATCH0 && id <= HIT_MRWATCH4) { QWL_Clip_Play(&mr_watch[id - HIT_MRWATCH0]); UI_Sound(QWL_SND_CONFIRM); }
	else if (id >= HIT_MRHUB0 && id <= HIT_MRHUB4) { if (mr_hub[id - HIT_MRHUB0][0]) QWL_API_OpenURL(mr_hub[id - HIT_MRHUB0]); UI_Sound(QWL_SND_TICK); }
	else if (id == HIT_MRBACK) MatchReport_Back();
	else if (id == HIT_MRWEB) { QWL_API_OpenSite(va("/matchreport/%d", mr_id)); UI_Sound(QWL_SND_TICK); }
	else if (id == HIT_MRBAND) { /* the hero's ground: nothing under it */ }
	else return false;
	return true;
}

static qbool Match_Key(int key, wchar unichar)
{
	if (key == K_ESCAPE || key == K_BACKSPACE) { MatchReport_Back(); return true; }
	return false;
}

static void Match_Hover(int id)
{
	if (id >= HIT_MRNAME0 && id <= HIT_MRNAME_LAST) Prefetch_Player(mr_names[id - HIT_MRNAME0]);
}

// qwl_match <id>: a match report
static qbool Match_Command(const char *name)
{
	if (strcmp(name, "qwl_match")) return false;
	if (Cmd_Argc() > 1) MatchReport_Open(atoi(Cmd_Argv(1)));
	return true;
}

static void Match_Persist(qwl_persist_t *p)
{
	PERSIST(p, mr_id);
	PERSIST(p, mr_return);
	PERSIST(p, mr_scroll);
}

const qwl_page_t page_match = { .draw = Draw_MatchReport, .click = Match_Click, .key = Match_Key, .scroll = &mr_scroll,
                                .hover = Match_Hover, .command = Match_Command, .persist = Match_Persist };

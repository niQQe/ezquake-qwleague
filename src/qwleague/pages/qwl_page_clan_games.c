/*
QWLeague screen — a clan's PAST GAMES (its tournament series and its pracs),
SCHEDULED (what it has coming) and ACHIEVEMENTS. The rest of a clan's page:
qwl_page_clan.c; what they share: qwl_page_clans.h.
*/

#include "qwl_menu.h"

#include "qwl_page_clans.h"

#define CG_AT        0.3f     // the tab's content coming in from this far into the page's clock
#define CG_ROW_H     WP(64)   // a game a row: this tall, this far apart...
#define CG_ROW_GAP   WP(8)
#define CG_PAD       WP(14)   // ...its parts this far in...
#define CG_BADGE_W   WP(54)   // ...its result (W / L / -) a tile at its left this wide (SCHEDULED: its date's)...
#define CG_BANNER_W  WP(36)   // ...the other side's banner beside it...
#define CG_NAME_PX   WP(17)   // ...their name this big, what it was under it this big...
#define CG_SUB_PX    WP(10)
#define CG_SCORE_W   WP(110)  // ...the maps won - lost at its right, in this much
#define CG_SCORE_PX  WP(24)
#define CG_CHIP_H    WP(34)   // OFFICIAL / PRACS: the chips this tall, their words this big
#define CG_CHIP_PX   WP(11)
#define CG_PAGE      20       // PAST GAMES a page at a time: this many more
#define CG_MORE_W    WP(220)
#define CG_MORE_H    WP(40)
#define CG_CANCEL_W  WP(110)  // SCHEDULED: a game's CANCEL

TRANSIENT static int cg_kind;                 // PAST GAMES' list (qwl_cgames_kind_t)...
TRANSIENT static int cg_limit = CG_PAGE;      // ...its newest this many asked for
TRANSIENT static qwl_cgames_t    cg_games;
TRANSIENT static qwl_cupcoming_t cg_next;
TRANSIENT static qwl_glide_t     cg_glide;    // (the chips' light, gliding)
TRANSIENT static char            cg_mode[8];  // the open clan's mode (a side's clan opened in it)

void ClanGames_Reset(void)
{
	cg_kind = QWL_CGAMES_OFFICIAL;
	cg_limit = CG_PAGE;
}

// A section's title (the profile's) across r (its top), e of the way in.
// Where what's under it starts.
static float CG_Section(qwl_rect_t r, const char *title, const char *hint, float e)
{
	float o = PushAlpha(e);
	Draw_SectionTitle(r.x - 20 * (1 - e), r.y, r.w, SECTION_TITLE_H, title, hint);
	PopAlpha(o);
	return r.y + SECTION_TITLE_H + CG_ROW_GAP;
}

// A row's other side at x, from its left, in the row r: their banner, their
// name (pressable: their clan, region id), `sub` under it. Where it ends.
static float CG_Side(qwl_rect_t r, float x, const qwl_cfoe_t *f, const char *sub, int id)
{
	qwl_text_t nt = THead(CG_NAME_PX, UI_Hover() == id ? COL_ACCENT_HOT : COL_WHITE), st = TLabel(CG_SUB_PX, COL_FG_DIM);
	float nw, ty = r.y + (r.h - UI_CapHeight(nt) - WP(10) - UI_CapHeight(st)) / 2;
	st.track = 0.2f;
	Draw_Banner(Rect(x, r.y + WP(6), CG_BANNER_W, r.h - WP(12)), f->name, f->team, f->topcolor, f->bottomcolor, 0);
	x += CG_BANNER_W + CG_PAD;
	nw = UI_TextWidth(nt, UI_Upper(f->name[0] ? f->name : "A CLAN"));
	UI_TextAt(x, ty, nt, UI_Upper(f->name[0] ? f->name : "A CLAN"));
	if (f->slug[0]) UI_Region(id, Rect(x, ty - WP(4), nw, UI_CapHeight(nt) + WP(8)));
	UI_TextAt(x, ty + UI_CapHeight(nt) + WP(10), st, sub);
	return x + nw;
}

// A result's tile at r: W in the win's colour, L the loss's, - none.
static void CG_Result(qwl_rect_t r, int result)
{
	qwl_text_t t = THead(WP(26), COL_WHITE);
	UI_NineSliceTint(r, WP(8), "rr-white", result > 0 ? COL_WIN : result < 0 ? COL_LOSS : COL_SURFACE_3, 1.0f);
	UI_TextBox(r, t, HA_CENTER, VA_MIDDLE, result > 0 ? "W" : result < 0 ? "L" : "-");
}

// What a past game was, under its other side's name (for immediate use: va's ring).
static const char *CG_GameSub(const qwl_cgame_t *g)
{
	const char *when = g->when > 0 ? UI_Upper(FmtDate(g->when, "%d %b %Y")) : !strcmp(g->status, "forfeit") ? "FORFEIT" : "RESULT RECORDED";
	if (g->prac_id) return va("PRACTICE%s  -  %s", !strcmp(g->status, "aborted") ? ", ENDED EARLY" : "", when);
	if (g->division[0]) return va("%s  -  %s  -  %s", UI_Upper(g->tournament), UI_Upper(g->division), when);
	return va("%s  -  %s", UI_Upper(g->tournament), when);
}

// A past game's row (i its index): its result, the other side, what it was,
// the maps won - lost; a click on it, its report (one recorded).
static void CG_GameRow(qwl_rect_t r, const qwl_cgame_t *g, int i)
{
	qwl_text_t sc = THead(CG_SCORE_PX, g->result > 0 ? COL_WIN : g->result < 0 ? COL_LOSS : COL_FG);
	qwl_rect_t score = Rect(r.x + r.w - CG_SCORE_W - CG_PAD, r.y, CG_SCORE_W, r.h);
	if (g->match_id) {
		UI_GrowBegin(HIT_CGAME0 + i, r);
		UI_Region(HIT_CGAME0 + i, r);
	}
	UI_Box(r, UI_Hover() == HIT_CGAME0 + i ? COL_ROW_HOT : COL_ROW);
	CG_Result(Rect(r.x + WP(8), r.y + WP(8), CG_BADGE_W, r.h - WP(16)), g->result);
	CG_Side(r, r.x + WP(8) + CG_BADGE_W + CG_PAD, &g->foe, CG_GameSub(g), HIT_CFOE0 + i);
	UI_TextBox(score, sc, HA_RIGHT, VA_MIDDLE, va("%d - %d", g->map_wins, g->map_losses));
	if (g->match_id) UI_GrowEnd();
}

// PAST GAMES' head: OFFICIAL / PRACS, then its title, the record over what's
// listed as its hint. Where the list starts.
static float CG_GamesHead(qwl_rect_t body, float e, float dt)
{
	static const char *const kinds[2] = { "OFFICIAL", "PRACS" };
	int i, w = 0, l = 0;
	float o = PushAlpha(e), y;
	const char *hint;
	UI_Chips(body.x, body.y, CG_CHIP_H, CG_CHIP_PX, kinds, 2, cg_kind, HIT_CGAMES_OFFICIAL, 0, &cg_glide, dt);
	PopAlpha(o);
	for (i = 0; i < cg_games.count; i++) { w += cg_games.items[i].result > 0; l += cg_games.items[i].result < 0; }
	y = body.y + CG_CHIP_H + CG_ROW_GAP * 2;
	hint = cg_games.state == QWL_LADDER_READY && cg_games.count ? va("%dW  -  %dL  OF THE LAST %d", w, l, cg_games.count) : "";
	return CG_Section(Rect(body.x, y, body.w, 0), cg_kind == QWL_CGAMES_PRAC ? "PRACTICE MATCHES" : "TOURNAMENT GAMES", hint, e);
}

float ClanGames_Draw(qwl_rect_t body, const qwl_clan_t *c, float t, float dt)
{
	float e = Cl_In(t, CG_AT, 0.5f), y, o;
	int i;
	strlcpy(cg_mode, c->mode, sizeof(cg_mode));
	QWL_API_ClanGames(c->id, (qwl_cgames_kind_t)cg_kind, cg_limit, &cg_games);
	y = CG_GamesHead(body, e, dt);
	if (cg_games.state == QWL_LADDER_FAILED && !cg_games.count) {
		Draw_Fetch(Rect(body.x, y, body.w, FETCH_PANEL_H), cg_games.state, "GAMES", cg_games.error);
		return y + FETCH_PANEL_H;
	}
	if (cg_games.state == QWL_LADDER_READY && !cg_games.count) {
		qbool prac = cg_kind == QWL_CGAMES_PRAC;
		Draw_EmptyPanel(Rect(body.x, y, body.w, EMPTY_NOTE_H), prac ? "NO PRACTICE MATCHES PLAYED" : "NO TOURNAMENT GAMES PLAYED",
		                prac ? "Challenge another clan from their page, or wait for one to challenge you."
		                     : "Its played tournament fixtures show here.",
		                0, NULL);
		return y + EMPTY_NOTE_H;
	}
	o = PushAlpha(e);
	for (i = 0; i < cg_games.count; i++) {
		CG_GameRow(Rect(body.x, y, body.w, CG_ROW_H), &cg_games.items[i], i);
		y += CG_ROW_H + CG_ROW_GAP;
	}
	if (cg_games.count < cg_games.total && cg_limit < QWL_CLAN_GAMES) {   // more of them than listed: a page more
		qwl_rect_t more = Rect(body.x + (body.w - CG_MORE_W) / 2, y + CG_ROW_GAP, CG_MORE_W, CG_MORE_H);
		UI_Button(HIT_CGAMES_MORE, more, BTN_MUTED, "SHOW MORE", 0);
		y += CG_MORE_H + 2 * CG_ROW_GAP;
	}
	PopAlpha(o);
	return y;
}

// ---------------------------------------------------------------------------
// SCHEDULED

// A kickoff's date as a tile at r: its day big over its month, its hour under.
static void CG_DateTile(qwl_rect_t r, double when)
{
	qwl_text_t d = THead(WP(22), COL_WHITE), m = TLabel(WP(9), COL_FG_2);
	m.track = 0.2f;
	UI_NineSliceTint(r, WP(8), "rr-white", COL_SURFACE_3, 1.0f);
	UI_TextBox(Rect(r.x, r.y + WP(6), r.w, r.h * 0.5f), d, HA_CENTER, VA_MIDDLE, FmtDate(when, "%d"));
	UI_TextBox(Rect(r.x, r.y + r.h * 0.55f, r.w, r.h * 0.4f), m, HA_CENTER, VA_TOP, UI_Upper(FmtDate(when, "%b  %H:%M")));
}

// What a game to come is, under its other side's name (for immediate use: va's ring).
static const char *CG_NextSub(const qwl_cnext_t *n)
{
	const char *len = n->bestof > 0 ? va("%s %d", n->fixed ? "GAME OF" : "BEST OF", n->bestof) : "";
	if (n->prac) return va("PRACTICE%s%s", len[0] ? "  -  " : "", len);
	if (n->stage[0] && strcmp(n->stage, "group")) return va("%s  -  %s", UI_Upper(n->tournament), UI_Upper(n->stage));
	if (n->division[0]) return va("%s  -  %s", UI_Upper(n->tournament), UI_Upper(n->division));
	return UI_Upper(n->tournament);
}

// A game to come's row (i its index): its date, the other side, what it is,
// how long till; yours to call off, CANCEL.
static void CG_NextRow(qwl_rect_t r, const qwl_cnext_t *n, int i)
{
	qwl_text_t u = TLabel(WP(10), COL_FG_2);
	float right = r.x + r.w - CG_PAD;
	u.track = 0.2f;
	UI_Box(r, COL_ROW);
	CG_DateTile(Rect(r.x + WP(8), r.y + WP(8), CG_BADGE_W, r.h - WP(16)), n->kickoff);
	CG_Side(r, r.x + WP(8) + CG_BADGE_W + CG_PAD, &n->foe, CG_NextSub(n), HIT_CNFOE0 + i);
	if (n->can_cancel) {
		UI_Button(HIT_CNEXT_X0 + i, Rect(right - CG_CANCEL_W, r.y + (r.h - WP(34)) / 2, CG_CANCEL_W, WP(34)), BTN_MUTED, "CANCEL", 0);
		right -= CG_CANCEL_W + CG_PAD;
	}
	UI_TextBox(Rect(r.x, r.y, right - r.x, r.h), u, HA_RIGHT, VA_MIDDLE, Up_Until(n->kickoff));
}

float ClanNext_Draw(qwl_rect_t body, const qwl_clan_t *c, float t)
{
	float e = Cl_In(t, CG_AT, 0.5f), y, o;
	int i;
	strlcpy(cg_mode, c->mode, sizeof(cg_mode));
	QWL_API_ClanUpcoming(c->id, &cg_next);
	y = CG_Section(body, "SCHEDULED", cg_next.count ? va("%d TO PLAY", cg_next.count) : "", e);
	if (cg_next.state == QWL_LADDER_FAILED && !cg_next.count) {
		Draw_Fetch(Rect(body.x, y, body.w, FETCH_PANEL_H), cg_next.state, "WHAT'S SCHEDULED", cg_next.error);
		return y + FETCH_PANEL_H;
	}
	if (cg_next.state == QWL_LADDER_READY && !cg_next.count) {
		Draw_EmptyPanel(Rect(body.x, y, body.w, EMPTY_NOTE_H), "NOTHING SCHEDULED",
		                "Accepted practice matches and tournament challenges show up here.", 0, NULL);
		return y + EMPTY_NOTE_H;
	}
	o = PushAlpha(e);
	for (i = 0; i < cg_next.count; i++) {
		CG_NextRow(Rect(body.x, y, body.w, CG_ROW_H), &cg_next.items[i], i);
		y += CG_ROW_H + CG_ROW_GAP;
	}
	PopAlpha(o);
	return y;
}

// ---------------------------------------------------------------------------
// ACHIEVEMENTS: none yet, the web's as well (no data behind them)

float ClanAch_Draw(qwl_rect_t body, float t)
{
	float e = Cl_In(t, CG_AT, 0.5f), y = CG_Section(body, "ACHIEVEMENTS", "", e), o = PushAlpha(e);
	Draw_EmptyPanel(Rect(body.x, y, body.w, EMPTY_NOTE_H), "CLAN ACHIEVEMENTS",
	                "Trophies, streaks and season milestones the whole clan earns together will unlock here. "
	                "Until then, each member's own are on their profile.", 0, NULL);
	PopAlpha(o);
	return y + EMPTY_NOTE_H;
}

// ---------------------------------------------------------------------------
// clicks

// A side's clan opened, from what the row knows of it.
static void CG_OpenFoe(const qwl_cfoe_t *f)
{
	qwl_clan_t c;
	if (!f->slug[0]) return;
	memset(&c, 0, sizeof(c));
	c.id = f->id;
	strlcpy(c.name, f->name, sizeof(c.name));
	strlcpy(c.team, f->team, sizeof(c.team));
	strlcpy(c.slug, f->slug, sizeof(c.slug));
	strlcpy(c.mode, cg_mode, sizeof(c.mode));
	c.topcolor = f->topcolor;
	c.bottomcolor = f->bottomcolor;
	Clan_Open(&c);
}

qbool ClanGames_Click(int id)
{
	if (id == HIT_CGAMES_OFFICIAL || id == HIT_CGAMES_PRAC) {
		if (id - HIT_CGAMES_OFFICIAL != cg_kind) { cg_kind = id - HIT_CGAMES_OFFICIAL; cg_limit = CG_PAGE; Sound_Play(QWL_SND_TICK); }
	}
	else if (id == HIT_CGAMES_MORE) { cg_limit = min(cg_limit + CG_PAGE, QWL_CLAN_GAMES); Sound_Play(QWL_SND_TICK); }
	else if (id >= HIT_CGAME0 && id <= HIT_CGAME_LAST && id - HIT_CGAME0 < cg_games.count) {
		MatchReport_Open(cg_games.items[id - HIT_CGAME0].match_id);
	}
	else if (id >= HIT_CFOE0 && id <= HIT_CFOE_LAST && id - HIT_CFOE0 < cg_games.count) CG_OpenFoe(&cg_games.items[id - HIT_CFOE0].foe);
	else if (id >= HIT_CNFOE0 && id <= HIT_CNFOE_LAST && id - HIT_CNFOE0 < cg_next.count) CG_OpenFoe(&cg_next.items[id - HIT_CNFOE0].foe);
	else if (id >= HIT_CNEXT_X0 && id <= HIT_CNEXT_X_LAST && id - HIT_CNEXT_X0 < cg_next.count) {
		ClanPrac_AskCancel(&cg_next.items[id - HIT_CNEXT_X0]);
	}
	else return false;
	return true;
}

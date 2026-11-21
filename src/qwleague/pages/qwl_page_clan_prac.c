/*
QWLeague screen — a challenge to a practice match, from a clan's page (the
web's PracChallenge): best of, format, server, kickoff and maps, sent as one
proposal. The rest of a clan's page: qwl_page_clan.c; what they share:
qwl_page_clans.h.
*/

#include "qwl_menu.h"

#include "qwl_page_clans.h"

#define CP_BTN_W     WP(170)  // the strip: its buttons this wide, this tall, this far apart...
#define CP_BTN_H     WP(38)
#define CP_BTN_GAP   WP(8)
#define CP_SAY_PX    WP(11)   // ...what it stands at over them this big
#define CP_DLG_W     WP(640)  // the dialogs: a call-off's this wide, a challenge's this (its terms down its left, its maps the rest)...
#define CP_WIDE_W    WP(1180)
#define CP_TERMS_W   WP(420)
#define CP_COL_GAP   WP(40)
#define CP_LABEL_H   WP(22)   // ...a part's label over it in this much...
#define CP_CHIP_H    WP(36)   // ...a choice a chip this tall, this far apart...
#define CP_CHIP_GAP  WP(8)
#define CP_PART_GAP  WP(16)   // ...the parts this far apart
#define CP_MAP_COLS  5        // ...its maps' shots this many a row, this far apart, their corners this round...
#define CP_MAP_GAP   WP(10)
#define CP_MAP_R     WP(8)
#define CP_MAP_DIM   0.62f    // ...one left out sunk this far into the card's colour (under the pointer, this much less)
#define CP_MAP_HOT   0.25f
#define CP_TICK      WP(22)   // ...one in, its tick this big at its corner; a map's name this big
#define CP_MAP_PX    WP(13)
#define CP_REASON_W  60       // a call-off's reason: its edit box's visible width, in characters

typedef enum { PD_NONE, PD_CHALLENGE, PD_CANCEL } prac_dlg_t;

TRANSIENT static qwl_pracstate_t cp_state;   // the prac between your clan and the one open...
TRANSIENT static qwl_pracmaps_t  cp_maps;    // ...the maps a challenge to it may pool
TRANSIENT static int  cp_clan;               // the clan the strip was drawn for (its id)...
TRANSIENT static char cp_name[48];           // ...and name
// the dialog up (PD_NONE: none; shown, the one drawn as it eases out), how
// far in, drawn when; a challenge's choices (its maps in or out, by the
// offered's index; the default taken in once it's come); the game called off
TRANSIENT static struct {
	prac_dlg_t kind, shown;
	float k;
	double last;
	qwl_prac_ask_t ask;
	qbool pick[QWL_PRAC_MAPS], seeded;
	qwl_cnext_t off;
} cp_dlg;
TRANSIENT static CEditBox cp_reason;
TRANSIENT static int cp_terror_gen = -1;     // the tournament's changes' last refusal, as toasted (a fixture called off)

// ---------------------------------------------------------------------------
// the strip in the band

// A button of the strip's, ending at `right`, its top y; where its left is.
static float CP_Button(int id, float right, float y, qwl_button_t kind, const char *label)
{
	UI_Button(id, Rect(right - CP_BTN_W, y, CP_BTN_W, CP_BTN_H), kind, label, 0);
	return right - CP_BTN_W - CP_BTN_GAP;
}

// A kickoff in your own time ("SAT 23 NOV  21:15"; FmtDate's ring).
static const char *CP_When(double t)
{
	return UI_Upper(FmtDate(t, "%a %d %b  %H:%M"));
}

// What the prac stands at, and its buttons (from `right`, their top y), by
// its state; what to say over them (va's ring).
static const char *CP_DrawActions(float right, float y, int my_clan)
{
	const qwl_pracstate_t *p = &cp_state;
	const char *len = va("%s %d", p->fixed ? "GAME OF" : "BEST OF", p->bestof);
	switch (p->status) {
	case QWL_PRAC_NONE:
		CP_Button(HIT_CPRAC_GO, right, y, BTN_PRIMARY, "CHALLENGE TO PRAC");
		return "A PRACTICE MATCH";
	case QWL_PRAC_LIVE:
		if (p->session_id) CP_Button(HIT_CPRAC_JOIN, right, y, BTN_PRIMARY, "JOIN LOBBY");
		return "YOUR PRACTICE MATCH IS ON";
	case QWL_PRAC_ACCEPTED:
		CP_Button(HIT_CPRAC_CANCEL, right, y, BTN_MUTED, "CANCEL PRAC");
		return va("PRAC SCHEDULED  -  %s  -  %s", CP_When(p->kickoff), len);
	case QWL_PRAC_PENDING:
		break;
	}
	if (p->from == my_clan) {
		CP_Button(HIT_CPRAC_NO, right, y, BTN_MUTED, "WITHDRAW");
		return va("CHALLENGE SENT FOR %s  -  WAITING ON THEM", CP_When(p->kickoff));
	}
	right = CP_Button(HIT_CPRAC_GO, right, y, BTN_PRIMARY, "ACCEPT");
	CP_Button(HIT_CPRAC_NO, right, y, BTN_MUTED, "DECLINE");
	return va("THEY CHALLENGE YOU  -  %s  -  %s", CP_When(p->kickoff), len);
}

void ClanPrac_Strip(qwl_rect_t r, const qwl_clan_t *c, int my_clan)
{
	qwl_text_t st = TLabel(CP_SAY_PX, COL_FG);
	float right = r.x + r.w, y = r.y + (r.h - CP_BTN_H) / 2 + WP(14);
	const char *say;
	cp_clan = 0;
	if (my_clan <= 0 || c->id <= 0 || my_clan == c->id) return;   // (none of yours in its mode, or it's yours: nothing to challenge)
	cp_clan = c->id;
	strlcpy(cp_name, c->name, sizeof(cp_name));
	QWL_API_PracState(c->id, &cp_state);
	if (cp_state.state != QWL_LADDER_READY) return;
	st.track = 0.2f;
	say = CP_DrawActions(right, y, my_clan);
	UI_TextBox(Rect(r.x, y - WP(28), r.w, WP(20)), st, HA_RIGHT, VA_MIDDLE, say);
}

// ---------------------------------------------------------------------------
// the dialogs: a challenge made, a game called off

// A challenge's dialog, opened at its defaults (the web's: game of 3,
// Europe, an hour out, the maps as offered when they come).
static void CP_OpenChallenge(void)
{
	memset(&cp_dlg, 0, sizeof(cp_dlg));
	cp_dlg.kind = cp_dlg.shown = PD_CHALLENGE;
	cp_dlg.ask.bestof = 3;
	cp_dlg.ask.fixed = true;
	strlcpy(cp_dlg.ask.region, qwl_continents[0].id, sizeof(cp_dlg.ask.region));
	cp_dlg.ask.kickoff = Kickoff_First();
	Sound_Play(QWL_SND_CONFIRM);
}

void ClanPrac_AskCancel(const qwl_cnext_t *n)
{
	memset(&cp_dlg, 0, sizeof(cp_dlg));
	cp_dlg.kind = cp_dlg.shown = PD_CANCEL;
	cp_dlg.off = *n;
	CEditBox_Init(&cp_reason, CP_REASON_W, QWL_TCANCEL_CHARS < MAX_EDITTEXT ? QWL_TCANCEL_CHARS : MAX_EDITTEXT);
	Sound_Play(QWL_SND_CONFIRM);
}

// The strip's CANCEL PRAC: its prac as SCHEDULED has it, to call off.
static void CP_AskCancelStrip(void)
{
	qwl_cnext_t n;
	memset(&n, 0, sizeof(n));
	n.prac = true;
	n.prac_id = cp_state.id;
	n.kickoff = cp_state.kickoff;
	strlcpy(n.foe.name, cp_name, sizeof(n.foe.name));
	ClanPrac_AskCancel(&n);
}

static void CP_Close(void)
{
	cp_dlg.kind = PD_NONE;
	Sound_Play(QWL_SND_BACK);
}

qbool ClanPrac_Up(void) { return cp_dlg.kind != PD_NONE; }

// A row of chips (labels, n of them; sel lit), ids from id0, from at's top left.
static void CP_Chips(qwl_rect_t at, const char *const *labels, int n, int sel, int id0)
{
	float x = at.x, y = at.y;
	int i;
	for (i = 0; i < n; i++) {
		float w = UI_TextWidth(TLabel(WP(11), COL_FG), labels[i]) + WP(40);
		UI_Button(id0 + i, Rect(x, y, w, CP_CHIP_H), i == sel ? BTN_PRIMARY : BTN_MUTED, labels[i], 0);
		x += w + CP_CHIP_GAP;
	}
}

// A part's label at (x, y); where the part under it starts.
static float CP_Label(float x, float y, const char *label)
{
	qwl_text_t t = TLabel(WP(9), COL_FG_DIM);
	t.track = 0.3f;
	UI_TextAt(x, y, t, label);
	return y + CP_LABEL_H;
}

// The maps on offer as shots across w: one's size.
static qwl_rect_t CP_MapCell(float w)
{
	float cw = (w - CP_MAP_GAP * (CP_MAP_COLS - 1)) / CP_MAP_COLS;
	return Rect(0, 0, cw, cw / SHOT_ASPECT);
}

// Their rows' height across w.
static float CP_MapsH(float w)
{
	return ((cp_maps.n_maps + CP_MAP_COLS - 1) / CP_MAP_COLS) * (CP_MapCell(w).h + CP_MAP_GAP);
}

// Map i as its shot at r, its name over its foot: in, edged in the accent, a
// tick at its corner; out, sunk into the card's colour. Pressed, in or out.
static void CP_MapShot(qwl_rect_t r, int i)
{
	int id = HIT_CMAP0 + i;
	qbool in = cp_dlg.pick[i];
	float hot = UI_HoverK(id);
	qwl_text_t nt = THead(CP_MAP_PX, in ? COL_WHITE : COL_FG_2);
	UI_GrowBegin(id, r);
	UI_Region(id, r);
	UI_PicRounded(r, MapShot(cp_maps.maps[i]), SHOT_ASPECT, CP_MAP_R, 1.0f);
	if (!in) UI_PicRoundedTintAt(r, r, "solid-white", COL_ROW, CP_MAP_R, CP_MAP_DIM - CP_MAP_HOT * hot);
	nt.track = 0.03f;
	Draw_ShadowText(r.x + WP(10), r.y + r.h - WP(10) - UI_CapHeight(nt), nt, r.w - WP(20), UI_Upper(cp_maps.maps[i]));
	if (in) {
		qwl_rect_t t = Rect(r.x + r.w - CP_TICK - WP(6), r.y + WP(6), CP_TICK, CP_TICK);
		UI_NineSlice(r, CP_MAP_R, "rim-accent", 1.0f);
		UI_Circle(t.x + t.w / 2, t.y + t.h / 2, t.w / 2, COL_ACCENT);
		UI_PicTint(RInset(t, t.w * 0.2f), "icon-check", COL_WHITE, 1.0f);
	}
	UI_GrowEnd();
}

// The maps on offer, a shot each, CP_MAP_COLS a row from (x, y) across w.
static void CP_Maps(float x, float y, float w)
{
	qwl_rect_t cell = CP_MapCell(w);
	int i;
	for (i = 0; i < cp_maps.n_maps; i++) {
		CP_MapShot(Rect(x + (i % CP_MAP_COLS) * (cell.w + CP_MAP_GAP), y + (i / CP_MAP_COLS) * (cell.h + CP_MAP_GAP), cell.w, cell.h), i);
	}
}

// The season pool what's in is exactly (-1: none: a pick of your own).
static int CP_PresetNow(void)
{
	int k, i, j;
	for (k = 0; k < cp_maps.n_presets; k++) {
		qbool same = true;
		for (i = 0; i < cp_maps.n_maps && same; i++) {
			qbool listed = false;
			for (j = 0; j < cp_maps.presets[k].n; j++) listed |= !strcmp(cp_maps.maps[i], cp_maps.presets[k].maps[j]);
			same = listed == cp_dlg.pick[i];
		}
		if (same) return k;
	}
	return -1;
}

// The default pool taken in, once: when the offer's come.
static void CP_Seed(void)
{
	int i, j;
	if (cp_dlg.seeded || cp_maps.state != QWL_LADDER_READY) return;
	for (i = 0; i < cp_maps.n_maps; i++) {
		for (j = 0; j < cp_maps.n_default; j++) cp_dlg.pick[i] |= !strcmp(cp_maps.maps[i], cp_maps.def[j]);
	}
	cp_dlg.seeded = true;
}

// How many maps are in.
static int CP_Picked(void)
{
	int i, n = 0;
	for (i = 0; i < cp_maps.n_maps; i++) n += cp_dlg.pick[i];
	return n;
}

// The terms' height (series, format, servers, kickoff).
static float CP_TermsH(void)
{
	return 3 * (CP_LABEL_H + CP_CHIP_H + CP_PART_GAP) + CP_LABEL_H + KICKOFF_PICKER_H + WP(26);
}

// The maps' height across w: their label, the pools, the shots.
static float CP_PoolH(float w)
{
	return CP_LABEL_H + CP_CHIP_H + CP_PART_GAP + CP_MapsH(w);
}

static float CP_ChallengeH(float w)
{
	float terms = CP_TermsH(), maps = CP_PoolH(w - CP_TERMS_W - CP_COL_GAP);
	return max(terms, maps);
}

// The terms down r's left, top to bottom: best of, played how, where, when.
static void CP_DrawTerms(qwl_rect_t r)
{
	static const char *const best[2] = { "BEST OF 3", "BEST OF 5" }, *const how[2] = { "ALL MAPS PLAYED", "FIRST TO CLINCH" };
	const char *conts[QWL_CONTINENTS];
	qwl_text_t lab = TLabel(WP(9), COL_FG_DIM);
	float y = r.y;
	int i, sel = 0;
	for (i = 0; i < QWL_CONTINENTS; i++) {
		conts[i] = qwl_continents[i].brief;
		if (!strcmp(qwl_continents[i].id, cp_dlg.ask.region)) sel = i;
	}
	lab.track = 0.3f;
	CP_Chips(Rect(r.x, CP_Label(r.x, y, "SERIES"), 0, 0), best, 2, cp_dlg.ask.bestof == 5, HIT_CBEST3);
	y += CP_LABEL_H + CP_CHIP_H + CP_PART_GAP;
	CP_Chips(Rect(r.x, CP_Label(r.x, y, "FORMAT"), 0, 0), how, 2, !cp_dlg.ask.fixed, HIT_CFIXED);
	y += CP_LABEL_H + CP_CHIP_H + CP_PART_GAP;
	y = CP_Label(r.x, y, va("SERVERS IN  -  %s", qwl_continents[sel].name));
	CP_Chips(Rect(r.x, y, 0, 0), conts, QWL_CONTINENTS, sel, HIT_CREGION0);
	y += CP_CHIP_H + CP_PART_GAP;
	y = CP_Label(r.x, y, "KICKOFF");
	y += Draw_KickoffPicker(Rect(r.x, y, r.w, 0), cp_dlg.ask.kickoff, HIT_CKO_DAY_PREV);
	UI_TextAt(r.x, y + WP(8), lab, va("YOUR LOCAL TIME  -  %s", Up_Until(cp_dlg.ask.kickoff)));
}

// The maps down r: how many are in, the season pools (the one they are lit),
// a shot each to take in or leave out.
static void CP_DrawPool(qwl_rect_t r)
{
	const char *presets[QWL_PRAC_PRESETS];
	int i, picked = CP_Picked();
	for (i = 0; i < cp_maps.n_presets; i++) presets[i] = va("%s POOL", UI_Upper(cp_maps.presets[i].label));
	CP_Label(r.x, r.y, va("MAPS  -  %d IN  -  AT LEAST %d", picked, cp_dlg.ask.bestof));
	CP_Chips(Rect(r.x, r.y + CP_LABEL_H, 0, 0), presets, cp_maps.n_presets, CP_PresetNow(), HIT_CPRESET0);
	if (cp_maps.state != QWL_LADDER_READY) {
		Draw_Fetch(Rect(r.x, r.y + CP_LABEL_H + CP_CHIP_H + CP_PART_GAP, r.w, WP(120)), cp_maps.state, "THE MAPS", cp_maps.error);
		return;
	}
	CP_Maps(r.x, r.y + CP_LABEL_H + CP_CHIP_H + CP_PART_GAP, r.w);
}

static void CP_DrawChallenge(qwl_rect_t room)
{
	CP_DrawTerms(Rect(room.x, room.y, CP_TERMS_W, room.h));
	CP_DrawPool(Rect(room.x + CP_TERMS_W + CP_COL_GAP, room.y, room.w - CP_TERMS_W - CP_COL_GAP, room.h));
}

static void CP_DrawCancel(qwl_rect_t room)
{
	const qwl_cnext_t *n = &cp_dlg.off;
	UI_Paragraph(room.x, room.y, TBody(WP(12), COL_FG_2), room.w, WP(17),
	             va("Against %s, %s. Both clans are told, with your reason.", n->foe.name[0] ? n->foe.name : "them", CP_When(n->kickoff)));
	UI_TextField(HIT_CREASON, Rect(room.x, room.y + WP(48), room.w, WP(40)), &cp_reason, "WHY? (BOTH CLANS SEE THIS)", true, FIELD_PLAIN);
}

void ClanPrac_Modal(void)
{
	qwl_dialog_btn_t btn[2];
	qwl_dialog_t d;
	qwl_rect_t room;
	double now = UI_Now();
	qbool cancel = cp_dlg.shown == PD_CANCEL;
	qwl_outcome_t o = QWL_API_TOutcome();
	if (cp_terror_gen >= 0 && o.error_gen != cp_terror_gen && o.error[0] && cancel) Notify_Problem("Clan", o.error);
	cp_terror_gen = o.error_gen;
	cp_dlg.k = UI_Ease(cp_dlg.k, cp_dlg.kind != PD_NONE ? 1.0f : 0.0f, (float)bound(0, now - cp_dlg.last, 0.1), 12.0f);
	cp_dlg.last = now;
	if (cp_dlg.k < 0.01f || cp_dlg.shown == PD_NONE) return;
	if (!cancel && cp_clan > 0) {
		QWL_API_PracMaps(cp_clan, &cp_maps);
		CP_Seed();
	}
	memset(&d, 0, sizeof(d));
	d.w = cancel ? CP_DLG_W : CP_WIDE_W;
	d.h = cancel ? WP(96) : CP_ChallengeH(CP_WIDE_W - 2 * DIALOG_PAD);
	d.kicker = cancel ? "CALL OFF" : "PRACTICE MATCH";
	d.title = cancel ? "CANCEL THE MATCH" : va("CHALLENGE %s", UI_Upper(cp_name));
	d.tone = cancel ? COL_LOSS : COL_ACCENT;
	d.shade = d.close = HIT_CDLG_NO;
	btn[0].id = HIT_CDLG_OK; btn[0].label = cancel ? "CALL IT OFF" : "SEND CHALLENGE"; btn[0].kind = cancel ? BTN_DANGER : BTN_PRIMARY;
	btn[1].id = HIT_CDLG_NO; btn[1].label = "BACK"; btn[1].kind = BTN_MUTED;
	d.btn = btn;
	d.n_btn = 2;
	room = Dialog_Begin(&d, cp_dlg.k);
	if (cancel) CP_DrawCancel(room);
	else CP_DrawChallenge(room);
	Dialog_End();
}

// SEND / CALL IT OFF: what's chosen sent (a reason a must: the dialog stays without one).
static void CP_Send(void)
{
	int i;
	if (cp_dlg.kind == PD_CANCEL) {
		const qwl_cnext_t *n = &cp_dlg.off;
		const char *c = cp_reason.text;
		while (*c == ' ') c++;
		if (!*c) { Sound_Play(QWL_SND_BACK); return; }
		if (n->prac) QWL_API_PracCancel(n->prac_id, cp_reason.text);
		else QWL_API_TChallengeCancel(n->tslug, n->fixture_id, n->challenge_id, cp_reason.text);
	}
	else {
		cp_dlg.ask.n_pool = 0;
		for (i = 0; i < cp_maps.n_maps && cp_dlg.ask.n_pool < QWL_PRAC_POOL; i++) {
			if (cp_dlg.pick[i]) strlcpy(cp_dlg.ask.pool[cp_dlg.ask.n_pool++], cp_maps.maps[i], QWL_MAP_NAME);
		}
		QWL_API_PracChallenge(cp_clan, &cp_dlg.ask);
	}
	cp_dlg.kind = PD_NONE;
	Sound_Play(QWL_SND_CONFIRM);
}

// A season's pool taken whole: its maps in, the rest out.
static void CP_Preset(int k)
{
	int i, j;
	if (k < 0 || k >= cp_maps.n_presets) return;
	for (i = 0; i < cp_maps.n_maps; i++) {
		cp_dlg.pick[i] = false;
		for (j = 0; j < cp_maps.presets[k].n; j++) if (!strcmp(cp_maps.maps[i], cp_maps.presets[k].maps[j])) cp_dlg.pick[i] = true;
	}
}

// A click while a challenge is up, on one of its choices. False: none of them.
static qbool CP_ChallengeClick(int id)
{
	if (id == HIT_CBEST3 || id == HIT_CBEST5) cp_dlg.ask.bestof = id == HIT_CBEST5 ? 5 : 3;
	else if (id == HIT_CFIXED || id == HIT_CCLINCH) cp_dlg.ask.fixed = id == HIT_CFIXED;
	else if (id >= HIT_CREGION0 && id <= HIT_CREGION_LAST) {
		strlcpy(cp_dlg.ask.region, qwl_continents[id - HIT_CREGION0].id, sizeof(cp_dlg.ask.region));
	}
	else if (id >= HIT_CKO_DAY_PREV && id <= HIT_CKO_TIME_NEXT) {
		cp_dlg.ask.kickoff = Kickoff_Click(cp_dlg.ask.kickoff, id, HIT_CKO_DAY_PREV);
	}
	else if (id >= HIT_CPRESET0 && id <= HIT_CPRESET_LAST) CP_Preset(id - HIT_CPRESET0);
	else if (id >= HIT_CMAP0 && id <= HIT_CMAP_LAST && id - HIT_CMAP0 < cp_maps.n_maps) {
		cp_dlg.pick[id - HIT_CMAP0] = !cp_dlg.pick[id - HIT_CMAP0];
	}
	else return false;
	Sound_Play(QWL_SND_TICK);
	return true;
}

// The strip's buttons, as the prac stands.
static qbool CP_StripClick(int id)
{
	if (id == HIT_CPRAC_GO && cp_state.status == QWL_PRAC_NONE) CP_OpenChallenge();
	else if (id == HIT_CPRAC_GO) { QWL_API_PracAnswer(cp_state.id, true); Sound_Play(QWL_SND_CONFIRM); }
	else if (id == HIT_CPRAC_NO) { QWL_API_PracAnswer(cp_state.id, false); Sound_Play(QWL_SND_BACK); }
	else if (id == HIT_CPRAC_JOIN) { QWL_API_LobbyJoin(cp_state.session_id); Sound_Play(QWL_SND_CONFIRM); }
	else if (id == HIT_CPRAC_CANCEL) CP_AskCancelStrip();
	else return false;
	return true;
}

qbool ClanPrac_Click(int id)
{
	if (cp_dlg.kind == PD_NONE) return CP_StripClick(id);
	if (id == HIT_CDLG_OK) CP_Send();
	else if (id == HIT_CDLG_NO) CP_Close();
	else if (cp_dlg.kind == PD_CHALLENGE) CP_ChallengeClick(id);
	return true;   // (a dialog up: the rest of the page takes nothing)
}

qbool ClanPrac_Key(int key, wchar unichar)
{
	if (cp_dlg.kind == PD_NONE) return false;
	if (key == K_ESCAPE) CP_Close();
	else if (key == K_ENTER || key == KP_ENTER) CP_Send();
	else if (cp_dlg.kind == PD_CANCEL) CEditBox_Key(&cp_reason, key, unichar);
	else cp_dlg.ask.kickoff = Kickoff_Key(cp_dlg.ask.kickoff, key);
	return true;   // (a dialog up has the keys)
}

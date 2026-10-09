/*
QWLeague screen — PLAY: modes, queue flow, the find-match button.
*/

#include "qwl_menu.h"

enum {
	HIT_MODE0 = QWL_HITS_PLAY, HIT_MODE5 = HIT_MODE0 + 5,   // grid slots
	HIT_PRIMARY,                                         // find match / cancel / ready
	HIT_SOLO, HIT_PREMADE, HIT_MAPS, HIT_SERVER
};

static int          mode_sel = 0;
static qbool        premade = false;        // solo grid vs arranged-team grid
static qwl_qstate_t qstate = Q_IDLE;
static double       qstamp = 0;             // when the current queue state began

// ---------------------------------------------------------------------------
// queue flow (mock)

// The signed-in player's name for the display font (all caps, as on the web).
static const char *MyName(void)
{
	static char name[64];
	qwl_me_t me = QWL_API_Me();
	int k;
	strlcpy(name, (me.state == QWL_ME_READY) ? me.username : "YOU", sizeof(name));
	for (k = 0; name[k]; k++) {
		name[k] = (char)toupper((unsigned char)name[k]);
	}
	return name;
}

static void Queue_Set(qwl_qstate_t s)
{
	qstate = s;
	qstamp = curtime;
}

void Queue_Think(void)
{
	double el = curtime - qstamp;
	switch (qstate) {
		case Q_SEARCHING:
			if (el > MOCK_SEARCH_SECS) {
				Queue_Set(Q_FOUND);
				S_LocalSound("misc/secret.wav");
			}
			break;
		case Q_FOUND:
			if (el > MOCK_READY_SECS) {
				Queue_Set(Q_IDLE); // missed the ready window
			}
			break;
		case Q_READY:
			if (el > MOCK_OPP_WAIT) {
				Queue_Set(Q_CONNECTING);
			}
			break;
		case Q_CONNECTING:
			if (el > MOCK_CONNECT_SECS) {
				Queue_Set(Q_IDLE);
			}
			break;
		default:
			break;
	}
}

static void Queue_Primary(void)
{
	switch (qstate) {
		case Q_IDLE:      Queue_Set(Q_SEARCHING); UI_Sound(QWL_SND_CONFIRM); break;
		case Q_SEARCHING: Queue_Set(Q_IDLE);      UI_Sound(QWL_SND_BACK); break;
		case Q_FOUND:     Queue_Set(Q_READY);     UI_Sound(QWL_SND_CONFIRM); break;
		default: break;
	}
}

// ---------------------------------------------------------------------------
// drawing — PLAY (frontend /play)

// ladder plaque: points / record / games / tier / win rate / streak / place.
// Points + tier are live (me.elo); the rest is mock until the stats hook-up.
static void Draw_Stats(qwl_rect_t r)
{
	qwl_me_t me = QWL_API_Me();
	const qwl_mode_t *m = &qwl_mock_modes[mode_sel];
	int ti = TierFor(me.elo);
	float cx = r.x + r.w / 2;

	UI_Plate(r, "plate-plaque", 1.0f);
	if (!LookFor(tiers[ti].name)) {
		UI_Pic(Rect(cx - 70, r.y - 70, 140, 140), va("bloom-%s", tiers[ti].name), 0.85f);
	}
	Draw_TierBadge(Rect(cx - 27, r.y - 29, 54, 54), ti, true);   // medal centred on the top edge

	UI_Stat(RCol(r, 8, 0, 0), "POINTS", FmtThousands(me.elo), COL_FG);
	{
		// record: wins green, losses red, as three runs centred together
		qwl_rect_t c = RCol(r, 8, 0, 1);
		qwl_text_t l = TLabel(TS_LABEL, COL_FG_DIM), v = THead(TS_TITLE, COL_WIN);
		float gap = 7, top = c.y + (c.h - (UI_CapHeight(l) + gap + UI_CapHeight(v))) / 2;
		float w = UI_TextWidth(v, "24-14"), x = c.x + (c.w - w) / 2;
		UI_TextBox(Rect(c.x, top, c.w, 0), l, HA_CENTER, VA_TOP, "RECORD");
		top += UI_CapHeight(l) + gap;
		x += UI_TextAt(x, top, v, "24");
		v.color = COL_FG_DIM; x += UI_TextAt(x, top, v, "-");
		v.color = COL_LOSS;   UI_TextAt(x, top, v, "14");
	}
	UI_Stat(RCol(r, 8, 0, 2), "GAMES", "38", COL_FG);
	{
		// tier name over the ladder it belongs to, across the two centre cells
		qwl_rect_t c = Rect(RCol(r, 8, 0, 3).x, r.y + 24, r.w / 4, r.h - 24); // below the medal
		qwl_text_t name = THead(TS_TITLE, QWL_RGB(tiers[ti].hex, 255)), sub = TLabel(TS_MICRO, COL_FG_DIM);
		float gap = 7, top = c.y + (c.h - (UI_CapHeight(name) + gap + UI_CapHeight(sub))) / 2;
		sub.track = 0.25f;
		UI_TextBox(Rect(c.x, top, c.w, 0), name, HA_CENTER, VA_TOP, tiers[ti].label);
		UI_TextBox(Rect(c.x, top + UI_CapHeight(name) + gap, c.w, 0), sub, HA_CENTER, VA_TOP,
		           va("%s  -  EUROPE LADDER", m->label));
	}
	UI_Stat(RCol(r, 8, 0, 5), "WIN RATE", "63%", COL_FG);
	UI_Stat(RCol(r, 8, 0, 6), "STREAK",   "-",   COL_FG_DIM);
	UI_Stat(RCol(r, 8, 0, 7), "PLACE",    "#3",  COL_FG);
}

// Identity card: cover art, avatar ringed in the tier colour, nick.
static void Draw_Identity(qwl_rect_t r)
{
	// the same card as the profile page, with what the account has equipped
	qwl_me_t me = QWL_API_Me();
	qwl_card_t c;
	c.name = me.username; c.avatar = me.avatar_id; c.cover = me.cover_id; c.frame = me.frame_id; c.online = true;
	UI_Pic(Rect(r.x + r.w / 2 - 170, r.y - 80, 340, 340), "bloom-accent", 0.3f);
	UI_ProfileCard(r, &c);
}

static void Draw_RegionPanel(qwl_rect_t r)
{
	qwl_rect_t in = RInset(r, SP_4), row;
	UI_Panel(r, PANEL_RAISED);
	UI_SectionLabel(in.x, in.y + 4, "EUROPE");
	// one server for now; the real list comes with the region hook-up
	row = Rect(in.x, in.y + 26, in.w, 24);
	UI_NineSlice(row, 6, "rr-accent-dim", 1.0f);
	UI_Pic(Rect(row.x + 8, row.y + 7, 14, 9), "flag-se", 1.0f);
	UI_TextBox(Rect(row.x + 30, row.y, 0, row.h), THead(11, COL_FG), HA_LEFT, VA_MIDDLE, "STOCKHOLM");
	UI_NineSlice(Rect(row.x + row.w - 22, row.y + 5, 14, 14), 4, "rr-accent", 1.0f);
	UI_Pic(Rect(row.x + row.w - 20, row.y + 7, 10, 10), "icon-check", 1.0f);
	UI_Region(HIT_SERVER, row);
}

// Which modes the grid shows: solo (5 + TBA) or premade (2 + TBA).
static int GridModes(int *out)
{
	int n = 0, i;
	for (i = 0; i < QWL_MODES; i++) {
		if (qwl_mock_modes[i].arranged == premade) out[n++] = i;
	}
	return n;
}

static void Draw_ModeTile(int slot, int mi, qwl_rect_t r, float dt)
{
	const qwl_mode_t *m = &qwl_mock_modes[mi];
	qbool sel = (mi == mode_sel), hot = (UI_Hover() == HIT_MODE0 + slot);
	qwl_text_t label = THead(TS_TITLE, sel ? COL_ACCENT : COL_FG);
	float lift;

	mode_anim[mi] = UI_Ease(mode_anim[mi], sel ? 1.0f : 0.0f, dt, 12.0f);
	hover_anim[mi] = UI_Ease(hover_anim[mi], (hot && !sel) ? 1.0f : 0.0f, dt, 14.0f);
	lift = 3.0f * mode_anim[mi];   // the one picked stands up; the one under the pointer grows a little
	UI_Region(HIT_MODE0 + slot, r);   // hit area doesn't move with either
	r = ROffset(r, 0, -lift);
	UI_GrowBegin(HIT_MODE0 + slot, r);   // under the pointer all of it grows a little

	if (mode_anim[mi] > 0.01f) {
		UI_Pic(Rect(r.x - r.w * 0.1f, r.y + r.h - 8, r.w * 1.2f, 22), "glow-line", 0.8f * mode_anim[mi]);
	}
	UI_Pic(r, m->art, sel ? 1.0f : 0.78f + 0.15f * hover_anim[mi]);
	if (mode_anim[mi] > 0.01f) {
		UI_NineSlice(RInset(r, -1), 13, "rim-accent", mode_anim[mi]);
	}
	else {
	}

	UI_Pill(r.x + 8, r.y + 8, "users", va("%d", m->queued), COL_FG_2, NULL);
	{
		float cx = r.x + r.w - 18, cy = r.y + 17;
		if (sel) {
			UI_Circle(cx, cy, 10, COL_ACCENT);
			UI_Pic(Rect(cx - 6, cy - 6, 12, 12), "icon-check", 1.0f);
		}
		else {
			UI_Circle(cx, cy, 10, QWL_RGB(QWL_HEX_BG, 190));
			UI_Ring(cx, cy, 10, 1.0f, COL_BORDER_STRONG);
			UI_Pic(Rect(cx - 6, cy - 6, 12, 12), "icon-plus", 0.9f);
		}
	}
	UI_TextAt(r.x + 10, r.y + r.h - 31, label, m->label);
	UI_TextFit(r.x + 10, r.y + r.h - 12, TBody(9, COL_FG_DIM), r.w - 20, m->desc);
	UI_GrowEnd();
}

static void Draw_TbaTile(qwl_rect_t r)
{
	UI_Panel(r, PANEL_GHOST);
	UI_Pill(r.x + 8, r.y + 8, "flame", "COOKING", COL_FG_2, NULL);
	UI_TextBox(Rect(r.x, r.y + 4, r.w - 14, r.h - 8), TS(F_DISPLAY, 48, 0, QWL_RGB(QWL_HEX_BORDER_STRONG, 150)), HA_RIGHT, VA_TOP, "?");
	UI_TextAt(r.x + 10, r.y + r.h - 31, THead(TS_TITLE, COL_FG_DIM), "TBA");
	UI_TextFit(r.x + 10, r.y + r.h - 12, TBody(9, COL_FG_FAINT), r.w - 20, "Who knows what's cooking...");
}

// Segmented solo / premade switch; returns its width.
static float Draw_Segmented(float x, float y)
{
	qwl_text_t t = TLabel(10, COL_FG_2);
	float sw, pw, h = 26;
	t.track = 0.15f;
	sw = UI_TextWidth(t, "SOLO") + 24;
	pw = UI_TextWidth(t, "PREMADE TEAM") + 24;
	UI_Panel(Rect(x, y, sw + pw + 8, h), PANEL_RAISED);
	UI_NineSlice(Rect(premade ? x + 4 + sw : x + 4, y + 4, premade ? pw : sw, h - 8), 7, "rr-accent", 1.0f);
	t.color = premade ? COL_FG_2 : COL_WHITE;
	UI_TextBox(Rect(x + 4, y, sw, h), t, HA_CENTER, VA_MIDDLE, "SOLO");
	t.color = premade ? COL_WHITE : COL_FG_2;
	UI_TextBox(Rect(x + 4 + sw, y, pw, h), t, HA_CENTER, VA_MIDDLE, "PREMADE TEAM");
	UI_Region(HIT_SOLO, Rect(x, y, sw + 4, h));
	UI_Region(HIT_PREMADE, Rect(x + 4 + sw, y, pw + 4, h));
	return sw + pw + 8;
}

static void Draw_Modes(qwl_rect_t r, float dt)
{
	int grid[QWL_MODES], n = GridModes(grid), i;
	qwl_rect_t head = RCutTop(&r, 26, 10);

	Draw_Segmented(head.x, head.y);
	{
		// season maps (web-only for now)
		qwl_rect_t b = RCutRight(&head, 120, 0);
		qwl_text_t t = TLabel(10, COL_FG_2);
		t.track = 0.15f;
		UI_Panel(b, PANEL_RAISED);
		UI_Pic(Rect(b.x + 12, b.y + 7, 12, 12), "icon-map", 1.0f);
		UI_TextBox(Rect(b.x + 30, b.y, 0, b.h), t, HA_LEFT, VA_MIDDLE, "SEASON MAPS");
		UI_Pic(Rect(b.x + b.w - 20, b.y + 7, 12, 12), "icon-chevron", 0.8f);
		UI_Region(HIT_MAPS, b);
	}
	for (i = 0; i < 6; i++) {
		qwl_rect_t c = RCell(r, 3, 2, 10, i);
		if (i < n) Draw_ModeTile(i, grid[i], c, dt);
		else if (i == n) Draw_TbaTile(c);
	}
}

static void Draw_Queue(qwl_rect_t r)
{
	const qwl_mode_t *m = &qwl_mock_modes[mode_sel];
	double el = curtime - qstamp;
	float pulse = 0.5f + 0.5f * (float)sin(curtime * 3.0);
	qwl_rect_t in = RInset(r, SP_4);
	qwl_rect_t head = RCutTop(&in, 10, 14), count = RCutTop(&in, 22, 12), box = RCutTop(&in, 56, 0);
	qwl_rect_t btn = RCutBottom(&in, 50, 0);
	const char *state_txt = (qstate == Q_IDLE) ? "EMPTY" : (qstate == Q_SEARCHING) ? "SEARCHING" : "MATCHED";
	color_t state_col = (qstate == Q_IDLE) ? COL_FG_DIM : COL_WIN;
	qwl_text_t lab = TLabel(TS_LABEL, COL_FG_DIM);
	int players = m->queued + (qstate != Q_IDLE);

	UI_Panel(r, PANEL_RAISED);
	UI_TextBox(head, lab, HA_LEFT, VA_MIDDLE, "QUEUE  -  EUROPE");
	lab.color = state_col;
	{
		float sw = UI_TextWidth(lab, state_txt);
		UI_TextBox(head, lab, HA_RIGHT, VA_MIDDLE, state_txt);
		UI_Circle(head.x + head.w - sw - 9, head.y + head.h / 2, 2.5f, state_col);
	}
	{
		qwl_text_t big = TS(F_DISPLAY, 22, 0, COL_FG);
		float w = UI_TextWidth(big, va("%d", players));
		UI_TextBox(count, big, HA_LEFT, VA_MIDDLE, va("%d", players));
		UI_TextBox(Rect(count.x + w + 8, count.y, 0, count.h), TBody(11, COL_FG_2), HA_LEFT, VA_MIDDLE,
		           va("players searching %s", m->label));
	}

	UI_Panel(box, PANEL_SUNKEN);
	box = RInsetXY(box, 12, 10);
	if (qstate == Q_FOUND || qstate == Q_READY || qstate == Q_CONNECTING) {
		qwl_text_t k = TLabel(TS_MICRO, COL_WIN), n = THead(14, COL_FG);
		float x = box.x;
		k.track = 0.25f;
		UI_TextAt(box.x, box.y + 2, k, "MATCH FOUND");
		x += UI_TextAt(x, box.y + 15, n, MyName()) + 8;
		x += UI_TextAt(x, box.y + 18, TBody(10, COL_FG_DIM), "vs") + 8;
		UI_TextAt(x, box.y + 15, n, "GRIM");
		UI_TextAt(box.x, box.y + 32, TBody(9, COL_FG_DIM), "1902 pts  -  #8  -  met 4 times, 2 - 2");
	}
	else {
		qwl_text_t k = TLabel(TS_MICRO, COL_FG_DIM), v = THead(10, COL_FG);
		k.track = 0.25f; v.track = 0.1f;
		UI_TextAt(box.x, box.y + 2, k, qstate == Q_IDLE ? "NOBODY ON YOUR SERVERS YET" : "LOOKING FOR OPPONENTS");
		UI_TextAt(box.x, box.y + 16, v, "1 OF 1 SERVERS ACCEPTED");
		UI_TextBox(Rect(box.x, box.y + 16, box.w, 0), v, HA_RIGHT, VA_TOP, "0 / 2");
		UI_Fill(Rect(box.x, box.y + 32, box.w, 2), COL_BORDER);
	}

	switch (qstate) {
		case Q_IDLE:
			UI_Button(HIT_PRIMARY, btn, BTN_PRIMARY, "FIND MATCH", 0.3f + 0.15f * pulse);
			break;
		case Q_SEARCHING:
			UI_Button(HIT_PRIMARY, btn, BTN_PRIMARY, va("SEARCHING   %s", FmtClock(el)), 0.35f + 0.35f * pulse);
			break;
		case Q_FOUND: {
			float left = (float)(MOCK_READY_SECS - el);
			UI_Button(HIT_PRIMARY, btn, BTN_PRIMARY, "READY", 0.4f + 0.3f * pulse);
			UI_Fill(Rect(btn.x + 14, btn.y + btn.h - 5, (btn.w - 28) * (left / (float)MOCK_READY_SECS), 2), QWL_RGB(0xffffff, 200));
			break;
		}
		case Q_READY:
			UI_Button(HIT_PRIMARY, btn, BTN_MUTED, "WAITING FOR OPPONENT", 0);
			break;
		case Q_CONNECTING:
			UI_Button(HIT_PRIMARY, btn, BTN_MUTED, "CONNECTING", 0);
			break;
	}
}

static void Draw_Play(float dt)
{
	// columns of the bottom row, centred as a block
	const float col_region = 234, col_modes = 456, col_queue = 217, gap = 10, row_h = 196;
	float total = col_region + col_modes + col_queue + 2 * gap;
	qwl_rect_t page = Rect((CW - total) / 2, BAR_H, total, CH - BAR_H - FOOT_H);
	qwl_rect_t row, plaque, card;

	if (login_pass.text[0]) {
		// never keep a password around once we're in
		memset(login_pass.text, 0, sizeof(login_pass.text));
		login_pass.pos = 0;
	}
	RCutBottom(&page, SP_6, 0);                        // air above the footer
	row = RCutBottom(&page, row_h, SP_8);             // and between the row and the card
	UI_Kicker(CW / 2, page.y + 42, "SEASON 1   -   EUROPE   -   BEST OF 3");
	plaque = Rect(CW / 2 - 316, page.y + 98, 632, 62);
	card = RCentered(Rect(page.x, plaque.y + plaque.h, page.w, page.y + page.h - (plaque.y + plaque.h)), 130, 174);

	Draw_Stats(plaque);
	Draw_Identity(card);
	Draw_RegionPanel(RCutLeft(&row, col_region, gap));
	Draw_Queue(RCutRight(&row, col_queue, gap));
	Draw_Modes(row, dt);
}

// ---------------------------------------------------------------------------
// the page

static qbool Play_Click(int id)
{
	if (id >= HIT_MODE0 && id <= HIT_MODE5) {
		int grid[QWL_MODES], n = GridModes(grid);
		if (qstate == Q_IDLE && id - HIT_MODE0 < n) {
			mode_sel = grid[id - HIT_MODE0];
			UI_Sound(QWL_SND_TICK);
		}
	}
	else if (id == HIT_SOLO || id == HIT_PREMADE) {
		int grid[QWL_MODES];
		if (qstate == Q_IDLE && premade != (id == HIT_PREMADE)) {
			premade = (id == HIT_PREMADE);
			GridModes(grid);
			mode_sel = grid[0];
			UI_Sound(QWL_SND_TICK);
		}
	}
	else if (id == HIT_PRIMARY) Queue_Primary();
	else return false;
	return true;
}

static qbool Play_Key(int key, wchar unichar)
{
	int grid[QWL_MODES], n, i, cur = 0;
	switch (key) {
		case K_LEFTARROW:
		case K_RIGHTARROW:
			if (qstate != Q_IDLE) return true;
			n = GridModes(grid);
			for (i = 0; i < n; i++) if (grid[i] == mode_sel) cur = i;
			mode_sel = grid[(cur + (key == K_RIGHTARROW ? 1 : n - 1)) % n];
			return true;
		case '1': case '2': case '3': case '4': case '5': case '6':
			n = GridModes(grid);
			if (qstate == Q_IDLE && key - '1' < n) mode_sel = grid[key - '1'];
			return true;
		case K_ENTER:
		case K_SPACE:
			Queue_Primary();
			return true;
		case K_BACKSPACE:
			if (qstate == Q_SEARCHING || qstate == Q_FOUND) Queue_Set(Q_IDLE);
			return true;
		default:
			return false;
	}
}

// qwl_mock idle|search|found|ready|connecting — force a queue state
static qbool Play_Command(const char *name)
{
	const char *a = Cmd_Argc() > 1 ? Cmd_Argv(1) : "";
	if (strcmp(name, "qwl_mock")) return false;
	if (!strcmp(a, "idle")) Queue_Set(Q_IDLE);
	else if (!strcmp(a, "search")) Queue_Set(Q_SEARCHING);
	else if (!strcmp(a, "found")) Queue_Set(Q_FOUND);
	else if (!strcmp(a, "ready")) Queue_Set(Q_READY);
	else if (!strcmp(a, "connecting")) Queue_Set(Q_CONNECTING);
	else Com_Printf("qwl_mock <idle|search|found|ready|connecting>\n");
	return true;
}

static void Play_Persist(qwl_persist_t *p)
{
	PERSIST(p, mode_sel);
	PERSIST(p, premade);
	PERSIST(p, qstate);
	PERSIST(p, qstamp);
}

const qwl_page_t page_play = { .draw = Draw_Play, .click = Play_Click, .key = Play_Key, .command = Play_Command, .persist = Play_Persist };

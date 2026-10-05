/*
QWLeague screen — REPLAY: the controls over a clip / map replay.
*/

#include "qwl_menu.h"

enum {
	HIT_RP_TRACK = QWL_HITS_REPLAY, HIT_RP_BACK, HIT_RP_PLAY, HIT_RP_FWD, HIT_RP_POV, HIT_RP_PREV, HIT_RP_NEXT,
	HIT_RP_PLAYER0, HIT_RP_PLAYER_LAST = HIT_RP_PLAYER0 + 31,
	HIT_RP_SPEED0, HIT_RP_SPEED4 = HIT_RP_SPEED0 + 4, HIT_RP_AGAIN, HIT_RP_LEAVE, HIT_RP_HIDE, HIT_RP_SHOW
};

// ---------------------------------------------------------------------------
// drawing — REPLAY: the controls over a clip / map replay (qwl_clip.c)
//
// The demo plays under the screen; the screen is its controls: a title up
// top, and along the foot a scrubbable timeline, play / pause, skips, the
// speed, and whose eyes we watch through. They fade out while it plays and
// the pointer rests, and come back on any move. The end holds the last frame
// and offers it again.

static double rp_input_t = 0;     // last pointer move / key: the controls show
float  rp_vis = 1;         // their eased opacity
static float  rp_last_mx = -1, rp_last_my = -1;
static qbool  rp_hidden = false;  // H: the viewer hid them
static qbool  rp_pick = false;    // the player list is open
static float  rp_scrub = -1;      // seconds under the pointer on the timeline (-1 = not over it)
static qwl_rect_t rp_track;       // where the timeline was drawn (clicks map onto it)
static const float rp_speeds[] = { 0.25f, 0.5f, 1, 2, 4 };

static double rp_hidden_t = -10;  // when they were hidden (the show tab is bright a while after)

static void Replay_Wake(void) { rp_input_t = curtime; }

static void Replay_Hide(qbool hide)
{
	rp_hidden = hide;
	rp_pick = false;
	rp_hidden_t = curtime;
	Replay_Wake();
	S_LocalSound("misc/menu1.wav");
}

// A keycap: a little raised key with its label, the caption after it.
static float Draw_Keycap(float x, float cy, const char *key, const char *caption, float a)
{
	qwl_text_t kt = TLabel(8, COL_WHITE), ct = TLabel(7.5f, COL_FG_DIM);
	float kw = max(20.0f, UI_TextWidth(kt, key) + 12), cw;
	qwl_rect_t k = Rect(x, cy - 10, kw, 20);
	float o = PushAlpha(a);
	kt.track = 0.1f; ct.track = 0.25f;
	UI_NineSliceTint(ROffset(k, 0, 2), 5, "rr-white", RGBA_TO_COLOR(4, 4, 6, 255), 0.9f);      // the key's side
	UI_NineSliceTint(k, 5, "rr-white", RGBA_TO_COLOR(40, 40, 50, 255), 1.0f);
	UI_NineSliceTint(k, 5, "rim-white", COL_WHITE, 0.16f);
	UI_TextBox(k, kt, HA_CENTER, VA_MIDDLE, key);
	cw = caption ? UI_TextAt(x + kw + 7, cy - UI_CapHeight(ct) / 2, ct, caption) : 0;
	PopAlpha(o);
	return kw + (caption ? 7 + cw : 0);
}

static int Replay_Players(int *slots)
{
	int i, n = 0;
	for (i = 0; i < MAX_CLIENTS; i++) if (cl.players[i].name[0] && !cl.players[i].spectator) slots[n++] = i;
	return n;
}

static void Replay_Cycle(int dir)
{
	int slots[MAX_CLIENTS], n = Replay_Players(slots), cur = QWL_Clip_Following(), i, k = 0;
	if (!n) return;
	for (i = 0; i < n; i++) if (slots[i] == cur) k = i;
	QWL_Clip_Follow(slots[(k + dir + n) % n]);
	S_LocalSound("misc/menu1.wav");
}

static void Replay_SpeedStep(int dir)
{
	qwl_clip_play_t ps = QWL_Clip_Status();
	int i, k = 2;
	float cur = ps.speed > 0 ? ps.speed : 1;
	for (i = 0; i < 5; i++) if (fabs(rp_speeds[i] - cur) < 0.01f) k = i;
	QWL_Clip_SetSpeed(rp_speeds[bound(0, k + dir, 4)]);
}

static void Replay_Leave(void)
{
	extern qbool sb_showscores;
	sb_showscores = false;
	rp_pick = false;
	QWL_Clip_Cancel();
	S_LocalSound("misc/menu3.wav");
}

static void Replay_Toggle(void)
{
	qwl_clip_play_t ps = QWL_Clip_Status();
	static float resume = 1;
	if (ps.speed > 0 && !ps.ended) { resume = ps.speed; QWL_Clip_SetSpeed(0); }
	else QWL_Clip_SetSpeed(ps.ended ? 1 : resume);
}

// Keys over a replay. True when used.
qbool Replay_Key(int key)
{
	qwl_clip_play_t ps = QWL_Clip_Status();
	Replay_Wake();
	switch (key) {
		case K_ESCAPE:
			if (rp_pick) rp_pick = false;
			else Replay_Leave();
			return true;
		case K_SPACE: Replay_Cycle(keydown[K_SHIFT] ? -1 : 1); return true;   // the next player's eyes (pause is the play button)
		case K_LEFTARROW: case 'j':  QWL_Clip_Seek(ps.clip_time - (key == 'j' ? 10 : 5)); return true;
		case K_RIGHTARROW: case 'l': QWL_Clip_Seek(ps.clip_time + (key == 'l' ? 10 : 5)); return true;
		case K_UPARROW: Replay_SpeedStep(1); return true;
		case K_DOWNARROW: Replay_SpeedStep(-1); return true;
		case K_TAB: return true;   // held: the scoreboard (Draw_Replay)
		case 'r': QWL_Clip_Seek(0); if (ps.speed == 0) QWL_Clip_SetSpeed(1); return true;
		case 'h': Replay_Hide(!rp_hidden); return true;
		case K_HOME: QWL_Clip_Seek(0); return true;
		default:
			if (key >= '1' && key <= '8') {
				int slots[MAX_CLIENTS], n = Replay_Players(slots);
				if (key - '1' < n) QWL_Clip_Follow(slots[key - '1']);
				return true;
			}
			return false;
	}
}

// A round control: disc on hover, the icon in the middle.
static void Draw_RpButton(int id, float cx, float cy, float r, const char *icon, qbool big)
{
	float k = UI_HoverK(id);
	if (big) {
		UI_Pic(Rect(cx - r * 2.4f, cy - r * 1.6f, r * 4.8f, r * 3.2f), "glow-accent", 0.25f + 0.3f * k);
		UI_Circle(cx, cy, r * (1 + 0.06f * k), COL_ACCENT);
	}
	else UI_Circle(cx, cy, r, RGBA_TO_COLOR(255, 255, 255, (int)(18 + 30 * k)));
	UI_PicTint(Rect(cx - r * 0.5f, cy - r * 0.5f, r, r), icon, big || k > 0.5f ? COL_WHITE : COL_FG, 1.0f);
	UI_Region(id, Rect(cx - r - 4, cy - r - 4, 2 * r + 8, 2 * r + 8));
}

// A replay button: tinted white glass (dark, or the accent), so the gamma
// compensation can shade it like everything else over a replay.
static void Draw_RpPill(int id, qwl_rect_t r, const char *label, qbool primary)
{
	float k = UI_HoverK(id);
	qwl_text_t t = TLabel(r.h * 0.3f, COL_WHITE);
	t.track = 0.2f;
	UI_NineSliceTint(r, r.h * 0.25f, "rr-white", primary ? (k > 0.5f ? COL_ACCENT_HOT : COL_ACCENT) : RGBA_TO_COLOR(34 + (int)(18 * k), 34 + (int)(18 * k), 42 + (int)(20 * k), 255), 0.95f);
	if (!primary) UI_NineSliceTint(r, r.h * 0.25f, "rim-white", COL_WHITE, 0.10f + 0.12f * k);
	UI_TextBox(r, t, HA_CENTER, VA_MIDDLE, label);
	UI_Region(id, r);
}

void Draw_Replay(float dt)
{
	qwl_clip_play_t ps = QWL_Clip_Status();
	float len = ps.length > 0 ? ps.length : (float)max(1, ps.clip.end_s - ps.clip.start_s);
	float t = bound(0.0f, ps.clip_time, len);
	qbool loading = ps.state == QWL_CLIP_STARTING || !ps.live || !cls.demoplayback || cls.state < ca_active;
	qbool idle = ps.speed > 0 && !ps.ended && !rp_pick && curtime - rp_input_t > 2.6 && rp_scrub < 0;
	float v, x0 = 40, x1 = CW - 40, by = CH - 64;
	int i;

	rp_vis = UI_Ease(rp_vis, (rp_hidden || (idle && !loading)) ? 0.0f : 1.0f, dt, idle ? 4.0f : 14.0f);
	v = rp_vis;
	// TAB held shows the scoreboard, as in a game
	{
		extern qbool sb_showscores;
		sb_showscores = keydown[K_TAB] && !loading;
	}
	// the game keeps the player's own look under the controls; the controls'
	// colours are pre-darkened for it instead (loading: nothing to see, neutral)
	QWL_Host_SetReplayNeutral(loading ? 1 : 0);
	{
		extern cvar_t v_gamma, v_contrast;
		UI_SetGammaComp(loading ? 0 : bound(0.3f, v_gamma.value, 3), loading ? 1 : bound(1, v_contrast.value, 3));
	}

	// loading: a quiet card over whatever the engine shows while the demo opens
	if (loading) {
		qwl_rect_t c = RCentered(Rect(0, 0, CW, CH), 380, 120);
		UI_Fill(Rect(0, 0, CW, CH), RGBA_TO_COLOR(4, 4, 6, 235));
		UI_NineSlice(c, 14, "rr-surface-grad", 1.0f);
		UI_NineSlice(c, 14, "rim-accent", 0.5f);
		{
			qwl_text_t k = TLabel(9, COL_ACCENT);
			float u = (float)fmod(curtime * 0.8, 1.0);
			qwl_rect_t bar = Rect(c.x + 28, c.y + 84, c.w - 56, 4);
			k.track = 0.35f;
			UI_TextAt(c.x + 28, c.y + 24, k, cls.demoseeking ? "SEEKING" : "LOADING REPLAY");
			UI_TextFit(c.x + 28, c.y + 44, THead(18, COL_WHITE), c.w - 56, UI_Upper(ps.clip.title));
			UI_NineSlice(bar, 2, "rr-bg", 1.0f);
			UI_ClipBegin(bar);
			UI_NineSlice(Rect(bar.x - bar.w * 0.3f + u * bar.w * 1.3f, bar.y, bar.w * 0.3f, bar.h), 2, "rr-accent", 1.0f);
			UI_ClipEnd();
		}
		return;
	}

	// even hidden, a hairline of progress along the very foot
	UI_Fill(Rect(0, CH - 2, CW, 2), RGBA_TO_COLOR(255, 255, 255, (int)(26 * (1 - v))));
	UI_Fill(Rect(0, CH - 2, CW * t / len, 2), RGBA_TO_COLOR(255, 59, 31, (int)(200 * (1 - v))));
	// hidden by the viewer: a tab at the foot says how to bring them back —
	// bright for a moment after hiding or a move, then a quiet ghost
	if (rp_hidden) {
		qwl_text_t tt = TLabel(8.5f, COL_WHITE);
		float k = UI_HoverK(HIT_RP_SHOW), fresh = (float)max(0.0, 1 - (curtime - max(rp_hidden_t, rp_input_t) - 2.5) / 0.8);
		float a = (1 - v) * max(0.3f + 0.7f * Clamp01(fresh), k), w, x;
		qwl_rect_t tab;
		tt.track = 0.3f;
		w = 18 + 14 + UI_TextWidth(tt, "CONTROLS") + 12 + 22 + 12;
		tab = Rect(CW / 2 - w / 2, CH - 46 + 4 * (1 - a), w, 32);
		{
			float o = PushAlpha(a);
			UI_PicTint(Rect(tab.x - 30, tab.y - 18, tab.w + 60, tab.h + 36), "glow-white", COL_ACCENT, 0.18f * k);
			UI_NineSliceTint(tab, 16, "rr-white", RGBA_TO_COLOR(10, 10, 13, 255), 0.88f);
			UI_NineSliceTint(tab, 16, "rim-white", k > 0.5f ? COL_ACCENT : RGBA_TO_COLOR(70, 70, 84, 255), 0.9f);
			x = tab.x + 14;
			UI_PicTint(Rect(x, tab.y + 9 - 2 * k, 14, 14), "icon-chevron-up", COL_WHITE, 1.0f);
			PopAlpha(o);
		}
		x += 20;
		{
			float o = PushAlpha(a);
			UI_TextAt(x, tab.y + 16 - UI_CapHeight(tt) / 2, tt, "CONTROLS");
			PopAlpha(o);
		}
		x += UI_TextWidth(tt, "CONTROLS") + 12;
		Draw_Keycap(x, tab.y + 15, "H", NULL, a);
		UI_Region(HIT_RP_SHOW, tab);
		return;
	}
	if (v < 0.01f) return;
	{
		float old = PushAlpha(v);

		// ---- top: what this is
		UI_Pic(Rect(0, 0, CW, 110), "shade-top", 0.9f);
		{
			float x = x0, y = 26;
			{
				qwl_text_t bt = TLabel(9, COL_WHITE);
				float bw;
				bt.track = 0.2f;
				bw = UI_TextWidth(bt, "REPLAY") + 30;
				UI_NineSliceTint(Rect(x, y, bw, 20), 5, "rr-white", COL_ACCENT, 1.0f);
				UI_TextBox(Rect(x + 12, y, bw - 12, 20), bt, HA_CENTER, VA_MIDDLE, "REPLAY");
				x += bw + 12;
			}
			UI_Circle(x0 + 9, y + 10, 3, RGBA_TO_COLOR(255, 59, 31, (int)(140 + 115 * sin(curtime * 5))));
			UI_TextFit(x, y + 2, THead(17, COL_WHITE), CW * 0.5f, UI_Upper(ps.clip.title));
			UI_TextAt(x0, y + 32, TBody(11, COL_FG_DIM), va("%s  -  %s", ClipModeLabel(ps.clip.mode), UI_Upper(ps.clip.map)));
		}
		UI_Pic(Rect(x1 - 22, 28, 22, 22), "logo-mark", 0.9f);

		// ---- foot: shade, timeline, and the controls on a dark glass dock
		UI_Pic(Rect(0, CH - 190, CW, 190), "shade-bottom", 1.0f);
		UI_NineSliceTint(Rect(x0 - 18, by - 30, x1 - x0 + 36, 60), 14, "rr-white", RGBA_TO_COLOR(8, 8, 10, 255), 0.78f);
		UI_NineSliceTint(Rect(x0 - 18, by - 30, x1 - x0 + 36, 60), 14, "rim-white", RGBA_TO_COLOR(58, 58, 69, 255), 1.0f);
		{
			// the timeline: hover thickens it and shows the time under the pointer
			qbool hot = UI_Hover() == HIT_RP_TRACK, held = hot && keydown[K_MOUSE1];
			float th = hot ? 6 : 4, ty = by - 40, fill = t / len;
			qwl_rect_t tr = Rect(x0, ty - th / 2, x1 - x0, th);
			rp_track = Rect(x0, ty - 12, x1 - x0, 24);
			UI_Region(HIT_RP_TRACK, rp_track);
			rp_scrub = hot ? bound(0.0f, (qwl_ui.mx - x0) / (x1 - x0), 1.0f) * len : -1;
			UI_Fill(tr, RGBA_TO_COLOR(255, 255, 255, 40));
			if (rp_scrub >= 0) UI_Fill(Rect(x0, tr.y, (x1 - x0) * rp_scrub / len, th), RGBA_TO_COLOR(255, 255, 255, 50));
			UI_Fill(Rect(x0, tr.y, (x1 - x0) * fill, th), COL_ACCENT);
			UI_PicTint(Rect(x0 + (x1 - x0) * fill - 60, ty - 14, 120, 28), "glow-white", COL_ACCENT, 0.5f);
			UI_Circle(x0 + (x1 - x0) * fill, ty, hot || held ? 8 : 6, COL_WHITE);
			UI_Circle(x0 + (x1 - x0) * fill, ty, hot || held ? 4 : 3, COL_ACCENT);
			if (rp_scrub >= 0) {
				const char *s = FmtClock(rp_scrub);
				qwl_text_t tt = TS(F_DISPLAY, 11, 0.02f, COL_WHITE);
				float w = UI_TextWidth(tt, s) + 16, sx = bound(x0, x0 + (x1 - x0) * rp_scrub / len - w / 2, x1 - w);
				UI_NineSliceTint(Rect(sx, ty - 36, w, 20), 5, "rr-white", RGBA_TO_COLOR(8, 8, 10, 255), 0.9f);
				UI_NineSliceTint(Rect(sx, ty - 36, w, 20), 5, "rim-white", RGBA_TO_COLOR(58, 58, 69, 255), 1.0f);
				UI_TextBox(Rect(sx, ty - 36, w, 20), tt, HA_CENTER, VA_MIDDLE, s);
			}
		}

		// left: skip back, play / pause, skip forward, the clock
		{
			float cy = by, x;
			Draw_RpButton(HIT_RP_BACK, x0 + 16, cy, 16, "icon-skip-back", false);
			Draw_RpButton(HIT_RP_PLAY, x0 + 62, cy, 22, ps.ended ? "icon-restart" : ps.speed > 0 ? "icon-pause" : "icon-play", true);
			Draw_RpButton(HIT_RP_FWD, x0 + 108, cy, 16, "icon-skip-fwd", false);
			x = x0 + 142;
			{
				qwl_text_t a = TS(F_DISPLAY, 15, 0.02f, COL_WHITE), b = TS(F_DISPLAY, 15, 0.02f, COL_FG_DIM);
				x += UI_TextAt(x, cy - UI_CapHeight(a) / 2, a, FmtClock(t));
				UI_TextAt(x + 6, cy - UI_CapHeight(b) / 2, b, va("/ %s", FmtClock(len)));
			}
		}

		// centre: whose eyes — the name between chevrons; it opens the list
		{
			int slots[MAX_CLIENTS], n = Replay_Players(slots), cur = QWL_Clip_Following();
			const char *who = cur >= 0 && cl.players[cur].name[0] ? cl.players[cur].name : ps.clip.perspective;
			qwl_text_t k = TLabel(7.5f, COL_FG_DIM), nt = THead(16, UI_Hover() == HIT_RP_POV ? COL_ACCENT_HOT : COL_WHITE);
			float cx = CW / 2, w = max(170.0f, UI_TextWidth(nt, UI_Upper(who)) + 70);
			qwl_rect_t box = Rect(cx - w / 2, by - 20, w, 40);
			k.track = 0.35f;
			UI_NineSliceTint(box, 20, "rr-white", RGBA_TO_COLOR(8, 8, 10, 255), 0.7f);
			UI_NineSliceTint(box, 20, "rim-white", rp_pick || UI_Hover() == HIT_RP_POV ? COL_ACCENT : RGBA_TO_COLOR(58, 58, 69, 255), 1.0f);
			UI_Region(HIT_RP_POV, box);
			UI_ChevronButton(HIT_RP_PREV, Rect(box.x + 6, box.y + 8, 24, 24), -1);
			UI_ChevronButton(HIT_RP_NEXT, Rect(box.x + box.w - 30, box.y + 8, 24, 24), 1);
			UI_TextBox(Rect(box.x, box.y + 7, box.w, 0), k, HA_CENTER, VA_TOP, "WATCHING");
			UI_TextBox(Rect(box.x + 30, box.y + 18, box.w - 60, 0), nt, HA_CENTER, VA_TOP, UI_Upper(QwPlain(who)));
			// the list: every player, their team's colour, the one watched marked
			if (rp_pick && n) {
				float lw = 240, lh = n * 30 + 16;
				qwl_rect_t lst = Rect(cx - lw / 2, box.y - 10 - lh, lw, lh);
				UI_NineSliceTint(lst, 10, "rr-white", RGBA_TO_COLOR(8, 8, 10, 255), 0.95f);
				UI_NineSliceTint(lst, 10, "rim-white", RGBA_TO_COLOR(58, 58, 69, 255), 1.0f);
				UI_Region(HIT_MODAL, lst);
				for (i = 0; i < n; i++) {
					player_info_t *pl = &cl.players[slots[i]];
					qwl_rect_t row = Rect(lst.x + 8, lst.y + 8 + i * 30, lst.w - 16, 30);
					qbool on = slots[i] == cur, hot = UI_Hover() == HIT_RP_PLAYER0 + i;
					if (hot || on) UI_NineSliceTint(row, 6, "rr-white", on ? RGBA_TO_COLOR(44, 18, 16, 255) : RGBA_TO_COLOR(29, 29, 36, 255), 1.0f);
					UI_Fill(Rect(row.x + 10, row.y + 9, 4, 12), QwBright(pl->topcolor, 255));
					UI_TextAt(row.x + 24, row.y + 15 - UI_CapHeight(TBody(12, 0)) / 2, TBody(12, on ? COL_ACCENT_HOT : COL_WHITE), QwPlain(pl->name));
					UI_TextBox(Rect(row.x, row.y, row.w - 10, row.h), TS(F_DISPLAY, 12, 0.02f, COL_FG_DIM), HA_RIGHT, VA_MIDDLE, va("%d", pl->frags));
					UI_Region(HIT_RP_PLAYER0 + i, row);
				}
			}
		}

		// right: speed, leave
		{
			qwl_text_t st = TLabel(9, COL_FG_DIM);
			float x = x1 - 132 - 14, bw = 40, sx;
			int k;
			Draw_RpPill(HIT_RP_LEAVE, Rect(x1 - 132, by - 17, 132, 34), "LEAVE REPLAY", false);
			// hide: a round chevron-down, its key shown on hover
			Draw_RpButton(HIT_RP_HIDE, x - 16, by, 16, "icon-chevron-down", false);
			if (UI_Hover() == HIT_RP_HIDE) {
				qwl_text_t ht = TLabel(7.5f, COL_WHITE);
				ht.track = 0.25f;
				UI_NineSliceTint(Rect(x - 76, by - 54, 120, 24), 6, "rr-white", RGBA_TO_COLOR(10, 10, 13, 255), 0.92f);
				UI_TextAt(x - 68, by - 42 - UI_CapHeight(ht) / 2, ht, "HIDE CONTROLS");
				Draw_Keycap(x + 14, by - 42, "H", NULL, 1);
			}
			x -= 32 + 14;
			sx = x - 5 * bw - 8;
			UI_NineSliceTint(Rect(sx, by - 17, 5 * bw + 8, 34), 8, "rr-white", RGBA_TO_COLOR(8, 8, 10, 255), 0.7f);
			UI_NineSliceTint(Rect(sx, by - 17, 5 * bw + 8, 34), 8, "rim-white", RGBA_TO_COLOR(58, 58, 69, 255), 1.0f);
			st.track = 0.05f;
			for (k = 0; k < 5; k++) {
				qwl_rect_t b = Rect(sx + 4 + k * bw, by - 13, bw, 26);
				qbool on = ps.speed > 0 && fabs(ps.speed - rp_speeds[k]) < 0.01f;
				const char *lab = k == 0 ? ".25X" : k == 1 ? ".5X" : k == 2 ? "1X" : k == 3 ? "2X" : "4X";
				if (on) UI_NineSliceTint(b, 6, "rr-white", RGBA_TO_COLOR(44, 18, 16, 255), 1.0f);
				st.color = on ? COL_ACCENT_HOT : UI_Hover() == HIT_RP_SPEED0 + k ? COL_WHITE : COL_FG_DIM;
				UI_TextBox(b, st, HA_CENTER, VA_MIDDLE, lab);
				UI_Region(HIT_RP_SPEED0 + k, b);
			}
		}

		// the keys, as keycaps under it all
		{
			static const char *keys[6][2] = { { "SPACE", "NEXT PLAYER" }, { "TAB", "SCORES" }, { "< >", "SEEK" }, { "^ v", "SPEED" }, { "H", "HIDE" }, { "ESC", "LEAVE" } };
			float total = 0, kx;
			int i2;
			qwl_text_t kt = TLabel(8, 0), ct = TLabel(7.5f, 0);
			kt.track = 0.1f; ct.track = 0.25f;
			for (i2 = 0; i2 < 6; i2++) total += max(20.0f, UI_TextWidth(kt, keys[i2][0]) + 12) + 7 + UI_TextWidth(ct, keys[i2][1]) + (i2 < 5 ? 22 : 0);
			kx = CW / 2 - total / 2;
			for (i2 = 0; i2 < 6; i2++) kx += Draw_Keycap(kx, CH - 16, keys[i2][0], keys[i2][1], 0.75f) + 22;
		}

		// the end: hold the frame, offer it again
		if (ps.ended) {
			qwl_rect_t c = RCentered(Rect(0, 0, CW, CH - 120), 360, 150);
			qwl_text_t k = TLabel(9, COL_ACCENT);
			k.track = 0.4f;
			UI_Pic(Rect(c.x - 120, c.y - 80, c.w + 240, c.h + 160), "glow-accent", 0.18f);
			UI_NineSliceTint(c, 14, "rr-white", RGBA_TO_COLOR(8, 8, 10, 255), 0.9f);
			UI_NineSliceTint(c, 14, "rim-white", COL_ACCENT, 0.55f);
			UI_TextBox(Rect(c.x, c.y + 26, c.w, 0), k, HA_CENTER, VA_TOP, "END OF REPLAY");
			UI_TextBox(Rect(c.x + 20, c.y + 46, c.w - 40, 0), THead(18, COL_WHITE), HA_CENTER, VA_TOP, UI_Upper(ps.clip.title));
			Draw_RpPill(HIT_RP_AGAIN, Rect(c.x + 24, c.y + c.h - 54, 150, 36), "WATCH AGAIN", true);
			Draw_RpPill(HIT_RP_LEAVE, Rect(c.x + c.w - 24 - 150, c.y + c.h - 54, 150, 36), "LEAVE", false);
		}
		PopAlpha(old);
	}
}

static void Replay_Activate(int id)
{
	qwl_clip_play_t ps = QWL_Clip_Status();
	Replay_Wake();
	if (id == HIT_RP_PLAY) { if (ps.ended) { QWL_Clip_Seek(0); QWL_Clip_SetSpeed(1); } else Replay_Toggle(); }
	else if (id == HIT_RP_BACK) QWL_Clip_Seek(ps.clip_time - 10);
	else if (id == HIT_RP_FWD) QWL_Clip_Seek(ps.clip_time + 10);
	else if (id == HIT_RP_TRACK) { if (rp_scrub >= 0) QWL_Clip_Seek(rp_scrub); }
	else if (id == HIT_RP_POV) rp_pick = !rp_pick;
	else if (id == HIT_RP_PREV) Replay_Cycle(-1);
	else if (id == HIT_RP_NEXT) Replay_Cycle(1);
	else if (id >= HIT_RP_PLAYER0 && id <= HIT_RP_PLAYER_LAST) {
		int slots[MAX_CLIENTS], n = Replay_Players(slots);
		if (id - HIT_RP_PLAYER0 < n) QWL_Clip_Follow(slots[id - HIT_RP_PLAYER0]);
		rp_pick = false;
	}
	else if (id >= HIT_RP_SPEED0 && id <= HIT_RP_SPEED4) QWL_Clip_SetSpeed(rp_speeds[id - HIT_RP_SPEED0]);
	else if (id == HIT_RP_AGAIN) { QWL_Clip_Seek(0); QWL_Clip_SetSpeed(1); }
	else if (id == HIT_RP_LEAVE) Replay_Leave();
	else if (id == HIT_RP_HIDE) Replay_Hide(true);
	else if (id == HIT_RP_SHOW) Replay_Hide(false);
	if (id != HIT_RP_POV && id != HIT_MODAL && !(id >= HIT_RP_PLAYER0 && id <= HIT_RP_PLAYER_LAST)) rp_pick = false;
}

// Pointer events over a replay: any move shows the controls, a click acts.
qbool Replay_Mouse(const mouse_state_t *ms)
{
	if (fabs(ms->x - rp_last_mx) > 1 || fabs(ms->y - rp_last_my) > 1) {
		Replay_Wake();
		rp_last_mx = (float)ms->x;
		rp_last_my = (float)ms->y;
	}
	if (ms->button_up == 1) {
		if (UI_Hover() != HIT_NONE) Replay_Activate(UI_Hover());
		else rp_pick = false;
	}
	return true;
}

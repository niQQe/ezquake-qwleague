/*
QWLeague screen — a map's scoreboard, as it's won (after Overwatch's, its
stats Quake's): over the map just played, darkened, the map and how it went
for you on top; a header bar naming the columns; your side's rows (blue, you
lit), VS between the sides with each one's frags, then theirs (red). A row:
the side's colour on a tag with the player's place, their portrait, their
name, then their frags, deaths, damage and enemy-weapon damage, the armours
they took (red, yellow, green) and megas, the powerups (quad, pent, ring).
It arrives as Overwatch's does: the ground, the
header dropping in, your side's rows in from the left one after another,
theirs from the right, VS opening between them, the numbers counting up.
The series going on, it gives way to the series' score: each side's name
over its maps won, as they stood before this one, the screen's edges in
their colours; the map's winner's going up, born of the intro's blast.
Then black, SWITCHING MAP, and the next map.

For now a mock (qwl_mock score [mode]): made-up players and stats in the
mode's sizes, over a map of its pool. ESC (or a click) closes it.
*/

#include "qwl_menu.h"

#define SB_HEX_US      0x4aa8ff   // your side...
#define SB_HEX_THEM    0xff5a4a   // ...theirs
#define SB_HEX_HEAD    0xdfe3ea   // the header bar, light...
#define SB_HEX_HEAD_INK 0x2a2d36  // ...its column names dark
#define SB_HEX_RA      0xff5a4a   // the armours' and powerups' colours (Quake's)
#define SB_HEX_YA      0xffd24a
#define SB_HEX_GA      0x5ed36b
#define SB_HEX_MH      0x7cc8ff
#define SB_HEX_QUAD    0x4aa8ff
#define SB_HEX_PENT    0xff5a4a
#define SB_HEX_RING    0xffd24a
#define SB_SIDE_TONE   0.62f      // a row: its side's colour toned this far toward the ground (yours this far: SB_ME_TONE)...
#define SB_ME_TONE     0.25f
#define SB_BAND_TONE   0.12f      // ...a stat group's band a shade darker again
#define SB_W           1180       // the board: this wide at most...
#define SB_W_SHARE     0.7f       // ...this much of the screen
#define SB_HEAD_H      44         // its header bar
#define SB_ROW_H       66         // a row (a side of one: SB_ROW_H1)...
#define SB_ROW_H1      92
#define SB_ROW_GAP     3
#define SB_VS_H        84         // VS between the sides
#define SB_TAG_W       44         // the tag
#define SB_GROUND_DIM  0.62f      // the map under it darkened this much
#define SB_IN_T        0.32f      // each thing arriving takes this...
#define SB_HEAD_AT     0.15f      // ...the header from here...
#define SB_ROWS_AT     0.3f       // ...your rows from here, one after another...
#define SB_THEM_AT     0.55f      // ...theirs from here...
#define SB_STAGGER     0.045f
#define SB_SLIDE       70         // ...each from this far out
#define SB_VS_AT       0.45f      // VS opening from here
#define SB_COUNT_T     0.6f       // the numbers counting up over this
#define SB_PLAYERS     8
#define SB_FRAGS_PX    52         // each side's frags either side of VS: this big, this far off its middle
#define SB_FRAGS_DX    80
#define SB_BOARD_SECS  4.5f       // the series going on: the board this long, going over...
#define SB_OUT_T       0.4f
#define SB_S_IN_AT     0.15f      // ...the series' score from its start: the sides' names and scores in from here...
#define SB_S_SLIDE     60         // ...from this far off the middle...
#define SB_S_POOL      0.3f       // ...each side's light on its edge (Draw_SbEdgeLight) reaching in this far (of the width)...
#define SB_S_BEAMS_A   0.55f      // ...its beams this strong, its shine this...
#define SB_S_SHINE_A   0.45f
#define SB_S_LIGHT_UP  1.6f       // ...the map's winner's this much stronger once its score's gone up
#define SB_S_UP_AT     1.0f       // ...the map's winner's going up this long in (born of the blast), rolling over...
#define SB_S_ROLL_T    0.3f
#define SB_S_COOL_T    0.7f       // ...white-hot, cooling over this...
#define SB_S_SECS      3.4f       // ...it all this long (then the switch)
#define SB_S_PX        200        // a side's score this big (the canvas is 720 tall: 600 pixels at 4K, under qwl_text.c's QT_MAX_PX), its middle this far off the screen's...
#define SB_S_DX        125
#define SB_S_NAME_PX   26         // ...its name over it
#define SB_S_HEAD_PX   22         // ...the map over it all
#define SB_NEXT_SECS   (SB_BOARD_SECS + SB_S_SECS)   // the next map in (KTX loads it 1 s + demo_scoreslength in, 6 on ours: under all this)...
#define SB_CLOSE_SECS  15.0f      // ...the series over: the server closing in (KTX's)...
#define SB_SWITCH_MOCK 2.5f       // the switch (the mock's: the next map loading this long)...
#define SB_SWITCH_HOLD 0.4f       // ...black at least this long...
#define SB_SWITCH_OUT  0.6f       // ...then going over this
#define SB_NEXT_R      60         // ...said top right, this far in, this far down
#define SB_NEXT_Y      40

typedef enum { SC_FRAGS, SC_DEATHS, SC_DMG, SC_EWEP, SC_RA, SC_YA, SC_GA, SC_MH, SC_QUAD, SC_PENT, SC_RING, SC_COUNT } sb_col_t;

static const struct { const char *head; unsigned hex; float w; int group; } sb_cols[SC_COUNT] = {
	{ "F", 0, 64, 0 }, { "D", 0, 56, 0 }, { "DMG", 0, 96, 0 }, { "EWEP", 0, 88, 0 },
	{ "RA", SB_HEX_RA, 52, 1 }, { "YA", SB_HEX_YA, 52, 1 }, { "GA", SB_HEX_GA, 52, 1 }, { "MH", SB_HEX_MH, 52, 1 },
	{ "Q", SB_HEX_QUAD, 44, 2 }, { "P", SB_HEX_PENT, 44, 2 }, { "R", SB_HEX_RING, 44, 2 },
};

typedef struct {
	char name[40], avatar[64];
	int  team, stat[SC_COUNT];
	qbool me;
} sb_player_t;

TRANSIENT static struct {
	double at;                 // up since (0: not up)
	int    n, n_us;            // players; yours (first, then theirs)
	sb_player_t p[SB_PLAYERS];
	char   map[24], side[2][40];   // the map; each side's name (1on1: the player's)
	int    map_no, maps;       // its place in the series, of...
	int    won_us, won_them;   // ...the maps each side had won before it
	qbool  real;               // from the game (else the mock's)
	double switch_at, done_at; // the switch to the next map: begun (0: not yet), the next map up (0: not yet)
} sb;

// What this client has seen of its match's series (KTX keeps the series'
// score to itself): the match, each side's maps won, the map last shown.
TRANSIENT static struct {
	int  session, won_us, won_them;
	char last_map[24];
} sb_seen;

static const char *const sb_names[] = { "bps", "Milton", "ParadokS", "Peppe", "reppie", "LocKtar", "Blaze", "Xantom", "Gnosis", "Trick" };

static color_t Sb_Mix(unsigned a, unsigned b, float k)
{
	int i;
	unsigned out = 0;
	for (i = 0; i <= 16; i += 8)
		out |= (unsigned)((((a >> i) & 0xff) * (1 - k) + ((b >> i) & 0xff) * k)) << i;
	return QWL_RGB(out, 255);
}

static int Sb_ByFrags(const void *a, const void *b)
{
	return ((const sb_player_t *)b)->stat[SC_FRAGS] - ((const sb_player_t *)a)->stat[SC_FRAGS];
}

static int Sb_TeamFrags(int team)
{
	int i, n = 0;
	for (i = 0; i < sb.n; i++) if (sb.p[i].team == team) n += sb.p[i].stat[SC_FRAGS];
	return n;
}

// The mock's match: the mode's sides, you among yours, made-up stats a
// player of that kind could have, a map of the mode's pool; each side by
// frags.
void Scoreboard_Mock(int mode)
{
	qwl_me_t me = QWL_API_Me();
	int side = max(1, qwl_mock_modes[mode].team_size), i, k;
	unsigned seed = (unsigned)(curtime * 1000);
	static const char *maps[] = { "dm2", "dm3", "e1m2", "aerowalk", "ztndm3", "schloss" };
	memset(&sb, 0, sizeof(sb));
	sb.n = min(2 * side, SB_PLAYERS);
	sb.n_us = sb.n / 2;
	for (i = 0; i < sb.n; i++) {
		sb_player_t *p = &sb.p[i];
		float skill = 0.5f + Hash01((int)seed + i * 7);
		p->team = i < sb.n_us ? 1 : 2;
		p->me = i == 0;
		strlcpy(p->name, p->me ? me.username : sb_names[(seed + i) % (sizeof(sb_names) / sizeof(sb_names[0]))], sizeof(p->name));
		strlcpy(p->avatar, p->me ? me.avatar_id : va("avatar-%d", 1 + (int)((seed / 7 + i * 13) % 60)), sizeof(p->avatar));
		p->stat[SC_FRAGS] = (int)(skill * (side == 1 ? 30 : 22));
		p->stat[SC_DEATHS] = (int)((1.6f - skill) * (side == 1 ? 24 : 18));
		p->stat[SC_DMG] = p->stat[SC_FRAGS] * 120 + (int)(1500 * Hash01((int)seed + i * 13));
		p->stat[SC_EWEP] = (int)(p->stat[SC_DMG] * (0.1f + 0.25f * Hash01((int)seed + i * 17)));
		for (k = SC_RA; k <= SC_MH; k++) p->stat[k] = (int)(skill * 6 * Hash01((int)seed + i * 19 + k));
		for (k = SC_QUAD; k <= SC_RING; k++) p->stat[k] = (int)(skill * 2.4f * Hash01((int)seed + i * 23 + k));
	}
	qsort(sb.p, sb.n_us, sizeof(sb.p[0]), Sb_ByFrags);
	qsort(sb.p + sb.n_us, sb.n - sb.n_us, sizeof(sb.p[0]), Sb_ByFrags);
	strlcpy(sb.map, maps[seed % (sizeof(maps) / sizeof(maps[0]))], sizeof(sb.map));
	strlcpy(sb.side[0], side == 1 ? sb.p[0].name : "Clan 1", sizeof(sb.side[0]));
	strlcpy(sb.side[1], side == 1 ? sb.p[1].name : "Clan 2", sizeof(sb.side[1]));
	sb.maps = 3;
	sb.map_no = 1 + (int)(seed % 2);   // map 1 or 2, the series going on: on map 2, the map before it won by this one's loser
	sb.won_us = sb.map_no == 2 && Sb_TeamFrags(1) <= Sb_TeamFrags(2);
	sb.won_them = sb.map_no - 1 - sb.won_us;
	sb.at = curtime;
}

static void Scoreboard_Close(void)
{
	sb.at = 0;
}

// A map of your match just ended (its server's intermission): the board from
// the game — everyone on the server (bots too) with their side and frags, the
// roster's portraits for those it has; the stats the client isn't sent (KTX
// posts them to the brain) left out for now. Once a map. False when it's been
// shown for this one already.
qbool Scoreboard_FromGame(const qwl_mm_t *mt)
{
	char my_team[MAX_INFO_KEY];
	int i, k, c, a = 0, b = 0;
	if (mt->session_id != sb_seen.session) { memset(&sb_seen, 0, sizeof(sb_seen)); sb_seen.session = mt->session_id; }
	if (!strcmp(sb_seen.last_map, host_mapname.string)) return false;
	strlcpy(sb_seen.last_map, host_mapname.string, sizeof(sb_seen.last_map));
	memset(&sb, 0, sizeof(sb));
	strlcpy(my_team, Info_ValueForKey(cl.players[cl.playernum].userinfo, "team"), sizeof(my_team));
	for (k = 0; k < 2; k++) {   // yours, then theirs
		for (i = 0; i < MAX_CLIENTS && sb.n < SB_PLAYERS; i++) {
			player_info_t *pi = &cl.players[i];
			qbool ours = i == cl.playernum || (my_team[0] && !strcmp(Info_ValueForKey(pi->userinfo, "team"), my_team));
			sb_player_t *p;
			int j;
			if (!pi->name[0] || pi->spectator || ours != (k == 0)) continue;
			p = &sb.p[sb.n++];
			p->team = ours ? 1 : 2;
			p->me = i == cl.playernum;
			strlcpy(p->name, pi->name, sizeof(p->name));
			for (j = 0; j < mt->n_players; j++) if (!strcasecmp(mt->players[j].name, pi->name)) strlcpy(p->avatar, mt->players[j].avatar, sizeof(p->avatar));
			for (c = 0; c < SC_COUNT; c++) p->stat[c] = -1;   // not sent to the client
			p->stat[SC_FRAGS] = pi->frags;
			if (ours) a += pi->frags; else b += pi->frags;
		}
		if (k == 0) sb.n_us = sb.n;
	}
	for (k = 0; k < 2; k++) {   // each side's name: a team's (its players' team), a player's own (1on1)
		const sb_player_t *p = k == 0 ? &sb.p[0] : &sb.p[sb.n_us];
		if (k == 0 ? !sb.n_us : sb.n == sb.n_us) continue;
		if (max(sb.n_us, sb.n - sb.n_us) > 1) {
			for (i = 0; i < MAX_CLIENTS; i++) if (!strcmp(cl.players[i].name, p->name)) strlcpy(sb.side[k], Info_ValueForKey(cl.players[i].userinfo, "team"), sizeof(sb.side[k]));
		}
		if (!sb.side[k][0]) strlcpy(sb.side[k], p->name, sizeof(sb.side[k]));
	}
	qsort(sb.p, sb.n_us, sizeof(sb.p[0]), Sb_ByFrags);
	qsort(sb.p + sb.n_us, sb.n - sb.n_us, sizeof(sb.p[0]), Sb_ByFrags);
	strlcpy(sb.map, host_mapname.string, sizeof(sb.map));
	sb.maps = max(1, mt->n_series);
	for (i = 0, sb.map_no = sb_seen.won_us + sb_seen.won_them + 1; i < mt->n_series; i++) if (!strcmp(mt->series[i], sb.map)) sb.map_no = i + 1;
	sb.won_us = sb_seen.won_us;   // as it stood before this map...
	sb.won_them = sb_seen.won_them;
	sb_seen.won_us += a > b;      // ...and after it, for the next
	sb_seen.won_them += b > a;
	sb.real = true;
	sb.at = curtime;
	return true;
}

static float Sb_In(float t, float at)
{
	return EaseOutCubic(Clamp01((t - at) / SB_IN_T));
}

// The stat columns' x (their middles) across the board from x0, right to left
// from its end cell: filled into cx[], returns where the name's room ends.
static float Sb_Columns(qwl_rect_t board, float *cx)
{
	float x = board.x + board.w - 16;
	int c;
	for (c = SC_COUNT - 1; c >= 0; c--) {
		cx[c] = x - sb_cols[c].w / 2;
		x -= sb_cols[c].w + (c > 0 && sb_cols[c - 1].group != sb_cols[c].group ? 14 : 0);
	}
	return x;
}

// A player's row: the tag (their side's colour, their place), the portrait,
// the name, the stats (the pickups on a band of their own).
static void Draw_SbRow(qwl_rect_t r, const sb_player_t *p, int place, const float *cx, float name_end, float count)
{
	unsigned side = p->team == 1 ? SB_HEX_US : SB_HEX_THEM;
	color_t plate = Sb_Mix(side, QWL_HEX_BG, p->me ? SB_ME_TONE : SB_SIDE_TONE);
	color_t band = Sb_Mix(side, QWL_HEX_BG, (p->me ? SB_ME_TONE : SB_SIDE_TONE) + SB_BAND_TONE);
	qwl_rect_t tag = Rect(r.x, r.y, SB_TAG_W, r.h), face = Rect(tag.x + tag.w, r.y, r.h, r.h);
	qwl_text_t nt = THead(r.h * 0.36f, COL_WHITE), vt = THead(r.h * 0.3f, COL_WHITE), pt = THead(r.h * 0.3f, COL_WHITE);
	int c, g;
	UI_Fill(r, plate);
	for (g = 0; g < 3; g++) {   // the stat groups' bands
		float x0 = 1e9f, x1 = -1e9f;
		for (c = 0; c < SC_COUNT; c++) if (sb_cols[c].group == g) { x0 = min(x0, cx[c] - sb_cols[c].w / 2); x1 = max(x1, cx[c] + sb_cols[c].w / 2); }
		if (g == 1) UI_Fill(Rect(x0 - 7, r.y, x1 - x0 + 14, r.h), band);
	}
	UI_Fill(tag, QWL_RGB(side, 255));
	UI_TextBox(tag, pt, HA_CENTER, VA_MIDDLE, va("%d", place));
	UI_Fill(face, Sb_Mix(side, QWL_HEX_BG, 0.8f));
	UI_AvatarSquare(RInset(face, r.h * 0.08f), p->avatar, 1.0f);
	UI_TextBox(Rect(face.x + face.w + 20, r.y, name_end - face.x - face.w - 30, r.h), nt, HA_LEFT, VA_MIDDLE, UI_Upper(p->name));
	for (c = 0; c < SC_COUNT; c++) {
		int v = (int)(p->stat[c] * count + 0.5f);
		if (p->stat[c] < 0) {   // not known (the game's board: the client isn't sent it)
			vt.color = COL_FG_DIM;
			UI_TextBox(Rect(cx[c] - sb_cols[c].w / 2, r.y, sb_cols[c].w, r.h), vt, HA_CENTER, VA_MIDDLE, "-");
			continue;
		}
		vt.color = c >= SC_RA && v > 0 ? QWL_RGB(sb_cols[c].hex, 255) : v > 0 || c < SC_RA ? COL_WHITE : COL_FG_DIM;
		UI_TextBox(Rect(cx[c] - sb_cols[c].w / 2, r.y, sb_cols[c].w, r.h), vt, HA_CENTER, VA_MIDDLE, c == SC_DMG || c == SC_EWEP ? FmtThousands(v) : va("%d", v));
	}
	if (p->me) UI_NineSliceTint(r, 8, "rim-white-6", COL_WHITE, 0.9f);   // you, edged
}

// Either side of VS: each side's frags this map, counting up.
static void Draw_SbFrags(float cx, float cy, float t)
{
	int a = Sb_TeamFrags(1), b = Sb_TeamFrags(2), side;
	qwl_text_t ft = THead(SB_FRAGS_PX, COL_WHITE);
	float count = EaseOutCubic(Clamp01((t - SB_VS_AT) / SB_COUNT_T));
	for (side = 1; side <= 2; side++) {
		ft.color = QWL_RGB(side == 1 ? SB_HEX_US : SB_HEX_THEM, 255);
		UI_TextBox(Rect(side == 1 ? cx - SB_FRAGS_DX - 160 : cx + SB_FRAGS_DX, cy - 40, 160, 80), ft, side == 1 ? HA_RIGHT : HA_LEFT, VA_MIDDLE,
		           va("%d", (int)((side == 1 ? a : b) * count + 0.5f)));
	}
}

// Whether the series goes on after this map (else the server closes).
static qbool Sb_SeriesOn(void)
{
	int a = Sb_TeamFrags(1), b = Sb_TeamFrags(2), clinch = sb.maps / 2 + 1;
	return !(sb.map_no >= sb.maps || sb.won_us + (a > b) >= clinch || sb.won_them + (b > a) >= clinch);
}

// Top right: what's next and in how long — the next map loading (KTX holds
// the scoreboard 1 s + its demo_scoreslength between a series' maps), or the
// series over and the server closing (KTX's 15 s).
static void Draw_SbNext(float t)
{
	qbool over = !Sb_SeriesOn();
	float left = max(0.0f, (over ? SB_CLOSE_SECS : SB_NEXT_SECS) - t), e = Sb_In(t, SB_HEAD_AT), o = PushAlpha(e);
	qwl_text_t k = TLabel(12, COL_FG_2), n = THead(52, COL_WHITE);
	k.track = 0.3f;
	UI_TextBox(Rect(CW - SB_NEXT_R - 400, SB_NEXT_Y, 400, 18), k, HA_RIGHT, VA_MIDDLE, over ? "SERIES OVER  -  THE SERVER CLOSES IN" : va("MAP %d OF %d IN", sb.map_no + 1, sb.maps));
	UI_TextBox(Rect(CW - SB_NEXT_R - 400, SB_NEXT_Y + 22, 400, 56), n, HA_RIGHT, VA_MIDDLE, va("%d", (int)ceil(left)));
	PopAlpha(o);
}

static void Draw_SbBoard(float t);

// The ground: the map just played, darkened.
static void Draw_SbGround(float t)
{
	const char *shot = va("mapshot/%s", sb.map);
	float w = max((float)CW, CH * 16.0f / 9), h = w * 9 / 16, e = EaseOutCubic(Clamp01(t / 0.4f));
	UI_Fill(Rect(0, 0, CW, CH), COL_BLACK);
	UI_Pic(Rect((CW - w) / 2, (CH - h) / 2, w, h), UI_PicExists(shot) ? shot : "mapshot/_none", e);
	UI_Fill(Rect(0, 0, CW, CH), QWL_RGB(0x000000, (int)(255 * SB_GROUND_DIM * e)));
}

// A side's light on its edge of the screen, after the hex frames' column
// laid along it: beams standing on the edge and reaching in, the side's
// colour paling to white, swelling and dimming on their own (a 4 s loop);
// thin white ones and washes coming and going over them (7 s: the two repeat
// together only every 28 s); a faint glare along the edge. k: its strength
// (the winner's swelling).
static void Draw_SbEdgeLight(qbool right, float k)
{
	const char *sd = right ? "them" : "us", *r = right ? "-r" : "";
	qwl_rect_t box = Rect(right ? CW - CW * SB_S_POOL : 0, 0, CW * SB_S_POOL, CH);
	UI_BlendAdd();
	UI_PicTint(Rect(right ? CW - CW * SB_S_POOL * 0.5f : 0, 0, CW * SB_S_POOL * 0.5f, CH), right ? "edge-glare-r" : "edge-glare",
	           QWL_RGB(right ? SB_HEX_THEM : SB_HEX_US, 255), 0.12f * k);
	UI_AnimBlend(box, va("edgelive-%s-beams%s", sd, r), SB_S_BEAMS_A * k);
	UI_AnimBlend(box, va("edgelive-%s-shine%s", sd, r), SB_S_SHINE_A * k);
	UI_BlendNormal();
}

// The series' score, t seconds up: the screen's edges lit in the sides'
// colours; each side's name over its maps won as they stood before this one,
// in from either side; then the map's winner's going up — the blast at it,
// the old number rolling up and away, the new one born of it white-hot,
// cooling to its side's colour.
static void Draw_SbScore(float t)
{
	int a = Sb_TeamFrags(1), b = Sb_TeamFrags(2), side;
	float e = EaseOutCubic(Clamp01((t - SB_S_IN_AT) / SB_IN_T)), o = PushAlpha(Clamp01(t / SB_OUT_T));
	float roll = Clamp01((t - SB_S_UP_AT) / SB_S_ROLL_T), hot = 1 - EaseInOutCubic(Clamp01((t - SB_S_UP_AT) / SB_S_COOL_T));
	float cy = CH * 0.52f;
	qwl_text_t nt = THead(SB_S_PX, COL_WHITE), st = THead(SB_S_NAME_PX, COL_WHITE), k = TLabel(SB_S_HEAD_PX, COL_FG_2);
	for (side = 0; side < 2; side++) {   // each side's light on its edge, the map's winner's swelling as its score goes up
		qbool won = side == 0 ? a > b : b > a;
		float up = won ? 1 + (SB_S_LIGHT_UP - 1) * EaseOutCubic(Clamp01((t - SB_S_UP_AT) / SB_S_COOL_T)) : 1;
		Draw_SbEdgeLight(side == 1, e * up);
	}
	k.track = 0.35f;
	UI_TextBox(Rect(0, cy - SB_S_PX * 0.6f - SB_S_NAME_PX - 60, CW, SB_S_HEAD_PX * 1.4f), k, HA_CENTER, VA_MIDDLE, va("MAP %d OF %d  -  %s", sb.map_no, sb.maps, UI_Upper(sb.map)));
	for (side = 0; side < 2; side++) {
		unsigned hex = side == 0 ? SB_HEX_US : SB_HEX_THEM;
		int was = side == 0 ? sb.won_us : sb.won_them;
		qbool won = side == 0 ? a > b : b > a;
		float x = CW / 2 + (side == 0 ? -1 : 1) * (SB_S_DX + SB_S_SLIDE * (1 - e)), w = SB_S_DX * 1.8f;
		qwl_rect_t box = Rect(x - w / 2, cy - SB_S_PX * 0.6f, w, SB_S_PX * 1.2f);
		float io = PushAlpha(e);
		st.color = QWL_RGB(hex, 255);
		UI_TextBox(Rect(x - CW * 0.2f, box.y - SB_S_NAME_PX - 6, CW * 0.4f, SB_S_NAME_PX), st, HA_CENTER, VA_MIDDLE, UI_Upper(sb.side[side]));
		nt.color = won || roll <= 0 ? QWL_RGB(hex, 255) : Sb_Mix(hex, QWL_HEX_BG, 0.35f);   // (the map's loser's settling darker)
		if (!won || roll <= 0) {
			UI_TextBox(box, nt, HA_CENTER, VA_MIDDLE, va("%d", was));
		} else {   // rolling up: the old away above, the new up from below, white-hot
			float u = EaseOutCubic(roll), d = SB_S_PX * 1.1f;
			UI_ClipBegin(box);
			{
				float ro = PushAlpha(1 - u);
				UI_TextBox(Rect(box.x, box.y - d * u, box.w, box.h), nt, HA_CENTER, VA_MIDDLE, va("%d", was));
				PopAlpha(ro);
			}
			nt.color = Sb_Mix(hex, 0xffffff, hot);
			UI_TextBox(Rect(box.x, box.y + d * (1 - u), box.w, box.h), nt, HA_CENTER, VA_MIDDLE, va("%d", was + 1));
			UI_ClipEnd();
		}
		PopAlpha(io);
		if (won && t > SB_S_UP_AT - 0.1f) {   // the blast it's born of (its burst peaks as it rolls)
			Draw_Blast(x, cy, t - (SB_S_UP_AT - 0.1f), CH * 0.6f);
			if (hot > 0) {
				UI_BlendAdd();
				UI_PicTint(RCentered(Rect(x, cy, 0, 0), SB_S_PX * 2.4f, SB_S_PX * 2), "glow-white", QWL_RGB(hex, 255), hot * 0.5f);
				UI_BlendNormal();
			}
		}
	}
	{   // between them
		float io = PushAlpha(e);
		nt.color = COL_FG_DIM;
		UI_TextBox(Rect(CW / 2 - 40, cy - SB_S_PX * 0.6f, 80, SB_S_PX * 1.2f), nt, HA_CENTER, VA_MIDDLE, ":");
		PopAlpha(io);
	}
	PopAlpha(o);
}

// The board, then (the series going on) the series' score; the countdown out: the screen going to black and
// SWITCHING MAP over it while the next map loads, then all of it going, the
// game (the next map) coming up. The mock's load takes SB_SWITCH_MOCK.
// True while it is (the screen draws only it).
qbool Scoreboard_Draw(void)
{
	float t, ts, out;
	if (!sb.at) return false;
	t = (float)(curtime - sb.at);
	if (Sb_SeriesOn()) {   // the switch: from the countdown's end (or the server already changing map)...
		if (!sb.switch_at && t >= SB_NEXT_SECS) sb.switch_at = curtime;   // (the server's next map loading under it meanwhile)
		if (sb.switch_at && !sb.done_at && curtime - sb.switch_at > JOIN_BLACK_T + SB_SWITCH_HOLD
		    && (sb.real ? cls.state == ca_active && strcmp(host_mapname.string, sb.map) : curtime - sb.switch_at >= SB_SWITCH_MOCK))
			sb.done_at = curtime;   // ...to the next map up (the mock's: a while)
	}
	ts = sb.switch_at ? (float)(curtime - sb.switch_at) : -1;
	if (ts < JOIN_BLACK_T) {   // (once the switch is black, all of it's gone)
		qbool on = Sb_SeriesOn();
		float bo = on ? 1 - Clamp01((t - SB_BOARD_SECS) / SB_OUT_T) : 1;
		Draw_SbGround(t);
		if (bo > 0) {
			float o = PushAlpha(bo);
			Draw_SbBoard(t);
			PopAlpha(o);
		}
		if (on && t >= SB_BOARD_SECS) Draw_SbScore(t - SB_BOARD_SECS);
		Draw_SbNext(t);
	}
	if (ts < 0) return true;
	out = sb.done_at ? 1 - EaseInOutCubic(Clamp01((float)(curtime - sb.done_at) / SB_SWITCH_OUT)) : 1;
	if (out <= 0) {   // the next map's up: done, the game it is
		qbool real = sb.real;
		Scoreboard_Close();
		if (real) M_LeaveMenus();
		return false;
	}
	{
		float o = PushAlpha(out);
		Draw_JoinModal(ts, "SWITCHING MAP");
		PopAlpha(o);
	}
	return true;
}

// The board itself, t seconds up.
static void Draw_SbBoard(float t)
{
	float rh, bw, y, cx[SC_COUNT], name_end;
	qwl_rect_t board;
	int i, them_n;
	them_n = sb.n - sb.n_us;
	rh = max(sb.n_us, them_n) <= 1 ? SB_ROW_H1 : SB_ROW_H;
	bw = min((float)SB_W, CW * SB_W_SHARE);
	board = Rect((CW - bw) / 2, 0, bw, SB_HEAD_H + (sb.n_us + them_n) * (rh + SB_ROW_GAP) + SB_VS_H);
	board.y = (CH - board.h) / 2 + 30;
	name_end = Sb_Columns(board, cx);
	{   // above it: the map, and how it went for you
		float e = Sb_In(t, 0.05f), o = PushAlpha(e);
		int a = Sb_TeamFrags(1), b = Sb_TeamFrags(2);
		qwl_text_t k = TLabel(13, COL_FG_2), w = THead(44, a >= b ? COL_WIN : COL_LOSS);
		k.track = 0.35f;
		UI_TextBox(Rect(board.x, board.y - 104 - 16 * (1 - e), board.w, 20), k, HA_LEFT, VA_MIDDLE, va("MAP %d OF %d  -  %s", sb.map_no, sb.maps, UI_Upper(sb.map)));
		UI_TextBox(Rect(board.x, board.y - 82 - 16 * (1 - e), board.w, 56), w, HA_LEFT, VA_MIDDLE, a >= b ? "VICTORY" : "DEFEAT");
		PopAlpha(o);
	}
	{   // the header bar: the columns' names
		float e = Sb_In(t, SB_HEAD_AT), o = PushAlpha(e);
		qwl_rect_t h = Rect(board.x, board.y - 18 * (1 - e), board.w, SB_HEAD_H);
		qwl_text_t ht = THead(17, QWL_RGB(SB_HEX_HEAD_INK, 255));
		int c;
		UI_Fill(h, QWL_RGB(SB_HEX_HEAD, 255));
		for (c = 0; c < SC_COUNT; c++) {
			ht.color = sb_cols[c].hex ? Sb_Mix(sb_cols[c].hex, SB_HEX_HEAD_INK, 0.25f) : QWL_RGB(SB_HEX_HEAD_INK, 255);
			UI_TextBox(Rect(cx[c] - sb_cols[c].w / 2, h.y, sb_cols[c].w, h.h), ht, HA_CENTER, VA_MIDDLE, sb_cols[c].head);
		}
		PopAlpha(o);
	}
	y = board.y + SB_HEAD_H + SB_ROW_GAP;
	for (i = 0; i < sb.n; i++) {   // the rows: yours in from the left, then theirs from the right, one after another
		qbool theirs = i >= sb.n_us;
		float at = theirs ? SB_THEM_AT + (i - sb.n_us) * SB_STAGGER : SB_ROWS_AT + i * SB_STAGGER, e = Sb_In(t, at), o;
		float count = EaseOutCubic(Clamp01((t - at) / SB_COUNT_T));
		if (i == sb.n_us) {   // between the sides: VS, its lines opening out, the series' score either side
			float ve = EaseOutCubic(Clamp01((t - SB_VS_AT) / 0.4f)), vy = y + SB_VS_H / 2, lw = (board.w / 2 - 150) * ve;
			float vo = PushAlpha(ve), mw = 120, mh = mw * 420 / 640;
			UI_Fill(Rect(board.x + board.w / 2 - 150 - lw, vy - 1, lw, 2), COL_RULE);
			UI_Fill(Rect(board.x + board.w / 2 + 150, vy - 1, lw, 2), COL_RULE);
			UI_Pic(Rect(board.x + board.w / 2 - mw / 2, vy - mh / 2, mw, mh), "vs-mark", 1.0f);
			Draw_SbFrags(board.x + board.w / 2, vy, t);
			PopAlpha(vo);
			y += SB_VS_H;
		}
		if (e > 0) {
			o = PushAlpha(e);
			Draw_SbRow(Rect(board.x + (theirs ? 1 : -1) * SB_SLIDE * (1 - e), y, board.w, rh), &sb.p[i], theirs ? i - sb.n_us + 1 : i + 1, cx, name_end, count);
			PopAlpha(o);
		}
		y += rh + SB_ROW_GAP;
	}
}

// The match over (the series done, its server gone): the board goes with it.
void Scoreboard_MatchOver(void)
{
	if (sb.real) Scoreboard_Close();
}

// ESC (or a click: the backdrop) closes it.
qbool Scoreboard_Key(int key)
{
	if (!sb.at) return false;
	if (key == K_ESCAPE || key == K_MOUSE1 || key == K_ENTER || key == K_SPACE) Scoreboard_Close();
	return true;
}

/*
QWLeague match — 2. the lobby, after the ready modal (Overwatch's map vote, the
web's ballot): on the ground's greys the modal laid, VOTE FOR YOUR MAPS and the
seconds left, its bars either side shrinking as they run; every map in the
mode's season pool (/api/season/maps) as a card — its shot, its name, its
chance of being played, a pick and a ban; your side down the left, theirs
down the right, a portrait and a name each in its side's colour.

The vote is the web's (backend config.py, frontend mapVote.ts): each player
picks and bans a few maps (2 + 2, fewer on a small pool), each on a distinct
map; a map weighs the mode's multiplier to the power of its picks less its
bans, and the best of 3's maps are drawn by weight without replacement — the
chance on a card is that draw's, worked out exactly. What arrives does so in
turn under VOTE FOR YOUR MAPS (a phase's band, Overwatch's), dimmed till it goes:
the title, the sides, the maps one by one. The last seconds tick, their figures
flashing. The time out, VOTE CLOSED (the band in red) and, as it goes, the
maps drawn revealed (qwl_match_reveal.c), then ENTERING GAME. (Mock: the
others vote as the time runs.)
*/

#include "qwl_match_internal.h"

#define LB_HEX_BEZEL  0x3a3f52   // a map's card: its frame's band (picked, white; drawn, green)...
#define LB_HEX_BEZEL_HOT 0x5c6380 // ...lighter under the pointer...
#define LB_HEX_BANNED 0x7a2a32   // ...yours banned
#define LB_FRAME_CELL 16         // the frame (qwl_assets.py's lobby_frame): a corner's cell...
#define LB_FRAME_IN   9.5f       // ...the shot this far in, its corners this round...
#define LB_FRAME_R    6.5f
#define LB_SHOT_DIM   0.55f      // the shot under a card's name, chance and votes: dimmed in the card's colour this much...
#define LB_SHOT_DIM_HOT 0.12f    // ...hardly at all under the pointer, the band lighter, the line white
#define LB_CHANCE_HIGH 1.25f     // a map's chance this much over an even share green, this much under red...
#define LB_CHANCE_LOW  0.75f
#define LB_CHANCE_POP  0.14f     // ...as it moves it pops this long...
#define LB_CHANCE_GROW 0.3f      // ...growing this much at most
#define LB_MAPS       QWL_POOL_MAPS
#define LB_JOIN_CONNECT_AT 1.0f  // (live) the server joined this long into ENTERING GAME (Lobby_JoinAt)
#define LB_CLOCK_LAST 5          // the vote's last seconds: each ticks (QWL_SND_CLOCK), its figures flashing white...
#define LB_HIT_AT     0.25f    // the hit under it: this long after its band lands...
#define LB_VOICE_AT   0.9f     // ...the announcer saying VOTE FOR YOUR MAPS once the words have slid in (PB_TEXT_AT + PB_TEXT_T)
#define LB_BAND_SECS  3.1f     // ...its band up this long: the announcer done (~2.4 s in) before what it says fades
#define LB_CLOCK_T    0.35f      // ...back to the accent over this
#define LB_REVEAL_AT  (PHASE_SECS - 0.3f)   // the draw: VOTE CLOSED, the maps drawn revealed under it as it goes
#define LB_WAIT_DIM   110        // a map once the vote's closed: the ground laid over it this much
#define LB_ONE_COL    4          // the maps a row each, stacked between the sides: in one column up to this many, else two (the first the longer)...
#define LB_GRID_W     1080       // ...in this much of the width at most, kept this far off the sides' names...
#define LB_GRID_CLEAR 48
#define LB_COL_W      400        // ...a column at most this wide...
#define LB_COL_GAP    16
#define LB_CARD_H     76         // ...a row this tall at most (less, should they not all fit)
#define LB_GAP        8
#define LB_HEAD_H     150        // the title and its frame above the maps, the ballot and its below: this much room kept for each (from the bar, from the foot)
#define LB_SIDE_X     110        // a side this far in from the screen's edge
#define LB_MODE_H     54         // the mode (Overwatch's ROLE QUEUE) at the top left, over your side: this tall...
#define LB_MODE_Y     24         // ...this far under the bar, what it is under it
#define LB_MODE_SLIDE 30         // ...sliding in from this far left
#define LB_FACE_LINE  0.025f     // a portrait's frame, in the side's colour: this thin (of the slot)...
#define LB_FACE_GAP   0.05f      // ...this far off the portrait
#define LB_SIDE_ELO   0.62f      // a player's elo under their name, this much its size
#define LB_SIDE_ROW_GAP 20       // a player down a side: their portrait (lb_side_face: the fewer a side, the larger), this under it
#define LB_BAR_W      160        // the title's bars (fuses), each, at the start...
#define LB_FUSE_H     9          // ...this thick...
#define LB_FUSE_BURNT 0.82f      // ...what's burnt of them toned this far toward the ground...
#define LB_FUSE_HEAT  44         // ...hotter this far up to where they burn, cooling this far behind it...
#define LB_FUSE_COOL  70
#define LB_FUSE_SLICES 40        // ...(in this many steps)
#define LB_FUSE_FLARE 64         // ...their burning ends' flare, this big...
#define LB_FUSE_SPARKS 22        // ...sparks off them, falling at this...
#define LB_FUSE_FALL  320
#define LB_FUSE_EMBERS 6         // ...embers drifting up...
#define LB_FUSE_BURST 0.85f      // ...flaring up once every this long
#define LB_IN_T       0.35f      // what arrives takes this
#define LB_HEX_FRAME  0x2d4f86   // the title's frame (Draw_LbFrame, measured off Overwatch's): a thin line this colour...
#define LB_HDR_LINE   2          // ...this thick...
#define LB_HDR_UP     17         // ...over the fuses this far above their middle...
#define LB_HDR_DOWN   41         // ...out at the screen's edges this far below it, stepping between at 45 degrees...
#define LB_HDR_PAST   14         // ...just past the fuses' outer ends; running in to this far short of their inner ends...
#define LB_HDR_SHORT  10
#define LB_HDR_R      10         // ...its corners this round; its edge-most run this far off the maps (above them, the title's; below, the ballot's mirrored)
#define LB_HDR_CLEAR  64
#define LB_HDR_TAB_W  94         // a lighter tab on it at the screen's edge, this long...
#define LB_HDR_TAB_H  9          // ...this thick, its inner end cut at 45 degrees...
#define LB_HDR_TAB_A  0.55f      // ...this strong
#define LB_GROUND_LIGHT 0.32f    // the ground lit (Overwatch's lobby is lit blue, not black): a deep cyan light this strong
#define LB_BTN        30         // a pick / ban button: this tall...
#define LB_HEX_BTN    0xdcdde3   // ...white (whiter under the pointer)...
#define LB_HEX_BTN_OFF 0x6c6f7b  // ...grey when you've none left

// A pool to fall back on, offline (the backend's MODE_MAPS seeds).
static const struct { const char *mode; int n; const char *maps[7]; } lb_seed[] = {
	{ "1on1",  7, { "dm2", "dm4", "dm6", "aerowalk", "ztndm3", "bravado", "skull" } },
	{ "aim",   5, { "end2", "povdmm4b", "dmm4_3", "hammerv3", "dmm4_6" } },
	{ "2on2",  6, { "dm2", "dm4", "dm6", "aerowalk", "ztndm3", "bravado" } },
	{ "4on4",  7, { "dm3", "dm2", "e1m2", "schloss", "phantombase", "qube", "steam" } },
	{ "4on4x", 2, { "ztndm3", "povdmm4b" } },
};

// The lobby's vote: the pool, who picked and banned what. Set up as it opens,
// for its match (Match_Id: the next one opens fresh); it survives a reload.
static struct {
	qbool open;
	int  for_id;                      // its match
	int  n;                           // maps in the pool
	char maps[LB_MAPS][QWL_MAP_NAME];
	signed char vote[MATCH_PLAYERS][LB_MAPS];   // (mock) a player's on a map: +1 a pick, -1 a ban, 0 none (you first, your side, theirs)
	int  picks[LB_MAPS], bans[LB_MAPS];      // a map's picks and bans, everyone's...
	signed char mine[LB_MAPS];               // ...and yours (+1 a pick, -1 a ban)
	int  budget_picks, budget_bans;          // what you may cast (live: the server's)
	int  drawn[QWL_MM_SERIES], n_drawn;    // the maps drawn, once the time's out (n_drawn 0 before)
	float  weight[LB_MAPS];           // (live) each map's weight in the draw, the server's
	float  chance[LB_MAPS];           // the maps' chances as last worked out (Lb_Chances)...
	unsigned chance_key;              // ...for these votes...
	int    chance_n;                  // ...on a pool this big
	unsigned seed;                    // this lobby's shuffle
	int  pct_was[LB_MAPS];            // a map's chance as last shown (%, + 1: 0 not yet)...
	double pct_at[LB_MAPS];           // ...when it last moved
	float heard_t, heard_rt;          // the lobby's clock and the draw's as last heard (their sounds: MatchFx_Cue)...
	int   clock_was;                  // ...the seconds left as last shown (each of the last ticks)...
	double clock_at;                  // ...when the last ticked (its figures flashing)
} lb;

static unsigned Lb_Hash(unsigned n)
{
	n ^= n >> 16; n *= 0x7feb352du; n ^= n >> 15; n *= 0x846ca68bu; n ^= n >> 16;
	return n;
}

static float Lb_Rand(unsigned n)   // 0..1
{
	return (Lb_Hash(lb.seed + n) & 0xffffff) / (float)0x1000000;
}

// The mode's solo mode (a premade team's: "2on2at" plays 2on2's pool, weighs as it).
static void Lb_SoloMode(char *out, size_t size)
{
	Match_PoolOf(Match_FoundMode(), out, size);
}

// Its pool: this season's, else the seed's.
static void Lobby_Pool(void)
{
	static qwl_season_maps_t S;   // a snapshot: QWLA_CacheGet copies only what's newer
	char mode[16];
	int i, j;
	Lb_SoloMode(mode, sizeof(mode));
	QWL_API_SeasonMaps(&S);
	lb.n = 0;
	for (i = 0; i < S.count; i++) {
		if (strcmp(S.modes[i].mode, mode)) continue;
		for (j = 0; j < S.modes[i].count && lb.n < LB_MAPS; j++) strlcpy(lb.maps[lb.n++], S.modes[i].maps[j], sizeof(lb.maps[0]));
		return;
	}
	for (i = 0; i < (int)(sizeof(lb_seed) / sizeof(lb_seed[0])); i++) {
		if (strcmp(lb_seed[i].mode, mode)) continue;
		for (j = 0; j < lb_seed[i].n && lb.n < LB_MAPS; j++) strlcpy(lb.maps[lb.n++], lb_seed[i].maps[j], sizeof(lb.maps[0]));
	}
}

// What a player may cast, the mock's (config.py's _map_vote_budget / picks /
// bans): 2 + 2, capped at a map short of the pool (a ballot on every map says
// nothing).
static void Lb_MockBudget(int *picks, int *bans)
{
	int b = min(4, max(1, lb.n - 1));
	*picks = min(2, b - b / 2);
	*bans = min(2, b - *picks);
}

static float Lb_MockMultiplier(void)   // (mock) config.py's MAP_VOTE_MULTIPLIER (the server's own weights it sends)
{
	char mode[16];
	Lb_SoloMode(mode, sizeof(mode));
	return !strcmp(mode, "2on2") ? 2.7f : !strncmp(mode, "4on4", 4) ? 1.6f : 7.0f;
}

static int Lb_MockCount(int player, int kind)
{
	int m, n = 0;
	for (m = 0; m < lb.n; m++) n += lb.vote[player][m] == kind;
	return n;
}

static int Lb_Mine(int kind)   // your picks (1) or bans (-1) cast
{
	int m, n = 0;
	for (m = 0; m < lb.n; m++) n += lb.mine[m] == kind;
	return n;
}

static void Lobby_Open(void)
{
	memset(&lb, 0, sizeof(lb));
	lb.open = true;
	lb.for_id = Match_Id();
	lb.seed = Lb_Hash((unsigned)(curtime * 1000));
	lb.heard_t = lb.heard_rt = MATCH_CUE_NONE;
	Lobby_Pool();
}

// Open for the match shown (a new match: fresh).
static void Lobby_Ensure(void)
{
	if (!lb.open || lb.for_id != Match_Id()) Lobby_Open();
}

// The others vote as the time runs (mock): each at its own moments, its picks
// then its bans, on distinct maps.
static void Lobby_MockVotes(int total, float vt)
{
	int p, k, picks, bans;
	Lb_MockBudget(&picks, &bans);
	for (p = 1; p < total; p++) {
		for (k = 0; k < picks + bans; k++) {
			float at = 1.0f + Lb_Rand(p * 131 + k * 17) * (LOBBY_VOTE_SECS - 4);
			int m = (int)(Lb_Rand(p * 977 + k * 7919) * lb.n), tries;
			if (vt < at || Lb_MockCount(p, 1) + Lb_MockCount(p, -1) > k) continue;
			for (tries = 0; tries < lb.n && lb.vote[p][m]; tries++) m = (m + 1) % lb.n;
			if (!lb.vote[p][m]) lb.vote[p][m] = k < picks ? 1 : -1;
		}
	}
}

// A map's weight: the multiplier to the power of its picks less its bans.
static void Lb_Weights(float *w)
{
	qbool live = Match_Session() != NULL;
	int m;
	for (m = 0; m < lb.n; m++) w[m] = live && lb.weight[m] > 0 ? lb.weight[m] : (float)pow(Lb_MockMultiplier(), lb.picks[m] - lb.bans[m]);
}

// P(map t isn't drawn in the next `left` draws from what's not skipped, of
// weight `rem` in all) — mapVote.ts's seriesDrawChance, exact.
static float Lb_Miss(const float *w, qbool *skip, int t, int left, float rem)
{
	float p = 0;
	int j;
	if (left == 0) return 1;
	for (j = 0; j < lb.n; j++) {
		if (skip[j] || j == t) continue;
		skip[j] = true;
		p += w[j] / rem * Lb_Miss(w, skip, t, left - 1, rem - w[j]);
		skip[j] = false;
	}
	return p;
}

// Each map's chance of being drawn: worked out again only when a vote moves
// (the exact sum runs to ~12k terms on a full pool; the frame asks every time).
static void Lb_Chances(float *chance)
{
	float w[LB_MAPS], sum = 0;
	qbool skip[LB_MAPS] = { false };
	int m, draws = Match_SeriesMaps();
	unsigned key = (2166136261u ^ (unsigned)lb.n) * 16777619u ^ (unsigned)draws;
	for (m = 0; m < lb.n; m++) key = (key ^ (unsigned)(lb.picks[m] * 31 + lb.bans[m])) * 16777619u;
	key ^= (unsigned)(Lb_MockMultiplier() * 1000);
	for (m = 0; m < lb.n; m++) key = (key ^ (unsigned)(lb.weight[m] * 1000)) * 16777619u;
	if (lb.chance_key == key && lb.chance_n == lb.n) {
		memcpy(chance, lb.chance, sizeof(lb.chance[0]) * lb.n);
		return;
	}
	Lb_Weights(w);
	for (m = 0; m < lb.n; m++) sum += w[m];
	for (m = 0; m < lb.n; m++) chance[m] = lb.n <= draws ? 1.0f : 1 - Lb_Miss(w, skip, m, draws, sum);
	memcpy(lb.chance, chance, sizeof(lb.chance[0]) * lb.n);
	lb.chance_key = key;
	lb.chance_n = lb.n;
}

// The time out (the mock's): the series' maps, drawn by weight without replacement.
static void Lobby_DrawSeries(void)
{
	float w[LB_MAPS], sum = 0;
	int m, k;
	Lb_Weights(w);
	for (m = 0; m < lb.n; m++) sum += w[m];
	for (k = 0; k < Match_SeriesMaps() && k < lb.n; k++) {
		float r = Lb_Rand(4242 + k) * sum;
		for (m = 0; m < lb.n - 1 && (w[m] == 0 || (r -= w[m]) > 0); m++) {}
		while (w[m] == 0) m = (m + 1) % lb.n;   // past the end on rounding: the next still in
		lb.drawn[k] = m;
		sum -= w[m];
		w[m] = 0;
	}
	lb.n_drawn = k;
}

// The seconds as tabular figures: each digit centred in the widest's room,
// so the title beside them holds still as they count down.
static float Lb_DigitW(qwl_text_t t)
{
	float w = 0;
	char d[2] = "0";
	for (; d[0] <= '9'; d[0]++) {
		float dw = UI_TextWidth(t, d);
		w = max(w, dw);
	}
	return w;
}

static void Lb_Digits(float x, float y, qwl_text_t t, const char *s)
{
	float dw = Lb_DigitW(t);
	char d[2] = "0";
	for (; *s; s++, x += dw) {
		d[0] = *s;
		UI_TextAt(x + (dw - UI_TextWidth(t, d)) / 2, y, t, d);
	}
}

// A countdown bar, as a fuse: from x0 out (dir -1 left, +1 right) what's left
// of it (left 0..1); what it has burnt (the same, faint) beyond it. At its
// outer end it burns, trailing back over what it has burnt: a flare that
// flickers and now and then flares up, sparks flung off it (streaking while
// fast, falling), embers drifting up.
static void Draw_LbFuse(float x0, float y, int dir, float left)
{
	float bw = LB_BAR_W * left, h = LB_FUSE_H, tip = x0 + dir * bw, now = (float)curtime;
	float flick = 0.8f + 0.2f * (float)sin(now * 31 + dir) * (float)sin(now * 17 + 1.3f) + 0.1f * (float)sin(now * 53);
	float bp = (float)fmod(now / LB_FUSE_BURST + (dir > 0 ? 0.37f : 0), 1.0), burst = bp < 0.18f ? (float)sin(M_PI * bp / 0.18f) : 0;   // now and then it flares up
	float fl = LB_FUSE_FLARE * (flick + 0.6f * burst);
	int i;
	UI_Fill(Rect(dir < 0 ? x0 - LB_BAR_W : x0, y - h / 2, LB_BAR_W, h), ColorMix(COL_ACCENT, QWL_RGB(QWL_HEX_BG, 255), LB_FUSE_BURNT));   // what's burnt: the same, faint
	UI_Fill(Rect(dir < 0 ? tip : x0, y - h / 2, bw, h), COL_ACCENT);
	for (i = 0; i < LB_FUSE_SLICES; i++) {   // no edge where it burns: hotter toward it, then cooling off behind it into the burnt
		float u = (i + 0.5f) / LB_FUSE_SLICES, w = LB_FUSE_HEAT / LB_FUSE_SLICES;
		float hx = tip - dir * LB_FUSE_HEAT * (1 - u), cx2 = tip + dir * LB_FUSE_COOL * u, cw = LB_FUSE_COOL / LB_FUSE_SLICES;
		if (LB_FUSE_HEAT * (1 - u) < bw)
			UI_Fill(Rect(dir < 0 ? hx : hx - w, y - h / 2, w + 0.5f, h), ColorMix(COL_ACCENT, COL_ACCENT_HOT, u * u * (3 - 2 * u)));
		if (LB_FUSE_COOL * u < LB_BAR_W - bw)
			UI_Fill(Rect(dir < 0 ? cx2 - cw : cx2, y - h / 2, cw + 0.5f, h),
			        ColorMix(COL_ACCENT_HOT, ColorMix(COL_ACCENT, QWL_RGB(QWL_HEX_BG, 255), LB_FUSE_BURNT), u * u * (3 - 2 * u)));
	}
	UI_BlendAdd();   // the burning trails out over what it has burnt (the way it came)
	UI_PicTint(RCentered(Rect(tip + dir * 22, y, 0, 0), 70, 20), "glow-white", COL_ACCENT_HOT, 0.5f * flick);   // its heat trailing out behind it
	UI_PicTint(RCentered(Rect(tip, y, 0, 0), 30, 16), "glow-white", COL_WHITE, 0.9f * flick);                   // on the edge itself: white-hot
	UI_PicTint(RCentered(Rect(tip, y, 0, 0), fl, fl), "fuse-flare", COL_ACCENT_HOT, 1.0f);
	UI_PicTint(RCentered(Rect(tip, y, 0, 0), fl * 0.45f, fl * 0.45f), "fuse-flare", COL_WHITE, 0.6f + 0.4f * burst);
	for (i = 0; i < LB_FUSE_SPARKS; i++) {   // each on its own cycle, flung out past the end and up, falling; fast ones streak
		float life = 0.3f + 0.45f * Hash01(i * 7 + dir), cyc = now / life + Hash01(i * 13 + dir), ph = cyc - (float)floor(cyc);
		int gen = (int)floor(cyc);
		float spd = 40 + 160 * Hash01(gen * 31 + i) * (1 + burst), ang = -0.25f + 1.2f * Hash01(gen * 17 + i * 3);   // back the way it came, mostly low
		float vx = dir * spd * (float)cos(ang), vy = -spd * (float)sin(ang), tt = ph * life;
		float sx = tip + vx * tt, sy = y + vy * tt + 0.5f * LB_FUSE_FALL * tt * tt;
		float sz = (2.5f + 5 * Hash01(gen * 5 + i)) * (1 - ph), streak = 1 + 2.5f * (1 - ph) * spd / 180;
		UI_PicTint(RCentered(Rect(sx, sy, 0, 0), sz * streak, sz), "glow-white", ph < 0.3f ? COL_WHITE : COL_ACCENT_HOT, 1 - ph);
	}
	for (i = 0; i < LB_FUSE_EMBERS; i++) {   // embers drifting up off it, swaying
		float life = 1.2f + Hash01(i * 11 + dir * 5), cyc = now / life + Hash01(i * 19 + dir), ph = cyc - (float)floor(cyc);
		int gen = (int)floor(cyc);
		float ex = tip + dir * (4 + 18 * Hash01(gen * 7 + i)) * ph + 5 * (float)sin(now * 3 + i), ey = y - 40 * ph * (0.6f + 0.8f * Hash01(gen + i * 9));
		UI_PicTint(RCentered(Rect(ex, ey, 0, 0), 4, 4), "glow-white", COL_ACCENT_HOT, 0.8f * (float)sin(M_PI * ph));
	}
	UI_BlendNormal();
}

// A path of straight runs through n points, its corners rounded (r at
// most; a short run's less), thick, in c.
static void Lb_RoundedPath(const float *x, const float *y, int n, float r, float thick, color_t c)
{
	float ax = x[0], ay = y[0];   // where it's got to
	int i, k;
	for (i = 1; i < n - 1; i++) {
		float d1x = x[i] - x[i - 1], d1y = y[i] - y[i - 1], d2x = x[i + 1] - x[i], d2y = y[i + 1] - y[i];
		float l1 = (float)sqrt(d1x * d1x + d1y * d1y), l2 = (float)sqrt(d2x * d2x + d2y * d2y), cut = min(r, min(l1, l2) / 2);
		float bx1 = x[i] - d1x / l1 * cut, by1 = y[i] - d1y / l1 * cut, bx2 = x[i] + d2x / l2 * cut, by2 = y[i] + d2y / l2 * cut;
		UI_Line(ax, ay, bx1, by1, thick, c);
		ax = bx1; ay = by1;
		for (k = 1; k <= 6; k++) {   // the corner: a curve from the one run into the next (its point the control)
			float u = k / 6.0f, v = 1 - u;
			float qx = v * v * bx1 + 2 * u * v * x[i] + u * u * bx2, qy = v * v * by1 + 2 * u * v * y[i] + u * u * by2;
			UI_Line(ax, ay, qx, qy, thick, c);
			ax = qx; ay = qy;
		}
	}
	UI_Line(ax, ay, x[n - 1], y[n - 1], thick, c);
}

// The title's frame, after Overwatch's: either side a thin line in from the
// screen's edge, low, stepping up at 45 degrees (its corners rounded) to run
// over the fuse to just short of the title; on it at the edge a lighter tab,
// its inner end cut. by: the fuses' middle; gap: their inner ends from cx.
// below: the same upside down (the ballot's, under the maps). k: how far
// in (the lines ignore the overall alpha: k carries it).
static void Draw_LbFrame(float cx, float by, float gap, qbool below, float k)
{
	color_t c = QWL_RGB(LB_HEX_FRAME, 255), line = QWL_RGB(LB_HEX_FRAME, (int)(255 * k));
	float f = below ? -1 : 1, yu = by - f * LB_HDR_UP, yl = by + f * LB_HDR_DOWN, ty = below ? yl : yl - LB_HDR_TAB_H, o;
	int s, i;
	for (s = -1; s <= 1; s += 2) {   // the left, then the right
		float xt = cx + s * (gap + LB_BAR_W + LB_HDR_PAST), edge = s < 0 ? 0 : CW;
		float px[4] = { edge, xt + s * (LB_HDR_UP + LB_HDR_DOWN), xt, cx + s * (gap - LB_HDR_SHORT) }, py[4] = { yl, yl, yu, yu };   // the step out from xt at 45 degrees, either way up
		Lb_RoundedPath(px, py, 4, LB_HDR_R, LB_HDR_LINE, line);
		o = PushAlpha(LB_HDR_TAB_A);
		UI_Fill(Rect(s < 0 ? 0 : CW - (LB_HDR_TAB_W - LB_HDR_TAB_H), ty, LB_HDR_TAB_W - LB_HDR_TAB_H, LB_HDR_TAB_H), c);
		for (i = 0; i < LB_HDR_TAB_H; i++) {   // its end cut at 45 degrees, a pixel a row (upside down below)
			float w = LB_HDR_TAB_H - i;
			UI_Fill(Rect(s < 0 ? LB_HDR_TAB_W - LB_HDR_TAB_H : CW - LB_HDR_TAB_W + i, below ? ty + LB_HDR_TAB_H - 1 - i : ty + i, w, 1), c);
		}
		PopAlpha(o);
	}
}

// A side's player, by how many it has (1on1's alone: largest; 4on4's four the
// least): their portrait, their name's size.
static const struct { float face, name; } lb_side_face[] = { { 104, 32 }, { 92, 30 }, { 80, 28 }, { 72, 26 } };

static int Lb_SideSize(int n)
{
	return min(max(n, 1), (int)(sizeof(lb_side_face) / sizeof(lb_side_face[0]))) - 1;
}

// A side's height: its players' rows.
static float Lb_SideH(int n)
{
	float face = lb_side_face[Lb_SideSize(n)].face;
	return n < 1 ? 0 : face + (n - 1) * (face + LB_SIDE_ROW_GAP);
}

// How far in from its edge of the screen a side reaches: its portraits and
// the widest of its names and elos (as Draw_LbSide sets them).
static float Lb_SideReach(const qwl_roster_t *ro, int first, int n)
{
	float fs = lb_side_face[Lb_SideSize(n)].face, ns = lb_side_face[Lb_SideSize(n)].name, w = 0;
	qwl_text_t nt = THead(ns, COL_WHITE), et = THead(ns * LB_SIDE_ELO, COL_WHITE);
	int i;
	for (i = first; i < first + n; i++) {
		float nw = min(300.0f, UI_TextWidth(nt, ro->p[i].name)), ew = UI_TextWidth(et, FmtThousands(ro->p[i].elo)) + 6 + UI_TextWidth(et, "ELO");
		w = max(w, max(nw, ew));
	}
	return n > 0 ? LB_SIDE_X + fs + 20 + w : 0;
}

// A side: a player a row, a square portrait framed in the side's colour and
// their name, their elo under it in their tier's colour; yours on the left (portrait first), theirs on the right (name
// first), evenly down it.
static void Draw_LbSide(const qwl_roster_t *ro, float x, float y, qbool right, int first, int n, float e)
{
	color_t c = QWL_RGB(right ? MATCH_HEX_THEM : MATCH_HEX_US, 255);
	float fs = lb_side_face[Lb_SideSize(n)].face, row = fs + LB_SIDE_ROW_GAP;
	float ns = lb_side_face[Lb_SideSize(n)].name;
	qwl_text_t nt = THead(ns, COL_WHITE), et = THead(ns * LB_SIDE_ELO, COL_WHITE);
	float nh = UI_CapHeight(nt), eh = UI_CapHeight(et), gap = ns * 0.3f;
	int i;
	for (i = 0; i < n; i++) {
		int p = first + i;
		float ry = y + i * row, dx = (right ? 40 : -40) * (1 - e);
		qwl_rect_t face = Rect(right ? x - fs + dx : x + dx, ry, fs, fs);
		const char *name = ro->p[p].name;
		int elo = ro->p[p].elo;
		qwl_rect_t pic = RInset(face, fs * (LB_FACE_LINE + LB_FACE_GAP));
		float ty = ry + (fs - nh - gap - eh) / 2, tx = right ? face.x - 20 - 300 : face.x + face.w + 20;
		UI_AvatarSquare(pic, ro->p[p].avatar, 1.0f);
		UI_NineSliceTint(face, pic.w * QWL_AVATAR_SQ_R + fs * (LB_FACE_LINE + LB_FACE_GAP), "rim-white-6", c, 1.0f);   // its frame, a gap off it, the corners parallel
		et.color = QWL_RGB(tiers[ro->p[p].me ? TierFor(elo) : TierByElo(elo)].hex, 255);   // under the name its elo, in its tier's colour
		UI_TextBox(Rect(tx, ty, 300, nh), nt, right ? HA_RIGHT : HA_LEFT, VA_MIDDLE, name);
		{   // the number, "ELO" after it in grey
			const char *num = FmtThousands(elo);
			qwl_text_t lt = THead(ns * LB_SIDE_ELO, COL_FG_2);
			float nw = UI_TextWidth(et, num), lw = UI_TextWidth(lt, "ELO"), ex = right ? face.x - 20 - nw - 6 - lw : tx;
			UI_TextAt(ex, ty + nh + gap, et, num);
			UI_TextAt(ex + nw + 6, ty + nh + gap, lt, "ELO");
		}
	}
}

// A pick or a ban: a chevron and how many cast it, dark on white (whiter
// under the pointer, greyed when you've none of it left); yours lit (green, red).
static void Draw_LbButton(int id, qwl_rect_t b, qbool pick, int n, qbool mine, qbool can)
{
	qbool hot = UI_Hover() == id && can;
	color_t lit = pick ? COL_WIN : COL_LOSS;
	color_t ink = mine ? COL_WHITE : COL_INK;
	qwl_text_t t = THead(14, ink);
	if (can) UI_GrowBegin(id, b);   // under the pointer it grows a little
	UI_Card(b, mine ? lit : hot ? COL_WHITE : QWL_RGB(can ? LB_HEX_BTN : LB_HEX_BTN_OFF, 255));
	UI_PicTint(Rect(b.x + 7, b.y + (b.h - 12) / 2, 12, 12), pick ? "icon-chevron-up" : "icon-chevron-down", ink, 1.0f);
	UI_TextBox(Rect(b.x + 22, b.y, b.w - 26, b.h), t, HA_CENTER, VA_MIDDLE, va("%d", n));
	if (can) { UI_GrowEnd(); UI_Region(id, b); }
}

// A map's chance's colour: against an even share of the draw (three of the
// pool), well over it green, well under it red, about it plain.
static color_t Lb_ChanceColor(float chance)
{
	float even = (float)Match_SeriesMaps() / max(1, lb.n);
	return chance >= even * LB_CHANCE_HIGH ? COL_WIN : chance <= even * LB_CHANCE_LOW ? COL_LOSS : COL_WHITE;
}

// A map's chance, right-aligned to x, centred on y; as it moves it pops:
// grows, then settles back.
static void Draw_LbChance(int m, float x, float y, qwl_text_t t, float chance)
{
	int p = (int)(chance * 100 + 0.5f);
	const char *s = va("%d%%", p);
	float u, k, w = UI_TextWidth(t, s), h = UI_CapHeight(t);
	if (!lb.pct_was[m]) lb.pct_was[m] = p + 1;   // first shown: as it is
	else if (lb.pct_was[m] != p + 1) {
		lb.pct_was[m] = p + 1;
		lb.pct_at[m] = UI_Now();
	}
	u = lb.pct_at[m] ? Clamp01((float)(UI_Now() - lb.pct_at[m]) / LB_CHANCE_POP) : 1;
	k = 1 + LB_CHANCE_GROW * (float)sin(M_PI * u);   // out and back...
	k = (float)floor(k * 10 + 0.5f) / 10;             // ...in a few steps: each size is new glyphs (qwl_text.c), so not a new one every frame
	UI_ScaleBegin(x - w / 2, y, k, k);
	UI_TextAt(x - w, y - h / 2, t, s);
	UI_ScaleEnd();
}

// A map's card, a row of its column, after Overwatch's: a frame round it (a
// band, a dark line hugging the shot), the shot across it, on it its name,
// its chance, and a pick and a ban with how many cast each. The band slate;
// under the pointer (it or its buttons, which grow) the shot clears and the
// band lightens; yours picked white, banned dim red. The vote closed, it sinks.
static void Draw_LbCard(qwl_rect_t r, int m, float chance, float e)
{
	int picks, bans;
	qbool open = lb.n_drawn == 0, mine_p = lb.mine[m] > 0, mine_b = lb.mine[m] < 0;
	int h = UI_Hover();
	float hk = UI_EaseK(HIT_LOBBY_CARD0 + m, open && (h == HIT_LOBBY_CARD0 + m || h == HIT_LOBBY_PICK0 + m || h == HIT_LOBBY_BAN0 + m));   // under the pointer, it or its buttons: one weight, no dip between them
	qwl_text_t nm = THead(22, COL_WHITE), pc = THead(26, Lb_ChanceColor(chance));
	color_t bezel = !open ? QWL_RGB(LB_HEX_BEZEL, 255) : mine_p ? COL_WHITE : mine_b ? QWL_RGB(LB_HEX_BANNED, 255)
	              : ColorMix(QWL_RGB(LB_HEX_BEZEL, 255), QWL_RGB(LB_HEX_BEZEL_HOT, 255), hk);
	float old;
	qwl_rect_t in;
	picks = lb.picks[m];
	bans = lb.bans[m];
	r = ROffset(r, 0, 26 * (1 - e));
	old = PushAlpha(e);

	// the shot (dimmed under what's on it), then the frame over it: the band, a
	// dark line hugging the shot (LB_FRAME_IN in all: qwl_assets.py's lobby_frame)
	in = RInset(r, LB_FRAME_IN);
	UI_Card(in, QWL_RGB(MATCH_HEX_PANEL, 255));
	UI_PicRounded(in, MapShot(lb.maps[m]), SHOT_ASPECT, LB_FRAME_R, 1.0f);   // cut to the card's shape: its middle
	UI_PicRoundedTintAt(in, in, "solid-white", QWL_RGB(MATCH_HEX_PANEL, 255), LB_FRAME_R, LB_SHOT_DIM + (LB_SHOT_DIM_HOT - LB_SHOT_DIM) * hk);
	UI_NineSlice(r, LB_FRAME_CELL, "lb-frame-dark", 1.0f);
	UI_NineSliceTint(r, LB_FRAME_CELL, "lb-frame-band", bezel, 1.0f);

	// across the shot: its name; its chance, the pick and the ban at its end
	if (open) UI_Region(HIT_LOBBY_CARD0 + m, r);   // under its buttons (theirs drawn after)
	{
		float my = in.y + in.h / 2, bw = 52, bx = in.x + in.w - 12 - 2 * bw - 6, nx = in.x + 18;
		UI_TextBox(Rect(nx, in.y, bx - nx - 80, in.h), nm, HA_LEFT, VA_MIDDLE, UI_Upper(lb.maps[m]));
		Draw_LbChance(m, bx - 14, my, pc, chance);
		Draw_LbButton(HIT_LOBBY_PICK0 + m, Rect(bx, my - LB_BTN / 2, bw, LB_BTN), true, picks, mine_p, open && (mine_p || (!mine_b && Lb_Mine(1) < lb.budget_picks)));
		Draw_LbButton(HIT_LOBBY_BAN0 + m, Rect(bx + bw + 6, my - LB_BTN / 2, bw, LB_BTN), false, bans, mine_b, open && (mine_b || (!mine_p && Lb_Mine(-1) < lb.budget_bans)));
	}
	if (!open) UI_NineSliceTint(r, LB_FRAME_CELL, "rr-white", QWL_RGB(QWL_HEX_BG, 255), LB_WAIT_DIM / 255.0f);   // the vote closed: sunk a little (the frame's own corners)
	PopAlpha(old);
}

// The lobby as the mock plays it (qwl_mock): the others voting as the time
// runs, the draw at its end. vt: seconds into the vote; *left (0..1) of it to
// run, *rt into the reveal.
static void Lobby_Mock(float vt, float *left, float *rt)
{
	int total = Match_Roster()->n, p, m;
	if (!lb.n_drawn) {
		if (vt < 1) Lobby_Pool();   // the season's pool may come in as it opens
		Lobby_MockVotes(total, vt);
	}
	Lb_MockBudget(&lb.budget_picks, &lb.budget_bans);
	for (m = 0; m < lb.n; m++) {
		lb.picks[m] = lb.bans[m] = 0;
		for (p = 0; p < total; p++) { lb.picks[m] += lb.vote[p][m] > 0; lb.bans[m] += lb.vote[p][m] < 0; }
		lb.mine[m] = lb.vote[0][m];
	}
	if (!lb.n_drawn && vt >= LOBBY_VOTE_SECS) Lobby_DrawSeries();
	*left = Clamp01(1 - vt / LOBBY_VOTE_SECS);
	*rt = vt - LOBBY_VOTE_SECS;
}

// The lobby as the server has it (Match_Session): its pool, everyone's picks and
// bans as counts, yours, the players (yours first, then your side, then
// theirs), the time left, the maps drawn once they are (the reveal from when
// they came in).
static void Lobby_Live(const qwl_mm_t *mt, float *left, float *rt)
{
	int m, k;
	lb.n = min(mt->n_pool, LB_MAPS);
	for (m = 0; m < lb.n; m++) {
		strlcpy(lb.maps[m], mt->pool[m].map, sizeof(lb.maps[0]));
		lb.picks[m] = mt->pool[m].picks;
		lb.bans[m] = mt->pool[m].bans;
		lb.mine[m] = mt->pool[m].mine;
		lb.weight[m] = mt->pool[m].weight;
	}
	lb.budget_picks = mt->picks_per_player;
	lb.budget_bans = mt->bans_per_player;
	for (k = 0; k < mt->n_series; k++) {   // a drawn map the pool doesn't list (past its cap, or none sent): on the end of it, so it can be revealed
		for (m = 0; m < lb.n && strcmp(lb.maps[m], mt->series[k].map); m++) {}
		if (m == lb.n && lb.n < LB_MAPS) strlcpy(lb.maps[lb.n++], mt->series[k].map, sizeof(lb.maps[0]));
	}
	if (!lb.n_drawn && Match_DrawnAt()) {   // drawn (the state's word: when it came in, the reveal from then): in play order
		for (k = 0; k < mt->n_series && lb.n_drawn < QWL_MM_SERIES; k++)
			for (m = 0; m < lb.n; m++) if (!strcmp(lb.maps[m], mt->series[k].map)) { lb.drawn[lb.n_drawn++] = m; break; }
	}
	*left = Match_VoteLeft();
	*rt = Match_DrawnAt() ? (float)(UI_Now() - Match_DrawnAt()) : 0;
}

void Lobby_Draw(float t)
{
	const qwl_mm_t *mt = Match_Session();
	const qwl_roster_t *ro = Match_Roster();
	int total, side, i;
	float vt = t - LOBBY_VOTE_AT, left, rt, cx = CW / 2, chance[LB_MAPS];
	float top = BAR_H + 10, gy, gh, cw, ch, gw, avail, heard_t, heard_rt;
	int rows, cols;
	Lobby_Ensure();
	if (mt) Lobby_Live(mt, &left, &rt);
	else Lobby_Mock(vt, &left, &rt);
	total = ro->n;
	side = ro->n_us;
	heard_t = MatchFx_Heard(lb.heard_t, t);
	heard_rt = MatchFx_Heard(lb.heard_rt, rt);
	Lb_Chances(chance);
	// the maps a row each, stacked in one column or two (and the sides on them), centred
	// on the screen whatever the title above: as wide as fits between the sides' names,
	// as tall as keeps them clear of the title (the same room left below)
	gw = min((float)LB_GRID_W, CW - 2 * (max(Lb_SideReach(ro, 0, side), Lb_SideReach(ro, side, total - side)) + LB_GRID_CLEAR));
	avail = CH - 2 * (top + LB_HEAD_H);
	cols = lb.n > LB_ONE_COL ? 2 : 1;
	rows = max(1, (lb.n + cols - 1) / cols);
	cw = min((float)LB_COL_W, (gw - (cols - 1) * LB_COL_GAP) / cols);
	ch = min((float)LB_CARD_H, (avail - (rows - 1) * LB_GAP) / rows);
	gh = rows * ch + (rows - 1) * LB_GAP;
	gy = (CH - gh) / 2;

	// the ground lit, a deep cyan light over it
	UI_BlendAdd();
	MatchFx_Light(cx, CH * 0.45f, CW * 1.5f, CH * 1.4f, "glow-white", MATCH_HEX_PHASE, LB_GROUND_LIGHT * ArriveIn(t, LOBBY_VOTE_AT, LB_IN_T));
	UI_BlendNormal();

	// over the maps the title, the seconds left (the last ticking, flashing white), its
	// bars either side shrinking as they run, its frame; under them, the frame upside
	// down, the ballot (what's left of yours) in it
	{
		float e = ArriveIn(t, LOBBY_VOTE_AT, LB_IN_T), old = PushAlpha(e), y, byb = gy + gh + LB_HDR_DOWN + LB_HDR_CLEAR + 20 * (1 - e);
		int left_s = (int)ceil(left * (mt ? Match_VoteWindow() : LOBBY_VOTE_SECS));
		qwl_text_t tt = THead(50, COL_WHITE), num, sub = TLabel(16, COL_FG_2);
		const char *title = "VOTE FOR YOUR MAPS";
		const char *secs = lb.n_drawn ? "" : va("%d", left_s);
		float tw, nw, x, by, gap;
		if (!lb.n_drawn && left_s != lb.clock_was) {
			if (lb.clock_was && left_s >= 1 && left_s <= LB_CLOCK_LAST) { UI_Sound(QWL_SND_CLOCK); lb.clock_at = UI_Now(); }
			lb.clock_was = left_s;
		}
		num = THead(50, lb.clock_at ? ColorMix(COL_WHITE, COL_ACCENT, Clamp01((float)(UI_Now() - lb.clock_at) / LB_CLOCK_T)) : COL_ACCENT);
		tt.track = 0.02f; sub.track = 0.3f;
		tw = UI_TextWidth(tt, title);
		nw = secs[0] ? Lb_DigitW(num) * 2 + 18 : 0;   // room for two, so 9 after 10 holds still too
		x = cx - (tw + nw) / 2;
		by = gy - LB_HDR_DOWN - LB_HDR_CLEAR - 20 * (1 - e);
		y = by - UI_CapHeight(tt) / 2;
		gap = (tw + nw) / 2 + 30;
		Draw_LbFrame(cx, by, gap, false, e);
		Draw_LbFrame(cx, byb, gap, true, e);
		UI_TextAt(x, y, tt, title);
		if (secs[0]) Lb_Digits(x + tw + 18, y, num, secs);
		if (!lb.n_drawn) {
			Draw_LbFuse(cx - gap, by, -1, left);
			Draw_LbFuse(cx + gap, by, 1, left);
		}
		UI_TextBox(Rect(0, byb, CW, 0), sub, HA_CENTER, VA_MIDDLE, lb.n_drawn
		           ? "THE VOTE IS CLOSED"
		           : va("PICKS LEFT %d  -  BANS LEFT %d", lb.budget_picks - Lb_Mine(1), lb.budget_bans - Lb_Mine(-1)));   // short: in the frame's gap, as the title is in its
		PopAlpha(old);
	}

	// the mode at the top left (RANKED 1ON1), what it is under it (SOLO - BEST OF 3)
	{
		float e = ArriveIn(t, LOBBY_VOTE_AT, LB_IN_T), old = PushAlpha(e), x = LB_SIDE_X - LB_MODE_SLIDE * (1 - e), y = BAR_H + LB_MODE_Y;
		qwl_text_t md = THead(LB_MODE_H, COL_FG), st = TLabel(14, COL_FG_2);
		md.track = 0.02f; st.track = 0.3f;
		UI_TextAt(x, y, md, Match_QueueName(0));
		UI_TextAt(x + 3, y + UI_CapHeight(md) + 16, st, Match_FoundSub());
		PopAlpha(old);
	}

	// at the screen's edges, each side's light (after the hex frames' pillars)
	MatchFx_SideEdge(false, ArriveIn(t, LOBBY_VOTE_AT, LB_IN_T));
	MatchFx_SideEdge(true, ArriveIn(t, LOBBY_VOTE_AT, LB_IN_T));

	// the sides: yours on the left, theirs on the right, centred on the maps
	{
		float e = ArriveIn(t, LOBBY_VOTE_AT, LB_IN_T), old = PushAlpha(e), y = gy;
		Draw_LbSide(ro, LB_SIDE_X, y + (gh - Lb_SideH(side)) / 2, false, 0, side, e);
		Draw_LbSide(ro, CW - LB_SIDE_X, y + (gh - Lb_SideH(total - side)) / 2, true, side, total - side, e);
		PopAlpha(old);
	}

	// the maps, down the first column then the second, all coming in with the rest
	for (i = 0; i < lb.n; i++) {
		float gx = cx - (cols * cw + (cols - 1) * LB_COL_GAP) / 2 + (i / rows) * (cw + LB_COL_GAP);
		Draw_LbCard(Rect(gx, gy + (i % rows) * (ch + LB_GAP), cw, ch), i, chance[i], ArriveIn(t, LOBBY_VOTE_AT, LB_IN_T));
	}

	// as it comes in, VOTE FOR YOUR MAPS over it (the announcer saying it); once drawn, VOTE CLOSED in red,
	// the maps drawn revealed under it as it goes, then ENTERING GAME (its
	// server's joined by the state, Lobby_JoinAt in)
	Match_PhaseBand(t - LOBBY_BAND_AT, LB_BAND_SECS, "VOTE FOR YOUR MAPS", MATCH_HEX_PHASE);
	MatchFx_Cue(heard_t, t, LOBBY_BAND_AT + LB_VOICE_AT, QWL_SND_VOICE_VOTE);
	MatchFx_Cue(heard_t, t, LOBBY_BAND_AT + LB_HIT_AT, QWL_SND_VOTE_HIT);
	if (lb.n_drawn) {
		char maps[QWL_MM_SERIES][QWL_MAP_NAME];
		float ju = rt - LB_REVEAL_AT - Reveal_JoinAt(lb.n_drawn);
		for (i = 0; i < lb.n_drawn; i++) strlcpy(maps[i], lb.maps[lb.drawn[i]], sizeof(maps[0]));
		Reveal_Draw(rt - LB_REVEAL_AT, heard_rt - LB_REVEAL_AT, maps, lb.n_drawn);
		Match_PhaseBand(rt, PHASE_SECS, "VOTE CLOSED", QWL_HEX_ACCENT_DEEP);
		if (ju >= 0) Join_Draw(ju, "ENTERING GAME");
		lb.heard_rt = rt;
	}
	lb.heard_t = t;
}

void Lobby_Persist(qwl_persist_t *p)
{
	PERSIST(p, lb);
}

// A pick or a ban (again: taken back), while the time runs and you have one left.
qbool Lobby_Click(int id)
{
	int m = id >= HIT_LOBBY_PICK0 && id <= HIT_LOBBY_PICK_LAST ? id - HIT_LOBBY_PICK0
	      : id >= HIT_LOBBY_BAN0 && id <= HIT_LOBBY_BAN_LAST ? id - HIT_LOBBY_BAN0 : -1;
	signed char kind = id <= HIT_LOBBY_PICK_LAST ? 1 : -1;
	if (id >= HIT_LOBBY_CARD0 && id <= HIT_LOBBY_CARD_LAST) return true;   // the card: only lit under the pointer
	if (m < 0) return false;
	if (lb.n_drawn || m >= lb.n) return true;
	if (lb.mine[m] != kind && (lb.mine[m] || Lb_Mine(kind) >= (kind > 0 ? lb.budget_picks : lb.budget_bans))) return true;   // neither yours to take back nor one left to cast
	if (Match_Session()) QWL_API_MatchVote(lb.maps[m], kind > 0);   // the server's (cast, or taken back)
	else lb.vote[0][m] = lb.vote[0][m] == kind ? 0 : kind;
	UI_Sound(QWL_SND_TICK);
	return true;
}

// The series' first map: the server's; the mock's, drawn; else the pool's
// first (the lobby opened for the match, if it isn't yet: a preview's).
const char *Lobby_FirstMap(void)
{
	const qwl_mm_t *mt = Match_Session();
	if (mt && mt->n_series) return mt->series[0].map;
	Lobby_Ensure();
	return lb.n_drawn ? lb.maps[lb.drawn[0]] : lb.n ? lb.maps[0] : "";
}

// Seconds from the draw to its server joined: VOTE CLOSED, the reveal
// (Reveal_JoinAt; not open for this match: none) and a moment of ENTERING
// GAME.
float Lobby_JoinAt(void)
{
	if (!lb.open || lb.for_id != Match_Id() || !lb.n_drawn) return 0;
	return LB_REVEAL_AT + Reveal_JoinAt(lb.n_drawn) + LB_JOIN_CONNECT_AT;
}

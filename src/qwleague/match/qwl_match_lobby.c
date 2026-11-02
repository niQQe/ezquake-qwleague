/*
QWLeague screen — the lobby, after the ready modal (Overwatch's map vote, the
web's ballot): on the polygons' ground the modal laid, VOTE FOR MAPS and the
seconds left, its bars either side shrinking as they run; every map in the
mode's season pool (/api/season/maps) as a card — its shot, its name, its
chance of being played, a pick and a ban; your side down the left, theirs
down the right, a portrait and a name each in its side's colour.

The vote is the web's (backend config.py, frontend mapVote.ts): each player
picks and bans a few maps (2 + 2, fewer on a small pool), each on a distinct
map; a map weighs the mode's multiplier to the power of its picks less its
bans, and the best of 3's maps are drawn by weight without replacement — the
chance on a card is that draw's, worked out exactly. The time out, the three
are drawn: they're numbered, the rest sink, and the title says them. What
arrives does so in turn: the title, the sides, the maps one by one. (Mock:
the others vote as the time runs.)
*/

#include "qwl_menu.h"

#define LB_HEX_US     0x4aa8ff   // your side...
#define LB_HEX_THEM   0xff5a4a   // ...theirs; a glare of each at its edge of the screen, this wide, this strong
#define LB_GLARE_W    130
#define LB_GLARE_A    0.05f
#define LB_EDGE_REACH 95         // ...and off it a light reaching in this far at most...
#define LB_EDGE_A     0.018f     // ...each slice of it this strong (they add up)...
#define LB_EDGE_SLICE 48         // ...each this tall...
#define LB_EDGE_STEP  8          // ...one every this far down; over it beams, spread down it...
#define LB_EDGE_BEAMS 14
#define LB_EDGE_BEAM_H 210       // ...each about this tall...
#define LB_EDGE_BEAM_REACH 105   // ...reaching in this far at most...
#define LB_EDGE_BEAM_A 0.1f      // ...this strong at most...
#define LB_EDGE_DRIFT 70         // ...drifting up and down this far
#define LB_HEX_CARD   0x15161d   // a map's card: inside its frame...
#define LB_HEX_BEZEL  0x3a3f52   // ...its frame's band...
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
#define LB_DRAWN      3          // the best of 3's maps
#define LB_VOTE_WINDOW 45.0f     // (live) the vote's window (config.py's MAP_VOTE_TIMEOUT_SEC)
#define LB_JOIN_CONNECT_AT 1.0f  // (live) the server joined this long into ENTERING GAME
#define LB_DRAW_LEAD  0.9f       // the draw revealed (Lb_Reveal, the web's numbers): a lead-in...
#define LB_DRAW_LAPS  3          // ...the highlight round the maps left this often before it lands...
#define LB_DRAW_STEP  0.07f      // ...a step this long at first, LB_DRAW_EASE longer by the end...
#define LB_DRAW_EASE  0.42f
#define LB_DRAW_HOLD  1.0f       // ...holding on each landed...
#define LB_DRAW_SETTLE 0.8f      // ...settling...
#define LB_DRAW_FADE  0.52f      // ...the rest fading out, each this long, one after another...
#define LB_DRAW_STAGGER 0.09f
#define LB_DRAW_GATHER 0.56f     // ...the drawn gathering...
#define LB_DRAW_HANDOVER 0.9f    // ...a while, then the modal (the ready check's timing: Draw_LbJoin)
#define LB_JOIN_DIM   1.0f       // the modal: all under it going to black over...
#define LB_JOIN_DIM_T 0.45f
#define LB_JOIN_GROW_T 0.16f     // ...the band growing from its middle over this...
#define LB_JOIN_IN_AT 0.20f      // ...ENTERING GAME coming in from this, over...
#define LB_JOIN_IN_T  0.13f
#define LB_JOIN_SLIDE 23         // ...from this far left
#define LB_JOIN_BAND_H 240
#define LB_JOIN_STRIP_H 84
#define LB_INTRO_MAP_AT 0.3f     // the way into the game (Lobby_DrawIntro): ENTERING GAME going, then the map cut in...
#define LB_INTRO_PUSH 0.06f      // ...drawing in this much over it all...
#define LB_INTRO_SHADE 0.25f     // ...a shade on it till the sides come...
#define LB_HEX_JET    0xffcf80   // ...gold...
#define LB_I_JET_T    0.32f      // ...the blast going up, its jet off the screen in this...
#define LB_I_SPARKS   40         // ...sparks flung up with it...
#define LB_I_VS       0.11f      // ...VS born of the blast this long after the map, over...
#define LB_I_VS_T     0.3f
#define LB_I_VS_COOL  0.3f       // ...white-hot, cooling to its colours from here, over...
#define LB_I_VS_COOL_T 0.45f
#define LB_I_VS_IN    0.95f      // ...drawing in from here, over...
#define LB_I_VS_IN_T  0.4f
#define LB_I_SIDES    1.12f      // ...the sides coming in half way through it, over...
#define LB_I_SIDES_T  0.35f
#define LB_INTRO_SIDE_W 0.31f    // a side: this much of the screen's width...
#define LB_INTRO_SIDE_GAP 0.075f // ...this far either side of the middle (VS's room)...
#define LB_INTRO_SLIDE 40        // ...sliding in from this far out
#define LB_INTRO_ROW  0.078f     // a row this much of the screen's height (2 or fewer a side: _BIG)...
#define LB_INTRO_ROW_BIG 0.1f
#define LB_INTRO_ROW_GAP 4
#define LB_INTRO_BAR  0.035f     // ...its colour's edge this much of its width
#define LB_HEX_INTRO_TILE 0x15161d
#define LB_HEX_JOIN_BAND 0x20222c   // the band (the ready check's)...
#define LB_HEX_JOIN_STRIP 0x16171e  // ...the strip under it
#define LB_WAIT_DIM   110        // a map waiting in the draw: the ground laid over it this much
#define LB_PLAYERS    16
#define LB_CARD_W     640        // the maps stacked, one a row, down the middle: this wide...
#define LB_CARD_H     110        // ...this tall at most (less, should they not all fit)
#define LB_GAP        8
#define LB_HEAD_H     6          // the title, from the bar down: the maps kept clear of it (as far from the foot, the ballot there)...
#define LB_BALLOT_Y   40         // ...the ballot (what's left of yours) this far up from the screen's foot
#define LB_SIDE_W     420        // a side's column (portrait and name), from the screen's edge
#define LB_SIDE_X     150        // a side this far in from the screen's edge
#define LB_FACE_LINE  0.025f     // a portrait's frame, in the side's colour: this thin (of the slot)...
#define LB_FACE_GAP   0.05f      // ...this far off the portrait
#define LB_SIDE_ELO   0.62f      // a player's elo under their name, this much its size
#define LB_SIDE_ROW_GAP 20       // a player down a side: their portrait (lb_side_face: the fewer a side, the larger), this under it
#define LB_BAR_W      420        // the title's bars (fuses), each, at the start...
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
#define LB_HEX_BTN    0xdcdde3   // ...white (whiter under the pointer)...
#define LB_HEX_BTN_OFF 0x6c6f7b  // ...grey when you've none left
#define LB_BTN        30         // a pick / ban button

// A pool to fall back on, offline (the backend's MODE_MAPS seeds).
static const struct { const char *mode; int n; const char *maps[7]; } lb_seed[] = {
	{ "1on1",  7, { "dm2", "dm4", "dm6", "aerowalk", "ztndm3", "bravado", "skull" } },
	{ "aim",   5, { "end2", "povdmm4b", "dmm4_3", "hammerv3", "dmm4_6" } },
	{ "2on2",  6, { "dm2", "dm4", "dm6", "aerowalk", "ztndm3", "bravado" } },
	{ "4on4",  7, { "dm3", "dm2", "e1m2", "schloss", "phantombase", "qube", "steam" } },
	{ "4on4x", 2, { "ztndm3", "povdmm4b" } },
};
static const char *const lb_names[] = { "bps", "Milton", "ParadokS", "Peppe", "reppie", "LocKtar", "Blaze", "Xantom",
                                        "Gnosis", "Trick", "Rikoll", "Sniffen", "Dirtbox", "Ake", "Nigve" };   // the others (mock)
#define LB_NAMES ((int)(sizeof(lb_names) / sizeof(lb_names[0])))

// The lobby's vote: the pool, who picked and banned what. Set up as it opens.
TRANSIENT static struct {
	qbool open;
	int  n;                           // maps in the pool
	char maps[LB_MAPS][24];
	signed char vote[LB_PLAYERS][LB_MAPS];   // (mock) a player's on a map: +1 a pick, -1 a ban, 0 none (you first, your side, theirs)
	int  picks[LB_MAPS], bans[LB_MAPS];      // a map's picks and bans, everyone's...
	signed char mine[LB_MAPS];               // ...and yours (+1 a pick, -1 a ban)
	int  budget_picks, budget_bans;          // what you may cast (live: the server's)
	struct { char name[40], avatar[64], cover[48]; int elo; qbool me; } who[LB_PLAYERS];   // the players: you first, your side, then theirs
	int  n_who, n_us;
	int  drawn[LB_DRAWN], n_drawn;    // the maps drawn, once the time's out (n_drawn 0 before)
	double drawn_at;                  // (live) when they came in: the reveal runs from here (0: not yet)
	float  window;                    // the vote's seconds in all
	qbool  joined;                    // (live) the server's been joined
	float  chance[LB_MAPS];           // the maps' chances as last worked out (Lb_Chances)...
	unsigned chance_key;              // ...for these votes...
	int    chance_n;                  // ...on a pool this big
	unsigned seed;                    // this lobby's shuffle
	int  pct_was[LB_MAPS];            // a map's chance as last shown (%, + 1: 0 not yet)...
	double pct_at[LB_MAPS];           // ...when it last moved
	int  rv_step, rv_landed;          // the draw's reveal as last drawn: its step, how many landed (a tick, a lock each new one)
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
	const char *id = qwl_mock_modes[Play_FoundMode()].id;
	size_t n = strlen(id);
	strlcpy(out, id, size);
	if (n > 2 && !strcmp(id + n - 2, "at")) out[n - 2] = '\0';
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

// What a player may cast (config.py's _map_vote_budget / picks / bans): 2 + 2,
// capped at a map short of the pool (a ballot on every map says nothing).
static int Lb_MockPicks(void) { int b = min(4, max(1, lb.n - 1)); return min(2, b - b / 2); }
static int Lb_MockBans(void)  { int b = min(4, max(1, lb.n - 1)); return min(2, b - Lb_MockPicks()); }
static int Lb_Picks(void) { return lb.budget_picks; }
static int Lb_Bans(void)  { return lb.budget_bans; }

static float Lb_Multiplier(void)   // config.py's MAP_VOTE_MULTIPLIER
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
	lb.seed = Lb_Hash((unsigned)(curtime * 1000));
	Lobby_Pool();
}

// The others vote as the time runs (mock): each at its own moments, its picks
// then its bans, on distinct maps.
static void Lobby_MockVotes(int total, float vt)
{
	int p, k, picks = Lb_MockPicks(), bans = Lb_MockBans();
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
	int m;
	for (m = 0; m < lb.n; m++) w[m] = (float)pow(Lb_Multiplier(), lb.picks[m] - lb.bans[m]);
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
	int m;
	unsigned key = 2166136261u ^ (unsigned)lb.n;
	for (m = 0; m < lb.n; m++) key = (key ^ (unsigned)(lb.picks[m] * 31 + lb.bans[m])) * 16777619u;
	key ^= (unsigned)(Lb_Multiplier() * 1000);
	if (lb.chance_key == key && lb.chance_n == lb.n) {
		memcpy(chance, lb.chance, sizeof(lb.chance[0]) * lb.n);
		return;
	}
	Lb_Weights(w);
	for (m = 0; m < lb.n; m++) sum += w[m];
	for (m = 0; m < lb.n; m++) chance[m] = lb.n <= LB_DRAWN ? 1.0f : 1 - Lb_Miss(w, skip, m, LB_DRAWN, sum);
	memcpy(lb.chance, chance, sizeof(lb.chance[0]) * lb.n);
	lb.chance_key = key;
	lb.chance_n = lb.n;
}

// The time out: the best of 3's maps, drawn by weight without replacement.
static void Lobby_Draw3(void)
{
	float w[LB_MAPS], sum = 0;
	int m, k;
	Lb_Weights(w);
	for (m = 0; m < lb.n; m++) sum += w[m];
	for (k = 0; k < LB_DRAWN && k < lb.n; k++) {
		float r = Lb_Rand(4242 + k) * sum;
		for (m = 0; m < lb.n - 1 && (w[m] == 0 || (r -= w[m]) > 0); m++) {}
		while (w[m] == 0) m = (m + 1) % lb.n;   // past the end on rounding: the next still in
		lb.drawn[k] = m;
		sum -= w[m];
		w[m] = 0;
	}
	lb.n_drawn = k;
}

// The draw, revealed (after the web's LobbyStage runDraw): a lead-in; then
// for each map drawn in turn a highlight running down the maps not yet
// landed, LB_DRAW_LAPS times round and on to it, each step slower (fast at
// first, slowing hard at the end), landing on it and holding; a settle; the
// maps not drawn fading out one after another; the drawn gathering; a hold;
// then the modal over it all (Draw_LbJoin) as the game's entered.
typedef struct {
	int   cursor;   // the map lit (-1 none)...
	int   step;     // ...which step that is (each new one ticks)
	int   landed;   // how many of the drawn have landed
	float fade;     // seconds into the fading out of the maps not drawn (-1: not yet)
	float gather;   // the drawn gathering, 0..1
	float join;     // seconds the modal's been up (-1: not yet)
} lb_reveal_t;

static qbool Lb_LandedBefore(int m, int k)
{
	int j;
	for (j = 0; j < k; j++) if (lb.drawn[j] == m) return true;
	return false;
}

static lb_reveal_t Lb_Reveal(float t)
{
	lb_reveal_t rv = { -1, -1, 0, -1, 0, -1 };
	int k, i, n, at, steps, rest[LB_MAPS];
	if ((t -= LB_DRAW_LEAD) < 0) return rv;
	for (k = 0; k < lb.n_drawn; k++) {
		for (n = at = i = 0; i < lb.n; i++) {
			if (Lb_LandedBefore(i, k)) continue;
			if (i == lb.drawn[k]) at = n;
			rest[n++] = i;
		}
		steps = n * LB_DRAW_LAPS + at + 1;
		for (i = 0; i < steps; i++) {
			float d = LB_DRAW_STEP + LB_DRAW_EASE * (float)pow((float)i / steps, 2.2);
			if (t < d) { rv.cursor = rest[i % n]; rv.step = k * 1000 + i; return rv; }
			t -= d;
		}
		rv.landed = k + 1;
		if (t < LB_DRAW_HOLD) return rv;
		t -= LB_DRAW_HOLD;
	}
	if ((t -= LB_DRAW_SETTLE) < 0) return rv;
	rv.fade = t;
	if ((t -= LB_DRAW_FADE + max(0, lb.n - lb.n_drawn - 1) * LB_DRAW_STAGGER) < 0) return rv;
	rv.gather = EaseInOutCubic(Clamp01(t / LB_DRAW_GATHER));
	if ((t -= LB_DRAW_GATHER + LB_DRAW_HANDOVER) >= 0) rv.join = t;
	return rv;
}

// The seconds as tabular figures: each digit centred in the widest's room,
// so the title beside them holds still as they count down.
static float Lb_DigitW(qwl_text_t t)
{
	float w = 0;
	char d[2] = "0";
	for (; d[0] <= '9'; d[0]++) w = max(w, UI_TextWidth(t, d));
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

static color_t Lb_Mix(color_t a, color_t b, float k)
{
	byte x[4], y[4];
	COLOR_TO_RGBA(a, x);
	COLOR_TO_RGBA(b, y);
	return RGBA_TO_COLOR((byte)(x[0] + (y[0] - x[0]) * k), (byte)(x[1] + (y[1] - x[1]) * k), (byte)(x[2] + (y[2] - x[2]) * k), 255);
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
	UI_Fill(Rect(dir < 0 ? x0 - LB_BAR_W : x0, y - h / 2, LB_BAR_W, h), Lb_Mix(COL_ACCENT, QWL_RGB(QWL_HEX_BG, 255), LB_FUSE_BURNT));   // what's burnt: the same, faint
	UI_Fill(Rect(dir < 0 ? tip : x0, y - h / 2, bw, h), COL_ACCENT);
	for (i = 0; i < LB_FUSE_SLICES; i++) {   // no edge where it burns: hotter toward it, then cooling off behind it into the burnt
		float u = (i + 0.5f) / LB_FUSE_SLICES, w = LB_FUSE_HEAT / LB_FUSE_SLICES;
		float hx = tip - dir * LB_FUSE_HEAT * (1 - u), cx2 = tip + dir * LB_FUSE_COOL * u, cw = LB_FUSE_COOL / LB_FUSE_SLICES;
		if (LB_FUSE_HEAT * (1 - u) < bw)
			UI_Fill(Rect(dir < 0 ? hx : hx - w, y - h / 2, w + 0.5f, h), Lb_Mix(COL_ACCENT, COL_ACCENT_HOT, u * u * (3 - 2 * u)));
		if (LB_FUSE_COOL * u < LB_BAR_W - bw)
			UI_Fill(Rect(dir < 0 ? cx2 - cw : cx2, y - h / 2, cw + 0.5f, h),
			        Lb_Mix(COL_ACCENT_HOT, Lb_Mix(COL_ACCENT, QWL_RGB(QWL_HEX_BG, 255), LB_FUSE_BURNT), u * u * (3 - 2 * u)));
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

static float Lb_In(float t, float at)
{
	return EaseOutCubic(Clamp01((t - at) / LB_IN_T));
}

// Another player's portrait (mock): one of the atlas's each.
static const char *Lb_MockAvatar(int player)
{
	return va("avatar-%d", 1 + (int)(Lb_Hash(lb.seed + player * 53) % 60));
}

// A side's player, by how many it has (1on1's alone: largest; 4on4's four the
// least): their portrait, their name's size.
static const struct { float face, name; } lb_side_face[] = { { 144, 42 }, { 112, 34 }, { 88, 30 }, { 76, 28 } };

static int Lb_SideSize(int n)
{
	return min(max(n, 1), (int)(sizeof(lb_side_face) / sizeof(lb_side_face[0]))) - 1;
}

// A screen edge's light, in its side's colour (theirs: the right), after the
// hex frames' pillars: a faint glare along the edge; off it a soft light
// reaching in, its reach a smooth wave along the edge that rolls slowly (thin
// slices of a beam close enough to blend); over that, beams drifting slowly
// up and down, each growing and dying back on its own slow beat, tall enough
// to run into their neighbours, so it moves but is never jagged.
static void Draw_LbEdge(qbool right, float e)
{
	color_t c = QWL_RGB(right ? LB_HEX_THEM : LB_HEX_US, 255);
	float now = (float)curtime, ph = right ? 2.1f : 0, y;
	int i, sd = right ? 101 : 0;
	UI_BlendAdd();
	UI_PicTint(Rect(right ? CW - LB_GLARE_W : 0, 0, LB_GLARE_W, CH), right ? "edge-glare-r" : "edge-glare", c, LB_GLARE_A * e);
	for (y = -LB_EDGE_SLICE; y < CH + LB_EDGE_SLICE; y += LB_EDGE_STEP) {
		float w = 0.5f * (float)sin(y * 0.0045f + now * 0.21f + ph) + 0.3f * (float)sin(y * 0.0110f - now * 0.13f + ph * 2)
		        + 0.2f * (float)sin(y * 0.0190f + now * 0.29f + ph * 3);   // -1..1
		float reach = LB_EDGE_REACH * (0.68f + 0.32f * w);
		UI_PicTint(Rect(right ? CW - reach : 0, y - LB_EDGE_SLICE / 2, reach, LB_EDGE_SLICE), right ? "edge-beam-r" : "edge-beam", c,
		           LB_EDGE_A * (0.8f + 0.2f * w) * e);
	}
	for (i = 0; i < LB_EDGE_BEAMS; i++) {
		float drift = LB_EDGE_DRIFT * (float)sin(now * (0.14f + 0.18f * Hash01(sd + i * 41)) + 6.28f * Hash01(sd + i * 43));
		float by = CH * (i + 0.5f + 0.6f * (Hash01(sd + i * 3) - 0.5f)) / LB_EDGE_BEAMS + drift, hgt = LB_EDGE_BEAM_H * (0.8f + 0.4f * Hash01(sd + i * 5));
		float f1 = 0.3f + 0.5f * Hash01(sd + i * 11), f2 = 0.7f + 1.1f * Hash01(sd + i * 13), bph = 6.28f * Hash01(sd + i * 17);
		float on = 0.5f + 0.5f * (float)sin(now * f1 + bph) * (float)sin(now * f2 * 0.37f + bph * 2);
		float reach = LB_EDGE_BEAM_REACH * (0.65f + 0.35f * Hash01(sd + i * 19)) * (0.62f + 0.38f * on);   // each its own length, swelling and ebbing
		UI_PicTint(Rect(right ? CW - reach : 0, by - hgt / 2, reach, hgt), right ? "edge-beam-r" : "edge-beam", c, LB_EDGE_BEAM_A * (0.35f + 0.65f * on) * e);
	}
	UI_BlendNormal();
}

// A side's height: its players' rows.
static float Lb_SideH(int n)
{
	float face = lb_side_face[Lb_SideSize(n)].face;
	return n < 1 ? 0 : face + (n - 1) * (face + LB_SIDE_ROW_GAP);
}

// Another player's elo (mock): somewhere 900..2400.
static int Lb_MockElo(int player)
{
	return 900 + (int)(Lb_Hash(lb.seed + player * 97) % 1500);
}

// A side: a player a row, a square portrait framed in the side's colour and
// their name, their elo under it in their tier's colour; yours on the left (portrait first), theirs on the right (name
// first), evenly down it.
static void Draw_LbSide(float x, float y, qbool right, int first, int n, float e)
{
	color_t c = QWL_RGB(right ? LB_HEX_THEM : LB_HEX_US, 255);
	float fs = lb_side_face[Lb_SideSize(n)].face, row = fs + LB_SIDE_ROW_GAP;
	float ns = lb_side_face[Lb_SideSize(n)].name;
	qwl_text_t nt = THead(ns, COL_WHITE), et = THead(ns * LB_SIDE_ELO, COL_WHITE);
	float nh = UI_CapHeight(nt), eh = UI_CapHeight(et), gap = ns * 0.3f;
	int i;
	for (i = 0; i < n; i++) {
		int p = first + i;
		float ry = y + i * row, dx = (right ? 40 : -40) * (1 - e);
		qwl_rect_t face = Rect(right ? x - fs + dx : x + dx, ry, fs, fs);
		const char *name = lb.who[p].name;
		int elo = lb.who[p].elo;
		qwl_rect_t pic = RInset(face, fs * (LB_FACE_LINE + LB_FACE_GAP));
		float ty = ry + (fs - nh - gap - eh) / 2, tx = right ? face.x - 20 - 300 : face.x + face.w + 20;
		UI_AvatarSquare(pic, lb.who[p].avatar, 1.0f);
		UI_NineSliceTint(face, pic.w * QWL_AVATAR_SQ_R + fs * (LB_FACE_LINE + LB_FACE_GAP), "rim-white-6", c, 1.0f);   // its frame, a gap off it, the corners parallel
		et.color = QWL_RGB(tiers[lb.who[p].me ? TierFor(elo) : TierByElo(elo)].hex, 255);   // under the name its elo, in its tier's colour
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
	float even = (float)LB_DRAWN / max(1, lb.n);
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
		lb.pct_at[m] = curtime;
	}
	u = lb.pct_at[m] ? Clamp01((float)(curtime - lb.pct_at[m]) / LB_CHANCE_POP) : 1;
	k = 1 + LB_CHANCE_GROW * (float)sin(M_PI * u);   // out and back...
	k = (float)floor(k * 10 + 0.5f) / 10;             // ...in a few steps: each size is new glyphs (qwl_text.c), so not a new one every frame
	UI_ScaleBegin(x - w / 2, y, k, k);
	UI_TextAt(x - w, y - h / 2, t, s);
	UI_ScaleEnd();
}

// A map's card, a row of the stack, after Overwatch's: a frame round it (a
// band, a dark line hugging the shot), the shot across it, on it its name,
// its chance, and a pick and a ban with how many cast each. The band slate;
// under the pointer (it or its buttons, which grow) the shot clears and the
// band lightens; yours picked (or drawn) white, banned dim red. Drawn, it's
// numbered; not, it sinks.
static void Draw_LbCard(qwl_rect_t r, int m, float chance, float e, const lb_reveal_t *rv)
{
	int picks, bans, p, as = 0, li = 0, k;
	qbool drawn = false;
	qbool open = lb.n_drawn == 0, mine_p = lb.mine[m] > 0, mine_b = lb.mine[m] < 0;
	int h = UI_Hover();
	float hk = UI_EaseK(HIT_LOBBY_CARD0 + m, open && (h == HIT_LOBBY_CARD0 + m || h == HIT_LOBBY_PICK0 + m || h == HIT_LOBBY_BAN0 + m));   // under the pointer, it or its buttons: one weight, no dip between them
	qbool lit = rv->cursor == m;
	qwl_text_t nm = THead(24, COL_WHITE), pc;
	const char *shot = va("mapshot/%s", lb.maps[m]);
	color_t bezel;
	float old, sc = lit ? 1.02f : 1.0f, gone = 0;
	qwl_rect_t in;
	for (p = 0; p < rv->landed; p++) if (lb.drawn[p] == m) as = p + 1;   // landed: its place
	for (k = 0; k < lb.n_drawn; k++) drawn |= lb.drawn[k] == m;
	if (!drawn && rv->fade >= 0) {   // not drawn: fading out after the rest above it
		for (p = 0; p < m; p++)
			for (li++, k = 0; k < lb.n_drawn; k++) if (lb.drawn[k] == p) { li--; break; }
		gone = EaseOutCubic(Clamp01((rv->fade - li * LB_DRAW_STAGGER) / LB_DRAW_FADE));
		if (gone >= 1) return;
		sc *= 1 - 0.1f * gone;
	}
	bezel = as ? COL_WIN : lit ? COL_ACCENT : !open ? QWL_RGB(LB_HEX_BEZEL, 255)
	      : mine_p ? COL_WHITE : mine_b ? QWL_RGB(LB_HEX_BANNED, 255) : Lb_Mix(QWL_RGB(LB_HEX_BEZEL, 255), QWL_RGB(LB_HEX_BEZEL_HOT, 255), hk);
	pc = THead(28, as ? COL_WIN : lit ? COL_ACCENT : Lb_ChanceColor(chance));
	picks = lb.picks[m];
	bans = lb.bans[m];
	r = RCentered(ROffset(r, 0, 26 * (1 - e)), r.w * sc, r.h * sc);
	old = PushAlpha(e * (1 - gone));   // (only as it leaves)

	// the shot (dimmed under what's on it), then the frame over it: the band, a
	// dark line hugging the shot (LB_FRAME_IN in all, its outer LBF_LINE + LBF_GAP bare)
	in = RInset(r, LB_FRAME_IN);
	UI_Card(in, QWL_RGB(LB_HEX_CARD, 255));
	UI_PicRounded(in, UI_PicExists(shot) ? shot : "mapshot/_none", 16.0f / 9.0f, LB_FRAME_R, 1.0f);   // cut to the card's shape: its middle
	UI_PicRoundedTintAt(in, in, "solid-white", QWL_RGB(LB_HEX_CARD, 255), LB_FRAME_R, LB_SHOT_DIM + (LB_SHOT_DIM_HOT - LB_SHOT_DIM) * (lit || as ? 1 : hk));
	UI_NineSlice(r, LB_FRAME_CELL, "lb-frame-dark", 1.0f);
	UI_NineSliceTint(r, LB_FRAME_CELL, "lb-frame-band", bezel, 1.0f);

	// across the shot: its place once drawn, its name; its chance, the pick and the ban at its end
	if (open) UI_Region(HIT_LOBBY_CARD0 + m, r);   // under its buttons (theirs drawn after)
	{
		float my = in.y + in.h / 2, bw = 58, bx = in.x + in.w - 18 - 2 * bw - 8, nx = in.x + 22;
		if (as) {   // drawn: its place
			qwl_rect_t badge = Rect(nx, my - 12, 64, 24);
			UI_Card(badge, COL_WIN);
			UI_TextBox(badge, TLabel(11, COL_WHITE), HA_CENTER, VA_MIDDLE, va("MAP %d", as));
			nx += 64 + 14;
		}
		UI_TextBox(Rect(nx, in.y, bx - nx - 110, in.h), nm, HA_LEFT, VA_MIDDLE, UI_Upper(lb.maps[m]));
		Draw_LbChance(m, bx - 20, my, pc, chance);
		Draw_LbButton(HIT_LOBBY_PICK0 + m, Rect(bx, my - LB_BTN / 2, bw, LB_BTN), true, picks, mine_p, open && (mine_p || (!mine_b && Lb_Mine(1) < Lb_Picks())));
		Draw_LbButton(HIT_LOBBY_BAN0 + m, Rect(bx + bw + 8, my - LB_BTN / 2, bw, LB_BTN), false, bans, mine_b, open && (mine_b || (!mine_p && Lb_Mine(-1) < Lb_Bans())));
	}
	if (!open && !as && !lit) UI_Card(r, QWL_RGB(QWL_HEX_BG, LB_WAIT_DIM));   // waiting in the draw: sunk a little
	PopAlpha(old);
}

// The draw done: a modal as the ready check's (all under it going to
// black, a band growing from its middle, the strip under it, empty);
// in the band ENTERING GAME, the spinner beside it, sliding in from the left.
// t: seconds it's been up.
static void Draw_LbJoin(float t)
{
	float dim = LB_JOIN_DIM * EaseOutCubic(Clamp01(t / LB_JOIN_DIM_T)), grow = EaseOutCubic(Clamp01(t / LB_JOIN_GROW_T));
	float cy = CH / 2, h = (LB_JOIN_BAND_H + LB_JOIN_STRIP_H) * grow, strip_h = LB_JOIN_STRIP_H * grow;
	float e = EaseOutCubic(Clamp01((t - LB_JOIN_IN_AT) / LB_JOIN_IN_T)), o;
	qwl_rect_t band, strip;
	UI_Backdrop(HIT_READY_BACK, Rect(0, 0, CW, CH));   // nothing under it takes a click
	UI_Fill(Rect(0, 0, CW, CH), QWL_RGB(0x000000, (int)(255 * dim)));
	if (h < 1) return;
	band = UI_SnapRect(Rect(0, cy - h / 2, CW, h - strip_h));
	strip = UI_SnapRect(Rect(0, band.y + band.h, CW, strip_h));
	UI_Fill(Rect(strip.x, strip.y - 2, strip.w, strip.h + 2), QWL_RGB(LB_HEX_JOIN_STRIP, 255));   // the strip first, on up under the band: no row between them
	UI_Fill(band, QWL_RGB(LB_HEX_JOIN_BAND, 255));
	if (e <= 0) return;
	o = PushAlpha(e);
	Draw_Entering(band, "ENTERING GAME", -LB_JOIN_SLIDE * (1 - e));
	PopAlpha(o);
}

static void Lobby_Live(const qwl_mm_t *mt, float *left, float *rt);
static void Lobby_Mock(float vt, float *left, float *rt);

// A side in the way into the game, after Overwatch's: a row a player — their
// cover across it, a tile with their portrait, their name over a shade from
// it, their tier's badge at its end, the side's colour along the edge toward
// VS.
static void Draw_IntroSide(qwl_rect_t box, qbool right, int first, int n, float e)
{
	color_t c = QWL_RGB(right ? LB_HEX_THEM : LB_HEX_US, 255);
	float rh = CH * (n <= 2 ? LB_INTRO_ROW_BIG : LB_INTRO_ROW);
	float h = n * rh + (n - 1) * LB_INTRO_ROW_GAP, y = box.y + (box.h - h) / 2, bar = box.w * LB_INTRO_BAR;
	float old = PushAlpha(e), x = box.x + (right ? 1 : -1) * LB_INTRO_SLIDE * (1 - e);
	int i;
	for (i = 0; i < n; i++, y += rh + LB_INTRO_ROW_GAP) {
		int p = first + i;
		qwl_rect_t r = Rect(x, y, box.w, rh), tile = Rect(right ? x + bar : x, y, rh, rh);
		qwl_text_t nt = THead(rh * 0.34f, COL_WHITE);
		float tx = tile.x + tile.w + 18;
		UI_PicRoundedAt(r, Rect(r.x, r.y + r.h / 2 - r.w * 2 / 3.0f, r.w, r.w * 4 / 3.0f), va("covers/%s", lb.who[p].cover[0] ? lb.who[p].cover : "cover-2"), 0, 1.0f);
		UI_PicTint(Rect(tile.x + tile.w, r.y, r.w * 0.55f, r.h), "hwash", QWL_RGB(LB_HEX_INTRO_TILE, 255), 1.0f);   // a shade from the tile under the name
		UI_Card(tile, QWL_RGB(LB_HEX_INTRO_TILE, 255));
		UI_AvatarSquare(RInset(tile, rh * 0.1f), lb.who[p].avatar, 1.0f);
		UI_Fill(Rect(right ? r.x : r.x + r.w - bar, r.y, bar, r.h), c);   // the side's colour, toward VS
		UI_TextBox(Rect(tx, r.y, r.w * 0.6f, r.h), nt, HA_LEFT, VA_MIDDLE, UI_Upper(lb.who[p].name));
		{   // at its end, their tier's badge
			float bs = rh * 0.7f, bx = right ? r.x + r.w - bs - rh * 0.15f : r.x + r.w - bar - bs - rh * 0.15f;
			Draw_TierBadge(Rect(bx, r.y + (rh - bs) / 2, bs, bs), lb.who[p].me ? TierFor(lb.who[p].elo) : TierByElo(lb.who[p].elo), false);
		}
	}
	PopAlpha(old);
}

// 0..1 eased out past its end and back (an overshoot that settles).
static float Lb_EaseOutBack(float u)
{
	float c = 1.70158f;
	return 1 + (c + 1) * (u - 1) * (u - 1) * (u - 1) + c * (u - 1) * (u - 1);
}

// Light added over the screen, its colour, this strong (UI_BlendAdd's).
static void Lb_Light(float x, float y, float w, float h, const char *pic, unsigned hex, float a)
{
	if (a > 0.003f) UI_PicTint(RCentered(Rect(x, y, 0, 0), w, h), pic, QWL_RGB(hex, 255), min(a, 1.0f));
}

// The way into the game (Play_GameIntro), after Overwatch's (measured off a
// recording, frame by frame; m: seconds since the map came up): ENTERING GAME
// going to black; the map cut in; a point of light in the middle (+0.05)
// erupting (+0.1): a white-gold flash, rays and a ring of light going out, the
// blast going up — a jet of light shooting up off the screen, sparks flung up
// with it — and gone, VS born of it (+0.11), white-hot, cooling to its
// colours; then
// (+0.63) VS drawing in as the sides come in either side, the map's name
// bottom right (+0.37); a hold; all of it going to the game (your view). t: seconds into it; a preview (qwl_intro) without
// a match: the mock's players.
void Lobby_DrawIntro(float t)
{
	const qwl_mm_t *mt = Play_Match();
	float out = 1 - EaseInOutCubic(Clamp01((t - INTRO_OUT_AT) / (INTRO_SECS - INTRO_OUT_AT)));
	float m = t - LB_INTRO_MAP_AT, cx = CW / 2, cy = CH * 0.5f, old, l, r;
	float sides = EaseOutCubic(Clamp01((m - LB_I_SIDES) / LB_I_SIDES_T));   // (half way through VS drawing in)
	const char *map;
	int i;
	if (!lb.open) Lobby_Open();
	if (mt) Lobby_Live(mt, &l, &r);   // the players (lb.who), as the lobby had them
	else Lobby_Mock(0, &l, &r);
	map = mt && mt->n_series ? mt->series[0] : lb.n ? lb.maps[0] : "";
	old = PushAlpha(out);

	{   // the ground: black, then the map cut in, drawing in slowly, a shade on it till the sides come
		float z = 1.0f + LB_INTRO_PUSH * Clamp01(t / INTRO_SECS), w = CW * z, h = w * 9 / 16;
		const char *shot = va("mapshot/%s", map);
		if (h < CH * z) { h = CH * z; w = h * 16 / 9; }
		UI_Fill(Rect(0, 0, CW, CH), COL_BLACK);
		UI_Pic(Rect(cx - w / 2, cy - h / 2, w, h), UI_PicExists(shot) ? shot : "mapshot/_none", Clamp01(m / 0.06f));
		UI_Fill(Rect(0, 0, CW, CH), QWL_RGB(0x000000, (int)(255 * LB_INTRO_SHADE * (1 - sides))));
	}
	if (t < LB_INTRO_MAP_AT) {   // ENTERING GAME going
		float o = PushAlpha(1 - EaseOutCubic(t / LB_INTRO_MAP_AT));
		Draw_LbJoin(10.0f);
		PopAlpha(o);
	}

	UI_BlendAdd();
	if (m > 0) {
		// the point, erupting: a flash, rays, a ring of light going out; the blast going up —
		// a jet of light shooting up off the screen, its tail after it, sparks flung up with it
		float pt = Clamp01((m - 0.05f) / 0.06f) * (1 - Clamp01((m - 0.12f) / 0.05f));
		float burst = m < 0.1f ? 0 : m < 0.17f ? EaseOutCubic((m - 0.1f) / 0.07f) : 1 - EaseInOutCubic(Clamp01((m - 0.17f) / 0.3f));
		float ring = Clamp01((m - 0.1f) / 0.5f), rd = CH * 2.1f * EaseOutCubic(ring);
		float head = cy - (cy + CH * 0.25f) * EaseOutCubic(Clamp01((m - 0.1f) / LB_I_JET_T));      // the jet's top, off the screen...
		float tail = cy - (cy + CH * 0.25f) * EaseInCubic(Clamp01((m - 0.16f) / LB_I_JET_T));      // ...and its foot after it
		float jet = Clamp01((m - 0.1f) / 0.03f) * (1 - Clamp01((m - 0.16f - LB_I_JET_T * 0.6f) / (LB_I_JET_T * 0.4f)));
		Lb_Light(cx, cy, 90, 90, "glow-white", 0xffffff, pt);
		Lb_Light(cx, cy, CH * 1.15f, CH * 1.05f, "glow-white", 0xfff1d0, burst * 1.2f);
		Lb_Light(cx, cy, CH * 0.55f, CH * 0.5f, "glow-white", 0xffffff, burst);
		Lb_Light(cx, cy, CH * 1.9f, CH * 1.3f, "fuse-flare", 0xffd9a0, burst * 0.95f);
		if (ring > 0 && ring < 1) Lb_Light(cx, cy, rd, rd, "ring-soft", 0xffe0b0, (1 - ring) * (1 - ring) * 0.7f);
		if (tail - head > 2) {
			float h = tail - head;
			UI_PicTint(Rect(cx - 45 * (1 + burst), head, 90 * (1 + burst), h), "light-band", QWL_RGB(LB_HEX_JET, 255), min(1.0f, jet * 0.8f));
			UI_PicTint(Rect(cx - 9, head, 18, h), "light-band", COL_WHITE, min(1.0f, jet));
		}
		for (i = 0; i < LB_I_SPARKS; i++) {   // flung up with it, slowing, falling back a little, going out
			float born = 0.1f + 0.08f * Hash01(i * 3), life = 0.45f + 0.35f * Hash01(i * 5), u = (m - born) / life;
			float vx = (Hash01(i * 7) - 0.5f) * CW * 0.35f, vy = -CH * (0.7f + 1.0f * Hash01(i * 11)), tt = u * life;
			float sx = cx + vx * tt, sy = cy + vy * tt + 0.5f * CH * 1.6f * tt * tt, sz = 4 + 8 * Hash01(i * 13);
			if (u <= 0 || u >= 1) continue;
			Lb_Light(sx, sy, sz, sz * 3, "glow-white", u < 0.3f ? 0xffffff : 0xffc070, (1 - u) * 0.95f);
		}
	}
	UI_BlendNormal();
	{   // VS, born of the blast: out of its light, white-hot, swelling past its size and
		// settling, cooling to its colours; holding; then drawing in to make room as the
		// sides come (they set off half way through it); its light behind it, breathing
		// (pictures: scaled freely, no glyphs to rasterise)
		float born = Clamp01((m - LB_I_VS) / LB_I_VS_T), land = 0.3f + 0.7f * Lb_EaseOutBack(born);
		float shrink = EaseInOutCubic(Clamp01((m - LB_I_VS_IN) / LB_I_VS_IN_T)), k = land * (1 - 0.55f * shrink);
		float hot = 1 - EaseInOutCubic(Clamp01((m - LB_I_VS_COOL) / LB_I_VS_COOL_T));
		float w = CH * 0.42f * k, h = w * 420 / 640, a = Clamp01(born * 3);
		if (born > 0) {
			qwl_rect_t vr = Rect(cx - w / 2, cy - h / 2, w, h);
			UI_BlendAdd();
			Lb_Light(cx, cy, w * 1.6f, h * 1.4f, "glow-white", QWL_HEX_ACCENT, a * (0.3f + 0.08f * (float)sin(curtime * 2.4)));   // the accent's light round it...
			Lb_Light(cx, cy, w * 1.6f, h * 1.4f, "glow-white", 0xffffff, a * 0.6f * hot);                                    // ...white while it's hot
			UI_BlendNormal();
			UI_Pic(vr, "vs-mark", a);
			if (hot > 0) UI_Pic(vr, "vs-mark-white", a * hot);   // white-hot over it, cooling off
		}
	}
	if (sides > 0) {   // the sides, either side of it
		float pw = CW * LB_INTRO_SIDE_W, gap = CW * LB_INTRO_SIDE_GAP;
		Draw_IntroSide(Rect(cx - gap - pw, 0, pw, CH), false, 0, lb.n_us, sides);
		Draw_IntroSide(Rect(cx + gap, 0, pw, CH), true, lb.n_us, lb.n_who - lb.n_us, sides);
	}
	{   // bottom right: what it is, and the map
		float e = EaseOutCubic(Clamp01((m - 0.37f) / 0.25f)), o = PushAlpha(e);
		qwl_text_t k = TLabel(14, COL_ACCENT), mp = THead(CH * 0.075f, COL_WHITE);
		k.track = 0.35f;
		UI_TextBox(Rect(CW * 0.5f + 30 * (1 - e), CH * 0.85f - 26, CW * 0.47f, 22), k, HA_RIGHT, VA_MIDDLE,
		           va("%s  -  MAP 1 OF %d", Play_QueueName(0), mt && mt->n_series ? mt->n_series : LB_DRAWN));
		UI_TextBox(Rect(CW * 0.5f + 30 * (1 - e), CH * 0.85f, CW * 0.47f, CH * 0.09f), mp, HA_RIGHT, VA_MIDDLE, UI_Upper(map));
		PopAlpha(o);
	}
	PopAlpha(old);
}

// The lobby as the mock plays it (qwl_mock): the others voting as the time
// runs, the draw at its end. vt: seconds into the vote; *left (0..1) of it to
// run, *rt into the reveal.
static void Lobby_Mock(float vt, float *left, float *rt)
{
	qwl_me_t me = QWL_API_Me();
	int ready, total = min(Play_FoundPlayers(&ready), LB_PLAYERS), p, m;
	if (!lb.n_drawn) {
		if (vt < 1) Lobby_Pool();   // the season's pool may come in as it opens
		Lobby_MockVotes(total, vt);
	}
	lb.budget_picks = Lb_MockPicks();
	lb.budget_bans = Lb_MockBans();
	for (m = 0; m < lb.n; m++) {
		lb.picks[m] = lb.bans[m] = 0;
		for (p = 0; p < total; p++) { lb.picks[m] += lb.vote[p][m] > 0; lb.bans[m] += lb.vote[p][m] < 0; }
		lb.mine[m] = lb.vote[0][m];
	}
	if (!lb.n_drawn && vt >= LOBBY_VOTE_SECS) Lobby_Draw3();
	for (p = 0; p < total; p++) {
		strlcpy(lb.who[p].name, p == 0 ? me.username : lb_names[(p - 1) % LB_NAMES], sizeof(lb.who[p].name));
		strlcpy(lb.who[p].avatar, p == 0 ? me.avatar_id : Lb_MockAvatar(p), sizeof(lb.who[p].avatar));
		strlcpy(lb.who[p].cover, p == 0 ? me.cover_id : va("cover-%d", 1 + (int)(Lb_Hash(lb.seed + p * 31) % 40)), sizeof(lb.who[p].cover));
		lb.who[p].elo = p == 0 ? me.elo : Lb_MockElo(p);
		lb.who[p].me = p == 0;
	}
	lb.n_who = total;
	lb.n_us = max(1, total / 2);
	lb.window = LOBBY_VOTE_SECS;
	*left = Clamp01(1 - vt / LOBBY_VOTE_SECS);
	*rt = vt - LOBBY_VOTE_SECS;
}

// The lobby as the server has it (Play_Match): its pool, everyone's picks and
// bans as counts, yours, the players (yours first, then your side, then
// theirs), the time left, the maps drawn once they are (the reveal from when
// they came in).
static void Lobby_Live(const qwl_mm_t *mt, float *left, float *rt)
{
	int m, p, k, side;
	lb.n = min(mt->n_pool, LB_MAPS);
	for (m = 0; m < lb.n; m++) {
		strlcpy(lb.maps[m], mt->pool[m].map, sizeof(lb.maps[0]));
		lb.picks[m] = mt->pool[m].picks;
		lb.bans[m] = mt->pool[m].bans;
		lb.mine[m] = mt->pool[m].mine;
	}
	lb.budget_picks = mt->picks_per_player;
	lb.budget_bans = mt->bans_per_player;
	lb.n_who = lb.n_us = 0;
	for (side = 0; side < 2; side++) {   // yours, you first; then theirs
		for (k = 0; k < 2; k++) {
			for (p = 0; p < mt->n_players && lb.n_who < LB_PLAYERS; p++) {
				const qwl_mm_player_t *pl = &mt->players[p];
				if ((pl->team == mt->my_team) != (side == 0) || (side == 0 && pl->me != (k == 0)) || (side == 1 && k)) continue;
				strlcpy(lb.who[lb.n_who].name, pl->name, sizeof(lb.who[0].name));
				strlcpy(lb.who[lb.n_who].avatar, pl->avatar, sizeof(lb.who[0].avatar));
				strlcpy(lb.who[lb.n_who].cover, pl->cover, sizeof(lb.who[0].cover));
				lb.who[lb.n_who].elo = pl->elo;
				lb.who[lb.n_who].me = pl->me;
				lb.n_who++;
				lb.n_us += side == 0;
			}
		}
	}
	for (k = 0; k < mt->n_series; k++) {   // a drawn map the pool doesn't list (past its cap, or none sent): on the end of it, so it can be revealed
		for (m = 0; m < lb.n && strcmp(lb.maps[m], mt->series[k]); m++) {}
		if (m == lb.n && lb.n < LB_MAPS) strlcpy(lb.maps[lb.n++], mt->series[k], sizeof(lb.maps[0]));
	}
	if (!lb.drawn_at && mt->status >= QWL_SS_SPAWNING) {   // drawn: in play order (none at all: no reveal, straight on to joining)
		for (k = 0; k < mt->n_series && lb.n_drawn < LB_DRAWN; k++)
			for (m = 0; m < lb.n; m++) if (!strcmp(lb.maps[m], mt->series[k])) { lb.drawn[lb.n_drawn++] = m; break; }
		lb.drawn_at = curtime;
	}
	lb.window = LB_VOTE_WINDOW;
	*left = mt->vote_deadline ? Clamp01((float)(mt->vote_deadline - Sys_DoubleTime()) / LB_VOTE_WINDOW) : 1;
	*rt = lb.drawn_at ? (float)(curtime - lb.drawn_at) : 0;
}

void Lobby_Draw(float t)
{
	const qwl_mm_t *mt = Play_Match();
	int total, side, i;
	float vt = t - LOBBY_VOTE_AT, left, rt, cx = CW / 2, chance[LB_MAPS];
	float top = BAR_H + 10, gy, cw, ch, gy3;
	lb_reveal_t rv;
	if (!lb.open) Lobby_Open();
	if (mt) Lobby_Live(mt, &left, &rt);
	else Lobby_Mock(vt, &left, &rt);
	total = lb.n_who;
	side = lb.n_us;
	rv = lb.n_drawn || (mt && lb.drawn_at) ? Lb_Reveal(rt) : (lb_reveal_t){ -1, -1, 0, -1, 0, -1 };
	if (mt && rv.join >= LB_JOIN_CONNECT_AT && mt->status == QWL_SS_ACTIVE && mt->server[0] && mt->token[0] && !lb.joined) {
		Play_JoinServer();   // the server's up and the reveal's done: in, with this match's token
		lb.joined = true;
	}
	Lb_Chances(chance);
	cw = min((float)LB_CARD_W, CW - 2 * LB_SIDE_W);   // the room between the sides
	// the maps (and the sides on them) centred on the screen, whatever the title above:
	// as tall as keeps them clear of it, the same room left below
	ch = min((float)LB_CARD_H, (CH - 2 * (top + LB_HEAD_H) - (lb.n - 1) * LB_GAP) / max(1, lb.n));
	gy = (CH - (lb.n * ch + (lb.n - 1) * LB_GAP)) / 2;

	// the title, the seconds left, its bars either side shrinking as they run;
	// at the foot the ballot (what's left of yours), once drawn what comes next
	{
		float e = Lb_In(t, LOBBY_VOTE_AT), old = PushAlpha(e), y = top - 50 - 20 * (1 - e);
		qwl_text_t tt = THead(50, COL_WHITE), num = THead(50, COL_ACCENT), sub = TLabel(12, COL_FG_2);
		const char *title = "VOTE FOR MAPS";
		const char *secs = lb.n_drawn ? "" : va("%d", (int)ceil(left * lb.window));
		float tw, nw, x, by;
		tt.track = 0.02f; sub.track = 0.3f;
		tw = UI_TextWidth(tt, title);
		nw = secs[0] ? Lb_DigitW(num) * 2 + 18 : 0;   // room for two, so 9 after 10 holds still too
		x = cx - (tw + nw) / 2;
		by = y + UI_CapHeight(tt) / 2;
		UI_TextAt(x, y, tt, title);
		if (secs[0]) Lb_Digits(x + tw + 18, y, num, secs);
		if (!lb.n_drawn) {
			float gap = (tw + nw) / 2 + 30;
			Draw_LbFuse(cx - gap, by, -1, left);
			Draw_LbFuse(cx + gap, by, 1, left);
		}
		UI_TextBox(Rect(0, CH - LB_BALLOT_Y + 20 * (1 - e), CW, 0), sub, HA_CENTER, VA_MIDDLE, lb.n_drawn
		           ? (lb.rv_landed < lb.n_drawn ? va("DRAWING MAP %d OF %d", lb.rv_landed + 1, lb.n_drawn) : "THE BEST OF 3 IS DRAWN  -  LOADING THE SERVER")
		           : va("PICK %d  -  BAN %d  -  THREE ARE DRAWN, THE MORE PICKED THE LIKELIER  -  YOU HAVE %d + %d LEFT",
		                Lb_Picks(), Lb_Bans(), Lb_Picks() - Lb_Mine(1), Lb_Bans() - Lb_Mine(-1)));
		PopAlpha(old);
	}

	// at the screen's edges, each side's light (after the hex frames' pillars)
	Draw_LbEdge(false, Lb_In(t, LOBBY_VOTE_AT));
	Draw_LbEdge(true, Lb_In(t, LOBBY_VOTE_AT));

	// the sides: yours on the left, theirs on the right, centred on the maps
	{
		float stack_h = lb.n * ch + (lb.n - 1) * LB_GAP;
		float e = Lb_In(t, LOBBY_VOTE_AT + 0.10f), old = PushAlpha(e), y = gy;
		Draw_LbSide(LB_SIDE_X, y + (stack_h - Lb_SideH(side)) / 2, false, 0, side, e);
		Draw_LbSide(CW - LB_SIDE_X, y + (stack_h - Lb_SideH(total - side)) / 2, true, side, total - side, e);
		PopAlpha(old);
	}

	// the maps, stacked down the middle, one after another; once drawn, revealed
	// (a tick each step, a lock as each lands), then the three in a modal over it all
	{
		if (rv.step >= 0 && rv.step != lb.rv_step) UI_Sound(QWL_SND_TICK);
		if (rv.landed > lb.rv_landed) UI_Sound(QWL_SND_CONFIRM);
		lb.rv_step = rv.step; lb.rv_landed = rv.landed;
		gy3 = (CH - (lb.n_drawn * ch + (lb.n_drawn - 1) * LB_GAP)) / 2;   // the drawn gathered, in their order, about the middle
		for (i = 0; i < lb.n; i++) {
			float y = gy + i * (ch + LB_GAP);
			int k;
			for (k = 0; k < lb.n_drawn; k++) if (lb.drawn[k] == i) y += (gy3 + k * (ch + LB_GAP) - y) * rv.gather;
			Draw_LbCard(Rect(cx - cw / 2, y, cw, ch), i, chance[i], Lb_In(t, LOBBY_VOTE_AT + 0.15f + 0.05f * i), &rv);
		}
	}
	if (rv.join >= 0) Draw_LbJoin(rv.join);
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
	if (lb.mine[m] != kind && (lb.mine[m] || Lb_Mine(kind) >= (kind > 0 ? Lb_Picks() : Lb_Bans()))) return true;   // neither yours to take back nor one left to cast
	if (Play_Match()) QWL_API_MatchVote(lb.maps[m], kind > 0);   // the server's (cast, or taken back)
	else lb.vote[0][m] = lb.vote[0][m] == kind ? 0 : kind;
	UI_Sound(QWL_SND_TICK);
	return true;
}

// The lobby gone (the queue's over): the next opens fresh.
void Lobby_Close(void)
{
	lb.open = false;
}

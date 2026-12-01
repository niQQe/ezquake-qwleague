/*
QWLeague match — 2. the lobby, after the ready modal (Overwatch's map vote, the
web's ballot): on the match's backdrop the modal laid, VOTE FOR YOUR MAPS and the
seconds left, its bars either side shrinking as they run; every map in the
mode's season pool (/api/season/maps) as a card — its shot, its name, its
chance of being played, a pick and a ban; your side down the left, theirs
down the right, a portrait and a name each in its side's colour; under
yours, your team's voice (qwl_match_voice.c), each of you ringed as you talk.
What it stands in — the sides, the mode, the frames, a map card's frame — is
the room's (qwl_match_room.c), the game on's too.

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

#define LB_CHANCE_HIGH 1.25f     // a map's chance this much over an even share green, this much under red...
#define LB_CHANCE_LOW  0.75f
#define LB_CHANCE_POP  0.14f     // ...as it moves it pops this long...
#define LB_CHANCE_GROW 0.3f      // ...growing this much at most
#define LB_MAPS       QWL_POOL_MAPS
#define LB_JOIN_CONNECT_AT 1.0f  // (live) the server joined this long into ENTERING GAME (Lobby_JoinAt)
#define LB_CLOCK_LAST 5          // the vote's last seconds: each ticks (QWL_SND_CLOCK), its figures flashing white...
#define LB_CLOCK_T    0.35f      // ...back to the accent over this
#define LB_HIT_AT     0.25f      // the hit under VOTE FOR YOUR MAPS: this long after its band lands...
#define LB_VOICE_AT   0.9f       // ...the announcer saying it once the words have slid in (PB_TEXT_AT + PB_TEXT_T)
#define LB_BAND_SECS  3.1f       // ...its band up this long: the announcer done (~2.4 s in) before what it says fades
#define LB_REVEAL_AT  (PHASE_SECS - 0.3f)   // the draw: VOTE CLOSED, the maps drawn revealed under it as it goes
#define LB_ONE_COL    4          // the maps a row each, stacked between the sides: in one column up to this many, else two (the first the longer)...
#define LB_COL_W      400        // ...a column at most this wide...
#define LB_COL_GAP    16
#define LB_CARD_H     76         // ...a row this tall at most (less, should they not all fit)
#define LB_GAP        8
#define LB_CARD_NAME  18         // a card: its name this far in from the left, its buttons this far in from the right...
#define LB_CARD_PAD   12
#define LB_CHANCE_W   80         // ...room for the chance between them...
#define LB_CHANCE_GAP 14         // ...its figures this far off the buttons
#define LB_BTN        30         // a pick / ban button: this tall, this wide, this far apart...
#define LB_BTN_W      52
#define LB_BTN_GAP    6
#define LB_FUSE_H     9          // the title's bars (fuses, LOBBY_BAR_W each): this thick, this far under the title's middle (its frame's run)...
#define LB_FUSE_DROP  11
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
#define LB_TITLE      "VOTE FOR YOUR MAPS"
#define LB_TITLE_PX   50         // the title this big, the seconds after it this far...
#define LB_SECS_GAP   18
#define LB_TITLE_CLEAR 30        // ...its frame open this far past both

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
	signed char vote[QWL_MM_PLAYERS][LB_MAPS];   // (mock) a player's on a map: +1 a pick, -1 a ban, 0 none (you first, your side, theirs)
	int  picks[LB_MAPS], bans[LB_MAPS];      // a map's picks and bans, everyone's...
	signed char mine[LB_MAPS];               // ...and yours (+1 a pick, -1 a ban)
	int  budget_picks, budget_bans;          // what you may cast (live: the server's)
	int  live_gen;                           // (live) the server's snapshot the lobby was last drawn from...
	qbool sent;                              // ...a vote sent on it: no other till a newer one's drawn (a second would take it back)
	char drawn[QWL_MM_SERIES][QWL_MAP_NAME]; // the maps drawn, in play order, once the time's out...
	int  n_drawn;                            // ...(0 before)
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
TRANSIENT static qwl_season_maps_t lb_season;   // the season's pools (a snapshot: QWLA_CacheGet copies only what's newer)
TRANSIENT static double lb_reach[1 << LB_MAPS]; // (Lb_Chances) each set of maps' chance of being the first drawn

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

// Its pool (the mock's): this season's, else the seed's.
static void Lobby_Pool(void)
{
	char mode[16];
	int i, j;
	Lb_SoloMode(mode, sizeof(mode));
	QWL_API_SeasonMaps(&lb_season);
	lb.n = 0;
	for (i = 0; i < lb_season.count; i++) {
		if (strcmp(lb_season.modes[i].mode, mode)) continue;
		for (j = 0; j < lb_season.modes[i].count && lb.n < LB_MAPS; j++) strlcpy(lb.maps[lb.n++], lb_season.modes[i].maps[j], sizeof(lb.maps[0]));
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

// The ballot open: nothing drawn yet and (the server's) its time not out —
// a vote cast past it is refused.
static qbool Lb_Open(void)
{
	return !lb.n_drawn && (!Match_Session() || Match_VoteLeft() > 0);
}

static int Lb_Mine(int kind)   // your picks (1) or bans (-1) cast
{
	int m, n = 0;
	for (m = 0; m < lb.n; m++) n += lb.mine[m] == kind;
	return n;
}

// Opened for the match shown: the server's pool comes with its match
// (Lobby_Live); the mock's is its own.
static void Lobby_Open(void)
{
	memset(&lb, 0, sizeof(lb));
	lb.open = true;
	lb.for_id = Match_Id();
	lb.seed = Lb_Hash((unsigned)(curtime * 1000));
	lb.heard_t = lb.heard_rt = MATCH_CUE_NONE;
	if (!Match_Session()) Lobby_Pool();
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

// Each map's chance of being drawn (mapVote.ts's seriesDrawChance), exactly
// at any best-of: each set of maps' chance of being the first ones drawn (in
// any order) built up from the sets a map smaller — the next drawn by weight
// from what's left — and a map's chance the sum of the full draws it's in
// (2^n sets at most: a few thousand steps where enumerating the draws took
// ~700k for a best of 5). Worked out again only when a vote moves (the frame
// asks every time).
static void Lb_Chances(float *chance)
{
	float w[LB_MAPS];
	double sum = 0;
	int m, set, draws = Match_SeriesMaps(), sets = 1 << lb.n;
	unsigned key = (2166136261u ^ (unsigned)lb.n) * 16777619u ^ (unsigned)draws;
	for (m = 0; m < lb.n; m++) key = (key ^ (unsigned)(lb.picks[m] * 31 + lb.bans[m])) * 16777619u;
	key ^= (unsigned)(Lb_MockMultiplier() * 1000);
	for (m = 0; m < lb.n; m++) key = (key ^ (unsigned)(lb.weight[m] * 1000)) * 16777619u;
	if (lb.chance_key == key && lb.chance_n == lb.n) {
		memcpy(chance, lb.chance, sizeof(lb.chance[0]) * lb.n);
		return;
	}
	Lb_Weights(w);
	for (m = 0; m < lb.n; m++) {
		sum += w[m];
		chance[m] = lb.n <= draws ? 1.0f : 0.0f;
	}
	if (lb.n > draws) {
		memset(lb_reach, 0, sizeof(lb_reach[0]) * sets);
		lb_reach[0] = 1;
		for (set = 0; set < sets; set++) {   // (a set's every set a map smaller is a smaller number: done before it)
			double p = lb_reach[set], in = 0;
			int n = 0;
			if (p <= 0) continue;
			for (m = 0; m < lb.n; m++) if (set & (1 << m)) { in += w[m]; n++; }
			if (n == draws || sum - in <= 0) {   // the draw done (or nothing left to draw): its maps in
				for (m = 0; m < lb.n; m++) if (set & (1 << m)) chance[m] += (float)p;
				continue;
			}
			for (m = 0; m < lb.n; m++) if (!(set & (1 << m)) && w[m] > 0) lb_reach[set | (1 << m)] += p * w[m] / (sum - in);
		}
	}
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
	for (k = 0; k < Match_SeriesMaps() && k < lb.n && k < QWL_MM_SERIES; k++) {
		float r = Lb_Rand(4242 + k) * sum;
		for (m = 0; m < lb.n - 1 && (w[m] == 0 || (r -= w[m]) > 0); m++) {}
		while (w[m] == 0) m = (m + 1) % lb.n;   // past the end on rounding: the next still in
		strlcpy(lb.drawn[k], lb.maps[m], sizeof(lb.drawn[0]));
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
	float bw = LOBBY_BAR_W * left, h = LB_FUSE_H, tip = x0 + dir * bw, now = (float)UI_AnimTime();
	float flick = 0.8f + 0.2f * (float)sin(now * 31 + dir) * (float)sin(now * 17 + 1.3f) + 0.1f * (float)sin(now * 53);
	float bp = (float)fmod(now / LB_FUSE_BURST + (dir > 0 ? 0.37f : 0), 1.0), burst = bp < 0.18f ? (float)sin(M_PI * bp / 0.18f) : 0;   // now and then it flares up
	float fl = LB_FUSE_FLARE * (flick + 0.6f * burst);
	color_t burnt = ColorMix(COL_ACCENT, COL_BG, LB_FUSE_BURNT);
	int i;
	UI_Fill(Rect(dir < 0 ? x0 - LOBBY_BAR_W : x0, y - h / 2, LOBBY_BAR_W, h), burnt);   // what's burnt: the same, faint
	UI_Fill(Rect(dir < 0 ? tip : x0, y - h / 2, bw, h), COL_ACCENT);
	for (i = 0; i < LB_FUSE_SLICES; i++) {   // no edge where it burns: hotter toward it, then cooling off behind it into the burnt
		float u = (i + 0.5f) / LB_FUSE_SLICES, w = LB_FUSE_HEAT / LB_FUSE_SLICES;
		float hx = tip - dir * LB_FUSE_HEAT * (1 - u), cx2 = tip + dir * LB_FUSE_COOL * u, cw = LB_FUSE_COOL / LB_FUSE_SLICES;
		if (LB_FUSE_HEAT * (1 - u) < bw)
			UI_Fill(Rect(dir < 0 ? hx : hx - w, y - h / 2, w + 0.5f, h), ColorMix(COL_ACCENT, COL_ACCENT_HOT, u * u * (3 - 2 * u)));
		if (LB_FUSE_COOL * u < LOBBY_BAR_W - bw)
			UI_Fill(Rect(dir < 0 ? cx2 - cw : cx2, y - h / 2, cw + 0.5f, h), ColorMix(COL_ACCENT_HOT, burnt, u * u * (3 - 2 * u)));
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

// A pick or a ban: a chevron and how many cast it, dark on white (whiter
// under the pointer, greyed when you've none of it left); yours lit (green, red).
static void Draw_LbButton(int id, qwl_rect_t b, qbool pick, int n, qbool mine, qbool can)
{
	qbool hot = UI_Hover() == id && can;
	color_t lit = pick ? COL_WIN : COL_LOSS;
	color_t ink = mine ? COL_WHITE : COL_INK;
	qwl_text_t t = THead(14, ink);
	if (can) UI_GrowBegin(id, b);   // under the pointer it grows a little
	UI_Card(b, mine ? lit : hot ? COL_WHITE : can ? COL_VOTE_BTN : COL_VOTE_BTN_OFF);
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
// band, a dark line hugging the shot: Room_CardFrame), the shot across it, on
// it its name, its chance, and a pick and a ban with how many cast each. The
// band slate; under the pointer (it or its buttons, which grow) the shot
// clears and the band lightens; yours picked white, banned dim red. The vote
// closed, it sinks.
static void Draw_LbCard(qwl_rect_t r, int m, float chance, float e)
{
	int picks, bans;
	qbool open = Lb_Open(), mine_p = lb.mine[m] > 0, mine_b = lb.mine[m] < 0;
	int h = UI_Hover();
	float hk = UI_EaseK(HIT_LOBBY_CARD0 + m, open && (h == HIT_LOBBY_CARD0 + m || h == HIT_LOBBY_PICK0 + m || h == HIT_LOBBY_BAN0 + m));   // under the pointer, it or its buttons: one weight, no dip between them
	qwl_text_t nm = THead(22, COL_WHITE), pc = THead(26, Lb_ChanceColor(chance));
	color_t bezel = !open ? COL_BEZEL : mine_p ? COL_WHITE : mine_b ? COL_BEZEL_BANNED : ColorMix(COL_BEZEL, COL_BEZEL_HOT, hk);
	float old;
	qwl_rect_t in;
	picks = lb.picks[m];
	bans = lb.bans[m];
	r = ROffset(r, 0, ROOM_CARD_SLIDE * (1 - e));
	old = PushAlpha(e);

	in = Room_CardFrame(r, lb.maps[m], bezel, ROOM_SHOT_DIM + (ROOM_SHOT_CLEAR - ROOM_SHOT_DIM) * hk);

	// across the shot: its name; its chance, the pick and the ban at its end
	if (open) UI_Region(HIT_LOBBY_CARD0 + m, r);   // under its buttons (theirs drawn after)
	{
		float my = in.y + in.h / 2, bx = in.x + in.w - LB_CARD_PAD - 2 * LB_BTN_W - LB_BTN_GAP, nx = in.x + LB_CARD_NAME;
		UI_TextBox(Rect(nx, in.y, bx - nx - LB_CHANCE_W, in.h), nm, HA_LEFT, VA_MIDDLE, UI_Upper(lb.maps[m]));
		Draw_LbChance(m, bx - LB_CHANCE_GAP, my, pc, chance);
		Draw_LbButton(HIT_LOBBY_PICK0 + m, Rect(bx, my - LB_BTN / 2, LB_BTN_W, LB_BTN), true, picks, mine_p, open && (mine_p || (!mine_b && Lb_Mine(1) < lb.budget_picks)));
		Draw_LbButton(HIT_LOBBY_BAN0 + m, Rect(bx + LB_BTN_W + LB_BTN_GAP, my - LB_BTN / 2, LB_BTN_W, LB_BTN), false, bans, mine_b, open && (mine_b || (!mine_p && Lb_Mine(-1) < lb.budget_bans)));
	}
	if (!open) Room_CardSink(r);   // the vote closed: sunk a little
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
	if (mt->gen != lb.live_gen) lb.sent = false;   // a newer snapshot: your last vote's in it
	lb.live_gen = mt->gen;
	for (k = 0; k < mt->n_series; k++) {   // a drawn map the pool doesn't list (past its cap, or none sent): on the end of it, so it can be revealed
		for (m = 0; m < lb.n && strcmp(lb.maps[m], mt->series[k].map); m++) {}
		if (m == lb.n && lb.n < LB_MAPS) strlcpy(lb.maps[lb.n++], mt->series[k].map, sizeof(lb.maps[0]));
	}
	if (!lb.n_drawn && Match_DrawnAt())   // drawn (the state's word: when it came in, the reveal from then): in play order
		for (k = 0; k < mt->n_series && lb.n_drawn < QWL_MM_SERIES; k++) strlcpy(lb.drawn[lb.n_drawn++], mt->series[k].map, sizeof(lb.drawn[0]));
	*left = Match_VoteLeft();
	*rt = Match_DrawnAt() ? (float)(UI_Now() - Match_DrawnAt()) : 0;
}

// How far either side of the middle the title's frame opens: as wide as the
// title and its seconds need (kept as they go: the room holds still).
static float Lobby_TitleGap(void)
{
	qwl_text_t tt = THead(LB_TITLE_PX, COL_WHITE), num = THead(LB_TITLE_PX, COL_ACCENT);
	tt.track = 0.02f;
	return (UI_TextWidth(tt, LB_TITLE) + Lb_DigitW(num) * 2 + LB_SECS_GAP) / 2 + LB_TITLE_CLEAR;
}

// Over the maps the title, the seconds left (the last ticking, flashing
// white), its bars either side shrinking as they run, its frame; under them,
// the frame upside down, the ballot (what's left of yours) in it.
static void Lobby_Title(const qwl_room_t *L, float lgap, float left, float e)
{
	float old = PushAlpha(e), cx = CW / 2, y, ty = Room_TitleY(L, e), tw, nw, x;
	int left_s = (int)ceil(left * (Match_Session() ? Match_VoteWindow() : LOBBY_VOTE_SECS));
	qwl_text_t tt = THead(LB_TITLE_PX, COL_WHITE), num, sub = TLabel(16, COL_FG_2);
	const char *secs = lb.n_drawn ? "" : va("%d", left_s), *alert = Match_Refused();
	if (!lb.n_drawn && left_s != lb.clock_was) {
		if (lb.clock_was && left_s >= 1 && left_s <= LB_CLOCK_LAST) { Sound_Play(QWL_SND_CLOCK); lb.clock_at = UI_Now(); }
		lb.clock_was = left_s;
	}
	num = THead(LB_TITLE_PX, lb.clock_at ? ColorMix(COL_WHITE, COL_ACCENT, Clamp01((float)(UI_Now() - lb.clock_at) / LB_CLOCK_T)) : COL_ACCENT);
	tt.track = 0.02f; sub.track = 0.3f;
	tw = UI_TextWidth(tt, LB_TITLE);
	nw = secs[0] ? Lb_DigitW(num) * 2 + LB_SECS_GAP : 0;   // room for two, so 9 after 10 holds still too
	x = cx - (tw + nw) / 2;
	y = ty - UI_CapHeight(tt) / 2;
	Room_Frames(L, lgap, e);
	UI_TextAt(x, y, tt, LB_TITLE);
	if (secs[0]) Lb_Digits(x + tw + LB_SECS_GAP, y, num, secs);
	if (!lb.n_drawn) {
		Draw_LbFuse(cx - lgap, ty + LB_FUSE_DROP, -1, left);   // (just under the frame's run the title's on)
		Draw_LbFuse(cx + lgap, ty + LB_FUSE_DROP, 1, left);
	}
	if (!alert[0] && !lb.n_drawn) alert = Match_Stalled();   // (drawn, ENTERING GAME says it)
	if (alert[0]) sub.color = COL_LOSS;   // the server said no to your vote, or the draw's stalled: why, here (not later, elsewhere)
	if (L->said)
		UI_TextBox(Rect(0, Room_SayY(L, e), CW, 0), sub, HA_CENTER, VA_MIDDLE, alert[0] ? UI_Upper(alert) : !Lb_Open()
		           ? "THE VOTE IS CLOSED"
		           : va("PICKS LEFT %d  -  BANS LEFT %d", lb.budget_picks - Lb_Mine(1), lb.budget_bans - Lb_Mine(-1)));   // short: in the frame's gap, as the title is in its
	PopAlpha(old);
}

// Over it all: as it comes in, VOTE FOR YOUR MAPS (the announcer saying it;
// a custom round has no vote: neither; an arranged match's MAP VETO, no
// announcer); once drawn, VOTE CLOSED (a custom round's CUSTOM GAME, an
// arranged match's MAPS SET) in red, the maps drawn revealed under it as it
// goes, then ENTERING GAME (its server's joined by the state, Lobby_JoinAt
// in; should it not be, why). t: the lobby's clock, rt the reveal's; heard_*:
// as last heard.
static void Lobby_Phases(float t, float rt, float heard_t, float heard_rt)
{
	const qwl_mm_t *mt = Match_Session();
	qbool custom = mt && mt->custom_lobby;   // a custom round: its maps were set in its lobby, no vote
	qbool veto = Match_Arranged();           // an arranged match: its veto (no announcer: hers says vote)
	if (!custom) {
		Match_PhaseBand(t - LOBBY_BAND_AT, LB_BAND_SECS, veto ? "MAP VETO" : LB_TITLE, QWL_HEX_PHASE);
		if (!veto) MatchFx_Cue(heard_t, t, LOBBY_BAND_AT + LB_VOICE_AT, QWL_SND_VOICE_VOTE);
		MatchFx_Cue(heard_t, t, LOBBY_BAND_AT + LB_HIT_AT, QWL_SND_VOTE_HIT);
	}
	if (lb.n_drawn) {
		float ju = rt - LB_REVEAL_AT - Reveal_JoinAt(lb.n_drawn);
		Reveal_Draw(rt - LB_REVEAL_AT, heard_rt - LB_REVEAL_AT, lb.drawn, lb.n_drawn);
		Match_PhaseBand(rt, PHASE_SECS, custom ? "CUSTOM GAME" : veto ? "MAPS SET" : "VOTE CLOSED", QWL_HEX_ACCENT_DEEP);
		if (ju >= 0) Join_Draw(ju, "ENTERING GAME", Match_Stalled());
		MatchFx_Cue(heard_rt, rt, LB_REVEAL_AT + Reveal_JoinAt(lb.n_drawn), QWL_SND_ENTER);
		lb.heard_rt = rt;
	}
}

// The lobby, t seconds into Q_LOBBY (an arranged match's: its veto,
// qwl_match_veto.c): the room (qwl_match_room.c, the game on's too) — its
// ground, the mode at the top left, the sides — and in it
// the maps a row each, stacked in one column or two between the sides, as
// wide as fits between the sides' names, as tall as the room has under its
// title; the vote's title over them; its chat (qwl_match_chat.c) in the
// bottom row's middle, up to the line under the maps; its phases over it all.
void Lobby_Draw(float t)
{
	const qwl_mm_t *mt = Match_Session();
	const qwl_roster_t *ro = Match_Roster();
	int i, rows, cols;
	float vt = t - LOBBY_BAND_AT, left, rt, cx = CW / 2, chance[LB_MAPS], e = ArriveIn(t, LOBBY_BAND_AT, LB_IN_T);
	float gy, gh, cw, ch, gw, lgap, heard_t, heard_rt;
	qwl_rect_t mode;
	qwl_room_t L;
	Lobby_Ensure();
	if (mt) Lobby_Live(mt, &left, &rt);
	else if (!Match_Arranged()) Lobby_Mock(vt, &left, &rt);
	else {   // (qwl_mock veto: its own, no vote to run)
		left = 1;
		rt = 0;
	}
	if (!lb.n_drawn && !(mt && mt->custom_lobby))   // the vote (or a veto) up: its bed, faded from VOTE CLOSED to the reveal
		QWL_Host_AmbienceVote(LB_REVEAL_AT);
	heard_t = MatchFx_Heard(lb.heard_t, t);
	heard_rt = MatchFx_Heard(lb.heard_rt, rt);
	if (Match_Arranged()) {   // its veto in the vote's place (its chat with it); its draw the vote's way on
		Veto_Draw(t);
		Lobby_Phases(t, rt, heard_t, heard_rt);
		Arranged_DrawDialogs();
		Room_RoutePicker();
		MatchVoice_Popup();
		lb.heard_t = t;
		return;
	}
	Lb_Chances(chance);
	Room_Ground(e);
	mode = Room_Mode(e, 0);
	lgap = Lobby_TitleGap();
	gw = Room_GridW(ro);
	cols = lb.n > LB_ONE_COL ? 2 : 1;
	rows = max(1, (lb.n + cols - 1) / cols);
	cw = min((float)LB_COL_W, (gw - (cols - 1) * LB_COL_GAP) / cols);
	ch = min((float)LB_CARD_H, (Room_BandMax(mode, lgap) - (rows - 1) * LB_GAP) / rows);
	gh = rows * ch + (rows - 1) * LB_GAP;
	Room_Layout(max(gh, Room_SideH(max(ro->n_us, ro->n - ro->n_us))), mode, lgap, &L);
	gy = L.gy + (L.band - gh) / 2;

	Lobby_Title(&L, lgap, left, e);
	L.row_y = Room_LobbyRowY();   // (its row down by the page's foot: the chat's room over it)
	Room_Sides(ro, &L, e);
	Room_Route(&L, e);
	for (i = 0; i < lb.n; i++) {   // the maps, down the first column then the second, all coming in with the rest
		float gx = cx - (cols * cw + (cols - 1) * LB_COL_GAP) / 2 + (i / rows) * (cw + LB_COL_GAP);
		Draw_LbCard(Rect(gx, gy + (i % rows) * (ch + LB_GAP), cw, ch), i, chance[i], e);
	}
	LobbyChat_Draw(Room_FootY(&L), e);
	Lobby_Phases(t, rt, heard_t, heard_rt);
	Room_RoutePicker();   // the routes' list...
	MatchVoice_Popup();   // ...a teammate's volume, over all of it
	lb.heard_t = t;
}

void Lobby_Persist(qwl_persist_t *p)
{
	PERSIST(p, lb);
}

// An arranged match's veto and controls (theirs); else a pick or a ban
// (again: taken back), while the time runs and you have one left; the
// server's, once the lobby's been drawn from what it says to it (till then,
// a second click would send it again: the server takes that as taking it
// back).
qbool Lobby_Click(int id)
{
	int m = id >= HIT_LOBBY_PICK0 && id <= HIT_LOBBY_PICK_LAST ? id - HIT_LOBBY_PICK0
	      : id >= HIT_LOBBY_BAN0 && id <= HIT_LOBBY_BAN_LAST ? id - HIT_LOBBY_BAN0 : -1;
	signed char kind = id <= HIT_LOBBY_PICK_LAST ? 1 : -1;
	if (LobbyChat_Click(id)) return true;   // (its chat)
	if (Veto_Click(id) || Arranged_Click(id) || Room_RouteClick(id)) return true;   // (an arranged match's veto, controls; the route)
	if (Room_ControlsClick(id)) return true;   // (the game's controls, BACK TO LOBBY)
	if (id >= HIT_LOBBY_CARD0 && id <= HIT_LOBBY_CARD_LAST) return true;   // the card: only lit under the pointer
	if (m < 0) return false;
	if (!Lb_Open() || m >= lb.n) return true;
	if (lb.mine[m] != kind && (lb.mine[m] || Lb_Mine(kind) >= (kind > 0 ? lb.budget_picks : lb.budget_bans))) return true;   // neither yours to take back nor one left to cast
	if (Match_Session()) {   // the server's (cast, or taken back)
		if (lb.sent) return true;
		QWL_API_MatchVote(lb.maps[m], kind > 0);
		lb.sent = true;
	}
	else lb.vote[0][m] = lb.vote[0][m] == kind ? 0 : kind;
	Sound_Play(QWL_SND_TICK);
	return true;
}

// The series' first map: the server's; the mock's, drawn; else the pool's
// first (the lobby opened for the match, if it isn't yet: a preview's).
const char *Lobby_FirstMap(void)
{
	const qwl_mm_t *mt = Match_Session();
	if (mt && mt->n_series) return mt->series[0].map;
	Lobby_Ensure();
	return lb.n_drawn ? lb.drawn[0] : lb.n ? lb.maps[0] : "";
}

// Seconds from the draw to its server joined: VOTE CLOSED, the reveal
// (Reveal_JoinAt; not open for this match: none) and a moment of ENTERING
// GAME.
float Lobby_JoinAt(void)
{
	if (!lb.open || lb.for_id != Match_Id() || !lb.n_drawn) return 0;
	return LB_REVEAL_AT + Reveal_JoinAt(lb.n_drawn) + LB_JOIN_CONNECT_AT;
}

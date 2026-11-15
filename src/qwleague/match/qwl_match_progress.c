/*
QWLeague match — 7. the series over, after its summary: the progression (the
web's MatchMasteryScreen, laid out after Overwatch's hero progression). The
summary's top left's mode and word stay where they were (Victory_Word; its
series goes with the summary); under them, on the ground itself (no panels:
a section's name over it, a hairline down its left), CAREER — its families one under another,
each its icon in a ring that's its climb to its next tier, its count big,
its name under — and MASTERY beside it, the arsenal's weapons two across,
each its icon, its kills big, its name under. Each climbs by what the match
added in turn, the career's first: its count ticking, +N on a chip beside
it; a tier crossed, sparks off its icon in that tier's rarity and the
rarity named beside its name a while. Under both, the achievements the match
unlocked, sliding in one after another in their rarity's light. All of it
played out by PROGRESS_SHOW_T.

The numbers: the mock's made up (MatchMock_Progress). A real match's, once
the server's recorded it: your families with it counted
(/api/user/<you>/achievements, asked after), what it added from its report
(/api/matches/<id>: a match played, a series won, and your lines on each of
its maps: frags, damage given, each weapon's kills, as the server sums them),
the achievements it unlocked (/api/session/<id>/achievements, asked again
while its demos are being read).
*/

#include "qwl_match_internal.h"

#define PR_MARGIN      56      // (the summary's corners' margin: its top left, the header, stays put)
#define PR_TOP         276     // the sections: this far down, at most this wide (centred), the career's this much of it
#define PR_W           1180
#define PR_CAREER_K    0.36f
#define PR_PAD         36      // a section's insides this far off its hairline
#define PR_HEAD        30      // a section's name this far over its rows
#define PR_FOOT        96      // (the foot's buttons: this much of the height kept clear; ESC's way out this far up)
#define PR_ESC_UP      48
#define PR_ROW_MIN     58      // a row: as tall as the height allows, between these
#define PR_ROW_MAX     86
#define PR_RING_K      0.42f   // the career's ring: this much of a row (its radius), this thick, its discs this close (of their size)...
#define PR_RING_W      4
#define PR_RING_STEP   0.4f
#define PR_RING_ICON   1.45f   // ...its icon this much of its radius across
#define PR_ICON_K      0.56f   // the mastery's icon: this much of a row
#define PR_ACH_H       56      // the achievements under it all: a row this tall, its art this big, this far under the sections
#define PR_ACH_ART     40
#define PR_ACH_GAP     22
#define PR_IN_T        0.35f   // a section rising in over this, from this far down...
#define PR_RISE        10
#define PR_CAREER_IN   0.1f    // ...the career's from here, the mastery's from here
#define PR_MASTERY_IN  0.2f
#define PR_BTN_AT      0.6f    // the way on from here
#define PR_POUR_AT     0.8f    // the climbs from here, the career's one after another...
#define PR_POUR_STEP   0.3f
#define PR_ARMS_STEP   0.16f   // ...then the mastery's, closer
#define PR_POUR_T      0.8f    // ...each this long
#define PR_CHIP_IN     0.25f   // its +N chip sliding out of the count over this, from this far back
#define PR_CHIP_SLIDE  18
#define PR_LAND_T      0.3f    // a climb landing: its count punched this much bigger, settling over this; a flash of white on its chip
#define PR_LAND_PUNCH  0.2f
#define PR_BAR_H       3       // the mastery's climb: a bar this thick, this far under its name
#define PR_BAR_DOWN    6
#define PR_NUM_K_C     0.4f    // a row's count: this much of its height (the career's, the mastery's)...
#define PR_NUM_K       0.32f
#define PR_NUM_UP      0.95f   // ...its top this much of that above the row's middle...
#define PR_NUM_GLOW    0.45f   // ...lit this strong while it climbs
#define PR_ICON_PUNCH  0.12f   // a mastery's icon punched this much bigger as its climb lands
#define PR_TEXT_IN_C   22      // a row's words this far after its icon (the career's, the mastery's)...
#define PR_TEXT_IN     16
#define PR_NAME_PX_C   11      // ...its name this big...
#define PR_NAME_PX     10
#define PR_NAME_DOWN   0.14f   // ...this much of its height below its middle, how far to go this far after it
#define PR_WORD_GAP    10
#define PR_CHIP_GAP    12      // its +N chip this far after its count, its text this big (the career's, the mastery's)
#define PR_CHIP_PX_C   15
#define PR_CHIP_PX     12
#define PR_BURST_T     0.9f    // a tier crossed: its sparks this long, this many, flying this far (of the icon's size)...
#define PR_SPARKS      14
#define PR_SPARK_FLY   1.4f
#define PR_NAMED_T     2.2f    // ...its rarity named beside it this long
#define PR_ACH_AFTER   0.3f    // the achievements: this after the last climb, one after another...
#define PR_ACH_STEP    0.45f
#define PR_ACH_IN      0.35f   // ...each sliding in over this, from this far left
#define PR_ACH_SLIDE   16
#define PR_CUE_JUMP    0.25f   // (its clock jumping more than this, ENTER's: the cues jumped over not played)
#define PR_BIG         100000  // a count this big shown short (4.6M)

typedef struct {
	qwl_rect_t r;                // its row
	const qwl_progress_fam_t *f;
	float pour_at;               // its climb (< 0: none, it added nothing)
	qbool career;                // the career's (its ring, bigger) or the mastery's
} pr_item_t;

typedef struct {   // a family where its climb is at
	double v;
	int    tier, goal, last;     // the tiers reached, the one it's heading for, the last one crossed (-1: none)
	float  pct, last_at;         // ...its way to it (0..1); when the last was crossed
	qbool  maxed, climbing;
} pr_at_t;

TRANSIENT static qwl_progress_t pr_model;   // (made each frame: the mock's, or the API's snapshot's)
TRANSIENT static qwl_achs_t     pr_achs;    // your families with the match counted...
TRANSIENT static qwl_matchrep_t pr_rep;     // ...its report (what it added)...
TRANSIENT static qwl_sachs_t    pr_sachs;   // ...the achievements it unlocked (snapshots: each copied only when newer)
TRANSIENT static float pr_heard = MATCH_CUE_NONE;   // its clock as last heard...
TRANSIENT static float pr_was, pr_t;                // ...this frame: from where, to where...
TRANSIENT static qbool pr_cues;                     // ...and whether its cues play (not a jump)

// The families in the order they're shown: the career's, then the arsenal's.
static const char *const pr_order[] = {
	"matches", "wins", "frags", "damage",
	"rl-kills", "lg-kills", "gl-kills", "ssg-kills", "sg-kills", "sng-kills", "ng-kills", "axe-kills",
};
#define PR_ORDER  ((int)(sizeof(pr_order) / sizeof(pr_order[0])))

// A sound at `at` on its clock, over any of its kind still ringing (the climbs
// land close together: on one channel each would cut the last short).
static void Pr_Cue(float at, qwl_snd_t s)
{
	if (pr_cues && pr_was < at && pr_t >= at) UI_SoundLayered(s);
}

// What the families count of your lines in the match's report, its maps'
// added together (none of yours: nothing).
static qwl_mr_player_t Pr_Mine(const qwl_matchrep_t *m, const char *username)
{
	qwl_mr_player_t sum;
	int i, k, w;
	memset(&sum, 0, sizeof(sum));
	for (i = 0; i < m->map_count; i++) for (k = 0; k < m->maps[i].player_count; k++) {
		const qwl_mr_player_t *p = &m->maps[i].players[k];
		if (strcmp(p->username, username)) continue;
		sum.frags += p->frags;
		sum.given += p->given;
		for (w = 0; w < QWL_WEAPONS; w++) sum.kills[w] += p->kills[w];
	}
	return sum;
}

// What the match added to family `id`, as the server counts it: a match
// played, a ladder series won (Quick Play's wins aren't counted), frags,
// damage given, a weapon's kills; a practice match nothing.
static int Pr_Gained(const char *id, const qwl_matchrep_t *m, const qwl_mr_player_t *mine, qbool won)
{
	int k;
	if (m->prac) return 0;
	if (!strcmp(id, "matches")) return 1;
	if (!strcmp(id, "wins")) return won && !m->quick_play;
	if (!strcmp(id, "frags")) return max(0, mine->frags);
	if (!strcmp(id, "damage")) return max(0, mine->given);
	for (k = 0; k < QWL_WEAPONS; k++) {   // "<weapon>-kills"
		size_t n = strlen(qwl_weapon_ids[k]);
		if (!strncmp(id, qwl_weapon_ids[k], n) && !strcmp(id + n, "-kills")) return max(0, mine->kills[k]);
	}
	return 0;
}

// Why a snapshot the progression is read from didn't come, into p ("" it did,
// or is still coming).
static void Pr_NoteFailure(qwl_progress_t *p, qwl_ladder_state_t state, const char *error)
{
	if (state == QWL_LADDER_FAILED && !p->error[0]) strlcpy(p->error, error, sizeof(p->error));
}

// The achievements the match unlocked, as many as are shown; its demos still
// being read, more to come.
static void Pr_Unlocked(const qwl_result_t *r, qwl_progress_t *p)
{
	int i;
	QWL_API_SessionAchievements(r->session, &pr_sachs);
	Pr_NoteFailure(p, pr_sachs.state, pr_sachs.error);
	p->achs_pending = pr_sachs.state == QWL_LADDER_READY ? pr_sachs.pending : !p->error[0];
	if (pr_sachs.state != QWL_LADDER_READY) return;
	for (i = 0; i < pr_sachs.count && p->n_achs < PROGRESS_ACHS; i++, p->n_achs++) {
		strlcpy(p->ach[p->n_achs].id, pr_sachs.items[i].id, sizeof(p->ach[0].id));
		strlcpy(p->ach[p->n_achs].name, pr_sachs.items[i].name, sizeof(p->ach[0].name));
		strlcpy(p->ach[p->n_achs].desc, pr_sachs.items[i].desc, sizeof(p->ach[0].desc));
		p->ach[p->n_achs].rarity = pr_sachs.items[i].rarity;
	}
}

// A real match's, once it's recorded (till then nothing, its achievements to
// come): your families with it counted, each from where it stood before it
// by what its report says it added; the achievements it unlocked. What didn't
// come is said (p->error), never left waiting.
static void Pr_Real(const qwl_result_t *r, qwl_progress_t *p)
{
	qwl_me_t me = QWL_API_Me();
	qwl_mr_player_t mine;
	qbool won = Result_SeriesWon(r);
	int i, j, k;
	memset(p, 0, sizeof(*p));
	p->achs_pending = true;
	if (me.state != QWL_ME_READY || r->report <= 0) return;
	QWL_API_AchievementsAfter(me.username, r->report, &pr_achs);
	QWL_API_MatchReport(r->report, &pr_rep);
	Pr_NoteFailure(p, pr_achs.state, pr_achs.error);
	Pr_NoteFailure(p, pr_rep.state, pr_rep.error);
	if (p->error[0]) p->achs_pending = false;
	if (pr_achs.state != QWL_LADDER_READY || pr_rep.state != QWL_LADDER_READY) return;
	mine = Pr_Mine(&pr_rep, me.username);
	for (j = 0; j < PR_ORDER; j++) {
		for (i = 0; i < pr_achs.fam_count && p->n_fams < QWL_FAM_MAX; i++) {
			qwl_progress_fam_t *f;
			if (strcmp(pr_achs.fams[i].id, pr_order[j]) || pr_achs.fams[i].tier_count <= 0) continue;
			f = &p->fam[p->n_fams++];
			strlcpy(f->id, pr_achs.fams[i].id, sizeof(f->id));
			strlcpy(f->name, pr_achs.fams[i].name, sizeof(f->name));
			f->gained = min(Pr_Gained(f->id, &pr_rep, &mine, won), pr_achs.fams[i].current);   // (never from below nothing)
			f->before = pr_achs.fams[i].current - f->gained;
			f->tier_count = min(pr_achs.fams[i].tier_count, QWL_FAM_TIERS);
			for (k = 0; k < f->tier_count; k++) {
				f->tiers[k].threshold = pr_achs.fams[i].tiers[k].threshold;
				f->tiers[k].rarity = pr_achs.fams[i].tiers[k].rarity;
			}
		}
	}
	Pr_Unlocked(r, p);
}

// When a climb passes v (the inverse of its ease).
static float Pr_PassAt(const pr_item_t *it, int v)
{
	float k = Clamp01((float)(v - it->f->before) / max(1, it->f->gained));
	return it->pour_at + (1 - cbrtf(1 - k)) * PR_POUR_T;
}

// A family at t: where its climb is (slowing into its end; none: there), the
// tiers it's reached, the last it crossed (each one's cue played as it goes).
static pr_at_t Pr_At(const pr_item_t *it, float t)
{
	const qwl_progress_fam_t *f = it->f;
	float k = it->pour_at < 0 ? 1 : EaseOutCubic(Clamp01((t - it->pour_at) / PR_POUR_T));
	int i, n = f->tier_count, prev, next;
	pr_at_t a;
	memset(&a, 0, sizeof(a));
	a.v = f->before + f->gained * (double)k;
	a.last = -1;
	for (i = 0; i < n; i++) if (a.v >= f->tiers[i].threshold) a.tier = i + 1;
	a.maxed = a.tier >= n;
	a.goal = min(a.tier, n - 1);
	prev = a.tier > 0 ? f->tiers[a.tier - 1].threshold : 0;
	next = f->tiers[a.goal].threshold;
	a.pct = a.maxed ? 1 : Clamp01((float)((a.v - prev) / max(1, next - prev)));
	a.climbing = it->pour_at >= 0 && t >= it->pour_at && t < it->pour_at + PR_POUR_T;
	for (i = 0; it->pour_at >= 0 && i < n; i++) {
		float at;
		if (f->tiers[i].threshold <= f->before || f->tiers[i].threshold > f->before + f->gained) continue;
		at = Pr_PassAt(it, f->tiers[i].threshold);
		Pr_Cue(at, QWL_SND_REVEAL_LAST);
		if (t >= at) { a.last = i; a.last_at = at; }
	}
	return a;
}

// A count, short once it's big.
static const char *Pr_Count(int n)
{
	return n >= PR_BIG ? FmtK(n) : FmtThousands(n);
}

// A section: its name over it, a hairline down its left, h tall.
static void Pr_Section(float x, float y, float h, const char *name)
{
	qwl_text_t ht = THead(18, COL_FG_2);
	ht.track = 0.04f;
	UI_TextBox(Rect(x, y - PR_HEAD, 400, 20), ht, HA_LEFT, VA_MIDDLE, name);
	UI_Fill(Rect(x, y, 1 / qwl_ui.s, h), COL_FG_FAINT);   // (a screen pixel at any scale)
}

// The climb round the career's icon: a ring, its track faint, its way to the
// next tier filled clockwise from the top in the rarity it's heading for, its
// head lit while it climbs. (Of discs, close enough to run together: the
// engine's lines are few a frame.)
static void Pr_Ring(float cx, float cy, float rad, float pct, color_t c, qbool climbing)
{
	int i, segs = (int)(2 * M_PI * rad / (PR_RING_W * PR_RING_STEP)) + 1, n = (int)(segs * pct + 0.5f);
	for (i = 0; i < segs; i++) {
		double a = -M_PI / 2 + 2 * M_PI * i / segs;
		UI_Circle(cx + rad * (float)cos(a), cy + rad * (float)sin(a), PR_RING_W / 2.0f, i < n ? c : COL_FG_FAINT);
	}
	if (climbing && n > 0) {
		double a = -M_PI / 2 + 2 * M_PI * pct;
		UI_BlendAdd();
		MatchFx_Light(cx + rad * (float)cos(a), cy + rad * (float)sin(a), 34, 34, "glow-white", c, 0.9f);
		UI_BlendNormal();
	}
}

// A tier crossed: sparks off the icon in its rarity, flying out and dying.
static void Pr_Sparks(float cx, float cy, float size, int rarity, float b, int seed)
{
	int i;
	color_t c = RarityColor(rarity, 255);
	if (b < 0 || b >= 1) return;
	UI_BlendAdd();
	MatchFx_Light(cx, cy, size * 2.6f, size * 2.6f, "glow-white", c, 0.8f * (1 - b));
	for (i = 0; i < PR_SPARKS; i++) {
		float ang = (float)(2 * M_PI * (i + 0.37f * ((i * 7 + seed) % 5)) / PR_SPARKS), reach = 0.6f + 0.4f * ((i * 3 + seed) % 4) / 3.0f;
		float d = size * (0.5f + PR_SPARK_FLY * reach * EaseOutCubic(b)), px = 4 + 3 * (1 - b);
		UI_PicTint(RCentered(Rect(cx + d * (float)cos(ang), cy + d * (float)sin(ang), 0, 0), px, px), "mote-diamond", c, 1 - b * b);
	}
	UI_BlendNormal();
}

typedef struct {   // a +N chip
	float x, cy, px;   // its left, its middle, its text's size
	int   n;           // what it says
	float in, land;    // its climb begun (0..1, eased in), its landing's flash (0..1, gone)
} pr_chip_t;

// Its +N on a chip, sliding out of the count as its climb starts, counting
// with it, a flash of white as it lands.
static void Pr_Chip(const pr_chip_t *c)
{
	qwl_text_t tt = THead(c->px, COL_WHITE);
	const char *s = va("+%s", Pr_Count(c->n));
	float w = UI_TextWidth(tt, s) + c->px, h = c->px * 1.6f, o;
	qwl_rect_t r;
	if (c->in <= 0) return;
	r = Rect(c->x - PR_CHIP_SLIDE * (1 - c->in), c->cy - h / 2, w, h);
	o = PushAlpha(Clamp01(c->in));   // (its slide overshoots: its alpha mustn't)
	UI_Fill(r, COL_ACCENT);
	if (c->land > 0) UI_Fill(r, QWL_RGB(0xffffff, (int)(110 * c->land)));
	UI_TextBox(r, tt, HA_CENTER, VA_MIDDLE, s);
	PopAlpha(o);
}

// The climb under a mastery's name: its track faint, filled in the rarity it's
// heading for, its head lit while it climbs.
static void Pr_Bar(qwl_rect_t b, float pct, color_t c, qbool climbing)
{
	UI_Fill(b, COL_WELL);
	UI_Fill(Rect(b.x, b.y, b.w * pct, b.h), c);
	if (!climbing || pct <= 0) return;
	UI_BlendAdd();
	MatchFx_Light(b.x + b.w * pct, b.y + b.h / 2, 30, 14, "glow-white", c, 0.9f);
	UI_BlendNormal();
}

// A family's row laid out at t: where its icon goes and how big, where its
// words start; its count's size (punched as its climb lands), its name's.
typedef struct {
	float cx, cy, size, tx;
	float npx, base_px, lpx;   // the count's size now and unpunched, the name's
	float land, punch;         // its climb landed (0..1, over PR_LAND_T), the punch left of it (1..0)
} pr_look_t;

static pr_look_t Pr_Look(const pr_item_t *it, float t)
{
	qwl_rect_t r = it->r;
	pr_look_t L;
	L.cy = r.y + r.h / 2;
	L.size = it->career ? r.h * PR_RING_K * 2 : r.h * PR_ICON_K;
	L.cx = r.x + L.size / 2;
	L.tx = r.x + L.size + (it->career ? PR_TEXT_IN_C : PR_TEXT_IN);
	L.land = it->pour_at < 0 ? 0 : Clamp01((t - it->pour_at - PR_POUR_T) / PR_LAND_T);
	L.punch = L.land > 0 && L.land < 1 ? 1 - EaseOutCubic(L.land) : 0;
	L.base_px = r.h * (it->career ? PR_NUM_K_C : PR_NUM_K);
	L.npx = L.base_px * (1 + PR_LAND_PUNCH * L.punch);
	L.lpx = it->career ? PR_NAME_PX_C : PR_NAME_PX;
	return L;
}

// Its icon: the career's in its ring (flashing full in a tier just crossed),
// the mastery's on its own (punched as it lands); sparks off it as it crosses.
static void Pr_Icon(const pr_item_t *it, const pr_at_t *a, const pr_look_t *L, float t, int seed)
{
	const qwl_progress_fam_t *f = it->f;
	char key[24];
	float s = it->career ? L->size / 2 * PR_RING_ICON : L->size * (1 + PR_ICON_PUNCH * L->punch);
	strlcpy(key, f->id, sizeof(key));
	if (strstr(key, "-kills")) *strstr(key, "-kills") = '\0';
	if (it->career) {
		Pr_Ring(L->cx, L->cy, L->size / 2, a->pct, RarityColor(f->tiers[a->goal].rarity, 255), a->climbing);
		if (a->last >= 0 && t - a->last_at < PR_BURST_T) {   // the tier crossed: the ring full in it, fading
			float o = PushAlpha(1 - (t - a->last_at) / PR_BURST_T);
			Pr_Ring(L->cx, L->cy, L->size / 2, 1, RarityColor(f->tiers[a->last].rarity, 255), false);
			PopAlpha(o);
		}
	}
	if (UI_PicExists(va("mastery/%s", key))) UI_Pic(RCentered(Rect(L->cx, L->cy, 0, 0), s, s), va("mastery/%s", key), 1.0f);
	if (a->last >= 0) Pr_Sparks(L->cx, L->cy, L->size, f->tiers[a->last].rarity, (t - a->last_at) / PR_BURST_T, seed);
}

// Its count big, lit in the rarity it's heading for while it climbs and as it
// lands; its +N chip after it.
static void Pr_Number(const pr_item_t *it, const pr_at_t *a, const pr_look_t *L, float t)
{
	qwl_text_t nt = THead(L->npx, COL_WHITE);
	const char *num = Pr_Count((int)(a->v + 0.5));
	float ny = L->cy - L->base_px * PR_NUM_UP, nw = UI_TextWidth(nt, num);
	pr_chip_t chip;
	if (a->climbing || L->punch > 0) {
		UI_BlendAdd();
		MatchFx_Light(L->tx + nw / 2, ny + UI_CapHeight(nt) / 2, nw + L->npx * 2, L->npx * 2.4f, "glow-white",
		              RarityColor(it->f->tiers[a->goal].rarity, 255), PR_NUM_GLOW * (a->climbing ? 1 : L->punch));
		UI_BlendNormal();
	}
	UI_TextAt(L->tx, ny - (L->npx - L->base_px) / 2, nt, num);   // (punched about its middle)
	if (it->pour_at < 0) return;
	chip.x = L->tx + nw + PR_CHIP_GAP;
	chip.cy = ny + UI_CapHeight(THead(L->base_px, COL_WHITE)) / 2;
	chip.px = it->career ? PR_CHIP_PX_C : PR_CHIP_PX;
	chip.n = (int)(a->v - it->f->before + 0.5);
	chip.in = EaseOutBack(Clamp01((t - it->pour_at) / PR_CHIP_IN));
	chip.land = L->land > 0 ? 1 - L->land : 0;
	Pr_Chip(&chip);
}

// Its name under the count, how far to its next tier beside it (the tier just
// reached named in its place a while); the mastery's climb a bar under them.
static void Pr_Name(const pr_item_t *it, const pr_at_t *a, const pr_look_t *L, float t)
{
	const qwl_progress_fam_t *f = it->f;
	color_t gc = RarityColor(f->tiers[a->goal].rarity, 255);
	qwl_text_t lt = TLabel(L->lpx, COL_FG_2), gt = TLabel(L->lpx, gc);
	float y = L->cy + it->r.h * PR_NAME_DOWN, nw;
	lt.track = gt.track = 0.08f;
	nw = UI_TextAt(L->tx, y, lt, UI_Upper(f->name)) + PR_WORD_GAP;
	if (a->last >= 0 && t - a->last_at < PR_NAMED_T) {
		qwl_text_t rt = THead(L->lpx + 2, RarityColor(f->tiers[a->last].rarity, 255));
		float o = PushAlpha(EaseOutCubic(Clamp01((t - a->last_at) / PR_CHIP_IN)));
		UI_TextAt(L->tx + nw, y - 1, rt, va("%s TIER!", RarityName(f->tiers[a->last].rarity)));
		PopAlpha(o);
	}
	else if (a->maxed) UI_TextAt(L->tx + nw, y, gt, "MASTERED");
	else UI_TextAt(L->tx + nw, y, gt, va("%s TO %s", Pr_Count(f->tiers[a->goal].threshold - (int)(a->v + 0.5)),
	                                     RarityName(f->tiers[a->goal].rarity)));
	if (!it->career) Pr_Bar(Rect(L->tx, y + L->lpx + PR_BAR_DOWN, it->r.x + it->r.w - L->tx, PR_BAR_H), a->pct, gc, a->climbing);
}

// A family: its icon, its count with its +N, its name and how far to go;
// its tick as its climb lands.
static void Pr_Item(const pr_item_t *it, float t, int seed)
{
	pr_at_t a;
	pr_look_t L;
	if (it->f->tier_count <= 0) return;
	a = Pr_At(it, t);
	L = Pr_Look(it, t);
	Pr_Icon(it, &a, &L, t, seed);
	Pr_Number(it, &a, &L, t);
	Pr_Name(it, &a, &L, t);
	if (it->pour_at >= 0) Pr_Cue(it->pour_at + PR_POUR_T, QWL_SND_TICK);
}

// An achievement, s seconds since it came: sliding in from the left in a flash
// of its rarity, sparks off its art; its art, its name, its rarity.
static void Pr_Ach(qwl_rect_t r, const qwl_progress_t *p, int i, float s)
{
	color_t c = RarityColor(p->ach[i].rarity, 255);
	float e = EaseOutCubic(Clamp01(s / PR_ACH_IN)), o, tx, cy = r.y + r.h / 2;
	qwl_rect_t art;
	qwl_text_t nt = THead(15, COL_WHITE), kt = TLabel(9, c), dt = TBody(11, COL_FG_2);
	if (s < 0) return;
	o = PushAlpha(e);
	r.x -= PR_ACH_SLIDE * (1 - e);
	art = Rect(r.x, cy - PR_ACH_ART / 2, PR_ACH_ART, PR_ACH_ART);
	tx = art.x + art.w + 12;
	if (UI_PicExists(va("ach/%s", p->ach[i].id))) UI_Pic(art, va("ach/%s", p->ach[i].id), 1.0f);
	else UI_PicTint(RCentered(art, art.w * 0.6f, art.h * 0.6f), "diamond", c, 1.0f);
	Pr_Sparks(art.x + art.w / 2, cy, PR_ACH_ART, p->ach[i].rarity, s / PR_BURST_T, i * 5);
	kt.track = 0.25f;
	UI_TextAt(tx, cy - 19, kt, va("%s ACHIEVEMENT", RarityName(p->ach[i].rarity)));
	UI_TextFit(tx, cy - 6, nt, r.x + r.w - tx - 8, UI_Upper(p->ach[i].name));
	UI_TextFit(tx, cy + 12, dt, r.x + r.w - tx - 8, p->ach[i].desc);
	PopAlpha(o);
}

// The achievements under the sections, side by side: each sliding in after
// the last from `at`; none, a line saying why (the demos still being read,
// what it's read from not come).
static void Pr_Achs(const qwl_progress_t *p, qwl_rect_t b, float t, float at)
{
	int i, n = p->n_achs;
	float w = (b.w - 2 * PR_PAD) / max(1, min(n, PROGRESS_ACHS)), o = PushAlpha(ArriveIn(t, PR_CAREER_IN, PR_IN_T));
	qwl_text_t st = TLabel(10, COL_FG_DIM);
	Pr_Section(b.x, b.y, b.h, "ACHIEVEMENTS");
	if (!n) {
		st.track = 0.25f;
		UI_TextBox(Rect(b.x + PR_PAD, b.y, b.w, b.h), st, HA_LEFT, VA_MIDDLE,
		           p->error[0] ? UI_Upper(p->error) : p->achs_pending ? "READING THE DEMO" : "NONE THIS MATCH");
	}
	PopAlpha(o);
	for (i = 0; i < n; i++) {
		float ai = at + i * PR_ACH_STEP;
		Pr_Cue(ai, QWL_SND_REVEAL);
		Pr_Ach(Rect(b.x + PR_PAD + i * w, b.y, w, b.h), p, i, t - ai);
	}
}

// Its clock heard this frame (its cues jumped over not played: ENTER's), its
// sounds loaded before its run of them (each loading as it first played
// would stall it).
static void Pr_Hear(float t)
{
	pr_was = MatchFx_Heard(pr_heard, t);
	pr_t = t;
	pr_cues = t - pr_was < PR_CUE_JUMP;
	pr_heard = t;
	if (t >= PR_POUR_AT) return;
	UI_SoundPreload(QWL_SND_RISE);
	UI_SoundPreload(QWL_SND_TICK);
	UI_SoundPreload(QWL_SND_REVEAL_LAST);
	UI_SoundPreload(QWL_SND_REVEAL);
}

// How to go on: searching again, the play of the game come in late (once
// it's in), the match's report (dimmed till the server's recorded it), ESC
// to the menu.
static void Pr_Foot(const qwl_result_t *r, float t)
{
	match_button_t b[MATCH_BUTTONS] = { { HIT_AFTER_REQUEUE, BTN_MUTED, "REQUEUE" }, { HIT_AFTER_POTG, BTN_MUTED, NULL },
	                                    { HIT_AFTER_REPORT, BTN_PRIMARY, "MATCH REPORT" } };
	qwl_text_t ht = TLabel(11, COL_FG_DIM);
	float o = PushAlpha(ArriveIn(t, PR_BTN_AT, PR_IN_T));
	if (After_PotgLate()) b[1].label = "PLAY OF THE GAME";
	b[2].off = r->report <= 0;   // (there, dimmed, till the server's recorded it)
	ht.track = 0.3f;
	UI_TextBox(Rect(PR_MARGIN, CH - PR_ESC_UP, CW - 2 * PR_MARGIN, 16), ht, HA_RIGHT, VA_MIDDLE, "ESC  -  MENU");
	PopAlpha(o);
	MatchFx_FootButtons(b, MATCH_BUTTONS, ArriveIn(t, PR_BTN_AT, PR_IN_T));
}

// Under the header: CAREER, one column, MASTERY beside it two across, each a
// hairline down its left and a last one closing the right; the achievements
// under both. Rows as tall as the height leaves room for.
void Progress_Draw(const qwl_result_t *r, float t)
{
	qwl_progress_t *p = &pr_model;
	pr_item_t it;
	float w = min((float)PR_W, CW - 2 * PR_MARGIN), x = (CW - w) / 2, mx = x + w * PR_CAREER_K, mw = x + w - mx, rh, h, y;
	float pour = PR_POUR_AT, last = PR_POUR_AT, ec = ArriveIn(t, PR_CAREER_IN, PR_IN_T), em = ArriveIn(t, PR_MASTERY_IN, PR_IN_T), o;
	int i, nc = 0, na = 0, ic = 0, ia = 0, rows;
	Pr_Hear(t);
	if (r->real) Pr_Real(r, p);
	else MatchMock_Progress(p, Result_SeriesWon(r));
	for (i = 0; i < p->n_fams; i++) {
		if (strstr(p->fam[i].id, "-kills")) na++;
		else nc++;
	}
	rows = max(1, max(nc, (na + 1) / 2));
	y = PR_TOP + PR_HEAD;
	rh = bound((float)PR_ROW_MIN, (CH - PR_FOOT - y - PR_ACH_GAP - PR_HEAD - PR_ACH_H) / rows, (float)PR_ROW_MAX);
	h = rows * rh;
	Victory_Word(r, 1);   // (the summary's, where it was: going over, it stays; its series goes with the summary)
	o = PushAlpha(ec);
	Pr_Section(x, y + PR_RISE * (1 - ec), h, "CAREER");
	PopAlpha(o);
	o = PushAlpha(em);
	Pr_Section(mx, y + PR_RISE * (1 - em), h, "MASTERY");
	UI_Fill(Rect(x + w, y + PR_RISE * (1 - em), 1 / qwl_ui.s, h), COL_FG_FAINT);
	PopAlpha(o);
	Pr_Cue(PR_POUR_AT, QWL_SND_RISE);
	for (i = 0; i < p->n_fams; i++) {   // the career's climbs one after another, then the mastery's, closer
		qbool arms = strstr(p->fam[i].id, "-kills") != NULL;
		it.f = &p->fam[i];
		it.career = !arms;
		if (arms) {
			it.r = Rect(mx + PR_PAD + (ia % 2) * (mw - PR_PAD) / 2, y + PR_RISE * (1 - em) + (ia / 2) * rh, (mw - 2 * PR_PAD) / 2, rh);
			ia++;
		}
		else it.r = Rect(x + PR_PAD, y + PR_RISE * (1 - ec) + ic++ * rh, mx - x - 2 * PR_PAD, rh);
		it.pour_at = p->fam[i].gained > 0 ? pour : -1;
		if (it.pour_at >= 0) {
			last = pour + PR_POUR_T;
			pour += arms ? PR_ARMS_STEP : PR_POUR_STEP;
		}
		o = PushAlpha(arms ? em : ec);
		Pr_Item(&it, t, i);
		PopAlpha(o);
	}
	Pr_Achs(p, Rect(x, y + h + PR_ACH_GAP + PR_HEAD, w, PR_ACH_H), t, last + PR_ACH_AFTER);
	Pr_Foot(r, t);
}

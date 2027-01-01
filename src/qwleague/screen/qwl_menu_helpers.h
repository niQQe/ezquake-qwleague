/*
QWLeague screen internals: the shared helpers' part of qwl_menu.h (motion,
words and figures, tiers, a match's sides and maps, fetches and empty
panels, the side panel, the rest: qwl_anim.c, qwl_fmt.c, qwl_tier.c,
qwl_mapshot.c, qwl_fetch.c, qwl_side.c, qwl_menu_common.c). Included by
qwl_menu.h where it stands: include that, not this.
*/
#ifndef QWL_MENU_HELPERS_H
#define QWL_MENU_HELPERS_H

#ifndef QWL_MENU_H
#error "qwl_menu_helpers.h is a part of qwl_menu.h: include that"
#endif

// ---- motion (qwl_anim.c)
// The page clock. qwl_page_t0: when the page up arrived (UI_Now), its
// entrance running from it; set by the screen as one arrives (a splash
// going too), and by a page arriving again in place. PageTime: seconds
// since (qwl_page_time and the screenshot pass freeze it); PageClock: since
// its parts start arriving, PG_IN_AT after.
extern double qwl_page_t0;
float PageTime(void);
float PageClock(void);
float Clamp01(float v);   // v into 0..1; NaN (a cvar's "nan") 0
float EaseInCubic(float t);
float EaseOutQuint(float t);
float EaseOutCubic(float t);
float EaseInOutCubic(float t);
float EaseOutBack(float u);   // past its end and back: an overshoot that settles
color_t HexMix(unsigned a, unsigned b, float k);   // hex a toward hex b by k, opaque
color_t ColorMix(color_t a, color_t b, float k);   // ...colour a toward colour b
float Hash01(int n);          // a cheap stable hash of n, 0..1
float Stagger(float t, int i, float step, float dur);   // the i-th part's entrance on clock t, 0..1 eased
float ViewClock(double t0);   // seconds since a view opened at t0 (UI_Now), never more than the page's own
float HeaderIn(int i, float step, float dur);   // ...the page's frame's, on the page's clock
// An element arriving `at` into clock t, over dur as timed (not QWL_ENTER_PACE's): 0..1, cubic out.
float ArriveIn(float t, float at, float dur);
float PushAlpha(float a);     // what's drawn till PopAlpha a times as opaque...
void  PopAlpha(float old);
void  Draw_Embers(qwl_rect_t r, int n, float a);   // n embers rising through r from its foot, a of them (HOME, the tournament stage)
#define QWL_RUNE_ASPECT (99.0f / 128.0f)   // the Runes' art ("rune", the web's /rune.png): its width over its height

// ---- words and figures (qwl_fmt.c). The text ones return a ring buffer (theirs,
// or va's): for immediate use, never kept; main thread.
const char *FmtDelta(int d);           // "+12", "-4", "0"
const char *FmtClock(double secs);     // "4:07"
const char *FmtThousands(int n);       // "1,234,567"
const char *FmtK(int n);               // "12.3k", "1.2M"
const char *FmtBytes(int64_t n);       // "840 KB", "12.4 MB", "3.1 GB"; "?" below 0
const char *FmtDate(double when, const char *fmt);   // strftime in your own time, caps; "" when it can't be
const char *FmtAgo(double when);       // "3 DAYS AGO"; older, its date
// A series' length as the pages say it: "BEST OF 3", "GAME OF 2" (fixed: every
// map played), "" for a single map (bestof 1 or less).
const char *FmtSeriesLen(int bestof, qbool fixed);
// How far through a mode's placement: "2 of 5 placement games played" (games
// kept to `of`); `of` not known (0 or less), "Placement games under way".
const char *FmtPlacement(int games, int of);
// localtime, guarded: *out the time t in your own zone; false (and *out
// zeroed) when it can't be said.
qbool LocalTm(time_t t, struct tm *out);
// ...the same for a time from outside (a JSON number): one that isn't finite,
// is before 1970 or past the year 9999 can't be said either.
qbool LocalTmAt(double when, struct tm *out);
// Its calendar day in your own time, as a number (20261107): rows grouped by
// day compare these (0: not known).
int   DayKey(double when);
float KdRatio(int frags, int deaths);  // frags over deaths (none: the frags)
const char *QwPlain(const char *raw);  // QW text (colour brackets, the red charset) as plain ASCII
// QW text (a clan's tag) in our font as the web's QuakeText draws it: plain,
// the characters that were coloured (the red half, the gold brackets and
// numbers) in gold; from (x, y) in t, at most max_w across; its width. Its
// width alone, nothing drawn. Main thread.
float Draw_QwText(float x, float y, qwl_text_t t, float max_w, const char *raw);
float QwTextWidth(qwl_text_t t, const char *raw);

// Emoji in text (qwl_emoji.c): the comments' set (qwl_emoji), each a picture.
// The emoji s starts with (its glyph, U+FE0F after it or not; or its :code:):
// its index in qwl_emoji, its bytes in *len; -1 none (*len 0). Any thread.
int   Emoji_At(const char *s, int *len);
// Emoji i's picture's name (out of range: ""); va's ring: for immediate use.
// Main thread.
const char *Emoji_Pic(int i);
// A paragraph of UTF-8 as UI_Paragraph draws one, each emoji a picture a line
// high: cap line at y, in k's text, max_w wide, a line every line_h, the first
// `first` in (after a name); '\n' breaks a line. Drawn from (x, y): its
// height. Only measured: the same height, what drawing at any x would take.
// Main thread.
typedef struct { qwl_text_t t; float max_w, line_h, first; } qwl_emtext_t;   // first: the first line starts this far in
float Emoji_Paragraph(float x, float y, const qwl_emtext_t *k, const char *s);
float Emoji_ParagraphHeight(const qwl_emtext_t *k, const char *s);
// Text to post: each :code: of a Unicode one made its glyph (the website's
// way), a face's :code: kept whole, into out (cut before what doesn't fit
// whole; n 0: nothing written). Any thread.
void  Emoji_Glyphs(const char *in, char *out, size_t n);
const char *CountryName(const char *cc);
// The continents a ladder (and a tournament, a feed) is kept on, as the API
// names them; brief ("EU") and in full ("EUROPE"). A page's "all" is its own.
#define QWL_CONTINENTS 4
typedef struct { const char *id, *brief, *name; } qwl_continent_t;
extern const qwl_continent_t qwl_continents[QWL_CONTINENTS];

// ---- tiers, placings, rarities (qwl_tier.c)
// colours as hex: RGBA_TO_COLOR is not a constant expression under gnu89.
typedef struct { int min; const char *name, *label; unsigned hex; } qwl_tier_def_t;
extern const qwl_tier_def_t tiers[];   // highest first: ETERNAL (backend-assigned) down to BRONZE
int  TierFor(int elo);                 // the signed-in player's tier (qwl_tier_preview may show another)
int  TierByElo(int elo);               // ...anyone's, by points alone
void Draw_TierBadge(qwl_rect_t r, int ti, qbool aura);   // the medallion; aura: Diamond and up, alive round it
color_t RankColor(int rank, color_t rest);   // 1st gold, 2nd silver, 3rd bronze, the rest `rest`
// A record, W-L: the wins green, the losses red, a dim dash between, px big,
// right-aligned to `right`, its middle at cy (the ladder's, a placement
// plate's). Returns its width. Main thread.
float Draw_Record(float right, float cy, float px, int wins, int losses);
void  Draw_RecordMid(float cx, float cy, float px, int wins, int losses);   // ...centred on cx
// Last results, oldest first ('W', 'L'; anything else, or past its end: an
// empty one), as QWL_FORM_LEN tinted chips `sz` big from x on cy; how wide.
#define QWL_FORM_LEN 5
void  Draw_Form(float x, float cy, float sz, const char *form);
float FormWidth(float sz);
color_t RarityColor(int rarity, int a);   // (0 common .. 4 mythic)
const char *RarityName(int rarity);   // "COMMON" .. "MYTHIC"
const char *RarityTint(int rarity);   // its light from below a tile (a nine-slice)
// A game's type (qwl_gtype_t), as the site labels and colours it: Quick Play
// in rare blue, the solo and team ladders in epic purple, tournaments in gold.
const char *GameTypeName(qwl_gtype_t t);   // "SOLO", "TEAM", "QUICK PLAY", "TOURNAMENT", "PRACTICE", "CUSTOM"
color_t     GameTypeColor(qwl_gtype_t t, int a);

// ---- a match's sides, its score, its maps (qwl_mapshot.c)
// QW's shirt / pants colours (0-16): a scoreboard's box, the hue lifted for
// accents, a side's light (16 lifted to a lit grey).
color_t QwBright(int c, int a);
color_t QwSwatch(int c, int a);
color_t QwLight(int c, int a);
qbool   SideKits(int top1, int top2);          // both sides have a kit, and they differ: wear them
// A game's side's kit (team 1 or 2): its clan's top colour when it's a game
// between clans (`clans`) whose tops (top1, top2) differ, else -1 (red /
// blue); and its light (text, dots, bars) and swatch (a scoreboard's frag
// box) so, 0 for no side.
int     SideKitOf(qbool clans, int top1, int top2, int team);
color_t SideLightOf(qbool clans, int top1, int top2, int team, int a);
color_t SideSwatchOf(qbool clans, int top1, int top2, int team, int a);
// A score, a : b, its caps centred on r's middle line: centred on r.x (r.w 0)
// with each figure `gap` off it, or (r.w > 0) each `gap` in from r's ends,
// the separator in the middle; each figure in its own colour (SeriesLead:
// white leading or level, else dimmer; or each side's).
typedef struct {
	qwl_text_t fig, sep;   // the figures' type (their colours: ca, cb) and the separator's
	const char *mark;      // the separator: ":" or "-"
	float gap;             // see above
	float sep_dy;          // the separator this much lower than centred (-: higher)
} qwl_score_look_t;
color_t SeriesLead(int mine, int theirs);
void    Draw_SeriesScore(qwl_rect_t r, int a, int b, color_t ca, color_t cb, const qwl_score_look_t *L);
// A side's kit as a scoreboard's box shows it (the web's chip, the in-game
// box): its clan's shirt over its pants when the clan has both (`clans`:
// clan[0] and clan[1]; NULL: not clans), else the side's swatch alone
// (SideSwatchOf: top == bottom); team 1 or 2, else no side's.
void    SideTones(const qwl_feed_clan_t *clans, int team, color_t *top, color_t *bottom);
// A clan's tag on its kit (SideTones) in `tile`, the tag in white over it.
void    Draw_ClanTag(qwl_rect_t tile, const qwl_feed_clan_t *clans, int team);
// A tournament game's event bar (the web's MatchCard / ActiveGameCard), in
// `bar` across the top of its row: lit gold from its left, a rule under it;
// the trophy on a gold badge, the event's name (`event`, NULL or "":
// "TOURNAMENT") big, its division and stage after it in gold (`stage` "":
// none; the final's in a filled gold pill); the two clans face to face at its
// right, named in white beside their tags on their kits (`clans`: clan[0] and
// clan[1]; NULL: none, a solo event's, or a row that names them itself).
// Main thread.
#define EVENT_BAR_H WP(48)
void    Draw_EventBar(qwl_rect_t bar, const char *event, const char *stage, qbool final, const qwl_feed_clan_t *clans);
// The map shot: a map's screenshot with its scoreboard on it, as the web
// draws it (RECENT GAMES, ACTIVE GAMES, the MATCH REPORT).
#define SHOT_ASPECT (16.0f / 9.0f)
#define SHOT_TOP    WP(36)   // its name along the top, the board under it
// A player on the board (`who` raw: the board reads QW names plain; team 0..2).
typedef struct { const char *who, *username; int frags, team; } qwl_shotline_t;
typedef struct {
	const qwl_shotline_t *lines; int n;   // its players, in any order
	int frags[2], winner;                 // the sides' frags; who won it (0: no one yet)
	qbool sides;                          // a team game: the sides' totals over the players
	const char *side_name[2];             // ...their names (NULL: none)
	color_t swatch[3], pants[3], light[3];   // each side's kit, its two tones (SideTones), its light (SideLightOf); 0: none
	int (*hit)(const char *username);     // a name's region (its profile), -1: none
} qwl_shotboard_t;
// A board from a game: its lines (the caller's, n of them), the sides' frags,
// who won, a team game or not, the names' regions; then its sides — their
// names (NULL: none) and their clans' kits (clans: clan[0], clan[1]; NULL:
// not clans, red / blue).
void  ShotBoard_Init(qwl_shotboard_t *b, const qwl_shotline_t *lines, int n, int f1, int f2, int winner, qbool sides,
                     int (*hit)(const char *username));
void  ShotBoard_Sides(qwl_shotboard_t *b, const char *name1, const char *name2, const qwl_feed_clan_t *clans);
const char *MapShot(const char *map);                                   // its screenshot's art, or the blank one
const char *ClipThumb(const char *map, qbool flat);                     // a clip's map art: its top corners rounded (a card's), or flat
float Draw_ShadowText(float x, float y, qwl_text_t t, float room, const char *s);   // on art: a dark copy a pixel under; its width
void  Draw_FragBox(qwl_rect_t b, int frags, color_t top, color_t bottom);  // a side's kit (SideTones), the frags on it
// The screenshot darkened for a board; `name` along its top (NULL: none).
void  Draw_MapShot(qwl_rect_t c, const char *map, const char *name);
float ShotBoardH(const qwl_shotboard_t *b);                             // the board's height
// On a map shot: its winner's dot, the board under the name — from the left, or centred.
void  Draw_ShotBoard(qwl_rect_t c, const qwl_shotboard_t *b, qbool centred);
// A series' maps in a row, SHOT_REEL_SHOWN at a time: the rest slid in by the
// arrows at its ends (the match room's column shows as many, round the live
// map). Its state is the caller's, one per row (TRANSIENT: drawing rebuilds
// it).
#define SHOT_REEL_SHOWN 5
typedef struct {
	int   id;      // the series it's on (another: its window set afresh)
	int   n;       // its maps (ShotReel_Step's)
	int   first;   // the first map in the window
	float pos;     // where it's slid to, easing to first (in maps)
} qwl_reel_t;
// Once a frame, the reel on series `id` of n maps: a new series' window round
// `focus` (the map to keep in view; -1: from the first), kept in range as n
// changes; its slide eased by the frame's dt. Returns how many it shows at
// once (n, SHOT_REEL_SHOWN at most). Main thread.
int   ShotReel_Step(qwl_reel_t *rl, int id, int n, int focus, float dt);
float ShotReel_At(const qwl_reel_t *rl, int k);              // map k's place in the window, in maps (0: its first slot; slid)
int   ShotReel_Shown(const qwl_reel_t *rl);                   // how many it shows at once (ShotReel_Step's answer)
qbool ShotReel_Seen(const qwl_reel_t *rl, int k);             // whether map k shows, even partly
// The arrows over the ends of a row's window `r`: each, while there are maps
// that way, with how many (prev_id / next_id its region). Drawn after the
// maps: they're over them.
void  Draw_ShotReelArrows(qwl_rect_t r, const qwl_reel_t *rl, int prev_id, int next_id);
void  ShotReel_Move(qwl_reel_t *rl, int dir);   // an arrow pressed (-1 back, +1 on): one map along, in range, with its tick
void  ShotReel_Show(qwl_reel_t *rl, int k);     // the window moved just enough that map k shows (out of range: not moved)

// ---- a fetch not in yet; a page with nothing to show (qwl_fetch.c)
// A fetch that isn't READY, in place of what it would show, centred in r. On
// its way (once it's taken a moment: a quick answer never flashes it): the
// spinner and LOADING <what>, and that the server's slow once it is. Failed:
// what couldn't load and why (or that the server can't be reached), and TRY
// AGAIN (Fetch_RetryId). A tall box gets the full panel, a short one a line.
// `what` in caps ("MATCHES"); READY draws nothing.
void  Draw_Fetch(qwl_rect_t r, qwl_ladder_state_t state, const char *what, const char *error);
#define FETCH_PANEL_H WP(340)   // the box a page gives Draw_Fetch where its whole content would be
int   Fetch_RetryId(void);   // a TRY AGAIN's own id this frame (each lights alone under the pointer)
void  Fetch_Retry(void);     // TRY AGAIN pressed: what failed is asked for now, the spinner up meanwhile
#define QWL_ENTER_SLIDE 23    // ENTERING ... sliding in from this far left...
#define QWL_ENTER_PX    30    // ...its words this big (THead), tracked QWL_ENTER_TRACK (em) (the splash's SIGNING IN too)
#define QWL_ENTER_TRACK 0.06f
#define QWL_SPIN_R      17    // the spinner's radius (the queue's, ENTERING ...'s, the splash's)
void  Draw_Spinner(float cx, float cy, float r);   // the queue's spinner, r its radius
void  Draw_SpinnerTint(float cx, float cy, float r, color_t tint);   // ...in another colour
// ENTERING ..., the spinner beside it, centred in band (cut to it), dx off its middle
void  Draw_Entering(qwl_rect_t band, const char *what, float dx);
// A page with nothing to show (fetched, empty), in place of what it would:
// a panel, what's missing big (title, caps), a line on why, and the button
// (id, its label) to the way out of it (label NULL: none).
void  Draw_EmptyPanel(qwl_rect_t r, const char *title, const char *line, int button, const char *label);
#define EMPTY_PANEL_H WP(260)   // its height...
#define EMPTY_NOTE_H  WP(180)   // ...with no button

// ---- the side panel (qwl_side.c), Overwatch's: in from the right edge over
// everything, the window's full height, the rest dimmed behind it; its head
// (a kicker over a title, a line under it, its close) and what it holds
// follow it in. k: how far in (0..1, linear: eased here); its content's
// entrance runs from t0. Returns the body, under the head.
#define SIDE_W          WP(500)
#define SIDE_OPEN_S     0.34f   // its slide in: eased in and out, unhurried
#define SIDE_SHUT_S     0.24f   // ...and out, a little quicker
typedef struct { const char *kicker, *title, *sub; int scrim, panel, close; } qwl_side_t;
qwl_rect_t Draw_SidePanel(float k, double t0, const qwl_side_t *S);
float      SideClock(double t0);                      // the content's clock (Stagger it)
// A cross to close or dismiss with, k how present (the overall alpha aside); lit under the pointer.
void       Draw_Cross(qwl_rect_t x, int id, float k);
// The dialog (qwl_side.c): every modal the client has, over the page — the
// page shaded (a click on the shade: `shade`'s, HIT_MODAL to take none), a
// card on the screen's middle rising a little as it comes (k: how far in, the
// caller's ease), the side panel's head (`kicker` in `tone` over `title`, a
// line under them; no title: no head, the card the caller's from its top) and
// its cross (`close`, 0 none), its buttons along its foot from the right (the
// first the rightmost; the primary one lit). Between head and foot the caller
// draws its content, `w` wide (the card, padding and all) and `h` tall (the
// content alone): Dialog_Begin returns where, Dialog_End closes it. The keys
// (ESC ...) stay the caller's. Not the matchmaking flow's bands.
#define DIALOG_PAD    WP(30)   // its content in from the card's edges (a card sized to its content: twice this wider)...
#define DIALOG_RADIUS WP(14)   // ...its corners (art across its top: cut to them)
typedef struct { int id; const char *label; qwl_button_t kind; } qwl_dialog_btn_t;
typedef struct {
	float w, h;                   // the card's width; its content's height
	const char *kicker, *title;   // its head (title NULL: none)
	color_t tone;                 // the kicker's colour, the card's light (COL_ACCENT; COL_LOSS: something's gone wrong)
	int shade, close;             // a click on the shade's id; the cross's (0: none)
	const qwl_dialog_btn_t *btn;  // its buttons (NULL, 0: none)
	int n_btn;
} qwl_dialog_t;
qwl_rect_t Dialog_Begin(const qwl_dialog_t *d, float k);
void       Dialog_End(void);
qwl_rect_t Dialog_Card(void);                       // the card Dialog_Begin drew (a head of the caller's own: its art)
float      Dialog_Chrome(const qwl_dialog_t *d);    // the card's height but its content's (a dialog sized to the screen)
// ...what its two users (notifications, friends) share: a panel's state —
// open, how far in (k), its content's entrance clock, its list's scroll.
typedef struct { qbool open; float k; double t0; qwl_scroll_t scroll; } qwl_sidepanel_t;
void  Side_Open(qwl_sidepanel_t *s);   // open: its content in from now, at the top (the caller shuts the other one)
// Once a frame: its slide stepped (SIDE_OPEN_S in, SIDE_SHUT_S out); while any
// of it shows, `panel` drawn, fading in over the first half. False: shut.
qbool Side_Draw(qwl_sidepanel_t *s, float dt, void (*panel)(float dt));
// A key while it's open: not its (SIDE_KEY_PASS: a click, the console), its
// list scrolled (SIDE_KEY_USED: the wheel, the arrows), or the panel's own to
// handle (SIDE_KEY_OTHER: ESC...).
enum { SIDE_KEY_PASS, SIDE_KEY_USED, SIDE_KEY_OTHER };
int   Side_Key(qwl_sidepanel_t *s, int key);
void  Side_Shade(const qwl_sidepanel_t *s, qwl_rect_t list);   // more of its list below: its foot fades out
// Its list rebuilt only when what it's made from changed: the API snapshot's
// gen, the examples' (mock: whether they're in). seen: the last two seen ({ -1, -1 } at first).
qbool Side_Changed(int seen[2], int gen, qbool mock, int mock_gen);
void  Side_MockDrop(void *items, int *n, size_t size, int i, int *gen);   // example i out of its list (n of size each), gen bumped

// ---- the rest (qwl_menu_common.c)
extern const qwl_mode_t qwl_modes[QWL_MODES];   // the modes: ids as the server's, labels, team sizes
const char *ClipModeLabel(const char *id);      // a mode's label by its id, in caps (an unknown id as it is)
float PageMargin(void);             // a page's content this far in from the screen's sides
float PageContentW(float most);     // ...its width between them, `most` at most
// Players' looks as the screen has met them (ladder rows, rosters, reports):
// a profile opens dressed in these while its own data is on the way, never
// in the defaults first.
typedef struct { char name[40], avatar[32], cover[32], frame[32]; } qwl_seed_t;
void  Seed_Player(const char *name, const char *avatar, const char *cover, const char *frame);   // NULL: keep what's known
const qwl_seed_t *Seed_At(const char *name);   // what's known of them, NULL: nothing
void  Prefetch_Player(const char *who);   // a name under the pointer: their profile and its art, ahead
// Names to press (a player's: their profile), numbered afresh each frame: the
// page resets its table as it starts drawing; each name drawn takes the next
// region id (from id0; -1: none — no name, or the table full, said once);
// a click or a hover gives the name back. A row lit while the pointer's on any
// of its names marks where they start and end (Names_Mark before and after)
// and asks Names_Under(from, to) — last frame's numbering, which holds.
#define QWL_NAME_LEN 40
typedef struct {
	const char *what;                 // its QWL_TableFull name: "pressable names (AC_NAMES)"
	int id0, cap;                     // its first region id; how many it holds
	char (*names)[QWL_NAME_LEN];      // ...the page's table of them, cap long
	int n;                            // taken this frame
} qwl_names_t;
void        Names_Reset(qwl_names_t *T);
int         Names_Hit(qwl_names_t *T, const char *username);
const char *Names_Get(const qwl_names_t *T, int id);   // the name region id stands for; NULL: not one of these
int         Names_Mark(const qwl_names_t *T);
qbool       Names_Under(const qwl_names_t *T, int from, int to);
const qwl_me_t *Me_Now(void);   // the signed-in player, as of this frame (one copy of QWL_API_Me a frame)
// The warrior: PLAY's hero, his look picked in PROFILE > CUSTOMIZATION. Live
// in 3D, rigged (his .rig, a helmet a part of it on the head bone) and alive —
// breathing, now and then looking round, his eyes on the pointer (`look`,
// the caller's) — foot at (cx, foot), about h tall, turned yaw degrees from
// facing you, in `light`, wearing the parts `wear` (comma separated), standing
// on a polished floor (his reflection under him). False when he can't be
// drawn (yet).
#define QWL_HERO_MODEL "progs/characters/warrior.md3"
qbool Draw_Hero(float cx, float foot, float h, float yaw, color_t light, qwl_gaze_t *look, unsigned seed, const char *wear,
                float dt, float alpha);
// The light he stands in: a pool round him, a brighter one at his feet.
void  Draw_HeroGlow(float cx, float foot, float h, color_t c, float alpha);
// His wardrobe (qwl_menu_common.c): his slots, as a character sheet lists
// them; every part (its slot; the <slot>-<item> it's worn by, NULL:
// STANDARD; its picture's model; its name; soon: a placeholder still to be
// made, listed locked, never worn), a slot's placeholders after its parts;
// and what you wear, picked in CUSTOMIZATION, kept in memory. Main thread.
enum { HERO_HELMET, HERO_SHOULDERS, HERO_CLOAK, HERO_ARMOR, HERO_BRACERS, HERO_GLOVES, HERO_BELT, HERO_PANTS, HERO_BOOTS, HERO_TRINKET,
       HERO_SLOTS };
typedef struct { int slot; const char *part, *preview, *label; qbool soon; } qwl_hero_part_t;
#define HERO_PARTS 36
extern const qwl_hero_part_t hero_parts[HERO_PARTS];
int   Hero_Shown(int slot, int tried);  // the part slot is worn with: `tried` (a part; -1 none) if it's this slot's, else yours
void  Hero_Equip(int slot, int nth);    // you wear slot's nth part
// What he wears, `tried` on (-1 none): each slot's part (STANDARD: none),
// comma separated, in a static buffer till the next call. Main thread.
const char *Hero_WearList(int tried);
void  Hero_Persist(qwl_persist_t *p);   // what you wear, across a live reload (the screen's)
float Draw_Flag(float x, float cy, const char *cc);   // a small flag (or the code, no art); its width
// ...one h tall (8:5; no art: the code on a chip), its left at x, centred on cy; its width (NULL / "": none, 0)
float Draw_FlagSized(float x, float cy, float h, const char *cc);
float FlagWidth(float h, const char *cc);                           // ...its width, as drawn
// A tournament's own light: a hue picked from its slug (ember, frost, venom,
// royal, gold, crimson), alpha a. Its name as a lockup (TOURNAMENTS' banner
// and event): the first words tracked small, the last two `big`, stamped in
// t seconds into its entrance (a flash as they land), a trailing number huge
// and faint behind; at (x, y) in w (centred, or from the left); its bottom.
// top: the first words' colour (0: grey).
color_t TourHue(const char *slug, int a);
// ...the name split: the first words, the last two ("QWLEAGUE" / "SEASON 2"), a trailing number ("" none)
void  TourLockup(const char *name, char *l1, char *l2, char *num, size_t n);
typedef struct { float x, y, w, big, t; qbool center; const char *name, *slug; color_t top; } qwl_lockup_t;
float Draw_TourLockup(const qwl_lockup_t *L);
// A kickoff being picked (a challenge's): quarter hours, the first offered an
// hour out, none past a month. The picker draws the day over the time, each
// a stepper whose ids run from `base` (the day back, on; the time back, on),
// at r's top across its width; its height. A click on one of them, or an
// arrow key (left / right the time, up / down the day), gives the kickoff it
// makes (anything else: `at` as it is). Main thread (FmtDate's ring).
#define KICKOFF_PICKER_H WP(102)   // the picker's height (Draw_KickoffPicker's)
double Kickoff_First(void);
float  Draw_KickoffPicker(qwl_rect_t r, double at, int base);
double Kickoff_Click(double at, int id, int base);
double Kickoff_Key(double at, int key);
void Draw_PanelTitle(float x, float y, const char *str);
void Draw_PanelLink(float right, float y, const char *str, int id);
#define SECTION_TITLE_H WP(42)   // a section's title row (Draw_SectionTitle), over what it heads: the profile's, the shop's
void Draw_SectionTitle(float x, float y, float w, float h, const char *title, const char *hint);
void Draw_SectionTitleTint(float x, float y, float w, float h, const char *title, const char *hint, color_t c);   // ...its title in c
void Draw_Panel(qwl_rect_t r, const char *title, const char *hint);
void Draw_GroupHead(float x, float y, float w, const char *label, color_t c, const char *count);
// A day's heading over its matches (the profile's history, RECENT): its weekday and date at x, in
// a row DAY_H tall from y. Returns the cap line the row's figures share (on its right: the caller's).
#define DAY_H WP(54)
float Draw_DayHeading(float x, float y, double when);
float Draw_DayHeadingText(float x, float y, const char *text);   // ...a heading of its own words in its place (SCHEDULED GAMES' LATER)
// A list's picked row (rows h tall, the list from top, the picked one at below it): the accent
// card, easing from row to row along the list (g: scrolling carries it with the rows, never easing),
// grown with the row (grow_id: its region). Drawn between the rows' grounds and their contents.
void Draw_PickedRow(qwl_glide_t *g, float x, float w, float top, float at, float h, int grow_id, float dt);
void  Item_Equip(const qwl_item_t *it);                                        // wear it
qbool Item_Equipped(const qwl_item_t *it);                                     // the signed-in player wears it...
qbool Item_WornBy(const qwl_me_t *me, const qwl_item_t *it);                   // ...as of a snapshot of them
void  Draw_ItemArt(qwl_rect_t r, const qwl_item_t *it, float alpha, qbool live);   // a cover, a frame round your portrait, a portrait
void  Draw_ScrollShade(const qwl_scroll_t *s, float x, float w);   // more of a page below: its edge fades out above the footer
// A season picker's options (the ladder's, the profile's), newest first: the
// one on now is the live one (id 0); between seasons, with none on, CURRENT
// leads them. Before the list's in: the one on now alone.
#define SEASON_OPTS 10   // the newest this many at most: what fits under the box
typedef struct {
	int  gen, now;                      // what they were built from: the list's gen, the number of the one on now
	int  n, ids[SEASON_OPTS];           // ...their ids (0: the live one)...
	char labels[SEASON_OPTS][48];       // ...and names
	const char *shown[SEASON_OPTS];     // the names, as a dropdown takes them
	qbool listed;                       // the list is in (else one option: the season on now)
	int  live;                          // the id of the one on now (0: none, or not known yet)
} qwl_season_opts_t;
#define SEASON_OPTS_INIT { -1, -1 }
// A season's name in capitals, as the server calls it ("": its number's, which
// counts the beta's too). A temporary.
const char *Season_Name(const char *name, int number);
void Season_Options(qwl_season_opts_t *o, const qwl_season_t *now);   // rebuilt only when what they come from changed
int  Season_Index(const qwl_season_opts_t *o, int id);                 // the option showing season id, -1 none
void Season_Keep(const qwl_season_opts_t *o, int *id);                 // *id back to the live one (0) once the list's in without it
// The facets (stage-poly, low-poly): the pattern's place laid from (x, y), w
// wide; its facets lighting in waves in c over it, cut to clip (fade: out to
// the right 1, the left -1, or not 0); and a band of them in r (its top
// strip), alpha strong at one end, fading out to the other (fade), lighting
// in waves however faint; the pattern tile wide, repeated
// across r (0: once, as wide as r).
qwl_rect_t FacetArt(float x, float y, float w);
void Draw_FacetWaves(qwl_rect_t clip, qwl_rect_t art, color_t c, int fade);
void Draw_FacetBand(qwl_rect_t r, color_t c, float alpha, int fade, float tile);

// ---- ground (qwl_ground.c): the triangles every page stands on
#define TRI_H 0.8660254f   // an equilateral triangle's height, of its side (the ground's cells, the queue's facets)
// Once a frame: the page it's under (its tab), its own colour (0: none), how
// much of it is a lit stage; a change, and it arrives again.
void Ground_Update(int scene, color_t hue, float stage);
void Ground_Draw(qbool over);                    // all of it (Draw_Backdrop); over: laid faded over content, nothing under its cells
// The ground's greys alone, as a page's ground has them, under no page
// (VICTORY / DEFEAT): k of it, t into its arrival.
void Ground_DrawGreys(float k, float t);
// The match's backdrop (the series over's summary-ground and the QWL mark):
// in place of the ground next frame (asked each frame: the lobby, a match's
// room); it, k of it (its mark settling in as k comes up: the series over's
// views draw it themselves); as much of it as is asked for (the shell's).
void Backdrop_Match(void);
void Draw_MatchBackdrop(float k);
void Draw_MatchBackdropAsked(void);

#endif

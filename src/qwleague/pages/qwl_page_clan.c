/*
QWLeague screen — a clan's page (CLANS, stepped into, after Overwatch's
guild page): its band (its banner, name and tag, how many are on, four
figures, the prac between your clan and it), its tabs on the top bar, and
ROSTER: its members' cards and the clan in words; you its captain, its
running (MAKE CAPTAIN, REMOVE, an invite, the invites out), you in it, the
way out (LEAVE, DISBAND), each made sure of in a dialog. The directory and
the page's hooks: qwl_page_clans.c; PAST GAMES, SCHEDULED, ACHIEVEMENTS:
qwl_page_clan_games.c; the prac between two: qwl_page_clan_prac.c; what
they share: qwl_page_clans.h.
*/

#include "qwl_page_clans.h"

#define CLAN_TOP     (BAR_H + 28)  // a clan's page: under the bar (its tabs in it, no sub-bar)
#define CL_HERO_AT   0.0f    // a clan opening: its band coming in from here, over...
#define CL_HERO_T    0.5f
#define CL_EMBLEM_AT 0.18f   // the emblem landing from here, over...
#define CL_EMBLEM_T  0.5f
#define CL_EMBLEM_GROW 0.12f // ...from this much larger...
#define CL_EMBLEM_DROP 16    // ...and this far higher
#define CL_BAND_H    210     // the band: this tall...
#define CL_WASH_W    0.6f    // ...the clan's colour washed in from its left over this much of it, this strong...
#define CL_WASH_A    0.32f
#define CL_EMBLEM_W  118     // ...the emblem this wide, this far down it (inside it)...
#define CL_EMBLEM_Y  14
#define CL_NAME_Y    112     // ...the name's foot this far down, this big...
#define CL_NAME_PX   54
#define CL_TAG_W     0.3f    // ...its tag beside the name, this much of the band at most
#define CL_SEGS      24      // ...under it the online share in this many segments, each this wide
#define CL_SEG_W     11
#define CL_STAT_W    150     // ...on the right a 2 x 2 of figures, a cell this wide, this tall
#define CL_STAT_H    68
#define CL_BODY_GAP  20      // under the band, this far down: the members (this much of the width) and the clan in words beside them
#define CL_LEFT_SHARE 0.58f
#define CL_COL_GAP   28
#define CL_CARD_W    WP(160) // a member: their card (3:4) about this wide, this far from the next...
#define CL_CARD_GAP  WP(14)
#define CL_FAILED_H  WP(260) // ...the members not in: why, in this much of the column
#define CL_SECTION_GAP WP(10) // a section's title this far over its cards or its box; the next section this far under
#define CL_NEXT_GAP  WP(28)
#define CL_BOX_PAD   20      // the clan in words: its box's words this far in, this big, their lines this far apart
#define CL_BOX_PX    12
#define CL_BOX_LINE  19
#define CL_MEMBERS_AT 0.55f  // (the members coming in from here, the clan in words from here)
#define CL_ABOUT_AT  0.65f

#define CL_ACT_H     WP(26)   // under a member's card, its captain's to run: MAKE CAPTAIN / REMOVE, this tall, this far under it
#define CL_ACT_GAP   WP(6)
#define CL_FIELD_H   WP(40)   // the invite: its field this tall (the rest of the row its INVITE's)...
#define CL_SEND_W    WP(130)
#define CL_ROW_H     WP(40)   // ...an invite out a row this tall, this far apart
#define CL_ROW_GAP   WP(6)
#define CL_DANGER_W  WP(180)  // the way out's buttons: this wide, this tall
#define CL_DANGER_H  WP(40)
#define CL_PRAC_W    WP(420)  // the prac between two: its strip in the band, left of the figures, this wide
#define CL_DLG_W     WP(520)  // the confirm dialog: this wide
#define CL_INVITE_CHARS 32    // a name typed to invite: this many characters at most

typedef enum { CF_NONE, CF_KICK, CF_CAPTAIN, CF_LEAVE, CF_DISBAND } clan_confirm_t;

static int        clan_view;                       // on a clan's page...
static qwl_clan_t clan_open;                       // ...this one (from the directory, until its detail lands)...
static int        clan_tab;                        // ...this tab of it (clan_tab_t)
TRANSIENT static double clan_open_t0 = -10;
TRANSIENT static qwl_clan_detail_t clan_detail;    // the open clan's (QWL_API_ClanDetail copies in only what's newer)
TRANSIENT static qwl_cinvites_t clan_invites;      // ...its invites out (its captain's)
TRANSIENT static qwl_myclans_t  clan_mine;         // your clans (the prac's other side)
TRANSIENT static char   clan_member_hit[QWL_CLAN_MEMBERS][40];   // a member's card, by its id: their name...
TRANSIENT static int    clan_member_id[QWL_CLAN_MEMBERS];        // ...their user id
TRANSIENT static int    clan_invite_id[QWL_CLAN_INVITES];        // an invite out's CANCEL, by its id: the invite
TRANSIENT static CEditBox clan_invite;             // the invite's field: who...
TRANSIENT static qbool    clan_invite_on;          // ...has the keys
TRANSIENT static int      clan_error_gen = -1;     // the changes' last refusal, as toasted
// the confirm dialog: what it's about (CF_NONE: none up; shown: the one
// drawn as it eases out), who, how far in, drawn when
TRANSIENT static struct { clan_confirm_t kind, shown; int user_id; char name[40]; float k; double last; } clan_confirm;

// The band's lay: where it is, the content's left and width in it, its
// clan, how many it has, the page's clock.
typedef struct { qwl_rect_t hero; float x0, w, t; const qwl_clan_t *c; int roster; } clan_band_t;

static const char *const clan_tabs[CLAN_TABS] = { "ROSTER", "SCHEDULED", "PAST GAMES", "ACHIEVEMENTS" };

// Whether you're the open clan's captain.
static qbool Clan_IRun(const qwl_clan_detail_t *D)
{
	return D->state == QWL_LADDER_READY && Me_Now()->id > 0 && Me_Now()->id == D->captain_id;
}

// Whether you're in the open clan.
static qbool Clan_IAmIn(const qwl_clan_detail_t *D)
{
	int i;
	if (D->state != QWL_LADDER_READY || Me_Now()->id <= 0) return false;
	for (i = 0; i < D->member_count; i++) if (D->members[i].user_id == Me_Now()->id) return true;
	return false;
}

// The clan's mark: its banner in its colours, a glow behind when lit.
static void Draw_ClanBanner(qwl_rect_t r, const qwl_clan_t *c, float glow)
{
	Draw_Banner(r, c->name, c->team, c->topcolor, c->bottomcolor, 0.3f * glow);
}

// A section's title (the profile's) across r (its top), e of the way in
// from the left. Returns where what's under it starts.
static float Draw_ClanSection(qwl_rect_t r, const char *title, const char *hint, float e)
{
	float o = PushAlpha(e);
	Draw_SectionTitle(r.x - 20 * (1 - e), r.y, r.w, SECTION_TITLE_H, title, hint);
	PopAlpha(o);
	return r.y + SECTION_TITLE_H + CL_SECTION_GAP;
}

// A member: their card (their cover, their portrait in its frame, their
// name, an online one's dot), rising in at `at`. Under the pointer it grows,
// edged in the accent; a click opens their profile.
static void Draw_ClanMember(qwl_rect_t r, const qwl_member_t *m, int i, float t, float at)
{
	float e = Cl_In(t, at, 0.45f), o;
	qwl_card_t c;
	if (e <= 0.001f) return;
	o = PushAlpha(e);
	r = ROffset(r, 0, 20 * (1 - e));
	c.name = m->username;
	c.avatar = m->avatar;
	c.cover = m->cover;
	c.frame = m->frame;
	c.online = m->online;
	UI_GrowBegin(HIT_CMEMBER0 + i, r);
	UI_ProfileCard(r, &c);
	if (UI_Hover() == HIT_CMEMBER0 + i) UI_NineSlice(r, r.w * 16 / 300, "rim-accent", 0.9f);   // (the card's own corner)
	UI_Region(HIT_CMEMBER0 + i, r);
	UI_GrowEnd();
	strlcpy(clan_member_hit[i], m->username, sizeof(clan_member_hit[i]));
	Seed_Player(m->username, m->avatar, m->cover, m->frame);
	PopAlpha(o);
}

// The clan in words: a box across r (its top), `text` in it; e how far in.
// Returns where it ends.
static float Draw_ClanWords(qwl_rect_t r, const char *text, float e)
{
	qwl_text_t bt = TBody(CL_BOX_PX, COL_FG_2);
	float o = PushAlpha(e), h = UI_ParagraphHeight(bt, r.w - 2 * CL_BOX_PAD, CL_BOX_LINE, text) + 2 * CL_BOX_PAD;
	qwl_rect_t box = Rect(r.x + 20 * (1 - e), r.y, r.w, h);
	UI_Box(box, COL_ROW);
	UI_Paragraph(box.x + CL_BOX_PAD, box.y + CL_BOX_PAD, bt, r.w - 2 * CL_BOX_PAD, CL_BOX_LINE, text);
	PopAlpha(o);
	return r.y + h;
}

// The band (after Overwatch's guild page): the screen's width, still and
// plain — dark, the clan's colour washed in from the left, a rule of it along
// its foot — rising in as the clan opens; the emblem in its left, landing a
// touch larger and higher, settling; beside it the name, its tag after it,
// smaller and quieter, and under them how many of it are online, a bar of
// segments and the count.
static void Draw_ClanBand(const clan_band_t *b)
{
	qwl_rect_t hero = b->hero;
	float x0 = b->x0, w = b->w, t = b->t;
	const qwl_clan_t *c = b->c;
	int roster = b->roster;
	float he = Cl_In(t, CL_HERO_AT, CL_HERO_T), e, old;
	color_t cc = QwBright(c->topcolor, 255);
	old = PushAlpha(he);
	UI_Fill(hero, QWL_RGB(QWL_HEX_CLAN_BAND, 255));
	UI_PicTint(Rect(hero.x, hero.y, hero.w * CL_WASH_W, hero.h), "hwash", cc, CL_WASH_A);
	UI_PicTint(Rect(hero.x, hero.y + hero.h * 0.4f, hero.w, hero.h * 0.6f), "ramp", COL_BLACK, 0.35f);   // a touch darker toward its foot
	UI_Fill(Rect(hero.x, hero.y + hero.h - 3, hero.w, 3), cc);
	PopAlpha(old);
	{
		float ee = Clamp01((t - CL_EMBLEM_AT) / CL_EMBLEM_T), k = EaseOutBack(ee), sc = 1 + CL_EMBLEM_GROW * (1 - k);
		qwl_rect_t to = Rect(x0, hero.y + CL_EMBLEM_Y - CL_EMBLEM_DROP * (1 - k), CL_EMBLEM_W, CL_EMBLEM_W * 1.5f);
		Draw_ClanBanner(RCentered(to, to.w * sc, to.h * sc), c, EaseOutCubic(ee));
	}
	e = Cl_In(t, 0.35f, 0.6f); old = PushAlpha(e);
	{
		float x = x0 + CL_EMBLEM_W + 28 + 30 * (1 - e), base = hero.y + CL_NAME_Y;
		qwl_text_t nm = THead(CL_NAME_PX, COL_WHITE), tg = THead(CL_NAME_PX * 0.55f, cc), cnt = TLabel(10, COL_FG_2);
		const char *tag = c->team;   // (QW text: its coloured characters gold, the web's QuakeText)
		int seg;
		float nw;
		nm.track = 0.0f;
		tg.track = 0.02f;
		cnt.track = 0.2f;
		nw = UI_TextWidth(nm, c->name);
		nw = min(nw, w * 0.45f);
		UI_TextFit(x, base - UI_CapHeight(nm), nm, w * 0.45f, c->name);
		if (tag[0]) {
			float o2 = PushAlpha(0.7f);
			Draw_QwText(x + nw + 14, base - UI_CapHeight(tg), tg, w * CL_TAG_W, tag);
			PopAlpha(o2);
		}
		for (seg = 0; seg < CL_SEGS; seg++) {   // the online share, in segments
			qbool lit = roster > 0 && seg < (int)((float)c->online_count / roster * CL_SEGS + 0.5f);
			UI_Fill(Rect(x + seg * (CL_SEG_W + 3), base + 14, CL_SEG_W, 4), lit ? COL_GOLD : QWL_RGB(QWL_HEX_CLAN_SEG, 255));
		}
		UI_TextAt(x, base + 28, cnt, va("%d  /  %d  MEMBERS ONLINE", c->online_count, roster));
	}
	PopAlpha(old);
}

// On the band's right, two by two: a figure over its name, thin rules between them.
static void Draw_ClanFigures(const clan_band_t *b)
{
	qwl_rect_t hero = b->hero;
	float x0 = b->x0, w = b->w, t = b->t;
	const qwl_clan_t *c = b->c;
	int roster = b->roster, need = ClanLineup(c);
	char v[4][24], l[4][24];   // own copies: va / FmtDate buffers rotate
	float cw = CL_STAT_W, chh = CL_STAT_H, sx = x0 + w - 2 * cw, sy = hero.y + (hero.h - 2 * chh) / 2;
	int i;
	snprintf(v[0], sizeof(v[0]), "%d", roster);                 strlcpy(l[0], "MEMBERS", sizeof(l[0]));
	snprintf(v[1], sizeof(v[1]), "%d", c->online_count);        strlcpy(l[1], "ONLINE", sizeof(l[1]));
	strlcpy(v[2], c->created_at ? FmtDate(c->created_at, "%b %Y") : "-", sizeof(v[2]));   strlcpy(l[2], "FOUNDED", sizeof(l[2]));
	snprintf(v[3], sizeof(v[3]), roster >= need ? "READY" : "%d / %d", roster, need);
	snprintf(l[3], sizeof(l[3]), "%s LINEUP", UI_Upper(c->mode));
	for (i = 0; i < 4; i++) {
		float se = Cl_In(t, 0.5f + 0.07f * i, 0.55f), o2 = PushAlpha(se);
		qwl_rect_t cell = Rect(sx + (i % 2) * cw, sy + (i / 2) * chh + 10 * (1 - se), cw, chh);
		color_t hot = i == 1 && c->online_count ? COL_WIN : i == 3 && roster >= need ? COL_ACCENT_HOT : COL_WHITE;   // (some on; full: lit)
		qwl_text_t vt = THead(26, hot), lt = TLabel(9, COL_FG);
		lt.track = 0.3f;
		UI_TextBox(Rect(cell.x, cell.y + 8, cell.w, chh * 0.55f), vt, HA_CENTER, VA_MIDDLE, UI_Upper(v[i]));
		UI_TextBox(Rect(cell.x, cell.y + chh * 0.55f + 4, cell.w, chh * 0.3f), lt, HA_CENTER, VA_MIDDLE, l[i]);
		if (i < 2) UI_Fill(Rect(cell.x + 12, cell.y + chh - 1, cell.w - 24, 1), COL_RULE_STRONG);   // under the top row
		if (i % 2 == 0) UI_Fill(Rect(cell.x + cell.w, cell.y + 12, 1, chh - 24), COL_RULE_STRONG);   // between the columns
		PopAlpha(o2);
	}
}

// Under a member's card, its captain's to run (not theirs: they're captain):
// MAKE CAPTAIN and REMOVE, side by side across r.
static void Draw_ClanMemberActs(qwl_rect_t r, int i)
{
	float half = (r.w - CL_ACT_GAP) / 2;
	UI_Button(HIT_CCAPT0 + i, Rect(r.x, r.y, half, r.h), BTN_MUTED, "CAPTAIN", 0);
	UI_Button(HIT_CKICK0 + i, Rect(r.x + half + CL_ACT_GAP, r.y, half, r.h), BTN_DANGER, "REMOVE", 0);
}

// MEMBERS down the left column (col: its x, its top, its width): their
// cards as many a row as fit, online first (none till the detail's in: their
// places); you its captain, MAKE CAPTAIN / REMOVE under each but yours.
// Where it ends.
static float Draw_ClanMembers(qwl_rect_t col, const qwl_clan_detail_t *D, const qwl_clan_t *c, float t)
{
	int n = D->state == QWL_LADDER_READY ? D->member_count : 0, roster = n ? n : c->member_count;
	int cols = max(1, (int)((col.w + CL_CARD_GAP) / (CL_CARD_W + CL_CARD_GAP))), online = 0, i, k, shown;
	qbool run = Clan_IRun(D);
	float cw = (col.w - CL_CARD_GAP * (cols - 1)) / cols, ch = cw * 4 / 3, row = ch + (run ? CL_ACT_GAP + CL_ACT_H : 0) + CL_CARD_GAP;
	float y = Draw_ClanSection(col, "MEMBERS", va("%d  -  %d ONLINE", roster, c->online_count), Cl_In(t, CL_MEMBERS_AT, 0.5f));
	if (D->state == QWL_LADDER_FAILED) {
		Draw_Fetch(Rect(col.x, y, col.w, CL_FAILED_H), D->state, "THE MEMBERS", D->error);
		return y + CL_FAILED_H;
	}
	shown = n ? n : min(cols, max(1, c->member_count));
	for (i = 0; i < n; i++) online += D->members[i].online;
	for (i = 0; i < shown; i++) {
		const qwl_member_t *m = n ? &D->members[i] : NULL;
		int place = i;
		qwl_rect_t r;
		if (m) {   // online first, then the rest, each in after the last
			place = m->online ? 0 : online;
			for (k = 0; k < i; k++) place += D->members[k].online == m->online;
		}
		r = Rect(col.x + (place % cols) * (cw + CL_CARD_GAP), y + (place / cols) * row, cw, ch);
		if (!m) {
			UI_NineSlice(r, cw * 16 / 300, "rr-surface-grad", 0.5f);   // (on its way: the cards' places)
			continue;
		}
		Draw_ClanMember(r, m, i, t, CL_MEMBERS_AT + 0.1f + 0.05f * place);
		clan_member_id[i] = m->user_id;
		if (run && m->user_id != D->captain_id) Draw_ClanMemberActs(Rect(r.x, r.y + ch + CL_ACT_GAP, cw, CL_ACT_H), i);
	}
	return y + ((shown + cols - 1) / cols) * row;
}

// ABOUT and AT A GLANCE down the right column (col: its x, its top, its
// width), each a box of words under its title. Where it ends.
static float Draw_ClanAbout(qwl_rect_t col, const qwl_clan_detail_t *D, const qwl_clan_t *c, int need, float t)
{
	int n = D->state == QWL_LADDER_READY ? D->member_count : 0, roster = n ? n : c->member_count, i;
	const char *cap = "";
	char facts[256];
	const char *founded = c->created_at ? va("FOUNDED %s", UI_Upper(FmtDate(c->created_at, "%b %Y"))) : "";
	float y = Draw_ClanSection(col, "ABOUT", founded, Cl_In(t, CL_ABOUT_AT, 0.5f));
	y = Draw_ClanWords(Rect(col.x, y, col.w, 0), D->state == QWL_LADDER_READY ? (D->info[0] ? D->info : "No description yet.") : c->tagline,
	                   Cl_In(t, CL_ABOUT_AT + 0.1f, 0.5f));
	for (i = 0; i < n; i++) if (D->members[i].user_id == D->captain_id) cap = D->members[i].username;
	snprintf(facts, sizeof(facts), "%s clan from %s, captained by %s. %d members, %d online now; the %s lineup is %s.",
	         UI_Upper(c->mode), CountryName(c->country), cap[0] ? cap : "-", roster, c->online_count,
	         UI_Upper(c->mode), roster >= need ? "ready" : "not full yet");
	y = Draw_ClanSection(Rect(col.x, y + CL_NEXT_GAP, col.w, 0), "AT A GLANCE", "", Cl_In(t, CL_ABOUT_AT + 0.15f, 0.5f));
	return Draw_ClanWords(Rect(col.x, y, col.w, 0), facts, Cl_In(t, CL_ABOUT_AT + 0.2f, 0.5f));
}

// ---------------------------------------------------------------------------
// ROSTER's running: the invite, the invites out, the way out

// The invite's edit box, ready (it's TRANSIENT: zeroed by a live reload).
static CEditBox *Clan_InviteBox(void)
{
	if (!clan_invite.max) CEditBox_Init(&clan_invite, CL_INVITE_CHARS, CL_INVITE_CHARS);
	return &clan_invite;
}

// What an invite out is waiting on.
static const char *Clan_InviteSay(qwl_cinv_t s)
{
	switch (s) {
	case QWL_CINV_APPROVAL: return "WAITING ON AN ADMIN (A TOURNAMENT'S ON)";
	case QWL_CINV_REFUSED:  return "AN ADMIN SAID NO";
	case QWL_CINV_PENDING:  break;
	}
	return "WAITING ON THEM";
}

// INVITE A PLAYER (you its captain): who, INVITE; the invites out under it,
// a row each, its CANCEL at its end. A 2on2 clan at two: full, said. Where it ends.
static float Clan_Invite(qwl_rect_t col, const qwl_clan_detail_t *D, const qwl_clan_t *c, float e)
{
	qwl_text_t nt = TBody(WP(14), COL_FG), st = TLabel(WP(9), COL_FG_DIM);
	float y = Draw_ClanSection(col, "INVITE A PLAYER", "THEY ACCEPT FROM THEIR INBOX", e), o = PushAlpha(e);
	int i;
	st.track = 0.25f;
	if (!strcmp(c->mode, "2on2") && D->member_count >= ClanLineup(c)) {
		y = Draw_ClanWords(Rect(col.x, y, col.w, 0), "A 2on2 clan is the two of you: there's no room for a third.", 1);
		PopAlpha(o);
		return y;
	}
	UI_TextField(HIT_CINV_FIELD, Rect(col.x, y, col.w - CL_SEND_W - CL_ACT_GAP, CL_FIELD_H), Clan_InviteBox(), "THEIR NAME",
	             clan_invite_on, FIELD_PLAIN);
	UI_Button(HIT_CINV_SEND, Rect(col.x + col.w - CL_SEND_W, y, CL_SEND_W, CL_FIELD_H), BTN_PRIMARY, "INVITE", 0);
	y += CL_FIELD_H + CL_ROW_GAP * 2;
	QWL_API_ClanInvites(c->id, &clan_invites);
	for (i = 0; i < clan_invites.count; i++) {
		const qwl_cinvite_t *v = &clan_invites.items[i];
		qwl_rect_t r = Rect(col.x, y, col.w, CL_ROW_H);
		UI_Box(r, COL_ROW);
		UI_TextFit(r.x + WP(14), r.y + (r.h - UI_CapHeight(nt)) / 2, nt, r.w * 0.4f, v->username);
		UI_TextBox(Rect(r.x + r.w * 0.42f, r.y, r.w * 0.36f, r.h), st, HA_LEFT, VA_MIDDLE, Clan_InviteSay(v->status));
		UI_Button(HIT_CINVX0 + i, Rect(r.x + r.w - WP(110) - WP(6), r.y + WP(6), WP(110), r.h - WP(12)), BTN_MUTED,
		          v->status == QWL_CINV_REFUSED ? "CLEAR" : "CANCEL", 0);
		clan_invite_id[i] = v->id;
		y += CL_ROW_H + CL_ROW_GAP;
	}
	PopAlpha(o);
	return y;
}

// The way out (you in it): LEAVE, and you its captain DISBAND. Where it ends.
static float Clan_WayOut(qwl_rect_t col, qbool captain, float e)
{
	float y = Draw_ClanSection(col, "LEAVE THE CLAN", "", e), o = PushAlpha(e);
	const char *say = captain ? "Leaving hands the captaincy to the longest-standing member. Disbanding ends the clan for everyone."
	                          : "You can be invited back later.";
	y = Draw_ClanWords(Rect(col.x, y, col.w, 0), say, 1) + CL_ROW_GAP * 2;
	UI_Button(HIT_CLEAVE, Rect(col.x, y, CL_DANGER_W, CL_DANGER_H), BTN_MUTED, "LEAVE CLAN", 0);
	if (captain) UI_Button(HIT_CDISBAND, Rect(col.x + CL_DANGER_W + CL_ACT_GAP * 2, y, CL_DANGER_W, CL_DANGER_H), BTN_DANGER, "DISBAND", 0);
	PopAlpha(o);
	return y + CL_DANGER_H;
}

// ROSTER: the members down the left (you its captain, its running under
// them; you in it, the way out), the clan in words down the right. Where
// the lower ends.
static float Clan_Roster(qwl_rect_t body, const qwl_clan_detail_t *D, const qwl_clan_t *c, float t)
{
	float lw = body.w * CL_LEFT_SHARE, e = Cl_In(t, CL_ABOUT_AT + 0.25f, 0.5f);
	float left = Draw_ClanMembers(Rect(body.x, body.y, lw, 0), D, c, t);
	float right = Draw_ClanAbout(Rect(body.x + lw + CL_COL_GAP, body.y, body.w - lw - CL_COL_GAP, 0), D, c, ClanLineup(c), t);
	if (Clan_IRun(D)) left = Clan_Invite(Rect(body.x, left + CL_NEXT_GAP, lw, 0), D, c, e);
	if (Clan_IAmIn(D)) left = Clan_WayOut(Rect(body.x, left + CL_NEXT_GAP, lw, 0), Clan_IRun(D), e);
	return max(left, right);
}

// ---------------------------------------------------------------------------
// the confirm dialog: a member removed or made captain, you leaving, the clan disbanded

// The confirm dialog up, about member i's card (-1: none: you, the clan).
static void Clan_Confirm(clan_confirm_t kind, int i)
{
	qbool member = i >= 0 && i < QWL_CLAN_MEMBERS;
	clan_confirm.kind = clan_confirm.shown = kind;
	clan_confirm.user_id = member ? clan_member_id[i] : 0;
	strlcpy(clan_confirm.name, member ? clan_member_hit[i] : "", sizeof(clan_confirm.name));
	Sound_Play(QWL_SND_TICK);
}

// What the dialog asks, and its YES (for immediate use: va's ring).
static const char *Clan_ConfirmSay(const char **yes)
{
	switch (clan_confirm.shown) {
	case CF_KICK:    *yes = "REMOVE";       return va("Remove %s from the clan?", clan_confirm.name);
	case CF_CAPTAIN: *yes = "MAKE CAPTAIN"; return va("Make %s the captain? You stay in the clan as a member.", clan_confirm.name);
	case CF_LEAVE:   *yes = "LEAVE";        return "Leave the clan?";
	case CF_DISBAND: *yes = "DISBAND";      return "Disband the clan? It ends for everyone in it.";
	case CF_NONE:    break;
	}
	*yes = "";
	return "";
}

static void Clan_ConfirmDraw(void)
{
	qwl_dialog_btn_t btn[2];
	qwl_dialog_t d;
	qwl_rect_t room;
	double now = UI_Now();
	const char *yes, *say = Clan_ConfirmSay(&yes);
	float step = (float)bound(0, now - clan_confirm.last, 0.1);
	clan_confirm.k = UI_Ease(clan_confirm.k, clan_confirm.kind != CF_NONE ? 1.0f : 0.0f, step, 12.0f);
	clan_confirm.last = now;
	if (clan_confirm.k < 0.01f || clan_confirm.shown == CF_NONE) return;
	memset(&d, 0, sizeof(d));
	d.w = CL_DLG_W;
	d.h = UI_ParagraphHeight(TBody(WP(14), COL_FG_2), CL_DLG_W - 2 * DIALOG_PAD, WP(21), say);
	d.kicker = "CLAN";
	d.title = UI_Upper(clan_open.name);
	d.tone = clan_confirm.shown == CF_CAPTAIN ? COL_ACCENT : COL_LOSS;
	d.shade = d.close = HIT_CCONFIRM_NO;
	btn[0].id = HIT_CCONFIRM_YES; btn[0].label = yes; btn[0].kind = clan_confirm.shown == CF_CAPTAIN ? BTN_PRIMARY : BTN_DANGER;
	btn[1].id = HIT_CCONFIRM_NO;  btn[1].label = "CANCEL"; btn[1].kind = BTN_MUTED;
	d.btn = btn;
	d.n_btn = 2;
	room = Dialog_Begin(&d, clan_confirm.k);
	UI_Paragraph(room.x, room.y, TBody(WP(14), COL_FG_2), room.w, WP(21), say);
	Dialog_End();
}

// The dialog's YES: sent.
static void Clan_ConfirmYes(void)
{
	int id = clan_detail.state == QWL_LADDER_READY ? clan_detail.clan.id : clan_open.id;
	switch (clan_confirm.kind) {
	case CF_KICK:    QWL_API_ClanKick(id, clan_confirm.user_id); break;
	case CF_CAPTAIN: QWL_API_ClanTransfer(id, clan_confirm.user_id); break;
	case CF_LEAVE:   QWL_API_ClanLeave(id); break;
	case CF_DISBAND: QWL_API_ClanDisband(id); break;
	case CF_NONE:    return;
	}
	clan_confirm.kind = CF_NONE;
	Sound_Play(QWL_SND_CONFIRM);
}

// ---------------------------------------------------------------------------
// the page

// A refusal of what the page sent, toasted once.
static void Clan_Outcome(void)
{
	qwl_outcome_t o = QWL_API_ClanOutcome();
	if (clan_error_gen >= 0 && o.error_gen != clan_error_gen && o.error[0]) Notify_Problem("Clan", o.error);
	clan_error_gen = o.error_gen;
}

// The open tab, across `body` from its top. Where it ends.
static float Clan_Tab(qwl_rect_t body, const qwl_clan_detail_t *D, const qwl_clan_t *c, float t, float dt)
{
	switch ((clan_tab_t)clan_tab) {
	case CT_SCHEDULED:    return ClanNext_Draw(body, c, t);
	case CT_GAMES:        return ClanGames_Draw(body, c, t, dt);
	case CT_ACHIEVEMENTS: return ClanAch_Draw(body, t);
	case CT_ROSTER:       break;
	}
	return Clan_Roster(body, D, c, t);
}

void Clan_Draw(float dt)
{
	qwl_scroll_t *sc = Clans_Scroll();
	float w = PageContentW(CL_CONTENT_W), x0 = (CW - w) / 2, top = CLAN_TOP - sc->pos, bottom;
	float t = ViewClock(clan_open_t0);
	const qwl_clan_detail_t *D = &clan_detail;
	const qwl_clan_t *c;
	qwl_rect_t hero = Rect(0, top - (CLAN_TOP - BAR_H), CW, CL_BAND_H);   // the band: the screen's width, from under the bar
	int n, roster, mine;

	QWL_API_ClanDetail(clan_open.mode, clan_open.slug, &clan_detail);
	QWL_API_MyClans(&clan_mine);
	Clan_Outcome();
	c = D->state == QWL_LADDER_READY ? &D->clan : &clan_open;
	n = D->state == QWL_LADDER_READY ? D->member_count : 0;   // the members to list (none till the detail's in)...
	roster = n ? n : c->member_count;                          // ...how many it has (the directory's count meanwhile)
	mine = clan_mine.mode[strcmp(c->mode, "2on2") ? 0 : 1].id;

	UI_ScrollStep(sc, dt);
	{
		clan_band_t b;
		b.hero = hero; b.x0 = x0; b.w = w; b.t = t; b.c = c; b.roster = roster;
		Draw_ClanBand(&b);
		Draw_ClanFigures(&b);
	}
	ClanPrac_Strip(Rect(x0, hero.y, w - 2 * CL_STAT_W - CL_COL_GAP, hero.h), c, mine);
	bottom = Clan_Tab(Rect(x0, hero.y + hero.h + CL_BODY_GAP, w, 0), D, c, t, dt);
	sc->max = max(0.0f, bottom + sc->pos + 20 - PAGE_BOTTOM);
	Draw_ScrollShade(sc, 0, CW);
	Clan_ConfirmDraw();
	ClanPrac_Modal();
}

void Clan_Open(const qwl_clan_t *c)
{
	clan_open = *c;
	clan_view = 1;
	clan_tab = CT_ROSTER;
	clan_open_t0 = UI_Now();
	clan_confirm.kind = CF_NONE;
	clan_invite_on = false;
	CEditBox_Init(&clan_invite, CL_INVITE_CHARS, CL_INVITE_CHARS);
	ClanGames_Reset();
	UI_ScrollReset(Clans_Scroll());
	Sound_Play(QWL_SND_CONFIRM);
}

qbool Clan_Shown(void) { return clan_view != 0; }

void Clan_Close(void)
{
	clan_view = 0;
	clan_confirm.kind = CF_NONE;
}

const char *Clan_Mode(void) { return clan_open.mode; }
color_t Clan_Ground(void) { return QwBright(clan_open.topcolor, 255); }
const char *Clan_TabLabel(int i) { return i >= 0 && i < CLAN_TABS ? clan_tabs[i] : NULL; }
int Clan_TabNow(void) { return clan_view ? clan_tab : -1; }

void Clan_TabPick(int i)
{
	if (!clan_view || i < 0 || i >= CLAN_TABS || i == clan_tab) return;
	clan_tab = i;
	clan_invite_on = false;
	UI_ScrollReset(Clans_Scroll());
	Sound_Play(QWL_SND_TICK);
}

// A click on a member's card or under it: their profile; MAKE CAPTAIN,
// REMOVE (each made sure of first). False: none of theirs.
static qbool Clan_MemberClick(int id)
{
	if (id >= HIT_CMEMBER0 && id <= HIT_CMEMBER_LAST) Profile_Open(clan_member_hit[id - HIT_CMEMBER0]);
	else if (id >= HIT_CCAPT0 && id <= HIT_CCAPT_LAST) Clan_Confirm(CF_CAPTAIN, id - HIT_CCAPT0);
	else if (id >= HIT_CKICK0 && id <= HIT_CKICK_LAST) Clan_Confirm(CF_KICK, id - HIT_CKICK0);
	else return false;
	return true;
}

// INVITE: sent, the field cleared for the next.
static void Clan_SendInvite(void)
{
	if (!Clan_InviteBox()->text[0]) return;
	QWL_API_ClanInvite(clan_detail.clan.id, Clan_InviteBox()->text);
	CEditBox_Init(&clan_invite, CL_INVITE_CHARS, CL_INVITE_CHARS);
	clan_invite_on = false;
	Sound_Play(QWL_SND_CONFIRM);
}

qbool Clan_Click(int id)
{
	if (ClanPrac_Up()) return ClanPrac_Click(id);
	if (clan_confirm.kind != CF_NONE) {   // (a dialog up: only its own)
		if (id == HIT_CCONFIRM_YES) Clan_ConfirmYes();
		else if (id == HIT_CCONFIRM_NO) { clan_confirm.kind = CF_NONE; Sound_Play(QWL_SND_BACK); }
		return true;
	}
	clan_invite_on = id == HIT_CINV_FIELD;   // the invite takes the keys; any other click gives them back
	if (id == HIT_CINV_FIELD) return true;
	if (id == HIT_CINV_SEND) Clan_SendInvite();
	else if (id >= HIT_CINVX0 && id <= HIT_CINVX_LAST) {
		QWL_API_ClanInviteCancel(clan_detail.clan.id, clan_invite_id[id - HIT_CINVX0]);
		Sound_Play(QWL_SND_BACK);
	}
	else if (id == HIT_CLEAVE) Clan_Confirm(CF_LEAVE, -1);
	else if (id == HIT_CDISBAND) Clan_Confirm(CF_DISBAND, -1);
	else return Clan_MemberClick(id) || ClanGames_Click(id) || ClanPrac_Click(id);
	return true;
}

qbool Clan_Key(int key, wchar unichar)
{
	if (ClanPrac_Up()) return ClanPrac_Key(key, unichar);
	if (clan_confirm.kind != CF_NONE) {   // a dialog up has the keys: ESC no, ENTER yes
		if (key == K_ESCAPE) { clan_confirm.kind = CF_NONE; Sound_Play(QWL_SND_BACK); }
		else if (key == K_ENTER || key == KP_ENTER) Clan_ConfirmYes();
		return true;
	}
	if (key == K_MWHEELUP || key == K_MWHEELDOWN || key == K_UPARROW || key == K_DOWNARROW || key == K_PGUP || key == K_PGDN) return false;
	if (!clan_invite_on) return false;
	if (key == K_ESCAPE) clan_invite_on = false;
	else if (key == K_ENTER || key == KP_ENTER) Clan_SendInvite();
	else CEditBox_Key(Clan_InviteBox(), key, unichar);
	return true;
}

void Clan_Hover(int id)
{
	if (id >= HIT_CMEMBER0 && id <= HIT_CMEMBER_LAST) Prefetch_Player(clan_member_hit[id - HIT_CMEMBER0]);
}

void Clan_Persist(qwl_persist_t *p)
{
	PERSIST(p, clan_view);
	PERSIST(p, clan_open);
	PERSIST(p, clan_tab);
}

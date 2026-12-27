/*
QWLeague UI framework: the tokens' part of qwl_ui.h (the colours, from the
web app's tokens in qwl_theme.h and our own, and the radii). Included at
qwl_ui.h's top: include that, not this.
*/
#ifndef QWL_UI_TOKENS_H
#define QWL_UI_TOKENS_H

#ifndef QWL_UI_H
#error "qwl_ui_tokens.h is a part of qwl_ui.h: include that"
#endif

// ---------------------------------------------------------------------------
// tokens

#define QWL_RGB(hex, a) RGBA_TO_COLOR(((hex) >> 16) & 0xff, ((hex) >> 8) & 0xff, (hex) & 0xff, (a))

#define COL_BG            QWL_RGB(QWL_HEX_BG, 255)
#define COL_SURFACE       QWL_RGB(QWL_HEX_SURFACE, 255)
#define COL_SURFACE_2     QWL_RGB(QWL_HEX_SURFACE_2, 255)
#define COL_SURFACE_3     QWL_RGB(QWL_HEX_SURFACE_3, 255)
#define COL_BORDER        QWL_RGB(QWL_HEX_BORDER, 255)
#define COL_BORDER_STRONG QWL_RGB(QWL_HEX_BORDER_STRONG, 255)
#define COL_FG            QWL_RGB(QWL_HEX_FG, 255)
#define COL_FG_2          QWL_RGB(QWL_HEX_FG_2, 255)
#define COL_FG_DIM        QWL_RGB(QWL_HEX_FG_DIM, 255)
#define COL_FG_FAINT      QWL_RGB(0x5a5a66, 255) // web's fg-faint is tuned for a lighter ground
#define COL_ACCENT        QWL_RGB(QWL_HEX_ACCENT, 255)
#define COL_ACCENT_HOT    QWL_RGB(QWL_HEX_ACCENT_HOT, 255)
#define COL_ACCENT_DEEP   QWL_RGB(QWL_HEX_ACCENT_DEEP, 255)
#define COL_WIN           QWL_RGB(QWL_HEX_WIN, 255)
#define COL_PLATE         QWL_RGB(0x202027, 255)  // a card with no cover: the plain plate a frame or a portrait is sold on
#define COL_BRASS         QWL_RGB(0xc9a227, 255)  // the shop's premium tiles: their brass edge and hairlines
#define COL_PCARD         QWL_RGB(0x1a1918, 255)  // ...their warm plate
#define COL_EMBER_CORE    QWL_RGB(0xffedd2, 255)  // the rune's embers (web runeReward: CORE...
#define COL_EMBER_AMBER   QWL_RGB(0xffbe73, 255)  // ...to AMBER)
#define COL_EMBER_HALO    QWL_RGB(0xe68c46, 255)  // ...and the halo they rise out of
#define COL_CREAM         QWL_RGB(0xf7f0dd, 255)  // a Rune balance
#define COL_PSTAGE        QWL_RGB(0x191820, 255)  // ...and the stage the card stands on
#define COL_WIN_DEEP      QWL_RGB(0x1f9e55, 255)  // the win green deep enough for white on it (a count's pill)
#define COL_LOSS          QWL_RGB(QWL_HEX_LOSS, 255)
#define COL_GOLD          QWL_RGB(QWL_HEX_WARN, 255)
#define HEX_WHITE         0xffffff
#define HEX_BLACK         0x000000
#define COL_WHITE         QWL_RGB(HEX_WHITE, 255)
#define COL_INK           QWL_RGB(0x1f1f1f, 255)  // text on white (Google button)
#define COL_BLACK         QWL_RGB(0x000000, 255)
#define COL_RIM_LIFT      QWL_RGB(0x464654, 255)  // a rim lifted a step off the strong border (glass controls)
#define COL_GILT          QWL_RGB(0xf2c87a, 255)  // gilt: a clan banner's bar and trim
#define COL_SCRIM         QWL_RGB(QWL_HEX_SCRIM, 255)  // laid over art (a map shot) to set text on it
#define COL_TWITCH        QWL_RGB(0x9146ff, 255)  // Twitch's purple: a game being cast
#define COL_TWITCH_HOT    QWL_RGB(0xbf94ff, 255)  // ...lighter, for text on the dark
#define COL_DISCORD       QWL_RGB(0x5865f2, 255)  // Discord's blurple: your team's channel there

// White rules over the dark surfaces, by weight: row separators, panel / table
// rules, the dividers between figures.
#define COL_RULE_FAINT    QWL_RGB(0xffffff, 8)
#define COL_RULE          QWL_RGB(0xffffff, 14)
#define COL_RULE_STRONG   QWL_RGB(0xffffff, 22)

// The client's own shades (not the web theme's): hexes for the ones drawn at
// several alphas, colours for the rest.
#define QWL_HEX_SHADE     0x040406   // the darkest: a modal's backdrop, a key cap's side
#define QWL_HEX_BAND      0x0b0b0e   // the dark band behind a header or the footer
#define QWL_HEX_NAVBAR    0x09090a   // the top bar's band and the sub-bar: near black (flat; topbar-* art matches it)
#define QWL_HEX_HOLE      0x0a0a0c   // a well behind a portrait or a card
#define QWL_HEX_SCRIM     0x06060a   // laid over art to set text on it
#define QWL_HEX_KIT_NONE  0x8a8a8a   // QW colour 16 (no colour) as a side's light
#define QWL_HEX_GOLD_WEB  0xf2c14e   // the web's gold: MVPs, top ratings
#define QWL_HEX_EMBER     0xff8a3c   // embers rising (Draw_Embers: HOME, the tournament stage): their glow...
#define QWL_HEX_EMBER_HOT 0xffd8a0   // ...their spark
// The ground every page stands on (qwl_ground.c): its cells' deepest, near
// black (the ground recedes; the boxes, edged, carry the contrast), their
// lightest, the grey of the light at the edges, what's under the cells (their
// seams, as they materialize), and the haze PLAY's lit stage fades into
#define QWL_HEX_GROUND_DEEP 0x060607
#define QWL_HEX_GROUND_MID  0x0f0f11
#define QWL_HEX_GROUND_GLOW 0x18181b
#define QWL_HEX_GROUND_SEAM 0x020202
#define QWL_HEX_GROUND_HAZE 0x0d0e10
#define COL_WIN_SOFT      QWL_RGB(0x86efac, 255)  // winning, less so: a winrate, a rating over 1.3
#define COL_WIN_BRIGHT    QWL_RGB(0x4ade80, 255)  // ...more so: a rating over 1.7
#define COL_GOLD_WEB      QWL_RGB(QWL_HEX_GOLD_WEB, 255)
#define COL_SILVER        QWL_RGB(0xd4d8de, 255)  // second place; unearned names
#define COL_BRONZE        QWL_RGB(0xd08a52, 255)  // third place
#define COL_TEAM1         QWL_RGB(0xff6a5c, 255)  // team 1's text (red), winning
#define COL_TEAM1_DIM     QWL_RGB(0xa04040, 255)  // ...losing
#define COL_TEAM2         QWL_RGB(0x7d8cff, 255)  // team 2's text (blue), winning
#define COL_TEAM2_DIM     QWL_RGB(0x4a56a0, 255)  // ...losing
#define COL_LOCKED        QWL_RGB(0x4a4f57, 255)  // a tier not reached yet
#define COL_LOCKED_LIT    QWL_RGB(0x5a616b, 255)  // ...its family's mark
#define COL_LOCKED_DEEP   QWL_RGB(0x2a2e35, 255)  // ...its gem, unlit
#define COL_KEY           QWL_RGB(0x22222a, 255)  // a replay control's key cap
#define COL_KEY_HOT       QWL_RGB(0x34343e, 255)  // ...under the pointer
#define COL_ACCENT_SHADE  QWL_RGB(0x2c1210, 255)  // a row picked, the accent deep in the dark
#define COL_BAND          QWL_RGB(QWL_HEX_BAND, 255)
// The box: every box's ground — a card, a panel, a list's rows, a tile — a
// step over the page's near-black ground (qwl_ground.c), edged in a lighter
// line so it reads crisp against it. The baked boxes
// (tools/qwl_assets.py's BOX: rr-surface-grad, rr-surface-row*) match it.
// over the near-black ground (~1.5x its brightest: the lit top, the light at the sides), its edge (QWL_HEX_BOX_RIM) crisp on it
#define QWL_HEX_BOX       0x202127
#define QWL_HEX_BOX_RIM   0x36373e                 // ...its 1px edge (UI_Box; the baked boxes too)
#define QWL_HEX_BOX_HOT   0x2e2f36                 // ...under the pointer
#define QWL_HEX_BOX_TOP   0x27282e                 // ...a step lighter: a heading band, a raised card
#define COL_ROW           QWL_RGB(QWL_HEX_BOX, 255)
#define COL_ROW_HOT       QWL_RGB(QWL_HEX_BOX_HOT, 255)
#define COL_ROW_TOP       QWL_RGB(QWL_HEX_BOX_TOP, 255)
#define COL_ROW_ME        QWL_RGB(0x2e1a17, 255)   // ...yours (warm: the accent's)
#define COL_ROW_SORT      QWL_RGB(0x33241f, 255)   // ...the column a table's sorted by, down its rows
#define COL_BOX_RIM       QWL_RGB(QWL_HEX_BOX_RIM, 255)
#define QWL_HEX_DANGER    0x5a1824                 // a danger button's fill (BTN_DANGER): the loss red deep in the dark, on any box...
#define QWL_HEX_DANGER_HOT 0x7c1f30                // ...lighter under the pointer
#define COL_LOSS_DEEP     QWL_RGB(QWL_HEX_DANGER_HOT, 255)   // the loss red deep enough for white on it (COL_WIN_DEEP's kin)
#define COL_WELL          QWL_RGB(0x141519, 255)   // a well in a box, darker than it: a player's slip, a bar's groove
#define COL_GROOVE        QWL_RGB(0x2a2b31, 255)   // a bar's groove on a well
#define COL_PILL          QWL_RGB(0x101117, 255)   // a count's dark pill on a tile or a card (PLAY: who's searching)
#define COL_QWLR_GOLD     QWL_RGB(0xf0a92c, 255)   // a 2.00+ rating's pill: its warm wash...
#define COL_QWLR_GOLD_HI  QWL_RGB(0xffd65c, 255)   // ...and the bright gold over it
// A match's two sides where no clan kit says otherwise (the web's matchmaking
// red / blue; 0: no side): their light — text, dots, bars — and their swatch,
// a scoreboard's frag box (qwl_mapshot.c's SideLightOf / SideSwatchOf).
#define QWL_HEX_SIDE_NONE   0x8a8a8a
#define QWL_HEX_SIDE1       0xff5a5a
#define QWL_HEX_SIDE2       0x6f6fff
#define QWL_HEX_SWATCH_NONE 0x45454f
#define QWL_HEX_SWATCH1     0x600000
#define QWL_HEX_SWATCH2     0x363692
// The matchmaking flow (match/). Its modals' band (Overwatch's), lighter than
// what's on it, the strip under it a step darker, a card on the band sunk
// into it; a phase you play's band (the vote): a deep cyan.
#define COL_MODAL_BAND      QWL_RGB(0x20222c, 255)
#define COL_MODAL_STRIP     QWL_RGB(0x16171e, 255)
#define COL_MODAL_CARD      QWL_RGB(0x101117, 255)
#define QWL_HEX_PHASE       0x1584c4
// ...a map card's frame (the lobby's, the room's): its band as it is, under
// the pointer, banned by you; a pick / ban button white, grey with none left
#define COL_BEZEL           QWL_RGB(0x3a3f52, 255)
#define COL_BEZEL_HOT       QWL_RGB(0x5c6380, 255)
#define COL_BEZEL_BANNED    QWL_RGB(0x7a2a32, 255)
#define COL_VOTE_BTN        QWL_RGB(0xdcdde3, 255)
#define COL_VOTE_BTN_OFF    QWL_RGB(0x6c6f7b, 255)
// ...the modes' colours (PLAY's tiles; 1on1's: the accent), a mode's art
// still and grey (its plate's slate)
#define QWL_HEX_MODE_AIM    0x2fb8e0
#define QWL_HEX_MODE_2ON2   0x3fbf6a
#define QWL_HEX_MODE_4ON4   0x8a6cf5
#define QWL_HEX_MODE_4ON4X  0xe8a530
#define COL_MODE_IDLE       QWL_RGB(0x50586e, 255)
// ...its light: the blast (VS's, a score's) — its jet, its flash, its flare,
// the ring going out, a spark cooling; a map drawn landing (the reveal) —
// its broad beams' warmth, its thin ones white-hot, an ember cooling
#define COL_BLAST_JET       QWL_RGB(0xffcf80, 255)
#define COL_BLAST_FLASH     QWL_RGB(0xfff1d0, 255)
#define COL_BLAST_FLARE     QWL_RGB(0xffd9a0, 255)
#define COL_BLAST_RING      QWL_RGB(0xffe0b0, 255)
#define COL_BLAST_SPARK     QWL_RGB(0xffc070, 255)
#define COL_DRAWN_WARM      QWL_RGB(0xffb050, 255)
#define COL_DRAWN_HOT       QWL_RGB(0xffe6b0, 255)
#define COL_DRAWN_EMBER     QWL_RGB(0xffa040, 255)
// ...the orb (PLAY's intro to it): its charge's blue (its glow, its arcs, a
// teleport's light; the in-game orb's light, qwl_orb.c), a telefrag's bits
#define COL_ORB             QWL_RGB(0xa8d4ff, 255)
#define COL_GIB             QWL_RGB(0xb3200f, 255)
// ...a map's scoreboard: its header bar light, the columns' names dark; the
// pickups as Quake colours them (red armour and pent, yellow armour and ring
// the same)
#define COL_SB_HEAD         QWL_RGB(0xdfe3ea, 255)
#define QWL_HEX_SB_INK      0x2a2d36
#define QWL_HEX_ITEM_RED    0xff5a4a
#define QWL_HEX_ITEM_YELLOW 0xffd24a
#define QWL_HEX_ITEM_GREEN  0x5ed36b
#define QWL_HEX_ITEM_MEGA   0x7cc8ff
#define QWL_HEX_ITEM_QUAD   0x4aa8ff
// ...the pickups' light on PROFILE > STATISTICS' item tiles (red armour and
// pent the same; the mega's white)
#define QWL_HEX_ITEM_GLOW_RED    0xff2e43
#define QWL_HEX_ITEM_GLOW_YELLOW 0xf5c542
#define QWL_HEX_ITEM_GLOW_GREEN  0x34d977
#define QWL_HEX_ITEM_GLOW_QUAD   0x4aa3ff
#define QWL_HEX_ITEM_GLOW_RING   0xe6b44d
// ...the progression's empty feat slot, its bar's groove
#define COL_FEAT_SLOT       QWL_RGB(0x1d1f28, 255)
// art tints
#define COL_SUBDUED       QWL_RGB(0x8c8c8c, 255)  // multiplied over art: its colour toned down, still opaque
#define COL_UNRANKED      QWL_RGB(0x8c8c8c, 255)  // unranked in a mode: its tiles' plain grey
#define COL_IMPACT        QWL_RGB(0xe11d2a, 255)  // a hit landing: the red flash over a figure
#define QWL_RADIUS_SOFT   4.0f   // a card's corner (rows, dropdowns): soft, barely rounded
// a dropdown (UI_Dropdown): a dark box, its list a darker panel, the one
// picked or under the pointer a light pill with dark caps (Overwatch's)
#define HEX_DROP          0x272833
#define HEX_DROP_HOT      0x31323f
#define HEX_DROP_PILL     0xe9e9ef
#define HEX_DROP_INK      0x14151b
#define COL_DROP_MENU     QWL_RGB(0x18191f, 255)
#define COL_DROP_PILL     QWL_RGB(HEX_DROP_PILL, 255)
#define COL_DROP_INK      QWL_RGB(HEX_DROP_INK, 255)
#define COL_NAVBAR        QWL_RGB(QWL_HEX_NAVBAR, 255)
#define COL_HOLE          QWL_RGB(QWL_HEX_HOLE, 255)
// The animated hex frames' light (qwl_frames.c): OVERLOAD's red and the pale
// pink its shards are born in, MOLTEN's gold and its pale gold.
#define QWL_HEX_OVERLOAD      0xd01a28
#define QWL_HEX_OVERLOAD_PALE 0xff9aa2
#define QWL_HEX_MOLTEN        0xffa236
// HOME: a tile's ground under its art, the art dimmed to this till the
// pointer's on it.
#define QWL_HEX_TILE          0x15171d
#define QWL_HEX_TILE_DIM      0x9a9aa2
// A clan's page: its band; the online share's unlit segments.
#define QWL_HEX_CLAN_BAND     0x14151c
#define QWL_HEX_CLAN_SEG      0x3a3d48
// The MATCH REPORT's table: a column's own colour (its head, a figure that led)
#define QWL_HEX_MR_YA         0xf5c542
#define QWL_HEX_MR_RA         0xff4d4d
#define QWL_HEX_MR_MH         0x6aa8ff
#define QWL_HEX_MR_RLT        0x37d6e6
#define QWL_HEX_MR_RLK        0xe879f9
#define QWL_HEX_MR_RLD        0xa78bfa
#define QWL_HEX_MR_QUAD       0x4aa3ff
#define QWL_HEX_MR_PENT       0xff2e43
#define QWL_HEX_MR_RING       0xe6b44d
// A tournament's own light, picked from its slug (TourHue): ember, frost,
// venom, royal, gold, crimson
#define QWL_HEX_TOUR_EMBER    0xff4a26
#define QWL_HEX_TOUR_FROST    0x3ba9ff
#define QWL_HEX_TOUR_VENOM    0x37d67a
#define QWL_HEX_TOUR_ROYAL    0xa855f7
#define QWL_HEX_TOUR_GOLD     0xf5b21a
#define QWL_HEX_TOUR_CRIMSON  0xe0245e
#define QWL_HEX_MOLTEN_PALE   0xffe0a8

#endif

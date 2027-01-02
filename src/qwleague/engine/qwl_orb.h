/*
Orb mode's orb (KTX's k_orb), seen in the game. KTX sends the orb as
progs/s_light.spr with EF_RED | EF_GREEN | EF_BLUE, which every ezQuake draws as
a plain white light; the QWLeague client draws instead a crackling white ball
of charge: a white sphere with thin arcs of electricity spinning round it,
bolts that strike nearby surfaces and spark, a flickering white light the size
of a rocket's, its hum kept on it, and the picture round it bent as through a
shimmering lens (qwl_warp.c). No trail: it is drawn afresh where the orb is
each frame, so a flying orb stays a ball. When a stuck orb runs out it bursts,
in a crackle of bolts and a ring that bends the picture as it runs out, with
its own sound. A player's teleport to their orb is made plain at both ends,
for whoever's watching to play on: where they left, the room lit, the picture
twisted shut and left shaking, bolts drawn in and their shape left standing in
light for a second; where they land, they're beamed in: a thin pillar of
lightning struck down onto them, light run up through their body, a ring over
the floor, the picture bulged out once. The landing is for the others: the
one who landed sees none of it, the teleport's own fog neither.

KTX tells the local player's client its own orb's state on every change
("//qwl orb <ready in> <cooldown> <out> <left> <life>", or "//qwl orb off"):
kept here for the HUD's "orb" element (qwl_orb_hud.c). The demo, and so QTV,
where spectators watch, has every player's instead, their slot first
("//qwl orbof <slot> ...", on every change and every 2 s): there the HUD
shows the tracked player's.

`qwl_orb_mock teleport|arrive|burst` plays the teleport's leaving, its landing
or the burst in front of the eye, to look at them without a second player.

Main thread only: from CL_LinkPacketEntities, CL_ParseTEnt, the stufftext parse,
the HUD and the console.
*/
#ifndef QWL_ORB_H
#define QWL_ORB_H

// Where the local player's orb is.
enum { QWL_ORB_NONE, QWL_ORB_FLYING, QWL_ORB_STUCK };

// An orb, for the HUD. Plain data.
typedef struct qwl_orb_hud_s {
	float ready_in;   // seconds till it can be thrown again; 0: it can
	float cooldown;   // the whole cooldown, seconds (0: none)
	int   out;        // QWL_ORB_*
	float left;       // stuck: seconds till it bursts
	float life;       // a stuck orb's whole life, seconds (0: none)
} qwl_orb_hud_t;

// "//qwl orb " told by KTX: args, the rest of the line (any bytes). A line
// not understood, or "off", turns the HUD off.
void QWL_Orb_Tell(const char *args);

// "//qwl orbof " in a demo or QTV: args, a player's slot (0..MAX_CLIENTS-1)
// and then the rest as QWL_Orb_Tell's, kept for that player. Any bytes: no
// slot, or one out of range, keeps nothing.
void QWL_Orb_TellOf(const char *args);

// The local player's orb now (in a demo or QTV, the tracked player's), into
// hud; false (hud zeroed) when there's none to show: orb mode's off, nothing
// told on this server and map, not in a game, the intermission, or no one
// tracked.
qbool QWL_Orb_Hud(qwl_orb_hud_t *hud);

// Registers the HUD's "orb" element (qwl_orb_hud.c): the orb's badge, placed
// and scaled like any other (hud_orb_*). Once, from HUD_Init.
void QWL_Orb_HudInit(void);

// ...that element alone, over the classic status bar (scr_newhud 0: HUD_Draw
// draws no other), where its hud_orb_* still place it.
void QWL_Orb_HudClassic(void);

// Registers qwl_orb_mock. Once, at start (QWL_Host_Init).
void QWL_Orb_Init(void);

// Is this packet entity an orb? state's model index may be anything the server sent.
qbool QWL_Orb_Is(const entity_state_t *state);

// Light, charge and sound for an orb this frame, at origin (its lerped position);
// state passed QWL_Orb_Is. True when the charge was drawn in QMB particles and the
// caller is to skip the sprite; false (no QMB, or ORB_SLOTS full) leaves the sprite.
qbool QWL_Orb_Link(const entity_state_t *state, vec3_t origin);

// A blob explosion (TE_TAREXPLOSION) at pos: if an orb was just seen there, it is
// that orb's burst (KTX's, as it runs out stuck), drawn here as electricity - a
// white flash, shockwaves, bolts thrown to the walls round it, sparks, and its own
// sound (qwl/orb_burst.wav) - and true;
// false (no orb there, or no QMB) leaves the caller its blob explosion.
qbool QWL_Orb_Burst(vec3_t pos);

// A teleport fog (TE_TELEPORT) at pos. When it is the landing of a player's
// teleport to their orb (beside an orb seen lately, just after another fog),
// the fog before it is where they left: that gets its vanishing, and this its
// landing, drawn in the fog's place - true: the caller draws no fog (the eye's
// own player's landing: nothing at all, it's for the others). False: any other
// fog (the leaving's among them), or no QMB: the caller draws it as ever.
qbool QWL_Orb_Teleport(vec3_t pos);

#endif

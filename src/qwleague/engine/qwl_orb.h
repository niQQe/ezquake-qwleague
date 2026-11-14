/*
Orb mode's orb (KTX's k_orb), seen in the game. KTX sends the orb as
progs/s_light.spr with EF_RED | EF_GREEN | EF_BLUE, which every ezQuake draws as
a plain white light; the QWLeague client draws instead a crackling white ball
of charge: a white sphere with thin arcs of electricity spinning round it,
bolts that strike nearby surfaces and spark, a flickering white light the size
of a rocket's, and its hum kept on it. No trail: it is drawn afresh where the
orb is each frame, so a flying orb stays a ball. When a stuck orb runs out it
bursts, in a crackle of bolts, with its own sound.

Main thread only, from CL_LinkPacketEntities and CL_ParseTEnt.
*/
#ifndef QWL_ORB_H
#define QWL_ORB_H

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

#endif

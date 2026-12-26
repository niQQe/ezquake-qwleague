# ezQuake's effect images

The four images ezQuake's particle effects (QMB, `src/r_particles_qmb.c`)
are drawn from. Any one missing and the whole system stays off: trails and
explosions fall back to the old pixel particles, the styles made of it to the
plain ones, and the orb to its sprite.

Both packages ship them as `id1/ezquake-effects.pk3`, in the Quake we ship:
searched under everything of the player's, so their own replace these.

From https://github.com/QW-Group/ezquake-media, `game/textures`, at
c2406ea3, unchanged. Its `copyrights.txt` lists the author and the licence
of all four as unknown; ezQuake has distributed them since 2006. Shipping
them anyway was decided on 2026-12-26. Should anyone claim them, take
`misc/effects` out of the packages and pin again.

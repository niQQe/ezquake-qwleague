# ezQuake's charsets

The two charsets every ezQuake install has had, for the console and the
HUD's text (`gl_consolefont`, `src/r_draw_charset.c`): povo5 (by Povohat,
ezQuake's default) and moondid2 (by Moon[Drunk]). They came in ezQuake's
own `base.pk3`, which our packages don't ship, so a fresh install had only
the "original" charset (Quake's, from `pak0.pak`) and ours.

Both packages ship them as `id1/ezquake-charsets.pk3`, in the Quake we ship:
searched under everything of the player's, so their own replace these.

From https://github.com/QW-Group/ezquake-media, `game/textures/charsets`, at
c2406ea3, unchanged. Its `copyrights.txt` names the authors and lists the
licence of both as unknown; ezQuake has distributed them since 2007. Shipping
them anyway was decided on 2026-12-28. Should anyone claim them, take
`misc/charsets` out of the packages and pin again.

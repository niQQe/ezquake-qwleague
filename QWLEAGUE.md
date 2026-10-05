# QWLeague client

A fork of [ezQuake](https://github.com/QW-Group/ezquake-source) that opens on a
QWLeague start screen instead of the stock main menu. This is the **mock
stage**: layout, navigation and the queue flow are real, every number on
screen comes from static tables in `src/menu_qwleague.c`. Nothing talks to the
brain yet.

## What is in the fork

| Path | What |
|---|---|
| `src/menu_qwleague.c` / `.h` | The start screen, laid out like the web app: the left nav (LeftNav.svelte), a main panel with the /play page — ladder plaque, identity card, region, solo/premade mode grid, queue panel — plus LADDER, SHOP and PROFILE pages inside the same panel. Signed out it is the full-screen sign-in. New menu state `m_qwleague`. |
| `src/qwl_api.c` / `.h` | Brain client: sign-in (email + password, or Google / Discord via the browser loopback hand-off), the saved session, `/api/me`. Everything runs on worker threads; the screen polls snapshots. |
| `src/menu_qwleague_font.h` | Generated advance tables for the two UI fonts. |
| `tools/qwl_charset.py` | Bakes the UI fonts: IBM Plex Sans (body, charset slot 0) and Saira Condensed (display, slot 0xE1) as 16x16 charset PNGs plus the header above. |
| `tools/qwl_assets.py` | Bakes the art from the web app's `static/` into `gfx/qwl/*.png`: mode cards with rounded corners and a bottom fade, identity and invite cards, the dimmed matchmaking backdrop, glows, nine-slice rounded panels. |
| `gfx/qwl/icon-*.png`, `tile-*.png`, `tier-*.png`, `logo-mark.png`, `card-cover-tall.png`, `flag-se.png` | The /play redesign's assets (2026-10-03): nav icons rendered from LeftNav.svelte's SVGs through headless Chrome, landscape mode tiles, the rank-tier badges, the nav logo. Baked ad hoc; fold into `qwl_assets.py` when it next changes. |
| `src/menu.c`, `src/menu.h`, `src/host.c` | Wiring: draw/key/mouse dispatch, `togglemenu` opens the QWLeague screen when disconnected, startup lands on it. |

Everything else is upstream ezQuake, unchanged.

## UI framework (`src/qwl_ui.c` / `.h`)

Everything QWLeague-styled is drawn through one small immediate-mode layer.
Use it for new screens; the remaining pages still call a legacy shim set at
the top of `menu_qwleague.c` until they are rebuilt.

- **Canvas.** A virtual screen `CH` units tall (`720 / qwl_ui_scale`), `CW`
  wide for the window's aspect. `UI_BeginFrame()` / `UI_EndFrame()` bracket a
  frame; widgets register hit regions with an int id while drawing and the
  frame resolves `UI_Hover()`.
- **Tokens.** `qwl_theme.h` is generated from the web app's `@theme` block
  (`tools/qwl_theme.py`), so `COL_*` are the website's colours. Spacing `SP_*`
  and type `TS_*` scales live in `qwl_ui.h`.
- **Layout.** `qwl_rect_t` plus `RInset`, `RCentered`, `RCutLeft/Right/Top/Bottom`
  (take a slice, keep the rest), `RCol`, `RCell`. A row is three cuts, not
  arithmetic.
- **Text.** `UI_TextBox(rect, style, halign, valign, str)` places text by real
  font metrics — the charset baker measures cap top and baseline
  (`menu_qwleague_font.h`) — so `VA_MIDDLE` centres caps exactly. Styles:
  `TBody`, `TLabel` (tracked caps), `THead`, or `TS(...)`.
- **Widgets.** `UI_Panel` (raised / sunken / ghost / ink — borderless: surfaces separate by tone, never outlines; accent rims only mark state like selected / focused / live), `UI_Button`
  (rounded gradient plate + glow + centred label), `UI_Pill`, `UI_Kicker`,
  `UI_Stat`, `UI_SectionLabel`.
- **Pictures.** `UI_Pic` (stretched), `UI_NineSlice` (rounded panels from a
  96px square), `UI_Plate` (a shape that carries its own shadow margin).

Components draw a whole piece of the web app from data, so a page only
fills in a struct: `UI_ProfileCard(rect, &(qwl_card_t){ name, avatar, cover,
online })` is the web's ProfileCard (cover art at 3:4, ringed portrait, name).
Rings around portraits are baked pics (`avatar-ring*`) drawn in the portrait's
own box, never `UI_Circle`, which lands a little off the sprite.

## Assets and the dev loop

| Tool | What |
|---|---|
| `tools/qwl_assets.py` | The single manifest of every `gfx/qwl` picture: plates, nine-slices, blooms, ground, mode tiles, tier badges. `--scale 2` (default) is sharp to 1440p, `3` at 4K. ~3 s for all. |
| animations | The web's living covers/frames are AVIF sequences. `anim_sheet()` in qwl_assets.py decodes them (PIL), keeps ≤20 fps / ≤96 frames, packs a sprite sheet ≤2048 px and records frames/cols/fps in `src/qwl_anims.h`; `UI_Anim()` plays it. WebP stills are plain `copy()`. |
| tier aura | Diamond and up, after the web's rankAura.ts: hollow halo, ray fan (baked rotation frames), sheen masked to the medallion (baked frames), glints, motes. `Draw_TierBadge()`. |
| `tools/qwl_icons.mjs` | Renders the web app's SVG icons (LeftNav.svelte + extras) and the nav logo through headless Chrome. |
| `tools/qwl_charset.py` | Bakes the two UI fonts and their advance tables + metrics; `--metrics <gamedir>` re-measures existing charsets. |
| `tools/qwl_theme.py` | `app.css` tokens -> `src/qwl_theme.h`. |
| `tools/qwl_dev.sh` | `theme icons assets build install package shot hot watch` — any subset, in order. `shot` runs the client with `qwl_autoshot` and collects the screenshots. |

In the client, `qwl_reload` re-reads `gfx/qwl` after a re-bake without a
restart. Adding a source file to `CMakeLists.txt` makes vcpkg rebuild its
ports (~25 min on this box, binary caching is off); editing existing files
is a ~1 minute rebuild.

## Live UI reload

UI work doesn't need a rebuild-and-restart: the dev client reloads the UI
code while it runs.

```sh
tools/qwl_dev.sh hot     # build + start the dev client (fullscreen, keeps drawing when unfocused)
tools/qwl_dev.sh watch   # leave running; save a UI file -> live in ~1.5 s
```

- `ezquake-hot.exe` is the client without `menu_qwleague.c` / `qwl_ui.c`;
  those build into `qwl_ui.dll` beside it. `src/qwl_hot.c` checks the DLL
  twice a second and, on a new build, saves the screen's state, swaps the
  DLL and restores it (`Menu_QWLeague_Persist` — page, mode, carousel slide,
  queue state). A build that fails to compile leaves the last good UI up.
- Cvars and console commands belong to the exe (`src/qwl_host.c`): the engine
  keeps pointers to them and only takes commands during startup. A new cvar
  or command goes there, plus a branch in `Menu_QWLeague_Command`.
- Changes outside the UI files (engine, `qwl_api.c`, `qwl_host.c`) still need
  `tools/qwl_dev.sh hot` again (close the dev client first).
- `watch` compiles from a mirror under `~/.cache/qwl-hot`: reading headers
  over `/mnt/d` makes the same build take 4-6 s.
- Release builds are unchanged: the UI is linked in, there is no DLL, and
  the dev targets are excluded from the default build. The dev exe is built
  without LTO (LTO drops functions the DLL calls) and must not be shipped.
- Art still reloads with `qwl_reload` after `tools/qwl_dev.sh assets`.

## Cvars and commands

| Name | Default | Meaning |
|---|---|---|
| `qwl_startui` | `1` | Open the QWLeague screen at startup and on `togglemenu` while disconnected. `0` restores stock behaviour. |
| `qwl_font` | `qwleague` | Charset image (`textures/charsets/<name>.png`) switched to when the screen first opens. Also becomes the console font. |
| `qwl_autoshot` | `0` | Dev: walk every screen, write `qwl_*.png` screenshots into the gamedir, quit. |
| `menu_qwleague` | | Open the screen. |
| `qwl_tab play\|ladder\|shop\|profile` | | Switch page (scripting). |
| `qwl_mock idle\|search\|found\|ready\|connecting` | | Force a queue state (scripting). |
| `qwl_debug` | | Print the dimensions the layout is derived from. |
| `qwl_ui_scale` | `0.78` | UI size; smaller values shrink everything and open the layout up. |
| `qwl_reload` | | Re-read `gfx/qwl` pictures after a re-bake. |
| `qwl_promo_time` / `qwl_page_time` | `-1` | Dev: freeze the home carousel / page transition at N seconds in (for screenshots). |
| `qwl_tier_preview` | | Show another tier (`diamond`, `master`, `grandmaster`, `challenger`, ...) — for checking the aura. Empty = the account's own. |
| `qwl_login <email> <password>` | | Sign in (console twin of the card on PLAY). |
| `qwl_oauth google\|discord` | | Sign in through the browser. |
| `qwl_logout` | | Revoke the session and forget it. |
| `qwl_whoami` | | Print who is signed in and against which host. |

Keys on the screen: `ENTER`/`SPACE` find match / ready, `1 2 3` pick mode,
arrows move, `TAB` next page, `BACKSPACE` cancel queue, `ESC` console. Mouse
works everywhere.

## Signing in

Signed out, PLAY shows a sign-in card instead of the line-up: Google, Discord,
or email + password. The session is the website's (`qwl_session` + `qwl_csrf`
cookies) and is kept in `<basedir>/qwleague_session.json`, so the client stays
signed in between runs. The launcher can also hand a session over in the
environment (`QWL_API`, `QWL_SESSION`, `QWL_CSRF`), which wins over the file.
`QWL_API` picks the host (default `https://qwleague.com`; `http://localhost:5173`
for `./run-local.sh`). Google / Discord need the backend's loopback hand-off
(`services/launcher_auth.py`) deployed on that host.

## Running it

The client needs `id1/pak0.pak` (shareware is enough) next to it, plus the
`qw/` folder from `dist/qwleague/` (fonts under `textures/charsets`, art under
`gfx/qwl`). The Windows package ships the exe and that folder; drop them into
an existing Quake folder.

## Building

Linux, dynamic:

```sh
mkdir build-linux && cd build-linux
cmake .. -G Ninja -DCMAKE_BUILD_TYPE=Release -DENABLE_LTO=OFF && ninja
```

Windows, cross-compiled from Linux with the repo's vcpkg preset (static, no
DLLs):

```sh
cmake --preset mingw64-x64-cross
cmake --build --preset mingw64-x64-cross-release
```

Regenerate fonts and art (the TTFs are not in the repo; Google Fonts has both):

```sh
python3 tools/qwl_charset.py IBMPlexSans-Medium.ttf SairaCondensed-ExtraBold.ttf run/qw
python3 tools/qwl_assets.py ../qwleague/frontend/static run/qw
```

The engine's 2D API has no clipping, gradients or tinting, so anything rounded
or faded is baked into a PNG: `rr-*.png` / `rim-*.png` are 96px rounded
squares drawn as nine-slices, cards carry their own corners and fade.

## Screenshots

`qwl_autoshot 1` produces one PNG per screen. On WSLg the GL read-back only
works with `LIBGL_ALWAYS_SOFTWARE=1`.

## Next

Replace the `qwl_mock_*` tables with brain calls: `/api/queue/join`, session
state over SSE, ladder and profile reads, the shop catalogue. Then `connect` on
match found, with the signed-in player's token.

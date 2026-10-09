# QWLeague client

A fork of [ezQuake](https://github.com/QW-Group/ezquake-source) that opens on a
QWLeague start screen instead of the stock main menu: the website's pages
(home, play, ladder, shop, profile, clans, clips, tournaments, match reports)
drawn in the engine, on live data from the QWLeague API. Matchmaking itself
(the PLAY queue) is still mocked.

## What is in the fork

| Path | What |
|---|---|
| `src/qwleague/screen/qwl_screen.c` / `.h` | The screen's core: entry points for the engine (`m_qwleague`), page routing and transitions, input dispatch, console commands, live-reload state, the screenshot pass. Holds no page of its own. |
| `src/qwl_page_*.c` | One page each (signin, home, play, ladder, shop, profile, clips, match, clans, replay, tourn, settings): its state, drawing, input and commands behind a `qwl_page_t`. See *Screen architecture*. |
| `src/qwleague/pages/qwl_page_profile_custom.c` | The profile's CUSTOMIZATION tab (your owned portraits, covers, frames; equip), behind a small interface the profile page calls. |
| `src/qwleague/pages/qwl_page_profile_relics.c` | The profile's RELICS tab, a trophy room filling the screen (the header steps aside): the relic picked on a lit dais (drag to turn / tilt, wheel to zoom, double-click resets), the rest on side plinths, what it is to the left. `Draw_RelicObject` is the one place a relic is drawn: its live 3D model, else its picture. |
| `src/qwleague/screen/qwl_menu_shell.c`, `src/qwleague/screen/qwl_menu_common.c`, `src/qwleague/screen/qwl_menu.h` | The shell (backdrop, top bar, footer), helpers the pages share (panels, clocks, tiers, flags, colours), and the internal header they all include. |
| `src/qwleague/ui/qwl_ui.c` / `.h`, `src/qwleague/ui/qwl_widgets.c` | The UI framework and the shared widgets (below). |
| `src/qwleague/ui/qwl_fx.c` / `.h` | Particles: immediate-mode emitters keyed by id over one shared pool, recipes in the emitter's size units, drawn as light (additive) or solid, spun. |
| `src/qwleague/ui/qwl_frames.c` | The animated hex portrait frames (Overload, Molten): layers baked by `tools/qwl_assets.py` (`hexframe-*`, `hexlive-*` flipbooks, `hexhero-*` cut-outs) composed back to front, plus their shards. `qwl_fxlab 1` shows them; `qwl_hexframe 1` puts Overload on your own profile (dev). |
| `src/qwleague/engine/qwl_api.c` / `.h` | API client: sign-in (email + password, or Google / Discord via the browser loopback hand-off), the saved session, and every read the pages show. Requests run on a pool of four worker threads over one shared curl connection cache; the screen polls snapshots. |
| `src/qwleague/engine/qwl_clip.c`, `qwl_picload.c`, `qwl_stream.c`, `qwl_text.c` | Engine side: clip / demo replays (download, missing-asset fetch, playback), background picture decoding, animated covers, FreeType text atlases. |
| `src/qwleague/engine/qwl_model3d.c` / `.h`, `src/glsl/qwl_model.*.glsl` | Engine side: live 3D models for the UI (*3D models* below). |
| `src/qwleague/generated/qwl_font.h` | Generated advance tables for the two UI fonts. |
| `tools/qwl_charset.py` | Bakes the UI fonts: IBM Plex Sans (body, charset slot 0) and Saira Condensed (display, slot 0xE1) as 16x16 charset PNGs plus the header above. |
| `tools/qwl_assets.py` | Bakes the art from the web app's `static/` into `gfx/qwl/*.png`: mode cards with rounded corners and a bottom fade, identity and invite cards, the dimmed matchmaking backdrop, glows, nine-slice rounded panels. |
| `gfx/qwl/icon-*.png`, `tile-*.png`, `tier-*.png`, `logo-mark.png`, `card-cover-tall.png`, `flag-se.png` | The /play redesign's assets (2026-10-03): nav icons rendered from LeftNav.svelte's SVGs through headless Chrome, landscape mode tiles, the rank-tier badges, the nav logo. Baked ad hoc; fold into `qwl_assets.py` when it next changes. |
| `src/menu.c`, `src/menu.h`, `src/host.c` | Wiring: draw/key/mouse dispatch, `togglemenu` opens the QWLeague screen when disconnected, startup lands on it. |

Everything else is upstream ezQuake, unchanged.

## UI framework (`src/qwleague/ui/qwl_ui.c` / `.h`)

Everything QWLeague-styled is drawn through one small immediate-mode layer.
A few older call shapes (`Fill`, `Text`, `NineSlice` ...) remain in
`qwl_menu_common.c` as thin wrappers; new code calls `UI_*` directly.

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
  (`qwl_font.h`) — so `VA_MIDDLE` centres caps exactly. Styles:
  `TBody`, `TLabel` (tracked caps), `THead`, or `TS(...)`.
- **Widgets.** `UI_Panel` (raised / sunken / ghost / ink — borderless: surfaces separate by tone, never outlines; accent rims only mark state like selected / focused / live), `UI_Button`
  (rounded gradient plate + glow + centred label), `UI_Pill`, `UI_Kicker`,
  `UI_Stat`, `UI_SectionLabel`.
- **Shared widgets** (`qwl_widgets.c`): a page's tabs are never its own
  (they're the shell's: `subnav` / `topnav`), `UI_Chips` (a wash that glides), `qwl_glide_t` for any other moving
  indicator, `qwl_scroll_t` for scrolled views, `UI_ProgressSweep`,
  `UI_LivePulse`. Rules over dark surfaces come in three weights:
  `COL_RULE_FAINT`, `COL_RULE`, `COL_RULE_STRONG`. Reach for these before
  drawing a tab bar or a hairline by hand.
- **Pictures.** `UI_Pic` (stretched), `UI_NineSlice` (rounded panels from a
  96px square), `UI_Plate` (a shape that carries its own shadow margin).

Components draw a whole piece of the web app from data, so a page only
fills in a struct: `UI_ProfileCard(rect, &(qwl_card_t){ name, avatar, cover,
online })` is the web's ProfileCard (cover art at 3:4, ringed portrait, name).
Rings around portraits are baked pics (`avatar-ring*`) drawn in the portrait's
own box, never `UI_Circle`, which lands a little off the sprite.

## Screen architecture

`qwl_screen.c` routes; pages do the work. Each page file ends with its
`qwl_page_t`, a table of hooks the core calls (any may be NULL):

| Hook | Called |
|---|---|
| `draw(dt)` | every frame while it's the page |
| `enter()` | arriving from another page: start over (first tab, top of the scroll) |
| `nav()` | its nav item clicked while already there (e.g. back to the tournament list); true = handled |
| `click(id)` | one of its regions clicked |
| `key(key, unichar)` | a key, before the screen's own handling; true = used |
| `scroll` | not a function: a pointer to its `qwl_scroll_t`; wheel, arrows and page keys move it |
| `hover(id)` | a region under the pointer: prefetch what clicking it would open |
| `prefetch()` | its nav item hovered, or sign-in: fetch its data ahead of the first visit |
| `command(name)` | a console command (args in `Cmd_Argv`); true = it was this page's |
| `mouse(ms)` | raw pointer events (settings' slider drag) |
| `persist(p)` | `PERSIST(p, var)` each piece of state that survives a live reload |
| `subnav` | not a function: its own tabs on the sub-bar, declared (`qwl_navtabs_t`: `label(i)`, count, `selected()`, `pick(i)`) |
| `topnav` | ...or its tabs in the top bar, in place of the nav (same type); needs `back` |
| `back()` | out of a place stepped into: the top bar's back and ESC |

Navigation chrome is the shell's, never a page's. The top bar is drawn by
`qwl_menu_shell.c`, and so are a page's own tabs, in one of Overwatch's two
places:

- **`subnav`** — a main section's views (Ladder's modes, Schedule's kinds):
  the sub-bar under the top bar, the nav staying up. The page lays its
  content out from `SUBNAV_BOTTOM`; content scrolled under the bar fades out
  (`Draw_BackdropFade`).
- **`topnav`** — a place stepped into (a profile): its tabs take the top bar
  over, the nav and PLAY giving way to a back chevron (the page's `back`,
  ESC too). It's left by back, not by the nav; the account cluster stays.

The core owns the click ids (`HIT_SUBNAV0..`, `HIT_TOPNAV0..`, `HIT_BACK`)
and hands a pick back to the page, which sounds it. Every nav item is a
`UI_NavCell` (hover wash, the open one filled and bordered, a press turning
white to orange); the tab rows (`UI_SubNav`, `UI_NavTabs`) arrive one tab
after another when they change. Your profile isn't in the nav: the avatar
opens it.

Click ids: the screen keeps a handful (`HIT_TAB0 + page`, top bar, footer,
a modal's backdrop). Each page numbers its regions from its own base
(`QWL_HITS_LADDER` ...) in an enum in its own file, so ids never clash and no
other file needs them. Clip cards and the replay hand-off modal appear on
several pages and handle their own clicks (`Clips_Click`).

A new page: a `qwl_page_<name>.c` with a `TAB_*`, a `QWL_HITS_*` base and a
`page_<name>` table; register it in `pages[]` in `qwl_screen.c`, list the
file in `QWL_UI_SOURCES` and the `ezquake` sources in `CMakeLists.txt` and in
`UI_SRC` in `tools/qwl_dev.sh`. State the page alone uses stays `static`.

## Assets and the dev loop

| Tool | What |
|---|---|
| `tools/qwl_assets.py` | The single manifest of every `gfx/qwl` picture: plates, nine-slices, blooms, ground, mode tiles, tier badges. `--scale 2` (default) is sharp to 1440p, `3` at 4K. ~3 s for all. |
| animations | The web's living covers/frames are AVIF sequences. `anim_sheet()` in qwl_assets.py decodes them (PIL), keeps ≤20 fps / ≤96 frames, packs a sprite sheet ≤2048 px and records frames/cols/fps in `src/qwleague/generated/qwl_anims.h`; `UI_Anim()` plays it. WebP stills are plain `copy()`. |
| tier aura | Diamond and up, after the web's rankAura.ts: hollow halo, ray fan (baked rotation frames), sheen masked to the medallion (baked frames), glints, motes. `Draw_TierBadge()`. |
| `tools/qwl_icons.mjs` | Renders the web app's SVG icons (LeftNav.svelte + extras) and the nav logo through headless Chrome. |
| `tools/qwl_charset.py` | Bakes the two UI fonts and their advance tables + metrics; `--metrics <gamedir>` re-measures existing charsets. |
| `tools/qwl_theme.py` | `app.css` tokens -> `src/qwleague/generated/qwl_theme.h`. |
| `tools/qwl_dev.sh` | `theme icons assets build install package shot hot watch` — any subset, in order. `shot` runs the client with `qwl_autoshot` and collects the screenshots. |
| `tools/qwl_model3d.py` | A Meshy model -> a live UI 3D model (*3D models* below). |

In the client, `qwl_reload` re-reads `gfx/qwl` after a re-bake without a
restart. Adding a source file to `CMakeLists.txt` makes vcpkg rebuild its
ports (~25 min on this box, binary caching is off); editing existing files
is a ~1 minute rebuild.

## 3D models

The UI can draw a static model live, in 3D: the trophy room's relics turn,
tilt and zoom under the pointer. One call does it:

```c
// foot at (fx, fy), h canvas units tall, turned yaw / pitch degrees, zoom >= 1;
// false when it can't be drawn (classic renderer, no file): draw a picture instead
UI_Model(fx, fy, h, "progs/relics/beta-tester.md3", yaw, pitch, zoom, light, lit, alpha);
```

- **How.** The menu's draws are queued and flushed once a frame, so
  `qwl_model3d.c` renders each model when asked into an offscreen atlas
  (refilled every frame) and `UI_Model` queues that rect like any picture,
  with a floor reflection. Drawn at twice the screen's pixels for smooth
  edges; zoom narrows the camera, so close up stays sharp. The models are
  read from their `.md3` outside the engine's model cache: no map, the world
  renderer and the game's own models are untouched. Modern renderer only.
- **Engine side.** `qwl_model3d.c` / `.h` and its shader
  (`src/glsl/qwl_model.*.glsl`), plus one-line registrations the renderer's
  tables require, each marked `QWLeague 3D models`: the program and its
  uniforms (`r_program.h`, `gl_program.c`), the vertex buffer (`r_buffers.h`),
  vertex array (`r_vao.h`, `gl_state.c`), rendering state (`r_state.h`,
  `r_states.c`) and the offscreen framebuffer (`gl_framebuffer.c` / `.h`).
  Changing them needs the exe rebuilt (`tools/qwl_dev.sh hot`), not just the
  UI DLL.
- **Files.** A model is four files beside each other under `qw/progs/<dir>/`:
  `<name>.md3` (64 Quake units tall, foot at the origin), `<name>.png`
  (colour), `<name>_norm.png` (object-space normals) and `<name>_spec.png`
  (r metal, g roughness); the last two are optional. They're new files in a
  folder of their own: no game model is replaced. They ship in
  `dist/qwleague/qw/progs/`.
- **Adding one.** Generate it in Meshy, download the textured FBX zip, then

  ```sh
  tools/qwl_model3d.py ~/Downloads/<meshy>.zip <name>        # --dir relics --tris 150000 --size 2048
  ```

  Headless Blender (`tools/blender/qwl_model3d_build.py`) cuts the mesh to
  `--tris` triangles, bakes the full mesh's detail into the normal map, writes
  the maps and the MD3 (`tools/blender/qwl_md3.py`) into
  `D:\qwl-models\export\progs\<dir>\` and installs them into the game folder
  and `dist/`; the zip's files are kept in `D:\qwl-models\source\<dir>\<name>\`.
  ~15 s with a GPU. A relic then needs `model = true` in `relic_defs`
  (`qwl_page_profile_relics.c`); any other page calls `UI_Model`.
- **The look** comes from the colour texture; the shader adds a studio's
  light (key, fill, brighter from above), white highlights on smooth metal and
  keeps the texture's glows lit. `gl_picmip` / `gl_texturemode` don't apply.

## Live UI reload

UI work doesn't need a rebuild-and-restart: the dev client reloads the UI
code while it runs.

```sh
tools/qwl_dev.sh hot     # build + start the dev client (fullscreen, keeps drawing when unfocused)
tools/qwl_dev.sh watch   # leave running; save a UI file -> live in ~1.5 s
```

- `ezquake-hot.exe` is the client without the screen's files
  (`QWL_UI_SOURCES` in `CMakeLists.txt`: the core, pages, shell, common,
  `qwl_ui.c`, `qwl_widgets.c`); those build into `qwl_ui.dll` beside it. `src/qwleague/engine/qwl_hot.c` checks the DLL
  twice a second and, on a new build, saves the screen's state, swaps the
  DLL and restores it (`Menu_QWLeague_Persist` gathers each page's
  `persist` hook; a changed list of names / sizes starts fresh instead). A build that fails to compile leaves the last good UI up.
- Cvars and console commands belong to the exe (`src/qwleague/engine/qwl_host.c`): the engine
  keeps pointers to them and only takes commands during startup. A new cvar
  or command goes there; its page's `command` hook handles it.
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
| `qwl_tab <page>` | | Switch page: `home play ladder shop profile clans clips tournaments settings` (scripting). |
| `qwl_profile [name [tab]]` | | A player's profile (yours without a name), optionally a tab of it (0-6). |
| `qwl_match <id>` | | A match report. |
| `qwl_clan <n>` | | The clan directory's n-th clan. |
| `qwl_tour <slug> [tab]` | | A tournament, optionally a tab of it (0-4). |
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

`qwl_autoshot 1` walks the `autoshots[]` table in `qwl_screen.c` (every
page and sub-page), waiting on each until the API and the picture decoder
are idle, writes one PNG per screen and quits; `tools/qwl_dev.sh shot`
collects them. Diff a run against the last to check a refactor changed
nothing on screen. On WSLg the GL read-back only works with
`LIBGL_ALWAYS_SOFTWARE=1`.

## Next

Matchmaking: replace the mocked PLAY queue with `/api/queue/join` and session
state over SSE, then `connect` on match found with the signed-in player's
token.

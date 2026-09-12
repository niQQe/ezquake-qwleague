# QWLeague client

A fork of [ezQuake](https://github.com/QW-Group/ezquake-source) that opens on a
QWLeague start screen instead of the stock main menu. This is the **mock
stage**: layout, navigation and the queue flow are real, every number on
screen comes from static tables in `src/menu_qwleague.c`. Nothing talks to the
brain yet.

## What is in the fork

| Path | What |
|---|---|
| `src/menu_qwleague.c` / `.h` | The start screen: a top bar with PLAY as its centrepiece, then the /play page's mode art cards, party line-up and find-match flow; LADDER, SHOP and PROFILE pages. New menu state `m_qwleague`. |
| `src/menu_qwleague_font.h` | Generated advance tables for the two UI fonts. |
| `tools/qwl_charset.py` | Bakes the UI fonts: IBM Plex Sans (body, charset slot 0) and Saira Condensed (display, slot 0xE1) as 16x16 charset PNGs plus the header above. |
| `tools/qwl_assets.py` | Bakes the art from the web app's `static/` into `gfx/qwl/*.png`: mode cards with rounded corners and a bottom fade, identity and invite cards, the dimmed matchmaking backdrop, glows, nine-slice rounded panels. |
| `src/menu.c`, `src/menu.h`, `src/host.c` | Wiring: draw/key/mouse dispatch, `togglemenu` opens the QWLeague screen when disconnected, startup lands on it. |

Everything else is upstream ezQuake, unchanged.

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

Keys on the screen: `ENTER`/`SPACE` find match / ready, `1 2 3` pick mode,
arrows move, `TAB` next page, `BACKSPACE` cancel queue, `ESC` console. Mouse
works everywhere.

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

Replace the `qwl_mock_*` tables with brain calls: login by account token,
`/api/queue/join`, session state over SSE, ladder and profile reads, the shop
catalogue. Then `connect` on match found.

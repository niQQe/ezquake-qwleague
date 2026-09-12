# QWLeague client

A fork of [ezQuake](https://github.com/QW-Group/ezquake-source) that opens on a
QWLeague start screen instead of the stock main menu. This is the **mock
stage**: layout, navigation and the queue flow are real, every number on
screen comes from static tables in `src/menu_qwleague.c`. Nothing talks to the
brain yet.

## What is in the fork

| Path | What |
|---|---|
| `src/menu_qwleague.c` / `.h` | The start screen: PLAY (player card, mode tiles, find-match flow, ladder, friends), LADDER, SHOP, PROFILE. New menu state `m_qwleague`. |
| `src/menu_qwleague_font.h` | Generated advance table for the UI font. |
| `tools/qwl_charset.py` | Bakes the UI font: a 16x16 charset PNG for the engine plus the header above. |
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

The client needs `id1/pak0.pak` (shareware is enough) next to it, plus the UI
font at `qw/textures/charsets/qwleague.png`. The Windows package ships both
the exe and the font; drop them into an existing Quake folder.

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

Regenerate the font after changing the TTF or the cell metrics:

```sh
python3 tools/qwl_charset.py IBMPlexSans-Medium.ttf run/qw
```

## Screenshots

`qwl_autoshot 1` produces one PNG per screen. On WSLg the GL read-back only
works with `LIBGL_ALWAYS_SOFTWARE=1`.

## Next

Replace the `qwl_mock_*` tables with brain calls: login by account token,
`/api/queue/join`, session state over SSE, ladder and profile reads, the shop
catalogue. Then `connect` on match found.

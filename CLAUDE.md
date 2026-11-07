# QWLeague client (ezQuake fork)

The QWLeague game client: an ezQuake fork whose own code is all under
`src/qwleague/`. Its backend is the qwleague repo (`~/qwleague` in WSL).

- **How it's built:** [QWLEAGUE.md](QWLEAGUE.md) covers the layers, folders,
  page interface, loading, live reload, and the cvars and commands.
- **The rules every change meets:** [CONVENTIONS.md](CONVENTIONS.md), loaded
  below. Follow it as you write, not after. Re-read the diff against it
  before every commit.

@CONVENTIONS.md

## Boundaries

- **Upstream ezQuake** (everything in `src/` outside `src/qwleague/`): don't
  touch it unless asked. Where something needs a hook there, say so and stop.
- **Someone else's work in progress.** Javve pushes to `qwleague-ui` too. The
  SET UP MY QUAKE wizard (`pages/qwl_page_setup*.c`, `qwl_page_setup.h`) is
  his and unfinished: don't edit it. A rename or a removal that would touch
  it keeps it compiling unchanged instead.

## Working

- **UI changes:** `tools/qwl_dev.sh ui` rebuilds `qwl_ui.dll` in seconds, and
  the running dev client swaps it in. Rebuild the exe (`hot` / `build`) only
  when engine code changed (`engine/`, `qwl_api.h`'s structs). Do the full
  build (`ezquake`, `ezquake-hot`, `qwl_ui` via cmake) once before a commit.
- **Don't launch the client unprompted.** No `hot`, no full shot pass: a
  fullscreen pass takes over the keyboard and cursor. Shot-check only the
  page changed: `QWL_SHOT_ONLY=<page> tools/qwl_dev.sh shotcheck`.
- **Touching `CMakeLists.txt`** makes the next configure rebuild every
  vcpkg port (~25 min) and empties `vcpkg_installed` meanwhile. Batch
  source-list changes, and expect compiles to fail on missing SDL headers
  until the configure finishes.
- **Before a commit:** `tools/qwl_dev.sh check` at 0 failures (the one
  standing warning is the wizard's `Glyphs_FromUTF8`), the full build
  warning-free in our code, voice's tests if voice changed
  (`tools/voice/qwl_voice_test.c`, how to build it in its header).
- **Commits:** one step each, as `niQQe <nickewideving@gmail.com>` (the
  repo's config). When parts share files (`CMakeLists.txt`, `qwl_menu.h`,
  `qwl_ui.h`, `qwl_api.h`), one sectioned commit beats commits that don't
  build. "Review and commit" means every uncommitted change in the tree,
  not just this session's.
- **Pushing:** `git fetch`, rebase on `origin/qwleague-ui`, rebuild, check,
  then push. Never force-push. The repo is private and standalone: never
  push to `upstream` (QW-Group).
- **Never `git checkout -- <file>`** to undo an experiment in a file that
  has other uncommitted work. Undo it by hand.

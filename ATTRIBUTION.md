# Attribution

This project (**supertux-remastered**) is an independent, hobbyist remaster of
**SuperTux** (modern `supertux2` engine generation, colloquially "SuperTux 2"). All game design, artwork, music, levels, and code remain the
work of their original creators. Nothing here claims their authorship.

## The original game

- **SuperTux** — open-source 2D jump'n'run sidescroller (Mario-style),
  © 2003–2026 The SuperTux Team.
- Original authors: **Bill Kendrick** (code) and **Ingo Ruhnke** (art).
- Upstream source: <https://github.com/SuperTux/supertux> (3.2k stars,
  600+ forks as of October 2026). Stable release **0.7.0** (March 2026).
- The modern engine generation (0.5.0+) ships as the `supertux2` binary,
  colloquially "SuperTux 2" — same project, not a separate game.
- Website: <https://www.supertux.org>
- This fork is based on upstream commit `b562c6c` (2026-10-10).

## Full contributor credits

The complete contributor list ships with the game and is shown in-game
from the main menu entry *Credits*. Source of truth, preserved unmodified:

- [`data/credits.stxt`](data/credits.stxt)

## License split (unchanged from upstream)

- **Code** (`src/`, tools where noted): [`LICENSE.txt`](LICENSE.txt) is the
  **GNU GPL-3.0**, shipped byte-identical to upstream, and almost every source
  file header says "version 3 or (at your option) any later version". A few
  files still carry "version 2 or any later version" headers inherited from
  upstream: `CMakeLists.txt`, `mk/cmake/GetGitRevisionDescription.cmake`,
  `mk/cmake/SuperTux/AddPackage.cmake`, `mk/cmake/SuperTux/BuildVersion.cmake`,
  `src/math/aatriangle.cpp`, `src/object/player.cpp`, `src/util/reader.cpp`,
  `tests/unit/st_assert.hpp` and a few scripts under `tools/`. GPL-2-or-later
  code can be combined under GPL-3, so the project as a whole is distributable
  under GPL-3, but whether to relicense those headers or state the split
  explicitly is an open decision and has not been made.
- **Game data** (most of `data/`): **CC-BY-SA**, with per-file
  exceptions documented upstream (e.g. `data/AUTHORS`,
  `data/credits.stxt`). This fork ships the original artwork unmodified.
- New fork code in this repo is intended as **GPL-3.0-or-later**; new
  fork docs are intended as CC-BY-SA-4.0 unless noted (no per-file notices
  were added).

## Third-party code in this fork

- `data/shader/ffx_a.h`, `data/shader/ffx_fsr1.h`: AMD FidelityFX
  Super Resolution 1.0 framework headers, © 2021 Advanced Micro Devices,
  Inc., **MIT license** (see `GPUOpen-Effects/FidelityFX-FSR/license.txt`
  upstream). Only the EASU/RCAS shader functions are used.
- `external/XDL_wgpu`: a WebGPU backend for SDL_GPU by its own authors (git
  submodule; see its repository for its license), used only by the WebAssembly
  build. It builds against Dawn through Emscripten's `emdawnwebgpu` port.
- Real-ESRGAN and similar model weights were used only by the removed
  upscaling pipeline and no longer ship with this repo.

Changes made by this fork are logged in [`CHANGELOG-FORK.md`](CHANGELOG-FORK.md).
AI involvement is disclosed in [`AI_DISCLOSURE.md`](AI_DISCLOSURE.md).

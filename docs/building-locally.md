# Building and testing locally

Tested on Ubuntu 24.04 (x86_64, 4 cores, root). `tools/local-build.sh` wraps every
step below, is idempotent, and skips finished work:

```
tools/local-build.sh deps         # apt packages + SDL3/SDL3_image/SDL3_ttf into /opt/stdeps/prefix
tools/local-build.sh native       # build/            (Ninja, Release)
tools/local-build.sh test-build   # build.test/       (-DBUILD_TESTING=ON, then ctest)
tools/local-build.sh smoke        # headless render smoke, screenshot in build/smoke/screenshot.png
tools/local-build.sh wasm-deps    # emsdk 6.0.3 + wasm libraries (/opt/emsdk, /opt/wasm-deps)
tools/local-build.sh wasm         # build.wasm/
tools/local-build.sh wasm-smoke   # web/run-wasm-smoke.mjs in Chromium
```

Build directories must match `build/` or `build.*/` (see `.gitignore`); names like
`build-wasm` are not ignored.

## Native (Linux)

Ubuntu 24.04 has no SDL3 packages, so `deps` builds SDL 3.4.22, SDL_image 3.4.10 and
SDL_ttf 3.2.2 from shallow git clones under `/opt/stdeps/src` with vendored
third-party code switched off (system libpng/jpeg/freetype/harfbuzz from apt), and
installs them to `/opt/stdeps/prefix`. The executable gets an RPATH to that prefix,
so no `LD_LIBRARY_PATH` is needed.

Manual equivalent of `native`:

```
cmake -S . -B build -GNinja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=/opt/stdeps/prefix
ninja -C build supertux2
```

Incremental rebuild after editing `src/`: `ninja -C build supertux2` (or
`tools/local-build.sh native`). New `.cpp` files are picked up automatically
(`CONFIGURE_DEPENDS` globs). A clean build takes about 4 minutes on 4 cores.

Submodules `tinygettext`, `sexp-cpp`, `simplesquirrel` and `SDL_ttf` are needed (`SDL_SavePNG`
is vendored in the tree, not a submodule). `XDL_wgpu` (with its nested `SDL` and `SDL_image`) is needed only for
WebAssembly. Do not `submodule update --recursive`; the nested trees are huge.

Run the game from the build tree (data is found via the source tree):

```
./build/supertux2 --version
./build/supertux2 --window --geometry 1280x720 data/levels/bonus1/ice_test.stl
```

## Unit tests

```
cmake -S . -B build.test -GNinja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_PREFIX_PATH=/opt/stdeps/prefix -DBUILD_TESTING=ON
ninja -C build.test && (cd build.test && ctest --output-on-failure)
```

The game sources are an object library (`supertux2_lib`) shared by `supertux2` and the
single test binary `supertux2_unit_tests`, so a test build compiles the game once.
`tests/unit/CMakeLists.txt` globs every `*_test.cpp` under `tests/unit/` (a new file is
picked up on the next configure) and registers each case with `gtest_discover_tests`.
GoogleTest comes from `find_package(GTest)` (`libgtest-dev`, installed by `deps`), with a
FetchContent fallback pinned to v1.14.0. `tests/unit/test_main.cpp` selects the dummy
audio/video drivers, so tests need no display or sound device.

## Headless render smoke (native)

Mirrors the "Vulkan render smoke test" in `.github/workflows/binaries.yml`:

```
xvfb-run -a -s "-screen 0 1280x800x24" env \
  VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json SDL_VIDEODRIVER=x11 \
  SDL_AUDIODRIVER=dummy ALSOFT_DRIVERS=null SUPERTUX_AUTOTEST_FRAMES=3 \
  ./build/supertux2 --window --geometry 640x480 --disable-sound --disable-music \
  --verbose --userdir /tmp/stuser data/levels/bonus1/ice_test.stl
```

`SUPERTUX_AUTOTEST_FRAMES=N` draws N frames, writes `<userdir>/screenshots/screenshot000000.png`
and quits. `SUPERTUX_GPU_STATS=N` additionally logs (`GPUSTATS`) per-frame render passes, copy passes, draw calls and CPU/submit time every N frames. Mesa lavapipe (`mesa-vulkan-drivers`) is the Vulkan device. The copies in
`/opt/lavapipe` and `/opt/swiftshader-llvm-fast` also work as ICDs; point
`VK_ICD_FILENAMES` at their `*.json` to use them.

A config for the run goes in `<userdir>/config` before starting (for example
`(supertux-config (accessibility (colorblind_mode 2) (text_scale 150)))`).
`SUPERTUX_AUTOTEST_KEYS="Down,Down,Down,Return,Right,Return"` presses one SDL key name every 15 drawn
frames (`None` is a pause; `+Down` holds a key until a later `-Down`), so a screenshot can show a menu: with the title screen and
`SUPERTUX_AUTOTEST_FRAMES=190`, `Down,Down,Down,Return,Right,Right,Right,Right,Right,Return` opens
Options > Accessibility. Levels started from the command line use a dummy savegame, so they have
no coin/time HUD; the HUD only shows in levels entered from a world map.

Note `--verbose` is required for the log checks. `SDL_GPU driver: vulkan` and
`[autotest] ... frames drawn` are `log_info` lines, hidden at the default warning
level; the smoke step in `binaries.yml` passes `--verbose` for that reason.

## Shaders (only when editing `data/shader/*.vert` / `*.frag`)

The GPU renderer loads precompiled shaders that are committed next to their GLSL
sources: SPIR-V (`.spv`, Vulkan), MSL (`.msl`, Metal), DXIL (`.dxil`, Direct3D 12) and WGSL
(`.wgsl`, WebGPU in the browser). You do not need any shader tools to build or run the game. After changing GLSL, run
`tools/build_shaders.sh` and commit the regenerated files; `tools/build_shaders.sh --check`
(also run by the `Shaders` CI workflow) fails if the committed files are stale. Needed:

- `glslc` (shaderc) to compile GLSL to SPIR-V,
- `spirv-cross` to translate SPIR-V to MSL and HLSL,
- `naga` to translate SPIR-V to WGSL for the browser's WebGPU path:
  `cargo install naga-cli --version 31.0.1 --locked`, then `NAGA=/path/to/naga` if it is not on `PATH`.
- `dxc` to compile that HLSL to DXIL. Use Microsoft's Linux release tarball from
  `microsoft/DirectXShaderCompiler` (CI pins v1.8.2505.1); the distro build can crash.
  Point the script at it with `DXC=/path/to/bin/dxc LD_LIBRARY_PATH=/path/to/lib`.

On Ubuntu 24.04: `sudo apt install glslc spirv-cross spirv-tools`. The output depends
on tool versions, so use those (glslc 2023.8, spirv-cross 2021.01.15, dxc 1.8.2505.1,
naga 31.0.1) if you want the check to pass.

## WebAssembly

`wasm.yml` uses emsdk 6.0.3, vcpkg (`wasm32-emscripten`) and emscripten ports. In this
container (and any network policy that blocks `github.com/*/archive/*` tarballs and
`github.com/*/commit/*.patch`) vcpkg cannot download sources (HTTP 403, first failure
is `fmt`), and neither can the emscripten ports `sdl3`, `sdl3_ttf`, `freetype`, `zlib`.
Git clones and release-asset downloads work, so `wasm-deps` does this instead:

* installs emsdk 6.0.3 into `/opt/emsdk`;
* seeds emscripten's ports cache (`.../emscripten/cache/ports`) for `sdl3`, `sdl3_ttf`,
  `freetype` and `zlib` from shallow git clones of the exact tags the pinned emsdk
  expects (`ogg`, `vorbis`, `libpng`, `harfbuzz` download fine);
* builds zlib, libpng, freetype, fmt, glm and physfs for wasm from git clones into
  `/opt/wasm-deps/prefix` (the packages vcpkg supplies in CI).

On an unrestricted network, the vcpkg route from `wasm.yml` also works; `local-build.sh`
just does not depend on it.

Manual equivalent of `wasm` (after `wasm-deps`):

```
source /opt/emsdk/emsdk_env.sh
emcmake cmake -S . -B build.wasm -GNinja -DCMAKE_BUILD_TYPE=Release -DWARNINGS=ON \
  -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DCMAKE_PREFIX_PATH=/opt/wasm-deps/prefix \
  -DCMAKE_FIND_ROOT_PATH=/opt/wasm-deps/prefix
cmake --build build.wasm -j4
```

Incremental rebuild: `tools/local-build.sh wasm`. Clean build is about 5 minutes. The output is
`build.wasm/supertux2.{html,js,wasm}`; the game data is no longer preloaded into a `.data` blob.
`tools/web-assets.py package` (run by `wasm-smoke` into `build.wasm/dist`) splits `data/` into the
deployable layout; see [web-assets.md](web-assets.md).

### Browser smoke test

```
tools/local-build.sh wasm-smoke
```

packages the web layout like `wasm.yml` does (`tools/web-assets.py package` into
`build.wasm/dist`: shell page, hashed core/bulk packs, lazy files, gzip wasm, loading artwork) and
runs `node web/run-wasm-smoke.mjs build.wasm/dist`. The script requires `playwright-core` from
`build.wasm/node`; the helper symlinks the preinstalled copy
(`/opt/node-tools/node_modules/playwright-core`) there and uses the preinstalled
Chromium via `PLAYWRIGHT_BROWSERS_PATH=/opt/pw-browsers`. Never run `playwright install`
here. The test passes on `[superTux][phase] FIRST_FRAME_RENDERED` plus a WebGPU or WebGL 2 context;
a screenshot is written to `build.wasm/browser-smoke.png` and the log to
`build.wasm/browser-smoke.log`. Set `SUPERTUX_WASM_SMOKE_TIMEOUT_MS` to change the
180 s timeout.

The same script can capture a scene (environment variables, all optional; the first
four are needed to capture):

```
SUPERTUX_WASM_LEVEL="levels/world2/cave_patrol.stl" \   # game arguments, e.g. "--editor levels/..."
SUPERTUX_WASM_FRAMES=200 \                             # animation frames to wait before the shot
SUPERTUX_WASM_SHOT=/tmp/shots/cave \                   # writes cave.png (what the browser shows)
SUPERTUX_WASM_KEYS=Space \                             # keys to press first; Space dismisses the level intro
SUPERTUX_WASM_F12=1 \                                  # also press F12 and save the game's own screenshot (cave-f12.png)
SUPERTUX_WASM_MEASURE=60 SUPERTUX_WASM_COUNT_GL=1 \    # then log CPU time and WebGL calls per frame
tools/local-build.sh wasm-smoke
```

Renderer selection: `SUPERTUX_WASM_RENDERER=auto|webgpu|webgl2` (the page's `?renderer=`),
`SUPERTUX_WASM_WEBGPU=on|off|nogpu|fail` (Chromium WebGPU flags on; no flags so the adapter
is null; also delete `navigator.gpu`; inject a pipeline failure to test the in-process
fallback) and `SUPERTUX_WASM_EXPECT=webgpu|webgl2` (fail unless the game ends up on it).
The default is `on`/`auto`. See [webgpu.md](webgpu.md) for the Chromium flags.

Loading measurements: every run prints `TIMING:` (first frame after navigation) and `TRANSFER:`
(bytes the server sent before the first frame). `SUPERTUX_WASM_RELOAD=1` waits for the background
data to install, reloads, and times the warm-cache start. `SUPERTUX_WASM_MUSIC_CHECK=1` decodes every
fetched track with WebAudio. `SUPERTUX_WASM_SERVER_GZIP=0` and `SUPERTUX_WASM_SERVER_CACHE=0` turn off
the harness server's on-the-fly gzip and `Cache-Control`; `SUPERTUX_WASM_NODE_DIR` and
`SUPERTUX_WASM_LOG_DIR` move the playwright symlink and the log. A plain startup run fails if the
game waits for a data file before its first frame (`tools/web-core-files.txt` out of date).

Timing and state for slow software rendering: `SUPERTUX_WASM_KEY_MS` (wait this many ms after
each key and for the final settle instead of counting animation frames), `_KEY_START_MS` (delay
before the first key, a level takes seconds to load), `_KEY_HOLD_MS` (a tap shorter than one drawn
frame is lost; 300 works). `SUPERTUX_WASM_ENV=NAME=value,...` sets game environment variables
(`SUPERTUX_GPU_STATS=10,SUPERTUX_FRAME_STATS=10`; add `--verbose` to the level arguments to see
them). `SUPERTUX_WASM_CONFIG=file` restores a config like a saved one (the file needs
`(video (video "gpu") ...)`). `SUPERTUX_WASM_DEVICE_LOST=1` crashes the GPU process after the first frame
and requires the page to reload into WebGL 2. Scene runs log `MEMORY:` (wasm and JS heap).

`SUPERTUX_WASM_STAGE=host-file:/virtual/path` copies a file into the game's file system
first (for a scratch level: `SUPERTUX_WASM_STAGE=magic.stl:/tmp/magic.stl`, level
`/tmp/magic.stl`). `SUPERTUX_WASM_BURST`, `_KEY_FRAMES` and `_HIDE_LOADING=1` take
back-to-back screenshots to catch fades; `SUPERTUX_WASM_VIEWPORT=WxH` sets the page size.
Native shots to compare against: `SUPERTUX_AUTOTEST_FRAMES=N build/supertux2 --window
--geometry 1280x720 ...` (see above). Frame counts differ in game time between the two, so
scenes with timers (MagicBlock needs a second or more of game time) need more native frames.

## Dependencies in CI (vcpkg) versus locally

`vcpkg.json` is the single dependency list for every vcpkg-based CI job (Windows,
macOS, Android, WebAssembly). It pins the vcpkg registry with `builtin-baseline`, picks
per-platform packages with `platform` expressions (for example `sdl3[vulkan]` only on
Android, no SDL/Ogg/Vorbis on `emscripten`, where emsdk ports provide them), and keeps
desktop-only packages (`curl`, `openal-soft`, `libraqm`) behind the default `nonwasm`
and `bidi` features. Workflows do not list packages by hand:

* Windows, macOS and WebAssembly configure CMake with the vcpkg toolchain in manifest
  mode, so the install happens during configure into `<build>/vcpkg_installed`. WebAssembly
  passes `-DVCPKG_MANIFEST_NO_DEFAULT_FEATURES=ON`.
* Android installs from the manifest first
  (`vcpkg install --x-manifest-root=. --x-install-root=$VCPKG_ROOT/installed`) because the
  SDL Java classes must be matched to the installed SDL version before Gradle runs.
* `.github/actions/setup-vcpkg` checks vcpkg out at the baseline commit, bootstraps it and
  caches vcpkg's binary archives under a key derived from `hashFiles('vcpkg.json')` (the
  baseline is inside that file, so changing a dependency or the baseline changes the key).
* To move the pin: `vcpkg x-update-baseline` in the repo root, then commit `vcpkg.json`.

Linux CI and the local harness do not use vcpkg: CI installs Ubuntu's `libsdl3-*-dev`
packages with apt, and `tools/local-build.sh deps` builds SDL 3.4.22 / SDL_image 3.4.10 /
SDL_ttf 3.2.2 from source on Ubuntu 24.04. The vcpkg baseline currently resolves to the
same versions (`sdl3` 3.4.22, `sdl3-image` 3.4.10, `sdl3-ttf` 3.2.2); apt's SDL3 on the CI
image can differ, so a Linux-only SDL3 behaviour difference is possible.

Checking the manifest locally (needs `/opt/vcpkg`, no downloads):
`vcpkg install --dry-run --x-manifest-root=. --x-install-root=/tmp/vi --triplet=x64-linux`
(add `--x-no-default-features` with the emsdk environment sourced and
`--triplet=wasm32-emscripten` for the WebAssembly set).

## Packaging metadata

Flatpak, `flake.nix`, `guix.scm` and `makedist.sh` were removed because they described
the upstream SDL2-era build; `mk/cmake/SuperTux/BuildCPack.cmake` is the only packaging
definition (`cpack -G DEB|RPM|TGZ`, with `.deb` dependencies computed by `dpkg-shlibdeps`).

## Overrides

`STDEPS`, `EMSDK_DIR`, `WASM_DEPS`, `JOBS`, `BUILD_TYPE`, `SMOKE_OUT`, `SMOKE_LEVEL`,
`VK_ICD_FILENAMES`, `SDL_TAG`, `SDL_IMAGE_TAG`, `SDL_TTF_TAG`, `EMSDK_VERSION`.

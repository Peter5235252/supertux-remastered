# SuperTux Remastered: Improvement Plan

Built from a four-part code audit (fork/infra, engine, gameplay/content, UI/editor/scripting) in December 2026. Every item below was found by reading the code. Items marked *(verify)* need a build or playtest to confirm before fixing.

## Status

Live progress is tracked in [progress.md](progress.md).

### Snapshot (2026-12-07)

- Phase 0 done: `tools/local-build.sh` builds native and WASM, runs ctest and both smoke tests. See `docs/building-locally.md`.
- Phase 1 done (tracks A to G). Overtime coin drain changed from 5 to 1 coin per second per the FIXME; revert if the fast drain is preferred.
- Phase 2 in progress, one subagent at a time.

Phases run in order. Within a phase, work is split into tracks that touch disjoint files so they can run in parallel.

## Phase 0: Local build and test harness

Nothing in later phases can be verified without this.

- Build SDL3, SDL3_image and SDL3_ttf from source into a local prefix (Ubuntu 24.04 has no SDL3 packages), init submodules, and get a native Linux build of `supertux2` compiling with Ninja.
- Get the existing headless smoke path running (`SUPERTUX_AUTOTEST_FRAMES`, lavapipe or the `null` video backend).
- Set up emsdk for the WASM build and the existing Chromium smoke test (`web/run-wasm-smoke.mjs`).
- Write the exact commands into `docs/building-locally.md`.

## Phase 1: Quick wins (bugs, safety, user harm)

**Track A: Security and file safety**
- Re-enable TLS verification for add-on and catalog downloads (`src/addon/downloader.cpp:274`, `:508`).
- Fix `FileSystem::rename` leak, `-1` length, and same-name data loss (`src/util/file_system.cpp:233-262`).
- Replace `system("xdg-open ...")` with argv-based spawning (`src/util/file_system.cpp:265-285`).
- Null checks: `World::from_directory` (`src/supertux/menu/main_menu.cpp:116`, `:128`), `PHYSFS_enumerateFiles` (`src/util/script_manager.cpp:50`), `get_savegame()` callers (`src/squirrel/supertux_api.cpp:302`, `:770`).

**Track B: Options menu**
- Refresh-rate denominator never cleared (`options_menu.cpp:812-813`).
- Volume sliders override the sound and music toggles (`options_menu.cpp:919-940`).
- "Desktop" fullscreen entry compared against the translated string (`options_menu.cpp:460-463`, `:788`).
- Duplicate `MNID_CUSTOM_CURSOR` id (`:255`, `:257`), unreachable `MNID_WINDOW_RESIZABLE` branch (`:758`), `== EOF` sscanf check (`:971`).
- Wire up `add_mobile_control_scales()` (`:697`) on Android.

**Track C: Gameplay and scripts**
- Jump buffer lost after walking off a ledge; stale `m_can_jump` (`src/object/player.cpp:1433`, `:1442`, `:1495-1497`, `:1663`). Same pattern in the roll jump.
- Broken background fallback map: `arctis2.png` and 44 other entries point at renamed `.deprecated` files (`src/object/background.cpp:38-80`, `:116-122`). Fixes the ghost tree boss arena and `area_42`.
- `exit_worldmap()` calls nonexistent `exit_screen()` (`data/scripts/default.nut:16-19`); console `edit()`/`play()` call nonexistent `Level.edit` (`data/scripts/console.nut:17-25`).
- Plant debug direction flip (`src/badguy/plant.cpp:35`).
- Overtime coin drain at 5 per second vs. the comment's 1 per second (`src/supertux/level_time.cpp:73`, `:88`) *(verify intent)*.

**Track D: Touch and mobile input**
- Invisible 128x128 ITEM zone overlapping pause and swallowing menu taps (`src/control/mobile_controller.cpp:46`, `:252`, `:294`).
- Handle `SDL_EVENT_FINGER_CANCELED` (`src/supertux/screen_manager.cpp:356-410`).
- Free `SDL_GetTouchDevices` results; stop overwriting `mobile_controls` every Android launch (`src/supertux/main.cpp:501-502`, `src/supertux/gameconfig.cpp:154`).
- Port touch haptics to SDL3 (`mobile_controller.cpp:71-108`).

**Track E: Audio**
- Stream teardown deletes still-queued buffers (`src/audio/stream_sound_source.cpp:45-49`) *(verify)*.
- Infinite loop on a zero-byte looping stream (`stream_sound_source.cpp:146-158`).

**Track F: Editor robustness**
- Surface save failures to the user; restore `Tile::draw_editor_images` if test-play save throws (`src/editor/editor.cpp:548-580`, `:616-643`).

**Track G: Repo hygiene**
- Repoint `.github/FUNDING.yml`, `.github/ISSUE_TEMPLATE/config.yml` and `bug.yml` at this fork.

## Phase 2: CI, tests, release pipeline

- Fix unit tests: define `SUPERTUX_SOURCE_DIR`, register all files in `tests/unit/`, re-enable `file_system_test`, delete dead `mk/cmake/SuperTux/BuildTests.cmake`. Add tests for touch hit-testing, `FileSystem::rename` and stream fill.
- Run ctest in CI on `main`.
- `binaries.yml` has failed on every recent `main` run, so the `test-build` release is stale. One known cause: the render smoke step greps for `log_info` lines but doesn't pass `--verbose`, so the log is empty.
- `.gitignore` covers `build/` and `build.*/` only; local builds use `build`, `build.test`, `build.wasm`.
- Retarget `master`-only workflows to `main` or delete them (gnulinux, windows, macos, lint, freebsd, flatpak, scripting). Delete or disarm workflows that push to upstream repos (translations, translation_templates, wiki, S3 and download.supertux.org deploy steps).
- Android: persistent signing key from a repo secret, `versionCode` from the run number.
- One publish job for the `test-build` release instead of three racing jobs; remove `|| true` and `2>/dev/null` masks in macOS packaging.
- Make `vcpkg.json` the single dependency source; fix cache keys and the nonexistent `core` feature in `wasm.yml`.
- Fix or delete Flatpak (upstream source overlay, no SDL3, app-id mismatch). Fix or delete stale `BuildCPack.cmake`, `makedist.sh`, `flake.nix`, `guix.scm`.
- Reproducible shaders: add the GLSL to SPIR-V recipe, document `spirv-cross` and `dxc` in `INSTALL.md`.
- Installer: fail closed (or warn) when the SHA-256 digest is unavailable; build the binary in CI and publish it as a release asset instead of committing it; stop committing `installer/assets/*.so`.
- Pin Cppcheck, add clang-tidy, enable ccache on Linux.

## Phase 3: Renderer parity and frame pacing

- Lightmap render target on SDL_GPU and WebGL2 so lighting works again (`src/video/gpu/gpu_renderer.hpp:42`, `src/video/compositor.cpp:54-85`, `src/video/webgl/webgl_video_system.cpp`).
- Implement `draw_inverse_ellipse` (teleport shrink-fade), `get_pixel` (MagicBlock), rounded corners and backbuffer blur on both backends.
- GPU batching: per-frame vertex arena instead of a map, copy and render-pass break per draw (`gpu_video_system.cpp:580-630`, `gpu_painter.cpp:128-168`).
- WebGL2 batching by texture, blend and clip; cache window size per frame.
- Frame pacing: precise idle sleep (`screen_manager.cpp:663`), frame prediction on high-refresh displays.
- Gamepad axis vs. D-pad ownership (`src/control/game_controller_manager.cpp:148-191`).
- WebGL2 cleanup: context leak on constructor failure, null `glGetString`, overwriting HDR/FSR config, screenshot timing *(verify)*.

## Phase 4: WebGPU renderer for WASM

- New WebGPU backend for the Emscripten build, used when `navigator.gpu` and an adapter are available, with automatic fallback to the WebGL2 renderer.
- Feature parity with Phase 3 (lightmap, ellipse, readback, blur, batching).
- Done in 4a: the former dead `__EMSCRIPTEN__` branch and WGSL files are now the live WebGPU path (SDL_GPU on `external/XDL_wgpu`, generated WGSL). See [webgpu.md](webgpu.md).
- Browser smoke tests for both paths (WebGPU forced on, WebGPU forced off).

## Phase 5: UX, editor, accessibility, localization

- Surface Squirrel runtime errors in the in-game console.
- Keyboard remap: rebindable Pause, reset to defaults, conflict prompt instead of silent unbind, named gamepad buttons.
- Editor: object copy/paste, fix conflicting shortcut help (Ctrl+X, Ctrl+D, Ctrl+H), rename "Reset level" to "Close level", persist Render Light.
- Accessibility: colorblind palettes, captions for narration, UI text scale, high-contrast HUD, assist mode (infinite lives, damage reduction, slower game speed), broader flash reduction.
- Language picker: show completion percent, hide locales under a threshold by default, create fonts lazily (`language_menu.cpp:44-62`).
- Fix or hide the half-finished pause-menu "Edit Level" (`game_menu.cpp:70-75`); remove the inert script debugger path.

## Phase 6: Gameplay polish and content

- Line-of-sight raycast samples a rectangle instead of a line (`src/collision/collision_system.cpp:774-805`).
- AngryStone collision and dead wall-avoidance logic (`src/badguy/angrystone.cpp:40-56`).
- Terminal fall velocity; ice friction tuning *(playtest)*; reconsider instant 100 px/s start.
- Dedicated sounds for the TODO sites (jumpy, igel, door, key, rock, snail, weak_block).
- Remove `Tile::GOAL` parsing and unreferenced deprecated assets once the editor converter no longer needs them.
- Hide World 3 and World 4 from world select until they have levels, then build them out using the roughly 20 enemy types that are coded but never placed.

## Phase 7: Docs truth pass

- Correct the README (WASM renderer, window-title hash instruction, Android and WASM links, badges), `ATTRIBUTION.md`, `CHANGELOG-FORK.md` (missing November entries, stale "Planned next", Mac CI claim), `CONTRIBUTING.md`, `INSTALL.md`, `NEWS.md`, HDR wording.
- Runs last so it describes what actually shipped.

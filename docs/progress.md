# Improvement Progress

Live tracker for the work in [improvement-plan.md](improvement-plan.md). Updated every time something lands, changes or gets paused. Branch: `claude/pensive-wozniak-sr7y7u`.

Status key: **Done**, **In progress**, **Paused**, **Not started**.

**Last updated:** 2026-12-10. **Working on now:** nothing (the post-Phase 7 CI fixes are written but unproven until a real CI run); all phases 0 to 7, the post-Phase 7 FSR world-only upscale, the post-Phase 7 faster loading, the post-Phase 7 page redesign, the post-Phase 7 remaster identity (batch A), the post-Phase 7 World 3 story and finale (batch B), the post-Phase 7 Retro Vault (batch C) the post-Phase 7 records, Tux Doll shelf and achievements (batch D1) and the post-Phase 7 Museum, jukebox and gallery (batch D2) and the post-Phase 7 Nolok's Menagerie (batch D3) are done. What is left is the owner decisions and playtests under "Open decisions for the owner".

## Overview

| Phase | What | Status |
|---|---|---|
| 0 | Local build and test harness | Done |
| 1 | Quick wins: bugs, safety, user harm | Done |
| 2 | CI, tests, release pipeline | Done (needs a run on `main` to confirm) |
| 3 | Renderer parity and frame pacing | Done (Vulkan and headless Chromium; Metal/D3D12 untested) |
| 4 | WebGPU renderer for WASM, WebGL2 fallback | Done |
| 5 | UX, editor, accessibility, localization | Done (5a to 5d; see deferred items under Phase 5) |
| 6 | Gameplay polish and content | Done (6a, 6b). Deferred: World 4 levels, ice friction retune, `ispy` placement, human playtest of World 3 |
| 7 | Docs truth pass | Done |
| Post-7 | FSR world-only upscale (UI at native resolution), FSR on WebGL 2 | Done |
| Post-7 | Page redesign (loading page and GitHub Pages site) | Done |
| Post-7 | World 3 story and finale (batch B) | Done |
| Post-7 | Retro Vault (batch C) | Done (not yet played by a person) |
| Post-7 | Records, Tux Doll shelf, achievements (batch D1) | Done (not yet played by a person) |

## Phase 0: Local build and test harness (Done)

- `cc58ffb` Added `tools/local-build.sh` and `docs/building-locally.md`. Builds SDL3 from source, the native game, the test build and the WASM build, and runs the headless Vulkan and Chromium smoke tests.

## Phase 1: Quick wins (Done)

- **Track A, security and file safety** (`e73b8b4`)
  - TLS verification re-enabled for add-on and catalog downloads. Android loads a bundled Mozilla CA list (`data/certs/cacert.pem`, via certifi).
  - `FileSystem::rename`: no leak, length errors handled, same-name rename no longer destroys the file.
  - `open_path` and the editor launcher spawn without a shell and reap their child processes. The WASM path no longer splices the path into JavaScript.
  - Null checks for `PHYSFS_enumerateFiles` and savegame-dependent script calls.
  - Skipped: `World::from_directory` null check (it never returns null).
- **Track B, options menu** (`0676697`)
  - Volume sliders no longer toggle sound or music on and off.
  - "Desktop" fullscreen entry appears once in every language.
  - Refresh-rate denominator is now cleared.
  - Window Resizable and native cursor toggles have their own handlers.
  - Android on-screen controls scale option is wired up and persisted.
- **Track C, gameplay and scripts** (`5ba89e4`)
  - Jump buffer survives walking off a ledge; same for the roll jump.
  - Background fallback map points at the renamed `.deprecated` files.
  - Added `exit_screen()` (Revenge in Redmond outro) and `Level.edit()` (console `edit()`/`play()`).
  - Overtime coin drain is 1 coin per second instead of 5. Revert if the fast drain is preferred.
  - Removed Plant's debug direction flip.
- **Track D+E, touch input and audio** (`556fc9c`)
  - Removed the invisible ITEM touch zone that overlapped pause and blocked menu taps.
  - `SDL_EVENT_FINGER_CANCELED` handled.
  - `mobile_controls` persisted; Android auto-detects only on first run. Touch device list freed.
  - Touch haptics ported to SDL3.
  - Explicit buffer unqueue on stream teardown (the audited bug wasn't real); zero-byte looping stream no longer spins forever.
- **Track F+G, editor saves and repo links** (`add4a67`)
  - Failed editor saves show an error dialog and roll back file-name state; test play restores global state on failure.
  - Deleted `FUNDING.yml`; issue templates point at this repo.

## Phase 2: CI, tests, release pipeline (Done)

- **2a, unit tests and ctest** (`6def676`): Done. Game and tests share one object library (no double compile). GTest found or fetched (v1.14.0). 59 tests, all passing: every file in `tests/unit/` registered, SDL3/PhysFS test rot fixed, `file_system_test` re-enabled, new tests for `FileSystem::rename`, `MobileController` hit-testing and finger cancel, and the `StreamSoundSource` empty-loop fix. Dead `BuildTests.cmake` removed.
- Bug found by the new tests and fixed: `Color::YELLOW` was white (`src/video/color.hpp:163`), so editor notifications, tooltip labels and the collision debug overlay that ask for yellow now actually draw yellow.
- **2b, CI workflows** (`d582867`): Done. Needs a run on `main` to fully confirm Windows, the publish job and macOS signing.
  - Why `binaries.yml` failed since Nov 1: the Linux render check lacked `--verbose` (empty log), and Windows didn't compile (`gameconfig.hpp` tested `ENABLE_DISCORD` without including `config.h`). Both fixed. macOS was the only platform still publishing.
  - Build jobs upload artifacts; one `publish` job updates the `test-build` release. Asset names unchanged.
  - macOS packaging masks removed; duplicate rpaths handled explicitly.
  - New `ci.yml` runs the 59 unit tests on every push to `main` and every PR.
  - Deleted: `gnulinux`, `windows`, `macos`, `freebsd`, `flatpak`, `scripting`, `translations`, `translation_templates`, `wiki` workflows and `.ci_scripts/`. Nothing pushes to upstream SuperTux, S3 or download.supertux.org anymore.
  - `lint.yml` retargeted to `main`, Cppcheck pinned to 2.22.0; its 7 findings in `src/` fixed so lint starts green.
  - All workflows pass actionlint 1.7.12. README badges point at this fork.
  - Spotted for 2d: `wasm.yml` passes `~/emsdk` in a CMake arg (no tilde expansion); `android.yml`/`wasm.yml` may flip the release's prerelease flag; `INSTALL.md` links upstream nightlies.
- **2c, Android signing** (`e774484`): Done in code; waiting on the owner. CI signs with a persistent key from four repo secrets (`ANDROID_KEYSTORE_BASE64`, `ANDROID_KEYSTORE_PASSWORD`, `ANDROID_KEY_ALIAS`, `ANDROID_KEY_PASSWORD`); without them it uses an ephemeral key, warns, and skips publishing the APK. `versionCode` = 1000 + run number, `versionName` = tag-sha. Setup steps in [android-signing.md](android-signing.md). Until the secrets exist, the `test-build` APK stays at its last published version.
- **2d, dependencies, cache keys, Flatpak, packaging metadata** (`c778691`): Done; needs a CI run (see [building-locally.md](building-locally.md#dependencies-in-ci-vcpkg-versus-locally)). `vcpkg.json` now has a `builtin-baseline` and per-platform `platform` expressions, and Windows, macOS, Android and WASM all install from it (composite action `.github/actions/setup-vcpkg`, cache key from `hashFiles('vcpkg.json')`). Android/WASM release uploads go through `.github/actions/upload-test-build-assets` (assets only; `binaries.yml` publish owns name, body, prerelease). Deleted Flatpak, `makedist.sh`, `flake.nix`/`flake.lock`, `guix.scm`; `BuildCPack.cmake` fixed; Android bootstrap script no longer overwrites tracked files; dead `TODO: SDL3` blocks removed from `CMakeLists.txt`.
- **2e, reproducible shaders, installer integrity and release asset, lint/clang-tidy/ccache** (`08edc3d`): Done; needs a CI run (new `shaders.yml`, `installer.yml`, `lint.yml` clang-tidy job, ccache steps).
  - Shaders: `tools/build_shaders.sh` now runs the whole chain GLSL -> SPIR-V (`glslc`) -> MSL (`spirv-cross`) and DXIL (`spirv-cross` + `dxc`), and `--check` regenerates into a scratch dir and fails on any difference. The committed outputs had been made with other tool versions (mostly decoration order, `powr` vs `pow`, DXIL hashes), so all were regenerated with the pinned toolchain; Vulkan screenshots (plain, FSR EASU, FSR RCAS) are pixel-identical before and after. MSL and DXIL could not be run here. Tool versions and install steps are in `INSTALL.md` and [building-locally.md](building-locally.md#shaders-only-when-editing-datashadervert--frag).
  - Installer: fails closed. No SHA-256 digest from GitHub means no install (GUI and `--cli`), before the download starts; `--allow-unverified` opts out. Unit tests cover the decision.
  - Installer distribution: `installer.yml` runs clippy and tests, builds with a cargo cache and, on `main`, uploads the binary and `SHA256SUMS` to the `test-build` release. The website links to the release assets; the committed binary, `SHA256SUMS` and `installer/package.sh` are gone. `installer/assets/SDL3_image.so` and `SDL3_ttf.so` stay: the portable tarball does not contain those libraries (only libfmt and libphysfs are bundled), so the installer is what makes the game start on systems without SDL3_image/SDL3_ttf.
  - Lint: new clang-tidy job in `lint.yml` (changed `.cpp` files on push and PR, everything on manual run) with a curated check list in `.clang-tidy`, clean on the current tree. Real bugs found and fixed: `GhostTree` called the one-argument `vector::erase` after `remove_if` (undefined behavior when the will-o-wisp is not in the list) and `ButtonWidget::set_sprite` dereferenced the moved-from argument. The old `.clang-tidy` could not be parsed by current clang-tidy (`AnalyzeTemporaryDtors` was removed).
  - ccache: enabled for the Linux jobs of `ci.yml` and `binaries.yml` via `-DSUPERTUX_CCACHE=ON` and `actions/cache`.

## Phase 3: Renderer parity and frame pacing (Done)

Split into passes, run one at a time:

- **3a, lighting on SDL_GPU** (`2b428f1`): Done on Vulkan; Metal and D3D12 untested. Lightmap renders into a 1/5-scale target and is multiplied into the screen before FSR/HDR. Dark levels (`noloks_party_pit`, `cave_patrol`, `through_dark`) now go dark with light around torches; daylight levels unchanged. Also fixed `clear_clip_rect()`, which never cleared the scissor.
- **3b, shrink-fade, readback, rounded corners, blur** (`5e9539d`): Done on Vulkan; Metal and D3D12 untested. Shrink-fade circle draws again; MagicBlock reads the lightmap (about 2 frames of latency, no stall); rounded menus and dialogs; editor toolbar blur. Fixed rects, ellipses, lines and triangles fading twice.
- **3c, SDL_GPU draw batching** (`d4eb32e`): Done on Vulkan; Metal, D3D12 and Android untested. Render passes per frame went from 23-173 to 2; frame time on lavapipe roughly halved (e.g. `let_us_snow` 16.7 to 7.5 ms, editor 110.9 to 69.9 ms). Screenshots match. `SUPERTUX_GPU_STATS=N` logs counters.
- **3d, WebGL2 parity, batching and cleanup** (`6768082`): Done in headless Chromium (SwiftShader); real GPUs, Safari and mobile untested. Lighting, shrink-fade, MagicBlock readback, rounded corners, blur and batching (GL calls per frame down 4-9x). Fixed the context leak, null `glGetString`, overwritten HDR/FSR settings, and white F12 screenshots. Not done: displacement textures and WebGL context-loss handling.
- **3e, frame pacing and gamepad input** (`68865df`): Done. Precise idle sleep (loop wake-ups per frame 2.9 to 1.1); frame prediction auto-enables with vsync on displays of 93 Hz or more; stick and D-pad no longer release each other's held directions (9 new tests, 68 total). Not measurable here: real high-refresh judder, physical controllers.

## Phase 4: WebGPU renderer for WASM (Done)

- **4a, foundation** (`5342a06`): Done in headless Chromium (SwiftShader); real GPUs, Safari, Firefox untested. `GPUVideoSystem` now runs on WebGPU through `external/XDL_wgpu`; WGSL is generated by `tools/build_shaders.sh` (naga). Runtime detection with `?renderer=` override and automatic WebGL 2 fallback (no adapter, no `navigator.gpu`, pipeline failure, lost device). Title, a normal level and a lit cave level match WebGL 2. See [webgpu.md](webgpu.md) for design and what is untested.
- **4b, parity checks and non-blocking frames** (`04a6958`): Done in headless Chromium (SwiftShader); real GPUs, Safari, Firefox untested. The frame loop no longer waits on fences (polled, XDL drops a frame when two are in flight); on SwiftShader frame time changed little (MagicBlock scene 143 to 83 ms, others within run-to-run noise). Fixed: every editor frame (blur backdrop) was rejected by WebGPU because XDL drops sampler bindings on a pipeline change. MagicBlock readback, F12, FSR and device-lost reload verified; HDR is hidden in the browser (options menu says so). Displacement textures are off in the shared renderer on every backend. Uniform ring peaks at 6 of 4096 pushes. Screenshots match WebGL 2. See [webgpu.md](webgpu.md).
- **4c, CI browser tests and link-order guard** (ced9aed): Done. `tools/check-wasm-link-order.sh` fails the WASM build (CMake post-build step, confirmed firing in a full `tools/local-build.sh wasm`) if stock `libSDL3.a` GPU code wins over XDL_wgpu. `wasm.yml` (Release entry) now runs the check explicitly, then three smoke variants (auto, forced WebGL 2, no `navigator.gpu`) and uploads each run's log and screenshot as `wasm-renderer-smoke`. The three commands passed locally (webgpu, webgl2, webgl2); the workflow itself has not run on GitHub. See [webgpu.md](webgpu.md).

Session handoff: [session-summary.md](session-summary.md).

## Phase 5: UX, editor, accessibility, localization (Done)

- **5a, script errors, key remap, pause menu, debugger** (c27a581): Done, tested headless only (84 unit tests, native and WASM smoke); no real gamepad or interactive menu session was available.
  - Squirrel compile and runtime errors now reach the in-game console as one `[SCRIPT ERROR] ...` line (with source, line and function) instead of the multi-line callstack dump; identical messages are limited to one per 5 s with a "repeated N more times" note (`script_error_filter`). In developer mode the console also pops open.
  - Keyboard: Pause (`Control::START`) is rebindable (defaults P and Pause kept); "Reset to Defaults" for keyboard and joystick menus (with confirmation); binding a key or joystick input that another action uses now asks "Replace / Cancel" naming that action instead of silently unbinding it. Raw joystick buttons show gamepad names ("Button 0 (A)") when a connected pad maps them. New `control/control_names.*`.
  - Config: rebound keys now survive save and load (all keys of a control are restored, e.g. arrows plus WASD; unbound controls stay unbound; old configs load). Joystick bindings are now stored and looked up independent of the SDL device id, which previously made saved and default manual bindings never match.
  - Pause-menu "Edit Level" removed: `Level.edit()` only toggles an already open editor, and the old path popped worldmap screens by hand.
  - Removed the inert script debugger (`--debug-scripts`, `enable_script_debugger`, `ENABLE_SQDBG`; its sources were never in the tree).
  - Not done: the default (SDL gamepad) mode still has fixed, non-rebindable buttons; accessibility and language-picker items of Phase 5 are still open.

- **5b, level editor** (b030b2c): Done, tested headless only (93 unit tests, native and WASM smoke); the editor UI was not driven interactively, so paste placement, the help dialog layout and the settings toggle have not been seen on screen.
  - Object copy/paste: Ctrl+C copies the object selected in the properties sidebar, else the one under the mouse; Ctrl+V pastes at the mouse (grid-snapped when snapping is on) as a new object, with undo. The object is stored as the same S-expression used in level files (`(supertux-objects (class ...))`, new `editor/object_clipboard.*`), kept in the editor and also put on the system clipboard. Objects with a path paste with their own copy of the path. Only single objects: the editor has no multi-select (the format and paste code already handle several). Tile copy/paste does not exist and is unchanged. No toolbar or menu entry: the toolbar is a fixed icon set and the editor menu is a file menu; the shortcuts are in the help dialog.
  - Shortcut help: "Ctrl+H" was documented as "Hide Triggers" but toggles draggable regions (ambient sound, wind, particle zone, invisible wall, comments), now "Show/Hide Draggable Regions". Ctrl+X (tool toggle) and Ctrl+D (reset zoom) match their code; the repeats in the script section are a different context (script text field, separate menu), so that heading now says "while editing a script line". Real double binding fixed: with a sidebar text box focused, Ctrl+X, Ctrl+D and Ctrl+H also fired the editor action while typing; they are now ignored there. Added Ctrl+C, Ctrl+V and Ctrl+Page Up/Down to the help.
  - Menu entry "Reset level" is now "Close Level" (same action as the existing entry; it closes the level and opens a blank one).
  - Render Light persists: the menu toggle and F6 now write `g_config->editor_render_lighting` (already in the config file, but unused and defaulting to off); the editor applies it while shown, and tests/leaving the editor still force lighting on. Default is on, as before.
  - Tests: `object_clipboard_test.cpp` (round trip, several objects, bad text, paste offset) and `editor_config_test.cpp` (save/load of the setting through PhysFS).

- **5c, accessibility** (fceb635): Done, tested headless only (112 unit tests; native Vulkan, WebGPU and WebGL 2 screenshots); no interactive play session, so assist gameplay (hit buffer, slow speed) and the flash reductions were not played through. New Options > Accessibility category (own icon); everything off / 100% by default, stored in a new `(accessibility ...)` config section, old configs load unchanged.
  - Colorblind modes (Off, Protanopia, Deuteranopia, Tritanopia): linear-light 3x3 daltonization matrix (Machado et al. 2009 simulation matrices plus the usual error-redistribution step, `video/color_transform.*`, unit tested). SDL_GPU and WebGPU: in the RCAS post pass (`gpu_fsr_rcas.frag`, UBO extended; all of `.spv/.msl/.dxil/.wgsl` regenerated with the pinned toolchain and `build_shaders.sh --check` is clean). With FSR off the post chain runs at full resolution with sharpening skipped (one extra full-screen pass). WebGL 2: a small end-of-frame pass over a copy of the window (`run_color_transform`). Same pixel values on WebGPU and WebGL 2 in Chromium. Metal and D3D12 shaders were generated but not run. The screenshot key (F12) includes the filter.
  - Captions: `play_sound("speech/...")` goes through `supertux/captions.*`; five clips (`tux_hello`, `penny_runt_01`, `tux_murp_01`, `tux_rap`, `tux_upset`) have translatable `_()` descriptions such as "[Tux raps to the music]" and a duration. They describe the sound, not quote it: the clips are not intelligible speech and no transcript exists in the repo. Shown bottom-center on a dark box, also in cutscenes.
  - Text scale 100/125/150%: TTF menu/HUD fonts (normal, small, big) are rebuilt at scaled sizes, menu row height follows, open menus rebuild on the next input pass (`MenuManager::queue_refresh`). Menus wider than the screen are drawn shrunk to fit (panel, items and mouse mapping), and menu help text now wraps to the screen width (it wrapped at a fixed 800 px before, wider than a 640 px window) with extra reserved height. Checked at 640x480 and 150%: main menu, Options, Accessibility, Video (the Video menu needed the shrink) and Extras. Bitmap-font debug mode and the console are not scaled.
  - High contrast HUD: coin counter, level time, game timer, in-level stats and world map status line get a dark rounded backing and a 2 px black outline (`supertux/hud_text.*`).
  - Assist mode: this game has no lives (dying costs coins at a checkpoint respawn, nothing else), so "infinite lives" is "Keep Coins on Death". "Hit Buffer": a shield absorbs one ordinary hit (enemies, spikes), keeps the power-up and gives the usual 1.8 s safe time, then recharges after 8 s of game time; pits, crushing and scripted kills are not absorbed. "Game Speed" 100/90/75/50% scales gameplay time only while a level is on top of the screen stack (menus, fades, world map and editor keep real time). Savegames and level records are unaffected and the options live only in the config: levels record coins, secrets, tuxdolls and time in game time, and the game has no achievements, so nothing is skipped or flagged. The existing debug "Game Speed" menu is a separate multiplier (its percent labels are inverted) and is untouched.
  - Reduce Flashes (new; before there was only the thunderstorm "Flash Intensity" slider, which stays): thunderstorm flash capped at 20% brightness with a 0.25 s fade-in and a gentler background swing, explosion light halved, invincibility sparkle size flicker and Tux/Yeti post-hit blinking slowed to at most 2.5 changes per second (was 20), item-pocket blink slower, candle, fireball and burning hay flicker steady.
  - Test aid: `SUPERTUX_AUTOTEST_KEYS` injects key presses into the autotest run (see [building-locally.md](building-locally.md)).
  - Not done: full-screen flash effects scripted inside individual levels, `Effect.fade_*` fades, tile electrify flashes and badguy light flicker other than the ones above; controller rumble; translating the new strings (the `.pot` is regenerated by CI tooling, not here).

- **5d, language picker and translation template** (2cb3f09): Done, tested headless only (119 unit tests; native Vulkan screenshots of the menu with and without the toggle, WASM build and smoke); the menu was driven with `SUPERTUX_AUTOTEST_KEYS`, not by hand.
  - Completion percent: each row reads "Name (NN%)" (a translatable `{name} ({percent}%)` format). The percent is translated non-fuzzy entries over all entries of `locale/<lang>.po` (header and obsolete `#~` entries skipped; plural entries use `msgstr[0]`), rounded down. The `.po` files ship in the data directory and are loaded at runtime, so there is no build-time data file (it would only go stale). They are parsed with a small line scanner (`supertux/menu/language_stats.*`) on the first opening of the menu and cached for the run; no `.po` is read before the menu is opened.
  - Threshold: locales under 50% (`HIDE_THRESHOLD_PERCENT`) are hidden by default; at the moment that is Hindi (India), Malayalam, Lithuanian, Vietnamese, Mandarin (`cmn`), Nepali, Traditional Chinese and Belarusian. A "Show all languages" toggle (shown only when something is hidden) lists them; it is not saved between runs. The language currently in use is always listed. Entries are matched by index into the language list rather than by recomputing a set walk, and the menu rebuilds in place on the toggle keeping the cursor on it.
  - Fonts: the menu used to create a new TTF font per language that needs a custom one, on every opening. Rows now use the shared default font, or a lazy proxy that loads the font file on first measure or draw; loaded fonts are cached by file, so `cmn`/`ja`/`zh` share one and later openings reuse them. Only visible rows can trigger a load. The cache is never destroyed on purpose (a static destructor after SDL_ttf shutdown crashed at exit).
  - Translation template: `makepot.sh` is the repo tooling (xgettext for `src` and the data `.stxt/.stoi/.stcd/.strf` files, then `msgcat`). `data/locale/messages.pot` had not been regenerated for a long time (still listed removed strings such as "Reset level" and "Hide Triggers"); it was regenerated with the same xgettext/msgcat commands (gettext 0.21 installed via apt; the level `messages.pot` part of the script was not run: it needs `python` and macOS `sed -i ''`). It now has the 5a to 5d strings and drops about a dozen obsolete ones. The `.po` files were not merged: the repo has no msgmerge step (translations come from Transifex via `.tx/config`), and no translations were invented. The old `translations` workflows were deleted in 2b, so nothing regenerates the template automatically any more.
  - l10n audit of 5a to 5c: all new user-visible strings already use `_()`. Fixed fragment concatenation: joystick "Button " + number and "Axis " + sign + letter (now `Button {}`, `Button {} ({})`, `Axis {}`; sign and axis letters are symbols and no longer translated), the editor help heading "Scripting Shortcuts" + " (" + "while editing a script line" + "):" (one string), and, from Phase 4, the renderer description "... Active backend: " + name (now `... Active backend: {}.`). Left as is: the editor help lines `"Ctrl+H = " + _("...")`, which is the pre-existing pattern (key combo literal, description translated) and only appends in one order.
  - Known cosmetic issue: in right-to-left rows (Arabic) the percent sign is drawn on the wrong side because the renderer has no bidi support; the number is still correct.
  - Deferred from Phase 5: a rebindable default (SDL gamepad) mode, flashes scripted inside levels, rumble (see 5a/5c); translating the new strings; automatic template regeneration in CI.

## Phase 6: Gameplay polish and content (Done)

- **6a, gameplay polish** (ba5cd71)
  - Line-of-sight raycast: `get_first_line_intersection` walked the tiles of the segment's whole bounding rectangle in 16 px steps, so a diagonal sight line was blocked by solid tiles in the rectangle's other corners (and the 16 px step against 32 px tiles was only correct by accident). It now uses a grid DDA (`src/collision/line_traversal.hpp`, honors the tilemap offset, visits exactly the tiles the segment crosses, nearest hit wins across tilemaps). `collision::intersects_line` (segment vs object box) now clips the segment against the box, so a line that starts, ends or lies entirely inside a box counts as a hit (the old edge test missed that). Signature and callers unchanged. Tests: `tests/unit/line_of_sight_test.cpp` (clear, blocked, diagonal past a corner, start/end inside a solid, offset, segment vs rect).
  - AngryStone: `collision_solid` ignored everything unless frozen; the wall-stop code was disabled in `#if 0` (it also used stale member names and compared the y normal with the wrong sign). So a charging stone kept pushing into the wall for the full second and `m_old_wall_direction` was never set, so the "do not charge into the same wall again" check in `IDLE` never worked. Now a hit in the attack direction (left/right/top/bottom flag matching the charge) returns it to idle, zeroes velocity, re-enables gravity and records the wall. While resting it uses `BadGuy::collision_solid` (zeroes velocity on landing instead of accumulating gravity). Hits from other sides during a charge are ignored.
  - Movement: no terminal fall speed existed for Tux. Added `MAX_FALL_SPEED = 1100` px/s (`player.cpp`, applied at the end of `handle_vertical_input`, so not while swimming or in stone form). With 1000 px/s^2 gravity that speed is reached only after falling about 605 px (19 tiles), far beyond any jump arc, so existing levels do not change; it only caps very long drops (line-of-sight and collision safety at low frame rates). It sits above buttjump (800) and slide (700) speeds. Walking start: the instant 100 px/s (`WALK_SPEED`) is applied in the air as well as on the ground, so a ramp would shorten standing jumps with a direction press and shift jump distances that levels depend on. Left as is. Ice friction not retuned; the factors are now named constants (`ICE_FRICTION_MULTIPLIER`, `ICE_SLIDE_FRICTION_FACTOR`, `ICE_STONE_FRICTION_FACTOR`, `ICE_ACCELERATION_MULTIPLIER`) with identical values.
  - Sounds (existing files only, all preloaded): jumpy bounce `hop.ogg`; igel roll wind-up `skid.wav`; rock landing `thud.ogg` (was `brick.wav`); snail guard `metal_hit.ogg`, retract `pop.ogg` (was `dartfire.wav`); weak block hay burning `flame.wav` (was `fire.ogg`). Door (`door.wav`, `locked.ogg`, `turnkey.ogg`) and key (`metal_hit.ogg`) already used dedicated sounds; their stale TODOs were removed.
  - Removed `Tile::GOAL` and its `goal` tileset attribute parsing (no tileset uses it; the 0x0008 bit is left unassigned). Removed 147 deprecated image/sprite files (about 6.9 MB) with zero references by full path or basename anywhere in the repo: 122 `*.deprecated.*` files (old background, decal, key, door, firefly, torch and bell art, tumbleweed, fish) and 25 files in `deprecated/` folders (unused lava bubble tiles, three old forest/halloween worldmap images and sprites, `icecave.png`). Kept: the 45 `*.deprecated.*` backgrounds still named by the fallback map in `src/object/background.cpp`, and the 208 files in `deprecated/` folders that the tilesets (`tiles.strf`, `ice_world.strf`, `worldmap.strf`) still load for old tile ids the editor converter maps.

- **6b, World 3 and World 4** (557b444)
  - Before: `data/levels/world3` and `world4` held only an `info` file and a stub `worldmap.stwm` (a header with a `***TODO***` background, no sector, no levels) plus a `messages.pot`. World 1 had a teleporter to World 2, but World 2 ended in a "To be continued..." message tile, so neither world was reachable. `preload_worldselect.nut` still registered all four worlds, so world select showed "???" icons for both.
  - World select rule (`src/worldmap/world_content.{hpp,cpp}`, used in `world_select.cpp`): a world is listed only if its worldmap has at least one playable level, i.e. a `level` object whose file exists and that is not an `auto-play` cutscene. Content based, no names. Worlds hidden this way log `Hiding world without playable levels`. Tests: `tests/unit/world_content_test.cpp` (empty map, missing files, cutscene-only map, shipped worlds 1 to 3 playable, world 4 placeholder is not).
  - Badguys registered in the factory but placed in no shipped level or worldmap (grep of all `data/levels`): `angrystone`, `ghoul`, `ispy`, `kugelblitz`, `plant`, `stumpy`, `toad`, `totem`, `willowisp`, plus `mole_rock` and `root`, which only exist as projectiles of `mole` and the Ghost Tree boss. The names `ghostflame`, `iceflame`, `icecrusher`, `poisonivy`, `skullyhop` and `spidermite` are backward-compatibility aliases of placed types.
  - World 3 "Tropical Paradise" is built: `worldmap.stwm` (island map, five level dots on a path, teleporter back to World 2), `worldmap.nut` (unlocks the world), five levels. World 2's end tile now teleports into World 3 (it replaces the "To be continued..." message; World 3's last tile shows that message instead). The levels use the existing forest tileset, backgrounds and music only; the geometry was generated by a script (not kept in the repo) that autotiles the ground exactly like the editor.
    - `jungle_gateway.stl` (Jungle Gateway): `stumpy`, `toad` (easy, three bonus blocks with an earth flower, secret area).
    - `totem_trail.stl` (Totem Trail): `totem` (pairs walk toward each other and stack), `stumpy`, `toad`.
    - `thorny_thicket.stl` (Thorny Thicket): `plant` (sleeps until Tux is near), low canopies, `stumpy`, `toad`.
    - `ruins_of_rage.stl` (Ruins of Rage): `angrystone` in stone halls, `totem`, `toad`; desert-style music.
    - `wisp_lagoon.stl` (Wisp Lagoon, night): `willowisp` (touch warps Tux back to the start), `ghoul`, `kugelblitz` ambushes dropped from above, a `midpoint` spawnpoint, `toad`, `stumpy`.
    - Not used: `ispy` (it only runs a script, and a trap for it was out of scope), `mole_rock`, `root`.
  - Level rules kept: spawnpoint `main`, an `endsequence` trigger with a `stoptux` trigger behind it and the rock house decal (same end as World 2), bonus blocks and coins, translatable titles `(name (_ "..."))`. Jump limits from `player.cpp` (jump -520 px/s, gravity 1000 px/s^2, so about 4 tiles up and 7 tiles across): gaps are at most 3 tiles, steps at most 2 tiles, ledges 3 tiles above the ground.
  - World 4 "Mountain Peak" was not built (budget). It keeps its placeholder worldmap, so the new rule hides it from world select.
  - Validation: `tests/unit/level_data_test.cpp` parses every `.stl` and `.stwm` in `data/levels` with the game's reader and checks every sector object against the object factory (this also guards the existing levels), that worldmap level files exist, and that each World 3 level has a spawnpoint `main`, a solid tilemap and an end trigger. The real `LevelParser` needs a video system (it loads sprites), so it cannot run in a unit test; instead each new level and the World 3 worldmap were loaded in the real game headless (`supertux2 <file>` with the smoke harness, no warnings logged) and screenshots taken. A grid reachability check (walk, step up 1, jump up 3 and 3 tiles across, drop) confirmed that the end trigger is reachable from the spawn in all five levels.
  - **The new levels are machine built and have never been played by a person.** Enemy placement, difficulty, secret areas and the feel of the Willowisp respawn all need human playtesting before release.

## Phase 7: Docs truth pass (Done)

- **7, docs truth pass** (5b74a6d): every user and contributor doc was checked claim by claim against the code, CI workflows and scripts. A link checker over all relative links and anchors in tracked `.md` files found nothing broken apart from one anchor case (`README.md#Community`). `supertux2 --help` was compared with the man page and the docs. No game code changed (help text included), so no new smoke run was needed; the native build, `test-build` and ctest were rerun at the end.
  - False or stale claims fixed:
    - README: the WASM renderer was described as WebGL 2 only (it is WebGPU with WebGL 2 fallback, `?renderer=`); "commit hash from the window title" (the title is just "SuperTux"; the hash is in `supertux2 --version`); "HDR is included" (only when the display reports it, never in the browser); upstream stable releases presented as this fork's; no Android or browser notes, no real minimum requirements, nothing on accessibility, language, worlds or the editor; "signed framework" wording for the macOS package test.
    - INSTALL: upstream nightlies at `download.supertux.org` and the upstream Actions page (replaced by the `test-build` release); "Ubuntu 22.xx or later" with `libsdl3-dev` (SDL3 packages need Ubuntu 26.04, as in CI); `--recursive` submodule advice without the XDL_wgpu cost; upstream clone URL on the Windows path; `README.md#Community` anchor case; no CMake, compiler or SDL version statement; no mention of the browser build or tests.
    - CONTRIBUTING: version "printed in the bottom left corner of the menu" (no such text exists); `master` branch; no mention of tests or the renderer to report.
    - Man page: `--debug-scripts` (removed in 5a); `--renderer` values `sdl, opengl20, opengl33` (only `gpu` exists, legacy names are aliases); missing `--disable-sfx` and `--editor` aliases; title and version said 0.7.0.
    - `docs/building-locally.md`: said the `binaries.yml` smoke step cannot pass because it lacks `--verbose` (it passes it); listed `SDL_SavePNG` as a submodule (it is vendored); shader section omitted WGSL.
    - `docs/webgpu.md`: status was "Phase 4b"; called WebGL 2 "unchanged"; did not say that a `#webgl2` hash is not read (only `?renderer=`).
    - `CHANGELOG-FORK.md`: no entries after 2026-10-31; "published at `website/public/downloads/`" (nothing is committed any more); "Planned next" (KosmicKrisp bundling, 4K textures) was long overtaken.
    - `ATTRIBUTION.md`: "Contribute > Credits" (the menu entry is "Credits"); a leftover paragraph about the AI-upscaled set, HDR groundwork and a planned Vulkan rewrite; "GPL-3.0-or-later" for all code (a few files say GPL-2-or-later; now stated plainly); XDL_wgpu missing from the third-party list.
    - `AI_DISCLOSURE.md`: said nothing player-facing was AI-made and named only OpenCode; now covers the December pass and the script-built World 3 levels.
    - `NEWS.md` (upstream notes, now labelled as such), `mk/android/README.md` ("Nightly APKs" now points at the release), `tests/README.md` (ctest and the harness), `installer/README.md` (licence line), website hero button text ("WebGL 2" now "WebGPU or WebGL 2").
  - Checked and left as is: `docs/android-signing.md` (matches `android.yml` and `build.gradle`), `installer/README.md` and `website/README.md` (installer built in CI and uploaded to the release, nothing committed), emsdk 6.0.3 (matches `wasm.yml` and `local-build.sh`), SDL versions, the CI step list in `docs/webgpu.md` (matches `wasm.yml`), workflow badges (every workflow exists), the user directory in the man page.
  - Not verified (no network or hardware): the external links (GitHub URLs, forum, Discord), the Pages URL of the browser build, and any claim that depends on a CI run on GitHub.
  - License: not resolved. Docs now say `LICENSE.txt` is GPL-3.0, that a few files carry GPL-2-or-later headers, and that the choice is open.

## Post-Phase 7: FSR world-only upscale (Done)

- **FSR world-only upscale** (5038a0a): FSR 1.0 now upscales only the game world, rendered at the preset's lower internal resolution. The HUD, menus, text, console, captions, dialogs and editor UI are drawn at native resolution after the upscale. WebGL 2 now has FSR too (it had none), with a GLSL ES 3.00 port of EASU and RCAS from `ffx_fsr1.h` (MIT notice kept); `fsr_mode` and `fsr_sharpness` are honored there.
  - Design: the compositor splits each frame into a world phase (non-overlay requests below `LAYER_HUD`, plus the lightmap) and a UI phase (layer at or above `LAYER_HUD`, or marked with `DrawingContext::set_ui()` / `UIScope`). New seam: `VideoSystem::ui_split_active()` and `begin_ui_phase()`. With FSR off the old single-phase order runs and no extra pass is added. Colorblind (Phase 5c) still covers the whole final image.
  - Classification: the shrink fade (layer 449, overlay) stays in the world phase so the HUD draws over the iris; `FadeToBlack`, the menu dim and blur and the editor blur are UI and sample the full-size image.
  - Details, pass layout per mode and backend: `docs/webgpu.md`, section "FSR 1.0: world-only upscale". Options menu help text says that menus, text and the HUD stay at full resolution.
  - Tests: 11 new unit tests (`tests/unit/fsr_test.cpp`): scale and rect math, phase classification, compositor order with FSR off (unchanged) and on, each request drawn once. FSR-off output matches HEAD pixel for pixel on native (level and editor scenes).
  - Not verified: real GPUs, HDR with the split frame (no HDR display here), Safari, Firefox.
  - Log fix: the WebGL 2 `prepare_fsr()` ended in an unbraced `if (...) log_warning << ...; else log_info << "WebGL 2: FSR ready"`. `log_warning` expands to a bare `if`, so the `else` bound to it and the info line could never print (FSR itself was working: with `fsr_mode` 4 in the saved config, a headless WebGL 2 run now logs the line at startup and renders the world visibly softer with the intro card text crisp). Braces added; no behavior change. The SDL_GPU backend reads `g_config->fsr_mode` every frame and has no such startup step.

## Post-Phase 7: faster loading (Done)

- **Faster loading** (56a93b6): the WASM build no longer blocks on the 320 MB data set, and native startup no longer decodes every tile image.
  - Measured (headless Chromium, local server, WebGL 2): bytes before first frame 309.5 MiB to 13.1 MiB; first frame cold 14.8 s to 1.8 s, warm 14.7 s to 1.0 s (0 bytes transferred); deployed size about 325 MB to 288 MiB. Native time to title (median of 3, xvfb plus lavapipe) 8.3 s to about 1.2 s.
  - Design: core pack (title working set), bulk pack (background, after first frame) and lazy files (music, large images, translations); gzip at build time, `DecompressionStream` in the page, content-hashed names, Cache Storage. The game suspends with Asyncify at `PHYSFS_openRead` (`--wrap`) until a missing file arrives; music plays after it arrives. Details: `docs/web-assets.md`.
  - Native: lazy `Surface` textures, tile images loaded only for tiles the level uses, one shared upload command buffer on all platforms, no per-sprite size queries.
  - Tests: `LazyAssetsTest` (6), `tests/web/test_web_assets.py` (16), `tests/web/assets.test.mjs` (9), all in ctest. Verified in the browser: title, a level with large lazy backgrounds, the editor, music decode.
  - Not verified: CI, GitHub Pages, a real network, real GPUs (native batching only on lavapipe), Safari and Firefox.

## Post-Phase 7: page redesign (Done)

- `f5a8a4b` Redesigned `web/supertux-shell.html` (the "The world is waking up" page) and the `website/` landing page around one wintry pixel-platformer look: night-blue surfaces, snow-white text, ice-blue accents, Tux's beak orange for actions, hard-edged 3px panels, and the game's own menu font (`SuperTux-Medium.ttf`, copied to `website/public/fonts/` with Varela Round; the shell links `../fonts/`, so `tools/web-assets.py` and `wasm.yml` handle a `fonts/` folder like `shots/` and `brand/`).
- Shell: every ID, hook and contract is unchanged (`#loading`, `#progress-bar`, `#progress-text`, `#loading-text`, `#loading-detail`, `#progress-track`, `data-stage`, `data-renderer-label`, `#error*`, `#canvas`, `#file-upload`). Progress is a pixel ice bar with a walking Tux on its edge. "Fetching more of the world" now adds `is-fetching` (sweeping bar, no percentage, short explanation). Same three screenshots on the loading page.
- Site: one visual system, no fade-in animations, no ticker, timeline, fake terminal, fake installer window or closing call to action. Install is one tabbed panel (Linux, Windows, macOS, Android, Browser); the Android USB installer is inside the Android tab and only loads its CDN libraries once opened. The renderer section is a table. All seven screenshots stay, with correct level captions (the old "Revenge in Redmond" card showed a World 2 level). Dropped the Fontsource packages.
- Copy fixes: 110 levels is now 107 (31 + 38 + 30 + 8; World 3 is called out as unplaytested), removed "a signed Windows setup is on the way", the unverified "650 MB installed" and the stale "main 9f0504a" and "Oct 2026" labels, and added honest test coverage and Android APK availability notes.

## Post-Phase 7: CI fixes (Done, not yet proven on CI)

- `45b28d8` Fixed the failing runs on main (48baf39): the WebAssembly, CI and Android workflows.
- vcpkg (WebAssembly Release and Debug, "Set up vcpkg"): `.github/actions/setup-vcpkg` used the runner image's `/usr/local/share/vcpkg`, whose tree is dirty, so `git checkout --detach FETCH_HEAD` aborted. It now always uses a private `$GITHUB_WORKSPACE/vcpkg` (the `root` input still overrides), checks out with `--force` and runs `git clean -fdx`. The binary cache path and key are unchanged.
- WebAssembly smoke steps "forced WebGL 2" and "no navigator.gpu" (`Cannot find module 'playwright-core'`): fallout only. They run under `!cancelled()`, so they ran after the vcpkg failure had skipped "Install Chromium", the step that does `npm install --prefix build/node playwright-core`. No change needed.
- CI `linux-test`, "Build unit tests": `tests/unit/level_data_test.cpp` used `std::sort` without `#include <algorithm>`. It only compiled locally because another header pulled it in; the CI GCC does not. Added the include.
- Android x86, x86_64 and arm64-v8a, "Install dependencies from vcpkg.json": openal-soft 1.25.2 failed to build because the runner's CMake scanned the host libstdc++ `std.cc` with the NDK clang (`'bits/stdc++.h' file not found`). armeabi-v7a passed only because it was restored from the binary cache. The four Android triplets are overlaid from `mk/android/vcpkg-triplets/` with `CMAKE_CXX_MODULE_STD=OFF` and `CMAKE_CXX_SCAN_FOR_MODULES=OFF` (`--overlay-triplets` in `android.yml`). This changes the package ABI hashes, so the Android binary cache is rebuilt once.
- Game Binaries: Linux, Windows and publish passed; the macOS job never got a runner (no steps, cancelled after 15 minutes), which is not a code problem.
- Deploy review of `wasm.yml`: built `website/` with `VITE_BASE=/supertux-remastered/` and a stub `build/dist`; the `publish/` layout, the play link (`wasm/supertux2.html`, relative), the site asset URLs, the shell's `../fonts` and `../shots` and `tools/web-assets.py prune --dry-run` all resolve. No change needed.
- Not verified: every workflow and the deploy itself need a real CI run; the Android fix is a diagnosis from the logs, not reproduced locally (no NDK).

## Post-Phase 7: remaster identity (batch A) (Done)

- `536928f` Gave the fork its own face without touching the original team's art or design.
- Title screen: the logo image is untouched; "Remastered" is drawn under it in `Resources::big_font` (ice-blue with a dark shadow), centered, at `LAYER_GUI+`, so it is UI (native resolution under FSR) and follows the Accessibility text scale. When a larger text scale makes the main menu taller, the logo, hat and subtitle lift just far enough that the subtitle is not hidden. The bottom-left copyright keeps the Devel Team line and adds "SuperTux Remastered, a fan remaster. Not an official SuperTux release." (anchored to the text height, so the extra line fits).
- Window and app names say "SuperTux Remastered": the SDL window (`SDL_CreateWindow` and `set_title`), `supertux2.desktop.in`, the AppStream `<name>`, the Android `app_name` and the `mk/emscripten` page title. Unchanged on purpose: `PHYSFS_getPrefDir("SuperTux","supertux2")`, save paths, the binary name, the AppStream and Android application ids.
- Credits: `data/credits.stxt` ends with a "SuperTux Remastered" chapter (thanks to the original team and community, unofficial fan remaster, maintainer Peter5235252, AI-assistance disclosure consistent with `AI_DISCLOSURE.md`, highlights). The original credits are untouched.
- New default title level `data/levels/misc/menu_remastered.stl`: a night-to-dawn winter scene (gradient sky, stars, moon glow, rose-tinted clouds, existing Antarctic parallax layers), terrain cut from the original `menu.stl`, old Tux and Penny at their retro picnic, the retro Nolok statue between two snow pillars, an igloo and snowmen, snow always falling. Only existing tiles, backgrounds, decals and the existing title music. Tux survives the loop (4+ wraps, no death in a 9000-frame run). `menu.stl` stays, because World 1's `info` still names it. `tools/web-core-files.txt` lists the new level's assets.
- Leftovers cleaned: `levels/misc/menu_forest.stl` (World 2's title level, which did not exist) now exists, in the same spirit with forest assets; Revenge in Redmond's `intro.txt` and `outro.txt` point to a new `images/background/retro/intro.png` composed from the three existing retro Arctic layers on a dusk gradient (the missing `retro/intro.jpg` is gone); the dead `treasure_init()` (no callers in `data/` or `src/`) is removed from the World 1 and World 2 `default.nut`; the World 1 intro's two "TODO" dance moments are filled with a bounce, shuffle and kicks that add up to the same waits, so the song sync is unchanged; World 4's worldmap uses `default.png` and author "SuperTux Remastered" (still no levels, still hidden); the `\\n` in `yetiwin_cutscene.nut` is a real newline escape again and matches the existing translations.
- Verification: native build, `test-build` with all 157 ctest cases green, native `smoke`, `wasm`, `wasm-smoke` (WebGPU) and forced WebGL 2 `wasm-smoke` all pass with no `[assets] waiting` line; the title screen was captured native (1280x720, 1920x1080, text scale 150) and in both browser renderers; a 9000-frame title run looped several times without Tux dying; the World 1 intro ran to its end with no script errors; the credits chapter and the Revenge in Redmond scroller background were rendered. Finding: the two Revenge in Redmond `.txt` files are read by an in-level `textscroller` object, which never loads their `background` key, so the missing image was never actually drawn; the new `intro.png` only makes the reference valid (the `TextScrollerScreen` path was checked with a temporary level).
- Tests: `tests/unit/data_references_test.cpp` checks every `title-level` in `levels/*/info`, the default title level, every worldmap `bkg` (and no `TODO`) and every text scroller background exist.
- `messages.pot` (main) and the `misc`, `world1`, `world2` level templates were regenerated with the `makepot.sh` commands.

## Post-Phase 7: World 3 story and finale (batch B) (Done)

- `8c01791` World 3 got a story, a finale and a worldmap pass, using only existing art, music and sounds.
- Story beats, all in the voice of the World 1 and World 2 cutscenes (third-person captions, Nolok in his smug-letter style), all skippable (`start_cutscene()` / `end_cutscene()`, Escape):
  - `tropics_arrival` (worldmap node at the start, auto-play): Tux and a few Granito (World 2 ends with "they soon made their way to the tropics") reach the jungle; the Granito wave goodbye; Tux finds a new note on a sign. Nolok: "Still alive? I am almost impressed... You made friends with rocks. Adorable... Penny is a terrible houseguest, she keeps asking for her fish." About 51 s.
  - `midway_note` (node between Thorny Thicket and Ruins of Rage, auto-play): a second note ("Past the lagoon is my hideout. Knock first. Hard.") and, under it, the fish from the World 1 picnic: Penny is leaving fishcrumbs. About 38 s.
  - `nolok_finale` (node after Wisp Lagoon, auto-play): Tux meets Nolok in person (the existing Nolok sprite, the "evil Nolok" jingle, the Nolok statue decal and a cave from existing forest decals). Three lines of dialogue in his letter voice; he leaps away ("strategic withdrawal, not a retreat... we will meet again") and leaves a last note, so nothing is killed and the story stays open. Tux and Penny are reunited (Penny's `penny_runt` speech clip, captioned `[Penny answers]`, plus `tux_murp_01`), a "The End... for now." card, then the credits roll. About 59 s before the credits.
- Credits chaining: `load_level("levels/misc/credits.stl")` (an existing script call) pushes the credits level on top of the finale; when the credits screen pops itself the finale resumes and calls `Level.finish(true)`, so the node is marked solved and Tux lands back on the World 3 map.
- Worldmap (`data/levels/world3/worldmap.stwm`): the three story nodes (`auto-play`, the same invisible-sprite flags as the World 1 and World 2 cutscene nodes); "To be continued..." replaced by a passive map message on the way to the hideout ("Nolok's hideout is just ahead. Penny is close!"); a ruin beside Ruins of Rage and a tower at the end (Nolok's hideout) from the existing worldmap tiles, in a new `ruins` tilemap; the music is the tropical `tropicalbreeze` track; the `main` spawn walks east so the arrival cutscene starts by itself. The finale is only reachable after all five levels (the path is linear and every level node must be solved to walk past it). `worldmap.nut` is unchanged (it unlocks the world in the world select).
- Tileset and background: no tropical worldmap tileset or world-select background exists (`images/worlds/background/` has `default`, `forest`, `icyisland`; the only worldmap tiles are snow, ice cave, forest, structures). `/images/ice_world.strf` is the single shared worldmap tileset that also holds the forest land and the ruin and tower structures World 2 uses, so it stays, and `forest.png` stays as the world-select background. The five levels already use the forest backgrounds and tropical or forest music; they were not touched.
- Floating decals fix: in the first draft the Nolok statue, the cave and the sign hung about 20 units above the ground (decal `y` was computed as ground top minus image height, but the grass tiles draw lower than that, so the decals looked like they floated; the background mountains were checked at 16:9, 16:10 and tall windows and are not affected, see below). The decals now sit 24 units lower, Nolok 11 units lower. Checked every cutscene (World 1, World 2, Revenge in Redmond, World 3) at 1280x720, 1920x1080 and 520x780: speed-0 panoramas are screen-centred and opaque to the image bottom, so they cannot detach from the ground, FSR is off by default and not involved, and the camera zoom resets the scale for speed-0 layers. No engine change was needed for that.
- Engine fix found while testing the credits chain: the scripting call `load_level()` pushed a `GameSession` without calling `restart_level()`, so the new session had no level and the game crashed on its first update. It was never used by any shipped script before this batch. `src/squirrel/supertux_api.cpp` now calls `restart_level()` before pushing. The finale sector also sets `init-script-run-once` so the finale does not restart when the credits hand control back.
- Tests: `LevelDataTest.world3_levels_are_finishable_by_construction` now also accepts a cutscene level that ends with `Level.finish()` in its script instead of an endsequence trigger.
- Verification: native build, `test-build` (160 of 160 ctest tests pass, including the new ones), `smoke`, all eight World 3 levels render with a clean log, the three cutscenes run start to finish with no script errors (arrival 51 s and midway 38 s exit by themselves, the finale plays 59 s and then the credits), skip with Escape works, skipping the credits returns to the finale which finishes, and the worldmap starts the arrival cutscene by itself. `wasm` builds, `wasm-smoke` passes on WebGPU (auto) and on forced WebGL2; the new strings are in `data/levels/world3/messages.pot` (regenerated with the `makepot.sh` commands, which also picked up the five World 3 level names that were missing from it).
- Tests: `tests/unit/data_references_test.cpp` also checks every worldmap level node's file exists, every `import("levels/...nut")` in a level or worldmap resolves, and the World 3 story nodes are auto-play with the finale after the last playable level.
- Web assets: nothing to change. `tools/web-core-files.txt` is the title screen only; the new `.stl` and `.nut` files are small and join the bulk tier, the music is already used by the levels.

## Post-Phase 7: Retro Vault (batch C) (Done)

- `25dc96c` A gated bonus world, "Retro Vault", with four short levels, an intro and an outro, built only from existing art, music and sounds (the retro tiles, the retro tunes and the old Tux, Penny and picnic decals). A previous agent left it as an unbuilt WIP commit (`abe3996`); it was reviewed as untrusted, kept where sound, fixed where not.
- Levels (`data/levels/retro_vault/`): `welcome_back` (flat ice, a first pit, friendly), `cold_feet` (floating ice blocks over water, a secret), `cave_of_early_builds` (cave tiles, a secret chamber), `fortress_of_fond_memories` (stone fortress, short, two spiky enemies, the goal). Each has a pit trigger that plays the old fall sound, plus an end sequence. Intro and outro are text-scroller cutscenes.
- Unlocking: the world's `info` file sets `(unlock-worldmap "/levels/world3/worldmap.stwm")` and `(unlock-level "nolok_finale.stl")`. The Contrib menu shows the vault locked until the player has solved `nolok_finale.stl` on the World 3 map in Story Mode (read from the `world1` savegame), and says "Finish the story in Story Mode to unlock!". Developer mode unlocks everything. The existing `tuxdolls-required` key still works and combines with the story requirement (both must hold).
- Engine (small): `World::is_unlocked()` (pure, unit-tested), the two new info keys in `world.*`, `Savegame::is_level_solved()` in `savegame.*`, and a `story_locked` display state in `sorted_contrib_menu.cpp`.
- Fix kept from the WIP, unrelated to the vault: in `main.cpp` the `--spawn-pos` handling dereferenced a null sector; it now runs after `restart_level()`.
- Fixes made in review: intro and outro scrollers never appeared (the level init script ran before the level screen was on the screen stack, so the scroller was pushed beneath it; a `wait(0.2)` fixes it); a stray worldmap tile; a floating block over a pit in `cave_of_early_builds`; herring and picnic decals sitting 3 px above the ground (now flush); `(target-time 60)` removed from the two cutscene levels; the new menu string added to `data/locale/messages.pot`; `data/levels/retro_vault/messages.pot` regenerated.
- Also fixed (batch B follow-up, checked at 1280x720): the Nolok letter on the signpost in `tropics_arrival.stl` and `midway_note.stl` sat 2 px high (`y 638` to `640`).
- Tests: `tests/unit/world_unlock_test.cpp` (5 tests) and five retro vault tests in `tests/unit/data_references_test.cpp` (gated world with a title level, worldmap nodes, levels parse and have a goal, every referenced asset exists, every retro tune is used).
- Web assets: `tools/web-assets.py` and `tools/web-core-files.txt` are unchanged. The vault files fall into the bulk tier and the core list stays at 239 files.
- Verification (headless: Xvfb, lavapipe, headless Chromium): `native`, `test-build` (170 of 170 ctest tests pass), `smoke`, `wasm`, `wasm-smoke` (WebGPU) and forced WebGL2 `wasm-smoke` all pass with no `[assets] waiting`; the menu was screenshotted locked and unlocked with test savegames and the vault launched from it; all four levels, the worldmap, intro and outro were screenshotted and checked for floating objects; each level's end sequence was run.
- Not verified: no person or bot played any level start to finish. Fairness rests on jump-distance reasoning (standing jump about 4.2 tiles high, gaps kept well under run-jump range) and the end-sequence runs.

## Post-Phase 7: records, Tux Doll shelf, achievements (batch D1) (Done)

- `3f59919` A "Records" screen in the main menu, a Tux Doll shelf on it, and 13 local achievements with an unlock toast, all built on data the game already saves. A previous agent left it as an unbuilt, unreviewed WIP commit (`c6b57b3`); it was reviewed as untrusted, kept where sound, reworked where not. No network, no outside service, no new art or sounds (the existing 1up Tux Doll sprite is the shelf doll, the achievement icon and the toast icon).
- Where it sits: between "Level Editor" and "Credits" in the main menu. It is a look-back screen like Credits, and it must not crowd "Start Game", "Contrib Levels" or "Options". It is reachable without a save.
- Records screen (`src/supertux/menu/records_menu.*`, data in `src/supertux/records.*`): the shelf (one Tux Doll per world, bright with a gold count when every level of the world is perfect, otherwise dim with "N of M perfect"), one row per world ("N of M solved"; each opens that world's details), a "Collected" line (coins, secrets and the global Tux Doll count from `PlayerStatus`), and the achievements list. A world's details screen shows solved, perfect, coin, secret and Tux Doll totals and, for every finished level, its best time and target time (best time turns green on or under the target). Worlds: Icy Island, Rooted Forest, Tropical Paradise, Bonus Island I, Revenge in Redmond, and the Retro Vault once `World::is_unlocked()` (the same rule as the Contrib menu; developer mode opens it). While it is locked there is one "Finish the story to unlock" row instead.
- Data sources (nothing is tracked twice): per-level `Statistics` as saved in each worldmap sector of the savegame (`coins-collected`, `secrets-found`, `tuxdolls-collected`, `time-needed` and the two `-total` keys), the `solved` and `perfect` flags, and `PlayerStatus::tuxdolls`. The story worlds share the `world1` savegame; the other worlds each have their own. `Savegame::get_worldmap_level_states()` reads them. Worldmap files give the level list (auto-play cutscene nodes are not counted); a level file is opened only for levels the player finished, to read its name and `target-time`, so a fresh save reads no level file. It works with no save, a partial save and a complete save (screenshots below).
- Achievements (`src/supertux/achievements.*`): Yeti or Not (beat the Yeti), Leaf It to Tux (beat the Ghost Tree), The End... For Now (finish the story), Snow Business (every secret in Icy Island), Picture Perfect (perfect a level), Shelf Life (perfect every level of a world), Penguin of Means (1000 coins), Flip Out (a backflip), Bottoms Up (50 buttjump bounces), Not a Scratch (finish a level, played for 15 seconds or more, without being hit), Down Memory Lane (step into the Retro Vault), Back in the Day (finish the Retro Vault), Smells Fishy (Penny's fishcrumbs). Locked ones show "???" with a vague hint. Conditions are pure functions of a `Progress` snapshot, so they are unit-tested.
- Persistence: in the config file, per profile, as an `(achievements (profile (id N) (unlocked ...) (coins ...) (buttjumps ...) (backflips ...) (hitless ...)))` section (`Config::achievements`). The config, not a savegame, because creating a savegame while a game runs replaces the script `state` table the running game uses. Unlocks are never taken back (deleting a savegame does not re-lock them). Progress from before this build is picked up when the Records screen opens (it shows one summary toast, not one per achievement). Coins are summed from the best run of each finished level, and the larger of that and the savegame sum is used.
- Toast: top centre, the Tux Doll icon, "Achievement unlocked!" and the title; slides in and out, stays 4.5 seconds (7 with captions on); with Reduce Flashes it appears and disappears in place; the high-contrast HUD makes the panel opaque with a solid border. It is drawn from the screen manager with real time, so it keeps going over menus and pauses, and several unlocks queue.
- Hooks (minimal, no gameplay change): `player.cpp` (counts a backflip the player did; notes a hit in `kill()` after the safety checks; notes a buttjump bounce; a 0.15 s `m_buttjump_grace` timer that only the counter reads), `badguy.cpp` (one line: a buttjump kill), `game_session.cpp` (one line: a level restart from the start forgets earlier hits), `worldmap_sector.cpp` (hands the finished level and the worldmap's level states over after the worldmap saved), `screen_manager.cpp` (draws the toast). Nothing is counted in the editor.
- Accessibility: all text scales with the text scale setting (checked at 150%); the Records menus scroll with the arrow keys when taller than the window, and start at the top; the shelf names are split evenly over two lines.
- Reviewing the WIP: kept the achievement logic, the savegame reader, the aggregation, the config store, the toast and the tests. Redone: the Records menu layout (the first version overflowed at 150% text, put help text over its own rows, had a doll shelf whose labels turned blue on focus and a separate "Best Times" level) and one toast sentence. Fixed: the global Tux Doll count now comes from `PlayerStatus`. Nothing suspicious was found: no network calls, no scripts, no edits outside the listed files; `data/locale/messages.pot` was regenerated with the `makepot.sh` xgettext commands.
- Tests: `tests/unit/achievements_test.cpp` (conditions, thresholds, config round trip, per-profile data, runtime counters, the hit and hitless rules, the catch-up toast) and `tests/unit/records_test.cpp` (aggregation, worldmap and level readers, the shipped worldmaps and the story nodes the achievements rely on).
- Not verified: no person earned an achievement in play. The backflip, buttjump and hit hooks are checked by code review and unit tests of the counters, not by a scripted playthrough (the headless key injector could not sequence "duck, then jump"). Whether every Icy Island secret can be found in the best run (Snow Business) rests on the level data.

## Post-Phase 7: Museum, jukebox and gallery (batch D2) (Done)

- `00265da` A "Museum" submenu on the Records screen with a jukebox and a "Then and Now" gallery. No new art, music or sounds; no network.
- Where it sits: on the Records screen, between the world rows and "Achievements". It is a look-back screen like Records and Credits, it works with no save, and it keeps the main menu at its current length. The main menu was the alternative; it would add a ninth row for something most players open once.
- Jukebox (`src/supertux/museum.*` for the data, `src/supertux/menu/museum_menu.*` for the screens): Museum, then Jukebox (six groups with "N of M"), then a track list per group. A group is the folder in `data/music/` (Antarctic, Forest, Castle, Tropical, Misc, Retro). Titles and composers are read from the `.music` descriptor (`title`, `authors`); 32 of the 52 descriptors have no title, so the file name is made readable ("forest_midday_alt" gives "Forest Midday Alt"), and 8 name no composer ("Composer unknown"). Unlocked tracks come first, by title; locked ones read "???" with a lock icon, and the help line under the menu says how to unlock them. Select a track to play it (the row turns to "Stop" in green) and select it again to stop. A "Now playing" block shows the title and "by <composer>". The music that was playing (the title music) returns when the last jukebox menu closes.
- Which tracks are listed: the 52 tracks that a shipped level, worldmap or script plays, plus the invincibility theme (heard with a star). 20 descriptors in `data/music/` are played by nothing (for example `voc-*`, `salcon`, `jewels`, `battle_theme`, `halloween_1`); they are left out because a locked row nobody can ever unlock would be a tease. A unit test fails if a level starts using a track that is not in the catalog.
- Unlocking: `SoundManager::play_music` calls `museum::note_music_played` for each non-empty track once music is enabled, so a track unlocks when it starts in a level, a worldmap, a cutscene, the credits, or the title screen (the title music is heard from the first launch). Jukebox previews are not counted, so developer mode cannot unlock the list for good. The retro tracks are open once the Retro Vault is (`records::Data::vault_locked`, the same rule as the Contrib menu); developer mode opens everything. Heard tracks are stored in the config file, per profile, as `(museum (profile (id N) (heard "antarctic/midday" ...)))` (`Config::museum_heard`), next to `(achievements ...)`.
- Browser build: the jukebox calls `play_music` and never waits for a file. The sound manager plays silence and starts the track when it arrives; the "Now playing" block shows "The band is warming up..." while `SoundManager::is_music_pending()` is true. Descriptors are in the core pack. The gallery reads only the two images on the page being shown.
- Gallery: six pairs (Tux, Penny, coins, bonus blocks, Nolok's statue, the title screen), one per page with "Next" and "Previous"; Left and Right turn the page too. Pixel art uses a nearest-neighbour sampler (a texture made for the whole image region, so it does not share the smoothed copy the game may hold), one whole-number scale for both images of a pair, and a shared floor line; the two smooth images (title card and logo) are scaled to fit. Captions say only what the data shows (the classic side is the `retro` art, and the title card shows "Revenge in Redmond"); no dates or versions. The classic music descriptor's own title ("SuperTux 0.0.4 music") shows in the Retro group.
- Accessibility: all text and the image plates follow the text scale setting (checked at 150%; the image plate grows at half the rate so a page still fits a 1280x720 window); High Contrast draws locked rows at full strength and gives the plates a white border; the menus use the same keyboard, gamepad and mouse paths as the rest of the game. Captions (`Captions::`) cover narration clips only, so music changes are not captioned; the on-screen "Now playing" block is the visual cue.
- Tests: `tests/unit/museum_test.cpp` (17 tests): catalog against the shipped music files and levels (every played track is listed, every listed track is played), descriptor reading and titles, composer text, path to key, the unlock rule, the config round trip, hearing a track per profile, previews not counting, and the gallery pairs.
- Strings: `data/locale/messages.pot` was regenerated with only the global-strings block of `makepot.sh` (the per-level pots were not touched). It also picks up one stale D1 string ("{} earned along the way").
- Verification (headless: Xvfb, lavapipe, headless Chromium): `native`, `test-build` (224 of 224 ctest tests pass), `smoke`, `wasm`, `wasm-smoke` (WebGPU) and forced WebGL2 `wasm-smoke` all pass, with no `[assets] waiting` line. Screenshots (native, 1280x720) of the Museum, the jukebox on a fresh profile and with seeded progress, a track playing, the retro group in developer mode, all six gallery pages, 150% text scale and High Contrast were checked and the layout was iterated (bottom-aligned sprites, integer scale, 150% height).
- Not verified: no person played a level and then opened the jukebox; unlocking by play is covered by unit tests and the seeded configs, not a played level. The browser jukebox (silence until a lazy track arrives) and the gallery were not opened in the browser, only the first frame; the "arrives later" path is the existing, already-tested sound manager path. Audio was a null device, so nobody listened.

## Post-Phase 7: Nolok's Menagerie (batch D3) (Done)

- `pending` A second gated bonus world, "Nolok's Menagerie" (`data/levels/menagerie/`), that gives the original team's never-used enemies a home. Four short levels, an intro, an outro and a worldmap, built only from existing art, music and sounds (castle tiles, the ice and forest castle backgrounds, tracks already in the museum catalog).
- Levels: `chilly_embers` (ice and ghost flames orbiting over a castle floor; a fire flower and firegrow blocks come first, because ice flames die to fireballs and ghost flames are immune), `bullseye_hall` (cannon dispensers firing darts, plus a treasure ledge of heavy coins), `pebble_dash` (floor-level "rock vents" that pop `mole_rock` up and down, each marked by a crack decal), `eyes_on_the_prize` (a wall-mounted `ispy` that wakes a named cannon when it spots Tux; cover walls block both sight and darts; heavy coins at the end). Each level teaches its enemy with info blocks and a safe stretch first.
- Placed: ice flame, ghost flame (as `flame` types), dart (inside cannon dispensers), mole_rock (inside point dispensers), heavycoin, ispy. Not placed: `root`, a one-shot that fires when Tux is 1280 px away, so it only makes sense as a child of `root_sapling` (already in World 2). The legacy aliases `ghostflame`, `iceflame`, `spidermite` (tarantula, in bonus1), `poisonivy` (viciousivy, in World 2), `skullyhop` and `icecrusher` are not placed under those names.
- Unlocking: the same rule as the Retro Vault (`unlock-worldmap "/levels/world3/worldmap.stwm"`, `unlock-level "nolok_finale.stl"`), so it opens when the story is finished. A rule such as "finish the Retro Vault first" would need the world rule to read another world's savegame, which means engine changes; story-only keeps one rule for both bonus worlds.
- Records: the Menagerie has a row like the other worlds. While it is locked it shows one extra row, "Finish the story to unlock" (`records::Data::locked_titles`, `records_menu.cpp`).
- Achievement: "Meet the Creatures" (finish every level in the Menagerie, cutscenes excluded), the 14th local achievement.
- Tests: `tests/unit/data_references_test.cpp` has six Menagerie tests (gated world, worldmap nodes, levels parse and have a goal, every asset exists, the unused creatures are all placed, ispy scripts name real cannons); `tests/unit/achievements_test.cpp` covers the new achievement.
- Strings: `data/locale/messages.pot` regenerated with only the global block of `makepot.sh`; `data/levels/menagerie/messages.pot` is new.
- Verification (headless: Xvfb, lavapipe, headless Chromium): `native`, `test-build` (231 of 231 ctest tests pass), `smoke`, `wasm`, `wasm-smoke` (WebGPU) and forced WebGL2 `wasm-smoke` all pass. Every level was screenshotted at several x positions and checked for floating objects; the locked and unlocked Contrib menu, the worldmap, intro and title beat were screenshotted and the world was launched from the menu; the end sequence was run.
- Not verified: no person or bot played any level start to finish. Fairness rests on jump-distance reasoning (jumps of at most 3 tiles against about 4.2 to 5.2 available, a continuous floor, no pits) and behavior prototypes (dart height against big and small Tux, rock-vent period of 1.7 to 2.5 s against 0.8 s of airtime). The Records screen with the new rows was covered by code and tests, not a screenshot.

## Commit log

| Commit | What |
|---|---|
| `8b0bf86` | Phased improvement plan |
| `cc58ffb` | Phase 0: local build and smoke-test harness |
| `e73b8b4` | Phase 1A: TLS, rename leak, safe process spawning, null checks |
| `0676697` | Phase 1B: options menu fixes |
| `5ba89e4` | Phase 1C: jump buffer, backgrounds, script calls, coin drain, Plant |
| `556fc9c` | Phase 1D+E: touch controls, haptics, audio streams |
| `add4a67` | Phase 1F+G: editor save errors, community links |
| `335f39c` | Progress tracker added |
| `6def676` | Phase 2a: unit test suite (59 tests), `Color::YELLOW` fix |
| `d582867` | Phase 2b: CI fixes, single release publish, workflow cleanup |
| `e774484` | Phase 2c: persistent Android signing, per-run versionCode |
| `c778691` | Phase 2d: vcpkg manifest as single dependency source, packaging cleanup |
| `08edc3d` | Phase 2e: reproducible shaders, fail-closed installer, clang-tidy (2 bugs fixed), ccache |
| `2b428f1` | Phase 3a: lighting works on SDL_GPU |
| `5e9539d` | Phase 3b: shrink-fade, MagicBlock readback, rounded corners, blur |
| `d4eb32e` | Phase 3c: SDL_GPU draw batching, about 2x faster frames on lavapipe |
| `6768082` | Phase 3d: WebGL2 lighting, effects, batching, screenshot fix |
| `68865df` | Phase 3e: frame pacing, gamepad/D-pad ownership |
| `5342a06` | Phase 4a: WebGPU renderer for WASM, WebGL 2 fallback |
| `04a6958` | Phase 4b: WebGPU parity checks, non-blocking frame loop, blur fix |
| ced9aed | Phase 4c: CI renderer smoke runs, link-order check in CI, docs |
| c27a581 | Phase 5a: script errors in console, key remap (pause, reset, conflicts, names), hide pause-menu Edit Level, remove script debugger |
| b030b2c | Phase 5b: editor object copy/paste, shortcut help fixes, Close Level rename, persistent Render Light |
| fceb635 | Phase 5c: accessibility (colorblind palettes on all renderers, captions, text scale, high-contrast HUD, assist mode, reduce flashes) |
| 2cb3f09 | Phase 5d: language picker (completion percent, hide under 50%, lazy shared fonts), regenerated messages.pot, l10n string fixes |
| ba5cd71 | Phase 6a: exact line-of-sight raycast, AngryStone wall stop, terminal fall speed, dedicated sounds, deprecated asset cleanup |
| 557b444 | Phase 6b: world select hides worlds without levels, World 3 (worldmap and five levels), World 2 to World 3 teleporter, level data tests |
| 5b74a6d | Phase 7: docs truth pass (README, INSTALL, CONTRIBUTING, man page, docs, changelog, attribution), final tracking |
| 5038a0a | Post-Phase 7: FSR world-only upscale (UI at native resolution), FSR on WebGL 2 |
| 10833df | Post-Phase 7: fix unbraced if/else that hid the WebGL 2 "FSR ready" log line |
| 56a93b6 | Post-Phase 7: faster loading (web asset tiers, lazy textures, cached packs) |
| f5a8a4b | Post-Phase 7: page redesign (loading page and GitHub Pages site) |
| 45b28d8 | Post-Phase 7: CI fixes (private vcpkg root, missing include, Android triplet overlay) |
| 536928f | Post-Phase 7: remaster identity (batch A): title subtitle and level, window names, credits chapter, dangling-reference cleanup |
| 8c01791 | Post-Phase 7: World 3 story and finale (batch B): arrival, midway and finale cutscenes, tropical map pass, credits chaining |
| 25dc96c | Post-Phase 7: Retro Vault (batch C): four levels, intro, outro, story-gated unlock, tests |
| 3f59919 | Post-Phase 7: records, Tux Doll shelf, achievements (batch D1) |
| 00265da | Post-Phase 7: Museum, jukebox and gallery (batch D2) |
| pending | Post-Phase 7: Nolok's Menagerie (batch D3): four levels for the unused enemies, story-gated unlock, Records row, achievement, tests |

## Open decisions for the owner

Collected from every phase and deduplicated. Nothing here blocks the code; each is a call or a test only a person can make.

**Release and CI**

- Android signing key (Phase 2c): generate one and add the four repo secrets, following [android-signing.md](android-signing.md). Until then, Android builds are not published.
- CI proof on `main` (Phases 2b to 2e, 4c): the workflow changes (`binaries.yml` publish job, Windows, macOS signing, `ci.yml`, `lint.yml` with clang-tidy, `shaders.yml`, `installer.yml`, the `wasm.yml` renderer smoke steps) are only proven locally. Push to `main`, or dispatch each workflow by hand (a dispatch on this branch will not publish, since publishing is main-only).
- Metal (MSL) and Direct3D 12 (DXIL) shaders (Phases 2e, 3, 5c): regenerated and compiled but never run; they need one run each on a Mac and a Windows machine.

**License and disclosure**

- GPL-2-or-later headers vs. the GPL-3 `LICENSE.txt` (`CMakeLists.txt`, a few `mk/cmake` files, `src/math/aatriangle.cpp`, `src/object/player.cpp`, `src/util/reader.cpp`, `tests/unit/st_assert.hpp`, some tools). Not contradictory, but choose deliberately: relicense those headers, or keep them and state the split. The docs describe the current state only.
- AI disclosure for World 3 (Phase 7): the five levels were laid out by a script. Decide whether that needs a disclosure for any storefront release; `AI_DISCLOSURE.md` says the question is open.

**Gameplay and content**

- World 3 (Phase 6b): playtest all five levels (difficulty, enemy placement, secrets, the Willowisp respawn).
- World 4 (Phase 6b): build it, keep the placeholder hidden, or delete the empty directory. `ispy` is still placed in no level.
- Coin drain (Phase 1C): overtime drain is 1 coin per second instead of 5; revert if the fast drain is preferred.
- Feel check (Phase 6a): ice friction (`ICE_FRICTION_MULTIPLIER = 0.1`; the constants are named but not retuned), terminal fall speed of 1100 px/s, and the kept instant 100 px/s walk start.

**WebGPU and the browser (Phase 4b)**

- Implement displacement (water and heat refraction) on all renderers, or leave it off.
- Blur is editor-only with Fancy Effects: fine or not.
- Align WebGL 2's brighter cave ambient to native, or leave it.
- Keep WebGPU as the browser default. Testing was SwiftShader only (Chromium) and frames are dropped when GPU-bound; decide after a real-GPU comparison.

**Localization and accessibility (Phases 5c, 5d)**

- Translation strategy: machine-translate the low-completion locales and the new 5a to 5d strings, or leave them English until Transifex catches up; and whether to regenerate `messages.pot` automatically in CI (the old translation workflows were deleted in 2b).
- Deferred scope: a rebindable default (SDL gamepad) mode, flashes scripted inside levels (`Effect.fade_*`, tile electrify, badguy light flicker), controller rumble.

**Records and achievements (batch D1)**

- Playtest: earn a few achievements by playing, check the toast over a real level, and read the new text for tone.
- Whether "Records" belongs in the main menu (current: between Level Editor and Credits) or inside Options.
- Achievements live in the config file per profile, not in the savegames, so deleting a savegame does not lock them again and they follow the profile. Say if you would rather they reset with the save.
- Penguin of Means counts coins from the best run of each level (what the game saves), not coins spent or lost to coin drain.

**Retro Vault (batch C)**

- Playtest all four vault levels (difficulty, the two secrets) and read the intro and outro text.
- Unlock rule: after the World 3 finale (current), or by Tux Doll count, or both. Story-only was chosen because the vault is a reward for finishing the game; change `info` to switch.
- The vault's state is stored in its own savegame, but the unlock reads the `world1` savegame, so a profile that finished the story before this build unlocks it too.
- The `main.cpp` `--spawn-pos` crash fix rides along in this batch.

**Remaster identity (batch A)**

- `data/levels/world1/info` still names `menu.stl` as its title level, and the title screen uses the last played world's title level, so after a player has entered World 1 the original menu level comes back and `menu_remastered.stl` shows only for fresh profiles. Point it at `/levels/misc/menu_remastered.stl` (one line) if the new scene should always win.
- The old retro title image (`decal/retro/title_old`) was not used: it is a full 640x480 poster with clashing colors. `CPACK_NSIS_DISPLAY_NAME` (Windows installer) still says "SuperTux"; changing it may affect upgrade-over-install behaviour, so it was left.

**World 3 story (batch B)**

- Playtest the three new cutscenes and the finale: wording and jokes (all new text is AI-written, in the World 1 and World 2 caption voice), pacing (51 s, 38 s, 59 s plus credits) and whether Nolok fleeing and the credits at the end of World 3 is the ending you want while World 4 is unbuilt.
- The tropical look is limited to the forest art and the tropical music: no tropical worldmap tileset or world-select background exists. Drawing one would be new art.
- The finale rolls the credits through `load_level("levels/misc/credits.stl")` (which needed an engine fix). Skipping the credits with Escape returns to the finale, which then finishes and marks the node solved.
- The existing "AI disclosure for World 3" decision above now also covers the story text and the three cutscene levels.

**Housekeeping (optional)**

- Leftovers from the upstream tree: `tools/upload_supertux_wiki.sh` (uploads to the upstream wiki) and the `external/shared-modules` submodule (Flathub modules; Flatpak was removed). Delete if unwanted.
- Refresh the private "SuperTux Remastered WebGPU preview" artifact; the staging scripts did not survive the session (see [session-summary.md](session-summary.md)).

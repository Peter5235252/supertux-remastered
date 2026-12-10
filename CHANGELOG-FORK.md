# Fork Changelog

## 2026-12 — End-sequence fix

Details are in [docs/progress.md](docs/progress.md).

- **Tux no longer walks in place after the finish pole.** Once a "stoptux" trigger stopped him, the game froze the whole sector, so his walk animation kept cycling until the level ended. The sector now keeps running and he stands. This affects every level, upstream ones slightly.
- **World 3 end triggers:** "Leaf It to Tux" had its stop trigger behind an invisible wall; the other World 3 levels had it too far from the pole. Moved. A new data test guards this for the fork's levels.

## 2026-12 — Wall-jump levels (batch E)

Details are in [docs/progress.md](docs/progress.md).

- **Two new World 3 levels:** "Leaf It to Tux" teaches wall-cling and wall-jump in safe pits with info signs; "Canopy Clamber" remixes it with shafts, a corridor, patchy leaves and a secret alcove with a 1up. They sit before and after Ruins of Rage; the finale stays last. World 3 now has seven levels.
- **No engine change:** the move already worked and 42 shipped levels already use the leaf tiles; none taught it.
- Existing art, music and sounds only. The new levels and text are AI-written; see [AI_DISCLOSURE.md](AI_DISCLOSURE.md).

## 2026-12 — Santa hat and Tux colors (batch D4)

Details are in [docs/progress.md](docs/progress.md).

- **Santa hat:** Tux wears a hat that follows his animations (small, big, ducking, sliding, swimming, climbing). It shows from December 6 to 31, like the title logo, or always or never. States with no head to wear it on hide it.
- **Tux colors:** Classic plus six: Glacier from the start, Berry, Meadow, Ember and Twilight from achievements and the story, and "Classic 0.1" (black, lemon beak and feet) from finishing the Retro Vault. Belly, eyes, beak and feet stay put. Power-up Tux keeps the classic body so fire, ice, air and earth still read.
- **Wardrobe:** a new screen under Records with a live preview, the hat setting and the colors. Saved per profile.
- Existing art only. No gameplay change.

## 2026-12 — Nolok's Menagerie (batch D3)

Details are in [docs/progress.md](docs/progress.md).

- **New bonus world:** "Nolok's Menagerie", four short levels (`chilly_embers`, `bullseye_hall`,
  `pebble_dash`, `eyes_on_the_prize`) plus an intro and an outro. It gives enemies that no level used
  a home: ice and ghost flames, darts, hopping rocks, heavy coins and the wall-mounted spy. Each is
  introduced safely before it is tested.
- **Unlocking:** like the Retro Vault, it opens after you finish the story (the World 3 finale).
  Until then the Contrib menu shows a lock.
- **Records and achievements:** a Menagerie row on the Records screen (with a "Finish the story to
  unlock" row while locked) and a new achievement, "Meet the Creatures".
- **Not placed:** the root (it only makes sense when a root sapling spawns it).
- Existing art, music and sounds only. The new text and levels are AI-written; see
  [AI_DISCLOSURE.md](AI_DISCLOSURE.md).

## 2026-12 — Museum, jukebox and gallery (batch D2)

Details are in [docs/progress.md](docs/progress.md).

- **Museum:** a new "Museum" entry on the Records screen (Records, then Museum). It is a look-back
  screen like Records, so it sits there and keeps the main menu short.
- **Jukebox:** 52 of the game's tracks, grouped as Antarctic, Forest, Castle, Tropical, Misc and
  Retro. Titles and composers come from the `.music` files. Select a track to play it and select it
  again to stop; the title music comes back when you leave. A track unlocks once you have heard it
  in the game, and locked ones read "???" with a lock. The Retro tracks unlock with the Retro Vault,
  and developer mode unlocks everything. Heard tracks are stored in your config file, per profile
  (nothing goes online). In the browser build a track that has not arrived yet plays silence and
  shows "The band is warming up..." instead of freezing the menu.
- **Then and Now:** six side-by-side pairs of classic and current art (Tux, Penny, coins, bonus
  blocks, Nolok's statue, the title screen), each with a short caption. Next, Previous, Left and
  Right turn the page. Pixel art is drawn at a whole-number scale with no smoothing.
- **Accessibility:** all text follows the text scale setting (checked at 150%); High Contrast
  makes locked rows and the image plates stronger; keyboard and gamepad navigation work. The
  captions option covers narration only, so music changes are shown by the on-screen "Now playing"
  line instead.
- **Under the hood:** `SoundManager::play_music` notes each track that starts (jukebox previews are
  not counted). Unit tests cover the catalog (checked against the shipped levels and music files),
  the unlock rule, the descriptor reader, the config round trip and the gallery pairs.
- The new text is AI-written; see [AI_DISCLOSURE.md](AI_DISCLOSURE.md).

## 2026-12 — Records, Tux Doll shelf, achievements (batch D1)

Details are in [docs/progress.md](docs/progress.md).

- **Records screen:** a new "Records" entry in the main menu. It shows how many levels you have
  solved in each world, a Tux Doll shelf (one doll per world, bright when every level there is
  perfect, otherwise dim with "N of M perfect"), your coins, secrets and Tux Dolls, and, per
  world, the best time and target time of each level you finished. It works with no save, a
  partial save and a complete save, and the Retro Vault shows up once you have unlocked it.
- **13 local achievements:** things like beating the Yeti, beating the Ghost Tree, finishing the
  story, every secret in Icy Island, a perfect level, 1000 coins, a backflip, finishing a level
  without a scratch, and Penny's fishcrumbs. Locked ones read "???" with a gentle hint. They are
  stored in your config file, per profile; nothing goes online.
- **Unlock toast:** a small notice at the top of the screen. It follows Reduce Flashes (no
  sliding), stays longer with captions on, and gets a solid, high-contrast panel with the
  high-contrast HUD.
- **Accessibility:** all new text follows the text scale setting (checked at 150%); long menus
  scroll with the arrow keys.
- **Under the hood:** reads only what the game already saves; the hooks in player, badguy and game
  session code only count events and do not change gameplay. Unit tests cover the achievement
  conditions and the records totals.
- The new text is AI-written; see [AI_DISCLOSURE.md](AI_DISCLOSURE.md).

## 2026-12 — Retro Vault (batch C)

Details are in [docs/progress.md](docs/progress.md).

- **New bonus world:** "Retro Vault" appears in the Contrib menu. Four short, friendly levels
  (ice, floating blocks, a cave, a fortress) plus an intro and an outro, built only from existing
  art, music and sounds: the retro tiles, tunes, old Tux and Penny, and the picnic.
- **Unlocking:** it unlocks after you beat Nolok in World 3 (Story Mode). Until then it shows a
  lock and "Finish the story in Story Mode to unlock!". Developer mode unlocks it.
- **Engine:** worlds can now require a solved story level (`unlock-worldmap` and `unlock-level`
  in the world `info`), checked by a small tested helper.
- **Fixes:** the `--spawn-pos` option crashed on startup (a null sector); the Nolok letter on the
  signpost in two World 3 cutscenes sat 2 px too high.
- **Tests:** unlock logic unit tests and retro vault data checks.
- The new text and levels are AI-written; see [AI_DISCLOSURE.md](AI_DISCLOSURE.md).

## 2026-12 — World 3 story and finale (batch B)

Details are in [docs/progress.md](docs/progress.md).

- **Story:** World 3 now has an arc that picks up where World 2 ends. An arrival cutscene
  (Tux and a few Granito reach the tropics; a new smug note from Nolok), a short midway
  beat (a note on a sign and a very familiar fish: Penny is leaving a trail), and a
  finale where Tux meets Nolok in person. Nolok makes a hasty "strategic withdrawal"
  (the door stays open), Tux gets Penny back, a "The End... for now." card plays and the
  credits roll. All three are skippable cutscenes built from existing art, music and
  sounds only. "To be continued..." on the map is gone.
- **World 3 map:** tropical music, a ruin by the Ruins of Rage, a tower for Nolok's
  hideout, the three story nodes on the path, an automatic walk-in from World 2.
- **Fix:** the `load_level()` script call crashed the game (it pushed a level session
  that never loaded its level); it now loads the level first. Nothing shipped used it
  before the finale chains into the credits.
- **Tests:** the data test now also checks every worldmap level node, every imported
  level script and the World 3 story nodes.
- The new World 3 text and cutscenes are AI-written; see [AI_DISCLOSURE.md](AI_DISCLOSURE.md).

## 2026-12 — Remaster identity (batch A)

Details are in [docs/progress.md](docs/progress.md).

- **Title screen:** a "Remastered" subtitle under the untouched logo (UI text, follows
  the text scale), a fan-remaster notice next to the original copyright, and a new
  default title level, a night-to-dawn winter scene (`levels/misc/menu_remastered.stl`)
  built only from existing assets.
- **Names:** the window, desktop entry, AppStream name, Android label and page title say
  "SuperTux Remastered"; save locations, binary name and package ids are unchanged.
- **Credits:** a closing "SuperTux Remastered" chapter with thanks to the original team,
  the maintainer and the AI-assistance disclosure.
- **Fixes:** World 2's missing title level, Revenge in Redmond's missing intro and outro
  background, a literal `\\n` in a World 1 cutscene, World 4's `***TODO***` background and
  author; dead `treasure_init()` removed; the World 1 intro no longer stands still during
  the rap. A new unit test guards against dangling title levels and backgrounds.

## 2026-12 — Improvement pass (phases 0 to 7)

Details, hashes and open decisions are in [docs/progress.md](docs/progress.md).

- **Build and tests:** `tools/local-build.sh` builds and smoke-tests native and
  WebAssembly builds ([docs/building-locally.md](docs/building-locally.md)); the
  unit test suite builds and runs (CI runs ctest on `main`).
- **Fixes:** add-on and catalog downloads verify TLS again; file rename, process
  spawning and null-check fixes; options-menu bugs; jump buffering; touch
  controls, haptics and audio stream edge cases; editor save errors surface.
- **CI and release:** one job publishes the rolling `test-build` release;
  workflows that targeted upstream (`master`, translations, wiki, download
  server) were deleted; Android signs with a persistent key from repository
  secrets ([docs/android-signing.md](docs/android-signing.md)); `vcpkg.json` is
  the single dependency list; shaders are reproducible (`tools/build_shaders.sh
  --check`, `Shaders` workflow); the Linux installer fails closed without a
  SHA-256 digest and is built in CI instead of committed; Flatpak, Nix, Guix and
  `makedist.sh` packaging was removed.
- **Rendering:** lighting, shrink-fade, MagicBlock readback, rounded corners and
  blur on SDL_GPU; draw batching; WebGL 2 parity; smoother frame pacing. The
  browser build now runs SDL_GPU on WebGPU (`external/XDL_wgpu`, WGSL generated
  by naga) and falls back to WebGL 2 ([docs/webgpu.md](docs/webgpu.md)).
- **UX:** script errors in the console, rebindable pause key, conflict prompts
  and "Reset to Defaults" for keys; editor object copy/paste and a corrected
  shortcut list; Options > Accessibility (colorblind modes, captions, text scale,
  high-contrast HUD, Reduce Flashes, assist mode); language picker with
  completion percent and a regenerated `messages.pot`. The inert script debugger
  and the `--debug-scripts` option were removed.
- **Gameplay and content:** exact line-of-sight raycast, AngryStone wall stop, a
  terminal fall speed, dedicated sounds, 147 unused deprecated images removed;
  world select hides worlds without playable levels, and World 3 "Tropical
  Paradise" (five levels, script-built and not yet playtested) is reachable from
  World 2.

## 2026-11-01 — Android build and browser (WebGL 2) port

- Android builds run on SDL_GPU/Vulkan, the APKs are published as release assets
  (they exceed the Pages file limit) and the website installs them over WebUSB.
- Added a WebGL 2 renderer for the WebAssembly build, a browser smoke test and a
  loading screen. Development branding was removed from game artwork. The
  README states the 4 GB minimum (8 GB recommended) for desktop and Android.

## 2026-10-31 — Website and a real Linux installer

- Added `website/`: a React + Vite landing page with real 1920×1080 screenshots
  captured from the rolling Linux build, platform detection, a renderer
  explainer, an install flow, the fork timeline and an honest FAQ.
- Added `installer/`: a native Rust + egui graphical installer for x86_64
  Linux. It downloads the `test-build` asset, verifies the GitHub SHA-256
  digest, unpacks the portable tree, bundles SDL3_image/SDL3_ttf, writes a
  desktop entry and uninstaller, and keeps a `--cli` fallback for advanced
  users. (Originally the binary was committed under `website/public/downloads/`;
  it is now built by the `Linux installer` workflow and uploaded to the
  `test-build` release with a `SHA256SUMS` file.)
- Added GitHub Pages and Linux-installer workflows.
- Verified on the CachyOS desktop (KDE Plasma, i5-8500, GTX 1660 SUPER), with a
  clean graphical install, a terminal install, the installed game launching
  from the new tree, and uninstall.

## 2026-10-16 — Renamed to SuperTux Remastered

- The repo is now **`supertux-remastered`** ("SuperTux Remastered"), an
  independent hobbyist remaster of the SuperTux 2 / Milestone 2 engine
  generation — explicitly **not a sequel** and not an official release.
- Artifacts and the rolling release renamed: `supertux-remastered-*` and
  `test-build` (was `supertux-hd-*` / `hd-test-build`). Workflow files are
  now `binaries.yml` and `mac-test.yml`. Old GitHub URLs redirect.
- README now explains the Milestone 1 / Milestone 2 history behind the
  "SuperTux 2" name, and the AI disclosure states plainly that a majority
  of the remaster was developed by AI agents running inside OpenCode.

## 2026-10-16 — AI-upscaled textures removed

- Deleted the AI-upscaled texture set and its whole pipeline: `data-hd/`
  overlay mounting, `hd_textures` config, HD scale metadata, the
  upscaling/cloud tools, the asset release, and the HD CI steps. The game
  ships the original SuperTux artwork, unmodified.
- Reason: the upscaled textures caused platform-specific visual glitches
  (opaque white rectangles over transparent backgrounds, mis-scaled
  sprites) that could not be reliably fixed.
- README and repo description updated to drop all "HD textures" claims.

## 2026-10-14 — Native backends everywhere, translation layers deleted

- SDL_GPU now drives the native API per OS: Metal on macOS, Direct3D 12
  on Windows 10/11 (Vulkan fallback if D3D12 creation fails), Vulkan on
  Linux. Note: SDL_GPU has no Direct3D 11 backend, so the requested D3D11
  fallback was replaced with a Vulkan fallback on Windows.
- Shaders ship per backend: SPIR-V (Vulkan), DXIL (D3D12), MSL (Metal),
  all generated from the committed SPIR-V by `tools/build_shaders.sh`
  (spirv-cross + Microsoft dxc). The loader picks the format from the
  live device caps; entries are `main` (SPIR-V/DXIL) and `main0` (MSL).
- Deleted the macOS Vulkan apparatus: ICD selection, bundled loader +
  MoltenVK/KosmicKrisp, SDK download steps, driver-override variable.
  The settings menu now names the active native backend (Metal /
  DirectX 12 / Vulkan) instead of implying translation layers.
- CI: mac smoke asserts `SDL_GPU driver: metal` on 15 + 26; the
  driver-selection test dimension is gone. D3D12 has no runtime test
  hardware yet — it compiles in CI but first real render is unverified.
- Verified native Metal on real Intel hardware: ThinkPad T480 Hackintosh
  (i5-8250U, HD 620, Sequoia 15.8.1) renders the HD title/menu scene
  correctly and quits cleanly; settings reports `SDL_GPU (metal)`.

## 2026-10-14 — KosmicKrisp preferred on modern Apple Silicon

- macOS settings now name the real driver: the video-system menu shows
  KosmicKrisp or MoltenVK (whichever ICD was selected at startup) with a
  note that it is a Vulkan-to-Metal translation layer, instead of implying
  native Vulkan. Display-only; the stored setting is unchanged on all OSes.

- macOS ICD policy changed: KosmicKrisp is now the automatic choice on
  Apple Silicon + macOS 26+, MoltenVK is the fallback everywhere else and
  is forced on Intel Macs. `SUPERTUX_MAC_VULKAN_DRIVER` still overrides
  (`moltenvk` / `kosmickrisp` / `auto`); explicit selections fail loudly
  instead of falling back silently.
- CI updated for the new default: macOS 26 `auto` runs the strict
  KosmicKrisp-unavailable guard, macOS 26 `moltenvk` runs the full HD/FSR
  suite, macOS 15 `auto` still covers MoltenVK end to end.
- Note: KosmicKrisp still fails GPU enumeration on CI runners, so the new
  default is unverified in automated tests pending real hardware results.

## 2026-10-13 — macOS HD packaging and Vulkan validation

- Published a checksum-pinned HD asset release containing 3,867 textures,
  original-size scale metadata, per-file hashes, creator credits and AI-use
  disclosure. macOS CI installs it beside the original data inside the app.
- Restored original alpha in 18 staged images whose HD alpha had become
  fully opaque, including `transparent_up.png`; local HD files are unchanged.
- Replaced shared temporary ICD manifests with bundle-relative library paths.
  MoltenVK remains the default; KosmicKrisp is an explicit, strict opt-in
  while its CI GPU-enumeration failure is unresolved.
- Added exact-artifact tests on macOS 15/26: HD menu, HD cloud level, FSR
  and stock fallback, including relocation to a path with spaces.
- Fixed screenshot readback: render into an owned presentation texture
  and blit to the swapchain, instead of reading a presented swapchain image.
  Local Vulkan validation no longer reports the screenshot layout/usage errors.
- Autotest level launches skip the interactive intro so screenshots capture
  gameplay. The ThinkPad T480 now runs CachyOS, not macOS.
- Fixed stock fallback dimensions: HD-off, missing HD images and failed HD
  decodes must use scale 1 instead of the upscale manifest's scale.

All times Europe/Budapest (UTC+2), 2026-10-11. Upstream base `b562c6c`
(2026-10-10). Full hashes: `git log` on branch `hd-hdr-experiment`.

## 2026-10-11 — HD textures, HDR groundwork, cloud batch, legal docs

- **12:02–12:05 — Research & system check.** 2026-only review of AI
  texture-upscaling practice (Real-ESRGAN + 4x-UltraSharp/AnimeSharp via
  chaiNNer, tiling/seam and alpha-handling rules). Host: CachyOS,
  i5-8500, GTX 1660 SUPER 6GB. Cloned upstream (+submodules) to
  `~/supertux-hd`, branch `hd-hdr-experiment`. Asset audit: 4,018 PNGs
  (3,867 non-deprecated), 393 `.sprite` files, `data/` 323MB.
- **12:05–12:10 — Pilot upscale (local Vulkan).** `realesrgan-ncnn-vulkan`
  verified: 48px sprite → 192px (~3s), 720p background → 2880p (~12s),
  alpha preserved, `-t 256` fits 6GB VRAM. Finding: blind 4x overshoots
  4K → adaptive policy (4x <800px, 2x ≥800px, 3840px cap).
- **12:10–12:15 — Baseline build.** Installed `ninja physfs sdl3_image
  sdl3_ttf` via `pkexec`; `cmake` + `ninja -j6` clean (`supertux2` 193MB,
  boots to gameplay).
- **12:15–12:20 — HD engine support.** Key insight: `Sprite::get_width`
  returns raw pixels, so naive 4x PNGs render 4x massive. Added
  `g_config->hd_textures` (default on), `data-hd/` PhysFS overlay mounted
  at `hd/`, manifest-gated redirect (`UPSCALE_LOG.txt`), per-texture
  `Surface::m_hd_scale` keeping world size constant, logical→HD rect
  scaling for tilesets, trilinear mipmaps for ≥256px textures
  (`gl_texture.cpp`), 10-bit sRGB framebuffer request behind
  `g_config->use_hdr` (`gl_video_system.cpp`).
- **12:20–12:30 — Config & first playtest.** Fixed user-broken video
  settings (800x600/0.4x) → forced 1920x1080@144 fullscreen. Found
  viewport letterboxing cause: magnification 100% caps view at 1368x800
  (`viewport.cpp`); `magnification 0` (auto) fills screen.
- **12:30–12:50 — Fast-track subset.** Full 4,018-file batch too slow
  locally (~30h); upscaled Tux + tiles + Antarctic set first: **847
  files**, verified exact 4x dims + manifest keys. Player confirmed
  sharper rendering — but left-facing Tux giant.
- **12:50–12:58 — Mirrored-sprite fix.** Root cause: `mirror-action`
  (`*-left` frames) uses `Surface::clone()`, which dropped `m_hd_scale`;
  `region()` same flaw. Fixed scale propagation (+ logical→HD rect
  conversion), also covered `from_reader`. Player-verified fixed.
- **12:26–13:10 (parallel) — Cloud batch (Modal, A10G).** Researched
  Oct-2026 GPU pricing (RunPod $0.34/hr 4090, Modal $30 free credit,
  Replicate per-image rejected at $40–200). Built `tools/cloud/`
  (setup script, PyTorch batch, Modal app, runbook). Fixed along the way:
  basicsr/cuda-toolkit pip conflict, wrong weight URLs (verified via
  GitHub API), Modal card requirement, libGL, torchvision shim,
  RRDB-arch pairing, weight normalization. Remaining ~3,000 files run
  in cloud; results merge via manifest.
- **13:10 — Legal & docs.** Verified Oct-2026 status: code GPL-3.0
  (`LICENSE.txt` byte-identical), data CC-BY-SA, © 2003–2026 The
  SuperTux Team (upstream 0.7.0, Mar 2026). Added `ATTRIBUTION.md`,
  `AI_DISCLOSURE.md` (Steam Jan-2026 tiers), this changelog, README
  fork banner. Pushed to private
  `github.com/Peter5235252/supertux-remastered`, branch `hd-hdr-experiment`.

## Plans from October 2026 that no longer apply

The original "Planned next" list (ingesting the AI-upscaled texture set, bundling
KosmicKrisp/MoltenVK on macOS, profiling 4K textures) was overtaken: the texture set
was removed (2026-10-16) and macOS renders natively through Metal (2026-10-14).
Current open work is tracked in [docs/progress.md](docs/progress.md).

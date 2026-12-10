# SuperTux Remastered (independent hobbyist remaster of SuperTux 2)

> **`SuperTux Remastered` is an independent, hobbyist remaster of
> [SuperTux](https://github.com/SuperTux/supertux) — the © 2003–2026
> SuperTux Team classic, written by Bill Kendrick, Ingo Ruhnke, and
> contributors (see [ATTRIBUTION.md](ATTRIBUTION.md)).** It's **neither a
> sequel** nor **an official SuperTux release.**
>
> **Where "SuperTux 2" comes from.** SuperTux development is divided into
> major phases. **"Milestone 1"** (released in 2003) was the original game
> featuring basic mechanics and the *Icy Island* world. **"Milestone 2"**
> (released as a stable version in 2016) introduced a completely rewritten
> engine, a new level editor, and flexible screen resolutions — this is the
> `supertux2` engine generation this project remasters. It's the same
> project and not a separate game.
>
> **The renderer is native on every OS: Vulkan on Linux, Direct3D 12
> on Windows (with a Vulkan fallback), and Metal on macOS, all through
> SDL_GPU, with desktop OpenGL gone** (SDL and OpenGL backends deleted;
> legacy names still map to the GPU renderer). **No translation layers.**
> The browser (WASM) port uses WebGPU through SDL_GPU where the browser has
> it and falls back automatically to WebGL 2 (see [docs/webgpu.md](docs/webgpu.md)).
> **macOS renders natively** (verified on a ThinkPad T480 Hackintosh with
> Intel HD 620: `SDL_GPU driver: metal`, 180 frames, clean quit).
> HDR output is available on native builds when the display reports HDR
> (never in the browser). Changes are logged in
> [CHANGELOG-FORK.md](CHANGELOG-FORK.md). License: [LICENSE.txt](LICENSE.txt) is
> the GPL-3.0, unmodified, and most source files say "version 3 or any later
> version"; a few files (for example `CMakeLists.txt`, `src/object/player.cpp`)
> still carry older "version 2 or any later version" headers. That mismatch is
> unresolved, see [ATTRIBUTION.md](ATTRIBUTION.md). Game data: CC-BY-SA.
> The original upstream README is preserved below the fork-specific sections.
>
> **Ships the original artwork.** An earlier version of this project shipped
> an AI-upscaled 4K texture set; it was removed because it produced visual
> glitches (opaque white rectangles where transparent backgrounds should be,
> mis-scaled sprites) that could not be reliably fixed. The game now uses the
> original SuperTux textures only, and the upscaling pipeline and its release
> assets are gone from this repo.

## Website and graphical installer

The project landing page lives in [`website/`](website/) — a React + Vite site
with real in-game screenshots captured from the rolling Linux build. It includes
a native Linux GUI installer (`installer/`, Rust + egui) that downloads the
test build, verifies the GitHub SHA-256 digest, unpacks it and adds a desktop
shortcut. No terminal needed; `--cli` keeps the scriptable path for advanced
users.

```sh
# website
cd website && npm install && npm run dev

# Linux installer
cd installer && cargo build --release
```

The command-line instructions below are still fully supported.

## System requirements

- **Desktop & Android:** 4 GB RAM minimum; 8 GB recommended.
- **Graphics:** Linux needs a Vulkan driver; Windows needs Direct3D 12 (or a
  Vulkan driver as fallback); macOS needs Metal. There is no OpenGL path.
- **Browser:** a current browser with WebGL 2. WebGPU is used automatically
  when available; the WASM build needs a secure context (https or localhost).
- **Building from source:** CMake 3.22 or newer, a C++17 compiler, and SDL3
  with SDL3_image and SDL3_ttf. CI and local builds use SDL 3.4.x; see
  [INSTALL.md](INSTALL.md).

## Download and play (test builds)

Rolling builds from `main`, published as
[`test-build`](https://github.com/Peter5235252/supertux-remastered/releases/tag/test-build)
release assets. Paste **one** block for your system; it downloads the right
package, extracts it, and starts the game.

**Linux (Terminal):**

```sh
mkdir -p ~/SuperTux2 && cd ~/SuperTux2 \
&& curl -fL --retry 3 -o supertux-remastered-linux-portable.tar.gz "https://github.com/Peter5235252/supertux-remastered/releases/download/test-build/supertux-remastered-linux-portable.tar.gz" \
&& tar -xzf supertux-remastered-linux-portable.tar.gz \
&& BIN=$(find "$PWD" -name supertux2 -type f | head -1) && "$BIN"
```

**macOS (Terminal) — native Metal build:**

```sh
mkdir -p ~/SuperTux2 && cd ~/SuperTux2 \
&& curl -fL --retry 3 -o supertux-remastered-macos-universal.tar.gz "https://github.com/Peter5235252/supertux-remastered/releases/download/test-build/supertux-remastered-macos-universal.tar.gz" \
&& tar -xzf supertux-remastered-macos-universal.tar.gz \
&& xattr -dr com.apple.quarantine SuperTux.app && open SuperTux.app
```

The macOS app is universal: it runs natively on both Apple Silicon and
Intel Macs, including Hackintoshes (`uname -s` reports `Darwin` on all
of them).

**Windows (PowerShell):**

```powershell
mkdir "$env:USERPROFILE\SuperTux2" -Force; cd "$env:USERPROFILE\SuperTux2"; Invoke-WebRequest -Uri "https://github.com/Peter5235252/supertux-remastered/releases/download/test-build/supertux-remastered-windows-portable.zip" -OutFile "supertux-remastered-windows-portable.zip"; Expand-Archive -Path "supertux-remastered-windows-portable.zip" -DestinationPath "." -Force; $exe = (Get-ChildItem -Recurse -Filter supertux2.exe | Select-Object -First 1).FullName; Start-Process $exe
```

**Android:** signed APKs for each ABI (`SuperTux-Android-<abi>.apk`) are
uploaded to the same `test-build` release, but only once the repository's
signing secrets are configured (see [docs/android-signing.md](docs/android-signing.md)).
The [website](website/)'s USB installer can push them to a phone.

**In the browser (WebAssembly):** the Pages deployment serves the game at
`wasm/supertux2.html` under the project site. It picks WebGPU when the browser
supports it and WebGL 2 otherwise; add `?renderer=webgl2` (or `?renderer=webgpu`)
to the address to force one. Details in [docs/webgpu.md](docs/webgpu.md).

Notes: every native build renders through SDL_GPU — Vulkan on Linux, Direct3D 12 on
Windows (Vulkan fallback if D3D12 device creation fails), Metal on macOS.
There are no translation layers and no desktop OpenGL; shaders ship as
SPIR-V (Vulkan), DXIL (Direct3D 12), MSL (Metal) and WGSL (WebGPU), generated by
`tools/build_shaders.sh`. The settings menu names the active backend.
On Linux the game also needs SDL3 +
OpenAL system libraries — if it reports a missing `.so`, install your
distro's `sdl3`/`openal` packages. On Windows, SmartScreen may flag the
unsigned build: More info → Run anyway. These are unsigned test builds,
not stable releases.

---

## Known issues of this fork

* Fresh rewrite overall: expect some instability and graphical glitches
  elsewhere too; please report them with a screenshot, the level name,
  and the output of `supertux2 --version` (it includes the commit hash).
* The browser's WebGPU renderer and the Metal and Direct3D 12 shaders have
  only been verified headlessly (software Vulkan, headless Chromium); real
  GPUs, Safari, Firefox and mobile browsers are untested. The December 2026 CI
  changes have not run on GitHub yet. If
  WebGPU misbehaves, add `?renderer=webgl2` to the address.
* World 3 (seven levels) was generated by a script and has not been playtested.
* The AI-upscaled texture set was removed; only the original SuperTux
  artwork ships. If you were relying on `data-hd/`, it is no longer used
  or packaged.

## macOS package and validation

- **Native Metal via SDL_GPU — no MoltenVK, no KosmicKrisp, no Vulkan
  loader in the bundle.** If Metal device creation ever fails, the game
  reports it instead of falling back silently.
- [macOS package tests](https://github.com/Peter5235252/supertux-remastered/actions/workflows/mac-test.yml)
  verify the exact build artifact after moving it to a path containing
  spaces: both arch slices present, a bundled library still passes
  `codesign --verify`, and `--version` runs (also forced to the x86_64 slice). Gameplay rendering is verified on real hardware
  (Intel HD 620 Hackintosh), because headless macOS runners cannot
  complete Metal frames. CI is not proof that all GPUs or HDR displays work.
- The Linux package workflow also launches a bundled level under Xvfb with
  Mesa lavapipe, renders frames through SDL_GPU/Vulkan, and verifies the
  saved PNG screenshot. This provides repeatable software-renderer coverage;
  it does not replace testing on physical GPUs and native platform drivers.

---

[![CI](https://github.com/Peter5235252/supertux-remastered/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/Peter5235252/supertux-remastered/actions/workflows/ci.yml?query=branch%3Amain)
[![Game Binaries](https://github.com/Peter5235252/supertux-remastered/actions/workflows/binaries.yml/badge.svg?branch=main)](https://github.com/Peter5235252/supertux-remastered/actions/workflows/binaries.yml?query=branch%3Amain)
[![Lint](https://github.com/Peter5235252/supertux-remastered/actions/workflows/lint.yml/badge.svg?branch=main)](https://github.com/Peter5235252/supertux-remastered/actions/workflows/lint.yml?query=branch%3Amain)
[![Android](https://github.com/Peter5235252/supertux-remastered/actions/workflows/android.yml/badge.svg?branch=main)](https://github.com/Peter5235252/supertux-remastered/actions/workflows/android.yml?query=branch%3Amain)
[![WebAssembly](https://github.com/Peter5235252/supertux-remastered/actions/workflows/wasm.yml/badge.svg?branch=main)](https://github.com/Peter5235252/supertux-remastered/actions/workflows/wasm.yml?query=branch%3Amain)
[![macOS package test](https://github.com/Peter5235252/supertux-remastered/actions/workflows/mac-test.yml/badge.svg?branch=main)](https://github.com/Peter5235252/supertux-remastered/actions/workflows/mac-test.yml?query=branch%3Amain)
[![Linux installer](https://github.com/Peter5235252/supertux-remastered/actions/workflows/installer.yml/badge.svg?branch=main)](https://github.com/Peter5235252/supertux-remastered/actions/workflows/installer.yml?query=branch%3Amain)
[![Downloads](https://img.shields.io/github/downloads/Peter5235252/supertux-remastered/total.svg?maxAge=2592000)](https://github.com/Peter5235252/supertux-remastered/releases)

SuperTux is a jump'n'run game with strong inspiration from the
Super Mario Bros. games for the various Nintendo platforms.

Run and jump through multiple worlds, fighting off enemies by jumping
on them, bumping them from below or tossing objects at them, grabbing
power-ups and other stuff on the way.

![Screenshot](https://www.supertux.org/images/0_7_0/github_preview.png)


## Story: Penny gets captured!

Tux and Penny were out having a nice picnic on the ice fields of
Antarctica. Suddenly, a creature jumped from behind an ice bush, there
was a flash, and Tux fell asleep!

When Tux wakes up, he finds that Penny is missing. Where she lay
before now lies a letter:
>Tux, my arch enemy! I have captured your beautiful Penny and have
>taken her to my fortress. The path to my fortress is littered with my
>minions. Give up on the thought of trying to reclaim her, you haven't
>got a chance!
>
>-Nolok

Tux looks and sees Nolok's fortress in the distance. Determined to
save his beloved Penny, he begins his journey.

## Installation

This fork has no stable releases yet; use the rolling test builds above, or
build from source (see [INSTALL.md](INSTALL.md)). Upstream SuperTux, the game
this project remasters, has stable releases at
[supertux.org](https://www.supertux.org/download.html) and on
[GitHub](https://github.com/SuperTux/supertux/releases). You should be able
to install these using default tools provided by your platform. On macOS, when
Gatekeeper is enabled (default) it will refuse to open SuperTux. This is due to
the lack of a signature on the application. If you wish to open SuperTux anyway
without disabling the Gatekeeper feature entirely, you can open the application
from the context menu (control click on the icon). macOS will then remember your
choice the next time.

## Documentation

Important documentation for SuperTux is contained in multiple files.
Please see them:

* `INSTALL.md` - Requirements, compiling and installing.
* `docs/building-locally.md` - The local build and test harness (`tools/local-build.sh`).
* `docs/webgpu.md` - The browser renderers (WebGPU and WebGL 2).
* `docs/android-signing.md` - Android release signing for CI.
* `CONTRIBUTING.md` - Bug reports and pull requests.
* `README.md` - This file
* `CHANGELOG-FORK.md` - Changes made by this fork.
* `NEWS.md` - Changes in upstream SuperTux releases up to 0.7.0 (not this fork).
* `ATTRIBUTION.md`, `AI_DISCLOSURE.md` - Credits, licensing and AI use.
* `docs/improvement-plan.md`, `docs/progress.md` - The improvement plan and its tracker.
* `LICENSE.txt` - The GNU General Public License, under whose terms SuperTux is
licensed. (Most of the data subdirectory is also licensed under
CC-by-SA)
* `data/credits.stxt` - Credits for people that contributed to the creation of
SuperTux. (You can view these in the game menu as well.)


## Playing the game

Both keyboards and joysticks/gamepads are supported. You can view/change the
controls via **options > controls**. Basically, the only controls you will need
to use in-game are the following: jump, duck, move left & right, do an action,
and use the item pocket. An "action" allows you to pick up objects and use any
powerup you have, such as shooting fireballs with the fire flower, or to fire
ice pellets with the ice flower. The item pocket allows you to store a single
additional item, which can be useful in dire situations.

Other useful keys include the Esc key, which is used to go to the menu
or to go up a level in the menu (P or Pause also pauses a level). The menu
can be navigated using the arrow keys or the mouse. Keyboard and joystick
bindings can be remapped under **Options > Controls** (a key already used by
another action asks whether to replace it, and there is a "Reset to Defaults"
entry). F12 saves a screenshot.

### Accessibility and language

- **Options > Accessibility:** colorblind modes (Protanopia, Deuteranopia,
  Tritanopia), captions for the spoken clips, text scale (100, 125 or 150%), a
  high-contrast HUD, Reduce Flashes, and an assist mode (Keep Coins on Death,
  Hit Buffer, Game Speed). Everything is off or 100% by default.
- **Options > Locale > Select Language:** each language shows how much of the
  game is translated; languages under 50% are hidden until you pick "Show all
  languages".

### Worlds

World select lists only worlds that have playable levels. Worlds 1 to 3 are
playable (World 2 ends in a teleporter to World 3, "Tropical Paradise"). World 3
was built by script and has not been playtested by a person yet, so expect
rough edges. World 4 is an empty placeholder and stays hidden.

### Level editor

Open it from the main menu (**Level Editor**) or with `supertux2 --edit-level
FILE`. The shortcuts, including Ctrl+C / Ctrl+V to copy and paste an object,
are listed under the editor menu's **Keyboard Shortcuts** entry. F6 (or the
"Render Light" toggle in the editor settings) switches lighting in the editor and is remembered.

### Command line

`supertux2 --help` lists every option (also in the `supertux2(6)` man page in
`man/man6/`). Useful ones: `--window`, `--fullscreen`, `--geometry WxH`,
`--verbose`, `--edit-level`, `--userdir DIR` and `--datadir DIR`.

## Community

In case you need help, feel free to reach out using the following means:

* **IRC:** [#supertux](ircs://irc.libera.chat/#supertux) on
  [Libera Chat](https://libera.chat) hosts most of the discussions between
  developers. Also, real-time support can be provided here. If you don't know
  how to use an IRC client, you access the channel using a web-based
  [client](https://kiwiirc.com/nextclient/irc.libera.chat:+6697/?nick=Guest?#supertux).
  Please stay around after asking questions, otherwise you will be disconnected
  and might miss potential answers.
* **[Forum](https://groups.f-hub.org/supertux):** The SuperTux
  community is also active on the forum, the discussions range from feature
  proposals to support questions. In particular, most community-contributed
  add-ons are published there, so this is worth checking.
* **Social Media:** Mostly on [Twitter](https://twitter.com/supertux_team) at
  the moment.
* **Discord:** Also, you can join our [Discord server](https://discord.com/invite/AcvtHWz) to get in touch with us.

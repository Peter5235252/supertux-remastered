# WebGPU renderer (WebAssembly)

Status: Phase 4 is complete (4a renderer, 4b parity checks, 4c CI smoke runs); every
check was done in headless Chromium on SwiftShader, none on a real GPU. The WASM
build has two renderers: WebGPU and WebGL 2 (the older, hand-written one, which has
since gained lighting, effects parity and batching, and the Phase 5c colorblind pass).
The browser picks one at startup and falls back automatically. Native builds are not
affected. Select one by hand with the `?renderer=` URL parameter (below).

## Decision: SDL_GPU on WebGPU through XDL_wgpu

The WebGPU renderer is the existing `GPUVideoSystem` (SDL_GPU) running on a
WebGPU backend for SDL_GPU, `external/XDL_wgpu` (third party, built on the
`emdawnwebgpu` Emscripten port, Dawn v20260423). It is linked ahead of
`libSDL3.a`, so `SDL_CreateGPUDevice` finds it when asked for WGSL shaders.

Why:

- Stock SDL 3.x (emscripten port 3.4.2, native 3.4.22) has no WebGPU backend for
  SDL_GPU, so something has to provide one. Writing a second, hand-made WebGPU
  renderer (as was done for WebGL 2) would duplicate about 1,400 lines of draw,
  lighting and post-processing logic that SDL_GPU already has and keep three
  renderers in sync.
- All of the Phase 3 work (batching, lightmap, FSR/HDR, readback) lives in
  `src/video/gpu/` and comes along for free.
- Shaders stay single-source GLSL: `glslc -> SPIR-V -> naga -> WGSL`.

Why the earlier attempt was abandoned: the old `__EMSCRIPTEN__` branch in
`gpu_video_system.cpp` assumed SDL_GPU could target the browser by itself and
referenced hand-written, never-built `.wgsl` files. SDL has no such backend, so
the branch could never run and the WGSL files had rotted (they did not match the
GLSL). That dead branch is now the real WebGPU path and the WGSL files are
generated.

Cost: the WASM build needs `-sASYNCIFY` (XDL blocks on fences and adapter
requests), and the page must be a secure context (https or localhost).

## Structure

- `src/video/video_system.cpp`: `create_web_video_system()` tries WebGPU
  (`GPUVideoSystem`) when the page selected it, and on any exception logs a
  warning, replaces the canvas element (a canvas that had a WebGPU context can
  never give a WebGL 2 context) and builds `WebGLVideoSystem`. The settings menu
  lists the active one as "WebGPU" or "WebGL 2".
- `src/video/gpu/*`: `GPUVideoSystem` with browser-only tweaks under
  `__EMSCRIPTEN__`: WGSL shader format, all pipelines created at startup so
  validation errors surface during startup, no comparison-sampler/depth use,
  `on_resize` follows the canvas size like the WebGL 2 system, CPU-generated mip
  chains and one shared upload command buffer per frame (see below), and the
  label "WebGPU (SDL_GPU)" on the title screen.
- `web/supertux-shell.html`: chooses the renderer before the module starts
  (probe), records WebGPU validation errors while the game starts, and handles a
  lost device afterwards.
- `data/shader/*.wgsl`: generated, committed next to `.spv`/`.msl`/`.dxil`.

## Renderer selection and fallback

Order: URL `?renderer=webgl2` or `?renderer=webgpu` wins (`?renderer=auto`, the
default, and any other value mean "choose"; only the query string is read, a
`#webgl2` hash does nothing); otherwise WebGPU is
used if all of these hold, else WebGL 2:

1. `navigator.gpu` exists;
2. `requestAdapter()` returns an adapter (8 s timeout);
3. `requestDevice()` works and a probe render pipeline validates;
4. the game's own device, shaders and pipelines are created (C++ side).

Failure at 1-3 selects WebGL 2 before the module starts. Failure at 4 (an
exception, or a validation error recorded by the shell hooks) triggers the
in-process canvas swap above. `?renderer=webgpu` skips the "prefer" logic but
still falls back on failure (it never leaves the user with a blank page).

If the device is lost after startup, the shell stores a flag in
`sessionStorage` and reloads the page; the next start uses WebGL 2. The label in
the shell (bottom corner) and `[superTux][renderer]` console lines say which
renderer is active.

## Shaders

`tools/build_shaders.sh` produces SPIR-V, MSL, DXIL and WGSL. WGSL is made with
`glslc -DSUPERTUX_SEPARATE_SAMPLERS` (WebGPU has no combined image-samplers;
`data/shader/gpu_sampler.h` provides the macros) then `naga --keep-coordinate-space`
(naga 31.0.1; `cargo install naga-cli --version 31.0.1`). `--check` also verifies
WGSL. XDL infers bind groups from the WGSL: fragment samplers group 2 (texture
binding 2i, sampler 2i+1), fragment uniforms group 3, vertex uniforms group 1.
The committed `.spv`/`.msl`/`.dxil` are unchanged by this work.

## Browser-specific behavior

- Textures are uploaded with CPU-built mip chains and queued into one shared
  command buffer, submitted at the start of `flip()` (per-texture submit-and-wait
  made startup take minutes under Asyncify). A pending batch is flushed (and waited
  for, with a 10 s timeout) at 16 MB, so the CPU copy stays bounded.
- The frame loop never blocks on a fence (4b). `flip()` queues the frame's fence with
  the lightmap readback it recorded and polls (`SDL_QueryGPUFence`) to retire finished
  frames; `GPUVideoSystem::poll_inflight()`. XDL limits frames in flight to 2: while two
  command buffers are unfinished it returns a NULL swapchain texture from the non-waiting
  acquire, and `flip()` cancels that frame's command buffer. The game keeps running and
  the next animation frame draws. The count is in the `skipped=` field of
  `SUPERTUX_GPU_STATS`. Before 4b every frame blocked on the previous frame's fence;
  under Asyncify each such wait is a stack unwind plus a timer round trip, even when
  the GPU is already done, because the browser only delivers the completion callback
  when the page returns to its event loop. Native builds keep the one-frame fence wait.
- Blocking waits that remain (all with a 10 s timeout and a logged warning, so a lost
  or stalled device cannot freeze the tab): the texture upload flush at 16 MB, the
  F12 screenshot, and mapping a readback buffer (XDL waits for the map callback without
  a timeout; it is only done after the frame's fence signalled).
- XDL has a 1 MiB uniform ring (4096 pushes of 256 B) per command buffer, shared
  by every pass of the frame. The renderer pushes uniforms only on state change.
  `SUPERTUX_GPU_STATS` reports `uniform_pushes` and `max_uniform_pushes`. If a frame ever
  reaches 4080 pushes the renderer logs a warning once and reuses the last uniforms
  for further state changes (WebGPU would otherwise reject the whole render pass). The limit
  can be lowered for tests with `SUPERTUX_GPU_UNIFORM_BUDGET=N`.
- XDL drops all bound textures and samplers when a pipeline is bound (other SDL_GPU
  backends keep them). The replay loop therefore rebinds samplers after every pipeline
  change. Without it a draw that only changed the blend mode got an empty bind group
  and WebGPU rejected the frame (found with the editor's blurred panels).
- HDR is never offered in the browser: `is_hdr_supported()` is false, the options
  menu shows "HDR Output (not available in the browser)", and a saved `use_hdr` is
  forced back off at startup. The canvas is SDR.

## Testing in headless Chromium

`tools/local-build.sh wasm-smoke` (see [building-locally.md](building-locally.md)).
Flags that work for WebGPU on SwiftShader (the harness sets them):

```
--enable-unsafe-webgpu --enable-features=Vulkan --use-angle=vulkan
--use-vulkan=swiftshader --enable-unsafe-swiftshader --ignore-gpu-blocklist --no-sandbox
```

`--enable-unsafe-webgpu` alone gives an adapter but a broken canvas swap chain.
With no flags, `navigator.gpu` exists but `requestAdapter()` returns null (that is
the "WebGPU unavailable" test). The page must be served from localhost.

Harness modes: `SUPERTUX_WASM_RENDERER=auto|webgpu|webgl2`,
`SUPERTUX_WASM_WEBGPU=on|off|nogpu|fail`, `SUPERTUX_WASM_EXPECT=webgpu|webgl2`.
4b additions (see the header of `web/run-wasm-smoke.mjs`): `SUPERTUX_WASM_ENV` (game
environment, e.g. `SUPERTUX_GPU_STATS=10,SUPERTUX_FRAME_STATS=10`; add `--verbose` to the
level arguments to see the info-level lines), `SUPERTUX_WASM_CONFIG` (a config file
restored like a saved one, for FSR/HDR), `SUPERTUX_WASM_KEY_MS`, `_KEY_START_MS` and
`_KEY_HOLD_MS` (key timing by milliseconds: on software rendering an animation frame is
not a drawn game frame and a key tap shorter than one drawn frame is lost), and
`SUPERTUX_WASM_DEVICE_LOST=1` (crashes the GPU process after the first frame and requires
a reload into WebGL 2).

## Verified in 4a

Headless Chromium + SwiftShader only (no real GPU, Safari, Firefox or mobile):
title screen, a normal level (`world1/above_arctic_skies`) and a dark level with
lighting (`world2/cave_patrol`) render on WebGPU (the cave matches native SDL_GPU; WebGL 2 draws a brighter
ambient haze at the edges, a pre-existing WebGL 2 difference, see 4b); the three
fallback runs (no adapter, no `navigator.gpu`, injected pipeline failure) end on
WebGL 2; native build, 68 unit tests and the native smoke test pass.

## Verified in 4b

Same limits: headless Chromium + SwiftShader only. Screenshots in a side-by-side set of
WebGPU and WebGL 2 renders (title, options menu, normal level, dark lit level,
MagicBlock level, shrink-fade, level editor) match apart from moving objects.

- MagicBlock lightmap readback works: with a candle next to two of four blocks, the lit
  pair is solid and the dark pair is not, on both renderers. F12 writes a valid
  screenshot (same as WebGL 2).
- Blur backdrop (used by the level editor's toolbar and panels, not by the menus) works
  after the sampler rebind fix above. Before it, every editor frame was rejected.
- Displacement textures: the shared SDL_GPU fragment shader only takes the refraction
  branch when its `backbuffer` uniform is non-zero, and `flush_pass()` always sends 0.
  So refraction is off on native SDL_GPU and on WebGPU, and was never implemented in
  WebGL 2; water and bonus blocks render identically on all three. The shader branch
  compiles on WebGPU. Turning it on would be a renderer change for all backends.
- FSR 1.0 (Quality and Sharpen Only) renders correctly through the WGSL post shaders
  (the 16-bit float intermediate target works on WebGPU). A saved `use_hdr = true` is
  forced to SDR with a log line. Since the world-only change (below) the upscale
  covers the game world only; the UI is drawn at native resolution on top.
- Colorblind palettes (Options > Accessibility) run in the same RCAS pass (`gpu_fsr_rcas.frag`, its UBO now
  carries a sharpen-skip flag and three matrix rows), so WebGPU gets them from the regenerated WGSL; with FSR
  off the post chain still runs at full resolution with sharpening skipped. WebGL 2 does the same math in its
  own end-of-frame pass (`WebGLVideoSystem::run_color_transform`). The two browser backends produced identical
  pixels for deuteranopia on the same scene in headless Chromium. Colorblind always runs last, so it covers
  the UI as well as the world.
- Device loss: a real GPU process crash (`Browser.crashGpuProcess`) is reported by
  `device.lost`, the page reloads and the game restarts on WebGL 2.
- Uniform ring: the busiest levels tried (crystal_mine, penguins_cant_fly,
  flooded_chambers, noloks_party_pit, the editor) peak at 6 pushes per frame of 4096. The
  over-budget fallback was exercised with `SUPERTUX_GPU_UNIFORM_BUDGET=2`: no WebGPU
  validation errors, but widgets draw with the wrong uniforms. That is a safety net, not a
  quality path.
- Startup texture memory: about 7,400 to 7,900 textures, 90 to 195 MB of texture data
  (with mips) after the title or a level; the WASM heap stays at its 128 MiB initial
  size, so the CPU-side mip chains are not a problem. GPU memory use was not measured.

## FSR 1.0: world-only upscale, all three renderers

FSR upscales the game world only. The HUD, menus, text, console, dialogs, captions and the
editor UI are drawn at native resolution after the upscale, so they stay sharp. Presets 1 to 4
render the world at 0.77, 0.67, 0.59 and 0.50 of the window size; Sharpen Only (5) keeps the
world at full size and only runs RCAS on it. The classification is pure logic in
`src/video/fsr.hpp` (unit tests in `tests/unit/fsr_test.cpp`).

Each frame is split into two phases by `Compositor`:

- World: requests of non-overlay contexts below `LAYER_HUD`, plus the lightmap.
- UI: everything at `LAYER_HUD` or above, every overlay request at or above `LAYER_HUD`
  (menus, console, captions, cursor), and requests explicitly marked with
  `DrawingContext::set_ui()` / `UIScope` (level intro card, worldmap status bar, editor
  overlay). A request is UI if it is marked or its layer is `>= LAYER_HUD`. Overlay
  requests below the HUD (only the shrink fade, layer 449) stay in the world phase, so
  the HUD still draws over the iris.
- Fades: `FadeToBlack` (layer `LAYER_GUI + 1`) is UI and covers world and UI. The shrink fade
  is world. Menu dim and blur is UI and samples the already upscaled full-size image. The
  editor blur is UI and also samples the full-size image.

`VideoSystem::ui_split_active()` and `begin_ui_phase()` are the seam. With FSR off the
compositor uses the old single-phase order and never calls `begin_ui_phase()`, so the output
and the pass count are unchanged.

| Mode | SDL_GPU (native and WebGPU) | WebGL 2 |
|---|---|---|
| Off, no colorblind | world (1 pass, to the final target) | world (1 pass) |
| Off, colorblind | whole frame to a scene target, then RCAS with sharpening off and the palette | whole frame, then `run_color_transform` copy and redraw |
| 1 to 4 | world at reduced size, EASU to a 16-bit float target, RCAS to the full-size target, UI on top (LOAD) | same, with the UI drawn on the window; EASU target is RGBA16F |
| 5 | world at full size, RCAS, UI on top | same |
| 1 to 5 and colorblind (or HDR on native) | as above, but RCAS and UI go to a compose target and one extra pass applies the palette (and HDR encode) to the whole image | as above, then `run_color_transform` |

An empty UI phase costs no pass. Screenshots read the final image, so they include the UI.
Mouse mapping is unchanged because the world is still drawn in logical coordinates; only the
render target size and viewport scale. MagicBlock lightmap readback uses its own pass.

WebGL 2 has no `textureGather`, so EASU fetches the twelve taps with `texelFetch` at the gather
footprints. Its shaders are a GLSL ES 3.00 port of AMD's `ffx_fsr1.h` (MIT notice kept in
`webgl_video_system.cpp`). The half-float target needs `EXT_color_buffer_float`; without it the
upscale presets fall back to a normal full-size frame (a warning is logged) and Sharpen Only
still works. `fsr_mode` and `fsr_sharpness` are honored; HDR is still never offered in the browser.

Extra cost with FSR on (`SUPERTUX_GPU_STATS`, native, 1280x720): world, EASU and RCAS give 3 render
passes, plus 1 when UI is drawn, plus 1 with colorblind; FSR off is 1 pass.

## Frame time (SwiftShader, 1280x720, not representative of real GPUs)

Mean interval between drawn frames over the last 12 reports of `SUPERTUX_FRAME_STATS=10`
(1280x720, 25 s per scene). "Before" is one run with the 4a code; "after" is the mean of
three runs (range in brackets). Run-to-run noise is about 8%.

| Scene | WebGPU before (ms) | WebGPU after (ms) | WebGL 2 (ms) |
|---|---|---|---|
| Title | 183 | 179 (172-189) | 111 |
| Level (above_arctic_skies) | 187 | 176 (165-178) | 93 |
| Dark level (cave_patrol) | 129 | 118 (113-126) | 69 |
| MagicBlock level | 143 | 83 (79-86) | 26 |

Time blocked on fences (`wait_ms` in `SUPERTUX_GPU_STATS`) went from 71-136 ms per frame
to 0 (MagicBlock scene: 1.8 to 0). On this software GPU the frame is rasterization-bound,
so removing the wait mostly moves where the time is spent; the clear gain is the readback
scene. On a real GPU the saving should be the Asyncify round trip per frame (about a
timer tick), but that was not measured. WebGPU on SwiftShader is slower than WebGL 2 on
SwiftShader, which says nothing about real GPUs.

## Still untested or limited

- Real GPUs, Safari, Firefox, mobile browsers (headless Chromium + SwiftShader only).
- HDR in the browser: disabled, not implemented (needs a float canvas format and an
  XDL change).
- Mapping a readback buffer still blocks briefly (an Asyncify yield or two) on frames
  with MagicBlocks, because XDL's map wait has no non-blocking form. It happens only
  after the frame finished.
- Texture upload flushes at 16 MB wait with a timeout; level loads with lots of new
  textures can still stall for a few frames.
- Frames in flight are capped by XDL at 2; `SDL_SetGPUAllowedFramesInFlight(device, 3)`
  was not tried.
- Dropped frames when the GPU is slower than the game (about 10% on SwiftShader):
  expected, but the effect on a real GPU with vsync is unknown.
- Device-lost recovery is reload-based, not in-place; tested at the title screen only.

## CI (4c)

The `wasm` job in `.github/workflows/wasm.yml` runs these steps in the Release matrix
entry, after the build:

1. Startup test (existing): packages the web layout (`tools/web-assets.py package`, see
   [web-assets.md](web-assets.md)), then runs the harness once with defaults and once with a
   warm-cache reload.
2. Link-order check: `tools/check-wasm-link-order.sh build/supertux2.map`. CMake also runs
   it after every link of `supertux2` (POST_BUILD, inside `if(EMSCRIPTEN)`), so a bad link
   fails the build itself; the explicit step makes the result visible in the log.
3. Smoke, `auto`: `SUPERTUX_WASM_RENDERER=auto`. Proves the default path starts and
   presents a frame. On Chromium with the SwiftShader WebGPU flags the log should say
   `RENDERER: webgpu`. If a runner image change makes it fall back to WebGL 2, the job
   passes with a warning annotation instead of failing, because link-order (step 2)
   already guards that WebGPU is built in.
4. Smoke, forced WebGL 2: `SUPERTUX_WASM_RENDERER=webgl2 SUPERTUX_WASM_EXPECT=webgl2`.
   Proves the fallback renderer works on its own.
5. Smoke, no `navigator.gpu`: `SUPERTUX_WASM_WEBGPU=nogpu SUPERTUX_WASM_EXPECT=webgl2`.
   Proves automatic fallback when the browser has no WebGPU at all.

Each variant uploads `browser-smoke.log` and `browser-smoke.png` (taken after the first
drawn frame) to the artifact `wasm-renderer-smoke`, in `auto/`, `webgl2/` and `nogpu/`
subfolders (`if: always()`). A failing startup test still uploads
`wasm-browser-smoke-diagnostics`. The steps use the Chromium from Playwright
(`playwright-core` installed into `build/node` by the existing install step, no
`package.json` in the repo) and the same flags as local `wasm-smoke`.

Reproduce locally, after `tools/local-build.sh wasm`:

```
SUPERTUX_WASM_RENDERER=auto  SUPERTUX_WASM_EXPECT=webgpu tools/local-build.sh wasm-smoke
SUPERTUX_WASM_RENDERER=webgl2 SUPERTUX_WASM_EXPECT=webgl2 tools/local-build.sh wasm-smoke
SUPERTUX_WASM_RENDERER=auto SUPERTUX_WASM_WEBGPU=nogpu SUPERTUX_WASM_EXPECT=webgl2 tools/local-build.sh wasm-smoke
```

### Link-order guard

The emscripten SDL3 port ships an `SDL_gpu.c.o` with no WebGPU backend. If the linker
takes that one instead of XDL_wgpu's, `SDL_CreateGPUDevice` finds no WebGPU driver and
every browser silently runs WebGL 2, which the smoke tests would still pass. The check
reads the linker map (`-Wl,-Map=<build>/supertux2.map`) and fails if any stock
`libSDL3.a` GPU object is linked, if `SDL_CreateGPUDevice` is not provided by
`libXDL_wgpu.a`, or if `SDL_gpu_webgpu.c.o` is missing. Verified in a full
`tools/local-build.sh wasm` build (the post-build step printed `link-order check OK`).

Not verified: the workflow itself has not run on GitHub; only the equivalent local
commands have. Whether WebGPU stays the default when available (it is today) should be
decided once a real-GPU comparison exists.

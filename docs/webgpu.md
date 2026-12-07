# WebGPU renderer (WebAssembly)

Status: Phase 4a (foundation). The WASM build has two renderers: WebGPU (new) and
WebGL 2 (existing, unchanged). The browser picks one at startup and falls back
automatically. Native builds are not affected.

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

Order: URL `?renderer=webgl2` or `?renderer=webgpu` wins; otherwise WebGPU is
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
  command buffer, submitted at the start of `flip()`. Per-texture submit-and-wait
  made startup take minutes under Asyncify.
- XDL has a 1 MiB uniform ring per command buffer (256 B per push). The renderer
  pushes uniforms only on state change, so a frame stays well below that.
- XDL limits frames in flight to 2; swapchain acquire may return NULL, which the
  existing frame path already treats as "skip this frame".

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

## Verified in 4a

Headless Chromium + SwiftShader only (no real GPU, Safari, Firefox or mobile):
title screen, a normal level (`world1/above_arctic_skies`) and a dark level with
lighting (`world2/cave_patrol`) render on WebGPU and match WebGL 2; the three
fallback runs (no adapter, no `navigator.gpu`, injected pipeline failure) end on
WebGL 2; native build, 68 unit tests and the native smoke test pass.

## Not verified or stubbed (4b)

Nothing is deliberately stubbed in the draw path (the SDL_GPU renderer is
shared), but these are untested on WebGPU and may degrade:

- Readback (MagicBlock map, F12/screenshots) with Asyncify and fence waits.
- Blur / backdrop copy, displacement textures, and the FSR/HDR post chain
  (WebGPU canvas is SDR; HDR toggle is not wired to the browser).
- Frame time: fence waits and the 2-frames-in-flight cap are not tuned; measure
  against WebGL 2 on a real GPU.
- Long frames with very many draw calls versus the 1 MiB uniform ring.
- Texture memory at startup (all mips on the CPU first).
- Device-lost recovery is reload-based, not in-place.

## Plan for 4b / 4c

4b: run every scene in the WebGL 2 comparison set on both renderers and diff
the screenshots; check readback and blur; replace blocking fence waits with
non-blocking polling in the frame loop; profile on a real GPU; decide whether to
make WebGPU the default (currently it is, when available). 4c: CI jobs that run
the smoke test in both modes (`wasm.yml` needs the Chromium flags above, which
the harness already passes) and a link-order check (`supertux2.map`) that
XDL_wgpu precedes libSDL3.a.

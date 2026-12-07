#!/usr/bin/env bash
# Fail if the WebAssembly link let libSDL3.a's own SDL_GPU code win over XDL_wgpu.
#
#   tools/check-wasm-link-order.sh [path/to/supertux2.map]
#
# Stock SDL3 (the emscripten port) ships an SDL_gpu.c.o with no WebGPU backend. If
# the linker pulls it in before XDL_wgpu's copy, SDL_CreateGPUDevice finds no WebGPU
# driver and the game silently falls back to WebGL 2 on every browser. The smoke
# tests would still pass in that case, so this checks the linker map directly
# (CMake adds -Wl,-Map=<build>/supertux2.map). CMake runs this after every link of
# supertux2, and the WebAssembly CI job runs it again.

set -euo pipefail

map="${1:-build.wasm/supertux2.map}"
[ -f "$map" ] || { echo "link-order check: map file not found: $map" >&2; exit 2; }

fail=0

# 1. Nothing from the stock SDL3 GPU code may be linked.
stock="$(grep -oE '[^ ]*libSDL3\.a\((SDL_gpu|SDL_pipeline_gpu|SDL_render_gpu|SDL_shaders_gpu)[^)]*\)' "$map" | sort -u || true)"
if [ -n "$stock" ]; then
  echo "link-order check FAILED: stock SDL3 SDL_GPU objects were linked:" >&2
  echo "$stock" | sed 's/^/  /' >&2
  fail=1
fi

# 2. SDL_CreateGPUDevice must come from XDL_wgpu, and so must its WebGPU driver.
owner="$(grep -E ':\(SDL_CreateGPUDevice\)$' "$map" | head -1 || true)"
case "$owner" in
  *libXDL_wgpu.a\(SDL_gpu.c.o\)*) ;;
  *)
    echo "link-order check FAILED: SDL_CreateGPUDevice is not provided by libXDL_wgpu.a (found: ${owner:-nothing})" >&2
    fail=1 ;;
esac
grep -qE 'libXDL_wgpu\.a\(SDL_gpu_webgpu\.c\.o\)' "$map" || {
  echo "link-order check FAILED: the XDL_wgpu WebGPU driver (SDL_gpu_webgpu.c.o) is not linked" >&2
  fail=1
}

[ "$fail" -eq 0 ] && echo "link-order check OK: SDL_GPU comes from libXDL_wgpu.a, no stock libSDL3.a GPU objects ($map)"
exit "$fail"

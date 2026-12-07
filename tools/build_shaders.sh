#!/usr/bin/env bash
# Regenerate every compiled shader from the GLSL sources in data/shader/:
#
#   *.vert / *.frag  --glslc-->  .spv  --spirv-cross-->  .msl
#                                      --spirv-cross-->  .hlsl --dxc--> .dxil
#                    --glslc -DSUPERTUX_SEPARATE_SAMPLERS--> --naga--> .wgsl
#
# The .spv files are the Vulkan path on Linux (and the Windows Vulkan
# fallback). MSL feeds SDL's native Metal backend, DXIL feeds native
# Direct3D 12. Conventions follow SDL_CreateGPUShader docs: fragment
# resources in HLSL spaces 2 (textures/samplers) + 3 (uniforms), MSL
# argument tables [[texture(n)]]/[[sampler(n)]]/[[buffer(n)]], entry
# "main0" for Metal and "main" for Direct3D.
#
# The .wgsl files feed the browser's WebGPU path (SDL_GPU through
# external/XDL_wgpu). WGSL has no combined image samplers, so the GLSL is
# compiled a second time with SUPERTUX_SEPARATE_SAMPLERS (see
# data/shader/gpu_sampler.h; texture slot N is binding 2N, its sampler 2N+1,
# bind groups: fragment samplers set 2, fragment uniforms set 3) and naga
# translates that SPIR-V (an intermediate, not committed) to WGSL.
#
# Usage: tools/build_shaders.sh [--check]
#   --check   regenerate into a scratch directory and fail (exit 1) if any
#             output differs from the committed files, leaving them untouched.
#
# Tools (override with GLSLC / SPIRV_CROSS / DXC / NAGA):
#   glslc        apt: glslc            (shaderc, 2023.8 on Ubuntu 24.04)
#   spirv-cross  apt: spirv-cross      (2021.01.15 on Ubuntu 24.04)
#   naga         `cargo install naga-cli --version 31.0.1 --locked` (NAGA=...)
#   dxc          Microsoft's official Linux tarball from
#                microsoft/DirectXShaderCompiler releases (the distro
#                directx-shader-compiler build crashes on some CPUs).
#                CI uses v1.8.2505.1; see .github/workflows/shaders.yml.
#     DXC=/path/to/dxc/bin/dxc LD_LIBRARY_PATH=/path/to/dxc/lib tools/build_shaders.sh
#
# Output is deterministic for a fixed tool version, but differs between
# versions (SPIR-V decoration order, spirv-cross spelling of intrinsics,
# DXIL hashes), so only the versions above are expected to match the
# committed files byte for byte.
set -euo pipefail

GLSLC="${GLSLC:-glslc}"
SPIRV_CROSS="${SPIRV_CROSS:-spirv-cross}"
DXC="${DXC:-dxc}"
NAGA="${NAGA:-naga}"

root="$(cd "$(dirname "$0")/.." && pwd)"
src="$root/data/shader"
check=0
case "${1:-}" in
  "") ;;
  --check) check=1 ;;
  *) echo "usage: $0 [--check]" >&2; exit 2 ;;
esac

for tool in "$GLSLC" "$SPIRV_CROSS" "$DXC" "$NAGA"; do
  command -v "$tool" >/dev/null || { echo "error: '$tool' not found (see header of $0)" >&2; exit 1; }
done

if [ "$check" = 1 ]; then
  out="$(mktemp -d)"
  trap 'rm -rf "$out"' EXIT
else
  out="$src"
fi

shaders=(gpu_textured.vert gpu_fullscreen.vert gpu_textured.frag gpu_fsr_easu.frag gpu_fsr_rcas.frag)

for glsl in "${shaders[@]}"; do
  if [[ "$glsl" == *.vert ]]; then stage=vert; profile=vs; else stage=frag; profile="ps"; fi
  # The RCAS pass was shipped optimized (inlined, no debug names); the rest
  # unoptimized. Keep that split so the committed intent is preserved.
  opt=-O0
  [[ "$glsl" == gpu_fsr_rcas.frag ]] && opt=-O

  # Run from the source dir so #include "ffx_*.h" resolves; no -g, so the
  # output carries no paths.
  (cd "$src" && "$GLSLC" --target-env=vulkan1.0 "$opt" "$glsl" -o "$out/$glsl.spv")

  "$SPIRV_CROSS" --msl --msl-version 20000 \
    --rename-entry-point main main0 "$stage" \
    "$out/$glsl.spv" --output "$out/$glsl.msl"

  "$SPIRV_CROSS" --hlsl --shader-model 60 \
    "$out/$glsl.spv" --output "$out/$glsl.hlsl"
  "$DXC" -T "${profile}_6_0" -E main "$out/$glsl.hlsl" -Fo "$out/$glsl.dxil"
  rm -f "$out/$glsl.hlsl"

  # WebGPU: same GLSL with separate texture/sampler bindings, then SPIR-V -> WGSL.
  # --keep-coordinate-space: SDL_GPU and WebGPU share a Y-up NDC, so gl_Position
  # must not be flipped as for Vulkan. naga validates the module and exits non-zero when it is not valid WGSL.
  (cd "$src" && "$GLSLC" --target-env=vulkan1.0 "$opt" -DSUPERTUX_SEPARATE_SAMPLERS=1 "$glsl" -o "$out/$glsl.wgsl.spv")
  "$NAGA" --keep-coordinate-space "$out/$glsl.wgsl.spv" "$out/$glsl.wgsl" 2>/dev/null
  rm -f "$out/$glsl.wgsl.spv"

  echo "== $glsl: $(wc -c < "$out/$glsl.spv") B SPIR-V, $(wc -c < "$out/$glsl.msl") B MSL, $(wc -c < "$out/$glsl.dxil") B DXIL, $(wc -c < "$out/$glsl.wgsl") B WGSL"
done

if [ "$check" = 1 ]; then
  status=0
  for glsl in "${shaders[@]}"; do
    for ext in spv msl dxil wgsl; do
      if ! cmp -s "$out/$glsl.$ext" "$src/$glsl.$ext"; then
        echo "MISMATCH: data/shader/$glsl.$ext is not what the GLSL generates" >&2
        status=1
      fi
    done
  done
  [ "$status" = 0 ] && echo "shaders up to date." || echo "Run tools/build_shaders.sh and commit the result." >&2
  exit "$status"
fi
echo done.

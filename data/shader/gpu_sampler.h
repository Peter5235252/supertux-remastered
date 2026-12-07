// Sampler declarations shared by the fragment shaders.
//
// Vulkan, Metal and Direct3D 12 (SDL_GPU) take combined image samplers:
// "set = 2, binding = N" is texture slot N.
//
// WGSL has no combined samplers, so tools/build_shaders.sh compiles the
// WebGPU variant with SUPERTUX_SEPARATE_SAMPLERS: slot N becomes a texture at
// binding 2N and its sampler at binding 2N+1, the layout SDL_GPU's WebGPU
// backend (external/XDL_wgpu) expects. The default output is unchanged.
#ifdef SUPERTUX_SEPARATE_SAMPLERS
#define DECLARE_SAMPLER2D(name, slot) \
  layout(set = 2, binding = 2 * (slot)) uniform texture2D name##_texture; \
  layout(set = 2, binding = 2 * (slot) + 1) uniform sampler name##_sampler;
#define SAMPLER2D(name) sampler2D(name##_texture, name##_sampler)
#else
#define DECLARE_SAMPLER2D(name, slot) \
  layout(set = 2, binding = (slot)) uniform sampler2D name;
#define SAMPLER2D(name) name
#endif

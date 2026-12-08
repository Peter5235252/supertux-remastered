//  SuperTux
//  Copyright (C) 2026 SuperTux-HD contributors
//
//  This program is free software: you can redistribute it and/or modify
//  it under the terms of the GNU General Public License as published by
//  the Free Software Foundation, either version 3 of the License, or
//  (at your option) any later version.
//
//  This program is distributed in the hope that it will be useful,
//  but WITHOUT ANY WARRANTY; without even the implied warranty of
//  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
//  GNU General Public License for more details.
//
//  You should have received a copy of the GNU General Public License
//  along with this program.  If not, see <http://www.gnu.org/licenses/>.

#include "video/gpu/gpu_video_system.hpp"

#include <algorithm>
#include <cstring>
#include <cstdlib>
#include <map>
#include <sstream>
#include <tuple>

#include "supertux/gameconfig.hpp"
#include "supertux/globals.hpp"
#include "util/log.hpp"
#include "video/blend.hpp"
#include "video/color_transform.hpp"
#include "video/fsr.hpp"
#include "video/gpu/gpu_pipeline.hpp"
#include "video/gpu/gpu_renderer.hpp"
#include "video/gpu/gpu_texture.hpp"
#include "video/sampler.hpp"
#include "video/sdl_surface.hpp"
#include "video/sdl_surface_ptr.hpp"
#include "video/texture_manager.hpp"
#include "video/viewport.hpp"
#ifdef __EMSCRIPTEN__
// SDL_GPU_SHADERFORMAT_WGSL comes from XDL_wgpu, which also supplies the
// WebGPU implementation of SDL_GPU (stock SDL3 has none).
#include <XDL_wgpu.h>
#endif


namespace {

/** Wait for a fence. In the browser the wait is a polled sleep (the page
    stays alive; this is what XDL_wgpu does internally) with a timeout, so a
    stalled or lost device ends in a log line instead of a frozen tab. */
bool
wait_for_fence(SDL_GPUDevice* device, SDL_GPUFence* fence, Uint64 timeout_ms)
{
#ifdef __EMSCRIPTEN__
  const Uint64 start = SDL_GetTicks();
  while (!SDL_QueryGPUFence(device, fence))
  {
    if (SDL_GetTicks() - start > timeout_ms)
      return false;
    SDL_DelayNS(500000); // yields to the browser (Asyncify)
  }
  return true;
#else
  (void) timeout_ms;
  return SDL_WaitForGPUFences(device, true, &fence, 1);
#endif
}

} // namespace

void
GPUVideoSystem::DeviceDeleter::operator()(SDL_GPUDevice* d) const
{
  if (d)
    SDL_DestroyGPUDevice(d);
}

GPUVideoSystem::GPUVideoSystem() :
  m_device(),
  m_viewport(Rect(0, 0, 1920, 1080), Vector(1.0f, 1.0f)),
  m_texture_manager(),
  m_renderer(),
  m_lightmap(),
  m_clear_color(0.1f, 0.2f, 0.4f),
  m_vsync_mode(1),
  m_cmd(nullptr),
  m_recording(false),
  m_swapchain(nullptr),
  m_swap_w(0),
  m_swap_h(0),
  m_present_target(nullptr),
  m_present_w(0),
  m_present_h(0),
  m_present_format(SDL_GPU_TEXTUREFORMAT_INVALID),
  m_compose_target(nullptr),
  m_compose_w(0),
  m_compose_h(0),
  m_compose_format(SDL_GPU_TEXTUREFORMAT_INVALID),
  m_split_frame(false),
  m_final_pass(false),
  m_scene_active(false),
  m_ui_phase(false),
  m_screen_pass_begun(false),
  m_lightmap_pass(false),
  m_dropped_draw_reported(false),
  m_inflight(nullptr),
  m_active_target(nullptr),
  m_active_w(0),
  m_active_h(0),
  m_backbuffer_copy(nullptr),
  m_backbuffer_w(0),
  m_backbuffer_h(0),
  m_backbuffer_format(SDL_GPU_TEXTUREFORMAT_INVALID),
  m_backbuffer_copied(false),
  m_pixel_requests(),
  m_readback_recorded(),
  m_readback_inflight(),
  m_stats(),
  m_stats_sum(),
  m_stats_interval(0),
  m_stats_frames(0),
  m_stats_last_ns(0),
  m_arena(),
  m_uploaded_bytes(0),
  m_draws(),
  m_staging(nullptr),
  m_vertex_buf(nullptr),
  m_vertex_capacity(0),
  m_pipelines(),
  m_white_texture(),
  m_clear_texture(),
  m_shared_samplers(),
  m_scene_target(nullptr),
  m_fsr_intermediate(nullptr),
  m_scene_w(0),
  m_scene_h(0),
  m_post_format(SDL_GPU_TEXTUREFORMAT_INVALID),
  m_hdr_active(false),
  m_upload_cmd(nullptr),
  m_upload_bytes(0)
{
  create_sdl_window(0);
  if (const char* s = getenv("SUPERTUX_GPU_STATS"))
    m_stats_interval = std::max(0, atoi(s));

  // Native backend per OS: Metal on macOS, Direct3D 12 on Windows with a
  // Vulkan fallback for machines without D3D12, Vulkan on Linux,
  // WebGPU on Emscripten/WASM.
  // (SDL_GPU has no Direct3D 11 backend, so D3D11 is not an option.)
#if defined(__EMSCRIPTEN__)
  // Debug mode off: XDL_wgpu would turn every uncaptured WebGPU error into an
  // assertion. Errors are logged, and VideoSystem::create validates startup.
  SDL_SetHint(SDL_HINT_GPU_DRIVER, "webgpu");
  m_device.reset(SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_WGSL, false, nullptr));
#elif defined(__ANDROID__)
  // Mobile Vulkan GPUs vary widely. The renderer does not need SDL_GPU's
  // optional Vulkan features, so disable them for broader Android support.
  const SDL_PropertiesID gpu_props = SDL_CreateProperties();
  if (!gpu_props)
  {
    throw std::runtime_error(std::string("Couldn't create Android GPU properties: ") + SDL_GetError());
  }

  const bool gpu_props_ok =
    SDL_SetBooleanProperty(gpu_props, SDL_PROP_GPU_DEVICE_CREATE_DEBUGMODE_BOOLEAN, false) &&
    SDL_SetBooleanProperty(gpu_props, SDL_PROP_GPU_DEVICE_CREATE_VERBOSE_BOOLEAN, false) &&
    SDL_SetStringProperty(gpu_props, SDL_PROP_GPU_DEVICE_CREATE_NAME_STRING, "vulkan") &&
    SDL_SetBooleanProperty(gpu_props, SDL_PROP_GPU_DEVICE_CREATE_SHADERS_SPIRV_BOOLEAN, true) &&
    SDL_SetBooleanProperty(gpu_props, SDL_PROP_GPU_DEVICE_CREATE_VULKAN_REQUIRE_HARDWARE_ACCELERATION_BOOLEAN, true) &&
    SDL_SetBooleanProperty(gpu_props, SDL_PROP_GPU_DEVICE_CREATE_FEATURE_CLIP_DISTANCE_BOOLEAN, false) &&
    SDL_SetBooleanProperty(gpu_props, SDL_PROP_GPU_DEVICE_CREATE_FEATURE_DEPTH_CLAMPING_BOOLEAN, false) &&
    SDL_SetBooleanProperty(gpu_props, SDL_PROP_GPU_DEVICE_CREATE_FEATURE_INDIRECT_DRAW_FIRST_INSTANCE_BOOLEAN, false) &&
    SDL_SetBooleanProperty(gpu_props, SDL_PROP_GPU_DEVICE_CREATE_FEATURE_ANISOTROPY_BOOLEAN, false);

  if (!gpu_props_ok)
  {
    const std::string error = SDL_GetError();
    SDL_DestroyProperties(gpu_props);
    throw std::runtime_error("Couldn't configure Android Vulkan GPU: " + error);
  }

  m_device.reset(SDL_CreateGPUDeviceWithProperties(gpu_props));
  SDL_DestroyProperties(gpu_props);
  log_info << "Android SDL_GPU Vulkan compatibility profile enabled" << std::endl;
#elif defined(__APPLE__)
  SDL_SetHint(SDL_HINT_GPU_DRIVER, "metal");
  m_device.reset(SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_MSL, true, nullptr));
#elif defined(_WIN32)
  SDL_SetHint(SDL_HINT_GPU_DRIVER, "direct3d12");
  m_device.reset(SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_DXIL, true, nullptr));
  if (!m_device)
  {
    log_warning << "Direct3D 12 unavailable (" << SDL_GetError() << "); trying Vulkan fallback" << std::endl;
    SDL_ClearError();
    SDL_SetHint(SDL_HINT_GPU_DRIVER, "vulkan");
    m_device.reset(SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV, true, nullptr));
  }
#else
  SDL_SetHint(SDL_HINT_GPU_DRIVER, "vulkan");
  m_device.reset(SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV, true, nullptr));
#endif
  if (!m_device)
  {
    std::ostringstream msg;
    msg << "Couldn't create SDL_GPUDevice: " << SDL_GetError();
    SDL_ClearError();
    throw std::runtime_error(msg.str());
  }
  log_info << "SDL_GPU driver: " << SDL_GetGPUDeviceDriver(m_device.get()) << std::endl;

  if (!SDL_ClaimWindowForGPUDevice(m_device.get(), m_sdl_window.get()))
  {
    std::ostringstream msg;
    msg << "Couldn't claim window for GPU device: " << SDL_GetError();
    SDL_ClearError();
    throw std::runtime_error(msg.str());
  }

  m_texture_manager.reset(new TextureManager);
  m_renderer.reset(new GPURenderer(*this, true));
  m_lightmap.reset(new GPURenderer(*this, false));

  ensure_vertex_capacity(INITIAL_VERTEX_BYTES);
  m_arena.reserve(INITIAL_VERTEX_BYTES / sizeof(float));

  const SDL_GPUTextureFormat target_format =
    SDL_GetGPUSwapchainTextureFormat(m_device.get(), m_sdl_window.get());
  m_pipelines.reset(new GPUPipeline(m_device.get(), target_format));

  auto make_solid = [this](Uint8 fill) {
    SDLSurfacePtr surface = SDLSurface::create_rgba(1, 1);
    memset(surface->pixels, fill, 4);
    TexturePtr tex(new GPUTexture(this, *surface, Sampler()));
    return tex;
  };
  m_white_texture = make_solid(0xFF);
  m_clear_texture = make_solid(0x00);

  apply_config();
}

GPUVideoSystem::~GPUVideoSystem()
{
  flush_uploads(true);
  m_texture_manager.reset();
  m_renderer.reset();
  m_lightmap.reset();
  m_white_texture.reset();
  m_clear_texture.reset();
  m_pipelines.reset();
  if (m_scene_target)
    SDL_ReleaseGPUTexture(m_device.get(), m_scene_target);
  if (m_fsr_intermediate)
    SDL_ReleaseGPUTexture(m_device.get(), m_fsr_intermediate);
  if (m_present_target)
    SDL_ReleaseGPUTexture(m_device.get(), m_present_target);
  if (m_compose_target)
    SDL_ReleaseGPUTexture(m_device.get(), m_compose_target);
  m_compose_target = nullptr;
  m_scene_target = nullptr;
  m_fsr_intermediate = nullptr;
  for (const auto& entry : m_shared_samplers)
    SDL_ReleaseGPUSampler(m_device.get(), entry.second);
  m_shared_samplers.clear();
  if (m_inflight)
  {
    SDL_WaitForGPUFences(m_device.get(), true, &m_inflight, 1);
    SDL_ReleaseGPUFence(m_device.get(), m_inflight);
    m_inflight = nullptr;
  }
#ifdef __EMSCRIPTEN__
  while (!m_inflight_frames.empty())
    poll_inflight(true);
#endif
  release_readback(m_readback_recorded);
  release_readback(m_readback_inflight);
  if (m_backbuffer_copy)
    SDL_ReleaseGPUTexture(m_device.get(), m_backbuffer_copy);
  if (m_vertex_buf)
    SDL_ReleaseGPUBuffer(m_device.get(), m_vertex_buf);
  if (m_staging)
    SDL_ReleaseGPUTransferBuffer(m_device.get(), m_staging);
  if (m_device && m_sdl_window)
    SDL_ReleaseWindowFromGPUDevice(m_device.get(), m_sdl_window.get());
}

SDL_GPUCommandBuffer*
GPUVideoSystem::upload_command_buffer()
{
  if (!m_upload_cmd)
    m_upload_cmd = SDL_AcquireGPUCommandBuffer(m_device.get());
  return m_upload_cmd;
}

void
GPUVideoSystem::note_upload(Uint32 bytes)
{
  // Large enough to amortize the round trip, small enough to bound the CPU
  // memory the pending transfer buffers hold.
  constexpr Uint32 MAX_PENDING_UPLOAD_BYTES = 16u * 1024u * 1024u;
  m_upload_bytes += bytes;
  m_uploaded_total_bytes += bytes;
  ++m_uploaded_textures;
  if (m_upload_bytes >= MAX_PENDING_UPLOAD_BYTES)
    flush_uploads(true);
}

void
GPUVideoSystem::flush_uploads(bool wait)
{
  if (!m_upload_cmd)
    return;
  SDL_GPUCommandBuffer* cmd = m_upload_cmd;
  m_upload_cmd = nullptr;
  m_upload_bytes = 0;
  SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
  if (fence)
  {
    if (wait && !wait_for_fence(m_device.get(), fence, 10000))
      log_warning << "GPU texture upload did not finish within 10 s" << std::endl;
    SDL_ReleaseGPUFence(m_device.get(), fence);
  }
}

void
GPUVideoSystem::create_all_pipelines()
{
  for (Blend blend : {Blend::NONE, Blend::BLEND, Blend::ADD, Blend::MOD})
  {
    m_pipelines->for_blend(blend, false);
    m_pipelines->for_blend(blend, true);
  }
  m_pipelines->for_post(true);
  m_pipelines->for_post(false);
}

std::string
GPUVideoSystem::get_name() const
{
#ifdef __EMSCRIPTEN__
  return "WebGPU (SDL_GPU)";
#endif
  std::ostringstream out;
  out << "SDL_GPU";
  if (m_device)
    out << " (" << SDL_GetGPUDeviceDriver(m_device.get()) << ")";
  return out.str();
}

Renderer&
GPUVideoSystem::get_renderer() const
{
  return *m_renderer;
}

Renderer&
GPUVideoSystem::get_lightmap() const
{
  return *m_lightmap;
}

TexturePtr
GPUVideoSystem::new_texture(const SDL_Surface& image, const Sampler& sampler)
{
  return TexturePtr(new GPUTexture(this, image, sampler));
}

void
GPUVideoSystem::apply_config()
{
  apply_video_mode();

#ifndef __ANDROID__
  Size target_size = (g_config->use_fullscreen && g_config->fullscreen_size != Size(0, 0)) ?
    g_config->fullscreen_size :
    g_config->window_size;
#else
  Size target_size = m_desktop_size;
#endif
  m_viewport = Viewport::from_size(target_size, m_desktop_size);
  set_vsync(g_config->vsync);
  // HDR after vsync: set_hdr() re-applies the stored present mode, and
  // forces the toggle back off when the display refuses the composition.
  if (g_config->use_hdr != m_hdr_active)
    g_config->use_hdr = set_hdr(g_config->use_hdr);
}

float
GPUVideoSystem::fsr_render_scale() const
{
  return g_config ? fsr::render_scale(g_config->fsr_mode) : 1.0f;
}

bool
GPUVideoSystem::fsr_post_active() const
{
  // The post chain also runs for the colorblind transform alone (fsr_mode 0:
  // full-resolution scene, RCAS pass with sharpening skipped).
  return g_config && (fsr::splits_ui(g_config->fsr_mode) || g_config->colorblind_mode != 0);
}

bool
GPUVideoSystem::fsr_upscale_active() const
{
  return g_config && fsr::upscales(g_config->fsr_mode);
}

bool
GPUVideoSystem::ui_split_active() const
{
  return g_config && fsr::splits_ui(g_config->fsr_mode);
}

Rect
GPUVideoSystem::render_viewport_rect() const
{
  if (m_lightmap_pass)
    return Rect(0, 0, static_cast<int>(m_active_w), static_cast<int>(m_active_h));
  const Rect& vprect = m_viewport.get_rect();
  // The UI phase and unscaled frames draw at native size; only the world
  // phase (or an unsplit colorblind frame) draws into the scene target.
  if (!m_scene_active || m_ui_phase || m_swap_w == 0 || m_swap_h == 0)
    return vprect;
  return fsr::scale_rect(vprect, static_cast<float>(m_scene_w) / static_cast<float>(m_swap_w));
}

void
GPUVideoSystem::ensure_post_targets()
{
  const float scale = fsr_render_scale();
  const Size scaled = fsr::scaled_size(static_cast<int>(m_swap_w), static_cast<int>(m_swap_h), scale);
  const Uint32 want_w = static_cast<Uint32>(scaled.width);
  const Uint32 want_h = static_cast<Uint32>(scaled.height);
  const SDL_GPUTextureFormat want_fmt =
    SDL_GetGPUSwapchainTextureFormat(m_device.get(), m_sdl_window.get());
  if (m_scene_target && want_w == m_scene_w && want_h == m_scene_h &&
      m_fsr_intermediate && want_fmt == m_post_format)
    return;

  if (m_scene_target)
    SDL_ReleaseGPUTexture(m_device.get(), m_scene_target);
  if (m_fsr_intermediate)
    SDL_ReleaseGPUTexture(m_device.get(), m_fsr_intermediate);
  m_scene_target = nullptr;
  m_fsr_intermediate = nullptr;

  const SDL_GPUTextureFormat fmt =
    SDL_GetGPUSwapchainTextureFormat(m_device.get(), m_sdl_window.get());
  auto make_target = [&](Uint32 w, Uint32 h, SDL_GPUTextureFormat format) {    SDL_GPUTextureCreateInfo info{};
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = format;
    info.usage = static_cast<SDL_GPUTextureUsageFlags>(
      SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET);
    info.width = w;
    info.height = h;
    info.layer_count_or_depth = 1;
    info.num_levels = 1;
    info.sample_count = SDL_GPU_SAMPLECOUNT_1;
    SDL_GPUTexture* tex = SDL_CreateGPUTexture(m_device.get(), &info);
    if (!tex)
      throw std::runtime_error("Couldn't create FSR render target");
    return tex;
  };
  m_scene_target = make_target(want_w, want_h, fmt);
  // EASU emits negative lobes; the EASU->RCAS intermediate must be FP16
  // or they clip to zero and RCAS reconstructs grid artifacts from them.
  m_fsr_intermediate = make_target(m_swap_w, m_swap_h,
    SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT);
  m_scene_w = want_w;
  m_scene_h = want_h;
  m_post_format = fmt;
}

void
GPUVideoSystem::run_world_chain()
{
  // EASU upscales scene -> intermediate (display size), then RCAS sharpens
  // the intermediate (or the full-size scene, in sharpen-only mode) into
  // the UI target. Only the world has been drawn so far, so neither the
  // colorblind matrix nor the HDR encode runs here: the UI is drawn on top
  // afterwards and the final pass (if any) covers both.
  SDL_GPUTexture* rcas_src = m_fsr_intermediate;
  Uint32 rcas_w = m_swap_w;
  Uint32 rcas_h = m_swap_h;
  if (fsr_upscale_active())
  {
    run_post_pass(true, m_scene_target, m_scene_w, m_scene_h,
                  m_fsr_intermediate, m_swap_w, m_swap_h);
  }
  else
  {
    rcas_src = m_scene_target;
    rcas_w = m_scene_w;
    rcas_h = m_scene_h;
  }

  const float sharp = g_config ? g_config->fsr_sharpness : 0.5f;
  const float stops = (1.0f - std::min(1.0f, std::max(0.0f, sharp))) * 2.0f;
  run_post_pass(false, rcas_src, rcas_w, rcas_h,
                ui_target(), m_swap_w, m_swap_h, stops, true, false);
}

void
GPUVideoSystem::run_output_transform_only()
{
  run_post_pass(false, m_scene_target, m_scene_w, m_scene_h,
                m_present_target, m_swap_w, m_swap_h, 0.0f, false, true);
}

void
GPUVideoSystem::ensure_present_target()
{
  const auto format = SDL_GetGPUSwapchainTextureFormat(m_device.get(), m_sdl_window.get());
  if (m_present_target && m_present_w == m_swap_w && m_present_h == m_swap_h &&
      m_present_format == format)
    return;
  if (m_present_target)
    SDL_ReleaseGPUTexture(m_device.get(), m_present_target);
  SDL_GPUTextureCreateInfo info{};
  info.type = SDL_GPU_TEXTURETYPE_2D;
  info.format = format;
  info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
  info.width = m_swap_w;
  info.height = m_swap_h;
  info.layer_count_or_depth = 1;
  info.num_levels = 1;
  info.sample_count = SDL_GPU_SAMPLECOUNT_1;
  m_present_target = SDL_CreateGPUTexture(m_device.get(), &info);
  if (!m_present_target)
    throw std::runtime_error(std::string("Couldn't create presentation target: ") + SDL_GetError());
  m_present_w = m_swap_w;
  m_present_h = m_swap_h;
  m_present_format = format;
}

void
GPUVideoSystem::ensure_compose_target()
{
  const auto format = SDL_GetGPUSwapchainTextureFormat(m_device.get(), m_sdl_window.get());
  if (m_compose_target && m_compose_w == m_swap_w && m_compose_h == m_swap_h &&
      m_compose_format == format)
    return;
  if (m_compose_target)
    SDL_ReleaseGPUTexture(m_device.get(), m_compose_target);
  SDL_GPUTextureCreateInfo info{};
  info.type = SDL_GPU_TEXTURETYPE_2D;
  info.format = format;
  info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
  info.width = m_swap_w;
  info.height = m_swap_h;
  info.layer_count_or_depth = 1;
  info.num_levels = 1;
  info.sample_count = SDL_GPU_SAMPLECOUNT_1;
  m_compose_target = SDL_CreateGPUTexture(m_device.get(), &info);
  if (!m_compose_target)
    throw std::runtime_error(std::string("Couldn't create composition target: ") + SDL_GetError());
  m_compose_w = m_swap_w;
  m_compose_h = m_swap_h;
  m_compose_format = format;
}

void
GPUVideoSystem::run_post_pass(bool easu,
                             SDL_GPUTexture* src, Uint32 src_w, Uint32 src_h,
                             SDL_GPUTexture* dst, Uint32 dst_w, Uint32 dst_h,
                             float stops, bool sharpen, bool output_transform)
{
  SDL_GPUColorTargetInfo target{};
  target.texture = dst;
  target.load_op = SDL_GPU_LOADOP_DONT_CARE;
  target.store_op = SDL_GPU_STOREOP_STORE;
  ++m_stats.render_passes;
  SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(m_cmd, &target, 1, nullptr);

  SDL_BindGPUGraphicsPipeline(pass, m_pipelines->for_post(easu));

  SDL_GPUSampler* sampler = get_shared_sampler(true, GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE);
  SDL_GPUTextureSamplerBinding binding{src, sampler};
  SDL_BindGPUFragmentSamplers(pass, 0, &binding, 1);

  if (easu)
  {
    // inputViewport/inputSize/outputSize, 6 floats.
    const float fw = static_cast<float>(src_w);
    const float fh = static_cast<float>(src_h);
    const float dw = static_cast<float>(dst_w);
    const float dh = static_cast<float>(dst_h);
    const float ubo[6] = {fw, fh, fw, fh, dw, dh};
    SDL_PushGPUFragmentUniformData(m_cmd, 0, ubo, sizeof(ubo));
    ++m_stats.uniform_pushes;
  }
  else
  {
    // RCAS tail: sharpness stops + HDR output transform. SDR keeps the
    // exact legacy behavior (hdrEnabled = 0 leaves values untouched).
    const SDL_GPUTextureFormat swap_fmt =
      SDL_GetGPUSwapchainTextureFormat(m_device.get(), m_sdl_window.get());
    const float hdr_on = (output_transform && m_hdr_active &&
      swap_fmt == SDL_GPU_TEXTUREFORMAT_R10G10B10A2_UNORM) ? 1.0f : 0.0f;
    const float headroom = g_config ? g_config->hdr_headroom : 2.0f;
    // Colorblind correction (layout: see RcasUBO in gpu_fsr_rcas.frag).
    const auto cb_mode = output_transform ?
      color_transform::colorblind_from_int(g_config ? g_config->colorblind_mode : 0) :
      color_transform::Colorblind::OFF;
    const auto cb = color_transform::correction_matrix(cb_mode);
    const float sharpen_disabled = sharpen ? 0.0f : 1.0f;
    const float ubo[20] = {
      stops, hdr_on, headroom, sharpen_disabled,
      cb_mode != color_transform::Colorblind::OFF ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f,
      cb[0], cb[1], cb[2], 0.0f,
      cb[3], cb[4], cb[5], 0.0f,
      cb[6], cb[7], cb[8], 0.0f};
    SDL_PushGPUFragmentUniformData(m_cmd, 0, ubo, sizeof(ubo));
    ++m_stats.uniform_pushes;
  }

  SDL_GPUViewport vp{0.0f, 0.0f,
    static_cast<float>(dst_w), static_cast<float>(dst_h), 0.0f, 1.0f};
  SDL_SetGPUViewport(pass, &vp);
  SDL_Rect sc{0, 0, static_cast<int>(dst_w), static_cast<int>(dst_h)};
  SDL_SetGPUScissor(pass, &sc);

  SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
  SDL_EndGPURenderPass(pass);
}

bool
GPUVideoSystem::begin_frame()
{
  if (m_cmd)
    return m_swapchain != nullptr;

  m_cmd = SDL_AcquireGPUCommandBuffer(m_device.get());
  if (!m_cmd)
  {
    log_warning << "SDL_AcquireGPUCommandBuffer failed: " << SDL_GetError() << std::endl;
    SDL_ClearError();
    return false;
  }

  m_swapchain = nullptr;
  m_swap_w = 0;
  m_swap_h = 0;
  if (!SDL_AcquireGPUSwapchainTexture(m_cmd, m_sdl_window.get(), &m_swapchain, &m_swap_w, &m_swap_h))
  {
    log_warning << "SDL_AcquireGPUSwapchainTexture failed: " << SDL_GetError() << std::endl;
    SDL_ClearError();
    SDL_CancelGPUCommandBuffer(m_cmd);
    m_cmd = nullptr;
    return false;
  }

  m_frame_start_ns = SDL_GetTicksNS(); // after the (vsync-blocking) acquire
  if (!m_swapchain)
    return false; // Minimized; flip() submits the empty command buffer.

  {
    static bool s_fmt_logged = false;
    if (!s_fmt_logged)
    {
      s_fmt_logged = true;
      log_info << "GPUSWAPCHAIN format="
               << static_cast<int>(SDL_GetGPUSwapchainTextureFormat(m_device.get(), m_sdl_window.get()))
               << " size=" << m_swap_w << "x" << m_swap_h << std::endl;
    }
  }

  // The swapchain is only written during flip(), never downloaded.
  ensure_present_target();
  if (fsr_post_active())
    ensure_post_targets();

  // Frame layout, fixed for the whole frame. A split frame draws the world
  // at the FSR scale, upscales it, then draws the UI at native resolution;
  // if the colorblind transform or the HDR encode is on, one more pass
  // after the UI applies it to the whole image.
  m_split_frame = ui_split_active();
  m_final_pass = false;
  if (m_split_frame)
  {
    const bool colorblind = g_config && g_config->colorblind_mode != 0;
    const bool hdr = m_hdr_active &&
      SDL_GetGPUSwapchainTextureFormat(m_device.get(), m_sdl_window.get()) ==
        SDL_GPU_TEXTUREFORMAT_R10G10B10A2_UNORM;
    m_final_pass = colorblind || hdr;
    if (m_final_pass)
      ensure_compose_target();
  }
  m_ui_phase = false;
  m_scene_active = false;
  return true;
}

SDL_GPUTextureFormat
GPUVideoSystem::swapchain_format() const
{
  return SDL_GetGPUSwapchainTextureFormat(m_device.get(), m_sdl_window.get());
}

void
GPUVideoSystem::report_dropped_draw()
{
  // Minimized window: no swapchain, nothing to draw into. Not a bug.
  if (m_cmd && !m_swapchain)
    return;
  if (m_dropped_draw_reported)
    return;
  m_dropped_draw_reported = true;
  log_warning << "GPU draw dropped: no render pass is open (draw outside "
                 "start_draw()/end_draw(), or the lightmap pass ran after "
                 "the screen pass). Further occurrences are not logged."
              << std::endl;
}

bool
GPUVideoSystem::begin_lightmap_pass(GPUTexture& target)
{
  if (!begin_frame() || !target.get_handle())
    return false;
  if (m_screen_pass_begun)
  {
    log_warning << "Lightmap pass requested after the screen pass; skipping" << std::endl;
    return false;
  }
  if (m_recording)
    flush_pass();

  // Recording only: the render pass opens in end_screen_pass().
  m_active_target = target.get_handle();
  m_active_w = static_cast<Uint32>(target.get_texture_width());
  m_active_h = static_cast<Uint32>(target.get_texture_height());
  m_lightmap_pass = true;
  m_recording = true;
  return true;
}

void
GPUVideoSystem::begin_screen_pass()
{
  if (m_screen_pass_begun)
    return;
  if (!begin_frame())
    return;
  m_screen_pass_begun = true;
  m_backbuffer_copied = false;
  if (m_recording)
    flush_pass();
  m_lightmap_pass = false;

  m_ui_phase = false;
  m_scene_active = fsr_post_active();
  SDL_GPUTexture* target_tex = m_scene_active ? m_scene_target : m_present_target;
  m_active_target = target_tex;
  if (target_tex == m_present_target)
  {
    m_active_w = m_swap_w;
    m_active_h = m_swap_h;
  }
  else
  {
    m_active_w = m_scene_w;
    m_active_h = m_scene_h;
  }
  m_recording = (target_tex != nullptr);
}

void
GPUVideoSystem::begin_ui_phase()
{
  // Only a split frame whose world pass is recording switches targets
  // (a minimized window has no screen pass: nothing to do).
  if (!m_split_frame || !m_screen_pass_begun || m_ui_phase || m_lightmap_pass)
    return;
  if (m_recording)
    flush_pass();
  if (m_swapchain && m_scene_target && ui_target())
    run_world_chain();

  m_ui_phase = true;
  m_active_target = ui_target();
  m_active_w = m_swap_w;
  m_active_h = m_swap_h;
  m_backbuffer_copied = false;
  m_recording = (m_active_target != nullptr);
}

SDL_GPURenderPass*
GPUVideoSystem::begin_replay_pass(bool first)
{
  SDL_GPUColorTargetInfo target{};
  target.texture = m_active_target;
  target.store_op = SDL_GPU_STOREOP_STORE;
  if (!first || m_ui_phase)
  {
    // Later passes of a frame and the whole UI phase draw on top of what
    // is already there (the upscaled world).
    target.load_op = SDL_GPU_LOADOP_LOAD;
  }
  else if (m_lightmap_pass)
  {
    target.clear_color = SDL_FColor{0.0f, 0.0f, 0.0f, 1.0f};
    target.load_op = SDL_GPU_LOADOP_CLEAR;
  }
  else
  {
    target.clear_color = SDL_FColor{
      m_clear_color.red, m_clear_color.green, m_clear_color.blue, m_clear_color.alpha};
    target.load_op = SDL_GPU_LOADOP_CLEAR;
  }
  ++m_stats.render_passes;
  SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(m_cmd, &target, 1, nullptr);
  if (pass)
  {
    SDL_GPUViewport viewport{};
    viewport.w = static_cast<float>(m_active_w);
    viewport.h = static_cast<float>(m_active_h);
    viewport.min_depth = 0.0f;
    viewport.max_depth = 1.0f;
    SDL_SetGPUViewport(pass, &viewport);
  }
  return pass;
}

bool
GPUVideoSystem::can_use_backdrop() const
{
  return m_recording && !m_lightmap_pass && m_active_target && m_active_w != 0 && m_active_h != 0;
}

float*
GPUVideoSystem::alloc_vertices(Uint32 vertex_count, Uint32& first_vertex)
{
  const size_t old_floats = m_arena.size();
  first_vertex = static_cast<Uint32>(old_floats / 8);
  m_arena.resize(old_floats + static_cast<size_t>(vertex_count) * 8);
  return m_arena.data() + old_floats;
}

bool
GPUVideoSystem::DrawCmd::same_state(const DrawCmd& o) const
{
  return pipeline == o.pipeline &&
         diffuse == o.diffuse && diffuse_sampler == o.diffuse_sampler &&
         displacement == o.displacement && displacement_sampler == o.displacement_sampler &&
         is_displacement == o.is_displacement && backdrop == o.backdrop && blur == o.blur &&
         animate_x == o.animate_x && animate_y == o.animate_y &&
         scissor.x == o.scissor.x && scissor.y == o.scissor.y &&
         scissor.w == o.scissor.w && scissor.h == o.scissor.h;
}

void
GPUVideoSystem::record_draw(const DrawCmd& cmd)
{
  ++m_stats.draws_recorded;
  if (!m_draws.empty())
  {
    DrawCmd& last = m_draws.back();
    if (last.first_vertex + last.vertex_count == cmd.first_vertex && last.same_state(cmd))
    {
      last.vertex_count += cmd.vertex_count;
      return;
    }
  }
  m_draws.push_back(cmd);
}

void
GPUVideoSystem::ensure_vertex_capacity(size_t bytes)
{
  if (m_vertex_buf && bytes <= m_vertex_capacity)
    return;
  size_t cap = std::max<size_t>(m_vertex_capacity * 2, INITIAL_VERTEX_BYTES);
  while (cap < bytes)
    cap *= 2;
  cap = std::min<size_t>(cap, 0xFFFFFFF0u);
  if (cap < bytes)
    throw std::runtime_error("Frame vertex data exceeds the maximum buffer size");

  // Draws already recorded into this command buffer keep the old buffers
  // alive (SDL defers the release until the commands finished). Only the
  // range not uploaded yet is re-uploaded into the new ones.
  if (m_vertex_buf)
    SDL_ReleaseGPUBuffer(m_device.get(), m_vertex_buf);
  if (m_staging)
    SDL_ReleaseGPUTransferBuffer(m_device.get(), m_staging);

  SDL_GPUBufferCreateInfo vbuf_info{};
  vbuf_info.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
  vbuf_info.size = static_cast<Uint32>(cap);
  m_vertex_buf = SDL_CreateGPUBuffer(m_device.get(), &vbuf_info);
  if (!m_vertex_buf)
    throw std::runtime_error("Couldn't create GPU vertex buffer");

  SDL_GPUTransferBufferCreateInfo stage_info{};
  stage_info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
  stage_info.size = static_cast<Uint32>(cap);
  m_staging = SDL_CreateGPUTransferBuffer(m_device.get(), &stage_info);
  if (!m_staging)
    throw std::runtime_error("Couldn't create GPU staging buffer");
  m_vertex_capacity = cap;
}

void
GPUVideoSystem::upload_arena()
{
  const size_t total = m_arena.size() * sizeof(float);
  if (total <= m_uploaded_bytes)
    return;
  ensure_vertex_capacity(total);

  // Only the range recorded since the last upload: earlier passes of this
  // frame already consumed theirs (same command buffer, disjoint ranges).
  const size_t from = m_uploaded_bytes;
  void* mapped = SDL_MapGPUTransferBuffer(m_device.get(), m_staging, true);
  if (!mapped)
    throw std::runtime_error("SDL_MapGPUTransferBuffer failed");
  memcpy(static_cast<Uint8*>(mapped) + from,
         reinterpret_cast<const Uint8*>(m_arena.data()) + from, total - from);
  SDL_UnmapGPUTransferBuffer(m_device.get(), m_staging);

  ++m_stats.copy_passes;
  SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(m_cmd);
  SDL_GPUTransferBufferLocation src{};
  src.transfer_buffer = m_staging;
  src.offset = static_cast<Uint32>(from);
  SDL_GPUBufferRegion dst{};
  dst.buffer = m_vertex_buf;
  dst.offset = static_cast<Uint32>(from);
  dst.size = static_cast<Uint32>(total - from);
  SDL_UploadToGPUBuffer(copy, &src, &dst, from == 0);
  SDL_EndGPUCopyPass(copy);

  m_stats.vertex_bytes += total - from;
  m_uploaded_bytes = total;
}

namespace {

// std140 fragment block: mat3 (48B) + backbuffer/game_time/animate(16B)
// + displacement_animate/is_displacement/blur (16B) = 80 bytes.
struct FragUniforms
{
  float f2uv[12];
  float backbuffer;
  float game_time;
  float animate_x;
  float animate_y;
  float disp_x;
  float disp_y;
  int32_t is_displacement;
  int32_t blur;
};
static_assert(sizeof(FragUniforms) == 80, "FragUniforms must be 80 bytes");

} // namespace

void
GPUVideoSystem::flush_pass()
{
  m_recording = false;
  if (!m_cmd || !m_active_target)
  {
    m_draws.clear();
    return;
  }

  // One copy pass for everything recorded since the last flush, before
  // the render pass opens.
  upload_arena();

  // Nothing drawn after the upscale (no HUD, no menu): skip the pass.
  if (m_ui_phase && m_draws.empty())
    return;

  SDL_GPURenderPass* pass = begin_replay_pass(true);
  if (!pass)
  {
    m_draws.clear();
    return;
  }

  // Replay state, invalid after every (re)begin of the pass.
  SDL_GPUGraphicsPipeline* bound_pipeline = nullptr;
  bool vertex_bound = false;
  bool samplers_valid = false;
  SDL_GPUTexture* b_diffuse = nullptr; SDL_GPUSampler* b_diffuse_s = nullptr;
  SDL_GPUTexture* b_disp = nullptr; SDL_GPUSampler* b_disp_s = nullptr;
  SDL_GPUTexture* b_third = nullptr;
  bool uniforms_valid = false;
  float b_ax = 0.0f, b_ay = 0.0f;
  int b_isdisp = 0, b_blur = 0;
  bool scissor_valid = false;
  SDL_Rect b_scissor{0, 0, 0, 0};
  auto reset_bound = [&]() {
    bound_pipeline = nullptr; vertex_bound = false; samplers_valid = false;
    uniforms_valid = false; scissor_valid = false;
  };

  const GPUTexture* clear_tex = clear_texture();
  SDL_GPUSampler* backdrop_sampler = get_shared_sampler(true, GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE);
  const float inv_w = 1.0f / static_cast<float>(m_active_w);
  const float inv_h = 1.0f / static_cast<float>(m_active_h);

  for (const DrawCmd& d : m_draws)
  {
    SDL_GPUTexture* backdrop = nullptr;
    int blur = 0;
    if (d.backdrop)
    {
      const bool had_copy = m_backbuffer_copied;
      backdrop = ensure_backbuffer_copy(pass);
      if (!pass)
        break;
      if (backdrop)
      {
        if (!had_copy)
          reset_bound();  // the pass was re-begun
        blur = d.blur;
      }
    }

    if (bound_pipeline != d.pipeline)
    {
      SDL_BindGPUGraphicsPipeline(pass, d.pipeline);
      bound_pipeline = d.pipeline;
#ifdef __EMSCRIPTEN__
      // XDL_wgpu drops all bound textures and samplers when a pipeline is
      // bound (the other SDL_GPU backends keep them), so a draw that only
      // changes the blend mode would get an empty sampler bind group.
      samplers_valid = false;
#endif
    }
    if (!vertex_bound)
    {
      SDL_GPUBufferBinding vb{};
      vb.buffer = m_vertex_buf;
      vb.offset = 0;
      SDL_BindGPUVertexBuffers(pass, 0, &vb, 1);
      vertex_bound = true;
    }

    SDL_GPUTexture* disp_h = d.displacement ? d.displacement
                                            : const_cast<GPUTexture*>(clear_tex)->get_handle();
    SDL_GPUSampler* disp_s = d.displacement ? d.displacement_sampler
                                            : const_cast<GPUTexture*>(clear_tex)->get_sampler_handle();
    SDL_GPUTexture* third = backdrop ? backdrop : const_cast<GPUTexture*>(clear_tex)->get_handle();
    if (!samplers_valid || b_diffuse != d.diffuse || b_diffuse_s != d.diffuse_sampler ||
        b_disp != disp_h || b_disp_s != disp_s || b_third != third)
    {
      SDL_GPUTextureSamplerBinding samplers[3] = {
        {d.diffuse, d.diffuse_sampler},
        {disp_h, disp_s},
        {third, backdrop ? backdrop_sampler
                         : const_cast<GPUTexture*>(clear_tex)->get_sampler_handle()},
      };
      SDL_BindGPUFragmentSamplers(pass, 0, samplers, 3);
      samplers_valid = true;
      b_diffuse = d.diffuse; b_diffuse_s = d.diffuse_sampler;
      b_disp = disp_h; b_disp_s = disp_s; b_third = third;
    }

    const int isdisp = d.is_displacement ? 1 : 0;
    if (!uniforms_valid || b_ax != d.animate_x || b_ay != d.animate_y ||
        b_isdisp != isdisp || b_blur != blur)
    {
      FragUniforms frag{};
      const float f2uv[12] = {
        inv_w, 0.0f, 0.0f, 0.0f,
        0.0f, inv_h, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f,
      };
      memcpy(frag.f2uv, f2uv, sizeof(f2uv));
      frag.backbuffer = 0.0f;
      frag.game_time = g_game_time;
      frag.animate_x = d.animate_x;
      frag.animate_y = d.animate_y;
      frag.is_displacement = isdisp;
      frag.blur = blur;
#ifdef __EMSCRIPTEN__
      // XDL_wgpu gives each command buffer a 1 MiB uniform ring and every
      // push takes 256 bytes: 4096 pushes. Past that WebGPU rejects the
      // whole render pass. Keep drawing with the last uniforms instead (a
      // wrong blur/animation on a few draws beats losing the frame).
      // SUPERTUX_GPU_UNIFORM_BUDGET lowers the limit to exercise this path in tests.
      static const unsigned MAX_UNIFORM_PUSHES = []{
        const char* v = getenv("SUPERTUX_GPU_UNIFORM_BUDGET");
        return v ? static_cast<unsigned>(std::max(1, atoi(v))) : 4080u; // 4080 leaves room for the post passes
      }();
      if (m_stats.uniform_pushes >= MAX_UNIFORM_PUSHES)
      {
        static bool s_reported = false;
        if (!s_reported)
        {
          s_reported = true;
          log_warning << "GPU uniform ring nearly full (" << m_stats.uniform_pushes
                      << " pushes in one frame); further state changes this frame reuse the last uniforms"
                      << std::endl;
        }
      }
      else
#endif
      {
        SDL_PushGPUFragmentUniformData(m_cmd, 0, &frag, sizeof(frag));
        ++m_stats.uniform_pushes;
      }
      uniforms_valid = true;
      b_ax = d.animate_x; b_ay = d.animate_y; b_isdisp = isdisp; b_blur = blur;
    }

    if (!scissor_valid || b_scissor.x != d.scissor.x || b_scissor.y != d.scissor.y ||
        b_scissor.w != d.scissor.w || b_scissor.h != d.scissor.h)
    {
      SDL_SetGPUScissor(pass, &d.scissor);
      scissor_valid = true;
      b_scissor = d.scissor;
    }

    SDL_DrawGPUPrimitives(pass, d.vertex_count, 1, d.first_vertex, 0);
    ++m_stats.draw_calls;
  }

  if (pass)
    SDL_EndGPURenderPass(pass);
  m_draws.clear();
}

void
GPUVideoSystem::end_screen_pass()
{
  if (m_recording)
    flush_pass();
  if (m_lightmap_pass)
  {
    if (!m_pixel_requests.empty())
      record_lightmap_readback();
    m_lightmap_pass = false;
  }
  m_pixel_requests.clear();
}

void
GPUVideoSystem::request_lightmap_pixel(int x, int y, const std::shared_ptr<Color>& out)
{
  if (!lightmap_pass_open() || m_active_w == 0 || m_active_h == 0 || !out)
    return;
  x = std::min(std::max(x, 0), static_cast<int>(m_active_w) - 1);
  y = std::min(std::max(y, 0), static_cast<int>(m_active_h) - 1);
  m_pixel_requests.push_back({x, y, out});
}

void
GPUVideoSystem::record_lightmap_readback()
{
  release_readback(m_readback_recorded);
  if (!m_cmd || !m_active_target)
    return;

  SDL_GPUTransferBufferCreateInfo info{};
  info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
  info.size = m_active_w * m_active_h * 4;
  SDL_GPUTransferBuffer* buffer = SDL_CreateGPUTransferBuffer(m_device.get(), &info);
  if (!buffer)
  {
    log_warning << "Lightmap readback buffer failed: " << SDL_GetError() << std::endl;
    SDL_ClearError();
    return;
  }

  SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(m_cmd);
  SDL_GPUTextureRegion src{};
  src.texture = m_active_target;
  src.w = m_active_w;
  src.h = m_active_h;
  src.d = 1;
  SDL_GPUTextureTransferInfo dst{};
  dst.transfer_buffer = buffer;
  dst.pixels_per_row = m_active_w;
  dst.rows_per_layer = m_active_h;
  SDL_DownloadFromGPUTexture(copy, &src, &dst);
  SDL_EndGPUCopyPass(copy);

  m_readback_recorded.buffer = buffer;
  m_readback_recorded.w = m_active_w;
  m_readback_recorded.h = m_active_h;
  m_readback_recorded.format = swapchain_format();
  m_readback_recorded.requests = std::move(m_pixel_requests);
  m_pixel_requests.clear();
}

void
GPUVideoSystem::resolve_readback(LightmapReadback& rb)
{
  if (!rb.buffer)
    return;
  if (const Uint8* mapped = static_cast<const Uint8*>(
        SDL_MapGPUTransferBuffer(m_device.get(), rb.buffer, false)))
  {
    const bool bgra = rb.format == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM ||
                      rb.format == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM_SRGB;
    const bool rgb10 = rb.format == SDL_GPU_TEXTUREFORMAT_R10G10B10A2_UNORM;
    for (const PixelRequest& req : rb.requests)
    {
      const Uint8* px = mapped + (static_cast<size_t>(req.y) * rb.w + req.x) * 4;
      if (rgb10)
      {
        Uint32 v;
        memcpy(&v, px, 4);
        *req.out = Color(static_cast<float>(v & 0x3FF) / 1023.0f,
                         static_cast<float>((v >> 10) & 0x3FF) / 1023.0f,
                         static_cast<float>((v >> 20) & 0x3FF) / 1023.0f);
      }
      else
      {
        *req.out = Color(static_cast<float>(px[bgra ? 2 : 0]) / 255.0f,
                         static_cast<float>(px[1]) / 255.0f,
                         static_cast<float>(px[bgra ? 0 : 2]) / 255.0f);
      }
    }
    SDL_UnmapGPUTransferBuffer(m_device.get(), rb.buffer);
  }
  else
  {
    // The requesters keep their previous color (MagicBlocks keep their last
    // state), the same as when no readback was recorded.
    static bool s_reported = false;
    if (!s_reported)
    {
      s_reported = true;
      log_warning << "Lightmap readback could not be mapped (" << SDL_GetError()
                  << "); MagicBlocks keep their last state" << std::endl;
    }
    SDL_ClearError();
  }
  release_readback(rb);
}

void
GPUVideoSystem::release_readback(LightmapReadback& rb)
{
  if (rb.buffer)
    SDL_ReleaseGPUTransferBuffer(m_device.get(), rb.buffer);
  rb = LightmapReadback();
}

SDL_GPUTexture*
GPUVideoSystem::ensure_backbuffer_copy(SDL_GPURenderPass*& pass)
{
  if (m_backbuffer_copied && m_backbuffer_copy)
    return m_backbuffer_copy;

  const SDL_GPUTextureFormat fmt = swapchain_format();
  if (!m_backbuffer_copy || m_backbuffer_w != m_active_w ||
      m_backbuffer_h != m_active_h || m_backbuffer_format != fmt)
  {
    if (m_backbuffer_copy)
      SDL_ReleaseGPUTexture(m_device.get(), m_backbuffer_copy);
    SDL_GPUTextureCreateInfo info{};
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = fmt;
    info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
    info.width = m_active_w;
    info.height = m_active_h;
    info.layer_count_or_depth = 1;
    info.num_levels = 1;
    info.sample_count = SDL_GPU_SAMPLECOUNT_1;
    m_backbuffer_copy = SDL_CreateGPUTexture(m_device.get(), &info);
    m_backbuffer_w = m_active_w;
    m_backbuffer_h = m_active_h;
    m_backbuffer_format = fmt;
    if (!m_backbuffer_copy)
    {
      log_warning << "Couldn't create backbuffer copy: " << SDL_GetError() << std::endl;
      SDL_ClearError();
      return nullptr;
    }
  }

  // Copy passes cannot run inside a render pass: close it, copy, reopen.
  // This is the one legitimate pass break per frame (editor/menu blur).
  SDL_EndGPURenderPass(pass);
  ++m_stats.copy_passes;
  SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(m_cmd);
  SDL_GPUTextureLocation src{};
  src.texture = m_active_target;
  SDL_GPUTextureLocation dst{};
  dst.texture = m_backbuffer_copy;
  SDL_CopyGPUTextureToTexture(copy, &src, &dst, m_active_w, m_active_h, 1, false);
  SDL_EndGPUCopyPass(copy);

  pass = begin_replay_pass(false);
  m_backbuffer_copied = true;
  return m_backbuffer_copy;
}

void
GPUVideoSystem::flip()
{
  flush_uploads(false); // ahead of the frame: queue order makes the textures ready
  end_screen_pass();
  m_screen_pass_begun = false;
  if (!m_cmd)
    return;

  if (m_swapchain)
  {
    if (m_split_frame)
    {
      // Normally the compositor already ran the world chain from
      // begin_ui_phase(); a frame that never reached the UI phase does it here.
      if (!m_ui_phase && m_scene_target && ui_target())
        run_world_chain();
      if (m_final_pass && m_compose_target)
        run_post_pass(false, m_compose_target, m_swap_w, m_swap_h,
                      m_present_target, m_swap_w, m_swap_h, 0.0f, false, true);
    }
    else if (fsr_post_active())
    {
      run_output_transform_only();
    }
  }
  m_split_frame = false;
  m_final_pass = false;
  m_scene_active = false;
  m_ui_phase = false;
  if (m_swapchain)
  {
    SDL_GPUBlitInfo blit{};
    blit.source.texture = m_present_target;
    blit.source.w = m_swap_w;
    blit.source.h = m_swap_h;
    blit.destination.texture = m_swapchain;
    blit.destination.w = m_swap_w;
    blit.destination.h = m_swap_h;
    blit.load_op = SDL_GPU_LOADOP_DONT_CARE;
    blit.filter = SDL_GPU_FILTER_NEAREST;
    SDL_BlitGPUTexture(m_cmd, &blit);
  }
#ifdef __EMSCRIPTEN__
  if (!m_swapchain)
  {
    // XDL_wgpu has two unfinished command buffers (or the canvas is hidden),
    // so there is no texture to draw into. Drop this frame instead of
    // blocking: the next animation frame tries again.
    SDL_CancelGPUCommandBuffer(m_cmd);
    m_cmd = nullptr;
    // The readback copy was recorded into the canceled buffer, so it never
    // runs: free its transfer buffer (MagicBlocks keep their last state).
    release_readback(m_readback_recorded);
    ++m_stats.frames_skipped;
    m_stats_sum.frames_skipped += m_stats.frames_skipped;
    m_stats = Stats();
    m_arena.clear();
    m_draws.clear();
    m_uploaded_bytes = 0;
    poll_inflight(false);
    return;
  }
#endif
  const Uint64 presubmit_ns = SDL_GetTicksNS();
  SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(m_cmd);
  m_cmd = nullptr;
  const Uint64 submitted_ns = SDL_GetTicksNS();
  m_stats.cpu_ns = presubmit_ns - m_frame_start_ns;
  m_stats.submit_ns = submitted_ns - presubmit_ns;
  if (m_stats_interval > 0)
  {
    m_stats_sum.render_passes += m_stats.render_passes;
    m_stats_sum.copy_passes += m_stats.copy_passes;
    m_stats_sum.draw_calls += m_stats.draw_calls;
    m_stats_sum.draws_recorded += m_stats.draws_recorded;
    m_stats_sum.vertex_bytes += m_stats.vertex_bytes;
    m_stats_sum.cpu_ns += m_stats.cpu_ns;
    m_stats_sum.submit_ns += m_stats.submit_ns;
    m_stats_sum.uniform_pushes += m_stats.uniform_pushes;
    m_stats_max_pushes = std::max(m_stats_max_pushes, m_stats.uniform_pushes);
    if (++m_stats_frames >= m_stats_interval)
    {
      const double n = m_stats_frames;
      const Uint64 now = SDL_GetTicksNS();
      const double ms = m_stats_last_ns ? static_cast<double>(now - m_stats_last_ns) / 1e6 / n : 0.0;
      m_stats_last_ns = now;
      log_info << "GPUSTATS frames=" << m_stats_frames
               << " render_passes=" << m_stats_sum.render_passes / n
               << " copy_passes=" << m_stats_sum.copy_passes / n
               << " draw_calls=" << m_stats_sum.draw_calls / n
               << " draws_recorded=" << m_stats_sum.draws_recorded / n
               << " vertex_kb=" << m_stats_sum.vertex_bytes / 1024.0 / n
               << " uniform_pushes=" << m_stats_sum.uniform_pushes / n
               << " max_uniform_pushes=" << m_stats_max_pushes
               << " skipped=" << m_stats_sum.frames_skipped
               << " textures=" << m_uploaded_textures
               << " texture_mb=" << m_uploaded_total_bytes / (1024.0 * 1024.0)
               << " cpu_ms=" << static_cast<double>(m_stats_sum.cpu_ns) / 1e6 / n
               << " submit_ms=" << static_cast<double>(m_stats_sum.submit_ns) / 1e6 / n
               << " wait_ms=" << static_cast<double>(m_stats_sum.wait_ns) / 1e6 / n
               << " frame_ms=" << ms << " (per-frame averages)" << std::endl;
      m_stats_sum = Stats();
      m_stats_max_pushes = 0;
      m_stats_frames = 0;
    }
  }
  m_stats = Stats();
  m_arena.clear();
  m_uploaded_bytes = 0;
#ifdef __EMSCRIPTEN__
  // Never block here: queue this frame, then retire whatever the GPU has
  // finished. XDL_wgpu's own two-submission cap keeps the queue short; the
  // limit below only guards memory if that ever changes.
  m_swapchain = nullptr;
  m_inflight_frames.push_back({fence, std::move(m_readback_recorded)});
  m_readback_recorded = LightmapReadback();
  poll_inflight(false);
  constexpr size_t MAX_INFLIGHT_FRAMES = 4;
  while (m_inflight_frames.size() > MAX_INFLIGHT_FRAMES)
  {
    const Uint64 wait_start_ns = SDL_GetTicksNS();
    poll_inflight(true);
    m_stats_sum.wait_ns += SDL_GetTicksNS() - wait_start_ns;
  }
#else
  if (m_inflight)
  {
    SDL_WaitForGPUFences(m_device.get(), true, &m_inflight, 1);
    SDL_ReleaseGPUFence(m_device.get(), m_inflight);
    m_inflight = nullptr;
  }
  m_stats_sum.wait_ns += SDL_GetTicksNS() - submitted_ns;
  // The previous frame is complete: hand its lightmap texels to the
  // requesters; this frame's readback resolves on the next flip().
  resolve_readback(m_readback_inflight);
  m_readback_inflight = std::move(m_readback_recorded);
  m_readback_recorded = LightmapReadback();
  // Ownership of the swapchain image ends at submission/presentation.
  // Screenshots read m_present_target, which is owned by this video system.
  m_swapchain = nullptr;
  m_inflight = fence;
#endif
}

#ifdef __EMSCRIPTEN__
void
GPUVideoSystem::poll_inflight(bool block_until_one_retired)
{
  // Oldest first: fences signal in submission order, so stop at the first
  // frame the GPU has not finished.
  while (!m_inflight_frames.empty())
  {
    InflightFrame& frame = m_inflight_frames.front();
    if (frame.fence && !SDL_QueryGPUFence(m_device.get(), frame.fence))
    {
      if (!block_until_one_retired)
        break;
      if (!wait_for_fence(m_device.get(), frame.fence, 10000))
      {
        // Device stalled or lost (the page reloads into WebGL 2 in that
        // case). Drop the frame's bookkeeping instead of waiting forever.
        log_warning << "GPU frame did not finish within 10 s; dropping its fence" << std::endl;
        release_readback(frame.readback);
      }
    }
    if (frame.fence)
      SDL_ReleaseGPUFence(m_device.get(), frame.fence);
    // The frame is complete, so mapping its readback buffer only waits for
    // the browser to deliver the map callback.
    resolve_readback(frame.readback);
    m_inflight_frames.pop_front();
    if (block_until_one_retired)
      return;
  }
}
#endif

GPUPipeline&
GPUVideoSystem::pipelines()
{
  return *m_pipelines;
}

GPUTexture*
GPUVideoSystem::white_texture() const
{
  return static_cast<GPUTexture*>(m_white_texture.get());
}

GPUTexture*
GPUVideoSystem::clear_texture() const
{
  return static_cast<GPUTexture*>(m_clear_texture.get());
}

SDL_GPUSampler*
GPUVideoSystem::get_shared_sampler(bool linear, unsigned int wrap_s, unsigned int wrap_t)
{
  const auto key = std::make_tuple(linear, wrap_s, wrap_t);
  auto it = m_shared_samplers.find(key);
  if (it != m_shared_samplers.end())
    return it->second;

  auto wrap = [](unsigned int w) {
    if (w == GL_REPEAT)
      return SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
    if (w == GL_MIRRORED_REPEAT)
      return SDL_GPU_SAMPLERADDRESSMODE_MIRRORED_REPEAT;
    return SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
  };

  SDL_GPUSamplerCreateInfo info{};
  info.min_filter = linear ? SDL_GPU_FILTER_LINEAR : SDL_GPU_FILTER_NEAREST;
  info.mag_filter = linear ? SDL_GPU_FILTER_LINEAR : SDL_GPU_FILTER_NEAREST;
  info.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_LINEAR;
  info.address_mode_u = wrap(wrap_s);
  info.address_mode_v = wrap(wrap_t);
  info.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
  info.max_anisotropy = 1.0f;
#ifdef __EMSCRIPTEN__
  // XDL_wgpu builds a comparison sampler from compare_op alone and ignores
  // enable_compare; WGSL "sampler" bindings reject such a sampler.
  info.compare_op = SDL_GPU_COMPAREOP_INVALID;
#else
  info.compare_op = SDL_GPU_COMPAREOP_ALWAYS;
#endif
  info.min_lod = 0.0f;
  info.max_lod = 1000.0f;
  info.enable_anisotropy = false;
  info.enable_compare = false;
  SDL_GPUSampler* sampler = SDL_CreateGPUSampler(m_device.get(), &info);
  if (!sampler)
  {
    log_warning << "SDL_CreateGPUSampler failed: " << SDL_GetError() << std::endl;
    SDL_ClearError();
    return nullptr;
  }
  m_shared_samplers[key] = sampler;
  return sampler;
}

void
GPUVideoSystem::on_resize(int w, int h)
{
  // Swapchain images track the window automatically; just refresh viewport.
#ifdef __EMSCRIPTEN__
  // The browser canvas is the window: its size is the viewport source of
  // truth (the WebGL 2 path does the same), not the saved desktop window size.
  SDLBaseVideoSystem::on_resize(w, h);
#else
  apply_config();
#endif
}

void
GPUVideoSystem::set_vsync(int mode)
{
  m_vsync_mode = mode;
  apply_swapchain();
}

SDL_GPUPresentMode
GPUVideoSystem::current_present_mode() const
{
  return (m_vsync_mode == 0) ?
    SDL_GPU_PRESENTMODE_IMMEDIATE : SDL_GPU_PRESENTMODE_VSYNC;
}

void
GPUVideoSystem::apply_swapchain()
{
  if (!m_device || !m_sdl_window)
    return;
  const SDL_GPUSwapchainComposition composition = m_hdr_active ?
    SDL_GPU_SWAPCHAINCOMPOSITION_HDR10_ST2084 : SDL_GPU_SWAPCHAINCOMPOSITION_SDR;
  if (!SDL_SetGPUSwapchainParameters(m_device.get(), m_sdl_window.get(),
                                     composition, current_present_mode()))
  {
    log_warning << "SDL_SetGPUSwapchainParameters failed: " << SDL_GetError() << std::endl;
    SDL_ClearError();
  }
}

bool
GPUVideoSystem::is_hdr_supported() const
{
#ifdef __EMSCRIPTEN__
  // The browser canvas is SDR: WebGPU would need the "rgba16float" canvas
  // format with extended tone mapping, which XDL_wgpu does not expose, and
  // SDL has no HDR10 composition on the web. Report no HDR so the toggle is
  // never offered and a saved use_hdr is forced back off by apply_config().
  return false;
#endif
  if (!m_sdl_window)
    return false;
  const SDL_DisplayID display = SDL_GetDisplayForWindow(m_sdl_window.get());
  if (display == 0)
    return false;
  const SDL_PropertiesID props = SDL_GetDisplayProperties(display);
  if (props == 0)
    return false;
  return SDL_GetBooleanProperty(props, SDL_PROP_DISPLAY_HDR_ENABLED_BOOLEAN, false);
}

bool
GPUVideoSystem::set_hdr(bool on)
{
  if (on && !is_hdr_supported())
  {
    log_info << "HDR requested but the display reports no HDR support; staying SDR" << std::endl;
    return false;
  }
  if (on == m_hdr_active)
    return m_hdr_active;
  // At most one frame is ever in flight (fenced in flip()), so it is
  // safe to swap composition plus pipelines/targets synchronously here.
  const bool was_active = m_hdr_active;
  m_hdr_active = on;
  apply_swapchain();
  const SDL_GPUTextureFormat fmt =
    SDL_GetGPUSwapchainTextureFormat(m_device.get(), m_sdl_window.get());
  const bool hdr_format =
    (fmt == SDL_GPU_TEXTUREFORMAT_R10G10B10A2_UNORM);
  if (on && !hdr_format)
  {
    log_warning << "HDR composition accepted but swapchain format stayed SDR; reverting" << std::endl;
    m_hdr_active = was_active;
    apply_swapchain();
    return m_hdr_active;
  }
  // Pipelines bake the swapchain (target) format: rebuild them, and drop
  // the post targets so they are recreated in the new format on demand.
  m_pipelines.reset(new GPUPipeline(m_device.get(), fmt));
  if (m_scene_target)
  {
    SDL_ReleaseGPUTexture(m_device.get(), m_scene_target);
    m_scene_target = nullptr;
  }
  if (m_fsr_intermediate)
  {
    SDL_ReleaseGPUTexture(m_device.get(), m_fsr_intermediate);
    m_fsr_intermediate = nullptr;
  }
  log_info << "HDR output " << (m_hdr_active ? "enabled (HDR10 ST2084)" : "disabled (SDR)") << std::endl;
  return m_hdr_active;
}

SDLSurfacePtr
GPUVideoSystem::download_present_target()
{
  if (!m_present_target || m_present_w == 0 || m_present_h == 0)
    return {};

  const Uint32 w = m_present_w;
  const Uint32 h = m_present_h;

  SDL_GPUTransferBufferCreateInfo dl_info{};
  dl_info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
  dl_info.size = w * h * 4;
  SDL_GPUTransferBuffer* download = SDL_CreateGPUTransferBuffer(m_device.get(), &dl_info);
  if (!download)
  {
    log_warning << "Screenshot buffer failed: " << SDL_GetError() << std::endl;
    SDL_ClearError();
    return {};
  }

  SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(m_device.get());
  if (!cmd)
  {
    SDL_ReleaseGPUTransferBuffer(m_device.get(), download);
    return {};
  }

  SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);
  SDL_GPUTextureRegion src{};
  src.texture = m_present_target;
  src.w = w;
  src.h = h;
  src.d = 1;
  SDL_GPUTextureTransferInfo dst{};
  dst.transfer_buffer = download;
  dst.pixels_per_row = w;
  dst.rows_per_layer = h;
  SDL_DownloadFromGPUTexture(copy, &src, &dst);
  SDL_EndGPUCopyPass(copy);

  SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
  if (!fence)
  {
    log_warning << "Screenshot readback could not be submitted: " << SDL_GetError() << std::endl;
    SDL_ClearError();
    SDL_ReleaseGPUTransferBuffer(m_device.get(), download);
    return {};
  }
  const bool finished = wait_for_fence(m_device.get(), fence, 10000);
  SDL_ReleaseGPUFence(m_device.get(), fence);
  if (!finished)
  {
    log_warning << "Screenshot readback did not finish within 10 s; no screenshot" << std::endl;
    SDL_ReleaseGPUTransferBuffer(m_device.get(), download);
    return {};
  }

  SDLSurfacePtr result;
  if (void* mapped = SDL_MapGPUTransferBuffer(m_device.get(), download, false))
  {
    const SDL_GPUTextureFormat swap_fmt = m_present_format;
    // HDR10 swapchain is R10G10B10A2: R bits 0-9, G 10-19, B 20-29.
    const bool hdr = (swap_fmt == SDL_GPU_TEXTUREFORMAT_R10G10B10A2_UNORM);
    SDLSurfacePtr surface = SDLSurface::create_rgba(static_cast<int>(w), static_cast<int>(h));
    if (!hdr)
    {
      // Match the actual target byte order (SDL may choose RGBA or BGRA).
      const bool bgra = swap_fmt == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM ||
                        swap_fmt == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM_SRGB;
      const Uint8* src_bytes = static_cast<const Uint8*>(mapped);
      Uint8* dst_bytes = static_cast<Uint8*>(surface->pixels);
      for (Uint32 i = 0; i < w * h; ++i)
      {
        dst_bytes[0] = src_bytes[bgra ? 2 : 0];
        dst_bytes[1] = src_bytes[1];
        dst_bytes[2] = src_bytes[bgra ? 0 : 2];
        dst_bytes[3] = src_bytes[3];
        src_bytes += 4;
        dst_bytes += 4;
      }
    }
    else
    {
      // HDR10 swapchain: 10-bit PQ in a BT.2020 container. Convert back
      // to sRGB so screenshots look correct on SDR viewers.
      const float headroom = g_config ? g_config->hdr_headroom : 2.0f;
      const Uint32* src_px = static_cast<const Uint32*>(mapped);
      Uint8* dst_bytes = static_cast<Uint8*>(surface->pixels);
      for (Uint32 i = 0; i < w * h; ++i)
      {
        const Uint32 px = src_px[i];
        float pr = static_cast<float>(px & 0x3FF) / 1023.0f;
        float pg = static_cast<float>((px >> 10) & 0x3FF) / 1023.0f;
        float pb = static_cast<float>((px >> 20) & 0x3FF) / 1023.0f;
        // Inverse sRGB->BT.2020 (BT.2087). Rows (white-preserving):
        // [1.6605 -0.5879 -0.0728 / -0.1246 1.1329 -0.0083 /
        //  -0.0182 -0.1006 1.1187].
        const float lr =  1.6605f * pr - 0.5879f * pg - 0.0728f * pb;
        const float lg = -0.1246f * pr + 1.1329f * pg - 0.0083f * pb;
        const float lb = -0.0182f * pr - 0.1006f * pg + 1.1187f * pb;
        // PQ EOTF to linear nits, then back to SDR-white-relative linear.
        auto pq_eotf = [](float n) -> float {
          const float m1 = 0.1593017578125f, m2 = 78.84375f;
          const float c1 = 0.8359375f, c2 = 18.8515625f, c3 = 18.6875f;
          float y = std::pow(n, 1.0f / m2);
          float num = std::max(y - c1, 0.0f);
          float den = c2 - c3 * y;
          float l = (den <= 0.0f) ? 1.0f : num / den;
          return std::pow(std::max(l, 0.0f), 1.0f / m1) * 10000.0f;
        };
        auto to_srgb = [](float l) -> float {
          l = std::max(l, 0.0f);
          return (l <= 0.0031308f) ? l * 12.92f
                                   : 1.055f * std::pow(l, 1.0f / 2.4f) - 0.055f;
        };
        const float inv = 1.0f / (100.0f * headroom);
        dst_bytes[0] = static_cast<Uint8>(std::min(255.0f, to_srgb(pq_eotf(lr) * inv) * 255.0f));
        dst_bytes[1] = static_cast<Uint8>(std::min(255.0f, to_srgb(pq_eotf(lg) * inv) * 255.0f));
        dst_bytes[2] = static_cast<Uint8>(std::min(255.0f, to_srgb(pq_eotf(lb) * inv) * 255.0f));
        dst_bytes[3] = 255;
        dst_bytes += 4;
      }
    }
    SDL_UnmapGPUTransferBuffer(m_device.get(), download);
    result = std::move(surface);
  }
  SDL_ReleaseGPUTransferBuffer(m_device.get(), download);
  return result;
}

SDLSurfacePtr
GPUVideoSystem::make_screenshot()
{
  return download_present_target();
}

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

#pragma once

#include <SDL3/SDL.h>

#include <map>
#include <memory>
#include <tuple>
#include <vector>

#include "video/color.hpp"
#include "video/sdlbase_video_system.hpp"
#include "video/sdl_surface_ptr.hpp"
#include "video/texture_ptr.hpp"
#include "video/viewport.hpp"

class GPUPipeline;
class GPURenderer;
class GPUTexture;
class TextureManager;

/** SDL_GPU backend (Vulkan on Linux/Android, Metal on macOS, Direct3D 12
    on Windows).

    Owns the SDL_GPUDevice, the per-frame command buffer, the scene/post
    targets and presents the swapchain. Per frame: optional lightmap pass,
    screen pass (lightmap composited with Blend::MOD), FSR/HDR post passes,
    blit to the swapchain. There is no separate backbuffer renderer: the
    backdrop for blurred fills is a copy of the scene target taken on
    demand (ensure_backbuffer_copy()). */
class GPUVideoSystem final : public SDLBaseVideoSystem
{
public:
  GPUVideoSystem();
  ~GPUVideoSystem() override;

  virtual std::string get_name() const override;

  virtual Renderer* get_back_renderer() const override { return nullptr; }
  virtual Renderer& get_renderer() const override;
  virtual Renderer& get_lightmap() const override;

  virtual TexturePtr new_texture(const SDL_Surface& image, const Sampler& sampler = Sampler()) override;

  virtual const Viewport& get_viewport() const override { return m_viewport; }
  virtual void apply_config() override;
  virtual void flip() override;
  virtual void on_resize(int w, int h) override;

  virtual void set_vsync(int mode) override;
  virtual int get_vsync() const override { return m_vsync_mode; }

  virtual bool is_hdr_supported() const override;
  virtual bool is_hdr_active() const override { return m_hdr_active; }
  virtual bool set_hdr(bool on) override;

  virtual SDLSurfacePtr make_screenshot() override;

  SDL_GPUDevice* get_gpu_device() const { return m_device.get(); }
  Color& clear_color() { return m_clear_color; }

  /** Shared sampler cache (Vulkan caps sampler allocations). */
  SDL_GPUSampler* get_shared_sampler(bool linear, unsigned int wrap_s, unsigned int wrap_t);

  // Frame state. One command buffer per frame: begin_frame() acquires it
  // and the swapchain; the lightmap pass (optional) runs first, then the
  // screen pass (scene target), then the post chain and blit in flip().
  /** Acquire the command buffer and swapchain once per frame and make
      sure the scene/present targets exist. False when there is nothing
      to draw into (minimized window, acquire failure). */
  bool begin_frame();
  void begin_screen_pass();
  /** Begin a pass that renders into the lightmap texture (cleared to
      opaque black). Must run before the screen pass of the same frame. */
  bool begin_lightmap_pass(GPUTexture& target);
  /** Ends whichever pass is open (screen or lightmap). */
  void end_screen_pass();
  /** Report a draw that could not be recorded because no pass is open.
      Logs once; silent while the window is minimized. */
  void report_dropped_draw();
  SDL_GPUTextureFormat swapchain_format() const;
  void ensure_post_targets();
  void run_post_chain();
  void run_post_pass(bool easu,
                     SDL_GPUTexture* src, Uint32 src_w, Uint32 src_h,
                     SDL_GPUTexture* dst, Uint32 dst_w, Uint32 dst_h,
                     float stops = 0.0f);
  SDL_GPURenderPass* get_pass() const { return m_pass; }
  SDL_GPUCommandBuffer* get_cmd() const { return m_cmd; }
  GPUPipeline& pipelines();
  SDL_GPUBuffer* vertex_buffer() const { return m_vertex_buf; }

  /** FSR 1.0: render scale from config (1.0 when off/sharpen-only). */
  float fsr_render_scale() const;
  /** True when any post pass runs (upscale and/or sharpen). */
  bool fsr_post_active() const;
  /** True when EASU upscaling runs (render scale < 1). */
  bool fsr_upscale_active() const;

  /** Size the scene is rendered at (scaled when upscaling, else swapchain). */
  Uint32 render_target_width() const
  {
    if (m_lightmap_pass) return m_active_w;
    return (fsr_post_active() && m_scene_w > 0) ? m_scene_w : m_swap_w;
  }
  Uint32 render_target_height() const
  {
    if (m_lightmap_pass) return m_active_h;
    return (fsr_post_active() && m_scene_h > 0) ? m_scene_h : m_swap_h;
  }
  /** Viewport rect mapped into render-target pixels (the whole
      texture while the lightmap pass is open). */
  Rect render_viewport_rect() const;

  /** Download the owned presentation target as an RGBA surface.
      Returns null when no frame is available. Powers make_screenshot(). */
  SDLSurfacePtr download_present_target();
  GPUTexture* white_texture() const;
  GPUTexture* clear_texture() const;
  Uint32 swapchain_width() const { return m_swap_w; }
  Uint32 swapchain_height() const { return m_swap_h; }

  /** Copy what the screen pass has drawn so far into a sampleable
      texture (once per frame) and return it, for blurred fills. Ends and
      re-begins the render pass. Null outside the screen pass. */
  SDL_GPUTexture* ensure_backbuffer_copy();

  /** Queue a read of one lightmap texel (physical pixel x, y in the
      lightmap texture, origin top-left). Only valid while the lightmap
      pass is open. The color is written one or two frames later, once
      the GPU has finished the frame (no stall). */
  void request_lightmap_pixel(int x, int y, const std::shared_ptr<Color>& out);
  bool lightmap_pass_open() const { return m_lightmap_pass && m_pass; }
  Uint32 active_target_width() const { return m_active_w; }
  Uint32 active_target_height() const { return m_active_h; }

  /** Upload CPU vertex data to the shared vertex buffer; returns offset.
      Ends/re-begins the render pass around a copy pass as needed. */
  Uint32 upload_vertices(const float* data, size_t float_count);

private:
  struct DeviceDeleter { void operator()(SDL_GPUDevice* d) const; };

  static constexpr size_t STAGING_SIZE = 4 * 1024 * 1024;

  std::unique_ptr<SDL_GPUDevice, DeviceDeleter> m_device;
  Viewport m_viewport;
  std::unique_ptr<TextureManager> m_texture_manager;
  std::unique_ptr<GPURenderer> m_renderer;
  std::unique_ptr<GPURenderer> m_lightmap;
  Color m_clear_color;
  int m_vsync_mode;

  SDL_GPUCommandBuffer* m_cmd;
  SDL_GPURenderPass* m_pass;
  SDL_GPUTexture* m_swapchain;
  Uint32 m_swap_w;
  Uint32 m_swap_h;
  // Render the final frame into an owned, downloadable texture, then blit
  // to the swapchain. A swapchain is neither readable nor owned after flip.
  SDL_GPUTexture* m_present_target;
  Uint32 m_present_w;
  Uint32 m_present_h;
  SDL_GPUTextureFormat m_present_format;
  void ensure_present_target();
  bool m_pass_cleared;
  bool m_screen_pass_begun;
  bool m_lightmap_pass;
  bool m_dropped_draw_reported;
  // At most one frame in flight: waited at the start of flip(). This
  // makes target recreation (resize/mode change) and the upload ring
  // safe without per-resource tracking.
  SDL_GPUFence* m_inflight;
  // Target the current pass renders into (scene target when FSR upscales,
  // else the presentation target). Uploads re-begin the pass on this target.
  SDL_GPUTexture* m_active_target;
  Uint32 m_active_w;
  Uint32 m_active_h;

  // Backdrop copy for blurred fills (screen pass only, once per frame).
  SDL_GPUTexture* m_backbuffer_copy;
  Uint32 m_backbuffer_w;
  Uint32 m_backbuffer_h;
  SDL_GPUTextureFormat m_backbuffer_format;
  bool m_backbuffer_copied;

  // Lightmap texel readbacks (MagicBlock). Requests collected during the
  // lightmap pass are downloaded (whole, small, lightmap) in one copy
  // pass and resolved after the frame's fence signalled.
  struct PixelRequest { int x, y; std::shared_ptr<Color> out; };
  struct LightmapReadback
  {
    SDL_GPUTransferBuffer* buffer = nullptr;
    Uint32 w = 0, h = 0;
    SDL_GPUTextureFormat format = SDL_GPU_TEXTUREFORMAT_INVALID;
    std::vector<PixelRequest> requests;
  };
  std::vector<PixelRequest> m_pixel_requests;
  LightmapReadback m_readback_recorded;  // recorded in the current frame
  LightmapReadback m_readback_inflight;  // submitted, resolved after its fence
  void record_lightmap_readback();
  void resolve_readback(LightmapReadback& rb);
  void release_readback(LightmapReadback& rb);

  SDL_GPUTransferBuffer* m_staging;
  SDL_GPUBuffer* m_vertex_buf;
  size_t m_vertex_cursor;

  std::unique_ptr<GPUPipeline> m_pipelines;
  TexturePtr m_white_texture;
  TexturePtr m_clear_texture;
  std::map<std::tuple<bool, unsigned int, unsigned int>, SDL_GPUSampler*> m_shared_samplers;

  // FSR 1.0 targets: scene (render scale) + intermediate (display size).
  SDL_GPUTexture* m_scene_target;
  SDL_GPUTexture* m_fsr_intermediate;
  Uint32 m_scene_w;
  Uint32 m_scene_h;
  // Swapchain format the post targets were built for; a composition
  // change (SDR/HDR toggle) rebuilds them alongside the pipelines.
  SDL_GPUTextureFormat m_post_format;
  bool m_hdr_active;
  /** Re-apply vsync + HDR composition to the swapchain. */
  void apply_swapchain();
  SDL_GPUPresentMode current_present_mode() const;
private:
  GPUVideoSystem(const GPUVideoSystem&) = delete;
  GPUVideoSystem& operator=(const GPUVideoSystem&) = delete;
};

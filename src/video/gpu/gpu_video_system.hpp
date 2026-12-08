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

#include <deque>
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
    targets and presents the swapchain. Painters do not draw directly:
    they record GPUDrawCmds and append vertices to a per-frame arena. When
    a pass ends (end_screen_pass()) the new arena range is uploaded in one
    copy pass, then the render pass opens once and replays the draws,
    merging neighbours with identical state. Per frame: optional lightmap pass,
    screen pass (lightmap composited with Blend::MOD), FSR/HDR post passes,
    blit to the swapchain. With FSR on, the screen pass is split in two: the
    world phase renders at the reduced scale and is upscaled (EASU, RCAS),
    then the UI phase renders at native resolution on top of it, and the
    colorblind/HDR output transform (if any) runs last over both. There is no separate backbuffer renderer: the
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
  virtual bool ui_split_active() const override;
  virtual void begin_ui_phase() override;
  virtual void on_resize(int w, int h) override;

  virtual void set_vsync(int mode) override;
  virtual int get_vsync() const override { return m_vsync_mode; }

  virtual bool is_hdr_supported() const override;
  virtual bool is_hdr_active() const override { return m_hdr_active; }
  virtual bool set_hdr(bool on) override;

  virtual SDLSurfacePtr make_screenshot() override;

  SDL_GPUDevice* get_gpu_device() const { return m_device.get(); }

  /** Builds every pipeline up front. Used by the browser build so that
      shader or pipeline errors show up at startup (where the WebGL 2
      fallback is still possible) instead of at the first draw. */
  void create_all_pipelines();

  /** Texture uploads are recorded into one command buffer that is submitted
      in batches instead of once per texture (a submit plus fence wait per
      texture made startup take over a minute in the browser and several
      seconds natively).
      note_upload() submits and waits once enough bytes are pending, which
      also bounds the memory held by transfer buffers; flip() submits the
      rest ahead of the frame's own command buffer. */
  SDL_GPUCommandBuffer* upload_command_buffer();
  void note_upload(Uint32 bytes);
  void flush_uploads(bool wait);
  Color& clear_color() { return m_clear_color; }

  /** Shared sampler cache (Vulkan caps sampler allocations). */
  SDL_GPUSampler* get_shared_sampler(bool linear, unsigned int wrap_s, unsigned int wrap_t);

  /** One recorded draw: everything needed to replay it inside a pass.
      Vertices live in the frame arena (8 floats each: x y u v r g b a,
      already in NDC). */
  struct DrawCmd
  {
    SDL_GPUGraphicsPipeline* pipeline = nullptr;
    SDL_GPUTexture* diffuse = nullptr;
    SDL_GPUSampler* diffuse_sampler = nullptr;
    SDL_GPUTexture* displacement = nullptr;
    SDL_GPUSampler* displacement_sampler = nullptr;
    bool is_displacement = false;
    bool backdrop = false;  // sample the backbuffer copy (blurred fill)
    int blur = 0;
    float animate_x = 0.0f;
    float animate_y = 0.0f;
    SDL_Rect scissor{0, 0, 0, 0};
    Uint32 first_vertex = 0;
    Uint32 vertex_count = 0;

    bool same_state(const DrawCmd& o) const;
  };

  // Frame state. One command buffer per frame: begin_frame() acquires it
  // and the swapchain; the lightmap pass (optional) runs first, then the
  // screen pass (scene target), then the post chain and blit in flip().
  // begin_*_pass() only start recording; the SDL render pass is opened by
  // end_screen_pass().
  /** Acquire the command buffer and swapchain once per frame and make
      sure the scene/present targets exist. False when there is nothing
      to draw into (minimized window, acquire failure). */
  bool begin_frame();
  void begin_screen_pass();
  /** Begin a pass that renders into the lightmap texture (cleared to
      opaque black). Must run before the screen pass of the same frame. */
  bool begin_lightmap_pass(GPUTexture& target);
  /** Uploads the recorded vertices, runs the render pass (replaying the
      recorded draws) and ends it. Handles the screen and lightmap pass. */
  void end_screen_pass();
  /** Report a draw that could not be recorded because no pass is open.
      Logs once; silent while the window is minimized. */
  void report_dropped_draw();
  SDL_GPUTextureFormat swapchain_format() const;
  void ensure_post_targets();
  /** Split frame: EASU (when upscaling) and RCAS of the finished world into
      the native-resolution UI target. */
  void run_world_chain();
  /** Unsplit frame with only the colorblind transform: scene -> presentation
      target through the RCAS shader with sharpening skipped. */
  void run_output_transform_only();
  /** @a sharpen: RCAS sharpening (else the source passes through).
      @a output_transform: colorblind matrix and HDR encode (the last pass
      of a frame; never the world-only RCAS of a split frame). */
  void run_post_pass(bool easu,
                     SDL_GPUTexture* src, Uint32 src_w, Uint32 src_h,
                     SDL_GPUTexture* dst, Uint32 dst_w, Uint32 dst_h,
                     float stops = 0.0f, bool sharpen = true, bool output_transform = true);
  /** True between begin_screen_pass()/begin_lightmap_pass() and
      end_screen_pass(): draws can be recorded. */
  bool is_recording() const { return m_recording; }
  GPUPipeline& pipelines();

  /** Reserve room for vertex_count vertices in the frame arena; the
      caller fills 8 floats per vertex. The pointer is valid until the
      next alloc_vertices(). first_vertex receives the arena index. */
  float* alloc_vertices(Uint32 vertex_count, Uint32& first_vertex);
  /** Append a draw (merged into the previous one when state and vertex
      range allow it). */
  void record_draw(const DrawCmd& cmd);
  /** True when a blurred fill can sample a backbuffer copy (screen pass
      only). */
  bool can_use_backdrop() const;

  /** FSR 1.0: render scale from config (1.0 when off/sharpen-only). */
  float fsr_render_scale() const;
  /** True when any post pass runs (upscale and/or sharpen, or the
      colorblind transform alone). */
  bool fsr_post_active() const;
  /** True when EASU upscaling runs (render scale < 1). */
  bool fsr_upscale_active() const;

  /** Size of the target draws are recorded for right now: the lightmap, the
      reduced-resolution scene (world phase with FSR on, or the full-size
      scene target of an unsplit colorblind frame), else the swapchain size
      (FSR off, and the UI phase). */
  Uint32 render_target_width() const
  {
    if (m_lightmap_pass) return m_active_w;
    return (m_scene_active && !m_ui_phase && m_scene_w > 0) ? m_scene_w : m_swap_w;
  }
  Uint32 render_target_height() const
  {
    if (m_lightmap_pass) return m_active_h;
    return (m_scene_active && !m_ui_phase && m_scene_h > 0) ? m_scene_h : m_swap_h;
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


  /** Queue a read of one lightmap texel (physical pixel x, y in the
      lightmap texture, origin top-left). Only valid while the lightmap
      pass is open. The color is written one or two frames later, once
      the GPU has finished the frame (no stall). */
  void request_lightmap_pixel(int x, int y, const std::shared_ptr<Color>& out);
  bool lightmap_pass_open() const { return m_lightmap_pass && m_recording; }
  Uint32 active_target_width() const { return m_active_w; }
  Uint32 active_target_height() const { return m_active_h; }

  /** Debug counters, logged every N frames when SUPERTUX_GPU_STATS=N. */
  struct Stats
  {
    unsigned render_passes = 0;
    unsigned copy_passes = 0;
    unsigned draw_calls = 0;
    unsigned draws_recorded = 0;
    size_t vertex_bytes = 0;
    Uint64 cpu_ns = 0;     // begin_frame() to submit: recording + replay
    Uint64 submit_ns = 0;  // submit call (driver executes the work on lavapipe)
    Uint64 wait_ns = 0;  // blocked on the previous frame's fence (GPU time)
    unsigned uniform_pushes = 0;  // fragment uniform pushes (256 B each in the browser's ring)
    unsigned frames_skipped = 0;  // browser: frames dropped because 2 frames were still in flight
  };
  Stats& stats() { return m_stats; }

private:
  struct DeviceDeleter { void operator()(SDL_GPUDevice* d) const; };

  // Initial vertex arena capacity; the GPU buffer and the transfer buffer
  // grow (power of two) when a frame needs more.
  static constexpr size_t INITIAL_VERTEX_BYTES = 1024 * 1024;

  std::unique_ptr<SDL_GPUDevice, DeviceDeleter> m_device;
  Viewport m_viewport;
  std::unique_ptr<TextureManager> m_texture_manager;
  std::unique_ptr<GPURenderer> m_renderer;
  std::unique_ptr<GPURenderer> m_lightmap;
  Color m_clear_color;
  int m_vsync_mode;

  SDL_GPUCommandBuffer* m_cmd;
  bool m_recording;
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
  // Split frames with a final output transform (colorblind and/or HDR):
  // the world and UI are composed here at native size, then one pass
  // writes m_present_target. Allocated on first need.
  SDL_GPUTexture* m_compose_target;
  Uint32 m_compose_w;
  Uint32 m_compose_h;
  SDL_GPUTextureFormat m_compose_format;
  void ensure_compose_target();
  // Per-frame mode, decided in begin_frame() so a config change mid-frame
  // cannot mix two layouts. m_split_frame: world + UI phases. m_final_pass:
  // split frame whose last step is the output transform. m_scene_active:
  // screen draws go to the scene target (until the UI phase starts).
  bool m_split_frame;
  bool m_final_pass;
  bool m_scene_active;
  bool m_ui_phase;
  /** Where the UI phase draws (and RCAS of the world writes). */
  SDL_GPUTexture* ui_target() const
  {
    return m_final_pass ? m_compose_target : m_present_target;
  }
  bool m_screen_pass_begun;
  bool m_lightmap_pass;
  bool m_dropped_draw_reported;
  // At most one frame in flight: waited at the start of flip(). This
  // makes target recreation (resize/mode change) and the upload ring
  // safe without per-resource tracking.
  SDL_GPUFence* m_inflight;
  // Target the current pass renders into (scene target when FSR upscales,
  // else the presentation target) while recording and replaying.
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
#ifdef __EMSCRIPTEN__
  struct InflightFrame
  {
    SDL_GPUFence* fence = nullptr;
    LightmapReadback readback;
  };
  // Browser: the frame loop never blocks on a fence. Submitted frames are
  // kept here with the readback they recorded and are retired by polling
  // (poll_inflight()); XDL_wgpu itself refuses to hand out a swapchain
  // texture while two command buffers are unfinished, which is what caps
  // the frames in flight. Each blocking wait is an Asyncify unwind plus a
  // timer round trip, which cost more than the frame on a fast GPU.
  std::deque<InflightFrame> m_inflight_frames;
  void poll_inflight(bool block_until_one_retired);
#endif
  void record_lightmap_readback();
  void resolve_readback(LightmapReadback& rb);
  void release_readback(LightmapReadback& rb);

  Stats m_stats;
  Stats m_stats_sum;
  int m_stats_interval;
  int m_stats_frames;
  Uint64 m_stats_last_ns;
  unsigned m_stats_max_pushes = 0;
  Uint64 m_frame_start_ns = 0;
  // Per-frame vertex arena (CPU), reused across frames, plus the GPU
  // vertex buffer and transfer buffer it is uploaded through.
  std::vector<float> m_arena;
  size_t m_uploaded_bytes;
  std::vector<DrawCmd> m_draws;
  SDL_GPUTransferBuffer* m_staging;
  SDL_GPUBuffer* m_vertex_buf;
  size_t m_vertex_capacity;
  void ensure_vertex_capacity(size_t bytes);
  void upload_arena();
  void flush_pass();
  /** Copy what the pass has drawn so far into a sampleable texture
      (once per screen pass). Ends the render pass, copies and re-begins
      it with LOAD; returns null when the copy is impossible. */
  SDL_GPUTexture* ensure_backbuffer_copy(SDL_GPURenderPass*& pass);
  SDL_GPURenderPass* begin_replay_pass(bool clear);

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

  SDL_GPUCommandBuffer* m_upload_cmd; ///< pending texture uploads, submitted in batches
  Uint32 m_upload_bytes;
  Uint64 m_uploaded_total_bytes = 0; ///< all texture bytes uploaded so far (SUPERTUX_GPU_STATS)
  Uint32 m_uploaded_textures = 0;
  /** Re-apply vsync + HDR composition to the swapchain. */
  void apply_swapchain();
  SDL_GPUPresentMode current_present_mode() const;
private:
  GPUVideoSystem(const GPUVideoSystem&) = delete;
  GPUVideoSystem& operator=(const GPUVideoSystem&) = delete;
};

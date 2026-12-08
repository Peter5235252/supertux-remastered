//  SuperTux
//  Copyright (C) 2026 SuperTux-HD contributors
//
//  This program is free software: you can redistribute it and/or modify
//  it under the terms of the GNU General Public License as published by
//  the Free Software Foundation, either version 3 of the License, or
//  (at your option) any later version.

#pragma once

#include <SDL3/SDL.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include "video/blend.hpp"

#include "video/color.hpp"
#include "video/gl.hpp"
#include "video/painter.hpp"
#include "video/renderer.hpp"
#include "video/sdlbase_video_system.hpp"
#include "video/texture.hpp"
#include "video/viewport.hpp"

class TextureManager;

class WebGLTexture final : public Texture
{
public:
  WebGLTexture(const SDL_Surface& image, const Sampler& sampler);
  /** RGBA8 render target (linear filtering, clamped), cleared to black. With
      @a half_float an RGBA16F target (FSR's EASU output has negative lobes
      that an 8-bit target would clip); get_framebuffer() is 0 when the
      browser cannot render to it. */
  WebGLTexture(int width, int height, bool half_float = false);
  ~WebGLTexture() override;

  void reload(const SDL_Surface& image) override;

  int get_texture_width() const override { return m_width; }
  int get_texture_height() const override { return m_height; }
  int get_image_width() const override { return m_width; }
  int get_image_height() const override { return m_height; }

  GLuint get_handle() const { return m_handle; }
  /** Framebuffer rendering into this texture; 0 for plain textures. */
  GLuint get_framebuffer() const { return m_framebuffer; }

private:
  void upload(const SDL_Surface& image);

  GLuint m_handle;
  GLuint m_framebuffer;
  int m_width;
  int m_height;
};

class WebGLVideoSystem;

/** Which pass the video system is recording draws for. */
enum class WebGLPass { NONE, LIGHTMAP, SCREEN };

/** State shared by all primitives of one batched draw call. */
struct WebGLDrawState
{
  GLuint texture = 0;
  Blend blend = Blend::BLEND;
  bool lines = false;
  int blur_radius = 0; // 0: none
  bool clip_enabled = false;
  SDL_Rect clip_rect{0, 0, 0, 0}; // logical pixels
  float animate_x = 0.0f;
  float animate_y = 0.0f;

  bool operator==(const WebGLDrawState& o) const
  {
    return texture == o.texture && blend == o.blend && lines == o.lines &&
           blur_radius == o.blur_radius && clip_enabled == o.clip_enabled &&
           (!clip_enabled || (clip_rect.x == o.clip_rect.x &&
                              clip_rect.y == o.clip_rect.y &&
                              clip_rect.w == o.clip_rect.w &&
                              clip_rect.h == o.clip_rect.h)) &&
           animate_x == o.animate_x && animate_y == o.animate_y;
  }
};

class WebGLPainter final : public Painter
{
public:
  WebGLPainter(WebGLVideoSystem& video_system, bool is_screen);

  void draw_texture(const DrawingRequest& request) override;
  void draw_gradient(const DrawingRequest& request) override;
  void draw_filled_rect(const DrawingRequest& request) override;
  void draw_inverse_ellipse(const DrawingRequest& request) override;
  void draw_line(const DrawingRequest& request) override;
  void draw_triangle(const DrawingRequest& request) override;

  void clear(const Color& color) override;
  void get_pixel(const DrawingRequest& request) const override;
  void set_clip_rect(const Rect& rect) override;
  void clear_clip_rect() override;

private:
  /** Reserve @a vertex_count vertices (8 floats each: x, y, u, v, r, g, b, a)
      in the frame arena for a draw with the current clip; null when this
      painter's pass is not being recorded. */
  float* begin_vertices(Blend blend, bool lines, const WebGLTexture* texture,
                        const Vector& animate, int blur, size_t vertex_count);

  WebGLVideoSystem& m_video_system;
  bool m_is_screen;
  SDL_Rect m_clip_rect;
  bool m_clip_enabled;
};

class WebGLRenderer final : public Renderer
{
public:
  /** The lightmap is 1/LIGHTMAP_DIV of the logical screen size. */
  static constexpr int LIGHTMAP_DIV = 5;

  WebGLRenderer(WebGLVideoSystem& video_system, bool is_screen);

  void start_draw() override;
  void end_draw() override;
  Painter& get_painter() override;
  Rect get_rect() const override;
  Size get_logical_size() const override;
  TexturePtr get_texture() const override { return m_texture; }

private:
  void ensure_target();

  WebGLVideoSystem& m_video_system;
  bool m_is_screen;
  std::unique_ptr<WebGLPainter> m_painter;
  TexturePtr m_texture;
  Size m_texture_logical_size;
};

/** WebAssembly-only GLES 3.0 renderer, presented through browser WebGL 2.

    Draws are recorded into a per-pass vertex arena (merging consecutive
    draws with identical state) and replayed at the end of the pass with one
    buffer upload. Passes: lightmap (offscreen, ambient color plus additive
    lights) then screen; the screen pass multiplies the lightmap in.

    FSR 1.0 (Options > FSR) is ported to GLSL ES 3.0 and, like the SDL_GPU
    and WebGPU renderer, applies to the world only. With it on, the screen
    pass is split in two: the world renders into an offscreen target at the
    reduced scale (EASU upscales it into a half-float target, RCAS sharpens
    that into the window), then the UI (HUD, menus, text) draws on the window
    at native resolution. The colorblind pass, when on, runs last over both. */
class WebGLVideoSystem final : public SDLBaseVideoSystem
{
public:
  WebGLVideoSystem();
  ~WebGLVideoSystem() override;

  std::string get_name() const override { return "WebGL 2 (OpenGL ES 3.0)"; }

  Renderer* get_back_renderer() const override { return nullptr; }
  Renderer& get_renderer() const override;
  Renderer& get_lightmap() const override;

  TexturePtr new_texture(const SDL_Surface& image,
                         const Sampler& sampler = Sampler()) override;

  const Viewport& get_viewport() const override { return m_viewport; }
  void apply_config() override;
  void flip() override;
  bool ui_split_active() const override;
  void begin_ui_phase() override;
  void on_resize(int w, int h) override;

  void set_vsync(int mode) override;
  int get_vsync() const override { return m_vsync_mode; }
  SDLSurfacePtr make_screenshot() override;
  void request_screenshot() override { m_screenshot_pending = true; }

  Color& clear_color() { return m_clear_color; }
  const WebGLTexture* white_texture() const;

  // Pass control (called by WebGLRenderer).
  void begin_pass(WebGLPass pass, WebGLTexture* lightmap_target);
  void end_pass(WebGLPass pass);
  bool is_recording(WebGLPass pass) const { return m_pass == pass; }

  /** Record a draw; returns where to write @a vertex_count vertices. */
  float* record_draw(const WebGLDrawState& state, size_t vertex_count);
  /** Record a clear of the lightmap to @a color. */
  void record_lightmap_clear(const Color& color);
  /** Queue a lightmap texel read at logical position @a pos. */
  void request_lightmap_pixel(const Vector& pos, const std::shared_ptr<Color>& out);

  Size pass_logical_size() const { return m_viewport.get_screen_size(); }
  void report_dropped_draw();

private:
  struct DrawCmd
  {
    WebGLDrawState state;
    Uint32 first_vertex = 0;
    Uint32 vertex_count = 0;
    bool is_clear = false;
    Color clear_color;
  };

  struct PixelRequest
  {
    int x;
    int y;
    std::shared_ptr<Color> out;
  };

  void shutdown();
  void flush_pass();
  void upload_arena(Uint32& base_vertex);
  void ensure_backdrop(int width, int height);
  void run_color_transform();
  /** Compile the FSR programs and probe half-float rendering (once). */
  void prepare_fsr();
  /** Create or resize the scene and intermediate targets for this frame. */
  bool ensure_fsr_targets();
  /** EASU (when upscaling) and RCAS of the finished world into the window. */
  void run_fsr_chain();
  /** Fullscreen triangle with the program already in use. */
  void draw_fsr_pass(GLuint source, GLuint target_fb, int width, int height);
  void queue_lightmap_readback(int width, int height);
  void poll_lightmap_readback();
  void release_readback();

  SDL_GLContext m_context;
  GLuint m_program;
  GLuint m_post_program; // colorblind post pass, built on first use
  GLuint m_post_vao;
  bool m_post_failed;
  // FSR 1.0 (see prepare_fsr()). m_fsr_ready: programs built, upscale needs
  // m_fsr_half_float too. Scene target: reduced size, RGBA8. Mid target:
  // window size, RGBA16F.
  bool m_fsr_prepared;
  bool m_fsr_ready;
  bool m_fsr_half_float;
  GLuint m_easu_program;
  GLuint m_rcas_program;
  GLint m_easu_source_uniform;
  GLint m_easu_in_size_uniform;
  GLint m_easu_out_size_uniform;
  GLint m_rcas_source_uniform;
  GLint m_rcas_sharp_uniform;
  GLint m_rcas_enabled_uniform;
  std::unique_ptr<WebGLTexture> m_fsr_scene;
  std::unique_ptr<WebGLTexture> m_fsr_mid;
  int m_fsr_scene_width;
  int m_fsr_scene_height;
  bool m_split_frame;  // this frame: world phase then UI phase
  bool m_ui_phase;     // the UI phase of a split frame is recording
  GLint m_post_source_uniform;
  GLint m_post_rows_uniform[3];
  GLuint m_vao;
  GLuint m_vbo;
  size_t m_vbo_capacity;
  size_t m_vbo_offset; // bytes of the vertex buffer already written
  GLint m_target_size_uniform;
  GLint m_viewport_uniform;
  GLint m_logical_size_uniform;
  GLint m_y_sign_uniform;
  GLint m_texture_uniform;
  GLint m_backdrop_uniform;
  GLint m_animate_uniform;
  GLint m_game_time_uniform;
  GLint m_blur_uniform;

  Viewport m_viewport;
  std::unique_ptr<TextureManager> m_texture_manager;
  std::unique_ptr<WebGLRenderer> m_renderer;
  std::unique_ptr<WebGLRenderer> m_lightmap;
  TexturePtr m_white_texture;
  Color m_clear_color;
  int m_vsync_mode;

  // Window size in pixels, read once per frame at the start of the screen pass.
  int m_window_width;
  int m_window_height;

  // Recording state of the pass in progress.
  WebGLPass m_pass;
  WebGLTexture* m_pass_target; // lightmap target while recording it
  std::vector<float> m_arena;
  std::vector<DrawCmd> m_cmds;

  // Copy of the screen so far, sampled by blurred fills.
  GLuint m_backdrop;
  int m_backdrop_width;
  int m_backdrop_height;
  bool m_backdrop_copied; // this frame

  // MagicBlock lightmap readback: requests gathered while recording, then a
  // pixel-pack-buffer read that is resolved a frame or two later.
  std::vector<PixelRequest> m_pixel_requests;
  GLuint m_readback_pbo;
  GLsync m_readback_fence;
  int m_readback_width;
  int m_readback_height;
  std::vector<PixelRequest> m_readback_requests;
  std::vector<Uint8> m_readback_pixels;

  bool m_screenshot_pending;
  bool m_dropped_draw_reported;
};

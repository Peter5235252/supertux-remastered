//  SuperTux - Unit tests
//  Copyright (C) 2026 SuperTux Remastered contributors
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

#include <gtest/gtest.h>

#include <algorithm>
#include <memory>
#include <vector>

#include "video/compositor.hpp"
#include "video/drawing_context.hpp"
#include "video/drawing_request.hpp"
#include "video/fsr.hpp"
#include "video/layer.hpp"
#include "video/painter.hpp"
#include "video/renderer.hpp"
#include "video/sdl_surface_ptr.hpp"
#include "video/video_system.hpp"
#include "video/viewport.hpp"

// ---------------------------------------------------------------- pure logic

TEST(FsrTest, modes_split_the_ui_only_when_fsr_runs)
{
  EXPECT_FALSE(fsr::splits_ui(fsr::MODE_OFF));
  for (int mode = fsr::MODE_ULTRA_QUALITY; mode <= fsr::MODE_SHARPEN_ONLY; ++mode)
    EXPECT_TRUE(fsr::splits_ui(mode)) << mode;
  EXPECT_FALSE(fsr::splits_ui(-1));
  EXPECT_FALSE(fsr::splits_ui(6));
  EXPECT_FALSE(fsr::splits_ui(1000));
}

TEST(FsrTest, only_the_four_presets_upscale)
{
  EXPECT_FALSE(fsr::upscales(fsr::MODE_OFF));
  for (int mode = fsr::MODE_ULTRA_QUALITY; mode <= fsr::MODE_PERFORMANCE; ++mode)
    EXPECT_TRUE(fsr::upscales(mode)) << mode;
  EXPECT_FALSE(fsr::upscales(fsr::MODE_SHARPEN_ONLY));
  EXPECT_FALSE(fsr::upscales(6));
}

TEST(FsrTest, render_scale_per_mode)
{
  EXPECT_FLOAT_EQ(fsr::render_scale(0), 1.0f);
  EXPECT_FLOAT_EQ(fsr::render_scale(1), 0.77f);
  EXPECT_FLOAT_EQ(fsr::render_scale(2), 0.67f);
  EXPECT_FLOAT_EQ(fsr::render_scale(3), 0.59f);
  EXPECT_FLOAT_EQ(fsr::render_scale(4), 0.50f);
  EXPECT_FLOAT_EQ(fsr::render_scale(5), 1.0f); // sharpen only keeps full resolution
  EXPECT_FLOAT_EQ(fsr::render_scale(-3), 1.0f);
  EXPECT_FLOAT_EQ(fsr::render_scale(9), 1.0f);
  // Every upscaling preset is strictly below native, and they get smaller.
  for (int mode = 1; mode < 4; ++mode)
    EXPECT_GT(fsr::render_scale(mode), fsr::render_scale(mode + 1));
}

TEST(FsrTest, scaled_size_truncates_and_never_reaches_zero)
{
  EXPECT_EQ(fsr::scaled_size(1920, 1080, 0.5f), Size(960, 540));
  EXPECT_EQ(fsr::scaled_size(1280, 720, 0.67f), Size(857, 482));
  EXPECT_EQ(fsr::scaled_size(1920, 1080, 1.0f), Size(1920, 1080));
  EXPECT_EQ(fsr::scaled_size(1, 1, 0.5f), Size(1, 1));
  EXPECT_EQ(fsr::scaled_size(0, 0, 0.5f), Size(1, 1));
}

TEST(FsrTest, scale_rect_maps_a_letterboxed_viewport)
{
  // 1280x720 window, 16:9 viewport letterboxed to y 75..645 (as in the smoke shots).
  const Rect viewport(0, 75, 1280, 645);
  const Rect scaled = fsr::scale_rect(viewport, 0.5f);
  EXPECT_EQ(scaled, Rect(0, 37, 640, 322));
  // k = 1 is the identity (UI phase and unscaled frames).
  EXPECT_EQ(fsr::scale_rect(viewport, 1.0f), viewport);
}

TEST(FsrTest, classify_splits_at_the_hud_layer)
{
  EXPECT_EQ(fsr::classify(false, LAYER_BACKGROUND0), fsr::Phase::WORLD);
  EXPECT_EQ(fsr::classify(false, LAYER_TILES), fsr::Phase::WORLD);
  EXPECT_EQ(fsr::classify(false, LAYER_OBJECTS), fsr::Phase::WORLD);
  EXPECT_EQ(fsr::classify(false, LAYER_FOREGROUND1), fsr::Phase::WORLD);
  EXPECT_EQ(fsr::classify(false, LAYER_LIGHTMAP), fsr::Phase::WORLD);
  EXPECT_EQ(fsr::classify(false, LAYER_LIGHTMAP - 1), fsr::Phase::WORLD); // shrink fade
  EXPECT_EQ(fsr::classify(false, LAYER_HUD - 1), fsr::Phase::WORLD);
  EXPECT_EQ(fsr::classify(false, LAYER_HUD), fsr::Phase::UI);
  EXPECT_EQ(fsr::classify(false, LAYER_GUI), fsr::Phase::UI);
  EXPECT_EQ(fsr::classify(false, LAYER_GUI + 1), fsr::Phase::UI); // fade to black
  EXPECT_EQ(fsr::classify(false, LAYER_GUI + 100), fsr::Phase::UI); // mouse cursor
}

TEST(FsrTest, marked_requests_are_ui_at_any_layer)
{
  EXPECT_EQ(fsr::classify(true, LAYER_BACKGROUND0), fsr::Phase::UI);
  EXPECT_EQ(fsr::classify(true, LAYER_OBJECTS + 1), fsr::Phase::UI);
  EXPECT_EQ(fsr::classify(true, LAYER_GUI), fsr::Phase::UI);
}

// -------------------------------------------------------- compositor ordering

namespace {

constexpr int UI_PHASE_MARKER = -99999;

/** Records the layer of every line request, plus a marker where the UI phase
    began, so the test can read the draw order the compositor produced. */
struct DrawLog
{
  std::vector<int> events;
};

class RecordingPainter final : public Painter
{
public:
  explicit RecordingPainter(DrawLog& log) : m_log(log) {}
  void draw_texture(const DrawingRequest&) override {}
  void draw_gradient(const DrawingRequest&) override {}
  void draw_filled_rect(const DrawingRequest&) override {}
  void draw_inverse_ellipse(const DrawingRequest&) override {}
  void draw_line(const DrawingRequest& request) override { m_log.events.push_back(request.layer); }
  void draw_triangle(const DrawingRequest&) override {}
  void clear(const Color&) override {}
  void get_pixel(const DrawingRequest&) const override {}
  void set_clip_rect(const Rect&) override {}
  void clear_clip_rect() override {}
private:
  DrawLog& m_log;
};

class RecordingRenderer final : public Renderer
{
public:
  explicit RecordingRenderer(DrawLog& log) : m_painter(log) {}
  void start_draw() override {}
  void end_draw() override {}
  Painter& get_painter() override { return m_painter; }
  Rect get_rect() const override { return Rect(0, 0, 1280, 720); }
  Size get_logical_size() const override { return Size(1280, 720); }
  TexturePtr get_texture() const override { return TexturePtr(); }
private:
  RecordingPainter m_painter;
};

class RecordingVideoSystem final : public VideoSystem
{
public:
  RecordingVideoSystem(bool split) :
    m_split(split),
    m_log(),
    m_renderer(m_log),
    m_lightmap(m_log),
    m_viewport(Rect(0, 0, 1280, 720), Vector(1.0f, 1.0f)),
    m_ui_phase_calls(0)
  {}

  std::string get_name() const override { return "recording"; }
  Renderer* get_back_renderer() const override { return nullptr; }
  Renderer& get_renderer() const override { return const_cast<RecordingRenderer&>(m_renderer); }
  Renderer& get_lightmap() const override { return const_cast<RecordingRenderer&>(m_lightmap); }
  TexturePtr new_texture(const SDL_Surface&, const Sampler&) override { return TexturePtr(); }
  const Viewport& get_viewport() const override { return m_viewport; }
  void apply_config() override {}
  void flip() override {}
  bool ui_split_active() const override { return m_split; }
  void begin_ui_phase() override
  {
    ++m_ui_phase_calls;
    m_log.events.push_back(UI_PHASE_MARKER);
  }
  void on_resize(int, int) override {}
  SDL_Window* get_window() const override { return nullptr; }
  Size get_window_size() const override { return Size(1280, 720); }
  void set_vsync(int) override {}
  int get_vsync() const override { return 0; }
  void set_title(const std::string&) override {}
  void set_icon(const SDL_Surface&) override {}
  SDLSurfacePtr make_screenshot() override { return SDLSurfacePtr(); }

  bool m_split;
  DrawLog m_log;
  RecordingRenderer m_renderer;
  RecordingRenderer m_lightmap;
  Viewport m_viewport;
  int m_ui_phase_calls;
};

void
line(Canvas& canvas, int layer)
{
  canvas.draw_line(Vector(0, 0), Vector(10, 10), Color::WHITE, layer);
}

/** The scene every test draws: a world context with world, lightmap-range,
    HUD, GUI and explicitly marked requests, plus an overlay context with the
    shrink fade (below the HUD) and menu / fade layers. */
void
draw_scene(Compositor& compositor)
{
  auto& world = compositor.make_context();
  line(world.color(), LAYER_FOREGROUND1);   // 400
  line(world.color(), LAYER_BACKGROUND0);   // -300
  line(world.color(), LAYER_OBJECTS);       // 50
  line(world.color(), LAYER_LIGHTMAP + 20); // 470, above the lightmap, below the HUD
  line(world.color(), LAYER_HUD);           // 500
  line(world.color(), LAYER_GUI + 10);      // 610
  {
    DrawingContext::UIScope ui(world);
    line(world.color(), LAYER_OBJECTS + 1); // 51, UI by mark (editor hint, level intro)
  }
  line(world.color(), LAYER_OBJECTS + 2);   // 52, world again after the scope

  auto& overlay = compositor.make_context(true);
  line(overlay.color(), LAYER_LIGHTMAP - 1); // 449, shrink fade
  line(overlay.color(), LAYER_GUI);          // 600, menu
  line(overlay.color(), LAYER_GUI + 1);      // 601, fade to black
  line(overlay.color(), LAYER_GUI + 100);    // 700, mouse cursor
}

} // namespace

TEST(FsrCompositorTest, fsr_off_keeps_the_legacy_single_phase_order)
{
  RecordingVideoSystem video(false);
  Compositor compositor(video, 0.0f);
  draw_scene(compositor);
  compositor.render();

  // Below the lightmap, context by context, then above it, context by context.
  const std::vector<int> expected = {
    -300, 50, 51, 52, 400,   // world context, below the lightmap
    449,                     // overlay context, below the lightmap
    470, 500, 610,           // world context, above the lightmap
    600, 601, 700};          // overlay context, above the lightmap
  EXPECT_EQ(video.m_log.events, expected);
  EXPECT_EQ(video.m_ui_phase_calls, 0);
}

TEST(FsrCompositorTest, fsr_on_draws_the_world_then_the_ui)
{
  RecordingVideoSystem video(true);
  Compositor compositor(video, 0.0f);
  draw_scene(compositor);
  compositor.render();

  const std::vector<int> expected = {
    -300, 50, 52, 400,                 // world: below the lightmap (the marked 51 is UI)
    449,                               // world: the shrink fade stays under the HUD
    470,                               // world: above the lightmap, below LAYER_HUD
    UI_PHASE_MARKER,
    51, 500, 610,                      // UI: world context (marked request first by layer)
    600, 601, 700};                    // UI: overlay context
  EXPECT_EQ(video.m_log.events, expected);
  EXPECT_EQ(video.m_ui_phase_calls, 1);
}

TEST(FsrCompositorTest, fsr_on_with_no_ui_still_switches_phase_once)
{
  RecordingVideoSystem video(true);
  Compositor compositor(video, 0.0f);
  auto& world = compositor.make_context();
  line(world.color(), LAYER_TILES);
  compositor.render();

  const std::vector<int> expected = {LAYER_TILES, UI_PHASE_MARKER};
  EXPECT_EQ(video.m_log.events, expected);
}

TEST(FsrCompositorTest, every_request_is_drawn_exactly_once_in_both_modes)
{
  std::vector<int> off_sorted, on_sorted;
  {
    RecordingVideoSystem video(false);
    Compositor compositor(video, 0.0f);
    draw_scene(compositor);
    compositor.render();
    off_sorted = video.m_log.events;
  }
  {
    RecordingVideoSystem video(true);
    Compositor compositor(video, 0.0f);
    draw_scene(compositor);
    compositor.render();
    on_sorted = video.m_log.events;
  }
  on_sorted.erase(std::remove(on_sorted.begin(), on_sorted.end(), UI_PHASE_MARKER), on_sorted.end());
  std::sort(off_sorted.begin(), off_sorted.end());
  std::sort(on_sorted.begin(), on_sorted.end());
  EXPECT_EQ(off_sorted, on_sorted);
}

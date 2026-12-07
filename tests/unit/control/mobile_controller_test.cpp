//  SuperTux
//  Copyright (C) 2026 SuperTux Development Team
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

#include <map>
#include <memory>
#include <set>

#include <SDL3/SDL.h>
#include <physfs.h>
#include "util/obstackpp.hpp"

#include "control/controller.hpp"
#include "control/mobile_controller.hpp"
#include "supertux/gameconfig.hpp"
#include "supertux/globals.hpp"
#include "video/drawing_context.hpp"
#include "video/null/null_video_system.hpp"



namespace {

constexpr int kStep = 4; // hit-test grid resolution in screen pixels

struct Region
{
  float min_x = 1e9f, min_y = 1e9f, max_x = -1e9f, max_y = -1e9f;
  int count = 0;

  void add(float x, float y)
  {
    min_x = std::min(min_x, x); max_x = std::max(max_x, x);
    min_y = std::min(min_y, y); max_y = std::max(max_y, y);
    ++count;
  }
};

} // namespace

/** Builds a MobileController on a NullVideoSystem and lays the buttons out by
    drawing one frame, then probes every screen position with a fake finger. */
class MobileControllerTest : public ::testing::Test
{
protected:
  void SetUp() override
  {
    ASSERT_NE(PHYSFS_init("mobile_controller_test"), 0);
    m_physfs = true;
    ASSERT_NE(PHYSFS_mount(SUPERTUX_GAME_DATA_DIR, nullptr, 1), 0)
      << PHYSFS_getErrorByCode(PHYSFS_getLastErrorCode());

    m_old_config = g_config;
    g_config = new Config;
    g_config->mobile_controls = true;
    g_config->touch_controls_visible = true;
    g_config->touch_just_directional = false;
    g_config->m_mobile_controls_scale = 1.0f;
    g_config->developer_mode = false;

    m_video = std::make_unique<NullVideoSystem>();
    m_controller = std::make_unique<MobileController>();
  }

  void TearDown() override
  {
    m_controller.reset();
    m_video.reset();
    if (m_obst_ready)
      obstack_free(&m_obst, nullptr);
    delete g_config;
    g_config = m_old_config;
    if (m_physfs)
      PHYSFS_deinit();
  }

  /** Runs draw() once so that the widget rectangles get sized. */
  void layout()
  {
    obstack_init(&m_obst);
    m_obst_ready = true;
    {
      DrawingContext context(*m_video, m_obst, false, 0.f);
      m_controller->draw(context);
      m_width = context.get_width();
      m_height = context.get_height();
    }
    ASSERT_GT(m_width, 0.f);
    ASSERT_GT(m_height, 0.f);
  }

  /** Which controls does a single finger resting at (x, y) hold? */
  std::set<Control> controls_at(float x, float y)
  {
    SDL_TouchFingerEvent event{};
    event.fingerID = 1;
    event.x = x / m_width;
    event.y = y / m_height;

    m_controller->process_finger_down_event(event);
    m_controller->update();
    Controller pad;
    m_controller->apply(pad);

    std::set<Control> held;
    for (int i = 0; i < static_cast<int>(Control::CONTROLCOUNT); ++i)
      if (pad.hold(static_cast<Control>(i)))
        held.insert(static_cast<Control>(i));

    m_controller->process_finger_up_event(event);
    m_controller->update(); // release again
    return held;
  }

  std::map<Control, Region> sweep()
  {
    std::map<Control, Region> regions;
    for (int y = kStep / 2; y < static_cast<int>(m_height); y += kStep)
      for (int x = kStep / 2; x < static_cast<int>(m_width); x += kStep)
        for (Control c : controls_at(static_cast<float>(x), static_cast<float>(y)))
          regions[c].add(static_cast<float>(x), static_cast<float>(y));
    return regions;
  }

  static bool overlaps(const Region& a, const Region& b)
  {
    return a.min_x <= b.max_x && b.min_x <= a.max_x &&
           a.min_y <= b.max_y && b.min_y <= a.max_y;
  }

  Config* m_old_config = nullptr;
  std::unique_ptr<NullVideoSystem> m_video;
  std::unique_ptr<MobileController> m_controller;
  obstack m_obst;
  bool m_obst_ready = false;
  bool m_physfs = false;
  float m_width = 0, m_height = 0;
};

TEST_F(MobileControllerTest, only_visible_buttons_are_active)
{
  layout();
  const auto regions = sweep();

  const std::set<Control> allowed = {
    Control::LEFT, Control::RIGHT, Control::UP, Control::DOWN,
    Control::JUMP, Control::ACTION, Control::ESCAPE
  };
  for (const auto& [control, region] : regions)
  {
    EXPECT_TRUE(allowed.count(control))
      << "control " << control << " has an invisible touch zone covering "
      << region.count << " probe points, e.g. x " << region.min_x << ".." << region.max_x
      << ", y " << region.min_y << ".." << region.max_y;
  }
  for (Control c : allowed)
    EXPECT_GT(regions.count(c), 0u) << "control " << c << " cannot be activated";
}

TEST_F(MobileControllerTest, pause_button_is_not_overlapped)
{
  layout();
  const auto regions = sweep();
  ASSERT_GT(regions.count(Control::ESCAPE), 0u);
  const Region& pause = regions.at(Control::ESCAPE);

  for (const auto& [control, region] : regions)
  {
    if (control == Control::ESCAPE)
      continue;
    EXPECT_FALSE(overlaps(pause, region))
      << "touch zone of " << control << " overlaps the pause button";
  }

  // Every point inside the pause button's extent triggers pause and nothing else.
  for (float y = pause.min_y; y <= pause.max_y; y += kStep)
    for (float x = pause.min_x; x <= pause.max_x; x += kStep)
    {
      const auto held = controls_at(x, y);
      EXPECT_EQ(held, std::set<Control>{Control::ESCAPE}) << "at " << x << "," << y;
    }
}

TEST_F(MobileControllerTest, developer_buttons_hidden_unless_developer_mode)
{
  layout();
  EXPECT_EQ(0u, sweep().count(Control::CHEAT_MENU));
  EXPECT_EQ(0u, sweep().count(Control::DEBUG_MENU));

  g_config->developer_mode = true;
  const auto regions = sweep();
  EXPECT_GT(regions.count(Control::CHEAT_MENU), 0u);
  EXPECT_GT(regions.count(Control::DEBUG_MENU), 0u);
  if (regions.count(Control::ESCAPE))
  {
    EXPECT_FALSE(overlaps(regions.at(Control::ESCAPE), regions.at(Control::CHEAT_MENU)));
    EXPECT_FALSE(overlaps(regions.at(Control::ESCAPE), regions.at(Control::DEBUG_MENU)));
  }
}

TEST_F(MobileControllerTest, finger_event_return_value_matches_zones)
{
  layout();
  SDL_TouchFingerEvent event{};
  event.fingerID = 7;

  // Middle of the screen is game area: the event must pass through to the menus/game.
  event.x = 0.5f; event.y = 0.5f;
  EXPECT_FALSE(m_controller->process_finger_down_event(event));
  EXPECT_FALSE(m_controller->process_finger_up_event(event));

  // Bottom-right corner is the jump button.
  event.x = 0.99f; event.y = 0.99f;
  EXPECT_TRUE(m_controller->process_finger_down_event(event));
  EXPECT_TRUE(m_controller->process_finger_up_event(event));
}

TEST_F(MobileControllerTest, cancelled_finger_releases_button)
{
  layout();
  SDL_TouchFingerEvent event{};
  event.fingerID = 3;
  event.x = 0.99f; event.y = 0.99f;

  m_controller->process_finger_down_event(event);
  m_controller->update();
  Controller pad;
  m_controller->apply(pad);
  ASSERT_TRUE(pad.hold(Control::JUMP));

  m_controller->process_finger_cancel_event(event);
  m_controller->update();
  m_controller->apply(pad);
  EXPECT_FALSE(pad.hold(Control::JUMP));
}

/* EOF */

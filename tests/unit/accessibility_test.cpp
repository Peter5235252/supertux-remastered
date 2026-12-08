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

#include <filesystem>
#include <fstream>
#include <physfs.h>

#include "supertux/accessibility.hpp"
#include "supertux/captions.hpp"
#include "supertux/gameconfig.hpp"
#include "supertux/globals.hpp"

namespace fs = std::filesystem;

TEST(AccessibilityTest, game_speed_factor)
{
  EXPECT_FLOAT_EQ(accessibility::game_speed_factor(100), 1.0f);
  EXPECT_FLOAT_EQ(accessibility::game_speed_factor(90), 0.9f);
  EXPECT_FLOAT_EQ(accessibility::game_speed_factor(75), 0.75f);
  EXPECT_FLOAT_EQ(accessibility::game_speed_factor(50), 0.5f);
  // Garbage snaps to the nearest allowed step; the game never runs faster than normal or stops.
  EXPECT_FLOAT_EQ(accessibility::game_speed_factor(0), 0.5f);
  EXPECT_FLOAT_EQ(accessibility::game_speed_factor(-40), 0.5f);
  EXPECT_FLOAT_EQ(accessibility::game_speed_factor(1000), 1.0f);
  EXPECT_FLOAT_EQ(accessibility::game_speed_factor(80), 0.75f);
}

TEST(AccessibilityTest, sanitize_text_scale)
{
  EXPECT_EQ(accessibility::sanitize_text_scale(100), 100);
  EXPECT_EQ(accessibility::sanitize_text_scale(125), 125);
  EXPECT_EQ(accessibility::sanitize_text_scale(150), 150);
  EXPECT_EQ(accessibility::sanitize_text_scale(0), 100);
  EXPECT_EQ(accessibility::sanitize_text_scale(-5), 100);
  EXPECT_EQ(accessibility::sanitize_text_scale(300), 150);
  EXPECT_EQ(accessibility::sanitize_text_scale(140), 150);
}

TEST(AccessibilityTest, scaled_font_size)
{
  EXPECT_EQ(accessibility::scaled_font_size(18, 100), 18);
  EXPECT_EQ(accessibility::scaled_font_size(18, 125), 23); // 22.5 rounds up
  EXPECT_EQ(accessibility::scaled_font_size(18, 150), 27);
  EXPECT_EQ(accessibility::scaled_font_size(10, 150), 15);
  EXPECT_EQ(accessibility::scaled_font_size(22, 150), 33);
  EXPECT_GE(accessibility::scaled_font_size(0, 150), 1);
}

TEST(AccessibilityTest, blink_phase_normal)
{
  // Toggles every half period: hidden in the second half of each cycle.
  EXPECT_FALSE(accessibility::blink_off_phase(0.0f, 0.025f, false));
  EXPECT_TRUE(accessibility::blink_off_phase(0.03f, 0.025f, false));
  EXPECT_FALSE(accessibility::blink_off_phase(0.055f, 0.025f, false));
}

TEST(AccessibilityTest, blink_phase_reduced_is_slow)
{
  // With reduced flashes the state may change at most every 0.2 s (2.5 flashes per second).
  int changes = 0;
  bool last = accessibility::blink_off_phase(0.0f, 0.025f, true);
  for (int i = 1; i <= 1000; ++i)
  {
    const bool now = accessibility::blink_off_phase(static_cast<float>(i) * 0.001f, 0.025f, true);
    if (now != last)
      ++changes;
    last = now;
  }
  EXPECT_LE(changes, 5 + 1); // 1 second at one change per 0.2 s
  // A blink that is already slow is left alone.
  EXPECT_TRUE(accessibility::blink_off_phase(0.45f, 0.4f, true));
  EXPECT_FALSE(accessibility::blink_off_phase(0.35f, 0.4f, true));
}

TEST(AccessibilityTest, captions_known_and_unknown_files)
{
  auto rap = Captions::find("speech/tux_rap.ogg");
  ASSERT_TRUE(rap.has_value());
  EXPECT_FALSE(rap->text.empty());
  EXPECT_FLOAT_EQ(rap->duration, 24.6f);
  EXPECT_TRUE(Captions::find("speech/tux_upset.ogg").has_value());
  EXPECT_FALSE(Captions::find("sounds/jump.wav").has_value());
  EXPECT_FALSE(Captions::find("").has_value());
}

TEST(AccessibilityTest, captions_only_when_enabled_and_expire)
{
  Config config;
  Config* previous = g_config;
  g_config = &config;
  Captions::clear();

  config.captions = false;
  Captions::on_sound_played("speech/tux_hello.ogg", 10.0f);
  EXPECT_TRUE(Captions::current_text(10.5f).empty());

  config.captions = true;
  Captions::on_sound_played("sounds/jump.wav", 10.0f); // not narration
  EXPECT_TRUE(Captions::current_text(10.5f).empty());

  Captions::on_sound_played("speech/tux_hello.ogg", 10.0f);
  EXPECT_FALSE(Captions::current_text(10.5f).empty());
  EXPECT_FALSE(Captions::current_text(13.0f).empty());
  EXPECT_TRUE(Captions::current_text(13.2f).empty()); // 3.1 s clip

  Captions::clear();
  g_config = previous;
}

/** Config file round trip, as the editor config test does it. */
class AccessibilityConfigTest : public ::testing::Test
{
protected:
  void SetUp() override
  {
    m_dir = fs::temp_directory_path() /
      ("supertux_accessibility_config_test_" + std::to_string(::testing::UnitTest::GetInstance()->random_seed()) +
       "_" + ::testing::UnitTest::GetInstance()->current_test_info()->name());
    fs::remove_all(m_dir);
    fs::create_directories(m_dir);

    ASSERT_NE(PHYSFS_init("accessibility_config_test"), 0);
    m_initialized = true;
    ASSERT_NE(PHYSFS_setWriteDir(m_dir.string().c_str()), 0);
    ASSERT_NE(PHYSFS_mount(m_dir.string().c_str(), nullptr, 1), 0);
  }

  void TearDown() override
  {
    if (m_initialized)
      PHYSFS_deinit();
    std::error_code ec;
    fs::remove_all(m_dir, ec);
  }

  fs::path m_dir;
  bool m_initialized = false;
};

TEST_F(AccessibilityConfigTest, defaults_are_everything_off)
{
  Config config;
  EXPECT_EQ(config.colorblind_mode, 0);
  EXPECT_FALSE(config.captions);
  EXPECT_EQ(config.text_scale, 100);
  EXPECT_FALSE(config.high_contrast_hud);
  EXPECT_FALSE(config.reduce_flashes);
  EXPECT_FALSE(config.assist_keep_coins);
  EXPECT_FALSE(config.assist_hit_buffer);
  EXPECT_EQ(config.assist_game_speed, 100);
  EXPECT_FALSE(config.assist_active());
}

TEST_F(AccessibilityConfigTest, round_trip)
{
  {
    Config config;
    config.colorblind_mode = 3;
    config.captions = true;
    config.text_scale = 150;
    config.high_contrast_hud = true;
    config.reduce_flashes = true;
    config.assist_keep_coins = true;
    config.assist_hit_buffer = true;
    config.assist_game_speed = 75;
    config.save();
  }

  Config loaded;
  loaded.load();
  EXPECT_EQ(loaded.colorblind_mode, 3);
  EXPECT_TRUE(loaded.captions);
  EXPECT_EQ(loaded.text_scale, 150);
  EXPECT_TRUE(loaded.high_contrast_hud);
  EXPECT_TRUE(loaded.reduce_flashes);
  EXPECT_TRUE(loaded.assist_keep_coins);
  EXPECT_TRUE(loaded.assist_hit_buffer);
  EXPECT_EQ(loaded.assist_game_speed, 75);
  EXPECT_TRUE(loaded.assist_active());
}

TEST_F(AccessibilityConfigTest, old_config_without_section_keeps_defaults)
{
  {
    std::ofstream out(m_dir / "config");
    out << "(supertux-config\n  (show_fps #t)\n  (audio (sound_volume 80)))\n";
  }

  Config loaded;
  loaded.load();
  EXPECT_TRUE(loaded.show_fps);
  EXPECT_EQ(loaded.colorblind_mode, 0);
  EXPECT_FALSE(loaded.captions);
  EXPECT_EQ(loaded.text_scale, 100);
  EXPECT_EQ(loaded.assist_game_speed, 100);
  EXPECT_FALSE(loaded.assist_active());
}

TEST_F(AccessibilityConfigTest, invalid_values_are_sanitized)
{
  {
    std::ofstream out(m_dir / "config");
    out << "(supertux-config\n  (accessibility (colorblind_mode 9) (text_scale 400) (assist_game_speed 5)))\n";
  }

  Config loaded;
  loaded.load();
  EXPECT_EQ(loaded.colorblind_mode, 0);
  EXPECT_EQ(loaded.text_scale, 150);
  EXPECT_EQ(loaded.assist_game_speed, 50);
}

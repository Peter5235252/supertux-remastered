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

#include <filesystem>
#include <physfs.h>

#include "supertux/gameconfig.hpp"

namespace fs = std::filesystem;

/** Saves and loads the real config file through PhysFS in a temporary directory. */
class EditorConfigTest : public ::testing::Test
{
protected:
  void SetUp() override
  {
    m_dir = fs::temp_directory_path() /
      ("supertux_editor_config_test_" + std::to_string(::testing::UnitTest::GetInstance()->random_seed()) +
       "_" + ::testing::UnitTest::GetInstance()->current_test_info()->name());
    fs::remove_all(m_dir);
    fs::create_directories(m_dir);

    ASSERT_NE(PHYSFS_init("editor_config_test"), 0);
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

TEST_F(EditorConfigTest, render_light_defaults_to_on)
{
  Config config;
  EXPECT_TRUE(config.editor_render_lighting);
}

TEST_F(EditorConfigTest, render_light_off_survives_save_and_load)
{
  {
    Config config;
    config.editor_render_lighting = false;
    config.save();
  }

  Config loaded;
  ASSERT_TRUE(loaded.editor_render_lighting);
  loaded.load();
  EXPECT_FALSE(loaded.editor_render_lighting);
}

TEST_F(EditorConfigTest, render_light_on_survives_save_and_load)
{
  {
    Config config;
    config.editor_render_lighting = false;
    config.save();
    config.editor_render_lighting = true;
    config.save();
  }

  Config loaded;
  loaded.editor_render_lighting = false;
  loaded.load();
  EXPECT_TRUE(loaded.editor_render_lighting);
}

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

// Dangling-reference checks over the shipped data: a world's title level, a
// worldmap's background image and a text scroller's background must all exist.

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "util/reader_document.hpp"
#include "util/reader_mapping.hpp"

namespace fs = std::filesystem;

namespace {

const fs::path DATA = fs::path(SUPERTUX_GAME_DATA_DIR);

std::string slurp(const fs::path& path)
{
  std::ifstream in(path);
  std::stringstream buf;
  buf << in.rdbuf();
  return buf.str();
}

ReaderDocument load(const fs::path& path)
{
  return ReaderDocument::from_string(slurp(path), path.string());
}

// "/levels/x.stl" and "levels/x.stl" both name a file below the data root.
fs::path data_path(const std::string& name)
{
  return DATA / (!name.empty() && name[0] == '/' ? name.substr(1) : name);
}

std::vector<fs::path> files_named(const std::string& filename)
{
  std::vector<fs::path> out;
  for (const auto& entry : fs::recursive_directory_iterator(DATA / "levels"))
    if (entry.is_regular_file() && entry.path().filename() == filename)
      out.push_back(entry.path());
  std::sort(out.begin(), out.end());
  return out;
}

} // namespace

TEST(DataReferencesTest, every_world_title_level_exists)
{
  int checked = 0;
  for (const auto& info : files_named("info"))
  {
    SCOPED_TRACE(info.string());
    auto doc = load(info);
    std::string title_level;
    if (!doc.get_root().get_mapping().get("title-level", title_level))
      continue;
    EXPECT_TRUE(fs::exists(data_path(title_level))) << "missing title level " << title_level;
    ++checked;
  }
  EXPECT_GE(checked, 3);
}

TEST(DataReferencesTest, default_title_level_exists)
{
  EXPECT_TRUE(fs::exists(DATA / "levels" / "misc" / "menu_remastered.stl"));
}

TEST(DataReferencesTest, every_worldmap_background_exists)
{
  int checked = 0;
  for (const auto& map : files_named("worldmap.stwm"))
  {
    SCOPED_TRACE(map.string());
    std::string bkg;
    if (!load(map).get_root().get_mapping().get("bkg", bkg))
      continue;
    EXPECT_TRUE(fs::exists(data_path(bkg))) << "missing worldmap background " << bkg;
    EXPECT_EQ(bkg.find("TODO"), std::string::npos) << "placeholder background " << bkg;
    ++checked;
  }
  EXPECT_GE(checked, 3);
}

TEST(DataReferencesTest, every_text_scroller_background_exists)
{
  int checked = 0;
  for (const auto& entry : fs::recursive_directory_iterator(DATA))
  {
    if (!entry.is_regular_file() || (entry.path().extension() != ".txt" && entry.path().extension() != ".stxt"))
      continue;
    if (slurp(entry.path()).rfind("(supertux-text", 0) != 0)
      continue;
    SCOPED_TRACE(entry.path().string());
    std::string background;
    // The credits have no background (the credits level supplies its own).
    if (!load(entry.path()).get_root().get_mapping().get("background", background))
      continue;
    EXPECT_TRUE(fs::exists(DATA / "images" / "background" / background))
      << "missing text scroller background " << background;
    ++checked;
  }
  EXPECT_GE(checked, 2);
}

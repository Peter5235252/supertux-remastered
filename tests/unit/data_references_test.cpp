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
// worldmap's background image, its level nodes and a text scroller's background
// must all exist, and every script a level or worldmap imports must exist too.

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>

#include "util/reader_document.hpp"
#include "util/reader_iterator.hpp"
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

TEST(DataReferencesTest, every_worldmap_level_node_exists)
{
  int checked = 0;
  for (const auto& map : files_named("worldmap.stwm"))
  {
    SCOPED_TRACE(map.string());
    auto doc = load(map);
    auto root = doc.get_root();
    ASSERT_EQ(root.get_name(), "supertux-level");
    auto sectors = root.get_mapping().get_iter();
    while (sectors.next())
    {
      if (sectors.get_key() != "sector")
        continue;
      auto objects = sectors.as_mapping().get_iter();
      while (objects.next())
      {
        if (objects.get_key() != "level")
          continue;
        std::string filename;
        if (!objects.as_mapping().get("level", filename) || filename.empty())
          continue;
        EXPECT_TRUE(fs::exists(map.parent_path() / filename)) << "missing level " << filename;
        ++checked;
      }
    }
  }
  EXPECT_GE(checked, 20);
}

TEST(DataReferencesTest, every_imported_level_script_exists)
{
  // Level and worldmap init scripts pull their story script in with
  // import("levels/<world>/<name>.nut"); a typo would only show up at runtime.
  const std::regex import_re(R"(import\(\\?"/?(levels/[A-Za-z0-9_/.-]+\.nut)\\?"\))");
  int checked = 0;
  for (const auto& entry : fs::recursive_directory_iterator(DATA / "levels"))
  {
    const auto ext = entry.path().extension();
    if (!entry.is_regular_file() || (ext != ".stl" && ext != ".stwm"))
      continue;
    const std::string text = slurp(entry.path());
    for (std::sregex_iterator it(text.begin(), text.end(), import_re), end; it != end; ++it)
    {
      EXPECT_TRUE(fs::exists(DATA / (*it)[1].str())) << entry.path().string() << " imports missing " << (*it)[1].str();
      ++checked;
    }
  }
  EXPECT_GE(checked, 10);
}

TEST(DataReferencesTest, world3_story_nodes_are_auto_play_cutscenes)
{
  // The arrival, midway and finale cutscenes are worldmap nodes that start by
  // themselves; the finale has to come after the last playable World 3 level.
  const fs::path map = DATA / "levels" / "world3" / "worldmap.stwm";
  auto doc = load(map);
  auto sectors = doc.get_root().get_mapping().get_iter();
  std::vector<std::string> auto_play;
  float finale_x = -1.f, last_level_x = -1.f;
  while (sectors.next())
  {
    if (sectors.get_key() != "sector")
      continue;
    auto objects = sectors.as_mapping().get_iter();
    while (objects.next())
    {
      if (objects.get_key() != "level")
        continue;
      auto level = objects.as_mapping();
      std::string filename;
      bool is_auto = false;
      float x = 0.f;
      level.get("level", filename);
      level.get("auto-play", is_auto);
      level.get("x", x);
      if (is_auto)
      {
        auto_play.push_back(filename);
        if (filename == "nolok_finale.stl")
          finale_x = x;
      }
      else
        last_level_x = std::max(last_level_x, x);
    }
  }
  EXPECT_NE(std::find(auto_play.begin(), auto_play.end(), "tropics_arrival.stl"), auto_play.end());
  EXPECT_NE(std::find(auto_play.begin(), auto_play.end(), "midway_note.stl"), auto_play.end());
  ASSERT_GE(finale_x, 0.f) << "nolok_finale.stl is not an auto-play node";
  EXPECT_GT(finale_x, last_level_x) << "the finale must come after the last playable level";
}

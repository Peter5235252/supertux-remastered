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

// Static checks of every shipped level and worldmap. The game's own loader
// (LevelParser) needs a video system, so these tests parse the files with the
// game's s-expression reader and check them against the object factory.
// The headless run of the real loader is done by the render smoke test.

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>

#include "supertux/game_object_factory.hpp"
#include "util/reader_document.hpp"
#include "util/reader_mapping.hpp"

namespace fs = std::filesystem;

namespace {

const fs::path LEVELS = fs::path(SUPERTUX_GAME_DATA_DIR) / "levels";

// Sector keys handled by SectorParser itself (not by the object factory).
const std::set<std::string> SECTOR_KEYS = {
  "name", "gravity", "music", "init-script", "init-script-run-once", "ambient-light",
  "tilemap", "spawnpoint", "camera"
};

std::vector<fs::path> files_with_extension(const std::string& ext)
{
  std::vector<fs::path> out;
  for (const auto& entry : fs::recursive_directory_iterator(LEVELS))
    if (entry.is_regular_file() && entry.path().extension() == ext)
      out.push_back(entry.path());
  std::sort(out.begin(), out.end());
  return out;
}

ReaderDocument load(const fs::path& path)
{
  std::ifstream in(path);
  std::stringstream buf;
  buf << in.rdbuf();
  return ReaderDocument::from_string(buf.str(), path.string());
}

} // namespace

TEST(LevelDataTest, every_level_and_worldmap_parses_with_known_objects)
{
  auto& factory = GameObjectFactory::instance();
  std::set<std::string> known(SECTOR_KEYS);
  for (const auto& name : factory.get_registered_objects())
    known.insert(name);

  int checked = 0;
  for (const char* ext : {".stl", ".stwm"})
  {
    for (const auto& path : files_with_extension(ext))
    {
      SCOPED_TRACE(path.string());
      ReaderDocument doc = load(path);
      auto root = doc.get_root();
      ASSERT_EQ(root.get_name(), "supertux-level");
      auto level = root.get_mapping();

      int sectors = 0;
      auto iter = level.get_iter();
      while (iter.next())
      {
        if (iter.get_key() != "sector")
          continue;
        ++sectors;
        auto objects = iter.as_mapping().get_iter();
        while (objects.next())
        {
          const std::string key = objects.get_key();
          if (!objects.is_pair() || known.count(key))
            continue;
          // Plain (key value) settings such as `(init-script "...")` have no mapping.
          if (objects.get_sexp().is_array() && objects.get_sexp().as_array().size() >= 2 &&
              !objects.get_sexp().as_array()[1].is_array())
            continue;
          ADD_FAILURE() << "unknown object '" << key << "'";
        }
      }
      if (std::string(ext) == ".stl")
        EXPECT_GE(sectors, 1);
      ++checked;
    }
  }
  EXPECT_GT(checked, 100);
}

TEST(LevelDataTest, worldmap_levels_exist_and_are_playable_levels)
{
  for (const auto& map : files_with_extension(".stwm"))
  {
    SCOPED_TRACE(map.string());
    ReaderDocument doc = load(map);
    auto sectors = doc.get_root().get_mapping().get_iter();
    while (sectors.next())
    {
      if (sectors.get_key() != "sector")
        continue;
      auto objects = sectors.as_mapping().get_iter();
      while (objects.next())
      {
        if (objects.get_key() != "level")
          continue;
        std::string file;
        ASSERT_TRUE(objects.as_mapping().get("level", file));
        EXPECT_TRUE(fs::exists(map.parent_path() / file)) << "missing level " << file;
      }
    }
  }
}

TEST(LevelDataTest, world3_levels_are_finishable_by_construction)
{
  // Every level of World 3 needs a start spawn, solid ground, and an end
  // sequence trigger (the same structure the World 1 and 2 levels use).
  const fs::path dir = LEVELS / "world3";
  int levels = 0;
  for (const auto& path : files_with_extension(".stl"))
  {
    if (path.parent_path() != dir)
      continue;
    SCOPED_TRACE(path.string());
    ++levels;
    ReaderDocument doc = load(path);
    auto level = doc.get_root().get_mapping();

    std::string title;
    EXPECT_TRUE(level.get("name", title));
    EXPECT_FALSE(title.empty());

    bool spawn = false, solid_map = false, end = false;
    auto iter = level.get_iter();
    while (iter.next())
    {
      if (iter.get_key() != "sector")
        continue;
      auto objects = iter.as_mapping().get_iter();
      while (objects.next())
      {
        const std::string key = objects.get_key();
        if (key == "spawnpoint")
        {
          std::string name;
          if (objects.as_mapping().get("name", name) && name == "main")
            spawn = true;
        }
        else if (key == "tilemap")
        {
          bool solid = false;
          objects.as_mapping().get("solid", solid);
          solid_map = solid_map || solid;
        }
        else if (key == "sequencetrigger")
        {
          std::string seq;
          if (objects.as_mapping().get("sequence", seq) && seq == "endsequence")
            end = true;
        }
      }
    }
    EXPECT_TRUE(spawn) << "no spawnpoint 'main'";
    EXPECT_TRUE(solid_map) << "no solid tilemap";
    if (!end)
    {
      // Story cutscene levels end from their script instead of a trigger.
      fs::path script = path;
      script.replace_extension(".nut");
      std::ifstream in(script);
      const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
      end = text.find("Level.finish(") != std::string::npos;
      EXPECT_TRUE(end) << "no endsequence trigger and no Level.finish() in " << script.string();
    }
    EXPECT_TRUE(end) << "no endsequence trigger";
  }
  EXPECT_GE(levels, 5);
}

namespace {

// Tile ids that carry Tile::WALLJUMP (attribute bit 0x1000), read straight from tiles.strf.
std::set<int> walljump_tile_ids()
{
  std::ifstream in(fs::path(SUPERTUX_GAME_DATA_DIR) / "images" / "tiles.strf");
  const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  auto numbers_after = [&](const std::string& key, size_t from, size_t to) {
    std::vector<int> out;
    const size_t pos = text.find(key, from);
    if (pos == std::string::npos || pos >= to)
      return out;
    const size_t end = text.find(')', pos);
    std::istringstream list(text.substr(pos + key.size(), end - pos - key.size()));
    int n;
    while (list >> n)
      out.push_back(n);
    return out;
  };
  std::set<int> ids;
  size_t block = 0;
  while ((block = text.find("(tiles", block)) != std::string::npos)
  {
    size_t next = text.find("(tiles", block + 1);
    if (next == std::string::npos)
      next = text.size();
    const auto block_ids = numbers_after("(ids", block, next);
    const auto attrs = numbers_after("(attributes", block, next);
    if (!block_ids.empty() && block_ids.size() == attrs.size())
      for (size_t i = 0; i < attrs.size(); ++i)
        if (attrs[i] & 0x1000)
          ids.insert(block_ids[i]);
    block = next;
  }
  return ids;
}

// Counts the cells of the solid tilemaps (the only ones Tux's wall-cling looks at) that hold a WALLJUMP tile.
int solid_walljump_cells(const fs::path& level_file, const std::set<int>& walljump)
{
  ReaderDocument doc = load(level_file);
  int cells = 0;
  auto iter = doc.get_root().get_mapping().get_iter();
  while (iter.next())
  {
    if (iter.get_key() != "sector")
      continue;
    auto objects = iter.as_mapping().get_iter();
    while (objects.next())
    {
      if (objects.get_key() != "tilemap")
        continue;
      bool solid = false;
      objects.as_mapping().get("solid", solid);
      std::vector<int> raw;
      objects.as_mapping().get("tiles", raw);
      if (!solid)
        continue;
      for (size_t i = 0; i < raw.size(); ++i)
      {
        if (raw[i] < 0 && i + 1 < raw.size())  // run-length: -count value
        {
          if (walljump.count(raw[i + 1]))
            cells += -raw[i];
          ++i;
        }
        else if (walljump.count(raw[i]))
          ++cells;
      }
    }
  }
  return cells;
}

} // namespace

TEST(LevelDataTest, world3_wall_jump_levels_have_wall_jump_tiles_and_are_on_the_worldmap)
{
  // Batch E: the two levels that teach and then test the wall-cling / wall-jump
  // move. Cling only works where a solid tilemap holds a WALLJUMP tile.
  const std::set<int> walljump = walljump_tile_ids();
  ASSERT_GE(walljump.size(), 10u) << "tiles.strf lost its WALLJUMP tiles";
  EXPECT_TRUE(walljump.count(4119)) << "leaf-walljump tile";

  std::string worldmap;
  {
    std::ifstream in(LEVELS / "world3" / "worldmap.stwm");
    worldmap.assign((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  }
  for (const char* name : {"leaf_it_to_tux.stl", "canopy_clamber.stl"})
  {
    SCOPED_TRACE(name);
    EXPECT_GE(solid_walljump_cells(LEVELS / "world3" / name, walljump), 40);
    EXPECT_NE(worldmap.find(std::string("(level \"") + name + "\")"), std::string::npos)
        << "not on the World 3 worldmap";
  }
}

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
#include <set>
#include <sstream>
#include <tuple>
#include <vector>

#include "util/reader_document.hpp"
#include "worldmap/world_content.hpp"

namespace fs = std::filesystem;

namespace {

int count_in(const std::string& text, const std::set<std::string>& existing)
{
  auto doc = ReaderDocument::from_string(text, "/levels/test/worldmap.stwm");
  return worldmap::count_playable_levels(doc, [&existing](const std::string& path) {
    return existing.count(path) != 0;
  });
}

} // namespace

TEST(WorldContentTest, empty_worldmap_has_no_levels)
{
  EXPECT_EQ(count_in("(supertux-level (name \"W\") (sector (name \"main\")))", {}), 0);
}

TEST(WorldContentTest, counts_only_existing_playable_levels)
{
  const std::string text =
    "(supertux-level\n"
    "  (sector (name \"main\")\n"
    "    (level (level \"a.stl\") (x 1) (y 1))\n"
    "    (level (level \"b.stl\") (x 2) (y 1))\n"
    "    (level (level \"missing.stl\") (x 3) (y 1))\n"
    "    (level (level \"cutscene.stl\") (auto-play #t) (x 4) (y 1))\n"
    "    (special-tile (x 5) (y 1))))\n";
  const std::set<std::string> files = {
    "/levels/test/a.stl", "/levels/test/b.stl", "/levels/test/cutscene.stl"
  };
  EXPECT_EQ(count_in(text, files), 2);
  EXPECT_EQ(count_in(text, {}), 0);
}

TEST(WorldContentTest, worldmap_with_only_cutscenes_is_empty)
{
  const std::string text =
    "(supertux-level (sector (name \"main\")"
    "  (level (level \"intro.stl\") (auto-play #t))))";
  EXPECT_EQ(count_in(text, {"/levels/test/intro.stl"}), 0);
}

TEST(WorldContentTest, shipped_worlds_are_playable_and_placeholders_are_not)
{
  const fs::path levels = fs::path(SUPERTUX_GAME_DATA_DIR) / "levels";
  // World 4 is still a placeholder worldmap: when it gains levels, move it to the list below.
  for (const auto& [world, min_levels, max_levels] : std::vector<std::tuple<const char*, int, int>>{
         {"world1", 10, 1000}, {"world2", 10, 1000}, {"world3", 5, 1000}, {"world4", 0, 0}})
  {
    const fs::path map = levels / world / "worldmap.stwm";
    std::ifstream in(map);
    ASSERT_TRUE(in.good()) << map;
    std::stringstream buf;
    buf << in.rdbuf();
    auto doc = ReaderDocument::from_string(buf.str(), map.string());
    const int count = worldmap::count_playable_levels(doc, [](const std::string& p) {
      return fs::exists(p);
    });
    EXPECT_GE(count, min_levels) << world;
    EXPECT_LE(count, max_levels) << world;
  }
}

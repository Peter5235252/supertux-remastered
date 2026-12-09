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

// The aggregation behind the Records screen (pure functions over level records),
// the worldmap and level readers, and a check against the shipped worldmaps.

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <sstream>

#include "supertux/records.hpp"
#include "util/reader_document.hpp"

namespace fs = std::filesystem;
using namespace records;

namespace {

std::string read_data_file(const std::string& relative)
{
  std::ifstream in(fs::path(SUPERTUX_GAME_DATA_DIR) / relative);
  std::stringstream buf;
  buf << in.rdbuf();
  return buf.str();
}

std::vector<WorldmapNode> shipped_nodes(const std::string& world)
{
  auto doc = ReaderDocument::from_string(read_data_file("levels/" + world + "/worldmap.stwm"), world);
  return parse_worldmap_nodes(doc);
}

int count_real_levels(const std::vector<WorldmapNode>& nodes)
{
  int n = 0;
  for (const auto& node : nodes)
    if (!node.cutscene)
      ++n;
  return n;
}

LevelRecord level(const std::string& file, bool solved, bool perfect, int coins = 0, int secrets = 0, float time = 0.0f)
{
  LevelRecord l;
  l.file = file;
  l.solved = solved;
  l.perfect = perfect;
  l.has_stats = solved;
  l.coins = coins;
  l.secrets = secrets;
  l.time = time;
  return l;
}

} // namespace

TEST(RecordsTest, no_save_reads_as_all_zero)
{
  WorldRecord world;
  world.id = "world1";
  world.levels = {level("a.stl", false, false), level("b.stl", false, false)};

  const Summary s = summarize(world);
  EXPECT_EQ(s.levels, 2);
  EXPECT_EQ(s.solved, 0);
  EXPECT_EQ(s.perfect, 0);
  EXPECT_EQ(s.coins, 0);
  EXPECT_FALSE(s.all_perfect());
}

TEST(RecordsTest, a_world_without_levels_is_never_perfect)
{
  WorldRecord empty;
  EXPECT_FALSE(summarize(empty).all_perfect());
  EXPECT_EQ(summarize(std::vector<WorldRecord>{}).levels, 0);
}

TEST(RecordsTest, cutscene_nodes_are_not_counted)
{
  WorldRecord world;
  LevelRecord cut = level("intro.stl", true, true, 99, 9);
  cut.cutscene = true;
  world.levels = {cut, level("a.stl", true, true, 10, 1), level("b.stl", true, false, 5, 0)};

  const Summary s = summarize(world);
  EXPECT_EQ(s.levels, 2);
  EXPECT_EQ(s.solved, 2);
  EXPECT_EQ(s.perfect, 1);
  EXPECT_EQ(s.coins, 15);
  EXPECT_EQ(s.secrets, 1);
}

TEST(RecordsTest, partial_and_complete_worlds)
{
  WorldRecord partial;
  partial.levels = {level("a.stl", true, true), level("b.stl", true, false), level("c.stl", false, false)};
  const Summary p = summarize(partial);
  EXPECT_EQ(p.solved, 2);
  EXPECT_EQ(p.perfect, 1);
  EXPECT_FALSE(p.all_perfect());

  WorldRecord complete;
  complete.levels = {level("a.stl", true, true), level("b.stl", true, true)};
  EXPECT_TRUE(summarize(complete).all_perfect());
}

TEST(RecordsTest, totals_add_up_across_worlds)
{
  WorldRecord one, two;
  one.levels = {level("a.stl", true, true, 10, 2, 30.0f)};
  two.levels = {level("b.stl", true, false, 7, 1, 40.0f), level("c.stl", false, false)};
  two.levels[0].tuxdolls = 2;

  const Summary t = summarize(std::vector<WorldRecord>{one, two});
  EXPECT_EQ(t.levels, 3);
  EXPECT_EQ(t.solved, 2);
  EXPECT_EQ(t.perfect, 1);
  EXPECT_EQ(t.coins, 17);
  EXPECT_EQ(t.secrets, 3);
  EXPECT_EQ(t.tuxdolls, 2);
  EXPECT_FLOAT_EQ(t.best_time_sum, 70.0f);
}

TEST(RecordsTest, a_level_with_nothing_to_collect_is_not_meaningfully_perfect)
{
  LevelRecord l = level("a.stl", true, true);
  EXPECT_FALSE(is_meaningful_perfect(l));
  l.total_coins = 3;
  EXPECT_TRUE(is_meaningful_perfect(l));
  l.total_coins = 0;
  l.target_time = 60.0f;
  EXPECT_TRUE(is_meaningful_perfect(l));
  l.perfect = false;
  EXPECT_FALSE(is_meaningful_perfect(l));
  l.perfect = true;
  l.cutscene = true;
  EXPECT_FALSE(is_meaningful_perfect(l));
}

TEST(RecordsTest, find_helpers)
{
  WorldRecord world;
  world.id = "world2";
  world.levels = {level("a.stl", true, true)};
  std::vector<WorldRecord> worlds = {world};
  ASSERT_NE(find_world(worlds, "world2"), nullptr);
  EXPECT_EQ(find_world(worlds, "world9"), nullptr);
  EXPECT_NE(find_level(worlds[0], "a.stl"), nullptr);
  EXPECT_EQ(find_level(worlds[0], "z.stl"), nullptr);
}

TEST(RecordsTest, world_id_from_worldmap_path)
{
  EXPECT_EQ(world_id_from_worldmap("/levels/world3/worldmap.stwm"), "world3");
  EXPECT_EQ(world_id_from_worldmap("levels/retro_vault/worldmap.stwm"), "retro_vault");
  EXPECT_EQ(world_id_from_worldmap("/levels/revenge_in_redmond/worldmap.stwm"), "revenge_in_redmond");
  EXPECT_EQ(world_id_from_worldmap("/levels/world3/other.stwm"), "");
  EXPECT_EQ(world_id_from_worldmap(""), "");
  EXPECT_EQ(world_id_from_worldmap("/somewhere/worldmap.stwm"), "");
}

TEST(RecordsTest, time_text)
{
  EXPECT_EQ(time_text(0.0f), "--:--.--");
  EXPECT_EQ(time_text(-1.0f), "--:--.--");
  EXPECT_EQ(time_text(83.5f), "01:23.50");
  EXPECT_EQ(time_text(5.25f), "00:05.25");
}

TEST(RecordsTest, parses_worldmap_nodes)
{
  auto doc = ReaderDocument::from_string(
    "(supertux-level (version 3) (name \"Test\")"
    " (sector (name \"main\")"
    "  (level (level \"a.stl\") (x 1) (y 2))"
    "  (music (file \"x.music\"))"
    "  (level (level \"cut.stl\") (auto-play #t))"
    "  (level (x 3))"           // no file: ignored
    " ))", "test");
  const auto nodes = parse_worldmap_nodes(doc);
  ASSERT_EQ(nodes.size(), 2u);
  EXPECT_EQ(nodes[0].file, "a.stl");
  EXPECT_FALSE(nodes[0].cutscene);
  EXPECT_EQ(nodes[1].file, "cut.stl");
  EXPECT_TRUE(nodes[1].cutscene);
}

TEST(RecordsTest, level_header_is_read_with_the_shallow_parse_the_loader_uses)
{
  // The loader parses levels only two lists deep; the header values must survive that.
  auto doc = ReaderDocument::from_string(read_data_file("levels/world1/yeti_boss.stl"), "yeti", 2);
  const LevelHeader header = parse_level_header(doc);
  EXPECT_EQ(header.name, "No More Mr. Ice Guy");
  EXPECT_FLOAT_EQ(header.target_time, 75.0f);
}

TEST(RecordsTest, level_without_a_target_time_reads_zero)
{
  auto doc = ReaderDocument::from_string("(supertux-level (version 3) (name (_ \"Hi\")))", "t", 2);
  const LevelHeader header = parse_level_header(doc);
  EXPECT_EQ(header.name, "Hi");
  EXPECT_FLOAT_EQ(header.target_time, 0.0f);
}

TEST(RecordsTest, shipped_worldmaps_have_the_expected_level_counts)
{
  // Counts of real levels (cutscene nodes excluded) as the Records screen shows them.
  EXPECT_EQ(count_real_levels(shipped_nodes("world1")), 27);
  EXPECT_EQ(count_real_levels(shipped_nodes("world2")), 34);
  EXPECT_EQ(count_real_levels(shipped_nodes("world3")), 5);
  EXPECT_EQ(count_real_levels(shipped_nodes("bonus1")), 30);
  EXPECT_EQ(count_real_levels(shipped_nodes("revenge_in_redmond")), 6);
  EXPECT_EQ(count_real_levels(shipped_nodes("retro_vault")), 4);
}

TEST(RecordsTest, shipped_story_nodes_the_achievements_rely_on_exist)
{
  auto has = [](const std::vector<WorldmapNode>& nodes, const std::string& file, bool cutscene) {
    for (const auto& n : nodes)
      if (n.file == file)
        return n.cutscene == cutscene;
    return false;
  };
  EXPECT_TRUE(has(shipped_nodes("world1"), "yeti_boss.stl", false));
  EXPECT_TRUE(has(shipped_nodes("world2"), "ghosttree_boss.stl", false));
  EXPECT_TRUE(has(shipped_nodes("world3"), "nolok_finale.stl", true));
  EXPECT_TRUE(has(shipped_nodes("world3"), "midway_note.stl", true));
  EXPECT_TRUE(has(shipped_nodes("retro_vault"), "intro.stl", true));
}

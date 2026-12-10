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
// The Retro Vault bonus world gets extra checks: its unlock level, its levels
// and every asset they name. Nolok's Menagerie (levels/menagerie) is checked the
// same way, plus a check that the badguys no earlier level used now have a home.

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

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


namespace {

const fs::path VAULT = DATA / "levels" / "retro_vault";

// The "(level ...)" nodes of the vault's worldmap, in file order: (file, auto-play).
std::vector<std::pair<std::string, bool>> world_nodes(const fs::path& dir)
{
  std::vector<std::pair<std::string, bool>> nodes;
  auto doc = load(dir / "worldmap.stwm");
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
      auto level = objects.as_mapping();
      std::string file;
      bool auto_play = false;
      level.get("level", file);
      level.get("auto-play", auto_play);
      nodes.emplace_back(file, auto_play);
    }
  }
  return nodes;
}

std::vector<std::pair<std::string, bool>> vault_nodes() { return world_nodes(VAULT); }

// Number of tiles a (tiles ...) list expands to: a negative count repeats the next value.
size_t expanded_size(const std::vector<int>& tiles)
{
  size_t total = 0;
  for (size_t i = 0; i < tiles.size(); ++i)
  {
    if (tiles[i] < 0)
    {
      total += static_cast<size_t>(-tiles[i]);
      ++i; // the repeated value
    }
    else
      ++total;
  }
  return total;
}

std::string vault_text()
{
  std::string all;
  for (const auto& entry : fs::directory_iterator(VAULT))
    if (entry.is_regular_file())
      all += slurp(entry.path()) + "\n";
  return all;
}

} // namespace

TEST(DataReferencesTest, retro_vault_is_a_gated_world_with_a_title_level)
{
  auto doc = load(VAULT / "info");
  auto info = doc.get_root().get_mapping();
  std::string title_level, unlock_worldmap, unlock_level;
  ASSERT_TRUE(info.get("title-level", title_level));
  EXPECT_TRUE(fs::exists(data_path(title_level))) << "missing title level " << title_level;
  ASSERT_TRUE(info.get("unlock-worldmap", unlock_worldmap));
  ASSERT_TRUE(info.get("unlock-level", unlock_level));
  ASSERT_TRUE(fs::exists(data_path(unlock_worldmap))) << "missing unlock worldmap " << unlock_worldmap;

  // The story level the vault waits for must be a node of that worldmap, and a
  // cutscene the player cannot skip past: the savegame key is the worldmap path
  // exactly as the worldmap saves it.
  EXPECT_EQ(unlock_worldmap, "/levels/world3/worldmap.stwm");
  auto unlock_doc = load(data_path(unlock_worldmap)); // keep alive while iterating
  auto sectors = unlock_doc.get_root().get_mapping().get_iter();
  bool found = false;
  while (sectors.next())
  {
    if (sectors.get_key() != "sector")
      continue;
    auto objects = sectors.as_mapping().get_iter();
    while (objects.next())
    {
      std::string file;
      if (objects.get_key() == "level" && objects.as_mapping().get("level", file) && file == unlock_level)
        found = true;
    }
  }
  EXPECT_TRUE(found) << unlock_level << " is not a level node of " << unlock_worldmap;
}

TEST(DataReferencesTest, retro_vault_worldmap_nodes_exist_and_are_ordered)
{
  const auto nodes = vault_nodes();
  ASSERT_EQ(nodes.size(), 6u);
  for (const auto& [file, auto_play] : nodes)
    EXPECT_TRUE(fs::exists(VAULT / file)) << "missing vault level " << file;
  // intro, the four levels, outro
  EXPECT_EQ(nodes.front(), std::make_pair(std::string("intro.stl"), true));
  EXPECT_EQ(nodes.back(), std::make_pair(std::string("outro.stl"), true));
  const std::vector<std::string> playable = {
    "welcome_back.stl", "cold_feet.stl", "cave_of_early_builds.stl", "fortress_of_fond_memories.stl" };
  for (size_t i = 0; i < playable.size(); ++i)
    EXPECT_EQ(nodes[i + 1], std::make_pair(playable[i], false));
}

TEST(DataReferencesTest, retro_vault_levels_parse_and_have_a_goal)
{
  for (const auto& entry : fs::directory_iterator(VAULT))
  {
    if (entry.path().extension() != ".stl")
      continue;
    SCOPED_TRACE(entry.path().string());
    auto doc = load(entry.path());
    auto root = doc.get_root();
    ASSERT_EQ(root.get_name(), "supertux-level");

    int sectors = 0, spawnpoints = 0, end_triggers = 0, solid_maps = 0;
    auto it = root.get_mapping().get_iter();
    while (it.next())
    {
      if (it.get_key() != "sector")
        continue;
      ++sectors;
      auto objects = it.as_mapping().get_iter();
      while (objects.next())
      {
        if (objects.get_key() == "spawnpoint")
          ++spawnpoints;
        else if (objects.get_key() == "sequencetrigger")
        {
          std::string sequence;
          if (objects.as_mapping().get("sequence", sequence) && sequence == "endsequence")
            ++end_triggers;
        }
        else if (objects.get_key() == "tilemap")
        {
          auto map = objects.as_mapping();
          int width = 0, height = 0;
          bool solid = false;
          std::vector<int> tiles;
          ASSERT_TRUE(map.get("width", width));
          ASSERT_TRUE(map.get("height", height));
          ASSERT_TRUE(map.get("tiles", tiles));
          EXPECT_EQ(expanded_size(tiles), static_cast<size_t>(width * height)) << "tilemap size mismatch";
          map.get("solid", solid);
          solid_maps += solid ? 1 : 0;
        }
      }
    }
    EXPECT_EQ(sectors, 1);
    EXPECT_GE(spawnpoints, 1);
    EXPECT_GE(solid_maps, 1);
    // The four playable levels end with a goal; the intro and outro end by script.
    const std::string name = entry.path().stem().string();
    if (name != "intro" && name != "outro")
      EXPECT_EQ(end_triggers, 1) << "a level needs exactly one end sequence trigger";
  }
}

TEST(DataReferencesTest, retro_vault_names_every_asset_that_it_uses)
{
  // Quoted asset paths, with or without the escaped quotes of an inline script.
  const std::regex asset_re(R"re(\\?"/?((?:images|sounds|music)/[A-Za-z0-9_./-]+\.(?:png|sprite|wav|ogg|music|strf))\\?")re");
  const std::string text = vault_text();
  int checked = 0;
  for (std::sregex_iterator it(text.begin(), text.end(), asset_re), end; it != end; ++it)
  {
    EXPECT_TRUE(fs::exists(DATA / (*it)[1].str())) << "missing asset " << (*it)[1].str();
    ++checked;
  }
  EXPECT_GE(checked, 20);
}

TEST(DataReferencesTest, retro_vault_plays_every_retro_music_track)
{
  // The vault is built around the original team's tunes: all six should be heard
  // somewhere in its levels, texts or worldmap.
  const std::string text = vault_text();
  int tracks = 0;
  for (const auto& entry : fs::directory_iterator(DATA / "music" / "retro"))
  {
    if (entry.path().extension() != ".music")
      continue;
    ++tracks;
    EXPECT_NE(text.find("music/retro/" + entry.path().filename().string()), std::string::npos)
      << entry.path().filename().string() << " is not used by the Retro Vault";
  }
  EXPECT_EQ(tracks, 6);
}


// ---------------------------------------------------------------------------
// Nolok's Menagerie: a gated bonus world for the creatures no level used.

namespace {

const fs::path MENAGERIE = DATA / "levels" / "menagerie";

std::string menagerie_text()
{
  std::string all;
  for (const auto& entry : fs::directory_iterator(MENAGERIE))
    if (entry.is_regular_file())
      all += slurp(entry.path()) + "\n";
  return all;
}

// The text of every shipped level file, concatenated.
std::string all_level_text()
{
  std::string all;
  for (const auto& entry : fs::recursive_directory_iterator(DATA / "levels"))
    if (entry.is_regular_file() && entry.path().extension() == ".stl")
      all += slurp(entry.path()) + "\n";
  return all;
}

// Flames of the given type ("fire", "ghost", "ice") placed as direct objects in a level file.
int count_flames(const fs::path& file, const std::string& wanted)
{
  int count = 0;
  auto doc = load(file);
  auto it = doc.get_root().get_mapping().get_iter();
  while (it.next())
  {
    if (it.get_key() != "sector")
      continue;
    auto objects = it.as_mapping().get_iter();
    while (objects.next())
    {
      if (objects.get_key() != "flame")
        continue;
      std::string type = "fire";
      objects.as_mapping().get("type", type);
      if (type == wanted)
        ++count;
    }
  }
  return count;
}

} // namespace

TEST(DataReferencesTest, menagerie_is_a_gated_world)
{
  auto doc = load(MENAGERIE / "info");
  auto info = doc.get_root().get_mapping();
  std::string unlock_worldmap, unlock_level, title_level;
  ASSERT_TRUE(info.get("unlock-worldmap", unlock_worldmap));
  ASSERT_TRUE(info.get("unlock-level", unlock_level));
  EXPECT_EQ(unlock_worldmap, "/levels/world3/worldmap.stwm");
  EXPECT_EQ(unlock_level, "nolok_finale.stl");
  EXPECT_TRUE(fs::exists(data_path(unlock_worldmap)));
  if (info.get("title-level", title_level))
    EXPECT_TRUE(fs::exists(data_path(title_level))) << "missing title level " << title_level;
}

TEST(DataReferencesTest, menagerie_worldmap_nodes_exist_and_are_ordered)
{
  const auto nodes = world_nodes(MENAGERIE);
  ASSERT_EQ(nodes.size(), 6u);
  for (const auto& [file, auto_play] : nodes)
    EXPECT_TRUE(fs::exists(MENAGERIE / file)) << "missing menagerie level " << file;
  EXPECT_EQ(nodes.front(), std::make_pair(std::string("intro.stl"), true));
  EXPECT_EQ(nodes.back(), std::make_pair(std::string("outro.stl"), true));
  const std::vector<std::string> playable = {
    "chilly_embers.stl", "bullseye_hall.stl", "pebble_dash.stl", "eyes_on_the_prize.stl" };
  for (size_t i = 0; i < playable.size(); ++i)
    EXPECT_EQ(nodes[i + 1], std::make_pair(playable[i], false));
}

TEST(DataReferencesTest, menagerie_levels_parse_and_have_a_goal)
{
  int playable = 0;
  for (const auto& entry : fs::directory_iterator(MENAGERIE))
  {
    if (entry.path().extension() != ".stl")
      continue;
    SCOPED_TRACE(entry.path().string());
    auto doc = load(entry.path());
    auto root = doc.get_root();
    ASSERT_EQ(root.get_name(), "supertux-level");

    int sectors = 0, spawnpoints = 0, end_triggers = 0, solid_maps = 0;
    auto it = root.get_mapping().get_iter();
    while (it.next())
    {
      if (it.get_key() != "sector")
        continue;
      ++sectors;
      auto objects = it.as_mapping().get_iter();
      while (objects.next())
      {
        if (objects.get_key() == "spawnpoint")
          ++spawnpoints;
        else if (objects.get_key() == "sequencetrigger")
        {
          std::string sequence;
          if (objects.as_mapping().get("sequence", sequence) && sequence == "endsequence")
            ++end_triggers;
        }
        else if (objects.get_key() == "tilemap")
        {
          auto map = objects.as_mapping();
          int width = 0, height = 0;
          bool solid = false;
          std::vector<int> tiles;
          ASSERT_TRUE(map.get("width", width));
          ASSERT_TRUE(map.get("height", height));
          ASSERT_TRUE(map.get("tiles", tiles));
          EXPECT_EQ(expanded_size(tiles), static_cast<size_t>(width * height)) << "tilemap size mismatch";
          map.get("solid", solid);
          solid_maps += solid ? 1 : 0;
        }
      }
    }
    EXPECT_EQ(sectors, 1);
    EXPECT_GE(spawnpoints, 1);
    EXPECT_GE(solid_maps, 1);
    const std::string name = entry.path().stem().string();
    if (name != "intro" && name != "outro")
    {
      ++playable;
      EXPECT_EQ(end_triggers, 1) << "a level needs exactly one end sequence trigger";
    }
  }
  EXPECT_EQ(playable, 4);
}

TEST(DataReferencesTest, menagerie_names_every_asset_that_it_uses)
{
  const std::regex asset_re(R"re(\\?"/?((?:images|sounds|music)/[A-Za-z0-9_./-]+\.(?:png|sprite|wav|ogg|music|strf))\\?")re");
  const std::string text = menagerie_text();
  int checked = 0;
  for (std::sregex_iterator it(text.begin(), text.end(), asset_re), end; it != end; ++it)
  {
    EXPECT_TRUE(fs::exists(DATA / (*it)[1].str())) << "missing asset " << (*it)[1].str();
    ++checked;
  }
  EXPECT_GE(checked, 20);
}

TEST(DataReferencesTest, menagerie_gives_the_unused_creatures_a_home)
{
  // These objects were registered but placed in no shipped level before the
  // menagerie. (Not listed: root, which only exists as a sapling's child, and
  // the legacy names skullyhop, icecrusher, ghostflame, iceflame, spidermite and
  // poisonivy, which are aliases of objects that levels already place.)
  const std::string menagerie = menagerie_text();
  const std::regex dart_re(R"re(\(dart\s)re"), rock_re(R"re(\(mole_rock\s)re");
  const std::regex coin_re(R"re(\(heavycoin\s)re"), spy_re(R"re(\(ispy\s)re");
  EXPECT_TRUE(std::regex_search(menagerie, dart_re)) << "no dart in the menagerie";
  EXPECT_TRUE(std::regex_search(menagerie, rock_re)) << "no mole_rock in the menagerie";
  EXPECT_TRUE(std::regex_search(menagerie, coin_re)) << "no heavycoin in the menagerie";
  EXPECT_TRUE(std::regex_search(menagerie, spy_re)) << "no ispy in the menagerie";

  int ghost = 0, ice = 0;
  for (const auto& entry : fs::directory_iterator(MENAGERIE))
  {
    if (entry.path().extension() != ".stl")
      continue;
    ghost += count_flames(entry.path(), "ghost");
    ice += count_flames(entry.path(), "ice");
  }
  EXPECT_GE(ghost, 1) << "no ghost flame in the menagerie";
  EXPECT_GE(ice, 1) << "no ice flame in the menagerie";

  // And nothing else in the shipped levels depends on them being absent: the
  // enemies must also be found by a scan of every level file.
  const std::string everything = all_level_text();
  for (const auto& re : {dart_re, rock_re, coin_re, spy_re})
    EXPECT_TRUE(std::regex_search(everything, re));
}

TEST(DataReferencesTest, menagerie_ispy_scripts_name_existing_cannons)
{
  // Every "NAME.activate()" in an ispy script must match a named dispenser in the same level.
  for (const auto& entry : fs::directory_iterator(MENAGERIE))
  {
    if (entry.path().extension() != ".stl")
      continue;
    const std::string text = slurp(entry.path());
    const std::regex call_re(R"re((CAN[0-9]+)\.activate)re");
    for (std::sregex_iterator it(text.begin(), text.end(), call_re), end; it != end; ++it)
      EXPECT_NE(text.find("(name \"" + (*it)[1].str() + "\")"), std::string::npos)
        << entry.path().filename().string() << " calls " << (*it)[1].str() << " but no dispenser has that name";
  }
}

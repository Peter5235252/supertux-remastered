//  SuperTux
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

#include "supertux/records.hpp"

#include <algorithm>
#include <limits>
#include <map>
#include <memory>

#include "port/web_assets.hpp"
#include "supertux/gameconfig.hpp"
#include "supertux/globals.hpp"
#include "supertux/player_status.hpp"
#include "supertux/savegame.hpp"
#include "supertux/statistics.hpp"
#include "supertux/world.hpp"
#include "util/file_system.hpp"
#include "util/log.hpp"
#include "util/reader_document.hpp"
#include "util/reader_mapping.hpp"

namespace records {

namespace {

/** The worlds listed on the Records screen, in order. The three story worlds share
 *  the savegame of World 1; every other world has a savegame of its own. */
struct WorldSpec
{
  const char* dir;
  const char* savegame;
};
const WorldSpec WORLD_SPECS[] = {
  {"world1", "world1"},
  {"world2", "world1"},
  {"world3", "world1"},
  {"bonus1", "bonus1"},
  {"revenge_in_redmond", "revenge_in_redmond"},
  {"retro_vault", "retro_vault"},
  {"menagerie", "menagerie"},
};

/** Level files are read down to the second nesting level only: the name and the
 *  target time sit at the top, the (large) sectors are skipped by the parser. */
constexpr int LEVEL_HEADER_DEPTH = 2;

} // namespace

bool
is_meaningful_perfect(const LevelRecord& level)
{
  return level.perfect && !level.cutscene &&
    (level.total_coins > 0 || level.total_secrets > 0 || level.target_time > 0.0f);
}

Summary
summarize(const WorldRecord& world)
{
  Summary s;
  for (const LevelRecord& level : world.levels)
  {
    if (level.cutscene)
      continue;
    ++s.levels;
    if (level.solved)
      ++s.solved;
    if (level.perfect)
      ++s.perfect;
    s.coins += level.coins;
    s.secrets += level.secrets;
    s.tuxdolls += level.tuxdolls;
    s.best_time_sum += level.time;
  }
  return s;
}

Summary
summarize(const std::vector<WorldRecord>& worlds)
{
  Summary total;
  for (const WorldRecord& world : worlds)
  {
    const Summary s = summarize(world);
    total.levels += s.levels;
    total.solved += s.solved;
    total.perfect += s.perfect;
    total.coins += s.coins;
    total.secrets += s.secrets;
    total.tuxdolls += s.tuxdolls;
    total.best_time_sum += s.best_time_sum;
  }
  return total;
}

const WorldRecord*
find_world(const std::vector<WorldRecord>& worlds, const std::string& id)
{
  for (const WorldRecord& world : worlds)
    if (world.id == id)
      return &world;
  return nullptr;
}

const LevelRecord*
find_level(const WorldRecord& world, const std::string& file)
{
  for (const LevelRecord& level : world.levels)
    if (level.file == file)
      return &level;
  return nullptr;
}

std::string
world_id_from_worldmap(const std::string& worldmap_file)
{
  const std::string tail = "/worldmap.stwm";
  if (worldmap_file.size() <= tail.size() ||
      worldmap_file.compare(worldmap_file.size() - tail.size(), tail.size(), tail) != 0)
    return "";
  const std::string dir = worldmap_file.substr(0, worldmap_file.size() - tail.size());
  const size_t slash = dir.find_last_of('/');
  const std::string id = slash == std::string::npos ? dir : dir.substr(slash + 1);
  // Only paths below a "levels" directory belong to a world.
  if (dir.find("levels/") == std::string::npos)
    return "";
  return id;
}

std::string
time_text(float seconds)
{
  if (seconds <= 0.0f)
    return "--:--.--";
  return Statistics::time_to_string(seconds);
}

std::vector<WorldmapNode>
parse_worldmap_nodes(const ReaderDocument& doc)
{
  std::vector<WorldmapNode> nodes;
  auto root = doc.get_root();
  if (root.get_name() != "supertux-level")
    return nodes;

  auto mapping = root.get_mapping();
  auto top = mapping.get_iter();
  while (top.next())
  {
    if (top.get_key() != "sector")
      continue;
    auto sector = top.as_mapping();
    auto items = sector.get_iter();
    while (items.next())
    {
      if (items.get_key() != "level")
        continue;
      auto level = items.as_mapping();
      WorldmapNode node;
      if (!level.get("level", node.file) || node.file.empty())
        continue;
      level.get("auto-play", node.cutscene, false);
      nodes.push_back(std::move(node));
    }
  }
  return nodes;
}

LevelHeader
parse_level_header(const ReaderDocument& doc)
{
  LevelHeader header;
  auto root = doc.get_root();
  if (root.get_name() != "supertux-level")
    return header;
  auto mapping = root.get_mapping();
  mapping.get("name", header.name);
  mapping.get("target-time", header.target_time);
  return header;
}

namespace {

/** Level nodes of one world: the worldmap's own list merged with the saved state. */
WorldRecord
load_world(const WorldSpec& spec, Savegame& savegame)
{
  WorldRecord record;
  record.id = spec.dir;

  const std::string levels_dir = std::string("levels/") + spec.dir;
  record.title = World::from_directory(levels_dir)->get_title();

  std::vector<WorldmapNode> nodes;
  try
  {
    web_assets::ensure(levels_dir + "/worldmap.stwm");
    auto doc = ReaderDocument::from_file(levels_dir + "/worldmap.stwm");
    nodes = parse_worldmap_nodes(doc);
  }
  catch (const std::exception& err)
  {
    log_warning << "Records: cannot read the worldmap of " << spec.dir << ": " << err.what() << std::endl;
  }

  const std::vector<LevelState> saved_levels =
    savegame.get_worldmap_level_states(std::string("/") + levels_dir + "/worldmap.stwm");

  for (const WorldmapNode& node : nodes)
  {
    LevelRecord level;
    level.file = node.file;
    level.cutscene = node.cutscene;

    for (const LevelState& saved : saved_levels)
    {
      if (saved.filename != node.file)
        continue;
      level.solved = saved.solved;
      level.perfect = saved.perfect;
      level.has_stats = saved.has_stats;
      level.coins = saved.coins;
      level.total_coins = saved.total_coins;
      level.secrets = saved.secrets;
      level.total_secrets = saved.total_secrets;
      level.tuxdolls = saved.tuxdolls;
      level.time = saved.time;
      break;
    }

    // Only levels the player has finished are opened, which keeps the screen cheap
    // (a fresh save reads no level file) and does not give away level names.
    if (level.solved && !level.cutscene)
    {
      try
      {
        const std::string path = levels_dir + "/" + node.file;
        web_assets::ensure(path);
        auto doc = ReaderDocument::from_file(path, LEVEL_HEADER_DEPTH);
        const LevelHeader header = parse_level_header(doc);
        level.title = header.name;
        level.target_time = header.target_time;
      }
      catch (const std::exception& err)
      {
        log_warning << "Records: cannot read level " << node.file << ": " << err.what() << std::endl;
      }
    }

    record.levels.push_back(std::move(level));
  }
  return record;
}

} // namespace

Data
load()
{
  Data data;

  // One savegame object per file; the story worlds share one.
  std::map<std::string, std::unique_ptr<Savegame>> savegames;
  auto savegame_for = [&savegames](const std::string& name) -> Savegame& {
    auto it = savegames.find(name);
    if (it == savegames.end())
      it = savegames.emplace(name, Savegame::from_current_profile(name)).first;
    return *it->second;
  };

  for (const WorldSpec& spec : WORLD_SPECS)
  {
    if (std::string(spec.dir) == "retro_vault" || std::string(spec.dir) == "menagerie")
    {
      // Same rule as the Contrib menu: open after the story level it waits for
      // (and enough Tux Dolls); developer mode opens everything.
      auto world = World::from_directory(std::string("levels/") + spec.dir);
      bool open = true;
      if (!g_config->developer_mode)
      {
        Savegame& story = savegame_for("world1");
        const bool story_level_solved = !world->has_story_requirement() ||
          story.is_level_solved(world->get_unlock_worldmap(), world->get_unlock_level());
        open = World::is_unlocked(story.get_player_status().tuxdolls, world->get_tuxdolls_required(),
                                  world->has_story_requirement(), story_level_solved);
      }
      if (!open)
      {
        if (std::string(spec.dir) == "retro_vault")
        {
          data.vault_locked = true;
          data.vault_title = world->get_title();
        }
        else
          data.locked_titles.push_back(world->get_title());
        continue;
      }
    }

    data.worlds.push_back(load_world(spec, savegame_for(spec.savegame)));
  }

  // The global Tux Doll count lives in each savegame's player status.
  for (const auto& entry : savegames)
    data.tuxdolls += std::max(0, entry.second->get_player_status().tuxdolls);

  return data;
}

} // namespace records

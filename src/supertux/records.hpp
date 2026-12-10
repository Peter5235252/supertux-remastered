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

#pragma once

#include <string>
#include <vector>

class ReaderDocument;

/** The data behind the Records screen: what the savegames already store about
 *  every level (solved, perfect, best coins, secrets, Tux Dolls and time),
 *  gathered per world. Nothing here is tracked separately; the loader only reads
 *  the savegames and the worldmap and level files. The aggregation functions are
 *  pure so they can be unit-tested without a savegame. */
namespace records {

/** One level node of a worldmap. */
struct LevelRecord
{
  std::string file;           //< as named on the worldmap, e.g. "yeti_boss.stl"
  std::string title;          //< level name; only read for levels with saved statistics
  bool cutscene = false;      //< auto-play node (story cutscene): not counted as a level
  bool solved = false;
  bool perfect = false;
  bool has_stats = false;     //< the savegame holds final statistics for it
  int coins = 0;
  int total_coins = 0;
  int secrets = 0;
  int total_secrets = 0;
  int tuxdolls = 0;
  float time = 0.0f;          //< best time in seconds, 0 when unknown
  float target_time = 0.0f;   //< "target-time" of the level, 0 when it has none
};

/** All level nodes of one worldmap, in worldmap order. */
struct WorldRecord
{
  std::string id;             //< directory name: "world1", "bonus1", "retro_vault", ...
  std::string title;
  std::vector<LevelRecord> levels;
};

/** Counts over the real levels (cutscenes excluded) of one or more worlds. */
struct Summary
{
  int levels = 0;
  int solved = 0;
  int perfect = 0;
  int coins = 0;
  int secrets = 0;
  int tuxdolls = 0;
  float best_time_sum = 0.0f;

  /** A world is "perfected" when it has levels and every one is perfect. */
  bool all_perfect() const { return levels > 0 && perfect == levels; }
};

/** Everything the Records screen shows. */
struct Data
{
  std::vector<WorldRecord> worlds; //< the Retro Vault only once it is unlocked
  bool vault_locked = false;       //< the Retro Vault exists but is not open yet
  int tuxdolls = 0;                //< Tux Dolls in the player status of every savegame read (the global count)
  std::string vault_title;         //< its name, for the locked row
  std::vector<std::string> locked_titles; //< other story-gated bonus worlds (Nolok's Menagerie) that are not open yet
};

/** Whether `perfect` means something for this level: a level with nothing to
 *  collect and no target time is trivially "perfect" the moment it is solved. */
bool is_meaningful_perfect(const LevelRecord& level);

Summary summarize(const WorldRecord& world);
Summary summarize(const std::vector<WorldRecord>& worlds);

/** Looks a world up by id (nullptr when absent). */
const WorldRecord* find_world(const std::vector<WorldRecord>& worlds, const std::string& id);
/** Looks a level up by file name (nullptr when absent). */
const LevelRecord* find_level(const WorldRecord& world, const std::string& file);

/** Directory name of the world a worldmap file belongs to:
 *  "/levels/world3/worldmap.stwm" gives "world3"; empty when it does not match. */
std::string world_id_from_worldmap(const std::string& worldmap_file);

/** "mm:ss.cc" or "--:--.--" when the time is unknown. */
std::string time_text(float seconds);

/** One level node of a worldmap file. */
struct WorldmapNode
{
  std::string file;
  bool cutscene = false;
};
/** The level nodes of a worldmap document, in file order. */
std::vector<WorldmapNode> parse_worldmap_nodes(const ReaderDocument& doc);

/** Header values of a level document. */
struct LevelHeader
{
  std::string name;
  float target_time = 0.0f;
};
LevelHeader parse_level_header(const ReaderDocument& doc);

/** Reads the savegames of the current profile and the worldmap and level files. Safe with
 *  no save at all (every level reads as unsolved). Must not be called while a game is
 *  running, because it creates temporary savegames; the Records screen is opened from
 *  the main menu. */
Data load();

} // namespace records

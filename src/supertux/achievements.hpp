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

#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "supertux/records.hpp"

class DrawingContext;
class ReaderCollection;
class Writer;

/** Local achievements: a short list of friendly goals, unlocked by things the game
 *  already knows (savegame data) plus four small counters. Everything stays on the
 *  player's computer; there is no network and no outside service.
 *
 *  Conditions are pure functions of a `Progress` snapshot so they can be unit-tested.
 *  Unlocks and counters are stored per profile in the config file (`Config::achievements`),
 *  not in a savegame: creating a savegame while a game is running would replace the
 *  script `state` table the running game uses. */
namespace achievements {

enum Id
{
  BEAT_YETI,
  BEAT_GHOST_TREE,
  FINISH_STORY,
  ICY_SECRETS,
  PERFECT_LEVEL,
  PERFECT_WORLD,
  COIN_HOARDER,
  BACKFLIP,
  BUTTJUMPS,
  HITLESS,
  VAULT_VISITOR,
  VAULT_FINISHED,
  FISHCRUMBS,
  MENAGERIE_FINISHED,
  COUNT
};

constexpr int COIN_GOAL = 1000;
constexpr int BUTTJUMP_GOAL = 50;
/** A level only counts as "finished without a hit" when it was actually played for a while
 *  (cutscene nodes finish in moments). */
constexpr float MIN_HITLESS_SECONDS = 15.0f;

/** Small counters that cannot be read back from a savegame. */
struct Counters
{
  int coins = 0;          //< coins from the best run of each finished level, summed over all worlds
  int buttjumps = 0;      //< bounces off enemies during a buttjump
  int backflips = 0;
  int hitless_levels = 0; //< levels finished (after at least MIN_HITLESS_SECONDS) without being hit
};

/** What the conditions look at. */
struct Progress
{
  bool beat_yeti = false;
  bool beat_ghost_tree = false;
  bool finished_story = false;
  bool all_icy_secrets = false;
  bool perfect_level = false;
  bool perfected_world = false;
  bool found_fishcrumbs = false;
  bool entered_vault = false;
  bool finished_vault = false;
  bool finished_menagerie = false;
  Counters counters;
};

/** Per-profile state: which achievements are unlocked and the counters. */
struct ProfileData
{
  std::set<std::string> unlocked; //< stable keys, see key()
  Counters counters;
};
/** Keyed by the profile number (Config::profile). */
using Store = std::map<int, ProfileData>;

/** Stable key used in the config file. */
const char* key(Id id);
std::optional<Id> id_from_key(const std::string& key);

/** Pure condition. */
bool is_met(Id id, const Progress& progress);

/** Builds a Progress from worlds as read from savegames (or from the live worldmap)
 *  and the counters. Worlds that are missing simply leave their goals unmet. */
Progress progress_from_records(const std::vector<records::WorldRecord>& worlds, const Counters& counters);

/** Marks every achievement whose condition holds as unlocked in `data` and returns
 *  the ones that were not unlocked before, in list order. Unlocks are never taken back. */
std::vector<Id> unlock_new(ProfileData& data, const Progress& progress);

/** Texts, translated for the current language. */
struct Definition
{
  Id id;
  std::string title;       //< "Flip Out"
  std::string description; //< shown once unlocked
  std::string hint;        //< vague nudge shown while locked
};
Definition definition(Id id);

/** Config file reading and writing of the `(achievements ...)` section. */
void read_store(const ReaderCollection& section, Store& store);
void write_store(Writer& writer, const Store& store);

// ---- runtime: everything below works on Config::achievements for the current profile ----

/** Whether unlocks and level ends write the config file at once (on by default; off for unit tests). */
void set_saving_enabled(bool enabled);

ProfileData& current();
bool is_unlocked(Id id);
int unlocked_count();

/** Start of a level from its beginning: forgets any earlier hit. */
void note_level_started();
/** Tux took a hit (or died) in the level being played. */
void note_player_hit();
/** Tux did a backflip. */
void note_backflip();
/** Tux bounced off an enemy during a buttjump. */
void note_buttjump_bounce();
/** A level of a worldmap was finished (after the worldmap saved it): `levels` are the
 *  level nodes of that worldmap as they are now, `coin_gain` the coins added to the
 *  level's best, `play_time` the seconds played. */
void note_worldmap_level_finished(const std::string& worldmap_file,
                                  const std::vector<records::LevelRecord>& levels,
                                  int coin_gain, float play_time);
/** Applies savegame progress that happened before this build (or in another run):
 *  called when the Records screen opens. */
void reconcile(const records::Data& data);

// ---- toast ----

/** Draws the unlock toast (top centre) if one is due. Uses real time, so it keeps
 *  running while the game is paused or a menu is open. */
void draw_toast(DrawingContext& context, float now);
/** Texts of the toasts still waiting or showing, oldest first (for tests). */
std::vector<std::string> pending_toast_titles();
void clear_toasts();

} // namespace achievements

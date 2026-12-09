//  SuperTux
//  Copyright (C) 2006 Matthias Braun <matze@braunis.de>
//                2014 Ingo Ruhnke <grumbel@gmail.com>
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

#include <memory>
#include <string>
#include <vector>

#include <simplesquirrel/table.hpp>

class PlayerStatus;
class Profile;

struct LevelState
{
public:
  LevelState() :
    filename(),
    solved(false),
    perfect(false),
    has_stats(false),
    coins(0),
    total_coins(0),
    secrets(0),
    total_secrets(0),
    tuxdolls(0),
    time(0.0f)
  {}

  std::string filename;
  bool solved;
  bool perfect;

  /** Best statistics saved for the level (see Statistics::serialize_to_squirrel()).
      has_stats is false when the level has no final statistics yet. */
  bool has_stats;
  int coins;
  int total_coins;
  int secrets;
  int total_secrets;
  int tuxdolls;
  float time;
};

struct LevelsetState
{
public:
  LevelsetState() :
    directory(),
    level_states()
  {}
  std::string directory;
  std::vector<LevelState> level_states;

  LevelState get_level_state(const std::string& filename) const;
  void store_level_state(const LevelState& state);
};

struct WorldmapState
{
public:
  WorldmapState() :
    filename(),
    level_states()
  {}
  std::string filename;
  std::vector<LevelState> level_states;
};

class Savegame final
{
public:
  static std::unique_ptr<Savegame> from_profile(int profile, const std::string& world_name, bool base_data = false);
  static std::unique_ptr<Savegame> from_current_profile(const std::string& world_name, bool base_data = false);

public:
  Savegame(Profile& profile, const std::string& world_name);

  inline Profile& get_profile() const { return m_profile; }
  std::string get_filename() const;

  /** Returns content of (tux ...) entry */
  inline PlayerStatus& get_player_status() const { return *m_player_status; }

  std::string get_title() const;

  std::vector<std::string> get_levelsets();
  LevelsetState get_levelset_state(const std::string& name);
  void set_levelset_state(const std::string& basedir,
                          const std::string& level_filename,
                          bool solved);

  std::vector<std::string> get_worldmaps();
  WorldmapState get_worldmap_state(const std::string& name);

  /** Saved state of every level of the given worldmap (e.g. "/levels/world1/worldmap.stwm"),
      read from its main sector, including the best statistics. Empty when nothing was saved. */
  std::vector<LevelState> get_worldmap_level_states(const std::string& worldmap);

  /** Whether the given level of the given worldmap (e.g. "/levels/world3/worldmap.stwm",
      "nolok_finale.stl") is marked solved in this savegame's state table. */
  bool is_level_solved(const std::string& worldmap, const std::string& level);

  inline int get_save_version() { return m_save_version; }
  void clear_state_table();

  void save(bool initial = false);

  bool is_title_screen() const;

private:
  void load(bool base_data = false);

private:
  Profile& m_profile;
  std::string m_world_name;
  std::unique_ptr<PlayerStatus> m_player_status;
  ssq::Table m_state_table;
  int m_save_version;

private:
  Savegame(const Savegame&) = delete;
  Savegame& operator=(const Savegame&) = delete;
};

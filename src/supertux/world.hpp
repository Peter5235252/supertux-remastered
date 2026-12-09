//  SuperTux
//  Copyright (C) 2006 Matthias Braun <matze@braunis.de>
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

#include "supertux/gameconfig.hpp"
#include "supertux/globals.hpp"

class World final
{
  friend class EditorLevelsetMenu;

public:
  /** Load a World
      @param directory  Directory containing the info file, e.g. "levels/world1" */
  static std::unique_ptr<World> from_directory(const std::string& directory);
  static std::unique_ptr<World> create(const std::string& title, const std::string& desc);

private:
  World(const std::string& directory);

public:
  std::string get_basename() const;
  inline const std::string& get_basedir() const { return m_basedir; }
  inline const std::string& get_title() const { return m_title; }
  inline const std::string& get_description() const { return m_description; }

  inline bool hide_from_contribs() const { return m_hide_from_contribs && !g_config->developer_mode; }

  inline bool is_levelset() const { return m_is_levelset; }
  inline bool is_worldmap() const { return !m_is_levelset; }

  inline const std::string& get_contrib_type() const { return m_contrib_type; }
  inline const std::string& get_title_level() const { return m_title_level; }
  inline const std::string get_type() const { return m_is_levelset ? "levelset" : "worldmap"; }
  inline int get_tuxdolls_required() const { return m_tuxdolls_required; }

  /** Story gating: the world stays locked until this level of this worldmap
      has been solved in the story savegame (e.g. the World 3 finale). Empty
      when the world has no such requirement. */
  inline const std::string& get_unlock_worldmap() const { return m_unlock_worldmap; }
  inline const std::string& get_unlock_level() const { return m_unlock_level; }
  inline bool has_story_requirement() const { return !m_unlock_level.empty(); }

  /** Whether a world with the given requirements is playable.
      @param tuxdolls_required  the "tuxdolls-required" value of the world
      @param story_level_required  whether the world names a story level it waits for
      @param story_level_solved  whether that level is solved (ignored when none is required) */
  static bool is_unlocked(int tuxdolls, int tuxdolls_required,
                          bool story_level_required, bool story_level_solved);

  std::string get_worldmap_filename() const;

  void save(bool retry = false);

private:
  std::string m_title;
  std::string m_description;
  bool m_is_levelset;

  std::string m_basedir;
  bool m_hide_from_contribs;
  std::string m_contrib_type; // Type of world if it is contrib: official, community, user
  std::string m_title_level; // Level, which should be used for the title screen, after exiting the world
  int m_tuxdolls_required; // Amount of required tuxdolls to unlock the world
  std::string m_unlock_worldmap; // Worldmap (e.g. "/levels/world3/worldmap.stwm") holding the level below
  std::string m_unlock_level; // Level (as named on that worldmap) that has to be solved to unlock the world

private:
  World(const World&) = delete;
  World& operator=(const World&) = delete;
};

//  SuperTux
//  Copyright (C) 2014 Ingo Ruhnke <grumbel@gmail.com>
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

#include <SDL3/SDL.h>
#include <map>
#include <optional>
#include <set>

#include "control/controller.hpp"

class ReaderMapping;
class Writer;

class KeyboardConfig final
{
  friend class KeyboardManager;
  friend class KeyboardMenu;

public:
  class PlayerControl final
  {
  public:
    inline bool operator==(const PlayerControl& other) const
    {
      return player == other.player && control == other.control;
    }

  public:
    int player;
    Control control;
  };

public:
  KeyboardConfig();

  SDL_Scancode reversemap_key(int player, Control c) const;
  void bind_key(SDL_Scancode key, int player, Control c);

  /** @returns the control (and player) that currently uses @p key, if it is
      a different one than @p player / @p c. Binding the key would unbind it. */
  std::optional<PlayerControl> find_conflict(SDL_Scancode key, int player, Control c) const;

  /** Restores the default bindings of the given player's configurable controls. */
  void reset_to_defaults(int player);

  void read(const ReaderMapping& keymap_mapping);
  void write(Writer& writer);

private:
  void set_defaults();
  void unbind_control(int player, Control c);

private:
  std::map<SDL_Scancode, PlayerControl> m_keymap;
  std::set<Control> m_configurable_controls;
  bool m_jump_with_up_kbd;

private:
  KeyboardConfig(const KeyboardConfig&) = delete;
  KeyboardConfig& operator=(const KeyboardConfig&) = delete;
};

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

#include "gui/menu.hpp"

/** The Wardrobe, opened from the Records screen: a picture of Tux as dressed right now, the
 *  Santa hat setting (Auto, Always, Never) and the Tux colors. Colors that are still locked read
 *  "???" with a hint about the achievement that unlocks them. */
class WardrobeMenu final : public Menu
{
public:
  WardrobeMenu();

  void menu_action(MenuItem& item) override;

private:
  enum { MNID_HAT = 1, MNID_COLOR_BASE = 100 }; // color rows use MNID_COLOR_BASE + index

  int m_hat_selection;

private:
  WardrobeMenu(const WardrobeMenu&) = delete;
  WardrobeMenu& operator=(const WardrobeMenu&) = delete;
};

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

#include <memory>

#include "gui/menu.hpp"
#include "supertux/records.hpp"

/** The Records screen: the Tux Doll shelf, levels solved per world (each opens that world's
 *  details and best times), the Tux Doll total, the achievements and the Museum (jukebox and
 *  "Then and Now" gallery) and the Wardrobe (Santa hat and Tux colors). */
class RecordsMenu final : public Menu
{
public:
  RecordsMenu();

  void menu_action(MenuItem& item) override;

private:
  enum {
    MNID_ACHIEVEMENTS = 1000,
    MNID_MUSEUM = 1001,
    MNID_WARDROBE = 1002 // world rows use their index as id
  };

  std::shared_ptr<records::Data> m_data;

private:
  RecordsMenu(const RecordsMenu&) = delete;
  RecordsMenu& operator=(const RecordsMenu&) = delete;
};

/** One world: levels solved and perfect, coin, secret and Tux Doll totals, and the best and
 *  target time of every level finished so far. */
class RecordsWorldMenu final : public Menu
{
public:
  explicit RecordsWorldMenu(const records::WorldRecord& world);

  void menu_action(MenuItem& item) override;

private:
  RecordsWorldMenu(const RecordsWorldMenu&) = delete;
  RecordsWorldMenu& operator=(const RecordsWorldMenu&) = delete;
};

/** Every achievement; locked ones read "???" with a vague hint. */
class AchievementsMenu final : public Menu
{
public:
  AchievementsMenu();

  void menu_action(MenuItem& item) override;

private:
  AchievementsMenu(const AchievementsMenu&) = delete;
  AchievementsMenu& operator=(const AchievementsMenu&) = delete;
};

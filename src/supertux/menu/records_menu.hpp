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

/** The Records screen: levels solved and perfected per world, the Tux Doll shelf,
 *  coin, secret and Tux Doll totals, and links to the best times and the achievements. */
class RecordsMenu final : public Menu
{
public:
  RecordsMenu();

  void menu_action(MenuItem& item) override;

private:
  enum {
    MNID_TIMES = 1,
    MNID_ACHIEVEMENTS
  };

  std::shared_ptr<records::Data> m_data;

private:
  RecordsMenu(const RecordsMenu&) = delete;
  RecordsMenu& operator=(const RecordsMenu&) = delete;
};

/** Best times: one entry per world, each opening that world's list. */
class RecordsTimesMenu final : public Menu
{
public:
  explicit RecordsTimesMenu(std::shared_ptr<records::Data> data);

  void menu_action(MenuItem& item) override;

private:
  std::shared_ptr<records::Data> m_data;

private:
  RecordsTimesMenu(const RecordsTimesMenu&) = delete;
  RecordsTimesMenu& operator=(const RecordsTimesMenu&) = delete;
};

/** Best times and target times of the finished levels of one world. */
class RecordsWorldTimesMenu final : public Menu
{
public:
  explicit RecordsWorldTimesMenu(const records::WorldRecord& world);

  void menu_action(MenuItem& item) override;

private:
  RecordsWorldTimesMenu(const RecordsWorldTimesMenu&) = delete;
  RecordsWorldTimesMenu& operator=(const RecordsWorldTimesMenu&) = delete;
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

//  SuperTux
//  Copyright (C) 2004 Tobas Glaesser <tobi.web@gmx.de>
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

#include <vector>

#include <tinygettext/language.hpp>

#include "gui/menu.hpp"

class LanguageMenu final : public Menu
{
public:
  LanguageMenu();

  void menu_action(MenuItem& item) override;

private:
  /** (Re)creates all items; called on opening and when "Show all languages" changes. */
  void rebuild(int keep_active_id = -1);

private:
  std::vector<tinygettext::Language> m_languages; //< entry id MNID_LANGUAGE_NEXT + index
};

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
#include "supertux/museum.hpp"

/** The Museum, opened from the Records screen: the jukebox and the "Then and Now" gallery. */
class MuseumMenu final : public Menu
{
public:
  /** `vault_open`: the Retro Vault is open, which unlocks the retro tracks. */
  explicit MuseumMenu(bool vault_open);

  void menu_action(MenuItem& item) override;

private:
  enum { MNID_JUKEBOX = 1, MNID_GALLERY };

  bool m_vault_open;

private:
  MuseumMenu(const MuseumMenu&) = delete;
  MuseumMenu& operator=(const MuseumMenu&) = delete;
};

/** The track groups with how many tracks are unlocked in each. */
class JukeboxMenu final : public Menu
{
public:
  explicit JukeboxMenu(bool vault_open);

  void menu_action(MenuItem& item) override;

private:
  bool m_vault_open;

private:
  JukeboxMenu(const JukeboxMenu&) = delete;
  JukeboxMenu& operator=(const JukeboxMenu&) = delete;
};

/** The tracks of one group: select one to play it, select it again to stop. The music that was
 *  playing before (the title music) comes back when the menu closes. */
class JukeboxTrackMenu final : public Menu
{
public:
  JukeboxTrackMenu(museum::Group group, bool vault_open);
  ~JukeboxTrackMenu() override;

  void menu_action(MenuItem& item) override;

private:
  std::vector<museum::Track> m_tracks; //< in the order shown (by title)
  bool m_vault_open;

private:
  JukeboxTrackMenu(const JukeboxTrackMenu&) = delete;
  JukeboxTrackMenu& operator=(const JukeboxTrackMenu&) = delete;
};

/** "Then and Now": one classic and current pair per page. Next and Previous (or Left and
 *  Right) turn the page. */
class GalleryMenu final : public Menu
{
public:
  GalleryMenu();

  void menu_action(MenuItem& item) override;
  void process_action(const MenuAction& action) override;

private:
  enum { MNID_NEXT = 1, MNID_PREVIOUS };

  std::shared_ptr<int> m_page;

private:
  GalleryMenu(const GalleryMenu&) = delete;
  GalleryMenu& operator=(const GalleryMenu&) = delete;
};

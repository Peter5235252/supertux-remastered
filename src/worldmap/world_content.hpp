//  SuperTux Remastered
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

#include <functional>
#include <string>

class ReaderDocument;

namespace worldmap {

/** Counts the playable levels of a worldmap document: `level` objects in its
    sectors whose level file exists and that are not automatic cutscenes
    (`auto-play`). `file_exists` receives the level path as the worldmap would
    resolve it (relative names are joined to the worldmap's directory). */
int count_playable_levels(const ReaderDocument& doc,
                          const std::function<bool(const std::string&)>& file_exists);

/** Loads the worldmap file and counts its playable levels through PhysFS.
    Returns 0 if the file cannot be read. The world select screen hides
    worlds for which this is 0. */
int count_playable_levels(const std::string& worldmap_filename);

} // namespace worldmap

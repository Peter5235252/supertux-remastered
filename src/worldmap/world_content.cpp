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

#include "worldmap/world_content.hpp"

#include <exception>
#include <physfs.h>

#include "util/file_system.hpp"
#include "util/log.hpp"
#include "util/reader_document.hpp"
#include "util/reader_iterator.hpp"
#include "util/reader_mapping.hpp"

namespace worldmap {

int
count_playable_levels(const ReaderDocument& doc,
                      const std::function<bool(const std::string&)>& file_exists)
{
  int count = 0;
  const std::string basedir = doc.get_directory();

  auto root = doc.get_root();
  if (root.get_name() != "supertux-level")
    return 0;

  auto sectors = root.get_mapping().get_iter();
  while (sectors.next())
  {
    if (sectors.get_key() != "sector")
      continue;

    auto objects = sectors.as_mapping().get_iter();
    while (objects.next())
    {
      if (objects.get_key() != "level")
        continue;

      auto level = objects.as_mapping();

      bool auto_play = false;
      level.get("auto-play", auto_play);
      if (auto_play)
        continue;

      std::string filename;
      if (!level.get("level", filename) || filename.empty())
        continue;

      const std::string path = (basedir.empty() || basedir == "./") ?
        filename : FileSystem::join(basedir, filename);
      if (file_exists(path))
        ++count;
    }
  }
  return count;
}

int
count_playable_levels(const std::string& worldmap_filename)
{
  try
  {
    auto doc = ReaderDocument::from_file(worldmap_filename);
    return count_playable_levels(doc, [](const std::string& path) {
      return PHYSFS_exists(path.c_str()) != 0;
    });
  }
  catch (const std::exception& err)
  {
    log_warning << "Couldn't read worldmap '" << worldmap_filename << "': " << err.what() << std::endl;
    return 0;
  }
}

} // namespace worldmap

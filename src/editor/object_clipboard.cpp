//  SuperTux
//  Copyright (C) 2026 SuperTux Development Team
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

#include "editor/object_clipboard.hpp"

#include <cmath>
#include <optional>
#include <sstream>

#include "editor/marker_object.hpp"
#include "object/path_gameobject.hpp"
#include "object/path_object.hpp"
#include "supertux/game_object.hpp"
#include "supertux/game_object_factory.hpp"
#include "util/log.hpp"
#include "util/reader_collection.hpp"
#include "util/reader_document.hpp"
#include "util/reader_mapping.hpp"

namespace ObjectClipboard {

namespace {

const char* const ROOT_NAME = "supertux-objects";
const char* const PATH_KEY = "clipboard-path";

} // namespace

std::string
serialize(const std::vector<GameObject*>& objects)
{
  std::ostringstream out;
  int count = 0;

  out << "(" << ROOT_NAME << "\n";
  for (GameObject* object : objects)
  {
    if (!object || !object->is_valid() || !object->is_saveable() ||
        dynamic_cast<MarkerObject*>(object))
      continue;

    out << " (" << object->get_class_name() << "\n" << object->save();

    if (auto* path_object = dynamic_cast<PathObject*>(object))
    {
      if (PathGameObject* path = path_object->get_path_gameobject())
        out << " (" << PATH_KEY << "\n" << path->save() << ")\n";
    }

    out << ")\n";
    count++;
  }
  out << ")\n";

  return count > 0 ? out.str() : std::string();
}

bool
is_clipboard_text(const std::string& text)
{
  const std::string header = std::string("(") + ROOT_NAME;
  size_t start = text.find_first_not_of(" \t\r\n");
  return start != std::string::npos && text.compare(start, header.size(), header) == 0;
}

std::vector<PastedObject>
deserialize(const std::string& text)
{
  std::vector<PastedObject> result;
  if (!is_clipboard_text(text))
    return result;

  try
  {
    auto doc = ReaderDocument::from_string(text, "<clipboard>");
    auto root = doc.get_root();
    if (root.get_name() != ROOT_NAME)
      return result;

    for (const auto& item : root.get_collection().get_objects())
    {
      try
      {
        auto mapping = item.get_mapping();

        PastedObject pasted;
        pasted.object = GameObjectFactory::instance().create(item.get_name(), mapping);
        if (!pasted.object)
          continue;

        std::optional<ReaderMapping> path_mapping;
        if (mapping.get(PATH_KEY, path_mapping))
        {
          pasted.path = GameObjectFactory::instance().create("path", *path_mapping);
        }

        result.push_back(std::move(pasted));
      }
      catch (const std::exception& err)
      {
        log_warning << "Skipping object in editor clipboard: " << err.what() << std::endl;
      }
    }
  }
  catch (const std::exception& err)
  {
    log_warning << "Could not read editor clipboard: " << err.what() << std::endl;
    result.clear();
  }

  return result;
}

Vector
paste_offset(const Rectf& bounds, const Vector& target, float snap_size)
{
  Vector new_top_left;
  if (snap_size > 0.0f)
  {
    new_top_left = Vector(std::floor(target.x / snap_size) * snap_size,
                          std::floor(target.y / snap_size) * snap_size);
  }
  else
  {
    new_top_left = Vector(target.x - bounds.get_width() / 2.0f,
                          target.y - bounds.get_height() / 2.0f);
  }
  return new_top_left - Vector(bounds.get_left(), bounds.get_top());
}

} // namespace ObjectClipboard

/* EOF */

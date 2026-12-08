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

#ifndef HEADER_SUPERTUX_EDITOR_OBJECT_CLIPBOARD_HPP
#define HEADER_SUPERTUX_EDITOR_OBJECT_CLIPBOARD_HPP

#include <memory>
#include <string>
#include <vector>

#include "math/rectf.hpp"
#include "math/vector.hpp"

class GameObject;

/** Copy and paste of game objects in the level editor.

    Objects are stored as S-expression text:

      (supertux-objects
        (snowball (x 64) (y 96) ...)
        ...)

    which is the same per-object format that is used in level files, so the
    text can also be kept in the system clipboard. Objects that own a path
    additionally carry a `(clipboard-path ...)` child with the path's data, so
    that pasting creates an independent path instead of sharing the old one. */
namespace ObjectClipboard {

/** An object that was read back from clipboard text. */
struct PastedObject
{
  std::unique_ptr<GameObject> object;
  /** A copy of the object's path, null if the object has no path. */
  std::unique_ptr<GameObject> path;
};

/** Returns the clipboard text for the given objects. Objects that are not
    saveable are skipped. Returns an empty string if nothing can be copied. */
std::string serialize(const std::vector<GameObject*>& objects);

/** Re-creates objects from clipboard text. Unknown or malformed content
    yields an empty list (never throws). Objects that fail to load are skipped. */
std::vector<PastedObject> deserialize(const std::string& text);

/** Returns true if the text looks like text produced by serialize(). */
bool is_clipboard_text(const std::string& text);

/** Returns the translation that moves a group of objects with the given
    bounding box so that it is centered on `target`. If `snap_size` is greater
    than zero, the top-left corner of the group is instead placed on the grid
    cell containing `target`. */
Vector paste_offset(const Rectf& bounds, const Vector& target, float snap_size);

} // namespace ObjectClipboard

#endif

/* EOF */

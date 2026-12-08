//  SuperTux
//  Copyright (C) 2026 SuperTux-HD contributors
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

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

/** The list of data files the browser build does not ship in its first
    download (written by tools/web-assets.py as web-assets.txt):

      supertux-assets-manifest 1
      bulk<TAB>path<TAB>size      small file, arrives in the background package
      lazy<TAB>path<TAB>size      large file, fetched the first time it is opened
      dep<TAB>path<TAB>needs      opening (playing) path needs the lazy file `needs`

    Paths are relative to the data directory. This class is plain logic
    (parsing and path lookup); fetching is in port/web_assets.cpp. */
class LazyAssets final
{
public:
  enum class Tier { BULK, LAZY };

  struct Entry
  {
    Tier tier;
    uint64_t size;
  };

public:
  /** Strips leading slashes, '.' and empty segments and resolves '..', so
      "/music/./a/../b.ogg" and "music/b.ogg" are the same key. */
  static std::string normalize(const std::string& path);

  /** Replaces the contents. Returns false (leaving the list empty) when the
      header is missing; malformed lines are skipped. */
  bool parse(const std::string& text);

  const Entry* find(const std::string& path) const;
  /** The lazy file that `path` (a .music descriptor) plays, or nullptr. */
  const std::string* dependency(const std::string& path) const;
  /** Lazy files whose normalized path starts with `prefix` (e.g. "locale/"). */
  std::vector<std::string> list_prefix(const std::string& prefix) const;

  size_t size() const { return m_entries.size(); }
  bool empty() const { return m_entries.empty(); }

private:
  std::unordered_map<std::string, Entry> m_entries;
  std::unordered_map<std::string, std::string> m_dependencies;
};

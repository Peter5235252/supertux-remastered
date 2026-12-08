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

#include "util/lazy_assets.hpp"

#include <algorithm>
#include <cstdlib>
#include <sstream>

namespace {

std::vector<std::string> split_tabs(const std::string& line)
{
  std::vector<std::string> fields;
  size_t start = 0;
  while (true)
  {
    const size_t tab = line.find('\t', start);
    if (tab == std::string::npos)
    {
      fields.push_back(line.substr(start));
      return fields;
    }
    fields.push_back(line.substr(start, tab - start));
    start = tab + 1;
  }
}

} // namespace

std::string
LazyAssets::normalize(const std::string& path)
{
  std::vector<std::string> parts;
  size_t start = 0;
  while (start <= path.size())
  {
    size_t end = path.find_first_of("/\\", start);
    if (end == std::string::npos)
      end = path.size();
    const std::string part = path.substr(start, end - start);
    if (part == "..")
    {
      if (!parts.empty())
        parts.pop_back();
    }
    else if (!part.empty() && part != ".")
    {
      parts.push_back(part);
    }
    start = end + 1;
  }

  std::string result;
  for (const auto& part : parts)
  {
    if (!result.empty())
      result += '/';
    result += part;
  }
  return result;
}

bool
LazyAssets::parse(const std::string& text)
{
  m_entries.clear();
  m_dependencies.clear();

  std::istringstream in(text);
  std::string line;
  if (!std::getline(in, line))
    return false;
  if (!line.empty() && line.back() == '\r')
    line.pop_back();
  if (line != "supertux-assets-manifest 1")
    return false;

  while (std::getline(in, line))
  {
    if (!line.empty() && line.back() == '\r')
      line.pop_back();
    if (line.empty() || line[0] == '#')
      continue;

    const auto fields = split_tabs(line);
    if (fields.size() == 3 && (fields[0] == "bulk" || fields[0] == "lazy"))
    {
      char* end = nullptr;
      const unsigned long long size = std::strtoull(fields[2].c_str(), &end, 10);
      if (fields[2].empty() || *end != '\0')
        continue;
      const std::string path = normalize(fields[1]);
      if (path.empty())
        continue;
      m_entries[path] = Entry{fields[0] == "bulk" ? Tier::BULK : Tier::LAZY, static_cast<uint64_t>(size)};
    }
    else if (fields.size() == 3 && fields[0] == "dep")
    {
      const std::string path = normalize(fields[1]);
      const std::string needs = normalize(fields[2]);
      if (!path.empty() && !needs.empty())
        m_dependencies[path] = needs;
    }
  }
  return true;
}

const LazyAssets::Entry*
LazyAssets::find(const std::string& path) const
{
  const auto it = m_entries.find(normalize(path));
  return it == m_entries.end() ? nullptr : &it->second;
}

const std::string*
LazyAssets::dependency(const std::string& path) const
{
  const auto it = m_dependencies.find(normalize(path));
  return it == m_dependencies.end() ? nullptr : &it->second;
}

std::vector<std::string>
LazyAssets::list_prefix(const std::string& prefix) const
{
  const std::string wanted = normalize(prefix);
  std::vector<std::string> result;
  for (const auto& entry : m_entries)
  {
    if (entry.second.tier == Tier::LAZY &&
        entry.first.compare(0, wanted.size(), wanted) == 0)
      result.push_back(entry.first);
  }
  std::sort(result.begin(), result.end());
  return result;
}

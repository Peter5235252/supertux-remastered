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

#include "supertux/menu/language_stats.hpp"

#include <map>
#include <physfs.h>
#include <vector>

namespace language_stats {

namespace {

bool starts_with(const std::string& s, const char* prefix)
{
  return s.compare(0, std::char_traits<char>::length(prefix), prefix) == 0;
}

/** Number of characters between the first and last double quote of a line (0 for "" or no quotes). */
size_t quoted_length(const std::string& line)
{
  size_t q1 = line.find('"');
  size_t q2 = line.rfind('"');
  if (q1 == std::string::npos || q2 == q1) return 0;
  return q2 - q1 - 1;
}

/** One blank-line separated block of a .po file. */
void process_block(const std::vector<std::string>& lines, Completion& result)
{
  bool fuzzy = false;
  bool has_ctxt = false;
  size_t msgid_len = 0;
  size_t msgstr_len = 0;
  bool seen_msgid = false;
  bool seen_msgstr = false;
  // 0 = none, 1 = msgid, 2 = msgstr[0] / msgstr (the text that decides), 3 = anything else
  int target = 0;

  for (const std::string& line : lines)
  {
    if (starts_with(line, "#~")) return; // obsolete entry
    if (starts_with(line, "#,"))
    {
      if (line.find("fuzzy") != std::string::npos) fuzzy = true;
      continue;
    }
    if (line.empty() || line[0] == '#') continue;

    if (line[0] == '"')
    {
      if (target == 1) msgid_len += quoted_length(line);
      else if (target == 2) msgstr_len += quoted_length(line);
      continue;
    }
    if (starts_with(line, "msgctxt")) { has_ctxt = true; target = 3; }
    else if (starts_with(line, "msgid_plural")) { target = 3; }
    else if (starts_with(line, "msgid"))
    {
      seen_msgid = true;
      target = 1;
      msgid_len += quoted_length(line);
    }
    else if (starts_with(line, "msgstr"))
    {
      const bool first = !starts_with(line, "msgstr[") || starts_with(line, "msgstr[0]");
      if (first)
      {
        seen_msgstr = true;
        target = 2;
        msgstr_len += quoted_length(line);
      }
      else
      {
        target = 3;
      }
    }
    else
    {
      target = 3;
    }
  }

  if (!seen_msgid || !seen_msgstr) return;
  if (msgid_len == 0 && !has_ctxt) return; // the header entry

  result.total++;
  if (msgstr_len > 0 && !fuzzy) result.translated++;
}

} // namespace

Completion count_po(const std::string& po_text)
{
  Completion result;
  std::vector<std::string> block;

  size_t pos = 0;
  while (pos <= po_text.size())
  {
    size_t eol = po_text.find('\n', pos);
    if (eol == std::string::npos) eol = po_text.size();
    std::string line = po_text.substr(pos, eol - pos);
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t'))
      line.pop_back();
    size_t lead = line.find_first_not_of(" \t");
    if (lead != std::string::npos && lead > 0) line.erase(0, lead);

    if (line.empty())
    {
      if (!block.empty()) { process_block(block, result); block.clear(); }
    }
    else
    {
      block.push_back(std::move(line));
    }
    pos = eol + 1;
  }
  if (!block.empty()) process_block(block, result);
  return result;
}

Completion get_completion(const std::string& language)
{
  static std::map<std::string, Completion> cache;
  auto it = cache.find(language);
  if (it != cache.end()) return it->second;

  Completion result;
  const std::string path = "locale/" + language + ".po";
  PHYSFS_File* file = PHYSFS_openRead(path.c_str());
  if (file)
  {
    PHYSFS_sint64 len = PHYSFS_fileLength(file);
    if (len > 0)
    {
      std::string text(static_cast<size_t>(len), '\0');
      PHYSFS_sint64 got = PHYSFS_readBytes(file, &text[0], static_cast<PHYSFS_uint64>(len));
      if (got > 0)
      {
        text.resize(static_cast<size_t>(got));
        result = count_po(text);
      }
    }
    PHYSFS_close(file);
  }
  cache[language] = result;
  return result;
}

bool is_visible(int percent, bool is_current, bool show_all, int threshold)
{
  return is_current || show_all || percent >= threshold;
}

} // namespace language_stats

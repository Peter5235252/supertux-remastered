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

#include <string>

/** Translation completion of a language, computed from its .po file, and the
 *  visibility rule of the language picker. */
namespace language_stats {

/** Locales below this completion percent are hidden unless "Show all languages" is on. */
constexpr int HIDE_THRESHOLD_PERCENT = 50;

struct Completion
{
  int translated = 0; //< non-fuzzy entries with a translation
  int total = 0;      //< all real entries (header and obsolete "#~" entries excluded)

  /** Rounded-down percent in [0, 100]; 0 when there are no entries. */
  int percent() const { return total > 0 ? (translated * 100) / total : 0; }
};

/** Counts entries of a gettext .po file given as text. Fuzzy entries count as
 *  untranslated; plural entries count as translated when msgstr[0] is not empty. */
Completion count_po(const std::string& po_text);

/** Completion of the locale file "locale/<language>.po" (e.g. "de", "es_AR"), read through
 *  PhysFS. Cached after the first call, so the files are parsed at most once per run.
 *  Returns total == 0 when the file cannot be read. */
Completion get_completion(const std::string& language);

/** Whether a language row is listed: always when it is the active language or when
 *  "show all" is on, otherwise only at or above the threshold. */
bool is_visible(int percent, bool is_current, bool show_all,
                int threshold = HIDE_THRESHOLD_PERCENT);

} // namespace language_stats

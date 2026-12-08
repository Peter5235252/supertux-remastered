//  SuperTux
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

#include <map>
#include <mutex>
#include <string>

/** Rate-limits identical script error messages so a script that fails every
    frame doesn't flood the console. A message is shown the first time, then
    suppressed for MIN_INTERVAL_SEC. When it is allowed through again, the
    number of suppressed repeats is reported via @c suppressed.
    Thread safe. */
class ScriptErrorFilter final
{
public:
  static constexpr double MIN_INTERVAL_SEC = 5.0;
  static constexpr size_t MAX_TRACKED = 64;

public:
  ScriptErrorFilter() = default;

  /** @param now Monotonic time in seconds.
      @param suppressed Receives how many identical messages were dropped since
             the last time this one was let through.
      @return true if the message should be displayed. */
  bool should_emit(const std::string& message, double now, int& suppressed);

private:
  struct Entry
  {
    double last_emit = 0.0;
    int suppressed = 0;
  };

  std::mutex m_mutex;
  std::map<std::string, Entry> m_entries;

private:
  ScriptErrorFilter(const ScriptErrorFilter&) = delete;
  ScriptErrorFilter& operator=(const ScriptErrorFilter&) = delete;
};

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

#include "squirrel/script_error_filter.hpp"

bool
ScriptErrorFilter::should_emit(const std::string& message, double now, int& suppressed)
{
  std::lock_guard<std::mutex> lock(m_mutex);
  suppressed = 0;

  auto it = m_entries.find(message);
  if (it != m_entries.end())
  {
    if (now - it->second.last_emit < MIN_INTERVAL_SEC && now >= it->second.last_emit)
    {
      it->second.suppressed++;
      return false;
    }
    suppressed = it->second.suppressed;
    it->second.suppressed = 0;
    it->second.last_emit = now;
    return true;
  }

  // Forget the oldest message when too many distinct ones pile up.
  if (m_entries.size() >= MAX_TRACKED)
  {
    auto oldest = m_entries.begin();
    for (auto i = m_entries.begin(); i != m_entries.end(); ++i)
    {
      if (i->second.last_emit < oldest->second.last_emit)
        oldest = i;
    }
    m_entries.erase(oldest);
  }

  Entry entry;
  entry.last_emit = now;
  m_entries[message] = entry;
  return true;
}
